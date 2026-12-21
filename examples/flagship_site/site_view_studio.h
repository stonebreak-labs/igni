#ifndef IGNITE_FLAGSHIP_SITE_VIEW_STUDIO_H
#define IGNITE_FLAGSHIP_SITE_VIEW_STUDIO_H

#include "site_state.h"

/* ==================== Section 6: Real Live Token, Audit & Causal Trace Studio (#/studio) ==================== */

static void studio_compute_status(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    const char *fname = iui_sig_get_str(ctx, app->studio_active_file);
    uint32_t lines = 0u, bytes = 0u, ln = 1u, col = 1u;
    if (iui_doc_is_alive(ctx, app->studio_doc)) {
        (void)iui_sig_get_i32(ctx, iui_doc_version_sig(ctx, app->studio_doc));
        lines = iui_doc_line_count(ctx, app->studio_doc);
        bytes = iui_doc_len(ctx, app->studio_doc);
        iui_doc_loc_t loc = iui_doc_pos_to_loc(ctx, app->studio_doc, iui_doc_cursor(ctx, app->studio_doc));
        ln  = loc.line + 1u;
        col = loc.col_chars + 1u;
    }
    const iui_theme_t  *th  = iui_ctx_theme(ctx);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    iui_str_fmt(out, "%s  -  Ln %u, Col %u  -  %u lines (%u B)  -  Font %.0fpx  -  Radius %.0fpx  -  Nodes: %u",
                fname ? fname : "examples/hello_app/main.c", ln, col, lines, bytes,
                (double)(tok ? tok->rem_px : 15.0f),
                (double)(th ? th->corner_radius : 8.0f),
                iui_node_alive_count(ctx));
}

static void studio_compute_wcag_pri(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    (void)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    iui_rgba_t card = iui_rgba_over(tok->surface_card, tok->surface_base);
    float cr = iui_wcag_contrast(iui_rgba_over(tok->fg_primary, card), card);
    iui_str_fmt(out, "%.2f:1 (%s)", (double)cr, cr >= 7.0f ? "AAA" : "AA");
}

static void studio_compute_wcag_acc(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    (void)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    iui_rgba_t card = iui_rgba_over(tok->surface_card, tok->surface_base);
    float cr = iui_wcag_contrast(iui_rgba_over(tok->accent_fg, card), card);
    iui_str_fmt(out, "%.2f:1 (%s)", (double)cr, cr >= 4.5f ? "AA+" : "LOW");
}

static void studio_compute_wcag_btn(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    (void)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    float cr = iui_wcag_contrast(tok->accent_on, tok->accent);
    iui_str_fmt(out, "%.2f:1 (%s)", (double)cr, cr >= 4.5f ? "AA+" : "LOW");
}

/* ── Live Token Workbench Callbacks & Reactive Effects ── */

static void studio_on_preset_carbon(iui_ev_t *ev, void *ud)    { (void)ud; iui_theme_apply_preset(ev->ctx, IUI_PRESET_IGNITE_CARBON); }
static void studio_on_preset_indigo(iui_ev_t *ev, void *ud)    { (void)ud; iui_theme_apply_preset(ev->ctx, IUI_PRESET_STUDIO_INDIGO); }
static void studio_on_preset_alabaster(iui_ev_t *ev, void *ud) { (void)ud; iui_theme_apply_preset(ev->ctx, IUI_PRESET_ALABASTER_LIGHT); }
static void studio_on_preset_paper(iui_ev_t *ev, void *ud)     { (void)ud; iui_theme_apply_preset(ev->ctx, IUI_PRESET_WARM_PAPER); }

static void studio_on_reset_tokens(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    app->studio_syncing_theme = true;
    IUI_BATCH(ev->ctx) {
        iui_sig_set_f32(ev->ctx, app->studio_font_px, 15.0f);
        iui_sig_set_f32(ev->ctx, app->studio_radius_px, 8.0f);
        iui_sig_set_i32(ev->ctx, app->zoom_idx_sig, 0);
    }
    iui_theme_set_zoom(ev->ctx, 1.0f);
    iui_theme_set_base_font(ev->ctx, 15.0f);
    iui_theme_set_corner_radius(ev->ctx, 8.0f);
    app->studio_syncing_theme = false;
    if (app->toasts) iui_toast_push(app->toasts, "Reset font (15px) and corner radius (8px)", IUI_TONE_ACCENT, 1500u);
}

static void studio_theme_sync_effect(iui_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    if (app->studio_syncing_theme) return;
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    const iui_theme_t  *th  = iui_ctx_theme(ctx);
    if (!tok || !th) return;
    float eff_px  = iui_clampf(roundf(tok->rem_px), 12.0f, 24.0f);
    float eff_rad = iui_clampf(th->corner_radius, 2.0f, 14.0f);
    app->studio_syncing_theme = true;
    IUI_UNTRACK(ctx) {
        if (fabsf(iui_sig_get_f32(ctx, app->studio_font_px) - eff_px) > 0.1f) {
            iui_sig_set_f32(ctx, app->studio_font_px, eff_px);
        }
        if (fabsf(iui_sig_get_f32(ctx, app->studio_radius_px) - eff_rad) > 0.1f) {
            iui_sig_set_f32(ctx, app->studio_radius_px, eff_rad);
        }
    }
    app->studio_syncing_theme = false;
}

