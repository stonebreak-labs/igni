/* wb_api.h — Public ig_wb_* controller getters, setters, and JSON exporters */
/* ==================== Public Controller API ==================== */

static void wb_settle_now(ig_wb_t *wb) {
    if (!wb || !wb->ctx || ig_win_is_null(wb->win)) return;
    for (int i = 0; i < 2; i++) {
        ig_frame_begin(wb->ctx);
        ig_layout_solve(wb->ctx, wb->win);
        ig_frame_end(wb->ctx);
    }
}

void ig_wb_set_breakpoint(ig_wb_t *wb, ig_wb_bp_t bp) {
    if (!wb || !wb->ctx || ig_sig_is_null(wb->bp_sig)) return;
    int32_t v = (int32_t)bp;
    if (v < 0) v = 0;
    if (v > 4) v = 4;
    ig_sig_set_i32(wb->ctx, wb->bp_sig, v);
}

ig_wb_bp_t ig_wb_get_breakpoint(const ig_wb_t *wb) {
    if (!wb || !wb->ctx || ig_sig_is_null(wb->bp_sig)) return IG_WB_BP_FULL;
    int32_t v = ig_sig_get_i32(wb->ctx, wb->bp_sig);
    if (v < 0 || v > 4) v = 0;
    return (ig_wb_bp_t)v;
}

void ig_wb_set_zoom(ig_wb_t *wb, float zoom) {
    if (!wb || !wb->ctx) return;
    int32_t zi = 0;
    if (zoom >= 1.38f)      zi = 2;
    else if (zoom >= 1.12f) zi = 1;
    else                    zi = 0;
    if (!ig_sig_is_null(wb->zoom_sig)) {
        wb->syncing_zoom = true;
        ig_sig_set_i32(wb->ctx, wb->zoom_sig, zi);
        wb->syncing_zoom = false;
    }
    wb_apply_stage_zoom(wb, zoom);
}

float ig_wb_get_zoom(const ig_wb_t *wb) {
    if (!wb) return 1.0f;
    if (!wb->cfg.embedded && wb->ctx) {
        const ig_theme_t *th = ig_ctx_theme(wb->ctx);
        if (th && th->zoom > 0.1f) return th->zoom;
    }
    return wb->stage_zoom > 0.1f ? wb->stage_zoom : 1.0f;
}

void ig_wb_set_dark(ig_wb_t *wb, bool is_dark) {
    if (!wb || !wb->ctx) return;
    ig_theme_set_dark(wb->ctx, is_dark);
}

bool ig_wb_get_dark(const ig_wb_t *wb) {
    if (!wb || !wb->ctx) return true;
    const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
    return tok ? tok->is_dark : true;
}

void ig_wb_set_inspector_open(ig_wb_t *wb, bool open) {
    if (!wb || !wb->inspector) return;
    ig_inspector_set_enabled(wb->inspector, open);
}

bool ig_wb_is_inspector_open(const ig_wb_t *wb) {
    return (wb && wb->inspector) ? ig_inspector_is_enabled(wb->inspector) : false;
}

void ig_wb_set_sidebar_tab(ig_wb_t *wb, ig_wb_sidebar_tab_t tab) {
    if (!wb || !wb->ctx) return;
    if (tab == IG_WB_TAB_NONE) {
        wb_comments_set_drawer_open(wb, false);
        return;
    }
    if (tab == IG_WB_TAB_INSPECTOR) {
        wb_comments_set_drawer_open(wb, false);
        ig_wb_set_inspector_open(wb, true);
        return;
    }
    if (wb->inspector && ig_inspector_is_enabled(wb->inspector)) {
        ig_inspector_set_enabled(wb->inspector, false);
    }
    if (tab == IG_WB_TAB_REVIEW) {
        wb->drawer_tab = 0;
        wb_comments_set_drawer_open(wb, true);
        wb_ab_schedule_sync(wb, true, false, true);
    } else if (tab == IG_WB_TAB_SHADERS) {
        wb->drawer_tab = 2;
        wb_comments_set_drawer_open(wb, true);
    } else {
        wb->drawer_tab = 1;
        wb_comments_set_drawer_open(wb, true);
    }
}

ig_wb_sidebar_tab_t ig_wb_get_sidebar_tab(const ig_wb_t *wb) {
    if (!wb) return IG_WB_TAB_NONE;
    if (ig_wb_is_inspector_open(wb)) return IG_WB_TAB_INSPECTOR;
    if (!wb->drawer_open) return IG_WB_TAB_NONE;
    if (wb->drawer_tab == 0) return IG_WB_TAB_REVIEW;
    if (wb->drawer_tab == 2) return IG_WB_TAB_SHADERS;
    return IG_WB_TAB_COMMENTS;
}

