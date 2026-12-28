#include "ig_comp_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== 22. Focus-Trapped Frosted Modal & 23. Side Drawer ==================== */

typedef struct {
    ig_alloc_t alloc;
    ig_ctx_t  *ctx;
    ig_node_t  scrim;
    ig_node_t  dialog;
    ig_node_t  win_root;
    uint32_t    key_lid;
    ig_sig_t   open;
    bool        trapped;
    bool        dismiss_scrim;
    bool        is_drawer;
    bool        from_left;
    bool        has_synced;
    bool        ovl_counted;
    bool        escape_closing;
} ig_modal_rt_t;

static void ig_modal_cleanup(void *ud) {
    ig_modal_rt_t *rt = (ig_modal_rt_t *)ud;
    if (!rt) return;
    ig_comp_ovl_set_open(rt->ctx, rt->is_drawer ? IG_OVL_DRAWER : IG_OVL_MODAL, &rt->ovl_counted, false);
    if (rt->trapped) { ig_focus_trap_pop_node(rt->ctx, rt->dialog, true); rt->trapped = false; }
    if (rt->key_lid && ig_node_is_alive(rt->ctx, rt->win_root)) {
        ig_node_off(rt->ctx, rt->win_root, rt->key_lid);
    }
    if (ig_node_is_alive(rt->ctx, rt->scrim)) ig_node_destroy(rt->ctx, rt->scrim);
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt);
}

static void ovl_anim_enter(ig_ctx_t *ctx, ig_node_t node, float tx, float ty, float sc) {
    if (!ctx || !ig_node_is_alive(ctx, node)) return;
    ig_anim_cancel_for_node(ctx, node);
    ig_node_set_opacity(ctx, node, 0.02f);
    (void)ig_transition_node(ctx, node, IG_ANIM_PROP_OPACITY, 1.0f, 0.14f, IG_EASE_OUT_CUBIC);
    if (tx != 0.0f || ty != 0.0f || sc != 1.0f) {
        ig_affine2d_t tf = ig_affine_identity();
        tf.tx = tx; tf.ty = ty; tf.sx = sc; tf.sy = sc;
        ig_node_set_transform(ctx, node, tf);
        if (tx != 0.0f) (void)ig_transition_node(ctx, node, IG_ANIM_PROP_TX, 0.0f, 0.14f, IG_EASE_OUT_CUBIC);
        if (ty != 0.0f) (void)ig_transition_node(ctx, node, IG_ANIM_PROP_TY, 0.0f, 0.14f, IG_EASE_OUT_CUBIC);
        if (sc != 1.0f) {
            (void)ig_transition_node(ctx, node, IG_ANIM_PROP_SX, 1.0f, 0.14f, IG_EASE_OUT_CUBIC);
            (void)ig_transition_node(ctx, node, IG_ANIM_PROP_SY, 1.0f, 0.14f, IG_EASE_OUT_CUBIC);
        }
    }
}

static void ovl_anim_snap(ig_ctx_t *ctx, ig_node_t node) {
    if (!ctx || !ig_node_is_alive(ctx, node)) return;
    ig_anim_cancel_for_node(ctx, node);
    ig_node_set_opacity(ctx, node, 1.0f);
    uint32_t idx = 0u;
    if (ig_node_resolve(ctx, node, &idx)) {
        ig_style_ext_t *ext = ig_node_style_ext_mut_if(ctx, idx);
        if (ext) ext->has_transform = false;
    }
}

