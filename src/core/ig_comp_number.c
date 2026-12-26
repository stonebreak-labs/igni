#include "ig_w4_internal.h"

/* ==================== 3. IG_NUMBER_INPUT ==================== */

typedef struct {
    ig_alloc_t alloc;
    ig_node_t  spin;
    ig_node_t  val_txt;
    ig_sig_t   val_f32;
    ig_sig_t   val_i32;
    bool       use_i32;
    bool       has_bounds;
    float      min_v;
    float      max_v;
    float      step;
    int32_t    precision;
    bool       disabled;
    bool       editing;
    char       edit_buf[64];
    size_t     edit_len;
    bool       scrubbing;
    float      scrub_start_x;
    float      scrub_start_v;
    ig_node_t  scrub_node;
    void     (*on_change)(ig_ctx_t *ctx, float value, void *ud);
    void      *ud;
} w4_num_rt_t;

static void w4_num_free(void *ud) {
    w4_num_rt_t *rt = (w4_num_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt);
}

static float w4_num_get(ig_ctx_t *ctx, const w4_num_rt_t *rt) {
    if (rt->use_i32) return (float)ig_sig_get_i32(ctx, rt->val_i32);
    if (!ig_sig_is_null(rt->val_f32)) return ig_sig_get_f32(ctx, rt->val_f32);
    return 0.0f;
}

static float w4_num_clamp(const w4_num_rt_t *rt, float v) {
    if (rt->has_bounds) v = ig_clampf(v, rt->min_v, rt->max_v);
    if (rt->use_i32) v = floorf(v + (v >= 0.0f ? 0.5f : -0.5f));
    return v;
}

static void w4_num_set(ig_ctx_t *ctx, w4_num_rt_t *rt, float v) {
    if (rt->disabled || !isfinite(v)) return;
    ig_node_t spin = rt->spin;
    void (*cb)(ig_ctx_t *, float, void *) = rt->on_change;
    void *cud = rt->ud;
    float cl = w4_num_clamp(rt, v);
    bool changed = false;
    if (rt->use_i32) {
        if (cl > 2147483520.0f) cl = 2147483520.0f;
        if (cl < -2147483520.0f) cl = -2147483520.0f;
        int32_t iv = (int32_t)cl;
        changed = ig_sig_set_i32(ctx, rt->val_i32, iv);
    } else if (!ig_sig_is_null(rt->val_f32)) {
        changed = ig_sig_set_f32(ctx, rt->val_f32, cl);
    }
    if (changed && cb && ig_node_is_alive(ctx, spin)) {
        cb(ctx, cl, cud);
    }
}

static void w4_num_format(const w4_num_rt_t *rt, float v, char *out, size_t cap) {
    if (!isfinite(v)) v = 0.0f;
    if (rt->use_i32 || rt->precision <= 0) {
        double dv = floor((double)v + (v >= 0.0f ? 0.5 : -0.5));
        if (dv > 2147483647.0) dv = 2147483647.0;
        if (dv < -2147483648.0) dv = -2147483648.0;
        int32_t iv = (int32_t)dv;
        snprintf(out, cap, "%d", (int)iv);
    } else {
        int p = rt->precision > 6 ? 6 : rt->precision;
        snprintf(out, cap, "%.*f", p, (double)v);
    }
}

static void w4_num_sync(ig_ctx_t *ctx, void *ud) {
    w4_num_rt_t *rt = (w4_num_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->spin)) return;
    float v = w4_num_get(ctx, rt);
    char buf[64];
    if (rt->editing) {
        snprintf(buf, sizeof(buf), "%s", rt->edit_buf);
    } else {
        w4_num_format(rt, v, buf, sizeof(buf));
    }
    if (ig_node_is_alive(ctx, rt->val_txt)) {
        ig_node_set_text(ctx, rt->val_txt, buf);
    }
    ig_a11y_set_value_str(ctx, rt->spin, buf);
    if (rt->has_bounds) {
        ig_a11y_set_value_range(ctx, rt->spin, v, rt->min_v, rt->max_v);
    } else {
        ig_a11y_set_value_range(ctx, rt->spin, v, -1e6f, 1e6f);
    }
}

