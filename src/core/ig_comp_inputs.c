#include "ig_comp_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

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
    ig_node_t row = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.6f),
                    .pad = ig_pad_xy_rem(0.35f, 0.25f), .min_w = ig_rem(2.35f), .min_h = ig_rem(2.25f),
        .opacity = (spec && spec->disabled) ? 0.55f : 1.0f,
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
    ig_node_t box = ig_build_box(ctx, &(const ig_box_t){
        .w = ig_rem(1.35f), .h = ig_rem(1.35f), .align_x = IG_CENTER, .align_y = IG_CENTER,
        .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_BORDER_STRONG,
                    .border_w = 1.5f, .radius_rem = 0.3f,
    });
    uint32_t bidx_cb = 0u;
    if (ig_node_resolve(ctx, box, &bidx_cb)) ctx->nodes.layout_hot[bidx_cb].flex_shrink = 0.0f;
    ig_builder_push(ctx, box);
    ig_node_t ic = ig_build_icon(ctx, IG_ICON_CHECK, &(const ig_icon_spec_t){ .size_rem = 0.9f, .fg_tok = IG_TOK_ACCENT_ON });
    ig_builder_pop(ctx);

    ig_builder_push(ctx, ig_build_col(ctx, &(const ig_col_t){ .gap = ig_rem(0.1f) }));
    ig_build_text(ctx, lbl, &(const ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
    if (spec && spec->sublabel && spec->sublabel[0]) {
        ig_build_text(ctx, spec->sublabel, &(const ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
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
    bool has_lbl = (spec && spec->label && spec->label[0]);
    bool has_sub = (spec && spec->sublabel && spec->sublabel[0]);
    const char *a11y = has_lbl ? spec->label : "Toggle";
    ig_node_t row = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_ROW, .align_x = has_lbl ? IG_SPACE_BETWEEN : IG_CENTER, .align_y = IG_CENTER,
                    .gap = has_lbl ? ig_rem(0.75f) : ig_px(0.0f),
                    .pad = has_lbl ? ig_pad_xy_rem(0.35f, 0.3f) : ig_pad_xy_rem(0.15f, 0.15f),
                    .w = has_lbl ? ig_pct(100.0f) : ig_auto(), .min_h = ig_rem(2.0f),
        .opacity = (spec && spec->disabled) ? 0.55f : 1.0f,
        .role   = IG_A11Y_ROLE_SWITCH, .a11y_label = a11y,
    });
    if (ig_node_is_null(row)) return row;
    uint32_t ridx = 0u;
    if (ig_node_resolve(ctx, row, &ridx)) {
        ctx->nodes.style_hot[ridx].cursor = (uint8_t)((spec && spec->disabled) ? IG_CURSOR_NOT_ALLOWED : IG_CURSOR_POINTER);
    }
    ig_a11y_set_states(ctx, row, IG_A11Y_STATE_FOCUSABLE, !(spec && spec->disabled));
    if (spec && spec->disabled) ig_a11y_set_states(ctx, row, IG_A11Y_STATE_DISABLED, true);

    ig_builder_push(ctx, row);
    if (has_lbl || has_sub) {
        ig_node_t lcol = ig_build_col(ctx, &(const ig_col_t){ .gap = ig_rem(0.1f) });
        uint32_t lcidx = 0u;
        if (ig_node_resolve(ctx, lcol, &lcidx)) ctx->nodes.layout_hot[lcidx].flex_grow = 1.0f;
        ig_builder_push(ctx, lcol);
        if (has_lbl) {
            ig_build_text(ctx, spec->label, &(const ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
        }
        if (has_sub) {
            ig_build_text(ctx, spec->sublabel, &(const ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
        }
        ig_builder_pop(ctx);
    }

    ig_node_t track = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_ROW, .align_y = IG_CENTER, .pad = ig_pad_rem(0.2f),
                    .w = ig_rem(2.75f), .h = ig_rem(1.55f),
        .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.8f, .inner_rim = 0.07f,
    });
    uint32_t tidx_sw = 0u;
    if (ig_node_resolve(ctx, track, &tidx_sw)) ctx->nodes.layout_hot[tidx_sw].flex_shrink = 0.0f;
    ig_builder_push(ctx, track);
    ig_node_t thumb = ig_build_box(ctx, &(const ig_box_t){
        .w = ig_rem(1.15f), .h = ig_rem(1.15f),
        .bg_tok = IG_TOK_FG_PRIMARY, .radius_rem = 0.6f, .elev = IG_ELEV_1,
                    .inner_rim = 0.08f, .tactile_sheen = true,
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
    ig_node_t grp = ig_build_box(ctx, &(const ig_box_t){
        .dir = (spec && spec->horizontal) ? IG_DIR_ROW : IG_DIR_COL,
                    .wrap = (spec && spec->horizontal), .gap = ig_rem(0.45f), .w = ig_pct(100.0f),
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
        ig_node_t r = ig_build_box(ctx, &(const ig_box_t){
            .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.5f),
                        .pad = ig_pad_xy_rem(0.4f, 0.25f), .min_w = ig_rem(2.35f), .min_h = ig_rem(2.2f),
            .role   = IG_A11Y_ROLE_RADIO, .a11y_label = lbl,
        });
        uint32_t ridx = 0u;
        if (ig_node_resolve(ctx, r, &ridx)) ctx->nodes.style_hot[ridx].cursor = (uint8_t)IG_CURSOR_POINTER;
        ig_a11y_set_states(ctx, r, IG_A11Y_STATE_FOCUSABLE, true);
        ig_builder_push(ctx, r);
        ig_node_t ring = ig_build_box(ctx, &(const ig_box_t){
            .w = ig_rem(1.25f), .h = ig_rem(1.25f), .align_x = IG_CENTER, .align_y = IG_CENTER,
            .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_BORDER_STRONG,
                        .border_w = 1.5f, .radius_rem = 0.65f,
        });
        ig_builder_push(ctx, ring);
        ig_node_t dot = ig_build_box(ctx, &(const ig_box_t){
            .w = ig_rem(0.62f), .h = ig_rem(0.62f),
            .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.35f,
        });
        ig_builder_pop(ctx);
        ig_build_text(ctx, lbl, &(const ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY });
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
    ig_comp_ovl_set_open(rt->ctx, IG_OVL_SELECT, &rt->ovl_counted, false);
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
    ig_comp_ovl_set_open(ctx, IG_OVL_SELECT, &rt->ovl_counted, open);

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
    if (ig_comp_ovl_higher_open(ev->ctx, IG_OVL_SELECT)) return;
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
    if (!ig_comp_node_is_descendant_of(ev->ctx, ev->target, rt->trigger) &&
        !ig_comp_node_is_descendant_of(ev->ctx, ev->target, rt->menu)) {
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
    }
}

ig_node_t ig_build_select(ig_ctx_t *ctx, const ig_select_t *spec) {
    ig_node_t col = ig_build_col(ctx, &(const ig_col_t){
        .gap = ig_rem(0.3f),
        .w   = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
    });
    if (!spec || ig_node_is_null(col)) return col;

    ig_builder_push(ctx, col);
    if (spec->label && spec->label[0]) {
        ig_build_text(ctx, spec->label, &(const ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY });
    }
    ig_node_t trig = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                    .gap = ig_rem(0.5f), .pad = ig_pad_xy_rem(0.75f, 0.4f),
                    .w = ig_pct(100.0f), .min_h = ig_rem(2.35f),
        .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.35f, .inner_rim = 0.0f,
        .role   = IG_A11Y_ROLE_COMBOBOX,
        .a11y_label = spec->label ? spec->label : "Select option",
    });
    uint32_t tidx = 0u;
    if (ig_node_resolve(ctx, trig, &tidx)) ctx->nodes.style_hot[tidx].cursor = (uint8_t)IG_CURSOR_POINTER;
    ig_a11y_set_states(ctx, trig, IG_A11Y_STATE_FOCUSABLE, true);
    ig_builder_push(ctx, trig);
    ig_node_t vtxt = ig_build_text(ctx, (spec->count > 0u && spec->options[0]) ? spec->options[0] : "",
                                     &(const ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
                                                   .overflow = IG_TEXT_ELLIPSIS });
    if (!ig_node_is_null(vtxt)) {
        ig_layout_in_t vli = *ig_node_get_layout(ctx, vtxt);
        vli.flex_grow   = 1.0f;
        vli.flex_shrink = 1.0f;
        vli.min_w       = ig_px(0.0f);
        ig_node_set_layout(ctx, vtxt, &vli);
    }
    ig_build_icon(ctx, IG_ICON_CHEVRON_DOWN, &(const ig_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IG_TOK_FG_SECONDARY });
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    ig_node_t wroot = ig_comp_find_win_root(ctx, trig);
    if (ig_node_is_null(wroot)) wroot = col;
    ig_node_t proot = ig_comp_find_portal_root(ctx, trig);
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
        ig_node_t item = ig_build_box(ctx, &(const ig_box_t){
            .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                        .pad = ig_pad_xy_rem(0.65f, 0.35f), .w = ig_pct(100.0f),
                        .min_h = ig_rem(2.2f), .no_shrink = true,
            .radius_rem = 0.42f,
            .role   = IG_A11Y_ROLE_MENUITEM, .a11y_label = o,
        });
        uint32_t iidx = 0u;
        if (ig_node_resolve(ctx, item, &iidx)) ctx->nodes.style_hot[iidx].cursor = (uint8_t)IG_CURSOR_POINTER;
        ig_builder_push(ctx, item);
        ig_node_t ot = ig_build_text(ctx, o, &(const ig_text_t){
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

