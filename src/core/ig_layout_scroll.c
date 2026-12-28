#include "ig_layout_internal.h"

ig_layout_stats_t ig_layout_stats(const ig_ctx_t *ctx) {
    ig_layout_stats_t z = { 0, 0, 0, 0 };
    return ctx ? ctx->layout_stats : z;
}

uint32_t ig_layout_pass_count(const ig_ctx_t *ctx) {
    return ctx ? (uint32_t)ctx->layout_stats.layout_pass_count : 0u;
}

void ig_layout_stats_reset(ig_ctx_t *ctx) {
    if (ctx) memset(&ctx->layout_stats, 0, sizeof(ctx->layout_stats));
}

ig_perf_stats_t ig_ctx_perf_stats(const ig_ctx_t *ctx) {
    ig_perf_stats_t ps;
    memset(&ps, 0, sizeof(ps));
    if (!ctx) return ps;
    ps = ctx->perf_stats;
    ps.layout_passes        = ctx->layout_stats.layout_pass_count;
    ps.layout_nodes_visited = ctx->layout_stats.total_node_visits;
    ps.active_frame_cbs       = ctx->frame_subs.alive_count;
    ps.active_anims           = ctx->anims.active_count;
    ps.alive_nodes            = ctx->nodes.alive_count;
    ps.alive_scopes           = ctx->scopes.alive_count;
    ps.alive_signals          = ctx->sigs.alive_count;
    ps.alive_effects          = ctx->effs.alive_count;
    ps.active_list_stores     = ctx->active_list_stores;
    ps.active_actions_pending = ctx->active_actions_pending;
    ps.slot_remounts_total    = ctx->slot_remounts_total;
    ps.slot_remounts_recent   = ctx->slot_remounts_recent;
    return ps;
}

void ig_ctx_perf_stats_reset(ig_ctx_t *ctx) {
    if (!ctx) return;
    memset(&ctx->perf_stats, 0, sizeof(ctx->perf_stats));
}

bool ig_sb_compute_geom(const ig_ctx_t *ctx, uint32_t idx, bool horiz,
                         ig_rect_t *out_track, ig_rect_t *out_thumb) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx]) return false;
    const ig_layout_hot_t *li = &ctx->nodes.layout_hot[idx];
    const ig_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    if (horiz) {
        if (!(li->flags & IG_LH_SCROLL_X) || lo->content_w <= lo->rect.w + 1.0f || lo->rect.w < 24.0f || lo->rect.h < 16.0f) {
            return false;
        }
        /* Single-line text inputs pan smoothly with the caret/drag instead of overlaying a scrollbar pill */
        if (!(li->flags & IG_LH_SCROLL_Y) &&
            ig_node_a11y_role(ctx, idx) == IG_A11Y_ROLE_TEXTBOX) {
            return false;
        }
        bool has_v = (li->flags & IG_LH_SCROLL_Y) && lo->content_h > lo->rect.h + 1.0f;
        float pad = 3.0f;
        float bar_h = 10.0f;
        float tx = lo->rect.x + pad;
        float tw = lo->rect.w - pad * 2.0f - (has_v ? 10.0f : 0.0f);
        if (tw < 20.0f) return false;
        float ty = lo->rect.y + lo->rect.h - bar_h - 1.0f;
        float ratio = ig_clampf(lo->rect.w / lo->content_w, 0.05f, 1.0f);
        float thumb_w = fmaxf(28.0f, tw * ratio);
        if (thumb_w > tw) thumb_w = tw;
        float max_s = lo->content_w - lo->rect.w;
        float frac  = max_s > 1e-3f ? ig_clampf(lo->scroll_x / max_s, 0.0f, 1.0f) : 0.0f;
        float thumb_x = tx + frac * (tw - thumb_w);
        if (out_track) *out_track = (ig_rect_t){ tx, ty, tw, bar_h };
        if (out_thumb) *out_thumb = (ig_rect_t){ thumb_x, ty, thumb_w, bar_h };
        return true;
    } else {
        if (!(li->flags & IG_LH_SCROLL_Y) || lo->content_h <= lo->rect.h + 1.0f || lo->rect.h < 24.0f || lo->rect.w < 16.0f) {
            return false;
        }
        bool has_h = (li->flags & IG_LH_SCROLL_X) && lo->content_w > lo->rect.w + 1.0f;
        float pad = 3.0f;
        float bar_w = 10.0f;
        float ty = lo->rect.y + pad;
        float th = lo->rect.h - pad * 2.0f - (has_h ? 10.0f : 0.0f);
        if (th < 20.0f) return false;
        float tx = lo->rect.x + lo->rect.w - bar_w - 1.0f;
        float ratio = ig_clampf(lo->rect.h / lo->content_h, 0.05f, 1.0f);
        float thumb_h = fmaxf(28.0f, th * ratio);
        if (thumb_h > th) thumb_h = th;
        float max_s = lo->content_h - lo->rect.h;
        float frac  = max_s > 1e-3f ? ig_clampf(lo->scroll_y / max_s, 0.0f, 1.0f) : 0.0f;
        float thumb_y = ty + frac * (th - thumb_h);
        if (out_track) *out_track = (ig_rect_t){ tx, ty, bar_w, th };
        if (out_thumb) *out_thumb = (ig_rect_t){ tx, thumb_y, bar_w, thumb_h };
        return true;
    }
}

