#include "ig_w4_internal.h"

/* ==================== 5. IG_MENU_BAR ==================== */

typedef struct w4_mb_rt w4_mb_rt_t;

typedef struct {
    char       *label;
    char       *shortcut;
    ig_icon_t   icon;
    bool        separator;
    bool        disabled;
    bool        checkable;
    bool        checked;
    ig_sig_t    checked_sig;
    ig_node_t   node;
    ig_node_t   lbl_node;
    ig_node_t   check_node;
    void      (*on_select)(ig_ctx_t *ctx, void *ud);
    void      (*on_toggle)(ig_ctx_t *ctx, bool checked, void *ud);
    void       *ud;
} w4_mb_item_t;

typedef struct {
    char         *label;
    ig_node_t     trigger;
    ig_node_t     popup;
    w4_mb_item_t *items;
    uint32_t      item_count;
} w4_mb_menu_t;

typedef struct {
    ig_alloc_t  alloc;
    w4_mb_rt_t *rt;
    uint32_t    menu_idx;
    uint32_t    item_idx;
} w4_mb_ud_t;

struct w4_mb_rt {
    ig_alloc_t    alloc;
    ig_ctx_t     *ctx;
    ig_node_t     bar;
    ig_node_t     win_root;
    w4_mb_menu_t *menus;
    uint32_t      menu_count;
    int32_t       open_menu; /* -1 = none */
    int32_t       hi_item;   /* -1 = none */
    uint32_t      outside_lid;
    uint32_t      key_cap_lid;
    bool          ovl_counted;
};

static void w4_mb_ud_free(void *ud) {
    w4_mb_ud_t *u = (w4_mb_ud_t *)ud;
    if (!u) return;
    ig_alloc_t a = u->alloc;
    ig_mem_free(&a, u);
}

static void w4_mb_cleanup(void *ud) {
    w4_mb_rt_t *rt = (w4_mb_rt_t *)ud;
    if (!rt) return;
    if (rt->ctx) {
        w4_ovl_set(rt->ctx, IG_OVL_MENU, &rt->ovl_counted, false);
        if (rt->outside_lid && ig_node_is_alive(rt->ctx, rt->win_root)) {
            ig_node_off(rt->ctx, rt->win_root, rt->outside_lid);
        }
        if (rt->key_cap_lid && ig_node_is_alive(rt->ctx, rt->win_root)) {
            ig_node_off(rt->ctx, rt->win_root, rt->key_cap_lid);
        }
    }
    ig_alloc_t a = rt->alloc;
    for (uint32_t m = 0u; m < rt->menu_count; m++) {
        if (rt->ctx && ig_node_is_alive(rt->ctx, rt->menus[m].popup)) {
            ig_node_destroy(rt->ctx, rt->menus[m].popup);
        }
        ig_mem_free(&a, rt->menus[m].label);
        for (uint32_t i = 0u; i < rt->menus[m].item_count; i++) {
            ig_mem_free(&a, rt->menus[m].items[i].label);
            ig_mem_free(&a, rt->menus[m].items[i].shortcut);
        }
        ig_mem_free(&a, rt->menus[m].items);
    }
    ig_mem_free(&a, rt->menus);
    ig_mem_free(&a, rt);
}

static int32_t w4_mb_step_item(const w4_mb_menu_t *mn, int32_t cur, int32_t dir) {
    if (!mn || mn->item_count == 0u) return -1;
    int32_t n = (int32_t)mn->item_count;
    int32_t start = (cur >= 0 && cur < n) ? cur : (dir > 0 ? -1 : 0);
    for (int32_t k = 1; k <= n; k++) {
        int32_t cand = (start + dir * k) % n;
        if (cand < 0) cand += n;
        if (!mn->items[cand].separator && !mn->items[cand].disabled) return cand;
    }
    return -1;
}

