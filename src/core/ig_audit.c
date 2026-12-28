#include "ig_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static void ig_audit_push(ig_audit_report_t *rep, ig_audit_code_t code, ig_node_t node,
                           float measured, float required, const char *detail) {
    if (rep->count >= rep->cap) {
        uint32_t ncap = rep->cap ? rep->cap * 2u : 16u;
        ig_audit_issue_t *ni = (ig_audit_issue_t *)ig_mem_realloc(
            &rep->alloc, rep->issues, (size_t)ncap * sizeof(ig_audit_issue_t));
        if (!ni) return;
        rep->issues = ni;
        rep->cap    = ncap;
    }
    ig_audit_issue_t *it = &rep->issues[rep->count++];
    it->code     = code;
    it->node     = node;
    it->measured = measured;
    it->required = required;
    snprintf(it->detail, sizeof(it->detail), "%s", detail ? detail : "");
}

static bool ig_role_is_form_control(ig_a11y_role_t role) {
    switch (role) {
        case IG_A11Y_ROLE_TEXTBOX:
        case IG_A11Y_ROLE_COMBOBOX:
        case IG_A11Y_ROLE_SLIDER:
        case IG_A11Y_ROLE_CHECKBOX:
        case IG_A11Y_ROLE_SWITCH:
        case IG_A11Y_ROLE_RADIO:
            return true;
        default:
            return false;
    }
}

static bool ig_str_has_non_ws(const char *s);

static bool ig_audit_has_labeled_group_ancestor(const ig_ctx_t *ctx, uint32_t idx) {
    uint32_t cur = ctx->nodes.parent[idx];
    uint32_t guard = 0u;
    while (cur != IG_INVALID_IDX && cur < ctx->nodes.cap && ctx->nodes.alive[cur] && guard++ < 64u) {
        if (ig_node_a11y_role(ctx, cur) == IG_A11Y_ROLE_GROUP) {
            const ig_node_a11y_t *ga = ig_node_a11y_ro(ctx, cur);
            if (ga && ig_str_has_non_ws(ga->label)) return true;
        }
        cur = ctx->nodes.parent[cur];
    }
    return false;
}

static bool ig_audit_is_generic_form_label(const char *s) {
    if (!s || !s[0]) return true;
    return strcmp(s, "Text input") == 0 ||
           strcmp(s, "Select option") == 0 ||
           strcmp(s, "Combobox") == 0 ||
           strcmp(s, "Number input") == 0 ||
           strcmp(s, "Date") == 0;
}

static bool ig_str_has_non_ws(const char *s) {
    if (!s) return false;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') return true;
    }
    return false;
}

static bool ig_tok_is_neutral_surface(uint8_t bg_tok) {
    switch ((ig_color_tok_t)bg_tok) {
        case IG_TOK_SURFACE_BASE:
        case IG_TOK_SURFACE_CARD:
        case IG_TOK_SURFACE_CARD_HOVER:
        case IG_TOK_SURFACE_ELEVATED:
        case IG_TOK_SURFACE_HIGHEST:
        case IG_TOK_SURFACE_POPOVER:
        case IG_TOK_SURFACE_HOVER:
        case IG_TOK_SURFACE_TINTED:
        case IG_TOK_SURFACE_SCRIM:
        case IG_TOK_SURFACE_CODE:
            return true;
        default:
            return false;
    }
}

static float ig_audit_cie_lstar(ig_rgba_t c) {
    float y = ig_wcag_luma(c);
    if (y <= 0.0f) return 0.0f;
    if (y >= 1.0f) return 100.0f;
    float fy = (y > 0.00885645168f) ? powf(y, 1.0f / 3.0f) : (7.787037037f * y + 16.0f / 116.0f);
    return 116.0f * fy - 16.0f;
}

static bool ig_audit_is_recessed_ctrl(const ig_ctx_t *ctx, uint32_t idx) {
    const ig_style_hot_t *st = &ctx->nodes.style_hot[idx];
    ig_a11y_role_t role = ig_node_a11y_role(ctx, idx);
    return (st->bg_kind == (uint8_t)IG_BG_SOLID) &&
           (role == IG_A11Y_ROLE_TEXTBOX || role == IG_A11Y_ROLE_COMBOBOX) &&
           (st->bg_tok == (uint8_t)IG_TOK_SURFACE_BASE);
}

static ig_rgba_t ig_audit_resolve_node_bg(const ig_ctx_t *ctx, uint32_t idx, ig_rgba_t eff_bg,
                                          const ig_tokens_t *tok) {
    const ig_style_hot_t *st = &ctx->nodes.style_hot[idx];
    const ig_style_ext_t *sx = ig_node_style_ext_ro(ctx, idx);
    ig_rgba_t cur_bg = eff_bg;
    if (st->bg_kind == (uint8_t)IG_BG_SOLID) {
        ig_rgba_t fill = (st->bg_tok != (uint8_t)IG_TOK_NONE)
                        ? ig_tok_color(tok, (ig_color_tok_t)st->bg_tok) : st->bg_color;
        fill.a *= st->opacity;
        if (fill.a > 0.01f) cur_bg = ig_rgba_over(fill, eff_bg);
    } else if ((st->bg_kind == (uint8_t)IG_BG_LINEAR_GRAD || st->bg_kind == (uint8_t)IG_BG_RADIAL_GRAD) &&
               sx && sx->grad_stop_count >= 2u) {
        uint8_t last = sx->grad_stop_count > 4u ? 3u : (uint8_t)(sx->grad_stop_count - 1u);
        ig_rgba_t fill = ig_rgba_mix(sx->grad_stops[0].color, sx->grad_stops[last].color, 0.5f);
        fill.a *= st->opacity;
        if (fill.a > 0.01f) cur_bg = ig_rgba_over(fill, eff_bg);
    }
    return cur_bg;
}

