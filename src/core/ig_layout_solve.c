#include "ig_layout_internal.h"

static void ig_layout_solve_anchored(ig_solve_env_t *env) {
    ig_ctx_t *ctx = env->ctx;
    ig_nodes_soa_t *n = &ctx->nodes;
    ig_rect_t vp = { 0.0f, 0.0f, env->win_w, env->win_h };
    float margin = 8.0f;

    for (uint32_t i = 0; i < env->anchored_count; i++) {
        uint32_t idx = env->anchored_list[i];
        if (!n->alive[idx]) continue;
        float    prev_bp_w = env->cur_bp_w;
        ig_bp_t prev_bp   = env->cur_bp;
        if (ctx->bp_scope_count > 0u) {
            env->cur_bp_w = ig_node_bp_width_idx(ctx, idx);
            env->cur_bp   = ig_breakpoint(&ctx->tokens, env->cur_bp_w);
        }
        const ig_layout_hot_t *li = &n->layout_hot[idx];
        ig_layout_ext_t *lx = ig_node_layout_ext_mut_if(ctx, idx);
        uint32_t aidx = 0u;
        ig_rect_t arect = { 0, 0, 0, 0 };
        if (lx) {
            if (ig_node_resolve(ctx, lx->anchor, &aidx)) {
                ig_rect_t ar = n->layout_out[aidx].rect;
                if (ar.w > 0.0f || ar.h > 0.0f) {
                    arect                    = ar;
                    lx->last_anchor_rect     = ar;
                    lx->has_last_anchor_rect = true;
                } else if (lx->has_last_anchor_rect) {
                    arect = lx->last_anchor_rect;
                } else {
                    arect = ar;
                }
            } else if (!ig_node_is_null(lx->anchor) &&
                       ig_node_a11y_role(ctx, idx) == IG_A11Y_ROLE_TOOLTIP) {
                lx->anchor               = IG_NODE_NULL;
                lx->has_last_anchor_rect = false;
                n->layout_hot[idx].display = (uint8_t)IG_DISPLAY_NONE;
                ig_layout_clear_hidden_rect(ctx, idx);
                env->cur_bp_w = prev_bp_w;
                env->cur_bp   = prev_bp;
                continue;
            } else if (lx->has_last_anchor_rect) {
                arect = lx->last_anchor_rect;
            }
        }

        ig_rect_t bounds  = vp;
        ig_rect_t clip_vp = vp;
        bool in_portal = false;
        uint32_t par = n->parent[idx];
        if (par != IG_INVALID_IDX && n->alive[par] &&
            (n->layout_hot[par].flags & IG_LH_PORTAL_ROOT) != 0u) {
            ig_rect_t pr = n->layout_out[par].rect;
            if (pr.w >= 1.0f && pr.h >= 1.0f) {
                bounds    = pr;
                clip_vp   = ig_rect_intersect(n->layout_out[par].clip_rect, pr);
                in_portal = true;
            }
        }

        float avail_w = fmaxf(1.0f, bounds.w - margin * 2.0f);
        float avail_h = fmaxf(1.0f, bounds.h - margin * 2.0f);
        bool auto_scr = (lx && (lx->anchor_flags & IG_ANCHOR_F_AUTO_SCROLL) != 0u);
        if (auto_scr) {
            uint8_t scr_bits = (uint8_t)(IG_LH_SCROLL_Y | IG_LH_CLIP_OVERFLOW | IG_LH_AUTO_GUTTER);
            if ((n->layout_hot[idx].flags & scr_bits) != 0u || n->layout_out[idx].gutter_r > 0.0f) {
                n->layout_hot[idx].flags &= (uint8_t)~scr_bits;
                n->layout_out[idx].gutter_r      = 0.0f;
                n->layout_out[idx].measure_valid = false;
                n->layout_out[idx].place_valid   = false;
            }
        }
        ig_vec2_t ms = ig_measure_node_(env, idx, avail_w, avail_h);
        float w = ig_clamp_axis_ext(ms.x, lx, true, bounds.w, env->rem_px);
        float off = lx ? lx->anchor_offset_px : 0.0f;
        ig_side_t side = lx ? (ig_side_t)lx->anchor_side : IG_SIDE_BOTTOM;
        uint8_t a_align = lx ? lx->anchor_align : (uint8_t)IG_START;
        bool flip_clamp = (li->flags & IG_LH_FLIP_CLAMP) != 0u;
        if (flip_clamp && w > avail_w) {
            w = avail_w;
        }
        if (w < ms.x - 0.5f && n->layout_hot[idx].height_u == (uint8_t)IG_LEN_AUTO) {
            ms = ig_measure_node_(env, idx, w, avail_h);
        }
        float nat_h = ms.y;
        float h = ig_clamp_axis_ext(nat_h, lx, false, bounds.h, env->rem_px);

        /* Smart portal/viewport flip if requested */
        float bx0 = bounds.x;
        float by0 = bounds.y;
        float bx1 = bounds.x + bounds.w;
        float by1 = bounds.y + bounds.h;
        bool has_anchor_geom = (arect.w > 0.0f || arect.h > 0.0f || (lx && !ig_node_is_null(lx->anchor)));
        float room_bot = (by1 - margin) - (arect.y + arect.h + off);
        float room_top = (arect.y - off) - (by0 + margin);
        if (flip_clamp) {
            if (side == IG_SIDE_BOTTOM && (arect.y + arect.h + off + h > by1 - margin) &&
                ((arect.y - off - h >= by0 + margin) || (auto_scr && room_top > room_bot + 32.0f))) {
                side = IG_SIDE_TOP;
            } else if (side == IG_SIDE_TOP && (arect.y - off - h < by0 + margin) &&
                       ((arect.y + arect.h + off + h <= by1 - margin) || (auto_scr && room_bot > room_top + 32.0f))) {
                side = IG_SIDE_BOTTOM;
            } else if (side == IG_SIDE_RIGHT && (arect.x + arect.w + off + w > bx1 - margin) &&
                       (arect.x - off - w >= bx0 + margin)) {
                side = IG_SIDE_LEFT;
            } else if (side == IG_SIDE_LEFT && (arect.x - off - w < bx0 + margin) &&
                       (arect.x + arect.w + off + w <= bx1 - margin)) {
                side = IG_SIDE_RIGHT;
            }
        }

        if (auto_scr) {
            float edge_h = avail_h;
            if (flip_clamp && has_anchor_geom) {
                if (side == IG_SIDE_BOTTOM && room_bot >= 64.0f)   edge_h = fminf(avail_h, room_bot);
                else if (side == IG_SIDE_TOP && room_top >= 64.0f) edge_h = fminf(avail_h, room_top);
            }
            if (flip_clamp && h > edge_h) h = edge_h;
            if (nat_h > h + 0.5f) {
                uint8_t add_f = (uint8_t)(IG_LH_SCROLL_Y | IG_LH_CLIP_OVERFLOW);
                if (!(lx->anchor_flags & IG_ANCHOR_F_NO_GUTTER)) add_f |= (uint8_t)IG_LH_AUTO_GUTTER;
                n->layout_hot[idx].flags |= add_f;
                n->layout_out[idx].place_valid = false;
            } else {
                n->layout_out[idx].scroll_y        = 0.0f;
                n->layout_out[idx].scroll_target_y = 0.0f;
            }
        } else if (in_portal && flip_clamp) {
            if (h > avail_h) h = avail_h;
        }

        float px = arect.x, py = arect.y;
        switch (side) {
            case IG_SIDE_BOTTOM: py = arect.y + arect.h + off; break;
            case IG_SIDE_TOP:    py = arect.y - h - off; break;
            case IG_SIDE_RIGHT:  px = arect.x + arect.w + off; break;
            case IG_SIDE_LEFT:   px = arect.x - w - off; break;
        }

        if (side == IG_SIDE_BOTTOM || side == IG_SIDE_TOP) {
            if (a_align == (uint8_t)IG_CENTER)   px = arect.x + (arect.w - w) * 0.5f;
            else if (a_align == (uint8_t)IG_END) px = arect.x + arect.w - w;
        } else {
            if (a_align == (uint8_t)IG_CENTER)   py = arect.y + (arect.h - h) * 0.5f;
            else if (a_align == (uint8_t)IG_END) py = arect.y + arect.h - h;
        }

        if (flip_clamp) {
            float min_x = bx0 + margin;
            float min_y = by0 + margin;
            float max_x = bx1 - w - margin;
            float max_y = by1 - h - margin;
            px = ig_clampf(px, min_x, max_x > min_x ? max_x : min_x);
            py = ig_clampf(py, min_y, max_y > min_y ? max_y : min_y);
        }

        n->dirty[idx] |= IG_DIRTY_LAYOUT;
        ig_layout_node_(env, idx, px, py, w, h, clip_vp);
        env->cur_bp_w = prev_bp_w;
        env->cur_bp   = prev_bp;
    }
}