static void ig_modal_sync(ig_ctx_t *ctx, void *ud) {
    ig_modal_rt_t *rt = (ig_modal_rt_t *)ud;
    bool open = !ig_sig_is_null(rt->open) && ig_sig_get_bool(ctx, rt->open);
    bool was_trapped = rt->trapped;
    bool should_anim = rt->has_synced && open && !was_trapped &&
                       ctx->layout_stats.layout_pass_count > 0u && !ig_calm_motion(ctx);
    rt->has_synced = true;

    ig_node_set_display(ctx, rt->scrim, open ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    ig_comp_ovl_set_open(ctx, rt->is_drawer ? IG_OVL_DRAWER : IG_OVL_MODAL, &rt->ovl_counted, open);

    if (should_anim) {
        ovl_anim_enter(ctx, rt->scrim, 0.0f, 0.0f, 1.0f);
        if (rt->is_drawer) ovl_anim_enter(ctx, rt->dialog, rt->from_left ? -24.0f : 24.0f, 0.0f, 1.0f);
        else               ovl_anim_enter(ctx, rt->dialog, 0.0f, 10.0f, 0.97f);
    } else if (!open || ig_calm_motion(ctx) || ctx->layout_stats.layout_pass_count == 0u) {
        ovl_anim_snap(ctx, rt->scrim);
        ovl_anim_snap(ctx, rt->dialog);
    }

    if (open && !rt->trapped) {
        ig_focus_trap_push(ctx, rt->dialog, ig_focus_get(ctx));
        rt->trapped = true;
        (void)ig_focus_first_in(ctx, rt->dialog);
    } else if (!open && rt->trapped) {
        rt->trapped = false;
        ig_focus_trap_pop_node(ctx, rt->dialog, true);
        if (rt->escape_closing) {
            rt->escape_closing = false;
            if (ig_node_is_null(ig_focus_get(ctx))) {
                ig_node_t wroot = ig_win_root(ctx, ig_node_window(ctx, rt->dialog));
                if (!ig_node_is_null(wroot)) (void)ig_focus_first_in(ctx, wroot);
            }
        }
    }
}

static void ig_modal_scrim_down(ig_ev_t *ev, void *ud) {
    ig_modal_rt_t *rt = (ig_modal_rt_t *)ud;
    if (rt->dismiss_scrim && ig_node_eq(ev->target, rt->scrim)) {
        ig_sig_set_bool(ev->ctx, rt->open, false);
        ev->stop_propagation = true;
    }
}

static void ig_modal_close_click(ig_ev_t *ev, void *ud) {
    ig_modal_rt_t *rt = (ig_modal_rt_t *)ud;
    ig_sig_set_bool(ev->ctx, rt->open, false);
}

static void ig_modal_key_cap(ig_ev_t *ev, void *ud) {
    ig_modal_rt_t *rt = (ig_modal_rt_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    if (ev->key == IG_KEY_ESCAPE && rt->trapped &&
        !ig_comp_ovl_higher_open(ev->ctx, rt->is_drawer ? IG_OVL_DRAWER : IG_OVL_MODAL) &&
        ig_node_eq(ig_focus_trap_current(ev->ctx), rt->dialog)) {
        ig_focus_enter_keyboard_mode(ev->ctx);
        rt->escape_closing = true;
        ig_sig_set_bool(ev->ctx, rt->open, false);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static ig_node_t build_modal_or_drawer(ig_ctx_t *ctx, const char *title, ig_sig_t open_sig,
                                        ig_len_t width_len, bool is_drawer, bool from_left, bool dismiss_scrim) {
    ig_node_t par = ig_builder_parent(ctx);
    ig_node_t wroot = ig_comp_find_win_root(ctx, par);
    if (ig_node_is_null(wroot)) wroot = par;
    ig_node_t proot = ig_comp_find_portal_root(ctx, par);
    if (ig_node_is_null(proot)) proot = wroot;

    ig_node_t scrim = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, proot, scrim);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display     = IG_DISPLAY_NONE;
        li.pos         = IG_POS_ABSOLUTE;
        li.inset_x     = ig_px(0.0f);
        li.inset_y     = ig_px(0.0f);
        li.width       = ig_pct(100.0f);
        li.height      = ig_pct(100.0f);
        li.dir         = IG_DIR_ROW;
        li.justify     = is_drawer ? (from_left ? IG_START : IG_END) : IG_CENTER;
        li.align_items = is_drawer ? IG_STRETCH : IG_CENTER;
        if (!is_drawer) li.pad = ig_pad_rem(1.0f);
        ig_node_set_layout(ctx, scrim, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind = IG_BG_SOLID;
        st.bg_tok  = IG_TOK_SURFACE_SCRIM;
        st.z_index = 650;
        ig_node_set_style(ctx, scrim, &st);
    }

    ig_builder_push(ctx, scrim);
    ig_node_t dlg = ig_build_box(ctx, &(const ig_box_t){
                    .dir   = IG_DIR_COL,
            .pad   = ig_pad_rem(1.25f),
            .gap   = ig_rem(0.75f),
            .w     = is_drawer ? width_len : ig_pct(100.0f),
            .max_w = is_drawer ? ig_pct(90.0f) : width_len,
            .h     = is_drawer ? ig_pct(100.0f) : ig_auto(),
            .max_h = ig_pct(100.0f),
                    .bg_tok        = IG_TOK_SURFACE_POPOVER,
            .border_tok    = IG_TOK_BORDER_SUBTLE,
            .border_w      = 1.0f,
            .radius_rem    = is_drawer ? 0.0f : 0.85f,
            .elev          = IG_ELEV_3,
            .inner_rim     = is_drawer ? 0.12f : 0.155f,
            .backdrop_blur = 20.0f,
        .role = IG_A11Y_ROLE_DIALOG,
        .a11y_label = title ? title : (is_drawer ? "Side drawer" : "Modal dialog"),
    });
    ig_a11y_set_states(ctx, dlg, IG_A11Y_STATE_MODAL, true);

    ig_modal_rt_t *rt = (ig_modal_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_modal_rt_t));
    if (rt) {
        rt->alloc         = ctx->alloc;
        rt->ctx           = ctx;
        rt->scrim         = scrim;
        rt->dialog        = dlg;
        rt->win_root      = wroot;
        rt->open          = open_sig;
        rt->dismiss_scrim = dismiss_scrim;
        rt->is_drawer     = is_drawer;
        rt->from_left     = from_left;
    }

    ig_builder_push(ctx, dlg);
    ig_node_t hdr = ig_build_row(ctx, &(const ig_row_t){
        .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.5f), .w = ig_pct(100.0f),
    });
    {
        uint32_t hidx = 0u;
        if (ig_node_resolve(ctx, hdr, &hidx)) {
            ctx->nodes.layout_hot[hidx].flex_shrink = 0.0f;
        }
    }
    ig_builder_push(ctx, hdr);
    ig_node_t title_wrap = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_COL, .w = ig_grow(1.0f), .min_w = ig_px(0.0f),
    });
    ig_builder_push(ctx, title_wrap);
    ig_build_text(ctx, title ? title : "Dialog", &(const ig_text_t){
        .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
    });
    ig_builder_pop(ctx);
    ig_node_t close_btn = ig_build_icon_button(ctx, &(const ig_icon_btn_t){
        .icon = IG_ICON_CLOSE, .a11y_label = "Close dialog", .variant = IG_BTN_GHOST,
        .on_click = ig_modal_close_click, .ud = rt,
    });
    {
        uint32_t cbidx = 0u;
        if (ig_node_resolve(ctx, close_btn, &cbidx)) {
            ctx->nodes.layout_hot[cbidx].flex_shrink = 0.0f;
        }
    }
    ig_builder_pop(ctx);

    ig_node_t body = ig_build_box(ctx, &(const ig_box_t){
                    .dir             = IG_DIR_COL,
            .gap             = ig_rem(0.65f),
            .w               = ig_pct(100.0f),
            .h               = is_drawer ? ig_grow(1.0f) : ig_auto(),
            .min_h           = ig_px(0.0f),
            .flex_shrink     = 1.0f,
            .flex_shrink_set = true,
            .scroll_y        = true,
            .clip_overflow   = true,
            .auto_gutter     = true,
    });
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    if (rt) {
        rt->key_lid = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN, true, ig_modal_key_cap, rt);
        ig_node_on(ctx, scrim, IG_EV_POINTER_DOWN, false, ig_modal_scrim_down, rt);
        ig_on_cleanup(ctx, ig_modal_cleanup, rt);
        ig_effect_create(ctx, ig_modal_sync, rt);
    }

    ctx->build_last = body;
    return body;
}

