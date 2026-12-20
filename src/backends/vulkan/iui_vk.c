#define _POSIX_C_SOURCE 200809L
#include "iui_vk.h"

#include <ctype.h>
#include <dirent.h>
#include <math.h>
#include <png.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* Embedded SPIR-V shaders (glslc -mfmt=c) */
static const uint32_t k_ui_sdf_vert_spv[] =
#include "shaders/ui_sdf.vert.spv.h"
;
static const uint32_t k_ui_sdf_frag_spv[] =
#include "shaders/ui_sdf.frag.spv.h"
;
static const uint32_t k_topo_flow_vert_spv[] =
#include "shaders/topo_flow.vert.spv.h"
;
static const uint32_t k_topo_flow_frag_spv[] =
#include "shaders/topo_flow.frag.spv.h"
;

typedef struct {
    float viewport[2];
    float scale;
    float time_sec;
} iui_vk_pc_t;


/*
 * Dynamically narrow Vulkan ICD enumeration to the system's integrated GPU (APU)
 * when present so UI tools open in <80 ms with 0 MiB discrete GPU VRAM and never
 * wake a sleeping D3cold dGPU. Cached in ~/.cache/ignite-ui/igpu-vk-icd.cache and
 * invalidated whenever /usr/share/vulkan/icd.d changes.
 */
static bool iui_vk_narrow_igpu_icd(void) {
    if (getenv("VK_DRIVER_FILES") != NULL || getenv("VK_ICD_FILENAMES") != NULL) {
        return false;
    }

    struct stat icd_st;
    time_t icd_mtime = 0;
    if (stat("/usr/share/vulkan/icd.d", &icd_st) == 0) {
        icd_mtime = icd_st.st_mtime;
    }

    char cache_dir[448] = "";
    char cache_path[512] = "";
    bool have_cache_dir = iui_vk_default_cache_dir(cache_dir, sizeof(cache_dir));
    if (have_cache_dir) {
        snprintf(cache_path, sizeof(cache_path), "%s/igpu-vk-icd.cache", cache_dir);
        struct stat cst;
        if (stat(cache_path, &cst) == 0 && cst.st_mtime >= icd_mtime) {
            FILE *cf = fopen(cache_path, "r");
            if (cf) {
                char cached[512] = "";
                if (fgets(cached, sizeof(cached), cf)) {
                    size_t l = strlen(cached);
                    while (l > 0 && (cached[l - 1] == '\n' || cached[l - 1] == '\r')) {
                        cached[--l] = '\0';
                    }
                    struct stat jst;
                    if (l > 0 && stat(cached, &jst) == 0) {
                        fclose(cf);
                        setenv("VK_DRIVER_FILES", cached, 1);
                        return true;
                    }
                }
                fclose(cf);
            }
        }
    }

    /* Probe /sys/class/drm/card* for an APU/iGPU driver (amdgpu / i915 / xe) */
    char apu_driver[32] = "";
    bool saw_dgpu = false;
    DIR *drm = opendir("/sys/class/drm");
    if (drm) {
        struct dirent *de;
        while ((de = readdir(drm)) != NULL) {
            if (strncmp(de->d_name, "card", 4) != 0 || !isdigit((unsigned char)de->d_name[4])) {
                continue;
            }
            const char *p = de->d_name + 4;
            bool digits = true;
            while (*p) {
                if (!isdigit((unsigned char)*p)) { digits = false; break; }
                p++;
            }
            if (!digits) continue;

            char uev[128], drv[32] = "";
            snprintf(uev, sizeof(uev), "/sys/class/drm/%.15s/device/uevent", de->d_name);
            FILE *uf = fopen(uev, "r");
            if (!uf) continue;
            char line[160];
            while (fgets(line, sizeof(line), uf)) {
                if (strncmp(line, "DRIVER=", 7) == 0) {
                    size_t n = strlen(line + 7);
                    while (n > 0 && (line[7 + n - 1] == '\n' || line[7 + n - 1] == '\r')) n--;
                    if (n >= sizeof(drv)) n = sizeof(drv) - 1u;
                    memcpy(drv, line + 7, n);
                    drv[n] = '\0';
                    break;
                }
            }
            fclose(uf);

            if (strcmp(drv, "nvidia") == 0) {
                saw_dgpu = true;
                continue;
            }
            if (strcmp(drv, "amdgpu") == 0 || strcmp(drv, "i915") == 0 || strcmp(drv, "xe") == 0) {
                /* Check if dedicated VRAM < 2 GiB (APU) or boot_vga */
                char vp[128], vbuf[64];
                uint64_t vram_bytes = 0u;
                snprintf(vp, sizeof(vp), "/sys/class/drm/%.15s/device/mem_info_vram_total", de->d_name);
                FILE *vf = fopen(vp, "r");
                if (vf) {
                    if (fgets(vbuf, sizeof(vbuf), vf)) {
                        vram_bytes = strtoull(vbuf, NULL, 10);
                    }
                    fclose(vf);
                }
                bool is_apu = (vram_bytes == 0u || vram_bytes < UINT64_C(2) * 1024u * 1024u * 1024u);
                if (is_apu && apu_driver[0] == '\0') {
                    snprintf(apu_driver, sizeof(apu_driver), "%.31s", drv);
                }
            }
        }
        closedir(drm);
    }

    if (!saw_dgpu || apu_driver[0] == '\0') {
        return false;
    }

    const char *want_substr = NULL;
    if (strcmp(apu_driver, "amdgpu") == 0) {
        want_substr = "radeon";
    } else if (strcmp(apu_driver, "i915") == 0 || strcmp(apu_driver, "xe") == 0) {
        want_substr = "intel";
    }
    if (!want_substr) {
        return false;
    }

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

    if (matched_icd[0] == '\0') {
        return false;
    }

    if (have_cache_dir) {
        (void)mkdir(cache_dir, 0755);
        FILE *cf = fopen(cache_path, "w");
        if (cf) {
            fprintf(cf, "%s\n", matched_icd);
            fclose(cf);
        }
    }
    setenv("VK_DRIVER_FILES", matched_icd, 1);
    return true;
}

static uint32_t iui_vk_find_mem(VkPhysicalDevice phys, uint32_t type_bits, VkMemoryPropertyFlags req) {
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(phys, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; i++) {
        if ((type_bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & req) == req) {
            return i;
        }
    }
    return UINT32_MAX;
}

static bool iui_vk_create_buf(iui_vk_t *v, VkDeviceSize sz, VkBufferUsageFlags usage,
                               VkMemoryPropertyFlags props, VkBuffer *out_b, VkDeviceMemory *out_m,
                               void **out_map) {
    VkBufferCreateInfo bi = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = sz,
        .usage = usage,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
    };
    if (vkCreateBuffer(v->device, &bi, NULL, out_b) != VK_SUCCESS) {
        return false;
    }
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(v->device, *out_b, &mr);
    uint32_t mt = iui_vk_find_mem(v->phys, mr.memoryTypeBits, props);
    if (mt == UINT32_MAX) {
        return false;
    }
    VkMemoryAllocateInfo ai = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = mr.size,
        .memoryTypeIndex = mt,
    };
    if (vkAllocateMemory(v->device, &ai, NULL, out_m) != VK_SUCCESS) {
        return false;
    }
    vkBindBufferMemory(v->device, *out_b, *out_m, 0);
    if (out_map) {
        vkMapMemory(v->device, *out_m, 0, sz, 0, out_map);
    }
    return true;
}

static VkShaderModule iui_vk_create_shader_embedded(VkDevice dev, const uint32_t *words, size_t byte_len) {
    VkShaderModuleCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = byte_len,
        .pCode = words,
    };
    VkShaderModule mod = VK_NULL_HANDLE;
    if (vkCreateShaderModule(dev, &ci, NULL, &mod) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }
    return mod;
}

static void iui_vk_surf_destroy_swapchain(iui_vk_t *v, iui_vk_surf_t *s) {
    if (!v || !v->device || !s) return;
    for (uint32_t i = 0; i < s->swap_count; i++) {
        if (s->swap_fbs[i]) {
            vkDestroyFramebuffer(v->device, s->swap_fbs[i], NULL);
            s->swap_fbs[i] = VK_NULL_HANDLE;
        }
        if (s->swap_views[i]) {
            vkDestroyImageView(v->device, s->swap_views[i], NULL);
            s->swap_views[i] = VK_NULL_HANDLE;
        }
    }
    s->swap_count = 0;
    if (s->swapchain) {
        vkDestroySwapchainKHR(v->device, s->swapchain, NULL);
        s->swapchain = VK_NULL_HANDLE;
    }
}