static void studio_font_effect(iui_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    float px = iui_sig_get_f32(ctx, app->studio_font_px);
    if (app->studio_syncing_theme) return;
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (tok && fabsf(px - tok->rem_px) > 0.45f) {
        app->studio_syncing_theme = true;
        iui_theme_set_zoom(ctx, 1.0f);
        iui_theme_set_base_font(ctx, px);
        IUI_UNTRACK(ctx) { iui_sig_set_i32(ctx, app->zoom_idx_sig, 0); }
        app->studio_syncing_theme = false;
    }
}

static void studio_radius_effect(iui_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    float rad = iui_sig_get_f32(ctx, app->studio_radius_px);
    if (app->studio_syncing_theme) return;
    const iui_theme_t *th = iui_ctx_theme(ctx);
    if (th && fabsf(rad - th->corner_radius) > 0.15f) {
        app->studio_syncing_theme = true;
        iui_theme_set_corner_radius(ctx, rad);
        app->studio_syncing_theme = false;
    }
}

/* ── Real Causal Trace Ring Reader & Formatter ── */

static void studio_refresh_trace_snapshot(iui_ctx_t *ctx, site_app_t *app) {
    if (!ctx || !app) return;
    uint32_t cnt = iui_trace_count(ctx);
    uint64_t tot = iui_trace_total(ctx);

    char sum[128];
    snprintf(sum, sizeof(sum), "Captured %u buffered events (%llu total since Studio opened)",
             cnt, (unsigned long long)tot);

    iui_str_buf_t txt;
    iui_str_buf_init(&txt, iui_alloc_default());
    if (cnt == 0u) {
        iui_str_buf_append_cstr(&txt, "No trace events yet. Interact with any preset, slider, or editor above and click Refresh Trace.");
    } else {
        uint32_t start = cnt > 20u ? (cnt - 20u) : 0u;
        for (uint32_t i = cnt; i > start; i--) {
            iui_trace_ev_t ev;
            if (!iui_trace_get(ctx, i - 1u, &ev)) continue;
            char line[160];
            if (ev.kind == IUI_TRACE_SIGNAL_WRITE) {
                snprintf(line, sizeof(line), "#%04llu  %-14s  sig=0x%08x  kind=%u subs=%u ver=%llu\n",
                         (unsigned long long)ev.seq, iui_trace_kind_name(ev.kind),
                         ev.handle_raw, ev.a, ev.b, (unsigned long long)ev.c);
            } else if (ev.kind == IUI_TRACE_NODE_DIRTY) {
                snprintf(line, sizeof(line), "#%04llu  %-14s  node=0x%08x mask=0x%x\n",
                         (unsigned long long)ev.seq, iui_trace_kind_name(ev.kind),
                         ev.handle_raw, ev.a);
            } else if (ev.kind == IUI_TRACE_LAYOUT_SOLVE) {
                snprintf(line, sizeof(line), "#%04llu  %-14s  win=0x%08x  visits=%u hits=%u pass=%llu\n",
                         (unsigned long long)ev.seq, iui_trace_kind_name(ev.kind),
                         ev.handle_raw, ev.a, ev.b, (unsigned long long)ev.c);
            } else {
                snprintf(line, sizeof(line), "#%04llu  %-14s  win=0x%08x  cmds=%u frame=%llu\n",
                         (unsigned long long)ev.seq, iui_trace_kind_name(ev.kind),
                         ev.handle_raw, ev.a, (unsigned long long)ev.c);
            }
            iui_str_buf_append_cstr(&txt, line);
        }
    }

    IUI_BATCH(ctx) {
        iui_sig_set_str(ctx, app->studio_trace_summary, sum);
        iui_sig_set_str(ctx, app->studio_trace_text, iui_str_buf_cstr(&txt));
    }
    iui_str_buf_free(&txt);
}

static void studio_on_trace_refresh(iui_ev_t *ev, void *ud) {
    studio_refresh_trace_snapshot(ev->ctx, (site_app_t *)ud);
}

static void studio_on_trace_clear(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_trace_clear(ev->ctx);
    studio_refresh_trace_snapshot(ev->ctx, app);
    if (app->toasts) iui_toast_push(app->toasts, "Cleared causal trace ring buffer", IUI_TONE_DEFAULT, 1400u);
}

static void studio_on_trace_copy_json(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_str_buf_t jbuf;
    iui_str_buf_init(&jbuf, iui_alloc_default());
    if (iui_trace_write_json(ev->ctx, &jbuf)) {
        iui_clipboard_set(ev->ctx, iui_str_buf_cstr(&jbuf), jbuf.len);
        if (app->toasts) iui_toast_push(app->toasts, "Copied causal trace JSON to clipboard", IUI_TONE_SUCCESS, 1600u);
    }
    iui_str_buf_free(&jbuf);
}

/* ── Real Live Scene Audit Handler ── */

