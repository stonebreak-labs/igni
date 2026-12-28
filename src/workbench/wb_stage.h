/* wb_stage.h — Stage & window events, viewport/zoom/inspector sync, reload/route/tick lifecycle */
/* ==================== Stage & Window Event Handlers ==================== */

static void wb_on_stage_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)ctx; (void)node; (void)rect;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb) return;
    wb->in_layout_cb = true;
    wb->tree_change_gen++;
    wb_comments_sync_route(wb, false);
    if (wb->diff_outline_count > 0u) wb_ab_position_diff_outlines(wb);
    wb->in_layout_cb = false;
}

static void wb_on_stage_scroll_cap(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (wb && wb->pin_view_count > 0u) {
        wb_comments_position_pins(wb);
    }
    if (wb && wb->diff_outline_count > 0u) {
        wb_ab_position_diff_outlines(wb);
    }
}

static void wb_on_stage_wheel_bubble(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (wb && wb->comment_count > 0u) {
        wb->pins_need_sync_frames = 2u;
    }
}

static void wb_on_stage_click_cap(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (wb && wb->comment_count > 0u) {
        wb->tree_change_gen++;
        wb->pins_need_sync_frames = 2u;
        wb_schedule_pin_sync(wb, false, true, 0u);
    }
}

static void wb_on_comment_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (wb) wb_set_comment_mode(wb, !wb->comment_mode);
}

static void wb_on_pins_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb) return;
    if (wb->drawer_open && wb->drawer_tab == 1) {
        wb_comments_set_drawer_open(wb, false);
    } else {
        wb->drawer_tab = 1;
        if (!ig_sig_is_null(wb->drawer_tab_sig)) ig_sig_set_i32(wb->ctx, wb->drawer_tab_sig, 1);
        wb_comments_set_drawer_open(wb, true);
    }
}

static void wb_sync_comment_effect(ig_ctx_t *ctx, void *ud) {
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!ctx || !wb) return;
    (void)ig_sig_get_bool(ctx, wb->comment_mode_sig);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    wb_sync_comment_btn_visual(ctx, wb);
}

static void wb_on_ptr_move_cap(ig_ev_t *ev, void *ud) {
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb || !wb->comment_mode) return;
    wb_update_comment_hover(wb, ev->target);
}

static void wb_on_ptr_down_cap(ig_ev_t *ev, void *ud) {
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb || ev->button != 0u) return;

    if (wb->composer_open &&
        !wb_node_is_descendant(ev->ctx, ev->target, wb->composer_box) &&
        !wb_node_is_descendant(ev->ctx, ev->target, wb->toolbar_node)) {
        wb_comments_close_composer(wb);
        wb_hide_comment_hover(wb);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }
    if (wb->active_thread_id != 0u &&
        !wb_node_is_descendant(ev->ctx, ev->target, wb->thread_box) &&
        !wb_node_is_descendant(ev->ctx, ev->target, wb->pins_layer)) {
        wb_comments_close_thread(wb);
    }
    if (wb->drawer_open &&
        !(wb->drawer_tab == 0 && ig_ab_count(wb->ctx) > 0u) &&
        !wb_node_is_descendant(ev->ctx, ev->target, wb->drawer_box) &&
        !wb_node_is_descendant(ev->ctx, ev->target, wb->pins_btn) &&
        !wb_node_is_descendant(ev->ctx, ev->target, wb->review_btn) &&
        !wb_node_is_descendant(ev->ctx, ev->target, wb->shaders_btn)) {
        wb_comments_set_drawer_open(wb, false);
    }

    if (!wb->comment_mode) return;
    if (wb_comment_pointer_intercept(ev->ctx, ev->target, NULL, wb)) {
        wb_comments_open_composer(wb, ev->target, ev->x, ev->y);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void wb_on_ptr_up_cap(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (wb && wb->ab_peeking) wb_ab_end_peek(wb);
}

static void wb_on_ptr_leave(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (wb && wb->comment_mode && !wb->composer_open) wb_hide_comment_hover(wb);
}

static void wb_on_win_click_bubble(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb || wb->comment_count == 0u) return;
    wb->tree_change_gen++;
    wb->pins_need_sync_frames = 2u;
    wb_comments_sync_route(wb, false);
    wb_schedule_pin_sync(wb, false, true, 0u);
}

