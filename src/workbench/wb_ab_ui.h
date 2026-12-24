/* wb_ab_ui.h — A/B async sync, Peek Original, option controls, and Review sidebar tab */
/* ==================== A/B Review Interactive Handlers & Async Sync ==================== */

static void wb_on_async_ab_sync(ig_ctx_t *ctx, void *payload, void *ud) {
    (void)payload;
    ig_wb_t *wb = wb_slot_resolve(ud);
    if (!wb || !wb->mounted || wb->ctx != ctx || ig_win_is_null(wb->win)) return;
    bool want_diff   = wb->ab_sync_want_diff;
    bool want_scroll = wb->ab_sync_want_scroll;
    bool want_drawer = wb->ab_sync_want_drawer;
    wb->ab_sync_posted      = false;
    wb->ab_sync_want_diff   = false;
    wb->ab_sync_want_scroll = false;
    wb->ab_sync_want_drawer = false;

    if (ig_ab_count(ctx) == 0u) return;
    if (!wb->in_layout_cb) {
        ig_frame_begin(ctx);
        ig_layout_solve(ctx, wb->win);
        ig_frame_end(ctx);
    }
    if (want_scroll) wb_ab_scroll_to_active(wb);
    if (want_diff)   wb_ab_compute_diff(wb);
    wb_comments_rebuild_pins(wb);
    wb_ab_update_review_pill(wb);
    if (want_drawer && wb->drawer_open && wb->drawer_tab == 0) {
        wb_comments_rebuild_drawer(wb);
    }
}

static void wb_ab_schedule_sync(ig_wb_t *wb, bool want_diff, bool want_scroll, bool want_drawer) {
    if (!wb || !wb->ctx) return;
    if (want_diff)   wb->ab_sync_want_diff   = true;
    if (want_scroll) wb->ab_sync_want_scroll = true;
    if (want_drawer) wb->ab_sync_want_drawer = true;
    if (!wb->ab_sync_posted) {
        void *tok = wb_slot_token(wb);
        if (tok) wb->ab_sync_posted = ig_async_post(wb->ctx, wb_on_async_ab_sync, NULL, tok);
    }
}

static void wb_ab_jump_to(ig_wb_t *wb, uint32_t item_idx, int32_t opt_idx_or_neg1, bool open_review) {
    if (!wb || !wb->ctx) return;
    uint32_t n = ig_ab_count(wb->ctx);
    if (n == 0u || item_idx >= n) return;
    if (wb->ab_peeking) wb_ab_end_peek(wb);

    ig_ab_set_active_idx(wb->ctx, (int32_t)item_idx);
    bool opt_changed = false;
    if (opt_idx_or_neg1 >= 0) {
        opt_changed = ig_ab_set_option(wb->ctx, item_idx, opt_idx_or_neg1);
    }

    ig_ab_item_info_t info;
    if (!ig_ab_item_info(wb->ctx, item_idx, &info)) return;

    if (open_review) {
        wb->drawer_tab = 0;
        if (!ig_sig_is_null(wb->drawer_tab_sig)) ig_sig_set_i32(wb->ctx, wb->drawer_tab_sig, 0);
        if (!wb->drawer_open) wb_comments_set_drawer_open(wb, true);
    }

    if (info.route[0]) {
        char cur_r[128];
        wb_current_route(wb, cur_r, sizeof(cur_r));
        if (!wb_routes_equal(cur_r, info.route)) {
            wb_navigate_to_route(wb, info.route);
        }
    }
    (void)wb_ab_save(wb);
    wb_ab_update_review_pill(wb);
    if (opt_changed) wb_notify_ab_changed(wb, item_idx);
    wb_ab_schedule_sync(wb, true, true, true);
}

static void wb_ab_end_peek(ig_wb_t *wb) {
    if (!wb || !wb->ctx || !wb->ab_peeking) return;
    wb->ab_peeking = false;
    int32_t ai = ig_ab_active_idx(wb->ctx);
    ig_ab_item_info_t info;
    if (ai >= 0 && ig_ab_item_info(wb->ctx, (uint32_t)ai, &info) && !ig_sig_is_null(info.sig)) {
        ig_sig_set_i32(wb->ctx, info.sig, info.selected_idx);
    }
    wb_ab_set_diff_visible(wb, wb->drawer_tab == 0);
    wb_comments_rebuild_pins(wb);
    wb_ab_position_diff_outlines(wb);
}

