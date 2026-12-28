#include "ig_comp_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== 1. Icon Button ==================== */

typedef struct {
    ig_ctx_t  *ctx;
    ig_node_t  btn;
    ig_timer_t timer;
} ig_icbtn_tip_rt_t;

static void ig_icbtn_tip_cleanup(void *ud) {
    ig_icbtn_tip_rt_t *rt = (ig_icbtn_tip_rt_t *)ud;
    if (!rt) return;
    if (!ig_timer_is_null(rt->timer)) {
        ig_timer_cancel(rt->ctx, rt->timer);
        rt->timer = IG_TIMER_NULL;
    }
}

static void ig_icbtn_tip_fire(ig_ctx_t *ctx, void *ud) {
    ig_icbtn_tip_rt_t *rt = (ig_icbtn_tip_rt_t *)ud;
    if (!rt) return;
    rt->timer = IG_TIMER_NULL;
    if (!ig_node_is_alive(ctx, rt->btn)) return;
    ig_a11y_info_t info;
    if (!ig_a11y_get_info(ctx, rt->btn, &info) || !info.label || !info.label[0]) return;
    ig_win_t win = ig_comp_find_win_handle(ctx, rt->btn);
    if (ig_win_is_null(win)) return;
    ig_tooltip_mgr_t *tips = ig_win_tooltips(ctx, win);
    if (tips) ig_tooltip_show_for(tips, rt->btn, info.label);
}

static void ig_icbtn_tip_enter(ig_ev_t *ev, void *ud) {
    ig_icbtn_tip_rt_t *rt = (ig_icbtn_tip_rt_t *)ud;
    if (!ev || !ev->ctx || !rt || !ig_node_is_alive(ev->ctx, rt->btn)) return;
    if (ev->type == IG_EV_FOCUS) {
        if (!ev->ctx->keyboard_mode) return;
        ig_icbtn_tip_fire(ev->ctx, rt);
        return;
    }
    if (!ig_timer_is_null(rt->timer)) {
        ig_timer_cancel(ev->ctx, rt->timer);
        rt->timer = IG_TIMER_NULL;
    }
    rt->timer = ig_timer_after(ev->ctx, 450u, ig_icbtn_tip_fire, rt);
}

static void ig_icbtn_tip_hide(ig_ev_t *ev, void *ud) {
    ig_icbtn_tip_rt_t *rt = (ig_icbtn_tip_rt_t *)ud;
    if (!ev || !ev->ctx || !rt) return;
    if (!ig_timer_is_null(rt->timer)) {
        ig_timer_cancel(ev->ctx, rt->timer);
        rt->timer = IG_TIMER_NULL;
    }
    ig_win_t win = !ig_win_is_null(ev->win) ? ev->win : ig_comp_find_win_handle(ev->ctx, rt->btn);
    ig_tooltip_mgr_t *tips = ig_win_tooltips_peek(ev->ctx, win);
    if (tips) ig_tooltip_hide_for(tips, rt->btn);
}

static void ig_icbtn_stop_prop_cb(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (ev) ev->stop_propagation = true;
}

