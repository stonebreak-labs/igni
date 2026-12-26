#ifndef IG_WASM_EXPORTS_H
#define IG_WASM_EXPORTS_H

/* ==================== WASM Exported Lifecycle & Input API ==================== */

/* Weak hooks so apps may provide EITHER standard main() calling ig_app_run()
 * (zero #ifdef __wasm__) OR legacy ig_wasm_app_entry(), and optional OS plumbing
 * from libigni_wasm_os.a strips to 0 B when unused. */
__attribute__((weak)) void ig_wasm_app_entry(void);
__attribute__((weak)) int  main(int argc, char **argv);
__attribute__((weak)) void ig_wasm_os_attach(ig_backend_vtable_t *vt);

ig_ctx_t *ig_wasm_internal_ctx(void)         { return g_ctx; }
ig_win_t  ig_wasm_internal_primary_win(void) { return g_primary_win; }
void      ig_wasm_internal_mark_dirty(void)  { g_force_redraw = true; g_frame_dirty = true; g_a11y_force_sync = true; }

int ig_app_run(const ig_app_desc_t *desc, int argc, char **argv) {
    (void)argc; (void)argv;
    if (!desc) return 2;
    ig_wasm_app_t app;
    memset(&app, 0, sizeof(app));
    app.title          = desc->title;
    app.on_mount       = desc->on_mount;
    app.on_tick        = desc->on_tick;
    app.on_hash_change = desc->on_route;
    app.ud             = desc->ud;
    ig_wasm_register_v1_app(&app);
    return 0;
}

__attribute__((export_name("ig_wasm_init")))
int ig_wasm_init(float w, float h, float scale) {
    g_vp_w = w > 1.0f ? w : 1280.0f;
    g_vp_h = h > 1.0f ? h : 800.0f;
    g_dpi  = scale >= 0.24f ? scale : 1.0f;
    g_last_ms = ig_wasm_js_now_ms();
    g_force_redraw = true;
    g_frame_dirty  = true;

    if (!g_app_registered && ig_wasm_app_entry) {
        ig_wasm_app_entry();
    }
    if (!g_app_registered && main) {
        char *dummy_argv[2] = { (char *)"igni", NULL };
        (void)main(1, dummy_argv);
    }
    if (!g_app_registered) return 0;

    g_ctx = ig_ctx_create();
    if (!g_ctx) return 0;
    if (g_pending_gpu_tier >= (int)IG_GPU_TIER_SOFTWARE && g_pending_gpu_tier <= (int)IG_GPU_TIER_FULL) {
        ig_ctx_set_gpu_tier(g_ctx, (ig_gpu_tier_t)g_pending_gpu_tier);
    }

    ig_backend_vtable_t vt;
    memset(&vt, 0, sizeof(vt));
    vt.name              = "wasm-webgpu-webgl2";
    vt.now_ms            = wasm_now_ms;
    vt.now_ms_f64        = wasm_now_ms_f64;
    vt.win_create        = wasm_win_create;
    vt.popup_create      = wasm_popup_create;
    vt.win_destroy       = wasm_win_destroy;
    vt.win_set_title     = wasm_win_set_title;
    vt.win_set_route     = wasm_win_set_route;
    vt.measure_text_w    = wasm_measure_text_w;
    vt.measure_text_ex   = wasm_measure_text_ex;
    vt.measure_advance   = wasm_measure_advance;
    vt.clipboard_get     = wasm_clipboard_get;
    vt.clipboard_set     = wasm_clipboard_set;
    vt.open_url          = wasm_open_url;
    vt.resolve_url       = wasm_resolve_url;
    vt.load_system_theme = wasm_load_system_theme;
    vt.sync_a11y_changes = wasm_sync_a11y;
    vt.router_sync_url   = wasm_router_sync_url;
    vt.chunk_prefetch    = wasm_chunk_prefetch;
    vt.chunk_request     = wasm_chunk_request;
    if (ig_wasm_os_attach) ig_wasm_os_attach(&vt);
    ig_ctx_set_backend(g_ctx, &vt);
    ig_ctx_set_tab_yield_at_boundary(g_ctx, true);
    ig_ctx_set_host_owns_nav_shortcuts(g_ctx, true);
    ig_ctx_set_shortcut_flags(g_ctx, IG_SHORTCUT_WEB_DEFAULTS);
    if (g_pending_reduced_motion >= 0) {
        ig_theme_set_reduced_motion(g_ctx, g_pending_reduced_motion != 0);
    }
    if (g_pending_preset >= 0 && g_pending_preset <= 3) {
        ig_theme_apply_preset(g_ctx, (ig_theme_preset_t)g_pending_preset);
    } else if (g_pending_color_scheme >= 0) {
        ig_theme_set_dark(g_ctx, g_pending_color_scheme != 0);
    }
    if (g_pending_zoom >= 0.5f && g_pending_zoom <= 2.5f) {
        ig_theme_set_zoom(g_ctx, g_pending_zoom);
    }
    if (g_pending_high_contrast >= 0) {
        ig_theme_set_high_contrast(g_ctx, g_pending_high_contrast != 0);
    }

    g_primary_win = ig_win_create(g_ctx, g_app_desc.title ? g_app_desc.title : "Igni",
                                   g_vp_w, g_vp_h, g_dpi);
    if (ig_win_is_null(g_primary_win)) return 0;
    (void)ig_timers_tick(g_ctx, (uint64_t)ig_wasm_now_ms_f64());
    if (g_app_desc.on_mount) g_app_desc.on_mount(g_ctx, g_primary_win, g_app_desc.ud);
    g_last_synced_preset = (int)ig_theme_get_preset(g_ctx);
    return 1;
}

