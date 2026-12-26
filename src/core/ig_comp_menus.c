#include "ig_comp_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== 25. Cascading Context Menu & Submenus ==================== */

#define IG_CMENU_MAX_DEPTH 4u

typedef struct ig_cmenu_owned_item ig_cmenu_owned_item_t;
struct ig_cmenu_owned_item {
    char                   *label;
    char                   *shortcut;
    ig_icon_t              icon;
    bool                    separator;
    bool                    disabled;
    void                  (*on_select)(ig_ctx_t *ctx, void *ud);
    void                   *ud;
    struct ig_action       *action;
    ig_scope_t              action_scope;
    const void             *action_arg;
    ig_cmenu_owned_item_t *children;
    uint32_t                child_count;
};

typedef struct {
    ig_node_t                    panel;
    ig_scope_t                   scope;
    const ig_cmenu_owned_item_t *items;
    uint32_t                      count;
    int32_t                       active_idx;
    ig_node_t                   *row_nodes;
} ig_cmenu_lvl_t;

struct ig_context_menu {
    ig_alloc_t             alloc;
    ig_ctx_t              *ctx;
    ig_win_t               win;
    ig_node_t              win_root;
    ig_node_t              portal_root;
    ig_node_t              prev_focus;
    ig_node_t              open_anchor;
    ig_node_t              suppressed_anchor;
    uint32_t                down_lid;
    uint32_t                up_lid;
    uint32_t                click_lid;
    uint32_t                cancel_lid;
    uint32_t                key_lid;
    ig_cmenu_owned_item_t *owned_root_items;
    uint32_t                owned_root_count;
    ig_cmenu_lvl_t         lvls[IG_CMENU_MAX_DEPTH];
    uint32_t                depth;
    bool                    open;
    bool                    ovl_counted;
    bool                    restore_on_close;
};

typedef struct {
    ig_alloc_t         alloc;
    ig_context_menu_t *menu;
    uint32_t            lvl;
    uint32_t            idx;
} ig_cmenu_item_ud_t;

static void cmenu_free_items(ig_alloc_t *a, ig_cmenu_owned_item_t *items, uint32_t count) {
    if (!a || !items) return;
    for (uint32_t i = 0u; i < count; i++) {
        if (items[i].children && items[i].child_count > 0u) {
            cmenu_free_items(a, items[i].children, items[i].child_count);
        }
        ig_mem_free(a, items[i].label);
        ig_mem_free(a, items[i].shortcut);
    }
    ig_mem_free(a, items);
}

static ig_cmenu_owned_item_t *cmenu_clone_items(ig_ctx_t *ctx, ig_alloc_t *a, const ig_menu_item_t *src,
                                                 uint32_t count, uint32_t depth) {
    if (!a || !src || count == 0u || depth >= IG_CMENU_MAX_DEPTH) return NULL;
    ig_cmenu_owned_item_t *dst = (ig_cmenu_owned_item_t *)ig_mem_calloc(a, count, sizeof(ig_cmenu_owned_item_t));
    if (!dst) return NULL;
    for (uint32_t i = 0u; i < count; i++) {
        dst[i].icon         = src[i].icon;
        dst[i].separator    = src[i].separator;
        dst[i].disabled     = src[i].disabled;
        dst[i].on_select    = src[i].on_select;
        dst[i].ud           = src[i].ud;
        dst[i].action       = src[i].action;
        dst[i].action_arg   = src[i].action_arg;
        dst[i].action_scope = (src[i].action && ctx && ctx->action_owner_scope_fn)
                            ? ctx->action_owner_scope_fn(src[i].action) : IG_SCOPE_NULL;
        if (src[i].label)    dst[i].label    = ig_strdup_alloc(a, src[i].label);
        if (src[i].shortcut) dst[i].shortcut = ig_strdup_alloc(a, src[i].shortcut);
        if (src[i].children && src[i].child_count > 0u && depth + 1u < IG_CMENU_MAX_DEPTH) {
            dst[i].children = cmenu_clone_items(ctx, a, src[i].children, src[i].child_count, depth + 1u);
            dst[i].child_count = dst[i].children ? src[i].child_count : 0u;
        }
    }
    return dst;
}

static void cmenu_close_from(ig_context_menu_t *m, uint32_t from_lvl) {
    bool was_open = m->open;
    for (uint32_t l = from_lvl; l < m->depth; l++) {
        if (!ig_scope_is_null(m->lvls[l].scope)) {
            ig_scope_dispose(m->ctx, m->lvls[l].scope);
            m->lvls[l].scope = IG_SCOPE_NULL;
        }
        if (ig_node_is_alive(m->ctx, m->lvls[l].panel)) {
            ig_node_destroy(m->ctx, m->lvls[l].panel);
        }
        ig_mem_free(&m->alloc, m->lvls[l].row_nodes);
        memset(&m->lvls[l], 0, sizeof(m->lvls[l]));
    }
    if (from_lvl < m->depth) m->depth = from_lvl;
    if (m->depth == 0u) {
        if (m->owned_root_items) {
            cmenu_free_items(&m->alloc, m->owned_root_items, m->owned_root_count);
            m->owned_root_items = NULL;
            m->owned_root_count = 0u;
        }
        m->open        = false;
        m->open_anchor = IG_NODE_NULL;
        ig_comp_ovl_set_open(m->ctx, IG_OVL_MENU, &m->ovl_counted, false);
        if (was_open) {
            ig_node_t restore = m->restore_on_close ? m->prev_focus : IG_NODE_NULL;
            m->prev_focus       = IG_NODE_NULL;
            m->restore_on_close = false;
            if (ig_node_is_alive(m->ctx, restore)) {
                ig_focus_set(m->ctx, restore);
            }
        }
    }
}

