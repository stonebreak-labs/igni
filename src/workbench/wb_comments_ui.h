/* wb_comments_ui.h — Floating composer, thread popover, pin badges, and comments drawer */
static void wb_comments_close_composer(ig_wb_t *wb) {
    if (!wb || !wb->ctx) return;
    wb->composer_open = false;
    if (ig_node_is_alive(wb->ctx, wb->composer_box)) {
        ig_node_set_display(wb->ctx, wb->composer_box, IG_DISPLAY_NONE);
    }
    if (ig_node_is_alive(wb->ctx, wb->draft_pin)) {
        ig_node_set_display(wb->ctx, wb->draft_pin, IG_DISPLAY_NONE);
    }
    if (ig_node_eq(ig_focus_get(wb->ctx), wb->composer_tf)) {
        ig_focus_clear(wb->ctx);
    }
}

static void wb_comments_open_composer(ig_wb_t *wb, ig_node_t raw_target, float x, float y) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->composer_box)) return;
    wb_comments_close_thread(wb);
    wb_comments_set_drawer_open(wb, false);
    wb_hide_comment_hover(wb);

    wb_capture_target_meta(wb, raw_target, x, y, &wb->draft_meta);
    wb->draft_click_x = x;
    wb->draft_click_y = y;
    wb->composer_open = true;

    char hdr[192];
    wb_format_target_header(wb->draft_meta.target_kind, wb->draft_meta.target_role,
                            wb->draft_meta.target_label,
                            wb->draft_meta.target_rect[2], wb->draft_meta.target_rect[3],
                            hdr, sizeof(hdr));
    ig_sig_set_str(wb->ctx, wb->composer_ctx_sig, hdr);

    if (ig_node_is_alive(wb->ctx, wb->composer_ab_row)) {
        if (wb->draft_meta.ab_id[0]) {
            char ab_lbl[160];
            ig_ab_item_info_t info;
            int32_t ai = wb_ab_resolve_id_or_idx(wb->ctx, wb->draft_meta.ab_id);
            const char *t = (ai >= 0 && ig_ab_item_info(wb->ctx, (uint32_t)ai, &info))
                          ? info.title : wb->draft_meta.ab_id;
            snprintf(ab_lbl, sizeof(ab_lbl), "%.72s \xC2\xB7 %.56s",
                     t, wb->draft_meta.ab_option_label[0] ? wb->draft_meta.ab_option_label : "Option");
            ig_sig_set_str(wb->ctx, wb->composer_ab_sig, ab_lbl);
            ig_node_set_display(wb->ctx, wb->composer_ab_row, IG_DISPLAY_FLEX);
        } else {
            ig_sig_set_str(wb->ctx, wb->composer_ab_sig, "");
            ig_node_set_display(wb->ctx, wb->composer_ab_row, IG_DISPLAY_NONE);
        }
    }

    if (ig_doc_is_alive(wb->ctx, wb->composer_doc)) {
        ig_doc_set_text(wb->ctx, wb->composer_doc, "", 0u);
        ig_doc_set_cursor(wb->ctx, wb->composer_doc, 0u, false);
    }

    const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    ig_rect_t ob = wb_overlay_bounds(wb);

    ig_node_t sem_target = wb_resolve_semantic_target(wb, raw_target);
    ig_rect_t dr = { wb->draft_meta.target_rect[0], wb->draft_meta.target_rect[1],
                     wb->draft_meta.target_rect[2], wb->draft_meta.target_rect[3] };
    ig_rect_t clip_r = ig_node_rect(wb->ctx, wb->stage_node);
    if (!ig_node_is_null(sem_target)) {
        ig_rect_t sr_rect, sr_clip;
        if (wb_node_visible_clip_rect(wb, sem_target, &sr_rect, &sr_clip)) {
            dr     = sr_rect;
            clip_r = sr_clip;
        }
    }
    ig_rect_t vis = ig_rect_intersect(dr, clip_r);
    if (vis.w > 1.0f && vis.h > 1.0f && ig_node_is_alive(wb->ctx, wb->comment_hl_box)) {
        ig_layout_in_t hli = *ig_node_get_layout(wb->ctx, wb->comment_hl_box);
        hli.display = IG_DISPLAY_FLEX;
        hli.pos     = IG_POS_ABSOLUTE;
        hli.inset_x = ig_px(vis.x - ob.x);
        hli.inset_y = ig_px(vis.y - ob.y);
        hli.width   = ig_px(fmaxf(2.0f, vis.w));
        hli.height  = ig_px(fmaxf(2.0f, vis.h));
        ig_node_set_layout(wb->ctx, wb->comment_hl_box, &hli);
    }

    if (ig_node_is_alive(wb->ctx, wb->draft_pin)) {
        float dp_sz = fmaxf(26.0f, rem * 1.9f);
        float dx = (x - ob.x) - dp_sz * 0.5f;
        float dy = (y - ob.y) - dp_sz * 0.5f;
        ig_layout_in_t pli = *ig_node_get_layout(wb->ctx, wb->draft_pin);
        pli.display = IG_DISPLAY_FLEX;
        pli.pos     = IG_POS_ABSOLUTE;
        pli.inset_x = ig_px(dx);
        pli.inset_y = ig_px(dy);
        ig_node_set_layout(wb->ctx, wb->draft_pin, &pli);
    }

    wb_position_floating_card(wb, wb->composer_box, x, y, rem * 25.0f, rem * 14.5f);
    if (ig_node_is_alive(wb->ctx, wb->composer_tf)) {
        ig_focus_set(wb->ctx, wb->composer_tf);
    }
}