static void w4_mb_sync(ig_ctx_t *ctx, w4_mb_rt_t *rt) {
    if (!rt) return;
    bool any_open = (rt->open_menu >= 0 && (uint32_t)rt->open_menu < rt->menu_count);
    w4_ovl_set(ctx, IG_OVL_MENU, &rt->ovl_counted, any_open);

    for (uint32_t m = 0u; m < rt->menu_count; m++) {
        bool active = ((int32_t)m == rt->open_menu);
        w4_mb_menu_t *mn = &rt->menus[m];
        if (ig_node_is_alive(ctx, mn->trigger)) {
            ig_style_t tst = *ig_node_get_style(ctx, mn->trigger);
            tst.bg_kind    = active ? IG_BG_SOLID : IG_BG_NONE;
            tst.bg_tok     = active ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE;
            tst.border_w   = active ? 1.0f : 0.0f;
            tst.border_tok = active ? IG_TOK_BORDER_SUBTLE : IG_TOK_NONE;
            tst.inner_rim  = active ? 0.14f : 0.0f;
            ig_node_set_style(ctx, mn->trigger, &tst);
            ig_a11y_set_states(ctx, mn->trigger, IG_A11Y_STATE_EXPANDED, active);
        }
        if (ig_node_is_alive(ctx, mn->popup)) {
            ig_node_set_display(ctx, mn->popup, active ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        }
        if (active) {
            for (uint32_t i = 0u; i < mn->item_count; i++) {
                w4_mb_item_t *it = &mn->items[i];
                if (it->separator || !ig_node_is_alive(ctx, it->node)) continue;
                bool hi = ((int32_t)i == rt->hi_item) && !it->disabled;
                ig_style_t ist = *ig_node_get_style(ctx, it->node);
                ist.bg_kind    = hi ? IG_BG_SOLID : IG_BG_NONE;
                ist.bg_tok     = hi ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE;
                ist.border_w   = hi ? 1.0f : 0.0f;
                ist.border_tok = hi ? IG_TOK_BORDER_SUBTLE : IG_TOK_NONE;
                ist.inner_rim  = hi ? 0.14f : 0.0f;
                ig_node_set_style(ctx, it->node, &ist);
                if (ig_node_is_alive(ctx, it->lbl_node)) {
                    ig_node_set_text_style(ctx, it->lbl_node, IG_TYPE_BODY,
                                           hi ? IG_TOK_ACCENT_FG : IG_TOK_FG_PRIMARY,
                                           ig_rgba(0, 0, 0, 0), false);
                }
                if (it->checkable) {
                    bool ck = !ig_sig_is_null(it->checked_sig) ? ig_sig_get_bool(ctx, it->checked_sig) : it->checked;
                    if (ig_node_is_alive(ctx, it->check_node)) {
                        ig_node_set_opacity(ctx, it->check_node, ck ? 1.0f : 0.0f);
                    }
                    ig_a11y_set_states(ctx, it->node, IG_A11Y_STATE_CHECKED, ck);
                }
            }
        }
    }
}

static void w4_mb_activate_item(ig_ctx_t *ctx, w4_mb_rt_t *rt, uint32_t mi, uint32_t ii) {
    if (mi >= rt->menu_count) return;
    w4_mb_menu_t *mn = &rt->menus[mi];
    if (ii >= mn->item_count) return;
    w4_mb_item_t *it = &mn->items[ii];
    if (it->separator || it->disabled) return;

    ig_node_t trig = mn->trigger;
    void (*on_sel)(ig_ctx_t *, void *) = it->on_select;
    void (*on_tog)(ig_ctx_t *, bool, void *) = it->on_toggle;
    void *cud = it->ud;
    bool next_ck = false;
    bool was_checkable = it->checkable;
    ig_sig_t cksig = it->checked_sig;
    if (was_checkable) {
        bool cur_ck = !ig_sig_is_null(cksig) ? ig_sig_get_bool(ctx, cksig) : it->checked;
        next_ck = !cur_ck;
        it->checked = next_ck;
    }
    rt->open_menu = -1;
    rt->hi_item   = -1;
    w4_mb_sync(ctx, rt);
    if (was_checkable && !ig_sig_is_null(cksig)) ig_sig_set_bool(ctx, cksig, next_ck);
    if (ig_node_is_alive(ctx, trig)) ig_focus_set(ctx, trig);
    if (was_checkable && on_tog && ig_node_is_alive(ctx, trig)) on_tog(ctx, next_ck, cud);
    if (on_sel && ig_node_is_alive(ctx, trig)) on_sel(ctx, cud);
}

static void w4_mb_trig_click(ig_ev_t *ev, void *ud) {
    w4_mb_ud_t *u = (w4_mb_ud_t *)ud;
    if (!u || !u->rt) return;
    w4_mb_rt_t *rt = u->rt;
    if (rt->open_menu == (int32_t)u->menu_idx) {
        rt->open_menu = -1;
        rt->hi_item   = -1;
    } else {
        rt->open_menu = (int32_t)u->menu_idx;
        rt->hi_item   = w4_mb_step_item(&rt->menus[u->menu_idx], -1, +1);
    }
    ig_focus_set(ev->ctx, rt->menus[u->menu_idx].trigger);
    w4_mb_sync(ev->ctx, rt);
    ev->stop_propagation = true;
}

static void w4_mb_trig_enter(ig_ev_t *ev, void *ud) {
    w4_mb_ud_t *u = (w4_mb_ud_t *)ud;
    if (!u || !u->rt) return;
    w4_mb_rt_t *rt = u->rt;
    if (rt->open_menu >= 0 && rt->open_menu != (int32_t)u->menu_idx) {
        rt->open_menu = (int32_t)u->menu_idx;
        rt->hi_item   = w4_mb_step_item(&rt->menus[u->menu_idx], -1, +1);
        ig_focus_set(ev->ctx, rt->menus[u->menu_idx].trigger);
        w4_mb_sync(ev->ctx, rt);
    }
}

static void w4_mb_item_enter(ig_ev_t *ev, void *ud) {
    w4_mb_ud_t *u = (w4_mb_ud_t *)ud;
    if (!u || !u->rt) return;
    if (u->rt->open_menu == (int32_t)u->menu_idx && u->rt->hi_item != (int32_t)u->item_idx) {
        u->rt->hi_item = (int32_t)u->item_idx;
        w4_mb_sync(ev->ctx, u->rt);
    }
}

static void w4_mb_item_click(ig_ev_t *ev, void *ud) {
    w4_mb_ud_t *u = (w4_mb_ud_t *)ud;
    if (!u || !u->rt) return;
    w4_mb_activate_item(ev->ctx, u->rt, u->menu_idx, u->item_idx);
    ev->stop_propagation = true;
}

static void w4_mb_trig_key(ig_ev_t *ev, void *ud) {
    w4_mb_ud_t *u = (w4_mb_ud_t *)ud;
    if (!u || !u->rt || u->rt->menu_count == 0u) return;
    w4_mb_rt_t *rt = u->rt;
    bool open = (rt->open_menu >= 0);

    if (ev->key == IG_KEY_LEFT || ev->key == IG_KEY_RIGHT) {
        int32_t cur = open ? rt->open_menu : (int32_t)u->menu_idx;
        int32_t d   = (ev->key == IG_KEY_RIGHT) ? 1 : -1;
        int32_t nxt = (cur + d + (int32_t)rt->menu_count) % (int32_t)rt->menu_count;
        ig_focus_set(ev->ctx, rt->menus[nxt].trigger);
        if (open) {
            rt->open_menu = nxt;
            rt->hi_item   = w4_mb_step_item(&rt->menus[nxt], -1, +1);
            w4_mb_sync(ev->ctx, rt);
        }
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_DOWN || ev->key == IG_KEY_UP) {
        if (!open) {
            rt->open_menu = (int32_t)u->menu_idx;
            rt->hi_item   = w4_mb_step_item(&rt->menus[u->menu_idx], -1, ev->key == IG_KEY_DOWN ? +1 : -1);
        } else {
            rt->hi_item = w4_mb_step_item(&rt->menus[rt->open_menu], rt->hi_item,
                                          ev->key == IG_KEY_DOWN ? +1 : -1);
        }
        w4_mb_sync(ev->ctx, rt);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        if (!open) {
            rt->open_menu = (int32_t)u->menu_idx;
            rt->hi_item   = w4_mb_step_item(&rt->menus[u->menu_idx], -1, +1);
            w4_mb_sync(ev->ctx, rt);
        } else if (rt->hi_item >= 0) {
            w4_mb_activate_item(ev->ctx, rt, (uint32_t)rt->open_menu, (uint32_t)rt->hi_item);
        }
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_ESCAPE && open) {
        int32_t prev = rt->open_menu;
        rt->open_menu = -1;
        rt->hi_item   = -1;
        w4_mb_sync(ev->ctx, rt);
        if (prev >= 0 && (uint32_t)prev < rt->menu_count) {
            ig_focus_set(ev->ctx, rt->menus[prev].trigger);
        }
        ev->prevent_default = true;
        ev->stop_propagation = true;
    }
}

static void w4_mb_key_cap(ig_ev_t *ev, void *ud) {
    w4_mb_rt_t *rt = (w4_mb_rt_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    if (rt->open_menu < 0) return;
    if (w4_ovl_higher_open(ev->ctx, IG_OVL_MENU)) return;
    if (ev->key == IG_KEY_ESCAPE) {
        int32_t prev = rt->open_menu;
        rt->open_menu = -1;
        rt->hi_item   = -1;
        w4_mb_sync(ev->ctx, rt);
        ig_focus_enter_keyboard_mode(ev->ctx);
        if (prev >= 0 && (uint32_t)prev < rt->menu_count &&
            ig_node_is_alive(ev->ctx, rt->menus[prev].trigger)) {
            ig_focus_set(ev->ctx, rt->menus[prev].trigger);
        }
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    } else if (ev->key == IG_KEY_TAB) {
        rt->open_menu = -1;
        rt->hi_item   = -1;
        w4_mb_sync(ev->ctx, rt);
    }
}

static void w4_mb_outside_down(ig_ev_t *ev, void *ud) {
    w4_mb_rt_t *rt = (w4_mb_rt_t *)ud;
    if (rt->open_menu < 0) return;
    if (w4_node_is_desc(ev->ctx, ev->target, rt->bar)) return;
    if ((uint32_t)rt->open_menu < rt->menu_count &&
        w4_node_is_desc(ev->ctx, ev->target, rt->menus[rt->open_menu].popup)) {
        return;
    }
    rt->open_menu = -1;
    rt->hi_item   = -1;
    w4_mb_sync(ev->ctx, rt);
}

ig_node_t ig_build_menu_bar(ig_ctx_t *ctx, const ig_menubar_t *spec) {
    ig_node_t bar = ig_build_box(ctx, &(const ig_box_t){
                    .dir = IG_DIR_ROW, .align_y = IG_CENTER, .wrap = true,
            .gap = ig_rem(0.15f), .pad = ig_pad_xy_rem(0.35f, 0.20f),
            .w = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
                    .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.40f,
            .elev = IG_ELEV_1, .inner_rim = 0.12f,
        .role       = IG_A11Y_ROLE_TOOLBAR,
        .a11y_label = (spec && spec->a11y_label && spec->a11y_label[0])
                    ? spec->a11y_label : "Application menu bar",
    });
    if (!spec || !spec->menus || spec->menu_count == 0u || ig_node_is_null(bar)) return bar;

    ig_node_t wroot = w4_find_win_root(ctx, bar);
    if (ig_node_is_null(wroot)) wroot = bar;
    ig_node_t proot = w4_find_portal_root(ctx, bar);
    if (ig_node_is_null(proot)) proot = wroot;

    w4_mb_rt_t *rt = (w4_mb_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_mb_rt_t));
    if (!rt) return bar;
    rt->alloc      = ctx->alloc;
    rt->ctx        = ctx;
    rt->bar        = bar;
    rt->win_root   = wroot;
    rt->menu_count = spec->menu_count;
    rt->open_menu  = -1;
    rt->hi_item    = -1;
    rt->menus      = (w4_mb_menu_t *)ig_mem_calloc(&ctx->alloc, spec->menu_count, sizeof(w4_mb_menu_t));

    ig_builder_push(ctx, bar);
    for (uint32_t m = 0u; m < spec->menu_count; m++) {
        const ig_menubar_menu_t *ms = &spec->menus[m];
        w4_mb_menu_t *mn = &rt->menus[m];
        const char *mlbl = (ms->label && ms->label[0]) ? ms->label : "Menu";
        mn->label = ig_strdup_alloc(&ctx->alloc, mlbl);

        mn->trigger = ig_build_box(ctx, &(const ig_box_t){
                            .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                .pad = ig_pad_xy_rem(0.60f, 0.30f),
                .min_w = ig_rem(2.15f), .min_h = ig_rem(2.15f), .no_shrink = true,
                .cursor = IG_CURSOR_POINTER,
            .radius_rem = 0.32f,
            .role       = IG_A11Y_ROLE_MENUITEM,
            .a11y_label = mlbl,
        });
        ig_a11y_set_states(ctx, mn->trigger, IG_A11Y_STATE_FOCUSABLE, true);
        ig_builder_push(ctx, mn->trigger);
        ig_build_text(ctx, mlbl, &(const ig_text_t){
            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true,
        });
        ig_builder_pop(ctx);

        w4_mb_ud_t *tu = (w4_mb_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_mb_ud_t));
        if (tu) {
            tu->alloc    = ctx->alloc;
            tu->rt       = rt;
            tu->menu_idx = m;
            ig_on_cleanup(ctx, w4_mb_ud_free, tu);
            ig_node_on(ctx, mn->trigger, IG_EV_CLICK,         false, w4_mb_trig_click, tu);
            ig_node_on(ctx, mn->trigger, IG_EV_POINTER_ENTER, false, w4_mb_trig_enter, tu);
            ig_node_on(ctx, mn->trigger, IG_EV_KEY_DOWN,      false, w4_mb_trig_key,   tu);
        }

        /* Portal-root-contained anchored dropdown for this top-level menu */
        mn->popup = ig_node_create(ctx, IG_NODE_BOX);
        ig_node_append(ctx, proot, mn->popup);
        {
            size_t max_chars = 10u;
            for (uint32_t i = 0u; i < ms->item_count && ms->items; i++) {
                if (ms->items[i].separator) continue;
                size_t ll = ms->items[i].label ? strlen(ms->items[i].label) : 6u;
                size_t sl = ms->items[i].shortcut ? strlen(ms->items[i].shortcut) + 2u : 0u;
                if (ll + sl > max_chars) max_chars = ll + sl;
            }
            float pop_w_rem = ig_clampf(5.5f + (float)max_chars * 0.52f, 13.5f, 18.5f);

            ig_layout_in_t li = ig_layout_in_default();
            li.display          = IG_DISPLAY_NONE;
            li.pos              = IG_POS_ANCHORED;
            li.anchor           = mn->trigger;
            li.anchor_side      = IG_SIDE_BOTTOM;
            li.anchor_offset_px = 4.0f;
            li.flip_clamp       = true;
            li.dir              = IG_DIR_COL;
            li.pad              = ig_pad_rem(0.35f);
            li.gap_y            = ig_rem(0.12f);
            li.width            = ig_rem(pop_w_rem);
            li.min_w            = ig_rem(12.0f);
            li.max_w            = ig_pct(90.0f);
            ig_node_set_layout(ctx, mn->popup, &li);

            ig_style_t st = ig_style_default();
            st.bg_kind          = IG_BG_SOLID;
            st.bg_tok           = IG_TOK_SURFACE_POPOVER;
            st.border_w         = 1.0f;
            st.border_tok       = IG_TOK_BORDER_SUBTLE;
            st.radius           = ig_radii_all(ctx->tokens.rad_md);
            st.elev             = IG_ELEV_3;
            st.inner_rim        = 0.15f;
            st.backdrop_blur_px = 18.0f;
            st.z_index          = 570;
            ig_node_set_style(ctx, mn->popup, &st);
            ig_a11y_set_role(ctx, mn->popup, IG_A11Y_ROLE_MENU);
            ig_a11y_set_label(ctx, mn->popup, mlbl);
        }

        mn->item_count = ms->item_count;
        if (ms->item_count > 0u && ms->items) {
            mn->items = (w4_mb_item_t *)ig_mem_calloc(&ctx->alloc, ms->item_count, sizeof(w4_mb_item_t));
            ig_builder_push(ctx, mn->popup);
            for (uint32_t i = 0u; i < ms->item_count; i++) {
                const ig_menubar_item_t *is = &ms->items[i];
                w4_mb_item_t *it = &mn->items[i];
                it->separator   = is->separator;
                it->disabled    = is->disabled;
                it->checkable   = is->checkable;
                it->checked     = is->checked;
                it->checked_sig = is->checked_sig;
                it->icon        = is->icon;
                it->on_select   = is->on_select;
                it->on_toggle   = is->on_toggle;
                it->ud          = is->ud;

                if (is->separator) {
                    it->node = ig_build_box(ctx, &(const ig_box_t){
                        .w = ig_pct(100.0f), .h = ig_px(1.0f),
                                    .margin = ig_pad_xy_rem(0.0f, 0.20f),
                        .bg_tok = IG_TOK_BORDER_SUBTLE, .opacity = 0.70f,
                        .role   = IG_A11Y_ROLE_SEPARATOR,
                    });
                    continue;
                }

                const char *ilbl = (is->label && is->label[0]) ? is->label : "Action";
                it->label    = ig_strdup_alloc(&ctx->alloc, ilbl);
                it->shortcut = is->shortcut ? ig_strdup_alloc(&ctx->alloc, is->shortcut) : NULL;

                it->node = ig_build_box(ctx, &(const ig_box_t){
                                            .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                        .gap = ig_rem(0.65f), .pad = ig_pad_xy_rem(0.55f, 0.30f),
                        .w = ig_pct(100.0f), .min_h = ig_rem(2.15f), .no_shrink = true,
                        .cursor = is->disabled ? IG_CURSOR_NOT_ALLOWED : IG_CURSOR_POINTER,
                                            .radius_rem = 0.35f,
                        .opacity    = is->disabled ? 0.45f : 1.0f,
                    .role       = IG_A11Y_ROLE_MENUITEM,
                    .a11y_label = ilbl,
                });
                if (is->disabled) ig_a11y_set_states(ctx, it->node, IG_A11Y_STATE_DISABLED, true);

                ig_builder_push(ctx, it->node);
                ig_node_t left = ig_build_row(ctx, &(const ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_CENTER });
                ig_builder_push(ctx, left);
                if (is->checkable) {
                    bool ck = !ig_sig_is_null(is->checked_sig) ? ig_sig_get_bool(ctx, is->checked_sig) : is->checked;
                    it->check_node = ig_build_icon(ctx, IG_ICON_CHECK, &(const ig_icon_spec_t){
                        .size_rem = 0.85f, .fg_tok = IG_TOK_ACCENT_FG,
                    });
                    ig_node_set_opacity(ctx, it->check_node, ck ? 1.0f : 0.0f);
                } else if (is->icon != IG_ICON_NONE) {
                    ig_build_icon(ctx, is->icon, &(const ig_icon_spec_t){
                        .size_rem = 0.90f, .fg_tok = IG_TOK_FG_SECONDARY,
                    });
                }
                it->lbl_node = ig_build_text(ctx, ilbl, &(const ig_text_t){
                    .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true,
                });
                ig_builder_pop(ctx);
                if (it->shortcut && it->shortcut[0]) {
                    ig_build_text(ctx, it->shortcut, &(const ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                        .monospace = true, .non_selectable = true,
                    });
                }
                ig_builder_pop(ctx);

                w4_mb_ud_t *iu = (w4_mb_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_mb_ud_t));
                if (iu) {
                    iu->alloc    = ctx->alloc;
                    iu->rt       = rt;
                    iu->menu_idx = m;
                    iu->item_idx = i;
                    ig_on_cleanup(ctx, w4_mb_ud_free, iu);
                    ig_node_on(ctx, it->node, IG_EV_POINTER_ENTER, false, w4_mb_item_enter, iu);
                    ig_node_on(ctx, it->node, IG_EV_CLICK,         false, w4_mb_item_click, iu);
                }
            }
            ig_builder_pop(ctx);
        }
    }
    ig_builder_pop(ctx);

    rt->outside_lid = ig_node_on(ctx, wroot, IG_EV_POINTER_DOWN, true, w4_mb_outside_down, rt);
    rt->key_cap_lid = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN,     true, w4_mb_key_cap,      rt);
    ig_on_cleanup(ctx, w4_mb_cleanup, rt);

    ctx->build_last = bar;
    return bar;
}