static float ig_audit_node_border_contrast(const ig_ctx_t *ctx, uint32_t idx, ig_rgba_t against_bg,
                                           const ig_tokens_t *tok) {
    const ig_style_hot_t *st = &ctx->nodes.style_hot[idx];
    if (st->border_w < 0.5f) return 0.0f;
    ig_rgba_t bd = (st->border_tok != (uint8_t)IG_TOK_NONE)
                  ? ig_tok_color(tok, (ig_color_tok_t)st->border_tok)
                  : ig_node_border_color_raw(ctx, idx);
    bd.a *= st->opacity;
    if (bd.a <= 0.01f) return 0.0f;
    return ig_wcag_contrast(ig_rgba_over(bd, against_bg), against_bg);
}

static float ig_audit_subtree_max_ui_contrast(const ig_ctx_t *ctx, uint32_t idx, ig_rgba_t eff_bg,
                                              const ig_tokens_t *tok) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || ig_node_is_display_hidden(ctx, idx)) return 0.0f;
    if (ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_HIDDEN) return 0.0f;
    const ig_style_hot_t *st = &n->style_hot[idx];
    if (st->opacity <= 0.01f) return 0.0f;

    const ig_style_ext_t *sx = ig_node_style_ext_ro(ctx, idx);
    ig_tokens_t local_tok;
    if (ctx->accent_scope_count > 0u && sx && sx->has_accent_override) {
        ig_tokens_build(&local_tok, &ctx->theme, &sx->accent_override);
        tok = &local_tok;
    }

    ig_rgba_t cur_bg = ig_audit_resolve_node_bg(ctx, idx, eff_bg, tok);
    float best = 0.0f;

    if (st->bg_kind == (uint8_t)IG_BG_SOLID) {
        ig_rgba_t fill = (st->bg_tok != (uint8_t)IG_TOK_NONE)
                        ? ig_tok_color(tok, (ig_color_tok_t)st->bg_tok) : st->bg_color;
        fill.a *= st->opacity;
        if (fill.a > 0.01f) {
            float cr = ig_wcag_contrast(ig_rgba_over(fill, eff_bg), eff_bg);
            if (cr > best) best = cr;
        }
    }
    float bcr = ig_audit_node_border_contrast(ctx, idx, eff_bg, tok);
    if (bcr > best) best = bcr;

    const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
    if (cn && n->kind[idx] == IG_NODE_ICON && cn->icon != IG_ICON_NONE) {
        ig_rgba_t fg = (cn->fg_tok != IG_TOK_NONE)
                      ? ig_tok_color(tok, cn->fg_tok) : cn->fg_color;
        fg.a *= st->opacity;
        if (fg.a > 0.01f) {
            float cr = ig_wcag_contrast(ig_rgba_over(fg, cur_bg), cur_bg);
            if (cr > best) best = cr;
        }
    }
    if (cn && n->kind[idx] == IG_NODE_VECTOR && cn->path_count > 0u) {
        ig_rgba_t vf = (cn->vec_fill_tok != (uint8_t)IG_TOK_NONE && cn->vec_fill.a > 1e-4f)
                     ? ig_tok_color(tok, (ig_color_tok_t)cn->vec_fill_tok) : cn->vec_fill;
        if (vf.a > 0.01f) {
            vf.a *= st->opacity;
            float cr = ig_wcag_contrast(ig_rgba_over(vf, cur_bg), cur_bg);
            if (cr > best) best = cr;
        }
        ig_rgba_t vs = (cn->vec_stroke_tok != (uint8_t)IG_TOK_NONE && cn->vec_stroke.a > 1e-4f)
                     ? ig_tok_color(tok, (ig_color_tok_t)cn->vec_stroke_tok) : cn->vec_stroke;
        if (vs.a > 0.01f && cn->vec_stroke_w > 0.0f) {
            vs.a *= st->opacity;
            float cr = ig_wcag_contrast(ig_rgba_over(vs, cur_bg), cur_bg);
            if (cr > best) best = cr;
        }
    }

    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        if (n->kind[c] == IG_NODE_TEXT) continue;
        float ccr = ig_audit_subtree_max_ui_contrast(ctx, c, cur_bg, tok);
        if (ccr > best) best = ccr;
    }
    return best;
}

static bool ig_a11y_is_ancestor_or_eq(const ig_ctx_t *ctx, ig_node_t anc, ig_node_t desc) {
    ig_node_t cur = desc;
    while (!ig_node_is_null(cur)) {
        if (ig_node_eq(cur, anc)) return true;
        cur = ig_node_parent(ctx, cur);
    }
    return false;
}

