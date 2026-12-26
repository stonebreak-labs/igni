#include "ig_internal.h"

#include <math.h>
#include <string.h>

/* ==================== Context Lifecycle ==================== */

bool ig_ctx_has_shaders(const ig_ctx_t *ctx) {
    return g_ig_shader_hooks_registered != 0u && ctx != NULL && ctx->shaders.alive_count > 0u;
}

void ig_shader_init_ctx(ig_ctx_t *ctx) {
    if (!ctx) return;
    memset(&ctx->shaders, 0, sizeof(ctx->shaders));
    memset(&ctx->frame_subs, 0, sizeof(ctx->frame_subs));
    ctx->shader_render_scale = 1.0f;
    ctx->drs_enabled         = false;
    ctx->drs_target_ms       = 1000.0f / 60.0f;
    ctx->drs_min_scale       = 0.50f;
    ctx->drs_ema_ms          = 0.0f;
    ctx->drs_slow_streak     = 0u;
    ctx->drs_fast_streak     = 0u;
}

void ig_shader_rec_free_payload_(const ig_alloc_t *a, ig_shader_rec_t *r) {
    if (!r) return;
    ig_mem_free(a, r->name);
    ig_mem_free(a, r->spirv_words);
    ig_mem_free(a, r->wgsl_src);
    ig_mem_free(a, r->glsl_es300_src);
    ig_mem_free(a, r->glsl450_src);
    r->name             = NULL;
    r->spirv_words      = NULL;
    r->spirv_word_count = 0u;
    r->wgsl_src         = NULL;
    r->glsl_es300_src   = NULL;
    r->glsl450_src      = NULL;
    r->spv_z_hash       = 0u;
    r->spv_z_size       = 0u;
    r->wgsl_z_hash      = 0u;
    r->wgsl_z_size      = 0u;
    r->webgl2_z_hash    = 0u;
    r->webgl2_z_size    = 0u;
    memset(&r->desc, 0, sizeof(r->desc));
}

#define IG_SH_MAX_RAW_BYTES (8u * 1024u * 1024u)

ig_inflate_raw_fn_t g_ig_shader_inflate_fn = NULL;

static bool ig_shader_inflate_(const uint8_t *src, size_t src_len,
                               uint8_t *dst, size_t dst_cap, size_t *out_len) {
#ifdef __wasm__
    return g_ig_shader_inflate_fn ? g_ig_shader_inflate_fn(src, src_len, dst, dst_cap, out_len) : false;
#else
    return ig_inflate_raw(src, src_len, dst, dst_cap, out_len);
#endif
}

static uint64_t ig_sh_fnv1a(const uint8_t *data, size_t len) {
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0u; i < len; i++) {
        h ^= (uint64_t)data[i];
        h *= 1099511628211ULL;
    }
    return h;
}

void ig_shader_shutdown_ctx(ig_ctx_t *ctx) {
    if (!ctx) return;
    const ig_alloc_t *a = &ctx->alloc;
    for (uint32_t i = 0u; i < ctx->shaders.count; i++) {
        ig_shader_rec_free_payload_(a, &ctx->shaders.items[i]);
    }
    ig_mem_free(a, ctx->shaders.items);
    ig_mem_free(a, ctx->shaders.free_stack);
    memset(&ctx->shaders, 0, sizeof(ctx->shaders));

    ig_mem_free(a, ctx->frame_subs.items);
    ig_mem_free(a, ctx->frame_subs.free_stack);
    memset(&ctx->frame_subs, 0, sizeof(ctx->frame_subs));
}

/* ==================== Shader Registry ==================== */

bool ig_shader_resolve_(const ig_ctx_t *ctx, ig_shader_t sh, uint32_t *out_idx) {
    if (!g_ig_shader_hooks_registered || !ctx || sh.raw == 0u) return false;
    uint32_t idx = ig_handle_idx(sh.raw);
    if (idx >= ctx->shaders.count) return false;
    const ig_shader_rec_t *r = &ctx->shaders.items[idx];
    if (!r->alive || r->generation != ig_handle_gen(sh.raw)) return false;
    if (out_idx) *out_idx = idx;
    return true;
}

