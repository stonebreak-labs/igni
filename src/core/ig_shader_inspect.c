#include "ig_internal.h"

#include <string.h>

/* ==================== Shader Introspection, Dual-Texture & Cancellation ==================== */

void ig_shader_unregister(ig_ctx_t *ctx, ig_shader_t sh) {
    uint32_t idx = 0u;
    if (!ig_shader_resolve_(ctx, sh, &idx)) return;
    ig_shaders_pool_t *p = &ctx->shaders;
    ig_shader_rec_t *r = &p->items[idx];
    ig_shader_rec_free_payload_(&ctx->alloc, r);
    r->alive      = false;
    r->generation = ig_gen_next(r->generation);
    if (p->alive_count > 0u) p->alive_count--;

    if (p->free_count >= p->free_cap) {
        uint32_t ncap = p->free_cap ? (p->free_cap * 2u) : 16u;
        uint32_t *nf = (uint32_t *)ig_mem_realloc(
            &ctx->alloc, p->free_stack, (size_t)ncap * sizeof(uint32_t));
        if (nf) { p->free_stack = nf; p->free_cap = ncap; }
    }
    if (p->free_count < p->free_cap) p->free_stack[p->free_count++] = idx;
}

bool ig_shader_is_alive(const ig_ctx_t *ctx, ig_shader_t sh) {
    return ig_shader_resolve_(ctx, sh, NULL);
}

ig_shader_t ig_shader_find(const ig_ctx_t *ctx, const char *name) {
    if (!ctx || !name || name[0] == '\0') return IG_SHADER_NULL;
    for (uint32_t i = 0u; i < ctx->shaders.count; i++) {
        const ig_shader_rec_t *r = &ctx->shaders.items[i];
        if (r->alive && r->name && strcmp(r->name, name) == 0) {
            ig_shader_t h = { ig_handle_make(i, r->generation) };
            return h;
        }
    }
    return IG_SHADER_NULL;
}

uint32_t ig_shader_count(const ig_ctx_t *ctx) {
    if (!ctx) return 0u;
    return ctx->shaders.alive_count;
}

bool ig_shader_get_info(const ig_ctx_t *ctx, uint32_t alive_idx, ig_shader_info_t *out) {
    if (!ctx || !out) return false;
    memset(out, 0, sizeof(*out));
    uint32_t seen = 0u;
    uint32_t slot = IG_INVALID_IDX;
    for (uint32_t i = 0u; i < ctx->shaders.count; i++) {
        if (!ctx->shaders.items[i].alive) continue;
        if (seen == alive_idx) {
            slot = i;
            break;
        }
        seen++;
    }
    if (slot == IG_INVALID_IDX) return false;

    const ig_shader_rec_t *r = &ctx->shaders.items[slot];
    ig_shader_t h = { ig_handle_make(slot, r->generation) };
    out->handle        = h;
    out->id            = h.raw;
    out->version       = r->version;
    out->name          = r->name ? r->name : "";
    out->source_path   = r->source_path;
    out->glsl450_src   = r->glsl450_src;
    out->has_spirv     = (r->spirv_words != NULL && r->spirv_word_count > 0u);
    out->has_wgsl      = (r->wgsl_src != NULL && r->wgsl_src[0] != '\0');
    out->has_webgl2    = (r->glsl_es300_src != NULL && r->glsl_es300_src[0] != '\0');
    out->compile_ok    = r->compile_ok;
    out->last_error    = r->last_error;
    out->primary_node  = IG_NODE_NULL;
    out->drs_scale     = ig_shader_render_scale(ctx);
    out->drs_enabled   = ctx->drs_enabled;
    out->frame_time_us = r->frame_time_us;
    if (out->frame_time_us == 0u && ctx->drs_ema_ms > 0.0f) {
        out->frame_time_us = (uint32_t)(ctx->drs_ema_ms * 1000.0f + 0.5f);
    }

    for (uint32_t ni = 0u; ni < ctx->nodes.count; ni++) {
        if (!ctx->nodes.alive[ni] || ctx->nodes.kind[ni] != (uint8_t)IG_NODE_SHADER) continue;
        const ig_node_content_t *cn = ig_node_content_ro(ctx, ni);
        if (!cn || cn->shader.raw != h.raw) continue;
        out->node_count++;
        if (ig_node_is_null(out->primary_node)) {
            out->primary_node = ig_node_from_idx(ctx, ni);
            if (cn->shader_params && cn->shader_param_count > 0u) {
                uint32_t pc = cn->shader_param_count;
                if (pc > IG_SHADER_MAX_PARAMS) pc = IG_SHADER_MAX_PARAMS;
                out->param_count = pc;
                memcpy(out->params, cn->shader_params, (size_t)pc * sizeof(float));
            }
        }
    }
    return true;
}

void ig_shader_set_source_path(ig_ctx_t *ctx, ig_shader_t sh, const char *path) {
    uint32_t idx = 0u;
    if (!ig_shader_resolve_(ctx, sh, &idx)) return;
    ig_shader_rec_t *r = &ctx->shaders.items[idx];
    if (!path || !path[0]) {
        r->source_path[0] = '\0';
        return;
    }
    size_t len = strlen(path);
    if (len >= sizeof(r->source_path)) len = sizeof(r->source_path) - 1u;
    memcpy(r->source_path, path, len);
    r->source_path[len] = '\0';
}

void ig_shader_set_status(ig_ctx_t *ctx, ig_shader_t sh, bool ok, const char *err_msg) {
    uint32_t idx = 0u;
    if (!ig_shader_resolve_(ctx, sh, &idx)) return;
    ig_shader_rec_t *r = &ctx->shaders.items[idx];
    r->compile_ok = ok;
    if (ok || !err_msg || !err_msg[0]) {
        r->last_error[0] = '\0';
        return;
    }
    size_t len = strlen(err_msg);
    if (len >= sizeof(r->last_error)) len = sizeof(r->last_error) - 1u;
    memcpy(r->last_error, err_msg, len);
    r->last_error[len] = '\0';
}

void ig_shader_set_frame_time_us(ig_ctx_t *ctx, ig_shader_t sh, uint32_t frame_time_us) {
    uint32_t idx = 0u;
    if (!ig_shader_resolve_(ctx, sh, &idx)) return;
    ctx->shaders.items[idx].frame_time_us = frame_time_us;
}

void ig_shader_canvas_set_shader(ig_ctx_t *ctx, ig_node_t node, ig_shader_t shader) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    c->shader = shader;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

void ig_shader_canvas_set_image_b(ig_ctx_t *ctx, ig_node_t node, ig_image_t img) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    if (c->image_b_id == img) return;
    c->image_b_id = img;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

void ig_shader_canvas_bind_image(ig_ctx_t *ctx, ig_node_t node, ig_sig_t image_sig) {
    ig_shader_canvas_bind_imgs_(ctx, node, image_sig, IG_SIG_NULL);
}

void ig_shader_canvas_bind_image_b(ig_ctx_t *ctx, ig_node_t node, ig_sig_t image_b_sig) {
    ig_shader_canvas_bind_imgs_(ctx, node, IG_SIG_NULL, image_b_sig);
}

void ig_frame_sub_cancel(ig_ctx_t *ctx, ig_frame_sub_t sub) {
    uint32_t idx = 0u;
    if (!ig_frame_sub_resolve_(ctx, sub, &idx)) return;
    ig_frame_sub_release_idx_(ctx, idx);
}