bool ig_a11y_check_focus_obscured(const ig_ctx_t *ctx, ig_win_t win,
                                   ig_node_t node, ig_node_t *out_obscuring_node) {
    if (out_obscuring_node) *out_obscuring_node = IG_NODE_NULL;
    uint32_t widx = 0u, nidx = 0u;
    if (!ig_win_resolve(ctx, win, &widx) || !ig_node_resolve(ctx, node, &nidx)) return false;
    if (ig_node_is_display_hidden(ctx, nidx)) return false;
    if (ig_node_a11y_states(ctx, nidx) & IG_A11Y_STATE_HIDDEN) return false;
    if (ctx->nodes.style_hot[nidx].opacity <= 0.01f) return false;

    const ig_layout_out_t *lo = &ctx->nodes.layout_out[nidx];
    ig_rect_t vp = { 0.0f, 0.0f, ctx->wins.w[widx], ctx->wins.h[widx] };
    ig_rect_t vis = ig_rect_intersect(ig_rect_intersect(lo->rect, lo->clip_rect), vp);
    if (vis.w <= 0.5f || vis.h <= 0.5f) return false;

    float ix = fminf(4.0f, vis.w * 0.2f);
    float iy = fminf(4.0f, vis.h * 0.2f);
    float pts[5][2] = {
        { vis.x + vis.w * 0.5f, vis.y + vis.h * 0.5f },
        { vis.x + ix,           vis.y + iy           },
        { vis.x + vis.w - ix,   vis.y + iy           },
        { vis.x + ix,           vis.y + vis.h - iy   },
        { vis.x + vis.w - ix,   vis.y + vis.h - iy   }
    };

    ig_node_t obs = IG_NODE_NULL;
    for (int i = 0; i < 5; i++) {
        ig_node_t hit = ig_hit_test(ctx, win, pts[i][0], pts[i][1], NULL);
        if (ig_node_is_null(hit)) return false;
        if (ig_node_eq(hit, node) ||
            ig_a11y_is_ancestor_or_eq(ctx, node, hit) ||
            ig_a11y_is_ancestor_or_eq(ctx, hit, node)) {
            return false;
        }
        if (ig_node_is_null(obs)) obs = hit;
    }
    if (out_obscuring_node) *out_obscuring_node = obs;
    return true;
}

static bool ig_subtree_has_text(const ig_ctx_t *ctx, uint32_t idx) {
    const ig_node_content_t *c = ig_node_content_ro(ctx, idx);
    if (c && c->text && c->text_len > 0u) return true;
    for (uint32_t ch = ctx->nodes.first_child[idx]; ch != IG_INVALID_IDX; ch = ctx->nodes.next_sib[ch]) {
        if (ctx->nodes.alive[ch] && ig_subtree_has_text(ctx, ch)) return true;
    }
    return false;
}

static void ig_audit_node_tag(const ig_ctx_t *ctx, uint32_t idx, char *buf, size_t cap) {
    const char *s = ig_node_a11y_label_ro(ctx, idx);
    if (!s || !s[0]) s = ig_node_text_ro(ctx, idx);
    if (s && s[0]) {
        size_t n = 0u;
        while (s[n] && s[n] != '\n' && n + 1u < cap && n < 24u) {
            buf[n] = (s[n] >= 32 && s[n] < 127) ? s[n] : ' ';
            n++;
        }
        buf[n] = '\0';
    } else {
        snprintf(buf, cap, "%s#%u", ig_a11y_role_name(ig_node_a11y_role(ctx, idx)), idx);
    }
}

static bool ig_audit_node_flow_visible(const ig_ctx_t *ctx, uint32_t idx) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx]) return false;
    if (ig_node_is_display_hidden(ctx, idx)) return false;
    if (n->layout_hot[idx].pos != (uint8_t)IG_POS_RELATIVE) return false;
    if (ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_HIDDEN) return false;
    if (n->style_hot[idx].opacity <= 0.01f) return false;
    if (ig_node_has_transform(ctx, idx)) return false;
    const ig_rect_t *r = &n->layout_out[idx].rect;
    return r->w > 0.5f && r->h > 0.5f;
}

static bool ig_audit_node_vis_rect(const ig_ctx_t *ctx, uint32_t idx, ig_rect_t vp, ig_rect_t *out_vis);

#include "ig_audit_walk.h"

static bool ig_audit_is_intentional_overlay(const ig_ctx_t *ctx, uint32_t idx) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    uint32_t cur = idx;
    uint32_t guard = 0u;
    while (cur != IG_INVALID_IDX && cur < n->cap && n->alive[cur] && guard++ < 128u) {
        ig_a11y_role_t role = ig_node_a11y_role(ctx, cur);
        uint32_t st = ig_node_a11y_states(ctx, cur);
        if (role == IG_A11Y_ROLE_DIALOG || role == IG_A11Y_ROLE_MENU ||
            role == IG_A11Y_ROLE_TOOLTIP || role == IG_A11Y_ROLE_ALERT ||
            (st & IG_A11Y_STATE_MODAL) != 0u ||
            n->style_hot[cur].bg_tok == (uint8_t)IG_TOK_SURFACE_SCRIM ||
            n->style_hot[cur].z_index >= 500) {
            return true;
        }
        cur = n->parent[cur];
    }
    return false;
}