/* ==================== Scope-Owned Post-Layout Geometry Observers ==================== */

static void ig_layout_obs_release_idx(ig_ctx_t *ctx, uint32_t idx) {
    ig_layout_obs_pool_t *p = &ctx->layout_obs;
    if (idx >= p->count) return;
    ig_layout_obs_rec_t *r = &p->items[idx];
    if (!r->alive) return;

    uint32_t sidx = r->owner_scope;
    if (sidx != IG_INVALID_IDX && sidx < ctx->scopes.count) {
        uint32_t *pp = &ctx->scopes.first_layout_obs[sidx];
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
    r->node        = IG_NODE_NULL;
    r->cb          = NULL;
    r->ud          = NULL;
    r->has_fired   = false;
    if (p->alive_count > 0u) p->alive_count--;

    if (p->free_count >= p->free_cap) {
        uint32_t ncap = p->free_cap ? (p->free_cap * 2u) : 16u;
        uint32_t *nf = (uint32_t *)ig_mem_realloc(
            &ctx->alloc, p->free_stack, (size_t)ncap * sizeof(uint32_t));
        if (nf) { p->free_stack = nf; p->free_cap = ncap; }
    }
    if (p->free_count < p->free_cap) p->free_stack[p->free_count++] = idx;
}

void ig_node_on_layout(ig_ctx_t *ctx, ig_node_t node, ig_layout_cb_t cb, void *ud) {
    if (!ctx || !cb || !ig_node_is_alive(ctx, node)) return;
    uint32_t sidx = IG_INVALID_IDX;
    if (!ig_scope_resolve(ctx, ig_scope_current(ctx), &sidx)) sidx = IG_INVALID_IDX;

    ig_layout_obs_pool_t *p = &ctx->layout_obs;
    uint32_t idx = 0u;
    if (p->free_count > 0u) {
        idx = p->free_stack[--p->free_count];
    } else {
        if (p->count >= p->cap) {
            uint32_t ncap = p->cap ? (p->cap * 2u) : 16u;
            if (ncap > IG_HANDLE_MAX_SLOTS) return;
            ig_layout_obs_rec_t *ni = (ig_layout_obs_rec_t *)ig_mem_realloc(
                &ctx->alloc, p->items, (size_t)ncap * sizeof(ig_layout_obs_rec_t));
            if (!ni) return;
            memset(ni + p->cap, 0, (size_t)(ncap - p->cap) * sizeof(ig_layout_obs_rec_t));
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

    ig_layout_obs_rec_t *r = &p->items[idx];
    uint16_t gen = r->generation ? r->generation : 1u;
    r->alive       = true;
    r->generation  = gen;
    r->owner_scope = sidx;
    r->scope_next  = (sidx != IG_INVALID_IDX) ? ctx->scopes.first_layout_obs[sidx] : IG_INVALID_IDX;
    r->node        = node;
    r->cb          = cb;
    r->ud          = ud;
    r->last_rect   = (ig_rect_t){ 0.0f, 0.0f, 0.0f, 0.0f };
    r->has_fired   = false;
    if (sidx != IG_INVALID_IDX) ctx->scopes.first_layout_obs[sidx] = idx;
    p->alive_count++;
}

void ig_layout_cancel_scope_obs(ig_ctx_t *ctx, uint32_t scope_idx) {
    if (!ctx || scope_idx >= ctx->scopes.count) return;
    uint32_t cur = ctx->scopes.first_layout_obs[scope_idx];
    ctx->scopes.first_layout_obs[scope_idx] = IG_INVALID_IDX;
    while (cur != IG_INVALID_IDX) {
        uint32_t next = ctx->layout_obs.items[cur].scope_next;
        ctx->layout_obs.items[cur].owner_scope = IG_INVALID_IDX;
        ctx->layout_obs.items[cur].scope_next  = IG_INVALID_IDX;
        ig_layout_obs_release_idx(ctx, cur);
        cur = next;
    }
}

void ig_layout_cancel_node_obs(ig_ctx_t *ctx, ig_node_t node) {
    if (!ctx || ctx->layout_obs.alive_count == 0u || ig_node_is_null(node)) return;
    ig_layout_obs_pool_t *p = &ctx->layout_obs;
    for (uint32_t i = 0u; i < p->count; i++) {
        if (p->items[i].alive && ig_node_eq(p->items[i].node, node)) {
            ig_layout_obs_release_idx(ctx, i);
            if (p->alive_count == 0u) break;
        }
    }
}

void ig_layout_shutdown_ctx(ig_ctx_t *ctx) {
    if (!ctx) return;
    ig_mem_free(&ctx->alloc, ctx->layout_obs.items);
    ig_mem_free(&ctx->alloc, ctx->layout_obs.free_stack);
    memset(&ctx->layout_obs, 0, sizeof(ctx->layout_obs));
    ctx->in_layout_obs_notify = false;
}

typedef struct {
    uint32_t idx;
    uint16_t gen;
} ig_layout_obs_snap_t;

static void ig_layout_notify_observers(ig_ctx_t *ctx, uint32_t widx) {
    ig_layout_obs_pool_t *p = &ctx->layout_obs;
    if (p->alive_count == 0u) return;

    ig_layout_obs_snap_t stack_snap[64];
    ig_layout_obs_snap_t *snap = stack_snap;
    uint32_t snap_cnt = 0u, snap_cap = 64u;

    for (uint32_t i = 0u; i < p->count; i++) {
        if (!p->items[i].alive) continue;
        uint32_t nidx = 0u;
        if (!ig_node_resolve(ctx, p->items[i].node, &nidx)) continue;
        if (ctx->nodes.window_idx[nidx] != (uint16_t)widx) continue;
        if (snap_cnt >= snap_cap) {
            uint32_t ncap = snap_cap * 2u;
            ig_layout_obs_snap_t *ns = (ig_layout_obs_snap_t *)ig_mem_realloc(
                &ctx->alloc, snap == stack_snap ? NULL : snap,
                (size_t)ncap * sizeof(ig_layout_obs_snap_t));
            if (!ns) break;
            if (snap == stack_snap) memcpy(ns, stack_snap, sizeof(stack_snap));
            snap     = ns;
            snap_cap = ncap;
        }
        snap[snap_cnt].idx = i;
        snap[snap_cnt].gen = p->items[i].generation;
        snap_cnt++;
    }

    for (uint32_t s = 0u; s < snap_cnt; s++) {
        uint32_t oi = snap[s].idx;
        if (oi >= p->count) continue;
        ig_layout_obs_rec_t *r = &p->items[oi];
        if (!r->alive || r->generation != snap[s].gen || !r->cb) continue;

        uint32_t nidx = 0u;
        if (!ig_node_resolve(ctx, r->node, &nidx)) {
            ig_layout_obs_release_idx(ctx, oi);
            continue;
        }
        if (ctx->nodes.window_idx[nidx] != (uint16_t)widx) continue;

        ig_rect_t cur = ctx->nodes.layout_out[nidx].rect;
        bool fire = false;
        if (!r->has_fired) {
            fire = (cur.w > 0.0f || cur.h > 0.0f);
        } else {
            fire = (fabsf(cur.x - r->last_rect.x) > 0.5f ||
                    fabsf(cur.y - r->last_rect.y) > 0.5f ||
                    fabsf(cur.w - r->last_rect.w) > 0.5f ||
                    fabsf(cur.h - r->last_rect.h) > 0.5f);
        }
        if (!fire) continue;

        r->last_rect = cur;
        r->has_fired = true;
        ig_node_t      nd = r->node;
        ig_layout_cb_t cb = r->cb;
        void           *ud = r->ud;
        cb(ctx, nd, cur, ud);
    }

    if (snap != stack_snap) ig_mem_free(&ctx->alloc, snap);
}

/* ==================== Public Layout API ==================== */

static void ig_layout_invalidate_text_caches(ig_ctx_t *ctx) {
    if (!ctx) return;
    for (uint32_t i = 0u; i < ctx->nodes.count; i++) {
        if (!ctx->nodes.alive[i]) continue;
        ctx->nodes.layout_out[i].measure_valid = false;
        ctx->nodes.layout_out[i].place_valid   = false;
        if (ctx->nodes.kind[i] == IG_NODE_TEXT) {
            ig_node_content_t *cn = ig_node_content_mut_if(ctx, i);
            if (cn) cn->prewrap_valid = false;
            ig_node_mark_dirty(ctx, ig_node_from_idx(ctx, i), IG_DIRTY_LAYOUT);
        }
    }
}

void ig_layout_set_measurer_ex(ig_ctx_t *ctx, ig_measure_text_ex_fn fn, void *ud) {
    if (!ctx) return;
    ctx->measure_text_ex = fn;
    ctx->measure_text_w  = NULL;
    ctx->measure_text    = NULL;
    ctx->measure_advance = NULL;
    ctx->measure_text_ud = ud;
    if (fn) g_ig_typo_ext_registered = 1u;
    ig_layout_invalidate_text_caches(ctx);
}

void ig_layout_set_font_metrics(ig_ctx_t *ctx, float sans_ascent_em, float sans_descent_em,
                                float mono_ascent_em, float mono_descent_em) {
    if (!ctx) return;
    ctx->sans_ascent_em  = (isfinite(sans_ascent_em)  && sans_ascent_em  > 0.1f)  ? sans_ascent_em  : 0.0f;
    ctx->sans_descent_em = (isfinite(sans_descent_em) && sans_descent_em >= 0.0f) ? sans_descent_em : 0.0f;
    ctx->mono_ascent_em  = (isfinite(mono_ascent_em)  && mono_ascent_em  > 0.1f)  ? mono_ascent_em  : 0.0f;
    ctx->mono_descent_em = (isfinite(mono_descent_em) && mono_descent_em >= 0.0f) ? mono_descent_em : 0.0f;
    ig_layout_invalidate_text_caches(ctx);
}

void ig_layout_set_measurer_w(ig_ctx_t *ctx, ig_measure_text_w_fn fn, void *ud) {
    if (!ctx) return;
    ctx->measure_text_w  = fn;
    ctx->measure_text_ex = NULL;
    ctx->measure_text    = NULL;
    ctx->measure_advance = NULL;
    ctx->measure_text_ud = ud;
    ig_layout_invalidate_text_caches(ctx);
}

void ig_layout_set_measurer(ig_ctx_t *ctx, ig_measure_text_fn fn, void *ud) {
    if (!ctx) return;
    ctx->measure_text    = fn;
    ctx->measure_text_ex = NULL;
    ctx->measure_text_w  = NULL;
    ctx->measure_advance = NULL;
    ctx->measure_text_ud = ud;
    ig_layout_invalidate_text_caches(ctx);
}

bool ig_layout_solve(ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u, ridx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return false;
    if (!ig_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return false;

    /* ZERO layout work when only paint-dirty (or completely clean)! */
    if (!(ctx->nodes.dirty[ridx] & (IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE))) {
        ctx->layout_stats.layout_node_visits = 0u;
        return false;
    }

    ig_solve_env_t env;
    memset(&env, 0, sizeof(env));
    ctx->active_dpi_scale = ctx->wins.dpi_scale[widx] >= 0.25f ? ctx->wins.dpi_scale[widx] : 1.0f;
    env.ctx      = ctx;
    env.rem_px   = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    env.win_w    = ctx->wins.w[widx];
    env.win_h    = ctx->wins.h[widx];
    env.cur_bp_w = env.win_w;
    env.cur_bp   = ig_breakpoint(&ctx->tokens, env.win_w);

    ig_rect_t vp = { 0.0f, 0.0f, env.win_w, env.win_h };
    ig_layout_node_(&env, ridx, 0.0f, 0.0f, env.win_w, env.win_h, vp);
    if (env.anchored_count > 0u) ig_layout_solve_anchored(&env);

    /* Fire scope-owned post-layout observers whose geometry changed; allow at most
     * ONE bounded convergence re-solve so virtualized editors/lists populate frame 1. */
    if (!ctx->in_layout_obs_notify && ctx->layout_obs.alive_count > 0u) {
        ctx->in_layout_obs_notify = true;
        ig_layout_notify_observers(ctx, widx);
        if (ig_win_resolve(ctx, win, &widx) &&
            ig_node_resolve(ctx, ctx->wins.root[widx], &ridx) &&
            (ctx->nodes.dirty[ridx] & (IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE))) {
            env.anchored_count = 0u;
            ig_layout_node_(&env, ridx, 0.0f, 0.0f, env.win_w, env.win_h, vp);
            if (env.anchored_count > 0u) ig_layout_solve_anchored(&env);
            ig_layout_notify_observers(ctx, widx);
        }
        ctx->in_layout_obs_notify = false;
    }

    ig_mem_free(&ctx->alloc, env.anchored_list);

    ctx->layout_stats.layout_pass_count++;
    ctx->layout_stats.layout_node_visits = env.visits;
    ctx->layout_stats.total_node_visits += env.visits;
    ctx->layout_stats.cache_hits        += env.cache_hits;
    if (ctx->trace_enabled) {
        ig_trace_record(ctx, IG_TRACE_LAYOUT_SOLVE, win.raw,
                         env.visits, env.cache_hits, ctx->layout_stats.layout_pass_count);
    }
    if (ctx->router_post_layout) {
        ctx->router_post_layout(ctx);
    }
    if (ctx->flip_flush) {
        ctx->flip_flush(ctx, win);
    }
    return true;
}