bool ig_scroll_apply_offset(ig_ctx_t *ctx, uint32_t idx, float nx, float ny, bool sync_target) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx]) return false;
    const ig_layout_hot_t *li = &ctx->nodes.layout_hot[idx];
    ig_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    float max_x = lo->content_w > lo->rect.w ? (lo->content_w - lo->rect.w) : 0.0f;
    float max_y = lo->content_h > lo->rect.h ? (lo->content_h - lo->rect.h) : 0.0f;
    nx = (li->flags & IG_LH_SCROLL_X) ? ig_clampf(nx, 0.0f, max_x) : 0.0f;
    ny = (li->flags & IG_LH_SCROLL_Y) ? ig_clampf(ny, 0.0f, max_y) : 0.0f;
    if (sync_target) {
        lo->scroll_target_x = nx;
        lo->scroll_target_y = ny;
        if (lo->scroll_anim_active) {
            lo->scroll_anim_active = false;
            if (ctx->active_scroll_anims > 0u) ctx->active_scroll_anims--;
        }
    }
    float ddx = lo->scroll_x - nx;
    float ddy = lo->scroll_y - ny;
    if (fabsf(ddx) < 1e-4f && fabsf(ddy) < 1e-4f) return false;

    lo->scroll_x = nx;
    lo->scroll_y = ny;

    /* Zero-layout-cost O(children) translation: shift flow & non-portal absolute children directly! */
    bool is_portal_root = (li->flags & IG_LH_PORTAL_ROOT) != 0u;
    ig_rect_t child_clip = ig_rect_intersect(lo->clip_rect, lo->rect);
    for (uint32_t c = ctx->nodes.first_child[idx]; c != IG_INVALID_IDX; c = ctx->nodes.next_sib[c]) {
        if (!ctx->nodes.alive[c] || ig_node_is_display_hidden(ctx, c)) continue;
        uint8_t cpos = ctx->nodes.layout_hot[c].pos;
        if (ig_pos_is_in_flow(cpos) ||
            (cpos == (uint8_t)IG_POS_ABSOLUTE && !is_portal_root)) {
            ig_shift_subtree_(ctx, c, ddx, ddy, child_clip);
        }
    }

    ig_node_t h = ig_node_from_idx(ctx, idx);
    ig_node_mark_dirty(ctx, h, IG_DIRTY_PAINT);

    /* Notify attached scroll listeners (virtualized lists, code editors) cleanly */
    if (ctx->nodes.ev_head[idx] != IG_INVALID_IDX) {
        ig_ev_t sev;
        memset(&sev, 0, sizeof(sev));
        sev.type             = IG_EV_SCROLL;
        sev.target           = h;
        sev.dx               = -ddx;
        sev.dy               = -ddy;
        ig_event_dispatch(ctx, &sev);
    }

    /* Keep hover synchronized with rows sliding under a stationary pointer */
    ig_resync_hover_(ctx, ctx->last_wheel_ms);
    return true;
}

bool ig_scroll_by(ig_ctx_t *ctx, ig_node_t node, float dx, float dy) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return false;
    const ig_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    return ig_scroll_apply_offset(ctx, idx, lo->scroll_x + dx, lo->scroll_y + dy, true);
}