static wb_comment_t *wb_create_comment_from_meta(ig_wb_t *wb, const wb_comment_t *meta, const char *text) {
    if (!wb || !meta || !text) return NULL;
    char trimmed[512];
    while (*text && isspace((unsigned char)*text)) text++;
    snprintf(trimmed, sizeof(trimmed), "%s", text);
    size_t tlen = strlen(trimmed);
    while (tlen > 0u && isspace((unsigned char)trimmed[tlen - 1u])) trimmed[--tlen] = '\0';
    if (tlen == 0u) return NULL;

    wb_comment_t *slot = wb_append_comment_slot(wb);
    if (!slot) return NULL;
    *slot = *meta;
    if (wb->next_comment_id == 0u) wb->next_comment_id = 1u;
    slot->id       = wb->next_comment_id++;
    slot->resolved = false;
    slot->reply[0] = '\0';
    snprintf(slot->text, sizeof(slot->text), "%s", trimmed);

    (void)wb_comments_save(wb);
    wb_comments_rebuild_pins(wb);
    wb_comments_update_pins_badge(wb);
    if (wb->drawer_open) wb_comments_rebuild_drawer(wb);
    wb_notify_comments_changed(wb);
    return slot;
}

static void wb_composer_commit(ig_wb_t *wb) {
    if (!wb || !wb->ctx || !wb->composer_open) return;
    ig_str_buf_t tb;
    ig_str_buf_init(&tb, ig_alloc_default());
    (void)ig_doc_get_text(wb->ctx, wb->composer_doc, &tb);
    const char *raw = ig_str_buf_cstr(&tb);
    wb_comment_t *added = wb_create_comment_from_meta(wb, &wb->draft_meta, raw);
    ig_str_buf_free(&tb);
    if (added) {
        bool reopen = wb->reopen_review_after_pin;
        wb_comments_close_composer(wb);
        wb_hide_comment_hover(wb);
        if (reopen) {
            wb_set_comment_mode(wb, false);
            wb->drawer_tab = 0;
            if (!ig_sig_is_null(wb->drawer_tab_sig)) ig_sig_set_i32(wb->ctx, wb->drawer_tab_sig, 0);
            wb_comments_set_drawer_open(wb, true);
        }
    }
}

static void wb_composer_on_submit(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    wb_composer_commit((ig_wb_t *)ud);
}

static void wb_composer_on_post_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_composer_commit((ig_wb_t *)ud);
}

static void wb_composer_on_cancel_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    wb_comments_close_composer(wb);
    wb_hide_comment_hover(wb);
}

static void wb_navigate_to_route(ig_wb_t *wb, const char *route) {
    if (!wb || !wb->ctx || !route) return;
    char norm[128];
    wb_normalize_route(route, norm, sizeof(norm));
    if (!wb->cfg.embedded && !ig_win_is_null(wb->win)) {
        ig_win_set_route(wb->ctx, wb->win, norm, NULL);
    }
    snprintf(wb->last_route, sizeof(wb->last_route), "%s", norm);
    if (wb->cfg.ops.on_navigate_route) {
        wb->cfg.ops.on_navigate_route(norm, wb->cfg.ud);
    }
    wb->tree_change_gen++;
    wb->pins_need_sync_frames = 2u;
    if (!ig_win_is_null(wb->win) && !wb->in_layout_cb) {
        ig_frame_begin(wb->ctx);
        ig_layout_solve(wb->ctx, wb->win);
        ig_frame_end(wb->ctx);
    }
    wb_comments_rebuild_pins(wb);
    wb_schedule_pin_sync(wb, true, true, 0u);
}

static bool wb_comment_toggle_resolve_by_id(ig_wb_t *wb, uint32_t id, bool resolved, const char *reply_or_null) {
    wb_comment_t *c = wb_find_comment(wb, id);
    if (!c) return false;
    c->resolved = resolved;
    if (reply_or_null) {
        snprintf(c->reply, sizeof(c->reply), "%s", reply_or_null);
    }
    (void)wb_comments_save(wb);
    wb_comments_rebuild_pins(wb);
    wb_comments_update_pins_badge(wb);
    if (wb->active_thread_id == id) {
        if (resolved && !wb->show_resolved) wb_comments_close_thread(wb);
        else wb_comments_open_thread(wb, id);
    }
    if (wb->drawer_open) wb_comments_rebuild_drawer(wb);
    wb_notify_comments_changed(wb);
    return true;
}

