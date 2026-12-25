#define _POSIX_C_SOURCE 200809L
#include "ig_vk.h"
#include "../../core/ig_shader.h"

#include <ctype.h>
#include <dirent.h>
#include <math.h>
#ifndef IG_NO_CTL
#include <png.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* Embedded DEFLATE-packed SPIR-V shaders (glslc -Os -> bin/pack_spv, inflated once via ig_inflate_raw) */
#include "shaders/ui_sdf.vert.spv.h"
#include "shaders/ui_sdf.frag.spv.h"
#include "shaders/ui_vector.vert.spv.h"
#include "shaders/ui_vector.frag.spv.h"
#include "shaders/ui_blur.vert.spv.h"
#include "shaders/ui_blur.frag.spv.h"
#include "shaders/ui_shader.vert.spv.h"

typedef struct {
    float viewport[2];
    float scale;
    float time_sec;
} ig_vk_sdf_pc_t;

typedef struct {
    float   texel_size[2];
    float   offset;
    int32_t mode;
} ig_vk_blur_pc_t;

static float srgb_to_lin_f(float c) {
    if (c <= 0.0f) return 0.0f;
    if (c >= 1.0f) return 1.0f;
    return (c <= 0.04045f) ? (c / 12.92f) : powf((c + 0.055f) / 1.055f, 2.4f);
}

/* ==================== iGPU-Only ICD Narrowing (0 MiB Idle dGPU VRAM) ==================== */

static bool ig_vk_narrow_igpu_icd(void) {
    const char *mesa_sel = getenv("MESA_VK_DEVICE_SELECT");
    if (getenv("VK_DRIVER_FILES") != NULL || getenv("VK_ICD_FILENAMES") != NULL ||
        (mesa_sel != NULL && mesa_sel[0] != '\0')) {
        return false;
    }

    struct stat icd_st;
    time_t icd_mtime = 0;
    if (stat("/usr/share/vulkan/icd.d", &icd_st) == 0) {
        icd_mtime = icd_st.st_mtime;
    }

    char cache_dir[448] = "";
    char cache_path[512] = "";
    bool have_cache_dir = ig_vk_default_cache_dir(cache_dir, sizeof(cache_dir));
    if (have_cache_dir) {
        snprintf(cache_path, sizeof(cache_path), "%s/igpu-vk-icd.cache", cache_dir);
        struct stat cst;
        if (stat(cache_path, &cst) == 0 && cst.st_mtime >= icd_mtime) {
            FILE *cf = fopen(cache_path, "r");
            if (cf) {
                char cached[512] = "";
                if (fgets(cached, sizeof(cached), cf)) {
                    size_t l = strlen(cached);
                    while (l > 0u && (cached[l - 1u] == '\n' || cached[l - 1u] == '\r')) cached[--l] = '\0';
                    struct stat jst;
                    if (l > 0u && stat(cached, &jst) == 0) {
                        fclose(cf);
                        setenv("VK_DRIVER_FILES", cached, 1);
                        return true;
                    }
                }
                fclose(cf);
            }
        }
    }

    char apu_driver[32] = "";
    bool saw_dgpu = false;
    DIR *drm = opendir("/sys/class/drm");
    if (drm) {
        struct dirent *de;
        while ((de = readdir(drm)) != NULL) {
            if (strncmp(de->d_name, "card", 4) != 0 || !isdigit((unsigned char)de->d_name[4])) continue;
            const char *p = de->d_name + 4;
            bool digits = true;
            while (*p) { if (!isdigit((unsigned char)*p)) { digits = false; break; } p++; }
            if (!digits) continue;

            char uev[128], drv[32] = "";
            snprintf(uev, sizeof(uev), "/sys/class/drm/%.15s/device/uevent", de->d_name);
            FILE *uf = fopen(uev, "r");
            if (!uf) continue;
            char line[160];
            while (fgets(line, sizeof(line), uf)) {
                if (strncmp(line, "DRIVER=", 7) == 0) {
                    size_t n = strlen(line + 7);
                    while (n > 0u && (line[7 + n - 1u] == '\n' || line[7 + n - 1u] == '\r')) n--;
                    if (n >= sizeof(drv)) n = sizeof(drv) - 1u;
                    memcpy(drv, line + 7, n);
                    drv[n] = '\0';
                    break;
                }
            }
            fclose(uf);

            if (strcmp(drv, "nvidia") == 0) { saw_dgpu = true; continue; }
            if (strcmp(drv, "amdgpu") == 0 || strcmp(drv, "i915") == 0 || strcmp(drv, "xe") == 0) {
                char vp[128], vbuf[64];
                uint64_t vram_bytes = 0u;
                snprintf(vp, sizeof(vp), "/sys/class/drm/%.15s/device/mem_info_vram_total", de->d_name);
                FILE *vf = fopen(vp, "r");
                if (vf) {
                    if (fgets(vbuf, sizeof(vbuf), vf)) vram_bytes = strtoull(vbuf, NULL, 10);
                    fclose(vf);
                }
                bool is_apu = (vram_bytes == 0u || vram_bytes < UINT64_C(2) * 1024u * 1024u * 1024u);
                if (is_apu && apu_driver[0] == '\0') snprintf(apu_driver, sizeof(apu_driver), "%.31s", drv);
            }
        }
        closedir(drm);
    }

    if (!saw_dgpu || apu_driver[0] == '\0') return false;
    const char *want_substr = (strcmp(apu_driver, "amdgpu") == 0) ? "radeon" : "intel";

    char matched_icd[512] = "";
    DIR *icds = opendir("/usr/share/vulkan/icd.d");
    if (icds) {
        struct dirent *de;
        while ((de = readdir(icds)) != NULL) {
            if (strstr(de->d_name, want_substr) != NULL && strstr(de->d_name, ".json") != NULL) {
                snprintf(matched_icd, sizeof(matched_icd), "/usr/share/vulkan/icd.d/%.200s", de->d_name);
                break;
            }
        }
        closedir(icds);
    }
    if (matched_icd[0] == '\0') return false;

    if (have_cache_dir) {
        (void)mkdir(cache_dir, 0755);
        FILE *cf = fopen(cache_path, "w");
        if (cf) { fprintf(cf, "%s\n", matched_icd); fclose(cf); }
    }
    setenv("VK_DRIVER_FILES", matched_icd, 1);
    return true;
}

/* ==================== Low-Level Vulkan Helpers ==================== */

static uint32_t vk_find_mem(VkPhysicalDevice phys, uint32_t type_bits, VkMemoryPropertyFlags req) {
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(phys, &mp);
    for (uint32_t i = 0u; i < mp.memoryTypeCount; i++) {
        if ((type_bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & req) == req) return i;
    }
    return UINT32_MAX;
}

static bool vk_create_buf(ig_vk_t *v, VkDeviceSize sz, VkBufferUsageFlags usage,
                          VkMemoryPropertyFlags props, VkBuffer *out_b, VkDeviceMemory *out_m,
                          void **out_map) {
    *out_b = VK_NULL_HANDLE;
    *out_m = VK_NULL_HANDLE;
    if (out_map) *out_map = NULL;
    VkBufferCreateInfo bi = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = sz,
        .usage = usage,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
    };
    if (vkCreateBuffer(v->device, &bi, NULL, out_b) != VK_SUCCESS) {
        *out_b = VK_NULL_HANDLE;
        return false;
    }
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(v->device, *out_b, &mr);
    uint32_t mt = vk_find_mem(v->phys, mr.memoryTypeBits, props);
    if (mt == UINT32_MAX) {
        vkDestroyBuffer(v->device, *out_b, NULL);
        *out_b = VK_NULL_HANDLE;
        return false;
    }
    VkMemoryAllocateInfo ai = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = mr.size,
        .memoryTypeIndex = mt,
    };
    if (vkAllocateMemory(v->device, &ai, NULL, out_m) != VK_SUCCESS) {
        vkDestroyBuffer(v->device, *out_b, NULL);
        *out_b = VK_NULL_HANDLE;
        *out_m = VK_NULL_HANDLE;
        return false;
    }
    if (vkBindBufferMemory(v->device, *out_b, *out_m, 0) != VK_SUCCESS) {
        vkDestroyBuffer(v->device, *out_b, NULL);
        vkFreeMemory(v->device, *out_m, NULL);
        *out_b = VK_NULL_HANDLE;
        *out_m = VK_NULL_HANDLE;
        return false;
    }
    if (out_map) {
        if (vkMapMemory(v->device, *out_m, 0, sz, 0, out_map) != VK_SUCCESS || !*out_map) {
            vkDestroyBuffer(v->device, *out_b, NULL);
            vkFreeMemory(v->device, *out_m, NULL);
            *out_b = VK_NULL_HANDLE;
            *out_m = VK_NULL_HANDLE;
            *out_map = NULL;
            return false;
        }
    }
    return true;
}

static bool vk_create_img2d_ms(ig_vk_t *v, uint32_t w, uint32_t h, VkFormat fmt,
                               VkSampleCountFlagBits samples, VkImageUsageFlags usage,
                               VkImage *out_img, VkDeviceMemory *out_mem, VkImageView *out_view) {
    *out_img  = VK_NULL_HANDLE;
    *out_mem  = VK_NULL_HANDLE;
    *out_view = VK_NULL_HANDLE;
    VkImageCreateInfo ii = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = fmt,
        .extent = { w > 0u ? w : 1u, h > 0u ? h : 1u, 1u },
        .mipLevels = 1u,
        .arrayLayers = 1u,
        .samples = samples,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = usage,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
    };
    if (vkCreateImage(v->device, &ii, NULL, out_img) != VK_SUCCESS) {
        *out_img = VK_NULL_HANDLE;
        return false;
    }
    VkMemoryRequirements mr;
    vkGetImageMemoryRequirements(v->device, *out_img, &mr);
    uint32_t mt = vk_find_mem(v->phys, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (mt == UINT32_MAX) mt = vk_find_mem(v->phys, mr.memoryTypeBits, 0u);
    if (mt == UINT32_MAX) {
        vkDestroyImage(v->device, *out_img, NULL);
        *out_img = VK_NULL_HANDLE;
        return false;
    }
    VkMemoryAllocateInfo ai = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = mr.size,
        .memoryTypeIndex = mt,
    };
    if (vkAllocateMemory(v->device, &ai, NULL, out_mem) != VK_SUCCESS) {
        vkDestroyImage(v->device, *out_img, NULL);
        *out_img = VK_NULL_HANDLE;
        *out_mem = VK_NULL_HANDLE;
        return false;
    }
    if (vkBindImageMemory(v->device, *out_img, *out_mem, 0) != VK_SUCCESS) {
        vkDestroyImage(v->device, *out_img, NULL);
        vkFreeMemory(v->device, *out_mem, NULL);
        *out_img = VK_NULL_HANDLE;
        *out_mem = VK_NULL_HANDLE;
        return false;
    }
    VkImageViewCreateInfo vi = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = *out_img,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = fmt,
        .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u },
    };
    if (vkCreateImageView(v->device, &vi, NULL, out_view) != VK_SUCCESS) {
        vkDestroyImage(v->device, *out_img, NULL);
        vkFreeMemory(v->device, *out_mem, NULL);
        *out_img  = VK_NULL_HANDLE;
        *out_mem  = VK_NULL_HANDLE;
        *out_view = VK_NULL_HANDLE;
        return false;
    }
    return true;
}

static bool vk_create_img2d(ig_vk_t *v, uint32_t w, uint32_t h, VkFormat fmt,
                            VkImageUsageFlags usage, VkImage *out_img,
                            VkDeviceMemory *out_mem, VkImageView *out_view) {
    return vk_create_img2d_ms(v, w, h, fmt, VK_SAMPLE_COUNT_1_BIT, usage, out_img, out_mem, out_view);
}

static VkShaderModule vk_shader_mod(VkDevice dev, const uint32_t *words, size_t byte_len) {
    if (!words || byte_len < 20u || (byte_len & 3u) != 0u || words[0] != 0x07230203u) {
        return VK_NULL_HANDLE;
    }
    VkShaderModuleCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = byte_len,
        .pCode = words,
    };
    VkShaderModule m = VK_NULL_HANDLE;
    if (vkCreateShaderModule(dev, &ci, NULL, &m) != VK_SUCCESS) return VK_NULL_HANDLE;
    return m;
}

static VkShaderModule vk_shader_mod_z(VkDevice dev, const uint8_t *z, size_t z_len, uint32_t raw_size) {
    if (!z || z_len == 0u || raw_size < 20u || (raw_size & 3u) != 0u) return VK_NULL_HANDLE;
    uint32_t *words = (uint32_t *)malloc(raw_size);
    if (!words) return VK_NULL_HANDLE;
    size_t out_len = 0u;
    bool ok = ig_inflate_raw(z, z_len, (uint8_t *)words, raw_size, &out_len) &&
              out_len == (size_t)raw_size;
    if (ok) {
        const uint8_t *bytes = (const uint8_t *)words;
        uint32_t nwords = raw_size / 4u;
        for (uint32_t i = 0u; i < nwords; i++) {
            const uint8_t *p = bytes + (size_t)i * 4u;
            words[i] = (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
                       ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
        }
    }
    VkShaderModule m = ok ? vk_shader_mod(dev, words, raw_size) : VK_NULL_HANDLE;
    free(words);
    return m;
}

static void vk_barrier_img(VkCommandBuffer cmd, VkImage img,
                           VkImageLayout old_l, VkImageLayout new_l,
                           VkAccessFlags src_acc, VkAccessFlags dst_acc,
                           VkPipelineStageFlags src_st, VkPipelineStageFlags dst_st) {
    VkImageMemoryBarrier b = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask = src_acc,
        .dstAccessMask = dst_acc,
        .oldLayout = old_l,
        .newLayout = new_l,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = img,
        .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u },
    };
    vkCmdPipelineBarrier(cmd, src_st, dst_st, 0u, 0u, NULL, 0u, NULL, 1u, &b);
}

static VkRenderPass vk_make_rp(VkDevice dev, VkFormat fmt, VkAttachmentLoadOp load_op,
                               VkImageLayout init_l, VkImageLayout final_l) {
    VkAttachmentDescription att = {
        .format = fmt,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .loadOp = load_op,
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
        .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
        .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
        .initialLayout = init_l,
        .finalLayout = final_l,
    };
    VkAttachmentReference ref = { 0u, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkSubpassDescription sub = {
        .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
        .colorAttachmentCount = 1u,
        .pColorAttachments = &ref,
    };
    VkSubpassDependency dep = {
        .srcSubpass = VK_SUBPASS_EXTERNAL,
        .dstSubpass = 0u,
        .srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        .dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        .srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT,
        .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT,
    };
    VkRenderPassCreateInfo rpi = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
        .attachmentCount = 1u,
        .pAttachments = &att,
        .subpassCount = 1u,
        .pSubpasses = &sub,
        .dependencyCount = 1u,
        .pDependencies = &dep,
    };
    VkRenderPass rp = VK_NULL_HANDLE;
    vkCreateRenderPass(dev, &rpi, NULL, &rp);
    return rp;
}