static void cmenu_item_ud_free(void *ud) {
    ig_cmenu_item_ud_t *u = (ig_cmenu_item_ud_t *)ud;
    if (!u) return;
    ig_alloc_t a = u->alloc;
    ig_mem_free(&a, u);
}

static void cmenu_open_level(ig_context_menu_t *m, uint32_t lvl, float x, float y,
                             ig_node_t anchor_row, const ig_cmenu_owned_item_t *items, uint32_t count);

static void cmenu_highlight_level(ig_context_menu_t *m, uint32_t lvl, int32_t idx) {
    if (lvl >= m->depth) return;
    m->lvls[lvl].active_idx = idx;
    for (uint32_t i = 0u; i < m->lvls[lvl].count; i++) {
        ig_node_t rn = m->lvls[lvl].row_nodes[i];
        if (ig_node_is_alive(m->ctx, rn)) {
            bool active = ((int32_t)i == idx);
            uint32_t ridx = 0u;
            if (ig_node_resolve(m->ctx, rn, &ridx)) {
                ig_style_hot_t *sh = &m->ctx->nodes.style_hot[ridx];
                sh->bg_kind     = (uint8_t)(active ? IG_BG_SOLID : IG_BG_NONE);
                sh->bg_tok      = (uint8_t)(active ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE);
                sh->border_w    = 0.0f;
                sh->border_tok  = (uint8_t)IG_TOK_NONE;
                sh->elev        = (uint8_t)(active ? IG_ELEV_1 : IG_ELEV_0);
                sh->inner_rim_q = active ? (uint8_t)(0.14f * 255.0f + 0.5f) : 0u;
                ig_node_mark_dirty(m->ctx, rn, IG_DIRTY_PAINT);
            }
            ig_a11y_set_states(m->ctx, rn, IG_A11Y_STATE_SELECTED, active);
        }
    }
}

static void cmenu_item_enter(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_cmenu_item_ud_t *u = (ig_cmenu_item_ud_t *)ud;
    ig_context_menu_t *m = u->menu;
    if (u->lvl >= m->depth) return;
    cmenu_highlight_level(m, u->lvl, (int32_t)u->idx);
    const ig_cmenu_owned_item_t *it = &m->lvls[u->lvl].items[u->idx];
    if (it->children && it->child_count > 0u && !it->disabled) {
        cmenu_open_level(m, u->lvl + 1u, 0.0f, 0.0f, m->lvls[u->lvl].row_nodes[u->idx],
                         it->children, it->child_count);
    } else {
        cmenu_close_from(m, u->lvl + 1u);
    }
}

static void cmenu_item_click(ig_ev_t *ev, void *ud) {
    ig_cmenu_item_ud_t *u = (ig_cmenu_item_ud_t *)ud;
    ig_context_menu_t *m = u->menu;
    if (u->lvl >= m->depth) return;
    const ig_cmenu_owned_item_t *it = &m->lvls[u->lvl].items[u->idx];
    if (it->disabled || it->separator) return;
    if (it->children && it->child_count > 0u) {
        cmenu_open_level(m, u->lvl + 1u, 0.0f, 0.0f, m->lvls[u->lvl].row_nodes[u->idx],
                         it->children, it->child_count);
        ev->stop_propagation = true;
        return;
    }
    struct ig_action *act = it->action;
    ig_scope_t act_scope  = it->action_scope;
    const void *act_arg   = it->action_arg;
    void (*fn)(ig_ctx_t *, void *) = it->on_select;
    void *cb_ud = it->ud;
    ig_context_menu_close(m);
    bool ok = true;
    if (act && ev->ctx->action_trigger_fn) {
        ok = (!ig_scope_is_null(act_scope) && ig_scope_is_alive(ev->ctx, act_scope))
           ? ev->ctx->action_trigger_fn(ev->ctx, act, act_arg) : false;
    }
    if (ok && fn) fn(ev->ctx, cb_ud);
    ev->stop_propagation = true;
}

