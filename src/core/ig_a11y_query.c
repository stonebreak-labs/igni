#include "ig_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static void ig_a11y_json_append_escaped(ig_str_buf_t *out, const char *s) {
    ig_str_buf_append_cstr(out, "\"");
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        if (*p == '"' || *p == '\\') {
            char esc[2] = { '\\', (char)*p };
            ig_str_buf_append(out, esc, 2u);
        } else if (*p == '\n') {
            ig_str_buf_append_cstr(out, "\\n");
        } else if (*p == '\r') {
            ig_str_buf_append_cstr(out, "\\r");
        } else if (*p == '\t') {
            ig_str_buf_append_cstr(out, "\\t");
        } else if (*p < 0x20u) {
            char ubuf[8];
            snprintf(ubuf, sizeof(ubuf), "\\u%04x", (unsigned)*p);
            ig_str_buf_append_cstr(out, ubuf);
        } else {
            char ch = (char)*p;
            ig_str_buf_append(out, &ch, 1u);
        }
    }
    ig_str_buf_append_cstr(out, "\"");
}

static bool ig_node_is_hovered_in_chain(const ig_ctx_t *ctx, ig_node_t node) {
    for (uint32_t i = 0u; i < ctx->hover_chain_len; i++) {
        if (ig_node_eq(ctx->hover_chain[i], node)) return true;
    }
    return false;
}

static const char *ig_a11y_kind_name(const ig_ctx_t *ctx, uint32_t idx) {
    switch (ctx->nodes.kind[idx]) {
        case IG_NODE_TEXT:   return "text";
        case IG_NODE_ICON:   return "icon";
        case IG_NODE_IMAGE:  return "image";
        case IG_NODE_VECTOR: return "vector";
        case IG_NODE_CUSTOM: return ctx->canvas_head ? "canvas" : "custom";
        case IG_NODE_SHADER: return "shader";
        default:             return "box";
    }
}