bool iui_vk_surf_resize(iui_vk_t *v, iui_vk_surf_t *s, uint32_t w, uint32_t h) {
    if (!v || !v->device || !s || !s->surface) return false;
    if (w < 1u) w = 1u;
    if (h < 1u) h = 1u;
    vkDeviceWaitIdle(v->device);
    s->width = w;
    s->height = h;

    for (uint32_t i = 0; i < s->swap_count; i++) {
        if (s->swap_fbs[i]) { vkDestroyFramebuffer(v->device, s->swap_fbs[i], NULL); s->swap_fbs[i] = VK_NULL_HANDLE; }
        if (s->swap_views[i]) { vkDestroyImageView(v->device, s->swap_views[i], NULL); s->swap_views[i] = VK_NULL_HANDLE; }
    }
    VkSwapchainKHR old_sc = s->swapchain;

    VkSurfaceCapabilitiesKHR caps;
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(v->phys, s->surface, &caps);
    uint32_t img_count = caps.minImageCount + 1;
    if (caps.maxImageCount > 0 && img_count > caps.maxImageCount) {
        img_count = caps.maxImageCount;
    }
    if (img_count > IUI_VK_MAX_SWAP_IMAGES) {
        img_count = IUI_VK_MAX_SWAP_IMAGES;
    }

    VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR) {
        alpha = VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR;
    } else if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR) {
        alpha = VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR;
    }

    VkPresentModeKHR present_mode = VK_PRESENT_MODE_FIFO_KHR;
    uint32_t pm_cnt = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(v->phys, s->surface, &pm_cnt, NULL);
    if (pm_cnt > 0) {
        VkPresentModeKHR pms[16];
        if (pm_cnt > 16) pm_cnt = 16;
        vkGetPhysicalDeviceSurfacePresentModesKHR(v->phys, s->surface, &pm_cnt, pms);
        for (uint32_t i = 0; i < pm_cnt; i++) {
            if (pms[i] == VK_PRESENT_MODE_MAILBOX_KHR) {
                present_mode = VK_PRESENT_MODE_MAILBOX_KHR;
                break;
            }
        }
    }

    VkSwapchainCreateInfoKHR sci = {
        .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
        .surface = s->surface,
        .minImageCount = img_count,
        .imageFormat = v->color_fmt,
        .imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR,
        .imageExtent = { w, h },
        .imageArrayLayers = 1,
        .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
        .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .preTransform = caps.currentTransform,
        .compositeAlpha = alpha,
        .presentMode = present_mode,
        .clipped = VK_TRUE,
        .oldSwapchain = old_sc,
    };
    if (vkCreateSwapchainKHR(v->device, &sci, NULL, &s->swapchain) != VK_SUCCESS) {
        return false;
    }
    if (old_sc) {
        vkDestroySwapchainKHR(v->device, old_sc, NULL);
    }

    uint32_t cnt = IUI_VK_MAX_SWAP_IMAGES;
    vkGetSwapchainImagesKHR(v->device, s->swapchain, &cnt, s->swap_images);
    s->swap_count = cnt;
    for (uint32_t i = 0; i < cnt; i++) {
        VkImageViewCreateInfo vi = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image = s->swap_images[i],
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = v->color_fmt,
            .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
        };
        vkCreateImageView(v->device, &vi, NULL, &s->swap_views[i]);
        VkFramebufferCreateInfo fbi = {
            .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
            .renderPass = v->render_pass,
            .attachmentCount = 1,
            .pAttachments = &s->swap_views[i],
            .width = w,
            .height = h,
            .layers = 1,
        };
        vkCreateFramebuffer(v->device, &fbi, NULL, &s->swap_fbs[i]);
    }
    return true;
}

bool iui_vk_surf_init(iui_vk_t *v, iui_vk_surf_t *s,
                                 struct wl_display *wl_dpy, struct wl_surface *wl_surf,
                                 uint32_t w, uint32_t h) {
    if (!v || v->headless || !v->device || !v->instance || !s || !wl_dpy || !wl_surf) {
        return false;
    }
    memset(s, 0, sizeof(*s));
    VkWaylandSurfaceCreateInfoKHR wsi = {
        .sType = VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR,
        .display = wl_dpy,
        .surface = wl_surf,
    };
    if (vkCreateWaylandSurfaceKHR(v->instance, &wsi, NULL, &s->surface) != VK_SUCCESS) {
        return false;
    }
    VkBool32 sup = VK_FALSE;
    vkGetPhysicalDeviceSurfaceSupportKHR(v->phys, v->queue_family, s->surface, &sup);
    if (!sup) {
        vkDestroySurfaceKHR(v->instance, s->surface, NULL);
        s->surface = VK_NULL_HANDLE;
        return false;
    }
    if (!iui_vk_surf_resize(v, s, w, h)) {
        vkDestroySurfaceKHR(v->instance, s->surface, NULL);
        s->surface = VK_NULL_HANDLE;
        return false;
    }
    return true;
}

void iui_vk_surf_destroy(iui_vk_t *v, iui_vk_surf_t *s) {
    if (!v || !s) return;
    if (v->device) {
        vkDeviceWaitIdle(v->device);
        iui_vk_surf_destroy_swapchain(v, s);
    }
    if (s->surface && v->instance) {
        vkDestroySurfaceKHR(v->instance, s->surface, NULL);
    }
    memset(s, 0, sizeof(*s));
}

static void iui_vk_destroy_swapchain(iui_vk_t *v) {
    for (uint32_t i = 0; i < v->swap_count; i++) {
        if (v->swap_fbs[i]) {
            vkDestroyFramebuffer(v->device, v->swap_fbs[i], NULL);
            v->swap_fbs[i] = VK_NULL_HANDLE;
        }
        if (v->swap_views[i]) {
            vkDestroyImageView(v->device, v->swap_views[i], NULL);
            v->swap_views[i] = VK_NULL_HANDLE;
        }
    }
    v->swap_count = 0;
    if (v->swapchain) {
        vkDestroySwapchainKHR(v->device, v->swapchain, NULL);
        v->swapchain = VK_NULL_HANDLE;
    }
}

bool iui_vk_create_targets(iui_vk_t *v, uint32_t w, uint32_t h) {
    if (w < 1u) w = 1u;
    if (h < 1u) h = 1u;
    vkDeviceWaitIdle(v->device);
    v->width = w;
    v->height = h;

    if (v->headless) {
        if (v->off_fb) { vkDestroyFramebuffer(v->device, v->off_fb, NULL); v->off_fb = VK_NULL_HANDLE; }
        if (v->off_view) { vkDestroyImageView(v->device, v->off_view, NULL); v->off_view = VK_NULL_HANDLE; }
        if (v->off_img) { vkDestroyImage(v->device, v->off_img, NULL); v->off_img = VK_NULL_HANDLE; }
        if (v->off_mem) { vkFreeMemory(v->device, v->off_mem, NULL); v->off_mem = VK_NULL_HANDLE; }
        if (v->readback_buf) { vkDestroyBuffer(v->device, v->readback_buf, NULL); v->readback_buf = VK_NULL_HANDLE; }
        if (v->readback_mem) { vkFreeMemory(v->device, v->readback_mem, NULL); v->readback_mem = VK_NULL_HANDLE; }

        VkImageCreateInfo ii = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
            .imageType = VK_IMAGE_TYPE_2D,
            .format = v->color_fmt,
            .extent = { w, h, 1 },
            .mipLevels = 1,
            .arrayLayers = 1,
            .samples = VK_SAMPLE_COUNT_1_BIT,
            .tiling = VK_IMAGE_TILING_OPTIMAL,
            .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
            .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        };
        if (vkCreateImage(v->device, &ii, NULL, &v->off_img) != VK_SUCCESS) {
            return false;
        }
        VkMemoryRequirements mr;
        vkGetImageMemoryRequirements(v->device, v->off_img, &mr);
        uint32_t mt = iui_vk_find_mem(v->phys, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VkMemoryAllocateInfo ai = {
            .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
            .allocationSize = mr.size,
            .memoryTypeIndex = mt,
        };
        if (vkAllocateMemory(v->device, &ai, NULL, &v->off_mem) != VK_SUCCESS) {
            return false;
        }
        vkBindImageMemory(v->device, v->off_img, v->off_mem, 0);

        VkImageViewCreateInfo vi = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image = v->off_img,
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = v->color_fmt,
            .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
        };
        vkCreateImageView(v->device, &vi, NULL, &v->off_view);

        VkFramebufferCreateInfo fbi = {
            .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
            .renderPass = v->render_pass,
            .attachmentCount = 1,
            .pAttachments = &v->off_view,
            .width = w,
            .height = h,
            .layers = 1,
        };
        vkCreateFramebuffer(v->device, &fbi, NULL, &v->off_fb);

        return iui_vk_create_buf(v, (VkDeviceSize)w * h * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                                  &v->readback_buf, &v->readback_mem, NULL);
    }

    for (uint32_t i = 0; i < v->swap_count; i++) {
        if (v->swap_fbs[i]) { vkDestroyFramebuffer(v->device, v->swap_fbs[i], NULL); v->swap_fbs[i] = VK_NULL_HANDLE; }
        if (v->swap_views[i]) { vkDestroyImageView(v->device, v->swap_views[i], NULL); v->swap_views[i] = VK_NULL_HANDLE; }
    }
    VkSwapchainKHR old_sc = v->swapchain;

    VkSurfaceCapabilitiesKHR caps;
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(v->phys, v->surface, &caps);
    uint32_t img_count = caps.minImageCount + 1;
    if (caps.maxImageCount > 0 && img_count > caps.maxImageCount) {
        img_count = caps.maxImageCount;
    }
    if (img_count > IUI_VK_MAX_SWAP_IMAGES) {
        img_count = IUI_VK_MAX_SWAP_IMAGES;
    }

    VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR) {
        alpha = VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR;
    } else if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR) {
        alpha = VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR;
    }

    VkPresentModeKHR present_mode = VK_PRESENT_MODE_FIFO_KHR;
    uint32_t pm_cnt = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(v->phys, v->surface, &pm_cnt, NULL);
    if (pm_cnt > 0) {
        VkPresentModeKHR pms[16];
        if (pm_cnt > 16) pm_cnt = 16;
        vkGetPhysicalDeviceSurfacePresentModesKHR(v->phys, v->surface, &pm_cnt, pms);
        for (uint32_t i = 0; i < pm_cnt; i++) {
            if (pms[i] == VK_PRESENT_MODE_MAILBOX_KHR) {
                present_mode = VK_PRESENT_MODE_MAILBOX_KHR;
                break;
            }
        }
    }

    VkSwapchainCreateInfoKHR sci = {
        .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
        .surface = v->surface,
        .minImageCount = img_count,
        .imageFormat = v->color_fmt,
        .imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR,
        .imageExtent = { w, h },
        .imageArrayLayers = 1,
        .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
        .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .preTransform = caps.currentTransform,
        .compositeAlpha = alpha,
        .presentMode = present_mode,
        .clipped = VK_TRUE,
        .oldSwapchain = old_sc,
    };
    if (vkCreateSwapchainKHR(v->device, &sci, NULL, &v->swapchain) != VK_SUCCESS) {
        return false;
    }
    if (old_sc) {
        vkDestroySwapchainKHR(v->device, old_sc, NULL);
    }

    uint32_t cnt = IUI_VK_MAX_SWAP_IMAGES;
    vkGetSwapchainImagesKHR(v->device, v->swapchain, &cnt, v->swap_images);
    v->swap_count = cnt;
    for (uint32_t i = 0; i < cnt; i++) {
        VkImageViewCreateInfo vi = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image = v->swap_images[i],
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = v->color_fmt,
            .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
        };
        vkCreateImageView(v->device, &vi, NULL, &v->swap_views[i]);
        VkFramebufferCreateInfo fbi = {
            .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
            .renderPass = v->render_pass,
            .attachmentCount = 1,
            .pAttachments = &v->swap_views[i],
            .width = w,
            .height = h,
            .layers = 1,
        };
        vkCreateFramebuffer(v->device, &fbi, NULL, &v->swap_fbs[i]);
    }
    return true;
}