static VkRenderPass vk_make_rp_msaa(VkDevice dev, VkFormat fmt, VkSampleCountFlagBits samples,
                                    VkAttachmentLoadOp load_op, VkAttachmentStoreOp msaa_store_op,
                                    VkImageLayout init_l, VkImageLayout final_l) {
    if (samples == VK_SAMPLE_COUNT_1_BIT) {
        return vk_make_rp(dev, fmt, load_op, init_l, final_l);
    }
    VkAttachmentDescription atts[2] = {
        {
            .format = fmt,
            .samples = samples,
            .loadOp = load_op,
            .storeOp = msaa_store_op,
            .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
            .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
            .initialLayout = init_l,
            .finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        },
        {
            .format = fmt,
            .samples = VK_SAMPLE_COUNT_1_BIT,
            .loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
            .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
            .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
            .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
            .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
            .finalLayout = final_l,
        },
    };
    VkAttachmentReference col_ref = { 0u, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkAttachmentReference res_ref = { 1u, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkSubpassDescription sub = {
        .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
        .colorAttachmentCount = 1u,
        .pColorAttachments = &col_ref,
        .pResolveAttachments = &res_ref,
    };
    VkSubpassDependency dep = {
        .srcSubpass = VK_SUBPASS_EXTERNAL,
        .dstSubpass = 0u,
        .srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        .dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        .srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT,
        .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT,
    };
    VkRenderPassCreateInfo rpi = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
        .attachmentCount = 2u,
        .pAttachments = atts,
        .subpassCount = 1u,
        .pSubpasses = &sub,
        .dependencyCount = 1u,
        .pDependencies = &dep,
    };
    VkRenderPass rp = VK_NULL_HANDLE;
    vkCreateRenderPass(dev, &rpi, NULL, &rp);
    return rp;
}

static VkFramebuffer vk_make_fb_views(VkDevice dev, VkRenderPass rp, const VkImageView *views,
                                      uint32_t view_count, uint32_t w, uint32_t h) {
    VkFramebufferCreateInfo fbi = {
        .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
        .renderPass = rp,
        .attachmentCount = view_count,
        .pAttachments = views,
        .width = w > 0u ? w : 1u,
        .height = h > 0u ? h : 1u,
        .layers = 1u,
    };
    VkFramebuffer fb = VK_NULL_HANDLE;
    vkCreateFramebuffer(dev, &fbi, NULL, &fb);
    return fb;
}

static VkFramebuffer vk_make_fb(VkDevice dev, VkRenderPass rp, VkImageView view, uint32_t w, uint32_t h) {
    return vk_make_fb_views(dev, rp, &view, 1u, w, h);
}

/* ==================== Device & Pipeline Initialization ==================== */

static bool vk_str_icontains(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0u;
        while (i < nlen && p[i] != '\0') {
            char a = p[i], b = needle[i];
            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
            if (a != b) break;
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

ig_gpu_tier_t ig_vk_detect_gpu_tier(const ig_vk_t *v) {
    if (!v) return IG_GPU_TIER_FULL;
    if (v->gpu_type == VK_PHYSICAL_DEVICE_TYPE_CPU) return IG_GPU_TIER_SOFTWARE;
    if (vk_str_icontains(v->gpu_name, "llvmpipe") ||
        vk_str_icontains(v->gpu_name, "lavapipe") ||
        vk_str_icontains(v->gpu_name, "swiftshader") ||
        vk_str_icontains(v->gpu_name, "software")) {
        return IG_GPU_TIER_SOFTWARE;
    }
    if (v->gpu_type == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU) return IG_GPU_TIER_LOW_POWER;
    if (v->gpu_type == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ||
        v->gpu_type == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
        return IG_GPU_TIER_FULL;
    }
    return IG_GPU_TIER_LOW_POWER;
}

bool ig_vk_init_device(ig_vk_t *v, bool need_wayland_surface, const char *app_name) {
    return ig_vk_init_device_ex(v, need_wayland_surface, app_name, false);
}

bool ig_vk_init_device_ex(ig_vk_t *v, bool need_wayland_surface, const char *app_name, bool prefer_1x_msaa) {
    if (!v) return false;
    memset(v, 0, sizeof(*v));
    (void)ig_vk_narrow_igpu_icd();

    VkApplicationInfo ai = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = (app_name && app_name[0]) ? app_name : "igni",
        .applicationVersion = VK_MAKE_VERSION(1, 0, 0),
        .pEngineName = "igni",
        .engineVersion = VK_MAKE_VERSION(1, 0, 0),
        .apiVersion = VK_API_VERSION_1_1,
    };
    const char *inst_exts[2];
    uint32_t inst_ext_cnt = 0u;
    if (need_wayland_surface) {
        inst_exts[inst_ext_cnt++] = VK_KHR_SURFACE_EXTENSION_NAME;
        inst_exts[inst_ext_cnt++] = VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME;
    }
    VkInstanceCreateInfo ici = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &ai,
        .enabledExtensionCount = inst_ext_cnt,
        .ppEnabledExtensionNames = inst_ext_cnt ? inst_exts : NULL,
    };
    if (vkCreateInstance(&ici, NULL, &v->instance) != VK_SUCCESS) goto fail;

    uint32_t pd_cnt = 0u;
    vkEnumeratePhysicalDevices(v->instance, &pd_cnt, NULL);
    if (pd_cnt == 0u) goto fail;
    VkPhysicalDevice pds[16];
    if (pd_cnt > 16u) pd_cnt = 16u;
    vkEnumeratePhysicalDevices(v->instance, &pd_cnt, pds);

    /* When MESA_VK_DEVICE_SELECT is explicitly set, honor the Mesa device-select layer's
     * ordering (first valid graphics device at pds[0]). Otherwise prefer integrated GPU ->
     * discrete -> virtual -> CPU so desktop apps keep 0 MiB idle dGPU VRAM. */
    const char *mesa_sel = getenv("MESA_VK_DEVICE_SELECT");
    bool honor_mesa_order = (mesa_sel != NULL && mesa_sel[0] != '\0');
    int best_score = -1;
    v->queue_family = UINT32_MAX;
    for (uint32_t i = 0u; i < pd_cnt; i++) {
        uint32_t qf_cnt = 0u;
        vkGetPhysicalDeviceQueueFamilyProperties(pds[i], &qf_cnt, NULL);
        VkQueueFamilyProperties qfs[32];
        if (qf_cnt > 32u) qf_cnt = 32u;
        vkGetPhysicalDeviceQueueFamilyProperties(pds[i], &qf_cnt, qfs);
        uint32_t gfx_qf = UINT32_MAX;
        for (uint32_t q = 0u; q < qf_cnt; q++) {
            if (qfs[q].queueFlags & VK_QUEUE_GRAPHICS_BIT) { gfx_qf = q; break; }
        }
        if (gfx_qf == UINT32_MAX) continue;

        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(pds[i], &props);
        int score = 1;
        if (honor_mesa_order) {
            score = (int)(pd_cnt - i) * 1000;
        } else {
            if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) score = 100;
            else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) score = 50;
            else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU) score = 20;
            else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU) score = 10;
        }
        if (score > best_score) {
            best_score = score;
            v->phys = pds[i];
            v->gpu_type = props.deviceType;
            v->queue_family = gfx_qf;
            snprintf(v->gpu_name, sizeof(v->gpu_name), "%s", props.deviceName);
        }
    }
    if (v->queue_family == UINT32_MAX) goto fail;

    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = v->queue_family,
        .queueCount = 1u,
        .pQueuePriorities = &prio,
    };
    /* Query supported device extensions for guarded zero-copy DMA-BUF external memory */
    bool sup_ext_mem = false, sup_ext_fd = false, sup_ext_dmabuf = false, sup_drm_mod = false;
    {
        uint32_t ext_cnt = 0u;
        if (vkEnumerateDeviceExtensionProperties(v->phys, NULL, &ext_cnt, NULL) == VK_SUCCESS && ext_cnt > 0u) {
            VkExtensionProperties *exts = (VkExtensionProperties *)malloc((size_t)ext_cnt * sizeof(VkExtensionProperties));
            if (exts) {
                if (vkEnumerateDeviceExtensionProperties(v->phys, NULL, &ext_cnt, exts) == VK_SUCCESS) {
                    for (uint32_t ei = 0u; ei < ext_cnt; ei++) {
                        if (strcmp(exts[ei].extensionName, VK_KHR_EXTERNAL_MEMORY_EXTENSION_NAME) == 0) sup_ext_mem = true;
                        else if (strcmp(exts[ei].extensionName, VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME) == 0) sup_ext_fd = true;
                        else if (strcmp(exts[ei].extensionName, VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME) == 0) sup_ext_dmabuf = true;
                        else if (strcmp(exts[ei].extensionName, VK_EXT_IMAGE_DRM_FORMAT_MODIFIER_EXTENSION_NAME) == 0) sup_drm_mod = true;
                    }
                }
                free(exts);
            }
        }
    }

    const char *dev_exts[8];
    uint32_t dev_ext_cnt = 0u;
    if (need_wayland_surface) {
        dev_exts[dev_ext_cnt++] = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    }
    if (sup_ext_mem && sup_ext_fd) {
        dev_exts[dev_ext_cnt++] = VK_KHR_EXTERNAL_MEMORY_EXTENSION_NAME;
        dev_exts[dev_ext_cnt++] = VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME;
        v->has_ext_mem_fd = true;
        if (sup_ext_dmabuf) {
            dev_exts[dev_ext_cnt++] = VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME;
            v->has_ext_mem_dmabuf = true;
            if (sup_drm_mod) {
                dev_exts[dev_ext_cnt++] = VK_EXT_IMAGE_DRM_FORMAT_MODIFIER_EXTENSION_NAME;
                v->has_drm_modifier = true;
            }
        }
    }
    VkDeviceCreateInfo dci = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .queueCreateInfoCount = 1u,
        .pQueueCreateInfos = &qci,
        .enabledExtensionCount = dev_ext_cnt,
        .ppEnabledExtensionNames = dev_ext_cnt ? dev_exts : NULL,
    };
    if (vkCreateDevice(v->phys, &dci, NULL, &v->device) != VK_SUCCESS) goto fail;
    vkGetDeviceQueue(v->device, v->queue_family, 0u, &v->queue);
    if (v->has_ext_mem_fd) {
        v->pfn_get_mem_fd_props = (PFN_vkGetMemoryFdPropertiesKHR)vkGetDeviceProcAddr(
            v->device, "vkGetMemoryFdPropertiesKHR");
    }

    VkCommandPoolCreateInfo cpci = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        .queueFamilyIndex = v->queue_family,
    };
    if (vkCreateCommandPool(v->device, &cpci, NULL, &v->cmd_pool) != VK_SUCCESS) goto fail;
    VkCommandBufferAllocateInfo cbai = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = v->cmd_pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = IG_VK_FRAMES_IN_FLIGHT,
    };
    if (vkAllocateCommandBuffers(v->device, &cbai, v->cmds) != VK_SUCCESS) goto fail;
    {
        VkCommandBufferAllocateInfo ucbai = {
            .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
            .commandPool = v->cmd_pool,
            .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
            .commandBufferCount = 1u,
        };
        if (vkAllocateCommandBuffers(v->device, &ucbai, &v->upload_cmd) != VK_SUCCESS) goto fail;
    }

    VkFenceCreateInfo fci = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT };
    VkSemaphoreCreateInfo sci = { .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
    for (uint32_t fi = 0u; fi < IG_VK_FRAMES_IN_FLIGHT; fi++) {
        if (vkCreateFence(v->device, &fci, NULL, &v->fences[fi]) != VK_SUCCESS ||
            vkCreateSemaphore(v->device, &sci, NULL, &v->sem_avail[fi]) != VK_SUCCESS) {
            goto fail;
        }
    }
    if (vkCreateFence(v->device, &fci, NULL, &v->upload_fence) != VK_SUCCESS) goto fail;
    v->frame_idx = 0u;

    /* Query hardware 4x MSAA support; drop to crisp 1x fast path on CPU software renderers */
    {
        VkPhysicalDeviceProperties pprops;
        vkGetPhysicalDeviceProperties(v->phys, &pprops);
        VkSampleCountFlags cnts = pprops.limits.framebufferColorSampleCounts;
        bool use_msaa = !prefer_1x_msaa && (ig_vk_detect_gpu_tier(v) > IG_GPU_TIER_SOFTWARE);
        v->scene_samples = (use_msaa && (cnts & VK_SAMPLE_COUNT_4_BIT))
                         ? VK_SAMPLE_COUNT_4_BIT : VK_SAMPLE_COUNT_1_BIT;
    }

    /* Render passes (final variants drop 52.5-115 MB 4x MSAA store to DDR5 via STORE_OP_DONT_CARE!) */
    v->swap_fmt             = VK_FORMAT_B8G8R8A8_UNORM;
    v->rp_scene_clear       = vk_make_rp_msaa(v->device, VK_FORMAT_R16G16B16A16_SFLOAT, v->scene_samples,
                                              VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE,
                                              VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    v->rp_scene_load        = vk_make_rp_msaa(v->device, VK_FORMAT_R16G16B16A16_SFLOAT, v->scene_samples,
                                              VK_ATTACHMENT_LOAD_OP_LOAD, VK_ATTACHMENT_STORE_OP_STORE,
                                              VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    v->rp_scene_clear_final = vk_make_rp_msaa(v->device, VK_FORMAT_R16G16B16A16_SFLOAT, v->scene_samples,
                                              VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_DONT_CARE,
                                              VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    v->rp_scene_load_final  = vk_make_rp_msaa(v->device, VK_FORMAT_R16G16B16A16_SFLOAT, v->scene_samples,
                                              VK_ATTACHMENT_LOAD_OP_LOAD, VK_ATTACHMENT_STORE_OP_DONT_CARE,
                                              VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    v->rp_blur              = vk_make_rp(v->device, VK_FORMAT_R16G16B16A16_SFLOAT, VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                                         VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    v->rp_drs_clear         = vk_make_rp(v->device, VK_FORMAT_R16G16B16A16_SFLOAT, VK_ATTACHMENT_LOAD_OP_CLEAR,
                                         VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    v->rp_present_swap      = vk_make_rp(v->device, v->swap_fmt, VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                                         VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    v->rp_present_off       = vk_make_rp(v->device, VK_FORMAT_R8G8B8A8_UNORM, VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                                         VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    if (!v->rp_scene_clear || !v->rp_scene_load || !v->rp_scene_clear_final ||
        !v->rp_scene_load_final || !v->rp_blur || !v->rp_drs_clear || !v->rp_present_swap || !v->rp_present_off) {
        goto fail;
    }

    /* Linear clamp sampler */
    VkSamplerCreateInfo smi = {
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .magFilter = VK_FILTER_LINEAR,
        .minFilter = VK_FILTER_LINEAR,
        .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
    };
    if (vkCreateSampler(v->device, &smi, NULL, &v->linear_sampler) != VK_SUCCESS) goto fail;

    /* 6 cached image samplers: linear/nearest x clamp/repeat + mipmap linear clamp/repeat */
    {
        for (uint32_t si = 0u; si < 6u; si++) {
            bool is_near   = (si == 2u || si == 3u);
            bool is_repeat = (si == 1u || si == 3u || si == 5u);
            bool is_mip    = (si == 4u || si == 5u);
            VkSamplerAddressMode am = is_repeat ? VK_SAMPLER_ADDRESS_MODE_REPEAT
                                                : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            VkFilter flt = is_near ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
            VkSamplerCreateInfo isci = {
                .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
                .magFilter = flt,
                .minFilter = flt,
                .mipmapMode = is_near ? VK_SAMPLER_MIPMAP_MODE_NEAREST : VK_SAMPLER_MIPMAP_MODE_LINEAR,
                .addressModeU = am,
                .addressModeV = am,
                .addressModeW = am,
                .minLod = 0.0f,
                .maxLod = is_mip ? 16.0f : 0.0f,
            };
            if (vkCreateSampler(v->device, &isci, NULL, &v->img_samplers[si]) != VK_SUCCESS) goto fail;
        }
    }

    /* Descriptor pool (supports up to 32 concurrent windows/popups x 2 frames-in-flight + dynamic shader UBOs) */
    VkDescriptorPoolSize pool_sz[3] = {
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 128u },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 512u },
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 16u },
    };
    VkDescriptorPoolCreateInfo dpci = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT,
        .maxSets = 420u,
        .poolSizeCount = 3u,
        .pPoolSizes = pool_sz,
    };
    if (vkCreateDescriptorPool(v->device, &dpci, NULL, &v->desc_pool) != VK_SUCCESS) goto fail;

    /* Dedicated image descriptor pool (up to 512 GPU textures x 3 sets + 128 dual-tex shader pairs x 2 frames) */
    {
        VkDescriptorPoolSize ip_sz[2] = {
            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3072u },
            { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1280u },
        };
        VkDescriptorPoolCreateInfo ipci = {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
            .flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT,
            .maxSets = 1792u,
            .poolSizeCount = 2u,
            .pPoolSizes = ip_sz,
        };
        if (vkCreateDescriptorPool(v->device, &ipci, NULL, &v->img_desc_pool) != VK_SUCCESS) goto fail;
    }

    /* SDF descriptor set layout (set 0): binding 0 = QuadBuf SSBO, 1 = u_atlas, 2 = u_blur */
    VkDescriptorSetLayoutBinding sdf_b[3] = {
        { 0u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1u, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, NULL },
        { 1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, NULL },
        { 2u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, NULL },
    };
    VkDescriptorSetLayoutCreateInfo dsl_sdf = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 3u,
        .pBindings = sdf_b,
    };
    if (vkCreateDescriptorSetLayout(v->device, &dsl_sdf, NULL, &v->sdf_dsl) != VK_SUCCESS) goto fail;

    /* Image descriptor set layout (set 1 for SDF): binding 0 = u_image */
    {
        VkDescriptorSetLayoutBinding img_b[1] = {
            { 0u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, NULL },
        };
        VkDescriptorSetLayoutCreateInfo dsl_img = {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
            .bindingCount = 1u,
            .pBindings = img_b,
        };
        if (vkCreateDescriptorSetLayout(v->device, &dsl_img, NULL, &v->img_dsl) != VK_SUCCESS) goto fail;
    }

    /* Blur/present descriptor set layout: binding 0 = u_src */
    VkDescriptorSetLayoutBinding blur_b[1] = {
        { 0u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, NULL },
    };
    VkDescriptorSetLayoutCreateInfo dsl_blur = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 1u,
        .pBindings = blur_b,
    };
    if (vkCreateDescriptorSetLayout(v->device, &dsl_blur, NULL, &v->blur_dsl) != VK_SUCCESS) goto fail;

    /* Custom shader descriptor set layout: binding 0 = dynamic 512B std140 UBO,
     * binding 1 = optional u_image, binding 2 = optional u_image_b */
    VkDescriptorSetLayoutBinding sh_b[3] = {
        { 0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1u,
          VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, NULL },
        { 1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u,
          VK_SHADER_STAGE_FRAGMENT_BIT, NULL },
        { 2u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u,
          VK_SHADER_STAGE_FRAGMENT_BIT, NULL },
    };
    VkDescriptorSetLayoutCreateInfo dsl_sh = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 3u,
        .pBindings = sh_b,
    };
    if (vkCreateDescriptorSetLayout(v->device, &dsl_sh, NULL, &v->shader_dsl) != VK_SUCCESS) goto fail;

    /* Pipeline layouts */
    VkDescriptorSetLayout sdf_set_layouts[2] = { v->sdf_dsl, v->img_dsl };
    VkPushConstantRange sdf_pcr = { VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(ig_vk_sdf_pc_t) };
    VkPipelineLayoutCreateInfo sdf_pli = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 2u, .pSetLayouts = sdf_set_layouts,
        .pushConstantRangeCount = 1u, .pPushConstantRanges = &sdf_pcr,
    };
    if (vkCreatePipelineLayout(v->device, &sdf_pli, NULL, &v->sdf_pl) != VK_SUCCESS) goto fail;

    VkPushConstantRange vec_pcr = { VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(ig_vk_vec_pc_t) };
    VkPipelineLayoutCreateInfo vec_pli = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .pushConstantRangeCount = 1u, .pPushConstantRanges = &vec_pcr,
    };
    if (vkCreatePipelineLayout(v->device, &vec_pli, NULL, &v->vec_pl) != VK_SUCCESS) goto fail;

    VkPushConstantRange blur_pcr = { VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(ig_vk_blur_pc_t) };
    VkPipelineLayoutCreateInfo blur_pli = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1u, .pSetLayouts = &v->blur_dsl,
        .pushConstantRangeCount = 1u, .pPushConstantRanges = &blur_pcr,
    };
    if (vkCreatePipelineLayout(v->device, &blur_pli, NULL, &v->blur_pl) != VK_SUCCESS) goto fail;

    VkPushConstantRange sh_pcr = {
        VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
        0u, sizeof(ig_vk_shader_pc_t)
    };
    VkPipelineLayoutCreateInfo sh_pli = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1u, .pSetLayouts = &v->shader_dsl,
        .pushConstantRangeCount = 1u, .pPushConstantRanges = &sh_pcr,
    };
    if (vkCreatePipelineLayout(v->device, &sh_pli, NULL, &v->shader_pl) != VK_SUCCESS) goto fail;

    v->shader_vs = vk_shader_mod_z(v->device, k_ui_shader_vert_spv_z, sizeof(k_ui_shader_vert_spv_z), k_ui_shader_vert_spv_raw_size);
    if (!v->shader_vs) goto fail;

    /* Common fixed-function state */
    VkPipelineInputAssemblyStateCreateInfo ia = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
    };
    VkPipelineViewportStateCreateInfo vp_st = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1u, .scissorCount = 1u,
    };
    VkPipelineRasterizationStateCreateInfo rs = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode = VK_CULL_MODE_NONE,
        .frontFace = VK_FRONT_FACE_CLOCKWISE,
        .lineWidth = 1.0f,
    };
    VkPipelineMultisampleStateCreateInfo ms_1x = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
    };
    VkPipelineMultisampleStateCreateInfo ms_scene = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = v->scene_samples,
    };
    VkDynamicState dyn_states[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dyn = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = 2u, .pDynamicStates = dyn_states,
    };
    VkPipelineColorBlendAttachmentState premul_blend = {
        .blendEnable = VK_TRUE,
        .srcColorBlendFactor = VK_BLEND_FACTOR_ONE,
        .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .colorBlendOp = VK_BLEND_OP_ADD,
        .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
        .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .alphaBlendOp = VK_BLEND_OP_ADD,
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                          VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
    };
    VkPipelineColorBlendAttachmentState no_blend = {
        .blendEnable = VK_FALSE,
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                          VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
    };
    VkPipelineColorBlendStateCreateInfo cb_premul = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1u, .pAttachments = &premul_blend,
    };
    VkPipelineColorBlendStateCreateInfo cb_none = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1u, .pAttachments = &no_blend,
    };
    VkPipelineVertexInputStateCreateInfo vi_empty = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
    };

    /* 1. SDF Pipeline */
    VkShaderModule sdf_vs = vk_shader_mod_z(v->device, k_ui_sdf_vert_spv_z, sizeof(k_ui_sdf_vert_spv_z), k_ui_sdf_vert_spv_raw_size);
    VkShaderModule sdf_fs = vk_shader_mod_z(v->device, k_ui_sdf_frag_spv_z, sizeof(k_ui_sdf_frag_spv_z), k_ui_sdf_frag_spv_raw_size);
    VkPipelineShaderStageCreateInfo sdf_stages[2] = {
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT,   .module = sdf_vs, .pName = "main" },
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = sdf_fs, .pName = "main" },
    };
    VkGraphicsPipelineCreateInfo gpi = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .stageCount = 2u, .pStages = sdf_stages,
        .pVertexInputState = &vi_empty, .pInputAssemblyState = &ia,
        .pViewportState = &vp_st, .pRasterizationState = &rs, .pMultisampleState = &ms_scene,
        .pColorBlendState = &cb_premul, .pDynamicState = &dyn,
        .layout = v->sdf_pl, .renderPass = v->rp_scene_clear,
    };
    VkResult pipe_res = (sdf_vs && sdf_fs)
                      ? vkCreateGraphicsPipelines(v->device, VK_NULL_HANDLE, 1u, &gpi, NULL, &v->sdf_pipe)
                      : VK_ERROR_INITIALIZATION_FAILED;
    if (sdf_vs) vkDestroyShaderModule(v->device, sdf_vs, NULL);
    if (sdf_fs) vkDestroyShaderModule(v->device, sdf_fs, NULL);
    if (pipe_res != VK_SUCCESS) goto fail;

    /* 2. Vector Pipeline */
    VkShaderModule vec_vs = vk_shader_mod_z(v->device, k_ui_vector_vert_spv_z, sizeof(k_ui_vector_vert_spv_z), k_ui_vector_vert_spv_raw_size);
    VkShaderModule vec_fs = vk_shader_mod_z(v->device, k_ui_vector_frag_spv_z, sizeof(k_ui_vector_frag_spv_z), k_ui_vector_frag_spv_raw_size);
    VkPipelineShaderStageCreateInfo vec_stages[2] = {
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT,   .module = vec_vs, .pName = "main" },
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = vec_fs, .pName = "main" },
    };
    VkVertexInputBindingDescription vbd = { 0u, sizeof(ig_vec_vtx_t), VK_VERTEX_INPUT_RATE_VERTEX };
    VkVertexInputAttributeDescription vad[2] = {
        { 0u, 0u, VK_FORMAT_R32G32_SFLOAT, 0u },
        { 1u, 0u, VK_FORMAT_R32G32B32A32_SFLOAT, 8u },
    };
    VkPipelineVertexInputStateCreateInfo vi_vec = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        .vertexBindingDescriptionCount = 1u, .pVertexBindingDescriptions = &vbd,
        .vertexAttributeDescriptionCount = 2u, .pVertexAttributeDescriptions = vad,
    };
    gpi.pStages = vec_stages;
    gpi.pVertexInputState = &vi_vec;
    gpi.layout = v->vec_pl;
    gpi.renderPass = v->rp_scene_clear;
    pipe_res = (vec_vs && vec_fs)
             ? vkCreateGraphicsPipelines(v->device, VK_NULL_HANDLE, 1u, &gpi, NULL, &v->vec_pipe)
             : VK_ERROR_INITIALIZATION_FAILED;
    if (vec_vs) vkDestroyShaderModule(v->device, vec_vs, NULL);
    if (vec_fs) vkDestroyShaderModule(v->device, vec_fs, NULL);
    if (pipe_res != VK_SUCCESS) goto fail;

    /* 3. Blur & Present Pipelines */
    VkShaderModule bl_vs = vk_shader_mod_z(v->device, k_ui_blur_vert_spv_z, sizeof(k_ui_blur_vert_spv_z), k_ui_blur_vert_spv_raw_size);
    VkShaderModule bl_fs = vk_shader_mod_z(v->device, k_ui_blur_frag_spv_z, sizeof(k_ui_blur_frag_spv_z), k_ui_blur_frag_spv_raw_size);
    VkPipelineShaderStageCreateInfo bl_stages[2] = {
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT,   .module = bl_vs, .pName = "main" },
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = bl_fs, .pName = "main" },
    };
    gpi.pStages = bl_stages;
    gpi.pVertexInputState = &vi_empty;
    gpi.pMultisampleState = &ms_1x;
    gpi.pColorBlendState = &cb_none;
    gpi.layout = v->blur_pl;
    bool bl_ok = (bl_vs != VK_NULL_HANDLE && bl_fs != VK_NULL_HANDLE);
    if (bl_ok) {
        gpi.renderPass = v->rp_blur;
        if (vkCreateGraphicsPipelines(v->device, VK_NULL_HANDLE, 1u, &gpi, NULL, &v->blur_pipe) != VK_SUCCESS) bl_ok = false;
    }
    if (bl_ok) {
        gpi.renderPass = v->rp_present_swap;
        if (vkCreateGraphicsPipelines(v->device, VK_NULL_HANDLE, 1u, &gpi, NULL, &v->present_swap_pipe) != VK_SUCCESS) bl_ok = false;
    }
    if (bl_ok) {
        gpi.renderPass = v->rp_present_off;
        if (vkCreateGraphicsPipelines(v->device, VK_NULL_HANDLE, 1u, &gpi, NULL, &v->present_off_pipe) != VK_SUCCESS) bl_ok = false;
    }
    if (bl_ok) {
        gpi.pMultisampleState = &ms_scene;
        gpi.pColorBlendState  = &cb_premul;
        gpi.renderPass        = v->rp_scene_clear;
        if (vkCreateGraphicsPipelines(v->device, VK_NULL_HANDLE, 1u, &gpi, NULL, &v->drs_blit_pipe) != VK_SUCCESS) bl_ok = false;
    }
    if (bl_vs) vkDestroyShaderModule(v->device, bl_vs, NULL);
    if (bl_fs) vkDestroyShaderModule(v->device, bl_fs, NULL);
    if (!bl_ok) goto fail;

    /* Double-buffered host-visible SSBO + VBO + IBO + Dynamic Custom Shader UBO */
    VkPhysicalDeviceProperties pdp;
    vkGetPhysicalDeviceProperties(v->phys, &pdp);
    uint32_t ubo_align = (uint32_t)pdp.limits.minUniformBufferOffsetAlignment;
    if (ubo_align < 64u) ubo_align = 64u;
    v->shader_ubo_stride = ((IG_SHADER_UBO_BYTES + ubo_align - 1u) / ubo_align) * ubo_align;

    VkMemoryPropertyFlags host_vis = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for (uint32_t fi = 0u; fi < IG_VK_FRAMES_IN_FLIGHT; fi++) {
        if (!vk_create_buf(v, (VkDeviceSize)IG_VK_MAX_QUADS * sizeof(ig_gpu_quad_t),
                           VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, host_vis,
                           &v->quad_buf[fi], &v->quad_mem[fi], (void **)&v->quad_map[fi]) ||
            !vk_create_buf(v, (VkDeviceSize)IG_VK_MAX_VEC_VERTS * sizeof(ig_vec_vtx_t),
                           VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, host_vis,
                           &v->vec_vtx_buf[fi], &v->vec_vtx_mem[fi], (void **)&v->vec_vtx_map[fi]) ||
            !vk_create_buf(v, (VkDeviceSize)IG_VK_MAX_VEC_INDICES * sizeof(uint32_t),
                           VK_BUFFER_USAGE_INDEX_BUFFER_BIT, host_vis,
                           &v->vec_idx_buf[fi], &v->vec_idx_mem[fi], (void **)&v->vec_idx_map[fi]) ||
            !vk_create_buf(v, (VkDeviceSize)IG_VK_MAX_SHADER_DRAWS * (VkDeviceSize)v->shader_ubo_stride,
                           VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, host_vis,
                           &v->shader_ubo_buf[fi], &v->shader_ubo_mem[fi], (void **)&v->shader_ubo_map[fi])) {
            goto fail;
        }
    }
    /* 1x1 white fallback RGBA8 texture for unbound u_image slots */
    if (!vk_create_img2d(v, 1u, 1u, VK_FORMAT_R8G8B8A8_UNORM,
                         VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                         &v->white_img, &v->white_mem, &v->white_view)) {
        goto fail;
    }
    {
        VkBuffer wb = VK_NULL_HANDLE;
        VkDeviceMemory wm = VK_NULL_HANDLE;
        void *wmap = NULL;
        if (!vk_create_buf(v, 4u, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, host_vis, &wb, &wm, &wmap)) goto fail;
        uint8_t white_px[4] = { 255u, 255u, 255u, 255u };
        memcpy(wmap, white_px, 4u);
        vkUnmapMemory(v->device, wm);

        vkResetFences(v->device, 1u, &v->upload_fence);
        vkResetCommandBuffer(v->upload_cmd, 0u);
        VkCommandBufferBeginInfo ubbi = {
            .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
            .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
        };
        vkBeginCommandBuffer(v->upload_cmd, &ubbi);
        vk_barrier_img(v->upload_cmd, v->white_img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                       0u, VK_ACCESS_TRANSFER_WRITE_BIT,
                       VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkBufferImageCopy wbic = {
            .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u },
            .imageExtent = { 1u, 1u, 1u },
        };
        vkCmdCopyBufferToImage(v->upload_cmd, wb, v->white_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &wbic);
        vk_barrier_img(v->upload_cmd, v->white_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                       VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                       VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        vkEndCommandBuffer(v->upload_cmd);
        VkSubmitInfo usi = { .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1u, .pCommandBuffers = &v->upload_cmd };
        if (vkQueueSubmit(v->queue, 1u, &usi, v->upload_fence) == VK_SUCCESS) {
            vkWaitForFences(v->device, 1u, &v->upload_fence, VK_TRUE, UINT64_MAX);
        }
        vkDestroyBuffer(v->device, wb, NULL);
        vkFreeMemory(v->device, wm, NULL);
    }

    {
        VkDescriptorSetAllocateInfo wai = {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = v->desc_pool,
            .descriptorSetCount = 1u,
            .pSetLayouts = &v->img_dsl,
        };
        if (vkAllocateDescriptorSets(v->device, &wai, &v->white_img_ds) != VK_SUCCESS) goto fail;
        VkDescriptorImageInfo wii = { v->linear_sampler, v->white_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkWriteDescriptorSet ww = {
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .dstSet = v->white_img_ds, .dstBinding = 0u, .descriptorCount = 1u,
            .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &wii,
        };
        vkUpdateDescriptorSets(v->device, 1u, &ww, 0u, NULL);
    }

    {
        VkDescriptorSetLayout sh_layouts[IG_VK_FRAMES_IN_FLIGHT] = { v->shader_dsl, v->shader_dsl };
        VkDescriptorSetAllocateInfo sh_ai = {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = v->desc_pool,
            .descriptorSetCount = IG_VK_FRAMES_IN_FLIGHT,
            .pSetLayouts = sh_layouts,
        };
        if (vkAllocateDescriptorSets(v->device, &sh_ai, v->shader_ds) != VK_SUCCESS) goto fail;
        VkDescriptorBufferInfo sbi0 = { v->shader_ubo_buf[0], 0u, IG_SHADER_UBO_BYTES };
        VkDescriptorBufferInfo sbi1 = { v->shader_ubo_buf[1], 0u, IG_SHADER_UBO_BYTES };
        VkDescriptorImageInfo  wii  = { v->linear_sampler, v->white_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkWriteDescriptorSet sw[6] = {
            { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = v->shader_ds[0],
              .dstBinding = 0u, .descriptorCount = 1u,
              .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, .pBufferInfo = &sbi0 },
            { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = v->shader_ds[0],
              .dstBinding = 1u, .descriptorCount = 1u,
              .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &wii },
            { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = v->shader_ds[0],
              .dstBinding = 2u, .descriptorCount = 1u,
              .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &wii },
            { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = v->shader_ds[1],
              .dstBinding = 0u, .descriptorCount = 1u,
              .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, .pBufferInfo = &sbi1 },
            { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = v->shader_ds[1],
              .dstBinding = 1u, .descriptorCount = 1u,
              .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &wii },
            { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = v->shader_ds[1],
              .dstBinding = 2u, .descriptorCount = 1u,
              .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &wii },
        };
        vkUpdateDescriptorSets(v->device, 6u, sw, 0u, NULL);
    }

    /* R8 glyph atlas texture + staging buffer */
    if (!vk_create_img2d(v, IG_ATLAS_W, IG_ATLAS_H, VK_FORMAT_R8_UNORM,
                         VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                         &v->atlas_img, &v->atlas_mem, &v->atlas_view) ||
        !vk_create_buf(v, (VkDeviceSize)IG_ATLAS_W * (VkDeviceSize)IG_ATLAS_H,
                       VK_BUFFER_USAGE_TRANSFER_SRC_BIT, host_vis,
                       &v->atlas_stage_buf, &v->atlas_stage_mem, (void **)&v->atlas_stage_map)) {
        goto fail;
    }
    memset(v->atlas_stage_map, 0, (size_t)IG_ATLAS_W * (size_t)IG_ATLAS_H);
    return true;

fail:
    ig_vk_destroy(v);
    return false;
}

void ig_vk_set_text_atlas(ig_vk_t *v, ig_text_atlas_t *atlas) {
    if (v) v->text_atlas = atlas;
}

/* ==================== Per-Surface Targets & Descriptors ==================== */

static void surf_destroy_postfx(ig_vk_t *v, ig_vk_surf_t *s) {
    if (!v || !v->device || !s) return;
    if (s->scene_fb)        { vkDestroyFramebuffer(v->device, s->scene_fb, NULL);        s->scene_fb = VK_NULL_HANDLE; }
    if (s->scene_msaa_view) { vkDestroyImageView(v->device, s->scene_msaa_view, NULL);   s->scene_msaa_view = VK_NULL_HANDLE; }
    if (s->scene_msaa_img)  { vkDestroyImage(v->device, s->scene_msaa_img, NULL);        s->scene_msaa_img = VK_NULL_HANDLE; }
    if (s->scene_msaa_mem)  { vkFreeMemory(v->device, s->scene_msaa_mem, NULL);          s->scene_msaa_mem = VK_NULL_HANDLE; }
    if (s->scene_view)      { vkDestroyImageView(v->device, s->scene_view, NULL);        s->scene_view = VK_NULL_HANDLE; }
    if (s->scene_img)       { vkDestroyImage(v->device, s->scene_img, NULL);             s->scene_img = VK_NULL_HANDLE; }
    if (s->scene_mem)       { vkFreeMemory(v->device, s->scene_mem, NULL);               s->scene_mem = VK_NULL_HANDLE; }

    if (s->half_fb)    { vkDestroyFramebuffer(v->device, s->half_fb, NULL);    s->half_fb = VK_NULL_HANDLE; }
    if (s->half_view)  { vkDestroyImageView(v->device, s->half_view, NULL);    s->half_view = VK_NULL_HANDLE; }
    if (s->half_img)   { vkDestroyImage(v->device, s->half_img, NULL);         s->half_img = VK_NULL_HANDLE; }
    if (s->half_mem)   { vkFreeMemory(v->device, s->half_mem, NULL);           s->half_mem = VK_NULL_HANDLE; }

    if (s->quarter_fb)   { vkDestroyFramebuffer(v->device, s->quarter_fb, NULL); s->quarter_fb = VK_NULL_HANDLE; }
    if (s->quarter_view) { vkDestroyImageView(v->device, s->quarter_view, NULL); s->quarter_view = VK_NULL_HANDLE; }
    if (s->quarter_img)  { vkDestroyImage(v->device, s->quarter_img, NULL);      s->quarter_img = VK_NULL_HANDLE; }
    if (s->quarter_mem)  { vkFreeMemory(v->device, s->quarter_mem, NULL);        s->quarter_mem = VK_NULL_HANDLE; }

    if (s->drs_fb)       { vkDestroyFramebuffer(v->device, s->drs_fb, NULL);     s->drs_fb = VK_NULL_HANDLE; }
    if (s->drs_view)     { vkDestroyImageView(v->device, s->drs_view, NULL);     s->drs_view = VK_NULL_HANDLE; }
    if (s->drs_img)      { vkDestroyImage(v->device, s->drs_img, NULL);          s->drs_img = VK_NULL_HANDLE; }
    if (s->drs_mem)      { vkFreeMemory(v->device, s->drs_mem, NULL);            s->drs_mem = VK_NULL_HANDLE; }

    if (s->off_fb)       { vkDestroyFramebuffer(v->device, s->off_fb, NULL);   s->off_fb = VK_NULL_HANDLE; }
    if (s->off_view)     { vkDestroyImageView(v->device, s->off_view, NULL);   s->off_view = VK_NULL_HANDLE; }
    if (s->off_img)      { vkDestroyImage(v->device, s->off_img, NULL);        s->off_img = VK_NULL_HANDLE; }
    if (s->off_mem)      { vkFreeMemory(v->device, s->off_mem, NULL);          s->off_mem = VK_NULL_HANDLE; }
    if (s->readback_buf) { vkDestroyBuffer(v->device, s->readback_buf, NULL);  s->readback_buf = VK_NULL_HANDLE; }
    if (s->readback_mem) { vkFreeMemory(v->device, s->readback_mem, NULL);     s->readback_mem = VK_NULL_HANDLE; }
}

static bool surf_update_descriptors(ig_vk_t *v, ig_vk_surf_t *s) {
    if (!s->sdf_ds[0]) {
        VkDescriptorSetLayout layouts[6] = {
            v->sdf_dsl, v->sdf_dsl, v->blur_dsl, v->blur_dsl, v->blur_dsl, v->blur_dsl
        };
        VkDescriptorSet sets[6];
        VkDescriptorSetAllocateInfo ai = {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = v->desc_pool,
            .descriptorSetCount = 6u,
            .pSetLayouts = layouts,
        };
        if (vkAllocateDescriptorSets(v->device, &ai, sets) != VK_SUCCESS) return false;
        s->sdf_ds[0]       = sets[0];
        s->sdf_ds[1]       = sets[1];
        s->blur_scene_ds   = sets[2];
        s->blur_half_ds    = sets[3];
        s->blur_quarter_ds = sets[4];
        s->blur_drs_ds     = sets[5];
    }

    VkDescriptorBufferInfo qbi0 = { v->quad_buf[0], 0u, VK_WHOLE_SIZE };
    VkDescriptorBufferInfo qbi1 = { v->quad_buf[1], 0u, VK_WHOLE_SIZE };
    VkDescriptorImageInfo ati = { v->linear_sampler, v->atlas_view,   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo hbi = { v->linear_sampler, s->half_view,    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo sci = { v->linear_sampler, s->scene_view,   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo qti = { v->linear_sampler, s->quarter_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo dri = { v->linear_sampler, s->drs_view,     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };

    VkWriteDescriptorSet writes[10] = {
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = s->sdf_ds[0], .dstBinding = 0u, .descriptorCount = 1u, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &qbi0 },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = s->sdf_ds[0], .dstBinding = 1u, .descriptorCount = 1u, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &ati },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = s->sdf_ds[0], .dstBinding = 2u, .descriptorCount = 1u, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &hbi },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = s->sdf_ds[1], .dstBinding = 0u, .descriptorCount = 1u, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &qbi1 },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = s->sdf_ds[1], .dstBinding = 1u, .descriptorCount = 1u, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &ati },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = s->sdf_ds[1], .dstBinding = 2u, .descriptorCount = 1u, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &hbi },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = s->blur_scene_ds,   .dstBinding = 0u, .descriptorCount = 1u, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &sci },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = s->blur_half_ds,    .dstBinding = 0u, .descriptorCount = 1u, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &hbi },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = s->blur_quarter_ds, .dstBinding = 0u, .descriptorCount = 1u, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &qti },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = s->blur_drs_ds,     .dstBinding = 0u, .descriptorCount = 1u, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &dri },
    };
    vkUpdateDescriptorSets(v->device, 10u, writes, 0u, NULL);
    return true;
}