static void wb_ab_on_peek_down(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb || !wb->ctx) return;
    int32_t ai = ig_ab_active_idx(wb->ctx);
    ig_ab_item_info_t info;
    if (ai < 0 || !ig_ab_item_info(wb->ctx, (uint32_t)ai, &info)) return;
    if (info.selected_idx <= 0 || ig_sig_is_null(info.sig)) return;
    wb->ab_peeking = true;
    ig_sig_set_i32(wb->ctx, info.sig, 0);
    wb_ab_set_diff_visible(wb, false);
    wb_comments_rebuild_pins(wb);
}

static void wb_ab_on_peek_up(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_ab_end_peek((ig_wb_t *)ud);
}

static void wb_ab_on_item_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_ab_opt_cb_ud_t *ou = (wb_ab_opt_cb_ud_t *)ud;
    if (!ou || !ou->wb) return;
    wb_ab_jump_to(ou->wb, ou->item_idx, -1, true);
}

static void wb_ab_on_opt_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_ab_opt_cb_ud_t *ou = (wb_ab_opt_cb_ud_t *)ud;
    if (!ou || !ou->wb) return;
    ig_wb_t *wb = ou->wb;
    if (wb->ab_peeking) wb_ab_end_peek(wb);
    ig_ab_item_info_t info;
    bool has_info = ig_ab_item_info(wb->ctx, ou->item_idx, &info);
    bool need_jump = false;
    if (has_info) {
        if (ou->option_idx == info.selected_idx) {
            need_jump = true;
        } else if (info.route[0]) {
            char cur_r[128];
            wb_current_route(wb, cur_r, sizeof(cur_r));
            if (!wb_routes_equal(cur_r, info.route)) need_jump = true;
        }
    }
    if (need_jump) {
        wb_ab_jump_to(wb, ou->item_idx, ou->option_idx, true);
        return;
    }
    (void)ig_ab_set_option(wb->ctx, ou->item_idx, ou->option_idx);
    (void)wb_ab_save(wb);
    wb_ab_update_review_pill(wb);
    wb_notify_ab_changed(wb, ou->item_idx);
    wb_ab_schedule_sync(wb, true, false, true);
}

static void wb_ab_on_prev_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb || !wb->ctx) return;
    uint32_t n = ig_ab_count(wb->ctx);
    if (n <= 1u) return;
    int32_t ai = ig_ab_active_idx(wb->ctx);
    uint32_t prev = (ai <= 0) ? (n - 1u) : (uint32_t)(ai - 1);
    wb_ab_jump_to(wb, prev, -1, true);
}

static void wb_ab_on_next_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb || !wb->ctx) return;
    uint32_t n = ig_ab_count(wb->ctx);
    if (n <= 1u) return;
    int32_t ai = ig_ab_active_idx(wb->ctx);
    uint32_t next = ((uint32_t)(ai + 1)) % n;
    wb_ab_jump_to(wb, next, -1, true);
}

static void wb_ab_on_pick_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb || !wb->ctx) return;
    uint32_t n = ig_ab_count(wb->ctx);
    int32_t ai = ig_ab_active_idx(wb->ctx);
    ig_ab_item_info_t info;
    if (n == 0u || ai < 0 || !ig_ab_item_info(wb->ctx, (uint32_t)ai, &info)) return;
    if (wb->ab_peeking) wb_ab_end_peek(wb);

    (void)ig_ab_pick_option(wb->ctx, (uint32_t)ai, info.selected_idx);
    (void)wb_ab_save(wb);
    wb_notify_ab_changed(wb, (uint32_t)ai);

    uint32_t next_idx = (uint32_t)ai;
    if (n > 1u) {
        bool found_unpicked = false;
        for (uint32_t step = 1u; step < n; step++) {
            uint32_t cand = ((uint32_t)ai + step) % n;
            ig_ab_item_info_t ci;
            if (ig_ab_item_info(wb->ctx, cand, &ci) && ci.picked_idx < 0) {
                next_idx = cand;
                found_unpicked = true;
                break;
            }
        }
        if (!found_unpicked) {
            next_idx = ((uint32_t)ai + 1u) % n;
        }
    }
    if (next_idx != (uint32_t)ai) {
        wb_ab_jump_to(wb, next_idx, -1, true);
    } else {
        wb_ab_update_review_pill(wb);
        wb_comments_rebuild_drawer(wb);
    }
}

