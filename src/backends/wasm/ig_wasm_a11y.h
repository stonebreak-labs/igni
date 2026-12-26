#ifndef IG_WASM_A11Y_H
#define IG_WASM_A11Y_H

/* ==================== Backend Vtable: Windows, Clipboard, URL & ARIA ==================== */

static __attribute__((noinline)) wasm_win_slot_t *find_wasm_win(ig_win_t h) {
    for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
        if (g_wins[i].active && ig_win_eq(g_wins[i].handle, h)) return &g_wins[i];
    }
    return NULL;
}

static ig_win_t wasm_active_input_win(void) {
    if (!ig_win_is_null(g_focused_win) && find_wasm_win(g_focused_win) != NULL) {
        return g_focused_win;
    }
    return g_primary_win;
}

static uint32_t wasm_count_active_wins(void) {
    uint32_t n = 0u;
    for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
        if (g_wins[i].active) n++;
    }
    return n;
}

static uint64_t wasm_now_ms(void *ud) {
    (void)ud;
    return (uint64_t)ig_wasm_js_now_ms();
}

static double wasm_now_ms_f64(void *ud) {
    (void)ud;
    return ig_wasm_js_now_ms();
}

static bool wasm_win_create(void *ud, ig_win_t win, const char *title, float w, float h, float dpi) {
    (void)ud; (void)title; (void)dpi;
    for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
        if (!g_wins[i].active) {
            memset(&g_wins[i], 0, sizeof(g_wins[i]));
            g_wins[i].active   = true;
            g_wins[i].is_popup = false;
            g_wins[i].handle   = win;
            g_wins[i].w        = w;
            g_wins[i].h        = h;
            if (!ig_win_is_null(g_primary_win)) {
                /* Secondary window opens as a floating viewport portal */
                g_wins[i].offset_x = floorf((g_vp_w - w) * 0.5f);
                g_wins[i].offset_y = floorf((g_vp_h - h) * 0.5f);
                if (g_wins[i].offset_x < 16.0f) g_wins[i].offset_x = 16.0f;
                if (g_wins[i].offset_y < 16.0f) g_wins[i].offset_y = 16.0f;
            }
            ig_render_plan_init(&g_wins[i].plan, ig_alloc_default());
            g_focused_win = win;
            g_force_redraw = true;
            return true;
        }
    }
    return false;
}

static bool wasm_popup_create(void *ud, ig_win_t win, ig_win_t parent_win,
                              ig_rect_t anchor, float w, float h) {
    (void)ud;
    for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
        if (!g_wins[i].active) {
            memset(&g_wins[i], 0, sizeof(g_wins[i]));
            g_wins[i].active     = true;
            g_wins[i].is_popup   = true;
            g_wins[i].handle     = win;
            g_wins[i].parent_win = parent_win;
            g_wins[i].anchor     = anchor;
            g_wins[i].w          = w;
            g_wins[i].h          = h;

            /* Viewport-clamped flip/slide popup portal positioning */
            wasm_win_slot_t *par = find_wasm_win(parent_win);
            float px = (par ? par->offset_x : 0.0f) + anchor.x;
            float py = (par ? par->offset_y : 0.0f) + anchor.y + anchor.h + 6.0f;
            if (py + h > g_vp_h - 8.0f) {
                py = (par ? par->offset_y : 0.0f) + anchor.y - h - 6.0f;
            }
            if (px + w > g_vp_w - 8.0f) px = g_vp_w - w - 8.0f;
            if (px < 8.0f) px = 8.0f;
            if (py < 8.0f) py = 8.0f;
            g_wins[i].offset_x = floorf(px);
            g_wins[i].offset_y = floorf(py);
            ig_render_plan_init(&g_wins[i].plan, ig_alloc_default());
            g_focused_win = win;
            g_force_redraw = true;
            return true;
        }
    }
    return false;
}

