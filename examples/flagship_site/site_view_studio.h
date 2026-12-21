#ifndef IGNITE_FLAGSHIP_SITE_VIEW_STUDIO_H
#define IGNITE_FLAGSHIP_SITE_VIEW_STUDIO_H

#include "site_state.h"

/* ==================== Section 5: Studio Mini-IDE & Telemetry Workbench (#/studio) ==================== */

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
    uint32_t vl_top = app->studio_vlist_rt ? iui_virtual_list_first_visible(app->studio_vlist_rt) : 0u;
    iui_str_fmt(out, "%s  -  Ln %u, Col %u  -  %u lines (%u B)  -  Log row #%06u / 100,000  -  Nodes: %u",
                fname ? fname : "main.c", ln, col, lines, bytes, vl_top, iui_node_alive_count(ctx));
}

static void studio_load_file_by_idx(iui_ctx_t *ctx, site_app_t *app, uint32_t fidx) {
    if (fidx >= SITE_STUDIO_FILE_COUNT) fidx = 0u;
    const site_studio_file_t *f = site_get_studio_file(fidx);
    if (!f) return;
    IUI_BATCH(ctx) {
        iui_sig_set_i32(ctx, app->studio_file_idx, (int32_t)fidx);
        iui_sig_set_i32(ctx, app->studio_tree_sel, (int32_t)f->id);
        iui_sig_set_str(ctx, app->studio_active_file, f->path);
    }
    if (iui_doc_is_alive(ctx, app->studio_doc)) {
        iui_doc_set_text(ctx, app->studio_doc, f->source, strlen(f->source));
    }
}

static void studio_on_tree_activate(iui_ctx_t *ctx, uint32_t item_id, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    for (uint32_t i = 0u; i < SITE_STUDIO_FILE_COUNT; i++) {
        const site_studio_file_t *f = site_get_studio_file(i);
        if (f && f->id == item_id) {
            studio_load_file_by_idx(ctx, app, i);
            if (app->toasts) {
                char tmsg[80];
                snprintf(tmsg, sizeof(tmsg), "Opened %s", f->path);
                iui_toast_push(app->toasts, tmsg, IUI_TONE_ACCENT, 1600u);
            }
            return;
        }
    }
}

static void studio_on_run_build(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    app->studio_build_count++;
    for (uint32_t k = 0u; k < 19u; k++) app->studio_frame_ms[k] = app->studio_frame_ms[k + 1u];
    app->studio_frame_ms[19] = 1.6f + (float)((app->studio_build_count * 7u) % 14u) * 0.12f;
    iui_sig_set_i32(ev->ctx, app->studio_spark_ver, iui_sig_get_i32(ev->ctx, app->studio_spark_ver) + 1);
    if (app->toasts) {
        char msg[96];
        snprintf(msg, sizeof(msg), "Build #%u PASS: 0 warnings, 0 lint findings (6.9ms budget)",
                 app->studio_build_count);
        iui_toast_push(app->toasts, msg, IUI_TONE_SUCCESS, 2200u);
    }
}

static void studio_on_dnd_reorder(iui_ctx_t *ctx, uint32_t from_idx, uint32_t to_idx, void *ud) {
    (void)ctx; (void)from_idx; (void)to_idx;
    site_app_t *app = (site_app_t *)ud;
    if (app->toasts) iui_toast_push(app->toasts, "Pipeline stage reordered", IUI_TONE_ACCENT, 1500u);
}

static void studio_menu_copy(iui_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_str_buf_t tmp;
    iui_str_buf_init(&tmp, iui_alloc_default());
    if (iui_doc_get_text(ctx, app->studio_doc, &tmp)) {
        iui_clipboard_set(ctx, iui_str_buf_cstr(&tmp), tmp.len);
        if (app->toasts) iui_toast_push(app->toasts, "Copied active editor file", IUI_TONE_SUCCESS, 1600u);
    }
    iui_str_buf_free(&tmp);
}
static void studio_menu_undo(iui_ctx_t *ctx, void *ud)  { (void)iui_doc_undo(ctx, ((site_app_t *)ud)->studio_doc); }
static void studio_menu_redo(iui_ctx_t *ctx, void *ud)  { (void)iui_doc_redo(ctx, ((site_app_t *)ud)->studio_doc); }
static void studio_menu_split_reset(iui_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IUI_BATCH(ctx) {
        iui_sig_set_f32(ctx, app->studio_h_split, 0.24f);
        iui_sig_set_f32(ctx, app->studio_v_split, 0.58f);
    }
}
static void studio_menu_inspector(iui_ctx_t *ctx, void *ud) { (void)ctx; iui_inspector_toggle(((site_app_t *)ud)->inspector); }
static void studio_menu_hints(iui_ctx_t *ctx, void *ud)     { (void)ctx; iui_hints_toggle(((site_app_t *)ud)->hints); }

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
        .label = "Copy File Buffer", .shortcut = "Ctrl+C", .icon = IUI_ICON_COPY,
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
        .label = "Reset Split Layout", .icon = IUI_ICON_LAYERS,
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