static void wb_on_win_nav_bubble(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb || wb->comment_count == 0u) return;
    wb->tree_change_gen++;
    wb->pins_need_sync_frames = 2u;
    wb_comments_sync_route(wb, false);
    wb_schedule_pin_sync(wb, false, true, 0u);
}

static void wb_on_reload_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (wb && wb->cfg.ops.on_reload_request) {
        (void)wb->cfg.ops.on_reload_request(wb->cfg.ud);
    }
}

static void wb_on_theme_btn(ig_ev_t *ev, void *ud) {
    (void)ud;
    ig_theme_toggle(ev->ctx);
}

static void wb_sync_insp_visual(ig_ctx_t *ctx, ig_wb_t *wb) {
    if (!ctx || !wb || !ig_node_is_alive(ctx, wb->insp_btn)) return;
    bool on = wb->inspector && ig_inspector_is_enabled(wb->inspector);
    ig_sig_set_str(ctx, wb->insp_label_sig, on ? "Inspecting" : "Inspector");
    ig_a11y_set_states(ctx, wb->insp_btn, IG_A11Y_STATE_PRESSED, on);
    ig_a11y_set_label(ctx, wb->insp_btn,
                      on ? "Inspecting \xE2\x80\x94 click or press Escape to exit Inspector" : "Inspector");

    const ig_style_t *cur_bst = ig_node_get_style(ctx, wb->insp_btn);
    if (!cur_bst) return;
    ig_style_t bst = *cur_bst;
    bst.bg_kind    = IG_BG_SOLID;
    bst.bg_tok     = on ? IG_TOK_ACCENT : IG_TOK_SURFACE_ELEVATED;
    bst.border_tok = IG_TOK_NONE;
    bst.border_w   = 0.0f;
    ig_node_set_style(ctx, wb->insp_btn, &bst);

    ig_color_tok_t fg = on ? IG_TOK_ACCENT_ON : IG_TOK_FG_PRIMARY;
    for (ig_node_t ch = ig_node_first_child(ctx, wb->insp_btn);
         !ig_node_is_null(ch);
         ch = ig_node_next_sibling(ctx, ch)) {
        ig_node_set_fg_tok(ctx, ch, fg);
    }
}

static void wb_on_insp_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (wb && wb->inspector) ig_inspector_toggle(wb->inspector);
}

static void wb_sync_insp_effect(ig_ctx_t *ctx, void *ud) {
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!ctx || !wb || !wb->inspector) return;
    bool on = ig_sig_get_bool(ctx, ig_inspector_enabled_signal(wb->inspector));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    if (on && wb->comment_mode) {
        wb_set_comment_mode(wb, false);
    }
    wb_sync_insp_visual(ctx, wb);
}

static void wb_apply_stage_zoom(ig_wb_t *wb, float z) {
    if (!wb || !wb->ctx) return;
    if (z < 0.75f) z = 1.0f;
    if (z > 2.0f)  z = 2.0f;
    wb->stage_zoom = z;

    if (wb->cfg.embedded) {
        if (ig_node_is_alive(wb->ctx, wb->stage_content)) {
            ig_layout_in_t cli = *ig_node_get_layout(wb->ctx, wb->stage_content);
            cli.width  = ig_pct(100.0f / z);
            cli.height = ig_pct(100.0f / z);
            ig_node_set_layout(wb->ctx, wb->stage_content, &cli);

            ig_affine2d_t tf = ig_affine_identity();
            tf.sx = z;
            tf.sy = z;
            tf.ox = 0.0f;
            tf.oy = 0.0f;
            ig_node_set_transform(wb->ctx, wb->stage_content, tf);
        }
        if (wb->comment_count > 0u) {
            wb->tree_change_gen++;
            wb->pins_need_sync_frames = 2u;
            wb_schedule_pin_sync(wb, false, true, 0u);
        }
        if (ig_ab_count(wb->ctx) > 0u) {
            wb->ab_base_valid = false;
            wb_ab_schedule_sync(wb, true, false, wb->drawer_open && wb->drawer_tab == 0);
        }
    } else {
        wb->syncing_zoom = true;
        ig_theme_set_zoom(wb->ctx, z);
        wb->syncing_zoom = false;
    }

    if (wb->cfg.ops.on_stage_zoom_changed) {
        wb->cfg.ops.on_stage_zoom_changed(wb, z, wb->cfg.ud);
    }
}