static void studio_run_live_audit(iui_ctx_t *ctx, site_app_t *app, bool push_toast) {
    if (!ctx || !app) return;
    (void)iui_layout_solve(ctx, app->win);

    double t0 = site_now_ms_f64(ctx);
    iui_audit_report_t rep;
    iui_audit_report_init(&rep, iui_alloc_default());
    bool pass = iui_audit_window(ctx, app->win, &rep);
    double elapsed_ms = site_now_ms_f64(ctx) - t0;
    if (elapsed_ms < 0.001) elapsed_ms = 0.001;

    iui_str_buf_t jbuf;
    iui_str_buf_init(&jbuf, iui_alloc_default());
    (void)iui_audit_write_json(&rep, &jbuf);

    char b_badge[48], b_sum[160];
    snprintf(b_badge, sizeof(b_badge), "%s - %u issues", pass ? "PASS" : "FAIL", rep.count);
    snprintf(b_sum, sizeof(b_sum), "Live iui_audit_window(): %u nodes checked, %u issues in %.2f ms",
             rep.nodes_checked, rep.count, elapsed_ms);

    IUI_BATCH(ctx) {
        iui_sig_set_str(ctx, app->studio_audit_badge, b_badge);
        iui_sig_set_i32(ctx, app->studio_audit_tone, (int32_t)(pass ? IUI_TONE_SUCCESS : IUI_TONE_WARNING));
        iui_sig_set_str(ctx, app->studio_audit_summary, b_sum);
        iui_sig_set_str(ctx, app->studio_audit_json, iui_str_buf_cstr(&jbuf));
    }

    if (push_toast && app->toasts) {
        iui_toast_push(app->toasts, b_sum, pass ? IUI_TONE_SUCCESS : IUI_TONE_WARNING, 1800u);
    }

    iui_str_buf_free(&jbuf);
    iui_audit_report_free(&rep);
}

static void studio_on_run_audit(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_run_live_audit(ev->ctx, app, true);
    studio_refresh_trace_snapshot(ev->ctx, app);
}

static void studio_on_copy_audit_json(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    const char *js = iui_sig_get_str(ev->ctx, app->studio_audit_json);
    if (js && js[0]) {
        iui_clipboard_set(ev->ctx, js, strlen(js));
        if (app->toasts) iui_toast_push(app->toasts, "Copied live audit JSON to clipboard", IUI_TONE_SUCCESS, 1600u);
    }
}

/* ── Real Source Browser & Editor Actions ── */

static void studio_load_file_by_idx(iui_ctx_t *ctx, site_app_t *app, uint32_t fidx) {
    if (fidx >= SITE_STUDIO_FILE_COUNT) fidx = 0u;
    const site_studio_file_t *f = site_get_studio_file(fidx);
    if (!f) return;
    IUI_BATCH(ctx) {
        iui_sig_set_i32(ctx, app->studio_file_idx, (int32_t)fidx);
        iui_sig_set_i32(ctx, app->studio_tree_sel, (int32_t)f->id);
        iui_sig_set_str(ctx, app->studio_active_file, f->path);
        if (iui_doc_is_alive(ctx, app->studio_doc)) {
            iui_doc_set_text(ctx, app->studio_doc, f->source, strlen(f->source));
            iui_doc_set_cursor(ctx, app->studio_doc, 0u, false);
        }
    }
    if (iui_node_is_alive(ctx, app->studio_editor_node)) {
        iui_node_set_scroll(ctx, app->studio_editor_node, 0.0f, 0.0f);
    }
}

static void studio_on_tree_activate(iui_ctx_t *ctx, uint32_t item_id, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    for (uint32_t i = 0u; i < SITE_STUDIO_FILE_COUNT; i++) {
        const site_studio_file_t *f = site_get_studio_file(i);
        if (f && f->id == item_id) {
            studio_load_file_by_idx(ctx, app, i);
            studio_refresh_trace_snapshot(ctx, app);
            if (app->toasts) {
                char tmsg[80];
                snprintf(tmsg, sizeof(tmsg), "Opened %s", f->path);
                iui_toast_push(app->toasts, tmsg, IUI_TONE_ACCENT, 1500u);
            }
            return;
        }
    }
}

static void studio_menu_copy(iui_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_str_buf_t tmp;
    iui_str_buf_init(&tmp, iui_alloc_default());
    if (iui_doc_get_text(ctx, app->studio_doc, &tmp)) {
        iui_clipboard_set(ctx, iui_str_buf_cstr(&tmp), tmp.len);
        if (app->toasts) iui_toast_push(app->toasts, "Copied active editor buffer", IUI_TONE_SUCCESS, 1500u);
    }
    iui_str_buf_free(&tmp);
}
static void studio_menu_undo(iui_ctx_t *ctx, void *ud) { (void)iui_doc_undo(ctx, ((site_app_t *)ud)->studio_doc); }
static void studio_menu_redo(iui_ctx_t *ctx, void *ud) { (void)iui_doc_redo(ctx, ((site_app_t *)ud)->studio_doc); }
static void studio_menu_split_reset(iui_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IUI_BATCH(ctx) {
        iui_sig_set_f32(ctx, app->studio_h_split, 0.28f);
        iui_sig_set_f32(ctx, app->studio_v_split, 0.56f);
    }
}
static void studio_menu_inspector(iui_ctx_t *ctx, void *ud) { (void)ctx; iui_inspector_toggle(((site_app_t *)ud)->inspector); }
static void studio_menu_hints(iui_ctx_t *ctx, void *ud)     { (void)ctx; iui_hints_toggle(((site_app_t *)ud)->hints); }