static bool ig_shader_store_desc(const ig_alloc_t *a, ig_shader_rec_t *r,
                                  const ig_shader_desc_t *desc) {
    char *nname = desc->name ? ig_strdup_alloc(a, desc->name) : NULL;
    if (desc->name && !nname) return false;

    uint32_t *nspv = NULL;
    uint32_t  nspv_words = 0u;
    uint64_t  spv_zh = 0u;
    uint32_t  spv_zs = 0u;

#ifndef __wasm__
    if (desc->spirv_words && desc->spirv_word_count > 0u) {
        size_t bytes = (size_t)desc->spirv_word_count * sizeof(uint32_t);
        nspv = (uint32_t *)ig_mem_realloc(a, NULL, bytes);
        if (!nspv) {
            ig_mem_free(a, nname);
            return false;
        }
        memcpy(nspv, desc->spirv_words, bytes);
        nspv_words = desc->spirv_word_count;
    } else if (desc->spv_deflate && desc->spv_deflate_size > 0u &&
               desc->spv_raw_size > 0u && (desc->spv_raw_size & 3u) == 0u &&
               desc->spv_raw_size <= IG_SH_MAX_RAW_BYTES) {
        uint8_t *tmp = (uint8_t *)ig_mem_realloc(a, NULL, (size_t)desc->spv_raw_size);
        if (!tmp) {
            ig_mem_free(a, nname);
            return false;
        }
        size_t inf_len = 0u;
        bool ok = ig_shader_inflate_(desc->spv_deflate, desc->spv_deflate_size,
                                     tmp, desc->spv_raw_size, &inf_len) &&
                  inf_len == (size_t)desc->spv_raw_size;
        if (!ok) {
            ig_mem_free(a, tmp);
            ig_mem_free(a, nname);
            return false;
        }
        nspv_words = desc->spv_raw_size / 4u;
        nspv = (uint32_t *)ig_mem_realloc(a, NULL, (size_t)desc->spv_raw_size);
        if (!nspv) {
            ig_mem_free(a, tmp);
            ig_mem_free(a, nname);
            return false;
        }
        for (uint32_t wi = 0u; wi < nspv_words; wi++) {
            const uint8_t *p = tmp + (size_t)wi * 4u;
            nspv[wi] = (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
                       ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
        }
        ig_mem_free(a, tmp);
        spv_zh = ig_sh_fnv1a(desc->spv_deflate, desc->spv_deflate_size);
        spv_zs = desc->spv_deflate_size;
    }
#endif

    char    *nwgsl   = NULL;
    uint64_t wgsl_zh = 0u;
    uint32_t wgsl_zs = 0u;
    if (desc->wgsl_src) {
        nwgsl = ig_strdup_alloc(a, desc->wgsl_src);
        if (!nwgsl) {
            ig_mem_free(a, nname);
            ig_mem_free(a, nspv);
            return false;
        }
    } else if (desc->wgsl_deflate && desc->wgsl_deflate_size > 0u &&
               desc->wgsl_raw_size > 0u && desc->wgsl_raw_size <= IG_SH_MAX_RAW_BYTES) {
        nwgsl = (char *)ig_mem_realloc(a, NULL, (size_t)desc->wgsl_raw_size + 1u);
        if (!nwgsl) {
            ig_mem_free(a, nname);
            ig_mem_free(a, nspv);
            return false;
        }
        size_t inf_len = 0u;
        bool ok = ig_shader_inflate_(desc->wgsl_deflate, desc->wgsl_deflate_size,
                                     (uint8_t *)nwgsl, desc->wgsl_raw_size, &inf_len) &&
                  inf_len == (size_t)desc->wgsl_raw_size;
        if (!ok) {
            ig_mem_free(a, nwgsl);
            ig_mem_free(a, nname);
            ig_mem_free(a, nspv);
            return false;
        }
        nwgsl[desc->wgsl_raw_size] = '\0';
        wgsl_zh = ig_sh_fnv1a(desc->wgsl_deflate, desc->wgsl_deflate_size);
        wgsl_zs = desc->wgsl_deflate_size;
    }

    char    *nglsl     = NULL;
    uint64_t webgl2_zh = 0u;
    uint32_t webgl2_zs = 0u;
    if (desc->glsl_es300_src) {
        nglsl = ig_strdup_alloc(a, desc->glsl_es300_src);
        if (!nglsl) {
            ig_mem_free(a, nname);
            ig_mem_free(a, nspv);
            ig_mem_free(a, nwgsl);
            return false;
        }
    } else if (desc->webgl2_deflate && desc->webgl2_deflate_size > 0u &&
               desc->webgl2_raw_size > 0u && desc->webgl2_raw_size <= IG_SH_MAX_RAW_BYTES) {
        nglsl = (char *)ig_mem_realloc(a, NULL, (size_t)desc->webgl2_raw_size + 1u);
        if (!nglsl) {
            ig_mem_free(a, nname);
            ig_mem_free(a, nspv);
            ig_mem_free(a, nwgsl);
            return false;
        }
        size_t inf_len = 0u;
        bool ok = ig_shader_inflate_(desc->webgl2_deflate, desc->webgl2_deflate_size,
                                     (uint8_t *)nglsl, desc->webgl2_raw_size, &inf_len) &&
                  inf_len == (size_t)desc->webgl2_raw_size;
        if (!ok) {
            ig_mem_free(a, nglsl);
            ig_mem_free(a, nname);
            ig_mem_free(a, nspv);
            ig_mem_free(a, nwgsl);
            return false;
        }
        nglsl[desc->webgl2_raw_size] = '\0';
        webgl2_zh = ig_sh_fnv1a(desc->webgl2_deflate, desc->webgl2_deflate_size);
        webgl2_zs = desc->webgl2_deflate_size;
    }

    char *nglsl450 = NULL;
    if (desc->glsl450_src) {
        nglsl450 = ig_strdup_alloc(a, desc->glsl450_src);
        if (!nglsl450) {
            ig_mem_free(a, nname);
            ig_mem_free(a, nspv);
            ig_mem_free(a, nwgsl);
            ig_mem_free(a, nglsl);
            return false;
        }
    }

    ig_shader_rec_free_payload_(a, r);
    r->name                  = nname;
    r->spirv_words           = nspv;
    r->spirv_word_count      = nspv ? nspv_words : 0u;
    r->wgsl_src              = nwgsl;
    r->glsl_es300_src        = nglsl;
    r->glsl450_src           = nglsl450;
    r->spv_z_hash            = spv_zh;
    r->spv_z_size            = spv_zs;
    r->wgsl_z_hash           = wgsl_zh;
    r->wgsl_z_size           = wgsl_zs;
    r->webgl2_z_hash         = webgl2_zh;
    r->webgl2_z_size         = webgl2_zs;
    r->desc.name             = r->name;
    r->desc.spirv_words      = r->spirv_words;
    r->desc.spirv_word_count = r->spirv_word_count;
    r->desc.wgsl_src         = r->wgsl_src;
    r->desc.glsl_es300_src   = r->glsl_es300_src;
    r->desc.glsl450_src      = r->glsl450_src;
    return true;
}

static bool ig_shader_desc_eq(const ig_shader_rec_t *r, const ig_shader_desc_t *desc) {
#ifndef __wasm__
    if (desc->spirv_words && desc->spirv_word_count > 0u) {
        if (r->spirv_word_count != desc->spirv_word_count) return false;
        if (memcmp(r->spirv_words, desc->spirv_words, (size_t)r->spirv_word_count * sizeof(uint32_t)) != 0) {
            return false;
        }
    } else if (desc->spv_deflate && desc->spv_deflate_size > 0u) {
        if (r->spv_z_size != desc->spv_deflate_size ||
            r->spirv_word_count * 4u != desc->spv_raw_size ||
            r->spv_z_hash != ig_sh_fnv1a(desc->spv_deflate, desc->spv_deflate_size)) {
            return false;
        }
    } else {
        if (r->spirv_word_count != 0u) return false;
    }
#endif

    if (desc->wgsl_src) {
        const char *w0 = r->wgsl_src ? r->wgsl_src : "";
        if (strcmp(w0, desc->wgsl_src) != 0) return false;
    } else if (desc->wgsl_deflate && desc->wgsl_deflate_size > 0u) {
        if (r->wgsl_z_size != desc->wgsl_deflate_size ||
            !r->wgsl_src || strlen(r->wgsl_src) != desc->wgsl_raw_size ||
            r->wgsl_z_hash != ig_sh_fnv1a(desc->wgsl_deflate, desc->wgsl_deflate_size)) {
            return false;
        }
    } else {
        if (r->wgsl_src && r->wgsl_src[0] != '\0') return false;
    }

    if (desc->glsl_es300_src) {
        const char *g0 = r->glsl_es300_src ? r->glsl_es300_src : "";
        if (strcmp(g0, desc->glsl_es300_src) != 0) return false;
    } else if (desc->webgl2_deflate && desc->webgl2_deflate_size > 0u) {
        if (r->webgl2_z_size != desc->webgl2_deflate_size ||
            !r->glsl_es300_src || strlen(r->glsl_es300_src) != desc->webgl2_raw_size ||
            r->webgl2_z_hash != ig_sh_fnv1a(desc->webgl2_deflate, desc->webgl2_deflate_size)) {
            return false;
        }
    } else {
        if (r->glsl_es300_src && r->glsl_es300_src[0] != '\0') return false;
    }

    if (desc->glsl450_src) {
        const char *s0 = r->glsl450_src ? r->glsl450_src : "";
        if (strcmp(s0, desc->glsl450_src) != 0) return false;
    } else {
        if (r->glsl450_src && r->glsl450_src[0] != '\0') return false;
    }

    return true;
}

ig_shader_t ig_shader_register(ig_ctx_t *ctx, const ig_shader_desc_t *desc) {
    if (!ctx || !desc) return IG_SHADER_NULL;

    /* Deduplicate by name so hot-reload / route remounts never leak pipelines. */
    if (desc->name && desc->name[0] != '\0') {
        for (uint32_t i = 0u; i < ctx->shaders.count; i++) {
            ig_shader_rec_t *r = &ctx->shaders.items[i];
            if (!r->alive || !r->name) continue;
            if (strcmp(r->name, desc->name) == 0) {
                if (!ig_shader_desc_eq(r, desc)) {
                    if (ig_shader_store_desc(&ctx->alloc, r, desc)) {
                        r->version++;
                    }
                }
                ig_shader_t h = { ig_handle_make(i, r->generation) };
                return h;
            }
        }
    }

    ig_shaders_pool_t *p = &ctx->shaders;
    uint32_t idx = 0u;
    if (p->free_count > 0u) {
        idx = p->free_stack[--p->free_count];
    } else {
        if (p->count >= p->cap) {
            uint32_t ncap = p->cap ? (p->cap * 2u) : 16u;
            if (ncap > IG_HANDLE_MAX_SLOTS) return IG_SHADER_NULL;
            ig_shader_rec_t *ni = (ig_shader_rec_t *)ig_mem_realloc(
                &ctx->alloc, p->items, (size_t)ncap * sizeof(ig_shader_rec_t));
            if (!ni) return IG_SHADER_NULL;
            memset(ni + p->cap, 0, (size_t)(ncap - p->cap) * sizeof(ig_shader_rec_t));
            for (uint32_t k = p->cap; k < ncap; k++) ni[k].generation = 1u;
            p->items = ni;
            p->cap   = ncap;
        }
        idx = p->count++;
    }

    ig_shader_rec_t *r = &p->items[idx];
    uint16_t gen = r->generation ? r->generation : 1u;
    uint32_t ver = r->version + 1u;
    memset(r, 0, sizeof(*r));
    r->generation = gen;
    r->version    = ver ? ver : 1u;
    if (!ig_shader_store_desc(&ctx->alloc, r, desc)) {
        r->alive      = false;
        r->generation = ig_gen_next(r->generation);
        if (p->free_count >= p->free_cap) {
            uint32_t ncap = p->free_cap ? (p->free_cap * 2u) : 16u;
            uint32_t *nf = (uint32_t *)ig_mem_realloc(
                &ctx->alloc, p->free_stack, (size_t)ncap * sizeof(uint32_t));
            if (nf) { p->free_stack = nf; p->free_cap = ncap; }
        }
        if (p->free_count < p->free_cap) p->free_stack[p->free_count++] = idx;
        return IG_SHADER_NULL;
    }
    r->alive      = true;
    r->compile_ok = true;
    p->alive_count++;
    g_ig_shader_hooks_registered = 1u;

    ig_shader_t h = { ig_handle_make(idx, r->generation) };
    return h;
}

const ig_shader_desc_t *ig_shader_get_desc(const ig_ctx_t *ctx, ig_shader_t sh) {
    uint32_t idx = 0u;
    if (!ig_shader_resolve_(ctx, sh, &idx)) return NULL;
    return &ctx->shaders.items[idx].desc;
}

uint32_t ig_shader_get_version(const ig_ctx_t *ctx, ig_shader_t sh) {
    uint32_t idx = 0u;
    if (!ig_shader_resolve_(ctx, sh, &idx)) return 0u;
    return ctx->shaders.items[idx].version;
}

/* ==================== Per-Node Paint-Only Shader Binding ==================== */

typedef struct {
    ig_node_t node;
    ig_sig_t  sig_a;
    ig_sig_t  sig_b;
} ig_shader_img_bind_t;

static void ig_shader_img_bind_eff(ig_ctx_t *ctx, void *ud) {
    const ig_shader_img_bind_t *b = (const ig_shader_img_bind_t *)ud;
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, b->node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    uint32_t a = b->sig_a.raw ? (uint32_t)ig_sig_get_i32(ctx, b->sig_a) : c->image_id;
    uint32_t d = b->sig_b.raw ? (uint32_t)ig_sig_get_i32(ctx, b->sig_b) : c->image_b_id;
    if (c->image_id != a || c->image_b_id != d) {
        c->image_id   = a;
        c->image_b_id = d;
        ig_node_mark_dirty(ctx, b->node, IG_DIRTY_PAINT);
    }
}

void ig_shader_canvas_bind_imgs_(ig_ctx_t *ctx, ig_node_t node, ig_sig_t sig_a, ig_sig_t sig_b) {
    if (!sig_a.raw && !sig_b.raw) return;
    ig_shader_img_bind_t *b = (ig_shader_img_bind_t *)ig_scope_alloc(ctx, sizeof(*b));
    if (!b) return;
    b->node  = node;
    b->sig_a = sig_a;
    b->sig_b = sig_b;
    (void)ig_effect_create(ctx, ig_shader_img_bind_eff, b);
}

void ig_shader_canvas_set_params(ig_ctx_t *ctx, ig_node_t node,
                                  const float *params, uint32_t float_count) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;

    if (float_count > IG_SHADER_MAX_PARAMS) float_count = IG_SHADER_MAX_PARAMS;
    if (!params || float_count == 0u) {
        if (c->shader_param_count == 0u) return;
        c->shader_param_count = 0u;
        ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
        return;
    }

    if (!c->shader_params) {
        c->shader_params = (float *)ig_mem_calloc(&ctx->alloc, IG_SHADER_MAX_PARAMS, sizeof(float));
        if (!c->shader_params) return;
    }

    bool changed = (c->shader_param_count != float_count) ||
                   (memcmp(c->shader_params, params, (size_t)float_count * sizeof(float)) != 0);
    if (!changed) return;

    memcpy(c->shader_params, params, (size_t)float_count * sizeof(float));
    if (float_count < IG_SHADER_MAX_PARAMS) {
        memset(c->shader_params + float_count, 0,
               (size_t)(IG_SHADER_MAX_PARAMS - float_count) * sizeof(float));
    }
    c->shader_param_count = float_count;
    /* Paint-only dirty flag: layout_passes_delta == 0! */
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

void ig_shader_canvas_set_time(ig_ctx_t *ctx, ig_node_t node, float time_sec, float dt_sec) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    bool changed = (!c->shader_has_time ||
                    c->shader_time_sec != time_sec ||
                    c->shader_dt_sec   != dt_sec);
    c->shader_has_time = true;
    c->shader_time_sec = time_sec;
    c->shader_dt_sec   = dt_sec;
    /* Only dirty visible canvases so hidden responsive duplicates never waste GPU frames. */
    if (changed && ig_node_is_effectively_visible(ctx, node)) {
        ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
    }
}