static void studio_on_palette_btn(iui_ev_t *ev, void *ud)   { (void)ev; iui_palette_open(((site_app_t *)ud)->palette); }
static void studio_on_hints_btn(iui_ev_t *ev, void *ud)     { (void)ev; iui_hints_toggle(((site_app_t *)ud)->hints); }
static void studio_on_inspector_btn(iui_ev_t *ev, void *ud) { (void)ev; iui_inspector_toggle(((site_app_t *)ud)->inspector); }

/* 100,000-row virtualized telemetry log stream */
static uint64_t studio_log_key(uint32_t index, void *ud) {
    (void)ud;
    return (uint64_t)index + 1u;
}

static void studio_log_mount_row(iui_ctx_t *ctx, iui_node_t row_container, uint32_t index, uint64_t key, void *ud) {
    (void)key; (void)ud;
    static const char *const k_tags[4] = { "GPU", "PERF", "SIG", "A11Y" };
    static const char *const k_msgs[4] = {
        "Vulkan 4x MSAA RGBA16F resolve + blue-noise present in 0.42 ms",
        "Dirty-subtree layout cache hit: 0 passes on paint-only signal flush",
        "Topological memo flush: 35.5 ns/op (0 diamond glitches)",
        "WCAG 2.2 AA+ tree sync: 0 contrast issues, all targets >= 24px",
    };
    uint32_t k = index & 3u;
    iui_tone_t tone = (k == 0u) ? IUI_TONE_ACCENT : (k == 1u ? IUI_TONE_SUCCESS : (k == 2u ? IUI_TONE_DEFAULT : IUI_TONE_WARNING));
    char line[128];
    snprintf(line, sizeof(line), "[%06u]  %s", index, k_msgs[k]);

    IUI_MOUNT(ctx, row_container) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                        .gap = iui_rem(0.5f), .pad = iui_pad_trbl_rem(0.20f, 1.15f, 0.20f, 0.65f),
                        .w = iui_auto(), .min_w = iui_pct(100.0f), .h = iui_pct(100.0f) },
            .style  = { .border_tok = IUI_TOK_BORDER_SUBTLE, .border_w = 1.0f },
            .role   = IUI_A11Y_ROLE_LISTITEM, .a11y_label = line,
        }) {
            iui_node_t lt = IUI_TEXT(line, &(iui_text_t){ .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_PRIMARY });
            iui_layout_in_t ltli = *iui_node_get_layout(ctx, lt);
            ltli.flex_shrink = 0.0f;
            iui_node_set_layout(ctx, lt, &ltli);
            IUI_BADGE(&(iui_badge_t){ .text = k_tags[k], .tone = tone });
        }
    }
}

static void studio_on_vlist_scroll(iui_ev_t *ev, void *ud) {
    (void)ev;
    site_app_t *app = (site_app_t *)ud;
    /* Bump spark_ver / status subtly without layout work */
    iui_sig_set_i32(app->ctx, app->studio_spark_ver, iui_sig_get_i32(app->ctx, app->studio_spark_ver) + 1);
}

static void studio_mount_logs_panel(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IUI_MOUNT(ctx, parent) {
        iui_vlist_nodes_t vl = iui_build_vlist(ctx, &(iui_vlist_t){
            .total_count    = app->studio_log_total,
            .selected_index = app->studio_log_sel,
            .row_height_rem = 2.0f,
            .overscan       = 4u,
            .fill           = true,
            .w              = iui_pct(100.0f),
            .a11y_label     = "100,000-row virtualized telemetry log stream",
            .key_fn         = studio_log_key,
            .mount_row      = studio_log_mount_row,
            .ud             = app,
        });
        app->studio_vlist_rt = vl.vl;
        if (!iui_node_is_null(vl.scroll_box)) {
            iui_node_on(ctx, vl.scroll_box, IUI_EV_SCROLL, false, studio_on_vlist_scroll, app);
        }
    }
}