static bool surf_create_postfx(ig_vk_t *v, ig_vk_surf_t *s, uint32_t w, uint32_t h) {
    surf_destroy_postfx(v, s);
    s->width     = w > 0u ? w : 1u;
    s->height    = h > 0u ? h : 1u;
    s->half_w    = s->width  > 1u ? (s->width  / 2u) : 1u;
    s->half_h    = s->height > 1u ? (s->height / 2u) : 1u;
    s->quarter_w = s->half_w > 1u ? (s->half_w / 2u) : 1u;
    s->quarter_h = s->half_h > 1u ? (s->half_h / 2u) : 1u;

    VkImageUsageFlags rt_usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    if (!vk_create_img2d(v, s->width, s->height, VK_FORMAT_R16G16B16A16_SFLOAT, rt_usage,
                         &s->scene_img, &s->scene_mem, &s->scene_view) ||
        !vk_create_img2d(v, s->half_w, s->half_h, VK_FORMAT_R16G16B16A16_SFLOAT, rt_usage,
                         &s->half_img, &s->half_mem, &s->half_view) ||
        !vk_create_img2d(v, s->quarter_w, s->quarter_h, VK_FORMAT_R16G16B16A16_SFLOAT, rt_usage,
                         &s->quarter_img, &s->quarter_mem, &s->quarter_view) ||
        !vk_create_img2d(v, s->width, s->height, VK_FORMAT_R16G16B16A16_SFLOAT, rt_usage,
                         &s->drs_img, &s->drs_mem, &s->drs_view)) {
        return false;
    }

    if (v->scene_samples > VK_SAMPLE_COUNT_1_BIT) {
        if (!vk_create_img2d_ms(v, s->width, s->height, VK_FORMAT_R16G16B16A16_SFLOAT,
                                v->scene_samples, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
                                &s->scene_msaa_img, &s->scene_msaa_mem, &s->scene_msaa_view)) {
            return false;
        }
        VkImageView views[2] = { s->scene_msaa_view, s->scene_view };
        s->scene_fb = vk_make_fb_views(v->device, v->rp_scene_clear, views, 2u, s->width, s->height);
    } else {
        s->scene_fb = vk_make_fb(v->device, v->rp_scene_clear, s->scene_view, s->width, s->height);
    }
    s->half_fb    = vk_make_fb(v->device, v->rp_blur,      s->half_view,    s->half_w,    s->half_h);
    s->quarter_fb = vk_make_fb(v->device, v->rp_blur,      s->quarter_view, s->quarter_w, s->quarter_h);
    s->drs_fb     = vk_make_fb(v->device, v->rp_drs_clear, s->drs_view,     s->width,     s->height);

    if (s->headless) {
        if (!vk_create_img2d(v, s->width, s->height, VK_FORMAT_R8G8B8A8_UNORM,
                             VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                             &s->off_img, &s->off_mem, &s->off_view)) {
            return false;
        }
        s->off_fb = vk_make_fb(v->device, v->rp_present_off, s->off_view, s->width, s->height);
        VkDeviceSize rsz = (VkDeviceSize)s->width * (VkDeviceSize)s->height * 4u;
        if (!vk_create_buf(v, rsz, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                           &s->readback_buf, &s->readback_mem, NULL)) {
            return false;
        }
    }

    /* Transition half/quarter once so binding half_view in sdf_ds is valid even before first blur */
    vkWaitForFences(v->device, IG_VK_FRAMES_IN_FLIGHT, v->fences, VK_TRUE, UINT64_MAX);
    vkResetFences(v->device, 1u, &v->fences[0]);
    vkResetCommandBuffer(v->cmds[0], 0u);
    VkCommandBufferBeginInfo bi = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    vkBeginCommandBuffer(v->cmds[0], &bi);
    vk_barrier_img(v->cmds[0], s->half_img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   0u, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    vk_barrier_img(v->cmds[0], s->quarter_img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   0u, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    vk_barrier_img(v->cmds[0], s->drs_img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   0u, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    vkEndCommandBuffer(v->cmds[0]);
    VkSubmitInfo si = { .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1u, .pCommandBuffers = &v->cmds[0] };
    if (vkQueueSubmit(v->queue, 1u, &si, v->fences[0]) != VK_SUCCESS) {
        vkDestroyFence(v->device, v->fences[0], NULL);
        VkFenceCreateInfo fci = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT };
        (void)vkCreateFence(v->device, &fci, NULL, &v->fences[0]);
        return false;
    }
    vkWaitForFences(v->device, 1u, &v->fences[0], VK_TRUE, UINT64_MAX);

    return surf_update_descriptors(v, s);
}

bool ig_vk_surf_resize(ig_vk_t *v, ig_vk_surf_t *s, uint32_t w, uint32_t h) {
    if (!v || !v->device || !s) return false;
    if (w < 1u) w = 1u;
    if (h < 1u) h = 1u;
    vkDeviceWaitIdle(v->device);

    if (s->headless) {
        s->minimized = false;
        return surf_create_postfx(v, s, w, h);
    }

    VkSurfaceCapabilitiesKHR caps;
    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(v->phys, s->surface, &caps) != VK_SUCCESS) {
        return false;
    }
    if (caps.maxImageExtent.width == 0u || caps.maxImageExtent.height == 0u) {
        s->minimized = true;
        return false;
    }
    s->minimized = false;
    if (w < caps.minImageExtent.width)  w = caps.minImageExtent.width;
    if (w > caps.maxImageExtent.width)  w = caps.maxImageExtent.width;
    if (h < caps.minImageExtent.height) h = caps.minImageExtent.height;
    if (h > caps.maxImageExtent.height) h = caps.maxImageExtent.height;
    if (w < 1u) w = 1u;
    if (h < 1u) h = 1u;

    if (!surf_create_postfx(v, s, w, h)) return false;

    for (uint32_t i = 0u; i < IG_VK_MAX_SWAP_IMAGES; i++) {
        if (s->swap_fbs[i])   { vkDestroyFramebuffer(v->device, s->swap_fbs[i], NULL); s->swap_fbs[i] = VK_NULL_HANDLE; }
        if (s->swap_views[i]) { vkDestroyImageView(v->device, s->swap_views[i], NULL); s->swap_views[i] = VK_NULL_HANDLE; }
        if (s->sem_done[i])   { vkDestroySemaphore(v->device, s->sem_done[i], NULL); s->sem_done[i] = VK_NULL_HANDLE; }
        s->swap_images[i] = VK_NULL_HANDLE;
    }
    s->swap_count = 0u;
    VkSwapchainKHR old_sc = s->swapchain;

    uint32_t img_count = caps.minImageCount + 1u;
    if (caps.maxImageCount > 0u && img_count > caps.maxImageCount) img_count = caps.maxImageCount;
    if (img_count > IG_VK_MAX_SWAP_IMAGES) img_count = IG_VK_MAX_SWAP_IMAGES;

    VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    if (s->transparent) {
        if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR) {
            alpha = VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR;
        } else if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR) {
            alpha = VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR;
        } else if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR) {
            alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        } else if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR) {
            alpha = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
        }
    } else {
        if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR) {
            alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        } else if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR) {
            alpha = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
        } else if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR) {
            alpha = VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR;
        } else if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR) {
            alpha = VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR;
        }
    }

    VkPresentModeKHR pm = VK_PRESENT_MODE_FIFO_KHR;
    uint32_t pm_cnt = 0u;
    vkGetPhysicalDeviceSurfacePresentModesKHR(v->phys, s->surface, &pm_cnt, NULL);
    if (pm_cnt > 0u) {
        VkPresentModeKHR pms[16];
        if (pm_cnt > 16u) pm_cnt = 16u;
        vkGetPhysicalDeviceSurfacePresentModesKHR(v->phys, s->surface, &pm_cnt, pms);
        for (uint32_t i = 0u; i < pm_cnt; i++) {
            if (pms[i] == VK_PRESENT_MODE_MAILBOX_KHR) { pm = VK_PRESENT_MODE_MAILBOX_KHR; break; }
        }
    }

    s->swap_transfer_src = (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0u;
    VkImageUsageFlags swap_usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                   (s->swap_transfer_src ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0u);

    VkSwapchainCreateInfoKHR sci = {
        .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
        .surface = s->surface,
        .minImageCount = img_count,
        .imageFormat = v->swap_fmt,
        .imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR,
        .imageExtent = { w, h },
        .imageArrayLayers = 1u,
        .imageUsage = swap_usage,
        .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .preTransform = caps.currentTransform,
        .compositeAlpha = alpha,
        .presentMode = pm,
        .clipped = VK_TRUE,
        .oldSwapchain = old_sc,
    };
    VkSwapchainKHR new_sc = VK_NULL_HANDLE;
    if (vkCreateSwapchainKHR(v->device, &sci, NULL, &new_sc) != VK_SUCCESS) {
        s->swapchain_out_of_date = true;
        return false;
    }
    s->swapchain = new_sc;
    if (old_sc) vkDestroySwapchainKHR(v->device, old_sc, NULL);

    uint32_t sc_cnt = 0u;
    vkGetSwapchainImagesKHR(v->device, s->swapchain, &sc_cnt, NULL);
    if (sc_cnt > IG_VK_MAX_SWAP_IMAGES) sc_cnt = IG_VK_MAX_SWAP_IMAGES;
    if (sc_cnt == 0u) {
        s->swapchain_out_of_date = true;
        return false;
    }
    vkGetSwapchainImagesKHR(v->device, s->swapchain, &sc_cnt, s->swap_images);
    s->swap_count = sc_cnt;

    VkSemaphoreCreateInfo sem_ci = { .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
    for (uint32_t i = 0u; i < s->swap_count; i++) {
        VkImageViewCreateInfo vi = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image = s->swap_images[i],
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = v->swap_fmt,
            .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u },
        };
        if (vkCreateImageView(v->device, &vi, NULL, &s->swap_views[i]) != VK_SUCCESS) return false;
        s->swap_fbs[i] = vk_make_fb(v->device, v->rp_present_swap, s->swap_views[i], w, h);
        if (!s->swap_fbs[i]) return false;
        if (vkCreateSemaphore(v->device, &sem_ci, NULL, &s->sem_done[i]) != VK_SUCCESS) return false;
    }
    s->swapchain_out_of_date = false;
    return true;
}

bool ig_vk_surf_init_wayland_ex(ig_vk_t *v, ig_vk_surf_t *s,
                                 struct wl_display *wl_dpy, struct wl_surface *wl_surf,
                                 uint32_t phys_w, uint32_t phys_h, bool transparent) {
    if (!v || !s || !wl_dpy || !wl_surf) return false;
    memset(s, 0, sizeof(*s));
    s->headless    = false;
    s->transparent = transparent;
    VkWaylandSurfaceCreateInfoKHR wci = {
        .sType = VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR,
        .display = wl_dpy,
        .surface = wl_surf,
    };
    if (vkCreateWaylandSurfaceKHR(v->instance, &wci, NULL, &s->surface) != VK_SUCCESS) return false;
    return ig_vk_surf_resize(v, s, phys_w, phys_h);
}

bool ig_vk_surf_init_wayland(ig_vk_t *v, ig_vk_surf_t *s,
                              struct wl_display *wl_dpy, struct wl_surface *wl_surf,
                              uint32_t phys_w, uint32_t phys_h) {
    return ig_vk_surf_init_wayland_ex(v, s, wl_dpy, wl_surf, phys_w, phys_h, false);
}

bool ig_vk_surf_init_headless_ex(ig_vk_t *v, ig_vk_surf_t *s,
                                  uint32_t phys_w, uint32_t phys_h, bool transparent) {
    if (!v || !s) return false;
    memset(s, 0, sizeof(*s));
    s->headless    = true;
    s->transparent = transparent;
    return ig_vk_surf_resize(v, s, phys_w, phys_h);
}

bool ig_vk_surf_init_headless(ig_vk_t *v, ig_vk_surf_t *s, uint32_t phys_w, uint32_t phys_h) {
    return ig_vk_surf_init_headless_ex(v, s, phys_w, phys_h, false);
}

void ig_vk_surf_destroy(ig_vk_t *v, ig_vk_surf_t *s) {
    if (!v || !v->device || !s) return;
    vkDeviceWaitIdle(v->device);
    surf_destroy_postfx(v, s);
    for (uint32_t i = 0u; i < IG_VK_MAX_SWAP_IMAGES; i++) {
        if (s->swap_fbs[i])   vkDestroyFramebuffer(v->device, s->swap_fbs[i], NULL);
        if (s->swap_views[i]) vkDestroyImageView(v->device, s->swap_views[i], NULL);
        if (s->sem_done[i])   vkDestroySemaphore(v->device, s->sem_done[i], NULL);
    }
    if (s->swapchain) vkDestroySwapchainKHR(v->device, s->swapchain, NULL);
    if (s->surface)   vkDestroySurfaceKHR(v->instance, s->surface, NULL);
    if (s->sdf_ds[0]) {
        VkDescriptorSet sets[6] = {
            s->sdf_ds[0], s->sdf_ds[1], s->blur_scene_ds, s->blur_half_ds, s->blur_quarter_ds, s->blur_drs_ds
        };
        vkFreeDescriptorSets(v->device, v->desc_pool, 6u, sets);
    }
    memset(s, 0, sizeof(*s));
}

void ig_vk_destroy(ig_vk_t *v) {
    if (!v) return;
    if (v->device) {
        vkDeviceWaitIdle(v->device);
        if (v->atlas_stage_buf) vkDestroyBuffer(v->device, v->atlas_stage_buf, NULL);
        if (v->atlas_stage_mem) vkFreeMemory(v->device, v->atlas_stage_mem, NULL);
        if (v->atlas_view)      vkDestroyImageView(v->device, v->atlas_view, NULL);
        if (v->atlas_img)       vkDestroyImage(v->device, v->atlas_img, NULL);
        if (v->atlas_mem)       vkFreeMemory(v->device, v->atlas_mem, NULL);
        if (v->color_atlas_stage_buf) vkDestroyBuffer(v->device, v->color_atlas_stage_buf, NULL);
        if (v->color_atlas_stage_mem) vkFreeMemory(v->device, v->color_atlas_stage_mem, NULL);
        if (v->color_atlas_view)      vkDestroyImageView(v->device, v->color_atlas_view, NULL);
        if (v->color_atlas_img)       vkDestroyImage(v->device, v->color_atlas_img, NULL);
        if (v->color_atlas_mem)       vkFreeMemory(v->device, v->color_atlas_mem, NULL);
        if (v->linear_sampler)  vkDestroySampler(v->device, v->linear_sampler, NULL);
        for (uint32_t si = 0u; si < 6u; si++) {
            if (v->img_samplers[si]) vkDestroySampler(v->device, v->img_samplers[si], NULL);
        }

        if (v->images) {
            for (uint32_t ii = 0u; ii < v->image_count; ii++) {
                ig_vk_image_t *im = &v->images[ii];
                if (!im->alive) continue;
                if (im->owns_view && im->view)   vkDestroyImageView(v->device, im->view, NULL);
                if (im->owns_image && im->img)   vkDestroyImage(v->device, im->img, NULL);
                if (im->owns_mem && im->mem)     vkFreeMemory(v->device, im->mem, NULL);
                if (im->owned_fd >= 0)           close(im->owned_fd);
            }
            free(v->images);
            v->images = NULL;
            v->image_count = v->image_cap = 0u;
        }
        if (v->white_view)      vkDestroyImageView(v->device, v->white_view, NULL);
        if (v->white_img)       vkDestroyImage(v->device, v->white_img, NULL);
        if (v->white_mem)       vkFreeMemory(v->device, v->white_mem, NULL);

        for (uint32_t fi = 0u; fi < IG_VK_FRAMES_IN_FLIGHT; fi++) {
            if (v->quad_buf[fi])       vkDestroyBuffer(v->device, v->quad_buf[fi], NULL);
            if (v->quad_mem[fi])       vkFreeMemory(v->device, v->quad_mem[fi], NULL);
            if (v->vec_vtx_buf[fi])    vkDestroyBuffer(v->device, v->vec_vtx_buf[fi], NULL);
            if (v->vec_vtx_mem[fi])    vkFreeMemory(v->device, v->vec_vtx_mem[fi], NULL);
            if (v->vec_idx_buf[fi])    vkDestroyBuffer(v->device, v->vec_idx_buf[fi], NULL);
            if (v->vec_idx_mem[fi])    vkFreeMemory(v->device, v->vec_idx_mem[fi], NULL);
            if (v->shader_ubo_buf[fi]) vkDestroyBuffer(v->device, v->shader_ubo_buf[fi], NULL);
            if (v->shader_ubo_mem[fi]) vkFreeMemory(v->device, v->shader_ubo_mem[fi], NULL);
        }

        for (uint32_t si = 0u; si < v->shader_cache_count; si++) {
            if (v->shaders[si].pipeline)    vkDestroyPipeline(v->device, v->shaders[si].pipeline, NULL);
            if (v->shaders[si].pipeline_1x) vkDestroyPipeline(v->device, v->shaders[si].pipeline_1x, NULL);
        }
        if (v->shader_vs)         vkDestroyShaderModule(v->device, v->shader_vs, NULL);
        if (v->sdf_pipe)          vkDestroyPipeline(v->device, v->sdf_pipe, NULL);
        if (v->vec_pipe)          vkDestroyPipeline(v->device, v->vec_pipe, NULL);
        if (v->blur_pipe)         vkDestroyPipeline(v->device, v->blur_pipe, NULL);
        if (v->drs_blit_pipe)     vkDestroyPipeline(v->device, v->drs_blit_pipe, NULL);
        if (v->present_swap_pipe) vkDestroyPipeline(v->device, v->present_swap_pipe, NULL);
        if (v->present_off_pipe)  vkDestroyPipeline(v->device, v->present_off_pipe, NULL);
        if (v->sdf_pl)            vkDestroyPipelineLayout(v->device, v->sdf_pl, NULL);
        if (v->vec_pl)            vkDestroyPipelineLayout(v->device, v->vec_pl, NULL);
        if (v->blur_pl)           vkDestroyPipelineLayout(v->device, v->blur_pl, NULL);
        if (v->shader_pl)         vkDestroyPipelineLayout(v->device, v->shader_pl, NULL);
        if (v->sdf_dsl)           vkDestroyDescriptorSetLayout(v->device, v->sdf_dsl, NULL);
        if (v->img_dsl)           vkDestroyDescriptorSetLayout(v->device, v->img_dsl, NULL);
        if (v->blur_dsl)          vkDestroyDescriptorSetLayout(v->device, v->blur_dsl, NULL);
        if (v->shader_dsl)        vkDestroyDescriptorSetLayout(v->device, v->shader_dsl, NULL);
        if (v->img_desc_pool)     vkDestroyDescriptorPool(v->device, v->img_desc_pool, NULL);
        if (v->desc_pool)         vkDestroyDescriptorPool(v->device, v->desc_pool, NULL);

        if (v->rp_scene_clear)       vkDestroyRenderPass(v->device, v->rp_scene_clear, NULL);
        if (v->rp_scene_load)        vkDestroyRenderPass(v->device, v->rp_scene_load, NULL);
        if (v->rp_scene_clear_final) vkDestroyRenderPass(v->device, v->rp_scene_clear_final, NULL);
        if (v->rp_scene_load_final)  vkDestroyRenderPass(v->device, v->rp_scene_load_final, NULL);
        if (v->rp_blur)              vkDestroyRenderPass(v->device, v->rp_blur, NULL);
        if (v->rp_drs_clear)         vkDestroyRenderPass(v->device, v->rp_drs_clear, NULL);
        if (v->rp_present_swap) vkDestroyRenderPass(v->device, v->rp_present_swap, NULL);
        if (v->rp_present_off)  vkDestroyRenderPass(v->device, v->rp_present_off, NULL);

        for (uint32_t fi = 0u; fi < IG_VK_FRAMES_IN_FLIGHT; fi++) {
            if (v->sem_avail[fi]) vkDestroySemaphore(v->device, v->sem_avail[fi], NULL);
            if (v->fences[fi])    vkDestroyFence(v->device, v->fences[fi], NULL);
        }
        if (v->upload_fence) vkDestroyFence(v->device, v->upload_fence, NULL);
        if (v->cmd_pool)  vkDestroyCommandPool(v->device, v->cmd_pool, NULL);
        vkDestroyDevice(v->device, NULL);
    }
    if (v->instance) vkDestroyInstance(v->instance, NULL);
    memset(v, 0, sizeof(*v));
}

/* ==================== Direct-to-Metal GPU Image & External Surface Pool ==================== */

static ig_vk_image_t *vk_find_image(ig_vk_t *v, uint32_t image_id) {
    if (!v || image_id == 0u || !v->images) return NULL;
    for (uint32_t i = 0u; i < v->image_count; i++) {
        if (v->images[i].alive && v->images[i].image_id == image_id) {
            return &v->images[i];
        }
    }
    return NULL;
}

static ig_vk_image_t *vk_alloc_image_slot(ig_vk_t *v) {
    for (uint32_t i = 0u; i < v->image_count; i++) {
        if (!v->images[i].alive) {
            memset(&v->images[i], 0, sizeof(v->images[i]));
            v->images[i].owned_fd = -1;
            return &v->images[i];
        }
    }
    if (v->image_count >= v->image_cap) {
        uint32_t ncap = v->image_cap ? v->image_cap * 2u : 32u;
        if (ncap > 512u) ncap = 512u;
        if (v->image_count >= ncap) return NULL;
        ig_vk_image_t *ni = (ig_vk_image_t *)realloc(v->images, (size_t)ncap * sizeof(ig_vk_image_t));
        if (!ni) return NULL;
        v->images    = ni;
        v->image_cap = ncap;
    }
    ig_vk_image_t *slot = &v->images[v->image_count++];
    memset(slot, 0, sizeof(*slot));
    slot->owned_fd = -1;
    return slot;
}

static VkSampler vk_pick_image_sampler(const ig_vk_t *v, uint32_t flags, uint32_t mip_levels) {
    bool is_near   = (flags & IG_IMAGE_NEAREST) != 0u;
    bool is_repeat = (flags & IG_IMAGE_REPEAT) != 0u;
    if (mip_levels > 1u && !is_near) {
        return v->img_samplers[is_repeat ? 5u : 4u];
    }
    if (is_near) {
        return v->img_samplers[is_repeat ? 3u : 2u];
    }
    return v->img_samplers[is_repeat ? 1u : 0u];
}

static uint32_t vk_calc_mip_levels(ig_vk_t *v, uint32_t w, uint32_t h, VkFormat fmt, uint32_t flags) {
    if ((flags & IG_IMAGE_MIPMAP) == 0u || (w <= 1u && h <= 1u)) return 1u;
    VkFormatProperties fp;
    vkGetPhysicalDeviceFormatProperties(v->phys, fmt, &fp);
    VkFormatFeatureFlags req = VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT |
                               VK_FORMAT_FEATURE_BLIT_SRC_BIT |
                               VK_FORMAT_FEATURE_BLIT_DST_BIT;
    if ((fp.optimalTilingFeatures & req) != req) return 1u;
    uint32_t m = w > h ? w : h;
    uint32_t lvls = 1u;
    while (m > 1u && lvls < 16u) {
        m >>= 1u;
        lvls++;
    }
    return lvls;
}

static bool vk_create_img2d_mips(ig_vk_t *v, uint32_t w, uint32_t h, uint32_t mip_levels,
                                 VkFormat fmt, VkImageUsageFlags usage,
                                 VkImage *out_img, VkDeviceMemory *out_mem, VkImageView *out_view) {
    *out_img  = VK_NULL_HANDLE;
    *out_mem  = VK_NULL_HANDLE;
    *out_view = VK_NULL_HANDLE;
    VkImageCreateInfo ii = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = fmt,
        .extent = { w > 0u ? w : 1u, h > 0u ? h : 1u, 1u },
        .mipLevels = mip_levels > 0u ? mip_levels : 1u,
        .arrayLayers = 1u,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = usage,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
    };
    if (vkCreateImage(v->device, &ii, NULL, out_img) != VK_SUCCESS) {
        *out_img = VK_NULL_HANDLE;
        return false;
    }
    VkMemoryRequirements mr;
    vkGetImageMemoryRequirements(v->device, *out_img, &mr);
    uint32_t mt = vk_find_mem(v->phys, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (mt == UINT32_MAX) mt = vk_find_mem(v->phys, mr.memoryTypeBits, 0u);
    if (mt == UINT32_MAX) {
        vkDestroyImage(v->device, *out_img, NULL);
        *out_img = VK_NULL_HANDLE;
        return false;
    }
    VkMemoryAllocateInfo ai = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = mr.size,
        .memoryTypeIndex = mt,
    };
    if (vkAllocateMemory(v->device, &ai, NULL, out_mem) != VK_SUCCESS) {
        vkDestroyImage(v->device, *out_img, NULL);
        *out_img = VK_NULL_HANDLE;
        *out_mem = VK_NULL_HANDLE;
        return false;
    }
    if (vkBindImageMemory(v->device, *out_img, *out_mem, 0u) != VK_SUCCESS) {
        vkDestroyImage(v->device, *out_img, NULL);
        vkFreeMemory(v->device, *out_mem, NULL);
        *out_img = VK_NULL_HANDLE;
        *out_mem = VK_NULL_HANDLE;
        return false;
    }
    VkImageViewCreateInfo vi = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = *out_img,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = fmt,
        .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, mip_levels > 0u ? mip_levels : 1u, 0u, 1u },
    };
    if (vkCreateImageView(v->device, &vi, NULL, out_view) != VK_SUCCESS) {
        vkDestroyImage(v->device, *out_img, NULL);
        vkFreeMemory(v->device, *out_mem, NULL);
        *out_img  = VK_NULL_HANDLE;
        *out_mem  = VK_NULL_HANDLE;
        *out_view = VK_NULL_HANDLE;
        return false;
    }
    return true;
}

