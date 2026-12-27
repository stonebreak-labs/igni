#ifndef IGNI_WAYLAND_FIT_H
#define IGNI_WAYLAND_FIT_H

/* Native Content-Fit Layer-Shell & Popup Auto-Sizing (Igni v0.5.0 Item 21)
 * Included internally by src/backends/wayland/ig_wayland.c.
 * Uses side-effect-free ig_layout_measure_win_content() (zero fake ig_win_resize,
 * zero bp_sig/size_sig/on_layout thrash, zero scroll_y reset), stabilizes
 * compositor-clamped configures in 1 round, and synchronizes xdg_popup reposition
 * with xdg_popup.configure + xdg_surface.configure before presenting. */

typedef enum {
    IG_WL_FIT_UNCHANGED      = 0,
    IG_WL_FIT_RESIZED        = 1,
    IG_WL_FIT_WAIT_CONFIGURE = 2
} ig_wl_fit_status_t;

static const ig_wl_output_info_t *wl_fit_resolve_output(const ig_wl_backend_t *be,
                                                        const ig_wl_win_t *w) {
    if (!be || !w) return NULL;
    uint32_t target_global = w->target_output_global;
    if (target_global == 0u && w->is_popup && !ig_win_is_null(w->parent_handle)) {
        for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
            if (be->wins[i].active && ig_win_eq(be->wins[i].handle, w->parent_handle)) {
                target_global = be->wins[i].target_output_global;
                break;
            }
        }
    }
    if (target_global != 0u) {
        for (uint32_t i = 0u; i < IG_WL_MAX_OUTPUTS; i++) {
            if (be->outputs[i].active && be->outputs[i].global_name == target_global &&
                be->outputs[i].logical_w > 0 && be->outputs[i].logical_h > 0) {
                return &be->outputs[i];
            }
        }
    }
    for (uint32_t i = 0u; i < IG_WL_MAX_OUTPUTS; i++) {
        if (be->outputs[i].active && be->outputs[i].logical_w > 0 && be->outputs[i].logical_h > 0) {
            return &be->outputs[i];
        }
    }
    return NULL;
}

static void wl_fit_workarea_bounds(const ig_wl_backend_t *be, const ig_wl_win_t *w,
                                   uint32_t *out_cap_w, uint32_t *out_cap_h,
                                   uint32_t *out_floor_w, uint32_t *out_floor_h) {
    const ig_wl_output_info_t *oi = wl_fit_resolve_output(be, w);
    uint32_t base_w = (oi && oi->logical_w > 0) ? (uint32_t)oi->logical_w : 1920u;
    uint32_t base_h = (oi && oi->logical_h > 0) ? (uint32_t)oi->logical_h : 1080u;

    uint32_t margin_x = 0u;
    uint32_t margin_y = 0u;
    if (w->is_layer) {
        if (w->layer_margin_left   > 0) margin_x += (uint32_t)w->layer_margin_left;
        if (w->layer_margin_right  > 0) margin_x += (uint32_t)w->layer_margin_right;
        if (w->layer_margin_top    > 0) margin_y += (uint32_t)w->layer_margin_top;
        if (w->layer_margin_bottom > 0) margin_y += (uint32_t)w->layer_margin_bottom;
    }

    uint32_t avail_w = (base_w > margin_x) ? (base_w - margin_x) : 64u;
    uint32_t avail_h = (base_h > margin_y) ? (base_h - margin_y) : 64u;
    if (avail_w < 64u) avail_w = 64u;
    if (avail_h < 64u) avail_h = 64u;

    uint32_t cap_w = avail_w;
    uint32_t cap_h = avail_h;
    if (w->fit_max_w > 0u) {
        cap_w = (oi && oi->logical_w > 0)
              ? (w->fit_max_w < avail_w ? w->fit_max_w : avail_w)
              : w->fit_max_w;
    }
    if (w->fit_max_h > 0u) {
        cap_h = (oi && oi->logical_h > 0)
              ? (w->fit_max_h < avail_h ? w->fit_max_h : avail_h)
              : w->fit_max_h;
    }
    if (cap_w < 1u) cap_w = 1u;
    if (cap_h < 1u) cap_h = 1u;

    uint32_t floor_w = (w->fit_min_w > 0u) ? w->fit_min_w : 1u;
    uint32_t floor_h = (w->fit_min_h > 0u) ? w->fit_min_h : 1u;
    if (floor_w > cap_w) floor_w = cap_w;
    if (floor_h > cap_h) floor_h = cap_h;

    *out_cap_w   = cap_w;
    *out_cap_h   = cap_h;
    *out_floor_w = floor_w;
    *out_floor_h = floor_h;
}