static void studio_on_undo_btn(iui_ev_t *ev, void *ud) { studio_menu_undo(ev->ctx, ud); }
static void studio_on_redo_btn(iui_ev_t *ev, void *ud) { studio_menu_redo(ev->ctx, ud); }
static void studio_on_copy_btn(iui_ev_t *ev, void *ud) { studio_menu_copy(ev->ctx, ud); }

static void studio_open_cmenu_at(site_app_t *app, float x, float y, bool use_anchor) {
    static iui_menu_item_t k_sub_tools[2];
    static iui_menu_item_t k_root_menu[5];

    k_sub_tools[0] = (iui_menu_item_t){
        .label = "Element Inspector", .shortcut = "Ctrl+Shift+I", .icon = IUI_ICON_EYE,
        .on_select = studio_menu_inspector, .ud = app,
    };
    k_sub_tools[1] = (iui_menu_item_t){
        .label = "Vimium Hints", .shortcut = "Ctrl+J", .icon = IUI_ICON_ZAP,
        .on_select = studio_menu_hints, .ud = app,
    };

    k_root_menu[0] = (iui_menu_item_t){
        .label = "Copy Buffer", .shortcut = "Ctrl+C", .icon = IUI_ICON_COPY,
        .on_select = studio_menu_copy, .ud = app,
    };
    k_root_menu[1] = (iui_menu_item_t){
        .label = "Undo Edit", .shortcut = "Ctrl+Z", .icon = IUI_ICON_CHEVRON_LEFT,
        .on_select = studio_menu_undo, .ud = app,
    };
    k_root_menu[2] = (iui_menu_item_t){
        .label = "Redo Edit", .shortcut = "Ctrl+Y", .icon = IUI_ICON_CHEVRON_RIGHT,
        .on_select = studio_menu_redo, .ud = app,
    };
    k_root_menu[3] = (iui_menu_item_t){
        .label = "DevTools", .icon = IUI_ICON_SLIDERS,
        .children = k_sub_tools, .child_count = 2u,
    };
    k_root_menu[4] = (iui_menu_item_t){
        .label = "Reset Splits", .icon = IUI_ICON_LAYERS,
        .on_select = studio_menu_split_reset, .ud = app,
    };

    if (use_anchor) {
        iui_context_menu_open_at_node(app->cmenu, app->studio_menu_anchor, k_root_menu, 5u);
    } else {
        iui_context_menu_open(app->cmenu, x, y, k_root_menu, 5u);
    }
}

static void studio_on_menu_btn(iui_ev_t *ev, void *ud) {
    studio_open_cmenu_at((site_app_t *)ud, ev->x, ev->y, true);
    ev->stop_propagation = true;
}

static void studio_on_right_click(iui_ev_t *ev, void *ud) {
    if (ev->button == 2u) {
        studio_open_cmenu_at((site_app_t *)ud, ev->x, ev->y, false);
        ev->stop_propagation = true;
    }
}

static void studio_on_inspector_btn(iui_ev_t *ev, void *ud) { (void)ev; iui_inspector_toggle(((site_app_t *)ud)->inspector); }

/* ── Honestly Labeled 100,000-Row O(visible) Virtualization Benchmark ── */

static uint64_t studio_vlist_key(uint32_t index, void *ud) {
    (void)ud;
    return (uint64_t)index + 1u;
}

static void studio_vlist_mount_row(iui_ctx_t *ctx, iui_node_t row_container, uint32_t index, uint64_t key, void *ud) {
    (void)key; (void)ud;
    char line[96];
    snprintf(line, sizeof(line), "Row #%06u / 100,000  -  O(visible) virtualized SoA row slot", index);
    IUI_MOUNT(ctx, row_container) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                        .gap = iui_rem(0.5f), .pad = iui_pad_trbl_rem(0.18f, 1.15f, 0.18f, 0.65f),
                        .w = iui_auto(), .min_w = iui_pct(100.0f), .h = iui_pct(100.0f) },
            .style  = { .border_tok = IUI_TOK_BORDER_SUBTLE, .border_w = 1.0f },
            .role   = IUI_A11Y_ROLE_LISTITEM, .a11y_label = line,
        }) {
            iui_node_t lt = IUI_TEXT(line, &(iui_text_t){ .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_PRIMARY });
            iui_layout_in_t ltli = *iui_node_get_layout(ctx, lt);
            ltli.flex_shrink = 0.0f;
            iui_node_set_layout(ctx, lt, &ltli);
        }
    }
}

static void studio_on_vlist_scroll(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !app->studio_vlist_rt) return;
    char info[128];
    snprintf(info, sizeof(info), "Virtualization benchmark: %u mounted row slots out of 100,000 rows (top #%06u)",
             iui_virtual_list_mounted_count(app->studio_vlist_rt),
             iui_virtual_list_first_visible(app->studio_vlist_rt));
    iui_sig_set_str(ev->ctx, app->studio_vlist_info, info);
}

