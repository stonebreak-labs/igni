#ifndef IG_VK_HOTSWAP_H
#define IG_VK_HOTSWAP_H

/* ==================== Live Mid-Session VkDevice Hot-Swap ==================== */

bool ig_vk_matches_drm_dev(const ig_vk_t *v, int64_t drm_major, int64_t drm_minor) {
    if (!v || !v->device) return false;
    if (v->has_drm_render &&
        v->drm_render_major == drm_major && v->drm_render_minor == drm_minor) {
        return true;
    }
    if (v->has_drm_primary &&
        v->drm_primary_major == drm_major && v->drm_primary_minor == drm_minor) {
        return true;
    }
    return false;
}

static bool vk_find_phys_for_drm_on_instance(VkInstance inst, int64_t drm_major, int64_t drm_minor,
                                             VkPhysicalDevice *out_pd, uint32_t *out_qf) {
    if (!inst) return false;
    uint32_t pd_cnt = 0u;
    if (vkEnumeratePhysicalDevices(inst, &pd_cnt, NULL) != VK_SUCCESS || pd_cnt == 0u) return false;
    VkPhysicalDevice pds[16];
    if (pd_cnt > 16u) pd_cnt = 16u;
    if (vkEnumeratePhysicalDevices(inst, &pd_cnt, pds) != VK_SUCCESS) return false;
    for (uint32_t i = 0u; i < pd_cnt; i++) {
        uint32_t gfx_qf = vk_find_graphics_queue_family(pds[i]);
        if (gfx_qf == UINT32_MAX) continue;
        bool hp = false, hr = false;
        int64_t pmaj = 0, pmin = 0, rmaj = 0, rmin = 0;
        if (vk_query_phys_drm_props(inst, pds[i], &hp, &pmaj, &pmin, &hr, &rmaj, &rmin)) {
            if ((hr && rmaj == drm_major && rmin == drm_minor) ||
                (hp && pmaj == drm_major && pmin == drm_minor)) {
                if (out_pd) *out_pd = pds[i];
                if (out_qf) *out_qf = gfx_qf;
                return true;
            }
        }
    }
    return false;
}

bool ig_vk_instance_has_drm_dev(const ig_vk_t *v, int64_t drm_major, int64_t drm_minor) {
    if (!v || !v->instance) return false;
    return vk_find_phys_for_drm_on_instance(v->instance, drm_major, drm_minor, NULL, NULL);
}

bool ig_vk_drm_needs_instance_recreate(const ig_vk_t *v, int64_t drm_major, int64_t drm_minor) {
    if (!v || !v->instance) return false;
    if (ig_vk_instance_has_drm_dev(v, drm_major, drm_minor)) return false;
    if (!v->icd_narrowed) return false;
    if (getenv("VK_DRIVER_FILES") != NULL || getenv("VK_ICD_FILENAMES") != NULL) return false;
    return vk_drm_dev_has_sysfs_driver(drm_major, drm_minor);
}

bool ig_vk_can_migrate_to_drm_dev(const ig_vk_t *v, int64_t drm_major, int64_t drm_minor) {
    if (!v || !v->instance) return false;
    if (ig_vk_instance_has_drm_dev(v, drm_major, drm_minor)) return true;
    return ig_vk_drm_needs_instance_recreate(v, drm_major, drm_minor);
}

uint32_t ig_vk_phys_device_count(const ig_vk_t *v) {
    if (!v || !v->instance) return 0u;
    uint32_t pd_cnt = 0u;
    if (vkEnumeratePhysicalDevices(v->instance, &pd_cnt, NULL) != VK_SUCCESS) return 0u;
    return pd_cnt > 16u ? 16u : pd_cnt;
}

bool ig_vk_phys_device_drm_info(const ig_vk_t *v, uint32_t phys_idx,
                                bool *out_has_primary, int64_t *out_primary_major, int64_t *out_primary_minor,
                                bool *out_has_render,  int64_t *out_render_major,  int64_t *out_render_minor) {
    if (!v || !v->instance) return false;
    uint32_t pd_cnt = 0u;
    if (vkEnumeratePhysicalDevices(v->instance, &pd_cnt, NULL) != VK_SUCCESS || pd_cnt == 0u) return false;
    VkPhysicalDevice pds[16];
    if (pd_cnt > 16u) pd_cnt = 16u;
    if (vkEnumeratePhysicalDevices(v->instance, &pd_cnt, pds) != VK_SUCCESS) return false;
    if (phys_idx >= pd_cnt) return false;
    return vk_query_phys_drm_props(v->instance, pds[phys_idx],
                                   out_has_primary, out_primary_major, out_primary_minor,
                                   out_has_render,  out_render_major,  out_render_minor);
}