static void cmenu_open_level(ig_context_menu_t *m, uint32_t lvl, float x, float y,
                             ig_node_t anchor_row, const ig_cmenu_owned_item_t *items, uint32_t count) {
    if (!m || lvl >= IG_CMENU_MAX_DEPTH || !items || count == 0u) return;
    ig_node_t saved_prev = m->prev_focus;
    if (lvl == 0u && !m->open) {
        saved_prev = ig_focus_get(m->ctx);
        if (ig_node_is_null(saved_prev) && ig_node_is_alive(m->ctx, anchor_row)) {
            saved_prev = anchor_row;
        }
    }
    m->restore_on_close = false;
    if (lvl > 0u) cmenu_close_from(m, lvl);
    if (lvl == 0u) {
        m->prev_focus       = saved_prev;
        m->restore_on_close = true;
    }

    ig_ctx_t *ctx = m->ctx;
    ig_scope_t sc = ig_scope_create(ctx, ctx->root_scope);
    ig_scope_push(ctx, sc);

    ig_node_t proot = ig_node_is_alive(ctx, m->portal_root) ? m->portal_root : m->win_root;
    if (!ig_node_is_null(anchor_row)) {
        ig_node_t pr = ig_comp_find_portal_root(ctx, anchor_row);
        if (ig_node_is_alive(ctx, pr)) proot = pr;
    } else {
        ig_node_t hit = ig_hit_test(ctx, m->win, x, y, NULL);
        if (!ig_node_is_null(hit)) {
            ig_node_t pr = ig_comp_find_portal_root(ctx, hit);
            if (ig_node_is_alive(ctx, pr)) proot = pr;
        } else {
            ig_node_t pr = ig_comp_find_portal_root(ctx, ig_builder_parent(ctx));
            if (ig_node_is_alive(ctx, pr)) proot = pr;
        }
    }

    ig_node_t panel = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, proot, panel);
    {
        float rem = (ctx->tokens.rem_px > 1.0f) ? ctx->tokens.rem_px : 16.0f;
        float small_fpx = ig_tok_font_px(&ctx->tokens, IG_TYPE_SMALL);
        float gap_px = rem * 0.5f;
        float best_w = rem * 15.5f;
        float est_h  = rem * 0.70f + 4.0f;
        for (uint32_t i = 0u; i < count; i++) {
            const ig_cmenu_owned_item_t *it = &items[i];
            if (it->separator) {
                est_h += 1.0f + rem * 0.45f;
                continue;
            }
            est_h += rem * 2.25f + rem * 0.15f;
            const char *lbl = it->label ? it->label : "Action";
            float rw = rem * (0.35f * 2.0f + 0.65f * 2.0f) + 4.0f; /* panel pad + row pad + borders */
            if (it->icon != IG_ICON_NONE) rw += rem * 0.95f + gap_px;
            rw += ig_measure_str_px_w(ctx, lbl, strlen(lbl), small_fpx, false, 0u);
            if (it->shortcut && it->shortcut[0]) {
                rw += gap_px * 2.0f + ig_measure_str_px_w(ctx, it->shortcut, strlen(it->shortcut), small_fpx, false, 0u);
            }
            if (it->children && it->child_count > 0u) {
                rw += gap_px * 2.0f + rem * 0.85f;
            }
            rw += rem * 1.25f; /* safety margin for spacer & subpixel rounding */
            if (rw > best_w) best_w = rw;
        }
        float menu_w_rem = best_w / rem;
        if (menu_w_rem > 30.0f) menu_w_rem = 30.0f;

        ig_rect_t bounds = ig_comp_portal_bounds(ctx, m->win, proot);
        float ww = bounds.w, wh = bounds.h;
        float max_menu_h = fmaxf(16.0f, wh - 16.0f);
        if (est_h > max_menu_h) est_h = max_menu_h;
        float min_w_px = fminf(rem * 12.5f, fmaxf(16.0f, ww - 16.0f));

        ig_layout_in_t li = ig_layout_in_default();
        li.dir           = IG_DIR_COL;
        li.pad           = ig_pad_rem(0.35f);
        li.gap_y         = ig_rem(0.15f);
        li.width         = ig_rem(menu_w_rem);
        li.min_w         = ig_px(min_w_px);
        li.max_w         = ig_pct(90.0f);
        li.max_h         = ig_px(max_menu_h);
        li.scroll_y      = true;
        li.clip_overflow = true;
        li.auto_gutter   = true;
        if (!ig_node_is_null(anchor_row)) {
            li.pos              = IG_POS_ANCHORED;
            li.anchor           = anchor_row;
            li.anchor_side      = (lvl == 0u) ? IG_SIDE_BOTTOM : IG_SIDE_RIGHT;
            li.anchor_offset_px = 4.0f;
            li.flip_clamp       = true;
        } else {
            float est_w = fminf(rem * menu_w_rem, ww * 0.90f);
            float max_w_avail = fmaxf(16.0f, ww - 16.0f);
            if (est_w > max_w_avail) est_w = max_w_avail;
            float lx = x - bounds.x;
            float ly = y - bounds.y;
            float px = lx, py = ly;
            if (px + est_w > ww - 8.0f) px = lx - est_w;
            px = ig_clampf(px, 8.0f, fmaxf(8.0f, ww - est_w - 8.0f));
            if (py + est_h > wh - 8.0f) py = ly - est_h;
            py = ig_clampf(py, 8.0f, fmaxf(8.0f, wh - est_h - 8.0f));
            li.pos     = IG_POS_ABSOLUTE;
            li.inset_x = ig_px(px);
            li.inset_y = ig_px(py);
        }
        ig_node_set_layout(ctx, panel, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind          = IG_BG_SOLID;
        st.bg_tok           = IG_TOK_SURFACE_POPOVER;
        st.border_w         = 1.0f;
        st.border_tok       = IG_TOK_BORDER_SUBTLE;
        st.radius           = ig_radii_all(ctx->tokens.rad_md);
        st.elev             = IG_ELEV_3;
        st.inner_rim        = 0.15f;
        st.backdrop_blur_px = 18.0f;
        st.z_index          = (int16_t)(700 + (int16_t)lvl * 10);
        ig_node_set_style(ctx, panel, &st);
        ig_a11y_set_role(ctx, panel, IG_A11Y_ROLE_MENU);
        ig_a11y_set_label(ctx, panel, lvl == 0u ? "Context menu" : "Submenu");
    }

    ig_cmenu_lvl_t *lv = &m->lvls[lvl];
    lv->panel      = panel;
    lv->scope      = sc;
    lv->items      = items;
    lv->count      = count;
    lv->active_idx = -1;
    lv->row_nodes  = (ig_node_t *)ig_mem_calloc(&m->alloc, count, sizeof(ig_node_t));

    IG_MOUNT(ctx, panel) {
        for (uint32_t i = 0u; i < count; i++) {
            const ig_cmenu_owned_item_t *it = &items[i];
            if (it->separator) {
                ig_build_box(ctx, &(ig_box_t){
                    .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .margin = ig_pad_xy_rem(0.0f, 0.2f), .no_shrink = true },
                    .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
                });
                continue;
            }
            const char *lbl = it->label ? it->label : "Action";
            ig_node_t row = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.5f),
                            .pad = ig_pad_xy_rem(0.65f, 0.35f), .w = ig_pct(100.0f),
                            .min_h = ig_rem(2.2f), .no_shrink = true },
                .style  = { .radius_rem = 0.42f, .opacity = it->disabled ? 0.5f : 1.0f },
                .role   = IG_A11Y_ROLE_MENUITEM, .a11y_label = lbl,
            });
            uint32_t ridx = 0u;
            if (ig_node_resolve(ctx, row, &ridx)) {
                ctx->nodes.style_hot[ridx].cursor = (uint8_t)(it->disabled ? IG_CURSOR_NOT_ALLOWED : IG_CURSOR_POINTER);
            }
            if (it->disabled) ig_a11y_set_states(ctx, row, IG_A11Y_STATE_DISABLED, true);

            ig_builder_push(ctx, row);
            if (it->icon != IG_ICON_NONE) {
                ig_node_t ic = ig_build_icon(ctx, it->icon, &(ig_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IG_TOK_FG_SECONDARY });
                uint32_t iidx = 0u;
                if (ig_node_resolve(ctx, ic, &iidx)) ctx->nodes.layout_hot[iidx].flex_shrink = 0.0f;
            }
            ig_build_text(ctx, lbl, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true,
            });
            ig_build_spacer(ctx);
            if (it->shortcut && it->shortcut[0]) {
                ig_build_text(ctx, it->shortcut, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true,
                    .no_shrink = true, .non_selectable = true,
                });
            }
            if (it->children && it->child_count > 0u) {
                ig_node_t chv = ig_build_icon(ctx, IG_ICON_CHEVRON_RIGHT, &(ig_icon_spec_t){ .size_rem = 0.85f, .fg_tok = IG_TOK_FG_SECONDARY });
                uint32_t cidx = 0u;
                if (ig_node_resolve(ctx, chv, &cidx)) ctx->nodes.layout_hot[cidx].flex_shrink = 0.0f;
            }
            ig_builder_pop(ctx);
            lv->row_nodes[i] = row;

            ig_cmenu_item_ud_t *iu = (ig_cmenu_item_ud_t *)ig_mem_calloc(&m->alloc, 1u, sizeof(ig_cmenu_item_ud_t));
            if (iu) {
                iu->alloc = m->alloc; iu->menu = m; iu->lvl = lvl; iu->idx = i;
                ig_on_cleanup(ctx, cmenu_item_ud_free, iu);
                ig_node_on(ctx, row, IG_EV_POINTER_ENTER, false, cmenu_item_enter, iu);
                ig_node_on(ctx, row, IG_EV_CLICK,         false, cmenu_item_click, iu);
            }
        }
    }

    ig_scope_pop(ctx);
    m->depth = lvl + 1u;
    m->open  = true;
    ig_comp_ovl_set_open(ctx, IG_OVL_MENU, &m->ovl_counted, true);
}

