#include "ig_comp_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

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
                        (void)ig_transition_bg_tok(ctx, rt->btns[i], (ig_color_tok_t)seg_active_bg,
                                                   IG_BG_SOLID, act_col, 0.14f, IG_EASE_OUT_CUBIC);
                    } else {
                        ctx->nodes.style_hot[bidx].bg_kind  = (uint8_t)IG_BG_SOLID;
                        ctx->nodes.style_hot[bidx].bg_tok   = seg_active_bg;
                        ctx->nodes.style_hot[bidx].bg_color = act_col;
                        (void)ig_transition_bg_tok(ctx, rt->btns[i], IG_TOK_NONE, IG_BG_NONE,
                                                   ig_rgba_a(act_col, 0.0f),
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
            .w    = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
            .h    = (spec && ig_len_unit(spec->h) != IG_LEN_AUTO) ? spec->h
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
        ig_node_on(ctx, out.handle, IG_EV_POINTER_UP,     false, ig_split_up,   rt);
        ig_node_on(ctx, out.handle, IG_EV_POINTER_CANCEL, false, ig_split_up,   rt);
        ig_node_on(ctx, out.handle, IG_EV_DBLCLICK,       false, ig_split_dbl,  rt);
        ig_node_on(ctx, out.handle, IG_EV_KEY_DOWN,     false, ig_split_key,  rt);
    }
    ctx->build_last = out.container;
    return out;
}

