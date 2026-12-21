#include "iui_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== Persistent OS Accessibility Tree ==================== */

void iui_a11y_push_change(iui_ctx_t *ctx, iui_a11y_change_kind_t kind,
                          iui_node_t node, iui_node_t parent,
                          iui_a11y_role_t role, uint32_t states) {
    if (!ctx) return;
    if (ctx->a11y_change_count >= ctx->a11y_change_cap) {
        uint32_t ncap = ctx->a11y_change_cap ? ctx->a11y_change_cap * 2u : 64u;
        iui_a11y_change_t *nc = (iui_a11y_change_t *)iui_mem_realloc(
            &ctx->alloc, ctx->a11y_changes, (size_t)ncap * sizeof(iui_a11y_change_t));
        if (!nc) return;
        ctx->a11y_changes    = nc;
        ctx->a11y_change_cap = ncap;
    }
    iui_a11y_change_t *c = &ctx->a11y_changes[ctx->a11y_change_count++];
    c->kind   = kind;
    c->node   = node;
    c->parent = parent;
    c->role   = role;
    c->states = states;
}

void iui_a11y_free_node_strings(iui_ctx_t *ctx, uint32_t node_idx) {
    iui_node_a11y_t *a = &ctx->nodes.a11y[node_idx];
    iui_mem_free(&ctx->alloc, a->label);
    iui_mem_free(&ctx->alloc, a->desc);
    iui_mem_free(&ctx->alloc, a->value_str);
    a->label     = NULL;
    a->desc      = NULL;
    a->value_str = NULL;
}

void iui_a11y_shutdown_ctx(iui_ctx_t *ctx) {
    iui_mem_free(&ctx->alloc, ctx->a11y_changes);
    ctx->a11y_changes      = NULL;
    ctx->a11y_change_count = 0u;
    ctx->a11y_change_cap   = 0u;
}

void iui_a11y_set_role(iui_ctx_t *ctx, iui_node_t node, iui_a11y_role_t role) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    if (ctx->nodes.a11y[idx].role == role) return;
    iui_a11y_role_t prev = ctx->nodes.a11y[idx].role;
    ctx->nodes.a11y[idx].role = role;
    ctx->nodes.dirty[idx] |= IUI_DIRTY_A11Y;
    iui_a11y_push_change(ctx, prev == IUI_A11Y_ROLE_NONE ? IUI_A11Y_CHG_CREATED : IUI_A11Y_CHG_UPDATED,
                         node, iui_node_parent(ctx, node), role, ctx->nodes.a11y[idx].states);
}

void iui_a11y_set_label(iui_ctx_t *ctx, iui_node_t node, const char *label) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_a11y_t *a = &ctx->nodes.a11y[idx];
    if (a->label && label && strcmp(a->label, label) == 0) return;
    iui_mem_free(&ctx->alloc, a->label);
    a->label = label ? iui_strdup_alloc(&ctx->alloc, label) : NULL;
    ctx->nodes.dirty[idx] |= IUI_DIRTY_A11Y;
    iui_a11y_push_change(ctx, IUI_A11Y_CHG_UPDATED, node, iui_node_parent(ctx, node), a->role, a->states);
}

void iui_a11y_set_description(iui_ctx_t *ctx, iui_node_t node, const char *desc) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_a11y_t *a = &ctx->nodes.a11y[idx];
    iui_mem_free(&ctx->alloc, a->desc);
    a->desc = desc ? iui_strdup_alloc(&ctx->alloc, desc) : NULL;
    ctx->nodes.dirty[idx] |= IUI_DIRTY_A11Y;
    iui_a11y_push_change(ctx, IUI_A11Y_CHG_UPDATED, node, iui_node_parent(ctx, node), a->role, a->states);
}

void iui_a11y_set_value_str(iui_ctx_t *ctx, iui_node_t node, const char *val) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_a11y_t *a = &ctx->nodes.a11y[idx];
    if (a->value_str && val && strcmp(a->value_str, val) == 0) return;
    iui_mem_free(&ctx->alloc, a->value_str);
    a->value_str = val ? iui_strdup_alloc(&ctx->alloc, val) : NULL;
    ctx->nodes.dirty[idx] |= IUI_DIRTY_A11Y;
    iui_a11y_push_change(ctx, IUI_A11Y_CHG_VALUE, node, iui_node_parent(ctx, node), a->role, a->states);
}

