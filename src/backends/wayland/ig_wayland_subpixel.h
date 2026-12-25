#ifndef IG_WAYLAND_SUBPIXEL_H
#define IG_WAYLAND_SUBPIXEL_H

/* ==================== Per-Output & Per-Window Automatic Subpixel Resolution ==================== */

static bool wl_str_icontains(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0u;
        while (i < nlen && p[i] != '\0') {
            char a = p[i];
            char b = needle[i];
            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
            if (a != b) break;
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

uint8_t ig_wl_output_resolve_subpixel(const ig_wl_output_info_t *o) {
    if (!o || !o->active) return 0u;
    if (o->subpixel == WL_OUTPUT_SUBPIXEL_NONE ||
        o->subpixel == WL_OUTPUT_SUBPIXEL_UNKNOWN) {
        return 0u;
    }
    if (wl_str_icontains(o->description, "OLED")) {
        return 0u;
    }
    if (o->phys_width_mm > 0 && o->width > 0) {
        float ppi = (float)o->width / ((float)o->phys_width_mm / 25.4f);
        if (ppi >= 175.0f) return 0u;
    }
    bool normal_x = (o->transform == WL_OUTPUT_TRANSFORM_NORMAL ||
                     o->transform == WL_OUTPUT_TRANSFORM_FLIPPED_180);
    bool mirror_x = (o->transform == WL_OUTPUT_TRANSFORM_180 ||
                     o->transform == WL_OUTPUT_TRANSFORM_FLIPPED);
    if (!normal_x && !mirror_x) {
        /* 90 / 270 / FLIPPED_90 / FLIPPED_270 turn horizontal stripes vertical */
        return 0u;
    }
    if (o->subpixel == WL_OUTPUT_SUBPIXEL_HORIZONTAL_RGB) {
        return normal_x ? 1u : 2u;
    }
    if (o->subpixel == WL_OUTPUT_SUBPIXEL_HORIZONTAL_BGR) {
        return normal_x ? 2u : 1u;
    }
    return 0u;
}

uint8_t ig_wl_win_resolve_subpixel(const ig_wl_backend_t *be, const ig_wl_win_t *w) {
    if (!be || !w || !w->active || w->transparent) return 0u;

    if (w->entered_output_mask != 0u) {
        uint8_t agreed = 0u;
        bool saw_any = false;
        for (uint32_t i = 0u; i < IG_WL_MAX_OUTPUTS; i++) {
            if ((w->entered_output_mask & (1u << i)) == 0u) continue;
            if (!be->outputs[i].active) continue;
            saw_any = true;
            uint8_t m = ig_wl_output_resolve_subpixel(&be->outputs[i]);
            if (m == 0u) return 0u;
            if (agreed == 0u) agreed = m;
            else if (agreed != m) return 0u;
        }
        return saw_any ? agreed : 0u;
    }

    uint32_t active_cnt = 0u;
    const ig_wl_output_info_t *sole = NULL;
    for (uint32_t i = 0u; i < IG_WL_MAX_OUTPUTS; i++) {
        if (be->outputs[i].active) {
            active_cnt++;
            sole = &be->outputs[i];
        }
    }
    if (active_cnt == 1u && sole) {
        return ig_wl_output_resolve_subpixel(sole);
    }
    return 0u;
}

static void wl_win_sync_output_subpixel(ig_wl_backend_t *be, ig_wl_win_t *w) {
    if (!be || !w || !w->active) return;
    uint8_t next = ig_wl_win_resolve_subpixel(be, w);
    if (w->vk_surf.output_subpixel != next) {
        w->vk_surf.output_subpixel = next;
        if (be->ctx && !ig_win_is_null(w->handle) && ig_win_is_alive(be->ctx, w->handle)) {
            ig_node_t root = ig_win_root(be->ctx, w->handle);
            if (!ig_node_is_null(root)) {
                ig_node_mark_dirty(be->ctx, root, (uint8_t)IG_DIRTY_PAINT);
            }
        }
    }
}

static void wl_sync_all_win_subpixel(ig_wl_backend_t *be) {
    if (!be) return;
    for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
        if (be->wins[i].active) {
            wl_win_sync_output_subpixel(be, &be->wins[i]);
        }
    }
}

static void wl_surf_enter(void *data, struct wl_surface *surf, struct wl_output *output) {
    (void)surf;
    ig_wl_win_t *w = (ig_wl_win_t *)data;
    if (!w || !w->active || !w->be || !output) return;
    ig_wl_backend_t *be = w->be;
    for (uint32_t i = 0u; i < IG_WL_MAX_OUTPUTS; i++) {
        if (be->outputs[i].active && be->outputs[i].wl_out == output) {
            w->entered_output_mask |= (1u << i);
            wl_win_sync_output_subpixel(be, w);
            break;
        }
    }
}

static void wl_surf_leave(void *data, struct wl_surface *surf, struct wl_output *output) {
    (void)surf;
    ig_wl_win_t *w = (ig_wl_win_t *)data;
    if (!w || !w->active || !w->be || !output) return;
    ig_wl_backend_t *be = w->be;
    for (uint32_t i = 0u; i < IG_WL_MAX_OUTPUTS; i++) {
        if (be->outputs[i].active && be->outputs[i].wl_out == output) {
            w->entered_output_mask &= ~(1u << i);
            wl_win_sync_output_subpixel(be, w);
            break;
        }
    }
}

#ifdef WL_SURFACE_PREFERRED_BUFFER_SCALE_SINCE_VERSION
static void wl_surf_pref_scale(void *data, struct wl_surface *surf, int32_t factor) {
    (void)data; (void)surf; (void)factor;
}

static void wl_surf_pref_transform(void *data, struct wl_surface *surf, uint32_t transform) {
    (void)data; (void)surf; (void)transform;
}
#endif

static const struct wl_surface_listener k_wl_surf_l = {
    .enter = wl_surf_enter,
    .leave = wl_surf_leave,
#ifdef WL_SURFACE_PREFERRED_BUFFER_SCALE_SINCE_VERSION
    .preferred_buffer_scale     = wl_surf_pref_scale,
    .preferred_buffer_transform = wl_surf_pref_transform,
#endif
};

#endif /* IG_WAYLAND_SUBPIXEL_H */