typedef struct {
    ig_node_t node;
    double    local_time_sec;
} ig_shader_local_clock_t;

static void ig_shader_local_clock_cb(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)now_ms;
    ig_shader_local_clock_t *lc = (ig_shader_local_clock_t *)ud;
    if (!ctx || !lc || !ig_node_is_alive(ctx, lc->node)) return;
    double dt = dt_sec;
    if (dt < 0.0)  dt = 0.0;
    if (dt > 0.05) dt = 0.05;
    lc->local_time_sec += dt;
    ig_shader_canvas_set_time(ctx, lc->node, (float)lc->local_time_sec, (float)dt);
}

void ig_shader_canvas_attach_local_clock(ig_ctx_t *ctx, ig_node_t node, ig_sig_t animate_sig) {
    if (!ctx || ig_node_is_null(node)) return;
    /* Lock per-node time immediately so pausing this canvas freezes u_time_dpi.x
     * independently of any other animated shader canvas on the page. */
    ig_shader_canvas_set_time(ctx, node, 0.0f, 0.0f);
    ig_shader_local_clock_t *lc = (ig_shader_local_clock_t *)ig_scope_calloc(
        ctx, 1u, sizeof(ig_shader_local_clock_t));
    if (!lc) return;
    lc->node           = node;
    lc->local_time_sec = 0.0;
    (void)ig_on_frame(ctx, animate_sig, ig_shader_local_clock_cb, lc);
}

