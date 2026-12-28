#ifndef IG_AUDIT_WALK_H
#define IG_AUDIT_WALK_H

typedef struct {
    float win_w;
    float clip_r_x;
    bool  has_input_box;
    bool  input_scroll_x;
    bool  input_scroll_y;
    bool  input_disabled;
    bool  input_in_outer_scroll_x;
    float input_inner_r_x;
    float input_inner_b_y;
    float input_outer_h;
} ig_audit_clip_t;

static bool ig_audit_len_is_explicit_zero(uint8_t u, float v) {
    return (u == (uint8_t)IG_LEN_PX || u == (uint8_t)IG_LEN_REM || u == (uint8_t)IG_LEN_PCT) &&
           v <= 0.5f;
}

static float ig_audit_max_flow_descendant_dim(const ig_ctx_t *ctx, uint32_t idx,
                                              bool check_h, int depth) {
    if (depth > 4) return 0.0f;
    const ig_nodes_soa_t *n = &ctx->nodes;
    float best = 0.0f;
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        if (!n->alive[c] || ig_node_is_display_hidden(ctx, c)) continue;
        if ((ig_node_a11y_states(ctx, c) & IG_A11Y_STATE_HIDDEN) != 0u) continue;
        if (n->style_hot[c].opacity <= 0.05f) continue;
        if (n->layout_hot[c].pos != (uint8_t)IG_POS_RELATIVE) continue;
        const ig_layout_out_t *clo = &n->layout_out[c];
        if (clo->rect.w > 4.0f && clo->rect.h > 4.0f) {
            float d = check_h ? clo->rect.h : clo->rect.w;
            if (d > best) best = d;
        }
        float sub = ig_audit_max_flow_descendant_dim(ctx, c, check_h, depth + 1);
        if (sub > best) best = sub;
    }
    return best;
}

static void ig_audit_check_collapse_and_popout(const ig_ctx_t *ctx, uint32_t idx, uint32_t pidx,
                                               ig_audit_clip_t clip, bool has_portal_bounds,
                                               ig_rect_t portal_r, bool has_xf, bool is_disabled,
                                               ig_audit_report_t *rep) {
    if (has_xf || is_disabled) return;
    const ig_nodes_soa_t  *n  = &ctx->nodes;
    const ig_layout_hot_t *li = &n->layout_hot[idx];
    const ig_layout_out_t *lo = &n->layout_out[idx];
    const ig_style_hot_t  *st = &n->style_hot[idx];
    if (st->opacity <= 0.05f) return;
    ig_node_t h = ig_node_from_idx(ctx, idx);

    if (n->kind[idx] == IG_NODE_BOX && pidx != IG_INVALID_IDX) {
        const ig_layout_out_t *plo = &n->layout_out[pidx];
        if (plo->rect.w > 4.0f && plo->rect.h > 4.0f) {
            const ig_layout_ext_t *lx = ig_node_layout_ext_ro(ctx, idx);
            bool zero_w = (lo->rect.w <= 0.5f) &&
                          !ig_audit_len_is_explicit_zero(li->width_u, li->width_val) &&
                          !(lx && ig_audit_len_is_explicit_zero((uint8_t)ig_len_unit(lx->max_w),
                                                                ig_len_val(lx->max_w)));
            bool zero_h = (lo->rect.h <= 0.5f) &&
                          !ig_audit_len_is_explicit_zero(li->height_u, li->height_val) &&
                          !(lx && ig_audit_len_is_explicit_zero((uint8_t)ig_len_unit(lx->max_h),
                                                                ig_len_val(lx->max_h)));
            if (zero_w || zero_h) {
                float need = ig_audit_max_flow_descendant_dim(ctx, idx, zero_h, 0);
                if (need > 4.0f) {
                    char tag[32], msg[128];
                    ig_audit_node_tag(ctx, idx, tag, sizeof(tag));
                    snprintf(msg, sizeof(msg),
                             "Box '%s' collapsed to %.1fx%.1fpx while flow content needs %.1fpx %s",
                             tag, (double)lo->rect.w, (double)lo->rect.h,
                             (double)need, zero_h ? "height" : "width");
                    ig_audit_push(rep, IG_AUDIT_ZERO_SIZE_CONTENT, h,
                                  zero_h ? lo->rect.h : lo->rect.w, need, msg);
                }
            }
        }
    }

    if ((li->flags & IG_LH_SCROLL_Y) != 0u && lo->rect.w > 0.5f && lo->rect.h > 0.5f) {
        ig_a11y_role_t role  = ig_node_a11y_role(ctx, idx);
        ig_a11y_role_t prole = (pidx != IG_INVALID_IDX) ? ig_node_a11y_role(ctx, pidx) : IG_A11Y_ROLE_NONE;
        if (role != IG_A11Y_ROLE_LIST && role != IG_A11Y_ROLE_MENU &&
            role != IG_A11Y_ROLE_TREE && role != IG_A11Y_ROLE_TEXTBOX &&
            role != IG_A11Y_ROLE_COMBOBOX &&
            prole != IG_A11Y_ROLE_LIST && prole != IG_A11Y_ROLE_MENU &&
            prole != IG_A11Y_ROLE_COMBOBOX) {
            uint16_t widx = n->window_idx[idx];
            float win_h = (widx < ctx->wins.cap && ctx->wins.alive[widx]) ? ctx->wins.h[widx] : 900.0f;
            float bound_w = has_portal_bounds ? portal_r.w : clip.win_w;
            float bound_t = has_portal_bounds ? portal_r.y : 0.0f;
            float bound_b = has_portal_bounds ? (portal_r.y + portal_r.h) : win_h;
            float bound_h = bound_b - bound_t;
            bool self_fl = (li->pos == (uint8_t)IG_POS_ANCHORED) ||
                           (li->pos == (uint8_t)IG_POS_ABSOLUTE && st->z_index > 0);
            bool par_fl  = (pidx != IG_INVALID_IDX) &&
                           ((n->layout_hot[pidx].pos == (uint8_t)IG_POS_ANCHORED) ||
                            (n->layout_hot[pidx].pos == (uint8_t)IG_POS_ABSOLUTE &&
                             n->style_hot[pidx].z_index > 0)) &&
                           (lo->rect.h >= n->layout_out[pidx].rect.h - 4.0f);
            if ((self_fl || par_fl) && lo->rect.w < bound_w - 16.0f && lo->rect.h < bound_h * 0.75f) {
                float over_y = lo->content_h - lo->rect.h;
                float room_b = bound_b - (lo->rect.y + lo->rect.h);
                if (over_y > 1.0f && over_y <= 64.0f && room_b > over_y + 32.0f) {
                    char tag[32], msg[128];
                    ig_audit_node_tag(ctx, idx, tag, sizeof(tag));
                    snprintf(msg, sizeof(msg),
                             "Popout '%s' scrolls vertically by %.1fpx despite %.0fpx free room below",
                             tag, (double)over_y, (double)room_b);
                    ig_audit_push(rep, IG_AUDIT_FIT_POPOUT_SCROLL, h, over_y, 0.0f, msg);
                }
            }
        }
    }
}