static bool vk_upload_rgba8_to_img(ig_vk_t *v, VkImage img, uint32_t w, uint32_t h,
                                   uint32_t mip_levels, VkImageLayout old_layout,
                                   const uint8_t *pixels) {
    VkDeviceSize nbytes = (VkDeviceSize)w * (VkDeviceSize)h * 4u;
    VkBuffer st_buf = VK_NULL_HANDLE;
    VkDeviceMemory st_mem = VK_NULL_HANDLE;
    void *st_map = NULL;
    VkMemoryPropertyFlags host_vis = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    if (!vk_create_buf(v, nbytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, host_vis, &st_buf, &st_mem, &st_map)) {
        return false;
    }
    memcpy(st_map, pixels, (size_t)nbytes);
    vkUnmapMemory(v->device, st_mem);

    vkWaitForFences(v->device, IG_VK_FRAMES_IN_FLIGHT, v->fences, VK_TRUE, UINT64_MAX);
    vkWaitForFences(v->device, 1u, &v->upload_fence, VK_TRUE, UINT64_MAX);
    vkResetFences(v->device, 1u, &v->upload_fence);
    vkResetCommandBuffer(v->upload_cmd, 0u);

    VkCommandBufferBeginInfo bi = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    if (vkBeginCommandBuffer(v->upload_cmd, &bi) != VK_SUCCESS) {
        vkDestroyBuffer(v->device, st_buf, NULL);
        vkFreeMemory(v->device, st_mem, NULL);
        return false;
    }

    VkImageMemoryBarrier b_init = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask = (old_layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) ? VK_ACCESS_SHADER_READ_BIT : 0u,
        .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
        .oldLayout = old_layout,
        .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = img,
        .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, mip_levels, 0u, 1u },
    };
    vkCmdPipelineBarrier(v->upload_cmd,
                         (old_layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
                             ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0u, 0u, NULL, 0u, NULL, 1u, &b_init);

    VkBufferImageCopy bic = {
        .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u },
        .imageExtent = { w, h, 1u },
    };
    vkCmdCopyBufferToImage(v->upload_cmd, st_buf, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &bic);

    int32_t mw = (int32_t)w;
    int32_t mh = (int32_t)h;
    for (uint32_t i = 1u; i < mip_levels; i++) {
        VkImageMemoryBarrier b_src = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
            .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
            .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT,
            .oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            .newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .image = img,
            .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, i - 1u, 1u, 0u, 1u },
        };
        vkCmdPipelineBarrier(v->upload_cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0u, 0u, NULL, 0u, NULL, 1u, &b_src);

        int32_t nw = mw > 1 ? (mw / 2) : 1;
        int32_t nh = mh > 1 ? (mh / 2) : 1;
        VkImageBlit blit = {
            .srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, i - 1u, 0u, 1u },
            .srcOffsets = { { 0, 0, 0 }, { mw, mh, 1 } },
            .dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, i, 0u, 1u },
            .dstOffsets = { { 0, 0, 0 }, { nw, nh, 1 } },
        };
        vkCmdBlitImage(v->upload_cmd,
                       img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                       1u, &blit, VK_FILTER_LINEAR);

        VkImageMemoryBarrier b_done = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
            .srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT,
            .dstAccessMask = VK_ACCESS_SHADER_READ_BIT,
            .oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            .newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .image = img,
            .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, i - 1u, 1u, 0u, 1u },
        };
        vkCmdPipelineBarrier(v->upload_cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0u, 0u, NULL, 0u, NULL, 1u, &b_done);
        mw = nw;
        mh = nh;
    }

    VkImageMemoryBarrier b_last = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
        .dstAccessMask = VK_ACCESS_SHADER_READ_BIT,
        .oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        .newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = img,
        .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, mip_levels - 1u, 1u, 0u, 1u },
    };
    vkCmdPipelineBarrier(v->upload_cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0u, 0u, NULL, 0u, NULL, 1u, &b_last);

    vkEndCommandBuffer(v->upload_cmd);
    VkSubmitInfo si = { .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1u, .pCommandBuffers = &v->upload_cmd };
    bool ok = (vkQueueSubmit(v->queue, 1u, &si, v->upload_fence) == VK_SUCCESS);
    if (ok) {
        vkWaitForFences(v->device, 1u, &v->upload_fence, VK_TRUE, UINT64_MAX);
    } else {
        vkDestroyFence(v->device, v->upload_fence, NULL);
        VkFenceCreateInfo fci = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT };
        (void)vkCreateFence(v->device, &fci, NULL, &v->upload_fence);
    }
    vkDestroyBuffer(v->device, st_buf, NULL);
    vkFreeMemory(v->device, st_mem, NULL);
    return ok;
}

static void vk_shader_pair_ds_invalidate(ig_vk_t *v, uint32_t img_id) {
    if (!v || img_id == 0u) return;
    for (uint32_t fi = 0u; fi < IG_VK_FRAMES_IN_FLIGHT; fi++) {
        for (uint32_t i = 0u; i < IG_VK_MAX_SHADER_DRAWS; i++) {
            ig_vk_shader_pair_ds_t *e = &v->shader_pair_ds[fi][i];
            if (e->in_use && (e->img_a_id == img_id || e->img_b_id == img_id)) {
                e->in_use   = false;
                e->img_a_id = 0u;
                e->img_b_id = 0u;
                e->view_a   = VK_NULL_HANDLE;
                e->samp_a   = VK_NULL_HANDLE;
                e->view_b   = VK_NULL_HANDLE;
                e->samp_b   = VK_NULL_HANDLE;
            }
        }
    }
}

static VkDescriptorSet vk_get_shader_ds(ig_vk_t *v, uint32_t fi, uint32_t img_a_id, uint32_t img_b_id) {
    ig_vk_image_t *im_a = (img_a_id != 0u) ? vk_find_image(v, img_a_id) : NULL;
    ig_vk_image_t *im_b = (img_b_id != 0u) ? vk_find_image(v, img_b_id) : NULL;
    if (!im_b) {
        return (im_a && im_a->shader_ds[fi]) ? im_a->shader_ds[fi] : v->shader_ds[fi];
    }

    uint32_t eff_a_id   = im_a ? img_a_id : 0u;
    VkImageView view_a  = im_a ? im_a->view : v->white_view;
    VkSampler   samp_a  = im_a ? im_a->sampler : v->linear_sampler;
    VkImageView view_b  = im_b->view;
    VkSampler   samp_b  = im_b->sampler;

    /* Per-frame-in-flight pair bank (IG_VK_MAX_SHADER_DRAWS = 128 slots per fi):
     * vkWaitForFences(v->fences[fi]) already completed before recording this cmd,
     * so every slot in bank[fi] with last_used_frame < v->frame_counter is guaranteed
     * GPU-idle and never referenced earlier in the currently recording command buffer. */
    ig_vk_shader_pair_ds_t *bank = v->shader_pair_ds[fi];
    int32_t free_idx = -1;
    int32_t lru_idx  = -1;
    for (uint32_t i = 0u; i < IG_VK_MAX_SHADER_DRAWS; i++) {
        ig_vk_shader_pair_ds_t *e = &bank[i];
        if (e->in_use && e->img_a_id == eff_a_id && e->img_b_id == img_b_id &&
            e->view_a == view_a && e->samp_a == samp_a &&
            e->view_b == view_b && e->samp_b == samp_b && e->ds != VK_NULL_HANDLE) {
            e->last_used_frame = v->frame_counter;
            return e->ds;
        }
        if (e->last_used_frame < v->frame_counter) {
            if (!e->in_use && free_idx < 0) {
                free_idx = (int32_t)i;
            }
            if (lru_idx < 0 || e->last_used_frame < bank[lru_idx].last_used_frame) {
                lru_idx = (int32_t)i;
            }
        }
    }

    int32_t pick = (free_idx >= 0) ? free_idx : lru_idx;
    if (pick < 0) {
        /* Unreachable: max shader draws per frame <= IG_VK_MAX_SHADER_DRAWS */
        return (im_a && im_a->shader_ds[fi]) ? im_a->shader_ds[fi] : v->shader_ds[fi];
    }

    ig_vk_shader_pair_ds_t *slot = &bank[pick];
    if (slot->ds == VK_NULL_HANDLE) {
        VkDescriptorSetAllocateInfo ai = {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = v->img_desc_pool,
            .descriptorSetCount = 1u,
            .pSetLayouts = &v->shader_dsl,
        };
        if (vkAllocateDescriptorSets(v->device, &ai, &slot->ds) != VK_SUCCESS) {
            return (im_a && im_a->shader_ds[fi]) ? im_a->shader_ds[fi] : v->shader_ds[fi];
        }
    }

    VkDescriptorBufferInfo sbi = { v->shader_ubo_buf[fi], 0u, IG_SHADER_UBO_BYTES };
    VkDescriptorImageInfo  iia = { samp_a, view_a, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo  iib = { samp_b, view_b, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w[3] = {
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = slot->ds,
          .dstBinding = 0u, .descriptorCount = 1u,
          .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, .pBufferInfo = &sbi },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = slot->ds,
          .dstBinding = 1u, .descriptorCount = 1u,
          .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &iia },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = slot->ds,
          .dstBinding = 2u, .descriptorCount = 1u,
          .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &iib },
    };
    vkUpdateDescriptorSets(v->device, 3u, w, 0u, NULL);

    slot->in_use          = true;
    slot->img_a_id        = eff_a_id;
    slot->img_b_id        = img_b_id;
    slot->view_a          = view_a;
    slot->samp_a          = samp_a;
    slot->view_b          = view_b;
    slot->samp_b          = samp_b;
    slot->last_used_frame = v->frame_counter;
    return slot->ds;
}

static bool vk_image_alloc_and_write_descs(ig_vk_t *v, ig_vk_image_t *im) {
    if (!im->img_ds) {
        VkDescriptorSetLayout layouts[3] = { v->img_dsl, v->shader_dsl, v->shader_dsl };
        VkDescriptorSet sets[3];
        VkDescriptorSetAllocateInfo ai = {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = v->img_desc_pool,
            .descriptorSetCount = 3u,
            .pSetLayouts = layouts,
        };
        if (vkAllocateDescriptorSets(v->device, &ai, sets) != VK_SUCCESS) return false;
        im->img_ds       = sets[0];
        im->shader_ds[0] = sets[1];
        im->shader_ds[1] = sets[2];
    }
    VkDescriptorImageInfo ii  = { im->sampler, im->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo wii = { v->linear_sampler, v->white_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorBufferInfo sbi0 = { v->shader_ubo_buf[0], 0u, IG_SHADER_UBO_BYTES };
    VkDescriptorBufferInfo sbi1 = { v->shader_ubo_buf[1], 0u, IG_SHADER_UBO_BYTES };
    VkWriteDescriptorSet w[7] = {
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = im->img_ds,
          .dstBinding = 0u, .descriptorCount = 1u,
          .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &ii },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = im->shader_ds[0],
          .dstBinding = 0u, .descriptorCount = 1u,
          .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, .pBufferInfo = &sbi0 },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = im->shader_ds[0],
          .dstBinding = 1u, .descriptorCount = 1u,
          .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &ii },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = im->shader_ds[0],
          .dstBinding = 2u, .descriptorCount = 1u,
          .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &wii },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = im->shader_ds[1],
          .dstBinding = 0u, .descriptorCount = 1u,
          .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, .pBufferInfo = &sbi1 },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = im->shader_ds[1],
          .dstBinding = 1u, .descriptorCount = 1u,
          .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &ii },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = im->shader_ds[1],
          .dstBinding = 2u, .descriptorCount = 1u,
          .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &wii },
    };
    vkUpdateDescriptorSets(v->device, 7u, w, 0u, NULL);
    vk_shader_pair_ds_invalidate(v, im->image_id);
    return true;
}

bool ig_vk_image_create_rgba8(ig_vk_t *v, ig_image_t img, const uint8_t *pixels,
                               uint32_t w, uint32_t h, uint32_t flags) {
    if (!v || !v->device || img == IG_IMAGE_NULL || !pixels || w == 0u || h == 0u) return false;
    if (vk_find_image(v, img) != NULL) ig_vk_image_destroy(v, img);

    VkFormat fmt = (flags & IG_IMAGE_DATA_LINEAR) ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_R8G8B8A8_SRGB;
    uint32_t mips = vk_calc_mip_levels(v, w, h, fmt, flags);
    VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (mips > 1u) usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

    VkImage vk_im = VK_NULL_HANDLE;
    VkDeviceMemory vk_mem = VK_NULL_HANDLE;
    VkImageView vk_view = VK_NULL_HANDLE;
    if (!vk_create_img2d_mips(v, w, h, mips, fmt, usage, &vk_im, &vk_mem, &vk_view)) {
        return false;
    }
    if (!vk_upload_rgba8_to_img(v, vk_im, w, h, mips, VK_IMAGE_LAYOUT_UNDEFINED, pixels)) {
        vkDestroyImageView(v->device, vk_view, NULL);
        vkDestroyImage(v->device, vk_im, NULL);
        vkFreeMemory(v->device, vk_mem, NULL);
        return false;
    }

    ig_vk_image_t *slot = vk_alloc_image_slot(v);
    if (!slot) {
        vkDestroyImageView(v->device, vk_view, NULL);
        vkDestroyImage(v->device, vk_im, NULL);
        vkFreeMemory(v->device, vk_mem, NULL);
        return false;
    }
    slot->alive         = true;
    slot->external      = false;
    slot->owns_image    = true;
    slot->owns_view     = true;
    slot->owns_mem      = true;
    slot->tex_is_linear = true; /* SRGB format hardware-decodes to linear; DATA_LINEAR is already linear */
    slot->image_id      = img;
    slot->width         = w;
    slot->height        = h;
    slot->mip_levels    = mips;
    slot->flags         = flags;
    slot->owned_fd      = -1;
    slot->format        = fmt;
    slot->img           = vk_im;
    slot->mem           = vk_mem;
    slot->view          = vk_view;
    slot->sampler       = vk_pick_image_sampler(v, flags, mips);
    if (!vk_image_alloc_and_write_descs(v, slot)) {
        ig_vk_image_destroy(v, img);
        return false;
    }
    return true;
}

bool ig_vk_image_update_rgba8(ig_vk_t *v, ig_image_t img, const uint8_t *pixels,
                               uint32_t w, uint32_t h) {
    if (!v || !v->device || img == IG_IMAGE_NULL || !pixels || w == 0u || h == 0u) return false;
    ig_vk_image_t *im = vk_find_image(v, img);
    if (!im || im->external) return false;

    if (im->width == w && im->height == h) {
        /* Zero-reallocation fast path: overwrite existing VkImage + regenerate mipmaps in place */
        return vk_upload_rgba8_to_img(v, im->img, w, h, im->mip_levels,
                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, pixels);
    }

    /* Dimension change: recreate VkImage/VkImageView/VkDeviceMemory and update descriptors in place */
    vkDeviceWaitIdle(v->device);
    uint32_t mips = vk_calc_mip_levels(v, w, h, im->format, im->flags);
    VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (mips > 1u) usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

    VkImage n_im = VK_NULL_HANDLE;
    VkDeviceMemory n_mem = VK_NULL_HANDLE;
    VkImageView n_view = VK_NULL_HANDLE;
    if (!vk_create_img2d_mips(v, w, h, mips, im->format, usage, &n_im, &n_mem, &n_view)) {
        return false;
    }
    if (!vk_upload_rgba8_to_img(v, n_im, w, h, mips, VK_IMAGE_LAYOUT_UNDEFINED, pixels)) {
        vkDestroyImageView(v->device, n_view, NULL);
        vkDestroyImage(v->device, n_im, NULL);
        vkFreeMemory(v->device, n_mem, NULL);
        return false;
    }
    if (im->owns_view && im->view)   vkDestroyImageView(v->device, im->view, NULL);
    if (im->owns_image && im->img)   vkDestroyImage(v->device, im->img, NULL);
    if (im->owns_mem && im->mem)     vkFreeMemory(v->device, im->mem, NULL);

    im->img        = n_im;
    im->mem        = n_mem;
    im->view       = n_view;
    im->width      = w;
    im->height     = h;
    im->mip_levels = mips;
    im->sampler    = vk_pick_image_sampler(v, im->flags, mips);
    return vk_image_alloc_and_write_descs(v, im);
}

static VkFormat vk_format_from_drm_fourcc(uint32_t fourcc) {
    /* DRM_FORMAT_ABGR8888 ('A','B','2','4'), XBGR8888 ('X','B','2','4'),
     * DRM_FORMAT_ARGB8888 ('A','R','2','4'), XRGB8888 ('X','R','2','4'). */
    const uint32_t k_argb = 0x34325241u;
    const uint32_t k_xrgb = 0x34325258u;
    if (fourcc == k_argb || fourcc == k_xrgb) return VK_FORMAT_B8G8R8A8_UNORM;
    return VK_FORMAT_R8G8B8A8_UNORM;
}

bool ig_vk_image_create_external(ig_vk_t *v, ig_image_t img, const ig_external_image_desc_t *desc) {
    if (!v || !v->device || img == IG_IMAGE_NULL || !desc || desc->width == 0u || desc->height == 0u) {
        return false;
    }
    if (vk_find_image(v, img) != NULL) ig_vk_image_destroy(v, img);

    if (desc->kind == IG_EXT_IMAGE_VK_IMAGE) {
        VkImage ext_img = (VkImage)(uintptr_t)desc->vk_image;
        VkImageView ext_view = (VkImageView)(uintptr_t)desc->vk_image_view;
        if (ext_img == VK_NULL_HANDLE && ext_view == VK_NULL_HANDLE) return false;
        VkFormat fmt = desc->vk_format ? (VkFormat)desc->vk_format : VK_FORMAT_R8G8B8A8_UNORM;
        bool owns_view = false;
        if (ext_view == VK_NULL_HANDLE) {
            VkImageViewCreateInfo vi = {
                .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                .image = ext_img,
                .viewType = VK_IMAGE_VIEW_TYPE_2D,
                .format = fmt,
                .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u },
            };
            if (vkCreateImageView(v->device, &vi, NULL, &ext_view) != VK_SUCCESS) return false;
            owns_view = true;
        }
        ig_vk_image_t *slot = vk_alloc_image_slot(v);
        if (!slot) {
            if (owns_view) vkDestroyImageView(v->device, ext_view, NULL);
            return false;
        }
        bool is_srgb_fmt = (fmt == VK_FORMAT_R8G8B8A8_SRGB || fmt == VK_FORMAT_B8G8R8A8_SRGB);
        slot->alive         = true;
        slot->external      = true;
        slot->owns_image    = false;
        slot->owns_view     = owns_view;
        slot->owns_mem      = false;
        slot->tex_is_linear = is_srgb_fmt || ((desc->flags & IG_IMAGE_DATA_LINEAR) != 0u);
        slot->image_id      = img;
        slot->width         = desc->width;
        slot->height        = desc->height;
        slot->mip_levels    = 1u;
        slot->flags         = desc->flags;
        slot->owned_fd      = -1;
        slot->format        = fmt;
        slot->img           = ext_img;
        slot->view          = ext_view;
        slot->sampler       = vk_pick_image_sampler(v, desc->flags, 1u);
        if (!vk_image_alloc_and_write_descs(v, slot)) {
            ig_vk_image_destroy(v, img);
            return false;
        }
        return true;
    }

    if (desc->kind == IG_EXT_IMAGE_DMABUF) {
        if (!v->has_ext_mem_dmabuf || !v->pfn_get_mem_fd_props || desc->dmabuf_fd < 0) {
            return false;
        }
        VkFormat fmt = vk_format_from_drm_fourcc(desc->drm_fourcc);
        VkExternalMemoryImageCreateInfo emi = {
            .sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO,
            .handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT,
        };
        VkSubresourceLayout plane_layout = {
            .offset = desc->dmabuf_offset,
            .rowPitch = desc->dmabuf_stride ? desc->dmabuf_stride : (desc->width * 4u),
        };
        VkImageDrmFormatModifierExplicitCreateInfoEXT drm_ci = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_EXPLICIT_CREATE_INFO_EXT,
            .drmFormatModifier = desc->drm_modifier,
            .drmFormatModifierPlaneCount = 1u,
            .pPlaneLayouts = &plane_layout,
        };
        bool use_mod = v->has_drm_modifier && (desc->drm_modifier != UINT64_C(0x00ffffffffffffff));
        if (use_mod) {
            emi.pNext = &drm_ci;
        }
        VkImageCreateInfo ici = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
            .pNext = &emi,
            .imageType = VK_IMAGE_TYPE_2D,
            .format = fmt,
            .extent = { desc->width, desc->height, 1u },
            .mipLevels = 1u,
            .arrayLayers = 1u,
            .samples = VK_SAMPLE_COUNT_1_BIT,
            .tiling = use_mod ? VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT : VK_IMAGE_TILING_LINEAR,
            .usage = VK_IMAGE_USAGE_SAMPLED_BIT,
            .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
            .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        };
        VkImage vk_im = VK_NULL_HANDLE;
        if (vkCreateImage(v->device, &ici, NULL, &vk_im) != VK_SUCCESS) return false;

        VkMemoryRequirements mr;
        vkGetImageMemoryRequirements(v->device, vk_im, &mr);
        VkMemoryFdPropertiesKHR fd_props = { .sType = VK_STRUCTURE_TYPE_MEMORY_FD_PROPERTIES_KHR };
        if (v->pfn_get_mem_fd_props(v->device, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT,
                                    desc->dmabuf_fd, &fd_props) != VK_SUCCESS) {
            vkDestroyImage(v->device, vk_im, NULL);
            return false;
        }
        uint32_t mt = vk_find_mem(v->phys, mr.memoryTypeBits & fd_props.memoryTypeBits, 0u);
        if (mt == UINT32_MAX) {
            vkDestroyImage(v->device, vk_im, NULL);
            return false;
        }
        int import_fd = dup(desc->dmabuf_fd);
        if (import_fd < 0) {
            vkDestroyImage(v->device, vk_im, NULL);
            return false;
        }
        VkImportMemoryFdInfoKHR imp = {
            .sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR,
            .handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT,
            .fd = import_fd,
        };
        VkMemoryDedicatedAllocateInfo ded = {
            .sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO,
            .pNext = &imp,
            .image = vk_im,
        };
        VkMemoryAllocateInfo mai = {
            .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
            .pNext = &ded,
            .allocationSize = mr.size,
            .memoryTypeIndex = mt,
        };
        VkDeviceMemory vk_mem = VK_NULL_HANDLE;
        if (vkAllocateMemory(v->device, &mai, NULL, &vk_mem) != VK_SUCCESS) {
            close(import_fd);
            vkDestroyImage(v->device, vk_im, NULL);
            return false;
        }
        if (vkBindImageMemory(v->device, vk_im, vk_mem, 0u) != VK_SUCCESS) {
            vkFreeMemory(v->device, vk_mem, NULL);
            vkDestroyImage(v->device, vk_im, NULL);
            return false;
        }
        VkImageViewCreateInfo vi = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image = vk_im,
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = fmt,
            .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u },
        };
        VkImageView vk_view = VK_NULL_HANDLE;
        if (vkCreateImageView(v->device, &vi, NULL, &vk_view) != VK_SUCCESS) {
            vkFreeMemory(v->device, vk_mem, NULL);
            vkDestroyImage(v->device, vk_im, NULL);
            return false;
        }

        /* Transition imported DMA-BUF image into SHADER_READ_ONLY_OPTIMAL */
        vkWaitForFences(v->device, 1u, &v->upload_fence, VK_TRUE, UINT64_MAX);
        vkResetFences(v->device, 1u, &v->upload_fence);
        vkResetCommandBuffer(v->upload_cmd, 0u);
        VkCommandBufferBeginInfo cbi = {
            .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
            .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
        };
        vkBeginCommandBuffer(v->upload_cmd, &cbi);
        vk_barrier_img(v->upload_cmd, vk_im, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                       0u, VK_ACCESS_SHADER_READ_BIT,
                       VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        vkEndCommandBuffer(v->upload_cmd);
        VkSubmitInfo si = { .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1u, .pCommandBuffers = &v->upload_cmd };
        if (vkQueueSubmit(v->queue, 1u, &si, v->upload_fence) == VK_SUCCESS) {
            vkWaitForFences(v->device, 1u, &v->upload_fence, VK_TRUE, UINT64_MAX);
        }

        ig_vk_image_t *slot = vk_alloc_image_slot(v);
        if (!slot) {
            vkDestroyImageView(v->device, vk_view, NULL);
            vkFreeMemory(v->device, vk_mem, NULL);
            vkDestroyImage(v->device, vk_im, NULL);
            return false;
        }
        slot->alive         = true;
        slot->external      = true;
        slot->owns_image    = true;
        slot->owns_view     = true;
        slot->owns_mem      = true;
        slot->tex_is_linear = (desc->flags & IG_IMAGE_DATA_LINEAR) != 0u;
        slot->image_id      = img;
        slot->width         = desc->width;
        slot->height        = desc->height;
        slot->mip_levels    = 1u;
        slot->flags         = desc->flags;
        slot->owned_fd      = desc->take_fd_ownership ? desc->dmabuf_fd : -1;
        slot->format        = fmt;
        slot->img           = vk_im;
        slot->mem           = vk_mem;
        slot->view          = vk_view;
        slot->sampler       = vk_pick_image_sampler(v, desc->flags, 1u);
        if (!vk_image_alloc_and_write_descs(v, slot)) {
            slot->owned_fd = -1; /* caller keeps fd if import failed */
            ig_vk_image_destroy(v, img);
            return false;
        }
        return true;
    }

    return false;
}

void ig_vk_image_destroy(ig_vk_t *v, ig_image_t img) {
    if (!v || !v->device || img == IG_IMAGE_NULL) return;
    ig_vk_image_t *im = vk_find_image(v, img);
    if (!im) return;
    vkDeviceWaitIdle(v->device);
    vk_shader_pair_ds_invalidate(v, img);
    if (im->img_ds) {
        VkDescriptorSet sets[3] = { im->img_ds, im->shader_ds[0], im->shader_ds[1] };
        vkFreeDescriptorSets(v->device, v->img_desc_pool, 3u, sets);
        im->img_ds = VK_NULL_HANDLE;
        im->shader_ds[0] = im->shader_ds[1] = VK_NULL_HANDLE;
    }
    if (im->owns_view && im->view)   vkDestroyImageView(v->device, im->view, NULL);
    if (im->owns_image && im->img)   vkDestroyImage(v->device, im->img, NULL);
    if (im->owns_mem && im->mem)     vkFreeMemory(v->device, im->mem, NULL);
    if (im->owned_fd >= 0)           close(im->owned_fd);
    memset(im, 0, sizeof(*im));
    im->owned_fd = -1;
}

