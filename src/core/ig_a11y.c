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
    if (role == IG_A11Y_ROLE_TEXTBOX) g_ig_textbox_registered = 1u;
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
    if (v) {
        g_ig_href_registered = 1u;
        ig_cmenu_register_(ctx);
    }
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

void ig_collect_subtree_text_(const ig_ctx_t *ctx, uint32_t idx, ig_str_buf_t *out) {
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
        ig_collect_subtree_text_(ctx, c, out);
    }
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
    ig_collect_subtree_text_(ctx, idx, out);
    return out->len > 0u;
}