static void cmenu_open_root(ig_context_menu_t *menu, float x, float y, ig_node_t anchor,
                            const ig_menu_item_t *items, uint32_t count) {
    if (!menu || !items || count == 0u) return;
    /* Deep-copy caller's item tree BEFORE closing old levels so stack-allocated arrays are 100% safe */
    ig_cmenu_owned_item_t *cloned = cmenu_clone_items(menu->ctx, &menu->alloc, items, count, 0u);
    if (!cloned) return;
    ig_node_t saved_prev = menu->prev_focus;
    if (!menu->open) {
        saved_prev = ig_focus_get(menu->ctx);
        if (ig_node_is_null(saved_prev) && ig_node_is_alive(menu->ctx, anchor)) {
            saved_prev = anchor;
        }
    }
    menu->restore_on_close = false;
    cmenu_close_from(menu, 0u);
    menu->prev_focus        = saved_prev;
    menu->open_anchor       = anchor;
    menu->suppressed_anchor = IG_NODE_NULL;
    menu->owned_root_items  = cloned;
    menu->owned_root_count  = count;
    cmenu_open_level(menu, 0u, x, y, anchor, menu->owned_root_items, menu->owned_root_count);
}

static void cmenu_outside_down(ig_ev_t *ev, void *ud) {
    ig_context_menu_t *m = (ig_context_menu_t *)ud;
    if (!m->open) {
        m->suppressed_anchor = IG_NODE_NULL;
        return;
    }
    for (uint32_t l = 0u; l < m->depth; l++) {
        if (ig_comp_node_is_descendant_of(ev->ctx, ev->target, m->lvls[l].panel)) return;
    }
    ig_node_t hit_anchor = IG_NODE_NULL;
    if (ev->button == IG_MOUSE_LEFT &&
        !ig_node_is_null(m->open_anchor) &&
        ig_comp_node_is_descendant_of(ev->ctx, ev->target, m->open_anchor)) {
        hit_anchor = m->open_anchor;
    }
    m->restore_on_close = false;
    ig_context_menu_close(m);
    m->suppressed_anchor = hit_anchor;
}