bool iui_vk_rebind_surface(iui_vk_t *v, struct wl_display *wl_dpy,
                                      struct wl_surface *wl_surf, uint32_t w, uint32_t h) {
    if (!v || v->headless || !v->device || !v->instance) {
        return false;
    }
    vkDeviceWaitIdle(v->device);
    iui_vk_destroy_swapchain(v);
    if (v->surface) {
        vkDestroySurfaceKHR(v->instance, v->surface, NULL);
        v->surface = VK_NULL_HANDLE;
    }
    VkWaylandSurfaceCreateInfoKHR wsi = {
        .sType = VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR,
        .display = wl_dpy,
        .surface = wl_surf,
    };
    if (vkCreateWaylandSurfaceKHR(v->instance, &wsi, NULL, &v->surface) != VK_SUCCESS) {
        return false;
    }
    VkBool32 sup = VK_FALSE;
    vkGetPhysicalDeviceSurfaceSupportKHR(v->phys, v->queue_family, v->surface, &sup);
    if (!sup) {
        return false;
    }
    return iui_vk_create_targets(v, w, h);
}

static bool iui_vk_create_instance_and_phys(iui_vk_t *v, struct wl_display *wl_dpy,
                                                struct wl_surface *wl_surf, bool headless,
                                                const char *app_name) {
    const char *inst_exts[2] = { VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME };
    VkApplicationInfo app = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = (app_name && app_name[0]) ? app_name : "ogre-ui",
        .apiVersion = VK_API_VERSION_1_2,
    };
    VkInstanceCreateInfo ici = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &app,
        .enabledExtensionCount = headless ? 0 : 2,
        .ppEnabledExtensionNames = headless ? NULL : inst_exts,
    };
    if (vkCreateInstance(&ici, NULL, &v->instance) != VK_SUCCESS) {
        return false;
    }

    if (!headless && wl_surf) {
        VkWaylandSurfaceCreateInfoKHR wsi = {
            .sType = VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR,
            .display = wl_dpy,
            .surface = wl_surf,
        };
        if (vkCreateWaylandSurfaceKHR(v->instance, &wsi, NULL, &v->surface) != VK_SUCCESS) {
            vkDestroyInstance(v->instance, NULL);
            v->instance = VK_NULL_HANDLE;
            return false;
        }
    }

    uint32_t dev_cnt = 0;
    vkEnumeratePhysicalDevices(v->instance, &dev_cnt, NULL);
    if (dev_cnt == 0) {
        if (v->surface) { vkDestroySurfaceKHR(v->instance, v->surface, NULL); v->surface = VK_NULL_HANDLE; }
        vkDestroyInstance(v->instance, NULL);
        v->instance = VK_NULL_HANDLE;
        return false;
    }
    VkPhysicalDevice devs[8];
    if (dev_cnt > 8) dev_cnt = 8;
    vkEnumeratePhysicalDevices(v->instance, &dev_cnt, devs);

    int best_score = -1;
    for (uint32_t i = 0; i < dev_cnt; i++) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(devs[i], &props);
        uint32_t qcnt = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(devs[i], &qcnt, NULL);
        VkQueueFamilyProperties qprops[16];
        if (qcnt > 16) qcnt = 16;
        vkGetPhysicalDeviceQueueFamilyProperties(devs[i], &qcnt, qprops);
        uint32_t qf = UINT32_MAX;
        for (uint32_t q = 0; q < qcnt; q++) {
            if (!(qprops[q].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;
            if (!headless) {
                VkBool32 sup = VK_FALSE;
                if (v->surface) {
                    vkGetPhysicalDeviceSurfaceSupportKHR(devs[i], q, v->surface, &sup);
                } else if (wl_dpy) {
                    sup = vkGetPhysicalDeviceWaylandPresentationSupportKHR(devs[i], q, wl_dpy);
                }
                if (!sup) continue;
            }
            qf = q;
            break;
        }
        if (qf == UINT32_MAX) continue;
        int score = (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) ? 100
                  : (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)   ? 50
                  : 10;
        if (score > best_score) {
            best_score = score;
            v->phys = devs[i];
            v->queue_family = qf;
            v->gpu_type = props.deviceType;
            snprintf(v->gpu_name, sizeof(v->gpu_name), "%s", props.deviceName);
        }
    }
    if (!v->phys) {
        if (v->surface) { vkDestroySurfaceKHR(v->instance, v->surface, NULL); v->surface = VK_NULL_HANDLE; }
        vkDestroyInstance(v->instance, NULL);
        v->instance = VK_NULL_HANDLE;
        return false;
    }
    return true;
}

