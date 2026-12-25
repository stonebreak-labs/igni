#include "ig_canvas_internal.h"

#include <math.h>
#include <string.h>

/* ==================== Infinite Pan/Zoom 2D Camera Controller ====================
 * Pure ISO C11, zero per-frame heap allocations, zero layout passes on pan/zoom.
 */

static inline float vp_eff_zoom(const ig_viewport_2d_t *vp) {
    if (!vp) return 1.0f;
    return (isfinite(vp->zoom) && vp->zoom > 1e-5f) ? vp->zoom : 1.0f;
}

static inline void vp_zoom_bounds(const ig_viewport_2d_t *vp, float *out_min, float *out_max) {
    float mn = (vp && isfinite(vp->min_zoom) && vp->min_zoom > 1e-4f) ? vp->min_zoom : 0.1f;
    float mx = (vp && isfinite(vp->max_zoom) && vp->max_zoom >= mn)   ? vp->max_zoom : 16.0f;
    *out_min = mn;
    *out_max = mx;
}

void ig_viewport_2d_init(ig_viewport_2d_t *vp, float min_zoom, float max_zoom) {
    if (!vp) return;
    memset(vp, 0, sizeof(*vp));
    vp->min_zoom     = (isfinite(min_zoom) && min_zoom > 1e-4f) ? min_zoom : 0.1f;
    vp->max_zoom     = (isfinite(max_zoom) && max_zoom >= vp->min_zoom) ? max_zoom : 16.0f;
    vp->zoom         = ig_clampf(1.0f, vp->min_zoom, vp->max_zoom);
    vp->change_sig   = IG_SIG_NULL;
    vp->pan_enabled  = true;
    vp->zoom_enabled = true;
}

void ig_viewport_2d_set_change_sig(ig_viewport_2d_t *vp, ig_sig_t change_sig) {
    if (vp) vp->change_sig = change_sig;
}

void ig_viewport_2d_notify(ig_ctx_t *ctx, ig_viewport_2d_t *vp) {
    if (!ctx || !vp || ig_sig_is_null(vp->change_sig)) return;
    uint32_t sidx = 0u;
    if (!ig_sig_resolve(ctx, vp->change_sig, &sidx)) return;
    if (ctx->sigs.kind[sidx] == (uint8_t)IG_VAL_I32) {
        ig_untrack_begin(ctx);
        int32_t v = ig_sig_get_i32(ctx, vp->change_sig);
        ig_untrack_end(ctx);
        ig_sig_set_i32(ctx, vp->change_sig, v + 1);
    } else {
        ig_sig_notify(ctx, vp->change_sig);
    }
}

void ig_viewport_pan_by(ig_viewport_2d_t *vp, float dx, float dy) {
    if (!vp) return;
    if (!isfinite(vp->pan_x)) vp->pan_x = 0.0f;
    if (!isfinite(vp->pan_y)) vp->pan_y = 0.0f;
    if (isfinite(dx) && isfinite(vp->pan_x + dx)) vp->pan_x += dx;
    if (isfinite(dy) && isfinite(vp->pan_y + dy)) vp->pan_y += dy;
}

void ig_viewport_pan_by_ctx(ig_ctx_t *ctx, ig_viewport_2d_t *vp, float dx, float dy) {
    if (!vp) return;
    ig_viewport_pan_by(vp, dx, dy);
    ig_viewport_2d_notify(ctx, vp);
}

bool ig_viewport_zoom_at(ig_viewport_2d_t *vp, float local_x, float local_y, float factor) {
    if (!vp || !isfinite(local_x) || !isfinite(local_y) || !isfinite(factor) || factor <= 1e-4f) {
        return false;
    }
    if (!isfinite(vp->pan_x)) vp->pan_x = 0.0f;
    if (!isfinite(vp->pan_y)) vp->pan_y = 0.0f;
    float old_z = vp_eff_zoom(vp);
    float mn = 0.1f, mx = 16.0f;
    vp_zoom_bounds(vp, &mn, &mx);
    float new_z = ig_clampf(old_z * factor, mn, mx);
    if (!isfinite(new_z) || fabsf(new_z - old_z) < 1e-6f) return false;

    float wx = (local_x - vp->pan_x) / old_z;
    float wy = (local_y - vp->pan_y) / old_z;
    float npx = local_x - wx * new_z;
    float npy = local_y - wy * new_z;
    if (!isfinite(npx) || !isfinite(npy)) return false;
    vp->zoom  = new_z;
    vp->pan_x = npx;
    vp->pan_y = npy;
    return true;
}