/* ==================== Scope-Owned Display-Rate Frame Subscriptions ==================== */

bool ig_frame_sub_resolve_(const ig_ctx_t *ctx, ig_frame_sub_t sub, uint32_t *out_idx) {
    if (!ctx || sub.raw == 0u) return false;
    uint32_t idx = ig_handle_idx(sub.raw);
    if (idx >= ctx->frame_subs.count) return false;
    const ig_frame_sub_rec_t *r = &ctx->frame_subs.items[idx];
    if (!r->alive || r->generation != ig_handle_gen(sub.raw)) return false;
    if (out_idx) *out_idx = idx;
    return true;
}

void ig_frame_sub_release_idx_(ig_ctx_t *ctx, uint32_t idx) {
    ig_frame_subs_pool_t *p = &ctx->frame_subs;
    ig_frame_sub_rec_t *r = &p->items[idx];
    if (!r->alive) return;

    /* Unlink from owner scope singly-linked list if still attached */
    uint32_t sidx = r->owner_scope;
    if (sidx != IG_INVALID_IDX && sidx < ctx->scopes.count) {
        uint32_t *pp = &ctx->scopes.first_frame_sub[sidx];
        while (*pp != IG_INVALID_IDX) {
            if (*pp == idx) {
                *pp = r->scope_next;
                break;
            }
            pp = &p->items[*pp].scope_next;
        }
    }

    r->alive       = false;
    r->generation  = ig_gen_next(r->generation);
    r->owner_scope = IG_INVALID_IDX;
    r->scope_next  = IG_INVALID_IDX;
    r->active_sig  = IG_SIG_NULL;
    r->cb          = NULL;
    r->ud          = NULL;
    if (p->alive_count > 0u) p->alive_count--;

    if (p->free_count >= p->free_cap) {
        uint32_t ncap = p->free_cap ? (p->free_cap * 2u) : 16u;
        uint32_t *nf = (uint32_t *)ig_mem_realloc(
            &ctx->alloc, p->free_stack, (size_t)ncap * sizeof(uint32_t));
        if (nf) { p->free_stack = nf; p->free_cap = ncap; }
    }
    if (p->free_count < p->free_cap) p->free_stack[p->free_count++] = idx;
}

