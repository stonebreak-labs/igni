#ifndef IGNI_FLAGSHIP_SITE_COMP_PG_TEXT_LAYOUT_H
#define IGNI_FLAGSHIP_SITE_COMP_PG_TEXT_LAYOUT_H

/* ==================== Component Wiki Playgrounds: Pages 4..7 ====================
 *   Page 4 (text-inputs) : TextField, Code Editor, Shell Cmd, Copyable Code Block
 *   Page 5 (prose)       : Inline Code-Chip Prose with Quick-Doc Links
 *   Page 6 (textarea)    : Soft-Wrapping Multi-Line TextArea
 *   Page 7 (layout-nav)  : Nav Menu, Tabs, Accordions, Sticky Scroll Headers & Split Panes
 */

#if !defined(IG_WASM_CHUNK_SHADER_PG) && !defined(IG_WASM_CHUNK_AI_CHAT) && !defined(IG_WASM_CHUNK_V5_COMP)
static SITE_NOINLINE void cw_mount_pg_text_inputs(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    VIEW(ctx) {

    CARD(
        .title    = "Single-Line TextField (UTF-8 Gap Buffer)",
        .subtitle = SC_GET_ARR(cw_copy)[6],
        .elev     = IG_ELEV_2,
        .gap      = rem(0.65f)
    ) {
        ROW(.gap = rem(0.50f), .align_y = IG_CENTER, .wrap = true, .w = pct(100.0f)) {
            TEXTFIELD(
                .doc         = app->cw_tf_doc,
                .value_sig   = app->cw_tf_val,
                .placeholder = "Type UTF-8 text here...",
                .a11y_label  = "Demo single-line text field",
                .w           = compact ? pct(100.0f) : rem(22.0f)
            );
            BUTTON(
                .label = "Clear", .a11y_label = "Clear text field",
                .icon = IG_ICON_CLOSE, .variant = IG_BTN_SURFACE,
                .on_click = cw_tf_on_clear, .ud = app
            );
        }
        TEXT_BIND(app->cw_tf_stats, .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true);
    }

    CARD(
        .title    = "Multiline C11 Syntax-Highlighted Code Editor",
        .subtitle = SC_GET_ARR(cw_copy)[7],
        .elev     = IG_ELEV_1,
        .gap      = rem(0.65f)
    ) {
        ROW(.gap = rem(0.45f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = pct(100.0f)) {
            TEXT_BIND(app->cw_ed_stats, .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true);
            ROW(.gap = rem(0.35f), .wrap = true) {
                BUTTON(.label = "Undo", .variant = IG_BTN_SURFACE, .on_click = cw_ed_on_undo, .ud = app);
                BUTTON(.label = "Redo", .variant = IG_BTN_SURFACE, .on_click = cw_ed_on_redo, .ud = app);
                BUTTON(.label = "Copy", .icon = IG_ICON_COPY, .variant = IG_BTN_GHOST, .on_click = cw_ed_on_copy, .ud = app);
            }
        }
        CODE_EDITOR(
            .doc = app->cw_ed_doc, .lang = IG_LANG_C11, .line_numbers = true,
            .w = pct(100.0f), .h = rem(11.0f), .a11y_label = "Component wiki C11 code editor"
        );
    }

    CARD(
        .title    = "Shell Command Bar (IG_SHELL_CMD)",
        .subtitle = SC_GET_ARR(cw_copy)[8],
        .elev     = IG_ELEV_1,
        .gap      = rem(0.55f)
    ) {
        SHELL_CMD(
            .cmd             = SC_GET_ARR(cw_copy)[9],
            .desc            = SC_GET_ARR(cw_copy)[10],
            .show_copy_toast = true
        );
    }

    CARD(
        .title    = "Selectable Copyable Code Block",
        .subtitle = SC_GET_ARR(cw_copy)[11],
        .elev     = IG_ELEV_1,
        .gap      = rem(0.55f)
    ) {
        ig_node_t cb_sc = ig_build_box(ctx, &(const ig_box_t){ .w = ig_pct(100.0f) });
        ig_layout_in_t cbli = *ig_node_get_layout(ctx, cb_sc);
        cbli.scroll_x = true;
        cbli.clip_overflow = true;
        ig_node_set_layout(ctx, cb_sc, &cbli);
        INTO(cb_sc) {
            ig_build_code_block(ctx,
                SC_GET_ARR(cw_copy)[12],
                IG_LANG_C11, "Read-only C11 code block");
        }
    }
    }
}

#endif /* !IG_WASM_CHUNK_SHADER_PG && !IG_WASM_CHUNK_AI_CHAT && !IG_WASM_CHUNK_V5_COMP */

#if !defined(IG_WASM_CHUNK) || defined(IG_WASM_CHUNK_V5_COMP)
static SITE_NOINLINE void cw_mount_pg_editorial_typography(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    VIEW(ctx) {

    CARD(
        .title    = "Curved & Arched Text (IG_ARC_TEXT / ARC_TEXT)",
        .subtitle = "Drag Rise (rem) or pick a preset to bend shaped UTF-8 glyphs along an exact circular arc across Vulkan, WebGPU, and WebGL2.",
        .elev     = IG_ELEV_2,
        .gap      = rem(0.75f)
    ) {
        BOX(
            .dir = IG_DIR_COL, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .pad = pad_xy_rem(compact ? 0.55f : 1.15f, 1.35f),
                        .w = pct(100.0f), .clip_overflow = true,
            .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.55f
        ) {
            COL(.show_from_bp = IG_FROM_BP(IG_BP_MD)) {
                ARC_TEXT(
                    .text              = "STONEBREAK EDITORIAL",
                    .rise_rem_sig      = app->cw_arc_rise,
                    .role              = IG_TYPE_H2,
                    .fg_tok            = IG_TOK_FG_PRIMARY,
                    .letter_spacing_em = 0.04f,
                    .a11y_label        = "Interactive arched headline preview"
                );
            }
            COL(.show_until_bp = IG_UNTIL_BP(IG_BP_SM)) {
                ARC_TEXT(
                    .text              = "IGNI ARC",
                    .rise_rem_sig      = app->cw_arc_rise,
                    .role              = IG_TYPE_H3,
                    .fg_tok            = IG_TOK_FG_PRIMARY,
                    .letter_spacing_em = 0.04f,
                    .a11y_label        = "Compact arched headline preview"
                );
            }
        }
        SLIDER(
            .label   = "Arc Rise (rem)",
            .value   = app->cw_arc_rise,
            .min_val = -1.50f,
            .max_val = 1.80f,
            .step    = 0.10f
        );
        ROW(.gap = rem(0.45f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = pct(100.0f)) {
            ROW(.gap = rem(0.40f), .wrap = true) {
                BUTTON(.label = "Flat 0.0",   .variant = IG_BTN_SURFACE, .on_click = cw_arc_set_flat,  .ud = app);
                BUTTON(.label = "Arch +1.2",  .variant = IG_BTN_TINTED,  .on_click = cw_arc_set_arch,  .ud = app);
                BUTTON(.label = "Smile -1.0", .variant = IG_BTN_SURFACE, .on_click = cw_arc_set_smile, .ud = app);
            }
            TEXT_BIND(app->cw_arc_readout,
                .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true
            );
        }
    }

    CARD(
        .title    = "Baseline Alignment, Tabular Numerals, Weights & Multi-Script",
        .subtitle = "IG_ALIGN_BASELINE locks mixed-scale runs onto one typographic baseline; OpenType .tabular_nums stops proportional counters from jittering.",
        .elev     = IG_ELEV_1,
        .gap      = rem(0.75f)
    ) {
        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.45f), .pad = pad_xy_rem(0.85f, 0.65f), .w = pct(100.0f),
            .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f
        ) {
            TEXT("IG_ALIGN_BASELINE MIXED-SCALE HERO ROW",
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                .weight = IG_WEIGHT_SEMIBOLD, .letter_spacing_em = 0.10f, .wrap = true
            );
            ROW(.gap = rem(0.45f), .align_y = IG_ALIGN_BASELINE, .wrap = true, .w = pct(100.0f)) {
                TEXT("144",
                    .role = compact ? IG_TYPE_H1 : IG_TYPE_DISPLAY, .fg_tok = IG_TOK_FG_PRIMARY,
                    .weight = IG_WEIGHT_BOLD, .tabular_nums = true
                );
                TEXT("Hz",
                    .role = IG_TYPE_H2, .fg_tok = IG_TOK_ACCENT_FG, .weight = IG_WEIGHT_SEMIBOLD
                );
                TEXT("vblank-locked linear RGBA16F",
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true
                );
            }
        }

        ROW(.gap = rem(0.65f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = pct(100.0f)) {
            TOGGLE_SWITCH(
                .label    = "Tabular Numerals (.tabular_nums)",
                .sublabel = "OpenType tnum fixed-width proportional digits",
                .checked  = app->cw_tnum_enabled
            );
            BUTTON(
                .label = "Step Counter (+137)", .icon = IG_ICON_ZAP,
                .variant = IG_BTN_TINTED, .on_click = cw_tnum_on_step, .ud = app
            );
        }
        BOX(
            .dir = IG_DIR_COL, .pad = pad_xy_rem(0.85f, 0.55f), .w = pct(100.0f),
            .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f
        ) {
            IG_SHOW(app->cw_tnum_enabled, cw_tnum_mount_on, cw_tnum_mount_off, app);
        }

        ROW(.gap = rem(0.75f), .align_y = IG_ALIGN_BASELINE, .wrap = true, .w = pct(100.0f)) {
            TEXT("Regular 400", .role = IG_TYPE_BODY, .weight = IG_WEIGHT_REGULAR,  .fg_tok = IG_TOK_FG_SECONDARY);
            TEXT("Medium 500", .role = IG_TYPE_BODY, .weight = IG_WEIGHT_MEDIUM,   .fg_tok = IG_TOK_FG_PRIMARY);
            TEXT("Semibold 600", .role = IG_TYPE_BODY, .weight = IG_WEIGHT_SEMIBOLD, .fg_tok = IG_TOK_FG_PRIMARY);
            TEXT("Bold 700", .role = IG_TYPE_BODY, .weight = IG_WEIGHT_BOLD,     .fg_tok = IG_TOK_FG_PRIMARY);
            TEXT("TRACKED +0.12em",
                .role = IG_TYPE_SMALL, .weight = IG_WEIGHT_SEMIBOLD,
                .letter_spacing_em = 0.12f, .fg_tok = IG_TOK_ACCENT_FG
            );
        }

        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.25f), .pad = pad_xy_rem(0.85f, 0.55f), .w = pct(100.0f),
            .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f
        ) {
            TEXT("Multi-Font Script Fallback & RGBA8 Color Emoji Atlas",
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true
            );
            TEXT("Latin  \xC2\xB7  \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E  \xC2\xB7  \xED\x95\x9C\xEA\xB5\xAD\xEC\x96\xB4  \xC2\xB7  \xD0\x9A\xD0\xB8\xD1\x80\xD0\xB8\xD0\xBB\xD0\xBB\xD0\xB8\xD1\x86\xD0\xB0  \xC2\xB7  \xF0\x9F\x94\xA5 \xE2\x9A\xA1 \xF0\x9F\x8E\xA8 \xF0\x9F\xA7\xAD",
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .selectable = true
            );
        }

        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.45f), .pad = pad_xy_rem(0.85f, 0.60f), .w = pct(100.0f),
            .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f
        ) {
            TEXT("Per-Monitor Subpixel Policy (ig_theme_set_subpixel_policy — 0 layout passes, spacing-locked)",
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true
            );
            static const char *const k_clarity_full[4] = {
                "Auto (Default)", "Grayscale (OLED)", "RGB LCD", "BGR LCD"
            };
            static const char *const k_clarity_short[4] = {
                "Auto", "Gray", "RGB", "BGR"
            };
            COL(.show_from_bp = IG_FROM_BP(IG_BP_MD)) {
                SEGMENTED(
                    .labels     = k_clarity_full,
                    .count      = 4u,
                    .active     = app->cw_clarity_mode,
                    .a11y_label = "Text subpixel rendering policy",
                    .on_change  = cw_clarity_on_change,
                    .ud         = app
                );
            }
            COL(.show_until_bp = IG_UNTIL_BP(IG_BP_SM)) {
                SEGMENTED(
                    .labels     = k_clarity_short,
                    .count      = 4u,
                    .active     = app->cw_clarity_mode,
                    .a11y_label = "Text subpixel policy compact",
                    .on_change  = cw_clarity_on_change,
                    .ud         = app
                );
            }
            TEXT("Il1|HMN EFG 0123456789  \xC2\xB7  ig_scope_alloc(ctx, sizeof(app_t))  \xC2\xB7  4-phase spacing-locked",
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .selectable = true
            );
        }
    }
    }
}