static void ig_a11y_dump_node_rec(const ig_ctx_t *ctx, uint32_t idx, float win_w, float win_h,
                                  float parent_op, bool parent_dis, ig_str_buf_t *out) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    const ig_layout_out_t *lo = &n->layout_out[idx];
    const ig_style_hot_t *st = &n->style_hot[idx];
    const ig_rect_t r = lo->rect;
    ig_rect_t vp = { 0.0f, 0.0f, win_w, win_h };
    ig_rect_t vis = ig_rect_intersect(ig_rect_intersect(r, lo->clip_rect), vp);
    bool in_vp = (vis.w > 0.5f && vis.h > 0.5f);
    float eff_op = parent_op * st->opacity;
    uint32_t states = ig_node_a11y_states(ctx, idx);
    bool hidden = ((states & IG_A11Y_STATE_HIDDEN) != 0u) || (eff_op < 0.10f);
    bool disabled = parent_dis || ((states & IG_A11Y_STATE_DISABLED) != 0u);
    bool bg_opaque = false;
    bool bg_occludes = false;
    {
        float bg_a = 0.0f;
        const ig_style_ext_t *sx = ig_node_style_ext_ro(ctx, idx);
        if (st->bg_kind == (uint8_t)IG_BG_SOLID) {
            ig_rgba_t bgc = (st->bg_tok != (uint8_t)IG_TOK_NONE)
                          ? ig_tok_color(&ctx->tokens, (ig_color_tok_t)st->bg_tok) : st->bg_color;
            bg_a = bgc.a * eff_op;
        } else if ((st->bg_kind == (uint8_t)IG_BG_LINEAR_GRAD ||
                    st->bg_kind == (uint8_t)IG_BG_RADIAL_GRAD) && sx) {
            for (uint8_t k = 0u; k < sx->grad_stop_count && k < 4u; k++) {
                float sa = sx->grad_stops[k].color.a * eff_op;
                if (sa > bg_a) bg_a = sa;
            }
        }
        bool has_blur = (sx != NULL && sx->backdrop_blur_px > 0.5f && eff_op > 0.15f);
        bool is_media_occ = (n->kind[idx] == IG_NODE_IMAGE ||
                             n->kind[idx] == IG_NODE_SHADER ||
                             n->kind[idx] == IG_NODE_CUSTOM) && eff_op > 0.15f;
        if (bg_a >= 0.92f) bg_opaque = true;
        else if (bg_a > 0.15f || has_blur || is_media_occ) bg_occludes = true;
    }
    int paint_z = (int)st->z_index * 2 +
                  (n->layout_hot[idx].pos == (uint8_t)IG_POS_STICKY ? 1 : 0);
    const char *lbl = ig_node_a11y_label_ro(ctx, idx);
    const char *txt = ig_node_text_ro(ctx, idx);
    const char *label = lbl ? lbl : (txt ? txt : "");

    char buf[256];
    snprintf(buf, sizeof(buf),
             "{\"id\":%u,\"kind\":\"%s\",\"role\":\"%s\",\"rect\":[%.1f,%.1f,%.1f,%.1f],\"in_viewport\":%s,\"label\":",
             ig_node_from_idx(ctx, idx).raw, ig_a11y_kind_name(ctx, idx),
             ig_a11y_role_name(ig_node_a11y_role(ctx, idx)),
             (double)r.x, (double)r.y, (double)r.w, (double)r.h,
             in_vp ? "true" : "false");
    ig_str_buf_append_cstr(out, buf);
    ig_a11y_json_append_escaped(out, label);
    if (in_vp) {
        char vbuf[80];
        snprintf(vbuf, sizeof(vbuf), ",\"vis\":[%.1f,%.1f,%.1f,%.1f]",
                 (double)vis.x, (double)vis.y, (double)vis.w, (double)vis.h);
        ig_str_buf_append_cstr(out, vbuf);
    }
    if (paint_z != 0) {
        char zbuf[24];
        snprintf(zbuf, sizeof(zbuf), ",\"z\":%d", paint_z);
        ig_str_buf_append_cstr(out, zbuf);
    }
    if (hidden)      ig_str_buf_append_cstr(out, ",\"hidden\":true");
    if (disabled)    ig_str_buf_append_cstr(out, ",\"disabled\":true");
    if ((states & IG_A11Y_STATE_BUSY) != 0u) ig_str_buf_append_cstr(out, ",\"busy\":true");
    if (bg_opaque)   ig_str_buf_append_cstr(out, ",\"opaque\":true");
    if (bg_occludes) ig_str_buf_append_cstr(out, ",\"occludes\":true");
    if (n->kind[idx] == IG_NODE_TEXT) {
        const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
        if (cn) {
            ig_rgba_t fg = (cn->fg_tok != IG_TOK_NONE)
                         ? ig_tok_color(&ctx->tokens, cn->fg_tok) : cn->fg_color;
            float fga = ig_clampf(fg.a * eff_op, 0.0f, 1.0f);
            int fr = (int)(ig_clampf(fg.r, 0.0f, 1.0f) * 255.0f + 0.5f);
            int fg_g = (int)(ig_clampf(fg.g, 0.0f, 1.0f) * 255.0f + 0.5f);
            int fb = (int)(ig_clampf(fg.b, 0.0f, 1.0f) * 255.0f + 0.5f);
            float fpx = ig_tok_font_px(&ctx->tokens, cn->type_role);
            uint8_t fw = ig_type_role_weight(cn->type_role);
            char fbuf[96];
            snprintf(fbuf, sizeof(fbuf), ",\"fg\":[%d,%d,%d,%.3f],\"font_px\":%.1f,\"bold\":%s",
                     fr, fg_g, fb, (double)fga, (double)fpx, fw >= 2u ? "true" : "false");
            ig_str_buf_append_cstr(out, fbuf);
        }
    }
    {
        const ig_node_a11y_t *a = ig_node_a11y_ro(ctx, idx);
        if (a && a->href && a->href[0]) {
            ig_str_buf_append_cstr(out, ",\"href\":");
            ig_a11y_json_append_escaped(out, a->href);
        }
    }
    ig_str_buf_append_cstr(out, ",\"children\":[");

    bool first = true;
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        if (!n->alive[c] || ig_node_is_display_hidden(ctx, c)) continue;
        if (!first) ig_str_buf_append_cstr(out, ",");
        first = false;
        ig_a11y_dump_node_rec(ctx, c, win_w, win_h, eff_op, disabled, out);
    }
    ig_str_buf_append_cstr(out, "]}");
}