static void cmenu_outside_up(ig_ev_t *ev, void *ud) {
    ig_context_menu_t *m = (ig_context_menu_t *)ud;
    if (ig_node_is_null(m->suppressed_anchor)) return;
    if (ev->button != IG_MOUSE_LEFT ||
        !ig_comp_node_is_descendant_of(ev->ctx, ev->target, m->suppressed_anchor)) {
        m->suppressed_anchor = IG_NODE_NULL;
    }
}

static void cmenu_click_bubble(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_context_menu_t *m = (ig_context_menu_t *)ud;
    m->suppressed_anchor = IG_NODE_NULL;
}

static void cmenu_pointer_cancel(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_context_menu_t *m = (ig_context_menu_t *)ud;
    m->suppressed_anchor = IG_NODE_NULL;
}

static void cmenu_key_cap(ig_ev_t *ev, void *ud) {
    ig_context_menu_t *m = (ig_context_menu_t *)ud;
    if (!m->open) {
        m->suppressed_anchor = IG_NODE_NULL;
        return;
    }
    if (ev->stop_propagation || ev->prevent_default) return;
    if (m->depth == 0u) return;
    if (ig_comp_ovl_higher_open(ev->ctx, IG_OVL_MENU)) return;
    uint32_t lvl = m->depth - 1u;
    ig_cmenu_lvl_t *lv = &m->lvls[lvl];

    if (ev->key == IG_KEY_ESCAPE) {
        ig_focus_enter_keyboard_mode(ev->ctx);
        if (m->depth > 1u) {
            cmenu_close_from(m, m->depth - 1u);
        } else {
            m->restore_on_close = true;
            ig_context_menu_close(m);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
    } else if (ev->key == IG_KEY_TAB || ev->key == IG_KEY_DOWN || ev->key == IG_KEY_UP) {
        int32_t d = (ev->key == IG_KEY_UP || (ev->key == IG_KEY_TAB && (ev->mods & IG_MOD_SHIFT) != 0u)) ? -1 : 1;
        int32_t nxt = lv->active_idx;
        for (uint32_t step = 0u; step < lv->count; step++) {
            nxt = (nxt + d + (int32_t)lv->count) % (int32_t)lv->count;
            if (!lv->items[nxt].separator && !lv->items[nxt].disabled) break;
        }
        cmenu_highlight_level(m, lvl, nxt);
        ev->stop_propagation = true; ev->prevent_default = true;
    } else if (ev->key == IG_KEY_HOME || ev->key == IG_KEY_END) {
        int32_t nxt = (ev->key == IG_KEY_HOME) ? 0 : (int32_t)lv->count - 1;
        int32_t d   = (ev->key == IG_KEY_HOME) ? 1 : -1;
        for (uint32_t step = 0u; step < lv->count; step++) {
            if (!lv->items[nxt].separator && !lv->items[nxt].disabled) break;
            nxt = (nxt + d + (int32_t)lv->count) % (int32_t)lv->count;
        }
        cmenu_highlight_level(m, lvl, nxt);
        ev->stop_propagation = true; ev->prevent_default = true;
    } else if (ev->key == IG_KEY_RIGHT && lv->active_idx >= 0 && (uint32_t)lv->active_idx < lv->count) {
        const ig_cmenu_owned_item_t *it = &lv->items[lv->active_idx];
        if (it->children && it->child_count > 0u) {
            cmenu_open_level(m, lvl + 1u, 0.0f, 0.0f, lv->row_nodes[lv->active_idx], it->children, it->child_count);
            if (m->depth > lvl + 1u) cmenu_highlight_level(m, lvl + 1u, 0);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
    } else if (ev->key == IG_KEY_LEFT && m->depth > 1u) {
        cmenu_close_from(m, m->depth - 1u);
        ev->stop_propagation = true; ev->prevent_default = true;
    } else if ((ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) &&
               lv->active_idx >= 0 && (uint32_t)lv->active_idx < lv->count) {
        const ig_cmenu_owned_item_t *it = &lv->items[lv->active_idx];
        if (it->children && it->child_count > 0u) {
            cmenu_open_level(m, lvl + 1u, 0.0f, 0.0f, lv->row_nodes[lv->active_idx], it->children, it->child_count);
            if (m->depth > lvl + 1u) cmenu_highlight_level(m, lvl + 1u, 0);
        } else if (!it->disabled && !it->separator) {
            struct ig_action *act = it->action;
            ig_scope_t act_scope  = it->action_scope;
            const void *act_arg   = it->action_arg;
            void (*fn)(ig_ctx_t *, void *) = it->on_select;
            void *cb_ud = it->ud;
            m->restore_on_close = true;
            ig_context_menu_close(m);
            bool ok = true;
            if (act && ev->ctx->action_trigger_fn) {
                ok = (!ig_scope_is_null(act_scope) && ig_scope_is_alive(ev->ctx, act_scope))
                   ? ev->ctx->action_trigger_fn(ev->ctx, act, act_arg) : false;
            }
            if (ok && fn) fn(ev->ctx, cb_ud);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
    }
}

static void cmenu_cleanup(void *ud) {
    ig_context_menu_t *m = (ig_context_menu_t *)ud;
    if (!m) return;
    if (m->ctx) {
        for (uint32_t i = 0u; i < m->ctx->wins.count; i++) {
            if (m->ctx->wins.svc_menu[i] == m) m->ctx->wins.svc_menu[i] = NULL;
        }
    }
    cmenu_close_from(m, 0u);
    if (m->down_lid   && ig_node_is_alive(m->ctx, m->win_root)) ig_node_off(m->ctx, m->win_root, m->down_lid);
    if (m->up_lid     && ig_node_is_alive(m->ctx, m->win_root)) ig_node_off(m->ctx, m->win_root, m->up_lid);
    if (m->click_lid  && ig_node_is_alive(m->ctx, m->win_root)) ig_node_off(m->ctx, m->win_root, m->click_lid);
    if (m->cancel_lid && ig_node_is_alive(m->ctx, m->win_root)) ig_node_off(m->ctx, m->win_root, m->cancel_lid);
    if (m->key_lid    && ig_node_is_alive(m->ctx, m->win_root)) ig_node_off(m->ctx, m->win_root, m->key_lid);
    ig_alloc_t a = m->alloc;
    ig_mem_free(&a, m);
}

ig_context_menu_t *ig_context_menu_create(ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx) return NULL;
    ig_cmenu_register_(ctx);
    ig_node_t wroot = ig_win_root(ctx, win);
    if (ig_node_is_null(wroot)) return NULL;
    ig_context_menu_t *m = (ig_context_menu_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_context_menu_t));
    if (!m) return NULL;
    ig_node_t proot = ig_comp_find_portal_root(ctx, ig_builder_parent(ctx));
    if (!ig_node_is_alive(ctx, proot)) proot = wroot;
    m->alloc       = ctx->alloc;
    m->ctx         = ctx;
    m->win         = win;
    m->win_root    = wroot;
    m->portal_root = proot;
    m->down_lid    = ig_node_on(ctx, wroot, IG_EV_POINTER_DOWN,   true,  cmenu_outside_down,   m);
    m->up_lid      = ig_node_on(ctx, wroot, IG_EV_POINTER_UP,     true,  cmenu_outside_up,     m);
    m->click_lid   = ig_node_on(ctx, wroot, IG_EV_CLICK,          false, cmenu_click_bubble,   m);
    m->cancel_lid  = ig_node_on(ctx, wroot, IG_EV_POINTER_CANCEL, true,  cmenu_pointer_cancel, m);
    m->key_lid     = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN,       true,  cmenu_key_cap,        m);
    ig_on_cleanup(ctx, cmenu_cleanup, m);
    return m;
}