/* ==================== 2D Affine Matrix Stack & Plan Flattener ==================== */

typedef struct {
    float a, b, c, d, tx, ty;
} vk_mat2d_t;

static vk_mat2d_t mat2d_identity(void) {
    vk_mat2d_t m = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
    return m;
}

static vk_mat2d_t mat2d_mul(vk_mat2d_t p, vk_mat2d_t q) {
    vk_mat2d_t r;
    r.a  = p.a * q.a + p.b * q.c;
    r.b  = p.a * q.b + p.b * q.d;
    r.c  = p.c * q.a + p.d * q.c;
    r.d  = p.c * q.b + p.d * q.d;
    r.tx = p.a * q.tx + p.b * q.ty + p.tx;
    r.ty = p.c * q.tx + p.d * q.ty + p.ty;
    return r;
}

static bool mat2d_approx_eq(vk_mat2d_t p, vk_mat2d_t q) {
    return fabsf(p.a - q.a) < 1e-4f && fabsf(p.b - q.b) < 1e-4f &&
           fabsf(p.c - q.c) < 1e-4f && fabsf(p.d - q.d) < 1e-4f &&
           fabsf(p.tx - q.tx) < 0.05f && fabsf(p.ty - q.ty) < 0.05f;
}

static bool mat2d_inv_pt(vk_mat2d_t m, float sx, float sy, float *ox, float *oy) {
    float det = m.a * m.d - m.b * m.c;
    if (fabsf(det) < 1e-6f) return false;
    float dx = sx - m.tx;
    float dy = sy - m.ty;
    float inv = 1.0f / det;
    *ox = ( m.d * dx - m.b * dy) * inv;
    *oy = (-m.c * dx + m.a * dy) * inv;
    return true;
}

typedef struct {
    float      screen_rect[4];
    float      screen_radii[4];
    bool       has_oriented;
    float      local_rect[4];
    float      local_radii[4];
    vk_mat2d_t clip_mat;
} vk_clip_entry_t;

static vk_mat2d_t mat2d_from_layer(ig_affine2d_t tf, ig_rect_t rect, float scale) {
    float cx = (rect.x + rect.w * tf.ox) * scale;
    float cy = (rect.y + rect.h * tf.oy) * scale;
    float sx = (fabsf(tf.sx) > 1e-5f) ? tf.sx : 1.0f;
    float sy = (fabsf(tf.sy) > 1e-5f) ? tf.sy : 1.0f;
    float co = cosf(tf.rot_rad);
    float si = sinf(tf.rot_rad);
    /* M = T(cx + tx*scale, cy + ty*scale) * R(rot) * S(sx, sy) * T(-cx, -cy) */
    vk_mat2d_t m;
    m.a  =  co * sx;
    m.b  = -si * sy;
    m.c  =  si * sx;
    m.d  =  co * sy;
    m.tx = (cx + tf.tx * scale) - (m.a * cx + m.b * cy);
    m.ty = (cy + tf.ty * scale) - (m.c * cx + m.d * cy);
    return m;
}

static void vk_push_quad(ig_vk_t *v, const ig_gpu_quad_t *q) {
    if (v->quad_count >= IG_VK_MAX_QUADS) return;
    uint32_t fi = v->frame_idx;
    uint32_t qi = v->quad_count++;
    v->quad_map[fi][qi] = *q;
    memcpy(v->quad_map[fi][qi].extra0, v->cur_clip_radii, sizeof(v->cur_clip_radii));
    if (v->op_count > 0u && v->ops[v->op_count - 1u].kind == IG_VK_OP_QUADS &&
        v->ops[v->op_count - 1u].first + v->ops[v->op_count - 1u].count == qi) {
        v->ops[v->op_count - 1u].count++;
    } else if (v->op_count < IG_VK_MAX_OPS) {
        ig_vk_op_t *op = &v->ops[v->op_count++];
        memset(op, 0, sizeof(*op));
        op->kind  = IG_VK_OP_QUADS;
        op->first = qi;
        op->count = 1u;
    }
}

static void vk_push_image_quad(ig_vk_t *v, const ig_gpu_quad_t *q, uint32_t image_id) {
    if (v->quad_count >= IG_VK_MAX_QUADS) return;
    uint32_t fi = v->frame_idx;
    uint32_t qi = v->quad_count++;
    v->quad_map[fi][qi] = *q;
    memcpy(v->quad_map[fi][qi].extra0, v->cur_clip_radii, sizeof(v->cur_clip_radii));
    if (v->op_count > 0u && v->ops[v->op_count - 1u].kind == IG_VK_OP_IMAGE &&
        v->ops[v->op_count - 1u].image_id == image_id &&
        v->ops[v->op_count - 1u].first + v->ops[v->op_count - 1u].count == qi) {
        v->ops[v->op_count - 1u].count++;
    } else if (v->op_count < IG_VK_MAX_OPS) {
        ig_vk_op_t *op = &v->ops[v->op_count++];
        memset(op, 0, sizeof(*op));
        op->kind     = IG_VK_OP_IMAGE;
        op->first    = qi;
        op->count    = 1u;
        op->image_id = image_id;
    }
}

static float vk_clamp_ls_em(float em) {
    if (!isfinite(em) || fabsf(em) < 1e-5f) return 0.0f;
    if (em < -0.25f) return -0.25f;
    if (em >  1.0f)  return  1.0f;
    return em;
}

static void vk_emit_shaped_run(ig_vk_t *v, ig_text_atlas_t *atlas,
                               uint16_t slot, float logical_px, float scale,
                               uint8_t flags, float letter_spacing_em,
                               float pen_x_phys, float baseline_y_phys,
                               ig_rgba_t col, bool stem_dark, bool underline,
                               const float clip[4], vk_mat2d_t mat, float opacity,
                               const char *str, size_t len, float *out_adv_phys) {
    if (!atlas || !str || len == 0u) {
        if (out_adv_phys) *out_adv_phys = 0.0f;
        return;
    }
    uint16_t phys_px = (uint16_t)lroundf(logical_px * scale);
    if (phys_px < 8u) phys_px = 8u;
    if (phys_px > 128u) phys_px = 128u;
    atlas->measure_dpi_scale = scale;

    const ig_shaped_run_t *run = ig_text_atlas_shape_run_ex(atlas, slot, phys_px, flags, str, len);
    if (!run) {
        if (out_adv_phys) *out_adv_phys = 0.0f;
        return;
    }

    float ls_em   = vk_clamp_ls_em(letter_spacing_em);
    float ls_phys = (ls_em != 0.0f) ? (ls_em * (float)phys_px) : 0.0f;
    float pen = pen_x_phys;
    for (uint32_t i = 0u; i < run->glyph_count; i++) {
        const ig_shaped_glyph_t *sg = &run->glyphs[i];
        if (i > 0u && ls_phys != 0.0f && sg->cluster != run->glyphs[i - 1u].cluster) {
            pen += ls_phys;
        }
        float fx = pen + (float)sg->x_offset / 64.0f;
        int32_t qx = (int32_t)floorf(fx * 4.0f + 0.5f);
        int32_t int_x = (qx >= 0) ? (qx / 4) : -(((-qx) + 3) / 4);
        uint8_t phase = (uint8_t)(qx - int_x * 4);
        const ig_atlas_glyph_t *g = ig_text_atlas_get(atlas, sg->font_id, phys_px, sg->codepoint, phase);
        if (g && g->w > 0u && g->h > 0u) {
            float gx = (float)int_x + (float)g->bearing_x;
            float gy = roundf(baseline_y_phys - (float)sg->y_offset / 64.0f) - (float)g->bearing_y;
            ig_gpu_quad_t q;
            memset(&q, 0, sizeof(q));
            q.rect[0] = gx; q.rect[1] = gy; q.rect[2] = (float)g->w; q.rect[3] = (float)g->h;
            q.uv[0] = g->u0; q.uv[1] = g->v0; q.uv[2] = g->u1; q.uv[3] = g->v1;
            q.fill_rgba[0] = col.r; q.fill_rgba[1] = col.g; q.fill_rgba[2] = col.b; q.fill_rgba[3] = col.a;
            memcpy(q.clip_rect, clip, sizeof(q.clip_rect));
            q.params[0] = g->is_color ? 5.0f : 1.0f; /* 5 = color RGBA8 emoji, 1 = monochrome R8 glyph */
            q.xform_mat[0] = mat.a; q.xform_mat[1] = mat.b; q.xform_mat[2] = mat.c; q.xform_mat[3] = mat.d;
            q.xform_t[0] = mat.tx; q.xform_t[1] = mat.ty; q.xform_t[2] = opacity;
            q.xform_t[3] = stem_dark ? 1.0f : 0.0f;
            vk_push_quad(v, &q);
        }
        pen += (float)sg->x_advance / 64.0f;
    }

    float adv = fmaxf(0.0f, pen - pen_x_phys);
    if (underline && adv > 1.0f) {
        ig_gpu_quad_t uq;
        memset(&uq, 0, sizeof(uq));
        float ul_h = fmaxf(1.0f, roundf(1.25f * scale));
        uq.rect[0] = pen_x_phys;
        uq.rect[1] = baseline_y_phys + roundf(2.0f * scale);
        uq.rect[2] = adv;
        uq.rect[3] = ul_h;
        uq.fill_rgba[0] = col.r; uq.fill_rgba[1] = col.g; uq.fill_rgba[2] = col.b; uq.fill_rgba[3] = col.a;
        memcpy(uq.clip_rect, clip, sizeof(uq.clip_rect));
        uq.params[0] = 0.0f; /* rect */
        uq.params[2] = 1.0f; /* solid */
        uq.xform_mat[0] = mat.a; uq.xform_mat[1] = mat.b; uq.xform_mat[2] = mat.c; uq.xform_mat[3] = mat.d;
        uq.xform_t[0] = mat.tx; uq.xform_t[1] = mat.ty; uq.xform_t[2] = opacity;
        vk_push_quad(v, &uq);
    }
    if (out_adv_phys) *out_adv_phys = adv;
}

typedef struct {
    ig_rgba_t bg;
    float      radius_px;
    float      baseline_off;
    float      ascent_phys;
    float      descent_phys;
    float      pad_l_phys;
    float      pad_r_phys;
} vk_span_pill_t;

static void vk_emit_span_pill_bg(ig_vk_t *v, float text_x, float adv_phys, float base_x_phys,
                                 float pen_y, float line_h_phys, float scale,
                                 const vk_span_pill_t *pill,
                                 const float clip[4], vk_mat2d_t mat, float opacity) {
    if (!pill || pill->bg.a <= 0.001f || adv_phys <= 0.5f) return;
    float pad_y = 1.5f * scale;
    float line_top = pen_y - pill->baseline_off;
    float line_bot = line_top + line_h_phys;
    float py0 = pen_y - pill->ascent_phys - pad_y;
    float py1 = pen_y + pill->descent_phys + pad_y;
    if (py0 < line_top + 0.5f * scale) py0 = line_top + 0.5f * scale;
    if (py1 > line_bot - 0.5f * scale) py1 = line_bot - 0.5f * scale;
    if (py1 <= py0 + 0.5f) return;

    float px0 = text_x - pill->pad_l_phys;
    if (px0 < base_x_phys) px0 = base_x_phys;
    float px1 = text_x + adv_phys + pill->pad_r_phys;
    float pw  = px1 - px0;
    float ph  = py1 - py0;
    float rad = (pill->radius_px > 0.0f ? pill->radius_px : 4.0f) * scale;
    float max_r = 0.5f * (pw < ph ? pw : ph);
    if (rad > max_r) rad = max_r;

    ig_gpu_quad_t pq;
    memset(&pq, 0, sizeof(pq));
    pq.rect[0] = px0; pq.rect[1] = py0; pq.rect[2] = pw; pq.rect[3] = ph;
    pq.radii[0] = pq.radii[1] = pq.radii[2] = pq.radii[3] = rad;
    pq.fill_rgba[0] = pill->bg.r; pq.fill_rgba[1] = pill->bg.g;
    pq.fill_rgba[2] = pill->bg.b; pq.fill_rgba[3] = pill->bg.a;
    memcpy(pq.clip_rect, clip, sizeof(pq.clip_rect));
    pq.params[0] = 0.0f; /* rect */
    pq.params[2] = 1.0f; /* solid */
    pq.xform_mat[0] = mat.a; pq.xform_mat[1] = mat.b; pq.xform_mat[2] = mat.c; pq.xform_mat[3] = mat.d;
    pq.xform_t[0] = mat.tx; pq.xform_t[1] = mat.ty; pq.xform_t[2] = opacity;
    vk_push_quad(v, &pq);
}

static const ig_text_span_t *vk_span_at(const ig_text_span_t *spans, uint32_t span_count,
                                         uint32_t pos, uint32_t limit, uint32_t *out_end) {
    uint32_t next_start = limit;
    for (uint32_t si = 0u; si < span_count; si++) {
        uint32_t s0 = spans[si].start;
        uint32_t s1 = s0 + spans[si].len;
        if (s1 <= s0) continue;
        if (pos >= s0 && pos < s1) {
            *out_end = (s1 < limit) ? s1 : limit;
            return &spans[si];
        }
        if (s0 > pos && s0 < next_start) next_start = s0;
    }
    *out_end = next_start;
    return NULL;
}

static float vk_measure_spanned_range(ig_text_atlas_t *atlas, const ig_render_cmd_t *cmd,
                                      const ig_text_span_t *spans, uint32_t span_count,
                                      uint16_t base_slot, float fpx, float scale,
                                      uint8_t flags, float ls_em,
                                      const char *txt, uint32_t r0, uint32_t r1) {
    float total = 0.0f;
    uint32_t p = r0;
    bool prev_non_empty = false;
    uint16_t base_phys_px = (uint16_t)lroundf(fpx * scale);
    if (base_phys_px < 8u) base_phys_px = 8u;
    if (base_phys_px > 128u) base_phys_px = 128u;
    float base_ls_phys = (ls_em != 0.0f) ? (ls_em * (float)base_phys_px) : 0.0f;
    while (p < r1) {
        uint32_t run_end = r1;
        const ig_text_span_t *sp = vk_span_at(spans, span_count, p, r1, &run_end);
        uint16_t slot = base_slot;
        if (sp) {
            uint8_t wt = sp->bold ? 3u : cmd->font_weight;
            slot = ig_text_atlas_slot(sp->monospace || cmd->monospace, wt);
        }
        float rfpx = ig_span_font_px(sp, fpx, cmd->monospace);
        ig_span_pill_insets_t ins = ig_span_pill_insets(sp, p, run_end, rfpx);
        if (prev_non_empty && base_ls_phys != 0.0f) total += base_ls_phys;
        total += (ins.left_outer + ins.left_inner) * scale
               + ig_text_atlas_measure_run_ex(atlas, slot, rfpx, scale, flags, ls_em,
                                              txt + p, run_end - p) * scale
               + (ins.right_inner + ins.right_outer) * scale;
        prev_non_empty = true;
        p = run_end;
    }
    return fmaxf(0.0f, total);
}

static void vk_emit_text_cmd(ig_vk_t *v, const ig_render_plan_t *plan, const ig_render_cmd_t *cmd,
                             float scale, bool is_dark, const float clip[4], vk_mat2d_t mat, float opacity) {
    ig_text_atlas_t *atlas = v->text_atlas;
    if (!atlas || !plan->text_arena || cmd->text_len == 0u) return;
    const char *txt = plan->text_arena + cmd->text_offset;
    uint32_t len = cmd->text_len;
    float fpx = cmd->font_px > 1.0f ? cmd->font_px : 14.0f;
    float line_h_phys = roundf(ceilf(fpx * 1.38f) * scale);
    uint16_t base_slot = ig_text_atlas_slot(cmd->monospace, cmd->font_weight);
    uint8_t  tflags    = cmd->tabular_nums ? (uint8_t)IG_TEXT_MEAS_TABULAR_NUMS : 0u;
    float    ls_em     = vk_clamp_ls_em(cmd->letter_spacing_em);
    uint16_t phys_px = (uint16_t)lroundf(fpx * scale);
    if (phys_px < 8u) phys_px = 8u;
    if (phys_px > 128u) phys_px = 128u;
    float ls_phys = (ls_em != 0.0f) ? (ls_em * (float)phys_px) : 0.0f;
    float ls_log  = (ls_phys != 0.0f && scale > 0.0f) ? (ls_phys / scale) : 0.0f;
    ig_text_atlas_set_size(atlas, base_slot, phys_px);
    FT_Face face = atlas->faces[base_slot];
    /* Proper CSS half-leading vertical alignment: split extra line-height leading 50/50 top & bottom */
    float ascent_phys  = (face && face->size && face->size->metrics.ascender > 0)
                       ? ((float)face->size->metrics.ascender / 64.0f)
                       : roundf(fpx * 0.78f * scale);
    float descent_phys = (face && face->size && face->size->metrics.descender < 0)
                       ? ((float)(-face->size->metrics.descender) / 64.0f)
                       : roundf(fpx * 0.22f * scale);
    float half_lead    = fmaxf(0.0f, (line_h_phys - (ascent_phys + descent_phys)) * 0.5f);
    float baseline_off = roundf(half_lead) + ascent_phys;
    bool is_axis_aligned = (fabsf(mat.b) < 1e-4f && fabsf(mat.c) < 1e-4f &&
                            fabsf(mat.a - 1.0f) < 1e-4f && fabsf(mat.d - 1.0f) < 1e-4f);
    float base_x_phys = cmd->rect.x * scale;
    float base_y_phys = is_axis_aligned ? roundf(cmd->rect.y * scale) : (cmd->rect.y * scale);
    bool stem_dark = is_dark && (cmd->color.r * 0.2126f + cmd->color.g * 0.7152f + cmd->color.b * 0.0722f > 0.35f);

    /* Unified line-by-line multi-span rich text path (1:1 parity with ig_layout.c & ig_event.c) */
    if (cmd->span_count > 0u && plan->spans) {
        const ig_text_span_t *spans = plan->spans + cmd->span_offset;
        float max_w_phys = cmd->rect.w > 1.0f ? (cmd->rect.w * scale) : 1e6f;
        float pen_y = base_y_phys + baseline_off;
        uint32_t pos = 0u;
        while (pos < len) {
            if (txt[pos] == '\n') { pen_y += line_h_phys; pos++; continue; }
            uint32_t ls = pos;
            uint32_t le = pos;
            float line_w_phys = 0.0f;
            if (!cmd->wrap) {
                while (pos < len && txt[pos] != '\n') pos++;
                le = pos;
                if (le > ls && txt[le - 1u] == '\r') le--;
                line_w_phys = vk_measure_spanned_range(atlas, cmd, spans, cmd->span_count,
                                                       base_slot, fpx, scale, tflags, ls_em, txt, ls, le);
            } else {
                while (pos < len && txt[pos] == ' ') pos++;
                ls = pos;
                le = pos;
                float pending_sp_w = 0.0f;
                bool has_pending_sp = false;
                while (pos < len && txt[pos] != '\n') {
                    if (txt[pos] == ' ') {
                        uint32_t sp0 = pos;
                        while (pos < len && txt[pos] == ' ') pos++;
                        if (line_w_phys > 0.0f) {
                            pending_sp_w += vk_measure_spanned_range(
                                atlas, cmd, spans, cmd->span_count, base_slot, fpx, scale,
                                tflags, ls_em, txt, sp0, pos);
                            has_pending_sp = true;
                        }
                        continue;
                    }
                    uint32_t ws = pos;
                    while (pos < len && txt[pos] != ' ' && txt[pos] != '\n') pos++;
                    float ww = vk_measure_spanned_range(atlas, cmd, spans, cmd->span_count,
                                                        base_slot, fpx, scale, tflags, ls_em, txt, ws, pos);
                    float ls_join = (line_w_phys > 0.0f && has_pending_sp && ls_phys != 0.0f) ? (2.0f * ls_phys) : 0.0f;
                    float need = fmaxf(0.0f, line_w_phys + pending_sp_w + ls_join + ww);
                    if (line_w_phys > 0.0f && max_w_phys > fpx * scale * 1.5f &&
                        need > max_w_phys + 0.5f * scale) {
                        pos = ws;
                        break;
                    }
                    line_w_phys = need;
                    le = pos;
                    pending_sp_w = 0.0f;
                    has_pending_sp = false;
                }
            }
            if (le > ls) {
                float dx_phys = 0.0f;
                if (cmd->text_align == (uint8_t)IG_TEXT_CENTER) {
                    dx_phys = fmaxf(0.0f, (cmd->rect.w * scale - line_w_phys) * 0.5f);
                } else if (cmd->text_align == (uint8_t)IG_TEXT_RIGHT) {
                    dx_phys = fmaxf(0.0f, cmd->rect.w * scale - line_w_phys);
                }
                float pen_x = base_x_phys + dx_phys;
                uint32_t p = ls;
                bool prev_run = false;
                while (p < le) {
                    uint32_t run_end = le;
                    const ig_text_span_t *sp = vk_span_at(spans, cmd->span_count, p, le, &run_end);
                    uint16_t rslot = base_slot;
                    ig_rgba_t rcol = cmd->color;
                    bool rdark = stem_dark;
                    bool rul = false;
                    if (sp) {
                        uint8_t wt = sp->bold ? 3u : cmd->font_weight;
                        rslot = ig_text_atlas_slot(sp->monospace || cmd->monospace, wt);
                        if (sp->fg_color.a > 1e-4f) rcol = sp->fg_color;
                        rdark = is_dark && (rcol.r * 0.2126f + rcol.g * 0.7152f + rcol.b * 0.0722f > 0.35f);
                        rul = sp->underline;
                    }
                    if (prev_run && ls_phys != 0.0f) pen_x += ls_phys;
                    float rfpx = ig_span_font_px(sp, fpx, cmd->monospace);
                    ig_span_pill_insets_t ins = ig_span_pill_insets(sp, p, run_end, rfpx);
                    float text_x = pen_x + (ins.left_outer + ins.left_inner) * scale;
                    if (sp && ig_span_has_pill(sp) && sp->bg_color.a > 0.001f) {
                        float pad_l = (ins.left_inner  > 0.0f) ? (ins.left_inner  * scale) : (2.0f * scale);
                        float pad_r = (ins.right_inner > 0.0f) ? (ins.right_inner * scale) : (2.0f * scale);
                        vk_span_pill_t pill = {
                            .bg           = sp->bg_color,
                            .radius_px    = sp->bg_radius_px,
                            .baseline_off = baseline_off,
                            .ascent_phys  = ascent_phys,
                            .descent_phys = descent_phys,
                            .pad_l_phys   = pad_l,
                            .pad_r_phys   = pad_r,
                        };
                        float adv_est = ig_text_atlas_measure_run_ex(atlas, rslot, rfpx, scale,
                                                                     tflags, ls_em,
                                                                     txt + p, run_end - p) * scale;
                        vk_emit_span_pill_bg(v, text_x, adv_est, base_x_phys, pen_y,
                                             line_h_phys, scale, &pill, clip, mat, opacity);
                    }
                    float adv = 0.0f;
                    vk_emit_shaped_run(v, atlas, rslot, rfpx, scale, tflags, ls_em, text_x, pen_y,
                                       rcol, rdark, rul, clip, mat, opacity,
                                       txt + p, run_end - p, &adv);
                    pen_x = text_x + adv + (ins.right_inner + ins.right_outer) * scale;
                    prev_run = true;
                    p = run_end;
                }
            }
            pen_y += line_h_phys;
            if (pos < len && txt[pos] == '\n') pos++;
        }
        return;
    }

    /* Plain / word-wrapped multi-line text */
    uint16_t slot = base_slot;
    float max_w_log = cmd->rect.w > 1.0f ? cmd->rect.w : 1e6f;
    float space_w_log = ig_text_atlas_measure_run_ex(atlas, slot, fpx, scale, tflags, 0.0f, " ", 1u);

    float line_y = base_y_phys + baseline_off;
    size_t i = 0u;
    while (i < len) {
        if (txt[i] == '\n') {
            line_y += line_h_phys;
            i++;
            continue;
        }
        if (!cmd->wrap) {
            size_t ls = i;
            while (i < len && txt[i] != '\n') i++;
            float dx = 0.0f;
            if (cmd->text_align != 0u && i > ls) {
                float lw = ig_text_atlas_measure_run_ex(atlas, slot, fpx, scale, tflags, ls_em, txt + ls, i - ls);
                if (cmd->text_align == (uint8_t)IG_TEXT_CENTER) dx = fmaxf(0.0f, (cmd->rect.w - lw) * 0.5f);
                else if (cmd->text_align == (uint8_t)IG_TEXT_RIGHT) dx = fmaxf(0.0f, cmd->rect.w - lw);
            }
            vk_emit_shaped_run(v, atlas, slot, fpx, scale, tflags, ls_em, base_x_phys + dx * scale, line_y,
                               cmd->color, stem_dark, false, clip, mat, opacity,
                               txt + ls, i - ls, NULL);
            if (i < len && txt[i] == '\n') { line_y += line_h_phys; i++; }
            continue;
        }

        /* Word-wrap into one line slice [ls .. le) matching ig_text_atlas_measure_v1_ex 1:1 */
        while (i < len && txt[i] == ' ') i++;
        size_t ls = i;
        size_t le = i;
        float cur_w = 0.0f;
        uint32_t pending_spaces = 0u;
        while (i < len && txt[i] != '\n') {
            if (txt[i] == ' ') {
                if (cur_w > 0.0f) pending_spaces++;
                i++;
                continue;
            }
            size_t ws = i;
            while (i < len && txt[i] != ' ' && txt[i] != '\n') i++;
            size_t wlen = i - ws;
            float ww = wlen > 0u ? ig_text_atlas_measure_run_ex(atlas, slot, fpx, scale, tflags, ls_em, txt + ws, wlen) : 0.0f;
            float sp_track = (cur_w > 0.0f && pending_spaces > 0u) ? ((float)(pending_spaces + 1u) * ls_log) : 0.0f;
            float need = fmaxf(0.0f, cur_w + (float)pending_spaces * space_w_log + sp_track + ww);
            if (cur_w > 0.0f && max_w_log > fpx * 1.5f && need > max_w_log + 0.25f) {
                i = ws; /* push word to next line */
                break;
            }
            cur_w = need;
            le = i;
            pending_spaces = 0u;
        }
        if (le > ls) {
            float dx = 0.0f;
            if (cmd->text_align == (uint8_t)IG_TEXT_CENTER) dx = fmaxf(0.0f, (cmd->rect.w - cur_w) * 0.5f);
            else if (cmd->text_align == (uint8_t)IG_TEXT_RIGHT) dx = fmaxf(0.0f, cmd->rect.w - cur_w);
            vk_emit_shaped_run(v, atlas, slot, fpx, scale, tflags, ls_em, base_x_phys + dx * scale, line_y,
                               cmd->color, stem_dark, false, clip, mat, opacity,
                               txt + ls, le - ls, NULL);
        }
        line_y += line_h_phys;
        if (i < len && txt[i] == '\n') i++;
    }
}