static bool ig_audit_node_vis_rect(const ig_ctx_t *ctx, uint32_t idx, ig_rect_t vp, ig_rect_t *out_vis) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    uint32_t chain[128];
    uint32_t clen = 0u;
    bool has_sticky = false;
    uint32_t cur = idx;
    while (cur != IG_INVALID_IDX && cur < n->cap && clen < 128u) {
        if (!n->alive[cur] || ig_node_is_display_hidden(ctx, cur)) return false;
        if (ig_node_a11y_states(ctx, cur) & IG_A11Y_STATE_HIDDEN) return false;
        if (n->style_hot[cur].opacity <= 0.01f) return false;
        if (ctx->sticky_offset_fn && n->layout_hot[cur].pos == (uint8_t)IG_POS_STICKY) {
            has_sticky = true;
        }
        chain[clen++] = cur;
        cur = n->parent[cur];
    }
    const ig_layout_out_t *lo = &n->layout_out[idx];
    if (lo->rect.w <= 0.5f || lo->rect.h <= 0.5f) return false;
    ig_rect_t r = lo->rect;
    ig_rect_t eff_clip = lo->clip_rect;
    if (has_sticky) {
        float acc_dx = 0.0f, acc_dy = 0.0f;
        eff_clip = vp;
        for (uint32_t i = clen; i > 0u; i--) {
            uint32_t ci = chain[i - 1u];
            if (n->layout_hot[ci].pos == (uint8_t)IG_POS_STICKY) {
                float sx = 0.0f, sy = 0.0f;
                ig_node_sticky_offset(ctx, ci, &sx, &sy);
                acc_dx += sx;
                acc_dy += sy;
            }
            ig_rect_t cr = n->layout_out[ci].rect;
            cr.x += acc_dx;
            cr.y += acc_dy;
            if (i > 1u) {
                if (n->layout_hot[ci].flags & (IG_LH_SCROLL_X | IG_LH_SCROLL_Y | IG_LH_CLIP_OVERFLOW)) {
                    eff_clip = ig_rect_intersect(eff_clip, cr);
                }
            } else {
                r = cr;
            }
        }
    }
    ig_rect_t vis = ig_rect_intersect(ig_rect_intersect(r, eff_clip), vp);
    if (vis.w <= 0.5f || vis.h <= 0.5f) return false;
    if (out_vis) *out_vis = vis;
    return true;
}

static void ig_audit_collect_abs_and_focusables(const ig_ctx_t *ctx, uint32_t idx, ig_rect_t vp,
                                                 uint32_t *abs_arr, uint32_t *abs_cnt, uint32_t abs_cap,
                                                 uint32_t *foc_arr, uint32_t *foc_cnt, uint32_t foc_cap) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || ig_node_is_display_hidden(ctx, idx)) return;
    uint32_t st = ig_node_a11y_states(ctx, idx);
    if (st & IG_A11Y_STATE_HIDDEN) return;
    if (n->style_hot[idx].opacity <= 0.01f) return;

    ig_rect_t vis = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (ig_audit_node_vis_rect(ctx, idx, vp, &vis)) {
        if (n->layout_hot[idx].pos == (uint8_t)IG_POS_ABSOLUTE &&
            n->style_hot[idx].pointer_events != (uint8_t)IG_PE_NONE &&
            !ig_audit_is_intentional_overlay(ctx, idx)) {
            if (*abs_cnt < abs_cap) abs_arr[(*abs_cnt)++] = idx;
        }
        bool is_foc = ((st & IG_A11Y_STATE_FOCUSABLE) != 0u) && ((st & IG_A11Y_STATE_DISABLED) == 0u);
        bool is_int = ig_role_is_interactive_(ig_node_a11y_role(ctx, idx));
        if (is_foc && is_int && !ig_audit_is_intentional_overlay(ctx, idx)) {
            if (*foc_cnt < foc_cap) foc_arr[(*foc_cnt)++] = idx;
        }
    }

    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        ig_audit_collect_abs_and_focusables(ctx, c, vp, abs_arr, abs_cnt, abs_cap, foc_arr, foc_cnt, foc_cap);
    }
}

