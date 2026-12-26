#ifndef IG_VK_DEVICE_H
#define IG_VK_DEVICE_H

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

static bool vk_phys_supports_ext(VkPhysicalDevice pd, const char *ext_name) {
    uint32_t cnt = 0u;
    if (vkEnumerateDeviceExtensionProperties(pd, NULL, &cnt, NULL) != VK_SUCCESS || cnt == 0u) {
        return false;
    }
    VkExtensionProperties *exts = (VkExtensionProperties *)malloc((size_t)cnt * sizeof(VkExtensionProperties));
    if (!exts) return false;
    bool found = false;
    if (vkEnumerateDeviceExtensionProperties(pd, NULL, &cnt, exts) == VK_SUCCESS) {
        for (uint32_t i = 0u; i < cnt; i++) {
            if (strcmp(exts[i].extensionName, ext_name) == 0) {
                found = true;
                break;
            }
        }
    }
    free(exts);
    return found;
}

static bool vk_query_phys_drm_props(VkInstance inst, VkPhysicalDevice pd,
                                    bool *out_has_pri, int64_t *out_pri_maj, int64_t *out_pri_min,
                                    bool *out_has_ren, int64_t *out_ren_maj, int64_t *out_ren_min) {
    if (out_has_pri) *out_has_pri = false;
    if (out_pri_maj) *out_pri_maj = 0;
    if (out_pri_min) *out_pri_min = 0;
    if (out_has_ren) *out_has_ren = false;
    if (out_ren_maj) *out_ren_maj = 0;
    if (out_ren_min) *out_ren_min = 0;
#ifdef VK_EXT_PHYSICAL_DEVICE_DRM_EXTENSION_NAME
    if (!inst || !pd) return false;
    if (!vk_phys_supports_ext(pd, VK_EXT_PHYSICAL_DEVICE_DRM_EXTENSION_NAME)) return false;
    PFN_vkGetPhysicalDeviceProperties2 pfn_props2 =
        (PFN_vkGetPhysicalDeviceProperties2)vkGetInstanceProcAddr(inst, "vkGetPhysicalDeviceProperties2");
    if (!pfn_props2) {
        pfn_props2 = (PFN_vkGetPhysicalDeviceProperties2)vkGetInstanceProcAddr(
            inst, "vkGetPhysicalDeviceProperties2KHR");
    }
    if (!pfn_props2) return false;
    VkPhysicalDeviceDrmPropertiesEXT drm_props;
    memset(&drm_props, 0, sizeof(drm_props));
    drm_props.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRM_PROPERTIES_EXT;
    VkPhysicalDeviceProperties2 props2;
    memset(&props2, 0, sizeof(props2));
    props2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    props2.pNext = &drm_props;
    pfn_props2(pd, &props2);
    if (out_has_pri) *out_has_pri = (drm_props.hasPrimary != VK_FALSE);
    if (out_pri_maj) *out_pri_maj = drm_props.primaryMajor;
    if (out_pri_min) *out_pri_min = drm_props.primaryMinor;
    if (out_has_ren) *out_has_ren = (drm_props.hasRender != VK_FALSE);
    if (out_ren_maj) *out_ren_maj = drm_props.renderMajor;
    if (out_ren_min) *out_ren_min = drm_props.renderMinor;
    return (drm_props.hasPrimary != VK_FALSE || drm_props.hasRender != VK_FALSE);
#else
    (void)inst; (void)pd;
    return false;
#endif
}

static uint32_t vk_find_graphics_queue_family(VkPhysicalDevice pd) {
    uint32_t qf_cnt = 0u;
    vkGetPhysicalDeviceQueueFamilyProperties(pd, &qf_cnt, NULL);
    VkQueueFamilyProperties qfs[32];
    if (qf_cnt > 32u) qf_cnt = 32u;
    vkGetPhysicalDeviceQueueFamilyProperties(pd, &qf_cnt, qfs);
    for (uint32_t q = 0u; q < qf_cnt; q++) {
        if (qfs[q].queueFlags & VK_QUEUE_GRAPHICS_BIT) return q;
    }
    return UINT32_MAX;
}