static bool wl_fit_reposition_popup(ig_wl_backend_t *be, ig_wl_win_t *w,
                                    uint32_t target_w, uint32_t target_h) {
    if (!be || !w || !w->is_popup || be->headless) return false;
#ifdef XDG_POPUP_REPOSITION_SINCE_VERSION
    if (w->xdg_pop && be->xdg_base && be->xdg_base_ver >= XDG_POPUP_REPOSITION_SINCE_VERSION) {
        struct xdg_positioner *pos = xdg_wm_base_create_positioner(be->xdg_base);
        if (pos) {
            xdg_positioner_set_size(pos, (int32_t)target_w, (int32_t)target_h);
            int32_t aw = (int32_t)lroundf(w->popup_anchor.w); if (aw < 1) aw = 1;
            int32_t ah = (int32_t)lroundf(w->popup_anchor.h); if (ah < 1) ah = 1;
            xdg_positioner_set_anchor_rect(pos, (int32_t)lroundf(w->popup_anchor.x),
                                           (int32_t)lroundf(w->popup_anchor.y), aw, ah);
            xdg_positioner_set_anchor(pos, XDG_POSITIONER_ANCHOR_BOTTOM_LEFT);
            xdg_positioner_set_gravity(pos, XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT);
            xdg_positioner_set_offset(pos, 0, 6);
            xdg_positioner_set_constraint_adjustment(pos,
                XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_X |
                XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_Y |
                XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_X |
                XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_Y);
            xdg_popup_reposition(w->xdg_pop, pos, ++w->popup_reposition_token);
            xdg_positioner_destroy(pos);
            return true;
        }
    }
#endif
    return false;
}

static uint32_t wl_fit_clamp_extent(float nat, uint32_t floor_v, uint32_t cap_v) {
    uint32_t v = (nat > 0.5f) ? (uint32_t)ceilf(nat) : floor_v;
    if (v < floor_v) v = floor_v;
    if (v > cap_v)   v = cap_v;
    return v;
}

