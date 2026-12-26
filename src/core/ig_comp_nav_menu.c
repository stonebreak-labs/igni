#include "ig_comp_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== 13b. Responsive Navigation / Hamburger Menu ==================== */

typedef struct ig_nav_menu_rt ig_nav_menu_rt_t;

typedef struct {
    ig_nav_menu_rt_t *rt;
    uint32_t           index;
    bool               from_menu;
} ig_nav_item_ud_t;

struct ig_nav_menu_rt {
    ig_ctx_t         *ctx;
    ig_alloc_t        alloc;
    ig_win_t          win;
    ig_node_t         win_root;
    ig_node_t         host;
    ig_node_t         inline_row;
    ig_node_t         trigger_btn;
    ig_node_t         active_pill_txt;
    ig_node_t         popup;
    ig_node_t        *inline_btns;
    ig_node_t        *inline_lbls;
    ig_node_t        *inline_bars;
    ig_node_t        *menu_rows;
    ig_node_t        *menu_checks;
    ig_nav_item_t    *items;
    char             **owned_labels;
    char             **owned_shortcuts;
    char             **owned_prefetch;
    ig_nav_item_ud_t *item_uds;
    uint32_t           item_count;
    ig_sig_t          active_sig;
    ig_sig_t          open_sig;
    ig_bp_t           collapse_below;
    float              collapse_rem;
    bool               show_active_pill;
    bool               has_mode;
    bool               is_collapsed;
    bool               open_inited;
    bool               is_open;
    bool               ovl_counted;
    bool               skip_restore_once;
    int32_t            last_active;
    ig_node_t         prev_focus;
    uint32_t           down_lid;
    uint32_t           key_lid;
};

static void ig_nav_menu_cleanup(void *ud) {
    ig_nav_menu_rt_t *rt = (ig_nav_menu_rt_t *)ud;
    if (!rt) return;
    if (rt->ctx) {
        ig_comp_ovl_set_open(rt->ctx, IG_OVL_POPOVER, &rt->ovl_counted, false);
        if (rt->is_open && ig_comp_node_is_descendant_of(rt->ctx, ig_focus_get(rt->ctx), rt->popup)) {
            if (ig_node_is_alive(rt->ctx, rt->trigger_btn)) ig_focus_set(rt->ctx, rt->trigger_btn);
            else                                             ig_focus_clear(rt->ctx);
        }
        if (rt->down_lid && ig_node_is_alive(rt->ctx, rt->win_root)) {
            ig_node_off(rt->ctx, rt->win_root, rt->down_lid);
        }
        if (rt->key_lid && ig_node_is_alive(rt->ctx, rt->win_root)) {
            ig_node_off(rt->ctx, rt->win_root, rt->key_lid);
        }
        if (ig_node_is_alive(rt->ctx, rt->popup)) {
            ig_node_destroy(rt->ctx, rt->popup);
        }
    }
    ig_alloc_t a = rt->alloc;
    if (rt->owned_labels) {
        for (uint32_t i = 0u; i < rt->item_count; i++) ig_mem_free(&a, rt->owned_labels[i]);
        ig_mem_free(&a, rt->owned_labels);
    }
    if (rt->owned_shortcuts) {
        for (uint32_t i = 0u; i < rt->item_count; i++) ig_mem_free(&a, rt->owned_shortcuts[i]);
        ig_mem_free(&a, rt->owned_shortcuts);
    }
    if (rt->owned_prefetch) {
        for (uint32_t i = 0u; i < rt->item_count; i++) ig_mem_free(&a, rt->owned_prefetch[i]);
        ig_mem_free(&a, rt->owned_prefetch);
    }
    ig_mem_free(&a, rt->inline_btns);
    ig_mem_free(&a, rt->inline_lbls);
    ig_mem_free(&a, rt->inline_bars);
    ig_mem_free(&a, rt->menu_rows);
    ig_mem_free(&a, rt->menu_checks);
    ig_mem_free(&a, rt->items);
    ig_mem_free(&a, rt->item_uds);
    ig_mem_free(&a, rt);
}