bool ig_viewport_zoom_at_ctx(ig_ctx_t *ctx, ig_viewport_2d_t *vp,
                             float local_x, float local_y, float factor) {
    if (!ig_viewport_zoom_at(vp, local_x, local_y, factor)) return false;
    ig_viewport_2d_notify(ctx, vp);
    return true;
}

ig_vec2_t ig_viewport_world_to_screen(const ig_viewport_2d_t *vp, ig_vec2_t world_pt) {
    if (!vp) return world_pt;
    float z = vp_eff_zoom(vp);
    ig_vec2_t out = { world_pt.x * z + vp->pan_x, world_pt.y * z + vp->pan_y };
    return out;
}

ig_vec2_t ig_viewport_screen_to_world(const ig_viewport_2d_t *vp, ig_vec2_t local_pt) {
    if (!vp) return local_pt;
    float z = vp_eff_zoom(vp);
    ig_vec2_t out = { (local_pt.x - vp->pan_x) / z, (local_pt.y - vp->pan_y) / z };
    return out;
}

void ig_viewport_fit_rect(ig_viewport_2d_t *vp, ig_rect_t world_bounds,
                          ig_rect_t canvas_size, float pad_px) {
    if (!vp) return;
    if (!isfinite(world_bounds.x) || !isfinite(world_bounds.y) ||
        !isfinite(world_bounds.w) || !isfinite(world_bounds.h) ||
        !isfinite(canvas_size.w) || !isfinite(canvas_size.h)) return;
    if (canvas_size.w <= 1e-3f || canvas_size.h <= 1e-3f) return;
    float pad = (isfinite(pad_px) && pad_px > 0.0f) ? pad_px : 0.0f;
    float avail_w = canvas_size.w - 2.0f * pad;
    float avail_h = canvas_size.h - 2.0f * pad;
    if (avail_w < 1.0f) avail_w = 1.0f;
    if (avail_h < 1.0f) avail_h = 1.0f;

    float zx = (world_bounds.w > 1e-4f) ? (avail_w / world_bounds.w) : 1.0f;
    float zy = (world_bounds.h > 1e-4f) ? (avail_h / world_bounds.h) : 1.0f;
    float mn = 0.1f, mx = 16.0f;
    vp_zoom_bounds(vp, &mn, &mx);
    float z = ig_clampf(zx < zy ? zx : zy, mn, mx);

    float wcx = world_bounds.x + world_bounds.w * 0.5f;
    float wcy = world_bounds.y + world_bounds.h * 0.5f;
    float npx = canvas_size.w * 0.5f - wcx * z;
    float npy = canvas_size.h * 0.5f - wcy * z;
    if (!isfinite(z) || !isfinite(npx) || !isfinite(npy)) return;
    vp->zoom  = z;
    vp->pan_x = npx;
    vp->pan_y = npy;
}

void ig_viewport_fit_rect_ctx(ig_ctx_t *ctx, ig_viewport_2d_t *vp,
                              ig_rect_t world_bounds, ig_rect_t canvas_size, float pad_px) {
    ig_viewport_fit_rect(vp, world_bounds, canvas_size, pad_px);
    ig_viewport_2d_notify(ctx, vp);
}

/* ==================== Built-In Pointer, Wheel & Two-Finger Touch Controls ==================== */

void ig_canvas_viewport_on_wheel_(ig_canvas_rt_t *rt, ig_ev_t *ev) {
    if (!rt || !ev || !rt->viewport || !rt->viewport->zoom_enabled) return;
    if (fabsf(ev->wheel_y) < 1e-4f) return;

    float factor = expf(-ev->wheel_y * 0.0025f);
    factor = ig_clampf(factor, 0.5f, 2.0f);
    if (ig_viewport_zoom_at(rt->viewport, ev->local_x, ev->local_y, factor)) {
        ig_node_mark_dirty(rt->ctx, rt->node, IG_DIRTY_PAINT);
        ig_viewport_2d_notify(rt->ctx, rt->viewport);
    }
    ev->prevent_default  = true;
    ev->stop_propagation = true;
}

bool ig_canvas_viewport_begin_pan_(ig_canvas_rt_t *rt, ig_ev_t *ev, bool on_empty_bg) {
    if (!rt || !ev || !rt->viewport || !rt->viewport->pan_enabled) return false;
    bool allow = (ev->button == IG_MOUSE_MIDDLE) ||
                 (ev->button == IG_MOUSE_LEFT && on_empty_bg);
    if (!allow) return false;

    rt->panning      = true;
    rt->panned_moved = false;
    rt->pan_button   = ev->button;
    rt->pan_last_x   = ev->x;
    rt->pan_last_y   = ev->y;
    ig_pointer_capture(rt->ctx, rt->node);
    if (rt->last_cursor != IG_CURSOR_GRABBING) {
        rt->last_cursor = IG_CURSOR_GRABBING;
        ig_canvas_set_node_cursor_(rt->ctx, rt->node, IG_CURSOR_GRABBING);
    }
    ev->prevent_default = true;
    return true;
}

