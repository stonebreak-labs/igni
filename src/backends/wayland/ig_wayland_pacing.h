#ifndef IGNI_WAYLAND_PACING_H
#define IGNI_WAYLAND_PACING_H

/* Vblank-Locked Display-Rate Animation & Shader Pacing (Igni v0.5.0 Item 20)
 * Included internally by src/backends/wayland/ig_wayland.c.
 * Designates ONE active mapped pacing window for the global vblank step clock,
 * coalesces mid-vblank wakeups without redundant submits or clean-sibling commits,
 * starts idle-to-active motion cleanly at t=0, and sleeps at 0% idle CPU. */

#define IG_WL_OCCLUSION_MS 100u

static void wl_frame_done(void *data, struct wl_callback *cb, uint32_t time_ms) {
    ig_wl_win_t *w = (ig_wl_win_t *)data;
    if (w && w->frame_cb == cb) {
        w->frame_cb          = NULL;
        w->frame_cb_armed_ms = 0u;
        if (w->be && ig_win_eq(w->be->pacing_win, w->handle)) {
            w->be->frame_cb_fired    = true;
            w->be->frame_cb_time_ms  = time_ms;
            w->be->frame_cb_has_time = true;
        }
    }
    wl_callback_destroy(cb);
}

static const struct wl_callback_listener k_frame_cb_listener = {
    .done = wl_frame_done,
};

static void arm_core_timerfd(ig_wl_backend_t *be, uint64_t now_ms) {
    if (!be || be->timer_fd < 0) return;
    uint64_t next = ig_timers_next_wake_ms(be->ctx);
    struct itimerspec its;
    memset(&its, 0, sizeof(its));
    if (next != UINT64_MAX) {
        uint64_t delay_ms = (next > now_ms) ? (next - now_ms) : 1u;
        its.it_value.tv_sec  = (time_t)(delay_ms / 1000u);
        its.it_value.tv_nsec = (long)((delay_ms % 1000u) * 1000000u);
    }
    (void)timerfd_settime(be->timer_fd, 0, &its, NULL);
}

static bool wl_win_is_dirty_for_render(const ig_wl_backend_t *be, const ig_wl_win_t *w, bool first_frame) {
    if (!be || !be->ctx || !w || !w->active || !w->configured) return false;
    if (w->popup_reposition_pending) return false;
    if (first_frame || w->needs_resize || w->fit_dirty) return true;
    ig_node_t root = ig_win_root(be->ctx, w->handle);
    if (ig_node_is_null(root)) return false;
    uint8_t d = ig_node_dirty_mask(be->ctx, root);
    return (d & (IG_DIRTY_PAINT | IG_DIRTY_PAINT_SUBTREE | IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE)) != 0u;
}

static bool wl_win_can_pace(const ig_wl_backend_t *be, const ig_wl_win_t *w, bool first_frame) {
    if (!w || !w->active || !w->configured || !w->wl_surf) return false;
    if (w->popup_reposition_pending) return false;
    if (w->is_lock && !w->vk_surf.headless && w->vk_surf.swapchain == VK_NULL_HANDLE) {
        return wl_win_is_dirty_for_render(be, w, first_frame);
    }
    return true;
}

static ig_wl_win_t *wl_pick_pacing_win(ig_wl_backend_t *be, bool first_frame) {
    ig_wl_win_t *cur = !ig_win_is_null(be->pacing_win) ? find_win_by_handle(be, be->pacing_win) : NULL;
    if (cur && !wl_win_can_pace(be, cur, first_frame)) cur = NULL;
    if (cur && cur->frame_cb) return cur;
    if (cur && wl_win_is_dirty_for_render(be, cur, first_frame)) return cur;

    /* Prefer a dirty paceable window so clean sibling windows never commit spuriously */
    for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
        ig_wl_win_t *w = &be->wins[i];
        if (!wl_win_can_pace(be, w, first_frame)) continue;
        if (wl_win_is_dirty_for_render(be, w, first_frame)) {
            if (cur && cur != w && cur->target_output_global != w->target_output_global) {
                be->has_last_vblank_cb_ms = false;
            }
            be->pacing_win = w->handle;
            return w;
        }
    }
    if (cur) return cur;
    for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
        ig_wl_win_t *w = &be->wins[i];
        if (wl_win_can_pace(be, w, first_frame)) {
            be->pacing_win = w->handle;
            be->has_last_vblank_cb_ms = false;
            return w;
        }
    }
    be->pacing_win = IG_WIN_NULL;
    return NULL;
}

