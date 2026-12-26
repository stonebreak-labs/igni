#include "ig_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== Persistent OS Accessibility Tree ==================== */

#define IG_A11Y_MAX_CHANGES 4096u

void ig_a11y_push_change(ig_ctx_t *ctx, ig_a11y_change_kind_t kind,
                          ig_node_t node, ig_node_t parent,
                          ig_a11y_role_t role, uint32_t states) {
    if (!ctx) return;
    if (ctx->a11y_change_count >= ctx->a11y_change_cap) {
        if (ctx->a11y_change_cap < IG_A11Y_MAX_CHANGES) {
            uint32_t ncap = ctx->a11y_change_cap ? ctx->a11y_change_cap * 2u : 64u;
            if (ncap > IG_A11Y_MAX_CHANGES) ncap = IG_A11Y_MAX_CHANGES;
            ig_a11y_change_t *nc = (ig_a11y_change_t *)ig_mem_realloc(
                &ctx->alloc, NULL, (size_t)ncap * sizeof(ig_a11y_change_t));
            if (!nc) return;
            /* Linearize existing ring entries starting at index 0 */
            for (uint32_t i = 0u; i < ctx->a11y_change_count; i++) {
                nc[i] = ctx->a11y_changes[(ctx->a11y_change_head + i) % ctx->a11y_change_cap];
            }
            ig_mem_free(&ctx->alloc, ctx->a11y_changes);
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
    ig_a11y_change_t *c = &ctx->a11y_changes[tail];
    c->kind   = kind;
    c->node   = node;
    c->parent = parent;
    c->role   = role;
    c->states = states;
    ctx->a11y_change_count++;
}

void ig_a11y_free_node_strings(ig_ctx_t *ctx, uint32_t node_idx) {
    ig_node_a11y_t *a = ig_node_a11y_mut_if(ctx, node_idx);
    if (!a) return;
    ig_mem_free(&ctx->alloc, a->label);
    ig_mem_free(&ctx->alloc, a->desc);
    ig_mem_free(&ctx->alloc, a->value_str);
    ig_mem_free(&ctx->alloc, a->href);
    a->label     = NULL;
    a->desc      = NULL;
    a->value_str = NULL;
    a->href      = NULL;
}

void ig_a11y_shutdown_ctx(ig_ctx_t *ctx) {
    ig_mem_free(&ctx->alloc, ctx->a11y_changes);
    ctx->a11y_changes         = NULL;
    ctx->a11y_change_head     = 0u;
    ctx->a11y_change_count    = 0u;
    ctx->a11y_change_cap      = 0u;
    ctx->a11y_change_overflow = false;
}

void ig_a11y_set_role(ig_ctx_t *ctx, ig_node_t node, ig_a11y_role_t role) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_a11y_role_t prev = ig_node_a11y_role(ctx, idx);
    if (prev == role) return;
    ig_node_a11y_t *a = ig_node_a11y_ensure(ctx, idx);
    if (!a) return;
    a->role = role;
    ctx->nodes.dirty[idx] |= IG_DIRTY_A11Y;
    ig_a11y_push_change(ctx, prev == IG_A11Y_ROLE_NONE ? IG_A11Y_CHG_CREATED : IG_A11Y_CHG_UPDATED,
                         node, ig_node_parent(ctx, node), role, a->states);
}

void ig_a11y_set_label(ig_ctx_t *ctx, ig_node_t node, const char *label) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_a11y_t *a = label ? ig_node_a11y_ensure(ctx, idx) : ig_node_a11y_mut_if(ctx, idx);
    if (!a) return;
    if (a->label && label && strcmp(a->label, label) == 0) return;
    if (!a->label && !label) return;
    ig_mem_free(&ctx->alloc, a->label);
    a->label = label ? ig_strdup_alloc(&ctx->alloc, label) : NULL;
    ctx->nodes.dirty[idx] |= IG_DIRTY_A11Y;
    ig_a11y_push_change(ctx, IG_A11Y_CHG_UPDATED, node, ig_node_parent(ctx, node), a->role, a->states);
}

void ig_a11y_set_description(ig_ctx_t *ctx, ig_node_t node, const char *desc) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_a11y_t *a = desc ? ig_node_a11y_ensure(ctx, idx) : ig_node_a11y_mut_if(ctx, idx);
    if (!a) return;
    ig_mem_free(&ctx->alloc, a->desc);
    a->desc = desc ? ig_strdup_alloc(&ctx->alloc, desc) : NULL;
    ctx->nodes.dirty[idx] |= IG_DIRTY_A11Y;
    ig_a11y_push_change(ctx, IG_A11Y_CHG_UPDATED, node, ig_node_parent(ctx, node), a->role, a->states);
}