static void wasm_win_destroy(void *ud, ig_win_t win) {
    (void)ud;
    wasm_win_slot_t *s = find_wasm_win(win);
    if (!s) return;
    ig_render_plan_free(&s->plan);
    memset(s, 0, sizeof(*s));
    g_force_redraw = true;
    if (g_touch_win_active && ig_win_eq(g_touch_win, win)) {
        g_touch_win_active = false;
        g_touch_win = IG_WIN_NULL;
    }
    if (ig_win_eq(g_focused_win, win)) {
        g_focused_win = g_primary_win;
        for (int i = (int)WASM_MAX_WINS - 1; i >= 0; i--) {
            if (g_wins[i].active && !ig_win_eq(g_wins[i].handle, g_primary_win)) {
                g_focused_win = g_wins[i].handle;
                break;
            }
        }
    }
}

static void wasm_win_set_title(void *ud, ig_win_t win, const char *title) {
    (void)ud; (void)win;
    if (title) ig_wasm_set_title(title);
}

static void wasm_win_set_route(void *ud, ig_win_t win, const char *hash, const char *title) {
    (void)ud; (void)win;
    if (hash && hash[0]) ig_wasm_set_hash(hash);
    if (title && title[0]) ig_wasm_set_title(title);
}

static void wasm_router_sync_url(void *ud, ig_win_t win, const char *url_path,
                                 const char *title, uint8_t mode, bool replace) {
    (void)ud; (void)win;
    if (!g_ig_router_hooks_registered) return;
    const char *u = (url_path && url_path[0]) ? url_path : ((mode == 0u) ? "#/" : "/");
    const char *t = title ? title : "";
    size_t ulen = strlen(u);
    if (ulen >= sizeof(g_current_hash)) ulen = sizeof(g_current_hash) - 1u;
    memcpy(g_current_hash, u, ulen);
    g_current_hash[ulen] = '\0';
    ig_wasm_js_router_sync(g_current_hash, (uint32_t)ulen, t, (uint32_t)strlen(t),
                           (uint32_t)mode, replace ? 1u : 0u);
}

static void wasm_chunk_prefetch(void *ud, const char *chunk, const char *entry) {
    (void)ud;
    if (!g_ig_router_hooks_registered || !chunk || !chunk[0]) return;
    const char *e = entry ? entry : "";
    ig_wasm_js_chunk_prefetch(chunk, (uint32_t)strlen(chunk), e, (uint32_t)strlen(e));
}

static bool wasm_chunk_request(void *ud, const char *chunk, const char *entry, ig_mount_fn *out_fn) {
    (void)ud;
    if (!g_ig_router_hooks_registered || !chunk || !chunk[0]) return false;
    const char *e = entry ? entry : "";
    uint32_t fn_idx = ig_wasm_js_chunk_request(chunk, (uint32_t)strlen(chunk), e, (uint32_t)strlen(e));
    if (fn_idx != 0u) {
        if (out_fn) *out_fn = (ig_mount_fn)(uintptr_t)fn_idx;
        return true;
    }
    return false;
}

static bool wasm_clipboard_ensure(size_t need_bytes) {
    if (need_bytes > (size_t)WASM_CLIPBOARD_MAX_BYTES + 1u) {
        need_bytes = (size_t)WASM_CLIPBOARD_MAX_BYTES + 1u;
    }
    if (need_bytes <= g_clipboard_cap && g_clipboard_buf) return true;
    size_t ncap = g_clipboard_cap ? g_clipboard_cap : 4096u;
    while (ncap < need_bytes) {
        if (ncap >= ((size_t)WASM_CLIPBOARD_MAX_BYTES + 1u) / 2u) {
            ncap = (size_t)WASM_CLIPBOARD_MAX_BYTES + 1u;
            break;
        }
        ncap *= 2u;
    }
    char *nb = (char *)realloc(g_clipboard_buf, ncap);
    if (!nb) return false;
    g_clipboard_buf = nb;
    g_clipboard_cap = ncap;
    return true;
}