static void wb_ab_on_pin_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb || !wb->ctx) return;
    wb->ab_pin_tag_mode         = true;
    wb->reopen_review_after_pin = true;
    wb_set_comment_mode(wb, true);
}

static void wb_on_drawer_tab_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    (void)ctx;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb) return;
    if (idx >= 0 && (uint32_t)idx < wb->drawer_tab_count) {
        wb->drawer_tab = wb->drawer_tab_map[idx];
    } else {
        wb->drawer_tab = 1;
    }
    wb_ab_set_diff_visible(wb, wb->drawer_tab == 0 && !wb->ab_peeking && ig_ab_count(wb->ctx) > 0u);
    wb_ab_update_review_pill(wb);
    wb_shaders_update_pill(wb);
    wb_comments_update_pins_badge(wb);
    wb_comments_rebuild_drawer(wb);
}

static void wb_ab_toggle_review_sidebar(ig_wb_t *wb) {
    if (!wb || !wb->ctx || ig_ab_count(wb->ctx) == 0u) return;
    if (wb->drawer_open && wb->drawer_tab == 0) {
        wb_comments_set_drawer_open(wb, false);
    } else {
        wb->drawer_tab = 0;
        if (!ig_sig_is_null(wb->drawer_tab_sig)) ig_sig_set_i32(wb->ctx, wb->drawer_tab_sig, 0);
        wb_comments_set_drawer_open(wb, true);
        wb_ab_schedule_sync(wb, true, false, true);
    }
    wb_ab_update_review_pill(wb);
}

static void wb_on_review_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_ab_toggle_review_sidebar((ig_wb_t *)ud);
}

static void wb_sync_ab_effect(ig_ctx_t *ctx, void *ud) {
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!ctx || !wb) return;
    ig_sig_t vs = ig_ab_version_signal(ctx);
    if (!ig_sig_is_null(vs)) (void)ig_sig_get_i32(ctx, vs);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    wb_ab_update_review_pill(wb);
    if (wb->diff_outline_count > 0u) {
        wb_ab_rebuild_diff_outlines(wb);
    }
}