static void w4_num_commit_edit(ig_ctx_t *ctx, w4_num_rt_t *rt) {
    if (!rt->editing) return;
    ig_node_t spin = rt->spin;
    char tmp[64];
    snprintf(tmp, sizeof(tmp), "%s", rt->edit_buf);
    rt->editing     = false;
    rt->edit_buf[0] = '\0';
    rt->edit_len    = 0u;
    float parsed = 0.0f;
    if (w4_parse_f32(tmp, &parsed)) {
        w4_num_set(ctx, rt, parsed);
    }
    if (ig_node_is_alive(ctx, spin)) {
        w4_num_sync(ctx, rt);
    }
}

static void w4_num_dec_click(ig_ev_t *ev, void *ud) {
    w4_num_rt_t *rt = (w4_num_rt_t *)ud;
    if (rt->disabled) return;
    w4_num_commit_edit(ev->ctx, rt);
    float mul = (ev->mods & IG_MOD_SHIFT) ? 10.0f : 1.0f;
    w4_num_set(ev->ctx, rt, w4_num_get(ev->ctx, rt) - rt->step * mul);
    ev->stop_propagation = true;
}

static void w4_num_inc_click(ig_ev_t *ev, void *ud) {
    w4_num_rt_t *rt = (w4_num_rt_t *)ud;
    if (rt->disabled) return;
    w4_num_commit_edit(ev->ctx, rt);
    float mul = (ev->mods & IG_MOD_SHIFT) ? 10.0f : 1.0f;
    w4_num_set(ev->ctx, rt, w4_num_get(ev->ctx, rt) + rt->step * mul);
    ev->stop_propagation = true;
}

static void w4_num_dec_key(ig_ev_t *ev, void *ud) {
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        w4_num_dec_click(ev, ud);
        ev->prevent_default = true;
    }
}

static void w4_num_inc_key(ig_ev_t *ev, void *ud) {
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        w4_num_inc_click(ev, ud);
        ev->prevent_default = true;
    }
}

static void w4_num_scrub_down(ig_ev_t *ev, void *ud) {
    w4_num_rt_t *rt = (w4_num_rt_t *)ud;
    if (rt->disabled || ev->button != IG_MOUSE_LEFT) return;
    w4_num_commit_edit(ev->ctx, rt);
    rt->scrubbing     = true;
    rt->scrub_start_x = ev->x;
    rt->scrub_start_v = w4_num_get(ev->ctx, rt);
    rt->scrub_node    = ev->current_target;
    ig_pointer_capture(ev->ctx, rt->scrub_node);
    ev->stop_propagation = true;
}

static void w4_num_scrub_move(ig_ev_t *ev, void *ud) {
    w4_num_rt_t *rt = (w4_num_rt_t *)ud;
    if (!rt->scrubbing) return;
    if (!ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->scrub_node)) return;
    float dx = ev->x - rt->scrub_start_x;
    float mul = (ev->mods & IG_MOD_SHIFT) ? 10.0f : ((ev->mods & IG_MOD_ALT) ? 0.1f : 1.0f);
    float steps = floorf((dx / 6.0f) + (dx >= 0.0f ? 0.5f : -0.5f));
    w4_num_set(ev->ctx, rt, rt->scrub_start_v + steps * rt->step * mul);
}

static void w4_num_scrub_up(ig_ev_t *ev, void *ud) {
    w4_num_rt_t *rt = (w4_num_rt_t *)ud;
    if (!rt->scrubbing) return;
    rt->scrubbing = false;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->scrub_node)) {
        ig_pointer_release(ev->ctx);
    }
}

