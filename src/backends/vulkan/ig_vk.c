#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include "ig_vk.h"
#include "../../core/ig_shader.h"

extern uint32_t g_ig_image_hooks_registered;
extern uint32_t g_ig_shader_hooks_registered;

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
#include "shaders/ui_sdf_nodual.frag.spv.h"
#include "shaders/ui_vector.vert.spv.h"
#include "shaders/ui_vector.frag.spv.h"
#include "shaders/ui_blur.vert.spv.h"
#include "shaders/ui_blur.frag.spv.h"
#include "shaders/ui_shader.vert.spv.h"

#include "ig_vk_helpers.h"
#include "ig_vk_device.h"
#include "ig_vk_surface.h"
#include "ig_vk_images.h"
#include "ig_vk_hotswap.h"
#include "ig_vk_text.h"
#include "ig_vk_flatten.h"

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
    png_set_compression_level(png, 1);
    png_set_filter(png, 0, PNG_FILTER_SUB);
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

static VkResult vk_wait_other_frame_fences(ig_vk_t *v, uint32_t fi, uint64_t timeout_ns) {
    VkFence others[IG_VK_FRAMES_IN_FLIGHT];
    uint32_t n = 0u;
    for (uint32_t k = 0u; k < IG_VK_FRAMES_IN_FLIGHT; k++) {
        if (k != fi && v->fences[k] != VK_NULL_HANDLE) {
            others[n++] = v->fences[k];
        }
    }
    if (n == 0u) return VK_SUCCESS;
    return vkWaitForFences(v->device, n, others, VK_TRUE, timeout_ns);
}