/* ── Bottom Tab Panels (0: Causal Trace, 1: Live Audit, 2: 100k VList Bench) ── */

static void studio_mount_trace_panel(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IUI_MOUNT(ctx, parent) {
        IUI_SCROLL(&(iui_scroll_t){ .scroll_y = true, .fill = true, .pad = iui_pad_trbl_rem(0.45f, 1.05f, 0.55f, 0.45f) }) {
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.45f), .w = iui_pct(100.0f) }) {
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                    IUI_TEXT_BIND(app->studio_trace_summary, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .wrap = true }) {
                        IUI_BUTTON(&(iui_btn_t){ .label = "Refresh Trace", .icon = IUI_ICON_ZAP, .variant = IUI_BTN_TINTED, .on_click = studio_on_trace_refresh, .ud = app });
                        IUI_BUTTON(&(iui_btn_t){ .label = "Clear Trace", .icon = IUI_ICON_CLOSE, .variant = IUI_BTN_SURFACE, .on_click = studio_on_trace_clear, .ud = app });
                        IUI_BUTTON(&(iui_btn_t){ .label = "Copy JSON", .a11y_label = "Copy causal trace JSON", .icon = IUI_ICON_COPY, .variant = IUI_BTN_GHOST, .on_click = studio_on_trace_copy_json, .ud = app });
                    }
                }
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f),
                                .pad = iui_pad_xy_rem(0.75f, 0.55f), .scroll_x = true, .clip_overflow = true },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.45f },
                }) {
                    IUI_TEXT_BIND(app->studio_trace_text, &(iui_text_t){
                        .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_PRIMARY, .monospace = true, .selectable = true,
                    });
                }
            }
        }
    }
}

static void studio_mount_audit_panel(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IUI_MOUNT(ctx, parent) {
        IUI_SCROLL(&(iui_scroll_t){ .scroll_y = true, .fill = true, .pad = iui_pad_trbl_rem(0.45f, 1.05f, 0.55f, 0.45f) }) {
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.45f), .w = iui_pct(100.0f) }) {
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_y = IUI_CENTER, .wrap = true }) {
                        IUI_BADGE(&(iui_badge_t){ .label_sig = app->studio_audit_badge, .tone_sig = app->studio_audit_tone });
                        IUI_TEXT_BIND(app->studio_audit_summary, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                    }
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .wrap = true }) {
                        IUI_BUTTON(&(iui_btn_t){ .label = "Run Audit", .a11y_label = "Run live Studio scene audit", .icon = IUI_ICON_CHECK, .variant = IUI_BTN_SOLID, .on_click = studio_on_run_audit, .ud = app });
                        IUI_BUTTON(&(iui_btn_t){ .label = "Copy Audit JSON", .icon = IUI_ICON_COPY, .variant = IUI_BTN_SURFACE, .on_click = studio_on_copy_audit_json, .ud = app });
                    }
                }
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f),
                                .pad = iui_pad_xy_rem(0.75f, 0.55f), .scroll_x = true, .clip_overflow = true },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.45f },
                }) {
                    IUI_TEXT_BIND(app->studio_audit_json, &(iui_text_t){
                        .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_PRIMARY, .monospace = true, .selectable = true,
                    });
                }
            }
        }
    }
}

static void studio_mount_vlist_panel(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IUI_MOUNT(ctx, parent) {
        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.35f), .fill = true, .w = iui_pct(100.0f) }) {
            IUI_TEXT_BIND(app->studio_vlist_info, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
            iui_vlist_nodes_t vl = iui_build_vlist(ctx, &(iui_vlist_t){
                .total_count    = app->studio_vlist_total,
                .selected_index = app->studio_vlist_sel,
                .row_height_rem = 2.0f,
                .overscan       = 4u,
                .fill           = true,
                .w              = iui_pct(100.0f),
                .a11y_label     = "100,000-row O(visible) virtualization benchmark",
                .key_fn         = studio_vlist_key,
                .mount_row      = studio_vlist_mount_row,
                .ud             = app,
            });
            app->studio_vlist_rt = vl.vl;
            if (!iui_node_is_null(vl.scroll_box)) {
                iui_node_on(ctx, vl.scroll_box, IUI_EV_SCROLL, false, studio_on_vlist_scroll, app);
            }
        }
    }
}

/* ── Shared Token Workbench Controls Helper ── */