__attribute__((export_name("ig_wasm_resize")))
void ig_wasm_resize(float w, float h, float scale) {
    float prev_dpi = g_dpi;
    g_vp_w = w > 1.0f ? w : 1.0f;
    g_vp_h = h > 1.0f ? h : 1.0f;
    g_dpi  = scale >= 0.24f ? scale : 1.0f;
    bool dpi_changed = (fabsf(g_dpi - prev_dpi) > 0.005f);
    if (dpi_changed) wasm_wcache_invalidate();
    g_last_resize_ms = ig_wasm_js_now_ms();
    g_force_redraw = true;
    g_frame_dirty  = true;
    if (g_ctx && !ig_win_is_null(g_primary_win)) {
        ig_win_resize(g_ctx, g_primary_win, g_vp_w, g_vp_h, g_dpi);
        wasm_win_slot_t *ps = find_wasm_win(g_primary_win);
        if (ps) { ps->w = g_vp_w; ps->h = g_vp_h; }
        /* Keep any floating secondary/popup portals inside the resized viewport */
        for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
            if (!g_wins[i].active || ig_win_eq(g_wins[i].handle, g_primary_win)) continue;
            if (dpi_changed) {
                ig_win_resize(g_ctx, g_wins[i].handle, g_wins[i].w, g_wins[i].h, g_dpi);
            }
            if (g_wins[i].offset_x + g_wins[i].w > g_vp_w - 8.0f) {
                g_wins[i].offset_x = floorf(fmaxf(8.0f, g_vp_w - g_wins[i].w - 8.0f));
            }
            if (g_wins[i].offset_y + g_wins[i].h > g_vp_h - 8.0f) {
                g_wins[i].offset_y = floorf(fmaxf(8.0f, g_vp_h - g_wins[i].h - 8.0f));
            }
        }
    }
}

static __attribute__((noinline)) wasm_win_slot_t *pick_win_at(float x, float y, float *lx, float *ly) {
    /* Hit-test top-most popups first, then secondary windows, then primary (exact reverse render Z-order) */
    for (int pass = 0; pass < 2; pass++) {
        bool want_popup = (pass == 0);
        for (int i = (int)WASM_MAX_WINS - 1; i >= 0; i--) {
            wasm_win_slot_t *s = &g_wins[i];
            if (!s->active || ig_win_eq(s->handle, g_primary_win)) continue;
            if (s->is_popup != want_popup) continue;
            if (x >= s->offset_x && x <= s->offset_x + s->w &&
                y >= s->offset_y && y <= s->offset_y + s->h) {
                *lx = x - s->offset_x; *ly = y - s->offset_y;
                return s;
            }
        }
    }
    wasm_win_slot_t *p = find_wasm_win(g_primary_win);
    *lx = x; *ly = y;
    return p;
}