static bool vk_create_instance(ig_vk_t *v, bool need_wayland_surface, const char *app_name) {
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
    return vkCreateInstance(&ici, NULL, &v->instance) == VK_SUCCESS;
}

static bool vk_select_phys_device_startup(ig_vk_t *v, bool has_pref_drm_dev,
                                          int64_t pref_drm_major, int64_t pref_drm_minor,
                                          VkPhysicalDevice *out_pd, uint32_t *out_qf) {
    uint32_t pd_cnt = 0u;
    vkEnumeratePhysicalDevices(v->instance, &pd_cnt, NULL);
    if (pd_cnt == 0u) return false;
    VkPhysicalDevice pds[16];
    if (pd_cnt > 16u) pd_cnt = 16u;
    vkEnumeratePhysicalDevices(v->instance, &pd_cnt, pds);

    /* Device selection priority:
     * 1. Explicit IG_VK_DEVICE (igpu/integrated, dgpu/discrete, cpu/software)
     * 2. Explicit MESA_VK_DEVICE_SELECT ordering
     * 3. Wayland zwp_linux_dmabuf_feedback_v1.main_device via VK_EXT_physical_device_drm
     * 4. Fallback: integrated GPU -> discrete -> virtual -> CPU (0 MiB idle dGPU VRAM) */
    const char *ig_dev   = getenv("IG_VK_DEVICE");
    const char *mesa_sel = getenv("MESA_VK_DEVICE_SELECT");
    bool honor_mesa_order = (mesa_sel != NULL && mesa_sel[0] != '\0');
    bool has_ig_dev_override = false;
    VkPhysicalDeviceType want_dev_type = VK_PHYSICAL_DEVICE_TYPE_OTHER;
    if (ig_dev && ig_dev[0]) {
        if (vk_str_ieq(ig_dev, "igpu") || vk_str_ieq(ig_dev, "integrated")) {
            has_ig_dev_override = true;
            want_dev_type = VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
        } else if (vk_str_ieq(ig_dev, "dgpu") || vk_str_ieq(ig_dev, "discrete")) {
            has_ig_dev_override = true;
            want_dev_type = VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
        } else if (vk_str_ieq(ig_dev, "cpu") || vk_str_ieq(ig_dev, "software")) {
            has_ig_dev_override = true;
            want_dev_type = VK_PHYSICAL_DEVICE_TYPE_CPU;
        }
    }

    int best_score = -1;
    VkPhysicalDevice best_pd = VK_NULL_HANDLE;
    uint32_t best_qf = UINT32_MAX;
    for (uint32_t i = 0u; i < pd_cnt; i++) {
        uint32_t gfx_qf = vk_find_graphics_queue_family(pds[i]);
        if (gfx_qf == UINT32_MAX) continue;

        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(pds[i], &props);
        int score = 1;
        if (has_ig_dev_override && props.deviceType == want_dev_type) {
            score = 20000;
        } else if (honor_mesa_order) {
            score = (int)(pd_cnt - i) * 1000;
        } else {
            bool drm_matched = false;
            if (has_pref_drm_dev) {
                bool hp = false, hr = false;
                int64_t pmaj = 0, pmin = 0, rmaj = 0, rmin = 0;
                if (vk_query_phys_drm_props(v->instance, pds[i], &hp, &pmaj, &pmin, &hr, &rmaj, &rmin)) {
                    if ((hr && rmaj == pref_drm_major && rmin == pref_drm_minor) ||
                        (hp && pmaj == pref_drm_major && pmin == pref_drm_minor)) {
                        drm_matched = true;
                    }
                }
            }
            if (drm_matched) {
                score = 500;
            } else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) {
                score = 100;
            } else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
                score = 50;
            } else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU) {
                score = 20;
            } else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU) {
                score = 10;
            }
        }
        if (score > best_score) {
            best_score = score;
            best_pd = pds[i];
            best_qf = gfx_qf;
        }
    }
    if (best_qf == UINT32_MAX || best_pd == VK_NULL_HANDLE) return false;
    *out_pd = best_pd;
    *out_qf = best_qf;
    return true;
}

