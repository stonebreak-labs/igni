#ifndef IG_VK_HELPERS_H
#define IG_VK_HELPERS_H

#include "ig_vk_spv_delta.h"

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

static bool vk_str_ieq(const char *a, const char *b) {
    if (!a || !b) return false;
    while (*a && *b) {
        char ca = *a++, cb = *b++;
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
        if (ca != cb) return false;
    }
    return *a == '\0' && *b == '\0';
}

static bool vk_drm_driver_is_non_vulkan(const char *drv) {
    if (!drv || !drv[0]) return true;
    static const char *const k_non_vk[] = {
        "simpledrm", "efidrm", "vesadrm", "vgem", "evdi", "udl", "ast", "mgag200",
    };
    for (size_t i = 0u; i < sizeof(k_non_vk) / sizeof(k_non_vk[0]); i++) {
        if (strcmp(drv, k_non_vk[i]) == 0) return true;
    }
    return false;
}

static bool vk_drm_dev_has_sysfs_driver(int64_t maj, int64_t min) {
    if (maj < 0 || min < 0) return false;
    char dev_uev[128];
    snprintf(dev_uev, sizeof(dev_uev), "/sys/dev/char/%lld:%lld/uevent",
             (long long)maj, (long long)min);
    FILE *df = fopen(dev_uev, "r");
    if (!df) return false;
    bool is_drm_minor = false;
    char line[160];
    while (fgets(line, sizeof(line), df)) {
        if (strncmp(line, "DEVTYPE=drm_minor", 17) == 0) {
            is_drm_minor = true;
            break;
        }
    }
    fclose(df);
    if (!is_drm_minor) return false;

    char uev[128], drv[64] = "";
    snprintf(uev, sizeof(uev), "/sys/dev/char/%lld:%lld/device/uevent",
             (long long)maj, (long long)min);
    FILE *uf = fopen(uev, "r");
    if (!uf) return false;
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
    return !vk_drm_driver_is_non_vulkan(drv);
}

static bool vk_drm_dev_is_apu(int64_t maj, int64_t min) {
    char uev[128], drv[32] = "";
    snprintf(uev, sizeof(uev), "/sys/dev/char/%lld:%lld/device/uevent",
             (long long)maj, (long long)min);
    FILE *uf = fopen(uev, "r");
    if (!uf) return false;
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
    if (strcmp(drv, "amdgpu") != 0 && strcmp(drv, "i915") != 0 && strcmp(drv, "xe") != 0) {
        return false;
    }
    char vp[128], vbuf[64];
    uint64_t vram_bytes = 0u;
    snprintf(vp, sizeof(vp), "/sys/dev/char/%lld:%lld/device/mem_info_vram_total",
             (long long)maj, (long long)min);
    FILE *vf = fopen(vp, "r");
    if (vf) {
        if (fgets(vbuf, sizeof(vbuf), vf)) vram_bytes = strtoull(vbuf, NULL, 10);
        fclose(vf);
    }
    return (vram_bytes == 0u || vram_bytes < UINT64_C(2) * 1024u * 1024u * 1024u);
}

static bool ig_vk_narrow_igpu_icd(bool has_pref_drm_dev, int64_t pref_drm_major, int64_t pref_drm_minor) {
    const char *mesa_sel = getenv("MESA_VK_DEVICE_SELECT");
    const char *ig_dev   = getenv("IG_VK_DEVICE");
    bool force_igpu = (ig_dev != NULL && (vk_str_ieq(ig_dev, "igpu") || vk_str_ieq(ig_dev, "integrated")));
    if (getenv("VK_DRIVER_FILES") != NULL || getenv("VK_ICD_FILENAMES") != NULL ||
        (mesa_sel != NULL && mesa_sel[0] != '\0')) {
        return false;
    }
    if (ig_dev != NULL && ig_dev[0] != '\0' && !force_igpu) {
        return false;
    }
    /* When Wayland zwp_linux_dmabuf_feedback_v1 advertises a non-APU main_device (e.g. docked
     * dGPU-wired display), keep all Vulkan ICDs visible so VK_EXT_physical_device_drm matches it. */
    if (has_pref_drm_dev && !force_igpu && !vk_drm_dev_is_apu(pref_drm_major, pref_drm_minor)) {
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

static bool vk_create_readback_buf(ig_vk_t *v, VkDeviceSize sz, VkBuffer *out_b, VkDeviceMemory *out_m) {
    VkMemoryPropertyFlags cached = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                   VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                                   VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
    if (vk_create_buf(v, sz, VK_BUFFER_USAGE_TRANSFER_DST_BIT, cached, out_b, out_m, NULL)) {
        return true;
    }
    VkMemoryPropertyFlags uncached = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                     VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    return vk_create_buf(v, sz, VK_BUFFER_USAGE_TRANSFER_DST_BIT, uncached, out_b, out_m, NULL);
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

static uint32_t *vk_inflate_spv_words(const uint8_t *z, size_t z_len, uint32_t raw_size) {
    if (!z || z_len == 0u || raw_size < 20u || (raw_size & 3u) != 0u) return NULL;
    uint32_t *words = (uint32_t *)malloc(raw_size);
    if (!words) return NULL;
    size_t out_len = 0u;
    bool ok = ig_inflate_raw(z, z_len, (uint8_t *)words, raw_size, &out_len) &&
              out_len == (size_t)raw_size;
    if (!ok) {
        free(words);
        return NULL;
    }
    const uint8_t *bytes = (const uint8_t *)words;
    uint32_t nwords = raw_size / 4u;
    for (uint32_t i = 0u; i < nwords; i++) {
        words[i] = ig_spv_rd_u32_le(bytes + (size_t)i * 4u);
    }
    return words;
}

static VkShaderModule vk_shader_mod_z(VkDevice dev, const uint8_t *z, size_t z_len, uint32_t raw_size) {
    uint32_t *words = vk_inflate_spv_words(z, z_len, raw_size);
    if (!words) return VK_NULL_HANDLE;
    VkShaderModule m = vk_shader_mod(dev, words, raw_size);
    free(words);
    return m;
}

static VkShaderModule vk_shader_mod_delta_z(VkDevice dev,
                                            const uint8_t *base_z, size_t base_z_len, uint32_t base_raw_size,
                                            const uint8_t *delta_z, size_t delta_z_len, uint32_t delta_raw_size,
                                            uint32_t target_raw_size) {
    if (!delta_z || delta_z_len == 0u || delta_raw_size < 5u ||
        target_raw_size < 20u || (target_raw_size & 3u) != 0u) {
        return VK_NULL_HANDLE;
    }
    uint32_t *base_words = vk_inflate_spv_words(base_z, base_z_len, base_raw_size);
    if (!base_words) return VK_NULL_HANDLE;
    uint8_t *patch = (uint8_t *)malloc(delta_raw_size);
    uint32_t *out_words = (uint32_t *)malloc(target_raw_size);
    size_t patch_len = 0u;
    bool ok = patch && out_words &&
              ig_inflate_raw(delta_z, delta_z_len, patch, delta_raw_size, &patch_len) &&
              patch_len == (size_t)delta_raw_size &&
              ig_spv_apply_delta(base_words, base_raw_size / 4u, patch, patch_len,
                                 out_words, target_raw_size / 4u);
    VkShaderModule m = ok ? vk_shader_mod(dev, out_words, target_raw_size) : VK_NULL_HANDLE;
    free(out_words);
    free(patch);
    free(base_words);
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

#endif /* IG_VK_HELPERS_H */