ig_node_t ig_build_icon_button_plain_(ig_ctx_t *ctx, const ig_icon_btn_t *spec) {
    ig_btn_t bs;
    memset(&bs, 0, sizeof(bs));
    bs.icon         = spec ? spec->icon : IG_ICON_NONE;
    bs.a11y_label   = (spec && spec->a11y_label && spec->a11y_label[0]) ? spec->a11y_label : NULL;
    bs.variant      = spec ? spec->variant : IG_BTN_SURFACE;
    bs.tone         = spec ? spec->tone : IG_TONE_DEFAULT;
    bs.disabled     = spec ? spec->disabled : false;
    bs.disabled_sig = spec ? spec->disabled_sig : IG_SIG_NULL;
    bs.tone_sig     = spec ? spec->tone_sig : IG_SIG_NULL;
    bs.active_sig   = spec ? spec->active_sig : IG_SIG_NULL;
    bs.on_click     = spec ? spec->on_click : NULL;
    bs.ud           = spec ? spec->ud : NULL;
    bs.show_from_bp  = spec ? spec->show_from_bp : IG_BP_ANY;
    bs.show_until_bp = spec ? spec->show_until_bp : IG_BP_ANY;
    bs.show_on_parent_hover = spec ? spec->show_on_parent_hover : false;
    bs.shape        = spec ? spec->shape : IG_BTN_RECT;
    bs.size_rem     = spec ? spec->size_rem : 0.0f;
    bs.icon_rem     = spec ? spec->icon_rem : 0.0f;
    bs.on_paint_vec = spec ? spec->on_paint_vec : NULL;
    bs.vec_ud       = (spec && spec->vec_ud) ? spec->vec_ud : (spec ? spec->ud : NULL);
    bs.action       = spec ? spec->action : NULL;
    bs.action_arg   = spec ? spec->action_arg : NULL;
    bs.flat         = spec ? spec->flat : false;
    bs.stop_click_propagation = spec ? spec->stop_click_propagation : false;
    bs.flat         = spec ? spec->flat : false;
    bs.stop_click_propagation = spec ? spec->stop_click_propagation : false;
    ig_node_t btn = ig_build_button_plain_(ctx, &bs);
    if (spec && spec->stop_click_propagation && !ig_node_is_null(btn)) {
        ig_node_on(ctx, btn, IG_EV_CLICK, false, ig_icbtn_stop_prop_cb, NULL);
        ig_node_on(ctx, btn, IG_EV_POINTER_DOWN, false, ig_icbtn_stop_prop_cb, NULL);
    }
    uint32_t idx = 0u;
    if (ig_node_resolve(ctx, btn, &idx)) {
        if (!spec || (spec->size_rem <= 0.0f && spec->shape != IG_BTN_CIRCLE)) {
            ig_lh_set_pad(&ctx->nodes.layout_hot[idx], ig_pad_rem(0.45f));
            ig_layout_ext_t *ilx = ig_node_layout_ext_ensure(ctx, idx);
            if (ilx) {
                ilx->min_w = ig_rem(2.40f);
                ilx->min_h = ig_rem(2.40f);
            }
        }
        if (spec && spec->tooltip && spec->tooltip[0]) {
            ig_a11y_set_description(ctx, btn, spec->tooltip);
            ig_win_t win = ig_comp_find_win_handle(ctx, btn);
            if (!ig_win_is_null(win)) {
                ig_tooltip_mgr_t *tips = ig_win_tooltips(ctx, win);
                if (tips) ig_tooltip_attach(tips, btn, spec->tooltip);
            }
        } else if (spec && spec->a11y_label && spec->a11y_label[0]) {
            ig_icbtn_tip_rt_t *rt = (ig_icbtn_tip_rt_t *)ig_scope_alloc(ctx, sizeof(ig_icbtn_tip_rt_t));
            if (rt) {
                rt->ctx   = ctx;
                rt->btn   = btn;
                rt->timer = IG_TIMER_NULL;
                ig_on_cleanup(ctx, ig_icbtn_tip_cleanup, rt);
                ig_node_on_passive(ctx, btn, IG_EV_POINTER_ENTER, false, ig_icbtn_tip_enter, rt);
                ig_node_on_passive(ctx, btn, IG_EV_POINTER_LEAVE, false, ig_icbtn_tip_hide,  rt);
                ig_node_on_passive(ctx, btn, IG_EV_POINTER_DOWN,   false, ig_icbtn_tip_hide,  rt);
                ig_node_on_passive(ctx, btn, IG_EV_POINTER_CANCEL, false, ig_icbtn_tip_hide,  rt);
                ig_node_on_passive(ctx, btn, IG_EV_CLICK,          false, ig_icbtn_tip_hide,  rt);
                ig_node_on_passive(ctx, btn, IG_EV_FOCUS,         false, ig_icbtn_tip_enter, rt);
                ig_node_on_passive(ctx, btn, IG_EV_BLUR,          false, ig_icbtn_tip_hide,  rt);
            }
        }
        ig_node_mark_dirty(ctx, btn, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
    ctx->build_last = btn;
    return btn;
}

void ig_build_attach_icon_btn_vec_(ig_ctx_t *ctx, ig_node_t btn, const ig_icon_btn_t *spec) {
    if (!ctx || ig_node_is_null(btn) || !spec || !spec->on_paint_vec) return;
    ig_btn_t bs;
    memset(&bs, 0, sizeof(bs));
    bs.variant      = spec->variant;
    bs.tone         = spec->tone;
    bs.tone_sig     = spec->tone_sig;
    bs.active_sig   = spec->active_sig;
    bs.size_rem     = spec->size_rem;
    bs.icon_rem     = spec->icon_rem;
    bs.on_paint_vec = spec->on_paint_vec;
    bs.vec_ud       = spec->vec_ud ? spec->vec_ud : spec->ud;
    bs.flat         = spec->flat;
    ig_build_attach_btn_vec_(ctx, btn, &bs);
    ctx->build_last = btn;
}

ig_node_t ig_build_icon_button_fast_(ig_ctx_t *ctx, const char *a11y_label, const char *tooltip,
                                     ig_ev_fn on_click, void *ud, uint32_t packed) {
    ig_icon_btn_t s;
    memset(&s, 0, sizeof(s));
    s.a11y_label = a11y_label;
    s.tooltip    = tooltip;
    s.on_click   = on_click;
    s.ud         = ud;
    s.icon       = (ig_icon_t)(uint16_t)packed;
    s.variant    = (ig_btn_variant_t)(uint8_t)(packed >> 16);
    s.tone       = (ig_tone_t)(uint8_t)((packed >> 24) & 0xFu);
    s.shape      = (ig_btn_shape_t)(uint8_t)(packed >> 28);
    return ig_build_icon_button_plain_(ctx, &s);
}

ig_node_t (ig_build_icon_button)(ig_ctx_t *ctx, const ig_icon_btn_t *spec) {
    ig_node_t btn;
    if (spec && !ig_sig_is_null(spec->icon_sig) && spec->on_paint_vec == NULL) {
        ig_icon_btn_t copy = *spec;
        ig_icon_t ic = (ig_icon_t)ig_sig_get_i32(ctx, spec->icon_sig);
        copy.icon = (ic != IG_ICON_NONE) ? ic : IG_ICON_PLUS;
        btn = ig_build_icon_button_plain_(ctx, &copy);
        ig_bind_icon(ctx, ig_node_first_child(ctx, btn), spec->icon_sig);
    } else {
        btn = ig_build_icon_button_plain_(ctx, spec);
    }
    if (spec && !ig_node_is_null(btn)) {
        if (spec->on_paint_vec)         ig_build_attach_icon_btn_vec_(ctx, btn, spec);
        if (spec->show_on_parent_hover) ig_build_attach_hover_reveal_(ctx, btn);
    }
    return btn;
}

/* ==================== 2. Semantic Badge ==================== */

typedef struct {
    ig_node_t pill_node;
    ig_node_t text_node;
    ig_sig_t  tone_sig;
    bool      flat;
} ig_badge_rt_t;

static ig_color_tok_t ig_badge_border_tok_(ig_tone_t tone, bool flat) {
    if (!flat) return IG_TOK_BORDER_SUBTLE;
    if (tone == IG_TONE_ACCENT)  return IG_TOK_ACCENT;
    if (tone == IG_TONE_SUCCESS) return IG_TOK_SUCCESS_FG;
    if (tone == IG_TONE_WARNING) return IG_TOK_WARNING_FG;
    if (tone == IG_TONE_DANGER)  return IG_TOK_DANGER_FG;
    return IG_TOK_BORDER_SUBTLE;
}

static void ig_badge_sync_tone(ig_ctx_t *ctx, void *ud) {
    ig_badge_rt_t *rt = (ig_badge_rt_t *)ud;
    ig_tone_t tone = (ig_tone_t)ig_sig_get_i32(ctx, rt->tone_sig);
    ig_node_set_bg_tok(ctx, rt->pill_node,
                        (tone == IG_TONE_ACCENT) ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_ELEVATED);
    if (rt->flat) {
        const ig_style_t *cur = ig_node_get_style(ctx, rt->pill_node);
        if (cur) {
            ig_style_t st = *cur;
            st.border_tok = ig_badge_border_tok_(tone, true);
            ig_node_set_style(ctx, rt->pill_node, &st);
        }
    }
    ig_node_set_fg_tok(ctx, rt->text_node, ig_comp_tone_fg_tok(tone));
}

ig_node_t ig_build_badge_fast_(ig_ctx_t *ctx, const char *text, uint32_t tone) {
    ig_badge_t s;
    memset(&s, 0, sizeof(s));
    s.text = text;
    s.tone = (ig_tone_t)(uint8_t)tone;
    return (ig_build_badge)(ctx, &s);
}

ig_node_t (ig_build_badge)(ig_ctx_t *ctx, const ig_badge_t *spec) {
    ig_tone_t tone = spec ? spec->tone : IG_TONE_DEFAULT;
    if (spec && !ig_sig_is_null(spec->tone_sig)) {
        tone = (ig_tone_t)ig_sig_get_i32(ctx, spec->tone_sig);
    }
    bool flat = spec && spec->flat;
    ig_sig_t lbl_sig = IG_SIG_NULL;
    if (spec && !ig_sig_is_null(spec->label_sig))      lbl_sig = spec->label_sig;
    else if (spec && !ig_sig_is_null(spec->text_sig))  lbl_sig = spec->text_sig;
    bool dyn_label = !ig_sig_is_null(lbl_sig);
    ig_node_t pill = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .pad = ig_pad_xy_rem(0.26f, 0.12f),
                    .max_w = dyn_label ? ig_pct(100.0f) : ig_auto(), .no_shrink = true,
                    .show_from_bp  = spec ? spec->show_from_bp : IG_BP_ANY,
                    .show_until_bp = spec ? spec->show_until_bp : IG_BP_ANY,
        .bg_tok = (tone == IG_TONE_ACCENT) ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_ELEVATED,
                    .border_tok = ig_badge_border_tok_(tone, flat),
                    .border_w = 1.0f, .radius_rem = 0.45f, .inner_rim = flat ? 0.0f : 0.08f,
    });
    if (ig_node_is_null(pill)) return pill;
    ig_color_tok_t ftok = ig_comp_tone_fg_tok(tone);
    ig_builder_push(ctx, pill);
    ig_node_t btxt = IG_NODE_NULL;
    if (dyn_label) {
        btxt = ig_build_text_bind(ctx, lbl_sig, &(const ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = ftok, .wrap = true, .non_selectable = true
        });
    } else {
        btxt = ig_build_text(ctx, (spec && spec->text) ? spec->text : "", &(const ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = ftok, .no_shrink = true, .non_selectable = true
        });
    }
    ig_builder_pop(ctx);
    if (spec && !ig_sig_is_null(spec->tone_sig)) {
        ig_badge_rt_t *rt = (ig_badge_rt_t *)ig_scope_alloc(ctx, sizeof(ig_badge_rt_t));
        if (rt) {
            rt->pill_node = pill;
            rt->text_node = btxt;
            rt->tone_sig  = spec->tone_sig;
            rt->flat      = flat;
            ig_effect_create(ctx, ig_badge_sync_tone, rt);
        }
    }
    ctx->build_last = pill;
    return pill;
}

