/* wb_comments.h — Target metadata, smart pin re-anchoring, hover highlight, comment mode & pin sync */
/* ==================== Inline Visual Review Comments (Figma-Style Pins) ==================== */

static const char *wb_kind_name(ig_node_kind_t k) {
    switch (k) {
        case IG_NODE_BOX:    return "box";
        case IG_NODE_TEXT:   return "text";
        case IG_NODE_ICON:   return "icon";
        case IG_NODE_IMAGE:  return "image";
        case IG_NODE_VECTOR: return "vector";
        case IG_NODE_CUSTOM: return "custom";
        case IG_NODE_SHADER: return "shader";
        default:             return "box";
    }
}

static bool wb_node_is_descendant(const ig_ctx_t *ctx, ig_node_t node, ig_node_t ancestor) {
    if (!ctx || ig_node_is_null(node) || ig_node_is_null(ancestor)) return false;
    ig_node_t cur = node;
    for (int depth = 0; depth < 256 && !ig_node_is_null(cur); depth++) {
        if (ig_node_eq(cur, ancestor)) return true;
        cur = ig_node_parent(ctx, cur);
    }
    return false;
}

static bool wb_role_is_interactive_target(ig_a11y_role_t r) {
    switch (r) {
        case IG_A11Y_ROLE_BUTTON:
        case IG_A11Y_ROLE_CHECKBOX:
        case IG_A11Y_ROLE_SWITCH:
        case IG_A11Y_ROLE_RADIO:
        case IG_A11Y_ROLE_SLIDER:
        case IG_A11Y_ROLE_TEXTBOX:
        case IG_A11Y_ROLE_TAB:
        case IG_A11Y_ROLE_LINK:
        case IG_A11Y_ROLE_MENUITEM:
        case IG_A11Y_ROLE_TREEITEM:
        case IG_A11Y_ROLE_COMBOBOX:
            return true;
        default:
            return false;
    }
}

static bool wb_route_is_valid_ascii(const char *s) {
    if (!s || !s[0]) return false;
    size_t n = 0u;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p < 0x20u || *p >= 0x7Fu) return false;
        if (++n >= 127u) return false;
    }
    return n > 0u;
}

static void wb_normalize_route(const char *in, char *out, size_t cap) {
    if (!out || cap == 0u) return;
    if (!wb_route_is_valid_ascii(in)) { snprintf(out, cap, "#/"); return; }
    while (*in && isspace((unsigned char)*in)) in++;
    if (!*in || strcmp(in, "/") == 0 || strcmp(in, "#") == 0 || strcmp(in, "#/") == 0) {
        snprintf(out, cap, "#/");
        return;
    }
    if (in[0] == '#' && in[1] == '/') {
        snprintf(out, cap, "%s", in);
    } else if (in[0] == '#') {
        snprintf(out, cap, "#/%s", in + 1);
    } else if (in[0] == '/') {
        snprintf(out, cap, "#%s", in);
    } else {
        snprintf(out, cap, "#/%s", in);
    }
    size_t len = strlen(out);
    while (len > 2u && out[len - 1u] == '/') out[--len] = '\0';
}

static void wb_current_route(const ig_wb_t *wb, char *out, size_t cap) {
    const char *raw = NULL;
    if (wb && wb->cfg.ops.get_route) {
        const char *hr = wb->cfg.ops.get_route(wb->cfg.ud);
        if (wb_route_is_valid_ascii(hr)) raw = hr;
    }
    if (!raw && wb && wb->ctx && !wb->cfg.embedded) {
        const char *hr = ig_ctx_history_current(wb->ctx);
        if (wb_route_is_valid_ascii(hr)) raw = hr;
    }
    if (!raw && wb && wb_route_is_valid_ascii(wb->last_route)) {
        raw = wb->last_route;
    }
    wb_normalize_route(raw ? raw : "#/", out, cap);
}

static bool wb_routes_equal(const char *a, const char *b) {
    char na[128], nb[128];
    wb_normalize_route(a, na, sizeof(na));
    wb_normalize_route(b, nb, sizeof(nb));
    return strcmp(na, nb) == 0;
}

static void wb_sanitize_short(const char *src, char *dst, size_t dst_cap, size_t max_chars) {
    if (!dst || dst_cap == 0u) return;
    dst[0] = '\0';
    if (!src || !src[0]) return;
    while (*src && isspace((unsigned char)*src)) src++;
    size_t si = 0u, di = 0u, chars = 0u;
    bool prev_ws = false;
    while (src[si] && chars < max_chars && di + 5u < dst_cap) {
        unsigned char c = (unsigned char)src[si];
        if (c == '\n' || c == '\r' || c == '\t' || c == ' ') {
            if (!prev_ws && di > 0u) { dst[di++] = ' '; chars++; }
            prev_ws = true;
            si++;
        } else if (c < 0x80u) {
            dst[di++] = (char)c;
            prev_ws = false;
            si++;
            chars++;
        } else {
            size_t clen = 1u;
            if ((c & 0xE0u) == 0xC0u)      clen = 2u;
            else if ((c & 0xF0u) == 0xE0u) clen = 3u;
            else if ((c & 0xF8u) == 0xF0u) clen = 4u;
            if (di + clen + 4u >= dst_cap) break;
            bool ok = true;
            for (size_t k = 1u; k < clen; k++) {
                if (!src[si + k]) { ok = false; break; }
            }
            if (!ok) break;
            for (size_t k = 0u; k < clen; k++) dst[di++] = src[si++];
            prev_ws = false;
            chars++;
        }
    }
    while (di > 0u && dst[di - 1u] == ' ') di--;
    while (src[si] && isspace((unsigned char)src[si])) si++;
    if (src[si] != '\0' && di + 3u < dst_cap) {
        dst[di++] = '.'; dst[di++] = '.'; dst[di++] = '.';
    }
    dst[di] = '\0';
}

