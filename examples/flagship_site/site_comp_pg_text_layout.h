#ifndef IGNI_FLAGSHIP_SITE_COMP_PG_TEXT_LAYOUT_H
#define IGNI_FLAGSHIP_SITE_COMP_PG_TEXT_LAYOUT_H

/* ==================== Component Wiki Playgrounds: Pages 4..7 ====================
 *   Page 4 (text-inputs) : TextField, Code Editor, Shell Cmd, Copyable Code Block
 *   Page 5 (prose)       : Inline Code-Chip Prose with Quick-Doc Links
 *   Page 6 (textarea)    : Soft-Wrapping Multi-Line TextArea
 *   Page 7 (layout-nav)  : Nav Menu, Tabs, Accordions, Sticky Scroll Headers & Split Panes
 */

static void cw_mount_pg_text_inputs(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;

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
}

#if !defined(IG_WASM_CHUNK) || defined(IG_WASM_CHUNK_V5_COMP)
static void cw_mount_pg_editorial_typography(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;

    IG_CARD(&(ig_card_t){
        .title    = "Curved & Arched Text (IG_ARC_TEXT / ARC_TEXT)",
        .subtitle = "Drag Rise (rem) or pick a preset to bend shaped UTF-8 glyphs along an exact circular arc across Vulkan, WebGPU, and WebGL2.",
        .elev     = IG_ELEV_2,
        .gap      = ig_rem(0.75f),
    }) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .pad = ig_pad_xy_rem(compact ? 0.55f : 1.15f, 1.35f),
                        .w = ig_pct(100.0f), .clip_overflow = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.55f },
        }) {
            IG_BOX(&(ig_box_t){ .layout = { .show_from_bp = IG_FROM_BP(IG_BP_MD) } }) {
                IG_ARC_TEXT(&(ig_arc_text_t){
                    .text              = "STONEBREAK EDITORIAL",
                    .rise_rem_sig      = app->cw_arc_rise,
                    .role              = IG_TYPE_H2,
                    .fg_tok            = IG_TOK_FG_PRIMARY,
                    .letter_spacing_em = 0.04f,
                    .a11y_label        = "Interactive arched headline preview",
                });
            }
            IG_BOX(&(ig_box_t){ .layout = { .show_until_bp = IG_UNTIL_BP(IG_BP_SM) } }) {
                IG_ARC_TEXT(&(ig_arc_text_t){
                    .text              = "IGNI ARC",
                    .rise_rem_sig      = app->cw_arc_rise,
                    .role              = IG_TYPE_H3,
                    .fg_tok            = IG_TOK_FG_PRIMARY,
                    .letter_spacing_em = 0.04f,
                    .a11y_label        = "Compact arched headline preview",
                });
            }
        }
        IG_SLIDER(&(ig_slider_t){
            .label   = "Arc Rise (rem)",
            .value   = app->cw_arc_rise,
            .min_val = -1.50f,
            .max_val = 1.80f,
            .step    = 0.10f,
        });
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .wrap = true }) {
                IG_BUTTON(&(ig_btn_t){ .label = "Flat 0.0",   .variant = IG_BTN_SURFACE, .on_click = cw_arc_set_flat,  .ud = app });
                IG_BUTTON(&(ig_btn_t){ .label = "Arch +1.2",  .variant = IG_BTN_TINTED,  .on_click = cw_arc_set_arch,  .ud = app });
                IG_BUTTON(&(ig_btn_t){ .label = "Smile -1.0", .variant = IG_BTN_SURFACE, .on_click = cw_arc_set_smile, .ud = app });
            }
            IG_TEXT_BIND(app->cw_arc_readout, &(ig_text_t){
                .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
            });
        }
    }

    IG_CARD(&(ig_card_t){
        .title    = "Baseline Alignment, Tabular Numerals, Weights & Multi-Script",
        .subtitle = "IG_ALIGN_BASELINE locks mixed-scale runs onto one typographic baseline; OpenType .tabular_nums stops proportional counters from jittering.",
        .elev     = IG_ELEV_1,
        .gap      = ig_rem(0.75f),
    }) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.45f), .pad = ig_pad_xy_rem(0.85f, 0.65f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f },
        }) {
            IG_TEXT("IG_ALIGN_BASELINE MIXED-SCALE HERO ROW", &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                .weight = IG_WEIGHT_SEMIBOLD, .letter_spacing_em = 0.10f, .wrap = true,
            });
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_ALIGN_BASELINE, .wrap = true, .w = ig_pct(100.0f) }) {
                IG_TEXT("144", &(ig_text_t){
                    .role = compact ? IG_TYPE_H1 : IG_TYPE_DISPLAY, .fg_tok = IG_TOK_FG_PRIMARY,
                    .weight = IG_WEIGHT_BOLD, .tabular_nums = true,
                });
                IG_TEXT("Hz", &(ig_text_t){
                    .role = IG_TYPE_H2, .fg_tok = IG_TOK_ACCENT_FG, .weight = IG_WEIGHT_SEMIBOLD,
                });
                IG_TEXT("vblank-locked linear RGBA16F", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
            }
        }

        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.65f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
            IG_TOGGLE_SWITCH(&(ig_switch_t){
                .label    = "Tabular Numerals (.tabular_nums)",
                .sublabel = "OpenType tnum fixed-width proportional digits",
                .checked  = app->cw_tnum_enabled,
            });
            IG_BUTTON(&(ig_btn_t){
                .label = "Step Counter (+137)", .icon = IG_ICON_ZAP,
                .variant = IG_BTN_TINTED, .on_click = cw_tnum_on_step, .ud = app,
            });
        }
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.85f, 0.55f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f },
        }) {
            IG_SHOW(app->cw_tnum_enabled, cw_tnum_mount_on, cw_tnum_mount_off, app);
        }

        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.75f), .align_y = IG_ALIGN_BASELINE, .wrap = true, .w = ig_pct(100.0f) }) {
            IG_TEXT("Regular 400",  &(ig_text_t){ .role = IG_TYPE_BODY, .weight = IG_WEIGHT_REGULAR,  .fg_tok = IG_TOK_FG_SECONDARY });
            IG_TEXT("Medium 500",   &(ig_text_t){ .role = IG_TYPE_BODY, .weight = IG_WEIGHT_MEDIUM,   .fg_tok = IG_TOK_FG_PRIMARY });
            IG_TEXT("Semibold 600", &(ig_text_t){ .role = IG_TYPE_BODY, .weight = IG_WEIGHT_SEMIBOLD, .fg_tok = IG_TOK_FG_PRIMARY });
            IG_TEXT("Bold 700",     &(ig_text_t){ .role = IG_TYPE_BODY, .weight = IG_WEIGHT_BOLD,     .fg_tok = IG_TOK_FG_PRIMARY });
            IG_TEXT("TRACKED +0.12em", &(ig_text_t){
                .role = IG_TYPE_SMALL, .weight = IG_WEIGHT_SEMIBOLD,
                .letter_spacing_em = 0.12f, .fg_tok = IG_TOK_ACCENT_FG,
            });
        }

        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.25f), .pad = ig_pad_xy_rem(0.85f, 0.55f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f },
        }) {
            IG_TEXT("Multi-Font Script Fallback & RGBA8 Color Emoji Atlas", &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true,
            });
            IG_TEXT("Latin  \xC2\xB7  \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E  \xC2\xB7  \xED\x95\x9C\xEA\xB5\xAD\xEC\x96\xB4  \xC2\xB7  \xD0\x9A\xD0\xB8\xD1\x80\xD0\xB8\xD0\xBB\xD0\xBB\xD0\xB8\xD1\x86\xD0\xB0  \xC2\xB7  \xF0\x9F\x94\xA5 \xE2\x9A\xA1 \xF0\x9F\x8E\xA8 \xF0\x9F\xA7\xAD", &(ig_text_t){
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .selectable = true,
            });
        }

        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.45f), .pad = ig_pad_xy_rem(0.85f, 0.60f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f },
        }) {
            IG_TEXT("Per-Monitor Subpixel Policy (ig_theme_set_subpixel_policy — 0 layout passes, spacing-locked)", &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true,
            });
            static const char *const k_clarity_full[4] = {
                "Auto (Default)", "Grayscale (OLED)", "RGB LCD", "BGR LCD"
            };
            static const char *const k_clarity_short[4] = {
                "Auto", "Gray", "RGB", "BGR"
            };
            IG_BOX(&(ig_box_t){ .layout = { .show_from_bp = IG_FROM_BP(IG_BP_MD) } }) {
                IG_SEGMENTED(&(ig_segmented_t){
                    .labels     = k_clarity_full,
                    .count      = 4u,
                    .active     = app->cw_clarity_mode,
                    .a11y_label = "Text subpixel rendering policy",
                    .on_change  = cw_clarity_on_change,
                    .ud         = app,
                });
            }
            IG_BOX(&(ig_box_t){ .layout = { .show_until_bp = IG_UNTIL_BP(IG_BP_SM) } }) {
                IG_SEGMENTED(&(ig_segmented_t){
                    .labels     = k_clarity_short,
                    .count      = 4u,
                    .active     = app->cw_clarity_mode,
                    .a11y_label = "Text subpixel policy compact",
                    .on_change  = cw_clarity_on_change,
                    .ud         = app,
                });
            }
            IG_TEXT("Il1|HMN EFG 0123456789  \xC2\xB7  ig_scope_alloc(ctx, sizeof(app_t))  \xC2\xB7  4-phase spacing-locked", &(ig_text_t){
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .selectable = true,
            });
        }
    }
}

