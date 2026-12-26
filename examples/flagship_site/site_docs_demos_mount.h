#ifndef IGNI_FLAGSHIP_SITE_DOCS_DEMOS_MOUNT_H
#define IGNI_FLAGSHIP_SITE_DOCS_DEMOS_MOUNT_H
/* ── Mount Embedded Demos for Chapters 01–07 (indices 0..6) ── */
static void docs_mount_demo_part_a(ig_ctx_t *ctx, site_app_t *app, uint32_t idx, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;
    switch (idx) {
            case 0u: /* Ch. 01: quick-start */
                IG_TEXT_BIND(app->doc0_summary, &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .fixed_box = true });
                IG_SLIDER(&(ig_slider_t){ .label = "Opacity", .value = app->doc0_energy });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f), .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){ .label = "Increment (+1)", .icon = IG_ICON_PLUS,
                                             .variant = IG_BTN_SOLID, .on_click = doc0_on_inc, .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = "Reset", .icon = IG_ICON_MINUS,
                                             .variant = IG_BTN_SURFACE, .on_click = doc0_on_reset, .ud = app });
                }
                break;

            case 1u: { /* Ch. 02: short-syntax */
                doc_short_rt_t *rt = (doc_short_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_short_rt_t));
                if (rt) {
                    rt->style_sig  = ig_tsig_i32(ctx, 0);
                    rt->gain_sig   = ig_tsig_f32(ctx, 0.72f);
                    rt->live_sig   = ig_tsig_bool(ctx, true);
                    rt->status_sig = ig_tmemo_str(ctx, doc_short_fmt, rt);
                    static const char *const k_styles[2] = { "short.h (Opt-In)", "igni.h (Canonical)" };
                    IG_SEGMENTED(&(ig_segmented_t){
                        .labels = k_styles, .count = 2u, .active = rt->style_sig.sig,
                        .a11y_label = "Compare Igni C11 syntax style",
                    });
                    IG_REACTIVE_SLOT(rt->style_sig.sig, doc_short_mount_code, rt);
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.55f),
                                    .pad = ig_pad_xy_rem(0.90f, 0.75f), .w = ig_pct(100.0f) },
                        .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                    .border_w = 1.0f, .radius_rem = 0.50f },
                    }) {
                        IG_TEXT_BIND(rt->status_sig.sig, &(ig_text_t){
                            .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true, .fixed_box = true,
                        });
                        IG_SLIDER(&(ig_slider_t){ .label = "Master Gain", .value = rt->gain_sig.sig });
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.60f), .align_x = IG_SPACE_BETWEEN,
                                            .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                            IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = "Live Output", .checked = rt->live_sig.sig });
                            IG_BUTTON(&(ig_btn_t){
                                .label = "Reset 50%", .variant = IG_BTN_SOLID,
                                .on_click = doc_short_on_reset, .ud = rt,
                            });
                        }
                    }
                }
                break;
            }

            case 2u: { /* Ch. 03: mental-model */
                doc_mm_rt_t *rt = (doc_mm_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_mm_rt_t));
                if (rt) {
                    rt->highlight  = ig_tsig_bool(ctx, false);
                    rt->show_row   = ig_tsig_bool(ctx, false);
                    rt->clicks     = ig_tsig_i32(ctx, 0);
                    rt->status_txt = ig_tmemo_str(ctx, doc_mm_fmt_status, rt);
                    IG_TEXT_BIND(rt->status_txt.sig, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true, .fixed_box = true,
                    });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f), .wrap = true }) {
                        IG_BUTTON(&(ig_btn_t){
                            .label = compact ? "Tint (0 Layout)" : "Toggle Tint (0 Layout)",
                            .a11y_label = "Toggle Tint (0 Layout)", .icon = IG_ICON_ZAP,
                            .variant = IG_BTN_SOLID, .on_click = doc_mm_on_paint, .ud = rt,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = compact ? "Toggle Row" : "Toggle Extra Row (Layout)",
                            .a11y_label = "Toggle Extra Row (Layout)", .icon = IG_ICON_LAYERS,
                            .variant = IG_BTN_SURFACE, .on_click = doc_mm_on_structural, .ud = rt,
                        });
                    }
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.45f),
                                    .pad = ig_pad_xy_rem(0.90f, 0.70f), .w = ig_pct(100.0f) },
                        .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                    .border_w = 1.0f, .radius_rem = 0.50f },
                    }) {
                        rt->preview_box = ig_builder_parent(ctx);
                        IG_TEXT("Target Node (Mounted Once)", &(ig_text_t){
                            .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                        });
                        docs_mount_prose(ctx,
                            "Toggle Tint flips only this box's color token (`0` layout). Toggle Extra Row swaps a `SHOW` child scope.",
                            IG_TYPE_SMALL, IG_TOK_FG_SECONDARY);
                        IG_SHOW(rt->show_row.sig, doc_mm_mount_extra, NULL, rt);
                    }
                    (void)ig_effect_create(ctx, doc_mm_sync_box, rt);
                }
                break;
            }

            case 3u: /* Ch. 04: architecture */
                IG_TEXT_BIND(app->doc1_pool_txt, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
                IG_BUTTON(&(ig_btn_t){
                    .label = compact ? "Cycle Scope (+24)" : "Mount & Dispose Temp Scope (+24 Nodes)",
                    .a11y_label = "Mount & Dispose Temp Scope (+24 Nodes)", .icon = IG_ICON_LAYERS,
                    .variant = IG_BTN_SOLID, .on_click = doc1_on_cycle_scope, .ud = app,
                });
                break;

            case 4u: { /* Ch. 05: signals — Price x Qty Cart Memo + IG_BATCH */
                doc_cart_rt_t *c = (doc_cart_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_cart_rt_t));
                if (c) {
                    c->layout_base = ig_layout_stats(ctx).layout_pass_count;
                    c->price       = ig_tsig_i32(ctx, 12);
                    c->qty         = ig_tsig_i32(ctx, 2);
                    c->subtotal    = ig_tmemo_i32(ctx, doc_cart_calc_subtotal, c);
                    c->summary     = ig_tmemo_str(ctx, doc_cart_fmt_summary, c);
                    IG_TEXT_BIND(c->summary.sig, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true, .fixed_box = true,
                    });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Price +$5", .a11y_label = "Increase unit price by 5",
                            .variant = IG_BTN_SURFACE, .on_click = doc_cart_on_inc_price, .ud = c,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Qty +1", .a11y_label = "Increase quantity by 1",
                            .icon = IG_ICON_PLUS, .variant = IG_BTN_SURFACE,
                            .on_click = doc_cart_on_inc_qty, .ud = c,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = compact ? "Apply Bundle" : "Apply Bundle (BATCH)",
                            .a11y_label = "Apply Bundle (BATCH)", .icon = IG_ICON_ZAP,
                            .variant = IG_BTN_SOLID, .on_click = doc_cart_on_bundle, .ud = c,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Reset", .a11y_label = "Reset cart demo",
                            .variant = IG_BTN_GHOST, .on_click = doc_cart_on_reset, .ud = c,
                        });
                    }
                }
                break;
            }

            case 5u: /* Ch. 06: control-flow */
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){ .label = "Toggle SHOW", .variant = IG_BTN_SOLID,
                                             .on_click = doc2_on_toggle_show, .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = "Add Keyed Row", .icon = IG_ICON_PLUS,
                                             .variant = IG_BTN_SURFACE, .on_click = doc2_on_add_row, .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = "Rotate Keys", .variant = IG_BTN_SURFACE,
                                             .on_click = doc2_on_rotate_rows, .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = "Remove", .icon = IG_ICON_MINUS,
                                             .variant = IG_BTN_GHOST, .on_click = doc2_on_remove_row, .ud = app });
                }
                IG_SHOW(app->doc2_show_panel, doc2_show_branch, NULL, app);
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.35f), .w = ig_pct(100.0f) }) {
                    IG_FOR(app->doc2_list_sig, doc2_for_count, doc2_for_key, doc2_for_mount_row, app);
                }
                break;

            case 6u: { /* Ch. 07: layout */
                static const char *const k_cm[3] = { "1fr 1fr", "1fr 2fr", "auto-fit" };
                static const char *const k_gm[3] = { "Compact", "Normal", "Airy" };
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.75f), .wrap = true, .align_y = IG_CENTER }) {
                    IG_SEGMENTED(&(ig_segmented_t){ .labels = k_cm, .count = 3u, .active = app->doc3_cols_mode, .a11y_label = "Grid columns" });
                    IG_SEGMENTED(&(ig_segmented_t){ .labels = k_gm, .count = 3u, .active = app->doc3_gap_mode,  .a11y_label = "Grid gap" });
                }
                ig_node_t gnode = IG_NODE_NULL;
                IG_GRID(&(ig_grid_t){ .cols = "repeat(auto-fit, minmax(9.5rem, 1fr))", .gap = ig_rem(0.75f) }) {
                    gnode = ig_builder_parent(ctx);
                    static const char *const k_cells[4] = { "Track A", "Track B", "Track C", "Track D" };
                    for (int c = 0; c < 4; c++) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.8f, 0.6f), .gap = ig_rem(0.15f) },
                            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 0.45f },
                        }) {
                            IG_TEXT(k_cells[c], &(ig_text_t){
                                .role = IG_TYPE_H3, .fg_tok = IG_TOK_ACCENT_FG, .overflow = IG_TEXT_ELLIPSIS,
                            });
                            IG_TEXT("Built-in CSS Grid cell", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                        }
                    }
                }
                {
                    ig_alloc_t a = ig_alloc_default();
                    doc3_grid_rt_t *rt = (doc3_grid_rt_t *)ig_mem_calloc(&a, 1u, sizeof(doc3_grid_rt_t));
                    if (rt) {
                        rt->app = app;
                        rt->grid_node = gnode;
                        ig_on_cleanup(ctx, doc3_grid_free, rt);
                        ig_effect_create(ctx, doc3_grid_sync, rt);
                    }
                }
                break;
            }

            default:
                break;
        }
}