ig_frame_sub_t ig_on_frame(ig_ctx_t *ctx, ig_sig_t active_sig, ig_frame_cb_t cb, void *ud) {
    if (!ctx || !cb) return IG_FRAME_SUB_NULL;
    g_ig_frame_subs_registered = 1u;
    uint32_t sidx = IG_INVALID_IDX;
    if (!ig_scope_resolve(ctx, ig_scope_current(ctx), &sidx)) sidx = IG_INVALID_IDX;

    ig_frame_subs_pool_t *p = &ctx->frame_subs;
    uint32_t idx = 0u;
    if (p->free_count > 0u) {
        idx = p->free_stack[--p->free_count];
    } else {
        if (p->count >= p->cap) {
            uint32_t ncap = p->cap ? (p->cap * 2u) : 16u;
            if (ncap > IG_HANDLE_MAX_SLOTS) return IG_FRAME_SUB_NULL;
            ig_frame_sub_rec_t *ni = (ig_frame_sub_rec_t *)ig_mem_realloc(
                &ctx->alloc, p->items, (size_t)ncap * sizeof(ig_frame_sub_rec_t));
            if (!ni) return IG_FRAME_SUB_NULL;
            memset(ni + p->cap, 0, (size_t)(ncap - p->cap) * sizeof(ig_frame_sub_rec_t));
            for (uint32_t k = p->cap; k < ncap; k++) {
                ni[k].generation  = 1u;
                ni[k].owner_scope = IG_INVALID_IDX;
                ni[k].scope_next  = IG_INVALID_IDX;
            }
            p->items = ni;
            p->cap   = ncap;
        }
        idx = p->count++;
    }

    ig_frame_sub_rec_t *r = &p->items[idx];
    uint16_t gen = r->generation ? r->generation : 1u;
    r->alive       = true;
    r->generation  = gen;
    r->owner_scope = sidx;
    r->scope_next  = (sidx != IG_INVALID_IDX) ? ctx->scopes.first_frame_sub[sidx] : IG_INVALID_IDX;
    r->active_sig  = active_sig;
    r->cb          = cb;
    r->ud          = ud;
    if (sidx != IG_INVALID_IDX) ctx->scopes.first_frame_sub[sidx] = idx;
    p->alive_count++;

    ig_frame_sub_t h = { ig_handle_make(idx, gen) };
    return h;
}