static bool wasm_clipboard_set(void *ud, const char *utf8, size_t len) {
    (void)ud;
    if (!utf8) len = 0u;
    size_t n = len > (size_t)WASM_CLIPBOARD_MAX_BYTES ? (size_t)WASM_CLIPBOARD_MAX_BYTES : len;
    if (!wasm_clipboard_ensure(n + 1u)) return false;
    if (n > 0u) memcpy(g_clipboard_buf, utf8, n);
    g_clipboard_buf[n] = '\0';
    g_clipboard_len = n;
    ig_wasm_js_clipboard_set(g_clipboard_buf, (uint32_t)n);
    return true;
}

static bool wasm_clipboard_get(void *ud, ig_str_buf_t *out) {
    (void)ud;
    if (!out) return false;
    if (!g_clipboard_buf || g_clipboard_len == 0u) return false;
    return ig_str_buf_set(out, g_clipboard_buf, g_clipboard_len);
}

__attribute__((export_name("ig_wasm_clipboard_alloc")))
char *ig_wasm_clipboard_alloc(uint32_t len) {
    if (len > (uint32_t)WASM_CLIPBOARD_MAX_BYTES) return NULL;
    if (!wasm_clipboard_ensure((size_t)len + 1u)) return NULL;
    return g_clipboard_buf;
}

__attribute__((export_name("ig_wasm_clipboard_set_incoming")))
void ig_wasm_clipboard_set_incoming(const char *ptr, uint32_t len) {
    size_t n = len > WASM_CLIPBOARD_MAX_BYTES ? (size_t)WASM_CLIPBOARD_MAX_BYTES : (size_t)len;
    if (!ptr || n == 0u) {
        g_clipboard_len = 0u;
        if (g_clipboard_buf) g_clipboard_buf[0] = '\0';
        return;
    }
    if (ptr == g_clipboard_buf) {
        if (n < g_clipboard_cap) {
            g_clipboard_buf[n] = '\0';
            g_clipboard_len = n;
        }
        return;
    }
    if (!wasm_clipboard_ensure(n + 1u)) return;
    memcpy(g_clipboard_buf, ptr, n);
    g_clipboard_buf[n] = '\0';
    g_clipboard_len = n;
}

__attribute__((export_name("ig_wasm_clipboard_read_ptr")))
const char *ig_wasm_clipboard_read_ptr(void) {
    return g_clipboard_buf ? g_clipboard_buf : "";
}

__attribute__((export_name("ig_wasm_clipboard_read_len")))
uint32_t ig_wasm_clipboard_read_len(void) {
    return (uint32_t)g_clipboard_len;
}

static bool wasm_open_url(void *ud, const char *url) {
    (void)ud;
    if (!ig_url_is_safe_href(url)) return false;
    return ig_wasm_js_open_url(url, (uint32_t)strlen(url)) != 0u;
}

static bool wasm_resolve_url(void *ud, const char *url, char *out_buf, uint32_t out_cap) {
    (void)ud;
    if (!url || !url[0] || !out_buf || out_cap < 2u) return false;
    if (!ig_url_is_safe_href(url)) return false;
    uint32_t n = ig_wasm_js_resolve_url(url, (uint32_t)strlen(url), out_buf, out_cap - 1u);
    if (n == 0u || n >= out_cap) return false;
    out_buf[n] = '\0';
    return true;
}

static void wasm_load_system_theme(ig_theme_t *theme, void *ud) {
    (void)ud;
    if (theme) theme->base_font_px = 15.0f; /* matches modern 15px desktop sans baseline */
}

static bool wasm_a11y_skips_child_text(ig_a11y_role_t role) {
    switch (role) {
        case IG_A11Y_ROLE_HEADING:
        case IG_A11Y_ROLE_BUTTON:
        case IG_A11Y_ROLE_CHECKBOX:
        case IG_A11Y_ROLE_SWITCH:
        case IG_A11Y_ROLE_RADIO:
        case IG_A11Y_ROLE_SLIDER:
        case IG_A11Y_ROLE_TEXTBOX:
        case IG_A11Y_ROLE_TAB:
        case IG_A11Y_ROLE_MENUITEM:
        case IG_A11Y_ROLE_PROGRESSBAR:
        case IG_A11Y_ROLE_IMAGE:
        case IG_A11Y_ROLE_LINK:
        case IG_A11Y_ROLE_COMBOBOX:
        case IG_A11Y_ROLE_SEPARATOR:
        case IG_A11Y_ROLE_CELL:
        case IG_A11Y_ROLE_TOOLTIP:
        case IG_A11Y_ROLE_ALERT:
        case IG_A11Y_ROLE_STATUS:
            return true;
        default:
            return false;
    }
}