__attribute__((export_name("ig_wasm_pointer_move")))
void ig_wasm_pointer_move(float x, float y, double now_ms) {
    if (!g_ctx) return;
    float lx = x, ly = y;
    wasm_win_slot_t *w = pick_win_at(x, y, &lx, &ly);
    if (w) ig_input_pointer_move(g_ctx, w->handle, lx, ly, (uint64_t)now_ms);
}

__attribute__((export_name("ig_wasm_pointer_leave")))
void ig_wasm_pointer_leave(double now_ms) {
    if (!g_ctx || ig_win_is_null(g_primary_win)) return;
    ig_input_pointer_leave(g_ctx, g_primary_win, (uint64_t)now_ms);
}

__attribute__((export_name("ig_wasm_pointer_button")))
void ig_wasm_pointer_button(float x, float y, uint32_t btn, int pressed, double now_ms) {
    if (!g_ctx) return;
    g_last_resize_ms = 0.0; /* user interaction flushes any deferred resize/scroll ARIA sync immediately */
    g_last_scroll_ms = 0.0;
    float lx = x, ly = y;
    wasm_win_slot_t *w = pick_win_at(x, y, &lx, &ly);
    /* Clicking outside an open popup dismisses it cleanly (matching xdg_popup grab) */
    if (pressed && w && ig_win_eq(w->handle, g_primary_win)) {
        for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
            if (g_wins[i].active && g_wins[i].is_popup) {
                ig_win_destroy(g_ctx, g_wins[i].handle);
            }
        }
    }
    if (!w) return;
    if (pressed) {
        g_focused_win = w->handle;
        ig_input_pointer_down(g_ctx, w->handle, lx, ly, (uint8_t)btn, (uint64_t)now_ms);
    } else {
        ig_input_pointer_up(g_ctx, w->handle, lx, ly, (uint8_t)btn, (uint64_t)now_ms);
    }
}

__attribute__((export_name("ig_wasm_set_mods")))
void ig_wasm_set_mods(uint32_t mods) {
    if (g_ctx) ig_input_set_mods(g_ctx, mods);
}

__attribute__((export_name("ig_wasm_hovered_href_len")))
uint32_t ig_wasm_hovered_href_len(void) {
    if (!g_ig_href_registered || !g_ctx) return 0u;
    ig_node_t hov = ig_hovered_node(g_ctx);
    while (!ig_node_is_null(hov)) {
        const char *href = ig_a11y_get_href(g_ctx, hov);
        if (href && href[0]) return (uint32_t)strlen(href);
        hov = ig_node_parent(g_ctx, hov);
    }
    return 0u;
}

__attribute__((export_name("ig_wasm_context_menu")))
uint32_t ig_wasm_context_menu(float x, float y, uint32_t mods, double now_ms) {
    if (!g_ctx) return 0u;
    g_last_resize_ms = 0.0;
    float lx = x, ly = y;
    wasm_win_slot_t *w = pick_win_at(x, y, &lx, &ly);
    if (!w) return 0u;
    g_focused_win = w->handle;
    bool handled = ig_input_context_menu(g_ctx, w->handle, lx, ly, mods, (uint64_t)now_ms);
    if (handled) {
        g_force_redraw = true;
        g_a11y_force_sync = true;
        g_last_scroll_ms = 0.0;
    } else {
        g_a11y_urgent_dirty = true;
    }
    return handled ? 1u : 0u;
}

__attribute__((export_name("ig_wasm_wheel_ex")))
void ig_wasm_wheel_ex(float x, float y, float dx, float dy,
                      int32_t v120_x, int32_t v120_y, int32_t source,
                      int smooth, double now_ms) {
    if (!g_ctx) return;
    float lx = x, ly = y;
    wasm_win_slot_t *w = pick_win_at(x, y, &lx, &ly);
    if (w) {
        ig_wheel_source_t src = (source >= 0 && source <= 2) ? (ig_wheel_source_t)source : IG_WHEEL_TOUCHPAD;
        ig_input_wheel_v120(g_ctx, w->handle, lx, ly, dx, dy, v120_x, v120_y,
                            src, smooth != 0, (uint64_t)now_ms);
        g_a11y_scroll_dirty = true;
        g_last_scroll_ms    = now_ms > 0.0 ? now_ms : ig_wasm_js_now_ms();
    }
}