static void ig_audit_theme_ladder(const ig_ctx_t *ctx, ig_node_t root_node, ig_audit_report_t *rep) {
    const ig_tokens_t *tok = &ctx->tokens;
    if (tok->high_contrast) return; /* HC intentionally uses pure #000/#fff surfaces + strong borders */
    float l_base = ig_audit_cie_lstar(tok->surface_base);
    float l_card = ig_audit_cie_lstar(tok->surface_card);
    float l_elev = ig_audit_cie_lstar(tok->surface_elevated);
    float l_high = ig_audit_cie_lstar(tok->surface_highest);
    float l_pop  = ig_audit_cie_lstar(tok->surface_popover);
    float l_code = ig_audit_cie_lstar(tok->surface_code);
    float l_dark = ig_audit_cie_lstar(ctx->theme.bg_dark);
    char msg[128];

    if (tok->is_dark) {
        float d_bc = l_card - l_base;
        if (d_bc + 0.02f < 2.0f) {
            snprintf(msg, sizeof(msg),
                     "Dark theme ladder: surface_card (L*=%.2f) - surface_base (L*=%.2f) = %.2f < 2.0",
                     (double)l_card, (double)l_base, (double)d_bc);
            ig_audit_push(rep, IG_AUDIT_THEME_LADDER, root_node, d_bc, 2.0f, msg);
        }
        float d_ce = l_elev - l_card;
        if (d_ce + 0.02f < 2.0f) {
            snprintf(msg, sizeof(msg),
                     "Dark theme ladder: surface_elevated (L*=%.2f) - surface_card (L*=%.2f) = %.2f < 2.0",
                     (double)l_elev, (double)l_card, (double)d_ce);
            ig_audit_push(rep, IG_AUDIT_THEME_LADDER, root_node, d_ce, 2.0f, msg);
        }
        float d_eh = l_high - l_elev;
        if (d_eh + 0.02f < 2.0f) {
            snprintf(msg, sizeof(msg),
                     "Dark theme ladder: surface_highest (L*=%.2f) - surface_elevated (L*=%.2f) = %.2f < 2.0",
                     (double)l_high, (double)l_elev, (double)d_eh);
            ig_audit_push(rep, IG_AUDIT_THEME_LADDER, root_node, d_eh, 2.0f, msg);
        }
    } else {
        float d_cb = l_card - l_base;
        if (d_cb + 0.02f < 2.0f) {
            snprintf(msg, sizeof(msg),
                     "Light theme ladder: surface_card (L*=%.2f) - surface_base (L*=%.2f) = %.2f < 2.0",
                     (double)l_card, (double)l_base, (double)d_cb);
            ig_audit_push(rep, IG_AUDIT_THEME_LADDER, root_node, d_cb, 2.0f, msg);
        }
        float d_be = l_base - l_elev;
        if (d_be + 0.02f < 2.0f) {
            snprintf(msg, sizeof(msg),
                     "Light theme ladder: surface_base (L*=%.2f) - surface_elevated (L*=%.2f) = %.2f < 2.0",
                     (double)l_base, (double)l_elev, (double)d_be);
            ig_audit_push(rep, IG_AUDIT_THEME_LADDER, root_node, d_be, 2.0f, msg);
        }
        float d_eh = l_elev - l_high;
        if (d_eh + 0.02f < 2.0f) {
            snprintf(msg, sizeof(msg),
                     "Light theme ladder: surface_elevated (L*=%.2f) - surface_highest (L*=%.2f) = %.2f < 2.0",
                     (double)l_elev, (double)l_high, (double)d_eh);
            ig_audit_push(rep, IG_AUDIT_THEME_LADDER, root_node, d_eh, 2.0f, msg);
        }
    }

    float d_pc = fabsf(l_pop - l_card);
    if (d_pc + 0.02f < 1.5f) {
        snprintf(msg, sizeof(msg),
                 "Theme ladder: |surface_popover (L*=%.2f) - surface_card (L*=%.2f)| = %.2f < 1.5",
                 (double)l_pop, (double)l_card, (double)d_pc);
        ig_audit_push(rep, IG_AUDIT_THEME_LADDER, root_node, d_pc, 1.5f, msg);
    }

    if (l_dark >= l_base - 0.01f) {
        snprintf(msg, sizeof(msg),
                 "Theme ladder: recessed bg_dark (L*=%.2f) must be strictly darker than surface_base (L*=%.2f)",
                 (double)l_dark, (double)l_base);
        ig_audit_push(rep, IG_AUDIT_THEME_LADDER, root_node, l_dark, l_base, msg);
    }

    if (!tok->high_contrast) {
        float d_code = l_base - l_code;
        if (d_code + 0.02f < 3.0f) {
            snprintf(msg, sizeof(msg),
                     "Theme ladder: recessed surface_code (L*=%.2f) must sit >= 3.0 L* below surface_base (L*=%.2f, dL*=%.2f)",
                     (double)l_code, (double)l_base, (double)d_code);
            ig_audit_push(rep, IG_AUDIT_THEME_LADDER, root_node, d_code, 3.0f, msg);
        }
    }
}

