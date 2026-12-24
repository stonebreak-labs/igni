#ifndef IGNI_FLAGSHIP_SITE_COMP_PLAYGROUND_H
#define IGNI_FLAGSHIP_SITE_COMP_PLAYGROUND_H
/* ── Page 11 (Shader Playground): Live Stonebreak GLSL 450 Shader ── */
#if !defined(IG_WASM_CHUNK) || defined(IG_WASM_CHUNK_SHADER_PG)
static void cw_shader_drs_cleanup(void *ud) {
    ig_ctx_t *ctx = (ig_ctx_t *)ud;
    if (ctx) ig_shader_set_dynamic_scale(ctx, false, 60.0f, 0.50f);
}

#include "shaders/playground_waves.h"
#endif

/* ── Mount the Live Interactive Playground for Component Page `idx` ── */
static void cw_mount_playground(ig_ctx_t *ctx, site_app_t *app, uint32_t idx, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;

    switch (idx) {
        case 0u: { /* overview: Search + Category Filter + 41-Component Visual Catalog Grid */
            IG_CARD(&(ig_card_t){
                .title    = "Interactive Component Catalog",
                .subtitle = "Filter all " IG_BENCH_COMPONENT_COUNT_STR " retained components by keyword or category, then click Inspect for live playgrounds and C11 API docs.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.75f),
            }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                    IG_TEXTFIELD(&(ig_textfield_t){
                        .doc         = app->cw_search_doc,
                        .value_sig   = app->cw_search_sig,
                        .placeholder = "Filter " IG_BENCH_COMPONENT_COUNT_STR " components...",
                        .a11y_label  = "Search component catalog",
                        .w           = compact ? ig_pct(100.0f) : ig_rem(22.0f),
                    });
                    ig_node_t clr_btn = IG_BUTTON(&(ig_btn_t){
                        .label = "Clear", .a11y_label = "Clear component search filter",
                        .icon = IG_ICON_CLOSE, .variant = IG_BTN_SURFACE,
                        .on_click = cw_on_clear_search, .ud = app,
                    });
                    site_btn_borderless(ctx, clr_btn);
                }
                IG_CHIP_FLOW(&(ig_chip_flow_t){
                    .labels     = k_cw_cat_labels,
                    .count      = 13u,
                    .active_sig = app->cw_cat_filter,
                });
            }

            /* Reactive catalog container */
            ig_node_t cat_host = ig_build_col(ctx, &(ig_col_t){ .gap = ig_rem(0.75f), .w = ig_pct(100.0f) });
            {
                ig_alloc_t a = ig_alloc_default();
                cw_slot_rt_t *rt = (cw_slot_rt_t *)ig_mem_calloc(&a, 1u, sizeof(cw_slot_rt_t));
                if (rt) {
                    rt->app          = app;
                    rt->host         = cat_host;
                    rt->parent_scope = ig_scope_current(ctx);
                    ig_on_cleanup(ctx, cw_slot_free, rt);
                    ig_effect_create(ctx, cw_overview_catalog_sync, rt);
                }
            }
            break;
        }

        case 1u: { /* buttons */
            IG_CARD(&(ig_card_t){
                .title    = "Live Button Playground",
                .subtitle = "Switch variants, toggle icon or disabled state, and click the live button below.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.65f),
            }) {
                IG_CHIP_FLOW(&(ig_chip_flow_t){
                    .labels     = k_cw_btn_variants,
                    .count      = 6u,
                    .active_sig = app->cw_btn_variant,
                });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(1.0f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = "Show Icon", .checked = app->cw_btn_icon });
                    IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = "Disabled",  .checked = app->cw_btn_disabled });
                }
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                .pad = ig_pad_xy_rem(0.95f, 0.80f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.50f },
                }) {
                    ig_node_t prev_host = ig_builder_parent(ctx);
                    ig_node_t *bg_ud = (ig_node_t *)ig_scope_alloc(ctx, sizeof(ig_node_t));
                    if (bg_ud) {
                        *bg_ud = prev_host;
                        ig_effect_create(ctx, cw_recessed_bg_sync, bg_ud);
                    }
                    ig_alloc_t a = ig_alloc_default();
                    cw_slot_rt_t *rt = (cw_slot_rt_t *)ig_mem_calloc(&a, 1u, sizeof(cw_slot_rt_t));
                    if (rt) {
                        rt->app          = app;
                        rt->host         = prev_host;
                        rt->parent_scope = ig_scope_current(ctx);
                        ig_on_cleanup(ctx, cw_slot_free, rt);
                        ig_effect_create(ctx, cw_btn_preview_sync, rt);
                    }
                }
                IG_TEXT_BIND(app->cw_btn_status, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
            }

            IG_GRID(&(ig_grid_t){
                .cols = "repeat(auto-fit, minmax(15rem, 1fr))",
                .gap  = ig_rem(0.85f),
            }) {
                IG_CARD(&(ig_card_t){ .title = "All Button Variants", .elev = IG_ELEV_1, .gap = ig_rem(0.55f) }) {
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {
                        IG_BUTTON(&(ig_btn_t){ .label = "Solid",    .icon = IG_ICON_ZAP,  .variant = IG_BTN_SOLID,   .on_click = cw_btn_on_preview_click, .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Tinted",   .icon = IG_ICON_PLAY, .variant = IG_BTN_TINTED,  .on_click = cw_btn_on_preview_click, .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Surface",  .variant = IG_BTN_SURFACE, .on_click = cw_btn_on_preview_click, .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Outline",  .variant = IG_BTN_OUTLINE, .on_click = cw_btn_on_preview_click, .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Ghost",    .variant = IG_BTN_GHOST,   .on_click = cw_btn_on_preview_click, .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Danger",   .icon = IG_ICON_CLOSE, .variant = IG_BTN_DANGER, .on_click = cw_btn_on_preview_click, .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Disabled", .variant = IG_BTN_SURFACE, .disabled = true });
                    }
                }
                IG_CARD(&(ig_card_t){ .title = "Icon Buttons & Badges", .elev = IG_ELEV_1, .gap = ig_rem(0.55f) }) {
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true, .align_y = IG_CENTER }) {
                        ig_node_t ib1 = IG_ICON_BUTTON(&(ig_icon_btn_t){ .icon = IG_ICON_SEARCH, .a11y_label = "Search action", .variant = IG_BTN_SOLID,   .on_click = cw_btn_on_icon_action, .ud = app });
                        ig_node_t ib2 = IG_ICON_BUTTON(&(ig_icon_btn_t){ .icon = IG_ICON_COPY,   .a11y_label = "Copy action",   .variant = IG_BTN_TINTED,  .on_click = cw_btn_on_icon_action, .ud = app });
                        ig_node_t ib3 = IG_ICON_BUTTON(&(ig_icon_btn_t){ .icon = IG_ICON_SETTINGS,.a11y_label = "Settings action",.variant = IG_BTN_SURFACE,.on_click = cw_btn_on_icon_action, .ud = app });
                        ig_node_t ib4 = IG_ICON_BUTTON(&(ig_icon_btn_t){ .icon = IG_ICON_EYE,    .a11y_label = "Inspect action",.variant = IG_BTN_OUTLINE, .on_click = cw_btn_on_icon_action, .ud = app });
                        if (app->tooltips) {
                            ig_tooltip_attach(app->tooltips, ib1, "Solid Icon Button");
                            ig_tooltip_attach(app->tooltips, ib2, "Tinted Icon Button");
                            ig_tooltip_attach(app->tooltips, ib3, "Surface Icon Button");
                            ig_tooltip_attach(app->tooltips, ib4, "Outline Icon Button");
                        }
                    }
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.22f), .wrap = true }) {
                        IG_BADGE(&(ig_badge_t){ .text = "DEFAULT", .tone = IG_TONE_DEFAULT });
                        IG_BADGE(&(ig_badge_t){ .text = "ACCENT",  .tone = IG_TONE_ACCENT });
                        IG_BADGE(&(ig_badge_t){ .text = "SUCCESS", .tone = IG_TONE_SUCCESS });
                        IG_BADGE(&(ig_badge_t){ .text = "WARNING", .tone = IG_TONE_WARNING });
                        IG_BADGE(&(ig_badge_t){ .text = "DANGER",  .tone = IG_TONE_DANGER });
                        IG_BADGE(&(ig_badge_t){ .text = "MUTED",   .tone = IG_TONE_MUTED });
                    }
                }
            }
            break;
        }

        case 2u: { /* selection */
            app->cw_sel_layout_base = ig_layout_stats(ctx).layout_pass_count;
            IG_CARD(&(ig_card_t){
                .title    = "Selection Controls Playground",
                .subtitle = "Toggle any switch, checkbox, radio, segment, or select option — watch Layout passes delta remain 0.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.85f),
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.85f, 0.65f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.45f },
                }) {
                    IG_TEXT_BIND(app->cw_sel_readout, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true, .fixed_box = true,
                    });
                }

                IG_GRID(&(ig_grid_t){
                    .cols = "repeat(auto-fit, minmax(15rem, 1fr))",
                    .gap  = ig_rem(0.90f),
                }) {
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.65f) }) {
                        IG_CHECKBOX(&(ig_checkbox_t){
                            .label = "Spring Checkbox", .sublabel = "Zero-layout spring checkmark",
                            .checked = app->cw_sel_chk, .on_change = cw_sel_on_bool, .ud = app,
                        });
                        IG_TOGGLE_SWITCH(&(ig_switch_t){
                            .label = "Spring Toggle Switch", .sublabel = "144Hz GPU thumb spring",
                            .checked = app->cw_sel_sw, .on_change = cw_sel_on_bool, .ud = app,
                        });
                        IG_SELECT(&(ig_select_t){
                            .label = "Theme Preset", .options = k_cw_sel_opts, .count = 4u,
                            .selected = app->cw_sel_drop, .on_change = cw_sel_on_idx, .ud = app,
                        });
                    }
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.75f) }) {
                        IG_TEXT("Radio Group", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY });
                        IG_RADIO_GROUP(&(ig_radio_group_t){
                            .options = k_cw_sel_radios, .count = 3u, .selected = app->cw_sel_radio,
                            .horizontal = false, .a11y_label = "Target runtime radio group",
                            .on_change = cw_sel_on_idx, .ud = app,
                        });
                        IG_TEXT("Segmented Control", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY });
                        IG_SEGMENTED(&(ig_segmented_t){
                            .labels = k_cw_sel_segs, .count = 3u, .active = app->cw_sel_seg,
                            .a11y_label = "Optical mode segmented control",
                            .on_change = cw_sel_on_idx, .ud = app,
                        });
                    }
                }
            }
            break;
        }

        case 3u: { /* sliders */
            IG_CARD(&(ig_card_t){
                .title    = "Synchronized Float Signal Playground",
                .subtitle = "All four controls bind to one single reactive f32 signal for 144Hz lockstep updates.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.85f),
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.85f, 0.65f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.45f },
                }) {
                    IG_TEXT_BIND(app->cw_sl_readout, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
                    });
                }

                {
                    ig_node_t pbtns[5];
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {
                        pbtns[0] = IG_BUTTON(&(ig_btn_t){ .label = "0%",   .a11y_label = "Set shared value to 0 percent",   .variant = IG_BTN_SURFACE, .on_click = cw_sl_set_0,   .ud = app });
                        pbtns[1] = IG_BUTTON(&(ig_btn_t){ .label = "25%",  .a11y_label = "Set shared value to 25 percent",  .variant = IG_BTN_SURFACE, .on_click = cw_sl_set_25,  .ud = app });
                        pbtns[2] = IG_BUTTON(&(ig_btn_t){ .label = "50%",  .a11y_label = "Set shared value to 50 percent",  .variant = IG_BTN_SURFACE, .on_click = cw_sl_set_50,  .ud = app });
                        pbtns[3] = IG_BUTTON(&(ig_btn_t){ .label = "75%",  .a11y_label = "Set shared value to 75 percent",  .variant = IG_BTN_SURFACE, .on_click = cw_sl_set_75,  .ud = app });
                        pbtns[4] = IG_BUTTON(&(ig_btn_t){ .label = "100%", .a11y_label = "Set shared value to 100 percent", .variant = IG_BTN_SURFACE, .on_click = cw_sl_set_100, .ud = app });
                    }
                    ig_alloc_t a = ig_alloc_default();
                    cw_sl_presets_rt_t *prt = (cw_sl_presets_rt_t *)ig_mem_calloc(&a, 1u, sizeof(cw_sl_presets_rt_t));
                    if (prt) {
                        prt->app = app;
                        for (int i = 0; i < 5; i++) {
                            prt->btns[i] = pbtns[i];
                            prt->lbls[i] = ig_node_first_child(ctx, pbtns[i]);
                        }
                        ig_on_cleanup(ctx, cw_sl_presets_free, prt);
                        ig_effect_create(ctx, cw_sl_presets_sync, prt);
                    }
                }

                IG_GRID(&(ig_grid_t){
                    .cols = "repeat(auto-fit, minmax(14rem, 1fr))",
                    .gap  = ig_rem(1.0f),
                }) {
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.75f) }) {
                        IG_SLIDER(&(ig_slider_t){
                            .label = "Horizontal Slider", .value = app->cw_sl_val,
                            .min_val = 0.0f, .max_val = 1.0f, .step = 0.05f,
                        });
                        IG_PROGRESS_BAR(&(ig_progress_t){
                            .label = "Progress (Accent)", .value = app->cw_sl_val,
                            .tone = IG_TONE_ACCENT, .w = ig_pct(100.0f),
                        });
                        IG_PROGRESS_BAR(&(ig_progress_t){
                            .label = "Progress (Success)", .value = app->cw_sl_val,
                            .tone = IG_TONE_SUCCESS, .w = ig_pct(100.0f),
                        });
                    }
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(1.25f), .align_x = IG_CENTER, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                        IG_SLIDER_V(&(ig_slider_v_t){
                            .label = "Vertical", .value = app->cw_sl_val,
                            .min_val = 0.0f, .max_val = 1.0f, .step = 0.05f, .h = ig_rem(8.5f),
                        });
                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.45f), .align_x = IG_CENTER }) {
                            IG_PROGRESS_RING(&(ig_progress_ring_t){
                                .label = "Vector Ring", .value = app->cw_sl_val,
                                .size_rem = 4.6f, .stroke_px = 5.0f, .tone = IG_TONE_ACCENT,
                            });
                            ig_node_t rlbl = IG_TEXT_BIND(app->cw_sl_ring_lbl, &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                                .monospace = true, .fixed_box = true,
                            });
                            ig_layout_in_t rli = *ig_node_get_layout(ctx, rlbl);
                            rli.min_w = ig_rem(10.5f);
                            ig_node_set_layout(ctx, rlbl, &rli);
                        }
                    }
                }
            }
            break;
        }

        case 4u: { /* text-inputs */
            IG_CARD(&(ig_card_t){
                .title    = "Single-Line TextField (UTF-8 Gap Buffer)",
                .subtitle = "Click anywhere to place the cursor, type, select words, or press Clear.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.65f),
            }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.50f), .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                    IG_TEXTFIELD(&(ig_textfield_t){
                        .doc         = app->cw_tf_doc,
                        .value_sig   = app->cw_tf_val,
                        .placeholder = "Type UTF-8 text here...",
                        .a11y_label  = "Demo single-line text field",
                        .w           = compact ? ig_pct(100.0f) : ig_rem(22.0f),
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Clear", .a11y_label = "Clear text field",
                        .icon = IG_ICON_CLOSE, .variant = IG_BTN_SURFACE,
                        .on_click = cw_tf_on_clear, .ud = app,
                    });
                }
                IG_TEXT_BIND(app->cw_tf_stats, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
            }

            IG_CARD(&(ig_card_t){
                .title    = "Multiline C11 Syntax-Highlighted Code Editor",
                .subtitle = "Supports double-click word select, triple-click line select, drag select, clipboard, and coalesced Undo/Redo.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.65f),
            }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                    IG_TEXT_BIND(app->cw_ed_stats, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .wrap = true }) {
                        IG_BUTTON(&(ig_btn_t){ .label = "Undo", .variant = IG_BTN_SURFACE, .on_click = cw_ed_on_undo, .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Redo", .variant = IG_BTN_SURFACE, .on_click = cw_ed_on_redo, .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Copy", .icon = IG_ICON_COPY, .variant = IG_BTN_GHOST, .on_click = cw_ed_on_copy, .ud = app });
                    }
                }
                IG_CODE_EDITOR(&(ig_editor_t){
                    .doc = app->cw_ed_doc, .lang = IG_LANG_C11, .line_numbers = true,
                    .w = ig_pct(100.0f), .h = ig_rem(11.0f), .a11y_label = "Component wiki C11 code editor",
                });
            }

            IG_CARD(&(ig_card_t){
                .title    = "Shell Command Bar (IG_SHELL_CMD)",
                .subtitle = "Compact terminal strip with built-in shell syntax highlighting, horizontal scroll, and one-click copy feedback.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.55f),
            }) {
                IG_SHELL_CMD(&(ig_shell_cmd_t){
                    .cmd             = "igni verify --bin ./bin/igni-site --view default: --fonts 12,16,20",
                    .desc            = "Click the copy icon on the right to copy the command to your clipboard.",
                    .show_copy_toast = true,
                });
            }

            IG_CARD(&(ig_card_t){
                .title    = "Selectable Copyable Code Block",
                .subtitle = "Read-only syntax-highlighted block supporting drag selection and Ctrl+C.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.55f),
            }) {
                ig_node_t cb_sc = ig_build_box(ctx, &(ig_box_t){ .layout = { .w = ig_pct(100.0f) } });
                ig_layout_in_t cbli = *ig_node_get_layout(ctx, cb_sc);
                cbli.scroll_x = true;
                cbli.clip_overflow = true;
                ig_node_set_layout(ctx, cb_sc, &cbli);
                IG_INTO(cb_sc) {
                    ig_build_code_block(ctx,
                        "/* Drag-select any line and press Ctrl+C */\n"
                        "ig_audit_report_t rep;\n"
                        "ig_audit_report_init(&rep, ig_alloc_default());\n"
                        "bool ok = ig_audit_window(ctx, win, &rep);",
                        IG_LANG_C11, "Read-only C11 code block");
                }
            }
            break;
        }

        case 5u: { /* prose */
            IG_CARD(&(ig_card_t){
                .title    = "Live Inline Code-Chip Prose",
                .subtitle = "Backticked tokens render at 88% optical scale with reserved pill insets. Click any linked chip below to inspect its signature.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.75f),
            }) {
                IG_PROSE(&(ig_prose_t){
                    .text          = "Allocate per-view state with `ig_scope_alloc()`, coalesce multi-signal writes inside `IG_BATCH()`, "
                                     "and verify zero layout or contrast defects via `ig_audit_window()`. Adjacent `(`, `)`, and `,` punctuation "
                                     "never collides with pill edges at 1.0x, 1.25x, or 1.5x DPI.",
                    .role          = IG_TYPE_BODY,
                    .fg_tok        = IG_TOK_FG_PRIMARY,
                    .resolve_link  = cw_prose_resolve,
                    .on_link_click = cw_prose_on_link,
                    .ud            = app,
                });
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.85f, 0.55f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.45f },
                }) {
                    IG_TEXT_BIND(app->cw_prose_status, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true, .selectable = true,
                    });
                }
            }
            break;
        }

        case 6u: { /* textarea */
            IG_CARD(&(ig_card_t){
                .title    = "Live Multi-Line Soft-Wrapping TextArea",
                .subtitle = "Proportional UTF-8 gap-buffer input growing smoothly from 3 to 6 rows before scrolling. Press Ctrl+Enter to submit.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.65f),
            }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                    IG_TEXT_BIND(app->cw_ta_stats, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .wrap = true }) {
                        IG_BUTTON(&(ig_btn_t){ .label = "Undo",  .variant = IG_BTN_SURFACE, .on_click = cw_ta_on_undo,  .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Redo",  .variant = IG_BTN_SURFACE, .on_click = cw_ta_on_redo,  .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Clear", .icon = IG_ICON_CLOSE, .variant = IG_BTN_GHOST, .on_click = cw_ta_on_clear, .ud = app });
                    }
                }
                IG_TEXTAREA(&(ig_textarea_t){
                    .doc        = app->cw_ta_doc,
                    .value_sig  = app->cw_ta_val,
                    .placeholder= "Write notes or review feedback (Ctrl+Enter submits)...",
                    .a11y_label = "Component wiki soft-wrapping text area",
                    .min_rows   = 3u,
                    .max_rows   = 6u,
                    .on_submit  = cw_ta_on_submit,
                    .ud         = app,
                });
            }
            break;
        }

        case 7u: { /* layout-nav */
            static const char *const k_ltabs[3] = { "Overview", "Constraints", "Scroll" };
            static const char *const k_lbc[4]   = { "Workspace", "src", "core", "ig_layout.c" };
            static const char *const k_lchips[6]= { "Flexbox", "Flex-Wrap", "CSS Grid", "rem Units", "Sticky", "Zero-Overflow" };
            const ig_nav_item_t demo_nav_items[3] = {
                { "Overview",    IG_ICON_LAYERS,   "1", NULL, NULL, NULL },
                { "Constraints", IG_ICON_SLIDERS,  "2", NULL, NULL, NULL },
                { "Scroll",      IG_ICON_TERMINAL, "3", NULL, NULL, NULL },
            };

            IG_CARD(&(ig_card_t){
                .title    = "Responsive Nav Menu & Declarative Breakpoints",
                .subtitle = "IG_NAV_MENU renders inline tabs on wide screens and swaps automatically to an accessible Hamburger popover below collapse_rem.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.75f),
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                .wrap = true, .gap = ig_rem(0.50f), .pad = ig_pad_xy_rem(0.60f, 0.45f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.45f },
                }) {
                    IG_NAV_MENU(&(ig_nav_menu_spec_t){
                        .items            = demo_nav_items,
                        .item_count       = 3u,
                        .active_sig       = app->cw_ln_tab,
                        .collapse_rem     = 58.0f,
                        .menu_label       = "Demo navigation menu",
                        .show_active_pill = true,
                    });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER }) {
                        IG_BADGE(&(ig_badge_t){ .text = "MD+ Visible", .tone = IG_TONE_ACCENT, .show_from_bp = IG_FROM_BP(IG_BP_MD) });
                        IG_BADGE(&(ig_badge_t){ .text = "Compact <= SM", .tone = IG_TONE_SUCCESS, .show_until_bp = IG_UNTIL_BP(IG_BP_SM) });
                    }
                }
            }

            IG_CARD(&(ig_card_t){
                .title    = "Tabs, Breadcrumbs, Chip Flow & Accordions",
                .subtitle = "Click any breadcrumb, tab, wrapping chip, or disclosure header.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.75f),
            }) {
                IG_TABS(&(ig_tabs_t){ .labels = k_ltabs, .count = 3u, .active = app->cw_ln_tab, .a11y_label = "Demo tabs" });
                IG_BREADCRUMBS(&(ig_breadcrumbs_t){ .items = k_lbc, .count = 4u, .on_click = cw_ln_on_bc, .ud = app });
                IG_TEXT_BIND(app->cw_ln_bc_txt, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
                IG_TEXT("Wrapping Chip Flow (flex_wrap):", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true });
                IG_CHIP_FLOW(&(ig_chip_flow_t){ .labels = k_lchips, .count = 6u, .active_sig = app->cw_ln_chip });

                IG_ACCORDION(&(ig_accordion_t){ .title = "Accordion #1 — Scope-Owned Body", .badge = "Open", .open = app->cw_ln_acc1 }) {
                    IG_TEXT("Disposing an accordion branch cancels every child event listener automatically.",
                             &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                }
                IG_ACCORDION(&(ig_accordion_t){ .title = "Accordion #2 — Nested Smooth Scroll", .badge = "144Hz", .open = app->cw_ln_acc2 }) {
                    IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .w = ig_pct(100.0f), .h = ig_rem(6.0f), .pad = ig_pad_trbl_rem(0.50f, 1.05f, 0.50f, 0.50f) }) {
                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.35f), .w = ig_pct(100.0f) }) {
                            for (int k = 1; k <= 8; k++) {
                                char row_s[64];
                                snprintf(row_s, sizeof(row_s), "Scrollable item #%d — 0 layout passes while wheeling", k);
                                IG_TEXT(row_s, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                            }
                        }
                    }
                }
            }

            IG_CARD(&(ig_card_t){
                .title    = "Resizable Split Panes (Horizontal & Vertical)",
                .subtitle = "Drag dividers to resize or double-click any handle to snap back to its default ratio.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.65f),
            }) {
                IG_BUTTON(&(ig_btn_t){
                    .label = "Reset Split Ratios", .icon = IG_ICON_LAYERS,
                    .variant = IG_BTN_SURFACE, .on_click = cw_ln_on_reset_splits, .ud = app,
                });
                if (compact) {
                    ig_split_nodes_t vsp = ig_build_split_pane(ctx, &(ig_split_pane_t){
                        .vertical = true, .ratio = app->cw_ln_vsplit,
                        .default_ratio = 0.50f, .min_ratio = 0.25f, .max_ratio = 0.75f,
                        .w = ig_pct(100.0f), .h = ig_rem(11.0f), .a11y_label = "Demo vertical split pane",
                    });
                    IG_INTO(vsp.pane_a) {
                        IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .fill = true, .pad = ig_pad_trbl_rem(0.55f, 1.05f, 0.55f, 0.55f) }) {
                            IG_TEXT("Top Pane (drag divider below)", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                        }
                    }
                    IG_INTO(vsp.pane_b) {
                        IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .fill = true, .pad = ig_pad_trbl_rem(0.55f, 1.05f, 0.55f, 0.55f) }) {
                            IG_TEXT("Bottom Pane (double-click handle to reset)", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                        }
                    }
                } else {
                    ig_split_nodes_t hsp = ig_build_split_pane(ctx, &(ig_split_pane_t){
                        .vertical = false, .ratio = app->cw_ln_hsplit,
                        .default_ratio = 0.44f, .min_ratio = 0.25f, .max_ratio = 0.75f,
                        .w = ig_pct(100.0f), .h = ig_rem(11.5f), .a11y_label = "Demo horizontal split pane",
                    });
                    IG_INTO(hsp.pane_a) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_rem(0.75f), .gap = ig_rem(0.30f) },
                            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f, .radius_rem = 0.45f },
                        }) {
                            IG_TEXT("Left Pane (H-Split)", &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
                            IG_TEXT("Drag the divider horizontally or double-click to reset.", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                        }
                    }
                    IG_INTO(hsp.pane_b) {
                        ig_split_nodes_t vsp = ig_build_split_pane(ctx, &(ig_split_pane_t){
                            .vertical = true, .ratio = app->cw_ln_vsplit,
                            .default_ratio = 0.50f, .min_ratio = 0.28f, .max_ratio = 0.72f,
                            .fill = true, .w = ig_pct(100.0f), .a11y_label = "Demo nested vertical split pane",
                        });
                        IG_INTO(vsp.pane_a) {
                            IG_BOX(&(ig_box_t){
                                .layout = { .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_rem(0.65f) },
                                .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f, .radius_rem = 0.45f },
                            }) {
                                IG_TEXT("Top-Right Pane (V-Split)", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                            }
                        }
                        IG_INTO(vsp.pane_b) {
                            IG_BOX(&(ig_box_t){
                                .layout = { .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_rem(0.65f) },
                                .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f, .radius_rem = 0.45f },
                            }) {
                                IG_TEXT("Bottom-Right Pane (V-Split)", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                            }
                        }
                    }
                }
            }
            break;
        }

        case 8u: { /* data-views */
            IG_GRID(&(ig_grid_t){
                .cols = "repeat(auto-fit, minmax(16rem, 1fr))",
                .gap  = ig_rem(0.85f),
            }) {
                IG_CARD(&(ig_card_t){ .title = "Key-Value Telemetry Rows", .elev = IG_ELEV_1, .gap = ig_rem(0.45f) }) {
                    IG_KV_ROW(&(ig_kv_row_t){ .key = "Core WASM",        .value = IG_BENCH_CORE_WASM_PAREN_STR,   .tone = IG_TONE_SUCCESS });
                    IG_KV_ROW(&(ig_kv_row_t){ .key = "Signal Flush",     .value = IG_BENCH_PAINT_NS_STR " / op",  .tone = IG_TONE_ACCENT });
                    IG_KV_ROW(&(ig_kv_row_t){ .key = "100k Virtual List",.value = IG_BENCH_VSCROLL_US_STR,        .tone = IG_TONE_DEFAULT });
                    IG_KV_ROW(&(ig_kv_row_t){ .key = "Idle dGPU VRAM",   .value = "0 MiB",                         .tone = IG_TONE_SUCCESS });
                }
                IG_CARD(&(ig_card_t){ .title = "Vector Sparkline", .elev = IG_ELEV_1, .gap = ig_rem(0.55f) }) {
                    IG_SPARKLINE(&(ig_sparkline_t){
                        .samples = app->cw_dv_spark_samples, .count = 16u,
                        .version_sig = app->cw_dv_spark_ver, .tone = IG_TONE_ACCENT,
                        .area_fill = true, .w = ig_pct(100.0f), .h = ig_rem(5.0f),
                        .a11y_label = "Live data views vector sparkline",
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Push Live Sample", .icon = IG_ICON_ZAP,
                        .variant = IG_BTN_TINTED, .on_click = cw_dv_on_push_spark, .ud = app,
                    });
                }
            }

            IG_CARD(&(ig_card_t){
                .title    = "Sortable Data Table",
                .subtitle = "Click any column header to sort ascending/descending; click a row to select.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.60f),
            }) {
                ig_node_t tsc = ig_build_box(ctx, &(ig_box_t){ .layout = { .w = ig_pct(100.0f) } });
                ig_layout_in_t tli = *ig_node_get_layout(ctx, tsc);
                tli.scroll_x = true; tli.clip_overflow = true;
                ig_node_set_layout(ctx, tsc, &tli);
                IG_INTO(tsc) {
                    IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .min_w = ig_rem(26.0f) } }) {
                        static const ig_table_col_t k_dc[4] = {
                            { "Subsystem", 1.3f, true }, { "Latency", 0.9f, true },
                            { "Memory",    1.0f, true }, { "Status",  0.9f, true },
                        };
                        static const char *const k_dr[4 * 4] = {
                            "Signal Graph",    IG_BENCH_PAINT_NS_STR,   "SoA flat",   "Verified",
                            "Dirty Layout",    IG_BENCH_SUBTREE_MS_STR, IG_BENCH_SUBTREE_VISITS_STR " visits", "Verified",
                            "Virtual List",    IG_BENCH_VSCROLL_US_STR, "O(visible)", "Verified",
                            "Kawase Backdrop", "0.42 ms",                "Pooled RT",  "Verified",
                        };
                        IG_TABLE(&(ig_table_t){
                            .cols = k_dc, .col_count = 4u, .cells = k_dr, .row_count = 4u,
                            .selected_row = app->cw_dv_tbl_sel, .sort_col = app->cw_dv_tbl_sort,
                            .sort_asc = app->cw_dv_tbl_asc, .a11y_label = "Sortable subsystem metrics table",
                        });
                    }
                }
            }

            IG_CARD(&(ig_card_t){
                .title    = "100,000-Row Virtualized List",
                .subtitle = "Scroll through 100,000 rows while Igni mounts only the rows currently on screen.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.55f),
            }) {
                IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .h = ig_rem(10.5f) } }) {
                    (void)ig_build_vlist(ctx, &(ig_vlist_t){
                        .total_count    = app->cw_dv_vlist_total,
                        .selected_index = app->cw_dv_vlist_sel,
                        .row_height_rem = 2.0f,
                        .overscan       = 3u,
                        .fill           = true,
                        .w              = ig_pct(100.0f),
                        .a11y_label     = "100,000-row virtualized demo list",
                        .key_fn         = cw_dv_vlist_key,
                        .mount_row      = cw_dv_vlist_mount_row,
                        .ud             = app,
                    });
                }
            }

            IG_GRID(&(ig_grid_t){
                .cols = "repeat(auto-fit, minmax(16rem, 1fr))",
                .gap  = ig_rem(0.85f),
            }) {
                IG_CARD(&(ig_card_t){ .title = "Collapsible Tree View", .elev = IG_ELEV_1, .gap = ig_rem(0.50f) }) {
                    IG_TREE(&(ig_tree_t){
                        .items = app->cw_dv_tree_items, .count = 7u,
                        .selected_id = app->cw_dv_tree_sel, .h = ig_rem(10.0f),
                        .w = ig_pct(100.0f), .a11y_label = "Component wiki collapsible tree",
                    });
                }
                IG_CARD(&(ig_card_t){ .title = "Drag-and-Drop Reorder List", .elev = IG_ELEV_1, .gap = ig_rem(0.50f) }) {
                    IG_DND_LIST(&(ig_dnd_list_t){
                        .items = app->cw_dv_dnd_items, .count = 4u,
                        .w = ig_pct(100.0f), .a11y_label = "Drag and drop reorder demo list",
                        .on_reorder = cw_dv_on_dnd, .ud = app,
                    });
                }
            }
            break;
        }

        case 9u: /* overlays-nav */
        default: {
            IG_CARD(&(ig_card_t){
                .title    = "Live Overlay & Universal Navigation Triggers",
                .subtitle = "Trigger every frosted overlay, cascading menu, toast, tooltip, and keyboard nav overlay directly below.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.80f),
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.85f, 0.60f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.45f },
                }) {
                    IG_TEXT_BIND(app->cw_ov_status, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
                }

                IG_TEXT("Layered Surfaces & Menus:", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.50f), .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Open Modal", .a11y_label = "Open Frosted Modal",
                        .icon = IG_ICON_WINDOW, .variant = IG_BTN_SOLID,
                        .on_click = cw_ov_modal_open, .ud = app,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Side Drawer", .a11y_label = "Toggle Side Drawer",
                        .icon = IG_ICON_LAYERS, .variant = IG_BTN_TINTED,
                        .on_click = cw_ov_drawer_tog, .ud = app,
                    });
                    app->cw_ov_pop_anchor = IG_BUTTON(&(ig_btn_t){
                        .label = "Open Popover", .a11y_label = "Toggle Anchored Popover",
                        .icon = IG_ICON_SPARKLES, .variant = IG_BTN_SURFACE,
                        .on_click = cw_ov_popover_tog, .ud = app,
                    });
                    app->cw_ov_menu_anchor = IG_BUTTON(&(ig_btn_t){
                        .label = "Context Menu", .a11y_label = "Open Cascading Context Menu",
                        .icon = IG_ICON_MENU, .variant = IG_BTN_OUTLINE,
                        .on_click = cw_ov_cmenu_open, .ud = app,
                    });
                }

                IG_TEXT("Toasts, Tooltips & Universal DevTools:", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.50f), .wrap = true }) {
                    ig_node_t tip_btn = IG_BUTTON(&(ig_btn_t){
                        .label = "Hover Tooltip", .a11y_label = "Hover for viewport-clamped tooltip",
                        .icon = IG_ICON_EYE, .variant = IG_BTN_SURFACE,
                        .on_click = cw_ov_toast_ok, .ud = app,
                    });
                    if (app->tooltips) {
                        ig_tooltip_attach(app->tooltips, tip_btn, "Viewport-clamped tooltip (stays inside margins at any DPI)");
                    }
                    IG_BUTTON(&(ig_btn_t){ .label = "Success Toast", .variant = IG_BTN_SURFACE, .on_click = cw_ov_toast_ok,   .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = "Warn Toast",    .variant = IG_BTN_SURFACE, .on_click = cw_ov_toast_warn, .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = compact ? "Palette" : "Command Palette (Ctrl+K)", .a11y_label = "Open Command Palette", .icon = IG_ICON_SEARCH, .variant = IG_BTN_TINTED,  .on_click = cw_ov_palette,   .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = compact ? "Hints"   : "Vimium Hints (Ctrl+J)",    .a11y_label = "Toggle Vimium Hints",  .icon = IG_ICON_ZAP,    .variant = IG_BTN_OUTLINE, .on_click = cw_ov_hints,     .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = compact ? "Inspect" : "Inspector (Ctrl+Shift+I)", .a11y_label = "Toggle Element Inspector", .icon = IG_ICON_EYE, .variant = IG_BTN_OUTLINE, .on_click = cw_ov_inspector, .ud = app });
                }
            }

            IG_MODAL(&(ig_modal_t){ .title = "Focus-Trapped Frosted Modal", .open = app->cw_ov_modal }) {
                IG_TEXT("Tab cycles strictly inside this frosted dialog. Press Escape or click Close Modal to restore focus.",
                         &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){ .label = "Close Modal", .variant = IG_BTN_SOLID, .on_click = cw_ov_modal_close, .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = "Push Toast",  .variant = IG_BTN_SURFACE, .on_click = cw_ov_toast_ok,  .ud = app });
                }
            }
            IG_DRAWER(&(ig_drawer_t){ .title = "Slide-In Frosted Drawer", .open = app->cw_ov_drawer }) {
                IG_TEXT("Contextual side drawer with Dual Kawase blur, scrim dismiss, and Escape close.",
                         &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                IG_BUTTON(&(ig_btn_t){ .label = "Dismiss Drawer", .variant = IG_BTN_SURFACE, .on_click = cw_ov_drawer_tog, .ud = app });
            }
            IG_POPOVER(&(ig_popover_t){ .anchor = app->cw_ov_pop_anchor, .open = app->cw_ov_popover, .a11y_label = "Anchored demo popover" }) {
                IG_TEXT("Anchored popover automatically flips near window edges. Tab through actions or past the last button to continue.",
                         &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){ .label = "Push Toast", .a11y_label = "Push Popover Toast", .variant = IG_BTN_TINTED, .on_click = cw_ov_toast_ok, .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = "Close Popover", .variant = IG_BTN_GHOST, .on_click = cw_ov_popover_tog, .ud = app });
                }
            }
            break;
        }

        case 10u: { /* shader-canvas: Pre-Compiled Single-Source SHADER_CANVAS (0 GLSL Editor) */
            static const char *const k_sh_modes[3] = { "Spectrum", "Waveform", "Radial" };
            ig_shader_t sh = site_music_viz_register(ctx);
            cw_sh_rt_t *srt = (cw_sh_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_sh_rt_t));
            if (srt) {
                srt->app         = app;
                srt->layout_base = ig_layout_stats(ctx).layout_pass_count;
                site_viz_init_frozen_pose(&srt->sim, 0, ig_sig_get_f32(ctx, app->cw_sh_intensity));
            }

            IG_CARD(&(ig_card_t){
                .title    = "Live Pre-Compiled Shader Canvas",
                .subtitle = "Single-source GLSL 450 compiled at build time into SPIR-V, WebGPU WGSL, and WebGL2 via igni shader compile. Click the canvas or toggle Play/Pause and sliders to update u_params with 0 layout passes.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.75f),
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .pad = ig_pad_xy_rem(0.75f, 0.50f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.45f },
                }) {
                    ig_node_t st_host = ig_builder_parent(ctx);
                    ig_node_t *st_ud = (ig_node_t *)ig_scope_alloc(ctx, sizeof(ig_node_t));
                    if (st_ud) {
                        *st_ud = st_host;
                        ig_effect_create(ctx, cw_recessed_bg_sync, st_ud);
                    }
                    IG_TEXT_BIND(app->cw_sh_status, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true, .fixed_box = true,
                    });
                }

                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.60f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                    IG_SEGMENTED(&(ig_segmented_t){
                        .labels = k_sh_modes, .count = 3u, .active = app->cw_sh_mode,
                        .a11y_label = "Shader Canvas visualizer mode",
                    });
                    IG_BOX(&(ig_box_t){ .layout = { .w = ig_rem(11.2f), .no_shrink = true } }) {
                        IG_TOGGLE_SWITCH(&(ig_switch_t){
                            .label = "Play / Pause",
                            .checked = app->cw_sh_playing,
                        });
                    }
                }

                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_pct(100.0f), .h = ig_rem(compact ? 11.5f : 14.0f), .clip_overflow = true },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1 },
                }) {
                    float init_p[IG_SHADER_MAX_PARAMS];
                    site_viz_pack_params(srt ? &srt->sim : NULL,
                                         ig_sig_get_i32(ctx, app->cw_sh_mode), true,
                                         0.50f, ig_sig_get_f32(ctx, app->cw_sh_intensity),
                                         false, ig_rgba(0, 0, 0, 0), 0.96f, 0.22f, init_p);
                    ig_node_t cv = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                        .shader              = sh,
                        .w                   = ig_pct(100.0f),
                        .h                   = ig_pct(100.0f),
                        .radius_rem          = 0.65f,
                        .animate_sig         = app->cw_sh_playing,
                        .on_frame            = cw_sh_on_frame,
                        .on_frame_ud         = srt,
                        .initial_params      = init_p,
                        .initial_param_count = IG_SHADER_MAX_PARAMS,
                        .a11y_label          = "Live GPU Shader Canvas preview (click to cycle Spectrum, Waveform, Radial)",
                        .on_click            = cw_sh_on_cycle,
                        .on_click_ud         = app,
                    });
                    if (srt) {
                        srt->canvas = cv;
                        (void)ig_effect_create(ctx, cw_sh_sync_effect, srt);
                    }
                }

                IG_GRID(&(ig_grid_t){
                    .cols = "repeat(auto-fit, minmax(11.5rem, 1fr))",
                    .gap  = ig_rem(0.85f),
                }) {
                    IG_SLIDER(&(ig_slider_t){
                        .label = "Speed", .value = app->cw_sh_speed,
                        .min_val = 0.25f, .max_val = 2.50f, .step = 0.05f,
                    });
                    IG_SLIDER(&(ig_slider_t){
                        .label = "Frequency", .value = app->cw_sh_freq,
                        .min_val = 0.50f, .max_val = 2.50f, .step = 0.05f,
                    });
                    IG_SLIDER(&(ig_slider_t){
                        .label = "Glow", .value = app->cw_sh_intensity,
                        .min_val = 0.40f, .max_val = 1.60f, .step = 0.05f,
                    });
                }
            }
            break;
        }

        case 11u: { /* shader-playground: Live Editable GLSL 450 Shader Playground (Chunk-Local WASM) */
#if !defined(IG_WASM_CHUNK) || defined(IG_WASM_CHUNK_SHADER_PG)
            ig_sig_t freq_sig = ig_sig_f32(ctx, 2.20f);
            ig_sig_t glow_sig = ig_sig_f32(ctx, 1.05f);

            /* Enable adaptive DRS for full-viewport shaders while on this page (1.0x on fast GPUs,
             * automatic step-down on low-CU iGPUs so live preview stays smooth; restored on exit). */
            ig_shader_set_dynamic_scale(ctx, true, 60.0f, 0.50f);
            ig_on_cleanup(ctx, cw_shader_drs_cleanup, ctx);

            IG_CARD(&(ig_card_t){
                .title    = "Live GLSL 450 Shader Playground",
                .subtitle = "Edit single-source GLSL 450 and press Compile & Run (or Ctrl+Enter). Compiles in-memory to WebGPU WGSL & WebGL2 in WASM and to SPIR-V via glslc natively; sliders update u_params[0].xyz with 0 layout passes.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.75f),
            }) {
                ig_shader_desc_t pg_desc = ig_shader_desc_playground_waves("site.cw.shader_playground");
                ig_shader_t pg_sh = ig_shader_register_glsl(ctx, &pg_desc, NULL, 0u);
                (void)IG_SHADER_PLAYGROUND(&(ig_shader_playground_t){
                    .title          = "Stonebreak Energy Waves (GLSL 450)",
                    .shader_name    = "site.cw.shader_playground",
                    .initial_shader = pg_sh,
                    .animate_sig    = app->cw_pg_playing,
                    .param_sigs     = { app->cw_pg_speed, freq_sig, glow_sig },
                    .param_count    = 3u,
                    .frameless      = true,
                    .w              = ig_pct(100.0f),
                    .radius_rem     = 0.65f,
                    .a11y_label     = "Live GLSL 450 shader playground",
                });

                IG_GRID(&(ig_grid_t){
                    .cols = "repeat(auto-fit, minmax(11.5rem, 1fr))",
                    .gap  = ig_rem(0.85f),
                }) {
                    IG_SLIDER(&(ig_slider_t){
                        .label = "Speed", .value = app->cw_pg_speed,
                        .min_val = 0.25f, .max_val = 2.50f, .step = 0.05f,
                    });
                    IG_SLIDER(&(ig_slider_t){
                        .label = "Frequency", .value = freq_sig,
                        .min_val = 1.00f, .max_val = 5.00f, .step = 0.10f,
                    });
                    IG_SLIDER(&(ig_slider_t){
                        .label = "Glow", .value = glow_sig,
                        .min_val = 0.30f, .max_val = 1.80f, .step = 0.05f,
                    });
                }
            }
#endif
            break;
        }

#if !defined(IG_WASM_CHUNK_SHADER_PG) && !defined(IG_WASM_CHUNK_AI_CHAT)
        case 12u: { /* data-async: 100k DataGrid + Skeleton, Spinner, Alert, EmptyState */
            cw_mount_playground_data_async(ctx, app, compact);
            break;
        }

        case 13u: { /* forms-pickers: FormField, Combobox, NumberInput, DatePicker, ColorPicker */
            cw_mount_playground_forms_pickers(ctx, app, compact);
            break;
        }

        case 14u: { /* desktop-media: MenuBar, Image, Avatar, Chart */
            cw_mount_playground_desktop_media(ctx, app, compact);
            break;
        }
#endif
#if !defined(IG_WASM_CHUNK) || defined(IG_WASM_CHUNK_AI_CHAT)
        case 15u: { /* ai-chat: ig_agent_t + IG_CHAT_THREAD, IG_TOOL_STEP, IG_CHAT_COMPOSER */
            cw_mount_playground_ai(ctx, app, compact);
            break;
        }
#endif
    }
}
#endif /* IGNI_FLAGSHIP_SITE_COMP_PLAYGROUND_H */