__attribute__((export_name("ig_wasm_wheel")))
void ig_wasm_wheel(float x, float y, float dx, float dy, int smooth, double now_ms) {
    int32_t vx = (smooth && dx != 0.0f) ? (dx > 0.0f ? 120 : -120) : 0;
    int32_t vy = (smooth && dy != 0.0f) ? (dy > 0.0f ? 120 : -120) : 0;
    ig_wasm_wheel_ex(x, y, dx, dy, vx, vy, smooth ? 0 : 1, smooth, now_ms);
}

__attribute__((export_name("ig_wasm_pointer_cancel")))
void ig_wasm_pointer_cancel(double now_ms) {
    if (!g_ctx) return;
    (void)now_ms;
    g_touch_win_active = false;
    g_touch_win        = IG_WIN_NULL;
    /* Browser pointercancel / window blur / tab hidden cancels active input across all virtual windows */
    ig_input_pointer_cancel(g_ctx, IG_WIN_NULL);
}

__attribute__((export_name("ig_wasm_touch_down")))
void ig_wasm_touch_down(int32_t touch_id, float x, float y, double now_ms) {
    if (!g_ctx) return;
    g_last_resize_ms = 0.0;
    if (g_touch_win_active) return;
    float lx = x, ly = y;
    wasm_win_slot_t *w = pick_win_at(x, y, &lx, &ly);
    if (w && ig_win_eq(w->handle, g_primary_win)) {
        for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
            if (g_wins[i].active && g_wins[i].is_popup) {
                ig_win_destroy(g_ctx, g_wins[i].handle);
            }
        }
    }
    if (!w) return;
    g_focused_win      = w->handle;
    g_touch_win_active = true;
    g_touch_active_id  = touch_id;
    g_touch_win        = w->handle;
    ig_input_touch_down(g_ctx, w->handle, touch_id, lx, ly, (uint64_t)now_ms);
}

__attribute__((export_name("ig_wasm_touch_move")))
void ig_wasm_touch_move(int32_t touch_id, float x, float y, double now_ms) {
    if (!g_ctx) return;
    float lx = x, ly = y;
    wasm_win_slot_t *w = NULL;
    if (g_touch_win_active && touch_id == g_touch_active_id) {
        w = find_wasm_win(g_touch_win);
        if (w) { lx = x - w->offset_x; ly = y - w->offset_y; }
    }
    if (!w) w = pick_win_at(x, y, &lx, &ly);
    if (w) {
        ig_input_touch_move(g_ctx, w->handle, touch_id, lx, ly, (uint64_t)now_ms);
        g_a11y_scroll_dirty = true;
        g_last_scroll_ms    = now_ms > 0.0 ? now_ms : ig_wasm_js_now_ms();
    }
}

__attribute__((export_name("ig_wasm_touch_up")))
void ig_wasm_touch_up(int32_t touch_id, float x, float y, double now_ms) {
    if (!g_ctx) return;
    float lx = x, ly = y;
    wasm_win_slot_t *w = NULL;
    bool touch_ended = false;
    if (g_touch_win_active && touch_id == g_touch_active_id) {
        w = find_wasm_win(g_touch_win);
        if (w) { lx = x - w->offset_x; ly = y - w->offset_y; }
        g_touch_win_active = false;
        g_touch_win = IG_WIN_NULL;
        touch_ended = true;
    }
    if (!w) w = pick_win_at(x, y, &lx, &ly);
    if (w) ig_input_touch_up(g_ctx, w->handle, touch_id, lx, ly, (uint64_t)now_ms);
    if (touch_ended && g_a11y_scroll_dirty && g_last_scroll_ms <= 0.0) {
        g_last_scroll_ms = now_ms > 0.0 ? now_ms : ig_wasm_js_now_ms();
    }
}

__attribute__((export_name("ig_wasm_touch_cancel")))
void ig_wasm_touch_cancel(int32_t touch_id, double now_ms) {
    if (!g_ctx) return;
    ig_win_t target_win = g_primary_win;
    bool touch_ended = false;
    if (g_touch_win_active && (touch_id < 0 || touch_id == g_touch_active_id)) {
        target_win = g_touch_win;
        g_touch_win_active = false;
        g_touch_win = IG_WIN_NULL;
        touch_ended = true;
    }
    ig_input_touch_cancel(g_ctx, target_win, touch_id, (uint64_t)now_ms);
    if (touch_ended && g_a11y_scroll_dirty && g_last_scroll_ms <= 0.0) {
        g_last_scroll_ms = now_ms > 0.0 ? now_ms : ig_wasm_js_now_ms();
    }
}