bool ig_audit_window(const ig_ctx_t *ctx, ig_win_t win, ig_audit_report_t *rep) {
    if (!ctx || !rep) return false;
    rep->count         = 0u;
    rep->nodes_checked = 0u;
    uint32_t widx = 0u, ridx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return false;
    if (!ig_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return false;

    /* Once per window audit: verify CIE L* surface ladder invariants */
    ig_audit_theme_ladder(ctx, ctx->wins.root[widx], rep);

    ig_rgba_t base_bg = ctx->tokens.surface_base;
    base_bg.a = 1.0f;
    uint8_t prev_heading = 0u;
    ig_rect_t no_portal = { 0.0f, 0.0f, 0.0f, 0.0f };
    ig_audit_clip_t root_clip = { 0 };
    root_clip.win_w    = ctx->wins.w[widx];
    root_clip.clip_r_x = ctx->wins.w[widx];
    ig_audit_walk(ctx, ridx, IG_INVALID_IDX, &ctx->tokens, root_clip,
                   base_bg, false, false, false, false, no_portal, false, false,
                   false, false, false, &prev_heading, rep);

    /* WCAG 2.4.11 Focus Not Obscured: check active live focus node against higher-z unrelated overlays */
    ig_node_t obscured_focus = IG_NODE_NULL;
    if (ig_node_is_alive(ctx, ctx->focus_node)) {
        uint32_t fidx = 0u;
        if (ig_node_resolve(ctx, ctx->focus_node, &fidx) &&
            ctx->nodes.window_idx[fidx] == (uint16_t)widx) {
            ig_node_t obs = IG_NODE_NULL;
            if (ig_a11y_check_focus_obscured(ctx, win, ctx->focus_node, &obs)) {
                uint32_t oidx = 0u;
                char ftag[32], otag[32], msg[128];
                ig_audit_node_tag(ctx, fidx, ftag, sizeof(ftag));
                if (ig_node_resolve(ctx, obs, &oidx)) ig_audit_node_tag(ctx, oidx, otag, sizeof(otag));
                else snprintf(otag, sizeof(otag), "overlay");
                snprintf(msg, sizeof(msg), "Focused node '%s' completely obscured by '%s' (WCAG 2.4.11)",
                         ftag, otag);
                ig_audit_push(rep, IG_AUDIT_FOCUS_OBSCURED, ctx->focus_node, 0.0f, 1.0f, msg);
                obscured_focus = ctx->focus_node;
            }
        }
    }

    /* Non-scrim IG_POS_ABSOLUTE sibling/dock overlapping visible focusable interactive controls */
    {
        ig_rect_t vp = { 0.0f, 0.0f, ctx->wins.w[widx], ctx->wins.h[widx] };
        uint32_t abs_arr[256];
        uint32_t foc_arr[512];
        uint32_t abs_cnt = 0u, foc_cnt = 0u;
        ig_audit_collect_abs_and_focusables(ctx, ridx, vp, abs_arr, &abs_cnt, 256u, foc_arr, &foc_cnt, 512u);

        for (uint32_t fi = 0u; fi < foc_cnt; fi++) {
            uint32_t b = foc_arr[fi];
            ig_node_t hb = ig_node_from_idx(ctx, b);
            if (!ig_node_is_null(obscured_focus) && ig_node_eq(hb, obscured_focus)) continue;
            ig_rect_t vb = { 0.0f, 0.0f, 0.0f, 0.0f };
            if (!ig_audit_node_vis_rect(ctx, b, vp, &vb)) continue;

            for (uint32_t ai = 0u; ai < abs_cnt; ai++) {
                uint32_t a = abs_arr[ai];
                ig_node_t ha = ig_node_from_idx(ctx, a);
                if (ig_a11y_is_ancestor_or_eq(ctx, ha, hb) || ig_a11y_is_ancestor_or_eq(ctx, hb, ha)) continue;

                ig_rect_t va = { 0.0f, 0.0f, 0.0f, 0.0f };
                if (!ig_audit_node_vis_rect(ctx, a, vp, &va)) continue;
                ig_rect_t ov = ig_rect_intersect(va, vb);
                if (ov.w <= 2.0f || ov.h <= 2.0f) continue;

                float mx = ov.x + ov.w * 0.5f;
                float my = ov.y + ov.h * 0.5f;
                ig_node_t hit = ig_hit_test(ctx, win, mx, my, NULL);
                if (!ig_node_is_null(hit) && ig_a11y_is_ancestor_or_eq(ctx, ha, hit)) {
                    uint32_t hidx = 0u;
                    if (ig_node_resolve(ctx, hit, &hidx) && ig_audit_is_intentional_overlay(ctx, hidx)) continue;
                    char ta[32], tb[32], msg[128];
                    ig_audit_node_tag(ctx, a, ta, sizeof(ta));
                    ig_audit_node_tag(ctx, b, tb, sizeof(tb));
                    snprintf(msg, sizeof(msg), "Absolute element '%s' obscures control '%s' (%.1fx%.1fpx)",
                             ta, tb, (double)ov.w, (double)ov.h);
                    ig_audit_push(rep, IG_AUDIT_SIBLING_OVERLAP, hb, fminf(ov.w, ov.h), 2.0f, msg);
                    break;
                }
            }
        }
    }
    return rep->count == 0u;
}

/* ==================== Hostile Dynamic-Text Stress Auditor ==================== */

typedef struct {
    uint32_t idx;
    char    *orig_text;
    uint32_t orig_len;
} ig_stress_saved_t;

static bool ig_audit_is_dynamic_text(const ig_ctx_t *ctx, uint32_t idx) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx]) return false;
    if (ctx->nodes.kind[idx] != IG_NODE_TEXT) return false;
    const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
    if (!cn || cn->fixed_box) return false;
    if ((cn->text_dyn_flags & (IG_TEXT_DYN_PLACEHOLDER | IG_TEXT_DYN_INPUT_FIXED)) != 0u) return false;
    return (cn->text_dyn_flags & (IG_TEXT_DYN_BOUND | IG_TEXT_DYN_RUNTIME)) != 0u;
}