void ig_a11y_set_value_str(ig_ctx_t *ctx, ig_node_t node, const char *val) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_a11y_t *a = val ? ig_node_a11y_ensure(ctx, idx) : ig_node_a11y_mut_if(ctx, idx);
    if (!a) return;
    if (a->value_str && val && strcmp(a->value_str, val) == 0) return;
    ig_mem_free(&ctx->alloc, a->value_str);
    a->value_str = val ? ig_strdup_alloc(&ctx->alloc, val) : NULL;
    ctx->nodes.dirty[idx] |= IG_DIRTY_A11Y;
    ig_a11y_push_change(ctx, IG_A11Y_CHG_VALUE, node, ig_node_parent(ctx, node), a->role, a->states);
}

void ig_a11y_set_value_range(ig_ctx_t *ctx, ig_node_t node, float val, float mn, float mx) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_a11y_t *a = ig_node_a11y_ensure(ctx, idx);
    if (!a) return;
    a->value_num = val;
    a->value_min = mn;
    a->value_max = mx;
    ctx->nodes.dirty[idx] |= IG_DIRTY_A11Y;
    ig_a11y_push_change(ctx, IG_A11Y_CHG_VALUE, node, ig_node_parent(ctx, node), a->role, a->states);
}

void ig_a11y_set_states(ig_ctx_t *ctx, ig_node_t node, uint32_t state_mask, bool on) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    uint32_t cur = ig_node_a11y_states(ctx, idx);
    uint32_t next = on ? (cur | state_mask) : (cur & ~state_mask);
    if (next == cur) return;
    ig_node_a11y_t *a = ig_node_a11y_ensure(ctx, idx);
    if (!a) return;
    a->states = next;
    ctx->nodes.dirty[idx] |= IG_DIRTY_A11Y;
    ig_a11y_push_change(ctx, IG_A11Y_CHG_UPDATED, node, ig_node_parent(ctx, node), a->role, a->states);
}

void ig_a11y_set_heading_level(ig_ctx_t *ctx, ig_node_t node, uint8_t level) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_a11y_t *a = ig_node_a11y_ensure(ctx, idx);
    if (!a || a->heading_level == level) return;
    a->heading_level = level;
    ctx->nodes.dirty[idx] |= IG_DIRTY_A11Y;
    ig_a11y_push_change(ctx, IG_A11Y_CHG_UPDATED, node, ig_node_parent(ctx, node), a->role, a->states);
}

void ig_a11y_set_href(ig_ctx_t *ctx, ig_node_t node, const char *href) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    const char *v = (href && href[0]) ? href : NULL;
    ig_node_a11y_t *a = v ? ig_node_a11y_ensure(ctx, idx) : ig_node_a11y_mut_if(ctx, idx);
    if (!a) return;
    if (a->href && v && strcmp(a->href, v) == 0) return;
    if (!a->href && !v) return;
    ig_mem_free(&ctx->alloc, a->href);
    a->href = v ? ig_strdup_alloc(&ctx->alloc, v) : NULL;
    if (v) ig_cmenu_register_(ctx);
    ctx->nodes.dirty[idx] |= IG_DIRTY_A11Y;
    ig_a11y_push_change(ctx, IG_A11Y_CHG_UPDATED, node, ig_node_parent(ctx, node), a->role, a->states);
}

const char *ig_a11y_get_href(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return NULL;
    const ig_node_a11y_t *a = ig_node_a11y_ro(ctx, idx);
    return (a && a->href && a->href[0]) ? a->href : NULL;
}

static ig_node_t ig_a11y_find_landmark_rec(const ig_ctx_t *ctx, uint32_t idx, ig_a11y_role_t role) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || ig_node_is_display_hidden(ctx, idx)) return IG_NODE_NULL;
    if (ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_HIDDEN) return IG_NODE_NULL;
    if (n->style_hot[idx].opacity <= 0.001f) return IG_NODE_NULL;
    if (ig_node_a11y_role(ctx, idx) == role) return ig_node_from_idx(ctx, idx);
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        ig_node_t f = ig_a11y_find_landmark_rec(ctx, c, role);
        if (!ig_node_is_null(f)) return f;
    }
    return IG_NODE_NULL;
}

