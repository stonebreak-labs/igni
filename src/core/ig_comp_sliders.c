#include "ig_comp_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== 7. Unified Horizontal & Vertical Sliders (IG_SLIDER / IG_SLIDER_V) ==================== */

typedef struct {
    ig_alloc_t          alloc;
    ig_node_t           track;
    ig_node_t           rail;
    ig_node_t           fill;
    ig_node_t           buf_fill;
    ig_node_t           thumb;
    ig_node_t           val_txt;
    ig_sig_t            val_sig;
    ig_sig_t            buf_sig;
    ig_slider_variant_t variant;
    float               min_v;
    float               max_v;
    float               step;
    float               norm;
    float               drag_val;
    float               last_v;
    bool                vertical;
    bool                has_last;
    bool                hovered;
    bool                focused;
    bool                dragging;
    void              (*on_input)(ig_ctx_t *ctx, float value, void *ud);
    void              (*on_commit)(ig_ctx_t *ctx, float value, void *ud);
    void               *ud;
} ig_slider_rt_t;

static void ig_slider_free(void *ud) {
    ig_slider_rt_t *s = (ig_slider_rt_t *)ud;
    if (!s) return;
    ig_alloc_t a = s->alloc;
    ig_mem_free(&a, s);
}

static float ig_slider_thumb_rem(ig_slider_variant_t variant) {
    return (variant == IG_SLIDER_SLIM) ? 0.72f : 0.96f;
}

static void ig_slider_fmt_val(float v, float min_v, float max_v, float step,
                              bool vertical, char *out, size_t cap) {
    if (!out || cap == 0u) return;
    if (fabsf(min_v) < 1e-4f && fabsf(max_v - 1.0f) < 1e-4f) {
        int pct = (int)floorf(v * 100.0f + 0.5f);
        snprintf(out, cap, "%d%%", pct);
    } else if (vertical || step >= 0.99f || (max_v - min_v) >= 6.0f) {
        int iv = (int)floorf(v + (v >= 0.0f ? 0.5f : -0.5f));
        snprintf(out, cap, "%d", iv);
    } else if (step >= 0.09f) {
        snprintf(out, cap, "%.1f", (double)v);
    } else {
        snprintf(out, cap, "%.2f", (double)v);
    }
}

static ig_rgba_t ig_slider_slim_rail_color(const ig_tokens_t *tok) {
    if (!tok) return ig_rgba(1.0f, 1.0f, 1.0f, 0.15f);
    float a = tok->high_contrast ? 0.28f : (tok->is_dark ? 0.15f : 0.16f);
    return ig_rgba_a(tok->fg_primary, a);
}

static void ig_slider_sync_thumb(ig_ctx_t *ctx, ig_slider_rt_t *s) {
    uint32_t tidx = 0u;
    if (!ctx || !s || !ig_node_resolve(ctx, s->thumb, &tidx)) return;
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!tok) return;

    bool slim = (s->variant == IG_SLIDER_SLIM);
    if (slim && ig_node_is_alive(ctx, s->rail)) {
        ig_node_set_bg_color(ctx, s->rail, ig_slider_slim_rail_color(tok));
    }
    float thumb_d = ig_slider_thumb_rem(s->variant);
    ig_style_t st = *ig_node_get_style(ctx, s->thumb);
    st.bg_kind         = IG_BG_SOLID;
    st.bg_tok          = (s->dragging || s->hovered || s->focused) ? IG_TOK_ACCENT_FG : IG_TOK_ACCENT;
    st.border_tok      = IG_TOK_NONE;
    st.radius          = ig_radii_all(0.5f * thumb_d * tok->rem_px);
    st.use_paint_slide = true;
    st.paint_slide_x   = s->vertical ? 0.0f : s->norm;
    st.paint_slide_y   = s->vertical ? s->norm : 0.0f;
    st.inner_rim       = slim ? 0.18f : 0.24f;
    st.tactile_sheen   = true;
    if (s->dragging) {
        float sc = slim ? 1.28f : 1.14f;
        st.border_color  = tok->is_dark ? ig_rgba_a(tok->fg_primary, 0.70f)
                                        : ig_rgba_a(tok->surface_card, 0.90f);
        st.border_w      = slim ? 1.25f : 1.5f;
        st.elev          = IG_ELEV_2;
        st.transform     = ig_affine_identity();
        st.transform.sx  = sc;
        st.transform.sy  = sc;
        st.has_transform = true;
    } else if (s->hovered || s->focused) {
        float sc = slim ? 1.18f : 1.08f;
        st.border_color  = tok->is_dark ? ig_rgba_a(tok->fg_primary, 0.45f)
                                        : ig_rgba_a(tok->surface_card, 0.85f);
        st.border_w      = 1.0f;
        st.elev          = IG_ELEV_2;
        st.transform     = ig_affine_identity();
        st.transform.sx  = sc;
        st.transform.sy  = sc;
        st.has_transform = true;
    } else {
        st.border_w      = 0.0f;
        st.elev          = IG_ELEV_1;
        st.transform     = ig_affine_identity();
        st.has_transform = false;
    }
    ig_node_set_style(ctx, s->thumb, &st);
}

