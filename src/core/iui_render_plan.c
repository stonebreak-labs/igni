#include "iui_internal.h"

#include <math.h>
#include <string.h>

void iui_render_plan_init(iui_render_plan_t *plan, iui_alloc_t alloc) {
    if (!plan) return;
    memset(plan, 0, sizeof(*plan));
    plan->alloc               = alloc.realloc_fn ? alloc : iui_alloc_default();
    plan->shader_render_scale = 1.0f;
    iui_vec_mesh_init(&plan->vec_mesh, plan->alloc);
}

void iui_render_plan_free(iui_render_plan_t *plan) {
    if (!plan) return;
    iui_mem_free(&plan->alloc, plan->cmds);
    iui_mem_free(&plan->alloc, plan->text_arena);
    iui_mem_free(&plan->alloc, plan->spans);
    iui_mem_free(&plan->alloc, plan->path_cmds);
    iui_mem_free(&plan->alloc, plan->shader_params);
    iui_vec_mesh_free(&plan->vec_mesh);
    plan->cmds               = NULL;
    plan->text_arena         = NULL;
    plan->spans              = NULL;
    plan->path_cmds          = NULL;
    plan->shader_params      = NULL;
    plan->cmd_count          = plan->cmd_cap = 0u;
    plan->text_len           = plan->text_cap = 0u;
    plan->span_count         = plan->span_cap = 0u;
    plan->path_count         = plan->path_cap = 0u;
    plan->shader_param_count = plan->shader_param_cap = 0u;
}

static iui_render_cmd_t *iui_plan_push_cmd(iui_render_plan_t *plan, iui_cmd_kind_t kind, iui_node_t node) {
    if (plan->cmd_count >= plan->cmd_cap) {
        uint32_t ncap = plan->cmd_cap ? plan->cmd_cap * 2u : 256u;
        iui_render_cmd_t *nc = (iui_render_cmd_t *)iui_mem_realloc(
            &plan->alloc, plan->cmds, (size_t)ncap * sizeof(iui_render_cmd_t));
        if (!nc) return NULL;
        plan->cmds    = nc;
        plan->cmd_cap = ncap;
    }
    iui_render_cmd_t *cmd = &plan->cmds[plan->cmd_count++];
    memset(cmd, 0, sizeof(*cmd));
    cmd->kind    = kind;
    cmd->node    = node;
    cmd->opacity = 1.0f;
    return cmd;
}

static uint32_t iui_plan_copy_text(iui_render_plan_t *plan, const char *s, uint32_t len) {
    if (!s || len == 0u) return 0u;
    if (plan->text_len + len + 1u > plan->text_cap) {
        uint32_t ncap = plan->text_cap ? plan->text_cap * 2u : 1024u;
        while (ncap < plan->text_len + len + 1u) ncap *= 2u;
        char *nt = (char *)iui_mem_realloc(&plan->alloc, plan->text_arena, ncap);
        if (!nt) return 0u;
        plan->text_arena = nt;
        plan->text_cap   = ncap;
    }
    uint32_t off = plan->text_len;
    memcpy(plan->text_arena + off, s, len);
    plan->text_arena[off + len] = '\0';
    plan->text_len += len + 1u;
    return off;
}

static uint32_t iui_plan_copy_spans(iui_render_plan_t *plan, const iui_text_span_t *spans, uint32_t count) {
    if (!spans || count == 0u) return 0u;
    if (plan->span_count + count > plan->span_cap) {
        uint32_t ncap = plan->span_cap ? plan->span_cap * 2u : 64u;
        while (ncap < plan->span_count + count) ncap *= 2u;
        iui_text_span_t *ns = (iui_text_span_t *)iui_mem_realloc(
            &plan->alloc, plan->spans, (size_t)ncap * sizeof(iui_text_span_t));
        if (!ns) return 0u;
        plan->spans    = ns;
        plan->span_cap = ncap;
    }
    uint32_t off = plan->span_count;
    memcpy(plan->spans + off, spans, (size_t)count * sizeof(iui_text_span_t));
    plan->span_count += count;
    return off;
}

static uint32_t iui_plan_copy_paths(iui_render_plan_t *plan, const iui_path_cmd_t *cmds, uint32_t count) {
    if (!cmds || count == 0u) return 0u;
    if (plan->path_count + count > plan->path_cap) {
        uint32_t ncap = plan->path_cap ? plan->path_cap * 2u : 64u;
        while (ncap < plan->path_count + count) ncap *= 2u;
        iui_path_cmd_t *np = (iui_path_cmd_t *)iui_mem_realloc(
            &plan->alloc, plan->path_cmds, (size_t)ncap * sizeof(iui_path_cmd_t));
        if (!np) return 0u;
        plan->path_cmds = np;
        plan->path_cap  = ncap;
    }
    uint32_t off = plan->path_count;
    memcpy(plan->path_cmds + off, cmds, (size_t)count * sizeof(iui_path_cmd_t));
    plan->path_count += count;
    return off;
}

static uint32_t iui_plan_copy_shader_params(iui_render_plan_t *plan, const float *params, uint32_t count) {
    if (!params || count == 0u) return 0u;
    if (count > IUI_SHADER_MAX_PARAMS) count = IUI_SHADER_MAX_PARAMS;
    if (plan->shader_param_count + count > plan->shader_param_cap) {
        uint32_t ncap = plan->shader_param_cap ? (plan->shader_param_cap * 2u) : 256u;
        while (ncap < plan->shader_param_count + count) ncap *= 2u;
        float *np = (float *)iui_mem_realloc(
            &plan->alloc, plan->shader_params, (size_t)ncap * sizeof(float));
        if (!np) return 0u;
        plan->shader_params    = np;
        plan->shader_param_cap = ncap;
    }
    uint32_t off = plan->shader_param_count;
    memcpy(plan->shader_params + off, params, (size_t)count * sizeof(float));
    plan->shader_param_count += count;
    return off;
}

typedef struct {
    uint32_t idx;
    int16_t  z;
    uint32_t order;
} iui_paint_child_t;

static void iui_sort_paint_children(iui_paint_child_t *arr, uint32_t n) {
    /* Ascending z_index, then ascending DOM order (back-to-front) */
    for (uint32_t i = 1u; i < n; i++) {
        iui_paint_child_t key = arr[i];
        uint32_t j = i;
        while (j > 0u) {
            iui_paint_child_t prev = arr[j - 1u];
            bool key_behind = (key.z < prev.z) || (key.z == prev.z && key.order < prev.order);
            if (!key_behind) break;
            arr[j] = prev;
            j--;
        }
        arr[j] = key;
    }
}

static bool iui_rgba_eq_exact(iui_rgba_t a, iui_rgba_t b) {
    return fabsf(a.r - b.r) < 1e-5f && fabsf(a.g - b.g) < 1e-5f &&
           fabsf(a.b - b.b) < 1e-5f && fabsf(a.a - b.a) < 1e-5f;
}

static bool iui_rects_overlap_pad(iui_rect_t a, iui_rect_t clip, float pad) {
    if (clip.w <= 0.0f || clip.h <= 0.0f) return false;
    return (a.x + a.w + pad > clip.x) && (a.x - pad < clip.x + clip.w) &&
           (a.y + a.h + pad > clip.y) && (a.y - pad < clip.y + clip.h);
}