ig_node_t ig_a11y_find_landmark(const ig_ctx_t *ctx, ig_win_t win, ig_a11y_role_t landmark_role) {
    uint32_t widx = 0u, ridx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return IG_NODE_NULL;
    if (!ig_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return IG_NODE_NULL;
    return ig_a11y_find_landmark_rec(ctx, ridx, landmark_role);
}

static bool ig_a11y_node_has_click_listener(const ig_ctx_t *ctx, uint32_t idx) {
    for (uint32_t l = ctx->nodes.ev_head[idx]; l != IG_INVALID_IDX; l = ctx->listeners[l].next) {
        if (ctx->listeners[l].alive && !ctx->listeners[l].passive &&
            ctx->listeners[l].type == IG_EV_CLICK) return true;
    }
    return false;
}

bool ig_a11y_perform_action(ig_ctx_t *ctx, ig_node_t node, ig_a11y_action_t action) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return false;
    if (!ig_node_is_effectively_visible(ctx, node)) return false;

    uint32_t states = ig_node_a11y_states(ctx, idx);
    if ((states & IG_A11Y_STATE_DISABLED) != 0u) return false;

    if (action == IG_A11Y_ACTION_SCROLL_INTO_VIEW) {
        (void)ig_node_scroll_into_view(ctx, node, NULL);
        return true;
    }

    if (action == IG_A11Y_ACTION_FOCUS) {
        if ((states & IG_A11Y_STATE_FOCUSABLE) == 0u) return false;
        ig_focus_enter_keyboard_mode(ctx);
        ig_focus_set(ctx, node);
        return true;
    }

    if (action == IG_A11Y_ACTION_ACTIVATE) {
        ig_win_t win = ig_node_window(ctx, node);
        ig_a11y_role_t role = ig_node_a11y_role(ctx, idx);
        (void)ig_node_scroll_into_view(ctx, node, NULL);
        if ((states & IG_A11Y_STATE_FOCUSABLE) != 0u) {
            ig_focus_enter_keyboard_mode(ctx);
            ig_focus_set(ctx, node);
        }
        if (role == IG_A11Y_ROLE_TEXTBOX) return true;
        if (!ig_node_resolve(ctx, node, &idx)) return true;

        ig_rect_t rc = ctx->nodes.layout_out[idx].rect;
        bool had_click_l = ig_a11y_node_has_click_listener(ctx, idx);

        ig_ev_t clk;
        memset(&clk, 0, sizeof(clk));
        clk.win         = win;
        clk.type        = IG_EV_CLICK;
        clk.target      = node;
        clk.x           = rc.x + rc.w * 0.5f;
        clk.y           = rc.y + rc.h * 0.5f;
        clk.local_x     = rc.w * 0.5f;
        clk.local_y     = rc.h * 0.5f;
        clk.button      = IG_MOUSE_LEFT;
        clk.click_count = 1u;
        clk.time_ms     = (uint64_t)ig_now_ms_f64(ctx);
        ig_event_dispatch(ctx, &clk);

        if (!clk.prevent_default && !had_click_l && ig_node_is_alive(ctx, node)) {
            const char *live_href = ig_a11y_get_href(ctx, node);
            if (live_href && live_href[0]) {
                if ((live_href[0] == '#' || live_href[0] == '/') && ctx->router_go) {
                    ctx->router_go(ctx, live_href);
                } else {
                    (void)ig_open_url(ctx, live_href);
                }
            }
        }
        return true;
    }
    return false;
}

bool ig_a11y_get_info(const ig_ctx_t *ctx, ig_node_t node, ig_a11y_info_t *out) {
    uint32_t idx = 0u;
    if (!out || !ig_node_resolve(ctx, node, &idx)) return false;
    const ig_node_a11y_t *a = ig_node_a11y_ro(ctx, idx);
    const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
    const char *txt = (cn && cn->text) ? cn->text : NULL;
    out->role          = ig_node_a11y_role(ctx, idx);
    out->states        = a ? a->states : 0u;
    out->label         = (a && a->label) ? a->label : (txt ? txt : "");
    out->description   = (a && a->desc) ? a->desc : "";
    out->value_str     = (a && a->value_str) ? a->value_str : "";
    out->href          = (a && a->href) ? a->href : "";
    out->value_num     = a ? a->value_num : 0.0f;
    out->value_min     = a ? a->value_min : 0.0f;
    out->value_max     = a ? a->value_max : 0.0f;
    uint8_t hlevel     = a ? a->heading_level : 0u;
    if (out->role == IG_A11Y_ROLE_HEADING && hlevel == 0u && cn) {
        if (cn->type_role == IG_TYPE_DISPLAY || cn->type_role == IG_TYPE_H1) hlevel = 1u;
        else if (cn->type_role == IG_TYPE_H2) hlevel = 2u;
        else if (cn->type_role == IG_TYPE_H3) hlevel = 3u;
    }
    out->heading_level = hlevel;
    return true;
}