static ig_node_t wb_resolve_semantic_target(const ig_wb_t *wb, ig_node_t hit) {
    if (!wb || !wb->ctx || ig_node_is_null(hit)) return hit;
    ig_a11y_info_t ai;
    memset(&ai, 0, sizeof(ai));
    (void)ig_a11y_get_info(wb->ctx, hit, &ai);
    if (wb_role_is_interactive_target(ai.role)) return hit;

    ig_node_t cur = ig_node_parent(wb->ctx, hit);
    for (int hop = 0; hop < 3 && !ig_node_is_null(cur); hop++) {
        if (ig_node_eq(cur, wb->stage_content) || ig_node_eq(cur, wb->stage_node)) break;
        memset(&ai, 0, sizeof(ai));
        if (ig_a11y_get_info(wb->ctx, cur, &ai) && wb_role_is_interactive_target(ai.role)) {
            return cur;
        }
        cur = ig_node_parent(wb->ctx, cur);
    }
    return hit;
}

static void wb_extract_node_identity(const ig_ctx_t *ctx, ig_node_t node,
                                     char *out_kind, size_t kind_cap,
                                     char *out_role, size_t role_cap,
                                     char *out_label, size_t label_cap) {
    ig_node_kind_t k = ig_node_kind(ctx, node);
    snprintf(out_kind, kind_cap, "%s", wb_kind_name(k));

    ig_a11y_info_t ai;
    memset(&ai, 0, sizeof(ai));
    (void)ig_a11y_get_info(ctx, node, &ai);
    const char *rname = (ai.role != IG_A11Y_ROLE_NONE)
                      ? ig_a11y_role_name(ai.role)
                      : (k == IG_NODE_TEXT ? "text" : "region");
    snprintf(out_role, role_cap, "%s", rname ? rname : "none");

    ig_str_buf_t lbuf;
    ig_str_buf_init(&lbuf, ig_alloc_default());
    (void)ig_a11y_effective_label(ctx, node, &lbuf);
    const char *raw = ig_str_buf_cstr(&lbuf);
    if ((!raw || !raw[0]) && k == IG_NODE_TEXT) {
        raw = ig_node_get_text(ctx, node);
    }
    wb_sanitize_short(raw ? raw : "", out_label, label_cap, 96u);
    ig_str_buf_free(&lbuf);
}

static void wb_format_target_header(const char *kind, const char *role, const char *label,
                                    float rw, float rh, char *out, size_t cap) {
    char short_lbl[72];
    wb_sanitize_short(label ? label : "", short_lbl, sizeof(short_lbl), 20u);
    const char *tag = (role && role[0] && strcmp(role, "none") != 0 && strcmp(role, "region") != 0)
                    ? role : (kind && kind[0] ? kind : "box");
    if (short_lbl[0]) {
        snprintf(out, cap, "<%s> \"%s\" \xC2\xB7 %.0f\xC3\x97%.0f",
                 tag, short_lbl, (double)rw, (double)rh);
    } else {
        snprintf(out, cap, "<%s> \xC2\xB7 %.0f\xC3\x97%.0f",
                 tag, (double)rw, (double)rh);
    }
}