static bool iui_vec_mesh_append_cached(iui_vec_mesh_t *dst,
                                       const iui_vec_vtx_t *src_v, uint32_t vc,
                                       const uint32_t *src_i, uint32_t ic,
                                       float dx, float dy) {
    if (!dst || vc == 0u || ic == 0u) return false;
    uint32_t need_v = dst->vtx_count + vc;
    if (need_v > dst->vtx_cap) {
        uint32_t ncap = dst->vtx_cap ? dst->vtx_cap * 2u : 256u;
        while (ncap < need_v) ncap *= 2u;
        iui_vec_vtx_t *nv = (iui_vec_vtx_t *)iui_mem_realloc(
            &dst->alloc, dst->verts, (size_t)ncap * sizeof(iui_vec_vtx_t));
        if (!nv) return false;
        dst->verts   = nv;
        dst->vtx_cap = ncap;
    }
    uint32_t need_i = dst->idx_count + ic;
    if (need_i > dst->idx_cap) {
        uint32_t ncap = dst->idx_cap ? dst->idx_cap * 2u : 512u;
        while (ncap < need_i) ncap *= 2u;
        uint32_t *ni = (uint32_t *)iui_mem_realloc(
            &dst->alloc, dst->indices, (size_t)ncap * sizeof(uint32_t));
        if (!ni) return false;
        dst->indices = ni;
        dst->idx_cap = ncap;
    }
    uint32_t base_v = dst->vtx_count;
    iui_vec_vtx_t *dv = dst->verts + base_v;
    if (fabsf(dx) < 1e-5f && fabsf(dy) < 1e-5f) {
        memcpy(dv, src_v, (size_t)vc * sizeof(iui_vec_vtx_t));
    } else {
        for (uint32_t i = 0u; i < vc; i++) {
            dv[i] = src_v[i];
            dv[i].x += dx;
            dv[i].y += dy;
        }
    }
    uint32_t *di = dst->indices + dst->idx_count;
    for (uint32_t i = 0u; i < ic; i++) {
        di[i] = src_i[i] + base_v;
    }
    dst->vtx_count = need_v;
    dst->idx_count = need_i;
    return true;
}

static void iui_vec_cache_store(iui_ctx_t *ctx, iui_node_content_t *cn,
                                const iui_vec_mesh_t *mesh,
                                uint32_t v0, uint32_t i0,
                                iui_rect_t rect, uint32_t gen,
                                iui_rgba_t fill, iui_rgba_t stroke, float stroke_w,
                                float vb_w, float vb_h) {
    uint32_t vc = mesh->vtx_count - v0;
    uint32_t ic = mesh->idx_count - i0;
    if (vc == 0u || ic == 0u) {
        cn->vec_cache_vtx_count = 0u;
        cn->vec_cache_idx_count = 0u;
        cn->vec_cache_valid     = false;
        return;
    }
    if (vc > cn->vec_cache_vtx_cap) {
        iui_vec_vtx_t *nv = (iui_vec_vtx_t *)iui_mem_realloc(
            &ctx->alloc, cn->vec_cache_verts, (size_t)vc * sizeof(iui_vec_vtx_t));
        if (!nv) return;
        cn->vec_cache_verts   = nv;
        cn->vec_cache_vtx_cap = vc;
    }
    if (ic > cn->vec_cache_idx_cap) {
        uint32_t *ni = (uint32_t *)iui_mem_realloc(
            &ctx->alloc, cn->vec_cache_indices, (size_t)ic * sizeof(uint32_t));
        if (!ni) return;
        cn->vec_cache_indices = ni;
        cn->vec_cache_idx_cap = ic;
    }
    memcpy(cn->vec_cache_verts, mesh->verts + v0, (size_t)vc * sizeof(iui_vec_vtx_t));
    for (uint32_t k = 0u; k < ic; k++) {
        cn->vec_cache_indices[k] = mesh->indices[i0 + k] - v0;
    }
    cn->vec_cache_vtx_count = vc;
    cn->vec_cache_idx_count = ic;
    cn->vec_cache_gen       = gen;
    cn->vec_cache_ox        = rect.x;
    cn->vec_cache_oy        = rect.y;
    cn->vec_cache_w         = rect.w;
    cn->vec_cache_h         = rect.h;
    cn->vec_cache_vb_w      = vb_w;
    cn->vec_cache_vb_h      = vb_h;
    cn->vec_cache_stroke_w  = stroke_w;
    cn->vec_cache_fill      = fill;
    cn->vec_cache_stroke    = stroke;
    cn->vec_cache_valid     = true;
}

