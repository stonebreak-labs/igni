/* wb_ab_diff.h — A/B review state, scene-graph snapshot/diff outlines, and word-level LCS diff */
/* ==================== Native Workbench A/B Review Engine ==================== */

static uint32_t wb_ab_count_picked(const ig_ctx_t *ctx) {
    uint32_t n = ig_ab_count(ctx);
    uint32_t picked = 0u;
    for (uint32_t i = 0u; i < n; i++) {
        ig_ab_item_info_t info;
        if (ig_ab_item_info(ctx, i, &info) && info.picked_idx >= 0) picked++;
    }
    return picked;
}

static int32_t wb_ab_resolve_id_or_idx(const ig_ctx_t *ctx, const char *tok) {
    if (!ctx || !tok || !tok[0]) return -1;
    uint32_t n = ig_ab_count(ctx);
    if (n == 0u) return -1;
    for (uint32_t i = 0u; i < n; i++) {
        ig_ab_item_info_t info;
        if (ig_ab_item_info(ctx, i, &info) && strcmp(info.id, tok) == 0) return (int32_t)i;
    }
    const char *ep = NULL;
    long v = 0L;
    if (wb_parse_long(tok, &v, &ep) && ep && *ep == '\0' && v >= 0L && (uint32_t)v < n) {
        return (int32_t)v;
    }
    return -1;
}

static uint32_t wb_ab_count_option_pins(const ig_wb_t *wb, const char *ab_id, int32_t opt_idx) {
    if (!wb || !ab_id || !ab_id[0]) return 0u;
    uint32_t cnt = 0u;
    for (uint32_t i = 0u; i < wb->comment_count; i++) {
        const wb_comment_t *c = &wb->comments[i];
        if (!c->resolved && strcmp(c->ab_id, ab_id) == 0 && c->ab_option_idx == opt_idx) {
            cnt++;
        }
    }
    return cnt;
}

static void wb_ab_apply_saved(ig_wb_t *wb) {
    if (!wb || !wb->ctx || wb->ab_saved_applied) return;
    wb->ab_saved_applied = true;
    uint32_t n = ig_ab_count(wb->ctx);
    if (n == 0u || wb->ab_saved_count == 0u) return;
    for (uint32_t i = 0u; i < wb->ab_saved_count; i++) {
        const wb_ab_saved_t *sv = &wb->ab_saved[i];
        int32_t idx = wb_ab_resolve_id_or_idx(wb->ctx, sv->id);
        if (idx < 0) continue;
        if (sv->picked_idx >= 0) {
            (void)ig_ab_pick_option(wb->ctx, (uint32_t)idx, sv->picked_idx);
        }
        if (sv->selected_idx >= 0) {
            (void)ig_ab_set_option(wb->ctx, (uint32_t)idx, sv->selected_idx);
        }
    }
    if (wb->ab_saved_active_idx >= 0 && (uint32_t)wb->ab_saved_active_idx < n) {
        ig_ab_set_active_idx(wb->ctx, wb->ab_saved_active_idx);
    }
}

static void wb_ab_update_review_pill(ig_wb_t *wb) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->review_btn)) return;
    uint32_t n = ig_ab_count(wb->ctx);
    if (n == 0u) {
        ig_node_set_display(wb->ctx, wb->review_btn, IG_DISPLAY_NONE);
        return;
    }
    ig_node_set_display(wb->ctx, wb->review_btn, IG_DISPLAY_FLEX);
    uint32_t picked = wb_ab_count_picked(wb->ctx);
    bool all_picked = (picked == n);
    bool review_open = (wb->drawer_open && wb->drawer_tab == 0);

    char lbl[48], albl[96];
    snprintf(lbl, sizeof(lbl), "Review %u/%u", picked, n);
    snprintf(albl, sizeof(albl), "A/B Review mode (%u of %u items picked, Ctrl+Shift+A)", picked, n);
    ig_sig_set_str(wb->ctx, wb->review_label_sig, lbl);
    ig_a11y_set_label(wb->ctx, wb->review_btn, albl);
    ig_a11y_set_states(wb->ctx, wb->review_btn, IG_A11Y_STATE_PRESSED, review_open);

    const ig_style_t *cur_bst = ig_node_get_style(wb->ctx, wb->review_btn);
    if (!cur_bst) return;
    ig_style_t bst = *cur_bst;
    bst.bg_kind = IG_BG_SOLID;
    ig_color_tok_t fg;
    if (all_picked) {
        bst.bg_tok     = IG_TOK_SURFACE_ELEVATED;
        bst.border_tok = IG_TOK_SUCCESS_FG;
        bst.border_w   = 1.5f;
        fg             = IG_TOK_SUCCESS_FG;
    } else if (review_open) {
        bst.bg_tok     = IG_TOK_SURFACE_TINTED;
        bst.border_tok = IG_TOK_ACCENT_FG;
        bst.border_w   = 1.0f;
        fg             = IG_TOK_ACCENT_FG;
    } else {
        bst.bg_tok     = IG_TOK_SURFACE_ELEVATED;
        bst.border_tok = IG_TOK_NONE;
        bst.border_w   = 0.0f;
        fg             = IG_TOK_ACCENT_FG;
    }
    ig_node_set_style(wb->ctx, wb->review_btn, &bst);

    for (ig_node_t ch = ig_node_first_child(wb->ctx, wb->review_btn);
         !ig_node_is_null(ch);
         ch = ig_node_next_sibling(wb->ctx, ch)) {
        ig_node_set_fg_tok(wb->ctx, ch, fg);
    }
}

