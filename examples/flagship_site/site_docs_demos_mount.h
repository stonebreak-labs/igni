#ifndef IGNI_FLAGSHIP_SITE_DOCS_DEMOS_MOUNT_H
#define IGNI_FLAGSHIP_SITE_DOCS_DEMOS_MOUNT_H
#if !defined(IG_WASM_CHUNK_DOCS_ADV)
/* ── Mount Embedded Demos for Chapters 01–08 (indices 0..7) ── */
static SITE_NOINLINE void docs_demo_short_syntax_(ig_ctx_t *ctx) {
    VIEW(ctx) {
        doc_short_rt_t *rt = (doc_short_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_short_rt_t));
        if (!rt) return;
        rt->style_sig  = ig_tsig_i32(ctx, 0);
        rt->gain_sig   = ig_tsig_f32(ctx, 0.72f);
        rt->live_sig   = ig_tsig_bool(ctx, true);
        rt->status_sig = ig_tmemo_str(ctx, doc_short_fmt, rt);
        static const char *const k_styles[2] = { "short.h (Opt-In)", "igni.h (Canonical)" };
        SEGMENTED(
            .labels = k_styles, .count = 2u, .active = rt->style_sig.sig,
            .a11y_label = "Compare Igni C11 syntax style"
        );
        IG_REACTIVE_SLOT(rt->style_sig.sig, doc_short_mount_code, rt);
        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.55f),
            .pad = pad_xy_rem(0.90f, 0.75f), .w = pct(100.0f),
            .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
            .border_w = 1.0f, .radius_rem = 0.50f
        ) {
            TEXT_BIND(rt->status_sig.sig,
                .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true, .fixed_box = true
            );
            SLIDER(.label = "Master Gain", .value = rt->gain_sig.sig);
            ROW(.gap = rem(0.60f), .align_x = IG_SPACE_BETWEEN,
                .align_y = IG_CENTER, .wrap = true, .w = pct(100.0f)) {
                TOGGLE_SWITCH(.label = "Live Output", .checked = rt->live_sig.sig);
                BUTTON(
                    .label = "Reset 50%", .variant = IG_BTN_SOLID,
                    .on_click = doc_short_on_reset, .ud = rt
                );
            }
        }
    }
}

static SITE_NOINLINE void docs_demo_mental_model_(ig_ctx_t *ctx, bool compact) {
    VIEW(ctx) {
        doc_mm_rt_t *rt = (doc_mm_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_mm_rt_t));
        if (!rt) return;
        rt->highlight  = ig_tsig_bool(ctx, false);
        rt->show_row   = ig_tsig_bool(ctx, false);
        rt->clicks     = ig_tsig_i32(ctx, 0);
        rt->status_txt = ig_tmemo_str(ctx, doc_mm_fmt_status, rt);
        TEXT_BIND(rt->status_txt.sig,
            .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true, .fixed_box = true
        );
        ROW(.gap = rem(0.5f), .wrap = true) {
            BUTTON(
                .label = compact ? "Tint (0 Layout)" : "Toggle Tint (0 Layout)",
                .a11y_label = "Toggle Tint (0 Layout)", .icon = IG_ICON_ZAP,
                .variant = IG_BTN_SOLID, .on_click = doc_mm_on_paint, .ud = rt
            );
            BUTTON(
                .label = compact ? "Toggle Row" : "Toggle Extra Row (Layout)",
                .a11y_label = "Toggle Extra Row (Layout)", .icon = IG_ICON_LAYERS,
                .variant = IG_BTN_SURFACE, .on_click = doc_mm_on_structural, .ud = rt
            );
        }
        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.45f),
            .pad = pad_xy_rem(0.90f, 0.70f), .w = pct(100.0f),
            .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
            .border_w = 1.0f, .radius_rem = 0.50f
        ) {
            rt->preview_box = ig_builder_parent(ctx);
            TEXT("Target Node (Mounted Once)",
                .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true
            );
            docs_mount_prose(ctx,
                "Toggle Tint flips only this box's color token (`0` layout). Toggle Extra Row swaps a `SHOW` child scope.",
                IG_TYPE_SMALL, IG_TOK_FG_SECONDARY);
            IG_SHOW(rt->show_row.sig, doc_mm_mount_extra, NULL, rt);
        }
        (void)ig_effect_create(ctx, doc_mm_sync_box, rt);
    }
}