static void wb_capture_target_meta(const ig_wb_t *wb, ig_node_t raw_target,
                                   float click_x, float click_y, wb_comment_t *out) {
    memset(out, 0, sizeof(*out));
    out->ab_option_idx = -1;
    wb_current_route(wb, out->route, sizeof(out->route));

    /* Auto-tag pins dropped in Review mode with active A/B item & option */
    if (wb && wb->ctx && ig_ab_count(wb->ctx) > 0u &&
        (wb->ab_pin_tag_mode || (wb->drawer_open && wb->drawer_tab == 0))) {
        int32_t ai = ig_ab_active_idx(wb->ctx);
        ig_ab_item_info_t info;
        if (ai >= 0 && ig_ab_item_info(wb->ctx, (uint32_t)ai, &info)) {
            int32_t opt = wb->ab_peeking ? 0 : info.selected_idx;
            if (opt < 0 || (uint32_t)opt >= info.option_count) opt = 0;
            snprintf(out->ab_id, sizeof(out->ab_id), "%s", info.id);
            out->ab_option_idx = opt;
            snprintf(out->ab_option_label, sizeof(out->ab_option_label), "%s", info.options[opt]);
        }
    }

    /* Auto-tag pins dropped in Shaders tab or Isolated Stage with active shader name */
    if (wb && wb->ctx && wb_visible_shader_count(wb) > 0u &&
        (wb->sh_isolated || (wb->drawer_open && wb->drawer_tab == 2))) {
        ig_shader_info_t sinfo;
        uint32_t sidx = (wb->sh_selected_idx >= 0) ? (uint32_t)wb->sh_selected_idx : 0u;
        if (ig_shader_get_info(wb->ctx, sidx, &sinfo) && sinfo.name && sinfo.name[0]) {
            snprintf(out->shader_name, sizeof(out->shader_name), "%s", sinfo.name);
        }
    }

    const ig_tokens_t *tok = wb->ctx ? ig_ctx_tokens(wb->ctx) : NULL;
    ig_rect_t ob = wb_overlay_bounds(wb);
    out->dark    = tok ? tok->is_dark : true;
    out->win_w   = ob.w;
    out->win_h   = ob.h;
    out->font_px = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;

    ig_rect_t sr = ig_node_rect(wb->ctx, wb->stage_node);
    out->stage_x = click_x - sr.x;
    out->stage_y = click_y - sr.y;

    ig_node_t target = wb_resolve_semantic_target(wb, raw_target);
    if (!ig_node_is_null(target) && ig_node_is_alive(wb->ctx, target)) {
        wb_extract_node_identity(wb->ctx, target,
                                 out->target_kind, sizeof(out->target_kind),
                                 out->target_role, sizeof(out->target_role),
                                 out->target_label, sizeof(out->target_label));
        ig_rect_t r = wb_stage_to_screen_rect(wb, ig_node_rect(wb->ctx, target));
        out->target_rect[0] = r.x;
        out->target_rect[1] = r.y;
        out->target_rect[2] = r.w;
        out->target_rect[3] = r.h;
        float rx = (r.w > 1.0f) ? ((click_x - r.x) / r.w) : 0.5f;
        float ry = (r.h > 1.0f) ? ((click_y - r.y) / r.h) : 0.5f;
        out->rel_x = ig_clampf(rx, 0.0f, 1.0f);
        out->rel_y = ig_clampf(ry, 0.0f, 1.0f);
    } else {
        snprintf(out->target_kind, sizeof(out->target_kind), "box");
        snprintf(out->target_role, sizeof(out->target_role), "region");
        out->target_rect[0] = sr.x;
        out->target_rect[1] = sr.y;
        out->target_rect[2] = sr.w;
        out->target_rect[3] = sr.h;
        out->rel_x = 0.5f;
        out->rel_y = 0.5f;
    }
}

static wb_comment_t *wb_find_comment(ig_wb_t *wb, uint32_t id) {
    if (!wb || id == 0u) return NULL;
    for (uint32_t i = 0u; i < wb->comment_count; i++) {
        if (wb->comments[i].id == id) return &wb->comments[i];
    }
    return NULL;
}

static wb_comment_t *wb_append_comment_slot(ig_wb_t *wb) {
    if (wb->comment_count >= wb->comment_cap) {
        uint32_t ncap = wb->comment_cap ? (wb->comment_cap * 2u) : 16u;
        wb_comment_t *nc = (wb_comment_t *)realloc(wb->comments, (size_t)ncap * sizeof(wb_comment_t));
        if (!nc) return NULL;
        wb->comments    = nc;
        wb->comment_cap = ncap;
    }
    wb_comment_t *c = &wb->comments[wb->comment_count++];
    memset(c, 0, sizeof(*c));
    return c;
}


/* ==================== Smart Pin Re-Anchoring & Overlay Positioning ==================== */

static void wb_scroll_watch_noop(ig_ev_t *ev, void *ud) {
    (void)ev; (void)ud;
}

static void wb_watch_pin_scroll_ancestors(ig_wb_t *wb, ig_node_t anchor) {
    if (!wb || !wb->ctx || ig_node_is_null(anchor) || ig_scope_is_null(wb->pins_scope)) return;
    ig_node_t cur = ig_node_parent(wb->ctx, anchor);
    for (int depth = 0; depth < 256 && !ig_node_is_null(cur); depth++) {
        if (!ig_node_is_alive(wb->ctx, cur)) break;
        const ig_layout_in_t *li = ig_node_get_layout(wb->ctx, cur);
        if (li && (li->scroll_x || li->scroll_y)) {
            bool seen = false;
            for (uint32_t i = 0u; i < wb->scroll_watch_count; i++) {
                if (ig_node_eq(wb->scroll_watch_nodes[i], cur)) { seen = true; break; }
            }
            if (!seen && wb->scroll_watch_count < 32u) {
                wb->scroll_watch_nodes[wb->scroll_watch_count++] = cur;
                ig_scope_push(wb->ctx, wb->pins_scope);
                (void)ig_node_on(wb->ctx, cur, IG_EV_SCROLL, false, wb_scroll_watch_noop, wb);
                ig_scope_pop(wb->ctx);
            }
        }
        if (ig_node_eq(cur, wb->stage_node)) break;
        cur = ig_node_parent(wb->ctx, cur);
    }
}