static void w4_num_text_input(ig_ev_t *ev, void *ud) {
    w4_num_rt_t *rt = (w4_num_rt_t *)ud;
    if (rt->disabled || !ev->text[0]) return;
    for (const char *p = ev->text; *p; p++) {
        char c = *p;
        bool ok = (c >= '0' && c <= '9') || c == '-' || c == '+' || (!rt->use_i32 && c == '.');
        if (!ok) continue;
        if (!rt->editing) {
            rt->editing = true;
            rt->edit_len = 0u;
            rt->edit_buf[0] = '\0';
        }
        if (rt->edit_len + 1u < sizeof(rt->edit_buf)) {
            rt->edit_buf[rt->edit_len++] = c;
            rt->edit_buf[rt->edit_len] = '\0';
        }
    }
    if (rt->editing) {
        w4_num_sync(ev->ctx, rt);
        ev->prevent_default = true;
    }
}

static void w4_num_key(ig_ev_t *ev, void *ud) {
    w4_num_rt_t *rt = (w4_num_rt_t *)ud;
    if (rt->disabled) return;
    if (ev->key == IG_KEY_UP || ev->key == IG_KEY_DOWN) {
        w4_num_commit_edit(ev->ctx, rt);
        float mul = (ev->mods & IG_MOD_SHIFT) ? 10.0f : 1.0f;
        float d = (ev->key == IG_KEY_UP) ? rt->step * mul : -rt->step * mul;
        w4_num_set(ev->ctx, rt, w4_num_get(ev->ctx, rt) + d);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_HOME && rt->has_bounds) {
        w4_num_commit_edit(ev->ctx, rt);
        w4_num_set(ev->ctx, rt, rt->min_v);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_END && rt->has_bounds) {
        w4_num_commit_edit(ev->ctx, rt);
        w4_num_set(ev->ctx, rt, rt->max_v);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_ENTER) {
        w4_num_commit_edit(ev->ctx, rt);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_ESCAPE && rt->editing) {
        rt->editing = false;
        rt->edit_buf[0] = '\0';
        rt->edit_len = 0u;
        w4_num_sync(ev->ctx, rt);
        ev->prevent_default = true;
        ev->stop_propagation = true;
    } else if (ev->key == IG_KEY_BACKSPACE) {
        if (!rt->editing) {
            w4_num_format(rt, w4_num_get(ev->ctx, rt), rt->edit_buf, sizeof(rt->edit_buf));
            rt->edit_len = strlen(rt->edit_buf);
            rt->editing = true;
        }
        if (rt->edit_len > 0u) {
            rt->edit_buf[--rt->edit_len] = '\0';
        }
        w4_num_sync(ev->ctx, rt);
        ev->prevent_default = true;
    }
}

static void w4_num_blur(ig_ev_t *ev, void *ud) {
    w4_num_commit_edit(ev->ctx, (w4_num_rt_t *)ud);
}

static void w4_num_click(ig_ev_t *ev, void *ud) {
    w4_num_rt_t *rt = (w4_num_rt_t *)ud;
    if (!rt->disabled) ig_focus_set(ev->ctx, rt->spin);
}