/* ── Mount Embedded Demos for Chapters 08–16 (indices 7..15) ── */
static void docs_mount_demo_part_b(ig_ctx_t *ctx, site_app_t *app, uint32_t idx,
                                   float win_w, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;
    switch (idx) {
            case 7u: { /* Ch. 08: rendering */
                static const char *const k_el[4] = { "Elev 0", "Elev 1", "Elev 2", "Elev 3" };
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.75f), .wrap = true, .align_y = IG_CENTER }) {
                    IG_SEGMENTED(&(ig_segmented_t){ .labels = k_el, .count = 4u, .active = app->doc4_elev, .a11y_label = "Shadow elevation" });
                    IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = "Radial Gradient", .checked = app->doc4_radial });
                }
                IG_SLIDER(&(ig_slider_t){ .label = "Backdrop Blur (px)", .value = app->doc4_blur, .min_val = 0.0f, .max_val = 32.0f, .step = 2.0f });
                ig_node_t stg = IG_NODE_NULL, crd = IG_NODE_NULL, stxt = IG_NODE_NULL;
                ig_node_t vgrid = IG_NODE_NULL, vacc = IG_NODE_NULL, vchr = IG_NODE_NULL;
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_pct(100.0f), .min_h = ig_rem(14.0f),
                                .pad = compact ? ig_pad_xy_rem(0.75f, 1.35f) : ig_pad_xy_rem(2.0f, 2.25f),
                                .align_x = IG_CENTER, .align_y = IG_CENTER,
                                .clip_overflow = true },
                    .style  = { .border_tok = IG_TOK_NONE, .border_w = 0.0f, .radius_rem = 0.65f },
                }) {
                    stg = ig_builder_parent(ctx);

                    ig_layout_in_t vli = ig_layout_in_default();
                    vli.pos     = IG_POS_ABSOLUTE;
                    vli.inset_x = ig_px(0.0f);
                    vli.inset_y = ig_px(0.0f);
                    vli.width   = ig_pct(100.0f);
                    vli.height  = ig_pct(100.0f);

                    vgrid = ig_node_create(ctx, IG_NODE_VECTOR);
                    ig_node_append(ctx, stg, vgrid);
                    ig_node_set_layout(ctx, vgrid, &vli);
                    ig_node_set_pointer_events(ctx, vgrid, IG_PE_NONE);

                    vacc = ig_node_create(ctx, IG_NODE_VECTOR);
                    ig_node_append(ctx, stg, vacc);
                    ig_node_set_layout(ctx, vacc, &vli);
                    ig_node_set_pointer_events(ctx, vacc, IG_PE_NONE);

                    vchr = ig_node_create(ctx, IG_NODE_VECTOR);
                    ig_node_append(ctx, stg, vchr);
                    ig_node_set_layout(ctx, vchr, &vli);
                    ig_node_set_pointer_events(ctx, vchr, IG_PE_NONE);

                    bool narrow_stage = (ig_breakpoint(ig_ctx_tokens(ctx), win_w) <= IG_BP_MD);
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.65f),
                                    .pad = narrow_stage ? ig_pad_xy_rem(0.75f, 0.70f) : ig_pad_xy_rem(1.25f, 1.00f),
                                    .w = narrow_stage ? ig_pct(100.0f) : ig_pct(74.0f),
                                    .max_w = ig_rem(32.0f) },
                        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_2,
                                    .inner_rim = 0.14f, .backdrop_blur = 18.0f },
                    }) {
                        crd = ig_builder_parent(ctx);
                        IG_ICON(IG_ICON_SPARKLES, &(ig_icon_spec_t){ .size_rem = 1.45f, .fg_tok = IG_TOK_ACCENT_FG });
                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.22f), .w = ig_grow(1.0f) }) {
                            IG_TEXT("Layered Surface Preview", &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                            IG_TEXT("Watch the crisp geometric shapes behind this card melt into frosted bokeh as blur increases.",
                                     &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                            stxt = IG_TEXT("Elev 2  |  Blur 18 px  |  Linear  |  0 layout",
                                            &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
                        }
                    }
                }
                {
                    doc4_fx_rt_t *rt = (doc4_fx_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(doc4_fx_rt_t));
                    if (rt) {
                        rt->app        = app;
                        rt->stage      = stg;
                        rt->vec_grid   = vgrid;
                        rt->vec_accent = vacc;
                        rt->vec_chroma = vchr;
                        rt->card       = crd;
                        rt->status_txt = stxt;
                        ig_effect_create(ctx, doc4_fx_sync, rt);
                    }
                }
                break;
            }

            case 8u: /* Ch. 09: text-engine */
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                    IG_TEXT_BIND(app->doc5_metrics_txt, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.4f), .wrap = true }) {
                        IG_BUTTON(&(ig_btn_t){ .label = "Undo", .variant = IG_BTN_SURFACE, .on_click = doc5_on_undo, .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Redo", .variant = IG_BTN_SURFACE, .on_click = doc5_on_redo, .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Copy Buffer", .a11y_label = "Copy editor buffer", .icon = IG_ICON_COPY,
                                                 .variant = IG_BTN_GHOST, .on_click = doc5_on_copy, .ud = app });
                    }
                }
                IG_CODE_EDITOR(&(ig_editor_t){
                    .doc = app->doc5_editor_doc, .lang = IG_LANG_C11, .line_numbers = true,
                    .w = ig_pct(100.0f), .h = ig_rem(11.5f), .a11y_label = "Docs live C11 editor",
                });
                break;

            case 9u: { /* Ch. 10: components — Live Tabbed Panels via IG_SWITCH */
                static const char *const k_tb[3] = { "Controls", "Progress", "Overlays" };
                IG_TABS(&(ig_tabs_t){ .labels = k_tb, .count = 3u, .active = app->doc6_tab, .a11y_label = "Component demo tabs" });
                IG_SWITCH(app->doc6_tab) {
                    IG_MATCH(0, doc6_mount_controls_tab, app);
                    IG_MATCH(1, doc6_mount_progress_tab, app);
                    IG_MATCH(2, doc6_mount_overlays_tab, app);
                    IG_MATCH_DEFAULT(doc6_mount_controls_tab, app);
                }
                break;
            }

            case 10u: { /* Ch. 11: routing */
                doc_rt_hist_t *rt = (doc_rt_hist_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_rt_hist_t));
                if (rt) {
                    rt->ctx = ctx;
                    ig_history_init(ctx, &rt->hist);
                    ig_on_cleanup(ctx, doc_rt_hist_cleanup, rt);
                    ig_history_push(ctx, &rt->hist, "#/home");
                    rt->rev       = ig_tsig_i32(ctx, 0);
                    rt->cant_back = ig_tsig_bool(ctx, true);
                    rt->cant_fwd  = ig_tsig_bool(ctx, true);
                    rt->trail_txt = ig_tmemo_str(ctx, doc_rt_hist_fmt, rt);
                    IG_TEXT_BIND(rt->trail_txt.sig, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true, .fixed_box = true,
                    });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Back", .icon = IG_ICON_CHEVRON_LEFT, .variant = IG_BTN_SURFACE,
                            .disabled_sig = rt->cant_back.sig, .on_click = doc_rt_go_back, .ud = rt,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Forward", .icon = IG_ICON_CHEVRON_RIGHT, .variant = IG_BTN_SURFACE,
                            .disabled_sig = rt->cant_fwd.sig, .on_click = doc_rt_go_fwd, .ud = rt,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Push #/inbox", .variant = IG_BTN_TINTED, .on_click = doc_rt_push_inbox, .ud = rt,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Push #/settings", .variant = IG_BTN_TINTED, .on_click = doc_rt_push_settings, .ud = rt,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Push #/metrics", .variant = IG_BTN_TINTED, .on_click = doc_rt_push_metrics, .ud = rt,
                        });
                    }
                }
                break;
            }

            case 11u: /* Ch. 12: wcag */
                IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f) } }) {
                    IG_TEXT_BIND(app->doc7_wcag_txt, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true });
                }
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f), .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){ .label = "Command Palette (Ctrl+K)", .icon = IG_ICON_SEARCH,
                                             .variant = IG_BTN_SOLID, .on_click = doc7_on_palette, .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = "Vimium Hints (Ctrl+J)", .icon = IG_ICON_ZAP,
                                             .variant = IG_BTN_SURFACE, .on_click = doc7_on_hints, .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = "Element Inspector (Ctrl+Shift+I)", .icon = IG_ICON_EYE,
                                             .variant = IG_BTN_OUTLINE, .on_click = doc7_on_inspector, .ud = app });
                }
                break;

            case 12u: { /* Ch. 13: backends — Clear Plain-English Footprint Table */
                ig_node_t tsc = ig_build_box(ctx, &(ig_box_t){ .layout = { .w = ig_pct(100.0f) } });
                ig_layout_in_t tli = *ig_node_get_layout(ctx, tsc);
                tli.scroll_x = true; tli.clip_overflow = true;
                ig_node_set_layout(ctx, tsc, &tli);
                IG_INTO(tsc) {
                    IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .min_w = ig_rem(32.0f) } }) {
                        static const ig_table_col_t k_bc[4] = {
                            { "Target", 1.15f, false }, { "Graphics & Windows", 1.35f, false },
                            { "Fonts", 1.05f, false }, { "Measured Size", 1.25f, false }
                        };
                        static const char *const k_br[4 * 4] = {
                            "Core Engine",         "Headless pure C11",        "Zero OS/GPU deps",   IG_BENCH_CORE_WASM_BR_STR " br (" IG_BENCH_CORE_WASM_RAW_STR " raw)",
                            "Hello (Tree-Shaken)", "Wayland+Vulkan / WebGPU",  "System / Browser",   IG_BENCH_HELLO_WASM_BR_STR " br / " IG_BENCH_HELLO_LINUX_STR " Linux",
                            "Multi-Route Web",     "ROUTER + " IG_BENCH_SITE_CHUNK_COUNT_STR " lazy chunks", "All " IG_BENCH_COMPONENT_COUNT_STR " widgets", IG_BENCH_SITE_WASM_BR_STR " br + " IG_BENCH_SITE_CHUNK_MIN_BR_STR "-" IG_BENCH_SITE_CHUNK_MAX_BR_STR " chunks",
                            "Static igni CLI",     "Headless static musl",     "Zero runtime deps",  IG_BENCH_IGNI_MUSL_STR " (all " IG_BENCH_TOOL_COUNT_STR " tools)",
                        };
                        IG_TABLE(&(ig_table_t){ .cols = k_bc, .col_count = 4u, .cells = k_br, .row_count = 4u, .a11y_label = "Build targets and measured sizes" });
                    }
                }
                break;
            }

            case 14u: /* Ch. 15: async-data */
                doc_mount_demo_async_data(ctx, app);
                doc_mount_demo_m5_async_suite(ctx, app);
                break;

            case 15u: /* Ch. 16: platform-apis */
                doc_mount_demo_platform_apis(ctx, app);
                break;

            case 16u: /* Ch. 17: canvas-motion */
                doc_mount_demo_canvas_motion(ctx, app, compact);
                doc_mount_demo_m5_smooth_card(ctx, app);
                break;

            case 13u: /* Ch. 14: igni-cli */
            default: {
                doc_cli_rt_t *rt = (doc_cli_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_cli_rt_t));
                if (rt) {
                    rt->mode = ig_tsig_i32(ctx, 0);
                    static const char *const k_modes[4] = { "Index", "Build", "Workbench", "Check" };
                    IG_SEGMENTED(&(ig_segmented_t){
                        .labels = k_modes, .count = 4u, .active = rt->mode.sig,
                        .a11y_label = "igni workflow mode",
                    });
                    IG_REACTIVE_SLOT(rt->mode.sig, doc_cli_mount_slot, rt);
                }
                break;
            }
        }
}