const char *ig_a11y_role_name(ig_a11y_role_t role) {
    switch (role) {
        case IG_A11Y_ROLE_WINDOW:      return "window";
        case IG_A11Y_ROLE_GROUP:       return "group";
        case IG_A11Y_ROLE_REGION:      return "region";
        case IG_A11Y_ROLE_HEADING:     return "heading";
        case IG_A11Y_ROLE_TEXT:        return "text";
        case IG_A11Y_ROLE_BUTTON:      return "button";
        case IG_A11Y_ROLE_CHECKBOX:    return "checkbox";
        case IG_A11Y_ROLE_SWITCH:      return "switch";
        case IG_A11Y_ROLE_RADIO:       return "radio";
        case IG_A11Y_ROLE_SLIDER:      return "slider";
        case IG_A11Y_ROLE_TEXTBOX:     return "textbox";
        case IG_A11Y_ROLE_TABLIST:     return "tablist";
        case IG_A11Y_ROLE_TAB:         return "tab";
        case IG_A11Y_ROLE_TABPANEL:    return "tabpanel";
        case IG_A11Y_ROLE_LIST:        return "list";
        case IG_A11Y_ROLE_LISTITEM:    return "listitem";
        case IG_A11Y_ROLE_MENU:        return "menu";
        case IG_A11Y_ROLE_MENUITEM:    return "menuitem";
        case IG_A11Y_ROLE_DIALOG:      return "dialog";
        case IG_A11Y_ROLE_ALERT:       return "alert";
        case IG_A11Y_ROLE_PROGRESSBAR: return "progressbar";
        case IG_A11Y_ROLE_IMAGE:       return "image";
        case IG_A11Y_ROLE_LINK:        return "link";
        case IG_A11Y_ROLE_TOOLBAR:     return "toolbar";
        case IG_A11Y_ROLE_TABLE:       return "table";
        case IG_A11Y_ROLE_ROW:         return "row";
        case IG_A11Y_ROLE_CELL:        return "cell";
        case IG_A11Y_ROLE_TREE:        return "tree";
        case IG_A11Y_ROLE_TREEITEM:    return "treeitem";
        case IG_A11Y_ROLE_COMBOBOX:    return "combobox";
        case IG_A11Y_ROLE_TOOLTIP:     return "tooltip";
        case IG_A11Y_ROLE_SEPARATOR:   return "separator";
        case IG_A11Y_ROLE_MAIN:        return "main";
        case IG_A11Y_ROLE_NAVIGATION:  return "navigation";
        case IG_A11Y_ROLE_BANNER:      return "banner";
        case IG_A11Y_ROLE_CONTENTINFO: return "contentinfo";
        case IG_A11Y_ROLE_SEARCH:      return "search";
        case IG_A11Y_ROLE_STATUS:      return "status";
        case IG_A11Y_ROLE_NONE:
        default:                        return "none";
    }
}

uint32_t ig_a11y_pending_changes(const ig_ctx_t *ctx) {
    return ctx ? ctx->a11y_change_count : 0u;
}