static void vk_upload_text_atlases(ig_vk_t *v, VkCommandBuffer cmd, uint32_t fi,
                                   bool headless, uint64_t wait_ns) {
    /* Upload dirty R8 glyph atlas rows if needed (sync all other in-flight slots before writing shared staging buf) */
    if (v->text_atlas && (!v->atlas_inited || v->text_atlas->dirty)) {
        VkResult ofr = vk_wait_other_frame_fences(v, fi, headless ? UINT64_MAX : wait_ns);
        if (ofr == VK_SUCCESS || !v->atlas_inited) {
            if (ofr != VK_SUCCESS) {
                (void)vk_wait_other_frame_fences(v, fi, UINT64_C(500000000));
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
        VkResult ofr = vk_wait_other_frame_fences(v, fi, headless ? UINT64_MAX : wait_ns);
        if (ofr == VK_SUCCESS || !v->color_atlas_inited) {
            if (ofr != VK_SUCCESS) {
                (void)vk_wait_other_frame_fences(v, fi, UINT64_C(500000000));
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
}

static void vk_record_drs_shader_pass(ig_vk_t *v, VkCommandBuffer cmd, ig_vk_surf_t *s,
                                      uint32_t fi, const ig_vk_op_t *op) {
    uint32_t dyn_off = op->first * v->shader_ubo_stride;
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
}

static void vk_record_scene_ops(ig_vk_t *v, VkCommandBuffer cmd, ig_vk_surf_t *s, uint32_t fi,
                                const VkViewport *vp, const VkRect2D *sc,
                                const ig_vk_sdf_pc_t *sdf_pc, int32_t pre_drs_idx, uint32_t rem_splits) {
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
                .renderArea = *sc,
            };
            vkCmdBeginRenderPass(cmd, &lrp, VK_SUBPASS_CONTENTS_INLINE);
            vkCmdSetViewport(cmd, 0u, 1u, vp);
            vkCmdSetScissor(cmd, 0u, 1u, sc);
        } else if (op->kind == IG_VK_OP_QUADS) {
            VkDescriptorSet sets[2] = { s->sdf_ds[fi], v->color_atlas_ds ? v->color_atlas_ds : v->white_img_ds };
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->sdf_pipe);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->sdf_pl, 0u, 2u, sets, 0u, NULL);
            vkCmdPushConstants(cmd, v->sdf_pl, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0u, sizeof(*sdf_pc), sdf_pc);
            vkCmdDraw(cmd, 6u, op->count, 0u, op->first);
        } else if (g_ig_image_hooks_registered && op->kind == IG_VK_OP_IMAGE) {
            ig_vk_image_t *im = vk_find_image(v, op->image_id);
            VkDescriptorSet sets[2] = { s->sdf_ds[fi], (im && im->img_ds) ? im->img_ds : v->white_img_ds };
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->sdf_pipe);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->sdf_pl, 0u, 2u, sets, 0u, NULL);
            vkCmdPushConstants(cmd, v->sdf_pl, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0u, sizeof(*sdf_pc), sdf_pc);
            vkCmdDraw(cmd, 6u, op->count, 0u, op->first);
        } else if (op->kind == IG_VK_OP_VECTOR) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->vec_pipe);
            vkCmdBindVertexBuffers(cmd, 0u, 1u, &v->vec_vtx_buf[fi], &vb_off);
            vkCmdBindIndexBuffer(cmd, v->vec_idx_buf[fi], 0u, VK_INDEX_TYPE_UINT32);
            vkCmdPushConstants(cmd, v->vec_pl, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0u, sizeof(op->vec_pc), &op->vec_pc);
            vkCmdDrawIndexed(cmd, op->count, 1u, op->first, 0, 0u);
        } else if (g_ig_shader_hooks_registered && op->kind == IG_VK_OP_SHADER && op->shader_pipe != VK_NULL_HANDLE) {
            uint32_t dyn_off = op->first * v->shader_ubo_stride;
            if (op->drs_w > 0u && op->drs_h > 0u) {
                if ((int32_t)i != pre_drs_idx) {
                    /* Render custom shader into pooled 1x RGBA16F DRS target, then bilinear-composite in linear light */
                    vkCmdEndRenderPass(cmd);
                    vk_record_drs_shader_pass(v, cmd, s, fi, op);
                    if (rem_splits > 0u) rem_splits--;
                    VkRenderPassBeginInfo lrp = {
                        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
                        .renderPass = (rem_splits == 0u) ? v->rp_scene_load_final : v->rp_scene_load,
                        .framebuffer = s->scene_fb,
                        .renderArea = *sc,
                    };
                    vkCmdBeginRenderPass(cmd, &lrp, VK_SUBPASS_CONTENTS_INLINE);
                    vkCmdSetViewport(cmd, 0u, 1u, vp);
                    vkCmdSetScissor(cmd, 0u, 1u, sc);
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
}

static void vk_record_present_and_readback_copy(ig_vk_t *v, VkCommandBuffer cmd, ig_vk_surf_t *s,
                                                uint32_t swap_idx, const VkViewport *vp, const VkRect2D *sc,
                                                bool want_readback, bool *out_want_live_readback) {
    /* Transition linear scene -> SHADER_READ_ONLY for single Present OETF + Blue-Noise Dither pass */
    vk_barrier_img(cmd, s->scene_img,
                   VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                   VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);

    VkRenderPassBeginInfo prp = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
        .renderPass = s->headless ? v->rp_present_off : v->rp_present_swap,
        .framebuffer = s->headless ? s->off_fb : s->swap_fbs[swap_idx],
        .renderArea = *sc,
    };
    vkCmdBeginRenderPass(cmd, &prp, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdSetViewport(cmd, 0u, 1u, vp);
    vkCmdSetScissor(cmd, 0u, 1u, sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                      s->headless ? v->present_off_pipe : v->present_swap_pipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v->blur_pl, 0u, 1u, &s->blur_scene_ds, 0u, NULL);
    ig_vk_blur_pc_t ppc = { { 1.0f / (float)s->width, 1.0f / (float)s->height }, 1.0f, 2 };
    vkCmdPushConstants(cmd, v->blur_pl, VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(ppc), &ppc);
    vkCmdDraw(cmd, 3u, 1u, 0u, 0u);
    vkCmdEndRenderPass(cmd);

    bool want_live_readback = (!s->headless && want_readback && s->swap_transfer_src);
    if (want_live_readback && !s->readback_buf) {
        VkDeviceSize rsz = (VkDeviceSize)s->width * (VkDeviceSize)s->height * 4u;
        if (!vk_create_readback_buf(v, rsz, &s->readback_buf, &s->readback_mem)) {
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
    *out_want_live_readback = want_live_readback;
}

static bool vk_submit_and_readback_live(ig_vk_t *v, ig_vk_surf_t *s, uint32_t fi, uint32_t swap_idx,
                                        VkCommandBuffer cmd, VkFence fence,
                                        VkSemaphore sem_av, VkSemaphore sem_dn,
                                        bool want_readback, bool want_live_readback,
                                        const char *headless_png_out, uint8_t *out_rgba8_or_null) {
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
                    const uint32_t *src32 = (const uint32_t *)mapped;
                    uint32_t *dst32 = (uint32_t *)dst;
                    for (size_t i = 0u; i < npx; i++) {
                        uint32_t px = src32[i];
                        dst32[i] = (px & 0xFF00FF00u) |
                                   ((px & 0x00FF0000u) >> 16) |
                                   ((px & 0x000000FFu) << 16);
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
    uint8_t eff_subpixel = 0u;
    if (!s->transparent && v->has_dual_src_blend) {
        if (plan->subpixel_policy == (uint8_t)IG_SUBPIXEL_RGB) {
            eff_subpixel = 1u;
        } else if (plan->subpixel_policy == (uint8_t)IG_SUBPIXEL_BGR) {
            eff_subpixel = 2u;
        } else if (plan->subpixel_policy == (uint8_t)IG_SUBPIXEL_AUTO) {
            eff_subpixel = (dpi_scale < 1.95f) ? s->output_subpixel : 0u;
        }
    }

    uint32_t atlas_gen = v->text_atlas ? v->text_atlas->reset_gen : 0u;
    uint32_t color_gen = v->text_atlas ? v->text_atlas->color_reset_gen : 0u;
    vk_flatten_render_plan(v, plan, s->width, s->height, dpi_scale, is_dark, eff_subpixel);
    if (v->text_atlas &&
        (v->text_atlas->reset_gen != atlas_gen || v->text_atlas->color_reset_gen != color_gen)) {
        vk_flatten_render_plan(v, plan, s->width, s->height, dpi_scale, is_dark, eff_subpixel);
    }

    /* Pre-compile/lookup ALL custom shader pipelines BEFORE command buffer recording / render pass */
    if (g_ig_shader_hooks_registered && v->shader_draw_count > 0u && plan->source_ctx) {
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

    vk_upload_text_atlases(v, cmd, fi, s->headless, wait_ns);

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
        } else if (g_ig_shader_hooks_registered && v->ops[i].kind == IG_VK_OP_SHADER &&
                   v->ops[i].shader_pipe != VK_NULL_HANDLE &&
                   v->ops[i].drs_w > 0u && v->ops[i].drs_h > 0u) {
            if (pre_drs_idx < 0) pre_drs_idx = (int32_t)i;
            else rem_splits++;
        }
    }

    if (pre_drs_idx >= 0) {
        vk_record_drs_shader_pass(v, cmd, s, fi, &v->ops[pre_drs_idx]);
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
    vk_record_scene_ops(v, cmd, s, fi, &vp, &sc, &sdf_pc, pre_drs_idx, rem_splits);
    vkCmdEndRenderPass(cmd);

    bool want_readback = (headless_png_out != NULL || out_rgba8_or_null != NULL);
    bool want_live_readback = false;
    vk_record_present_and_readback_copy(v, cmd, s, swap_idx, &vp, &sc, want_readback, &want_live_readback);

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

    return vk_submit_and_readback_live(v, s, fi, swap_idx, cmd, fence, sem_av, sem_dn,
                                       want_readback, want_live_readback,
                                       headless_png_out, out_rgba8_or_null);
}