void iui_a11y_set_value_range(iui_ctx_t *ctx, iui_node_t node, float val, float mn, float mx) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_a11y_t *a = &ctx->nodes.a11y[idx];
    a->value_num = val;
    a->value_min = mn;
    a->value_max = mx;
    ctx->nodes.dirty[idx] |= IUI_DIRTY_A11Y;
    iui_a11y_push_change(ctx, IUI_A11Y_CHG_VALUE, node, iui_node_parent(ctx, node), a->role, a->states);
}

void iui_a11y_set_states(iui_ctx_t *ctx, iui_node_t node, uint32_t state_mask, bool on) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_a11y_t *a = &ctx->nodes.a11y[idx];
    uint32_t next = on ? (a->states | state_mask) : (a->states & ~state_mask);
    if (next == a->states) return;
    a->states = next;
    ctx->nodes.dirty[idx] |= IUI_DIRTY_A11Y;
    iui_a11y_push_change(ctx, IUI_A11Y_CHG_UPDATED, node, iui_node_parent(ctx, node), a->role, a->states);
}

void iui_a11y_set_heading_level(iui_ctx_t *ctx, iui_node_t node, uint8_t level) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    ctx->nodes.a11y[idx].heading_level = level;
}

bool iui_a11y_get_info(const iui_ctx_t *ctx, iui_node_t node, iui_a11y_info_t *out) {
    uint32_t idx = 0u;
    if (!out || !iui_node_resolve(ctx, node, &idx)) return false;
    const iui_node_a11y_t *a = &ctx->nodes.a11y[idx];
    out->role          = a->role;
    out->states        = a->states;
    out->label         = a->label ? a->label : (ctx->nodes.content[idx].text ? ctx->nodes.content[idx].text : "");
    out->description   = a->desc ? a->desc : "";
    out->value_str     = a->value_str ? a->value_str : "";
    out->value_num     = a->value_num;
    out->value_min     = a->value_min;
    out->value_max     = a->value_max;
    out->heading_level = a->heading_level;
    return true;
}

const char *iui_a11y_role_name(iui_a11y_role_t role) {
    switch (role) {
        case IUI_A11Y_ROLE_WINDOW:      return "window";
        case IUI_A11Y_ROLE_GROUP:       return "group";
        case IUI_A11Y_ROLE_REGION:      return "region";
        case IUI_A11Y_ROLE_HEADING:     return "heading";
        case IUI_A11Y_ROLE_TEXT:        return "text";
        case IUI_A11Y_ROLE_BUTTON:      return "button";
        case IUI_A11Y_ROLE_CHECKBOX:    return "checkbox";
        case IUI_A11Y_ROLE_SWITCH:      return "switch";
        case IUI_A11Y_ROLE_RADIO:       return "radio";
        case IUI_A11Y_ROLE_SLIDER:      return "slider";
        case IUI_A11Y_ROLE_TEXTBOX:     return "textbox";
        case IUI_A11Y_ROLE_TABLIST:     return "tablist";
        case IUI_A11Y_ROLE_TAB:         return "tab";
        case IUI_A11Y_ROLE_TABPANEL:    return "tabpanel";
        case IUI_A11Y_ROLE_LIST:        return "list";
        case IUI_A11Y_ROLE_LISTITEM:    return "listitem";
        case IUI_A11Y_ROLE_MENU:        return "menu";
        case IUI_A11Y_ROLE_MENUITEM:    return "menuitem";
        case IUI_A11Y_ROLE_DIALOG:      return "dialog";
        case IUI_A11Y_ROLE_ALERT:       return "alert";
        case IUI_A11Y_ROLE_PROGRESSBAR: return "progressbar";
        case IUI_A11Y_ROLE_IMAGE:       return "image";
        case IUI_A11Y_ROLE_LINK:        return "link";
        case IUI_A11Y_ROLE_TOOLBAR:     return "toolbar";
        case IUI_A11Y_ROLE_TABLE:       return "table";
        case IUI_A11Y_ROLE_ROW:         return "row";
        case IUI_A11Y_ROLE_CELL:        return "cell";
        case IUI_A11Y_ROLE_TREE:        return "tree";
        case IUI_A11Y_ROLE_TREEITEM:    return "treeitem";
        case IUI_A11Y_ROLE_COMBOBOX:    return "combobox";
        case IUI_A11Y_ROLE_TOOLTIP:     return "tooltip";
        case IUI_A11Y_ROLE_SEPARATOR:   return "separator";
        case IUI_A11Y_ROLE_NONE:
        default:                        return "none";
    }
}