/* ── Mount the Contextual Live Demo for Doc Chapter `idx` ── */
static void docs_mount_embedded_demo_ex(ig_ctx_t *ctx, site_app_t *app, uint32_t idx,
                                        const site_doc_page_t *pg_override) {
    ig_ctx_t *_ig_ctx = ctx;
    const site_doc_page_t *pg = pg_override ? pg_override : site_get_doc_page(idx);
    float win_w = 1280.0f, win_h = 800.0f;
    ig_win_size(ctx, app->win, &win_w, &win_h);
    bool compact = (ig_breakpoint(ig_ctx_tokens(ctx), win_w) <= IG_BP_SM);
    IG_CARD(&(ig_card_t){
        .title         = pg->demo_title,
        .subtitle      = pg->demo_caption,
        .elev          = IG_ELEV_2,
        .backdrop_blur = 20.0f,
        .gap           = ig_rem(0.75f),
    }) {
        if (idx <= 6u) {
            docs_mount_demo_part_a(ctx, app, idx, compact);
        } else {
            docs_mount_demo_part_b(ctx, app, idx, win_w, compact);
        }
    }
}

/* ==================== Central Searchable API Reference (#/docs/api) ==================== */

static void docs_api_on_search_change(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!drt || drt->api_syncing || !ig_doc_is_alive(ctx, doc)) return;
    ig_str_buf_t tmp;
    ig_str_buf_init(&tmp, ig_alloc_default());
    if (ig_doc_get_text(ctx, doc, &tmp)) {
        IG_BATCH(ctx) {
            ig_set(ctx, drt->api_query_sig, ig_str_buf_cstr(&tmp));
            ig_set(ctx, drt->api_filter_rev, ig_get(ctx, drt->api_filter_rev) + 1);
        }
    }
    ig_str_buf_free(&tmp);
}