static void iui_compile_node(iui_ctx_t *ctx, uint32_t idx, iui_render_plan_t *plan, bool in_xform) {
    iui_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx]) return;
    if (iui_node_is_display_hidden(ctx, idx)) {
        n->dirty[idx] &= (uint8_t)~(IUI_DIRTY_PAINT | IUI_DIRTY_PAINT_SUBTREE);
        return;
    }

    const iui_style_hot_t  *st  = &n->style_hot[idx];
    const iui_style_ext_t  *stx = iui_node_style_ext_ro(ctx, idx);
    const iui_layout_hot_t *li  = &n->layout_hot[idx];
    const iui_layout_out_t *lo  = &n->layout_out[idx];
    iui_node_content_t     *cn  = iui_node_content_mut_if(ctx, idx);
    iui_node_t h = iui_node_from_idx(ctx, idx);

    n->dirty[idx] &= (uint8_t)~(IUI_DIRTY_PAINT | IUI_DIRTY_PAINT_SUBTREE);
    if (st->opacity <= 0.001f) return;

    /* Compute paint-only modulated rect (zero-layout slider fills/thumbs & progress bars) */
    iui_rect_t eff_rect = lo->rect;
    if (stx) {
        if (stx->use_paint_frac) {
            float wf = iui_clampf(stx->paint_w_frac, 0.0f, 1.0f);
            float hf = iui_clampf(stx->paint_h_frac, 0.0f, 1.0f);
            float nw = eff_rect.w * wf;
            float nh = eff_rect.h * hf;
            if (stx->paint_from_bottom) eff_rect.y += (eff_rect.h - nh);
            eff_rect.w = nw;
            eff_rect.h = nh;
        }
        if (stx->use_paint_slide) {
            uint32_t pidx = n->parent[idx];
            if (pidx != IUI_INVALID_IDX && n->alive[pidx]) {
                const iui_rect_t pr = n->layout_out[pidx].rect;
                float travel_x = pr.w > eff_rect.w ? (pr.w - eff_rect.w) : 0.0f;
                float travel_y = pr.h > eff_rect.h ? (pr.h - eff_rect.h) : 0.0f;
                eff_rect.x += iui_clampf(stx->paint_slide_x, 0.0f, 1.0f) * travel_x;
                eff_rect.y -= iui_clampf(stx->paint_slide_y, 0.0f, 1.0f) * travel_y;
            }
        }
    }

    /* 1. Optional 2D Affine Transform / Group Opacity Layer */
    bool has_tf       = (stx != NULL && stx->has_transform);
    bool child_xform  = in_xform || has_tf;
    bool self_vis     = child_xform || iui_rects_overlap_pad(eff_rect, lo->clip_rect, 4.0f);
    bool push_clip    = (li->flags & (IUI_LH_SCROLL_X | IUI_LH_SCROLL_Y | IUI_LH_CLIP_OVERFLOW)) != 0u;
    if (!child_xform && push_clip) {
        iui_rect_t pre_clipped = iui_rect_intersect(lo->clip_rect, eff_rect);
        if (pre_clipped.w <= 0.0f || pre_clipped.h <= 0.0f) {
            /* Entire clipped container & its children are outside viewport/ancestor clip */
            bool has_sh = (stx && stx->shadow.enabled) || (st->elev != (uint8_t)IUI_ELEV_0);
            if (!has_sh) return;
        }
    }

    bool push_layer = has_tf || st->opacity < 0.999f;
    if (push_layer) {
        iui_render_cmd_t *lc = iui_plan_push_cmd(plan, IUI_CMD_LAYER_PUSH, h);
        if (lc) {
            lc->rect      = eff_rect;
            lc->opacity   = st->opacity;
            lc->transform = has_tf ? stx->transform : iui_affine_identity();
        }
    }

    /* Check tactile hover/press state once so shadow, inner rim, sheen, and overlay stay in lockstep */
    bool is_hov = false;
    bool is_prs = false;
    bool tactile_node = self_vis && eff_rect.w > 0.0f && eff_rect.h > 0.0f && iui_node_is_tactile(ctx, idx);
    if (tactile_node) {
        for (uint32_t hi = 0u; hi < ctx->hover_chain_len; hi++) {
            if (iui_node_eq(ctx->hover_chain[hi], h)) { is_hov = true; break; }
        }
        if (!iui_node_is_null(ctx->press_target) && ctx->press_button == 0u) {
            iui_node_t pc = ctx->press_target;
            while (!iui_node_is_null(pc)) {
                if (iui_node_eq(pc, h)) { is_prs = true; break; }
                pc = iui_node_parent(ctx, pc);
            }
        }
    }

    /* 2. Analytical SDF Box Shadow (from explicit shadow or Stitch-calibrated elevation preset) */
    iui_shadow_t sh;
    if (stx) {
        sh = stx->shadow;
    } else {
        memset(&sh, 0, sizeof(sh));
    }
    if (!sh.enabled && st->elev != (uint8_t)IUI_ELEV_0) {
        sh.enabled = true;
        sh.ox      = 0.0f;
        /* Cool slate shadow tint (#0F172A) on Light mode matching Stitch; pure black on Dark */
        float sr = ctx->tokens.is_dark ? 0.0f : 0.059f;
        float sg = ctx->tokens.is_dark ? 0.0f : 0.090f;
        float sb = ctx->tokens.is_dark ? 0.0f : 0.165f;
        if (st->elev == (uint8_t)IUI_ELEV_1) {
            sh.oy     = ctx->tokens.is_dark ? 2.5f : 2.0f;
            sh.blur   = ctx->tokens.is_dark ? 8.5f : 7.5f;
            sh.spread = 0.0f;
            sh.color  = iui_rgba(sr, sg, sb, ctx->tokens.is_dark ? 0.46f : 0.12f);
        } else if (st->elev == (uint8_t)IUI_ELEV_2) {
            sh.oy     = ctx->tokens.is_dark ? 10.0f : 12.0f;
            sh.blur   = ctx->tokens.is_dark ? 28.0f : 34.0f;
            sh.spread = 0.0f;
            sh.color  = iui_rgba(sr, sg, sb, ctx->tokens.is_dark ? 0.54f : 0.11f);
        } else {
            sh.oy     = ctx->tokens.is_dark ? 14.0f : 16.0f;
            sh.blur   = ctx->tokens.is_dark ? 38.0f : 42.0f;
            sh.spread = 0.0f;
            sh.color  = iui_rgba(sr, sg, sb, ctx->tokens.is_dark ? 0.64f : 0.17f);
        }
        /* Grounded depression when actively pressed under pointer */
        if (is_prs && is_hov) {
            sh.oy      *= 0.45f;
            sh.blur    *= 0.65f;
            sh.color.a *= 0.72f;
        }
    }
    /* Effective theme corner-radius scaling (exact identity when theme.corner_radius == 6px) */
    iui_radii_t eff_rad = iui_node_radii(ctx, idx);
    if (fabsf(ctx->theme.corner_radius - 6.0f) > 0.01f && eff_rect.w > 0.0f && eff_rect.h > 0.0f) {
        float min_dim = eff_rect.w < eff_rect.h ? eff_rect.w : eff_rect.h;
        float half_d  = min_dim * 0.5f;
        float rscale  = ctx->theme.corner_radius / 6.0f;
        /* Preserve circular/pill shapes (radius >= 45% of min dim); scale rectangular card/control radii */
        if (eff_rad.tl > 0.1f && eff_rad.tl < half_d * 0.90f) eff_rad.tl = iui_clampf(eff_rad.tl * rscale, 0.0f, half_d);
        if (eff_rad.tr > 0.1f && eff_rad.tr < half_d * 0.90f) eff_rad.tr = iui_clampf(eff_rad.tr * rscale, 0.0f, half_d);
        if (eff_rad.br > 0.1f && eff_rad.br < half_d * 0.90f) eff_rad.br = iui_clampf(eff_rad.br * rscale, 0.0f, half_d);
        if (eff_rad.bl > 0.1f && eff_rad.bl < half_d * 0.90f) eff_rad.bl = iui_clampf(eff_rad.bl * rscale, 0.0f, half_d);
    }

    if (sh.enabled && eff_rect.w > 0.01f && eff_rect.h > 0.01f) {
        iui_rect_t sh_bounds = { eff_rect.x + sh.ox, eff_rect.y + sh.oy, eff_rect.w, eff_rect.h };
        float sh_pad = (st->elev == (uint8_t)IUI_ELEV_1)
                     ? (sh.blur * 2.0f + fabsf(sh.spread) + 2.0f)
                     : (sh.blur * 1.85f + fabsf(sh.spread) + 2.0f);
        if (child_xform || iui_rects_overlap_pad(sh_bounds, lo->clip_rect, sh_pad)) {
            iui_render_cmd_t *sc = iui_plan_push_cmd(plan, IUI_CMD_SHADOW, h);
            if (sc) {
                sc->rect          = eff_rect;
                sc->radius        = eff_rad;
                sc->color         = sh.color;
                sc->shadow_ox     = sh.ox;
                sc->shadow_oy     = sh.oy;
                sc->shadow_blur   = sh.blur;
                sc->shadow_spread = sh.spread;
            }
        }
    }

    /* 3. Multi-Pass Kawase Backdrop Blur Region (skipped when off-screen or on LOW_POWER/SOFTWARE GPU tier!) */
    bool crystal_fused_bg  = false;
    bool tier_tonal_glass  = false;
    if (self_vis && stx && stx->backdrop_blur_px > 0.5f && eff_rect.w > 0.01f && eff_rect.h > 0.01f) {
        if (ctx->gpu_tier >= IUI_GPU_TIER_FULL) {
            iui_render_cmd_t *bc = iui_plan_push_cmd(plan, IUI_CMD_BACKDROP_BLUR, h);
            if (bc) {
                bc->rect           = eff_rect;
                bc->radius         = eff_rad;
                bc->blur_px        = stx->backdrop_blur_px;
                bc->glass_crystal  = stx->glass_crystal;
                bc->glass_bevel_px = stx->glass_bevel_px;
                if (stx->glass_crystal) {
                    bc->color = (st->bg_tok != (uint8_t)IUI_TOK_NONE)
                              ? iui_tok_color(&ctx->tokens, (iui_color_tok_t)st->bg_tok)
                              : ((st->bg_kind == (uint8_t)IUI_BG_SOLID) ? st->bg_color : ctx->tokens.surface_card);
                    bc->border_color = ctx->tokens.accent;
                    if (st->bg_kind == (uint8_t)IUI_BG_SOLID) {
                        /* Solid tint is physically integrated inside Carved Thick-Crystal Glass core
                         * so the outer curved bevel & crisp optical lip stay gleaming and un-muffled. */
                        crystal_fused_bg = true;
                    }
                }
            }
        } else {
            /* Graceful GPU-tier degradation: render frosted surfaces cleanly as stepped translucent tonal glass
             * without expensive multi-pass Kawase blur passes (100% deterministic for 0.0000% Dark<->Light diff). */
            tier_tonal_glass = true;
        }
    }

    /* 4. SDF Rounded Rect / Linear or Radial Gradient / Border
     *    When a container clips children AND has a border (CSS overflow:hidden + border + border-radius),
     *    emit fill-only before CLIP_PUSH, inset CLIP_PUSH to the exact inner padding box with inner radii
     *    max(0, r - bw), and emit a border-only pass after CLIP_POP so flush children never overwrite the
     *    parent's rounded border or poke square corners through it. */
    bool has_bg    = ((st->bg_kind != (uint8_t)IUI_BG_NONE) || tier_tonal_glass) && !crystal_fused_bg;
    bool has_bd    = (st->border_w > 0.0f) || (tier_tonal_glass && stx && stx->glass_crystal);
    float eff_bw   = (st->border_w > 0.0f) ? st->border_w : ((tier_tonal_glass && stx && stx->glass_crystal) ? 1.0f : 0.0f);
    bool split_bd  = push_clip && has_bd && eff_rect.w > 0.01f && eff_rect.h > 0.01f;
    iui_rgba_t bd_col = (st->border_tok != (uint8_t)IUI_TOK_NONE)
                      ? iui_tok_color(&ctx->tokens, (iui_color_tok_t)st->border_tok)
                      : ((st->border_w > 0.0f) ? iui_node_border_color_raw(ctx, idx) : ctx->tokens.border_subtle);
    /* Tactile outline buttons (IUI_BTN_OUTLINE) using BORDER_SUBTLE get a refined translucent hairline
     * (~13% sRGB Dark / ~14.5% Light), while recessed inputs/selects & dividers stay whisper-thin (~6.5%). */
    const iui_node_a11y_t *a11y_ro = iui_node_a11y_ro(ctx, idx);
    bool is_outline_btn = has_bd && tactile_node && a11y_ro &&
                          (a11y_ro->role == (uint8_t)IUI_A11Y_ROLE_BUTTON) &&
                          (st->border_tok == (uint8_t)IUI_TOK_BORDER_SUBTLE);
    if (is_outline_btn) {
        /* Linear-light calibrated translucent hairline (~13% sRGB Dark / ~14.5% Light) */
        bd_col = iui_rgba_a(ctx->tokens.fg_primary, ctx->tokens.is_dark ? 0.048f : 0.145f);
    }
    bool is_recessed_ctrl = has_bg && a11y_ro &&
                            (a11y_ro->role == (uint8_t)IUI_A11Y_ROLE_TEXTBOX ||
                             a11y_ro->role == (uint8_t)IUI_A11Y_ROLE_COMBOBOX) &&
                            (st->bg_tok == (uint8_t)IUI_TOK_SURFACE_BASE);

    if (self_vis && (has_bg || (has_bd && !split_bd)) && eff_rect.w > 0.01f && eff_rect.h > 0.01f) {
        iui_render_cmd_t *rc = iui_plan_push_cmd(plan, IUI_CMD_RECT, h);
        if (rc) {
            iui_bg_kind_t eff_bg_kind = (st->bg_kind != (uint8_t)IUI_BG_NONE)
                                      ? (iui_bg_kind_t)st->bg_kind
                                      : (tier_tonal_glass ? IUI_BG_SOLID : IUI_BG_NONE);
            iui_rgba_t eff_bg_col = iui_rgba(0.0f, 0.0f, 0.0f, 0.0f);
            if (has_bg) {
                if (st->bg_tok != (uint8_t)IUI_TOK_NONE) {
                    eff_bg_col = iui_tok_color(&ctx->tokens, (iui_color_tok_t)st->bg_tok);
                } else if (st->bg_kind != (uint8_t)IUI_BG_NONE) {
                    eff_bg_col = st->bg_color;
                } else if (tier_tonal_glass) {
                    eff_bg_col = ctx->tokens.surface_card;
                }
                if (tier_tonal_glass && eff_bg_kind == IUI_BG_SOLID) {
                    float min_a = ctx->tokens.is_dark ? 0.90f : 0.92f;
                    if (eff_bg_col.a < min_a) eff_bg_col.a = min_a;
                }
            }
            rc->rect            = eff_rect;
            rc->radius          = eff_rad;
            rc->bg_kind         = has_bg ? eff_bg_kind : IUI_BG_NONE;
            rc->color           = (has_bg && is_recessed_ctrl)
                                ? iui_rgba_a(ctx->theme.bg_dark, 1.0f)
                                : eff_bg_col;
            rc->border_w        = split_bd ? 0.0f : eff_bw;
            rc->border_color    = split_bd ? iui_rgba(0.0f, 0.0f, 0.0f, 0.0f) : bd_col;
            if (has_bg && st->inner_rim_q > 0u) {
                float rim = (float)st->inner_rim_q / 255.0f;
                if (is_prs && is_hov)      rim *= 0.25f;
                else if (is_hov && !is_prs) rim = iui_clampf(rim * 1.25f, 0.0f, 0.36f);
                rc->inner_rim = rim;
                /* Light-mode bright tactile surfaces receive a crisp 1px cool-slate perimeter
                 * so bright surfaces never dissolve into a white parent card; dark surfaces
                 * (including Light-mode dark Primary Solid buttons) skip it via base_luma check. */
                if (!ctx->tokens.is_dark && st->border_w < 0.01f) {
                    rc->light_perim = (st->flags & IUI_SH_TACTILE_SHEEN) ? 0.12f : 0.07f;
                }
            }
            if (has_bg && (st->flags & IUI_SH_TACTILE_SHEEN)) {
                rc->tactile_sheen = (is_prs && is_hov) ? -0.014f : 0.018f;
            }
            if (stx) {
                rc->grad_angle_deg  = stx->grad_angle_deg;
                rc->grad_stop_count = stx->grad_stop_count;
                memcpy(rc->grad_stops, stx->grad_stops, sizeof(rc->grad_stops));
            }
        }
    }

    /* 4b. Zero-Layout Tactile Hover & Press Micro-States (rendered behind label/children) */
    if (tactile_node) {
        if (is_hov || is_prs) {
            iui_render_cmd_t *mc = iui_plan_push_cmd(plan, IUI_CMD_RECT, h);
            if (mc) {
                mc->rect   = eff_rect;
                mc->radius = (eff_rad.tl > 0.1f || eff_rad.tr > 0.1f)
                           ? eff_rad : iui_radii_all(ctx->tokens.rad_sm);
                bool solid_accent = (st->bg_kind == (uint8_t)IUI_BG_SOLID) &&
                                    (st->bg_tok == (uint8_t)IUI_TOK_ACCENT ||
                                     st->bg_tok == (uint8_t)IUI_TOK_WARNING_BG ||
                                     st->bg_tok == (uint8_t)IUI_TOK_DANGER_BG);
                bool solid_mono   = (st->bg_kind == (uint8_t)IUI_BG_SOLID) &&
                                    (st->bg_tok == (uint8_t)IUI_TOK_FG_PRIMARY);
                if (is_prs && is_hov) {
                    mc->bg_kind = IUI_BG_SOLID;
                    mc->color   = solid_mono
                                ? iui_rgba_a(ctx->tokens.surface_base, 0.18f)
                                : (solid_accent
                                   ? iui_rgba(0.0f, 0.0f, 0.0f, 0.14f)
                                   : iui_rgba_a(ctx->tokens.fg_primary, ctx->tokens.is_dark ? 0.11f : 0.09f));
                    if (st->border_w > 0.0f) {
                        if (split_bd) {
                            bd_col = ctx->tokens.border_strong;
                        } else {
                            mc->border_w     = st->border_w;
                            mc->border_color = ctx->tokens.border_strong;
                        }
                    }
                } else if (is_hov) {
                    mc->bg_kind = IUI_BG_SOLID;
                    mc->color   = solid_mono
                                ? iui_rgba_a(ctx->tokens.surface_base, 0.09f)
                                : (solid_accent
                                   ? iui_rgba(1.0f, 1.0f, 1.0f, 0.10f)
                                   : ctx->tokens.surface_hover);
                    if (st->border_w > 0.0f && st->border_tok == (uint8_t)IUI_TOK_BORDER_SUBTLE) {
                        iui_rgba_t hbc = iui_rgba_a(ctx->tokens.fg_primary,
                                                    ctx->tokens.is_dark ? 0.085f : 0.16f);
                        if (split_bd) {
                            bd_col = hbc;
                        } else {
                            mc->border_w     = st->border_w;
                            mc->border_color = hbc;
                        }
                    }
                }
            }
        }
    }

    /* 5. Leaf Content Primitives (culled cleanly when completely outside clip_rect) */
    if (cn && n->kind[idx] == IUI_NODE_TEXT && cn->text_len > 0u &&
        (child_xform || iui_rects_overlap_pad(lo->rect, lo->clip_rect, 8.0f))) {
        float fpx = iui_tok_font_px(&ctx->tokens, cn->type_role);
        bool mono = cn->monospace || iui_type_role_is_mono(cn->type_role);

        /* Emit translucent selection highlight rects behind selectable text (0 layout passes!) */
        if (cn->sel_anchor != cn->sel_cursor) {
            uint32_t a = cn->sel_anchor <= cn->text_len ? cn->sel_anchor : cn->text_len;
            uint32_t b = cn->sel_cursor <= cn->text_len ? cn->sel_cursor : cn->text_len;
            uint32_t slo = a < b ? a : b;
            uint32_t shi = a < b ? b : a;
            float line_h = ceilf(fpx * 1.38f);
            float max_w = lo->rect.w > 1.0f ? lo->rect.w : 1e6f;
            float space_w = iui_measure_advance_px(ctx, " ", 1u, fpx, mono);
            iui_rgba_t sel_col = iui_rgba_a(ctx->tokens.accent, ctx->tokens.is_dark ? 0.34f : 0.26f);

            float ly = lo->rect.y;
            uint32_t i = 0u;
            while (i < cn->text_len) {
                uint32_t ls = i, le = i;
                if (cn->text[i] == '\n') {
                    i++;
                } else if (!cn->wrap) {
                    while (i < cn->text_len && cn->text[i] != '\n') i++;
                    le = i;
                    if (i < cn->text_len && cn->text[i] == '\n') i++;
                } else {
                    float cur_w = 0.0f;
                    while (i < cn->text_len && cn->text[i] != '\n') {
                        uint32_t ws = i;
                        while (i < cn->text_len && cn->text[i] != ' ' && cn->text[i] != '\n') i++;
                        uint32_t wl = i - ws;
                        float ww = 0.0f;
                        if (wl > 0u) {
                            ww = iui_measure_advance_px(ctx, cn->text + ws, wl, fpx, mono);
                        }
                        if (cur_w > 0.0f && cur_w + ww > max_w + 1.5f) { i = ws; break; }
                        cur_w += ww;
                        le = i;
                        if (i < cn->text_len && cn->text[i] == ' ') { cur_w += space_w; i++; }
                    }
                    if (i < cn->text_len && cn->text[i] == '\n') i++;
                }

                if (shi > ls && slo < le) {
                    uint32_t r0 = slo > ls ? (slo - ls) : 0u;
                    uint32_t r1 = shi < le ? (shi - ls) : (le - ls);
                    float x0 = 0.0f, x1 = 0.0f, align_dx = 0.0f;
                    if (cn->text_align != 0u && le > ls) {
                        float lw = iui_measure_advance_px(ctx, cn->text + ls, le - ls, fpx, mono);
                        if (cn->text_align == (uint8_t)IUI_TEXT_CENTER) {
                            align_dx = fmaxf(0.0f, (lo->rect.w - lw) * 0.5f);
                        } else if (cn->text_align == (uint8_t)IUI_TEXT_RIGHT) {
                            align_dx = fmaxf(0.0f, lo->rect.w - lw);
                        }
                    }
                    if (r0 > 0u) {
                        x0 = iui_measure_advance_px(ctx, cn->text + ls, r0, fpx, mono);
                    }
                    if (r1 > 0u) {
                        x1 = iui_measure_advance_px(ctx, cn->text + ls, r1, fpx, mono);
                    }
                    if (x1 > x0 + 0.5f) {
                        iui_render_cmd_t *sc = iui_plan_push_cmd(plan, IUI_CMD_RECT, h);
                        if (sc) {
                            sc->rect    = (iui_rect_t){ lo->rect.x + align_dx + x0, ly, x1 - x0, line_h };
                            sc->radius  = iui_radii_all(3.0f);
                            sc->bg_kind = IUI_BG_SOLID;
                            sc->color   = sel_col;
                        }
                    }
                }
                ly += line_h;
            }
        }

        iui_render_cmd_t *tc = iui_plan_push_cmd(plan, IUI_CMD_TEXT, h);
        if (tc) {
            tc->rect        = lo->rect;
            tc->color       = (cn->fg_tok != IUI_TOK_NONE)
                            ? iui_tok_color(&ctx->tokens, cn->fg_tok) : cn->fg_color;
            tc->font_px     = fpx;
            switch (cn->type_role) {
                case IUI_TYPE_DISPLAY:
                case IUI_TYPE_H1:      tc->font_weight = 3u; break; /* Bold 700 */
                case IUI_TYPE_H2:      tc->font_weight = 2u; break; /* SemiBold 600 */
                case IUI_TYPE_H3:      tc->font_weight = 1u; break; /* Medium 500 */
                default:               tc->font_weight = 0u; break; /* Regular 400 */
            }
            tc->text_align  = cn->text_align;
            tc->monospace   = mono;
            tc->wrap        = cn->wrap;

            uint32_t keep_bytes = cn->text_len;
            bool ellipsized = false;
            if (cn->overflow == IUI_TEXT_ELLIPSIS && !cn->wrap && lo->rect.w > 0.5f) {
                float rem_px = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
                float pl = iui_len_resolve(iui_lh_len(li->pad_l, li->pad_l_u), lo->rect.w, rem_px, 0.0f);
                float pr = iui_len_resolve(iui_lh_len(li->pad_r, li->pad_r_u), lo->rect.w, rem_px, 0.0f);
                float box_w = lo->rect.w > (pl + pr) ? (lo->rect.w - pl - pr) : 0.0f;
                uint32_t line_len = 0u;
                while (line_len < cn->text_len && cn->text[line_len] != '\n') line_len++;
                float full_w = iui_measure_str_px_w(ctx, cn->text, line_len, fpx, mono, tc->font_weight);
                if (line_len < cn->text_len || full_w > box_w + 0.5f) {
                    ellipsized = true;
                    float dots_w = iui_measure_str_px_w(ctx, "...", 3u, fpx, mono, tc->font_weight);
                    float budget = box_w > dots_w ? (box_w - dots_w) : 0.0f;
                    uint32_t lo_b = 0u, hi_b = line_len, best_b = 0u;
                    while (lo_b <= hi_b) {
                        uint32_t mid = lo_b + (hi_b - lo_b) / 2u;
                        uint32_t aligned = mid;
                        while (aligned > 0u && aligned < line_len &&
                               (((uint8_t)cn->text[aligned] & 0xC0u) == 0x80u)) {
                            aligned--;
                        }
                        float mw = aligned > 0u
                                 ? iui_measure_str_px_w(ctx, cn->text, aligned, fpx, mono, tc->font_weight)
                                 : 0.0f;
                        if (mw <= budget + 0.1f) {
                            best_b = aligned;
                            lo_b = mid + 1u;
                        } else {
                            if (mid == 0u) break;
                            hi_b = mid - 1u;
                        }
                    }
                    keep_bytes = best_b;
                }
            }

            if (ellipsized) {
                uint32_t out_len = keep_bytes + 3u;
                char stack_el[256];
                char *el_buf = stack_el;
                if (out_len + 1u > sizeof(stack_el)) {
                    el_buf = (char *)iui_mem_realloc(&ctx->alloc, NULL, (size_t)out_len + 1u);
                }
                if (el_buf) {
                    if (keep_bytes > 0u) memcpy(el_buf, cn->text, keep_bytes);
                    memcpy(el_buf + keep_bytes, "...", 3u);
                    el_buf[out_len] = '\0';
                    tc->text_offset = iui_plan_copy_text(plan, el_buf, out_len);
                    tc->text_len    = out_len;
                    if (el_buf != stack_el) iui_mem_free(&ctx->alloc, el_buf);
                } else {
                    tc->text_offset = iui_plan_copy_text(plan, "...", 3u);
                    tc->text_len    = 3u;
                }
            } else {
                tc->text_offset = iui_plan_copy_text(plan, cn->text, cn->text_len);
                tc->text_len    = cn->text_len;
            }

            if (cn->span_count > 0u) {
                tc->span_offset = iui_plan_copy_spans(plan, cn->spans, cn->span_count);
                tc->span_count  = cn->span_count;
                for (uint32_t si = 0u; si < tc->span_count; si++) {
                    iui_text_span_t *sp = &plan->spans[tc->span_offset + si];
                    if (ellipsized) {
                        if (sp->start >= keep_bytes) { sp->len = 0u; }
                        else if (sp->start + sp->len > keep_bytes) { sp->len = keep_bytes - sp->start; }
                    }
                    if (sp->fg_tok != IUI_TOK_NONE) {
                        sp->fg_color = iui_tok_color(&ctx->tokens, sp->fg_tok);
                    }
                    if (sp->bg_tok != IUI_TOK_NONE) {
                        sp->bg_color = iui_tok_color(&ctx->tokens, sp->bg_tok);
                    }
                }
            }
        }
    } else if (cn && n->kind[idx] == IUI_NODE_ICON && cn->icon != IUI_ICON_NONE && self_vis) {
        iui_render_cmd_t *ic = iui_plan_push_cmd(plan, IUI_CMD_ICON, h);
        if (ic) {
            ic->rect           = lo->rect;
            ic->asset_id       = (uint32_t)cn->icon;
            ic->color          = (cn->fg_tok != IUI_TOK_NONE)
                               ? iui_tok_color(&ctx->tokens, cn->fg_tok) : cn->fg_color;
            ic->vec_vtx_offset = plan->vec_mesh.vtx_count;
            ic->vec_idx_offset = plan->vec_mesh.idx_count;
            bool hit = cn->vec_cache_valid &&
                       cn->vec_cache_gen == (uint32_t)cn->icon &&
                       fabsf(cn->vec_cache_w - lo->rect.w) < 1e-4f &&
                       fabsf(cn->vec_cache_h - lo->rect.h) < 1e-4f &&
                       iui_rgba_eq_exact(cn->vec_cache_fill, ic->color);
            if (hit) {
                float dx = lo->rect.x - cn->vec_cache_ox;
                float dy = lo->rect.y - cn->vec_cache_oy;
                if (iui_vec_mesh_append_cached(&plan->vec_mesh,
                                               cn->vec_cache_verts, cn->vec_cache_vtx_count,
                                               cn->vec_cache_indices, cn->vec_cache_idx_count,
                                               dx, dy)) {
                    ic->vec_idx_count = plan->vec_mesh.idx_count - ic->vec_idx_offset;
                }
            } else {
                uint32_t v0 = plan->vec_mesh.vtx_count;
                uint32_t i0 = plan->vec_mesh.idx_count;
                if (iui_icon_tessellate(cn->icon, lo->rect, ic->color, 0.85f, &plan->vec_mesh)) {
                    ic->vec_idx_count = plan->vec_mesh.idx_count - ic->vec_idx_offset;
                    iui_vec_cache_store(ctx, cn, &plan->vec_mesh, v0, i0, lo->rect,
                                        (uint32_t)cn->icon, ic->color,
                                        iui_rgba(0.0f, 0.0f, 0.0f, 0.0f), 0.0f, 0.0f, 0.0f);
                }
            }
        }
    } else if (cn && n->kind[idx] == IUI_NODE_IMAGE && cn->image_id != 0u && self_vis) {
        iui_render_cmd_t *imc = iui_plan_push_cmd(plan, IUI_CMD_IMAGE, h);
        if (imc) {
            imc->rect      = lo->rect;
            imc->radius    = iui_node_radii(ctx, idx);
            imc->asset_id  = cn->image_id;
            imc->color     = cn->image_tint;
            imc->image_fit = cn->image_fit;
        }
    } else if (cn && n->kind[idx] == IUI_NODE_VECTOR && cn->path_count > 0u &&
               (child_xform || iui_rects_overlap_pad(lo->rect, lo->clip_rect, cn->vec_stroke_w + 4.0f))) {
        iui_render_cmd_t *vc = iui_plan_push_cmd(plan, IUI_CMD_VECTOR_PATH, h);
        if (vc) {
            vc->rect           = lo->rect;
            vc->color          = cn->vec_fill;
            vc->border_color   = cn->vec_stroke;
            vc->stroke_w       = cn->vec_stroke_w;
            vc->path_offset    = iui_plan_copy_paths(plan, cn->path_cmds, cn->path_count);
            vc->path_count     = cn->path_count;
            vc->vec_vtx_offset = plan->vec_mesh.vtx_count;
            vc->vec_idx_offset = plan->vec_mesh.idx_count;
            bool hit = cn->vec_cache_valid &&
                       cn->vec_cache_gen == cn->vec_path_gen &&
                       fabsf(cn->vec_cache_w - lo->rect.w) < 1e-4f &&
                       fabsf(cn->vec_cache_h - lo->rect.h) < 1e-4f &&
                       fabsf(cn->vec_cache_vb_w - cn->vec_viewbox_w) < 1e-4f &&
                       fabsf(cn->vec_cache_vb_h - cn->vec_viewbox_h) < 1e-4f &&
                       fabsf(cn->vec_cache_stroke_w - cn->vec_stroke_w) < 1e-4f &&
                       iui_rgba_eq_exact(cn->vec_cache_fill, cn->vec_fill) &&
                       iui_rgba_eq_exact(cn->vec_cache_stroke, cn->vec_stroke);
            if (hit) {
                float dx = lo->rect.x - cn->vec_cache_ox;
                float dy = lo->rect.y - cn->vec_cache_oy;
                (void)iui_vec_mesh_append_cached(&plan->vec_mesh,
                                                 cn->vec_cache_verts, cn->vec_cache_vtx_count,
                                                 cn->vec_cache_indices, cn->vec_cache_idx_count,
                                                 dx, dy);
            } else {
                uint32_t v0 = plan->vec_mesh.vtx_count;
                uint32_t i0 = plan->vec_mesh.idx_count;
                float sx = (cn->vec_viewbox_w > 1e-4f && lo->rect.w > 1e-4f)
                         ? (lo->rect.w / cn->vec_viewbox_w) : 1.0f;
                float sy = (cn->vec_viewbox_h > 1e-4f && lo->rect.h > 1e-4f)
                         ? (lo->rect.h / cn->vec_viewbox_h) : 1.0f;
                if (cn->vec_fill.a > 1e-4f) {
                    (void)iui_vec_tessellate_fill(cn->path_cmds, cn->path_count,
                                                  lo->rect.x, lo->rect.y, sx, sy,
                                                  cn->vec_fill, 0.9f, &plan->vec_mesh);
                }
                if (cn->vec_stroke.a > 1e-4f && cn->vec_stroke_w > 0.0f) {
                    (void)iui_vec_tessellate_stroke(cn->path_cmds, cn->path_count,
                                                    lo->rect.x, lo->rect.y, sx, sy,
                                                    cn->vec_stroke_w, cn->vec_stroke,
                                                    0.9f, &plan->vec_mesh);
                }
                iui_vec_cache_store(ctx, cn, &plan->vec_mesh, v0, i0, lo->rect,
                                    cn->vec_path_gen, cn->vec_fill, cn->vec_stroke,
                                    cn->vec_stroke_w, cn->vec_viewbox_w, cn->vec_viewbox_h);
            }
            vc->vec_idx_count = plan->vec_mesh.idx_count - vc->vec_idx_offset;
        }
    } else if (cn && n->kind[idx] == IUI_NODE_SHADER && !iui_shader_is_null(cn->shader) &&
               self_vis && eff_rect.w > 0.01f && eff_rect.h > 0.01f) {
        iui_render_cmd_t *shc = iui_plan_push_cmd(plan, IUI_CMD_SHADER, h);
        if (shc) {
            shc->rect                = eff_rect;
            shc->radius              = eff_rad;
            shc->opacity             = push_layer ? 1.0f : st->opacity;
            shc->shader_id           = cn->shader.raw;
            shc->shader_param_offset = iui_plan_copy_shader_params(plan, cn->shader_params, cn->shader_param_count);
            shc->shader_param_count  = cn->shader_param_count;
            shc->shader_time_sec     = (float)ctx->frame_subs.time_sec;
            shc->shader_dt_sec       = (float)ctx->frame_subs.dt_sec;
        }
    }

    /* 6. Balanced Clip Scissor & Z-Sorted Children */
    bool clip_empty = false;
    bool did_clip   = false;
    if (push_clip) {
        iui_rect_t  clip_box = eff_rect;
        iui_radii_t clip_rad = eff_rad;
        if (split_bd) {
            float bw = eff_bw;
            clip_box.x += bw;
            clip_box.y += bw;
            clip_box.w  = clip_box.w > 2.0f * bw ? (clip_box.w - 2.0f * bw) : 0.0f;
            clip_box.h  = clip_box.h > 2.0f * bw ? (clip_box.h - 2.0f * bw) : 0.0f;
            clip_rad.tl = eff_rad.tl > bw ? (eff_rad.tl - bw) : 0.0f;
            clip_rad.tr = eff_rad.tr > bw ? (eff_rad.tr - bw) : 0.0f;
            clip_rad.br = eff_rad.br > bw ? (eff_rad.br - bw) : 0.0f;
            clip_rad.bl = eff_rad.bl > bw ? (eff_rad.bl - bw) : 0.0f;
        }
        iui_rect_t clipped = iui_rect_intersect(lo->clip_rect, clip_box);
        clip_empty = (!child_xform && (clipped.w <= 0.0f || clipped.h <= 0.0f));
        if (!clip_empty) {
            iui_render_cmd_t *cp = iui_plan_push_cmd(plan, IUI_CMD_CLIP_PUSH, h);
            if (cp) {
                did_clip = true;
                if (split_bd) cp->border_w = eff_bw;
                if (clipped.x > clip_box.x + 0.5f) { clip_rad.tl = 0.0f; clip_rad.bl = 0.0f; }
                if (clipped.y > clip_box.y + 0.5f) { clip_rad.tl = 0.0f; clip_rad.tr = 0.0f; }
                if (clipped.x + clipped.w < clip_box.x + clip_box.w - 0.5f) { clip_rad.tr = 0.0f; clip_rad.br = 0.0f; }
                if (clipped.y + clipped.h < clip_box.y + clip_box.h - 0.5f) { clip_rad.bl = 0.0f; clip_rad.br = 0.0f; }
                cp->rect   = clipped;
                cp->radius = clip_rad;
            }
        }
    }

    if (!clip_empty && n->first_child[idx] != IUI_INVALID_IDX) {
        bool any_nonzero_z = false;
        for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
            if (n->style_hot[c].z_index != 0) { any_nonzero_z = true; break; }
        }
        if (!any_nonzero_z) {
            /* Fast path (99% of containers): O(C), 0 allocations — direct forward DOM order */
            for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
                iui_compile_node(ctx, c, plan, child_xform);
            }
        } else {
            uint32_t cc = n->child_count[idx];
            iui_paint_child_t stack_buf[32];
            iui_paint_child_t *arr = stack_buf;
            if (cc > 32u) {
                arr = (iui_paint_child_t *)iui_mem_realloc(&ctx->alloc, NULL, (size_t)cc * sizeof(iui_paint_child_t));
            }
            if (arr) {
                uint32_t k = 0u;
                for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX && k < cc; c = n->next_sib[c]) {
                    arr[k].idx   = c;
                    arr[k].z     = n->style_hot[c].z_index;
                    arr[k].order = k;
                    k++;
                }
                iui_sort_paint_children(arr, k);
                for (uint32_t i = 0; i < k; i++) {
                    iui_compile_node(ctx, arr[i].idx, plan, child_xform);
                }
                if (arr != stack_buf) iui_mem_free(&ctx->alloc, arr);
            }
        }
    }

    if (did_clip) {
        (void)iui_plan_push_cmd(plan, IUI_CMD_CLIP_POP, h);
    }

    /* 6b. Modern Unobtrusive Pill Scrollbars (Vertical & Horizontal when overflowing) */
    if (self_vis && (li->flags & (IUI_LH_SCROLL_Y | IUI_LH_SCROLL_X))) {
        for (int axis = 0; axis < 2; axis++) {
            bool horiz = (axis == 1);
            iui_rect_t track, thumb;
            if (!iui_sb_compute_geom(ctx, idx, horiz, &track, &thumb)) continue;
            bool is_drag  = iui_node_eq(ctx->sb_drag_node, h)  && (ctx->sb_drag_horiz  == horiz);
            bool is_hover = iui_node_eq(ctx->sb_hover_node, h) && (ctx->sb_hover_horiz == horiz);
            float pill_t  = (is_drag || is_hover) ? 5.5f : 3.5f;
            float alpha   = is_drag ? 0.55f : (is_hover ? 0.38f : 0.16f);
            iui_rect_t pill = thumb;
            if (horiz) {
                pill.y = thumb.y + (thumb.h - pill_t) * 0.5f;
                pill.h = pill_t;
            } else {
                pill.x = thumb.x + (thumb.w - pill_t) * 0.5f;
                pill.w = pill_t;
            }
            iui_render_cmd_t *sb = iui_plan_push_cmd(plan, IUI_CMD_RECT, h);
            if (sb) {
                sb->rect    = pill;
                sb->radius  = iui_radii_all(pill_t * 0.5f);
                sb->bg_kind = IUI_BG_SOLID;
                sb->color   = iui_rgba_a(ctx->tokens.fg_primary, alpha);
            }
        }
    }

    /* 6c. Deferred Border-Only Pass for Clipped Containers (drawn cleanly over clipped children) */
    if (self_vis && split_bd && bd_col.a > 0.001f) {
        iui_render_cmd_t *bc = iui_plan_push_cmd(plan, IUI_CMD_RECT, h);
        if (bc) {
            bc->rect         = eff_rect;
            bc->radius       = eff_rad;
            bc->bg_kind      = IUI_BG_NONE;
            bc->border_w     = eff_bw;
            bc->border_color = bd_col;
        }
    }

    /* 7. Automatic WCAG 2.4.7 2px Keyboard Focus Ring (inset when outset would clip) */
    if (ctx->keyboard_mode && (st->flags & IUI_SH_FOCUS_RING) && iui_node_eq(ctx->focus_node, h)) {
        iui_render_cmd_t *fr = iui_plan_push_cmd(plan, IUI_CMD_RECT, h);
        if (fr) {
            bool outset_clipped =
                (lo->rect.x - 2.0f < lo->clip_rect.x - 0.25f) ||
                (lo->rect.y - 2.0f < lo->clip_rect.y - 0.25f) ||
                (lo->rect.x + lo->rect.w + 2.0f > lo->clip_rect.x + lo->clip_rect.w + 0.25f) ||
                (lo->rect.y + lo->rect.h + 2.0f > lo->clip_rect.y + lo->clip_rect.h + 0.25f);
            if (outset_clipped) {
                float ins = (lo->rect.w > 8.0f && lo->rect.h > 8.0f) ? 1.0f : 0.0f;
                fr->rect   = (iui_rect_t){ lo->rect.x + ins, lo->rect.y + ins,
                                           lo->rect.w - 2.0f * ins, lo->rect.h - 2.0f * ins };
                fr->radius = (iui_radii_t){
                    eff_rad.tl > ins ? (eff_rad.tl - ins) : 0.0f,
                    eff_rad.tr > ins ? (eff_rad.tr - ins) : 0.0f,
                    eff_rad.br > ins ? (eff_rad.br - ins) : 0.0f,
                    eff_rad.bl > ins ? (eff_rad.bl - ins) : 0.0f,
                };
            } else {
                fr->rect   = (iui_rect_t){ lo->rect.x - 2.0f, lo->rect.y - 2.0f,
                                           lo->rect.w + 4.0f, lo->rect.h + 4.0f };
                fr->radius = (iui_radii_t){ eff_rad.tl + 2.0f, eff_rad.tr + 2.0f,
                                            eff_rad.br + 2.0f, eff_rad.bl + 2.0f };
            }
            fr->bg_kind      = IUI_BG_NONE;
            fr->border_w     = 2.0f;
            fr->border_color = ctx->tokens.focus_ring;
        }
    }

    if (push_layer) {
        (void)iui_plan_push_cmd(plan, IUI_CMD_LAYER_POP, h);
    }
}