static void vk_evict_dead_shaders(ig_vk_t *v, const ig_ctx_t *ctx) {
    if (!v || !ctx || v->shader_cache_count == 0u) return;
    bool waited = false;
    uint32_t w = 0u;
    for (uint32_t i = 0u; i < v->shader_cache_count; i++) {
        ig_shader_t sid = { v->shaders[i].shader_id };
        if (!ig_shader_is_alive(ctx, sid)) {
            if (v->shaders[i].pipeline != VK_NULL_HANDLE || v->shaders[i].pipeline_1x != VK_NULL_HANDLE) {
                if (!waited) { vkDeviceWaitIdle(v->device); waited = true; }
                if (v->shaders[i].pipeline != VK_NULL_HANDLE) {
                    vkDestroyPipeline(v->device, v->shaders[i].pipeline, NULL);
                }
                if (v->shaders[i].pipeline_1x != VK_NULL_HANDLE) {
                    vkDestroyPipeline(v->device, v->shaders[i].pipeline_1x, NULL);
                }
            }
            continue;
        }
        if (w != i) v->shaders[w] = v->shaders[i];
        w++;
    }
    for (uint32_t i = w; i < v->shader_cache_count; i++) {
        memset(&v->shaders[i], 0, sizeof(v->shaders[i]));
    }
    v->shader_cache_count = w;
}

static VkPipeline vk_get_or_create_shader_pipe(ig_vk_t *v, const ig_ctx_t *ctx,
                                               uint32_t shader_id, bool for_drs_1x) {
    if (!v || !ctx || shader_id == 0u || !v->shader_vs) return VK_NULL_HANDLE;
    ig_shader_t sh = { shader_id };
    const ig_shader_desc_t *desc = ig_shader_get_desc(ctx, sh);
    if (!desc || !desc->spirv_words || desc->spirv_word_count == 0u) return VK_NULL_HANDLE;
    uint32_t ver = ig_shader_get_version(ctx, sh);

    int slot = -1;
    bool ver_match = false;
    for (uint32_t i = 0u; i < v->shader_cache_count; i++) {
        if (v->shaders[i].shader_id == shader_id) {
            slot = (int)i;
            ver_match = (v->shaders[i].version == ver);
            if (ver_match) {
                VkPipeline cached = for_drs_1x ? v->shaders[i].pipeline_1x : v->shaders[i].pipeline;
                if (cached != VK_NULL_HANDLE) return cached;
            }
            break;
        }
    }
    if (slot < 0) {
        vk_evict_dead_shaders(v, ctx);
        if (v->shader_cache_count >= IG_VK_MAX_SHADERS) return VK_NULL_HANDLE;
    }

    VkShaderModule fs = vk_shader_mod(v->device, desc->spirv_words,
                                      (size_t)desc->spirv_word_count * sizeof(uint32_t));
    if (!fs) {
        if (slot >= 0 && !ver_match) {
            if (v->shaders[slot].pipeline != VK_NULL_HANDLE || v->shaders[slot].pipeline_1x != VK_NULL_HANDLE) {
                vkDeviceWaitIdle(v->device);
                if (v->shaders[slot].pipeline != VK_NULL_HANDLE) {
                    vkDestroyPipeline(v->device, v->shaders[slot].pipeline, NULL);
                }
                if (v->shaders[slot].pipeline_1x != VK_NULL_HANDLE) {
                    vkDestroyPipeline(v->device, v->shaders[slot].pipeline_1x, NULL);
                }
            }
            uint32_t last = --v->shader_cache_count;
            if ((uint32_t)slot < last) v->shaders[slot] = v->shaders[last];
            memset(&v->shaders[last], 0, sizeof(v->shaders[last]));
        }
        return VK_NULL_HANDLE;
    }

    VkPipelineShaderStageCreateInfo stages[2] = {
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
          .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = v->shader_vs, .pName = "main" },
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
          .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = fs, .pName = "main" },
    };
    VkPipelineVertexInputStateCreateInfo vi = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
    };
    VkPipelineInputAssemblyStateCreateInfo ia = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
    };
    VkPipelineViewportStateCreateInfo vp_st = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1u, .scissorCount = 1u,
    };
    VkPipelineRasterizationStateCreateInfo rs = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode = VK_CULL_MODE_NONE,
        .frontFace = VK_FRONT_FACE_CLOCKWISE,
        .lineWidth = 1.0f,
    };
    VkPipelineMultisampleStateCreateInfo ms_st = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = for_drs_1x ? VK_SAMPLE_COUNT_1_BIT : v->scene_samples,
    };
    VkDynamicState dyn_states[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dyn = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = 2u, .pDynamicStates = dyn_states,
    };
    VkPipelineColorBlendAttachmentState premul = {
        .blendEnable = VK_TRUE,
        .srcColorBlendFactor = VK_BLEND_FACTOR_ONE,
        .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .colorBlendOp = VK_BLEND_OP_ADD,
        .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
        .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .alphaBlendOp = VK_BLEND_OP_ADD,
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                          VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
    };
    VkPipelineColorBlendStateCreateInfo cb = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1u, .pAttachments = &premul,
    };
    VkGraphicsPipelineCreateInfo gpi = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .stageCount = 2u, .pStages = stages,
        .pVertexInputState = &vi, .pInputAssemblyState = &ia,
        .pViewportState = &vp_st, .pRasterizationState = &rs,
        .pMultisampleState = &ms_st, .pColorBlendState = &cb,
        .pDynamicState = &dyn, .layout = v->shader_pl,
        .renderPass = for_drs_1x ? v->rp_drs_clear : v->rp_scene_clear,
    };
    VkPipeline pipe = VK_NULL_HANDLE;
    VkResult res = vkCreateGraphicsPipelines(v->device, VK_NULL_HANDLE, 1u, &gpi, NULL, &pipe);
    vkDestroyShaderModule(v->device, fs, NULL);
    if (res != VK_SUCCESS || pipe == VK_NULL_HANDLE) {
        if (slot >= 0 && !ver_match) {
            if (v->shaders[slot].pipeline != VK_NULL_HANDLE || v->shaders[slot].pipeline_1x != VK_NULL_HANDLE) {
                vkDeviceWaitIdle(v->device);
                if (v->shaders[slot].pipeline != VK_NULL_HANDLE) {
                    vkDestroyPipeline(v->device, v->shaders[slot].pipeline, NULL);
                }
                if (v->shaders[slot].pipeline_1x != VK_NULL_HANDLE) {
                    vkDestroyPipeline(v->device, v->shaders[slot].pipeline_1x, NULL);
                }
            }
            uint32_t last = --v->shader_cache_count;
            if ((uint32_t)slot < last) v->shaders[slot] = v->shaders[last];
            memset(&v->shaders[last], 0, sizeof(v->shaders[last]));
        }
        return VK_NULL_HANDLE;
    }

    if (slot < 0) {
        slot = (int)v->shader_cache_count++;
        memset(&v->shaders[slot], 0, sizeof(v->shaders[slot]));
    } else if (!ver_match) {
        if (v->shaders[slot].pipeline != VK_NULL_HANDLE || v->shaders[slot].pipeline_1x != VK_NULL_HANDLE) {
            vkDeviceWaitIdle(v->device);
            if (v->shaders[slot].pipeline != VK_NULL_HANDLE) {
                vkDestroyPipeline(v->device, v->shaders[slot].pipeline, NULL);
                v->shaders[slot].pipeline = VK_NULL_HANDLE;
            }
            if (v->shaders[slot].pipeline_1x != VK_NULL_HANDLE) {
                vkDestroyPipeline(v->device, v->shaders[slot].pipeline_1x, NULL);
                v->shaders[slot].pipeline_1x = VK_NULL_HANDLE;
            }
        }
    }
    v->shaders[slot].shader_id = shader_id;
    v->shaders[slot].version   = ver;
    if (for_drs_1x) v->shaders[slot].pipeline_1x = pipe;
    else            v->shaders[slot].pipeline    = pipe;
    return pipe;
}

typedef struct {
    float    x0, y0, x1, y1;
    uint32_t shadow_node_raw; /* non-zero iff this dirty rect came solely from IG_CMD_SHADOW of that node */
} vk_dirty_rect_t;

static void vk_xform_aabb(vk_mat2d_t m, float x, float y, float w, float h,
                          const float clip[4], float *ox0, float *oy0, float *ox1, float *oy1) {
    float cx[4] = { x, x + w, x, x + w };
    float cy[4] = { y, y, y + h, y + h };
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
    for (int k = 0; k < 4; k++) {
        float sx = m.a * cx[k] + m.b * cy[k] + m.tx;
        float sy = m.c * cx[k] + m.d * cy[k] + m.ty;
        if (sx < x0) x0 = sx;
        if (sy < y0) y0 = sy;
        if (sx > x1) x1 = sx;
        if (sy > y1) y1 = sy;
    }
    if (clip) {
        if (x0 < clip[0]) x0 = clip[0];
        if (y0 < clip[1]) y0 = clip[1];
        if (x1 > clip[2]) x1 = clip[2];
        if (y1 > clip[3]) y1 = clip[3];
    }
    *ox0 = x0; *oy0 = y0; *ox1 = x1; *oy1 = y1;
}

static void vk_record_dirty(vk_dirty_rect_t *rects, uint32_t *count, bool have_blur,
                            float x0, float y0, float x1, float y1, uint32_t shadow_node_raw) {
    if (!have_blur || x1 <= x0 || y1 <= y0) return;
    if (*count > 0u) {
        vk_dirty_rect_t *last = &rects[*count - 1u];
        if (last->shadow_node_raw == shadow_node_raw &&
            x0 < last->x1 && x1 > last->x0 &&
            y0 < last->y1 && y1 > last->y0) {
            if (x0 < last->x0) last->x0 = x0;
            if (y0 < last->y0) last->y0 = y0;
            if (x1 > last->x1) last->x1 = x1;
            if (y1 > last->y1) last->y1 = y1;
            return;
        }
    }
    if (*count < 64u) {
        rects[*count].x0 = x0;
        rects[*count].y0 = y0;
        rects[*count].x1 = x1;
        rects[*count].y1 = y1;
        rects[*count].shadow_node_raw = shadow_node_raw;
        (*count)++;
    } else {
        /* Conservative union into slot 0 when dirty list saturates */
        vk_dirty_rect_t *r0 = &rects[0];
        if (x0 < r0->x0) r0->x0 = x0;
        if (y0 < r0->y0) r0->y0 = y0;
        if (x1 > r0->x1) r0->x1 = x1;
        if (y1 > r0->y1) r0->y1 = y1;
        r0->shadow_node_raw = 0u;
    }
}