static void ig_slider_apply_visual(ig_ctx_t *ctx, ig_slider_rt_t *s, float v) {
    s->has_last = true;
    s->last_v   = v;
    float norm  = (s->max_v > s->min_v)
                ? ig_clampf((v - s->min_v) / (s->max_v - s->min_v), 0.0f, 1.0f)
                : 0.0f;
    s->norm = norm;
    uint32_t fidx = 0u;
    if (ig_node_resolve(ctx, s->fill, &fidx)) {
        ig_style_t fst = *ig_node_get_style(ctx, s->fill);
        fst.use_paint_frac    = true;
        fst.paint_from_bottom = s->vertical;
        fst.paint_w_frac      = s->vertical ? 1.0f : norm;
        fst.paint_h_frac      = s->vertical ? norm : 1.0f;
        ig_node_set_style(ctx, s->fill, &fst);
    }
    if (ig_node_is_alive(ctx, s->val_txt)) {
        char buf[32];
        ig_slider_fmt_val(v, s->min_v, s->max_v, s->step, s->vertical, buf, sizeof(buf));
        ig_node_set_text_paint_only(ctx, s->val_txt, buf);
    }
    ig_a11y_set_value_range(ctx, s->track, v, s->min_v, s->max_v);
    ig_slider_sync_thumb(ctx, s);
}