static double wl_pacing_compute_dt(ig_wl_backend_t *be, bool from_vblank,
                                   bool was_idle, double now_f64) {
    if (was_idle) {
        /* Idle-to-active resume: start newly triggered motion at t=0 without a 100ms snap */
        be->last_step_ms_f64 = now_f64;
        if (from_vblank && be->frame_cb_has_time && be->frame_cb_time_ms != 0u) {
            be->last_vblank_cb_ms     = be->frame_cb_time_ms;
            be->has_last_vblank_cb_ms = true;
        } else {
            be->has_last_vblank_cb_ms = false;
        }
        if (!be->vblank_clock_inited) {
            be->vblank_clock_ms     = now_f64;
            be->vblank_clock_inited = true;
        }
        return 0.0;
    }

    double dt_sec = 1.0 / 60.0;
    double mono_ms = (be->last_step_ms_f64 > 0.0) ? (now_f64 - be->last_step_ms_f64) : 0.0;
    if (from_vblank && be->frame_cb_has_time) {
        uint32_t cb_ms = be->frame_cb_time_ms;
        if (cb_ms != 0u && be->has_last_vblank_cb_ms) {
            uint32_t delta_ms = cb_ms - be->last_vblank_cb_ms;
            if (delta_ms >= 1u && delta_ms <= 1000u) {
                /* Wayland wl_callback.done(time_ms) is integer-ms quantized (oscillating 2ms/3ms
                 * at 360Hz). Prefer sub-microsecond monotonic elapsed time whenever it agrees
                 * with the vblank timestamp within quantization + wakeup tolerance; otherwise
                 * honor simulated compositor timestamps (e.g. deterministic mock-clock tests). */
                if (mono_ms > 0.0 && fabs(mono_ms - (double)delta_ms) <= 2.0) {
                    dt_sec = mono_ms * 0.001;
                } else {
                    dt_sec = (double)delta_ms * 0.001;
                }
            } else if (delta_ms > 1000u) {
                dt_sec = 0.100;
            } else if (mono_ms > 0.0) {
                dt_sec = mono_ms * 0.001;
            }
        } else if (mono_ms > 0.0) {
            dt_sec = mono_ms * 0.001;
        }
        if (cb_ms != 0u) {
            be->last_vblank_cb_ms     = cb_ms;
            be->has_last_vblank_cb_ms = true;
        } else {
            be->has_last_vblank_cb_ms = false;
        }
    } else if (mono_ms > 0.0) {
        dt_sec = mono_ms * 0.001;
    }

    if (dt_sec < 0.001) dt_sec = 0.001;
    if (dt_sec > 0.100) dt_sec = 0.100;
    be->last_step_ms_f64 = now_f64;

    if (!be->vblank_clock_inited) {
        be->vblank_clock_ms     = now_f64;
        be->vblank_clock_inited = true;
    } else {
        be->vblank_clock_ms += dt_sec * 1000.0;
    }
    return dt_sec;
}

static void wl_pacing_arm_frame_cb(ig_wl_win_t *w, uint64_t now_ms) {
    if (!w || !w->active || !w->wl_surf || !w->configured || w->frame_cb) return;
    w->frame_cb = wl_surface_frame(w->wl_surf);
    if (w->frame_cb) {
        w->frame_cb_armed_ms = now_ms;
        wl_callback_add_listener(w->frame_cb, &k_frame_cb_listener, w);
    }
}

static void wl_pacing_cancel_all_cbs(ig_wl_backend_t *be) {
    for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
        if (be->wins[i].active && be->wins[i].frame_cb) {
            wl_callback_destroy(be->wins[i].frame_cb);
            be->wins[i].frame_cb          = NULL;
            be->wins[i].frame_cb_armed_ms = 0u;
        }
    }
}

static bool wl_pacing_handle_closes(ig_wl_backend_t *be, ig_win_t primary_win, bool has_primary) {
    for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
        if (!be->wins[i].active || !be->wins[i].close_requested) continue;
        ig_win_t h = be->wins[i].handle;
        void (*on_closed)(ig_wl_backend_t *, ig_win_t, void *) = be->wins[i].on_layer_closed;
        void *on_closed_ud = be->wins[i].on_layer_closed_ud;
        be->wins[i].close_requested = false;
        if (on_closed) on_closed(be, h, on_closed_ud);
        if (has_primary && ig_win_eq(h, primary_win)) {
            be->running = false;
            return false;
        }
        if (ig_win_is_alive(be->ctx, h)) ig_win_destroy(be->ctx, h);
    }
    return be->running;
}