void ig_context_menu_open(ig_context_menu_t *menu, float x, float y,
                           const ig_menu_item_t *items, uint32_t count) {
    if (!menu) return;
    menu->suppressed_anchor = IG_NODE_NULL;
    cmenu_open_root(menu, x, y, IG_NODE_NULL, items, count);
}

void ig_context_menu_open_at_node(ig_context_menu_t *menu, ig_node_t anchor,
                                   const ig_menu_item_t *items, uint32_t count) {
    if (!menu) return;
    if (!ig_node_is_null(anchor)) {
        if (!ig_node_is_null(menu->suppressed_anchor) &&
            ig_node_eq(menu->suppressed_anchor, anchor)) {
            bool same_press = menu->ctx &&
                              !ig_node_is_null(menu->ctx->press_target) &&
                              ig_comp_node_is_descendant_of(menu->ctx, menu->ctx->press_target, anchor);
            menu->suppressed_anchor = IG_NODE_NULL;
            if (same_press) return;
        }
        if (menu->open && ig_node_eq(menu->open_anchor, anchor)) {
            menu->suppressed_anchor = IG_NODE_NULL;
            ig_context_menu_close(menu);
            return;
        }
    }
    menu->suppressed_anchor = IG_NODE_NULL;
    cmenu_open_root(menu, 0.0f, 0.0f, anchor, items, count);
}

