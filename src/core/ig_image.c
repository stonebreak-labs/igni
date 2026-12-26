#include "ig_internal.h"

#include <math.h>
#include <string.h>

/* ==================== Pure ISO C11 GPU Image Registry ====================
 * Zero OS, POSIX, Wayland, Vulkan, WebGPU, WebGL, or image-decoder headers.
 * Self-contained translation unit: apps that never call `ig_image_*` dead-code-strip
 * this entire subsystem to 0 bytes with 0 bytes added to hot per-node SoA slabs.
 */

typedef struct {
    bool                     alive;
    bool                     is_external;
    bool                     uploaded;
    uint16_t                 generation;
    uint32_t                 w;
    uint32_t                 h;
    uint32_t                 flags;
    uint32_t                 version;
    uint8_t                 *staging_pixels;
    size_t                   staging_cap;
    ig_external_image_desc_t ext;
    uint8_t                  pending_op; /* 0 or ig_image_sync_op_t */
} ig_image_rec_t;

typedef struct {
    ig_image_rec_t *items;
    uint32_t        count;
    uint32_t        cap;
    uint32_t        alive_count;
    uint32_t       *free_stack;
    uint32_t        free_count;
    uint32_t        free_cap;
    ig_image_t     *pending_destroys;
    uint32_t        pending_destroy_count;
    uint32_t        pending_destroy_cap;
} ig_image_reg_t;

/* ==================== Exact Aspect-Ratio Fit Math ==================== */

ig_image_fit_rect_t ig_image_compute_fit(ig_rect_t box, uint32_t img_w, uint32_t img_h,
                                          ig_image_fit_t fit) {
    ig_image_fit_rect_t out;
    out.dst_rect = box;
    out.u0 = 0.0f;
    out.v0 = 0.0f;
    out.u1 = 1.0f;
    out.v1 = 1.0f;

    if (box.w <= 1e-4f || box.h <= 1e-4f || img_w == 0u || img_h == 0u) {
        return out;
    }

    if (fit == IG_FIT_FILL) {
        return out;
    }

    float img_aspect = (float)img_w / (float)img_h;
    float box_aspect = box.w / box.h;

    if (fit == IG_FIT_CONTAIN) {
        if (img_aspect > box_aspect) {
            float dw = box.w;
            float dh = box.w / img_aspect;
            out.dst_rect.x = box.x;
            out.dst_rect.y = box.y + (box.h - dh) * 0.5f;
            out.dst_rect.w = dw;
            out.dst_rect.h = dh;
        } else {
            float dh = box.h;
            float dw = box.h * img_aspect;
            out.dst_rect.x = box.x + (box.w - dw) * 0.5f;
            out.dst_rect.y = box.y;
            out.dst_rect.w = dw;
            out.dst_rect.h = dh;
        }
        return out;
    }

    /* IG_FIT_COVER: fill entire box, centered crop in normalized UV space */
    if (img_aspect > box_aspect) {
        float vis_u = box_aspect / img_aspect;
        float pad_u = (1.0f - vis_u) * 0.5f;
        out.u0 = pad_u;
        out.u1 = 1.0f - pad_u;
    } else {
        float vis_v = img_aspect / box_aspect;
        float pad_v = (1.0f - vis_v) * 0.5f;
        out.v0 = pad_v;
        out.v1 = 1.0f - pad_v;
    }
    return out;
}

/* ==================== Internal Registry Helpers ==================== */

static ig_image_rec_t *ig_image_resolve(const ig_ctx_t *ctx, ig_image_t img, uint32_t *out_idx) {
    if (!ctx || img == IG_IMAGE_NULL || !ctx->image_reg) return NULL;
    const ig_image_reg_t *reg = (const ig_image_reg_t *)ctx->image_reg;
    uint32_t idx = ig_handle_idx(img);
    if (idx >= reg->count || !reg->items[idx].alive) return NULL;
    if (reg->items[idx].generation != ig_handle_gen(img)) return NULL;
    if (out_idx) *out_idx = idx;
    return &reg->items[idx];
}

static void ig_image_mark_all_windows_paint(ig_ctx_t *ctx) {
    if (!ctx) return;
    for (uint32_t i = 0u; i < ctx->wins.count; i++) {
        if (ctx->wins.alive[i] && !ig_node_is_null(ctx->wins.root[i])) {
            ig_node_mark_dirty(ctx, ctx->wins.root[i], IG_DIRTY_PAINT);
        }
    }
}