static SITE_NOINLINE void cw_mount_pg_prose(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    VIEW(ctx) {

    CARD(
        .title    = "Live Inline Code-Chip Prose",
        .subtitle = "Backticked tokens render at 88% optical scale with reserved pill insets. Click any linked chip below to inspect its signature.",
        .elev     = IG_ELEV_2,
        .gap      = rem(0.75f)
    ) {
        PROSE(
            .text          = "Allocate per-view state with `ig_scope_alloc()`, coalesce multi-signal writes inside `IG_BATCH()`, "
                             "and verify zero layout or contrast defects via `ig_audit_window()`. Adjacent `(`, `)`, and `,` punctuation "
                             "never collides with pill edges at 1.0x, 1.25x, or 1.5x DPI.",
            .role          = IG_TYPE_BODY,
            .fg_tok        = IG_TOK_FG_PRIMARY,
            .resolve_link  = cw_prose_resolve,
            .on_link_click = cw_prose_on_link,
            .ud            = app
        );
        BOX(
            .dir = IG_DIR_COL, .pad = pad_xy_rem(0.85f, 0.55f), .w = pct(100.0f),
            .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f
        ) {
            TEXT_BIND(app->cw_prose_status,
                .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true, .selectable = true
            );
        }
    }

    cw_mount_pg_editorial_typography(ctx, app, compact);
    }
}
#endif /* !IG_WASM_CHUNK || IG_WASM_CHUNK_V5_COMP */