/* ==================== 3. Wrapping Chip Flow ==================== */

typedef struct {
    ig_alloc_t alloc;
    ig_sig_t   active_sig;
    ig_node_t *chips;
    ig_node_t *lbls;
    uint32_t    count;
    void      (*on_select)(ig_ctx_t *ctx, int32_t index, void *ud);
    void       *ud;
} ig_chip_rt_t;

typedef struct {
    ig_alloc_t    alloc;
    ig_chip_rt_t *rt;
    int32_t        idx;
} ig_chip_item_ud_t;

static void ig_chip_cleanup(void *ud) {
    ig_chip_rt_t *rt = (ig_chip_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->chips);
    ig_mem_free(&a, rt->lbls);
    ig_mem_free(&a, rt);
}

static void ig_chip_item_free(void *ud) {
    ig_chip_item_ud_t *ci = (ig_chip_item_ud_t *)ud;
    if (!ci) return;
    ig_alloc_t a = ci->alloc;
    ig_mem_free(&a, ci);
}

static void ig_chip_sync_effect(ig_ctx_t *ctx, void *ud) {
    ig_chip_rt_t *rt = (ig_chip_rt_t *)ud;
    int32_t cur = ig_sig_is_null(rt->active_sig) ? -1 : ig_sig_get_i32(ctx, rt->active_sig);
    for (uint32_t i = 0u; i < rt->count; i++) {
        bool sel = ((int32_t)i == cur);
        uint32_t cidx = 0u;
        if (ig_node_resolve(ctx, rt->chips[i], &cidx)) {
            ctx->nodes.style_hot[cidx].bg_kind     = (uint8_t)IG_BG_SOLID;
            ctx->nodes.style_hot[cidx].bg_tok      = (uint8_t)(sel ? IG_TOK_FG_PRIMARY : IG_TOK_SURFACE_ELEVATED);
            ctx->nodes.style_hot[cidx].elev        = (uint8_t)(sel ? IG_ELEV_1 : IG_ELEV_0);
            ctx->nodes.style_hot[cidx].inner_rim_q = (uint8_t)(sel ? 14u : 24u);
            if (sel) ctx->nodes.style_hot[cidx].flags |= IG_SH_TACTILE_SHEEN;
            else     ctx->nodes.style_hot[cidx].flags &= (uint8_t)~IG_SH_TACTILE_SHEEN;
            ig_node_mark_dirty(ctx, rt->chips[i], IG_DIRTY_PAINT);
        }
        ig_node_set_text_style(ctx, rt->lbls[i], IG_TYPE_SMALL,
                                sel ? IG_TOK_SURFACE_BASE : IG_TOK_FG_PRIMARY, ig_rgba(0, 0, 0, 0), false);
        ig_a11y_set_states(ctx, rt->chips[i], IG_A11Y_STATE_PRESSED, sel);
    }
}