static void wb_on_zoom_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    (void)ctx;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb || idx < 0 || idx > 2) return;
    static const float k_zooms[3] = { 1.0f, 1.25f, 1.50f };
    wb_apply_stage_zoom(wb, k_zooms[idx]);
}

static void wb_sync_viewport_effect(ig_ctx_t *ctx, void *ud) {
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb || !ctx) return;
    int32_t bp = ig_sig_get_i32(ctx, wb->bp_sig);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    if (bp < 0 || bp > 4) bp = 0;

    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float rem_px = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 15.0f;

    if (!wb->cfg.embedded) {
        const ig_theme_t *th = ig_ctx_theme(ctx);
        if (th && !wb->syncing_zoom) {
            int32_t zi = 0;
            if (th->zoom >= 1.38f)      zi = 2;
            else if (th->zoom >= 1.12f) zi = 1;
            else                        zi = 0;
            wb->stage_zoom = th->zoom;
            if (ig_sig_get_i32(ctx, wb->zoom_sig) != zi) {
                wb->syncing_zoom = true;
                ig_sig_set_i32(ctx, wb->zoom_sig, zi);
                wb->syncing_zoom = false;
            }
        }
    }

    static const float k_bp_rem[5] = { 0.0f, 22.0f, 31.0f, 45.0f, 60.0f };

    if (ig_node_is_alive(ctx, wb->stage_wrap)) {
        ig_layout_in_t wli = *ig_node_get_layout(ctx, wb->stage_wrap);
        wli.pad = (bp > 0) ? ig_pad_xy_rem(0.75f, 0.75f) : ig_pad_rem(0.0f);
        ig_node_set_layout(ctx, wb->stage_wrap, &wli);
    }

    if (ig_node_is_alive(ctx, wb->stage_node)) {
        ig_layout_in_t sli = *ig_node_get_layout(ctx, wb->stage_node);
        sli.dir           = IG_DIR_COL;
        sli.width         = ig_pct(100.0f);
        sli.max_w         = (bp > 0) ? ig_rem(k_bp_rem[bp]) : ig_auto();
        sli.height        = ig_grow(1.0f);
        sli.flex_grow     = 1.0f;
        sli.clip_overflow = true;
        ig_node_set_layout(ctx, wb->stage_node, &sli);
        ig_node_set_bp_scope_width(ctx, wb->stage_node, (bp > 0) ? (k_bp_rem[bp] * rem_px) : 0.0f);

        ig_style_t sst = *ig_node_get_style(ctx, wb->stage_node);
        sst.bg_kind = IG_BG_SOLID;
        sst.bg_tok  = IG_TOK_SURFACE_BASE;
        if (bp > 0) {
            sst.border_w   = 1.0f;
            sst.border_tok = IG_TOK_BORDER_SUBTLE;
            sst.inner_rim  = 0.12f;
            sst.elev       = IG_ELEV_1;
            sst.radius     = ig_radii_all(rem_px * 0.55f);
        } else {
            sst.border_w   = 0.0f;
            sst.border_tok = IG_TOK_NONE;
            sst.inner_rim  = 0.0f;
            sst.elev       = IG_ELEV_0;
            sst.radius     = ig_radii_all(0.0f);
        }
        ig_node_set_style(ctx, wb->stage_node, &sst);
    }
    if (wb->comment_count > 0u) {
        wb->tree_change_gen++;
        wb->pins_need_sync_frames = 2u;
        wb_schedule_pin_sync(wb, false, true, 0u);
    }
    if (ig_ab_count(ctx) > 0u) {
        wb->ab_base_valid = false;
        wb_ab_schedule_sync(wb, true, false, wb->drawer_open && wb->drawer_tab == 0);
    }
}