static void ig_nav_menu_sync_mode(ig_ctx_t *ctx, void *ud) {
    ig_nav_menu_rt_t *rt = (ig_nav_menu_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->host)) return;
    if (!ig_win_is_null(rt->win)) {
        (void)ig_sig_get_i32(ctx, ig_win_size_signal(ctx, rt->win));
    }
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));

    bool collapse = false;
    if (rt->collapse_rem > 0.0f) {
        float w_rem = ig_node_bp_width_rem(ctx, rt->host);
        collapse = (w_rem + 1e-3f < rt->collapse_rem);
    } else {
        ig_bp_t cur_bp = ig_node_breakpoint(ctx, rt->host);
        collapse = ((uint32_t)cur_bp < (uint32_t)rt->collapse_below);
    }

    if (rt->has_mode && collapse == rt->is_collapsed) return;
    rt->has_mode     = true;
    rt->is_collapsed = collapse;

    if (ig_node_is_alive(ctx, rt->inline_row)) {
        ig_node_set_display(ctx, rt->inline_row, collapse ? IG_DISPLAY_NONE : IG_DISPLAY_FLEX);
    }
    if (ig_node_is_alive(ctx, rt->trigger_btn)) {
        ig_node_set_display(ctx, rt->trigger_btn, collapse ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    }
    if (!collapse && !ig_sig_is_null(rt->open_sig) && ig_sig_get_bool(ctx, rt->open_sig)) {
        rt->skip_restore_once = true;
        ig_sig_set_bool(ctx, rt->open_sig, false);
    }
    ig_node_t foc = ig_focus_get(ctx);
    if (!ig_node_is_null(foc) && !ig_node_is_effectively_visible(ctx, foc)) {
        ig_focus_clear(ctx);
    }
}

static void ig_nav_menu_sync_active(ig_ctx_t *ctx, void *ud) {
    ig_nav_menu_rt_t *rt = (ig_nav_menu_rt_t *)ud;
    if (!rt) return;
    int32_t active = !ig_sig_is_null(rt->active_sig) ? ig_sig_get_i32(ctx, rt->active_sig) : -1;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));

    for (uint32_t i = 0u; i < rt->item_count; i++) {
        bool sel = ((int32_t)i == active);
        if (ig_node_is_alive(ctx, rt->inline_btns[i])) {
            /* Stonebreak Core: borderless liquid-glass active pill with curved top catch-light */
            ig_style_t st = *ig_node_get_style(ctx, rt->inline_btns[i]);
            st.bg_kind       = sel ? IG_BG_SOLID : IG_BG_NONE;
            st.bg_tok        = sel ? IG_TOK_SURFACE_ELEVATED : IG_TOK_NONE;
            st.border_w      = 0.0f;
            st.border_tok    = IG_TOK_NONE;
            st.elev          = sel ? IG_ELEV_1 : IG_ELEV_0;
            st.inner_rim     = sel ? 0.18f : 0.0f;
            st.tactile_sheen = sel;
            ig_node_set_style(ctx, rt->inline_btns[i], &st);
            ig_a11y_set_states(ctx, rt->inline_btns[i], IG_A11Y_STATE_SELECTED, sel);
        }
        if (rt->inline_lbls && ig_node_is_alive(ctx, rt->inline_lbls[i])) {
            ig_node_set_fg_tok(ctx, rt->inline_lbls[i],
                                sel ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY);
        }
        if (rt->inline_bars && ig_node_is_alive(ctx, rt->inline_bars[i])) {
            ig_node_set_opacity(ctx, rt->inline_bars[i], 0.0f);
        }
        if (ig_node_is_alive(ctx, rt->menu_rows[i])) {
            ig_style_t rst = *ig_node_get_style(ctx, rt->menu_rows[i]);
            rst.bg_kind    = sel ? IG_BG_SOLID : IG_BG_NONE;
            rst.bg_tok     = sel ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE;
            rst.border_w   = sel ? 1.0f : 0.0f;
            rst.border_tok = sel ? IG_TOK_BORDER_SUBTLE : IG_TOK_NONE;
            rst.inner_rim  = sel ? 0.14f : 0.0f;
            ig_node_set_style(ctx, rt->menu_rows[i], &rst);
            ig_a11y_set_states(ctx, rt->menu_rows[i], IG_A11Y_STATE_SELECTED, sel);
        }
        if (ig_node_is_alive(ctx, rt->menu_checks[i])) {
            ig_node_set_opacity(ctx, rt->menu_checks[i], sel ? 1.0f : 0.0f);
        }
    }

    if (rt->show_active_pill && ig_node_is_alive(ctx, rt->active_pill_txt) &&
        active != rt->last_active) {
        rt->last_active = active;
        const char *lbl = (active >= 0 && (uint32_t)active < rt->item_count && rt->items[active].label)
                        ? rt->items[active].label : "Menu";
        ig_node_set_text(ctx, rt->active_pill_txt, lbl);
    }
}