uint32_t iui_a11y_pending_changes(const iui_ctx_t *ctx) {
    return ctx ? ctx->a11y_change_count : 0u;
}

uint32_t iui_a11y_drain_changes(iui_ctx_t *ctx, iui_a11y_change_t *out, uint32_t max_count) {
    if (!ctx || ctx->a11y_change_count == 0u) return 0u;
    uint32_t n = ctx->a11y_change_count;
    if (out && max_count < n) n = max_count;
    if (out && n > 0u) memcpy(out, ctx->a11y_changes, (size_t)n * sizeof(iui_a11y_change_t));
    if (n < ctx->a11y_change_count) {
        memmove(ctx->a11y_changes, ctx->a11y_changes + n,
                (size_t)(ctx->a11y_change_count - n) * sizeof(iui_a11y_change_t));
        ctx->a11y_change_count -= n;
    } else {
        ctx->a11y_change_count = 0u;
    }
    return n;
}

/* ==================== Runtime WCAG 2.2 AA+ & Layout Auditor ==================== */

void iui_audit_report_init(iui_audit_report_t *rep, iui_alloc_t alloc) {
    if (!rep) return;
    memset(rep, 0, sizeof(*rep));
    rep->alloc = alloc.realloc_fn ? alloc : iui_alloc_default();
}

void iui_audit_report_free(iui_audit_report_t *rep) {
    if (!rep) return;
    iui_mem_free(&rep->alloc, rep->issues);
    rep->issues = NULL;
    rep->count  = 0u;
    rep->cap    = 0u;
}

static void iui_audit_push(iui_audit_report_t *rep, iui_audit_code_t code, iui_node_t node,
                           float measured, float required, const char *detail) {
    if (rep->count >= rep->cap) {
        uint32_t ncap = rep->cap ? rep->cap * 2u : 16u;
        iui_audit_issue_t *ni = (iui_audit_issue_t *)iui_mem_realloc(
            &rep->alloc, rep->issues, (size_t)ncap * sizeof(iui_audit_issue_t));
        if (!ni) return;
        rep->issues = ni;
        rep->cap    = ncap;
    }
    iui_audit_issue_t *it = &rep->issues[rep->count++];
    it->code     = code;
    it->node     = node;
    it->measured = measured;
    it->required = required;
    snprintf(it->detail, sizeof(it->detail), "%s", detail ? detail : "");
}

static bool iui_role_is_interactive(iui_a11y_role_t role) {
    switch (role) {
        case IUI_A11Y_ROLE_BUTTON:
        case IUI_A11Y_ROLE_CHECKBOX:
        case IUI_A11Y_ROLE_SWITCH:
        case IUI_A11Y_ROLE_RADIO:
        case IUI_A11Y_ROLE_SLIDER:
        case IUI_A11Y_ROLE_TEXTBOX:
        case IUI_A11Y_ROLE_TAB:
        case IUI_A11Y_ROLE_MENUITEM:
        case IUI_A11Y_ROLE_LINK:
        case IUI_A11Y_ROLE_COMBOBOX:
        case IUI_A11Y_ROLE_TREEITEM:
            return true;
        default:
            return false;
    }
}

static bool iui_subtree_has_text(const iui_ctx_t *ctx, uint32_t idx) {
    if (ctx->nodes.content[idx].text && ctx->nodes.content[idx].text_len > 0u) return true;
    for (uint32_t c = ctx->nodes.first_child[idx]; c != IUI_INVALID_IDX; c = ctx->nodes.next_sib[c]) {
        if (ctx->nodes.alive[c] && iui_subtree_has_text(ctx, c)) return true;
    }
    return false;
}

static void iui_audit_node_tag(const iui_ctx_t *ctx, uint32_t idx, char *buf, size_t cap) {
    const char *s = ctx->nodes.a11y[idx].label;
    if (!s || !s[0]) s = ctx->nodes.content[idx].text;
    if (s && s[0]) {
        size_t n = 0u;
        while (s[n] && s[n] != '\n' && n + 1u < cap && n < 24u) {
            buf[n] = (s[n] >= 32 && s[n] < 127) ? s[n] : ' ';
            n++;
        }
        buf[n] = '\0';
    } else {
        snprintf(buf, cap, "%s#%u", iui_a11y_role_name(ctx->nodes.a11y[idx].role), idx);
    }
}

