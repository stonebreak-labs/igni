#include "iui_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== Persistent OS Accessibility Tree ==================== */

#define IUI_A11Y_MAX_CHANGES 4096u

void iui_a11y_push_change(iui_ctx_t *ctx, iui_a11y_change_kind_t kind,
                          iui_node_t node, iui_node_t parent,
                          iui_a11y_role_t role, uint32_t states) {
    if (!ctx) return;
    if (ctx->a11y_change_count >= ctx->a11y_change_cap) {
        if (ctx->a11y_change_cap < IUI_A11Y_MAX_CHANGES) {
            uint32_t ncap = ctx->a11y_change_cap ? ctx->a11y_change_cap * 2u : 64u;
            if (ncap > IUI_A11Y_MAX_CHANGES) ncap = IUI_A11Y_MAX_CHANGES;
            iui_a11y_change_t *nc = (iui_a11y_change_t *)iui_mem_realloc(
                &ctx->alloc, NULL, (size_t)ncap * sizeof(iui_a11y_change_t));
            if (!nc) return;
            /* Linearize existing ring entries starting at index 0 */
            for (uint32_t i = 0u; i < ctx->a11y_change_count; i++) {
                nc[i] = ctx->a11y_changes[(ctx->a11y_change_head + i) % ctx->a11y_change_cap];
            }
            iui_mem_free(&ctx->alloc, ctx->a11y_changes);
            ctx->a11y_changes     = nc;
            ctx->a11y_change_head = 0u;
            ctx->a11y_change_cap  = ncap;
        } else {
            /* Bounded ring full (e.g. Native Linux without a drainer): overwrite oldest entry in O(1) */
            ctx->a11y_change_head = (ctx->a11y_change_head + 1u) % ctx->a11y_change_cap;
            ctx->a11y_change_count--;
            ctx->a11y_change_overflow = true;
        }
    }
    uint32_t tail = (ctx->a11y_change_head + ctx->a11y_change_count) % ctx->a11y_change_cap;
    iui_a11y_change_t *c = &ctx->a11y_changes[tail];
    c->kind   = kind;
    c->node   = node;
    c->parent = parent;
    c->role   = role;
    c->states = states;
    ctx->a11y_change_count++;
}

void iui_a11y_free_node_strings(iui_ctx_t *ctx, uint32_t node_idx) {
    iui_node_a11y_t *a = iui_node_a11y_mut_if(ctx, node_idx);
    if (!a) return;
    iui_mem_free(&ctx->alloc, a->label);
    iui_mem_free(&ctx->alloc, a->desc);
    iui_mem_free(&ctx->alloc, a->value_str);
    a->label     = NULL;
    a->desc      = NULL;
    a->value_str = NULL;
}

void iui_a11y_shutdown_ctx(iui_ctx_t *ctx) {
    iui_mem_free(&ctx->alloc, ctx->a11y_changes);
    ctx->a11y_changes         = NULL;
    ctx->a11y_change_head     = 0u;
    ctx->a11y_change_count    = 0u;
    ctx->a11y_change_cap      = 0u;
    ctx->a11y_change_overflow = false;
}

void iui_a11y_set_role(iui_ctx_t *ctx, iui_node_t node, iui_a11y_role_t role) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_a11y_role_t prev = iui_node_a11y_role(ctx, idx);
    if (prev == role) return;
    iui_node_a11y_t *a = iui_node_a11y_ensure(ctx, idx);
    if (!a) return;
    a->role = role;
    ctx->nodes.dirty[idx] |= IUI_DIRTY_A11Y;
    iui_a11y_push_change(ctx, prev == IUI_A11Y_ROLE_NONE ? IUI_A11Y_CHG_CREATED : IUI_A11Y_CHG_UPDATED,
                         node, iui_node_parent(ctx, node), role, a->states);
}

void iui_a11y_set_label(iui_ctx_t *ctx, iui_node_t node, const char *label) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_a11y_t *a = label ? iui_node_a11y_ensure(ctx, idx) : iui_node_a11y_mut_if(ctx, idx);
    if (!a) return;
    if (a->label && label && strcmp(a->label, label) == 0) return;
    if (!a->label && !label) return;
    iui_mem_free(&ctx->alloc, a->label);
    a->label = label ? iui_strdup_alloc(&ctx->alloc, label) : NULL;
    ctx->nodes.dirty[idx] |= IUI_DIRTY_A11Y;
    iui_a11y_push_change(ctx, IUI_A11Y_CHG_UPDATED, node, iui_node_parent(ctx, node), a->role, a->states);
}

void iui_a11y_set_description(iui_ctx_t *ctx, iui_node_t node, const char *desc) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_a11y_t *a = desc ? iui_node_a11y_ensure(ctx, idx) : iui_node_a11y_mut_if(ctx, idx);
    if (!a) return;
    iui_mem_free(&ctx->alloc, a->desc);
    a->desc = desc ? iui_strdup_alloc(&ctx->alloc, desc) : NULL;
    ctx->nodes.dirty[idx] |= IUI_DIRTY_A11Y;
    iui_a11y_push_change(ctx, IUI_A11Y_CHG_UPDATED, node, iui_node_parent(ctx, node), a->role, a->states);
}

void iui_a11y_set_value_str(iui_ctx_t *ctx, iui_node_t node, const char *val) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_a11y_t *a = val ? iui_node_a11y_ensure(ctx, idx) : iui_node_a11y_mut_if(ctx, idx);
    if (!a) return;
    if (a->value_str && val && strcmp(a->value_str, val) == 0) return;
    iui_mem_free(&ctx->alloc, a->value_str);
    a->value_str = val ? iui_strdup_alloc(&ctx->alloc, val) : NULL;
    ctx->nodes.dirty[idx] |= IUI_DIRTY_A11Y;
    iui_a11y_push_change(ctx, IUI_A11Y_CHG_VALUE, node, iui_node_parent(ctx, node), a->role, a->states);
}

void iui_a11y_set_value_range(iui_ctx_t *ctx, iui_node_t node, float val, float mn, float mx) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_a11y_t *a = iui_node_a11y_ensure(ctx, idx);
    if (!a) return;
    a->value_num = val;
    a->value_min = mn;
    a->value_max = mx;
    ctx->nodes.dirty[idx] |= IUI_DIRTY_A11Y;
    iui_a11y_push_change(ctx, IUI_A11Y_CHG_VALUE, node, iui_node_parent(ctx, node), a->role, a->states);
}

void iui_a11y_set_states(iui_ctx_t *ctx, iui_node_t node, uint32_t state_mask, bool on) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    uint32_t cur = iui_node_a11y_states(ctx, idx);
    uint32_t next = on ? (cur | state_mask) : (cur & ~state_mask);
    if (next == cur) return;
    iui_node_a11y_t *a = iui_node_a11y_ensure(ctx, idx);
    if (!a) return;
    a->states = next;
    ctx->nodes.dirty[idx] |= IUI_DIRTY_A11Y;
    iui_a11y_push_change(ctx, IUI_A11Y_CHG_UPDATED, node, iui_node_parent(ctx, node), a->role, a->states);
}

void iui_a11y_set_heading_level(iui_ctx_t *ctx, iui_node_t node, uint8_t level) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_a11y_t *a = iui_node_a11y_ensure(ctx, idx);
    if (!a || a->heading_level == level) return;
    a->heading_level = level;
    ctx->nodes.dirty[idx] |= IUI_DIRTY_A11Y;
    iui_a11y_push_change(ctx, IUI_A11Y_CHG_UPDATED, node, iui_node_parent(ctx, node), a->role, a->states);
}