void ig_wb_set_comment_mode(ig_wb_t *wb, bool enabled) {
    wb_set_comment_mode(wb, enabled);
}

bool ig_wb_is_comment_mode(const ig_wb_t *wb) {
    return wb ? wb->comment_mode : false;
}

uint32_t ig_wb_add_comment_at_screen(ig_wb_t *wb, float screen_x, float screen_y, const char *text) {
    if (!wb || !wb->ctx || !text || !text[0]) return 0u;
    wb_settle_now(wb);
    bool had_ovl = ig_node_is_alive(wb->ctx, wb->comment_overlay);
    if (had_ovl) ig_node_set_display(wb->ctx, wb->comment_overlay, IG_DISPLAY_NONE);
    ig_node_t hit = ig_hit_test(wb->ctx, wb->win, screen_x, screen_y, NULL);
    if (had_ovl) ig_node_set_display(wb->ctx, wb->comment_overlay, IG_DISPLAY_FLEX);

    wb_comment_t meta;
    wb_capture_target_meta(wb, hit, screen_x, screen_y, &meta);
    wb_comment_t *added = wb_create_comment_from_meta(wb, &meta, text);
    wb_settle_now(wb);
    return added ? added->id : 0u;
}

uint32_t ig_wb_add_comment(ig_wb_t *wb, const char *target_label_or_null,
                           float stage_x, float stage_y, const char *text) {
    if (!wb || !wb->ctx || !text || !text[0]) return 0u;
    wb_settle_now(wb);

    ig_rect_t sr = ig_node_rect(wb->ctx, wb->stage_node);
    ig_node_t target = IG_NODE_NULL;
    float click_x = sr.x + stage_x;
    float click_y = sr.y + stage_y;

    if (target_label_or_null && target_label_or_null[0]) {
        int best_score = 0;
        ig_node_t walk_root = ig_node_is_alive(wb->ctx, wb->stage_content) ? wb->stage_content : wb->stage_node;
        wb_ab_find_scroll_walk(wb->ctx, walk_root, 0, target_label_or_null, &target, &best_score);
        if (!ig_node_is_null(target)) {
            ig_rect_t nr = wb_stage_to_screen_rect(wb, ig_node_rect(wb->ctx, target));
            click_x = nr.x + nr.w * 0.5f;
            click_y = nr.y + nr.h * 0.5f;
        }
    } else if (stage_x >= 0.0f && stage_y >= 0.0f) {
        bool had_ovl = ig_node_is_alive(wb->ctx, wb->comment_overlay);
        if (had_ovl) ig_node_set_display(wb->ctx, wb->comment_overlay, IG_DISPLAY_NONE);
        target = ig_hit_test(wb->ctx, wb->win, click_x, click_y, NULL);
        if (had_ovl) ig_node_set_display(wb->ctx, wb->comment_overlay, IG_DISPLAY_FLEX);
    }

    wb_comment_t meta;
    wb_capture_target_meta(wb, target, click_x, click_y, &meta);
    if (ig_node_is_null(target) && target_label_or_null && target_label_or_null[0]) {
        wb_sanitize_short(target_label_or_null, meta.target_label, sizeof(meta.target_label), 96u);
    }
    wb_comment_t *added = wb_create_comment_from_meta(wb, &meta, text);
    wb_settle_now(wb);
    return added ? added->id : 0u;
}

bool ig_wb_resolve_comment(ig_wb_t *wb, uint32_t id, const char *reply_or_null) {
    if (!wb_comment_toggle_resolve_by_id(wb, id, true, reply_or_null)) return false;
    wb_settle_now(wb);
    return true;
}

bool ig_wb_reopen_comment(ig_wb_t *wb, uint32_t id) {
    if (!wb_comment_toggle_resolve_by_id(wb, id, false, NULL)) return false;
    wb_settle_now(wb);
    return true;
}

bool ig_wb_reply_comment(ig_wb_t *wb, uint32_t id, const char *reply) {
    if (!wb || !reply) return false;
    wb_comment_t *c = wb_find_comment(wb, id);
    if (!c) return false;
    snprintf(c->reply, sizeof(c->reply), "%s", reply);
    (void)wb_comments_save(wb);
    if (wb->active_thread_id == id) wb_comments_open_thread(wb, id);
    if (wb->drawer_open) wb_comments_rebuild_drawer(wb);
    wb_notify_comments_changed(wb);
    wb_settle_now(wb);
    return true;
}