ig_node_t ig_build_number_input(ig_ctx_t *ctx, const ig_number_input_t *spec) {
    ig_node_t col = ig_build_col(ctx, &(const ig_col_t){
        .gap = ig_rem(0.30f),
        .w   = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
    });
    if (!spec || ig_node_is_null(col)) return col;

    const char *albl = (spec->a11y_label && spec->a11y_label[0])
                     ? spec->a11y_label
                     : ((spec->label && spec->label[0]) ? spec->label : "Number input");

    ig_builder_push(ctx, col);
    ig_node_t scrub_lbl = IG_NODE_NULL;
    if (spec->label && spec->label[0]) {
        scrub_lbl = ig_build_box(ctx, &(const ig_box_t){
            .dir = IG_DIR_ROW, .align_y = IG_CENTER, .cursor = IG_CURSOR_EW_RESIZE,
        });
        ig_builder_push(ctx, scrub_lbl);
        ig_build_text(ctx, spec->label, &(const ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .non_selectable = true,
        });
        ig_builder_pop(ctx);
    }

    ig_node_t ctrl = ig_build_box(ctx, &(const ig_box_t){
                    .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.25f),
            .pad = ig_pad_xy_rem(0.25f, 0.20f),
            .w = ig_pct(100.0f), .min_h = ig_rem(2.35f),
                    .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
            .border_w = 1.0f, .radius_rem = 0.35f,
            .opacity = spec->disabled ? 0.55f : 1.0f,
        .role       = IG_A11Y_ROLE_TEXTBOX,
        .a11y_label = albl,
    });
    ig_a11y_set_states(ctx, ctrl, IG_A11Y_STATE_FOCUSABLE, !spec->disabled);
    if (spec->disabled) ig_a11y_set_states(ctx, ctrl, IG_A11Y_STATE_DISABLED, true);

    char dec_lbl[80], inc_lbl[80];
    snprintf(dec_lbl, sizeof(dec_lbl), "Decrease %s", albl);
    snprintf(inc_lbl, sizeof(inc_lbl), "Increase %s", albl);

    ig_builder_push(ctx, ctrl);
    ig_node_t dec_btn = ig_build_box(ctx, &(const ig_box_t){
                    .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
            .min_w = ig_rem(2.05f), .min_h = ig_rem(2.05f), .no_shrink = true,
            .cursor = spec->disabled ? IG_CURSOR_NOT_ALLOWED : IG_CURSOR_POINTER,
        .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.28f,
        .role       = IG_A11Y_ROLE_BUTTON,
        .a11y_label = dec_lbl,
    });
    ig_a11y_set_states(ctx, dec_btn, IG_A11Y_STATE_FOCUSABLE, !spec->disabled);
    ig_builder_push(ctx, dec_btn);
    ig_build_icon(ctx, IG_ICON_MINUS, &(const ig_icon_spec_t){ .size_rem = 0.85f, .fg_tok = IG_TOK_FG_PRIMARY });
    ig_builder_pop(ctx);

    ig_node_t val_txt = ig_build_text(ctx, "0", &(const ig_text_t){
        .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true,
        .align = IG_TEXT_RIGHT, .overflow = IG_TEXT_ELLIPSIS,
        .non_selectable = true, .fixed_box = true,
    });
    ig_node_set_text_dyn_flag(ctx, val_txt, IG_TEXT_DYN_INPUT_FIXED, true);
    {
        uint32_t vidx = 0u;
        if (ig_node_resolve(ctx, val_txt, &vidx)) {
            ctx->nodes.layout_hot[vidx].flex_grow = 1.0f;
            ig_layout_ext_t *vlx = ig_node_layout_ext_ensure(ctx, vidx);
            if (vlx) vlx->min_w = ig_px(0.0f);
        }
    }

    ig_node_t unit_badge = IG_NODE_NULL;
    if (spec->unit && spec->unit[0]) {
        unit_badge = ig_build_box(ctx, &(const ig_box_t){
                            .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                .pad = ig_pad_xy_rem(0.35f, 0.15f), .no_shrink = true,
                .cursor = spec->disabled ? IG_CURSOR_NOT_ALLOWED : IG_CURSOR_EW_RESIZE,
            .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.25f,
        });
        ig_builder_push(ctx, unit_badge);
        ig_build_text(ctx, spec->unit, &(const ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true,
            .non_selectable = true,
        });
        ig_builder_pop(ctx);
    }

    ig_node_t inc_btn = ig_build_box(ctx, &(const ig_box_t){
                    .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
            .min_w = ig_rem(2.05f), .min_h = ig_rem(2.05f), .no_shrink = true,
            .cursor = spec->disabled ? IG_CURSOR_NOT_ALLOWED : IG_CURSOR_POINTER,
        .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.28f,
        .role       = IG_A11Y_ROLE_BUTTON,
        .a11y_label = inc_lbl,
    });
    ig_a11y_set_states(ctx, inc_btn, IG_A11Y_STATE_FOCUSABLE, !spec->disabled);
    ig_builder_push(ctx, inc_btn);
    ig_build_icon(ctx, IG_ICON_PLUS, &(const ig_icon_spec_t){ .size_rem = 0.85f, .fg_tok = IG_TOK_FG_PRIMARY });
    ig_builder_pop(ctx);

    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    w4_num_rt_t *rt = (w4_num_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_num_rt_t));
    if (rt) {
        rt->alloc      = ctx->alloc;
        rt->spin       = ctrl;
        rt->val_txt    = val_txt;
        rt->val_f32    = spec->value;
        rt->val_i32    = spec->value_i32;
        rt->use_i32    = !ig_sig_is_null(spec->value_i32);
        rt->has_bounds = (spec->max_val > spec->min_val);
        rt->min_v      = spec->min_val;
        rt->max_v      = spec->max_val;
        rt->step       = spec->step > 0.0f ? spec->step : 1.0f;
        rt->disabled   = spec->disabled;
        rt->on_change  = spec->on_change;
        rt->ud         = spec->ud;
        if (rt->use_i32) {
            rt->precision = 0;
        } else if (spec->has_precision || spec->precision > 0) {
            rt->precision = spec->precision < 0 ? 0 : (spec->precision > 6 ? 6 : spec->precision);
        } else {
            float stp = rt->step;
            if (fabsf(stp - floorf(stp + 0.5f)) < 1e-4f) rt->precision = 0;
            else if (stp >= 0.09f) rt->precision = 1;
            else rt->precision = 2;
        }

        ig_on_cleanup(ctx, w4_num_free, rt);
        ig_effect_create(ctx, w4_num_sync, rt);

        ig_node_on(ctx, dec_btn, IG_EV_CLICK,      false, w4_num_dec_click,  rt);
        ig_node_on(ctx, dec_btn, IG_EV_KEY_DOWN,   false, w4_num_dec_key,    rt);
        ig_node_on(ctx, inc_btn, IG_EV_CLICK,      false, w4_num_inc_click,  rt);
        ig_node_on(ctx, inc_btn, IG_EV_KEY_DOWN,   false, w4_num_inc_key,    rt);
        ig_node_on(ctx, ctrl,    IG_EV_CLICK,      false, w4_num_click,      rt);
        ig_node_on(ctx, ctrl,    IG_EV_KEY_DOWN,   false, w4_num_key,        rt);
        ig_node_on(ctx, ctrl,    IG_EV_TEXT_INPUT, false, w4_num_text_input, rt);
        ig_node_on(ctx, ctrl,    IG_EV_BLUR,       false, w4_num_blur,       rt);

        if (!ig_node_is_null(scrub_lbl)) {
            ig_node_on(ctx, scrub_lbl, IG_EV_POINTER_DOWN,   false, w4_num_scrub_down, rt);
            ig_node_on(ctx, scrub_lbl, IG_EV_POINTER_MOVE,   false, w4_num_scrub_move, rt);
            ig_node_on(ctx, scrub_lbl, IG_EV_POINTER_UP,     false, w4_num_scrub_up,   rt);
            ig_node_on(ctx, scrub_lbl, IG_EV_POINTER_CANCEL, false, w4_num_scrub_up,   rt);
        }
        if (!ig_node_is_null(unit_badge)) {
            ig_node_on(ctx, unit_badge, IG_EV_POINTER_DOWN,   false, w4_num_scrub_down, rt);
            ig_node_on(ctx, unit_badge, IG_EV_POINTER_MOVE,   false, w4_num_scrub_move, rt);
            ig_node_on(ctx, unit_badge, IG_EV_POINTER_UP,     false, w4_num_scrub_up,   rt);
            ig_node_on(ctx, unit_badge, IG_EV_POINTER_CANCEL, false, w4_num_scrub_up,   rt);
        }
    }

    ctx->build_last = ctrl;
    return ctrl;
}