static void cw_mount_pg_prose(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;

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

    cw_mount_pg_editorial_typography(ctx, app, compact);
}
#endif /* !IG_WASM_CHUNK || IG_WASM_CHUNK_V5_COMP */

static void cw_mount_pg_textarea(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    (void)compact;
    ig_ctx_t *_ig_ctx = ctx;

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
            .doc         = app->cw_ta_doc,
            .value_sig   = app->cw_ta_val,
            .placeholder = "Write notes or review feedback (Ctrl+Enter submits)...",
            .a11y_label  = "Component wiki soft-wrapping text area",
            .min_rows    = 3u,
            .max_rows    = 6u,
            .on_submit   = cw_ta_on_submit,
            .ud          = app,
        });
    }
}

/* ── Page 7 Helper: IG_POS_STICKY Pinned Section Headers ── */
static void cw_mount_pg_sticky_demo(ig_ctx_t *ctx) {
    ig_ctx_t *_ig_ctx = ctx;
    static const char *const k_sec_titles[3] = {
        "Section A — Retained Core Engine",
        "Section B — Linear GPU Pipeline",
        "Section C — Native DevTools & CLI",
    };
    static const char *const k_sec_badges[3] = { "0 B Slab", "4x MSAA", "Zero Python" };
    static const char *const k_sec_items[3][4] = {
        { "SoA generational handles (ig_node_t / ig_scope_t)",
          "3-state diamond-glitch-free reactive signals & memos",
          "Flexbox, Flex-Wrap & W3C iterative minmax CSS Grid",
          "Capture -> Target -> Bubble live-geometry event router" },
        { "Linear RGBA16F compositing with OLED 4-phase CIE L*",
          "Analytical single-quad erf SDF shadows & inner top rims",
          "Pooled Dual Kawase frosted backdrop blur & 2D vectors",
          "Single-source GLSL 450 shaders -> SPIR-V, WGSL & WebGL2" },
        { "igni index: < 15 ms symbol, route & shader mapping",
          "igni build: sub-second -O0 native, --mod & --wasm builds",
          "igni workbench --live: < 2 ms .so hot-reload & A/B diffs",
          "igni check --stress-text: 1-shot audit + contact sheet" },
    };

    IG_CARD(&(ig_card_t){
        .title    = "IG_POS_STICKY Pinned Section Headers",
        .subtitle = "Scroll inside the container below — each header pins to the top and pushes smoothly upward when the next section arrives (0 extra scroll layout passes).",
        .elev     = IG_ELEV_1,
        .gap      = ig_rem(0.60f),
    }) {
        IG_BOX(&(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_rem(11.5f), .clip_overflow = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.50f },
        }) {
            IG_SCROLL(&(ig_scroll_t){
                .scroll_y = true, .w = ig_pct(100.0f), .h = ig_pct(100.0f),
            }) {
                for (uint32_t s = 0u; s < 3u; s++) {
                    IG_BOX(&(ig_box_t){
                        .layout = { .pos = IG_POS_STICKY, .inset = { .top = ig_px(0.0f) },
                                    .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                    .gap = ig_rem(0.50f), .pad = ig_pad_xy_rem(0.75f, 0.45f),
                                    .w = ig_pct(100.0f) },
                        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .elev = IG_ELEV_1, .z_index = 2 },
                    }) {
                        IG_TEXT(k_sec_titles[s], &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .overflow = IG_TEXT_ELLIPSIS,
                        });
                        IG_BADGE(&(ig_badge_t){ .text = k_sec_badges[s], .tone = (s == 0u ? IG_TONE_ACCENT : (s == 1u ? IG_TONE_SUCCESS : IG_TONE_DEFAULT)) });
                    }
                    for (uint32_t r = 0u; r < 4u; r++) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.75f, 0.45f), .w = ig_pct(100.0f) },
                        }) {
                            IG_TEXT(k_sec_items[s][r], &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                            });
                        }
                    }
                }
            }
        }
    }
}