/* ==================== Target Lookup & Scroll-to-Target ==================== */

static bool wb_str_contains_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nlen = strlen(needle);
    for (const char *h = hay; *h; h++) {
        size_t k = 0u;
        while (k < nlen && h[k]) {
            if (tolower((unsigned char)h[k]) != tolower((unsigned char)needle[k])) break;
            k++;
        }
        if (k == nlen) return true;
    }
    return false;
}

static void wb_ab_find_scroll_walk(const ig_ctx_t *ctx, ig_node_t node, int depth,
                                   const char *needle, ig_node_t *best, int *best_score) {
    if (ig_node_is_null(node) || !ig_node_is_alive(ctx, node) || *best_score >= 200) return;
    const ig_layout_in_t *li = ig_node_get_layout(ctx, node);
    if (li && li->display == IG_DISPLAY_NONE) return;
    const ig_style_t *st = ig_node_get_style(ctx, node);
    if (st && st->opacity <= 0.01f) return;

    if (depth > 0) {
        char kind[24], role[32], label[128];
        wb_extract_node_identity(ctx, node, kind, sizeof(kind), role, sizeof(role), label, sizeof(label));
        const char *txt = (ig_node_kind(ctx, node) == IG_NODE_TEXT) ? ig_node_get_text(ctx, node) : NULL;
        int score = 0;
        if (label[0] && strcmp(label, needle) == 0)               score = 200;
        else if (txt && txt[0] && strcmp(txt, needle) == 0)       score = 190;
        else if (label[0] && wb_str_contains_ci(label, needle))   score = 120;
        else if (txt && txt[0] && wb_str_contains_ci(txt, needle)) score = 100;
        if (score > *best_score) {
            *best_score = score;
            *best       = node;
        }
    }

    for (ig_node_t ch = ig_node_first_child(ctx, node);
         !ig_node_is_null(ch);
         ch = ig_node_next_sibling(ctx, ch)) {
        wb_ab_find_scroll_walk(ctx, ch, depth + 1, needle, best, best_score);
    }
}

static ig_node_t wb_ab_find_target_node(const ig_wb_t *wb, const ig_ab_item_info_t *info) {
    if (!wb || !wb->ctx || !info) return IG_NODE_NULL;
    if (!ig_node_is_null(info->marked_node) &&
        ig_node_is_alive(wb->ctx, info->marked_node) &&
        wb_node_chain_is_visible(wb->ctx, info->marked_node, wb->stage_node)) {
        return info->marked_node;
    }
    if (info->scroll_to[0]) {
        ig_node_t best = IG_NODE_NULL;
        int best_score = 0;
        ig_node_t walk_root = ig_node_is_alive(wb->ctx, wb->stage_content) ? wb->stage_content : wb->stage_node;
        wb_ab_find_scroll_walk(wb->ctx, walk_root, 0, info->scroll_to, &best, &best_score);
        if (!ig_node_is_null(best)) return best;
    }
    return IG_NODE_NULL;
}

static void wb_ab_scroll_to_active(ig_wb_t *wb) {
    if (!wb || !wb->ctx || ig_ab_count(wb->ctx) == 0u) return;
    int32_t ai = ig_ab_active_idx(wb->ctx);
    ig_ab_item_info_t info;
    if (ai < 0 || !ig_ab_item_info(wb->ctx, (uint32_t)ai, &info)) return;
    ig_node_t target = wb_ab_find_target_node(wb, &info);
    if (!ig_node_is_null(target)) {
        (void)ig_node_scroll_into_view(wb->ctx, target, NULL);
        wb_ab_position_diff_outlines(wb);
        wb_comments_position_pins(wb);
    }
}

/* ==================== Retained Scene-Graph Snapshot & Diff Engine ==================== */

static bool wb_snap_push(wb_snap_list_t *list, const wb_snap_node_t *item) {
    if (list->count >= WB_SNAP_MAX_NODES) return false;
    if (list->count >= list->cap) {
        uint32_t ncap = list->cap ? (list->cap * 2u) : 128u;
        if (ncap > WB_SNAP_MAX_NODES) ncap = WB_SNAP_MAX_NODES;
        wb_snap_node_t *nn = (wb_snap_node_t *)realloc(list->nodes, (size_t)ncap * sizeof(wb_snap_node_t));
        if (!nn) return false;
        list->nodes = nn;
        list->cap   = ncap;
    }
    list->nodes[list->count++] = *item;
    return true;
}

static uint64_t wb_hash_mix64(uint64_t h, uint64_t v) {
    h ^= v;
    h *= 1099511628211ULL;
    return h;
}