bool iui_vk_init_ex(iui_vk_t *v, struct wl_display *wl_dpy, struct wl_surface *wl_surf,
                               bool headless, uint32_t w, uint32_t h, const char *app_name) {
    memset(v, 0, sizeof(*v));
    v->headless = headless;

    bool narrowed = iui_vk_narrow_igpu_icd();
    if (!iui_vk_create_instance_and_phys(v, wl_dpy, wl_surf, headless, app_name)) {
        if (narrowed) {
            unsetenv("VK_DRIVER_FILES");
            if (!iui_vk_create_instance_and_phys(v, wl_dpy, wl_surf, headless, app_name)) {
                return false;
            }
        } else {
            return false;
        }
    }

    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = v->queue_family,
        .queueCount = 1,
        .pQueuePriorities = &prio,
    };
    const char *dev_exts[1] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    VkDeviceCreateInfo dci = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .queueCreateInfoCount = 1,
        .pQueueCreateInfos = &qci,
        .enabledExtensionCount = headless ? 0 : 1,
        .ppEnabledExtensionNames = headless ? NULL : dev_exts,
    };
    if (vkCreateDevice(v->phys, &dci, NULL, &v->device) != VK_SUCCESS) {
        return false;
    }
    vkGetDeviceQueue(v->device, v->queue_family, 0, &v->queue);

    v->color_fmt = headless ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_B8G8R8A8_UNORM;

    VkCommandPoolCreateInfo cpci = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        .queueFamilyIndex = v->queue_family,
    };
    vkCreateCommandPool(v->device, &cpci, NULL, &v->cmd_pool);
    VkCommandBufferAllocateInfo cbai = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = v->cmd_pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };
    vkAllocateCommandBuffers(v->device, &cbai, &v->cmd);

    VkFenceCreateInfo fci = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT };
    vkCreateFence(v->device, &fci, NULL, &v->fence);
    VkSemaphoreCreateInfo sci = { .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
    vkCreateSemaphore(v->device, &sci, NULL, &v->sem_avail);
    vkCreateSemaphore(v->device, &sci, NULL, &v->sem_done);

    VkAttachmentDescription att = {
        .format = v->color_fmt,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
        .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
        .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .finalLayout = headless ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
    };
    VkAttachmentReference cref = { .attachment = 0, .layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkSubpassDescription sub = {
        .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
        .colorAttachmentCount = 1,
        .pColorAttachments = &cref,
    };
    VkRenderPassCreateInfo rpi = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
        .attachmentCount = 1,
        .pAttachments = &att,
        .subpassCount = 1,
        .pSubpasses = &sub,
    };
    vkCreateRenderPass(v->device, &rpi, NULL, &v->render_pass);

    if (!iui_vk_create_buf(v, sizeof(iui_quad_t) * IUI_VK_MAX_QUADS,
                            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                            &v->quad_buf, &v->quad_mem, (void **)&v->quad_map) ||
        !iui_vk_create_buf(v, sizeof(iui_flow_curve_t) * IUI_VK_MAX_FLOW_CURVES,
                            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                            &v->curve_buf, &v->curve_mem, (void **)&v->curve_map)) {
        return false;
    }

    VkImageCreateInfo aii = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = VK_FORMAT_R8_UNORM,
        .extent = { IUI_ATLAS_W, IUI_ATLAS_H, 1 },
        .mipLevels = 1,
        .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
    };
    vkCreateImage(v->device, &aii, NULL, &v->atlas_img);
    VkMemoryRequirements amr;
    vkGetImageMemoryRequirements(v->device, v->atlas_img, &amr);
    VkMemoryAllocateInfo aai = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = amr.size,
        .memoryTypeIndex = iui_vk_find_mem(v->phys, amr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT),
    };
    vkAllocateMemory(v->device, &aai, NULL, &v->atlas_mem);
    vkBindImageMemory(v->device, v->atlas_img, v->atlas_mem, 0);
    VkImageViewCreateInfo avi = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = v->atlas_img,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = VK_FORMAT_R8_UNORM,
        .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
    };
    vkCreateImageView(v->device, &avi, NULL, &v->atlas_view);
    VkSamplerCreateInfo smpi = {
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .magFilter = VK_FILTER_NEAREST,
        .minFilter = VK_FILTER_NEAREST,
        .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
    };
    vkCreateSampler(v->device, &smpi, NULL, &v->atlas_sampler);
    if (!iui_vk_create_buf(v, (VkDeviceSize)IUI_ATLAS_W * IUI_ATLAS_H,
                            VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                            &v->atlas_stage_buf, &v->atlas_stage_mem, (void **)&v->atlas_stage_map)) {
        return false;
    }

    VkImageCreateInfo iii = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = { IUI_ICON_ATLAS_W, IUI_ICON_ATLAS_H, 1 },
        .mipLevels = 1,
        .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
    };
    vkCreateImage(v->device, &iii, NULL, &v->icon_img);
    VkMemoryRequirements imr;
    vkGetImageMemoryRequirements(v->device, v->icon_img, &imr);
    VkMemoryAllocateInfo iai = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = imr.size,
        .memoryTypeIndex = iui_vk_find_mem(v->phys, imr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT),
    };
    vkAllocateMemory(v->device, &iai, NULL, &v->icon_mem);
    vkBindImageMemory(v->device, v->icon_img, v->icon_mem, 0);
    VkImageViewCreateInfo ivi = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = v->icon_img,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
    };
    vkCreateImageView(v->device, &ivi, NULL, &v->icon_view);
    VkSamplerCreateInfo ismpi = {
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .magFilter = VK_FILTER_LINEAR,
        .minFilter = VK_FILTER_LINEAR,
        .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
    };
    vkCreateSampler(v->device, &ismpi, NULL, &v->icon_sampler);
    if (!iui_vk_create_buf(v, (VkDeviceSize)IUI_ICON_ATLAS_W * IUI_ICON_ATLAS_H * 4u,
                            VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                            &v->icon_stage_buf, &v->icon_stage_mem, (void **)&v->icon_stage_map)) {
        return false;
    }
    memset(v->icon_stage_map, 0, (size_t)IUI_ICON_ATLAS_W * IUI_ICON_ATLAS_H * 4u);

    VkDescriptorPoolSize psizes[2] = {
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 4 },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 6 },
    };
    VkDescriptorPoolCreateInfo dpci = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .maxSets = 4,
        .poolSizeCount = 2,
        .pPoolSizes = psizes,
    };
    vkCreateDescriptorPool(v->device, &dpci, NULL, &v->desc_pool);

    VkDescriptorSetLayoutBinding qbinds[4] = {
        { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, NULL },
        { 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, NULL },
        { 2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, NULL },
        { 3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, NULL },
    };
    VkDescriptorSetLayoutCreateInfo qdsli = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 4,
        .pBindings = qbinds,
    };
    vkCreateDescriptorSetLayout(v->device, &qdsli, NULL, &v->quad_dsl);

    VkDescriptorSetLayoutBinding cbinds[1] = {
        { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, NULL },
    };
    VkDescriptorSetLayoutCreateInfo cdsli = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 1,
        .pBindings = cbinds,
    };
    vkCreateDescriptorSetLayout(v->device, &cdsli, NULL, &v->curve_dsl);

    VkDescriptorSetLayout dsls[2] = { v->quad_dsl, v->curve_dsl };
    VkDescriptorSet sets[2];
    VkDescriptorSetAllocateInfo dsai = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool = v->desc_pool,
        .descriptorSetCount = 2,
        .pSetLayouts = dsls,
    };
    vkAllocateDescriptorSets(v->device, &dsai, sets);
    v->quad_ds = sets[0];
    v->curve_ds = sets[1];

    VkDescriptorBufferInfo qbi = { v->quad_buf, 0, VK_WHOLE_SIZE };
    VkDescriptorImageInfo aii_desc = { v->atlas_sampler, v->atlas_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo iii_desc = { v->icon_sampler, v->icon_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorBufferInfo cbi = { v->curve_buf, 0, VK_WHOLE_SIZE };
    VkWriteDescriptorSet writes[5] = {
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = v->quad_ds, .dstBinding = 0,
          .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &qbi },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = v->quad_ds, .dstBinding = 1,
          .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &aii_desc },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = v->quad_ds, .dstBinding = 2,
          .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &iii_desc },
        /* Binding 3 (u_artwork) initially aliases icon_view until an artwork cache is attached */
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = v->quad_ds, .dstBinding = 3,
          .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &iii_desc },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = v->curve_ds, .dstBinding = 0,
          .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &cbi },
    };
    vkUpdateDescriptorSets(v->device, 5, writes, 0, NULL);

    VkPushConstantRange pcr = { VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(iui_vk_pc_t) };
    VkPipelineLayoutCreateInfo qpli = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1, .pSetLayouts = &v->quad_dsl,
        .pushConstantRangeCount = 1, .pPushConstantRanges = &pcr,
    };
    vkCreatePipelineLayout(v->device, &qpli, NULL, &v->quad_pl);
    VkPipelineLayoutCreateInfo cpli = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1, .pSetLayouts = &v->curve_dsl,
        .pushConstantRangeCount = 1, .pPushConstantRanges = &pcr,
    };
    vkCreatePipelineLayout(v->device, &cpli, NULL, &v->curve_pl);

    VkShaderModule qv = iui_vk_create_shader_embedded(v->device, k_ui_sdf_vert_spv, sizeof(k_ui_sdf_vert_spv));
    VkShaderModule qf = iui_vk_create_shader_embedded(v->device, k_ui_sdf_frag_spv, sizeof(k_ui_sdf_frag_spv));
    VkShaderModule cv = iui_vk_create_shader_embedded(v->device, k_topo_flow_vert_spv, sizeof(k_topo_flow_vert_spv));
    VkShaderModule cf = iui_vk_create_shader_embedded(v->device, k_topo_flow_frag_spv, sizeof(k_topo_flow_frag_spv));
    if (!qv || !qf || !cv || !cf) {
        return false;
    }

    VkPipelineVertexInputStateCreateInfo vi = { .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
    VkPipelineInputAssemblyStateCreateInfo ia = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
    };
    VkPipelineViewportStateCreateInfo vp = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1, .scissorCount = 1,
    };
    VkDynamicState dyn[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo ds = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = 2, .pDynamicStates = dyn,
    };
    VkPipelineRasterizationStateCreateInfo rs = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode = VK_CULL_MODE_NONE,
        .lineWidth = 1.0f,
    };
    VkPipelineMultisampleStateCreateInfo ms = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
    };
    VkPipelineColorBlendAttachmentState cba = {
        .blendEnable = VK_TRUE,
        .srcColorBlendFactor = VK_BLEND_FACTOR_ONE,
        .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .colorBlendOp = VK_BLEND_OP_ADD,
        .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
        .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .alphaBlendOp = VK_BLEND_OP_ADD,
        .colorWriteMask = 0xFu,
    };
    VkPipelineColorBlendStateCreateInfo cb = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1, .pAttachments = &cba,
    };

    VkPipelineShaderStageCreateInfo qstages[2] = {
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = qv, .pName = "main" },
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = qf, .pName = "main" },
    };
    VkGraphicsPipelineCreateInfo qgp = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .stageCount = 2, .pStages = qstages,
        .pVertexInputState = &vi, .pInputAssemblyState = &ia,
        .pViewportState = &vp, .pRasterizationState = &rs,
        .pMultisampleState = &ms, .pColorBlendState = &cb, .pDynamicState = &ds,
        .layout = v->quad_pl, .renderPass = v->render_pass,
    };
    vkCreateGraphicsPipelines(v->device, VK_NULL_HANDLE, 1, &qgp, NULL, &v->quad_pipe);

    VkPipelineShaderStageCreateInfo cstages[2] = {
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = cv, .pName = "main" },
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = cf, .pName = "main" },
    };
    VkGraphicsPipelineCreateInfo cgp = qgp;
    cgp.pStages = cstages;
    cgp.layout = v->curve_pl;
    vkCreateGraphicsPipelines(v->device, VK_NULL_HANDLE, 1, &cgp, NULL, &v->curve_pipe);

    vkDestroyShaderModule(v->device, qv, NULL);
    vkDestroyShaderModule(v->device, qf, NULL);
    vkDestroyShaderModule(v->device, cv, NULL);
    vkDestroyShaderModule(v->device, cf, NULL);

    if (!headless && !wl_surf) {
        return true;
    }
    return iui_vk_create_targets(v, w, h);
}