uint32_t ig_a11y_drain_changes(ig_ctx_t *ctx, ig_a11y_change_t *out, uint32_t max_count) {
    if (!ctx || ctx->a11y_change_count == 0u || ctx->a11y_change_cap == 0u) return 0u;
    uint32_t n = ctx->a11y_change_count;
    if (out && max_count < n) n = max_count;
    if (out && n > 0u) {
        uint32_t first_chunk = ctx->a11y_change_cap - ctx->a11y_change_head;
        if (first_chunk > n) first_chunk = n;
        memcpy(out, ctx->a11y_changes + ctx->a11y_change_head,
               (size_t)first_chunk * sizeof(ig_a11y_change_t));
        if (n > first_chunk) {
            memcpy(out + first_chunk, ctx->a11y_changes,
                   (size_t)(n - first_chunk) * sizeof(ig_a11y_change_t));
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

void ig_audit_report_init(ig_audit_report_t *rep, ig_alloc_t alloc) {
    if (!rep) return;
    memset(rep, 0, sizeof(*rep));
    rep->alloc = alloc.realloc_fn ? alloc : ig_alloc_default();
}

void ig_audit_report_free(ig_audit_report_t *rep) {
    if (!rep) return;
    ig_mem_free(&rep->alloc, rep->issues);
    rep->issues = NULL;
    rep->count  = 0u;
    rep->cap    = 0u;
}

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

static bool ig_role_is_interactive(ig_a11y_role_t role) {
    switch (role) {
        case IG_A11Y_ROLE_BUTTON:
        case IG_A11Y_ROLE_CHECKBOX:
        case IG_A11Y_ROLE_SWITCH:
        case IG_A11Y_ROLE_RADIO:
        case IG_A11Y_ROLE_SLIDER:
        case IG_A11Y_ROLE_TEXTBOX:
        case IG_A11Y_ROLE_TAB:
        case IG_A11Y_ROLE_MENUITEM:
        case IG_A11Y_ROLE_LINK:
        case IG_A11Y_ROLE_COMBOBOX:
        case IG_A11Y_ROLE_TREEITEM:
            return true;
        default:
            return false;
    }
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
        st->z_index == 0 && !ig_role_is_interactive(a11y_role) &&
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
    bool interactive = ig_role_is_interactive(a11y_role) ||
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

    /* 5. Unintentionally dimmed artwork check & WCAG 1.1.1 non-decorative image alt text */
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
            if (!ig_role_is_interactive(br) || br == IG_A11Y_ROLE_TREEITEM ||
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
            if (ig_role_is_interactive(cr) || cr == IG_A11Y_ROLE_DIALOG ||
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
        bool is_int = ig_role_is_interactive(ig_node_a11y_role(ctx, idx));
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
    ig_json_append_escaped(out, label);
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
            ig_json_append_escaped(out, a->href);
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
    if (ig_role_is_interactive(ig_node_a11y_role(ctx, idx))) return true;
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

static void ig_collect_subtree_text(const ig_ctx_t *ctx, uint32_t idx, ig_str_buf_t *out);

static bool ig_node_matches_needle_sub(const ig_ctx_t *ctx, uint32_t idx,
                                        const char *needle, int mode) {
    if (ig_node_matches_needle(ctx, idx, needle, mode)) return true;
    ig_str_buf_t sb;
    ig_str_buf_init(&sb, ctx->alloc);
    ig_collect_subtree_text(ctx, idx, &sb);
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

bool ig_a11y_effective_label(const ig_ctx_t *ctx, ig_node_t node, ig_str_buf_t *out) {
    if (!ctx || !out) return false;
    ig_str_buf_clear(out);
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return false;
    const char *lbl = ig_node_a11y_label_ro(ctx, idx);
    if (lbl && lbl[0]) {
        ig_str_buf_set_cstr(out, lbl);
        return true;
    }
    const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
    if (cn && cn->text && cn->text[0]) {
        ig_str_buf_set(out, cn->text, cn->text_len);
        return true;
    }
    ig_collect_subtree_text(ctx, idx, out);
    return out->len > 0u;
}

static bool ig_node_is_hovered_in_chain(const ig_ctx_t *ctx, ig_node_t node) {
    for (uint32_t i = 0u; i < ctx->hover_chain_len; i++) {
        if (ig_node_eq(ctx->hover_chain[i], node)) return true;
    }
    return false;
}

static void ig_collect_subtree_text(const ig_ctx_t *ctx, uint32_t idx, ig_str_buf_t *out) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || ig_node_is_display_hidden(ctx, idx)) return;
    if (ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_HIDDEN) return;
    const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
    if (cn && cn->text && cn->text_len > 0u) {
        if (out->len > 0u) ig_str_buf_append_cstr(out, " ");
        ig_str_buf_append(out, cn->text, cn->text_len);
        return;
    }
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        if (out->len >= 120u) break;
        ig_collect_subtree_text(ctx, c, out);
    }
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
    bool inter = ig_role_is_interactive(a_role) || ((a_states & IG_A11Y_STATE_FOCUSABLE) != 0u);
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
            ig_collect_subtree_text(ctx, idx, &txt_buf);
        }
        const char *eff_label = lbl[0] ? lbl : ig_str_buf_cstr(&txt_buf);

        if (*count > 0u) ig_str_buf_append_cstr(out, ",");
        (*count)++;

        char head[192];
        snprintf(head, sizeof(head), "{\"id\":%u,\"role\":\"%s\",\"label\":", h.raw, rname);
        ig_str_buf_append_cstr(out, head);
        ig_json_append_escaped(out, eff_label);
        ig_str_buf_append_cstr(out, ",\"text\":");
        ig_json_append_escaped(out, ig_str_buf_cstr(&txt_buf));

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
    ig_json_append_escaped(out, tip_txt);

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
        ig_json_append_escaped(out, lbl);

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