static bool vk_create_logical_device_for_phys(ig_vk_t *v, VkPhysicalDevice pd, uint32_t gfx_qf,
                                              bool need_wayland_surface) {
    if (!v || !v->instance || !pd || gfx_qf == UINT32_MAX) return false;
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(pd, &props);
    v->phys         = pd;
    v->gpu_type     = props.deviceType;
    v->queue_family = gfx_qf;
    snprintf(v->gpu_name, sizeof(v->gpu_name), "%s", props.deviceName);
    (void)vk_query_phys_drm_props(v->instance, pd,
                                  &v->has_drm_primary, &v->drm_primary_major, &v->drm_primary_minor,
                                  &v->has_drm_render,  &v->drm_render_major,  &v->drm_render_minor);

    v->has_dual_src_blend   = false;
    v->has_ext_mem_fd       = false;
    v->has_ext_mem_dmabuf   = false;
    v->has_drm_modifier     = false;
    v->pfn_get_mem_fd_props = NULL;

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
    VkPhysicalDeviceFeatures sup_feats;
    vkGetPhysicalDeviceFeatures(v->phys, &sup_feats);
    VkPhysicalDeviceFeatures en_feats;
    memset(&en_feats, 0, sizeof(en_feats));
    if (sup_feats.dualSrcBlend) {
        en_feats.dualSrcBlend = VK_TRUE;
        v->has_dual_src_blend = true;
    }

    VkDeviceCreateInfo dci = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .queueCreateInfoCount = 1u,
        .pQueueCreateInfos = &qci,
        .enabledExtensionCount = dev_ext_cnt,
        .ppEnabledExtensionNames = dev_ext_cnt ? dev_exts : NULL,
        .pEnabledFeatures = v->has_dual_src_blend ? &en_feats : NULL,
    };
    if (vkCreateDevice(v->phys, &dci, NULL, &v->device) != VK_SUCCESS) return false;
    vkGetDeviceQueue(v->device, v->queue_family, 0u, &v->queue);
    if (v->has_ext_mem_fd) {
        v->pfn_get_mem_fd_props = (PFN_vkGetMemoryFdPropertiesKHR)vkGetDeviceProcAddr(
            v->device, "vkGetMemoryFdPropertiesKHR");
    }
    return true;
}

static bool vk_init_cmd_sync_and_passes(ig_vk_t *v, bool prefer_1x_msaa) {
    VkCommandPoolCreateInfo cpci = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        .queueFamilyIndex = v->queue_family,
    };
    if (vkCreateCommandPool(v->device, &cpci, NULL, &v->cmd_pool) != VK_SUCCESS) return false;
    VkCommandBufferAllocateInfo cbai = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = v->cmd_pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = IG_VK_FRAMES_IN_FLIGHT,
    };
    if (vkAllocateCommandBuffers(v->device, &cbai, v->cmds) != VK_SUCCESS) return false;
    {
        VkCommandBufferAllocateInfo ucbai = {
            .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
            .commandPool = v->cmd_pool,
            .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
            .commandBufferCount = 1u,
        };
        if (vkAllocateCommandBuffers(v->device, &ucbai, &v->upload_cmd) != VK_SUCCESS) return false;
    }

    VkFenceCreateInfo fci = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT };
    VkSemaphoreCreateInfo sci = { .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
    for (uint32_t fi = 0u; fi < IG_VK_FRAMES_IN_FLIGHT; fi++) {
        if (vkCreateFence(v->device, &fci, NULL, &v->fences[fi]) != VK_SUCCESS ||
            vkCreateSemaphore(v->device, &sci, NULL, &v->sem_avail[fi]) != VK_SUCCESS) {
            return false;
        }
    }
    if (vkCreateFence(v->device, &fci, NULL, &v->upload_fence) != VK_SUCCESS) return false;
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
    return v->rp_scene_clear && v->rp_scene_load && v->rp_scene_clear_final &&
           v->rp_scene_load_final && v->rp_blur && v->rp_drs_clear &&
           v->rp_present_swap && v->rp_present_off;
}

