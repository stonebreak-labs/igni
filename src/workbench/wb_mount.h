/* wb_mount.h — Workbench scope cleanup, create, toolbar/stage/sidebar mount, and destroy */
/* ==================== Lifecycle: Create, Mount, Scope Cleanup, Destroy ==================== */

static void wb_scope_cleanup(void *ud) {
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb) return;
    wb_slot_unregister(wb);

    if (wb->ctx) {
        ig_ctx_set_pointer_intercept(wb->ctx, NULL, NULL);
        if (wb->inspector && ig_ctx_inspector(wb->ctx) == wb->inspector) {
            ig_inspector_set_ignore_root(wb->inspector, IG_NODE_NULL);
        }
        if (ig_node_is_alive(wb->ctx, wb->stage_node)) {
            ig_node_on_layout(wb->ctx, wb->stage_node, NULL, NULL);
        }
        if (!ig_doc_is_null(wb->composer_doc) && ig_doc_is_alive(wb->ctx, wb->composer_doc)) {
            ig_doc_destroy(wb->ctx, wb->composer_doc);
        }
        if (!ig_doc_is_null(wb->sh_editor_doc) && ig_doc_is_alive(wb->ctx, wb->sh_editor_doc)) {
            ig_doc_destroy(wb->ctx, wb->sh_editor_doc);
        }
    }

    wb->composer_doc   = IG_DOC_NULL;
    wb->sh_editor_doc  = IG_DOC_NULL;
    wb->pins_scope     = IG_SCOPE_NULL;
    wb->thread_scope   = IG_SCOPE_NULL;
    wb->drawer_scope   = IG_SCOPE_NULL;
    wb->diff_scope     = IG_SCOPE_NULL;
    wb->sh_iso_scope   = IG_SCOPE_NULL;
    wb->ui_scope       = IG_SCOPE_NULL;
    wb->mounted        = false;
    wb->ctx            = NULL;
    wb->win            = IG_WIN_NULL;
    wb->inspector      = NULL;
    wb->pin_view_count = 0u;

    if (wb->owned_by_scope) {
        free(wb->comments);
        free(wb->pin_views);
        free(wb->ab_base_snap.nodes);
        wb->comments           = NULL;
        wb->pin_views          = NULL;
        wb->ab_base_snap.nodes = NULL;
        free(wb);
    }
}

ig_wb_t *ig_wb_create(const ig_wb_config_t *cfg) {
    ig_wb_t *wb = (ig_wb_t *)calloc(1u, sizeof(ig_wb_t));
    if (!wb) return NULL;
    if (cfg) wb->cfg = *cfg;
    wb->slot_idx        = WB_MAX_SLOTS;
    wb->next_comment_id = 1u;
    wb->stage_zoom      = 1.0f;
    wb->sh_diag_ok      = true;
    snprintf(wb->last_route, sizeof(wb->last_route), "#/");
    return wb;
}