bool iui_vk_init(iui_vk_t *v, struct wl_display *wl_dpy, struct wl_surface *wl_surf,
                            bool headless, uint32_t w, uint32_t h) {
    return iui_vk_init_ex(v, wl_dpy, wl_surf, headless, w, h, "ignite-ui");
}

bool iui_vk_init_device(iui_vk_t *v, struct wl_display *wl_dpy, const char *app_name) {
    return iui_vk_init_ex(v, wl_dpy, NULL, false, 1, 1, app_name);
}

void iui_vk_set_icon_atlas(iui_vk_t *v, iui_icon_atlas_t *icons) {
    if (!v) return;
    v->icon_atlas = icons;
    if (icons) icons->dirty = true;
}


bool iui_vk_set_image_cache(iui_vk_t *v, iui_image_cache_t *cache) {
    if (!v) return false;
    v->image_cache = cache;
    if (!cache || !v->device) return true;
    if (v->art_gpu_allocated) return true;

    VkImageCreateInfo aii = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = { IUI_IMG_ATLAS_W, IUI_IMG_ATLAS_H, 1 },
        .mipLevels = IUI_VK_IMG_MIP_LEVELS,
        .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
    };
    if (vkCreateImage(v->device, &aii, NULL, &v->art_img) != VK_SUCCESS) return false;
    VkMemoryRequirements amr;
    vkGetImageMemoryRequirements(v->device, v->art_img, &amr);
    VkMemoryAllocateInfo aai = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = amr.size,
        .memoryTypeIndex = iui_vk_find_mem(v->phys, amr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT),
    };
    if (vkAllocateMemory(v->device, &aai, NULL, &v->art_mem) != VK_SUCCESS) return false;
    vkBindImageMemory(v->device, v->art_img, v->art_mem, 0);

    VkImageViewCreateInfo avi = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = v->art_img,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, IUI_VK_IMG_MIP_LEVELS, 0, 1 },
    };
    if (vkCreateImageView(v->device, &avi, NULL, &v->art_view) != VK_SUCCESS) return false;

    VkSamplerCreateInfo asmpi = {
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .magFilter = VK_FILTER_LINEAR,
        .minFilter = VK_FILTER_LINEAR,
        .mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
        .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .minLod = 0.0f,
        .maxLod = (float)(IUI_VK_IMG_MIP_LEVELS - 1u),
    };
    if (vkCreateSampler(v->device, &asmpi, NULL, &v->art_sampler) != VK_SUCCESS) return false;

    VkDeviceSize stage_sz = (VkDeviceSize)IUI_IMG_ATLAS_W * IUI_IMG_ATLAS_H * 4u;
    if (!iui_vk_create_buf(v, stage_sz, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                            &v->art_stage_buf, &v->art_stage_mem, (void **)&v->art_stage_map)) {
        return false;
    }

    vkDeviceWaitIdle(v->device);
    VkDescriptorImageInfo art_desc = { v->art_sampler, v->art_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w = {
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = v->quad_ds,
        .dstBinding = 3,
        .descriptorCount = 1,
        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .pImageInfo = &art_desc,
    };
    vkUpdateDescriptorSets(v->device, 1, &w, 0, NULL);
    v->art_gpu_allocated = true;
    v->art_inited = false;
    return true;
}

void iui_vk_destroy(iui_vk_t *v) {
    if (!v) return;
    if (v->device) {
        vkDeviceWaitIdle(v->device);
        iui_vk_destroy_swapchain(v);
        if (v->off_fb) vkDestroyFramebuffer(v->device, v->off_fb, NULL);
        if (v->off_view) vkDestroyImageView(v->device, v->off_view, NULL);
        if (v->off_img) vkDestroyImage(v->device, v->off_img, NULL);
        if (v->off_mem) vkFreeMemory(v->device, v->off_mem, NULL);
        if (v->readback_buf) vkDestroyBuffer(v->device, v->readback_buf, NULL);
        if (v->readback_mem) vkFreeMemory(v->device, v->readback_mem, NULL);
        if (v->quad_pipe) vkDestroyPipeline(v->device, v->quad_pipe, NULL);
        if (v->curve_pipe) vkDestroyPipeline(v->device, v->curve_pipe, NULL);
        if (v->quad_pl) vkDestroyPipelineLayout(v->device, v->quad_pl, NULL);
        if (v->curve_pl) vkDestroyPipelineLayout(v->device, v->curve_pl, NULL);
        if (v->quad_dsl) vkDestroyDescriptorSetLayout(v->device, v->quad_dsl, NULL);
        if (v->curve_dsl) vkDestroyDescriptorSetLayout(v->device, v->curve_dsl, NULL);
        if (v->desc_pool) vkDestroyDescriptorPool(v->device, v->desc_pool, NULL);
        if (v->atlas_sampler) vkDestroySampler(v->device, v->atlas_sampler, NULL);
        if (v->atlas_view) vkDestroyImageView(v->device, v->atlas_view, NULL);
        if (v->atlas_img) vkDestroyImage(v->device, v->atlas_img, NULL);
        if (v->atlas_mem) vkFreeMemory(v->device, v->atlas_mem, NULL);
        if (v->atlas_stage_buf) vkDestroyBuffer(v->device, v->atlas_stage_buf, NULL);
        if (v->atlas_stage_mem) vkFreeMemory(v->device, v->atlas_stage_mem, NULL);
        if (v->icon_sampler) vkDestroySampler(v->device, v->icon_sampler, NULL);
        if (v->icon_view) vkDestroyImageView(v->device, v->icon_view, NULL);
        if (v->icon_img) vkDestroyImage(v->device, v->icon_img, NULL);
        if (v->icon_mem) vkFreeMemory(v->device, v->icon_mem, NULL);
        if (v->icon_stage_buf) vkDestroyBuffer(v->device, v->icon_stage_buf, NULL);
        if (v->icon_stage_mem) vkFreeMemory(v->device, v->icon_stage_mem, NULL);
        if (v->art_sampler) vkDestroySampler(v->device, v->art_sampler, NULL);
        if (v->art_view) vkDestroyImageView(v->device, v->art_view, NULL);
        if (v->art_img) vkDestroyImage(v->device, v->art_img, NULL);
        if (v->art_mem) vkFreeMemory(v->device, v->art_mem, NULL);
        if (v->art_stage_buf) vkDestroyBuffer(v->device, v->art_stage_buf, NULL);
        if (v->art_stage_mem) vkFreeMemory(v->device, v->art_stage_mem, NULL);
        if (v->quad_buf) vkDestroyBuffer(v->device, v->quad_buf, NULL);
        if (v->quad_mem) vkFreeMemory(v->device, v->quad_mem, NULL);
        if (v->curve_buf) vkDestroyBuffer(v->device, v->curve_buf, NULL);
        if (v->curve_mem) vkFreeMemory(v->device, v->curve_mem, NULL);
        if (v->render_pass) vkDestroyRenderPass(v->device, v->render_pass, NULL);
        if (v->sem_avail) vkDestroySemaphore(v->device, v->sem_avail, NULL);
        if (v->sem_done) vkDestroySemaphore(v->device, v->sem_done, NULL);
        if (v->fence) vkDestroyFence(v->device, v->fence, NULL);
        if (v->cmd_pool) vkDestroyCommandPool(v->device, v->cmd_pool, NULL);
        vkDestroyDevice(v->device, NULL);
    }
    if (v->surface && v->instance) vkDestroySurfaceKHR(v->instance, v->surface, NULL);
    if (v->instance) vkDestroyInstance(v->instance, NULL);
    memset(v, 0, sizeof(*v));
}