static bool vk_rebuild_on_phys(ig_vk_t *v, VkPhysicalDevice target_pd, uint32_t target_qf) {
    if (!v || !v->instance || !target_pd || target_qf == UINT32_MAX) return false;
    VkPhysicalDevice prev_pd = v->phys;
    uint32_t prev_qf         = v->queue_family;

    vk_destroy_device_objects(v, false);
    if (vk_create_logical_device_for_phys(v, target_pd, target_qf, v->need_wayland_surface) &&
        vk_init_device_subsystems(v)) {
        if (g_ig_image_hooks_registered) (void)vk_images_reupload_after_hotswap(v);
        return true;
    }

    /* Fallback: restore previous VkPhysicalDevice on the surviving VkInstance */
    vk_destroy_device_objects(v, false);
    if (prev_pd != VK_NULL_HANDLE && prev_qf != UINT32_MAX &&
        vk_create_logical_device_for_phys(v, prev_pd, prev_qf, v->need_wayland_surface) &&
        vk_init_device_subsystems(v)) {
        if (g_ig_image_hooks_registered) (void)vk_images_reupload_after_hotswap(v);
    }
    return false;
}

static bool vk_try_bringup_phys(ig_vk_t *v, VkPhysicalDevice pd, uint32_t qf) {
    if (!v || !v->instance || pd == VK_NULL_HANDLE || qf == UINT32_MAX) return false;
    if (vk_create_logical_device_for_phys(v, pd, qf, v->need_wayland_surface) &&
        vk_init_device_subsystems(v)) {
        if (g_ig_image_hooks_registered) (void)vk_images_reupload_after_hotswap(v);
        return true;
    }
    vk_destroy_device_objects(v, false);
    return false;
}

bool ig_vk_migrate_to_drm_dev(ig_vk_t *v, int64_t drm_major, int64_t drm_minor,
                              bool *out_recreated_instance) {
    if (out_recreated_instance) *out_recreated_instance = false;
    if (!v || !v->instance) return false;

    VkPhysicalDevice target_pd = VK_NULL_HANDLE;
    uint32_t target_qf = UINT32_MAX;
    if (vk_find_phys_for_drm_on_instance(v->instance, drm_major, drm_minor, &target_pd, &target_qf)) {
        return vk_rebuild_on_phys(v, target_pd, target_qf);
    }

    if (!ig_vk_drm_needs_instance_recreate(v, drm_major, drm_minor)) {
        return false;
    }

    /* Save previous working DRM identity so failure to find/init target_pd rolls back cleanly */
    bool    prev_has_ren = v->has_drm_render;
    int64_t prev_ren_maj = v->drm_render_major;
    int64_t prev_ren_min = v->drm_render_minor;
    bool    prev_has_pri = v->has_drm_primary;
    int64_t prev_pri_maj = v->drm_primary_major;
    int64_t prev_pri_min = v->drm_primary_minor;

    /* Startup narrowed VK_DRIVER_FILES to APU-only for 0 MiB idle dGPU VRAM; now that the
     * compositor switched main_device to a real secondary GPU, widen VkInstance once. */
    vk_destroy_device_objects(v, false);
    vkDestroyInstance(v->instance, NULL);
    v->instance     = VK_NULL_HANDLE;
    v->icd_narrowed = false;

    if (!vk_create_instance(v, v->need_wayland_surface, v->app_name)) {
        return false;
    }
    if (out_recreated_instance) *out_recreated_instance = true;

    if (vk_find_phys_for_drm_on_instance(v->instance, drm_major, drm_minor, &target_pd, &target_qf) &&
        vk_try_bringup_phys(v, target_pd, target_qf)) {
        return true;
    }

    /* Fallback 1: restore previous working DRM GPU on the widened VkInstance */
    VkPhysicalDevice fb_pd = VK_NULL_HANDLE;
    uint32_t fb_qf = UINT32_MAX;
    if (prev_has_ren &&
        vk_find_phys_for_drm_on_instance(v->instance, prev_ren_maj, prev_ren_min, &fb_pd, &fb_qf) &&
        vk_try_bringup_phys(v, fb_pd, fb_qf)) {
        return false;
    }
    if (prev_has_pri &&
        vk_find_phys_for_drm_on_instance(v->instance, prev_pri_maj, prev_pri_min, &fb_pd, &fb_qf) &&
        vk_try_bringup_phys(v, fb_pd, fb_qf)) {
        return false;
    }

    /* Fallback 2: select any working default GPU so v->device is never left VK_NULL_HANDLE */
    if (vk_select_phys_device_startup(v, false, 0, 0, &fb_pd, &fb_qf)) {
        (void)vk_try_bringup_phys(v, fb_pd, fb_qf);
    }
    return false;
}

bool ig_vk_migrate_to_phys_index(ig_vk_t *v, uint32_t phys_idx) {
    if (!v || !v->instance) return false;
    uint32_t pd_cnt = 0u;
    if (vkEnumeratePhysicalDevices(v->instance, &pd_cnt, NULL) != VK_SUCCESS || pd_cnt == 0u) return false;
    VkPhysicalDevice pds[16];
    if (pd_cnt > 16u) pd_cnt = 16u;
    if (vkEnumeratePhysicalDevices(v->instance, &pd_cnt, pds) != VK_SUCCESS) return false;
    if (phys_idx >= pd_cnt) return false;
    uint32_t gfx_qf = vk_find_graphics_queue_family(pds[phys_idx]);
    if (gfx_qf == UINT32_MAX) return false;
    return vk_rebuild_on_phys(v, pds[phys_idx], gfx_qf);
}

#endif /* IG_VK_HOTSWAP_H */