bool ig_context_menu_is_anchored_at_(const ig_context_menu_t *menu, ig_node_t anchor) {
    return menu && menu->open && !ig_node_is_null(anchor) && ig_node_eq(menu->open_anchor, anchor);
}

void ig_context_menu_close(ig_context_menu_t *menu) {
    if (!menu) return;
    menu->suppressed_anchor = IG_NODE_NULL;
    cmenu_close_from(menu, 0u);
}

bool ig_context_menu_is_open(const ig_context_menu_t *menu) {
    return menu ? menu->open : false;
}


void ig_cmenu_register_(ig_ctx_t *ctx) {
    if (!ctx) return;
    ctx->cmenu_is_open_win      = ig_win_has_open_menu;
    ctx->cmenu_close_win        = ig_win_close_open_menu;
    ctx->cmenu_default_for_node = ig_default_context_menu_for_node;
}

ig_context_menu_t *ig_win_menu(ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return NULL;
    ig_cmenu_register_(ctx);
    if (ctx->wins.svc_menu[widx]) {
        ig_context_menu_t *m = (ig_context_menu_t *)ctx->wins.svc_menu[widx];
        ig_node_t proot = ig_comp_resolve_builder_portal_root(ctx, m->win_root);
        if (!ig_node_is_null(proot) && ig_node_is_alive(ctx, proot)) {
            m->portal_root = proot;
        }
        return m;
    }
    ig_scope_t sc = ig_comp_win_ensure_svc_scope(ctx, widx);
    ig_node_t saved_last = ctx->build_last;
    ig_scope_push(ctx, sc);
    ig_context_menu_t *svc = ig_context_menu_create(ctx, win);
    ig_scope_pop(ctx);
    ctx->build_last = saved_last;
    ctx->wins.svc_menu[widx] = svc;
    return svc;
}

bool ig_win_has_open_menu(const ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return false;
    const ig_context_menu_t *m = (const ig_context_menu_t *)ctx->wins.svc_menu[widx];
    return m && m->open;
}

void ig_win_close_open_menu(ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return;
    ig_context_menu_t *m = (ig_context_menu_t *)ctx->wins.svc_menu[widx];
    if (m && m->open) {
        ig_context_menu_close(m);
    }
}

static void ig_def_cmenu_doc_cut(ig_ctx_t *ctx, void *ud) {
    (void)ud;
    if (!ctx || ctx->cmenu_doc_read_only || !ig_doc_is_alive(ctx, ctx->cmenu_doc)) return;
    if (ig_doc_cut(ctx, ctx->cmenu_doc, (uint64_t)ig_now_ms_f64(ctx)) && ctx->cmenu_doc_on_change) {
        ctx->cmenu_doc_on_change(ctx, ctx->cmenu_doc, ctx->cmenu_doc_ud);
    }
}

static void ig_def_cmenu_doc_copy(ig_ctx_t *ctx, void *ud) {
    (void)ud;
    if (!ctx || !ig_doc_is_alive(ctx, ctx->cmenu_doc)) return;
    (void)ig_doc_copy(ctx, ctx->cmenu_doc);
}

static void ig_def_cmenu_doc_paste(ig_ctx_t *ctx, void *ud) {
    (void)ud;
    if (!ctx || ctx->cmenu_doc_read_only || !ig_doc_is_alive(ctx, ctx->cmenu_doc)) return;
    if (ig_doc_paste(ctx, ctx->cmenu_doc, (uint64_t)ig_now_ms_f64(ctx)) && ctx->cmenu_doc_on_change) {
        ctx->cmenu_doc_on_change(ctx, ctx->cmenu_doc, ctx->cmenu_doc_ud);
    }
}

static void ig_def_cmenu_doc_select_all(ig_ctx_t *ctx, void *ud) {
    (void)ud;
    if (!ctx || !ig_doc_is_alive(ctx, ctx->cmenu_doc)) return;
    ig_doc_select_all(ctx, ctx->cmenu_doc);
}