void iui_vk_begin_batch(iui_vk_t *v) {
    /* Wait for any in-flight GPU draw BEFORE overwriting host-visible quad/curve SSBOs */
    if (v && v->fence_pending && v->device && v->fence) {
        vkWaitForFences(v->device, 1, &v->fence, VK_TRUE, UINT64_MAX);
        v->fence_pending = false;
    }
    v->bg_quad_count = 0;
    v->fg_quad_start = 0;
    v->fg_quad_count = 0;
    v->top_quad_start = 0;
    v->top_quad_count = 0;
    v->in_top_layer = false;
    v->bg_curve_count = 0;
    v->fg_curve_start = 0;
    v->fg_curve_count = 0;
}

void iui_vk_begin_top_layer(iui_vk_t *v) {
    if (!v || v->in_top_layer) return;
    v->in_top_layer = true;
    v->top_quad_start = v->fg_quad_start + v->fg_quad_count;
    v->top_quad_count = 0;
}

void iui_vk_push_quad(iui_vk_t *v, bool fg, const iui_quad_t *q) {
    if (v->in_top_layer) {
        uint32_t idx = v->top_quad_start + v->top_quad_count;
        if (idx >= IUI_VK_MAX_QUADS) return;
        v->quad_map[idx] = *q;
        v->top_quad_count++;
        return;
    }
    uint32_t idx = fg ? (v->fg_quad_start + v->fg_quad_count) : v->bg_quad_count;
    if (idx >= IUI_VK_MAX_QUADS) return;
    v->quad_map[idx] = *q;
    if (fg) {
        v->fg_quad_count++;
    } else {
        v->bg_quad_count++;
        v->fg_quad_start = v->bg_quad_count;
    }
}

void iui_vk_push_curve(iui_vk_t *v, bool fg, const iui_flow_curve_t *c) {
    uint32_t idx = fg ? (v->fg_curve_start + v->fg_curve_count) : v->bg_curve_count;
    if (idx >= IUI_VK_MAX_FLOW_CURVES) return;
    v->curve_map[idx] = *c;
    if (fg) {
        v->fg_curve_count++;
    } else {
        v->bg_curve_count++;
        v->fg_curve_start = v->bg_curve_count;
    }
}