static void wb_render_review_diff_and_pins(ig_wb_t *wb, ig_ctx_t *_ig_ctx, int32_t ai,
                                           const ig_ab_item_info_t *info) {
    if (info->selected_idx > 0) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                        .pad = ig_pad_xy_rem(0.68f, 0.55f), .gap = ig_rem(0.38f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .radius_rem = 0.55f },
        }) {
            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.35f), .w = ig_pct(100.0f), .wrap = true }) {
                IG_TEXT("Diff vs Original", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true,
                });
                IG_TEXT(wb->ab_diff_summary[0] ? wb->ab_diff_summary : "Matches Original", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                    .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                });
            }
            if (wb->ab_diff_modified > 0u || wb->ab_diff_added > 0u || wb->ab_diff_moved > 0u) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .wrap = true, .align_y = IG_CENTER }) {
                    if (wb->ab_diff_modified > 0u) {
                        IG_TEXT("\xE2\x97\x8F Modified", &(ig_text_t){
                            .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG, .non_selectable = true,
                        });
                    }
                    if (wb->ab_diff_added > 0u) {
                        IG_TEXT("\xE2\x97\x8F Added", &(ig_text_t){
                            .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_SUCCESS_FG, .non_selectable = true,
                        });
                    }
                    if (wb->ab_diff_moved > 0u) {
                        IG_TEXT("\xE2\x97\x8F Moved/Resized", &(ig_text_t){
                            .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_WARNING_FG, .non_selectable = true,
                        });
                    }
                }
            }
            for (uint32_t ti = 0u; ti < wb->ab_text_diff_count; ti++) {
                char diff_buf[512];
                ig_text_span_t spans[WB_DIFF_MAX_SPANS];
                uint32_t sp_n = 0u;
                wb_build_word_diff(wb->ab_text_diffs[ti].old_text,
                                   wb->ab_text_diffs[ti].new_text,
                                   diff_buf, sizeof(diff_buf),
                                   spans, &sp_n, WB_DIFF_MAX_SPANS);
                if (diff_buf[0]) {
                    ig_node_t tn = ig_build_text(wb->ctx, diff_buf, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                    });
                    if (sp_n > 0u) ig_node_set_text_spans(wb->ctx, tn, spans, sp_n);
                }
            }
        }
    }

    uint32_t cur_pin_n = 0u;
    for (uint32_t ci = 0u; ci < wb->comment_count; ci++) {
        const wb_comment_t *c = &wb->comments[ci];
        if (strcmp(c->ab_id, info->id) == 0 && c->ab_option_idx == info->selected_idx &&
            (!c->resolved || wb->show_resolved)) {
            cur_pin_n++;
        }
    }

    bool has_sib_pins = false;
    for (uint32_t oi = 0u; oi < info->option_count; oi++) {
        if ((int32_t)oi != info->selected_idx && wb_ab_count_option_pins(wb, info->id, (int32_t)oi) > 0u) {
            has_sib_pins = true;
            break;
        }
    }

    if (cur_pin_n > 0u || has_sib_pins) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.38f), .w = ig_pct(100.0f) }) {
            char pin_hdr[96];
            snprintf(pin_hdr, sizeof(pin_hdr), "Pins on %s (%u)",
                     info->options[info->selected_idx], cur_pin_n);
            IG_TEXT(pin_hdr, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
            });

            for (uint32_t ci = 0u; ci < wb->comment_count; ci++) {
                const wb_comment_t *c = &wb->comments[ci];
                if (strcmp(c->ab_id, info->id) != 0 || c->ab_option_idx != info->selected_idx) continue;
                if (c->resolved && !wb->show_resolved) continue;

                wb_comment_cb_ud_t *cu = (wb_comment_cb_ud_t *)ig_scope_alloc(
                    wb->ctx, sizeof(wb_comment_cb_ud_t));
                if (cu) { cu->wb = wb; cu->comment_id = c->id; }

                char pid[24], j_a11y[96], r_a11y[64];
                snprintf(pid, sizeof(pid), c->resolved ? "#%u Done" : "#%u", c->id);
                snprintf(j_a11y, sizeof(j_a11y), "Jump to option pin #%u", c->id);
                snprintf(r_a11y, sizeof(r_a11y), "%s option pin #%u", c->resolved ? "Reopen" : "Resolve", c->id);

                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                                .pad = ig_pad_xy_rem(0.60f, 0.48f), .gap = ig_rem(0.28f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .radius_rem = 0.50f },
                }) {
                    IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.30f), .w = ig_pct(100.0f) }) {
                        IG_BADGE(&(ig_badge_t){
                            .text = pid,
                            .tone = c->resolved ? IG_TONE_SUCCESS : IG_TONE_WARNING,
                        });
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.25f), .align_y = IG_CENTER }) {
                            IG_BUTTON(&(ig_btn_t){
                                .label = "Jump", .a11y_label = j_a11y,
                                .variant = IG_BTN_TINTED,
                                .on_click = wb_on_drawer_jump_btn, .ud = cu,
                            });
                            IG_BUTTON(&(ig_btn_t){
                                .label = c->resolved ? "Reopen" : "Resolve", .a11y_label = r_a11y,
                                .variant = IG_BTN_SURFACE,
                                .on_click = wb_on_thread_resolve_btn, .ud = cu,
                            });
                        }
                    }
                    IG_TEXT(c->text, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                    });
                }
            }

            if (has_sib_pins) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.30f), .wrap = true, .align_y = IG_CENTER }) {
                    for (uint32_t oi = 0u; oi < info->option_count; oi++) {
                        if ((int32_t)oi == info->selected_idx) continue;
                        uint32_t sp = wb_ab_count_option_pins(wb, info->id, (int32_t)oi);
                        if (sp == 0u) continue;
                        wb_ab_opt_cb_ud_t *ou = (wb_ab_opt_cb_ud_t *)ig_scope_alloc(
                            wb->ctx, sizeof(wb_ab_opt_cb_ud_t));
                        if (ou) { ou->wb = wb; ou->item_idx = (uint32_t)ai; ou->option_idx = (int32_t)oi; }
                        char slbl[96], sa11y[128];
                        snprintf(slbl, sizeof(slbl), "%s (%u pin%s)", info->options[oi], sp, sp == 1u ? "" : "s");
                        snprintf(sa11y, sizeof(sa11y), "Switch to %s with %u open pin%s",
                                 info->options[oi], sp, sp == 1u ? "" : "s");
                        IG_BUTTON(&(ig_btn_t){
                            .label = slbl, .a11y_label = sa11y,
                            .variant = IG_BTN_TINTED,
                            .on_click = wb_ab_on_opt_click, .ud = ou,
                        });
                    }
                }
            }
        }
    }
}