static void ig_nav_menu_sync_open(ig_ctx_t *ctx, void *ud) {
    ig_nav_menu_rt_t *rt = (ig_nav_menu_rt_t *)ud;
    if (!rt) return;
    bool open = !ig_sig_is_null(rt->open_sig) && ig_sig_get_bool(ctx, rt->open_sig);
    if (rt->open_inited && open == rt->is_open) return;
    rt->open_inited = true;

    if (ig_node_is_alive(ctx, rt->popup)) {
        ig_node_set_display(ctx, rt->popup, open ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    }
    if (ig_node_is_alive(ctx, rt->trigger_btn)) {
        ig_a11y_set_states(ctx, rt->trigger_btn, IG_A11Y_STATE_EXPANDED, open);
    }
    ig_comp_ovl_set_open(ctx, IG_OVL_POPOVER, &rt->ovl_counted, open);

    if (open) {
        rt->prev_focus        = ig_node_is_alive(ctx, rt->trigger_btn) ? rt->trigger_btn : ig_focus_get(ctx);
        rt->skip_restore_once = false;
        rt->is_open           = true;
        int32_t active = !ig_sig_is_null(rt->active_sig) ? ig_sig_get_i32(ctx, rt->active_sig) : 0;
        if (active >= 0 && (uint32_t)active < rt->item_count && ig_node_is_alive(ctx, rt->menu_rows[active])) {
            ig_focus_set(ctx, rt->menu_rows[active]);
        } else if (rt->item_count > 0u && ig_node_is_alive(ctx, rt->menu_rows[0])) {
            ig_focus_set(ctx, rt->menu_rows[0]);
        }
        if (ctx->router_prefetch) {
            for (uint32_t i = 0u; i < rt->item_count; i++) {
                const char *pp = rt->items[i].prefetch_path;
                if (pp && pp[0]) {
                    ctx->router_prefetch(ctx, pp);
                }
            }
        }
    } else if (rt->is_open) {
        rt->is_open = false;
        bool restore = !rt->skip_restore_once;
        rt->skip_restore_once = false;
        if (restore) {
            ig_node_t target = ig_node_is_alive(ctx, rt->trigger_btn) && ig_node_is_effectively_visible(ctx, rt->trigger_btn)
                              ? rt->trigger_btn : IG_NODE_NULL;
            if (!ig_node_is_null(target)) {
                ig_focus_set(ctx, target);
            } else if (ig_comp_node_is_descendant_of(ctx, ig_focus_get(ctx), rt->popup)) {
                ig_focus_clear(ctx);
            }
        } else if (ig_comp_node_is_descendant_of(ctx, ig_focus_get(ctx), rt->popup)) {
            ig_focus_clear(ctx);
        }
    }
}

static void ig_nav_menu_on_trigger_click(ig_ev_t *ev, void *ud) {
    ig_nav_menu_rt_t *rt = (ig_nav_menu_rt_t *)ud;
    if (!rt || ig_sig_is_null(rt->open_sig)) return;
    bool cur = ig_sig_get_bool(ev->ctx, rt->open_sig);
    ig_sig_set_bool(ev->ctx, rt->open_sig, !cur);
}

static void ig_nav_menu_on_trigger_key(ig_ev_t *ev, void *ud) {
    ig_nav_menu_rt_t *rt = (ig_nav_menu_rt_t *)ud;
    if (!rt || ig_sig_is_null(rt->open_sig)) return;
    if (ev->key == IG_KEY_DOWN && !ig_sig_get_bool(ev->ctx, rt->open_sig)) {
        ig_focus_enter_keyboard_mode(ev->ctx);
        ig_sig_set_bool(ev->ctx, rt->open_sig, true);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void ig_nav_menu_on_item_click(ig_ev_t *ev, void *ud) {
    ig_nav_item_ud_t *iu = (ig_nav_item_ud_t *)ud;
    if (!iu || !iu->rt) return;
    ig_nav_menu_rt_t *rt = iu->rt;
    uint32_t idx = iu->index;
    if (idx >= rt->item_count) return;
    ig_node_t host = rt->host;
    ig_ev_fn fn   = rt->items[idx].on_select;
    void     *cbud = rt->items[idx].ud;
    char ppath_buf[256];
    ppath_buf[0] = '\0';
    if (rt->items[idx].prefetch_path && rt->items[idx].prefetch_path[0]) {
        snprintf(ppath_buf, sizeof(ppath_buf), "%s", rt->items[idx].prefetch_path);
    }
    ig_sig_t asig = rt->active_sig;
    ig_sig_t osig = rt->open_sig;
    bool from_menu = iu->from_menu;
    if (from_menu && !ig_sig_is_null(osig)) {
        rt->skip_restore_once = false;
        ig_sig_set_bool(ev->ctx, osig, false);
    }
    if (!ig_sig_is_null(asig) && ig_node_is_alive(ev->ctx, host)) {
        ig_sig_set_i32(ev->ctx, asig, (int32_t)idx);
    }
    if (fn && ig_node_is_alive(ev->ctx, host)) fn(ev, cbud);
    else if (ppath_buf[0] && ev->ctx->router_go) ev->ctx->router_go(ev->ctx, ppath_buf);
}

static void ig_nav_menu_on_item_prefetch(ig_ev_t *ev, void *ud) {
    ig_nav_item_ud_t *iu = (ig_nav_item_ud_t *)ud;
    if (!ev || !ev->ctx || !iu || !iu->rt) return;
    ig_nav_menu_rt_t *rt = iu->rt;
    if (iu->index >= rt->item_count) return;
    const char *pp = rt->items[iu->index].prefetch_path;
    if (pp && pp[0] && ev->ctx->router_prefetch) ev->ctx->router_prefetch(ev->ctx, pp);
}

static void ig_nav_menu_on_item_key(ig_ev_t *ev, void *ud) {
    ig_nav_item_ud_t *iu = (ig_nav_item_ud_t *)ud;
    if (!ev) return;
    bool is_link = (iu && iu->rt && iu->index < iu->rt->item_count &&
                    iu->rt->items[iu->index].prefetch_path &&
                    iu->rt->items[iu->index].prefetch_path[0] != '\0');
    if (ev->key != IG_KEY_ENTER && (is_link || ev->key != IG_KEY_SPACE)) return;
    ev->stop_propagation = true;
    ev->prevent_default  = true;
    ig_nav_menu_on_item_click(ev, ud);
}

static void ig_nav_menu_on_outside(ig_ev_t *ev, void *ud) {
    ig_nav_menu_rt_t *rt = (ig_nav_menu_rt_t *)ud;
    if (!rt || !rt->is_open || ig_sig_is_null(rt->open_sig)) return;
    if (!ig_comp_node_is_descendant_of(ev->ctx, ev->target, rt->popup) &&
        !ig_comp_node_is_descendant_of(ev->ctx, ev->target, rt->trigger_btn)) {
        rt->skip_restore_once = true;
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
    }
}

static void ig_nav_menu_on_win_key(ig_ev_t *ev, void *ud) {
    ig_nav_menu_rt_t *rt = (ig_nav_menu_rt_t *)ud;
    if (!rt || ev->stop_propagation || ev->prevent_default) return;
    if (!rt->is_open || !ig_sig_get_bool(ev->ctx, rt->open_sig)) return;
    if (ig_comp_ovl_higher_open(ev->ctx, IG_OVL_POPOVER)) return;
    if (!ig_node_is_effectively_visible(ev->ctx, rt->popup)) return;

    if (ev->key == IG_KEY_ESCAPE) {
        ig_focus_enter_keyboard_mode(ev->ctx);
        rt->skip_restore_once = false;
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }

    if (ev->key == IG_KEY_DOWN || ev->key == IG_KEY_UP ||
        ev->key == IG_KEY_HOME || ev->key == IG_KEY_END) {
        if (rt->item_count == 0u) return;
        ig_node_t cur = ig_focus_get(ev->ctx);
        int cur_pos = -1;
        for (uint32_t i = 0u; i < rt->item_count; i++) {
            if (ig_node_eq(rt->menu_rows[i], cur)) { cur_pos = (int)i; break; }
        }
        uint32_t nxt = 0u;
        if (ev->key == IG_KEY_HOME)      nxt = 0u;
        else if (ev->key == IG_KEY_END)  nxt = rt->item_count - 1u;
        else if (ev->key == IG_KEY_DOWN) nxt = (cur_pos < 0) ? 0u : (uint32_t)((cur_pos + 1) % (int)rt->item_count);
        else                              nxt = (cur_pos < 0) ? (rt->item_count - 1u)
                                                              : (uint32_t)((cur_pos - 1 + (int)rt->item_count) % (int)rt->item_count);
        ig_focus_enter_keyboard_mode(ev->ctx);
        ig_focus_set(ev->ctx, rt->menu_rows[nxt]);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }

    if (ev->key == IG_KEY_TAB) {
        int dir = (ev->mods & IG_MOD_SHIFT) ? -1 : +1;
        ig_node_t anchor_ref = ig_node_is_alive(ev->ctx, rt->trigger_btn) ? rt->trigger_btn : IG_NODE_NULL;
        rt->skip_restore_once = true;
        rt->is_open           = false;
        ig_node_set_display(ev->ctx, rt->popup, IG_DISPLAY_NONE);
        ig_a11y_set_states(ev->ctx, rt->trigger_btn, IG_A11Y_STATE_EXPANDED, false);
        ig_comp_ovl_set_open(ev->ctx, IG_OVL_POPOVER, &rt->ovl_counted, false);
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
        if (!ig_node_is_null(anchor_ref)) ig_focus_set(ev->ctx, anchor_ref);
        else                               ig_focus_clear(ev->ctx);
        if (dir >= 0) (void)ig_focus_next(ev->ctx, ev->win);
        else          (void)ig_focus_prev(ev->ctx, ev->win);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void ig_nav_menu_build_popup(ig_ctx_t *ctx, ig_nav_menu_rt_t *rt,
                                    ig_node_t proot, ig_node_t wroot,
                                    const char *mlbl, uint32_t item_count) {
    if (ig_node_is_null(proot)) return;
    rt->popup = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, proot, rt->popup);
    {
        ig_layout_in_t pli = ig_layout_in_default();
        pli.display          = IG_DISPLAY_NONE;
        pli.pos              = IG_POS_ANCHORED;
        pli.anchor           = rt->trigger_btn;
        pli.anchor_side      = IG_SIDE_BOTTOM;
        pli.anchor_align     = IG_START;
        pli.anchor_offset_px = 6.0f;
        pli.flip_clamp       = true;
        pli.dir              = IG_DIR_COL;
        pli.pad              = ig_pad_rem(0.40f);
        pli.gap_y            = ig_rem(0.18f);
        pli.min_w            = ig_rem(13.5f);
        pli.max_w            = ig_rem(19.5f);
        pli.max_h            = ig_rem(22.0f);
        pli.scroll_y         = true;
        pli.clip_overflow    = true;
        pli.auto_gutter      = true;
        ig_node_set_layout(ctx, rt->popup, &pli);

        ig_style_t pst = ig_style_default();
        pst.bg_kind          = IG_BG_SOLID;
        pst.bg_tok           = IG_TOK_SURFACE_POPOVER;
        pst.border_w         = 1.0f;
        pst.border_tok       = IG_TOK_BORDER_SUBTLE;
        pst.radius           = ig_radii_all(ctx->tokens.rad_md);
        pst.elev             = IG_ELEV_3;
        pst.inner_rim        = 0.15f;
        pst.backdrop_blur_px = 18.0f;
        pst.z_index          = 590;
        ig_node_set_style(ctx, rt->popup, &pst);

        ig_a11y_set_role(ctx, rt->popup, IG_A11Y_ROLE_MENU);
        ig_a11y_set_label(ctx, rt->popup, mlbl);
    }

    ig_builder_push(ctx, rt->popup);
    for (uint32_t i = 0u; i < item_count; i++) {
        uint32_t udi = item_count + i;
        rt->item_uds[udi].rt        = rt;
        rt->item_uds[udi].index     = i;
        rt->item_uds[udi].from_menu = true;

        const char *lbl = rt->items[i].label ? rt->items[i].label : "";
        const char *pp  = rt->items[i].prefetch_path;
        ig_node_t row = ig_build_box(ctx, &(const ig_box_t){
            .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                        .gap = ig_rem(0.65f), .pad = ig_pad_xy_rem(0.65f, 0.40f),
                        .w = ig_pct(100.0f), .min_h = ig_rem(2.35f), .cursor = IG_CURSOR_POINTER,
            .radius_rem = 0.42f,
            .role   = IG_A11Y_ROLE_MENUITEM,
            .a11y_label = lbl,
        });
        ig_a11y_set_states(ctx, row, IG_A11Y_STATE_FOCUSABLE, true);
        if (pp && pp[0]) {
            if (pp[0] == '/') {
                char hbuf[264];
                snprintf(hbuf, sizeof(hbuf), "#%s", pp);
                ig_a11y_set_href(ctx, row, hbuf);
            } else {
                ig_a11y_set_href(ctx, row, pp);
            }
        }
        ig_builder_push(ctx, row);
        {
            ig_node_t lhs = ig_build_row(ctx, &(const ig_row_t){ .gap = ig_rem(0.50f), .align_y = IG_CENTER });
            ig_builder_push(ctx, lhs);
            if (rt->items[i].icon != IG_ICON_NONE) {
                ig_build_icon(ctx, rt->items[i].icon, &(const ig_icon_spec_t){
                    .size_rem = 1.0f, .fg_tok = IG_TOK_FG_SECONDARY,
                });
            }
            ig_build_text(ctx, lbl, &(const ig_text_t){
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true,
            });
            ig_builder_pop(ctx);

            ig_node_t rhs = ig_build_row(ctx, &(const ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_CENTER });
            ig_builder_push(ctx, rhs);
            if (rt->items[i].shortcut && rt->items[i].shortcut[0]) {
                ig_build_text(ctx, rt->items[i].shortcut, &(const ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                    .monospace = true, .non_selectable = true,
                });
            }
            rt->menu_checks[i] = ig_build_icon(ctx, IG_ICON_CHECK, &(const ig_icon_spec_t){
                .size_rem = 0.95f, .fg_tok = IG_TOK_ACCENT_FG,
            });
            ig_builder_pop(ctx);
        }
        ig_builder_pop(ctx);

        ig_node_on(ctx, row, IG_EV_CLICK, false, ig_nav_menu_on_item_click, &rt->item_uds[udi]);
        if (rt->items[i].prefetch_path && rt->items[i].prefetch_path[0]) {
            ig_node_on(ctx, row, IG_EV_POINTER_ENTER, false, ig_nav_menu_on_item_prefetch, &rt->item_uds[udi]);
            ig_node_on(ctx, row, IG_EV_FOCUS,         false, ig_nav_menu_on_item_prefetch, &rt->item_uds[udi]);
        }
        rt->menu_rows[i] = row;
    }
    ig_builder_pop(ctx);

    rt->down_lid = ig_node_on(ctx, wroot, IG_EV_POINTER_DOWN, true, ig_nav_menu_on_outside, rt);
    rt->key_lid  = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN,     true, ig_nav_menu_on_win_key, rt);
}

ig_node_t ig_build_nav_menu(ig_ctx_t *ctx, const ig_nav_menu_spec_t *spec) {
    ig_node_t host = ig_build_row(ctx, &(const ig_row_t){ .align_y = IG_CENTER, .gap = ig_rem(0.14f) });
    if (!spec || !spec->items || spec->item_count == 0u || ig_node_is_null(host)) return host;

    ig_node_t wroot = ig_comp_find_win_root(ctx, host);
    ig_node_t proot = ig_comp_find_portal_root(ctx, host);
    if (ig_node_is_null(proot)) proot = wroot;
    ig_win_t  win   = ig_comp_find_win_handle(ctx, host);
    const char *mlbl = (spec->menu_label && spec->menu_label[0]) ? spec->menu_label : "Navigation menu";
    ig_a11y_set_role(ctx, host, IG_A11Y_ROLE_NAVIGATION);
    ig_a11y_set_label(ctx, host, "Primary");

    ig_nav_menu_rt_t *rt = (ig_nav_menu_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_nav_menu_rt_t));
    if (!rt) return host;
    rt->ctx              = ctx;
    rt->alloc            = ctx->alloc;
    rt->win              = win;
    rt->win_root         = wroot;
    rt->host             = host;
    rt->item_count       = spec->item_count;
    rt->active_sig       = spec->active_sig;
    rt->open_sig         = ig_sig_bool(ctx, false);
    rt->collapse_below   = (spec->collapse_rem <= 0.0f && spec->collapse_below == IG_BP_XS)
                         ? IG_BP_XL : spec->collapse_below;
    rt->collapse_rem     = spec->collapse_rem;
    rt->show_active_pill = spec->show_active_pill;
    rt->last_active      = -2;

    rt->items           = (ig_nav_item_t *)ig_mem_calloc(&ctx->alloc, spec->item_count, sizeof(ig_nav_item_t));
    rt->owned_labels    = (char **)ig_mem_calloc(&ctx->alloc, spec->item_count, sizeof(char *));
    rt->owned_shortcuts = (char **)ig_mem_calloc(&ctx->alloc, spec->item_count, sizeof(char *));
    rt->owned_prefetch  = (char **)ig_mem_calloc(&ctx->alloc, spec->item_count, sizeof(char *));
    rt->inline_btns     = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->item_count, sizeof(ig_node_t));
    rt->inline_lbls     = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->item_count, sizeof(ig_node_t));
    rt->inline_bars     = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->item_count, sizeof(ig_node_t));
    rt->menu_rows       = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->item_count, sizeof(ig_node_t));
    rt->menu_checks     = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->item_count, sizeof(ig_node_t));
    rt->item_uds        = (ig_nav_item_ud_t *)ig_mem_calloc(&ctx->alloc, (size_t)spec->item_count * 2u, sizeof(ig_nav_item_ud_t));
    if (!rt->items || !rt->owned_labels || !rt->owned_shortcuts || !rt->owned_prefetch || !rt->inline_btns ||
        !rt->inline_lbls || !rt->inline_bars || !rt->menu_rows || !rt->menu_checks || !rt->item_uds) {
        ig_nav_menu_cleanup(rt);
        return host;
    }
    memcpy(rt->items, spec->items, (size_t)spec->item_count * sizeof(ig_nav_item_t));
    for (uint32_t i = 0u; i < spec->item_count; i++) {
        if (spec->items[i].label) {
            rt->owned_labels[i] = ig_strdup_alloc(&ctx->alloc, spec->items[i].label);
            rt->items[i].label  = rt->owned_labels[i];
        }
        if (spec->items[i].shortcut) {
            rt->owned_shortcuts[i] = ig_strdup_alloc(&ctx->alloc, spec->items[i].shortcut);
            rt->items[i].shortcut  = rt->owned_shortcuts[i];
        }
        if (spec->items[i].prefetch_path) {
            rt->owned_prefetch[i]      = ig_strdup_alloc(&ctx->alloc, spec->items[i].prefetch_path);
            rt->items[i].prefetch_path = rt->owned_prefetch[i];
        }
    }

    ig_builder_push(ctx, host);

    /* 1. Wide single-row inline navigation buttons (quiet borderless rounded tonal pill) */
    rt->inline_row = ig_build_row(ctx, &(const ig_row_t){ .gap = ig_rem(0.22f), .align_y = IG_CENTER });
    ig_builder_push(ctx, rt->inline_row);
    for (uint32_t i = 0u; i < spec->item_count; i++) {
        rt->item_uds[i].rt        = rt;
        rt->item_uds[i].index     = i;
        rt->item_uds[i].from_menu = false;
        const char *lbl = rt->items[i].label ? rt->items[i].label : "";
        const char *pp  = rt->items[i].prefetch_path;
        bool is_route_link = (pp && pp[0]);
        ig_node_t nb = ig_build_box(ctx, &(const ig_box_t){
            .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .pad = ig_pad_xy_rem(0.62f, 0.34f),
                        .min_h = ig_rem(2.15f), .no_shrink = true, .cursor = IG_CURSOR_POINTER,
            .bg_tok = IG_TOK_NONE, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 9.0f,
            .role   = is_route_link ? IG_A11Y_ROLE_LINK : IG_A11Y_ROLE_BUTTON,
            .a11y_label = lbl,
        });
        ig_a11y_set_states(ctx, nb, IG_A11Y_STATE_FOCUSABLE, true);
        if (is_route_link) {
            if (pp[0] == '/') {
                char hbuf[264];
                snprintf(hbuf, sizeof(hbuf), "#%s", pp);
                ig_a11y_set_href(ctx, nb, hbuf);
            } else {
                ig_a11y_set_href(ctx, nb, pp);
            }
        }
        ig_builder_push(ctx, nb);
        rt->inline_lbls[i] = ig_build_text(ctx, lbl, &(const ig_text_t){
            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY,
            .non_selectable = true, .no_shrink = true,
        });
        rt->inline_bars[i] = IG_NODE_NULL;
        ig_builder_pop(ctx);
        ig_node_on(ctx, nb, IG_EV_CLICK,    false, ig_nav_menu_on_item_click, &rt->item_uds[i]);
        ig_node_on(ctx, nb, IG_EV_KEY_DOWN, false, ig_nav_menu_on_item_key,   &rt->item_uds[i]);
        if (rt->items[i].prefetch_path && rt->items[i].prefetch_path[0]) {
            ig_node_on(ctx, nb, IG_EV_POINTER_ENTER, false, ig_nav_menu_on_item_prefetch, &rt->item_uds[i]);
            ig_node_on(ctx, nb, IG_EV_FOCUS,         false, ig_nav_menu_on_item_prefetch, &rt->item_uds[i]);
        }
        rt->inline_btns[i] = nb;
    }
    ig_builder_pop(ctx);

    /* 2. Collapsed Hamburger trigger button (>= 36x32px target, borderless tonal, optional active route pill on SM+) */
    rt->trigger_btn = ig_build_button(ctx, &(const ig_btn_t){
        .icon       = IG_ICON_MENU,
        .a11y_label = mlbl,
        .variant    = IG_BTN_SURFACE,
        .on_click   = ig_nav_menu_on_trigger_click,
        .ud         = rt,
    });
    {
        ig_layout_in_t tli = *ig_node_get_layout(ctx, rt->trigger_btn);
        tli.display     = IG_DISPLAY_NONE;
        tli.pad         = ig_pad_xy_rem(0.55f, 0.34f);
        tli.gap_x       = ig_rem(0.40f);
        tli.min_w       = ig_rem(2.40f);
        tli.min_h       = ig_rem(2.25f);
        tli.flex_shrink = 0.0f;
        ig_node_set_layout(ctx, rt->trigger_btn, &tli);
        ig_style_t tst = *ig_node_get_style(ctx, rt->trigger_btn);
        tst.border_w   = 0.0f;
        tst.border_tok = IG_TOK_NONE;
        ig_node_set_style(ctx, rt->trigger_btn, &tst);
    }
    if (rt->show_active_pill) {
        ig_builder_push(ctx, rt->trigger_btn);
        rt->active_pill_txt = ig_build_text(ctx, "Menu", &(const ig_text_t){
            .role           = IG_TYPE_BODY,
            .fg_tok         = IG_TOK_FG_PRIMARY,
            .non_selectable = true,
            .overflow       = IG_TEXT_ELLIPSIS,
            .show_from_bp   = IG_FROM_BP(IG_BP_SM),
        });
        {
            uint32_t pidx = 0u;
            if (ig_node_resolve(ctx, rt->active_pill_txt, &pidx)) {
                ig_layout_ext_t *plx = ig_node_layout_ext_ensure(ctx, pidx);
                if (plx) {
                    plx->max_w = ig_rem(8.5f);
                    plx->min_w = ig_px(0.0f);
                }
            }
        }
        ig_build_icon(ctx, IG_ICON_CHEVRON_DOWN, &(const ig_icon_spec_t){
            .size_rem     = 0.85f,
            .fg_tok       = IG_TOK_FG_SECONDARY,
            .show_from_bp = IG_FROM_BP(IG_BP_SM),
        });
        ig_builder_pop(ctx);
    }
    ig_node_on(ctx, rt->trigger_btn, IG_EV_KEY_DOWN, false, ig_nav_menu_on_trigger_key, rt);

    ig_builder_pop(ctx);

    /* 3. Frosted dropdown navigation menu anchored cleanly below trigger_btn */
    ig_nav_menu_build_popup(ctx, rt, proot, wroot, mlbl, spec->item_count);

    ig_on_cleanup(ctx, ig_nav_menu_cleanup, rt);
    ig_effect_create(ctx, ig_nav_menu_sync_mode,   rt);
    ig_effect_create(ctx, ig_nav_menu_sync_active, rt);
    ig_effect_create(ctx, ig_nav_menu_sync_open,   rt);

    ctx->build_last = host;
    return host;
}

ig_node_t ig_w_nav_menu(ig_ctx_t *ctx, ig_node_t parent, const ig_nav_menu_spec_t *spec) {
    if (!ctx || ig_node_is_null(parent)) return IG_NODE_NULL;
    ig_builder_push(ctx, parent);
    ig_node_t n = ig_build_nav_menu(ctx, spec);
    ig_builder_pop(ctx);
    return n;
}