static void ig_image_fill_cmd_cb(const ig_ctx_t *ctx, ig_render_cmd_t *cmd,
                                 ig_rect_t box, const ig_node_content_t *cn) {
    if (!ctx || !cmd || !cn) return;
    ig_image_rec_t *rec = ig_image_resolve(ctx, cmd->asset_id, NULL);
    if (!rec) return;
    ig_image_fit_rect_t fr = ig_image_compute_fit(box, rec->w, rec->h, cn->image_fit);
    cmd->rect      = fr.dst_rect;
    cmd->img_uv[0] = fr.u0;
    cmd->img_uv[1] = fr.v0;
    cmd->img_uv[2] = fr.u1;
    cmd->img_uv[3] = fr.v1;
    cmd->img_flags = rec->flags;
    cmd->img_tex_w = rec->w;
    cmd->img_tex_h = rec->h;
}

static void ig_image_shutdown_ctx_cb(ig_ctx_t *ctx) {
    if (!ctx || !ctx->image_reg) return;
    ig_image_reg_t *reg = (ig_image_reg_t *)ctx->image_reg;
    const ig_alloc_t *a = &ctx->alloc;

    for (uint32_t i = 0u; i < reg->count; i++) {
        ig_image_rec_t *r = &reg->items[i];
        if (r->alive && ctx->has_backend && ctx->backend.image_destroy) {
            ig_image_t h = ig_handle_make(i, r->generation);
            ctx->backend.image_destroy(ctx->backend.ud, h);
        }
        ig_mem_free(a, r->staging_pixels);
        r->staging_pixels = NULL;
        r->staging_cap    = 0u;
    }

    ig_mem_free(a, reg->items);
    ig_mem_free(a, reg->free_stack);
    ig_mem_free(a, reg->pending_destroys);
    ig_mem_free(a, reg);

    ctx->image_reg      = NULL;
    ctx->image_shutdown = NULL;
    ctx->image_fill_cmd = NULL;
    if (g_ig_image_hooks_registered > 0u) {
        g_ig_image_hooks_registered--;
        if (g_ig_image_hooks_registered == 0u) {
            g_ig_image_drain_fn = NULL;
        }
    }
}

static ig_image_reg_t *ig_image_reg_ensure(ig_ctx_t *ctx) {
    if (!ctx) return NULL;
    if (ctx->image_reg) return (ig_image_reg_t *)ctx->image_reg;
    ig_image_reg_t *reg = (ig_image_reg_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_image_reg_t));
    if (!reg) return NULL;
    ctx->image_reg      = reg;
    ctx->image_shutdown = ig_image_shutdown_ctx_cb;
    ctx->image_fill_cmd = ig_image_fill_cmd_cb;
    g_ig_image_drain_fn = ig_image_drain_pending;
    g_ig_image_hooks_registered++;
    return reg;
}

static bool ig_image_alloc_slot(ig_ctx_t *ctx, ig_image_reg_t *reg, uint32_t *out_idx) {
    if (reg->free_count > 0u) {
        *out_idx = reg->free_stack[--reg->free_count];
        return true;
    }
    if (reg->count >= reg->cap) {
        uint32_t ncap = ig_next_cap_u32(reg->cap, reg->count + 1u, 16u, IG_HANDLE_MAX_SLOTS);
        if (ncap == 0u) return false;
        ig_image_rec_t *ni = (ig_image_rec_t *)ig_mem_realloc(
            &ctx->alloc, reg->items, (size_t)ncap * sizeof(ig_image_rec_t));
        if (!ni) return false;
        memset(ni + reg->cap, 0, (size_t)(ncap - reg->cap) * sizeof(ig_image_rec_t));
        reg->items = ni;
        reg->cap   = ncap;
    }
    uint32_t idx = reg->count++;
    if (reg->items[idx].generation == 0u) {
        reg->items[idx].generation = 1u;
    }
    *out_idx = idx;
    return true;
}

static void ig_image_release_slot(ig_ctx_t *ctx, ig_image_reg_t *reg, uint32_t idx) {
    ig_image_rec_t *r = &reg->items[idx];
    if (r->staging_pixels) {
        ig_mem_free(&ctx->alloc, r->staging_pixels);
        r->staging_pixels = NULL;
        r->staging_cap    = 0u;
    }
    r->alive       = false;
    r->is_external = false;
    r->uploaded    = false;
    r->pending_op  = 0u;
    r->w           = 0u;
    r->h           = 0u;
    r->flags       = 0u;
    r->generation  = ig_gen_next(r->generation);

    if (reg->free_count >= reg->free_cap) {
        uint32_t ncap = ig_next_cap_u32(reg->free_cap, reg->free_count + 1u, 16u, IG_HANDLE_MAX_SLOTS);
        if (ncap > 0u) {
            uint32_t *nf = (uint32_t *)ig_mem_realloc(
                &ctx->alloc, reg->free_stack, (size_t)ncap * sizeof(uint32_t));
            if (nf) {
                reg->free_stack = nf;
                reg->free_cap   = ncap;
            }
        }
    }
    if (reg->free_count < reg->free_cap) {
        reg->free_stack[reg->free_count++] = idx;
    }
}