static bool wb_node_chain_is_visible(const ig_ctx_t *ctx, ig_node_t node, ig_node_t stage_node) {
    if (!ctx || ig_node_is_null(node) || ig_node_is_null(stage_node)) return false;
    ig_node_t cur = node;
    for (int depth = 0; depth < 256 && !ig_node_is_null(cur); depth++) {
        if (!ig_node_is_alive(ctx, cur)) return false;
        const ig_layout_in_t *li = ig_node_get_layout(ctx, cur);
        if (li && li->display == IG_DISPLAY_NONE) return false;
        const ig_style_t *st = ig_node_get_style(ctx, cur);
        if (st && st->opacity <= 0.01f) return false;
        if (ig_node_eq(cur, stage_node)) return true;
        cur = ig_node_parent(ctx, cur);
    }
    return false;
}

static bool wb_node_visible_clip_rect(const ig_wb_t *wb, ig_node_t node,
                                      ig_rect_t *out_rect, ig_rect_t *out_clip) {
    if (!wb || !wb->ctx || ig_node_is_null(node) || ig_node_is_null(wb->stage_node)) return false;
    const ig_ctx_t *ctx = wb->ctx;
    if (!ig_node_is_alive(ctx, node) || !ig_node_is_alive(ctx, wb->stage_node)) return false;

    ig_rect_t sr = ig_node_rect(ctx, wb->stage_node);
    if (sr.w <= 1.0f || sr.h <= 1.0f) return false;

    const ig_layout_out_t *nlo = ig_node_get_rect_out(ctx, node);
    if (!nlo) return false;
    ig_rect_t nr = wb_stage_to_screen_rect(wb, nlo->rect);
    if (nr.w <= 1.0f || nr.h <= 1.0f) return false;

    const ig_layout_in_t *nli = ig_node_get_layout(ctx, node);
    if (nli && nli->display == IG_DISPLAY_NONE) return false;
    const ig_style_t *nst = ig_node_get_style(ctx, node);
    if (nst && nst->opacity <= 0.01f) return false;

    ig_rect_t clip_r = ig_rect_intersect(sr, wb_stage_to_screen_rect(wb, nlo->clip_rect));
    bool reached_stage = ig_node_eq(node, wb->stage_node);

    if (!reached_stage) {
        ig_node_t cur = ig_node_parent(ctx, node);
        for (int depth = 0; depth < 256 && !ig_node_is_null(cur); depth++) {
            if (!ig_node_is_alive(ctx, cur)) return false;
            const ig_layout_in_t *ali = ig_node_get_layout(ctx, cur);
            if (ali && ali->display == IG_DISPLAY_NONE) return false;
            const ig_style_t *ast = ig_node_get_style(ctx, cur);
            if (ast && ast->opacity <= 0.01f) return false;
            ig_rect_t ar = ig_node_rect(ctx, cur);
            if (ar.w <= 0.5f || ar.h <= 0.5f) return false;
            if (ig_node_eq(cur, wb->stage_node)) {
                clip_r = ig_rect_intersect(clip_r, ar);
                reached_stage = true;
                break;
            }
            if (ali && (ali->clip_overflow || ali->scroll_x || ali->scroll_y)) {
                ig_rect_t sar = ig_node_eq(cur, wb->stage_content)
                              ? sr : wb_stage_to_screen_rect(wb, ar);
                clip_r = ig_rect_intersect(clip_r, sar);
            }
            cur = ig_node_parent(ctx, cur);
        }
    }

    if (!reached_stage || clip_r.w <= 1.0f || clip_r.h <= 1.0f) return false;
    if (out_rect) *out_rect = nr;
    if (out_clip) *out_clip = clip_r;
    return true;
}

static void wb_find_anchor_walk(const ig_wb_t *wb, ig_node_t node, int depth,
                                const wb_comment_t *c,
                                ig_node_t *best_node, int *best_score, float *best_dist,
                                uint32_t *laid_out_seen) {
    const ig_ctx_t *ctx = wb->ctx;
    if (ig_node_is_null(node) || !ig_node_is_alive(ctx, node)) return;
    const ig_layout_in_t *li = ig_node_get_layout(ctx, node);
    if (li && li->display == IG_DISPLAY_NONE) return;
    const ig_style_t *st = ig_node_get_style(ctx, node);
    if (st && st->opacity <= 0.01f) return;

    ig_rect_t r = wb_stage_to_screen_rect(wb, ig_node_rect(ctx, node));
    if (depth > 0 && r.w > 1.0f && r.h > 1.0f) {
        if (laid_out_seen) (*laid_out_seen)++;
        if (c->target_label[0]) {
            char kind[24], role[32], label[128];
            wb_extract_node_identity(ctx, node, kind, sizeof(kind), role, sizeof(role), label, sizeof(label));
            if (label[0] && strcmp(label, c->target_label) == 0) {
                int score = 150;
                if (strcmp(role, c->target_role) == 0) score += 70;
                if (strcmp(kind, c->target_kind) == 0) score += 80;
                float cx = r.x + r.w * 0.5f;
                float cy = r.y + r.h * 0.5f;
                float sx = c->target_rect[0] + c->target_rect[2] * 0.5f;
                float sy = c->target_rect[1] + c->target_rect[3] * 0.5f;
                float dist = wb_hypot(cx - sx, cy - sy);
                if (score > *best_score || (score == *best_score && dist < *best_dist)) {
                    *best_score = score;
                    *best_dist  = dist;
                    *best_node  = node;
                }
            }
        }
    }

    for (ig_node_t ch = ig_node_first_child(ctx, node);
         !ig_node_is_null(ch);
         ch = ig_node_next_sibling(ctx, ch)) {
        wb_find_anchor_walk(wb, ch, depth + 1, c, best_node, best_score, best_dist, laid_out_seen);
    }
}