static void studio_mount_token_workbench(iui_ctx_t *ctx, site_app_t *app, bool show_heading) {
    iui_ctx_t *_iui_ctx = ctx;
    if (show_heading) {
        IUI_TEXT("THEME & TOKEN WORKBENCH", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true });
    }
    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.25f), .wrap = true, .w = iui_pct(100.0f) }) {
        static const char *const k_plbl[4] = { "Carbon", "Indigo", "Alabaster", "Paper" };
        static const char *const k_pa11y[4] = {
            "Preset Ignite Carbon", "Preset Studio Indigo",
            "Preset Alabaster Light", "Preset Warm Paper"
        };
        static const iui_ev_fn k_pfns[4] = {
            studio_on_preset_carbon, studio_on_preset_indigo,
            studio_on_preset_alabaster, studio_on_preset_paper
        };
        for (uint32_t pi = 0u; pi < 4u; pi++) {
            iui_node_t pb = IUI_BUTTON(&(iui_btn_t){
                .label = k_plbl[pi], .a11y_label = k_pa11y[pi],
                .variant = IUI_BTN_SURFACE, .on_click = k_pfns[pi], .ud = app,
            });
            iui_layout_in_t pli = *iui_node_get_layout(ctx, pb);
            pli.pad = iui_pad_xy_rem(0.45f, 0.28f);
            iui_node_set_layout(ctx, pb, &pli);
        }
    }
    IUI_SLIDER(&(iui_slider_t){
        .label = "Font Scale", .value = app->studio_font_px,
        .min_val = 12.0f, .max_val = 24.0f, .step = 1.0f,
    });
    IUI_SLIDER(&(iui_slider_t){
        .label = "Corner Radius", .value = app->studio_radius_px,
        .min_val = 2.0f, .max_val = 14.0f, .step = 1.0f,
    });
    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.20f), .w = iui_pct(100.0f) }) {
        IUI_KV_ROW(&(iui_kv_row_t){ .key = "Primary Ink",  .value_sig = app->studio_wcag_pri, .tone = IUI_TONE_SUCCESS });
        IUI_KV_ROW(&(iui_kv_row_t){ .key = "Accent Ink",   .value_sig = app->studio_wcag_acc, .tone = IUI_TONE_ACCENT });
        IUI_KV_ROW(&(iui_kv_row_t){ .key = "Solid Button", .value_sig = app->studio_wcag_btn, .tone = IUI_TONE_DEFAULT });
    }
    IUI_BUTTON(&(iui_btn_t){
        .label = "Reset Tokens", .a11y_label = "Reset font scale and corner radius to defaults",
        .variant = IUI_BTN_GHOST, .on_click = studio_on_reset_tokens, .ud = app,
    });
}

static void studio_cleanup_trace(void *ud) {
    iui_ctx_t *ctx = (iui_ctx_t *)ud;
    if (ctx) iui_trace_set_enabled(ctx, false);
}