static bool ig_image_stage_rgba8(ig_ctx_t *ctx, ig_image_rec_t *r, const uint8_t *pixels,
                                  uint32_t w, uint32_t h) {
    size_t nbytes = (size_t)w * (size_t)h * 4u;
    if (nbytes > r->staging_cap || !r->staging_pixels) {
        uint8_t *nb = (uint8_t *)ig_mem_realloc(&ctx->alloc, r->staging_pixels, nbytes);
        if (!nb) return false;
        r->staging_pixels = nb;
        r->staging_cap    = nbytes;
    }
    memcpy(r->staging_pixels, pixels, nbytes);
    return true;
}

static uint32_t ig_image_normalize_flags(uint32_t flags) {
    if ((flags & (IG_IMAGE_LINEAR | IG_IMAGE_NEAREST)) == 0u) {
        flags |= IG_IMAGE_LINEAR;
    }
    if ((flags & (IG_IMAGE_CLAMP | IG_IMAGE_REPEAT)) == 0u) {
        flags |= IG_IMAGE_CLAMP;
    }
    if ((flags & (IG_IMAGE_SRGB | IG_IMAGE_DATA_LINEAR)) == 0u) {
        flags |= IG_IMAGE_SRGB;
    }
    return flags;
}

static bool ig_image_valid_dims(uint32_t w, uint32_t h) {
    if (w == 0u || h == 0u || w > IG_IMAGE_MAX_DIM || h > IG_IMAGE_MAX_DIM) return false;
    uint64_t total = (uint64_t)w * (uint64_t)h * 4u;
    return total > 0u && total <= (uint64_t)UINT32_MAX;
}

/* ==================== Public Lifecycle API ==================== */

ig_image_t ig_image_create_rgba8(ig_ctx_t *ctx, const uint8_t *pixels,
                                  uint32_t w, uint32_t h, uint32_t flags) {
    if (!ctx || !pixels || !ig_image_valid_dims(w, h)) return IG_IMAGE_NULL;
    ig_image_reg_t *reg = ig_image_reg_ensure(ctx);
    if (!reg) return IG_IMAGE_NULL;

    uint32_t idx = 0u;
    if (!ig_image_alloc_slot(ctx, reg, &idx)) return IG_IMAGE_NULL;

    uint32_t norm_flags = ig_image_normalize_flags(flags);
    ig_image_rec_t *r = &reg->items[idx];
    r->alive       = true;
    r->is_external = false;
    r->uploaded    = false;
    r->w           = w;
    r->h           = h;
    r->flags       = norm_flags;
    r->version     = 1u;
    r->pending_op  = 0u;
    memset(&r->ext, 0, sizeof(r->ext));

    ig_image_t handle = ig_handle_make(idx, r->generation);

    if (ctx->has_backend && ctx->backend.image_create_rgba8) {
        if (!ctx->backend.image_create_rgba8(ctx->backend.ud, handle, pixels, w, h, norm_flags)) {
            ig_image_release_slot(ctx, reg, idx);
            return IG_IMAGE_NULL;
        }
        r->uploaded = true;
    } else {
        if (!ig_image_stage_rgba8(ctx, r, pixels, w, h)) {
            ig_image_release_slot(ctx, reg, idx);
            return IG_IMAGE_NULL;
        }
        r->pending_op = (uint8_t)IG_IMAGE_SYNC_CREATE_RGBA8;
    }

    reg->alive_count++;
    ig_image_mark_all_windows_paint(ctx);
    return handle;
}