static bool wb_compute_pin_screen_pos(const ig_wb_t *wb, const wb_comment_t *c,
                                      ig_node_t *anchor_io, bool *resolved_io,
                                      uint32_t *resolve_gen_io,
                                      float *out_x, float *out_y) {
    if (!wb || !wb->ctx || !c || !ig_node_is_alive(wb->ctx, wb->stage_node)) return false;
    ig_rect_t sr = ig_node_rect(wb->ctx, wb->stage_node);
    if (sr.w <= 1.0f || sr.h <= 1.0f) return false;

    ig_rect_t clip_r = sr;
    float ax = sr.x + c->stage_x;
    float ay = sr.y + c->stage_y;

    if (c->target_label[0]) {
        ig_node_t anchor = IG_NODE_NULL;
        bool need_resolve = true;
        if (anchor_io && resolved_io && *resolved_io) {
            if (!ig_node_is_null(*anchor_io)) {
                bool valid = wb_node_chain_is_visible(wb->ctx, *anchor_io, wb->stage_node);
                if (valid) {
                    ig_rect_t ar = ig_node_rect(wb->ctx, *anchor_io);
                    if (ar.w <= 1.0f || ar.h <= 1.0f) valid = false;
                }
                if (valid) {
                    char kind[24], role[32], label[128];
                    wb_extract_node_identity(wb->ctx, *anchor_io,
                                             kind, sizeof(kind), role, sizeof(role),
                                             label, sizeof(label));
                    if (strcmp(label, c->target_label) != 0) valid = false;
                }
                if (valid) {
                    anchor       = *anchor_io;
                    need_resolve = false;
                } else {
                    *anchor_io   = IG_NODE_NULL;
                    *resolved_io = false;
                    need_resolve = true;
                }
            } else if (resolve_gen_io && *resolve_gen_io == wb->tree_change_gen) {
                need_resolve = false;
            }
        }
        if (need_resolve) {
            ig_node_t best = IG_NODE_NULL;
            int best_score = 0;
            float best_dist = 1e9f;
            uint32_t laid_out_seen = 0u;
            ig_node_t walk_root = ig_node_is_alive(wb->ctx, wb->stage_content) ? wb->stage_content : wb->stage_node;
            wb_find_anchor_walk(wb, walk_root, 0, c, &best, &best_score, &best_dist, &laid_out_seen);
            if (!ig_node_is_null(best) && best_score >= 150) {
                anchor = best;
            }
            if (anchor_io && resolved_io) {
                *anchor_io   = anchor;
                *resolved_io = (!ig_node_is_null(anchor) || laid_out_seen > 0u);
                if (resolve_gen_io) *resolve_gen_io = wb->tree_change_gen;
            }
        }
        if (ig_node_is_null(anchor)) return false;

        ig_rect_t nr, vis_clip;
        if (!wb_node_visible_clip_rect(wb, anchor, &nr, &vis_clip)) {
            return false;
        }
        clip_r = vis_clip;
        ax = nr.x + c->rel_x * nr.w;
        ay = nr.y + c->rel_y * nr.h;
    }

    if (ax < clip_r.x - 2.0f || ax > clip_r.x + clip_r.w + 2.0f ||
        ay < clip_r.y - 2.0f || ay > clip_r.y + clip_r.h + 2.0f) {
        return false;
    }

    const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float pw = fmaxf(28.0f, rem * 2.05f);
    float ph = fmaxf(26.0f, rem * 1.85f);
    *out_x = ax - pw * 0.5f;
    *out_y = ay - ph * 0.5f;
    return true;
}

static float wb_toolbar_bottom_y_local(const ig_wb_t *wb) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->toolbar_node)) return 8.0f;
    ig_rect_t tr = ig_node_rect(wb->ctx, wb->toolbar_node);
    ig_rect_t ob = wb_overlay_bounds(wb);
    return (tr.h > 1.0f) ? ((tr.y - ob.y) + tr.h + 8.0f) : 8.0f;
}