static void studio_mount_telemetry_panel(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IUI_MOUNT(ctx, parent) {
        IUI_SCROLL(&(iui_scroll_t){ .scroll_y = true, .fill = true, .pad = iui_pad_trbl_rem(0.75f, 1.10f, 0.75f, 0.75f) }) {
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.65f), .w = iui_pct(100.0f) }) {
                IUI_TEXT("144Hz Frame Time Sparkline (ms)", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY });
                IUI_SPARKLINE(&(iui_sparkline_t){
                    .samples = app->studio_frame_ms, .count = 20u,
                    .version_sig = app->studio_spark_ver, .tone = IUI_TONE_SUCCESS,
                    .area_fill = true, .w = iui_pct(100.0f), .h = iui_rem(4.8f),
                    .a11y_label = "Studio frame time sparkline",
                });
                IUI_KV_ROW(&(iui_kv_row_t){ .key = "Scene Graph Pipeline", .value = "4x MSAA Linear RGBA16F + Kawase", .tone = IUI_TONE_ACCENT });
                IUI_KV_ROW(&(iui_kv_row_t){ .key = "Virtual Log Rows",     .value = "100,000 rows (O(visible) slots)", .tone = IUI_TONE_SUCCESS });
            }
        }
    }
}

static void studio_mount_section(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    float win_w = 1280.0f, win_h = 800.0f;
    iui_win_size(ctx, app->win, &win_w, &win_h);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    iui_bp_t bp = iui_breakpoint(tok, win_w);
    /* Gracefully switch to comfortable stacked scrollable layout on narrow OR short/scaled viewports (e.g. 1040x700 @ 20px) */
    bool compact = (bp <= IUI_BP_MD) || (win_h < iui_rem_px(tok, 42.0f));

    static const char *const k_btabs[2] = { "100k Telemetry Log", "Frame Sparkline" };

    IUI_MOUNT(ctx, parent) {
        if (compact) {
            /* Compact mobile/narrow stacking layout: single unified vertical scroll so
             * action bar + cards + status bar NEVER starve 310x620 @ 20px font! */
            IUI_SCROLL(&(iui_scroll_t){
                .scroll_y = true, .fill = true,
                .pad = iui_pad_trbl_rem(0.55f, 1.05f, 1.0f, 0.55f),
            }) {
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.65f), .w = iui_pct(100.0f) }) {
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.40f), .align_y = IUI_CENTER, .wrap = true }) {
                            IUI_ICON(IUI_ICON_TERMINAL, &(iui_icon_spec_t){ .size_rem = 1.05f, .fg_tok = IUI_TOK_ACCENT_FG });
                            IUI_TEXT("Ignite Studio", &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY });
                            IUI_BADGE(&(iui_badge_t){ .text_sig = app->studio_active_file, .tone = IUI_TONE_ACCENT });
                        }
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .wrap = true }) {
                            IUI_BUTTON(&(iui_btn_t){
                                .label = "Run Build", .icon = IUI_ICON_PLAY,
                                .variant = IUI_BTN_SOLID, .on_click = studio_on_run_build, .ud = app,
                            });
                            app->studio_menu_anchor = IUI_BUTTON(&(iui_btn_t){
                                .label = "Actions", .icon = IUI_ICON_MENU,
                                .variant = IUI_BTN_SURFACE, .on_click = studio_on_menu_btn, .ud = app,
                            });
                            IUI_BUTTON(&(iui_btn_t){
                                .label = "Palette", .a11y_label = "Open Command Palette",
                                .icon = IUI_ICON_SEARCH, .variant = IUI_BTN_GHOST,
                                .on_click = studio_on_palette_btn, .ud = app,
                            });
                            IUI_BUTTON(&(iui_btn_t){
                                .label = "Hints", .a11y_label = "Toggle Vimium Hints",
                                .icon = IUI_ICON_ZAP, .variant = IUI_BTN_GHOST,
                                .on_click = studio_on_hints_btn, .ud = app,
                            });
                            IUI_BUTTON(&(iui_btn_t){
                                .label = "Inspect", .a11y_label = "Toggle Element Inspector",
                                .icon = IUI_ICON_EYE, .variant = IUI_BTN_GHOST,
                                .on_click = studio_on_inspector_btn, .ud = app,
                            });
                        }
                    }
                    IUI_CARD(&(iui_card_t){ .title = "Project Files", .badge = "5 C11", .elev = IUI_ELEV_1 }) {
                        IUI_TREE(&(iui_tree_t){
                            .items = app->studio_tree_items, .count = 8u,
                            .selected_id = app->studio_tree_sel, .h = iui_rem(10.0f),
                            .w = iui_pct(100.0f), .a11y_label = "Project file tree",
                            .on_activate = studio_on_tree_activate, .ud = app,
                        });
                    }
                    IUI_CARD(&(iui_card_t){ .title = "C11 Editor", .badge = "Gap Buffer", .elev = IUI_ELEV_1 }) {
                        IUI_CODE_EDITOR(&(iui_editor_t){
                            .doc = app->studio_doc, .lang = IUI_LANG_C11, .line_numbers = true,
                            .w = iui_pct(100.0f), .h = iui_rem(13.0f), .a11y_label = "Studio C11 code editor",
                        });
                    }
                    IUI_CARD(&(iui_card_t){ .title = "100k Telemetry Log", .badge = "O(visible)", .elev = IUI_ELEV_1 }) {
                        IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f), .h = iui_rem(10.0f) } }) {
                            studio_mount_logs_panel(ctx, iui_builder_parent(ctx), app);
                        }
                    }
                    IUI_CARD(&(iui_card_t){ .title = "Frame Time & Build Pipeline", .badge = "144Hz", .elev = IUI_ELEV_1, .gap = iui_rem(0.60f) }) {
                        IUI_SPARKLINE(&(iui_sparkline_t){
                            .samples = app->studio_frame_ms, .count = 20u,
                            .version_sig = app->studio_spark_ver, .tone = IUI_TONE_SUCCESS,
                            .area_fill = true, .w = iui_pct(100.0f), .h = iui_rem(4.6f),
                            .a11y_label = "Studio frame time sparkline",
                        });
                        IUI_DND_LIST(&(iui_dnd_list_t){
                            .items = app->studio_pipeline, .count = 4u,
                            .w = iui_pct(100.0f), .a11y_label = "Build pipeline queue",
                            .on_reorder = studio_on_dnd_reorder, .ud = app,
                        });
                    }
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                    .pad = iui_pad_xy_rem(0.75f, 0.35f), .w = iui_pct(100.0f) },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                    .border_w = 1.0f, .radius_rem = 0.45f },
                    }) {
                        IUI_TEXT_BIND(app->studio_status_txt,
                                      &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true, .wrap = true });
                    }
                }
            }
        } else {
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .fill = true, .pad = iui_pad_xy_rem(0.75f, 0.55f), .gap = iui_rem(0.55f) },
                .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Ignite Studio Mini-IDE",
            }) {
                /* Studio Action Bar (flex_shrink = 0 so it never gets squished on short windows) */
                iui_node_t act_bar = IUI_NODE_NULL;
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                    act_bar = iui_builder_parent(ctx);
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_y = IUI_CENTER, .wrap = true }) {
                        IUI_ICON(IUI_ICON_TERMINAL, &(iui_icon_spec_t){ .size_rem = 1.1f, .fg_tok = IUI_TOK_ACCENT_FG });
                        IUI_TEXT("Ignite Studio", &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY });
                        IUI_BADGE(&(iui_badge_t){ .text_sig = app->studio_active_file, .tone = IUI_TONE_ACCENT });
                    }
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.40f), .wrap = true }) {
                        IUI_BUTTON(&(iui_btn_t){
                            .label = "Run Build", .icon = IUI_ICON_PLAY,
                            .variant = IUI_BTN_SOLID, .on_click = studio_on_run_build, .ud = app,
                        });
                        app->studio_menu_anchor = IUI_BUTTON(&(iui_btn_t){
                            .label = "Actions", .icon = IUI_ICON_MENU,
                            .variant = IUI_BTN_SURFACE, .on_click = studio_on_menu_btn, .ud = app,
                        });
                        IUI_BUTTON(&(iui_btn_t){
                            .label = "Palette", .a11y_label = "Open Command Palette",
                            .icon = IUI_ICON_SEARCH, .variant = IUI_BTN_GHOST,
                            .on_click = studio_on_palette_btn, .ud = app,
                        });
                        IUI_BUTTON(&(iui_btn_t){
                            .label = "Hints", .a11y_label = "Toggle Vimium Hints",
                            .icon = IUI_ICON_ZAP, .variant = IUI_BTN_GHOST,
                            .on_click = studio_on_hints_btn, .ud = app,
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

                /* Desktop Multi-Pane IDE: Outer H-Split (Sidebar | Right Workspace), Right V-Split (Editor / Telemetry) */
                iui_split_nodes_t hsp = iui_build_split_pane(ctx, &(iui_split_pane_t){
                    .vertical = false, .ratio = app->studio_h_split,
                    .default_ratio = 0.24f, .min_ratio = 0.16f, .max_ratio = 0.42f,
                    .fill = true, .w = iui_pct(100.0f), .a11y_label = "Studio sidebar split",
                });

                /* Left Sidebar: Scrollable Project Tree + DnD Pipeline Queue (0 crush at 20px font!) */
                IUI_INTO(hsp.pane_a) {
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .fill = true, .pad = iui_pad_rem(0.55f) },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                    .border_w = 1.0f, .radius_rem = 0.60f },
                    }) {
                        IUI_SCROLL(&(iui_scroll_t){ .scroll_y = true, .fill = true, .pad = iui_pad_trbl_rem(0.10f, 0.95f, 0.25f, 0.05f) }) {
                            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.60f), .w = iui_pct(100.0f) }) {
                                IUI_TEXT("WORKSPACE", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY });
                                iui_node_t tr = IUI_TREE(&(iui_tree_t){
                                    .items = app->studio_tree_items, .count = 8u,
                                    .selected_id = app->studio_tree_sel, .h = iui_rem(11.5f),
                                    .w = iui_pct(100.0f), .a11y_label = "Project file tree",
                                    .on_activate = studio_on_tree_activate, .ud = app,
                                });
                                iui_node_on(ctx, tr, IUI_EV_POINTER_DOWN, false, studio_on_right_click, app);

                                IUI_TEXT("BUILD PIPELINE (DRAG)", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true });
                                IUI_DND_LIST(&(iui_dnd_list_t){
                                    .items = app->studio_pipeline, .count = 4u,
                                    .w = iui_pct(100.0f), .a11y_label = "Build pipeline queue",
                                    .on_reorder = studio_on_dnd_reorder, .ud = app,
                                });
                            }
                        }
                    }
                }

                /* Right Workspace: Vertical Split (Code Editor Top / 100k Log + Sparkline Bottom) */
                IUI_INTO(hsp.pane_b) {
                    iui_split_nodes_t vsp = iui_build_split_pane(ctx, &(iui_split_pane_t){
                        .vertical = true, .ratio = app->studio_v_split,
                        .default_ratio = 0.58f, .min_ratio = 0.30f, .max_ratio = 0.80f,
                        .fill = true, .w = iui_pct(100.0f), .a11y_label = "Studio editor telemetry split",
                    });

                    IUI_INTO(vsp.pane_a) {
                        iui_node_t ed = IUI_CODE_EDITOR(&(iui_editor_t){
                            .doc = app->studio_doc, .lang = IUI_LANG_C11, .line_numbers = true,
                            .fill = true, .w = iui_pct(100.0f), .a11y_label = "Studio C11 code editor",
                        });
                        iui_node_on(ctx, ed, IUI_EV_POINTER_DOWN, false, studio_on_right_click, app);
                    }

                    IUI_INTO(vsp.pane_b) {
                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_COL, .fill = true, .pad = iui_pad_rem(0.55f), .gap = iui_rem(0.45f) },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                        .border_w = 1.0f, .radius_rem = 0.60f },
                        }) {
                            IUI_TABS(&(iui_tabs_t){
                                .labels = k_btabs, .count = 2u, .active = app->studio_bottom_tab,
                                .a11y_label = "Studio telemetry tabs",
                            });
                            IUI_BOX(&(iui_box_t){ .layout = { .dir = IUI_DIR_COL, .fill = true, .w = iui_pct(100.0f) } }) {
                                IUI_SWITCH(app->studio_bottom_tab) {
                                    IUI_MATCH(0, studio_mount_logs_panel, app);
                                    IUI_MATCH(1, studio_mount_telemetry_panel, app);
                                    IUI_MATCH_DEFAULT(studio_mount_logs_panel, app);
                                }
                            }
                        }
                    }
                }

                /* Compact Studio Status Bar (flex_shrink = 0 so wrapped status never clips) */
                iui_node_t st_bar = IUI_NODE_NULL;
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                .pad = iui_pad_xy_rem(0.75f, 0.30f), .w = iui_pct(100.0f) },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.45f },
                }) {
                    st_bar = iui_builder_parent(ctx);
                    IUI_TEXT_BIND(app->studio_status_txt,
                                  &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true, .wrap = true });
                }
                if (!iui_node_is_null(st_bar)) {
                    iui_layout_in_t sli = *iui_node_get_layout(ctx, st_bar);
                    sli.flex_shrink = 0.0f;
                    iui_node_set_layout(ctx, st_bar, &sli);
                }
            }
        }
    }
}

#endif /* IGNITE_FLAGSHIP_SITE_VIEW_STUDIO_H */