/* ── Page 7 Helper: Split Panes Card ── */
static void cw_mount_pg_split_panes(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;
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
}

/* ── Page 7 (Layout & Nav) ── */
static void cw_mount_pg_layout_nav(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;
    static const char *const k_ltabs[3]  = { "Overview", "Constraints", "Scroll" };
    static const char *const k_lbc[4]    = { "Workspace", "src", "core", "ig_layout.c" };
    static const char *const k_lchips[6] = { "Flexbox", "Flex-Wrap", "CSS Grid", "rem Units", "Sticky", "Zero-Overflow" };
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
                IG_BADGE(&(ig_badge_t){ .text = "MD+ Visible",   .tone = IG_TONE_ACCENT,  .show_from_bp = IG_FROM_BP(IG_BP_MD) });
                IG_BADGE(&(ig_badge_t){ .text = "Compact <= SM", .tone = IG_TONE_SUCCESS, .show_until_bp = IG_UNTIL_BP(IG_BP_SM) });
            }
        }
    }

    IG_CARD(&(ig_card_t){
        .title    = "Tabs, Breadcrumbs, Chip Flow & Accordions",
        .subtitle = "Tabs feature a built-in gliding active indicator and Accordions expand smoothly while snapping cleanly under reduced motion.",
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

    cw_mount_pg_sticky_demo(ctx);
    cw_mount_pg_split_panes(ctx, app, compact);
}

#endif /* IGNI_FLAGSHIP_SITE_COMP_PG_TEXT_LAYOUT_H */