static void vk_flatten_render_plan(ig_vk_t *v, const ig_render_plan_t *plan,
                                   uint32_t phys_w, uint32_t phys_h, float scale, bool is_dark) {
    v->quad_count        = 0u;
    v->vec_vtx_count     = 0u;
    v->vec_idx_count     = 0u;
    v->shader_draw_count = 0u;
    v->op_count          = 0u;
    if (!plan) return;

    /* Copy pre-tessellated vector vertices & indices once into current frame slot */
    bool vec_vtx_clamped = false;
    if (plan->vec_mesh.vtx_count > 0u && plan->vec_mesh.idx_count > 0u) {
        uint32_t fi = v->frame_idx;
        uint32_t vc = plan->vec_mesh.vtx_count;
        uint32_t ic = plan->vec_mesh.idx_count;
        if (vc > IG_VK_MAX_VEC_VERTS) { vc = IG_VK_MAX_VEC_VERTS; vec_vtx_clamped = true; }
        if (ic > IG_VK_MAX_VEC_INDICES) ic = IG_VK_MAX_VEC_INDICES;
        memcpy(v->vec_vtx_map[fi], plan->vec_mesh.verts, (size_t)vc * sizeof(ig_vec_vtx_t));
        memcpy(v->vec_idx_map[fi], plan->vec_mesh.indices, (size_t)ic * sizeof(uint32_t));
        v->vec_vtx_count = vc;
        v->vec_idx_count = ic;
    }

    vk_clip_entry_t clip_stack[32];
    int             clip_sp = 0;
    memset(&clip_stack[0], 0, sizeof(clip_stack[0]));
    clip_stack[0].screen_rect[0] = 0.0f;
    clip_stack[0].screen_rect[1] = 0.0f;
    clip_stack[0].screen_rect[2] = (float)phys_w;
    clip_stack[0].screen_rect[3] = (float)phys_h;
    memset(v->cur_clip_radii, 0, sizeof(v->cur_clip_radii));

    vk_mat2d_t mat_stack[32];
    float      op_stack[32];
    int        lay_sp = 0;
    mat_stack[0] = mat2d_identity();
    op_stack[0]  = 1.0f;

    /* Sibling backdrop-blur coalescing: reuse already-blurred half_img whenever no overlapping
     * foreground geometry has been drawn since the last Kawase blur pass of matching radius! */
    bool            have_blur        = false;
    bool            have_drs_shader  = false;
    int32_t         last_blur_q      = -1;
    int32_t         last_blur_op_idx = -1;
    vk_dirty_rect_t dirty_rects[64];
    uint32_t        dirty_count      = 0u;

    for (uint32_t i = 0u; i < plan->cmd_count; i++) {
        const ig_render_cmd_t *c = &plan->cmds[i];
        vk_mat2d_t             mat = mat_stack[lay_sp];
        float                  op  = op_stack[lay_sp];
        const vk_clip_entry_t *ce  = &clip_stack[clip_sp];
        bool                   use_oriented = ce->has_oriented && mat2d_approx_eq(mat, ce->clip_mat);
        const float           *screen_clip  = ce->screen_rect;
        const float           *clip         = use_oriented ? ce->local_rect : ce->screen_rect;
        if (use_oriented) {
            for (int rk = 0; rk < 4; rk++) v->cur_clip_radii[rk] = -(ce->local_radii[rk] + 1.0f);
        } else {
            memcpy(v->cur_clip_radii, ce->screen_radii, sizeof(v->cur_clip_radii));
        }

        switch (c->kind) {
            case IG_CMD_CLIP_PUSH:
                if (clip_sp + 1 < 32) {
                    float nx0, ny0, nx1, ny1;
                    float nr[4];
                    if (c->border_w > 0.01f && c->rect.w > 0.0f && c->rect.h > 0.0f) {
                        float bw = c->border_w;
                        float bw_phys = fmaxf(1.0f, roundf(bw * scale));
                        nx0 = roundf((c->rect.x - bw) * scale) + bw_phys;
                        ny0 = roundf((c->rect.y - bw) * scale) + bw_phys;
                        nx1 = roundf((c->rect.x + c->rect.w + bw) * scale) - bw_phys;
                        ny1 = roundf((c->rect.y + c->rect.h + bw) * scale) - bw_phys;
                        if (nx1 < nx0) nx1 = nx0;
                        if (ny1 < ny0) ny1 = ny0;
                        nr[0] = (c->radius.tl > 0.001f) ? fmaxf(0.0f, (c->radius.tl + bw) * scale - bw_phys) : 0.0f;
                        nr[1] = (c->radius.tr > 0.001f) ? fmaxf(0.0f, (c->radius.tr + bw) * scale - bw_phys) : 0.0f;
                        nr[2] = (c->radius.br > 0.001f) ? fmaxf(0.0f, (c->radius.br + bw) * scale - bw_phys) : 0.0f;
                        nr[3] = (c->radius.bl > 0.001f) ? fmaxf(0.0f, (c->radius.bl + bw) * scale - bw_phys) : 0.0f;
                    } else {
                        nx0 = roundf(c->rect.x * scale);
                        ny0 = roundf(c->rect.y * scale);
                        nx1 = roundf((c->rect.x + c->rect.w) * scale);
                        ny1 = roundf((c->rect.y + c->rect.h) * scale);
                        nr[0] = c->radius.tl * scale;
                        nr[1] = c->radius.tr * scale;
                        nr[2] = c->radius.br * scale;
                        nr[3] = c->radius.bl * scale;
                    }
                    vk_clip_entry_t *ne = &clip_stack[clip_sp + 1];
                    memset(ne, 0, sizeof(*ne));
                    bool mat_axis = (fabsf(mat.b) < 1e-4f && fabsf(mat.c) < 1e-4f);
                    if (mat_axis) {
                        float tx0 = mat.a * nx0 + mat.tx;
                        float tx1 = mat.a * nx1 + mat.tx;
                        if (tx0 > tx1) { float t = tx0; tx0 = tx1; tx1 = t; }
                        float ty0 = mat.d * ny0 + mat.ty;
                        float ty1 = mat.d * ny1 + mat.ty;
                        if (ty0 > ty1) { float t = ty0; ty0 = ty1; ty1 = t; }
                        float rsc = fminf(fabsf(mat.a), fabsf(mat.d));
                        for (int rk = 0; rk < 4; rk++) nr[rk] *= rsc;

                        float ix0 = fmaxf(screen_clip[0], tx0);
                        float iy0 = fmaxf(screen_clip[1], ty0);
                        float ix1 = fminf(screen_clip[2], tx1);
                        float iy1 = fminf(screen_clip[3], ty1);
                        ne->screen_rect[0] = ix0;
                        ne->screen_rect[1] = iy0;
                        ne->screen_rect[2] = ix1;
                        ne->screen_rect[3] = iy1;
                        const float *pr = ce->screen_radii;
                        float r_tl = (ix0 > tx0 + 0.5f || iy0 > ty0 + 0.5f) ? 0.0f : nr[0];
                        float r_tr = (ix1 < tx1 - 0.5f || iy0 > ty0 + 0.5f) ? 0.0f : nr[1];
                        float r_br = (ix1 < tx1 - 0.5f || iy1 < ty1 - 0.5f) ? 0.0f : nr[2];
                        float r_bl = (ix0 > tx0 + 0.5f || iy1 < ty1 - 0.5f) ? 0.0f : nr[3];
                        if (ix0 <= screen_clip[0] + 1.0f && iy0 <= screen_clip[1] + 1.0f) r_tl = fmaxf(r_tl, pr[0]);
                        if (ix1 >= screen_clip[2] - 1.0f && iy0 <= screen_clip[1] + 1.0f) r_tr = fmaxf(r_tr, pr[1]);
                        if (ix1 >= screen_clip[2] - 1.0f && iy1 >= screen_clip[3] - 1.0f) r_br = fmaxf(r_br, pr[2]);
                        if (ix0 <= screen_clip[0] + 1.0f && iy1 >= screen_clip[3] - 1.0f) r_bl = fmaxf(r_bl, pr[3]);
                        ne->screen_radii[0] = r_tl;
                        ne->screen_radii[1] = r_tr;
                        ne->screen_radii[2] = r_br;
                        ne->screen_radii[3] = r_bl;
                        ne->has_oriented = false;
                    } else {
                        float ax0, ay0, ax1, ay1;
                        vk_xform_aabb(mat, nx0, ny0, nx1 - nx0, ny1 - ny0, screen_clip, &ax0, &ay0, &ax1, &ay1);
                        ne->screen_rect[0] = ax0;
                        ne->screen_rect[1] = ay0;
                        ne->screen_rect[2] = ax1;
                        ne->screen_rect[3] = ay1;
                        ne->has_oriented   = true;
                        ne->clip_mat       = mat;
                        if (ce->has_oriented && mat2d_approx_eq(mat, ce->clip_mat)) {
                            float lx0 = fmaxf(ce->local_rect[0], nx0);
                            float ly0 = fmaxf(ce->local_rect[1], ny0);
                            float lx1 = fminf(ce->local_rect[2], nx1);
                            float ly1 = fminf(ce->local_rect[3], ny1);
                            ne->local_rect[0] = lx0; ne->local_rect[1] = ly0;
                            ne->local_rect[2] = lx1; ne->local_rect[3] = ly1;
                            const float *pr = ce->local_radii;
                            float r_tl = (lx0 > nx0 + 0.5f || ly0 > ny0 + 0.5f) ? 0.0f : nr[0];
                            float r_tr = (lx1 < nx1 - 0.5f || ly0 > ny0 + 0.5f) ? 0.0f : nr[1];
                            float r_br = (lx1 < nx1 - 0.5f || ly1 < ny1 - 0.5f) ? 0.0f : nr[2];
                            float r_bl = (lx0 > nx0 + 0.5f || ly1 < ny1 - 0.5f) ? 0.0f : nr[3];
                            if (lx0 <= ce->local_rect[0] + 1.0f && ly0 <= ce->local_rect[1] + 1.0f) r_tl = fmaxf(r_tl, pr[0]);
                            if (lx1 >= ce->local_rect[2] - 1.0f && ly0 <= ce->local_rect[1] + 1.0f) r_tr = fmaxf(r_tr, pr[1]);
                            if (lx1 >= ce->local_rect[2] - 1.0f && ly1 >= ce->local_rect[3] - 1.0f) r_br = fmaxf(r_br, pr[2]);
                            if (lx0 <= ce->local_rect[0] + 1.0f && ly1 >= ce->local_rect[3] - 1.0f) r_bl = fmaxf(r_bl, pr[3]);
                            ne->local_radii[0] = r_tl; ne->local_radii[1] = r_tr;
                            ne->local_radii[2] = r_br; ne->local_radii[3] = r_bl;
                        } else {
                            ne->local_rect[0] = nx0; ne->local_rect[1] = ny0;
                            ne->local_rect[2] = nx1; ne->local_rect[3] = ny1;
                            memcpy(ne->local_radii, nr, sizeof(ne->local_radii));
                        }
                    }
                    clip_sp++;
                }
                break;

            case IG_CMD_CLIP_POP:
                if (clip_sp > 0) clip_sp--;
                break;

            case IG_CMD_LAYER_PUSH:
                if (lay_sp + 1 < 32) {
                    vk_mat2d_t lm = mat2d_from_layer(c->transform, c->rect, scale);
                    mat_stack[lay_sp + 1] = mat2d_mul(mat, lm);
                    op_stack[lay_sp + 1]  = op * c->opacity;
                    lay_sp++;
                }
                break;

            case IG_CMD_LAYER_POP:
                if (lay_sp > 0) lay_sp--;
                break;

            case IG_CMD_BACKDROP_BLUR: {
                float blur_phys = c->blur_px * scale;
                int32_t bq = (int32_t)lroundf(blur_phys * 2.0f);
                float bx0, by0, bx1, by1;
                vk_xform_aabb(mat, c->rect.x * scale, c->rect.y * scale,
                              c->rect.w * scale, c->rect.h * scale, screen_clip, &bx0, &by0, &bx1, &by1);
                bool can_reuse = false;
                if (have_blur && bq == last_blur_q) {
                    /* Exact screen-rect overlap check: disjoint sibling cards/bars separated by
                     * 6-24px gutters share the same Kawase backdrop blur without cross-bleed,
                     * while overlapping modals/popovers/menus always trigger a fresh blur. */
                    can_reuse = true;
                    for (uint32_t di = 0u; di < dirty_count; di++) {
                        if (dirty_rects[di].shadow_node_raw != 0u &&
                            dirty_rects[di].shadow_node_raw == c->node.raw) {
                            continue;
                        }
                        if (bx0 < dirty_rects[di].x1 && bx1 > dirty_rects[di].x0 &&
                            by0 < dirty_rects[di].y1 && by1 > dirty_rects[di].y0) {
                            can_reuse = false;
                            break;
                        }
                    }
                }
                if (bx1 > bx0 && by1 > by0) {
                    float pad = ceilf(fminf(blur_phys, 32.0f) * 2.5f) + 24.0f;
                    float px0 = fmaxf(0.0f, bx0 - pad);
                    float py0 = fmaxf(0.0f, by0 - pad);
                    float px1 = fminf((float)phys_w, bx1 + pad);
                    float py1 = fminf((float)phys_h, by1 + pad);
                    if (!can_reuse && v->op_count < IG_VK_MAX_OPS) {
                        uint32_t op_idx = v->op_count++;
                        ig_vk_op_t *bo = &v->ops[op_idx];
                        memset(bo, 0, sizeof(*bo));
                        bo->kind         = IG_VK_OP_BLUR;
                        bo->blur_px      = blur_phys;
                        bo->blur_rect[0] = px0;
                        bo->blur_rect[1] = py0;
                        bo->blur_rect[2] = px1;
                        bo->blur_rect[3] = py1;
                        have_blur        = true;
                        last_blur_q      = bq;
                        last_blur_op_idx = (int32_t)op_idx;
                        dirty_count      = 0u;
                    } else if (can_reuse && last_blur_op_idx >= 0 && (uint32_t)last_blur_op_idx < v->op_count) {
                        ig_vk_op_t *bo = &v->ops[last_blur_op_idx];
                        if (bo->kind == IG_VK_OP_BLUR) {
                            if (px0 < bo->blur_rect[0]) bo->blur_rect[0] = px0;
                            if (py0 < bo->blur_rect[1]) bo->blur_rect[1] = py0;
                            if (px1 > bo->blur_rect[2]) bo->blur_rect[2] = px1;
                            if (py1 > bo->blur_rect[3]) bo->blur_rect[3] = py1;
                        }
                    }
                }
                ig_gpu_quad_t q;
                memset(&q, 0, sizeof(q));
                q.rect[0] = c->rect.x * scale; q.rect[1] = c->rect.y * scale;
                q.rect[2] = c->rect.w * scale; q.rect[3] = c->rect.h * scale;
                q.radii[0] = c->radius.tl * scale; q.radii[1] = c->radius.tr * scale;
                q.radii[2] = c->radius.br * scale; q.radii[3] = c->radius.bl * scale;
                q.fill_rgba[0] = c->color.r; q.fill_rgba[1] = c->color.g;
                q.fill_rgba[2] = c->color.b; q.fill_rgba[3] = c->color.a;
                q.border_rgba[0] = c->border_color.r; q.border_rgba[1] = c->border_color.g;
                q.border_rgba[2] = c->border_color.b; q.border_rgba[3] = c->border_color.a;
                memcpy(q.clip_rect, clip, sizeof(q.clip_rect));
                q.params[0] = 3.0f; /* kind = backdrop blur / carved thick-crystal glass */
                q.params[1] = c->glass_crystal ? ((c->glass_bevel_px > 0.5f ? c->glass_bevel_px : 7.0f) * scale) : 0.0f;
                q.params[2] = c->glass_crystal ? 1.0f : 0.0f;
                q.params[3] = is_dark ? 1.0f : 0.0f;
                q.xform_mat[0] = mat.a; q.xform_mat[1] = mat.b; q.xform_mat[2] = mat.c; q.xform_mat[3] = mat.d;
                q.xform_t[0] = mat.tx; q.xform_t[1] = mat.ty; q.xform_t[2] = op;
                vk_push_quad(v, &q);
                vk_record_dirty(dirty_rects, &dirty_count, have_blur, bx0, by0, bx1, by1, 0u);
                break;
            }

            case IG_CMD_SHADOW: {
                ig_gpu_quad_t q;
                memset(&q, 0, sizeof(q));
                q.rect[0] = c->rect.x * scale; q.rect[1] = c->rect.y * scale;
                q.rect[2] = c->rect.w * scale; q.rect[3] = c->rect.h * scale;
                q.uv[0] = c->shadow_ox * scale; q.uv[1] = c->shadow_oy * scale;
                q.uv[2] = c->shadow_blur * scale; q.uv[3] = c->shadow_spread * scale;
                q.fill_rgba[0] = c->color.r; q.fill_rgba[1] = c->color.g;
                q.fill_rgba[2] = c->color.b; q.fill_rgba[3] = c->color.a;
                q.radii[0] = c->radius.tl * scale; q.radii[1] = c->radius.tr * scale;
                q.radii[2] = c->radius.br * scale; q.radii[3] = c->radius.bl * scale;
                memcpy(q.clip_rect, clip, sizeof(q.clip_rect));
                q.params[0] = 2.0f; /* kind = analytical erf shadow */
                q.xform_mat[0] = mat.a; q.xform_mat[1] = mat.b; q.xform_mat[2] = mat.c; q.xform_mat[3] = mat.d;
                q.xform_t[0] = mat.tx; q.xform_t[1] = mat.ty; q.xform_t[2] = op;
                vk_push_quad(v, &q);
                /* Do not let soft outer shadow aprons invalidate disjoint sibling cards' backdrop blur */
                break;
            }

            case IG_CMD_RECT: {
                ig_gpu_quad_t q;
                memset(&q, 0, sizeof(q));
                bool is_axis = (fabsf(mat.b) < 1e-4f && fabsf(mat.c) < 1e-4f &&
                                fabsf(mat.a - 1.0f) < 1e-4f && fabsf(mat.d - 1.0f) < 1e-4f);
                if (is_axis) {
                    float rx0 = roundf(c->rect.x * scale);
                    float ry0 = roundf(c->rect.y * scale);
                    float rx1 = roundf((c->rect.x + c->rect.w) * scale);
                    float ry1 = roundf((c->rect.y + c->rect.h) * scale);
                    q.rect[0] = rx0; q.rect[1] = ry0;
                    q.rect[2] = (c->rect.w <= 4.0f)
                              ? fmaxf(1.0f, roundf(c->rect.w * scale))
                              : fmaxf(1.0f, rx1 - rx0);
                    q.rect[3] = (c->rect.h <= 4.0f)
                              ? fmaxf(1.0f, roundf(c->rect.h * scale))
                              : fmaxf(1.0f, ry1 - ry0);
                } else {
                    q.rect[0] = c->rect.x * scale; q.rect[1] = c->rect.y * scale;
                    q.rect[2] = c->rect.w * scale; q.rect[3] = c->rect.h * scale;
                }
                q.fill_rgba[0] = c->color.r; q.fill_rgba[1] = c->color.g;
                q.fill_rgba[2] = c->color.b; q.fill_rgba[3] = c->color.a;
                q.border_rgba[0] = c->border_color.r; q.border_rgba[1] = c->border_color.g;
                q.border_rgba[2] = c->border_color.b; q.border_rgba[3] = c->border_color.a;
                q.radii[0] = c->radius.tl * scale; q.radii[1] = c->radius.tr * scale;
                q.radii[2] = c->radius.br * scale; q.radii[3] = c->radius.bl * scale;
                memcpy(q.clip_rect, clip, sizeof(q.clip_rect));
                q.params[0] = 0.0f; /* kind = rounded rect */
                q.params[1] = (is_axis && c->border_w > 0.01f)
                            ? fmaxf(1.0f, roundf(c->border_w * scale))
                            : (c->border_w * scale);
                q.params[2] = (float)c->bg_kind;
                q.params[3] = c->grad_angle_deg * (3.14159265358979323846f / 180.0f);
                q.xform_mat[0] = mat.a; q.xform_mat[1] = mat.b; q.xform_mat[2] = mat.c; q.xform_mat[3] = mat.d;
                q.xform_t[0] = mat.tx; q.xform_t[1] = mat.ty; q.xform_t[2] = op;
                q.xform_t[3] = (float)(c->grad_stop_count >= 2u ? c->grad_stop_count : 2u);
                q.extra1[0]  = c->inner_rim;
                q.extra1[1]  = c->tactile_sheen;
                q.extra1[2]  = fmaxf(1.0f, scale);
                q.extra1[3]  = c->light_perim;
                if (c->bg_kind == IG_BG_LINEAR_GRAD || c->bg_kind == IG_BG_RADIAL_GRAD) {
                    const ig_grad_stop_t *gs = c->grad_stops;
                    q.grad_s0[0] = gs[0].color.r; q.grad_s0[1] = gs[0].color.g; q.grad_s0[2] = gs[0].color.b; q.grad_s0[3] = gs[0].color.a;
                    q.grad_s1[0] = gs[1].color.r; q.grad_s1[1] = gs[1].color.g; q.grad_s1[2] = gs[1].color.b; q.grad_s1[3] = gs[1].color.a;
                    q.grad_s2[0] = gs[2].color.r; q.grad_s2[1] = gs[2].color.g; q.grad_s2[2] = gs[2].color.b; q.grad_s2[3] = gs[2].color.a;
                    q.grad_s3[0] = gs[3].color.r; q.grad_s3[1] = gs[3].color.g; q.grad_s3[2] = gs[3].color.b; q.grad_s3[3] = gs[3].color.a;
                    q.grad_pos[0] = gs[0].pos; q.grad_pos[1] = gs[1].pos; q.grad_pos[2] = gs[2].pos; q.grad_pos[3] = gs[3].pos;
                }
                vk_push_quad(v, &q);
                if (have_blur) {
                    float rx0, ry0, rx1, ry1;
                    vk_xform_aabb(mat, q.rect[0], q.rect[1], q.rect[2], q.rect[3], screen_clip, &rx0, &ry0, &rx1, &ry1);
                    vk_record_dirty(dirty_rects, &dirty_count, have_blur, rx0, ry0, rx1, ry1, 0u);
                }
                break;
            }

            case IG_CMD_TEXT:
                vk_emit_text_cmd(v, plan, c, scale, is_dark, clip, mat, op);
                if (have_blur) {
                    float tx0, ty0, tx1, ty1;
                    vk_xform_aabb(mat, c->rect.x * scale, c->rect.y * scale,
                                  c->rect.w * scale, c->rect.h * scale, screen_clip, &tx0, &ty0, &tx1, &ty1);
                    vk_record_dirty(dirty_rects, &dirty_count, have_blur, tx0, ty0, tx1, ty1, 0u);
                }
                break;

            case IG_CMD_ICON:
            case IG_CMD_VECTOR_PATH:
                if (c->vec_idx_count > 0u && c->vec_idx_offset + c->vec_idx_count <= v->vec_idx_count &&
                    c->vec_vtx_offset < v->vec_vtx_count &&
                    v->op_count < IG_VK_MAX_OPS) {
                    bool idx_ok = true;
                    if (vec_vtx_clamped) {
                        for (uint32_t vi = 0u; vi < c->vec_idx_count; vi++) {
                            if (plan->vec_mesh.indices[c->vec_idx_offset + vi] >= v->vec_vtx_count) {
                                idx_ok = false;
                                break;
                            }
                        }
                    }
                    if (!idx_ok) break;
                    ig_vk_op_t *vo = &v->ops[v->op_count++];
                    memset(vo, 0, sizeof(*vo));
                    vo->kind  = IG_VK_OP_VECTOR;
                    vo->first = c->vec_idx_offset;
                    vo->count = c->vec_idx_count;
                    vo->vec_pc.viewport_scale_op[0] = (float)phys_w;
                    vo->vec_pc.viewport_scale_op[1] = (float)phys_h;
                    vo->vec_pc.viewport_scale_op[2] = scale;
                    vo->vec_pc.viewport_scale_op[3] = op;
                    memcpy(vo->vec_pc.clip_rect, clip, sizeof(vo->vec_pc.clip_rect));
                    vo->vec_pc.xform_mat[0] = mat.a; vo->vec_pc.xform_mat[1] = mat.b;
                    vo->vec_pc.xform_mat[2] = mat.c; vo->vec_pc.xform_mat[3] = mat.d;
                    vo->vec_pc.xform_t[0]   = mat.tx; vo->vec_pc.xform_t[1] = mat.ty;
                    vo->vec_pc.xform_t[2]   = use_oriented ? 1.0f : 0.0f;
                    if (have_blur) {
                        float vx0, vy0, vx1, vy1;
                        vk_xform_aabb(mat, c->rect.x * scale, c->rect.y * scale,
                                      c->rect.w * scale, c->rect.h * scale, screen_clip, &vx0, &vy0, &vx1, &vy1);
                        vk_record_dirty(dirty_rects, &dirty_count, have_blur, vx0, vy0, vx1, vy1, 0u);
                    }
                }
                break;

            case IG_CMD_SHADER: {
                if (c->shader_id != 0u && v->shader_draw_count < IG_VK_MAX_SHADER_DRAWS &&
                    v->op_count < IG_VK_MAX_OPS) {
                    float drs_req = plan->shader_render_scale;
                    bool use_drs  = (drs_req >= 0.25f && drs_req < 0.99f && phys_w >= 64u && phys_h >= 64u);
                    if (use_drs && have_drs_shader) {
                        /* Only split the 4x MSAA scene pass for a second+ DRS shader when its
                         * physical footprint is large enough (>= 35% viewport) to beat split bandwidth. */
                        float vp_area = (float)phys_w * (float)phys_h;
                        float sh_area = (c->rect.w * scale) * (c->rect.h * scale);
                        if (sh_area < vp_area * 0.35f) use_drs = false;
                    }
                    uint32_t drs_w = 0u, drs_h = 0u;
                    float sx = 1.0f, sy = 1.0f, sr = 1.0f;
                    if (use_drs) {
                        drs_w = (uint32_t)lroundf((float)phys_w * drs_req);
                        drs_h = (uint32_t)lroundf((float)phys_h * drs_req);
                        if (drs_w < 64u) drs_w = 64u;
                        if (drs_h < 64u) drs_h = 64u;
                        if (drs_w >= phys_w && drs_h >= phys_h) {
                            use_drs = false;
                            drs_w = drs_h = 0u;
                        } else {
                            if (drs_w > phys_w) drs_w = phys_w;
                            if (drs_h > phys_h) drs_h = phys_h;
                            sx = (float)drs_w / (float)phys_w;
                            sy = (float)drs_h / (float)phys_h;
                            sr = 0.5f * (sx + sy);
                            have_drs_shader = true;
                        }
                    }

                    uint32_t fi   = v->frame_idx;
                    uint32_t slot = v->shader_draw_count++;
                    float *ubo = (float *)(v->shader_ubo_map[fi] + (size_t)slot * (size_t)v->shader_ubo_stride);
                    memset(ubo, 0, IG_SHADER_UBO_BYTES);
                    /* 0: u_rect_px */
                    ubo[0] = c->rect.x * scale * sx; ubo[1] = c->rect.y * scale * sy;
                    ubo[2] = c->rect.w * scale * sx; ubo[3] = c->rect.h * scale * sy;
                    /* 1: u_clip_rect */
                    ubo[4] = clip[0] * sx; ubo[5] = clip[1] * sy;
                    ubo[6] = clip[2] * sx; ubo[7] = clip[3] * sy;
                    /* 2: u_clip_radii */
                    const float *sh_cr = use_oriented ? ce->local_radii : ce->screen_radii;
                    ubo[8]  = sh_cr[0] * sr; ubo[9]  = sh_cr[1] * sr;
                    ubo[10] = sh_cr[2] * sr; ubo[11] = sh_cr[3] * sr;
                    /* 3: u_radii */
                    ubo[12] = c->radius.tl * scale * sr; ubo[13] = c->radius.tr * scale * sr;
                    ubo[14] = c->radius.br * scale * sr; ubo[15] = c->radius.bl * scale * sr;
                    /* 4: u_time_dpi */
                    ubo[16] = c->shader_time_sec; ubo[17] = c->shader_dt_sec;
                    ubo[18] = scale * sr;         ubo[19] = is_dark ? 1.0f : 0.0f;
                    /* 5: u_flags */
                    float plx = -1.0f, ply = -1.0f;
                    if (plan->has_pointer && c->rect.w > 0.5f && c->rect.h > 0.5f) {
                        float lx = plan->pointer_x * scale, ly = plan->pointer_y * scale;
                        (void)mat2d_inv_pt(mat, lx, ly, &lx, &ly);
                        plx = (lx - c->rect.x * scale) / (c->rect.w * scale);
                        ply = (ly - c->rect.y * scale) / (c->rect.h * scale);
                    }
                    ubo[20] = op * c->opacity;
                    ubo[21] = plan->reduced_motion ? 1.0f : 0.0f;
                    ubo[22] = plx;
                    ubo[23] = ply;
                    /* 6: u_theme_bg */
                    ubo[24] = plan->theme_bg.r; ubo[25] = plan->theme_bg.g;
                    ubo[26] = plan->theme_bg.b; ubo[27] = plan->theme_bg.a;
                    /* 7: u_theme_accent */
                    ubo[28] = plan->theme_accent.r; ubo[29] = plan->theme_accent.g;
                    ubo[30] = plan->theme_accent.b; ubo[31] = plan->theme_accent.a;
                    /* 8..31: u_params[24] */
                    if (c->shader_param_count > 0u && plan->shader_params) {
                        uint32_t pc = c->shader_param_count;
                        if (pc > IG_SHADER_MAX_PARAMS) pc = IG_SHADER_MAX_PARAMS;
                        if (c->shader_param_offset + pc <= plan->shader_param_count) {
                            memcpy(ubo + 32, plan->shader_params + c->shader_param_offset,
                                   (size_t)pc * sizeof(float));
                        }
                    }

                    ig_vk_op_t *so = &v->ops[v->op_count++];
                    memset(so, 0, sizeof(*so));
                    so->kind       = IG_VK_OP_SHADER;
                    so->first      = slot;
                    so->count      = c->shader_id;
                    so->image_id   = c->asset_id;
                    so->image_b_id = c->image_b_id;
                    so->drs_w      = drs_w;
                    so->drs_h      = drs_h;
                    so->shader_pc.viewport_extra[0] = use_drs ? (float)drs_w : (float)phys_w;
                    so->shader_pc.viewport_extra[1] = use_drs ? (float)drs_h : (float)phys_h;
                    so->shader_pc.viewport_extra[2] = scale * sr;
                    so->shader_pc.viewport_extra[3] = is_dark ? 1.0f : 0.0f;
                    so->shader_pc.xform_mat[0] = mat.a;
                    so->shader_pc.xform_mat[1] = mat.b * (sx / sy);
                    so->shader_pc.xform_mat[2] = mat.c * (sy / sx);
                    so->shader_pc.xform_mat[3] = mat.d;
                    so->shader_pc.xform_t[0]   = mat.tx * sx;
                    so->shader_pc.xform_t[1]   = mat.ty * sy;
                    so->shader_pc.xform_t[2]   = op * c->opacity;
                    so->shader_pc.xform_t[3]   = use_oriented ? 1.0f : 0.0f;
                    if (have_blur) {
                        float shx0, shy0, shx1, shy1;
                        vk_xform_aabb(mat, c->rect.x * scale, c->rect.y * scale,
                                      c->rect.w * scale, c->rect.h * scale, screen_clip, &shx0, &shy0, &shx1, &shy1);
                        vk_record_dirty(dirty_rects, &dirty_count, have_blur, shx0, shy0, shx1, shy1, 0u);
                    }
                }
                break;
            }

            case IG_CMD_IMAGE: {
                ig_vk_image_t *im = vk_find_image(v, c->asset_id);
                if (!im || c->rect.w <= 0.01f || c->rect.h <= 0.01f) break;
                ig_gpu_quad_t q;
                memset(&q, 0, sizeof(q));
                bool is_axis = (fabsf(mat.b) < 1e-4f && fabsf(mat.c) < 1e-4f &&
                                fabsf(mat.a - 1.0f) < 1e-4f && fabsf(mat.d - 1.0f) < 1e-4f);
                if (is_axis) {
                    float rx0 = roundf(c->rect.x * scale);
                    float ry0 = roundf(c->rect.y * scale);
                    float rx1 = roundf((c->rect.x + c->rect.w) * scale);
                    float ry1 = roundf((c->rect.y + c->rect.h) * scale);
                    q.rect[0] = rx0; q.rect[1] = ry0;
                    q.rect[2] = fmaxf(1.0f, rx1 - rx0);
                    q.rect[3] = fmaxf(1.0f, ry1 - ry0);
                } else {
                    q.rect[0] = c->rect.x * scale; q.rect[1] = c->rect.y * scale;
                    q.rect[2] = c->rect.w * scale; q.rect[3] = c->rect.h * scale;
                }
                q.uv[0] = c->img_uv[0]; q.uv[1] = c->img_uv[1];
                q.uv[2] = c->img_uv[2]; q.uv[3] = c->img_uv[3];
                bool has_tint = (c->color.r > 0.0f || c->color.g > 0.0f || c->color.b > 0.0f || c->color.a > 0.0f);
                q.fill_rgba[0] = has_tint ? c->color.r : 1.0f;
                q.fill_rgba[1] = has_tint ? c->color.g : 1.0f;
                q.fill_rgba[2] = has_tint ? c->color.b : 1.0f;
                q.fill_rgba[3] = has_tint ? c->color.a : 1.0f;
                q.border_rgba[0] = fminf(q.uv[0], q.uv[2]);
                q.border_rgba[1] = fminf(q.uv[1], q.uv[3]);
                q.border_rgba[2] = fmaxf(q.uv[0], q.uv[2]);
                q.border_rgba[3] = fmaxf(q.uv[1], q.uv[3]);
                memcpy(q.clip_rect, clip, sizeof(q.clip_rect));
                q.radii[0] = c->radius.tl * scale; q.radii[1] = c->radius.tr * scale;
                q.radii[2] = c->radius.br * scale; q.radii[3] = c->radius.bl * scale;
                uint32_t img_flg = (im->tex_is_linear ? 1u : 0u)
                                 | ((im->flags & IG_IMAGE_PREMUL) ? 2u : 0u)
                                 | ((im->mip_levels > 1u) ? 4u : 0u)
                                 | (c->img_dimmed ? 8u : 0u);
                q.params[0] = 4.0f; /* kind = image */
                q.params[1] = c->blur_px * scale;
                q.params[2] = c->img_saturation;
                q.params[3] = (float)img_flg;
                q.xform_mat[0] = mat.a; q.xform_mat[1] = mat.b;
                q.xform_mat[2] = mat.c; q.xform_mat[3] = mat.d;
                q.xform_t[0]   = mat.tx; q.xform_t[1] = mat.ty;
                q.xform_t[2]   = op * c->opacity;
                q.xform_t[3]   = (im->mip_levels > 1u) ? (float)(im->mip_levels - 1u) : 0.0f;
                q.extra1[0]    = (float)im->width;
                q.extra1[1]    = (float)im->height;
                vk_push_image_quad(v, &q, c->asset_id);
                if (have_blur) {
                    float ix0, iy0, ix1, iy1;
                    vk_xform_aabb(mat, q.rect[0], q.rect[1], q.rect[2], q.rect[3], screen_clip, &ix0, &iy0, &ix1, &iy1);
                    vk_record_dirty(dirty_rects, &dirty_count, have_blur, ix0, iy0, ix1, iy1, 0u);
                }
                break;
            }
            default:
                break;
        }
    }
}

/* ==================== Dual Kawase Blur Sub-Pass Helper ==================== */

static VkRect2D vk_scale_blur_scissor(const float rect[4], uint32_t src_w, uint32_t src_h,
                                      uint32_t dst_w, uint32_t dst_h) {
    VkRect2D full = { { 0, 0 }, { dst_w, dst_h } };
    if (!rect || src_w == 0u || src_h == 0u || dst_w == 0u || dst_h == 0u) return full;
    if (!(rect[2] > rect[0] && rect[3] > rect[1])) return full;
    float sx = (float)dst_w / (float)src_w;
    float sy = (float)dst_h / (float)src_h;
    int32_t x0 = (int32_t)floorf(rect[0] * sx);
    int32_t y0 = (int32_t)floorf(rect[1] * sy);
    int32_t x1 = (int32_t)ceilf(rect[2] * sx);
    int32_t y1 = (int32_t)ceilf(rect[3] * sy);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x0 >= (int32_t)dst_w) x0 = (int32_t)dst_w - 1;
    if (y0 >= (int32_t)dst_h) y0 = (int32_t)dst_h - 1;
    if (x1 > (int32_t)dst_w) x1 = (int32_t)dst_w;
    if (y1 > (int32_t)dst_h) y1 = (int32_t)dst_h;
    if (x1 <= x0) x1 = x0 + 1;
    if (y1 <= y0) y1 = y0 + 1;
    VkRect2D sc = { { x0, y0 }, { (uint32_t)(x1 - x0), (uint32_t)(y1 - y0) } };
    return sc;
}