static bool ig_audit_subtree_has_dynamic_text(const ig_ctx_t *ctx, uint32_t idx) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx]) return false;
    if (ig_audit_is_dynamic_text(ctx, idx)) return true;
    for (uint32_t c = ctx->nodes.first_child[idx]; c != IG_INVALID_IDX; c = ctx->nodes.next_sib[c]) {
        if (ig_audit_subtree_has_dynamic_text(ctx, c)) return true;
    }
    return false;
}

static void ig_audit_collect_vis_dyn_text(const ig_ctx_t *ctx, uint32_t idx,
                                          ig_stress_saved_t **arr, uint32_t *cnt, uint32_t *cap) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || ig_node_is_display_hidden(ctx, idx)) return;
    if (ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_HIDDEN) return;
    if (n->style_hot[idx].opacity <= 0.01f) return;

    if (ig_audit_is_dynamic_text(ctx, idx)) {
        const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
        if (*cnt >= *cap) {
            uint32_t ncap = *cap ? (*cap * 2u) : 32u;
            ig_stress_saved_t *na = (ig_stress_saved_t *)ig_mem_realloc(
                &ctx->alloc, *arr, (size_t)ncap * sizeof(ig_stress_saved_t));
            if (!na) return;
            *arr = na;
            *cap = ncap;
        }
        ig_stress_saved_t *sv = &(*arr)[(*cnt)++];
        sv->idx       = idx;
        sv->orig_len  = (cn && cn->text) ? cn->text_len : 0u;
        sv->orig_text = (cn && cn->text && sv->orig_len > 0u)
                      ? ig_strndup_alloc(&ctx->alloc, cn->text, sv->orig_len)
                      : NULL;
    }

    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        ig_audit_collect_vis_dyn_text(ctx, c, arr, cnt, cap);
    }
}

static void ig_audit_check_unbounded_overlays(const ig_ctx_t *ctx, uint32_t idx,
                                              ig_audit_report_t *rep) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx]) return;

    const ig_layout_hot_t *li = &n->layout_hot[idx];
    ig_a11y_role_t role = ig_node_a11y_role(ctx, idx);
    bool is_floating = (li->pos == (uint8_t)IG_POS_ANCHORED) ||
                       (role == IG_A11Y_ROLE_DIALOG) ||
                       (role == IG_A11Y_ROLE_MENU);
    if (is_floating && ig_audit_subtree_has_dynamic_text(ctx, idx)) {
        const ig_layout_ext_t *lx = ig_node_layout_ext_ro(ctx, idx);
        bool def_w = (li->width_u == (uint8_t)IG_LEN_PX ||
                      li->width_u == (uint8_t)IG_LEN_REM ||
                      li->width_u == (uint8_t)IG_LEN_PCT);
        bool def_mw = (lx != NULL && (ig_len_unit(lx->max_w) == IG_LEN_PX ||
                                      ig_len_unit(lx->max_w) == IG_LEN_REM ||
                                      ig_len_unit(lx->max_w) == IG_LEN_PCT));
        if (!def_w && !def_mw) {
            char tag[32], msg[128];
            ig_audit_node_tag(ctx, idx, tag, sizeof(tag));
            snprintf(msg, sizeof(msg),
                     "Floating overlay '%s' has dynamic text descendant without explicit max_w or width cap",
                     tag);
            ig_audit_push(rep, IG_AUDIT_OVERLAY_UNBOUNDED, ig_node_from_idx(ctx, idx),
                          n->layout_out[idx].rect.w, 1.0f, msg);
        }
    }

    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        ig_audit_check_unbounded_overlays(ctx, c, rep);
    }
}