static bool wasm_str_has_non_ws(const char *s) {
    if (!s) return false;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') return true;
    }
    return false;
}

static void wasm_walk_a11y_node(ig_node_t node, uint32_t sem_parent_raw,
                                bool skip_text, uint32_t depth, float ox, float oy,
                                uint32_t focused_raw, ig_str_buf_t *lbl_buf) {
    if (!g_ctx || ig_node_is_null(node) || depth >= 64u) return;

    if (!ig_node_is_visible(g_ctx, node)) return;

    ig_a11y_info_t info;
    if (!ig_a11y_get_info(g_ctx, node, &info)) return;
    if ((info.states & IG_A11Y_STATE_HIDDEN) != 0u) return;

    const ig_layout_out_t *lo = ig_node_get_rect_out(g_ctx, node);
    if (!lo) return;
    ig_rect_t rc = lo->rect;
    ig_rect_t vis = rc;
    bool clipped_out = false;
    if (depth > 0u) {
        if (rc.w <= 0.5f || rc.h <= 0.5f) return;
        if (!g_a11y_print_mode) {
            ig_rect_t vp_local = { -ox, -oy, g_vp_w, g_vp_h };
            vis = ig_rect_intersect(ig_rect_intersect(rc, lo->clip_rect), vp_local);
            if (vis.w <= 0.5f || vis.h <= 0.5f) {
                clipped_out = true;
                const ig_layout_in_t *li = ig_node_get_layout(g_ctx, node);
                bool clips_kids = li && (li->scroll_x || li->scroll_y || li->clip_overflow);
                if (clips_kids && node.raw != focused_raw) {
                    /* Keep focused descendant reachable if inside this clipped subtree?
                     * Focused node is scrolled into view on focus; cull off-screen clipped subtrees cleanly. */
                    return;
                }
            }
        }
    }

    uint32_t next_parent_raw = sem_parent_raw;
    bool next_skip_text = skip_text;
    bool emit_self = (!clipped_out || node.raw == focused_raw);
    ig_rect_t emit_rc = rc;

    if (info.role == IG_A11Y_ROLE_TEXT) {
        if (emit_self && !skip_text && wasm_str_has_non_ws(info.label)) {
            uint32_t llen = (uint32_t)strlen(info.label);
            ig_wasm_js_a11y_node(node.raw, sem_parent_raw, (uint32_t)info.role,
                                  info.states, 0u, 0.0f, 0.0f, 0.0f,
                                  info.label, llen, "", 0u, "", 0u,
                                  emit_rc.x + ox, emit_rc.y + oy, emit_rc.w, emit_rc.h);
        }
        return;
    }

    if (emit_self && info.role != IG_A11Y_ROLE_NONE && info.role != IG_A11Y_ROLE_WINDOW) {
        const char *lbl = "";
        uint32_t llen = 0u;
        if (wasm_str_has_non_ws(info.label)) {
            lbl  = info.label;
            llen = (uint32_t)strlen(lbl);
        } else if (ig_a11y_effective_label(g_ctx, node, lbl_buf) && lbl_buf->data && lbl_buf->len > 0u) {
            lbl  = lbl_buf->data;
            llen = (uint32_t)lbl_buf->len;
        }

        const char *vstr = (info.value_str && info.value_str[0]) ? info.value_str : "";
        uint32_t vlen = vstr[0] ? (uint32_t)strlen(vstr) : 0u;
        const char *href = (info.href && info.href[0]) ? info.href : "";
        uint32_t hlen = href[0] ? (uint32_t)strlen(href) : 0u;

        ig_wasm_js_a11y_node(node.raw, sem_parent_raw, (uint32_t)info.role,
                              info.states, (uint32_t)info.heading_level,
                              info.value_num, info.value_min, info.value_max,
                              lbl, llen, vstr, vlen, href, hlen,
                              emit_rc.x + ox, emit_rc.y + oy, emit_rc.w, emit_rc.h);

        next_parent_raw = node.raw;
        if (wasm_a11y_skips_child_text(info.role)) {
            next_skip_text = true;
        }
    }

    for (ig_node_t c = ig_node_first_child(g_ctx, node);
         !ig_node_is_null(c);
         c = ig_node_next_sibling(g_ctx, c)) {
        wasm_walk_a11y_node(c, next_parent_raw, next_skip_text, depth + 1u, ox, oy, focused_raw, lbl_buf);
    }
}