static void studio_mount_section(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    float win_w = 1280.0f, win_h = 800.0f;
    iui_win_size(ctx, app->win, &win_w, &win_h);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    const iui_theme_t  *th  = iui_ctx_theme(ctx);
    iui_bp_t bp = iui_breakpoint(tok, win_w);
    bool compact = (bp <= IUI_BP_MD) || (win_h < iui_rem_px(tok, 42.0f));

    /* Sync sliders to current live theme (including navbar Aa zoom / --font-size) */
    if (th && tok) {
        app->studio_syncing_theme = true;
        iui_sig_set_f32(ctx, app->studio_font_px, iui_clampf(roundf(tok->rem_px), 12.0f, 24.0f));
        iui_sig_set_f32(ctx, app->studio_radius_px, iui_clampf(th->corner_radius, 2.0f, 14.0f));
        app->studio_syncing_theme = false;
    }

    /* Enable real causal trace ring buffer while Studio is mounted; auto-disable on unmount */
    iui_trace_set_enabled(ctx, true);
    iui_on_cleanup(ctx, studio_cleanup_trace, ctx);

    /* Reactive effects syncing Studio sliders <-> live theme tokens (bidirectional, zero loop) */
    (void)iui_effect_create(ctx, studio_theme_sync_effect, app);
    (void)iui_effect_create(ctx, studio_font_effect, app);
    (void)iui_effect_create(ctx, studio_radius_effect, app);

    static const char *const k_btabs[3] = { "Causal Trace", "Live Audit", "100k VList Bench" };

    IUI_MOUNT(ctx, parent) {
        if (compact) {
            IUI_SCROLL(&(iui_scroll_t){
                .scroll_y = true, .fill = true,
                .pad = iui_pad_trbl_rem(0.55f, 1.05f, 1.0f, 0.55f),
            }) {
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.65f), .w = iui_pct(100.0f) }) {
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.40f), .align_y = IUI_CENTER, .wrap = true }) {
                            IUI_ICON(IUI_ICON_TERMINAL, &(iui_icon_spec_t){ .size_rem = 1.05f, .fg_tok = IUI_TOK_ACCENT_FG });
                            IUI_TEXT("Developer Studio", &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY });
                        }
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .wrap = true }) {
                            IUI_BUTTON(&(iui_btn_t){ .label = "Audit", .a11y_label = "Run live Studio scene audit", .icon = IUI_ICON_CHECK, .variant = IUI_BTN_SOLID, .on_click = studio_on_run_audit, .ud = app });
                            app->studio_menu_anchor = IUI_BUTTON(&(iui_btn_t){ .label = "Actions", .icon = IUI_ICON_MENU, .variant = IUI_BTN_SURFACE, .on_click = studio_on_menu_btn, .ud = app });
                            IUI_BUTTON(&(iui_btn_t){ .label = "Inspect", .a11y_label = "Toggle Element Inspector", .icon = IUI_ICON_EYE, .variant = IUI_BTN_GHOST, .on_click = studio_on_inspector_btn, .ud = app });
                        }
                    }

                    IUI_CARD(&(iui_card_t){ .title = "Token Workbench", .elev = IUI_ELEV_1, .gap = iui_rem(0.50f) }) {
                        studio_mount_token_workbench(ctx, app, false);
                    }

                    IUI_CARD(&(iui_card_t){ .title = "v0.1.0 C11 Examples", .elev = IUI_ELEV_1 }) {
                        IUI_TREE(&(iui_tree_t){
                            .items = app->studio_tree_items, .count = 6u,
                            .selected_id = app->studio_tree_sel, .h = iui_rem(15.5f),
                            .w = iui_pct(100.0f), .a11y_label = "Example source browser",
                            .on_activate = studio_on_tree_activate, .ud = app,
                        });
                    }

                    IUI_CARD(&(iui_card_t){ .title = "C11 Editor", .elev = IUI_ELEV_1, .gap = iui_rem(0.45f) }) {
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .wrap = true }) {
                            IUI_BUTTON(&(iui_btn_t){ .label = "Undo", .variant = IUI_BTN_SURFACE, .on_click = studio_on_undo_btn, .ud = app });
                            IUI_BUTTON(&(iui_btn_t){ .label = "Redo", .variant = IUI_BTN_SURFACE, .on_click = studio_on_redo_btn, .ud = app });
                            IUI_BUTTON(&(iui_btn_t){ .label = "Copy", .icon = IUI_ICON_COPY, .variant = IUI_BTN_GHOST, .on_click = studio_on_copy_btn, .ud = app });
                        }
                        app->studio_editor_node = IUI_CODE_EDITOR(&(iui_editor_t){
                            .doc = app->studio_doc, .lang = IUI_LANG_C11, .line_numbers = true,
                            .w = iui_pct(100.0f), .h = iui_rem(13.0f), .a11y_label = "Studio C11 code editor",
                        });
                    }

                    IUI_CARD(&(iui_card_t){ .title = "Live Diagnostics", .elev = IUI_ELEV_1, .gap = iui_rem(0.50f) }) {
                        IUI_TABS(&(iui_tabs_t){
                            .labels = k_btabs, .count = 3u, .active = app->studio_bottom_tab,
                            .a11y_label = "Studio diagnostic tabs",
                        });
                        IUI_BOX(&(iui_box_t){ .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f), .h = iui_rem(11.0f) } }) {
                            IUI_SWITCH(app->studio_bottom_tab) {
                                IUI_MATCH(0, studio_mount_trace_panel, app);
                                IUI_MATCH(1, studio_mount_audit_panel, app);
                                IUI_MATCH(2, studio_mount_vlist_panel, app);
                                IUI_MATCH_DEFAULT(studio_mount_trace_panel, app);
                            }
                        }
                    }

                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                    .pad = iui_pad_xy_rem(0.75f, 0.35f), .w = iui_pct(100.0f) },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                    .border_w = 1.0f, .radius_rem = 0.45f },
                    }) {
                        IUI_TEXT_BIND(app->studio_status_txt,
                                      &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true, .overflow = IUI_TEXT_ELLIPSIS });
                    }
                }
            }
        } else {
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .fill = true, .pad = iui_pad_xy_rem(0.75f, 0.55f), .gap = iui_rem(0.55f) },
                .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Ignite Developer Studio",
            }) {
                /* Studio Action Bar */
                iui_node_t act_bar = IUI_NODE_NULL;
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                    act_bar = iui_builder_parent(ctx);
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_y = IUI_CENTER, .wrap = true }) {
                        IUI_ICON(IUI_ICON_TERMINAL, &(iui_icon_spec_t){ .size_rem = 1.1f, .fg_tok = IUI_TOK_ACCENT_FG });
                        IUI_TEXT("Developer Studio", &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY });
                        IUI_TEXT_BIND(app->studio_active_file, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true });
                    }
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .wrap = true }) {
                        IUI_BUTTON(&(iui_btn_t){ .label = "Undo", .variant = IUI_BTN_GHOST, .on_click = studio_on_undo_btn, .ud = app });
                        IUI_BUTTON(&(iui_btn_t){ .label = "Redo", .variant = IUI_BTN_GHOST, .on_click = studio_on_redo_btn, .ud = app });
                        IUI_BUTTON(&(iui_btn_t){ .label = "Copy", .icon = IUI_ICON_COPY, .variant = IUI_BTN_GHOST, .on_click = studio_on_copy_btn, .ud = app });
                        IUI_BUTTON(&(iui_btn_t){
                            .label = "Run Live Audit", .a11y_label = "Run live Studio scene audit",
                            .icon = IUI_ICON_CHECK, .variant = IUI_BTN_SOLID, .on_click = studio_on_run_audit, .ud = app,
                        });
                        app->studio_menu_anchor = IUI_BUTTON(&(iui_btn_t){
                            .label = "Actions", .icon = IUI_ICON_MENU,
                            .variant = IUI_BTN_SURFACE, .on_click = studio_on_menu_btn, .ud = app,
                        });
                        IUI_BUTTON(&(iui_btn_t){
                            .label = "Inspect", .a11y_label = "Toggle Element Inspector",
                            .icon = IUI_ICON_EYE, .variant = IUI_BTN_GHOST,
                            .on_click = studio_on_inspector_btn, .ud = app,
                        });
                    }
                }
                if (!iui_node_is_null(act_bar)) {
                    iui_layout_in_t ali = *iui_node_get_layout(ctx, act_bar);
                    ali.flex_shrink = 0.0f;
                    iui_node_set_layout(ctx, act_bar, &ali);
                }

                /* Desktop Multi-Pane Workbench: Left (Token Workbench + Source Tree) | Right (Editor / Trace+Audit+VList) */
                iui_split_nodes_t hsp = iui_build_split_pane(ctx, &(iui_split_pane_t){
                    .vertical = false, .ratio = app->studio_h_split,
                    .default_ratio = 0.28f, .min_ratio = 0.18f, .max_ratio = 0.44f,
                    .fill = true, .w = iui_pct(100.0f), .a11y_label = "Studio sidebar split",
                });

                IUI_INTO(hsp.pane_a) {
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .fill = true, .pad = iui_pad_rem(0.55f) },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                    .border_w = 1.0f, .radius_rem = 0.60f },
                    }) {
                        IUI_SCROLL(&(iui_scroll_t){ .scroll_y = true, .fill = true, .pad = iui_pad_trbl_rem(0.05f, 0.35f, 0.35f, 0.05f) }) {
                            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.40f), .w = iui_pct(100.0f) }) {
                                studio_mount_token_workbench(ctx, app, true);

                                IUI_TEXT("v0.1.0 EXAMPLES", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY });
                                iui_node_t tr = IUI_TREE(&(iui_tree_t){
                                    .items = app->studio_tree_items, .count = 6u,
                                    .selected_id = app->studio_tree_sel, .h = iui_rem(14.0f),
                                    .row_height_rem = 2.15f,
                                    .w = iui_pct(100.0f), .a11y_label = "Example source browser",
                                    .on_activate = studio_on_tree_activate, .ud = app,
                                });
                                iui_node_on(ctx, tr, IUI_EV_POINTER_DOWN, false, studio_on_right_click, app);
                            }
                        }
                    }
                }

                IUI_INTO(hsp.pane_b) {
                    iui_split_nodes_t vsp = iui_build_split_pane(ctx, &(iui_split_pane_t){
                        .vertical = true, .ratio = app->studio_v_split,
                        .default_ratio = 0.56f, .min_ratio = 0.28f, .max_ratio = 0.78f,
                        .fill = true, .w = iui_pct(100.0f), .a11y_label = "Studio editor diagnostics split",
                    });

                    IUI_INTO(vsp.pane_a) {
                        iui_node_t ed = IUI_CODE_EDITOR(&(iui_editor_t){
                            .doc = app->studio_doc, .lang = IUI_LANG_C11, .line_numbers = true,
                            .fill = true, .w = iui_pct(100.0f), .a11y_label = "Studio C11 code editor",
                        });
                        app->studio_editor_node = ed;
                        iui_node_on(ctx, ed, IUI_EV_POINTER_DOWN, false, studio_on_right_click, app);
                    }

                    IUI_INTO(vsp.pane_b) {
                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_COL, .fill = true, .pad = iui_pad_rem(0.55f), .gap = iui_rem(0.45f) },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                        .border_w = 1.0f, .radius_rem = 0.60f },
                        }) {
                            IUI_TABS(&(iui_tabs_t){
                                .labels = k_btabs, .count = 3u, .active = app->studio_bottom_tab,
                                .a11y_label = "Studio diagnostic tabs",
                            });
                            IUI_BOX(&(iui_box_t){ .layout = { .dir = IUI_DIR_COL, .fill = true, .w = iui_pct(100.0f) } }) {
                                IUI_SWITCH(app->studio_bottom_tab) {
                                    IUI_MATCH(0, studio_mount_trace_panel, app);
                                    IUI_MATCH(1, studio_mount_audit_panel, app);
                                    IUI_MATCH(2, studio_mount_vlist_panel, app);
                                    IUI_MATCH_DEFAULT(studio_mount_trace_panel, app);
                                }
                            }
                        }
                    }
                }

                /* Compact Status Bar */
                iui_node_t st_bar = IUI_NODE_NULL;
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                .pad = iui_pad_xy_rem(0.75f, 0.30f), .w = iui_pct(100.0f) },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.45f },
                }) {
                    st_bar = iui_builder_parent(ctx);
                    IUI_TEXT_BIND(app->studio_status_txt,
                                  &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true, .overflow = IUI_TEXT_ELLIPSIS });
                }
                if (!iui_node_is_null(st_bar)) {
                    iui_layout_in_t sli = *iui_node_get_layout(ctx, st_bar);
                    sli.flex_shrink = 0.0f;
                    iui_node_set_layout(ctx, st_bar, &sli);
                }
            }
        }
    }

    /* Populate initial real causal trace snapshot cleanly right after mounting */
    studio_refresh_trace_snapshot(ctx, app);
}

#endif /* IGNITE_FLAGSHIP_SITE_VIEW_STUDIO_H */