static void ig_slider_sync_fill(ig_ctx_t *ctx, void *ud) {
    ig_slider_rt_t *s = (ig_slider_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    float v = ig_sig_get_f32(ctx, s->val_sig);
    /* Recover cleanly if pointer capture was lost externally */
    if (s->dragging && !ig_node_eq(ig_pointer_captured_node(ctx), s->track)) {
        s->dragging = false;
    }
    /* Yield external programmatic ticks while user holds pointer capture drag */
    if (s->dragging) {
        ig_slider_sync_thumb(ctx, s);
        return;
    }
    if (!s->has_last || fabsf(v - s->last_v) > 1e-6f) {
        ig_slider_apply_visual(ctx, s, v);
    } else {
        ig_slider_sync_thumb(ctx, s);
    }
}

static void ig_slider_sync_buf(ig_ctx_t *ctx, void *ud) {
    ig_slider_rt_t *s = (ig_slider_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    float bv = ig_sig_get_f32(ctx, s->buf_sig);
    float norm = (s->max_v > s->min_v)
               ? ig_clampf((bv - s->min_v) / (s->max_v - s->min_v), 0.0f, 1.0f)
               : 0.0f;
    uint32_t bidx = 0u;
    if (!ig_node_resolve(ctx, s->buf_fill, &bidx)) return;
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    ig_style_t bst = *ig_node_get_style(ctx, s->buf_fill);
    bst.bg_kind           = IG_BG_SOLID;
    bst.bg_tok            = IG_TOK_NONE;
    bst.bg_color          = tok ? ig_rgba_a(tok->fg_secondary, tok->is_dark ? 0.28f : 0.22f)
                                : ig_rgba(0.5f, 0.5f, 0.5f, 0.25f);
    bst.use_paint_frac    = true;
    bst.paint_from_bottom = s->vertical;
    bst.paint_w_frac      = s->vertical ? 1.0f : norm;
    bst.paint_h_frac      = s->vertical ? norm : 1.0f;
    ig_node_set_style(ctx, s->buf_fill, &bst);
}

static void ig_slider_user_set(ig_ctx_t *ctx, ig_slider_rt_t *s, float val, bool commit) {
    float clamped = ig_clampf(val, s->min_v, s->max_v);
    ig_node_t track = s->track;
    void (*on_input)(ig_ctx_t *, float, void *)  = s->on_input;
    void (*on_commit)(ig_ctx_t *, float, void *) = s->on_commit;
    void *cb_ud = s->ud;
    s->drag_val = clamped;
    ig_slider_apply_visual(ctx, s, clamped);
    ig_sig_set_f32(ctx, s->val_sig, clamped);
    if (!ig_node_is_alive(ctx, track)) return;
    if (on_input) {
        on_input(ctx, clamped, cb_ud);
        if (!ig_node_is_alive(ctx, track)) return;
    }
    if (commit && on_commit) {
        on_commit(ctx, clamped, cb_ud);
    }
}

static void ig_slider_apply_ptr(ig_ev_t *ev, ig_slider_rt_t *s) {
    ig_rect_t r = ig_node_rect(ev->ctx, s->track);
    float thumb_r = 0.5f * ig_slider_thumb_rem(s->variant) * ev->ctx->tokens.rem_px;
    float norm = 0.0f;
    if (s->vertical) {
        if (r.h <= 1.0f) return;
        float usable = r.h - 2.0f * thumb_r;
        if (usable > 4.0f) norm = ig_clampf(1.0f - (ev->y - (r.y + thumb_r)) / usable, 0.0f, 1.0f);
        else               norm = ig_clampf(1.0f - (ev->y - r.y) / r.h, 0.0f, 1.0f);
    } else {
        if (r.w <= 1.0f) return;
        float usable = r.w - 2.0f * thumb_r;
        if (usable > 4.0f) norm = ig_clampf((ev->x - (r.x + thumb_r)) / usable, 0.0f, 1.0f);
        else               norm = ig_clampf((ev->x - r.x) / r.w, 0.0f, 1.0f);
    }
    float raw = s->min_v + norm * (s->max_v - s->min_v);
    ig_slider_user_set(ev->ctx, s, raw, false);
}

static void ig_slider_on_enter(ig_ev_t *ev, void *ud) {
    ig_slider_rt_t *s = (ig_slider_rt_t *)ud;
    s->hovered = true;
    ig_slider_sync_thumb(ev->ctx, s);
}

static void ig_slider_on_leave(ig_ev_t *ev, void *ud) {
    ig_slider_rt_t *s = (ig_slider_rt_t *)ud;
    s->hovered = false;
    ig_slider_sync_thumb(ev->ctx, s);
}

static void ig_slider_on_focus(ig_ev_t *ev, void *ud) {
    ig_slider_rt_t *s = (ig_slider_rt_t *)ud;
    s->focused = true;
    ig_slider_sync_thumb(ev->ctx, s);
}

static void ig_slider_on_blur(ig_ev_t *ev, void *ud) {
    ig_slider_rt_t *s = (ig_slider_rt_t *)ud;
    s->focused = false;
    if (s->dragging && !ig_node_eq(ig_pointer_captured_node(ev->ctx), s->track)) {
        s->dragging = false;
    }
    ig_slider_sync_thumb(ev->ctx, s);
}

static void ig_slider_on_down(ig_ev_t *ev, void *ud) {
    if (ev->button != IG_MOUSE_LEFT) return;
    ig_slider_rt_t *s = (ig_slider_rt_t *)ud;
    ig_node_t track = s->track;
    s->dragging = true;
    ig_pointer_capture(ev->ctx, track);
    ig_slider_apply_ptr(ev, s);
    if (ig_node_is_alive(ev->ctx, track)) ig_slider_sync_thumb(ev->ctx, s);
}

static void ig_slider_on_move(ig_ev_t *ev, void *ud) {
    ig_slider_rt_t *s = (ig_slider_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), s->track)) {
        ig_slider_apply_ptr(ev, s);
    } else if (s->dragging) {
        s->dragging = false;
        if (!ig_sig_is_null(s->val_sig)) {
            ig_slider_apply_visual(ev->ctx, s, ig_sig_get_f32(ev->ctx, s->val_sig));
        } else {
            ig_slider_sync_thumb(ev->ctx, s);
        }
    }
}