void ig_shader_cancel_scope_frames(ig_ctx_t *ctx, uint32_t scope_idx) {
    if (!g_ig_frame_subs_registered || !ctx || scope_idx >= ctx->scopes.count) return;
    uint32_t cur = ctx->scopes.first_frame_sub[scope_idx];
    ctx->scopes.first_frame_sub[scope_idx] = IG_INVALID_IDX;
    while (cur != IG_INVALID_IDX) {
        uint32_t next = ctx->frame_subs.items[cur].scope_next;
        ctx->frame_subs.items[cur].owner_scope = IG_INVALID_IDX;
        ctx->frame_subs.items[cur].scope_next  = IG_INVALID_IDX;
        ig_frame_sub_release_idx_(ctx, cur);
        cur = next;
    }
}

static bool ig_frame_sub_is_active_ro(const ig_ctx_t *ctx, const ig_frame_sub_rec_t *r) {
    if (!r->alive || !r->cb) return false;
    if (ig_sig_is_null(r->active_sig)) return true;
    uint32_t gidx = 0u;
    if (!ig_sig_resolve(ctx, r->active_sig, &gidx)) return false;
    if (ctx->sigs.is_memo[gidx] && ctx->sigs.state[gidx] != IG_REACT_CLEAN) {
        ig_memo_ensure_fresh((ig_ctx_t *)ctx, gidx);
        if (!ig_sig_resolve(ctx, r->active_sig, &gidx)) return false;
    }
    if (ctx->sigs.kind[gidx] == IG_VAL_BOOL) return ctx->sigs.val_bool[gidx] != 0u;
    if (ctx->sigs.kind[gidx] == IG_VAL_I32)  return ctx->sigs.val_i32[gidx] != 0;
    return true;
}