static void wb_mount_toolbar_and_stage(ig_wb_t *wb, ig_ctx_t *_ig_ctx, const char *badge_txt) {
    ig_ctx_t *ctx = _ig_ctx;
    static const char *const k_bp_labels[5]   = { "Full", "XS", "SM", "MD", "LG" };
    static const char *const k_zoom_labels[3] = { "100%", "125%", "150%" };

    /* Top Workbench Toolbar */
    IG_BOX(&(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .wrap = true, .align_x = IG_SPACE_BETWEEN,
                    .align_y = IG_CENTER, .gap = ig_rem(0.32f),
                    .pad = ig_pad_xy_rem(0.60f, 0.22f), .w = ig_pct(100.0f), .no_shrink = true },
        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .inner_rim = 0.145f },
        .role   = IG_A11Y_ROLE_TOOLBAR, .a11y_label = "Workbench toolbar",
    }) {
        wb->toolbar_node = ig_builder_parent(ctx);
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER, .wrap = true }) {
            ig_node_t wb_badge = IG_BADGE(&(ig_badge_t){ .text = badge_txt, .tone = IG_TONE_ACCENT });
            if (ig_node_is_alive(ctx, wb_badge)) {
                ig_layout_in_t bli = *ig_node_get_layout(ctx, wb_badge);
                bli.pad = ig_pad_xy_rem(0.42f, 0.12f);
                ig_node_set_layout(ctx, wb_badge, &bli);
            }
            IG_TEXT_BIND(wb->status_sig, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .overflow = IG_TEXT_ELLIPSIS,
            });
        }
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.24f), .wrap = true, .align_y = IG_CENTER }) {
            ig_node_t bp_seg = IG_SEGMENTED(&(ig_segmented_t){
                .labels = k_bp_labels, .count = 5u,
                .active = wb->bp_sig,
                .a11y_label = "Viewport preview width",
            });
            wb_compact_toolbar_seg(ctx, bp_seg);
            ig_node_t zm_seg = IG_SEGMENTED(&(ig_segmented_t){
                .labels = k_zoom_labels, .count = 3u,
                .active = wb->zoom_sig,
                .a11y_label = "Font scale",
                .on_change = wb_on_zoom_change, .ud = wb,
            });
            wb_compact_toolbar_seg(ctx, zm_seg);
            if (!wb->cfg.hide_reload_btn) {
                ig_node_t reload_btn = IG_BUTTON(&(ig_btn_t){
                    .label = "Reload", .icon = IG_ICON_ZAP, .variant = IG_BTN_SOLID,
                    .on_click = wb_on_reload_btn, .ud = wb,
                });
                wb_compact_toolbar_btn(ctx, reload_btn, IG_TOK_ACCENT_ON);
            }
            wb->insp_btn = IG_BUTTON(&(ig_btn_t){
                .label_sig = wb->insp_label_sig, .icon = IG_ICON_EYE, .variant = IG_BTN_SURFACE,
                .on_click = wb_on_insp_btn, .ud = wb,
            });
            wb_compact_toolbar_btn(ctx, wb->insp_btn, IG_TOK_FG_PRIMARY);
            wb->comment_btn = IG_BUTTON(&(ig_btn_t){
                .label_sig = wb->comment_label_sig, .a11y_label = "Comment (Ctrl+Shift+C)",
                .icon = IG_ICON_MESSAGE, .variant = IG_BTN_SURFACE,
                .on_click = wb_on_comment_btn, .ud = wb,
            });
            wb_compact_toolbar_btn(ctx, wb->comment_btn, IG_TOK_FG_PRIMARY);
            wb->review_btn = IG_BUTTON(&(ig_btn_t){
                .label_sig = wb->review_label_sig, .a11y_label = "A/B Review mode (Ctrl+Shift+A)",
                .icon = IG_ICON_LAYERS, .variant = IG_BTN_SURFACE,
                .on_click = wb_on_review_btn, .ud = wb,
            });
            wb_compact_toolbar_btn(ctx, wb->review_btn, IG_TOK_FG_PRIMARY);
            ig_node_set_display(ctx, wb->review_btn, IG_DISPLAY_NONE);
            wb->shaders_btn = IG_BUTTON(&(ig_btn_t){
                .label_sig = wb->shaders_label_sig, .a11y_label = "Custom Shaders Studio tab",
                .icon = IG_ICON_SPARKLES, .variant = IG_BTN_SURFACE,
                .on_click = wb_on_shaders_btn, .ud = wb,
            });
            wb_compact_toolbar_btn(ctx, wb->shaders_btn, IG_TOK_FG_PRIMARY);
            ig_node_set_display(ctx, wb->shaders_btn, IG_DISPLAY_NONE);
            wb->pins_btn = IG_BUTTON(&(ig_btn_t){
                .label_sig = wb->pins_label_sig, .a11y_label = "Review comments list",
                .variant = IG_BTN_SURFACE,
                .on_click = wb_on_pins_btn, .ud = wb,
            });
            wb_compact_toolbar_btn(ctx, wb->pins_btn, IG_TOK_FG_PRIMARY);
            if (!wb->cfg.hide_theme_btn) {
                ig_node_t theme_btn = IG_BUTTON(&(ig_btn_t){
                    .label = "Theme", .icon = IG_ICON_SUN_MOON, .variant = IG_BTN_GHOST,
                    .on_click = wb_on_theme_btn,
                });
                wb_compact_toolbar_btn(ctx, theme_btn, IG_TOK_FG_PRIMARY);
            }
        }
    }

    /* Inline Compiler / Reload Error Banner */
    IG_BOX(&(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .w = ig_pct(100.0f),
                    .pad = ig_pad_xy_rem(0.85f, 0.50f), .gap = ig_rem(0.5f), .align_y = IG_CENTER },
        .style  = { .bg_tok = IG_TOK_DANGER_BG, .visible_sig = wb->has_err_sig },
        .role   = IG_A11Y_ROLE_ALERT, .a11y_label = "Build error banner",
    }) {
        IG_TEXT_BIND(wb->err_txt_sig, &(ig_text_t){
            .role = IG_TYPE_CODE, .fg_tok = IG_TOK_DANGER_ON, .monospace = true, .wrap = true,
        });
    }

    /* Outer Stage Container + Centered Portal-Root Preview Frame */
    IG_BOX(&(ig_box_t){
        .layout = { .fill = true, .dir = IG_DIR_COL, .align_x = IG_CENTER, .clip_overflow = true },
        .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
    }) {
        wb->stage_wrap = ig_builder_parent(ctx);
        wb->stage_node = ig_build_box(ctx, &(ig_box_t){
            .layout = { .fill = true, .dir = IG_DIR_COL,
                        .w = ig_pct(100.0f), .h = ig_grow(1.0f),
                        .clip_overflow = true, .portal_root = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Hosted application preview",
        });
        ig_node_set_portal_root(ctx, wb->stage_node, true);
        IG_INTO(wb->stage_node) {
            wb->stage_content = ig_build_box(ctx, &(ig_box_t){
                .layout = { .fill = true, .dir = IG_DIR_COL,
                            .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                            .clip_overflow = true },
            });
        }
    }
}