static void ig_slider_on_up(ig_ev_t *ev, void *ud) {
    bool is_cancel = (ev->type == IG_EV_POINTER_CANCEL);
    if (!is_cancel && ev->button != IG_MOUSE_LEFT) return;
    ig_slider_rt_t *s = (ig_slider_rt_t *)ud;
    ig_node_t track = s->track;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), track)) {
        ig_pointer_release(ev->ctx);
    }
    if (s->dragging) {
        s->dragging = false;
        float commit_val = s->drag_val;
        void (*on_commit)(ig_ctx_t *, float, void *) = is_cancel ? NULL : s->on_commit;
        void *cb_ud = s->ud;
        ig_slider_sync_thumb(ev->ctx, s);
        if (on_commit) on_commit(ev->ctx, commit_val, cb_ud);
        if (is_cancel || !ig_node_is_alive(ev->ctx, track)) return;
        if (!ig_sig_is_null(s->val_sig)) {
            float cur_v = ig_sig_get_f32(ev->ctx, s->val_sig);
            if (!s->has_last || fabsf(cur_v - s->last_v) > 1e-6f) {
                ig_slider_apply_visual(ev->ctx, s, cur_v);
            }
        }
    }
}

static void ig_slider_on_key(ig_ev_t *ev, void *ud) {
    ig_slider_rt_t *s = (ig_slider_rt_t *)ud;
    float cur = ig_sig_get_f32(ev->ctx, s->val_sig);
    float nxt = cur;
    if (ev->key == IG_KEY_LEFT || ev->key == IG_KEY_DOWN)       nxt = cur - s->step;
    else if (ev->key == IG_KEY_RIGHT || ev->key == IG_KEY_UP)   nxt = cur + s->step;
    else if (ev->key == IG_KEY_HOME)                             nxt = s->min_v;
    else if (ev->key == IG_KEY_END)                              nxt = s->max_v;
    else return;
    ig_slider_user_set(ev->ctx, s, nxt, true);
    ev->prevent_default = true;
}

static void ig_slider_set_abs_fill(ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (ig_node_resolve(ctx, node, &idx)) {
        ctx->nodes.layout_hot[idx].pos = (uint8_t)IG_POS_ABSOLUTE;
        ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, idx);
        if (lx) {
            lx->inset_x = ig_px(0.0f);
            lx->inset_y = ig_px(0.0f);
        }
    }
}

static ig_node_t ig_slider_mount_header_(ig_ctx_t *ctx, const ig_slider_t *spec, bool vertical,
                                         bool has_label, bool v_fill_h, ig_len_t root_w,
                                         ig_len_t root_h, ig_node_t *out_val_txt) {
    ig_node_t wrap = IG_NODE_NULL;
    ig_node_t val_txt = IG_NODE_NULL;
    if (vertical) {
        wrap = ig_build_col(ctx, &(ig_col_t){
            .gap = ig_rem(0.30f), .align_x = IG_CENTER, .h = v_fill_h ? root_h : ig_auto(),
        });
        if (ig_node_is_null(wrap)) return wrap;
        ig_builder_push(ctx, wrap);
        val_txt = ig_build_text(ctx, "", &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
            .monospace = true, .fixed_box = true,
        });
        uint32_t vidx = 0u;
        if (ig_node_resolve(ctx, val_txt, &vidx)) {
            ig_layout_ext_t *vlx = ig_node_layout_ext_ensure(ctx, vidx);
            if (vlx) vlx->min_w = ig_rem(3.0f);
        }
    } else {
        wrap = ig_build_col(ctx, &(ig_col_t){ .gap = ig_rem(0.25f), .w = root_w });
        if (ig_node_is_null(wrap)) return wrap;
        ig_builder_push(ctx, wrap);
        ig_node_t hdr = ig_build_row(ctx, &(ig_row_t){
            .align_x = has_label ? IG_SPACE_BETWEEN : IG_END,
            .align_y = IG_CENTER, .gap = ig_rem(0.50f), .w = ig_pct(100.0f),
        });
        ig_builder_push(ctx, hdr);
        if (has_label) {
            ig_node_t lbl = ig_build_text(ctx, spec->label, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
            });
            uint32_t lidx = 0u;
            if (ig_node_resolve(ctx, lbl, &lidx)) {
                ig_lh_set_w(&ctx->nodes.layout_hot[lidx], ig_grow(1.0f));
                ctx->nodes.layout_hot[lidx].flex_grow = 1.0f;
            }
        }
        val_txt = ig_build_text(ctx, "", &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
            .monospace = true, .no_shrink = true, .fixed_box = true,
        });
        uint32_t vidx = 0u;
        if (ig_node_resolve(ctx, val_txt, &vidx)) {
            ig_layout_ext_t *vlx = ig_node_layout_ext_ensure(ctx, vidx);
            if (vlx) vlx->min_w = ig_rem(3.5f);
        }
        ig_builder_pop(ctx);
    }
    if (out_val_txt) *out_val_txt = val_txt;
    return wrap;
}