static bool iui_audit_node_flow_visible(const iui_nodes_soa_t *n, uint32_t idx) {
    if (!n->alive[idx]) return false;
    if (n->layout_in[idx].display == IUI_DISPLAY_NONE) return false;
    if (n->layout_in[idx].pos != IUI_POS_RELATIVE) return false;
    if (n->a11y[idx].states & IUI_A11Y_STATE_HIDDEN) return false;
    if (n->style[idx].opacity <= 0.01f) return false;
    if (n->style[idx].has_transform) return false;
    const iui_rect_t *r = &n->layout_out[idx].rect;
    return r->w > 0.5f && r->h > 0.5f;
}

static void iui_audit_walk(const iui_ctx_t *ctx, uint32_t idx, uint32_t pidx,
                           float win_w, iui_rgba_t eff_bg,
                           bool inside_scroll_x, bool inside_scroll_y,
                           bool inside_transform, iui_audit_report_t *rep) {
    const iui_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || n->layout_in[idx].display == IUI_DISPLAY_NONE) return;
    if (n->a11y[idx].states & IUI_A11Y_STATE_HIDDEN) return;

    rep->nodes_checked++;
    iui_node_t h = iui_node_from_idx(ctx, idx);
    const iui_layout_in_t    *li = &n->layout_in[idx];
    const iui_layout_out_t   *lo = &n->layout_out[idx];
    const iui_style_t        *st = &n->style[idx];
    const iui_node_content_t *cn = &n->content[idx];
    const iui_node_a11y_t    *ay = &n->a11y[idx];
    bool has_xf = inside_transform || st->has_transform;
    bool visible_box = (st->opacity > 0.01f && lo->rect.w > 0.5f && lo->rect.h > 0.5f);

    /* Composite effective opaque background for WCAG contrast checking */
    iui_rgba_t cur_bg = eff_bg;
    if (st->bg_kind == IUI_BG_SOLID) {
        iui_rgba_t fill = (st->bg_tok != IUI_TOK_NONE)
                        ? iui_tok_color(&ctx->tokens, st->bg_tok) : st->bg_color;
        fill.a *= st->opacity;
        if (fill.a > 0.01f) cur_bg = iui_rgba_over(fill, eff_bg);
    } else if ((st->bg_kind == IUI_BG_LINEAR_GRAD || st->bg_kind == IUI_BG_RADIAL_GRAD) &&
               st->grad_stop_count >= 2u) {
        uint8_t last = st->grad_stop_count > 4u ? 3u : (uint8_t)(st->grad_stop_count - 1u);
        iui_rgba_t fill = iui_rgba_mix(st->grad_stops[0].color, st->grad_stops[last].color, 0.5f);
        fill.a *= st->opacity;
        if (fill.a > 0.01f) cur_bg = iui_rgba_over(fill, eff_bg);
    }

    /* 1. Horizontal viewport overflow outside horizontal scroll containers */
    if (!inside_scroll_x && lo->rect.w > 0.0f && (lo->rect.x + lo->rect.w) > win_w + 1.0f) {
        iui_audit_push(rep, IUI_AUDIT_OVERFLOW_X, h, lo->rect.x + lo->rect.w, win_w,
                       "Node overflows viewport width");
    }

    /* 2. Child-vs-parent horizontal and vertical overflow checks */
    if (pidx != IUI_INVALID_IDX && visible_box && li->pos == IUI_POS_RELATIVE && !has_xf) {
        const iui_layout_in_t  *pli = &n->layout_in[pidx];
        const iui_layout_out_t *plo = &n->layout_out[pidx];
        if (!pli->scroll_x && plo->rect.w > 0.5f) {
            float over_l = plo->rect.x - lo->rect.x;
            float over_r = (lo->rect.x + lo->rect.w) - (plo->rect.x + plo->rect.w);
            float over_x = fmaxf(over_l, over_r);
            if (over_x > 1.5f) {
                char tag[32], ptag[32], msg[128];
                iui_audit_node_tag(ctx, idx, tag, sizeof(tag));
                iui_audit_node_tag(ctx, pidx, ptag, sizeof(ptag));
                snprintf(msg, sizeof(msg), "Child '%s' overflows parent '%s' X by %.1fpx",
                         tag, ptag, (double)over_x);
                iui_audit_push(rep, IUI_AUDIT_CHILD_OVERFLOW_X, h, over_x, 1.5f, msg);
            }
        }
        if (!pli->scroll_y && plo->rect.h > 0.5f) {
            float over_t = plo->rect.y - lo->rect.y;
            float over_b = (lo->rect.y + lo->rect.h) - (plo->rect.y + plo->rect.h);
            float over_y = fmaxf(over_t, over_b);
            if (over_y > 1.5f) {
                char tag[32], ptag[32], msg[128];
                iui_audit_node_tag(ctx, idx, tag, sizeof(tag));
                iui_audit_node_tag(ctx, pidx, ptag, sizeof(ptag));
                snprintf(msg, sizeof(msg), "Child '%s' overflows parent '%s' Y by %.1fpx",
                         tag, ptag, (double)over_y);
                iui_audit_push(rep, IUI_AUDIT_CHILD_OVERFLOW_Y, h, over_y, 1.5f, msg);
            }
        }
    }

    /* 3. Text WCAG 2.2 AA contrast & text box overflow checks */
    if (n->kind[idx] == IUI_NODE_TEXT && cn->text_len > 0u) {
        iui_rgba_t fg = (cn->fg_tok != IUI_TOK_NONE)
                      ? iui_tok_color(&ctx->tokens, cn->fg_tok) : cn->fg_color;
        fg.a *= st->opacity;
        iui_rgba_t eff_fg = iui_rgba_over(fg, cur_bg);
        float fpx = iui_tok_font_px(&ctx->tokens, cn->type_role);
        float req = (fpx >= 24.0f) ? 3.0f : 4.5f;
        float cr  = iui_wcag_contrast(eff_fg, cur_bg);
        if (cr + 0.02f < req) {
            iui_audit_push(rep, IUI_AUDIT_CONTRAST_LOW, h, cr, req,
                           "Text contrast below WCAG 2.2 AA threshold");
        }

        if (visible_box && !has_xf) {
            float rem_px = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
            float pt = iui_len_resolve(li->pad.top,    lo->rect.h, rem_px, 0.0f);
            float pr = iui_len_resolve(li->pad.right,  lo->rect.w, rem_px, 0.0f);
            float pb = iui_len_resolve(li->pad.bottom, lo->rect.h, rem_px, 0.0f);
            float pl = iui_len_resolve(li->pad.left,   lo->rect.w, rem_px, 0.0f);
            float box_w = lo->rect.w > (pl + pr) ? (lo->rect.w - pl - pr) : 0.0f;
            float box_h = lo->rect.h > (pt + pb) ? (lo->rect.h - pt - pb) : 0.0f;
            char tag[32], msg[128];
            iui_audit_node_tag(ctx, idx, tag, sizeof(tag));

            if (!cn->wrap) {
                bool direct_scroll_x = (pidx != IUI_INVALID_IDX && n->layout_in[pidx].scroll_x);
                bool has_right_sib = false;
                if (pidx != IUI_INVALID_IDX && !direct_scroll_x &&
                    (n->layout_in[pidx].dir == IUI_DIR_ROW || n->layout_in[pidx].dir == IUI_DIR_ROW_REV)) {
                    for (uint32_t s = n->next_sib[idx]; s != IUI_INVALID_IDX; s = n->next_sib[s]) {
                        if (iui_audit_node_flow_visible(n, s)) { has_right_sib = true; break; }
                    }
                }
                if (!inside_scroll_x || has_right_sib) {
                    iui_vec2_t ts = iui_layout_measure_text_node(ctx, idx, 1e6f);
                    if (cn->overflow != IUI_TEXT_ELLIPSIS && ts.x > box_w + 2.5f) {
                        snprintf(msg, sizeof(msg), "Text '%s' width %.1fpx > box %.1fpx",
                                 tag, (double)ts.x, (double)box_w);
                        iui_audit_push(rep, IUI_AUDIT_TEXT_OVERFLOW, h, ts.x, box_w, msg);
                    } else if (!inside_scroll_y && ts.y > box_h + 2.5f) {
                        snprintf(msg, sizeof(msg), "Text '%s' height %.1fpx > box %.1fpx",
                                 tag, (double)ts.y, (double)box_h);
                        iui_audit_push(rep, IUI_AUDIT_TEXT_OVERFLOW, h, ts.y, box_h, msg);
                    }
                }
            } else {
                iui_vec2_t ts = iui_layout_measure_text_node(ctx, idx, box_w);
                if (ts.y > box_h + 2.5f) {
                    snprintf(msg, sizeof(msg), "Wrapped text '%s' height %.1fpx > box %.1fpx",
                             tag, (double)ts.y, (double)box_h);
                    iui_audit_push(rep, IUI_AUDIT_TEXT_OVERFLOW, h, ts.y, box_h, msg);
                } else if (!inside_scroll_x && ts.x > box_w + 2.5f) {
                    snprintf(msg, sizeof(msg), "Wrapped text '%s' word width %.1fpx > box %.1fpx",
                             tag, (double)ts.x, (double)box_w);
                    iui_audit_push(rep, IUI_AUDIT_TEXT_OVERFLOW, h, ts.x, box_w, msg);
                }
            }
        }
    }

    /* 4. Interactive hit target size >= 24x24 px (WCAG 2.5.8) & non-empty accessible label */
    bool interactive = iui_role_is_interactive(ay->role) ||
                       ((ay->states & IUI_A11Y_STATE_FOCUSABLE) != 0u);
    if (interactive && !(ay->states & IUI_A11Y_STATE_DISABLED)) {
        float min_dim = lo->rect.w < lo->rect.h ? lo->rect.w : lo->rect.h;
        if (min_dim < 24.0f - 0.1f) {
            iui_audit_push(rep, IUI_AUDIT_HIT_TARGET_SMALL, h, min_dim, 24.0f,
                           "Interactive target smaller than 24x24 px (WCAG 2.5.8)");
        }
        bool has_label = (ay->label && ay->label[0] != '\0') || iui_subtree_has_text(ctx, idx);
        if (!has_label) {
            iui_audit_push(rep, IUI_AUDIT_A11Y_LABEL_EMPTY, h, 0.0f, 1.0f,
                           "Interactive control missing accessible label");
        }
    }

    /* 5. Unintentionally dimmed artwork check */
    if (n->kind[idx] == IUI_NODE_IMAGE && !cn->image_dimmed && cn->image_tint.a < 0.90f) {
        iui_audit_push(rep, IUI_AUDIT_ARTWORK_DIMMED, h, cn->image_tint.a, 0.90f,
                       "Artwork tint alpha < 0.90 without explicit dimmed flag");
    }

    /* 6. Focused element completely clipped out of view */
    if ((ay->states & IUI_A11Y_STATE_FOCUSED) != 0u) {
        iui_rect_t vis = iui_rect_intersect(lo->rect, lo->clip_rect);
        if (vis.w <= 0.0f || vis.h <= 0.0f) {
            iui_audit_push(rep, IUI_AUDIT_FOCUS_OUT_OF_VIEW, h, 0.0f, 1.0f,
                           "Focused node is completely clipped out of view");
        }
    }

    /* 7. Sibling overlap check inside flex/grid parents */
    if (visible_box && !has_xf &&
        (li->display == IUI_DISPLAY_FLEX || li->display == IUI_DISPLAY_GRID)) {
        for (uint32_t a = n->first_child[idx]; a != IUI_INVALID_IDX; a = n->next_sib[a]) {
            if (!iui_audit_node_flow_visible(n, a)) continue;
            const iui_rect_t ra = n->layout_out[a].rect;
            for (uint32_t b = n->next_sib[a]; b != IUI_INVALID_IDX; b = n->next_sib[b]) {
                if (!iui_audit_node_flow_visible(n, b)) continue;
                const iui_rect_t rb = n->layout_out[b].rect;
                float ov_x = fminf(ra.x + ra.w, rb.x + rb.w) - fmaxf(ra.x, rb.x);
                if (ov_x <= 2.0f) continue;
                float ov_y = fminf(ra.y + ra.h, rb.y + rb.h) - fmaxf(ra.y, rb.y);
                if (ov_y > 2.0f) {
                    char ta[32], tb[32], msg[128];
                    iui_audit_node_tag(ctx, a, ta, sizeof(ta));
                    iui_audit_node_tag(ctx, b, tb, sizeof(tb));
                    snprintf(msg, sizeof(msg), "Siblings '%s' & '%s' overlap %.1fx%.1fpx",
                             ta, tb, (double)ov_x, (double)ov_y);
                    iui_audit_push(rep, IUI_AUDIT_SIBLING_OVERLAP, iui_node_from_idx(ctx, b),
                                   fminf(ov_x, ov_y), 2.0f, msg);
                }
            }
        }
    }

    bool next_scroll_x = inside_scroll_x || li->scroll_x;
    bool next_scroll_y = inside_scroll_y || li->scroll_y;
    for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
        iui_audit_walk(ctx, c, idx, win_w, cur_bg, next_scroll_x, next_scroll_y, has_xf, rep);
    }
}

