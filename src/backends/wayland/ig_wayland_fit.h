#ifndef IGNI_WAYLAND_FIT_H
#define IGNI_WAYLAND_FIT_H

/* Native Content-Fit Layer-Shell & Popup Auto-Sizing (Igni v0.5.0 Item 21)
 * Included internally by src/backends/wayland/ig_wayland.c.
 * Zero synchronous wl_display_roundtrip() blocks; zero auto_gutter oscillation. */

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

static bool wl_fit_len_is_fixed(ig_len_t len) {
    return len.unit == IG_LEN_PX || len.unit == IG_LEN_REM;
}

static float wl_fit_measure_axis(const ig_ctx_t *ctx, ig_node_t node, float rem_px,
                                 bool is_root, bool horiz, uint32_t depth) {
    if (!ig_node_is_alive(ctx, node) || !ig_node_is_visible(ctx, node)) return 0.0f;
    const ig_layout_in_t  *li = ig_node_get_layout(ctx, node);
    const ig_layout_out_t *lo = ig_node_get_rect_out(ctx, node);
    if (!li || !lo || li->display == IG_DISPLAY_NONE) return 0.0f;
    if (depth >= 64u) return horiz ? lo->rect.w : lo->rect.h;

    ig_len_t axis_len = horiz ? li->width : li->height;
    ig_len_t min_len  = horiz ? li->min_w : li->min_h;
    ig_len_t max_len  = horiz ? li->max_w : li->max_h;
    bool     scroll_a = horiz ? li->scroll_x : li->scroll_y;

    ig_node_t first = ig_node_first_child(ctx, node);
    if (ig_node_is_null(first)) {
        if (!is_root && (axis_len.unit == IG_LEN_GROW || li->flex_grow > 0.0f)) {
            if (wl_fit_len_is_fixed(min_len)) {
                return ig_len_resolve(min_len, 0.0f, rem_px, 0.0f);
            }
            if (ig_node_kind(ctx, node) == IG_NODE_TEXT && lo->measure_valid) {
                return horiz ? lo->cache_out_w : lo->cache_out_h;
            }
            return 0.0f;
        }
        if (ig_node_kind(ctx, node) == IG_NODE_TEXT && axis_len.unit == IG_LEN_AUTO && lo->measure_valid) {
            return horiz ? lo->cache_out_w : lo->cache_out_h;
        }
        return horiz ? lo->rect.w : lo->rect.h;
    }

    if (!is_root && wl_fit_len_is_fixed(axis_len) && !scroll_a) {
        return horiz ? lo->rect.w : lo->rect.h;
    }

    float pt = ig_len_resolve(li->pad.top,    lo->rect.h, rem_px, 0.0f);
    float pb = ig_len_resolve(li->pad.bottom, lo->rect.h, rem_px, 0.0f);
    float pl = ig_len_resolve(li->pad.left,   lo->rect.w, rem_px, 0.0f);
    float pr = ig_len_resolve(li->pad.right,  lo->rect.w, rem_px, 0.0f);

    float nat = 0.0f;
    if (li->display == IG_DISPLAY_GRID) {
        nat = horiz ? lo->content_w : lo->content_h;
    } else {
        bool is_row = (li->dir == IG_DIR_ROW || li->dir == IG_DIR_ROW_REV);
        if (is_row && li->wrap) {
            nat = horiz ? lo->content_w : lo->content_h;
        } else {
            bool  same_axis = (horiz == is_row);
            float gap = same_axis
                      ? ig_len_resolve(horiz ? li->gap_x : li->gap_y,
                                       horiz ? lo->rect.w : lo->rect.h, rem_px, 0.0f)
                      : 0.0f;
            float acc = 0.0f;
            uint32_t vis_count = 0u;
            for (ig_node_t c = first; !ig_node_is_null(c); c = ig_node_next_sibling(ctx, c)) {
                if (!ig_node_is_alive(ctx, c) || !ig_node_is_visible(ctx, c)) continue;
                const ig_layout_in_t *cli = ig_node_get_layout(ctx, c);
                if (!cli || cli->display == IG_DISPLAY_NONE) continue;
                if (cli->pos != IG_POS_RELATIVE && cli->pos != IG_POS_STICKY) continue;
                float c_ext = wl_fit_measure_axis(ctx, c, rem_px, false, horiz, depth + 1u);
                float m0 = ig_len_resolve(horiz ? cli->margin.left : cli->margin.top,
                                          horiz ? lo->rect.w : lo->rect.h, rem_px, 0.0f);
                float m1 = ig_len_resolve(horiz ? cli->margin.right : cli->margin.bottom,
                                          horiz ? lo->rect.w : lo->rect.h, rem_px, 0.0f);
                float c_total = c_ext + m0 + m1;
                if (same_axis) {
                    if (vis_count > 0u) acc += gap;
                    acc += c_total;
                } else if (c_total > acc) {
                    acc = c_total;
                }
                vis_count++;
            }
            nat = acc + (horiz ? (pl + pr) : (pt + pb));
            if (horiz && li->scroll_y && lo->gutter_r > 0.25f) {
                nat += lo->gutter_r;
            }
        }
    }

    if (!is_root) {
        if (wl_fit_len_is_fixed(min_len)) {
            float mn = ig_len_resolve(min_len, 0.0f, rem_px, 0.0f);
            if (nat < mn) nat = mn;
        }
        if (wl_fit_len_is_fixed(max_len)) {
            float mx = ig_len_resolve(max_len, 0.0f, rem_px, 0.0f);
            if (mx > 0.0f && nat > mx) nat = mx;
        }
    }
    return nat;
}