bool ig_a11y_dump_json(const ig_ctx_t *ctx, ig_win_t win, ig_str_buf_t *out) {
    if (!ctx || !out) return false;
    uint32_t widx = 0u, ridx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return false;
    if (!ig_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return false;
    ig_str_buf_clear(out);
    ig_a11y_dump_node_rec(ctx, ridx, ctx->wins.w[widx], ctx->wins.h[widx], 1.0f, false, out);
    return true;
}

static bool ig_str_match_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nlen = strlen(needle);
    for (const char *h = hay; *h; h++) {
        size_t i = 0u;
        while (i < nlen && h[i]) {
            unsigned char ca = (unsigned char)h[i];
            unsigned char cb = (unsigned char)needle[i];
            if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
            if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
            if (ca != cb) break;
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

static bool ig_node_is_interactive_any(const ig_ctx_t *ctx, uint32_t idx) {
    if (ig_role_is_interactive_(ig_node_a11y_role(ctx, idx))) return true;
    if ((ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_FOCUSABLE) != 0u) return true;
    for (uint32_t l = ctx->nodes.ev_head[idx]; l != IG_INVALID_IDX; l = ctx->listeners[l].next) {
        if (ctx->listeners[l].alive && !ctx->listeners[l].passive) return true;
    }
    return false;
}

static bool ig_node_matches_needle(const ig_ctx_t *ctx, uint32_t idx,
                                    const char *needle, int mode) {
    const char *lbl = ig_node_a11y_label_ro(ctx, idx);
    const char *txt = ig_node_text_ro(ctx, idx);
    if (mode == 0) {
        if (lbl && lbl[0] && strcmp(lbl, needle) == 0) return true;
        if (txt && txt[0] && strcmp(txt, needle) == 0) return true;
        return false;
    }
    if (mode == 1) {
        if (lbl && lbl[0] && strstr(lbl, needle) != NULL) return true;
        if (txt && txt[0] && strstr(txt, needle) != NULL) return true;
        return false;
    }
    if (lbl && lbl[0] && ig_str_match_ci(lbl, needle)) return true;
    if (txt && txt[0] && ig_str_match_ci(txt, needle)) return true;
    return false;
}

static bool ig_a11y_find_pass(const ig_ctx_t *ctx, uint32_t idx, const char *needle,
                               int mode, bool interactive_only, ig_node_t *out) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || ig_node_is_display_hidden(ctx, idx)) return false;
    if (ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_HIDDEN) return false;

    bool sized = (n->layout_out[idx].rect.w > 0.5f && n->layout_out[idx].rect.h > 0.5f);
    bool match = sized && ig_node_matches_needle(ctx, idx, needle, mode);
    bool inter = ig_node_is_interactive_any(ctx, idx);

    /* Visit children in reverse z/DOM order so top overlays (menus, modals, popovers) win! */
    for (uint32_t c = n->last_child[idx]; c != IG_INVALID_IDX; c = n->prev_sib[c]) {
        if (ig_a11y_find_pass(ctx, c, needle, mode, interactive_only, out)) return true;
    }
    if (match && (!interactive_only || inter)) {
        *out = ig_node_from_idx(ctx, idx);
        return true;
    }
    return false;
}

ig_node_t ig_a11y_find_by_label(const ig_ctx_t *ctx, ig_win_t win, const char *label_substr) {
    if (!ctx || !label_substr || !label_substr[0]) return IG_NODE_NULL;
    uint32_t widx = 0u, ridx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return IG_NODE_NULL;
    if (!ig_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return IG_NODE_NULL;
    ig_node_t found = IG_NODE_NULL;
    /* Priority: exact interactive -> exact any -> substr interactive -> substr any -> ci interactive -> ci any */
    for (int mode = 0; mode < 3; mode++) {
        if (ig_a11y_find_pass(ctx, ridx, label_substr, mode, true, &found)) return found;
        if (ig_a11y_find_pass(ctx, ridx, label_substr, mode, false, &found)) return found;
    }
    return IG_NODE_NULL;
}

ig_node_t ig_a11y_find_by_label_exact(const ig_ctx_t *ctx, ig_win_t win, const char *exact_label) {
    if (!ctx || !exact_label || !exact_label[0]) return IG_NODE_NULL;
    uint32_t widx = 0u, ridx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return IG_NODE_NULL;
    if (!ig_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return IG_NODE_NULL;
    ig_node_t found = IG_NODE_NULL;
    /* Exact match only: interactive first, then any visible node */
    if (ig_a11y_find_pass(ctx, ridx, exact_label, 0, true, &found)) return found;
    if (ig_a11y_find_pass(ctx, ridx, exact_label, 0, false, &found)) return found;
    return IG_NODE_NULL;
}

static bool ig_node_matches_needle_sub(const ig_ctx_t *ctx, uint32_t idx,
                                        const char *needle, int mode) {
    if (ig_node_matches_needle(ctx, idx, needle, mode)) return true;
    ig_str_buf_t sb;
    ig_str_buf_init(&sb, ctx->alloc);
    ig_collect_subtree_text_(ctx, idx, &sb);
    const char *st = ig_str_buf_cstr(&sb);
    bool ok = false;
    if (st && st[0]) {
        if (mode == 0)      ok = (strcmp(st, needle) == 0);
        else if (mode == 1) ok = (strstr(st, needle) != NULL);
        else                ok = ig_str_match_ci(st, needle);
    }
    ig_str_buf_free(&sb);
    return ok;
}

static bool ig_a11y_find_focusable_pass(const ig_ctx_t *ctx, uint32_t idx, const char *needle,
                                         int mode, bool include_subtree, ig_node_t *out) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || ig_node_is_display_hidden(ctx, idx)) return false;
    uint32_t ast = ig_node_a11y_states(ctx, idx);
    if (ast & IG_A11Y_STATE_HIDDEN) return false;

    for (uint32_t c = n->last_child[idx]; c != IG_INVALID_IDX; c = n->prev_sib[c]) {
        if (ig_a11y_find_focusable_pass(ctx, c, needle, mode, include_subtree, out)) return true;
    }
    bool sized = (n->layout_out[idx].rect.w > 0.5f && n->layout_out[idx].rect.h > 0.5f);
    bool focusable = ((ast & IG_A11Y_STATE_FOCUSABLE) != 0u) &&
                     ((ast & IG_A11Y_STATE_DISABLED) == 0u);
    bool matched = include_subtree ? ig_node_matches_needle_sub(ctx, idx, needle, mode)
                                   : ig_node_matches_needle(ctx, idx, needle, mode);
    if (sized && focusable && matched) {
        *out = ig_node_from_idx(ctx, idx);
        return true;
    }
    return false;
}

ig_node_t ig_a11y_find_focusable_by_label(const ig_ctx_t *ctx, ig_win_t win,
                                            const char *label, bool exact) {
    if (!ctx || !label || !label[0]) return IG_NODE_NULL;
    uint32_t widx = 0u, ridx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return IG_NODE_NULL;
    if (!ig_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return IG_NODE_NULL;

    ig_node_t found = IG_NODE_NULL;
    int max_mode = exact ? 1 : 3;
    for (int mode = 0; mode < max_mode; mode++) {
        if (ig_a11y_find_focusable_pass(ctx, ridx, label, mode, false, &found)) return found;
        if (ig_a11y_find_focusable_pass(ctx, ridx, label, mode, true,  &found)) return found;
    }
    /* Fallback: find matching node and walk up to nearest focusable ancestor */
    ig_node_t raw = exact ? ig_a11y_find_by_label_exact(ctx, win, label)
                           : ig_a11y_find_by_label(ctx, win, label);
    ig_node_t cur = raw;
    while (!ig_node_is_null(cur)) {
        uint32_t cidx = 0u;
        if (ig_node_resolve(ctx, cur, &cidx)) {
            uint32_t cst = ig_node_a11y_states(ctx, cidx);
            if ((cst & IG_A11Y_STATE_FOCUSABLE) && !(cst & IG_A11Y_STATE_DISABLED)) {
                return cur;
            }
        }
        cur = ig_node_parent(ctx, cur);
    }
    return raw;
}

static void ig_locators_walk(const ig_ctx_t *ctx, uint32_t idx, float win_w, float win_h,
                              const char *role_filter, uint32_t *count, ig_str_buf_t *out) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || ig_node_is_display_hidden(ctx, idx)) return;
    uint32_t a_states = ig_node_a11y_states(ctx, idx);
    if (a_states & IG_A11Y_STATE_HIDDEN) return;
    if (n->style_hot[idx].opacity <= 0.01f) return;

    const ig_node_a11y_t *a = ig_node_a11y_ro(ctx, idx);
    ig_a11y_role_t a_role = ig_node_a11y_role(ctx, idx);
    const ig_layout_out_t *lo = &n->layout_out[idx];
    ig_node_t h = ig_node_from_idx(ctx, idx);
    const char *rname = ig_a11y_role_name(a_role);
    bool inter = ig_role_is_interactive_(a_role) || ((a_states & IG_A11Y_STATE_FOCUSABLE) != 0u);
    const char *lbl = (a && a->label) ? a->label : "";
    const char *raw_txt = ig_node_text_ro(ctx, idx);
    const char *own_txt = raw_txt ? raw_txt : "";

    bool include = false;
    if (lo->rect.w > 0.5f && lo->rect.h > 0.5f) {
        if (role_filter && role_filter[0]) {
            if (strcmp(role_filter, "interactive") == 0) {
                include = inter;
            } else if (strcmp(role_filter, "all") == 0) {
                include = true;
            } else {
                include = (strcmp(rname, role_filter) == 0);
            }
        } else {
            include = inter || lbl[0] != '\0' || own_txt[0] != '\0' ||
                      (a_role != IG_A11Y_ROLE_NONE && a_role != IG_A11Y_ROLE_GROUP);
        }
    }

    if (include) {
        ig_rect_t vp = { 0.0f, 0.0f, win_w, win_h };
        ig_rect_t vis = ig_rect_intersect(ig_rect_intersect(lo->rect, lo->clip_rect), vp);
        bool in_vp = (vis.w > 0.5f && vis.h > 0.5f);
        bool disabled = (a_states & IG_A11Y_STATE_DISABLED) != 0u;
        bool focused  = ig_node_eq(ctx->focus_node, h) || ((a_states & IG_A11Y_STATE_FOCUSED) != 0u);
        bool hovered  = ig_node_is_hovered_in_chain(ctx, h);
        bool checked  = (a_states & (IG_A11Y_STATE_CHECKED | IG_A11Y_STATE_SELECTED)) != 0u;
        bool trunc    = ig_text_node_is_truncated(ctx, idx);
        const char *cname = ig_cursor_name(ig_node_effective_cursor(ctx, h));

        ig_str_buf_t txt_buf;
        ig_str_buf_init(&txt_buf, ctx->alloc);
        if (own_txt[0]) {
            ig_str_buf_set_cstr(&txt_buf, own_txt);
        } else if (inter) {
            ig_collect_subtree_text_(ctx, idx, &txt_buf);
        }
        const char *eff_label = lbl[0] ? lbl : ig_str_buf_cstr(&txt_buf);

        if (*count > 0u) ig_str_buf_append_cstr(out, ",");
        (*count)++;

        char head[192];
        snprintf(head, sizeof(head), "{\"id\":%u,\"role\":\"%s\",\"label\":", h.raw, rname);
        ig_str_buf_append_cstr(out, head);
        ig_a11y_json_append_escaped(out, eff_label);
        ig_str_buf_append_cstr(out, ",\"text\":");
        ig_a11y_json_append_escaped(out, ig_str_buf_cstr(&txt_buf));

        char tail[320];
        snprintf(tail, sizeof(tail),
                 ",\"rect\":[%.1f,%.1f,%.1f,%.1f],\"in_viewport\":%s,\"interactive\":%s,"
                 "\"disabled\":%s,\"focused\":%s,\"hovered\":%s,\"checked\":%s,"
                 "\"value\":%.4f,\"min\":%.4f,\"max\":%.4f,\"cursor\":\"%s\",\"truncated\":%s}",
                 (double)lo->rect.x, (double)lo->rect.y, (double)lo->rect.w, (double)lo->rect.h,
                 in_vp ? "true" : "false",
                 inter ? "true" : "false",
                 disabled ? "true" : "false",
                 focused ? "true" : "false",
                 hovered ? "true" : "false",
                 checked ? "true" : "false",
                 (double)(a ? a->value_num : 0.0f), (double)(a ? a->value_min : 0.0f),
                 (double)(a ? a->value_max : 0.0f),
                 cname, trunc ? "true" : "false");
        ig_str_buf_append_cstr(out, tail);
        ig_str_buf_free(&txt_buf);
    }

    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        ig_locators_walk(ctx, c, win_w, win_h, role_filter, count, out);
    }
}