static void wb_on_key_cap(ig_ev_t *ev, void *ud) {
    ig_wb_t *wb = (ig_wb_t *)ud;
    uint32_t ch = (ev->key >= IG_KEY_CHAR) ? (ev->key - IG_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';
    if ((ev->mods & IG_MOD_CTRL) != 0u && (ev->mods & IG_MOD_SHIFT) != 0u && ch == 'c') {
        wb_set_comment_mode(wb, !wb->comment_mode);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }
    if (!ig_focus_is_text_input(ev->ctx)) {
        if ((ev->mods & IG_MOD_CTRL) != 0u && (ev->mods & IG_MOD_SHIFT) != 0u && ch == 'a') {
            if (ig_ab_count(ev->ctx) > 0u) {
                wb_ab_toggle_review_sidebar(wb);
                ev->stop_propagation = true;
                ev->prevent_default  = true;
                return;
            }
        }
        if ((ev->mods & IG_MOD_ALT) != 0u && (ev->mods & (IG_MOD_CTRL | IG_MOD_SUPER)) == 0u &&
            ig_ab_count(ev->ctx) > 0u) {
            if (ch >= '1' && ch <= '6') {
                int32_t opt = (int32_t)(ch - '1');
                int32_t ai  = ig_ab_active_idx(ev->ctx);
                ig_ab_item_info_t info;
                if (ai >= 0 && ig_ab_item_info(ev->ctx, (uint32_t)ai, &info) && (uint32_t)opt < info.option_count) {
                    if (wb->ab_peeking) wb_ab_end_peek(wb);
                    (void)ig_ab_set_option(ev->ctx, (uint32_t)ai, opt);
                    (void)wb_ab_save(wb);
                    wb_ab_update_review_pill(wb);
                    wb_notify_ab_changed(wb, (uint32_t)ai);
                    wb_ab_schedule_sync(wb, true, false, true);
                    ev->stop_propagation = true;
                    ev->prevent_default  = true;
                    return;
                }
            } else if (ch == '[') {
                wb_ab_on_prev_btn(ev, wb);
                ev->stop_propagation = true;
                ev->prevent_default  = true;
                return;
            } else if (ch == ']') {
                wb_ab_on_next_btn(ev, wb);
                ev->stop_propagation = true;
                ev->prevent_default  = true;
                return;
            }
        }
    }
    if (ev->key == IG_KEY_ESCAPE) {
        if (wb->composer_open) {
            wb_comments_close_composer(wb);
            wb_hide_comment_hover(wb);
            ev->stop_propagation = true;
            ev->prevent_default  = true;
            return;
        }
        if (wb->active_thread_id != 0u) {
            wb_comments_close_thread(wb);
            ev->stop_propagation = true;
            ev->prevent_default  = true;
            return;
        }
        if (wb->drawer_open) {
            wb_comments_set_drawer_open(wb, false);
            ev->stop_propagation = true;
            ev->prevent_default  = true;
            return;
        }
        if (wb->comment_mode) {
            wb_set_comment_mode(wb, false);
            ev->stop_propagation = true;
            ev->prevent_default  = true;
            return;
        }
    }
    if (!wb->cfg.embedded && (ev->mods & IG_MOD_CTRL) != 0u && (ev->mods & IG_MOD_SHIFT) == 0u && ch == 'r') {
        if (wb->cfg.ops.on_reload_request) {
            (void)wb->cfg.ops.on_reload_request(wb->cfg.ud);
        }
        ev->prevent_default = true;
        return;
    }
    if (wb && wb->comment_count > 0u) {
        wb->tree_change_gen++;
        wb->pins_need_sync_frames = 2u;
        wb_schedule_pin_sync(wb, false, true, 0u);
    }
}

static void wb_compact_toolbar_btn(ig_ctx_t *ctx, ig_node_t btn, ig_color_tok_t fg_tok) {
    if (!ctx || !ig_node_is_alive(ctx, btn)) return;
    ig_layout_in_t li = *ig_node_get_layout(ctx, btn);
    li.gap_x = ig_rem(0.30f);
    li.pad   = ig_pad_xy_rem(0.52f, 0.16f);
    li.min_w = ig_rem(2.02f); /* >= 24.2px at 12px font (WCAG 2.5.8) */
    li.min_h = ig_rem(2.02f);
    ig_node_set_layout(ctx, btn, &li);
    for (ig_node_t ch = ig_node_first_child(ctx, btn);
         !ig_node_is_null(ch);
         ch = ig_node_next_sibling(ctx, ch)) {
        ig_node_kind_t k = ig_node_kind(ctx, ch);
        if (k == IG_NODE_TEXT) {
            ig_node_set_text_style(ctx, ch, IG_TYPE_SMALL, fg_tok,
                                   ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), true);
        } else if (k == IG_NODE_VECTOR) {
            ig_layout_in_t vli = *ig_node_get_layout(ctx, ch);
            vli.width  = ig_rem(0.88f);
            vli.height = ig_rem(0.88f);
            ig_node_set_layout(ctx, ch, &vli);
        }
    }
}

