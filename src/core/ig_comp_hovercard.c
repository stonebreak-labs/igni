#include "ig_comp_internal.h"

#include <string.h>

/* ==================== Anchored Delayed Hover Card (IG_HOVER_CARD) ==================== */

typedef struct {
    ig_alloc_t alloc;
    ig_ctx_t  *ctx;
    ig_node_t  card;
    ig_node_t  anchor;
    ig_node_t  win_root;
    ig_timer_t timer;
    ig_sig_t   suppress_sig;
    ig_sig_t   open_sig;
    uint32_t   delay_ms;
    uint32_t   key_lid;
    bool       interactive;
    bool       visible;
    bool       hover_anchor;
    bool       hover_card;
    bool       syncing_sig;
} ig_hcard_rt_t;

static void hcard_cancel_timer(ig_hcard_rt_t *rt) {
    if (rt && !ig_timer_is_null(rt->timer)) {
        ig_timer_cancel(rt->ctx, rt->timer);
        rt->timer = IG_TIMER_NULL;
    }
}

static bool hcard_is_suppressed(const ig_hcard_rt_t *rt) {
    if (!rt || !rt->ctx) return true;
    if (!ig_sig_is_null(rt->suppress_sig) && ig_sig_get_bool(rt->ctx, rt->suppress_sig)) {
        return true;
    }
    return false;
}