bool ig_a11y_dump_locators_json(const ig_ctx_t *ctx, ig_win_t win,
                                 const char *role_filter, uint64_t layout_passes,
                                 ig_str_buf_t *out) {
    if (!ctx || !out) return false;
    uint32_t widx = 0u, ridx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return false;
    if (!ig_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return false;

    float win_w = ctx->wins.w[widx];
    float win_h = ctx->wins.h[widx];

    const ig_tooltip_mgr_t *tmgr = ig_win_tooltips_peek(ctx, win);
    bool tip_vis = tmgr ? ig_tooltip_is_visible(tmgr) : false;
    const char *tip_txt = tip_vis ? ig_tooltip_active_text(tmgr) : "";
    ig_rect_t tip_r = tip_vis ? ig_tooltip_active_rect(tmgr) : (ig_rect_t){ 0.0f, 0.0f, 0.0f, 0.0f };
    ig_node_t tip_tgt = tip_vis ? ig_tooltip_active_target(tmgr) : IG_NODE_NULL;

    ig_str_buf_t arr;
    ig_str_buf_init(&arr, ctx->alloc);
    uint32_t count = 0u;
    ig_locators_walk(ctx, ridx, win_w, win_h, role_filter, &count, &arr);

    ig_str_buf_clear(out);
    char pre[256];
    snprintf(pre, sizeof(pre),
             "{\"ok\":true,\"viewport\":[%.1f,%.1f],\"layout_passes\":%llu,"
             "\"tooltip\":{\"visible\":%s,\"text\":",
             (double)win_w, (double)win_h, (unsigned long long)layout_passes,
             tip_vis ? "true" : "false");
    ig_str_buf_append_cstr(out, pre);
    ig_a11y_json_append_escaped(out, tip_txt);

    char mid[192];
    snprintf(mid, sizeof(mid),
             ",\"rect\":[%.1f,%.1f,%.1f,%.1f],\"target_id\":%u},\"count\":%u,\"locators\":[",
             (double)tip_r.x, (double)tip_r.y, (double)tip_r.w, (double)tip_r.h,
             tip_tgt.raw, count);
    ig_str_buf_append_cstr(out, mid);
    if (arr.len > 0u) ig_str_buf_append(out, arr.data, arr.len);
    ig_str_buf_append_cstr(out, "]}");
    ig_str_buf_free(&arr);
    return true;
}

static void ig_scroll_info_walk(const ig_ctx_t *ctx, uint32_t idx, uint32_t *count, ig_str_buf_t *out) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || ig_node_is_display_hidden(ctx, idx)) return;
    if (ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_HIDDEN) return;

    const ig_layout_hot_t *li = &n->layout_hot[idx];
    const ig_layout_out_t *lo = &n->layout_out[idx];
    if ((li->flags & (IG_LH_SCROLL_X | IG_LH_SCROLL_Y)) && lo->rect.w > 0.5f && lo->rect.h > 0.5f) {
        float max_x = lo->content_w > lo->rect.w ? (lo->content_w - lo->rect.w) : 0.0f;
        float max_y = lo->content_h > lo->rect.h ? (lo->content_h - lo->rect.h) : 0.0f;
        const char *albl = ig_node_a11y_label_ro(ctx, idx);
        const char *lbl = albl ? albl : "";
        if (*count > 0u) ig_str_buf_append_cstr(out, ",");
        (*count)++;

        char buf[128];
        snprintf(buf, sizeof(buf), "{\"id\":%u,\"label\":", ig_node_from_idx(ctx, idx).raw);
        ig_str_buf_append_cstr(out, buf);
        ig_a11y_json_append_escaped(out, lbl);

        char tail[256];
        snprintf(tail, sizeof(tail),
                 ",\"rect\":[%.1f,%.1f,%.1f,%.1f],\"scroll_x\":%.1f,\"scroll_y\":%.1f,"
                 "\"max_x\":%.1f,\"max_y\":%.1f,\"content_w\":%.1f,\"content_h\":%.1f}",
                 (double)lo->rect.x, (double)lo->rect.y, (double)lo->rect.w, (double)lo->rect.h,
                 (double)lo->scroll_x, (double)lo->scroll_y,
                 (double)max_x, (double)max_y,
                 (double)lo->content_w, (double)lo->content_h);
        ig_str_buf_append_cstr(out, tail);
    }

    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        ig_scroll_info_walk(ctx, c, count, out);
    }
}