static bool vk_init_samplers_and_desc_layouts(ig_vk_t *v) {
    /* Linear clamp sampler */
    VkSamplerCreateInfo smi = {
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .magFilter = VK_FILTER_LINEAR,
        .minFilter = VK_FILTER_LINEAR,
        .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
    };
    if (vkCreateSampler(v->device, &smi, NULL, &v->linear_sampler) != VK_SUCCESS) return false;

    /* 6 cached image samplers: linear/nearest x clamp/repeat + mipmap linear clamp/repeat */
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
        if (vkCreateSampler(v->device, &isci, NULL, &v->img_samplers[si]) != VK_SUCCESS) return false;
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
    if (vkCreateDescriptorPool(v->device, &dpci, NULL, &v->desc_pool) != VK_SUCCESS) return false;

    /* Dedicated image descriptor pool (512 GPU textures x (1 + frames) + 128 dual-tex shader pairs x frames) */
    {
        VkDescriptorPoolSize ip_sz[2] = {
            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
              512u * (1u + 2u * IG_VK_FRAMES_IN_FLIGHT) + IG_VK_MAX_SHADER_DRAWS * IG_VK_FRAMES_IN_FLIGHT * 2u },
            { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,
              (512u + IG_VK_MAX_SHADER_DRAWS) * IG_VK_FRAMES_IN_FLIGHT },
        };
        VkDescriptorPoolCreateInfo ipci = {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
            .flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT,
            .maxSets = 512u * (1u + IG_VK_FRAMES_IN_FLIGHT) + IG_VK_MAX_SHADER_DRAWS * IG_VK_FRAMES_IN_FLIGHT,
            .poolSizeCount = 2u,
            .pPoolSizes = ip_sz,
        };
        if (vkCreateDescriptorPool(v->device, &ipci, NULL, &v->img_desc_pool) != VK_SUCCESS) return false;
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
    if (vkCreateDescriptorSetLayout(v->device, &dsl_sdf, NULL, &v->sdf_dsl) != VK_SUCCESS) return false;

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
        if (vkCreateDescriptorSetLayout(v->device, &dsl_img, NULL, &v->img_dsl) != VK_SUCCESS) return false;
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
    if (vkCreateDescriptorSetLayout(v->device, &dsl_blur, NULL, &v->blur_dsl) != VK_SUCCESS) return false;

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
    return vkCreateDescriptorSetLayout(v->device, &dsl_sh, NULL, &v->shader_dsl) == VK_SUCCESS;
}