static bool wb_comment_delete_by_id(ig_wb_t *wb, uint32_t id) {
    if (!wb) return false;
    for (uint32_t i = 0u; i < wb->comment_count; i++) {
        if (wb->comments[i].id == id) {
            if (i + 1u < wb->comment_count) {
                memmove(&wb->comments[i], &wb->comments[i + 1u],
                        (size_t)(wb->comment_count - i - 1u) * sizeof(wb_comment_t));
            }
            wb->comment_count--;
            if (wb->active_thread_id == id) wb_comments_close_thread(wb);
            (void)wb_comments_save(wb);
            wb_comments_rebuild_pins(wb);
            wb_comments_update_pins_badge(wb);
            if (wb->drawer_open) wb_comments_rebuild_drawer(wb);
            wb_notify_comments_changed(wb);
            return true;
        }
    }
    return false;
}

static void wb_on_pin_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_comment_cb_ud_t *cu = (wb_comment_cb_ud_t *)ud;
    if (!cu || !cu->wb) return;
    if (cu->wb->active_thread_id == cu->comment_id) {
        wb_comments_close_thread(cu->wb);
    } else {
        wb_comments_open_thread(cu->wb, cu->comment_id);
    }
}

static void wb_on_thread_close_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_comments_close_thread((ig_wb_t *)ud);
}

static void wb_on_thread_resolve_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_comment_cb_ud_t *cu = (wb_comment_cb_ud_t *)ud;
    if (!cu || !cu->wb) return;
    wb_comment_t *c = wb_find_comment(cu->wb, cu->comment_id);
    if (!c) return;
    (void)wb_comment_toggle_resolve_by_id(cu->wb, cu->comment_id, !c->resolved, NULL);
}

static void wb_on_thread_delete_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_comment_cb_ud_t *cu = (wb_comment_cb_ud_t *)ud;
    if (!cu || !cu->wb) return;
    (void)wb_comment_delete_by_id(cu->wb, cu->comment_id);
}

static void wb_on_drawer_jump_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_comment_cb_ud_t *cu = (wb_comment_cb_ud_t *)ud;
    if (!cu || !cu->wb) return;
    ig_wb_t *wb = cu->wb;
    wb_comment_t *c = wb_find_comment(wb, cu->comment_id);
    if (!c) return;
    char target_route[128];
    snprintf(target_route, sizeof(target_route), "%s", c->route);
    char target_ab_id[64];
    snprintf(target_ab_id, sizeof(target_ab_id), "%s", c->ab_id);
    int32_t target_ab_opt = c->ab_option_idx;
    uint32_t cid = c->id;
    bool was_resolved = c->resolved;

    wb_comments_set_drawer_open(wb, false);
    if (was_resolved && !wb->show_resolved) wb->show_resolved = true;

    if (target_ab_id[0]) {
        int32_t ai = wb_ab_resolve_id_or_idx(wb->ctx, target_ab_id);
        if (ai >= 0) {
            ig_ab_set_active_idx(wb->ctx, ai);
            if (target_ab_opt >= 0) {
                (void)ig_ab_set_option(wb->ctx, (uint32_t)ai, target_ab_opt);
                wb_notify_ab_changed(wb, (uint32_t)ai);
            }
            wb_ab_schedule_sync(wb, true, false, false);
        }
    }

    char cur_r[128];
    wb_current_route(wb, cur_r, sizeof(cur_r));
    if (!wb_routes_equal(cur_r, target_route)) {
        wb_navigate_to_route(wb, target_route);
        wb_schedule_pin_sync(wb, true, true, cid);
    } else {
        wb_comments_rebuild_pins(wb);
        for (uint32_t i = 0u; i < wb->pin_view_count; i++) {
            if (wb->pin_views[i].comment_id == cid &&
                !ig_node_is_null(wb->pin_views[i].anchor_node) &&
                ig_node_is_alive(wb->ctx, wb->pin_views[i].anchor_node)) {
                (void)ig_node_scroll_into_view(wb->ctx, wb->pin_views[i].anchor_node, NULL);
                wb_comments_position_pins(wb);
                break;
            }
        }
        wb_comments_open_thread(wb, cid);
    }
}

static void wb_on_drawer_close_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_comments_set_drawer_open((ig_wb_t *)ud, false);
}

static void wb_on_drawer_toggle_resolved(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb) return;
    wb->show_resolved = !wb->show_resolved;
    wb_comments_rebuild_pins(wb);
    wb_comments_rebuild_drawer(wb);
}

static void wb_comments_close_thread(ig_wb_t *wb) {
    if (!wb || !wb->ctx) return;
    wb->active_thread_id = 0u;
    if (!ig_scope_is_null(wb->thread_scope)) {
        ig_scope_dispose(wb->ctx, wb->thread_scope);
        wb->thread_scope = IG_SCOPE_NULL;
    }
    if (ig_node_is_alive(wb->ctx, wb->thread_body)) {
        ig_node_clear_children(wb->ctx, wb->thread_body);
    }
    if (ig_node_is_alive(wb->ctx, wb->thread_box)) {
        ig_node_set_display(wb->ctx, wb->thread_box, IG_DISPLAY_NONE);
    }
    if (ig_node_is_alive(wb->ctx, wb->thread_box) &&
        wb_node_is_descendant(wb->ctx, ig_focus_get(wb->ctx), wb->thread_box)) {
        ig_focus_clear(wb->ctx);
    }
}

