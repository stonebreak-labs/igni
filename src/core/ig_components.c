#include "ig_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== Shared Helpers ==================== */

static ig_color_tok_t tone_fg_tok(ig_tone_t tone) {
    switch (tone) {
        case IG_TONE_ACCENT:  return IG_TOK_ACCENT_FG;
        case IG_TONE_SUCCESS: return IG_TOK_SUCCESS_FG;
        case IG_TONE_WARNING: return IG_TOK_WARNING_FG;
        case IG_TONE_DANGER:  return IG_TOK_DANGER_FG;
        case IG_TONE_MUTED:   return IG_TOK_FG_SECONDARY;
        case IG_TONE_DEFAULT:
        default:               return IG_TOK_FG_PRIMARY;
    }
}

static ig_rgba_t tone_color_resolved(const ig_tokens_t *tok, ig_tone_t tone) {
    if (!tok) return ig_rgba(0.22f, 0.74f, 0.97f, 1.0f);
    switch (tone) {
        case IG_TONE_SUCCESS: return tok->success_fg;
        case IG_TONE_WARNING: return tok->warning_fg;
        case IG_TONE_DANGER:  return tok->danger_fg;
        case IG_TONE_MUTED:   return tok->fg_secondary;
        case IG_TONE_ACCENT:
        case IG_TONE_DEFAULT:
        default:               return tok->accent;
    }
}

static ig_node_t find_win_root_for_node(const ig_ctx_t *ctx, ig_node_t node) {
    ig_node_t cur = node;
    while (!ig_node_is_null(cur)) {
        ig_node_t p = ig_node_parent(ctx, cur);
        if (ig_node_is_null(p)) return cur;
        cur = p;
    }
    return IG_NODE_NULL;
}

static ig_node_t find_portal_root_for_node(const ig_ctx_t *ctx, ig_node_t node) {
    ig_node_t cur = node;
    uint32_t guard = 0u;
    while (!ig_node_is_null(cur) && guard++ < 256u) {
        if (ig_node_is_portal_root(ctx, cur)) return cur;
        cur = ig_node_parent(ctx, cur);
    }
    return find_win_root_for_node(ctx, node);
}

static ig_node_t resolve_builder_portal_root(const ig_ctx_t *ctx, ig_node_t fallback_wroot) {
    ig_node_t bpar = ig_builder_parent(ctx);
    if (ig_node_is_null(bpar)) return IG_NODE_NULL;
    ig_node_t pr = find_portal_root_for_node(ctx, bpar);
    return ig_node_is_alive(ctx, pr) ? pr : fallback_wroot;
}

static ig_rect_t portal_bounds_for_node(const ig_ctx_t *ctx, ig_win_t win, ig_node_t proot) {
    if (ctx && ig_node_is_alive(ctx, proot)) {
        ig_rect_t pr = ig_node_rect(ctx, proot);
        if (pr.w >= 1.0f && pr.h >= 1.0f) return pr;
    }
    float ww = 800.0f, wh = 600.0f;
    if (ctx && !ig_win_is_null(win)) ig_win_size(ctx, win, &ww, &wh);
    ig_rect_t r = { 0.0f, 0.0f, ww, wh };
    return r;
}

static ig_win_t find_win_handle_for_node(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return IG_WIN_NULL;
    uint32_t widx = ctx->nodes.window_idx[idx];
    if (widx >= ctx->wins.count || !ctx->wins.alive[widx]) return IG_WIN_NULL;
    ig_win_t w = { ig_handle_make(widx, ctx->wins.generation[widx]) };
    return w;
}

static bool node_is_descendant_of(const ig_ctx_t *ctx, ig_node_t node, ig_node_t anc) {
    ig_node_t cur = node;
    while (!ig_node_is_null(cur)) {
        if (ig_node_eq(cur, anc)) return true;
        cur = ig_node_parent(ctx, cur);
    }
    return false;
}

static void ovl_set_open(ig_ctx_t *ctx, ig_overlay_layer_t layer, bool *counted, bool open) {
    if (!ctx || !counted || (uint32_t)layer >= (uint32_t)IG_OVL_COUNT) return;
    if (open && !*counted) {
        ctx->overlay_open[layer]++;
        *counted = true;
    } else if (!open && *counted) {
        if (ctx->overlay_open[layer] > 0u) ctx->overlay_open[layer]--;
        *counted = false;
    }
}

static bool ovl_higher_open(const ig_ctx_t *ctx, ig_overlay_layer_t my_layer) {
    if (!ctx) return false;
    for (uint32_t i = 0u; i < (uint32_t)my_layer; i++) {
        if (ctx->overlay_open[i] > 0u) return true;
    }
    return false;
}

/* ==================== 1. Icon Button ==================== */

ig_node_t ig_build_icon_button_plain_(ig_ctx_t *ctx, const ig_icon_btn_t *spec) {
    ig_btn_t bs;
    memset(&bs, 0, sizeof(bs));
    bs.icon       = spec ? spec->icon : IG_ICON_NONE;
    bs.a11y_label = (spec && spec->a11y_label && spec->a11y_label[0]) ? spec->a11y_label : "Action";
    bs.variant    = spec ? spec->variant : IG_BTN_SURFACE;
    bs.disabled   = spec ? spec->disabled : false;
    bs.on_click   = spec ? spec->on_click : NULL;
    bs.ud         = spec ? spec->ud : NULL;
    bs.show_from_bp  = spec ? spec->show_from_bp : IG_BP_ANY;
    bs.show_until_bp = spec ? spec->show_until_bp : IG_BP_ANY;
    bs.show_on_parent_hover = spec ? spec->show_on_parent_hover : false;
    ig_node_t btn = ig_build_button_plain_(ctx, &bs);
    uint32_t idx = 0u;
    if (ig_node_resolve(ctx, btn, &idx)) {
        ig_lh_set_pad(&ctx->nodes.layout_hot[idx], ig_pad_rem(0.45f));
        ig_layout_ext_t *ilx = ig_node_layout_ext_ensure(ctx, idx);
        if (ilx) {
            ilx->min_w = ig_rem(2.35f);
            ilx->min_h = ig_rem(2.35f);
        }
        if (spec && spec->tooltip && spec->tooltip[0]) {
            ig_a11y_set_description(ctx, btn, spec->tooltip);
            ig_win_t win = find_win_handle_for_node(ctx, btn);
            if (!ig_win_is_null(win)) {
                ig_tooltip_mgr_t *tips = ig_win_tooltips(ctx, win);
                if (tips) ig_tooltip_attach(tips, btn, spec->tooltip);
            }
        }
        ig_node_mark_dirty(ctx, btn, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
    ctx->build_last = btn;
    return btn;
}

ig_node_t ig_build_icon_button(ig_ctx_t *ctx, const ig_icon_btn_t *spec) {
    if (!spec || ig_sig_is_null(spec->icon_sig)) {
        return ig_build_icon_button_plain_(ctx, spec);
    }
    ig_icon_btn_t copy = *spec;
    ig_icon_t ic = (ig_icon_t)ig_sig_get_i32(ctx, spec->icon_sig);
    copy.icon = (ic != IG_ICON_NONE) ? ic : IG_ICON_PLUS;
    ig_node_t btn = ig_build_icon_button_plain_(ctx, &copy);
    ig_bind_icon(ctx, ig_node_first_child(ctx, btn), spec->icon_sig);
    return btn;
}

/* ==================== 2. Semantic Badge ==================== */

typedef struct {
    ig_node_t pill_node;
    ig_node_t text_node;
    ig_sig_t  tone_sig;
} ig_badge_rt_t;

static void ig_badge_sync_tone(ig_ctx_t *ctx, void *ud) {
    ig_badge_rt_t *rt = (ig_badge_rt_t *)ud;
    ig_tone_t tone = (ig_tone_t)ig_sig_get_i32(ctx, rt->tone_sig);
    ig_node_set_bg_tok(ctx, rt->pill_node,
                        (tone == IG_TONE_ACCENT) ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_ELEVATED);
    ig_node_set_fg_tok(ctx, rt->text_node, tone_fg_tok(tone));
}

ig_node_t ig_build_badge(ig_ctx_t *ctx, const ig_badge_t *spec) {
    ig_tone_t tone = spec ? spec->tone : IG_TONE_DEFAULT;
    if (spec && !ig_sig_is_null(spec->tone_sig)) {
        tone = (ig_tone_t)ig_sig_get_i32(ctx, spec->tone_sig);
    }
    ig_sig_t lbl_sig = IG_SIG_NULL;
    if (spec && !ig_sig_is_null(spec->label_sig))      lbl_sig = spec->label_sig;
    else if (spec && !ig_sig_is_null(spec->text_sig))  lbl_sig = spec->text_sig;
    bool dyn_label = !ig_sig_is_null(lbl_sig);
    ig_node_t pill = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .pad = ig_pad_xy_rem(0.26f, 0.12f),
                    .max_w = dyn_label ? ig_pct(100.0f) : ig_auto(), .no_shrink = true,
                    .show_from_bp  = spec ? spec->show_from_bp : IG_BP_ANY,
                    .show_until_bp = spec ? spec->show_until_bp : IG_BP_ANY },
        .style  = { .bg_tok = (tone == IG_TONE_ACCENT) ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_ELEVATED,
                    .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f, .radius_rem = 0.45f, .inner_rim = 0.08f },
    });
    if (ig_node_is_null(pill)) return pill;
    ig_color_tok_t ftok = tone_fg_tok(tone);
    ig_builder_push(ctx, pill);
    ig_node_t btxt = IG_NODE_NULL;
    if (dyn_label) {
        btxt = ig_build_text_bind(ctx, lbl_sig, &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = ftok, .wrap = true, .non_selectable = true
        });
    } else {
        btxt = ig_build_text(ctx, (spec && spec->text) ? spec->text : "", &(ig_text_t){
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
    ig_node_t row = ig_build_row(ctx, &(ig_row_t){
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
        ig_node_t c = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .pad = ig_pad_xy_rem(0.75f, 0.35f), .min_w = ig_rem(2.2f),
                        .max_w = ig_pct(100.0f), .min_h = ig_rem(2.15f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 1.0f, .inner_rim = 0.095f },
            .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = lbl,
        });
        uint32_t cidx = 0u;
        if (ig_node_resolve(ctx, c, &cidx)) ctx->nodes.style_hot[cidx].cursor = (uint8_t)IG_CURSOR_POINTER;
        ig_a11y_set_states(ctx, c, IG_A11Y_STATE_FOCUSABLE, true);
        ig_builder_push(ctx, c);
        ig_node_t t = ig_build_text(ctx, lbl, &(ig_text_t){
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

/* ==================== 4. Spring Checkbox ==================== */

typedef struct {
    ig_alloc_t alloc;
    ig_node_t  root;
    ig_node_t  box;
    ig_node_t  check_icon;
    ig_sig_t   checked;
    bool        disabled;
    bool        initialized;
    bool        last_on;
    void      (*on_change)(ig_ctx_t *ctx, bool checked, void *ud);
    void       *ud;
} ig_cb_rt_t;

static void ig_cb_cleanup(void *ud) {
    ig_cb_rt_t *rt = (ig_cb_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt);
}

static void ig_cb_sync(ig_ctx_t *ctx, void *ud) {
    ig_cb_rt_t *rt = (ig_cb_rt_t *)ud;
    bool on = !ig_sig_is_null(rt->checked) && ig_sig_get_bool(ctx, rt->checked);
    ig_node_set_bg_tok(ctx, rt->box, on ? IG_TOK_ACCENT : IG_TOK_SURFACE_ELEVATED);
    ig_a11y_set_states(ctx, rt->root, IG_A11Y_STATE_CHECKED, on);
    if (!rt->initialized) {
        rt->initialized = true;
        rt->last_on     = on;
        ig_node_set_opacity(ctx, rt->check_icon, on ? 1.0f : 0.0f);
        ig_affine2d_t tf = ig_affine_identity();
        tf.sx = on ? 1.0f : 0.4f;
        tf.sy = on ? 1.0f : 0.4f;
        ig_node_set_transform(ctx, rt->check_icon, tf);
    } else if (on != rt->last_on) {
        rt->last_on = on;
        if (on) {
            ig_node_set_opacity(ctx, rt->check_icon, 1.0f);
            ig_affine2d_t tf = ig_affine_identity();
            tf.sx = 0.4f;
            tf.sy = 0.4f;
            ig_node_set_transform(ctx, rt->check_icon, tf);
            ig_spring_node(ctx, rt->check_icon, IG_ANIM_PROP_SX, 1.0f, ig_spring_snappy());
            ig_spring_node(ctx, rt->check_icon, IG_ANIM_PROP_SY, 1.0f, ig_spring_snappy());
        } else {
            /* Hide ACCENT_ON check ink immediately when box flips to SURFACE_ELEVATED (WCAG 1.4.11) */
            ig_node_set_opacity(ctx, rt->check_icon, 0.0f);
            ig_affine2d_t tf = ig_affine_identity();
            tf.sx = 0.4f;
            tf.sy = 0.4f;
            ig_node_set_transform(ctx, rt->check_icon, tf);
        }
    }
}

static void ig_cb_toggle(ig_ev_t *ev, void *ud) {
    ig_cb_rt_t *rt = (ig_cb_rt_t *)ud;
    if (rt->disabled || ig_sig_is_null(rt->checked)) return;
    ig_node_t root = rt->root;
    ig_sig_t checked = rt->checked;
    void (*on_change)(ig_ctx_t *, bool, void *) = rt->on_change;
    void *cb_ud = rt->ud;
    bool nxt = !ig_sig_get_bool(ev->ctx, checked);
    if (!ig_node_is_alive(ev->ctx, root)) return;
    ig_sig_set_bool(ev->ctx, checked, nxt);
    if (on_change && ig_node_is_alive(ev->ctx, root)) on_change(ev->ctx, nxt, cb_ud);
}

ig_node_t ig_build_checkbox(ig_ctx_t *ctx, const ig_checkbox_t *spec) {
    const char *lbl = (spec && spec->label) ? spec->label : "Checkbox";
    ig_node_t row = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.6f),
                    .pad = ig_pad_xy_rem(0.35f, 0.25f), .min_w = ig_rem(2.35f), .min_h = ig_rem(2.25f) },
        .style  = { .opacity = (spec && spec->disabled) ? 0.55f : 1.0f },
        .role   = IG_A11Y_ROLE_CHECKBOX, .a11y_label = lbl,
    });
    if (ig_node_is_null(row)) return row;
    uint32_t ridx = 0u;
    if (ig_node_resolve(ctx, row, &ridx)) {
        ctx->nodes.style_hot[ridx].cursor = (uint8_t)((spec && spec->disabled) ? IG_CURSOR_NOT_ALLOWED : IG_CURSOR_POINTER);
    }
    ig_a11y_set_states(ctx, row, IG_A11Y_STATE_FOCUSABLE, !(spec && spec->disabled));
    if (spec && spec->disabled) ig_a11y_set_states(ctx, row, IG_A11Y_STATE_DISABLED, true);

    ig_builder_push(ctx, row);
    ig_node_t box = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_rem(1.35f), .h = ig_rem(1.35f), .align_x = IG_CENTER, .align_y = IG_CENTER },
        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_BORDER_STRONG,
                    .border_w = 1.5f, .radius_rem = 0.3f },
    });
    uint32_t bidx_cb = 0u;
    if (ig_node_resolve(ctx, box, &bidx_cb)) ctx->nodes.layout_hot[bidx_cb].flex_shrink = 0.0f;
    ig_builder_push(ctx, box);
    ig_node_t ic = ig_build_icon(ctx, IG_ICON_CHECK, &(ig_icon_spec_t){ .size_rem = 0.9f, .fg_tok = IG_TOK_ACCENT_ON });
    ig_builder_pop(ctx);

    ig_builder_push(ctx, ig_build_col(ctx, &(ig_col_t){ .gap = ig_rem(0.1f) }));
    ig_build_text(ctx, lbl, &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
    if (spec && spec->sublabel && spec->sublabel[0]) {
        ig_build_text(ctx, spec->sublabel, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
    }
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    ig_cb_rt_t *rt = (ig_cb_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_cb_rt_t));
    if (rt) {
        rt->alloc      = ctx->alloc;
        rt->root       = row;
        rt->box        = box;
        rt->check_icon = ic;
        rt->checked    = spec ? spec->checked : IG_SIG_NULL;
        rt->disabled   = spec ? spec->disabled : false;
        rt->on_change  = spec ? spec->on_change : NULL;
        rt->ud         = spec ? spec->ud : NULL;
        ig_on_cleanup(ctx, ig_cb_cleanup, rt);
        ig_effect_create(ctx, ig_cb_sync, rt);
        ig_node_on(ctx, row, IG_EV_CLICK, false, ig_cb_toggle, rt);
    }
    ctx->build_last = row;
    return row;
}

/* ==================== 5. Spring Toggle Switch ==================== */

typedef struct {
    ig_alloc_t alloc;
    ig_node_t  root;
    ig_node_t  track;
    ig_node_t  thumb;
    ig_sig_t   checked;
    bool        disabled;
    bool        initialized;
    bool        last_on;
    void      (*on_change)(ig_ctx_t *ctx, bool checked, void *ud);
    void       *ud;
} ig_sw_rt_t;

static void ig_sw_cleanup(void *ud) {
    ig_sw_rt_t *rt = (ig_sw_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt);
}

static void ig_sw_sync(ig_ctx_t *ctx, void *ud) {
    ig_sw_rt_t *rt = (ig_sw_rt_t *)ud;
    bool on = !ig_sig_is_null(rt->checked) && ig_sig_get_bool(ctx, rt->checked);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (on) {
        ig_node_set_bg_tok(ctx, rt->track, IG_TOK_ACCENT);
        ig_node_set_bg_tok(ctx, rt->thumb, IG_TOK_ACCENT_ON);
    } else {
        /* Calibrated OFF track: visible cool slate (>= 3.1:1 in Light) + crisp pure-white tactile thumb */
        ig_rgba_t off_track = (tok && !tok->is_dark)
                             ? ig_rgba_hex("#7f8c9e", 1.0f)
                             : ig_rgba_hex("#2e3645", 1.0f);
        ig_rgba_t off_thumb = ig_rgba(0.988f, 0.992f, 1.0f, 1.0f);
        ig_node_set_bg_color(ctx, rt->track, off_track);
        ig_node_set_bg_color(ctx, rt->thumb, off_thumb);
    }
    ig_a11y_set_states(ctx, rt->root, IG_A11Y_STATE_CHECKED, on);
    float slide_px = on ? (ctx->tokens.rem_px * 1.15f) : 0.0f;
    if (!rt->initialized) {
        rt->initialized = true;
        rt->last_on     = on;
        ig_affine2d_t tf = ig_affine_identity();
        tf.tx = slide_px;
        ig_node_set_transform(ctx, rt->thumb, tf);
    } else if (on != rt->last_on) {
        rt->last_on = on;
        /* Paint-only GPU spring translation: 0 layout passes! */
        ig_spring_node(ctx, rt->thumb, IG_ANIM_PROP_TX, slide_px, ig_spring_snappy());
    } else {
        ig_affine2d_t tf = ig_affine_identity();
        tf.tx = slide_px;
        ig_node_set_transform(ctx, rt->thumb, tf);
    }
}

static void ig_sw_toggle(ig_ev_t *ev, void *ud) {
    ig_sw_rt_t *rt = (ig_sw_rt_t *)ud;
    if (rt->disabled || ig_sig_is_null(rt->checked)) return;
    ig_node_t root = rt->root;
    ig_sig_t checked = rt->checked;
    void (*on_change)(ig_ctx_t *, bool, void *) = rt->on_change;
    void *cb_ud = rt->ud;
    bool nxt = !ig_sig_get_bool(ev->ctx, checked);
    if (!ig_node_is_alive(ev->ctx, root)) return;
    ig_sig_set_bool(ev->ctx, checked, nxt);
    if (on_change && ig_node_is_alive(ev->ctx, root)) on_change(ev->ctx, nxt, cb_ud);
}

ig_node_t ig_build_switch(ig_ctx_t *ctx, const ig_switch_t *spec) {
    const char *lbl = (spec && spec->label) ? spec->label : "Switch";
    ig_node_t row = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                    .gap = ig_rem(0.75f), .pad = ig_pad_xy_rem(0.35f, 0.3f),
                    .w = ig_pct(100.0f), .min_h = ig_rem(2.35f) },
        .style  = { .opacity = (spec && spec->disabled) ? 0.55f : 1.0f },
        .role   = IG_A11Y_ROLE_SWITCH, .a11y_label = lbl,
    });
    if (ig_node_is_null(row)) return row;
    uint32_t ridx = 0u;
    if (ig_node_resolve(ctx, row, &ridx)) {
        ctx->nodes.style_hot[ridx].cursor = (uint8_t)((spec && spec->disabled) ? IG_CURSOR_NOT_ALLOWED : IG_CURSOR_POINTER);
    }
    ig_a11y_set_states(ctx, row, IG_A11Y_STATE_FOCUSABLE, !(spec && spec->disabled));
    if (spec && spec->disabled) ig_a11y_set_states(ctx, row, IG_A11Y_STATE_DISABLED, true);

    ig_builder_push(ctx, row);
    ig_node_t lcol = ig_build_col(ctx, &(ig_col_t){ .gap = ig_rem(0.1f) });
    uint32_t lcidx = 0u;
    if (ig_node_resolve(ctx, lcol, &lcidx)) ctx->nodes.layout_hot[lcidx].flex_grow = 1.0f;
    ig_builder_push(ctx, lcol);
    ig_build_text(ctx, lbl, &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
    if (spec && spec->sublabel && spec->sublabel[0]) {
        ig_build_text(ctx, spec->sublabel, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
    }
    ig_builder_pop(ctx);

    ig_node_t track = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .pad = ig_pad_rem(0.2f),
                    .w = ig_rem(2.75f), .h = ig_rem(1.55f) },
        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.8f, .inner_rim = 0.07f },
    });
    uint32_t tidx_sw = 0u;
    if (ig_node_resolve(ctx, track, &tidx_sw)) ctx->nodes.layout_hot[tidx_sw].flex_shrink = 0.0f;
    ig_builder_push(ctx, track);
    ig_node_t thumb = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_rem(1.15f), .h = ig_rem(1.15f) },
        .style  = { .bg_tok = IG_TOK_FG_PRIMARY, .radius_rem = 0.6f, .elev = IG_ELEV_1,
                    .inner_rim = 0.08f, .tactile_sheen = true },
    });
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    ig_sw_rt_t *rt = (ig_sw_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_sw_rt_t));
    if (rt) {
        rt->alloc     = ctx->alloc;
        rt->root      = row;
        rt->track     = track;
        rt->thumb     = thumb;
        rt->checked   = spec ? spec->checked : IG_SIG_NULL;
        rt->disabled  = spec ? spec->disabled : false;
        rt->on_change = spec ? spec->on_change : NULL;
        rt->ud        = spec ? spec->ud : NULL;
        ig_on_cleanup(ctx, ig_sw_cleanup, rt);
        ig_effect_create(ctx, ig_sw_sync, rt);
        ig_node_on(ctx, row, IG_EV_CLICK, false, ig_sw_toggle, rt);
    }
    ctx->build_last = row;
    return row;
}

/* ==================== 6. Radio Group ==================== */

typedef struct {
    ig_alloc_t alloc;
    ig_sig_t   selected;
    int32_t     local_selected;
    ig_node_t *rows;
    ig_node_t *dots;
    uint32_t    count;
    void      (*on_change)(ig_ctx_t *ctx, int32_t idx, void *ud);
    void       *ud;
} ig_radio_rt_t;

typedef struct {
    ig_alloc_t     alloc;
    ig_radio_rt_t *rt;
    int32_t         idx;
} ig_radio_item_ud_t;

static void ig_radio_cleanup(void *ud) {
    ig_radio_rt_t *rt = (ig_radio_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->rows);
    ig_mem_free(&a, rt->dots);
    ig_mem_free(&a, rt);
}

static void ig_radio_item_free(void *ud) {
    ig_radio_item_ud_t *it = (ig_radio_item_ud_t *)ud;
    if (!it) return;
    ig_alloc_t a = it->alloc;
    ig_mem_free(&a, it);
}

static void ig_radio_sync(ig_ctx_t *ctx, void *ud) {
    ig_radio_rt_t *rt = (ig_radio_rt_t *)ud;
    int32_t sel = ig_sig_is_null(rt->selected) ? rt->local_selected : ig_sig_get_i32(ctx, rt->selected);
    int32_t tab_stop = (sel >= 0 && (uint32_t)sel < rt->count) ? sel : 0;
    for (uint32_t i = 0u; i < rt->count; i++) {
        bool on      = ((int32_t)i == sel);
        bool is_stop = ((int32_t)i == tab_stop);
        ig_a11y_set_states(ctx, rt->rows[i], IG_A11Y_STATE_CHECKED, on);
        ig_a11y_set_states(ctx, rt->rows[i], IG_A11Y_STATE_ROVING_SKIP, !is_stop);
        ig_node_set_opacity(ctx, rt->dots[i], on ? 1.0f : 0.0f);
    }
}

static void ig_radio_pick(ig_ctx_t *ctx, ig_radio_rt_t *rt, int32_t idx, bool move_focus) {
    if (idx < 0 || (uint32_t)idx >= rt->count) return;
    void (*on_change)(ig_ctx_t *, int32_t, void *) = rt->on_change;
    void *cb_ud = rt->ud;
    ig_node_t target_row = rt->rows[idx];
    rt->local_selected = idx;
    if (!ig_sig_is_null(rt->selected)) ig_sig_set_i32(ctx, rt->selected, idx);
    else ig_radio_sync(ctx, rt);
    if (move_focus && ig_node_is_alive(ctx, target_row)) {
        ig_focus_set(ctx, target_row);
    }
    if (on_change && ig_node_is_alive(ctx, target_row)) on_change(ctx, idx, cb_ud);
}

static void ig_radio_on_click(ig_ev_t *ev, void *ud) {
    ig_radio_item_ud_t *it = (ig_radio_item_ud_t *)ud;
    ig_radio_pick(ev->ctx, it->rt, it->idx, false);
}

static void ig_radio_on_key(ig_ev_t *ev, void *ud) {
    ig_radio_item_ud_t *it = (ig_radio_item_ud_t *)ud;
    if (it->rt->count == 0u) return;
    int32_t nxt = it->idx;
    if (ev->key == IG_KEY_DOWN || ev->key == IG_KEY_RIGHT) nxt = (it->idx + 1) % (int32_t)it->rt->count;
    else if (ev->key == IG_KEY_UP || ev->key == IG_KEY_LEFT) nxt = (it->idx - 1 + (int32_t)it->rt->count) % (int32_t)it->rt->count;
    else if (ev->key == IG_KEY_HOME) nxt = 0;
    else if (ev->key == IG_KEY_END)  nxt = (int32_t)it->rt->count - 1;
    else return;
    ev->prevent_default = true;
    ig_radio_pick(ev->ctx, it->rt, nxt, true);
}

ig_node_t ig_build_radio_group(ig_ctx_t *ctx, const ig_radio_group_t *spec) {
    ig_node_t grp = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = (spec && spec->horizontal) ? IG_DIR_ROW : IG_DIR_COL,
                    .wrap = (spec && spec->horizontal), .gap = ig_rem(0.45f), .w = ig_pct(100.0f) },
        .role   = IG_A11Y_ROLE_GROUP,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label : "Radio group",
    });
    if (!spec || spec->count == 0u || ig_node_is_null(grp)) return grp;

    ig_radio_rt_t *rt = (ig_radio_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_radio_rt_t));
    if (!rt) return grp;
    rt->alloc     = ctx->alloc;
    rt->selected  = spec->selected;
    rt->count     = spec->count;
    rt->on_change = spec->on_change;
    rt->ud        = spec->ud;
    rt->rows      = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->count, sizeof(ig_node_t));
    rt->dots      = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->count, sizeof(ig_node_t));

    ig_builder_push(ctx, grp);
    for (uint32_t i = 0u; i < spec->count; i++) {
        const char *lbl = spec->options[i] ? spec->options[i] : "Option";
        ig_node_t r = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.5f),
                        .pad = ig_pad_xy_rem(0.4f, 0.25f), .min_w = ig_rem(2.35f), .min_h = ig_rem(2.2f) },
            .role   = IG_A11Y_ROLE_RADIO, .a11y_label = lbl,
        });
        uint32_t ridx = 0u;
        if (ig_node_resolve(ctx, r, &ridx)) ctx->nodes.style_hot[ridx].cursor = (uint8_t)IG_CURSOR_POINTER;
        ig_a11y_set_states(ctx, r, IG_A11Y_STATE_FOCUSABLE, true);
        ig_builder_push(ctx, r);
        ig_node_t ring = ig_build_box(ctx, &(ig_box_t){
            .layout = { .w = ig_rem(1.25f), .h = ig_rem(1.25f), .align_x = IG_CENTER, .align_y = IG_CENTER },
            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_BORDER_STRONG,
                        .border_w = 1.5f, .radius_rem = 0.65f },
        });
        ig_builder_push(ctx, ring);
        ig_node_t dot = ig_build_box(ctx, &(ig_box_t){
            .layout = { .w = ig_rem(0.62f), .h = ig_rem(0.62f) },
            .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.35f },
        });
        ig_builder_pop(ctx);
        ig_build_text(ctx, lbl, &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY });
        ig_builder_pop(ctx);

        rt->rows[i] = r;
        rt->dots[i] = dot;
        ig_radio_item_ud_t *it = (ig_radio_item_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_radio_item_ud_t));
        if (it) {
            it->alloc = ctx->alloc;
            it->rt    = rt;
            it->idx   = (int32_t)i;
            ig_on_cleanup(ctx, ig_radio_item_free, it);
            ig_node_on(ctx, r, IG_EV_CLICK,    false, ig_radio_on_click, it);
            ig_node_on(ctx, r, IG_EV_KEY_DOWN, false, ig_radio_on_key,   it);
        }
    }
    ig_builder_pop(ctx);

    ig_on_cleanup(ctx, ig_radio_cleanup, rt);
    ig_effect_create(ctx, ig_radio_sync, rt);
    ctx->build_last = grp;
    return grp;
}

/* ==================== 7. Vertical Slider ==================== */

typedef struct {
    ig_alloc_t alloc;
    ig_node_t  track;
    ig_node_t  fill;
    ig_node_t  thumb;
    ig_node_t  val_txt;
    ig_sig_t   val_sig;
    float       min_v;
    float       max_v;
    float       step;
    float       norm;
    float       last_v;
    bool        has_last;
    bool        hovered;
    bool        dragging;
} ig_sv_rt_t;

static void ig_sv_free(void *ud) {
    ig_sv_rt_t *s = (ig_sv_rt_t *)ud;
    if (!s) return;
    ig_alloc_t a = s->alloc;
    ig_mem_free(&a, s);
}

static void ig_sv_sync_thumb(ig_ctx_t *ctx, ig_sv_rt_t *s) {
    uint32_t tidx = 0u;
    if (!ctx || !s || !ig_node_resolve(ctx, s->thumb, &tidx)) return;
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!tok) return;
    ig_style_t st = *ig_node_get_style(ctx, s->thumb);
    st.bg_kind         = IG_BG_SOLID;
    st.bg_tok          = IG_TOK_NONE;
    st.border_tok      = IG_TOK_NONE;
    st.use_paint_slide = true;
    st.paint_slide_x   = 0.0f;
    st.paint_slide_y   = s->norm;
    st.inner_rim       = 0.24f;
    st.tactile_sheen   = true;
    if (s->dragging) {
        st.bg_color      = tok->accent_fg;
        st.border_color  = tok->is_dark ? ig_rgba_a(tok->fg_primary, 0.70f) : ig_rgba_a(tok->surface_card, 0.90f);
        st.border_w      = 1.5f;
        st.elev          = IG_ELEV_2;
        st.transform     = ig_affine_identity();
        st.transform.sx  = 1.14f;
        st.transform.sy  = 1.14f;
        st.has_transform = true;
    } else if (s->hovered) {
        st.bg_color      = tok->accent_fg;
        st.border_color  = tok->is_dark ? ig_rgba_a(tok->fg_primary, 0.45f) : ig_rgba_a(tok->surface_card, 0.85f);
        st.border_w      = 1.0f;
        st.elev          = IG_ELEV_2;
        st.transform     = ig_affine_identity();
        st.transform.sx  = 1.08f;
        st.transform.sy  = 1.08f;
        st.has_transform = true;
    } else {
        st.bg_color      = tok->accent;
        st.border_w      = 0.0f;
        st.elev          = IG_ELEV_1;
        st.transform     = ig_affine_identity();
        st.has_transform = false;
    }
    ig_node_set_style(ctx, s->thumb, &st);
}

static void ig_sv_sync(ig_ctx_t *ctx, void *ud) {
    ig_sv_rt_t *s = (ig_sv_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    float v = ig_sig_get_f32(ctx, s->val_sig);
    if (!s->has_last || fabsf(v - s->last_v) > 1e-6f) {
        s->has_last = true;
        s->last_v   = v;
        float norm = (s->max_v > s->min_v) ? ig_clampf((v - s->min_v) / (s->max_v - s->min_v), 0.0f, 1.0f) : 0.0f;
        s->norm = norm;
        /* Pure paint-only vertical fill modulation: 0 layout passes, 100% resize-proof! */
        uint32_t fidx = 0u;
        if (ig_node_resolve(ctx, s->fill, &fidx)) {
            ig_style_t fst = *ig_node_get_style(ctx, s->fill);
            fst.use_paint_frac    = true;
            fst.paint_from_bottom = true;
            fst.paint_w_frac      = 1.0f;
            fst.paint_h_frac      = norm;
            ig_node_set_style(ctx, s->fill, &fst);
        }
        if (ig_node_is_alive(ctx, s->val_txt)) {
            char buf[32];
            if (fabsf(s->min_v) < 1e-4f && fabsf(s->max_v - 1.0f) < 1e-4f) {
                snprintf(buf, sizeof(buf), "%d%%", (int)floorf(v * 100.0f + 0.5f));
            } else {
                snprintf(buf, sizeof(buf), "%.0f", (double)v);
            }
            ig_node_set_text_paint_only(ctx, s->val_txt, buf);
        }
        ig_a11y_set_value_range(ctx, s->track, v, s->min_v, s->max_v);
    }
    ig_sv_sync_thumb(ctx, s);
}

static void ig_sv_apply_y(ig_ev_t *ev, ig_sv_rt_t *s) {
    ig_rect_t r = ig_node_rect(ev->ctx, s->track);
    if (r.h <= 1.0f) return;
    float thumb_r = 0.48f * ev->ctx->tokens.rem_px;
    float usable  = r.h - 2.0f * thumb_r;
    float norm;
    if (usable > 4.0f) {
        norm = ig_clampf(1.0f - (ev->y - (r.y + thumb_r)) / usable, 0.0f, 1.0f);
    } else {
        norm = ig_clampf(1.0f - (ev->y - r.y) / r.h, 0.0f, 1.0f);
    }
    ig_sig_set_f32(ev->ctx, s->val_sig, s->min_v + norm * (s->max_v - s->min_v));
}

static void ig_sv_enter(ig_ev_t *ev, void *ud) {
    ig_sv_rt_t *s = (ig_sv_rt_t *)ud;
    s->hovered = true;
    ig_sv_sync_thumb(ev->ctx, s);
}

static void ig_sv_leave(ig_ev_t *ev, void *ud) {
    ig_sv_rt_t *s = (ig_sv_rt_t *)ud;
    s->hovered = false;
    ig_sv_sync_thumb(ev->ctx, s);
}

static void ig_sv_down(ig_ev_t *ev, void *ud) {
    ig_sv_rt_t *s = (ig_sv_rt_t *)ud;
    s->dragging = true;
    ig_pointer_capture(ev->ctx, s->track);
    ig_sv_sync_thumb(ev->ctx, s);
    ig_sv_apply_y(ev, s);
}

static void ig_sv_move(ig_ev_t *ev, void *ud) {
    ig_sv_rt_t *s = (ig_sv_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), s->track)) ig_sv_apply_y(ev, s);
}

static void ig_sv_up(ig_ev_t *ev, void *ud) {
    ig_sv_rt_t *s = (ig_sv_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), s->track)) ig_pointer_release(ev->ctx);
    if (s->dragging) {
        s->dragging = false;
        ig_sv_sync_thumb(ev->ctx, s);
    }
}

static void ig_sv_key(ig_ev_t *ev, void *ud) {
    ig_sv_rt_t *s = (ig_sv_rt_t *)ud;
    float cur = ig_sig_get_f32(ev->ctx, s->val_sig);
    float nxt = cur;
    if (ev->key == IG_KEY_UP || ev->key == IG_KEY_RIGHT)        nxt = cur + s->step;
    else if (ev->key == IG_KEY_DOWN || ev->key == IG_KEY_LEFT)  nxt = cur - s->step;
    else if (ev->key == IG_KEY_HOME)                             nxt = s->min_v;
    else if (ev->key == IG_KEY_END)                              nxt = s->max_v;
    else return;
    ig_sig_set_f32(ev->ctx, s->val_sig, ig_clampf(nxt, s->min_v, s->max_v));
    ev->prevent_default = true;
}

ig_node_t ig_build_slider_v(ig_ctx_t *ctx, const ig_slider_v_t *spec) {
    ig_node_t col = ig_build_col(ctx, &(ig_col_t){ .gap = ig_rem(0.30f), .align_x = IG_CENTER });
    if (ig_node_is_null(col)) return col;
    ig_builder_push(ctx, col);
    ig_node_t val_txt = ig_build_text(ctx, "", &(ig_text_t){
        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true, .fixed_box = true,
    });
    {
        uint32_t vidx = 0u;
        if (ig_node_resolve(ctx, val_txt, &vidx)) {
            ig_layout_ext_t *vlx = ig_node_layout_ext_ensure(ctx, vidx);
            if (vlx) vlx->min_w = ig_rem(3.0f);
        }
    }
    ig_node_t track = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .w = ig_rem(2.15f), .min_w = ig_rem(2.15f),
                    .h = (spec && spec->h.unit != IG_LEN_AUTO) ? spec->h : ig_rem(8.0f),
                    .min_h = ig_rem(4.0f) },
        .style  = { .bg_tok = IG_TOK_NONE, .radius_rem = 0.50f },
        .role   = IG_A11Y_ROLE_SLIDER,
        .a11y_label = (spec && spec->label) ? spec->label : "Vertical slider",
    });
    uint32_t tidx = 0u;
    if (ig_node_resolve(ctx, track, &tidx)) ctx->nodes.style_hot[tidx].cursor = (uint8_t)IG_CURSOR_POINTER;
    ig_a11y_set_states(ctx, track, IG_A11Y_STATE_FOCUSABLE, true);
    ig_builder_push(ctx, track);

    /* Substantial vertical pill rail + solid cyan fill modulated paint-only via use_paint_frac (0 layout!) */
    ig_node_t rail = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .align_y = IG_END, .w = ig_rem(0.38f), .h = ig_pct(100.0f),
                    .clip_overflow = true },
        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.25f },
    });
    ig_node_set_pointer_events(ctx, rail, IG_PE_NONE);
    ig_builder_push(ctx, rail);
    ig_node_t fill = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_pct(100.0f), .h = ig_pct(100.0f) },
        .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.25f },
    });
    ig_node_set_pointer_events(ctx, fill, IG_PE_NONE);
    ig_builder_pop(ctx);

    /* Out-of-flow vertical lane: thumb anchored at bottom, slid upward paint-only via paint_slide_y */
    ig_node_t lane = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER, .align_y = IG_END,
                    .w = ig_pct(100.0f), .h = ig_pct(100.0f) },
        .style  = { .z_index = 2 },
    });
    {
        uint32_t lidx = 0u;
        if (ig_node_resolve(ctx, lane, &lidx)) {
            ctx->nodes.layout_hot[lidx].pos = (uint8_t)IG_POS_ABSOLUTE;
            ig_layout_ext_t *llx = ig_node_layout_ext_ensure(ctx, lidx);
            if (llx) {
                llx->inset_x = ig_px(0.0f);
                llx->inset_y = ig_px(0.0f);
            }
        }
    }
    ig_node_set_pointer_events(ctx, lane, IG_PE_NONE);
    ig_builder_push(ctx, lane);
    ig_node_t thumb = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_rem(0.96f), .h = ig_rem(0.96f), .no_shrink = true },
        .style  = { .bg_tok = IG_TOK_ACCENT, .border_tok = IG_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.50f, .elev = IG_ELEV_1,
                    .inner_rim = 0.24f, .tactile_sheen = true },
    });
    ig_node_set_pointer_events(ctx, thumb, IG_PE_NONE);
    ig_builder_pop(ctx);

    ig_builder_pop(ctx);
    if (spec && spec->label) {
        ig_build_text(ctx, spec->label, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY });
    }
    ig_builder_pop(ctx);

    if (spec && !ig_sig_is_null(spec->value)) {
        ig_sv_rt_t *rt = (ig_sv_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_sv_rt_t));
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
            ig_on_cleanup(ctx, ig_sv_free, rt);
            ig_effect_create(ctx, ig_sv_sync, rt);
            ig_node_on(ctx, track, IG_EV_POINTER_ENTER, false, ig_sv_enter, rt);
            ig_node_on(ctx, track, IG_EV_POINTER_LEAVE, false, ig_sv_leave, rt);
            ig_node_on(ctx, track, IG_EV_POINTER_DOWN,  false, ig_sv_down,  rt);
            ig_node_on(ctx, track, IG_EV_POINTER_MOVE,  false, ig_sv_move,  rt);
            ig_node_on(ctx, track, IG_EV_POINTER_UP,    false, ig_sv_up,    rt);
            ig_node_on(ctx, track, IG_EV_KEY_DOWN,      false, ig_sv_key,   rt);
        }
    }
    ctx->build_last = track;
    return track;
}

/* ==================== 8. Tabs & 9. Segmented Control ==================== */

typedef struct {
    ig_alloc_t alloc;
    ig_sig_t   active;
    int32_t     local_active;
    int32_t     prev_active;
    int32_t     last_theme_ver;
    ig_node_t *btns;
    ig_node_t *lbls;
    ig_node_t *bars;
    uint32_t    count;
    bool        segmented;
    bool        has_synced;
    void      (*on_change)(ig_ctx_t *ctx, int32_t index, void *ud);
    void       *ud;
} ig_tabs_rt_t;

typedef struct {
    ig_alloc_t    alloc;
    ig_tabs_rt_t *rt;
    int32_t        idx;
} ig_tab_item_ud_t;

static void ig_tabs_cleanup(void *ud) {
    ig_tabs_rt_t *rt = (ig_tabs_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->btns);
    ig_mem_free(&a, rt->lbls);
    ig_mem_free(&a, rt->bars);
    ig_mem_free(&a, rt);
}

static void ig_tab_item_free(void *ud) {
    ig_tab_item_ud_t *it = (ig_tab_item_ud_t *)ud;
    if (!it) return;
    ig_alloc_t a = it->alloc;
    ig_mem_free(&a, it);
}

static void ig_tabs_sync(ig_ctx_t *ctx, void *ud) {
    ig_tabs_rt_t *rt = (ig_tabs_rt_t *)ud;
    int32_t tver = ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool theme_changed = rt->has_synced && (tver != rt->last_theme_ver);
    rt->last_theme_ver = tver;
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    uint8_t seg_active_bg = (tok && !tok->is_dark)
                          ? (uint8_t)IG_TOK_SURFACE_CARD
                          : (uint8_t)IG_TOK_SURFACE_HIGHEST;
    int32_t cur = ig_sig_is_null(rt->active) ? rt->local_active : ig_sig_get_i32(ctx, rt->active);
    int32_t prev = rt->prev_active;
    bool do_anim = rt->has_synced && !theme_changed && !ig_calm_motion(ctx) &&
                   ctx->layout_stats.layout_pass_count > 0u && cur != prev &&
                   prev >= 0 && (uint32_t)prev < rt->count &&
                   cur  >= 0 && (uint32_t)cur  < rt->count;
    rt->has_synced  = true;
    rt->prev_active = cur;

    int32_t tab_stop = (cur >= 0 && (uint32_t)cur < rt->count) ? cur : 0;
    for (uint32_t i = 0u; i < rt->count; i++) {
        bool sel     = ((int32_t)i == cur);
        bool is_stop = ((int32_t)i == tab_stop);
        ig_a11y_set_states(ctx, rt->btns[i], IG_A11Y_STATE_SELECTED, sel);
        ig_a11y_set_states(ctx, rt->btns[i], IG_A11Y_STATE_ROVING_SKIP, !is_stop);
        if (rt->segmented) {
            /* Stonebreak Liquid-Glass Pill Switcher: stepped tonal active pill with curved top rim */
            uint32_t bidx = 0u;
            if (ig_node_resolve(ctx, rt->btns[i], &bidx)) {
                ig_anim_cancel_for_node(ctx, rt->btns[i]);
                ctx->nodes.style_hot[bidx].elev        = sel ? (uint8_t)IG_ELEV_1 : (uint8_t)IG_ELEV_0;
                ctx->nodes.style_hot[bidx].inner_rim_q = sel ? 48u : 0u;
                if (sel) ctx->nodes.style_hot[bidx].flags |= IG_SH_TACTILE_SHEEN;
                else     ctx->nodes.style_hot[bidx].flags &= (uint8_t)~IG_SH_TACTILE_SHEEN;
                if (do_anim && ((int32_t)i == cur || (int32_t)i == prev)) {
                    ig_rgba_t act_col = ig_tok_color(tok, (ig_color_tok_t)seg_active_bg);
                    if (sel) {
                        ctx->nodes.style_hot[bidx].bg_kind  = (uint8_t)IG_BG_SOLID;
                        ctx->nodes.style_hot[bidx].bg_tok   = (uint8_t)IG_TOK_NONE;
                        ctx->nodes.style_hot[bidx].bg_color = ig_rgba_a(act_col, 0.0f);
                        (void)ig_transition_bg_color(ctx, rt->btns[i], act_col, 0.14f, IG_EASE_OUT_CUBIC);
                    } else {
                        ctx->nodes.style_hot[bidx].bg_kind  = (uint8_t)IG_BG_SOLID;
                        ctx->nodes.style_hot[bidx].bg_tok   = (uint8_t)IG_TOK_NONE;
                        ctx->nodes.style_hot[bidx].bg_color = act_col;
                        (void)ig_transition_bg_color(ctx, rt->btns[i], ig_rgba_a(act_col, 0.0f),
                                                     0.14f, IG_EASE_OUT_CUBIC);
                    }
                } else {
                    ctx->nodes.style_hot[bidx].bg_kind = sel ? (uint8_t)IG_BG_SOLID : (uint8_t)IG_BG_NONE;
                    ctx->nodes.style_hot[bidx].bg_tok  = sel ? seg_active_bg : (uint8_t)IG_TOK_NONE;
                }
                ig_node_mark_dirty(ctx, rt->btns[i], IG_DIRTY_PAINT);
            }
            ig_node_set_text_style(ctx, rt->lbls[i], IG_TYPE_SMALL,
                                    sel ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY,
                                    ig_rgba(0, 0, 0, 0), true);
        } else {
            /* Stonebreak Hairline-Underline Tabs: clean transparent tab + gliding 2px cyan indicator */
            ig_node_set_bg_tok(ctx, rt->btns[i], IG_TOK_NONE);
            ig_node_set_text_style(ctx, rt->lbls[i], IG_TYPE_SMALL,
                                    sel ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY,
                                    ig_rgba(0, 0, 0, 0), true);
            if (rt->bars && ig_node_is_alive(ctx, rt->bars[i])) {
                ig_anim_cancel_for_node(ctx, rt->bars[i]);
                if (do_anim && sel) {
                    uint32_t c_bi = 0u, p_bi = 0u;
                    ig_node_set_opacity(ctx, rt->bars[i], 1.0f);
                    if (ig_node_resolve(ctx, rt->bars[i], &c_bi) &&
                        ig_node_resolve(ctx, rt->bars[prev], &p_bi) &&
                        ctx->nodes.layout_out[c_bi].place_valid &&
                        ctx->nodes.layout_out[p_bi].place_valid) {
                        float dx = ctx->nodes.layout_out[p_bi].rect.x - ctx->nodes.layout_out[c_bi].rect.x;
                        if (fabsf(dx) > 0.5f) {
                            ig_affine2d_t tf = ig_affine_identity();
                            tf.tx = dx;
                            ig_node_set_transform(ctx, rt->bars[i], tf);
                            (void)ig_transition_node(ctx, rt->bars[i], IG_ANIM_PROP_TX,
                                                     0.0f, 0.15f, IG_EASE_OUT_CUBIC);
                        }
                    }
                } else {
                    uint32_t bi = 0u;
                    if (ig_node_resolve(ctx, rt->bars[i], &bi)) {
                        ig_style_ext_t *bext = ig_node_style_ext_mut_if(ctx, bi);
                        if (bext) bext->has_transform = false;
                    }
                    ig_node_set_opacity(ctx, rt->bars[i], sel ? 1.0f : 0.0f);
                }
            }
        }
    }
}

static void ig_tabs_select(ig_ctx_t *ctx, ig_tabs_rt_t *rt, int32_t idx, bool move_focus) {
    if (idx < 0 || (uint32_t)idx >= rt->count) return;
    void (*on_change)(ig_ctx_t *, int32_t, void *) = rt->on_change;
    void *cb_ud = rt->ud;
    ig_node_t target_btn = rt->btns[idx];
    rt->local_active = idx;
    if (!ig_sig_is_null(rt->active)) ig_sig_set_i32(ctx, rt->active, idx);
    else ig_tabs_sync(ctx, rt);
    if (move_focus && ig_node_is_alive(ctx, target_btn)) {
        ig_focus_set(ctx, target_btn);
    }
    if (on_change && ig_node_is_alive(ctx, target_btn)) on_change(ctx, idx, cb_ud);
}

static void ig_tab_click(ig_ev_t *ev, void *ud) {
    ig_tab_item_ud_t *it = (ig_tab_item_ud_t *)ud;
    ig_tabs_select(ev->ctx, it->rt, it->idx, false);
}

static void ig_tab_key(ig_ev_t *ev, void *ud) {
    ig_tab_item_ud_t *it = (ig_tab_item_ud_t *)ud;
    if (it->rt->count == 0u) return;
    int32_t nxt = it->idx;
    if (ev->key == IG_KEY_RIGHT)      nxt = (it->idx + 1) % (int32_t)it->rt->count;
    else if (ev->key == IG_KEY_LEFT)  nxt = (it->idx - 1 + (int32_t)it->rt->count) % (int32_t)it->rt->count;
    else if (ev->key == IG_KEY_HOME)  nxt = 0;
    else if (ev->key == IG_KEY_END)   nxt = (int32_t)it->rt->count - 1;
    else return;
    ev->prevent_default = true;
    ig_tabs_select(ev->ctx, it->rt, nxt, true);
}

static ig_node_t build_tabs_impl(ig_ctx_t *ctx, const char *const *labels, uint32_t count,
                                  ig_sig_t active, const char *a11y_label, bool segmented,
                                  void (*on_change)(ig_ctx_t *, int32_t, void *), void *ud) {
    ig_node_t bar = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .wrap = true, .align_y = IG_CENTER,
                    .w = ig_auto(),
                    .max_w = ig_pct(100.0f),
                    .gap = ig_rem(segmented ? 0.18f : 0.25f),
                    .pad = segmented ? ig_pad_rem(0.22f) : ig_pad_rem(0.0f) },
        .style  = { .bg_tok = segmented ? IG_TOK_SURFACE_ELEVATED : IG_TOK_NONE,
                    .border_tok = segmented ? IG_TOK_BORDER_SUBTLE : IG_TOK_NONE,
                    .border_w = segmented ? 1.0f : 0.0f,
                    .elev = IG_ELEV_0,
                    .inner_rim = segmented ? 0.12f : 0.0f,
                    .radius_rem = segmented ? 9.0f : 0.0f },
        .role   = IG_A11Y_ROLE_TABLIST,
        .a11y_label = a11y_label ? a11y_label : (segmented ? "Segmented control" : "Tabs"),
    });
    if (count == 0u || ig_node_is_null(bar)) return bar;
    if (segmented) {
        uint32_t bar_idx = 0u;
        if (ig_node_resolve(ctx, bar, &bar_idx)) {
            /* Shrink-wrap tightly around pill buttons even inside a stretching IG_COL */
            ctx->nodes.layout_hot[bar_idx].align_self = (uint8_t)IG_START;
        }
    }

    ig_tabs_rt_t *rt = (ig_tabs_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_tabs_rt_t));
    if (!rt) return bar;
    rt->alloc     = ctx->alloc;
    rt->active    = active;
    rt->count     = count;
    rt->segmented = segmented;
    rt->on_change = on_change;
    rt->ud        = ud;
    rt->btns      = (ig_node_t *)ig_mem_calloc(&ctx->alloc, count, sizeof(ig_node_t));
    rt->lbls      = (ig_node_t *)ig_mem_calloc(&ctx->alloc, count, sizeof(ig_node_t));
    if (!segmented) {
        rt->bars  = (ig_node_t *)ig_mem_calloc(&ctx->alloc, count, sizeof(ig_node_t));
    }

    ig_builder_push(ctx, bar);
    for (uint32_t i = 0u; i < count; i++) {
        const char *lbl = labels[i] ? labels[i] : "Tab";
        ig_node_t b;
        ig_node_t t;
        if (segmented) {
            b = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                            .max_w = ig_pct(100.0f),
                            .pad = ig_pad_xy_rem(0.80f, 0.32f), .min_w = ig_rem(2.35f), .min_h = ig_rem(2.15f) },
                .style  = { .bg_tok = IG_TOK_NONE, .border_tok = IG_TOK_NONE,
                            .border_w = 0.0f, .radius_rem = 9.0f },
                .role   = IG_A11Y_ROLE_TAB, .a11y_label = lbl,
            });
            uint32_t bidx = 0u;
            if (ig_node_resolve(ctx, b, &bidx)) ctx->nodes.style_hot[bidx].cursor = (uint8_t)IG_CURSOR_POINTER;
            ig_a11y_set_states(ctx, b, IG_A11Y_STATE_FOCUSABLE, true);
            ig_builder_push(ctx, b);
            t = ig_build_text(ctx, lbl, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true, .non_selectable = true
            });
            ig_builder_pop(ctx);
        } else {
            /* Hairline-underline tab: transparent hoverable column with 2px cyan active bar */
            b = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .align_x = IG_STRETCH, .align_y = IG_END,
                            .max_w = ig_pct(100.0f),
                            .min_w = ig_rem(2.35f), .min_h = ig_rem(2.25f) },
                .style  = { .bg_tok = IG_TOK_NONE, .border_tok = IG_TOK_NONE,
                            .border_w = 0.0f, .radius_rem = 0.28f },
                .role   = IG_A11Y_ROLE_TAB, .a11y_label = lbl,
            });
            uint32_t bidx = 0u;
            if (ig_node_resolve(ctx, b, &bidx)) ctx->nodes.style_hot[bidx].cursor = (uint8_t)IG_CURSOR_POINTER;
            ig_a11y_set_states(ctx, b, IG_A11Y_STATE_FOCUSABLE, true);
            ig_builder_push(ctx, b);
            ig_node_t lrow = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                            .pad = ig_pad_xy_rem(0.75f, 0.40f), .h = ig_grow(1.0f) },
            });
            ig_builder_push(ctx, lrow);
            t = ig_build_text(ctx, lbl, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true, .non_selectable = true
            });
            ig_builder_pop(ctx);
            ig_node_t ind = ig_build_box(ctx, &(ig_box_t){
                .layout = { .w = ig_auto(), .h = ig_px(2.0f) },
                .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.08f, .opacity = 0.0f },
            });
            ig_node_set_pointer_events(ctx, ind, IG_PE_NONE);
            if (rt->bars) rt->bars[i] = ind;
            ig_builder_pop(ctx);
        }

        rt->btns[i] = b;
        rt->lbls[i] = t;
        ig_tab_item_ud_t *it = (ig_tab_item_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_tab_item_ud_t));
        if (it) {
            it->alloc = ctx->alloc;
            it->rt    = rt;
            it->idx   = (int32_t)i;
            ig_on_cleanup(ctx, ig_tab_item_free, it);
            ig_node_on(ctx, b, IG_EV_CLICK,    false, ig_tab_click, it);
            ig_node_on(ctx, b, IG_EV_KEY_DOWN, false, ig_tab_key,   it);
        }
    }
    ig_builder_pop(ctx);

    ig_on_cleanup(ctx, ig_tabs_cleanup, rt);
    ig_effect_create(ctx, ig_tabs_sync, rt);
    ctx->build_last = bar;
    return bar;
}

ig_node_t ig_build_tabs(ig_ctx_t *ctx, const ig_tabs_t *spec) {
    if (!spec) return IG_NODE_NULL;
    return build_tabs_impl(ctx, spec->labels, spec->count, spec->active, spec->a11y_label, false, spec->on_change, spec->ud);
}

ig_node_t ig_build_segmented(ig_ctx_t *ctx, const ig_segmented_t *spec) {
    if (!spec) return IG_NODE_NULL;
    return build_tabs_impl(ctx, spec->labels, spec->count, spec->active, spec->a11y_label, true, spec->on_change, spec->ud);
}

/* ==================== 10. Accessible Select Dropdown ==================== */

typedef struct {
    ig_alloc_t  alloc;
    ig_ctx_t   *ctx;
    ig_node_t   trigger;
    ig_node_t   val_txt;
    ig_node_t   menu;
    ig_node_t   win_root;
    uint32_t     outside_lid;
    uint32_t     key_cap_lid;
    bool         ovl_counted;
    ig_sig_t    selected;
    ig_sig_t    open_sig;
    char       **options;
    ig_node_t  *opt_nodes;
    ig_node_t  *opt_lbls;
    uint32_t     count;
    int32_t      hi_idx;
    void       (*on_change)(ig_ctx_t *ctx, int32_t idx, void *ud);
    void        *ud;
} ig_select_rt_t;

typedef struct {
    ig_alloc_t      alloc;
    ig_select_rt_t *rt;
    int32_t          idx;
} ig_select_opt_ud_t;

static void ig_select_cleanup(void *ud) {
    ig_select_rt_t *rt = (ig_select_rt_t *)ud;
    if (!rt) return;
    ovl_set_open(rt->ctx, IG_OVL_SELECT, &rt->ovl_counted, false);
    if (rt->outside_lid && ig_node_is_alive(rt->ctx, rt->win_root)) {
        ig_node_off(rt->ctx, rt->win_root, rt->outside_lid);
    }
    if (rt->key_cap_lid && ig_node_is_alive(rt->ctx, rt->win_root)) {
        ig_node_off(rt->ctx, rt->win_root, rt->key_cap_lid);
    }
    if (ig_node_is_alive(rt->ctx, rt->menu)) ig_node_destroy(rt->ctx, rt->menu);
    ig_alloc_t a = rt->alloc;
    for (uint32_t i = 0u; i < rt->count; i++) ig_mem_free(&a, rt->options[i]);
    ig_mem_free(&a, rt->options);
    ig_mem_free(&a, rt->opt_nodes);
    ig_mem_free(&a, rt->opt_lbls);
    ig_mem_free(&a, rt);
}

static void ig_select_opt_free(void *ud) {
    ig_select_opt_ud_t *o = (ig_select_opt_ud_t *)ud;
    if (!o) return;
    ig_alloc_t a = o->alloc;
    ig_mem_free(&a, o);
}

static void ig_select_sync(ig_ctx_t *ctx, void *ud) {
    ig_select_rt_t *rt = (ig_select_rt_t *)ud;
    int32_t sel = ig_sig_is_null(rt->selected) ? 0 : ig_sig_get_i32(ctx, rt->selected);
    bool open   = ig_sig_get_bool(ctx, rt->open_sig);
    if (sel < 0 || (uint32_t)sel >= rt->count) sel = 0;

    if (rt->count > 0u) ig_node_set_text(ctx, rt->val_txt, rt->options[sel]);
    ig_a11y_set_states(ctx, rt->trigger, IG_A11Y_STATE_EXPANDED, open);
    {
        uint32_t tidx = 0u;
        if (ig_node_resolve(ctx, rt->trigger, &tidx)) {
            float want_bw   = open ? 1.5f : 1.0f;
            uint8_t want_bt = (uint8_t)(open ? IG_TOK_ACCENT_FG : IG_TOK_BORDER_SUBTLE);
            if (fabsf(ctx->nodes.style_hot[tidx].border_w - want_bw) > 0.01f ||
                ctx->nodes.style_hot[tidx].border_tok != want_bt) {
                ctx->nodes.style_hot[tidx].border_w   = want_bw;
                ctx->nodes.style_hot[tidx].border_tok = want_bt;
                ig_node_mark_dirty(ctx, rt->trigger, IG_DIRTY_PAINT);
            }
        }
    }
    if (open) {
        ig_rect_t tr = ig_node_rect(ctx, rt->trigger);
        uint32_t midx = 0u;
        if (tr.w > 1.0f && ig_node_resolve(ctx, rt->menu, &midx)) {
            ig_lh_set_w(&ctx->nodes.layout_hot[midx], ig_px(fminf(tr.w, ctx->tokens.rem_px * 24.0f)));
            ig_node_mark_dirty(ctx, rt->menu, IG_DIRTY_LAYOUT);
        }
    }
    ig_node_set_display(ctx, rt->menu, open ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    ovl_set_open(ctx, IG_OVL_SELECT, &rt->ovl_counted, open);

    int32_t hi = (rt->hi_idx >= 0 && (uint32_t)rt->hi_idx < rt->count) ? rt->hi_idx : sel;
    for (uint32_t i = 0u; i < rt->count; i++) {
        bool active = ((int32_t)i == hi);
        ig_style_t ost = *ig_node_get_style(ctx, rt->opt_nodes[i]);
        ost.bg_kind    = active ? IG_BG_SOLID : IG_BG_NONE;
        ost.bg_tok     = active ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE;
        ost.border_w   = active ? 1.0f : 0.0f;
        ost.border_tok = active ? IG_TOK_BORDER_SUBTLE : IG_TOK_NONE;
        ost.inner_rim  = active ? 0.14f : 0.0f;
        ig_node_set_style(ctx, rt->opt_nodes[i], &ost);
        ig_node_set_text_style(ctx, rt->opt_lbls[i], IG_TYPE_BODY,
                                active ? IG_TOK_ACCENT_FG : IG_TOK_FG_PRIMARY, ig_rgba(0, 0, 0, 0), false);
    }
}

static void ig_select_opt_enter(ig_ev_t *ev, void *ud) {
    ig_select_opt_ud_t *o = (ig_select_opt_ud_t *)ud;
    if (!o || !o->rt) return;
    if (o->rt->hi_idx != o->idx) {
        o->rt->hi_idx = o->idx;
        ig_select_sync(ev->ctx, o->rt);
    }
}

static void ig_select_choose(ig_ctx_t *ctx, ig_select_rt_t *rt, int32_t idx) {
    if (idx < 0 || (uint32_t)idx >= rt->count) return;
    ig_node_t trigger = rt->trigger;
    ig_sig_t open_sig = rt->open_sig;
    void (*on_change)(ig_ctx_t *, int32_t, void *) = rt->on_change;
    void *cb_ud = rt->ud;
    rt->hi_idx = idx;
    if (!ig_sig_is_null(rt->selected)) ig_sig_set_i32(ctx, rt->selected, idx);
    if (ig_node_is_alive(ctx, trigger)) {
        ig_sig_set_bool(ctx, open_sig, false);
    }
    if (ig_node_is_alive(ctx, trigger)) {
        ig_focus_set(ctx, trigger);
    }
    if (on_change && ig_node_is_alive(ctx, trigger)) on_change(ctx, idx, cb_ud);
}

static void ig_select_trig_click(ig_ev_t *ev, void *ud) {
    ig_select_rt_t *rt = (ig_select_rt_t *)ud;
    bool nxt = !ig_sig_get_bool(ev->ctx, rt->open_sig);
    if (nxt) rt->hi_idx = ig_sig_is_null(rt->selected) ? 0 : ig_sig_get_i32(ev->ctx, rt->selected);
    ig_sig_set_bool(ev->ctx, rt->open_sig, nxt);
    ev->stop_propagation = true;
}

static void ig_select_opt_click(ig_ev_t *ev, void *ud) {
    ig_select_opt_ud_t *o = (ig_select_opt_ud_t *)ud;
    ig_select_choose(ev->ctx, o->rt, o->idx);
    ev->stop_propagation = true;
}

static void ig_select_key(ig_ev_t *ev, void *ud) {
    ig_select_rt_t *rt = (ig_select_rt_t *)ud;
    if (rt->count == 0u) return;
    bool open = ig_sig_get_bool(ev->ctx, rt->open_sig);
    if (ev->key == IG_KEY_ESCAPE && open) {
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
        ig_focus_set(ev->ctx, rt->trigger);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }
    if (ev->key == IG_KEY_HOME || ev->key == IG_KEY_END) {
        rt->hi_idx = (ev->key == IG_KEY_HOME) ? 0 : (int32_t)(rt->count - 1u);
        if (!open) {
            ig_sig_set_bool(ev->ctx, rt->open_sig, true);
        } else {
            ig_select_sync(ev->ctx, rt);
        }
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_DOWN || ev->key == IG_KEY_UP) {
        if (!open) {
            rt->hi_idx = ig_sig_is_null(rt->selected) ? 0 : ig_sig_get_i32(ev->ctx, rt->selected);
            ig_sig_set_bool(ev->ctx, rt->open_sig, true);
        } else {
            int32_t d = (ev->key == IG_KEY_DOWN) ? 1 : -1;
            rt->hi_idx = (rt->hi_idx + d + (int32_t)rt->count) % (int32_t)rt->count;
            ig_select_sync(ev->ctx, rt);
        }
        ev->prevent_default = true;
    } else if ((ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) && open) {
        ig_select_choose(ev->ctx, rt, rt->hi_idx);
        ev->prevent_default = true;
    }
}

static void ig_select_key_cap(ig_ev_t *ev, void *ud) {
    ig_select_rt_t *rt = (ig_select_rt_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    if (!ig_sig_get_bool(ev->ctx, rt->open_sig)) return;
    if (ovl_higher_open(ev->ctx, IG_OVL_SELECT)) return;
    if (ev->key == IG_KEY_ESCAPE) {
        ig_focus_enter_keyboard_mode(ev->ctx);
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
        if (ig_node_is_alive(ev->ctx, rt->trigger)) ig_focus_set(ev->ctx, rt->trigger);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    } else if (ev->key == IG_KEY_TAB) {
        /* Close dropdown cleanly BEFORE Tab moves focus away (never leave an orphaned popup!) */
        ig_node_set_display(ev->ctx, rt->menu, IG_DISPLAY_NONE);
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
    }
}

static void ig_select_outside_down(ig_ev_t *ev, void *ud) {
    ig_select_rt_t *rt = (ig_select_rt_t *)ud;
    if (!ig_sig_get_bool(ev->ctx, rt->open_sig)) return;
    if (!node_is_descendant_of(ev->ctx, ev->target, rt->trigger) &&
        !node_is_descendant_of(ev->ctx, ev->target, rt->menu)) {
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
    }
}

ig_node_t ig_build_select(ig_ctx_t *ctx, const ig_select_t *spec) {
    ig_node_t col = ig_build_col(ctx, &(ig_col_t){
        .gap = ig_rem(0.3f),
        .w   = (spec && spec->w.unit != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
    });
    if (!spec || ig_node_is_null(col)) return col;

    ig_builder_push(ctx, col);
    if (spec->label && spec->label[0]) {
        ig_build_text(ctx, spec->label, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY });
    }
    ig_node_t trig = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                    .gap = ig_rem(0.5f), .pad = ig_pad_xy_rem(0.75f, 0.4f),
                    .w = ig_pct(100.0f), .min_h = ig_rem(2.35f) },
        .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.35f, .inner_rim = 0.0f },
        .role   = IG_A11Y_ROLE_COMBOBOX,
        .a11y_label = spec->label ? spec->label : "Select option",
    });
    uint32_t tidx = 0u;
    if (ig_node_resolve(ctx, trig, &tidx)) ctx->nodes.style_hot[tidx].cursor = (uint8_t)IG_CURSOR_POINTER;
    ig_a11y_set_states(ctx, trig, IG_A11Y_STATE_FOCUSABLE, true);
    ig_builder_push(ctx, trig);
    ig_node_t vtxt = ig_build_text(ctx, (spec->count > 0u && spec->options[0]) ? spec->options[0] : "",
                                     &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
                                                   .overflow = IG_TEXT_ELLIPSIS });
    if (!ig_node_is_null(vtxt)) {
        ig_layout_in_t vli = *ig_node_get_layout(ctx, vtxt);
        vli.flex_grow   = 1.0f;
        vli.flex_shrink = 1.0f;
        vli.min_w       = ig_px(0.0f);
        ig_node_set_layout(ctx, vtxt, &vli);
    }
    ig_build_icon(ctx, IG_ICON_CHEVRON_DOWN, &(ig_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IG_TOK_FG_SECONDARY });
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    ig_node_t wroot = find_win_root_for_node(ctx, trig);
    if (ig_node_is_null(wroot)) wroot = col;
    ig_node_t proot = find_portal_root_for_node(ctx, trig);
    if (ig_node_is_null(proot)) proot = wroot;

    ig_select_rt_t *rt = (ig_select_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_select_rt_t));
    if (!rt) return trig;
    rt->alloc     = ctx->alloc;
    rt->ctx       = ctx;
    rt->trigger   = trig;
    rt->val_txt   = vtxt;
    rt->win_root  = wroot;
    rt->selected  = spec->selected;
    rt->open_sig  = ig_sig_bool(ctx, false);
    rt->count     = spec->count;
    rt->on_change = spec->on_change;
    rt->ud        = spec->ud;
    rt->options   = (char **)ig_mem_calloc(&ctx->alloc, spec->count ? spec->count : 1u, sizeof(char *));
    rt->opt_nodes = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->count ? spec->count : 1u, sizeof(ig_node_t));
    rt->opt_lbls  = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->count ? spec->count : 1u, sizeof(ig_node_t));

    /* Mount anchored flip/clamped dropdown under nearest portal root (or window root) */
    rt->menu = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, proot, rt->menu);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display          = IG_DISPLAY_NONE;
        li.pos              = IG_POS_ANCHORED;
        li.anchor           = trig;
        li.anchor_side      = IG_SIDE_BOTTOM;
        li.anchor_offset_px = 4.0f;
        li.flip_clamp       = true;
        li.dir              = IG_DIR_COL;
        li.pad              = ig_pad_rem(0.35f);
        li.gap_y            = ig_rem(0.15f);
        li.width            = ig_rem(16.0f);
        li.min_w            = ig_rem(11.0f);
        li.max_w            = ig_pct(90.0f);
        li.max_h            = ig_rem(16.0f);
        li.scroll_y         = true;
        li.clip_overflow    = true;
        li.auto_gutter      = true;
        ig_node_set_layout(ctx, rt->menu, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind          = IG_BG_SOLID;
        st.bg_tok           = IG_TOK_SURFACE_POPOVER;
        st.border_w         = 1.0f;
        st.border_tok       = IG_TOK_BORDER_SUBTLE;
        st.radius           = ig_radii_all(ctx->tokens.rad_md);
        st.elev             = IG_ELEV_3;
        st.inner_rim        = 0.15f;
        st.backdrop_blur_px = 18.0f;
        st.z_index          = 550;
        ig_node_set_style(ctx, rt->menu, &st);
        ig_a11y_set_role(ctx, rt->menu, IG_A11Y_ROLE_MENU);
        ig_a11y_set_label(ctx, rt->menu, spec->label ? spec->label : "Options");
    }

    ig_builder_push(ctx, rt->menu);
    for (uint32_t i = 0u; i < spec->count; i++) {
        const char *o = spec->options[i] ? spec->options[i] : "";
        rt->options[i] = ig_strdup_alloc(&ctx->alloc, o);
        ig_node_t item = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                        .pad = ig_pad_xy_rem(0.65f, 0.35f), .w = ig_pct(100.0f),
                        .min_h = ig_rem(2.2f), .no_shrink = true },
            .style  = { .radius_rem = 0.42f },
            .role   = IG_A11Y_ROLE_MENUITEM, .a11y_label = o,
        });
        uint32_t iidx = 0u;
        if (ig_node_resolve(ctx, item, &iidx)) ctx->nodes.style_hot[iidx].cursor = (uint8_t)IG_CURSOR_POINTER;
        ig_builder_push(ctx, item);
        ig_node_t ot = ig_build_text(ctx, o, &(ig_text_t){
            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
            .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
        });
        if (!ig_node_is_null(ot)) {
            ig_layout_in_t oli = *ig_node_get_layout(ctx, ot);
            oli.flex_grow   = 1.0f;
            oli.flex_shrink = 1.0f;
            oli.min_w       = ig_px(0.0f);
            ig_node_set_layout(ctx, ot, &oli);
        }
        ig_builder_pop(ctx);
        rt->opt_nodes[i] = item;
        rt->opt_lbls[i]  = ot;

        ig_select_opt_ud_t *ou = (ig_select_opt_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_select_opt_ud_t));
        if (ou) {
            ou->alloc = ctx->alloc;
            ou->rt    = rt;
            ou->idx   = (int32_t)i;
            ig_on_cleanup(ctx, ig_select_opt_free, ou);
            ig_node_on(ctx, item, IG_EV_POINTER_ENTER, false, ig_select_opt_enter, ou);
            ig_node_on(ctx, item, IG_EV_CLICK,         false, ig_select_opt_click, ou);
        }
    }
    ig_builder_pop(ctx);

    rt->outside_lid = ig_node_on(ctx, wroot, IG_EV_POINTER_DOWN, true, ig_select_outside_down, rt);
    rt->key_cap_lid = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN,     true, ig_select_key_cap,      rt);
    ig_node_on(ctx, trig, IG_EV_CLICK,    false, ig_select_trig_click, rt);
    ig_node_on(ctx, trig, IG_EV_KEY_DOWN, false, ig_select_key,        rt);
    ig_on_cleanup(ctx, ig_select_cleanup, rt);
    ig_effect_create(ctx, ig_select_sync, rt);

    ctx->build_last = trig;
    return trig;
}

/* ==================== 11. Progress Bar & Analytical Vector Progress Ring ==================== */

typedef struct {
    ig_alloc_t alloc;
    ig_node_t  bar;
    ig_node_t  fill;
    ig_sig_t   val_sig;
    ig_tone_t  tone;
} ig_pb_rt_t;

static void ig_pb_free(void *ud) {
    ig_pb_rt_t *rt = (ig_pb_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt);
}

static void ig_pb_sync(ig_ctx_t *ctx, void *ud) {
    ig_pb_rt_t *rt = (ig_pb_rt_t *)ud;
    float v = ig_clampf(ig_sig_get_f32(ctx, rt->val_sig), 0.0f, 1.0f);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    uint32_t fidx = 0u;
    if (ig_node_resolve(ctx, rt->fill, &fidx)) {
        ig_style_t st = *ig_node_get_style(ctx, rt->fill);
        st.bg_kind           = IG_BG_SOLID;
        st.bg_tok            = IG_TOK_NONE;
        st.bg_color          = tone_color_resolved(ig_ctx_tokens(ctx), rt->tone);
        st.use_paint_frac    = true;
        st.paint_from_bottom = false;
        st.paint_w_frac      = v;
        st.paint_h_frac      = 1.0f;
        ig_node_set_style(ctx, rt->fill, &st);
    }
    ig_a11y_set_value_range(ctx, rt->bar, v, 0.0f, 1.0f);
}

ig_node_t ig_build_progress_bar(ig_ctx_t *ctx, const ig_progress_t *spec) {
    ig_node_t col = ig_build_col(ctx, &(ig_col_t){
        .gap = ig_rem(0.3f),
        .w   = (spec && spec->w.unit != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
    });
    if (ig_node_is_null(col)) return col;
    ig_builder_push(ctx, col);
    if (spec && spec->label) {
        ig_build_text(ctx, spec->label, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY });
    }
    ig_node_t track = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_pct(100.0f), .h = ig_rem(0.6f), .clip_overflow = true },
        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.35f },
        .role   = IG_A11Y_ROLE_PROGRESSBAR,
        .a11y_label = (spec && spec->label) ? spec->label : "Progress",
    });
    ig_builder_push(ctx, track);
    ig_node_t fill = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_pct(100.0f), .h = ig_pct(100.0f) },
        .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.35f },
    });
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    if (spec && !ig_sig_is_null(spec->value)) {
        ig_pb_rt_t *rt = (ig_pb_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_pb_rt_t));
        if (rt) {
            rt->alloc   = ctx->alloc;
            rt->bar     = track;
            rt->fill    = fill;
            rt->val_sig = spec->value;
            rt->tone    = spec->tone;
            ig_on_cleanup(ctx, ig_pb_free, rt);
            ig_effect_create(ctx, ig_pb_sync, rt);
        }
    }
    ctx->build_last = track;
    return track;
}

typedef struct {
    ig_alloc_t alloc;
    ig_node_t  vec_node;
    ig_sig_t   val_sig;
    float       size_rem;
    float       stroke_px;
    ig_tone_t  tone;
} ig_pring_rt_t;

static void ig_pring_free(void *ud) {
    ig_pring_rt_t *rt = (ig_pring_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt);
}

static void ig_pring_sync(ig_ctx_t *ctx, void *ud) {
    ig_pring_rt_t *rt = (ig_pring_rt_t *)ud;
    float v = ig_clampf(ig_sig_get_f32(ctx, rt->val_sig), 0.0f, 1.0f);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float sz = rt->size_rem * tok->rem_px;
    float cx = sz * 0.5f, cy = sz * 0.5f;
    float r  = fmaxf(4.0f, sz * 0.5f - rt->stroke_px);

    ig_path_t p;
    ig_path_init(&p, ctx->alloc);
    uint32_t segs = 28u;
    float sweep = v * 6.28318530718f;
    if (sweep < 0.06f) sweep = 0.06f;
    float a0 = -1.57079632679f; /* 12 o'clock */
    ig_path_move_to(&p, cx + r * cosf(a0), cy + r * sinf(a0));
    for (uint32_t i = 1u; i <= segs; i++) {
        float ang = a0 + sweep * ((float)i / (float)segs);
        ig_path_line_to(&p, cx + r * cosf(ang), cy + r * sinf(ang));
    }
    ig_rgba_t col = tone_color_resolved(tok, rt->tone);
    ig_node_set_vector(ctx, rt->vec_node, p.cmds, p.count, ig_rgba(0, 0, 0, 0), col, rt->stroke_px);
    ig_path_free(&p);
    ig_a11y_set_value_range(ctx, rt->vec_node, v, 0.0f, 1.0f);
}

ig_node_t ig_build_progress_ring(ig_ctx_t *ctx, const ig_progress_ring_t *spec) {
    float sz_rem = (spec && spec->size_rem > 0.5f) ? spec->size_rem : 3.5f;
    float sw     = (spec && spec->stroke_px > 0.5f) ? spec->stroke_px : 4.0f;

    ig_node_t wrap = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_rem(sz_rem), .h = ig_rem(sz_rem), .align_x = IG_CENTER, .align_y = IG_CENTER },
        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = sz_rem * 0.5f },
    });
    if (ig_node_is_null(wrap)) return wrap;

    ig_node_t vn = ig_node_create(ctx, IG_NODE_VECTOR);
    ig_node_append(ctx, wrap, vn);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.width  = ig_rem(sz_rem);
        li.height = ig_rem(sz_rem);
        ig_node_set_layout(ctx, vn, &li);
        ig_a11y_set_role(ctx, vn, IG_A11Y_ROLE_PROGRESSBAR);
        ig_a11y_set_label(ctx, vn, (spec && spec->label) ? spec->label : "Progress ring");
    }

    if (spec && !ig_sig_is_null(spec->value)) {
        ig_pring_rt_t *rt = (ig_pring_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_pring_rt_t));
        if (rt) {
            rt->alloc     = ctx->alloc;
            rt->vec_node  = vn;
            rt->val_sig   = spec->value;
            rt->size_rem  = sz_rem;
            rt->stroke_px = sw;
            rt->tone      = spec->tone;
            ig_on_cleanup(ctx, ig_pring_free, rt);
            ig_effect_create(ctx, ig_pring_sync, rt);
        }
    }
    ctx->build_last = vn;
    return vn;
}

/* ==================== 12. Accordion ==================== */

typedef struct {
    ig_alloc_t alloc;
    ig_node_t  hdr;
    ig_node_t  chev;
    ig_node_t  body;
    ig_sig_t   open;
} ig_acc_rt_t;

static void ig_acc_free(void *ud) {
    ig_acc_rt_t *rt = (ig_acc_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt);
}

static void ig_acc_sync(ig_ctx_t *ctx, void *ud) {
    ig_acc_rt_t *rt = (ig_acc_rt_t *)ud;
    bool open = ig_sig_get_bool(ctx, rt->open);
    ig_node_set_display(ctx, rt->body, open ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    ig_node_set_icon(ctx, rt->chev, open ? IG_ICON_CHEVRON_DOWN : IG_ICON_CHEVRON_RIGHT,
                      0.95f, IG_TOK_FG_SECONDARY, ig_rgba(0, 0, 0, 0));
    ig_a11y_set_states(ctx, rt->hdr, IG_A11Y_STATE_EXPANDED, open);
}

static void ig_acc_click(ig_ev_t *ev, void *ud) {
    ig_acc_rt_t *rt = (ig_acc_rt_t *)ud;
    ig_sig_set_bool(ev->ctx, rt->open, !ig_sig_get_bool(ev->ctx, rt->open));
}

ig_node_t ig_build_accordion(ig_ctx_t *ctx, const ig_accordion_t *spec) {
    const char *title = (spec && spec->title) ? spec->title : "Section";
    ig_node_t card = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f) },
        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                    .inner_rim = 0.14f },
    });
    if (ig_node_is_null(card)) return card;

    ig_builder_push(ctx, card);
    ig_node_t hdr = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                    .wrap = true, .gap = ig_rem(0.5f), .pad = ig_pad_xy_rem(0.85f, 0.55f),
                    .w = ig_pct(100.0f), .min_h = ig_rem(2.4f) },
        .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = title,
    });
    uint32_t hidx = 0u;
    if (ig_node_resolve(ctx, hdr, &hidx)) ctx->nodes.style_hot[hidx].cursor = (uint8_t)IG_CURSOR_POINTER;
    ig_a11y_set_states(ctx, hdr, IG_A11Y_STATE_FOCUSABLE, true);

    ig_builder_push(ctx, hdr);
    ig_node_t left = ig_build_row(ctx, &(ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_CENTER });
    ig_builder_push(ctx, left);
    ig_node_t chev = ig_build_icon(ctx, IG_ICON_CHEVRON_RIGHT, &(ig_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IG_TOK_FG_SECONDARY });
    ig_build_text(ctx, title, &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
    ig_builder_pop(ctx);
    if (spec && spec->badge) {
        ig_build_badge(ctx, &(ig_badge_t){ .text = spec->badge, .tone = IG_TONE_ACCENT });
    }
    ig_builder_pop(ctx);

    ig_node_t body = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .pad = ig_pad_trbl_rem(0.2f, 0.85f, 0.85f, 0.85f),
                    .gap = ig_rem(0.5f), .w = ig_pct(100.0f) },
    });
    ig_builder_pop(ctx);

    ig_acc_rt_t *rt = (ig_acc_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_acc_rt_t));
    if (rt) {
        rt->alloc = ctx->alloc;
        rt->hdr   = hdr;
        rt->chev  = chev;
        rt->body  = body;
        rt->open  = (spec && !ig_sig_is_null(spec->open)) ? spec->open : ig_sig_bool(ctx, false);
        ig_on_cleanup(ctx, ig_acc_free, rt);
        ig_effect_create(ctx, ig_acc_sync, rt);
        ig_node_on(ctx, hdr, IG_EV_CLICK, false, ig_acc_click, rt);
    }

    ctx->build_last = body;
    return body;
}

/* ==================== 13. Breadcrumbs ==================== */

typedef struct {
    ig_alloc_t alloc;
    uint32_t    idx;
    void      (*on_click)(ig_ctx_t *ctx, uint32_t idx, void *ud);
    void       *ud;
} ig_bc_ud_t;

static void ig_bc_free(void *ud) {
    ig_bc_ud_t *b = (ig_bc_ud_t *)ud;
    if (!b) return;
    ig_alloc_t a = b->alloc;
    ig_mem_free(&a, b);
}

static void ig_bc_click(ig_ev_t *ev, void *ud) {
    ig_bc_ud_t *b = (ig_bc_ud_t *)ud;
    if (b && b->on_click) b->on_click(ev->ctx, b->idx, b->ud);
}

ig_node_t ig_build_breadcrumbs(ig_ctx_t *ctx, const ig_breadcrumbs_t *spec) {
    ig_node_t row = ig_build_row(ctx, &(ig_row_t){ .gap = ig_rem(0.18f), .wrap = true, .align_y = IG_CENTER });
    if (!spec || spec->count == 0u || ig_node_is_null(row)) return row;
    ig_builder_push(ctx, row);
    for (uint32_t i = 0u; i < spec->count; i++) {
        if (i > 0u) {
            ig_build_icon(ctx, IG_ICON_CHEVRON_RIGHT, &(ig_icon_spec_t){ .size_rem = 0.72f, .fg_tok = IG_TOK_FG_TERTIARY });
        }
        bool is_last = (i + 1u == spec->count);
        const char *lbl = spec->items[i] ? spec->items[i] : "";
        if (is_last) {
            ig_node_t leaf = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                            .pad = ig_pad_xy_rem(0.28f, 0.20f), .min_h = ig_rem(2.05f) },
            });
            ig_builder_push(ctx, leaf);
            ig_build_text(ctx, lbl, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG });
            ig_builder_pop(ctx);
        } else {
            ig_bc_ud_t *bu = (ig_bc_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_bc_ud_t));
            if (bu) {
                bu->alloc    = ctx->alloc;
                bu->idx      = i;
                bu->on_click = spec->on_click;
                bu->ud       = spec->ud;
                ig_on_cleanup(ctx, ig_bc_free, bu);
            }
            ig_node_t b = ig_build_button(ctx, &(ig_btn_t){
                .label = lbl, .variant = IG_BTN_GHOST, .tone = IG_TONE_MUTED,
                .on_click = ig_bc_click, .ud = bu,
            });
            if (!ig_node_is_null(b)) {
                ig_layout_in_t bli = *ig_node_get_layout(ctx, b);
                bli.pad   = ig_pad_xy_rem(0.32f, 0.22f);
                bli.min_h = ig_rem(2.05f);
                ig_node_set_layout(ctx, b, &bli);
                ig_node_t bt = ig_node_first_child(ctx, b);
                if (ig_node_is_alive(ctx, bt) && ig_node_kind(ctx, bt) == IG_NODE_TEXT) {
                    ig_node_set_text_style(ctx, bt, IG_TYPE_SMALL, IG_TOK_FG_TERTIARY,
                                            ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), false);
                }
            }
        }
    }
    ig_builder_pop(ctx);
    ctx->build_last = row;
    return row;
}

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
        ovl_set_open(rt->ctx, IG_OVL_POPOVER, &rt->ovl_counted, false);
        if (rt->is_open && node_is_descendant_of(rt->ctx, ig_focus_get(rt->ctx), rt->popup)) {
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
    ovl_set_open(ctx, IG_OVL_POPOVER, &rt->ovl_counted, open);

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
            } else if (node_is_descendant_of(ctx, ig_focus_get(ctx), rt->popup)) {
                ig_focus_clear(ctx);
            }
        } else if (node_is_descendant_of(ctx, ig_focus_get(ctx), rt->popup)) {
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
    if (!node_is_descendant_of(ev->ctx, ev->target, rt->popup) &&
        !node_is_descendant_of(ev->ctx, ev->target, rt->trigger_btn)) {
        rt->skip_restore_once = true;
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
    }
}

static void ig_nav_menu_on_win_key(ig_ev_t *ev, void *ud) {
    ig_nav_menu_rt_t *rt = (ig_nav_menu_rt_t *)ud;
    if (!rt || ev->stop_propagation || ev->prevent_default) return;
    if (!rt->is_open || !ig_sig_get_bool(ev->ctx, rt->open_sig)) return;
    if (ovl_higher_open(ev->ctx, IG_OVL_POPOVER)) return;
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
        ovl_set_open(ev->ctx, IG_OVL_POPOVER, &rt->ovl_counted, false);
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
        if (!ig_node_is_null(anchor_ref)) ig_focus_set(ev->ctx, anchor_ref);
        else                               ig_focus_clear(ev->ctx);
        if (dir >= 0) (void)ig_focus_next(ev->ctx, ev->win);
        else          (void)ig_focus_prev(ev->ctx, ev->win);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

ig_node_t ig_build_nav_menu(ig_ctx_t *ctx, const ig_nav_menu_spec_t *spec) {
    ig_node_t host = ig_build_row(ctx, &(ig_row_t){ .align_y = IG_CENTER, .gap = ig_rem(0.14f) });
    if (!spec || !spec->items || spec->item_count == 0u || ig_node_is_null(host)) return host;

    ig_node_t wroot = find_win_root_for_node(ctx, host);
    ig_node_t proot = find_portal_root_for_node(ctx, host);
    if (ig_node_is_null(proot)) proot = wroot;
    ig_win_t  win   = find_win_handle_for_node(ctx, host);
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
    rt->inline_row = ig_build_row(ctx, &(ig_row_t){ .gap = ig_rem(0.22f), .align_y = IG_CENTER });
    ig_builder_push(ctx, rt->inline_row);
    for (uint32_t i = 0u; i < spec->item_count; i++) {
        rt->item_uds[i].rt        = rt;
        rt->item_uds[i].index     = i;
        rt->item_uds[i].from_menu = false;
        const char *lbl = rt->items[i].label ? rt->items[i].label : "";
        const char *pp  = rt->items[i].prefetch_path;
        bool is_route_link = (pp && pp[0]);
        ig_node_t nb = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .pad = ig_pad_xy_rem(0.62f, 0.34f),
                        .min_h = ig_rem(2.15f), .no_shrink = true, .cursor = IG_CURSOR_POINTER },
            .style  = { .bg_tok = IG_TOK_NONE, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 9.0f },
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
        rt->inline_lbls[i] = ig_build_text(ctx, lbl, &(ig_text_t){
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
    rt->trigger_btn = ig_build_button(ctx, &(ig_btn_t){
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
        rt->active_pill_txt = ig_build_text(ctx, "Menu", &(ig_text_t){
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
        ig_build_icon(ctx, IG_ICON_CHEVRON_DOWN, &(ig_icon_spec_t){
            .size_rem     = 0.85f,
            .fg_tok       = IG_TOK_FG_SECONDARY,
            .show_from_bp = IG_FROM_BP(IG_BP_SM),
        });
        ig_builder_pop(ctx);
    }
    ig_node_on(ctx, rt->trigger_btn, IG_EV_KEY_DOWN, false, ig_nav_menu_on_trigger_key, rt);

    ig_builder_pop(ctx);

    /* 3. Frosted dropdown navigation menu anchored cleanly below trigger_btn */
    if (!ig_node_is_null(proot)) {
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
        for (uint32_t i = 0u; i < spec->item_count; i++) {
            uint32_t udi = spec->item_count + i;
            rt->item_uds[udi].rt        = rt;
            rt->item_uds[udi].index     = i;
            rt->item_uds[udi].from_menu = true;

            const char *lbl = rt->items[i].label ? rt->items[i].label : "";
            const char *pp  = rt->items[i].prefetch_path;
            ig_node_t row = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                            .gap = ig_rem(0.65f), .pad = ig_pad_xy_rem(0.65f, 0.40f),
                            .w = ig_pct(100.0f), .min_h = ig_rem(2.35f), .cursor = IG_CURSOR_POINTER },
                .style  = { .radius_rem = 0.42f },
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
                ig_node_t lhs = ig_build_row(ctx, &(ig_row_t){ .gap = ig_rem(0.50f), .align_y = IG_CENTER });
                ig_builder_push(ctx, lhs);
                if (rt->items[i].icon != IG_ICON_NONE) {
                    ig_build_icon(ctx, rt->items[i].icon, &(ig_icon_spec_t){
                        .size_rem = 1.0f, .fg_tok = IG_TOK_FG_SECONDARY,
                    });
                }
                ig_build_text(ctx, lbl, &(ig_text_t){
                    .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true,
                });
                ig_builder_pop(ctx);

                ig_node_t rhs = ig_build_row(ctx, &(ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_CENTER });
                ig_builder_push(ctx, rhs);
                if (rt->items[i].shortcut && rt->items[i].shortcut[0]) {
                    ig_build_text(ctx, rt->items[i].shortcut, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                        .monospace = true, .non_selectable = true,
                    });
                }
                rt->menu_checks[i] = ig_build_icon(ctx, IG_ICON_CHECK, &(ig_icon_spec_t){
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

/* ==================== 14. Selectable Syntax-Highlighted Code Block ==================== */

typedef struct {
    ig_alloc_t alloc;
    ig_node_t  scroll_box;
    ig_node_t  text_node;
    char       *code;
    ig_lang_t  lang;
    char        lang_name[32];
    bool        show_copy_toast;
} ig_cblk_rt_t;

static void ig_cblk_free(void *ud) {
    ig_cblk_rt_t *rt = (ig_cblk_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->code);
    ig_mem_free(&a, rt);
}

static void ig_cblk_sync(ig_ctx_t *ctx, void *ud) {
    ig_cblk_rt_t *rt = (ig_cblk_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (ig_node_is_alive(ctx, rt->scroll_box)) {
        ig_node_set_bg_tok(ctx, rt->scroll_box,
                           (tok && !tok->is_dark) ? IG_TOK_SURFACE_POPOVER : IG_TOK_SURFACE_BASE);
    }
    if (!rt->code || (rt->lang == IG_LANG_NONE && !rt->lang_name[0])) return;
    uint32_t len = (uint32_t)strlen(rt->code);
    ig_text_span_t spans[256];
    uint32_t total_sp = 0u;
    bool in_blk = false;
    uint32_t pos = 0u;
    while (pos < len && total_sp < 256u) {
        uint32_t ls = pos;
        while (pos < len && rt->code[pos] != '\n') pos++;
        uint32_t llen = pos - ls;
        if (llen > 0u) {
            uint32_t n = rt->lang_name[0]
                ? ig_syntax_highlight_line_by_name(tok, rt->lang_name, rt->code + ls, llen,
                                                    in_blk, &in_blk, spans + total_sp, 256u - total_sp)
                : ig_syntax_highlight_line(tok, rt->lang, rt->code + ls, llen,
                                            in_blk, &in_blk, spans + total_sp, 256u - total_sp);
            for (uint32_t i = 0u; i < n; i++) spans[total_sp + i].start += ls;
            total_sp += n;
        }
        if (pos < len && rt->code[pos] == '\n') pos++;
    }
    ig_node_set_text_spans(ctx, rt->text_node, spans, total_sp);
}

static void ig_cblk_copy(ig_ev_t *ev, void *ud) {
    ig_cblk_rt_t *rt = (ig_cblk_rt_t *)ud;
    if (rt && rt->code) {
        ig_clipboard_set(ev->ctx, rt->code, strlen(rt->code));
        if (rt->show_copy_toast) {
            ig_win_t w = !ig_win_is_null(ev->win) ? ev->win : find_win_handle_for_node(ev->ctx, rt->text_node);
            ig_toast_mgr_t *tm = ig_win_toasts(ev->ctx, w);
            if (tm) ig_toast_push(tm, "Copied to clipboard", IG_TONE_SUCCESS, 1800u);
        }
    }
}

ig_node_t ig_build_code_block_spec(ig_ctx_t *ctx, const ig_code_block_t *spec) {
    const char *code = (spec && spec->code) ? spec->code : "";
    ig_lang_t  lang = spec ? spec->lang : IG_LANG_NONE;
    const char *lname = (spec && spec->lang_name && spec->lang_name[0]) ? spec->lang_name : NULL;
    const char *a11y  = (spec && spec->a11y_label) ? spec->a11y_label
                      : ((spec && spec->title) ? spec->title : "Code snippet");
    bool show_copy    = (spec && (spec->copy_button || spec->show_copy_toast));

    ig_node_t box = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(0.0f), .gap = ig_px(0.0f),
                    .w = ig_pct(100.0f), .clip_overflow = true },
        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                    .inner_rim = 0.14f },
        .role   = IG_A11Y_ROLE_REGION, .a11y_label = a11y,
    });
    if (ig_node_is_null(box)) return box;

    ig_cblk_rt_t *rt = (ig_cblk_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_cblk_rt_t));
    if (!rt) return box;
    rt->alloc           = ctx->alloc;
    rt->code            = ig_strdup_alloc(&ctx->alloc, code);
    rt->lang            = lang;
    rt->show_copy_toast = spec ? spec->show_copy_toast : false;
    if (lname) snprintf(rt->lang_name, sizeof(rt->lang_name), "%s", lname);

    const char *hdr_title = (spec && spec->title && spec->title[0]) ? spec->title
                          : (lname ? lname
                          : (lang == IG_LANG_C11 ? "C11"
                          : (lang == IG_LANG_JSON ? "JSON"
                          : (lang == IG_LANG_SH ? "SH" : "TEXT"))));

    ig_builder_push(ctx, box);
    ig_node_t hdr = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                    .gap = ig_rem(0.45f), .wrap = true, .w = ig_pct(100.0f),
                    .pad = ig_pad_xy_rem(0.85f, 0.42f) },
        .style  = { .bg_tok = IG_TOK_NONE },
    });
    ig_builder_push(ctx, hdr);
    ig_build_text(ctx, hdr_title, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .overflow = IG_TEXT_ELLIPSIS });
    if (show_copy) {
        ig_node_t cbtn = ig_build_button(ctx, &(ig_btn_t){
            .label = "Copy", .icon = IG_ICON_COPY, .variant = IG_BTN_SURFACE, .on_click = ig_cblk_copy, .ud = rt,
        });
        uint32_t cbidx = 0u;
        if (ig_node_resolve(ctx, cbtn, &cbidx)) {
            ig_layout_in_t cli = *ig_node_get_layout(ctx, cbtn);
            cli.pad         = ig_pad_xy_rem(0.55f, 0.20f);
            cli.min_h       = ig_rem(2.05f);
            cli.flex_shrink = 0.0f;
            ig_node_set_layout(ctx, cbtn, &cli);
            ig_node_t clbl = ig_node_last_child(ctx, cbtn);
            if (ig_node_is_alive(ctx, clbl) && ig_node_kind(ctx, clbl) == IG_NODE_TEXT) {
                ig_node_set_text_style(ctx, clbl, IG_TYPE_SMALL, IG_TOK_FG_PRIMARY,
                                        ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), false);
            }
        }
    }
    ig_builder_pop(ctx);

    /* Crisp single bottom hairline separating code header from recessed buffer */
    (void)ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
        .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
    });

    ig_node_t sc = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_pct(100.0f), .pad = ig_pad_trbl_rem(0.60f, 0.75f, 0.85f, 0.75f),
                    .scroll_x = true, .clip_overflow = true, .auto_gutter = true },
        .style  = { .bg_tok = ctx->tokens.is_dark ? IG_TOK_SURFACE_BASE : IG_TOK_SURFACE_POPOVER },
    });
    rt->scroll_box = sc;
    ig_builder_push(ctx, sc);
    rt->text_node = ig_build_text(ctx, rt->code, &(ig_text_t){
        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true, .selectable = true,
    });
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    ig_on_cleanup(ctx, ig_cblk_free, rt);
    ig_effect_create(ctx, ig_cblk_sync, rt);
    ctx->build_last = rt->text_node;
    return rt->text_node;
}

ig_node_t ig_build_code_block(ig_ctx_t *ctx, const char *code, ig_lang_t lang, const char *a11y_label) {
    ig_code_block_t spec;
    memset(&spec, 0, sizeof(spec));
    spec.code        = code;
    spec.lang        = lang;
    spec.a11y_label  = a11y_label;
    spec.copy_button = true;
    return ig_build_code_block_spec(ctx, &spec);
}

/* ==================== 14b. Shell Command Terminal Bar (IG_SHELL_CMD) ==================== */

typedef struct {
    ig_alloc_t alloc;
    ig_ctx_t  *ctx;
    ig_scope_t owner_scope;
    ig_node_t  text_node;
    ig_node_t  copy_icon;
    ig_timer_t reset_timer;
    char       *cmd;
    bool        show_copy_toast;
} ig_shell_cmd_rt_t;

static void ig_shell_cmd_free(void *ud) {
    ig_shell_cmd_rt_t *rt = (ig_shell_cmd_rt_t *)ud;
    if (!rt) return;
    if (rt->ctx && !ig_timer_is_null(rt->reset_timer)) {
        ig_timer_cancel(rt->ctx, rt->reset_timer);
        rt->reset_timer = IG_TIMER_NULL;
    }
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->cmd);
    ig_mem_free(&a, rt);
}

static void ig_shell_cmd_sync(ig_ctx_t *ctx, void *ud) {
    ig_shell_cmd_rt_t *rt = (ig_shell_cmd_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    if (!rt || !rt->cmd || !ig_node_is_alive(ctx, rt->text_node)) return;
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    uint32_t len = (uint32_t)strlen(rt->cmd);
    if (len == 0u) return;
    ig_text_span_t spans[96];
    uint32_t n = ig_syntax_highlight_line_by_name(tok, "sh", rt->cmd, len, false, NULL, spans, 96u);
    ig_node_set_text_spans(ctx, rt->text_node, spans, n);
}

static void ig_shell_cmd_reset_icon(ig_ctx_t *ctx, void *ud) {
    ig_shell_cmd_rt_t *rt = (ig_shell_cmd_rt_t *)ud;
    if (!rt) return;
    rt->reset_timer = IG_TIMER_NULL;
    if (ig_node_is_alive(ctx, rt->copy_icon)) {
        ig_node_set_icon(ctx, rt->copy_icon, IG_ICON_COPY, 0.95f,
                          IG_TOK_FG_SECONDARY, ig_rgba(0.0f, 0.0f, 0.0f, 0.0f));
    }
}

static void ig_shell_cmd_on_copy(ig_ev_t *ev, void *ud) {
    ig_shell_cmd_rt_t *rt = (ig_shell_cmd_rt_t *)ud;
    if (!ev || !ev->ctx || !rt || !rt->cmd) return;
    ig_clipboard_set(ev->ctx, rt->cmd, strlen(rt->cmd));
    if (ig_node_is_alive(ev->ctx, rt->copy_icon)) {
        ig_node_set_icon(ev->ctx, rt->copy_icon, IG_ICON_CHECK, 0.95f,
                          IG_TOK_SUCCESS_FG, ig_rgba(0.0f, 0.0f, 0.0f, 0.0f));
    }
    if (!ig_timer_is_null(rt->reset_timer)) {
        ig_timer_cancel(ev->ctx, rt->reset_timer);
        rt->reset_timer = IG_TIMER_NULL;
    }
    bool pushed = false;
    if (ig_scope_is_alive(ev->ctx, rt->owner_scope)) {
        ig_scope_push(ev->ctx, rt->owner_scope);
        pushed = true;
    }
    rt->reset_timer = ig_timer_after(ev->ctx, 1600u, ig_shell_cmd_reset_icon, rt);
    if (pushed) ig_scope_pop(ev->ctx);

    if (rt->show_copy_toast) {
        ig_win_t w = !ig_win_is_null(ev->win) ? ev->win : find_win_handle_for_node(ev->ctx, rt->text_node);
        ig_toast_mgr_t *tm = ig_win_toasts(ev->ctx, w);
        if (tm) ig_toast_push(tm, "Command copied to clipboard", IG_TONE_SUCCESS, 1600u);
    }
}

ig_node_t ig_build_shell_cmd(ig_ctx_t *ctx, const ig_shell_cmd_t *spec) {
    const char *cmd    = (spec && spec->cmd) ? spec->cmd : "";
    const char *desc   = (spec && spec->desc && spec->desc[0]) ? spec->desc : NULL;
    const char *prompt = (spec && spec->prompt && spec->prompt[0]) ? spec->prompt : "$";

    char default_copy_a11y[128];
    snprintf(default_copy_a11y, sizeof(default_copy_a11y), "Copy command: %.100s", cmd);
    const char *copy_a11y = (spec && spec->a11y_label && spec->a11y_label[0])
                          ? spec->a11y_label : default_copy_a11y;

    ig_shell_cmd_rt_t *rt = (ig_shell_cmd_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_shell_cmd_rt_t));
    if (!rt) return IG_NODE_NULL;
    rt->alloc           = ctx->alloc;
    rt->ctx             = ctx;
    rt->owner_scope     = ig_scope_current(ctx);
    rt->cmd             = ig_strdup_alloc(&ctx->alloc, cmd);
    rt->show_copy_toast = spec ? spec->show_copy_toast : false;

    ig_node_t outer = IG_NODE_NULL;
    if (desc) {
        outer = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.45f),
                        .pad = ig_pad_xy_rem(0.75f, 0.60f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                        .inner_rim = 0.14f },
        });
        if (ig_node_is_null(outer)) {
            ig_shell_cmd_free(rt);
            return IG_NODE_NULL;
        }
        ig_builder_push(ctx, outer);
    }

    ig_color_tok_t bar_bg = desc ? IG_TOK_SURFACE_BASE : IG_TOK_SURFACE_CARD;
    ig_color_tok_t bar_bd = desc ? IG_TOK_BORDER_SUBTLE : IG_TOK_NONE;
    ig_node_t bar = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.40f),
                    .pad = ig_pad_trbl_rem(0.22f, 0.30f, 0.22f, 0.65f), .w = ig_pct(100.0f) },
        .style  = { .bg_tok = bar_bg,
                    .border_tok = bar_bd,
                    .border_w = desc ? 1.0f : 0.0f,
                    .radius_rem = desc ? 0.35f : 0.65f,
                    .elev = desc ? IG_ELEV_0 : IG_ELEV_1,
                    .inner_rim = desc ? 0.0f : 0.14f },
        .role   = IG_A11Y_ROLE_REGION, .a11y_label = cmd[0] ? cmd : "Shell command",
    });
    if (ig_node_is_null(bar)) {
        if (desc) ig_builder_pop(ctx);
        ig_shell_cmd_free(rt);
        return IG_NODE_NULL;
    }

    ig_builder_push(ctx, bar);

    ig_node_t p_node = ig_build_text(ctx, prompt, &(ig_text_t){
        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_TERTIARY,
        .monospace = true, .no_shrink = true,
    });
    ig_node_set_pointer_events(ctx, p_node, IG_PE_NONE);

    ig_node_t sc = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_grow(1.0f), .min_w = ig_px(0.0f),
                    .pad = ig_pad_xy_rem(0.0f, 0.62f),
                    .scroll_x = true, .clip_overflow = true },
    });
    ig_builder_push(ctx, sc);
    rt->text_node = ig_build_text(ctx, rt->cmd ? rt->cmd : "", &(ig_text_t){
        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_PRIMARY,
        .monospace = true, .selectable = true, .no_shrink = true,
    });
    ig_builder_pop(ctx);

    ig_node_t cbtn = ig_build_button(ctx, &(ig_btn_t){
        .a11y_label = copy_a11y,
        .variant    = IG_BTN_GHOST,
        .on_click   = ig_shell_cmd_on_copy,
        .ud         = rt,
    });
    if (!ig_node_is_null(cbtn)) {
        uint32_t cbidx = 0u;
        if (ig_node_resolve(ctx, cbtn, &cbidx)) {
            ctx->nodes.layout_hot[cbidx].flex_shrink = 0.0f;
            ig_lh_set_pad(&ctx->nodes.layout_hot[cbidx], ig_pad_rem(0.32f));
            ig_layout_ext_t *clx = ig_node_layout_ext_ensure(ctx, cbidx);
            if (clx) {
                clx->min_w = ig_rem(2.15f);
                clx->min_h = ig_rem(2.15f);
            }
        }
        ig_builder_push(ctx, cbtn);
        rt->copy_icon = ig_build_icon(ctx, IG_ICON_COPY, &(ig_icon_spec_t){
            .size_rem = 0.95f, .fg_tok = IG_TOK_FG_SECONDARY,
        });
        ig_node_set_pointer_events(ctx, rt->copy_icon, IG_PE_NONE);
        ig_builder_pop(ctx);
    }

    ig_builder_pop(ctx); /* bar */

    if (desc) {
        ig_build_text(ctx, desc, &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
        });
        ig_builder_pop(ctx); /* outer */
    }

    ig_on_cleanup(ctx, ig_shell_cmd_free, rt);
    ig_effect_create(ctx, ig_shell_cmd_sync, rt);

    ig_node_t root_ret = desc ? outer : bar;
    ctx->build_last = root_ret;
    return root_ret;
}

/* ==================== 15. Resizable Split Panes (H & V) ==================== */

typedef struct {
    ig_alloc_t alloc;
    ig_node_t  container;
    ig_node_t  pane_a;
    ig_node_t  handle;
    ig_node_t  pane_b;
    ig_sig_t   ratio;
    bool        vertical;
    float       def_ratio;
    float       min_ratio;
    float       max_ratio;
} ig_split_rt_t;

static void ig_split_free(void *ud) {
    ig_split_rt_t *rt = (ig_split_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt);
}

static void ig_split_sync(ig_ctx_t *ctx, void *ud) {
    ig_split_rt_t *rt = (ig_split_rt_t *)ud;
    float r = ig_clampf(ig_sig_get_f32(ctx, rt->ratio), rt->min_ratio, rt->max_ratio);
    uint32_t aidx = 0u, bidx = 0u;
    if (ig_node_resolve(ctx, rt->pane_a, &aidx) && ig_node_resolve(ctx, rt->pane_b, &bidx)) {
        ctx->nodes.layout_hot[aidx].flex_grow = r;
        ctx->nodes.layout_hot[bidx].flex_grow = 1.0f - r;
        if (rt->vertical) {
            ig_lh_set_h(&ctx->nodes.layout_hot[aidx], ig_grow(r));
            ig_lh_set_h(&ctx->nodes.layout_hot[bidx], ig_grow(1.0f - r));
        } else {
            ig_lh_set_w(&ctx->nodes.layout_hot[aidx], ig_grow(r));
            ig_lh_set_w(&ctx->nodes.layout_hot[bidx], ig_grow(1.0f - r));
        }
        ig_node_mark_dirty(ctx, rt->container, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
    ig_a11y_set_value_range(ctx, rt->handle, r, rt->min_ratio, rt->max_ratio);
}

static void ig_split_apply_ptr(ig_ev_t *ev, ig_split_rt_t *rt) {
    ig_rect_t cr = ig_node_rect(ev->ctx, rt->container);
    float span = rt->vertical ? cr.h : cr.w;
    if (span <= 1.0f) return;
    float rel = rt->vertical ? (ev->y - cr.y) : (ev->x - cr.x);
    float r = ig_clampf(rel / span, rt->min_ratio, rt->max_ratio);
    ig_sig_set_f32(ev->ctx, rt->ratio, r);
}

static void ig_split_down(ig_ev_t *ev, void *ud) {
    ig_split_rt_t *rt = (ig_split_rt_t *)ud;
    if (ev->button != 0u) return;
    ig_pointer_capture(ev->ctx, rt->handle);
    ig_split_apply_ptr(ev, rt);
}

static void ig_split_move(ig_ev_t *ev, void *ud) {
    ig_split_rt_t *rt = (ig_split_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->handle)) {
        ig_split_apply_ptr(ev, rt);
    }
}

static void ig_split_up(ig_ev_t *ev, void *ud) {
    ig_split_rt_t *rt = (ig_split_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->handle)) {
        ig_pointer_release(ev->ctx);
    }
}

static void ig_split_dbl(ig_ev_t *ev, void *ud) {
    ig_split_rt_t *rt = (ig_split_rt_t *)ud;
    ig_sig_set_f32(ev->ctx, rt->ratio, rt->def_ratio);
}

static void ig_split_key(ig_ev_t *ev, void *ud) {
    ig_split_rt_t *rt = (ig_split_rt_t *)ud;
    float cur = ig_sig_get_f32(ev->ctx, rt->ratio);
    float nxt = cur;
    if ((!rt->vertical && ev->key == IG_KEY_LEFT) || (rt->vertical && ev->key == IG_KEY_UP))       nxt = cur - 0.05f;
    else if ((!rt->vertical && ev->key == IG_KEY_RIGHT) || (rt->vertical && ev->key == IG_KEY_DOWN)) nxt = cur + 0.05f;
    else if (ev->key == IG_KEY_HOME) nxt = rt->min_ratio;
    else if (ev->key == IG_KEY_END)  nxt = rt->max_ratio;
    else if (ev->key == IG_KEY_ENTER) nxt = rt->def_ratio;
    else return;
    ig_sig_set_f32(ev->ctx, rt->ratio, ig_clampf(nxt, rt->min_ratio, rt->max_ratio));
    ev->prevent_default = true;
}

ig_split_nodes_t ig_build_split_pane(ig_ctx_t *ctx, const ig_split_pane_t *spec) {
    ig_split_nodes_t out = { IG_NODE_NULL, IG_NODE_NULL, IG_NODE_NULL, IG_NODE_NULL };
    bool vert = spec ? spec->vertical : false;
    out.container = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir  = vert ? IG_DIR_COL : IG_DIR_ROW,
            .fill = spec ? spec->fill : false,
            .w    = (spec && spec->w.unit != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
            .h    = (spec && spec->h.unit != IG_LEN_AUTO) ? spec->h
                  : ((spec && spec->fill) ? ig_grow(1.0f) : ig_rem(14.0f)),
        },
    });
    if (ig_node_is_null(out.container)) return out;

    ig_builder_push(ctx, out.container);
    out.pane_a = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .w = vert ? ig_pct(100.0f) : ig_grow(0.5f),
                    .h = vert ? ig_grow(0.5f) : ig_pct(100.0f) },
    });
    /* Sash handle: >= 24px target width/height or 2.15rem? Keep sleek visual rail inside 2.05rem/24px hit sash! */
    out.handle = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = vert ? IG_DIR_ROW : IG_DIR_COL, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .w = vert ? ig_pct(100.0f) : ig_rem(2.15f),
                    .h = vert ? ig_rem(2.15f)  : ig_pct(100.0f),
                    .min_w = ig_rem(2.15f), .min_h = ig_rem(2.15f) },
        .role   = IG_A11Y_ROLE_SEPARATOR,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label : "Split pane divider",
    });
    uint32_t hidx = 0u;
    if (ig_node_resolve(ctx, out.handle, &hidx)) {
        ctx->nodes.style_hot[hidx].cursor = (uint8_t)(vert ? IG_CURSOR_NS_RESIZE : IG_CURSOR_EW_RESIZE);
    }
    ig_a11y_set_states(ctx, out.handle, IG_A11Y_STATE_FOCUSABLE, true);
    /* Visual grip rail inside hit sash */
    ig_builder_push(ctx, out.handle);
    ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = vert ? ig_rem(3.0f) : ig_px(3.0f), .h = vert ? ig_px(3.0f) : ig_rem(3.0f) },
        .style  = { .bg_tok = IG_TOK_BORDER_STRONG, .radius_rem = 0.2f },
    });
    ig_builder_pop(ctx);

    out.pane_b = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .w = vert ? ig_pct(100.0f) : ig_grow(0.5f),
                    .h = vert ? ig_grow(0.5f) : ig_pct(100.0f) },
    });
    ig_builder_pop(ctx);

    /* Ensure panes clip overflow cleanly */
    uint32_t ai = 0u, bi = 0u;
    if (ig_node_resolve(ctx, out.pane_a, &ai)) ctx->nodes.layout_hot[ai].flags |= IG_LH_CLIP_OVERFLOW;
    if (ig_node_resolve(ctx, out.pane_b, &bi)) ctx->nodes.layout_hot[bi].flags |= IG_LH_CLIP_OVERFLOW;

    ig_split_rt_t *rt = (ig_split_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_split_rt_t));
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
        rt->ratio     = (spec && !ig_sig_is_null(spec->ratio)) ? spec->ratio : ig_sig_f32(ctx, rt->def_ratio);
        ig_on_cleanup(ctx, ig_split_free, rt);
        ig_effect_create(ctx, ig_split_sync, rt);
        ig_node_on(ctx, out.handle, IG_EV_POINTER_DOWN, false, ig_split_down, rt);
        ig_node_on(ctx, out.handle, IG_EV_POINTER_MOVE, false, ig_split_move, rt);
        ig_node_on(ctx, out.handle, IG_EV_POINTER_UP,   false, ig_split_up,   rt);
        ig_node_on(ctx, out.handle, IG_EV_DBLCLICK,     false, ig_split_dbl,  rt);
        ig_node_on(ctx, out.handle, IG_EV_KEY_DOWN,     false, ig_split_key,  rt);
    }
    ctx->build_last = out.container;
    return out;
}

/* ==================== 16. Key-Value Row ==================== */

ig_node_t ig_build_kv_row(ig_ctx_t *ctx, const ig_kv_row_t *spec) {
    ig_node_t row = ig_build_row(ctx, &(ig_row_t){
        .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.55f),
        .wrap = true, .pad = ig_pad_xy_rem(0.25f, 0.25f), .w = ig_pct(100.0f),
    });
    if (!spec || ig_node_is_null(row)) return row;
    ig_builder_push(ctx, row);
    ig_build_text(ctx, spec->key ? spec->key : "", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
    ig_text_t vt = { .role = IG_TYPE_BODY, .fg_tok = tone_fg_tok(spec->tone), .wrap = true, .selectable = spec->selectable };
    if (!ig_sig_is_null(spec->value_sig)) ig_build_text_bind(ctx, spec->value_sig, &vt);
    else                                   ig_build_text(ctx, spec->value ? spec->value : "", &vt);
    ig_builder_pop(ctx);
    ctx->build_last = row;
    return row;
}

/* ==================== 17. Selectable / Sortable Data Table ==================== */

typedef struct ig_table_rt {
    ig_alloc_t          alloc;
    ig_ctx_t           *ctx;
    ig_node_t           tbl_node;
    ig_scope_t          owner_scope;
    struct ig_table_rt *next;
    uint32_t            col_count;
    uint32_t            row_count;
    bool                interactive_rows;
    int32_t             hover_vr;
    char              **cells;
    ig_sig_t           *cell_sigs;
    ig_effect_t        *cell_effs;
    const char       *(*cell_str_fn)(ig_ctx_t *ctx, const struct ig_table_rt *rt, uint32_t orig_row, uint32_t col);
    uint32_t           *order;
    ig_node_t          *hdr_btns;
    ig_node_t          *hdr_icons;
    ig_node_t          *row_nodes;
    ig_node_t          *cell_nodes;
    ig_sig_t            sel_sig;
    ig_sig_t            sort_col_sig;
    ig_sig_t            sort_asc_sig;
    void              (*on_select)(ig_ctx_t *ctx, int32_t orig_row, void *ud);
    void               *ud;
} ig_table_rt_t;

typedef struct {
    ig_table_rt_t *rt;
    uint32_t       orig_row;
    uint32_t       col;
} ig_tbl_cell_ud_t;

typedef struct {
    ig_alloc_t     alloc;
    ig_table_rt_t *rt;
    uint32_t        idx;
} ig_tbl_ud_t;

static void ig_table_free(void *ud) {
    ig_table_rt_t *rt = (ig_table_rt_t *)ud;
    if (!rt) return;
    if (rt->ctx) {
        ig_table_rt_t **pp = (ig_table_rt_t **)&rt->ctx->table_head;
        while (*pp) {
            if (*pp == rt) { *pp = rt->next; break; }
            pp = &(*pp)->next;
        }
    }
    ig_alloc_t a = rt->alloc;
    for (uint32_t i = 0u; i < rt->row_count * rt->col_count; i++) ig_mem_free(&a, rt->cells[i]);
    ig_mem_free(&a, rt->cells);
    ig_mem_free(&a, rt->cell_sigs);
    ig_mem_free(&a, rt->cell_effs);
    ig_mem_free(&a, rt->order);
    ig_mem_free(&a, rt->hdr_btns);
    ig_mem_free(&a, rt->hdr_icons);
    ig_mem_free(&a, rt->row_nodes);
    ig_mem_free(&a, rt->cell_nodes);
    ig_mem_free(&a, rt);
}

static const char *ig_table_cell_str_untracked(ig_ctx_t *ctx, const ig_table_rt_t *rt,
                                               uint32_t orig_row, uint32_t col) {
    uint32_t flat = orig_row * rt->col_count + col;
    if (rt->cell_sigs && !ig_sig_is_null(rt->cell_sigs[flat])) {
        ig_untrack_begin(ctx);
        const char *s = ig_sig_get_str(ctx, rt->cell_sigs[flat]);
        ig_untrack_end(ctx);
        return s ? s : "";
    }
    return (rt->cells && rt->cells[flat]) ? rt->cells[flat] : "";
}

static void ig_table_cell_sig_sync(ig_ctx_t *ctx, void *ud) {
    ig_tbl_cell_ud_t *cu = (ig_tbl_cell_ud_t *)ud;
    if (!cu || !cu->rt) return;
    ig_table_rt_t *rt = cu->rt;
    uint32_t flat = cu->orig_row * rt->col_count + cu->col;
    if (!rt->cell_sigs || ig_sig_is_null(rt->cell_sigs[flat])) return;
    const char *txt = ig_sig_get_str(ctx, rt->cell_sigs[flat]);
    /* Find current visual row corresponding to orig_row (handles sorted tables) */
    uint32_t vr = cu->orig_row;
    for (uint32_t i = 0u; i < rt->row_count; i++) {
        if (rt->order[i] == cu->orig_row) { vr = i; break; }
    }
    if (vr < rt->row_count) {
        ig_node_t tn = rt->cell_nodes[vr * rt->col_count + cu->col];
        if (ig_node_is_alive(ctx, tn)) {
            ig_node_set_text(ctx, tn, txt ? txt : "");
        }
    }
}

static bool ig_table_wire_cell_sig(ig_ctx_t *ctx, ig_table_rt_t *rt,
                                   uint32_t orig_row, uint32_t col, ig_sig_t str_sig) {
    if (!ctx || !rt || orig_row >= rt->row_count || col >= rt->col_count) return false;
    uint32_t total = rt->row_count * rt->col_count;
    if (!rt->cell_sigs) {
        rt->cell_sigs = (ig_sig_t *)ig_mem_calloc(&rt->alloc, total, sizeof(ig_sig_t));
        if (!rt->cell_sigs) return false;
    }
    if (!rt->cell_effs) {
        rt->cell_effs = (ig_effect_t *)ig_mem_calloc(&rt->alloc, total, sizeof(ig_effect_t));
        if (!rt->cell_effs) return false;
    }
    uint32_t flat = orig_row * rt->col_count + col;
    if (!ig_effect_is_null(rt->cell_effs[flat])) {
        ig_effect_dispose(ctx, rt->cell_effs[flat]);
        rt->cell_effs[flat] = IG_EFFECT_NULL;
    }
    rt->cell_sigs[flat] = str_sig;
    rt->cell_str_fn     = ig_table_cell_str_untracked;
    if (ig_sig_is_null(str_sig)) return true;

    /* Enable paint-only fixed_box fast path on every visual row cell in this column */
    for (uint32_t vr = 0u; vr < rt->row_count; vr++) {
        ig_node_t tn = rt->cell_nodes[vr * rt->col_count + col];
        uint32_t tidx = 0u;
        if (ig_node_resolve(ctx, tn, &tidx)) {
            ig_node_set_text_fixed_box(ctx, tn, true);
            ig_lh_set_w(&ctx->nodes.layout_hot[tidx], ig_pct(100.0f));
            ig_node_mark_dirty(ctx, tn, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
        }
    }

    ig_scope_push(ctx, rt->owner_scope);
    ig_tbl_cell_ud_t *cu = (ig_tbl_cell_ud_t *)ig_scope_alloc(ctx, sizeof(ig_tbl_cell_ud_t));
    if (cu) {
        cu->rt       = rt;
        cu->orig_row = orig_row;
        cu->col      = col;
        rt->cell_effs[flat] = ig_effect_create(ctx, ig_table_cell_sig_sync, cu);
    }
    ig_scope_pop(ctx);
    return cu != NULL;
}

bool ig_table_set_cell_sig(ig_ctx_t *ctx, ig_node_t table_node,
                           uint32_t orig_row, uint32_t col, ig_sig_t str_sig) {
    if (!ctx || !ig_node_is_alive(ctx, table_node)) return false;
    for (ig_table_rt_t *rt = (ig_table_rt_t *)ctx->table_head; rt; rt = rt->next) {
        if (ig_node_eq(rt->tbl_node, table_node)) {
            return ig_table_wire_cell_sig(ctx, rt, orig_row, col, str_sig);
        }
    }
    return false;
}

static void ig_tbl_ud_free(void *ud) {
    ig_tbl_ud_t *u = (ig_tbl_ud_t *)ud;
    if (!u) return;
    ig_alloc_t a = u->alloc;
    ig_mem_free(&a, u);
}

static void ig_table_paint_row_bg(ig_ctx_t *ctx, ig_table_rt_t *rt, uint32_t vr, bool is_sel) {
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!tok || vr >= rt->row_count) return;
    if (is_sel) {
        ig_node_set_bg_tok(ctx, rt->row_nodes[vr], IG_TOK_SURFACE_TINTED);
    } else if (rt->interactive_rows && (int32_t)vr == rt->hover_vr) {
        ig_node_set_bg_color(ctx, rt->row_nodes[vr],
                              ig_rgba_a(tok->surface_elevated, tok->is_dark ? 0.72f : 0.78f));
    } else if ((vr & 1u) != 0u) {
        ig_node_set_bg_color(ctx, rt->row_nodes[vr],
                              ig_rgba_a(tok->surface_elevated, tok->is_dark ? 0.34f : 0.42f));
    } else {
        ig_node_set_bg_tok(ctx, rt->row_nodes[vr], IG_TOK_NONE);
    }
}

static bool ig_table_parse_metric(const char *s, double *out_val, int *out_dim) {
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

static int ig_table_compare_cells(const char *a, const char *b) {
    const char *sa = a ? a : "";
    const char *sb = b ? b : "";
    double va = 0.0, vb = 0.0;
    int da = 0, db = 0;
    if (ig_table_parse_metric(sa, &va, &da) && ig_table_parse_metric(sb, &vb, &db) && da == db) {
        if (va < vb) return -1;
        if (va > vb) return 1;
        return 0;
    }
    return strcmp(sa, sb);
}

static void ig_table_sync(ig_ctx_t *ctx, void *ud) {
    ig_table_rt_t *rt = (ig_table_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    int32_t scol = ig_sig_get_i32(ctx, rt->sort_col_sig);
    bool    sasc = ig_sig_get_bool(ctx, rt->sort_asc_sig);
    int32_t sel  = ig_sig_get_i32(ctx, rt->sel_sig);

    for (uint32_t r = 0u; r < rt->row_count; r++) rt->order[r] = r;
    if (scol >= 0 && (uint32_t)scol < rt->col_count) {
        for (uint32_t i = 1u; i < rt->row_count; i++) {
            uint32_t key = rt->order[i];
            const char *ks = rt->cell_str_fn ? rt->cell_str_fn(ctx, rt, key, (uint32_t)scol)
                                             : rt->cells[key * rt->col_count + (uint32_t)scol];
            uint32_t j = i;
            while (j > 0u) {
                uint32_t prev = rt->order[j - 1u];
                const char *ps = rt->cell_str_fn ? rt->cell_str_fn(ctx, rt, prev, (uint32_t)scol)
                                                 : rt->cells[prev * rt->col_count + (uint32_t)scol];
                int cmp = ig_table_compare_cells(ps, ks);
                if (sasc ? (cmp <= 0) : (cmp >= 0)) break;
                rt->order[j] = rt->order[j - 1u];
                j--;
            }
            rt->order[j] = key;
        }
    }

    for (uint32_t c = 0u; c < rt->col_count; c++) {
        if (ig_node_is_alive(ctx, rt->hdr_icons[c])) {
            bool active = ((int32_t)c == scol);
            ig_node_set_display(ctx, rt->hdr_icons[c], active ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
            if (active) {
                ig_node_set_icon(ctx, rt->hdr_icons[c],
                                  sasc ? IG_ICON_CHEVRON_UP : IG_ICON_CHEVRON_DOWN,
                                  0.85f, IG_TOK_ACCENT_FG, ig_rgba(0, 0, 0, 0));
            }
        }
    }

    for (uint32_t vr = 0u; vr < rt->row_count; vr++) {
        uint32_t orig = rt->order[vr];
        bool is_sel = rt->interactive_rows && ((int32_t)orig == sel);
        ig_table_paint_row_bg(ctx, rt, vr, is_sel);
        ig_a11y_set_states(ctx, rt->row_nodes[vr], IG_A11Y_STATE_SELECTED, is_sel);
        if (rt->interactive_rows && rt->col_count > 0u) {
            const char *c0 = rt->cell_str_fn ? rt->cell_str_fn(ctx, rt, orig, 0u)
                                             : rt->cells[orig * rt->col_count + 0u];
            const char *c1 = (rt->col_count > 1u)
                           ? (rt->cell_str_fn ? rt->cell_str_fn(ctx, rt, orig, 1u)
                                              : rt->cells[orig * rt->col_count + 1u])
                           : NULL;
            char row_lbl[160];
            if (c0 && c0[0] && c1 && c1[0]) {
                snprintf(row_lbl, sizeof(row_lbl), "%.72s %.72s", c0, c1);
            } else if (c0 && c0[0]) {
                snprintf(row_lbl, sizeof(row_lbl), "%.144s", c0);
            } else {
                snprintf(row_lbl, sizeof(row_lbl), "Row %u", vr + 1u);
            }
            ig_a11y_set_label(ctx, rt->row_nodes[vr], row_lbl);
        }
        for (uint32_t c = 0u; c < rt->col_count; c++) {
            const char *txt = rt->cell_str_fn ? rt->cell_str_fn(ctx, rt, orig, c)
                                              : rt->cells[orig * rt->col_count + c];
            ig_node_set_text(ctx, rt->cell_nodes[vr * rt->col_count + c], txt ? txt : "");
        }
    }
}

static void ig_table_hdr_click(ig_ev_t *ev, void *ud) {
    ig_tbl_ud_t *u = (ig_tbl_ud_t *)ud;
    int32_t cur = ig_sig_get_i32(ev->ctx, u->rt->sort_col_sig);
    if (cur == (int32_t)u->idx) {
        ig_sig_set_bool(ev->ctx, u->rt->sort_asc_sig, !ig_sig_get_bool(ev->ctx, u->rt->sort_asc_sig));
    } else {
        IG_BATCH(ev->ctx) {
            ig_sig_set_i32(ev->ctx, u->rt->sort_col_sig, (int32_t)u->idx);
            ig_sig_set_bool(ev->ctx, u->rt->sort_asc_sig, true);
        }
    }
}

static void ig_table_hdr_key(ig_ev_t *ev, void *ud) {
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        ig_table_hdr_click(ev, ud);
        ev->prevent_default = true;
    }
}

static void ig_table_hdr_enter(ig_ev_t *ev, void *ud) {
    ig_tbl_ud_t *u = (ig_tbl_ud_t *)ud;
    if (!u || !u->rt || u->idx >= u->rt->col_count) return;
    ig_node_set_bg_tok(ev->ctx, u->rt->hdr_btns[u->idx], IG_TOK_SURFACE_HOVER);
}

static void ig_table_hdr_leave(ig_ev_t *ev, void *ud) {
    ig_tbl_ud_t *u = (ig_tbl_ud_t *)ud;
    if (!u || !u->rt || u->idx >= u->rt->col_count) return;
    ig_node_set_bg_tok(ev->ctx, u->rt->hdr_btns[u->idx], IG_TOK_NONE);
}

static void ig_table_row_enter(ig_ev_t *ev, void *ud) {
    ig_tbl_ud_t *u = (ig_tbl_ud_t *)ud;
    if (!u || !u->rt || !u->rt->interactive_rows || u->idx >= u->rt->row_count) return;
    u->rt->hover_vr = (int32_t)u->idx;
    int32_t sel = ig_sig_get_i32(ev->ctx, u->rt->sel_sig);
    bool is_sel = ((int32_t)u->rt->order[u->idx] == sel);
    ig_table_paint_row_bg(ev->ctx, u->rt, u->idx, is_sel);
}

static void ig_table_row_leave(ig_ev_t *ev, void *ud) {
    ig_tbl_ud_t *u = (ig_tbl_ud_t *)ud;
    if (!u || !u->rt || !u->rt->interactive_rows || u->idx >= u->rt->row_count) return;
    if (u->rt->hover_vr == (int32_t)u->idx) u->rt->hover_vr = -1;
    int32_t sel = ig_sig_get_i32(ev->ctx, u->rt->sel_sig);
    bool is_sel = ((int32_t)u->rt->order[u->idx] == sel);
    ig_table_paint_row_bg(ev->ctx, u->rt, u->idx, is_sel);
}

static void ig_table_row_click(ig_ev_t *ev, void *ud) {
    ig_tbl_ud_t *u = (ig_tbl_ud_t *)ud;
    if (u->idx >= u->rt->row_count) return;
    int32_t orig = (int32_t)u->rt->order[u->idx];
    ig_node_t row_node = u->rt->row_nodes[u->idx];
    void (*on_select)(ig_ctx_t *, int32_t, void *) = u->rt->on_select;
    void *cb_ud = u->rt->ud;
    ig_sig_set_i32(ev->ctx, u->rt->sel_sig, orig);
    if (on_select && ig_node_is_alive(ev->ctx, row_node)) on_select(ev->ctx, orig, cb_ud);
}

static void ig_table_row_key(ig_ev_t *ev, void *ud) {
    ig_tbl_ud_t *u = (ig_tbl_ud_t *)ud;
    if (u->rt->row_count == 0u) return;
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        if (u->idx < u->rt->row_count) {
            int32_t orig = (int32_t)u->rt->order[u->idx];
            ig_node_t row_node = u->rt->row_nodes[u->idx];
            void (*on_select)(ig_ctx_t *, int32_t, void *) = u->rt->on_select;
            void *cb_ud = u->rt->ud;
            ev->prevent_default = true;
            ig_sig_set_i32(ev->ctx, u->rt->sel_sig, orig);
            if (on_select && ig_node_is_alive(ev->ctx, row_node)) on_select(ev->ctx, orig, cb_ud);
        }
        return;
    }
    int32_t nxt = (int32_t)u->idx;
    if (ev->key == IG_KEY_DOWN)      nxt = (nxt + 1 < (int32_t)u->rt->row_count) ? (nxt + 1) : nxt;
    else if (ev->key == IG_KEY_UP)   nxt = (nxt > 0) ? (nxt - 1) : 0;
    else if (ev->key == IG_KEY_HOME) nxt = 0;
    else if (ev->key == IG_KEY_END)  nxt = (int32_t)u->rt->row_count - 1;
    else return;
    int32_t orig = (int32_t)u->rt->order[nxt];
    ig_node_t target_row = u->rt->row_nodes[nxt];
    void (*on_select)(ig_ctx_t *, int32_t, void *) = u->rt->on_select;
    void *cb_ud = u->rt->ud;
    ev->prevent_default = true;
    ig_sig_set_i32(ev->ctx, u->rt->sel_sig, orig);
    if (ig_node_is_alive(ev->ctx, target_row)) {
        ig_focus_set(ev->ctx, target_row);
    }
    if (on_select && ig_node_is_alive(ev->ctx, target_row)) on_select(ev->ctx, orig, cb_ud);
}

ig_node_t ig_build_table_plain_(ig_ctx_t *ctx, const ig_table_t *spec) {
    ig_node_t tbl = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f) },
        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.70f, .elev = IG_ELEV_1,
                    .inner_rim = 0.14f },
        .role   = IG_A11Y_ROLE_TABLE,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label : "Data table",
    });
    if (!spec || spec->col_count == 0u || ig_node_is_null(tbl)) return tbl;
    {
        uint32_t tbl_idx = 0u;
        if (ig_node_resolve(ctx, tbl, &tbl_idx)) {
            ctx->nodes.layout_hot[tbl_idx].flags |= (IG_LH_SCROLL_X | IG_LH_CLIP_OVERFLOW);
        }
    }

    bool interactive_rows = (spec->on_select != NULL) || !ig_sig_is_null(spec->selected_row);

    ig_table_rt_t *rt = (ig_table_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_table_rt_t));
    if (!rt) return tbl;
    rt->alloc            = ctx->alloc;
    rt->ctx              = ctx;
    rt->tbl_node         = tbl;
    rt->owner_scope      = ig_scope_current(ctx);
    rt->next             = (ig_table_rt_t *)ctx->table_head;
    ctx->table_head      = rt;
    rt->col_count        = spec->col_count;
    rt->row_count        = spec->row_count;
    rt->interactive_rows = interactive_rows;
    rt->hover_vr         = -1;
    rt->sel_sig          = !ig_sig_is_null(spec->selected_row) ? spec->selected_row : ig_sig_i32(ctx, -1);
    rt->sort_col_sig     = !ig_sig_is_null(spec->sort_col)     ? spec->sort_col     : ig_sig_i32(ctx, -1);
    rt->sort_asc_sig     = !ig_sig_is_null(spec->sort_asc)     ? spec->sort_asc     : ig_sig_bool(ctx, true);
    rt->on_select        = spec->on_select;
    rt->ud               = spec->ud;
    rt->hdr_btns         = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->col_count, sizeof(ig_node_t));
    rt->hdr_icons        = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->col_count, sizeof(ig_node_t));
    if (spec->row_count > 0u) {
        rt->order      = (uint32_t *)ig_mem_calloc(&ctx->alloc, spec->row_count, sizeof(uint32_t));
        rt->row_nodes  = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->row_count, sizeof(ig_node_t));
        rt->cell_nodes = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->row_count * spec->col_count, sizeof(ig_node_t));
        rt->cells      = (char **)ig_mem_calloc(&ctx->alloc, spec->row_count * spec->col_count, sizeof(char *));
        for (uint32_t i = 0u; i < spec->row_count * spec->col_count; i++) {
            rt->cells[i] = ig_strdup_alloc(&ctx->alloc, (spec->cells && spec->cells[i]) ? spec->cells[i] : "");
        }
    }

    ig_builder_push(ctx, tbl);
    /* Inner full-width or horizontally-scrollable table canvas so narrow viewports never crush columns */
    ig_node_t inner = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                    .min_w = ig_rem((float)spec->col_count * 8.0f) },
    });
    ig_builder_push(ctx, inner);
    /* Header row (clean transparent editorial header separated by hairline) */
    ig_node_t hrow = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .w = ig_pct(100.0f),
                    .pad = ig_pad_xy_rem(0.45f, 0.45f) },
        .style  = { .bg_tok = IG_TOK_NONE },
        .role   = IG_A11Y_ROLE_ROW,
    });
    ig_builder_push(ctx, hrow);
    for (uint32_t c = 0u; c < spec->col_count; c++) {
        float w = spec->cols[c].weight > 0.0f ? spec->cols[c].weight : 1.0f;
        const char *title = spec->cols[c].title ? spec->cols[c].title : "Col";
        ig_node_t hc = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.30f),
                        .pad = ig_pad_xy_rem(0.75f, 0.25f), .w = ig_grow(w), .min_h = ig_rem(2.30f) },
            .role   = spec->cols[c].sortable ? IG_A11Y_ROLE_BUTTON : IG_A11Y_ROLE_CELL,
            .a11y_label = title,
        });
        uint32_t hidx = 0u;
        if (ig_node_resolve(ctx, hc, &hidx)) {
            ctx->nodes.layout_hot[hidx].flex_grow = w;
            if (spec->cols[c].sortable) ctx->nodes.style_hot[hidx].cursor = (uint8_t)IG_CURSOR_POINTER;
        }
        if (spec->cols[c].sortable) ig_a11y_set_states(ctx, hc, IG_A11Y_STATE_FOCUSABLE, true);
        ig_builder_push(ctx, hc);
        ig_build_text(ctx, title, &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .non_selectable = true,
        });
        if (spec->cols[c].sortable) {
            rt->hdr_icons[c] = ig_build_icon(ctx, IG_ICON_CHEVRON_UP, &(ig_icon_spec_t){
                .size_rem = 0.85f, .fg_tok = IG_TOK_ACCENT_FG,
            });
            ig_node_set_display(ctx, rt->hdr_icons[c], IG_DISPLAY_NONE);
            ig_tbl_ud_t *u = (ig_tbl_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_tbl_ud_t));
            if (u) {
                u->alloc = ctx->alloc;
                u->rt    = rt;
                u->idx   = c;
                ig_on_cleanup(ctx, ig_tbl_ud_free, u);
                ig_node_on(ctx, hc, IG_EV_CLICK,         false, ig_table_hdr_click, u);
                ig_node_on(ctx, hc, IG_EV_KEY_DOWN,      false, ig_table_hdr_key,   u);
                ig_node_on(ctx, hc, IG_EV_POINTER_ENTER, false, ig_table_hdr_enter, u);
                ig_node_on(ctx, hc, IG_EV_POINTER_LEAVE, false, ig_table_hdr_leave, u);
            }
        }
        ig_builder_pop(ctx);
        rt->hdr_btns[c] = hc;
    }
    ig_builder_pop(ctx);

    /* Subtle 1px horizontal hairline header divider (zero heavy gridlines) */
    {
        ig_node_t hdiv = ig_build_box(ctx, &(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
        });
        ig_node_set_pointer_events(ctx, hdiv, IG_PE_NONE);
    }

    /* Data rows with 1px hairline separators and generous breathing room */
    for (uint32_t r = 0u; r < spec->row_count; r++) {
        if (r > 0u) {
            ig_node_t rdiv = ig_build_box(ctx, &(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
            });
            ig_node_set_pointer_events(ctx, rdiv, IG_PE_NONE);
        }
        ig_node_t dr = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .w = ig_pct(100.0f),
                        .pad = ig_pad_xy_rem(0.35f, 0.55f), .min_h = ig_rem(2.55f) },
            .role   = IG_A11Y_ROLE_ROW,
        });
        if (interactive_rows) {
            uint32_t ridx = 0u;
            if (ig_node_resolve(ctx, dr, &ridx)) ctx->nodes.style_hot[ridx].cursor = (uint8_t)IG_CURSOR_POINTER;
            ig_a11y_set_states(ctx, dr, IG_A11Y_STATE_FOCUSABLE, true);
        }
        ig_builder_push(ctx, dr);
        for (uint32_t c = 0u; c < spec->col_count; c++) {
            float w = spec->cols[c].weight > 0.0f ? spec->cols[c].weight : 1.0f;
            ig_node_t cell = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                            .pad = ig_pad_xy_rem(0.75f, 0.05f), .w = ig_grow(w) },
                .role   = IG_A11Y_ROLE_CELL,
            });
            uint32_t cidx = 0u;
            if (ig_node_resolve(ctx, cell, &cidx)) ctx->nodes.layout_hot[cidx].flex_grow = w;
            ig_builder_push(ctx, cell);
            rt->cell_nodes[r * spec->col_count + c] = ig_build_text(ctx, "", &(ig_text_t){
                .role   = IG_TYPE_SMALL,
                .fg_tok = (c == 0u) ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY,
                .wrap   = true,
            });
            ig_builder_pop(ctx);
        }
        ig_builder_pop(ctx);
        rt->row_nodes[r] = dr;

        if (interactive_rows) {
            ig_tbl_ud_t *u = (ig_tbl_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_tbl_ud_t));
            if (u) {
                u->alloc = ctx->alloc;
                u->rt    = rt;
                u->idx   = r;
                ig_on_cleanup(ctx, ig_tbl_ud_free, u);
                ig_node_on(ctx, dr, IG_EV_POINTER_ENTER, false, ig_table_row_enter, u);
                ig_node_on(ctx, dr, IG_EV_POINTER_LEAVE, false, ig_table_row_leave, u);
                ig_node_on(ctx, dr, IG_EV_CLICK,         false, ig_table_row_click, u);
                ig_node_on(ctx, dr, IG_EV_KEY_DOWN,      false, ig_table_row_key,   u);
            }
        }
    }
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    ig_on_cleanup(ctx, ig_table_free, rt);
    ig_effect_create(ctx, ig_table_sync, rt);
    ctx->build_last = tbl;
    return tbl;
}

ig_node_t ig_build_table(ig_ctx_t *ctx, const ig_table_t *spec) {
    ig_node_t tbl = ig_build_table_plain_(ctx, spec);
    if (!ig_node_is_null(tbl) && spec && spec->cell_sigs) {
        for (uint32_t r = 0u; r < spec->row_count; r++) {
            for (uint32_t c = 0u; c < spec->col_count; c++) {
                ig_sig_t cs = spec->cell_sigs[r * spec->col_count + c];
                if (!ig_sig_is_null(cs)) {
                    ig_table_set_cell_sig(ctx, tbl, r, c, cs);
                }
            }
        }
    }
    return tbl;
}

/* ==================== 18. Live Vector Sparkline / Area Chart ==================== */

typedef struct {
    ig_alloc_t  alloc;
    ig_node_t   vec_node;
    const float *samples;
    uint32_t     count;
    ig_sig_t    ver_sig;
    ig_tone_t   tone;
    bool         area_fill;
    bool         fixed_range;
    float        range_min;
    float        range_max;
} ig_spark_rt_t;

static void ig_spark_free(void *ud) {
    ig_spark_rt_t *rt = (ig_spark_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt);
}

static void ig_spark_sync(ig_ctx_t *ctx, void *ud) {
    ig_spark_rt_t *rt = (ig_spark_rt_t *)ud;
    if (!ig_sig_is_null(rt->ver_sig)) (void)ig_sig_get_i32(ctx, rt->ver_sig);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    if (!rt->samples || rt->count < 2u) return;

    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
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
    ig_path_t p;
    ig_path_init(&p, ctx->alloc);
    const float pad_x = 1.5f;
    const float pad_y = 8.0f;
    for (uint32_t i = 0u; i < rt->count; i++) {
        float t = (float)i / (float)(rt->count - 1u);
        float norm = ig_clampf((rt->samples[i] - mn) / (mx - mn), 0.0f, 1.0f);
        float px = pad_x + t * (vb_w - pad_x * 2.0f);
        float py = (vb_h - pad_y) - norm * (vb_h - pad_y * 2.0f);
        if (i == 0u) ig_path_move_to(&p, px, py);
        else         ig_path_line_to(&p, px, py);
    }
    if (rt->area_fill) {
        ig_path_line_to(&p, vb_w - pad_x, vb_h - pad_y);
        ig_path_line_to(&p, pad_x, vb_h - pad_y);
        ig_path_close(&p);
    }
    ig_rgba_t col  = tone_color_resolved(tok, rt->tone);
    ig_rgba_t fill = rt->area_fill ? ig_rgba_a(col, tok->is_dark ? 0.22f : 0.16f) : ig_rgba(0, 0, 0, 0);
    ig_node_set_vector(ctx, rt->vec_node, p.cmds, p.count, fill, col, 2.0f);
    ig_node_set_vector_viewbox(ctx, rt->vec_node, vb_w, vb_h);
    ig_path_free(&p);
}

ig_node_t ig_build_sparkline(ig_ctx_t *ctx, const ig_sparkline_t *spec) {
    ig_node_t box = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .w = (spec && spec->w.unit != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
            .h = (spec && spec->h.unit != IG_LEN_AUTO) ? spec->h : ig_rem(4.0f),
        },
        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.50f, .elev = IG_ELEV_1,
                    .inner_rim = 0.14f },
        .role   = IG_A11Y_ROLE_IMAGE,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label : "Sparkline chart",
    });
    if (!spec || ig_node_is_null(box)) return box;

    ig_node_t vn = ig_node_create(ctx, IG_NODE_VECTOR);
    ig_node_append(ctx, box, vn);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.width  = ig_pct(100.0f);
        li.height = ig_pct(100.0f);
        ig_node_set_layout(ctx, vn, &li);
    }

    ig_spark_rt_t *rt = (ig_spark_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_spark_rt_t));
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
        ig_on_cleanup(ctx, ig_spark_free, rt);
        ig_effect_create(ctx, ig_spark_sync, rt);
    }
    ctx->build_last = vn;
    return vn;
}

/* ==================== 19. 100k-Row Virtualized List Wrapper ==================== */

typedef struct {
    ig_alloc_t         alloc;
    ig_node_t          scroll_box;
    ig_virtual_list_t *vl;
    ig_sig_t           total_sig;
    ig_sig_t           sel_sig;
    float               row_h_rem;
} ig_vlist_wrap_rt_t;

static void ig_vlist_wrap_free(void *ud) {
    ig_vlist_wrap_rt_t *rt = (ig_vlist_wrap_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt);
}

static void ig_vlist_key(ig_ev_t *ev, void *ud) {
    ig_vlist_wrap_rt_t *rt = (ig_vlist_wrap_rt_t *)ud;
    int32_t tot = ig_sig_get_i32(ev->ctx, rt->total_sig);
    if (tot <= 0 || ig_sig_is_null(rt->sel_sig)) return;
    int32_t cur = ig_sig_get_i32(ev->ctx, rt->sel_sig);
    int32_t nxt = cur;
    if (ev->key == IG_KEY_DOWN)           nxt = cur + 1;
    else if (ev->key == IG_KEY_UP)        nxt = cur - 1;
    else if (ev->key == IG_KEY_PAGE_DOWN) nxt = cur + 10;
    else if (ev->key == IG_KEY_PAGE_UP)   nxt = cur - 10;
    else if (ev->key == IG_KEY_HOME)      nxt = 0;
    else if (ev->key == IG_KEY_END)       nxt = tot - 1;
    else return;
    if (nxt < 0) nxt = 0;
    if (nxt >= tot) nxt = tot - 1;
    ig_sig_set_i32(ev->ctx, rt->sel_sig, nxt);
    float row_h = rt->row_h_rem * ev->ctx->tokens.rem_px;
    float target_y = (float)nxt * row_h;
    const ig_layout_out_t *lo = ig_node_get_rect_out(ev->ctx, rt->scroll_box);
    if (lo) {
        float sy = lo->scroll_y;
        float vh = lo->rect.h > 1.0f ? lo->rect.h : 200.0f;
        if (target_y < sy) sy = target_y;
        else if (target_y + row_h > sy + vh) sy = target_y + row_h - vh;
        ig_node_set_scroll(ev->ctx, rt->scroll_box, 0.0f, sy);
        ig_virtual_list_sync(ev->ctx, rt->vl);
    }
    ev->prevent_default = true;
}

static void ig_vlist_sel_effect(ig_ctx_t *ctx, void *ud) {
    ig_vlist_wrap_rt_t *rt = (ig_vlist_wrap_rt_t *)ud;
    if (!rt || !rt->vl || ig_sig_is_null(rt->sel_sig)) return;
    int32_t sel = ig_sig_get_i32(ctx, rt->sel_sig);
    ig_virtual_list_set_selected(ctx, rt->vl, sel);
}

ig_vlist_nodes_t ig_build_vlist(ig_ctx_t *ctx, const ig_vlist_t *spec) {
    ig_vlist_nodes_t out = { IG_NODE_NULL, NULL };
    if (!spec) return out;
    out.scroll_box = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .fill = spec->fill,
            .w    = (spec->w.unit != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
            .h    = (spec->h.unit != IG_LEN_AUTO) ? spec->h
                  : (spec->fill ? ig_grow(1.0f) : ig_rem(14.0f)),
        },
        .style = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                   .border_w = 0.0f, .radius_rem = 0.55f, .elev = IG_ELEV_1,
                   .inner_rim = 0.14f },
        .role  = IG_A11Y_ROLE_LIST,
        .a11y_label = spec->a11y_label ? spec->a11y_label : "Virtual list",
    });
    if (ig_node_is_null(out.scroll_box)) return out;
    uint32_t sidx = 0u;
    if (ig_node_resolve(ctx, out.scroll_box, &sidx)) {
        ctx->nodes.layout_hot[sidx].flags |= (IG_LH_SCROLL_X | IG_LH_SCROLL_Y | IG_LH_CLIP_OVERFLOW | IG_LH_AUTO_GUTTER);
    }
    ig_a11y_set_states(ctx, out.scroll_box, IG_A11Y_STATE_FOCUSABLE, true);

    float rh = spec->row_height_rem > 0.5f ? spec->row_height_rem : 2.25f;
    uint32_t ov = spec->overscan ? spec->overscan : 3u;
    out.vl = ig_virtual_list_create(ctx, out.scroll_box, spec->total_count, rh, ov,
                                     spec->key_fn, spec->mount_row, spec->ud);

    ig_vlist_wrap_rt_t *rt = (ig_vlist_wrap_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_vlist_wrap_rt_t));
    if (rt) {
        rt->alloc      = ctx->alloc;
        rt->scroll_box = out.scroll_box;
        rt->vl         = out.vl;
        rt->total_sig  = spec->total_count;
        rt->sel_sig    = spec->selected_index;
        rt->row_h_rem  = rh;
        ig_on_cleanup(ctx, ig_vlist_wrap_free, rt);
        ig_node_on(ctx, out.scroll_box, IG_EV_KEY_DOWN, false, ig_vlist_key, rt);
        if (!ig_sig_is_null(rt->sel_sig)) {
            ig_effect_create(ctx, ig_vlist_sel_effect, rt);
        }
    }
    ctx->build_last = out.scroll_box;
    return out;
}

/* ==================== 20. Collapsible Virtualized Tree View ==================== */

#define IG_TREE_MAX_DEPTH 64u

typedef struct {
    uint32_t item_idx;
    uint32_t depth;
} ig_tree_vis_t;

typedef struct {
    uint32_t parent_id;
    uint32_t head;
    uint32_t tail;
    uint8_t  used;
    uint8_t  expanded_done;
} ig_tree_bucket_t;

struct ig_tree_rt {
    ig_alloc_t         alloc;
    ig_ctx_t          *ctx;
    ig_node_t          scroll_box;
    ig_virtual_list_t *vl;
    ig_tree_item_t    *items;
    uint32_t            count;
    ig_tree_vis_t     *vis;
    uint32_t            vis_count;
    uint8_t            *visited;
    uint32_t           *next_sib;
    ig_tree_bucket_t  *buckets;
    uint32_t            bucket_cap;
    ig_sig_t           vis_count_sig;
    ig_sig_t           sel_id_sig;
    ig_sig_t           rev_sig;
    void              (*on_activate)(ig_ctx_t *ctx, uint32_t item_id, void *ud);
    void              (*on_toggle)(ig_ctx_t *ctx, uint32_t item_id, bool expanded, void *ud);
    void               *ud;
};

typedef struct {
    ig_alloc_t    alloc;
    ig_tree_rt_t *rt;
    uint32_t       item_idx;
} ig_tree_row_ud_t;

static void ig_tree_cleanup(void *ud) {
    ig_tree_rt_t *rt = (ig_tree_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->vis);
    ig_mem_free(&a, rt->visited);
    ig_mem_free(&a, rt->next_sib);
    ig_mem_free(&a, rt->buckets);
    ig_mem_free(&a, rt);
}

static void ig_tree_row_ud_free(void *ud) {
    ig_tree_row_ud_t *u = (ig_tree_row_ud_t *)ud;
    if (!u) return;
    ig_alloc_t a = u->alloc;
    ig_mem_free(&a, u);
}

static ig_tree_bucket_t *tree_bucket_find(ig_tree_rt_t *rt, uint32_t parent_id, bool create) {
    if (!rt->buckets || rt->bucket_cap == 0u) return NULL;
    uint32_t mask = rt->bucket_cap - 1u;
    uint32_t slot = (parent_id * 2654435761u) & mask;
    for (uint32_t probe = 0u; probe < rt->bucket_cap; probe++) {
        ig_tree_bucket_t *b = &rt->buckets[slot];
        if (!b->used) {
            if (!create) return NULL;
            b->parent_id     = parent_id;
            b->head          = IG_INVALID_IDX;
            b->tail          = IG_INVALID_IDX;
            b->used          = 1u;
            b->expanded_done = 0u;
            return b;
        }
        if (b->parent_id == parent_id) return b;
        slot = (slot + 1u) & mask;
    }
    return NULL;
}

static void tree_flatten_rec(ig_tree_rt_t *rt, uint32_t parent_id, uint32_t depth) {
    if (depth >= IG_TREE_MAX_DEPTH || rt->vis_count >= rt->count) return;
    ig_tree_bucket_t *b = tree_bucket_find(rt, parent_id, false);
    if (!b || b->expanded_done) return;
    b->expanded_done = 1u;
    for (uint32_t cur = b->head; cur != IG_INVALID_IDX && rt->vis_count < rt->count; cur = rt->next_sib[cur]) {
        if (rt->visited[cur]) continue;
        rt->visited[cur] = 1u;
        rt->vis[rt->vis_count].item_idx = cur;
        rt->vis[rt->vis_count].depth    = depth;
        rt->vis_count++;
        if (rt->items[cur].has_children && rt->items[cur].expanded && depth + 1u < IG_TREE_MAX_DEPTH) {
            tree_flatten_rec(rt, rt->items[cur].id, depth + 1u);
        }
    }
}

static void tree_rebuild_visible(ig_ctx_t *ctx, ig_tree_rt_t *rt) {
    rt->vis_count = 0u;
    if (rt->count > 0u && rt->items && rt->vis && rt->visited && rt->next_sib && rt->buckets && rt->bucket_cap > 0u) {
        memset(rt->visited, 0, (size_t)rt->count);
        memset(rt->buckets, 0, (size_t)rt->bucket_cap * sizeof(ig_tree_bucket_t));
        for (uint32_t i = 0u; i < rt->count; i++) {
            rt->next_sib[i] = IG_INVALID_IDX;
            ig_tree_bucket_t *b = tree_bucket_find(rt, rt->items[i].parent_id, true);
            if (!b) continue;
            if (b->head == IG_INVALID_IDX) {
                b->head = i;
                b->tail = i;
            } else {
                rt->next_sib[b->tail] = i;
                b->tail               = i;
            }
        }
        tree_flatten_rec(rt, 0u, 0u);
    }
    ig_node_t scroll_box = rt->scroll_box;
    IG_BATCH(ctx) {
        ig_sig_set_i32(ctx, rt->vis_count_sig, (int32_t)rt->vis_count);
        ig_sig_set_i32(ctx, rt->rev_sig, ig_sig_get_i32(ctx, rt->rev_sig) + 1);
    }
    if (ig_node_is_alive(ctx, scroll_box) && rt->vl) ig_virtual_list_sync(ctx, rt->vl);
}

static uint64_t tree_virt_key(uint32_t index, void *ud) {
    ig_tree_rt_t *rt = (ig_tree_rt_t *)ud;
    if (index >= rt->vis_count) return (uint64_t)index;
    uint32_t ii = rt->vis[index].item_idx;
    /* Include expanded bit + rev so toggling updates chevron & selection cleanly */
    uint64_t exp = rt->items[ii].expanded ? 1u : 0u;
    uint64_t sel = (!ig_sig_is_null(rt->sel_id_sig) &&
                    (uint32_t)ig_sig_get_i32(rt->ctx, rt->sel_id_sig) == rt->items[ii].id) ? 1u : 0u;
    return ((uint64_t)rt->items[ii].id << 8) | (exp << 1) | sel;
}

static void tree_on_chev_click(ig_ev_t *ev, void *ud) {
    ig_tree_row_ud_t *u = (ig_tree_row_ud_t *)ud;
    ig_tree_rt_t *rt = u->rt;
    ig_tree_item_t *it = &rt->items[u->item_idx];
    ev->stop_propagation = true;
    if (it->has_children) {
        it->expanded = !it->expanded;
        uint32_t item_id = it->id;
        bool expanded = it->expanded;
        void (*on_toggle)(ig_ctx_t *, uint32_t, bool, void *) = rt->on_toggle;
        void *cb_ud = rt->ud;
        ig_node_t scroll_box = rt->scroll_box;
        tree_rebuild_visible(ev->ctx, rt);
        if (on_toggle && ig_node_is_alive(ev->ctx, scroll_box)) {
            on_toggle(ev->ctx, item_id, expanded, cb_ud);
        }
    }
}

static void tree_on_row_click(ig_ev_t *ev, void *ud) {
    ig_tree_row_ud_t *u = (ig_tree_row_ud_t *)ud;
    ig_tree_rt_t *rt = u->rt;
    ig_tree_item_t *it = &rt->items[u->item_idx];
    uint32_t item_id = it->id;
    bool has_children = it->has_children;
    bool expanded = it->expanded;
    void (*on_toggle)(ig_ctx_t *, uint32_t, bool, void *) = rt->on_toggle;
    void (*on_activate)(ig_ctx_t *, uint32_t, void *)     = rt->on_activate;
    void *cb_ud = rt->ud;
    ig_node_t scroll_box = rt->scroll_box;
    if (has_children) {
        it->expanded = !it->expanded;
        expanded = it->expanded;
    }
    ig_sig_set_i32(ev->ctx, rt->sel_id_sig, (int32_t)item_id);
    if (!ig_node_is_alive(ev->ctx, scroll_box)) return;
    tree_rebuild_visible(ev->ctx, rt);
    if (!ig_node_is_alive(ev->ctx, scroll_box)) return;
    ig_focus_set(ev->ctx, scroll_box);
    if (!ig_node_is_alive(ev->ctx, scroll_box)) return;
    if (has_children) {
        if (on_toggle) on_toggle(ev->ctx, item_id, expanded, cb_ud);
    } else if (on_activate) {
        on_activate(ev->ctx, item_id, cb_ud);
    }
}

static void tree_mount_row(ig_ctx_t *ctx, ig_node_t row_container, uint32_t index, uint64_t key, void *ud) {
    (void)key;
    ig_tree_rt_t *rt = (ig_tree_rt_t *)ud;
    if (index >= rt->vis_count) return;
    uint32_t ii    = rt->vis[index].item_idx;
    uint32_t depth = rt->vis[index].depth;
    const ig_tree_item_t *it = &rt->items[ii];
    bool sel = ((uint32_t)ig_sig_get_i32(ctx, rt->sel_id_sig) == it->id);

    IG_MOUNT(ctx, row_container) {
        ig_node_t r = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.4f),
                        .pad = ig_pad_trbl_rem(0.15f, 1.10f, 0.15f, 0.45f + (float)depth * 1.1f),
                        .w = ig_auto(), .min_w = ig_pct(100.0f), .h = ig_pct(100.0f), .min_h = ig_rem(2.15f) },
            .style  = { .bg_tok = sel ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE, .radius_rem = 0.35f },
            .role   = IG_A11Y_ROLE_TREEITEM, .a11y_label = it->label ? it->label : "Item",
        });
        uint32_t ridx = 0u;
        if (ig_node_resolve(ctx, r, &ridx)) ctx->nodes.style_hot[ridx].cursor = (uint8_t)IG_CURSOR_POINTER;
        ig_a11y_set_states(ctx, r, IG_A11Y_STATE_SELECTED, sel);
        if (it->has_children) ig_a11y_set_states(ctx, r, IG_A11Y_STATE_EXPANDED, it->expanded);

        ig_tree_row_ud_t *ru = (ig_tree_row_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_tree_row_ud_t));
        if (ru) {
            ru->alloc = ctx->alloc; ru->rt = rt; ru->item_idx = ii;
            ig_on_cleanup(ctx, ig_tree_row_ud_free, ru);
            ig_node_on(ctx, r, IG_EV_CLICK, false, tree_on_row_click, ru);
        }

        ig_builder_push(ctx, r);
        if (it->has_children) {
            ig_node_t ch = ig_build_box(ctx, &(ig_box_t){
                .layout = { .w = ig_rem(1.3f), .h = ig_rem(1.3f), .align_x = IG_CENTER, .align_y = IG_CENTER },
            });
            ig_builder_push(ctx, ch);
            ig_build_icon(ctx, it->expanded ? IG_ICON_CHEVRON_DOWN : IG_ICON_CHEVRON_RIGHT,
                           &(ig_icon_spec_t){ .size_rem = 0.85f, .fg_tok = IG_TOK_FG_SECONDARY });
            ig_builder_pop(ctx);
            if (ru) ig_node_on(ctx, ch, IG_EV_CLICK, false, tree_on_chev_click, ru);
        } else {
            ig_build_box(ctx, &(ig_box_t){ .layout = { .w = ig_rem(1.3f), .h = ig_rem(1.0f) } });
        }
        if (it->icon != IG_ICON_NONE) {
            ig_build_icon(ctx, it->icon, &(ig_icon_spec_t){
                .size_rem = 0.95f, .fg_tok = it->has_children ? IG_TOK_ACCENT_FG : IG_TOK_FG_SECONDARY,
            });
        }
        ig_node_t tlbl = ig_build_text(ctx, it->label ? it->label : "", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY });
        uint32_t tlidx = 0u;
        if (ig_node_resolve(ctx, tlbl, &tlidx)) ctx->nodes.layout_hot[tlidx].flex_shrink = 0.0f;
        if (it->badge && it->badge[0]) {
            ig_build_spacer(ctx);
            ig_build_badge(ctx, &(ig_badge_t){ .text = it->badge, .tone = IG_TONE_MUTED });
        }
        ig_builder_pop(ctx);
    }
}

static void tree_on_key(ig_ev_t *ev, void *ud) {
    ig_tree_rt_t *rt = (ig_tree_rt_t *)ud;
    if (rt->vis_count == 0u) return;
    uint32_t sel_id = (uint32_t)ig_sig_get_i32(ev->ctx, rt->sel_id_sig);
    int32_t cur_v = -1;
    for (uint32_t i = 0u; i < rt->vis_count; i++) {
        if (rt->items[rt->vis[i].item_idx].id == sel_id) { cur_v = (int32_t)i; break; }
    }
    if (cur_v < 0) cur_v = 0;
    uint32_t ii = rt->vis[cur_v].item_idx;
    ig_tree_item_t *it = &rt->items[ii];

    ig_node_t scroll_box = rt->scroll_box;
    if (ev->key == IG_KEY_DOWN) {
        if (cur_v + 1 < (int32_t)rt->vis_count) {
            ig_sig_set_i32(ev->ctx, rt->sel_id_sig, (int32_t)rt->items[rt->vis[cur_v + 1].item_idx].id);
            if (ig_node_is_alive(ev->ctx, scroll_box)) tree_rebuild_visible(ev->ctx, rt);
        }
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_UP) {
        if (cur_v > 0) {
            ig_sig_set_i32(ev->ctx, rt->sel_id_sig, (int32_t)rt->items[rt->vis[cur_v - 1].item_idx].id);
            if (ig_node_is_alive(ev->ctx, scroll_box)) tree_rebuild_visible(ev->ctx, rt);
        }
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_RIGHT) {
        ev->prevent_default = true;
        if (it->has_children && !it->expanded) {
            uint32_t item_id = it->id;
            void (*on_toggle)(ig_ctx_t *, uint32_t, bool, void *) = rt->on_toggle;
            void *cb_ud = rt->ud;
            it->expanded = true;
            tree_rebuild_visible(ev->ctx, rt);
            if (on_toggle && ig_node_is_alive(ev->ctx, scroll_box)) {
                on_toggle(ev->ctx, item_id, true, cb_ud);
            }
        } else if (cur_v + 1 < (int32_t)rt->vis_count && rt->vis[cur_v + 1].depth > rt->vis[cur_v].depth) {
            ig_sig_set_i32(ev->ctx, rt->sel_id_sig, (int32_t)rt->items[rt->vis[cur_v + 1].item_idx].id);
            if (ig_node_is_alive(ev->ctx, scroll_box)) tree_rebuild_visible(ev->ctx, rt);
        }
    } else if (ev->key == IG_KEY_LEFT) {
        ev->prevent_default = true;
        if (it->has_children && it->expanded) {
            uint32_t item_id = it->id;
            void (*on_toggle)(ig_ctx_t *, uint32_t, bool, void *) = rt->on_toggle;
            void *cb_ud = rt->ud;
            it->expanded = false;
            tree_rebuild_visible(ev->ctx, rt);
            if (on_toggle && ig_node_is_alive(ev->ctx, scroll_box)) {
                on_toggle(ev->ctx, item_id, false, cb_ud);
            }
        } else if (it->parent_id != 0u) {
            ig_sig_set_i32(ev->ctx, rt->sel_id_sig, (int32_t)it->parent_id);
            if (ig_node_is_alive(ev->ctx, scroll_box)) tree_rebuild_visible(ev->ctx, rt);
        }
    } else if (ev->key == IG_KEY_ENTER) {
        ev->prevent_default = true;
        if (it->has_children) {
            uint32_t item_id = it->id;
            it->expanded = !it->expanded;
            bool expanded = it->expanded;
            void (*on_toggle)(ig_ctx_t *, uint32_t, bool, void *) = rt->on_toggle;
            void *cb_ud = rt->ud;
            tree_rebuild_visible(ev->ctx, rt);
            if (on_toggle && ig_node_is_alive(ev->ctx, scroll_box)) {
                on_toggle(ev->ctx, item_id, expanded, cb_ud);
            }
        } else if (rt->on_activate) {
            uint32_t item_id = it->id;
            void (*on_activate)(ig_ctx_t *, uint32_t, void *) = rt->on_activate;
            void *cb_ud = rt->ud;
            on_activate(ev->ctx, item_id, cb_ud);
        }
    }
}

ig_node_t ig_build_tree(ig_ctx_t *ctx, const ig_tree_t *spec) {
    ig_node_t box = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .fill = spec ? spec->fill : false,
            .w    = (spec && spec->w.unit != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
            .h    = (spec && spec->h.unit != IG_LEN_AUTO) ? spec->h
                  : ((spec && spec->fill) ? ig_grow(1.0f) : ig_rem(14.0f)),
        },
        .style = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                   .border_w = 0.0f, .radius_rem = 0.55f, .elev = IG_ELEV_1,
                   .inner_rim = 0.14f },
        .role  = IG_A11Y_ROLE_TREE,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label : "Tree view",
    });
    if (!spec || ig_node_is_null(box)) return box;
    uint32_t bidx = 0u;
    if (ig_node_resolve(ctx, box, &bidx)) {
        ctx->nodes.layout_hot[bidx].flags |= (IG_LH_SCROLL_X | IG_LH_SCROLL_Y | IG_LH_CLIP_OVERFLOW);
    }
    ig_a11y_set_states(ctx, box, IG_A11Y_STATE_FOCUSABLE, true);

    ig_tree_rt_t *rt = (ig_tree_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_tree_rt_t));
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
        rt->vis        = (ig_tree_vis_t *)ig_mem_calloc(&ctx->alloc, ncnt, sizeof(ig_tree_vis_t));
        rt->visited    = (uint8_t *)ig_mem_calloc(&ctx->alloc, ncnt, sizeof(uint8_t));
        rt->next_sib   = (uint32_t *)ig_mem_calloc(&ctx->alloc, ncnt, sizeof(uint32_t));
        rt->buckets    = (ig_tree_bucket_t *)ig_mem_calloc(&ctx->alloc, bcap, sizeof(ig_tree_bucket_t));
        rt->bucket_cap = rt->buckets ? bcap : 0u;
    }
    rt->vis_count_sig = ig_sig_i32(ctx, 0);
    rt->rev_sig       = ig_sig_i32(ctx, 0);
    rt->sel_id_sig    = !ig_sig_is_null(spec->selected_id)
                      ? spec->selected_id : ig_sig_i32(ctx, spec->count > 0u ? (int32_t)spec->items[0].id : 0);
    rt->on_activate   = spec->on_activate;
    rt->on_toggle     = spec->on_toggle;
    rt->ud            = spec->ud;

    float rh = spec->row_height_rem > 0.5f ? spec->row_height_rem : 2.25f;
    ig_on_cleanup(ctx, ig_tree_cleanup, rt);
    rt->vl = ig_virtual_list_create(ctx, box, rt->vis_count_sig, rh, 3u, tree_virt_key, tree_mount_row, rt);
    tree_rebuild_visible(ctx, rt);
    ig_node_on(ctx, box, IG_EV_KEY_DOWN, false, tree_on_key, rt);

    ctx->build_last = box;
    return box;
}

/* ==================== 21. Drag-and-Drop Reorderable List with Floating Ghost ==================== */

typedef struct {
    ig_alloc_t  alloc;
    ig_ctx_t   *ctx;
    ig_node_t   list_box;
    ig_node_t   win_root;
    ig_node_t   ghost;
    ig_node_t   ghost_lbl;
    ig_node_t  *rows;
    ig_node_t  *lbls;
    const char **items;
    uint32_t     count;
    int32_t      drag_from;
    int32_t      drag_over;
    int32_t      kb_grab_idx;
    uint32_t     move_lid;
    void       (*on_reorder)(ig_ctx_t *ctx, uint32_t from_idx, uint32_t to_idx, void *ud);
    void        *ud;
} ig_dnd_rt_t;

typedef struct {
    ig_alloc_t   alloc;
    ig_dnd_rt_t *rt;
    uint32_t      slot_idx;
} ig_dnd_row_ud_t;

static void ig_dnd_cleanup(void *ud) {
    ig_dnd_rt_t *rt = (ig_dnd_rt_t *)ud;
    if (!rt) return;
    if (rt->move_lid) ig_node_off(rt->ctx, rt->win_root, rt->move_lid);
    if (ig_node_is_alive(rt->ctx, rt->ghost)) ig_node_destroy(rt->ctx, rt->ghost);
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->rows);
    ig_mem_free(&a, rt->lbls);
    ig_mem_free(&a, rt);
}

static void ig_dnd_ud_free(void *ud) {
    ig_dnd_row_ud_t *u = (ig_dnd_row_ud_t *)ud;
    if (!u) return;
    ig_alloc_t a = u->alloc;
    ig_mem_free(&a, u);
}

static void ig_dnd_refresh_labels(ig_ctx_t *ctx, ig_dnd_rt_t *rt) {
    for (uint32_t i = 0u; i < rt->count; i++) {
        const char *txt = rt->items[i] ? rt->items[i] : "";
        ig_node_set_text(ctx, rt->lbls[i], txt);
        ig_a11y_set_label(ctx, rt->rows[i], txt);
        bool is_src  = ((int32_t)i == rt->drag_from);
        bool is_dst  = (rt->drag_from >= 0 && (int32_t)i == rt->drag_over && rt->drag_over != rt->drag_from);
        bool is_grab = ((int32_t)i == rt->kb_grab_idx);
        ig_node_set_opacity(ctx, rt->rows[i], is_src ? 0.45f : 1.0f);
        uint32_t ridx = 0u;
        if (ig_node_resolve(ctx, rt->rows[i], &ridx)) {
            ig_style_hot_t *sh = &ctx->nodes.style_hot[ridx];
            sh->bg_kind     = (uint8_t)IG_BG_SOLID;
            sh->bg_tok      = (uint8_t)((is_dst || is_grab) ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_ELEVATED);
            sh->border_w    = is_grab ? 2.0f : 1.0f;
            sh->border_tok  = (uint8_t)(is_grab ? IG_TOK_ACCENT : IG_TOK_BORDER_SUBTLE);
            sh->inner_rim_q = (uint8_t)(0.12f * 255.0f + 0.5f);
            ig_node_mark_dirty(ctx, rt->rows[i], IG_DIRTY_PAINT);
        }
        ig_a11y_set_states(ctx, rt->rows[i], IG_A11Y_STATE_SELECTED, is_grab);
    }
}

static void ig_dnd_move_item(ig_ctx_t *ctx, ig_dnd_rt_t *rt, int32_t from, int32_t to, bool focus_dst) {
    if (from < 0 || to < 0 || from == to ||
        (uint32_t)from >= rt->count || (uint32_t)to >= rt->count) return;
    void (*on_reorder)(ig_ctx_t *, uint32_t, uint32_t, void *) = rt->on_reorder;
    void *cb_ud = rt->ud;
    ig_node_t dst_row = rt->rows[to];
    const char *moved = rt->items[from];
    if (from < to) {
        for (int32_t i = from; i < to; i++) rt->items[i] = rt->items[i + 1];
    } else {
        for (int32_t i = from; i > to; i--) rt->items[i] = rt->items[i - 1];
    }
    rt->items[to] = moved;
    ig_dnd_refresh_labels(ctx, rt);
    if (focus_dst && ig_node_is_alive(ctx, dst_row)) {
        ig_focus_set(ctx, dst_row);
    }
    if (on_reorder && ig_node_is_alive(ctx, dst_row)) {
        on_reorder(ctx, (uint32_t)from, (uint32_t)to, cb_ud);
    }
}

static void ig_dnd_row_key(ig_ev_t *ev, void *ud) {
    ig_dnd_row_ud_t *u = (ig_dnd_row_ud_t *)ud;
    ig_dnd_rt_t *rt = u->rt;
    if (!rt || rt->count == 0u) return;
    int32_t slot = (int32_t)u->slot_idx;

    if (ev->key == IG_KEY_SPACE) {
        rt->kb_grab_idx = (rt->kb_grab_idx == slot) ? -1 : slot;
        ig_dnd_refresh_labels(ev->ctx, rt);
        ev->prevent_default  = true;
        ev->stop_propagation = true;
        return;
    }
    if ((ev->key == IG_KEY_ENTER || ev->key == IG_KEY_ESCAPE) && rt->kb_grab_idx >= 0) {
        rt->kb_grab_idx = -1;
        ig_dnd_refresh_labels(ev->ctx, rt);
        ev->prevent_default  = true;
        ev->stop_propagation = true;
        return;
    }
    if (ev->key == IG_KEY_UP || ev->key == IG_KEY_DOWN) {
        int32_t d   = (ev->key == IG_KEY_UP) ? -1 : 1;
        int32_t dst = slot + d;
        if (dst < 0 || (uint32_t)dst >= rt->count) {
            ev->prevent_default = true;
            return;
        }
        bool reorder = ((ev->mods & IG_MOD_ALT) != 0u) || (rt->kb_grab_idx == slot);
        ev->prevent_default  = true;
        ev->stop_propagation = true;
        if (reorder) {
            if (rt->kb_grab_idx == slot) rt->kb_grab_idx = dst;
            ig_dnd_move_item(ev->ctx, rt, slot, dst, true);
        } else {
            ig_focus_set(ev->ctx, rt->rows[dst]);
        }
    }
}

static void ig_dnd_row_blur(ig_ev_t *ev, void *ud) {
    ig_dnd_row_ud_t *u = (ig_dnd_row_ud_t *)ud;
    ig_dnd_rt_t *rt = u->rt;
    if (!rt || rt->kb_grab_idx < 0) return;
    ig_node_t cur = ig_focus_get(ev->ctx);
    for (uint32_t i = 0u; i < rt->count; i++) {
        if (ig_node_eq(cur, rt->rows[i])) return;
    }
    rt->kb_grab_idx = -1;
    ig_dnd_refresh_labels(ev->ctx, rt);
}

static void ig_dnd_on_start(ig_ev_t *ev, void *ud) {
    ig_dnd_row_ud_t *u = (ig_dnd_row_ud_t *)ud;
    ig_dnd_rt_t *rt = u->rt;
    rt->drag_from = (int32_t)u->slot_idx;
    rt->drag_over = (int32_t)u->slot_idx;
    ig_node_set_text(ev->ctx, rt->ghost_lbl, rt->items[u->slot_idx] ? rt->items[u->slot_idx] : "");
    uint32_t gidx = 0u;
    if (ig_node_resolve(ev->ctx, rt->ghost, &gidx)) {
        ev->ctx->nodes.layout_hot[gidx].display = (uint8_t)IG_DISPLAY_FLEX;
        ig_layout_ext_t *glx = ig_node_layout_ext_ensure(ev->ctx, gidx);
        if (glx) {
            ig_rect_t pr = ig_node_rect(ev->ctx, ig_node_parent(ev->ctx, rt->ghost));
            float gx = ev->x - pr.x + 10.0f;
            float gy = ev->y - pr.y - 16.0f;
            if (pr.w > 1.0f && pr.h > 1.0f) {
                ig_rect_t gr = ig_node_rect(ev->ctx, rt->ghost);
                float gw = gr.w > 1.0f ? gr.w : fminf(120.0f, pr.w);
                float gh = gr.h > 1.0f ? gr.h : fminf(32.0f, pr.h);
                gx = ig_clampf(gx, 0.0f, fmaxf(0.0f, pr.w - gw));
                gy = ig_clampf(gy, 0.0f, fmaxf(0.0f, pr.h - gh));
            }
            glx->inset_x = ig_px(gx);
            glx->inset_y = ig_px(gy);
        }
        ig_node_mark_dirty(ev->ctx, rt->ghost, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
    ig_dnd_refresh_labels(ev->ctx, rt);
}

static void ig_dnd_on_move_over(ig_ev_t *ev, void *ud) {
    ig_dnd_rt_t *rt = (ig_dnd_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ev->ctx, rt->list_box) || rt->drag_from < 0) return;
    uint32_t gidx = 0u;
    if (ig_node_resolve(ev->ctx, rt->ghost, &gidx)) {
        ig_layout_ext_t *glx = ig_node_layout_ext_ensure(ev->ctx, gidx);
        if (glx) {
            ig_rect_t pr = ig_node_rect(ev->ctx, ig_node_parent(ev->ctx, rt->ghost));
            float gx = ev->x - pr.x + 10.0f;
            float gy = ev->y - pr.y - 16.0f;
            if (pr.w > 1.0f && pr.h > 1.0f) {
                ig_rect_t gr = ig_node_rect(ev->ctx, rt->ghost);
                float gw = gr.w > 1.0f ? gr.w : fminf(120.0f, pr.w);
                float gh = gr.h > 1.0f ? gr.h : fminf(32.0f, pr.h);
                gx = ig_clampf(gx, 0.0f, fmaxf(0.0f, pr.w - gw));
                gy = ig_clampf(gy, 0.0f, fmaxf(0.0f, pr.h - gh));
            }
            glx->inset_x = ig_px(gx);
            glx->inset_y = ig_px(gy);
        }
        ig_node_mark_dirty(ev->ctx, rt->ghost, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
    for (uint32_t i = 0u; i < rt->count; i++) {
        ig_rect_t r = ig_node_rect(ev->ctx, rt->rows[i]);
        if (ev->y >= r.y && ev->y <= r.y + r.h) {
            if (rt->drag_over != (int32_t)i) {
                rt->drag_over = (int32_t)i;
                ig_dnd_refresh_labels(ev->ctx, rt);
            }
            break;
        }
    }
}

static void ig_dnd_on_drop_row(ig_ev_t *ev, void *ud) {
    ig_dnd_row_ud_t *u = (ig_dnd_row_ud_t *)ud;
    u->rt->drag_over = (int32_t)u->slot_idx;
    ev->drop_accepted = true;
}

static void ig_dnd_on_end(ig_ev_t *ev, void *ud) {
    ig_dnd_row_ud_t *u = (ig_dnd_row_ud_t *)ud;
    ig_dnd_rt_t *rt = u->rt;
    int32_t from = rt->drag_from;
    int32_t to   = rt->drag_over;
    for (uint32_t i = 0u; i < rt->count; i++) {
        ig_rect_t r = ig_node_rect(ev->ctx, rt->rows[i]);
        if (ev->y >= r.y && ev->y <= r.y + r.h) {
            to = (int32_t)i;
            break;
        }
    }
    rt->drag_from = -1;
    rt->drag_over = -1;
    ig_node_set_display(ev->ctx, rt->ghost, IG_DISPLAY_NONE);

    if (from >= 0 && to >= 0 && from != to &&
        (uint32_t)from < rt->count && (uint32_t)to < rt->count) {
        ig_dnd_move_item(ev->ctx, rt, from, to, false);
    } else {
        ig_dnd_refresh_labels(ev->ctx, rt);
    }
}

ig_node_t ig_build_dnd_list(ig_ctx_t *ctx, const ig_dnd_list_t *spec) {
    ig_node_t box = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.4f),
                    .w = (spec && spec->w.unit != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f) },
        .role   = IG_A11Y_ROLE_LIST,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label : "Reorderable list",
    });
    if (!spec || spec->count == 0u || ig_node_is_null(box)) return box;

    ig_node_t wroot = find_win_root_for_node(ctx, box);
    if (ig_node_is_null(wroot)) wroot = box;
    ig_node_t proot = find_portal_root_for_node(ctx, box);
    if (ig_node_is_null(proot)) proot = wroot;

    ig_dnd_rt_t *rt = (ig_dnd_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_dnd_rt_t));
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
    rt->rows       = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->count, sizeof(ig_node_t));
    rt->lbls       = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->count, sizeof(ig_node_t));

    /* Floating ghost card under nearest portal root (or window root) */
    rt->ghost = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, proot, rt->ghost);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display     = IG_DISPLAY_NONE;
        li.pos         = IG_POS_ABSOLUTE;
        li.dir         = IG_DIR_ROW;
        li.align_items = IG_CENTER;
        li.gap_x       = ig_rem(0.45f);
        li.pad         = ig_pad_xy_rem(0.75f, 0.4f);
        ig_node_set_layout(ctx, rt->ghost, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind        = IG_BG_SOLID;
        st.bg_tok         = IG_TOK_ACCENT;
        st.radius         = ig_radii_all(ctx->tokens.rad_md);
        st.elev           = IG_ELEV_3;
        st.opacity        = 0.90f;
        st.z_index        = 900;
        st.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, rt->ghost, &st);
    }
    ig_builder_push(ctx, rt->ghost);
    ig_build_icon(ctx, IG_ICON_MENU, &(ig_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IG_TOK_ACCENT_ON });
    rt->ghost_lbl = ig_build_text(ctx, "", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_ON });
    ig_builder_pop(ctx);

    ig_builder_push(ctx, box);
    for (uint32_t i = 0u; i < spec->count; i++) {
        const char *lbl = spec->items[i] ? spec->items[i] : "";
        ig_node_t r = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.55f),
                        .pad = ig_pad_xy_rem(0.75f, 0.45f), .w = ig_pct(100.0f), .min_h = ig_rem(2.35f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.50f, .inner_rim = 0.12f },
            .role   = IG_A11Y_ROLE_LISTITEM, .a11y_label = lbl,
        });
        uint32_t ridx = 0u;
        if (ig_node_resolve(ctx, r, &ridx)) ctx->nodes.style_hot[ridx].cursor = (uint8_t)IG_CURSOR_GRAB;
        ig_a11y_set_states(ctx, r, IG_A11Y_STATE_FOCUSABLE, true);
        ig_builder_push(ctx, r);
        ig_build_icon(ctx, IG_ICON_MENU, &(ig_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IG_TOK_FG_SECONDARY });
        rt->lbls[i] = ig_build_text(ctx, lbl, &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
        ig_builder_pop(ctx);
        rt->rows[i] = r;

        ig_dnd_row_ud_t *ru = (ig_dnd_row_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_dnd_row_ud_t));
        if (ru) {
            ru->alloc = ctx->alloc; ru->rt = rt; ru->slot_idx = i;
            ig_on_cleanup(ctx, ig_dnd_ud_free, ru);
            ig_node_set_draggable(ctx, r, true, 0xD1D10001u, ru);
            ig_node_on(ctx, r, IG_EV_DRAG_START, false, ig_dnd_on_start,    ru);
            ig_node_on(ctx, r, IG_EV_DROP,       false, ig_dnd_on_drop_row, ru);
            ig_node_on(ctx, r, IG_EV_DRAG_END,   false, ig_dnd_on_end,      ru);
            ig_node_on(ctx, r, IG_EV_KEY_DOWN,   false, ig_dnd_row_key,     ru);
            ig_node_on(ctx, r, IG_EV_BLUR,       false, ig_dnd_row_blur,    ru);
        }
    }
    ig_builder_pop(ctx);

    rt->move_lid = ig_node_on(ctx, wroot, IG_EV_POINTER_MOVE, true, ig_dnd_on_move_over, rt);
    ig_on_cleanup(ctx, ig_dnd_cleanup, rt);
    ctx->build_last = box;
    return box;
}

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
} ig_modal_rt_t;

static void ig_modal_cleanup(void *ud) {
    ig_modal_rt_t *rt = (ig_modal_rt_t *)ud;
    if (!rt) return;
    ovl_set_open(rt->ctx, rt->is_drawer ? IG_OVL_DRAWER : IG_OVL_MODAL, &rt->ovl_counted, false);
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
    ovl_set_open(ctx, rt->is_drawer ? IG_OVL_DRAWER : IG_OVL_MODAL, &rt->ovl_counted, open);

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
        !ovl_higher_open(ev->ctx, rt->is_drawer ? IG_OVL_DRAWER : IG_OVL_MODAL) &&
        ig_node_eq(ig_focus_trap_current(ev->ctx), rt->dialog)) {
        ig_focus_enter_keyboard_mode(ev->ctx);
        ig_sig_set_bool(ev->ctx, rt->open, false);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static ig_node_t build_modal_or_drawer(ig_ctx_t *ctx, const char *title, ig_sig_t open_sig,
                                        ig_len_t width_len, bool is_drawer, bool from_left, bool dismiss_scrim) {
    ig_node_t par = ig_builder_parent(ctx);
    ig_node_t wroot = find_win_root_for_node(ctx, par);
    if (ig_node_is_null(wroot)) wroot = par;
    ig_node_t proot = find_portal_root_for_node(ctx, par);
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
    ig_node_t dlg = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir   = IG_DIR_COL,
            .pad   = ig_pad_rem(1.25f),
            .gap   = ig_rem(0.75f),
            .w     = is_drawer ? width_len : ig_pct(100.0f),
            .max_w = is_drawer ? ig_pct(90.0f) : width_len,
            .h     = is_drawer ? ig_pct(100.0f) : ig_auto(),
            .max_h = ig_pct(100.0f),
        },
        .style = {
            .bg_tok        = IG_TOK_SURFACE_POPOVER,
            .border_tok    = IG_TOK_BORDER_SUBTLE,
            .border_w      = 1.0f,
            .radius_rem    = is_drawer ? 0.0f : 0.85f,
            .elev          = IG_ELEV_3,
            .inner_rim     = is_drawer ? 0.12f : 0.155f,
            .backdrop_blur = 20.0f,
        },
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
    ig_node_t hdr = ig_build_row(ctx, &(ig_row_t){
        .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.5f), .w = ig_pct(100.0f),
    });
    {
        uint32_t hidx = 0u;
        if (ig_node_resolve(ctx, hdr, &hidx)) {
            ctx->nodes.layout_hot[hidx].flex_shrink = 0.0f;
        }
    }
    ig_builder_push(ctx, hdr);
    ig_node_t title_wrap = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .w = ig_grow(1.0f), .min_w = ig_px(0.0f) },
    });
    ig_builder_push(ctx, title_wrap);
    ig_build_text(ctx, title ? title : "Dialog", &(ig_text_t){
        .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
    });
    ig_builder_pop(ctx);
    ig_node_t close_btn = ig_build_icon_button(ctx, &(ig_icon_btn_t){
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

    ig_node_t body = ig_build_box(ctx, &(ig_box_t){
        .layout = {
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
        },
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
    ig_len_t mw = (spec->max_w.unit != IG_LEN_AUTO) ? spec->max_w : ig_rem(28.0f);
    return build_modal_or_drawer(ctx, spec->title, spec->open, mw, false, false, true);
}

ig_node_t ig_build_drawer(ig_ctx_t *ctx, const ig_drawer_t *spec) {
    if (!spec) return IG_NODE_NULL;
    ig_len_t w = (spec->width.unit != IG_LEN_AUTO) ? spec->width : ig_rem(20.0f);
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
    uint32_t    down_lid;
    uint32_t    key_lid;
    ig_sig_t   open;
    bool        is_open;
    bool        has_synced;
    bool        ovl_counted;
    bool        skip_restore_once;
} ig_pop_rt_t;

static void ig_pop_cleanup(void *ud) {
    ig_pop_rt_t *rt = (ig_pop_rt_t *)ud;
    if (!rt) return;
    ovl_set_open(rt->ctx, IG_OVL_POPOVER, &rt->ovl_counted, false);
    if (rt->is_open) {
        rt->is_open = false;
        if (node_is_descendant_of(rt->ctx, ig_focus_get(rt->ctx), rt->pop)) {
            ig_node_t target = ig_node_is_alive(rt->ctx, rt->prev_focus) ? rt->prev_focus
                              : (ig_node_is_alive(rt->ctx, rt->anchor) ? rt->anchor : IG_NODE_NULL);
            if (!ig_node_is_null(target)) ig_focus_set(rt->ctx, target);
            else                           ig_focus_clear(rt->ctx);
        }
    }
    if (rt->down_lid && ig_node_is_alive(rt->ctx, rt->win_root)) ig_node_off(rt->ctx, rt->win_root, rt->down_lid);
    if (rt->key_lid  && ig_node_is_alive(rt->ctx, rt->win_root)) ig_node_off(rt->ctx, rt->win_root, rt->key_lid);
    if (ig_node_is_alive(rt->ctx, rt->pop)) ig_node_destroy(rt->ctx, rt->pop);
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt);
}

static void ig_pop_sync(ig_ctx_t *ctx, void *ud) {
    ig_pop_rt_t *rt = (ig_pop_rt_t *)ud;
    bool open = !ig_sig_is_null(rt->open) && ig_sig_get_bool(ctx, rt->open);
    bool should_anim = rt->has_synced && open && !rt->is_open &&
                       ctx->layout_stats.layout_pass_count > 0u && !ig_calm_motion(ctx);
    rt->has_synced = true;

    ig_node_set_display(ctx, rt->pop, open ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    ovl_set_open(ctx, IG_OVL_POPOVER, &rt->ovl_counted, open);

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
            } else if (node_is_descendant_of(ctx, ig_focus_get(ctx), rt->pop)) {
                ig_focus_clear(ctx);
            }
        } else if (node_is_descendant_of(ctx, ig_focus_get(ctx), rt->pop)) {
            ig_focus_clear(ctx);
        }
    }
}

static void ig_pop_outside(ig_ev_t *ev, void *ud) {
    ig_pop_rt_t *rt = (ig_pop_rt_t *)ud;
    if (!ig_sig_get_bool(ev->ctx, rt->open)) return;
    if (!node_is_descendant_of(ev->ctx, ev->target, rt->pop) &&
        !node_is_descendant_of(ev->ctx, ev->target, rt->anchor)) {
        rt->skip_restore_once = true;
        ig_sig_set_bool(ev->ctx, rt->open, false);
    }
}

static void ig_pop_key(ig_ev_t *ev, void *ud) {
    ig_pop_rt_t *rt = (ig_pop_rt_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    if (!rt->is_open || !ig_sig_get_bool(ev->ctx, rt->open)) return;
    if (ovl_higher_open(ev->ctx, IG_OVL_POPOVER)) return;
    if (!ig_node_is_effectively_visible(ev->ctx, rt->pop)) return;

    if (ev->key == IG_KEY_ESCAPE) {
        ig_focus_enter_keyboard_mode(ev->ctx);
        rt->skip_restore_once = false;
        ig_sig_set_bool(ev->ctx, rt->open, false);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }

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
        ovl_set_open(ev->ctx, IG_OVL_POPOVER, &rt->ovl_counted, false);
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

ig_node_t ig_build_popover(ig_ctx_t *ctx, const ig_popover_t *spec) {
    if (!spec) return IG_NODE_NULL;
    ig_node_t ref   = !ig_node_is_null(spec->anchor) ? spec->anchor : ig_builder_parent(ctx);
    ig_node_t wroot = find_win_root_for_node(ctx, ref);
    if (ig_node_is_null(wroot)) return IG_NODE_NULL;
    ig_node_t proot = find_portal_root_for_node(ctx, ref);
    if (ig_node_is_null(proot)) proot = wroot;

    ig_node_t pop = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, proot, pop);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display          = IG_DISPLAY_NONE;
        li.pos              = IG_POS_ANCHORED;
        li.anchor           = spec->anchor;
        li.anchor_side      = spec->side;
        li.anchor_offset_px = 6.0f;
        li.flip_clamp       = true;
        li.dir              = IG_DIR_COL;
        li.pad              = ig_pad_rem(0.85f);
        li.gap_y            = ig_rem(0.5f);
        li.max_w            = (spec->max_w.unit != IG_LEN_AUTO) ? spec->max_w : ig_rem(20.0f);
        ig_node_set_layout(ctx, pop, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind          = IG_BG_SOLID;
        st.bg_tok           = IG_TOK_SURFACE_POPOVER;
        st.border_w         = 1.0f;
        st.border_tok       = IG_TOK_BORDER_SUBTLE;
        st.radius           = ig_radii_all(ctx->tokens.rad_md);
        st.elev             = IG_ELEV_3;
        st.inner_rim        = 0.15f;
        st.backdrop_blur_px = 18.0f;
        st.z_index          = 580;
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
        rt->down_lid = ig_node_on(ctx, wroot, IG_EV_POINTER_DOWN, true, ig_pop_outside, rt);
        rt->key_lid  = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN,     true, ig_pop_key,     rt);
        ig_on_cleanup(ctx, ig_pop_cleanup, rt);
        ig_effect_create(ctx, ig_pop_sync, rt);
    }
    ctx->build_last = pop;
    return pop;
}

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
    uint32_t                down_lid;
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

static ig_cmenu_owned_item_t *cmenu_clone_items(ig_alloc_t *a, const ig_menu_item_t *src,
                                                 uint32_t count, uint32_t depth) {
    if (!a || !src || count == 0u || depth >= IG_CMENU_MAX_DEPTH) return NULL;
    ig_cmenu_owned_item_t *dst = (ig_cmenu_owned_item_t *)ig_mem_calloc(a, count, sizeof(ig_cmenu_owned_item_t));
    if (!dst) return NULL;
    for (uint32_t i = 0u; i < count; i++) {
        dst[i].icon      = src[i].icon;
        dst[i].separator = src[i].separator;
        dst[i].disabled  = src[i].disabled;
        dst[i].on_select = src[i].on_select;
        dst[i].ud        = src[i].ud;
        if (src[i].label)    dst[i].label    = ig_strdup_alloc(a, src[i].label);
        if (src[i].shortcut) dst[i].shortcut = ig_strdup_alloc(a, src[i].shortcut);
        if (src[i].children && src[i].child_count > 0u && depth + 1u < IG_CMENU_MAX_DEPTH) {
            dst[i].children = cmenu_clone_items(a, src[i].children, src[i].child_count, depth + 1u);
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
        m->open = false;
        ovl_set_open(m->ctx, IG_OVL_MENU, &m->ovl_counted, false);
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
    void (*fn)(ig_ctx_t *, void *) = it->on_select;
    void *cb_ud = it->ud;
    ig_context_menu_close(m);
    if (fn) fn(ev->ctx, cb_ud);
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
        ig_node_t pr = find_portal_root_for_node(ctx, anchor_row);
        if (ig_node_is_alive(ctx, pr)) proot = pr;
    } else {
        ig_node_t hit = ig_hit_test(ctx, m->win, x, y, NULL);
        if (!ig_node_is_null(hit)) {
            ig_node_t pr = find_portal_root_for_node(ctx, hit);
            if (ig_node_is_alive(ctx, pr)) proot = pr;
        } else {
            ig_node_t pr = find_portal_root_for_node(ctx, ig_builder_parent(ctx));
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

        ig_rect_t bounds = portal_bounds_for_node(ctx, m->win, proot);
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
    ovl_set_open(ctx, IG_OVL_MENU, &m->ovl_counted, true);
}

static void cmenu_open_root(ig_context_menu_t *menu, float x, float y, ig_node_t anchor,
                            const ig_menu_item_t *items, uint32_t count) {
    if (!menu || !items || count == 0u) return;
    /* Deep-copy caller's item tree BEFORE closing old levels so stack-allocated arrays are 100% safe */
    ig_cmenu_owned_item_t *cloned = cmenu_clone_items(&menu->alloc, items, count, 0u);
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
    menu->prev_focus       = saved_prev;
    menu->owned_root_items = cloned;
    menu->owned_root_count = count;
    cmenu_open_level(menu, 0u, x, y, anchor, menu->owned_root_items, menu->owned_root_count);
}

static void cmenu_outside_down(ig_ev_t *ev, void *ud) {
    ig_context_menu_t *m = (ig_context_menu_t *)ud;
    if (!m->open) return;
    for (uint32_t l = 0u; l < m->depth; l++) {
        if (node_is_descendant_of(ev->ctx, ev->target, m->lvls[l].panel)) return;
    }
    m->restore_on_close = false;
    ig_context_menu_close(m);
}

static void cmenu_key_cap(ig_ev_t *ev, void *ud) {
    ig_context_menu_t *m = (ig_context_menu_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    if (!m->open || m->depth == 0u) return;
    if (ovl_higher_open(ev->ctx, IG_OVL_MENU)) return;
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
            void (*fn)(ig_ctx_t *, void *) = it->on_select;
            void *cb_ud = it->ud;
            m->restore_on_close = true;
            ig_context_menu_close(m);
            if (fn) fn(ev->ctx, cb_ud);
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
    if (m->down_lid && ig_node_is_alive(m->ctx, m->win_root)) ig_node_off(m->ctx, m->win_root, m->down_lid);
    if (m->key_lid  && ig_node_is_alive(m->ctx, m->win_root)) ig_node_off(m->ctx, m->win_root, m->key_lid);
    ig_alloc_t a = m->alloc;
    ig_mem_free(&a, m);
}

ig_context_menu_t *ig_context_menu_create(ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx) return NULL;
    ig_node_t wroot = ig_win_root(ctx, win);
    if (ig_node_is_null(wroot)) return NULL;
    ig_context_menu_t *m = (ig_context_menu_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_context_menu_t));
    if (!m) return NULL;
    ig_node_t proot = find_portal_root_for_node(ctx, ig_builder_parent(ctx));
    if (!ig_node_is_alive(ctx, proot)) proot = wroot;
    m->alloc       = ctx->alloc;
    m->ctx         = ctx;
    m->win         = win;
    m->win_root    = wroot;
    m->portal_root = proot;
    m->down_lid    = ig_node_on(ctx, wroot, IG_EV_POINTER_DOWN, true, cmenu_outside_down, m);
    m->key_lid  = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN,     true, cmenu_key_cap,      m);
    ig_on_cleanup(ctx, cmenu_cleanup, m);
    return m;
}

void ig_context_menu_open(ig_context_menu_t *menu, float x, float y,
                           const ig_menu_item_t *items, uint32_t count) {
    cmenu_open_root(menu, x, y, IG_NODE_NULL, items, count);
}

void ig_context_menu_open_at_node(ig_context_menu_t *menu, ig_node_t anchor,
                                   const ig_menu_item_t *items, uint32_t count) {
    cmenu_open_root(menu, 0.0f, 0.0f, anchor, items, count);
}

void ig_context_menu_close(ig_context_menu_t *menu) {
    if (menu) cmenu_close_from(menu, 0u);
}

bool ig_context_menu_is_open(const ig_context_menu_t *menu) {
    return menu ? menu->open : false;
}

/* ==================== 26. Viewport-Clamped Tooltip Manager ==================== */

struct ig_tooltip_mgr {
    ig_alloc_t alloc;
    ig_ctx_t  *ctx;
    ig_win_t   win;
    ig_node_t  win_root;
    ig_node_t  portal_root;
    ig_node_t  tip_box;
    ig_node_t  tip_txt;
    ig_node_t  active_target;
    ig_node_t  pending_target;
    char       *pending_text;
    ig_timer_t pending_timer;
    uint64_t    delay_ms;
};

typedef struct {
    ig_alloc_t        alloc;
    ig_tooltip_mgr_t *mgr;
    ig_node_t         target;
    char              *text;
} ig_tip_bind_t;

static void tip_cancel_pending(ig_tooltip_mgr_t *m) {
    if (!m) return;
    if (!ig_timer_is_null(m->pending_timer)) {
        if (m->ctx) ig_timer_cancel(m->ctx, m->pending_timer);
        m->pending_timer = IG_TIMER_NULL;
    }
    m->pending_target = IG_NODE_NULL;
    if (m->pending_text) {
        ig_mem_free(&m->alloc, m->pending_text);
        m->pending_text = NULL;
    }
}

static void tip_mgr_cleanup(void *ud) {
    ig_tooltip_mgr_t *m = (ig_tooltip_mgr_t *)ud;
    if (!m) return;
    tip_cancel_pending(m);
    if (m->ctx) {
        for (uint32_t i = 0u; i < m->ctx->wins.count; i++) {
            if (m->ctx->wins.svc_tooltips[i] == m) m->ctx->wins.svc_tooltips[i] = NULL;
        }
    }
    if (ig_node_is_alive(m->ctx, m->tip_box)) ig_node_destroy(m->ctx, m->tip_box);
    ig_alloc_t a = m->alloc;
    ig_mem_free(&a, m);
}

static void tip_bind_free(void *ud) {
    ig_tip_bind_t *b = (ig_tip_bind_t *)ud;
    if (!b) return;
    ig_alloc_t a = b->alloc;
    ig_mem_free(&a, b->text);
    ig_mem_free(&a, b);
}

static void tip_delay_timer_cb(ig_ctx_t *ctx, void *ud) {
    ig_tooltip_mgr_t *m = (ig_tooltip_mgr_t *)ud;
    if (!m) return;
    m->pending_timer = IG_TIMER_NULL;
    ig_node_t target = m->pending_target;
    char      *text   = m->pending_text;
    m->pending_target = IG_NODE_NULL;
    m->pending_text   = NULL;
    if (text && text[0] && ig_node_is_alive(ctx, target)) {
        ig_tooltip_show_for(m, target, text);
    }
    ig_mem_free(&m->alloc, text);
}

static void tip_schedule_show(ig_tooltip_mgr_t *m, ig_node_t target, const char *text) {
    if (!m || !text || !text[0] || !ig_node_is_alive(m->ctx, target)) return;
    if (m->delay_ms == 0u) {
        ig_tooltip_show_for(m, target, text);
        return;
    }
    tip_cancel_pending(m);
    if (!ig_node_is_null(m->active_target) && !ig_node_eq(m->active_target, target)) {
        m->active_target = IG_NODE_NULL;
        ig_node_set_display(m->ctx, m->tip_box, IG_DISPLAY_NONE);
        ig_node_t park = ig_node_is_alive(m->ctx, m->portal_root) ? m->portal_root : m->win_root;
        if (ig_node_is_alive(m->ctx, m->tip_box) && ig_node_is_alive(m->ctx, park) &&
            !ig_node_eq(ig_node_parent(m->ctx, m->tip_box), park)) {
            ig_node_append(m->ctx, park, m->tip_box);
        }
    }
    m->pending_target = target;
    m->pending_text   = ig_strdup_alloc(&m->alloc, text);
    m->pending_timer  = ig_timer_after(m->ctx, m->delay_ms, tip_delay_timer_cb, m);
}

static void tip_enter(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_tip_bind_t *b = (ig_tip_bind_t *)ud;
    if (!b || !b->mgr) return;
    tip_schedule_show(b->mgr, b->target, b->text);
}

static void tip_focus_show(ig_ev_t *ev, void *ud) {
    if (!ev || !ev->ctx || !ev->ctx->keyboard_mode) return;
    ig_tip_bind_t *b = (ig_tip_bind_t *)ud;
    if (!b || !b->mgr) return;
    ig_tooltip_show_for(b->mgr, b->target, b->text);
}

static void tip_hide(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_tip_bind_t *b = (ig_tip_bind_t *)ud;
    if (!b || !b->mgr) return;
    ig_tooltip_hide_for(b->mgr, b->target);
}

static bool tip_ensure_nodes(ig_tooltip_mgr_t *m, ig_node_t host) {
    if (!m || !m->ctx || !ig_node_is_alive(m->ctx, host)) return false;
    ig_ctx_t *ctx = m->ctx;
    if (ig_node_is_alive(ctx, m->tip_box) && ig_node_is_alive(ctx, m->tip_txt)) {
        if (!ig_node_eq(ig_node_parent(ctx, m->tip_box), host)) {
            ig_node_append(ctx, host, m->tip_box);
        }
        return true;
    }
    if (ig_node_is_alive(ctx, m->tip_box)) ig_node_destroy(ctx, m->tip_box);
    ig_scope_t sc = ctx->root_scope;
    uint32_t widx = 0u;
    if (ig_win_resolve(ctx, m->win, &widx) &&
        !ig_scope_is_null(ctx->wins.svc_scope[widx]) &&
        ig_scope_is_alive(ctx, ctx->wins.svc_scope[widx])) {
        sc = ctx->wins.svc_scope[widx];
    }
    ig_node_t saved_last = ctx->build_last;
    ig_scope_push(ctx, sc);
    m->tip_box = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, host, m->tip_box);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display          = IG_DISPLAY_NONE;
        li.pos              = IG_POS_ANCHORED;
        li.anchor_side      = IG_SIDE_TOP;
        li.anchor_offset_px = 6.0f;
        li.flip_clamp       = true;
        li.pad              = ig_pad_xy_rem(0.6f, 0.35f);
        li.max_w            = ig_rem(18.0f);
        ig_node_set_layout(ctx, m->tip_box, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind          = IG_BG_SOLID;
        st.bg_tok           = IG_TOK_SURFACE_POPOVER;
        st.border_w         = 1.0f;
        st.border_tok       = IG_TOK_BORDER_SUBTLE;
        st.radius           = ig_radii_all(ctx->tokens.rad_sm);
        st.elev             = IG_ELEV_3;
        st.inner_rim        = 0.14f;
        st.backdrop_blur_px = 16.0f;
        st.z_index          = 920;
        st.pointer_events   = IG_PE_NONE;
        ig_node_set_style(ctx, m->tip_box, &st);
        ig_a11y_set_role(ctx, m->tip_box, IG_A11Y_ROLE_TOOLTIP);
    }
    IG_MOUNT(ctx, m->tip_box) {
        m->tip_txt = ig_build_text(ctx, "", &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .non_selectable = true,
        });
    }
    ig_scope_pop(ctx);
    ctx->build_last = saved_last;
    return ig_node_is_alive(ctx, m->tip_box) && ig_node_is_alive(ctx, m->tip_txt);
}

ig_tooltip_mgr_t *ig_tooltip_mgr_create(ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx) return NULL;
    ig_node_t wroot = ig_win_root(ctx, win);
    if (ig_node_is_null(wroot)) return NULL;
    ig_tooltip_mgr_t *m = (ig_tooltip_mgr_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_tooltip_mgr_t));
    if (!m) return NULL;
    ig_node_t proot = find_portal_root_for_node(ctx, ig_builder_parent(ctx));
    if (!ig_node_is_alive(ctx, proot)) proot = wroot;
    m->alloc       = ctx->alloc;
    m->ctx         = ctx;
    m->win         = win;
    m->win_root    = wroot;
    m->portal_root = proot;
    m->delay_ms    = 450u;
    (void)tip_ensure_nodes(m, proot);
    ig_on_cleanup(ctx, tip_mgr_cleanup, m);
    return m;
}

void ig_tooltip_mgr_set_delay_ms(ig_tooltip_mgr_t *mgr, uint64_t delay_ms) {
    if (mgr) mgr->delay_ms = delay_ms;
}

void ig_tooltip_show_for(ig_tooltip_mgr_t *mgr, ig_node_t target, const char *text) {
    if (!mgr || !text || !text[0] || !ig_node_is_alive(mgr->ctx, target)) return;
    tip_cancel_pending(mgr);
    ig_node_t proot = find_portal_root_for_node(mgr->ctx, target);
    if (!ig_node_is_alive(mgr->ctx, proot)) proot = mgr->win_root;
    if (!tip_ensure_nodes(mgr, proot)) return;
    mgr->active_target = target;
    ig_node_set_text(mgr->ctx, mgr->tip_txt, text);
    uint32_t tidx = 0u;
    if (ig_node_resolve(mgr->ctx, mgr->tip_box, &tidx)) {
        ig_layout_ext_t *tlx = ig_node_layout_ext_ensure(mgr->ctx, tidx);
        if (tlx) tlx->anchor = target;
        mgr->ctx->nodes.layout_hot[tidx].display = (uint8_t)IG_DISPLAY_FLEX;
        ig_node_mark_dirty(mgr->ctx, mgr->tip_box, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
}

void ig_tooltip_hide_for(ig_tooltip_mgr_t *mgr, ig_node_t target) {
    if (!mgr) return;
    if (ig_node_eq(mgr->pending_target, target)) {
        tip_cancel_pending(mgr);
    }
    if (ig_node_eq(mgr->active_target, target)) {
        mgr->active_target = IG_NODE_NULL;
        ig_node_set_display(mgr->ctx, mgr->tip_box, IG_DISPLAY_NONE);
        ig_node_t park = ig_node_is_alive(mgr->ctx, mgr->portal_root) ? mgr->portal_root : mgr->win_root;
        if (ig_node_is_alive(mgr->ctx, mgr->tip_box) && ig_node_is_alive(mgr->ctx, park) &&
            !ig_node_eq(ig_node_parent(mgr->ctx, mgr->tip_box), park)) {
            ig_node_append(mgr->ctx, park, mgr->tip_box);
        }
    }
}

bool ig_tooltip_is_visible(const ig_tooltip_mgr_t *mgr) {
    if (!mgr || !mgr->ctx) return false;
    uint32_t tidx = 0u;
    if (!ig_node_resolve(mgr->ctx, mgr->tip_box, &tidx)) return false;
    return mgr->ctx->nodes.layout_hot[tidx].display != (uint8_t)IG_DISPLAY_NONE;
}

const char *ig_tooltip_active_text(const ig_tooltip_mgr_t *mgr) {
    if (!ig_tooltip_is_visible(mgr)) return "";
    return ig_node_get_text(mgr->ctx, mgr->tip_txt);
}

ig_rect_t ig_tooltip_active_rect(const ig_tooltip_mgr_t *mgr) {
    ig_rect_t z = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (!ig_tooltip_is_visible(mgr)) return z;
    return ig_node_rect(mgr->ctx, mgr->tip_box);
}

ig_node_t ig_tooltip_active_target(const ig_tooltip_mgr_t *mgr) {
    if (!ig_tooltip_is_visible(mgr)) return IG_NODE_NULL;
    return mgr->active_target;
}

static void ellipsis_tip_enter(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx) return;
    ig_ctx_t *ctx = ev->ctx;
    ig_node_t node = ev->current_target;
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
    if (!cn || (cn->overflow != IG_TEXT_ELLIPSIS && !(cn->wrap && cn->max_lines > 0u))) return;
    if (ev->type == IG_EV_FOCUS && !ctx->keyboard_mode) return;
    if (!ig_text_node_is_truncated(ctx, idx)) return;
    ig_win_t win = !ig_win_is_null(ev->win) ? ev->win : find_win_handle_for_node(ctx, node);
    if (ig_win_is_null(win)) return;
    ig_tooltip_mgr_t *mgr = ig_win_tooltips(ctx, win);
    if (mgr && cn->text) {
        if (ev->type == IG_EV_FOCUS) {
            ig_tooltip_show_for(mgr, node, cn->text);
        } else {
            tip_schedule_show(mgr, node, cn->text);
        }
    }
}

static void ellipsis_tip_leave(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx) return;
    ig_ctx_t *ctx = ev->ctx;
    ig_node_t node = ev->current_target;
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_win_t win = !ig_win_is_null(ev->win) ? ev->win : find_win_handle_for_node(ctx, node);
    uint32_t widx = 0u;
    if (ig_win_resolve(ctx, win, &widx) && ctx->wins.svc_tooltips[widx]) {
        ig_tooltip_hide_for((ig_tooltip_mgr_t *)ctx->wins.svc_tooltips[widx], node);
    }
}

void ig_ellipsis_wire_tooltip(ig_ctx_t *ctx, ig_node_t node) {
    if (!ctx || !ig_node_is_alive(ctx, node)) return;
    ig_node_on_passive(ctx, node, IG_EV_POINTER_ENTER, false, ellipsis_tip_enter, NULL);
    ig_node_on_passive(ctx, node, IG_EV_POINTER_LEAVE, false, ellipsis_tip_leave, NULL);
    ig_node_on_passive(ctx, node, IG_EV_POINTER_DOWN,  false, ellipsis_tip_leave, NULL);
    ig_node_on_passive(ctx, node, IG_EV_CLICK,         false, ellipsis_tip_leave, NULL);
    ig_node_on_passive(ctx, node, IG_EV_FOCUS,         false, ellipsis_tip_enter, NULL);
    ig_node_on_passive(ctx, node, IG_EV_BLUR,          false, ellipsis_tip_leave, NULL);
}

void ig_tooltip_attach(ig_tooltip_mgr_t *mgr, ig_node_t target, const char *text) {
    if (!mgr || !text || !text[0] || !ig_node_is_alive(mgr->ctx, target)) return;
    ig_tip_bind_t *b = (ig_tip_bind_t *)ig_mem_calloc(&mgr->alloc, 1u, sizeof(ig_tip_bind_t));
    if (!b) return;
    b->alloc  = mgr->alloc;
    b->mgr    = mgr;
    b->target = target;
    b->text   = ig_strdup_alloc(&mgr->alloc, text);
    ig_on_cleanup(mgr->ctx, tip_bind_free, b);
    ig_node_on_passive(mgr->ctx, target, IG_EV_POINTER_ENTER, false, tip_enter,      b);
    ig_node_on_passive(mgr->ctx, target, IG_EV_POINTER_LEAVE, false, tip_hide,       b);
    ig_node_on_passive(mgr->ctx, target, IG_EV_POINTER_DOWN,  false, tip_hide,       b);
    ig_node_on_passive(mgr->ctx, target, IG_EV_CLICK,         false, tip_hide,       b);
    ig_node_on_passive(mgr->ctx, target, IG_EV_FOCUS,         false, tip_focus_show, b);
    ig_node_on_passive(mgr->ctx, target, IG_EV_BLUR,          false, tip_hide,       b);
}

/* ==================== 27. Toast Manager ==================== */

#define IG_TOAST_MAX_VISIBLE 3u

typedef struct {
    ig_toast_mgr_t *mgr;
    ig_node_t       card;
    ig_timer_t      timer;
    uint64_t         seq;
    bool             active;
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
    ig_rect_t bounds = portal_bounds_for_node(m->ctx, m->win, host);
    float ww = bounds.w, wh = bounds.h;
    float rem = (m->ctx->tokens.rem_px > 1.0f) ? m->ctx->tokens.rem_px : 16.0f;
    ig_align_t want_just  = IG_END;
    ig_align_t want_align = IG_END;
    ig_node_t fn = ig_focus_get(m->ctx);
    if (!ig_node_is_null(fn) && ig_node_is_alive(m->ctx, fn) &&
        !node_is_descendant_of(m->ctx, fn, m->stack)) {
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
    ig_node_t proot = find_portal_root_for_node(ctx, ig_builder_parent(ctx));
    if (!ig_node_is_alive(ctx, proot)) proot = wroot;
    ig_toast_mgr_t *m = (ig_toast_mgr_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_toast_mgr_t));
    if (!m) return NULL;
    m->alloc     = ctx->alloc;
    m->ctx       = ctx;
    m->win       = win;
    m->win_root  = wroot;
    m->host_root = proot;
    (void)toast_ensure_stack(m);
    m->focus_lid = ig_node_on(ctx, wroot, IG_EV_FOCUS, true, toast_focus_cap, m);
    ig_on_cleanup(ctx, toast_mgr_cleanup, m);
    return m;
}

void ig_toast_push(ig_toast_mgr_t *mgr, const char *message, ig_tone_t tone, uint64_t duration_ms) {
    if (!mgr || !message || !message[0]) return;
    if (!toast_ensure_stack(mgr)) return;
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
    it->seq    = ++mgr->next_seq;
    it->active = true;
    mgr->active_count++;

    ig_ctx_t *ctx = mgr->ctx;
    ig_rect_t bounds = portal_bounds_for_node(ctx, mgr->win, ig_node_parent(ctx, mgr->stack));
    float rem = (ctx->tokens.rem_px > 1.0f) ? ctx->tokens.rem_px : 16.0f;
    float max_card_w = fminf(rem * 22.0f, fmaxf(rem * 10.0f, bounds.w - rem * 2.0f));
    IG_MOUNT(ctx, mgr->stack) {
        it->card = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.6f),
                        .pad = ig_pad_xy_rem(0.85f, 0.55f), .max_w = ig_px(max_card_w) },
            .style  = { .bg_tok = IG_TOK_SURFACE_POPOVER, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.60f, .elev = IG_ELEV_3,
                        .inner_rim = 0.15f, .backdrop_blur = 18.0f },
            .role   = IG_A11Y_ROLE_ALERT, .a11y_label = message,
        });
        ig_builder_push(ctx, it->card);
        ig_build_icon(ctx, (tone == IG_TONE_DANGER) ? IG_ICON_ERROR
                          : (tone == IG_TONE_WARNING ? IG_ICON_WARNING : IG_ICON_INFO),
                       &(ig_icon_spec_t){ .size_rem = 1.0f, .fg_tok = tone_fg_tok(tone) });
        ig_build_text(ctx, message, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
        ig_build_icon_button_plain_(ctx, &(ig_icon_btn_t){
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
}

uint32_t ig_toast_active_count(const ig_toast_mgr_t *mgr) {
    return mgr ? mgr->active_count : 0u;
}

/* ==================== 28. Fuzzy Command Palette (Ctrl+K / ':') ==================== */

typedef struct {
    uint32_t           id;
    char              *category;
    char              *label;
    char              *shortcut;
    ig_palette_cmd_fn fn;
    void              *ud;
} ig_pal_cmd_t;

typedef struct {
    uint32_t cmd_idx;
    int      score;
} ig_pal_match_t;

#define IG_PAL_MAX_ROWS 8u

struct ig_palette {
    ig_alloc_t      alloc;
    ig_ctx_t       *ctx;
    ig_win_t        win;
    ig_node_t       win_root;
    ig_node_t       portal_root;
    ig_node_t       scrim;
    ig_node_t       card;
    ig_node_t       results_list;
    ig_node_t       input_node;
    ig_doc_t        query_doc;
    ig_node_t       row_nodes[IG_PAL_MAX_ROWS];
    ig_node_t       row_cats[IG_PAL_MAX_ROWS];
    ig_node_t       row_lbls[IG_PAL_MAX_ROWS];
    ig_node_t       row_keys[IG_PAL_MAX_ROWS];
    ig_node_t       empty_row;
    uint32_t         key_lid;

    ig_pal_cmd_t   *cmds;
    uint32_t         cmd_count;
    uint32_t         cmd_cap;
    ig_pal_match_t *matches;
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
    ig_alloc_t    alloc;
    ig_palette_t *pal;
    uint32_t       row;
} ig_pal_row_ud_t;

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

static void pal_sync_rows(ig_palette_t *p) {
    if (!p) return;
    if (p->selected < 0) p->selected = 0;
    if (p->match_count == 0u) {
        p->selected   = 0;
        p->scroll_off = 0u;
    } else {
        if ((uint32_t)p->selected >= p->match_count) p->selected = (int32_t)p->match_count - 1;
        uint32_t sel_u = (uint32_t)p->selected;
        if (sel_u < p->scroll_off) p->scroll_off = sel_u;
        if (sel_u >= p->scroll_off + IG_PAL_MAX_ROWS) p->scroll_off = sel_u - IG_PAL_MAX_ROWS + 1u;
        if (p->match_count <= IG_PAL_MAX_ROWS) p->scroll_off = 0u;
        else if (p->scroll_off + IG_PAL_MAX_ROWS > p->match_count) p->scroll_off = p->match_count - IG_PAL_MAX_ROWS;
    }

    for (uint32_t r = 0u; r < IG_PAL_MAX_ROWS; r++) {
        uint32_t mi = p->scroll_off + r;
        if (mi < p->match_count) {
            const ig_pal_cmd_t *c = &p->cmds[p->matches[mi].cmd_idx];
            bool sel = ((int32_t)mi == p->selected);
            ig_node_set_display(p->ctx, p->row_nodes[r], IG_DISPLAY_FLEX);
            {
                ig_style_t rst = *ig_node_get_style(p->ctx, p->row_nodes[r]);
                rst.bg_kind    = sel ? IG_BG_SOLID : IG_BG_NONE;
                rst.bg_tok     = sel ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE;
                rst.border_w   = sel ? 1.0f : 0.0f;
                rst.border_tok = sel ? IG_TOK_BORDER_SUBTLE : IG_TOK_NONE;
                rst.inner_rim  = sel ? 0.14f : 0.0f;
                ig_node_set_style(p->ctx, p->row_nodes[r], &rst);
            }
            ig_a11y_set_states(p->ctx, p->row_nodes[r], IG_A11Y_STATE_SELECTED, sel);
            ig_a11y_set_label(p->ctx, p->row_nodes[r], c->label ? c->label : "Command");
            ig_node_set_text(p->ctx, p->row_cats[r], c->category ? c->category : "");
            ig_node_set_text(p->ctx, p->row_lbls[r], c->label ? c->label : "");
            ig_node_set_text(p->ctx, p->row_keys[r], c->shortcut ? c->shortcut : "");
            ig_color_tok_t mt = sel ? IG_TOK_ACCENT_FG : IG_TOK_FG_TERTIARY;
            ig_node_set_text_style(p->ctx, p->row_cats[r], IG_TYPE_SMALL, mt, ig_rgba(0, 0, 0, 0), false);
            ig_node_set_text_style(p->ctx, p->row_lbls[r], IG_TYPE_BODY,  IG_TOK_FG_PRIMARY, ig_rgba(0, 0, 0, 0), false);
            ig_node_set_text_style(p->ctx, p->row_keys[r], IG_TYPE_SMALL, mt, ig_rgba(0, 0, 0, 0), false);
        } else {
            ig_node_set_display(p->ctx, p->row_nodes[r], IG_DISPLAY_NONE);
        }
    }
    if (!ig_node_is_null(p->empty_row)) {
        ig_node_set_display(p->ctx, p->empty_row,
                             p->match_count == 0u ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    }
}

static void pal_update_matches(ig_palette_t *p) {
    ig_str_buf_t qb;
    ig_str_buf_init(&qb, p->alloc);
    (void)ig_doc_get_text(p->ctx, p->query_doc, &qb);
    const char *q = ig_str_buf_cstr(&qb);

    if (p->cmd_count > p->match_cap) {
        ig_pal_match_t *nm = (ig_pal_match_t *)ig_mem_realloc(&p->alloc, p->matches,
                                                                 (size_t)p->cmd_count * sizeof(ig_pal_match_t));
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
        ig_pal_match_t key = p->matches[i];
        uint32_t j = i;
        while (j > 0u && p->matches[j - 1u].score < key.score) {
            p->matches[j] = p->matches[j - 1u];
            j--;
        }
        p->matches[j] = key;
    }
    p->refilter_gen++;
    pal_sync_rows(p);
    ig_str_buf_free(&qb);
}

static void pal_row_enter(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_pal_row_ud_t *ru = (ig_pal_row_ud_t *)ud;
    if (!ru || !ru->pal) return;
    uint32_t mi = ru->pal->scroll_off + ru->row;
    if (mi < ru->pal->match_count && ru->pal->selected != (int32_t)mi) {
        ru->pal->selected = (int32_t)mi;
        pal_sync_rows(ru->pal);
    }
}

static void pal_execute_row(ig_palette_t *p, uint32_t row_idx) {
    if (row_idx >= p->match_count) return;
    ig_ctx_t *ctx = p->ctx;
    ig_pal_cmd_t c = p->cmds[p->matches[row_idx].cmd_idx];
    ig_palette_close(p);
    if (c.fn) c.fn(ctx, c.id, c.ud);
}

static void pal_on_query_change(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    ig_palette_t *p = (ig_palette_t *)ud;
    p->selected = 0;
    pal_update_matches(p);
}

static void pal_on_submit(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    ig_palette_t *p = (ig_palette_t *)ud;
    if (p->match_count > 0u) pal_execute_row(p, (uint32_t)p->selected);
}

static void pal_row_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_pal_row_ud_t *ru = (ig_pal_row_ud_t *)ud;
    pal_execute_row(ru->pal, ru->pal->scroll_off + ru->row);
}

static void pal_row_ud_free(void *ud) {
    ig_pal_row_ud_t *ru = (ig_pal_row_ud_t *)ud;
    if (!ru) return;
    ig_alloc_t a = ru->alloc;
    ig_mem_free(&a, ru);
}

static void pal_scrim_down(ig_ev_t *ev, void *ud) {
    ig_palette_t *p = (ig_palette_t *)ud;
    if (ig_node_eq(ev->target, p->scrim)) ig_palette_close(p);
}

static void pal_key_cap(ig_ev_t *ev, void *ud) {
    ig_palette_t *p = (ig_palette_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    uint32_t ch = (ev->key >= IG_KEY_CHAR) ? (ev->key - IG_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';

    uint32_t sflags = ig_ctx_shortcut_flags(ev->ctx);
    if ((ev->mods & (IG_MOD_CTRL | IG_MOD_SUPER)) != 0u && (ev->mods & IG_MOD_ALT) == 0u && ch == 'k') {
        if (p->open) ig_palette_close(p);
        else         ig_palette_open(p);
        ev->stop_propagation = true; ev->prevent_default = true;
        return;
    }
    if (!p->open && !(sflags & IG_SHORTCUT_DISABLE_BARE_KEYS) &&
        ch == ':' && (ev->mods & (IG_MOD_CTRL | IG_MOD_ALT | IG_MOD_SUPER)) == 0u &&
        !ig_focus_is_text_input(ev->ctx) &&
        !ovl_higher_open(ev->ctx, IG_OVL_COUNT)) {
        ig_palette_open(p);
        ev->stop_propagation = true; ev->prevent_default = true;
        return;
    }
    if (!p->open) return;
    if (ovl_higher_open(ev->ctx, IG_OVL_PALETTE)) return;

    if (ev->key == IG_KEY_ESCAPE) {
        ig_palette_close(p);
        ev->stop_propagation = true; ev->prevent_default = true;
    } else if (ev->key == IG_KEY_DOWN ||
               (ev->key == IG_KEY_TAB && (ev->mods & IG_MOD_SHIFT) == 0u)) {
        ig_focus_enter_keyboard_mode(ev->ctx);
        if (p->match_count > 0u) {
            p->selected = (p->selected + 1) % (int32_t)p->match_count;
            pal_sync_rows(p);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
    } else if (ev->key == IG_KEY_UP ||
               (ev->key == IG_KEY_TAB && (ev->mods & IG_MOD_SHIFT) != 0u)) {
        ig_focus_enter_keyboard_mode(ev->ctx);
        if (p->match_count > 0u) {
            p->selected = (p->selected - 1 + (int32_t)p->match_count) % (int32_t)p->match_count;
            pal_sync_rows(p);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
    }
}

static void pal_cleanup(void *ud) {
    ig_palette_t *p = (ig_palette_t *)ud;
    if (!p) return;
    ovl_set_open(p->ctx, IG_OVL_PALETTE, &p->ovl_counted, false);
    if (p->ctx) {
        for (uint32_t i = 0u; i < p->ctx->wins.count; i++) {
            if (p->ctx->wins.svc_palette[i] == p) p->ctx->wins.svc_palette[i] = NULL;
        }
    }
    if (p->trapped) { ig_focus_trap_pop_node(p->ctx, p->card, true); p->trapped = false; }
    if (p->key_lid && ig_node_is_alive(p->ctx, p->win_root)) ig_node_off(p->ctx, p->win_root, p->key_lid);
    if (ig_node_is_alive(p->ctx, p->scrim)) ig_node_destroy(p->ctx, p->scrim);
    if (!ig_doc_is_null(p->query_doc)) ig_doc_destroy(p->ctx, p->query_doc);
    ig_alloc_t a = p->alloc;
    for (uint32_t i = 0u; i < p->cmd_count; i++) {
        ig_mem_free(&a, p->cmds[i].category);
        ig_mem_free(&a, p->cmds[i].label);
        ig_mem_free(&a, p->cmds[i].shortcut);
    }
    ig_mem_free(&a, p->cmds);
    ig_mem_free(&a, p->matches);
    ig_mem_free(&a, p);
}

ig_palette_t *ig_palette_create(ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx) return NULL;
    ig_node_t wroot = ig_win_root(ctx, win);
    if (ig_node_is_null(wroot)) return NULL;
    ig_node_t proot = find_portal_root_for_node(ctx, ig_builder_parent(ctx));
    if (!ig_node_is_alive(ctx, proot)) proot = wroot;
    ig_palette_t *p = (ig_palette_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_palette_t));
    if (!p) return NULL;
    p->alloc       = ctx->alloc;
    p->ctx         = ctx;
    p->win         = win;
    p->win_root    = wroot;
    p->portal_root = proot;
    p->query_doc   = ig_doc_create(ctx, "");

    p->scrim = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, proot, p->scrim);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display     = IG_DISPLAY_NONE;
        li.pos         = IG_POS_ABSOLUTE;
        li.inset_x     = ig_px(0.0f);
        li.inset_y     = ig_px(0.0f);
        li.width       = ig_pct(100.0f);
        li.height      = ig_pct(100.0f);
        li.dir         = IG_DIR_COL;
        li.align_items = IG_CENTER;
        li.pad         = ig_pad_trbl_rem(4.0f, 1.0f, 1.0f, 1.0f);
        ig_node_set_layout(ctx, p->scrim, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind = IG_BG_SOLID;
        st.bg_tok  = IG_TOK_SURFACE_SCRIM;
        st.z_index = 800;
        ig_node_set_style(ctx, p->scrim, &st);
    }

    IG_MOUNT(ctx, p->scrim) {
        p->card = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(0.75f), .gap = ig_rem(0.45f),
                        .w = ig_pct(100.0f), .max_w = ig_rem(34.0f), .max_h = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_POPOVER, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.85f, .elev = IG_ELEV_3,
                        .inner_rim = 0.155f, .backdrop_blur = 20.0f },
            .role   = IG_A11Y_ROLE_DIALOG, .a11y_label = "Command Palette",
        });
        ig_a11y_set_states(ctx, p->card, IG_A11Y_STATE_MODAL, true);
        ig_builder_push(ctx, p->card);

        /* Recessed search bar row at top */
        ig_node_t search_bar = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.55f),
                        .pad = ig_pad_xy_rem(0.25f, 0.0f), .w = ig_pct(100.0f), .no_shrink = true },
            .style  = { .bg_tok = IG_TOK_NONE, .border_tok = IG_TOK_NONE, .border_w = 0.0f },
        });
        ig_builder_push(ctx, search_bar);
        ig_build_icon(ctx, IG_ICON_SEARCH, &(ig_icon_spec_t){
            .size_rem = 0.95f, .fg_tok = IG_TOK_FG_TERTIARY,
        });
        p->input_node = ig_build_textfield(ctx, &(ig_textfield_t){
            .doc = p->query_doc, .placeholder = "Type a command...", .a11y_label = "Command palette search",
            .w = ig_grow(1.0f),
            .on_change = pal_on_query_change, .on_submit = pal_on_submit, .ud = p,
        });
        {
            uint32_t iidx = 0u;
            if (ig_node_resolve(ctx, p->input_node, &iidx)) {
                ctx->nodes.layout_hot[iidx].flex_grow   = 1.0f;
                ctx->nodes.layout_hot[iidx].flex_shrink = 1.0f;
                ig_layout_ext_t *ilx = ig_node_layout_ext_ensure(ctx, iidx);
                if (ilx) ilx->min_w = ig_px(0.0f);
                ctx->nodes.style_hot[iidx].border_w   = 0.0f;
                ctx->nodes.style_hot[iidx].border_tok = (uint8_t)IG_TOK_NONE;
            }
        }
        ig_builder_pop(ctx);

        ig_build_box(ctx, &(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .no_shrink = true },
            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
        });

        p->results_list = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.18f), .w = ig_pct(100.0f),
                        .h = ig_auto(), .min_h = ig_px(0.0f), .max_h = ig_rem(22.0f),
                        .flex_shrink = 1.0f, .flex_shrink_set = true,
                        .scroll_y = true, .clip_overflow = true, .auto_gutter = true },
        });
        ig_builder_push(ctx, p->results_list);
        for (uint32_t r = 0u; r < IG_PAL_MAX_ROWS; r++) {
            p->row_nodes[r] = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.65f),
                            .pad = ig_pad_xy_rem(0.70f, 0.42f), .w = ig_pct(100.0f),
                            .min_h = ig_rem(2.35f), .no_shrink = true },
                .style  = { .radius_rem = 0.48f },
                .role   = IG_A11Y_ROLE_MENUITEM, .a11y_label = "Command",
            });
            uint32_t ridx = 0u;
            if (ig_node_resolve(ctx, p->row_nodes[r], &ridx)) ctx->nodes.style_hot[ridx].cursor = (uint8_t)IG_CURSOR_POINTER;
            ig_builder_push(ctx, p->row_nodes[r]);
            p->row_cats[r] = ig_build_text(ctx, "", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .no_shrink = true, .non_selectable = true });
            p->row_lbls[r] = ig_build_text(ctx, "", &(ig_text_t){
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
                .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
            });
            {
                uint32_t lidx = 0u;
                if (ig_node_resolve(ctx, p->row_lbls[r], &lidx)) {
                    ctx->nodes.layout_hot[lidx].flex_shrink = 1.0f;
                    ig_layout_ext_t *llx = ig_node_layout_ext_ensure(ctx, lidx);
                    if (llx) llx->min_w = ig_px(0.0f);
                }
            }
            ig_build_spacer(ctx);
            p->row_keys[r] = ig_build_text(ctx, "", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .no_shrink = true, .non_selectable = true });
            ig_builder_pop(ctx);

            ig_pal_row_ud_t *ru = (ig_pal_row_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_pal_row_ud_t));
            if (ru) {
                ru->alloc = ctx->alloc; ru->pal = p; ru->row = r;
                ig_on_cleanup(ctx, pal_row_ud_free, ru);
                ig_node_on(ctx, p->row_nodes[r], IG_EV_POINTER_ENTER, false, pal_row_enter, ru);
                ig_node_on(ctx, p->row_nodes[r], IG_EV_CLICK,         false, pal_row_click, ru);
            }
        }
        p->empty_row = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .pad = ig_pad_xy_rem(0.75f, 0.85f), .w = ig_pct(100.0f), .no_shrink = true },
        });
        ig_builder_push(ctx, p->empty_row);
        ig_build_text(ctx, "No matching commands", &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true, .non_selectable = true,
        });
        ig_builder_pop(ctx);
        ig_node_set_display(ctx, p->empty_row, IG_DISPLAY_NONE);
        ig_builder_pop(ctx); /* results_list */
        ig_builder_pop(ctx); /* card */
    }

    p->key_lid = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN, true, pal_key_cap, p);
    ig_node_on(ctx, p->scrim, IG_EV_POINTER_DOWN, false, pal_scrim_down, p);
    ig_on_cleanup(ctx, pal_cleanup, p);
    return p;
}

void ig_palette_add_cmd(ig_palette_t *pal, uint32_t id, const char *category,
                         const char *label, const char *shortcut,
                         ig_palette_cmd_fn fn, void *ud) {
    if (!pal || !label) return;
    if (pal->cmd_count >= pal->cmd_cap) {
        uint32_t ncap = pal->cmd_cap ? pal->cmd_cap * 2u : 16u;
        ig_pal_cmd_t *nc = (ig_pal_cmd_t *)ig_mem_realloc(&pal->alloc, pal->cmds, (size_t)ncap * sizeof(ig_pal_cmd_t));
        if (!nc) return;
        pal->cmds    = nc;
        pal->cmd_cap = ncap;
    }
    ig_pal_cmd_t *c = &pal->cmds[pal->cmd_count++];
    c->id       = id;
    c->category = ig_strdup_alloc(&pal->alloc, category ? category : "Command");
    c->label    = ig_strdup_alloc(&pal->alloc, label);
    c->shortcut = ig_strdup_alloc(&pal->alloc, shortcut ? shortcut : "");
    c->fn       = fn;
    c->ud       = ud;
}

void ig_palette_clear_cmds(ig_palette_t *pal) {
    if (!pal) return;
    for (uint32_t i = 0u; i < pal->cmd_count; i++) {
        ig_mem_free(&pal->alloc, pal->cmds[i].category);
        ig_mem_free(&pal->alloc, pal->cmds[i].label);
        ig_mem_free(&pal->alloc, pal->cmds[i].shortcut);
    }
    pal->cmd_count   = 0u;
    pal->match_count = 0u;
    pal->selected    = 0;
    if (pal->open) pal_update_matches(pal);
}

void ig_palette_remove_by_ud(ig_palette_t *pal, ig_palette_cmd_fn fn, void *ud) {
    if (!pal || !fn) return;
    uint32_t w = 0u;
    bool removed = false;
    for (uint32_t i = 0u; i < pal->cmd_count; i++) {
        if (pal->cmds[i].fn == fn && pal->cmds[i].ud == ud) {
            ig_mem_free(&pal->alloc, pal->cmds[i].category);
            ig_mem_free(&pal->alloc, pal->cmds[i].label);
            ig_mem_free(&pal->alloc, pal->cmds[i].shortcut);
            removed = true;
        } else {
            if (w != i) pal->cmds[w] = pal->cmds[i];
            w++;
        }
    }
    if (!removed) return;
    pal->cmd_count = w;
    if (pal->selected >= (int32_t)w) pal->selected = w > 0u ? (int32_t)(w - 1u) : 0;
    if (pal->open) {
        pal_update_matches(pal);
    } else if (pal->match_count > w) {
        pal->match_count = w;
    }
}

void ig_palette_open(ig_palette_t *pal) {
    if (!pal || pal->open) return;
    pal->open     = true;
    pal->selected = 0;
    ovl_set_open(pal->ctx, IG_OVL_PALETTE, &pal->ovl_counted, true);
    ig_doc_set_text(pal->ctx, pal->query_doc, "", 0u);
    ig_node_set_display(pal->ctx, pal->scrim, IG_DISPLAY_FLEX);
    if (!pal->trapped) {
        ig_focus_trap_push(pal->ctx, pal->card, ig_focus_get(pal->ctx));
        pal->trapped = true;
    }
    ig_focus_set(pal->ctx, pal->input_node);
    pal_update_matches(pal);
}

void ig_palette_close(ig_palette_t *pal) {
    if (!pal || !pal->open) return;
    pal->open = false;
    ovl_set_open(pal->ctx, IG_OVL_PALETTE, &pal->ovl_counted, false);
    ig_node_set_display(pal->ctx, pal->scrim, IG_DISPLAY_NONE);
    if (pal->trapped) {
        pal->trapped = false;
        ig_focus_trap_pop_node(pal->ctx, pal->card, true);
    }
}

bool ig_palette_is_open(const ig_palette_t *pal) { return pal ? pal->open : false; }
uint32_t ig_palette_match_count(const ig_palette_t *pal) { return pal ? pal->match_count : 0u; }

void ig_palette_set_query(ig_palette_t *pal, const char *query) {
    if (!pal) return;
    const char *q = query ? query : "";
    ig_doc_set_text(pal->ctx, pal->query_doc, q, strlen(q));
    pal->selected = 0;
    pal_update_matches(pal);
}

/* ==================== 29. Vimium Hint Overlay (f / Ctrl+J) ==================== */

#define IG_HINTS_MAX 81u

typedef struct {
    ig_node_t target;
    ig_node_t badge;
    ig_rect_t vis_rect;
    char       keys[4];
} ig_hint_entry_t;

struct ig_hints {
    ig_alloc_t      alloc;
    ig_ctx_t       *ctx;
    ig_win_t        win;
    ig_node_t       win_root;
    ig_node_t       portal_root;
    ig_node_t       layer;
    uint32_t         key_lid;
    ig_hint_entry_t entries[IG_HINTS_MAX];
    uint32_t         count;
    char             typed[4];
    uint32_t         typed_len;
    bool             open;
    bool             ovl_counted;
};

static void hints_collect_rec(ig_hints_t *h, uint32_t idx, ig_rect_t win_r) {
    const ig_nodes_soa_t *n = &h->ctx->nodes;
    if (!n->alive[idx] || ig_node_is_display_hidden(h->ctx, idx)) return;
    uint32_t ast = ig_node_a11y_states(h->ctx, idx);
    if (ast & IG_A11Y_STATE_HIDDEN) return;
    ig_node_t nh = ig_node_from_idx(h->ctx, idx);
    if (ig_node_eq(nh, h->layer)) return;

    if ((ast & IG_A11Y_STATE_FOCUSABLE) &&
        !(ast & IG_A11Y_STATE_DISABLED) &&
        h->count < IG_HINTS_MAX) {
        ig_rect_t vis = ig_rect_intersect(n->layout_out[idx].rect, n->layout_out[idx].clip_rect);
        vis = ig_rect_intersect(vis, win_r);
        if (vis.w >= 4.0f && vis.h >= 4.0f) {
            h->entries[h->count].target   = nh;
            h->entries[h->count].vis_rect = vis;
            h->count++;
        }
    }
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        hints_collect_rec(h, c, win_r);
    }
}

static void hints_rebuild_badges(ig_hints_t *h) {
    static const char k_home[] = "asdfghjkl";
    ig_node_clear_children(h->ctx, h->layer);
    h->count     = 0u;
    h->typed[0]  = '\0';
    h->typed_len = 0u;

    ig_node_t proot = ig_node_is_alive(h->ctx, h->portal_root) ? h->portal_root : h->win_root;
    if (ig_node_is_alive(h->ctx, h->layer) && ig_node_is_alive(h->ctx, proot) &&
        !ig_node_eq(ig_node_parent(h->ctx, h->layer), proot)) {
        ig_node_append(h->ctx, proot, h->layer);
    }
    ig_rect_t bounds = portal_bounds_for_node(h->ctx, h->win, proot);

    ig_node_t scope = ig_focus_trap_current(h->ctx);
    if (ig_node_is_null(scope)) scope = proot;
    uint32_t ridx = 0u;
    if (ig_node_resolve(h->ctx, scope, &ridx)) hints_collect_rec(h, ridx, bounds);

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
        ig_rect_t vr = h->entries[i].vis_rect;
        float bx = ig_clampf(vr.x - bounds.x, 2.0f, fmaxf(2.0f, bounds.w - est_bw - 2.0f));
        float by = ig_clampf(vr.y - bounds.y, 2.0f, fmaxf(2.0f, bounds.h - est_bh - 2.0f));
        ig_node_t b = ig_node_create(h->ctx, IG_NODE_BOX);
        ig_node_append(h->ctx, h->layer, b);
        {
            ig_layout_in_t li = ig_layout_in_default();
            li.pos     = IG_POS_ABSOLUTE;
            li.inset_x = ig_px(bx);
            li.inset_y = ig_px(by);
            li.pad     = ig_pad_xy_rem(0.35f, 0.1f);
            ig_node_set_layout(h->ctx, b, &li);
            ig_style_t st = ig_style_default();
            st.bg_kind        = IG_BG_SOLID;
            st.bg_tok         = IG_TOK_ACCENT;
            st.radius         = ig_radii_all(h->ctx->tokens.rad_sm);
            st.elev           = IG_ELEV_2;
            st.inner_rim      = 0.18f;
            st.pointer_events = IG_PE_NONE;
            ig_node_set_style(h->ctx, b, &st);
        }
        IG_MOUNT(h->ctx, b) {
            ig_build_text(h->ctx, h->entries[i].keys, &(ig_text_t){
                .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_ON, .monospace = true, .non_selectable = true,
            });
        }
        h->entries[i].badge = b;
    }
}

static void hints_key_cap(ig_ev_t *ev, void *ud) {
    ig_hints_t *h = (ig_hints_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    uint32_t ch = (ev->key >= IG_KEY_CHAR) ? (ev->key - IG_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';

    uint32_t sflags = ig_ctx_shortcut_flags(ev->ctx);
    if (!(sflags & IG_SHORTCUT_DISABLE_CTRL_J) &&
        (ev->mods & IG_MOD_CTRL) != 0u && ch == 'j') {
        ig_hints_toggle(h);
        ev->stop_propagation = true; ev->prevent_default = true;
        return;
    }
    if (!h->open && !(sflags & IG_SHORTCUT_DISABLE_BARE_KEYS) &&
        ch == 'f' && (ev->mods & (IG_MOD_CTRL | IG_MOD_ALT | IG_MOD_SUPER)) == 0u &&
        !ig_focus_is_text_input(ev->ctx) &&
        !ovl_higher_open(ev->ctx, IG_OVL_COUNT)) {
        ig_hints_open(h);
        ev->stop_propagation = true; ev->prevent_default = true;
        return;
    }
    if (!h->open) return;

    if (ev->key == IG_KEY_ESCAPE) {
        ig_hints_close(h);
        ev->stop_propagation = true; ev->prevent_default = true;
        return;
    }
    if (ev->key == IG_KEY_BACKSPACE && h->typed_len > 0u) {
        h->typed[--h->typed_len] = '\0';
        for (uint32_t i = 0u; i < h->count; i++) {
            bool match = (strncmp(h->entries[i].keys, h->typed, h->typed_len) == 0);
            ig_node_set_display(h->ctx, h->entries[i].badge, match ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
        return;
    }
    if (ch >= 'a' && ch <= 'z' && (ev->mods & (IG_MOD_CTRL | IG_MOD_ALT)) == 0u) {
        if (h->typed_len < 2u) {
            h->typed[h->typed_len++] = (char)ch;
            h->typed[h->typed_len]   = '\0';
        }
        uint32_t matches = 0u;
        int32_t  exact   = -1;
        for (uint32_t i = 0u; i < h->count; i++) {
            bool pref = (strncmp(h->entries[i].keys, h->typed, h->typed_len) == 0);
            ig_node_set_display(h->ctx, h->entries[i].badge, pref ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
            if (pref) matches++;
            if (strcmp(h->entries[i].keys, h->typed) == 0) exact = (int32_t)i;
        }
        if (exact >= 0) {
            ig_node_t tgt = h->entries[exact].target;
            ig_hints_close(h);
            if (ig_node_is_alive(h->ctx, tgt)) {
                ig_focus_enter_keyboard_mode(h->ctx);
                ig_focus_set(h->ctx, tgt);
                ig_a11y_info_t info;
                if (ig_a11y_get_info(h->ctx, tgt, &info) && info.role != IG_A11Y_ROLE_TEXTBOX) {
                    ig_ev_t clk;
                    memset(&clk, 0, sizeof(clk));
                    clk.win         = h->win;
                    clk.type        = IG_EV_CLICK;
                    clk.target      = tgt;
                    clk.click_count = 1u;
                    clk.time_ms     = ev->time_ms;
                    ig_event_dispatch(h->ctx, &clk);
                }
            }
        } else if (matches == 0u) {
            ig_hints_close(h);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
    }
}

static void hints_cleanup(void *ud) {
    ig_hints_t *h = (ig_hints_t *)ud;
    if (!h) return;
    ovl_set_open(h->ctx, IG_OVL_HINTS, &h->ovl_counted, false);
    if (h->ctx) {
        for (uint32_t i = 0u; i < h->ctx->wins.count; i++) {
            if (h->ctx->wins.svc_hints[i] == h) h->ctx->wins.svc_hints[i] = NULL;
        }
    }
    if (h->key_lid && ig_node_is_alive(h->ctx, h->win_root)) ig_node_off(h->ctx, h->win_root, h->key_lid);
    if (ig_node_is_alive(h->ctx, h->layer)) ig_node_destroy(h->ctx, h->layer);
    ig_alloc_t a = h->alloc;
    ig_mem_free(&a, h);
}

ig_hints_t *ig_hints_create(ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx) return NULL;
    ig_node_t wroot = ig_win_root(ctx, win);
    if (ig_node_is_null(wroot)) return NULL;
    ig_node_t proot = find_portal_root_for_node(ctx, ig_builder_parent(ctx));
    if (!ig_node_is_alive(ctx, proot)) proot = wroot;
    ig_hints_t *h = (ig_hints_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_hints_t));
    if (!h) return NULL;
    h->alloc       = ctx->alloc;
    h->ctx         = ctx;
    h->win         = win;
    h->win_root    = wroot;
    h->portal_root = proot;
    h->layer       = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, proot, h->layer);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display = IG_DISPLAY_NONE;
        li.pos     = IG_POS_ABSOLUTE;
        li.inset_x = ig_px(0.0f);
        li.inset_y = ig_px(0.0f);
        li.width   = ig_pct(100.0f);
        li.height  = ig_pct(100.0f);
        ig_node_set_layout(ctx, h->layer, &li);
        ig_style_t st = ig_style_default();
        st.z_index        = 940;
        st.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, h->layer, &st);
    }
    h->key_lid = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN, true, hints_key_cap, h);
    ig_on_cleanup(ctx, hints_cleanup, h);
    return h;
}

void ig_hints_open(ig_hints_t *h) {
    if (!h) return;
    h->open = true;
    ig_focus_enter_keyboard_mode(h->ctx);
    ovl_set_open(h->ctx, IG_OVL_HINTS, &h->ovl_counted, true);
    hints_rebuild_badges(h);
    ig_node_set_display(h->ctx, h->layer, IG_DISPLAY_FLEX);
}

void ig_hints_close(ig_hints_t *h) {
    if (!h) return;
    h->open = false;
    ovl_set_open(h->ctx, IG_OVL_HINTS, &h->ovl_counted, false);
    h->typed_len = 0u;
    h->typed[0]  = '\0';
    ig_node_set_display(h->ctx, h->layer, IG_DISPLAY_NONE);
}

void ig_hints_toggle(ig_hints_t *h) {
    if (!h) return;
    if (h->open) ig_hints_close(h);
    else         ig_hints_open(h);
}

bool ig_hints_is_open(const ig_hints_t *h) { return h ? h->open : false; }
uint32_t ig_hints_count(const ig_hints_t *h) { return h ? h->count : 0u; }
const char *ig_hints_key_for_index(const ig_hints_t *h, uint32_t idx) {
    return (h && idx < h->count) ? h->entries[idx].keys : "";
}

/* ==================== 30. Built-In Interactive Element Inspector (Ctrl+Shift+I) ==================== */

struct ig_inspector {
    ig_alloc_t alloc;
    ig_ctx_t  *ctx;
    ig_win_t   win;
    ig_node_t  win_root;
    ig_node_t  ignore_root;
    ig_node_t  overlay;
    ig_node_t  pin_box;
    ig_node_t  hl_box;
    ig_node_t  hover_tag;
    ig_node_t  hover_tag_txt;
    ig_node_t  hud_card;
    ig_node_t  hud_txt;
    ig_node_t  hud_close_btn;
    ig_sig_t   enabled_sig;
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
    ig_rect_t  last_pin_vis;
    ig_node_t  hovered;
    ig_node_t  pinned;
    char        last_hud_txt[256];
};

static const char *node_kind_name(ig_node_kind_t k) {
    switch (k) {
        case IG_NODE_BOX:    return "box";
        case IG_NODE_TEXT:   return "text";
        case IG_NODE_ICON:   return "icon";
        case IG_NODE_IMAGE:  return "image";
        case IG_NODE_VECTOR: return "vector";
        case IG_NODE_CUSTOM: return "custom";
        case IG_NODE_SHADER: return "shader";
        default:              return "unknown";
    }
}

static bool insp_is_ignored(const ig_inspector_t *in, ig_node_t target) {
    if (!in || ig_node_is_null(target)) return true;
    if (node_is_descendant_of(in->ctx, target, in->overlay)) return true;
    if (!ig_node_is_null(in->ignore_root) &&
        ig_node_is_alive(in->ctx, in->ignore_root) &&
        node_is_descendant_of(in->ctx, target, in->ignore_root)) {
        return true;
    }
    return false;
}

bool ig_inspector_should_intercept(const ig_ctx_t *ctx, ig_node_t target) {
    if (!ctx || !ctx->inspector_ptr || ig_node_is_null(target)) return false;
    const ig_inspector_t *in = (const ig_inspector_t *)ctx->inspector_ptr;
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

static void insp_format_hover_tag(const ig_ctx_t *ctx, ig_node_t node, ig_rect_t r,
                                  char *out, size_t out_cap) {
    ig_node_kind_t kind = ig_node_kind(ctx, node);
    const char *kname = node_kind_name(kind);
    ig_a11y_info_t ai;
    memset(&ai, 0, sizeof(ai));
    (void)ig_a11y_get_info(ctx, node, &ai);

    const char *raw_lbl = (ai.label && ai.label[0]) ? ai.label : NULL;
    if (kind == IG_NODE_TEXT) {
        uint32_t tidx = 0u;
        if (ig_node_resolve(ctx, node, &tidx)) {
            const ig_node_content_t *cn = ig_node_content_ro(ctx, tidx);
            if (cn && cn->text && cn->text[0]) raw_lbl = cn->text;
        }
    }

    char short_lbl[96];
    insp_copy_short_label(raw_lbl, short_lbl, sizeof(short_lbl), 20u);

    if (kind == IG_NODE_TEXT && short_lbl[0]) {
        snprintf(out, out_cap, "<%s> \"%s\" \xC2\xB7 %.0f\xC3\x97%.0f",
                 kname, short_lbl, (double)r.w, (double)r.h);
    } else if (ai.role != IG_A11Y_ROLE_NONE && ai.role != IG_A11Y_ROLE_TEXT) {
        const char *rname = ig_a11y_role_name(ai.role);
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

static bool insp_place_box(ig_ctx_t *ctx, ig_node_t box, ig_rect_t raw_r, ig_rect_t win_r,
                           ig_rect_t *out_vis) {
    ig_rect_t vis = ig_rect_intersect(raw_r, win_r);
    if (vis.w <= 0.5f || vis.h <= 0.5f) {
        ig_node_set_display(ctx, box, IG_DISPLAY_NONE);
        return false;
    }
    uint32_t bidx = 0u;
    if (ig_node_resolve(ctx, box, &bidx)) {
        ig_layout_hot_t *li = &ctx->nodes.layout_hot[bidx];
        ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, bidx);
        li->display = (uint8_t)IG_DISPLAY_FLEX;
        if (lx) {
            lx->inset_x = ig_px(vis.x);
            lx->inset_y = ig_px(vis.y);
        }
        ig_lh_set_w(li, ig_px(fmaxf(2.0f, vis.w)));
        ig_lh_set_h(li, ig_px(fmaxf(2.0f, vis.h)));
        ig_node_mark_dirty(ctx, box, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
    if (out_vis) *out_vis = vis;
    return true;
}

static void insp_position_hud(ig_inspector_t *in, bool target_in_bottom_left) {
    if (!in) return;
    float ww = 800.0f, wh = 600.0f;
    ig_win_size(in->ctx, in->win, &ww, &wh);
    const ig_tokens_t *tok = ig_ctx_tokens(in->ctx);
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
    if (ig_node_resolve(in->ctx, in->hud_txt, &tidx)) {
        float inner_w = max_w - pad_x * 2.0f - gap_x - btn_w - 2.0f;
        if (inner_w < 48.0f) inner_w = 48.0f;
        ig_vec2_t ts = ig_layout_measure_text_node(in->ctx, tidx, inner_w);
        float mw = ceilf(ts.x + pad_x * 2.0f + gap_x + btn_w + 4.0f);
        if (mw < est_w) est_w = mw;
        float mh = ceilf(fmaxf(btn_w, ts.y) + pad_y * 2.0f + 4.0f);
        if (mh > est_h) est_h = mh;
    }

    float top_y = pad;
    if (!ig_node_is_null(in->ignore_root) && ig_node_is_alive(in->ctx, in->ignore_root)) {
        ig_rect_t ir = ig_node_rect(in->ctx, in->ignore_root);
        if (ir.h > 1.0f && ir.y <= pad + 16.0f && ir.y + ir.h < wh * 0.45f) {
            top_y = ir.y + ir.h + pad;
        }
    }
    float max_x = fmaxf(pad, ww - est_w - pad);
    float max_y = fmaxf(pad, wh - est_h - pad);
    float ix = ig_clampf(pad, pad, max_x);
    float iy = ig_clampf(target_in_bottom_left ? top_y : (wh - est_h - pad), pad, max_y);

    uint32_t cidx = 0u;
    if (ig_node_resolve(in->ctx, in->hud_card, &cidx)) {
        ig_layout_ext_t *lx = ig_node_layout_ext_ensure(in->ctx, cidx);
        if (lx) {
            lx->inset_x = ig_px(ix);
            lx->inset_y = ig_px(iy);
            lx->max_w   = ig_px(max_w);
        }
        ig_node_mark_dirty(in->ctx, in->hud_card, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
}

static void insp_position_hover_tag(ig_inspector_t *in, ig_rect_t hr, float ww, float wh) {
    if (!in) return;
    const ig_tokens_t *tok = ig_ctx_tokens(in->ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float pad_x = rem * 0.45f;
    float pad_y = rem * 0.20f;
    float max_tag_w = fmaxf(80.0f, ww - 8.0f);
    float tag_w = 140.0f;
    float tag_h = ceilf(fmaxf(22.0f, rem * 1.4f + pad_y * 2.0f + 2.0f));
    uint32_t tidx = 0u;
    if (ig_node_resolve(in->ctx, in->hover_tag_txt, &tidx)) {
        ig_vec2_t ts = ig_layout_measure_text_node(in->ctx, tidx, max_tag_w);
        tag_w = fminf(max_tag_w, ceilf(ts.x + pad_x * 2.0f + 6.0f));
        tag_h = ceilf(fmaxf(22.0f, ts.y + pad_y * 2.0f + 4.0f));
    }

    float min_top_y = 4.0f;
    if (!ig_node_is_null(in->ignore_root) && ig_node_is_alive(in->ctx, in->ignore_root)) {
        ig_rect_t ir = ig_node_rect(in->ctx, in->ignore_root);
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
    ty = ig_clampf(ty, 4.0f, fmaxf(4.0f, wh - tag_h - 4.0f));
    float tx = ig_clampf(hr.x, 4.0f, fmaxf(4.0f, ww - tag_w - 4.0f));

    uint32_t gidx = 0u;
    if (ig_node_resolve(in->ctx, in->hover_tag, &gidx)) {
        ig_layout_hot_t *li = &in->ctx->nodes.layout_hot[gidx];
        ig_layout_ext_t *lx = ig_node_layout_ext_ensure(in->ctx, gidx);
        li->display = (uint8_t)IG_DISPLAY_FLEX;
        if (lx) {
            lx->inset_x = ig_px(tx);
            lx->inset_y = ig_px(ty);
            lx->max_w   = ig_px(max_tag_w);
        }
        ig_node_mark_dirty(in->ctx, in->hover_tag, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
}

static void insp_update_visual(ig_inspector_t *in) {
    if (!in || !in->enabled) return;

    float ww = 800.0f, wh = 600.0f;
    ig_win_size(in->ctx, in->win, &ww, &wh);
    ig_rect_t win_r = { 0.0f, 0.0f, ww, wh };

    bool has_pin = ig_node_is_alive(in->ctx, in->pinned) && !insp_is_ignored(in, in->pinned);
    if (!has_pin && !ig_node_is_null(in->pinned)) {
        in->pinned = IG_NODE_NULL;
    }
    bool has_hov = ig_node_is_alive(in->ctx, in->hovered) && !insp_is_ignored(in, in->hovered);
    if (!has_hov && !ig_node_is_null(in->hovered)) {
        in->hovered = IG_NODE_NULL;
    }

    /* 1. Pinned element highlight (semantic Warning/Amber, independent from live hover) */
    if (has_pin) {
        ig_rect_t pr = ig_node_rect(in->ctx, in->pinned);
        ig_rect_t pv = ig_rect_intersect(pr, win_r);
        bool pin_changed = !in->pin_shown ||
            fabsf(pv.x - in->last_pin_vis.x) > 0.25f || fabsf(pv.y - in->last_pin_vis.y) > 0.25f ||
            fabsf(pv.w - in->last_pin_vis.w) > 0.25f || fabsf(pv.h - in->last_pin_vis.h) > 0.25f;
        if (pin_changed) {
            uint32_t pidx = 0u;
            if (ig_node_resolve(in->ctx, in->pin_box, &pidx)) {
                in->ctx->nodes.style_hot[pidx].bg_color = ig_rgba_a(in->ctx->tokens.warning_fg, 0.12f);
            }
            in->pin_shown = insp_place_box(in->ctx, in->pin_box, pr, win_r, &in->last_pin_vis);
        }
    } else if (in->pin_shown) {
        in->pin_shown = false;
        memset(&in->last_pin_vis, 0, sizeof(in->last_pin_vis));
        ig_node_set_display(in->ctx, in->pin_box, IG_DISPLAY_NONE);
    }

    /* 2. Live hover highlight + floating dimension/tag badge (semantic Accent/Cyan, always live!) */
    ig_rect_t hov_vis = { 0.0f, 0.0f, 0.0f, 0.0f };
    bool hov_shown = false;
    if (has_hov) {
        uint32_t hidx = 0u;
        if (ig_node_resolve(in->ctx, in->hl_box, &hidx)) {
            in->ctx->nodes.style_hot[hidx].bg_color = ig_rgba_a(in->ctx->tokens.accent_fg, 0.16f);
        }
        ig_rect_t hr = ig_node_rect(in->ctx, in->hovered);
        hov_shown = insp_place_box(in->ctx, in->hl_box, hr, win_r, &hov_vis);
        if (hov_shown) {
            char tag_buf[160];
            insp_format_hover_tag(in->ctx, in->hovered, hr, tag_buf, sizeof(tag_buf));
            ig_node_set_text(in->ctx, in->hover_tag_txt, tag_buf);
            insp_position_hover_tag(in, hov_vis, ww, wh);
        }
    }
    if (!hov_shown) {
        ig_node_set_display(in->ctx, in->hl_box,    IG_DISPLAY_NONE);
        ig_node_set_display(in->ctx, in->hover_tag, IG_DISPLAY_NONE);
    }

    /* 3. Bottom HUD summary (pinned takes precedence for inspection readout, else hovered) */
    ig_node_t cur = has_pin ? in->pinned : (has_hov ? in->hovered : IG_NODE_NULL);
    bool win_resized = (fabsf(ww - in->last_ww) > 0.5f || fabsf(wh - in->last_wh) > 0.5f);
    in->last_ww = ww;
    in->last_wh = wh;

    char buf[256];
    bool in_bottom = false;
    if (ig_node_is_null(cur)) {
        snprintf(buf, sizeof(buf),
                 "Inspector Active \xE2\x80\x94 Tap or hover to inspect (Esc or \xE2\x9C\x95 to close)");
    } else {
        ig_rect_t r = ig_node_rect(in->ctx, cur);
        ig_a11y_info_t ai;
        memset(&ai, 0, sizeof(ai));
        (void)ig_a11y_get_info(in->ctx, cur, &ai);
        snprintf(buf, sizeof(buf), "%s #%u <%s> role=%s rect=[%.0f,%.0f %.0fx%.0f] \"%s\"",
                 has_pin ? "[PINNED]" : "[HOVER]",
                 cur.raw, node_kind_name(ig_node_kind(in->ctx, cur)),
                 ig_a11y_role_name(ai.role),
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
        ig_node_set_text(in->ctx, in->hud_txt, in->last_hud_txt);
    }
    if (hud_txt_changed || in_bottom != in->hud_in_bottom || win_resized) {
        in->hud_in_bottom = in_bottom;
        insp_position_hud(in, in_bottom);
    }
}

static void insp_key_cap(ig_ev_t *ev, void *ud) {
    ig_inspector_t *in = (ig_inspector_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    uint32_t ch = (ev->key >= IG_KEY_CHAR) ? (ev->key - IG_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';
    uint32_t sflags = ig_ctx_shortcut_flags(ev->ctx);
    bool toggle_insp = (sflags & IG_SHORTCUT_INSPECTOR_ALT_SHIFT)
        ? ((ev->mods & IG_MOD_ALT) != 0u && (ev->mods & IG_MOD_SHIFT) != 0u &&
           (ev->mods & (IG_MOD_CTRL | IG_MOD_SUPER)) == 0u && ch == 'i')
        : ((ev->mods & IG_MOD_CTRL) != 0u && (ev->mods & IG_MOD_SHIFT) != 0u && ch == 'i');
    if (toggle_insp) {
        ig_inspector_toggle(in);
        ev->stop_propagation = true; ev->prevent_default = true;
    } else if (in->enabled && ev->key == IG_KEY_ESCAPE &&
               !ovl_higher_open(ev->ctx, IG_OVL_INSPECTOR)) {
        if (!ig_node_is_null(in->pinned)) {
            in->pinned = IG_NODE_NULL;
            insp_update_visual(in);
        } else {
            ig_inspector_set_enabled(in, false);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
    }
}

static void insp_move_cap(ig_ev_t *ev, void *ud) {
    ig_inspector_t *in = (ig_inspector_t *)ud;
    if (!in || !in->enabled) return;
    if (!insp_is_ignored(in, ev->target)) {
        if (ig_node_eq(in->hovered, ev->target)) return;
        in->hovered = ev->target;
        insp_update_visual(in);
    } else if (!ig_node_is_null(in->hovered)) {
        in->hovered = IG_NODE_NULL;
        insp_update_visual(in);
    }
}

static void insp_down_cap(ig_ev_t *ev, void *ud) {
    ig_inspector_t *in = (ig_inspector_t *)ud;
    if (!in || !in->enabled || ev->button != 0u) return;
    if (!insp_is_ignored(in, ev->target)) {
        if (ig_node_eq(in->pinned, ev->target)) {
            in->pinned = IG_NODE_NULL;
        } else {
            in->pinned = ev->target;
        }
        in->hovered = ev->target;
        insp_update_visual(in);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void insp_on_close_btn(ig_ev_t *ev, void *ud) {
    ig_inspector_t *in = (ig_inspector_t *)ud;
    if (!in) return;
    ig_inspector_set_enabled(in, false);
    if (ev) {
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void insp_leave_win(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_inspector_t *in = (ig_inspector_t *)ud;
    if (!in || !in->enabled) return;
    if (!ig_node_is_null(in->hovered)) {
        in->hovered = IG_NODE_NULL;
        insp_update_visual(in);
    }
}

static void insp_cleanup(void *ud) {
    ig_inspector_t *in = (ig_inspector_t *)ud;
    if (!in) return;
    ovl_set_open(in->ctx, IG_OVL_INSPECTOR, &in->ovl_counted, false);
    if (in->ctx) {
        if (in->ctx->inspector_ptr == in) in->ctx->inspector_ptr = NULL;
        for (uint32_t i = 0u; i < in->ctx->wins.count; i++) {
            if (in->ctx->wins.svc_inspector[i] == in) in->ctx->wins.svc_inspector[i] = NULL;
        }
    }
    if (in->key_lid   && ig_node_is_alive(in->ctx, in->win_root)) ig_node_off(in->ctx, in->win_root, in->key_lid);
    if (in->move_lid  && ig_node_is_alive(in->ctx, in->win_root)) ig_node_off(in->ctx, in->win_root, in->move_lid);
    if (in->down_lid  && ig_node_is_alive(in->ctx, in->win_root)) ig_node_off(in->ctx, in->win_root, in->down_lid);
    if (in->leave_lid && ig_node_is_alive(in->ctx, in->win_root)) ig_node_off(in->ctx, in->win_root, in->leave_lid);
    if (ig_node_is_alive(in->ctx, in->overlay)) ig_node_destroy(in->ctx, in->overlay);
    ig_alloc_t a = in->alloc;
    ig_mem_free(&a, in);
}

ig_inspector_t *ig_inspector_create(ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx) return NULL;
    ig_node_t wroot = ig_win_root(ctx, win);
    if (ig_node_is_null(wroot)) return NULL;
    ig_inspector_t *in = (ig_inspector_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_inspector_t));
    if (!in) return NULL;
    in->alloc       = ctx->alloc;
    in->ctx         = ctx;
    in->win         = win;
    in->win_root    = wroot;
    in->ignore_root = IG_NODE_NULL;
    in->enabled_sig = ig_sig_bool(ctx, false);

    in->overlay = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, wroot, in->overlay);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display = IG_DISPLAY_NONE;
        li.pos     = IG_POS_ABSOLUTE;
        li.inset_x = ig_px(0.0f);
        li.inset_y = ig_px(0.0f);
        li.width   = ig_pct(100.0f);
        li.height  = ig_pct(100.0f);
        ig_node_set_layout(ctx, in->overlay, &li);
        ig_style_t st = ig_style_default();
        st.z_index        = 960;
        st.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, in->overlay, &st);
    }

    /* Pinned highlight box (semantic Warning/Amber token) */
    in->pin_box = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, in->overlay, in->pin_box);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display = IG_DISPLAY_NONE;
        li.pos     = IG_POS_ABSOLUTE;
        ig_node_set_layout(ctx, in->pin_box, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind        = IG_BG_SOLID;
        st.bg_color       = ig_rgba_a(ctx->tokens.warning_fg, 0.12f);
        st.border_w       = 2.0f;
        st.border_tok     = IG_TOK_WARNING_FG;
        st.radius         = ig_radii_all(ctx->tokens.rad_sm);
        st.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, in->pin_box, &st);
    }

    /* Live hover highlight box (semantic Accent/Cyan token) */
    in->hl_box = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, in->overlay, in->hl_box);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display = IG_DISPLAY_NONE;
        li.pos     = IG_POS_ABSOLUTE;
        ig_node_set_layout(ctx, in->hl_box, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind        = IG_BG_SOLID;
        st.bg_color       = ig_rgba_a(ctx->tokens.accent_fg, 0.16f);
        st.border_w       = 2.0f;
        st.border_tok     = IG_TOK_ACCENT_FG;
        st.radius         = ig_radii_all(ctx->tokens.rad_sm);
        st.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, in->hl_box, &st);
    }

    /* Compact floating hover dimension/tag badge attached to hl_box */
    in->hover_tag = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, in->overlay, in->hover_tag);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display = IG_DISPLAY_NONE;
        li.pos     = IG_POS_ABSOLUTE;
        li.pad     = ig_pad_xy_rem(0.45f, 0.20f);
        ig_node_set_layout(ctx, in->hover_tag, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind          = IG_BG_SOLID;
        st.bg_tok           = IG_TOK_SURFACE_POPOVER;
        st.border_w         = 1.0f;
        st.border_tok       = IG_TOK_BORDER_SUBTLE;
        st.radius           = ig_radii_all(ctx->tokens.rad_sm);
        st.elev             = IG_ELEV_3;
        st.inner_rim        = 0.14f;
        /* Keep Inspector hover badge crisp opaque popover (0 extra full-screen Kawase blur passes at z=960) */
        st.pointer_events   = IG_PE_NONE;
        ig_node_set_style(ctx, in->hover_tag, &st);
    }
    IG_MOUNT(ctx, in->hover_tag) {
        in->hover_tag_txt = ig_build_text(ctx, "", &(ig_text_t){
            .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true,
            .wrap = false, .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
        });
        ig_node_set_pointer_events(ctx, in->hover_tag_txt, IG_PE_NONE);
    }

    /* Bottom-left HUD pill with tappable Close (✕) button so touch users can always exit */
    in->hud_card = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, in->overlay, in->hud_card);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.pos         = IG_POS_ABSOLUTE;
        li.dir         = IG_DIR_ROW;
        li.align_items = IG_CENTER;
        li.gap_x       = ig_rem(0.55f);
        li.inset_x     = ig_rem(0.75f);
        li.inset_y     = ig_rem(0.75f);
        li.pad         = ig_pad_xy_rem(0.75f, 0.45f);
        li.max_w       = ig_rem(46.0f);
        ig_node_set_layout(ctx, in->hud_card, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind          = IG_BG_SOLID;
        st.bg_tok           = IG_TOK_SURFACE_POPOVER;
        st.border_w         = 1.0f;
        st.border_tok       = IG_TOK_BORDER_SUBTLE;
        st.radius           = ig_radii_all(ctx->tokens.rad_md);
        st.elev             = IG_ELEV_3;
        st.inner_rim        = 0.15f;
        /* Keep Inspector HUD pill crisp opaque popover (0 extra full-screen Kawase blur passes at z=960) */
        st.pointer_events   = IG_PE_AUTO;
        ig_node_set_style(ctx, in->hud_card, &st);
    }
    IG_MOUNT(ctx, in->hud_card) {
        in->hud_txt = ig_build_text(ctx, "Inspector Active", &(ig_text_t){
            .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true,
            .wrap = true, .non_selectable = true,
        });
        ig_node_set_pointer_events(ctx, in->hud_txt, IG_PE_NONE);
        {
            uint32_t tidx = 0u;
            if (ig_node_resolve(ctx, in->hud_txt, &tidx)) {
                ctx->nodes.layout_hot[tidx].flex_shrink = 1.0f;
                ig_layout_ext_t *tlx = ig_node_layout_ext_ensure(ctx, tidx);
                if (tlx) tlx->min_w = ig_px(0.0f);
            }
        }
        in->hud_close_btn = ig_build_icon_button_plain_(ctx, &(ig_icon_btn_t){
            .icon       = IG_ICON_CLOSE,
            .a11y_label = "Close Element Inspector",
            .variant    = IG_BTN_GHOST,
            .on_click   = insp_on_close_btn,
            .ud         = in,
        });
        {
            uint32_t bidx = 0u;
            if (ig_node_resolve(ctx, in->hud_close_btn, &bidx)) {
                ctx->nodes.layout_hot[bidx].flex_shrink = 0.0f;
                ig_layout_ext_t *blx = ig_node_layout_ext_ensure(ctx, bidx);
                if (blx) {
                    blx->min_w = ig_rem(2.4f);
                    blx->min_h = ig_rem(2.4f);
                }
            }
        }
    }
    insp_position_hud(in, false);

    in->key_lid   = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN,      true,  insp_key_cap,   in);
    in->move_lid  = ig_node_on(ctx, wroot, IG_EV_POINTER_MOVE,  true,  insp_move_cap,  in);
    in->down_lid  = ig_node_on(ctx, wroot, IG_EV_POINTER_DOWN,  true,  insp_down_cap,  in);
    in->leave_lid = ig_node_on(ctx, wroot, IG_EV_POINTER_LEAVE, false, insp_leave_win, in);
    ctx->inspector_ptr = in;
    ig_on_cleanup(ctx, insp_cleanup, in);
    return in;
}

void ig_inspector_set_enabled(ig_inspector_t *insp, bool enabled) {
    if (!insp) return;
    if (insp->enabled == enabled) {
        if (!enabled) {
            insp->pinned  = IG_NODE_NULL;
            insp->hovered = IG_NODE_NULL;
            ig_node_set_display(insp->ctx, insp->hl_box,    IG_DISPLAY_NONE);
            ig_node_set_display(insp->ctx, insp->pin_box,   IG_DISPLAY_NONE);
            ig_node_set_display(insp->ctx, insp->hover_tag, IG_DISPLAY_NONE);
            ig_node_set_display(insp->ctx, insp->overlay,   IG_DISPLAY_NONE);
        }
        return;
    }
    insp->enabled = enabled;
    ovl_set_open(insp->ctx, IG_OVL_INSPECTOR, &insp->ovl_counted, enabled);
    if (!enabled) {
        insp->pinned         = IG_NODE_NULL;
        insp->hovered        = IG_NODE_NULL;
        insp->pin_shown      = false;
        insp->last_hud_txt[0] = '\0';
        memset(&insp->last_pin_vis, 0, sizeof(insp->last_pin_vis));
        ig_node_set_display(insp->ctx, insp->hl_box,    IG_DISPLAY_NONE);
        ig_node_set_display(insp->ctx, insp->pin_box,   IG_DISPLAY_NONE);
        ig_node_set_display(insp->ctx, insp->hover_tag, IG_DISPLAY_NONE);
        ig_node_set_display(insp->ctx, insp->overlay,   IG_DISPLAY_NONE);
    } else {
        insp->pinned         = IG_NODE_NULL;
        insp->pin_shown      = false;
        insp->last_hud_txt[0] = '\0';
        memset(&insp->last_pin_vis, 0, sizeof(insp->last_pin_vis));
        ig_node_t hov = ig_hovered_node(insp->ctx);
        if (ig_node_is_alive(insp->ctx, hov) &&
            node_is_descendant_of(insp->ctx, hov, insp->win_root) &&
            !insp_is_ignored(insp, hov)) {
            insp->hovered = hov;
        } else {
            insp->hovered = IG_NODE_NULL;
        }
        ig_node_set_display(insp->ctx, insp->overlay, IG_DISPLAY_FLEX);
        insp_update_visual(insp);
    }
    if (!ig_sig_is_null(insp->enabled_sig)) {
        ig_sig_set_bool(insp->ctx, insp->enabled_sig, enabled);
    }
}

void ig_inspector_toggle(ig_inspector_t *insp) {
    if (insp) ig_inspector_set_enabled(insp, !insp->enabled);
}

bool ig_inspector_is_enabled(const ig_inspector_t *insp) { return insp ? insp->enabled : false; }

ig_sig_t ig_inspector_enabled_signal(const ig_inspector_t *insp) {
    return insp ? insp->enabled_sig : IG_SIG_NULL;
}

void ig_inspector_set_ignore_root(ig_inspector_t *insp, ig_node_t ignore_root) {
    if (!insp) return;
    insp->ignore_root = ignore_root;
    if (insp->enabled) {
        bool changed = false;
        if (!ig_node_is_null(insp->hovered) && insp_is_ignored(insp, insp->hovered)) {
            insp->hovered = IG_NODE_NULL;
            changed = true;
        }
        if (!ig_node_is_null(insp->pinned) && insp_is_ignored(insp, insp->pinned)) {
            insp->pinned = IG_NODE_NULL;
            changed = true;
        }
        if (changed) insp_update_visual(insp);
    }
}

void ig_inspector_pin(ig_inspector_t *insp, ig_node_t node) {
    if (!insp) return;
    insp->pinned = (!ig_node_is_null(node) && !insp_is_ignored(insp, node)) ? node : IG_NODE_NULL;
    if (insp->enabled) insp_update_visual(insp);
}

ig_node_t ig_inspector_pinned(const ig_inspector_t *insp) { return insp ? insp->pinned : IG_NODE_NULL; }
ig_node_t ig_inspector_hovered(const ig_inspector_t *insp) { return insp ? insp->hovered : IG_NODE_NULL; }

ig_inspector_t *ig_ctx_inspector(const ig_ctx_t *ctx) {
    return ctx ? (ig_inspector_t *)ctx->inspector_ptr : NULL;
}

bool ig_inspector_dump_json(const ig_ctx_t *ctx, const ig_inspector_t *insp, ig_str_buf_t *out) {
    if (!ctx || !out) return false;
    ig_str_buf_clear(out);
    ig_node_t target = IG_NODE_NULL;
    bool enabled = false;
    bool is_pinned = false;
    if (insp) {
        enabled = insp->enabled;
        if (ig_node_is_alive(ctx, insp->pinned))       { target = insp->pinned; is_pinned = true; }
        else if (ig_node_is_alive(ctx, insp->hovered)) { target = insp->hovered; }
    }
    if (ig_node_is_null(target)) target = ig_hovered_node(ctx);
    if (ig_node_is_null(target)) target = ig_focus_get(ctx);

    ig_rect_t r = ig_node_rect(ctx, target);
    ig_a11y_info_t ai;
    memset(&ai, 0, sizeof(ai));
    (void)ig_a11y_get_info(ctx, target, &ai);
    char buf[256];
    snprintf(buf, sizeof(buf),
             "{\"ok\":true,\"enabled\":%s,\"pinned\":%s,\"node\":%u,\"kind\":\"%s\",\"role\":\"%s\","
             "\"rect\":[%.1f,%.1f,%.1f,%.1f],\"label\":\"",
             enabled ? "true" : "false", is_pinned ? "true" : "false",
             target.raw, node_kind_name(ig_node_kind(ctx, target)),
             ig_a11y_role_name(ai.role),
             (double)r.x, (double)r.y, (double)r.w, (double)r.h);
    ig_str_buf_append_cstr(out, buf);
    for (const unsigned char *p = (const unsigned char *)(ai.label ? ai.label : ""); *p; p++) {
        if (*p == '"' || *p == '\\') {
            char esc[2] = { '\\', (char)*p };
            ig_str_buf_append(out, esc, 2u);
        } else if (*p == '\n') {
            ig_str_buf_append_cstr(out, "\\n");
        } else if (*p == '\r') {
            ig_str_buf_append_cstr(out, "\\r");
        } else if (*p == '\t') {
            ig_str_buf_append_cstr(out, "\\t");
        } else if (*p == '\b') {
            ig_str_buf_append_cstr(out, "\\b");
        } else if (*p == '\f') {
            ig_str_buf_append_cstr(out, "\\f");
        } else if (*p < 0x20u) {
            char u[8];
            snprintf(u, sizeof(u), "\\u%04x", (unsigned)*p);
            ig_str_buf_append_cstr(out, u);
        } else {
            char ch = (char)*p;
            ig_str_buf_append(out, &ch, 1u);
        }
    }
    ig_str_buf_append_cstr(out, "\"}");
    return true;
}

/* ==================== 31. Lazy Per-Window Built-In Services ==================== */

static ig_scope_t ig_win_ensure_svc_scope(ig_ctx_t *ctx, uint32_t widx) {
    if (ig_scope_is_null(ctx->wins.svc_scope[widx]) ||
        !ig_scope_is_alive(ctx, ctx->wins.svc_scope[widx])) {
        ctx->wins.svc_scope[widx] = ig_scope_create(ctx, ctx->root_scope);
    }
    return ctx->wins.svc_scope[widx];
}

ig_toast_mgr_t *ig_win_toasts(ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return NULL;
    if (ctx->wins.svc_toasts[widx]) {
        ig_toast_mgr_t *m = (ig_toast_mgr_t *)ctx->wins.svc_toasts[widx];
        ig_node_t proot = resolve_builder_portal_root(ctx, m->win_root);
        if (!ig_node_is_null(proot) && ig_node_is_alive(ctx, proot)) {
            m->host_root = proot;
            if (ig_node_is_alive(ctx, m->stack) && !ig_node_eq(ig_node_parent(ctx, m->stack), proot)) {
                ig_node_append(ctx, proot, m->stack);
            }
        }
        return m;
    }
    ig_scope_t sc = ig_win_ensure_svc_scope(ctx, widx);
    ig_node_t saved_last = ctx->build_last;
    ig_scope_push(ctx, sc);
    ig_toast_mgr_t *svc = ig_toast_mgr_create(ctx, win);
    ig_scope_pop(ctx);
    ctx->build_last = saved_last;
    ctx->wins.svc_toasts[widx] = svc;
    return svc;
}

ig_tooltip_mgr_t *ig_win_tooltips(ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return NULL;
    if (ctx->wins.svc_tooltips[widx]) {
        ig_tooltip_mgr_t *m = (ig_tooltip_mgr_t *)ctx->wins.svc_tooltips[widx];
        ig_node_t proot = resolve_builder_portal_root(ctx, m->win_root);
        if (!ig_node_is_null(proot) && ig_node_is_alive(ctx, proot)) {
            m->portal_root = proot;
            if (ig_node_is_null(m->active_target) && ig_node_is_alive(ctx, m->tip_box) &&
                !ig_node_eq(ig_node_parent(ctx, m->tip_box), proot)) {
                ig_node_append(ctx, proot, m->tip_box);
            }
        }
        return m;
    }
    ig_scope_t sc = ig_win_ensure_svc_scope(ctx, widx);
    ig_node_t saved_last = ctx->build_last;
    ig_scope_push(ctx, sc);
    ig_tooltip_mgr_t *svc = ig_tooltip_mgr_create(ctx, win);
    ig_scope_pop(ctx);
    ctx->build_last = saved_last;
    ctx->wins.svc_tooltips[widx] = svc;
    return svc;
}

ig_tooltip_mgr_t *ig_win_tooltips_peek(const ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return NULL;
    return (ig_tooltip_mgr_t *)ctx->wins.svc_tooltips[widx];
}

ig_palette_t *ig_win_palette(ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return NULL;
    if (ctx->wins.svc_palette[widx]) {
        ig_palette_t *p = (ig_palette_t *)ctx->wins.svc_palette[widx];
        ig_node_t proot = resolve_builder_portal_root(ctx, p->win_root);
        if (!ig_node_is_null(proot) && ig_node_is_alive(ctx, proot)) {
            p->portal_root = proot;
            if (ig_node_is_alive(ctx, p->scrim) && !ig_node_eq(ig_node_parent(ctx, p->scrim), proot)) {
                ig_node_append(ctx, proot, p->scrim);
            }
        }
        return p;
    }
    ig_scope_t sc = ig_win_ensure_svc_scope(ctx, widx);
    ig_node_t saved_last = ctx->build_last;
    ig_scope_push(ctx, sc);
    ig_palette_t *svc = ig_palette_create(ctx, win);
    ig_scope_pop(ctx);
    ctx->build_last = saved_last;
    ctx->wins.svc_palette[widx] = svc;
    return svc;
}

ig_context_menu_t *ig_win_menu(ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return NULL;
    if (ctx->wins.svc_menu[widx]) {
        ig_context_menu_t *m = (ig_context_menu_t *)ctx->wins.svc_menu[widx];
        ig_node_t proot = resolve_builder_portal_root(ctx, m->win_root);
        if (!ig_node_is_null(proot) && ig_node_is_alive(ctx, proot)) {
            m->portal_root = proot;
        }
        return m;
    }
    ig_scope_t sc = ig_win_ensure_svc_scope(ctx, widx);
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

ig_hints_t *ig_win_hints(ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return NULL;
    if (ctx->wins.svc_hints[widx]) {
        ig_hints_t *h = (ig_hints_t *)ctx->wins.svc_hints[widx];
        ig_node_t proot = resolve_builder_portal_root(ctx, h->win_root);
        if (!ig_node_is_null(proot) && ig_node_is_alive(ctx, proot)) {
            h->portal_root = proot;
            if (ig_node_is_alive(ctx, h->layer) && !ig_node_eq(ig_node_parent(ctx, h->layer), proot)) {
                ig_node_append(ctx, proot, h->layer);
            }
        }
        return h;
    }
    ig_scope_t sc = ig_win_ensure_svc_scope(ctx, widx);
    ig_node_t saved_last = ctx->build_last;
    ig_scope_push(ctx, sc);
    ig_hints_t *svc = ig_hints_create(ctx, win);
    ig_scope_pop(ctx);
    ctx->build_last = saved_last;
    ctx->wins.svc_hints[widx] = svc;
    return svc;
}

ig_inspector_t *ig_win_inspector(ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return NULL;
    if (ctx->wins.svc_inspector[widx]) return (ig_inspector_t *)ctx->wins.svc_inspector[widx];
    ig_scope_t sc = ig_win_ensure_svc_scope(ctx, widx);
    ig_node_t saved_last = ctx->build_last;
    ig_scope_push(ctx, sc);
    ig_inspector_t *svc = ig_inspector_create(ctx, win);
    ig_scope_pop(ctx);
    ctx->build_last = saved_last;
    ctx->wins.svc_inspector[widx] = svc;
    return svc;
}

/* ==================== Custom GPU Shader Canvas Component ==================== */

typedef struct {
    ig_ev_fn fn;
    void     *ud;
} sc_key_box_t;

static void shader_canvas_key_cb(ig_ev_t *ev, void *ud) {
    if (!ev || !ud) return;
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        sc_key_box_t *box = (sc_key_box_t *)ud;
        ig_ev_fn fn = box->fn;
        void *cb_ud = box->ud;
        if (fn) {
            ev->stop_propagation = true;
            ev->prevent_default  = true;
            fn(ev, cb_ud);
        }
    }
}

ig_node_t ig_build_shader_canvas(ig_ctx_t *ctx, ig_node_t parent,
                                   const ig_shader_canvas_spec_t *spec) {
    if (!ctx || !spec) return IG_NODE_NULL;
    ig_node_t n = ig_node_create(ctx, IG_NODE_SHADER);
    if (ig_node_is_null(n)) return IG_NODE_NULL;

    ig_layout_in_t li = ig_layout_in_default();
    li.pos       = spec->position;
    li.width     = spec->w;
    li.height    = spec->h;
    li.min_w     = spec->min_w;
    li.min_h     = spec->min_h;
    li.flex_grow = spec->grow;
    if (spec->position == IG_POS_ABSOLUTE) {
        li.inset_x = spec->inset_left;
        li.inset_y = spec->inset_top;
        if (li.width.unit == IG_LEN_AUTO) {
            li.width = ig_pct(100.0f);
        }
        if (li.height.unit == IG_LEN_AUTO) {
            li.height = ig_pct(100.0f);
        }
    }
    ig_node_set_layout(ctx, n, &li);

    ig_style_t st = ig_style_default();
    float rad = spec->radius;
    if (spec->radius_rem > 0.0f) rad = spec->radius_rem * ig_ctx_tokens(ctx)->rem_px;
    if (rad > 0.0f) st.radius = ig_radii_all(rad);
    st.opacity = (spec->opacity > 0.0f) ? ig_clampf(spec->opacity, 0.0f, 1.0f) : 1.0f;
    st.z_index = spec->z_index;
    if (spec->on_click) {
        st.cursor = (spec->cursor != IG_CURSOR_INHERIT) ? spec->cursor : IG_CURSOR_POINTER;
    } else if (spec->decorative) {
        st.pointer_events = IG_PE_NONE;
    } else if (spec->cursor != IG_CURSOR_INHERIT) {
        st.cursor = spec->cursor;
    }
    ig_node_set_style(ctx, n, &st);

    {
        uint32_t idx = 0u;
        if (ig_node_resolve(ctx, n, &idx)) {
            ig_node_content_t *cn = ig_node_content_ensure(ctx, idx);
            if (cn) {
                cn->shader     = spec->shader;
                cn->image_id   = spec->image;
                cn->image_b_id = spec->image_b;
            }
        }
    }
    ig_shader_canvas_bind_imgs_(ctx, n, spec->image_sig, spec->image_b_sig);
    if (spec->initial_params && spec->initial_param_count > 0u) {
        ig_shader_canvas_set_params(ctx, n, spec->initial_params, spec->initial_param_count);
    }

    if (spec->on_click) {
        ig_a11y_set_role(ctx, n, IG_A11Y_ROLE_BUTTON);
        ig_a11y_set_label(ctx, n, (spec->a11y_label && spec->a11y_label[0]) ? spec->a11y_label : "Interactive shader canvas");
        ig_a11y_set_states(ctx, n, IG_A11Y_STATE_FOCUSABLE, true);
        (void)ig_node_on(ctx, n, IG_EV_CLICK, false, spec->on_click, spec->on_click_ud);
        sc_key_box_t *kb = (sc_key_box_t *)ig_scope_alloc(ctx, sizeof(sc_key_box_t));
        if (kb) {
            kb->fn = spec->on_click;
            kb->ud = spec->on_click_ud;
            (void)ig_node_on(ctx, n, IG_EV_KEY_DOWN, false, shader_canvas_key_cb, kb);
        }
    } else if (spec->decorative) {
        ig_a11y_set_role(ctx, n, IG_A11Y_ROLE_NONE);
        ig_a11y_set_states(ctx, n, IG_A11Y_STATE_HIDDEN, true);
    } else {
        ig_a11y_set_role(ctx, n, IG_A11Y_ROLE_IMAGE);
        if (spec->a11y_label && spec->a11y_label[0]) {
            ig_a11y_set_label(ctx, n, spec->a11y_label);
        }
    }

    if (spec->on_frame) {
        (void)ig_on_frame(ctx, spec->animate_sig, spec->on_frame, spec->on_frame_ud);
    } else if (!ig_sig_is_null(spec->animate_sig)) {
        ig_shader_canvas_attach_local_clock(ctx, n, spec->animate_sig);
    }

    if (!ig_node_is_null(parent)) {
        ig_node_append(ctx, parent, n);
    }
    ctx->build_last = n;
    return n;
}

/* ==================== 34. Inline Code Chips Prose (IG_PROSE) ==================== */

ig_node_t ig_build_prose(ig_ctx_t *ctx, const ig_prose_t *spec) {
    if (!ctx) return IG_NODE_NULL;
    const char *src = (spec && spec->text) ? spec->text : "";
    size_t src_len = strlen(src);

    ig_str_buf_t out;
    ig_str_buf_init(&out, ctx->alloc);

    ig_text_span_t stack_spans[16];
    ig_text_span_t *spans = stack_spans;
    uint32_t span_count = 0u;
    uint32_t span_cap   = 16u;

    size_t i = 0u;
    while (i < src_len) {
        if (src[i] == '`') {
            if (i + 1u < src_len && src[i + 1u] == '`') {
                /* Escaped double backtick -> literal single backtick */
                (void)ig_str_buf_append(&out, "`", 1u);
                i += 2u;
                continue;
            }
            size_t close_pos = i + 1u;
            while (close_pos < src_len && src[close_pos] != '`') close_pos++;
            if (close_pos < src_len && close_pos > i + 1u) {
                const char *sym = src + i + 1u;
                uint32_t sym_len = (uint32_t)(close_pos - (i + 1u));
                uint32_t sp_start = (uint32_t)out.len;
                (void)ig_str_buf_append(&out, sym, sym_len);

                if (span_count >= span_cap) {
                    uint32_t ncap = span_cap * 2u;
                    ig_text_span_t *ns = NULL;
                    if (spans == stack_spans) {
                        ns = (ig_text_span_t *)ig_mem_realloc(&ctx->alloc, NULL, (size_t)ncap * sizeof(ig_text_span_t));
                        if (ns) memcpy(ns, stack_spans, (size_t)span_count * sizeof(ig_text_span_t));
                    } else {
                        ns = (ig_text_span_t *)ig_mem_realloc(&ctx->alloc, spans, (size_t)ncap * sizeof(ig_text_span_t));
                    }
                    if (ns) {
                        spans    = ns;
                        span_cap = ncap;
                    }
                }
                if (span_count < span_cap) {
                    ig_text_span_t *sp = &spans[span_count++];
                    memset(sp, 0, sizeof(*sp));
                    sp->start     = sp_start;
                    sp->len       = sym_len;
                    sp->monospace = true;
                    float chip_rad = fmaxf(2.0f, roundf(ctx->tokens.rem_px * 0.18f));
                    uint32_t lid = (spec && spec->resolve_link)
                                 ? spec->resolve_link(sym, sym_len, spec->ud) : 0u;
                    if (lid != 0u) {
                        sp->fg_tok       = IG_TOK_ACCENT_FG;
                        sp->bg_tok       = IG_TOK_SURFACE_TINTED;
                        sp->bg_radius_px = chip_rad;
                        sp->underline    = true;
                        sp->link_id      = lid;
                    } else {
                        sp->fg_tok       = IG_TOK_FG_PRIMARY;
                        sp->bg_tok       = IG_TOK_SURFACE_CODE;
                        sp->bg_radius_px = chip_rad;
                    }
                }
                i = close_pos + 1u;
                continue;
            }
        }
        size_t plain_start = i;
        i++;
        while (i < src_len && src[i] != '`') i++;
        (void)ig_str_buf_append(&out, src + plain_start, i - plain_start);
    }

    ig_color_tok_t fg_tok = (spec && spec->fg_tok != IG_TOK_NONE) ? spec->fg_tok : IG_TOK_FG_SECONDARY;
    bool do_wrap = !(spec && spec->no_wrap);
    bool do_sel  = !(spec && spec->non_selectable);
    ig_node_t node = ig_build_text(ctx, ig_str_buf_cstr(&out), &(ig_text_t){
        .role           = spec ? spec->role : IG_TYPE_BODY,
        .fg_tok         = fg_tok,
        .wrap           = do_wrap,
        .selectable     = do_sel,
        .non_selectable = !do_sel,
        .align          = spec ? spec->align : IG_TEXT_LEFT,
    });
    if (!ig_node_is_null(node)) {
        if (span_count > 0u) {
            ig_node_set_text_spans(ctx, node, spans, span_count);
        }
        if (spec && spec->on_link_click) {
            ig_node_set_span_click(ctx, node, spec->on_link_click, spec->ud);
        }
        if (spec && spec->a11y_label && spec->a11y_label[0]) {
            ig_a11y_set_label(ctx, node, spec->a11y_label);
        }
    }

    if (spans != stack_spans) ig_mem_free(&ctx->alloc, spans);
    ig_str_buf_free(&out);
    ctx->build_last = node;
    return node;
}

/* ==================== 35. Multi-Line Soft-Wrapping TextArea (IG_TEXTAREA) ==================== */

typedef struct {
    uint32_t byte_start;
    uint32_t byte_end;
    uint32_t next_start;
    float    width_px;
} ig_ta_vline_t;

typedef struct {
    ig_node_t sel_node;
    ig_node_t txt_node;
} ig_ta_slot_t;

typedef struct {
    ig_alloc_t        alloc;
    ig_ctx_t         *ctx;
    ig_scope_t        owner_scope;
    ig_node_t         box;
    ig_node_t         canvas_box;
    ig_node_t         ph_node;
    ig_node_t         caret_node;
    ig_doc_t          doc;
    bool               owns_doc;
    ig_sig_t          value_sig;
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
    ig_ta_vline_t    *lines;
    uint32_t           line_count;
    uint32_t           line_cap;
    ig_ta_slot_t     *slots;
    uint32_t           slot_count;
    uint32_t           slot_cap;
    ig_text_change_fn on_change;
    ig_text_change_fn on_submit;
    void              *ud;
} ig_ta_rt_t;

static void ig_ta_cleanup(void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (!rt) return;
    if (rt->owns_doc && !ig_doc_is_null(rt->doc)) {
        ig_doc_destroy(rt->ctx, rt->doc);
    }
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->placeholder);
    ig_mem_free(&a, rt->lines);
    ig_mem_free(&a, rt->slots);
}

static size_t ta_utf8_next(const char *s, size_t len, size_t pos) {
    if (pos >= len) return len;
    pos++;
    while (pos < len && (((uint8_t)s[pos] & 0xC0u) == 0x80u)) pos++;
    return pos;
}

static void ta_push_vline(ig_ta_rt_t *rt, uint32_t bs, uint32_t be, uint32_t ns, float w) {
    if (rt->line_count >= rt->line_cap) {
        uint32_t ncap = rt->line_cap ? rt->line_cap * 2u : 16u;
        ig_ta_vline_t *nl = (ig_ta_vline_t *)ig_mem_realloc(
            &rt->alloc, rt->lines, (size_t)ncap * sizeof(ig_ta_vline_t));
        if (!nl) return;
        rt->lines    = nl;
        rt->line_cap = ncap;
    }
    ig_ta_vline_t *vl = &rt->lines[rt->line_count++];
    vl->byte_start = bs;
    vl->byte_end   = be;
    vl->next_start = ns;
    vl->width_px   = w;
}

static void ta_build_vlines(ig_ctx_t *ctx, ig_ta_rt_t *rt, const char *s, uint32_t len,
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

        float full_w = ig_measure_advance_px(ctx, s + pos, hard_end - pos, fpx, mono);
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
                float cand_w = ig_measure_advance_px(ctx, s + lp, w_end - lp, fpx, mono);
                if (last_fit > lp && cand_w > eff_w + 0.25f) {
                    break;
                }
                if (last_fit == lp && cand_w > eff_w + 0.25f) {
                    /* Unbreakable long token wider than wrap_w: break cleanly on UTF-8 codepoint boundary */
                    uint32_t split = (uint32_t)ta_utf8_next(s, hard_end, lp);
                    float sw = ig_measure_advance_px(ctx, s + lp, split - lp, fpx, mono);
                    while (split < w_end) {
                        uint32_t nxt = (uint32_t)ta_utf8_next(s, hard_end, split);
                        float nw = ig_measure_advance_px(ctx, s + lp, nxt - lp, fpx, mono);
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
                last_w   = ig_measure_advance_px(ctx, s + lp, last_fit - lp, fpx, mono);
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

static uint32_t ta_pos_to_vrow(const ig_ta_rt_t *rt, uint32_t byte_pos) {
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

static uint32_t ta_vrow_x_to_pos(ig_ctx_t *ctx, const ig_ta_rt_t *rt, const char *s,
                                 uint32_t vrow, float local_x, float fpx, bool mono) {
    if (!rt || rt->line_count == 0u) return 0u;
    if (vrow >= rt->line_count) vrow = rt->line_count - 1u;
    const ig_ta_vline_t *vl = &rt->lines[vrow];
    if (local_x <= 0.0f || vl->byte_end <= vl->byte_start) return vl->byte_start;
    uint32_t best = vl->byte_start;
    float best_d  = local_x;
    uint32_t p = vl->byte_start;
    while (p < vl->byte_end) {
        p = (uint32_t)ta_utf8_next(s, vl->byte_end, p);
        float w = ig_measure_advance_px(ctx, s + vl->byte_start, p - vl->byte_start, fpx, mono);
        float d = fabsf(w - local_x);
        if (d < best_d) {
            best_d = d;
            best   = p;
        }
        if (w > local_x + fpx) break;
    }
    return best;
}

static void ta_ensure_slots(ig_ctx_t *ctx, ig_ta_rt_t *rt, uint32_t want) {
    if (rt->slot_count >= want) return;
    if (want > rt->slot_cap) {
        uint32_t ncap = rt->slot_cap ? rt->slot_cap * 2u : 8u;
        while (ncap < want) ncap *= 2u;
        ig_ta_slot_t *ns = (ig_ta_slot_t *)ig_mem_realloc(
            &rt->alloc, rt->slots, (size_t)ncap * sizeof(ig_ta_slot_t));
        if (!ns) return;
        rt->slots    = ns;
        rt->slot_cap = ncap;
    }
    bool pushed = false;
    if (!ig_scope_is_null(rt->owner_scope)) {
        ig_scope_push(ctx, rt->owner_scope);
        pushed = true;
    }
    while (rt->slot_count < want) {
        ig_ta_slot_t *sl = &rt->slots[rt->slot_count++];
        sl->sel_node = ig_node_create(ctx, IG_NODE_BOX);
        ig_node_append(ctx, rt->canvas_box, sl->sel_node);
        {
            ig_layout_in_t sli = ig_layout_in_default();
            sli.display = IG_DISPLAY_NONE;
            sli.pos     = IG_POS_ABSOLUTE;
            ig_node_set_layout(ctx, sl->sel_node, &sli);
            ig_style_t sst = ig_style_default();
            sst.bg_kind        = IG_BG_SOLID;
            sst.bg_tok         = IG_TOK_SURFACE_TINTED;
            sst.radius         = ig_radii_all(3.0f);
            sst.z_index        = 1;
            sst.pointer_events = IG_PE_NONE;
            ig_node_set_style(ctx, sl->sel_node, &sst);
        }

        sl->txt_node = ig_node_create(ctx, IG_NODE_TEXT);
        ig_node_append(ctx, rt->canvas_box, sl->txt_node);
        {
            ig_layout_in_t tli = ig_layout_in_default();
            tli.display = IG_DISPLAY_NONE;
            tli.pos     = IG_POS_ABSOLUTE;
            ig_node_set_layout(ctx, sl->txt_node, &tli);
            ig_style_t tst = ig_style_default();
            tst.z_index        = 2;
            tst.pointer_events = IG_PE_NONE;
            ig_node_set_style(ctx, sl->txt_node, &tst);
        }
        ig_node_set_text_style(ctx, sl->txt_node, rt->monospace ? IG_TYPE_CODE : IG_TYPE_BODY,
                                IG_TOK_FG_PRIMARY, ig_rgba(0, 0, 0, 0), false);
        ig_node_set_text_selectable(ctx, sl->txt_node, false);
        ig_node_set_text_fixed_box(ctx, sl->txt_node, true);
        ig_node_set_pointer_events(ctx, sl->txt_node, IG_PE_NONE);
    }
    if (pushed) ig_scope_pop(ctx);
}

static void ta_sync_border(ig_ctx_t *ctx, ig_ta_rt_t *rt) {
    uint32_t bidx = 0u;
    if (!ig_node_resolve(ctx, rt->box, &bidx)) return;
    bool focused = ig_node_eq(ig_focus_get(ctx), rt->box);
    uint8_t want_bd = (uint8_t)(focused ? IG_TOK_ACCENT_FG
                              : (rt->hovered ? IG_TOK_BORDER_STRONG : IG_TOK_BORDER_SUBTLE));
    float want_bw = focused ? 1.5f : 1.0f;
    if (ctx->nodes.style_hot[bidx].border_tok != want_bd ||
        fabsf(ctx->nodes.style_hot[bidx].border_w - want_bw) > 0.01f) {
        ctx->nodes.style_hot[bidx].border_tok = want_bd;
        ctx->nodes.style_hot[bidx].border_w   = want_bw;
        ig_node_mark_dirty(ctx, rt->box, IG_DIRTY_PAINT);
    }
}

static float ta_inner_wrap_w(ig_ctx_t *ctx, const ig_ta_rt_t *rt) {
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float pad_x = rem * 0.65f;
    ig_rect_t cr = ig_node_rect(ctx, rt->canvas_box);
    if (cr.w > 24.0f) return cr.w - 4.0f;
    ig_rect_t br = ig_node_rect(ctx, rt->box);
    float gutter = 0.0f;
    uint32_t bidx = 0u;
    if (ig_node_resolve(ctx, rt->box, &bidx)) {
        gutter = ctx->nodes.layout_out[bidx].gutter_r;
    }
    if (br.w > pad_x * 2.0f + gutter + 16.0f) {
        return br.w - pad_x * 2.0f - gutter - 4.0f;
    }
    return rem * 20.0f;
}

static float ta_line_height(const ig_ctx_t *ctx, ig_node_t box, float fpx) {
    return ig_snap_phys_px(ceilf(fpx * 1.38f), ig_node_dpi_scale(ctx, box));
}

static void ig_ta_sync_view(ig_ctx_t *ctx, ig_ta_rt_t *rt) {
    if (!ctx || !rt || !ig_node_is_alive(ctx, rt->box)) return;
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float rem    = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float fpx    = rt->monospace ? tok->fs_code : tok->fs_body;
    float dpi    = ig_node_dpi_scale(ctx, rt->box);
    float raw_lh = ceilf(fpx * 1.38f);
    float lh_phys = (dpi >= 0.5f) ? roundf(raw_lh * dpi) : raw_lh;
    float line_h = ta_line_height(ctx, rt->box, fpx);
    float pad_y  = ceilf(rem * 0.45f);
    rt->last_dpi = dpi;

    ta_sync_border(ctx, rt);

    ig_str_buf_t txt;
    ig_str_buf_init(&txt, ctx->alloc);
    (void)ig_doc_get_text(ctx, rt->doc, &txt);

    uint32_t pre_cur = 0u;
    const char *pre = ig_doc_preedit(ctx, rt->doc, &pre_cur);
    size_t pre_len  = pre ? strlen(pre) : 0u;
    uint32_t cur    = ig_doc_cursor(ctx, rt->doc);
    uint32_t lo = 0u, hi = 0u;
    ig_doc_get_selection(ctx, rt->doc, &lo, &hi);
    bool focused = ig_node_eq(ig_focus_get(ctx), rt->box);

    /* Build combined visual string (inserting IME preedit inline when active) */
    ig_str_buf_t vis;
    ig_str_buf_init(&vis, ctx->alloc);
    uint32_t eff_cur = cur;
    uint32_t pre_start = 0u;
    if (pre_len > 0u) {
        uint32_t ins = cur <= txt.len ? cur : (uint32_t)txt.len;
        pre_start = ins;
        if (ins > 0u) (void)ig_str_buf_append(&vis, txt.data, ins);
        (void)ig_str_buf_append(&vis, pre, pre_len);
        if (ins < txt.len) (void)ig_str_buf_append(&vis, txt.data + ins, txt.len - ins);
        uint32_t pre_adv = pre_cur <= pre_len ? pre_cur : (uint32_t)pre_len;
        eff_cur = ins + pre_adv;
    } else if (txt.len > 0u) {
        (void)ig_str_buf_append(&vis, txt.data, txt.len);
    }

    float wrap_w = ta_inner_wrap_w(ctx, rt);
    rt->last_wrap_w = wrap_w;
    ta_build_vlines(ctx, rt, ig_str_buf_cstr(&vis), (uint32_t)vis.len, fpx, rt->monospace, wrap_w);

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
    if (ig_node_resolve(ctx, rt->box, &bidx)) {
        ig_layout_ext_t *blx = ig_node_layout_ext_ensure(ctx, bidx);
        if (blx) {
            if (fabsf(blx->min_h.val - min_box_h) > 0.5f || blx->min_h.unit != IG_LEN_PX ||
                fabsf(blx->max_h.val - max_box_h) > 0.5f || blx->max_h.unit != IG_LEN_PX) {
                blx->min_h = ig_px(min_box_h);
                blx->max_h = ig_px(max_box_h);
                ig_node_mark_dirty(ctx, rt->box, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
            }
        }
    }
    uint32_t cvidx = 0u;
    if (ig_node_resolve(ctx, rt->canvas_box, &cvidx)) {
        ig_layout_hot_t *cvlh = &ctx->nodes.layout_hot[cvidx];
        if (fabsf(cvlh->height_val - content_h) > 0.5f || cvlh->height_u != (uint8_t)IG_LEN_PX) {
            ig_lh_set_h(cvlh, ig_px(content_h));
            ig_node_mark_dirty(ctx, rt->canvas_box, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
        }
    }

    /* Placeholder visibility */
    bool is_empty = (vis.len == 0u);
    if (is_empty) {
        ig_node_set_display(ctx, rt->ph_node, IG_DISPLAY_FLEX);
        ig_node_set_text_style(ctx, rt->ph_node, rt->monospace ? IG_TYPE_CODE : IG_TYPE_BODY,
                                IG_TOK_FG_TERTIARY, ig_rgba(0, 0, 0, 0), true);
        ig_node_set_text(ctx, rt->ph_node, rt->placeholder ? rt->placeholder : "");
    } else {
        ig_node_set_display(ctx, rt->ph_node, IG_DISPLAY_NONE);
    }

    /* Populate visual line slots */
    uint32_t need_slots = is_empty ? 0u : lcnt;
    ta_ensure_slots(ctx, rt, need_slots);
    const char *vstr = ig_str_buf_cstr(&vis);
    for (uint32_t r = 0u; r < rt->slot_count; r++) {
        ig_ta_slot_t *sl = &rt->slots[r];
        if (r >= need_slots) {
            ig_node_set_display(ctx, sl->txt_node, IG_DISPLAY_NONE);
            ig_node_set_display(ctx, sl->sel_node, IG_DISPLAY_NONE);
            continue;
        }
        const ig_ta_vline_t *vl = &rt->lines[r];
        float ly = (dpi >= 0.5f) ? (((float)r * lh_phys) / dpi) : ((float)r * line_h);

        uint32_t tidx = 0u;
        if (ig_node_resolve(ctx, sl->txt_node, &tidx)) {
            ig_layout_hot_t *tli = &ctx->nodes.layout_hot[tidx];
            ig_layout_ext_t *tlx = ig_node_layout_ext_ensure(ctx, tidx);
            tli->display = (uint8_t)IG_DISPLAY_FLEX;
            if (tlx) {
                tlx->inset_x = ig_px(0.0f);
                tlx->inset_y = ig_px(ly);
            }
            ig_lh_set_h(tli, ig_px(line_h));
        }
        uint32_t seg_len = vl->byte_end > vl->byte_start ? (vl->byte_end - vl->byte_start) : 0u;
        ig_node_set_text_style(ctx, sl->txt_node, rt->monospace ? IG_TYPE_CODE : IG_TYPE_BODY,
                                IG_TOK_FG_PRIMARY, ig_rgba(0, 0, 0, 0), false);
        ig_node_set_text_n(ctx, sl->txt_node, vstr + vl->byte_start, seg_len);
        ig_node_set_user_id(ctx, sl->txt_node, ((uint64_t)1u << 63) | (uint64_t)vl->byte_start);
        if (pre_len > 0u && pre_start < vl->byte_end && pre_start + pre_len > vl->byte_start) {
            uint32_t ps0 = pre_start > vl->byte_start ? (pre_start - vl->byte_start) : 0u;
            uint32_t ps1 = (pre_start + (uint32_t)pre_len < vl->byte_end)
                         ? (pre_start + (uint32_t)pre_len - vl->byte_start) : seg_len;
            if (ps1 > ps0) {
                ig_text_span_t sp;
                memset(&sp, 0, sizeof(sp));
                sp.start     = ps0;
                sp.len       = ps1 - ps0;
                sp.fg_tok    = IG_TOK_ACCENT_FG;
                sp.underline = true;
                sp.monospace = rt->monospace;
                ig_node_set_text_spans(ctx, sl->txt_node, &sp, 1u);
            } else {
                ig_node_set_text_spans(ctx, sl->txt_node, NULL, 0u);
            }
        } else {
            ig_node_set_text_spans(ctx, sl->txt_node, NULL, 0u);
        }
        ig_node_mark_dirty(ctx, sl->txt_node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);

        /* Multi-line selection highlight box for this visual line */
        uint32_t sidx = 0u;
        if (ig_node_resolve(ctx, sl->sel_node, &sidx)) {
            if (focused && pre_len == 0u && hi > lo &&
                hi > vl->byte_start && lo < vl->next_start) {
                uint32_t s0 = lo > vl->byte_start ? lo : vl->byte_start;
                uint32_t s1 = hi < vl->byte_end ? hi : vl->byte_end;
                float x0 = (s0 > vl->byte_start)
                         ? ig_measure_advance_px(ctx, vstr + vl->byte_start, s0 - vl->byte_start, fpx, rt->monospace)
                         : 0.0f;
                float x1 = (s1 > vl->byte_start)
                         ? ig_measure_advance_px(ctx, vstr + vl->byte_start, s1 - vl->byte_start, fpx, rt->monospace)
                         : 0.0f;
                if (hi >= vl->next_start && vl->next_start > vl->byte_end) {
                    x1 += fpx * 0.35f; /* show newline selection pill */
                }
                if (x1 < x0 + 4.0f) x1 = x0 + 4.0f;
                ig_layout_hot_t *sli = &ctx->nodes.layout_hot[sidx];
                ig_layout_ext_t *slx = ig_node_layout_ext_ensure(ctx, sidx);
                sli->display = (uint8_t)IG_DISPLAY_FLEX;
                if (slx) {
                    slx->inset_x = ig_px(x0);
                    slx->inset_y = ig_px(ly);
                }
                ig_lh_set_w(sli, ig_px(x1 - x0));
                ig_lh_set_h(sli, ig_px(line_h));
                ig_node_mark_dirty(ctx, sl->sel_node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
            } else {
                ig_node_set_display(ctx, sl->sel_node, IG_DISPLAY_NONE);
            }
        }
    }

    /* Caret placement + auto-scroll into view */
    uint32_t crow = ta_pos_to_vrow(rt, eff_cur);
    const ig_ta_vline_t *cvl = &rt->lines[crow];
    uint32_t cl_off = (eff_cur > cvl->byte_start)
                    ? ((eff_cur <= cvl->byte_end) ? (eff_cur - cvl->byte_start) : (cvl->byte_end - cvl->byte_start))
                    : 0u;
    float caret_x = (cl_off > 0u)
                  ? ig_measure_advance_px(ctx, vstr + cvl->byte_start, cl_off, fpx, rt->monospace)
                  : 0.0f;
    float caret_y = (dpi >= 0.5f) ? (((float)crow * lh_phys) / dpi) : ((float)crow * line_h);

    ig_rect_t brect = ig_node_rect(ctx, rt->box);
    rt->last_box_h = brect.h;
    float inner_h = (brect.h > pad_y * 2.0f + 4.0f) ? (brect.h - pad_y * 2.0f) : ((float)vis_rows * line_h);
    float sy = rt->scroll_y;
    if (ig_node_resolve(ctx, rt->box, &bidx)) {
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
    ig_node_set_scroll(ctx, rt->box, 0.0f, sy);

    uint32_t cidx = 0u;
    if (ig_node_resolve(ctx, rt->caret_node, &cidx)) {
        if (focused && !rt->disabled && !rt->read_only) {
            ctx->ime_caret_node = rt->caret_node;
            ig_layout_hot_t *cli = &ctx->nodes.layout_hot[cidx];
            ig_layout_ext_t *clx = ig_node_layout_ext_ensure(ctx, cidx);
            cli->display = (uint8_t)IG_DISPLAY_FLEX;
            if (clx) {
                clx->inset_x = ig_px(caret_x > 0.8f ? (caret_x - 0.8f) : 0.0f);
                clx->inset_y = ig_px(caret_y + 1.0f);
            }
            ig_lh_set_w(cli, ig_px(1.6f));
            ig_lh_set_h(cli, ig_px(fmaxf(10.0f, line_h - 2.0f)));
            ig_node_mark_dirty(ctx, rt->caret_node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
        } else {
            ig_node_set_display(ctx, rt->caret_node, IG_DISPLAY_NONE);
        }
    }

    ig_a11y_set_value_str(ctx, rt->box, ig_str_buf_cstr(&txt));
    if (!ig_sig_is_null(rt->value_sig) && !rt->syncing_sig) {
        rt->syncing_sig = true;
        ig_sig_set_str(ctx, rt->value_sig, ig_str_buf_cstr(&txt));
        rt->syncing_sig = false;
    }
    ig_str_buf_free(&vis);
    ig_str_buf_free(&txt);
}

static void ig_ta_doc_effect(ig_ctx_t *ctx, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_doc_version_sig(ctx, rt->doc));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    ig_ta_sync_view(ctx, rt);
}

static void ig_ta_sig_effect(ig_ctx_t *ctx, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (ig_sig_is_null(rt->value_sig)) return;
    const char *sv = ig_sig_get_str(ctx, rt->value_sig);
    if (rt->syncing_sig || !sv) return;
    ig_str_buf_t cur;
    ig_str_buf_init(&cur, ctx->alloc);
    (void)ig_doc_get_text(ctx, rt->doc, &cur);
    if (strcmp(ig_str_buf_cstr(&cur), sv) != 0) {
        rt->syncing_sig = true;
        ig_doc_set_text(ctx, rt->doc, sv, strlen(sv));
        rt->syncing_sig = false;
    }
    ig_str_buf_free(&cur);
}

static uint32_t ig_ta_hit_pos(ig_ctx_t *ctx, ig_ta_rt_t *rt, float world_x, float world_y) {
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float rem    = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float fpx    = rt->monospace ? tok->fs_code : tok->fs_body;
    float line_h = ta_line_height(ctx, rt->box, fpx);
    float pad_x  = rem * 0.65f;
    float pad_y  = ceilf(rem * 0.45f);

    ig_rect_t br = ig_node_rect(ctx, rt->box);
    float sy = rt->scroll_y;
    uint32_t bidx = 0u;
    if (ig_node_resolve(ctx, rt->box, &bidx)) {
        sy = ctx->nodes.layout_out[bidx].scroll_y;
    }
    float lx = (world_x - br.x) - pad_x;
    float ly = (world_y - br.y) + sy - pad_y;
    int r_i = (int)floorf(ly / line_h);
    if (r_i < 0) r_i = 0;

    ig_str_buf_t txt;
    ig_str_buf_init(&txt, ctx->alloc);
    (void)ig_doc_get_text(ctx, rt->doc, &txt);
    if (rt->line_count == 0u) {
        ta_build_vlines(ctx, rt, ig_str_buf_cstr(&txt), (uint32_t)txt.len, fpx, rt->monospace, ta_inner_wrap_w(ctx, rt));
    }
    uint32_t vrow = (uint32_t)r_i;
    if (vrow >= rt->line_count) vrow = rt->line_count - 1u;
    uint32_t pos = ta_vrow_x_to_pos(ctx, rt, ig_str_buf_cstr(&txt), vrow, lx, fpx, rt->monospace);
    ig_str_buf_free(&txt);
    return pos;
}

static void ig_ta_on_down(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (rt->disabled || ev->button != 0u) return;
    ig_focus_set(ev->ctx, rt->box);
    ig_pointer_capture(ev->ctx, rt->box);
    rt->has_pref_x = false;
    uint32_t pos = ig_ta_hit_pos(ev->ctx, rt, ev->x, ev->y);
    if (ev->click_count >= 3u)      ig_doc_select_line_at(ev->ctx, rt->doc, pos);
    else if (ev->click_count == 2u) ig_doc_select_word_at(ev->ctx, rt->doc, pos);
    else                            ig_doc_set_cursor(ev->ctx, rt->doc, pos, (ev->mods & IG_MOD_SHIFT) != 0u);
    ev->stop_propagation = true;
}

static void ig_ta_on_move(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (rt->disabled) return;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->box)) {
        uint32_t pos = ig_ta_hit_pos(ev->ctx, rt, ev->x, ev->y);
        ig_doc_set_cursor(ev->ctx, rt->doc, pos, true);
    }
}

static void ig_ta_on_up(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->box)) {
        ig_pointer_release(ev->ctx);
    }
}

static void ig_ta_on_dbl(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (rt->disabled) return;
    uint32_t pos = ig_ta_hit_pos(ev->ctx, rt, ev->x, ev->y);
    ig_doc_select_word_at(ev->ctx, rt->doc, pos);
}

static void ig_ta_on_triple(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (rt->disabled) return;
    uint32_t pos = ig_ta_hit_pos(ev->ctx, rt, ev->x, ev->y);
    ig_doc_select_line_at(ev->ctx, rt->doc, pos);
}

static void ig_ta_move_vert(ig_ctx_t *ctx, ig_ta_rt_t *rt, int delta_rows, bool extend_sel) {
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float fpx = rt->monospace ? tok->fs_code : tok->fs_body;
    ig_str_buf_t txt;
    ig_str_buf_init(&txt, ctx->alloc);
    (void)ig_doc_get_text(ctx, rt->doc, &txt);
    if (rt->line_count == 0u) {
        ta_build_vlines(ctx, rt, ig_str_buf_cstr(&txt), (uint32_t)txt.len, fpx, rt->monospace, ta_inner_wrap_w(ctx, rt));
    }
    uint32_t cur  = ig_doc_cursor(ctx, rt->doc);
    uint32_t vrow = ta_pos_to_vrow(rt, cur);
    const char *s = ig_str_buf_cstr(&txt);
    if (!rt->has_pref_x) {
        const ig_ta_vline_t *vl = &rt->lines[vrow];
        uint32_t off = (cur > vl->byte_start)
                     ? ((cur <= vl->byte_end) ? (cur - vl->byte_start) : (vl->byte_end - vl->byte_start))
                     : 0u;
        rt->pref_x = (off > 0u) ? ig_measure_advance_px(ctx, s + vl->byte_start, off, fpx, rt->monospace) : 0.0f;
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
    ig_doc_set_cursor(ctx, rt->doc, new_pos, extend_sel);
    ig_str_buf_free(&txt);
}

static void ig_ta_on_key(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (rt->disabled) return;
    ig_node_t box = rt->box;
    ig_doc_t  doc = rt->doc;
    ig_text_change_fn on_change = rt->on_change;
    ig_text_change_fn on_submit = rt->on_submit;
    void *cb_ud = rt->ud;
    bool shift   = (ev->mods & IG_MOD_SHIFT) != 0u;
    bool ctrl    = (ev->mods & IG_MOD_CTRL)  != 0u;
    bool alt     = (ev->mods & IG_MOD_ALT)   != 0u;
    bool super   = (ev->mods & IG_MOD_SUPER) != 0u;
    bool primary = ctrl || super;
    uint32_t k = ev->key;
    uint32_t ch = (k >= IG_KEY_CHAR) ? (k - IG_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';

    if (k == IG_KEY_ESCAPE) {
        ig_doc_clear_preedit(ev->ctx, doc);
        ig_focus_clear(ev->ctx);
        ev->prevent_default = true;
        return;
    }
    if (k == IG_KEY_ENTER) {
        bool do_submit = rt->submit_on_enter ? (!shift) : primary;
        if (do_submit) {
            ev->prevent_default = true;
            if (on_submit) on_submit(ev->ctx, doc, cb_ud);
            return;
        }
        if (!rt->read_only) {
            rt->has_pref_x = false;
            ev->prevent_default = true;
            if (ig_doc_insert_at_cursor(ev->ctx, doc, "\n", 1u, ev->time_ms) &&
                on_change && ig_node_is_alive(ev->ctx, box)) {
                on_change(ev->ctx, doc, cb_ud);
            }
        }
        return;
    }
    if (primary && !alt) {
        if (ch == 'a') { rt->has_pref_x = false; ig_doc_select_all(ev->ctx, doc); ev->prevent_default = true; return; }
        if (ch == 'c') { (void)ig_doc_copy(ev->ctx, doc); ev->prevent_default = true; return; }
        if (ch == 'x' && !rt->read_only) {
            rt->has_pref_x = false;
            ev->prevent_default = true;
            if (ig_doc_cut(ev->ctx, doc, ev->time_ms) &&
                on_change && ig_node_is_alive(ev->ctx, box)) on_change(ev->ctx, doc, cb_ud);
            return;
        }
        if (ch == 'v' && !rt->read_only) {
            rt->has_pref_x = false;
            ev->prevent_default = true;
            if (ig_doc_paste(ev->ctx, doc, ev->time_ms) &&
                on_change && ig_node_is_alive(ev->ctx, box)) on_change(ev->ctx, doc, cb_ud);
            return;
        }
        if (ch == 'z' && !rt->read_only) {
            rt->has_pref_x = false;
            ev->prevent_default = true;
            bool ok = shift ? ig_doc_redo(ev->ctx, doc) : ig_doc_undo(ev->ctx, doc);
            if (ok && on_change && ig_node_is_alive(ev->ctx, box)) on_change(ev->ctx, doc, cb_ud);
            return;
        }
        if (ch == 'y' && !rt->read_only) {
            rt->has_pref_x = false;
            ev->prevent_default = true;
            if (ig_doc_redo(ev->ctx, doc) &&
                on_change && ig_node_is_alive(ev->ctx, box)) on_change(ev->ctx, doc, cb_ud);
            return;
        }
    }

    switch (k) {
        case IG_KEY_LEFT:
            rt->has_pref_x = false;
            if (super && !ctrl && !alt) {
                if (rt->line_count == 0u) ig_doc_move_home(ev->ctx, doc, false, shift);
                else {
                    uint32_t vr = ta_pos_to_vrow(rt, ig_doc_cursor(ev->ctx, doc));
                    ig_doc_set_cursor(ev->ctx, doc, rt->lines[vr].byte_start, shift);
                }
            } else {
                ig_doc_move_left(ev->ctx, doc, ctrl || alt, shift);
            }
            ev->prevent_default = true;
            return;
        case IG_KEY_RIGHT:
            rt->has_pref_x = false;
            if (super && !ctrl && !alt) {
                if (rt->line_count == 0u) ig_doc_move_end(ev->ctx, doc, false, shift);
                else {
                    uint32_t vr = ta_pos_to_vrow(rt, ig_doc_cursor(ev->ctx, doc));
                    ig_doc_set_cursor(ev->ctx, doc, rt->lines[vr].byte_end, shift);
                }
            } else {
                ig_doc_move_right(ev->ctx, doc, ctrl || alt, shift);
            }
            ev->prevent_default = true;
            return;
        case IG_KEY_UP:
            if (super && !ctrl && !alt) { rt->has_pref_x = false; ig_doc_move_home(ev->ctx, doc, true, shift); }
            else                        ig_ta_move_vert(ev->ctx, rt, -1, shift);
            ev->prevent_default = true;
            return;
        case IG_KEY_DOWN:
            if (super && !ctrl && !alt) { rt->has_pref_x = false; ig_doc_move_end(ev->ctx, doc, true, shift); }
            else                        ig_ta_move_vert(ev->ctx, rt, 1, shift);
            ev->prevent_default = true;
            return;
        case IG_KEY_PAGE_UP:
            ig_ta_move_vert(ev->ctx, rt, -(int)(rt->max_rows > 1u ? (rt->max_rows - 1u) : 1u), shift);
            ev->prevent_default = true;
            return;
        case IG_KEY_PAGE_DOWN:
            ig_ta_move_vert(ev->ctx, rt, (int)(rt->max_rows > 1u ? (rt->max_rows - 1u) : 1u), shift);
            ev->prevent_default = true;
            return;
        case IG_KEY_HOME:
            rt->has_pref_x = false;
            if (primary || rt->line_count == 0u) {
                ig_doc_move_home(ev->ctx, doc, primary, shift);
            } else {
                uint32_t vr = ta_pos_to_vrow(rt, ig_doc_cursor(ev->ctx, doc));
                ig_doc_set_cursor(ev->ctx, doc, rt->lines[vr].byte_start, shift);
            }
            ev->prevent_default = true;
            return;
        case IG_KEY_END:
            rt->has_pref_x = false;
            if (primary || rt->line_count == 0u) {
                ig_doc_move_end(ev->ctx, doc, primary, shift);
            } else {
                uint32_t vr = ta_pos_to_vrow(rt, ig_doc_cursor(ev->ctx, doc));
                ig_doc_set_cursor(ev->ctx, doc, rt->lines[vr].byte_end, shift);
            }
            ev->prevent_default = true;
            return;
        case IG_KEY_BACKSPACE:
            rt->has_pref_x = false;
            ev->prevent_default = true;
            if (!rt->read_only && ig_doc_backspace(ev->ctx, doc, ctrl || alt, ev->time_ms) &&
                on_change && ig_node_is_alive(ev->ctx, box)) {
                on_change(ev->ctx, doc, cb_ud);
            }
            return;
        case IG_KEY_DELETE:
            rt->has_pref_x = false;
            ev->prevent_default = true;
            if (!rt->read_only && ig_doc_delete_forward(ev->ctx, doc, ctrl || alt, ev->time_ms) &&
                on_change && ig_node_is_alive(ev->ctx, box)) {
                on_change(ev->ctx, doc, cb_ud);
            }
            return;
        default:
            /* Leave Tab unhandled so WCAG 2.1.2 keyboard navigation moves cleanly to sibling controls */
            return;
    }
}

static void ig_ta_on_text(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (rt->disabled || rt->read_only || !ev->text[0]) return;
    ig_node_t box = rt->box;
    ig_doc_t  doc = rt->doc;
    ig_text_change_fn on_change = rt->on_change;
    void *cb_ud = rt->ud;
    rt->has_pref_x = false;
    ig_str_buf_t norm;
    ig_str_buf_init(&norm, ev->ctx->alloc);
    for (size_t i = 0u; ev->text[i] != '\0'; i++) {
        if (ev->text[i] == '\r') {
            if (ev->text[i + 1u] != '\n') (void)ig_str_buf_append(&norm, "\n", 1u);
        } else {
            (void)ig_str_buf_append(&norm, &ev->text[i], 1u);
        }
    }
    if (norm.len > 0u) {
        ig_doc_commit_preedit(ev->ctx, doc, ig_str_buf_cstr(&norm), ev->time_ms);
        ev->prevent_default = true;
        if (on_change && ig_node_is_alive(ev->ctx, box)) on_change(ev->ctx, doc, cb_ud);
    }
    ig_str_buf_free(&norm);
}

static void ig_ta_on_ime(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (rt->disabled || rt->read_only) return;
    ig_doc_set_preedit(ev->ctx, rt->doc, ev->ime_preedit, ev->ime_cursor);
    ev->prevent_default = true;
}

static void ig_ta_on_context_menu(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (!rt || rt->disabled || ev->prevent_default) return;
    ig_focus_set(ev->ctx, rt->box);
    if (ig_default_context_menu_for_doc(ev->ctx, ev->win, ev->x, ev->y, rt->doc,
                                        rt->read_only, rt->on_change, rt->ud)) {
        ev->prevent_default = true;
    }
}

static void ig_ta_on_focus_blur(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (ev->type == IG_EV_BLUR) ig_doc_clear_preedit(ev->ctx, rt->doc);
    ig_ta_sync_view(ev->ctx, rt);
}

static void ig_ta_on_hover(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    rt->hovered = (ev->type == IG_EV_POINTER_ENTER);
    ta_sync_border(ev->ctx, rt);
}

static void ig_ta_on_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (!rt || rt->in_layout_sync) return;
    float nw = ta_inner_wrap_w(ctx, rt);
    float dpi = ig_node_dpi_scale(ctx, rt->box);
    if (fabsf(dpi - rt->last_dpi) > 0.005f ||
        fabsf(nw - rt->last_wrap_w) > 0.5f || fabsf(rect.h - rt->last_box_h) > 0.5f) {
        rt->in_layout_sync = true;
        ig_ta_sync_view(ctx, rt);
        rt->in_layout_sync = false;
    }
}

ig_node_t ig_build_textarea(ig_ctx_t *ctx, const ig_textarea_t *spec) {
    if (!ctx) return IG_NODE_NULL;
    uint32_t min_rows = (spec && spec->min_rows > 0u) ? spec->min_rows : 3u;
    uint32_t max_rows = (spec && spec->max_rows >= min_rows) ? spec->max_rows
                      : (min_rows > 6u ? min_rows : 6u);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float rem    = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    bool  mono   = spec ? spec->monospace : false;
    float fpx    = mono ? tok->fs_code : tok->fs_body;
    float line_h = ta_line_height(ctx, IG_NODE_NULL, fpx);
    float pad_y  = ceilf(rem * 0.45f);

    ig_node_t box = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir           = IG_DIR_COL,
            .pad           = ig_pad_xy_rem(0.65f, 0.45f),
            .w             = (spec && spec->w.unit != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
            .min_h         = ig_px((float)min_rows * line_h + pad_y * 2.0f),
            .max_h         = ig_px((float)max_rows * line_h + pad_y * 2.0f),
            .scroll_y      = true,
            .clip_overflow = true,
            .auto_gutter   = true,
        },
        .style = {
            .bg_tok     = IG_TOK_SURFACE_BASE,
            .border_tok = IG_TOK_BORDER_SUBTLE,
            .border_w   = 1.0f,
            .radius_rem = 0.40f,
            .opacity    = (spec && spec->disabled) ? 0.55f : 1.0f,
        },
        .role       = IG_A11Y_ROLE_TEXTBOX,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label
                    : ((spec && spec->placeholder) ? spec->placeholder : "Multiline text input"),
    });
    if (ig_node_is_null(box)) return box;

    uint32_t bidx = 0u;
    if (ig_node_resolve(ctx, box, &bidx)) {
        ctx->nodes.style_hot[bidx].cursor = (uint8_t)((spec && spec->disabled)
                                          ? IG_CURSOR_NOT_ALLOWED : IG_CURSOR_TEXT);
        ctx->nodes.style_hot[bidx].flags |= IG_SH_FOCUS_RING;
    }
    ig_a11y_set_states(ctx, box, IG_A11Y_STATE_FOCUSABLE, !(spec && spec->disabled));
    if (spec && spec->disabled) ig_a11y_set_states(ctx, box, IG_A11Y_STATE_DISABLED, true);

    /* Allocate runtime state via ig_scope_alloc and register cleanup AFTER so LIFO frees sub-arrays first */
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ig_scope_alloc(ctx, sizeof(ig_ta_rt_t));
    if (!rt) return box;
    rt->alloc           = ctx->alloc;
    rt->ctx             = ctx;
    rt->owner_scope     = ig_scope_current(ctx);
    rt->box             = box;
    rt->value_sig       = spec ? spec->value_sig : IG_SIG_NULL;
    rt->min_rows        = min_rows;
    rt->max_rows        = max_rows;
    rt->monospace       = mono;
    rt->disabled        = spec ? spec->disabled : false;
    rt->read_only       = spec ? spec->read_only : false;
    rt->submit_on_enter = spec ? spec->submit_on_enter : false;
    rt->on_change       = spec ? spec->on_change : NULL;
    rt->on_submit       = spec ? spec->on_submit : NULL;
    rt->ud              = spec ? spec->ud : NULL;
    if (spec && spec->placeholder) rt->placeholder = ig_strdup_alloc(&ctx->alloc, spec->placeholder);

    if (spec && !ig_doc_is_null(spec->doc)) {
        rt->doc      = spec->doc;
        rt->owns_doc = false;
    } else {
        const char *init = (spec && !ig_sig_is_null(spec->value_sig))
                         ? ig_sig_get_str(ctx, spec->value_sig) : "";
        rt->doc      = ig_doc_create(ctx, init ? init : "");
        rt->owns_doc = true;
    }
    ig_node_set_user_id(ctx, box, (uint64_t)rt->doc.raw);

    ig_builder_push(ctx, box);

    rt->canvas_box = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_pct(100.0f), .h = ig_px((float)min_rows * line_h), .no_shrink = true },
    });
    ig_node_set_pointer_events(ctx, rt->canvas_box, IG_PE_NONE);

    ig_builder_push(ctx, rt->canvas_box);

    rt->ph_node = ig_build_text(ctx, rt->placeholder ? rt->placeholder : "", &(ig_text_t){
        .role           = mono ? IG_TYPE_CODE : IG_TYPE_BODY,
        .fg_tok         = IG_TOK_FG_TERTIARY,
        .wrap           = true,
        .non_selectable = true,
    });
    ig_node_set_pointer_events(ctx, rt->ph_node, IG_PE_NONE);
    {
        ig_layout_in_t pli = *ig_node_get_layout(ctx, rt->ph_node);
        pli.pos     = IG_POS_ABSOLUTE;
        pli.inset_x = ig_px(0.0f);
        pli.inset_y = ig_px(0.0f);
        pli.width   = ig_pct(100.0f);
        ig_node_set_layout(ctx, rt->ph_node, &pli);
    }

    rt->caret_node = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, rt->canvas_box, rt->caret_node);
    {
        ig_layout_in_t cli = ig_layout_in_default();
        cli.display = IG_DISPLAY_NONE;
        cli.pos     = IG_POS_ABSOLUTE;
        ig_node_set_layout(ctx, rt->caret_node, &cli);
        ig_style_t cst = ig_style_default();
        cst.bg_kind        = IG_BG_SOLID;
        cst.bg_tok         = IG_TOK_ACCENT_FG;
        cst.radius         = ig_radii_all(0.0f);
        cst.z_index        = 5;
        cst.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, rt->caret_node, &cst);
    }

    ig_builder_pop(ctx); /* canvas_box */
    ig_builder_pop(ctx); /* box */

    ig_on_cleanup(ctx, ig_ta_cleanup, rt);
    ig_effect_create(ctx, ig_ta_doc_effect, rt);
    if (!ig_sig_is_null(rt->value_sig)) {
        ig_effect_create(ctx, ig_ta_sig_effect, rt);
    }

    ig_node_on(ctx, box, IG_EV_POINTER_DOWN,  false, ig_ta_on_down,       rt);
    ig_node_on(ctx, box, IG_EV_POINTER_MOVE,  false, ig_ta_on_move,       rt);
    ig_node_on(ctx, box, IG_EV_POINTER_UP,    false, ig_ta_on_up,         rt);
    ig_node_on(ctx, box, IG_EV_DBLCLICK,      false, ig_ta_on_dbl,        rt);
    ig_node_on(ctx, box, IG_EV_TRIPLECLICK,   false, ig_ta_on_triple,     rt);
    ig_node_on(ctx, box, IG_EV_KEY_DOWN,      false, ig_ta_on_key,        rt);
    ig_node_on(ctx, box, IG_EV_TEXT_INPUT,    false, ig_ta_on_text,       rt);
    ig_node_on(ctx, box, IG_EV_IME_PREEDIT,   false, ig_ta_on_ime,        rt);
    ig_node_on(ctx, box, IG_EV_FOCUS,         false, ig_ta_on_focus_blur, rt);
    ig_node_on(ctx, box, IG_EV_BLUR,          false, ig_ta_on_focus_blur, rt);
    ig_node_on(ctx, box, IG_EV_POINTER_ENTER, false, ig_ta_on_hover,        rt);
    ig_node_on(ctx, box, IG_EV_POINTER_LEAVE, false, ig_ta_on_hover,        rt);
    ig_node_on(ctx, box, IG_EV_CONTEXT_MENU,  false, ig_ta_on_context_menu, rt);
    ig_node_on_layout(ctx, box, ig_ta_on_layout, rt);

    ctx->build_last = box;
    return box;
}