static bool vk_init_pipelines(ig_vk_t *v) {
    /* Pipeline layouts */
    VkDescriptorSetLayout sdf_set_layouts[2] = { v->sdf_dsl, v->img_dsl };
    VkPushConstantRange sdf_pcr = { VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(ig_vk_sdf_pc_t) };
    VkPipelineLayoutCreateInfo sdf_pli = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 2u, .pSetLayouts = sdf_set_layouts,
        .pushConstantRangeCount = 1u, .pPushConstantRanges = &sdf_pcr,
    };
    if (vkCreatePipelineLayout(v->device, &sdf_pli, NULL, &v->sdf_pl) != VK_SUCCESS) return false;

    VkPushConstantRange vec_pcr = { VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(ig_vk_vec_pc_t) };
    VkPipelineLayoutCreateInfo vec_pli = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .pushConstantRangeCount = 1u, .pPushConstantRanges = &vec_pcr,
    };
    if (vkCreatePipelineLayout(v->device, &vec_pli, NULL, &v->vec_pl) != VK_SUCCESS) return false;

    VkPushConstantRange blur_pcr = { VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(ig_vk_blur_pc_t) };
    VkPipelineLayoutCreateInfo blur_pli = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1u, .pSetLayouts = &v->blur_dsl,
        .pushConstantRangeCount = 1u, .pPushConstantRanges = &blur_pcr,
    };
    if (vkCreatePipelineLayout(v->device, &blur_pli, NULL, &v->blur_pl) != VK_SUCCESS) return false;

    VkPushConstantRange sh_pcr = {
        VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
        0u, sizeof(ig_vk_shader_pc_t)
    };
    VkPipelineLayoutCreateInfo sh_pli = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1u, .pSetLayouts = &v->shader_dsl,
        .pushConstantRangeCount = 1u, .pPushConstantRanges = &sh_pcr,
    };
    if (vkCreatePipelineLayout(v->device, &sh_pli, NULL, &v->shader_pl) != VK_SUCCESS) return false;

    v->shader_vs = vk_shader_mod_z(v->device, k_ui_shader_vert_spv_z, sizeof(k_ui_shader_vert_spv_z), k_ui_shader_vert_spv_raw_size);
    if (!v->shader_vs) return false;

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
    VkPipelineColorBlendAttachmentState dual_src_blend = {
        .blendEnable = VK_TRUE,
        .srcColorBlendFactor = VK_BLEND_FACTOR_ONE,
        .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR,
        .colorBlendOp = VK_BLEND_OP_ADD,
        .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
        .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA,
        .alphaBlendOp = VK_BLEND_OP_ADD,
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                          VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
    };
    VkPipelineColorBlendStateCreateInfo cb_sdf = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1u,
        .pAttachments = v->has_dual_src_blend ? &dual_src_blend : &premul_blend,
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

    /* 1. SDF Pipeline (dual-source blend when supported for 3x linear-light LCD glyphs) */
    VkShaderModule sdf_vs = vk_shader_mod_z(v->device, k_ui_sdf_vert_spv_z, sizeof(k_ui_sdf_vert_spv_z), k_ui_sdf_vert_spv_raw_size);
    VkShaderModule sdf_fs = v->has_dual_src_blend
        ? vk_shader_mod_z(v->device, k_ui_sdf_frag_spv_z, sizeof(k_ui_sdf_frag_spv_z), k_ui_sdf_frag_spv_raw_size)
        : vk_shader_mod_delta_z(v->device,
                                k_ui_sdf_frag_spv_z, sizeof(k_ui_sdf_frag_spv_z), k_ui_sdf_frag_spv_raw_size,
                                k_ui_sdf_nodual_frag_spv_delta_z, sizeof(k_ui_sdf_nodual_frag_spv_delta_z),
                                k_ui_sdf_nodual_frag_spv_delta_raw_size, k_ui_sdf_nodual_frag_spv_raw_size);
    VkPipelineShaderStageCreateInfo sdf_stages[2] = {
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT,   .module = sdf_vs, .pName = "main" },
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = sdf_fs, .pName = "main" },
    };
    VkGraphicsPipelineCreateInfo gpi = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .stageCount = 2u, .pStages = sdf_stages,
        .pVertexInputState = &vi_empty, .pInputAssemblyState = &ia,
        .pViewportState = &vp_st, .pRasterizationState = &rs, .pMultisampleState = &ms_scene,
        .pColorBlendState = &cb_sdf, .pDynamicState = &dyn,
        .layout = v->sdf_pl, .renderPass = v->rp_scene_clear,
    };
    VkResult pipe_res = (sdf_vs && sdf_fs)
                      ? vkCreateGraphicsPipelines(v->device, VK_NULL_HANDLE, 1u, &gpi, NULL, &v->sdf_pipe)
                      : VK_ERROR_INITIALIZATION_FAILED;
    if (sdf_vs) vkDestroyShaderModule(v->device, sdf_vs, NULL);
    if (sdf_fs) vkDestroyShaderModule(v->device, sdf_fs, NULL);
    if (pipe_res != VK_SUCCESS) return false;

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
    gpi.pColorBlendState = &cb_premul;
    gpi.layout = v->vec_pl;
    gpi.renderPass = v->rp_scene_clear;
    pipe_res = (vec_vs && vec_fs)
             ? vkCreateGraphicsPipelines(v->device, VK_NULL_HANDLE, 1u, &gpi, NULL, &v->vec_pipe)
             : VK_ERROR_INITIALIZATION_FAILED;
    if (vec_vs) vkDestroyShaderModule(v->device, vec_vs, NULL);
    if (vec_fs) vkDestroyShaderModule(v->device, vec_fs, NULL);
    if (pipe_res != VK_SUCCESS) return false;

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
    return bl_ok;
}