static void wb_position_floating_card(ig_wb_t *wb, ig_node_t card,
                                      float screen_anchor_x, float screen_anchor_y,
                                      float card_w, float est_h) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, card)) return;
    ig_rect_t ob = wb_overlay_bounds(wb);
    const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
    float rem   = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float min_y = wb_toolbar_bottom_y_local(wb);
    float pad   = 10.0f;
    float cw    = fminf(card_w, fmaxf(200.0f, ob.w - pad * 2.0f));
    float max_h = fmaxf(rem * 9.0f, ob.h - min_y - pad);
    if (est_h > max_h) est_h = max_h;

    float ax = screen_anchor_x - ob.x;
    float ay = screen_anchor_y - ob.y;

    float cx = ax + 20.0f;
    if (cx + cw > ob.w - pad) cx = ax - cw - 20.0f;
    cx = ig_clampf(cx, pad, fmaxf(pad, ob.w - cw - pad));

    float cy = ay - 16.0f;
    cy = ig_clampf(cy, min_y, fmaxf(min_y, ob.h - est_h - pad));

    ig_layout_in_t li = *ig_node_get_layout(wb->ctx, card);
    li.display       = IG_DISPLAY_FLEX;
    li.pos           = IG_POS_ABSOLUTE;
    li.inset_x       = ig_px(cx);
    li.inset_y       = ig_px(cy);
    li.width         = ig_px(cw);
    li.max_h         = ig_px(max_h);
    li.scroll_y      = true;
    li.clip_overflow = true;
    li.auto_gutter   = true;
    ig_node_set_layout(wb->ctx, card, &li);
}

static void wb_comments_update_pins_badge(ig_wb_t *wb) {
    if (!wb || !wb->ctx) return;
    uint32_t open_n = ig_wb_comment_open_count(wb);
    char lbl[48];
    snprintf(lbl, sizeof(lbl), "Pins (%u)", open_n);
    ig_sig_set_str(wb->ctx, wb->pins_label_sig, lbl);

    if (!ig_node_is_alive(wb->ctx, wb->pins_btn)) return;
    bool pins_open = wb->drawer_open && (ig_ab_count(wb->ctx) == 0u || wb->drawer_tab == 1);
    ig_a11y_set_states(wb->ctx, wb->pins_btn, IG_A11Y_STATE_PRESSED, pins_open);
    char albl[96];
    snprintf(albl, sizeof(albl), "Review comments list (%u open, %u total)", open_n, wb->comment_count);
    ig_a11y_set_label(wb->ctx, wb->pins_btn, albl);

    ig_style_t bst = *ig_node_get_style(wb->ctx, wb->pins_btn);
    bst.bg_kind    = IG_BG_SOLID;
    bst.bg_tok     = pins_open ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_ELEVATED;
    bst.border_tok = pins_open ? IG_TOK_ACCENT_FG : IG_TOK_NONE;
    bst.border_w   = pins_open ? 1.0f : 0.0f;
    ig_node_set_style(wb->ctx, wb->pins_btn, &bst);

    ig_color_tok_t fg = (pins_open || open_n > 0u) ? IG_TOK_ACCENT_FG : IG_TOK_FG_PRIMARY;
    for (ig_node_t ch = ig_node_first_child(wb->ctx, wb->pins_btn);
         !ig_node_is_null(ch);
         ch = ig_node_next_sibling(wb->ctx, ch)) {
        ig_node_set_fg_tok(wb->ctx, ch, fg);
    }
}

static void wb_sync_comment_btn_visual(ig_ctx_t *ctx, ig_wb_t *wb) {
    if (!ctx || !wb) return;
    bool on = wb->comment_mode;
    ig_sig_set_str(ctx, wb->comment_label_sig, on ? "Commenting" : "Comment");
    if (ig_node_is_alive(ctx, wb->comment_btn)) {
        ig_a11y_set_states(ctx, wb->comment_btn, IG_A11Y_STATE_PRESSED, on);
        ig_a11y_set_label(ctx, wb->comment_btn,
                          on ? "Commenting \xE2\x80\x94 click an element to drop a pin, or press Escape to exit"
                             : "Comment (Ctrl+Shift+C)");

        ig_style_t bst = *ig_node_get_style(ctx, wb->comment_btn);
        bst.bg_kind    = IG_BG_SOLID;
        bst.bg_tok     = on ? IG_TOK_WARNING_BG : IG_TOK_SURFACE_ELEVATED;
        bst.border_tok = IG_TOK_NONE;
        bst.border_w   = 0.0f;
        ig_node_set_style(ctx, wb->comment_btn, &bst);

        ig_color_tok_t fg = on ? IG_TOK_WARNING_ON : IG_TOK_FG_PRIMARY;
        for (ig_node_t ch = ig_node_first_child(ctx, wb->comment_btn);
             !ig_node_is_null(ch);
             ch = ig_node_next_sibling(ctx, ch)) {
            ig_node_set_fg_tok(ctx, ch, fg);
        }
    }

    if (ig_node_is_alive(ctx, wb->comment_hl_box)) {
        const ig_tokens_t *tok = ig_ctx_tokens(ctx);
        ig_style_t hst = *ig_node_get_style(ctx, wb->comment_hl_box);
        hst.bg_kind    = IG_BG_SOLID;
        hst.bg_tok     = IG_TOK_NONE;
        hst.bg_color   = tok ? ig_rgba_a(tok->warning_fg, 0.14f) : hst.bg_color;
        hst.border_tok = IG_TOK_WARNING_FG;
        hst.border_w   = 2.0f;
        ig_node_set_style(ctx, wb->comment_hl_box, &hst);
    }
    wb_comments_update_pins_badge(wb);
    wb_ab_update_review_pill(wb);
    wb_ab_set_diff_visible(wb, ig_ab_count(wb->ctx) > 0u && !wb->ab_peeking && wb->drawer_tab == 0);
}