typedef struct {
    bool     want_continuous;
    bool     any_needs_resize;
    bool     any_inflight_cb;
    bool     any_dirty_inflight;
    uint64_t oldest_cb_age_ms;
} wl_pacing_step_out_t;

/* ==================== Live Mid-Session GPU Hot-Swap ==================== */

uint32_t ig_wl_backend_gpu_hotswap_count(const ig_wl_backend_t *be) {
    return be ? be->gpu_hotswap_count : 0u;
}

static bool wl_hotswap_migrate_core(ig_wl_backend_t *be, bool by_drm,
                                    int64_t drm_major, int64_t drm_minor,
                                    uint32_t phys_idx, bool *out_rebuilt) {
    if (out_rebuilt) *out_rebuilt = false;
    if (!be || be->vk.device == VK_NULL_HANDLE) return false;
    if (by_drm) {
        if (ig_vk_matches_drm_dev(&be->vk, drm_major, drm_minor)) return false;
        if (!ig_vk_can_migrate_to_drm_dev(&be->vk, drm_major, drm_minor)) return false;
    } else {
        if (phys_idx >= ig_vk_phys_device_count(&be->vk)) return false;
    }

    bool recreate_inst = by_drm && ig_vk_drm_needs_instance_recreate(&be->vk, drm_major, drm_minor);
    bool keep_vk_surf  = !recreate_inst;

    vkDeviceWaitIdle(be->vk.device);
    if (out_rebuilt) *out_rebuilt = true;

    bool had_surf[IG_WL_MAX_WINDOWS];
    memset(had_surf, 0, sizeof(had_surf));
    for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
        ig_wl_win_t *w = &be->wins[i];
        if (!w->active) continue;
        if (w->vk_surf.headless || w->vk_surf.surface != VK_NULL_HANDLE) {
            had_surf[i] = true;
            ig_vk_surf_release_device_resources(&be->vk, &w->vk_surf, keep_vk_surf);
        }
    }

    bool ok = by_drm
            ? ig_vk_migrate_to_drm_dev(&be->vk, drm_major, drm_minor, NULL)
            : ig_vk_migrate_to_phys_index(&be->vk, phys_idx);

    if (be->vk.device != VK_NULL_HANDLE) {
        for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
            ig_wl_win_t *w = &be->wins[i];
            if (!w->active || !had_surf[i]) continue;
            uint32_t pw = w->phys_w > 0u ? w->phys_w : 1u;
            uint32_t ph = w->phys_h > 0u ? w->phys_h : 1u;
            if (!ig_vk_surf_recreate_after_hotswap(&be->vk, &w->vk_surf, be->dpy, w->wl_surf, pw, ph)) {
                w->needs_resize = true;
            }
            if (be->ctx) {
                ig_node_t root = ig_win_root(be->ctx, w->handle);
                if (!ig_node_is_null(root)) {
                    ig_node_mark_dirty(be->ctx, root, IG_DIRTY_PAINT | IG_DIRTY_PAINT_SUBTREE);
                }
            }
        }
        if (be->ctx && !be->gpu_tier_locked) {
            ig_ctx_set_gpu_tier(be->ctx, ig_vk_detect_gpu_tier(&be->vk));
            be->slow_frame_streak = 0u;
        }
    }

    if (ok) {
        be->gpu_hotswap_count++;
    }
    return ok;
}

bool ig_wl_backend_migrate_to_drm_dev(ig_wl_backend_t *be, uint64_t drm_dev) {
    if (!be) return false;
    dev_t dev = (dev_t)drm_dev;
    return wl_hotswap_migrate_core(be, true, (int64_t)major(dev), (int64_t)minor(dev), 0u, NULL);
}

bool ig_wl_backend_migrate_to_phys_device_index(ig_wl_backend_t *be, uint32_t phys_idx) {
    if (!be) return false;
    return wl_hotswap_migrate_core(be, false, 0, 0, phys_idx, NULL);
}