static void ig_audit_walk(const ig_ctx_t *ctx, uint32_t idx, uint32_t pidx,
                           const ig_tokens_t *tok,
                           ig_audit_clip_t clip, ig_rgba_t eff_bg,
                           bool inside_scroll_x, bool can_scroll_x, bool inside_scroll_y,
                           bool has_portal_bounds, ig_rect_t portal_r,
                           bool portal_scroll_x, bool portal_scroll_y,
                           bool inside_transform, bool inside_disabled,
                           bool inside_overlay,
                           uint8_t *prev_heading_level, ig_audit_report_t *rep) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || ig_node_is_display_hidden(ctx, idx)) return;
    if (n->kind[idx] == IG_NODE_IMAGE) {
        const ig_node_content_t *icn = ig_node_content_ro(ctx, idx);
        const ig_layout_out_t *ilo = &n->layout_out[idx];
        if (icn && ilo->rect.w > 1.0f && ilo->rect.h > 1.0f &&
            icn->image_blur_px > 1.0f && icn->image_id != IG_IMAGE_NULL &&
            (ig_image_flags(ctx, icn->image_id) & IG_IMAGE_MIPMAP) == 0u) {
            ig_audit_push(rep, IG_AUDIT_IMAGE_BLUR_NO_MIPMAP, ig_node_from_idx(ctx, idx),
                          icn->image_blur_px, 1.0f,
                          "Blurred IMAGE missing IG_IMAGE_MIPMAP flag (causes ghosted multi-tap rings); load with IG_IMAGE_MIPMAP");
        }
    }
    uint32_t a11y_st = ig_node_a11y_states(ctx, idx);
    if (a11y_st & IG_A11Y_STATE_HIDDEN) return;

    rep->nodes_checked++;
    ig_node_t h = ig_node_from_idx(ctx, idx);
    const ig_layout_hot_t   *li = &n->layout_hot[idx];
    const ig_layout_out_t   *lo = &n->layout_out[idx];
    const ig_style_hot_t    *st = &n->style_hot[idx];
    const ig_style_ext_t    *sx = ig_node_style_ext_ro(ctx, idx);
    const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
    const ig_node_a11y_t    *ay = ig_node_a11y_ro(ctx, idx);
    ig_tokens_t local_tok;
    if (ctx->accent_scope_count > 0u && sx && sx->has_accent_override) {
        ig_tokens_build(&local_tok, &ctx->theme, &sx->accent_override);
        tok = &local_tok;
    }
    ig_a11y_role_t a11y_role = ig_node_a11y_role(ctx, idx);
    bool has_xf = inside_transform || (sx && sx->has_transform);
    bool is_disabled = inside_disabled || ((a11y_st & IG_A11Y_STATE_DISABLED) != 0u);
    bool visible_box = (st->opacity > 0.01f && lo->rect.w > 0.5f && lo->rect.h > 0.5f);
    bool self_overlay = (st->z_index != 0) ||
                        (a11y_role == IG_A11Y_ROLE_DIALOG) ||
                        (a11y_role == IG_A11Y_ROLE_MENU) ||
                        (a11y_role == IG_A11Y_ROLE_TOOLTIP) ||
                        (a11y_role == IG_A11Y_ROLE_ALERT) ||
                        ((a11y_st & IG_A11Y_STATE_MODAL) != 0u) ||
                        (st->bg_tok == (uint8_t)IG_TOK_SURFACE_SCRIM) ||
                        (li->pos == (uint8_t)IG_POS_ANCHORED);
    bool in_overlay = inside_overlay || self_overlay;
    float rem_px = tok->rem_px > 1.0f ? tok->rem_px : 14.0f;

    /* Composite effective opaque background for WCAG contrast checking */
    ig_rgba_t cur_bg = ig_audit_resolve_node_bg(ctx, idx, eff_bg, tok);
    ig_audit_check_collapse_and_popout(ctx, idx, pidx, clip, has_portal_bounds, portal_r,
                                       has_xf, is_disabled, rep);

    /* 0a. Surface visual separation check (IG_AUDIT_SURFACE_UNSEPARATED):
     * Any visible, non-transparent IG_NODE_BOX acting as a distinct surface container must
     * separate cleanly from its resolved ancestor background via at least ONE cue:
     * (a) tonal separation |dL*| >= 3.0, (b) elevation shadow, (c) visible border, or
     * (d) Light-mode analytical perimeter (light_perim). */
    if (n->kind[idx] == IG_NODE_BOX && visible_box && !is_disabled &&
        pidx != IG_INVALID_IDX &&
        st->bg_kind != (uint8_t)IG_BG_NONE &&
        st->bg_tok != (uint8_t)IG_TOK_SURFACE_SCRIM) {
        float fill_a = 0.0f;
        float delta_l = 0.0f;
        float parent_l = ig_audit_cie_lstar(eff_bg);
        if (st->bg_kind == (uint8_t)IG_BG_SOLID) {
            ig_rgba_t fill = ig_audit_is_recessed_ctrl(ctx, idx)
                           ? ig_rgba_a(ctx->theme.bg_dark, 1.0f)
                           : ((st->bg_tok != (uint8_t)IG_TOK_NONE)
                              ? ig_tok_color(tok, (ig_color_tok_t)st->bg_tok)
                              : st->bg_color);
            fill.a *= st->opacity;
            fill_a = fill.a;
            if (fill_a > 0.2f) {
                ig_rgba_t comp = ig_rgba_over(fill, eff_bg);
                delta_l = fabsf(ig_audit_cie_lstar(comp) - parent_l);
            }
        } else if ((st->bg_kind == (uint8_t)IG_BG_LINEAR_GRAD ||
                    st->bg_kind == (uint8_t)IG_BG_RADIAL_GRAD) &&
                   sx && sx->grad_stop_count >= 2u) {
            uint8_t sc = sx->grad_stop_count > 4u ? 4u : sx->grad_stop_count;
            for (uint8_t si = 0u; si < sc; si++) {
                ig_rgba_t sf = sx->grad_stops[si].color;
                sf.a *= st->opacity;
                if (sf.a > fill_a) fill_a = sf.a;
                if (sf.a > 0.01f) {
                    float dl = fabsf(ig_audit_cie_lstar(ig_rgba_over(sf, eff_bg)) - parent_l);
                    if (dl > delta_l) delta_l = dl;
                }
            }
        }

        if (fill_a > 0.2f) {
            float pt = ig_len_resolve(ig_lh_len(li->pad_t, li->pad_t_u), lo->rect.h, rem_px, 0.0f);
            float pr = ig_len_resolve(ig_lh_len(li->pad_r, li->pad_r_u), lo->rect.w, rem_px, 0.0f);
            float pb = ig_len_resolve(ig_lh_len(li->pad_b, li->pad_b_u), lo->rect.h, rem_px, 0.0f);
            float pl = ig_len_resolve(ig_lh_len(li->pad_l, li->pad_l_u), lo->rect.w, rem_px, 0.0f);
            bool has_pad = (pt > 0.5f || pr > 0.5f || pb > 0.5f || pl > 0.5f);
            ig_radii_t rad = ig_node_radii(ctx, idx);
            bool has_radius = (rad.tl > 0.5f || rad.tr > 0.5f || rad.br > 0.5f || rad.bl > 0.5f);
            bool has_clip_scroll = (li->flags & (IG_LH_CLIP_OVERFLOW | IG_LH_SCROLL_X | IG_LH_SCROLL_Y)) != 0u;
            bool is_focusable = (a11y_st & IG_A11Y_STATE_FOCUSABLE) != 0u;
            bool has_role = (a11y_role != IG_A11Y_ROLE_NONE);
            bool is_distinct = has_pad || has_radius || has_clip_scroll || is_focusable || has_role;

            const ig_layout_out_t *plo = &n->layout_out[pidx];
            bool fills_parent = (plo->rect.w > 1.0f && plo->rect.h > 1.0f &&
                                 lo->rect.w >= plo->rect.w - 2.0f &&
                                 lo->rect.h >= plo->rect.h - 2.0f);
            bool full_width_on_base = (plo->rect.w > 1.0f && lo->rect.w >= plo->rect.w - 2.0f &&
                                       fabsf(parent_l - ig_audit_cie_lstar(ctx->tokens.surface_base)) < 0.1f);
            bool is_page_wrapper = ig_node_is_portal_root(ctx, h) ||
                                   (st->bg_tok == (uint8_t)IG_TOK_SURFACE_BASE &&
                                    !has_radius &&
                                    (fills_parent ||
                                     (!is_focusable &&
                                      (full_width_on_base || ig_node_a11y_role(ctx, pidx) == IG_A11Y_ROLE_WINDOW))));
            /* Subtle alternating zebra-stripe table rows are flat full-width shading bands separated by dividers */
            bool is_zebra_row = (a11y_role == IG_A11Y_ROLE_ROW && !has_radius && fill_a < 0.50f);

            if (is_distinct && !is_page_wrapper && !is_zebra_row) {
                bool has_tonal = (delta_l + 0.02f >= 3.0f);
                bool has_elev  = (st->elev >= (uint8_t)IG_ELEV_1) ||
                                 (sx && sx->shadow.enabled && sx->shadow.color.a * st->opacity >= 0.04f);
                bool has_blur  = (sx && sx->backdrop_blur_px > 0.5f);
                ig_rgba_t bd = (st->border_tok != (uint8_t)IG_TOK_NONE)
                             ? ig_tok_color(tok, (ig_color_tok_t)st->border_tok)
                             : ig_node_border_color_raw(ctx, idx);
                if (st->border_w >= 0.75f && a11y_role == IG_A11Y_ROLE_BUTTON &&
                    st->border_tok == (uint8_t)IG_TOK_BORDER_SUBTLE) {
                    bd = ig_rgba_a(tok->fg_primary, tok->is_dark ? 0.048f : 0.145f);
                }
                bool has_border = (st->border_w >= 0.75f && (bd.a * st->opacity) >= 0.04f);
                bool has_light_perim = (!tok->is_dark && st->inner_rim_q > 0u && st->border_w < 0.01f);
                if (!has_tonal && !has_elev && !has_border && !has_light_perim && !has_blur) {
                    char tag[32], msg[128];
                    ig_audit_node_tag(ctx, idx, tag, sizeof(tag));
                    snprintf(msg, sizeof(msg),
                             "Surface '%s' blends into parent bg (|dL*|=%.2f < 3.0, no elev/border/light_perim)",
                             tag, (double)delta_l);
                    ig_audit_push(rep, IG_AUDIT_SURFACE_UNSEPARATED, h, delta_l, 3.0f, msg);
                }
            }
        }
    }

    /* 0b. Stonebreak Core resting card craft discipline (IG_AUDIT_CARD_CRAFT) */
    if (n->kind[idx] == IG_NODE_BOX && visible_box && !is_disabled && !in_overlay &&
        st->z_index == 0 && !ig_role_is_interactive_(a11y_role) &&
        st->bg_kind == (uint8_t)IG_BG_SOLID &&
        st->bg_tok == (uint8_t)IG_TOK_SURFACE_CARD) {
        float pt = ig_len_resolve(ig_lh_len(li->pad_t, li->pad_t_u), lo->rect.h, rem_px, 0.0f);
        float pr = ig_len_resolve(ig_lh_len(li->pad_r, li->pad_r_u), lo->rect.w, rem_px, 0.0f);
        float pb = ig_len_resolve(ig_lh_len(li->pad_b, li->pad_b_u), lo->rect.h, rem_px, 0.0f);
        float pl = ig_len_resolve(ig_lh_len(li->pad_l, li->pad_l_u), lo->rect.w, rem_px, 0.0f);
        float min_pad = fminf(fminf(pt, pb), fminf(pl, pr));
        if (min_pad + 0.5f >= 0.45f * rem_px) {
            if (st->border_w > 0.0f && st->border_tok == (uint8_t)IG_TOK_BORDER_SUBTLE) {
                char tag[32], msg[128];
                ig_audit_node_tag(ctx, idx, tag, sizeof(tag));
                snprintf(msg, sizeof(msg),
                         "Resting SURFACE_CARD '%s' uses boxy 4-sided BORDER_SUBTLE (%.1fpx); use stepped tier + inner_rim",
                         tag, (double)st->border_w);
                ig_audit_push(rep, IG_AUDIT_CARD_CRAFT, h, st->border_w, 0.0f, msg);
            }
            if (st->inner_rim_q == 0u) {
                char tag[32], msg[128];
                ig_audit_node_tag(ctx, idx, tag, sizeof(tag));
                snprintf(msg, sizeof(msg),
                         "Resting SURFACE_CARD '%s' missing top specular inner_rim (> 0 enables Light light_perim)",
                         tag);
                ig_audit_push(rep, IG_AUDIT_CARD_CRAFT, h, 0.0f, 0.14f, msg);
            }
        }
    }

    /* 1. Horizontal viewport overflow outside horizontal scroll containers */
    if (!inside_scroll_x && lo->rect.w > 0.0f && (lo->rect.x + lo->rect.w) > clip.win_w + 1.0f) {
        ig_audit_push(rep, IG_AUDIT_OVERFLOW_X, h, lo->rect.x + lo->rect.w, clip.win_w,
                       "Node overflows viewport width");
    }

    /* 2a. Universal Portal-Root Containment Audit:
     * Any visible descendant inside an enclosing portal_root (e.g. Workbench stage_node,
     * embedded preview stage, or app-level portal canvas) must stay within portal_r
     * unless legitimately scrolled along that axis inside a scroll container within portal_r. */
    bool portal_ov_x = false;
    bool portal_ov_y = false;
    if (has_portal_bounds && visible_box && !has_xf) {
        bool is_anchored = (li->pos == (uint8_t)IG_POS_ANCHORED);
        bool check_px    = is_anchored || !portal_scroll_x;
        bool check_py    = is_anchored || !portal_scroll_y;
        if (check_px) {
            float over_l = portal_r.x - lo->rect.x;
            float over_r = (lo->rect.x + lo->rect.w) - (portal_r.x + portal_r.w);
            float over_x = fmaxf(over_l, over_r);
            if (over_x > 1.5f) {
                char tag[32], msg[128];
                ig_audit_node_tag(ctx, idx, tag, sizeof(tag));
                snprintf(msg, sizeof(msg),
                         "Escapes portal/page container (%s X by %.1fpx; '%s' [%.0f..%.0f] vs [%.0f..%.0f])",
                         over_l >= over_r ? "left" : "right", (double)over_x, tag,
                         (double)lo->rect.x, (double)(lo->rect.x + lo->rect.w),
                         (double)portal_r.x, (double)(portal_r.x + portal_r.w));
                ig_audit_push(rep, IG_AUDIT_CHILD_OVERFLOW_X, h, over_x, 1.5f, msg);
                portal_ov_x = true;
            }
        }
        if (check_py) {
            float over_t = portal_r.y - lo->rect.y;
            float over_b = (lo->rect.y + lo->rect.h) - (portal_r.y + portal_r.h);
            float over_y = fmaxf(over_t, over_b);
            if (over_y > 1.5f) {
                char tag[32], msg[128];
                ig_audit_node_tag(ctx, idx, tag, sizeof(tag));
                snprintf(msg, sizeof(msg),
                         "Escapes portal/page container (%s Y by %.1fpx; '%s' [%.0f..%.0f] vs [%.0f..%.0f])",
                         over_t >= over_b ? "top" : "bottom", (double)over_y, tag,
                         (double)lo->rect.y, (double)(lo->rect.y + lo->rect.h),
                         (double)portal_r.y, (double)(portal_r.y + portal_r.h));
                ig_audit_push(rep, IG_AUDIT_CHILD_OVERFLOW_Y, h, over_y, 1.5f, msg);
                portal_ov_y = true;
            }
        }
    }

    /* 2b. Child-vs-parent horizontal and vertical overflow checks */
    if (pidx != IG_INVALID_IDX && visible_box && li->pos == (uint8_t)IG_POS_RELATIVE && !has_xf) {
        const ig_layout_hot_t *pli = &n->layout_hot[pidx];
        const ig_layout_out_t *plo = &n->layout_out[pidx];
        if (!portal_ov_x && !(pli->flags & IG_LH_SCROLL_X) && plo->rect.w > 0.5f) {
            float over_l = plo->rect.x - lo->rect.x;
            float over_r = (lo->rect.x + lo->rect.w) - (plo->rect.x + plo->rect.w);
            float over_x = fmaxf(over_l, over_r);
            if (over_x > 1.5f) {
                char tag[32], ptag[32], msg[128];
                ig_audit_node_tag(ctx, idx, tag, sizeof(tag));
                ig_audit_node_tag(ctx, pidx, ptag, sizeof(ptag));
                snprintf(msg, sizeof(msg), "Child '%s' overflows parent '%s' X by %.1fpx",
                         tag, ptag, (double)over_x);
                ig_audit_push(rep, IG_AUDIT_CHILD_OVERFLOW_X, h, over_x, 1.5f, msg);
            }
        }
        if (!portal_ov_y && !(pli->flags & IG_LH_SCROLL_Y) && plo->rect.h > 0.5f) {
            float over_t = plo->rect.y - lo->rect.y;
            float over_b = (lo->rect.y + lo->rect.h) - (plo->rect.y + plo->rect.h);
            float over_y = fmaxf(over_t, over_b);
            if (over_y > 1.5f) {
                char tag[32], ptag[32], msg[128];
                ig_audit_node_tag(ctx, idx, tag, sizeof(tag));
                ig_audit_node_tag(ctx, pidx, ptag, sizeof(ptag));
                snprintf(msg, sizeof(msg), "Child '%s' overflows parent '%s' Y by %.1fpx",
                         tag, ptag, (double)over_y);
                ig_audit_push(rep, IG_AUDIT_CHILD_OVERFLOW_Y, h, over_y, 1.5f, msg);
            }
        }
    }

    /* 3. Text WCAG 2.2 AA contrast (exempting inactive/disabled controls per WCAG 1.4.3) & text box overflow checks */
    if (n->kind[idx] == IG_NODE_TEXT && cn && cn->text_len > 0u) {
        if (!is_disabled) {
            ig_rgba_t fg = (cn->fg_tok != IG_TOK_NONE)
                          ? ig_tok_color(tok, cn->fg_tok) : cn->fg_color;
            fg.a *= st->opacity;
            ig_rgba_t eff_fg = ig_rgba_over(fg, cur_bg);
            float fpx = ig_tok_font_px(tok, cn->type_role);
            float req = (fpx >= 24.0f) ? 3.0f : 4.5f;
            float cr  = ig_wcag_contrast(eff_fg, cur_bg);
            if (cr + 0.02f < req) {
                ig_audit_push(rep, IG_AUDIT_CONTRAST_LOW, h, cr, req,
                               "Text contrast below WCAG 2.2 AA threshold");
            }
            if (cn->spans && cn->span_count > 0u) {
                for (uint32_t si = 0u; si < cn->span_count; si++) {
                    const ig_text_span_t *sp = &cn->spans[si];
                    if (sp->len == 0u) continue;
                    ig_rgba_t span_bg = cur_bg;
                    float span_bg_a = 0.0f;
                    if (sp->bg_tok != IG_TOK_NONE) {
                        ig_rgba_t sbg = ig_tok_color(tok, sp->bg_tok);
                        sbg.a *= st->opacity;
                        span_bg_a = sbg.a;
                        span_bg = ig_rgba_over(sbg, cur_bg);
                    } else if (sp->bg_color.a > 0.001f) {
                        ig_rgba_t sbg = sp->bg_color;
                        sbg.a *= st->opacity;
                        span_bg_a = sbg.a;
                        span_bg = ig_rgba_over(sbg, cur_bg);
                    }
                    if (span_bg_a > 0.2f) {
                        float sp_dl = fabsf(ig_audit_cie_lstar(span_bg) - ig_audit_cie_lstar(cur_bg));
                        if (sp_dl + 0.02f < 3.0f) {
                            char smsg[128];
                            snprintf(smsg, sizeof(smsg),
                                     "Inline span %u pill blends into parent bg (|dL*|=%.2f < 3.0)",
                                     (unsigned)si, (double)sp_dl);
                            ig_audit_push(rep, IG_AUDIT_SURFACE_UNSEPARATED, h, sp_dl, 3.0f, smsg);
                        }
                    }
                    ig_rgba_t span_fg = fg;
                    if (sp->fg_tok != IG_TOK_NONE) {
                        span_fg = ig_tok_color(tok, sp->fg_tok);
                        span_fg.a *= st->opacity;
                    } else if (sp->fg_color.a > 0.001f) {
                        span_fg = sp->fg_color;
                        span_fg.a *= st->opacity;
                    }
                    ig_rgba_t eff_sp_fg = ig_rgba_over(span_fg, span_bg);
                    float sp_cr = ig_wcag_contrast(eff_sp_fg, span_bg);
                    if (sp_cr + 0.02f < req) {
                        char smsg[128];
                        snprintf(smsg, sizeof(smsg),
                                 "Inline span %u contrast %.2f:1 below WCAG 2.2 AA threshold",
                                 (unsigned)si, (double)sp_cr);
                        ig_audit_push(rep, IG_AUDIT_CONTRAST_LOW, h, sp_cr, req, smsg);
                    }
                }
            }
        }

        bool is_placeholder    = (cn->text_dyn_flags & IG_TEXT_DYN_PLACEHOLDER) != 0u;
        bool is_input_fixed    = (cn->text_dyn_flags & IG_TEXT_DYN_INPUT_FIXED) != 0u;
        bool input_no_scroll_x = is_placeholder || is_input_fixed ||
                                 (clip.has_input_box && clip.input_disabled);
        bool parent_visible    = (pidx != IG_INVALID_IDX &&
                                  n->style_hot[pidx].opacity > 0.01f &&
                                  n->layout_out[pidx].rect.w > 0.5f &&
                                  n->layout_out[pidx].rect.h > 0.5f);
        bool check_text_ov     = !has_xf && st->opacity > 0.01f &&
                                 (visible_box || (input_no_scroll_x && (clip.has_input_box || parent_visible)));

        if (check_text_ov) {
            float pt = ig_len_resolve(ig_lh_len(li->pad_t, li->pad_t_u), lo->rect.h, rem_px, 0.0f);
            float pr = ig_len_resolve(ig_lh_len(li->pad_r, li->pad_r_u), lo->rect.w, rem_px, 0.0f);
            float pb = ig_len_resolve(ig_lh_len(li->pad_b, li->pad_b_u), lo->rect.h, rem_px, 0.0f);
            float pl = ig_len_resolve(ig_lh_len(li->pad_l, li->pad_l_u), lo->rect.w, rem_px, 0.0f);
            float box_w = lo->rect.w > (pl + pr) ? (lo->rect.w - pl - pr) : 0.0f;
            float box_h = lo->rect.h > (pt + pb) ? (lo->rect.h - pt - pb) : 0.0f;
            char tag[32], msg[128];
            ig_audit_node_tag(ctx, idx, tag, sizeof(tag));

            bool input_no_ellipsis = is_placeholder || is_input_fixed;
            bool eff_ellipsis      = (cn->overflow == IG_TEXT_ELLIPSIS) && !input_no_ellipsis;
            bool eff_inside_sx     = inside_scroll_x && !input_no_scroll_x;
            bool eff_can_sx        = can_scroll_x    && !input_no_scroll_x;
            bool eff_inside_sy     = clip.has_input_box
                                   ? (clip.input_scroll_y && !is_placeholder)
                                   : (inside_scroll_y && !is_placeholder);

            if (!cn->wrap) {
                bool direct_scroll_x = (pidx != IG_INVALID_IDX && (n->layout_hot[pidx].flags & IG_LH_SCROLL_X) != 0u);
                bool has_right_sib = false;
                if (pidx != IG_INVALID_IDX && !direct_scroll_x &&
                    (n->layout_hot[pidx].dir == (uint8_t)IG_DIR_ROW ||
                     n->layout_hot[pidx].dir == (uint8_t)IG_DIR_ROW_REV)) {
                    for (uint32_t s = n->next_sib[idx]; s != IG_INVALID_IDX; s = n->next_sib[s]) {
                        if (ig_audit_node_flow_visible(ctx, s)) { has_right_sib = true; break; }
                    }
                }
                float eff_clip_r_x = clip.clip_r_x;
                if (input_no_scroll_x && clip.has_input_box) {
                    /* Audit input placeholders / fixed values against their own input box's
                     * inner content rect (and any narrower non-scrolling outer clip ancestor). */
                    eff_clip_r_x = clip.input_in_outer_scroll_x
                                 ? clip.input_inner_r_x
                                 : fminf(clip.clip_r_x, clip.input_inner_r_x);
                    if (pidx != IG_INVALID_IDX &&
                        (n->layout_hot[pidx].dir == (uint8_t)IG_DIR_ROW ||
                         n->layout_hot[pidx].dir == (uint8_t)IG_DIR_ROW_REV)) {
                        for (uint32_t s = n->next_sib[idx]; s != IG_INVALID_IDX; s = n->next_sib[s]) {
                            if (ig_audit_node_flow_visible(ctx, s) && n->layout_out[s].rect.x < eff_clip_r_x) {
                                eff_clip_r_x = n->layout_out[s].rect.x;
                            }
                        }
                    }
                }
                ig_vec2_t ts = ig_layout_measure_text_node(ctx, idx, 1e6f);
                bool flagged_h = false;
                if (!eff_inside_sx || has_right_sib) {
                    if (!eff_ellipsis && ts.x > box_w + 2.5f) {
                        snprintf(msg, sizeof(msg), "%s '%s' width %.1fpx > box %.1fpx",
                                 is_placeholder ? "Input placeholder"
                                                : (is_input_fixed ? "Input value" : "Text"),
                                 tag, (double)ts.x, (double)box_w);
                        ig_audit_push(rep, IG_AUDIT_TEXT_OVERFLOW, h, ts.x, box_w, msg);
                        flagged_h = true;
                    } else if (!eff_can_sx && !eff_ellipsis &&
                               (lo->rect.x + pl + ts.x) > eff_clip_r_x + 2.5f) {
                        float avail_clip = eff_clip_r_x > (lo->rect.x + pl)
                                         ? (eff_clip_r_x - (lo->rect.x + pl)) : 0.0f;
                        snprintf(msg, sizeof(msg), "%s '%s' clipped horizontally (%.1fpx > clip %.1fpx)",
                                 is_placeholder ? "Input placeholder"
                                                : (is_input_fixed ? "Input value" : "Text"),
                                 tag, (double)ts.x, (double)avail_clip);
                        ig_audit_push(rep, IG_AUDIT_TEXT_OVERFLOW, h, ts.x, avail_clip, msg);
                        flagged_h = true;
                    }
                } else if (!eff_can_sx && !eff_ellipsis) {
                    /* Even inside a scroll_x node, flag if content_w failed to exceed rect.w so horizontal scroll is dead */
                    if ((lo->rect.x + pl + ts.x) > eff_clip_r_x + 2.5f) {
                        float avail_clip = eff_clip_r_x > (lo->rect.x + pl)
                                         ? (eff_clip_r_x - (lo->rect.x + pl)) : 0.0f;
                        snprintf(msg, sizeof(msg), "Text '%s' clipped horizontally (%.1fpx > clip %.1fpx, scroll_x inactive)",
                                 tag, (double)ts.x, (double)avail_clip);
                        ig_audit_push(rep, IG_AUDIT_TEXT_OVERFLOW, h, ts.x, avail_clip, msg);
                        flagged_h = true;
                    }
                }
                if (!flagged_h && !eff_inside_sy) {
                    if (ts.y > box_h + 2.5f) {
                        snprintf(msg, sizeof(msg), "%s '%s' height %.1fpx > box %.1fpx",
                                 is_placeholder ? "Input placeholder" : "Text",
                                 tag, (double)ts.y, (double)box_h);
                        ig_audit_push(rep, IG_AUDIT_TEXT_OVERFLOW, h, ts.y, box_h, msg);
                    } else if (clip.has_input_box && !clip.input_scroll_y &&
                               (ts.y > clip.input_outer_h + 1.0f ||
                                (lo->rect.y + pt + ts.y) > clip.input_inner_b_y + 2.5f)) {
                        float avail_h = clip.input_inner_b_y > (lo->rect.y + pt)
                                      ? (clip.input_inner_b_y - (lo->rect.y + pt)) : 0.0f;
                        if (clip.input_outer_h < avail_h) avail_h = clip.input_outer_h;
                        snprintf(msg, sizeof(msg), "%s '%s' height %.1fpx clipped by input box %.1fpx",
                                 is_placeholder ? "Input placeholder" : "Input text",
                                 tag, (double)ts.y, (double)avail_h);
                        ig_audit_push(rep, IG_AUDIT_TEXT_OVERFLOW, h, ts.y, avail_h, msg);
                    }
                }
            } else {
                ig_vec2_t ts = ig_layout_measure_text_node(ctx, idx, box_w);
                if (ts.y > box_h + 2.5f) {
                    snprintf(msg, sizeof(msg), "Wrapped text '%s' height %.1fpx > box %.1fpx",
                             tag, (double)ts.y, (double)box_h);
                    ig_audit_push(rep, IG_AUDIT_TEXT_OVERFLOW, h, ts.y, box_h, msg);
                } else if (is_placeholder && clip.has_input_box &&
                           (lo->rect.y + pt + ts.y) > clip.input_inner_b_y + 2.5f) {
                    float avail_h = clip.input_inner_b_y > (lo->rect.y + pt)
                                  ? (clip.input_inner_b_y - (lo->rect.y + pt)) : 0.0f;
                    snprintf(msg, sizeof(msg), "Input placeholder '%s' height %.1fpx clipped by input box %.1fpx",
                             tag, (double)ts.y, (double)avail_h);
                    ig_audit_push(rep, IG_AUDIT_TEXT_OVERFLOW, h, ts.y, avail_h, msg);
                } else if (!eff_inside_sx && ts.x > box_w + 2.5f) {
                    snprintf(msg, sizeof(msg), "Wrapped text '%s' word width %.1fpx > box %.1fpx",
                             tag, (double)ts.x, (double)box_w);
                    ig_audit_push(rep, IG_AUDIT_TEXT_OVERFLOW, h, ts.x, box_w, msg);
                } else if (is_placeholder && clip.has_input_box &&
                           (lo->rect.x + pl + ts.x) > clip.input_inner_r_x + 2.5f) {
                    float avail_w = clip.input_inner_r_x > (lo->rect.x + pl)
                                  ? (clip.input_inner_r_x - (lo->rect.x + pl)) : 0.0f;
                    snprintf(msg, sizeof(msg), "Input placeholder '%s' width %.1fpx clipped by input box %.1fpx",
                             tag, (double)ts.x, (double)avail_w);
                    ig_audit_push(rep, IG_AUDIT_TEXT_OVERFLOW, h, ts.x, avail_w, msg);
                }
            }
        }
    }

    /* 3b. Heading hierarchy & non-empty heading check (WCAG 1.3.1 / 2.4.6) */
    if (visible_box && !is_disabled) {
        uint8_t hlevel = 0u;
        if (a11y_role == IG_A11Y_ROLE_HEADING) {
            bool has_htxt = (ay && ig_str_has_non_ws(ay->label)) || ig_subtree_has_text(ctx, idx);
            if (!has_htxt) {
                ig_audit_push(rep, IG_AUDIT_HEADING_ORDER, h, 0.0f, 1.0f,
                               "Heading node has empty text/label (WCAG 1.3.1 / 2.4.6)");
            }
            if (ay && ay->heading_level > 6u) {
                char msg[128];
                snprintf(msg, sizeof(msg), "Heading level H%u exceeds valid range 1..6 (WCAG 1.3.1)",
                         (unsigned)ay->heading_level);
                ig_audit_push(rep, IG_AUDIT_HEADING_ORDER, h, (float)ay->heading_level, 6.0f, msg);
            } else {
                hlevel = (ay && ay->heading_level > 0u) ? ay->heading_level : 2u;
            }
        } else if (n->kind[idx] == IG_NODE_TEXT && cn && cn->text_len > 0u) {
            if (cn->type_role == IG_TYPE_DISPLAY || cn->type_role == IG_TYPE_H1) hlevel = 1u;
            else if (cn->type_role == IG_TYPE_H2) hlevel = 2u;
            else if (cn->type_role == IG_TYPE_H3) hlevel = 3u;
        }
        if (hlevel >= 1u && hlevel <= 6u) {
            if (*prev_heading_level > 0u && hlevel > (uint8_t)(*prev_heading_level + 2u)) {
                char msg[128];
                snprintf(msg, sizeof(msg), "Heading H%u skips multiple levels after H%u (WCAG 1.3.1)",
                         (unsigned)hlevel, (unsigned)*prev_heading_level);
                ig_audit_push(rep, IG_AUDIT_HEADING_ORDER, h, (float)hlevel,
                               (float)(*prev_heading_level + 2u), msg);
            }
            *prev_heading_level = hlevel;
        }
    }

    /* 3c. Graphical icon non-text contrast >= 3.0:1 (WCAG 1.4.11) */
    if (n->kind[idx] == IG_NODE_ICON && cn && cn->icon != IG_ICON_NONE && visible_box && !is_disabled) {
        ig_rgba_t ifg = (cn->fg_tok != IG_TOK_NONE)
                       ? ig_tok_color(tok, cn->fg_tok) : cn->fg_color;
        ifg.a *= st->opacity;
        if (ifg.a > 0.01f) {
            float icr = ig_wcag_contrast(ig_rgba_over(ifg, cur_bg), cur_bg);
            if (icr + 0.02f < 3.0f) {
                char tag[32], msg[128];
                ig_audit_node_tag(ctx, idx, tag, sizeof(tag));
                snprintf(msg, sizeof(msg), "Icon '%s' contrast %.2f:1 < 3.0:1 (WCAG 1.4.11)", tag, (double)icr);
                ig_audit_push(rep, IG_AUDIT_NON_TEXT_CONTRAST, h, icr, 3.0f, msg);
            }
        }
    }

    /* 4. Interactive hit target size >= 24x24 px (WCAG 2.5.8), accessible label, non-text & focus-ring contrast */
    bool interactive = ig_role_is_interactive_(a11y_role) ||
                       ((a11y_st & IG_A11Y_STATE_FOCUSABLE) != 0u);
    if (interactive && !is_disabled) {
        float min_dim = lo->rect.w < lo->rect.h ? lo->rect.w : lo->rect.h;
        if (min_dim < 24.0f - 0.1f) {
            ig_audit_push(rep, IG_AUDIT_HIT_TARGET_SMALL, h, min_dim, 24.0f,
                           "Interactive target smaller than 24x24 px (WCAG 2.5.8)");
        }
        if (a11y_role == IG_A11Y_ROLE_TEXTBOX && visible_box) {
            float min_tb_w = 6.0f * rem_px;
            if (lo->rect.w > 0.0f && lo->rect.w + 0.5f < min_tb_w) {
                char tag[32], msg[128];
                ig_audit_node_tag(ctx, idx, tag, sizeof(tag));
                snprintf(msg, sizeof(msg), "Editable textbox '%s' crushed to %.1fpx (< 6rem = %.1fpx)",
                         tag, (double)lo->rect.w, (double)min_tb_w);
                ig_audit_push(rep, IG_AUDIT_HIT_TARGET_SMALL, h, lo->rect.w, min_tb_w, msg);
            }
        }
        bool is_form = ig_role_is_form_control(a11y_role);
        bool has_prog_label = (ay && ig_str_has_non_ws(ay->label));
        bool has_group_label = is_form && ig_audit_has_labeled_group_ancestor(ctx, idx);
        bool has_label = is_form ? (has_prog_label || has_group_label)
                                 : (has_prog_label || ig_subtree_has_text(ctx, idx));
        if (!has_label) {
            ig_audit_push(rep, IG_AUDIT_A11Y_LABEL_EMPTY, h, 0.0f, 1.0f,
                           is_form ? "Form control missing programmatic a11y_label (WCAG 3.3.2 / 4.1.2)"
                                   : "Interactive control missing accessible label");
        } else if (is_form &&
                   (a11y_role == IG_A11Y_ROLE_TEXTBOX ||
                    a11y_role == IG_A11Y_ROLE_COMBOBOX) &&
                   !has_group_label &&
                   ig_audit_is_generic_form_label(ay ? ay->label : NULL)) {
            ig_audit_push(rep, IG_AUDIT_FORM_LABEL_UNBOUND, h, 0.0f, 1.0f,
                          "Form input uses generic fallback label; wrap in IG_FORM_FIELD or set explicit a11y_label");
        }
        if (is_form && (a11y_st & IG_A11Y_STATE_INVALID) != 0u &&
            !(ay && ig_str_has_non_ws(ay->desc))) {
            ig_audit_push(rep, IG_AUDIT_FORM_LABEL_UNBOUND, h, 0.0f, 1.0f,
                          "Invalid form control missing accessible error description (WCAG 3.3.1)");
        }
        if (visible_box) {
            /* Focus-ring contrast >= 3.0:1 against resolved background (WCAG 2.4.13) */
            if ((a11y_st & IG_A11Y_STATE_FOCUSABLE) && (st->flags & IG_SH_FOCUS_RING)) {
                ig_rgba_t rf = tok->focus_ring;
                float rcr = ig_wcag_contrast(ig_rgba_over(rf, eff_bg), eff_bg);
                if (rcr + 0.02f < 3.0f) {
                    char tag[32], msg[128];
                    ig_audit_node_tag(ctx, idx, tag, sizeof(tag));
                    snprintf(msg, sizeof(msg), "Focus ring on '%s' contrast %.2f:1 < 3.0:1 (WCAG 2.4.13)",
                             tag, (double)rcr);
                    ig_audit_push(rep, IG_AUDIT_FOCUS_RING_CONTRAST, h, rcr, 3.0f, msg);
                }
            }
            /* Non-text contrast >= 3.0:1 for form controls & explicit bordered/filled controls (WCAG 1.4.11) */
            if (is_form) {
                float uicr = ig_audit_subtree_max_ui_contrast(ctx, idx, eff_bg, tok);
                /* Per W3C WCAG 2.2 Understanding 1.4.11: an explicitly borderless recessed tonal textbox
                 * (border_w == 0) over a distinct tonal container with visible >=4.5:1 text/placeholder
                 * and a >=3.0:1 focus indicator satisfies 1.4.11 without requiring a 4-sided wireframe outline. */
                bool borderless_recessed_tb =
                    (a11y_role == IG_A11Y_ROLE_TEXTBOX ||
                     a11y_role == IG_A11Y_ROLE_COMBOBOX) &&
                    (st->border_w < 0.5f || st->border_tok == (uint8_t)IG_TOK_BORDER_SUBTLE) &&
                    (st->bg_kind == (uint8_t)IG_BG_SOLID) &&
                    ig_subtree_has_text(ctx, idx) &&
                    (ig_wcag_contrast(ig_rgba_over(tok->focus_ring, cur_bg), cur_bg) >= 3.0f);
                if (!borderless_recessed_tb && uicr + 0.02f < 3.0f) {
                    char tag[32], msg[128];
                    ig_audit_node_tag(ctx, idx, tag, sizeof(tag));
                    snprintf(msg, sizeof(msg), "Form control '%s' non-text contrast %.2f:1 < 3.0:1 (WCAG 1.4.11)",
                             tag, (double)uicr);
                    ig_audit_push(rep, IG_AUDIT_NON_TEXT_CONTRAST, h, uicr, 3.0f, msg);
                }
            } else if (a11y_role == IG_A11Y_ROLE_BUTTON || a11y_role == IG_A11Y_ROLE_TAB ||
                       a11y_role == IG_A11Y_ROLE_MENUITEM || a11y_role == IG_A11Y_ROLE_LINK) {
                ig_rgba_t fl = (st->bg_tok != (uint8_t)IG_TOK_NONE)
                              ? ig_tok_color(tok, (ig_color_tok_t)st->bg_tok)
                              : st->bg_color;
                fl.a *= st->opacity;
                uint8_t eff_bg_tok = st->bg_tok;
                if (eff_bg_tok == (uint8_t)IG_TOK_NONE) {
                    eff_bg_tok = (uint8_t)ig_anim_active_bg_tok(ctx, h);
                }
                bool explicit_fill = (st->bg_kind == (uint8_t)IG_BG_SOLID) &&
                                     !ig_tok_is_neutral_surface(eff_bg_tok) &&
                                     fl.a >= 0.40f;
                bool explicit_bd   = (st->border_w >= 0.5f) &&
                                     (st->border_tok != (uint8_t)IG_TOK_BORDER_SUBTLE) &&
                                     (st->border_tok != (uint8_t)IG_TOK_NONE ||
                                      (st->flags & IG_SH_BORDER_COLOR) != 0u);
                if (explicit_fill || explicit_bd) {
                    float best_cr = 0.0f;
                    if (explicit_fill) {
                        float fcr = ig_wcag_contrast(ig_rgba_over(fl, eff_bg), eff_bg);
                        if (fcr > best_cr) best_cr = fcr;
                    }
                    if (explicit_bd) {
                        float bcr = ig_audit_node_border_contrast(ctx, idx, eff_bg, tok);
                        if (bcr > best_cr) best_cr = bcr;
                    }
                    if (best_cr > 0.0f && best_cr + 0.02f < 3.0f) {
                        char tag[32], msg[128];
                        ig_audit_node_tag(ctx, idx, tag, sizeof(tag));
                        snprintf(msg, sizeof(msg), "Control '%s' fill/border contrast %.2f:1 < 3.0:1 (WCAG 1.4.11)",
                                 tag, (double)best_cr);
                        ig_audit_push(rep, IG_AUDIT_NON_TEXT_CONTRAST, h, best_cr, 3.0f, msg);
                    }
                }
            }
        }
    }

    /* 5. Unintentionally dimmed artwork, unmipmapped blur, & WCAG 1.1.1 image alt text */
    if (n->kind[idx] == IG_NODE_IMAGE && cn && !cn->image_dimmed && cn->image_tint.a < 0.90f) {
        ig_audit_push(rep, IG_AUDIT_ARTWORK_DIMMED, h, cn->image_tint.a, 0.90f,
                       "Artwork tint alpha < 0.90 without explicit dimmed flag");
    }
    if (visible_box && !is_disabled &&
        (n->kind[idx] == IG_NODE_IMAGE || a11y_role == IG_A11Y_ROLE_IMAGE) &&
        !(ay && ig_str_has_non_ws(ay->label))) {
        ig_audit_push(rep, IG_AUDIT_IMAGE_ALT_MISSING, h, 0.0f, 1.0f,
                      "Non-decorative image missing alt/a11y_label (WCAG 1.1.1)");
    }

    /* 6. Focused element completely clipped out of view (sticky-aware) */
    if ((a11y_st & IG_A11Y_STATE_FOCUSED) != 0u) {
        uint16_t wi = n->window_idx[idx];
        ig_rect_t wvp = (wi < ctx->wins.count && ctx->wins.alive[wi])
                      ? (ig_rect_t){ 0.0f, 0.0f, ctx->wins.w[wi], ctx->wins.h[wi] }
                      : (ig_rect_t){ 0.0f, 0.0f, clip.win_w, 1e6f };
        ig_rect_t vis = { 0.0f, 0.0f, 0.0f, 0.0f };
        if (!ig_audit_node_vis_rect(ctx, idx, wvp, &vis)) {
            ig_audit_push(rep, IG_AUDIT_FOCUS_OUT_OF_VIEW, h, 0.0f, 1.0f,
                           "Focused node is completely clipped out of view");
        }
    }

    /* 7. Sibling overlap check inside flex/grid parents */
    if (visible_box && !has_xf &&
        (li->display == (uint8_t)IG_DISPLAY_FLEX || li->display == (uint8_t)IG_DISPLAY_GRID)) {
        for (uint32_t a = n->first_child[idx]; a != IG_INVALID_IDX; a = n->next_sib[a]) {
            if (!ig_audit_node_flow_visible(ctx, a)) continue;
            const ig_rect_t ra = n->layout_out[a].rect;
            for (uint32_t b = n->next_sib[a]; b != IG_INVALID_IDX; b = n->next_sib[b]) {
                if (!ig_audit_node_flow_visible(ctx, b)) continue;
                const ig_rect_t rb = n->layout_out[b].rect;
                float ov_x = fminf(ra.x + ra.w, rb.x + rb.w) - fmaxf(ra.x, rb.x);
                if (ov_x <= 2.0f) continue;
                float ov_y = fminf(ra.y + ra.h, rb.y + rb.h) - fmaxf(ra.y, rb.y);
                if (ov_y > 2.0f) {
                    char ta[32], tb[32], msg[128];
                    ig_audit_node_tag(ctx, a, ta, sizeof(ta));
                    ig_audit_node_tag(ctx, b, tb, sizeof(tb));
                    snprintf(msg, sizeof(msg), "Siblings '%s' & '%s' overlap %.1fx%.1fpx",
                             ta, tb, (double)ov_x, (double)ov_y);
                    ig_audit_push(rep, IG_AUDIT_SIBLING_OVERLAP, ig_node_from_idx(ctx, b),
                                   fminf(ov_x, ov_y), 2.0f, msg);
                }
            }
        }
    }

    /* 7b. Duplicate identical interactive sibling labels in same container (WCAG 2.4.6) */
    if (visible_box && !is_disabled &&
        a11y_role != IG_A11Y_ROLE_TABLE && a11y_role != IG_A11Y_ROLE_LIST &&
        a11y_role != IG_A11Y_ROLE_TREE  && a11y_role != IG_A11Y_ROLE_ROW &&
        a11y_role != IG_A11Y_ROLE_TABLIST && a11y_role != IG_A11Y_ROLE_MENU) {
        for (uint32_t b = n->first_child[idx]; b != IG_INVALID_IDX; b = n->next_sib[b]) {
            if (!n->alive[b] || ig_node_is_display_hidden(ctx, b)) continue;
            uint32_t bst = ig_node_a11y_states(ctx, b);
            if (bst & (IG_A11Y_STATE_HIDDEN | IG_A11Y_STATE_DISABLED)) continue;
            if (n->style_hot[b].opacity <= 0.01f) continue;
            ig_a11y_role_t br = ig_node_a11y_role(ctx, b);
            if (!ig_role_is_interactive_(br) || br == IG_A11Y_ROLE_TREEITEM ||
                br == IG_A11Y_ROLE_MENUITEM || br == IG_A11Y_ROLE_TAB) continue;
            const char *bl = ig_node_a11y_label_ro(ctx, b);
            if (!ig_str_has_non_ws(bl)) continue;
            for (uint32_t a = n->first_child[idx]; a != b && a != IG_INVALID_IDX; a = n->next_sib[a]) {
                if (!n->alive[a] || ig_node_is_display_hidden(ctx, a)) continue;
                uint32_t ast = ig_node_a11y_states(ctx, a);
                if (ast & (IG_A11Y_STATE_HIDDEN | IG_A11Y_STATE_DISABLED)) continue;
                if (n->style_hot[a].opacity <= 0.01f) continue;
                if (ig_node_a11y_role(ctx, a) != br) continue;
                const char *al = ig_node_a11y_label_ro(ctx, a);
                if (al && strcmp(al, bl) == 0) {
                    char msg[128];
                    snprintf(msg, sizeof(msg), "Duplicate sibling %s label '%.48s' in same container (WCAG 2.4.6)",
                             ig_a11y_role_name(br), bl);
                    ig_audit_push(rep, IG_AUDIT_DUPLICATE_LABEL, ig_node_from_idx(ctx, b),
                                   2.0f, 1.0f, msg);
                    break;
                }
            }
        }
    }

    /* 7c. Resting SURFACE_CARD sibling parity (radius consistency & rim parity) */
    if (visible_box && !is_disabled && !in_overlay) {
        uint32_t card_sib_cnt = 0u;
        uint32_t rimmed_cnt   = 0u;
        uint32_t unrimmed_cnt = 0u;
        float min_r = 1e9f;
        float max_r = -1e9f;
        uint32_t first_card = IG_INVALID_IDX;
        float rscale = (ctx->theme.corner_radius > 0.5f) ? (ctx->theme.corner_radius / 6.0f) : 1.0f;
        for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
            if (!ig_audit_node_flow_visible(ctx, c)) continue;
            if (n->kind[c] != IG_NODE_BOX) continue;
            uint32_t cst = ig_node_a11y_states(ctx, c);
            if (cst & (IG_A11Y_STATE_DISABLED | IG_A11Y_STATE_MODAL)) continue;
            const ig_style_hot_t *cs = &n->style_hot[c];
            if (cs->z_index != 0) continue;
            ig_a11y_role_t cr = ig_node_a11y_role(ctx, c);
            if (ig_role_is_interactive_(cr) || cr == IG_A11Y_ROLE_DIALOG ||
                cr == IG_A11Y_ROLE_MENU || cr == IG_A11Y_ROLE_TOOLTIP || cr == IG_A11Y_ROLE_ALERT) {
                continue;
            }
            if (cs->bg_kind != (uint8_t)IG_BG_SOLID || cs->bg_tok != (uint8_t)IG_TOK_SURFACE_CARD) continue;
            const ig_rect_t *rc = &n->layout_out[c].rect;
            if (rc->w < 5.0f * rem_px - 0.5f || rc->h < 2.5f * rem_px - 0.5f) continue;

            ig_radii_t rad = ig_node_radii(ctx, c);
            float er = fmaxf(fmaxf(rad.tl, rad.tr), fmaxf(rad.br, rad.bl));
            if (fabsf(ctx->theme.corner_radius - 6.0f) > 0.01f && er > 0.1f) {
                float half_d = fminf(rc->w, rc->h) * 0.5f;
                if (er < half_d * 0.90f) er = ig_clampf(er * rscale, 0.0f, half_d);
            }
            if (er < min_r) min_r = er;
            if (er > max_r) max_r = er;
            if (cs->inner_rim_q > 0u) rimmed_cnt++; else unrimmed_cnt++;
            if (first_card == IG_INVALID_IDX) first_card = c;
            card_sib_cnt++;
        }
        if (card_sib_cnt >= 2u) {
            float max_diff = 4.0f * fmaxf(1.0f, ctx->tokens.font_scale) * fmaxf(1.0f, rscale);
            if (max_r - min_r > max_diff + 0.05f) {
                char tag[32], msg[128];
                ig_audit_node_tag(ctx, idx, tag, sizeof(tag));
                snprintf(msg, sizeof(msg),
                         "Sibling SURFACE_CARD radii diverge in '%s' (%.1f..%.1fpx, diff %.1f > %.1fpx)",
                         tag, (double)min_r, (double)max_r, (double)(max_r - min_r), (double)max_diff);
                ig_audit_push(rep, IG_AUDIT_CARD_CRAFT,
                              first_card != IG_INVALID_IDX ? ig_node_from_idx(ctx, first_card) : h,
                              max_r - min_r, max_diff, msg);
            }
            if (rimmed_cnt > 0u && unrimmed_cnt > 0u) {
                char tag[32], msg[128];
                ig_audit_node_tag(ctx, idx, tag, sizeof(tag));
                snprintf(msg, sizeof(msg),
                         "Sibling SURFACE_CARD mix rimmed (%u) and un-rimmed (%u) cards in '%s'",
                         (unsigned)rimmed_cnt, (unsigned)unrimmed_cnt, tag);
                ig_audit_push(rep, IG_AUDIT_CARD_CRAFT,
                              first_card != IG_INVALID_IDX ? ig_node_from_idx(ctx, first_card) : h,
                              (float)unrimmed_cnt, 0.0f, msg);
            }
        }
    }

    bool self_sx       = ((li->flags & IG_LH_SCROLL_X) != 0u);
    bool self_sy       = ((li->flags & IG_LH_SCROLL_Y) != 0u);
    bool next_scroll_x = inside_scroll_x || self_sx;
    bool self_can_sx   = self_sx && (lo->content_w > lo->rect.w + 1.0f);
    bool next_can_sx   = can_scroll_x || self_can_sx;
    bool next_scroll_y = inside_scroll_y || self_sy;
    bool self_portal   = ig_node_is_portal_root(ctx, h) && lo->rect.w > 1.0f && lo->rect.h > 1.0f;
    bool next_has_portal = self_portal ? true : has_portal_bounds;
    ig_rect_t next_portal_r = self_portal ? lo->rect : portal_r;
    ig_audit_clip_t next_clip = clip;
    if ((li->flags & (IG_LH_CLIP_OVERFLOW | IG_LH_SCROLL_X | IG_LH_SCROLL_Y)) && lo->rect.w > 0.5f) {
        float cr = lo->rect.x + lo->rect.w;
        if (cr < next_clip.clip_r_x) next_clip.clip_r_x = cr;
    }
    if ((a11y_role == IG_A11Y_ROLE_TEXTBOX || a11y_role == IG_A11Y_ROLE_COMBOBOX) &&
        visible_box) {
        float pr_i = ig_len_resolve(ig_lh_len(li->pad_r, li->pad_r_u), lo->rect.w, rem_px, 0.0f);
        float pb_i = ig_len_resolve(ig_lh_len(li->pad_b, li->pad_b_u), lo->rect.h, rem_px, 0.0f);
        next_clip.has_input_box           = true;
        next_clip.input_scroll_x          = self_sx;
        next_clip.input_scroll_y          = self_sy;
        next_clip.input_disabled          = is_disabled;
        next_clip.input_in_outer_scroll_x = inside_scroll_x;
        next_clip.input_inner_r_x         = lo->rect.x + lo->rect.w - pr_i - lo->gutter_r;
        next_clip.input_inner_b_y         = lo->rect.y + lo->rect.h - pb_i - lo->gutter_b;
        next_clip.input_outer_h           = lo->rect.h;
    } else if (next_clip.has_input_box &&
               (li->flags & (IG_LH_CLIP_OVERFLOW | IG_LH_SCROLL_X | IG_LH_SCROLL_Y)) != 0u &&
               lo->rect.w > 0.5f && lo->rect.h > 0.5f) {
        float pr_i = ig_len_resolve(ig_lh_len(li->pad_r, li->pad_r_u), lo->rect.w, rem_px, 0.0f);
        float pb_i = ig_len_resolve(ig_lh_len(li->pad_b, li->pad_b_u), lo->rect.h, rem_px, 0.0f);
        float icr = lo->rect.x + lo->rect.w - pr_i - lo->gutter_r;
        float icb = lo->rect.y + lo->rect.h - pb_i - lo->gutter_b;
        if (icr < next_clip.input_inner_r_x) next_clip.input_inner_r_x = icr;
        if (icb < next_clip.input_inner_b_y) next_clip.input_inner_b_y = icb;
    }
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        bool c_portal_sx = portal_scroll_x || self_sx;
        bool c_portal_sy = portal_scroll_y || self_sy;
        if (self_portal) {
            bool c_rel = (n->layout_hot[c].pos == (uint8_t)IG_POS_RELATIVE);
            c_portal_sx = c_rel ? self_sx : false;
            c_portal_sy = c_rel ? self_sy : false;
        }
        ig_audit_walk(ctx, c, idx, tok, next_clip, cur_bg,
                       next_scroll_x, next_can_sx, next_scroll_y,
                       next_has_portal, next_portal_r, c_portal_sx, c_portal_sy,
                       has_xf, is_disabled, in_overlay, prev_heading_level, rep);
    }
}

#endif /* IG_AUDIT_WALK_H */
