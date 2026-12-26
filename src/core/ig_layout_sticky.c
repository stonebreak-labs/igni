#include "ig_layout_internal.h"

static float ig_sticky_clamp_axis(const ig_ctx_t *ctx, uint32_t idx, uint32_t pidx,
                                  uint32_t sidx, float top_px, float trail_pad, bool horiz) {
    const ig_nodes_soa_t  *n   = &ctx->nodes;
    const ig_layout_out_t *lo  = &n->layout_out[idx];
    const ig_layout_out_t *slo = &n->layout_out[sidx];
    const ig_layout_out_t *plo = &n->layout_out[pidx];
    float cur    = horiz ? lo->rect.x  : lo->rect.y;
    float size   = horiz ? lo->rect.w  : lo->rect.h;
    float s_pos  = horiz ? slo->rect.x : slo->rect.y;
    float s_size = horiz ? slo->rect.w : slo->rect.h;
    float s_cont = horiz ? slo->content_w : slo->content_h;
    float s_scr  = horiz ? slo->scroll_x  : slo->scroll_y;
    float p_pos  = horiz ? plo->rect.x : plo->rect.y;
    float p_size = horiz ? plo->rect.w : plo->rect.h;
    float target = s_pos + top_px;
    if (cur >= target) return 0.0f;

    float parent_end = (pidx == sidx)
        ? (s_pos + fmaxf(s_size, s_cont) - s_scr - trail_pad)
        : (p_pos + p_size - trail_pad);
    float max_p = parent_end - size;
    for (uint32_t sib = n->next_sib[idx]; sib != IG_INVALID_IDX; sib = n->next_sib[sib]) {
        if (!n->alive[sib] || ig_node_is_display_hidden(ctx, sib)) continue;
        if (n->layout_hot[sib].pos == (uint8_t)IG_POS_STICKY) {
            float sib_pos = horiz ? n->layout_out[sib].rect.x : n->layout_out[sib].rect.y;
            if (sib_pos - size < max_p) max_p = sib_pos - size;
            break;
        }
    }
    float vis = target < max_p ? target : max_p;
    return vis > cur ? (vis - cur) : 0.0f;
}

static void ig_node_sticky_single_(const ig_ctx_t *ctx, uint32_t idx, float *out_dx, float *out_dy) {
    float dx = 0.0f, dy = 0.0f;
    if (ctx && idx < ctx->nodes.count && ctx->nodes.alive[idx] &&
        ctx->nodes.layout_hot[idx].pos == (uint8_t)IG_POS_STICKY) {
        const ig_nodes_soa_t *n = &ctx->nodes;
        uint32_t pidx = n->parent[idx];
        uint32_t sidx = IG_INVALID_IDX;
        for (uint32_t anc = pidx, g = 0u; anc != IG_INVALID_IDX && g < 64u && n->alive[anc];
             anc = n->parent[anc], g++) {
            if (n->layout_hot[anc].flags & (IG_LH_SCROLL_Y | IG_LH_SCROLL_X)) { sidx = anc; break; }
        }
        if (sidx != IG_INVALID_IDX && pidx != IG_INVALID_IDX && n->alive[pidx]) {
            const ig_layout_out_t *slo = &n->layout_out[sidx];
            const ig_layout_hot_t *sli = &n->layout_hot[sidx];
            const ig_layout_out_t *plo = &n->layout_out[pidx];
            const ig_layout_ext_t *lx  = ig_node_layout_ext_ro(ctx, idx);
            float rem_px = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
            float pt, pr, pb, pl;
            ig_resolve_pad(&n->layout_hot[pidx], plo->rect.w, plo->rect.h, rem_px, &pt, &pr, &pb, &pl);
            if ((sli->flags & IG_LH_SCROLL_Y) &&
                (!lx || ig_len_unit(lx->inset.top) != IG_LEN_AUTO || ig_len_unit(lx->inset_y) != IG_LEN_AUTO ||
                 (ig_len_unit(lx->inset.bottom) == IG_LEN_AUTO && ig_len_unit(lx->inset.left) == IG_LEN_AUTO &&
                  ig_len_unit(lx->inset.right) == IG_LEN_AUTO))) {
                ig_len_t ty_len = (lx && ig_len_unit(lx->inset.top) != IG_LEN_AUTO) ? lx->inset.top
                                : ((lx && ig_len_unit(lx->inset_y) != IG_LEN_AUTO) ? lx->inset_y : ig_px(0.0f));
                dy = ig_sticky_clamp_axis(ctx, idx, pidx, sidx,
                                          ig_len_resolve(ty_len, slo->rect.h, rem_px, 0.0f), pb, false);
            }
            if ((sli->flags & IG_LH_SCROLL_X) && lx && ig_len_unit(lx->inset.left) != IG_LEN_AUTO) {
                dx = ig_sticky_clamp_axis(ctx, idx, pidx, sidx,
                                          ig_len_resolve(lx->inset.left, slo->rect.w, rem_px, 0.0f), pr, true);
            }
        }
    }
    if (out_dx) *out_dx = dx;
    if (out_dy) *out_dy = dy;
}

static void ig_node_sticky_eval_(const ig_ctx_t *ctx, uint32_t idx, bool include_ancestors,
                                 float *out_dx, float *out_dy) {
    if (!include_ancestors) {
        ig_node_sticky_single_(ctx, idx, out_dx, out_dy);
        return;
    }
    float tx = 0.0f, ty = 0.0f;
    if (ctx) {
        const ig_nodes_soa_t *n = &ctx->nodes;
        uint32_t cur = idx;
        int guard = 0;
        while (cur != IG_INVALID_IDX && cur < n->count && n->alive[cur] && guard++ < 128) {
            if (n->layout_hot[cur].pos == (uint8_t)IG_POS_STICKY) {
                float sx = 0.0f, sy = 0.0f;
                ig_node_sticky_single_(ctx, cur, &sx, &sy);
                tx += sx;
                ty += sy;
            }
            cur = n->parent[cur];
        }
    }
    if (out_dx) *out_dx = tx;
    if (out_dy) *out_dy = ty;
}

void ig_sticky_register_(ig_ctx_t *ctx) {
    g_ig_sticky_hooks_registered = 1u;
    if (ctx && !ctx->sticky_offset_fn) ctx->sticky_offset_fn = ig_node_sticky_eval_;
}