bool ig_wb_delete_comment(ig_wb_t *wb, uint32_t id) {
    if (!wb_comment_delete_by_id(wb, id)) return false;
    wb_settle_now(wb);
    return true;
}

void ig_wb_clear_comments(ig_wb_t *wb) {
    if (!wb) return;
    wb->comment_count = 0u;
    wb_comments_close_thread(wb);
    (void)wb_comments_save(wb);
    wb_comments_rebuild_pins(wb);
    wb_comments_update_pins_badge(wb);
    if (wb->drawer_open) wb_comments_rebuild_drawer(wb);
    wb_notify_comments_changed(wb);
    wb_settle_now(wb);
}

uint32_t ig_wb_comment_count(const ig_wb_t *wb) {
    return wb ? wb->comment_count : 0u;
}

uint32_t ig_wb_comment_open_count(const ig_wb_t *wb) {
    if (!wb) return 0u;
    uint32_t n = 0u;
    for (uint32_t i = 0u; i < wb->comment_count; i++) {
        if (!wb->comments[i].resolved) n++;
    }
    return n;
}

bool ig_wb_get_comment_summary(const ig_wb_t *wb, uint32_t index, ig_wb_comment_summary_t *out) {
    if (!wb || !out || index >= wb->comment_count) return false;
    const wb_comment_t *c = &wb->comments[index];
    memset(out, 0, sizeof(*out));
    out->id            = c->id;
    out->resolved      = c->resolved;
    out->stage_x       = c->stage_x;
    out->stage_y       = c->stage_y;
    out->ab_option_idx = c->ab_option_idx;
    snprintf(out->route,           sizeof(out->route),           "%s", c->route);
    snprintf(out->target_kind,     sizeof(out->target_kind),     "%s", c->target_kind);
    snprintf(out->target_role,     sizeof(out->target_role),     "%s", c->target_role);
    snprintf(out->target_label,    sizeof(out->target_label),    "%s", c->target_label);
    snprintf(out->text,            sizeof(out->text),            "%s", c->text);
    snprintf(out->reply,           sizeof(out->reply),           "%s", c->reply);
    snprintf(out->ab_id,           sizeof(out->ab_id),           "%s", c->ab_id);
    snprintf(out->ab_option_label, sizeof(out->ab_option_label), "%s", c->ab_option_label);
    snprintf(out->shader_name,     sizeof(out->shader_name),     "%s", c->shader_name);
    return true;
}

bool ig_wb_comments_to_json(ig_wb_t *wb, bool only_open, ig_str_buf_t *out) {
    if (!wb || !out) return false;
    wb->tree_change_gen++;
    wb_comments_sync_route(wb, false);
    char cur_r[128];
    wb_current_route(wb, cur_r, sizeof(cur_r));
    uint32_t open_n = ig_wb_comment_open_count(wb);
    uint32_t emit_n = only_open ? open_n : wb->comment_count;

    char head[160];
    snprintf(head, sizeof(head),
             "{\"ok\":true,\"count\":%u,\"open_count\":%u,\"route\":",
             emit_n, open_n);
    ig_str_buf_set_cstr(out, head);
    wb_json_escape(out, cur_r);
    ig_str_buf_append_cstr(out, ",\"comments\":[");
    uint32_t written = 0u;
    for (uint32_t i = 0u; i < wb->comment_count; i++) {
        if (only_open && wb->comments[i].resolved) continue;
        if (written > 0u) ig_str_buf_append_cstr(out, ",");
        wb_append_comment_json(out, &wb->comments[i]);
        written++;
    }
    ig_str_buf_append_cstr(out, "]}\n");
    return true;
}