bool ig_image_update_rgba8(ig_ctx_t *ctx, ig_image_t img,
                            const uint8_t *pixels, uint32_t w, uint32_t h) {
    if (!ctx || !pixels || !ig_image_valid_dims(w, h)) return false;
    uint32_t idx = 0u;
    ig_image_rec_t *r = ig_image_resolve(ctx, img, &idx);
    if (!r || r->is_external) return false;

    if (ctx->has_backend && ctx->backend.image_update_rgba8) {
        if (!ctx->backend.image_update_rgba8(ctx->backend.ud, img, pixels, w, h)) {
            return false;
        }
        r->uploaded = true;
    } else {
        if (!ig_image_stage_rgba8(ctx, r, pixels, w, h)) {
            return false;
        }
        if (r->pending_op != (uint8_t)IG_IMAGE_SYNC_CREATE_RGBA8) {
            r->pending_op = (uint8_t)(r->uploaded ? IG_IMAGE_SYNC_UPDATE_RGBA8
                                                  : IG_IMAGE_SYNC_CREATE_RGBA8);
        }
    }

    r->w = w;
    r->h = h;
    r->version++;
    ig_image_mark_all_windows_paint(ctx);
    return true;
}

static bool ig_external_desc_valid(const ig_external_image_desc_t *desc) {
    if (!desc || !ig_image_valid_dims(desc->width, desc->height)) return false;
    switch (desc->kind) {
        case IG_EXT_IMAGE_DMABUF:
            return desc->dmabuf_fd >= 0;
        case IG_EXT_IMAGE_VK_IMAGE:
            return (desc->vk_image != 0u) || (desc->vk_image_view != 0u);
        case IG_EXT_IMAGE_WEB_HANDLE:
            return desc->web_handle_id != 0u;
        case IG_EXT_IMAGE_NONE:
        default:
            return false;
    }
}

ig_image_t ig_image_create_external(ig_ctx_t *ctx, const ig_external_image_desc_t *desc) {
    if (!ctx || !ig_external_desc_valid(desc)) return IG_IMAGE_NULL;
    ig_image_reg_t *reg = ig_image_reg_ensure(ctx);
    if (!reg) return IG_IMAGE_NULL;

    uint32_t idx = 0u;
    if (!ig_image_alloc_slot(ctx, reg, &idx)) return IG_IMAGE_NULL;

    ig_external_image_desc_t norm = *desc;
    norm.flags = ig_image_normalize_flags(desc->flags);

    ig_image_rec_t *r = &reg->items[idx];
    r->alive       = true;
    r->is_external = true;
    r->uploaded    = false;
    r->w           = norm.width;
    r->h           = norm.height;
    r->flags       = norm.flags;
    r->version     = 1u;
    r->ext         = norm;
    r->pending_op  = 0u;

    ig_image_t handle = ig_handle_make(idx, r->generation);

    if (ctx->has_backend && ctx->backend.image_create_external) {
        if (!ctx->backend.image_create_external(ctx->backend.ud, handle, &norm)) {
            ig_image_release_slot(ctx, reg, idx);
            return IG_IMAGE_NULL;
        }
        r->uploaded = true;
    } else {
        r->pending_op = (uint8_t)IG_IMAGE_SYNC_CREATE_EXT;
    }

    reg->alive_count++;
    ig_image_mark_all_windows_paint(ctx);
    return handle;
}

void ig_image_destroy(ig_ctx_t *ctx, ig_image_t img) {
    if (!ctx || img == IG_IMAGE_NULL || !ctx->image_reg) return;
    ig_image_reg_t *reg = (ig_image_reg_t *)ctx->image_reg;
    uint32_t idx = 0u;
    ig_image_rec_t *r = ig_image_resolve(ctx, img, &idx);
    if (!r) return;

    if (ctx->has_backend && ctx->backend.image_destroy) {
        ctx->backend.image_destroy(ctx->backend.ud, img);
    } else if (r->uploaded) {
        if (reg->pending_destroy_count >= reg->pending_destroy_cap) {
            uint32_t ncap = ig_next_cap_u32(reg->pending_destroy_cap,
                                            reg->pending_destroy_count + 1u, 16u, 65536u);
            if (ncap > 0u) {
                ig_image_t *np = (ig_image_t *)ig_mem_realloc(
                    &ctx->alloc, reg->pending_destroys, (size_t)ncap * sizeof(ig_image_t));
                if (np) {
                    reg->pending_destroys    = np;
                    reg->pending_destroy_cap = ncap;
                }
            }
        }
        if (reg->pending_destroy_count < reg->pending_destroy_cap) {
            reg->pending_destroys[reg->pending_destroy_count++] = img;
        }
    }

    ig_image_release_slot(ctx, reg, idx);
    if (reg->alive_count > 0u) reg->alive_count--;
    ig_image_mark_all_windows_paint(ctx);
}

bool ig_image_is_alive(const ig_ctx_t *ctx, ig_image_t img) {
    return ig_image_resolve(ctx, img, NULL) != NULL;
}