__attribute__((export_name("ig_wasm_key")))
uint32_t ig_wasm_key(uint32_t key, uint32_t mods, int pressed, const char *txt, uint32_t txt_len, double now_ms) {
    if (!g_ctx) return 0u;
    g_last_resize_ms = 0.0; /* keyboard interaction flushes any deferred resize ARIA sync immediately */
    /* Option 1 (Core-First Crisp Zoom): Igni owns Ctrl/Cmd++/-/0 rem reflow zoom
     * identically across Safari/WebKit, Zen, Chrome, and Native desktop. */
    if (pressed && ((mods & (IG_MOD_CTRL | IG_MOD_SUPER)) != 0u) && ((mods & IG_MOD_ALT) == 0u)) {
        const ig_theme_t *th = ig_ctx_theme(g_ctx);
        float z = th ? th->zoom : 1.0f;
        if (key == IG_KEY_PLUS) {
            float nz = ig_clampf(z + 0.10f, 0.6f, 2.2f);
            wasm_wcache_invalidate();
            ig_theme_set_zoom(g_ctx, nz);
            ig_wasm_js_on_zoom_change(nz);
            g_force_redraw = true;
            g_a11y_force_sync = true;
            return 1u;
        }
        if (key == IG_KEY_MINUS) {
            float nz = ig_clampf(z - 0.10f, 0.6f, 2.2f);
            wasm_wcache_invalidate();
            ig_theme_set_zoom(g_ctx, nz);
            ig_wasm_js_on_zoom_change(nz);
            g_force_redraw = true;
            g_a11y_force_sync = true;
            return 1u;
        }
        if (key == IG_KEY_0) {
            if (fabsf(z - 1.0f) > 0.005f) {
                wasm_wcache_invalidate();
                ig_theme_set_zoom(g_ctx, 1.0f);
                ig_wasm_js_on_zoom_change(1.0f);
                g_force_redraw = true;
                g_a11y_force_sync = true;
                return 3u; /* consumed + preventDefault (avoids double-fire; 2nd press resets browser zoom) */
            }
            return 0u; /* already 100%: let browser reset any saved browser zoom */
        }
    }
    ig_win_t target_win = wasm_active_input_win();
    bool find_consumed = false;
    bool is_ctrl_f     = false;
    if (pressed && ((mods & IG_MOD_ALT) == 0u)) {
        uint32_t ch = (key >= IG_KEY_CHAR) ? (key - IG_KEY_CHAR) : 0u;
        if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';
        bool mod_cmd = (mods & (IG_MOD_CTRL | IG_MOD_SUPER)) != 0u;
        if (mod_cmd && ((mods & IG_MOD_SHIFT) == 0u) && ch == 'f') {
            is_ctrl_f     = true;
            find_consumed = g_ig_find_hooks_registered != 0u && ig_ctx_has_find_win(g_ctx, target_win);
        } else if (key == IG_KEY_F3 || (mod_cmd && ch == 'g')) {
            find_consumed = g_ig_find_hooks_registered != 0u && ig_ctx_find_is_open(g_ctx, target_win);
        }
    }
    ig_node_t trap_before  = ig_focus_trap_current(g_ctx);
    ig_node_t focus_before = ig_focus_get(g_ctx);
    uint32_t   wins_before  = wasm_count_active_wins();

    char key_txt[32];
    key_txt[0] = '\0';
    if (txt && txt_len > 0u) {
        uint32_t n = txt_len < 31u ? txt_len : 31u;
        memcpy(key_txt, txt, n);
        key_txt[n] = '\0';
    }

    /* Always route keys (including Escape) to core FIRST so modals/palettes/menus handle them. */
    ig_input_key_ex(g_ctx, target_win, key, mods, pressed != 0, key_txt[0] ? key_txt : NULL, (uint64_t)now_ms);
    bool consumed = ig_input_key_consumed(g_ctx);

    if (pressed && key == IG_KEY_ESCAPE) {
        bool core_handled = !ig_node_eq(trap_before, ig_focus_trap_current(g_ctx)) ||
                            !ig_node_eq(focus_before, ig_focus_get(g_ctx)) ||
                            wasm_count_active_wins() < wins_before;
        if (!core_handled) {
            /* Dismiss top-most popup first, then secondary window if no popup is open. */
            for (int pass = 0; pass < 2; pass++) {
                bool want_popup = (pass == 0);
                for (int i = (int)WASM_MAX_WINS - 1; i >= 0; i--) {
                    if (g_wins[i].active && !ig_win_eq(g_wins[i].handle, g_primary_win) &&
                        g_wins[i].is_popup == want_popup) {
                        ig_win_destroy(g_ctx, g_wins[i].handle);
                        return 1u;
                    }
                }
            }
        }
    }
    if (pressed && key_txt[0] && (mods & (IG_MOD_CTRL | IG_MOD_ALT | IG_MOD_SUPER)) == 0u) {
        ig_input_text(g_ctx, wasm_active_input_win(), key_txt, (uint64_t)now_ms);
        consumed = true;
    }
    if (pressed && consumed &&
        (key == IG_KEY_SPACE || key == IG_KEY_PAGE_UP || key == IG_KEY_PAGE_DOWN ||
         key == IG_KEY_HOME || key == IG_KEY_END)) {
        g_a11y_scroll_dirty = true;
        g_last_scroll_ms    = now_ms > 0.0 ? now_ms : ig_wasm_js_now_ms();
    }
    uint32_t ret = consumed ? 1u : 0u;
    if ((find_consumed || is_ctrl_f) && consumed) ret |= 3u; /* bit 0 = consumed, bit 1 = preventDefault (Ctrl/Cmd+F, F3, Ctrl/Cmd+G) */
    return ret;
}