bool ig_wb_ab_select(ig_wb_t *wb, const char *id_or_idx, int32_t opt_idx_or_neg1) {
    if (!wb || !wb->ctx || !id_or_idx || !id_or_idx[0]) return false;
    int32_t idx = wb_ab_resolve_id_or_idx(wb->ctx, id_or_idx);
    if (idx < 0) return false;
    ig_ab_item_info_t info;
    if (!ig_ab_item_info(wb->ctx, (uint32_t)idx, &info)) return false;
    if (opt_idx_or_neg1 >= 0 && (uint32_t)opt_idx_or_neg1 >= info.option_count) return false;

    if (wb->ab_peeking) wb_ab_end_peek(wb);
    ig_ab_set_active_idx(wb->ctx, idx);
    if (opt_idx_or_neg1 >= 0) (void)ig_ab_set_option(wb->ctx, (uint32_t)idx, opt_idx_or_neg1);
    (void)ig_ab_item_info(wb->ctx, (uint32_t)idx, &info);

    wb->drawer_tab = 0;
    if (!ig_sig_is_null(wb->drawer_tab_sig)) ig_sig_set_i32(wb->ctx, wb->drawer_tab_sig, 0);
    if (!wb->drawer_open) wb_comments_set_drawer_open(wb, true);
    if (info.route[0]) {
        char cur_r[128];
        wb_current_route(wb, cur_r, sizeof(cur_r));
        if (!wb_routes_equal(cur_r, info.route)) wb_navigate_to_route(wb, info.route);
    }
    wb_settle_now(wb);
    wb_ab_scroll_to_active(wb);
    wb_ab_compute_diff(wb);
    wb_comments_rebuild_pins(wb);
    wb_ab_update_review_pill(wb);
    wb_comments_rebuild_drawer(wb);
    wb_settle_now(wb);
    (void)wb_ab_save(wb);
    wb_notify_ab_changed(wb, (uint32_t)idx);
    return true;
}

bool ig_wb_ab_pick(ig_wb_t *wb, const char *id_or_idx, int32_t opt_idx_or_neg1) {
    if (!wb || !wb->ctx || !id_or_idx || !id_or_idx[0]) return false;
    int32_t idx = wb_ab_resolve_id_or_idx(wb->ctx, id_or_idx);
    if (idx < 0) return false;
    ig_ab_item_info_t info;
    if (!ig_ab_item_info(wb->ctx, (uint32_t)idx, &info)) return false;
    int32_t opt_idx = (opt_idx_or_neg1 >= 0) ? opt_idx_or_neg1 : info.selected_idx;
    if (opt_idx < 0 || (uint32_t)opt_idx >= info.option_count) return false;

    if (wb->ab_peeking) wb_ab_end_peek(wb);
    (void)ig_ab_pick_option(wb->ctx, (uint32_t)idx, opt_idx);
    (void)wb_ab_save(wb);
    wb_ab_update_review_pill(wb);
    if (wb->drawer_open && wb->drawer_tab == 0) wb_comments_rebuild_drawer(wb);
    wb_settle_now(wb);
    wb_notify_ab_changed(wb, (uint32_t)idx);
    return true;
}

void ig_wb_ab_clear_picks(ig_wb_t *wb) {
    if (!wb || !wb->ctx) return;
    ig_ab_clear_picks(wb->ctx);
    (void)wb_ab_save(wb);
    wb_ab_update_review_pill(wb);
    if (wb->drawer_open && wb->drawer_tab == 0) wb_comments_rebuild_drawer(wb);
    wb_settle_now(wb);
    wb_notify_ab_changed(wb, UINT32_MAX);
}

void ig_wb_ab_set_diff_visible(ig_wb_t *wb, bool visible) {
    wb_ab_set_diff_visible(wb, visible);
}

void ig_wb_ab_sync(ig_wb_t *wb, bool compute_diff, bool scroll_to_active, bool rebuild_drawer) {
    if (!wb || !wb->ctx) return;
    wb_settle_now(wb);
    if (scroll_to_active) wb_ab_scroll_to_active(wb);
    if (compute_diff)     wb_ab_compute_diff(wb);
    wb_ab_update_review_pill(wb);
    if (rebuild_drawer && wb->drawer_open && wb->drawer_tab == 0) {
        wb_comments_rebuild_drawer(wb);
    }
    wb_settle_now(wb);
}