static void wasm_sync_a11y_tree(uint32_t focused_raw) {
    if (!g_ctx) return;
    ig_str_buf_t lbl_buf;
    ig_str_buf_init(&lbl_buf, ig_alloc_default());
    uint32_t kb = ig_focus_is_keyboard_mode(g_ctx) ? 1u : 0u;
    ig_wasm_js_a11y_begin(focused_raw, kb);

    wasm_win_slot_t *prim = find_wasm_win(g_primary_win);
    if (prim) {
        wasm_walk_a11y_node(ig_win_root(g_ctx, prim->handle), 0u, false, 0u,
                            prim->offset_x, prim->offset_y, focused_raw, &lbl_buf);
    }
    for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
        if (g_wins[i].active && !ig_win_eq(g_wins[i].handle, g_primary_win) && !g_wins[i].is_popup) {
            wasm_walk_a11y_node(ig_win_root(g_ctx, g_wins[i].handle), 0u, false, 0u,
                                g_wins[i].offset_x, g_wins[i].offset_y, focused_raw, &lbl_buf);
        }
    }
    for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
        if (g_wins[i].active && g_wins[i].is_popup) {
            wasm_walk_a11y_node(ig_win_root(g_ctx, g_wins[i].handle), 0u, false, 0u,
                                g_wins[i].offset_x, g_wins[i].offset_y, focused_raw, &lbl_buf);
        }
    }

    ig_wasm_js_a11y_end();
    ig_str_buf_free(&lbl_buf);
}

__attribute__((export_name("ig_wasm_a11y_activate")))
uint32_t ig_wasm_a11y_activate(uint32_t node_raw) {
    if (!g_ctx || node_raw == 0u) return 0u;
    ig_node_t n = { node_raw };
    bool ok = ig_a11y_perform_action(g_ctx, n, IG_A11Y_ACTION_ACTIVATE);
    if (ok) {
        g_force_redraw = true;
        g_a11y_force_sync = true;
    }
    return ok ? 1u : 0u;
}

__attribute__((export_name("ig_wasm_a11y_focus")))
uint32_t ig_wasm_a11y_focus(uint32_t node_raw) {
    if (!g_ctx || node_raw == 0u) return 0u;
    ig_node_t n = { node_raw };
    bool ok = ig_a11y_perform_action(g_ctx, n, IG_A11Y_ACTION_FOCUS);
    if (ok) {
        g_force_redraw = true;
        g_a11y_last_focus = ig_focus_get(g_ctx).raw;
        g_a11y_last_kb    = ig_focus_is_keyboard_mode(g_ctx) ? 1u : 0u;
    }
    return ok ? 1u : 0u;
}

__attribute__((export_name("ig_wasm_skip_to_main")))
uint32_t ig_wasm_skip_to_main(void) {
    if (!g_ctx || ig_win_is_null(g_primary_win)) return 0u;
    bool ok = ig_focus_skip_to_main(g_ctx, g_primary_win);
    if (ok) {
        g_force_redraw = true;
        g_a11y_force_sync = true;
    }
    return ok ? 1u : 0u;
}

static void wasm_sync_a11y(void *ud, const ig_a11y_change_t *changes, uint32_t count) {
    (void)ud; (void)changes; (void)count;
    if (g_ctx) wasm_sync_a11y_tree(ig_focus_get(g_ctx).raw);
}

#endif /* IG_WASM_A11Y_H */