bool ig_scroll_by_smooth(ig_ctx_t *ctx, ig_node_t node, float dx, float dy) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return false;
    const ig_layout_hot_t *li = &ctx->nodes.layout_hot[idx];
    ig_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    float max_x = lo->content_w > lo->rect.w ? (lo->content_w - lo->rect.w) : 0.0f;
    float max_y = lo->content_h > lo->rect.h ? (lo->content_h - lo->rect.h) : 0.0f;

    float base_x = lo->scroll_anim_active ? lo->scroll_target_x : lo->scroll_x;
    float base_y = lo->scroll_anim_active ? lo->scroll_target_y : lo->scroll_y;
    float tx = (li->flags & IG_LH_SCROLL_X) ? ig_clampf(base_x + dx, 0.0f, max_x) : 0.0f;
    float ty = (li->flags & IG_LH_SCROLL_Y) ? ig_clampf(base_y + dy, 0.0f, max_y) : 0.0f;
    if (fabsf(tx - base_x) < 1e-4f && fabsf(ty - base_y) < 1e-4f &&
        fabsf(tx - lo->scroll_x) < 1e-4f && fabsf(ty - lo->scroll_y) < 1e-4f) {
        return false;
    }
    if (ctx->calm_motion) {
        return ig_scroll_apply_offset(ctx, idx, tx, ty, true);
    }
    lo->scroll_target_x = tx;
    lo->scroll_target_y = ty;
    if (!lo->scroll_anim_active) {
        lo->scroll_anim_active = true;
        ctx->active_scroll_anims++;
    }
    /* Immediate crisp first-frame impulse (28% of delta) so scroll feels instant at 144Hz */
    float ix = lo->scroll_x + (tx - lo->scroll_x) * 0.28f;
    float iy = lo->scroll_y + (ty - lo->scroll_y) * 0.28f;
    (void)ig_scroll_apply_offset(ctx, idx, ix, iy, false);
    return true;
}

bool ig_scroll_tick_all(ig_ctx_t *ctx, float dt_sec) {
    if (!ctx || ctx->active_scroll_anims == 0u) return false;
    if (dt_sec <= 0.0f) dt_sec = 1.0f / 144.0f;
    if (dt_sec > 0.05f) dt_sec = 0.05f;
    /* Exponential 144Hz critical damping (tau ~= 55ms -> silky smooth without floaty tail) */
    float alpha = 1.0f - expf(-18.0f * dt_sec);
    uint32_t still_active = 0u;

    for (uint32_t i = 0u; i < ctx->nodes.count; i++) {
        if (!ctx->nodes.alive[i]) continue;
        ig_layout_out_t *lo = &ctx->nodes.layout_out[i];
        if (!lo->scroll_anim_active) continue;
        if (ctx->calm_motion) {
            (void)ig_scroll_apply_offset(ctx, i, lo->scroll_target_x, lo->scroll_target_y, true);
            continue;
        }
        float rem_x = lo->scroll_target_x - lo->scroll_x;
        float rem_y = lo->scroll_target_y - lo->scroll_y;
        if (!isfinite(rem_x) || !isfinite(rem_y) || (fabsf(rem_x) <= 0.35f && fabsf(rem_y) <= 0.35f)) {
            (void)ig_scroll_apply_offset(ctx, i, lo->scroll_target_x, lo->scroll_target_y, true);
        } else {
            float nx = lo->scroll_x + rem_x * alpha;
            float ny = lo->scroll_y + rem_y * alpha;
            (void)ig_scroll_apply_offset(ctx, i, nx, ny, false);
            still_active++;
        }
    }
    ctx->active_scroll_anims = still_active;
    return still_active > 0u;
}

void ig_scroll_into_view(ig_ctx_t *ctx, ig_node_t scroll_node, ig_node_t target_node) {
    uint32_t sidx = 0u, tidx = 0u;
    if (!ig_node_resolve(ctx, scroll_node, &sidx) ||
        !ig_node_resolve(ctx, target_node, &tidx)) return;
    ig_rect_t sr = ctx->nodes.layout_out[sidx].rect;
    ig_rect_t tr = ctx->nodes.layout_out[tidx].rect;
    float dy = 0.0f;
    if (tr.y < sr.y) dy = tr.y - sr.y;
    else if (tr.y + tr.h > sr.y + sr.h) dy = (tr.y + tr.h) - (sr.y + sr.h);
    if (fabsf(dy) > 0.5f) ig_scroll_by(ctx, scroll_node, 0.0f, dy);
}