static void wb_snap_walk(const ig_ctx_t *ctx, ig_node_t node, int depth,
                         ig_rect_t stage_r, float sum_sx, float sum_sy,
                         uint64_t parent_hash, uint32_t parent_snap_idx,
                         wb_snap_list_t *out) {
    if (ig_node_is_null(node) || !ig_node_is_alive(ctx, node) || out->count >= WB_SNAP_MAX_NODES) return;
    const ig_layout_in_t *li = ig_node_get_layout(ctx, node);
    if (li && li->display == IG_DISPLAY_NONE) return;
    const ig_style_t *st = ig_node_get_style(ctx, node);
    if (st && st->opacity <= 0.01f) return;

    const ig_layout_out_t *lo = ig_node_get_rect_out(ctx, node);
    if (!lo) return;
    ig_rect_t r = lo->rect;

    uint32_t my_snap_idx = parent_snap_idx;
    uint64_t my_hash     = parent_hash;

    if (depth > 0 && r.w > 0.5f && r.h > 0.5f) {
        wb_snap_node_t sn;
        memset(&sn, 0, sizeof(sn));
        sn.node            = node;
        sn.path_hash       = parent_hash;
        sn.parent_hash     = parent_hash;
        sn.parent_snap_idx = parent_snap_idx;
        sn.kind            = (uint8_t)ig_node_kind(ctx, node);
        ig_a11y_info_t ai;
        memset(&ai, 0, sizeof(ai));
        (void)ig_a11y_get_info(ctx, node, &ai);
        sn.role       = (uint8_t)ai.role;
        sn.has_chrome = (st != NULL) &&
                        (st->bg_kind != IG_BG_NONE || st->border_w > 0.01f ||
                         st->elev != IG_ELEV_0 || st->backdrop_blur_px > 0.01f);
        sn.cx         = (r.x - stage_r.x) + sum_sx;
        sn.cy         = (r.y - stage_r.y) + sum_sy;
        sn.w          = r.w;
        sn.h          = r.h;
        sn.style_hash = ig_ab_node_visual_hash(ctx, node);
        if (sn.kind == (uint8_t)IG_NODE_TEXT) {
            const char *txt = ig_node_get_text(ctx, node);
            if (txt && txt[0]) {
                snprintf(sn.text, sizeof(sn.text), "%s", txt);
                sn.text_hash = ig_hash_str(txt);
            }
        } else if (ai.label && ai.label[0]) {
            sn.text_hash = ig_hash_str(ai.label);
        }
        my_snap_idx = out->count;
        (void)wb_snap_push(out, &sn);
    }

    float next_sx = sum_sx + ((li && li->scroll_x) ? lo->scroll_x : 0.0f);
    float next_sy = sum_sy + ((li && li->scroll_y) ? lo->scroll_y : 0.0f);

    uint32_t vis_idx = 0u;
    for (ig_node_t ch = ig_node_first_child(ctx, node);
         !ig_node_is_null(ch);
         ch = ig_node_next_sibling(ctx, ch)) {
        if (!ig_node_is_alive(ctx, ch)) continue;
        const ig_layout_in_t *cli = ig_node_get_layout(ctx, ch);
        if (cli && cli->display == IG_DISPLAY_NONE) continue;
        uint64_t ch_hash = wb_hash_mix64(my_hash, ((uint64_t)vis_idx << 8) | (uint64_t)ig_node_kind(ctx, ch));
        wb_snap_walk(ctx, ch, depth + 1, stage_r, next_sx, next_sy, ch_hash, my_snap_idx, out);
        vis_idx++;
    }
}

static void wb_ab_capture_snapshot(const ig_wb_t *wb, wb_snap_list_t *out) {
    out->count = 0u;
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->stage_node)) return;
    ig_rect_t sr = ig_node_rect(wb->ctx, wb->stage_node);
    if (sr.w <= 1.0f || sr.h <= 1.0f) return;
    ig_node_t walk_root = ig_node_is_alive(wb->ctx, wb->stage_content) ? wb->stage_content : wb->stage_node;
    wb_snap_walk(wb->ctx, walk_root, 0, sr, 0.0f, 0.0f,
                 14695981039346656037ULL, UINT32_MAX, out);
}

static void wb_ab_set_diff_visible(ig_wb_t *wb, bool visible) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->diff_layer)) return;
    ig_node_set_display(wb->ctx, wb->diff_layer, visible ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
}

static void wb_ab_position_diff_outlines(ig_wb_t *wb) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->diff_layer)) return;
    bool show_layer = (ig_ab_count(wb->ctx) > 0u && !wb->ab_peeking && wb->drawer_tab == 0);
    ig_node_set_display(wb->ctx, wb->diff_layer, show_layer ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    if (!show_layer) return;

    ig_rect_t ob = wb_overlay_bounds(wb);
    for (uint32_t i = 0u; i < wb->diff_outline_count; i++) {
        wb_diff_outline_t *ol = &wb->diff_outlines[i];
        if (!ig_node_is_alive(wb->ctx, ol->box_node)) continue;
        ig_rect_t nr, clip_r;
        bool vis = ig_node_is_alive(wb->ctx, ol->target_node) &&
                   wb_node_visible_clip_rect(wb, ol->target_node, &nr, &clip_r);
        ig_rect_t vr = { 0.0f, 0.0f, 0.0f, 0.0f };
        if (vis) {
            const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
            float pad_x = tok ? ig_rem_px(tok, 0.38f) : 6.0f;
            float pad_y = tok ? ig_rem_px(tok, 0.26f) : 4.0f;
            ig_rect_t padded = {
                nr.x - pad_x,
                nr.y - pad_y,
                nr.w + 2.0f * pad_x,
                nr.h + 2.0f * pad_y,
            };
            vr = ig_rect_intersect(padded, clip_r);
            if (vr.w <= 2.0f || vr.h <= 2.0f) vis = false;
        }
        float lx = vr.x - ob.x;
        float ly = vr.y - ob.y;
        if (vis != ol->last_vis ||
            (vis && (fabsf(lx - ol->last_x) > 0.5f || fabsf(ly - ol->last_y) > 0.5f ||
                     fabsf(vr.w - ol->last_w) > 0.5f || fabsf(vr.h - ol->last_h) > 0.5f))) {
            ig_layout_in_t li = *ig_node_get_layout(wb->ctx, ol->box_node);
            li.display = vis ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE;
            li.pos     = IG_POS_ABSOLUTE;
            if (vis) {
                li.inset_x = ig_px(lx);
                li.inset_y = ig_px(ly);
                li.width   = ig_px(vr.w);
                li.height  = ig_px(vr.h);
            }
            ig_node_set_layout(wb->ctx, ol->box_node, &li);
            ol->last_vis = vis;
            ol->last_x   = lx;
            ol->last_y   = ly;
            ol->last_w   = vr.w;
            ol->last_h   = vr.h;
        }
    }
}