__attribute__((export_name("ig_wasm_input_text")))
void ig_wasm_input_text(const char *txt, uint32_t txt_len, double now_ms) {
    if (!g_ctx || !txt || txt_len == 0u) return;
    g_last_resize_ms = 0.0;
    ig_win_t target_win = wasm_active_input_win();
    uint32_t pos = 0u;
    while (pos < txt_len) {
        uint32_t chunk = txt_len - pos;
        if (chunk > 31u) {
            chunk = 31u;
            /* Step back to valid UTF-8 lead byte so multi-byte glyphs are never split */
            while (chunk > 1u && (((uint8_t)txt[pos + chunk] & 0xC0u) == 0x80u)) {
                chunk--;
            }
        }
        char buf[32];
        memcpy(buf, txt + pos, chunk);
        buf[chunk] = '\0';
        ig_input_text(g_ctx, target_win, buf, (uint64_t)now_ms);
        pos += chunk;
    }
}

__attribute__((export_name("ig_wasm_focus_is_text_input")))
uint32_t ig_wasm_focus_is_text_input(void) {
    return (g_ctx && ig_focus_is_text_input(g_ctx)) ? 1u : 0u;
}

__attribute__((export_name("ig_wasm_ime_preedit")))
void ig_wasm_ime_preedit(const char *ptr, uint32_t len, uint32_t cursor_byte, double now_ms) {
    if (!g_ctx) return;
    g_last_resize_ms = 0.0;
    const char *s = (ptr && len > 0u) ? ptr : "";
    ig_input_ime_preedit(g_ctx, wasm_active_input_win(), s, cursor_byte, (uint64_t)now_ms);
    g_force_redraw = true;
}

__attribute__((export_name("ig_wasm_update_caret_rect")))
uint32_t ig_wasm_update_caret_rect(void) {
    ig_rect_t rc;
    if (!g_ctx || !ig_focus_caret_rect(g_ctx, &rc)) return 0u;
    wasm_win_slot_t *ws = find_wasm_win(wasm_active_input_win());
    float ox = ws ? ws->offset_x : 0.0f;
    float oy = ws ? ws->offset_y : 0.0f;
    g_caret_rect[0] = rc.x + ox;
    g_caret_rect[1] = rc.y + oy;
    g_caret_rect[2] = rc.w > 1.0f ? rc.w : 2.0f;
    g_caret_rect[3] = rc.h > 1.0f ? rc.h : 18.0f;
    return 1u;
}

__attribute__((export_name("ig_wasm_caret_rect_ptr")))
const float *ig_wasm_caret_rect_ptr(void) {
    return g_caret_rect;
}