bool iui_a11y_get_info(const iui_ctx_t *ctx, iui_node_t node, iui_a11y_info_t *out) {
    uint32_t idx = 0u;
    if (!out || !iui_node_resolve(ctx, node, &idx)) return false;
    const iui_node_a11y_t *a = iui_node_a11y_ro(ctx, idx);
    const iui_node_content_t *cn = iui_node_content_ro(ctx, idx);
    const char *txt = (cn && cn->text) ? cn->text : NULL;
    out->role          = iui_node_a11y_role(ctx, idx);
    out->states        = a ? a->states : 0u;
    out->label         = (a && a->label) ? a->label : (txt ? txt : "");
    out->description   = (a && a->desc) ? a->desc : "";
    out->value_str     = (a && a->value_str) ? a->value_str : "";
    out->value_num     = a ? a->value_num : 0.0f;
    out->value_min     = a ? a->value_min : 0.0f;
    out->value_max     = a ? a->value_max : 0.0f;
    uint8_t hlevel     = a ? a->heading_level : 0u;
    if (out->role == IUI_A11Y_ROLE_HEADING && hlevel == 0u && cn) {
        if (cn->type_role == IUI_TYPE_DISPLAY || cn->type_role == IUI_TYPE_H1) hlevel = 1u;
        else if (cn->type_role == IUI_TYPE_H2) hlevel = 2u;
        else if (cn->type_role == IUI_TYPE_H3) hlevel = 3u;
    }
    out->heading_level = hlevel;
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
    if (!ctx || ctx->a11y_change_count == 0u || ctx->a11y_change_cap == 0u) return 0u;
    uint32_t n = ctx->a11y_change_count;
    if (out && max_count < n) n = max_count;
    if (out && n > 0u) {
        uint32_t first_chunk = ctx->a11y_change_cap - ctx->a11y_change_head;
        if (first_chunk > n) first_chunk = n;
        memcpy(out, ctx->a11y_changes + ctx->a11y_change_head,
               (size_t)first_chunk * sizeof(iui_a11y_change_t));
        if (n > first_chunk) {
            memcpy(out + first_chunk, ctx->a11y_changes,
                   (size_t)(n - first_chunk) * sizeof(iui_a11y_change_t));
        }
    }
    ctx->a11y_change_head = (ctx->a11y_change_head + n) % ctx->a11y_change_cap;
    ctx->a11y_change_count -= n;
    if (ctx->a11y_change_count == 0u) {
        ctx->a11y_change_head     = 0u;
        ctx->a11y_change_overflow = false;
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

static bool iui_role_is_form_control(iui_a11y_role_t role) {
    switch (role) {
        case IUI_A11Y_ROLE_TEXTBOX:
        case IUI_A11Y_ROLE_COMBOBOX:
        case IUI_A11Y_ROLE_SLIDER:
        case IUI_A11Y_ROLE_CHECKBOX:
        case IUI_A11Y_ROLE_SWITCH:
        case IUI_A11Y_ROLE_RADIO:
            return true;
        default:
            return false;
    }
}

static bool iui_str_has_non_ws(const char *s) {
    if (!s) return false;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') return true;
    }
    return false;
}

static bool iui_tok_is_neutral_surface(uint8_t bg_tok) {
    switch ((iui_color_tok_t)bg_tok) {
        case IUI_TOK_SURFACE_BASE:
        case IUI_TOK_SURFACE_CARD:
        case IUI_TOK_SURFACE_ELEVATED:
        case IUI_TOK_SURFACE_POPOVER:
        case IUI_TOK_SURFACE_HOVER:
        case IUI_TOK_SURFACE_TINTED:
        case IUI_TOK_SURFACE_SCRIM:
            return true;
        default:
            return false;
    }
}

static iui_rgba_t iui_audit_resolve_node_bg(const iui_ctx_t *ctx, uint32_t idx, iui_rgba_t eff_bg) {
    const iui_style_hot_t *st = &ctx->nodes.style_hot[idx];
    const iui_style_ext_t *sx = iui_node_style_ext_ro(ctx, idx);
    iui_rgba_t cur_bg = eff_bg;
    if (st->bg_kind == (uint8_t)IUI_BG_SOLID) {
        iui_rgba_t fill = (st->bg_tok != (uint8_t)IUI_TOK_NONE)
                        ? iui_tok_color(&ctx->tokens, (iui_color_tok_t)st->bg_tok) : st->bg_color;
        fill.a *= st->opacity;
        if (fill.a > 0.01f) cur_bg = iui_rgba_over(fill, eff_bg);
    } else if ((st->bg_kind == (uint8_t)IUI_BG_LINEAR_GRAD || st->bg_kind == (uint8_t)IUI_BG_RADIAL_GRAD) &&
               sx && sx->grad_stop_count >= 2u) {
        uint8_t last = sx->grad_stop_count > 4u ? 3u : (uint8_t)(sx->grad_stop_count - 1u);
        iui_rgba_t fill = iui_rgba_mix(sx->grad_stops[0].color, sx->grad_stops[last].color, 0.5f);
        fill.a *= st->opacity;
        if (fill.a > 0.01f) cur_bg = iui_rgba_over(fill, eff_bg);
    }
    return cur_bg;
}

static float iui_audit_node_border_contrast(const iui_ctx_t *ctx, uint32_t idx, iui_rgba_t against_bg) {
    const iui_style_hot_t *st = &ctx->nodes.style_hot[idx];
    if (st->border_w < 0.5f) return 0.0f;
    iui_rgba_t bd = (st->border_tok != (uint8_t)IUI_TOK_NONE)
                  ? iui_tok_color(&ctx->tokens, (iui_color_tok_t)st->border_tok)
                  : iui_node_border_color_raw(ctx, idx);
    bd.a *= st->opacity;
    if (bd.a <= 0.01f) return 0.0f;
    return iui_wcag_contrast(iui_rgba_over(bd, against_bg), against_bg);
}

static float iui_audit_subtree_max_ui_contrast(const iui_ctx_t *ctx, uint32_t idx, iui_rgba_t eff_bg) {
    const iui_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || iui_node_is_display_hidden(ctx, idx)) return 0.0f;
    if (iui_node_a11y_states(ctx, idx) & IUI_A11Y_STATE_HIDDEN) return 0.0f;
    const iui_style_hot_t *st = &n->style_hot[idx];
    if (st->opacity <= 0.01f) return 0.0f;

    iui_rgba_t cur_bg = iui_audit_resolve_node_bg(ctx, idx, eff_bg);
    float best = 0.0f;

    if (st->bg_kind == (uint8_t)IUI_BG_SOLID) {
        iui_rgba_t fill = (st->bg_tok != (uint8_t)IUI_TOK_NONE)
                        ? iui_tok_color(&ctx->tokens, (iui_color_tok_t)st->bg_tok) : st->bg_color;
        fill.a *= st->opacity;
        if (fill.a > 0.01f) {
            float cr = iui_wcag_contrast(iui_rgba_over(fill, eff_bg), eff_bg);
            if (cr > best) best = cr;
        }
    }
    float bcr = iui_audit_node_border_contrast(ctx, idx, eff_bg);
    if (bcr > best) best = bcr;

    const iui_node_content_t *cn = iui_node_content_ro(ctx, idx);
    if (cn && n->kind[idx] == IUI_NODE_ICON && cn->icon != IUI_ICON_NONE) {
        iui_rgba_t fg = (cn->fg_tok != IUI_TOK_NONE)
                      ? iui_tok_color(&ctx->tokens, cn->fg_tok) : cn->fg_color;
        fg.a *= st->opacity;
        if (fg.a > 0.01f) {
            float cr = iui_wcag_contrast(iui_rgba_over(fg, cur_bg), cur_bg);
            if (cr > best) best = cr;
        }
    }
    if (cn && n->kind[idx] == IUI_NODE_VECTOR && cn->path_count > 0u) {
        if (cn->vec_fill.a > 0.01f) {
            iui_rgba_t vf = cn->vec_fill; vf.a *= st->opacity;
            float cr = iui_wcag_contrast(iui_rgba_over(vf, cur_bg), cur_bg);
            if (cr > best) best = cr;
        }
        if (cn->vec_stroke.a > 0.01f && cn->vec_stroke_w > 0.0f) {
            iui_rgba_t vs = cn->vec_stroke; vs.a *= st->opacity;
            float cr = iui_wcag_contrast(iui_rgba_over(vs, cur_bg), cur_bg);
            if (cr > best) best = cr;
        }
    }

    for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
        if (n->kind[c] == IUI_NODE_TEXT) continue;
        float ccr = iui_audit_subtree_max_ui_contrast(ctx, c, cur_bg);
        if (ccr > best) best = ccr;
    }
    return best;
}

static bool iui_a11y_is_ancestor_or_eq(const iui_ctx_t *ctx, iui_node_t anc, iui_node_t desc) {
    iui_node_t cur = desc;
    while (!iui_node_is_null(cur)) {
        if (iui_node_eq(cur, anc)) return true;
        cur = iui_node_parent(ctx, cur);
    }
    return false;
}

bool iui_a11y_check_focus_obscured(const iui_ctx_t *ctx, iui_win_t win,
                                   iui_node_t node, iui_node_t *out_obscuring_node) {
    if (out_obscuring_node) *out_obscuring_node = IUI_NODE_NULL;
    uint32_t widx = 0u, nidx = 0u;
    if (!iui_win_resolve(ctx, win, &widx) || !iui_node_resolve(ctx, node, &nidx)) return false;
    if (iui_node_is_display_hidden(ctx, nidx)) return false;
    if (iui_node_a11y_states(ctx, nidx) & IUI_A11Y_STATE_HIDDEN) return false;
    if (ctx->nodes.style_hot[nidx].opacity <= 0.01f) return false;

    const iui_layout_out_t *lo = &ctx->nodes.layout_out[nidx];
    iui_rect_t vp = { 0.0f, 0.0f, ctx->wins.w[widx], ctx->wins.h[widx] };
    iui_rect_t vis = iui_rect_intersect(iui_rect_intersect(lo->rect, lo->clip_rect), vp);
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

    iui_node_t obs = IUI_NODE_NULL;
    for (int i = 0; i < 5; i++) {
        iui_node_t hit = iui_hit_test(ctx, win, pts[i][0], pts[i][1], NULL);
        if (iui_node_is_null(hit)) return false;
        if (iui_node_eq(hit, node) ||
            iui_a11y_is_ancestor_or_eq(ctx, node, hit) ||
            iui_a11y_is_ancestor_or_eq(ctx, hit, node)) {
            return false;
        }
        if (iui_node_is_null(obs)) obs = hit;
    }
    if (out_obscuring_node) *out_obscuring_node = obs;
    return true;
}

static bool iui_subtree_has_text(const iui_ctx_t *ctx, uint32_t idx) {
    const iui_node_content_t *c = iui_node_content_ro(ctx, idx);
    if (c && c->text && c->text_len > 0u) return true;
    for (uint32_t ch = ctx->nodes.first_child[idx]; ch != IUI_INVALID_IDX; ch = ctx->nodes.next_sib[ch]) {
        if (ctx->nodes.alive[ch] && iui_subtree_has_text(ctx, ch)) return true;
    }
    return false;
}

static void iui_audit_node_tag(const iui_ctx_t *ctx, uint32_t idx, char *buf, size_t cap) {
    const char *s = iui_node_a11y_label_ro(ctx, idx);
    if (!s || !s[0]) s = iui_node_text_ro(ctx, idx);
    if (s && s[0]) {
        size_t n = 0u;
        while (s[n] && s[n] != '\n' && n + 1u < cap && n < 24u) {
            buf[n] = (s[n] >= 32 && s[n] < 127) ? s[n] : ' ';
            n++;
        }
        buf[n] = '\0';
    } else {
        snprintf(buf, cap, "%s#%u", iui_a11y_role_name(iui_node_a11y_role(ctx, idx)), idx);
    }
}