static ig_node_t ig_build_slider_common(ig_ctx_t *ctx, const ig_slider_t *spec, bool vertical) {
    bool slim       = (spec && spec->variant == IG_SLIDER_SLIM);
    bool has_label  = (spec && spec->label && spec->label[0] != '\0');
    bool has_header = has_label || (spec && spec->show_value);
    bool has_buf    = (spec && !ig_sig_is_null(spec->buffered_sig));
    const char *a11y = (spec && spec->a11y_label && spec->a11y_label[0] != '\0')
                     ? spec->a11y_label
                     : (has_label ? spec->label : (vertical ? "Vertical slider" : "Slider"));

    float track_hit_rem = slim ? 2.0f : 2.15f;
    float rail_th_rem   = slim ? 0.25f : 0.38f;
    float rail_rad_rem  = slim ? 0.125f : 0.25f;
    float thumb_d_rem   = ig_slider_thumb_rem(slim ? IG_SLIDER_SLIM : IG_SLIDER_DEFAULT);

    ig_len_t root_w = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO)
                    ? spec->w
                    : (vertical ? ig_rem(track_hit_rem) : ig_pct(100.0f));
    ig_len_t root_h = (spec && ig_len_unit(spec->h) != IG_LEN_AUTO)
                    ? spec->h
                    : (vertical ? ig_rem(8.0f) : ig_rem(track_hit_rem));

    bool v_fill_h = (vertical && has_header &&
                     (ig_len_unit(root_h) == IG_LEN_GROW || ig_len_unit(root_h) == IG_LEN_PCT));
    ig_node_t wrap    = IG_NODE_NULL;
    ig_node_t val_txt = IG_NODE_NULL;
    if (has_header) {
        wrap = ig_slider_mount_header_(ctx, spec, vertical, has_label, v_fill_h, root_w, root_h, &val_txt);
        if (ig_node_is_null(wrap)) return wrap;
    }

    /* Full >= 24px WCAG 2.5.8 hit target with transparent background */
    ig_len_t min_target_px = ig_px(24.0f); /* ig-lint-ok: WCAG 2.5.8 24px minimum target */
    ig_node_t track = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir     = vertical ? IG_DIR_COL : IG_DIR_ROW,
            .w       = (!vertical && has_header) ? ig_pct(100.0f) : root_w,
            .h       = v_fill_h ? ig_grow(1.0f) : root_h,
            .min_w   = vertical ? min_target_px : min_target_px,
            .min_h   = vertical ? ig_rem(4.0f) : min_target_px,
            .align_x = vertical ? IG_CENTER : IG_START,
            .align_y = IG_CENTER,
        },
        .style      = { .bg_tok = IG_TOK_NONE, .radius_rem = 0.50f },
        .role       = IG_A11Y_ROLE_SLIDER,
        .a11y_label = a11y,
    });
    if (ig_node_is_null(track)) {
        if (has_header) ig_builder_pop(ctx);
        return track;
    }
    {
        uint32_t tidx = 0u;
        if (ig_node_resolve(ctx, track, &tidx)) {
            ctx->nodes.style_hot[tidx].cursor = (uint8_t)IG_CURSOR_POINTER;
        }
    }
    ig_a11y_set_states(ctx, track, IG_A11Y_STATE_FOCUSABLE, true);

    ig_builder_push(ctx, track);
    /* 1. Centered rail with absolute buffered + active fill bars (0 layout passes!) */
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    ig_node_t rail = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir           = vertical ? IG_DIR_COL : IG_DIR_ROW,
            .w             = vertical ? ig_rem(rail_th_rem) : ig_pct(100.0f),
            .h             = vertical ? ig_pct(100.0f) : ig_rem(rail_th_rem),
            .align_y       = vertical ? IG_END : IG_CENTER,
            .clip_overflow = true,
        },
        .style = {
            .bg_tok     = slim ? IG_TOK_NONE : IG_TOK_SURFACE_ELEVATED,
            .bg_color   = slim ? ig_slider_slim_rail_color(tok) : ig_rgba(0.0f, 0.0f, 0.0f, 0.0f),
            .border_tok = slim ? IG_TOK_NONE : IG_TOK_BORDER_SUBTLE,
            .border_w   = slim ? 0.0f : 1.0f,
            .radius_rem = rail_rad_rem,
        },
    });
    ig_node_set_pointer_events(ctx, rail, IG_PE_NONE);

    ig_builder_push(ctx, rail);
    ig_node_t buf_fill = IG_NODE_NULL;
    if (has_buf) {
        buf_fill = ig_build_box(ctx, &(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_NONE, .radius_rem = rail_rad_rem, .z_index = 0 },
        });
        ig_slider_set_abs_fill(ctx, buf_fill);
        ig_node_set_pointer_events(ctx, buf_fill, IG_PE_NONE);
    }
    ig_node_t fill = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_pct(100.0f), .h = ig_pct(100.0f) },
        .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = rail_rad_rem, .z_index = 1 },
    });
    ig_slider_set_abs_fill(ctx, fill);
    ig_node_set_pointer_events(ctx, fill, IG_PE_NONE);
    ig_builder_pop(ctx);

    /* 2. Out-of-flow lane with centered circular thumb driven paint-only via paint_slide */
    ig_node_t lane = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir     = vertical ? IG_DIR_COL : IG_DIR_ROW,
            .w       = ig_pct(100.0f),
            .h       = ig_pct(100.0f),
            .align_x = vertical ? IG_CENTER : IG_START,
            .align_y = vertical ? IG_END : IG_CENTER,
        },
        .style = { .z_index = 2 },
    });
    ig_slider_set_abs_fill(ctx, lane);
    ig_node_set_pointer_events(ctx, lane, IG_PE_NONE);

    ig_builder_push(ctx, lane);
    ig_node_t thumb = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_rem(thumb_d_rem), .h = ig_rem(thumb_d_rem), .no_shrink = true },
        .style  = {
            .bg_tok = IG_TOK_ACCENT, .border_tok = IG_TOK_NONE, .border_w = 0.0f,
            .radius_rem = thumb_d_rem * 0.5f, .elev = IG_ELEV_1,
            .inner_rim = slim ? 0.18f : 0.24f, .tactile_sheen = true,
        },
    });
    ig_node_set_pointer_events(ctx, thumb, IG_PE_NONE);
    ig_builder_pop(ctx);

    ig_builder_pop(ctx); /* track */
    if (has_header) {
        if (vertical && has_label) {
            ig_build_text(ctx, spec->label, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
            });
        }
        ig_builder_pop(ctx); /* wrap */
    }

    ig_sig_t val_sig = spec ? spec->value : IG_SIG_NULL;
    if (ig_sig_is_null(val_sig) && spec && (spec->on_input || spec->on_commit)) {
        val_sig = ig_sig_f32(ctx, spec->min_val);
    }
    if (!ig_sig_is_null(val_sig)) {
        ig_slider_rt_t *rt = (ig_slider_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_slider_rt_t));
        if (rt) {
            rt->alloc     = ctx->alloc;
            rt->track     = track;
            rt->rail      = rail;
            rt->fill      = fill;
            rt->buf_fill  = buf_fill;
            rt->thumb     = thumb;
            rt->val_txt   = val_txt;
            rt->val_sig   = val_sig;
            rt->buf_sig   = has_buf ? spec->buffered_sig : IG_SIG_NULL;
            rt->variant   = slim ? IG_SLIDER_SLIM : IG_SLIDER_DEFAULT;
            rt->vertical  = vertical;
            rt->min_v     = spec ? spec->min_val : 0.0f;
            rt->max_v     = (spec && spec->max_val > spec->min_val) ? spec->max_val : (rt->min_v + 1.0f);
            rt->step      = (spec && spec->step > 0.0f) ? spec->step : (rt->max_v - rt->min_v) * 0.05f;
            rt->on_input  = spec ? spec->on_input : NULL;
            rt->on_commit = spec ? spec->on_commit : NULL;
            rt->ud        = spec ? spec->ud : NULL;
            ig_on_cleanup(ctx, ig_slider_free, rt);
            ig_effect_create(ctx, ig_slider_sync_fill, rt);
            if (has_buf) ig_effect_create(ctx, ig_slider_sync_buf, rt);
            ig_node_on(ctx, track, IG_EV_POINTER_ENTER, false, ig_slider_on_enter, rt);
            ig_node_on(ctx, track, IG_EV_POINTER_LEAVE, false, ig_slider_on_leave, rt);
            ig_node_on(ctx, track, IG_EV_FOCUS,         false, ig_slider_on_focus, rt);
            ig_node_on(ctx, track, IG_EV_BLUR,          false, ig_slider_on_blur,  rt);
            ig_node_on(ctx, track, IG_EV_POINTER_DOWN,  false, ig_slider_on_down,  rt);
            ig_node_on(ctx, track, IG_EV_POINTER_MOVE,   false, ig_slider_on_move,   rt);
            ig_node_on(ctx, track, IG_EV_POINTER_UP,     false, ig_slider_on_up,   rt);
            ig_node_on(ctx, track, IG_EV_POINTER_CANCEL, false, ig_slider_on_up,   rt);
            ig_node_on(ctx, track, IG_EV_KEY_DOWN,       false, ig_slider_on_key,    rt);
        }
    }

    ctx->build_last = track;
    return track;
}