static void wb_ab_rebuild_diff_outlines(ig_wb_t *wb) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->diff_layer)) return;
    if (!ig_scope_is_null(wb->diff_scope)) {
        ig_scope_dispose(wb->ctx, wb->diff_scope);
        wb->diff_scope = IG_SCOPE_NULL;
    }
    ig_node_clear_children(wb->ctx, wb->diff_layer);
    if (wb->diff_outline_count == 0u) {
        wb_ab_position_diff_outlines(wb);
        return;
    }

    const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
    wb->diff_scope = ig_scope_create(wb->ctx, wb->ui_scope);
    ig_scope_push(wb->ctx, wb->diff_scope);
    MOUNT(wb->ctx, wb->diff_layer) {
        for (uint32_t i = 0u; i < wb->diff_outline_count; i++) {
            wb_diff_outline_t *ol = &wb->diff_outlines[i];
            ig_color_tok_t btok = IG_TOK_ACCENT_FG;
            float fill_alpha = 0.07f;
            if (ol->kind == WB_DIFF_ADDED) {
                btok = IG_TOK_SUCCESS_FG;
            } else if (ol->kind == WB_DIFF_MOVED) {
                btok = IG_TOK_WARNING_FG;
            } else if (ol->kind == WB_DIFF_SPOTLIGHT) {
                btok = IG_TOK_ACCENT_FG;
                fill_alpha = 0.04f;
            }
            ig_rgba_t tint = tok ? ig_rgba_a(ig_tok_color(tok, btok), fill_alpha)
                                 : ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
            ig_node_t box = ig_build_box(wb->ctx, &(const ig_box_t){
                                    .bg_color   = tint,
                    .border_tok = btok,
                    .border_w   = 1.5f,
                    .radius_rem = 0.38f,
            });
            ig_layout_in_t li = ig_layout_in_default();
            li.display = IG_DISPLAY_NONE;
            li.pos     = IG_POS_ABSOLUTE;
            ig_node_set_layout(wb->ctx, box, &li);
            ig_node_set_pointer_events(wb->ctx, box, IG_PE_NONE);
            ol->box_node = box;
            ol->last_vis = false;
        }
    }
    ig_scope_pop(wb->ctx);
    wb_ab_position_diff_outlines(wb);
}

static bool wb_ab_geom_changed(const wb_snap_node_t *a, const wb_snap_node_t *b) {
    float dx = fabsf(a->cx - b->cx);
    float dw = fabsf(a->w  - b->w);
    float dh = fabsf(a->h  - b->h);
    return dx > 2.0f || dw > 2.0f || dh > 2.0f;
}

static bool wb_ab_base_cache_valid(const ig_wb_t *wb, const ig_ab_item_info_t *cur, const char *cur_route) {
    if (!wb || !wb->ab_base_valid || !cur) return false;
    ig_rect_t sr = ig_node_rect(wb->ctx, wb->stage_node);
    const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
    int32_t sw = (int32_t)lroundf(sr.w);
    int32_t sh = (int32_t)lroundf(sr.h);
    int32_t rx = tok ? (int32_t)lroundf(tok->rem_px * 10.0f) : 140;
    bool    dk = tok ? tok->is_dark : true;
    int32_t pr = (int32_t)ig_theme_get_preset(wb->ctx);

    return strcmp(wb->ab_base_item_id, cur->id) == 0 &&
           strcmp(wb->ab_base_route, cur_route) == 0 &&
           wb->ab_base_stage_w == sw &&
           wb->ab_base_stage_h == sh &&
           wb->ab_base_rem_x10 == rx &&
           wb->ab_base_dark == dk &&
           wb->ab_base_preset == pr &&
           wb->ab_base_reload_gen == wb->reload_gen;
}

static void wb_ab_store_base_cache_key(ig_wb_t *wb, const ig_ab_item_info_t *cur, const char *cur_route) {
    ig_rect_t sr = ig_node_rect(wb->ctx, wb->stage_node);
    const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
    snprintf(wb->ab_base_item_id, sizeof(wb->ab_base_item_id), "%s", cur->id);
    snprintf(wb->ab_base_route, sizeof(wb->ab_base_route), "%s", cur_route);
    wb->ab_base_stage_w    = (int32_t)lroundf(sr.w);
    wb->ab_base_stage_h    = (int32_t)lroundf(sr.h);
    wb->ab_base_rem_x10    = tok ? (int32_t)lroundf(tok->rem_px * 10.0f) : 140;
    wb->ab_base_dark       = tok ? tok->is_dark : true;
    wb->ab_base_preset     = (int32_t)ig_theme_get_preset(wb->ctx);
    wb->ab_base_reload_gen = wb->reload_gen;
    wb->ab_base_valid      = true;
}