__attribute__((export_name("ig_wasm_set_print_mode")))
void ig_wasm_set_print_mode(int enabled) {
    bool want = (enabled != 0);
    g_a11y_print_mode = want;
    if (g_ctx) {
        wasm_sync_a11y_tree(want ? 0u : ig_focus_get(g_ctx).raw);
        g_a11y_urgent_dirty = false;
        g_a11y_scroll_dirty = false;
        g_a11y_force_sync   = false;
        g_last_scroll_ms    = 0.0;
    }
}

__attribute__((export_name("ig_wasm_set_high_contrast")))
void ig_wasm_set_high_contrast(int enabled) {
    g_pending_high_contrast = enabled ? 1 : 0;
    g_force_redraw = true;
    if (g_ctx) {
        ig_theme_set_high_contrast(g_ctx, enabled != 0);
    }
}

__attribute__((export_name("ig_wasm_get_high_contrast")))
uint32_t ig_wasm_get_high_contrast(void) {
    if (g_ctx) return ig_theme_high_contrast(g_ctx) ? 1u : 0u;
    return g_pending_high_contrast > 0 ? 1u : 0u;
}

__attribute__((export_name("ig_wasm_set_gpu_tier")))
void ig_wasm_set_gpu_tier(uint32_t tier) {
    if (tier > (uint32_t)IG_GPU_TIER_FULL) tier = (uint32_t)IG_GPU_TIER_FULL;
    g_pending_gpu_tier = (int)tier;
    g_force_redraw = true;
    if (g_ctx) ig_ctx_set_gpu_tier(g_ctx, (ig_gpu_tier_t)tier);
}

__attribute__((export_name("ig_wasm_set_reduced_motion")))
void ig_wasm_set_reduced_motion(int enabled) {
    g_pending_reduced_motion = enabled ? 1 : 0;
    g_force_redraw = true;
    if (g_ctx) {
        ig_theme_set_reduced_motion(g_ctx, enabled != 0);
    }
}

__attribute__((export_name("ig_wasm_force_redraw")))
void ig_wasm_force_redraw(void) {
    g_force_redraw = true;
    g_frame_dirty  = true;
}

__attribute__((export_name("ig_wasm_get_gpu_tier")))
uint32_t ig_wasm_get_gpu_tier(void) {
    if (g_ctx) return (uint32_t)ig_ctx_gpu_tier(g_ctx);
    return g_pending_gpu_tier >= 0 ? (uint32_t)g_pending_gpu_tier : (uint32_t)IG_GPU_TIER_FULL;
}

__attribute__((export_name("ig_wasm_toggle_theme")))
void ig_wasm_toggle_theme(void) {
    g_force_redraw = true;
    if (g_ctx) ig_theme_toggle(g_ctx);
}

__attribute__((export_name("ig_wasm_set_color_scheme")))
void ig_wasm_set_color_scheme(int is_dark) {
    g_pending_color_scheme = is_dark ? 1 : 0;
    g_force_redraw = true;
    if (g_ctx) {
        ig_theme_set_dark(g_ctx, is_dark != 0);
        g_last_synced_preset = (int)ig_theme_get_preset(g_ctx);
    }
}

__attribute__((export_name("ig_wasm_set_preset")))
void ig_wasm_set_preset(int preset) {
    if (preset < 0 || preset > 3) return;
    g_pending_preset = preset;
    g_force_redraw = true;
    if (g_ctx) {
        ig_theme_apply_preset(g_ctx, (ig_theme_preset_t)preset);
        g_last_synced_preset = preset;
    }
}

__attribute__((export_name("ig_wasm_set_zoom")))
void ig_wasm_set_zoom(float zoom) {
    float z = ig_clampf(zoom, 0.6f, 2.2f);
    wasm_wcache_invalidate();
    g_pending_zoom = z;
    g_force_redraw = true;
    g_a11y_force_sync = true;
    if (g_ctx) {
        ig_theme_set_zoom(g_ctx, z);
    }
}

__attribute__((export_name("ig_wasm_get_preset")))
uint32_t ig_wasm_get_preset(void) {
    return g_ctx ? (uint32_t)ig_theme_get_preset(g_ctx) : 0u;
}

__attribute__((export_name("ig_wasm_get_zoom")))
float ig_wasm_get_zoom(void) {
    const ig_theme_t *th = g_ctx ? ig_ctx_theme(g_ctx) : NULL;
    return th ? th->zoom : 1.0f;
}

#endif /* IG_WASM_EXPORTS_H */