static SITE_NOINLINE void docs_demo_signals_cart_(ig_ctx_t *ctx, bool compact) {
    VIEW(ctx) {
        doc_cart_rt_t *c = (doc_cart_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_cart_rt_t));
        if (!c) return;
        c->layout_base = ig_layout_stats(ctx).layout_pass_count;
        c->price       = ig_tsig_i32(ctx, 12);
        c->qty         = ig_tsig_i32(ctx, 2);
        c->subtotal    = ig_tmemo_i32(ctx, doc_cart_calc_subtotal, c);
        c->summary     = ig_tmemo_str(ctx, doc_cart_fmt_summary, c);
        TEXT_BIND(c->summary.sig,
            .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true, .fixed_box = true
        );
        ROW(.gap = rem(0.45f), .wrap = true) {
            BUTTON(
                .label = "Price +$5", .a11y_label = "Increase unit price by 5",
                .variant = IG_BTN_SURFACE, .on_click = doc_cart_on_inc_price, .ud = c
            );
            BUTTON(
                .label = "Qty +1", .a11y_label = "Increase quantity by 1",
                .icon = IG_ICON_PLUS, .variant = IG_BTN_SURFACE,
                .on_click = doc_cart_on_inc_qty, .ud = c
            );
            BUTTON(
                .label = compact ? "Apply Bundle" : "Apply Bundle (BATCH)",
                .a11y_label = "Apply Bundle (BATCH)", .icon = IG_ICON_ZAP,
                .variant = IG_BTN_SOLID, .on_click = doc_cart_on_bundle, .ud = c
            );
            BUTTON(
                .label = "Reset", .a11y_label = "Reset cart demo",
                .variant = IG_BTN_GHOST, .on_click = doc_cart_on_reset, .ud = c
            );
        }
    }
}