static bool vk_init_buffers_and_atlases(ig_vk_t *v) {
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
            return false;
        }
    }
    /* 1x1 white fallback RGBA8 texture for unbound u_image slots */
    if (!vk_create_img2d(v, 1u, 1u, VK_FORMAT_R8G8B8A8_UNORM,
                         VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                         &v->white_img, &v->white_mem, &v->white_view)) {
        return false;
    }
    {
        VkBuffer wb = VK_NULL_HANDLE;
        VkDeviceMemory wm = VK_NULL_HANDLE;
        void *wmap = NULL;
        if (!vk_create_buf(v, 4u, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, host_vis, &wb, &wm, &wmap)) return false;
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
        if (vkAllocateDescriptorSets(v->device, &wai, &v->white_img_ds) != VK_SUCCESS) return false;
        VkDescriptorImageInfo wii = { v->linear_sampler, v->white_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkWriteDescriptorSet ww = {
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .dstSet = v->white_img_ds, .dstBinding = 0u, .descriptorCount = 1u,
            .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &wii,
        };
        vkUpdateDescriptorSets(v->device, 1u, &ww, 0u, NULL);
    }

    {
        VkDescriptorSetLayout sh_layouts[IG_VK_FRAMES_IN_FLIGHT];
        for (uint32_t fi = 0u; fi < IG_VK_FRAMES_IN_FLIGHT; fi++) sh_layouts[fi] = v->shader_dsl;
        VkDescriptorSetAllocateInfo sh_ai = {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = v->desc_pool,
            .descriptorSetCount = IG_VK_FRAMES_IN_FLIGHT,
            .pSetLayouts = sh_layouts,
        };
        if (vkAllocateDescriptorSets(v->device, &sh_ai, v->shader_ds) != VK_SUCCESS) return false;
        VkDescriptorBufferInfo sbi[IG_VK_FRAMES_IN_FLIGHT];
        VkDescriptorImageInfo  wii = { v->linear_sampler, v->white_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkWriteDescriptorSet   sw[3u * IG_VK_FRAMES_IN_FLIGHT];
        memset(sw, 0, sizeof(sw));
        for (uint32_t fi = 0u; fi < IG_VK_FRAMES_IN_FLIGHT; fi++) {
            sbi[fi].buffer = v->shader_ubo_buf[fi];
            sbi[fi].offset = 0u;
            sbi[fi].range  = IG_SHADER_UBO_BYTES;
            sw[fi * 3u + 0u].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            sw[fi * 3u + 0u].dstSet          = v->shader_ds[fi];
            sw[fi * 3u + 0u].dstBinding      = 0u;
            sw[fi * 3u + 0u].descriptorCount = 1u;
            sw[fi * 3u + 0u].descriptorType  = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
            sw[fi * 3u + 0u].pBufferInfo     = &sbi[fi];
            sw[fi * 3u + 1u].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            sw[fi * 3u + 1u].dstSet          = v->shader_ds[fi];
            sw[fi * 3u + 1u].dstBinding      = 1u;
            sw[fi * 3u + 1u].descriptorCount = 1u;
            sw[fi * 3u + 1u].descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            sw[fi * 3u + 1u].pImageInfo      = &wii;
            sw[fi * 3u + 2u].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            sw[fi * 3u + 2u].dstSet          = v->shader_ds[fi];
            sw[fi * 3u + 2u].dstBinding      = 2u;
            sw[fi * 3u + 2u].descriptorCount = 1u;
            sw[fi * 3u + 2u].descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            sw[fi * 3u + 2u].pImageInfo      = &wii;
        }
        vkUpdateDescriptorSets(v->device, 3u * IG_VK_FRAMES_IN_FLIGHT, sw, 0u, NULL);
    }

    /* R8 glyph atlas texture + staging buffer */
    if (!vk_create_img2d(v, IG_ATLAS_W, IG_ATLAS_H, VK_FORMAT_R8_UNORM,
                         VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                         &v->atlas_img, &v->atlas_mem, &v->atlas_view) ||
        !vk_create_buf(v, (VkDeviceSize)IG_ATLAS_W * (VkDeviceSize)IG_ATLAS_H,
                       VK_BUFFER_USAGE_TRANSFER_SRC_BIT, host_vis,
                       &v->atlas_stage_buf, &v->atlas_stage_mem, (void **)&v->atlas_stage_map)) {
        return false;
    }
    memset(v->atlas_stage_map, 0, (size_t)IG_ATLAS_W * (size_t)IG_ATLAS_H);
    return true;
}

static bool vk_init_device_subsystems(ig_vk_t *v) {
    v->atlas_inited       = false;
    v->color_atlas_inited = false;
    v->shader_cache_count = 0u;
    v->frame_counter      = 0u;
    return vk_init_cmd_sync_and_passes(v, v->prefer_1x_msaa) &&
           vk_init_samplers_and_desc_layouts(v) &&
           vk_init_pipelines(v) &&
           vk_init_buffers_and_atlases(v);
}

bool ig_vk_init_device(ig_vk_t *v, bool need_wayland_surface, const char *app_name) {
    return ig_vk_init_device_drm(v, need_wayland_surface, app_name, false, false, 0, 0);
}

bool ig_vk_init_device_ex(ig_vk_t *v, bool need_wayland_surface, const char *app_name, bool prefer_1x_msaa) {
    return ig_vk_init_device_drm(v, need_wayland_surface, app_name, prefer_1x_msaa, false, 0, 0);
}

bool ig_vk_init_device_drm(ig_vk_t *v, bool need_wayland_surface, const char *app_name,
                           bool prefer_1x_msaa, bool has_pref_drm_dev,
                           int64_t pref_drm_major, int64_t pref_drm_minor) {
    if (!v) return false;
    memset(v, 0, sizeof(*v));
    v->need_wayland_surface = need_wayland_surface;
    v->prefer_1x_msaa       = prefer_1x_msaa;
    snprintf(v->app_name, sizeof(v->app_name), "%s", (app_name && app_name[0]) ? app_name : "igni");
    v->icd_narrowed = ig_vk_narrow_igpu_icd(has_pref_drm_dev, pref_drm_major, pref_drm_minor);

    bool inst_ok = vk_create_instance(v, need_wayland_surface, v->app_name);
    if (v->icd_narrowed) {
        /* Vulkan loader already scanned ICDs during vkCreateInstance; clear our process-wide
         * env override so child apps and later mid-session full-ICD hot-swaps are never pinned. */
        unsetenv("VK_DRIVER_FILES");
    }
    VkPhysicalDevice pd = VK_NULL_HANDLE;
    uint32_t gfx_qf = UINT32_MAX;
    if (!inst_ok ||
        !vk_select_phys_device_startup(v, has_pref_drm_dev, pref_drm_major, pref_drm_minor, &pd, &gfx_qf) ||
        !vk_create_logical_device_for_phys(v, pd, gfx_qf, need_wayland_surface) ||
        !vk_init_device_subsystems(v)) {
        ig_vk_destroy(v);
        return false;
    }
    return true;
}

void ig_vk_set_text_atlas(ig_vk_t *v, ig_text_atlas_t *atlas) {
    if (v) v->text_atlas = atlas;
}

#endif /* IG_VK_DEVICE_H */