static void wb_comments_open_thread(ig_wb_t *wb, uint32_t id) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->thread_box)) return;
    wb_comment_t *c = wb_find_comment(wb, id);
    if (!c) { wb_comments_close_thread(wb); return; }

    wb_comments_close_composer(wb);
    wb_comments_set_drawer_open(wb, false);

    if (!ig_scope_is_null(wb->thread_scope)) {
        ig_scope_dispose(wb->ctx, wb->thread_scope);
        wb->thread_scope = IG_SCOPE_NULL;
    }
    ig_node_clear_children(wb->ctx, wb->thread_body);
    wb->active_thread_id = id;

    float px = 120.0f, py = 120.0f;
    wb_pin_view_t *pv_match = NULL;
    for (uint32_t i = 0u; i < wb->pin_view_count; i++) {
        if (wb->pin_views[i].comment_id == id) { pv_match = &wb->pin_views[i]; break; }
    }
    if (!wb_compute_pin_screen_pos(wb, c,
                                   pv_match ? &pv_match->anchor_node : NULL,
                                   pv_match ? &pv_match->anchor_resolved : NULL,
                                   pv_match ? &pv_match->resolve_gen : NULL,
                                   &px, &py)) {
        ig_rect_t sr = ig_node_rect(wb->ctx, wb->stage_node);
        px = sr.x + 40.0f;
        py = sr.y + 40.0f;
    }

    const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;

    wb->thread_scope = ig_scope_create(wb->ctx, wb->ui_scope);
    ig_scope_push(wb->ctx, wb->thread_scope);
    wb_comment_cb_ud_t *cb_ud = (wb_comment_cb_ud_t *)ig_scope_alloc(wb->ctx, sizeof(wb_comment_cb_ud_t));
    if (cb_ud) { cb_ud->wb = wb; cb_ud->comment_id = id; }

    char badge_txt[32], hdr_txt[192], res_a11y[64], del_a11y[64];
    snprintf(badge_txt, sizeof(badge_txt), c->resolved ? "#%u Resolved" : "#%u Open", c->id);
    wb_format_target_header(c->target_kind, c->target_role, c->target_label,
                            c->target_rect[2], c->target_rect[3], hdr_txt, sizeof(hdr_txt));
    snprintf(res_a11y, sizeof(res_a11y), "%s comment #%u", c->resolved ? "Reopen" : "Resolve", c->id);
    snprintf(del_a11y, sizeof(del_a11y), "Delete comment #%u", c->id);

    IG_MOUNT(wb->ctx, wb->thread_body) {
        IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.4f), .w = ig_pct(100.0f) }) {
            IG_ROW(&(ig_row_t){ .align_y = IG_CENTER, .gap = ig_rem(0.35f) }) {
                IG_BADGE(&(ig_badge_t){
                    .text = badge_txt,
                    .tone = c->resolved ? IG_TONE_SUCCESS : IG_TONE_WARNING,
                });
                IG_TEXT(c->route, &(ig_text_t){
                    .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true,
                    .overflow = IG_TEXT_ELLIPSIS,
                });
            }
            IG_ICON_BUTTON(&(ig_icon_btn_t){
                .icon = IG_ICON_CLOSE, .a11y_label = "Close comment thread",
                .variant = IG_BTN_GHOST, .on_click = wb_on_thread_close_btn, .ud = wb,
            });
        }

        IG_TEXT(hdr_txt, &(ig_text_t){
            .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true,
            .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
        });
        if (c->ab_id[0]) {
            char ab_tag[160];
            snprintf(ab_tag, sizeof(ab_tag), "A/B: %.64s \xC2\xB7 %.56s",
                     c->ab_id, c->ab_option_label[0] ? c->ab_option_label : "Option");
            IG_BADGE(&(ig_badge_t){ .text = ab_tag, .tone = IG_TONE_ACCENT });
        }

        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .pad = ig_pad_xy_rem(0.70f, 0.58f), .gap = ig_rem(0.35f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_NONE, .border_w = 0.0f, .radius_rem = 0.55f },
        }) {
            IG_TEXT(c->text, &(ig_text_t){
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
            });
        }

        if (c->reply[0]) {
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .pad = ig_pad_xy_rem(0.70f, 0.55f), .gap = ig_rem(0.25f) },
                .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .border_tok = IG_TOK_NONE, .border_w = 0.0f, .radius_rem = 0.55f },
            }) {
                IG_TEXT("Agent Reply", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .non_selectable = true,
                });
                IG_TEXT(c->reply, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                });
            }
        }

        IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.45f), .w = ig_pct(100.0f) }) {
            IG_BUTTON(&(ig_btn_t){
                .label = c->resolved ? "Reopen" : "Resolve",
                .a11y_label = res_a11y,
                .icon = IG_ICON_CHECK,
                .variant = c->resolved ? IG_BTN_SURFACE : IG_BTN_SOLID,
                .on_click = wb_on_thread_resolve_btn, .ud = cb_ud,
            });
            IG_BUTTON(&(ig_btn_t){
                .label = "Delete",
                .a11y_label = del_a11y,
                .variant = IG_BTN_GHOST, .tone = IG_TONE_DANGER,
                .on_click = wb_on_thread_delete_btn, .ud = cb_ud,
            });
        }
    }
    ig_scope_pop(wb->ctx);

    float est_h = c->reply[0] ? (rem * 16.5f) : (rem * 12.5f);
    wb_position_floating_card(wb, wb->thread_box, px + rem * 1.1f, py, rem * 24.0f, est_h);
    ig_node_t cur_f = ig_focus_get(wb->ctx);
    if (!ig_node_is_null(cur_f) && !wb_node_is_descendant(wb->ctx, cur_f, wb->thread_box)) {
        ig_focus_clear(wb->ctx);
    }
}