ig_node_t ig_build_modal(ig_ctx_t *ctx, const ig_modal_t *spec) {
    if (!spec) return IG_NODE_NULL;
    ig_len_t mw = (ig_len_unit(spec->max_w) != IG_LEN_AUTO) ? spec->max_w : ig_rem(28.0f);
    return build_modal_or_drawer(ctx, spec->title, spec->open, mw, false, false, true);
}

ig_node_t ig_build_drawer(ig_ctx_t *ctx, const ig_drawer_t *spec) {
    if (!spec) return IG_NODE_NULL;
    ig_len_t w = (ig_len_unit(spec->width) != IG_LEN_AUTO) ? spec->width : ig_rem(20.0f);
    return build_modal_or_drawer(ctx, spec->title, spec->open, w, true, spec->from_left, true);
}

/* ==================== 24. Anchored Popover ==================== */

typedef struct {
    ig_alloc_t alloc;
    ig_ctx_t  *ctx;
    ig_node_t  pop;
    ig_node_t  anchor;
    ig_node_t  win_root;
    ig_node_t  prev_focus;
    ig_node_t *exclude_roots;
    uint32_t   exclude_count;
    uint32_t   down_lid;
    uint32_t   key_lid;
    uint32_t   esc_lid;
    uint32_t   trig_lid;
    ig_sig_t   open;
    bool       is_open;
    bool       has_synced;
    bool       ovl_counted;
    bool       skip_restore_once;
} ig_pop_rt_t;

static void ig_pop_cleanup(void *ud) {
    ig_pop_rt_t *rt = (ig_pop_rt_t *)ud;
    if (!rt) return;
    ig_comp_ovl_set_open(rt->ctx, IG_OVL_POPOVER, &rt->ovl_counted, false);
    if (rt->is_open) {
        rt->is_open = false;
        if (ig_comp_node_is_descendant_of(rt->ctx, ig_focus_get(rt->ctx), rt->pop)) {
            ig_node_t target = ig_node_is_alive(rt->ctx, rt->prev_focus) ? rt->prev_focus
                              : (ig_node_is_alive(rt->ctx, rt->anchor) ? rt->anchor : IG_NODE_NULL);
            if (!ig_node_is_null(target)) ig_focus_set(rt->ctx, target);
            else                           ig_focus_clear(rt->ctx);
        }
    }
    if (rt->trig_lid && ig_node_is_alive(rt->ctx, rt->anchor))   ig_node_off(rt->ctx, rt->anchor,   rt->trig_lid);
    if (rt->down_lid && ig_node_is_alive(rt->ctx, rt->win_root)) ig_node_off(rt->ctx, rt->win_root, rt->down_lid);
    if (rt->key_lid  && ig_node_is_alive(rt->ctx, rt->win_root)) ig_node_off(rt->ctx, rt->win_root, rt->key_lid);
    if (rt->esc_lid  && ig_node_is_alive(rt->ctx, rt->win_root)) ig_node_off(rt->ctx, rt->win_root, rt->esc_lid);
    if (ig_node_is_alive(rt->ctx, rt->pop)) ig_node_destroy(rt->ctx, rt->pop);
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->exclude_roots);
    ig_mem_free(&a, rt);
}