static bool iui_vk_render_target(iui_vk_t *v, iui_vk_surf_t *surf,
                                     iui_text_atlas_t *atlas, float scale, float time_sec,
                                     const float clear_rgba[4], const char *headless_png_out) {
    bool use_headless = (v->headless && surf == NULL);
    VkSwapchainKHR sc_handle = surf ? surf->swapchain : v->swapchain;
    uint32_t tgt_w = surf ? surf->width : v->width;
    uint32_t tgt_h = surf ? surf->height : v->height;
    VkFramebuffer *fbs = surf ? surf->swap_fbs : v->swap_fbs;

    if (!use_headless && !sc_handle) {
        return false;
    }

    if (v->fence_pending) {
        vkWaitForFences(v->device, 1, &v->fence, VK_TRUE, UINT64_MAX);
        v->fence_pending = false;
    }

    uint32_t img_idx = 0;
    if (!use_headless) {
        VkResult r = vkAcquireNextImageKHR(v->device, sc_handle, UINT64_MAX,
                                           v->sem_avail, VK_NULL_HANDLE, &img_idx);
        if (r == VK_ERROR_OUT_OF_DATE_KHR) {
            if (surf) {
                (void)iui_vk_surf_resize(v, surf, surf->width, surf->height);
            } else {
                (void)iui_vk_create_targets(v, v->width, v->height);
            }
            return false;
        }
    }

    vkResetCommandBuffer(v->cmd, 0);
    VkCommandBufferBeginInfo bi = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    vkBeginCommandBuffer(v->cmd, &bi);

    if (atlas->dirty || !v->atlas_inited) {
        int y0 = 0;
        int y1 = IUI_ATLAS_H;
        if (v->atlas_inited) {
            y0 = atlas->dirty_y0;
            y1 = atlas->dirty_y1;
            if (y0 < 0) y0 = 0;
            if (y1 > IUI_ATLAS_H) y1 = IUI_ATLAS_H;
        }
        if (y1 > y0) {
            size_t row_off = (size_t)y0 * (size_t)IUI_ATLAS_W;
            size_t copy_bytes = (size_t)(y1 - y0) * (size_t)IUI_ATLAS_W;
            memcpy(v->atlas_stage_map + row_off, atlas->pixels + row_off, copy_bytes);
            VkImageMemoryBarrier to_dst = {
                .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                .srcAccessMask = v->atlas_inited ? VK_ACCESS_SHADER_READ_BIT : 0,
                .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
                .oldLayout = v->atlas_inited ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
                .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                .image = v->atlas_img,
                .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
            };
            vkCmdPipelineBarrier(v->cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                                 VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &to_dst);
            VkBufferImageCopy reg = {
                .bufferOffset = (VkDeviceSize)row_off,
                .bufferRowLength = IUI_ATLAS_W,
                .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
                .imageOffset = { 0, y0, 0 },
                .imageExtent = { IUI_ATLAS_W, (uint32_t)(y1 - y0), 1 },
            };
            vkCmdCopyBufferToImage(v->cmd, v->atlas_stage_buf, v->atlas_img,
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
            VkImageMemoryBarrier to_read = {
                .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
                .dstAccessMask = VK_ACCESS_SHADER_READ_BIT,
                .oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                .newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                .image = v->atlas_img,
                .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
            };
            vkCmdPipelineBarrier(v->cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                 0, 0, NULL, 0, NULL, 1, &to_read);
        }
        atlas->dirty = false;
        atlas->dirty_y0 = IUI_ATLAS_H;
        atlas->dirty_y1 = 0;
        v->atlas_inited = true;
    }

    if (!v->icon_inited || (v->icon_atlas && v->icon_atlas->dirty)) {
        size_t ibytes = (size_t)IUI_ICON_ATLAS_W * (size_t)IUI_ICON_ATLAS_H * 4u;
        if (v->icon_atlas && v->icon_atlas->pixels) {
            memcpy(v->icon_stage_map, v->icon_atlas->pixels, ibytes);
            v->icon_atlas->dirty = false;
        }
        VkImageMemoryBarrier to_dst = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
            .srcAccessMask = v->icon_inited ? VK_ACCESS_SHADER_READ_BIT : 0,
            .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
            .oldLayout = v->icon_inited ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
            .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            .image = v->icon_img,
            .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
        };
        vkCmdPipelineBarrier(v->cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &to_dst);
        VkBufferImageCopy reg = {
            .bufferOffset = 0,
            .bufferRowLength = IUI_ICON_ATLAS_W,
            .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
            .imageOffset = { 0, 0, 0 },
            .imageExtent = { IUI_ICON_ATLAS_W, IUI_ICON_ATLAS_H, 1 },
        };
        vkCmdCopyBufferToImage(v->cmd, v->icon_stage_buf, v->icon_img,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
        VkImageMemoryBarrier to_read = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
            .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
            .dstAccessMask = VK_ACCESS_SHADER_READ_BIT,
            .oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            .newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            .image = v->icon_img,
            .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
        };
        vkCmdPipelineBarrier(v->cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 0, NULL, 0, NULL, 1, &to_read);
        v->icon_inited = true;
    }

    if (v->art_gpu_allocated && v->image_cache) {
        VkBufferImageCopy art_copies[IUI_IMG_MAX_SLOTS];
        uint32_t dirty_slots[IUI_IMG_MAX_SLOTS];
        uint32_t copy_count = 0;
        const size_t tile_bytes = (size_t)IUI_IMG_TILE_SIZE * (size_t)IUI_IMG_TILE_SIZE * 4u;

        pthread_mutex_lock(&v->image_cache->mu);
        for (uint32_t s = 0; s < IUI_IMG_MAX_SLOTS; s++) {
            iui_image_slot_t *sl = &v->image_cache->slots[s];
            if (sl->gpu_dirty && sl->tile_pixels && sl->state == IUI_IMG_READY) {
                size_t off = (size_t)s * tile_bytes;
                memcpy(v->art_stage_map + off, sl->tile_pixels, tile_bytes);
                uint32_t col = s % IUI_IMG_COLS;
                uint32_t row = s / IUI_IMG_COLS;
                dirty_slots[copy_count] = s;
                art_copies[copy_count++] = (VkBufferImageCopy){
                    .bufferOffset = (VkDeviceSize)off,
                    .bufferRowLength = IUI_IMG_TILE_SIZE,
                    .bufferImageHeight = IUI_IMG_TILE_SIZE,
                    .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
                    .imageOffset = { (int32_t)(col * IUI_IMG_TILE_SIZE), (int32_t)(row * IUI_IMG_TILE_SIZE), 0 },
                    .imageExtent = { IUI_IMG_TILE_SIZE, IUI_IMG_TILE_SIZE, 1 },
                };
                sl->gpu_dirty = false;
            }
        }
        pthread_mutex_unlock(&v->image_cache->mu);

        if (!v->art_inited || copy_count > 0) {
            /* Transition all mip levels to TRANSFER_DST_OPTIMAL */
            VkImageMemoryBarrier all_to_dst = {
                .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                .srcAccessMask = v->art_inited ? VK_ACCESS_SHADER_READ_BIT : 0,
                .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
                .oldLayout = v->art_inited ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
                .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                .image = v->art_img,
                .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, IUI_VK_IMG_MIP_LEVELS, 0, 1 },
            };
            vkCmdPipelineBarrier(v->cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                                 VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &all_to_dst);

            if (copy_count > 0) {
                vkCmdCopyBufferToImage(v->cmd, v->art_stage_buf, v->art_img,
                                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, copy_count, art_copies);

                /* Generate strict per-tile mip chain (256 -> 128 -> 64 -> 32 -> 16) with 0 cross-tile bleed */
                for (uint32_t lv = 1; lv < IUI_VK_IMG_MIP_LEVELS; lv++) {
                    VkImageMemoryBarrier prev_to_src = {
                        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                        .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
                        .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT,
                        .oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        .newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        .image = v->art_img,
                        .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, lv - 1u, 1, 0, 1 },
                    };
                    vkCmdPipelineBarrier(v->cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                         0, 0, NULL, 0, NULL, 1, &prev_to_src);

                    uint32_t src_ts = IUI_IMG_TILE_SIZE >> (lv - 1u);
                    uint32_t dst_ts = IUI_IMG_TILE_SIZE >> lv;
                    VkImageBlit blits[IUI_IMG_MAX_SLOTS];
                    for (uint32_t k = 0; k < copy_count; k++) {
                        uint32_t s = dirty_slots[k];
                        uint32_t col = s % IUI_IMG_COLS;
                        uint32_t row = s / IUI_IMG_COLS;
                        blits[k] = (VkImageBlit){
                            .srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, lv - 1u, 0, 1 },
                            .srcOffsets = {
                                { (int32_t)(col * src_ts),       (int32_t)(row * src_ts),       0 },
                                { (int32_t)((col + 1u) * src_ts), (int32_t)((row + 1u) * src_ts), 1 },
                            },
                            .dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, lv, 0, 1 },
                            .dstOffsets = {
                                { (int32_t)(col * dst_ts),       (int32_t)(row * dst_ts),       0 },
                                { (int32_t)((col + 1u) * dst_ts), (int32_t)((row + 1u) * dst_ts), 1 },
                            },
                        };
                    }
                    vkCmdBlitImage(v->cmd,
                                   v->art_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                   v->art_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                   copy_count, blits, VK_FILTER_LINEAR);
                }

                /* Transition levels [0..N-2] from TRANSFER_SRC -> SHADER_READ_ONLY, and level N-1 from TRANSFER_DST -> SHADER_READ_ONLY */
                VkImageMemoryBarrier finish[2] = {
                    {
                        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                        .srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT,
                        .dstAccessMask = VK_ACCESS_SHADER_READ_BIT,
                        .oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        .newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        .image = v->art_img,
                        .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, IUI_VK_IMG_MIP_LEVELS - 1u, 0, 1 },
                    },
                    {
                        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                        .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
                        .dstAccessMask = VK_ACCESS_SHADER_READ_BIT,
                        .oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        .newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        .image = v->art_img,
                        .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, IUI_VK_IMG_MIP_LEVELS - 1u, 1, 0, 1 },
                    },
                };
                vkCmdPipelineBarrier(v->cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                     0, 0, NULL, 0, NULL, 2, finish);
            } else {
                VkImageMemoryBarrier all_to_read = {
                    .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                    .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
                    .dstAccessMask = VK_ACCESS_SHADER_READ_BIT,
                    .oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    .newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    .image = v->art_img,
                    .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, IUI_VK_IMG_MIP_LEVELS, 0, 1 },
                };
                vkCmdPipelineBarrier(v->cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                     0, 0, NULL, 0, NULL, 1, &all_to_read);
            }
            v->art_inited = true;
        }
    }

    VkClearValue cv = { .color = { .float32 = { clear_rgba[0], clear_rgba[1], clear_rgba[2], clear_rgba[3] } } };
    VkRenderPassBeginInfo rpbi = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
        .renderPass = v->render_pass,
        .framebuffer = use_headless ? v->off_fb : fbs[img_idx],
        .renderArea = { { 0, 0 }, { tgt_w, tgt_h } },
        .clearValueCount = 1,
        .pClearValues = &cv,
    };
    vkCmdBeginRenderPass(v->cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);

    VkViewport vp = { 0, 0, (float)tgt_w, (float)tgt_h, 0.0f, 1.0f };
    VkRect2D sc = { { 0, 0 }, { tgt_w, tgt_h } };
    vkCmdSetViewport(v->cmd, 0, 1, &vp);
    vkCmdSetScissor(v->cmd, 0, 1, &sc);

    iui_vk_pc_t pc = { { (float)tgt_w, (float)tgt_h }, scale, time_sec };

    if (v->bg_quad_count > 0) {
        vkCmdBindPipeline(v->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->quad_pipe);
        vkCmdBindDescriptorSets(v->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->quad_pl, 0, 1, &v->quad_ds, 0, NULL);
        vkCmdPushConstants(v->cmd, v->quad_pl, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pc), &pc);
        vkCmdDraw(v->cmd, 6, v->bg_quad_count, 0, 0);
    }
    if (v->bg_curve_count > 0) {
        vkCmdBindPipeline(v->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->curve_pipe);
        vkCmdBindDescriptorSets(v->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->curve_pl, 0, 1, &v->curve_ds, 0, NULL);
        vkCmdPushConstants(v->cmd, v->curve_pl, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pc), &pc);
        vkCmdDraw(v->cmd, 6, v->bg_curve_count, 0, 0);
    }
    if (v->fg_quad_count > 0) {
        vkCmdBindPipeline(v->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->quad_pipe);
        vkCmdBindDescriptorSets(v->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->quad_pl, 0, 1, &v->quad_ds, 0, NULL);
        vkCmdPushConstants(v->cmd, v->quad_pl, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pc), &pc);
        vkCmdDraw(v->cmd, 6, v->fg_quad_count, 0, v->fg_quad_start);
    }
    if (v->fg_curve_count > 0) {
        vkCmdBindPipeline(v->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->curve_pipe);
        vkCmdBindDescriptorSets(v->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->curve_pl, 0, 1, &v->curve_ds, 0, NULL);
        vkCmdPushConstants(v->cmd, v->curve_pl, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pc), &pc);
        vkCmdDraw(v->cmd, 6, v->fg_curve_count, 0, v->fg_curve_start);
    }
    if (v->top_quad_count > 0) {
        vkCmdBindPipeline(v->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->quad_pipe);
        vkCmdBindDescriptorSets(v->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->quad_pl, 0, 1, &v->quad_ds, 0, NULL);
        vkCmdPushConstants(v->cmd, v->quad_pl, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pc), &pc);
        vkCmdDraw(v->cmd, 6, v->top_quad_count, 0, v->top_quad_start);
    }

    vkCmdEndRenderPass(v->cmd);

    if (use_headless && headless_png_out) {
        VkBufferImageCopy copy = {
            .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
            .imageExtent = { tgt_w, tgt_h, 1 },
        };
        vkCmdCopyImageToBuffer(v->cmd, v->off_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               v->readback_buf, 1, &copy);
    }

    vkEndCommandBuffer(v->cmd);

    VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo si = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .waitSemaphoreCount = use_headless ? 0 : 1,
        .pWaitSemaphores = use_headless ? NULL : &v->sem_avail,
        .pWaitDstStageMask = use_headless ? NULL : &wait_stage,
        .commandBufferCount = 1,
        .pCommandBuffers = &v->cmd,
        .signalSemaphoreCount = use_headless ? 0 : 1,
        .pSignalSemaphores = use_headless ? NULL : &v->sem_done,
    };
    vkResetFences(v->device, 1, &v->fence);
    vkQueueSubmit(v->queue, 1, &si, v->fence);
    v->fence_pending = true;

    if (use_headless) {
        vkWaitForFences(v->device, 1, &v->fence, VK_TRUE, UINT64_MAX);
        v->fence_pending = false;
        if (!headless_png_out) return true;
        uint8_t *px = NULL;
        vkMapMemory(v->device, v->readback_mem, 0, (VkDeviceSize)tgt_w * tgt_h * 4, 0, (void **)&px);
        FILE *fp = fopen(headless_png_out, "wb");
        if (fp) {
            png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
            png_infop info = png_create_info_struct(png);
            png_init_io(png, fp);
            png_set_IHDR(png, info, tgt_w, tgt_h, 8, PNG_COLOR_TYPE_RGBA,
                         PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
            png_write_info(png, info);
            uint8_t *row = (uint8_t *)malloc((size_t)tgt_w * 4);
            for (uint32_t y = 0; y < tgt_h; y++) {
                const uint8_t *src = px + (size_t)y * tgt_w * 4;
                for (uint32_t x = 0; x < tgt_w; x++) {
                    uint8_t a = src[x * 4 + 3];
                    if (a == 0) {
                        row[x * 4 + 0] = 0; row[x * 4 + 1] = 0; row[x * 4 + 2] = 0; row[x * 4 + 3] = 0;
                    } else if (a == 255) {
                        row[x * 4 + 0] = src[x * 4 + 0];
                        row[x * 4 + 1] = src[x * 4 + 1];
                        row[x * 4 + 2] = src[x * 4 + 2];
                        row[x * 4 + 3] = 255;
                    } else {
                        unsigned r0 = (src[x * 4 + 0] * 255u + a / 2u) / a;
                        unsigned g0 = (src[x * 4 + 1] * 255u + a / 2u) / a;
                        unsigned b0 = (src[x * 4 + 2] * 255u + a / 2u) / a;
                        row[x * 4 + 0] = (uint8_t)(r0 > 255u ? 255u : r0);
                        row[x * 4 + 1] = (uint8_t)(g0 > 255u ? 255u : g0);
                        row[x * 4 + 2] = (uint8_t)(b0 > 255u ? 255u : b0);
                        row[x * 4 + 3] = a;
                    }
                }
                png_write_row(png, row);
            }
            free(row);
            png_write_end(png, NULL);
            png_destroy_write_struct(&png, &info);
            fclose(fp);
        }
        vkUnmapMemory(v->device, v->readback_mem);
        return true;
    }

    VkPresentInfoKHR pi = {
        .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
        .waitSemaphoreCount = 1,
        .pWaitSemaphores = &v->sem_done,
        .swapchainCount = 1,
        .pSwapchains = &sc_handle,
        .pImageIndices = &img_idx,
    };
    vkQueuePresentKHR(v->queue, &pi);
    return true;
}

