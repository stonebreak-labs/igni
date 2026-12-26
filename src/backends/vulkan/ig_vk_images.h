#ifndef IG_VK_IMAGES_H
#define IG_VK_IMAGES_H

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
    if (im_a && im_a->view == VK_NULL_HANDLE) im_a = NULL;
    if (im_b && im_b->view == VK_NULL_HANDLE) im_b = NULL;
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
        VkDescriptorSetLayout layouts[1u + IG_VK_FRAMES_IN_FLIGHT];
        layouts[0] = v->img_dsl;
        for (uint32_t fi = 0u; fi < IG_VK_FRAMES_IN_FLIGHT; fi++) layouts[1u + fi] = v->shader_dsl;
        VkDescriptorSet sets[1u + IG_VK_FRAMES_IN_FLIGHT];
        VkDescriptorSetAllocateInfo ai = {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = v->img_desc_pool,
            .descriptorSetCount = 1u + IG_VK_FRAMES_IN_FLIGHT,
            .pSetLayouts = layouts,
        };
        if (vkAllocateDescriptorSets(v->device, &ai, sets) != VK_SUCCESS) return false;
        im->img_ds = sets[0];
        for (uint32_t fi = 0u; fi < IG_VK_FRAMES_IN_FLIGHT; fi++) im->shader_ds[fi] = sets[1u + fi];
    }
    VkDescriptorImageInfo ii  = { im->sampler, im->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo wii = { v->linear_sampler, v->white_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorBufferInfo sbi[IG_VK_FRAMES_IN_FLIGHT];
    VkWriteDescriptorSet w[1u + 3u * IG_VK_FRAMES_IN_FLIGHT];
    memset(w, 0, sizeof(w));
    w[0].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    w[0].dstSet          = im->img_ds;
    w[0].dstBinding      = 0u;
    w[0].descriptorCount = 1u;
    w[0].descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w[0].pImageInfo      = &ii;
    for (uint32_t fi = 0u; fi < IG_VK_FRAMES_IN_FLIGHT; fi++) {
        sbi[fi].buffer = v->shader_ubo_buf[fi];
        sbi[fi].offset = 0u;
        sbi[fi].range  = IG_SHADER_UBO_BYTES;
        uint32_t base = 1u + fi * 3u;
        w[base + 0u].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[base + 0u].dstSet          = im->shader_ds[fi];
        w[base + 0u].dstBinding      = 0u;
        w[base + 0u].descriptorCount = 1u;
        w[base + 0u].descriptorType  = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
        w[base + 0u].pBufferInfo     = &sbi[fi];
        w[base + 1u].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[base + 1u].dstSet          = im->shader_ds[fi];
        w[base + 1u].dstBinding      = 1u;
        w[base + 1u].descriptorCount = 1u;
        w[base + 1u].descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[base + 1u].pImageInfo      = &ii;
        w[base + 2u].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[base + 2u].dstSet          = im->shader_ds[fi];
        w[base + 2u].dstBinding      = 2u;
        w[base + 2u].descriptorCount = 1u;
        w[base + 2u].descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[base + 2u].pImageInfo      = &wii;
    }
    vkUpdateDescriptorSets(v->device, 1u + 3u * IG_VK_FRAMES_IN_FLIGHT, w, 0u, NULL);
    vk_shader_pair_ds_invalidate(v, im->image_id);
    return true;
}

bool ig_vk_image_create_rgba8(ig_vk_t *v, ig_image_t img, const uint8_t *pixels,
                               uint32_t w, uint32_t h, uint32_t flags) {
    if (!v || !v->device || img == IG_IMAGE_NULL || !pixels || w == 0u || h == 0u) return false;
    if ((uint64_t)w * (uint64_t)h > (uint64_t)(SIZE_MAX / 4u)) return false;
    if (vk_find_image(v, img) != NULL) ig_vk_image_destroy(v, img);

    size_t nbytes = (size_t)w * (size_t)h * 4u;
    uint8_t *shadow = (uint8_t *)malloc(nbytes);
    if (!shadow) return false;
    memcpy(shadow, pixels, nbytes);

    VkFormat fmt = (flags & IG_IMAGE_DATA_LINEAR) ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_R8G8B8A8_SRGB;
    uint32_t mips = vk_calc_mip_levels(v, w, h, fmt, flags);
    VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (mips > 1u) usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

    VkImage vk_im = VK_NULL_HANDLE;
    VkDeviceMemory vk_mem = VK_NULL_HANDLE;
    VkImageView vk_view = VK_NULL_HANDLE;
    if (!vk_create_img2d_mips(v, w, h, mips, fmt, usage, &vk_im, &vk_mem, &vk_view)) {
        free(shadow);
        return false;
    }
    if (!vk_upload_rgba8_to_img(v, vk_im, w, h, mips, VK_IMAGE_LAYOUT_UNDEFINED, pixels)) {
        vkDestroyImageView(v->device, vk_view, NULL);
        vkDestroyImage(v->device, vk_im, NULL);
        vkFreeMemory(v->device, vk_mem, NULL);
        free(shadow);
        return false;
    }

    ig_vk_image_t *slot = vk_alloc_image_slot(v);
    if (!slot) {
        vkDestroyImageView(v->device, vk_view, NULL);
        vkDestroyImage(v->device, vk_im, NULL);
        vkFreeMemory(v->device, vk_mem, NULL);
        free(shadow);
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
    slot->cpu_rgba      = shadow;
    if (!vk_image_alloc_and_write_descs(v, slot)) {
        ig_vk_image_destroy(v, img);
        return false;
    }
    return true;
}

bool ig_vk_image_update_rgba8(ig_vk_t *v, ig_image_t img, const uint8_t *pixels,
                               uint32_t w, uint32_t h) {
    if (!v || !v->device || img == IG_IMAGE_NULL || !pixels || w == 0u || h == 0u) return false;
    if ((uint64_t)w * (uint64_t)h > (uint64_t)(SIZE_MAX / 4u)) return false;
    ig_vk_image_t *im = vk_find_image(v, img);
    if (!im || im->external) return false;

    size_t nbytes = (size_t)w * (size_t)h * 4u;
    if (im->width == w && im->height == h && im->img != VK_NULL_HANDLE) {
        /* Zero-reallocation fast path: overwrite existing VkImage + regenerate mipmaps in place */
        if (!vk_upload_rgba8_to_img(v, im->img, w, h, im->mip_levels,
                                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, pixels)) {
            return false;
        }
        if (!im->cpu_rgba) im->cpu_rgba = (uint8_t *)malloc(nbytes);
        if (im->cpu_rgba) memcpy(im->cpu_rgba, pixels, nbytes);
        return true;
    }

    /* Dimension change: recreate VkImage/VkImageView/VkDeviceMemory and update descriptors in place */
    uint8_t *new_shadow = (uint8_t *)malloc(nbytes);
    if (!new_shadow) return false;
    memcpy(new_shadow, pixels, nbytes);

    vkDeviceWaitIdle(v->device);
    uint32_t mips = vk_calc_mip_levels(v, w, h, im->format, im->flags);
    VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (mips > 1u) usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

    VkImage n_im = VK_NULL_HANDLE;
    VkDeviceMemory n_mem = VK_NULL_HANDLE;
    VkImageView n_view = VK_NULL_HANDLE;
    if (!vk_create_img2d_mips(v, w, h, mips, im->format, usage, &n_im, &n_mem, &n_view)) {
        free(new_shadow);
        return false;
    }
    if (!vk_upload_rgba8_to_img(v, n_im, w, h, mips, VK_IMAGE_LAYOUT_UNDEFINED, pixels)) {
        vkDestroyImageView(v->device, n_view, NULL);
        vkDestroyImage(v->device, n_im, NULL);
        vkFreeMemory(v->device, n_mem, NULL);
        free(new_shadow);
        return false;
    }
    if (im->owns_view && im->view)   vkDestroyImageView(v->device, im->view, NULL);
    if (im->owns_image && im->img)   vkDestroyImage(v->device, im->img, NULL);
    if (im->owns_mem && im->mem)     vkFreeMemory(v->device, im->mem, NULL);
    free(im->cpu_rgba);

    im->img        = n_im;
    im->mem        = n_mem;
    im->view       = n_view;
    im->width      = w;
    im->height     = h;
    im->mip_levels = mips;
    im->sampler    = vk_pick_image_sampler(v, im->flags, mips);
    im->cpu_rgba   = new_shadow;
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
        VkDescriptorSet sets[1u + IG_VK_FRAMES_IN_FLIGHT];
        sets[0] = im->img_ds;
        for (uint32_t fi = 0u; fi < IG_VK_FRAMES_IN_FLIGHT; fi++) {
            sets[1u + fi] = im->shader_ds[fi];
            im->shader_ds[fi] = VK_NULL_HANDLE;
        }
        vkFreeDescriptorSets(v->device, v->img_desc_pool, 1u + IG_VK_FRAMES_IN_FLIGHT, sets);
        im->img_ds = VK_NULL_HANDLE;
    }
    if (im->owns_view && im->view)   vkDestroyImageView(v->device, im->view, NULL);
    if (im->owns_image && im->img)   vkDestroyImage(v->device, im->img, NULL);
    if (im->owns_mem && im->mem)     vkFreeMemory(v->device, im->mem, NULL);
    if (im->owned_fd >= 0)           close(im->owned_fd);
    free(im->cpu_rgba);
    memset(im, 0, sizeof(*im));
    im->owned_fd = -1;
}

static bool vk_images_reupload_after_hotswap(ig_vk_t *v) {
    if (!v || !v->device || !v->images) return true;
    bool all_ok = true;
    for (uint32_t i = 0u; i < v->image_count; i++) {
        ig_vk_image_t *im = &v->images[i];
        if (!im->alive || im->external || !im->cpu_rgba || im->width == 0u || im->height == 0u) {
            continue;
        }
        uint32_t mips = vk_calc_mip_levels(v, im->width, im->height, im->format, im->flags);
        VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        if (mips > 1u) usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

        VkImage vk_im = VK_NULL_HANDLE;
        VkDeviceMemory vk_mem = VK_NULL_HANDLE;
        VkImageView vk_view = VK_NULL_HANDLE;
        if (!vk_create_img2d_mips(v, im->width, im->height, mips, im->format, usage,
                                  &vk_im, &vk_mem, &vk_view)) {
            all_ok = false;
            continue;
        }
        if (!vk_upload_rgba8_to_img(v, vk_im, im->width, im->height, mips,
                                    VK_IMAGE_LAYOUT_UNDEFINED, im->cpu_rgba)) {
            vkDestroyImageView(v->device, vk_view, NULL);
            vkDestroyImage(v->device, vk_im, NULL);
            vkFreeMemory(v->device, vk_mem, NULL);
            all_ok = false;
            continue;
        }
        im->owns_image = true;
        im->owns_view  = true;
        im->owns_mem   = true;
        im->mip_levels = mips;
        im->img        = vk_im;
        im->mem        = vk_mem;
        im->view       = vk_view;
        im->sampler    = vk_pick_image_sampler(v, im->flags, mips);
        if (!vk_image_alloc_and_write_descs(v, im)) {
            vkDestroyImageView(v->device, im->view, NULL);
            vkDestroyImage(v->device, im->img, NULL);
            vkFreeMemory(v->device, im->mem, NULL);
            im->view = VK_NULL_HANDLE;
            im->img  = VK_NULL_HANDLE;
            im->mem  = VK_NULL_HANDLE;
            all_ok = false;
        }
    }
    return all_ok;
}

#endif /* IG_VK_IMAGES_H */