static void wb_compact_toolbar_seg(ig_ctx_t *ctx, ig_node_t seg) {
    if (!ctx || !ig_node_is_alive(ctx, seg)) return;
    ig_layout_in_t sli = *ig_node_get_layout(ctx, seg);
    sli.pad   = ig_pad_rem(0.12f);
    sli.gap_x = ig_rem(0.10f);
    ig_node_set_layout(ctx, seg, &sli);
    for (ig_node_t ch = ig_node_first_child(ctx, seg);
         !ig_node_is_null(ch);
         ch = ig_node_next_sibling(ctx, ch)) {
        ig_layout_in_t bli = *ig_node_get_layout(ctx, ch);
        bli.pad   = ig_pad_xy_rem(0.50f, 0.14f);
        bli.min_w = ig_rem(2.02f); /* >= 24.2px at 12px font (WCAG 2.5.8) */
        bli.min_h = ig_rem(2.02f);
        ig_node_set_layout(ctx, ch, &bli);
    }
}


ig_node_t ig_wb_stage_root(const ig_wb_t *wb) {
    return wb ? wb->stage_content : IG_NODE_NULL;
}

ig_node_t ig_wb_stage_frame(const ig_wb_t *wb) {
    return wb ? wb->stage_node : IG_NODE_NULL;
}

void ig_wb_begin_guest_reload(ig_wb_t *wb, bool *out_was_shader_isolated,
                              char *out_prev_shader_name, size_t name_cap) {
    if (out_was_shader_isolated) *out_was_shader_isolated = false;
    if (out_prev_shader_name && name_cap > 0u) out_prev_shader_name[0] = '\0';
    if (!wb || !wb->ctx) return;
    if (wb->sh_isolated) {
        if (out_was_shader_isolated) *out_was_shader_isolated = true;
        if (out_prev_shader_name && name_cap > 0u) {
            snprintf(out_prev_shader_name, name_cap, "%s", wb->sh_isolated_name);
        }
        wb_shader_set_isolated(wb, -1);
    }
}

void ig_wb_finish_shader_restore(ig_wb_t *wb, bool was_isolated, const char *prev_shader_name) {
    if (!wb || !wb->ctx) return;
    wb_shaders_update_pill(wb);
    if (was_isolated && prev_shader_name && prev_shader_name[0]) {
        int32_t sidx = wb_shader_resolve_token(wb->ctx, prev_shader_name);
        if (sidx >= 0) wb_shader_set_isolated(wb, sidx);
    }
    if (wb->drawer_open && wb->drawer_tab == 2) {
        wb_comments_rebuild_drawer(wb);
    }
}