bool ig_ctx_has_active_frame_cbs(const ig_ctx_t *ctx) {
    if (!g_ig_frame_subs_registered || !ctx || ctx->calm_motion) return false;
    if (ctx->frame_subs.alive_count == 0u) return false;
    for (uint32_t i = 0u; i < ctx->frame_subs.count; i++) {
        if (ig_frame_sub_is_active_ro(ctx, &ctx->frame_subs.items[i])) return true;
    }
    return false;
}

void ig_ctx_tick_frames(ig_ctx_t *ctx, double now_ms) {
    if (!g_ig_frame_subs_registered || !ctx || ctx->calm_motion || ctx->frame_subs.alive_count == 0u) return;

    ig_frame_subs_pool_t *p = &ctx->frame_subs;
    if (!ig_ctx_has_active_frame_cbs(ctx)) {
        p->clock_inited = false;
        p->dt_sec       = 0.0;
        return;
    }

    double dt_sec = 1.0 / 60.0;
    if (p->clock_inited) {
        double delta_ms = now_ms - p->last_ms;
        if (delta_ms < 0.0) delta_ms = 0.0;
        dt_sec = delta_ms * 0.001;
        if (dt_sec > 0.05) dt_sec = 0.05;
    }
    p->last_ms      = now_ms;
    p->clock_inited = true;
    p->dt_sec       = dt_sec;
    p->time_sec    += dt_sec;

    /* Snapshot live active handles so callbacks may safely mutate/dispose scopes */
    ig_frame_sub_t stack_subs[32];
    ig_frame_sub_t *list = stack_subs;
    uint32_t cnt = 0u, cap = 32u;
    for (uint32_t i = 0u; i < p->count; i++) {
        const ig_frame_sub_rec_t *r = &p->items[i];
        if (!ig_frame_sub_is_active_ro(ctx, r)) continue;
        if (cnt >= cap) {
            uint32_t ncap = cap * 2u;
            ig_frame_sub_t *nl = (ig_frame_sub_t *)ig_mem_realloc(
                &ctx->alloc, list == stack_subs ? NULL : list,
                (size_t)ncap * sizeof(ig_frame_sub_t));
            if (!nl) break;
            if (list == stack_subs) memcpy(nl, stack_subs, sizeof(stack_subs));
            list = nl;
            cap  = ncap;
        }
        list[cnt++].raw = ig_handle_make(i, r->generation);
    }

    for (uint32_t i = 0u; i < cnt; i++) {
        uint32_t idx = 0u;
        if (!ig_frame_sub_resolve_(ctx, list[i], &idx)) continue;
        ig_frame_sub_rec_t *r = &p->items[idx];
        if (!ig_frame_sub_is_active_ro(ctx, r)) continue;
        ig_frame_cb_t cb = r->cb;
        void *ud = r->ud;
        cb(ctx, now_ms, dt_sec, ud);
    }

    if (list != stack_subs) ig_mem_free(&ctx->alloc, list);
}

/* ==================== Dynamic Resolution Scaling (DRS) ==================== */

static void ig_drs_mark_windows_paint_dirty(ig_ctx_t *ctx) {
    for (uint32_t i = 0u; i < ctx->wins.count; i++) {
        if (!ctx->wins.alive[i]) continue;
        ig_node_mark_dirty(ctx, ctx->wins.root[i], (uint8_t)IG_DIRTY_PAINT);
    }
}

static float ig_drs_clamp_scale(float s, float min_s) {
    if (!(s == s) || s <= 0.0f) return 1.0f;
    if (s < min_s) return min_s;
    if (s > 1.0f)  return 1.0f;
    return s;
}

static float ig_drs_quantize(float s) {
    float q = floorf(s * 20.0f + 0.5f) * 0.05f;
    if (q >= 0.96f) q = 1.0f;
    return q;
}

void ig_shader_set_render_scale(ig_ctx_t *ctx, float scale) {
    if (!ctx) return;
    g_ig_drs_registered = 1u;
    float clamped = ig_drs_clamp_scale(scale, 0.25f);
    if (fabsf(ctx->shader_render_scale - clamped) < 0.0005f) return;
    ctx->shader_render_scale = clamped;
    ig_drs_mark_windows_paint_dirty(ctx);
}

float ig_shader_render_scale(const ig_ctx_t *ctx) {
    if (!g_ig_drs_registered || !ctx) return 1.0f;
    return (ctx->shader_render_scale >= 0.25f && ctx->shader_render_scale <= 1.0f)
               ? ctx->shader_render_scale : 1.0f;
}