bool iui_vk_render(iui_vk_t *v, iui_text_atlas_t *atlas, float scale, float time_sec,
                              const float clear_rgba[4], const char *headless_png_out) {
    return iui_vk_render_target(v, NULL, atlas, scale, time_sec, clear_rgba, headless_png_out);
}

bool iui_vk_render_surf(iui_vk_t *v, iui_vk_surf_t *surf,
                                   iui_text_atlas_t *atlas, float scale, float time_sec,
                                   const float clear_rgba[4]) {
    return iui_vk_render_target(v, surf, atlas, scale, time_sec, clear_rgba, NULL);
}

void iui_vk_set_text_atlas(iui_vk_t *v, iui_text_atlas_t *atlas) {
    if (!v) return;
    v->text_atlas = atlas;
}

static void vk_emit_text_quads(void *ud, float scale,
                               float lx, float ly, float lw, float lh,
                               uint16_t font_id, float logical_px, iui_rgba_t col,
                               const float clip[4], const char *txt, int32_t len) {
    iui_vk_t *vk = (iui_vk_t *)ud;
    if (!vk || !vk->text_atlas || !txt || len <= 0) return;
    iui_text_atlas_t *atlas = vk->text_atlas;
    uint16_t phys_px = (uint16_t)lroundf(logical_px * scale);
    if (phys_px < 9) phys_px = 9;
    iui_text_atlas_set_size(atlas, font_id, phys_px);
    FT_Face face = atlas->faces[font_id < IUI_ATLAS_MAX_FONTS ? font_id : 0];

    hb_buffer_clear_contents(atlas->hb_buf);
    hb_buffer_add_utf8(atlas->hb_buf, txt, len, 0, len);
    hb_buffer_guess_segment_properties(atlas->hb_buf);
    hb_shape(atlas->hb_fonts[font_id < IUI_ATLAS_MAX_FONTS ? font_id : 0], atlas->hb_buf, NULL, 0);

    unsigned int cnt = 0;
    hb_glyph_info_t *info = hb_buffer_get_glyph_infos(atlas->hb_buf, &cnt);
    hb_glyph_position_t *pos = hb_buffer_get_glyph_positions(atlas->hb_buf, &cnt);

    if (font_id == IUI_FONT_ICON && cnt == 1 && lw > 0.0f && lh > 0.0f) {
        const iui_atlas_glyph_t *g = iui_text_atlas_get(atlas, font_id, phys_px, info[0].codepoint);
        if (g && g->w > 0 && g->h > 0) {
            float gx = floorf((lx + lw * 0.5f) * scale - (float)g->w * 0.5f + 0.5f);
            float gy = floorf((ly + lh * 0.5f) * scale - (float)g->h * 0.5f + 0.5f);
            iui_quad_t q = {
                .rect = { gx, gy, (float)g->w, (float)g->h },
                .uv = { g->u0, g->v0, g->u1, g->v1 },
                .fill_rgba = { col.r, col.g, col.b, col.a },
                .border_rgba = { 0, 0, 0, 0 },
                .clip_rect = { clip[0], clip[1], clip[2], clip[3] },
                .params = { 0.0f, 0.0f, 1.0f, 0.0f },
            };
            iui_vk_push_quad(vk, true, &q);
        }
        return;
    }

    float pen_x = floorf(lx * scale + 0.5f);
    float asc = (float)(face->size->metrics.ascender >> 6);
    float line_h = logical_px * scale * 1.28f;
    float baseline = floorf(ly * scale + (line_h + asc * 0.72f) * 0.5f + 0.5f);

    for (unsigned int i = 0; i < cnt; i++) {
        const iui_atlas_glyph_t *g = iui_text_atlas_get(atlas, font_id, phys_px, info[i].codepoint);
        if (g && g->w > 0 && g->h > 0) {
            float gx = floorf(pen_x + (float)pos[i].x_offset / 64.0f + (float)g->bearing_x + 0.5f);
            float gy = floorf(baseline - (float)pos[i].y_offset / 64.0f - (float)g->bearing_y + 0.5f);
            iui_quad_t q = {
                .rect = { gx, gy, (float)g->w, (float)g->h },
                .uv = { g->u0, g->v0, g->u1, g->v1 },
                .fill_rgba = { col.r, col.g, col.b, col.a },
                .border_rgba = { 0, 0, 0, 0 },
                .clip_rect = { clip[0], clip[1], clip[2], clip[3] },
                .params = { 0.0f, 0.0f, 1.0f, 0.0f },
            };
            iui_vk_push_quad(vk, true, &q);
        }
        pen_x += (float)pos[i].x_advance / 64.0f;
    }
}

static void vk_begin_top_layer_cb(void *ud) {
    iui_vk_begin_top_layer((iui_vk_t *)ud);
}

static void vk_push_quad_cb(void *ud, bool fg, const iui_quad_t *q) {
    iui_vk_push_quad((iui_vk_t *)ud, fg, q);
}

static void vk_push_curve_cb(void *ud, bool fg, const iui_flow_curve_t *c) {
    iui_vk_push_curve((iui_vk_t *)ud, fg, c);
}

iui_renderer_t iui_vk_renderer(iui_vk_t *v, iui_text_atlas_t *atlas, uint32_t w, uint32_t h) {
    if (v && atlas) v->text_atlas = atlas;
    uint32_t rw = w > 0 ? w : (v ? v->width : 0u);
    uint32_t rh = h > 0 ? h : (v ? v->height : 0u);
    return (iui_renderer_t){
        .ud              = v,
        .width           = rw,
        .height          = rh,
        .begin_top_layer = v ? vk_begin_top_layer_cb : NULL,
        .push_quad       = v ? vk_push_quad_cb : NULL,
        .push_curve      = v ? vk_push_curve_cb : NULL,
        .emit_text       = v ? vk_emit_text_quads : NULL,
    };
}