bool ig_default_context_menu_for_doc(ig_ctx_t *ctx, ig_win_t win, float x, float y,
                                     ig_doc_t doc, bool read_only,
                                     ig_text_change_fn on_change, void *ud) {
    if (!ctx || !ig_doc_is_alive(ctx, doc)) return false;
    ig_context_menu_t *menu = ig_win_menu(ctx, win);
    if (!menu) return false;
    ctx->cmenu_doc           = doc;
    ctx->cmenu_doc_read_only = read_only;
    ctx->cmenu_doc_on_change = on_change;
    ctx->cmenu_doc_ud        = ud;

    bool has_sel = ig_doc_has_selection(ctx, doc);
    bool has_txt = ig_doc_len(ctx, doc) > 0u;
    const ig_menu_item_t items[5] = {
        { .label = "Cut",        .shortcut = "Ctrl+X", .disabled = read_only || !has_sel, .on_select = ig_def_cmenu_doc_cut },
        { .label = "Copy",       .shortcut = "Ctrl+C", .disabled = !has_sel,              .on_select = ig_def_cmenu_doc_copy },
        { .label = "Paste",      .shortcut = "Ctrl+V", .disabled = read_only,             .on_select = ig_def_cmenu_doc_paste },
        { .separator = true },
        { .label = "Select All", .shortcut = "Ctrl+A", .disabled = !has_txt,              .on_select = ig_def_cmenu_doc_select_all },
    };
    ig_context_menu_open(menu, x, y, items, 5u);
    return ig_context_menu_is_open(menu);
}

static void ig_def_cmenu_link_open(ig_ctx_t *ctx, void *ud) {
    (void)ud;
    if (!ctx || !ctx->cmenu_href[0]) return;
    (void)ig_open_url(ctx, ctx->cmenu_href);
}

static void ig_def_cmenu_link_copy(ig_ctx_t *ctx, void *ud) {
    (void)ud;
    if (!ctx || !ctx->cmenu_href[0]) return;
    char resolved[2048];
    const char *to_copy = ctx->cmenu_href;
    if (ctx->has_backend && ctx->backend.resolve_url &&
        ctx->backend.resolve_url(ctx->backend.ud, ctx->cmenu_href, resolved, (uint32_t)sizeof(resolved)) &&
        resolved[0]) {
        to_copy = resolved;
    }
    ig_clipboard_set(ctx, to_copy, strlen(to_copy));
}

static void ig_def_cmenu_text_copy(ig_ctx_t *ctx, void *ud) {
    (void)ud;
    if (!ctx) return;
    ig_str_buf_t sb;
    ig_str_buf_init(&sb, ctx->alloc);
    if ((ig_ctx_get_selected_text(ctx, &sb) && sb.len > 0u) ||
        (ig_node_is_alive(ctx, ctx->cmenu_node) &&
         ig_node_get_selected_text(ctx, ctx->cmenu_node, &sb) && sb.len > 0u)) {
        ig_clipboard_set(ctx, sb.data, sb.len);
    }
    ig_str_buf_free(&sb);
}

bool ig_default_context_menu_for_node(ig_ctx_t *ctx, ig_win_t win, float x, float y,
                                      ig_node_t target) {
    if (!ctx || ig_node_is_null(target)) return false;

    /* 1. Node or ancestor with href -> Link context menu */
    const char *href = NULL;
    ig_node_t hnode = ig_find_href_node(ctx, target, &href);
    if (!ig_node_is_null(hnode) && href && href[0]) {
        ig_context_menu_t *menu = ig_win_menu(ctx, win);
        if (!menu) return false;
        snprintf(ctx->cmenu_href, sizeof(ctx->cmenu_href), "%s", href);
        bool can_open_tab = ig_url_is_safe(href) ||
                            (ctx->has_backend && ctx->backend.resolve_url != NULL);
        ig_menu_item_t items[2];
        uint32_t item_count = 0u;
        if (can_open_tab) {
            items[item_count++] = (ig_menu_item_t){
                .label = "Open in new tab", .on_select = ig_def_cmenu_link_open,
            };
        }
        items[item_count++] = (ig_menu_item_t){
            .label = "Copy link address", .on_select = ig_def_cmenu_link_copy,
        };
        ig_context_menu_open(menu, x, y, items, item_count);
        return ig_context_menu_is_open(menu);
    }

    /* 2. Selected static/multi-node text -> Copy menu */
    if (ig_ctx_node_in_text_selection(ctx, target)) {
        ig_context_menu_t *menu = ig_win_menu(ctx, win);
        if (!menu) return false;
        ctx->cmenu_node = target;
        const ig_menu_item_t items[1] = {
            { .label = "Copy", .shortcut = "Ctrl+C", .on_select = ig_def_cmenu_text_copy },
        };
        ig_context_menu_open(menu, x, y, items, 1u);
        return ig_context_menu_is_open(menu);
    }
    return false;
}