static void wb_comments_position_drawer(ig_wb_t *wb) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->drawer_box)) return;
    ig_rect_t ob = wb_overlay_bounds(wb);
    const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float min_y = wb_toolbar_bottom_y_local(wb);
    float pad = 10.0f;
    float dw = fminf(rem * 26.0f, fmaxf(220.0f, ob.w - pad * 2.0f));
    float dx = fmaxf(pad, ob.w - dw - pad);
    float max_h = fmaxf(rem * 12.0f, ob.h - min_y - pad);

    if (wb->drawer_last_open == wb->drawer_open &&
        fabsf(wb->drawer_last_x - dx) < 0.5f &&
        fabsf(wb->drawer_last_y - min_y) < 0.5f &&
        fabsf(wb->drawer_last_w - dw) < 0.5f &&
        fabsf(wb->drawer_last_max_h - max_h) < 0.5f) {
        return;
    }

    ig_layout_in_t li = *ig_node_get_layout(wb->ctx, wb->drawer_box);
    li.display = wb->drawer_open ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE;
    li.pos     = IG_POS_ABSOLUTE;
    li.inset_x = ig_px(dx);
    li.inset_y = ig_px(min_y);
    li.width   = ig_px(dw);
    li.max_h   = ig_px(max_h);
    ig_node_set_layout(wb->ctx, wb->drawer_box, &li);
    wb->drawer_last_open  = wb->drawer_open;
    wb->drawer_last_x     = dx;
    wb->drawer_last_y     = min_y;
    wb->drawer_last_w     = dw;
    wb->drawer_last_max_h = max_h;
}