static void wb_ab_match_snapshots(const wb_snap_list_t *base, const wb_snap_list_t *cand,
                                  uint8_t *base_used, int32_t *cand_match, uint8_t *cand_diff) {
    uint32_t bn = base->count;
    uint32_t cn = cand->count;

    /* Pass 1: exact (path_hash, kind, text_hash, style_hash) */
    for (uint32_t ci = 0u; ci < cn; ci++) {
        const wb_snap_node_t *c = &cand->nodes[ci];
        for (uint32_t bi = 0u; bi < bn; bi++) {
            if (base_used[bi]) continue;
            const wb_snap_node_t *b = &base->nodes[bi];
            if (b->path_hash == c->path_hash && b->kind == c->kind &&
                b->text_hash == c->text_hash && b->style_hash == c->style_hash) {
                base_used[bi]  = 1u;
                cand_match[ci] = (int32_t)bi;
                cand_diff[ci]  = wb_ab_geom_changed(c, b) ? (uint8_t)WB_DIFF_MOVED : (uint8_t)WB_DIFF_NONE;
                break;
            }
        }
    }

    /* Pass 2: relocated unchanged text nodes */
    for (uint32_t ci = 0u; ci < cn; ci++) {
        if (cand_match[ci] >= 0) continue;
        const wb_snap_node_t *c = &cand->nodes[ci];
        if (c->kind != (uint8_t)IG_NODE_TEXT || !c->text[0]) continue;
        int32_t best_bi = -1;
        float best_d = 1e9f;
        for (uint32_t bi = 0u; bi < bn; bi++) {
            if (base_used[bi]) continue;
            const wb_snap_node_t *b = &base->nodes[bi];
            if (b->kind == c->kind && b->text_hash == c->text_hash && b->style_hash == c->style_hash) {
                float d = wb_hypot(c->cx - b->cx, c->cy - b->cy);
                if (d < best_d) { best_d = d; best_bi = (int32_t)bi; }
            }
        }
        if (best_bi >= 0) {
            base_used[best_bi] = 1u;
            cand_match[ci]     = best_bi;
            cand_diff[ci]      = wb_ab_geom_changed(c, &base->nodes[best_bi])
                               ? (uint8_t)WB_DIFF_MOVED : (uint8_t)WB_DIFF_NONE;
        }
    }

    /* Pass 3: same (path_hash, kind) -> modified or moved */
    for (uint32_t ci = 0u; ci < cn; ci++) {
        if (cand_match[ci] >= 0) continue;
        const wb_snap_node_t *c = &cand->nodes[ci];
        for (uint32_t bi = 0u; bi < bn; bi++) {
            if (base_used[bi]) continue;
            const wb_snap_node_t *b = &base->nodes[bi];
            if (b->path_hash == c->path_hash && b->kind == c->kind) {
                base_used[bi]  = 1u;
                cand_match[ci] = (int32_t)bi;
                bool mod = (b->text_hash != c->text_hash || b->style_hash != c->style_hash);
                if (mod)                             cand_diff[ci] = (uint8_t)WB_DIFF_MODIFIED;
                else if (wb_ab_geom_changed(c, b))   cand_diff[ci] = (uint8_t)WB_DIFF_MOVED;
                else                                 cand_diff[ci] = (uint8_t)WB_DIFF_NONE;
                break;
            }
        }
    }

    /* Pass 4: shifted text nodes near same band -> modified text */
    for (uint32_t ci = 0u; ci < cn; ci++) {
        if (cand_match[ci] >= 0) continue;
        const wb_snap_node_t *c = &cand->nodes[ci];
        if (c->kind != (uint8_t)IG_NODE_TEXT || !c->text[0]) continue;
        int32_t best_bi = -1;
        float best_d = 96.0f;
        for (uint32_t bi = 0u; bi < bn; bi++) {
            if (base_used[bi]) continue;
            const wb_snap_node_t *b = &base->nodes[bi];
            if (b->kind == (uint8_t)IG_NODE_TEXT && b->text[0] && b->role == c->role) {
                float d = wb_hypot(c->cx - b->cx, c->cy - b->cy);
                if (d < best_d) { best_d = d; best_bi = (int32_t)bi; }
            }
        }
        if (best_bi >= 0) {
            base_used[best_bi] = 1u;
            cand_match[ci]     = best_bi;
            cand_diff[ci]      = (uint8_t)WB_DIFF_MODIFIED;
        }
    }

    /* Pass 5: unmatched nodes are Added */
    for (uint32_t ci = 0u; ci < cn; ci++) {
        if (cand_match[ci] < 0) {
            cand_diff[ci] = (uint8_t)WB_DIFF_ADDED;
        }
    }
}