static void docs_api_on_cat_select(ig_ctx_t *ctx, int32_t idx, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!drt) return;
    IG_BATCH(ctx) {
        ig_set(ctx, drt->api_cat_sig, idx);
        ig_set(ctx, drt->api_filter_rev, ig_get(ctx, drt->api_filter_rev) + 1);
    }
}

static void docs_api_on_clear(ig_ev_t *ev, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!drt) return;
    drt->api_syncing = true;
    if (ig_doc_is_alive(ev->ctx, drt->api_search_doc)) {
        ig_doc_set_text(ev->ctx, drt->api_search_doc, "", 0u);
    }
    IG_BATCH(ev->ctx) {
        ig_set(ev->ctx, drt->api_cat_sig, 0);
        ig_set(ev->ctx, drt->api_query_sig, "");
        ig_set(ev->ctx, drt->api_filter_rev, ig_get(ev->ctx, drt->api_filter_rev) + 1);
    }
    drt->api_syncing = false;
}

static void docs_api_on_jump_guide(ig_ev_t *ev, void *ud) {
    docs_sym_ud_t *su = (docs_sym_ud_t *)ud;
    if (!su || !su->drt || su->sym_idx < 0 || (uint32_t)su->sym_idx >= SITE_API_SYM_COUNT) return;
    int32_t ch = docs_find_chapter_by_slug(site_get_api_sym((uint32_t)su->sym_idx)->chapter_slug);
    site_navigate(su->drt->app, SITE_ROUTE_DOCS, ch);
    (void)ev;
}

