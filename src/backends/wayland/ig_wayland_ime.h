#ifndef IGNI_WAYLAND_IME_H
#define IGNI_WAYLAND_IME_H

#ifdef IG_OPTIN_LINUX_OS
__attribute__((weak)) void ig_doc_set_preedit(ig_ctx_t *ctx, ig_doc_t doc, const char *utf8, uint32_t cursor_byte);
#endif

/* Native Wayland zwp_text_input_v3 Live Caret-Rect IME (Igni v0.5.0 Item 18)
 * Included internally by src/backends/wayland/ig_wayland.c.
 *
 * Protocol invariants:
 * - Tracks zwp_text_input_v3 commit serials and discards out-of-date `done` events.
 * - Lazily enables IME + sends content_type + live window-local caret rectangle ONLY
 *   when the active seat window focuses an editable text widget (IG_TEXTFIELD,
 *   IG_TEXTAREA, IG_CODE_EDITOR, or active IG_INLINE_EDIT).
 * - Deduplicates cursor_rectangle updates to avoid redundant commits when (x, y, w, h)
 *   and content_type are unchanged.
 * - Automatically disables IME and clears active preedit when focus leaves editable text,
 *   the window loses keyboard/text-input focus, or the entered window is destroyed. */

static size_t wl_ime_copy_utf8(char *dst, size_t cap, const char *src, uint32_t *io_cursor) {
    if (!dst || cap == 0u) return 0u;
    if (!src || !src[0]) {
        dst[0] = '\0';
        if (io_cursor) *io_cursor = 0u;
        return 0u;
    }
    size_t len = strlen(src);
    if (len >= cap) {
        size_t n = cap - 1u;
        while (n > 0u && (((uint8_t)src[n] & 0xC0u) == 0x80u)) n--;
        len = n;
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
    if (io_cursor) {
        uint32_t cur = *io_cursor;
        if (cur > (uint32_t)len) cur = (uint32_t)len;
        while (cur > 0u && (((uint8_t)dst[cur] & 0xC0u) == 0x80u)) cur--;
        *io_cursor = cur;
    }
    return len;
}

static void wl_ime_reset_pending(ig_wl_backend_t *be) {
    if (!be) return;
    be->ime_has_preedit         = false;
    be->ime_has_commit          = false;
    be->ime_has_del_surrounding = false;
    be->ime_preedit[0]          = '\0';
    be->ime_preedit_cursor      = 0u;
    be->ime_commit[0]           = '\0';
    be->ime_del_before          = 0u;
    be->ime_del_after           = 0u;
}

static void wl_ime_disable_now(ig_wl_backend_t *be, ig_win_t clear_win) {
    if (!be) return;
    if (be->ctx && !ig_win_is_null(clear_win) && ig_win_is_alive(be->ctx, clear_win)) {
        ig_input_ime_preedit(be->ctx, clear_win, "", 0u, wl_now_ms(be));
    }
    /* Per zwp_text_input_v3 spec: never send requests or advance commit serial after leave! */
    if (be->ti && be->ime_entered && be->ime_enabled) {
        zwp_text_input_v3_disable(be->ti);
        zwp_text_input_v3_commit(be->ti);
        be->ime_commit_serial++;
    }
    be->ime_enabled    = false;
    be->ime_has_rect   = false;
    be->ime_focus_node = IG_NODE_NULL;
    wl_ime_reset_pending(be);
}

static ig_win_t wl_ime_active_win(const ig_wl_backend_t *be) {
    if (!be || !be->ime_entered || ig_win_is_null(be->ime_win)) return IG_WIN_NULL;
    if (be->kbd && ig_win_is_null(be->kbd_win)) return IG_WIN_NULL;
    if (be->kbd && !ig_win_eq(be->kbd_win, be->ime_win)) return IG_WIN_NULL;
    return be->ime_win;
}

static void wl_ime_sync(ig_wl_backend_t *be) {
    if (!IG_WL_HAS_FN(ig_doc_set_preedit) || !be || !be->ctx || !be->ti) return;
    ig_win_t win = wl_ime_active_win(be);
    if (ig_win_is_null(win) || !ig_win_is_alive(be->ctx, win)) {
        if (be->ime_enabled) {
            wl_ime_disable_now(be, be->ime_win);
        }
        return;
    }

    ig_rect_t r;
    if (!ig_win_focused_ime_rect(be->ctx, win, &r)) {
        if (be->ime_enabled) {
            wl_ime_disable_now(be, win);
        }
        return;
    }

    int32_t rx = (int32_t)lroundf(r.x);
    int32_t ry = (int32_t)lroundf(r.y);
    int32_t rw = (int32_t)lroundf(r.w);
    int32_t rh = (int32_t)lroundf(r.h);
    if (rx < 0) rx = 0;
    if (ry < 0) ry = 0;
    if (rw < 1) rw = 1;
    if (rh < 1) rh = 1;

    uint32_t hint = ig_win_focused_ime_is_multiline(be->ctx, win)
                  ? (uint32_t)ZWP_TEXT_INPUT_V3_CONTENT_HINT_MULTILINE
                  : (uint32_t)ZWP_TEXT_INPUT_V3_CONTENT_HINT_NONE;
    uint32_t purpose = (uint32_t)ZWP_TEXT_INPUT_V3_CONTENT_PURPOSE_NORMAL;

    ig_node_t cur_focus = ig_focus_get(be->ctx);
    bool node_switched  = be->ime_enabled && !ig_node_eq(be->ime_focus_node, cur_focus);
    if (node_switched) {
        if (ig_node_is_alive(be->ctx, be->ime_focus_node)) {
            ig_doc_t old_doc = ig_node_get_doc(be->ctx, be->ime_focus_node);
            if (!ig_doc_is_null(old_doc) && IG_WL_HAS_FN(ig_doc_set_preedit)) {
                ig_doc_set_preedit(be->ctx, old_doc, "", 0u);
            }
        }
        wl_ime_reset_pending(be);
    }

    if (!be->ime_enabled || node_switched) {
        zwp_text_input_v3_enable(be->ti);
        zwp_text_input_v3_set_content_type(be->ti, hint, purpose);
        zwp_text_input_v3_set_cursor_rectangle(be->ti, rx, ry, rw, rh);
        zwp_text_input_v3_commit(be->ti);
        be->ime_commit_serial++;
        be->ime_enabled         = true;
        be->ime_has_rect        = true;
        be->ime_focus_node      = cur_focus;
        be->ime_rect_x          = rx;
        be->ime_rect_y          = ry;
        be->ime_rect_w          = rw;
        be->ime_rect_h          = rh;
        be->ime_content_hint    = hint;
        be->ime_content_purpose = purpose;
        return;
    }

    bool rect_chg = !be->ime_has_rect ||
                    rx != be->ime_rect_x || ry != be->ime_rect_y ||
                    rw != be->ime_rect_w || rh != be->ime_rect_h;
    bool type_chg = (hint != be->ime_content_hint) || (purpose != be->ime_content_purpose);
    if (!rect_chg && !type_chg) return;

    if (type_chg) {
        zwp_text_input_v3_set_content_type(be->ti, hint, purpose);
        be->ime_content_hint    = hint;
        be->ime_content_purpose = purpose;
    }
    if (rect_chg) {
        zwp_text_input_v3_set_cursor_rectangle(be->ti, rx, ry, rw, rh);
        be->ime_has_rect = true;
        be->ime_rect_x   = rx;
        be->ime_rect_y   = ry;
        be->ime_rect_w   = rw;
        be->ime_rect_h   = rh;
    }
    zwp_text_input_v3_commit(be->ti);
    be->ime_commit_serial++;
}

static void wl_ime_on_kbd_leave(ig_wl_backend_t *be, ig_win_t prev_kbd_win) {
    if (!IG_WL_HAS_FN(ig_doc_set_preedit) || !be) return;
    if (be->ime_enabled) {
        wl_ime_disable_now(be, !ig_win_is_null(prev_kbd_win) ? prev_kbd_win : be->ime_win);
    } else if (be->ctx && !ig_win_is_null(prev_kbd_win) && ig_win_is_alive(be->ctx, prev_kbd_win)) {
        ig_input_ime_preedit(be->ctx, prev_kbd_win, "", 0u, wl_now_ms(be));
    }
}

static void wl_ime_on_win_destroy(ig_wl_backend_t *be, ig_win_t win) {
    if (!IG_WL_HAS_FN(ig_doc_set_preedit) || !be || !ig_win_eq(be->ime_win, win)) return;
    wl_ime_disable_now(be, IG_WIN_NULL);
    be->ime_entered = false;
    be->ti_surface  = NULL;
    be->ime_win     = IG_WIN_NULL;
}

static void ti_enter(void *data, struct zwp_text_input_v3 *ti, struct wl_surface *surf) {
    (void)ti;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (!be) return;
    ig_wl_win_t *w = find_win_by_surface(be, surf);
    be->ti_surface  = surf;
    be->ime_win     = w ? w->handle : IG_WIN_NULL;
    be->ime_entered = (w != NULL);
    /* Per zwp_text_input_v3 spec: enter invalidates all previous state. */
    be->ime_enabled    = false;
    be->ime_has_rect   = false;
    be->ime_focus_node = IG_NODE_NULL;
    wl_ime_reset_pending(be);
    wl_ime_sync(be);
}

static void ti_leave(void *data, struct zwp_text_input_v3 *ti, struct wl_surface *surf) {
    (void)ti;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (!be) return;
    if (surf && be->ti_surface && surf != be->ti_surface) return;
    ig_win_t prev = be->ime_win;
    /* Per zwp_text_input_v3 spec: after leave, compositor ignores all requests until next enter.
     * Never send disable/commit or increment ime_commit_serial here. */
    be->ime_entered    = false;
    be->ti_surface     = NULL;
    be->ime_win        = IG_WIN_NULL;
    be->ime_enabled    = false;
    be->ime_has_rect   = false;
    be->ime_focus_node = IG_NODE_NULL;
    wl_ime_reset_pending(be);
    if (be->ctx && !ig_win_is_null(prev) && ig_win_is_alive(be->ctx, prev)) {
        ig_input_ime_preedit(be->ctx, prev, "", 0u, wl_now_ms(be));
    }
}

static void ti_preedit(void *data, struct zwp_text_input_v3 *ti,
                       const char *text, int32_t begin, int32_t end) {
    (void)ti; (void)end;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (!be) return;
    uint32_t cur = begin > 0 ? (uint32_t)begin : 0u;
    (void)wl_ime_copy_utf8(be->ime_preedit, sizeof(be->ime_preedit), text, &cur);
    be->ime_preedit_cursor = cur;
    be->ime_has_preedit    = true;
}

static void ti_commit(void *data, struct zwp_text_input_v3 *ti, const char *text) {
    (void)ti;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (!be) return;
    (void)wl_ime_copy_utf8(be->ime_commit, sizeof(be->ime_commit), text, NULL);
    be->ime_has_commit = true;
}

static void ti_del_surrounding(void *data, struct zwp_text_input_v3 *ti,
                               uint32_t before_length, uint32_t after_length) {
    (void)ti;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (!be) return;
    be->ime_del_before          = before_length;
    be->ime_del_after           = after_length;
    be->ime_has_del_surrounding = true;
}

static void ti_done(void *data, struct zwp_text_input_v3 *ti, uint32_t serial) {
    (void)ti;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (!be || !be->ctx) return;
    if (serial != be->ime_commit_serial) {
        /* Discard stale double-buffered state from an outdated commit serial. */
        wl_ime_reset_pending(be);
        return;
    }

    ig_win_t win = !ig_win_is_null(be->ime_win) ? be->ime_win
                 : (!ig_win_is_null(be->kbd_win) ? be->kbd_win : be->primary_win);
    uint64_t now = wl_now_ms(be);

    bool had_del     = be->ime_has_del_surrounding;
    uint32_t del_b   = be->ime_del_before;
    uint32_t del_a   = be->ime_del_after;
    bool had_commit  = be->ime_has_commit;
    char commit_buf[sizeof(be->ime_commit)];
    memcpy(commit_buf, be->ime_commit, sizeof(commit_buf));
    bool had_preedit = be->ime_has_preedit;
    char pre_buf[sizeof(be->ime_preedit)];
    memcpy(pre_buf, be->ime_preedit, sizeof(pre_buf));
    uint32_t pre_cur = be->ime_preedit_cursor;

    wl_ime_reset_pending(be);

    if (ig_win_is_null(win) || !ig_win_is_alive(be->ctx, win)) return;

    /* Per zwp_text_input_v3 spec, apply in exact order:
     * 1. Clear existing preedit
     * 2. delete_surrounding_text
     * 3. commit_string
     * 4. New preedit_string */
    ig_input_ime_preedit(be->ctx, win, "", 0u, now);
    if (had_del && (del_b > 0u || del_a > 0u)) {
        ig_input_ime_delete_surrounding(be->ctx, win, del_b, del_a, now);
    }
    if (had_commit && commit_buf[0]) {
        ig_input_text(be->ctx, win, commit_buf, now);
    }
    if (had_preedit && pre_buf[0]) {
        ig_input_ime_preedit(be->ctx, win, pre_buf, pre_cur, now);
    }
    wl_ime_sync(be);
}

static const struct zwp_text_input_v3_listener k_ti_l = {
    .enter                   = ti_enter,
    .leave                   = ti_leave,
    .preedit_string          = ti_preedit,
    .commit_string           = ti_commit,
    .delete_surrounding_text = ti_del_surrounding,
    .done                    = ti_done,
};

#endif /* IGNI_WAYLAND_IME_H */