static void wb_hide_comment_hover(ig_wb_t *wb) {
    if (!wb || !wb->ctx) return;
    wb->comment_hovered = IG_NODE_NULL;
    if (ig_node_is_alive(wb->ctx, wb->comment_hl_box)) {
        ig_node_set_display(wb->ctx, wb->comment_hl_box, IG_DISPLAY_NONE);
    }
    if (ig_node_is_alive(wb->ctx, wb->comment_hl_tag)) {
        ig_node_set_display(wb->ctx, wb->comment_hl_tag, IG_DISPLAY_NONE);
    }
}

static void wb_update_comment_hover(ig_wb_t *wb, ig_node_t raw_target) {
    if (!wb || !wb->ctx || !wb->comment_mode || wb->composer_open) {
        wb_hide_comment_hover(wb);
        return;
    }
    if (ig_node_is_null(raw_target) ||
        !wb_node_is_descendant(wb->ctx, raw_target, wb->stage_node) ||
        wb_node_is_descendant(wb->ctx, raw_target, wb->toolbar_node) ||
        wb_node_is_descendant(wb->ctx, raw_target, wb->comment_overlay)) {
        wb_hide_comment_hover(wb);
        return;
    }

    ig_node_t target = wb_resolve_semantic_target(wb, raw_target);
    if (!ig_node_is_alive(wb->ctx, target)) {
        wb_hide_comment_hover(wb);
        return;
    }

    ig_rect_t tr, clip_r;
    if (!wb_node_visible_clip_rect(wb, target, &tr, &clip_r)) {
        wb_hide_comment_hover(wb);
        return;
    }
    ig_rect_t vis = ig_rect_intersect(tr, clip_r);
    if (vis.w <= 1.0f || vis.h <= 1.0f) {
        wb_hide_comment_hover(wb);
        return;
    }
    wb->comment_hovered = target;
    ig_rect_t ob = wb_overlay_bounds(wb);

    if (ig_node_is_alive(wb->ctx, wb->comment_hl_box)) {
        ig_layout_in_t li = *ig_node_get_layout(wb->ctx, wb->comment_hl_box);
        li.display = IG_DISPLAY_FLEX;
        li.pos     = IG_POS_ABSOLUTE;
        li.inset_x = ig_px(vis.x - ob.x);
        li.inset_y = ig_px(vis.y - ob.y);
        li.width   = ig_px(fmaxf(2.0f, vis.w));
        li.height  = ig_px(fmaxf(2.0f, vis.h));
        ig_node_set_layout(wb->ctx, wb->comment_hl_box, &li);
    }

    if (ig_node_is_alive(wb->ctx, wb->comment_hl_tag) &&
        ig_node_is_alive(wb->ctx, wb->comment_hl_tag_txt)) {
        char kind[24], role[32], label[128], tag_buf[180];
        wb_extract_node_identity(wb->ctx, target, kind, sizeof(kind), role, sizeof(role), label, sizeof(label));
        wb_format_target_header(kind, role, label, tr.w, tr.h, tag_buf, sizeof(tag_buf));
        ig_node_set_text(wb->ctx, wb->comment_hl_tag_txt, tag_buf);

        const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
        float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
        float tag_h = fmaxf(24.0f, rem * 1.75f);
        float max_tag_w = fmaxf(100.0f, ob.w - 16.0f);
        float min_y = wb_toolbar_bottom_y_local(wb);
        float vis_ly = vis.y - ob.y;
        float vis_lx = vis.x - ob.x;
        float ty = vis_ly - tag_h - 4.0f;
        if (ty < min_y) {
            ty = (vis_ly + vis.h + 4.0f + tag_h <= ob.h - 4.0f)
               ? (vis_ly + vis.h + 4.0f)
               : fmaxf(min_y, vis_ly + 4.0f);
        }
        ty = ig_clampf(ty, min_y, fmaxf(min_y, ob.h - tag_h - 4.0f));
        float tx = ig_clampf(vis_lx, 6.0f, fmaxf(6.0f, ob.w - fminf(max_tag_w, rem * 22.0f) - 6.0f));

        ig_layout_in_t tli = *ig_node_get_layout(wb->ctx, wb->comment_hl_tag);
        tli.display = IG_DISPLAY_FLEX;
        tli.pos     = IG_POS_ABSOLUTE;
        tli.inset_x = ig_px(tx);
        tli.inset_y = ig_px(ty);
        tli.max_w   = ig_px(max_tag_w);
        ig_node_set_layout(wb->ctx, wb->comment_hl_tag, &tli);
    }
}