bool ig_a11y_dump_scroll_info_json(const ig_ctx_t *ctx, ig_win_t win, ig_str_buf_t *out) {
    if (!ctx || !out) return false;
    uint32_t widx = 0u, ridx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return false;
    if (!ig_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return false;

    ig_str_buf_t arr;
    ig_str_buf_init(&arr, ctx->alloc);
    uint32_t count = 0u;
    ig_scroll_info_walk(ctx, ridx, &count, &arr);

    ig_str_buf_clear(out);
    char hdr[64];
    snprintf(hdr, sizeof(hdr), "{\"ok\":true,\"count\":%u,\"containers\":[", count);
    ig_str_buf_append_cstr(out, hdr);
    if (arr.len > 0u) ig_str_buf_append(out, arr.data, arr.len);
    ig_str_buf_append_cstr(out, "]}");
    ig_str_buf_free(&arr);
    return true;
}

typedef struct {
    ig_str_buf_t ov;
    ig_str_buf_t sc;
    ig_str_buf_t zs;
    uint32_t     ov_cnt;
    uint32_t     sc_cnt;
    uint32_t     zs_cnt;
} ig_diag_acc_t;

static bool ig_diag_len_explicit_zero(uint8_t u, float v) {
    return (u == (uint8_t)IG_LEN_PX || u == (uint8_t)IG_LEN_REM || u == (uint8_t)IG_LEN_PCT) &&
           v <= 0.5f;
}

static void ig_diagnose_walk(const ig_ctx_t *ctx, uint32_t idx, uint32_t pidx,
                             bool in_overlay, ig_diag_acc_t *acc) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || ig_node_is_display_hidden(ctx, idx)) return;
    uint32_t ast = ig_node_a11y_states(ctx, idx);
    if ((ast & IG_A11Y_STATE_HIDDEN) != 0u) return;
    const ig_style_hot_t  *st = &n->style_hot[idx];
    if (st->opacity <= 0.05f) return;

    const ig_layout_hot_t *li = &n->layout_hot[idx];
    const ig_layout_out_t *lo = &n->layout_out[idx];
    ig_a11y_role_t role = ig_node_a11y_role(ctx, idx);
    const char *albl = ig_node_a11y_label_ro(ctx, idx);
    const char *txt  = ig_node_text_ro(ctx, idx);
    const char *lbl  = (albl && albl[0]) ? albl : (txt ? txt : "");
    uint32_t raw_id  = ig_node_from_idx(ctx, idx).raw;

    bool self_ov = !in_overlay && (pidx != IG_INVALID_IDX) &&
                   (li->pos == (uint8_t)IG_POS_ANCHORED || st->z_index > 0 ||
                    role == IG_A11Y_ROLE_DIALOG || role == IG_A11Y_ROLE_MENU ||
                    role == IG_A11Y_ROLE_ALERT || role == IG_A11Y_ROLE_TOOLTIP ||
                    (ast & IG_A11Y_STATE_MODAL) != 0u) &&
                   lo->rect.w > 0.5f && lo->rect.h > 0.5f;
    if (self_ov) {
        if (acc->ov_cnt++ > 0u) ig_str_buf_append_cstr(&acc->ov, ",");
        char pre[96], post[128];
        snprintf(pre, sizeof(pre), "{\"id\":%u,\"role\":\"%s\",\"label\":",
                 raw_id, ig_a11y_role_name(role));
        ig_str_buf_append_cstr(&acc->ov, pre);
        ig_a11y_json_append_escaped(&acc->ov, lbl);
        snprintf(post, sizeof(post), ",\"rect\":[%.1f,%.1f,%.1f,%.1f],\"z\":%d}",
                 (double)lo->rect.x, (double)lo->rect.y, (double)lo->rect.w, (double)lo->rect.h,
                 (int)st->z_index);
        ig_str_buf_append_cstr(&acc->ov, post);
    }

    if ((li->flags & (IG_LH_SCROLL_X | IG_LH_SCROLL_Y)) != 0u &&
        lo->rect.w > 0.5f && lo->rect.h > 0.5f) {
        float max_x = lo->content_w > lo->rect.w ? (lo->content_w - lo->rect.w) : 0.0f;
        float max_y = lo->content_h > lo->rect.h ? (lo->content_h - lo->rect.h) : 0.0f;
        if (max_x > 0.5f || max_y > 0.5f || lo->scroll_x > 0.5f || lo->scroll_y > 0.5f) {
            if (acc->sc_cnt++ > 0u) ig_str_buf_append_cstr(&acc->sc, ",");
            char pre[64], post[200];
            snprintf(pre, sizeof(pre), "{\"id\":%u,\"label\":", raw_id);
            ig_str_buf_append_cstr(&acc->sc, pre);
            ig_a11y_json_append_escaped(&acc->sc, lbl);
            snprintf(post, sizeof(post),
                     ",\"rect\":[%.1f,%.1f,%.1f,%.1f],\"scroll_y\":%.1f,\"max_y\":%.1f,"
                     "\"content_h\":%.1f,\"max_x\":%.1f}",
                     (double)lo->rect.x, (double)lo->rect.y, (double)lo->rect.w, (double)lo->rect.h,
                     (double)lo->scroll_y, (double)max_y, (double)lo->content_h, (double)max_x);
            ig_str_buf_append_cstr(&acc->sc, post);
        }
    }

    if (n->kind[idx] == IG_NODE_BOX && pidx != IG_INVALID_IDX &&
        n->layout_out[pidx].rect.w > 4.0f && n->layout_out[pidx].rect.h > 4.0f &&
        n->first_child[idx] != IG_INVALID_IDX &&
        (lo->rect.w <= 0.5f || lo->rect.h <= 0.5f)) {
        const ig_layout_ext_t *lx = ig_node_layout_ext_ro(ctx, idx);
        bool zw = (lo->rect.w <= 0.5f) && !ig_diag_len_explicit_zero(li->width_u, li->width_val) &&
                  !(lx && ig_diag_len_explicit_zero((uint8_t)ig_len_unit(lx->max_w), ig_len_val(lx->max_w)));
        bool zh = (lo->rect.h <= 0.5f) && !ig_diag_len_explicit_zero(li->height_u, li->height_val) &&
                  !(lx && ig_diag_len_explicit_zero((uint8_t)ig_len_unit(lx->max_h), ig_len_val(lx->max_h)));
        if (zw || zh) {
            if (acc->zs_cnt++ > 0u) ig_str_buf_append_cstr(&acc->zs, ",");
            char pre[96], post[96];
            snprintf(pre, sizeof(pre), "{\"id\":%u,\"role\":\"%s\",\"label\":",
                     raw_id, ig_a11y_role_name(role));
            ig_str_buf_append_cstr(&acc->zs, pre);
            ig_a11y_json_append_escaped(&acc->zs, lbl);
            snprintf(post, sizeof(post), ",\"rect\":[%.1f,%.1f,%.1f,%.1f]}",
                     (double)lo->rect.x, (double)lo->rect.y, (double)lo->rect.w, (double)lo->rect.h);
            ig_str_buf_append_cstr(&acc->zs, post);
        }
    }

    bool next_ov = in_overlay || self_ov;
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        ig_diagnose_walk(ctx, c, idx, next_ov, acc);
    }
}