static void wb_mount_overlay_layers(ig_wb_t *wb, ig_ctx_t *_ig_ctx, const ig_tokens_t *tok) {
    ig_ctx_t *ctx = _ig_ctx;
    /* Visual Review Comments & Diff Overlay Layer (z_index = 955, child of root_box) */
    wb->comment_overlay = ig_build_box(ctx, &(ig_box_t){
        .style = { .z_index = 955 },
    });
    {
        ig_layout_in_t oli = ig_layout_in_default();
        oli.pos     = IG_POS_ABSOLUTE;
        oli.inset_x = ig_px(0.0f);
        oli.inset_y = ig_px(0.0f);
        oli.width   = ig_pct(100.0f);
        oli.height  = ig_pct(100.0f);
        ig_node_set_layout(ctx, wb->comment_overlay, &oli);
        ig_node_set_pointer_events(ctx, wb->comment_overlay, IG_PE_NONE);
    }

    IG_INTO(wb->comment_overlay) {
        wb->comment_hl_box = ig_build_box(ctx, &(ig_box_t){
            .style = {
                .bg_color   = tok ? ig_rgba_a(tok->warning_fg, 0.14f) : ig_rgba(0.0f, 0.0f, 0.0f, 0.0f),
                .border_tok = IG_TOK_WARNING_FG,
                .border_w   = 2.0f,
                .radius_rem = 0.30f,
            },
        });
        {
            ig_layout_in_t hli = ig_layout_in_default();
            hli.display = IG_DISPLAY_NONE;
            hli.pos     = IG_POS_ABSOLUTE;
            ig_node_set_layout(ctx, wb->comment_hl_box, &hli);
            ig_node_set_pointer_events(ctx, wb->comment_hl_box, IG_PE_NONE);
        }

        wb->comment_hl_tag = ig_build_box(ctx, &(ig_box_t){
            .layout = { .pad = ig_pad_xy_rem(0.45f, 0.20f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_POPOVER, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.35f, .elev = IG_ELEV_3,
                        .inner_rim = 0.14f, .backdrop_blur = 16.0f },
        });
        {
            ig_layout_in_t tli = ig_layout_in_default();
            tli.display = IG_DISPLAY_NONE;
            tli.pos     = IG_POS_ABSOLUTE;
            tli.pad     = ig_pad_xy_rem(0.45f, 0.20f);
            ig_node_set_layout(ctx, wb->comment_hl_tag, &tli);
            ig_node_set_pointer_events(ctx, wb->comment_hl_tag, IG_PE_NONE);
        }
        IG_INTO(wb->comment_hl_tag) {
            wb->comment_hl_tag_txt = ig_build_text(ctx, "", &(ig_text_t){
                .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true,
                .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
            });
            ig_node_set_pointer_events(ctx, wb->comment_hl_tag_txt, IG_PE_NONE);
        }

        wb->draft_pin = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .min_w = ig_rem(1.9f), .min_h = ig_rem(1.9f) },
            .style  = { .bg_tok = IG_TOK_WARNING_BG, .border_tok = IG_TOK_SURFACE_BASE,
                        .border_w = 1.5f, .radius_rem = 999.0f, .elev = IG_ELEV_2 },
        });
        {
            ig_layout_in_t dli = *ig_node_get_layout(ctx, wb->draft_pin);
            dli.display = IG_DISPLAY_NONE;
            dli.pos     = IG_POS_ABSOLUTE;
            ig_node_set_layout(ctx, wb->draft_pin, &dli);
            ig_node_set_pointer_events(ctx, wb->draft_pin, IG_PE_NONE);
        }
        IG_INTO(wb->draft_pin) {
            ig_node_t pt = ig_build_text(ctx, "+", &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_WARNING_ON, .non_selectable = true,
            });
            ig_node_set_pointer_events(ctx, pt, IG_PE_NONE);
        }

        wb->diff_layer = ig_build_box(ctx, &(ig_box_t){ 0 });
        {
            ig_layout_in_t dli = ig_layout_in_default();
            dli.display = IG_DISPLAY_NONE;
            dli.pos     = IG_POS_ABSOLUTE;
            dli.inset_x = ig_px(0.0f);
            dli.inset_y = ig_px(0.0f);
            dli.width   = ig_pct(100.0f);
            dli.height  = ig_pct(100.0f);
            ig_node_set_layout(ctx, wb->diff_layer, &dli);
            ig_node_set_pointer_events(ctx, wb->diff_layer, IG_PE_NONE);
        }

        wb->pins_layer = ig_build_box(ctx, &(ig_box_t){ 0 });
        {
            ig_layout_in_t pli = ig_layout_in_default();
            pli.pos     = IG_POS_ABSOLUTE;
            pli.inset_x = ig_px(0.0f);
            pli.inset_y = ig_px(0.0f);
            pli.width   = ig_pct(100.0f);
            pli.height  = ig_pct(100.0f);
            ig_node_set_layout(ctx, wb->pins_layer, &pli);
            ig_node_set_pointer_events(ctx, wb->pins_layer, IG_PE_NONE);
        }

        wb->composer_box = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(0.85f), .gap = ig_rem(0.55f),
                        .w = ig_rem(25.0f), .scroll_y = true, .clip_overflow = true, .auto_gutter = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_POPOVER, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.85f,
                        .elev = IG_ELEV_3, .inner_rim = 0.155f, .backdrop_blur = 20.0f },
            .role   = IG_A11Y_ROLE_DIALOG, .a11y_label = "New review comment",
        });
        {
            ig_layout_in_t cli = *ig_node_get_layout(ctx, wb->composer_box);
            cli.display = IG_DISPLAY_NONE;
            cli.pos     = IG_POS_ABSOLUTE;
            ig_node_set_layout(ctx, wb->composer_box, &cli);
            ig_node_set_pointer_events(ctx, wb->composer_box, IG_PE_AUTO);
        }
        IG_INTO(wb->composer_box) {
            IG_ROW(&(ig_row_t){ .align_y = IG_CENTER, .gap = ig_rem(0.45f), .w = ig_pct(100.0f) }) {
                IG_BADGE(&(ig_badge_t){ .text = "NEW PIN", .tone = IG_TONE_WARNING });
                IG_TEXT("Drop review note on element", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .non_selectable = true,
                });
            }
            IG_TEXT_BIND(wb->composer_ctx_sig, &(ig_text_t){
                .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true,
                .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
            });
            wb->composer_ab_row = ig_build_row(ctx, &(ig_row_t){
                .align_y = IG_CENTER, .gap = ig_rem(0.35f), .w = ig_pct(100.0f),
            });
            ig_node_set_display(ctx, wb->composer_ab_row, IG_DISPLAY_NONE);
            IG_INTO(wb->composer_ab_row) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                                .w = ig_pct(100.0f), .pad = ig_pad_xy_rem(0.55f, 0.25f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .border_tok = IG_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .inner_rim = 0.08f, .radius_rem = 0.45f },
                }) {
                    IG_TEXT_BIND(wb->composer_ab_sig, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                        .wrap = true, .non_selectable = true,
                    });
                }
            }
            wb->composer_tf = IG_TEXTAREA(&(ig_textarea_t){
                .doc             = wb->composer_doc,
                .placeholder     = "Add a review note...",
                .a11y_label      = "Review comment note",
                .w               = ig_pct(100.0f),
                .min_rows        = 3u,
                .max_rows        = 6u,
                .submit_on_enter = true,
                .on_submit       = wb_composer_on_submit,
                .ud              = wb,
            });
            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.45f), .w = ig_pct(100.0f), .wrap = true }) {
                IG_TEXT("Enter: post \xC2\xB7 Shift+Enter: newline \xC2\xB7 Esc: cancel", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .non_selectable = true,
                });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER }) {
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Cancel", .a11y_label = "Cancel review comment",
                        .variant = IG_BTN_GHOST,
                        .on_click = wb_composer_on_cancel_btn, .ud = wb,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Post", .a11y_label = "Post review comment",
                        .variant = IG_BTN_SOLID,
                        .on_click = wb_composer_on_post_btn, .ud = wb,
                    });
                }
            }
        }

        wb->thread_box = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(0.85f), .w = ig_rem(24.0f),
                        .scroll_y = true, .clip_overflow = true, .auto_gutter = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_POPOVER, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.85f,
                        .elev = IG_ELEV_3, .inner_rim = 0.155f, .backdrop_blur = 20.0f },
            .role   = IG_A11Y_ROLE_DIALOG, .a11y_label = "Review comment thread",
        });
        {
            ig_layout_in_t tli = *ig_node_get_layout(ctx, wb->thread_box);
            tli.display = IG_DISPLAY_NONE;
            tli.pos     = IG_POS_ABSOLUTE;
            ig_node_set_layout(ctx, wb->thread_box, &tli);
            ig_node_set_pointer_events(ctx, wb->thread_box, IG_PE_AUTO);
        }
        IG_INTO(wb->thread_box) {
            wb->thread_body = ig_build_col(ctx, &(ig_col_t){ .gap = ig_rem(0.50f), .w = ig_pct(100.0f) });
        }

        wb->drawer_box = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(0.85f), .w = ig_rem(26.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_POPOVER, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.85f,
                        .elev = IG_ELEV_3, .inner_rim = 0.155f, .backdrop_blur = 20.0f },
            .role   = IG_A11Y_ROLE_DIALOG, .a11y_label = "Review comments list",
        });
        {
            ig_layout_in_t dli = *ig_node_get_layout(ctx, wb->drawer_box);
            dli.display = IG_DISPLAY_NONE;
            dli.pos     = IG_POS_ABSOLUTE;
            ig_node_set_layout(ctx, wb->drawer_box, &dli);
            ig_node_set_pointer_events(ctx, wb->drawer_box, IG_PE_AUTO);
        }
        IG_INTO(wb->drawer_box) {
            wb->drawer_body = ig_build_col(ctx, &(ig_col_t){ .gap = ig_rem(0.55f), .w = ig_pct(100.0f) });
        }
    }
}