static void wb_ab_emit_diff_results(ig_wb_t *wb, const wb_snap_list_t *cand,
                                    const int32_t *cand_match, const uint8_t *cand_diff) {
    uint32_t cn = cand->count;
    uint8_t *desc_changed = (uint8_t *)calloc(cn, 1u);
    if (desc_changed) {
        for (uint32_t ci = cn; ci-- > 0u; ) {
            if (cand_diff[ci] != (uint8_t)WB_DIFF_NONE || desc_changed[ci]) {
                uint32_t p = cand->nodes[ci].parent_snap_idx;
                if (p != UINT32_MAX && p < cn) desc_changed[p] = 1u;
            }
        }
    }

    uint8_t *emit_flag = (uint8_t *)calloc(cn, 1u);
    if (emit_flag) {
        ig_rect_t sr = ig_node_rect(wb->ctx, wb->stage_node);
        for (uint32_t ci = 0u; ci < cn; ci++) {
            uint8_t dk = cand_diff[ci];
            if (dk == (uint8_t)WB_DIFF_NONE) continue;
            const wb_snap_node_t *c = &cand->nodes[ci];

            if (dk == (uint8_t)WB_DIFF_MOVED && c->kind == (uint8_t)IG_NODE_BOX) {
                if (c->w >= sr.w - 4.0f && c->h >= sr.h - 4.0f) continue;
                if (!c->has_chrome && desc_changed && desc_changed[ci]) continue;
            }

            if (dk == (uint8_t)WB_DIFF_MOVED && c->kind == (uint8_t)IG_NODE_BOX &&
                cand_match[ci] >= 0 && desc_changed && desc_changed[ci]) {
                const wb_snap_node_t *b = &wb->ab_base_snap.nodes[cand_match[ci]];
                if (fabsf(c->cx - b->cx) <= 2.0f && fabsf(c->w - b->w) <= 2.0f) {
                    continue;
                }
            }

            if (dk == (uint8_t)WB_DIFF_MOVED && c->kind == (uint8_t)IG_NODE_BOX &&
                cand_match[ci] >= 0 && c->parent_snap_idx != UINT32_MAX && c->parent_snap_idx < cn) {
                uint32_t p = c->parent_snap_idx;
                if (desc_changed && desc_changed[p] && cand_match[p] >= 0) {
                    const wb_snap_node_t *b  = &wb->ab_base_snap.nodes[cand_match[ci]];
                    const wb_snap_node_t *pc = &cand->nodes[p];
                    const wb_snap_node_t *pb = &wb->ab_base_snap.nodes[cand_match[p]];
                    float dh  = c->h  - b->h;
                    float pdh = pc->h - pb->h;
                    if (fabsf(c->cx - b->cx) <= 2.0f && fabsf(c->w - b->w) <= 2.0f &&
                        fabsf(dh - pdh) <= 2.5f && fabsf(pdh) > 2.0f) {
                        bool sib_changed = false;
                        for (uint32_t si = 0u; si < cn; si++) {
                            if (si != ci && cand->nodes[si].parent_snap_idx == p &&
                                (cand_diff[si] == (uint8_t)WB_DIFF_MODIFIED ||
                                 cand_diff[si] == (uint8_t)WB_DIFF_ADDED ||
                                 desc_changed[si])) {
                                sib_changed = true;
                                break;
                            }
                        }
                        if (sib_changed) continue;
                    }
                }
            }

            if (dk == (uint8_t)WB_DIFF_ADDED) {
                bool anc_added = false;
                uint32_t p = c->parent_snap_idx;
                while (p != UINT32_MAX && p < cn) {
                    if (cand_diff[p] == (uint8_t)WB_DIFF_ADDED) { anc_added = true; break; }
                    p = cand->nodes[p].parent_snap_idx;
                }
                if (anc_added) continue;
            }

            if (dk == (uint8_t)WB_DIFF_MOVED && cand_match[ci] >= 0) {
                const wb_snap_node_t *b = &wb->ab_base_snap.nodes[cand_match[ci]];
                float dx = c->cx - b->cx;
                float dw = c->w  - b->w,  dh = c->h  - b->h;
                bool anc_explained = false;
                uint32_t p = c->parent_snap_idx;
                while (p != UINT32_MAX && p < cn) {
                    if (emit_flag[p] == (uint8_t)WB_DIFF_MOVED && cand_match[p] >= 0) {
                        const wb_snap_node_t *pc = &cand->nodes[p];
                        const wb_snap_node_t *pb = &wb->ab_base_snap.nodes[cand_match[p]];
                        float pdx = pc->cx - pb->cx;
                        float pdw = pc->w  - pb->w, pdh = pc->h - pb->h;
                        if (fabsf(dx - pdx) <= 2.5f &&
                            (fabsf(dw) <= 2.0f || fabsf(dw - pdw) <= 2.5f) &&
                            (fabsf(dh) <= 2.0f || fabsf(dh - pdh) <= 2.5f)) {
                            anc_explained = true;
                            break;
                        }
                    }
                    p = cand->nodes[p].parent_snap_idx;
                }
                if (anc_explained) continue;
            }

            emit_flag[ci] = dk;
            if (dk == (uint8_t)WB_DIFF_MODIFIED) {
                wb->ab_diff_modified++;
                if (c->kind == (uint8_t)IG_NODE_TEXT && cand_match[ci] >= 0 &&
                    wb->ab_text_diff_count < WB_DIFF_MAX_TEXTS) {
                    const wb_snap_node_t *b = &wb->ab_base_snap.nodes[cand_match[ci]];
                    if (b->text[0] && c->text[0] && strcmp(b->text, c->text) != 0) {
                        bool dup = false;
                        for (uint32_t ti = 0u; ti < wb->ab_text_diff_count; ti++) {
                            if (strcmp(wb->ab_text_diffs[ti].old_text, b->text) == 0 &&
                                strcmp(wb->ab_text_diffs[ti].new_text, c->text) == 0) {
                                dup = true; break;
                            }
                        }
                        if (!dup) {
                            wb_text_diff_t *td = &wb->ab_text_diffs[wb->ab_text_diff_count++];
                            snprintf(td->old_text, sizeof(td->old_text), "%s", b->text);
                            snprintf(td->new_text, sizeof(td->new_text), "%s", c->text);
                        }
                    }
                }
            } else if (dk == (uint8_t)WB_DIFF_ADDED) {
                wb->ab_diff_added++;
            } else if (dk == (uint8_t)WB_DIFF_MOVED) {
                wb->ab_diff_moved++;
            }
        }

        static const uint8_t k_prio[3] = {
            (uint8_t)WB_DIFF_MODIFIED, (uint8_t)WB_DIFF_ADDED, (uint8_t)WB_DIFF_MOVED
        };
        for (int pass = 0; pass < 3 && wb->diff_outline_count < WB_DIFF_MAX_OUTLINES; pass++) {
            for (uint32_t ci = 0u; ci < cn && wb->diff_outline_count < WB_DIFF_MAX_OUTLINES; ci++) {
                if (emit_flag[ci] != k_prio[pass]) continue;
                wb_diff_outline_t *ol = &wb->diff_outlines[wb->diff_outline_count++];
                memset(ol, 0, sizeof(*ol));
                ol->target_node = cand->nodes[ci].node;
                ol->kind        = (wb_diff_kind_t)emit_flag[ci];
            }
        }
        free(emit_flag);
    }
    free(desc_changed);
}