bool ig_canvas_viewport_move_pan_(ig_canvas_rt_t *rt, ig_ev_t *ev) {
    if (!rt || !ev || !rt->panning || !rt->viewport) return false;
    float dx = ev->x - rt->pan_last_x;
    float dy = ev->y - rt->pan_last_y;
    rt->pan_last_x = ev->x;
    rt->pan_last_y = ev->y;
    if (fabsf(dx) > 1e-4f || fabsf(dy) > 1e-4f) {
        rt->panned_moved = true;
        ig_viewport_pan_by(rt->viewport, dx, dy);
        ig_node_mark_dirty(rt->ctx, rt->node, IG_DIRTY_PAINT);
        ig_viewport_2d_notify(rt->ctx, rt->viewport);
    }
    ev->prevent_default = true;
    return true;
}

bool ig_canvas_viewport_end_pan_(ig_canvas_rt_t *rt, ig_ev_t *ev) {
    if (!rt || !ev || !rt->panning || ev->button != rt->pan_button) return false;
    rt->panning = false;
    if (ig_node_eq(ig_pointer_captured_node(rt->ctx), rt->node)) {
        ig_pointer_release(rt->ctx);
    }
    ig_cursor_t rest = (rt->viewport && rt->viewport->pan_enabled)
                     ? IG_CURSOR_GRAB : IG_CURSOR_DEFAULT;
    if (rt->last_cursor != rest) {
        rt->last_cursor = rest;
        ig_canvas_set_node_cursor_(rt->ctx, rt->node, rest);
    }
    ev->prevent_default = true;
    return true;
}

void ig_canvas_viewport_cancel_pan_(ig_canvas_rt_t *rt) {
    if (!rt) return;
    if (rt->panning) {
        rt->panning = false;
        rt->panned_moved = false;
        if (ig_node_eq(ig_pointer_captured_node(rt->ctx), rt->node)) {
            ig_pointer_release(rt->ctx);
        }
        ig_cursor_t rest = (rt->viewport && rt->viewport->pan_enabled)
                         ? IG_CURSOR_GRAB : IG_CURSOR_DEFAULT;
        if (rt->last_cursor != rest) {
            rt->last_cursor = rest;
            ig_canvas_set_node_cursor_(rt->ctx, rt->node, rest);
        }
    }
    rt->fingers[0].active = false;
    rt->fingers[1].active = false;
    rt->pinch_active      = false;
}

static ig_canvas_rt_t *canvas_find_by_node(ig_ctx_t *ctx, ig_node_t node) {
    for (ig_canvas_rt_t *rt = (ig_canvas_rt_t *)ctx->canvas_head; rt; rt = rt->next) {
        if (ig_node_eq(rt->node, node) && ig_node_is_alive(ctx, rt->node)) return rt;
    }
    return NULL;
}

static ig_canvas_rt_t *canvas_find_active_touch(ig_ctx_t *ctx, int32_t touch_id) {
    for (ig_canvas_rt_t *rt = (ig_canvas_rt_t *)ctx->canvas_head; rt; rt = rt->next) {
        if (!rt->viewport || !ig_node_is_alive(ctx, rt->node)) continue;
        if ((rt->fingers[0].active && rt->fingers[0].id == touch_id) ||
            (rt->fingers[1].active && rt->fingers[1].id == touch_id)) {
            return rt;
        }
    }
    return NULL;
}

static ig_canvas_rt_t *canvas_find_with_one_finger(ig_ctx_t *ctx) {
    for (ig_canvas_rt_t *rt = (ig_canvas_rt_t *)ctx->canvas_head; rt; rt = rt->next) {
        if (rt->viewport && ig_node_is_alive(ctx, rt->node) &&
            rt->fingers[0].active && !rt->fingers[1].active) {
            return rt;
        }
    }
    return NULL;
}