static void wb_comments_rebuild_drawer(ig_wb_t *wb) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->drawer_body)) return;
    if (!ig_scope_is_null(wb->drawer_scope)) {
        ig_scope_dispose(wb->ctx, wb->drawer_scope);
        wb->drawer_scope = IG_SCOPE_NULL;
    }
    ig_node_clear_children(wb->ctx, wb->drawer_body);
    if (!wb->drawer_open) return;

    const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    ig_rect_t ob = wb_overlay_bounds(wb);
    float min_y = wb_toolbar_bottom_y_local(wb);
    uint32_t ab_n = ig_ab_count(wb->ctx);
    uint32_t sh_n = wb_visible_shader_count(wb);

    const char *tab_labels[3];
    wb->drawer_tab_count = 0u;
    if (ab_n > 0u) {
        tab_labels[wb->drawer_tab_count]         = "Review";
        wb->drawer_tab_map[wb->drawer_tab_count] = 0;
        wb->drawer_tab_count++;
    }
    if (sh_n > 0u) {
        tab_labels[wb->drawer_tab_count]         = "Shaders";
        wb->drawer_tab_map[wb->drawer_tab_count] = 2;
        wb->drawer_tab_count++;
    }
    tab_labels[wb->drawer_tab_count]         = "Pins";
    wb->drawer_tab_map[wb->drawer_tab_count] = 1;
    wb->drawer_tab_count++;

    float hdr_reserve = (wb->drawer_tab_count > 1u) ? 9.5f : 6.5f;
    float list_max_h = fmaxf(rem * 8.0f, ob.h - min_y - rem * hdr_reserve);

    if (wb->drawer_tab == 0 && ab_n == 0u) wb->drawer_tab = (sh_n > 0u) ? 2 : 1;
    if (wb->drawer_tab == 2 && sh_n == 0u) wb->drawer_tab = (ab_n > 0u) ? 0 : 1;

    int32_t seg_idx = 0;
    for (uint32_t ti = 0u; ti < wb->drawer_tab_count; ti++) {
        if (wb->drawer_tab_map[ti] == wb->drawer_tab) { seg_idx = (int32_t)ti; break; }
    }
    if (!ig_sig_is_null(wb->drawer_tab_sig)) {
        ig_sig_set_i32(wb->ctx, wb->drawer_tab_sig, seg_idx);
    }

    wb->drawer_scope = ig_scope_create(wb->ctx, wb->ui_scope);
    ig_scope_push(wb->ctx, wb->drawer_scope);

    uint32_t open_n = ig_wb_comment_open_count(wb);
    char summary[64];
    snprintf(summary, sizeof(summary), "Comments (%u open)", open_n);

    IG_MOUNT(wb->ctx, wb->drawer_body) {
        if (wb->drawer_tab_count > 1u) {
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                            .gap = ig_rem(0.4f), .w = ig_pct(100.0f), .wrap = true, .no_shrink = true },
            }) {
                IG_SEGMENTED(&(ig_segmented_t){
                    .labels = tab_labels, .count = wb->drawer_tab_count,
                    .active = wb->drawer_tab_sig,
                    .a11y_label = "Studio sidebar tab",
                    .on_change = wb_on_drawer_tab_change, .ud = wb,
                });
                IG_ICON_BUTTON(&(ig_icon_btn_t){
                    .icon = IG_ICON_CLOSE, .a11y_label = "Close studio sidebar",
                    .variant = IG_BTN_GHOST, .on_click = wb_on_drawer_close_btn, .ud = wb,
                });
            }
        }

        if (ab_n > 0u && wb->drawer_tab == 0) {
            wb_render_review_tab(wb, list_max_h);
        } else if (sh_n > 0u && wb->drawer_tab == 2) {
            wb_render_shaders_tab(wb, list_max_h);
        } else {
            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.4f), .w = ig_pct(100.0f), .wrap = true }) {
                IG_TEXT(summary, &(ig_text_t){
                    .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
                    .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                });
                IG_ROW(&(ig_row_t){ .align_y = IG_CENTER, .gap = ig_rem(0.25f) }) {
                    IG_BUTTON(&(ig_btn_t){
                        .label = wb->show_resolved ? "Hide Done" : "Show Done",
                        .a11y_label = wb->show_resolved ? "Hide resolved pins on canvas" : "Show resolved pins on canvas",
                        .variant = IG_BTN_GHOST,
                        .on_click = wb_on_drawer_toggle_resolved, .ud = wb,
                    });
                    if (wb->drawer_tab_count <= 1u) {
                        IG_ICON_BUTTON(&(ig_icon_btn_t){
                            .icon = IG_ICON_CLOSE, .a11y_label = "Close comments drawer",
                            .variant = IG_BTN_GHOST, .on_click = wb_on_drawer_close_btn, .ud = wb,
                        });
                    }
                }
            }

            ig_node_t sc = ig_build_scroll(wb->ctx, &(ig_scroll_t){
                .scroll_y = true, .w = ig_pct(100.0f),
            });
            {
                ig_layout_in_t sli = *ig_node_get_layout(wb->ctx, sc);
                sli.max_h = ig_px(list_max_h);
                ig_node_set_layout(wb->ctx, sc, &sli);
            }

            IG_INTO(sc) {
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.50f), .w = ig_pct(100.0f) }) {
                    if (wb->comment_count == 0u) {
                        IG_TEXT("No review comments yet. Click Comment (Ctrl+Shift+C) and click any element to drop a pin.",
                                &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                    } else {
                        for (int pass = 0; pass < 2; pass++) {
                            bool want_res = (pass == 1);
                            for (uint32_t i = 0u; i < wb->comment_count; i++) {
                                const wb_comment_t *c = &wb->comments[i];
                                if (c->resolved != want_res) continue;

                                wb_comment_cb_ud_t *cu = (wb_comment_cb_ud_t *)ig_scope_alloc(
                                    wb->ctx, sizeof(wb_comment_cb_ud_t));
                                if (cu) { cu->wb = wb; cu->comment_id = c->id; }

                                char pid[24], meta[160], j_a11y[176], r_a11y[64], d_a11y[64];
                                snprintf(pid, sizeof(pid), c->resolved ? "#%u Done" : "#%u", c->id);
                                wb_format_target_header(c->target_kind, c->target_role, c->target_label,
                                                        c->target_rect[2], c->target_rect[3], meta, sizeof(meta));
                                snprintf(j_a11y, sizeof(j_a11y), "Jump to comment #%u on %s", c->id, c->route);
                                snprintf(r_a11y, sizeof(r_a11y), "%s comment #%u", c->resolved ? "Reopen" : "Resolve", c->id);
                                snprintf(d_a11y, sizeof(d_a11y), "Delete comment #%u", c->id);

                                IG_BOX(&(ig_box_t){
                                    .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                                                .pad = ig_pad_xy_rem(0.70f, 0.58f), .gap = ig_rem(0.32f) },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE,
                                                .border_tok = IG_TOK_NONE, .border_w = 0.0f,
                                                .radius_rem = 0.55f },
                                }) {
                                    IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.35f), .w = ig_pct(100.0f), .wrap = true }) {
                                        IG_BADGE(&(ig_badge_t){
                                            .text = pid,
                                            .tone = c->resolved ? IG_TONE_SUCCESS : IG_TONE_WARNING,
                                        });
                                        IG_TEXT(c->route, &(ig_text_t){
                                            .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true,
                                            .overflow = IG_TEXT_ELLIPSIS,
                                        });
                                    }
                                    if (c->ab_id[0]) {
                                        char ab_tag[160];
                                        snprintf(ab_tag, sizeof(ab_tag), "A/B: %.64s \xC2\xB7 %.56s",
                                                 c->ab_id, c->ab_option_label[0] ? c->ab_option_label : "Option");
                                        IG_BADGE(&(ig_badge_t){ .text = ab_tag, .tone = IG_TONE_ACCENT });
                                    }
                                    IG_TEXT(meta, &(ig_text_t){
                                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true,
                                        .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                                    });
                                    IG_TEXT(c->text, &(ig_text_t){
                                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                                    });
                                    if (c->reply[0]) {
                                        char rep_line[540];
                                        snprintf(rep_line, sizeof(rep_line), "Reply: %.500s", c->reply);
                                        IG_TEXT(rep_line, &(ig_text_t){
                                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
                                        });
                                    }
                                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.30f), .wrap = true, .align_y = IG_CENTER }) {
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
                                        IG_BUTTON(&(ig_btn_t){
                                            .label = "Delete", .a11y_label = d_a11y,
                                            .variant = IG_BTN_GHOST, .tone = IG_TONE_DANGER,
                                            .on_click = wb_on_thread_delete_btn, .ud = cu,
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
    ig_scope_pop(wb->ctx);
    wb_comments_position_drawer(wb);
}

static void wb_comments_set_drawer_open(ig_wb_t *wb, bool open) {
    if (!wb || !wb->ctx) return;
    wb->drawer_open = open;
    if (open) {
        wb_comments_close_composer(wb);
        wb_comments_close_thread(wb);
        wb_comments_rebuild_drawer(wb);
        ig_node_t cur_f = ig_focus_get(wb->ctx);
        if (!ig_node_is_null(cur_f) && !wb_node_is_descendant(wb->ctx, cur_f, wb->drawer_box)) {
            ig_focus_clear(wb->ctx);
        }
    } else {
        if (!ig_scope_is_null(wb->drawer_scope)) {
            ig_scope_dispose(wb->ctx, wb->drawer_scope);
            wb->drawer_scope = IG_SCOPE_NULL;
        }
        if (ig_node_is_alive(wb->ctx, wb->drawer_body)) {
            ig_node_clear_children(wb->ctx, wb->drawer_body);
        }
        if (ig_node_is_alive(wb->ctx, wb->drawer_box)) {
            ig_node_set_display(wb->ctx, wb->drawer_box, IG_DISPLAY_NONE);
        }
        wb->drawer_last_open = false;
    }
    wb_comments_update_pins_badge(wb);
    wb_ab_update_review_pill(wb);
    wb_ab_set_diff_visible(wb, ig_ab_count(wb->ctx) > 0u && !wb->ab_peeking && wb->drawer_tab == 0);
}

static void wb_comments_position_pins(ig_wb_t *wb) {
    if (!wb || !wb->ctx) return;
    ig_rect_t ob = wb_overlay_bounds(wb);
    for (uint32_t i = 0u; i < wb->pin_view_count; i++) {
        wb_pin_view_t *pv = &wb->pin_views[i];
        if (!ig_node_is_alive(wb->ctx, pv->node)) continue;
        const wb_comment_t *c = wb_find_comment(wb, pv->comment_id);
        float px = 0.0f, py = 0.0f;
        bool vis = (c != NULL) && wb_compute_pin_screen_pos(wb, c,
                                                            &pv->anchor_node,
                                                            &pv->anchor_resolved,
                                                            &pv->resolve_gen,
                                                            &px, &py);
        if (!ig_node_is_null(pv->anchor_node)) {
            wb_watch_pin_scroll_ancestors(wb, pv->anchor_node);
        }
        float lx = px - ob.x;
        float ly = py - ob.y;
        if (vis) {
            for (uint32_t j = 0u; j < i; j++) {
                if (wb->pin_views[j].last_vis &&
                    fabsf(wb->pin_views[j].last_x - lx) < 18.0f &&
                    fabsf(wb->pin_views[j].last_y - ly) < 18.0f) {
                    lx += 26.0f;
                }
            }
        }
        if (vis != pv->last_vis ||
            (vis && (fabsf(lx - pv->last_x) > 0.5f || fabsf(ly - pv->last_y) > 0.5f))) {
            ig_layout_in_t li = *ig_node_get_layout(wb->ctx, pv->node);
            li.display = vis ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE;
            li.pos     = IG_POS_ABSOLUTE;
            if (vis) {
                li.inset_x = ig_px(lx);
                li.inset_y = ig_px(ly);
            }
            ig_node_set_layout(wb->ctx, pv->node, &li);
            pv->last_vis = vis;
            pv->last_x   = lx;
            pv->last_y   = ly;
        }
    }
    if (wb->drawer_open) wb_comments_position_drawer(wb);
}

static void wb_comments_rebuild_pins(ig_wb_t *wb) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->pins_layer)) return;
    if (!ig_scope_is_null(wb->pins_scope)) {
        ig_scope_dispose(wb->ctx, wb->pins_scope);
        wb->pins_scope = IG_SCOPE_NULL;
    }
    ig_node_clear_children(wb->ctx, wb->pins_layer);
    wb->pin_view_count     = 0u;
    wb->scroll_watch_count = 0u;
    wb->tree_change_gen++;

    char cur_route[128];
    wb_current_route(wb, cur_route, sizeof(cur_route));
    snprintf(wb->last_route, sizeof(wb->last_route), "%s", cur_route);

    wb->pins_scope = ig_scope_create(wb->ctx, wb->ui_scope);
    ig_scope_push(wb->ctx, wb->pins_scope);

    IG_MOUNT(wb->ctx, wb->pins_layer) {
        for (uint32_t i = 0u; i < wb->comment_count; i++) {
            const wb_comment_t *c = &wb->comments[i];
            if (!wb_routes_equal(c->route, cur_route)) continue;
            if (c->resolved && !wb->show_resolved) continue;
            if (c->ab_id[0]) {
                uint32_t ab_n = ig_ab_count(wb->ctx);
                int32_t  ab_i = ig_ab_active_idx(wb->ctx);
                ig_ab_item_info_t cur_ab;
                if (ab_n == 0u || ab_i < 0 || (uint32_t)ab_i >= ab_n ||
                    !ig_ab_item_info(wb->ctx, (uint32_t)ab_i, &cur_ab)) {
                    continue;
                }
                int32_t vis_opt = wb->ab_peeking ? 0 : cur_ab.selected_idx;
                if (strcmp(c->ab_id, cur_ab.id) != 0 || c->ab_option_idx != vis_opt) {
                    continue;
                }
            }

            wb_comment_cb_ud_t *cu = (wb_comment_cb_ud_t *)ig_scope_alloc(
                wb->ctx, sizeof(wb_comment_cb_ud_t));
            if (cu) { cu->wb = wb; cu->comment_id = c->id; }

            char num_lbl[24], preview[64], albl[128];
            snprintf(num_lbl, sizeof(num_lbl), c->resolved ? "\xE2\x9C\x93%u" : "#%u", c->id);
            wb_sanitize_short(c->text, preview, sizeof(preview), 40u);
            snprintf(albl, sizeof(albl), "Comment #%u: %s", c->id, preview[0] ? preview : "Review pin");

            ig_node_t pin = ig_build_box(wb->ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                            .min_w = ig_rem(2.05f), .min_h = ig_rem(1.85f),
                            .pad = ig_pad_xy_rem(0.38f, 0.15f) },
                .style  = { .bg_tok = c->resolved ? IG_TOK_SURFACE_POPOVER : IG_TOK_WARNING_BG,
                            .border_tok = c->resolved ? IG_TOK_SUCCESS_FG : IG_TOK_SURFACE_BASE,
                            .border_w = 1.5f,
                            .radius_rem = 999.0f,
                            .elev = IG_ELEV_2 },
                .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = albl,
            });
            {
                ig_style_t pst = *ig_node_get_style(wb->ctx, pin);
                pst.cursor = IG_CURSOR_POINTER;
                ig_node_set_style(wb->ctx, pin, &pst);
            }
            ig_node_set_pointer_events(wb->ctx, pin, IG_PE_AUTO);
            ig_a11y_set_states(wb->ctx, pin, IG_A11Y_STATE_FOCUSABLE, true);
            ig_node_on(wb->ctx, pin, IG_EV_CLICK, false, wb_on_pin_click, cu);
            {
                ig_layout_in_t pli = *ig_node_get_layout(wb->ctx, pin);
                pli.display = IG_DISPLAY_NONE;
                pli.pos     = IG_POS_ABSOLUTE;
                ig_node_set_layout(wb->ctx, pin, &pli);
            }
            IG_INTO(pin) {
                ig_node_t ptxt = ig_build_text(wb->ctx, num_lbl, &(ig_text_t){
                    .role = IG_TYPE_SMALL,
                    .fg_tok = c->resolved ? IG_TOK_SUCCESS_FG : IG_TOK_WARNING_ON,
                    .non_selectable = true,
                });
                ig_node_set_pointer_events(wb->ctx, ptxt, IG_PE_NONE);
            }

            if (wb->pin_view_count >= wb->pin_view_cap) {
                uint32_t ncap = wb->pin_view_cap ? (wb->pin_view_cap * 2u) : 16u;
                wb_pin_view_t *npv = (wb_pin_view_t *)realloc(wb->pin_views, (size_t)ncap * sizeof(wb_pin_view_t));
                if (npv) { wb->pin_views = npv; wb->pin_view_cap = ncap; }
            }
            if (wb->pin_view_count < wb->pin_view_cap) {
                wb_pin_view_t *pv = &wb->pin_views[wb->pin_view_count++];
                pv->comment_id      = c->id;
                pv->node            = pin;
                pv->anchor_node     = IG_NODE_NULL;
                pv->anchor_resolved = false;
                pv->resolve_gen     = 0u;
                pv->last_x          = -9999.0f;
                pv->last_y          = -9999.0f;
                pv->last_vis        = false;
            }
        }
    }
    ig_scope_pop(wb->ctx);
    wb_comments_position_pins(wb);
}