static void ig_pop_sync(ig_ctx_t *ctx, void *ud) {
    ig_pop_rt_t *rt = (ig_pop_rt_t *)ud;
    bool open = !ig_sig_is_null(rt->open) && ig_sig_get_bool(ctx, rt->open);
    bool should_anim = rt->has_synced && open && !rt->is_open &&
                       ctx->layout_stats.layout_pass_count > 0u && !ig_calm_motion(ctx);
    rt->has_synced = true;

    ig_node_set_display(ctx, rt->pop, open ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    ig_comp_ovl_set_open(ctx, IG_OVL_POPOVER, &rt->ovl_counted, open);

    if (should_anim) {
        ovl_anim_enter(ctx, rt->pop, 0.0f, -6.0f, 0.98f);
    } else if (!open || ig_calm_motion(ctx) || ctx->layout_stats.layout_pass_count == 0u) {
        ovl_anim_snap(ctx, rt->pop);
    }

    if (open && !rt->is_open) {
        ig_node_t prev = ig_focus_get(ctx);
        if (ig_node_is_null(prev) && ig_node_is_alive(ctx, rt->anchor)) prev = rt->anchor;
        rt->prev_focus        = prev;
        rt->skip_restore_once = false;
        rt->is_open           = true;
        (void)ig_focus_first_in(ctx, rt->pop);
    } else if (!open && rt->is_open) {
        rt->is_open = false;
        bool restore = !rt->skip_restore_once;
        rt->skip_restore_once = false;
        if (restore) {
            ig_node_t target = ig_node_is_alive(ctx, rt->prev_focus) ? rt->prev_focus
                              : (ig_node_is_alive(ctx, rt->anchor) ? rt->anchor : IG_NODE_NULL);
            if (!ig_node_is_null(target)) {
                ig_focus_set(ctx, target);
            } else if (ig_comp_node_is_descendant_of(ctx, ig_focus_get(ctx), rt->pop)) {
                ig_focus_clear(ctx);
            }
        } else if (ig_comp_node_is_descendant_of(ctx, ig_focus_get(ctx), rt->pop)) {
            ig_focus_clear(ctx);
        }
    }
}

static bool ig_pop_target_excluded(const ig_ctx_t *ctx, const ig_pop_rt_t *rt, ig_node_t target) {
    if (ig_comp_node_is_descendant_of(ctx, target, rt->pop)) return true;
    if (!ig_node_is_null(rt->anchor) && ig_comp_node_is_descendant_of(ctx, target, rt->anchor)) return true;
    for (uint32_t i = 0u; i < rt->exclude_count; i++) {
        if (!ig_node_is_null(rt->exclude_roots[i]) &&
            ig_comp_node_is_descendant_of(ctx, target, rt->exclude_roots[i])) {
            return true;
        }
    }
    return false;
}

static void ig_pop_outside(ig_ev_t *ev, void *ud) {
    ig_pop_rt_t *rt = (ig_pop_rt_t *)ud;
    if (!ig_sig_get_bool(ev->ctx, rt->open)) return;
    if (ig_comp_ovl_higher_open(ev->ctx, IG_OVL_POPOVER)) return;
    if (!ig_pop_target_excluded(ev->ctx, rt, ev->target)) {
        rt->skip_restore_once = true;
        ig_sig_set_bool(ev->ctx, rt->open, false);
    }
}

static void ig_pop_auto_toggle(ig_ev_t *ev, void *ud) {
    ig_pop_rt_t *rt = (ig_pop_rt_t *)ud;
    if (!rt || ig_sig_is_null(rt->open)) return;
    ig_sig_set_bool(ev->ctx, rt->open, !ig_sig_get_bool(ev->ctx, rt->open));
}

static void ig_pop_esc(ig_ev_t *ev, void *ud) {
    ig_pop_rt_t *rt = (ig_pop_rt_t *)ud;
    if (ev->key != IG_KEY_ESCAPE || ev->stop_propagation || ev->prevent_default) return;
    if (!rt->is_open || !ig_sig_get_bool(ev->ctx, rt->open)) return;
    if (ig_comp_ovl_higher_open(ev->ctx, IG_OVL_POPOVER)) return;
    if (!ig_node_is_effectively_visible(ev->ctx, rt->pop)) return;
    if (ig_escape_try_unwind(ev->ctx, ev->win)) {
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }
    ig_focus_enter_keyboard_mode(ev->ctx);
    rt->skip_restore_once = false;
    ig_sig_set_bool(ev->ctx, rt->open, false);
    ev->stop_propagation = true;
    ev->prevent_default  = true;
}

static void ig_pop_key(ig_ev_t *ev, void *ud) {
    ig_pop_rt_t *rt = (ig_pop_rt_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    if (!rt->is_open || !ig_sig_get_bool(ev->ctx, rt->open)) return;
    if (ig_comp_ovl_higher_open(ev->ctx, IG_OVL_POPOVER)) return;
    if (!ig_node_is_effectively_visible(ev->ctx, rt->pop)) return;

    if (ev->key == IG_KEY_TAB) {
        uint32_t pidx = 0u;
        if (!ig_node_resolve(ev->ctx, rt->pop, &pidx)) return;
        ig_node_t *list = NULL;
        uint32_t count = 0u, cap = 0u;
        ig_event_collect_focusables(ev->ctx, pidx, true, &list, &count, &cap);
        int dir = (ev->mods & IG_MOD_SHIFT) ? -1 : +1;
        ig_node_t cur = ig_focus_get(ev->ctx);
        int cur_pos = -1;
        for (uint32_t i = 0u; i < count; i++) {
            if (ig_node_eq(list[i], cur)) { cur_pos = (int)i; break; }
        }

        if (count == 1u && cur_pos == 0 && ev->ctx->key_entered_kb_mode) {
            /* First keyboard press on a mouse-opened 1-control popover: reveal focus ring first */
            ig_focus_enter_keyboard_mode(ev->ctx);
            ig_focus_set(ev->ctx, list[0]);
            ig_mem_free(&ev->ctx->alloc, list);
            ev->stop_propagation = true;
            ev->prevent_default  = true;
            return;
        }
        if (count > 0u && cur_pos >= 0 &&
            ((dir > 0 && cur_pos + 1 < (int)count) || (dir < 0 && cur_pos > 0))) {
            uint32_t nxt = (uint32_t)(cur_pos + dir);
            ig_focus_enter_keyboard_mode(ev->ctx);
            ig_focus_set(ev->ctx, list[nxt]);
            ig_mem_free(&ev->ctx->alloc, list);
            ev->stop_propagation = true;
            ev->prevent_default  = true;
            return;
        }
        if (count > 0u && cur_pos < 0 && dir > 0 && ig_node_eq(cur, rt->anchor)) {
            ig_focus_enter_keyboard_mode(ev->ctx);
            ig_focus_set(ev->ctx, list[0]);
            ig_mem_free(&ev->ctx->alloc, list);
            ev->stop_propagation = true;
            ev->prevent_default  = true;
            return;
        }
        ig_mem_free(&ev->ctx->alloc, list);

        /* Non-modal Tab-out: dismiss popover, anchor at trigger, and continue sequential focus! */
        ig_node_t anchor_ref = ig_node_is_alive(ev->ctx, rt->anchor) ? rt->anchor
                              : (ig_node_is_alive(ev->ctx, rt->prev_focus) ? rt->prev_focus : IG_NODE_NULL);
        rt->skip_restore_once = true;
        rt->is_open           = false;
        ig_node_set_display(ev->ctx, rt->pop, IG_DISPLAY_NONE);
        ig_comp_ovl_set_open(ev->ctx, IG_OVL_POPOVER, &rt->ovl_counted, false);
        ig_sig_set_bool(ev->ctx, rt->open, false);
        if (!ig_node_is_null(anchor_ref)) {
            ig_focus_set(ev->ctx, anchor_ref);
        } else {
            ig_focus_clear(ev->ctx);
        }
        if (dir >= 0) (void)ig_focus_next(ev->ctx, ev->win);
        else          (void)ig_focus_prev(ev->ctx, ev->win);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }

    if (ev->key == IG_KEY_DOWN || ev->key == IG_KEY_UP ||
        ev->key == IG_KEY_HOME || ev->key == IG_KEY_END) {
        ig_node_t cur = ig_focus_get(ev->ctx);
        uint32_t cidx = 0u;
        if (ig_node_resolve(ev->ctx, cur, &cidx)) {
            ig_a11y_role_t r = ig_node_a11y_role(ev->ctx, cidx);
            if (r == IG_A11Y_ROLE_TEXTBOX || r == IG_A11Y_ROLE_SLIDER) return;
        }
        uint32_t pidx = 0u;
        if (!ig_node_resolve(ev->ctx, rt->pop, &pidx)) return;
        ig_node_t *list = NULL;
        uint32_t count = 0u, cap = 0u;
        ig_event_collect_focusables(ev->ctx, pidx, true, &list, &count, &cap);
        if (count > 0u) {
            int cur_pos = -1;
            for (uint32_t i = 0u; i < count; i++) {
                if (ig_node_eq(list[i], cur)) { cur_pos = (int)i; break; }
            }
            uint32_t nxt = 0u;
            if (ev->key == IG_KEY_HOME)      nxt = 0u;
            else if (ev->key == IG_KEY_END)  nxt = count - 1u;
            else if (ev->key == IG_KEY_DOWN) nxt = (cur_pos < 0) ? 0u : (uint32_t)((cur_pos + 1) % (int)count);
            else                              nxt = (cur_pos < 0) ? (count - 1u) : (uint32_t)((cur_pos - 1 + (int)count) % (int)count);
            ig_focus_enter_keyboard_mode(ev->ctx);
            ig_focus_set(ev->ctx, list[nxt]);
            ev->stop_propagation = true;
            ev->prevent_default  = true;
        }
        ig_mem_free(&ev->ctx->alloc, list);
    }
}

static bool ig_edges_has_any_(ig_edges_t e) {
    return ig_len_unit(e.top)    != IG_LEN_AUTO || ig_len_val(e.top)    != 0.0f ||
           ig_len_unit(e.right)  != IG_LEN_AUTO || ig_len_val(e.right)  != 0.0f ||
           ig_len_unit(e.bottom) != IG_LEN_AUTO || ig_len_val(e.bottom) != 0.0f ||
           ig_len_unit(e.left)   != IG_LEN_AUTO || ig_len_val(e.left)   != 0.0f;
}

ig_node_t ig_build_popover(ig_ctx_t *ctx, const ig_popover_t *spec) {
    if (!spec) return IG_NODE_NULL;
    ig_node_t ref   = !ig_node_is_null(spec->anchor) ? spec->anchor : ig_builder_parent(ctx);
    ig_node_t wroot = ig_comp_find_win_root(ctx, ref);
    if (ig_node_is_null(wroot)) return IG_NODE_NULL;
    ig_node_t proot = ig_comp_find_portal_root(ctx, ref);
    if (ig_node_is_null(proot)) proot = wroot;

    bool has_w   = (ig_len_unit(spec->w)     != IG_LEN_AUTO);
    bool has_h   = (ig_len_unit(spec->h)     != IG_LEN_AUTO);
    bool has_mw  = (ig_len_unit(spec->max_w) != IG_LEN_AUTO);
    bool has_mh  = (ig_len_unit(spec->max_h) != IG_LEN_AUTO);
    bool has_gap = (ig_len_unit(spec->gap)   != IG_LEN_AUTO);
    bool has_pad = spec->pad_set || ig_edges_has_any_(spec->pad);

    ig_node_t pop = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, proot, pop);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display          = IG_DISPLAY_NONE;
        li.pos              = IG_POS_ANCHORED;
        li.anchor           = spec->anchor;
        li.anchor_side      = spec->side;
        li.anchor_align     = (spec->align != IG_ALIGN_AUTO) ? spec->align : IG_START;
        li.anchor_offset_px = (spec->offset_set || spec->offset_px != 0.0f) ? spec->offset_px : 6.0f;
        li.flip_clamp       = true;
        li.dir              = IG_DIR_COL;
        li.pad              = has_pad ? spec->pad : (spec->frameless ? ig_pad_px(0.0f) : ig_pad_rem(0.85f));
        li.gap_y            = has_gap ? spec->gap : (spec->frameless ? ig_px(0.0f) : ig_rem(0.5f));
        if (has_w)  li.width  = spec->w;
        if (has_h)  li.height = spec->h;
        if (has_mw) li.max_w  = spec->max_w;
        else if (!has_w) li.max_w = ig_rem(20.0f);
        if (has_mh) li.max_h  = spec->max_h;
        ig_node_set_layout(ctx, pop, &li);

        uint32_t pidx = 0u;
        if (ig_node_resolve(ctx, pop, &pidx)) {
            ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, pidx);
            if (lx) {
                uint8_t af = (uint8_t)IG_ANCHOR_F_POPOVER;
                if (!has_h) {
                    af |= (uint8_t)(IG_ANCHOR_F_AUTO_SCROLL |
                                    (spec->frameless ? IG_ANCHOR_F_NO_GUTTER : 0u));
                }
                lx->anchor_flags = af;
            }
        }

        ig_style_t st = ig_style_default();
        float rem_px = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
        if (spec->frameless) {
            st.bg_kind = IG_BG_NONE;
            if (spec->radius_rem > 0.0f) st.radius = ig_radii_all(spec->radius_rem * rem_px);
        } else {
            st.bg_kind          = IG_BG_SOLID;
            st.bg_tok           = IG_TOK_SURFACE_POPOVER;
            st.border_w         = 1.0f;
            st.border_tok       = IG_TOK_BORDER_SUBTLE;
            st.radius           = ig_radii_all(spec->radius_rem > 0.0f ? spec->radius_rem * rem_px
                                                                       : ctx->tokens.rad_md);
            st.elev             = IG_ELEV_3;
            st.inner_rim        = spec->frosted ? 0.22f : 0.15f;
            st.backdrop_blur_px = spec->frosted ? 24.0f : 18.0f;
            if (spec->frosted) {
                st.glass_crystal  = true;
                st.glass_bevel_px = 1.25f;
            }
        }
        st.z_index = 580;
        ig_node_set_style(ctx, pop, &st);
        ig_a11y_set_role(ctx, pop, IG_A11Y_ROLE_DIALOG);
        ig_a11y_set_label(ctx, pop, spec->a11y_label ? spec->a11y_label : "Popover");
    }

    ig_pop_rt_t *rt = (ig_pop_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_pop_rt_t));
    if (rt) {
        rt->alloc    = ctx->alloc;
        rt->ctx      = ctx;
        rt->pop      = pop;
        rt->anchor   = spec->anchor;
        rt->win_root = wroot;
        rt->open     = spec->open;
        if (spec->exclude_roots && spec->exclude_count > 0u) {
            rt->exclude_roots = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->exclude_count, sizeof(ig_node_t));
            if (rt->exclude_roots) {
                memcpy(rt->exclude_roots, spec->exclude_roots, (size_t)spec->exclude_count * sizeof(ig_node_t));
                rt->exclude_count = spec->exclude_count;
            }
        }
        if (spec->auto_toggle && !ig_node_is_null(spec->anchor)) {
            rt->trig_lid = ig_node_on_passive(ctx, spec->anchor, IG_EV_CLICK, false, ig_pop_auto_toggle, rt);
        }
        rt->down_lid = ig_node_on(ctx, wroot, IG_EV_POINTER_DOWN, true,  ig_pop_outside, rt);
        rt->key_lid  = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN,     true,  ig_pop_key,     rt);
        rt->esc_lid  = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN,     false, ig_pop_esc,     rt);
        ig_on_cleanup(ctx, ig_pop_cleanup, rt);
        ig_effect_create(ctx, ig_pop_sync, rt);
    }
    ctx->build_last = pop;
    return pop;
}