static SITE_NOINLINE void docs_demo_layout_grid_(ig_ctx_t *ctx, site_app_t *app) {
    VIEW(ctx) {
        static const char *const k_cm[3] = { "1fr 1fr", "1fr 2fr", "auto-fit" };
        static const char *const k_gm[3] = { "Compact", "Normal", "Airy" };
        ROW(.gap = rem(0.75f), .wrap = true, .align_y = IG_CENTER) {
            SEGMENTED(.labels = k_cm, .count = 3u, .active = app->doc3_cols_mode, .a11y_label = "Grid columns");
            SEGMENTED(.labels = k_gm, .count = 3u, .active = app->doc3_gap_mode,  .a11y_label = "Grid gap");
        }
        ig_node_t gnode = IG_NODE_NULL;
        GRID(.cols = "repeat(auto-fit, minmax(9.5rem, 1fr))", .gap = rem(0.75f)) {
            gnode = ig_builder_parent(ctx);
            static const char *const k_cells[4] = { "Track A", "Track B", "Track C", "Track D" };
            for (int c = 0; c < 4; c++) {
                BOX(
                    .dir = IG_DIR_COL, .pad = pad_xy_rem(0.8f, 0.6f), .gap = rem(0.15f),
                    .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.45f
                ) {
                    TEXT(k_cells[c],
                        .role = IG_TYPE_H3, .fg_tok = IG_TOK_ACCENT_FG, .overflow = IG_TEXT_ELLIPSIS
                    );
                    TEXT("Built-in CSS Grid cell", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                }
            }
        }
        ig_alloc_t a = ig_alloc_default();
        doc3_grid_rt_t *rt = (doc3_grid_rt_t *)ig_mem_calloc(&a, 1u, sizeof(doc3_grid_rt_t));
        if (rt) {
            rt->app = app;
            rt->grid_node = gnode;
            ig_on_cleanup(ctx, doc3_grid_free, rt);
            ig_effect_create(ctx, doc3_grid_sync, rt);
        }
    }
}

static SITE_NOINLINE void docs_mount_demo_part_a(ig_ctx_t *ctx, site_app_t *app, uint32_t idx, bool compact) {
    VIEW(ctx) {
    switch (idx) {
            case 0u: /* Ch. 01: quick-start */
                TEXT_BIND(app->doc0_summary, .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .fixed_box = true);
                SLIDER(.label = "Opacity", .value = app->doc0_energy);
                ROW(.gap = rem(0.5f), .wrap = true) {
                    BUTTON( .label = "Increment (+1)", .icon = IG_ICON_PLUS,
                                             .variant = IG_BTN_SOLID, .on_click = doc0_on_inc, .ud = app );
                    BUTTON( .label = "Reset", .icon = IG_ICON_MINUS,
                                             .variant = IG_BTN_SURFACE, .on_click = doc0_on_reset, .ud = app );
                }
                break;
            case 1u:
                docs_demo_short_syntax_(ctx);
                break;
            case 2u:
                docs_demo_mental_model_(ctx, compact);
                break;
            case 3u: /* Ch. 04: architecture */
                TEXT_BIND(app->doc1_pool_txt, .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true);
                BUTTON(
                    .label = compact ? "Cycle Scope (+24)" : "Mount & Dispose Temp Scope (+24 Nodes)",
                    .a11y_label = "Mount & Dispose Temp Scope (+24 Nodes)", .icon = IG_ICON_LAYERS,
                    .variant = IG_BTN_SOLID, .on_click = doc1_on_cycle_scope, .ud = app
                );
                break;
            case 4u:
                docs_demo_signals_cart_(ctx, compact);
                break;
            case 5u: /* Ch. 06: control-flow */
                ROW(.gap = rem(0.45f), .wrap = true) {
                    BUTTON( .label = "Toggle SHOW", .variant = IG_BTN_SOLID,
                                             .on_click = doc2_on_toggle_show, .ud = app );
                    BUTTON( .label = "Add Keyed Row", .icon = IG_ICON_PLUS,
                                             .variant = IG_BTN_SURFACE, .on_click = doc2_on_add_row, .ud = app );
                    BUTTON( .label = "Rotate Keys", .variant = IG_BTN_SURFACE,
                                             .on_click = doc2_on_rotate_rows, .ud = app );
                    BUTTON( .label = "Remove", .icon = IG_ICON_MINUS,
                                             .variant = IG_BTN_GHOST, .on_click = doc2_on_remove_row, .ud = app );
                }
                IG_SHOW(app->doc2_show_panel, doc2_show_branch, NULL, app);
                COL(.gap = rem(0.35f), .w = pct(100.0f)) {
                    IG_FOR(app->doc2_list_sig, doc2_for_count, doc2_for_key, doc2_for_mount_row, app);
                }
                break;
            case 6u: /* Ch. 07: state-management */
#if !defined(IG_WASM_CHUNK_DOCS_ADV)
                doc_mount_demo_state_mgmt(ctx, app, compact);
#endif
                break;
            case 7u: /* Ch. 08: layout */
                docs_demo_layout_grid_(ctx, app);
                break;
            default:
                break;
        }
    }
}
#endif /* !IG_WASM_CHUNK_DOCS_ADV */

/* ── Mount Embedded Demos for Chapters 09–20 (indices 8..19) ── */
#if !defined(IG_WASM_CHUNK_DOCS_ADV)
static SITE_NOINLINE void docs_demo_rendering_(ig_ctx_t *ctx, site_app_t *app, float win_w, bool compact) {
    VIEW(ctx) {
        static const char *const k_el[4] = { "Elev 0", "Elev 1", "Elev 2", "Elev 3" };
        ROW(.gap = rem(0.75f), .wrap = true, .align_y = IG_CENTER) {
            SEGMENTED(.labels = k_el, .count = 4u, .active = app->doc4_elev, .a11y_label = "Shadow elevation");
            TOGGLE_SWITCH(.label = "Radial Gradient", .checked = app->doc4_radial);
        }
        SLIDER(.label = "Backdrop Blur (px)", .value = app->doc4_blur, .min_val = 0.0f, .max_val = 32.0f, .step = 2.0f);
        ig_node_t stg = IG_NODE_NULL, crd = IG_NODE_NULL, stxt = IG_NODE_NULL;
        ig_node_t vgrid = IG_NODE_NULL, vacc = IG_NODE_NULL, vchr = IG_NODE_NULL;
        BOX(
            .w = pct(100.0f), .min_h = rem(14.0f),
            .pad = compact ? pad_xy_rem(0.75f, 1.35f) : pad_xy_rem(2.0f, 2.25f),
            .align_x = IG_CENTER, .align_y = IG_CENTER,
            .clip_overflow = true,
            .border_tok = IG_TOK_NONE, .border_w = 0.0f, .radius_rem = 0.65f
        ) {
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
            BOX(
                .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = rem(0.65f),
                .pad = narrow_stage ? pad_xy_rem(0.75f, 0.70f) : pad_xy_rem(1.25f, 1.00f),
                .w = narrow_stage ? pct(100.0f) : pct(74.0f),
                .max_w = rem(32.0f),
                .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_2,
                .inner_rim = 0.14f, .backdrop_blur = 18.0f
            ) {
                crd = ig_builder_parent(ctx);
                ICON(IG_ICON_SPARKLES, .size_rem = 1.45f, .fg_tok = IG_TOK_ACCENT_FG);
                COL(.gap = rem(0.22f), .w = grow(1.0f)) {
                    TEXT("Layered Surface Preview", .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);
                    TEXT("Watch the crisp geometric shapes behind this card melt into frosted bokeh as blur increases.", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                    stxt = TEXT("Elev 2  |  Blur 18 px  |  Linear  |  0 layout", .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true);
                }
            }
        }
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
}

static SITE_NOINLINE void docs_demo_routing_(ig_ctx_t *ctx) {
    VIEW(ctx) {
        doc_rt_hist_t *rt = (doc_rt_hist_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_rt_hist_t));
        if (!rt) return;
        rt->ctx = ctx;
        ig_history_init(ctx, &rt->hist);
        ig_on_cleanup(ctx, doc_rt_hist_cleanup, rt);
        ig_history_push(ctx, &rt->hist, "#/home");
        rt->rev       = ig_tsig_i32(ctx, 0);
        rt->cant_back = ig_tsig_bool(ctx, true);
        rt->cant_fwd  = ig_tsig_bool(ctx, true);
        rt->trail_txt = ig_tmemo_str(ctx, doc_rt_hist_fmt, rt);
        TEXT_BIND(rt->trail_txt.sig,
            .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true, .fixed_box = true
        );
        ROW(.gap = rem(0.45f), .wrap = true) {
            BUTTON(
                .label = "Back", .icon = IG_ICON_CHEVRON_LEFT, .variant = IG_BTN_SURFACE,
                .disabled_sig = rt->cant_back.sig, .on_click = doc_rt_go_back, .ud = rt
            );
            BUTTON(
                .label = "Forward", .icon = IG_ICON_CHEVRON_RIGHT, .variant = IG_BTN_SURFACE,
                .disabled_sig = rt->cant_fwd.sig, .on_click = doc_rt_go_fwd, .ud = rt
            );
            BUTTON(.label = "Push #/inbox", .variant = IG_BTN_TINTED, .on_click = doc_rt_push_inbox, .ud = rt);
            BUTTON(.label = "Push #/settings", .variant = IG_BTN_TINTED, .on_click = doc_rt_push_settings, .ud = rt);
            BUTTON(.label = "Push #/metrics", .variant = IG_BTN_TINTED, .on_click = doc_rt_push_metrics, .ud = rt);
        }
    }
}

static SITE_NOINLINE void docs_demo_backends_table_(ig_ctx_t *ctx) {
    VIEW(ctx) {
        ig_node_t tsc = ig_build_box(ctx, &(const ig_box_t){ .w = ig_pct(100.0f) });
        ig_layout_in_t tli = *ig_node_get_layout(ctx, tsc);
        tli.scroll_x = true; tli.clip_overflow = true;
        ig_node_set_layout(ctx, tsc, &tli);
        INTO(tsc) {
            BOX(.w = pct(100.0f), .min_w = rem(32.0f)) {
                static const ig_table_col_t k_bc[4] = {
                    { "Target", 1.15f, false }, { "Graphics & Windows", 1.35f, false },
                    { "Fonts", 1.05f, false }, { "Measured Size", 1.25f, false }
                };
                TABLE(.cols = k_bc, .col_count = 4u, .cells = (const char *const *)SC_GET_ARR(docs_br), .row_count = 4u, .a11y_label = "Build targets and measured sizes");
            }
        }
    }
}
#endif /* !IG_WASM_CHUNK_DOCS_ADV */

static SITE_NOINLINE void docs_mount_demo_part_b(ig_ctx_t *ctx, site_app_t *app, uint32_t idx,
                                                 float win_w, bool compact) {
    (void)win_w; (void)compact;
    VIEW(ctx) {
    switch (idx) {
#if !defined(IG_WASM_CHUNK_DOCS_ADV)
            case 8u:
                docs_demo_rendering_(ctx, app, win_w, compact);
                break;

            case 9u: /* Ch. 10: text-engine */
                ROW(.gap = rem(0.5f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = pct(100.0f)) {
                    TEXT_BIND(app->doc5_metrics_txt, .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true);
                    ROW(.gap = rem(0.4f), .wrap = true) {
                        BUTTON(.label = "Undo", .variant = IG_BTN_SURFACE, .on_click = doc5_on_undo, .ud = app);
                        BUTTON(.label = "Redo", .variant = IG_BTN_SURFACE, .on_click = doc5_on_redo, .ud = app);
                        BUTTON( .label = "Copy Buffer", .a11y_label = "Copy editor buffer", .icon = IG_ICON_COPY,
                                                 .variant = IG_BTN_GHOST, .on_click = doc5_on_copy, .ud = app );
                    }
                }
                CODE_EDITOR(
                    .doc = app->doc5_editor_doc, .lang = IG_LANG_C11, .line_numbers = true,
                    .w = pct(100.0f), .h = rem(11.5f), .a11y_label = "Docs live C11 editor"
                );
                break;

            case 10u: { /* Ch. 11: components — Live Tabbed Panels via IG_SWITCH */
                static const char *const k_tb[3] = { "Controls", "Progress", "Overlays" };
                TABS(.labels = k_tb, .count = 3u, .active = app->doc6_tab, .a11y_label = "Component demo tabs");
                IG_SWITCH(app->doc6_tab) {
                    IG_MATCH(0, doc6_mount_controls_tab, app);
                    IG_MATCH(1, doc6_mount_progress_tab, app);
                    IG_MATCH(2, doc6_mount_overlays_tab, app);
                    IG_MATCH_DEFAULT(doc6_mount_controls_tab, app);
                }
                break;
            }

            case 11u:
                docs_demo_routing_(ctx);
                break;

            case 12u: /* Ch. 13: wcag */
                COL(.w = pct(100.0f)) {
                    TEXT_BIND(app->doc7_wcag_txt, .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true);
                }
                ROW(.gap = rem(0.5f), .wrap = true) {
                    BUTTON( .label = "Command Palette (Ctrl+K)", .icon = IG_ICON_SEARCH,
                                             .variant = IG_BTN_SOLID, .on_click = doc7_on_palette, .ud = app );
                    BUTTON( .label = "Vimium Hints (Ctrl+J)", .icon = IG_ICON_ZAP,
                                             .variant = IG_BTN_SURFACE, .on_click = doc7_on_hints, .ud = app );
                    BUTTON( .label = "Element Inspector (Ctrl+Shift+I)", .icon = IG_ICON_EYE,
                                             .variant = IG_BTN_OUTLINE, .on_click = doc7_on_inspector, .ud = app );
                }
                break;

            case 13u:
                docs_demo_backends_table_(ctx);
                break;
#endif /* !IG_WASM_CHUNK_DOCS_ADV */

#if !defined(IG_WASM_CHUNK) || defined(IG_WASM_CHUNK_DOCS_ADV)
            case 15u: /* Ch. 16: async-data */
                doc_mount_demo_async_data(ctx, app);
                doc_mount_demo_m5_async_suite(ctx, app);
                break;

            case 16u: /* Ch. 17: platform-apis */
                doc_mount_demo_platform_apis(ctx, app);
                break;

            case 17u: /* Ch. 18: canvas-motion */
                doc_mount_demo_canvas_motion(ctx, app, compact);
                doc_mount_demo_m5_smooth_card(ctx, app);
                break;

            case 18u: /* Ch. 19: native-ux-craft */
                doc_mount_demo_native_craft(ctx, app, compact);
                break;

            case 19u: /* Ch. 20: custom-components */
                doc_mount_demo_custom_components(ctx, app, compact);
                break;
#endif

#if !defined(IG_WASM_CHUNK_DOCS_ADV)
            case 14u: /* Ch. 15: igni-cli */
            default: {
                doc_cli_rt_t *rt = (doc_cli_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_cli_rt_t));
                if (rt) {
                    rt->mode = ig_tsig_i32(ctx, 0);
                    static const char *const k_modes[4] = { "Index", "Build", "Workbench", "Check" };
                    SEGMENTED(
                        .labels = k_modes, .count = 4u, .active = rt->mode.sig,
                        .a11y_label = "igni workflow mode"
                    );
                    IG_REACTIVE_SLOT(rt->mode.sig, doc_cli_mount_slot, rt);
                }
                break;
            }
#else
            default: break;
#endif
        }
    }
}

/* ── Mount the Contextual Live Demo for Doc Chapter `idx` ── */
static void docs_mount_embedded_demo_ex(ig_ctx_t *ctx, site_app_t *app, uint32_t idx,
                                        const site_doc_page_t *pg_override) {
    VIEW(ctx) {
    const site_doc_page_t *pg = pg_override ? pg_override : site_get_doc_page(idx);
    float win_w = 1280.0f, win_h = 800.0f;
    ig_win_size(ctx, app->win, &win_w, &win_h);
    bool compact = (ig_breakpoint(ig_ctx_tokens(ctx), win_w) <= IG_BP_SM);
    CARD(
        .title         = pg->demo_title,
        .subtitle      = pg->demo_caption,
        .elev          = IG_ELEV_2,
        .backdrop_blur = 20.0f,
        .gap           = rem(0.75f)
    ) {
#if !defined(IG_WASM_CHUNK_DOCS_ADV)
        if (idx <= 7u) {
            docs_mount_demo_part_a(ctx, app, idx, compact);
        } else {
            docs_mount_demo_part_b(ctx, app, idx, win_w, compact);
        }
#else
        docs_mount_demo_part_b(ctx, app, idx, win_w, compact);
#endif
    }
    }
}

#if !defined(IG_WASM_CHUNK_DOCS_ADV)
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

#define SITE_API_BATCH_SIZE 24u

static uint8_t docs_api_sym_cat_idx(const site_api_sym_t *sym) {
    for (uint32_t ci = 1u; ci < SITE_API_CAT_COUNT; ci++) {
        if (strcmp(sym->category, k_site_api_cats[ci]) == 0) return (uint8_t)ci;
    }
    return 0u;
}

static void docs_api_sync_status(ig_ctx_t *ctx, docs_rt_t *drt) {
    if (!ctx || !drt) return;
    char sbuf[96], mbuf[48];
    bool more = (drt->api_shown < drt->api_match_count);
    if (more) {
        snprintf(sbuf, sizeof(sbuf), "Showing %u of %u symbols",
                 (unsigned)drt->api_shown, (unsigned)drt->api_match_count);
        snprintf(mbuf, sizeof(mbuf), "Show more");
    } else {
        snprintf(sbuf, sizeof(sbuf), "Showing %u of %u symbols",
                 (unsigned)drt->api_match_count, (unsigned)SITE_API_SYM_COUNT);
        mbuf[0] = '\0';
    }
    IG_BATCH(ctx) {
        ig_set(ctx, drt->api_status_sig, sbuf);
        ig_set(ctx, drt->api_more_lbl_sig, mbuf);
        ig_set(ctx, drt->api_has_more_sig, more);
    }
}

static SITE_NOINLINE void docs_api_mount_card(ig_ctx_t *ctx, docs_rt_t *drt, uint32_t sym_i) {
    if (!drt || sym_i >= SITE_API_SYM_COUNT) return;
    const site_api_sym_t *sym = site_get_api_sym(sym_i);
    if (!sym) return;

    docs_sym_ud_t *su = (docs_sym_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(docs_sym_ud_t));
    if (su) { su->drt = drt; su->sym_idx = (int32_t)sym_i; }

    VIEW(ctx) {
        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.50f),
            .w = pct(100.0f),
            .pad = drt->api_compact ? pad_xy_rem(0.85f, 0.75f)
                                    : pad_xy_rem(1.10f, 0.85f),
            .bg_tok = IG_TOK_SURFACE_CARD, .hover_bg_tok = IG_TOK_SURFACE_CARD_HOVER,
            .border_tok = IG_TOK_NONE, .border_w = 0.0f,
            .radius_rem = 0.65f, .elev = IG_ELEV_1, .inner_rim = 0.145f
        ) {
            /* Card header: Name + Kind badge on line 1, Header path on line 2 */
            COL(.gap = rem(0.18f), .w = pct(100.0f)) {
                ROW(.gap = rem(0.45f), .align_x = IG_SPACE_BETWEEN,
                    .align_y = IG_CENTER, .w = pct(100.0f)) {
                    BOX(.w = grow(1.0f), .min_w = px(0.0f)) {
                        TEXT(sym->name,
                            .role = IG_TYPE_BODY, .weight = IG_WEIGHT_SEMIBOLD,
                            .fg_tok = IG_TOK_FG_PRIMARY,
                            .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .selectable = true
                        );
                    }
                    BADGE(
                        .text = docs_api_kind_label(sym->kind),
                        .tone = docs_api_kind_tone(sym->kind)
                    );
                }
                TEXT(sym->header,
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                    .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .selectable = true
                );
            }

            /* Syntax-highlighted C11 signature */
            docs_mount_c11_sig(ctx, sym->signature);

            /* Full summary */
            TEXT(sym->summary,
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY,
                .wrap = true, .selectable = true
            );

            /* Full inline parameter documentation */
            if (sym->param_count > 0u) {
                COL(.gap = rem(0.20f), .w = pct(100.0f)) {
                    for (uint8_t pi = 0u; pi < sym->param_count; pi++) {
                        char pline[256];
                        snprintf(pline, sizeof(pline), "%s (%s) — %s",
                                 sym->params[pi].name, sym->params[pi].type, sym->params[pi].desc);
                        ig_node_t pnode = TEXT(pline,
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                            .wrap = true, .selectable = true
                        );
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

            /* Footer: Quick Doc trigger + Jump to Guide link */
            ROW(.gap = rem(0.45f), .align_x = IG_SPACE_BETWEEN,
                .align_y = IG_CENTER, .wrap = true, .w = pct(100.0f)) {
                if (su) {
                    char qd_lbl[96];
                    snprintf(qd_lbl, sizeof(qd_lbl), "Open quick docs for %s", sym->name);
                    BUTTON(
                        .label = "Quick Doc", .a11y_label = qd_lbl,
                        .variant = IG_BTN_GHOST, .flat = true,
                        .on_click = docs_api_on_filter_related, .ud = su
                    );
                    int32_t ch_idx = docs_find_chapter_by_slug(sym->chapter_slug);
                    const site_doc_guide_t *cg = site_get_doc_guide((uint32_t)ch_idx);
                    char j_lbl[128], j_href[48];
                    snprintf(j_lbl, sizeof(j_lbl), "Jump to Guide: %s (%s)", cg->sidebar_label, sym->name);
                    snprintf(j_href, sizeof(j_href), "#/docs/%s",
                             k_site_doc_meta[(ch_idx >= 0 && (uint32_t)ch_idx < SITE_DOC_COUNT)
                                                 ? (uint32_t)ch_idx : 0u].slug);
                    BUTTON(
                        .label = "Jump to Guide", .a11y_label = j_lbl,
                        .href = j_href, .icon = IG_ICON_ARROW_RIGHT,
                        .variant = IG_BTN_GHOST, .flat = true,
                        .on_click = docs_api_on_jump_guide, .ud = su
                    );
                }
            }
        }
    }
}

static void docs_api_append_batch(ig_ctx_t *ctx, docs_rt_t *drt, uint32_t batch_n) {
    if (!ctx || !drt || drt->api_shown >= drt->api_match_count) return;
    if (!ig_node_is_alive(ctx, drt->api_cards_host) || !ig_scope_is_alive(ctx, drt->api_results_scope)) return;

    uint32_t start = drt->api_shown;
    uint32_t end = start + batch_n;
    if (end > drt->api_match_count) end = drt->api_match_count;

    ig_scope_push(ctx, drt->api_results_scope);
    MOUNT(ctx, drt->api_cards_host) {
        for (uint32_t k = start; k < end; k++) {
            uint32_t sym_i = drt->api_matches[k];
            const site_api_sym_t *sym = site_get_api_sym(sym_i);
            uint8_t ci = docs_api_sym_cat_idx(sym);
            if (ci > 0u && ci != drt->api_last_cat) {
                drt->api_last_cat = ci;
                ROW(.gap = rem(0.55f), .align_y = IG_CENTER, .wrap = true,
                    .w = pct(100.0f),
                    .pad = (k > 0u) ? pad_trbl_rem(0.70f, 0.0f, 0.0f, 0.0f) : pad_rem(0.0f)) {
                    ig_node_t ch = TEXT(k_site_api_cats[ci],
                        .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true
                    );
                    ig_a11y_set_role(ctx, ch, IG_A11Y_ROLE_HEADING);
                    ig_a11y_set_heading_level(ctx, ch, 2u);
                    char ccnt[24];
                    snprintf(ccnt, sizeof(ccnt), "%u", (unsigned)drt->api_cat_hits[ci]);
                    BADGE(.text = ccnt, .tone = IG_TONE_DEFAULT);
                }
            }
            docs_api_mount_card(ctx, drt, sym_i);
        }
    }
    ig_scope_pop(ctx);

    drt->api_shown = end;
    docs_api_sync_status(ctx, drt);
}

static void docs_api_on_load_more(ig_ev_t *ev, void *ud) {
    if (!ev || !ev->ctx || !ud) return;
    docs_api_append_batch(ev->ctx, (docs_rt_t *)ud, SITE_API_BATCH_SIZE);
}

static void docs_api_on_scroll(ig_ev_t *ev, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!ev || !ev->ctx || !drt) return;
    if (ig_focus_is_keyboard_mode(ev->ctx)) return;
    if (drt->api_shown >= drt->api_match_count) return;
    if (!ig_node_is_alive(ev->ctx, drt->api_scroll_node)) return;
    const ig_layout_out_t *lo = ig_node_get_rect_out(ev->ctx, drt->api_scroll_node);
    if (lo && lo->content_h > lo->rect.h + 1.0f &&
        (lo->scroll_y + lo->rect.h) >= (lo->content_h - 460.0f)) {
        docs_api_append_batch(ev->ctx, drt, SITE_API_BATCH_SIZE);
    }
}

static void docs_api_mount_more_footer(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    MOUNT(ctx, parent) {
        ROW(.w = pct(100.0f), .align_x = IG_CENTER, .pad = pad_trbl_rem(0.35f, 0.0f, 0.25f, 0.0f)) {
            BUTTON(
                .label_sig = drt->api_more_lbl_sig.sig,
                .a11y_label = "Load more API symbols",
                .variant = IG_BTN_SURFACE,
                .on_click = docs_api_on_load_more, .ud = drt
            );
        }
    }
}

static void docs_api_mount_results(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!drt) return;
    (void)ig_get(ctx, drt->api_filter_rev);
    const char *q = ig_get(ctx, drt->api_query_sig);
    int32_t cat_idx = ig_get(ctx, drt->api_cat_sig);
    drt->api_compact       = (ig_node_breakpoint(ctx, parent) <= IG_BP_SM);
    drt->api_results_scope = ig_scope_current(ctx);
    drt->api_shown         = 0u;
    drt->api_last_cat      = 0u;
    memset(drt->api_cat_hits, 0, sizeof(drt->api_cat_hits));

    /* Collect matched symbols grouped cleanly in subsystem order (0 heap allocs!) */
    uint32_t match_count = 0u;
    for (uint32_t ci = 1u; ci < SITE_API_CAT_COUNT; ci++) {
        if (cat_idx > 0 && (uint32_t)cat_idx != ci) continue;
        const char *cat_name = k_site_api_cats[ci];
        for (uint32_t i = 0u; i < SITE_API_SYM_COUNT && match_count < SITE_API_SYM_COUNT; i++) {
            const site_api_sym_t *sym = site_get_api_sym(i);
            if (strcmp(sym->category, cat_name) == 0 && docs_api_sym_matches(sym, q, cat_idx)) {
                drt->api_matches[match_count++] = (uint16_t)i;
                drt->api_cat_hits[ci]++;
            }
        }
    }
    drt->api_match_count = match_count;
    drt->api_cards_host  = IG_NODE_NULL;

    MOUNT(ctx, parent) {
        COL(.gap = rem(0.85f), .w = pct(100.0f)) {
            TEXT_BIND(drt->api_status_sig.sig,
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .wrap = true
            );

            if (match_count == 0u) {
                BOX(
                    .dir = IG_DIR_COL, .gap = rem(0.60f),
                    .pad = pad_xy_rem(1.15f, 1.00f), .w = pct(100.0f),
                    .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                    .inner_rim = 0.14f
                ) {
                    TEXT("No symbols matched your filter.",
                        .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true
                    );
                    TEXT("Try searching by prefix (ig_scope, IG_SHOW, ig_doc), header name, or reset the category chip.",
                         .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                    ROW(.gap = rem(0.45f)) {
                        BUTTON(
                            .label = "Reset Filters", .a11y_label = "Reset API reference filters",
                            .variant = IG_BTN_TINTED, .on_click = docs_api_on_clear, .ud = drt
                        );
                    }
                }
            } else {
                COL(.gap = rem(0.65f), .w = pct(100.0f)) {
                    drt->api_cards_host = ig_builder_parent(ctx);
                }
                IG_SHOW(drt->api_has_more_sig.sig, docs_api_mount_more_footer, NULL, drt);
            }
        }
    }

    if (match_count > 0u) {
        docs_api_append_batch(ctx, drt, SITE_API_BATCH_SIZE);
    } else {
        docs_api_sync_status(ctx, drt);
    }
}

/* ==================== Docs Navigation, Editorial Handbook Page & Sidebar ==================== */
#endif /* !IG_WASM_CHUNK_DOCS_ADV */
#endif /* IGNI_FLAGSHIP_SITE_DOCS_DEMOS_MOUNT_H */