static void ig_chip_on_click(ig_ev_t *ev, void *ud) {
    ig_chip_item_ud_t *ci = (ig_chip_item_ud_t *)ud;
    ig_chip_rt_t *rt = ci->rt;
    int32_t idx = ci->idx;
    if (idx < 0 || (uint32_t)idx >= rt->count) return;
    ig_node_t chip_node = rt->chips[idx];
    void (*on_select)(ig_ctx_t *, int32_t, void *) = rt->on_select;
    void *cb_ud = rt->ud;
    if (!ig_sig_is_null(rt->active_sig)) {
        ig_sig_set_i32(ev->ctx, rt->active_sig, idx);
    }
    if (on_select && ig_node_is_alive(ev->ctx, chip_node)) on_select(ev->ctx, idx, cb_ud);
}

ig_node_t ig_build_chip_flow(ig_ctx_t *ctx, const ig_chip_flow_t *spec) {
    ig_node_t row = ig_build_row(ctx, &(const ig_row_t){
        .gap = ig_rem(0.45f), .wrap = true, .w = ig_pct(100.0f),
    });
    if (!spec || spec->count == 0u || ig_node_is_null(row)) return row;

    ig_chip_rt_t *rt = (ig_chip_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_chip_rt_t));
    if (!rt) return row;
    rt->alloc      = ctx->alloc;
    rt->active_sig = spec->active_sig;
    rt->count      = spec->count;
    rt->on_select  = spec->on_select;
    rt->ud         = spec->ud;
    rt->chips      = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->count, sizeof(ig_node_t));
    rt->lbls       = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->count, sizeof(ig_node_t));

    ig_builder_push(ctx, row);
    for (uint32_t i = 0u; i < spec->count; i++) {
        const char *lbl = spec->labels[i] ? spec->labels[i] : "Chip";
        ig_node_t c = ig_build_box(ctx, &(const ig_box_t){
            .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .pad = ig_pad_xy_rem(0.75f, 0.35f), .min_w = ig_rem(2.2f),
                        .max_w = ig_pct(100.0f), .min_h = ig_rem(2.15f),
            .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 1.0f, .inner_rim = 0.095f,
            .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = lbl,
        });
        uint32_t cidx = 0u;
        if (ig_node_resolve(ctx, c, &cidx)) ctx->nodes.style_hot[cidx].cursor = (uint8_t)IG_CURSOR_POINTER;
        ig_a11y_set_states(ctx, c, IG_A11Y_STATE_FOCUSABLE, true);
        ig_builder_push(ctx, c);
        ig_node_t t = ig_build_text(ctx, lbl, &(const ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
            .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true
        });
        ig_builder_pop(ctx);
        rt->chips[i] = c;
        rt->lbls[i]  = t;

        ig_chip_item_ud_t *ci = (ig_chip_item_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_chip_item_ud_t));
        if (ci) {
            ci->alloc = ctx->alloc;
            ci->rt    = rt;
            ci->idx   = (int32_t)i;
            ig_on_cleanup(ctx, ig_chip_item_free, ci);
            ig_node_on(ctx, c, IG_EV_CLICK, false, ig_chip_on_click, ci);
        }
    }
    ig_builder_pop(ctx);

    ig_on_cleanup(ctx, ig_chip_cleanup, rt);
    if (!ig_sig_is_null(rt->active_sig)) {
        ig_effect_create(ctx, ig_chip_sync_effect, rt);
    }
    ctx->build_last = row;
    return row;
}