static bool wb_comment_pointer_intercept(const ig_ctx_t *ctx, ig_node_t target,
                                         ig_cursor_t *out_cursor, void *ud) {
    const ig_wb_t *wb = (const ig_wb_t *)ud;
    if (!ctx || !wb || !wb->comment_mode || ig_node_is_null(target)) return false;
    if (wb_node_is_descendant(ctx, target, wb->toolbar_node)) return false;
    if (wb_node_is_descendant(ctx, target, wb->comment_overlay)) return false;
    if (!wb_node_is_descendant(ctx, target, wb->stage_node)) return false;
    if (out_cursor) *out_cursor = IG_CURSOR_CROSSHAIR;
    return true;
}

static void wb_set_comment_mode(ig_wb_t *wb, bool enabled) {
    if (!wb || !wb->ctx) return;
    if (enabled && wb->inspector && ig_inspector_is_enabled(wb->inspector)) {
        ig_inspector_set_enabled(wb->inspector, false);
    }
    if (enabled) {
        if (!wb->ab_pin_tag_mode && wb->drawer_open && wb->drawer_tab == 0 && ig_ab_count(wb->ctx) > 0u) {
            wb->ab_pin_tag_mode = true;
        }
    } else {
        wb->ab_pin_tag_mode         = false;
        wb->reopen_review_after_pin = false;
    }
    wb->comment_mode = enabled;
    if (!enabled) {
        wb_hide_comment_hover(wb);
        wb_comments_close_composer(wb);
    } else {
        wb_comments_close_thread(wb);
        wb_comments_set_drawer_open(wb, false);
    }
    ig_sig_set_bool(wb->ctx, wb->comment_mode_sig, enabled);
    wb_sync_comment_btn_visual(wb->ctx, wb);
}

static void wb_comments_sync_route(ig_wb_t *wb, bool force_rebuild) {
    if (!wb || !wb->ctx) return;
    char cur[128];
    wb_current_route(wb, cur, sizeof(cur));
    if (force_rebuild || strcmp(cur, wb->last_route) != 0) {
        if (wb->active_thread_id != 0u) {
            wb_comment_t *ac = wb_find_comment(wb, wb->active_thread_id);
            if (!ac || !wb_routes_equal(ac->route, cur)) wb_comments_close_thread(wb);
        }
        wb_comments_rebuild_pins(wb);
    } else {
        wb_comments_position_pins(wb);
    }
}

static void wb_on_async_pin_sync(ig_ctx_t *ctx, void *payload, void *ud) {
    (void)payload;
    ig_wb_t *wb = wb_slot_resolve(ud);
    if (!wb || !wb->mounted || wb->ctx != ctx || ig_win_is_null(wb->win)) return;
    bool force_rebuild = wb->pin_sync_force_rebuild;
    bool needs_layout  = wb->pin_sync_needs_layout;
    uint32_t jump_cid  = wb->pending_jump_cid;
    wb->pin_sync_posted        = false;
    wb->pin_sync_force_rebuild = false;
    wb->pin_sync_needs_layout  = false;
    wb->pending_jump_cid       = 0u;

    if (wb->comment_count == 0u) return;

    char cur[128];
    wb_current_route(wb, cur, sizeof(cur));
    bool route_changed = (strcmp(cur, wb->last_route) != 0);
    wb->tree_change_gen++;
    if (!wb->in_layout_cb && (needs_layout || route_changed || force_rebuild)) {
        ig_frame_begin(ctx);
        ig_layout_solve(ctx, wb->win);
        ig_frame_end(ctx);
    }
    wb_comments_sync_route(wb, force_rebuild || route_changed);

    if (jump_cid != 0u) {
        for (uint32_t i = 0u; i < wb->pin_view_count; i++) {
            if (wb->pin_views[i].comment_id == jump_cid &&
                !ig_node_is_null(wb->pin_views[i].anchor_node) &&
                ig_node_is_alive(ctx, wb->pin_views[i].anchor_node)) {
                (void)ig_node_scroll_into_view(ctx, wb->pin_views[i].anchor_node, NULL);
                wb_comments_position_pins(wb);
                break;
            }
        }
        wb_comments_open_thread(wb, jump_cid);
    }
    wb->pins_need_sync_frames = 0u;
}

static void wb_schedule_pin_sync(ig_wb_t *wb, bool force_rebuild, bool needs_layout, uint32_t jump_cid) {
    if (!wb || !wb->ctx || wb->comment_count == 0u) return;
    if (force_rebuild)  wb->pin_sync_force_rebuild = true;
    if (needs_layout)   wb->pin_sync_needs_layout  = true;
    if (jump_cid != 0u) wb->pending_jump_cid       = jump_cid;
    if (!wb->pin_sync_posted) {
        void *tok = wb_slot_token(wb);
        if (tok) wb->pin_sync_posted = ig_async_post(wb->ctx, wb_on_async_pin_sync, NULL, tok);
    }
}