void ig_wb_notify_guest_reloaded(ig_wb_t *wb, uint32_t reload_gen, double reload_ms,
                                 const char *title_or_null, bool is_reload) {
    if (!wb || !wb->ctx) return;
    wb->reload_gen = reload_gen;

    if (wb->ab_peeking) wb->ab_peeking = false;
    wb->ab_base_valid = false;
    uint32_t ab_n = ig_ab_count(wb->ctx);
    ig_ab_item_info_t ab_first;
    bool ab_deck_changed = (ab_n > 0u && ig_ab_item_info(wb->ctx, 0u, &ab_first) &&
                            strcmp(wb->ab_last_first_id, ab_first.id) != 0);
    if (ab_n > 0u && !wb->ab_saved_applied) {
        wb_ab_apply_saved(wb);
    }
    wb_ab_update_review_pill(wb);
    if (ab_n > 0u && (!wb->ab_auto_opened || ab_deck_changed)) {
        wb->ab_auto_opened = true;
        if (ab_deck_changed) snprintf(wb->ab_last_first_id, sizeof(wb->ab_last_first_id), "%s", ab_first.id);
        int32_t ai = ig_ab_active_idx(wb->ctx);
        uint32_t target_idx = (ai >= 0 && (uint32_t)ai < ab_n) ? (uint32_t)ai : 0u;
        wb_ab_jump_to(wb, target_idx, -1, true);
    } else if (ab_n > 0u) {
        wb_ab_schedule_sync(wb, true, false, wb->drawer_open && wb->drawer_tab == 0);
    } else {
        wb->ab_auto_opened = false;
        wb->ab_last_first_id[0] = '\0';
        if (wb->drawer_open && wb->drawer_tab == 0) {
            wb->drawer_tab = 1;
            wb_comments_rebuild_drawer(wb);
        }
        wb_ab_set_diff_visible(wb, false);
    }

    if (wb->inspector && ig_inspector_is_enabled(wb->inspector)) {
        ig_node_t pin = ig_inspector_pinned(wb->inspector);
        if (!ig_node_is_null(pin) && !ig_node_is_alive(wb->ctx, pin)) {
            ig_inspector_pin(wb->inspector, IG_NODE_NULL);
        }
    }

    if (is_reload && !ig_node_is_null(wb->comment_overlay)) {
        wb->tree_change_gen++;
        wb->pins_need_sync_frames = 2u;
        wb_comments_rebuild_pins(wb);
        wb_schedule_pin_sync(wb, true, true, 0u);
    }

    wb_shaders_update_pill(wb);
    if (wb->drawer_open && wb->drawer_tab == 2) {
        wb_comments_rebuild_drawer(wb);
    }

    char buf[256];
    const char *title = (title_or_null && title_or_null[0]) ? title_or_null : "Workbench";
    snprintf(buf, sizeof(buf), "%.120s  |  Gen #%u (%.2f ms)", title, reload_gen, reload_ms);
    ig_wb_set_status(wb, buf, NULL);
}

void ig_wb_set_status(ig_wb_t *wb, const char *status_text, const char *err_text_or_null) {
    if (!wb || !wb->ctx) return;
    if (status_text && !ig_sig_is_null(wb->status_sig)) {
        ig_sig_set_str(wb->ctx, wb->status_sig, status_text);
    }
    bool has_err = (err_text_or_null && err_text_or_null[0] != '\0');
    if (!ig_sig_is_null(wb->has_err_sig)) {
        ig_sig_set_bool(wb->ctx, wb->has_err_sig, has_err);
    }
    if (!ig_sig_is_null(wb->err_txt_sig)) {
        ig_sig_set_str(wb->ctx, wb->err_txt_sig, has_err ? err_text_or_null : "");
    }
}

void ig_wb_sync_from_host(ig_wb_t *wb) {
    if (!wb || !wb->ctx) return;
    if (wb->comment_count > 0u) {
        wb->pins_need_sync_frames = 2u;
        wb_schedule_pin_sync(wb, true, true, 0u);
    }
    wb_comments_sync_route(wb, true);
    wb_comments_update_pins_badge(wb);
    wb_ab_update_review_pill(wb);
    wb_shaders_update_pill(wb);
    wb_ab_set_diff_visible(wb, ig_ab_count(wb->ctx) > 0u && !wb->ab_peeking && wb->drawer_tab == 0);
}

