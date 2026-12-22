#include "iui_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== Shared Helpers ==================== */

static iui_color_tok_t tone_fg_tok(iui_tone_t tone) {
    switch (tone) {
        case IUI_TONE_ACCENT:  return IUI_TOK_ACCENT_FG;
        case IUI_TONE_SUCCESS: return IUI_TOK_SUCCESS_FG;
        case IUI_TONE_WARNING: return IUI_TOK_WARNING_FG;
        case IUI_TONE_DANGER:  return IUI_TOK_DANGER_FG;
        case IUI_TONE_MUTED:   return IUI_TOK_FG_SECONDARY;
        case IUI_TONE_DEFAULT:
        default:               return IUI_TOK_FG_PRIMARY;
    }
}

static iui_rgba_t tone_color_resolved(const iui_tokens_t *tok, iui_tone_t tone) {
    if (!tok) return iui_rgba(0.22f, 0.74f, 0.97f, 1.0f);
    switch (tone) {
        case IUI_TONE_SUCCESS: return tok->success_fg;
        case IUI_TONE_WARNING: return tok->warning_fg;
        case IUI_TONE_DANGER:  return tok->danger_fg;
        case IUI_TONE_MUTED:   return tok->fg_secondary;
        case IUI_TONE_ACCENT:
        case IUI_TONE_DEFAULT:
        default:               return tok->accent;
    }
}

static iui_node_t find_win_root_for_node(const iui_ctx_t *ctx, iui_node_t node) {
    iui_node_t cur = node;
    while (!iui_node_is_null(cur)) {
        iui_node_t p = iui_node_parent(ctx, cur);
        if (iui_node_is_null(p)) return cur;
        cur = p;
    }
    return IUI_NODE_NULL;
}

static iui_node_t find_portal_root_for_node(const iui_ctx_t *ctx, iui_node_t node) {
    iui_node_t cur = node;
    uint32_t guard = 0u;
    while (!iui_node_is_null(cur) && guard++ < 256u) {
        if (iui_node_is_portal_root(ctx, cur)) return cur;
        cur = iui_node_parent(ctx, cur);
    }
    return find_win_root_for_node(ctx, node);
}

static iui_rect_t portal_bounds_for_node(const iui_ctx_t *ctx, iui_win_t win, iui_node_t proot) {
    if (ctx && iui_node_is_alive(ctx, proot)) {
        iui_rect_t pr = iui_node_rect(ctx, proot);
        if (pr.w >= 1.0f && pr.h >= 1.0f) return pr;
    }
    float ww = 800.0f, wh = 600.0f;
    if (ctx && !iui_win_is_null(win)) iui_win_size(ctx, win, &ww, &wh);
    iui_rect_t r = { 0.0f, 0.0f, ww, wh };
    return r;
}

static iui_win_t find_win_handle_for_node(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return IUI_WIN_NULL;
    uint32_t widx = ctx->nodes.window_idx[idx];
    if (widx >= ctx->wins.count || !ctx->wins.alive[widx]) return IUI_WIN_NULL;
    iui_win_t w = { iui_handle_make(widx, ctx->wins.generation[widx]) };
    return w;
}

static bool node_is_descendant_of(const iui_ctx_t *ctx, iui_node_t node, iui_node_t anc) {
    iui_node_t cur = node;
    while (!iui_node_is_null(cur)) {
        if (iui_node_eq(cur, anc)) return true;
        cur = iui_node_parent(ctx, cur);
    }
    return false;
}

static void ovl_set_open(iui_ctx_t *ctx, iui_overlay_layer_t layer, bool *counted, bool open) {
    if (!ctx || !counted || (uint32_t)layer >= (uint32_t)IUI_OVL_COUNT) return;
    if (open && !*counted) {
        ctx->overlay_open[layer]++;
        *counted = true;
    } else if (!open && *counted) {
        if (ctx->overlay_open[layer] > 0u) ctx->overlay_open[layer]--;
        *counted = false;
    }
}

static bool ovl_higher_open(const iui_ctx_t *ctx, iui_overlay_layer_t my_layer) {
    if (!ctx) return false;
    for (uint32_t i = 0u; i < (uint32_t)my_layer; i++) {
        if (ctx->overlay_open[i] > 0u) return true;
    }
    return false;
}

/* ==================== 1. Icon Button ==================== */

iui_node_t iui_build_icon_button(iui_ctx_t *ctx, const iui_icon_btn_t *spec) {
    iui_btn_t bs;
    memset(&bs, 0, sizeof(bs));
    bs.icon       = spec ? spec->icon : IUI_ICON_NONE;
    bs.a11y_label = (spec && spec->a11y_label && spec->a11y_label[0]) ? spec->a11y_label : "Action";
    bs.variant    = spec ? spec->variant : IUI_BTN_SURFACE;
    bs.disabled   = spec ? spec->disabled : false;
    bs.on_click   = spec ? spec->on_click : NULL;
    bs.ud         = spec ? spec->ud : NULL;
    bs.show_from_bp  = spec ? spec->show_from_bp : IUI_BP_ANY;
    bs.show_until_bp = spec ? spec->show_until_bp : IUI_BP_ANY;
    iui_node_t btn = iui_build_button(ctx, &bs);
    uint32_t idx = 0u;
    if (iui_node_resolve(ctx, btn, &idx)) {
        iui_lh_set_pad(&ctx->nodes.layout_hot[idx], iui_pad_rem(0.45f));
        iui_layout_ext_t *ilx = iui_node_layout_ext_ensure(ctx, idx);
        if (ilx) {
            ilx->min_w = iui_rem(2.35f);
            ilx->min_h = iui_rem(2.35f);
        }
        if (spec && spec->tooltip) iui_a11y_set_description(ctx, btn, spec->tooltip);
        iui_node_mark_dirty(ctx, btn, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
    }
    return btn;
}

/* ==================== 2. Semantic Badge ==================== */

typedef struct {
    iui_node_t pill_node;
    iui_node_t text_node;
    iui_sig_t  tone_sig;
} iui_badge_rt_t;

static void iui_badge_sync_tone(iui_ctx_t *ctx, void *ud) {
    iui_badge_rt_t *rt = (iui_badge_rt_t *)ud;
    iui_tone_t tone = (iui_tone_t)iui_sig_get_i32(ctx, rt->tone_sig);
    iui_node_set_bg_tok(ctx, rt->pill_node,
                        (tone == IUI_TONE_ACCENT) ? IUI_TOK_SURFACE_TINTED : IUI_TOK_SURFACE_ELEVATED);
    iui_node_set_fg_tok(ctx, rt->text_node, tone_fg_tok(tone));
}

iui_node_t iui_build_badge(iui_ctx_t *ctx, const iui_badge_t *spec) {
    iui_tone_t tone = spec ? spec->tone : IUI_TONE_DEFAULT;
    if (spec && !iui_sig_is_null(spec->tone_sig)) {
        tone = (iui_tone_t)iui_sig_get_i32(ctx, spec->tone_sig);
    }
    iui_node_t pill = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                    .pad = iui_pad_xy_rem(0.26f, 0.12f), .no_shrink = true,
                    .show_from_bp  = spec ? spec->show_from_bp : IUI_BP_ANY,
                    .show_until_bp = spec ? spec->show_until_bp : IUI_BP_ANY },
        .style  = { .bg_tok = (tone == IUI_TONE_ACCENT) ? IUI_TOK_SURFACE_TINTED : IUI_TOK_SURFACE_ELEVATED,
                    .border_tok = IUI_TOK_NONE, .border_w = 0.0f, .radius_rem = 0.45f, .inner_rim = 0.08f },
    });
    if (iui_node_is_null(pill)) return pill;
    iui_color_tok_t ftok = tone_fg_tok(tone);
    iui_builder_push(ctx, pill);
    iui_node_t btxt = IUI_NODE_NULL;
    iui_sig_t lbl_sig = IUI_SIG_NULL;
    if (spec && !iui_sig_is_null(spec->label_sig))      lbl_sig = spec->label_sig;
    else if (spec && !iui_sig_is_null(spec->text_sig))  lbl_sig = spec->text_sig;
    if (!iui_sig_is_null(lbl_sig)) {
        btxt = iui_build_text_bind(ctx, lbl_sig, &(iui_text_t){
            .role = IUI_TYPE_SMALL, .fg_tok = ftok, .no_shrink = true, .non_selectable = true
        });
    } else {
        btxt = iui_build_text(ctx, (spec && spec->text) ? spec->text : "", &(iui_text_t){
            .role = IUI_TYPE_SMALL, .fg_tok = ftok, .no_shrink = true, .non_selectable = true
        });
    }
    iui_builder_pop(ctx);
    if (spec && !iui_sig_is_null(spec->tone_sig)) {
        iui_badge_rt_t *rt = (iui_badge_rt_t *)iui_scope_alloc(ctx, sizeof(iui_badge_rt_t));
        if (rt) {
            rt->pill_node = pill;
            rt->text_node = btxt;
            rt->tone_sig  = spec->tone_sig;
            iui_effect_create(ctx, iui_badge_sync_tone, rt);
        }
    }
    ctx->build_last = pill;
    return pill;
}

/* ==================== 3. Wrapping Chip Flow ==================== */

typedef struct {
    iui_alloc_t alloc;
    iui_sig_t   active_sig;
    iui_node_t *chips;
    iui_node_t *lbls;
    uint32_t    count;
    void      (*on_select)(iui_ctx_t *ctx, int32_t index, void *ud);
    void       *ud;
} iui_chip_rt_t;

typedef struct {
    iui_alloc_t    alloc;
    iui_chip_rt_t *rt;
    int32_t        idx;
} iui_chip_item_ud_t;

static void iui_chip_cleanup(void *ud) {
    iui_chip_rt_t *rt = (iui_chip_rt_t *)ud;
    if (!rt) return;
    iui_alloc_t a = rt->alloc;
    iui_mem_free(&a, rt->chips);
    iui_mem_free(&a, rt->lbls);
    iui_mem_free(&a, rt);
}

static void iui_chip_item_free(void *ud) {
    iui_chip_item_ud_t *ci = (iui_chip_item_ud_t *)ud;
    if (!ci) return;
    iui_alloc_t a = ci->alloc;
    iui_mem_free(&a, ci);
}

static void iui_chip_sync_effect(iui_ctx_t *ctx, void *ud) {
    iui_chip_rt_t *rt = (iui_chip_rt_t *)ud;
    int32_t cur = iui_sig_is_null(rt->active_sig) ? -1 : iui_sig_get_i32(ctx, rt->active_sig);
    for (uint32_t i = 0u; i < rt->count; i++) {
        bool sel = ((int32_t)i == cur);
        uint32_t cidx = 0u;
        if (iui_node_resolve(ctx, rt->chips[i], &cidx)) {
            ctx->nodes.style_hot[cidx].bg_kind     = (uint8_t)IUI_BG_SOLID;
            ctx->nodes.style_hot[cidx].bg_tok      = (uint8_t)(sel ? IUI_TOK_FG_PRIMARY : IUI_TOK_SURFACE_ELEVATED);
            ctx->nodes.style_hot[cidx].elev        = (uint8_t)(sel ? IUI_ELEV_1 : IUI_ELEV_0);
            ctx->nodes.style_hot[cidx].inner_rim_q = (uint8_t)(sel ? 14u : 24u);
            if (sel) ctx->nodes.style_hot[cidx].flags |= IUI_SH_TACTILE_SHEEN;
            else     ctx->nodes.style_hot[cidx].flags &= (uint8_t)~IUI_SH_TACTILE_SHEEN;
            iui_node_mark_dirty(ctx, rt->chips[i], IUI_DIRTY_PAINT);
        }
        iui_node_set_text_style(ctx, rt->lbls[i], IUI_TYPE_SMALL,
                                sel ? IUI_TOK_SURFACE_BASE : IUI_TOK_FG_PRIMARY, iui_rgba(0, 0, 0, 0), false);
        iui_a11y_set_states(ctx, rt->chips[i], IUI_A11Y_STATE_PRESSED, sel);
    }
}

static void iui_chip_on_click(iui_ev_t *ev, void *ud) {
    iui_chip_item_ud_t *ci = (iui_chip_item_ud_t *)ud;
    if (!iui_sig_is_null(ci->rt->active_sig)) {
        iui_sig_set_i32(ev->ctx, ci->rt->active_sig, ci->idx);
    }
    if (ci->rt->on_select) ci->rt->on_select(ev->ctx, ci->idx, ci->rt->ud);
}

iui_node_t iui_build_chip_flow(iui_ctx_t *ctx, const iui_chip_flow_t *spec) {
    iui_node_t row = iui_build_row(ctx, &(iui_row_t){
        .gap = iui_rem(0.45f), .wrap = true, .w = iui_pct(100.0f),
    });
    if (!spec || spec->count == 0u || iui_node_is_null(row)) return row;

    iui_chip_rt_t *rt = (iui_chip_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_chip_rt_t));
    if (!rt) return row;
    rt->alloc      = ctx->alloc;
    rt->active_sig = spec->active_sig;
    rt->count      = spec->count;
    rt->on_select  = spec->on_select;
    rt->ud         = spec->ud;
    rt->chips      = (iui_node_t *)iui_mem_calloc(&ctx->alloc, spec->count, sizeof(iui_node_t));
    rt->lbls       = (iui_node_t *)iui_mem_calloc(&ctx->alloc, spec->count, sizeof(iui_node_t));

    iui_builder_push(ctx, row);
    for (uint32_t i = 0u; i < spec->count; i++) {
        const char *lbl = spec->labels[i] ? spec->labels[i] : "Chip";
        iui_node_t c = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                        .pad = iui_pad_xy_rem(0.75f, 0.35f), .min_w = iui_rem(2.2f), .min_h = iui_rem(2.15f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 1.0f, .inner_rim = 0.095f },
            .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = lbl,
        });
        uint32_t cidx = 0u;
        if (iui_node_resolve(ctx, c, &cidx)) ctx->nodes.style_hot[cidx].cursor = (uint8_t)IUI_CURSOR_POINTER;
        iui_a11y_set_states(ctx, c, IUI_A11Y_STATE_FOCUSABLE, true);
        iui_builder_push(ctx, c);
        iui_node_t t = iui_build_text(ctx, lbl, &(iui_text_t){
            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .non_selectable = true
        });
        iui_builder_pop(ctx);
        rt->chips[i] = c;
        rt->lbls[i]  = t;

        iui_chip_item_ud_t *ci = (iui_chip_item_ud_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_chip_item_ud_t));
        if (ci) {
            ci->alloc = ctx->alloc;
            ci->rt    = rt;
            ci->idx   = (int32_t)i;
            iui_on_cleanup(ctx, iui_chip_item_free, ci);
            iui_node_on(ctx, c, IUI_EV_CLICK, false, iui_chip_on_click, ci);
        }
    }
    iui_builder_pop(ctx);

    iui_on_cleanup(ctx, iui_chip_cleanup, rt);
    if (!iui_sig_is_null(rt->active_sig)) {
        iui_effect_create(ctx, iui_chip_sync_effect, rt);
    }
    ctx->build_last = row;
    return row;
}

/* ==================== 4. Spring Checkbox ==================== */

typedef struct {
    iui_alloc_t alloc;
    iui_node_t  root;
    iui_node_t  box;
    iui_node_t  check_icon;
    iui_sig_t   checked;
    bool        disabled;
    bool        initialized;
    bool        last_on;
    void      (*on_change)(iui_ctx_t *ctx, bool checked, void *ud);
    void       *ud;
} iui_cb_rt_t;

static void iui_cb_cleanup(void *ud) {
    iui_cb_rt_t *rt = (iui_cb_rt_t *)ud;
    if (!rt) return;
    iui_alloc_t a = rt->alloc;
    iui_mem_free(&a, rt);
}

static void iui_cb_sync(iui_ctx_t *ctx, void *ud) {
    iui_cb_rt_t *rt = (iui_cb_rt_t *)ud;
    bool on = !iui_sig_is_null(rt->checked) && iui_sig_get_bool(ctx, rt->checked);
    iui_node_set_bg_tok(ctx, rt->box, on ? IUI_TOK_ACCENT : IUI_TOK_SURFACE_ELEVATED);
    iui_a11y_set_states(ctx, rt->root, IUI_A11Y_STATE_CHECKED, on);
    if (!rt->initialized) {
        rt->initialized = true;
        rt->last_on     = on;
        iui_node_set_opacity(ctx, rt->check_icon, on ? 1.0f : 0.0f);
        iui_affine2d_t tf = iui_affine_identity();
        tf.sx = on ? 1.0f : 0.4f;
        tf.sy = on ? 1.0f : 0.4f;
        iui_node_set_transform(ctx, rt->check_icon, tf);
    } else if (on != rt->last_on) {
        rt->last_on = on;
        if (on) {
            iui_node_set_opacity(ctx, rt->check_icon, 1.0f);
            iui_affine2d_t tf = iui_affine_identity();
            tf.sx = 0.4f;
            tf.sy = 0.4f;
            iui_node_set_transform(ctx, rt->check_icon, tf);
            iui_spring_node(ctx, rt->check_icon, IUI_ANIM_PROP_SX, 1.0f, iui_spring_snappy());
            iui_spring_node(ctx, rt->check_icon, IUI_ANIM_PROP_SY, 1.0f, iui_spring_snappy());
        } else {
            /* Hide ACCENT_ON check ink immediately when box flips to SURFACE_ELEVATED (WCAG 1.4.11) */
            iui_node_set_opacity(ctx, rt->check_icon, 0.0f);
            iui_affine2d_t tf = iui_affine_identity();
            tf.sx = 0.4f;
            tf.sy = 0.4f;
            iui_node_set_transform(ctx, rt->check_icon, tf);
        }
    }
}

static void iui_cb_toggle(iui_ev_t *ev, void *ud) {
    iui_cb_rt_t *rt = (iui_cb_rt_t *)ud;
    if (rt->disabled || iui_sig_is_null(rt->checked)) return;
    bool nxt = !iui_sig_get_bool(ev->ctx, rt->checked);
    iui_sig_set_bool(ev->ctx, rt->checked, nxt);
    if (rt->on_change) rt->on_change(ev->ctx, nxt, rt->ud);
}

iui_node_t iui_build_checkbox(iui_ctx_t *ctx, const iui_checkbox_t *spec) {
    const char *lbl = (spec && spec->label) ? spec->label : "Checkbox";
    iui_node_t row = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .gap = iui_rem(0.6f),
                    .pad = iui_pad_xy_rem(0.35f, 0.25f), .min_w = iui_rem(2.35f), .min_h = iui_rem(2.25f) },
        .style  = { .opacity = (spec && spec->disabled) ? 0.55f : 1.0f },
        .role   = IUI_A11Y_ROLE_CHECKBOX, .a11y_label = lbl,
    });
    if (iui_node_is_null(row)) return row;
    uint32_t ridx = 0u;
    if (iui_node_resolve(ctx, row, &ridx)) {
        ctx->nodes.style_hot[ridx].cursor = (uint8_t)((spec && spec->disabled) ? IUI_CURSOR_NOT_ALLOWED : IUI_CURSOR_POINTER);
    }
    iui_a11y_set_states(ctx, row, IUI_A11Y_STATE_FOCUSABLE, !(spec && spec->disabled));
    if (spec && spec->disabled) iui_a11y_set_states(ctx, row, IUI_A11Y_STATE_DISABLED, true);

    iui_builder_push(ctx, row);
    iui_node_t box = iui_build_box(ctx, &(iui_box_t){
        .layout = { .w = iui_rem(1.35f), .h = iui_rem(1.35f), .align_x = IUI_CENTER, .align_y = IUI_CENTER },
        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_STRONG,
                    .border_w = 1.5f, .radius_rem = 0.3f },
    });
    uint32_t bidx_cb = 0u;
    if (iui_node_resolve(ctx, box, &bidx_cb)) ctx->nodes.layout_hot[bidx_cb].flex_shrink = 0.0f;
    iui_builder_push(ctx, box);
    iui_node_t ic = iui_build_icon(ctx, IUI_ICON_CHECK, &(iui_icon_spec_t){ .size_rem = 0.9f, .fg_tok = IUI_TOK_ACCENT_ON });
    iui_builder_pop(ctx);

    iui_builder_push(ctx, iui_build_col(ctx, &(iui_col_t){ .gap = iui_rem(0.1f) }));
    iui_build_text(ctx, lbl, &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
    if (spec && spec->sublabel && spec->sublabel[0]) {
        iui_build_text(ctx, spec->sublabel, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
    }
    iui_builder_pop(ctx);
    iui_builder_pop(ctx);

    iui_cb_rt_t *rt = (iui_cb_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_cb_rt_t));
    if (rt) {
        rt->alloc      = ctx->alloc;
        rt->root       = row;
        rt->box        = box;
        rt->check_icon = ic;
        rt->checked    = spec ? spec->checked : IUI_SIG_NULL;
        rt->disabled   = spec ? spec->disabled : false;
        rt->on_change  = spec ? spec->on_change : NULL;
        rt->ud         = spec ? spec->ud : NULL;
        iui_on_cleanup(ctx, iui_cb_cleanup, rt);
        iui_effect_create(ctx, iui_cb_sync, rt);
        iui_node_on(ctx, row, IUI_EV_CLICK, false, iui_cb_toggle, rt);
    }
    ctx->build_last = row;
    return row;
}

/* ==================== 5. Spring Toggle Switch ==================== */

typedef struct {
    iui_alloc_t alloc;
    iui_node_t  root;
    iui_node_t  track;
    iui_node_t  thumb;
    iui_sig_t   checked;
    bool        disabled;
    bool        initialized;
    bool        last_on;
    void      (*on_change)(iui_ctx_t *ctx, bool checked, void *ud);
    void       *ud;
} iui_sw_rt_t;

static void iui_sw_cleanup(void *ud) {
    iui_sw_rt_t *rt = (iui_sw_rt_t *)ud;
    if (!rt) return;
    iui_alloc_t a = rt->alloc;
    iui_mem_free(&a, rt);
}

static void iui_sw_sync(iui_ctx_t *ctx, void *ud) {
    iui_sw_rt_t *rt = (iui_sw_rt_t *)ud;
    bool on = !iui_sig_is_null(rt->checked) && iui_sig_get_bool(ctx, rt->checked);
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (on) {
        iui_node_set_bg_tok(ctx, rt->track, IUI_TOK_ACCENT);
        iui_node_set_bg_tok(ctx, rt->thumb, IUI_TOK_ACCENT_ON);
    } else {
        /* Calibrated OFF track: visible cool slate (>= 3.1:1 in Light) + crisp pure-white tactile thumb */
        iui_rgba_t off_track = (tok && !tok->is_dark)
                             ? iui_rgba_hex("#7f8c9e", 1.0f)
                             : iui_rgba_hex("#2e3645", 1.0f);
        iui_rgba_t off_thumb = iui_rgba(0.988f, 0.992f, 1.0f, 1.0f);
        iui_node_set_bg_color(ctx, rt->track, off_track);
        iui_node_set_bg_color(ctx, rt->thumb, off_thumb);
    }
    iui_a11y_set_states(ctx, rt->root, IUI_A11Y_STATE_CHECKED, on);
    float slide_px = on ? (ctx->tokens.rem_px * 1.15f) : 0.0f;
    if (!rt->initialized) {
        rt->initialized = true;
        rt->last_on     = on;
        iui_affine2d_t tf = iui_affine_identity();
        tf.tx = slide_px;
        iui_node_set_transform(ctx, rt->thumb, tf);
    } else if (on != rt->last_on) {
        rt->last_on = on;
        /* Paint-only GPU spring translation: 0 layout passes! */
        iui_spring_node(ctx, rt->thumb, IUI_ANIM_PROP_TX, slide_px, iui_spring_snappy());
    } else {
        iui_affine2d_t tf = iui_affine_identity();
        tf.tx = slide_px;
        iui_node_set_transform(ctx, rt->thumb, tf);
    }
}

static void iui_sw_toggle(iui_ev_t *ev, void *ud) {
    iui_sw_rt_t *rt = (iui_sw_rt_t *)ud;
    if (rt->disabled || iui_sig_is_null(rt->checked)) return;
    bool nxt = !iui_sig_get_bool(ev->ctx, rt->checked);
    iui_sig_set_bool(ev->ctx, rt->checked, nxt);
    if (rt->on_change) rt->on_change(ev->ctx, nxt, rt->ud);
}

iui_node_t iui_build_switch(iui_ctx_t *ctx, const iui_switch_t *spec) {
    const char *lbl = (spec && spec->label) ? spec->label : "Switch";
    iui_node_t row = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                    .gap = iui_rem(0.75f), .pad = iui_pad_xy_rem(0.35f, 0.3f),
                    .w = iui_pct(100.0f), .min_h = iui_rem(2.35f) },
        .style  = { .opacity = (spec && spec->disabled) ? 0.55f : 1.0f },
        .role   = IUI_A11Y_ROLE_SWITCH, .a11y_label = lbl,
    });
    if (iui_node_is_null(row)) return row;
    uint32_t ridx = 0u;
    if (iui_node_resolve(ctx, row, &ridx)) {
        ctx->nodes.style_hot[ridx].cursor = (uint8_t)((spec && spec->disabled) ? IUI_CURSOR_NOT_ALLOWED : IUI_CURSOR_POINTER);
    }
    iui_a11y_set_states(ctx, row, IUI_A11Y_STATE_FOCUSABLE, !(spec && spec->disabled));
    if (spec && spec->disabled) iui_a11y_set_states(ctx, row, IUI_A11Y_STATE_DISABLED, true);

    iui_builder_push(ctx, row);
    iui_node_t lcol = iui_build_col(ctx, &(iui_col_t){ .gap = iui_rem(0.1f) });
    uint32_t lcidx = 0u;
    if (iui_node_resolve(ctx, lcol, &lcidx)) ctx->nodes.layout_hot[lcidx].flex_grow = 1.0f;
    iui_builder_push(ctx, lcol);
    iui_build_text(ctx, lbl, &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
    if (spec && spec->sublabel && spec->sublabel[0]) {
        iui_build_text(ctx, spec->sublabel, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
    }
    iui_builder_pop(ctx);

    iui_node_t track = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .pad = iui_pad_rem(0.2f),
                    .w = iui_rem(2.75f), .h = iui_rem(1.55f) },
        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.8f, .inner_rim = 0.07f },
    });
    uint32_t tidx_sw = 0u;
    if (iui_node_resolve(ctx, track, &tidx_sw)) ctx->nodes.layout_hot[tidx_sw].flex_shrink = 0.0f;
    iui_builder_push(ctx, track);
    iui_node_t thumb = iui_build_box(ctx, &(iui_box_t){
        .layout = { .w = iui_rem(1.15f), .h = iui_rem(1.15f) },
        .style  = { .bg_tok = IUI_TOK_FG_PRIMARY, .radius_rem = 0.6f, .elev = IUI_ELEV_1,
                    .inner_rim = 0.08f, .tactile_sheen = true },
    });
    iui_builder_pop(ctx);
    iui_builder_pop(ctx);

    iui_sw_rt_t *rt = (iui_sw_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_sw_rt_t));
    if (rt) {
        rt->alloc     = ctx->alloc;
        rt->root      = row;
        rt->track     = track;
        rt->thumb     = thumb;
        rt->checked   = spec ? spec->checked : IUI_SIG_NULL;
        rt->disabled  = spec ? spec->disabled : false;
        rt->on_change = spec ? spec->on_change : NULL;
        rt->ud        = spec ? spec->ud : NULL;
        iui_on_cleanup(ctx, iui_sw_cleanup, rt);
        iui_effect_create(ctx, iui_sw_sync, rt);
        iui_node_on(ctx, row, IUI_EV_CLICK, false, iui_sw_toggle, rt);
    }
    ctx->build_last = row;
    return row;
}

/* ==================== 6. Radio Group ==================== */

typedef struct {
    iui_alloc_t alloc;
    iui_sig_t   selected;
    int32_t     local_selected;
    iui_node_t *rows;
    iui_node_t *dots;
    uint32_t    count;
    void      (*on_change)(iui_ctx_t *ctx, int32_t idx, void *ud);
    void       *ud;
} iui_radio_rt_t;

typedef struct {
    iui_alloc_t     alloc;
    iui_radio_rt_t *rt;
    int32_t         idx;
} iui_radio_item_ud_t;

static void iui_radio_cleanup(void *ud) {
    iui_radio_rt_t *rt = (iui_radio_rt_t *)ud;
    if (!rt) return;
    iui_alloc_t a = rt->alloc;
    iui_mem_free(&a, rt->rows);
    iui_mem_free(&a, rt->dots);
    iui_mem_free(&a, rt);
}

static void iui_radio_item_free(void *ud) {
    iui_radio_item_ud_t *it = (iui_radio_item_ud_t *)ud;
    if (!it) return;
    iui_alloc_t a = it->alloc;
    iui_mem_free(&a, it);
}

static void iui_radio_sync(iui_ctx_t *ctx, void *ud) {
    iui_radio_rt_t *rt = (iui_radio_rt_t *)ud;
    int32_t sel = iui_sig_is_null(rt->selected) ? rt->local_selected : iui_sig_get_i32(ctx, rt->selected);
    int32_t tab_stop = (sel >= 0 && (uint32_t)sel < rt->count) ? sel : 0;
    for (uint32_t i = 0u; i < rt->count; i++) {
        bool on      = ((int32_t)i == sel);
        bool is_stop = ((int32_t)i == tab_stop);
        iui_a11y_set_states(ctx, rt->rows[i], IUI_A11Y_STATE_CHECKED, on);
        iui_a11y_set_states(ctx, rt->rows[i], IUI_A11Y_STATE_ROVING_SKIP, !is_stop);
        iui_node_set_opacity(ctx, rt->dots[i], on ? 1.0f : 0.0f);
    }
}

static void iui_radio_pick(iui_ctx_t *ctx, iui_radio_rt_t *rt, int32_t idx) {
    if (idx < 0 || (uint32_t)idx >= rt->count) return;
    rt->local_selected = idx;
    if (!iui_sig_is_null(rt->selected)) iui_sig_set_i32(ctx, rt->selected, idx);
    else iui_radio_sync(ctx, rt);
    if (rt->on_change) rt->on_change(ctx, idx, rt->ud);
}

static void iui_radio_on_click(iui_ev_t *ev, void *ud) {
    iui_radio_item_ud_t *it = (iui_radio_item_ud_t *)ud;
    iui_radio_pick(ev->ctx, it->rt, it->idx);
}

static void iui_radio_on_key(iui_ev_t *ev, void *ud) {
    iui_radio_item_ud_t *it = (iui_radio_item_ud_t *)ud;
    if (it->rt->count == 0u) return;
    int32_t nxt = it->idx;
    if (ev->key == IUI_KEY_DOWN || ev->key == IUI_KEY_RIGHT) nxt = (it->idx + 1) % (int32_t)it->rt->count;
    else if (ev->key == IUI_KEY_UP || ev->key == IUI_KEY_LEFT) nxt = (it->idx - 1 + (int32_t)it->rt->count) % (int32_t)it->rt->count;
    else if (ev->key == IUI_KEY_HOME) nxt = 0;
    else if (ev->key == IUI_KEY_END)  nxt = (int32_t)it->rt->count - 1;
    else return;
    iui_radio_pick(ev->ctx, it->rt, nxt);
    iui_focus_set(ev->ctx, it->rt->rows[nxt]);
    ev->prevent_default = true;
}

iui_node_t iui_build_radio_group(iui_ctx_t *ctx, const iui_radio_group_t *spec) {
    iui_node_t grp = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = (spec && spec->horizontal) ? IUI_DIR_ROW : IUI_DIR_COL,
                    .wrap = (spec && spec->horizontal), .gap = iui_rem(0.45f), .w = iui_pct(100.0f) },
        .role   = IUI_A11Y_ROLE_GROUP,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label : "Radio group",
    });
    if (!spec || spec->count == 0u || iui_node_is_null(grp)) return grp;

    iui_radio_rt_t *rt = (iui_radio_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_radio_rt_t));
    if (!rt) return grp;
    rt->alloc     = ctx->alloc;
    rt->selected  = spec->selected;
    rt->count     = spec->count;
    rt->on_change = spec->on_change;
    rt->ud        = spec->ud;
    rt->rows      = (iui_node_t *)iui_mem_calloc(&ctx->alloc, spec->count, sizeof(iui_node_t));
    rt->dots      = (iui_node_t *)iui_mem_calloc(&ctx->alloc, spec->count, sizeof(iui_node_t));

    iui_builder_push(ctx, grp);
    for (uint32_t i = 0u; i < spec->count; i++) {
        const char *lbl = spec->options[i] ? spec->options[i] : "Option";
        iui_node_t r = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .gap = iui_rem(0.5f),
                        .pad = iui_pad_xy_rem(0.4f, 0.25f), .min_w = iui_rem(2.35f), .min_h = iui_rem(2.2f) },
            .role   = IUI_A11Y_ROLE_RADIO, .a11y_label = lbl,
        });
        uint32_t ridx = 0u;
        if (iui_node_resolve(ctx, r, &ridx)) ctx->nodes.style_hot[ridx].cursor = (uint8_t)IUI_CURSOR_POINTER;
        iui_a11y_set_states(ctx, r, IUI_A11Y_STATE_FOCUSABLE, true);
        iui_builder_push(ctx, r);
        iui_node_t ring = iui_build_box(ctx, &(iui_box_t){
            .layout = { .w = iui_rem(1.25f), .h = iui_rem(1.25f), .align_x = IUI_CENTER, .align_y = IUI_CENTER },
            .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_STRONG,
                        .border_w = 1.5f, .radius_rem = 0.65f },
        });
        iui_builder_push(ctx, ring);
        iui_node_t dot = iui_build_box(ctx, &(iui_box_t){
            .layout = { .w = iui_rem(0.62f), .h = iui_rem(0.62f) },
            .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.35f },
        });
        iui_builder_pop(ctx);
        iui_build_text(ctx, lbl, &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY });
        iui_builder_pop(ctx);

        rt->rows[i] = r;
        rt->dots[i] = dot;
        iui_radio_item_ud_t *it = (iui_radio_item_ud_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_radio_item_ud_t));
        if (it) {
            it->alloc = ctx->alloc;
            it->rt    = rt;
            it->idx   = (int32_t)i;
            iui_on_cleanup(ctx, iui_radio_item_free, it);
            iui_node_on(ctx, r, IUI_EV_CLICK,    false, iui_radio_on_click, it);
            iui_node_on(ctx, r, IUI_EV_KEY_DOWN, false, iui_radio_on_key,   it);
        }
    }
    iui_builder_pop(ctx);

    iui_on_cleanup(ctx, iui_radio_cleanup, rt);
    iui_effect_create(ctx, iui_radio_sync, rt);
    ctx->build_last = grp;
    return grp;
}

/* ==================== 7. Vertical Slider ==================== */

typedef struct {
    iui_alloc_t alloc;
    iui_node_t  track;
    iui_node_t  fill;
    iui_node_t  thumb;
    iui_node_t  val_txt;
    iui_sig_t   val_sig;
    float       min_v;
    float       max_v;
    float       step;
    float       norm;
    float       last_v;
    bool        has_last;
    bool        hovered;
    bool        dragging;
} iui_sv_rt_t;

static void iui_sv_free(void *ud) {
    iui_sv_rt_t *s = (iui_sv_rt_t *)ud;
    if (!s) return;
    iui_alloc_t a = s->alloc;
    iui_mem_free(&a, s);
}

static void iui_sv_sync_thumb(iui_ctx_t *ctx, iui_sv_rt_t *s) {
    uint32_t tidx = 0u;
    if (!ctx || !s || !iui_node_resolve(ctx, s->thumb, &tidx)) return;
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!tok) return;
    iui_style_t st = *iui_node_get_style(ctx, s->thumb);
    st.bg_kind         = IUI_BG_SOLID;
    st.bg_tok          = IUI_TOK_NONE;
    st.border_tok      = IUI_TOK_NONE;
    st.use_paint_slide = true;
    st.paint_slide_x   = 0.0f;
    st.paint_slide_y   = s->norm;
    st.inner_rim       = 0.24f;
    st.tactile_sheen   = true;
    if (s->dragging) {
        st.bg_color      = tok->accent_fg;
        st.border_color  = tok->is_dark ? iui_rgba_a(tok->fg_primary, 0.70f) : iui_rgba_a(tok->surface_card, 0.90f);
        st.border_w      = 1.5f;
        st.elev          = IUI_ELEV_2;
        st.transform     = iui_affine_identity();
        st.transform.sx  = 1.14f;
        st.transform.sy  = 1.14f;
        st.has_transform = true;
    } else if (s->hovered) {
        st.bg_color      = tok->accent_fg;
        st.border_color  = tok->is_dark ? iui_rgba_a(tok->fg_primary, 0.45f) : iui_rgba_a(tok->surface_card, 0.85f);
        st.border_w      = 1.0f;
        st.elev          = IUI_ELEV_2;
        st.transform     = iui_affine_identity();
        st.transform.sx  = 1.08f;
        st.transform.sy  = 1.08f;
        st.has_transform = true;
    } else {
        st.bg_color      = tok->accent;
        st.border_w      = 0.0f;
        st.elev          = IUI_ELEV_1;
        st.transform     = iui_affine_identity();
        st.has_transform = false;
    }
    iui_node_set_style(ctx, s->thumb, &st);
}

static void iui_sv_sync(iui_ctx_t *ctx, void *ud) {
    iui_sv_rt_t *s = (iui_sv_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    float v = iui_sig_get_f32(ctx, s->val_sig);
    if (!s->has_last || fabsf(v - s->last_v) > 1e-6f) {
        s->has_last = true;
        s->last_v   = v;
        float norm = (s->max_v > s->min_v) ? iui_clampf((v - s->min_v) / (s->max_v - s->min_v), 0.0f, 1.0f) : 0.0f;
        s->norm = norm;
        /* Pure paint-only vertical fill modulation: 0 layout passes, 100% resize-proof! */
        uint32_t fidx = 0u;
        if (iui_node_resolve(ctx, s->fill, &fidx)) {
            iui_style_t fst = *iui_node_get_style(ctx, s->fill);
            fst.use_paint_frac    = true;
            fst.paint_from_bottom = true;
            fst.paint_w_frac      = 1.0f;
            fst.paint_h_frac      = norm;
            iui_node_set_style(ctx, s->fill, &fst);
        }
        if (iui_node_is_alive(ctx, s->val_txt)) {
            char buf[32];
            if (fabsf(s->min_v) < 1e-4f && fabsf(s->max_v - 1.0f) < 1e-4f) {
                snprintf(buf, sizeof(buf), "%d%%", (int)floorf(v * 100.0f + 0.5f));
            } else {
                snprintf(buf, sizeof(buf), "%.0f", (double)v);
            }
            iui_node_set_text_paint_only(ctx, s->val_txt, buf);
        }
        iui_a11y_set_value_range(ctx, s->track, v, s->min_v, s->max_v);
    }
    iui_sv_sync_thumb(ctx, s);
}

static void iui_sv_apply_y(iui_ev_t *ev, iui_sv_rt_t *s) {
    iui_rect_t r = iui_node_rect(ev->ctx, s->track);
    if (r.h <= 1.0f) return;
    float thumb_r = 0.48f * ev->ctx->tokens.rem_px;
    float usable  = r.h - 2.0f * thumb_r;
    float norm;
    if (usable > 4.0f) {
        norm = iui_clampf(1.0f - (ev->y - (r.y + thumb_r)) / usable, 0.0f, 1.0f);
    } else {
        norm = iui_clampf(1.0f - (ev->y - r.y) / r.h, 0.0f, 1.0f);
    }
    iui_sig_set_f32(ev->ctx, s->val_sig, s->min_v + norm * (s->max_v - s->min_v));
}

static void iui_sv_enter(iui_ev_t *ev, void *ud) {
    iui_sv_rt_t *s = (iui_sv_rt_t *)ud;
    s->hovered = true;
    iui_sv_sync_thumb(ev->ctx, s);
}

static void iui_sv_leave(iui_ev_t *ev, void *ud) {
    iui_sv_rt_t *s = (iui_sv_rt_t *)ud;
    s->hovered = false;
    iui_sv_sync_thumb(ev->ctx, s);
}

static void iui_sv_down(iui_ev_t *ev, void *ud) {
    iui_sv_rt_t *s = (iui_sv_rt_t *)ud;
    s->dragging = true;
    iui_pointer_capture(ev->ctx, s->track);
    iui_sv_sync_thumb(ev->ctx, s);
    iui_sv_apply_y(ev, s);
}

static void iui_sv_move(iui_ev_t *ev, void *ud) {
    iui_sv_rt_t *s = (iui_sv_rt_t *)ud;
    if (iui_node_eq(iui_pointer_captured_node(ev->ctx), s->track)) iui_sv_apply_y(ev, s);
}

static void iui_sv_up(iui_ev_t *ev, void *ud) {
    iui_sv_rt_t *s = (iui_sv_rt_t *)ud;
    if (iui_node_eq(iui_pointer_captured_node(ev->ctx), s->track)) iui_pointer_release(ev->ctx);
    if (s->dragging) {
        s->dragging = false;
        iui_sv_sync_thumb(ev->ctx, s);
    }
}

static void iui_sv_key(iui_ev_t *ev, void *ud) {
    iui_sv_rt_t *s = (iui_sv_rt_t *)ud;
    float cur = iui_sig_get_f32(ev->ctx, s->val_sig);
    float nxt = cur;
    if (ev->key == IUI_KEY_UP || ev->key == IUI_KEY_RIGHT)        nxt = cur + s->step;
    else if (ev->key == IUI_KEY_DOWN || ev->key == IUI_KEY_LEFT)  nxt = cur - s->step;
    else if (ev->key == IUI_KEY_HOME)                             nxt = s->min_v;
    else if (ev->key == IUI_KEY_END)                              nxt = s->max_v;
    else return;
    iui_sig_set_f32(ev->ctx, s->val_sig, iui_clampf(nxt, s->min_v, s->max_v));
    ev->prevent_default = true;
}

iui_node_t iui_build_slider_v(iui_ctx_t *ctx, const iui_slider_v_t *spec) {
    iui_node_t col = iui_build_col(ctx, &(iui_col_t){ .gap = iui_rem(0.30f), .align_x = IUI_CENTER });
    if (iui_node_is_null(col)) return col;
    iui_builder_push(ctx, col);
    iui_node_t val_txt = iui_build_text(ctx, "", &(iui_text_t){
        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .monospace = true, .fixed_box = true,
    });
    {
        uint32_t vidx = 0u;
        if (iui_node_resolve(ctx, val_txt, &vidx)) {
            iui_layout_ext_t *vlx = iui_node_layout_ext_ensure(ctx, vidx);
            if (vlx) vlx->min_w = iui_rem(3.0f);
        }
    }
    iui_node_t track = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_COL, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                    .w = iui_rem(2.15f), .min_w = iui_rem(2.15f),
                    .h = (spec && spec->h.unit != IUI_LEN_AUTO) ? spec->h : iui_rem(8.0f),
                    .min_h = iui_rem(4.0f) },
        .style  = { .bg_tok = IUI_TOK_NONE, .radius_rem = 0.50f },
        .role   = IUI_A11Y_ROLE_SLIDER,
        .a11y_label = (spec && spec->label) ? spec->label : "Vertical slider",
    });
    uint32_t tidx = 0u;
    if (iui_node_resolve(ctx, track, &tidx)) ctx->nodes.style_hot[tidx].cursor = (uint8_t)IUI_CURSOR_POINTER;
    iui_a11y_set_states(ctx, track, IUI_A11Y_STATE_FOCUSABLE, true);
    iui_builder_push(ctx, track);

    /* Substantial vertical pill rail + solid cyan fill modulated paint-only via use_paint_frac (0 layout!) */
    iui_node_t rail = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_COL, .align_y = IUI_END, .w = iui_rem(0.38f), .h = iui_pct(100.0f),
                    .clip_overflow = true },
        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.25f },
    });
    iui_node_set_pointer_events(ctx, rail, IUI_PE_NONE);
    iui_builder_push(ctx, rail);
    iui_node_t fill = iui_build_box(ctx, &(iui_box_t){
        .layout = { .w = iui_pct(100.0f), .h = iui_pct(100.0f) },
        .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.25f },
    });
    iui_node_set_pointer_events(ctx, fill, IUI_PE_NONE);
    iui_builder_pop(ctx);

    /* Out-of-flow vertical lane: thumb anchored at bottom, slid upward paint-only via paint_slide_y */
    iui_node_t lane = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_COL, .align_x = IUI_CENTER, .align_y = IUI_END,
                    .w = iui_pct(100.0f), .h = iui_pct(100.0f) },
        .style  = { .z_index = 2 },
    });
    {
        uint32_t lidx = 0u;
        if (iui_node_resolve(ctx, lane, &lidx)) {
            ctx->nodes.layout_hot[lidx].pos = (uint8_t)IUI_POS_ABSOLUTE;
            iui_layout_ext_t *llx = iui_node_layout_ext_ensure(ctx, lidx);
            if (llx) {
                llx->inset_x = iui_px(0.0f);
                llx->inset_y = iui_px(0.0f);
            }
        }
    }
    iui_node_set_pointer_events(ctx, lane, IUI_PE_NONE);
    iui_builder_push(ctx, lane);
    iui_node_t thumb = iui_build_box(ctx, &(iui_box_t){
        .layout = { .w = iui_rem(0.96f), .h = iui_rem(0.96f), .no_shrink = true },
        .style  = { .bg_tok = IUI_TOK_ACCENT, .border_tok = IUI_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.50f, .elev = IUI_ELEV_1,
                    .inner_rim = 0.24f, .tactile_sheen = true },
    });
    iui_node_set_pointer_events(ctx, thumb, IUI_PE_NONE);
    iui_builder_pop(ctx);

    iui_builder_pop(ctx);
    if (spec && spec->label) {
        iui_build_text(ctx, spec->label, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY });
    }
    iui_builder_pop(ctx);

    if (spec && !iui_sig_is_null(spec->value)) {
        iui_sv_rt_t *rt = (iui_sv_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_sv_rt_t));
        if (rt) {
            rt->alloc   = ctx->alloc;
            rt->track   = track;
            rt->fill    = fill;
            rt->thumb   = thumb;
            rt->val_txt = val_txt;
            rt->val_sig = spec->value;
            rt->min_v   = spec->min_val;
            rt->max_v   = spec->max_val > spec->min_val ? spec->max_val : 1.0f;
            rt->step    = spec->step > 0.0f ? spec->step : (rt->max_v - rt->min_v) * 0.05f;
            iui_on_cleanup(ctx, iui_sv_free, rt);
            iui_effect_create(ctx, iui_sv_sync, rt);
            iui_node_on(ctx, track, IUI_EV_POINTER_ENTER, false, iui_sv_enter, rt);
            iui_node_on(ctx, track, IUI_EV_POINTER_LEAVE, false, iui_sv_leave, rt);
            iui_node_on(ctx, track, IUI_EV_POINTER_DOWN,  false, iui_sv_down,  rt);
            iui_node_on(ctx, track, IUI_EV_POINTER_MOVE,  false, iui_sv_move,  rt);
            iui_node_on(ctx, track, IUI_EV_POINTER_UP,    false, iui_sv_up,    rt);
            iui_node_on(ctx, track, IUI_EV_KEY_DOWN,      false, iui_sv_key,   rt);
        }
    }
    ctx->build_last = track;
    return track;
}

/* ==================== 8. Tabs & 9. Segmented Control ==================== */

typedef struct {
    iui_alloc_t alloc;
    iui_sig_t   active;
    int32_t     local_active;
    iui_node_t *btns;
    iui_node_t *lbls;
    iui_node_t *bars;
    uint32_t    count;
    bool        segmented;
    void      (*on_change)(iui_ctx_t *ctx, int32_t index, void *ud);
    void       *ud;
} iui_tabs_rt_t;

typedef struct {
    iui_alloc_t    alloc;
    iui_tabs_rt_t *rt;
    int32_t        idx;
} iui_tab_item_ud_t;

static void iui_tabs_cleanup(void *ud) {
    iui_tabs_rt_t *rt = (iui_tabs_rt_t *)ud;
    if (!rt) return;
    iui_alloc_t a = rt->alloc;
    iui_mem_free(&a, rt->btns);
    iui_mem_free(&a, rt->lbls);
    iui_mem_free(&a, rt->bars);
    iui_mem_free(&a, rt);
}

static void iui_tab_item_free(void *ud) {
    iui_tab_item_ud_t *it = (iui_tab_item_ud_t *)ud;
    if (!it) return;
    iui_alloc_t a = it->alloc;
    iui_mem_free(&a, it);
}

static void iui_tabs_sync(iui_ctx_t *ctx, void *ud) {
    iui_tabs_rt_t *rt = (iui_tabs_rt_t *)ud;
    int32_t cur = iui_sig_is_null(rt->active) ? rt->local_active : iui_sig_get_i32(ctx, rt->active);
    int32_t tab_stop = (cur >= 0 && (uint32_t)cur < rt->count) ? cur : 0;
    for (uint32_t i = 0u; i < rt->count; i++) {
        bool sel     = ((int32_t)i == cur);
        bool is_stop = ((int32_t)i == tab_stop);
        iui_a11y_set_states(ctx, rt->btns[i], IUI_A11Y_STATE_SELECTED, sel);
        iui_a11y_set_states(ctx, rt->btns[i], IUI_A11Y_STATE_ROVING_SKIP, !is_stop);
        if (rt->segmented) {
            /* Stonebreak Liquid-Glass Pill Switcher: stepped tonal active pill with curved top rim */
            uint32_t bidx = 0u;
            if (iui_node_resolve(ctx, rt->btns[i], &bidx)) {
                ctx->nodes.style_hot[bidx].bg_kind     = sel ? (uint8_t)IUI_BG_SOLID : (uint8_t)IUI_BG_NONE;
                ctx->nodes.style_hot[bidx].bg_tok      = sel ? (uint8_t)IUI_TOK_SURFACE_ELEVATED : (uint8_t)IUI_TOK_NONE;
                ctx->nodes.style_hot[bidx].elev        = sel ? (uint8_t)IUI_ELEV_1 : (uint8_t)IUI_ELEV_0;
                ctx->nodes.style_hot[bidx].inner_rim_q = sel ? 48u : 0u;
                if (sel) ctx->nodes.style_hot[bidx].flags |= IUI_SH_TACTILE_SHEEN;
                else     ctx->nodes.style_hot[bidx].flags &= (uint8_t)~IUI_SH_TACTILE_SHEEN;
                iui_node_mark_dirty(ctx, rt->btns[i], IUI_DIRTY_PAINT);
            }
            iui_node_set_text_style(ctx, rt->lbls[i], IUI_TYPE_SMALL,
                                    sel ? IUI_TOK_FG_PRIMARY : IUI_TOK_FG_SECONDARY,
                                    iui_rgba(0, 0, 0, 0), false);
        } else {
            /* Stonebreak Hairline-Underline Tabs: clean transparent tab + 2px cyan indicator */
            iui_node_set_bg_tok(ctx, rt->btns[i], IUI_TOK_NONE);
            iui_node_set_text_style(ctx, rt->lbls[i], IUI_TYPE_SMALL,
                                    sel ? IUI_TOK_FG_PRIMARY : IUI_TOK_FG_SECONDARY,
                                    iui_rgba(0, 0, 0, 0), false);
            if (rt->bars && iui_node_is_alive(ctx, rt->bars[i])) {
                iui_node_set_opacity(ctx, rt->bars[i], sel ? 1.0f : 0.0f);
            }
        }
    }
}

static void iui_tabs_select(iui_ctx_t *ctx, iui_tabs_rt_t *rt, int32_t idx) {
    if (idx < 0 || (uint32_t)idx >= rt->count) return;
    rt->local_active = idx;
    if (!iui_sig_is_null(rt->active)) iui_sig_set_i32(ctx, rt->active, idx);
    else iui_tabs_sync(ctx, rt);
    if (rt->on_change) rt->on_change(ctx, idx, rt->ud);
}

static void iui_tab_click(iui_ev_t *ev, void *ud) {
    iui_tab_item_ud_t *it = (iui_tab_item_ud_t *)ud;
    iui_tabs_select(ev->ctx, it->rt, it->idx);
}

static void iui_tab_key(iui_ev_t *ev, void *ud) {
    iui_tab_item_ud_t *it = (iui_tab_item_ud_t *)ud;
    if (it->rt->count == 0u) return;
    int32_t nxt = it->idx;
    if (ev->key == IUI_KEY_RIGHT)      nxt = (it->idx + 1) % (int32_t)it->rt->count;
    else if (ev->key == IUI_KEY_LEFT)  nxt = (it->idx - 1 + (int32_t)it->rt->count) % (int32_t)it->rt->count;
    else if (ev->key == IUI_KEY_HOME)  nxt = 0;
    else if (ev->key == IUI_KEY_END)   nxt = (int32_t)it->rt->count - 1;
    else return;
    iui_tabs_select(ev->ctx, it->rt, nxt);
    iui_focus_set(ev->ctx, it->rt->btns[nxt]);
    ev->prevent_default = true;
}

static iui_node_t build_tabs_impl(iui_ctx_t *ctx, const char *const *labels, uint32_t count,
                                  iui_sig_t active, const char *a11y_label, bool segmented,
                                  void (*on_change)(iui_ctx_t *, int32_t, void *), void *ud) {
    iui_node_t bar = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_ROW, .wrap = true, .align_y = IUI_CENTER,
                    .w = iui_auto(),
                    .max_w = iui_pct(100.0f),
                    .gap = iui_rem(segmented ? 0.18f : 0.25f),
                    .pad = segmented ? iui_pad_rem(0.22f) : iui_pad_rem(0.0f) },
        .style  = { .bg_tok = segmented ? IUI_TOK_SURFACE_BASE : IUI_TOK_NONE,
                    .border_tok = IUI_TOK_NONE,
                    .border_w = 0.0f,
                    .elev = IUI_ELEV_0,
                    .inner_rim = 0.0f,
                    .radius_rem = segmented ? 9.0f : 0.0f },
        .role   = IUI_A11Y_ROLE_TABLIST,
        .a11y_label = a11y_label ? a11y_label : (segmented ? "Segmented control" : "Tabs"),
    });
    if (count == 0u || iui_node_is_null(bar)) return bar;
    if (segmented) {
        uint32_t bar_idx = 0u;
        if (iui_node_resolve(ctx, bar, &bar_idx)) {
            /* Shrink-wrap tightly around pill buttons even inside a stretching IUI_COL */
            ctx->nodes.layout_hot[bar_idx].align_self = (uint8_t)IUI_START;
        }
    }

    iui_tabs_rt_t *rt = (iui_tabs_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_tabs_rt_t));
    if (!rt) return bar;
    rt->alloc     = ctx->alloc;
    rt->active    = active;
    rt->count     = count;
    rt->segmented = segmented;
    rt->on_change = on_change;
    rt->ud        = ud;
    rt->btns      = (iui_node_t *)iui_mem_calloc(&ctx->alloc, count, sizeof(iui_node_t));
    rt->lbls      = (iui_node_t *)iui_mem_calloc(&ctx->alloc, count, sizeof(iui_node_t));
    if (!segmented) {
        rt->bars  = (iui_node_t *)iui_mem_calloc(&ctx->alloc, count, sizeof(iui_node_t));
    }

    iui_builder_push(ctx, bar);
    for (uint32_t i = 0u; i < count; i++) {
        const char *lbl = labels[i] ? labels[i] : "Tab";
        iui_node_t b;
        iui_node_t t;
        if (segmented) {
            b = iui_build_box(ctx, &(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                            .pad = iui_pad_xy_rem(0.80f, 0.32f), .min_w = iui_rem(2.35f), .min_h = iui_rem(2.15f) },
                .style  = { .bg_tok = IUI_TOK_NONE, .border_tok = IUI_TOK_NONE,
                            .border_w = 0.0f, .radius_rem = 9.0f },
                .role   = IUI_A11Y_ROLE_TAB, .a11y_label = lbl,
            });
            uint32_t bidx = 0u;
            if (iui_node_resolve(ctx, b, &bidx)) ctx->nodes.style_hot[bidx].cursor = (uint8_t)IUI_CURSOR_POINTER;
            iui_a11y_set_states(ctx, b, IUI_A11Y_STATE_FOCUSABLE, true);
            iui_builder_push(ctx, b);
            t = iui_build_text(ctx, lbl, &(iui_text_t){
                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .non_selectable = true
            });
            iui_builder_pop(ctx);
        } else {
            /* Hairline-underline tab: transparent hoverable column with 2px cyan active bar */
            b = iui_build_box(ctx, &(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .align_x = IUI_STRETCH, .align_y = IUI_END,
                            .min_w = iui_rem(2.35f), .min_h = iui_rem(2.25f) },
                .style  = { .bg_tok = IUI_TOK_NONE, .border_tok = IUI_TOK_NONE,
                            .border_w = 0.0f, .radius_rem = 0.28f },
                .role   = IUI_A11Y_ROLE_TAB, .a11y_label = lbl,
            });
            uint32_t bidx = 0u;
            if (iui_node_resolve(ctx, b, &bidx)) ctx->nodes.style_hot[bidx].cursor = (uint8_t)IUI_CURSOR_POINTER;
            iui_a11y_set_states(ctx, b, IUI_A11Y_STATE_FOCUSABLE, true);
            iui_builder_push(ctx, b);
            iui_node_t lrow = iui_build_box(ctx, &(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                            .pad = iui_pad_xy_rem(0.75f, 0.40f), .h = iui_grow(1.0f) },
            });
            iui_builder_push(ctx, lrow);
            t = iui_build_text(ctx, lbl, &(iui_text_t){
                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .non_selectable = true
            });
            iui_builder_pop(ctx);
            iui_node_t ind = iui_build_box(ctx, &(iui_box_t){
                .layout = { .w = iui_auto(), .h = iui_px(2.0f) },
                .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.08f, .opacity = 0.0f },
            });
            iui_node_set_pointer_events(ctx, ind, IUI_PE_NONE);
            if (rt->bars) rt->bars[i] = ind;
            iui_builder_pop(ctx);
        }

        rt->btns[i] = b;
        rt->lbls[i] = t;
        iui_tab_item_ud_t *it = (iui_tab_item_ud_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_tab_item_ud_t));
        if (it) {
            it->alloc = ctx->alloc;
            it->rt    = rt;
            it->idx   = (int32_t)i;
            iui_on_cleanup(ctx, iui_tab_item_free, it);
            iui_node_on(ctx, b, IUI_EV_CLICK,    false, iui_tab_click, it);
            iui_node_on(ctx, b, IUI_EV_KEY_DOWN, false, iui_tab_key,   it);
        }
    }
    iui_builder_pop(ctx);

    iui_on_cleanup(ctx, iui_tabs_cleanup, rt);
    iui_effect_create(ctx, iui_tabs_sync, rt);
    ctx->build_last = bar;
    return bar;
}

iui_node_t iui_build_tabs(iui_ctx_t *ctx, const iui_tabs_t *spec) {
    if (!spec) return IUI_NODE_NULL;
    return build_tabs_impl(ctx, spec->labels, spec->count, spec->active, spec->a11y_label, false, spec->on_change, spec->ud);
}

iui_node_t iui_build_segmented(iui_ctx_t *ctx, const iui_segmented_t *spec) {
    if (!spec) return IUI_NODE_NULL;
    return build_tabs_impl(ctx, spec->labels, spec->count, spec->active, spec->a11y_label, true, spec->on_change, spec->ud);
}

/* ==================== 10. Accessible Select Dropdown ==================== */

typedef struct {
    iui_alloc_t  alloc;
    iui_ctx_t   *ctx;
    iui_node_t   trigger;
    iui_node_t   val_txt;
    iui_node_t   menu;
    iui_node_t   win_root;
    uint32_t     outside_lid;
    uint32_t     key_cap_lid;
    bool         ovl_counted;
    iui_sig_t    selected;
    iui_sig_t    open_sig;
    char       **options;
    iui_node_t  *opt_nodes;
    iui_node_t  *opt_lbls;
    uint32_t     count;
    int32_t      hi_idx;
    void       (*on_change)(iui_ctx_t *ctx, int32_t idx, void *ud);
    void        *ud;
} iui_select_rt_t;

typedef struct {
    iui_alloc_t      alloc;
    iui_select_rt_t *rt;
    int32_t          idx;
} iui_select_opt_ud_t;

static void iui_select_cleanup(void *ud) {
    iui_select_rt_t *rt = (iui_select_rt_t *)ud;
    if (!rt) return;
    ovl_set_open(rt->ctx, IUI_OVL_SELECT, &rt->ovl_counted, false);
    if (rt->outside_lid && iui_node_is_alive(rt->ctx, rt->win_root)) {
        iui_node_off(rt->ctx, rt->win_root, rt->outside_lid);
    }
    if (rt->key_cap_lid && iui_node_is_alive(rt->ctx, rt->win_root)) {
        iui_node_off(rt->ctx, rt->win_root, rt->key_cap_lid);
    }
    if (iui_node_is_alive(rt->ctx, rt->menu)) iui_node_destroy(rt->ctx, rt->menu);
    iui_alloc_t a = rt->alloc;
    for (uint32_t i = 0u; i < rt->count; i++) iui_mem_free(&a, rt->options[i]);
    iui_mem_free(&a, rt->options);
    iui_mem_free(&a, rt->opt_nodes);
    iui_mem_free(&a, rt->opt_lbls);
    iui_mem_free(&a, rt);
}

static void iui_select_opt_free(void *ud) {
    iui_select_opt_ud_t *o = (iui_select_opt_ud_t *)ud;
    if (!o) return;
    iui_alloc_t a = o->alloc;
    iui_mem_free(&a, o);
}

static void iui_select_sync(iui_ctx_t *ctx, void *ud) {
    iui_select_rt_t *rt = (iui_select_rt_t *)ud;
    int32_t sel = iui_sig_is_null(rt->selected) ? 0 : iui_sig_get_i32(ctx, rt->selected);
    bool open   = iui_sig_get_bool(ctx, rt->open_sig);
    if (sel < 0 || (uint32_t)sel >= rt->count) sel = 0;

    if (rt->count > 0u) iui_node_set_text(ctx, rt->val_txt, rt->options[sel]);
    iui_a11y_set_states(ctx, rt->trigger, IUI_A11Y_STATE_EXPANDED, open);
    {
        uint32_t tidx = 0u;
        if (iui_node_resolve(ctx, rt->trigger, &tidx)) {
            float want_bw   = open ? 1.5f : 1.0f;
            uint8_t want_bt = (uint8_t)(open ? IUI_TOK_ACCENT_FG : IUI_TOK_BORDER_SUBTLE);
            if (fabsf(ctx->nodes.style_hot[tidx].border_w - want_bw) > 0.01f ||
                ctx->nodes.style_hot[tidx].border_tok != want_bt) {
                ctx->nodes.style_hot[tidx].border_w   = want_bw;
                ctx->nodes.style_hot[tidx].border_tok = want_bt;
                iui_node_mark_dirty(ctx, rt->trigger, IUI_DIRTY_PAINT);
            }
        }
    }
    if (open) {
        iui_rect_t tr = iui_node_rect(ctx, rt->trigger);
        uint32_t midx = 0u;
        if (tr.w > 1.0f && iui_node_resolve(ctx, rt->menu, &midx)) {
            iui_layout_ext_t *mlx = iui_node_layout_ext_ensure(ctx, midx);
            if (mlx) {
                mlx->min_w = iui_px(tr.w);
                iui_node_mark_dirty(ctx, rt->menu, IUI_DIRTY_LAYOUT);
            }
        }
    }
    iui_node_set_display(ctx, rt->menu, open ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE);
    ovl_set_open(ctx, IUI_OVL_SELECT, &rt->ovl_counted, open);

    int32_t hi = (rt->hi_idx >= 0 && (uint32_t)rt->hi_idx < rt->count) ? rt->hi_idx : sel;
    for (uint32_t i = 0u; i < rt->count; i++) {
        bool active = ((int32_t)i == hi);
        iui_node_set_bg_tok(ctx, rt->opt_nodes[i], active ? IUI_TOK_SURFACE_TINTED : IUI_TOK_NONE);
        iui_node_set_text_style(ctx, rt->opt_lbls[i], IUI_TYPE_BODY,
                                active ? IUI_TOK_ACCENT_FG : IUI_TOK_FG_PRIMARY, iui_rgba(0, 0, 0, 0), false);
    }
}

static void iui_select_opt_enter(iui_ev_t *ev, void *ud) {
    iui_select_opt_ud_t *o = (iui_select_opt_ud_t *)ud;
    if (!o || !o->rt) return;
    if (o->rt->hi_idx != o->idx) {
        o->rt->hi_idx = o->idx;
        iui_select_sync(ev->ctx, o->rt);
    }
}

static void iui_select_choose(iui_ctx_t *ctx, iui_select_rt_t *rt, int32_t idx) {
    if (idx < 0 || (uint32_t)idx >= rt->count) return;
    rt->hi_idx = idx;
    if (!iui_sig_is_null(rt->selected)) iui_sig_set_i32(ctx, rt->selected, idx);
    iui_sig_set_bool(ctx, rt->open_sig, false);
    iui_focus_set(ctx, rt->trigger);
    if (rt->on_change) rt->on_change(ctx, idx, rt->ud);
}

static void iui_select_trig_click(iui_ev_t *ev, void *ud) {
    iui_select_rt_t *rt = (iui_select_rt_t *)ud;
    bool nxt = !iui_sig_get_bool(ev->ctx, rt->open_sig);
    if (nxt) rt->hi_idx = iui_sig_is_null(rt->selected) ? 0 : iui_sig_get_i32(ev->ctx, rt->selected);
    iui_sig_set_bool(ev->ctx, rt->open_sig, nxt);
    ev->stop_propagation = true;
}

static void iui_select_opt_click(iui_ev_t *ev, void *ud) {
    iui_select_opt_ud_t *o = (iui_select_opt_ud_t *)ud;
    iui_select_choose(ev->ctx, o->rt, o->idx);
    ev->stop_propagation = true;
}

static void iui_select_key(iui_ev_t *ev, void *ud) {
    iui_select_rt_t *rt = (iui_select_rt_t *)ud;
    if (rt->count == 0u) return;
    bool open = iui_sig_get_bool(ev->ctx, rt->open_sig);
    if (ev->key == IUI_KEY_ESCAPE && open) {
        iui_sig_set_bool(ev->ctx, rt->open_sig, false);
        iui_focus_set(ev->ctx, rt->trigger);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }
    if (ev->key == IUI_KEY_HOME || ev->key == IUI_KEY_END) {
        rt->hi_idx = (ev->key == IUI_KEY_HOME) ? 0 : (int32_t)(rt->count - 1u);
        if (!open) {
            iui_sig_set_bool(ev->ctx, rt->open_sig, true);
        } else {
            iui_select_sync(ev->ctx, rt);
        }
        ev->prevent_default = true;
    } else if (ev->key == IUI_KEY_DOWN || ev->key == IUI_KEY_UP) {
        if (!open) {
            rt->hi_idx = iui_sig_is_null(rt->selected) ? 0 : iui_sig_get_i32(ev->ctx, rt->selected);
            iui_sig_set_bool(ev->ctx, rt->open_sig, true);
        } else {
            int32_t d = (ev->key == IUI_KEY_DOWN) ? 1 : -1;
            rt->hi_idx = (rt->hi_idx + d + (int32_t)rt->count) % (int32_t)rt->count;
            iui_select_sync(ev->ctx, rt);
        }
        ev->prevent_default = true;
    } else if ((ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_SPACE) && open) {
        iui_select_choose(ev->ctx, rt, rt->hi_idx);
        ev->prevent_default = true;
    }
}

static void iui_select_key_cap(iui_ev_t *ev, void *ud) {
    iui_select_rt_t *rt = (iui_select_rt_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    if (!iui_sig_get_bool(ev->ctx, rt->open_sig)) return;
    if (ovl_higher_open(ev->ctx, IUI_OVL_SELECT)) return;
    if (ev->key == IUI_KEY_ESCAPE) {
        iui_focus_enter_keyboard_mode(ev->ctx);
        iui_sig_set_bool(ev->ctx, rt->open_sig, false);
        if (iui_node_is_alive(ev->ctx, rt->trigger)) iui_focus_set(ev->ctx, rt->trigger);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    } else if (ev->key == IUI_KEY_TAB) {
        /* Close dropdown cleanly BEFORE Tab moves focus away (never leave an orphaned popup!) */
        iui_node_set_display(ev->ctx, rt->menu, IUI_DISPLAY_NONE);
        iui_sig_set_bool(ev->ctx, rt->open_sig, false);
    }
}

static void iui_select_outside_down(iui_ev_t *ev, void *ud) {
    iui_select_rt_t *rt = (iui_select_rt_t *)ud;
    if (!iui_sig_get_bool(ev->ctx, rt->open_sig)) return;
    if (!node_is_descendant_of(ev->ctx, ev->target, rt->trigger) &&
        !node_is_descendant_of(ev->ctx, ev->target, rt->menu)) {
        iui_sig_set_bool(ev->ctx, rt->open_sig, false);
    }
}

iui_node_t iui_build_select(iui_ctx_t *ctx, const iui_select_t *spec) {
    iui_node_t col = iui_build_col(ctx, &(iui_col_t){
        .gap = iui_rem(0.3f),
        .w   = (spec && spec->w.unit != IUI_LEN_AUTO) ? spec->w : iui_pct(100.0f),
    });
    if (!spec || iui_node_is_null(col)) return col;

    iui_builder_push(ctx, col);
    if (spec->label && spec->label[0]) {
        iui_build_text(ctx, spec->label, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY });
    }
    iui_node_t trig = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                    .gap = iui_rem(0.5f), .pad = iui_pad_xy_rem(0.75f, 0.4f),
                    .w = iui_pct(100.0f), .min_h = iui_rem(2.35f) },
        .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.35f, .inner_rim = 0.0f },
        .role   = IUI_A11Y_ROLE_COMBOBOX,
        .a11y_label = spec->label ? spec->label : "Select option",
    });
    uint32_t tidx = 0u;
    if (iui_node_resolve(ctx, trig, &tidx)) ctx->nodes.style_hot[tidx].cursor = (uint8_t)IUI_CURSOR_POINTER;
    iui_a11y_set_states(ctx, trig, IUI_A11Y_STATE_FOCUSABLE, true);
    iui_builder_push(ctx, trig);
    iui_node_t vtxt = iui_build_text(ctx, (spec->count > 0u && spec->options[0]) ? spec->options[0] : "",
                                     &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY });
    iui_build_icon(ctx, IUI_ICON_CHEVRON_DOWN, &(iui_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IUI_TOK_FG_SECONDARY });
    iui_builder_pop(ctx);
    iui_builder_pop(ctx);

    iui_node_t wroot = find_win_root_for_node(ctx, trig);
    if (iui_node_is_null(wroot)) wroot = col;
    iui_node_t proot = find_portal_root_for_node(ctx, trig);
    if (iui_node_is_null(proot)) proot = wroot;

    iui_select_rt_t *rt = (iui_select_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_select_rt_t));
    if (!rt) return trig;
    rt->alloc     = ctx->alloc;
    rt->ctx       = ctx;
    rt->trigger   = trig;
    rt->val_txt   = vtxt;
    rt->win_root  = wroot;
    rt->selected  = spec->selected;
    rt->open_sig  = iui_sig_bool(ctx, false);
    rt->count     = spec->count;
    rt->on_change = spec->on_change;
    rt->ud        = spec->ud;
    rt->options   = (char **)iui_mem_calloc(&ctx->alloc, spec->count ? spec->count : 1u, sizeof(char *));
    rt->opt_nodes = (iui_node_t *)iui_mem_calloc(&ctx->alloc, spec->count ? spec->count : 1u, sizeof(iui_node_t));
    rt->opt_lbls  = (iui_node_t *)iui_mem_calloc(&ctx->alloc, spec->count ? spec->count : 1u, sizeof(iui_node_t));

    /* Mount anchored flip/clamped dropdown under nearest portal root (or window root) */
    rt->menu = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_append(ctx, proot, rt->menu);
    {
        iui_layout_in_t li = iui_layout_in_default();
        li.display          = IUI_DISPLAY_NONE;
        li.pos              = IUI_POS_ANCHORED;
        li.anchor           = trig;
        li.anchor_side      = IUI_SIDE_BOTTOM;
        li.anchor_offset_px = 4.0f;
        li.flip_clamp       = true;
        li.dir              = IUI_DIR_COL;
        li.pad              = iui_pad_rem(0.35f);
        li.gap_y            = iui_rem(0.15f);
        li.width            = iui_auto();
        li.min_w            = iui_rem(11.0f);
        li.max_w            = iui_pct(90.0f);
        li.max_h            = iui_rem(16.0f);
        li.scroll_y         = true;
        li.clip_overflow    = true;
        li.auto_gutter      = true;
        iui_node_set_layout(ctx, rt->menu, &li);
        iui_style_t st = iui_style_default();
        st.bg_kind          = IUI_BG_SOLID;
        st.bg_tok           = IUI_TOK_SURFACE_POPOVER;
        st.border_w         = 1.0f;
        st.border_tok       = IUI_TOK_BORDER_SUBTLE;
        st.radius           = iui_radii_all(ctx->tokens.rad_md);
        st.elev             = IUI_ELEV_3;
        st.inner_rim        = 0.15f;
        st.backdrop_blur_px = 18.0f;
        st.z_index          = 550;
        iui_node_set_style(ctx, rt->menu, &st);
        iui_a11y_set_role(ctx, rt->menu, IUI_A11Y_ROLE_MENU);
        iui_a11y_set_label(ctx, rt->menu, spec->label ? spec->label : "Options");
    }

    iui_builder_push(ctx, rt->menu);
    for (uint32_t i = 0u; i < spec->count; i++) {
        const char *o = spec->options[i] ? spec->options[i] : "";
        rt->options[i] = iui_strdup_alloc(&ctx->alloc, o);
        iui_node_t item = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER,
                        .pad = iui_pad_xy_rem(0.65f, 0.35f), .w = iui_pct(100.0f),
                        .min_h = iui_rem(2.2f), .no_shrink = true },
            .style  = { .radius_rem = 0.42f },
            .role   = IUI_A11Y_ROLE_MENUITEM, .a11y_label = o,
        });
        uint32_t iidx = 0u;
        if (iui_node_resolve(ctx, item, &iidx)) ctx->nodes.style_hot[iidx].cursor = (uint8_t)IUI_CURSOR_POINTER;
        iui_builder_push(ctx, item);
        iui_node_t ot = iui_build_text(ctx, o, &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY });
        iui_builder_pop(ctx);
        rt->opt_nodes[i] = item;
        rt->opt_lbls[i]  = ot;

        iui_select_opt_ud_t *ou = (iui_select_opt_ud_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_select_opt_ud_t));
        if (ou) {
            ou->alloc = ctx->alloc;
            ou->rt    = rt;
            ou->idx   = (int32_t)i;
            iui_on_cleanup(ctx, iui_select_opt_free, ou);
            iui_node_on(ctx, item, IUI_EV_POINTER_ENTER, false, iui_select_opt_enter, ou);
            iui_node_on(ctx, item, IUI_EV_CLICK,         false, iui_select_opt_click, ou);
        }
    }
    iui_builder_pop(ctx);

    rt->outside_lid = iui_node_on(ctx, wroot, IUI_EV_POINTER_DOWN, true, iui_select_outside_down, rt);
    rt->key_cap_lid = iui_node_on(ctx, wroot, IUI_EV_KEY_DOWN,     true, iui_select_key_cap,      rt);
    iui_node_on(ctx, trig, IUI_EV_CLICK,    false, iui_select_trig_click, rt);
    iui_node_on(ctx, trig, IUI_EV_KEY_DOWN, false, iui_select_key,        rt);
    iui_on_cleanup(ctx, iui_select_cleanup, rt);
    iui_effect_create(ctx, iui_select_sync, rt);

    ctx->build_last = trig;
    return trig;
}

/* ==================== 11. Progress Bar & Analytical Vector Progress Ring ==================== */

typedef struct {
    iui_alloc_t alloc;
    iui_node_t  bar;
    iui_node_t  fill;
    iui_sig_t   val_sig;
    iui_tone_t  tone;
} iui_pb_rt_t;

static void iui_pb_free(void *ud) {
    iui_pb_rt_t *rt = (iui_pb_rt_t *)ud;
    if (!rt) return;
    iui_alloc_t a = rt->alloc;
    iui_mem_free(&a, rt);
}

static void iui_pb_sync(iui_ctx_t *ctx, void *ud) {
    iui_pb_rt_t *rt = (iui_pb_rt_t *)ud;
    float v = iui_clampf(iui_sig_get_f32(ctx, rt->val_sig), 0.0f, 1.0f);
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    uint32_t fidx = 0u;
    if (iui_node_resolve(ctx, rt->fill, &fidx)) {
        iui_style_t st = *iui_node_get_style(ctx, rt->fill);
        st.bg_kind           = IUI_BG_SOLID;
        st.bg_tok            = IUI_TOK_NONE;
        st.bg_color          = tone_color_resolved(iui_ctx_tokens(ctx), rt->tone);
        st.use_paint_frac    = true;
        st.paint_from_bottom = false;
        st.paint_w_frac      = v;
        st.paint_h_frac      = 1.0f;
        iui_node_set_style(ctx, rt->fill, &st);
    }
    iui_a11y_set_value_range(ctx, rt->bar, v, 0.0f, 1.0f);
}

iui_node_t iui_build_progress_bar(iui_ctx_t *ctx, const iui_progress_t *spec) {
    iui_node_t col = iui_build_col(ctx, &(iui_col_t){
        .gap = iui_rem(0.3f),
        .w   = (spec && spec->w.unit != IUI_LEN_AUTO) ? spec->w : iui_pct(100.0f),
    });
    if (iui_node_is_null(col)) return col;
    iui_builder_push(ctx, col);
    if (spec && spec->label) {
        iui_build_text(ctx, spec->label, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY });
    }
    iui_node_t track = iui_build_box(ctx, &(iui_box_t){
        .layout = { .w = iui_pct(100.0f), .h = iui_rem(0.6f), .clip_overflow = true },
        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.35f },
        .role   = IUI_A11Y_ROLE_PROGRESSBAR,
        .a11y_label = (spec && spec->label) ? spec->label : "Progress",
    });
    iui_builder_push(ctx, track);
    iui_node_t fill = iui_build_box(ctx, &(iui_box_t){
        .layout = { .w = iui_pct(100.0f), .h = iui_pct(100.0f) },
        .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.35f },
    });
    iui_builder_pop(ctx);
    iui_builder_pop(ctx);

    if (spec && !iui_sig_is_null(spec->value)) {
        iui_pb_rt_t *rt = (iui_pb_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_pb_rt_t));
        if (rt) {
            rt->alloc   = ctx->alloc;
            rt->bar     = track;
            rt->fill    = fill;
            rt->val_sig = spec->value;
            rt->tone    = spec->tone;
            iui_on_cleanup(ctx, iui_pb_free, rt);
            iui_effect_create(ctx, iui_pb_sync, rt);
        }
    }
    ctx->build_last = track;
    return track;
}

typedef struct {
    iui_alloc_t alloc;
    iui_node_t  vec_node;
    iui_sig_t   val_sig;
    float       size_rem;
    float       stroke_px;
    iui_tone_t  tone;
} iui_pring_rt_t;

static void iui_pring_free(void *ud) {
    iui_pring_rt_t *rt = (iui_pring_rt_t *)ud;
    if (!rt) return;
    iui_alloc_t a = rt->alloc;
    iui_mem_free(&a, rt);
}

static void iui_pring_sync(iui_ctx_t *ctx, void *ud) {
    iui_pring_rt_t *rt = (iui_pring_rt_t *)ud;
    float v = iui_clampf(iui_sig_get_f32(ctx, rt->val_sig), 0.0f, 1.0f);
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    float sz = rt->size_rem * tok->rem_px;
    float cx = sz * 0.5f, cy = sz * 0.5f;
    float r  = fmaxf(4.0f, sz * 0.5f - rt->stroke_px);

    iui_path_t p;
    iui_path_init(&p, ctx->alloc);
    uint32_t segs = 28u;
    float sweep = v * 6.28318530718f;
    if (sweep < 0.06f) sweep = 0.06f;
    float a0 = -1.57079632679f; /* 12 o'clock */
    iui_path_move_to(&p, cx + r * cosf(a0), cy + r * sinf(a0));
    for (uint32_t i = 1u; i <= segs; i++) {
        float ang = a0 + sweep * ((float)i / (float)segs);
        iui_path_line_to(&p, cx + r * cosf(ang), cy + r * sinf(ang));
    }
    iui_rgba_t col = tone_color_resolved(tok, rt->tone);
    iui_node_set_vector(ctx, rt->vec_node, p.cmds, p.count, iui_rgba(0, 0, 0, 0), col, rt->stroke_px);
    iui_path_free(&p);
    iui_a11y_set_value_range(ctx, rt->vec_node, v, 0.0f, 1.0f);
}

iui_node_t iui_build_progress_ring(iui_ctx_t *ctx, const iui_progress_ring_t *spec) {
    float sz_rem = (spec && spec->size_rem > 0.5f) ? spec->size_rem : 3.5f;
    float sw     = (spec && spec->stroke_px > 0.5f) ? spec->stroke_px : 4.0f;

    iui_node_t wrap = iui_build_box(ctx, &(iui_box_t){
        .layout = { .w = iui_rem(sz_rem), .h = iui_rem(sz_rem), .align_x = IUI_CENTER, .align_y = IUI_CENTER },
        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = sz_rem * 0.5f },
    });
    if (iui_node_is_null(wrap)) return wrap;

    iui_node_t vn = iui_node_create(ctx, IUI_NODE_VECTOR);
    iui_node_append(ctx, wrap, vn);
    {
        iui_layout_in_t li = iui_layout_in_default();
        li.width  = iui_rem(sz_rem);
        li.height = iui_rem(sz_rem);
        iui_node_set_layout(ctx, vn, &li);
        iui_a11y_set_role(ctx, vn, IUI_A11Y_ROLE_PROGRESSBAR);
        iui_a11y_set_label(ctx, vn, (spec && spec->label) ? spec->label : "Progress ring");
    }

    if (spec && !iui_sig_is_null(spec->value)) {
        iui_pring_rt_t *rt = (iui_pring_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_pring_rt_t));
        if (rt) {
            rt->alloc     = ctx->alloc;
            rt->vec_node  = vn;
            rt->val_sig   = spec->value;
            rt->size_rem  = sz_rem;
            rt->stroke_px = sw;
            rt->tone      = spec->tone;
            iui_on_cleanup(ctx, iui_pring_free, rt);
            iui_effect_create(ctx, iui_pring_sync, rt);
        }
    }
    ctx->build_last = vn;
    return vn;
}

/* ==================== 12. Accordion ==================== */

typedef struct {
    iui_alloc_t alloc;
    iui_node_t  hdr;
    iui_node_t  chev;
    iui_node_t  body;
    iui_sig_t   open;
} iui_acc_rt_t;

static void iui_acc_free(void *ud) {
    iui_acc_rt_t *rt = (iui_acc_rt_t *)ud;
    if (!rt) return;
    iui_alloc_t a = rt->alloc;
    iui_mem_free(&a, rt);
}

static void iui_acc_sync(iui_ctx_t *ctx, void *ud) {
    iui_acc_rt_t *rt = (iui_acc_rt_t *)ud;
    bool open = iui_sig_get_bool(ctx, rt->open);
    iui_node_set_display(ctx, rt->body, open ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE);
    iui_node_set_icon(ctx, rt->chev, open ? IUI_ICON_CHEVRON_DOWN : IUI_ICON_CHEVRON_RIGHT,
                      0.95f, IUI_TOK_FG_SECONDARY, iui_rgba(0, 0, 0, 0));
    iui_a11y_set_states(ctx, rt->hdr, IUI_A11Y_STATE_EXPANDED, open);
}

static void iui_acc_click(iui_ev_t *ev, void *ud) {
    iui_acc_rt_t *rt = (iui_acc_rt_t *)ud;
    iui_sig_set_bool(ev->ctx, rt->open, !iui_sig_get_bool(ev->ctx, rt->open));
}

iui_node_t iui_build_accordion(iui_ctx_t *ctx, const iui_accordion_t *spec) {
    const char *title = (spec && spec->title) ? spec->title : "Section";
    iui_node_t card = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f) },
        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.55f },
    });
    if (iui_node_is_null(card)) return card;

    iui_builder_push(ctx, card);
    iui_node_t hdr = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                    .wrap = true, .gap = iui_rem(0.5f), .pad = iui_pad_xy_rem(0.85f, 0.55f),
                    .w = iui_pct(100.0f), .min_h = iui_rem(2.4f) },
        .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = title,
    });
    uint32_t hidx = 0u;
    if (iui_node_resolve(ctx, hdr, &hidx)) ctx->nodes.style_hot[hidx].cursor = (uint8_t)IUI_CURSOR_POINTER;
    iui_a11y_set_states(ctx, hdr, IUI_A11Y_STATE_FOCUSABLE, true);

    iui_builder_push(ctx, hdr);
    iui_node_t left = iui_build_row(ctx, &(iui_row_t){ .gap = iui_rem(0.45f), .align_y = IUI_CENTER });
    iui_builder_push(ctx, left);
    iui_node_t chev = iui_build_icon(ctx, IUI_ICON_CHEVRON_RIGHT, &(iui_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IUI_TOK_FG_SECONDARY });
    iui_build_text(ctx, title, &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
    iui_builder_pop(ctx);
    if (spec && spec->badge) {
        iui_build_badge(ctx, &(iui_badge_t){ .text = spec->badge, .tone = IUI_TONE_ACCENT });
    }
    iui_builder_pop(ctx);

    iui_node_t body = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_trbl_rem(0.2f, 0.85f, 0.85f, 0.85f),
                    .gap = iui_rem(0.5f), .w = iui_pct(100.0f) },
    });
    iui_builder_pop(ctx);

    iui_acc_rt_t *rt = (iui_acc_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_acc_rt_t));
    if (rt) {
        rt->alloc = ctx->alloc;
        rt->hdr   = hdr;
        rt->chev  = chev;
        rt->body  = body;
        rt->open  = (spec && !iui_sig_is_null(spec->open)) ? spec->open : iui_sig_bool(ctx, false);
        iui_on_cleanup(ctx, iui_acc_free, rt);
        iui_effect_create(ctx, iui_acc_sync, rt);
        iui_node_on(ctx, hdr, IUI_EV_CLICK, false, iui_acc_click, rt);
    }

    ctx->build_last = body;
    return body;
}

/* ==================== 13. Breadcrumbs ==================== */

typedef struct {
    iui_alloc_t alloc;
    uint32_t    idx;
    void      (*on_click)(iui_ctx_t *ctx, uint32_t idx, void *ud);
    void       *ud;
} iui_bc_ud_t;

static void iui_bc_free(void *ud) {
    iui_bc_ud_t *b = (iui_bc_ud_t *)ud;
    if (!b) return;
    iui_alloc_t a = b->alloc;
    iui_mem_free(&a, b);
}

static void iui_bc_click(iui_ev_t *ev, void *ud) {
    iui_bc_ud_t *b = (iui_bc_ud_t *)ud;
    if (b && b->on_click) b->on_click(ev->ctx, b->idx, b->ud);
}

iui_node_t iui_build_breadcrumbs(iui_ctx_t *ctx, const iui_breadcrumbs_t *spec) {
    iui_node_t row = iui_build_row(ctx, &(iui_row_t){ .gap = iui_rem(0.18f), .wrap = true, .align_y = IUI_CENTER });
    if (!spec || spec->count == 0u || iui_node_is_null(row)) return row;
    iui_builder_push(ctx, row);
    for (uint32_t i = 0u; i < spec->count; i++) {
        if (i > 0u) {
            iui_build_icon(ctx, IUI_ICON_CHEVRON_RIGHT, &(iui_icon_spec_t){ .size_rem = 0.72f, .fg_tok = IUI_TOK_FG_TERTIARY });
        }
        bool is_last = (i + 1u == spec->count);
        const char *lbl = spec->items[i] ? spec->items[i] : "";
        if (is_last) {
            iui_node_t leaf = iui_build_box(ctx, &(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER,
                            .pad = iui_pad_xy_rem(0.28f, 0.20f), .min_h = iui_rem(2.05f) },
            });
            iui_builder_push(ctx, leaf);
            iui_build_text(ctx, lbl, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG });
            iui_builder_pop(ctx);
        } else {
            iui_bc_ud_t *bu = (iui_bc_ud_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_bc_ud_t));
            if (bu) {
                bu->alloc    = ctx->alloc;
                bu->idx      = i;
                bu->on_click = spec->on_click;
                bu->ud       = spec->ud;
                iui_on_cleanup(ctx, iui_bc_free, bu);
            }
            iui_node_t b = iui_build_button(ctx, &(iui_btn_t){
                .label = lbl, .variant = IUI_BTN_GHOST, .tone = IUI_TONE_MUTED,
                .on_click = iui_bc_click, .ud = bu,
            });
            if (!iui_node_is_null(b)) {
                iui_layout_in_t bli = *iui_node_get_layout(ctx, b);
                bli.pad   = iui_pad_xy_rem(0.32f, 0.22f);
                bli.min_h = iui_rem(2.05f);
                iui_node_set_layout(ctx, b, &bli);
                iui_node_t bt = iui_node_first_child(ctx, b);
                if (iui_node_is_alive(ctx, bt) && iui_node_kind(ctx, bt) == IUI_NODE_TEXT) {
                    iui_node_set_text_style(ctx, bt, IUI_TYPE_SMALL, IUI_TOK_FG_TERTIARY,
                                            iui_rgba(0.0f, 0.0f, 0.0f, 0.0f), false);
                }
            }
        }
    }
    iui_builder_pop(ctx);
    ctx->build_last = row;
    return row;
}

/* ==================== 13b. Responsive Navigation / Hamburger Menu ==================== */

typedef struct iui_nav_menu_rt iui_nav_menu_rt_t;

typedef struct {
    iui_nav_menu_rt_t *rt;
    uint32_t           index;
    bool               from_menu;
} iui_nav_item_ud_t;

struct iui_nav_menu_rt {
    iui_ctx_t         *ctx;
    iui_alloc_t        alloc;
    iui_win_t          win;
    iui_node_t         win_root;
    iui_node_t         host;
    iui_node_t         inline_row;
    iui_node_t         trigger_btn;
    iui_node_t         active_pill_txt;
    iui_node_t         popup;
    iui_node_t        *inline_btns;
    iui_node_t        *inline_lbls;
    iui_node_t        *inline_bars;
    iui_node_t        *menu_rows;
    iui_node_t        *menu_checks;
    iui_nav_item_t    *items;
    char             **owned_labels;
    char             **owned_shortcuts;
    iui_nav_item_ud_t *item_uds;
    uint32_t           item_count;
    iui_sig_t          active_sig;
    iui_sig_t          open_sig;
    iui_bp_t           collapse_below;
    float              collapse_rem;
    bool               show_active_pill;
    bool               has_mode;
    bool               is_collapsed;
    bool               open_inited;
    bool               is_open;
    bool               ovl_counted;
    bool               skip_restore_once;
    int32_t            last_active;
    iui_node_t         prev_focus;
    uint32_t           down_lid;
    uint32_t           key_lid;
};

static void iui_nav_menu_cleanup(void *ud) {
    iui_nav_menu_rt_t *rt = (iui_nav_menu_rt_t *)ud;
    if (!rt) return;
    if (rt->ctx) {
        ovl_set_open(rt->ctx, IUI_OVL_POPOVER, &rt->ovl_counted, false);
        if (rt->is_open && node_is_descendant_of(rt->ctx, iui_focus_get(rt->ctx), rt->popup)) {
            if (iui_node_is_alive(rt->ctx, rt->trigger_btn)) iui_focus_set(rt->ctx, rt->trigger_btn);
            else                                             iui_focus_clear(rt->ctx);
        }
        if (rt->down_lid && iui_node_is_alive(rt->ctx, rt->win_root)) {
            iui_node_off(rt->ctx, rt->win_root, rt->down_lid);
        }
        if (rt->key_lid && iui_node_is_alive(rt->ctx, rt->win_root)) {
            iui_node_off(rt->ctx, rt->win_root, rt->key_lid);
        }
        if (iui_node_is_alive(rt->ctx, rt->popup)) {
            iui_node_destroy(rt->ctx, rt->popup);
        }
    }
    iui_alloc_t a = rt->alloc;
    if (rt->owned_labels) {
        for (uint32_t i = 0u; i < rt->item_count; i++) iui_mem_free(&a, rt->owned_labels[i]);
        iui_mem_free(&a, rt->owned_labels);
    }
    if (rt->owned_shortcuts) {
        for (uint32_t i = 0u; i < rt->item_count; i++) iui_mem_free(&a, rt->owned_shortcuts[i]);
        iui_mem_free(&a, rt->owned_shortcuts);
    }
    iui_mem_free(&a, rt->inline_btns);
    iui_mem_free(&a, rt->inline_lbls);
    iui_mem_free(&a, rt->inline_bars);
    iui_mem_free(&a, rt->menu_rows);
    iui_mem_free(&a, rt->menu_checks);
    iui_mem_free(&a, rt->items);
    iui_mem_free(&a, rt->item_uds);
    iui_mem_free(&a, rt);
}

static void iui_nav_menu_sync_mode(iui_ctx_t *ctx, void *ud) {
    iui_nav_menu_rt_t *rt = (iui_nav_menu_rt_t *)ud;
    if (!rt || !iui_node_is_alive(ctx, rt->host)) return;
    if (!iui_win_is_null(rt->win)) {
        (void)iui_sig_get_i32(ctx, iui_win_size_signal(ctx, rt->win));
    }
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));

    bool collapse = false;
    if (rt->collapse_rem > 0.0f) {
        float w_rem = iui_node_bp_width_rem(ctx, rt->host);
        collapse = (w_rem + 1e-3f < rt->collapse_rem);
    } else {
        iui_bp_t cur_bp = iui_node_breakpoint(ctx, rt->host);
        collapse = ((uint32_t)cur_bp < (uint32_t)rt->collapse_below);
    }

    if (rt->has_mode && collapse == rt->is_collapsed) return;
    rt->has_mode     = true;
    rt->is_collapsed = collapse;

    if (iui_node_is_alive(ctx, rt->inline_row)) {
        iui_node_set_display(ctx, rt->inline_row, collapse ? IUI_DISPLAY_NONE : IUI_DISPLAY_FLEX);
    }
    if (iui_node_is_alive(ctx, rt->trigger_btn)) {
        iui_node_set_display(ctx, rt->trigger_btn, collapse ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE);
    }
    if (!collapse && !iui_sig_is_null(rt->open_sig) && iui_sig_get_bool(ctx, rt->open_sig)) {
        rt->skip_restore_once = true;
        iui_sig_set_bool(ctx, rt->open_sig, false);
    }
    iui_node_t foc = iui_focus_get(ctx);
    if (!iui_node_is_null(foc) && !iui_node_is_effectively_visible(ctx, foc)) {
        iui_focus_clear(ctx);
    }
}

static void iui_nav_menu_sync_active(iui_ctx_t *ctx, void *ud) {
    iui_nav_menu_rt_t *rt = (iui_nav_menu_rt_t *)ud;
    if (!rt) return;
    int32_t active = !iui_sig_is_null(rt->active_sig) ? iui_sig_get_i32(ctx, rt->active_sig) : -1;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));

    for (uint32_t i = 0u; i < rt->item_count; i++) {
        bool sel = ((int32_t)i == active);
        if (iui_node_is_alive(ctx, rt->inline_btns[i])) {
            /* Stonebreak Core: borderless liquid-glass active pill with curved top catch-light */
            iui_style_t st = *iui_node_get_style(ctx, rt->inline_btns[i]);
            st.bg_kind       = sel ? IUI_BG_SOLID : IUI_BG_NONE;
            st.bg_tok        = sel ? IUI_TOK_SURFACE_ELEVATED : IUI_TOK_NONE;
            st.border_w      = 0.0f;
            st.border_tok    = IUI_TOK_NONE;
            st.elev          = sel ? IUI_ELEV_1 : IUI_ELEV_0;
            st.inner_rim     = sel ? 0.18f : 0.0f;
            st.tactile_sheen = sel;
            iui_node_set_style(ctx, rt->inline_btns[i], &st);
            iui_a11y_set_states(ctx, rt->inline_btns[i], IUI_A11Y_STATE_SELECTED, sel);
        }
        if (rt->inline_lbls && iui_node_is_alive(ctx, rt->inline_lbls[i])) {
            iui_node_set_fg_tok(ctx, rt->inline_lbls[i],
                                sel ? IUI_TOK_FG_PRIMARY : IUI_TOK_FG_SECONDARY);
        }
        if (rt->inline_bars && iui_node_is_alive(ctx, rt->inline_bars[i])) {
            iui_node_set_opacity(ctx, rt->inline_bars[i], 0.0f);
        }
        if (iui_node_is_alive(ctx, rt->menu_rows[i])) {
            iui_style_t rst = *iui_node_get_style(ctx, rt->menu_rows[i]);
            rst.bg_kind    = sel ? IUI_BG_SOLID : IUI_BG_NONE;
            rst.bg_tok     = sel ? IUI_TOK_SURFACE_TINTED : IUI_TOK_NONE;
            rst.border_w   = 0.0f;
            rst.border_tok = IUI_TOK_NONE;
            iui_node_set_style(ctx, rt->menu_rows[i], &rst);
            iui_a11y_set_states(ctx, rt->menu_rows[i], IUI_A11Y_STATE_SELECTED, sel);
        }
        if (iui_node_is_alive(ctx, rt->menu_checks[i])) {
            iui_node_set_opacity(ctx, rt->menu_checks[i], sel ? 1.0f : 0.0f);
        }
    }

    if (rt->show_active_pill && iui_node_is_alive(ctx, rt->active_pill_txt) &&
        active != rt->last_active) {
        rt->last_active = active;
        const char *lbl = (active >= 0 && (uint32_t)active < rt->item_count && rt->items[active].label)
                        ? rt->items[active].label : "Menu";
        iui_node_set_text(ctx, rt->active_pill_txt, lbl);
    }
}

static void iui_nav_menu_sync_open(iui_ctx_t *ctx, void *ud) {
    iui_nav_menu_rt_t *rt = (iui_nav_menu_rt_t *)ud;
    if (!rt) return;
    bool open = !iui_sig_is_null(rt->open_sig) && iui_sig_get_bool(ctx, rt->open_sig);
    if (rt->open_inited && open == rt->is_open) return;
    rt->open_inited = true;

    if (iui_node_is_alive(ctx, rt->popup)) {
        iui_node_set_display(ctx, rt->popup, open ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE);
    }
    if (iui_node_is_alive(ctx, rt->trigger_btn)) {
        iui_a11y_set_states(ctx, rt->trigger_btn, IUI_A11Y_STATE_EXPANDED, open);
    }
    ovl_set_open(ctx, IUI_OVL_POPOVER, &rt->ovl_counted, open);

    if (open) {
        rt->prev_focus        = iui_node_is_alive(ctx, rt->trigger_btn) ? rt->trigger_btn : iui_focus_get(ctx);
        rt->skip_restore_once = false;
        rt->is_open           = true;
        int32_t active = !iui_sig_is_null(rt->active_sig) ? iui_sig_get_i32(ctx, rt->active_sig) : 0;
        if (active >= 0 && (uint32_t)active < rt->item_count && iui_node_is_alive(ctx, rt->menu_rows[active])) {
            iui_focus_set(ctx, rt->menu_rows[active]);
        } else if (rt->item_count > 0u && iui_node_is_alive(ctx, rt->menu_rows[0])) {
            iui_focus_set(ctx, rt->menu_rows[0]);
        }
    } else if (rt->is_open) {
        rt->is_open = false;
        bool restore = !rt->skip_restore_once;
        rt->skip_restore_once = false;
        if (restore) {
            iui_node_t target = iui_node_is_alive(ctx, rt->trigger_btn) && iui_node_is_effectively_visible(ctx, rt->trigger_btn)
                              ? rt->trigger_btn : IUI_NODE_NULL;
            if (!iui_node_is_null(target)) {
                iui_focus_set(ctx, target);
            } else if (node_is_descendant_of(ctx, iui_focus_get(ctx), rt->popup)) {
                iui_focus_clear(ctx);
            }
        } else if (node_is_descendant_of(ctx, iui_focus_get(ctx), rt->popup)) {
            iui_focus_clear(ctx);
        }
    }
}

static void iui_nav_menu_on_trigger_click(iui_ev_t *ev, void *ud) {
    iui_nav_menu_rt_t *rt = (iui_nav_menu_rt_t *)ud;
    if (!rt || iui_sig_is_null(rt->open_sig)) return;
    bool cur = iui_sig_get_bool(ev->ctx, rt->open_sig);
    iui_sig_set_bool(ev->ctx, rt->open_sig, !cur);
}

static void iui_nav_menu_on_trigger_key(iui_ev_t *ev, void *ud) {
    iui_nav_menu_rt_t *rt = (iui_nav_menu_rt_t *)ud;
    if (!rt || iui_sig_is_null(rt->open_sig)) return;
    if (ev->key == IUI_KEY_DOWN && !iui_sig_get_bool(ev->ctx, rt->open_sig)) {
        iui_focus_enter_keyboard_mode(ev->ctx);
        iui_sig_set_bool(ev->ctx, rt->open_sig, true);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void iui_nav_menu_on_item_click(iui_ev_t *ev, void *ud) {
    iui_nav_item_ud_t *iu = (iui_nav_item_ud_t *)ud;
    if (!iu || !iu->rt) return;
    iui_nav_menu_rt_t *rt = iu->rt;
    uint32_t idx = iu->index;
    if (idx >= rt->item_count) return;
    iui_ev_fn fn   = rt->items[idx].on_select;
    void     *cbud = rt->items[idx].ud;
    iui_sig_t asig = rt->active_sig;
    if (iu->from_menu && !iui_sig_is_null(rt->open_sig)) {
        rt->skip_restore_once = false;
        iui_sig_set_bool(ev->ctx, rt->open_sig, false);
    }
    if (!iui_sig_is_null(asig)) {
        iui_sig_set_i32(ev->ctx, asig, (int32_t)idx);
    }
    if (fn) fn(ev, cbud);
}

static void iui_nav_menu_on_item_key(iui_ev_t *ev, void *ud) {
    if (!ev || (ev->key != IUI_KEY_ENTER && ev->key != IUI_KEY_SPACE)) return;
    ev->stop_propagation = true;
    ev->prevent_default  = true;
    iui_nav_menu_on_item_click(ev, ud);
}

static void iui_nav_menu_on_outside(iui_ev_t *ev, void *ud) {
    iui_nav_menu_rt_t *rt = (iui_nav_menu_rt_t *)ud;
    if (!rt || !rt->is_open || iui_sig_is_null(rt->open_sig)) return;
    if (!node_is_descendant_of(ev->ctx, ev->target, rt->popup) &&
        !node_is_descendant_of(ev->ctx, ev->target, rt->trigger_btn)) {
        rt->skip_restore_once = true;
        iui_sig_set_bool(ev->ctx, rt->open_sig, false);
    }
}

static void iui_nav_menu_on_win_key(iui_ev_t *ev, void *ud) {
    iui_nav_menu_rt_t *rt = (iui_nav_menu_rt_t *)ud;
    if (!rt || ev->stop_propagation || ev->prevent_default) return;
    if (!rt->is_open || !iui_sig_get_bool(ev->ctx, rt->open_sig)) return;
    if (ovl_higher_open(ev->ctx, IUI_OVL_POPOVER)) return;
    if (!iui_node_is_effectively_visible(ev->ctx, rt->popup)) return;

    if (ev->key == IUI_KEY_ESCAPE) {
        iui_focus_enter_keyboard_mode(ev->ctx);
        rt->skip_restore_once = false;
        iui_sig_set_bool(ev->ctx, rt->open_sig, false);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }

    if (ev->key == IUI_KEY_DOWN || ev->key == IUI_KEY_UP ||
        ev->key == IUI_KEY_HOME || ev->key == IUI_KEY_END) {
        if (rt->item_count == 0u) return;
        iui_node_t cur = iui_focus_get(ev->ctx);
        int cur_pos = -1;
        for (uint32_t i = 0u; i < rt->item_count; i++) {
            if (iui_node_eq(rt->menu_rows[i], cur)) { cur_pos = (int)i; break; }
        }
        uint32_t nxt = 0u;
        if (ev->key == IUI_KEY_HOME)      nxt = 0u;
        else if (ev->key == IUI_KEY_END)  nxt = rt->item_count - 1u;
        else if (ev->key == IUI_KEY_DOWN) nxt = (cur_pos < 0) ? 0u : (uint32_t)((cur_pos + 1) % (int)rt->item_count);
        else                              nxt = (cur_pos < 0) ? (rt->item_count - 1u)
                                                              : (uint32_t)((cur_pos - 1 + (int)rt->item_count) % (int)rt->item_count);
        iui_focus_enter_keyboard_mode(ev->ctx);
        iui_focus_set(ev->ctx, rt->menu_rows[nxt]);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }

    if (ev->key == IUI_KEY_TAB) {
        int dir = (ev->mods & IUI_MOD_SHIFT) ? -1 : +1;
        iui_node_t anchor_ref = iui_node_is_alive(ev->ctx, rt->trigger_btn) ? rt->trigger_btn : IUI_NODE_NULL;
        rt->skip_restore_once = true;
        rt->is_open           = false;
        iui_node_set_display(ev->ctx, rt->popup, IUI_DISPLAY_NONE);
        iui_a11y_set_states(ev->ctx, rt->trigger_btn, IUI_A11Y_STATE_EXPANDED, false);
        ovl_set_open(ev->ctx, IUI_OVL_POPOVER, &rt->ovl_counted, false);
        iui_sig_set_bool(ev->ctx, rt->open_sig, false);
        if (!iui_node_is_null(anchor_ref)) iui_focus_set(ev->ctx, anchor_ref);
        else                               iui_focus_clear(ev->ctx);
        if (dir >= 0) (void)iui_focus_next(ev->ctx, ev->win);
        else          (void)iui_focus_prev(ev->ctx, ev->win);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

iui_node_t iui_build_nav_menu(iui_ctx_t *ctx, const iui_nav_menu_spec_t *spec) {
    iui_node_t host = iui_build_row(ctx, &(iui_row_t){ .align_y = IUI_CENTER, .gap = iui_rem(0.14f) });
    if (!spec || !spec->items || spec->item_count == 0u || iui_node_is_null(host)) return host;

    iui_node_t wroot = find_win_root_for_node(ctx, host);
    iui_node_t proot = find_portal_root_for_node(ctx, host);
    if (iui_node_is_null(proot)) proot = wroot;
    iui_win_t  win   = find_win_handle_for_node(ctx, host);
    const char *mlbl = (spec->menu_label && spec->menu_label[0]) ? spec->menu_label : "Navigation menu";

    iui_nav_menu_rt_t *rt = (iui_nav_menu_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_nav_menu_rt_t));
    if (!rt) return host;
    rt->ctx              = ctx;
    rt->alloc            = ctx->alloc;
    rt->win              = win;
    rt->win_root         = wroot;
    rt->host             = host;
    rt->item_count       = spec->item_count;
    rt->active_sig       = spec->active_sig;
    rt->open_sig         = iui_sig_bool(ctx, false);
    rt->collapse_below   = (spec->collapse_rem <= 0.0f && spec->collapse_below == IUI_BP_XS)
                         ? IUI_BP_XL : spec->collapse_below;
    rt->collapse_rem     = spec->collapse_rem;
    rt->show_active_pill = spec->show_active_pill;
    rt->last_active      = -2;

    rt->items           = (iui_nav_item_t *)iui_mem_calloc(&ctx->alloc, spec->item_count, sizeof(iui_nav_item_t));
    rt->owned_labels    = (char **)iui_mem_calloc(&ctx->alloc, spec->item_count, sizeof(char *));
    rt->owned_shortcuts = (char **)iui_mem_calloc(&ctx->alloc, spec->item_count, sizeof(char *));
    rt->inline_btns     = (iui_node_t *)iui_mem_calloc(&ctx->alloc, spec->item_count, sizeof(iui_node_t));
    rt->inline_lbls     = (iui_node_t *)iui_mem_calloc(&ctx->alloc, spec->item_count, sizeof(iui_node_t));
    rt->inline_bars     = (iui_node_t *)iui_mem_calloc(&ctx->alloc, spec->item_count, sizeof(iui_node_t));
    rt->menu_rows       = (iui_node_t *)iui_mem_calloc(&ctx->alloc, spec->item_count, sizeof(iui_node_t));
    rt->menu_checks     = (iui_node_t *)iui_mem_calloc(&ctx->alloc, spec->item_count, sizeof(iui_node_t));
    rt->item_uds        = (iui_nav_item_ud_t *)iui_mem_calloc(&ctx->alloc, (size_t)spec->item_count * 2u, sizeof(iui_nav_item_ud_t));
    if (!rt->items || !rt->owned_labels || !rt->owned_shortcuts || !rt->inline_btns ||
        !rt->inline_lbls || !rt->inline_bars || !rt->menu_rows || !rt->menu_checks || !rt->item_uds) {
        iui_nav_menu_cleanup(rt);
        return host;
    }
    memcpy(rt->items, spec->items, (size_t)spec->item_count * sizeof(iui_nav_item_t));
    for (uint32_t i = 0u; i < spec->item_count; i++) {
        if (spec->items[i].label) {
            rt->owned_labels[i] = iui_strdup_alloc(&ctx->alloc, spec->items[i].label);
            rt->items[i].label  = rt->owned_labels[i];
        }
        if (spec->items[i].shortcut) {
            rt->owned_shortcuts[i] = iui_strdup_alloc(&ctx->alloc, spec->items[i].shortcut);
            rt->items[i].shortcut  = rt->owned_shortcuts[i];
        }
    }

    iui_builder_push(ctx, host);

    /* 1. Wide single-row inline navigation buttons (quiet borderless rounded tonal pill) */
    rt->inline_row = iui_build_row(ctx, &(iui_row_t){ .gap = iui_rem(0.22f), .align_y = IUI_CENTER });
    iui_builder_push(ctx, rt->inline_row);
    for (uint32_t i = 0u; i < spec->item_count; i++) {
        rt->item_uds[i].rt        = rt;
        rt->item_uds[i].index     = i;
        rt->item_uds[i].from_menu = false;
        const char *lbl = rt->items[i].label ? rt->items[i].label : "";
        iui_node_t nb = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                        .pad = iui_pad_xy_rem(0.62f, 0.34f),
                        .min_h = iui_rem(2.15f), .no_shrink = true, .cursor = IUI_CURSOR_POINTER },
            .style  = { .bg_tok = IUI_TOK_NONE, .border_tok = IUI_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 9.0f },
            .role   = IUI_A11Y_ROLE_BUTTON,
            .a11y_label = lbl,
        });
        iui_a11y_set_states(ctx, nb, IUI_A11Y_STATE_FOCUSABLE, true);
        iui_builder_push(ctx, nb);
        rt->inline_lbls[i] = iui_build_text(ctx, lbl, &(iui_text_t){
            .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY,
            .non_selectable = true, .no_shrink = true,
        });
        rt->inline_bars[i] = IUI_NODE_NULL;
        iui_builder_pop(ctx);
        iui_node_on(ctx, nb, IUI_EV_CLICK,    false, iui_nav_menu_on_item_click, &rt->item_uds[i]);
        iui_node_on(ctx, nb, IUI_EV_KEY_DOWN, false, iui_nav_menu_on_item_key,   &rt->item_uds[i]);
        rt->inline_btns[i] = nb;
    }
    iui_builder_pop(ctx);

    /* 2. Collapsed Hamburger trigger button (>= 36x32px target, borderless tonal, optional active route pill on SM+) */
    rt->trigger_btn = iui_build_button(ctx, &(iui_btn_t){
        .icon       = IUI_ICON_MENU,
        .a11y_label = mlbl,
        .variant    = IUI_BTN_SURFACE,
        .on_click   = iui_nav_menu_on_trigger_click,
        .ud         = rt,
    });
    {
        iui_layout_in_t tli = *iui_node_get_layout(ctx, rt->trigger_btn);
        tli.display     = IUI_DISPLAY_NONE;
        tli.pad         = iui_pad_xy_rem(0.55f, 0.34f);
        tli.gap_x       = iui_rem(0.40f);
        tli.min_w       = iui_rem(2.40f);
        tli.min_h       = iui_rem(2.25f);
        tli.flex_shrink = 0.0f;
        iui_node_set_layout(ctx, rt->trigger_btn, &tli);
        iui_style_t tst = *iui_node_get_style(ctx, rt->trigger_btn);
        tst.border_w   = 0.0f;
        tst.border_tok = IUI_TOK_NONE;
        iui_node_set_style(ctx, rt->trigger_btn, &tst);
    }
    if (rt->show_active_pill) {
        iui_builder_push(ctx, rt->trigger_btn);
        rt->active_pill_txt = iui_build_text(ctx, "Menu", &(iui_text_t){
            .role           = IUI_TYPE_BODY,
            .fg_tok         = IUI_TOK_FG_PRIMARY,
            .non_selectable = true,
            .no_shrink      = true,
            .show_from_bp   = IUI_FROM_BP(IUI_BP_SM),
        });
        iui_build_icon(ctx, IUI_ICON_CHEVRON_DOWN, &(iui_icon_spec_t){
            .size_rem     = 0.85f,
            .fg_tok       = IUI_TOK_FG_SECONDARY,
            .show_from_bp = IUI_FROM_BP(IUI_BP_SM),
        });
        iui_builder_pop(ctx);
    }
    iui_node_on(ctx, rt->trigger_btn, IUI_EV_KEY_DOWN, false, iui_nav_menu_on_trigger_key, rt);

    iui_builder_pop(ctx);

    /* 3. Frosted dropdown navigation menu anchored cleanly below trigger_btn */
    if (!iui_node_is_null(proot)) {
        rt->popup = iui_node_create(ctx, IUI_NODE_BOX);
        iui_node_append(ctx, proot, rt->popup);
        {
            iui_layout_in_t pli = iui_layout_in_default();
            pli.display          = IUI_DISPLAY_NONE;
            pli.pos              = IUI_POS_ANCHORED;
            pli.anchor           = rt->trigger_btn;
            pli.anchor_side      = IUI_SIDE_BOTTOM;
            pli.anchor_align     = IUI_START;
            pli.anchor_offset_px = 6.0f;
            pli.flip_clamp       = true;
            pli.dir              = IUI_DIR_COL;
            pli.pad              = iui_pad_rem(0.40f);
            pli.gap_y            = iui_rem(0.18f);
            pli.min_w            = iui_rem(13.5f);
            pli.max_w            = iui_rem(19.5f);
            pli.max_h            = iui_rem(22.0f);
            pli.scroll_y         = true;
            pli.clip_overflow    = true;
            pli.auto_gutter      = true;
            iui_node_set_layout(ctx, rt->popup, &pli);

            iui_style_t pst = iui_style_default();
            pst.bg_kind          = IUI_BG_SOLID;
            pst.bg_tok           = IUI_TOK_SURFACE_POPOVER;
            pst.border_w         = 1.0f;
            pst.border_tok       = IUI_TOK_BORDER_SUBTLE;
            pst.radius           = iui_radii_all(ctx->tokens.rad_md);
            pst.elev             = IUI_ELEV_3;
            pst.inner_rim        = 0.15f;
            pst.backdrop_blur_px = 18.0f;
            pst.z_index          = 590;
            iui_node_set_style(ctx, rt->popup, &pst);

            iui_a11y_set_role(ctx, rt->popup, IUI_A11Y_ROLE_MENU);
            iui_a11y_set_label(ctx, rt->popup, mlbl);
        }

        iui_builder_push(ctx, rt->popup);
        for (uint32_t i = 0u; i < spec->item_count; i++) {
            uint32_t udi = spec->item_count + i;
            rt->item_uds[udi].rt        = rt;
            rt->item_uds[udi].index     = i;
            rt->item_uds[udi].from_menu = true;

            const char *lbl = rt->items[i].label ? rt->items[i].label : "";
            iui_node_t row = iui_build_box(ctx, &(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                            .gap = iui_rem(0.65f), .pad = iui_pad_xy_rem(0.65f, 0.40f),
                            .w = iui_pct(100.0f), .min_h = iui_rem(2.35f), .cursor = IUI_CURSOR_POINTER },
                .style  = { .radius_rem = 0.42f },
                .role   = IUI_A11Y_ROLE_MENUITEM,
                .a11y_label = lbl,
            });
            iui_a11y_set_states(ctx, row, IUI_A11Y_STATE_FOCUSABLE, true);
            iui_builder_push(ctx, row);
            {
                iui_node_t lhs = iui_build_row(ctx, &(iui_row_t){ .gap = iui_rem(0.50f), .align_y = IUI_CENTER });
                iui_builder_push(ctx, lhs);
                if (rt->items[i].icon != IUI_ICON_NONE) {
                    iui_build_icon(ctx, rt->items[i].icon, &(iui_icon_spec_t){
                        .size_rem = 1.0f, .fg_tok = IUI_TOK_FG_SECONDARY,
                    });
                }
                iui_build_text(ctx, lbl, &(iui_text_t){
                    .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .non_selectable = true,
                });
                iui_builder_pop(ctx);

                iui_node_t rhs = iui_build_row(ctx, &(iui_row_t){ .gap = iui_rem(0.45f), .align_y = IUI_CENTER });
                iui_builder_push(ctx, rhs);
                if (rt->items[i].shortcut && rt->items[i].shortcut[0]) {
                    iui_build_text(ctx, rt->items[i].shortcut, &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY,
                        .monospace = true, .non_selectable = true,
                    });
                }
                rt->menu_checks[i] = iui_build_icon(ctx, IUI_ICON_CHECK, &(iui_icon_spec_t){
                    .size_rem = 0.95f, .fg_tok = IUI_TOK_ACCENT_FG,
                });
                iui_builder_pop(ctx);
            }
            iui_builder_pop(ctx);

            iui_node_on(ctx, row, IUI_EV_CLICK, false, iui_nav_menu_on_item_click, &rt->item_uds[udi]);
            rt->menu_rows[i] = row;
        }
        iui_builder_pop(ctx);

        rt->down_lid = iui_node_on(ctx, wroot, IUI_EV_POINTER_DOWN, true, iui_nav_menu_on_outside, rt);
        rt->key_lid  = iui_node_on(ctx, wroot, IUI_EV_KEY_DOWN,     true, iui_nav_menu_on_win_key, rt);
    }

    iui_on_cleanup(ctx, iui_nav_menu_cleanup, rt);
    iui_effect_create(ctx, iui_nav_menu_sync_mode,   rt);
    iui_effect_create(ctx, iui_nav_menu_sync_active, rt);
    iui_effect_create(ctx, iui_nav_menu_sync_open,   rt);

    ctx->build_last = host;
    return host;
}

iui_node_t iui_w_nav_menu(iui_ctx_t *ctx, iui_node_t parent, const iui_nav_menu_spec_t *spec) {
    if (!ctx || iui_node_is_null(parent)) return IUI_NODE_NULL;
    iui_builder_push(ctx, parent);
    iui_node_t n = iui_build_nav_menu(ctx, spec);
    iui_builder_pop(ctx);
    return n;
}

/* ==================== 14. Selectable Syntax-Highlighted Code Block ==================== */

typedef struct {
    iui_alloc_t alloc;
    iui_node_t  text_node;
    char       *code;
    iui_lang_t  lang;
    char        lang_name[32];
    bool        show_copy_toast;
} iui_cblk_rt_t;

static void iui_cblk_free(void *ud) {
    iui_cblk_rt_t *rt = (iui_cblk_rt_t *)ud;
    if (!rt) return;
    iui_alloc_t a = rt->alloc;
    iui_mem_free(&a, rt->code);
    iui_mem_free(&a, rt);
}

static void iui_cblk_sync(iui_ctx_t *ctx, void *ud) {
    iui_cblk_rt_t *rt = (iui_cblk_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    if (!rt->code || (rt->lang == IUI_LANG_NONE && !rt->lang_name[0])) return;
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    uint32_t len = (uint32_t)strlen(rt->code);
    iui_text_span_t spans[256];
    uint32_t total_sp = 0u;
    bool in_blk = false;
    uint32_t pos = 0u;
    while (pos < len && total_sp < 256u) {
        uint32_t ls = pos;
        while (pos < len && rt->code[pos] != '\n') pos++;
        uint32_t llen = pos - ls;
        if (llen > 0u) {
            uint32_t n = rt->lang_name[0]
                ? iui_syntax_highlight_line_by_name(tok, rt->lang_name, rt->code + ls, llen,
                                                    in_blk, &in_blk, spans + total_sp, 256u - total_sp)
                : iui_syntax_highlight_line(tok, rt->lang, rt->code + ls, llen,
                                            in_blk, &in_blk, spans + total_sp, 256u - total_sp);
            for (uint32_t i = 0u; i < n; i++) spans[total_sp + i].start += ls;
            total_sp += n;
        }
        if (pos < len && rt->code[pos] == '\n') pos++;
    }
    iui_node_set_text_spans(ctx, rt->text_node, spans, total_sp);
}

static void iui_cblk_copy(iui_ev_t *ev, void *ud) {
    iui_cblk_rt_t *rt = (iui_cblk_rt_t *)ud;
    if (rt && rt->code) {
        iui_clipboard_set(ev->ctx, rt->code, strlen(rt->code));
        if (rt->show_copy_toast) {
            iui_win_t w = !iui_win_is_null(ev->win) ? ev->win : find_win_handle_for_node(ev->ctx, rt->text_node);
            iui_toast_mgr_t *tm = iui_win_toasts(ev->ctx, w);
            if (tm) iui_toast_push(tm, "Copied to clipboard", IUI_TONE_SUCCESS, 1800u);
        }
    }
}

iui_node_t iui_build_code_block_spec(iui_ctx_t *ctx, const iui_code_block_t *spec) {
    const char *code = (spec && spec->code) ? spec->code : "";
    iui_lang_t  lang = spec ? spec->lang : IUI_LANG_NONE;
    const char *lname = (spec && spec->lang_name && spec->lang_name[0]) ? spec->lang_name : NULL;
    const char *a11y  = (spec && spec->a11y_label) ? spec->a11y_label
                      : ((spec && spec->title) ? spec->title : "Code snippet");
    bool show_copy    = (spec && (spec->copy_button || spec->show_copy_toast));

    iui_node_t box = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_rem(0.0f), .gap = iui_px(0.0f),
                    .w = iui_pct(100.0f), .clip_overflow = true },
        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.65f, .elev = IUI_ELEV_1,
                    .inner_rim = 0.14f },
        .role   = IUI_A11Y_ROLE_REGION, .a11y_label = a11y,
    });
    if (iui_node_is_null(box)) return box;

    iui_cblk_rt_t *rt = (iui_cblk_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_cblk_rt_t));
    if (!rt) return box;
    rt->alloc           = ctx->alloc;
    rt->code            = iui_strdup_alloc(&ctx->alloc, code);
    rt->lang            = lang;
    rt->show_copy_toast = spec ? spec->show_copy_toast : false;
    if (lname) snprintf(rt->lang_name, sizeof(rt->lang_name), "%s", lname);

    const char *hdr_title = (spec && spec->title && spec->title[0]) ? spec->title
                          : (lname ? lname
                          : (lang == IUI_LANG_C11 ? "C11"
                          : (lang == IUI_LANG_JSON ? "JSON"
                          : (lang == IUI_LANG_SH ? "SH" : "TEXT"))));

    iui_builder_push(ctx, box);
    iui_node_t hdr = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                    .gap = iui_rem(0.45f), .wrap = true, .w = iui_pct(100.0f),
                    .pad = iui_pad_xy_rem(0.85f, 0.42f) },
        .style  = { .bg_tok = IUI_TOK_NONE },
    });
    iui_builder_push(ctx, hdr);
    iui_build_text(ctx, hdr_title, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true, .overflow = IUI_TEXT_ELLIPSIS });
    if (show_copy) {
        iui_node_t cbtn = iui_build_button(ctx, &(iui_btn_t){
            .label = "Copy", .icon = IUI_ICON_COPY, .variant = IUI_BTN_SURFACE, .on_click = iui_cblk_copy, .ud = rt,
        });
        uint32_t cbidx = 0u;
        if (iui_node_resolve(ctx, cbtn, &cbidx)) {
            iui_layout_in_t cli = *iui_node_get_layout(ctx, cbtn);
            cli.pad         = iui_pad_xy_rem(0.55f, 0.20f);
            cli.min_h       = iui_rem(2.05f);
            cli.flex_shrink = 0.0f;
            iui_node_set_layout(ctx, cbtn, &cli);
            iui_node_t clbl = iui_node_last_child(ctx, cbtn);
            if (iui_node_is_alive(ctx, clbl) && iui_node_kind(ctx, clbl) == IUI_NODE_TEXT) {
                iui_node_set_text_style(ctx, clbl, IUI_TYPE_SMALL, IUI_TOK_FG_PRIMARY,
                                        iui_rgba(0.0f, 0.0f, 0.0f, 0.0f), false);
            }
        }
    }
    iui_builder_pop(ctx);

    /* Crisp single bottom hairline separating code header from recessed buffer */
    (void)iui_build_box(ctx, &(iui_box_t){
        .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f) },
        .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE },
    });

    iui_node_t sc = iui_build_box(ctx, &(iui_box_t){
        .layout = { .w = iui_pct(100.0f), .pad = iui_pad_trbl_rem(0.60f, 0.75f, 0.85f, 0.75f),
                    .scroll_x = true, .clip_overflow = true, .auto_gutter = true },
        .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
    });
    iui_builder_push(ctx, sc);
    rt->text_node = iui_build_text(ctx, rt->code, &(iui_text_t){
        .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_PRIMARY, .monospace = true, .selectable = true,
    });
    iui_builder_pop(ctx);
    iui_builder_pop(ctx);

    iui_on_cleanup(ctx, iui_cblk_free, rt);
    iui_effect_create(ctx, iui_cblk_sync, rt);
    ctx->build_last = rt->text_node;
    return rt->text_node;
}

iui_node_t iui_build_code_block(iui_ctx_t *ctx, const char *code, iui_lang_t lang, const char *a11y_label) {
    iui_code_block_t spec;
    memset(&spec, 0, sizeof(spec));
    spec.code        = code;
    spec.lang        = lang;
    spec.a11y_label  = a11y_label;
    spec.copy_button = true;
    return iui_build_code_block_spec(ctx, &spec);
}

/* ==================== 14b. Shell Command Terminal Bar (IUI_SHELL_CMD) ==================== */

typedef struct {
    iui_alloc_t alloc;
    iui_ctx_t  *ctx;
    iui_scope_t owner_scope;
    iui_node_t  text_node;
    iui_node_t  copy_icon;
    iui_timer_t reset_timer;
    char       *cmd;
    bool        show_copy_toast;
} iui_shell_cmd_rt_t;

static void iui_shell_cmd_free(void *ud) {
    iui_shell_cmd_rt_t *rt = (iui_shell_cmd_rt_t *)ud;
    if (!rt) return;
    if (rt->ctx && !iui_timer_is_null(rt->reset_timer)) {
        iui_timer_cancel(rt->ctx, rt->reset_timer);
        rt->reset_timer = IUI_TIMER_NULL;
    }
    iui_alloc_t a = rt->alloc;
    iui_mem_free(&a, rt->cmd);
    iui_mem_free(&a, rt);
}

static void iui_shell_cmd_sync(iui_ctx_t *ctx, void *ud) {
    iui_shell_cmd_rt_t *rt = (iui_shell_cmd_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    if (!rt || !rt->cmd || !iui_node_is_alive(ctx, rt->text_node)) return;
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    uint32_t len = (uint32_t)strlen(rt->cmd);
    if (len == 0u) return;
    iui_text_span_t spans[96];
    uint32_t n = iui_syntax_highlight_line_by_name(tok, "sh", rt->cmd, len, false, NULL, spans, 96u);
    iui_node_set_text_spans(ctx, rt->text_node, spans, n);
}

static void iui_shell_cmd_reset_icon(iui_ctx_t *ctx, void *ud) {
    iui_shell_cmd_rt_t *rt = (iui_shell_cmd_rt_t *)ud;
    if (!rt) return;
    rt->reset_timer = IUI_TIMER_NULL;
    if (iui_node_is_alive(ctx, rt->copy_icon)) {
        iui_node_set_icon(ctx, rt->copy_icon, IUI_ICON_COPY, 0.95f,
                          IUI_TOK_FG_SECONDARY, iui_rgba(0.0f, 0.0f, 0.0f, 0.0f));
    }
}

static void iui_shell_cmd_on_copy(iui_ev_t *ev, void *ud) {
    iui_shell_cmd_rt_t *rt = (iui_shell_cmd_rt_t *)ud;
    if (!ev || !ev->ctx || !rt || !rt->cmd) return;
    iui_clipboard_set(ev->ctx, rt->cmd, strlen(rt->cmd));
    if (iui_node_is_alive(ev->ctx, rt->copy_icon)) {
        iui_node_set_icon(ev->ctx, rt->copy_icon, IUI_ICON_CHECK, 0.95f,
                          IUI_TOK_SUCCESS_FG, iui_rgba(0.0f, 0.0f, 0.0f, 0.0f));
    }
    if (!iui_timer_is_null(rt->reset_timer)) {
        iui_timer_cancel(ev->ctx, rt->reset_timer);
        rt->reset_timer = IUI_TIMER_NULL;
    }
    bool pushed = false;
    if (iui_scope_is_alive(ev->ctx, rt->owner_scope)) {
        iui_scope_push(ev->ctx, rt->owner_scope);
        pushed = true;
    }
    rt->reset_timer = iui_timer_after(ev->ctx, 1600u, iui_shell_cmd_reset_icon, rt);
    if (pushed) iui_scope_pop(ev->ctx);

    if (rt->show_copy_toast) {
        iui_win_t w = !iui_win_is_null(ev->win) ? ev->win : find_win_handle_for_node(ev->ctx, rt->text_node);
        iui_toast_mgr_t *tm = iui_win_toasts(ev->ctx, w);
        if (tm) iui_toast_push(tm, "Command copied to clipboard", IUI_TONE_SUCCESS, 1600u);
    }
}

iui_node_t iui_build_shell_cmd(iui_ctx_t *ctx, const iui_shell_cmd_t *spec) {
    const char *cmd    = (spec && spec->cmd) ? spec->cmd : "";
    const char *desc   = (spec && spec->desc && spec->desc[0]) ? spec->desc : NULL;
    const char *prompt = (spec && spec->prompt && spec->prompt[0]) ? spec->prompt : "$";

    char default_copy_a11y[128];
    snprintf(default_copy_a11y, sizeof(default_copy_a11y), "Copy command: %.100s", cmd);
    const char *copy_a11y = (spec && spec->a11y_label && spec->a11y_label[0])
                          ? spec->a11y_label : default_copy_a11y;

    iui_shell_cmd_rt_t *rt = (iui_shell_cmd_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_shell_cmd_rt_t));
    if (!rt) return IUI_NODE_NULL;
    rt->alloc           = ctx->alloc;
    rt->ctx             = ctx;
    rt->owner_scope     = iui_scope_current(ctx);
    rt->cmd             = iui_strdup_alloc(&ctx->alloc, cmd);
    rt->show_copy_toast = spec ? spec->show_copy_toast : false;

    iui_node_t outer = IUI_NODE_NULL;
    if (desc) {
        outer = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.38f),
                        .pad = iui_pad_xy_rem(0.60f, 0.52f), .w = iui_pct(100.0f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.45f },
        });
        if (iui_node_is_null(outer)) {
            iui_shell_cmd_free(rt);
            return IUI_NODE_NULL;
        }
        iui_builder_push(ctx, outer);
    }

    iui_node_t bar = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .gap = iui_rem(0.40f),
                    .pad = iui_pad_trbl_rem(0.10f, 0.22f, 0.10f, 0.60f), .w = iui_pct(100.0f) },
        .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.28f },
        .role   = IUI_A11Y_ROLE_REGION, .a11y_label = cmd[0] ? cmd : "Shell command",
    });
    if (iui_node_is_null(bar)) {
        if (desc) iui_builder_pop(ctx);
        iui_shell_cmd_free(rt);
        return IUI_NODE_NULL;
    }

    iui_builder_push(ctx, bar);

    iui_node_t p_node = iui_build_text(ctx, prompt, &(iui_text_t){
        .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_TERTIARY,
        .monospace = true, .no_shrink = true,
    });
    iui_node_set_pointer_events(ctx, p_node, IUI_PE_NONE);

    iui_node_t sc = iui_build_box(ctx, &(iui_box_t){
        .layout = { .w = iui_grow(1.0f), .min_w = iui_px(0.0f),
                    .pad = iui_pad_xy_rem(0.0f, 0.62f),
                    .scroll_x = true, .clip_overflow = true },
    });
    iui_builder_push(ctx, sc);
    rt->text_node = iui_build_text(ctx, rt->cmd ? rt->cmd : "", &(iui_text_t){
        .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_PRIMARY,
        .monospace = true, .selectable = true, .no_shrink = true,
    });
    iui_builder_pop(ctx);

    iui_node_t cbtn = iui_build_button(ctx, &(iui_btn_t){
        .a11y_label = copy_a11y,
        .variant    = IUI_BTN_GHOST,
        .on_click   = iui_shell_cmd_on_copy,
        .ud         = rt,
    });
    if (!iui_node_is_null(cbtn)) {
        uint32_t cbidx = 0u;
        if (iui_node_resolve(ctx, cbtn, &cbidx)) {
            ctx->nodes.layout_hot[cbidx].flex_shrink = 0.0f;
            iui_lh_set_pad(&ctx->nodes.layout_hot[cbidx], iui_pad_rem(0.32f));
            iui_layout_ext_t *clx = iui_node_layout_ext_ensure(ctx, cbidx);
            if (clx) {
                clx->min_w = iui_rem(2.15f);
                clx->min_h = iui_rem(2.15f);
            }
        }
        iui_builder_push(ctx, cbtn);
        rt->copy_icon = iui_build_icon(ctx, IUI_ICON_COPY, &(iui_icon_spec_t){
            .size_rem = 0.95f, .fg_tok = IUI_TOK_FG_SECONDARY,
        });
        iui_node_set_pointer_events(ctx, rt->copy_icon, IUI_PE_NONE);
        iui_builder_pop(ctx);
    }

    iui_builder_pop(ctx); /* bar */

    if (desc) {
        iui_build_text(ctx, desc, &(iui_text_t){
            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
        });
        iui_builder_pop(ctx); /* outer */
    }

    iui_on_cleanup(ctx, iui_shell_cmd_free, rt);
    iui_effect_create(ctx, iui_shell_cmd_sync, rt);

    iui_node_t root_ret = desc ? outer : bar;
    ctx->build_last = root_ret;
    return root_ret;
}

/* ==================== 15. Resizable Split Panes (H & V) ==================== */

typedef struct {
    iui_alloc_t alloc;
    iui_node_t  container;
    iui_node_t  pane_a;
    iui_node_t  handle;
    iui_node_t  pane_b;
    iui_sig_t   ratio;
    bool        vertical;
    float       def_ratio;
    float       min_ratio;
    float       max_ratio;
} iui_split_rt_t;

static void iui_split_free(void *ud) {
    iui_split_rt_t *rt = (iui_split_rt_t *)ud;
    if (!rt) return;
    iui_alloc_t a = rt->alloc;
    iui_mem_free(&a, rt);
}

static void iui_split_sync(iui_ctx_t *ctx, void *ud) {
    iui_split_rt_t *rt = (iui_split_rt_t *)ud;
    float r = iui_clampf(iui_sig_get_f32(ctx, rt->ratio), rt->min_ratio, rt->max_ratio);
    uint32_t aidx = 0u, bidx = 0u;
    if (iui_node_resolve(ctx, rt->pane_a, &aidx) && iui_node_resolve(ctx, rt->pane_b, &bidx)) {
        ctx->nodes.layout_hot[aidx].flex_grow = r;
        ctx->nodes.layout_hot[bidx].flex_grow = 1.0f - r;
        if (rt->vertical) {
            iui_lh_set_h(&ctx->nodes.layout_hot[aidx], iui_grow(r));
            iui_lh_set_h(&ctx->nodes.layout_hot[bidx], iui_grow(1.0f - r));
        } else {
            iui_lh_set_w(&ctx->nodes.layout_hot[aidx], iui_grow(r));
            iui_lh_set_w(&ctx->nodes.layout_hot[bidx], iui_grow(1.0f - r));
        }
        iui_node_mark_dirty(ctx, rt->container, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
    }
    iui_a11y_set_value_range(ctx, rt->handle, r, rt->min_ratio, rt->max_ratio);
}

static void iui_split_apply_ptr(iui_ev_t *ev, iui_split_rt_t *rt) {
    iui_rect_t cr = iui_node_rect(ev->ctx, rt->container);
    float span = rt->vertical ? cr.h : cr.w;
    if (span <= 1.0f) return;
    float rel = rt->vertical ? (ev->y - cr.y) : (ev->x - cr.x);
    float r = iui_clampf(rel / span, rt->min_ratio, rt->max_ratio);
    iui_sig_set_f32(ev->ctx, rt->ratio, r);
}

static void iui_split_down(iui_ev_t *ev, void *ud) {
    iui_split_rt_t *rt = (iui_split_rt_t *)ud;
    if (ev->button != 0u) return;
    iui_pointer_capture(ev->ctx, rt->handle);
    iui_split_apply_ptr(ev, rt);
}

static void iui_split_move(iui_ev_t *ev, void *ud) {
    iui_split_rt_t *rt = (iui_split_rt_t *)ud;
    if (iui_node_eq(iui_pointer_captured_node(ev->ctx), rt->handle)) {
        iui_split_apply_ptr(ev, rt);
    }
}

static void iui_split_up(iui_ev_t *ev, void *ud) {
    iui_split_rt_t *rt = (iui_split_rt_t *)ud;
    if (iui_node_eq(iui_pointer_captured_node(ev->ctx), rt->handle)) {
        iui_pointer_release(ev->ctx);
    }
}

static void iui_split_dbl(iui_ev_t *ev, void *ud) {
    iui_split_rt_t *rt = (iui_split_rt_t *)ud;
    iui_sig_set_f32(ev->ctx, rt->ratio, rt->def_ratio);
}

static void iui_split_key(iui_ev_t *ev, void *ud) {
    iui_split_rt_t *rt = (iui_split_rt_t *)ud;
    float cur = iui_sig_get_f32(ev->ctx, rt->ratio);
    float nxt = cur;
    if ((!rt->vertical && ev->key == IUI_KEY_LEFT) || (rt->vertical && ev->key == IUI_KEY_UP))       nxt = cur - 0.05f;
    else if ((!rt->vertical && ev->key == IUI_KEY_RIGHT) || (rt->vertical && ev->key == IUI_KEY_DOWN)) nxt = cur + 0.05f;
    else if (ev->key == IUI_KEY_HOME) nxt = rt->min_ratio;
    else if (ev->key == IUI_KEY_END)  nxt = rt->max_ratio;
    else if (ev->key == IUI_KEY_ENTER) nxt = rt->def_ratio;
    else return;
    iui_sig_set_f32(ev->ctx, rt->ratio, iui_clampf(nxt, rt->min_ratio, rt->max_ratio));
    ev->prevent_default = true;
}

iui_split_nodes_t iui_build_split_pane(iui_ctx_t *ctx, const iui_split_pane_t *spec) {
    iui_split_nodes_t out = { IUI_NODE_NULL, IUI_NODE_NULL, IUI_NODE_NULL, IUI_NODE_NULL };
    bool vert = spec ? spec->vertical : false;
    out.container = iui_build_box(ctx, &(iui_box_t){
        .layout = {
            .dir  = vert ? IUI_DIR_COL : IUI_DIR_ROW,
            .fill = spec ? spec->fill : false,
            .w    = (spec && spec->w.unit != IUI_LEN_AUTO) ? spec->w : iui_pct(100.0f),
            .h    = (spec && spec->h.unit != IUI_LEN_AUTO) ? spec->h
                  : ((spec && spec->fill) ? iui_grow(1.0f) : iui_rem(14.0f)),
        },
    });
    if (iui_node_is_null(out.container)) return out;

    iui_builder_push(ctx, out.container);
    out.pane_a = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_COL, .w = vert ? iui_pct(100.0f) : iui_grow(0.5f),
                    .h = vert ? iui_grow(0.5f) : iui_pct(100.0f) },
    });
    /* Sash handle: >= 24px target width/height or 2.15rem? Keep sleek visual rail inside 2.05rem/24px hit sash! */
    out.handle = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = vert ? IUI_DIR_ROW : IUI_DIR_COL, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                    .w = vert ? iui_pct(100.0f) : iui_rem(2.15f),
                    .h = vert ? iui_rem(2.15f)  : iui_pct(100.0f),
                    .min_w = iui_rem(2.15f), .min_h = iui_rem(2.15f) },
        .role   = IUI_A11Y_ROLE_SEPARATOR,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label : "Split pane divider",
    });
    uint32_t hidx = 0u;
    if (iui_node_resolve(ctx, out.handle, &hidx)) {
        ctx->nodes.style_hot[hidx].cursor = (uint8_t)(vert ? IUI_CURSOR_NS_RESIZE : IUI_CURSOR_EW_RESIZE);
    }
    iui_a11y_set_states(ctx, out.handle, IUI_A11Y_STATE_FOCUSABLE, true);
    /* Visual grip rail inside hit sash */
    iui_builder_push(ctx, out.handle);
    iui_build_box(ctx, &(iui_box_t){
        .layout = { .w = vert ? iui_rem(3.0f) : iui_px(3.0f), .h = vert ? iui_px(3.0f) : iui_rem(3.0f) },
        .style  = { .bg_tok = IUI_TOK_BORDER_STRONG, .radius_rem = 0.2f },
    });
    iui_builder_pop(ctx);

    out.pane_b = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_COL, .w = vert ? iui_pct(100.0f) : iui_grow(0.5f),
                    .h = vert ? iui_grow(0.5f) : iui_pct(100.0f) },
    });
    iui_builder_pop(ctx);

    /* Ensure panes clip overflow cleanly */
    uint32_t ai = 0u, bi = 0u;
    if (iui_node_resolve(ctx, out.pane_a, &ai)) ctx->nodes.layout_hot[ai].flags |= IUI_LH_CLIP_OVERFLOW;
    if (iui_node_resolve(ctx, out.pane_b, &bi)) ctx->nodes.layout_hot[bi].flags |= IUI_LH_CLIP_OVERFLOW;

    iui_split_rt_t *rt = (iui_split_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_split_rt_t));
    if (rt) {
        rt->alloc     = ctx->alloc;
        rt->container = out.container;
        rt->pane_a    = out.pane_a;
        rt->handle    = out.handle;
        rt->pane_b    = out.pane_b;
        rt->vertical  = vert;
        rt->def_ratio = (spec && spec->default_ratio > 0.05f && spec->default_ratio < 0.95f) ? spec->default_ratio : 0.5f;
        rt->min_ratio = (spec && spec->min_ratio > 0.05f) ? spec->min_ratio : 0.15f;
        rt->max_ratio = (spec && spec->max_ratio > rt->min_ratio) ? spec->max_ratio : 0.85f;
        rt->ratio     = (spec && !iui_sig_is_null(spec->ratio)) ? spec->ratio : iui_sig_f32(ctx, rt->def_ratio);
        iui_on_cleanup(ctx, iui_split_free, rt);
        iui_effect_create(ctx, iui_split_sync, rt);
        iui_node_on(ctx, out.handle, IUI_EV_POINTER_DOWN, false, iui_split_down, rt);
        iui_node_on(ctx, out.handle, IUI_EV_POINTER_MOVE, false, iui_split_move, rt);
        iui_node_on(ctx, out.handle, IUI_EV_POINTER_UP,   false, iui_split_up,   rt);
        iui_node_on(ctx, out.handle, IUI_EV_DBLCLICK,     false, iui_split_dbl,  rt);
        iui_node_on(ctx, out.handle, IUI_EV_KEY_DOWN,     false, iui_split_key,  rt);
    }
    ctx->build_last = out.container;
    return out;
}

/* ==================== 16. Key-Value Row ==================== */

iui_node_t iui_build_kv_row(iui_ctx_t *ctx, const iui_kv_row_t *spec) {
    iui_node_t row = iui_build_row(ctx, &(iui_row_t){
        .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .gap = iui_rem(0.55f),
        .wrap = true, .pad = iui_pad_xy_rem(0.25f, 0.25f), .w = iui_pct(100.0f),
    });
    if (!spec || iui_node_is_null(row)) return row;
    iui_builder_push(ctx, row);
    iui_build_text(ctx, spec->key ? spec->key : "", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
    iui_text_t vt = { .role = IUI_TYPE_BODY, .fg_tok = tone_fg_tok(spec->tone), .wrap = true, .selectable = spec->selectable };
    if (!iui_sig_is_null(spec->value_sig)) iui_build_text_bind(ctx, spec->value_sig, &vt);
    else                                   iui_build_text(ctx, spec->value ? spec->value : "", &vt);
    iui_builder_pop(ctx);
    ctx->build_last = row;
    return row;
}

/* ==================== 17. Selectable / Sortable Data Table ==================== */

typedef struct {
    iui_alloc_t  alloc;
    uint32_t     col_count;
    uint32_t     row_count;
    bool         interactive_rows;
    int32_t      hover_vr;
    char       **cells;
    uint32_t    *order;
    iui_node_t  *hdr_btns;
    iui_node_t  *hdr_icons;
    iui_node_t  *row_nodes;
    iui_node_t  *cell_nodes;
    iui_sig_t    sel_sig;
    iui_sig_t    sort_col_sig;
    iui_sig_t    sort_asc_sig;
    void       (*on_select)(iui_ctx_t *ctx, int32_t orig_row, void *ud);
    void        *ud;
} iui_table_rt_t;

typedef struct {
    iui_alloc_t     alloc;
    iui_table_rt_t *rt;
    uint32_t        idx;
} iui_tbl_ud_t;

static void iui_table_free(void *ud) {
    iui_table_rt_t *rt = (iui_table_rt_t *)ud;
    if (!rt) return;
    iui_alloc_t a = rt->alloc;
    for (uint32_t i = 0u; i < rt->row_count * rt->col_count; i++) iui_mem_free(&a, rt->cells[i]);
    iui_mem_free(&a, rt->cells);
    iui_mem_free(&a, rt->order);
    iui_mem_free(&a, rt->hdr_btns);
    iui_mem_free(&a, rt->hdr_icons);
    iui_mem_free(&a, rt->row_nodes);
    iui_mem_free(&a, rt->cell_nodes);
    iui_mem_free(&a, rt);
}

static void iui_tbl_ud_free(void *ud) {
    iui_tbl_ud_t *u = (iui_tbl_ud_t *)ud;
    if (!u) return;
    iui_alloc_t a = u->alloc;
    iui_mem_free(&a, u);
}

static void iui_table_paint_row_bg(iui_ctx_t *ctx, iui_table_rt_t *rt, uint32_t vr, bool is_sel) {
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!tok || vr >= rt->row_count) return;
    if (is_sel) {
        iui_node_set_bg_tok(ctx, rt->row_nodes[vr], IUI_TOK_SURFACE_TINTED);
    } else if (rt->interactive_rows && (int32_t)vr == rt->hover_vr) {
        iui_node_set_bg_color(ctx, rt->row_nodes[vr],
                              iui_rgba_a(tok->surface_elevated, tok->is_dark ? 0.72f : 0.78f));
    } else if ((vr & 1u) != 0u) {
        iui_node_set_bg_color(ctx, rt->row_nodes[vr],
                              iui_rgba_a(tok->surface_elevated, tok->is_dark ? 0.34f : 0.42f));
    } else {
        iui_node_set_bg_tok(ctx, rt->row_nodes[vr], IUI_TOK_NONE);
    }
}

static bool iui_table_parse_metric(const char *s, double *out_val, int *out_dim) {
    if (!s) return false;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return false;
    bool neg = false;
    if (*s == '-') { neg = true; s++; }
    else if (*s == '+') { s++; }
    if (!(*s >= '0' && *s <= '9') && !(*s == '.' && s[1] >= '0' && s[1] <= '9')) return false;

    double val = 0.0;
    while (*s >= '0' && *s <= '9') {
        val = val * 10.0 + (double)(*s - '0');
        s++;
    }
    if (*s == '.') {
        s++;
        double frac = 0.1;
        while (*s >= '0' && *s <= '9') {
            val += (double)(*s - '0') * frac;
            frac *= 0.1;
            s++;
        }
    }
    if (neg) val = -val;
    while (*s == ' ' || *s == '\t') s++;

    int dim = 0;
    double scale = 1.0;
    if (*s == '\0' || *s == '/') {
        dim = 0;
    } else if (*s == '%') {
        dim = 3;
    } else if (strncmp(s, "ns", 2) == 0 && (s[2] == '\0' || s[2] == '/' || s[2] == ' ')) {
        dim = 1; scale = 1e-9;
    } else if ((strncmp(s, "us", 2) == 0 && (s[2] == '\0' || s[2] == '/' || s[2] == ' ')) ||
               (strncmp(s, "\xC2\xB5s", 3) == 0 && (s[3] == '\0' || s[3] == '/' || s[3] == ' ')) ||
               (strncmp(s, "\xCE\xBCs", 3) == 0 && (s[3] == '\0' || s[3] == '/' || s[3] == ' '))) {
        dim = 1; scale = 1e-6;
    } else if (strncmp(s, "ms", 2) == 0 && (s[2] == '\0' || s[2] == '/' || s[2] == ' ')) {
        dim = 1; scale = 1e-3;
    } else if (s[0] == 's' && (s[1] == '\0' || s[1] == '/' || s[1] == ' ')) {
        dim = 1; scale = 1.0;
    } else if (strncmp(s, "TiB", 3) == 0) {
        dim = 2; scale = 1099511627776.0;
    } else if (strncmp(s, "TB", 2) == 0) {
        dim = 2; scale = 1e12;
    } else if (strncmp(s, "GiB", 3) == 0) {
        dim = 2; scale = 1073741824.0;
    } else if (strncmp(s, "GB", 2) == 0) {
        dim = 2; scale = 1e9;
    } else if (strncmp(s, "MiB", 3) == 0) {
        dim = 2; scale = 1048576.0;
    } else if (strncmp(s, "MB", 2) == 0) {
        dim = 2; scale = 1e6;
    } else if (strncmp(s, "KiB", 3) == 0) {
        dim = 2; scale = 1024.0;
    } else if (strncmp(s, "KB", 2) == 0) {
        dim = 2; scale = 1e3;
    } else if (s[0] == 'B' && (s[1] == '\0' || s[1] == '/' || s[1] == ' ')) {
        dim = 2; scale = 1.0;
    } else {
        return false;
    }

    *out_val = val * scale;
    *out_dim = dim;
    return true;
}

static int iui_table_compare_cells(const char *a, const char *b) {
    const char *sa = a ? a : "";
    const char *sb = b ? b : "";
    double va = 0.0, vb = 0.0;
    int da = 0, db = 0;
    if (iui_table_parse_metric(sa, &va, &da) && iui_table_parse_metric(sb, &vb, &db) && da == db) {
        if (va < vb) return -1;
        if (va > vb) return 1;
        return 0;
    }
    return strcmp(sa, sb);
}

static void iui_table_sync(iui_ctx_t *ctx, void *ud) {
    iui_table_rt_t *rt = (iui_table_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    int32_t scol = iui_sig_get_i32(ctx, rt->sort_col_sig);
    bool    sasc = iui_sig_get_bool(ctx, rt->sort_asc_sig);
    int32_t sel  = iui_sig_get_i32(ctx, rt->sel_sig);

    for (uint32_t r = 0u; r < rt->row_count; r++) rt->order[r] = r;
    if (scol >= 0 && (uint32_t)scol < rt->col_count) {
        for (uint32_t i = 1u; i < rt->row_count; i++) {
            uint32_t key = rt->order[i];
            const char *ks = rt->cells[key * rt->col_count + (uint32_t)scol];
            uint32_t j = i;
            while (j > 0u) {
                const char *ps = rt->cells[rt->order[j - 1u] * rt->col_count + (uint32_t)scol];
                int cmp = iui_table_compare_cells(ps, ks);
                if (sasc ? (cmp <= 0) : (cmp >= 0)) break;
                rt->order[j] = rt->order[j - 1u];
                j--;
            }
            rt->order[j] = key;
        }
    }

    for (uint32_t c = 0u; c < rt->col_count; c++) {
        if (iui_node_is_alive(ctx, rt->hdr_icons[c])) {
            bool active = ((int32_t)c == scol);
            iui_node_set_display(ctx, rt->hdr_icons[c], active ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE);
            if (active) {
                iui_node_set_icon(ctx, rt->hdr_icons[c],
                                  sasc ? IUI_ICON_CHEVRON_UP : IUI_ICON_CHEVRON_DOWN,
                                  0.85f, IUI_TOK_ACCENT_FG, iui_rgba(0, 0, 0, 0));
            }
        }
    }

    for (uint32_t vr = 0u; vr < rt->row_count; vr++) {
        uint32_t orig = rt->order[vr];
        bool is_sel = rt->interactive_rows && ((int32_t)orig == sel);
        iui_table_paint_row_bg(ctx, rt, vr, is_sel);
        iui_a11y_set_states(ctx, rt->row_nodes[vr], IUI_A11Y_STATE_SELECTED, is_sel);
        if (rt->interactive_rows && rt->col_count > 0u) {
            const char *c0 = rt->cells[orig * rt->col_count + 0u];
            const char *c1 = (rt->col_count > 1u) ? rt->cells[orig * rt->col_count + 1u] : NULL;
            char row_lbl[160];
            if (c0 && c0[0] && c1 && c1[0]) {
                snprintf(row_lbl, sizeof(row_lbl), "%.72s %.72s", c0, c1);
            } else if (c0 && c0[0]) {
                snprintf(row_lbl, sizeof(row_lbl), "%.144s", c0);
            } else {
                snprintf(row_lbl, sizeof(row_lbl), "Row %u", vr + 1u);
            }
            iui_a11y_set_label(ctx, rt->row_nodes[vr], row_lbl);
        }
        for (uint32_t c = 0u; c < rt->col_count; c++) {
            const char *txt = rt->cells[orig * rt->col_count + c];
            iui_node_set_text(ctx, rt->cell_nodes[vr * rt->col_count + c], txt ? txt : "");
        }
    }
}

static void iui_table_hdr_click(iui_ev_t *ev, void *ud) {
    iui_tbl_ud_t *u = (iui_tbl_ud_t *)ud;
    int32_t cur = iui_sig_get_i32(ev->ctx, u->rt->sort_col_sig);
    if (cur == (int32_t)u->idx) {
        iui_sig_set_bool(ev->ctx, u->rt->sort_asc_sig, !iui_sig_get_bool(ev->ctx, u->rt->sort_asc_sig));
    } else {
        IUI_BATCH(ev->ctx) {
            iui_sig_set_i32(ev->ctx, u->rt->sort_col_sig, (int32_t)u->idx);
            iui_sig_set_bool(ev->ctx, u->rt->sort_asc_sig, true);
        }
    }
}

static void iui_table_hdr_key(iui_ev_t *ev, void *ud) {
    if (ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_SPACE) {
        iui_table_hdr_click(ev, ud);
        ev->prevent_default = true;
    }
}

static void iui_table_hdr_enter(iui_ev_t *ev, void *ud) {
    iui_tbl_ud_t *u = (iui_tbl_ud_t *)ud;
    if (!u || !u->rt || u->idx >= u->rt->col_count) return;
    iui_node_set_bg_tok(ev->ctx, u->rt->hdr_btns[u->idx], IUI_TOK_SURFACE_HOVER);
}

static void iui_table_hdr_leave(iui_ev_t *ev, void *ud) {
    iui_tbl_ud_t *u = (iui_tbl_ud_t *)ud;
    if (!u || !u->rt || u->idx >= u->rt->col_count) return;
    iui_node_set_bg_tok(ev->ctx, u->rt->hdr_btns[u->idx], IUI_TOK_NONE);
}

static void iui_table_row_enter(iui_ev_t *ev, void *ud) {
    iui_tbl_ud_t *u = (iui_tbl_ud_t *)ud;
    if (!u || !u->rt || !u->rt->interactive_rows || u->idx >= u->rt->row_count) return;
    u->rt->hover_vr = (int32_t)u->idx;
    int32_t sel = iui_sig_get_i32(ev->ctx, u->rt->sel_sig);
    bool is_sel = ((int32_t)u->rt->order[u->idx] == sel);
    iui_table_paint_row_bg(ev->ctx, u->rt, u->idx, is_sel);
}

static void iui_table_row_leave(iui_ev_t *ev, void *ud) {
    iui_tbl_ud_t *u = (iui_tbl_ud_t *)ud;
    if (!u || !u->rt || !u->rt->interactive_rows || u->idx >= u->rt->row_count) return;
    if (u->rt->hover_vr == (int32_t)u->idx) u->rt->hover_vr = -1;
    int32_t sel = iui_sig_get_i32(ev->ctx, u->rt->sel_sig);
    bool is_sel = ((int32_t)u->rt->order[u->idx] == sel);
    iui_table_paint_row_bg(ev->ctx, u->rt, u->idx, is_sel);
}

static void iui_table_row_click(iui_ev_t *ev, void *ud) {
    iui_tbl_ud_t *u = (iui_tbl_ud_t *)ud;
    if (u->idx >= u->rt->row_count) return;
    int32_t orig = (int32_t)u->rt->order[u->idx];
    iui_sig_set_i32(ev->ctx, u->rt->sel_sig, orig);
    if (u->rt->on_select) u->rt->on_select(ev->ctx, orig, u->rt->ud);
}

static void iui_table_row_key(iui_ev_t *ev, void *ud) {
    iui_tbl_ud_t *u = (iui_tbl_ud_t *)ud;
    if (u->rt->row_count == 0u) return;
    if (ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_SPACE) {
        if (u->idx < u->rt->row_count) {
            int32_t orig = (int32_t)u->rt->order[u->idx];
            iui_sig_set_i32(ev->ctx, u->rt->sel_sig, orig);
            if (u->rt->on_select) u->rt->on_select(ev->ctx, orig, u->rt->ud);
            ev->prevent_default = true;
        }
        return;
    }
    int32_t nxt = (int32_t)u->idx;
    if (ev->key == IUI_KEY_DOWN)      nxt = (nxt + 1 < (int32_t)u->rt->row_count) ? (nxt + 1) : nxt;
    else if (ev->key == IUI_KEY_UP)   nxt = (nxt > 0) ? (nxt - 1) : 0;
    else if (ev->key == IUI_KEY_HOME) nxt = 0;
    else if (ev->key == IUI_KEY_END)  nxt = (int32_t)u->rt->row_count - 1;
    else return;
    int32_t orig = (int32_t)u->rt->order[nxt];
    iui_sig_set_i32(ev->ctx, u->rt->sel_sig, orig);
    iui_focus_set(ev->ctx, u->rt->row_nodes[nxt]);
    if (u->rt->on_select) u->rt->on_select(ev->ctx, orig, u->rt->ud);
    ev->prevent_default = true;
}

iui_node_t iui_build_table(iui_ctx_t *ctx, const iui_table_t *spec) {
    iui_node_t tbl = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f) },
        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.70f, .elev = IUI_ELEV_1,
                    .inner_rim = 0.14f },
        .role   = IUI_A11Y_ROLE_TABLE,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label : "Data table",
    });
    if (!spec || spec->col_count == 0u || iui_node_is_null(tbl)) return tbl;
    {
        uint32_t tbl_idx = 0u;
        if (iui_node_resolve(ctx, tbl, &tbl_idx)) {
            ctx->nodes.layout_hot[tbl_idx].flags |= (IUI_LH_SCROLL_X | IUI_LH_CLIP_OVERFLOW);
        }
    }

    bool interactive_rows = (spec->on_select != NULL) || !iui_sig_is_null(spec->selected_row);

    iui_table_rt_t *rt = (iui_table_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_table_rt_t));
    if (!rt) return tbl;
    rt->alloc            = ctx->alloc;
    rt->col_count        = spec->col_count;
    rt->row_count        = spec->row_count;
    rt->interactive_rows = interactive_rows;
    rt->hover_vr         = -1;
    rt->sel_sig          = !iui_sig_is_null(spec->selected_row) ? spec->selected_row : iui_sig_i32(ctx, -1);
    rt->sort_col_sig     = !iui_sig_is_null(spec->sort_col)     ? spec->sort_col     : iui_sig_i32(ctx, -1);
    rt->sort_asc_sig     = !iui_sig_is_null(spec->sort_asc)     ? spec->sort_asc     : iui_sig_bool(ctx, true);
    rt->on_select        = spec->on_select;
    rt->ud               = spec->ud;
    rt->hdr_btns         = (iui_node_t *)iui_mem_calloc(&ctx->alloc, spec->col_count, sizeof(iui_node_t));
    rt->hdr_icons        = (iui_node_t *)iui_mem_calloc(&ctx->alloc, spec->col_count, sizeof(iui_node_t));
    if (spec->row_count > 0u) {
        rt->order      = (uint32_t *)iui_mem_calloc(&ctx->alloc, spec->row_count, sizeof(uint32_t));
        rt->row_nodes  = (iui_node_t *)iui_mem_calloc(&ctx->alloc, spec->row_count, sizeof(iui_node_t));
        rt->cell_nodes = (iui_node_t *)iui_mem_calloc(&ctx->alloc, spec->row_count * spec->col_count, sizeof(iui_node_t));
        rt->cells      = (char **)iui_mem_calloc(&ctx->alloc, spec->row_count * spec->col_count, sizeof(char *));
        for (uint32_t i = 0u; i < spec->row_count * spec->col_count; i++) {
            rt->cells[i] = iui_strdup_alloc(&ctx->alloc, (spec->cells && spec->cells[i]) ? spec->cells[i] : "");
        }
    }

    iui_builder_push(ctx, tbl);
    /* Inner full-width or horizontally-scrollable table canvas so narrow viewports never crush columns */
    iui_node_t inner = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f),
                    .min_w = iui_rem((float)spec->col_count * 8.0f) },
    });
    iui_builder_push(ctx, inner);
    /* Header row (clean transparent editorial header separated by hairline) */
    iui_node_t hrow = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .w = iui_pct(100.0f),
                    .pad = iui_pad_xy_rem(0.45f, 0.45f) },
        .style  = { .bg_tok = IUI_TOK_NONE },
        .role   = IUI_A11Y_ROLE_ROW,
    });
    iui_builder_push(ctx, hrow);
    for (uint32_t c = 0u; c < spec->col_count; c++) {
        float w = spec->cols[c].weight > 0.0f ? spec->cols[c].weight : 1.0f;
        const char *title = spec->cols[c].title ? spec->cols[c].title : "Col";
        iui_node_t hc = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .gap = iui_rem(0.30f),
                        .pad = iui_pad_xy_rem(0.75f, 0.25f), .w = iui_grow(w), .min_h = iui_rem(2.30f) },
            .role   = spec->cols[c].sortable ? IUI_A11Y_ROLE_BUTTON : IUI_A11Y_ROLE_CELL,
            .a11y_label = title,
        });
        uint32_t hidx = 0u;
        if (iui_node_resolve(ctx, hc, &hidx)) {
            ctx->nodes.layout_hot[hidx].flex_grow = w;
            if (spec->cols[c].sortable) ctx->nodes.style_hot[hidx].cursor = (uint8_t)IUI_CURSOR_POINTER;
        }
        if (spec->cols[c].sortable) iui_a11y_set_states(ctx, hc, IUI_A11Y_STATE_FOCUSABLE, true);
        iui_builder_push(ctx, hc);
        iui_build_text(ctx, title, &(iui_text_t){
            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .non_selectable = true,
        });
        if (spec->cols[c].sortable) {
            rt->hdr_icons[c] = iui_build_icon(ctx, IUI_ICON_CHEVRON_UP, &(iui_icon_spec_t){
                .size_rem = 0.85f, .fg_tok = IUI_TOK_ACCENT_FG,
            });
            iui_node_set_display(ctx, rt->hdr_icons[c], IUI_DISPLAY_NONE);
            iui_tbl_ud_t *u = (iui_tbl_ud_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_tbl_ud_t));
            if (u) {
                u->alloc = ctx->alloc;
                u->rt    = rt;
                u->idx   = c;
                iui_on_cleanup(ctx, iui_tbl_ud_free, u);
                iui_node_on(ctx, hc, IUI_EV_CLICK,         false, iui_table_hdr_click, u);
                iui_node_on(ctx, hc, IUI_EV_KEY_DOWN,      false, iui_table_hdr_key,   u);
                iui_node_on(ctx, hc, IUI_EV_POINTER_ENTER, false, iui_table_hdr_enter, u);
                iui_node_on(ctx, hc, IUI_EV_POINTER_LEAVE, false, iui_table_hdr_leave, u);
            }
        }
        iui_builder_pop(ctx);
        rt->hdr_btns[c] = hc;
    }
    iui_builder_pop(ctx);

    /* Subtle 1px horizontal hairline header divider (zero heavy gridlines) */
    {
        iui_node_t hdiv = iui_build_box(ctx, &(iui_box_t){
            .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f) },
            .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE },
        });
        iui_node_set_pointer_events(ctx, hdiv, IUI_PE_NONE);
    }

    /* Data rows with 1px hairline separators and generous breathing room */
    for (uint32_t r = 0u; r < spec->row_count; r++) {
        if (r > 0u) {
            iui_node_t rdiv = iui_build_box(ctx, &(iui_box_t){
                .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f) },
                .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE },
            });
            iui_node_set_pointer_events(ctx, rdiv, IUI_PE_NONE);
        }
        iui_node_t dr = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .w = iui_pct(100.0f),
                        .pad = iui_pad_xy_rem(0.35f, 0.55f), .min_h = iui_rem(2.55f) },
            .role   = IUI_A11Y_ROLE_ROW,
        });
        if (interactive_rows) {
            uint32_t ridx = 0u;
            if (iui_node_resolve(ctx, dr, &ridx)) ctx->nodes.style_hot[ridx].cursor = (uint8_t)IUI_CURSOR_POINTER;
            iui_a11y_set_states(ctx, dr, IUI_A11Y_STATE_FOCUSABLE, true);
        }
        iui_builder_push(ctx, dr);
        for (uint32_t c = 0u; c < spec->col_count; c++) {
            float w = spec->cols[c].weight > 0.0f ? spec->cols[c].weight : 1.0f;
            iui_node_t cell = iui_build_box(ctx, &(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER,
                            .pad = iui_pad_xy_rem(0.75f, 0.05f), .w = iui_grow(w) },
                .role   = IUI_A11Y_ROLE_CELL,
            });
            uint32_t cidx = 0u;
            if (iui_node_resolve(ctx, cell, &cidx)) ctx->nodes.layout_hot[cidx].flex_grow = w;
            iui_builder_push(ctx, cell);
            rt->cell_nodes[r * spec->col_count + c] = iui_build_text(ctx, "", &(iui_text_t){
                .role   = IUI_TYPE_SMALL,
                .fg_tok = (c == 0u) ? IUI_TOK_FG_PRIMARY : IUI_TOK_FG_SECONDARY,
                .wrap   = true,
            });
            iui_builder_pop(ctx);
        }
        iui_builder_pop(ctx);
        rt->row_nodes[r] = dr;

        if (interactive_rows) {
            iui_tbl_ud_t *u = (iui_tbl_ud_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_tbl_ud_t));
            if (u) {
                u->alloc = ctx->alloc;
                u->rt    = rt;
                u->idx   = r;
                iui_on_cleanup(ctx, iui_tbl_ud_free, u);
                iui_node_on(ctx, dr, IUI_EV_POINTER_ENTER, false, iui_table_row_enter, u);
                iui_node_on(ctx, dr, IUI_EV_POINTER_LEAVE, false, iui_table_row_leave, u);
                iui_node_on(ctx, dr, IUI_EV_CLICK,         false, iui_table_row_click, u);
                iui_node_on(ctx, dr, IUI_EV_KEY_DOWN,      false, iui_table_row_key,   u);
            }
        }
    }
    iui_builder_pop(ctx);
    iui_builder_pop(ctx);

    iui_on_cleanup(ctx, iui_table_free, rt);
    iui_effect_create(ctx, iui_table_sync, rt);
    ctx->build_last = tbl;
    return tbl;
}

/* ==================== 18. Live Vector Sparkline / Area Chart ==================== */

typedef struct {
    iui_alloc_t  alloc;
    iui_node_t   vec_node;
    const float *samples;
    uint32_t     count;
    iui_sig_t    ver_sig;
    iui_tone_t   tone;
    bool         area_fill;
    bool         fixed_range;
    float        range_min;
    float        range_max;
} iui_spark_rt_t;

static void iui_spark_free(void *ud) {
    iui_spark_rt_t *rt = (iui_spark_rt_t *)ud;
    if (!rt) return;
    iui_alloc_t a = rt->alloc;
    iui_mem_free(&a, rt);
}

static void iui_spark_sync(iui_ctx_t *ctx, void *ud) {
    iui_spark_rt_t *rt = (iui_spark_rt_t *)ud;
    if (!iui_sig_is_null(rt->ver_sig)) (void)iui_sig_get_i32(ctx, rt->ver_sig);
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    if (!rt->samples || rt->count < 2u) return;

    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    const float vb_w = 100.0f;
    const float vb_h = 100.0f;

    float mn, mx;
    if (rt->fixed_range && rt->range_max > rt->range_min) {
        mn = rt->range_min;
        mx = rt->range_max;
    } else {
        mn = rt->samples[0];
        mx = rt->samples[0];
        for (uint32_t i = 1u; i < rt->count; i++) {
            if (rt->samples[i] < mn) mn = rt->samples[i];
            if (rt->samples[i] > mx) mx = rt->samples[i];
        }
        if (mx - mn < 1e-4f) { mn -= 1.0f; mx += 1.0f; }
    }

    /* Emit in normalized [0..100] x [0..100] viewBox coords so the sparkline
     * always fills 100% of its solved container width & height on mount AND resize! */
    iui_path_t p;
    iui_path_init(&p, ctx->alloc);
    const float pad_x = 1.5f;
    const float pad_y = 8.0f;
    for (uint32_t i = 0u; i < rt->count; i++) {
        float t = (float)i / (float)(rt->count - 1u);
        float norm = iui_clampf((rt->samples[i] - mn) / (mx - mn), 0.0f, 1.0f);
        float px = pad_x + t * (vb_w - pad_x * 2.0f);
        float py = (vb_h - pad_y) - norm * (vb_h - pad_y * 2.0f);
        if (i == 0u) iui_path_move_to(&p, px, py);
        else         iui_path_line_to(&p, px, py);
    }
    if (rt->area_fill) {
        iui_path_line_to(&p, vb_w - pad_x, vb_h - pad_y);
        iui_path_line_to(&p, pad_x, vb_h - pad_y);
        iui_path_close(&p);
    }
    iui_rgba_t col  = tone_color_resolved(tok, rt->tone);
    iui_rgba_t fill = rt->area_fill ? iui_rgba_a(col, tok->is_dark ? 0.22f : 0.16f) : iui_rgba(0, 0, 0, 0);
    iui_node_set_vector(ctx, rt->vec_node, p.cmds, p.count, fill, col, 2.0f);
    iui_node_set_vector_viewbox(ctx, rt->vec_node, vb_w, vb_h);
    iui_path_free(&p);
}

iui_node_t iui_build_sparkline(iui_ctx_t *ctx, const iui_sparkline_t *spec) {
    iui_node_t box = iui_build_box(ctx, &(iui_box_t){
        .layout = {
            .w = (spec && spec->w.unit != IUI_LEN_AUTO) ? spec->w : iui_pct(100.0f),
            .h = (spec && spec->h.unit != IUI_LEN_AUTO) ? spec->h : iui_rem(4.0f),
        },
        .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.50f },
        .role   = IUI_A11Y_ROLE_IMAGE,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label : "Sparkline chart",
    });
    if (!spec || iui_node_is_null(box)) return box;

    iui_node_t vn = iui_node_create(ctx, IUI_NODE_VECTOR);
    iui_node_append(ctx, box, vn);
    {
        iui_layout_in_t li = iui_layout_in_default();
        li.width  = iui_pct(100.0f);
        li.height = iui_pct(100.0f);
        iui_node_set_layout(ctx, vn, &li);
    }

    iui_spark_rt_t *rt = (iui_spark_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_spark_rt_t));
    if (rt) {
        rt->alloc     = ctx->alloc;
        rt->vec_node  = vn;
        rt->samples   = spec->samples;
        rt->count     = spec->count;
        rt->ver_sig   = spec->version_sig;
        rt->tone        = spec->tone;
        rt->area_fill   = spec->area_fill;
        rt->fixed_range = spec->fixed_range;
        rt->range_min   = spec->range_min;
        rt->range_max   = spec->range_max;
        iui_on_cleanup(ctx, iui_spark_free, rt);
        iui_effect_create(ctx, iui_spark_sync, rt);
    }
    ctx->build_last = vn;
    return vn;
}

/* ==================== 19. 100k-Row Virtualized List Wrapper ==================== */

typedef struct {
    iui_alloc_t         alloc;
    iui_node_t          scroll_box;
    iui_virtual_list_t *vl;
    iui_sig_t           total_sig;
    iui_sig_t           sel_sig;
    float               row_h_rem;
} iui_vlist_wrap_rt_t;

static void iui_vlist_wrap_free(void *ud) {
    iui_vlist_wrap_rt_t *rt = (iui_vlist_wrap_rt_t *)ud;
    if (!rt) return;
    iui_alloc_t a = rt->alloc;
    iui_mem_free(&a, rt);
}

static void iui_vlist_key(iui_ev_t *ev, void *ud) {
    iui_vlist_wrap_rt_t *rt = (iui_vlist_wrap_rt_t *)ud;
    int32_t tot = iui_sig_get_i32(ev->ctx, rt->total_sig);
    if (tot <= 0 || iui_sig_is_null(rt->sel_sig)) return;
    int32_t cur = iui_sig_get_i32(ev->ctx, rt->sel_sig);
    int32_t nxt = cur;
    if (ev->key == IUI_KEY_DOWN)           nxt = cur + 1;
    else if (ev->key == IUI_KEY_UP)        nxt = cur - 1;
    else if (ev->key == IUI_KEY_PAGE_DOWN) nxt = cur + 10;
    else if (ev->key == IUI_KEY_PAGE_UP)   nxt = cur - 10;
    else if (ev->key == IUI_KEY_HOME)      nxt = 0;
    else if (ev->key == IUI_KEY_END)       nxt = tot - 1;
    else return;
    if (nxt < 0) nxt = 0;
    if (nxt >= tot) nxt = tot - 1;
    iui_sig_set_i32(ev->ctx, rt->sel_sig, nxt);
    float row_h = rt->row_h_rem * ev->ctx->tokens.rem_px;
    float target_y = (float)nxt * row_h;
    const iui_layout_out_t *lo = iui_node_get_rect_out(ev->ctx, rt->scroll_box);
    if (lo) {
        float sy = lo->scroll_y;
        float vh = lo->rect.h > 1.0f ? lo->rect.h : 200.0f;
        if (target_y < sy) sy = target_y;
        else if (target_y + row_h > sy + vh) sy = target_y + row_h - vh;
        iui_node_set_scroll(ev->ctx, rt->scroll_box, 0.0f, sy);
        iui_virtual_list_sync(ev->ctx, rt->vl);
    }
    ev->prevent_default = true;
}

static void iui_vlist_sel_effect(iui_ctx_t *ctx, void *ud) {
    iui_vlist_wrap_rt_t *rt = (iui_vlist_wrap_rt_t *)ud;
    if (!rt || !rt->vl || iui_sig_is_null(rt->sel_sig)) return;
    int32_t sel = iui_sig_get_i32(ctx, rt->sel_sig);
    iui_virtual_list_set_selected(ctx, rt->vl, sel);
}

iui_vlist_nodes_t iui_build_vlist(iui_ctx_t *ctx, const iui_vlist_t *spec) {
    iui_vlist_nodes_t out = { IUI_NODE_NULL, NULL };
    if (!spec) return out;
    out.scroll_box = iui_build_box(ctx, &(iui_box_t){
        .layout = {
            .fill = spec->fill,
            .w    = (spec->w.unit != IUI_LEN_AUTO) ? spec->w : iui_pct(100.0f),
            .h    = (spec->h.unit != IUI_LEN_AUTO) ? spec->h
                  : (spec->fill ? iui_grow(1.0f) : iui_rem(14.0f)),
        },
        .style = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_NONE,
                   .border_w = 0.0f, .radius_rem = 0.55f },
        .role  = IUI_A11Y_ROLE_LIST,
        .a11y_label = spec->a11y_label ? spec->a11y_label : "Virtual list",
    });
    if (iui_node_is_null(out.scroll_box)) return out;
    uint32_t sidx = 0u;
    if (iui_node_resolve(ctx, out.scroll_box, &sidx)) {
        ctx->nodes.layout_hot[sidx].flags |= (IUI_LH_SCROLL_X | IUI_LH_SCROLL_Y | IUI_LH_CLIP_OVERFLOW | IUI_LH_AUTO_GUTTER);
    }
    iui_a11y_set_states(ctx, out.scroll_box, IUI_A11Y_STATE_FOCUSABLE, true);

    float rh = spec->row_height_rem > 0.5f ? spec->row_height_rem : 2.25f;
    uint32_t ov = spec->overscan ? spec->overscan : 3u;
    out.vl = iui_virtual_list_create(ctx, out.scroll_box, spec->total_count, rh, ov,
                                     spec->key_fn, spec->mount_row, spec->ud);

    iui_vlist_wrap_rt_t *rt = (iui_vlist_wrap_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_vlist_wrap_rt_t));
    if (rt) {
        rt->alloc      = ctx->alloc;
        rt->scroll_box = out.scroll_box;
        rt->vl         = out.vl;
        rt->total_sig  = spec->total_count;
        rt->sel_sig    = spec->selected_index;
        rt->row_h_rem  = rh;
        iui_on_cleanup(ctx, iui_vlist_wrap_free, rt);
        iui_node_on(ctx, out.scroll_box, IUI_EV_KEY_DOWN, false, iui_vlist_key, rt);
        if (!iui_sig_is_null(rt->sel_sig)) {
            iui_effect_create(ctx, iui_vlist_sel_effect, rt);
        }
    }
    ctx->build_last = out.scroll_box;
    return out;
}

/* ==================== 20. Collapsible Virtualized Tree View ==================== */

#define IUI_TREE_MAX_DEPTH 64u

typedef struct {
    uint32_t item_idx;
    uint32_t depth;
} iui_tree_vis_t;

typedef struct {
    uint32_t parent_id;
    uint32_t head;
    uint32_t tail;
    uint8_t  used;
    uint8_t  expanded_done;
} iui_tree_bucket_t;

struct iui_tree_rt {
    iui_alloc_t         alloc;
    iui_ctx_t          *ctx;
    iui_node_t          scroll_box;
    iui_virtual_list_t *vl;
    iui_tree_item_t    *items;
    uint32_t            count;
    iui_tree_vis_t     *vis;
    uint32_t            vis_count;
    uint8_t            *visited;
    uint32_t           *next_sib;
    iui_tree_bucket_t  *buckets;
    uint32_t            bucket_cap;
    iui_sig_t           vis_count_sig;
    iui_sig_t           sel_id_sig;
    iui_sig_t           rev_sig;
    void              (*on_activate)(iui_ctx_t *ctx, uint32_t item_id, void *ud);
    void              (*on_toggle)(iui_ctx_t *ctx, uint32_t item_id, bool expanded, void *ud);
    void               *ud;
};

typedef struct {
    iui_alloc_t    alloc;
    iui_tree_rt_t *rt;
    uint32_t       item_idx;
} iui_tree_row_ud_t;

static void iui_tree_cleanup(void *ud) {
    iui_tree_rt_t *rt = (iui_tree_rt_t *)ud;
    if (!rt) return;
    iui_alloc_t a = rt->alloc;
    iui_mem_free(&a, rt->vis);
    iui_mem_free(&a, rt->visited);
    iui_mem_free(&a, rt->next_sib);
    iui_mem_free(&a, rt->buckets);
    iui_mem_free(&a, rt);
}

static void iui_tree_row_ud_free(void *ud) {
    iui_tree_row_ud_t *u = (iui_tree_row_ud_t *)ud;
    if (!u) return;
    iui_alloc_t a = u->alloc;
    iui_mem_free(&a, u);
}

static iui_tree_bucket_t *tree_bucket_find(iui_tree_rt_t *rt, uint32_t parent_id, bool create) {
    if (!rt->buckets || rt->bucket_cap == 0u) return NULL;
    uint32_t mask = rt->bucket_cap - 1u;
    uint32_t slot = (parent_id * 2654435761u) & mask;
    for (uint32_t probe = 0u; probe < rt->bucket_cap; probe++) {
        iui_tree_bucket_t *b = &rt->buckets[slot];
        if (!b->used) {
            if (!create) return NULL;
            b->parent_id     = parent_id;
            b->head          = IUI_INVALID_IDX;
            b->tail          = IUI_INVALID_IDX;
            b->used          = 1u;
            b->expanded_done = 0u;
            return b;
        }
        if (b->parent_id == parent_id) return b;
        slot = (slot + 1u) & mask;
    }
    return NULL;
}

static void tree_flatten_rec(iui_tree_rt_t *rt, uint32_t parent_id, uint32_t depth) {
    if (depth >= IUI_TREE_MAX_DEPTH || rt->vis_count >= rt->count) return;
    iui_tree_bucket_t *b = tree_bucket_find(rt, parent_id, false);
    if (!b || b->expanded_done) return;
    b->expanded_done = 1u;
    for (uint32_t cur = b->head; cur != IUI_INVALID_IDX && rt->vis_count < rt->count; cur = rt->next_sib[cur]) {
        if (rt->visited[cur]) continue;
        rt->visited[cur] = 1u;
        rt->vis[rt->vis_count].item_idx = cur;
        rt->vis[rt->vis_count].depth    = depth;
        rt->vis_count++;
        if (rt->items[cur].has_children && rt->items[cur].expanded && depth + 1u < IUI_TREE_MAX_DEPTH) {
            tree_flatten_rec(rt, rt->items[cur].id, depth + 1u);
        }
    }
}

static void tree_rebuild_visible(iui_ctx_t *ctx, iui_tree_rt_t *rt) {
    rt->vis_count = 0u;
    if (rt->count > 0u && rt->items && rt->vis && rt->visited && rt->next_sib && rt->buckets && rt->bucket_cap > 0u) {
        memset(rt->visited, 0, (size_t)rt->count);
        memset(rt->buckets, 0, (size_t)rt->bucket_cap * sizeof(iui_tree_bucket_t));
        for (uint32_t i = 0u; i < rt->count; i++) {
            rt->next_sib[i] = IUI_INVALID_IDX;
            iui_tree_bucket_t *b = tree_bucket_find(rt, rt->items[i].parent_id, true);
            if (!b) continue;
            if (b->head == IUI_INVALID_IDX) {
                b->head = i;
                b->tail = i;
            } else {
                rt->next_sib[b->tail] = i;
                b->tail               = i;
            }
        }
        tree_flatten_rec(rt, 0u, 0u);
    }
    IUI_BATCH(ctx) {
        iui_sig_set_i32(ctx, rt->vis_count_sig, (int32_t)rt->vis_count);
        iui_sig_set_i32(ctx, rt->rev_sig, iui_sig_get_i32(ctx, rt->rev_sig) + 1);
    }
    if (rt->vl) iui_virtual_list_sync(ctx, rt->vl);
}

static uint64_t tree_virt_key(uint32_t index, void *ud) {
    iui_tree_rt_t *rt = (iui_tree_rt_t *)ud;
    if (index >= rt->vis_count) return (uint64_t)index;
    uint32_t ii = rt->vis[index].item_idx;
    /* Include expanded bit + rev so toggling updates chevron & selection cleanly */
    uint64_t exp = rt->items[ii].expanded ? 1u : 0u;
    uint64_t sel = (!iui_sig_is_null(rt->sel_id_sig) &&
                    (uint32_t)iui_sig_get_i32(rt->ctx, rt->sel_id_sig) == rt->items[ii].id) ? 1u : 0u;
    return ((uint64_t)rt->items[ii].id << 8) | (exp << 1) | sel;
}

static void tree_on_chev_click(iui_ev_t *ev, void *ud) {
    iui_tree_row_ud_t *u = (iui_tree_row_ud_t *)ud;
    iui_tree_item_t *it = &u->rt->items[u->item_idx];
    if (it->has_children) {
        it->expanded = !it->expanded;
        if (u->rt->on_toggle) u->rt->on_toggle(ev->ctx, it->id, it->expanded, u->rt->ud);
        tree_rebuild_visible(ev->ctx, u->rt);
    }
    ev->stop_propagation = true;
}

static void tree_on_row_click(iui_ev_t *ev, void *ud) {
    iui_tree_row_ud_t *u = (iui_tree_row_ud_t *)ud;
    iui_tree_item_t *it = &u->rt->items[u->item_idx];
    iui_sig_set_i32(ev->ctx, u->rt->sel_id_sig, (int32_t)it->id);
    if (it->has_children) {
        it->expanded = !it->expanded;
        if (u->rt->on_toggle) u->rt->on_toggle(ev->ctx, it->id, it->expanded, u->rt->ud);
    } else if (u->rt->on_activate) {
        u->rt->on_activate(ev->ctx, it->id, u->rt->ud);
    }
    tree_rebuild_visible(ev->ctx, u->rt);
    iui_focus_set(ev->ctx, u->rt->scroll_box);
}

static void tree_mount_row(iui_ctx_t *ctx, iui_node_t row_container, uint32_t index, uint64_t key, void *ud) {
    (void)key;
    iui_tree_rt_t *rt = (iui_tree_rt_t *)ud;
    if (index >= rt->vis_count) return;
    uint32_t ii    = rt->vis[index].item_idx;
    uint32_t depth = rt->vis[index].depth;
    const iui_tree_item_t *it = &rt->items[ii];
    bool sel = ((uint32_t)iui_sig_get_i32(ctx, rt->sel_id_sig) == it->id);

    IUI_MOUNT(ctx, row_container) {
        iui_node_t r = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .gap = iui_rem(0.4f),
                        .pad = iui_pad_trbl_rem(0.15f, 1.10f, 0.15f, 0.45f + (float)depth * 1.1f),
                        .w = iui_auto(), .min_w = iui_pct(100.0f), .h = iui_pct(100.0f), .min_h = iui_rem(2.15f) },
            .style  = { .bg_tok = sel ? IUI_TOK_SURFACE_TINTED : IUI_TOK_NONE, .radius_rem = 0.35f },
            .role   = IUI_A11Y_ROLE_TREEITEM, .a11y_label = it->label ? it->label : "Item",
        });
        uint32_t ridx = 0u;
        if (iui_node_resolve(ctx, r, &ridx)) ctx->nodes.style_hot[ridx].cursor = (uint8_t)IUI_CURSOR_POINTER;
        iui_a11y_set_states(ctx, r, IUI_A11Y_STATE_SELECTED, sel);
        if (it->has_children) iui_a11y_set_states(ctx, r, IUI_A11Y_STATE_EXPANDED, it->expanded);

        iui_tree_row_ud_t *ru = (iui_tree_row_ud_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_tree_row_ud_t));
        if (ru) {
            ru->alloc = ctx->alloc; ru->rt = rt; ru->item_idx = ii;
            iui_on_cleanup(ctx, iui_tree_row_ud_free, ru);
            iui_node_on(ctx, r, IUI_EV_CLICK, false, tree_on_row_click, ru);
        }

        iui_builder_push(ctx, r);
        if (it->has_children) {
            iui_node_t ch = iui_build_box(ctx, &(iui_box_t){
                .layout = { .w = iui_rem(1.3f), .h = iui_rem(1.3f), .align_x = IUI_CENTER, .align_y = IUI_CENTER },
            });
            iui_builder_push(ctx, ch);
            iui_build_icon(ctx, it->expanded ? IUI_ICON_CHEVRON_DOWN : IUI_ICON_CHEVRON_RIGHT,
                           &(iui_icon_spec_t){ .size_rem = 0.85f, .fg_tok = IUI_TOK_FG_SECONDARY });
            iui_builder_pop(ctx);
            if (ru) iui_node_on(ctx, ch, IUI_EV_CLICK, false, tree_on_chev_click, ru);
        } else {
            iui_build_box(ctx, &(iui_box_t){ .layout = { .w = iui_rem(1.3f), .h = iui_rem(1.0f) } });
        }
        if (it->icon != IUI_ICON_NONE) {
            iui_build_icon(ctx, it->icon, &(iui_icon_spec_t){
                .size_rem = 0.95f, .fg_tok = it->has_children ? IUI_TOK_ACCENT_FG : IUI_TOK_FG_SECONDARY,
            });
        }
        iui_node_t tlbl = iui_build_text(ctx, it->label ? it->label : "", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY });
        uint32_t tlidx = 0u;
        if (iui_node_resolve(ctx, tlbl, &tlidx)) ctx->nodes.layout_hot[tlidx].flex_shrink = 0.0f;
        if (it->badge && it->badge[0]) {
            iui_build_spacer(ctx);
            iui_build_badge(ctx, &(iui_badge_t){ .text = it->badge, .tone = IUI_TONE_MUTED });
        }
        iui_builder_pop(ctx);
    }
}

static void tree_on_key(iui_ev_t *ev, void *ud) {
    iui_tree_rt_t *rt = (iui_tree_rt_t *)ud;
    if (rt->vis_count == 0u) return;
    uint32_t sel_id = (uint32_t)iui_sig_get_i32(ev->ctx, rt->sel_id_sig);
    int32_t cur_v = -1;
    for (uint32_t i = 0u; i < rt->vis_count; i++) {
        if (rt->items[rt->vis[i].item_idx].id == sel_id) { cur_v = (int32_t)i; break; }
    }
    if (cur_v < 0) cur_v = 0;
    uint32_t ii = rt->vis[cur_v].item_idx;
    iui_tree_item_t *it = &rt->items[ii];

    if (ev->key == IUI_KEY_DOWN) {
        if (cur_v + 1 < (int32_t)rt->vis_count) {
            iui_sig_set_i32(ev->ctx, rt->sel_id_sig, (int32_t)rt->items[rt->vis[cur_v + 1].item_idx].id);
            tree_rebuild_visible(ev->ctx, rt);
        }
        ev->prevent_default = true;
    } else if (ev->key == IUI_KEY_UP) {
        if (cur_v > 0) {
            iui_sig_set_i32(ev->ctx, rt->sel_id_sig, (int32_t)rt->items[rt->vis[cur_v - 1].item_idx].id);
            tree_rebuild_visible(ev->ctx, rt);
        }
        ev->prevent_default = true;
    } else if (ev->key == IUI_KEY_RIGHT) {
        if (it->has_children && !it->expanded) {
            it->expanded = true;
            if (rt->on_toggle) rt->on_toggle(ev->ctx, it->id, true, rt->ud);
            tree_rebuild_visible(ev->ctx, rt);
        } else if (cur_v + 1 < (int32_t)rt->vis_count && rt->vis[cur_v + 1].depth > rt->vis[cur_v].depth) {
            iui_sig_set_i32(ev->ctx, rt->sel_id_sig, (int32_t)rt->items[rt->vis[cur_v + 1].item_idx].id);
            tree_rebuild_visible(ev->ctx, rt);
        }
        ev->prevent_default = true;
    } else if (ev->key == IUI_KEY_LEFT) {
        if (it->has_children && it->expanded) {
            it->expanded = false;
            if (rt->on_toggle) rt->on_toggle(ev->ctx, it->id, false, rt->ud);
            tree_rebuild_visible(ev->ctx, rt);
        } else if (it->parent_id != 0u) {
            iui_sig_set_i32(ev->ctx, rt->sel_id_sig, (int32_t)it->parent_id);
            tree_rebuild_visible(ev->ctx, rt);
        }
        ev->prevent_default = true;
    } else if (ev->key == IUI_KEY_ENTER) {
        if (it->has_children) {
            it->expanded = !it->expanded;
            if (rt->on_toggle) rt->on_toggle(ev->ctx, it->id, it->expanded, rt->ud);
            tree_rebuild_visible(ev->ctx, rt);
        } else if (rt->on_activate) {
            rt->on_activate(ev->ctx, it->id, rt->ud);
        }
        ev->prevent_default = true;
    }
}

iui_node_t iui_build_tree(iui_ctx_t *ctx, const iui_tree_t *spec) {
    iui_node_t box = iui_build_box(ctx, &(iui_box_t){
        .layout = {
            .fill = spec ? spec->fill : false,
            .w    = (spec && spec->w.unit != IUI_LEN_AUTO) ? spec->w : iui_pct(100.0f),
            .h    = (spec && spec->h.unit != IUI_LEN_AUTO) ? spec->h
                  : ((spec && spec->fill) ? iui_grow(1.0f) : iui_rem(14.0f)),
        },
        .style = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_NONE,
                   .border_w = 0.0f, .radius_rem = 0.55f },
        .role  = IUI_A11Y_ROLE_TREE,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label : "Tree view",
    });
    if (!spec || iui_node_is_null(box)) return box;
    uint32_t bidx = 0u;
    if (iui_node_resolve(ctx, box, &bidx)) {
        ctx->nodes.layout_hot[bidx].flags |= (IUI_LH_SCROLL_X | IUI_LH_SCROLL_Y | IUI_LH_CLIP_OVERFLOW);
    }
    iui_a11y_set_states(ctx, box, IUI_A11Y_STATE_FOCUSABLE, true);

    iui_tree_rt_t *rt = (iui_tree_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_tree_rt_t));
    if (!rt) return box;
    rt->alloc         = ctx->alloc;
    rt->ctx           = ctx;
    rt->scroll_box    = box;
    rt->items         = spec->items;
    rt->count         = spec->count;
    {
        uint32_t ncnt = spec->count ? spec->count : 1u;
        uint32_t bcap = 16u;
        while (bcap < ncnt * 2u && bcap < (1u << 28)) bcap <<= 1u;
        rt->vis        = (iui_tree_vis_t *)iui_mem_calloc(&ctx->alloc, ncnt, sizeof(iui_tree_vis_t));
        rt->visited    = (uint8_t *)iui_mem_calloc(&ctx->alloc, ncnt, sizeof(uint8_t));
        rt->next_sib   = (uint32_t *)iui_mem_calloc(&ctx->alloc, ncnt, sizeof(uint32_t));
        rt->buckets    = (iui_tree_bucket_t *)iui_mem_calloc(&ctx->alloc, bcap, sizeof(iui_tree_bucket_t));
        rt->bucket_cap = rt->buckets ? bcap : 0u;
    }
    rt->vis_count_sig = iui_sig_i32(ctx, 0);
    rt->rev_sig       = iui_sig_i32(ctx, 0);
    rt->sel_id_sig    = !iui_sig_is_null(spec->selected_id)
                      ? spec->selected_id : iui_sig_i32(ctx, spec->count > 0u ? (int32_t)spec->items[0].id : 0);
    rt->on_activate   = spec->on_activate;
    rt->on_toggle     = spec->on_toggle;
    rt->ud            = spec->ud;

    float rh = spec->row_height_rem > 0.5f ? spec->row_height_rem : 2.25f;
    iui_on_cleanup(ctx, iui_tree_cleanup, rt);
    rt->vl = iui_virtual_list_create(ctx, box, rt->vis_count_sig, rh, 3u, tree_virt_key, tree_mount_row, rt);
    tree_rebuild_visible(ctx, rt);
    iui_node_on(ctx, box, IUI_EV_KEY_DOWN, false, tree_on_key, rt);

    ctx->build_last = box;
    return box;
}

/* ==================== 21. Drag-and-Drop Reorderable List with Floating Ghost ==================== */

typedef struct {
    iui_alloc_t  alloc;
    iui_ctx_t   *ctx;
    iui_node_t   list_box;
    iui_node_t   win_root;
    iui_node_t   ghost;
    iui_node_t   ghost_lbl;
    iui_node_t  *rows;
    iui_node_t  *lbls;
    const char **items;
    uint32_t     count;
    int32_t      drag_from;
    int32_t      drag_over;
    int32_t      kb_grab_idx;
    uint32_t     move_lid;
    void       (*on_reorder)(iui_ctx_t *ctx, uint32_t from_idx, uint32_t to_idx, void *ud);
    void        *ud;
} iui_dnd_rt_t;

typedef struct {
    iui_alloc_t   alloc;
    iui_dnd_rt_t *rt;
    uint32_t      slot_idx;
} iui_dnd_row_ud_t;

static void iui_dnd_cleanup(void *ud) {
    iui_dnd_rt_t *rt = (iui_dnd_rt_t *)ud;
    if (!rt) return;
    if (rt->move_lid) iui_node_off(rt->ctx, rt->win_root, rt->move_lid);
    if (iui_node_is_alive(rt->ctx, rt->ghost)) iui_node_destroy(rt->ctx, rt->ghost);
    iui_alloc_t a = rt->alloc;
    iui_mem_free(&a, rt->rows);
    iui_mem_free(&a, rt->lbls);
    iui_mem_free(&a, rt);
}

static void iui_dnd_ud_free(void *ud) {
    iui_dnd_row_ud_t *u = (iui_dnd_row_ud_t *)ud;
    if (!u) return;
    iui_alloc_t a = u->alloc;
    iui_mem_free(&a, u);
}

static void iui_dnd_refresh_labels(iui_ctx_t *ctx, iui_dnd_rt_t *rt) {
    for (uint32_t i = 0u; i < rt->count; i++) {
        const char *txt = rt->items[i] ? rt->items[i] : "";
        iui_node_set_text(ctx, rt->lbls[i], txt);
        iui_a11y_set_label(ctx, rt->rows[i], txt);
        bool is_src  = ((int32_t)i == rt->drag_from);
        bool is_dst  = (rt->drag_from >= 0 && (int32_t)i == rt->drag_over && rt->drag_over != rt->drag_from);
        bool is_grab = ((int32_t)i == rt->kb_grab_idx);
        iui_node_set_opacity(ctx, rt->rows[i], is_src ? 0.45f : 1.0f);
        uint32_t ridx = 0u;
        if (iui_node_resolve(ctx, rt->rows[i], &ridx)) {
            iui_style_hot_t *sh = &ctx->nodes.style_hot[ridx];
            sh->bg_kind    = (uint8_t)IUI_BG_SOLID;
            sh->bg_tok     = (uint8_t)((is_dst || is_grab) ? IUI_TOK_SURFACE_TINTED : IUI_TOK_SURFACE_ELEVATED);
            sh->border_w   = is_grab ? 2.0f : 1.0f;
            sh->border_tok = (uint8_t)(is_grab ? IUI_TOK_ACCENT : IUI_TOK_BORDER_SUBTLE);
            iui_node_mark_dirty(ctx, rt->rows[i], IUI_DIRTY_PAINT);
        }
        iui_a11y_set_states(ctx, rt->rows[i], IUI_A11Y_STATE_SELECTED, is_grab);
    }
}

static void iui_dnd_move_item(iui_ctx_t *ctx, iui_dnd_rt_t *rt, int32_t from, int32_t to) {
    if (from < 0 || to < 0 || from == to ||
        (uint32_t)from >= rt->count || (uint32_t)to >= rt->count) return;
    const char *moved = rt->items[from];
    if (from < to) {
        for (int32_t i = from; i < to; i++) rt->items[i] = rt->items[i + 1];
    } else {
        for (int32_t i = from; i > to; i--) rt->items[i] = rt->items[i - 1];
    }
    rt->items[to] = moved;
    if (rt->on_reorder) rt->on_reorder(ctx, (uint32_t)from, (uint32_t)to, rt->ud);
}

static void iui_dnd_row_key(iui_ev_t *ev, void *ud) {
    iui_dnd_row_ud_t *u = (iui_dnd_row_ud_t *)ud;
    iui_dnd_rt_t *rt = u->rt;
    if (!rt || rt->count == 0u) return;
    int32_t slot = (int32_t)u->slot_idx;

    if (ev->key == IUI_KEY_SPACE) {
        rt->kb_grab_idx = (rt->kb_grab_idx == slot) ? -1 : slot;
        iui_dnd_refresh_labels(ev->ctx, rt);
        ev->prevent_default  = true;
        ev->stop_propagation = true;
        return;
    }
    if ((ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_ESCAPE) && rt->kb_grab_idx >= 0) {
        rt->kb_grab_idx = -1;
        iui_dnd_refresh_labels(ev->ctx, rt);
        ev->prevent_default  = true;
        ev->stop_propagation = true;
        return;
    }
    if (ev->key == IUI_KEY_UP || ev->key == IUI_KEY_DOWN) {
        int32_t d   = (ev->key == IUI_KEY_UP) ? -1 : 1;
        int32_t dst = slot + d;
        if (dst < 0 || (uint32_t)dst >= rt->count) {
            ev->prevent_default = true;
            return;
        }
        bool reorder = ((ev->mods & IUI_MOD_ALT) != 0u) || (rt->kb_grab_idx == slot);
        if (reorder) {
            if (rt->kb_grab_idx == slot) rt->kb_grab_idx = dst;
            iui_dnd_move_item(ev->ctx, rt, slot, dst);
            iui_dnd_refresh_labels(ev->ctx, rt);
            iui_focus_set(ev->ctx, rt->rows[dst]);
        } else {
            iui_focus_set(ev->ctx, rt->rows[dst]);
        }
        ev->prevent_default  = true;
        ev->stop_propagation = true;
    }
}

static void iui_dnd_row_blur(iui_ev_t *ev, void *ud) {
    iui_dnd_row_ud_t *u = (iui_dnd_row_ud_t *)ud;
    iui_dnd_rt_t *rt = u->rt;
    if (!rt || rt->kb_grab_idx < 0) return;
    iui_node_t cur = iui_focus_get(ev->ctx);
    for (uint32_t i = 0u; i < rt->count; i++) {
        if (iui_node_eq(cur, rt->rows[i])) return;
    }
    rt->kb_grab_idx = -1;
    iui_dnd_refresh_labels(ev->ctx, rt);
}

static void iui_dnd_on_start(iui_ev_t *ev, void *ud) {
    iui_dnd_row_ud_t *u = (iui_dnd_row_ud_t *)ud;
    iui_dnd_rt_t *rt = u->rt;
    rt->drag_from = (int32_t)u->slot_idx;
    rt->drag_over = (int32_t)u->slot_idx;
    iui_node_set_text(ev->ctx, rt->ghost_lbl, rt->items[u->slot_idx] ? rt->items[u->slot_idx] : "");
    uint32_t gidx = 0u;
    if (iui_node_resolve(ev->ctx, rt->ghost, &gidx)) {
        ev->ctx->nodes.layout_hot[gidx].display = (uint8_t)IUI_DISPLAY_FLEX;
        iui_layout_ext_t *glx = iui_node_layout_ext_ensure(ev->ctx, gidx);
        if (glx) {
            iui_rect_t pr = iui_node_rect(ev->ctx, iui_node_parent(ev->ctx, rt->ghost));
            float gx = ev->x - pr.x + 10.0f;
            float gy = ev->y - pr.y - 16.0f;
            if (pr.w > 1.0f && pr.h > 1.0f) {
                iui_rect_t gr = iui_node_rect(ev->ctx, rt->ghost);
                float gw = gr.w > 1.0f ? gr.w : fminf(120.0f, pr.w);
                float gh = gr.h > 1.0f ? gr.h : fminf(32.0f, pr.h);
                gx = iui_clampf(gx, 0.0f, fmaxf(0.0f, pr.w - gw));
                gy = iui_clampf(gy, 0.0f, fmaxf(0.0f, pr.h - gh));
            }
            glx->inset_x = iui_px(gx);
            glx->inset_y = iui_px(gy);
        }
        iui_node_mark_dirty(ev->ctx, rt->ghost, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
    }
    iui_dnd_refresh_labels(ev->ctx, rt);
}

static void iui_dnd_on_move_over(iui_ev_t *ev, void *ud) {
    iui_dnd_rt_t *rt = (iui_dnd_rt_t *)ud;
    if (!rt || !iui_node_is_alive(ev->ctx, rt->list_box) || rt->drag_from < 0) return;
    uint32_t gidx = 0u;
    if (iui_node_resolve(ev->ctx, rt->ghost, &gidx)) {
        iui_layout_ext_t *glx = iui_node_layout_ext_ensure(ev->ctx, gidx);
        if (glx) {
            iui_rect_t pr = iui_node_rect(ev->ctx, iui_node_parent(ev->ctx, rt->ghost));
            float gx = ev->x - pr.x + 10.0f;
            float gy = ev->y - pr.y - 16.0f;
            if (pr.w > 1.0f && pr.h > 1.0f) {
                iui_rect_t gr = iui_node_rect(ev->ctx, rt->ghost);
                float gw = gr.w > 1.0f ? gr.w : fminf(120.0f, pr.w);
                float gh = gr.h > 1.0f ? gr.h : fminf(32.0f, pr.h);
                gx = iui_clampf(gx, 0.0f, fmaxf(0.0f, pr.w - gw));
                gy = iui_clampf(gy, 0.0f, fmaxf(0.0f, pr.h - gh));
            }
            glx->inset_x = iui_px(gx);
            glx->inset_y = iui_px(gy);
        }
        iui_node_mark_dirty(ev->ctx, rt->ghost, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
    }
    for (uint32_t i = 0u; i < rt->count; i++) {
        iui_rect_t r = iui_node_rect(ev->ctx, rt->rows[i]);
        if (ev->y >= r.y && ev->y <= r.y + r.h) {
            if (rt->drag_over != (int32_t)i) {
                rt->drag_over = (int32_t)i;
                iui_dnd_refresh_labels(ev->ctx, rt);
            }
            break;
        }
    }
}

static void iui_dnd_on_drop_row(iui_ev_t *ev, void *ud) {
    iui_dnd_row_ud_t *u = (iui_dnd_row_ud_t *)ud;
    u->rt->drag_over = (int32_t)u->slot_idx;
    ev->drop_accepted = true;
}

static void iui_dnd_on_end(iui_ev_t *ev, void *ud) {
    iui_dnd_row_ud_t *u = (iui_dnd_row_ud_t *)ud;
    iui_dnd_rt_t *rt = u->rt;
    int32_t from = rt->drag_from;
    int32_t to   = rt->drag_over;
    for (uint32_t i = 0u; i < rt->count; i++) {
        iui_rect_t r = iui_node_rect(ev->ctx, rt->rows[i]);
        if (ev->y >= r.y && ev->y <= r.y + r.h) {
            to = (int32_t)i;
            break;
        }
    }
    rt->drag_from = -1;
    rt->drag_over = -1;
    iui_node_set_display(ev->ctx, rt->ghost, IUI_DISPLAY_NONE);

    if (from >= 0 && to >= 0 && from != to &&
        (uint32_t)from < rt->count && (uint32_t)to < rt->count) {
        const char *moved = rt->items[from];
        if (from < to) {
            for (int32_t i = from; i < to; i++) rt->items[i] = rt->items[i + 1];
        } else {
            for (int32_t i = from; i > to; i--) rt->items[i] = rt->items[i - 1];
        }
        rt->items[to] = moved;
        if (rt->on_reorder) rt->on_reorder(ev->ctx, (uint32_t)from, (uint32_t)to, rt->ud);
    }
    iui_dnd_refresh_labels(ev->ctx, rt);
}

iui_node_t iui_build_dnd_list(iui_ctx_t *ctx, const iui_dnd_list_t *spec) {
    iui_node_t box = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.4f),
                    .w = (spec && spec->w.unit != IUI_LEN_AUTO) ? spec->w : iui_pct(100.0f) },
        .role   = IUI_A11Y_ROLE_LIST,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label : "Reorderable list",
    });
    if (!spec || spec->count == 0u || iui_node_is_null(box)) return box;

    iui_node_t wroot = find_win_root_for_node(ctx, box);
    if (iui_node_is_null(wroot)) wroot = box;
    iui_node_t proot = find_portal_root_for_node(ctx, box);
    if (iui_node_is_null(proot)) proot = wroot;

    iui_dnd_rt_t *rt = (iui_dnd_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_dnd_rt_t));
    if (!rt) return box;
    rt->alloc      = ctx->alloc;
    rt->ctx        = ctx;
    rt->list_box   = box;
    rt->win_root   = wroot;
    rt->items      = spec->items;
    rt->count      = spec->count;
    rt->drag_from  = -1;
    rt->drag_over  = -1;
    rt->kb_grab_idx = -1;
    rt->on_reorder = spec->on_reorder;
    rt->ud         = spec->ud;
    rt->rows       = (iui_node_t *)iui_mem_calloc(&ctx->alloc, spec->count, sizeof(iui_node_t));
    rt->lbls       = (iui_node_t *)iui_mem_calloc(&ctx->alloc, spec->count, sizeof(iui_node_t));

    /* Floating ghost card under nearest portal root (or window root) */
    rt->ghost = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_append(ctx, proot, rt->ghost);
    {
        iui_layout_in_t li = iui_layout_in_default();
        li.display     = IUI_DISPLAY_NONE;
        li.pos         = IUI_POS_ABSOLUTE;
        li.dir         = IUI_DIR_ROW;
        li.align_items = IUI_CENTER;
        li.gap_x       = iui_rem(0.45f);
        li.pad         = iui_pad_xy_rem(0.75f, 0.4f);
        iui_node_set_layout(ctx, rt->ghost, &li);
        iui_style_t st = iui_style_default();
        st.bg_kind        = IUI_BG_SOLID;
        st.bg_tok         = IUI_TOK_ACCENT;
        st.radius         = iui_radii_all(ctx->tokens.rad_md);
        st.elev           = IUI_ELEV_3;
        st.opacity        = 0.90f;
        st.z_index        = 900;
        st.pointer_events = IUI_PE_NONE;
        iui_node_set_style(ctx, rt->ghost, &st);
    }
    iui_builder_push(ctx, rt->ghost);
    iui_build_icon(ctx, IUI_ICON_MENU, &(iui_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IUI_TOK_ACCENT_ON });
    rt->ghost_lbl = iui_build_text(ctx, "", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_ON });
    iui_builder_pop(ctx);

    iui_builder_push(ctx, box);
    for (uint32_t i = 0u; i < spec->count; i++) {
        const char *lbl = spec->items[i] ? spec->items[i] : "";
        iui_node_t r = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .gap = iui_rem(0.55f),
                        .pad = iui_pad_xy_rem(0.75f, 0.45f), .w = iui_pct(100.0f), .min_h = iui_rem(2.35f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f },
            .role   = IUI_A11Y_ROLE_LISTITEM, .a11y_label = lbl,
        });
        uint32_t ridx = 0u;
        if (iui_node_resolve(ctx, r, &ridx)) ctx->nodes.style_hot[ridx].cursor = (uint8_t)IUI_CURSOR_GRAB;
        iui_a11y_set_states(ctx, r, IUI_A11Y_STATE_FOCUSABLE, true);
        iui_builder_push(ctx, r);
        iui_build_icon(ctx, IUI_ICON_MENU, &(iui_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IUI_TOK_FG_SECONDARY });
        rt->lbls[i] = iui_build_text(ctx, lbl, &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
        iui_builder_pop(ctx);
        rt->rows[i] = r;

        iui_dnd_row_ud_t *ru = (iui_dnd_row_ud_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_dnd_row_ud_t));
        if (ru) {
            ru->alloc = ctx->alloc; ru->rt = rt; ru->slot_idx = i;
            iui_on_cleanup(ctx, iui_dnd_ud_free, ru);
            iui_node_set_draggable(ctx, r, true, 0xD1D10001u, ru);
            iui_node_on(ctx, r, IUI_EV_DRAG_START, false, iui_dnd_on_start,    ru);
            iui_node_on(ctx, r, IUI_EV_DROP,       false, iui_dnd_on_drop_row, ru);
            iui_node_on(ctx, r, IUI_EV_DRAG_END,   false, iui_dnd_on_end,      ru);
            iui_node_on(ctx, r, IUI_EV_KEY_DOWN,   false, iui_dnd_row_key,     ru);
            iui_node_on(ctx, r, IUI_EV_BLUR,       false, iui_dnd_row_blur,    ru);
        }
    }
    iui_builder_pop(ctx);

    rt->move_lid = iui_node_on(ctx, wroot, IUI_EV_POINTER_MOVE, true, iui_dnd_on_move_over, rt);
    iui_on_cleanup(ctx, iui_dnd_cleanup, rt);
    ctx->build_last = box;
    return box;
}

/* ==================== 22. Focus-Trapped Frosted Modal & 23. Side Drawer ==================== */

typedef struct {
    iui_alloc_t alloc;
    iui_ctx_t  *ctx;
    iui_node_t  scrim;
    iui_node_t  dialog;
    iui_node_t  win_root;
    uint32_t    key_lid;
    iui_sig_t   open;
    bool        trapped;
    bool        dismiss_scrim;
    bool        is_drawer;
    bool        ovl_counted;
} iui_modal_rt_t;

static void iui_modal_cleanup(void *ud) {
    iui_modal_rt_t *rt = (iui_modal_rt_t *)ud;
    if (!rt) return;
    ovl_set_open(rt->ctx, rt->is_drawer ? IUI_OVL_DRAWER : IUI_OVL_MODAL, &rt->ovl_counted, false);
    if (rt->trapped) { iui_focus_trap_pop_node(rt->ctx, rt->dialog, true); rt->trapped = false; }
    if (rt->key_lid && iui_node_is_alive(rt->ctx, rt->win_root)) {
        iui_node_off(rt->ctx, rt->win_root, rt->key_lid);
    }
    if (iui_node_is_alive(rt->ctx, rt->scrim)) iui_node_destroy(rt->ctx, rt->scrim);
    iui_alloc_t a = rt->alloc;
    iui_mem_free(&a, rt);
}

static void iui_modal_sync(iui_ctx_t *ctx, void *ud) {
    iui_modal_rt_t *rt = (iui_modal_rt_t *)ud;
    bool open = !iui_sig_is_null(rt->open) && iui_sig_get_bool(ctx, rt->open);
    iui_node_set_display(ctx, rt->scrim, open ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE);
    ovl_set_open(ctx, rt->is_drawer ? IUI_OVL_DRAWER : IUI_OVL_MODAL, &rt->ovl_counted, open);
    if (open && !rt->trapped) {
        iui_focus_trap_push(ctx, rt->dialog, iui_focus_get(ctx));
        rt->trapped = true;
        (void)iui_focus_first_in(ctx, rt->dialog);
    } else if (!open && rt->trapped) {
        rt->trapped = false;
        iui_focus_trap_pop_node(ctx, rt->dialog, true);
    }
}

static void iui_modal_scrim_down(iui_ev_t *ev, void *ud) {
    iui_modal_rt_t *rt = (iui_modal_rt_t *)ud;
    if (rt->dismiss_scrim && iui_node_eq(ev->target, rt->scrim)) {
        iui_sig_set_bool(ev->ctx, rt->open, false);
        ev->stop_propagation = true;
    }
}

static void iui_modal_close_click(iui_ev_t *ev, void *ud) {
    iui_modal_rt_t *rt = (iui_modal_rt_t *)ud;
    iui_sig_set_bool(ev->ctx, rt->open, false);
}

static void iui_modal_key_cap(iui_ev_t *ev, void *ud) {
    iui_modal_rt_t *rt = (iui_modal_rt_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    if (ev->key == IUI_KEY_ESCAPE && rt->trapped &&
        !ovl_higher_open(ev->ctx, rt->is_drawer ? IUI_OVL_DRAWER : IUI_OVL_MODAL) &&
        iui_node_eq(iui_focus_trap_current(ev->ctx), rt->dialog)) {
        iui_focus_enter_keyboard_mode(ev->ctx);
        iui_sig_set_bool(ev->ctx, rt->open, false);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static iui_node_t build_modal_or_drawer(iui_ctx_t *ctx, const char *title, iui_sig_t open_sig,
                                        iui_len_t width_len, bool is_drawer, bool from_left, bool dismiss_scrim) {
    iui_node_t par = iui_builder_parent(ctx);
    iui_node_t wroot = find_win_root_for_node(ctx, par);
    if (iui_node_is_null(wroot)) wroot = par;
    iui_node_t proot = find_portal_root_for_node(ctx, par);
    if (iui_node_is_null(proot)) proot = wroot;

    iui_node_t scrim = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_append(ctx, proot, scrim);
    {
        iui_layout_in_t li = iui_layout_in_default();
        li.display     = IUI_DISPLAY_NONE;
        li.pos         = IUI_POS_ABSOLUTE;
        li.inset_x     = iui_px(0.0f);
        li.inset_y     = iui_px(0.0f);
        li.width       = iui_pct(100.0f);
        li.height      = iui_pct(100.0f);
        li.dir         = IUI_DIR_ROW;
        li.justify     = is_drawer ? (from_left ? IUI_START : IUI_END) : IUI_CENTER;
        li.align_items = is_drawer ? IUI_STRETCH : IUI_CENTER;
        if (!is_drawer) li.pad = iui_pad_rem(1.0f);
        iui_node_set_layout(ctx, scrim, &li);
        iui_style_t st = iui_style_default();
        st.bg_kind = IUI_BG_SOLID;
        st.bg_tok  = IUI_TOK_SURFACE_SCRIM;
        st.z_index = 650;
        iui_node_set_style(ctx, scrim, &st);
    }

    iui_builder_push(ctx, scrim);
    iui_node_t dlg = iui_build_box(ctx, &(iui_box_t){
        .layout = {
            .dir   = IUI_DIR_COL,
            .pad   = iui_pad_rem(1.25f),
            .gap   = iui_rem(0.75f),
            .w     = is_drawer ? width_len : iui_pct(100.0f),
            .max_w = is_drawer ? iui_pct(90.0f) : width_len,
            .h     = is_drawer ? iui_pct(100.0f) : iui_auto(),
            .max_h = iui_pct(100.0f),
        },
        .style = {
            .bg_tok        = IUI_TOK_SURFACE_POPOVER,
            .border_tok    = IUI_TOK_BORDER_SUBTLE,
            .border_w      = 1.0f,
            .radius_rem    = is_drawer ? 0.0f : 0.85f,
            .elev          = IUI_ELEV_3,
            .inner_rim     = is_drawer ? 0.12f : 0.155f,
            .backdrop_blur = 20.0f,
        },
        .role = IUI_A11Y_ROLE_DIALOG,
        .a11y_label = title ? title : (is_drawer ? "Side drawer" : "Modal dialog"),
    });
    iui_a11y_set_states(ctx, dlg, IUI_A11Y_STATE_MODAL, true);

    iui_modal_rt_t *rt = (iui_modal_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_modal_rt_t));
    if (rt) {
        rt->alloc         = ctx->alloc;
        rt->ctx           = ctx;
        rt->scrim         = scrim;
        rt->dialog        = dlg;
        rt->win_root      = wroot;
        rt->open          = open_sig;
        rt->dismiss_scrim = dismiss_scrim;
        rt->is_drawer     = is_drawer;
    }

    iui_builder_push(ctx, dlg);
    iui_node_t hdr = iui_build_row(ctx, &(iui_row_t){
        .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .gap = iui_rem(0.5f), .w = iui_pct(100.0f),
    });
    {
        uint32_t hidx = 0u;
        if (iui_node_resolve(ctx, hdr, &hidx)) {
            ctx->nodes.layout_hot[hidx].flex_shrink = 0.0f;
        }
    }
    iui_builder_push(ctx, hdr);
    iui_node_t title_wrap = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_COL, .w = iui_grow(1.0f), .min_w = iui_px(0.0f) },
    });
    iui_builder_push(ctx, title_wrap);
    iui_build_text(ctx, title ? title : "Dialog", &(iui_text_t){
        .role = IUI_TYPE_H2, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
    });
    iui_builder_pop(ctx);
    iui_node_t close_btn = iui_build_icon_button(ctx, &(iui_icon_btn_t){
        .icon = IUI_ICON_CLOSE, .a11y_label = "Close dialog", .variant = IUI_BTN_GHOST,
        .on_click = iui_modal_close_click, .ud = rt,
    });
    {
        uint32_t cbidx = 0u;
        if (iui_node_resolve(ctx, close_btn, &cbidx)) {
            ctx->nodes.layout_hot[cbidx].flex_shrink = 0.0f;
        }
    }
    iui_builder_pop(ctx);

    iui_node_t body = iui_build_box(ctx, &(iui_box_t){
        .layout = {
            .dir             = IUI_DIR_COL,
            .gap             = iui_rem(0.65f),
            .w               = iui_pct(100.0f),
            .h               = is_drawer ? iui_grow(1.0f) : iui_auto(),
            .min_h           = iui_px(0.0f),
            .flex_shrink     = 1.0f,
            .flex_shrink_set = true,
            .scroll_y        = true,
            .clip_overflow   = true,
            .auto_gutter     = true,
        },
    });
    iui_builder_pop(ctx);
    iui_builder_pop(ctx);

    if (rt) {
        rt->key_lid = iui_node_on(ctx, wroot, IUI_EV_KEY_DOWN, true, iui_modal_key_cap, rt);
        iui_node_on(ctx, scrim, IUI_EV_POINTER_DOWN, false, iui_modal_scrim_down, rt);
        iui_on_cleanup(ctx, iui_modal_cleanup, rt);
        iui_effect_create(ctx, iui_modal_sync, rt);
    }

    ctx->build_last = body;
    return body;
}

iui_node_t iui_build_modal(iui_ctx_t *ctx, const iui_modal_t *spec) {
    if (!spec) return IUI_NODE_NULL;
    iui_len_t mw = (spec->max_w.unit != IUI_LEN_AUTO) ? spec->max_w : iui_rem(28.0f);
    return build_modal_or_drawer(ctx, spec->title, spec->open, mw, false, false, true);
}

iui_node_t iui_build_drawer(iui_ctx_t *ctx, const iui_drawer_t *spec) {
    if (!spec) return IUI_NODE_NULL;
    iui_len_t w = (spec->width.unit != IUI_LEN_AUTO) ? spec->width : iui_rem(20.0f);
    return build_modal_or_drawer(ctx, spec->title, spec->open, w, true, spec->from_left, true);
}

/* ==================== 24. Anchored Popover ==================== */

typedef struct {
    iui_alloc_t alloc;
    iui_ctx_t  *ctx;
    iui_node_t  pop;
    iui_node_t  anchor;
    iui_node_t  win_root;
    iui_node_t  prev_focus;
    uint32_t    down_lid;
    uint32_t    key_lid;
    iui_sig_t   open;
    bool        is_open;
    bool        ovl_counted;
    bool        skip_restore_once;
} iui_pop_rt_t;

static void iui_pop_cleanup(void *ud) {
    iui_pop_rt_t *rt = (iui_pop_rt_t *)ud;
    if (!rt) return;
    ovl_set_open(rt->ctx, IUI_OVL_POPOVER, &rt->ovl_counted, false);
    if (rt->is_open) {
        rt->is_open = false;
        if (node_is_descendant_of(rt->ctx, iui_focus_get(rt->ctx), rt->pop)) {
            iui_node_t target = iui_node_is_alive(rt->ctx, rt->prev_focus) ? rt->prev_focus
                              : (iui_node_is_alive(rt->ctx, rt->anchor) ? rt->anchor : IUI_NODE_NULL);
            if (!iui_node_is_null(target)) iui_focus_set(rt->ctx, target);
            else                           iui_focus_clear(rt->ctx);
        }
    }
    if (rt->down_lid && iui_node_is_alive(rt->ctx, rt->win_root)) iui_node_off(rt->ctx, rt->win_root, rt->down_lid);
    if (rt->key_lid  && iui_node_is_alive(rt->ctx, rt->win_root)) iui_node_off(rt->ctx, rt->win_root, rt->key_lid);
    if (iui_node_is_alive(rt->ctx, rt->pop)) iui_node_destroy(rt->ctx, rt->pop);
    iui_alloc_t a = rt->alloc;
    iui_mem_free(&a, rt);
}

static void iui_pop_sync(iui_ctx_t *ctx, void *ud) {
    iui_pop_rt_t *rt = (iui_pop_rt_t *)ud;
    bool open = !iui_sig_is_null(rt->open) && iui_sig_get_bool(ctx, rt->open);
    iui_node_set_display(ctx, rt->pop, open ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE);
    ovl_set_open(ctx, IUI_OVL_POPOVER, &rt->ovl_counted, open);
    if (open && !rt->is_open) {
        iui_node_t prev = iui_focus_get(ctx);
        if (iui_node_is_null(prev) && iui_node_is_alive(ctx, rt->anchor)) prev = rt->anchor;
        rt->prev_focus        = prev;
        rt->skip_restore_once = false;
        rt->is_open           = true;
        (void)iui_focus_first_in(ctx, rt->pop);
    } else if (!open && rt->is_open) {
        rt->is_open = false;
        bool restore = !rt->skip_restore_once;
        rt->skip_restore_once = false;
        if (restore) {
            iui_node_t target = iui_node_is_alive(ctx, rt->prev_focus) ? rt->prev_focus
                              : (iui_node_is_alive(ctx, rt->anchor) ? rt->anchor : IUI_NODE_NULL);
            if (!iui_node_is_null(target)) {
                iui_focus_set(ctx, target);
            } else if (node_is_descendant_of(ctx, iui_focus_get(ctx), rt->pop)) {
                iui_focus_clear(ctx);
            }
        } else if (node_is_descendant_of(ctx, iui_focus_get(ctx), rt->pop)) {
            iui_focus_clear(ctx);
        }
    }
}

static void iui_pop_outside(iui_ev_t *ev, void *ud) {
    iui_pop_rt_t *rt = (iui_pop_rt_t *)ud;
    if (!iui_sig_get_bool(ev->ctx, rt->open)) return;
    if (!node_is_descendant_of(ev->ctx, ev->target, rt->pop) &&
        !node_is_descendant_of(ev->ctx, ev->target, rt->anchor)) {
        rt->skip_restore_once = true;
        iui_sig_set_bool(ev->ctx, rt->open, false);
    }
}

static void iui_pop_key(iui_ev_t *ev, void *ud) {
    iui_pop_rt_t *rt = (iui_pop_rt_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    if (!rt->is_open || !iui_sig_get_bool(ev->ctx, rt->open)) return;
    if (ovl_higher_open(ev->ctx, IUI_OVL_POPOVER)) return;
    if (!iui_node_is_effectively_visible(ev->ctx, rt->pop)) return;

    if (ev->key == IUI_KEY_ESCAPE) {
        iui_focus_enter_keyboard_mode(ev->ctx);
        rt->skip_restore_once = false;
        iui_sig_set_bool(ev->ctx, rt->open, false);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }

    if (ev->key == IUI_KEY_TAB) {
        uint32_t pidx = 0u;
        if (!iui_node_resolve(ev->ctx, rt->pop, &pidx)) return;
        iui_node_t *list = NULL;
        uint32_t count = 0u, cap = 0u;
        iui_event_collect_focusables(ev->ctx, pidx, true, &list, &count, &cap);
        int dir = (ev->mods & IUI_MOD_SHIFT) ? -1 : +1;
        iui_node_t cur = iui_focus_get(ev->ctx);
        int cur_pos = -1;
        for (uint32_t i = 0u; i < count; i++) {
            if (iui_node_eq(list[i], cur)) { cur_pos = (int)i; break; }
        }

        if (count == 1u && cur_pos == 0 && ev->ctx->key_entered_kb_mode) {
            /* First keyboard press on a mouse-opened 1-control popover: reveal focus ring first */
            iui_focus_enter_keyboard_mode(ev->ctx);
            iui_focus_set(ev->ctx, list[0]);
            iui_mem_free(&ev->ctx->alloc, list);
            ev->stop_propagation = true;
            ev->prevent_default  = true;
            return;
        }
        if (count > 0u && cur_pos >= 0 &&
            ((dir > 0 && cur_pos + 1 < (int)count) || (dir < 0 && cur_pos > 0))) {
            uint32_t nxt = (uint32_t)(cur_pos + dir);
            iui_focus_enter_keyboard_mode(ev->ctx);
            iui_focus_set(ev->ctx, list[nxt]);
            iui_mem_free(&ev->ctx->alloc, list);
            ev->stop_propagation = true;
            ev->prevent_default  = true;
            return;
        }
        if (count > 0u && cur_pos < 0 && dir > 0 && iui_node_eq(cur, rt->anchor)) {
            iui_focus_enter_keyboard_mode(ev->ctx);
            iui_focus_set(ev->ctx, list[0]);
            iui_mem_free(&ev->ctx->alloc, list);
            ev->stop_propagation = true;
            ev->prevent_default  = true;
            return;
        }
        iui_mem_free(&ev->ctx->alloc, list);

        /* Non-modal Tab-out: dismiss popover, anchor at trigger, and continue sequential focus! */
        iui_node_t anchor_ref = iui_node_is_alive(ev->ctx, rt->anchor) ? rt->anchor
                              : (iui_node_is_alive(ev->ctx, rt->prev_focus) ? rt->prev_focus : IUI_NODE_NULL);
        rt->skip_restore_once = true;
        rt->is_open           = false;
        iui_node_set_display(ev->ctx, rt->pop, IUI_DISPLAY_NONE);
        ovl_set_open(ev->ctx, IUI_OVL_POPOVER, &rt->ovl_counted, false);
        iui_sig_set_bool(ev->ctx, rt->open, false);
        if (!iui_node_is_null(anchor_ref)) {
            iui_focus_set(ev->ctx, anchor_ref);
        } else {
            iui_focus_clear(ev->ctx);
        }
        if (dir >= 0) (void)iui_focus_next(ev->ctx, ev->win);
        else          (void)iui_focus_prev(ev->ctx, ev->win);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }

    if (ev->key == IUI_KEY_DOWN || ev->key == IUI_KEY_UP ||
        ev->key == IUI_KEY_HOME || ev->key == IUI_KEY_END) {
        iui_node_t cur = iui_focus_get(ev->ctx);
        uint32_t cidx = 0u;
        if (iui_node_resolve(ev->ctx, cur, &cidx)) {
            iui_a11y_role_t r = iui_node_a11y_role(ev->ctx, cidx);
            if (r == IUI_A11Y_ROLE_TEXTBOX || r == IUI_A11Y_ROLE_SLIDER) return;
        }
        uint32_t pidx = 0u;
        if (!iui_node_resolve(ev->ctx, rt->pop, &pidx)) return;
        iui_node_t *list = NULL;
        uint32_t count = 0u, cap = 0u;
        iui_event_collect_focusables(ev->ctx, pidx, true, &list, &count, &cap);
        if (count > 0u) {
            int cur_pos = -1;
            for (uint32_t i = 0u; i < count; i++) {
                if (iui_node_eq(list[i], cur)) { cur_pos = (int)i; break; }
            }
            uint32_t nxt = 0u;
            if (ev->key == IUI_KEY_HOME)      nxt = 0u;
            else if (ev->key == IUI_KEY_END)  nxt = count - 1u;
            else if (ev->key == IUI_KEY_DOWN) nxt = (cur_pos < 0) ? 0u : (uint32_t)((cur_pos + 1) % (int)count);
            else                              nxt = (cur_pos < 0) ? (count - 1u) : (uint32_t)((cur_pos - 1 + (int)count) % (int)count);
            iui_focus_enter_keyboard_mode(ev->ctx);
            iui_focus_set(ev->ctx, list[nxt]);
            ev->stop_propagation = true;
            ev->prevent_default  = true;
        }
        iui_mem_free(&ev->ctx->alloc, list);
    }
}

iui_node_t iui_build_popover(iui_ctx_t *ctx, const iui_popover_t *spec) {
    if (!spec) return IUI_NODE_NULL;
    iui_node_t ref   = !iui_node_is_null(spec->anchor) ? spec->anchor : iui_builder_parent(ctx);
    iui_node_t wroot = find_win_root_for_node(ctx, ref);
    if (iui_node_is_null(wroot)) return IUI_NODE_NULL;
    iui_node_t proot = find_portal_root_for_node(ctx, ref);
    if (iui_node_is_null(proot)) proot = wroot;

    iui_node_t pop = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_append(ctx, proot, pop);
    {
        iui_layout_in_t li = iui_layout_in_default();
        li.display          = IUI_DISPLAY_NONE;
        li.pos              = IUI_POS_ANCHORED;
        li.anchor           = spec->anchor;
        li.anchor_side      = spec->side;
        li.anchor_offset_px = 6.0f;
        li.flip_clamp       = true;
        li.dir              = IUI_DIR_COL;
        li.pad              = iui_pad_rem(0.85f);
        li.gap_y            = iui_rem(0.5f);
        li.max_w            = (spec->max_w.unit != IUI_LEN_AUTO) ? spec->max_w : iui_rem(20.0f);
        iui_node_set_layout(ctx, pop, &li);
        iui_style_t st = iui_style_default();
        st.bg_kind          = IUI_BG_SOLID;
        st.bg_tok           = IUI_TOK_SURFACE_POPOVER;
        st.border_w         = 1.0f;
        st.border_tok       = IUI_TOK_BORDER_SUBTLE;
        st.radius           = iui_radii_all(ctx->tokens.rad_md);
        st.elev             = IUI_ELEV_3;
        st.inner_rim        = 0.15f;
        st.backdrop_blur_px = 18.0f;
        st.z_index          = 580;
        iui_node_set_style(ctx, pop, &st);
        iui_a11y_set_role(ctx, pop, IUI_A11Y_ROLE_DIALOG);
        iui_a11y_set_label(ctx, pop, spec->a11y_label ? spec->a11y_label : "Popover");
    }

    iui_pop_rt_t *rt = (iui_pop_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_pop_rt_t));
    if (rt) {
        rt->alloc    = ctx->alloc;
        rt->ctx      = ctx;
        rt->pop      = pop;
        rt->anchor   = spec->anchor;
        rt->win_root = wroot;
        rt->open     = spec->open;
        rt->down_lid = iui_node_on(ctx, wroot, IUI_EV_POINTER_DOWN, true, iui_pop_outside, rt);
        rt->key_lid  = iui_node_on(ctx, wroot, IUI_EV_KEY_DOWN,     true, iui_pop_key,     rt);
        iui_on_cleanup(ctx, iui_pop_cleanup, rt);
        iui_effect_create(ctx, iui_pop_sync, rt);
    }
    ctx->build_last = pop;
    return pop;
}

/* ==================== 25. Cascading Context Menu & Submenus ==================== */

#define IUI_CMENU_MAX_DEPTH 4u

typedef struct iui_cmenu_owned_item iui_cmenu_owned_item_t;
struct iui_cmenu_owned_item {
    char                   *label;
    char                   *shortcut;
    iui_icon_t              icon;
    bool                    separator;
    bool                    disabled;
    void                  (*on_select)(iui_ctx_t *ctx, void *ud);
    void                   *ud;
    iui_cmenu_owned_item_t *children;
    uint32_t                child_count;
};

typedef struct {
    iui_node_t                    panel;
    iui_scope_t                   scope;
    const iui_cmenu_owned_item_t *items;
    uint32_t                      count;
    int32_t                       active_idx;
    iui_node_t                   *row_nodes;
} iui_cmenu_lvl_t;

struct iui_context_menu {
    iui_alloc_t             alloc;
    iui_ctx_t              *ctx;
    iui_win_t               win;
    iui_node_t              win_root;
    iui_node_t              prev_focus;
    uint32_t                down_lid;
    uint32_t                key_lid;
    iui_cmenu_owned_item_t *owned_root_items;
    uint32_t                owned_root_count;
    iui_cmenu_lvl_t         lvls[IUI_CMENU_MAX_DEPTH];
    uint32_t                depth;
    bool                    open;
    bool                    ovl_counted;
    bool                    restore_on_close;
};

typedef struct {
    iui_alloc_t         alloc;
    iui_context_menu_t *menu;
    uint32_t            lvl;
    uint32_t            idx;
} iui_cmenu_item_ud_t;

static void cmenu_free_items(iui_alloc_t *a, iui_cmenu_owned_item_t *items, uint32_t count) {
    if (!a || !items) return;
    for (uint32_t i = 0u; i < count; i++) {
        if (items[i].children && items[i].child_count > 0u) {
            cmenu_free_items(a, items[i].children, items[i].child_count);
        }
        iui_mem_free(a, items[i].label);
        iui_mem_free(a, items[i].shortcut);
    }
    iui_mem_free(a, items);
}

static iui_cmenu_owned_item_t *cmenu_clone_items(iui_alloc_t *a, const iui_menu_item_t *src,
                                                 uint32_t count, uint32_t depth) {
    if (!a || !src || count == 0u || depth >= IUI_CMENU_MAX_DEPTH) return NULL;
    iui_cmenu_owned_item_t *dst = (iui_cmenu_owned_item_t *)iui_mem_calloc(a, count, sizeof(iui_cmenu_owned_item_t));
    if (!dst) return NULL;
    for (uint32_t i = 0u; i < count; i++) {
        dst[i].icon      = src[i].icon;
        dst[i].separator = src[i].separator;
        dst[i].disabled  = src[i].disabled;
        dst[i].on_select = src[i].on_select;
        dst[i].ud        = src[i].ud;
        if (src[i].label)    dst[i].label    = iui_strdup_alloc(a, src[i].label);
        if (src[i].shortcut) dst[i].shortcut = iui_strdup_alloc(a, src[i].shortcut);
        if (src[i].children && src[i].child_count > 0u && depth + 1u < IUI_CMENU_MAX_DEPTH) {
            dst[i].children = cmenu_clone_items(a, src[i].children, src[i].child_count, depth + 1u);
            dst[i].child_count = dst[i].children ? src[i].child_count : 0u;
        }
    }
    return dst;
}

static void cmenu_close_from(iui_context_menu_t *m, uint32_t from_lvl) {
    bool was_open = m->open;
    for (uint32_t l = from_lvl; l < m->depth; l++) {
        if (!iui_scope_is_null(m->lvls[l].scope)) {
            iui_scope_dispose(m->ctx, m->lvls[l].scope);
            m->lvls[l].scope = IUI_SCOPE_NULL;
        }
        if (iui_node_is_alive(m->ctx, m->lvls[l].panel)) {
            iui_node_destroy(m->ctx, m->lvls[l].panel);
        }
        iui_mem_free(&m->alloc, m->lvls[l].row_nodes);
        memset(&m->lvls[l], 0, sizeof(m->lvls[l]));
    }
    if (from_lvl < m->depth) m->depth = from_lvl;
    if (m->depth == 0u) {
        if (m->owned_root_items) {
            cmenu_free_items(&m->alloc, m->owned_root_items, m->owned_root_count);
            m->owned_root_items = NULL;
            m->owned_root_count = 0u;
        }
        m->open = false;
        ovl_set_open(m->ctx, IUI_OVL_MENU, &m->ovl_counted, false);
        if (was_open) {
            iui_node_t restore = m->restore_on_close ? m->prev_focus : IUI_NODE_NULL;
            m->prev_focus       = IUI_NODE_NULL;
            m->restore_on_close = false;
            if (iui_node_is_alive(m->ctx, restore)) {
                iui_focus_set(m->ctx, restore);
            }
        }
    }
}

static void cmenu_item_ud_free(void *ud) {
    iui_cmenu_item_ud_t *u = (iui_cmenu_item_ud_t *)ud;
    if (!u) return;
    iui_alloc_t a = u->alloc;
    iui_mem_free(&a, u);
}

static void cmenu_open_level(iui_context_menu_t *m, uint32_t lvl, float x, float y,
                             iui_node_t anchor_row, const iui_cmenu_owned_item_t *items, uint32_t count);

static void cmenu_highlight_level(iui_context_menu_t *m, uint32_t lvl, int32_t idx) {
    if (lvl >= m->depth) return;
    m->lvls[lvl].active_idx = idx;
    for (uint32_t i = 0u; i < m->lvls[lvl].count; i++) {
        iui_node_t rn = m->lvls[lvl].row_nodes[i];
        if (iui_node_is_alive(m->ctx, rn)) {
            bool active = ((int32_t)i == idx);
            uint32_t ridx = 0u;
            if (iui_node_resolve(m->ctx, rn, &ridx)) {
                iui_style_hot_t *sh = &m->ctx->nodes.style_hot[ridx];
                sh->bg_kind    = (uint8_t)(active ? IUI_BG_SOLID : IUI_BG_NONE);
                sh->bg_tok     = (uint8_t)(active ? IUI_TOK_SURFACE_TINTED : IUI_TOK_NONE);
                sh->border_w   = 0.0f;
                sh->border_tok = (uint8_t)IUI_TOK_NONE;
                iui_node_mark_dirty(m->ctx, rn, IUI_DIRTY_PAINT);
            }
            iui_a11y_set_states(m->ctx, rn, IUI_A11Y_STATE_SELECTED, active);
        }
    }
}

static void cmenu_item_enter(iui_ev_t *ev, void *ud) {
    (void)ev;
    iui_cmenu_item_ud_t *u = (iui_cmenu_item_ud_t *)ud;
    iui_context_menu_t *m = u->menu;
    if (u->lvl >= m->depth) return;
    cmenu_highlight_level(m, u->lvl, (int32_t)u->idx);
    const iui_cmenu_owned_item_t *it = &m->lvls[u->lvl].items[u->idx];
    if (it->children && it->child_count > 0u && !it->disabled) {
        cmenu_open_level(m, u->lvl + 1u, 0.0f, 0.0f, m->lvls[u->lvl].row_nodes[u->idx],
                         it->children, it->child_count);
    } else {
        cmenu_close_from(m, u->lvl + 1u);
    }
}

static void cmenu_item_click(iui_ev_t *ev, void *ud) {
    iui_cmenu_item_ud_t *u = (iui_cmenu_item_ud_t *)ud;
    iui_context_menu_t *m = u->menu;
    if (u->lvl >= m->depth) return;
    const iui_cmenu_owned_item_t *it = &m->lvls[u->lvl].items[u->idx];
    if (it->disabled || it->separator) return;
    if (it->children && it->child_count > 0u) {
        cmenu_open_level(m, u->lvl + 1u, 0.0f, 0.0f, m->lvls[u->lvl].row_nodes[u->idx],
                         it->children, it->child_count);
        ev->stop_propagation = true;
        return;
    }
    void (*fn)(iui_ctx_t *, void *) = it->on_select;
    void *cb_ud = it->ud;
    iui_context_menu_close(m);
    if (fn) fn(ev->ctx, cb_ud);
    ev->stop_propagation = true;
}

static void cmenu_open_level(iui_context_menu_t *m, uint32_t lvl, float x, float y,
                             iui_node_t anchor_row, const iui_cmenu_owned_item_t *items, uint32_t count) {
    if (!m || lvl >= IUI_CMENU_MAX_DEPTH || !items || count == 0u) return;
    iui_node_t saved_prev = m->prev_focus;
    if (lvl == 0u && !m->open) {
        saved_prev = iui_focus_get(m->ctx);
        if (iui_node_is_null(saved_prev) && iui_node_is_alive(m->ctx, anchor_row)) {
            saved_prev = anchor_row;
        }
    }
    m->restore_on_close = false;
    if (lvl > 0u) cmenu_close_from(m, lvl);
    if (lvl == 0u) {
        m->prev_focus       = saved_prev;
        m->restore_on_close = true;
    }

    iui_ctx_t *ctx = m->ctx;
    iui_scope_t sc = iui_scope_create(ctx, ctx->root_scope);
    iui_scope_push(ctx, sc);

    iui_node_t proot = m->win_root;
    if (!iui_node_is_null(anchor_row)) {
        iui_node_t pr = find_portal_root_for_node(ctx, anchor_row);
        if (iui_node_is_alive(ctx, pr)) proot = pr;
    } else {
        iui_node_t hit = iui_hit_test(ctx, m->win, x, y, NULL);
        if (!iui_node_is_null(hit)) {
            iui_node_t pr = find_portal_root_for_node(ctx, hit);
            if (iui_node_is_alive(ctx, pr)) proot = pr;
        } else {
            iui_node_t pr = find_portal_root_for_node(ctx, iui_builder_parent(ctx));
            if (iui_node_is_alive(ctx, pr)) proot = pr;
        }
    }

    iui_node_t panel = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_append(ctx, proot, panel);
    {
        float rem = (ctx->tokens.rem_px > 1.0f) ? ctx->tokens.rem_px : 16.0f;
        float small_fpx = iui_tok_font_px(&ctx->tokens, IUI_TYPE_SMALL);
        float gap_px = rem * 0.5f;
        float best_w = rem * 15.5f;
        float est_h  = rem * 0.70f + 4.0f;
        for (uint32_t i = 0u; i < count; i++) {
            const iui_cmenu_owned_item_t *it = &items[i];
            if (it->separator) {
                est_h += 1.0f + rem * 0.45f;
                continue;
            }
            est_h += rem * 2.25f + rem * 0.15f;
            const char *lbl = it->label ? it->label : "Action";
            float rw = rem * (0.35f * 2.0f + 0.65f * 2.0f) + 4.0f; /* panel pad + row pad + borders */
            if (it->icon != IUI_ICON_NONE) rw += rem * 0.95f + gap_px;
            rw += iui_measure_str_px_w(ctx, lbl, strlen(lbl), small_fpx, false, 0u);
            if (it->shortcut && it->shortcut[0]) {
                rw += gap_px * 2.0f + iui_measure_str_px_w(ctx, it->shortcut, strlen(it->shortcut), small_fpx, false, 0u);
            }
            if (it->children && it->child_count > 0u) {
                rw += gap_px * 2.0f + rem * 0.85f;
            }
            rw += rem * 1.25f; /* safety margin for spacer & subpixel rounding */
            if (rw > best_w) best_w = rw;
        }
        float menu_w_rem = best_w / rem;
        if (menu_w_rem > 30.0f) menu_w_rem = 30.0f;

        iui_rect_t bounds = portal_bounds_for_node(ctx, m->win, proot);
        float ww = bounds.w, wh = bounds.h;
        float max_menu_h = fmaxf(16.0f, wh - 16.0f);
        if (est_h > max_menu_h) est_h = max_menu_h;
        float min_w_px = fminf(rem * 12.5f, fmaxf(16.0f, ww - 16.0f));

        iui_layout_in_t li = iui_layout_in_default();
        li.dir           = IUI_DIR_COL;
        li.pad           = iui_pad_rem(0.35f);
        li.gap_y         = iui_rem(0.15f);
        li.width         = iui_rem(menu_w_rem);
        li.min_w         = iui_px(min_w_px);
        li.max_w         = iui_pct(90.0f);
        li.max_h         = iui_px(max_menu_h);
        li.scroll_y      = true;
        li.clip_overflow = true;
        li.auto_gutter   = true;
        if (!iui_node_is_null(anchor_row)) {
            li.pos              = IUI_POS_ANCHORED;
            li.anchor           = anchor_row;
            li.anchor_side      = (lvl == 0u) ? IUI_SIDE_BOTTOM : IUI_SIDE_RIGHT;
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
            px = iui_clampf(px, 8.0f, fmaxf(8.0f, ww - est_w - 8.0f));
            if (py + est_h > wh - 8.0f) py = ly - est_h;
            py = iui_clampf(py, 8.0f, fmaxf(8.0f, wh - est_h - 8.0f));
            li.pos     = IUI_POS_ABSOLUTE;
            li.inset_x = iui_px(px);
            li.inset_y = iui_px(py);
        }
        iui_node_set_layout(ctx, panel, &li);
        iui_style_t st = iui_style_default();
        st.bg_kind          = IUI_BG_SOLID;
        st.bg_tok           = IUI_TOK_SURFACE_POPOVER;
        st.border_w         = 1.0f;
        st.border_tok       = IUI_TOK_BORDER_SUBTLE;
        st.radius           = iui_radii_all(ctx->tokens.rad_md);
        st.elev             = IUI_ELEV_3;
        st.inner_rim        = 0.15f;
        st.backdrop_blur_px = 18.0f;
        st.z_index          = (int16_t)(700 + (int16_t)lvl * 10);
        iui_node_set_style(ctx, panel, &st);
        iui_a11y_set_role(ctx, panel, IUI_A11Y_ROLE_MENU);
        iui_a11y_set_label(ctx, panel, lvl == 0u ? "Context menu" : "Submenu");
    }

    iui_cmenu_lvl_t *lv = &m->lvls[lvl];
    lv->panel      = panel;
    lv->scope      = sc;
    lv->items      = items;
    lv->count      = count;
    lv->active_idx = -1;
    lv->row_nodes  = (iui_node_t *)iui_mem_calloc(&m->alloc, count, sizeof(iui_node_t));

    IUI_MOUNT(ctx, panel) {
        for (uint32_t i = 0u; i < count; i++) {
            const iui_cmenu_owned_item_t *it = &items[i];
            if (it->separator) {
                iui_build_box(ctx, &(iui_box_t){
                    .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f), .margin = iui_pad_xy_rem(0.0f, 0.2f), .no_shrink = true },
                    .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE },
                });
                continue;
            }
            const char *lbl = it->label ? it->label : "Action";
            iui_node_t row = iui_build_box(ctx, &(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .gap = iui_rem(0.5f),
                            .pad = iui_pad_xy_rem(0.65f, 0.35f), .w = iui_pct(100.0f),
                            .min_h = iui_rem(2.2f), .no_shrink = true },
                .style  = { .radius_rem = 0.42f, .opacity = it->disabled ? 0.5f : 1.0f },
                .role   = IUI_A11Y_ROLE_MENUITEM, .a11y_label = lbl,
            });
            uint32_t ridx = 0u;
            if (iui_node_resolve(ctx, row, &ridx)) {
                ctx->nodes.style_hot[ridx].cursor = (uint8_t)(it->disabled ? IUI_CURSOR_NOT_ALLOWED : IUI_CURSOR_POINTER);
            }
            if (it->disabled) iui_a11y_set_states(ctx, row, IUI_A11Y_STATE_DISABLED, true);

            iui_builder_push(ctx, row);
            if (it->icon != IUI_ICON_NONE) {
                iui_node_t ic = iui_build_icon(ctx, it->icon, &(iui_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IUI_TOK_FG_SECONDARY });
                uint32_t iidx = 0u;
                if (iui_node_resolve(ctx, ic, &iidx)) ctx->nodes.layout_hot[iidx].flex_shrink = 0.0f;
            }
            iui_build_text(ctx, lbl, &(iui_text_t){
                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .non_selectable = true,
            });
            iui_build_spacer(ctx);
            if (it->shortcut && it->shortcut[0]) {
                iui_build_text(ctx, it->shortcut, &(iui_text_t){
                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true,
                    .no_shrink = true, .non_selectable = true,
                });
            }
            if (it->children && it->child_count > 0u) {
                iui_node_t chv = iui_build_icon(ctx, IUI_ICON_CHEVRON_RIGHT, &(iui_icon_spec_t){ .size_rem = 0.85f, .fg_tok = IUI_TOK_FG_SECONDARY });
                uint32_t cidx = 0u;
                if (iui_node_resolve(ctx, chv, &cidx)) ctx->nodes.layout_hot[cidx].flex_shrink = 0.0f;
            }
            iui_builder_pop(ctx);
            lv->row_nodes[i] = row;

            iui_cmenu_item_ud_t *iu = (iui_cmenu_item_ud_t *)iui_mem_calloc(&m->alloc, 1u, sizeof(iui_cmenu_item_ud_t));
            if (iu) {
                iu->alloc = m->alloc; iu->menu = m; iu->lvl = lvl; iu->idx = i;
                iui_on_cleanup(ctx, cmenu_item_ud_free, iu);
                iui_node_on(ctx, row, IUI_EV_POINTER_ENTER, false, cmenu_item_enter, iu);
                iui_node_on(ctx, row, IUI_EV_CLICK,         false, cmenu_item_click, iu);
            }
        }
    }

    iui_scope_pop(ctx);
    m->depth = lvl + 1u;
    m->open  = true;
    ovl_set_open(ctx, IUI_OVL_MENU, &m->ovl_counted, true);
}

static void cmenu_open_root(iui_context_menu_t *menu, float x, float y, iui_node_t anchor,
                            const iui_menu_item_t *items, uint32_t count) {
    if (!menu || !items || count == 0u) return;
    /* Deep-copy caller's item tree BEFORE closing old levels so stack-allocated arrays are 100% safe */
    iui_cmenu_owned_item_t *cloned = cmenu_clone_items(&menu->alloc, items, count, 0u);
    if (!cloned) return;
    iui_node_t saved_prev = menu->prev_focus;
    if (!menu->open) {
        saved_prev = iui_focus_get(menu->ctx);
        if (iui_node_is_null(saved_prev) && iui_node_is_alive(menu->ctx, anchor)) {
            saved_prev = anchor;
        }
    }
    menu->restore_on_close = false;
    cmenu_close_from(menu, 0u);
    menu->prev_focus       = saved_prev;
    menu->owned_root_items = cloned;
    menu->owned_root_count = count;
    cmenu_open_level(menu, 0u, x, y, anchor, menu->owned_root_items, menu->owned_root_count);
}

static void cmenu_outside_down(iui_ev_t *ev, void *ud) {
    iui_context_menu_t *m = (iui_context_menu_t *)ud;
    if (!m->open) return;
    for (uint32_t l = 0u; l < m->depth; l++) {
        if (node_is_descendant_of(ev->ctx, ev->target, m->lvls[l].panel)) return;
    }
    m->restore_on_close = false;
    iui_context_menu_close(m);
}

static void cmenu_key_cap(iui_ev_t *ev, void *ud) {
    iui_context_menu_t *m = (iui_context_menu_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    if (!m->open || m->depth == 0u) return;
    if (ovl_higher_open(ev->ctx, IUI_OVL_MENU)) return;
    uint32_t lvl = m->depth - 1u;
    iui_cmenu_lvl_t *lv = &m->lvls[lvl];

    if (ev->key == IUI_KEY_ESCAPE) {
        iui_focus_enter_keyboard_mode(ev->ctx);
        if (m->depth > 1u) {
            cmenu_close_from(m, m->depth - 1u);
        } else {
            m->restore_on_close = true;
            iui_context_menu_close(m);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
    } else if (ev->key == IUI_KEY_TAB || ev->key == IUI_KEY_DOWN || ev->key == IUI_KEY_UP) {
        int32_t d = (ev->key == IUI_KEY_UP || (ev->key == IUI_KEY_TAB && (ev->mods & IUI_MOD_SHIFT) != 0u)) ? -1 : 1;
        int32_t nxt = lv->active_idx;
        for (uint32_t step = 0u; step < lv->count; step++) {
            nxt = (nxt + d + (int32_t)lv->count) % (int32_t)lv->count;
            if (!lv->items[nxt].separator && !lv->items[nxt].disabled) break;
        }
        cmenu_highlight_level(m, lvl, nxt);
        ev->stop_propagation = true; ev->prevent_default = true;
    } else if (ev->key == IUI_KEY_HOME || ev->key == IUI_KEY_END) {
        int32_t nxt = (ev->key == IUI_KEY_HOME) ? 0 : (int32_t)lv->count - 1;
        int32_t d   = (ev->key == IUI_KEY_HOME) ? 1 : -1;
        for (uint32_t step = 0u; step < lv->count; step++) {
            if (!lv->items[nxt].separator && !lv->items[nxt].disabled) break;
            nxt = (nxt + d + (int32_t)lv->count) % (int32_t)lv->count;
        }
        cmenu_highlight_level(m, lvl, nxt);
        ev->stop_propagation = true; ev->prevent_default = true;
    } else if (ev->key == IUI_KEY_RIGHT && lv->active_idx >= 0 && (uint32_t)lv->active_idx < lv->count) {
        const iui_cmenu_owned_item_t *it = &lv->items[lv->active_idx];
        if (it->children && it->child_count > 0u) {
            cmenu_open_level(m, lvl + 1u, 0.0f, 0.0f, lv->row_nodes[lv->active_idx], it->children, it->child_count);
            if (m->depth > lvl + 1u) cmenu_highlight_level(m, lvl + 1u, 0);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
    } else if (ev->key == IUI_KEY_LEFT && m->depth > 1u) {
        cmenu_close_from(m, m->depth - 1u);
        ev->stop_propagation = true; ev->prevent_default = true;
    } else if ((ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_SPACE) &&
               lv->active_idx >= 0 && (uint32_t)lv->active_idx < lv->count) {
        const iui_cmenu_owned_item_t *it = &lv->items[lv->active_idx];
        if (it->children && it->child_count > 0u) {
            cmenu_open_level(m, lvl + 1u, 0.0f, 0.0f, lv->row_nodes[lv->active_idx], it->children, it->child_count);
            if (m->depth > lvl + 1u) cmenu_highlight_level(m, lvl + 1u, 0);
        } else if (!it->disabled && !it->separator) {
            void (*fn)(iui_ctx_t *, void *) = it->on_select;
            void *cb_ud = it->ud;
            m->restore_on_close = true;
            iui_context_menu_close(m);
            if (fn) fn(ev->ctx, cb_ud);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
    }
}

static void cmenu_cleanup(void *ud) {
    iui_context_menu_t *m = (iui_context_menu_t *)ud;
    if (!m) return;
    if (m->ctx) {
        for (uint32_t i = 0u; i < m->ctx->wins.count; i++) {
            if (m->ctx->wins.svc_menu[i] == m) m->ctx->wins.svc_menu[i] = NULL;
        }
    }
    cmenu_close_from(m, 0u);
    if (m->down_lid && iui_node_is_alive(m->ctx, m->win_root)) iui_node_off(m->ctx, m->win_root, m->down_lid);
    if (m->key_lid  && iui_node_is_alive(m->ctx, m->win_root)) iui_node_off(m->ctx, m->win_root, m->key_lid);
    iui_alloc_t a = m->alloc;
    iui_mem_free(&a, m);
}

iui_context_menu_t *iui_context_menu_create(iui_ctx_t *ctx, iui_win_t win) {
    if (!ctx) return NULL;
    iui_node_t wroot = iui_win_root(ctx, win);
    if (iui_node_is_null(wroot)) return NULL;
    iui_context_menu_t *m = (iui_context_menu_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_context_menu_t));
    if (!m) return NULL;
    m->alloc    = ctx->alloc;
    m->ctx      = ctx;
    m->win      = win;
    m->win_root = wroot;
    m->down_lid = iui_node_on(ctx, wroot, IUI_EV_POINTER_DOWN, true, cmenu_outside_down, m);
    m->key_lid  = iui_node_on(ctx, wroot, IUI_EV_KEY_DOWN,     true, cmenu_key_cap,      m);
    iui_on_cleanup(ctx, cmenu_cleanup, m);
    return m;
}

void iui_context_menu_open(iui_context_menu_t *menu, float x, float y,
                           const iui_menu_item_t *items, uint32_t count) {
    cmenu_open_root(menu, x, y, IUI_NODE_NULL, items, count);
}

void iui_context_menu_open_at_node(iui_context_menu_t *menu, iui_node_t anchor,
                                   const iui_menu_item_t *items, uint32_t count) {
    cmenu_open_root(menu, 0.0f, 0.0f, anchor, items, count);
}

void iui_context_menu_close(iui_context_menu_t *menu) {
    if (menu) cmenu_close_from(menu, 0u);
}

bool iui_context_menu_is_open(const iui_context_menu_t *menu) {
    return menu ? menu->open : false;
}

/* ==================== 26. Viewport-Clamped Tooltip Manager ==================== */

struct iui_tooltip_mgr {
    iui_alloc_t alloc;
    iui_ctx_t  *ctx;
    iui_win_t   win;
    iui_node_t  win_root;
    iui_node_t  tip_box;
    iui_node_t  tip_txt;
    iui_node_t  active_target;
    iui_node_t  pending_target;
    char       *pending_text;
    iui_timer_t pending_timer;
    uint64_t    delay_ms;
};

typedef struct {
    iui_alloc_t        alloc;
    iui_tooltip_mgr_t *mgr;
    iui_node_t         target;
    char              *text;
} iui_tip_bind_t;

static void tip_cancel_pending(iui_tooltip_mgr_t *m) {
    if (!m) return;
    if (!iui_timer_is_null(m->pending_timer)) {
        if (m->ctx) iui_timer_cancel(m->ctx, m->pending_timer);
        m->pending_timer = IUI_TIMER_NULL;
    }
    m->pending_target = IUI_NODE_NULL;
    if (m->pending_text) {
        iui_mem_free(&m->alloc, m->pending_text);
        m->pending_text = NULL;
    }
}

static void tip_mgr_cleanup(void *ud) {
    iui_tooltip_mgr_t *m = (iui_tooltip_mgr_t *)ud;
    if (!m) return;
    tip_cancel_pending(m);
    if (m->ctx) {
        for (uint32_t i = 0u; i < m->ctx->wins.count; i++) {
            if (m->ctx->wins.svc_tooltips[i] == m) m->ctx->wins.svc_tooltips[i] = NULL;
        }
    }
    if (iui_node_is_alive(m->ctx, m->tip_box)) iui_node_destroy(m->ctx, m->tip_box);
    iui_alloc_t a = m->alloc;
    iui_mem_free(&a, m);
}

static void tip_bind_free(void *ud) {
    iui_tip_bind_t *b = (iui_tip_bind_t *)ud;
    if (!b) return;
    iui_alloc_t a = b->alloc;
    iui_mem_free(&a, b->text);
    iui_mem_free(&a, b);
}

static void tip_delay_timer_cb(iui_ctx_t *ctx, void *ud) {
    iui_tooltip_mgr_t *m = (iui_tooltip_mgr_t *)ud;
    if (!m) return;
    m->pending_timer = IUI_TIMER_NULL;
    iui_node_t target = m->pending_target;
    char      *text   = m->pending_text;
    m->pending_target = IUI_NODE_NULL;
    m->pending_text   = NULL;
    if (text && text[0] && iui_node_is_alive(ctx, target)) {
        iui_tooltip_show_for(m, target, text);
    }
    iui_mem_free(&m->alloc, text);
}

static void tip_schedule_show(iui_tooltip_mgr_t *m, iui_node_t target, const char *text) {
    if (!m || !text || !text[0] || !iui_node_is_alive(m->ctx, target)) return;
    if (m->delay_ms == 0u) {
        iui_tooltip_show_for(m, target, text);
        return;
    }
    tip_cancel_pending(m);
    if (!iui_node_is_null(m->active_target) && !iui_node_eq(m->active_target, target)) {
        m->active_target = IUI_NODE_NULL;
        iui_node_set_display(m->ctx, m->tip_box, IUI_DISPLAY_NONE);
        if (iui_node_is_alive(m->ctx, m->tip_box) && iui_node_is_alive(m->ctx, m->win_root) &&
            !iui_node_eq(iui_node_parent(m->ctx, m->tip_box), m->win_root)) {
            iui_node_append(m->ctx, m->win_root, m->tip_box);
        }
    }
    m->pending_target = target;
    m->pending_text   = iui_strdup_alloc(&m->alloc, text);
    m->pending_timer  = iui_timer_after(m->ctx, m->delay_ms, tip_delay_timer_cb, m);
}

static void tip_enter(iui_ev_t *ev, void *ud) {
    (void)ev;
    iui_tip_bind_t *b = (iui_tip_bind_t *)ud;
    if (!b || !b->mgr) return;
    tip_schedule_show(b->mgr, b->target, b->text);
}

static void tip_focus_show(iui_ev_t *ev, void *ud) {
    if (!ev || !ev->ctx || !ev->ctx->keyboard_mode) return;
    iui_tip_bind_t *b = (iui_tip_bind_t *)ud;
    if (!b || !b->mgr) return;
    iui_tooltip_show_for(b->mgr, b->target, b->text);
}

static void tip_hide(iui_ev_t *ev, void *ud) {
    (void)ev;
    iui_tip_bind_t *b = (iui_tip_bind_t *)ud;
    if (!b || !b->mgr) return;
    iui_tooltip_hide_for(b->mgr, b->target);
}

static bool tip_ensure_nodes(iui_tooltip_mgr_t *m, iui_node_t host) {
    if (!m || !m->ctx || !iui_node_is_alive(m->ctx, host)) return false;
    iui_ctx_t *ctx = m->ctx;
    if (iui_node_is_alive(ctx, m->tip_box) && iui_node_is_alive(ctx, m->tip_txt)) {
        if (!iui_node_eq(iui_node_parent(ctx, m->tip_box), host)) {
            iui_node_append(ctx, host, m->tip_box);
        }
        return true;
    }
    if (iui_node_is_alive(ctx, m->tip_box)) iui_node_destroy(ctx, m->tip_box);
    iui_scope_t sc = ctx->root_scope;
    uint32_t widx = 0u;
    if (iui_win_resolve(ctx, m->win, &widx) &&
        !iui_scope_is_null(ctx->wins.svc_scope[widx]) &&
        iui_scope_is_alive(ctx, ctx->wins.svc_scope[widx])) {
        sc = ctx->wins.svc_scope[widx];
    }
    iui_node_t saved_last = ctx->build_last;
    iui_scope_push(ctx, sc);
    m->tip_box = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_append(ctx, host, m->tip_box);
    {
        iui_layout_in_t li = iui_layout_in_default();
        li.display          = IUI_DISPLAY_NONE;
        li.pos              = IUI_POS_ANCHORED;
        li.anchor_side      = IUI_SIDE_TOP;
        li.anchor_offset_px = 6.0f;
        li.flip_clamp       = true;
        li.pad              = iui_pad_xy_rem(0.6f, 0.35f);
        li.max_w            = iui_rem(18.0f);
        iui_node_set_layout(ctx, m->tip_box, &li);
        iui_style_t st = iui_style_default();
        st.bg_kind          = IUI_BG_SOLID;
        st.bg_tok           = IUI_TOK_SURFACE_POPOVER;
        st.border_w         = 1.0f;
        st.border_tok       = IUI_TOK_BORDER_SUBTLE;
        st.radius           = iui_radii_all(ctx->tokens.rad_sm);
        st.elev             = IUI_ELEV_3;
        st.inner_rim        = 0.14f;
        st.backdrop_blur_px = 16.0f;
        st.z_index          = 920;
        st.pointer_events   = IUI_PE_NONE;
        iui_node_set_style(ctx, m->tip_box, &st);
        iui_a11y_set_role(ctx, m->tip_box, IUI_A11Y_ROLE_TOOLTIP);
    }
    IUI_MOUNT(ctx, m->tip_box) {
        m->tip_txt = iui_build_text(ctx, "", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
    }
    iui_scope_pop(ctx);
    ctx->build_last = saved_last;
    return iui_node_is_alive(ctx, m->tip_box) && iui_node_is_alive(ctx, m->tip_txt);
}

iui_tooltip_mgr_t *iui_tooltip_mgr_create(iui_ctx_t *ctx, iui_win_t win) {
    if (!ctx) return NULL;
    iui_node_t wroot = iui_win_root(ctx, win);
    if (iui_node_is_null(wroot)) return NULL;
    iui_tooltip_mgr_t *m = (iui_tooltip_mgr_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_tooltip_mgr_t));
    if (!m) return NULL;
    m->alloc    = ctx->alloc;
    m->ctx      = ctx;
    m->win      = win;
    m->win_root = wroot;
    m->delay_ms = 450u;
    (void)tip_ensure_nodes(m, wroot);
    iui_on_cleanup(ctx, tip_mgr_cleanup, m);
    return m;
}

void iui_tooltip_mgr_set_delay_ms(iui_tooltip_mgr_t *mgr, uint64_t delay_ms) {
    if (mgr) mgr->delay_ms = delay_ms;
}

void iui_tooltip_show_for(iui_tooltip_mgr_t *mgr, iui_node_t target, const char *text) {
    if (!mgr || !text || !text[0] || !iui_node_is_alive(mgr->ctx, target)) return;
    tip_cancel_pending(mgr);
    iui_node_t proot = find_portal_root_for_node(mgr->ctx, target);
    if (!iui_node_is_alive(mgr->ctx, proot)) proot = mgr->win_root;
    if (!tip_ensure_nodes(mgr, proot)) return;
    mgr->active_target = target;
    iui_node_set_text(mgr->ctx, mgr->tip_txt, text);
    uint32_t tidx = 0u;
    if (iui_node_resolve(mgr->ctx, mgr->tip_box, &tidx)) {
        iui_layout_ext_t *tlx = iui_node_layout_ext_ensure(mgr->ctx, tidx);
        if (tlx) tlx->anchor = target;
        mgr->ctx->nodes.layout_hot[tidx].display = (uint8_t)IUI_DISPLAY_FLEX;
        iui_node_mark_dirty(mgr->ctx, mgr->tip_box, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
    }
}

void iui_tooltip_hide_for(iui_tooltip_mgr_t *mgr, iui_node_t target) {
    if (!mgr) return;
    if (iui_node_eq(mgr->pending_target, target)) {
        tip_cancel_pending(mgr);
    }
    if (iui_node_eq(mgr->active_target, target)) {
        mgr->active_target = IUI_NODE_NULL;
        iui_node_set_display(mgr->ctx, mgr->tip_box, IUI_DISPLAY_NONE);
        if (iui_node_is_alive(mgr->ctx, mgr->tip_box) && iui_node_is_alive(mgr->ctx, mgr->win_root) &&
            !iui_node_eq(iui_node_parent(mgr->ctx, mgr->tip_box), mgr->win_root)) {
            iui_node_append(mgr->ctx, mgr->win_root, mgr->tip_box);
        }
    }
}

bool iui_tooltip_is_visible(const iui_tooltip_mgr_t *mgr) {
    if (!mgr || !mgr->ctx) return false;
    uint32_t tidx = 0u;
    if (!iui_node_resolve(mgr->ctx, mgr->tip_box, &tidx)) return false;
    return mgr->ctx->nodes.layout_hot[tidx].display != (uint8_t)IUI_DISPLAY_NONE;
}

const char *iui_tooltip_active_text(const iui_tooltip_mgr_t *mgr) {
    if (!iui_tooltip_is_visible(mgr)) return "";
    return iui_node_get_text(mgr->ctx, mgr->tip_txt);
}

iui_rect_t iui_tooltip_active_rect(const iui_tooltip_mgr_t *mgr) {
    iui_rect_t z = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (!iui_tooltip_is_visible(mgr)) return z;
    return iui_node_rect(mgr->ctx, mgr->tip_box);
}

iui_node_t iui_tooltip_active_target(const iui_tooltip_mgr_t *mgr) {
    if (!iui_tooltip_is_visible(mgr)) return IUI_NODE_NULL;
    return mgr->active_target;
}

static void ellipsis_tip_enter(iui_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx) return;
    iui_ctx_t *ctx = ev->ctx;
    iui_node_t node = ev->current_target;
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    const iui_node_content_t *cn = iui_node_content_ro(ctx, idx);
    if (!cn || cn->overflow != IUI_TEXT_ELLIPSIS) return;
    if (ev->type == IUI_EV_FOCUS && !ctx->keyboard_mode) return;
    if (!iui_text_node_is_truncated(ctx, idx)) return;
    iui_win_t win = !iui_win_is_null(ev->win) ? ev->win : find_win_handle_for_node(ctx, node);
    if (iui_win_is_null(win)) return;
    iui_tooltip_mgr_t *mgr = iui_win_tooltips(ctx, win);
    if (mgr && cn->text) {
        if (ev->type == IUI_EV_FOCUS) {
            iui_tooltip_show_for(mgr, node, cn->text);
        } else {
            tip_schedule_show(mgr, node, cn->text);
        }
    }
}

static void ellipsis_tip_leave(iui_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx) return;
    iui_ctx_t *ctx = ev->ctx;
    iui_node_t node = ev->current_target;
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_win_t win = !iui_win_is_null(ev->win) ? ev->win : find_win_handle_for_node(ctx, node);
    uint32_t widx = 0u;
    if (iui_win_resolve(ctx, win, &widx) && ctx->wins.svc_tooltips[widx]) {
        iui_tooltip_hide_for((iui_tooltip_mgr_t *)ctx->wins.svc_tooltips[widx], node);
    }
}

void iui_ellipsis_wire_tooltip(iui_ctx_t *ctx, iui_node_t node) {
    if (!ctx || !iui_node_is_alive(ctx, node)) return;
    iui_node_on(ctx, node, IUI_EV_POINTER_ENTER, false, ellipsis_tip_enter, NULL);
    iui_node_on(ctx, node, IUI_EV_POINTER_LEAVE, false, ellipsis_tip_leave, NULL);
    iui_node_on(ctx, node, IUI_EV_POINTER_DOWN,  false, ellipsis_tip_leave, NULL);
    iui_node_on(ctx, node, IUI_EV_CLICK,         false, ellipsis_tip_leave, NULL);
    iui_node_on(ctx, node, IUI_EV_FOCUS,         false, ellipsis_tip_enter, NULL);
    iui_node_on(ctx, node, IUI_EV_BLUR,          false, ellipsis_tip_leave, NULL);
}

void iui_tooltip_attach(iui_tooltip_mgr_t *mgr, iui_node_t target, const char *text) {
    if (!mgr || !text || !text[0] || !iui_node_is_alive(mgr->ctx, target)) return;
    iui_tip_bind_t *b = (iui_tip_bind_t *)iui_mem_calloc(&mgr->alloc, 1u, sizeof(iui_tip_bind_t));
    if (!b) return;
    b->alloc  = mgr->alloc;
    b->mgr    = mgr;
    b->target = target;
    b->text   = iui_strdup_alloc(&mgr->alloc, text);
    iui_on_cleanup(mgr->ctx, tip_bind_free, b);
    iui_node_on(mgr->ctx, target, IUI_EV_POINTER_ENTER, false, tip_enter,      b);
    iui_node_on(mgr->ctx, target, IUI_EV_POINTER_LEAVE, false, tip_hide,       b);
    iui_node_on(mgr->ctx, target, IUI_EV_POINTER_DOWN,  false, tip_hide,       b);
    iui_node_on(mgr->ctx, target, IUI_EV_CLICK,         false, tip_hide,       b);
    iui_node_on(mgr->ctx, target, IUI_EV_FOCUS,         false, tip_focus_show, b);
    iui_node_on(mgr->ctx, target, IUI_EV_BLUR,          false, tip_hide,       b);
}

/* ==================== 27. Toast Manager ==================== */

#define IUI_TOAST_MAX_VISIBLE 3u

typedef struct {
    iui_toast_mgr_t *mgr;
    iui_node_t       card;
    iui_timer_t      timer;
    uint64_t         seq;
    bool             active;
} iui_toast_item_t;

struct iui_toast_mgr {
    iui_alloc_t      alloc;
    iui_ctx_t       *ctx;
    iui_win_t        win;
    iui_node_t       win_root;
    iui_node_t       host_root;
    iui_node_t       stack;
    uint32_t         focus_lid;
    iui_toast_item_t items[8];
    uint64_t         next_seq;
    uint32_t         active_count;
};

static void toast_dismiss(iui_toast_item_t *it) {
    if (!it || !it->active) return;
    it->active = false;
    if (!iui_timer_is_null(it->timer)) {
        iui_timer_cancel(it->mgr->ctx, it->timer);
        it->timer = IUI_TIMER_NULL;
    }
    if (iui_node_is_alive(it->mgr->ctx, it->card)) {
        iui_node_destroy(it->mgr->ctx, it->card);
    }
    it->card = IUI_NODE_NULL;
    if (it->mgr->active_count > 0u) it->mgr->active_count--;
}

static void toast_timer_cb(iui_ctx_t *ctx, void *ud) {
    (void)ctx;
    toast_dismiss((iui_toast_item_t *)ud);
}

static void toast_close_cb(iui_ev_t *ev, void *ud) {
    (void)ev;
    toast_dismiss((iui_toast_item_t *)ud);
}

static void toast_avoid_focus(iui_toast_mgr_t *m) {
    if (!m || !m->ctx || !iui_node_is_alive(m->ctx, m->stack)) return;
    iui_node_t host = iui_node_parent(m->ctx, m->stack);
    iui_rect_t bounds = portal_bounds_for_node(m->ctx, m->win, host);
    float ww = bounds.w, wh = bounds.h;
    float rem = (m->ctx->tokens.rem_px > 1.0f) ? m->ctx->tokens.rem_px : 16.0f;
    iui_align_t want_just  = IUI_END;
    iui_align_t want_align = IUI_END;
    iui_node_t fn = iui_focus_get(m->ctx);
    if (!iui_node_is_null(fn) && iui_node_is_alive(m->ctx, fn) &&
        !node_is_descendant_of(m->ctx, fn, m->stack)) {
        iui_rect_t fr = iui_node_rect(m->ctx, fn);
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
                if (!in_t)      { want_just = IUI_START; want_align = IUI_END;   }
                else if (!in_l) { want_just = IUI_END;   want_align = IUI_START; }
                else            { want_just = IUI_START; want_align = IUI_START; }
            }
        }
    }
    uint32_t sidx = 0u;
    if (!iui_node_resolve(m->ctx, m->stack, &sidx)) return;
    if (m->ctx->nodes.layout_hot[sidx].justify != (uint8_t)want_just ||
        m->ctx->nodes.layout_hot[sidx].align_items != (uint8_t)want_align) {
        iui_layout_in_t li = iui_layout_in_default();
        li.pos         = IUI_POS_ABSOLUTE;
        li.inset_x     = iui_px(0.0f);
        li.inset_y     = iui_px(0.0f);
        li.width       = iui_pct(100.0f);
        li.height      = iui_pct(100.0f);
        li.dir         = IUI_DIR_COL;
        li.justify     = want_just;
        li.align_items = want_align;
        li.pad         = (want_just == IUI_START) ? iui_pad_trbl_rem(4.25f, 1.0f, 1.0f, 1.0f)
                                                  : iui_pad_rem(1.0f);
        li.gap_y       = iui_rem(0.45f);
        iui_node_set_layout(m->ctx, m->stack, &li);
    }
}

static void toast_focus_cap(iui_ev_t *ev, void *ud) {
    (void)ev;
    iui_toast_mgr_t *m = (iui_toast_mgr_t *)ud;
    if (m && m->active_count > 0u) toast_avoid_focus(m);
}

static void toast_mgr_cleanup(void *ud) {
    iui_toast_mgr_t *m = (iui_toast_mgr_t *)ud;
    if (!m) return;
    if (m->ctx) {
        for (uint32_t i = 0u; i < m->ctx->wins.count; i++) {
            if (m->ctx->wins.svc_toasts[i] == m) m->ctx->wins.svc_toasts[i] = NULL;
        }
    }
    if (m->focus_lid && iui_node_is_alive(m->ctx, m->win_root)) {
        iui_node_off(m->ctx, m->win_root, m->focus_lid);
    }
    for (uint32_t i = 0u; i < 8u; i++) toast_dismiss(&m->items[i]);
    if (iui_node_is_alive(m->ctx, m->stack)) iui_node_destroy(m->ctx, m->stack);
    iui_alloc_t a = m->alloc;
    iui_mem_free(&a, m);
}

static bool toast_ensure_stack(iui_toast_mgr_t *m) {
    if (!m || !m->ctx) return false;
    iui_ctx_t *ctx = m->ctx;
    if (iui_node_is_alive(ctx, m->stack)) return true;
    iui_node_t host = iui_node_is_alive(ctx, m->host_root) ? m->host_root : m->win_root;
    if (!iui_node_is_alive(ctx, host)) return false;
    iui_scope_t sc = ctx->root_scope;
    uint32_t widx = 0u;
    if (iui_win_resolve(ctx, m->win, &widx) &&
        !iui_scope_is_null(ctx->wins.svc_scope[widx]) &&
        iui_scope_is_alive(ctx, ctx->wins.svc_scope[widx])) {
        sc = ctx->wins.svc_scope[widx];
    }
    iui_scope_push(ctx, sc);
    m->stack = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_append(ctx, host, m->stack);
    {
        iui_layout_in_t li = iui_layout_in_default();
        li.pos         = IUI_POS_ABSOLUTE;
        li.inset_x     = iui_px(0.0f);
        li.inset_y     = iui_px(0.0f);
        li.width       = iui_pct(100.0f);
        li.height      = iui_pct(100.0f);
        li.dir         = IUI_DIR_COL;
        li.justify     = IUI_END;
        li.align_items = IUI_END;
        li.pad         = iui_pad_rem(1.0f);
        li.gap_y       = iui_rem(0.45f);
        iui_node_set_layout(ctx, m->stack, &li);
        iui_style_t st = iui_style_default();
        st.z_index        = 880;
        st.pointer_events = IUI_PE_NONE;
        iui_node_set_style(ctx, m->stack, &st);
    }
    iui_scope_pop(ctx);
    return iui_node_is_alive(ctx, m->stack);
}

iui_toast_mgr_t *iui_toast_mgr_create(iui_ctx_t *ctx, iui_win_t win) {
    if (!ctx) return NULL;
    iui_node_t wroot = iui_win_root(ctx, win);
    if (iui_node_is_null(wroot)) return NULL;
    iui_node_t proot = find_portal_root_for_node(ctx, iui_builder_parent(ctx));
    if (!iui_node_is_alive(ctx, proot)) proot = wroot;
    iui_toast_mgr_t *m = (iui_toast_mgr_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_toast_mgr_t));
    if (!m) return NULL;
    m->alloc     = ctx->alloc;
    m->ctx       = ctx;
    m->win       = win;
    m->win_root  = wroot;
    m->host_root = proot;
    (void)toast_ensure_stack(m);
    m->focus_lid = iui_node_on(ctx, wroot, IUI_EV_FOCUS, true, toast_focus_cap, m);
    iui_on_cleanup(ctx, toast_mgr_cleanup, m);
    return m;
}

void iui_toast_push(iui_toast_mgr_t *mgr, const char *message, iui_tone_t tone, uint64_t duration_ms) {
    if (!mgr || !message || !message[0]) return;
    if (!toast_ensure_stack(mgr)) return;
    /* Cap simultaneous visible toasts so stacked notifications never obscure focused controls (WCAG 2.4.11) */
    while (mgr->active_count >= IUI_TOAST_MAX_VISIBLE) {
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

    iui_toast_item_t *it = &mgr->items[slot];
    it->mgr    = mgr;
    it->seq    = ++mgr->next_seq;
    it->active = true;
    mgr->active_count++;

    iui_ctx_t *ctx = mgr->ctx;
    iui_rect_t bounds = portal_bounds_for_node(ctx, mgr->win, iui_node_parent(ctx, mgr->stack));
    float rem = (ctx->tokens.rem_px > 1.0f) ? ctx->tokens.rem_px : 16.0f;
    float max_card_w = fminf(rem * 22.0f, fmaxf(rem * 10.0f, bounds.w - rem * 2.0f));
    IUI_MOUNT(ctx, mgr->stack) {
        it->card = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .gap = iui_rem(0.6f),
                        .pad = iui_pad_xy_rem(0.85f, 0.55f), .max_w = iui_px(max_card_w) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_POPOVER, .border_tok = IUI_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.60f, .elev = IUI_ELEV_3,
                        .inner_rim = 0.15f, .backdrop_blur = 18.0f },
            .role   = IUI_A11Y_ROLE_ALERT, .a11y_label = message,
        });
        iui_builder_push(ctx, it->card);
        iui_build_icon(ctx, (tone == IUI_TONE_DANGER) ? IUI_ICON_ERROR
                          : (tone == IUI_TONE_WARNING ? IUI_ICON_WARNING : IUI_ICON_INFO),
                       &(iui_icon_spec_t){ .size_rem = 1.0f, .fg_tok = tone_fg_tok(tone) });
        iui_build_text(ctx, message, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
        iui_build_icon_button(ctx, &(iui_icon_btn_t){
            .icon = IUI_ICON_CLOSE, .a11y_label = "Dismiss notification", .variant = IUI_BTN_GHOST,
            .on_click = toast_close_cb, .ud = it,
        });
        iui_builder_pop(ctx);
    }
    toast_avoid_focus(mgr);
    if (duration_ms > 0u) {
        it->timer = iui_timer_after(ctx, duration_ms, toast_timer_cb, it);
    }
}

uint32_t iui_toast_active_count(const iui_toast_mgr_t *mgr) {
    return mgr ? mgr->active_count : 0u;
}

/* ==================== 28. Fuzzy Command Palette (Ctrl+K / ':') ==================== */

typedef struct {
    uint32_t           id;
    char              *category;
    char              *label;
    char              *shortcut;
    iui_palette_cmd_fn fn;
    void              *ud;
} iui_pal_cmd_t;

typedef struct {
    uint32_t cmd_idx;
    int      score;
} iui_pal_match_t;

#define IUI_PAL_MAX_ROWS 8u

struct iui_palette {
    iui_alloc_t      alloc;
    iui_ctx_t       *ctx;
    iui_win_t        win;
    iui_node_t       win_root;
    iui_node_t       scrim;
    iui_node_t       card;
    iui_node_t       results_list;
    iui_node_t       input_node;
    iui_doc_t        query_doc;
    iui_node_t       row_nodes[IUI_PAL_MAX_ROWS];
    iui_node_t       row_cats[IUI_PAL_MAX_ROWS];
    iui_node_t       row_lbls[IUI_PAL_MAX_ROWS];
    iui_node_t       row_keys[IUI_PAL_MAX_ROWS];
    iui_node_t       empty_row;
    uint32_t         key_lid;

    iui_pal_cmd_t   *cmds;
    uint32_t         cmd_count;
    uint32_t         cmd_cap;
    iui_pal_match_t *matches;
    uint32_t         match_count;
    uint32_t         match_cap;
    int32_t          selected;
    uint32_t         scroll_off;
    uint32_t         refilter_gen;
    bool             open;
    bool             trapped;
    bool             ovl_counted;
};

typedef struct {
    iui_alloc_t    alloc;
    iui_palette_t *pal;
    uint32_t       row;
} iui_pal_row_ud_t;

static int fuzzy_substr_pos_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return -1;
    size_t nlen = strlen(needle);
    for (const char *h = hay; *h; h++) {
        size_t i = 0u;
        while (i < nlen && h[i] &&
               tolower((unsigned char)h[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) return (int)(h - hay);
    }
    return -1;
}

static int fuzzy_subseq_score(const char *query, const char *hay, bool is_label) {
    size_t qlen = strlen(query);
    const char *q = query;
    const char *h = hay;
    int score = 0;
    int streak = 0;
    int max_streak = 0;
    int first_hit = -1;
    int last_hit = -1;
    int word_starts = 0;
    while (*q && *h) {
        if (tolower((unsigned char)*q) == tolower((unsigned char)*h)) {
            int pos = (int)(h - hay);
            if (first_hit < 0) first_hit = pos;
            last_hit = pos;
            streak++;
            if (streak > max_streak) max_streak = streak;
            score += 12 + streak * 6;
            if (h == hay || h[-1] == ' ' || h[-1] == '-' || h[-1] == '/') {
                score += 14;
                word_starts++;
            }
            q++;
        } else {
            streak = 0;
        }
        h++;
    }
    if (*q != '\0') return -1;
    int span = (last_hit >= first_hit) ? (last_hit - first_hit + 1) : 0;
    int gaps = span - (int)qlen;
    /* Reject sparse scattered 1-char coincidences across unrelated words */
    if (!is_label && max_streak < 2) return -1;
    if (qlen >= 4u && max_streak < 2 && gaps > (int)qlen) return -1;
    if (max_streak < 2 && span > (int)qlen * 2 + 2 && word_starts < (int)qlen) return -1;
    score -= gaps * 4;
    if (score < 1) score = 1;
    if (score > 220) score = 220;
    return score;
}

static int fuzzy_score(const char *query, const char *cat, const char *lbl) {
    if (!query || !query[0]) return 100;
    const char *cstr = cat ? cat : "";
    const char *lstr = lbl ? lbl : "";
    size_t qlen = strlen(query);
    size_t llen = strlen(lstr);

    /* Tier 1: Direct exact / prefix / word-start / contiguous substring match on label */
    int lpos = fuzzy_substr_pos_ci(lstr, query);
    if (lpos >= 0) {
        if (lpos == 0 && qlen == llen) return 1200;
        int sc = 700;
        if (lpos == 0) sc += 250;
        else if (lstr[lpos - 1] == ' ' || lstr[lpos - 1] == '-' || lstr[lpos - 1] == '/') sc += 150;
        sc -= lpos * 2;
        if (sc < 420) sc = 420;
        return sc;
    }

    /* Tier 2: Contiguous substring match on category */
    int cpos = fuzzy_substr_pos_ci(cstr, query);
    if (cpos >= 0) {
        int sc = 360 + (cpos == 0 ? 40 : 0) - cpos * 2;
        return sc > 240 ? sc : 240;
    }

    /* Tier 3: Compact subsequence match inside label first (e.g. "mgc" -> "Run Magic Command") */
    int lsub = fuzzy_subseq_score(query, lstr, true);
    if (lsub >= 0) return lsub;

    /* Tier 4: Multi-word query across category + label (only if query has space or tight contiguous match) */
    if (strchr(query, ' ') != NULL) {
        char hay[256];
        snprintf(hay, sizeof(hay), "%s %s", cstr, lstr);
        return fuzzy_subseq_score(query, hay, false);
    }
    return -1;
}

static void pal_sync_rows(iui_palette_t *p) {
    if (!p) return;
    if (p->selected < 0) p->selected = 0;
    if (p->match_count == 0u) {
        p->selected   = 0;
        p->scroll_off = 0u;
    } else {
        if ((uint32_t)p->selected >= p->match_count) p->selected = (int32_t)p->match_count - 1;
        uint32_t sel_u = (uint32_t)p->selected;
        if (sel_u < p->scroll_off) p->scroll_off = sel_u;
        if (sel_u >= p->scroll_off + IUI_PAL_MAX_ROWS) p->scroll_off = sel_u - IUI_PAL_MAX_ROWS + 1u;
        if (p->match_count <= IUI_PAL_MAX_ROWS) p->scroll_off = 0u;
        else if (p->scroll_off + IUI_PAL_MAX_ROWS > p->match_count) p->scroll_off = p->match_count - IUI_PAL_MAX_ROWS;
    }

    for (uint32_t r = 0u; r < IUI_PAL_MAX_ROWS; r++) {
        uint32_t mi = p->scroll_off + r;
        if (mi < p->match_count) {
            const iui_pal_cmd_t *c = &p->cmds[p->matches[mi].cmd_idx];
            bool sel = ((int32_t)mi == p->selected);
            iui_node_set_display(p->ctx, p->row_nodes[r], IUI_DISPLAY_FLEX);
            iui_node_set_bg_tok(p->ctx, p->row_nodes[r], sel ? IUI_TOK_SURFACE_TINTED : IUI_TOK_NONE);
            iui_a11y_set_states(p->ctx, p->row_nodes[r], IUI_A11Y_STATE_SELECTED, sel);
            iui_a11y_set_label(p->ctx, p->row_nodes[r], c->label ? c->label : "Command");
            iui_node_set_text(p->ctx, p->row_cats[r], c->category ? c->category : "");
            iui_node_set_text(p->ctx, p->row_lbls[r], c->label ? c->label : "");
            iui_node_set_text(p->ctx, p->row_keys[r], c->shortcut ? c->shortcut : "");
            iui_color_tok_t mt = sel ? IUI_TOK_ACCENT_FG : IUI_TOK_FG_TERTIARY;
            iui_node_set_text_style(p->ctx, p->row_cats[r], IUI_TYPE_SMALL, mt, iui_rgba(0, 0, 0, 0), false);
            iui_node_set_text_style(p->ctx, p->row_lbls[r], IUI_TYPE_BODY,  IUI_TOK_FG_PRIMARY, iui_rgba(0, 0, 0, 0), false);
            iui_node_set_text_style(p->ctx, p->row_keys[r], IUI_TYPE_SMALL, mt, iui_rgba(0, 0, 0, 0), false);
        } else {
            iui_node_set_display(p->ctx, p->row_nodes[r], IUI_DISPLAY_NONE);
        }
    }
    if (!iui_node_is_null(p->empty_row)) {
        iui_node_set_display(p->ctx, p->empty_row,
                             p->match_count == 0u ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE);
    }
}

static void pal_update_matches(iui_palette_t *p) {
    iui_str_buf_t qb;
    iui_str_buf_init(&qb, p->alloc);
    (void)iui_doc_get_text(p->ctx, p->query_doc, &qb);
    const char *q = iui_str_buf_cstr(&qb);

    if (p->cmd_count > p->match_cap) {
        iui_pal_match_t *nm = (iui_pal_match_t *)iui_mem_realloc(&p->alloc, p->matches,
                                                                 (size_t)p->cmd_count * sizeof(iui_pal_match_t));
        if (nm) { p->matches = nm; p->match_cap = p->cmd_count; }
    }
    p->match_count = 0u;
    for (uint32_t i = 0u; i < p->cmd_count && p->match_count < p->match_cap; i++) {
        int sc = fuzzy_score(q, p->cmds[i].category, p->cmds[i].label);
        if (sc >= 0) {
            p->matches[p->match_count].cmd_idx = i;
            p->matches[p->match_count].score   = sc;
            p->match_count++;
        }
    }
    /* Sort descending by score */
    for (uint32_t i = 1u; i < p->match_count; i++) {
        iui_pal_match_t key = p->matches[i];
        uint32_t j = i;
        while (j > 0u && p->matches[j - 1u].score < key.score) {
            p->matches[j] = p->matches[j - 1u];
            j--;
        }
        p->matches[j] = key;
    }
    p->refilter_gen++;
    pal_sync_rows(p);
    iui_str_buf_free(&qb);
}

static void pal_row_enter(iui_ev_t *ev, void *ud) {
    (void)ev;
    iui_pal_row_ud_t *ru = (iui_pal_row_ud_t *)ud;
    if (!ru || !ru->pal) return;
    uint32_t mi = ru->pal->scroll_off + ru->row;
    if (mi < ru->pal->match_count && ru->pal->selected != (int32_t)mi) {
        ru->pal->selected = (int32_t)mi;
        pal_sync_rows(ru->pal);
    }
}

static void pal_execute_row(iui_palette_t *p, uint32_t row_idx) {
    if (row_idx >= p->match_count) return;
    iui_pal_cmd_t c = p->cmds[p->matches[row_idx].cmd_idx];
    iui_palette_close(p);
    if (c.fn) c.fn(p->ctx, c.id, c.ud);
}

static void pal_on_query_change(iui_ctx_t *ctx, iui_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    iui_palette_t *p = (iui_palette_t *)ud;
    p->selected = 0;
    pal_update_matches(p);
}

static void pal_on_submit(iui_ctx_t *ctx, iui_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    iui_palette_t *p = (iui_palette_t *)ud;
    if (p->match_count > 0u) pal_execute_row(p, (uint32_t)p->selected);
}

static void pal_row_click(iui_ev_t *ev, void *ud) {
    (void)ev;
    iui_pal_row_ud_t *ru = (iui_pal_row_ud_t *)ud;
    pal_execute_row(ru->pal, ru->pal->scroll_off + ru->row);
}

static void pal_row_ud_free(void *ud) {
    iui_pal_row_ud_t *ru = (iui_pal_row_ud_t *)ud;
    if (!ru) return;
    iui_alloc_t a = ru->alloc;
    iui_mem_free(&a, ru);
}

static void pal_scrim_down(iui_ev_t *ev, void *ud) {
    iui_palette_t *p = (iui_palette_t *)ud;
    if (iui_node_eq(ev->target, p->scrim)) iui_palette_close(p);
}

static void pal_key_cap(iui_ev_t *ev, void *ud) {
    iui_palette_t *p = (iui_palette_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    uint32_t ch = (ev->key >= IUI_KEY_CHAR) ? (ev->key - IUI_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';

    if ((ev->mods & IUI_MOD_CTRL) != 0u && ch == 'k') {
        if (p->open) iui_palette_close(p);
        else         iui_palette_open(p);
        ev->stop_propagation = true; ev->prevent_default = true;
        return;
    }
    if (!p->open && ch == ':' && (ev->mods & (IUI_MOD_CTRL | IUI_MOD_ALT)) == 0u &&
        !iui_focus_is_text_input(ev->ctx) &&
        !ovl_higher_open(ev->ctx, IUI_OVL_COUNT)) {
        iui_palette_open(p);
        ev->stop_propagation = true; ev->prevent_default = true;
        return;
    }
    if (!p->open) return;
    if (ovl_higher_open(ev->ctx, IUI_OVL_PALETTE)) return;

    if (ev->key == IUI_KEY_ESCAPE) {
        iui_palette_close(p);
        ev->stop_propagation = true; ev->prevent_default = true;
    } else if (ev->key == IUI_KEY_DOWN ||
               (ev->key == IUI_KEY_TAB && (ev->mods & IUI_MOD_SHIFT) == 0u)) {
        iui_focus_enter_keyboard_mode(ev->ctx);
        if (p->match_count > 0u) {
            p->selected = (p->selected + 1) % (int32_t)p->match_count;
            pal_sync_rows(p);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
    } else if (ev->key == IUI_KEY_UP ||
               (ev->key == IUI_KEY_TAB && (ev->mods & IUI_MOD_SHIFT) != 0u)) {
        iui_focus_enter_keyboard_mode(ev->ctx);
        if (p->match_count > 0u) {
            p->selected = (p->selected - 1 + (int32_t)p->match_count) % (int32_t)p->match_count;
            pal_sync_rows(p);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
    }
}

static void pal_cleanup(void *ud) {
    iui_palette_t *p = (iui_palette_t *)ud;
    if (!p) return;
    ovl_set_open(p->ctx, IUI_OVL_PALETTE, &p->ovl_counted, false);
    if (p->ctx) {
        for (uint32_t i = 0u; i < p->ctx->wins.count; i++) {
            if (p->ctx->wins.svc_palette[i] == p) p->ctx->wins.svc_palette[i] = NULL;
        }
    }
    if (p->trapped) { iui_focus_trap_pop_node(p->ctx, p->card, true); p->trapped = false; }
    if (p->key_lid && iui_node_is_alive(p->ctx, p->win_root)) iui_node_off(p->ctx, p->win_root, p->key_lid);
    if (iui_node_is_alive(p->ctx, p->scrim)) iui_node_destroy(p->ctx, p->scrim);
    if (!iui_doc_is_null(p->query_doc)) iui_doc_destroy(p->ctx, p->query_doc);
    iui_alloc_t a = p->alloc;
    for (uint32_t i = 0u; i < p->cmd_count; i++) {
        iui_mem_free(&a, p->cmds[i].category);
        iui_mem_free(&a, p->cmds[i].label);
        iui_mem_free(&a, p->cmds[i].shortcut);
    }
    iui_mem_free(&a, p->cmds);
    iui_mem_free(&a, p->matches);
    iui_mem_free(&a, p);
}

iui_palette_t *iui_palette_create(iui_ctx_t *ctx, iui_win_t win) {
    if (!ctx) return NULL;
    iui_node_t wroot = iui_win_root(ctx, win);
    if (iui_node_is_null(wroot)) return NULL;
    iui_node_t proot = find_portal_root_for_node(ctx, iui_builder_parent(ctx));
    if (!iui_node_is_alive(ctx, proot)) proot = wroot;
    iui_palette_t *p = (iui_palette_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_palette_t));
    if (!p) return NULL;
    p->alloc     = ctx->alloc;
    p->ctx       = ctx;
    p->win       = win;
    p->win_root  = wroot;
    p->query_doc = iui_doc_create(ctx, "");

    p->scrim = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_append(ctx, proot, p->scrim);
    {
        iui_layout_in_t li = iui_layout_in_default();
        li.display     = IUI_DISPLAY_NONE;
        li.pos         = IUI_POS_ABSOLUTE;
        li.inset_x     = iui_px(0.0f);
        li.inset_y     = iui_px(0.0f);
        li.width       = iui_pct(100.0f);
        li.height      = iui_pct(100.0f);
        li.dir         = IUI_DIR_COL;
        li.align_items = IUI_CENTER;
        li.pad         = iui_pad_trbl_rem(4.0f, 1.0f, 1.0f, 1.0f);
        iui_node_set_layout(ctx, p->scrim, &li);
        iui_style_t st = iui_style_default();
        st.bg_kind = IUI_BG_SOLID;
        st.bg_tok  = IUI_TOK_SURFACE_SCRIM;
        st.z_index = 800;
        iui_node_set_style(ctx, p->scrim, &st);
    }

    IUI_MOUNT(ctx, p->scrim) {
        p->card = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_rem(0.75f), .gap = iui_rem(0.45f),
                        .w = iui_pct(100.0f), .max_w = iui_rem(34.0f), .max_h = iui_pct(100.0f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_POPOVER, .border_tok = IUI_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.85f, .elev = IUI_ELEV_3,
                        .inner_rim = 0.155f, .backdrop_blur = 20.0f },
            .role   = IUI_A11Y_ROLE_DIALOG, .a11y_label = "Command Palette",
        });
        iui_a11y_set_states(ctx, p->card, IUI_A11Y_STATE_MODAL, true);
        iui_builder_push(ctx, p->card);

        /* Recessed search bar row at top */
        iui_node_t search_bar = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .gap = iui_rem(0.55f),
                        .pad = iui_pad_xy_rem(0.25f, 0.0f), .w = iui_pct(100.0f), .no_shrink = true },
            .style  = { .bg_tok = IUI_TOK_NONE, .border_tok = IUI_TOK_NONE, .border_w = 0.0f },
        });
        iui_builder_push(ctx, search_bar);
        iui_build_icon(ctx, IUI_ICON_SEARCH, &(iui_icon_spec_t){
            .size_rem = 0.95f, .fg_tok = IUI_TOK_FG_TERTIARY,
        });
        p->input_node = iui_build_textfield(ctx, &(iui_textfield_t){
            .doc = p->query_doc, .placeholder = "Type a command...", .a11y_label = "Command palette search",
            .w = iui_grow(1.0f),
            .on_change = pal_on_query_change, .on_submit = pal_on_submit, .ud = p,
        });
        {
            uint32_t iidx = 0u;
            if (iui_node_resolve(ctx, p->input_node, &iidx)) {
                ctx->nodes.layout_hot[iidx].flex_grow   = 1.0f;
                ctx->nodes.layout_hot[iidx].flex_shrink = 1.0f;
                iui_layout_ext_t *ilx = iui_node_layout_ext_ensure(ctx, iidx);
                if (ilx) ilx->min_w = iui_px(0.0f);
                ctx->nodes.style_hot[iidx].border_w   = 0.0f;
                ctx->nodes.style_hot[iidx].border_tok = (uint8_t)IUI_TOK_NONE;
            }
        }
        iui_builder_pop(ctx);

        iui_build_box(ctx, &(iui_box_t){
            .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f), .no_shrink = true },
            .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE },
        });

        p->results_list = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.18f), .w = iui_pct(100.0f),
                        .h = iui_auto(), .min_h = iui_px(0.0f), .max_h = iui_rem(22.0f),
                        .flex_shrink = 1.0f, .flex_shrink_set = true,
                        .scroll_y = true, .clip_overflow = true, .auto_gutter = true },
        });
        iui_builder_push(ctx, p->results_list);
        for (uint32_t r = 0u; r < IUI_PAL_MAX_ROWS; r++) {
            p->row_nodes[r] = iui_build_box(ctx, &(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .gap = iui_rem(0.65f),
                            .pad = iui_pad_xy_rem(0.70f, 0.42f), .w = iui_pct(100.0f),
                            .min_h = iui_rem(2.35f), .no_shrink = true },
                .style  = { .radius_rem = 0.48f },
                .role   = IUI_A11Y_ROLE_MENUITEM, .a11y_label = "Command",
            });
            uint32_t ridx = 0u;
            if (iui_node_resolve(ctx, p->row_nodes[r], &ridx)) ctx->nodes.style_hot[ridx].cursor = (uint8_t)IUI_CURSOR_POINTER;
            iui_builder_push(ctx, p->row_nodes[r]);
            p->row_cats[r] = iui_build_text(ctx, "", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .no_shrink = true, .non_selectable = true });
            p->row_lbls[r] = iui_build_text(ctx, "", &(iui_text_t){
                .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY,
                .overflow = IUI_TEXT_ELLIPSIS, .non_selectable = true,
            });
            {
                uint32_t lidx = 0u;
                if (iui_node_resolve(ctx, p->row_lbls[r], &lidx)) {
                    ctx->nodes.layout_hot[lidx].flex_shrink = 1.0f;
                    iui_layout_ext_t *llx = iui_node_layout_ext_ensure(ctx, lidx);
                    if (llx) llx->min_w = iui_px(0.0f);
                }
            }
            iui_build_spacer(ctx);
            p->row_keys[r] = iui_build_text(ctx, "", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true, .no_shrink = true, .non_selectable = true });
            iui_builder_pop(ctx);

            iui_pal_row_ud_t *ru = (iui_pal_row_ud_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_pal_row_ud_t));
            if (ru) {
                ru->alloc = ctx->alloc; ru->pal = p; ru->row = r;
                iui_on_cleanup(ctx, pal_row_ud_free, ru);
                iui_node_on(ctx, p->row_nodes[r], IUI_EV_POINTER_ENTER, false, pal_row_enter, ru);
                iui_node_on(ctx, p->row_nodes[r], IUI_EV_CLICK,         false, pal_row_click, ru);
            }
        }
        p->empty_row = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                        .pad = iui_pad_xy_rem(0.75f, 0.85f), .w = iui_pct(100.0f), .no_shrink = true },
        });
        iui_builder_push(ctx, p->empty_row);
        iui_build_text(ctx, "No matching commands", &(iui_text_t){
            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true, .non_selectable = true,
        });
        iui_builder_pop(ctx);
        iui_node_set_display(ctx, p->empty_row, IUI_DISPLAY_NONE);
        iui_builder_pop(ctx); /* results_list */
        iui_builder_pop(ctx); /* card */
    }

    p->key_lid = iui_node_on(ctx, wroot, IUI_EV_KEY_DOWN, true, pal_key_cap, p);
    iui_node_on(ctx, p->scrim, IUI_EV_POINTER_DOWN, false, pal_scrim_down, p);
    iui_on_cleanup(ctx, pal_cleanup, p);
    return p;
}

void iui_palette_add_cmd(iui_palette_t *pal, uint32_t id, const char *category,
                         const char *label, const char *shortcut,
                         iui_palette_cmd_fn fn, void *ud) {
    if (!pal || !label) return;
    if (pal->cmd_count >= pal->cmd_cap) {
        uint32_t ncap = pal->cmd_cap ? pal->cmd_cap * 2u : 16u;
        iui_pal_cmd_t *nc = (iui_pal_cmd_t *)iui_mem_realloc(&pal->alloc, pal->cmds, (size_t)ncap * sizeof(iui_pal_cmd_t));
        if (!nc) return;
        pal->cmds    = nc;
        pal->cmd_cap = ncap;
    }
    iui_pal_cmd_t *c = &pal->cmds[pal->cmd_count++];
    c->id       = id;
    c->category = iui_strdup_alloc(&pal->alloc, category ? category : "Command");
    c->label    = iui_strdup_alloc(&pal->alloc, label);
    c->shortcut = iui_strdup_alloc(&pal->alloc, shortcut ? shortcut : "");
    c->fn       = fn;
    c->ud       = ud;
}

void iui_palette_clear_cmds(iui_palette_t *pal) {
    if (!pal) return;
    for (uint32_t i = 0u; i < pal->cmd_count; i++) {
        iui_mem_free(&pal->alloc, pal->cmds[i].category);
        iui_mem_free(&pal->alloc, pal->cmds[i].label);
        iui_mem_free(&pal->alloc, pal->cmds[i].shortcut);
    }
    pal->cmd_count   = 0u;
    pal->match_count = 0u;
    pal->selected    = 0;
    if (pal->open) pal_update_matches(pal);
}

void iui_palette_open(iui_palette_t *pal) {
    if (!pal || pal->open) return;
    pal->open     = true;
    pal->selected = 0;
    ovl_set_open(pal->ctx, IUI_OVL_PALETTE, &pal->ovl_counted, true);
    iui_doc_set_text(pal->ctx, pal->query_doc, "", 0u);
    iui_node_set_display(pal->ctx, pal->scrim, IUI_DISPLAY_FLEX);
    if (!pal->trapped) {
        iui_focus_trap_push(pal->ctx, pal->card, iui_focus_get(pal->ctx));
        pal->trapped = true;
    }
    iui_focus_set(pal->ctx, pal->input_node);
    pal_update_matches(pal);
}

void iui_palette_close(iui_palette_t *pal) {
    if (!pal || !pal->open) return;
    pal->open = false;
    ovl_set_open(pal->ctx, IUI_OVL_PALETTE, &pal->ovl_counted, false);
    iui_node_set_display(pal->ctx, pal->scrim, IUI_DISPLAY_NONE);
    if (pal->trapped) {
        pal->trapped = false;
        iui_focus_trap_pop_node(pal->ctx, pal->card, true);
    }
}

bool iui_palette_is_open(const iui_palette_t *pal) { return pal ? pal->open : false; }
uint32_t iui_palette_match_count(const iui_palette_t *pal) { return pal ? pal->match_count : 0u; }

void iui_palette_set_query(iui_palette_t *pal, const char *query) {
    if (!pal) return;
    const char *q = query ? query : "";
    iui_doc_set_text(pal->ctx, pal->query_doc, q, strlen(q));
    pal->selected = 0;
    pal_update_matches(pal);
}

/* ==================== 29. Vimium Hint Overlay (f / Ctrl+J) ==================== */

#define IUI_HINTS_MAX 81u

typedef struct {
    iui_node_t target;
    iui_node_t badge;
    iui_rect_t vis_rect;
    char       keys[4];
} iui_hint_entry_t;

struct iui_hints {
    iui_alloc_t      alloc;
    iui_ctx_t       *ctx;
    iui_win_t        win;
    iui_node_t       win_root;
    iui_node_t       layer;
    uint32_t         key_lid;
    iui_hint_entry_t entries[IUI_HINTS_MAX];
    uint32_t         count;
    char             typed[4];
    uint32_t         typed_len;
    bool             open;
    bool             ovl_counted;
};

static void hints_collect_rec(iui_hints_t *h, uint32_t idx, iui_rect_t win_r) {
    const iui_nodes_soa_t *n = &h->ctx->nodes;
    if (!n->alive[idx] || iui_node_is_display_hidden(h->ctx, idx)) return;
    uint32_t ast = iui_node_a11y_states(h->ctx, idx);
    if (ast & IUI_A11Y_STATE_HIDDEN) return;
    iui_node_t nh = iui_node_from_idx(h->ctx, idx);
    if (iui_node_eq(nh, h->layer)) return;

    if ((ast & IUI_A11Y_STATE_FOCUSABLE) &&
        !(ast & IUI_A11Y_STATE_DISABLED) &&
        h->count < IUI_HINTS_MAX) {
        iui_rect_t vis = iui_rect_intersect(n->layout_out[idx].rect, n->layout_out[idx].clip_rect);
        vis = iui_rect_intersect(vis, win_r);
        if (vis.w >= 4.0f && vis.h >= 4.0f) {
            h->entries[h->count].target   = nh;
            h->entries[h->count].vis_rect = vis;
            h->count++;
        }
    }
    for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
        hints_collect_rec(h, c, win_r);
    }
}

static void hints_rebuild_badges(iui_hints_t *h) {
    static const char k_home[] = "asdfghjkl";
    iui_node_clear_children(h->ctx, h->layer);
    h->count     = 0u;
    h->typed[0]  = '\0';
    h->typed_len = 0u;

    float ww = 800.0f, wh = 600.0f;
    iui_win_size(h->ctx, h->win, &ww, &wh);
    iui_rect_t win_r = { 0.0f, 0.0f, ww, wh };

    iui_node_t scope = iui_focus_trap_current(h->ctx);
    if (iui_node_is_null(scope)) scope = h->win_root;
    uint32_t ridx = 0u;
    if (iui_node_resolve(h->ctx, scope, &ridx)) hints_collect_rec(h, ridx, win_r);

    float rem = (h->ctx->tokens.rem_px > 1.0f) ? h->ctx->tokens.rem_px : 14.0f;
    bool two_char = (h->count > 9u);
    float est_bw = ceilf(rem * (two_char ? 1.95f : 1.45f));
    float est_bh = ceilf(rem * 1.45f);
    for (uint32_t i = 0u; i < h->count; i++) {
        if (!two_char) {
            h->entries[i].keys[0] = k_home[i % 9u];
            h->entries[i].keys[1] = '\0';
        } else {
            h->entries[i].keys[0] = k_home[(i / 9u) % 9u];
            h->entries[i].keys[1] = k_home[i % 9u];
            h->entries[i].keys[2] = '\0';
        }
        iui_rect_t vr = h->entries[i].vis_rect;
        float bx = iui_clampf(vr.x, 2.0f, fmaxf(2.0f, ww - est_bw - 2.0f));
        float by = iui_clampf(vr.y, 2.0f, fmaxf(2.0f, wh - est_bh - 2.0f));
        iui_node_t b = iui_node_create(h->ctx, IUI_NODE_BOX);
        iui_node_append(h->ctx, h->layer, b);
        {
            iui_layout_in_t li = iui_layout_in_default();
            li.pos     = IUI_POS_ABSOLUTE;
            li.inset_x = iui_px(bx);
            li.inset_y = iui_px(by);
            li.pad     = iui_pad_xy_rem(0.35f, 0.1f);
            iui_node_set_layout(h->ctx, b, &li);
            iui_style_t st = iui_style_default();
            st.bg_kind        = IUI_BG_SOLID;
            st.bg_tok         = IUI_TOK_ACCENT;
            st.radius         = iui_radii_all(h->ctx->tokens.rad_sm);
            st.elev           = IUI_ELEV_2;
            st.inner_rim      = 0.18f;
            st.pointer_events = IUI_PE_NONE;
            iui_node_set_style(h->ctx, b, &st);
        }
        IUI_MOUNT(h->ctx, b) {
            iui_build_text(h->ctx, h->entries[i].keys, &(iui_text_t){
                .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_ACCENT_ON, .monospace = true, .non_selectable = true,
            });
        }
        h->entries[i].badge = b;
    }
}

static void hints_key_cap(iui_ev_t *ev, void *ud) {
    iui_hints_t *h = (iui_hints_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    uint32_t ch = (ev->key >= IUI_KEY_CHAR) ? (ev->key - IUI_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';

    if ((ev->mods & IUI_MOD_CTRL) != 0u && ch == 'j') {
        iui_hints_toggle(h);
        ev->stop_propagation = true; ev->prevent_default = true;
        return;
    }
    if (!h->open && ch == 'f' && (ev->mods & (IUI_MOD_CTRL | IUI_MOD_ALT | IUI_MOD_SUPER)) == 0u &&
        !iui_focus_is_text_input(ev->ctx) &&
        !ovl_higher_open(ev->ctx, IUI_OVL_COUNT)) {
        iui_hints_open(h);
        ev->stop_propagation = true; ev->prevent_default = true;
        return;
    }
    if (!h->open) return;

    if (ev->key == IUI_KEY_ESCAPE) {
        iui_hints_close(h);
        ev->stop_propagation = true; ev->prevent_default = true;
        return;
    }
    if (ev->key == IUI_KEY_BACKSPACE && h->typed_len > 0u) {
        h->typed[--h->typed_len] = '\0';
        for (uint32_t i = 0u; i < h->count; i++) {
            bool match = (strncmp(h->entries[i].keys, h->typed, h->typed_len) == 0);
            iui_node_set_display(h->ctx, h->entries[i].badge, match ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
        return;
    }
    if (ch >= 'a' && ch <= 'z' && (ev->mods & (IUI_MOD_CTRL | IUI_MOD_ALT)) == 0u) {
        if (h->typed_len < 2u) {
            h->typed[h->typed_len++] = (char)ch;
            h->typed[h->typed_len]   = '\0';
        }
        uint32_t matches = 0u;
        int32_t  exact   = -1;
        for (uint32_t i = 0u; i < h->count; i++) {
            bool pref = (strncmp(h->entries[i].keys, h->typed, h->typed_len) == 0);
            iui_node_set_display(h->ctx, h->entries[i].badge, pref ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE);
            if (pref) matches++;
            if (strcmp(h->entries[i].keys, h->typed) == 0) exact = (int32_t)i;
        }
        if (exact >= 0) {
            iui_node_t tgt = h->entries[exact].target;
            iui_hints_close(h);
            if (iui_node_is_alive(h->ctx, tgt)) {
                iui_focus_enter_keyboard_mode(h->ctx);
                iui_focus_set(h->ctx, tgt);
                iui_a11y_info_t info;
                if (iui_a11y_get_info(h->ctx, tgt, &info) && info.role != IUI_A11Y_ROLE_TEXTBOX) {
                    iui_ev_t clk;
                    memset(&clk, 0, sizeof(clk));
                    clk.win         = h->win;
                    clk.type        = IUI_EV_CLICK;
                    clk.target      = tgt;
                    clk.click_count = 1u;
                    clk.time_ms     = ev->time_ms;
                    iui_event_dispatch(h->ctx, &clk);
                }
            }
        } else if (matches == 0u) {
            iui_hints_close(h);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
    }
}

static void hints_cleanup(void *ud) {
    iui_hints_t *h = (iui_hints_t *)ud;
    if (!h) return;
    ovl_set_open(h->ctx, IUI_OVL_HINTS, &h->ovl_counted, false);
    if (h->ctx) {
        for (uint32_t i = 0u; i < h->ctx->wins.count; i++) {
            if (h->ctx->wins.svc_hints[i] == h) h->ctx->wins.svc_hints[i] = NULL;
        }
    }
    if (h->key_lid && iui_node_is_alive(h->ctx, h->win_root)) iui_node_off(h->ctx, h->win_root, h->key_lid);
    if (iui_node_is_alive(h->ctx, h->layer)) iui_node_destroy(h->ctx, h->layer);
    iui_alloc_t a = h->alloc;
    iui_mem_free(&a, h);
}

iui_hints_t *iui_hints_create(iui_ctx_t *ctx, iui_win_t win) {
    if (!ctx) return NULL;
    iui_node_t wroot = iui_win_root(ctx, win);
    if (iui_node_is_null(wroot)) return NULL;
    iui_hints_t *h = (iui_hints_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_hints_t));
    if (!h) return NULL;
    h->alloc    = ctx->alloc;
    h->ctx      = ctx;
    h->win      = win;
    h->win_root = wroot;
    h->layer    = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_append(ctx, wroot, h->layer);
    {
        iui_layout_in_t li = iui_layout_in_default();
        li.display = IUI_DISPLAY_NONE;
        li.pos     = IUI_POS_ABSOLUTE;
        li.inset_x = iui_px(0.0f);
        li.inset_y = iui_px(0.0f);
        li.width   = iui_pct(100.0f);
        li.height  = iui_pct(100.0f);
        iui_node_set_layout(ctx, h->layer, &li);
        iui_style_t st = iui_style_default();
        st.z_index        = 940;
        st.pointer_events = IUI_PE_NONE;
        iui_node_set_style(ctx, h->layer, &st);
    }
    h->key_lid = iui_node_on(ctx, wroot, IUI_EV_KEY_DOWN, true, hints_key_cap, h);
    iui_on_cleanup(ctx, hints_cleanup, h);
    return h;
}

void iui_hints_open(iui_hints_t *h) {
    if (!h) return;
    h->open = true;
    iui_focus_enter_keyboard_mode(h->ctx);
    ovl_set_open(h->ctx, IUI_OVL_HINTS, &h->ovl_counted, true);
    hints_rebuild_badges(h);
    iui_node_set_display(h->ctx, h->layer, IUI_DISPLAY_FLEX);
}

void iui_hints_close(iui_hints_t *h) {
    if (!h) return;
    h->open = false;
    ovl_set_open(h->ctx, IUI_OVL_HINTS, &h->ovl_counted, false);
    h->typed_len = 0u;
    h->typed[0]  = '\0';
    iui_node_set_display(h->ctx, h->layer, IUI_DISPLAY_NONE);
}

void iui_hints_toggle(iui_hints_t *h) {
    if (!h) return;
    if (h->open) iui_hints_close(h);
    else         iui_hints_open(h);
}

bool iui_hints_is_open(const iui_hints_t *h) { return h ? h->open : false; }
uint32_t iui_hints_count(const iui_hints_t *h) { return h ? h->count : 0u; }
const char *iui_hints_key_for_index(const iui_hints_t *h, uint32_t idx) {
    return (h && idx < h->count) ? h->entries[idx].keys : "";
}

/* ==================== 30. Built-In Interactive Element Inspector (Ctrl+Shift+I) ==================== */

struct iui_inspector {
    iui_alloc_t alloc;
    iui_ctx_t  *ctx;
    iui_win_t   win;
    iui_node_t  win_root;
    iui_node_t  ignore_root;
    iui_node_t  overlay;
    iui_node_t  pin_box;
    iui_node_t  hl_box;
    iui_node_t  hover_tag;
    iui_node_t  hover_tag_txt;
    iui_node_t  hud_card;
    iui_node_t  hud_txt;
    iui_node_t  hud_close_btn;
    iui_sig_t   enabled_sig;
    uint32_t    key_lid;
    uint32_t    move_lid;
    uint32_t    down_lid;
    uint32_t    leave_lid;
    bool        enabled;
    bool        ovl_counted;
    bool        pin_shown;
    bool        hud_in_bottom;
    float       last_ww;
    float       last_wh;
    iui_rect_t  last_pin_vis;
    iui_node_t  hovered;
    iui_node_t  pinned;
    char        last_hud_txt[256];
};

static const char *node_kind_name(iui_node_kind_t k) {
    switch (k) {
        case IUI_NODE_BOX:    return "box";
        case IUI_NODE_TEXT:   return "text";
        case IUI_NODE_ICON:   return "icon";
        case IUI_NODE_IMAGE:  return "image";
        case IUI_NODE_VECTOR: return "vector";
        case IUI_NODE_CUSTOM: return "custom";
        case IUI_NODE_SHADER: return "shader";
        default:              return "unknown";
    }
}

static bool insp_is_ignored(const iui_inspector_t *in, iui_node_t target) {
    if (!in || iui_node_is_null(target)) return true;
    if (node_is_descendant_of(in->ctx, target, in->overlay)) return true;
    if (!iui_node_is_null(in->ignore_root) &&
        iui_node_is_alive(in->ctx, in->ignore_root) &&
        node_is_descendant_of(in->ctx, target, in->ignore_root)) {
        return true;
    }
    return false;
}

bool iui_inspector_should_intercept(const iui_ctx_t *ctx, iui_node_t target) {
    if (!ctx || !ctx->inspector_ptr || iui_node_is_null(target)) return false;
    const iui_inspector_t *in = (const iui_inspector_t *)ctx->inspector_ptr;
    if (!in->enabled) return false;
    if (!node_is_descendant_of(ctx, target, in->win_root)) return false;
    return !insp_is_ignored(in, target);
}

static void insp_copy_short_label(const char *src, char *dst, size_t dst_cap, size_t max_chars) {
    if (!dst || dst_cap == 0u) return;
    dst[0] = '\0';
    if (!src || !src[0] || max_chars == 0u) return;
    size_t si = 0u, di = 0u, chars = 0u;
    /* Reserve room for optional "..." + NUL terminator */
    size_t limit = (dst_cap > 4u) ? (dst_cap - 4u) : 0u;
    while (src[si] && chars < max_chars) {
        unsigned char c = (unsigned char)src[si];
        if (c == '\n' || c == '\r' || c == '\t') {
            if (di + 1u > limit) break;
            dst[di++] = ' ';
            si++;
            chars++;
        } else if (c < 0x80u) {
            if (di + 1u > limit) break;
            dst[di++] = (char)c;
            si++;
            chars++;
        } else {
            size_t clen = 1u;
            if ((c & 0xE0u) == 0xC0u)      clen = 2u;
            else if ((c & 0xF0u) == 0xE0u) clen = 3u;
            else if ((c & 0xF8u) == 0xF0u) clen = 4u;
            if (di + clen > limit) break;
            bool valid = true;
            for (size_t k = 1u; k < clen; k++) {
                if (!src[si + k]) { valid = false; break; }
            }
            if (!valid) break;
            for (size_t k = 0u; k < clen; k++) dst[di++] = src[si++];
            chars++;
        }
    }
    while (di > 0u && dst[di - 1u] == ' ') di--;
    if (src[si] != '\0' && di + 3u < dst_cap) {
        dst[di++] = '.'; dst[di++] = '.'; dst[di++] = '.';
    }
    dst[di] = '\0';
}

static void insp_format_hover_tag(const iui_ctx_t *ctx, iui_node_t node, iui_rect_t r,
                                  char *out, size_t out_cap) {
    iui_node_kind_t kind = iui_node_kind(ctx, node);
    const char *kname = node_kind_name(kind);
    iui_a11y_info_t ai;
    memset(&ai, 0, sizeof(ai));
    (void)iui_a11y_get_info(ctx, node, &ai);

    const char *raw_lbl = (ai.label && ai.label[0]) ? ai.label : NULL;
    if (kind == IUI_NODE_TEXT) {
        uint32_t tidx = 0u;
        if (iui_node_resolve(ctx, node, &tidx)) {
            const iui_node_content_t *cn = iui_node_content_ro(ctx, tidx);
            if (cn && cn->text && cn->text[0]) raw_lbl = cn->text;
        }
    }

    char short_lbl[96];
    insp_copy_short_label(raw_lbl, short_lbl, sizeof(short_lbl), 20u);

    if (kind == IUI_NODE_TEXT && short_lbl[0]) {
        snprintf(out, out_cap, "<%s> \"%s\" \xC2\xB7 %.0f\xC3\x97%.0f",
                 kname, short_lbl, (double)r.w, (double)r.h);
    } else if (ai.role != IUI_A11Y_ROLE_NONE && ai.role != IUI_A11Y_ROLE_TEXT) {
        const char *rname = iui_a11y_role_name(ai.role);
        if (short_lbl[0]) {
            snprintf(out, out_cap, "<%s> %s \"%s\" \xC2\xB7 %.0f\xC3\x97%.0f",
                     kname, rname, short_lbl, (double)r.w, (double)r.h);
        } else {
            snprintf(out, out_cap, "<%s> %s \xC2\xB7 %.0f\xC3\x97%.0f",
                     kname, rname, (double)r.w, (double)r.h);
        }
    } else if (short_lbl[0]) {
        snprintf(out, out_cap, "<%s> \"%s\" \xC2\xB7 %.0f\xC3\x97%.0f",
                 kname, short_lbl, (double)r.w, (double)r.h);
    } else {
        snprintf(out, out_cap, "<%s> \xC2\xB7 %.0f\xC3\x97%.0f",
                 kname, (double)r.w, (double)r.h);
    }
}

static bool insp_place_box(iui_ctx_t *ctx, iui_node_t box, iui_rect_t raw_r, iui_rect_t win_r,
                           iui_rect_t *out_vis) {
    iui_rect_t vis = iui_rect_intersect(raw_r, win_r);
    if (vis.w <= 0.5f || vis.h <= 0.5f) {
        iui_node_set_display(ctx, box, IUI_DISPLAY_NONE);
        return false;
    }
    uint32_t bidx = 0u;
    if (iui_node_resolve(ctx, box, &bidx)) {
        iui_layout_hot_t *li = &ctx->nodes.layout_hot[bidx];
        iui_layout_ext_t *lx = iui_node_layout_ext_ensure(ctx, bidx);
        li->display = (uint8_t)IUI_DISPLAY_FLEX;
        if (lx) {
            lx->inset_x = iui_px(vis.x);
            lx->inset_y = iui_px(vis.y);
        }
        iui_lh_set_w(li, iui_px(fmaxf(2.0f, vis.w)));
        iui_lh_set_h(li, iui_px(fmaxf(2.0f, vis.h)));
        iui_node_mark_dirty(ctx, box, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
    }
    if (out_vis) *out_vis = vis;
    return true;
}

static void insp_position_hud(iui_inspector_t *in, bool target_in_bottom_left) {
    if (!in) return;
    float ww = 800.0f, wh = 600.0f;
    iui_win_size(in->ctx, in->win, &ww, &wh);
    const iui_tokens_t *tok = iui_ctx_tokens(in->ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float pad = 12.0f;
    float max_w = fminf(rem * 46.0f, fmaxf(140.0f, ww - pad * 2.0f));
    float pad_x = rem * 0.75f;
    float pad_y = rem * 0.45f;
    float gap_x = rem * 0.55f;
    float btn_w = fmaxf(28.0f, rem * 2.4f);
    float est_w = max_w;
    float est_h = fmaxf(btn_w + pad_y * 2.0f + 2.0f, rem * 2.4f);
    uint32_t tidx = 0u;
    if (iui_node_resolve(in->ctx, in->hud_txt, &tidx)) {
        float inner_w = max_w - pad_x * 2.0f - gap_x - btn_w - 2.0f;
        if (inner_w < 48.0f) inner_w = 48.0f;
        iui_vec2_t ts = iui_layout_measure_text_node(in->ctx, tidx, inner_w);
        float mw = ceilf(ts.x + pad_x * 2.0f + gap_x + btn_w + 4.0f);
        if (mw < est_w) est_w = mw;
        float mh = ceilf(fmaxf(btn_w, ts.y) + pad_y * 2.0f + 4.0f);
        if (mh > est_h) est_h = mh;
    }

    float top_y = pad;
    if (!iui_node_is_null(in->ignore_root) && iui_node_is_alive(in->ctx, in->ignore_root)) {
        iui_rect_t ir = iui_node_rect(in->ctx, in->ignore_root);
        if (ir.h > 1.0f && ir.y <= pad + 16.0f && ir.y + ir.h < wh * 0.45f) {
            top_y = ir.y + ir.h + pad;
        }
    }
    float max_x = fmaxf(pad, ww - est_w - pad);
    float max_y = fmaxf(pad, wh - est_h - pad);
    float ix = iui_clampf(pad, pad, max_x);
    float iy = iui_clampf(target_in_bottom_left ? top_y : (wh - est_h - pad), pad, max_y);

    uint32_t cidx = 0u;
    if (iui_node_resolve(in->ctx, in->hud_card, &cidx)) {
        iui_layout_ext_t *lx = iui_node_layout_ext_ensure(in->ctx, cidx);
        if (lx) {
            lx->inset_x = iui_px(ix);
            lx->inset_y = iui_px(iy);
            lx->max_w   = iui_px(max_w);
        }
        iui_node_mark_dirty(in->ctx, in->hud_card, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
    }
}

static void insp_position_hover_tag(iui_inspector_t *in, iui_rect_t hr, float ww, float wh) {
    if (!in) return;
    const iui_tokens_t *tok = iui_ctx_tokens(in->ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float pad_x = rem * 0.45f;
    float pad_y = rem * 0.20f;
    float max_tag_w = fmaxf(80.0f, ww - 8.0f);
    float tag_w = 140.0f;
    float tag_h = ceilf(fmaxf(22.0f, rem * 1.4f + pad_y * 2.0f + 2.0f));
    uint32_t tidx = 0u;
    if (iui_node_resolve(in->ctx, in->hover_tag_txt, &tidx)) {
        iui_vec2_t ts = iui_layout_measure_text_node(in->ctx, tidx, max_tag_w);
        tag_w = fminf(max_tag_w, ceilf(ts.x + pad_x * 2.0f + 6.0f));
        tag_h = ceilf(fmaxf(22.0f, ts.y + pad_y * 2.0f + 4.0f));
    }

    float min_top_y = 4.0f;
    if (!iui_node_is_null(in->ignore_root) && iui_node_is_alive(in->ctx, in->ignore_root)) {
        iui_rect_t ir = iui_node_rect(in->ctx, in->ignore_root);
        if (ir.h > 1.0f && ir.y <= 16.0f && ir.y + ir.h < wh * 0.45f) {
            min_top_y = ir.y + ir.h + 4.0f;
        }
    }

    const float gap = 4.0f;
    float ty = hr.y - tag_h - gap;
    if (hr.y < 28.0f || ty < min_top_y) {
        if (hr.y + hr.h + gap + tag_h <= wh - 4.0f) {
            ty = hr.y + hr.h + gap;
        } else {
            ty = fmaxf(min_top_y, hr.y + 4.0f);
        }
    }
    ty = iui_clampf(ty, 4.0f, fmaxf(4.0f, wh - tag_h - 4.0f));
    float tx = iui_clampf(hr.x, 4.0f, fmaxf(4.0f, ww - tag_w - 4.0f));

    uint32_t gidx = 0u;
    if (iui_node_resolve(in->ctx, in->hover_tag, &gidx)) {
        iui_layout_hot_t *li = &in->ctx->nodes.layout_hot[gidx];
        iui_layout_ext_t *lx = iui_node_layout_ext_ensure(in->ctx, gidx);
        li->display = (uint8_t)IUI_DISPLAY_FLEX;
        if (lx) {
            lx->inset_x = iui_px(tx);
            lx->inset_y = iui_px(ty);
            lx->max_w   = iui_px(max_tag_w);
        }
        iui_node_mark_dirty(in->ctx, in->hover_tag, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
    }
}

static void insp_update_visual(iui_inspector_t *in) {
    if (!in || !in->enabled) return;

    float ww = 800.0f, wh = 600.0f;
    iui_win_size(in->ctx, in->win, &ww, &wh);
    iui_rect_t win_r = { 0.0f, 0.0f, ww, wh };

    bool has_pin = iui_node_is_alive(in->ctx, in->pinned) && !insp_is_ignored(in, in->pinned);
    if (!has_pin && !iui_node_is_null(in->pinned)) {
        in->pinned = IUI_NODE_NULL;
    }
    bool has_hov = iui_node_is_alive(in->ctx, in->hovered) && !insp_is_ignored(in, in->hovered);
    if (!has_hov && !iui_node_is_null(in->hovered)) {
        in->hovered = IUI_NODE_NULL;
    }

    /* 1. Pinned element highlight (semantic Warning/Amber, independent from live hover) */
    if (has_pin) {
        iui_rect_t pr = iui_node_rect(in->ctx, in->pinned);
        iui_rect_t pv = iui_rect_intersect(pr, win_r);
        bool pin_changed = !in->pin_shown ||
            fabsf(pv.x - in->last_pin_vis.x) > 0.25f || fabsf(pv.y - in->last_pin_vis.y) > 0.25f ||
            fabsf(pv.w - in->last_pin_vis.w) > 0.25f || fabsf(pv.h - in->last_pin_vis.h) > 0.25f;
        if (pin_changed) {
            uint32_t pidx = 0u;
            if (iui_node_resolve(in->ctx, in->pin_box, &pidx)) {
                in->ctx->nodes.style_hot[pidx].bg_color = iui_rgba_a(in->ctx->tokens.warning_fg, 0.12f);
            }
            in->pin_shown = insp_place_box(in->ctx, in->pin_box, pr, win_r, &in->last_pin_vis);
        }
    } else if (in->pin_shown) {
        in->pin_shown = false;
        memset(&in->last_pin_vis, 0, sizeof(in->last_pin_vis));
        iui_node_set_display(in->ctx, in->pin_box, IUI_DISPLAY_NONE);
    }

    /* 2. Live hover highlight + floating dimension/tag badge (semantic Accent/Cyan, always live!) */
    iui_rect_t hov_vis = { 0.0f, 0.0f, 0.0f, 0.0f };
    bool hov_shown = false;
    if (has_hov) {
        uint32_t hidx = 0u;
        if (iui_node_resolve(in->ctx, in->hl_box, &hidx)) {
            in->ctx->nodes.style_hot[hidx].bg_color = iui_rgba_a(in->ctx->tokens.accent_fg, 0.16f);
        }
        iui_rect_t hr = iui_node_rect(in->ctx, in->hovered);
        hov_shown = insp_place_box(in->ctx, in->hl_box, hr, win_r, &hov_vis);
        if (hov_shown) {
            char tag_buf[160];
            insp_format_hover_tag(in->ctx, in->hovered, hr, tag_buf, sizeof(tag_buf));
            iui_node_set_text(in->ctx, in->hover_tag_txt, tag_buf);
            insp_position_hover_tag(in, hov_vis, ww, wh);
        }
    }
    if (!hov_shown) {
        iui_node_set_display(in->ctx, in->hl_box,    IUI_DISPLAY_NONE);
        iui_node_set_display(in->ctx, in->hover_tag, IUI_DISPLAY_NONE);
    }

    /* 3. Bottom HUD summary (pinned takes precedence for inspection readout, else hovered) */
    iui_node_t cur = has_pin ? in->pinned : (has_hov ? in->hovered : IUI_NODE_NULL);
    bool win_resized = (fabsf(ww - in->last_ww) > 0.5f || fabsf(wh - in->last_wh) > 0.5f);
    in->last_ww = ww;
    in->last_wh = wh;

    char buf[256];
    bool in_bottom = false;
    if (iui_node_is_null(cur)) {
        snprintf(buf, sizeof(buf),
                 "Inspector Active \xE2\x80\x94 Tap or hover to inspect (Esc or \xE2\x9C\x95 to close)");
    } else {
        iui_rect_t r = iui_node_rect(in->ctx, cur);
        iui_a11y_info_t ai;
        memset(&ai, 0, sizeof(ai));
        (void)iui_a11y_get_info(in->ctx, cur, &ai);
        snprintf(buf, sizeof(buf), "%s #%u <%s> role=%s rect=[%.0f,%.0f %.0fx%.0f] \"%s\"",
                 has_pin ? "[PINNED]" : "[HOVER]",
                 cur.raw, node_kind_name(iui_node_kind(in->ctx, cur)),
                 iui_a11y_role_name(ai.role),
                 (double)r.x, (double)r.y, (double)r.w, (double)r.h,
                 ai.label ? ai.label : "");
        in_bottom = (r.y + r.h > wh - 76.0f && r.x < ww * 0.75f);
        if (!in_bottom && hov_shown) {
            in_bottom = (hov_vis.y + hov_vis.h > wh - 76.0f && hov_vis.x < ww * 0.75f);
        }
    }
    bool hud_txt_changed = (strcmp(in->last_hud_txt, buf) != 0);
    if (hud_txt_changed) {
        size_t blen = strlen(buf);
        if (blen >= sizeof(in->last_hud_txt)) blen = sizeof(in->last_hud_txt) - 1u;
        memcpy(in->last_hud_txt, buf, blen);
        in->last_hud_txt[blen] = '\0';
        iui_node_set_text(in->ctx, in->hud_txt, in->last_hud_txt);
    }
    if (hud_txt_changed || in_bottom != in->hud_in_bottom || win_resized) {
        in->hud_in_bottom = in_bottom;
        insp_position_hud(in, in_bottom);
    }
}

static void insp_key_cap(iui_ev_t *ev, void *ud) {
    iui_inspector_t *in = (iui_inspector_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    uint32_t ch = (ev->key >= IUI_KEY_CHAR) ? (ev->key - IUI_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';
    if ((ev->mods & IUI_MOD_CTRL) != 0u && (ev->mods & IUI_MOD_SHIFT) != 0u && ch == 'i') {
        iui_inspector_toggle(in);
        ev->stop_propagation = true; ev->prevent_default = true;
    } else if (in->enabled && ev->key == IUI_KEY_ESCAPE &&
               !ovl_higher_open(ev->ctx, IUI_OVL_INSPECTOR)) {
        if (!iui_node_is_null(in->pinned)) {
            in->pinned = IUI_NODE_NULL;
            insp_update_visual(in);
        } else {
            iui_inspector_set_enabled(in, false);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
    }
}

static void insp_move_cap(iui_ev_t *ev, void *ud) {
    iui_inspector_t *in = (iui_inspector_t *)ud;
    if (!in || !in->enabled) return;
    if (!insp_is_ignored(in, ev->target)) {
        if (iui_node_eq(in->hovered, ev->target)) return;
        in->hovered = ev->target;
        insp_update_visual(in);
    } else if (!iui_node_is_null(in->hovered)) {
        in->hovered = IUI_NODE_NULL;
        insp_update_visual(in);
    }
}

static void insp_down_cap(iui_ev_t *ev, void *ud) {
    iui_inspector_t *in = (iui_inspector_t *)ud;
    if (!in || !in->enabled || ev->button != 0u) return;
    if (!insp_is_ignored(in, ev->target)) {
        if (iui_node_eq(in->pinned, ev->target)) {
            in->pinned = IUI_NODE_NULL;
        } else {
            in->pinned = ev->target;
        }
        in->hovered = ev->target;
        insp_update_visual(in);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void insp_on_close_btn(iui_ev_t *ev, void *ud) {
    iui_inspector_t *in = (iui_inspector_t *)ud;
    if (!in) return;
    iui_inspector_set_enabled(in, false);
    if (ev) {
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void insp_leave_win(iui_ev_t *ev, void *ud) {
    (void)ev;
    iui_inspector_t *in = (iui_inspector_t *)ud;
    if (!in || !in->enabled) return;
    if (!iui_node_is_null(in->hovered)) {
        in->hovered = IUI_NODE_NULL;
        insp_update_visual(in);
    }
}

static void insp_cleanup(void *ud) {
    iui_inspector_t *in = (iui_inspector_t *)ud;
    if (!in) return;
    ovl_set_open(in->ctx, IUI_OVL_INSPECTOR, &in->ovl_counted, false);
    if (in->ctx) {
        if (in->ctx->inspector_ptr == in) in->ctx->inspector_ptr = NULL;
        for (uint32_t i = 0u; i < in->ctx->wins.count; i++) {
            if (in->ctx->wins.svc_inspector[i] == in) in->ctx->wins.svc_inspector[i] = NULL;
        }
    }
    if (in->key_lid   && iui_node_is_alive(in->ctx, in->win_root)) iui_node_off(in->ctx, in->win_root, in->key_lid);
    if (in->move_lid  && iui_node_is_alive(in->ctx, in->win_root)) iui_node_off(in->ctx, in->win_root, in->move_lid);
    if (in->down_lid  && iui_node_is_alive(in->ctx, in->win_root)) iui_node_off(in->ctx, in->win_root, in->down_lid);
    if (in->leave_lid && iui_node_is_alive(in->ctx, in->win_root)) iui_node_off(in->ctx, in->win_root, in->leave_lid);
    if (iui_node_is_alive(in->ctx, in->overlay)) iui_node_destroy(in->ctx, in->overlay);
    iui_alloc_t a = in->alloc;
    iui_mem_free(&a, in);
}

iui_inspector_t *iui_inspector_create(iui_ctx_t *ctx, iui_win_t win) {
    if (!ctx) return NULL;
    iui_node_t wroot = iui_win_root(ctx, win);
    if (iui_node_is_null(wroot)) return NULL;
    iui_inspector_t *in = (iui_inspector_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_inspector_t));
    if (!in) return NULL;
    in->alloc       = ctx->alloc;
    in->ctx         = ctx;
    in->win         = win;
    in->win_root    = wroot;
    in->ignore_root = IUI_NODE_NULL;
    in->enabled_sig = iui_sig_bool(ctx, false);

    in->overlay = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_append(ctx, wroot, in->overlay);
    {
        iui_layout_in_t li = iui_layout_in_default();
        li.display = IUI_DISPLAY_NONE;
        li.pos     = IUI_POS_ABSOLUTE;
        li.inset_x = iui_px(0.0f);
        li.inset_y = iui_px(0.0f);
        li.width   = iui_pct(100.0f);
        li.height  = iui_pct(100.0f);
        iui_node_set_layout(ctx, in->overlay, &li);
        iui_style_t st = iui_style_default();
        st.z_index        = 960;
        st.pointer_events = IUI_PE_NONE;
        iui_node_set_style(ctx, in->overlay, &st);
    }

    /* Pinned highlight box (semantic Warning/Amber token) */
    in->pin_box = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_append(ctx, in->overlay, in->pin_box);
    {
        iui_layout_in_t li = iui_layout_in_default();
        li.display = IUI_DISPLAY_NONE;
        li.pos     = IUI_POS_ABSOLUTE;
        iui_node_set_layout(ctx, in->pin_box, &li);
        iui_style_t st = iui_style_default();
        st.bg_kind        = IUI_BG_SOLID;
        st.bg_color       = iui_rgba_a(ctx->tokens.warning_fg, 0.12f);
        st.border_w       = 2.0f;
        st.border_tok     = IUI_TOK_WARNING_FG;
        st.radius         = iui_radii_all(ctx->tokens.rad_sm);
        st.pointer_events = IUI_PE_NONE;
        iui_node_set_style(ctx, in->pin_box, &st);
    }

    /* Live hover highlight box (semantic Accent/Cyan token) */
    in->hl_box = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_append(ctx, in->overlay, in->hl_box);
    {
        iui_layout_in_t li = iui_layout_in_default();
        li.display = IUI_DISPLAY_NONE;
        li.pos     = IUI_POS_ABSOLUTE;
        iui_node_set_layout(ctx, in->hl_box, &li);
        iui_style_t st = iui_style_default();
        st.bg_kind        = IUI_BG_SOLID;
        st.bg_color       = iui_rgba_a(ctx->tokens.accent_fg, 0.16f);
        st.border_w       = 2.0f;
        st.border_tok     = IUI_TOK_ACCENT_FG;
        st.radius         = iui_radii_all(ctx->tokens.rad_sm);
        st.pointer_events = IUI_PE_NONE;
        iui_node_set_style(ctx, in->hl_box, &st);
    }

    /* Compact floating hover dimension/tag badge attached to hl_box */
    in->hover_tag = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_append(ctx, in->overlay, in->hover_tag);
    {
        iui_layout_in_t li = iui_layout_in_default();
        li.display = IUI_DISPLAY_NONE;
        li.pos     = IUI_POS_ABSOLUTE;
        li.pad     = iui_pad_xy_rem(0.45f, 0.20f);
        iui_node_set_layout(ctx, in->hover_tag, &li);
        iui_style_t st = iui_style_default();
        st.bg_kind          = IUI_BG_SOLID;
        st.bg_tok           = IUI_TOK_SURFACE_POPOVER;
        st.border_w         = 1.0f;
        st.border_tok       = IUI_TOK_BORDER_SUBTLE;
        st.radius           = iui_radii_all(ctx->tokens.rad_sm);
        st.elev             = IUI_ELEV_3;
        st.inner_rim        = 0.14f;
        /* Keep Inspector hover badge crisp opaque popover (0 extra full-screen Kawase blur passes at z=960) */
        st.pointer_events   = IUI_PE_NONE;
        iui_node_set_style(ctx, in->hover_tag, &st);
    }
    IUI_MOUNT(ctx, in->hover_tag) {
        in->hover_tag_txt = iui_build_text(ctx, "", &(iui_text_t){
            .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_PRIMARY, .monospace = true,
            .wrap = false, .overflow = IUI_TEXT_ELLIPSIS, .non_selectable = true,
        });
        iui_node_set_pointer_events(ctx, in->hover_tag_txt, IUI_PE_NONE);
    }

    /* Bottom-left HUD pill with tappable Close (✕) button so touch users can always exit */
    in->hud_card = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_append(ctx, in->overlay, in->hud_card);
    {
        iui_layout_in_t li = iui_layout_in_default();
        li.pos         = IUI_POS_ABSOLUTE;
        li.dir         = IUI_DIR_ROW;
        li.align_items = IUI_CENTER;
        li.gap_x       = iui_rem(0.55f);
        li.inset_x     = iui_rem(0.75f);
        li.inset_y     = iui_rem(0.75f);
        li.pad         = iui_pad_xy_rem(0.75f, 0.45f);
        li.max_w       = iui_rem(46.0f);
        iui_node_set_layout(ctx, in->hud_card, &li);
        iui_style_t st = iui_style_default();
        st.bg_kind          = IUI_BG_SOLID;
        st.bg_tok           = IUI_TOK_SURFACE_POPOVER;
        st.border_w         = 1.0f;
        st.border_tok       = IUI_TOK_BORDER_SUBTLE;
        st.radius           = iui_radii_all(ctx->tokens.rad_md);
        st.elev             = IUI_ELEV_3;
        st.inner_rim        = 0.15f;
        /* Keep Inspector HUD pill crisp opaque popover (0 extra full-screen Kawase blur passes at z=960) */
        st.pointer_events   = IUI_PE_AUTO;
        iui_node_set_style(ctx, in->hud_card, &st);
    }
    IUI_MOUNT(ctx, in->hud_card) {
        in->hud_txt = iui_build_text(ctx, "Inspector Active", &(iui_text_t){
            .role = IUI_TYPE_CODE_SM, .fg_tok = IUI_TOK_FG_PRIMARY, .monospace = true,
            .wrap = true, .non_selectable = true,
        });
        iui_node_set_pointer_events(ctx, in->hud_txt, IUI_PE_NONE);
        {
            uint32_t tidx = 0u;
            if (iui_node_resolve(ctx, in->hud_txt, &tidx)) {
                ctx->nodes.layout_hot[tidx].flex_shrink = 1.0f;
                iui_layout_ext_t *tlx = iui_node_layout_ext_ensure(ctx, tidx);
                if (tlx) tlx->min_w = iui_px(0.0f);
            }
        }
        in->hud_close_btn = iui_build_icon_button(ctx, &(iui_icon_btn_t){
            .icon       = IUI_ICON_CLOSE,
            .a11y_label = "Close Element Inspector",
            .variant    = IUI_BTN_GHOST,
            .on_click   = insp_on_close_btn,
            .ud         = in,
        });
        {
            uint32_t bidx = 0u;
            if (iui_node_resolve(ctx, in->hud_close_btn, &bidx)) {
                ctx->nodes.layout_hot[bidx].flex_shrink = 0.0f;
                iui_layout_ext_t *blx = iui_node_layout_ext_ensure(ctx, bidx);
                if (blx) {
                    blx->min_w = iui_rem(2.4f);
                    blx->min_h = iui_rem(2.4f);
                }
            }
        }
    }
    insp_position_hud(in, false);

    in->key_lid   = iui_node_on(ctx, wroot, IUI_EV_KEY_DOWN,      true,  insp_key_cap,   in);
    in->move_lid  = iui_node_on(ctx, wroot, IUI_EV_POINTER_MOVE,  true,  insp_move_cap,  in);
    in->down_lid  = iui_node_on(ctx, wroot, IUI_EV_POINTER_DOWN,  true,  insp_down_cap,  in);
    in->leave_lid = iui_node_on(ctx, wroot, IUI_EV_POINTER_LEAVE, false, insp_leave_win, in);
    ctx->inspector_ptr = in;
    iui_on_cleanup(ctx, insp_cleanup, in);
    return in;
}

void iui_inspector_set_enabled(iui_inspector_t *insp, bool enabled) {
    if (!insp) return;
    if (insp->enabled == enabled) {
        if (!enabled) {
            insp->pinned  = IUI_NODE_NULL;
            insp->hovered = IUI_NODE_NULL;
            iui_node_set_display(insp->ctx, insp->hl_box,    IUI_DISPLAY_NONE);
            iui_node_set_display(insp->ctx, insp->pin_box,   IUI_DISPLAY_NONE);
            iui_node_set_display(insp->ctx, insp->hover_tag, IUI_DISPLAY_NONE);
            iui_node_set_display(insp->ctx, insp->overlay,   IUI_DISPLAY_NONE);
        }
        return;
    }
    insp->enabled = enabled;
    ovl_set_open(insp->ctx, IUI_OVL_INSPECTOR, &insp->ovl_counted, enabled);
    if (!enabled) {
        insp->pinned         = IUI_NODE_NULL;
        insp->hovered        = IUI_NODE_NULL;
        insp->pin_shown      = false;
        insp->last_hud_txt[0] = '\0';
        memset(&insp->last_pin_vis, 0, sizeof(insp->last_pin_vis));
        iui_node_set_display(insp->ctx, insp->hl_box,    IUI_DISPLAY_NONE);
        iui_node_set_display(insp->ctx, insp->pin_box,   IUI_DISPLAY_NONE);
        iui_node_set_display(insp->ctx, insp->hover_tag, IUI_DISPLAY_NONE);
        iui_node_set_display(insp->ctx, insp->overlay,   IUI_DISPLAY_NONE);
    } else {
        insp->pinned         = IUI_NODE_NULL;
        insp->pin_shown      = false;
        insp->last_hud_txt[0] = '\0';
        memset(&insp->last_pin_vis, 0, sizeof(insp->last_pin_vis));
        iui_node_t hov = iui_hovered_node(insp->ctx);
        if (iui_node_is_alive(insp->ctx, hov) &&
            node_is_descendant_of(insp->ctx, hov, insp->win_root) &&
            !insp_is_ignored(insp, hov)) {
            insp->hovered = hov;
        } else {
            insp->hovered = IUI_NODE_NULL;
        }
        iui_node_set_display(insp->ctx, insp->overlay, IUI_DISPLAY_FLEX);
        insp_update_visual(insp);
    }
    if (!iui_sig_is_null(insp->enabled_sig)) {
        iui_sig_set_bool(insp->ctx, insp->enabled_sig, enabled);
    }
}

void iui_inspector_toggle(iui_inspector_t *insp) {
    if (insp) iui_inspector_set_enabled(insp, !insp->enabled);
}

bool iui_inspector_is_enabled(const iui_inspector_t *insp) { return insp ? insp->enabled : false; }

iui_sig_t iui_inspector_enabled_signal(const iui_inspector_t *insp) {
    return insp ? insp->enabled_sig : IUI_SIG_NULL;
}

void iui_inspector_set_ignore_root(iui_inspector_t *insp, iui_node_t ignore_root) {
    if (!insp) return;
    insp->ignore_root = ignore_root;
    if (insp->enabled) {
        bool changed = false;
        if (!iui_node_is_null(insp->hovered) && insp_is_ignored(insp, insp->hovered)) {
            insp->hovered = IUI_NODE_NULL;
            changed = true;
        }
        if (!iui_node_is_null(insp->pinned) && insp_is_ignored(insp, insp->pinned)) {
            insp->pinned = IUI_NODE_NULL;
            changed = true;
        }
        if (changed) insp_update_visual(insp);
    }
}

void iui_inspector_pin(iui_inspector_t *insp, iui_node_t node) {
    if (!insp) return;
    insp->pinned = (!iui_node_is_null(node) && !insp_is_ignored(insp, node)) ? node : IUI_NODE_NULL;
    if (insp->enabled) insp_update_visual(insp);
}

iui_node_t iui_inspector_pinned(const iui_inspector_t *insp) { return insp ? insp->pinned : IUI_NODE_NULL; }
iui_node_t iui_inspector_hovered(const iui_inspector_t *insp) { return insp ? insp->hovered : IUI_NODE_NULL; }

iui_inspector_t *iui_ctx_inspector(const iui_ctx_t *ctx) {
    return ctx ? (iui_inspector_t *)ctx->inspector_ptr : NULL;
}

bool iui_inspector_dump_json(const iui_ctx_t *ctx, const iui_inspector_t *insp, iui_str_buf_t *out) {
    if (!ctx || !out) return false;
    iui_str_buf_clear(out);
    iui_node_t target = IUI_NODE_NULL;
    bool enabled = false;
    bool is_pinned = false;
    if (insp) {
        enabled = insp->enabled;
        if (iui_node_is_alive(ctx, insp->pinned))       { target = insp->pinned; is_pinned = true; }
        else if (iui_node_is_alive(ctx, insp->hovered)) { target = insp->hovered; }
    }
    if (iui_node_is_null(target)) target = iui_hovered_node(ctx);
    if (iui_node_is_null(target)) target = iui_focus_get(ctx);

    iui_rect_t r = iui_node_rect(ctx, target);
    iui_a11y_info_t ai;
    memset(&ai, 0, sizeof(ai));
    (void)iui_a11y_get_info(ctx, target, &ai);
    char buf[256];
    snprintf(buf, sizeof(buf),
             "{\"ok\":true,\"enabled\":%s,\"pinned\":%s,\"node\":%u,\"kind\":\"%s\",\"role\":\"%s\","
             "\"rect\":[%.1f,%.1f,%.1f,%.1f],\"label\":\"",
             enabled ? "true" : "false", is_pinned ? "true" : "false",
             target.raw, node_kind_name(iui_node_kind(ctx, target)),
             iui_a11y_role_name(ai.role),
             (double)r.x, (double)r.y, (double)r.w, (double)r.h);
    iui_str_buf_append_cstr(out, buf);
    for (const unsigned char *p = (const unsigned char *)(ai.label ? ai.label : ""); *p; p++) {
        if (*p == '"' || *p == '\\') {
            char esc[2] = { '\\', (char)*p };
            iui_str_buf_append(out, esc, 2u);
        } else if (*p == '\n') {
            iui_str_buf_append_cstr(out, "\\n");
        } else if (*p == '\r') {
            iui_str_buf_append_cstr(out, "\\r");
        } else if (*p == '\t') {
            iui_str_buf_append_cstr(out, "\\t");
        } else if (*p == '\b') {
            iui_str_buf_append_cstr(out, "\\b");
        } else if (*p == '\f') {
            iui_str_buf_append_cstr(out, "\\f");
        } else if (*p < 0x20u) {
            char u[8];
            snprintf(u, sizeof(u), "\\u%04x", (unsigned)*p);
            iui_str_buf_append_cstr(out, u);
        } else {
            char ch = (char)*p;
            iui_str_buf_append(out, &ch, 1u);
        }
    }
    iui_str_buf_append_cstr(out, "\"}");
    return true;
}

/* ==================== 31. Lazy Per-Window Built-In Services ==================== */

static iui_scope_t iui_win_ensure_svc_scope(iui_ctx_t *ctx, uint32_t widx) {
    if (iui_scope_is_null(ctx->wins.svc_scope[widx]) ||
        !iui_scope_is_alive(ctx, ctx->wins.svc_scope[widx])) {
        ctx->wins.svc_scope[widx] = iui_scope_create(ctx, ctx->root_scope);
    }
    return ctx->wins.svc_scope[widx];
}

iui_toast_mgr_t *iui_win_toasts(iui_ctx_t *ctx, iui_win_t win) {
    uint32_t widx = 0u;
    if (!iui_win_resolve(ctx, win, &widx)) return NULL;
    if (ctx->wins.svc_toasts[widx]) return (iui_toast_mgr_t *)ctx->wins.svc_toasts[widx];
    iui_scope_t sc = iui_win_ensure_svc_scope(ctx, widx);
    iui_node_t saved_last = ctx->build_last;
    iui_scope_push(ctx, sc);
    iui_toast_mgr_t *svc = iui_toast_mgr_create(ctx, win);
    iui_scope_pop(ctx);
    ctx->build_last = saved_last;
    ctx->wins.svc_toasts[widx] = svc;
    return svc;
}

iui_tooltip_mgr_t *iui_win_tooltips(iui_ctx_t *ctx, iui_win_t win) {
    uint32_t widx = 0u;
    if (!iui_win_resolve(ctx, win, &widx)) return NULL;
    if (ctx->wins.svc_tooltips[widx]) return (iui_tooltip_mgr_t *)ctx->wins.svc_tooltips[widx];
    iui_scope_t sc = iui_win_ensure_svc_scope(ctx, widx);
    iui_node_t saved_last = ctx->build_last;
    iui_scope_push(ctx, sc);
    iui_tooltip_mgr_t *svc = iui_tooltip_mgr_create(ctx, win);
    iui_scope_pop(ctx);
    ctx->build_last = saved_last;
    ctx->wins.svc_tooltips[widx] = svc;
    return svc;
}

iui_tooltip_mgr_t *iui_win_tooltips_peek(const iui_ctx_t *ctx, iui_win_t win) {
    uint32_t widx = 0u;
    if (!iui_win_resolve(ctx, win, &widx)) return NULL;
    return (iui_tooltip_mgr_t *)ctx->wins.svc_tooltips[widx];
}

iui_palette_t *iui_win_palette(iui_ctx_t *ctx, iui_win_t win) {
    uint32_t widx = 0u;
    if (!iui_win_resolve(ctx, win, &widx)) return NULL;
    if (ctx->wins.svc_palette[widx]) return (iui_palette_t *)ctx->wins.svc_palette[widx];
    iui_scope_t sc = iui_win_ensure_svc_scope(ctx, widx);
    iui_node_t saved_last = ctx->build_last;
    iui_scope_push(ctx, sc);
    iui_palette_t *svc = iui_palette_create(ctx, win);
    iui_scope_pop(ctx);
    ctx->build_last = saved_last;
    ctx->wins.svc_palette[widx] = svc;
    return svc;
}

iui_context_menu_t *iui_win_menu(iui_ctx_t *ctx, iui_win_t win) {
    uint32_t widx = 0u;
    if (!iui_win_resolve(ctx, win, &widx)) return NULL;
    if (ctx->wins.svc_menu[widx]) return (iui_context_menu_t *)ctx->wins.svc_menu[widx];
    iui_scope_t sc = iui_win_ensure_svc_scope(ctx, widx);
    iui_node_t saved_last = ctx->build_last;
    iui_scope_push(ctx, sc);
    iui_context_menu_t *svc = iui_context_menu_create(ctx, win);
    iui_scope_pop(ctx);
    ctx->build_last = saved_last;
    ctx->wins.svc_menu[widx] = svc;
    return svc;
}

iui_hints_t *iui_win_hints(iui_ctx_t *ctx, iui_win_t win) {
    uint32_t widx = 0u;
    if (!iui_win_resolve(ctx, win, &widx)) return NULL;
    if (ctx->wins.svc_hints[widx]) return (iui_hints_t *)ctx->wins.svc_hints[widx];
    iui_scope_t sc = iui_win_ensure_svc_scope(ctx, widx);
    iui_node_t saved_last = ctx->build_last;
    iui_scope_push(ctx, sc);
    iui_hints_t *svc = iui_hints_create(ctx, win);
    iui_scope_pop(ctx);
    ctx->build_last = saved_last;
    ctx->wins.svc_hints[widx] = svc;
    return svc;
}

iui_inspector_t *iui_win_inspector(iui_ctx_t *ctx, iui_win_t win) {
    uint32_t widx = 0u;
    if (!iui_win_resolve(ctx, win, &widx)) return NULL;
    if (ctx->wins.svc_inspector[widx]) return (iui_inspector_t *)ctx->wins.svc_inspector[widx];
    iui_scope_t sc = iui_win_ensure_svc_scope(ctx, widx);
    iui_node_t saved_last = ctx->build_last;
    iui_scope_push(ctx, sc);
    iui_inspector_t *svc = iui_inspector_create(ctx, win);
    iui_scope_pop(ctx);
    ctx->build_last = saved_last;
    ctx->wins.svc_inspector[widx] = svc;
    return svc;
}

/* ==================== Custom GPU Shader Canvas Component ==================== */

typedef struct {
    iui_ev_fn fn;
    void     *ud;
} sc_key_box_t;

static void shader_canvas_key_cb(iui_ev_t *ev, void *ud) {
    if (!ev || !ud) return;
    if (ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_SPACE) {
        sc_key_box_t *box = (sc_key_box_t *)ud;
        if (box->fn) {
            box->fn(ev, box->ud);
            ev->stop_propagation = true;
            ev->prevent_default  = true;
        }
    }
}

iui_node_t iui_build_shader_canvas(iui_ctx_t *ctx, iui_node_t parent,
                                   const iui_shader_canvas_spec_t *spec) {
    if (!ctx || !spec) return IUI_NODE_NULL;
    iui_node_t n = iui_node_create(ctx, IUI_NODE_SHADER);
    if (iui_node_is_null(n)) return IUI_NODE_NULL;

    iui_layout_in_t li = iui_layout_in_default();
    li.pos       = spec->position;
    li.width     = spec->w;
    li.height    = spec->h;
    li.min_w     = spec->min_w;
    li.min_h     = spec->min_h;
    li.flex_grow = spec->grow;
    if (spec->position == IUI_POS_ABSOLUTE) {
        li.inset_x = spec->inset_left;
        li.inset_y = spec->inset_top;
        if (li.width.unit == IUI_LEN_AUTO) {
            li.width = iui_pct(100.0f);
        }
        if (li.height.unit == IUI_LEN_AUTO) {
            li.height = iui_pct(100.0f);
        }
    }
    iui_node_set_layout(ctx, n, &li);

    iui_style_t st = iui_style_default();
    float rad = spec->radius;
    if (spec->radius_rem > 0.0f) rad = spec->radius_rem * iui_ctx_tokens(ctx)->rem_px;
    if (rad > 0.0f) st.radius = iui_radii_all(rad);
    st.opacity = (spec->opacity > 0.0f) ? iui_clampf(spec->opacity, 0.0f, 1.0f) : 1.0f;
    st.z_index = spec->z_index;
    if (spec->on_click) {
        st.cursor = (spec->cursor != IUI_CURSOR_INHERIT) ? spec->cursor : IUI_CURSOR_POINTER;
    } else if (spec->decorative) {
        st.pointer_events = IUI_PE_NONE;
    } else if (spec->cursor != IUI_CURSOR_INHERIT) {
        st.cursor = spec->cursor;
    }
    iui_node_set_style(ctx, n, &st);

    if (!iui_shader_is_null(spec->shader)) {
        iui_shader_canvas_set_shader(ctx, n, spec->shader);
    }
    if (spec->initial_params && spec->initial_param_count > 0u) {
        iui_shader_canvas_set_params(ctx, n, spec->initial_params, spec->initial_param_count);
    }

    if (spec->on_click) {
        iui_a11y_set_role(ctx, n, IUI_A11Y_ROLE_BUTTON);
        iui_a11y_set_label(ctx, n, (spec->a11y_label && spec->a11y_label[0]) ? spec->a11y_label : "Interactive shader canvas");
        iui_a11y_set_states(ctx, n, IUI_A11Y_STATE_FOCUSABLE, true);
        (void)iui_node_on(ctx, n, IUI_EV_CLICK, false, spec->on_click, spec->on_click_ud);
        sc_key_box_t *kb = (sc_key_box_t *)iui_scope_alloc(ctx, sizeof(sc_key_box_t));
        if (kb) {
            kb->fn = spec->on_click;
            kb->ud = spec->on_click_ud;
            (void)iui_node_on(ctx, n, IUI_EV_KEY_DOWN, false, shader_canvas_key_cb, kb);
        }
    } else if (spec->decorative) {
        iui_a11y_set_role(ctx, n, IUI_A11Y_ROLE_NONE);
        iui_a11y_set_states(ctx, n, IUI_A11Y_STATE_HIDDEN, true);
    } else {
        iui_a11y_set_role(ctx, n, IUI_A11Y_ROLE_IMAGE);
        if (spec->a11y_label && spec->a11y_label[0]) {
            iui_a11y_set_label(ctx, n, spec->a11y_label);
        }
    }

    if (spec->on_frame) {
        (void)iui_on_frame(ctx, spec->animate_sig, spec->on_frame, spec->on_frame_ud);
    }

    if (!iui_node_is_null(parent)) {
        iui_node_append(ctx, parent, n);
    }
    ctx->build_last = n;
    return n;
}

/* ==================== 34. Inline Code Chips Prose (IUI_PROSE) ==================== */

iui_node_t iui_build_prose(iui_ctx_t *ctx, const iui_prose_t *spec) {
    if (!ctx) return IUI_NODE_NULL;
    const char *src = (spec && spec->text) ? spec->text : "";
    size_t src_len = strlen(src);

    iui_str_buf_t out;
    iui_str_buf_init(&out, ctx->alloc);

    iui_text_span_t stack_spans[16];
    iui_text_span_t *spans = stack_spans;
    uint32_t span_count = 0u;
    uint32_t span_cap   = 16u;

    size_t i = 0u;
    while (i < src_len) {
        if (src[i] == '`') {
            if (i + 1u < src_len && src[i + 1u] == '`') {
                /* Escaped double backtick -> literal single backtick */
                (void)iui_str_buf_append(&out, "`", 1u);
                i += 2u;
                continue;
            }
            size_t close_pos = i + 1u;
            while (close_pos < src_len && src[close_pos] != '`') close_pos++;
            if (close_pos < src_len && close_pos > i + 1u) {
                const char *sym = src + i + 1u;
                uint32_t sym_len = (uint32_t)(close_pos - (i + 1u));
                uint32_t sp_start = (uint32_t)out.len;
                (void)iui_str_buf_append(&out, sym, sym_len);

                if (span_count >= span_cap) {
                    uint32_t ncap = span_cap * 2u;
                    iui_text_span_t *ns = NULL;
                    if (spans == stack_spans) {
                        ns = (iui_text_span_t *)iui_mem_realloc(&ctx->alloc, NULL, (size_t)ncap * sizeof(iui_text_span_t));
                        if (ns) memcpy(ns, stack_spans, (size_t)span_count * sizeof(iui_text_span_t));
                    } else {
                        ns = (iui_text_span_t *)iui_mem_realloc(&ctx->alloc, spans, (size_t)ncap * sizeof(iui_text_span_t));
                    }
                    if (ns) {
                        spans    = ns;
                        span_cap = ncap;
                    }
                }
                if (span_count < span_cap) {
                    iui_text_span_t *sp = &spans[span_count++];
                    memset(sp, 0, sizeof(*sp));
                    sp->start     = sp_start;
                    sp->len       = sym_len;
                    sp->monospace = true;
                    uint32_t lid = (spec && spec->resolve_link)
                                 ? spec->resolve_link(sym, sym_len, spec->ud) : 0u;
                    if (lid != 0u) {
                        sp->fg_tok    = IUI_TOK_ACCENT_FG;
                        sp->bg_tok    = IUI_TOK_SURFACE_TINTED;
                        sp->underline = true;
                        sp->link_id   = lid;
                    } else {
                        sp->fg_tok    = IUI_TOK_FG_PRIMARY;
                        sp->bg_tok    = IUI_TOK_SURFACE_ELEVATED;
                    }
                }
                i = close_pos + 1u;
                continue;
            }
        }
        size_t plain_start = i;
        i++;
        while (i < src_len && src[i] != '`') i++;
        (void)iui_str_buf_append(&out, src + plain_start, i - plain_start);
    }

    iui_color_tok_t fg_tok = (spec && spec->fg_tok != IUI_TOK_NONE) ? spec->fg_tok : IUI_TOK_FG_SECONDARY;
    bool do_wrap = !(spec && spec->no_wrap);
    bool do_sel  = !(spec && spec->non_selectable);
    iui_node_t node = iui_build_text(ctx, iui_str_buf_cstr(&out), &(iui_text_t){
        .role           = spec ? spec->role : IUI_TYPE_BODY,
        .fg_tok         = fg_tok,
        .wrap           = do_wrap,
        .selectable     = do_sel,
        .non_selectable = !do_sel,
        .align          = spec ? spec->align : IUI_TEXT_LEFT,
    });
    if (!iui_node_is_null(node)) {
        if (span_count > 0u) {
            iui_node_set_text_spans(ctx, node, spans, span_count);
        }
        if (spec && spec->on_link_click) {
            iui_node_set_span_click(ctx, node, spec->on_link_click, spec->ud);
        }
        if (spec && spec->a11y_label && spec->a11y_label[0]) {
            iui_a11y_set_label(ctx, node, spec->a11y_label);
        }
    }

    if (spans != stack_spans) iui_mem_free(&ctx->alloc, spans);
    iui_str_buf_free(&out);
    ctx->build_last = node;
    return node;
}

/* ==================== 35. Multi-Line Soft-Wrapping TextArea (IUI_TEXTAREA) ==================== */

typedef struct {
    uint32_t byte_start;
    uint32_t byte_end;
    uint32_t next_start;
    float    width_px;
} iui_ta_vline_t;

typedef struct {
    iui_node_t sel_node;
    iui_node_t txt_node;
} iui_ta_slot_t;

typedef struct {
    iui_alloc_t        alloc;
    iui_ctx_t         *ctx;
    iui_scope_t        owner_scope;
    iui_node_t         box;
    iui_node_t         canvas_box;
    iui_node_t         ph_node;
    iui_node_t         caret_node;
    iui_doc_t          doc;
    bool               owns_doc;
    iui_sig_t          value_sig;
    char              *placeholder;
    uint32_t           min_rows;
    uint32_t           max_rows;
    bool               monospace;
    bool               disabled;
    bool               read_only;
    bool               submit_on_enter;
    bool               hovered;
    bool               syncing_sig;
    bool               in_layout_sync;
    bool               has_pref_x;
    float              pref_x;
    float              last_wrap_w;
    float              last_box_h;
    float              last_dpi;
    float              scroll_y;
    iui_ta_vline_t    *lines;
    uint32_t           line_count;
    uint32_t           line_cap;
    iui_ta_slot_t     *slots;
    uint32_t           slot_count;
    uint32_t           slot_cap;
    iui_text_change_fn on_change;
    iui_text_change_fn on_submit;
    void              *ud;
} iui_ta_rt_t;

static void iui_ta_cleanup(void *ud) {
    iui_ta_rt_t *rt = (iui_ta_rt_t *)ud;
    if (!rt) return;
    if (rt->owns_doc && !iui_doc_is_null(rt->doc)) {
        iui_doc_destroy(rt->ctx, rt->doc);
    }
    iui_alloc_t a = rt->alloc;
    iui_mem_free(&a, rt->placeholder);
    iui_mem_free(&a, rt->lines);
    iui_mem_free(&a, rt->slots);
}

static size_t ta_utf8_next(const char *s, size_t len, size_t pos) {
    if (pos >= len) return len;
    pos++;
    while (pos < len && (((uint8_t)s[pos] & 0xC0u) == 0x80u)) pos++;
    return pos;
}

static void ta_push_vline(iui_ta_rt_t *rt, uint32_t bs, uint32_t be, uint32_t ns, float w) {
    if (rt->line_count >= rt->line_cap) {
        uint32_t ncap = rt->line_cap ? rt->line_cap * 2u : 16u;
        iui_ta_vline_t *nl = (iui_ta_vline_t *)iui_mem_realloc(
            &rt->alloc, rt->lines, (size_t)ncap * sizeof(iui_ta_vline_t));
        if (!nl) return;
        rt->lines    = nl;
        rt->line_cap = ncap;
    }
    iui_ta_vline_t *vl = &rt->lines[rt->line_count++];
    vl->byte_start = bs;
    vl->byte_end   = be;
    vl->next_start = ns;
    vl->width_px   = w;
}

static void ta_build_vlines(iui_ctx_t *ctx, iui_ta_rt_t *rt, const char *s, uint32_t len,
                            float fpx, bool mono, float wrap_w) {
    rt->line_count = 0u;
    if (!s || len == 0u) {
        ta_push_vline(rt, 0u, 0u, 0u, 0.0f);
        return;
    }
    float eff_w = wrap_w > fpx * 2.0f ? wrap_w : 1e6f;
    uint32_t pos = 0u;
    while (pos < len) {
        if (s[pos] == '\n') {
            ta_push_vline(rt, pos, pos, pos + 1u, 0.0f);
            pos++;
            if (pos == len) {
                ta_push_vline(rt, len, len, len, 0.0f);
            }
            continue;
        }
        uint32_t hard_end = pos;
        while (hard_end < len && s[hard_end] != '\n') hard_end++;
        uint32_t next_after_hard = (hard_end < len && s[hard_end] == '\n') ? (hard_end + 1u) : hard_end;

        float full_w = iui_measure_advance_px(ctx, s + pos, hard_end - pos, fpx, mono);
        if (full_w <= eff_w + 0.25f) {
            ta_push_vline(rt, pos, hard_end, next_after_hard, full_w);
            pos = next_after_hard;
            if (pos == len && hard_end < len && s[hard_end] == '\n') {
                ta_push_vline(rt, len, len, len, 0.0f);
            }
            continue;
        }

        /* Soft-wrap within [pos .. hard_end) */
        uint32_t lp = pos;
        while (lp < hard_end) {
            uint32_t cur = lp;
            uint32_t last_fit = lp;
            float last_w = 0.0f;
            while (cur < hard_end) {
                uint32_t sp_end = cur;
                while (sp_end < hard_end && s[sp_end] == ' ') sp_end++;
                uint32_t w_end = sp_end;
                while (w_end < hard_end && s[w_end] != ' ') w_end++;
                if (w_end == cur) break;
                float cand_w = iui_measure_advance_px(ctx, s + lp, w_end - lp, fpx, mono);
                if (last_fit > lp && cand_w > eff_w + 0.25f) {
                    break;
                }
                if (last_fit == lp && cand_w > eff_w + 0.25f) {
                    /* Unbreakable long token wider than wrap_w: break cleanly on UTF-8 codepoint boundary */
                    uint32_t split = (uint32_t)ta_utf8_next(s, hard_end, lp);
                    float sw = iui_measure_advance_px(ctx, s + lp, split - lp, fpx, mono);
                    while (split < w_end) {
                        uint32_t nxt = (uint32_t)ta_utf8_next(s, hard_end, split);
                        float nw = iui_measure_advance_px(ctx, s + lp, nxt - lp, fpx, mono);
                        if (nw > eff_w + 0.25f) break;
                        split = nxt;
                        sw = nw;
                    }
                    last_fit = split;
                    last_w   = sw;
                    cur      = split;
                    break;
                }
                last_fit = w_end;
                last_w   = cand_w;
                cur      = w_end;
            }
            if (last_fit <= lp) {
                last_fit = (uint32_t)ta_utf8_next(s, hard_end, lp);
                last_w   = iui_measure_advance_px(ctx, s + lp, last_fit - lp, fpx, mono);
            }
            uint32_t vis_end = last_fit;
            uint32_t nxt_s   = last_fit;
            if (nxt_s < hard_end) {
                while (nxt_s < hard_end && s[nxt_s] == ' ') nxt_s++;
                if (nxt_s == hard_end) {
                    nxt_s = next_after_hard;
                }
            } else {
                nxt_s = next_after_hard;
            }
            ta_push_vline(rt, lp, vis_end, nxt_s, last_w);
            lp = nxt_s;
            if (lp >= hard_end) break;
        }
        pos = next_after_hard;
        if (pos == len && hard_end < len && s[hard_end] == '\n') {
            ta_push_vline(rt, len, len, len, 0.0f);
        }
    }
    if (rt->line_count == 0u) {
        ta_push_vline(rt, 0u, 0u, 0u, 0.0f);
    }
}

static uint32_t ta_pos_to_vrow(const iui_ta_rt_t *rt, uint32_t byte_pos) {
    if (!rt || rt->line_count == 0u) return 0u;
    for (uint32_t r = 0u; r < rt->line_count; r++) {
        if (r + 1u == rt->line_count) return r;
        if (byte_pos < rt->lines[r].next_start) return r;
        if (byte_pos == rt->lines[r].byte_end &&
            rt->lines[r].next_start > rt->lines[r].byte_end) {
            return r;
        }
    }
    return rt->line_count - 1u;
}

static uint32_t ta_vrow_x_to_pos(iui_ctx_t *ctx, const iui_ta_rt_t *rt, const char *s,
                                 uint32_t vrow, float local_x, float fpx, bool mono) {
    if (!rt || rt->line_count == 0u) return 0u;
    if (vrow >= rt->line_count) vrow = rt->line_count - 1u;
    const iui_ta_vline_t *vl = &rt->lines[vrow];
    if (local_x <= 0.0f || vl->byte_end <= vl->byte_start) return vl->byte_start;
    uint32_t best = vl->byte_start;
    float best_d  = local_x;
    uint32_t p = vl->byte_start;
    while (p < vl->byte_end) {
        p = (uint32_t)ta_utf8_next(s, vl->byte_end, p);
        float w = iui_measure_advance_px(ctx, s + vl->byte_start, p - vl->byte_start, fpx, mono);
        float d = fabsf(w - local_x);
        if (d < best_d) {
            best_d = d;
            best   = p;
        }
        if (w > local_x + fpx) break;
    }
    return best;
}

static void ta_ensure_slots(iui_ctx_t *ctx, iui_ta_rt_t *rt, uint32_t want) {
    if (rt->slot_count >= want) return;
    if (want > rt->slot_cap) {
        uint32_t ncap = rt->slot_cap ? rt->slot_cap * 2u : 8u;
        while (ncap < want) ncap *= 2u;
        iui_ta_slot_t *ns = (iui_ta_slot_t *)iui_mem_realloc(
            &rt->alloc, rt->slots, (size_t)ncap * sizeof(iui_ta_slot_t));
        if (!ns) return;
        rt->slots    = ns;
        rt->slot_cap = ncap;
    }
    bool pushed = false;
    if (!iui_scope_is_null(rt->owner_scope)) {
        iui_scope_push(ctx, rt->owner_scope);
        pushed = true;
    }
    while (rt->slot_count < want) {
        iui_ta_slot_t *sl = &rt->slots[rt->slot_count++];
        sl->sel_node = iui_node_create(ctx, IUI_NODE_BOX);
        iui_node_append(ctx, rt->canvas_box, sl->sel_node);
        {
            iui_layout_in_t sli = iui_layout_in_default();
            sli.display = IUI_DISPLAY_NONE;
            sli.pos     = IUI_POS_ABSOLUTE;
            iui_node_set_layout(ctx, sl->sel_node, &sli);
            iui_style_t sst = iui_style_default();
            sst.bg_kind        = IUI_BG_SOLID;
            sst.bg_tok         = IUI_TOK_SURFACE_TINTED;
            sst.radius         = iui_radii_all(3.0f);
            sst.z_index        = 1;
            sst.pointer_events = IUI_PE_NONE;
            iui_node_set_style(ctx, sl->sel_node, &sst);
        }

        sl->txt_node = iui_node_create(ctx, IUI_NODE_TEXT);
        iui_node_append(ctx, rt->canvas_box, sl->txt_node);
        {
            iui_layout_in_t tli = iui_layout_in_default();
            tli.display = IUI_DISPLAY_NONE;
            tli.pos     = IUI_POS_ABSOLUTE;
            iui_node_set_layout(ctx, sl->txt_node, &tli);
            iui_style_t tst = iui_style_default();
            tst.z_index        = 2;
            tst.pointer_events = IUI_PE_NONE;
            iui_node_set_style(ctx, sl->txt_node, &tst);
        }
        iui_node_set_text_style(ctx, sl->txt_node, rt->monospace ? IUI_TYPE_CODE : IUI_TYPE_BODY,
                                IUI_TOK_FG_PRIMARY, iui_rgba(0, 0, 0, 0), false);
        iui_node_set_text_selectable(ctx, sl->txt_node, false);
        iui_node_set_pointer_events(ctx, sl->txt_node, IUI_PE_NONE);
    }
    if (pushed) iui_scope_pop(ctx);
}

static void ta_sync_border(iui_ctx_t *ctx, iui_ta_rt_t *rt) {
    uint32_t bidx = 0u;
    if (!iui_node_resolve(ctx, rt->box, &bidx)) return;
    bool focused = iui_node_eq(iui_focus_get(ctx), rt->box);
    uint8_t want_bd = (uint8_t)(focused ? IUI_TOK_ACCENT_FG
                              : (rt->hovered ? IUI_TOK_BORDER_STRONG : IUI_TOK_BORDER_SUBTLE));
    float want_bw = focused ? 1.5f : 1.0f;
    if (ctx->nodes.style_hot[bidx].border_tok != want_bd ||
        fabsf(ctx->nodes.style_hot[bidx].border_w - want_bw) > 0.01f) {
        ctx->nodes.style_hot[bidx].border_tok = want_bd;
        ctx->nodes.style_hot[bidx].border_w   = want_bw;
        iui_node_mark_dirty(ctx, rt->box, IUI_DIRTY_PAINT);
    }
}

static float ta_inner_wrap_w(iui_ctx_t *ctx, const iui_ta_rt_t *rt) {
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float pad_x = rem * 0.65f;
    iui_rect_t cr = iui_node_rect(ctx, rt->canvas_box);
    if (cr.w > 24.0f) return cr.w - 4.0f;
    iui_rect_t br = iui_node_rect(ctx, rt->box);
    float gutter = 0.0f;
    uint32_t bidx = 0u;
    if (iui_node_resolve(ctx, rt->box, &bidx)) {
        gutter = ctx->nodes.layout_out[bidx].gutter_r;
    }
    if (br.w > pad_x * 2.0f + gutter + 16.0f) {
        return br.w - pad_x * 2.0f - gutter - 4.0f;
    }
    return rem * 20.0f;
}

static float ta_line_height(const iui_ctx_t *ctx, iui_node_t box, float fpx) {
    return iui_snap_phys_px(ceilf(fpx * 1.38f), iui_node_dpi_scale(ctx, box));
}

static void iui_ta_sync_view(iui_ctx_t *ctx, iui_ta_rt_t *rt) {
    if (!ctx || !rt || !iui_node_is_alive(ctx, rt->box)) return;
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    float rem    = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float fpx    = rt->monospace ? tok->fs_code : tok->fs_body;
    float dpi    = iui_node_dpi_scale(ctx, rt->box);
    float raw_lh = ceilf(fpx * 1.38f);
    float lh_phys = (dpi >= 0.5f) ? roundf(raw_lh * dpi) : raw_lh;
    float line_h = ta_line_height(ctx, rt->box, fpx);
    float pad_y  = ceilf(rem * 0.45f);
    rt->last_dpi = dpi;

    ta_sync_border(ctx, rt);

    iui_str_buf_t txt;
    iui_str_buf_init(&txt, ctx->alloc);
    (void)iui_doc_get_text(ctx, rt->doc, &txt);

    uint32_t pre_cur = 0u;
    const char *pre = iui_doc_preedit(ctx, rt->doc, &pre_cur);
    size_t pre_len  = pre ? strlen(pre) : 0u;
    uint32_t cur    = iui_doc_cursor(ctx, rt->doc);
    uint32_t lo = 0u, hi = 0u;
    iui_doc_get_selection(ctx, rt->doc, &lo, &hi);
    bool focused = iui_node_eq(iui_focus_get(ctx), rt->box);

    /* Build combined visual string (inserting IME preedit inline when active) */
    iui_str_buf_t vis;
    iui_str_buf_init(&vis, ctx->alloc);
    uint32_t eff_cur = cur;
    uint32_t pre_start = 0u;
    if (pre_len > 0u) {
        uint32_t ins = cur <= txt.len ? cur : (uint32_t)txt.len;
        pre_start = ins;
        if (ins > 0u) (void)iui_str_buf_append(&vis, txt.data, ins);
        (void)iui_str_buf_append(&vis, pre, pre_len);
        if (ins < txt.len) (void)iui_str_buf_append(&vis, txt.data + ins, txt.len - ins);
        uint32_t pre_adv = pre_cur <= pre_len ? pre_cur : (uint32_t)pre_len;
        eff_cur = ins + pre_adv;
    } else if (txt.len > 0u) {
        (void)iui_str_buf_append(&vis, txt.data, txt.len);
    }

    float wrap_w = ta_inner_wrap_w(ctx, rt);
    rt->last_wrap_w = wrap_w;
    ta_build_vlines(ctx, rt, iui_str_buf_cstr(&vis), (uint32_t)vis.len, fpx, rt->monospace, wrap_w);

    uint32_t lcnt = rt->line_count > 0u ? rt->line_count : 1u;
    uint32_t vis_rows = lcnt;
    if (vis_rows < rt->min_rows) vis_rows = rt->min_rows;
    if (vis_rows > rt->max_rows) vis_rows = rt->max_rows;

    float min_box_h = (float)rt->min_rows * line_h + pad_y * 2.0f;
    float max_box_h = (float)rt->max_rows * line_h + pad_y * 2.0f;
    float content_h = (float)lcnt * line_h;
    if (content_h < (float)rt->min_rows * line_h) content_h = (float)rt->min_rows * line_h;

    /* Update outer box min_h/max_h (rem/font-zoom responsive) and canvas height */
    uint32_t bidx = 0u;
    if (iui_node_resolve(ctx, rt->box, &bidx)) {
        iui_layout_ext_t *blx = iui_node_layout_ext_ensure(ctx, bidx);
        if (blx) {
            if (fabsf(blx->min_h.val - min_box_h) > 0.5f || blx->min_h.unit != IUI_LEN_PX ||
                fabsf(blx->max_h.val - max_box_h) > 0.5f || blx->max_h.unit != IUI_LEN_PX) {
                blx->min_h = iui_px(min_box_h);
                blx->max_h = iui_px(max_box_h);
                iui_node_mark_dirty(ctx, rt->box, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
            }
        }
    }
    uint32_t cvidx = 0u;
    if (iui_node_resolve(ctx, rt->canvas_box, &cvidx)) {
        iui_layout_hot_t *cvlh = &ctx->nodes.layout_hot[cvidx];
        if (fabsf(cvlh->height_val - content_h) > 0.5f || cvlh->height_u != (uint8_t)IUI_LEN_PX) {
            iui_lh_set_h(cvlh, iui_px(content_h));
            iui_node_mark_dirty(ctx, rt->canvas_box, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
        }
    }

    /* Placeholder visibility */
    bool is_empty = (vis.len == 0u);
    if (is_empty) {
        iui_node_set_display(ctx, rt->ph_node, IUI_DISPLAY_FLEX);
        iui_node_set_text_style(ctx, rt->ph_node, rt->monospace ? IUI_TYPE_CODE : IUI_TYPE_BODY,
                                IUI_TOK_FG_TERTIARY, iui_rgba(0, 0, 0, 0), true);
        iui_node_set_text(ctx, rt->ph_node, rt->placeholder ? rt->placeholder : "");
    } else {
        iui_node_set_display(ctx, rt->ph_node, IUI_DISPLAY_NONE);
    }

    /* Populate visual line slots */
    uint32_t need_slots = is_empty ? 0u : lcnt;
    ta_ensure_slots(ctx, rt, need_slots);
    const char *vstr = iui_str_buf_cstr(&vis);
    for (uint32_t r = 0u; r < rt->slot_count; r++) {
        iui_ta_slot_t *sl = &rt->slots[r];
        if (r >= need_slots) {
            iui_node_set_display(ctx, sl->txt_node, IUI_DISPLAY_NONE);
            iui_node_set_display(ctx, sl->sel_node, IUI_DISPLAY_NONE);
            continue;
        }
        const iui_ta_vline_t *vl = &rt->lines[r];
        float ly = (dpi >= 0.5f) ? (((float)r * lh_phys) / dpi) : ((float)r * line_h);

        uint32_t tidx = 0u;
        if (iui_node_resolve(ctx, sl->txt_node, &tidx)) {
            iui_layout_hot_t *tli = &ctx->nodes.layout_hot[tidx];
            iui_layout_ext_t *tlx = iui_node_layout_ext_ensure(ctx, tidx);
            tli->display = (uint8_t)IUI_DISPLAY_FLEX;
            if (tlx) {
                tlx->inset_x = iui_px(0.0f);
                tlx->inset_y = iui_px(ly);
            }
            iui_lh_set_h(tli, iui_px(line_h));
        }
        uint32_t seg_len = vl->byte_end > vl->byte_start ? (vl->byte_end - vl->byte_start) : 0u;
        iui_node_set_text_style(ctx, sl->txt_node, rt->monospace ? IUI_TYPE_CODE : IUI_TYPE_BODY,
                                IUI_TOK_FG_PRIMARY, iui_rgba(0, 0, 0, 0), false);
        iui_node_set_text_n(ctx, sl->txt_node, vstr + vl->byte_start, seg_len);
        if (pre_len > 0u && pre_start < vl->byte_end && pre_start + pre_len > vl->byte_start) {
            uint32_t ps0 = pre_start > vl->byte_start ? (pre_start - vl->byte_start) : 0u;
            uint32_t ps1 = (pre_start + (uint32_t)pre_len < vl->byte_end)
                         ? (pre_start + (uint32_t)pre_len - vl->byte_start) : seg_len;
            if (ps1 > ps0) {
                iui_text_span_t sp;
                memset(&sp, 0, sizeof(sp));
                sp.start     = ps0;
                sp.len       = ps1 - ps0;
                sp.fg_tok    = IUI_TOK_ACCENT_FG;
                sp.underline = true;
                sp.monospace = rt->monospace;
                iui_node_set_text_spans(ctx, sl->txt_node, &sp, 1u);
            } else {
                iui_node_set_text_spans(ctx, sl->txt_node, NULL, 0u);
            }
        } else {
            iui_node_set_text_spans(ctx, sl->txt_node, NULL, 0u);
        }
        iui_node_mark_dirty(ctx, sl->txt_node, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);

        /* Multi-line selection highlight box for this visual line */
        uint32_t sidx = 0u;
        if (iui_node_resolve(ctx, sl->sel_node, &sidx)) {
            if (focused && pre_len == 0u && hi > lo &&
                hi > vl->byte_start && lo < vl->next_start) {
                uint32_t s0 = lo > vl->byte_start ? lo : vl->byte_start;
                uint32_t s1 = hi < vl->byte_end ? hi : vl->byte_end;
                float x0 = (s0 > vl->byte_start)
                         ? iui_measure_advance_px(ctx, vstr + vl->byte_start, s0 - vl->byte_start, fpx, rt->monospace)
                         : 0.0f;
                float x1 = (s1 > vl->byte_start)
                         ? iui_measure_advance_px(ctx, vstr + vl->byte_start, s1 - vl->byte_start, fpx, rt->monospace)
                         : 0.0f;
                if (hi >= vl->next_start && vl->next_start > vl->byte_end) {
                    x1 += fpx * 0.35f; /* show newline selection pill */
                }
                if (x1 < x0 + 4.0f) x1 = x0 + 4.0f;
                iui_layout_hot_t *sli = &ctx->nodes.layout_hot[sidx];
                iui_layout_ext_t *slx = iui_node_layout_ext_ensure(ctx, sidx);
                sli->display = (uint8_t)IUI_DISPLAY_FLEX;
                if (slx) {
                    slx->inset_x = iui_px(x0);
                    slx->inset_y = iui_px(ly);
                }
                iui_lh_set_w(sli, iui_px(x1 - x0));
                iui_lh_set_h(sli, iui_px(line_h));
                iui_node_mark_dirty(ctx, sl->sel_node, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
            } else {
                iui_node_set_display(ctx, sl->sel_node, IUI_DISPLAY_NONE);
            }
        }
    }

    /* Caret placement + auto-scroll into view */
    uint32_t crow = ta_pos_to_vrow(rt, eff_cur);
    const iui_ta_vline_t *cvl = &rt->lines[crow];
    uint32_t cl_off = (eff_cur > cvl->byte_start)
                    ? ((eff_cur <= cvl->byte_end) ? (eff_cur - cvl->byte_start) : (cvl->byte_end - cvl->byte_start))
                    : 0u;
    float caret_x = (cl_off > 0u)
                  ? iui_measure_advance_px(ctx, vstr + cvl->byte_start, cl_off, fpx, rt->monospace)
                  : 0.0f;
    float caret_y = (dpi >= 0.5f) ? (((float)crow * lh_phys) / dpi) : ((float)crow * line_h);

    iui_rect_t brect = iui_node_rect(ctx, rt->box);
    rt->last_box_h = brect.h;
    float inner_h = (brect.h > pad_y * 2.0f + 4.0f) ? (brect.h - pad_y * 2.0f) : ((float)vis_rows * line_h);
    float sy = rt->scroll_y;
    if (iui_node_resolve(ctx, rt->box, &bidx)) {
        sy = ctx->nodes.layout_out[bidx].scroll_y;
    }
    float max_sy = content_h > inner_h ? (content_h - inner_h) : 0.0f;
    if (focused) {
        if (caret_y < sy) sy = caret_y;
        if (caret_y + line_h > sy + inner_h) sy = caret_y + line_h - inner_h;
    }
    if (sy > max_sy) sy = max_sy;
    if (sy < 0.0f)   sy = 0.0f;
    rt->scroll_y = sy;
    iui_node_set_scroll(ctx, rt->box, 0.0f, sy);

    uint32_t cidx = 0u;
    if (iui_node_resolve(ctx, rt->caret_node, &cidx)) {
        if (focused && !rt->disabled && !rt->read_only) {
            iui_layout_hot_t *cli = &ctx->nodes.layout_hot[cidx];
            iui_layout_ext_t *clx = iui_node_layout_ext_ensure(ctx, cidx);
            cli->display = (uint8_t)IUI_DISPLAY_FLEX;
            if (clx) {
                clx->inset_x = iui_px(caret_x > 0.8f ? (caret_x - 0.8f) : 0.0f);
                clx->inset_y = iui_px(caret_y + 1.0f);
            }
            iui_lh_set_w(cli, iui_px(1.6f));
            iui_lh_set_h(cli, iui_px(fmaxf(10.0f, line_h - 2.0f)));
            iui_node_mark_dirty(ctx, rt->caret_node, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
        } else {
            iui_node_set_display(ctx, rt->caret_node, IUI_DISPLAY_NONE);
        }
    }

    iui_a11y_set_value_str(ctx, rt->box, iui_str_buf_cstr(&txt));
    if (!iui_sig_is_null(rt->value_sig) && !rt->syncing_sig) {
        rt->syncing_sig = true;
        iui_sig_set_str(ctx, rt->value_sig, iui_str_buf_cstr(&txt));
        rt->syncing_sig = false;
    }
    iui_str_buf_free(&vis);
    iui_str_buf_free(&txt);
}

static void iui_ta_doc_effect(iui_ctx_t *ctx, void *ud) {
    iui_ta_rt_t *rt = (iui_ta_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_doc_version_sig(ctx, rt->doc));
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    iui_ta_sync_view(ctx, rt);
}

static void iui_ta_sig_effect(iui_ctx_t *ctx, void *ud) {
    iui_ta_rt_t *rt = (iui_ta_rt_t *)ud;
    if (iui_sig_is_null(rt->value_sig)) return;
    const char *sv = iui_sig_get_str(ctx, rt->value_sig);
    if (rt->syncing_sig || !sv) return;
    iui_str_buf_t cur;
    iui_str_buf_init(&cur, ctx->alloc);
    (void)iui_doc_get_text(ctx, rt->doc, &cur);
    if (strcmp(iui_str_buf_cstr(&cur), sv) != 0) {
        rt->syncing_sig = true;
        iui_doc_set_text(ctx, rt->doc, sv, strlen(sv));
        rt->syncing_sig = false;
    }
    iui_str_buf_free(&cur);
}

static uint32_t iui_ta_hit_pos(iui_ctx_t *ctx, iui_ta_rt_t *rt, float world_x, float world_y) {
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    float rem    = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float fpx    = rt->monospace ? tok->fs_code : tok->fs_body;
    float line_h = ta_line_height(ctx, rt->box, fpx);
    float pad_x  = rem * 0.65f;
    float pad_y  = ceilf(rem * 0.45f);

    iui_rect_t br = iui_node_rect(ctx, rt->box);
    float sy = rt->scroll_y;
    uint32_t bidx = 0u;
    if (iui_node_resolve(ctx, rt->box, &bidx)) {
        sy = ctx->nodes.layout_out[bidx].scroll_y;
    }
    float lx = (world_x - br.x) - pad_x;
    float ly = (world_y - br.y) + sy - pad_y;
    int r_i = (int)floorf(ly / line_h);
    if (r_i < 0) r_i = 0;

    iui_str_buf_t txt;
    iui_str_buf_init(&txt, ctx->alloc);
    (void)iui_doc_get_text(ctx, rt->doc, &txt);
    if (rt->line_count == 0u) {
        ta_build_vlines(ctx, rt, iui_str_buf_cstr(&txt), (uint32_t)txt.len, fpx, rt->monospace, ta_inner_wrap_w(ctx, rt));
    }
    uint32_t vrow = (uint32_t)r_i;
    if (vrow >= rt->line_count) vrow = rt->line_count - 1u;
    uint32_t pos = ta_vrow_x_to_pos(ctx, rt, iui_str_buf_cstr(&txt), vrow, lx, fpx, rt->monospace);
    iui_str_buf_free(&txt);
    return pos;
}

static void iui_ta_on_down(iui_ev_t *ev, void *ud) {
    iui_ta_rt_t *rt = (iui_ta_rt_t *)ud;
    if (rt->disabled || ev->button != 0u) return;
    iui_focus_set(ev->ctx, rt->box);
    iui_pointer_capture(ev->ctx, rt->box);
    rt->has_pref_x = false;
    uint32_t pos = iui_ta_hit_pos(ev->ctx, rt, ev->x, ev->y);
    if (ev->click_count >= 3u)      iui_doc_select_line_at(ev->ctx, rt->doc, pos);
    else if (ev->click_count == 2u) iui_doc_select_word_at(ev->ctx, rt->doc, pos);
    else                            iui_doc_set_cursor(ev->ctx, rt->doc, pos, (ev->mods & IUI_MOD_SHIFT) != 0u);
    ev->stop_propagation = true;
}

static void iui_ta_on_move(iui_ev_t *ev, void *ud) {
    iui_ta_rt_t *rt = (iui_ta_rt_t *)ud;
    if (rt->disabled) return;
    if (iui_node_eq(iui_pointer_captured_node(ev->ctx), rt->box)) {
        uint32_t pos = iui_ta_hit_pos(ev->ctx, rt, ev->x, ev->y);
        iui_doc_set_cursor(ev->ctx, rt->doc, pos, true);
    }
}

static void iui_ta_on_up(iui_ev_t *ev, void *ud) {
    iui_ta_rt_t *rt = (iui_ta_rt_t *)ud;
    if (iui_node_eq(iui_pointer_captured_node(ev->ctx), rt->box)) {
        iui_pointer_release(ev->ctx);
    }
}

static void iui_ta_on_dbl(iui_ev_t *ev, void *ud) {
    iui_ta_rt_t *rt = (iui_ta_rt_t *)ud;
    if (rt->disabled) return;
    uint32_t pos = iui_ta_hit_pos(ev->ctx, rt, ev->x, ev->y);
    iui_doc_select_word_at(ev->ctx, rt->doc, pos);
}

static void iui_ta_on_triple(iui_ev_t *ev, void *ud) {
    iui_ta_rt_t *rt = (iui_ta_rt_t *)ud;
    if (rt->disabled) return;
    uint32_t pos = iui_ta_hit_pos(ev->ctx, rt, ev->x, ev->y);
    iui_doc_select_line_at(ev->ctx, rt->doc, pos);
}

static void iui_ta_move_vert(iui_ctx_t *ctx, iui_ta_rt_t *rt, int delta_rows, bool extend_sel) {
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    float fpx = rt->monospace ? tok->fs_code : tok->fs_body;
    iui_str_buf_t txt;
    iui_str_buf_init(&txt, ctx->alloc);
    (void)iui_doc_get_text(ctx, rt->doc, &txt);
    if (rt->line_count == 0u) {
        ta_build_vlines(ctx, rt, iui_str_buf_cstr(&txt), (uint32_t)txt.len, fpx, rt->monospace, ta_inner_wrap_w(ctx, rt));
    }
    uint32_t cur  = iui_doc_cursor(ctx, rt->doc);
    uint32_t vrow = ta_pos_to_vrow(rt, cur);
    const char *s = iui_str_buf_cstr(&txt);
    if (!rt->has_pref_x) {
        const iui_ta_vline_t *vl = &rt->lines[vrow];
        uint32_t off = (cur > vl->byte_start)
                     ? ((cur <= vl->byte_end) ? (cur - vl->byte_start) : (vl->byte_end - vl->byte_start))
                     : 0u;
        rt->pref_x = (off > 0u) ? iui_measure_advance_px(ctx, s + vl->byte_start, off, fpx, rt->monospace) : 0.0f;
        rt->has_pref_x = true;
    }
    int target = (int)vrow + delta_rows;
    uint32_t new_pos;
    if (target < 0) {
        new_pos = 0u;
    } else if ((uint32_t)target >= rt->line_count) {
        new_pos = (uint32_t)txt.len;
    } else {
        new_pos = ta_vrow_x_to_pos(ctx, rt, s, (uint32_t)target, rt->pref_x, fpx, rt->monospace);
    }
    iui_doc_set_cursor(ctx, rt->doc, new_pos, extend_sel);
    iui_str_buf_free(&txt);
}

static void iui_ta_on_key(iui_ev_t *ev, void *ud) {
    iui_ta_rt_t *rt = (iui_ta_rt_t *)ud;
    if (rt->disabled) return;
    bool shift = (ev->mods & IUI_MOD_SHIFT) != 0u;
    bool ctrl  = (ev->mods & IUI_MOD_CTRL)  != 0u;
    uint32_t k = ev->key;
    uint32_t ch = (k >= IUI_KEY_CHAR) ? (k - IUI_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';

    if (k == IUI_KEY_ESCAPE) {
        iui_doc_clear_preedit(ev->ctx, rt->doc);
        iui_focus_clear(ev->ctx);
        ev->prevent_default = true;
        return;
    }
    if (k == IUI_KEY_ENTER) {
        bool do_submit = rt->submit_on_enter ? (!shift) : ctrl;
        if (do_submit) {
            if (rt->on_submit) rt->on_submit(ev->ctx, rt->doc, rt->ud);
            ev->prevent_default = true;
            return;
        }
        if (!rt->read_only) {
            rt->has_pref_x = false;
            if (iui_doc_insert_at_cursor(ev->ctx, rt->doc, "\n", 1u, ev->time_ms) && rt->on_change) {
                rt->on_change(ev->ctx, rt->doc, rt->ud);
            }
            ev->prevent_default = true;
        }
        return;
    }
    if (ctrl) {
        if (ch == 'a') { rt->has_pref_x = false; iui_doc_select_all(ev->ctx, rt->doc); ev->prevent_default = true; return; }
        if (ch == 'c') { (void)iui_doc_copy(ev->ctx, rt->doc); ev->prevent_default = true; return; }
        if (ch == 'x' && !rt->read_only) {
            rt->has_pref_x = false;
            if (iui_doc_cut(ev->ctx, rt->doc, ev->time_ms) && rt->on_change) rt->on_change(ev->ctx, rt->doc, rt->ud);
            ev->prevent_default = true;
            return;
        }
        if (ch == 'v' && !rt->read_only) {
            rt->has_pref_x = false;
            if (iui_doc_paste(ev->ctx, rt->doc, ev->time_ms) && rt->on_change) rt->on_change(ev->ctx, rt->doc, rt->ud);
            ev->prevent_default = true;
            return;
        }
        if (ch == 'z' && !rt->read_only) {
            rt->has_pref_x = false;
            bool ok = shift ? iui_doc_redo(ev->ctx, rt->doc) : iui_doc_undo(ev->ctx, rt->doc);
            if (ok && rt->on_change) rt->on_change(ev->ctx, rt->doc, rt->ud);
            ev->prevent_default = true;
            return;
        }
        if (ch == 'y' && !rt->read_only) {
            rt->has_pref_x = false;
            if (iui_doc_redo(ev->ctx, rt->doc) && rt->on_change) rt->on_change(ev->ctx, rt->doc, rt->ud);
            ev->prevent_default = true;
            return;
        }
    }

    switch (k) {
        case IUI_KEY_LEFT:
            rt->has_pref_x = false;
            iui_doc_move_left(ev->ctx, rt->doc, ctrl, shift);
            ev->prevent_default = true;
            return;
        case IUI_KEY_RIGHT:
            rt->has_pref_x = false;
            iui_doc_move_right(ev->ctx, rt->doc, ctrl, shift);
            ev->prevent_default = true;
            return;
        case IUI_KEY_UP:
            iui_ta_move_vert(ev->ctx, rt, -1, shift);
            ev->prevent_default = true;
            return;
        case IUI_KEY_DOWN:
            iui_ta_move_vert(ev->ctx, rt, 1, shift);
            ev->prevent_default = true;
            return;
        case IUI_KEY_PAGE_UP:
            iui_ta_move_vert(ev->ctx, rt, -(int)(rt->max_rows > 1u ? (rt->max_rows - 1u) : 1u), shift);
            ev->prevent_default = true;
            return;
        case IUI_KEY_PAGE_DOWN:
            iui_ta_move_vert(ev->ctx, rt, (int)(rt->max_rows > 1u ? (rt->max_rows - 1u) : 1u), shift);
            ev->prevent_default = true;
            return;
        case IUI_KEY_HOME:
            rt->has_pref_x = false;
            if (ctrl || rt->line_count == 0u) {
                iui_doc_move_home(ev->ctx, rt->doc, ctrl, shift);
            } else {
                uint32_t vr = ta_pos_to_vrow(rt, iui_doc_cursor(ev->ctx, rt->doc));
                iui_doc_set_cursor(ev->ctx, rt->doc, rt->lines[vr].byte_start, shift);
            }
            ev->prevent_default = true;
            return;
        case IUI_KEY_END:
            rt->has_pref_x = false;
            if (ctrl || rt->line_count == 0u) {
                iui_doc_move_end(ev->ctx, rt->doc, ctrl, shift);
            } else {
                uint32_t vr = ta_pos_to_vrow(rt, iui_doc_cursor(ev->ctx, rt->doc));
                iui_doc_set_cursor(ev->ctx, rt->doc, rt->lines[vr].byte_end, shift);
            }
            ev->prevent_default = true;
            return;
        case IUI_KEY_BACKSPACE:
            rt->has_pref_x = false;
            if (!rt->read_only && iui_doc_backspace(ev->ctx, rt->doc, ctrl, ev->time_ms) && rt->on_change) {
                rt->on_change(ev->ctx, rt->doc, rt->ud);
            }
            ev->prevent_default = true;
            return;
        case IUI_KEY_DELETE:
            rt->has_pref_x = false;
            if (!rt->read_only && iui_doc_delete_forward(ev->ctx, rt->doc, ctrl, ev->time_ms) && rt->on_change) {
                rt->on_change(ev->ctx, rt->doc, rt->ud);
            }
            ev->prevent_default = true;
            return;
        default:
            /* Leave Tab unhandled so WCAG 2.1.2 keyboard navigation moves cleanly to sibling controls */
            return;
    }
}

static void iui_ta_on_text(iui_ev_t *ev, void *ud) {
    iui_ta_rt_t *rt = (iui_ta_rt_t *)ud;
    if (rt->disabled || rt->read_only || !ev->text[0]) return;
    rt->has_pref_x = false;
    iui_str_buf_t norm;
    iui_str_buf_init(&norm, ev->ctx->alloc);
    for (size_t i = 0u; ev->text[i] != '\0'; i++) {
        if (ev->text[i] == '\r') {
            if (ev->text[i + 1u] != '\n') (void)iui_str_buf_append(&norm, "\n", 1u);
        } else {
            (void)iui_str_buf_append(&norm, &ev->text[i], 1u);
        }
    }
    if (norm.len > 0u) {
        iui_doc_commit_preedit(ev->ctx, rt->doc, iui_str_buf_cstr(&norm), ev->time_ms);
        if (rt->on_change) rt->on_change(ev->ctx, rt->doc, rt->ud);
        ev->prevent_default = true;
    }
    iui_str_buf_free(&norm);
}

static void iui_ta_on_ime(iui_ev_t *ev, void *ud) {
    iui_ta_rt_t *rt = (iui_ta_rt_t *)ud;
    if (rt->disabled || rt->read_only) return;
    iui_doc_set_preedit(ev->ctx, rt->doc, ev->ime_preedit, ev->ime_cursor);
    ev->prevent_default = true;
}

static void iui_ta_on_focus_blur(iui_ev_t *ev, void *ud) {
    iui_ta_rt_t *rt = (iui_ta_rt_t *)ud;
    if (ev->type == IUI_EV_BLUR) iui_doc_clear_preedit(ev->ctx, rt->doc);
    iui_ta_sync_view(ev->ctx, rt);
}

static void iui_ta_on_hover(iui_ev_t *ev, void *ud) {
    iui_ta_rt_t *rt = (iui_ta_rt_t *)ud;
    rt->hovered = (ev->type == IUI_EV_POINTER_ENTER);
    ta_sync_border(ev->ctx, rt);
}

static void iui_ta_on_layout(iui_ctx_t *ctx, iui_node_t node, iui_rect_t rect, void *ud) {
    (void)node;
    iui_ta_rt_t *rt = (iui_ta_rt_t *)ud;
    if (!rt || rt->in_layout_sync) return;
    float nw = ta_inner_wrap_w(ctx, rt);
    float dpi = iui_node_dpi_scale(ctx, rt->box);
    if (fabsf(dpi - rt->last_dpi) > 0.005f ||
        fabsf(nw - rt->last_wrap_w) > 0.5f || fabsf(rect.h - rt->last_box_h) > 0.5f) {
        rt->in_layout_sync = true;
        iui_ta_sync_view(ctx, rt);
        rt->in_layout_sync = false;
    }
}

iui_node_t iui_build_textarea(iui_ctx_t *ctx, const iui_textarea_t *spec) {
    if (!ctx) return IUI_NODE_NULL;
    uint32_t min_rows = (spec && spec->min_rows > 0u) ? spec->min_rows : 3u;
    uint32_t max_rows = (spec && spec->max_rows >= min_rows) ? spec->max_rows
                      : (min_rows > 6u ? min_rows : 6u);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    float rem    = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    bool  mono   = spec ? spec->monospace : false;
    float fpx    = mono ? tok->fs_code : tok->fs_body;
    float line_h = ta_line_height(ctx, IUI_NODE_NULL, fpx);
    float pad_y  = ceilf(rem * 0.45f);

    iui_node_t box = iui_build_box(ctx, &(iui_box_t){
        .layout = {
            .dir           = IUI_DIR_COL,
            .pad           = iui_pad_xy_rem(0.65f, 0.45f),
            .w             = (spec && spec->w.unit != IUI_LEN_AUTO) ? spec->w : iui_pct(100.0f),
            .min_h         = iui_px((float)min_rows * line_h + pad_y * 2.0f),
            .max_h         = iui_px((float)max_rows * line_h + pad_y * 2.0f),
            .scroll_y      = true,
            .clip_overflow = true,
            .auto_gutter   = true,
        },
        .style = {
            .bg_tok     = IUI_TOK_SURFACE_BASE,
            .border_tok = IUI_TOK_BORDER_SUBTLE,
            .border_w   = 1.0f,
            .radius_rem = 0.40f,
            .opacity    = (spec && spec->disabled) ? 0.55f : 1.0f,
        },
        .role       = IUI_A11Y_ROLE_TEXTBOX,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label
                    : ((spec && spec->placeholder) ? spec->placeholder : "Multiline text input"),
    });
    if (iui_node_is_null(box)) return box;

    uint32_t bidx = 0u;
    if (iui_node_resolve(ctx, box, &bidx)) {
        ctx->nodes.style_hot[bidx].cursor = (uint8_t)((spec && spec->disabled)
                                          ? IUI_CURSOR_NOT_ALLOWED : IUI_CURSOR_TEXT);
        ctx->nodes.style_hot[bidx].flags |= IUI_SH_FOCUS_RING;
    }
    iui_a11y_set_states(ctx, box, IUI_A11Y_STATE_FOCUSABLE, !(spec && spec->disabled));
    if (spec && spec->disabled) iui_a11y_set_states(ctx, box, IUI_A11Y_STATE_DISABLED, true);

    /* Allocate runtime state via iui_scope_alloc and register cleanup AFTER so LIFO frees sub-arrays first */
    iui_ta_rt_t *rt = (iui_ta_rt_t *)iui_scope_alloc(ctx, sizeof(iui_ta_rt_t));
    if (!rt) return box;
    rt->alloc           = ctx->alloc;
    rt->ctx             = ctx;
    rt->owner_scope     = iui_scope_current(ctx);
    rt->box             = box;
    rt->value_sig       = spec ? spec->value_sig : IUI_SIG_NULL;
    rt->min_rows        = min_rows;
    rt->max_rows        = max_rows;
    rt->monospace       = mono;
    rt->disabled        = spec ? spec->disabled : false;
    rt->read_only       = spec ? spec->read_only : false;
    rt->submit_on_enter = spec ? spec->submit_on_enter : false;
    rt->on_change       = spec ? spec->on_change : NULL;
    rt->on_submit       = spec ? spec->on_submit : NULL;
    rt->ud              = spec ? spec->ud : NULL;
    if (spec && spec->placeholder) rt->placeholder = iui_strdup_alloc(&ctx->alloc, spec->placeholder);

    if (spec && !iui_doc_is_null(spec->doc)) {
        rt->doc      = spec->doc;
        rt->owns_doc = false;
    } else {
        const char *init = (spec && !iui_sig_is_null(spec->value_sig))
                         ? iui_sig_get_str(ctx, spec->value_sig) : "";
        rt->doc      = iui_doc_create(ctx, init ? init : "");
        rt->owns_doc = true;
    }
    iui_node_set_user_id(ctx, box, (uint64_t)rt->doc.raw);

    iui_builder_push(ctx, box);

    rt->canvas_box = iui_build_box(ctx, &(iui_box_t){
        .layout = { .w = iui_pct(100.0f), .h = iui_px((float)min_rows * line_h), .no_shrink = true },
    });
    iui_node_set_pointer_events(ctx, rt->canvas_box, IUI_PE_NONE);

    iui_builder_push(ctx, rt->canvas_box);

    rt->ph_node = iui_build_text(ctx, rt->placeholder ? rt->placeholder : "", &(iui_text_t){
        .role           = mono ? IUI_TYPE_CODE : IUI_TYPE_BODY,
        .fg_tok         = IUI_TOK_FG_TERTIARY,
        .wrap           = true,
        .non_selectable = true,
    });
    iui_node_set_pointer_events(ctx, rt->ph_node, IUI_PE_NONE);
    {
        iui_layout_in_t pli = *iui_node_get_layout(ctx, rt->ph_node);
        pli.pos     = IUI_POS_ABSOLUTE;
        pli.inset_x = iui_px(0.0f);
        pli.inset_y = iui_px(0.0f);
        pli.width   = iui_pct(100.0f);
        iui_node_set_layout(ctx, rt->ph_node, &pli);
    }

    rt->caret_node = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_append(ctx, rt->canvas_box, rt->caret_node);
    {
        iui_layout_in_t cli = iui_layout_in_default();
        cli.display = IUI_DISPLAY_NONE;
        cli.pos     = IUI_POS_ABSOLUTE;
        iui_node_set_layout(ctx, rt->caret_node, &cli);
        iui_style_t cst = iui_style_default();
        cst.bg_kind        = IUI_BG_SOLID;
        cst.bg_tok         = IUI_TOK_ACCENT_FG;
        cst.radius         = iui_radii_all(0.0f);
        cst.z_index        = 5;
        cst.pointer_events = IUI_PE_NONE;
        iui_node_set_style(ctx, rt->caret_node, &cst);
    }

    iui_builder_pop(ctx); /* canvas_box */
    iui_builder_pop(ctx); /* box */

    iui_on_cleanup(ctx, iui_ta_cleanup, rt);
    iui_effect_create(ctx, iui_ta_doc_effect, rt);
    if (!iui_sig_is_null(rt->value_sig)) {
        iui_effect_create(ctx, iui_ta_sig_effect, rt);
    }

    iui_node_on(ctx, box, IUI_EV_POINTER_DOWN,  false, iui_ta_on_down,       rt);
    iui_node_on(ctx, box, IUI_EV_POINTER_MOVE,  false, iui_ta_on_move,       rt);
    iui_node_on(ctx, box, IUI_EV_POINTER_UP,    false, iui_ta_on_up,         rt);
    iui_node_on(ctx, box, IUI_EV_DBLCLICK,      false, iui_ta_on_dbl,        rt);
    iui_node_on(ctx, box, IUI_EV_TRIPLECLICK,   false, iui_ta_on_triple,     rt);
    iui_node_on(ctx, box, IUI_EV_KEY_DOWN,      false, iui_ta_on_key,        rt);
    iui_node_on(ctx, box, IUI_EV_TEXT_INPUT,    false, iui_ta_on_text,       rt);
    iui_node_on(ctx, box, IUI_EV_IME_PREEDIT,   false, iui_ta_on_ime,        rt);
    iui_node_on(ctx, box, IUI_EV_FOCUS,         false, iui_ta_on_focus_blur, rt);
    iui_node_on(ctx, box, IUI_EV_BLUR,          false, iui_ta_on_focus_blur, rt);
    iui_node_on(ctx, box, IUI_EV_POINTER_ENTER, false, iui_ta_on_hover,      rt);
    iui_node_on(ctx, box, IUI_EV_POINTER_LEAVE, false, iui_ta_on_hover,      rt);
    iui_node_on_layout(ctx, box, iui_ta_on_layout, rt);

    ctx->build_last = box;
    return box;
}