bool ig_wb_mount_into(ig_wb_t *wb, ig_ctx_t *ctx, ig_win_t win, ig_node_t parent) {
    if (!wb || !ctx || ig_win_is_null(win) || ig_node_is_null(parent)) return false;

    wb->ctx          = ctx;
    wb->win          = win;
    wb->mount_parent = parent;
    wb->mounted      = true;
    wb->stage_zoom   = 1.0f;
    wb_slot_register(wb);

    wb->ui_scope = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, wb->ui_scope);
    ig_on_cleanup(ctx, wb_scope_cleanup, wb);

    const char *init_status = (wb->cfg.initial_status && wb->cfg.initial_status[0])
                            ? wb->cfg.initial_status
                            : (wb->cfg.embedded ? "Ready" : "Loading module...");
    const char *badge_txt   = (wb->cfg.badge_text && wb->cfg.badge_text[0])
                            ? wb->cfg.badge_text
                            : "WORKBENCH";

    wb->toolbar_node      = IG_NODE_NULL;
    wb->status_sig        = ig_sig_str(ctx, init_status);
    wb->has_err_sig       = ig_sig_bool(ctx, false);
    wb->err_txt_sig       = ig_sig_str(ctx, "");
    wb->bp_sig            = ig_sig_i32(ctx, 0);
    wb->zoom_sig          = ig_sig_i32(ctx, 0);
    wb->insp_label_sig    = ig_sig_str(ctx, "Inspector");
    wb->insp_btn          = IG_NODE_NULL;
    wb->syncing_zoom      = false;
    wb->inspector         = ig_win_inspector(ctx, win);

    wb->comment_mode_sig  = ig_sig_bool(ctx, false);
    wb->comment_label_sig = ig_sig_str(ctx, "Comment");
    wb->pins_label_sig    = ig_sig_str(ctx, "Pins (0)");
    wb->composer_ctx_sig  = ig_sig_str(ctx, "");
    wb->composer_ab_sig   = ig_sig_str(ctx, "");
    wb->drawer_tab_sig    = ig_sig_i32(ctx, 0);
    wb->review_label_sig  = ig_sig_str(ctx, "Review 0/0");
    wb->shaders_label_sig = ig_sig_str(ctx, "Shaders (0)");
    wb->sh_stage_mode_sig = ig_sig_i32(ctx, 0);
    wb->sh_drs_en_sig     = ig_sig_bool(ctx, false);
    wb->sh_drs_scale_sig  = ig_sig_f32(ctx, 1.0f);
    for (uint32_t pi = 0u; pi < 8u; pi++) wb->sh_param_sigs[pi] = ig_sig_f32(ctx, 0.0f);
    wb->sh_editor_doc     = ig_doc_create(ctx, "");
    wb->sh_diag_ok        = true;
    wb->composer_doc      = ig_doc_create(ctx, "");

    ig_ab_enable(ctx, true);
    wb_ab_load(wb);
    wb_comments_load(wb);

    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    ig_node_t win_root = ig_win_root(ctx, win);

    IG_MOUNT(ctx, parent) {
        wb->root_box = ig_build_box(ctx, &(ig_box_t){
            .layout = { .fill = true, .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Igni Workbench",
        });

        IG_INTO(wb->root_box) {
            wb_mount_toolbar_and_stage(wb, _ig_ctx, badge_txt);
            wb_mount_overlay_layers(wb, _ig_ctx, tok);
        }
    }

    if (wb->inspector && !ig_node_is_null(wb->toolbar_node)) {
        ig_inspector_set_ignore_root(wb->inspector, wb->toolbar_node);
    }

    ig_ctx_set_pointer_intercept(ctx, wb_comment_pointer_intercept, wb);
    (void)ig_effect_create(ctx, wb_sync_viewport_effect, wb);
    (void)ig_effect_create(ctx, wb_sync_insp_effect,     wb);
    (void)ig_effect_create(ctx, wb_sync_comment_effect,  wb);
    (void)ig_effect_create(ctx, wb_sync_ab_effect,       wb);
    ig_node_on_layout(ctx, wb->stage_node, wb_on_stage_layout, wb);
    ig_node_on(ctx, wb->stage_node, IG_EV_SCROLL,  true,  wb_on_stage_scroll_cap,   wb);
    ig_node_on(ctx, wb->stage_node, IG_EV_CLICK,   true,  wb_on_stage_click_cap,    wb);
    ig_node_on(ctx, wb->stage_node, IG_EV_CLICK,   false, wb_on_win_click_bubble,   wb);
    ig_node_on(ctx, wb->stage_node, IG_EV_WHEEL,   false, wb_on_stage_wheel_bubble, wb);
    ig_node_on(ctx, win_root, IG_EV_KEY_DOWN,      true,  wb_on_key_cap,           wb);
    ig_node_on(ctx, win_root, IG_EV_POINTER_MOVE,  true,  wb_on_ptr_move_cap,      wb);
    ig_node_on(ctx, win_root, IG_EV_POINTER_DOWN,  true,  wb_on_ptr_down_cap,      wb);
    ig_node_on(ctx, win_root, IG_EV_POINTER_UP,    true,  wb_on_ptr_up_cap,        wb);
    ig_node_on(ctx, win_root, IG_EV_POINTER_LEAVE, false, wb_on_ptr_leave,         wb);
    ig_node_on(ctx, win_root, IG_EV_NAV_BACK,      false, wb_on_win_nav_bubble,    wb);
    ig_node_on(ctx, win_root, IG_EV_NAV_FORWARD,   false, wb_on_win_nav_bubble,    wb);

    ig_scope_pop(ctx);

    wb_comments_update_pins_badge(wb);
    wb_ab_update_review_pill(wb);
    wb_shaders_update_pill(wb);
    wb_ab_set_diff_visible(wb, ig_ab_count(ctx) > 0u && !wb->ab_peeking && wb->drawer_tab == 0);
    return true;
}

ig_wb_t *ig_wb_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t parent, const ig_wb_config_t *cfg) {
    ig_wb_t *wb = ig_wb_create(cfg);
    if (!wb) return NULL;
    wb->owned_by_scope = true;
    if (!ig_wb_mount_into(wb, ctx, win, parent)) {
        wb->owned_by_scope = false;
        ig_wb_destroy(wb);
        return NULL;
    }
    return wb;
}

void ig_wb_destroy(ig_wb_t *wb) {
    if (!wb) return;
    wb->owned_by_scope = false;
    if (wb->mounted && wb->ctx && !ig_scope_is_null(wb->ui_scope)) {
        ig_scope_dispose(wb->ctx, wb->ui_scope);
    } else {
        wb_scope_cleanup(wb);
    }
    free(wb->comments);
    free(wb->pin_views);
    free(wb->ab_base_snap.nodes);
    wb->comments           = NULL;
    wb->pin_views          = NULL;
    wb->ab_base_snap.nodes = NULL;
    free(wb);
}