static wl_pacing_step_out_t wl_pacing_step_and_render(ig_wl_backend_t *be, ig_win_t primary_win,
                                                      bool has_primary, bool first_frame) {
    wl_pacing_step_out_t out;
    memset(&out, 0, sizeof(out));

    bool did_hotswap = false;
    bool rebuilt_dev = false;
    if (be->has_pending_gpu_hotswap) {
        uint64_t target_dev = be->pending_gpu_dev;
        be->has_pending_gpu_hotswap = false;
        dev_t dev = (dev_t)target_dev;
        did_hotswap = wl_hotswap_migrate_core(be, true, (int64_t)major(dev), (int64_t)minor(dev),
                                              0u, &rebuilt_dev);
        if (did_hotswap || rebuilt_dev) {
            wl_pacing_cancel_all_cbs(be);
            be->frame_cb_fired    = false;
            be->frame_cb_has_time = false;
        }
    }
    bool force_frame = first_frame || did_hotswap || rebuilt_dev;

    uint64_t now     = wl_now_ms(be);
    double   now_f64 = wl_now_ms_f64(be);

    (void)ig_async_drain(be->ctx);
    (void)ig_timers_tick(be->ctx, now);

    if (be->headless) {
        float dt = (float)(now - be->last_frame_ms) * 0.001f;
        if (dt < 0.0f)  dt = 0.0f;
        if (dt > 0.05f) dt = 0.05f;
        be->last_frame_ms = now;

        bool anim_active = ig_anim_tick(be->ctx, dt);
        bool tick_wants  = be->on_tick ? be->on_tick(be->ctx, dt, be->on_tick_ud) : false;
        be->last_tick_wants = tick_wants;
        if (!wl_pacing_handle_closes(be, primary_win, has_primary)) return out;

        for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
            if (!be->wins[i].active) continue;
            (void)wl_backend_render_win_ex(be, be->wins[i].handle, force_frame, NULL, NULL, NULL);
            if (be->wins[i].configured && be->wins[i].needs_resize && !be->wins[i].vk_surf.minimized) {
                out.any_needs_resize = true;
            }
        }
        out.want_continuous = anim_active || tick_wants;
        return out;
    }

    /* Live Wayland path: inspect in-flight vblank callbacks & occlusion safety */
    bool any_inflight = false;
    bool any_occluded = false;
    bool any_dirty    = false;
    uint32_t mapped_wl_wins = 0u;
    for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
        ig_wl_win_t *w = &be->wins[i];
        if (!w->active || !w->configured) continue;
        if (w->wl_surf) mapped_wl_wins++;
        if (wl_win_is_dirty_for_render(be, w, force_frame)) any_dirty = true;
        if (w->frame_cb) {
            any_inflight = true;
            uint64_t age = (now >= w->frame_cb_armed_ms) ? (now - w->frame_cb_armed_ms) : 0u;
            if (age >= IG_WL_OCCLUSION_MS) any_occluded = true;
        }
    }

    bool pre_continuous = ig_anim_has_active(be->ctx) ||
                          ig_ctx_has_active_frame_cbs(be->ctx) ||
                          be->last_tick_wants;
    bool vblank_fired   = be->frame_cb_fired;
    bool should_step    = force_frame || vblank_fired ||
                          (!any_inflight && (pre_continuous || be->on_tick != NULL)) ||
                          (any_occluded && (pre_continuous || any_dirty));

    if (should_step) {
        bool was_idle = !be->pacing_active;
        double dt_sec = wl_pacing_compute_dt(be, vblank_fired, was_idle, now_f64);
        be->frame_cb_fired    = false;
        be->frame_cb_has_time = false;
        be->last_frame_ms     = now;

        bool anim_active = ig_anim_tick(be->ctx, (float)dt_sec);
        ig_ctx_tick_frames(be->ctx, be->vblank_clock_ms);
        bool tick_wants = be->on_tick ? be->on_tick(be->ctx, (float)dt_sec, be->on_tick_ud) : false;
        be->last_tick_wants = tick_wants;
        if (any_occluded && !vblank_fired) {
            for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
                if (be->wins[i].active && be->wins[i].frame_cb) {
                    be->wins[i].frame_cb_armed_ms = now;
                }
            }
        }
        out.want_continuous = anim_active || ig_anim_has_active(be->ctx) ||
                              ig_ctx_has_active_frame_cbs(be->ctx) || tick_wants;
    } else {
        out.want_continuous = pre_continuous;
    }

    if (!wl_pacing_handle_closes(be, primary_win, has_primary)) return out;

    /* Re-check dirty status after step callbacks and cancel idle vblank callbacks cleanly */
    bool any_post_dirty = false;
    for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
        if (wl_win_is_dirty_for_render(be, &be->wins[i], force_frame)) any_post_dirty = true;
    }
    if (out.want_continuous) {
        be->pacing_active = true;
    } else {
        be->pacing_active         = false;
        be->has_last_vblank_cb_ms = false;
        be->last_anim_present_ms  = 0.0;
        if (!ig_ctx_has_active_frame_cbs(be->ctx)) {
            ig_ctx_tick_frames(be->ctx, be->vblank_clock_ms);
        }
        if (!any_post_dirty) {
            wl_pacing_cancel_all_cbs(be);
            be->frame_cb_fired    = false;
            be->frame_cb_has_time = false;
        }
    }

    /* Pick ONE pacing window and initialize armed state from any existing in-flight callback */
    ig_wl_win_t *pacing_w = out.want_continuous ? wl_pick_pacing_win(be, force_frame) : NULL;
    bool armed_any = false;
    for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
        if (be->wins[i].active && be->wins[i].frame_cb) {
            armed_any = true;
            break;
        }
    }

    for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
        ig_wl_win_t *w = &be->wins[i];
        if (!w->active || !w->configured) continue;
        if (any_inflight && !any_occluded && !force_frame) {
            /* Mid-vblank wakeup: skip redundant Vulkan submission until compositor vblank fires */
            continue;
        }
        if (w->frame_cb && !force_frame) continue;
        bool w_dirty   = wl_win_is_dirty_for_render(be, w, force_frame);
        bool is_pacer  = (pacing_w == w);
        bool arm_cont  = out.want_continuous && is_pacer && !armed_any &&
                         wl_win_can_pace(be, w, force_frame) && !w->frame_cb;
        bool arm_input = !out.want_continuous && w_dirty && !force_frame && w->has_presented &&
                         !armed_any && wl_win_can_pace(be, w, false) && !w->frame_cb;
        if (arm_cont || arm_input) {
            wl_pacing_arm_frame_cb(w, now);
            if (w->frame_cb) {
                if (arm_input) be->pacing_win = w->handle;
                armed_any = true;
            }
        }
        bool presented = false;
        if (w_dirty || force_frame) {
            (void)wl_backend_render_win_ex(be, w->handle, force_frame, NULL, NULL, &presented);
        }
        if (w->frame_cb && !presented) {
            if (arm_input || (w->is_lock && !w->vk_surf.headless && w->vk_surf.swapchain == VK_NULL_HANDLE)) {
                wl_callback_destroy(w->frame_cb);
                w->frame_cb          = NULL;
                w->frame_cb_armed_ms = 0u;
                armed_any            = false;
            } else if (w->wl_surf && w->configured && !w->popup_reposition_pending) {
                wl_surface_commit(w->wl_surf);
            }
        }
        if (w->configured && w->needs_resize && !w->vk_surf.minimized && !w->popup_reposition_pending) {
            out.any_needs_resize = true;
        }
    }

    /* Collect post-render in-flight status for poll() timeout calculation */
    for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
        ig_wl_win_t *w = &be->wins[i];
        if (!w->active || !w->configured) continue;
        if (w->frame_cb) {
            out.any_inflight_cb = true;
            uint64_t age = (now >= w->frame_cb_armed_ms) ? (now - w->frame_cb_armed_ms) : 0u;
            if (age > out.oldest_cb_age_ms) out.oldest_cb_age_ms = age;
        }
        if (wl_win_is_dirty_for_render(be, w, false)) out.any_dirty_inflight = true;
    }
    if (out.want_continuous && mapped_wl_wins == 0u) {
        out.any_inflight_cb = false;
    }
    wl_ime_sync(be);
    return out;
}

static int wl_pacing_poll_timeout_ms(const ig_wl_backend_t *be, const wl_pacing_step_out_t *st) {
    if (be->headless) {
        return (st->want_continuous || st->any_needs_resize) ? 7 : -1;
    }
    if (st->any_needs_resize) return 7;
    if (st->any_inflight_cb) {
        if (!st->want_continuous && !st->any_dirty_inflight) return -1;
        uint64_t rem = (st->oldest_cb_age_ms < IG_WL_OCCLUSION_MS)
                     ? (IG_WL_OCCLUSION_MS - st->oldest_cb_age_ms) : 1u;
        if (rem < 1u) rem = 1u;
        return (int)rem;
    }
    if (st->want_continuous) return 16;
    return -1;
}

#endif /* IGNI_WAYLAND_PACING_H */