/* ==================== 27. Toast Manager ==================== */

#define IG_TOAST_MAX_VISIBLE 3u

typedef struct {
    ig_toast_mgr_t *mgr;
    ig_node_t       card;
    ig_timer_t      timer;
    char           *msg;
    ig_tone_t       tone;
    uint64_t        seq;
    bool            active;
} ig_toast_item_t;

struct ig_toast_mgr {
    ig_alloc_t      alloc;
    ig_ctx_t       *ctx;
    ig_win_t        win;
    ig_node_t       win_root;
    ig_node_t       host_root;
    ig_node_t       stack;
    uint32_t         focus_lid;
    ig_toast_item_t items[8];
    uint64_t         next_seq;
    uint32_t         active_count;
    struct ig_toast_mgr *next;
};

static void toast_dismiss(ig_toast_item_t *it) {
    if (!it || !it->active) return;
    it->active = false;
    if (!ig_timer_is_null(it->timer)) {
        ig_timer_cancel(it->mgr->ctx, it->timer);
        it->timer = IG_TIMER_NULL;
    }
    if (ig_node_is_alive(it->mgr->ctx, it->card)) {
        ig_node_destroy(it->mgr->ctx, it->card);
    }
    it->card = IG_NODE_NULL;
    ig_mem_free(&it->mgr->alloc, it->msg);
    it->msg = NULL;
    if (it->mgr->active_count > 0u) it->mgr->active_count--;
}