static void wb_ab_compute_diff(ig_wb_t *wb) {
    if (!wb || !wb->ctx || wb->in_layout_cb) return;
    wb->diff_outline_count = 0u;
    wb->ab_diff_modified   = 0u;
    wb->ab_diff_added      = 0u;
    wb->ab_diff_moved      = 0u;
    wb->ab_text_diff_count = 0u;
    wb->ab_diff_summary[0] = '\0';

    uint32_t ab_n = ig_ab_count(wb->ctx);
    int32_t  ai   = ig_ab_active_idx(wb->ctx);
    ig_ab_item_info_t cur;
    if (ab_n == 0u || ai < 0 || !ig_ab_item_info(wb->ctx, (uint32_t)ai, &cur)) {
        wb_ab_rebuild_diff_outlines(wb);
        return;
    }

    char cur_route[128];
    wb_current_route(wb, cur_route, sizeof(cur_route));

    if (cur.selected_idx == 0) {
        wb_ab_capture_snapshot(wb, &wb->ab_base_snap);
        wb_ab_store_base_cache_key(wb, &cur, cur_route);
        snprintf(wb->ab_diff_summary, sizeof(wb->ab_diff_summary), "Original");
        ig_node_t tgt = wb_ab_find_target_node(wb, &cur);
        if (!ig_node_is_null(tgt)) {
            wb->diff_outlines[0].target_node = tgt;
            wb->diff_outlines[0].kind        = WB_DIFF_SPOTLIGHT;
            wb->diff_outline_count           = 1u;
        }
        wb_ab_rebuild_diff_outlines(wb);
        return;
    }

    if (!wb_ab_base_cache_valid(wb, &cur, cur_route) && !ig_sig_is_null(cur.sig)) {
        int32_t saved_opt = cur.selected_idx;
        (void)ig_ab_preview_set_now(wb->ctx, cur.sig, 0);
        ig_layout_solve(wb->ctx, wb->win);
        wb_ab_capture_snapshot(wb, &wb->ab_base_snap);
        wb_ab_store_base_cache_key(wb, &cur, cur_route);

        (void)ig_ab_preview_set_now(wb->ctx, cur.sig, saved_opt);
        ig_layout_solve(wb->ctx, wb->win);
    }

    wb_snap_list_t cand;
    memset(&cand, 0, sizeof(cand));
    wb_ab_capture_snapshot(wb, &cand);

    uint32_t bn = wb->ab_base_snap.count;
    uint32_t cn = cand.count;
    if (cn == 0u) {
        free(cand.nodes);
        snprintf(wb->ab_diff_summary, sizeof(wb->ab_diff_summary), "Matches Original");
        wb_ab_rebuild_diff_outlines(wb);
        return;
    }

    uint8_t *base_used  = (uint8_t *)calloc(bn ? bn : 1u, 1u);
    int32_t *cand_match = (int32_t *)malloc((size_t)cn * sizeof(int32_t));
    uint8_t *cand_diff  = (uint8_t *)calloc(cn, 1u);
    if (!base_used || !cand_match || !cand_diff) {
        free(base_used); free(cand_match); free(cand_diff); free(cand.nodes);
        return;
    }
    for (uint32_t ci = 0u; ci < cn; ci++) cand_match[ci] = -1;

    wb_ab_match_snapshots(&wb->ab_base_snap, &cand, base_used, cand_match, cand_diff);
    wb_ab_emit_diff_results(wb, &cand, cand_match, cand_diff);

    size_t pos = 0u;
    if (wb->ab_diff_modified > 0u) {
        pos += (size_t)snprintf(wb->ab_diff_summary + pos, sizeof(wb->ab_diff_summary) - pos,
                                "%u modified", wb->ab_diff_modified);
    }
    if (wb->ab_diff_added > 0u) {
        pos += (size_t)snprintf(wb->ab_diff_summary + pos, sizeof(wb->ab_diff_summary) - pos,
                                "%s%u added", pos ? " \xC2\xB7 " : "", wb->ab_diff_added);
    }
    if (wb->ab_diff_moved > 0u) {
        pos += (size_t)snprintf(wb->ab_diff_summary + pos, sizeof(wb->ab_diff_summary) - pos,
                                "%s%u moved/resized", pos ? " \xC2\xB7 " : "", wb->ab_diff_moved);
    }
    if (pos == 0u) {
        snprintf(wb->ab_diff_summary, sizeof(wb->ab_diff_summary), "Matches Original");
    }

    free(base_used);
    free(cand_match);
    free(cand_diff);
    free(cand.nodes);
    wb_ab_rebuild_diff_outlines(wb);
}

