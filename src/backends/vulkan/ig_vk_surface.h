#ifndef IG_VK_SURFACE_H
#define IG_VK_SURFACE_H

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
        VkDescriptorSetLayout layouts[IG_VK_FRAMES_IN_FLIGHT + 4u];
        for (uint32_t fi = 0u; fi < IG_VK_FRAMES_IN_FLIGHT; fi++) layouts[fi] = v->sdf_dsl;
        layouts[IG_VK_FRAMES_IN_FLIGHT + 0u] = v->blur_dsl;
        layouts[IG_VK_FRAMES_IN_FLIGHT + 1u] = v->blur_dsl;
        layouts[IG_VK_FRAMES_IN_FLIGHT + 2u] = v->blur_dsl;
        layouts[IG_VK_FRAMES_IN_FLIGHT + 3u] = v->blur_dsl;
        VkDescriptorSet sets[IG_VK_FRAMES_IN_FLIGHT + 4u];
        VkDescriptorSetAllocateInfo ai = {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = v->desc_pool,
            .descriptorSetCount = IG_VK_FRAMES_IN_FLIGHT + 4u,
            .pSetLayouts = layouts,
        };
        if (vkAllocateDescriptorSets(v->device, &ai, sets) != VK_SUCCESS) return false;
        for (uint32_t fi = 0u; fi < IG_VK_FRAMES_IN_FLIGHT; fi++) s->sdf_ds[fi] = sets[fi];
        s->blur_scene_ds   = sets[IG_VK_FRAMES_IN_FLIGHT + 0u];
        s->blur_half_ds    = sets[IG_VK_FRAMES_IN_FLIGHT + 1u];
        s->blur_quarter_ds = sets[IG_VK_FRAMES_IN_FLIGHT + 2u];
        s->blur_drs_ds     = sets[IG_VK_FRAMES_IN_FLIGHT + 3u];
    }

    VkDescriptorBufferInfo qbi[IG_VK_FRAMES_IN_FLIGHT];
    VkDescriptorImageInfo ati = { v->linear_sampler, v->atlas_view,   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo hbi = { v->linear_sampler, s->half_view,    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo sci = { v->linear_sampler, s->scene_view,   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo qti = { v->linear_sampler, s->quarter_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo dri = { v->linear_sampler, s->drs_view,     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };

    VkWriteDescriptorSet writes[3u * IG_VK_FRAMES_IN_FLIGHT + 4u];
    memset(writes, 0, sizeof(writes));
    for (uint32_t fi = 0u; fi < IG_VK_FRAMES_IN_FLIGHT; fi++) {
        qbi[fi].buffer = v->quad_buf[fi];
        qbi[fi].offset = 0u;
        qbi[fi].range  = VK_WHOLE_SIZE;
        writes[fi * 3u + 0u].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[fi * 3u + 0u].dstSet          = s->sdf_ds[fi];
        writes[fi * 3u + 0u].dstBinding      = 0u;
        writes[fi * 3u + 0u].descriptorCount = 1u;
        writes[fi * 3u + 0u].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[fi * 3u + 0u].pBufferInfo     = &qbi[fi];
        writes[fi * 3u + 1u].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[fi * 3u + 1u].dstSet          = s->sdf_ds[fi];
        writes[fi * 3u + 1u].dstBinding      = 1u;
        writes[fi * 3u + 1u].descriptorCount = 1u;
        writes[fi * 3u + 1u].descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[fi * 3u + 1u].pImageInfo      = &ati;
        writes[fi * 3u + 2u].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[fi * 3u + 2u].dstSet          = s->sdf_ds[fi];
        writes[fi * 3u + 2u].dstBinding      = 2u;
        writes[fi * 3u + 2u].descriptorCount = 1u;
        writes[fi * 3u + 2u].descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[fi * 3u + 2u].pImageInfo      = &hbi;
    }
    uint32_t b0 = 3u * IG_VK_FRAMES_IN_FLIGHT;
    writes[b0 + 0u] = (VkWriteDescriptorSet){ .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = s->blur_scene_ds,   .dstBinding = 0u, .descriptorCount = 1u, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &sci };
    writes[b0 + 1u] = (VkWriteDescriptorSet){ .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = s->blur_half_ds,    .dstBinding = 0u, .descriptorCount = 1u, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &hbi };
    writes[b0 + 2u] = (VkWriteDescriptorSet){ .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = s->blur_quarter_ds, .dstBinding = 0u, .descriptorCount = 1u, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &qti };
    writes[b0 + 3u] = (VkWriteDescriptorSet){ .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = s->blur_drs_ds,     .dstBinding = 0u, .descriptorCount = 1u, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &dri };
    vkUpdateDescriptorSets(v->device, b0 + 4u, writes, 0u, NULL);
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
    if (s->surface == VK_NULL_HANDLE) return false;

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
    if (img_count < 3u) img_count = 3u;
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

void ig_vk_surf_release_device_resources(ig_vk_t *v, ig_vk_surf_t *s, bool keep_vk_surface) {
    if (!v || !s) return;
    if (v->device) {
        surf_destroy_postfx(v, s);
        for (uint32_t i = 0u; i < IG_VK_MAX_SWAP_IMAGES; i++) {
            if (s->swap_fbs[i])   { vkDestroyFramebuffer(v->device, s->swap_fbs[i], NULL); s->swap_fbs[i] = VK_NULL_HANDLE; }
            if (s->swap_views[i]) { vkDestroyImageView(v->device, s->swap_views[i], NULL); s->swap_views[i] = VK_NULL_HANDLE; }
            if (s->sem_done[i])   { vkDestroySemaphore(v->device, s->sem_done[i], NULL);   s->sem_done[i] = VK_NULL_HANDLE; }
            s->swap_images[i] = VK_NULL_HANDLE;
        }
        s->swap_count = 0u;
        if (s->swapchain) { vkDestroySwapchainKHR(v->device, s->swapchain, NULL); s->swapchain = VK_NULL_HANDLE; }
        if (s->sdf_ds[0] && v->desc_pool) {
            VkDescriptorSet sets[IG_VK_FRAMES_IN_FLIGHT + 4u];
            for (uint32_t fi = 0u; fi < IG_VK_FRAMES_IN_FLIGHT; fi++) sets[fi] = s->sdf_ds[fi];
            sets[IG_VK_FRAMES_IN_FLIGHT + 0u] = s->blur_scene_ds;
            sets[IG_VK_FRAMES_IN_FLIGHT + 1u] = s->blur_half_ds;
            sets[IG_VK_FRAMES_IN_FLIGHT + 2u] = s->blur_quarter_ds;
            sets[IG_VK_FRAMES_IN_FLIGHT + 3u] = s->blur_drs_ds;
            vkFreeDescriptorSets(v->device, v->desc_pool, IG_VK_FRAMES_IN_FLIGHT + 4u, sets);
        }
    }
    for (uint32_t fi = 0u; fi < IG_VK_FRAMES_IN_FLIGHT; fi++) s->sdf_ds[fi] = VK_NULL_HANDLE;
    s->blur_scene_ds         = VK_NULL_HANDLE;
    s->blur_half_ds          = VK_NULL_HANDLE;
    s->blur_quarter_ds       = VK_NULL_HANDLE;
    s->blur_drs_ds           = VK_NULL_HANDLE;
    s->swap_transfer_src     = false;
    s->swapchain_out_of_date = false;
    s->minimized             = false;
    if (!keep_vk_surface && s->surface && v->instance) {
        vkDestroySurfaceKHR(v->instance, s->surface, NULL);
        s->surface = VK_NULL_HANDLE;
    }
}

bool ig_vk_surf_recreate_after_hotswap(ig_vk_t *v, ig_vk_surf_t *s,
                                       struct wl_display *wl_dpy, struct wl_surface *wl_surf,
                                       uint32_t phys_w, uint32_t phys_h) {
    if (!v || !v->device || !s) return false;
    if (s->headless) {
        return ig_vk_surf_resize(v, s, phys_w, phys_h);
    }
    if (s->surface == VK_NULL_HANDLE) {
        if (!wl_dpy || !wl_surf || !v->instance) return false;
        VkWaylandSurfaceCreateInfoKHR wci = {
            .sType = VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR,
            .display = wl_dpy,
            .surface = wl_surf,
        };
        if (vkCreateWaylandSurfaceKHR(v->instance, &wci, NULL, &s->surface) != VK_SUCCESS) {
            return false;
        }
    }
    return ig_vk_surf_resize(v, s, phys_w, phys_h);
}

void ig_vk_surf_destroy(ig_vk_t *v, ig_vk_surf_t *s) {
    if (!v || !s) return;
    if (v->device) vkDeviceWaitIdle(v->device);
    ig_vk_surf_release_device_resources(v, s, false);
    memset(s, 0, sizeof(*s));
}

static void vk_destroy_device_objects(ig_vk_t *v, bool destroy_image_table) {
    if (!v) return;
    if (v->device) {
        vkDeviceWaitIdle(v->device);
        if (v->atlas_stage_buf)       vkDestroyBuffer(v->device, v->atlas_stage_buf, NULL);
        if (v->atlas_stage_mem)       vkFreeMemory(v->device, v->atlas_stage_mem, NULL);
        if (v->atlas_view)            vkDestroyImageView(v->device, v->atlas_view, NULL);
        if (v->atlas_img)             vkDestroyImage(v->device, v->atlas_img, NULL);
        if (v->atlas_mem)             vkFreeMemory(v->device, v->atlas_mem, NULL);
        if (v->color_atlas_stage_buf) vkDestroyBuffer(v->device, v->color_atlas_stage_buf, NULL);
        if (v->color_atlas_stage_mem) vkFreeMemory(v->device, v->color_atlas_stage_mem, NULL);
        if (v->color_atlas_view)      vkDestroyImageView(v->device, v->color_atlas_view, NULL);
        if (v->color_atlas_img)       vkDestroyImage(v->device, v->color_atlas_img, NULL);
        if (v->color_atlas_mem)       vkFreeMemory(v->device, v->color_atlas_mem, NULL);
        if (v->linear_sampler)        vkDestroySampler(v->device, v->linear_sampler, NULL);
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
                if (im->owned_fd >= 0) {
                    close(im->owned_fd);
                    im->owned_fd = -1;
                }
                im->view    = VK_NULL_HANDLE;
                im->img     = VK_NULL_HANDLE;
                im->mem     = VK_NULL_HANDLE;
                im->sampler = VK_NULL_HANDLE;
                im->img_ds  = VK_NULL_HANDLE;
                memset(im->shader_ds, 0, sizeof(im->shader_ds));
                if (!destroy_image_table && im->external) {
                    im->owns_image = false;
                    im->owns_view  = false;
                    im->owns_mem   = false;
                }
            }
        }
        if (v->white_view) vkDestroyImageView(v->device, v->white_view, NULL);
        if (v->white_img)  vkDestroyImage(v->device, v->white_img, NULL);
        if (v->white_mem)  vkFreeMemory(v->device, v->white_mem, NULL);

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
        if (v->shader_vs)            vkDestroyShaderModule(v->device, v->shader_vs, NULL);
        if (v->sdf_pipe)             vkDestroyPipeline(v->device, v->sdf_pipe, NULL);
        if (v->vec_pipe)             vkDestroyPipeline(v->device, v->vec_pipe, NULL);
        if (v->blur_pipe)            vkDestroyPipeline(v->device, v->blur_pipe, NULL);
        if (v->drs_blit_pipe)        vkDestroyPipeline(v->device, v->drs_blit_pipe, NULL);
        if (v->present_swap_pipe)    vkDestroyPipeline(v->device, v->present_swap_pipe, NULL);
        if (v->present_off_pipe)     vkDestroyPipeline(v->device, v->present_off_pipe, NULL);
        if (v->sdf_pl)               vkDestroyPipelineLayout(v->device, v->sdf_pl, NULL);
        if (v->vec_pl)               vkDestroyPipelineLayout(v->device, v->vec_pl, NULL);
        if (v->blur_pl)              vkDestroyPipelineLayout(v->device, v->blur_pl, NULL);
        if (v->shader_pl)            vkDestroyPipelineLayout(v->device, v->shader_pl, NULL);
        if (v->sdf_dsl)              vkDestroyDescriptorSetLayout(v->device, v->sdf_dsl, NULL);
        if (v->img_dsl)              vkDestroyDescriptorSetLayout(v->device, v->img_dsl, NULL);
        if (v->blur_dsl)             vkDestroyDescriptorSetLayout(v->device, v->blur_dsl, NULL);
        if (v->shader_dsl)           vkDestroyDescriptorSetLayout(v->device, v->shader_dsl, NULL);
        if (v->img_desc_pool)        vkDestroyDescriptorPool(v->device, v->img_desc_pool, NULL);
        if (v->desc_pool)            vkDestroyDescriptorPool(v->device, v->desc_pool, NULL);
        if (v->rp_scene_clear)       vkDestroyRenderPass(v->device, v->rp_scene_clear, NULL);
        if (v->rp_scene_load)        vkDestroyRenderPass(v->device, v->rp_scene_load, NULL);
        if (v->rp_scene_clear_final) vkDestroyRenderPass(v->device, v->rp_scene_clear_final, NULL);
        if (v->rp_scene_load_final)  vkDestroyRenderPass(v->device, v->rp_scene_load_final, NULL);
        if (v->rp_blur)              vkDestroyRenderPass(v->device, v->rp_blur, NULL);
        if (v->rp_drs_clear)         vkDestroyRenderPass(v->device, v->rp_drs_clear, NULL);
        if (v->rp_present_swap)      vkDestroyRenderPass(v->device, v->rp_present_swap, NULL);
        if (v->rp_present_off)       vkDestroyRenderPass(v->device, v->rp_present_off, NULL);

        for (uint32_t fi = 0u; fi < IG_VK_FRAMES_IN_FLIGHT; fi++) {
            if (v->sem_avail[fi]) vkDestroySemaphore(v->device, v->sem_avail[fi], NULL);
            if (v->fences[fi])    vkDestroyFence(v->device, v->fences[fi], NULL);
        }
        if (v->upload_fence) vkDestroyFence(v->device, v->upload_fence, NULL);
        if (v->cmd_pool)     vkDestroyCommandPool(v->device, v->cmd_pool, NULL);
        vkDestroyDevice(v->device, NULL);
    }

    /* Always free host-side CPU shadow buffers & image table on full destroy, even when v->device == VK_NULL_HANDLE */
    if (destroy_image_table && v->images) {
        for (uint32_t ii = 0u; ii < v->image_count; ii++) {
            free(v->images[ii].cpu_rgba);
            v->images[ii].cpu_rgba = NULL;
            if (v->images[ii].owned_fd >= 0) {
                close(v->images[ii].owned_fd);
                v->images[ii].owned_fd = -1;
            }
        }
        free(v->images);
        v->images = NULL;
        v->image_count = v->image_cap = 0u;
    }

    /* Zero all device-scoped handles while preserving instance, text_atlas, config, and (if kept) image table */
    VkInstance       saved_inst      = v->instance;
    ig_text_atlas_t *saved_atlas     = v->text_atlas;
    bool             saved_need_wl   = v->need_wayland_surface;
    bool             saved_1x        = v->prefer_1x_msaa;
    bool             saved_narrowed  = v->icd_narrowed;
    char             saved_app[64];
    memcpy(saved_app, v->app_name, sizeof(saved_app));
    ig_vk_image_t   *saved_images    = destroy_image_table ? NULL : v->images;
    uint32_t         saved_img_cnt   = destroy_image_table ? 0u : v->image_count;
    uint32_t         saved_img_cap   = destroy_image_table ? 0u : v->image_cap;

    memset(v, 0, sizeof(*v));
    v->instance             = saved_inst;
    v->text_atlas           = saved_atlas;
    v->need_wayland_surface = saved_need_wl;
    v->prefer_1x_msaa       = saved_1x;
    v->icd_narrowed         = saved_narrowed;
    memcpy(v->app_name, saved_app, sizeof(v->app_name));
    v->images               = saved_images;
    v->image_count          = saved_img_cnt;
    v->image_cap            = saved_img_cap;
}

void ig_vk_destroy(ig_vk_t *v) {
    if (!v) return;
    vk_destroy_device_objects(v, true);
    if (v->instance) vkDestroyInstance(v->instance, NULL);
    memset(v, 0, sizeof(*v));
}

#endif /* IG_VK_SURFACE_H */