bool ig_audit_stress_text_window(ig_ctx_t *ctx, ig_win_t win, ig_audit_report_t *rep) {
    if (!ctx || !rep) return false;
    rep->count         = 0u;
    rep->nodes_checked = 0u;
    uint32_t widx = 0u, ridx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return false;
    if (!ig_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return false;

    static const char k_stress_text[] =
        "https://stonebreak.dev/orgs/stonebreak-labs/repos/multicast-chromium-extremely-long-unbroken-tab-title-segment"
        " \xE2\x80\x94 Live telemetry stream status update exceeding narrow drawer bounds";
    const size_t stress_len = sizeof(k_stress_text) - 1u;

    ig_stress_saved_t *saved = NULL;
    uint32_t saved_cnt = 0u, saved_cap = 0u;
    ig_audit_collect_vis_dyn_text(ctx, ridx, &saved, &saved_cnt, &saved_cap);

    for (uint32_t i = 0u; i < saved_cnt; i++) {
        ig_node_set_text_raw_n_(ctx, saved[i].idx, k_stress_text, stress_len);
    }
    if (saved_cnt > 0u) {
        ig_layout_solve(ctx, win);
    }

    (void)ig_audit_window(ctx, win, rep);
    ig_audit_check_unbounded_overlays(ctx, ridx, rep);

    for (uint32_t i = 0u; i < saved_cnt; i++) {
        ig_node_set_text_raw_n_(ctx, saved[i].idx,
                                saved[i].orig_text ? saved[i].orig_text : "",
                                saved[i].orig_len);
        ig_mem_free(&ctx->alloc, saved[i].orig_text);
    }
    ig_mem_free(&ctx->alloc, saved);
    if (saved_cnt > 0u) {
        ig_layout_solve(ctx, win);
    }
    return rep->count == 0u;
}

const char *ig_audit_code_name(ig_audit_code_t code) {
    switch (code) {
        case IG_AUDIT_OVERFLOW_X:          return "OVERFLOW_X";
        case IG_AUDIT_CONTRAST_LOW:        return "CONTRAST_LOW";
        case IG_AUDIT_HIT_TARGET_SMALL:    return "HIT_TARGET_SMALL";
        case IG_AUDIT_A11Y_LABEL_EMPTY:    return "A11Y_LABEL_EMPTY";
        case IG_AUDIT_ARTWORK_DIMMED:      return "ARTWORK_DIMMED";
        case IG_AUDIT_FOCUS_OUT_OF_VIEW:   return "FOCUS_OUT_OF_VIEW";
        case IG_AUDIT_CHILD_OVERFLOW_X:    return "CHILD_OVERFLOW_X";
        case IG_AUDIT_CHILD_OVERFLOW_Y:    return "CHILD_OVERFLOW_Y";
        case IG_AUDIT_TEXT_OVERFLOW:       return "TEXT_OVERFLOW";
        case IG_AUDIT_SIBLING_OVERLAP:     return "SIBLING_OVERLAP";
        case IG_AUDIT_NON_TEXT_CONTRAST:   return "NON_TEXT_CONTRAST";
        case IG_AUDIT_FOCUS_RING_CONTRAST: return "FOCUS_RING_CONTRAST";
        case IG_AUDIT_FOCUS_OBSCURED:      return "FOCUS_OBSCURED";
        case IG_AUDIT_HEADING_ORDER:       return "HEADING_ORDER";
        case IG_AUDIT_DUPLICATE_LABEL:     return "DUPLICATE_LABEL";
        case IG_AUDIT_SURFACE_UNSEPARATED: return "SURFACE_UNSEPARATED";
        case IG_AUDIT_CARD_CRAFT:          return "CARD_CRAFT";
        case IG_AUDIT_THEME_LADDER:        return "THEME_LADDER";
        case IG_AUDIT_FORM_LABEL_UNBOUND:       return "FORM_LABEL_UNBOUND";
        case IG_AUDIT_IMAGE_ALT_MISSING:        return "IMAGE_ALT_MISSING";
        case IG_AUDIT_OVERLAY_UNBOUNDED:        return "OVERLAY_UNBOUNDED";
        case IG_AUDIT_TICK_REMOUNT:             return "TICK_REMOUNT";
        case IG_AUDIT_CLICK_CANCELLED:          return "CLICK_CANCELLED";
        case IG_AUDIT_TICK_LAYOUT_THRASH:       return "TICK_LAYOUT_THRASH";
        case IG_AUDIT_SHADER_BACKDROP_CONTRAST: return "SHADER_BACKDROP_CONTRAST";
        case IG_AUDIT_BLANK_VECTOR_CANVAS:      return "BLANK_VECTOR_CANVAS";
        case IG_AUDIT_ZERO_SIZE_CONTENT:        return "ZERO_SIZE_CONTENT";
        case IG_AUDIT_FIT_POPOUT_SCROLL:        return "FIT_POPOUT_SCROLL";
        case IG_AUDIT_IMAGE_BLUR_NO_MIPMAP:     return "IMAGE_BLUR_NO_MIPMAP";
        default:                                return "UNKNOWN";
    }
}

/* ==================== Pure-C11 JSON Serializers ==================== */

static void ig_json_append_escaped(ig_str_buf_t *out, const char *s) {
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

bool ig_audit_write_json(const ig_audit_report_t *rep, ig_str_buf_t *out) {
    if (!rep || !out) return false;
    ig_str_buf_clear(out);
    char hdr[128];
    snprintf(hdr, sizeof(hdr), "{\"ok\":%s,\"nodes_checked\":%u,\"issue_count\":%u,\"issues\":[",
             rep->count == 0u ? "true" : "false", rep->nodes_checked, rep->count);
    ig_str_buf_append_cstr(out, hdr);
    for (uint32_t i = 0; i < rep->count; i++) {
        const ig_audit_issue_t *it = &rep->issues[i];
        if (i > 0u) ig_str_buf_append_cstr(out, ",");
        char item[160];
        snprintf(item, sizeof(item), "{\"code\":\"%s\",\"node\":%u,\"measured\":%.2f,\"required\":%.2f,\"detail\":",
                 ig_audit_code_name(it->code), it->node.raw, (double)it->measured, (double)it->required);
        ig_str_buf_append_cstr(out, item);
        ig_json_append_escaped(out, it->detail);
        ig_str_buf_append_cstr(out, "}");
    }
    ig_str_buf_append_cstr(out, "]}");
    return true;
}