bool iui_audit_window(const iui_ctx_t *ctx, iui_win_t win, iui_audit_report_t *rep) {
    if (!ctx || !rep) return false;
    rep->count         = 0u;
    rep->nodes_checked = 0u;
    uint32_t widx = 0u, ridx = 0u;
    if (!iui_win_resolve(ctx, win, &widx)) return false;
    if (!iui_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return false;

    iui_rgba_t base_bg = ctx->tokens.surface_base;
    base_bg.a = 1.0f;
    iui_audit_walk(ctx, ridx, IUI_INVALID_IDX, ctx->wins.w[widx], base_bg, false, false, false, rep);
    return rep->count == 0u;
}

const char *iui_audit_code_name(iui_audit_code_t code) {
    switch (code) {
        case IUI_AUDIT_OVERFLOW_X:        return "OVERFLOW_X";
        case IUI_AUDIT_CONTRAST_LOW:      return "CONTRAST_LOW";
        case IUI_AUDIT_HIT_TARGET_SMALL:  return "HIT_TARGET_SMALL";
        case IUI_AUDIT_A11Y_LABEL_EMPTY:  return "A11Y_LABEL_EMPTY";
        case IUI_AUDIT_ARTWORK_DIMMED:    return "ARTWORK_DIMMED";
        case IUI_AUDIT_FOCUS_OUT_OF_VIEW: return "FOCUS_OUT_OF_VIEW";
        case IUI_AUDIT_CHILD_OVERFLOW_X:  return "CHILD_OVERFLOW_X";
        case IUI_AUDIT_CHILD_OVERFLOW_Y:  return "CHILD_OVERFLOW_Y";
        case IUI_AUDIT_TEXT_OVERFLOW:     return "TEXT_OVERFLOW";
        case IUI_AUDIT_SIBLING_OVERLAP:   return "SIBLING_OVERLAP";
        default:                          return "UNKNOWN";
    }
}

/* ==================== Pure-C11 JSON Serializers ==================== */

static void iui_json_append_escaped(iui_str_buf_t *out, const char *s) {
    iui_str_buf_append_cstr(out, "\"");
    for (const char *p = s ? s : ""; *p; p++) {
        if (*p == '"' || *p == '\\') {
            char esc[2] = { '\\', *p };
            iui_str_buf_append(out, esc, 2u);
        } else if (*p == '\n') {
            iui_str_buf_append_cstr(out, "\\n");
        } else {
            iui_str_buf_append(out, p, 1u);
        }
    }
    iui_str_buf_append_cstr(out, "\"");
}

bool iui_audit_write_json(const iui_audit_report_t *rep, iui_str_buf_t *out) {
    if (!rep || !out) return false;
    iui_str_buf_clear(out);
    char hdr[128];
    snprintf(hdr, sizeof(hdr), "{\"ok\":%s,\"nodes_checked\":%u,\"issue_count\":%u,\"issues\":[",
             rep->count == 0u ? "true" : "false", rep->nodes_checked, rep->count);
    iui_str_buf_append_cstr(out, hdr);
    for (uint32_t i = 0; i < rep->count; i++) {
        const iui_audit_issue_t *it = &rep->issues[i];
        if (i > 0u) iui_str_buf_append_cstr(out, ",");
        char item[160];
        snprintf(item, sizeof(item), "{\"code\":\"%s\",\"node\":%u,\"measured\":%.2f,\"required\":%.2f,\"detail\":",
                 iui_audit_code_name(it->code), it->node.raw, (double)it->measured, (double)it->required);
        iui_str_buf_append_cstr(out, item);
        iui_json_append_escaped(out, it->detail);
        iui_str_buf_append_cstr(out, "}");
    }
    iui_str_buf_append_cstr(out, "]}");
    return true;
}

static void iui_a11y_dump_node_rec(const iui_ctx_t *ctx, uint32_t idx, iui_str_buf_t *out) {
    const iui_nodes_soa_t *n = &ctx->nodes;
    const iui_node_a11y_t *a = &n->a11y[idx];
    const iui_rect_t r = n->layout_out[idx].rect;
    const char *label = a->label ? a->label : (n->content[idx].text ? n->content[idx].text : "");

    char buf[160];
    snprintf(buf, sizeof(buf), "{\"id\":%u,\"role\":\"%s\",\"rect\":[%.1f,%.1f,%.1f,%.1f],\"label\":",
             iui_node_from_idx(ctx, idx).raw, iui_a11y_role_name(a->role),
             (double)r.x, (double)r.y, (double)r.w, (double)r.h);
    iui_str_buf_append_cstr(out, buf);
    iui_json_append_escaped(out, label);
    iui_str_buf_append_cstr(out, ",\"children\":[");

    bool first = true;
    for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
        if (!n->alive[c] || n->layout_in[c].display == IUI_DISPLAY_NONE) continue;
        if (!first) iui_str_buf_append_cstr(out, ",");
        first = false;
        iui_a11y_dump_node_rec(ctx, c, out);
    }
    iui_str_buf_append_cstr(out, "]}");
}