bool ig_image_info(const ig_ctx_t *ctx, ig_image_t img, uint32_t *out_w, uint32_t *out_h) {
    ig_image_rec_t *r = ig_image_resolve(ctx, img, NULL);
    if (!r) {
        if (out_w) *out_w = 0u;
        if (out_h) *out_h = 0u;
        return false;
    }
    if (out_w) *out_w = r->w;
    if (out_h) *out_h = r->h;
    return true;
}

uint32_t ig_image_flags(const ig_ctx_t *ctx, ig_image_t img) {
    ig_image_rec_t *r = ig_image_resolve(ctx, img, NULL);
    return r ? r->flags : 0u;
}

uint32_t ig_image_version(const ig_ctx_t *ctx, ig_image_t img) {
    ig_image_rec_t *r = ig_image_resolve(ctx, img, NULL);
    return r ? r->version : 0u;
}

bool ig_image_is_external(const ig_ctx_t *ctx, ig_image_t img) {
    ig_image_rec_t *r = ig_image_resolve(ctx, img, NULL);
    return r ? r->is_external : false;
}

/* ==================== Scope-Owned Automatic Teardown ==================== */

typedef struct {
    ig_ctx_t  *ctx;
    ig_image_t img;
} ig_image_scope_box_t;

static void ig_image_scope_cleanup_cb(void *ud) {
    ig_image_scope_box_t *box = (ig_image_scope_box_t *)ud;
    if (!box || !box->ctx) return;
    ig_image_destroy(box->ctx, box->img);
}

void ig_image_own_in_scope(ig_ctx_t *ctx, ig_image_t img) {
    if (!ctx || !ig_image_is_alive(ctx, img)) return;
    ig_image_scope_box_t *box = (ig_image_scope_box_t *)ig_scope_alloc(ctx, sizeof(ig_image_scope_box_t));
    if (!box) return;
    box->ctx = ctx;
    box->img = img;
    ig_on_cleanup(ctx, ig_image_scope_cleanup_cb, box);
}

/* ==================== Node Image FX & Custom Shader Texture Binding ==================== */

void ig_node_set_image_fx(ig_ctx_t *ctx, ig_node_t node,
                           float blur_px, float saturation, ig_rgba_t tint) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    c->image_blur_px    = blur_px > 0.0f ? blur_px : 0.0f;
    c->image_saturation = ig_clampf(saturation, 0.0f, 3.0f);
    c->image_has_sat    = true;
    if (tint.a > 0.0f || tint.r > 0.0f || tint.g > 0.0f || tint.b > 0.0f) {
        c->image_tint = tint;
    }
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

void ig_shader_canvas_set_image(ig_ctx_t *ctx, ig_node_t node, ig_image_t img) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    c->image_id = img;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

/* ==================== Deferred-Sync Queue Drain (WASM / Custom Backends) ==================== */

uint32_t ig_image_drain_pending(ig_ctx_t *ctx, ig_image_sync_cb_t cb, void *ud) {
    if (!ctx || !ctx->image_reg) return 0u;
    ig_image_reg_t *reg = (ig_image_reg_t *)ctx->image_reg;
    uint32_t drained = 0u;

    /* 1. Drain pending destroys first so recycled slot IDs never collide on the GPU */
    for (uint32_t i = 0u; i < reg->pending_destroy_count; i++) {
        ig_image_sync_rec_t rec;
        memset(&rec, 0, sizeof(rec));
        rec.op  = IG_IMAGE_SYNC_DESTROY;
        rec.img = reg->pending_destroys[i];
        if (cb) cb(&rec, ud);
        drained++;
    }
    reg->pending_destroy_count = 0u;

    /* 2. Drain pending creates / updates and free temporary CPU staging memory immediately */
    for (uint32_t i = 0u; i < reg->count; i++) {
        ig_image_rec_t *r = &reg->items[i];
        if (!r->alive || r->pending_op == 0u) continue;

        ig_image_sync_rec_t rec;
        memset(&rec, 0, sizeof(rec));
        rec.op     = (ig_image_sync_op_t)r->pending_op;
        rec.img    = ig_handle_make(i, r->generation);
        rec.w      = r->w;
        rec.h      = r->h;
        rec.flags  = r->flags;
        rec.pixels = r->staging_pixels;
        rec.ext    = r->ext;

        if (cb) cb(&rec, ud);

        if (r->staging_pixels) {
            ig_mem_free(&ctx->alloc, r->staging_pixels);
            r->staging_pixels = NULL;
            r->staging_cap    = 0u;
        }
        r->uploaded   = true;
        r->pending_op = 0u;
        drained++;
    }
    return drained;
}