static void docs_api_on_filter_related(ig_ev_t *ev, void *ud) {
    docs_sym_ud_t *su = (docs_sym_ud_t *)ud;
    if (!su || !su->drt || su->sym_idx < 0 || (uint32_t)su->sym_idx >= SITE_API_SYM_COUNT) return;
    docs_rt_t *drt = su->drt;
    drt->qd_anchor_node = ev->current_target;
    ig_set(ev->ctx, drt->qd_sym_idx, su->sym_idx);
}

static bool docs_api_sym_matches(const site_api_sym_t *s, const char *q, int32_t cat_idx) {
    if (cat_idx > 0 && (uint32_t)cat_idx < SITE_API_CAT_COUNT) {
        if (strcmp(s->category, k_site_api_cats[cat_idx]) != 0) return false;
    }
    if (!q || !q[0]) return true;
    return site_str_icontains(s->name, q) ||
           site_str_icontains(s->header, q) ||
           site_str_icontains(s->category, q) ||
           site_str_icontains(s->signature, q) ||
           site_str_icontains(s->summary, q);
}

static void docs_api_mount_results(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!drt) return;
    (void)ig_get(ctx, drt->api_filter_rev);
    const char *q = ig_get(ctx, drt->api_query_sig);
    int32_t cat_idx = ig_get(ctx, drt->api_cat_sig);
    bool compact = (ig_node_breakpoint(ctx, parent) <= IG_BP_SM);

    uint32_t match_count = 0u;
    for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
        if (docs_api_sym_matches(site_get_api_sym(i), q, cat_idx)) match_count++;
    }

    char count_buf[96];
    snprintf(count_buf, sizeof(count_buf), "Showing %u of %u symbols",
             (unsigned)match_count, (unsigned)SITE_API_SYM_COUNT);

    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(1.10f), .w = ig_pct(100.0f) }) {
            IG_TEXT(count_buf, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .wrap = true,
            });

            if (match_count == 0u) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.60f),
                                .pad = ig_pad_xy_rem(1.15f, 1.00f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                .inner_rim = 0.14f },
                }) {
                    IG_TEXT("No symbols matched your filter.", &(ig_text_t){
                        .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                    });
                    IG_TEXT("Try searching by prefix (ig_scope, IG_SHOW, ig_doc), header name, or reset the category chip.",
                             &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f) }) {
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Reset Filters", .a11y_label = "Reset API reference filters",
                            .variant = IG_BTN_TINTED, .on_click = docs_api_on_clear, .ud = drt,
                        });
                    }
                }
            } else {
                /* Group matched symbols by category so layout & audit stay blazing fast and scannable */
                for (uint32_t ci = 1u; ci < SITE_API_CAT_COUNT; ci++) {
                    if (cat_idx > 0 && (uint32_t)cat_idx != ci) continue;
                    const char *cat_name = k_site_api_cats[ci];
                    uint32_t cat_hits = 0u;
                    for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
                        const site_api_sym_t *csym = site_get_api_sym(i);
                        if (strcmp(csym->category, cat_name) == 0 &&
                            docs_api_sym_matches(csym, q, cat_idx)) {
                            cat_hits++;
                        }
                    }
                    if (cat_hits == 0u) continue;

                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.65f), .w = ig_pct(100.0f) }) {
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .align_y = IG_CENTER,
                                              .wrap = true, .w = ig_pct(100.0f) }) {
                            ig_node_t ch = IG_TEXT(cat_name, &(ig_text_t){
                                .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                            });
                            ig_a11y_set_role(ctx, ch, IG_A11Y_ROLE_HEADING);
                            ig_a11y_set_heading_level(ctx, ch, 2u);
                            char ccnt[24];
                            snprintf(ccnt, sizeof(ccnt), "%u", (unsigned)cat_hits);
                            IG_BADGE(&(ig_badge_t){ .text = ccnt, .tone = IG_TONE_DEFAULT });
                        }

                        for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
                            const site_api_sym_t *sym = site_get_api_sym(i);
                            if (strcmp(sym->category, cat_name) != 0) continue;
                            if (!docs_api_sym_matches(sym, q, cat_idx)) continue;

                            IG_BOX(&(ig_box_t){
                                .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.50f),
                                            .w = ig_pct(100.0f),
                                            .pad = compact ? ig_pad_xy_rem(0.85f, 0.75f)
                                                           : ig_pad_xy_rem(1.10f, 0.85f) },
                                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                            .border_w = 0.0f, .radius_rem = 0.65f,
                                            .elev = IG_ELEV_1, .inner_rim = 0.145f },
                            }) {
                                /* Card header: Name + Kind badge on line 1, subtle Header path on line 2 */
                                IG_COL(&(ig_col_t){ .gap = ig_rem(0.18f), .w = ig_pct(100.0f) }) {
                                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_x = IG_SPACE_BETWEEN,
                                                          .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                                        IG_BOX(&(ig_box_t){
                                            .layout = { .w = ig_grow(1.0f), .min_w = ig_px(0.0f) },
                                        }) {
                                            IG_TEXT(sym->name, &(ig_text_t){
                                                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
                                                .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .selectable = true,
                                            });
                                        }
                                        IG_BADGE(&(ig_badge_t){
                                            .text = docs_api_kind_label(sym->kind),
                                            .tone = docs_api_kind_tone(sym->kind),
                                        });
                                    }
                                    IG_TEXT(sym->header, &(ig_text_t){
                                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                                        .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .selectable = true,
                                    });
                                }

                                /* Syntax-highlighted C11 signature */
                                docs_mount_c11_sig(ctx, sym->signature);

                                /* Summary */
                                IG_TEXT(sym->summary, &(ig_text_t){
                                    .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY,
                                    .wrap = true, .selectable = true,
                                });

                                /* Compact Parameters (single scannable strip when present) */
                                if (sym->param_count > 0u) {
                                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.20f), .w = ig_pct(100.0f) }) {
                                        for (uint8_t pi = 0u; pi < sym->param_count; pi++) {
                                            char pline[256];
                                            snprintf(pline, sizeof(pline), "%s (%s) — %s",
                                                     sym->params[pi].name, sym->params[pi].type, sym->params[pi].desc);
                                            ig_node_t pnode = IG_TEXT(pline, &(ig_text_t){
                                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                                                .wrap = true, .selectable = true,
                                            });
                                            if (!ig_node_is_null(pnode)) {
                                                ig_text_span_t psp;
                                                memset(&psp, 0, sizeof(psp));
                                                psp.start     = 0u;
                                                psp.len       = (uint32_t)strlen(sym->params[pi].name);
                                                psp.fg_tok    = IG_TOK_ACCENT_FG;
                                                psp.monospace = true;
                                                ig_node_set_text_spans(ctx, pnode, &psp, 1u);
                                            }
                                        }
                                    }
                                }

                                /* Footer: Related quick-doc trigger + Jump to Guide link */
                                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_x = IG_SPACE_BETWEEN,
                                                      .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER, .wrap = true }) {
                                        docs_sym_ud_t *qdu = (docs_sym_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(docs_sym_ud_t));
                                        if (qdu) {
                                            qdu->drt     = drt;
                                            qdu->sym_idx = (int32_t)i;
                                            char qd_lbl[96];
                                            snprintf(qd_lbl, sizeof(qd_lbl), "Open quick docs for %s", sym->name);
                                            IG_BUTTON(&(ig_btn_t){
                                                .label = "Quick Doc", .a11y_label = qd_lbl,
                                                .variant = IG_BTN_GHOST,
                                                .on_click = docs_api_on_filter_related, .ud = qdu,
                                            });
                                        }
                                    }
                                    docs_sym_ud_t *gsu = (docs_sym_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(docs_sym_ud_t));
                                    if (gsu) {
                                        gsu->drt     = drt;
                                        gsu->sym_idx = (int32_t)i;
                                        int32_t ch_idx = docs_find_chapter_by_slug(sym->chapter_slug);
                                        const site_doc_guide_t *cg = site_get_doc_guide((uint32_t)ch_idx);
                                        char j_lbl[128];
                                        char j_href[48];
                                        snprintf(j_lbl, sizeof(j_lbl), "Jump to Guide: %s (%s)", cg->sidebar_label, sym->name);
                                        snprintf(j_href, sizeof(j_href), "#/docs/%s",
                                                 k_site_doc_meta[(ch_idx >= 0 && (uint32_t)ch_idx < SITE_DOC_COUNT)
                                                                     ? (uint32_t)ch_idx : 0u].slug);
                                        IG_BUTTON(&(ig_btn_t){
                                            .label = "Jump to Guide",
                                            .a11y_label = j_lbl,
                                            .href = j_href,
                                            .icon = IG_ICON_ARROW_RIGHT,
                                            .variant = IG_BTN_GHOST,
                                            .on_click = docs_api_on_jump_guide, .ud = gsu,
                                        });
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

/* ==================== Docs Navigation, Editorial Handbook Page & Sidebar ==================== */
#endif /* IGNI_FLAGSHIP_SITE_DOCS_DEMOS_MOUNT_H */