static void toast_timer_cb(ig_ctx_t *ctx, void *ud) {
    (void)ctx;
    toast_dismiss((ig_toast_item_t *)ud);
}

static void toast_close_cb(ig_ev_t *ev, void *ud) {
    (void)ev;
    toast_dismiss((ig_toast_item_t *)ud);
}

static void toast_avoid_focus(ig_toast_mgr_t *m) {
    if (!m || !m->ctx || !ig_node_is_alive(m->ctx, m->stack)) return;
    ig_node_t host = ig_node_parent(m->ctx, m->stack);
    ig_rect_t bounds = ig_comp_portal_bounds(m->ctx, m->win, host);
    float ww = bounds.w, wh = bounds.h;
    float rem = (m->ctx->tokens.rem_px > 1.0f) ? m->ctx->tokens.rem_px : 16.0f;
    ig_align_t want_just  = IG_END;
    ig_align_t want_align = IG_END;
    ig_node_t fn = ig_focus_get(m->ctx);
    if (!ig_node_is_null(fn) && ig_node_is_alive(m->ctx, fn) &&
        !ig_comp_node_is_descendant_of(m->ctx, fn, m->stack)) {
        ig_rect_t fr = ig_node_rect(m->ctx, fn);
        float zone_w = fminf(rem * 24.0f, ww * 0.52f);
        float zone_h = fminf(rem * 12.0f, wh * 0.42f);
        if (fr.w > 0.5f && fr.h > 0.5f) {
            float fx0 = fr.x - bounds.x;
            float fy0 = fr.y - bounds.y;
            bool in_r = (fx0 + fr.w) > (ww - zone_w);
            bool in_l = fx0 < zone_w;
            bool in_b = (fy0 + fr.h) > (wh - zone_h);
            bool in_t = fy0 < (rem * 4.25f + zone_h);
            if (in_b && in_r) {
                if (!in_t)      { want_just = IG_START; want_align = IG_END;   }
                else if (!in_l) { want_just = IG_END;   want_align = IG_START; }
                else            { want_just = IG_START; want_align = IG_START; }
            }
        }
    }
    uint32_t sidx = 0u;
    if (!ig_node_resolve(m->ctx, m->stack, &sidx)) return;
    if (m->ctx->nodes.layout_hot[sidx].justify != (uint8_t)want_just ||
        m->ctx->nodes.layout_hot[sidx].align_items != (uint8_t)want_align) {
        ig_layout_in_t li = ig_layout_in_default();
        li.pos         = IG_POS_ABSOLUTE;
        li.inset_x     = ig_px(0.0f);
        li.inset_y     = ig_px(0.0f);
        li.width       = ig_pct(100.0f);
        li.height      = ig_pct(100.0f);
        li.dir         = IG_DIR_COL;
        li.justify     = want_just;
        li.align_items = want_align;
        li.pad         = (want_just == IG_START) ? ig_pad_trbl_rem(4.25f, 1.0f, 1.0f, 1.0f)
                                                  : ig_pad_rem(1.0f);
        li.gap_y       = ig_rem(0.45f);
        ig_node_set_layout(m->ctx, m->stack, &li);
    }
}

static void toast_focus_cap(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_toast_mgr_t *m = (ig_toast_mgr_t *)ud;
    if (m && m->active_count > 0u) toast_avoid_focus(m);
}