ig_node_t ig_build_slider(ig_ctx_t *ctx, const ig_slider_t *spec) {
    return ig_build_slider_common(ctx, spec, false);
}

ig_node_t ig_build_slider_v(ig_ctx_t *ctx, const ig_slider_v_t *spec) {
    return ig_build_slider_common(ctx, spec, true);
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
        st.bg_tok            = ig_comp_tone_fill_tok(rt->tone);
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
        .w   = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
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
    float      size_rem;
    float      stroke_px;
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
    ig_tokens_t ltok;
    const ig_tokens_t *tok = ig_node_tokens(ctx, rt->vec_node, &ltok);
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
    ig_color_tok_t stok = ig_comp_tone_fill_tok(rt->tone);
    ig_rgba_t col = ig_tok_color(tok, stok);
    ig_node_set_vector(ctx, rt->vec_node, p.cmds, p.count, ig_rgba(0, 0, 0, 0), col, rt->stroke_px);
    {
        uint32_t vidx = 0u;
        if (ig_node_resolve(ctx, rt->vec_node, &vidx)) {
            ig_node_content_t *vcn = ig_node_content_mut_if(ctx, vidx);
            if (vcn) vcn->vec_stroke_tok = (uint8_t)stok;
        }
    }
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


/* ==================== 18. Live Vector Sparkline / Area Chart ==================== */

typedef struct {
    ig_alloc_t   alloc;
    ig_node_t    vec_node;
    const float *samples;
    uint32_t     count;
    ig_sig_t     ver_sig;
    ig_tone_t    tone;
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

    ig_tokens_t ltok;
    const ig_tokens_t *tok = ig_node_tokens(ctx, rt->vec_node, &ltok);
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
    ig_rgba_t col  = ig_comp_tone_color_resolved(tok, rt->tone);
    ig_rgba_t fill = rt->area_fill ? ig_rgba_a(col, tok->is_dark ? 0.22f : 0.16f) : ig_rgba(0, 0, 0, 0);
    ig_node_set_vector(ctx, rt->vec_node, p.cmds, p.count, fill, col, 2.0f);
    ig_node_set_vector_viewbox(ctx, rt->vec_node, vb_w, vb_h);
    ig_node_set_vector_stroke_mode(ctx, rt->vec_node, IG_STROKE_RAW_PX);
    ig_path_free(&p);
}

ig_node_t ig_build_sparkline(ig_ctx_t *ctx, const ig_sparkline_t *spec) {
    ig_node_t box = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .w = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
            .h = (spec && ig_len_unit(spec->h) != IG_LEN_AUTO) ? spec->h : ig_rem(4.0f),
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
        rt->alloc       = ctx->alloc;
        rt->vec_node    = vn;
        rt->samples     = spec->samples;
        rt->count       = spec->count;
        rt->ver_sig     = spec->version_sig;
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