bool iui_render_plan_compile(iui_ctx_t *ctx, iui_win_t win, iui_render_plan_t *plan, bool force) {
    if (!ctx || !plan) return false;
    uint32_t widx = 0u, ridx = 0u;
    if (!iui_win_resolve(ctx, win, &widx)) return false;
    if (!iui_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return false;

    uint8_t d = ctx->nodes.dirty[ridx];
    if (!force && (d & (IUI_DIRTY_PAINT | IUI_DIRTY_PAINT_SUBTREE | IUI_DIRTY_LAYOUT | IUI_DIRTY_SUBTREE)) == 0u) {
        return false;
    }

    plan->cmd_count          = 0u;
    plan->text_len           = 0u;
    plan->span_count         = 0u;
    plan->path_count         = 0u;
    plan->shader_param_count = 0u;
    plan->source_ctx         = ctx;
    plan->theme_bg           = ctx->tokens.surface_base;
    plan->theme_accent       = ctx->tokens.accent;
    plan->reduced_motion     = ctx->calm_motion;
    plan->has_pointer         = ctx->has_hover_pos;
    plan->pointer_x           = ctx->hover_x;
    plan->pointer_y           = ctx->hover_y;
    plan->shader_render_scale = iui_shader_render_scale(ctx);
    iui_vec_mesh_clear(&plan->vec_mesh);

    iui_compile_node(ctx, ridx, plan, false);
    plan->compile_count++;
    if (ctx->trace_enabled) {
        iui_trace_record(ctx, IUI_TRACE_RENDER_COMPILE, win.raw,
                         plan->cmd_count, 0u, plan->compile_count);
    }
    return true;
}