static void hcard_set_visible(ig_hcard_rt_t *rt, bool vis) {
    if (!rt || !rt->ctx || !ig_node_is_alive(rt->ctx, rt->card)) return;
    if (vis && hcard_is_suppressed(rt)) vis = false;
    if (!vis) hcard_cancel_timer(rt);
    if (rt->visible != vis) {
        rt->visible = vis;
        ig_node_set_display(rt->ctx, rt->card, vis ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        if (vis && rt->ctx->layout_stats.layout_pass_count > 0u && !ig_calm_motion(rt->ctx)) {
            ig_anim_cancel_for_node(rt->ctx, rt->card);
            ig_node_set_opacity(rt->ctx, rt->card, 0.02f);
            (void)ig_transition_node(rt->ctx, rt->card, IG_ANIM_PROP_OPACITY, 1.0f, 0.11f, IG_EASE_OUT_CUBIC);
        } else {
            ig_anim_cancel_for_node(rt->ctx, rt->card);
            ig_node_set_opacity(rt->ctx, rt->card, 1.0f);
        }
    }
    if (!ig_sig_is_null(rt->open_sig) && !rt->syncing_sig &&
        ig_sig_get_bool(rt->ctx, rt->open_sig) != vis) {
        rt->syncing_sig = true;
        ig_sig_set_bool(rt->ctx, rt->open_sig, vis);
        rt->syncing_sig = false;
    }
}

static void hcard_show_timer_cb(ig_ctx_t *ctx, void *ud) {
    (void)ctx;
    ig_hcard_rt_t *rt = (ig_hcard_rt_t *)ud;
    if (!rt) return;
    rt->timer = IG_TIMER_NULL;
    if (!ig_node_is_alive(rt->ctx, rt->anchor) || hcard_is_suppressed(rt)) return;
    hcard_set_visible(rt, true);
}

static void hcard_hide_timer_cb(ig_ctx_t *ctx, void *ud) {
    (void)ctx;
    ig_hcard_rt_t *rt = (ig_hcard_rt_t *)ud;
    if (!rt) return;
    rt->timer = IG_TIMER_NULL;
    if (!rt->hover_anchor && !rt->hover_card) {
        hcard_set_visible(rt, false);
    }
}

static void hcard_schedule_show(ig_hcard_rt_t *rt) {
    if (!rt || hcard_is_suppressed(rt)) return;
    if (rt->visible) return;
    hcard_cancel_timer(rt);
    if (rt->delay_ms == 0u) {
        hcard_set_visible(rt, true);
    } else {
        rt->timer = ig_timer_after(rt->ctx, (uint64_t)rt->delay_ms, hcard_show_timer_cb, rt);
    }
}

static void hcard_anchor_enter(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_hcard_rt_t *rt = (ig_hcard_rt_t *)ud;
    if (!rt) return;
    rt->hover_anchor = true;
    hcard_schedule_show(rt);
}

static void hcard_anchor_leave(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_hcard_rt_t *rt = (ig_hcard_rt_t *)ud;
    if (!rt) return;
    rt->hover_anchor = false;
    hcard_cancel_timer(rt);
    if (rt->interactive && rt->visible) {
        rt->timer = ig_timer_after(rt->ctx, 120u, hcard_hide_timer_cb, rt);
    } else {
        hcard_set_visible(rt, false);
    }
}

static void hcard_anchor_press(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_hcard_rt_t *rt = (ig_hcard_rt_t *)ud;
    if (!rt) return;
    rt->hover_anchor = false;
    hcard_set_visible(rt, false);
}

static void hcard_anchor_focus(ig_ev_t *ev, void *ud) {
    ig_hcard_rt_t *rt = (ig_hcard_rt_t *)ud;
    if (!rt || !ev || !ev->ctx || !ev->ctx->keyboard_mode) return;
    hcard_set_visible(rt, true);
}

static void hcard_card_enter(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_hcard_rt_t *rt = (ig_hcard_rt_t *)ud;
    if (!rt) return;
    rt->hover_card = true;
    hcard_cancel_timer(rt);
}

static void hcard_card_leave(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_hcard_rt_t *rt = (ig_hcard_rt_t *)ud;
    if (!rt) return;
    rt->hover_card = false;
    if (!rt->hover_anchor) {
        hcard_set_visible(rt, false);
    }
}

static void hcard_key_cap(ig_ev_t *ev, void *ud) {
    ig_hcard_rt_t *rt = (ig_hcard_rt_t *)ud;
    if (!rt || !rt->visible || ev->stop_propagation || ev->prevent_default) return;
    if (ev->key == IG_KEY_ESCAPE && !ig_comp_ovl_higher_open(ev->ctx, IG_OVL_POPOVER)) {
        hcard_set_visible(rt, false);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void hcard_sync_effect(ig_ctx_t *ctx, void *ud) {
    ig_hcard_rt_t *rt = (ig_hcard_rt_t *)ud;
    if (!rt) return;
    bool sup = !ig_sig_is_null(rt->suppress_sig) && ig_sig_get_bool(ctx, rt->suppress_sig);
    if (sup) {
        hcard_set_visible(rt, false);
        return;
    }
    if (!ig_sig_is_null(rt->open_sig)) {
        bool want = ig_sig_get_bool(ctx, rt->open_sig);
        if (!rt->syncing_sig && want != rt->visible) {
            rt->syncing_sig = true;
            hcard_set_visible(rt, want);
            rt->syncing_sig = false;
        }
    }
}

static void hcard_cleanup(void *ud) {
    ig_hcard_rt_t *rt = (ig_hcard_rt_t *)ud;
    if (!rt) return;
    hcard_cancel_timer(rt);
    if (rt->key_lid && ig_node_is_alive(rt->ctx, rt->win_root)) {
        ig_node_off(rt->ctx, rt->win_root, rt->key_lid);
    }
    if (ig_node_is_alive(rt->ctx, rt->card)) {
        ig_node_destroy(rt->ctx, rt->card);
    }
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt);
}

static bool hcard_edges_has_any(ig_edges_t e) {
    return ig_len_unit(e.top)    != IG_LEN_AUTO || ig_len_val(e.top)    != 0.0f ||
           ig_len_unit(e.right)  != IG_LEN_AUTO || ig_len_val(e.right)  != 0.0f ||
           ig_len_unit(e.bottom) != IG_LEN_AUTO || ig_len_val(e.bottom) != 0.0f ||
           ig_len_unit(e.left)   != IG_LEN_AUTO || ig_len_val(e.left)   != 0.0f;
}

ig_node_t ig_build_hover_card(ig_ctx_t *ctx, const ig_hover_card_t *spec) {
    if (!ctx || !spec) return IG_NODE_NULL;
    ig_node_t ref   = !ig_node_is_null(spec->anchor) ? spec->anchor : ig_builder_parent(ctx);
    ig_node_t wroot = ig_comp_find_win_root(ctx, ref);
    if (ig_node_is_null(wroot)) return IG_NODE_NULL;
    ig_node_t proot = ig_comp_find_portal_root(ctx, ref);
    if (ig_node_is_null(proot)) proot = wroot;

    bool has_w   = (ig_len_unit(spec->w)     != IG_LEN_AUTO);
    bool has_mw  = (ig_len_unit(spec->max_w) != IG_LEN_AUTO);
    bool has_gap = (ig_len_unit(spec->gap)   != IG_LEN_AUTO);
    bool has_pad = spec->pad_set || hcard_edges_has_any(spec->pad);

    ig_node_t card = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, proot, card);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display          = IG_DISPLAY_NONE;
        li.pos              = IG_POS_ANCHORED;
        li.anchor           = spec->anchor;
        li.anchor_side      = spec->side;
        li.anchor_align     = (spec->align != IG_ALIGN_AUTO) ? spec->align : IG_CENTER;
        li.anchor_offset_px = (spec->offset_set || spec->offset_px != 0.0f) ? spec->offset_px : 6.0f;
        li.flip_clamp       = true;
        li.dir              = IG_DIR_COL;
        li.pad              = has_pad ? spec->pad : (spec->frameless ? ig_pad_px(0.0f) : ig_pad_xy_rem(0.75f, 0.55f));
        li.gap_y            = has_gap ? spec->gap : (spec->frameless ? ig_px(0.0f) : ig_rem(0.35f));
        if (has_w)  li.width = spec->w;
        if (has_mw) li.max_w = spec->max_w;
        else if (!has_w) li.max_w = ig_rem(20.0f);
        ig_node_set_layout(ctx, card, &li);

        ig_style_t st = ig_style_default();
        if (spec->frameless) {
            st.bg_kind = IG_BG_NONE;
        } else {
            st.bg_kind          = IG_BG_SOLID;
            st.bg_tok           = IG_TOK_SURFACE_POPOVER;
            st.border_w         = 1.0f;
            st.border_tok       = IG_TOK_BORDER_SUBTLE;
            st.radius           = ig_radii_all(ctx->tokens.rad_md);
            st.elev             = IG_ELEV_3;
            st.inner_rim        = spec->frosted ? 0.22f : 0.145f;
            st.backdrop_blur_px = spec->frosted ? 24.0f : 18.0f;
            if (spec->frosted) {
                st.glass_crystal  = true;
                st.glass_bevel_px = 1.25f;
            }
        }
        st.z_index        = 900;
        st.pointer_events = spec->interactive ? IG_PE_AUTO : IG_PE_NONE;
        ig_node_set_style(ctx, card, &st);
        ig_a11y_set_role(ctx, card, spec->interactive ? IG_A11Y_ROLE_DIALOG : IG_A11Y_ROLE_TOOLTIP);
        if (spec->a11y_label && spec->a11y_label[0]) {
            ig_a11y_set_label(ctx, card, spec->a11y_label);
        }
    }

    ig_hcard_rt_t *rt = (ig_hcard_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_hcard_rt_t));
    if (rt) {
        rt->alloc        = ctx->alloc;
        rt->ctx          = ctx;
        rt->card         = card;
        rt->anchor       = spec->anchor;
        rt->win_root     = wroot;
        rt->suppress_sig = spec->suppress_sig;
        rt->open_sig     = spec->open_sig;
        rt->delay_ms     = (spec->delay_ms > 0u) ? spec->delay_ms : 420u;
        rt->interactive  = spec->interactive;
        if (!ig_node_is_null(spec->anchor)) {
            ig_node_on_passive(ctx, spec->anchor, IG_EV_POINTER_ENTER, false, hcard_anchor_enter, rt);
            ig_node_on_passive(ctx, spec->anchor, IG_EV_POINTER_LEAVE, false, hcard_anchor_leave, rt);
            ig_node_on_passive(ctx, spec->anchor, IG_EV_POINTER_DOWN,  false, hcard_anchor_press, rt);
            ig_node_on_passive(ctx, spec->anchor, IG_EV_CLICK,         false, hcard_anchor_press, rt);
            ig_node_on_passive(ctx, spec->anchor, IG_EV_FOCUS,         false, hcard_anchor_focus, rt);
            ig_node_on_passive(ctx, spec->anchor, IG_EV_BLUR,          false, hcard_anchor_press, rt);
        }
        if (spec->interactive) {
            ig_node_on_passive(ctx, card, IG_EV_POINTER_ENTER, false, hcard_card_enter, rt);
            ig_node_on_passive(ctx, card, IG_EV_POINTER_LEAVE, false, hcard_card_leave, rt);
        }
        rt->key_lid = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN, true, hcard_key_cap, rt);
        ig_on_cleanup(ctx, hcard_cleanup, rt);
        if (!ig_sig_is_null(spec->suppress_sig) || !ig_sig_is_null(spec->open_sig)) {
            ig_effect_create(ctx, hcard_sync_effect, rt);
        }
    }
    ctx->build_last = card;
    return card;
}