bool ig_canvas_viewport_touch_hook_(ig_ctx_t *ctx, ig_win_t win, uint8_t kind,
                                    int32_t touch_id, float x, float y, uint64_t time_ms) {
    (void)time_ms;
    if (!ctx || !ctx->canvas_head) return false;

    if (kind == IG_CANVAS_TOUCH_DOWN) {
        ig_canvas_rt_t *rt = canvas_find_with_one_finger(ctx);
        if (rt && rt->fingers[0].id != touch_id) {
            /* Second finger lands: initiate two-finger pan & pinch-zoom */
            rt->fingers[1].active = true;
            rt->fingers[1].id     = touch_id;
            rt->fingers[1].x      = x;
            rt->fingers[1].y      = y;
            rt->pinch_active      = true;
            rt->pinch_mid_x       = 0.5f * (rt->fingers[0].x + x);
            rt->pinch_mid_y       = 0.5f * (rt->fingers[0].y + y);
            float dx = x - rt->fingers[0].x;
            float dy = y - rt->fingers[0].y;
            rt->pinch_dist = sqrtf(dx * dx + dy * dy);
            /* Cancel single-touch scroll state so two-finger gesture owns the stream */
            ctx->touch_active       = false;
            ctx->touch_is_scrolling = false;
            ig_touch_cancel_momentum(ctx);
            return true;
        }
        ig_node_t hit = ig_hit_test(ctx, win, x, y, NULL);
        rt = canvas_find_by_node(ctx, hit);
        if (rt && rt->viewport && !rt->fingers[0].active) {
            rt->fingers[0].active = true;
            rt->fingers[0].id     = touch_id;
            rt->fingers[0].x      = x;
            rt->fingers[0].y      = y;
        }
        return false; /* Let single-finger tap/drag flow normally until 2nd finger arrives */
    }

    if (kind == IG_CANVAS_TOUCH_MOVE) {
        ig_canvas_rt_t *rt = canvas_find_active_touch(ctx, touch_id);
        if (!rt) return false;
        if (rt->fingers[0].active && rt->fingers[0].id == touch_id) {
            rt->fingers[0].x = x;
            rt->fingers[0].y = y;
        } else if (rt->fingers[1].active && rt->fingers[1].id == touch_id) {
            rt->fingers[1].x = x;
            rt->fingers[1].y = y;
        }
        if (!rt->pinch_active || !rt->fingers[0].active || !rt->fingers[1].active) {
            return false;
        }

        float mid_x = 0.5f * (rt->fingers[0].x + rt->fingers[1].x);
        float mid_y = 0.5f * (rt->fingers[0].y + rt->fingers[1].y);
        float fdx   = rt->fingers[1].x - rt->fingers[0].x;
        float fdy   = rt->fingers[1].y - rt->fingers[0].y;
        float dist  = sqrtf(fdx * fdx + fdy * fdy);

        bool changed = false;
        float pan_dx = mid_x - rt->pinch_mid_x;
        float pan_dy = mid_y - rt->pinch_mid_y;
        if (rt->viewport->pan_enabled && (fabsf(pan_dx) > 1e-4f || fabsf(pan_dy) > 1e-4f)) {
            ig_viewport_pan_by(rt->viewport, pan_dx, pan_dy);
            changed = true;
        }
        if (rt->viewport->zoom_enabled && rt->pinch_dist > 4.0f && dist > 4.0f) {
            float factor = dist / rt->pinch_dist;
            if (fabsf(factor - 1.0f) > 1e-4f) {
                ig_rect_t cr = ig_node_rect(ctx, rt->node);
                if (ig_viewport_zoom_at(rt->viewport, mid_x - cr.x, mid_y - cr.y, factor)) {
                    changed = true;
                }
            }
        }
        rt->pinch_mid_x = mid_x;
        rt->pinch_mid_y = mid_y;
        rt->pinch_dist  = dist;
        if (changed) {
            ig_node_mark_dirty(ctx, rt->node, IG_DIRTY_PAINT);
            ig_viewport_2d_notify(ctx, rt->viewport);
        }
        return true;
    }

    if (kind == IG_CANVAS_TOUCH_UP || kind == IG_CANVAS_TOUCH_CANCEL) {
        if (kind == IG_CANVAS_TOUCH_CANCEL && touch_id < 0) {
            bool any = false;
            for (ig_canvas_rt_t *rt = (ig_canvas_rt_t *)ctx->canvas_head; rt; rt = rt->next) {
                if (rt->pinch_active) any = true;
                rt->fingers[0].active = false;
                rt->fingers[1].active = false;
                rt->pinch_active      = false;
            }
            return any;
        }
        ig_canvas_rt_t *rt = canvas_find_active_touch(ctx, touch_id);
        if (!rt) return false;
        bool was_pinch = rt->pinch_active;
        if (rt->fingers[0].active && rt->fingers[0].id == touch_id) {
            rt->fingers[0] = rt->fingers[1];
            rt->fingers[1].active = false;
        } else if (rt->fingers[1].active && rt->fingers[1].id == touch_id) {
            rt->fingers[1].active = false;
        }
        rt->pinch_active = false;
        return was_pinch;
    }

    return false;
}