void ig_wb_notify_route(ig_wb_t *wb, const char *route_hash) {
    if (!wb || !wb->ctx) return;
    if (route_hash) wb_normalize_route(route_hash, wb->last_route, sizeof(wb->last_route));
    wb->tree_change_gen++;
    wb->pins_need_sync_frames = 2u;
    if (!wb->in_layout_cb && !ig_win_is_null(wb->win)) {
        ig_frame_begin(wb->ctx);
        ig_layout_solve(wb->ctx, wb->win);
        ig_frame_end(wb->ctx);
    }
    wb_comments_sync_route(wb, true);
    wb_schedule_pin_sync(wb, true, true, 0u);
    if (ig_ab_count(wb->ctx) > 0u) {
        wb->ab_base_valid = false;
        wb_ab_schedule_sync(wb, true, false, wb->drawer_open && wb->drawer_tab == 0);
    }
    if (!wb->cfg.shader_only_mode && wb_visible_shader_count(wb) != wb->shaders_last_count) {
        wb_shaders_update_pill(wb);
        if (wb->drawer_open && wb->drawer_tab == 2) wb_comments_rebuild_drawer(wb);
    }
}

bool ig_wb_tick(ig_wb_t *wb, float dt_sec) {
    if (!wb || !wb->ctx) return false;
    bool wants = false;
    {
        ig_perf_stats_t ps = ig_ctx_perf_stats(wb->ctx);
        if (ps.effect_cycle_trips != wb->perf_last_cycles) {
            wb->perf_last_cycles = ps.effect_cycle_trips;
            if (!ig_node_is_null(wb->perf_badge) && ig_node_is_alive(wb->ctx, wb->perf_badge)) {
                if (ps.effect_cycle_trips > 0u) {
                    char pmsg[48];
                    snprintf(pmsg, sizeof(pmsg), "PERF: %u cycle%s",
                             ps.effect_cycle_trips, ps.effect_cycle_trips == 1u ? "" : "s");
                    ig_sig_set_str(wb->ctx, wb->perf_warn_sig, pmsg);
                    ig_node_set_display(wb->ctx, wb->perf_badge, IG_DISPLAY_FLEX);
                } else {
                    ig_node_set_display(wb->ctx, wb->perf_badge, IG_DISPLAY_NONE);
                }
            }
        }
    }
    if (!wb->cfg.shader_only_mode) {
        uint32_t sh_n = wb_visible_shader_count(wb);
        if (sh_n != wb->shaders_last_count) {
            wb_shaders_update_pill(wb);
            if (wb->drawer_open && wb->drawer_tab == 2) wb_comments_rebuild_drawer(wb);
        }
        uint32_t total_sh = ig_shader_count(wb->ctx);
        if (sh_n > 0u && dt_sec > 0.00001f && dt_sec < 0.25f) {
            uint32_t us = (uint32_t)(dt_sec * 1e6f + 0.5f);
            for (uint32_t si = 0u; si < total_sh; si++) {
                ig_shader_info_t sinfo;
                if (ig_shader_get_info(wb->ctx, si, &sinfo) && sinfo.node_count > 0u) {
                    ig_shader_set_frame_time_us(wb->ctx, sinfo.handle, us);
                }
            }
        }
    }
    if (wb->diff_outline_count > 0u) {
        wb_ab_position_diff_outlines(wb);
    }
    if (wb->comment_count > 0u) {
        char cur[128];
        wb_current_route(wb, cur, sizeof(cur));
        bool route_changed = (strcmp(cur, wb->last_route) != 0);
        if (route_changed || wb->pins_need_sync_frames > 0u) {
            if (wb->pins_need_sync_frames > 0u) wb->pins_need_sync_frames--;
            wb->tree_change_gen++;
            if (!wb->in_layout_cb && !ig_win_is_null(wb->win)) {
                ig_layout_solve(wb->ctx, wb->win);
            }
            wb_comments_sync_route(wb, route_changed);
            if (wb->pins_need_sync_frames > 0u) wants = true;
        } else if (wb->pin_view_count > 0u) {
            wb_comments_position_pins(wb);
        }
    }
    return wants;
}