static ig_wl_fit_status_t wl_fit_apply_before_render(ig_wl_backend_t *be, ig_wl_win_t *w, bool force) {
    if (!be || !be->ctx || !w || !w->active || !w->configured) return IG_WL_FIT_UNCHANGED;
    if (!w->fit_content_w && !w->fit_content_h) return IG_WL_FIT_UNCHANGED;
    if (!w->is_layer && !w->is_popup) return IG_WL_FIT_UNCHANGED;
    if (w->popup_reposition_pending) return IG_WL_FIT_WAIT_CONFIGURE;

    ig_node_t root = ig_win_root(be->ctx, w->handle);
    if (ig_node_is_null(root)) return IG_WL_FIT_UNCHANGED;

    uint8_t dirty = ig_node_dirty_mask(be->ctx, root);
    if (!w->fit_dirty && !force && (dirty & (IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE)) == 0u) {
        return IG_WL_FIT_UNCHANGED;
    }

    bool stretch_x = w->is_layer &&
                     ((w->layer_anchor & (IG_WL_ANCHOR_LEFT | IG_WL_ANCHOR_RIGHT)) ==
                      (IG_WL_ANCHOR_LEFT | IG_WL_ANCHOR_RIGHT));
    bool stretch_y = w->is_layer &&
                     ((w->layer_anchor & (IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_BOTTOM)) ==
                      (IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_BOTTOM));
    bool do_fit_w = w->fit_content_w && !stretch_x;
    bool do_fit_h = w->fit_content_h && !stretch_y;
    if (!do_fit_w && !do_fit_h) {
        w->fit_dirty = false;
        return IG_WL_FIT_UNCHANGED;
    }

    uint32_t cap_w = 1920u, cap_h = 1080u, floor_w = 1u, floor_h = 1u;
    wl_fit_workarea_bounds(be, w, &cap_w, &cap_h, &floor_w, &floor_h);

    float dpi = ig_win_dpi_scale(be->ctx, w->handle);
    if (dpi < 0.25f) dpi = w->dpi_scale > 0.25f ? w->dpi_scale : 1.0f;
    float prev_w = w->logical_w > 1.0f ? w->logical_w : 1.0f;
    float prev_h = w->logical_h > 1.0f ? w->logical_h : 1.0f;
    uint32_t prev_iw = (uint32_t)lroundf(prev_w); if (prev_iw < 1u) prev_iw = 1u;
    uint32_t prev_ih = (uint32_t)lroundf(prev_h); if (prev_ih < 1u) prev_ih = 1u;

    /* 1. Side-effect-free natural content measurement (zero fake ig_win_resize!) */
    uint32_t target_w = prev_iw;
    uint32_t target_h = prev_ih;
    if (do_fit_w && be->measure_win_content_fn) {
        float nat_w = 0.0f;
        be->measure_win_content_fn(be->ctx, w->handle, (float)cap_w, (float)cap_h,
                                   true, false, &nat_w, NULL);
        uint32_t want_w = wl_fit_clamp_extent(nat_w, floor_w, cap_w);
        if (w->fit_clamp_w > 0u) {
            if (want_w < w->fit_clamp_w) w->fit_clamp_w = 0u;
            else want_w = w->fit_clamp_w;
        }
        target_w = want_w;
    }
    if (do_fit_h && be->measure_win_content_fn) {
        float nat_h = 0.0f;
        be->measure_win_content_fn(be->ctx, w->handle, (float)target_w, (float)cap_h,
                                   false, true, NULL, &nat_h);
        uint32_t want_h = wl_fit_clamp_extent(nat_h, floor_h, cap_h);
        if (w->fit_clamp_h > 0u) {
            if (want_h < w->fit_clamp_h) w->fit_clamp_h = 0u;
            else want_h = w->fit_clamp_h;
        }
        target_h = want_h;
        if (be->set_win_edge_scroll_fn) {
            bool overflow_y = (nat_h > (float)target_h + 0.5f);
            be->set_win_edge_scroll_fn(be->ctx, w->handle, overflow_y);
        }
    }

    w->fit_dirty = false;
    if (target_w == prev_iw && target_h == prev_ih) return IG_WL_FIT_UNCHANGED;

    /* 2. For xdg_popup v3+, request reposition and wait for xdg_popup.configure + xdg_surface.configure */
    if (w->is_popup && wl_fit_reposition_popup(be, w, target_w, target_h)) {
        w->popup_reposition_pending = true;
        w->popup_pending_w          = target_w;
        w->popup_pending_h          = target_h;
        if (do_fit_w) { w->fit_last_req_w = target_w; w->fit_req_pending_w = true; }
        if (do_fit_h) { w->fit_last_req_h = target_h; w->fit_req_pending_h = true; }
        if (be->dpy) (void)wl_display_flush(be->dpy);
        return IG_WL_FIT_WAIT_CONFIGURE;
    }

    /* 3. Layer-shell (or headless/legacy popup): commit new logical dimensions asynchronously */
    w->logical_w    = (float)target_w;
    w->logical_h    = (float)target_h;
    w->needs_resize = true;
    ig_win_resize(be->ctx, w->handle, w->logical_w, w->logical_h, dpi);
    if (do_fit_w) { w->fit_last_req_w = target_w; w->fit_req_pending_w = true; }
    if (do_fit_h) { w->fit_last_req_h = target_h; w->fit_req_pending_h = true; }
    if (w->is_layer) {
        uint32_t req_w = stretch_x ? 0u : target_w;
        uint32_t req_h = stretch_y ? 0u : target_h;
        w->layer_req_w = req_w;
        w->layer_req_h = req_h;
        if (w->layer_surf && be->layer_ops && be->layer_ops->on_set_size) {
            be->layer_ops->on_set_size(w, req_w, req_h);
        }
    } else if (w->is_popup && w->xdg_surf) {
        xdg_surface_set_window_geometry(w->xdg_surf, 0, 0, (int32_t)target_w, (int32_t)target_h);
    }
    if (w->viewport) {
        wp_viewport_set_destination(w->viewport, (int32_t)target_w, (int32_t)target_h);
    }
    return IG_WL_FIT_RESIZED;
}

bool ig_wl_win_set_fit_content(ig_wl_backend_t *be, ig_win_t win,
                               bool fit_w, bool fit_h,
                               uint32_t max_w, uint32_t max_h) {
    ig_wl_win_t *w = find_win_by_handle(be, win);
    if (!w || !w->active || (!w->is_layer && !w->is_popup)) return false;
    w->fit_content_w     = fit_w;
    w->fit_content_h     = fit_h;
    w->fit_max_w         = max_w;
    w->fit_max_h         = max_h;
    w->fit_clamp_w       = 0u;
    w->fit_clamp_h       = 0u;
    w->fit_req_pending_w = false;
    w->fit_req_pending_h = false;
    w->fit_dirty         = (fit_w || fit_h);
    if (w->fit_dirty) {
        be->measure_win_content_fn = ig_layout_measure_win_content;
        be->set_win_edge_scroll_fn = ig_layout_set_win_edge_scroll;
    }
    if (w->fit_dirty && be->ctx) {
        ig_node_t root = ig_win_root(be->ctx, win);
        if (!ig_node_is_null(root)) {
            ig_node_mark_dirty(be->ctx, root, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
        }
        wl_wake(be);
    }
    return true;
}

#endif /* IGNI_WAYLAND_FIT_H */