bool iui_a11y_dump_json(const iui_ctx_t *ctx, iui_win_t win, iui_str_buf_t *out) {
    if (!ctx || !out) return false;
    uint32_t widx = 0u, ridx = 0u;
    if (!iui_win_resolve(ctx, win, &widx)) return false;
    if (!iui_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return false;
    iui_str_buf_clear(out);
    iui_a11y_dump_node_rec(ctx, ridx, out);
    return true;
}

static bool iui_a11y_find_rec(const iui_ctx_t *ctx, uint32_t idx, const char *needle,
                              bool exact, iui_node_t *out) {
    const iui_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || n->layout_in[idx].display == IUI_DISPLAY_NONE) return false;
    if (n->a11y[idx].states & IUI_A11Y_STATE_HIDDEN) return false;
    const iui_node_a11y_t *a = &n->a11y[idx];
    const char *lbl = a->label ? a->label : (n->content[idx].text ? n->content[idx].text : NULL);
    bool match = false;
    if (lbl && lbl[0]) {
        match = exact ? (strcmp(lbl, needle) == 0) : (strstr(lbl, needle) != NULL);
    }
    if (match && n->layout_out[idx].rect.w > 0.5f && n->layout_out[idx].rect.h > 0.5f) {
        if (iui_role_is_interactive(a->role) || (a->states & IUI_A11Y_STATE_FOCUSABLE) ||
            n->ev_head[idx] != IUI_INVALID_IDX) {
            *out = iui_node_from_idx(ctx, idx);
            return true;
        }
    }
    /* Visit children in reverse z/DOM order so top overlays (menus, modals, popovers) win! */
    for (uint32_t c = n->last_child[idx]; c != IUI_INVALID_IDX; c = n->prev_sib[c]) {
        if (iui_a11y_find_rec(ctx, c, needle, exact, out)) return true;
    }
    if (match && n->layout_out[idx].rect.w > 0.5f && n->layout_out[idx].rect.h > 0.5f) {
        *out = iui_node_from_idx(ctx, idx);
        return true;
    }
    return false;
}

iui_node_t iui_a11y_find_by_label(const iui_ctx_t *ctx, iui_win_t win, const char *label_substr) {
    if (!ctx || !label_substr || !label_substr[0]) return IUI_NODE_NULL;
    uint32_t widx = 0u, ridx = 0u;
    if (!iui_win_resolve(ctx, win, &widx)) return IUI_NODE_NULL;
    if (!iui_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return IUI_NODE_NULL;
    iui_node_t found = IUI_NODE_NULL;
    if (iui_a11y_find_rec(ctx, ridx, label_substr, true, &found)) return found;
    if (iui_a11y_find_rec(ctx, ridx, label_substr, false, &found)) return found;
    return IUI_NODE_NULL;
}