bool ig_node_scroll_into_view(ig_ctx_t *ctx, ig_node_t target_node, float *out_scroll_y) {
    uint32_t tidx = 0u;
    if (!ig_node_resolve(ctx, target_node, &tidx)) return false;
    float last_sy = 0.0f;
    uint32_t anc = ctx->nodes.parent[tidx];
    int guard = 0;
    while (anc != IG_INVALID_IDX && guard++ < 128) {
        const ig_layout_hot_t *ali = &ctx->nodes.layout_hot[anc];
        const ig_layout_out_t *alo = &ctx->nodes.layout_out[anc];
        if (ali->flags & (IG_LH_SCROLL_Y | IG_LH_SCROLL_X)) {
            ig_rect_t sr = alo->rect;
            ig_rect_t tr = ctx->nodes.layout_out[tidx].rect;
            if (sr.w <= 0.5f || sr.h <= 0.5f || (tr.w <= 0.5f && tr.h <= 0.5f)) {
                anc = ctx->nodes.parent[anc];
                continue;
            }
            float nx = alo->scroll_x;
            float ny = alo->scroll_y;
            if ((ali->flags & IG_LH_SCROLL_Y) && alo->content_h > sr.h + 0.5f) {
                float margin_top = sr.y + 8.0f;
                float margin_bot = sr.y + sr.h - 8.0f;
                bool spans_vp = (tr.y <= margin_top && (tr.y + tr.h) >= margin_bot);
                if (!spans_vp && (tr.y < margin_top || (tr.y + tr.h) > margin_bot)) {
                    /* Frame target cleanly in the upper-middle (~35% from top of viewport) */
                    float desired_y = sr.y + sr.h * 0.35f - tr.h * 0.5f;
                    if (desired_y < sr.y + 12.0f) desired_y = sr.y + 12.0f;
                    ny = alo->scroll_y + (tr.y - desired_y);
                }
            }
            if ((ali->flags & IG_LH_SCROLL_X) && alo->content_w > sr.w + 0.5f) {
                bool spans_vp_x = (tr.x <= sr.x + 8.0f && (tr.x + tr.w) >= sr.x + sr.w - 8.0f);
                if (!spans_vp_x && (tr.x < sr.x + 8.0f || (tr.x + tr.w) > sr.x + sr.w - 8.0f)) {
                    float desired_x = sr.x + sr.w * 0.35f - tr.w * 0.5f;
                    if (desired_x < sr.x + 12.0f) desired_x = sr.x + 12.0f;
                    nx = alo->scroll_x + (tr.x - desired_x);
                }
            }
            (void)ig_scroll_apply_offset(ctx, anc, nx, ny, true);
            last_sy = ctx->nodes.layout_out[anc].scroll_y;
        }
        anc = ctx->nodes.parent[anc];
    }
    if (out_scroll_y) *out_scroll_y = last_sy;
    return true;
}

static void ig_find_primary_scroll_rec(const ig_ctx_t *ctx, uint32_t idx,
                                        uint32_t *best_idx, float *best_score) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || ig_node_is_display_hidden(ctx, idx)) return;
    if (ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_HIDDEN) return;
    const ig_layout_hot_t *li = &n->layout_hot[idx];
    const ig_layout_out_t *lo = &n->layout_out[idx];
    if ((li->flags & IG_LH_SCROLL_Y) && lo->rect.w > 10.0f && lo->rect.h > 10.0f) {
        float max_y = lo->content_h > lo->rect.h ? (lo->content_h - lo->rect.h) : 0.0f;
        if (max_y > 1.0f) {
            float area = lo->rect.w * lo->rect.h;
            if (area > *best_score) {
                *best_score = area;
                *best_idx   = idx;
            }
        }
    }
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        ig_find_primary_scroll_rec(ctx, c, best_idx, best_score);
    }
}

ig_node_t ig_find_primary_scroll_y(const ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u, ridx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return IG_NODE_NULL;
    if (!ig_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return IG_NODE_NULL;
    uint32_t best = IG_INVALID_IDX;
    float best_score = 0.0f;
    ig_find_primary_scroll_rec(ctx, ridx, &best, &best_score);
    return best == IG_INVALID_IDX ? IG_NODE_NULL : ig_node_from_idx(ctx, best);
}