static void wl_fit_reposition_popup(ig_wl_backend_t *be, ig_wl_win_t *w,
                                    uint32_t target_w, uint32_t target_h) {
    if (!be || !w || !w->is_popup || be->headless) return;
    if (w->xdg_surf) {
        xdg_surface_set_window_geometry(w->xdg_surf, 0, 0, (int32_t)target_w, (int32_t)target_h);
    }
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
        }
    }
#endif
}

static void wl_fit_solve_at(ig_ctx_t *ctx, ig_win_t win, float w, float h, float dpi) {
    float cur_w = 0.0f, cur_h = 0.0f;
    ig_win_size(ctx, win, &cur_w, &cur_h);
    if (fabsf(cur_w - w) > 0.25f || fabsf(cur_h - h) > 0.25f) {
        ig_win_resize(ctx, win, w, h, dpi);
    }
    ig_frame_begin(ctx);
    ig_layout_solve(ctx, win);
    ig_frame_end(ctx);
}

static uint32_t wl_fit_clamp_extent(float nat, uint32_t floor_v, uint32_t cap_v) {
    uint32_t v = (nat > 0.5f) ? (uint32_t)ceilf(nat) : floor_v;
    if (v < floor_v) v = floor_v;
    if (v > cap_v)   v = cap_v;
    return v;
}