static void wb_render_review_tab(ig_wb_t *wb, float list_max_h) {
    uint32_t n      = ig_ab_count(wb->ctx);
    uint32_t picked = wb_ab_count_picked(wb->ctx);
    int32_t  ai     = ig_ab_active_idx(wb->ctx);
    ig_ab_item_info_t info;
    if (n == 0u || ai < 0 || !ig_ab_item_info(wb->ctx, (uint32_t)ai, &info)) return;

    ig_node_t sc = ig_build_scroll(wb->ctx, &(ig_scroll_t){
        .scroll_y = true, .w = ig_pct(100.0f),
    });
    {
        ig_layout_in_t sli = *ig_node_get_layout(wb->ctx, sc);
        sli.max_h = ig_px(list_max_h);
        ig_node_set_layout(wb->ctx, sc, &sli);
    }

    IG_MOUNT(wb->ctx, sc) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.60f), .w = ig_pct(100.0f) }) {
            if (picked == n) {
                char ready_txt[96];
                snprintf(ready_txt, sizeof(ready_txt), "All %u picked \xE2\x80\x94 ready for agent", n);
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.45f),
                                .w = ig_pct(100.0f), .pad = ig_pad_xy_rem(0.65f, 0.45f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_SUCCESS_FG,
                                .border_w = 1.0f, .radius_rem = 0.55f },
                }) {
                    IG_ICON(IG_ICON_CHECK, &(ig_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IG_TOK_SUCCESS_FG });
                    IG_TEXT(ready_txt, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true, .non_selectable = true,
                    });
                }
            }

            char q_hdr[144];
            snprintf(q_hdr, sizeof(q_hdr), "%d / %u \xC2\xB7 %s", ai + 1, n, info.title);
            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.35f), .w = ig_pct(100.0f) }) {
                IG_ICON_BUTTON(&(ig_icon_btn_t){
                    .icon = IG_ICON_CHEVRON_LEFT, .a11y_label = "Previous review item",
                    .variant = IG_BTN_SURFACE, .disabled = (n <= 1u),
                    .on_click = wb_ab_on_prev_btn, .ud = wb,
                });
                wb_ab_opt_cb_ud_t *iu = (wb_ab_opt_cb_ud_t *)ig_scope_alloc(
                    wb->ctx, sizeof(wb_ab_opt_cb_ud_t));
                if (iu) { iu->wb = wb; iu->item_idx = (uint32_t)ai; iu->option_idx = -1; }
                ig_node_t item_hdr = ig_build_box(wb->ctx, &(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .w = ig_grow(1.0f), .min_h = ig_rem(2.1f),
                                .pad = ig_pad_xy_rem(0.35f, 0.25f), .gap = ig_rem(0.18f),
                                .align_x = IG_CENTER, .align_y = IG_CENTER,
                                .cursor = IG_CURSOR_POINTER },
                    .style  = { .radius_rem = 0.45f },
                    .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Jump to active review item",
                });
                ig_a11y_set_states(wb->ctx, item_hdr, IG_A11Y_STATE_FOCUSABLE, true);
                ig_node_on(wb->ctx, item_hdr, IG_EV_CLICK, false, wb_ab_on_item_click, iu);
                IG_INTO(item_hdr) {
                    IG_TEXT(q_hdr, &(ig_text_t){
                        .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
                        .wrap = true, .align = IG_TEXT_CENTER, .non_selectable = true,
                    });
                    if (info.picked_idx >= 0) {
                        IG_BADGE(&(ig_badge_t){ .text = "Picked", .tone = IG_TONE_SUCCESS });
                    }
                }
                IG_ICON_BUTTON(&(ig_icon_btn_t){
                    .icon = IG_ICON_CHEVRON_RIGHT, .a11y_label = "Next review item",
                    .variant = IG_BTN_SURFACE, .disabled = (n <= 1u),
                    .on_click = wb_ab_on_next_btn, .ud = wb,
                });
            }
            if (info.description[0]) {
                IG_TEXT(info.description, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true, .non_selectable = true,
                });
            }

            IG_COL(&(ig_col_t){ .gap = ig_rem(0.40f), .w = ig_pct(100.0f) }) {
                for (uint32_t oi = 0u; oi < info.option_count; oi++) {
                    bool is_sel    = ((int32_t)oi == info.selected_idx);
                    bool is_picked = ((int32_t)oi == info.picked_idx);
                    wb_ab_opt_cb_ud_t *ou = (wb_ab_opt_cb_ud_t *)ig_scope_alloc(
                        wb->ctx, sizeof(wb_ab_opt_cb_ud_t));
                    if (ou) { ou->wb = wb; ou->item_idx = (uint32_t)ai; ou->option_idx = (int32_t)oi; }

                    char opt_a11y[128];
                    snprintf(opt_a11y, sizeof(opt_a11y), "Option %u: %s%s",
                             oi + 1u, info.options[oi], is_picked ? " (picked)" : "");

                    ig_node_t card = ig_build_box(wb->ctx, &(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .min_h = ig_rem(2.3f),
                                    .pad = ig_pad_xy_rem(0.68f, 0.52f), .gap = ig_rem(0.22f) },
                        .style  = { .bg_tok = is_sel ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_BASE,
                                    .border_tok = is_sel ? IG_TOK_ACCENT_FG : IG_TOK_NONE,
                                    .border_w = is_sel ? 1.5f : 0.0f,
                                    .inner_rim = is_sel ? 0.12f : 0.0f,
                                    .radius_rem = 0.55f },
                        .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = opt_a11y,
                    });
                    {
                        ig_style_t cst = *ig_node_get_style(wb->ctx, card);
                        cst.cursor = IG_CURSOR_POINTER;
                        ig_node_set_style(wb->ctx, card, &cst);
                    }
                    ig_a11y_set_states(wb->ctx, card, IG_A11Y_STATE_FOCUSABLE, true);
                    ig_a11y_set_states(wb->ctx, card, IG_A11Y_STATE_PRESSED, is_sel);
                    ig_node_on(wb->ctx, card, IG_EV_CLICK, false, wb_ab_on_opt_click, ou);

                    IG_INTO(card) {
                        IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.35f), .w = ig_pct(100.0f) }) {
                            IG_TEXT(info.options[oi], &(ig_text_t){
                                .role = IG_TYPE_SMALL,
                                .fg_tok = is_sel ? IG_TOK_ACCENT_FG : IG_TOK_FG_PRIMARY,
                                .wrap = true, .non_selectable = true,
                            });
                            IG_ROW(&(ig_row_t){ .align_y = IG_CENTER, .gap = ig_rem(0.25f) }) {
                                if (is_picked) {
                                    IG_ICON(IG_ICON_CHECK, &(ig_icon_spec_t){
                                        .size_rem = 0.85f, .fg_tok = IG_TOK_SUCCESS_FG,
                                    });
                                } else if (oi == 0u) {
                                    IG_TEXT("Base", &(ig_text_t){
                                        .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_TERTIARY, .non_selectable = true,
                                    });
                                }
                            }
                        }
                        if (info.option_notes[oi][0]) {
                            IG_TEXT(info.option_notes[oi], &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                                .wrap = true, .non_selectable = true,
                            });
                        }
                    }
                }
            }

            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .wrap = true, .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                ig_node_t peek_btn = IG_BUTTON(&(ig_btn_t){
                    .label = "Peek Original",
                    .a11y_label = "Hold to peek Original baseline",
                    .icon = IG_ICON_EYE,
                    .variant = IG_BTN_SURFACE,
                    .disabled = (info.selected_idx == 0),
                });
                if (info.selected_idx > 0 && ig_node_is_alive(wb->ctx, peek_btn)) {
                    ig_node_on(wb->ctx, peek_btn, IG_EV_POINTER_DOWN,  false, wb_ab_on_peek_down, wb);
                    ig_node_on(wb->ctx, peek_btn, IG_EV_POINTER_UP,    false, wb_ab_on_peek_up,   wb);
                    ig_node_on(wb->ctx, peek_btn, IG_EV_POINTER_LEAVE, false, wb_ab_on_peek_up,   wb);
                }
                IG_BUTTON(&(ig_btn_t){
                    .label = "Pick",
                    .a11y_label = "Pick active option and advance",
                    .icon = IG_ICON_CHECK,
                    .variant = IG_BTN_SOLID,
                    .on_click = wb_ab_on_pick_btn, .ud = wb,
                });
                IG_BUTTON(&(ig_btn_t){
                    .label = "Pin",
                    .a11y_label = "Drop review pin on active option",
                    .icon = IG_ICON_MESSAGE,
                    .variant = IG_BTN_SURFACE,
                    .on_click = wb_ab_on_pin_btn, .ud = wb,
                });
            }

            wb_render_review_diff_and_pins(wb, _ig_ctx, ai, &info);
        }
    }
}