/* ==================== Pure-C11 Word-Level LCS Diff for Sidebar ==================== */

typedef struct {
    const char *ptr;
    uint32_t    len;
} wb_word_slice_t;

static uint32_t wb_split_words(const char *s, wb_word_slice_t *out, uint32_t max_w) {
    uint32_t n = 0u;
    const char *p = s ? s : "";
    while (*p && n < max_w) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        const char *st = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        out[n].ptr = st;
        out[n].len = (uint32_t)(p - st);
        n++;
    }
    return n;
}

static bool wb_word_eq(wb_word_slice_t a, wb_word_slice_t b) {
    return a.len == b.len && memcmp(a.ptr, b.ptr, a.len) == 0;
}

typedef struct {
    uint8_t         op; /* 0 = EQ, 1 = DEL, 2 = INS */
    wb_word_slice_t w;
} wb_diff_tok_t;

static void wb_build_word_diff(const char *old_s, const char *new_s,
                               char *out_txt, size_t out_cap,
                               ig_text_span_t *out_spans, uint32_t *out_span_count,
                               uint32_t max_spans) {
    out_txt[0] = '\0';
    *out_span_count = 0u;

    wb_word_slice_t ow[WB_DIFF_MAX_WORDS], nw[WB_DIFF_MAX_WORDS];
    uint32_t m = wb_split_words(old_s, ow, WB_DIFF_MAX_WORDS);
    uint32_t n = wb_split_words(new_s, nw, WB_DIFF_MAX_WORDS);

    uint32_t cols = n + 1u;
    uint16_t *dp = (uint16_t *)calloc((size_t)(m + 1u) * cols, sizeof(uint16_t));
    wb_diff_tok_t *ops = (wb_diff_tok_t *)malloc((size_t)(m + n + 1u) * sizeof(wb_diff_tok_t));
    if (!dp || !ops) {
        free(dp); free(ops);
        snprintf(out_txt, out_cap, "%s", new_s ? new_s : "");
        return;
    }

    for (uint32_t i = m; i > 0u; i--) {
        for (uint32_t j = n; j > 0u; j--) {
            if (wb_word_eq(ow[i - 1u], nw[j - 1u])) {
                dp[(i - 1u) * cols + (j - 1u)] = (uint16_t)(dp[i * cols + j] + 1u);
            } else {
                uint16_t a = dp[i * cols + (j - 1u)];
                uint16_t b = dp[(i - 1u) * cols + j];
                dp[(i - 1u) * cols + (j - 1u)] = (a >= b) ? a : b;
            }
        }
    }

    uint32_t oc = 0u;
    uint32_t i = 0u, j = 0u;
    while (i < m || j < n) {
        if (i < m && j < n && wb_word_eq(ow[i], nw[j])) {
            ops[oc].op = 0u; ops[oc].w = ow[i]; oc++;
            i++; j++;
        } else if (i < m && (j == n || dp[(i + 1u) * cols + j] >= dp[i * cols + (j + 1u)])) {
            ops[oc].op = 1u; ops[oc].w = ow[i]; oc++;
            i++;
        } else {
            ops[oc].op = 2u; ops[oc].w = nw[j]; oc++;
            j++;
        }
    }

    size_t pos = 0u;
    uint32_t sp_n = 0u;
    uint32_t k = 0u;
    while (k < oc && pos + 8u < out_cap) {
        uint8_t op = ops[k].op;
        uint32_t k_end = k + 1u;
        while (k_end < oc && ops[k_end].op == op) k_end++;

        if (pos > 0u && pos + 2u < out_cap) out_txt[pos++] = ' ';
        uint32_t span_start = (uint32_t)pos;
        if (op == 1u && pos + 3u < out_cap) { out_txt[pos++] = '['; out_txt[pos++] = '-'; }
        else if (op == 2u && pos + 3u < out_cap) { out_txt[pos++] = '['; out_txt[pos++] = '+'; }

        for (uint32_t t = k; t < k_end; t++) {
            if (t > k && pos + 2u < out_cap) out_txt[pos++] = ' ';
            uint32_t wlen = ops[t].w.len;
            if (pos + wlen + 6u >= out_cap) {
                if (pos + 4u < out_cap) {
                    memcpy(out_txt + pos, "...", 3u);
                    pos += 3u;
                }
                break;
            }
            memcpy(out_txt + pos, ops[t].w.ptr, wlen);
            pos += wlen;
        }
        if ((op == 1u || op == 2u) && pos + 2u < out_cap) out_txt[pos++] = ']';

        uint32_t span_len = (uint32_t)pos - span_start;
        if ((op == 1u || op == 2u) && span_len > 0u && sp_n < max_spans) {
            ig_text_span_t *sp = &out_spans[sp_n++];
            memset(sp, 0, sizeof(*sp));
            sp->start  = span_start;
            sp->len    = span_len;
            sp->fg_tok = (op == 1u) ? IG_TOK_DANGER_FG : IG_TOK_SUCCESS_FG;
            sp->bold   = (op == 2u);
        }
        k = k_end;
    }
    out_txt[pos] = '\0';
    *out_span_count = sp_n;

    free(dp);
    free(ops);
}