static void toast_mgr_cleanup(void *ud) {
    ig_toast_mgr_t *m = (ig_toast_mgr_t *)ud;
    if (!m) return;
    if (m->ctx) {
        ig_toast_mgr_t **pp = (ig_toast_mgr_t **)&m->ctx->toast_mgr_head;
        while (*pp) {
            if (*pp == m) { *pp = m->next; break; }
            pp = &(*pp)->next;
        }
        for (uint32_t i = 0u; i < m->ctx->wins.count; i++) {
            if (m->ctx->wins.svc_toasts[i] == m) m->ctx->wins.svc_toasts[i] = NULL;
        }
    }
    if (m->focus_lid && ig_node_is_alive(m->ctx, m->win_root)) {
        ig_node_off(m->ctx, m->win_root, m->focus_lid);
    }
    for (uint32_t i = 0u; i < 8u; i++) toast_dismiss(&m->items[i]);
    if (ig_node_is_alive(m->ctx, m->stack)) ig_node_destroy(m->ctx, m->stack);
    ig_alloc_t a = m->alloc;
    ig_mem_free(&a, m);
}

static bool toast_ensure_stack(ig_toast_mgr_t *m) {
    if (!m || !m->ctx) return false;
    ig_ctx_t *ctx = m->ctx;
    ig_node_t host = ig_node_is_alive(ctx, m->host_root) ? m->host_root : m->win_root;
    if (!ig_node_is_alive(ctx, host)) return false;
    if (ig_node_is_alive(ctx, m->stack)) {
        if (!ig_node_eq(ig_node_parent(ctx, m->stack), host)) {
            ig_node_append(ctx, host, m->stack);
        }
        return true;
    }
    /* Reconcile any previously active toast slots whose cards were destroyed externally */
    for (uint32_t i = 0u; i < 8u; i++) {
        if (m->items[i].active && !ig_node_is_alive(ctx, m->items[i].card)) {
            toast_dismiss(&m->items[i]);
        }
    }
    ig_scope_t sc = ctx->root_scope;
    uint32_t widx = 0u;
    if (ig_win_resolve(ctx, m->win, &widx) &&
        !ig_scope_is_null(ctx->wins.svc_scope[widx]) &&
        ig_scope_is_alive(ctx, ctx->wins.svc_scope[widx])) {
        sc = ctx->wins.svc_scope[widx];
    }
    ig_scope_push(ctx, sc);
    m->stack = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, host, m->stack);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.pos         = IG_POS_ABSOLUTE;
        li.inset_x     = ig_px(0.0f);
        li.inset_y     = ig_px(0.0f);
        li.width       = ig_pct(100.0f);
        li.height      = ig_pct(100.0f);
        li.dir         = IG_DIR_COL;
        li.justify     = IG_END;
        li.align_items = IG_END;
        li.pad         = ig_pad_rem(1.0f);
        li.gap_y       = ig_rem(0.45f);
        ig_node_set_layout(ctx, m->stack, &li);
        ig_style_t st = ig_style_default();
        st.z_index        = 880;
        st.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, m->stack, &st);
    }
    ig_scope_pop(ctx);
    return ig_node_is_alive(ctx, m->stack);
}

ig_toast_mgr_t *ig_toast_mgr_create(ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx) return NULL;
    ig_node_t wroot = ig_win_root(ctx, win);
    if (ig_node_is_null(wroot)) return NULL;
    ig_node_t proot = ig_comp_find_portal_root(ctx, ig_builder_parent(ctx));
    if (!ig_node_is_alive(ctx, proot)) proot = wroot;
    ig_toast_mgr_t *m = (ig_toast_mgr_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_toast_mgr_t));
    if (!m) return NULL;
    m->alloc     = ctx->alloc;
    m->ctx       = ctx;
    m->win       = win;
    m->win_root  = wroot;
    m->host_root = proot;
    m->next      = (ig_toast_mgr_t *)ctx->toast_mgr_head;
    ctx->toast_mgr_head = m;
    (void)toast_ensure_stack(m);
    m->focus_lid = ig_node_on(ctx, wroot, IG_EV_FOCUS, true, toast_focus_cap, m);
    ig_on_cleanup(ctx, toast_mgr_cleanup, m);
    return m;
}

static bool toast_key_seen_or_record(ig_ctx_t *ctx, uint64_t event_key) {
    if (!ctx || event_key == 0u) return false;
    for (uint32_t i = 0u; i < 64u; i++) {
        if (ctx->consumed_toast_keys[i] == event_key) return true;
    }
    ctx->consumed_toast_keys[ctx->consumed_toast_head & 63u] = event_key;
    ctx->consumed_toast_head = (uint8_t)((ctx->consumed_toast_head + 1u) & 63u);
    return false;
}