static void vk_record_kawase_blur(ig_vk_t *v, VkCommandBuffer cmd, ig_vk_surf_t *s,
                                  float blur_px, const float blur_rect[4]) {
    float radius = ig_clampf(blur_px / 10.0f, 0.75f, 3.0f);
    VkRect2D sc_h = vk_scale_blur_scissor(blur_rect, s->width, s->height, s->half_w, s->half_h);
    VkRect2D sc_q = vk_scale_blur_scissor(blur_rect, s->width, s->height, s->quarter_w, s->quarter_h);

    /* 1. scene_img -> SHADER_READ_ONLY */
    vk_barrier_img(cmd, s->scene_img,
                   VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                   VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);

    /* 2. Downsample: scene -> half (scissored to padded card bounds, full viewport preserves UVs) */
    VkRenderPassBeginInfo rp = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
        .renderPass = v->rp_blur, .framebuffer = s->half_fb,
        .renderArea = sc_h,
    };
    vkCmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
    VkViewport vp_h = { 0.0f, 0.0f, (float)s->half_w, (float)s->half_h, 0.0f, 1.0f };
    vkCmdSetViewport(cmd, 0u, 1u, &vp_h);
    vkCmdSetScissor(cmd, 0u, 1u, &sc_h);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->blur_pipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->blur_pl, 0u, 1u, &s->blur_scene_ds, 0u, NULL);
    ig_vk_blur_pc_t bpc = { { 1.0f / (float)s->width, 1.0f / (float)s->height }, radius, 0 };
    vkCmdPushConstants(cmd, v->blur_pl, VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(bpc), &bpc);
    vkCmdDraw(cmd, 3u, 1u, 0u, 0u);
    vkCmdEndRenderPass(cmd);

    vk_barrier_img(cmd, s->half_img,
                   VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                   VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);

    /* 3. Downsample: half -> quarter */
    rp.framebuffer = s->quarter_fb;
    rp.renderArea  = sc_q;
    vkCmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
    VkViewport vp_q = { 0.0f, 0.0f, (float)s->quarter_w, (float)s->quarter_h, 0.0f, 1.0f };
    vkCmdSetViewport(cmd, 0u, 1u, &vp_q);
    vkCmdSetScissor(cmd, 0u, 1u, &sc_q);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->blur_pl, 0u, 1u, &s->blur_half_ds, 0u, NULL);
    bpc.texel_size[0] = 1.0f / (float)s->half_w;
    bpc.texel_size[1] = 1.0f / (float)s->half_h;
    bpc.offset = radius * 1.15f;
    bpc.mode = 0;
    vkCmdPushConstants(cmd, v->blur_pl, VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(bpc), &bpc);
    vkCmdDraw(cmd, 3u, 1u, 0u, 0u);
    vkCmdEndRenderPass(cmd);

    vk_barrier_img(cmd, s->quarter_img,
                   VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                   VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);

    /* 4. Upsample: quarter -> half (8-tap tent filter) */
    rp.framebuffer = s->half_fb;
    rp.renderArea  = sc_h;
    vkCmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdSetViewport(cmd, 0u, 1u, &vp_h);
    vkCmdSetScissor(cmd, 0u, 1u, &sc_h);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->blur_pl, 0u, 1u, &s->blur_quarter_ds, 0u, NULL);
    bpc.texel_size[0] = 1.0f / (float)s->quarter_w;
    bpc.texel_size[1] = 1.0f / (float)s->quarter_h;
    bpc.offset = radius * 1.25f;
    bpc.mode = 1;
    vkCmdPushConstants(cmd, v->blur_pl, VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(bpc), &bpc);
    vkCmdDraw(cmd, 3u, 1u, 0u, 0u);
    vkCmdEndRenderPass(cmd);

    /* Transition half -> SHADER_READ_ONLY for SDF frosted backdrop read, scene -> COLOR_ATTACHMENT */
    vk_barrier_img(cmd, s->half_img,
                   VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                   VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    vk_barrier_img(cmd, s->scene_img,
                   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                   VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT,
                   VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
}

/* ==================== PNG Writer ==================== */

#ifndef IG_NO_CTL
bool ig_vk_write_png(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h) {
    if (!path || !rgba || w == 0u || h == 0u) return false;
    FILE *fp = fopen(path, "wb");
    if (!fp) return false;
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (!png) { fclose(fp); return false; }
    png_infop info = png_create_info_struct(png);
    if (!info) { png_destroy_write_struct(&png, NULL); fclose(fp); return false; }
    if (setjmp(png_jmpbuf(png))) {
        png_destroy_write_struct(&png, &info);
        fclose(fp);
        return false;
    }
    png_init_io(png, fp);
    png_set_IHDR(png, info, w, h, 8, PNG_COLOR_TYPE_RGBA, PNG_INTERLACE_NONE,
                 PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_write_info(png, info);

    png_bytep *rows = (png_bytep *)malloc((size_t)h * sizeof(png_bytep));
    if (!rows) { png_destroy_write_struct(&png, &info); fclose(fp); return false; }
    for (uint32_t y = 0u; y < h; y++) {
        rows[y] = (png_bytep)(rgba + (size_t)y * (size_t)w * 4u);
    }
    png_write_image(png, rows);
    png_write_end(png, NULL);
    free(rows);
    png_destroy_write_struct(&png, &info);
    fclose(fp);
    return true;
}
#else
bool ig_vk_write_png(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h) {
    (void)path; (void)rgba; (void)w; (void)h;
    return false;
}
#endif

/* ==================== Frame Submission & Presentation ==================== */

static bool vk_ensure_color_atlas(ig_vk_t *v) {
    if (!v || !v->device) return false;
    if (v->color_atlas_img != VK_NULL_HANDLE) return true;
    VkMemoryPropertyFlags host_vis = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    VkDeviceSize stage_sz = (VkDeviceSize)IG_COLOR_ATLAS_W * (VkDeviceSize)IG_COLOR_ATLAS_H * 4u;
    if (!vk_create_img2d(v, IG_COLOR_ATLAS_W, IG_COLOR_ATLAS_H, VK_FORMAT_R8G8B8A8_UNORM,
                         VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                         &v->color_atlas_img, &v->color_atlas_mem, &v->color_atlas_view)) {
        return false;
    }
    if (!vk_create_buf(v, stage_sz, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, host_vis,
                       &v->color_atlas_stage_buf, &v->color_atlas_stage_mem,
                       (void **)&v->color_atlas_stage_map)) {
        vkDestroyImageView(v->device, v->color_atlas_view, NULL); v->color_atlas_view = VK_NULL_HANDLE;
        vkDestroyImage(v->device, v->color_atlas_img, NULL);      v->color_atlas_img  = VK_NULL_HANDLE;
        vkFreeMemory(v->device, v->color_atlas_mem, NULL);        v->color_atlas_mem  = VK_NULL_HANDLE;
        return false;
    }
    memset(v->color_atlas_stage_map, 0, (size_t)stage_sz);
    VkDescriptorSetAllocateInfo ai = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool = v->desc_pool,
        .descriptorSetCount = 1u,
        .pSetLayouts = &v->img_dsl,
    };
    if (vkAllocateDescriptorSets(v->device, &ai, &v->color_atlas_ds) != VK_SUCCESS) {
        vkDestroyBuffer(v->device, v->color_atlas_stage_buf, NULL); v->color_atlas_stage_buf = VK_NULL_HANDLE;
        vkFreeMemory(v->device, v->color_atlas_stage_mem, NULL);    v->color_atlas_stage_mem = VK_NULL_HANDLE;
        v->color_atlas_stage_map = NULL;
        vkDestroyImageView(v->device, v->color_atlas_view, NULL);   v->color_atlas_view = VK_NULL_HANDLE;
        vkDestroyImage(v->device, v->color_atlas_img, NULL);        v->color_atlas_img  = VK_NULL_HANDLE;
        vkFreeMemory(v->device, v->color_atlas_mem, NULL);          v->color_atlas_mem  = VK_NULL_HANDLE;
        return false;
    }
    VkDescriptorImageInfo cii = { v->linear_sampler, v->color_atlas_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet cw = {
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = v->color_atlas_ds, .dstBinding = 0u, .descriptorCount = 1u,
        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &cii,
    };
    vkUpdateDescriptorSets(v->device, 1u, &cw, 0u, NULL);
    v->color_atlas_inited = false;
    return true;
}

bool ig_vk_render_plan(ig_vk_t *v, ig_vk_surf_t *s, const ig_render_plan_t *plan,
                        float dpi_scale, bool is_dark, float time_sec,
                        const float clear_srgb[4],
                        const char *headless_png_out,
                        uint8_t *out_rgba8_or_null) {
    if (!v || !v->device || !s || !plan) return false;
    if (dpi_scale < 0.5f) dpi_scale = 1.0f;
    s->swapchain_out_of_date = false;
    if (!s->headless && (s->swapchain == VK_NULL_HANDLE || s->swap_count == 0u)) {
        s->swapchain_out_of_date = true;
        return false;
    }

    uint32_t fi = v->frame_idx;
    VkCommandBuffer cmd = v->cmds[fi];
    VkFence fence       = v->fences[fi];
    VkSemaphore sem_av  = v->sem_avail[fi];
    VkSemaphore sem_dn  = VK_NULL_HANDLE;

    /* Bounded 100 ms waits so closing/unmapping a Wayland window never hangs in drm_syncobj_array_wait_t */
    const uint64_t wait_ns = UINT64_C(100000000);
    VkResult fr = vkWaitForFences(v->device, 1u, &fence, VK_TRUE, s->headless ? UINT64_MAX : wait_ns);
    if (fr != VK_SUCCESS) {
        return false;
    }

    uint32_t swap_idx = 0u;
    if (!s->headless) {
        VkResult ar = vkAcquireNextImageKHR(v->device, s->swapchain, wait_ns,
                                            sem_av, VK_NULL_HANDLE, &swap_idx);
        if (ar == VK_ERROR_OUT_OF_DATE_KHR) {
            s->swapchain_out_of_date = true;
            return false;
        }
        if (ar == VK_TIMEOUT || ar == VK_NOT_READY) {
            return false;
        }
        if (ar == VK_SUBOPTIMAL_KHR) {
            s->swapchain_out_of_date = true;
        } else if (ar != VK_SUCCESS) {
            s->swapchain_out_of_date = true;
            return false;
        }
        if (swap_idx >= s->swap_count) return false;
        sem_dn = s->sem_done[swap_idx];
    }

    /* Flatten render plan into this frame's mapped GPU buffers & op stream.
     * Guard against mid-frame glyph atlas shelf wipes: if the atlas filled up and
     * reset while rasterizing later text commands, early text quads in this frame
     * would reference cleared atlas UVs. Re-flatten once against the clean shelf
     * (bounded to 1 retry so an impossibly large single frame can never loop). */
    uint32_t atlas_gen = v->text_atlas ? v->text_atlas->reset_gen : 0u;
    uint32_t color_gen = v->text_atlas ? v->text_atlas->color_reset_gen : 0u;
    vk_flatten_render_plan(v, plan, s->width, s->height, dpi_scale, is_dark);
    if (v->text_atlas &&
        (v->text_atlas->reset_gen != atlas_gen || v->text_atlas->color_reset_gen != color_gen)) {
        vk_flatten_render_plan(v, plan, s->width, s->height, dpi_scale, is_dark);
    }

    /* Pre-compile/lookup ALL custom shader pipelines BEFORE command buffer recording / render pass */
    if (v->shader_draw_count > 0u && plan->source_ctx) {
        for (uint32_t i = 0u; i < v->op_count; i++) {
            if (v->ops[i].kind == IG_VK_OP_SHADER) {
                bool drs_1x = (v->ops[i].drs_w > 0u && v->ops[i].drs_h > 0u);
                v->ops[i].shader_pipe = vk_get_or_create_shader_pipe(v, plan->source_ctx, v->ops[i].count, drs_1x);
            }
        }
    }

    vkResetCommandBuffer(cmd, 0u);
    VkCommandBufferBeginInfo cbi = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    if (vkBeginCommandBuffer(cmd, &cbi) != VK_SUCCESS) return false;

    /* Upload dirty R8 glyph atlas rows if needed (sync other in-flight slot before writing shared staging buf) */
    if (v->text_atlas && (!v->atlas_inited || v->text_atlas->dirty)) {
        uint32_t other_fi = (fi + 1u) % IG_VK_FRAMES_IN_FLIGHT;
        VkResult ofr = vkWaitForFences(v->device, 1u, &v->fences[other_fi], VK_TRUE,
                                       s->headless ? UINT64_MAX : wait_ns);
        if (ofr == VK_SUCCESS || !v->atlas_inited) {
            if (ofr != VK_SUCCESS) {
                vkWaitForFences(v->device, 1u, &v->fences[other_fi], VK_TRUE, UINT64_C(500000000));
            }
            int y0 = v->atlas_inited ? v->text_atlas->dirty_y0 : 0;
            int y1 = v->atlas_inited ? v->text_atlas->dirty_y1 : IG_ATLAS_H;
            if (y0 < 0) y0 = 0;
            if (y1 > IG_ATLAS_H) y1 = IG_ATLAS_H;
            if (y1 <= y0) { y0 = 0; y1 = 4; }
            size_t row_off = (size_t)y0 * (size_t)IG_ATLAS_W;
            size_t bytes = (size_t)(y1 - y0) * (size_t)IG_ATLAS_W;
            memcpy(v->atlas_stage_map + row_off, v->text_atlas->pixels + row_off, bytes);

            vk_barrier_img(cmd, v->atlas_img,
                           v->atlas_inited ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           v->atlas_inited ? VK_ACCESS_SHADER_READ_BIT : 0u, VK_ACCESS_TRANSFER_WRITE_BIT,
                           v->atlas_inited ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                           VK_PIPELINE_STAGE_TRANSFER_BIT);
            VkBufferImageCopy bic = {
                .bufferOffset = row_off,
                .bufferRowLength = IG_ATLAS_W,
                .bufferImageHeight = (uint32_t)(y1 - y0),
                .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u },
                .imageOffset = { 0, y0, 0 },
                .imageExtent = { IG_ATLAS_W, (uint32_t)(y1 - y0), 1u },
            };
            vkCmdCopyBufferToImage(cmd, v->atlas_stage_buf, v->atlas_img,
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &bic);
            vk_barrier_img(cmd, v->atlas_img,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                           VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                           VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
            v->atlas_inited = true;
            v->text_atlas->dirty = false;
            v->text_atlas->dirty_y0 = IG_ATLAS_H;
            v->text_atlas->dirty_y1 = 0;
        }
    } else if (!v->atlas_inited) {
        vk_barrier_img(cmd, v->atlas_img, VK_IMAGE_LAYOUT_UNDEFINED,
                       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                       0u, VK_ACCESS_SHADER_READ_BIT,
                       VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        v->atlas_inited = true;
    }

    /* Lazily allocate & upload RGBA8 Color Emoji atlas rows ONLY if a color glyph was rasterized */
    if (v->text_atlas && v->text_atlas->color_pixels &&
        (!v->color_atlas_inited || v->text_atlas->color_dirty) &&
        vk_ensure_color_atlas(v)) {
        uint32_t other_fi = (fi + 1u) % IG_VK_FRAMES_IN_FLIGHT;
        VkResult ofr = vkWaitForFences(v->device, 1u, &v->fences[other_fi], VK_TRUE,
                                       s->headless ? UINT64_MAX : wait_ns);
        if (ofr == VK_SUCCESS || !v->color_atlas_inited) {
            if (ofr != VK_SUCCESS) {
                vkWaitForFences(v->device, 1u, &v->fences[other_fi], VK_TRUE, UINT64_C(500000000));
            }
            int y0 = v->color_atlas_inited ? v->text_atlas->color_dirty_y0 : 0;
            int y1 = v->color_atlas_inited ? v->text_atlas->color_dirty_y1 : IG_COLOR_ATLAS_H;
            if (y0 < 0) y0 = 0;
            if (y1 > IG_COLOR_ATLAS_H) y1 = IG_COLOR_ATLAS_H;
            if (y1 <= y0) { y0 = 0; y1 = 4; }
            size_t row_off = (size_t)y0 * (size_t)IG_COLOR_ATLAS_W * 4u;
            size_t bytes = (size_t)(y1 - y0) * (size_t)IG_COLOR_ATLAS_W * 4u;
            memcpy(v->color_atlas_stage_map + row_off, v->text_atlas->color_pixels + row_off, bytes);

            vk_barrier_img(cmd, v->color_atlas_img,
                           v->color_atlas_inited ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           v->color_atlas_inited ? VK_ACCESS_SHADER_READ_BIT : 0u, VK_ACCESS_TRANSFER_WRITE_BIT,
                           v->color_atlas_inited ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                           VK_PIPELINE_STAGE_TRANSFER_BIT);
            VkBufferImageCopy cbic = {
                .bufferOffset = row_off,
                .bufferRowLength = IG_COLOR_ATLAS_W,
                .bufferImageHeight = (uint32_t)(y1 - y0),
                .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u },
                .imageOffset = { 0, y0, 0 },
                .imageExtent = { IG_COLOR_ATLAS_W, (uint32_t)(y1 - y0), 1u },
            };
            vkCmdCopyBufferToImage(cmd, v->color_atlas_stage_buf, v->color_atlas_img,
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &cbic);
            vk_barrier_img(cmd, v->color_atlas_img,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                           VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                           VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
            v->color_atlas_inited = true;
            v->text_atlas->color_dirty = false;
            v->text_atlas->color_dirty_y0 = IG_COLOR_ATLAS_H;
            v->text_atlas->color_dirty_y1 = 0;
        }
    }

    /* Begin linear RGBA16F scene pass (clear in linear light; transparent surfaces clear to 0,0,0,0) */
    VkClearValue cv;
    if (s->transparent || !clear_srgb) {
        cv.color.float32[0] = 0.0f;
        cv.color.float32[1] = 0.0f;
        cv.color.float32[2] = 0.0f;
        cv.color.float32[3] = 0.0f;
    } else {
        cv.color.float32[0] = srgb_to_lin_f(clear_srgb[0]) * clear_srgb[3];
        cv.color.float32[1] = srgb_to_lin_f(clear_srgb[1]) * clear_srgb[3];
        cv.color.float32[2] = srgb_to_lin_f(clear_srgb[2]) * clear_srgb[3];
        cv.color.float32[3] = clear_srgb[3];
    }

    v->frame_counter++;
    VkViewport vp = { 0.0f, 0.0f, (float)s->width, (float)s->height, 0.0f, 1.0f };
    VkRect2D   sc = { { 0, 0 }, { s->width, s->height } };
    ig_vk_sdf_pc_t sdf_pc = { { (float)s->width, (float)s->height }, dpi_scale, time_sec };

    /* Pre-render the first DRS shader into independent 1x s->drs_fb BEFORE rp_scene_clear begins,
     * eliminating an entire 4x MSAA RGBA16F render-pass split (store + resolve + load). */
    int32_t pre_drs_idx = -1;
    uint32_t rem_splits = 0u;
    for (uint32_t i = 0u; i < v->op_count; i++) {
        if (v->ops[i].kind == IG_VK_OP_BLUR) {
            rem_splits++;
        } else if (v->ops[i].kind == IG_VK_OP_SHADER && v->ops[i].shader_pipe != VK_NULL_HANDLE &&
                   v->ops[i].drs_w > 0u && v->ops[i].drs_h > 0u) {
            if (pre_drs_idx < 0) pre_drs_idx = (int32_t)i;
            else rem_splits++;
        }
    }

    if (pre_drs_idx >= 0) {
        const ig_vk_op_t *pop = &v->ops[pre_drs_idx];
        uint32_t dyn_off = pop->first * v->shader_ubo_stride;
        VkClearValue drs_cv;
        memset(&drs_cv, 0, sizeof(drs_cv));
        VkRect2D drs_sc = { { 0, 0 }, { pop->drs_w, pop->drs_h } };
        VkViewport drs_vp = { 0.0f, 0.0f, (float)pop->drs_w, (float)pop->drs_h, 0.0f, 1.0f };
        VkRenderPassBeginInfo drp = {
            .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
            .renderPass = v->rp_drs_clear,
            .framebuffer = s->drs_fb,
            .renderArea = drs_sc,
            .clearValueCount = 1u,
            .pClearValues = &drs_cv,
        };
        vkCmdBeginRenderPass(cmd, &drp, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdSetViewport(cmd, 0u, 1u, &drs_vp);
        vkCmdSetScissor(cmd, 0u, 1u, &drs_sc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pop->shader_pipe);
        VkDescriptorSet pds = vk_get_shader_ds(v, fi, pop->image_id, pop->image_b_id);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->shader_pl,
                                0u, 1u, &pds, 1u, &dyn_off);
        vkCmdPushConstants(cmd, v->shader_pl,
                           VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0u, sizeof(pop->shader_pc), &pop->shader_pc);
        vkCmdDraw(cmd, 6u, 1u, 0u, 0u);
        vkCmdEndRenderPass(cmd);
        vk_barrier_img(cmd, s->drs_img,
                       VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                       VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                       VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    }

    VkRenderPassBeginInfo srp = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
        .renderPass = (rem_splits == 0u) ? v->rp_scene_clear_final : v->rp_scene_clear,
        .framebuffer = s->scene_fb,
        .renderArea = sc,
        .clearValueCount = 1u,
        .pClearValues = &cv,
    };
    vkCmdBeginRenderPass(cmd, &srp, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdSetViewport(cmd, 0u, 1u, &vp);
    vkCmdSetScissor(cmd, 0u, 1u, &sc);

    VkDeviceSize vb_off = 0u;
    for (uint32_t i = 0u; i < v->op_count; i++) {
        const ig_vk_op_t *op = &v->ops[i];
        if (op->kind == IG_VK_OP_BLUR) {
            vkCmdEndRenderPass(cmd);
            vk_record_kawase_blur(v, cmd, s, op->blur_px, op->blur_rect);
            if (rem_splits > 0u) rem_splits--;
            VkRenderPassBeginInfo lrp = {
                .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
                .renderPass = (rem_splits == 0u) ? v->rp_scene_load_final : v->rp_scene_load,
                .framebuffer = s->scene_fb,
                .renderArea = sc,
            };
            vkCmdBeginRenderPass(cmd, &lrp, VK_SUBPASS_CONTENTS_INLINE);
            vkCmdSetViewport(cmd, 0u, 1u, &vp);
            vkCmdSetScissor(cmd, 0u, 1u, &sc);
        } else if (op->kind == IG_VK_OP_QUADS) {
            VkDescriptorSet sets[2] = { s->sdf_ds[fi], v->color_atlas_ds ? v->color_atlas_ds : v->white_img_ds };
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->sdf_pipe);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->sdf_pl, 0u, 2u, sets, 0u, NULL);
            vkCmdPushConstants(cmd, v->sdf_pl, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0u, sizeof(sdf_pc), &sdf_pc);
            vkCmdDraw(cmd, 6u, op->count, 0u, op->first);
        } else if (op->kind == IG_VK_OP_IMAGE) {
            ig_vk_image_t *im = vk_find_image(v, op->image_id);
            VkDescriptorSet sets[2] = { s->sdf_ds[fi], (im && im->img_ds) ? im->img_ds : v->white_img_ds };
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->sdf_pipe);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->sdf_pl, 0u, 2u, sets, 0u, NULL);
            vkCmdPushConstants(cmd, v->sdf_pl, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0u, sizeof(sdf_pc), &sdf_pc);
            vkCmdDraw(cmd, 6u, op->count, 0u, op->first);
        } else if (op->kind == IG_VK_OP_VECTOR) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->vec_pipe);
            vkCmdBindVertexBuffers(cmd, 0u, 1u, &v->vec_vtx_buf[fi], &vb_off);
            vkCmdBindIndexBuffer(cmd, v->vec_idx_buf[fi], 0u, VK_INDEX_TYPE_UINT32);
            vkCmdPushConstants(cmd, v->vec_pl, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0u, sizeof(op->vec_pc), &op->vec_pc);
            vkCmdDrawIndexed(cmd, op->count, 1u, op->first, 0, 0u);
        } else if (op->kind == IG_VK_OP_SHADER && op->shader_pipe != VK_NULL_HANDLE) {
            uint32_t dyn_off = op->first * v->shader_ubo_stride;
            if (op->drs_w > 0u && op->drs_h > 0u) {
                if ((int32_t)i != pre_drs_idx) {
                    /* Render custom shader into pooled 1x RGBA16F DRS target, then bilinear-composite in linear light */
                    vkCmdEndRenderPass(cmd);
                    VkClearValue drs_cv;
                    memset(&drs_cv, 0, sizeof(drs_cv));
                    VkRect2D drs_sc = { { 0, 0 }, { op->drs_w, op->drs_h } };
                    VkViewport drs_vp = { 0.0f, 0.0f, (float)op->drs_w, (float)op->drs_h, 0.0f, 1.0f };
                    VkRenderPassBeginInfo drp = {
                        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
                        .renderPass = v->rp_drs_clear,
                        .framebuffer = s->drs_fb,
                        .renderArea = drs_sc,
                        .clearValueCount = 1u,
                        .pClearValues = &drs_cv,
                    };
                    vkCmdBeginRenderPass(cmd, &drp, VK_SUBPASS_CONTENTS_INLINE);
                    vkCmdSetViewport(cmd, 0u, 1u, &drs_vp);
                    vkCmdSetScissor(cmd, 0u, 1u, &drs_sc);
                    VkDescriptorSet dds = vk_get_shader_ds(v, fi, op->image_id, op->image_b_id);
                    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, op->shader_pipe);
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->shader_pl,
                                            0u, 1u, &dds, 1u, &dyn_off);
                    vkCmdPushConstants(cmd, v->shader_pl,
                                       VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                       0u, sizeof(op->shader_pc), &op->shader_pc);
                    vkCmdDraw(cmd, 6u, 1u, 0u, 0u);
                    vkCmdEndRenderPass(cmd);

                    vk_barrier_img(cmd, s->drs_img,
                                   VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                   VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                                   VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);

                    if (rem_splits > 0u) rem_splits--;
                    VkRenderPassBeginInfo lrp = {
                        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
                        .renderPass = (rem_splits == 0u) ? v->rp_scene_load_final : v->rp_scene_load,
                        .framebuffer = s->scene_fb,
                        .renderArea = sc,
                    };
                    vkCmdBeginRenderPass(cmd, &lrp, VK_SUBPASS_CONTENTS_INLINE);
                    vkCmdSetViewport(cmd, 0u, 1u, &vp);
                    vkCmdSetScissor(cmd, 0u, 1u, &sc);
                }
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->drs_blit_pipe);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->blur_pl,
                                        0u, 1u, &s->blur_drs_ds, 0u, NULL);
                ig_vk_blur_pc_t upc = {
                    { (float)op->drs_w / (float)s->width, (float)op->drs_h / (float)s->height },
                    0.0f, 3
                };
                vkCmdPushConstants(cmd, v->blur_pl, VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(upc), &upc);
                vkCmdDraw(cmd, 3u, 1u, 0u, 0u);
            } else {
                VkDescriptorSet sds = vk_get_shader_ds(v, fi, op->image_id, op->image_b_id);
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, op->shader_pipe);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->shader_pl,
                                        0u, 1u, &sds, 1u, &dyn_off);
                vkCmdPushConstants(cmd, v->shader_pl,
                                   VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                   0u, sizeof(op->shader_pc), &op->shader_pc);
                vkCmdDraw(cmd, 6u, 1u, 0u, 0u);
            }
        }
    }
    vkCmdEndRenderPass(cmd);

    /* Transition linear scene -> SHADER_READ_ONLY for single Present OETF + Blue-Noise Dither pass */
    vk_barrier_img(cmd, s->scene_img,
                   VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                   VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);

    VkRenderPassBeginInfo prp = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
        .renderPass = s->headless ? v->rp_present_off : v->rp_present_swap,
        .framebuffer = s->headless ? s->off_fb : s->swap_fbs[swap_idx],
        .renderArea = sc,
    };
    vkCmdBeginRenderPass(cmd, &prp, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdSetViewport(cmd, 0u, 1u, &vp);
    vkCmdSetScissor(cmd, 0u, 1u, &sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                      s->headless ? v->present_off_pipe : v->present_swap_pipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->blur_pl, 0u, 1u, &s->blur_scene_ds, 0u, NULL);
    ig_vk_blur_pc_t ppc = { { 1.0f / (float)s->width, 1.0f / (float)s->height }, 1.0f, 2 };
    vkCmdPushConstants(cmd, v->blur_pl, VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(ppc), &ppc);
    vkCmdDraw(cmd, 3u, 1u, 0u, 0u);
    vkCmdEndRenderPass(cmd);

    bool want_readback = (headless_png_out != NULL || out_rgba8_or_null != NULL);
    bool want_live_readback = (!s->headless && want_readback && s->swap_transfer_src);
    if (want_live_readback && !s->readback_buf) {
        VkDeviceSize rsz = (VkDeviceSize)s->width * (VkDeviceSize)s->height * 4u;
        if (!vk_create_buf(v, rsz, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                           &s->readback_buf, &s->readback_mem, NULL)) {
            want_live_readback = false;
        }
    }

    if (s->headless && want_readback) {
        VkBufferImageCopy bic = {
            .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u },
            .imageExtent = { s->width, s->height, 1u },
        };
        vkCmdCopyImageToBuffer(cmd, s->off_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               s->readback_buf, 1u, &bic);
    } else if (want_live_readback) {
        vk_barrier_img(cmd, s->swap_images[swap_idx],
                       VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                       VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkBufferImageCopy bic = {
            .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u },
            .imageExtent = { s->width, s->height, 1u },
        };
        vkCmdCopyImageToBuffer(cmd, s->swap_images[swap_idx], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               s->readback_buf, 1u, &bic);
        vk_barrier_img(cmd, s->swap_images[swap_idx],
                       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                       VK_ACCESS_TRANSFER_READ_BIT, 0u,
                       VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
    }

    if (vkEndCommandBuffer(cmd) != VK_SUCCESS) {
        if (!s->headless) s->swapchain_out_of_date = true;
        return false;
    }

    /* Reset fence strictly AFTER command recording succeeds and immediately BEFORE vkQueueSubmit */
    if (vkResetFences(v->device, 1u, &fence) != VK_SUCCESS) {
        if (!s->headless) s->swapchain_out_of_date = true;
        return false;
    }
    v->frame_idx = (fi + 1u) % IG_VK_FRAMES_IN_FLIGHT;

    if (s->headless) {
        VkSubmitInfo si = {
            .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
            .commandBufferCount = 1u, .pCommandBuffers = &cmd,
        };
        if (vkQueueSubmit(v->queue, 1u, &si, fence) != VK_SUCCESS) {
            /* Recreate fence signaled so subsequent frames never deadlock on an unsignaled fence */
            vkDestroyFence(v->device, fence, NULL);
            VkFenceCreateInfo rfci = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT };
            (void)vkCreateFence(v->device, &rfci, NULL, &v->fences[fi]);
            return false;
        }
        if (want_readback) {
            vkWaitForFences(v->device, 1u, &fence, VK_TRUE, UINT64_MAX);
            void *mapped = NULL;
            VkDeviceSize rsz = (VkDeviceSize)s->width * (VkDeviceSize)s->height * 4u;
            if (vkMapMemory(v->device, s->readback_mem, 0u, rsz, 0u, &mapped) == VK_SUCCESS && mapped) {
                if (out_rgba8_or_null) memcpy(out_rgba8_or_null, mapped, (size_t)rsz);
                if (headless_png_out)  (void)ig_vk_write_png(headless_png_out, (const uint8_t *)mapped, s->width, s->height);
                vkUnmapMemory(v->device, s->readback_mem);
            }
        }
        return true;
    }

    VkPipelineStageFlags wait_st = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo si = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .waitSemaphoreCount = 1u, .pWaitSemaphores = &sem_av, .pWaitDstStageMask = &wait_st,
        .commandBufferCount = 1u, .pCommandBuffers = &cmd,
        .signalSemaphoreCount = 1u, .pSignalSemaphores = &sem_dn,
    };
    if (vkQueueSubmit(v->queue, 1u, &si, fence) != VK_SUCCESS) {
        vkDestroyFence(v->device, fence, NULL);
        VkFenceCreateInfo rfci = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT };
        (void)vkCreateFence(v->device, &rfci, NULL, &v->fences[fi]);
        s->swapchain_out_of_date = true;
        return false;
    }

    VkPresentInfoKHR pi = {
        .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
        .waitSemaphoreCount = 1u, .pWaitSemaphores = &sem_dn,
        .swapchainCount = 1u, .pSwapchains = &s->swapchain,
        .pImageIndices = &swap_idx,
    };
    VkResult pr = vkQueuePresentKHR(v->queue, &pi);
    if (pr == VK_ERROR_OUT_OF_DATE_KHR || pr == VK_SUBOPTIMAL_KHR) {
        s->swapchain_out_of_date = true;
    }
    bool present_ok = (pr == VK_SUCCESS || pr == VK_SUBOPTIMAL_KHR);

    if (want_readback) {
        if (!want_live_readback) return false;
        if (vkWaitForFences(v->device, 1u, &fence, VK_TRUE, UINT64_C(500000000)) != VK_SUCCESS) {
            return false;
        }
        void *mapped = NULL;
        VkDeviceSize rsz = (VkDeviceSize)s->width * (VkDeviceSize)s->height * 4u;
        bool cap_ok = false;
        if (vkMapMemory(v->device, s->readback_mem, 0u, rsz, 0u, &mapped) == VK_SUCCESS && mapped) {
            bool is_bgra = (v->swap_fmt == VK_FORMAT_B8G8R8A8_UNORM ||
                            v->swap_fmt == VK_FORMAT_B8G8R8A8_SRGB);
            const uint8_t *src = (const uint8_t *)mapped;
            uint8_t *rgba_tmp = NULL;
            const uint8_t *rgba_src = src;
            if (is_bgra) {
                uint8_t *dst = out_rgba8_or_null ? out_rgba8_or_null : (rgba_tmp = (uint8_t *)malloc((size_t)rsz));
                if (dst) {
                    size_t npx = (size_t)s->width * (size_t)s->height;
                    for (size_t i = 0u; i < npx; i++) {
                        dst[i * 4u + 0u] = src[i * 4u + 2u];
                        dst[i * 4u + 1u] = src[i * 4u + 1u];
                        dst[i * 4u + 2u] = src[i * 4u + 0u];
                        dst[i * 4u + 3u] = src[i * 4u + 3u];
                    }
                    rgba_src = dst;
                    cap_ok = true;
                }
            } else {
                if (out_rgba8_or_null) memcpy(out_rgba8_or_null, src, (size_t)rsz);
                cap_ok = true;
            }
            if (cap_ok && headless_png_out) {
                cap_ok = ig_vk_write_png(headless_png_out, rgba_src, s->width, s->height);
            }
            free(rgba_tmp);
            vkUnmapMemory(v->device, s->readback_mem);
        }
        return present_ok && cap_ok;
    }

    return present_ok;
}