static bool iui_audit_node_flow_visible(const iui_ctx_t *ctx, uint32_t idx) {
    const iui_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx]) return false;
    if (iui_node_is_display_hidden(ctx, idx)) return false;
    if (n->layout_hot[idx].pos != (uint8_t)IUI_POS_RELATIVE) return false;
    if (iui_node_a11y_states(ctx, idx) & IUI_A11Y_STATE_HIDDEN) return false;
    if (n->style_hot[idx].opacity <= 0.01f) return false;
    if (iui_node_has_transform(ctx, idx)) return false;
    const iui_rect_t *r = &n->layout_out[idx].rect;
    return r->w > 0.5f && r->h > 0.5f;
}

static void iui_audit_walk(const iui_ctx_t *ctx, uint32_t idx, uint32_t pidx,
                           float win_w, float clip_r_x, iui_rgba_t eff_bg,
                           bool inside_scroll_x, bool can_scroll_x, bool inside_scroll_y,
                           bool has_portal_bounds, iui_rect_t portal_r,
                           bool portal_scroll_x, bool portal_scroll_y,
                           bool inside_transform, bool inside_disabled,
                           uint8_t *prev_heading_level, iui_audit_report_t *rep) {
    const iui_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || iui_node_is_display_hidden(ctx, idx)) return;
    uint32_t a11y_st = iui_node_a11y_states(ctx, idx);
    if (a11y_st & IUI_A11Y_STATE_HIDDEN) return;

    rep->nodes_checked++;
    iui_node_t h = iui_node_from_idx(ctx, idx);
    const iui_layout_hot_t   *li = &n->layout_hot[idx];
    const iui_layout_out_t   *lo = &n->layout_out[idx];
    const iui_style_hot_t    *st = &n->style_hot[idx];
    const iui_style_ext_t    *sx = iui_node_style_ext_ro(ctx, idx);
    const iui_node_content_t *cn = iui_node_content_ro(ctx, idx);
    const iui_node_a11y_t    *ay = iui_node_a11y_ro(ctx, idx);
    iui_a11y_role_t a11y_role = iui_node_a11y_role(ctx, idx);
    bool has_xf = inside_transform || (sx && sx->has_transform);
    bool is_disabled = inside_disabled || ((a11y_st & IUI_A11Y_STATE_DISABLED) != 0u);
    bool visible_box = (st->opacity > 0.01f && lo->rect.w > 0.5f && lo->rect.h > 0.5f);

    /* Composite effective opaque background for WCAG contrast checking */
    iui_rgba_t cur_bg = iui_audit_resolve_node_bg(ctx, idx, eff_bg);

    /* 1. Horizontal viewport overflow outside horizontal scroll containers */
    if (!inside_scroll_x && lo->rect.w > 0.0f && (lo->rect.x + lo->rect.w) > win_w + 1.0f) {
        iui_audit_push(rep, IUI_AUDIT_OVERFLOW_X, h, lo->rect.x + lo->rect.w, win_w,
                       "Node overflows viewport width");
    }

    /* 2a. Universal Portal-Root Containment Audit:
     * Any visible descendant inside an enclosing portal_root (e.g. Workbench stage_node,
     * embedded preview stage, or app-level portal canvas) must stay within portal_r
     * unless legitimately scrolled along that axis inside a scroll container within portal_r. */
    bool portal_ov_x = false;
    bool portal_ov_y = false;
    if (has_portal_bounds && visible_box && !has_xf) {
        bool is_anchored = (li->pos == (uint8_t)IUI_POS_ANCHORED);
        bool check_px    = is_anchored || !portal_scroll_x;
        bool check_py    = is_anchored || !portal_scroll_y;
        if (check_px) {
            float over_l = portal_r.x - lo->rect.x;
            float over_r = (lo->rect.x + lo->rect.w) - (portal_r.x + portal_r.w);
            float over_x = fmaxf(over_l, over_r);
            if (over_x > 1.5f) {
                char tag[32], msg[128];
                iui_audit_node_tag(ctx, idx, tag, sizeof(tag));
                snprintf(msg, sizeof(msg),
                         "Escapes portal/page container (%s X by %.1fpx; '%s' [%.0f..%.0f] vs [%.0f..%.0f])",
                         over_l >= over_r ? "left" : "right", (double)over_x, tag,
                         (double)lo->rect.x, (double)(lo->rect.x + lo->rect.w),
                         (double)portal_r.x, (double)(portal_r.x + portal_r.w));
                iui_audit_push(rep, IUI_AUDIT_CHILD_OVERFLOW_X, h, over_x, 1.5f, msg);
                portal_ov_x = true;
            }
        }
        if (check_py) {
            float over_t = portal_r.y - lo->rect.y;
            float over_b = (lo->rect.y + lo->rect.h) - (portal_r.y + portal_r.h);
            float over_y = fmaxf(over_t, over_b);
            if (over_y > 1.5f) {
                char tag[32], msg[128];
                iui_audit_node_tag(ctx, idx, tag, sizeof(tag));
                snprintf(msg, sizeof(msg),
                         "Escapes portal/page container (%s Y by %.1fpx; '%s' [%.0f..%.0f] vs [%.0f..%.0f])",
                         over_t >= over_b ? "top" : "bottom", (double)over_y, tag,
                         (double)lo->rect.y, (double)(lo->rect.y + lo->rect.h),
                         (double)portal_r.y, (double)(portal_r.y + portal_r.h));
                iui_audit_push(rep, IUI_AUDIT_CHILD_OVERFLOW_Y, h, over_y, 1.5f, msg);
                portal_ov_y = true;
            }
        }
    }

    /* 2b. Child-vs-parent horizontal and vertical overflow checks */
    if (pidx != IUI_INVALID_IDX && visible_box && li->pos == (uint8_t)IUI_POS_RELATIVE && !has_xf) {
        const iui_layout_hot_t *pli = &n->layout_hot[pidx];
        const iui_layout_out_t *plo = &n->layout_out[pidx];
        if (!portal_ov_x && !(pli->flags & IUI_LH_SCROLL_X) && plo->rect.w > 0.5f) {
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
        if (!portal_ov_y && !(pli->flags & IUI_LH_SCROLL_Y) && plo->rect.h > 0.5f) {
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

    /* 3. Text WCAG 2.2 AA contrast (exempting inactive/disabled controls per WCAG 1.4.3) & text box overflow checks */
    if (n->kind[idx] == IUI_NODE_TEXT && cn && cn->text_len > 0u) {
        if (!is_disabled) {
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
            if (cn->spans && cn->span_count > 0u) {
                for (uint32_t si = 0u; si < cn->span_count; si++) {
                    const iui_text_span_t *sp = &cn->spans[si];
                    if (sp->len == 0u) continue;
                    iui_rgba_t span_bg = cur_bg;
                    if (sp->bg_tok != IUI_TOK_NONE) {
                        iui_rgba_t sbg = iui_tok_color(&ctx->tokens, sp->bg_tok);
                        sbg.a *= st->opacity;
                        span_bg = iui_rgba_over(sbg, cur_bg);
                    } else if (sp->bg_color.a > 0.001f) {
                        iui_rgba_t sbg = sp->bg_color;
                        sbg.a *= st->opacity;
                        span_bg = iui_rgba_over(sbg, cur_bg);
                    }
                    iui_rgba_t span_fg = fg;
                    if (sp->fg_tok != IUI_TOK_NONE) {
                        span_fg = iui_tok_color(&ctx->tokens, sp->fg_tok);
                        span_fg.a *= st->opacity;
                    } else if (sp->fg_color.a > 0.001f) {
                        span_fg = sp->fg_color;
                        span_fg.a *= st->opacity;
                    }
                    iui_rgba_t eff_sp_fg = iui_rgba_over(span_fg, span_bg);
                    float sp_cr = iui_wcag_contrast(eff_sp_fg, span_bg);
                    if (sp_cr + 0.02f < req) {
                        char smsg[128];
                        snprintf(smsg, sizeof(smsg),
                                 "Inline span %u contrast %.2f:1 below WCAG 2.2 AA threshold",
                                 (unsigned)si, (double)sp_cr);
                        iui_audit_push(rep, IUI_AUDIT_CONTRAST_LOW, h, sp_cr, req, smsg);
                    }
                }
            }
        }

        if (visible_box && !has_xf) {
            float rem_px = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
            float pt = iui_len_resolve(iui_lh_len(li->pad_t, li->pad_t_u), lo->rect.h, rem_px, 0.0f);
            float pr = iui_len_resolve(iui_lh_len(li->pad_r, li->pad_r_u), lo->rect.w, rem_px, 0.0f);
            float pb = iui_len_resolve(iui_lh_len(li->pad_b, li->pad_b_u), lo->rect.h, rem_px, 0.0f);
            float pl = iui_len_resolve(iui_lh_len(li->pad_l, li->pad_l_u), lo->rect.w, rem_px, 0.0f);
            float box_w = lo->rect.w > (pl + pr) ? (lo->rect.w - pl - pr) : 0.0f;
            float box_h = lo->rect.h > (pt + pb) ? (lo->rect.h - pt - pb) : 0.0f;
            char tag[32], msg[128];
            iui_audit_node_tag(ctx, idx, tag, sizeof(tag));

            if (!cn->wrap) {
                bool direct_scroll_x = (pidx != IUI_INVALID_IDX && (n->layout_hot[pidx].flags & IUI_LH_SCROLL_X) != 0u);
                bool has_right_sib = false;
                if (pidx != IUI_INVALID_IDX && !direct_scroll_x &&
                    (n->layout_hot[pidx].dir == (uint8_t)IUI_DIR_ROW ||
                     n->layout_hot[pidx].dir == (uint8_t)IUI_DIR_ROW_REV)) {
                    for (uint32_t s = n->next_sib[idx]; s != IUI_INVALID_IDX; s = n->next_sib[s]) {
                        if (iui_audit_node_flow_visible(ctx, s)) { has_right_sib = true; break; }
                    }
                }
                if (!inside_scroll_x || has_right_sib) {
                    iui_vec2_t ts = iui_layout_measure_text_node(ctx, idx, 1e6f);
                    if (cn->overflow != IUI_TEXT_ELLIPSIS && ts.x > box_w + 2.5f) {
                        snprintf(msg, sizeof(msg), "Text '%s' width %.1fpx > box %.1fpx",
                                 tag, (double)ts.x, (double)box_w);
                        iui_audit_push(rep, IUI_AUDIT_TEXT_OVERFLOW, h, ts.x, box_w, msg);
                    } else if (!can_scroll_x && cn->overflow != IUI_TEXT_ELLIPSIS &&
                               (lo->rect.x + pl + ts.x) > clip_r_x + 2.5f) {
                        float avail_clip = clip_r_x > (lo->rect.x + pl) ? (clip_r_x - (lo->rect.x + pl)) : 0.0f;
                        snprintf(msg, sizeof(msg), "Text '%s' clipped horizontally (%.1fpx > clip %.1fpx without scroll_x)",
                                 tag, (double)ts.x, (double)avail_clip);
                        iui_audit_push(rep, IUI_AUDIT_TEXT_OVERFLOW, h, ts.x, avail_clip, msg);
                    } else if (!inside_scroll_y && ts.y > box_h + 2.5f) {
                        snprintf(msg, sizeof(msg), "Text '%s' height %.1fpx > box %.1fpx",
                                 tag, (double)ts.y, (double)box_h);
                        iui_audit_push(rep, IUI_AUDIT_TEXT_OVERFLOW, h, ts.y, box_h, msg);
                    }
                } else if (!can_scroll_x && cn->overflow != IUI_TEXT_ELLIPSIS) {
                    /* Even inside a scroll_x node, flag if content_w failed to exceed rect.w so horizontal scroll is dead */
                    iui_vec2_t ts = iui_layout_measure_text_node(ctx, idx, 1e6f);
                    if ((lo->rect.x + pl + ts.x) > clip_r_x + 2.5f) {
                        float avail_clip = clip_r_x > (lo->rect.x + pl) ? (clip_r_x - (lo->rect.x + pl)) : 0.0f;
                        snprintf(msg, sizeof(msg), "Text '%s' clipped horizontally (%.1fpx > clip %.1fpx, scroll_x inactive)",
                                 tag, (double)ts.x, (double)avail_clip);
                        iui_audit_push(rep, IUI_AUDIT_TEXT_OVERFLOW, h, ts.x, avail_clip, msg);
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

    /* 3b. Heading hierarchy & non-empty heading check (WCAG 1.3.1 / 2.4.6) */
    if (visible_box && !is_disabled) {
        uint8_t hlevel = 0u;
        if (a11y_role == IUI_A11Y_ROLE_HEADING) {
            bool has_htxt = (ay && iui_str_has_non_ws(ay->label)) || iui_subtree_has_text(ctx, idx);
            if (!has_htxt) {
                iui_audit_push(rep, IUI_AUDIT_HEADING_ORDER, h, 0.0f, 1.0f,
                               "Heading node has empty text/label (WCAG 1.3.1 / 2.4.6)");
            }
            if (ay && ay->heading_level > 6u) {
                char msg[128];
                snprintf(msg, sizeof(msg), "Heading level H%u exceeds valid range 1..6 (WCAG 1.3.1)",
                         (unsigned)ay->heading_level);
                iui_audit_push(rep, IUI_AUDIT_HEADING_ORDER, h, (float)ay->heading_level, 6.0f, msg);
            } else {
                hlevel = (ay && ay->heading_level > 0u) ? ay->heading_level : 2u;
            }
        } else if (n->kind[idx] == IUI_NODE_TEXT && cn && cn->text_len > 0u) {
            if (cn->type_role == IUI_TYPE_DISPLAY || cn->type_role == IUI_TYPE_H1) hlevel = 1u;
            else if (cn->type_role == IUI_TYPE_H2) hlevel = 2u;
            else if (cn->type_role == IUI_TYPE_H3) hlevel = 3u;
        }
        if (hlevel >= 1u && hlevel <= 6u) {
            if (*prev_heading_level > 0u && hlevel > (uint8_t)(*prev_heading_level + 2u)) {
                char msg[128];
                snprintf(msg, sizeof(msg), "Heading H%u skips multiple levels after H%u (WCAG 1.3.1)",
                         (unsigned)hlevel, (unsigned)*prev_heading_level);
                iui_audit_push(rep, IUI_AUDIT_HEADING_ORDER, h, (float)hlevel,
                               (float)(*prev_heading_level + 2u), msg);
            }
            *prev_heading_level = hlevel;
        }
    }

    /* 3c. Graphical icon non-text contrast >= 3.0:1 (WCAG 1.4.11) */
    if (n->kind[idx] == IUI_NODE_ICON && cn && cn->icon != IUI_ICON_NONE && visible_box && !is_disabled) {
        iui_rgba_t ifg = (cn->fg_tok != IUI_TOK_NONE)
                       ? iui_tok_color(&ctx->tokens, cn->fg_tok) : cn->fg_color;
        ifg.a *= st->opacity;
        if (ifg.a > 0.01f) {
            float icr = iui_wcag_contrast(iui_rgba_over(ifg, cur_bg), cur_bg);
            if (icr + 0.02f < 3.0f) {
                char tag[32], msg[128];
                iui_audit_node_tag(ctx, idx, tag, sizeof(tag));
                snprintf(msg, sizeof(msg), "Icon '%s' contrast %.2f:1 < 3.0:1 (WCAG 1.4.11)", tag, (double)icr);
                iui_audit_push(rep, IUI_AUDIT_NON_TEXT_CONTRAST, h, icr, 3.0f, msg);
            }
        }
    }

    /* 4. Interactive hit target size >= 24x24 px (WCAG 2.5.8), accessible label, non-text & focus-ring contrast */
    bool interactive = iui_role_is_interactive(a11y_role) ||
                       ((a11y_st & IUI_A11Y_STATE_FOCUSABLE) != 0u);
    if (interactive && !is_disabled) {
        float min_dim = lo->rect.w < lo->rect.h ? lo->rect.w : lo->rect.h;
        if (min_dim < 24.0f - 0.1f) {
            iui_audit_push(rep, IUI_AUDIT_HIT_TARGET_SMALL, h, min_dim, 24.0f,
                           "Interactive target smaller than 24x24 px (WCAG 2.5.8)");
        }
        if (a11y_role == IUI_A11Y_ROLE_TEXTBOX && visible_box) {
            float rem_px = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
            float min_tb_w = 6.0f * rem_px;
            if (lo->rect.w > 0.0f && lo->rect.w + 0.5f < min_tb_w) {
                char tag[32], msg[128];
                iui_audit_node_tag(ctx, idx, tag, sizeof(tag));
                snprintf(msg, sizeof(msg), "Editable textbox '%s' crushed to %.1fpx (< 6rem = %.1fpx)",
                         tag, (double)lo->rect.w, (double)min_tb_w);
                iui_audit_push(rep, IUI_AUDIT_HIT_TARGET_SMALL, h, lo->rect.w, min_tb_w, msg);
            }
        }
        bool is_form = iui_role_is_form_control(a11y_role);
        bool has_prog_label = (ay && iui_str_has_non_ws(ay->label));
        bool has_label = is_form ? has_prog_label : (has_prog_label || iui_subtree_has_text(ctx, idx));
        if (!has_label) {
            iui_audit_push(rep, IUI_AUDIT_A11Y_LABEL_EMPTY, h, 0.0f, 1.0f,
                           is_form ? "Form control missing programmatic a11y_label (WCAG 3.3.2 / 4.1.2)"
                                   : "Interactive control missing accessible label");
        }
        if (visible_box) {
            /* Focus-ring contrast >= 3.0:1 against resolved background (WCAG 2.4.13) */
            if ((a11y_st & IUI_A11Y_STATE_FOCUSABLE) && (st->flags & IUI_SH_FOCUS_RING)) {
                iui_rgba_t rf = ctx->tokens.focus_ring;
                float rcr = iui_wcag_contrast(iui_rgba_over(rf, eff_bg), eff_bg);
                if (rcr + 0.02f < 3.0f) {
                    char tag[32], msg[128];
                    iui_audit_node_tag(ctx, idx, tag, sizeof(tag));
                    snprintf(msg, sizeof(msg), "Focus ring on '%s' contrast %.2f:1 < 3.0:1 (WCAG 2.4.13)",
                             tag, (double)rcr);
                    iui_audit_push(rep, IUI_AUDIT_FOCUS_RING_CONTRAST, h, rcr, 3.0f, msg);
                }
            }
            /* Non-text contrast >= 3.0:1 for form controls & explicit bordered/filled controls (WCAG 1.4.11) */
            if (is_form) {
                float uicr = iui_audit_subtree_max_ui_contrast(ctx, idx, eff_bg);
                /* Per W3C WCAG 2.2 Understanding 1.4.11: an explicitly borderless recessed tonal textbox
                 * (border_w == 0) over a distinct tonal container with visible >=4.5:1 text/placeholder
                 * and a >=3.0:1 focus indicator satisfies 1.4.11 without requiring a 4-sided wireframe outline. */
                bool borderless_recessed_tb =
                    (a11y_role == IUI_A11Y_ROLE_TEXTBOX || a11y_role == IUI_A11Y_ROLE_COMBOBOX) &&
                    (st->border_w < 0.5f || st->border_tok == (uint8_t)IUI_TOK_BORDER_SUBTLE) &&
                    (st->bg_kind == (uint8_t)IUI_BG_SOLID) &&
                    iui_subtree_has_text(ctx, idx) &&
                    (iui_wcag_contrast(iui_rgba_over(ctx->tokens.focus_ring, cur_bg), cur_bg) >= 3.0f);
                if (!borderless_recessed_tb && uicr + 0.02f < 3.0f) {
                    char tag[32], msg[128];
                    iui_audit_node_tag(ctx, idx, tag, sizeof(tag));
                    snprintf(msg, sizeof(msg), "Form control '%s' non-text contrast %.2f:1 < 3.0:1 (WCAG 1.4.11)",
                             tag, (double)uicr);
                    iui_audit_push(rep, IUI_AUDIT_NON_TEXT_CONTRAST, h, uicr, 3.0f, msg);
                }
            } else if (a11y_role == IUI_A11Y_ROLE_BUTTON || a11y_role == IUI_A11Y_ROLE_TAB ||
                       a11y_role == IUI_A11Y_ROLE_MENUITEM || a11y_role == IUI_A11Y_ROLE_LINK) {
                iui_rgba_t fl = (st->bg_tok != (uint8_t)IUI_TOK_NONE)
                              ? iui_tok_color(&ctx->tokens, (iui_color_tok_t)st->bg_tok)
                              : st->bg_color;
                fl.a *= st->opacity;
                bool explicit_fill = (st->bg_kind == (uint8_t)IUI_BG_SOLID) &&
                                     !iui_tok_is_neutral_surface(st->bg_tok) &&
                                     fl.a >= 0.40f;
                bool explicit_bd   = (st->border_w >= 0.5f) &&
                                     (st->border_tok != (uint8_t)IUI_TOK_BORDER_SUBTLE) &&
                                     (st->border_tok != (uint8_t)IUI_TOK_NONE ||
                                      (st->flags & IUI_SH_BORDER_COLOR) != 0u);
                if (explicit_fill || explicit_bd) {
                    float best_cr = 0.0f;
                    if (explicit_fill) {
                        float fcr = iui_wcag_contrast(iui_rgba_over(fl, eff_bg), eff_bg);
                        if (fcr > best_cr) best_cr = fcr;
                    }
                    if (explicit_bd) {
                        float bcr = iui_audit_node_border_contrast(ctx, idx, eff_bg);
                        if (bcr > best_cr) best_cr = bcr;
                    }
                    if (best_cr > 0.0f && best_cr + 0.02f < 3.0f) {
                        char tag[32], msg[128];
                        iui_audit_node_tag(ctx, idx, tag, sizeof(tag));
                        snprintf(msg, sizeof(msg), "Control '%s' fill/border contrast %.2f:1 < 3.0:1 (WCAG 1.4.11)",
                                 tag, (double)best_cr);
                        iui_audit_push(rep, IUI_AUDIT_NON_TEXT_CONTRAST, h, best_cr, 3.0f, msg);
                    }
                }
            }
        }
    }

    /* 5. Unintentionally dimmed artwork check */
    if (n->kind[idx] == IUI_NODE_IMAGE && cn && !cn->image_dimmed && cn->image_tint.a < 0.90f) {
        iui_audit_push(rep, IUI_AUDIT_ARTWORK_DIMMED, h, cn->image_tint.a, 0.90f,
                       "Artwork tint alpha < 0.90 without explicit dimmed flag");
    }

    /* 6. Focused element completely clipped out of view */
    if ((a11y_st & IUI_A11Y_STATE_FOCUSED) != 0u) {
        iui_rect_t vis = iui_rect_intersect(lo->rect, lo->clip_rect);
        if (vis.w <= 0.0f || vis.h <= 0.0f) {
            iui_audit_push(rep, IUI_AUDIT_FOCUS_OUT_OF_VIEW, h, 0.0f, 1.0f,
                           "Focused node is completely clipped out of view");
        }
    }

    /* 7. Sibling overlap check inside flex/grid parents */
    if (visible_box && !has_xf &&
        (li->display == (uint8_t)IUI_DISPLAY_FLEX || li->display == (uint8_t)IUI_DISPLAY_GRID)) {
        for (uint32_t a = n->first_child[idx]; a != IUI_INVALID_IDX; a = n->next_sib[a]) {
            if (!iui_audit_node_flow_visible(ctx, a)) continue;
            const iui_rect_t ra = n->layout_out[a].rect;
            for (uint32_t b = n->next_sib[a]; b != IUI_INVALID_IDX; b = n->next_sib[b]) {
                if (!iui_audit_node_flow_visible(ctx, b)) continue;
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

    /* 7b. Duplicate identical interactive sibling labels in same container (WCAG 2.4.6) */
    if (visible_box && !is_disabled &&
        a11y_role != IUI_A11Y_ROLE_TABLE && a11y_role != IUI_A11Y_ROLE_LIST &&
        a11y_role != IUI_A11Y_ROLE_TREE  && a11y_role != IUI_A11Y_ROLE_ROW &&
        a11y_role != IUI_A11Y_ROLE_TABLIST && a11y_role != IUI_A11Y_ROLE_MENU) {
        for (uint32_t b = n->first_child[idx]; b != IUI_INVALID_IDX; b = n->next_sib[b]) {
            if (!n->alive[b] || iui_node_is_display_hidden(ctx, b)) continue;
            uint32_t bst = iui_node_a11y_states(ctx, b);
            if (bst & (IUI_A11Y_STATE_HIDDEN | IUI_A11Y_STATE_DISABLED)) continue;
            if (n->style_hot[b].opacity <= 0.01f) continue;
            iui_a11y_role_t br = iui_node_a11y_role(ctx, b);
            if (!iui_role_is_interactive(br) || br == IUI_A11Y_ROLE_TREEITEM ||
                br == IUI_A11Y_ROLE_MENUITEM || br == IUI_A11Y_ROLE_TAB) continue;
            const char *bl = iui_node_a11y_label_ro(ctx, b);
            if (!iui_str_has_non_ws(bl)) continue;
            for (uint32_t a = n->first_child[idx]; a != b && a != IUI_INVALID_IDX; a = n->next_sib[a]) {
                if (!n->alive[a] || iui_node_is_display_hidden(ctx, a)) continue;
                uint32_t ast = iui_node_a11y_states(ctx, a);
                if (ast & (IUI_A11Y_STATE_HIDDEN | IUI_A11Y_STATE_DISABLED)) continue;
                if (n->style_hot[a].opacity <= 0.01f) continue;
                if (iui_node_a11y_role(ctx, a) != br) continue;
                const char *al = iui_node_a11y_label_ro(ctx, a);
                if (al && strcmp(al, bl) == 0) {
                    char msg[128];
                    snprintf(msg, sizeof(msg), "Duplicate sibling %s label '%.48s' in same container (WCAG 2.4.6)",
                             iui_a11y_role_name(br), bl);
                    iui_audit_push(rep, IUI_AUDIT_DUPLICATE_LABEL, iui_node_from_idx(ctx, b),
                                   2.0f, 1.0f, msg);
                    break;
                }
            }
        }
    }

    bool self_sx       = ((li->flags & IUI_LH_SCROLL_X) != 0u);
    bool self_sy       = ((li->flags & IUI_LH_SCROLL_Y) != 0u);
    bool next_scroll_x = inside_scroll_x || self_sx;
    bool self_can_sx   = self_sx && (lo->content_w > lo->rect.w + 1.0f);
    bool next_can_sx   = can_scroll_x || self_can_sx;
    bool next_scroll_y = inside_scroll_y || self_sy;
    bool self_portal   = iui_node_is_portal_root(ctx, h) && lo->rect.w > 1.0f && lo->rect.h > 1.0f;
    bool next_has_portal = self_portal ? true : has_portal_bounds;
    iui_rect_t next_portal_r = self_portal ? lo->rect : portal_r;
    float next_clip_r_x = clip_r_x;
    if ((li->flags & (IUI_LH_CLIP_OVERFLOW | IUI_LH_SCROLL_X | IUI_LH_SCROLL_Y)) && lo->rect.w > 0.5f) {
        float cr = lo->rect.x + lo->rect.w;
        if (cr < next_clip_r_x) next_clip_r_x = cr;
    }
    for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
        bool c_portal_sx = portal_scroll_x || self_sx;
        bool c_portal_sy = portal_scroll_y || self_sy;
        if (self_portal) {
            bool c_rel = (n->layout_hot[c].pos == (uint8_t)IUI_POS_RELATIVE);
            c_portal_sx = c_rel ? self_sx : false;
            c_portal_sy = c_rel ? self_sy : false;
        }
        iui_audit_walk(ctx, c, idx, win_w, next_clip_r_x, cur_bg,
                       next_scroll_x, next_can_sx, next_scroll_y,
                       next_has_portal, next_portal_r, c_portal_sx, c_portal_sy,
                       has_xf, is_disabled, prev_heading_level, rep);
    }
}

static bool iui_audit_is_intentional_overlay(const iui_ctx_t *ctx, uint32_t idx) {
    const iui_nodes_soa_t *n = &ctx->nodes;
    uint32_t cur = idx;
    uint32_t guard = 0u;
    while (cur != IUI_INVALID_IDX && cur < n->cap && n->alive[cur] && guard++ < 128u) {
        iui_a11y_role_t role = iui_node_a11y_role(ctx, cur);
        uint32_t st = iui_node_a11y_states(ctx, cur);
        if (role == IUI_A11Y_ROLE_DIALOG || role == IUI_A11Y_ROLE_MENU ||
            role == IUI_A11Y_ROLE_TOOLTIP || role == IUI_A11Y_ROLE_ALERT ||
            (st & IUI_A11Y_STATE_MODAL) != 0u ||
            n->style_hot[cur].bg_tok == (uint8_t)IUI_TOK_SURFACE_SCRIM ||
            n->style_hot[cur].z_index >= 500) {
            return true;
        }
        cur = n->parent[cur];
    }
    return false;
}

static bool iui_audit_node_vis_rect(const iui_ctx_t *ctx, uint32_t idx, iui_rect_t vp, iui_rect_t *out_vis) {
    const iui_nodes_soa_t *n = &ctx->nodes;
    uint32_t cur = idx;
    uint32_t guard = 0u;
    while (cur != IUI_INVALID_IDX && cur < n->cap && guard++ < 128u) {
        if (!n->alive[cur] || iui_node_is_display_hidden(ctx, cur)) return false;
        if (iui_node_a11y_states(ctx, cur) & IUI_A11Y_STATE_HIDDEN) return false;
        if (n->style_hot[cur].opacity <= 0.01f) return false;
        cur = n->parent[cur];
    }
    const iui_layout_out_t *lo = &n->layout_out[idx];
    if (lo->rect.w <= 0.5f || lo->rect.h <= 0.5f) return false;
    iui_rect_t vis = iui_rect_intersect(iui_rect_intersect(lo->rect, lo->clip_rect), vp);
    if (vis.w <= 0.5f || vis.h <= 0.5f) return false;
    if (out_vis) *out_vis = vis;
    return true;
}

static void iui_audit_collect_abs_and_focusables(const iui_ctx_t *ctx, uint32_t idx, iui_rect_t vp,
                                                 uint32_t *abs_arr, uint32_t *abs_cnt, uint32_t abs_cap,
                                                 uint32_t *foc_arr, uint32_t *foc_cnt, uint32_t foc_cap) {
    const iui_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || iui_node_is_display_hidden(ctx, idx)) return;
    uint32_t st = iui_node_a11y_states(ctx, idx);
    if (st & IUI_A11Y_STATE_HIDDEN) return;
    if (n->style_hot[idx].opacity <= 0.01f) return;

    iui_rect_t vis = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (iui_audit_node_vis_rect(ctx, idx, vp, &vis)) {
        if (n->layout_hot[idx].pos == (uint8_t)IUI_POS_ABSOLUTE &&
            n->style_hot[idx].pointer_events != (uint8_t)IUI_PE_NONE &&
            !iui_audit_is_intentional_overlay(ctx, idx)) {
            if (*abs_cnt < abs_cap) abs_arr[(*abs_cnt)++] = idx;
        }
        bool is_foc = ((st & IUI_A11Y_STATE_FOCUSABLE) != 0u) && ((st & IUI_A11Y_STATE_DISABLED) == 0u);
        bool is_int = iui_role_is_interactive(iui_node_a11y_role(ctx, idx));
        if (is_foc && is_int && !iui_audit_is_intentional_overlay(ctx, idx)) {
            if (*foc_cnt < foc_cap) foc_arr[(*foc_cnt)++] = idx;
        }
    }

    for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
        iui_audit_collect_abs_and_focusables(ctx, c, vp, abs_arr, abs_cnt, abs_cap, foc_arr, foc_cnt, foc_cap);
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
    uint8_t prev_heading = 0u;
    iui_rect_t no_portal = { 0.0f, 0.0f, 0.0f, 0.0f };
    iui_audit_walk(ctx, ridx, IUI_INVALID_IDX, ctx->wins.w[widx], ctx->wins.w[widx],
                   base_bg, false, false, false, false, no_portal, false, false,
                   false, false, &prev_heading, rep);

    /* WCAG 2.4.11 Focus Not Obscured: check active live focus node against higher-z unrelated overlays */
    iui_node_t obscured_focus = IUI_NODE_NULL;
    if (iui_node_is_alive(ctx, ctx->focus_node)) {
        uint32_t fidx = 0u;
        if (iui_node_resolve(ctx, ctx->focus_node, &fidx) &&
            ctx->nodes.window_idx[fidx] == (uint16_t)widx) {
            iui_node_t obs = IUI_NODE_NULL;
            if (iui_a11y_check_focus_obscured(ctx, win, ctx->focus_node, &obs)) {
                uint32_t oidx = 0u;
                char ftag[32], otag[32], msg[128];
                iui_audit_node_tag(ctx, fidx, ftag, sizeof(ftag));
                if (iui_node_resolve(ctx, obs, &oidx)) iui_audit_node_tag(ctx, oidx, otag, sizeof(otag));
                else snprintf(otag, sizeof(otag), "overlay");
                snprintf(msg, sizeof(msg), "Focused node '%s' completely obscured by '%s' (WCAG 2.4.11)",
                         ftag, otag);
                iui_audit_push(rep, IUI_AUDIT_FOCUS_OBSCURED, ctx->focus_node, 0.0f, 1.0f, msg);
                obscured_focus = ctx->focus_node;
            }
        }
    }

    /* Non-scrim IUI_POS_ABSOLUTE sibling/dock overlapping visible focusable interactive controls */
    {
        iui_rect_t vp = { 0.0f, 0.0f, ctx->wins.w[widx], ctx->wins.h[widx] };
        uint32_t abs_arr[256];
        uint32_t foc_arr[512];
        uint32_t abs_cnt = 0u, foc_cnt = 0u;
        iui_audit_collect_abs_and_focusables(ctx, ridx, vp, abs_arr, &abs_cnt, 256u, foc_arr, &foc_cnt, 512u);

        for (uint32_t fi = 0u; fi < foc_cnt; fi++) {
            uint32_t b = foc_arr[fi];
            iui_node_t hb = iui_node_from_idx(ctx, b);
            if (!iui_node_is_null(obscured_focus) && iui_node_eq(hb, obscured_focus)) continue;
            iui_rect_t vb = { 0.0f, 0.0f, 0.0f, 0.0f };
            if (!iui_audit_node_vis_rect(ctx, b, vp, &vb)) continue;

            for (uint32_t ai = 0u; ai < abs_cnt; ai++) {
                uint32_t a = abs_arr[ai];
                iui_node_t ha = iui_node_from_idx(ctx, a);
                if (iui_a11y_is_ancestor_or_eq(ctx, ha, hb) || iui_a11y_is_ancestor_or_eq(ctx, hb, ha)) continue;

                iui_rect_t va = { 0.0f, 0.0f, 0.0f, 0.0f };
                if (!iui_audit_node_vis_rect(ctx, a, vp, &va)) continue;
                iui_rect_t ov = iui_rect_intersect(va, vb);
                if (ov.w <= 2.0f || ov.h <= 2.0f) continue;

                float mx = ov.x + ov.w * 0.5f;
                float my = ov.y + ov.h * 0.5f;
                iui_node_t hit = iui_hit_test(ctx, win, mx, my, NULL);
                if (!iui_node_is_null(hit) && iui_a11y_is_ancestor_or_eq(ctx, ha, hit)) {
                    uint32_t hidx = 0u;
                    if (iui_node_resolve(ctx, hit, &hidx) && iui_audit_is_intentional_overlay(ctx, hidx)) continue;
                    char ta[32], tb[32], msg[128];
                    iui_audit_node_tag(ctx, a, ta, sizeof(ta));
                    iui_audit_node_tag(ctx, b, tb, sizeof(tb));
                    snprintf(msg, sizeof(msg), "Absolute element '%s' obscures control '%s' (%.1fx%.1fpx)",
                             ta, tb, (double)ov.w, (double)ov.h);
                    iui_audit_push(rep, IUI_AUDIT_SIBLING_OVERLAP, hb, fminf(ov.w, ov.h), 2.0f, msg);
                    break;
                }
            }
        }
    }
    return rep->count == 0u;
}

const char *iui_audit_code_name(iui_audit_code_t code) {
    switch (code) {
        case IUI_AUDIT_OVERFLOW_X:          return "OVERFLOW_X";
        case IUI_AUDIT_CONTRAST_LOW:        return "CONTRAST_LOW";
        case IUI_AUDIT_HIT_TARGET_SMALL:    return "HIT_TARGET_SMALL";
        case IUI_AUDIT_A11Y_LABEL_EMPTY:    return "A11Y_LABEL_EMPTY";
        case IUI_AUDIT_ARTWORK_DIMMED:      return "ARTWORK_DIMMED";
        case IUI_AUDIT_FOCUS_OUT_OF_VIEW:   return "FOCUS_OUT_OF_VIEW";
        case IUI_AUDIT_CHILD_OVERFLOW_X:    return "CHILD_OVERFLOW_X";
        case IUI_AUDIT_CHILD_OVERFLOW_Y:    return "CHILD_OVERFLOW_Y";
        case IUI_AUDIT_TEXT_OVERFLOW:       return "TEXT_OVERFLOW";
        case IUI_AUDIT_SIBLING_OVERLAP:     return "SIBLING_OVERLAP";
        case IUI_AUDIT_NON_TEXT_CONTRAST:   return "NON_TEXT_CONTRAST";
        case IUI_AUDIT_FOCUS_RING_CONTRAST: return "FOCUS_RING_CONTRAST";
        case IUI_AUDIT_FOCUS_OBSCURED:      return "FOCUS_OBSCURED";
        case IUI_AUDIT_HEADING_ORDER:       return "HEADING_ORDER";
        case IUI_AUDIT_DUPLICATE_LABEL:     return "DUPLICATE_LABEL";
        default:                            return "UNKNOWN";
    }
}

/* ==================== Pure-C11 JSON Serializers ==================== */

static void iui_json_append_escaped(iui_str_buf_t *out, const char *s) {
    iui_str_buf_append_cstr(out, "\"");
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        if (*p == '"' || *p == '\\') {
            char esc[2] = { '\\', (char)*p };
            iui_str_buf_append(out, esc, 2u);
        } else if (*p == '\n') {
            iui_str_buf_append_cstr(out, "\\n");
        } else if (*p == '\r') {
            iui_str_buf_append_cstr(out, "\\r");
        } else if (*p == '\t') {
            iui_str_buf_append_cstr(out, "\\t");
        } else if (*p < 0x20u) {
            char ubuf[8];
            snprintf(ubuf, sizeof(ubuf), "\\u%04x", (unsigned)*p);
            iui_str_buf_append_cstr(out, ubuf);
        } else {
            char ch = (char)*p;
            iui_str_buf_append(out, &ch, 1u);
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
    const iui_rect_t r = n->layout_out[idx].rect;
    const char *lbl = iui_node_a11y_label_ro(ctx, idx);
    const char *txt = iui_node_text_ro(ctx, idx);
    const char *label = lbl ? lbl : (txt ? txt : "");

    char buf[160];
    snprintf(buf, sizeof(buf), "{\"id\":%u,\"role\":\"%s\",\"rect\":[%.1f,%.1f,%.1f,%.1f],\"label\":",
             iui_node_from_idx(ctx, idx).raw, iui_a11y_role_name(iui_node_a11y_role(ctx, idx)),
             (double)r.x, (double)r.y, (double)r.w, (double)r.h);
    iui_str_buf_append_cstr(out, buf);
    iui_json_append_escaped(out, label);
    iui_str_buf_append_cstr(out, ",\"children\":[");

    bool first = true;
    for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
        if (!n->alive[c] || iui_node_is_display_hidden(ctx, c)) continue;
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

static bool iui_str_match_ci(const char *hay, const char *needle) {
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

static bool iui_node_is_interactive_any(const iui_ctx_t *ctx, uint32_t idx) {
    return iui_role_is_interactive(iui_node_a11y_role(ctx, idx)) ||
           ((iui_node_a11y_states(ctx, idx) & IUI_A11Y_STATE_FOCUSABLE) != 0u) ||
           (ctx->nodes.ev_head[idx] != IUI_INVALID_IDX);
}

static bool iui_node_matches_needle(const iui_ctx_t *ctx, uint32_t idx,
                                    const char *needle, int mode) {
    const char *lbl = iui_node_a11y_label_ro(ctx, idx);
    const char *txt = iui_node_text_ro(ctx, idx);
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
    if (lbl && lbl[0] && iui_str_match_ci(lbl, needle)) return true;
    if (txt && txt[0] && iui_str_match_ci(txt, needle)) return true;
    return false;
}

static bool iui_a11y_find_pass(const iui_ctx_t *ctx, uint32_t idx, const char *needle,
                               int mode, bool interactive_only, iui_node_t *out) {
    const iui_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || iui_node_is_display_hidden(ctx, idx)) return false;
    if (iui_node_a11y_states(ctx, idx) & IUI_A11Y_STATE_HIDDEN) return false;

    bool sized = (n->layout_out[idx].rect.w > 0.5f && n->layout_out[idx].rect.h > 0.5f);
    bool match = sized && iui_node_matches_needle(ctx, idx, needle, mode);
    bool inter = iui_node_is_interactive_any(ctx, idx);

    /* Visit children in reverse z/DOM order so top overlays (menus, modals, popovers) win! */
    for (uint32_t c = n->last_child[idx]; c != IUI_INVALID_IDX; c = n->prev_sib[c]) {
        if (iui_a11y_find_pass(ctx, c, needle, mode, interactive_only, out)) return true;
    }
    if (match && (!interactive_only || inter)) {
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
    /* Priority: exact interactive -> exact any -> substr interactive -> substr any -> ci interactive -> ci any */
    for (int mode = 0; mode < 3; mode++) {
        if (iui_a11y_find_pass(ctx, ridx, label_substr, mode, true, &found)) return found;
        if (iui_a11y_find_pass(ctx, ridx, label_substr, mode, false, &found)) return found;
    }
    return IUI_NODE_NULL;
}

iui_node_t iui_a11y_find_by_label_exact(const iui_ctx_t *ctx, iui_win_t win, const char *exact_label) {
    if (!ctx || !exact_label || !exact_label[0]) return IUI_NODE_NULL;
    uint32_t widx = 0u, ridx = 0u;
    if (!iui_win_resolve(ctx, win, &widx)) return IUI_NODE_NULL;
    if (!iui_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return IUI_NODE_NULL;
    iui_node_t found = IUI_NODE_NULL;
    /* Exact match only: interactive first, then any visible node */
    if (iui_a11y_find_pass(ctx, ridx, exact_label, 0, true, &found)) return found;
    if (iui_a11y_find_pass(ctx, ridx, exact_label, 0, false, &found)) return found;
    return IUI_NODE_NULL;
}

static void iui_collect_subtree_text(const iui_ctx_t *ctx, uint32_t idx, iui_str_buf_t *out);

static bool iui_node_matches_needle_sub(const iui_ctx_t *ctx, uint32_t idx,
                                        const char *needle, int mode) {
    if (iui_node_matches_needle(ctx, idx, needle, mode)) return true;
    iui_str_buf_t sb;
    iui_str_buf_init(&sb, ctx->alloc);
    iui_collect_subtree_text(ctx, idx, &sb);
    const char *st = iui_str_buf_cstr(&sb);
    bool ok = false;
    if (st && st[0]) {
        if (mode == 0)      ok = (strcmp(st, needle) == 0);
        else if (mode == 1) ok = (strstr(st, needle) != NULL);
        else                ok = iui_str_match_ci(st, needle);
    }
    iui_str_buf_free(&sb);
    return ok;
}

static bool iui_a11y_find_focusable_pass(const iui_ctx_t *ctx, uint32_t idx, const char *needle,
                                         int mode, bool include_subtree, iui_node_t *out) {
    const iui_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || iui_node_is_display_hidden(ctx, idx)) return false;
    uint32_t ast = iui_node_a11y_states(ctx, idx);
    if (ast & IUI_A11Y_STATE_HIDDEN) return false;

    for (uint32_t c = n->last_child[idx]; c != IUI_INVALID_IDX; c = n->prev_sib[c]) {
        if (iui_a11y_find_focusable_pass(ctx, c, needle, mode, include_subtree, out)) return true;
    }
    bool sized = (n->layout_out[idx].rect.w > 0.5f && n->layout_out[idx].rect.h > 0.5f);
    bool focusable = ((ast & IUI_A11Y_STATE_FOCUSABLE) != 0u) &&
                     ((ast & IUI_A11Y_STATE_DISABLED) == 0u);
    bool matched = include_subtree ? iui_node_matches_needle_sub(ctx, idx, needle, mode)
                                   : iui_node_matches_needle(ctx, idx, needle, mode);
    if (sized && focusable && matched) {
        *out = iui_node_from_idx(ctx, idx);
        return true;
    }
    return false;
}

iui_node_t iui_a11y_find_focusable_by_label(const iui_ctx_t *ctx, iui_win_t win,
                                            const char *label, bool exact) {
    if (!ctx || !label || !label[0]) return IUI_NODE_NULL;
    uint32_t widx = 0u, ridx = 0u;
    if (!iui_win_resolve(ctx, win, &widx)) return IUI_NODE_NULL;
    if (!iui_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return IUI_NODE_NULL;

    iui_node_t found = IUI_NODE_NULL;
    int max_mode = exact ? 1 : 3;
    for (int mode = 0; mode < max_mode; mode++) {
        if (iui_a11y_find_focusable_pass(ctx, ridx, label, mode, false, &found)) return found;
        if (iui_a11y_find_focusable_pass(ctx, ridx, label, mode, true,  &found)) return found;
    }
    /* Fallback: find matching node and walk up to nearest focusable ancestor */
    iui_node_t raw = exact ? iui_a11y_find_by_label_exact(ctx, win, label)
                           : iui_a11y_find_by_label(ctx, win, label);
    iui_node_t cur = raw;
    while (!iui_node_is_null(cur)) {
        uint32_t cidx = 0u;
        if (iui_node_resolve(ctx, cur, &cidx)) {
            uint32_t cst = iui_node_a11y_states(ctx, cidx);
            if ((cst & IUI_A11Y_STATE_FOCUSABLE) && !(cst & IUI_A11Y_STATE_DISABLED)) {
                return cur;
            }
        }
        cur = iui_node_parent(ctx, cur);
    }
    return raw;
}

bool iui_a11y_effective_label(const iui_ctx_t *ctx, iui_node_t node, iui_str_buf_t *out) {
    if (!ctx || !out) return false;
    iui_str_buf_clear(out);
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return false;
    const char *lbl = iui_node_a11y_label_ro(ctx, idx);
    if (lbl && lbl[0]) {
        iui_str_buf_set_cstr(out, lbl);
        return true;
    }
    const iui_node_content_t *cn = iui_node_content_ro(ctx, idx);
    if (cn && cn->text && cn->text[0]) {
        iui_str_buf_set(out, cn->text, cn->text_len);
        return true;
    }
    iui_collect_subtree_text(ctx, idx, out);
    return out->len > 0u;
}

static bool iui_node_is_hovered_in_chain(const iui_ctx_t *ctx, iui_node_t node) {
    for (uint32_t i = 0u; i < ctx->hover_chain_len; i++) {
        if (iui_node_eq(ctx->hover_chain[i], node)) return true;
    }
    return false;
}

static void iui_collect_subtree_text(const iui_ctx_t *ctx, uint32_t idx, iui_str_buf_t *out) {
    const iui_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || iui_node_is_display_hidden(ctx, idx)) return;
    if (iui_node_a11y_states(ctx, idx) & IUI_A11Y_STATE_HIDDEN) return;
    const iui_node_content_t *cn = iui_node_content_ro(ctx, idx);
    if (cn && cn->text && cn->text_len > 0u) {
        if (out->len > 0u) iui_str_buf_append_cstr(out, " ");
        iui_str_buf_append(out, cn->text, cn->text_len);
        return;
    }
    for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
        if (out->len >= 120u) break;
        iui_collect_subtree_text(ctx, c, out);
    }
}

static void iui_locators_walk(const iui_ctx_t *ctx, uint32_t idx, float win_w, float win_h,
                              const char *role_filter, uint32_t *count, iui_str_buf_t *out) {
    const iui_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || iui_node_is_display_hidden(ctx, idx)) return;
    uint32_t a_states = iui_node_a11y_states(ctx, idx);
    if (a_states & IUI_A11Y_STATE_HIDDEN) return;
    if (n->style_hot[idx].opacity <= 0.01f) return;

    const iui_node_a11y_t *a = iui_node_a11y_ro(ctx, idx);
    iui_a11y_role_t a_role = iui_node_a11y_role(ctx, idx);
    const iui_layout_out_t *lo = &n->layout_out[idx];
    iui_node_t h = iui_node_from_idx(ctx, idx);
    const char *rname = iui_a11y_role_name(a_role);
    bool inter = iui_role_is_interactive(a_role) || ((a_states & IUI_A11Y_STATE_FOCUSABLE) != 0u);
    const char *lbl = (a && a->label) ? a->label : "";
    const char *raw_txt = iui_node_text_ro(ctx, idx);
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
                      (a_role != IUI_A11Y_ROLE_NONE && a_role != IUI_A11Y_ROLE_GROUP);
        }
    }

    if (include) {
        iui_rect_t vp = { 0.0f, 0.0f, win_w, win_h };
        iui_rect_t vis = iui_rect_intersect(iui_rect_intersect(lo->rect, lo->clip_rect), vp);
        bool in_vp = (vis.w > 0.5f && vis.h > 0.5f);
        bool disabled = (a_states & IUI_A11Y_STATE_DISABLED) != 0u;
        bool focused  = iui_node_eq(ctx->focus_node, h) || ((a_states & IUI_A11Y_STATE_FOCUSED) != 0u);
        bool hovered  = iui_node_is_hovered_in_chain(ctx, h);
        bool checked  = (a_states & (IUI_A11Y_STATE_CHECKED | IUI_A11Y_STATE_SELECTED)) != 0u;
        bool trunc    = iui_text_node_is_truncated(ctx, idx);
        const char *cname = iui_cursor_name(iui_node_effective_cursor(ctx, h));

        iui_str_buf_t txt_buf;
        iui_str_buf_init(&txt_buf, ctx->alloc);
        if (own_txt[0]) {
            iui_str_buf_set_cstr(&txt_buf, own_txt);
        } else if (inter) {
            iui_collect_subtree_text(ctx, idx, &txt_buf);
        }
        const char *eff_label = lbl[0] ? lbl : iui_str_buf_cstr(&txt_buf);

        if (*count > 0u) iui_str_buf_append_cstr(out, ",");
        (*count)++;

        char head[192];
        snprintf(head, sizeof(head), "{\"id\":%u,\"role\":\"%s\",\"label\":", h.raw, rname);
        iui_str_buf_append_cstr(out, head);
        iui_json_append_escaped(out, eff_label);
        iui_str_buf_append_cstr(out, ",\"text\":");
        iui_json_append_escaped(out, iui_str_buf_cstr(&txt_buf));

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
        iui_str_buf_append_cstr(out, tail);
        iui_str_buf_free(&txt_buf);
    }

    for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
        iui_locators_walk(ctx, c, win_w, win_h, role_filter, count, out);
    }
}

bool iui_a11y_dump_locators_json(const iui_ctx_t *ctx, iui_win_t win,
                                 const char *role_filter, uint64_t layout_passes,
                                 iui_str_buf_t *out) {
    if (!ctx || !out) return false;
    uint32_t widx = 0u, ridx = 0u;
    if (!iui_win_resolve(ctx, win, &widx)) return false;
    if (!iui_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return false;

    float win_w = ctx->wins.w[widx];
    float win_h = ctx->wins.h[widx];

    const iui_tooltip_mgr_t *tmgr = iui_win_tooltips_peek(ctx, win);
    bool tip_vis = tmgr ? iui_tooltip_is_visible(tmgr) : false;
    const char *tip_txt = tip_vis ? iui_tooltip_active_text(tmgr) : "";
    iui_rect_t tip_r = tip_vis ? iui_tooltip_active_rect(tmgr) : (iui_rect_t){ 0.0f, 0.0f, 0.0f, 0.0f };
    iui_node_t tip_tgt = tip_vis ? iui_tooltip_active_target(tmgr) : IUI_NODE_NULL;

    iui_str_buf_t arr;
    iui_str_buf_init(&arr, ctx->alloc);
    uint32_t count = 0u;
    iui_locators_walk(ctx, ridx, win_w, win_h, role_filter, &count, &arr);

    iui_str_buf_clear(out);
    char pre[256];
    snprintf(pre, sizeof(pre),
             "{\"ok\":true,\"viewport\":[%.1f,%.1f],\"layout_passes\":%llu,"
             "\"tooltip\":{\"visible\":%s,\"text\":",
             (double)win_w, (double)win_h, (unsigned long long)layout_passes,
             tip_vis ? "true" : "false");
    iui_str_buf_append_cstr(out, pre);
    iui_json_append_escaped(out, tip_txt);

    char mid[192];
    snprintf(mid, sizeof(mid),
             ",\"rect\":[%.1f,%.1f,%.1f,%.1f],\"target_id\":%u},\"count\":%u,\"locators\":[",
             (double)tip_r.x, (double)tip_r.y, (double)tip_r.w, (double)tip_r.h,
             tip_tgt.raw, count);
    iui_str_buf_append_cstr(out, mid);
    if (arr.len > 0u) iui_str_buf_append(out, arr.data, arr.len);
    iui_str_buf_append_cstr(out, "]}");
    iui_str_buf_free(&arr);
    return true;
}

static void iui_scroll_info_walk(const iui_ctx_t *ctx, uint32_t idx, uint32_t *count, iui_str_buf_t *out) {
    const iui_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || iui_node_is_display_hidden(ctx, idx)) return;
    if (iui_node_a11y_states(ctx, idx) & IUI_A11Y_STATE_HIDDEN) return;

    const iui_layout_hot_t *li = &n->layout_hot[idx];
    const iui_layout_out_t *lo = &n->layout_out[idx];
    if ((li->flags & (IUI_LH_SCROLL_X | IUI_LH_SCROLL_Y)) && lo->rect.w > 0.5f && lo->rect.h > 0.5f) {
        float max_x = lo->content_w > lo->rect.w ? (lo->content_w - lo->rect.w) : 0.0f;
        float max_y = lo->content_h > lo->rect.h ? (lo->content_h - lo->rect.h) : 0.0f;
        const char *albl = iui_node_a11y_label_ro(ctx, idx);
        const char *lbl = albl ? albl : "";
        if (*count > 0u) iui_str_buf_append_cstr(out, ",");
        (*count)++;

        char buf[128];
        snprintf(buf, sizeof(buf), "{\"id\":%u,\"label\":", iui_node_from_idx(ctx, idx).raw);
        iui_str_buf_append_cstr(out, buf);
        iui_json_append_escaped(out, lbl);

        char tail[256];
        snprintf(tail, sizeof(tail),
                 ",\"rect\":[%.1f,%.1f,%.1f,%.1f],\"scroll_x\":%.1f,\"scroll_y\":%.1f,"
                 "\"max_x\":%.1f,\"max_y\":%.1f,\"content_w\":%.1f,\"content_h\":%.1f}",
                 (double)lo->rect.x, (double)lo->rect.y, (double)lo->rect.w, (double)lo->rect.h,
                 (double)lo->scroll_x, (double)lo->scroll_y,
                 (double)max_x, (double)max_y,
                 (double)lo->content_w, (double)lo->content_h);
        iui_str_buf_append_cstr(out, tail);
    }

    for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
        iui_scroll_info_walk(ctx, c, count, out);
    }
}

bool iui_a11y_dump_scroll_info_json(const iui_ctx_t *ctx, iui_win_t win, iui_str_buf_t *out) {
    if (!ctx || !out) return false;
    uint32_t widx = 0u, ridx = 0u;
    if (!iui_win_resolve(ctx, win, &widx)) return false;
    if (!iui_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return false;

    iui_str_buf_t arr;
    iui_str_buf_init(&arr, ctx->alloc);
    uint32_t count = 0u;
    iui_scroll_info_walk(ctx, ridx, &count, &arr);

    iui_str_buf_clear(out);
    char hdr[64];
    snprintf(hdr, sizeof(hdr), "{\"ok\":true,\"count\":%u,\"containers\":[", count);
    iui_str_buf_append_cstr(out, hdr);
    if (arr.len > 0u) iui_str_buf_append(out, arr.data, arr.len);
    iui_str_buf_append_cstr(out, "]}");
    iui_str_buf_free(&arr);
    return true;
}