bool ig_wb_ab_to_json(ig_wb_t *wb, bool only_pending, ig_str_buf_t *out) {
    if (!wb || !wb->ctx || !out) return false;
    ig_ctx_t *ctx = wb->ctx;
    wb_settle_now(wb);
    if (ig_ab_count(ctx) > 0u) wb_ab_compute_diff(wb);

    uint32_t total  = ig_ab_count(ctx);
    uint32_t picked = wb_ab_count_picked(ctx);
    uint32_t pend   = (total >= picked) ? (total - picked) : 0u;
    int32_t  act    = ig_ab_active_idx(ctx);

    char head[192];
    snprintf(head, sizeof(head),
             "{\"ok\":true,\"count\":%u,\"picked_count\":%u,\"pending_count\":%u,\"active_idx\":%d,\"items\":[",
             total, picked, pend, act);
    ig_str_buf_set_cstr(out, head);

    uint32_t written = 0u;
    for (uint32_t i = 0u; i < total; i++) {
        ig_ab_item_info_t info;
        if (!ig_ab_item_info(ctx, i, &info)) continue;
        if (only_pending && info.picked_idx >= 0) continue;
        if (written > 0u) ig_str_buf_append_cstr(out, ",");
        written++;

        char ibuf[128];
        snprintf(ibuf, sizeof(ibuf), "{\"idx\":%u,\"id\":", i);
        ig_str_buf_append_cstr(out, ibuf);
        wb_json_escape(out, info.id);
        ig_str_buf_append_cstr(out, ",\"title\":");
        wb_json_escape(out, info.title);
        ig_str_buf_append_cstr(out, ",\"description\":");
        wb_json_escape(out, info.description);
        ig_str_buf_append_cstr(out, ",\"route\":");
        wb_json_escape(out, info.route);
        ig_str_buf_append_cstr(out, ",\"scroll_to\":");
        wb_json_escape(out, info.scroll_to);

        const char *sel_lbl = (info.selected_idx >= 0 && (uint32_t)info.selected_idx < info.option_count)
                            ? info.options[info.selected_idx] : "";
        const char *pk_lbl  = (info.picked_idx >= 0 && (uint32_t)info.picked_idx < info.option_count)
                            ? info.options[info.picked_idx] : "";
        snprintf(ibuf, sizeof(ibuf), ",\"selected_idx\":%d,\"selected_label\":", info.selected_idx);
        ig_str_buf_append_cstr(out, ibuf);
        wb_json_escape(out, sel_lbl);
        snprintf(ibuf, sizeof(ibuf), ",\"picked_idx\":%d,\"picked_label\":", info.picked_idx);
        ig_str_buf_append_cstr(out, ibuf);
        wb_json_escape(out, pk_lbl);

        const char *ds = ((int32_t)i == act) ? wb->ab_diff_summary
                       : (info.selected_idx == 0 ? "Original" : "");
        ig_str_buf_append_cstr(out, ",\"diff_summary\":");
        wb_json_escape(out, ds);

        if ((int32_t)i == act) {
            snprintf(ibuf, sizeof(ibuf),
                     ",\"diff\":{\"modified\":%u,\"added\":%u,\"moved\":%u,\"text_diffs\":%u}",
                     wb->ab_diff_modified, wb->ab_diff_added, wb->ab_diff_moved, wb->ab_text_diff_count);
            ig_str_buf_append_cstr(out, ibuf);
        }

        ig_str_buf_append_cstr(out, ",\"options\":[");
        for (uint32_t oi = 0u; oi < info.option_count; oi++) {
            if (oi > 0u) ig_str_buf_append_cstr(out, ",");
            uint32_t pins_n = wb_ab_count_option_pins(wb, info.id, (int32_t)oi);
            snprintf(ibuf, sizeof(ibuf), "{\"idx\":%u,\"label\":", oi);
            ig_str_buf_append_cstr(out, ibuf);
            wb_json_escape(out, info.options[oi]);
            ig_str_buf_append_cstr(out, ",\"note\":");
            wb_json_escape(out, info.option_notes[oi]);
            snprintf(ibuf, sizeof(ibuf), ",\"pin_count\":%u}", pins_n);
            ig_str_buf_append_cstr(out, ibuf);
        }
        ig_str_buf_append_cstr(out, "]}");
    }
    ig_str_buf_append_cstr(out, "]}\n");
    return true;
}

bool ig_wb_shader_isolate(ig_wb_t *wb, const char *id_name_or_off) {
    if (!wb || !wb->ctx) return false;
    if (!id_name_or_off || !id_name_or_off[0] ||
        strcmp(id_name_or_off, "off") == 0 || strcmp(id_name_or_off, "none") == 0) {
        wb_shader_set_isolated(wb, -1);
        if (wb->drawer_open && wb->drawer_tab == 2) wb_comments_rebuild_drawer(wb);
        wb_settle_now(wb);
        return true;
    }
    int32_t sidx = wb_shader_resolve_token(wb->ctx, id_name_or_off);
    if (sidx < 0) return false;
    wb->drawer_tab = 2;
    if (!wb->drawer_open) wb_comments_set_drawer_open(wb, true);
    wb_shader_set_isolated(wb, sidx);
    wb_comments_rebuild_drawer(wb);
    wb_settle_now(wb);
    return true;
}