static bool toast_push_internal(ig_toast_mgr_t *mgr, uint64_t event_key, const char *message,
                                ig_tone_t tone, uint64_t duration_ms) {
    if (!mgr || !message || !message[0]) return false;
    ig_ctx_t *ctx = mgr->ctx;
    if (!ctx) return false;
    if (!toast_ensure_stack(mgr)) return false;
    if (event_key != 0u && toast_key_seen_or_record(ctx, event_key)) {
        return false;
    }

    /* Deduplicate identical active visible toasts: refresh timer in-place instead of stacking twins */
    for (int i = 0; i < 8; i++) {
        ig_toast_item_t *ex = &mgr->items[i];
        if (!ex->active || ex->tone != tone || !ex->msg) continue;
        if (strcmp(ex->msg, message) != 0) continue;
        if (!ig_node_is_alive(ctx, ex->card)) continue;
        if (!ig_timer_is_null(ex->timer)) {
            ig_timer_cancel(ctx, ex->timer);
            ex->timer = IG_TIMER_NULL;
        }
        ex->seq = ++mgr->next_seq;
        if (duration_ms > 0u) {
            ex->timer = ig_timer_after(ctx, duration_ms, toast_timer_cb, ex);
        }
        return true;
    }

    /* Cap simultaneous visible toasts so stacked notifications never obscure focused controls (WCAG 2.4.11) */
    while (mgr->active_count >= IG_TOAST_MAX_VISIBLE) {
        int oldest = -1;
        for (int i = 0; i < 8; i++) {
            if (!mgr->items[i].active) continue;
            if (oldest < 0 || mgr->items[i].seq < mgr->items[oldest].seq) oldest = i;
        }
        if (oldest < 0) break;
        toast_dismiss(&mgr->items[oldest]);
    }
    int slot = -1;
    for (int i = 0; i < 8; i++) {
        if (!mgr->items[i].active) { slot = i; break; }
    }
    if (slot < 0) { toast_dismiss(&mgr->items[0]); slot = 0; }

    ig_toast_item_t *it = &mgr->items[slot];
    it->mgr    = mgr;
    it->msg    = ig_strdup_alloc(&mgr->alloc, message);
    it->tone   = tone;
    it->seq    = ++mgr->next_seq;
    it->active = true;
    mgr->active_count++;

    ig_rect_t bounds = ig_comp_portal_bounds(ctx, mgr->win, ig_node_parent(ctx, mgr->stack));
    float rem = (ctx->tokens.rem_px > 1.0f) ? ctx->tokens.rem_px : 16.0f;
    float max_card_w = fminf(rem * 22.0f, fmaxf(rem * 10.0f, bounds.w - rem * 2.0f));
    IG_MOUNT(ctx, mgr->stack) {
        it->card = ig_build_box(ctx, &(const ig_box_t){
            .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.6f),
                        .pad = ig_pad_xy_rem(0.85f, 0.55f), .max_w = ig_px(max_card_w),
            .bg_tok = IG_TOK_SURFACE_POPOVER, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.60f, .elev = IG_ELEV_3,
                        .inner_rim = 0.15f, .backdrop_blur = 18.0f,
            .role   = IG_A11Y_ROLE_ALERT, .a11y_label = message,
        });
        ig_builder_push(ctx, it->card);
        ig_build_icon(ctx, (tone == IG_TONE_DANGER) ? IG_ICON_ERROR
                          : (tone == IG_TONE_WARNING ? IG_ICON_WARNING : IG_ICON_INFO),
                       &(const ig_icon_spec_t){ .size_rem = 1.0f, .fg_tok = ig_comp_tone_fg_tok(tone) });
        ig_build_text(ctx, message, &(const ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
        ig_build_icon_button_plain_(ctx, &(const ig_icon_btn_t){
            .icon = IG_ICON_CLOSE, .a11y_label = "Dismiss notification", .variant = IG_BTN_GHOST,
            .on_click = toast_close_cb, .ud = it,
        });
        ig_builder_pop(ctx);
    }
    if (ctx->layout_stats.layout_pass_count > 0u && !ig_calm_motion(ctx)) {
        ovl_anim_enter(ctx, it->card, 0.0f, 12.0f, 1.0f);
    }
    toast_avoid_focus(mgr);
    if (duration_ms > 0u) {
        it->timer = ig_timer_after(ctx, duration_ms, toast_timer_cb, it);
    }
    return true;
}

void ig_toast_push(ig_toast_mgr_t *mgr, const char *message, ig_tone_t tone, uint64_t duration_ms) {
    (void)toast_push_internal(mgr, 0u, message, tone, duration_ms);
}

bool ig_toast_push_keyed(ig_toast_mgr_t *mgr, uint64_t event_key, const char *msg,
                         ig_tone_t tone, uint32_t duration_ms) {
    return toast_push_internal(mgr, event_key, msg, tone, (uint64_t)duration_ms);
}

void ig_toast_clear_consumed_keys(ig_ctx_t *ctx) {
    if (!ctx) return;
    memset(ctx->consumed_toast_keys, 0, sizeof(ctx->consumed_toast_keys));
    ctx->consumed_toast_head = 0u;
}

ig_toast_mgr_t *ig_toast_mgr_for_node(ig_ctx_t *ctx, ig_win_t win, ig_node_t anchor) {
    if (!ctx) return NULL;
    ig_node_t proot = IG_NODE_NULL;
    if (!ig_node_is_null(anchor) && ig_node_is_alive(ctx, anchor)) {
        proot = ig_comp_find_portal_root(ctx, anchor);
    }
    if (!ig_node_is_null(proot) && ig_node_is_alive(ctx, proot)) {
        for (ig_toast_mgr_t *m = (ig_toast_mgr_t *)ctx->toast_mgr_head; m; m = m->next) {
            if (ig_node_eq(m->host_root, proot)) return m;
        }
        ig_toast_mgr_t *svc = ig_win_toasts(ctx, win);
        if (svc) {
            svc->host_root = proot;
            if (ig_node_is_alive(ctx, svc->stack) && !ig_node_eq(ig_node_parent(ctx, svc->stack), proot)) {
                ig_node_append(ctx, proot, svc->stack);
            }
        }
        return svc;
    }
    return ig_win_toasts(ctx, win);
}

uint32_t ig_toast_active_count(const ig_toast_mgr_t *mgr) {
    return mgr ? mgr->active_count : 0u;
}


ig_toast_mgr_t *ig_win_toasts(ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return NULL;
    if (ctx->wins.svc_toasts[widx]) {
        ig_toast_mgr_t *m = (ig_toast_mgr_t *)ctx->wins.svc_toasts[widx];
        ig_node_t proot = ig_comp_resolve_builder_portal_root(ctx, m->win_root);
        if (!ig_node_is_null(proot) && ig_node_is_alive(ctx, proot)) {
            m->host_root = proot;
            if (ig_node_is_alive(ctx, m->stack) && !ig_node_eq(ig_node_parent(ctx, m->stack), proot)) {
                ig_node_append(ctx, proot, m->stack);
            }
        }
        return m;
    }
    ig_scope_t sc = ig_comp_win_ensure_svc_scope(ctx, widx);
    ig_node_t saved_last = ctx->build_last;
    ig_scope_push(ctx, sc);
    ig_toast_mgr_t *svc = ig_toast_mgr_create(ctx, win);
    ig_scope_pop(ctx);
    ctx->build_last = saved_last;
    ctx->wins.svc_toasts[widx] = svc;
    return svc;
}