void ig_shader_set_dynamic_scale(ig_ctx_t *ctx, bool enabled,
                                  float target_fps, float min_scale) {
    if (!ctx) return;
    if (enabled) g_ig_drs_registered = 1u;
    ctx->drs_enabled     = enabled;
    ctx->drs_ema_ms      = 0.0f;
    ctx->drs_slow_streak = 0u;
    ctx->drs_fast_streak = 0u;

    if (!enabled) {
        if (fabsf(ctx->shader_render_scale - 1.0f) > 0.0005f) {
            ctx->shader_render_scale = 1.0f;
            ig_drs_mark_windows_paint_dirty(ctx);
        }
        return;
    }

    if (!(target_fps == target_fps) || target_fps <= 0.0f) target_fps = 60.0f;
    if (target_fps < 15.0f)  target_fps = 15.0f;
    if (target_fps > 240.0f) target_fps = 240.0f;
    ctx->drs_target_ms = 1000.0f / target_fps;

    if (!(min_scale == min_scale) || min_scale <= 0.0f) min_scale = 0.50f;
    if (min_scale < 0.25f) min_scale = 0.25f;
    if (min_scale > 1.0f)  min_scale = 1.0f;
    ctx->drs_min_scale = min_scale;

    if (ctx->shader_render_scale < ctx->drs_min_scale) {
        ctx->shader_render_scale = ctx->drs_min_scale;
        ig_drs_mark_windows_paint_dirty(ctx);
    }
}

bool ig_shader_dynamic_scale_can_step_down(const ig_ctx_t *ctx) {
    if (!g_ig_drs_registered || !ctx || !ctx->drs_enabled) return false;
    return ctx->shader_render_scale > ctx->drs_min_scale + 0.005f;
}

void ig_ctx_report_frame_ms(ig_ctx_t *ctx, float frame_ms) {
    if (!g_ig_drs_registered || !ctx || !ctx->drs_enabled) return;
    /* Ignore invalid readings and true suspend/background stalls (> 1000ms). */
    if (!(frame_ms == frame_ms) || frame_ms <= 0.0f || frame_ms > 1000.0f) return;
    /* Clamp genuine slow frames (250..1000ms) so EMA remains bounded and responsive. */
    if (frame_ms > 250.0f) frame_ms = 250.0f;

    if (ctx->drs_ema_ms <= 0.0f) {
        ctx->drs_ema_ms = frame_ms;
    } else {
        ctx->drs_ema_ms = ctx->drs_ema_ms * 0.80f + frame_ms * 0.20f;
    }

    float target_ms = (ctx->drs_target_ms > 1.0f) ? ctx->drs_target_ms : (1000.0f / 60.0f);
    float cur       = ig_shader_render_scale(ctx);
    float min_s     = ctx->drs_min_scale;

    if (ctx->drs_ema_ms > target_ms * 1.12f) {
        bool severe          = (ctx->drs_ema_ms > target_ms * 1.8f);
        uint32_t need_streak = severe ? 3u : 6u;
        float max_drop       = severe ? 0.30f : 0.20f;
        ctx->drs_fast_streak = 0u;
        if (ctx->drs_slow_streak < 60000u) ctx->drs_slow_streak++;
        if (ctx->drs_slow_streak >= need_streak) {
            ctx->drs_slow_streak = 0u;
            if (cur > min_s + 0.005f) {
                /* Pixel cost scales quadratically with linear render scale. */
                float ratio = target_ms / ctx->drs_ema_ms;
                float est   = cur * sqrtf(ratio > 0.05f ? ratio : 0.05f);
                if (est > cur - 0.05f) est = cur - 0.05f;
                if (est < cur - max_drop) est = cur - max_drop;
                float next = ig_drs_clamp_scale(ig_drs_quantize(est), min_s);
                if (next < cur - 0.005f) {
                    ctx->shader_render_scale = next;
                    ctx->drs_ema_ms          = 0.0f;
                    ig_drs_mark_windows_paint_dirty(ctx);
                }
            }
        }
    } else if (cur < 0.995f && ctx->drs_ema_ms < target_ms * 0.72f) {
        ctx->drs_slow_streak = 0u;
        if (ctx->drs_fast_streak < 60000u) ctx->drs_fast_streak++;
        if (ctx->drs_fast_streak >= 45u) {
            ctx->drs_fast_streak = 0u;
            float next = ig_drs_clamp_scale(ig_drs_quantize(cur + 0.05f), min_s);
            if (next > cur + 0.005f) {
                ctx->shader_render_scale = next;
                ctx->drs_ema_ms          = 0.0f;
                ig_drs_mark_windows_paint_dirty(ctx);
            }
        }
    } else {
        /* Inside deadband [0.72 * target .. 1.12 * target]: hold scale rock-steady. */
        ctx->drs_slow_streak = 0u;
        ctx->drs_fast_streak = 0u;
    }
}