bool ig_a11y_dump_diagnose_json(const ig_ctx_t *ctx, ig_win_t win,
                                 const char *route, uint64_t layout_passes,
                                 ig_str_buf_t *out) {
    if (!ctx || !out) return false;
    uint32_t widx = 0u, ridx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return false;
    if (!ig_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return false;

    ig_diag_acc_t acc;
    memset(&acc, 0, sizeof(acc));
    ig_str_buf_init(&acc.ov, ctx->alloc);
    ig_str_buf_init(&acc.sc, ctx->alloc);
    ig_str_buf_init(&acc.zs, ctx->alloc);
    ig_diagnose_walk(ctx, ridx, IG_INVALID_IDX, false, &acc);

    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ctx->alloc);
    (void)ig_audit_window(ctx, win, &rep);
    ig_str_buf_t aud;
    ig_str_buf_init(&aud, ctx->alloc);
    (void)ig_audit_write_json(&rep, &aud);
    ig_audit_report_free(&rep);

    ig_str_buf_clear(out);
    char hdr[160], mid[160];
    snprintf(hdr, sizeof(hdr), "{\"ok\":true,\"viewport\":[%.1f,%.1f],\"route\":",
             (double)ctx->wins.w[widx], (double)ctx->wins.h[widx]);
    ig_str_buf_append_cstr(out, hdr);
    ig_a11y_json_append_escaped(out, route ? route : "");
    snprintf(mid, sizeof(mid), ",\"dark\":%s,\"nodes\":%u,\"layout_passes\":%llu,\"overlays\":[",
             ctx->tokens.is_dark ? "true" : "false", ig_node_alive_count(ctx),
             (unsigned long long)layout_passes);
    ig_str_buf_append_cstr(out, mid);
    if (acc.ov.len > 0u) ig_str_buf_append(out, acc.ov.data, acc.ov.len);
    ig_str_buf_append_cstr(out, "],\"scroll\":[");
    if (acc.sc.len > 0u) ig_str_buf_append(out, acc.sc.data, acc.sc.len);
    ig_str_buf_append_cstr(out, "],\"zero_size\":[");
    if (acc.zs.len > 0u) ig_str_buf_append(out, acc.zs.data, acc.zs.len);
    ig_str_buf_append_cstr(out, "],\"audit\":");
    if (aud.len > 0u) ig_str_buf_append(out, aud.data, aud.len);
    else              ig_str_buf_append_cstr(out, "{\"ok\":true,\"issue_count\":0,\"issues\":[]}");
    {
        ig_perf_stats_t ps = ig_ctx_perf_stats(ctx);
        char pbuf[512];
        snprintf(pbuf, sizeof(pbuf),
                 ",\"perf\":{\"signal_writes\":%llu,\"effect_runs\":%llu,"
                 "\"effect_max_flush_depth\":%u,\"effect_cycle_trips\":%u,"
                 "\"nodes_created\":%llu,\"nodes_destroyed\":%llu,"
                 "\"scopes_created\":%llu,\"scopes_disposed\":%llu,"
                 "\"layout_passes\":%llu,\"layout_nodes_visited\":%llu,"
                 "\"paint_dirty_frames\":%llu,\"render_plan_rebuilds\":%llu,"
                 "\"active_frame_cbs\":%u,\"active_anims\":%u,"
                 "\"alive_signals\":%u,\"alive_effects\":%u,"
                 "\"active_list_stores\":%u,\"active_actions_pending\":%u,"
                 "\"slot_remounts_total\":%u,\"slot_remounts_recent\":%u}}",
                 (unsigned long long)ps.signal_writes, (unsigned long long)ps.effect_runs,
                 ps.effect_max_flush_depth, ps.effect_cycle_trips,
                 (unsigned long long)ps.nodes_created, (unsigned long long)ps.nodes_destroyed,
                 (unsigned long long)ps.scopes_created, (unsigned long long)ps.scopes_disposed,
                 (unsigned long long)ps.layout_passes, (unsigned long long)ps.layout_nodes_visited,
                 (unsigned long long)ps.paint_dirty_frames, (unsigned long long)ps.render_plan_rebuilds,
                 ps.active_frame_cbs, ps.active_anims,
                 ps.alive_signals, ps.alive_effects,
                 ps.active_list_stores, ps.active_actions_pending,
                 ps.slot_remounts_total, ps.slot_remounts_recent);
        ig_str_buf_append_cstr(out, pbuf);
    }

    ig_str_buf_free(&aud);
    ig_str_buf_free(&acc.zs);
    ig_str_buf_free(&acc.sc);
    ig_str_buf_free(&acc.ov);
    return true;
}