#if !defined(IG_WASM_CHUNK_SHADER_PG) && !defined(IG_WASM_CHUNK_AI_CHAT) && !defined(IG_WASM_CHUNK_V5_COMP)
static SITE_NOINLINE void cw_mount_pg_textarea(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    (void)compact;
    VIEW(ctx) {

    CARD(
        .title    = "Live Multi-Line Soft-Wrapping TextArea",
        .subtitle = SC_GET_ARR(cw_copy)[13],
        .elev     = IG_ELEV_2,
        .gap      = rem(0.65f)
    ) {
        ROW(.gap = rem(0.45f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = pct(100.0f)) {
            TEXT_BIND(app->cw_ta_stats, .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true);
            ROW(.gap = rem(0.35f), .wrap = true) {
                BUTTON(.label = "Undo",  .variant = IG_BTN_SURFACE, .on_click = cw_ta_on_undo,  .ud = app);
                BUTTON(.label = "Redo",  .variant = IG_BTN_SURFACE, .on_click = cw_ta_on_redo,  .ud = app);
                BUTTON(.label = "Clear", .icon = IG_ICON_CLOSE, .variant = IG_BTN_GHOST, .on_click = cw_ta_on_clear, .ud = app);
            }
        }
        TEXTAREA(
            .doc         = app->cw_ta_doc,
            .value_sig   = app->cw_ta_val,
            .placeholder = "Write notes or review feedback (Ctrl+Enter submits)...",
            .a11y_label  = "Component wiki soft-wrapping text area",
            .min_rows    = 3u,
            .max_rows    = 6u,
            .on_submit   = cw_ta_on_submit,
            .ud          = app
        );
    }
    }
}

/* ── Page 7 Helper: IG_POS_STICKY Pinned Section Headers ── */
static void cw_mount_pg_sticky_demo(ig_ctx_t *ctx) {
    VIEW(ctx) {
    static const char *const k_sec_badges[3] = { "0 B Slab", "4x MSAA", "Zero Python" };

    CARD(
        .title    = "IG_POS_STICKY Pinned Section Headers",
        .subtitle = SC_GET_ARR(cw_copy)[14],
        .elev     = IG_ELEV_1,
        .gap      = rem(0.60f)
    ) {
        BOX(
            .w = pct(100.0f), .h = rem(11.5f), .clip_overflow = true,
            .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.50f
        ) {
            SCROLL(
                .scroll_y = true, .w = pct(100.0f), .h = pct(100.0f)
            ) {
                for (uint32_t s = 0u; s < 3u; s++) {
                    BOX(
                        .pos = IG_POS_STICKY, .inset = { .top = px(0.0f) },
                                    .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                    .gap = rem(0.50f), .pad = pad_xy_rem(0.75f, 0.45f),
                                    .w = pct(100.0f),
                        .bg_tok = IG_TOK_SURFACE_ELEVATED, .elev = IG_ELEV_1, .z_index = 2
                    ) {
                        TEXT(SC_GET_ARR(cw_copy)[15u + s],
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .overflow = IG_TEXT_ELLIPSIS
                        );
                        BADGE(.text = k_sec_badges[s], .tone = (s == 0u ? IG_TONE_ACCENT : (s == 1u ? IG_TONE_SUCCESS : IG_TONE_DEFAULT)));
                    }
                    for (uint32_t r = 0u; r < 4u; r++) {
                        COL(.pad = pad_xy_rem(0.75f, 0.45f), .w = pct(100.0f)) {
                            TEXT(SC_GET_ARR(cw_copy)[18u + s * 4u + r],
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true
                            );
                        }
                    }
                }
            }
        }
    }
    }
}

/* ── Page 7 Helper: Split Panes Card ── */
static void cw_mount_pg_split_panes(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    VIEW(ctx) {
    CARD(
        .title    = "Resizable Split Panes (Horizontal & Vertical)",
        .subtitle = "Drag dividers to resize or double-click any handle to snap back to its default ratio.",
        .elev     = IG_ELEV_1,
        .gap      = rem(0.65f)
    ) {
        BUTTON(
            .label = "Reset Split Ratios", .icon = IG_ICON_LAYERS,
            .variant = IG_BTN_SURFACE, .on_click = cw_ln_on_reset_splits, .ud = app
        );
        if (compact) {
            ig_split_nodes_t vsp = ig_build_split_pane(ctx, &(const ig_split_pane_t){
                .vertical = true, .ratio = app->cw_ln_vsplit,
                .default_ratio = 0.50f, .min_ratio = 0.25f, .max_ratio = 0.75f,
                .w = ig_pct(100.0f), .h = ig_rem(11.0f), .a11y_label = "Demo vertical split pane",
            });
            INTO(vsp.pane_a) {
                SCROLL(.scroll_y = true, .fill = true, .pad = pad_trbl_rem(0.55f, 1.05f, 0.55f, 0.55f)) {
                    TEXT("Top Pane (drag divider below)", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);
                }
            }
            INTO(vsp.pane_b) {
                SCROLL(.scroll_y = true, .fill = true, .pad = pad_trbl_rem(0.55f, 1.05f, 0.55f, 0.55f)) {
                    TEXT("Bottom Pane (double-click handle to reset)", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                }
            }
        } else {
            ig_split_nodes_t hsp = ig_build_split_pane(ctx, &(const ig_split_pane_t){
                .vertical = false, .ratio = app->cw_ln_hsplit,
                .default_ratio = 0.44f, .min_ratio = 0.25f, .max_ratio = 0.75f,
                .w = ig_pct(100.0f), .h = ig_rem(11.5f), .a11y_label = "Demo horizontal split pane",
            });
            INTO(hsp.pane_a) {
                BOX(
                    .dir = IG_DIR_COL, .fill = true, .pad = pad_rem(0.75f), .gap = rem(0.30f),
                    .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f, .radius_rem = 0.45f
                ) {
                    TEXT("Left Pane (H-Split)", .role = IG_TYPE_H3, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true);
                    TEXT("Drag the divider horizontally or double-click to reset.", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                }
            }
            INTO(hsp.pane_b) {
                ig_split_nodes_t vsp = ig_build_split_pane(ctx, &(const ig_split_pane_t){
                    .vertical = true, .ratio = app->cw_ln_vsplit,
                    .default_ratio = 0.50f, .min_ratio = 0.28f, .max_ratio = 0.72f,
                    .fill = true, .w = ig_pct(100.0f), .a11y_label = "Demo nested vertical split pane",
                });
                INTO(vsp.pane_a) {
                    BOX(
                        .dir = IG_DIR_COL, .fill = true, .pad = pad_rem(0.65f),
                        .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f, .radius_rem = 0.45f
                    ) {
                        TEXT("Top-Right Pane (V-Split)", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);
                    }
                }
                INTO(vsp.pane_b) {
                    BOX(
                        .dir = IG_DIR_COL, .fill = true, .pad = pad_rem(0.65f),
                        .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f, .radius_rem = 0.45f
                    ) {
                        TEXT("Bottom-Right Pane (V-Split)", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                    }
                }
            }
        }
    }
    }
}

/* ── Page 7 (Layout & Nav) ── */
static SITE_NOINLINE void cw_mount_pg_layout_nav(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    VIEW(ctx) {
    static const char *const k_ltabs[3]  = { "Overview", "Constraints", "Scroll" };
    static const char *const k_lbc[4]    = { "Workspace", "src", "core", "ig_layout.c" };
    static const char *const k_lchips[6] = { "Flexbox", "Flex-Wrap", "CSS Grid", "rem Units", "Sticky", "Zero-Overflow" };
    const ig_nav_item_t demo_nav_items[3] = {
        { "Overview",    IG_ICON_LAYERS,   "1", NULL, NULL, NULL },
        { "Constraints", IG_ICON_SLIDERS,  "2", NULL, NULL, NULL },
        { "Scroll",      IG_ICON_TERMINAL, "3", NULL, NULL, NULL },
    };

    CARD(
        .title    = "Responsive Nav Menu & Declarative Breakpoints",
        .subtitle = SC_GET_ARR(cw_copy)[30],
        .elev     = IG_ELEV_2,
        .gap      = rem(0.75f)
    ) {
        BOX(
            .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                        .wrap = true, .gap = rem(0.50f), .pad = pad_xy_rem(0.60f, 0.45f), .w = pct(100.0f),
            .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f
        ) {
            NAV_MENU(
                .items            = demo_nav_items,
                .item_count       = 3u,
                .active_sig       = app->cw_ln_tab,
                .collapse_rem     = 58.0f,
                .menu_label       = "Demo navigation menu",
                .show_active_pill = true
            );
            ROW(.gap = rem(0.35f), .align_y = IG_CENTER) {
                BADGE(.text = "MD+ Visible",   .tone = IG_TONE_ACCENT,  .show_from_bp = IG_FROM_BP(IG_BP_MD));
                BADGE(.text = "Compact <= SM", .tone = IG_TONE_SUCCESS, .show_until_bp = IG_UNTIL_BP(IG_BP_SM));
            }
        }
    }

    CARD(
        .title    = "Tabs, Breadcrumbs, Chip Flow & Accordions",
        .subtitle = SC_GET_ARR(cw_copy)[31],
        .elev     = IG_ELEV_2,
        .gap      = rem(0.75f)
    ) {
        TABS(.labels = k_ltabs, .count = 3u, .active = app->cw_ln_tab, .a11y_label = "Demo tabs");
        BREADCRUMBS(.items = k_lbc, .count = 4u, .on_click = cw_ln_on_bc, .ud = app);
        TEXT_BIND(app->cw_ln_bc_txt, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true);
        TEXT("Wrapping Chip Flow (flex_wrap):", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true);
        CHIP_FLOW(.labels = k_lchips, .count = 6u, .active_sig = app->cw_ln_chip);

        ACCORDION(.title = "Accordion #1 — Scope-Owned Body", .badge = "Open", .open = app->cw_ln_acc1) {
            TEXT("Disposing an accordion branch cancels every child event listener automatically.", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
        }
        ACCORDION(.title = "Accordion #2 — Nested Smooth Scroll", .badge = "144Hz", .open = app->cw_ln_acc2) {
            SCROLL(.scroll_y = true, .w = pct(100.0f), .h = rem(6.0f), .pad = pad_trbl_rem(0.50f, 1.05f, 0.50f, 0.50f)) {
                COL(.gap = rem(0.35f), .w = pct(100.0f)) {
                    for (int k = 1; k <= 8; k++) {
                        char row_s[64];
                        snprintf(row_s, sizeof(row_s), "Scrollable item #%d — 0 layout passes while wheeling", k);
                        TEXT(row_s, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                    }
                }
            }
        }
    }

    cw_mount_pg_sticky_demo(ctx);
    cw_mount_pg_split_panes(ctx, app, compact);
    }
}
#endif /* !IG_WASM_CHUNK_SHADER_PG && !IG_WASM_CHUNK_AI_CHAT && !IG_WASM_CHUNK_V5_COMP */

#endif /* IGNI_FLAGSHIP_SITE_COMP_PG_TEXT_LAYOUT_H */