static bool wl_fit_apply_before_render(ig_wl_backend_t *be, ig_wl_win_t *w, bool force) {
    if (!be || !be->ctx || !w || !w->active || !w->configured) return false;
    if (!w->fit_content_w && !w->fit_content_h) return false;
    if (!w->is_layer && !w->is_popup) return false;

    ig_node_t root = ig_win_root(be->ctx, w->handle);
    if (ig_node_is_null(root)) return false;

    uint8_t dirty = ig_node_dirty_mask(be->ctx, root);
    if (!w->fit_dirty && !force && (dirty & (IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE)) == 0u) {
        return false;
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
        return false;
    }

    uint32_t cap_w = 1920u, cap_h = 1080u, floor_w = 1u, floor_h = 1u;
    wl_fit_workarea_bounds(be, w, &cap_w, &cap_h, &floor_w, &floor_h);

    float dpi = ig_win_dpi_scale(be->ctx, w->handle);
    if (dpi < 0.25f) dpi = w->dpi_scale > 0.25f ? w->dpi_scale : 1.0f;
    float prev_w = w->logical_w > 1.0f ? w->logical_w : 1.0f;
    float prev_h = w->logical_h > 1.0f ? w->logical_h : 1.0f;
    uint32_t prev_iw = (uint32_t)lroundf(prev_w); if (prev_iw < 1u) prev_iw = 1u;
    uint32_t prev_ih = (uint32_t)lroundf(prev_h); if (prev_ih < 1u) prev_ih = 1u;

    /* 1. Probe unconstrained natural content extent against workarea cap */
    float probe_w = do_fit_w ? (float)cap_w : prev_w;
    float probe_h = do_fit_h ? (float)cap_h : prev_h;
    wl_fit_solve_at(be->ctx, w->handle, probe_w, probe_h, dpi);

    float rem_px = ig_ctx_tokens(be->ctx)->rem_px;
    if (rem_px < 1.0f) rem_px = 14.0f;

    uint32_t target_w = prev_iw;
    uint32_t target_h = prev_ih;
    if (do_fit_w) {
        float nat_w = wl_fit_measure_axis(be->ctx, root, rem_px, true, true, 0u);
        target_w = wl_fit_clamp_extent(nat_w, floor_w, cap_w);
    }
    if (do_fit_h) {
        if (do_fit_w && fabsf((float)target_w - probe_w) > 0.25f) {
            wl_fit_solve_at(be->ctx, w->handle, (float)target_w, probe_h, dpi);
        }
        float nat_h = wl_fit_measure_axis(be->ctx, root, rem_px, true, false, 0u);
        target_h = wl_fit_clamp_extent(nat_h, floor_h, cap_h);
    }

    /* 2. Final solve at target size + Anti-Oscillation Guard for auto_gutter wrap transitions */
    wl_fit_solve_at(be->ctx, w->handle, (float)target_w, (float)target_h, dpi);
    bool bumped = false;
    if (do_fit_h && target_h < cap_h) {
        float post_h = wl_fit_measure_axis(be->ctx, root, rem_px, true, false, 0u);
        uint32_t next_h = wl_fit_clamp_extent(post_h, floor_h, cap_h);
        if (next_h > target_h) { target_h = next_h; bumped = true; }
    }
    if (do_fit_w && target_w < cap_w) {
        float post_w = wl_fit_measure_axis(be->ctx, root, rem_px, true, true, 0u);
        uint32_t next_w = wl_fit_clamp_extent(post_w, floor_w, cap_w);
        if (next_w > target_w) { target_w = next_w; bumped = true; }
    }
    if (bumped) {
        wl_fit_solve_at(be->ctx, w->handle, (float)target_w, (float)target_h, dpi);
    }

    w->fit_dirty = false;
    if (target_w == prev_iw && target_h == prev_ih) return false;

    /* 3. Commit new logical dimensions asynchronously (zero wl_display_roundtrip!) */
    w->logical_w    = (float)target_w;
    w->logical_h    = (float)target_h;
    w->needs_resize = true;
    if (w->is_layer) {
        uint32_t req_w = stretch_x ? 0u : target_w;
        uint32_t req_h = stretch_y ? 0u : target_h;
        w->layer_req_w = req_w;
        w->layer_req_h = req_h;
        if (w->layer_surf) {
            zwlr_layer_surface_v1_set_size(w->layer_surf, req_w, req_h);
        }
    } else if (w->is_popup) {
        wl_fit_reposition_popup(be, w, target_w, target_h);
    }
    if (w->viewport) {
        wp_viewport_set_destination(w->viewport, (int32_t)target_w, (int32_t)target_h);
    }
    return true;
}

bool ig_wl_win_set_fit_content(ig_wl_backend_t *be, ig_win_t win,
                               bool fit_w, bool fit_h,
                               uint32_t max_w, uint32_t max_h) {
    ig_wl_win_t *w = find_win_by_handle(be, win);
    if (!w || !w->active || (!w->is_layer && !w->is_popup)) return false;
    w->fit_content_w = fit_w;
    w->fit_content_h = fit_h;
    w->fit_max_w     = max_w;
    w->fit_max_h     = max_h;
    w->fit_dirty     = (fit_w || fit_h);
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