bool ig_wb_shader_set_param(ig_wb_t *wb, const char *id_or_name, uint32_t param_idx, float value) {
    if (!wb || !wb->ctx || !id_or_name || param_idx >= IG_SHADER_MAX_PARAMS) return false;
    int32_t sidx = wb_shader_resolve_token(wb->ctx, id_or_name);
    if (sidx < 0) return false;
    ig_shader_info_t info;
    if (!ig_shader_get_info(wb->ctx, (uint32_t)sidx, &info)) return false;

    float params[IG_SHADER_MAX_PARAMS];
    memset(params, 0, sizeof(params));
    uint32_t cnt = info.param_count;
    if (cnt > 0u) memcpy(params, info.params, (size_t)cnt * sizeof(float));
    params[param_idx] = value;
    if (param_idx + 1u > cnt) cnt = param_idx + 1u;
    wb_shader_apply_params_to_nodes(wb, info.handle, params, cnt);
    if (sidx == wb->sh_selected_idx && param_idx < 8u && !ig_sig_is_null(wb->sh_param_sigs[param_idx])) {
        wb->sh_syncing_ui = true;
        ig_sig_set_f32(wb->ctx, wb->sh_param_sigs[param_idx], value);
        wb->sh_syncing_ui = false;
    }
    wb_settle_now(wb);
    return true;
}

bool ig_wb_shader_set_drs(ig_wb_t *wb, bool set_mode, bool drs_enabled, float manual_scale) {
    if (!wb || !wb->ctx) return false;
    if (set_mode) {
        ig_shader_set_dynamic_scale(wb->ctx, drs_enabled, 60.0f, 0.50f);
    } else {
        ig_shader_set_render_scale(wb->ctx, manual_scale);
    }
    if (wb->drawer_open && wb->drawer_tab == 2) wb_comments_rebuild_drawer(wb);
    wb_settle_now(wb);
    return true;
}

bool ig_wb_shaders_to_json(const ig_wb_t *wb, ig_str_buf_t *out) {
    if (!wb || !wb->ctx || !out) return false;
    const ig_ctx_t *ctx = wb->ctx;
    uint32_t sh_n = ig_shader_count(ctx);
    char head[256];
    snprintf(head, sizeof(head),
             "{\"ok\":true,\"count\":%u,\"isolated\":%s,\"isolated_shader\":",
             sh_n, wb->sh_isolated ? "true" : "false");
    ig_str_buf_set_cstr(out, head);
    wb_json_escape(out, wb->sh_isolated ? wb->sh_isolated_name : "");
    snprintf(head, sizeof(head),
             ",\"drs_enabled\":%s,\"drs_scale\":%.2f,\"shaders\":[",
             (sh_n > 0u && ig_shader_render_scale(ctx) < 0.999f) ? "true" : "false",
             (double)ig_shader_render_scale(ctx));
    ig_str_buf_append_cstr(out, head);
    for (uint32_t i = 0u; i < sh_n; i++) {
        ig_shader_info_t info;
        if (!ig_shader_get_info(ctx, i, &info)) continue;
        if (i > 0u) ig_str_buf_append_cstr(out, ",");
        snprintf(head, sizeof(head), "{\"idx\":%u,\"id\":%u,\"version\":%u,\"name\":",
                 i, info.id, info.version);
        ig_str_buf_append_cstr(out, head);
        wb_json_escape(out, info.name ? info.name : "");
        ig_str_buf_append_cstr(out, ",\"source_path\":");
        wb_json_escape(out, info.source_path ? info.source_path : "");
        snprintf(head, sizeof(head),
                 ",\"node_count\":%u,\"param_count\":%u,\"compile_ok\":%s,\"drs_scale\":%.2f,\"frame_time_us\":%u,\"has_spirv\":%s,\"has_wgsl\":%s,\"has_webgl2\":%s,\"last_error\":",
                 info.node_count, info.param_count,
                 info.compile_ok ? "true" : "false",
                 (double)info.drs_scale, info.frame_time_us,
                 info.has_spirv ? "true" : "false",
                 info.has_wgsl ? "true" : "false",
                 info.has_webgl2 ? "true" : "false");
        ig_str_buf_append_cstr(out, head);
        wb_json_escape(out, info.last_error ? info.last_error : "");
        ig_str_buf_append_cstr(out, "}");
    }
    ig_str_buf_append_cstr(out, "]}\n");
    return true;
}

