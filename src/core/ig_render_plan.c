#include "ig_internal.h"

#include <math.h>
#include <string.h>

uint32_t g_ig_canvas_hooks_registered = 0u;

void ig_canvas_hook_retain_(void) {
    g_ig_canvas_hooks_registered++;
}

void ig_canvas_hook_release_(void) {
    if (g_ig_canvas_hooks_registered > 0u) g_ig_canvas_hooks_registered--;
}

void ig_render_plan_init(ig_render_plan_t *plan, ig_alloc_t alloc) {
    if (!plan) return;
    memset(plan, 0, sizeof(*plan));
    plan->alloc               = alloc.realloc_fn ? alloc : ig_alloc_default();
    plan->shader_render_scale = 1.0f;
    ig_vec_mesh_init(&plan->vec_mesh, plan->alloc);
}

void ig_render_plan_free(ig_render_plan_t *plan) {
    if (!plan) return;
    ig_mem_free(&plan->alloc, plan->cmds);
    ig_mem_free(&plan->alloc, plan->text_arena);
    ig_mem_free(&plan->alloc, plan->spans);
    ig_mem_free(&plan->alloc, plan->path_cmds);
    ig_mem_free(&plan->alloc, plan->shader_params);
    ig_vec_mesh_free(&plan->vec_mesh);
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

static ig_render_cmd_t *ig_plan_push_cmd(ig_render_plan_t *plan, ig_cmd_kind_t kind, ig_node_t node) {
    if (plan->cmd_count >= plan->cmd_cap) {
        uint32_t ncap = plan->cmd_cap ? plan->cmd_cap * 2u : 256u;
        ig_render_cmd_t *nc = (ig_render_cmd_t *)ig_mem_realloc(
            &plan->alloc, plan->cmds, (size_t)ncap * sizeof(ig_render_cmd_t));
        if (!nc) return NULL;
        plan->cmds    = nc;
        plan->cmd_cap = ncap;
    }
    ig_render_cmd_t *cmd = &plan->cmds[plan->cmd_count++];
    memset(cmd, 0, sizeof(*cmd));
    cmd->kind    = kind;
    cmd->node    = node;
    cmd->opacity = 1.0f;
    return cmd;
}

ig_render_cmd_t *ig_render_plan_push_cmd(ig_render_plan_t *plan, ig_cmd_kind_t kind, ig_node_t node) {
    return ig_plan_push_cmd(plan, kind, node);
}

void ig_render_plan_push_highlight_rect(ig_render_plan_t *plan, ig_node_t node,
                                         ig_rect_t rect, float radius,
                                         ig_rgba_t fill, float border_w, ig_rgba_t border) {
    if (!plan || rect.w <= 0.5f || rect.h <= 0.5f) return;
    ig_render_cmd_t *rc = ig_plan_push_cmd(plan, IG_CMD_RECT, node);
    if (!rc) return;
    rc->rect         = rect;
    rc->radius       = ig_radii_all(radius);
    rc->bg_kind      = IG_BG_SOLID;
    rc->color        = fill;
    rc->border_w     = border_w;
    rc->border_color = border;
}

static void ig_emit_text_selection_rects(ig_ctx_t *ctx, ig_render_plan_t *plan,
                                         const ig_tokens_t *tok,
                                         ig_node_t h, const ig_node_content_t *cn,
                                         ig_rect_t rect,
                                         float fpx, bool mono, bool overlay_pills) {
    if (!cn || cn->sel_anchor == cn->sel_cursor) return;
    if (overlay_pills && !ig_text_range_overlaps_pill(cn, 0u, cn->text_len)) return;

    uint32_t a = cn->sel_anchor <= cn->text_len ? cn->sel_anchor : cn->text_len;
    uint32_t b = cn->sel_cursor <= cn->text_len ? cn->sel_cursor : cn->text_len;
    uint32_t slo = a < b ? a : b;
    uint32_t shi = a < b ? b : a;
    if (overlay_pills && !ig_text_range_overlaps_pill(cn, slo, shi)) return;

    float line_h = ceilf(fpx * 1.38f);
    float max_w = rect.w > 1.0f ? rect.w : 1e6f;
    uint8_t sel_wt    = g_ig_typo_ext_registered ? ig_text_effective_weight(cn, cn->type_role) : ig_type_role_weight(cn->type_role);
    uint8_t sel_flags = g_ig_typo_ext_registered ? ig_text_meas_flags(cn) : 0u;
    float   sel_ls    = g_ig_typo_ext_registered ? ig_clamp_letter_spacing_em(cn->letter_spacing_em) : 0.0f;
    ig_rgba_t sel_col = overlay_pills
        ? ig_rgba_a(tok->accent, tok->is_dark ? 0.40f : 0.34f)
        : ig_rgba_a(tok->accent, tok->is_dark ? 0.34f : 0.26f);
    float y_off = overlay_pills ? 0.5f : 0.0f;
    float h_pad = overlay_pills ? 1.0f : 0.0f;

    float ly = rect.y;
    uint32_t pos = 0u;
    uint32_t lnum = 0u;
    ig_text_line_t ln;
    while (ig_text_next_line_ex(ctx, cn->text, cn->text_len, cn->spans, cn->span_count,
                                fpx, mono, sel_wt, sel_flags, sel_ls, cn->wrap, max_w, pos, &ln)) {
        uint32_t ls = ln.start, le = ln.end;
        if (shi > ls && slo < le) {
            uint32_t r0 = slo > ls ? slo : ls;
            uint32_t r1 = shi < le ? shi : le;
            float align_dx = 0.0f;
            if (cn->text_align != 0u && le > ls) {
                if (cn->text_align == (uint8_t)IG_TEXT_CENTER) {
                    align_dx = fmaxf(0.0f, (rect.w - ln.width) * 0.5f);
                } else if (cn->text_align == (uint8_t)IG_TEXT_RIGHT) {
                    align_dx = fmaxf(0.0f, rect.w - ln.width);
                }
            }
            if (g_ig_spans_registered && cn->spans && cn->span_count > 0u) {
                uint32_t p = r0;
                while (p < r1) {
                    uint32_t seg_end = r1;
                    const ig_text_span_t *sp = ig_layout_span_at(cn->spans, cn->span_count, p, r1, &seg_end);
                    bool is_pill = ig_span_has_pill(sp);
                    while (seg_end < r1) {
                        uint32_t next_end = r1;
                        const ig_text_span_t *nsp = ig_layout_span_at(cn->spans, cn->span_count,
                                                                      seg_end, r1, &next_end);
                        if (ig_span_has_pill(nsp) != is_pill) break;
                        seg_end = next_end;
                    }
                    if (is_pill == overlay_pills) {
                        float x0 = 0.0f, x1 = 0.0f;
                        ig_text_measure_highlight_x(ctx, cn, fpx, mono, sel_wt, ls, p, seg_end, &x0, &x1);
                        if (x1 > x0 + 0.5f) {
                            ig_rect_t sr = { rect.x + align_dx + x0, ly + y_off, x1 - x0, line_h - h_pad };
                            ig_render_plan_push_highlight_rect(plan, h, sr, 3.0f, sel_col, 0.0f,
                                                               ig_rgba(0.0f, 0.0f, 0.0f, 0.0f));
                        }
                    }
                    p = seg_end;
                }
            } else if (!overlay_pills) {
                float x0 = 0.0f, x1 = 0.0f;
                ig_text_measure_highlight_x(ctx, cn, fpx, mono, sel_wt, ls, r0, r1, &x0, &x1);
                if (x1 > x0 + 0.5f) {
                    ig_rect_t sr = { rect.x + align_dx + x0, ly, x1 - x0, line_h };
                    ig_render_plan_push_highlight_rect(plan, h, sr, 3.0f, sel_col, 0.0f,
                                                       ig_rgba(0.0f, 0.0f, 0.0f, 0.0f));
                }
            }
        }
        ly += line_h;
        pos = ln.next_pos;
        lnum++;
        if (cn->wrap && cn->max_lines > 0u && lnum >= (uint32_t)cn->max_lines) break;
    }
}

static uint32_t ig_plan_copy_text(ig_render_plan_t *plan, const char *s, uint32_t len) {
    if (!s || len == 0u) return 0u;
    if (plan->text_len + len + 1u > plan->text_cap) {
        uint32_t ncap = plan->text_cap ? plan->text_cap * 2u : 1024u;
        while (ncap < plan->text_len + len + 1u) ncap *= 2u;
        char *nt = (char *)ig_mem_realloc(&plan->alloc, plan->text_arena, ncap);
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

uint32_t ig_render_plan_copy_text(ig_render_plan_t *plan, const char *s, uint32_t len) {
    return ig_plan_copy_text(plan, s, len);
}

static uint32_t ig_plan_copy_spans(ig_render_plan_t *plan, const ig_text_span_t *spans, uint32_t count) {
    if (!spans || count == 0u) return 0u;
    if (plan->span_count + count > plan->span_cap) {
        uint32_t ncap = plan->span_cap ? plan->span_cap * 2u : 64u;
        while (ncap < plan->span_count + count) ncap *= 2u;
        ig_text_span_t *ns = (ig_text_span_t *)ig_mem_realloc(
            &plan->alloc, plan->spans, (size_t)ncap * sizeof(ig_text_span_t));
        if (!ns) return 0u;
        plan->spans    = ns;
        plan->span_cap = ncap;
    }
    uint32_t off = plan->span_count;
    memcpy(plan->spans + off, spans, (size_t)count * sizeof(ig_text_span_t));
    plan->span_count += count;
    return off;
}

static uint32_t ig_plan_copy_paths(ig_render_plan_t *plan, const ig_path_cmd_t *cmds, uint32_t count) {
    if (!cmds || count == 0u) return 0u;
    if (plan->path_count + count > plan->path_cap) {
        uint32_t ncap = plan->path_cap ? plan->path_cap * 2u : 64u;
        while (ncap < plan->path_count + count) ncap *= 2u;
        ig_path_cmd_t *np = (ig_path_cmd_t *)ig_mem_realloc(
            &plan->alloc, plan->path_cmds, (size_t)ncap * sizeof(ig_path_cmd_t));
        if (!np) return 0u;
        plan->path_cmds = np;
        plan->path_cap  = ncap;
    }
    uint32_t off = plan->path_count;
    memcpy(plan->path_cmds + off, cmds, (size_t)count * sizeof(ig_path_cmd_t));
    plan->path_count += count;
    return off;
}

static uint32_t ig_plan_copy_shader_params(ig_render_plan_t *plan, const float *params, uint32_t count) {
    if (!params || count == 0u) return 0u;
    if (count > IG_SHADER_MAX_PARAMS) count = IG_SHADER_MAX_PARAMS;
    if (plan->shader_param_count + count > plan->shader_param_cap) {
        uint32_t ncap = plan->shader_param_cap ? (plan->shader_param_cap * 2u) : 256u;
        while (ncap < plan->shader_param_count + count) ncap *= 2u;
        float *np = (float *)ig_mem_realloc(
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
    int32_t  z;
    uint32_t order;
} ig_paint_child_t;

static void ig_sort_paint_children(ig_paint_child_t *arr, uint32_t n) {
    /* Ascending z_index, then ascending DOM order (back-to-front) */
    for (uint32_t i = 1u; i < n; i++) {
        ig_paint_child_t key = arr[i];
        uint32_t j = i;
        while (j > 0u) {
            ig_paint_child_t prev = arr[j - 1u];
            bool key_behind = (key.z < prev.z) || (key.z == prev.z && key.order < prev.order);
            if (!key_behind) break;
            arr[j] = prev;
            j--;
        }
        arr[j] = key;
    }
}

static bool ig_rgba_eq_exact(ig_rgba_t a, ig_rgba_t b) {
    return fabsf(a.r - b.r) < 1e-5f && fabsf(a.g - b.g) < 1e-5f &&
           fabsf(a.b - b.b) < 1e-5f && fabsf(a.a - b.a) < 1e-5f;
}

static bool ig_rects_overlap_pad(ig_rect_t a, ig_rect_t clip, float pad) {
    if (clip.w <= 0.0f || clip.h <= 0.0f) return false;
    return (a.x + a.w + pad > clip.x) && (a.x - pad < clip.x + clip.w) &&
           (a.y + a.h + pad > clip.y) && (a.y - pad < clip.y + clip.h);
}

static bool ig_vec_mesh_append_cached(ig_vec_mesh_t *dst,
                                       const ig_vec_vtx_t *src_v, uint32_t vc,
                                       const uint32_t *src_i, uint32_t ic,
                                       float dx, float dy) {
    if (!dst || vc == 0u || ic == 0u) return false;
    uint32_t need_v = dst->vtx_count + vc;
    if (need_v > dst->vtx_cap) {
        uint32_t ncap = dst->vtx_cap ? dst->vtx_cap * 2u : 256u;
        while (ncap < need_v) ncap *= 2u;
        ig_vec_vtx_t *nv = (ig_vec_vtx_t *)ig_mem_realloc(
            &dst->alloc, dst->verts, (size_t)ncap * sizeof(ig_vec_vtx_t));
        if (!nv) return false;
        dst->verts   = nv;
        dst->vtx_cap = ncap;
    }
    uint32_t need_i = dst->idx_count + ic;
    if (need_i > dst->idx_cap) {
        uint32_t ncap = dst->idx_cap ? dst->idx_cap * 2u : 512u;
        while (ncap < need_i) ncap *= 2u;
        uint32_t *ni = (uint32_t *)ig_mem_realloc(
            &dst->alloc, dst->indices, (size_t)ncap * sizeof(uint32_t));
        if (!ni) return false;
        dst->indices = ni;
        dst->idx_cap = ncap;
    }
    uint32_t base_v = dst->vtx_count;
    ig_vec_vtx_t *dv = dst->verts + base_v;
    if (fabsf(dx) < 1e-5f && fabsf(dy) < 1e-5f) {
        memcpy(dv, src_v, (size_t)vc * sizeof(ig_vec_vtx_t));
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

static void ig_vec_cache_store(ig_ctx_t *ctx, ig_node_content_t *cn,
                                const ig_vec_mesh_t *mesh,
                                uint32_t v0, uint32_t i0,
                                ig_rect_t rect, uint32_t gen,
                                ig_rgba_t fill, ig_rgba_t stroke, float stroke_w,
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
        ig_vec_vtx_t *nv = (ig_vec_vtx_t *)ig_mem_realloc(
            &ctx->alloc, cn->vec_cache_verts, (size_t)vc * sizeof(ig_vec_vtx_t));
        if (!nv) return;
        cn->vec_cache_verts   = nv;
        cn->vec_cache_vtx_cap = vc;
    }
    if (ic > cn->vec_cache_idx_cap) {
        uint32_t *ni = (uint32_t *)ig_mem_realloc(
            &ctx->alloc, cn->vec_cache_indices, (size_t)ic * sizeof(uint32_t));
        if (!ni) return;
        cn->vec_cache_indices = ni;
        cn->vec_cache_idx_cap = ic;
    }
    memcpy(cn->vec_cache_verts, mesh->verts + v0, (size_t)vc * sizeof(ig_vec_vtx_t));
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

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static void ig_compile_node(ig_ctx_t *ctx, uint32_t idx, ig_render_plan_t *plan,
                            const ig_tokens_t *tok, bool in_xform,
                            float slide_dx, float slide_dy, ig_rect_t parent_clip, bool use_parent_clip) {
    ig_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx]) return;
    if (ig_node_is_display_hidden(ctx, idx)) {
        n->dirty[idx] &= (uint8_t)~(IG_DIRTY_PAINT | IG_DIRTY_PAINT_SUBTREE);
        return;
    }

    const ig_style_hot_t  *st  = &n->style_hot[idx];
    const ig_style_ext_t  *stx = ig_node_style_ext_ro(ctx, idx);
    const ig_layout_hot_t *li  = &n->layout_hot[idx];
    const ig_layout_out_t *lo  = &n->layout_out[idx];
    ig_node_content_t     *cn  = ig_node_content_mut_if(ctx, idx);
    ig_node_t h = ig_node_from_idx(ctx, idx);

    n->dirty[idx] &= (uint8_t)~(IG_DIRTY_PAINT | IG_DIRTY_PAINT_SUBTREE);
    if (st->opacity <= 0.001f) return;

    ig_tokens_t local_tok;
    if (ctx->accent_scope_count > 0u && stx && stx->has_accent_override) {
        ig_tokens_build(&local_tok, &ctx->theme, &stx->accent_override);
        tok = &local_tok;
    }

    /* Compute paint-only modulated rect (zero-layout sticky offsets, slider fills/thumbs & progress bars) */
    float sdx = 0.0f, sdy = 0.0f;
    if (g_ig_sticky_hooks_registered && li->pos == (uint8_t)IG_POS_STICKY) {
        ig_node_sticky_offset(ctx, idx, &sdx, &sdy);
    }
    ig_rect_t eff_rect = lo->rect;
    float child_dx = slide_dx + sdx;
    float child_dy = slide_dy + sdy;
    eff_rect.x += child_dx;
    eff_rect.y += child_dy;
    if (stx) {
        if (stx->use_paint_frac) {
            float wf = ig_clampf(stx->paint_w_frac, 0.0f, 1.0f);
            float hf = ig_clampf(stx->paint_h_frac, 0.0f, 1.0f);
            float nw = eff_rect.w * wf;
            float nh = eff_rect.h * hf;
            if (stx->paint_from_bottom) eff_rect.y += (eff_rect.h - nh);
            eff_rect.w = nw;
            eff_rect.h = nh;
        }
        if (stx->use_paint_slide) {
            uint32_t pidx = n->parent[idx];
            if (pidx != IG_INVALID_IDX && n->alive[pidx]) {
                const ig_rect_t pr = n->layout_out[pidx].rect;
                float travel_x = pr.w > eff_rect.w ? (pr.w - eff_rect.w) : 0.0f;
                float travel_y = pr.h > eff_rect.h ? (pr.h - eff_rect.h) : 0.0f;
                float dx = ig_clampf(stx->paint_slide_x, 0.0f, 1.0f) * travel_x;
                float dy = -ig_clampf(stx->paint_slide_y, 0.0f, 1.0f) * travel_y;
                eff_rect.x += dx;
                eff_rect.y += dy;
                child_dx   += dx;
                child_dy   += dy;
            }
        }
    }

    /* 1. Optional 2D Affine Transform / Group Opacity Layer */
    ig_rect_t cur_clip = use_parent_clip ? parent_clip : lo->clip_rect;
    bool in_sticky     = use_parent_clip ||
                         (g_ig_sticky_hooks_registered && li->pos == (uint8_t)IG_POS_STICKY &&
                          (fabsf(sdx) > 0.001f || fabsf(sdy) > 0.001f));
    bool has_tf        = (stx != NULL && stx->has_transform);
    bool child_xform   = in_xform || has_tf;
    bool self_vis      = child_xform || ig_rects_overlap_pad(eff_rect, cur_clip, 4.0f);
    bool push_clip     = (li->flags & (IG_LH_SCROLL_X | IG_LH_SCROLL_Y | IG_LH_CLIP_OVERFLOW)) != 0u;
    if (push_clip) {
        ig_rect_t pre_clipped = child_xform ? eff_rect : ig_rect_intersect(cur_clip, eff_rect);
        if (pre_clipped.w <= 0.01f || pre_clipped.h <= 0.01f) {
            /* Entire clipped container & its children have zero visible area */
            bool has_sh = (stx && stx->shadow.enabled) || (st->elev != (uint8_t)IG_ELEV_0);
            if (!has_sh) return;
        }
    }

    bool push_layer = has_tf || st->opacity < 0.999f;
    if (push_layer) {
        ig_render_cmd_t *lc = ig_plan_push_cmd(plan, IG_CMD_LAYER_PUSH, h);
        if (lc) {
            lc->rect      = eff_rect;
            lc->opacity   = st->opacity;
            lc->transform = has_tf ? stx->transform : ig_affine_identity();
        }
    }

    /* Check tactile hover/press state once so shadow, inner rim, sheen, and overlay stay in lockstep */
    bool is_hov = false;
    bool is_prs = false;
    bool tactile_node = self_vis && eff_rect.w > 0.0f && eff_rect.h > 0.0f &&
                        !(st->flags & IG_SH_INTERACTIVE) && ig_node_is_tactile(ctx, idx);
    if (tactile_node) {
        for (uint32_t hi = 0u; hi < ctx->hover_chain_len; hi++) {
            if (ig_node_eq(ctx->hover_chain[hi], h)) { is_hov = true; break; }
        }
        if (!ig_node_is_null(ctx->press_target) && ctx->press_button == 0u) {
            ig_node_t pc = ctx->press_target;
            while (!ig_node_is_null(pc)) {
                if (ig_node_eq(pc, h)) { is_prs = true; break; }
                pc = ig_node_parent(ctx, pc);
            }
        }
    }

    /* 2. Analytical SDF Box Shadow (from explicit shadow or Stitch-calibrated elevation preset) */
    ig_shadow_t sh;
    if (stx) {
        sh = stx->shadow;
    } else {
        memset(&sh, 0, sizeof(sh));
    }
    if (!sh.enabled && st->elev != (uint8_t)IG_ELEV_0) {
        sh.enabled = true;
        sh.ox      = 0.0f;
        /* Cool slate shadow tint (#0F172A) on Light mode matching Stitch; pure black on Dark */
        float sr = tok->is_dark ? 0.0f : 0.059f;
        float sg = tok->is_dark ? 0.0f : 0.090f;
        float sb = tok->is_dark ? 0.0f : 0.165f;
        if (st->elev == (uint8_t)IG_ELEV_1) {
            sh.oy     = tok->is_dark ? 2.5f : 2.0f;
            sh.blur   = tok->is_dark ? 8.5f : 7.5f;
            sh.spread = 0.0f;
            sh.color  = ig_rgba(sr, sg, sb, tok->is_dark ? 0.46f : 0.12f);
        } else if (st->elev == (uint8_t)IG_ELEV_2) {
            sh.oy     = tok->is_dark ? 10.0f : 12.0f;
            sh.blur   = tok->is_dark ? 28.0f : 34.0f;
            sh.spread = 0.0f;
            sh.color  = ig_rgba(sr, sg, sb, tok->is_dark ? 0.54f : 0.11f);
        } else {
            sh.oy     = tok->is_dark ? 14.0f : 16.0f;
            sh.blur   = tok->is_dark ? 38.0f : 42.0f;
            sh.spread = 0.0f;
            sh.color  = ig_rgba(sr, sg, sb, tok->is_dark ? 0.64f : 0.17f);
        }
        /* Grounded depression when actively pressed under pointer */
        if (is_prs && is_hov) {
            sh.oy      *= 0.45f;
            sh.blur    *= 0.65f;
            sh.color.a *= 0.72f;
        }
    }
    /* Effective theme corner-radius scaling (exact identity when theme.corner_radius == 6px) */
    ig_radii_t eff_rad = ig_node_radii(ctx, idx);
    if (fabsf(ctx->theme.corner_radius - 6.0f) > 0.01f && eff_rect.w > 0.0f && eff_rect.h > 0.0f) {
        float min_dim = eff_rect.w < eff_rect.h ? eff_rect.w : eff_rect.h;
        float half_d  = min_dim * 0.5f;
        float rscale  = ctx->theme.corner_radius / 6.0f;
        /* Preserve circular/pill shapes (radius >= 45% of min dim); scale rectangular card/control radii */
        if (eff_rad.tl > 0.1f && eff_rad.tl < half_d * 0.90f) eff_rad.tl = ig_clampf(eff_rad.tl * rscale, 0.0f, half_d);
        if (eff_rad.tr > 0.1f && eff_rad.tr < half_d * 0.90f) eff_rad.tr = ig_clampf(eff_rad.tr * rscale, 0.0f, half_d);
        if (eff_rad.br > 0.1f && eff_rad.br < half_d * 0.90f) eff_rad.br = ig_clampf(eff_rad.br * rscale, 0.0f, half_d);
        if (eff_rad.bl > 0.1f && eff_rad.bl < half_d * 0.90f) eff_rad.bl = ig_clampf(eff_rad.bl * rscale, 0.0f, half_d);
    }

    if (sh.enabled && eff_rect.w > 0.01f && eff_rect.h > 0.01f) {
        ig_rect_t sh_bounds = { eff_rect.x + sh.ox, eff_rect.y + sh.oy, eff_rect.w, eff_rect.h };
        float sh_pad = (st->elev == (uint8_t)IG_ELEV_1)
                     ? (sh.blur * 2.0f + fabsf(sh.spread) + 2.0f)
                     : (sh.blur * 1.85f + fabsf(sh.spread) + 2.0f);
        if (child_xform || ig_rects_overlap_pad(sh_bounds, lo->clip_rect, sh_pad)) {
            ig_render_cmd_t *sc = ig_plan_push_cmd(plan, IG_CMD_SHADOW, h);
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
        if (ctx->gpu_tier >= IG_GPU_TIER_FULL) {
            ig_render_cmd_t *bc = ig_plan_push_cmd(plan, IG_CMD_BACKDROP_BLUR, h);
            if (bc) {
                bc->rect           = eff_rect;
                bc->radius         = eff_rad;
                bc->blur_px        = stx->backdrop_blur_px;
                bc->glass_crystal  = stx->glass_crystal;
                bc->glass_bevel_px = stx->glass_bevel_px;
                if (stx->glass_crystal) {
                    bc->color = (st->bg_tok != (uint8_t)IG_TOK_NONE)
                              ? ig_tok_color(tok, (ig_color_tok_t)st->bg_tok)
                              : ((st->bg_kind == (uint8_t)IG_BG_SOLID) ? st->bg_color : tok->surface_card);
                    bc->border_color = tok->accent;
                    if (st->bg_kind == (uint8_t)IG_BG_SOLID) {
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
    bool has_bg    = ((st->bg_kind != (uint8_t)IG_BG_NONE) || tier_tonal_glass) && !crystal_fused_bg;
    bool has_bd    = (st->border_w > 0.0f) || (tier_tonal_glass && stx && stx->glass_crystal);
    float eff_bw   = (st->border_w > 0.0f) ? st->border_w : ((tier_tonal_glass && stx && stx->glass_crystal) ? 1.0f : 0.0f);
    bool split_bd  = push_clip && has_bd && eff_rect.w > 0.01f && eff_rect.h > 0.01f;
    bool split_rim = push_clip && has_bg && st->inner_rim_q > 0u && eff_rect.w > 0.01f && eff_rect.h > 0.01f;
    float eff_rim = 0.0f, eff_light_perim = 0.0f;
    ig_rgba_t eff_rim_bg = ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
    if (has_bg && st->inner_rim_q > 0u) {
        eff_rim = (float)st->inner_rim_q / 255.0f;
        if (is_prs && is_hov)       eff_rim *= 0.25f;
        else if (is_hov && !is_prs) eff_rim = ig_clampf(eff_rim * 1.25f, 0.0f, 0.36f);
        if (!tok->is_dark && st->border_w < 0.01f) {
            eff_light_perim = (st->flags & IG_SH_TACTILE_SHEEN) ? 0.12f : 0.07f;
        }
    }
    ig_rgba_t bd_col = (st->border_tok != (uint8_t)IG_TOK_NONE)
                      ? ig_tok_color(tok, (ig_color_tok_t)st->border_tok)
                      : ((st->border_w > 0.0f) ? ig_node_border_color_raw(ctx, idx) : tok->border_subtle);
    /* Tactile outline buttons (IG_BTN_OUTLINE) using BORDER_SUBTLE get a refined translucent hairline
     * (~13% sRGB Dark / ~14.5% Light), while recessed inputs/selects & dividers stay whisper-thin (~6.5%). */
    const ig_node_a11y_t *a11y_ro = ig_node_a11y_ro(ctx, idx);
    bool is_outline_btn = has_bd && tactile_node && a11y_ro &&
                          (a11y_ro->role == (uint8_t)IG_A11Y_ROLE_BUTTON) &&
                          (st->border_tok == (uint8_t)IG_TOK_BORDER_SUBTLE);
    if (is_outline_btn) {
        /* Linear-light calibrated translucent hairline (~13% sRGB Dark / ~14.5% Light) */
        bd_col = ig_rgba_a(tok->fg_primary, tok->is_dark ? 0.048f : 0.145f);
    }
    bool is_recessed_ctrl = has_bg && a11y_ro &&
                            (a11y_ro->role == (uint8_t)IG_A11Y_ROLE_TEXTBOX ||
                             a11y_ro->role == (uint8_t)IG_A11Y_ROLE_COMBOBOX) &&
                            (st->bg_tok == (uint8_t)IG_TOK_SURFACE_BASE);

    if (self_vis && (has_bg || (has_bd && !split_bd)) && eff_rect.w > 0.01f && eff_rect.h > 0.01f) {
        ig_render_cmd_t *rc = ig_plan_push_cmd(plan, IG_CMD_RECT, h);
        if (rc) {
            ig_bg_kind_t eff_bg_kind = (st->bg_kind != (uint8_t)IG_BG_NONE)
                                      ? (ig_bg_kind_t)st->bg_kind
                                      : (tier_tonal_glass ? IG_BG_SOLID : IG_BG_NONE);
            ig_rgba_t eff_bg_col = ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
            if (has_bg) {
                if (st->bg_tok != (uint8_t)IG_TOK_NONE) {
                    eff_bg_col = ig_tok_color(tok, (ig_color_tok_t)st->bg_tok);
                } else if (st->bg_kind != (uint8_t)IG_BG_NONE) {
                    eff_bg_col = st->bg_color;
                } else if (tier_tonal_glass) {
                    eff_bg_col = tok->surface_card;
                }
                if (tier_tonal_glass && eff_bg_kind == IG_BG_SOLID) {
                    float min_a = tok->is_dark ? 0.90f : 0.92f;
                    if (eff_bg_col.a < min_a) eff_bg_col.a = min_a;
                }
            }
            rc->rect            = eff_rect;
            rc->radius          = eff_rad;
            rc->bg_kind         = has_bg ? eff_bg_kind : IG_BG_NONE;
            rc->color           = (has_bg && is_recessed_ctrl)
                                ? ig_rgba_a(ctx->theme.bg_dark, 1.0f)
                                : eff_bg_col;
            rc->border_w        = split_bd ? 0.0f : eff_bw;
            rc->border_color    = split_bd ? ig_rgba(0.0f, 0.0f, 0.0f, 0.0f) : bd_col;
            eff_rim_bg = rc->color;
            if (!split_rim && eff_rim > 0.0f) {
                rc->inner_rim   = eff_rim;
                rc->light_perim = eff_light_perim;
            }
            if (has_bg && (st->flags & IG_SH_TACTILE_SHEEN)) {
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
            ig_render_cmd_t *mc = ig_plan_push_cmd(plan, IG_CMD_RECT, h);
            if (mc) {
                mc->rect   = eff_rect;
                mc->radius = (eff_rad.tl > 0.1f || eff_rad.tr > 0.1f)
                           ? eff_rad : ig_radii_all(tok->rad_sm);
                bool solid_accent = (st->bg_kind == (uint8_t)IG_BG_SOLID) &&
                                    (st->bg_tok == (uint8_t)IG_TOK_ACCENT ||
                                     st->bg_tok == (uint8_t)IG_TOK_WARNING_BG ||
                                     st->bg_tok == (uint8_t)IG_TOK_DANGER_BG);
                bool solid_mono   = (st->bg_kind == (uint8_t)IG_BG_SOLID) &&
                                    (st->bg_tok == (uint8_t)IG_TOK_FG_PRIMARY);
                if (is_prs && is_hov) {
                    mc->bg_kind = IG_BG_SOLID;
                    mc->color   = solid_mono
                                ? ig_rgba_a(tok->surface_base, 0.18f)
                                : (solid_accent
                                   ? ig_rgba(0.0f, 0.0f, 0.0f, 0.14f)
                                   : ig_rgba_a(tok->fg_primary, tok->is_dark ? 0.11f : 0.09f));
                    if (st->border_w > 0.0f) {
                        if (split_bd) {
                            bd_col = tok->border_strong;
                        } else {
                            mc->border_w     = st->border_w;
                            mc->border_color = tok->border_strong;
                        }
                    }
                } else if (is_hov) {
                    mc->bg_kind = IG_BG_SOLID;
                    mc->color   = solid_mono
                                ? ig_rgba_a(tok->surface_base, 0.09f)
                                : (solid_accent
                                   ? ig_rgba(1.0f, 1.0f, 1.0f, 0.10f)
                                   : tok->surface_hover);
                    if (st->border_w > 0.0f && st->border_tok == (uint8_t)IG_TOK_BORDER_SUBTLE) {
                        ig_rgba_t hbc = ig_rgba_a(tok->fg_primary,
                                                    tok->is_dark ? 0.085f : 0.16f);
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

    /* 5. Leaf Content Primitives (culled cleanly when completely outside clip_rect or zero-area) */
    if (cn && n->kind[idx] == IG_NODE_TEXT && cn->text_len > 0u &&
        eff_rect.w > 0.01f && eff_rect.h > 0.01f &&
        (child_xform || ig_rects_overlap_pad(eff_rect, cur_clip, 8.0f))) {
        float fpx = ig_tok_font_px(tok, cn->type_role);
        bool mono = cn->monospace || ig_type_role_is_mono(cn->type_role);

        /* Emit translucent selection highlight rects behind non-pill text (0 layout passes!) */
        if (cn->sel_anchor != cn->sel_cursor) {
            ig_emit_text_selection_rects(ctx, plan, tok, h, cn, eff_rect, fpx, mono, false);
        }

        /* Optional Find-in-Page match highlights behind non-pill text (0 B when ig_win_find() is unused!) */
        if (g_ig_find_hooks_registered && ctx->find_emit_highlights) {
            ctx->find_emit_highlights(ctx, idx, plan, false);
        }

        ig_render_cmd_t *tc = ig_plan_push_cmd(plan, IG_CMD_TEXT, h);
        if (tc) {
            tc->rect        = eff_rect;
            tc->color       = (cn->fg_tok != IG_TOK_NONE)
                            ? ig_tok_color(tok, cn->fg_tok) : cn->fg_color;
            tc->font_px           = fpx;
            tc->font_weight       = g_ig_typo_ext_registered ? ig_text_effective_weight(cn, cn->type_role)
                                                             : ig_type_role_weight(cn->type_role);
            tc->text_align        = cn->text_align;
            tc->monospace         = mono;
            tc->wrap              = cn->wrap;
            tc->tabular_nums      = g_ig_typo_ext_registered ? cn->tabular_nums : false;
            tc->letter_spacing_em = g_ig_typo_ext_registered ? ig_clamp_letter_spacing_em(cn->letter_spacing_em) : 0.0f;

            uint8_t tc_flags = g_ig_typo_ext_registered ? ig_text_meas_flags(cn) : 0u;
            float tc_ls      = tc->letter_spacing_em;

            float rem_px = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
            float pl = ig_len_resolve(ig_lh_len(li->pad_l, li->pad_l_u), lo->rect.w, rem_px, 0.0f);
            float pr = ig_len_resolve(ig_lh_len(li->pad_r, li->pad_r_u), lo->rect.w, rem_px, 0.0f);
            float box_w = lo->rect.w > (pl + pr) ? (lo->rect.w - pl - pr) : 0.0f;

            bool prewrapped = false;
            if (cn->wrap && box_w > 0.5f) {
                bool prewrap_cache_hit = (cn->prewrap_valid &&
                                          fabsf(cn->prewrap_measured_w - box_w) <= 0.25f &&
                                          fabsf(cn->prewrap_rem_px - rem_px) < 0.01f);
                if (!prewrap_cache_hit || cn->needs_prewrap) {
                    bool needs_prewrap = false;
                    bool truncated = false;
                    uint32_t pos = 0u, lcnt = 0u;
                    ig_text_line_t ln;
                    while (ig_text_next_line_ex(ctx, cn->text, cn->text_len, cn->spans, cn->span_count,
                                                fpx, mono, tc->font_weight, tc_flags, tc_ls,
                                                true, box_w, pos, &ln)) {
                        if (ln.mid_word_break) needs_prewrap = true;
                        pos = ln.next_pos;
                        lcnt++;
                        if (cn->max_lines > 0u && lcnt >= (uint32_t)cn->max_lines) {
                            uint32_t rem = pos;
                            while (rem < cn->text_len && (cn->text[rem] == ' ' || cn->text[rem] == '\r')) rem++;
                            if (rem < cn->text_len) {
                                truncated = true;
                                needs_prewrap = true;
                            }
                            break;
                        }
                    }
                    if (!prewrap_cache_hit) {
                        cn->needs_prewrap      = needs_prewrap;
                        cn->prewrap_valid      = true;
                        cn->prewrap_measured_w = box_w;
                        cn->prewrap_rem_px     = rem_px;
                    }
                    if (needs_prewrap) {
                        prewrapped = true;
                        tc->wrap = false;
                        ig_str_buf_t out_s;
                        ig_str_buf_init(&out_s, ctx->alloc);
                        uint32_t span_base = plan->span_count;
                        uint32_t span_emitted = 0u;
                        pos = 0u;
                        for (uint32_t li_i = 0u; li_i < lcnt; li_i++) {
                            if (!ig_text_next_line_ex(ctx, cn->text, cn->text_len, cn->spans, cn->span_count,
                                                      fpx, mono, tc->font_weight, tc_flags, tc_ls,
                                                      true, box_w, pos, &ln)) {
                                break;
                            }
                            if (li_i > 0u) ig_str_buf_append(&out_s, "\n", 1u);
                            uint32_t out_off = (uint32_t)out_s.len;
                            uint32_t keep_end = ln.end;
                            bool add_dots = (truncated && li_i + 1u == lcnt);
                            if (add_dots) {
                                float dots_w = ig_measure_str_px_ex(ctx, "...", 3u, fpx, mono,
                                                                    tc->font_weight, tc_flags, tc_ls);
                                float budget = box_w > dots_w ? (box_w - dots_w) : 0.0f;
                                keep_end = ig_text_fit_utf8_prefix_ex(ctx, cn->text, cn->spans, cn->span_count,
                                                                      fpx, mono, tc->font_weight, tc_flags, tc_ls,
                                                                      ln.start, ln.end, budget + 0.1f, true, NULL);
                                while (keep_end > ln.start && cn->text[keep_end - 1u] == ' ') keep_end--;
                            }
                            if (keep_end > ln.start) {
                                ig_str_buf_append(&out_s, cn->text + ln.start, (size_t)(keep_end - ln.start));
                                if (g_ig_wrapped_spans_registered && g_ig_spans_registered) {
                                    for (uint32_t si = 0u; si < cn->span_count; si++) {
                                        const ig_text_span_t *os = &cn->spans[si];
                                        if (os->len == 0u) continue;
                                        uint32_t s0 = os->start > ln.start ? os->start : ln.start;
                                        uint32_t s1 = (os->start + os->len) < keep_end ? (os->start + os->len) : keep_end;
                                        if (s1 <= s0) continue;
                                        ig_text_span_t ns = *os;
                                        ns.start = out_off + (s0 - ln.start);
                                        ns.len   = s1 - s0;
                                        if (ns.fg_tok != IG_TOK_NONE) ns.fg_color = ig_tok_color(tok, ns.fg_tok);
                                        if (ns.bg_tok != IG_TOK_NONE) ns.bg_color = ig_tok_color(tok, ns.bg_tok);
                                        (void)ig_plan_copy_spans(plan, &ns, 1u);
                                        span_emitted++;
                                    }
                                }
                            }
                            if (add_dots) ig_str_buf_append(&out_s, "...", 3u);
                            pos = ln.next_pos;
                        }
                        tc->text_offset = ig_plan_copy_text(plan, ig_str_buf_cstr(&out_s), (uint32_t)out_s.len);
                        tc->text_len    = (uint32_t)out_s.len;
                        if (span_emitted > 0u) {
                            tc->span_offset = span_base;
                            tc->span_count  = span_emitted;
                        }
                        ig_str_buf_free(&out_s);
                    }
                }
            }

            if (!prewrapped) {
                uint32_t keep_bytes = cn->text_len;
                bool ellipsized = false;
                if (cn->overflow == IG_TEXT_ELLIPSIS && !cn->wrap && lo->rect.w > 0.5f) {
                    uint32_t line_len = 0u;
                    while (line_len < cn->text_len && cn->text[line_len] != '\n') line_len++;
                    float full_w = ig_measure_str_px_ex(ctx, cn->text, line_len, fpx, mono,
                                                        tc->font_weight, tc_flags, tc_ls);
                    if (line_len < cn->text_len || full_w > box_w + 0.5f) {
                        ellipsized = true;
                        float dots_w = ig_measure_str_px_ex(ctx, "...", 3u, fpx, mono,
                                                            tc->font_weight, tc_flags, tc_ls);
                        float budget = box_w > dots_w ? (box_w - dots_w) : 0.0f;
                        keep_bytes = ig_text_fit_utf8_prefix_ex(ctx, cn->text, NULL, 0u, fpx, mono,
                                                                tc->font_weight, tc_flags, tc_ls,
                                                                0u, line_len, budget + 0.1f, true, NULL);
                    }
                }

                if (ellipsized) {
                    uint32_t out_len = keep_bytes + 3u;
                    char stack_el[256];
                    char *el_buf = stack_el;
                    if (out_len + 1u > sizeof(stack_el)) {
                        el_buf = (char *)ig_mem_realloc(&ctx->alloc, NULL, (size_t)out_len + 1u);
                    }
                    if (el_buf) {
                        if (keep_bytes > 0u) memcpy(el_buf, cn->text, keep_bytes);
                        memcpy(el_buf + keep_bytes, "...", 3u);
                        el_buf[out_len] = '\0';
                        tc->text_offset = ig_plan_copy_text(plan, el_buf, out_len);
                        tc->text_len    = out_len;
                        if (el_buf != stack_el) ig_mem_free(&ctx->alloc, el_buf);
                    } else {
                        tc->text_offset = ig_plan_copy_text(plan, "...", 3u);
                        tc->text_len    = 3u;
                    }
                } else {
                    tc->text_offset = ig_plan_copy_text(plan, cn->text, cn->text_len);
                    tc->text_len    = cn->text_len;
                }

                if (g_ig_spans_registered && cn->span_count > 0u) {
                    tc->span_offset = ig_plan_copy_spans(plan, cn->spans, cn->span_count);
                    tc->span_count  = cn->span_count;
                    for (uint32_t si = 0u; si < tc->span_count; si++) {
                        ig_text_span_t *sp = &plan->spans[tc->span_offset + si];
                        if (ellipsized) {
                            if (sp->start >= keep_bytes) { sp->len = 0u; }
                            else if (sp->start + sp->len > keep_bytes) { sp->len = keep_bytes - sp->start; }
                        }
                        if (sp->fg_tok != IG_TOK_NONE) {
                            sp->fg_color = ig_tok_color(tok, sp->fg_tok);
                        }
                        if (sp->bg_tok != IG_TOK_NONE) {
                            sp->bg_color = ig_tok_color(tok, sp->bg_tok);
                        }
                    }
                }
            }
        }

        /* Post-text overlay highlights for ranges overlapping opaque IG_PROSE code-chip pills */
        if (g_ig_span_pills_registered && cn->span_count > 0u) {
            if (cn->sel_anchor != cn->sel_cursor) {
                ig_emit_text_selection_rects(ctx, plan, tok, h, cn, eff_rect, fpx, mono, true);
            }
            if (g_ig_find_hooks_registered && ctx->find_emit_highlights) {
                ctx->find_emit_highlights(ctx, idx, plan, true);
            }
        }
    } else if (cn && n->kind[idx] == IG_NODE_ICON && cn->icon != IG_ICON_NONE && self_vis) {
        ig_render_cmd_t *ic = ig_plan_push_cmd(plan, IG_CMD_ICON, h);
        if (ic) {
            ic->rect           = eff_rect;
            ic->asset_id       = (uint32_t)cn->icon;
            ic->color          = (cn->fg_tok != IG_TOK_NONE)
                               ? ig_tok_color(tok, cn->fg_tok) : cn->fg_color;
            ic->vec_vtx_offset = plan->vec_mesh.vtx_count;
            ic->vec_idx_offset = plan->vec_mesh.idx_count;
            bool hit = cn->vec_cache_valid &&
                       cn->vec_cache_gen == (uint32_t)cn->icon &&
                       fabsf(cn->vec_cache_w - eff_rect.w) < 1e-4f &&
                       fabsf(cn->vec_cache_h - eff_rect.h) < 1e-4f &&
                       ig_rgba_eq_exact(cn->vec_cache_fill, ic->color);
            if (hit) {
                float dx = eff_rect.x - cn->vec_cache_ox;
                float dy = eff_rect.y - cn->vec_cache_oy;
                if (ig_vec_mesh_append_cached(&plan->vec_mesh,
                                               cn->vec_cache_verts, cn->vec_cache_vtx_count,
                                               cn->vec_cache_indices, cn->vec_cache_idx_count,
                                               dx, dy)) {
                    ic->vec_idx_count = plan->vec_mesh.idx_count - ic->vec_idx_offset;
                }
            } else {
                uint32_t v0 = plan->vec_mesh.vtx_count;
                uint32_t i0 = plan->vec_mesh.idx_count;
                if (ig_icon_tessellate(cn->icon, eff_rect, ic->color, 0.85f, &plan->vec_mesh)) {
                    ic->vec_idx_count = plan->vec_mesh.idx_count - ic->vec_idx_offset;
                    ig_vec_cache_store(ctx, cn, &plan->vec_mesh, v0, i0, eff_rect,
                                        (uint32_t)cn->icon, ic->color,
                                        ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), 0.0f, 0.0f, 0.0f);
                }
            }
        }
    } else if (g_ig_image_hooks_registered && cn && n->kind[idx] == IG_NODE_IMAGE && cn->image_id != 0u &&
               self_vis && eff_rect.w > 0.01f && eff_rect.h > 0.01f) {
        ig_render_cmd_t *imc = ig_plan_push_cmd(plan, IG_CMD_IMAGE, h);
        if (imc) {
            imc->rect           = eff_rect;
            imc->radius         = eff_rad;
            imc->opacity        = push_layer ? 1.0f : st->opacity;
            imc->asset_id       = cn->image_id;
            imc->color          = cn->image_tint;
            imc->image_fit      = cn->image_fit;
            imc->img_uv[0]      = 0.0f;
            imc->img_uv[1]      = 0.0f;
            imc->img_uv[2]      = 1.0f;
            imc->img_uv[3]      = 1.0f;
            imc->blur_px        = cn->image_blur_px;
            imc->img_saturation = cn->image_has_sat ? cn->image_saturation : 1.0f;
            imc->img_dimmed     = cn->image_dimmed;
            if (ctx->image_fill_cmd) {
                ctx->image_fill_cmd(ctx, imc, eff_rect, cn);
            }
        }
    } else if (g_ig_vector_node_registered && cn && n->kind[idx] == IG_NODE_VECTOR && cn->path_count > 0u) {
        float sx = (cn->vec_viewbox_w > 1e-4f && eff_rect.w > 1e-4f)
                 ? (eff_rect.w / cn->vec_viewbox_w) : 1.0f;
        float sy = (cn->vec_viewbox_h > 1e-4f && eff_rect.h > 1e-4f)
                 ? (eff_rect.h / cn->vec_viewbox_h) : 1.0f;
        float eff_stroke_w = cn->vec_stroke_w;
        if (cn->vec_stroke_w > 0.0f &&
            cn->vec_viewbox_w > 1e-4f && cn->vec_viewbox_h > 1e-4f &&
            cn->vec_stroke_mode == (uint8_t)IG_STROKE_VIEWBOX) {
            float scale = sx < sy ? sx : sy;
            eff_stroke_w = cn->vec_stroke_w * scale;
            if (eff_stroke_w < 1.05f) eff_stroke_w = 1.05f;
        }
        if (child_xform || ig_rects_overlap_pad(eff_rect, cur_clip, eff_stroke_w + 4.0f)) {
            ig_render_cmd_t *vc = ig_plan_push_cmd(plan, IG_CMD_VECTOR_PATH, h);
            if (vc) {
                ig_rgba_t eff_vfill = (cn->vec_fill_tok != (uint8_t)IG_TOK_NONE && cn->vec_fill.a > 1e-4f)
                                    ? ig_tok_color(tok, (ig_color_tok_t)cn->vec_fill_tok)
                                    : cn->vec_fill;
                ig_rgba_t eff_vstroke = (cn->vec_stroke_tok != (uint8_t)IG_TOK_NONE && cn->vec_stroke.a > 1e-4f)
                                      ? ig_tok_color(tok, (ig_color_tok_t)cn->vec_stroke_tok)
                                      : cn->vec_stroke;
                vc->rect           = eff_rect;
                vc->color          = eff_vfill;
                vc->border_color   = eff_vstroke;
                vc->stroke_w       = eff_stroke_w;
                vc->path_offset    = ig_plan_copy_paths(plan, cn->path_cmds, cn->path_count);
                vc->path_count     = cn->path_count;
                vc->vec_vtx_offset = plan->vec_mesh.vtx_count;
                vc->vec_idx_offset = plan->vec_mesh.idx_count;
                bool hit = cn->vec_cache_valid &&
                           cn->vec_cache_gen == cn->vec_path_gen &&
                           fabsf(cn->vec_cache_w - eff_rect.w) < 1e-4f &&
                           fabsf(cn->vec_cache_h - eff_rect.h) < 1e-4f &&
                           fabsf(cn->vec_cache_vb_w - cn->vec_viewbox_w) < 1e-4f &&
                           fabsf(cn->vec_cache_vb_h - cn->vec_viewbox_h) < 1e-4f &&
                           fabsf(cn->vec_cache_stroke_w - eff_stroke_w) < 1e-4f &&
                           ig_rgba_eq_exact(cn->vec_cache_fill, eff_vfill) &&
                           ig_rgba_eq_exact(cn->vec_cache_stroke, eff_vstroke);
                if (hit) {
                    float dx = eff_rect.x - cn->vec_cache_ox;
                    float dy = eff_rect.y - cn->vec_cache_oy;
                    (void)ig_vec_mesh_append_cached(&plan->vec_mesh,
                                                     cn->vec_cache_verts, cn->vec_cache_vtx_count,
                                                     cn->vec_cache_indices, cn->vec_cache_idx_count,
                                                     dx, dy);
                } else {
                    uint32_t v0 = plan->vec_mesh.vtx_count;
                    uint32_t i0 = plan->vec_mesh.idx_count;
                    if (eff_vfill.a > 1e-4f) {
                        (void)ig_vec_tessellate_fill(cn->path_cmds, cn->path_count,
                                                      eff_rect.x, eff_rect.y, sx, sy,
                                                      eff_vfill, 0.9f, &plan->vec_mesh);
                    }
                    if (eff_vstroke.a > 1e-4f && eff_stroke_w > 0.0f) {
                        (void)ig_vec_tessellate_stroke(cn->path_cmds, cn->path_count,
                                                        eff_rect.x, eff_rect.y, sx, sy,
                                                        eff_stroke_w, eff_vstroke,
                                                        0.9f, &plan->vec_mesh);
                    }
                    ig_vec_cache_store(ctx, cn, &plan->vec_mesh, v0, i0, eff_rect,
                                        cn->vec_path_gen, eff_vfill, eff_vstroke,
                                        eff_stroke_w, cn->vec_viewbox_w, cn->vec_viewbox_h);
                }
                vc->vec_idx_count = plan->vec_mesh.idx_count - vc->vec_idx_offset;
            }
        }
    } else if (g_ig_shader_hooks_registered && cn && n->kind[idx] == IG_NODE_SHADER && !ig_shader_is_null(cn->shader) &&
               self_vis && eff_rect.w > 0.01f && eff_rect.h > 0.01f) {
        ig_render_cmd_t *shc = ig_plan_push_cmd(plan, IG_CMD_SHADER, h);
        if (shc) {
            shc->rect                = eff_rect;
            shc->radius              = eff_rad;
            shc->opacity             = push_layer ? 1.0f : st->opacity;
            shc->color               = tok->accent;
            shc->shader_id           = cn->shader.raw;
            if (g_ig_image_hooks_registered) {
                shc->asset_id        = cn->image_id;   /* optional bound ig_image_t for u_image */
                shc->image_b_id      = cn->image_b_id; /* optional secondary ig_image_t for u_image_b */
            }
            shc->shader_param_offset = ig_plan_copy_shader_params(plan, cn->shader_params, cn->shader_param_count);
            shc->shader_param_count  = cn->shader_param_count;
            shc->shader_time_sec     = cn->shader_has_time ? cn->shader_time_sec : (float)ctx->frame_subs.time_sec;
            shc->shader_dt_sec       = cn->shader_has_time ? cn->shader_dt_sec   : (float)ctx->frame_subs.dt_sec;
        }
    }

    /* 6. Balanced Clip Scissor & Z-Sorted Children */
    bool clip_empty = false;
    bool did_clip   = false;
    ig_rect_t next_clip = cur_clip;
    if (push_clip) {
        ig_rect_t  clip_box = eff_rect;
        ig_radii_t clip_rad = eff_rad;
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
        ig_rect_t clipped = child_xform ? clip_box : ig_rect_intersect(cur_clip, clip_box);
        next_clip = clipped;
        clip_empty = (clipped.w <= 0.01f || clipped.h <= 0.01f);
        if (!clip_empty) {
            ig_render_cmd_t *cp = ig_plan_push_cmd(plan, IG_CMD_CLIP_PUSH, h);
            if (cp) {
                did_clip = true;
                if (split_bd) cp->border_w = eff_bw;
                if (!child_xform) {
                    if (clipped.x > clip_box.x + 0.5f) { clip_rad.tl = 0.0f; clip_rad.bl = 0.0f; }
                    if (clipped.y > clip_box.y + 0.5f) { clip_rad.tl = 0.0f; clip_rad.tr = 0.0f; }
                    if (clipped.x + clipped.w < clip_box.x + clip_box.w - 0.5f) { clip_rad.tr = 0.0f; clip_rad.br = 0.0f; }
                    if (clipped.y + clipped.h < clip_box.y + clip_box.h - 0.5f) { clip_rad.bl = 0.0f; clip_rad.br = 0.0f; }
                }
                cp->rect   = clipped;
                cp->radius = clip_rad;
            }
        }
    }

    if (g_ig_canvas_hooks_registered && !clip_empty && n->kind[idx] == IG_NODE_CUSTOM &&
        ctx->canvas_compile_node && self_vis && eff_rect.w > 0.01f && eff_rect.h > 0.01f) {
        ctx->canvas_compile_node(ctx, idx, plan, eff_rect, next_clip, child_xform);
    }

    if (!clip_empty && n->first_child[idx] != IG_INVALID_IDX) {
        bool need_z_sort = false;
        for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
            if (n->style_hot[c].z_index != 0 ||
                (g_ig_sticky_hooks_registered && n->layout_hot[c].pos == (uint8_t)IG_POS_STICKY)) {
                need_z_sort = true;
                break;
            }
        }
        if (!need_z_sort) {
            /* Fast path (99% of containers): O(C), 0 allocations — direct forward DOM order */
            for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
                ig_compile_node(ctx, c, plan, tok, child_xform, child_dx, child_dy, next_clip, in_sticky);
            }
        } else {
            uint32_t cc = n->child_count[idx];
            ig_paint_child_t stack_buf[32];
            ig_paint_child_t *arr = stack_buf;
            if (cc > 32u) {
                arr = (ig_paint_child_t *)ig_mem_realloc(&ctx->alloc, NULL, (size_t)cc * sizeof(ig_paint_child_t));
            }
            if (arr) {
                uint32_t k = 0u;
                for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX && k < cc; c = n->next_sib[c]) {
                    arr[k].idx   = c;
                    arr[k].z     = (int32_t)n->style_hot[c].z_index * 2 +
                                   ((g_ig_sticky_hooks_registered && n->layout_hot[c].pos == (uint8_t)IG_POS_STICKY) ? 1 : 0);
                    arr[k].order = k;
                    k++;
                }
                ig_sort_paint_children(arr, k);
                for (uint32_t i = 0; i < k; i++) {
                    ig_compile_node(ctx, arr[i].idx, plan, tok, child_xform, child_dx, child_dy, next_clip, in_sticky);
                }
                if (arr != stack_buf) ig_mem_free(&ctx->alloc, arr);
            }
        }
    }

    if (did_clip) {
        (void)ig_plan_push_cmd(plan, IG_CMD_CLIP_POP, h);
    }

    /* 6b. Modern Unobtrusive Pill Scrollbars (Vertical & Horizontal when overflowing) */
    if (self_vis && (li->flags & (IG_LH_SCROLL_Y | IG_LH_SCROLL_X))) {
        for (int axis = 0; axis < 2; axis++) {
            bool horiz = (axis == 1);
            ig_rect_t track, thumb;
            if (!ig_sb_compute_geom(ctx, idx, horiz, &track, &thumb)) continue;
            bool is_drag  = ig_node_eq(ctx->sb_drag_node, h)  && (ctx->sb_drag_horiz  == horiz);
            bool is_hover = ig_node_eq(ctx->sb_hover_node, h) && (ctx->sb_hover_horiz == horiz);
            float pill_t  = (is_drag || is_hover) ? 5.5f : 3.5f;
            float alpha   = is_drag ? 0.55f : (is_hover ? 0.38f : 0.16f);
            ig_rect_t pill = thumb;
            if (horiz) {
                pill.y = thumb.y + (thumb.h - pill_t) * 0.5f;
                pill.h = pill_t;
            } else {
                pill.x = thumb.x + (thumb.w - pill_t) * 0.5f;
                pill.w = pill_t;
            }
            ig_render_cmd_t *sb = ig_plan_push_cmd(plan, IG_CMD_RECT, h);
            if (sb) {
                sb->rect    = pill;
                sb->radius  = ig_radii_all(pill_t * 0.5f);
                sb->bg_kind = IG_BG_SOLID;
                sb->color   = ig_rgba_a(tok->fg_primary, alpha);
            }
        }
    }

    /* 6c. Deferred Border & Optical Rim Pass for Clipped Containers (0 double-AA corner seams) */
    if (self_vis && ((split_bd && bd_col.a > 0.001f) || (split_rim && (eff_rim > 0.0f || eff_light_perim > 0.0f)))) {
        ig_render_cmd_t *bc = ig_plan_push_cmd(plan, IG_CMD_RECT, h);
        if (bc) {
            bc->rect    = eff_rect;
            bc->radius  = eff_rad;
            bc->bg_kind = IG_BG_NONE;
            if (split_bd && bd_col.a > 0.001f) {
                bc->border_w     = eff_bw;
                bc->border_color = bd_col;
            }
            if (split_rim) {
                bc->color       = ig_rgba_a(eff_rim_bg, 0.0f);
                bc->inner_rim   = eff_rim;
                bc->light_perim = eff_light_perim;
            }
        }
    }

    /* 7. Automatic WCAG 2.4.7 2px Keyboard Focus Ring (inset when outset would clip) */
    if (ctx->keyboard_mode && (st->flags & IG_SH_FOCUS_RING) && ig_node_eq(ctx->focus_node, h)) {
        ig_render_cmd_t *fr = ig_plan_push_cmd(plan, IG_CMD_RECT, h);
        if (fr) {
            bool outset_clipped =
                (eff_rect.x - 2.0f < cur_clip.x - 0.25f) ||
                (eff_rect.y - 2.0f < cur_clip.y - 0.25f) ||
                (eff_rect.x + eff_rect.w + 2.0f > cur_clip.x + cur_clip.w + 0.25f) ||
                (eff_rect.y + eff_rect.h + 2.0f > cur_clip.y + cur_clip.h + 0.25f);
            if (outset_clipped) {
                float ins = (eff_rect.w > 8.0f && eff_rect.h > 8.0f) ? 1.0f : 0.0f;
                fr->rect   = (ig_rect_t){ eff_rect.x + ins, eff_rect.y + ins,
                                           eff_rect.w - 2.0f * ins, eff_rect.h - 2.0f * ins };
                fr->radius = (ig_radii_t){
                    eff_rad.tl > ins ? (eff_rad.tl - ins) : 0.0f,
                    eff_rad.tr > ins ? (eff_rad.tr - ins) : 0.0f,
                    eff_rad.br > ins ? (eff_rad.br - ins) : 0.0f,
                    eff_rad.bl > ins ? (eff_rad.bl - ins) : 0.0f,
                };
            } else {
                fr->rect   = (ig_rect_t){ eff_rect.x - 2.0f, eff_rect.y - 2.0f,
                                           eff_rect.w + 4.0f, eff_rect.h + 4.0f };
                fr->radius = (ig_radii_t){ eff_rad.tl + 2.0f, eff_rad.tr + 2.0f,
                                            eff_rad.br + 2.0f, eff_rad.bl + 2.0f };
            }
            fr->bg_kind      = IG_BG_NONE;
            fr->border_w     = 2.0f;
            fr->border_color = tok->focus_ring;
        }
    }

    if (push_layer) {
        (void)ig_plan_push_cmd(plan, IG_CMD_LAYER_POP, h);
    }
}

bool ig_render_plan_compile(ig_ctx_t *ctx, ig_win_t win, ig_render_plan_t *plan, bool force) {
    if (!ctx || !plan) return false;
    uint32_t widx = 0u, ridx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return false;
    if (!ig_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return false;

    uint8_t d = ctx->nodes.dirty[ridx];
    if (!force && (d & (IG_DIRTY_PAINT | IG_DIRTY_PAINT_SUBTREE | IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE)) == 0u) {
        return false;
    }
    ctx->perf_stats.render_plan_rebuilds++;
    if ((d & (IG_DIRTY_PAINT | IG_DIRTY_PAINT_SUBTREE | IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE)) != 0u) {
        ctx->perf_stats.paint_dirty_frames++;
    }
    ctx->active_dpi_scale = ctx->wins.dpi_scale[widx] >= 0.25f ? ctx->wins.dpi_scale[widx] : 1.0f;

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
    plan->subpixel_policy     = ctx->subpixel_policy;
    plan->pointer_x           = ctx->hover_x;
    plan->pointer_y           = ctx->hover_y;
    plan->shader_render_scale = ig_shader_render_scale(ctx);
    ig_vec_mesh_clear(&plan->vec_mesh);

    if (g_ig_find_hooks_registered && ctx->find_pre_compile) {
        ctx->find_pre_compile(ctx, win);
    }

    ig_compile_node(ctx, ridx, plan, &ctx->tokens, false, 0.0f, 0.0f, ctx->nodes.layout_out[ridx].clip_rect, false);

    /* Lightweight paint-only bottom-left hover URL preview pill (0 nodes, 0 layout passes) */
    if (!ig_node_is_null(ctx->hover_href_node) && ig_node_is_alive(ctx, ctx->hover_href_node) &&
        ig_win_eq(ig_node_window(ctx, ctx->hover_href_node), win)) {
        const char *href = ig_a11y_get_href(ctx, ctx->hover_href_node);
        float win_w = ctx->wins.w[widx];
        float win_h = ctx->wins.h[widx];
        ig_rect_t bounds = { 0.0f, 0.0f, win_w, win_h };
        bool has_portal_clip = false;
        /* Universal Portal-Root Containment: anchor & clip inside nearest portal_root ancestor */
        for (ig_node_t cur = ctx->hover_href_node; !ig_node_is_null(cur); cur = ig_node_parent(ctx, cur)) {
            if (ig_node_is_portal_root(ctx, cur)) {
                uint32_t pidx = 0u;
                if (ig_node_resolve(ctx, cur, &pidx)) {
                    ig_rect_t pr = ctx->nodes.layout_out[pidx].rect;
                    if (pr.w > 1.0f && pr.h > 1.0f) {
                        bounds = pr;
                        has_portal_clip = true;
                        break;
                    }
                }
            }
        }
        if (href && href[0] && bounds.w > 120.0f && bounds.h > 64.0f) {
            float fpx    = ctx->tokens.fs_small > 8.0f ? ctx->tokens.fs_small : 12.0f;
            float line_h = ceilf(fpx * 1.38f);
            float pad_x  = 9.0f;
            float pad_y  = 4.0f;
            float max_w  = fminf(bounds.w * 0.65f, 440.0f);
            if (max_w < 80.0f) max_w = fminf(80.0f, fmaxf(24.0f, bounds.w - 16.0f));
            if (max_w > bounds.w - 16.0f) max_w = fmaxf(24.0f, bounds.w - 16.0f);
            float max_tw = fmaxf(0.0f, max_w - 2.0f * pad_x);

            char resolved_href[512];
            const char *show_href = href;
            if (ctx->has_backend && ctx->backend.resolve_url &&
                ctx->backend.resolve_url(ctx->backend.ud, href, resolved_href, (uint32_t)sizeof(resolved_href)) &&
                resolved_href[0]) {
                show_href = resolved_href;
            }
            size_t hlen = strlen(show_href);
            char disp[260];
            size_t dlen = hlen < 255u ? hlen : 255u;
            if (dlen < hlen) {
                while (dlen > 0u && (((uint8_t)show_href[dlen] & 0xC0u) == 0x80u)) dlen--;
            }
            memcpy(disp, show_href, dlen);
            disp[dlen] = '\0';

            float tw = ig_measure_advance_px(ctx, disp, dlen, fpx, false);
            if (tw > max_tw && dlen > 0u) {
                float dots_w = ig_measure_str_px_w(ctx, "...", 3u, fpx, false, 0u);
                float budget = max_tw > dots_w ? (max_tw - dots_w) : 0.0f;
                uint32_t keep = ig_text_fit_utf8_prefix(ctx, disp, NULL, 0u, fpx, false, 0u,
                                                        0u, (uint32_t)dlen, budget, true, NULL);
                disp[keep]      = '.';
                disp[keep + 1u] = '.';
                disp[keep + 2u] = '.';
                disp[keep + 3u] = '\0';
                dlen = (size_t)keep + 3u;
                tw = ig_measure_advance_px(ctx, disp, dlen, fpx, false);
                while (tw > max_tw && keep > 0u) {
                    keep--;
                    while (keep > 0u && (((uint8_t)disp[keep] & 0xC0u) == 0x80u)) keep--;
                    disp[keep]      = '.';
                    disp[keep + 1u] = '.';
                    disp[keep + 2u] = '.';
                    disp[keep + 3u] = '\0';
                    dlen = (size_t)keep + 3u;
                    tw = ig_measure_advance_px(ctx, disp, dlen, fpx, false);
                }
            }
            float pill_w = fminf(max_w, ceilf(tw) + 2.0f * pad_x);
            float pill_h = line_h + 2.0f * pad_y;
            float px     = bounds.x + 8.0f;
            float py     = bounds.y + bounds.h - pill_h - 8.0f;
            ig_node_t root_h = ctx->wins.root[widx];

            if (has_portal_clip) {
                ig_render_cmd_t *cp = ig_plan_push_cmd(plan, IG_CMD_CLIP_PUSH, root_h);
                if (cp) cp->rect = bounds;
            }
            ig_render_cmd_t *bg = ig_plan_push_cmd(plan, IG_CMD_RECT, root_h);
            if (bg) {
                bg->rect         = (ig_rect_t){ px, py, pill_w, pill_h };
                bg->radius       = ig_radii_all(ctx->tokens.rad_sm);
                bg->bg_kind      = IG_BG_SOLID;
                bg->color        = ig_rgba_a(ctx->tokens.surface_popover, 0.94f);
                bg->border_w     = 1.0f;
                bg->border_color = ctx->tokens.border_subtle;
            }
            ig_render_cmd_t *tc = ig_plan_push_cmd(plan, IG_CMD_TEXT, root_h);
            if (tc) {
                tc->rect        = (ig_rect_t){ px + pad_x, py + pad_y, pill_w - 2.0f * pad_x, line_h };
                tc->color       = ctx->tokens.fg_secondary;
                tc->font_px     = fpx;
                tc->text_offset = ig_plan_copy_text(plan, disp, (uint32_t)dlen);
                tc->text_len    = (uint32_t)dlen;
            }
            if (has_portal_clip) {
                (void)ig_plan_push_cmd(plan, IG_CMD_CLIP_POP, root_h);
            }
        }
    }

    plan->compile_count++;
    if (ctx->trace_enabled) {
        ig_trace_record(ctx, IG_TRACE_RENDER_COMPILE, win.raw,
                         plan->cmd_count, 0u, plan->compile_count);
    }
    return true;
}
