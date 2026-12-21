#include "iui_internal.h"

#include <string.h>

/* ==================== Builder Parent Stack ==================== */

void iui_builder_push(iui_ctx_t *ctx, iui_node_t node) {
    if (!ctx) return;
    if (ctx->build_stack_len >= ctx->build_stack_cap) {
        uint32_t ncap = ctx->build_stack_cap ? ctx->build_stack_cap * 2u : 32u;
        iui_node_t *ns = (iui_node_t *)iui_mem_realloc(&ctx->alloc, ctx->build_stack,
                                                       (size_t)ncap * sizeof(iui_node_t));
        if (!ns) return;
        ctx->build_stack     = ns;
        ctx->build_stack_cap = ncap;
    }
    ctx->build_stack[ctx->build_stack_len++] = node;
    ctx->build_last = node;
}

void iui_builder_pop(iui_ctx_t *ctx) {
    if (!ctx || ctx->build_stack_len == 0u) return;
    ctx->build_stack_len--;
}

void iui_builder_mount_begin(iui_ctx_t *ctx, iui_node_t root) {
    iui_builder_push(ctx, root);
}

void iui_builder_mount_end(iui_ctx_t *ctx) {
    iui_builder_pop(ctx);
}

iui_node_t iui_builder_parent(const iui_ctx_t *ctx) {
    if (!ctx || ctx->build_stack_len == 0u) return IUI_NODE_NULL;
    return ctx->build_stack[ctx->build_stack_len - 1u];
}

iui_node_t iui_builder_last(const iui_ctx_t *ctx) {
    return ctx ? ctx->build_last : IUI_NODE_NULL;
}

static iui_node_t iui_attach_new(iui_ctx_t *ctx, iui_node_kind_t kind) {
    iui_node_t node = iui_node_create(ctx, kind);
    iui_node_t par  = iui_builder_parent(ctx);
    if (!iui_node_is_null(par)) iui_node_append(ctx, par, node);
    ctx->build_last = node;
    return node;
}

/* ==================== Containers ==================== */

iui_node_t iui_build_box(iui_ctx_t *ctx, const iui_box_t *spec) {
    iui_node_t node = iui_attach_new(ctx, IUI_NODE_BOX);
    if (!spec || iui_node_is_null(node)) return node;

    iui_layout_in_t li = iui_layout_in_default();
    li.dir   = spec->layout.dir ? spec->layout.dir : IUI_DIR_COL;
    li.wrap  = spec->layout.wrap;
    li.pad   = spec->layout.pad;
    li.margin = spec->layout.margin;
    li.gap_x = spec->layout.gap;
    li.gap_y = spec->layout.gap;
    if (li.dir == IUI_DIR_ROW || li.dir == IUI_DIR_ROW_REV) {
        if (spec->layout.align_x) li.justify     = spec->layout.align_x;
        if (spec->layout.align_y) li.align_items = spec->layout.align_y;
    } else {
        if (spec->layout.align_y) li.justify     = spec->layout.align_y;
        if (spec->layout.align_x) li.align_items = spec->layout.align_x;
    }
    if (spec->layout.fill) {
        li.width     = iui_grow(1.0f);
        li.height    = iui_grow(1.0f);
        li.flex_grow = 1.0f;
    }
    if (spec->layout.w.unit != IUI_LEN_AUTO) li.width  = spec->layout.w;
    if (spec->layout.h.unit != IUI_LEN_AUTO) li.height = spec->layout.h;
    li.min_w = spec->layout.min_w;
    li.max_w = spec->layout.max_w;
    li.min_h = spec->layout.min_h;
    li.max_h = spec->layout.max_h;
    iui_node_set_layout(ctx, node, &li);

    iui_style_t st = iui_style_default();
    if (spec->style.bg_tok != IUI_TOK_NONE) {
        st.bg_kind = IUI_BG_SOLID;
        st.bg_tok  = spec->style.bg_tok;
    } else if (spec->style.bg_color.a > 0.0f) {
        st.bg_kind  = IUI_BG_SOLID;
        st.bg_color = spec->style.bg_color;
    }
    st.border_tok       = spec->style.border_tok;
    st.border_w         = spec->style.border_w;
    if (spec->style.radius_rem > 0.0f) {
        st.radius = iui_radii_all(spec->style.radius_rem * ctx->tokens.rem_px);
    }
    st.elev             = spec->style.elev;
    st.backdrop_blur_px = spec->style.backdrop_blur;
    if (spec->style.opacity > 0.0f) st.opacity = spec->style.opacity;
    st.z_index          = spec->style.z_index;
    iui_node_set_style(ctx, node, &st);

    if (spec->role != IUI_A11Y_ROLE_NONE) iui_a11y_set_role(ctx, node, spec->role);
    if (spec->a11y_label)                 iui_a11y_set_label(ctx, node, spec->a11y_label);
    if (spec->user_id)                    iui_node_set_user_id(ctx, node, spec->user_id);
    return node;
}

iui_node_t iui_build_row(iui_ctx_t *ctx, const iui_row_t *spec) {
    iui_node_t node = iui_attach_new(ctx, IUI_NODE_BOX);
    iui_layout_in_t li = iui_layout_in_default();
    li.dir         = IUI_DIR_ROW;
    li.align_items = IUI_CENTER;
    if (spec) {
        li.gap_x = spec->gap;
        li.gap_y = spec->gap;
        li.pad   = spec->pad;
        li.wrap  = spec->wrap;
        if (spec->align_x) li.justify     = spec->align_x;
        if (spec->align_y) li.align_items = spec->align_y;
        if (spec->fill) { li.width = iui_grow(1.0f); li.flex_grow = 1.0f; }
        if (spec->w.unit != IUI_LEN_AUTO) li.width  = spec->w;
        if (spec->h.unit != IUI_LEN_AUTO) li.height = spec->h;
    }
    iui_node_set_layout(ctx, node, &li);
    return node;
}

iui_node_t iui_build_col(iui_ctx_t *ctx, const iui_col_t *spec) {
    iui_node_t node = iui_attach_new(ctx, IUI_NODE_BOX);
    iui_layout_in_t li = iui_layout_in_default();
    li.dir = IUI_DIR_COL;
    if (spec) {
        li.gap_x = spec->gap;
        li.gap_y = spec->gap;
        li.pad   = spec->pad;
        if (spec->align_y) li.justify     = spec->align_y;
        if (spec->align_x) li.align_items = spec->align_x;
        if (spec->fill) { li.width = iui_grow(1.0f); li.height = iui_grow(1.0f); li.flex_grow = 1.0f; }
        if (spec->w.unit != IUI_LEN_AUTO) li.width  = spec->w;
        if (spec->h.unit != IUI_LEN_AUTO) li.height = spec->h;
    }
    iui_node_set_layout(ctx, node, &li);
    return node;
}

iui_node_t iui_build_grid(iui_ctx_t *ctx, const iui_grid_t *spec) {
    iui_node_t node = iui_attach_new(ctx, IUI_NODE_BOX);
    iui_layout_in_t li = iui_layout_in_default();
    li.display = IUI_DISPLAY_GRID;
    if (spec) {
        li.pad = spec->pad;
        li.gap_x = (spec->gap_x.unit != IUI_LEN_AUTO) ? spec->gap_x : spec->gap;
        li.gap_y = (spec->gap_y.unit != IUI_LEN_AUTO) ? spec->gap_y : spec->gap;
        if (spec->fill) { li.width = iui_grow(1.0f); li.height = iui_grow(1.0f); li.flex_grow = 1.0f; }
        if (spec->cols) {
            iui_grid_parse_tracks(spec->cols, li.grid_cols, &li.grid_col_count,
                                  &li.grid_auto_fit, &li.grid_auto_fit_track);
        }
        if (spec->rows) {
            bool dummy = false;
            iui_grid_track_t dtr;
            iui_grid_parse_tracks(spec->rows, li.grid_rows, &li.grid_row_count, &dummy, &dtr);
        }
    }
    iui_node_set_layout(ctx, node, &li);
    return node;
}

iui_node_t iui_build_scroll(iui_ctx_t *ctx, const iui_scroll_t *spec) {
    iui_node_t node = iui_attach_new(ctx, IUI_NODE_BOX);
    iui_layout_in_t li = iui_layout_in_default();
    li.scroll_y      = spec ? (spec->scroll_y || !spec->scroll_x) : true;
    li.scroll_x      = spec ? spec->scroll_x : false;
    li.clip_overflow = true;
    /* Dedicated right scrollbar gutter (SKILL.md Responsive Law) */
    li.pad = spec ? spec->pad : iui_pad_trbl_rem(0.0f, 0.85f, 0.0f, 0.0f);
    if (spec && spec->fill) { li.width = iui_grow(1.0f); li.height = iui_grow(1.0f); li.flex_grow = 1.0f; }
    if (spec && spec->w.unit != IUI_LEN_AUTO) li.width  = spec->w;
    if (spec && spec->h.unit != IUI_LEN_AUTO) li.height = spec->h;
    iui_node_set_layout(ctx, node, &li);
    return node;
}

iui_node_t iui_build_card(iui_ctx_t *ctx, const iui_card_t *spec) {
    iui_node_t node = iui_attach_new(ctx, IUI_NODE_BOX);
    iui_layout_in_t li = iui_layout_in_default();
    li.dir   = IUI_DIR_COL;
    li.pad   = iui_pad_rem(1.25f);
    li.gap_y = (spec && spec->gap.unit != IUI_LEN_AUTO) ? spec->gap : iui_rem(0.75f);
    li.width = iui_pct(100.0f);
    if (spec && spec->max_w.unit != IUI_LEN_AUTO) li.max_w = spec->max_w;
    iui_node_set_layout(ctx, node, &li);

    iui_style_t st = iui_style_default();
    st.bg_kind          = IUI_BG_SOLID;
    st.bg_tok           = (spec && spec->tone == IUI_TONE_ACCENT)
                        ? IUI_TOK_SURFACE_TINTED : IUI_TOK_SURFACE_CARD;
    st.border_w         = 1.0f;
    st.border_tok       = IUI_TOK_BORDER_SUBTLE;
    st.radius           = iui_radii_all(ctx->tokens.rad_lg);
    st.elev             = spec ? spec->elev : IUI_ELEV_1;
    st.backdrop_blur_px = spec ? spec->backdrop_blur : 0.0f;
    iui_node_set_style(ctx, node, &st);
    iui_a11y_set_role(ctx, node, IUI_A11Y_ROLE_REGION);
    if (spec && spec->title) iui_a11y_set_label(ctx, node, spec->title);

    /* Optional card header (wraps cleanly at narrow 310px / 20px-font viewports) */
    if (spec && (spec->title || spec->badge)) {
        iui_builder_push(ctx, node);
        iui_node_t hdr = iui_build_row(ctx, &(iui_row_t){
            .gap = iui_rem(0.5f), .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
            .wrap = true, .w = iui_pct(100.0f)
        });
        iui_builder_push(ctx, hdr);
        if (spec->title) {
            iui_node_t t = iui_build_text(ctx, spec->title, &(iui_text_t){
                .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true
            });
            iui_a11y_set_role(ctx, t, IUI_A11Y_ROLE_HEADING);
            iui_a11y_set_heading_level(ctx, t, 3u);
        }
        if (spec->badge) {
            iui_node_t b = iui_build_box(ctx, &(iui_box_t){
                .layout = { .pad = iui_pad_xy_rem(0.5f, 0.2f), .align_x = IUI_CENTER, .align_y = IUI_CENTER },
                .style  = { .bg_tok = IUI_TOK_SURFACE_TINTED, .border_tok = IUI_TOK_BORDER_STRONG,
                            .border_w = 1.0f, .radius_rem = 0.5f }
            });
            iui_builder_push(ctx, b);
            iui_build_text(ctx, spec->badge, &(iui_text_t){
                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG
            });
            iui_builder_pop(ctx);
        }
        iui_builder_pop(ctx);
        if (spec->subtitle) {
            iui_build_text(ctx, spec->subtitle, &(iui_text_t){
                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true
            });
        }
        iui_builder_pop(ctx);
    }

    ctx->build_last = node;
    return node;
}

/* ==================== Leaves & Interactive Primitives ==================== */

iui_node_t iui_build_text(iui_ctx_t *ctx, const char *str, const iui_text_t *spec) {
    iui_node_t node = iui_attach_new(ctx, IUI_NODE_TEXT);
    if (iui_node_is_null(node)) return node;
    iui_type_role_t role   = spec ? spec->role : IUI_TYPE_BODY;
    iui_color_tok_t fg_tok = (spec && (spec->fg_tok != IUI_TOK_NONE || spec->fg_color.a > 0.0f))
                           ? spec->fg_tok : IUI_TOK_FG_PRIMARY;
    iui_rgba_t fg_col      = spec ? spec->fg_color : iui_rgba(0, 0, 0, 0);
    bool wrap              = spec ? spec->wrap : false;
    iui_node_set_text_style(ctx, node, role, fg_tok, fg_col, wrap);
    if (spec && spec->monospace) {
        uint32_t idx = 0u;
        if (iui_node_resolve(ctx, node, &idx)) ctx->nodes.content[idx].monospace = true;
    }
    if (spec && spec->selectable) {
        iui_node_set_text_selectable(ctx, node, true);
    }
    iui_node_set_text(ctx, node, str ? str : "");
    return node;
}

iui_node_t iui_build_text_bind(iui_ctx_t *ctx, iui_sig_t str_sig, const iui_text_t *spec) {
    iui_node_t node = iui_build_text(ctx, "", spec);
    if (!iui_node_is_null(node) && !iui_sig_is_null(str_sig)) {
        iui_bind_text(ctx, node, str_sig);
    }
    return node;
}

iui_node_t iui_build_button(iui_ctx_t *ctx, const iui_btn_t *spec) {
    iui_node_t node = iui_attach_new(ctx, IUI_NODE_BOX);
    if (iui_node_is_null(node)) return node;

    iui_btn_variant_t var = spec ? spec->variant : IUI_BTN_SURFACE;
    iui_layout_in_t li = iui_layout_in_default();
    li.dir         = IUI_DIR_ROW;
    li.justify     = IUI_CENTER;
    li.align_items = IUI_CENTER;
    li.gap_x       = iui_rem(0.45f);
    li.pad         = iui_pad_xy_rem(0.90f, 0.45f);
    li.min_w       = iui_rem(2.35f);
    li.min_h       = iui_rem(2.35f); /* WCAG 2.5.8 >= 24px target size */
    iui_node_set_layout(ctx, node, &li);

    iui_style_t st = iui_style_default();
    st.radius   = iui_radii_all(ctx->tokens.rad_md);
    st.cursor   = (spec && spec->disabled) ? IUI_CURSOR_NOT_ALLOWED : IUI_CURSOR_POINTER;
    st.opacity  = (spec && spec->disabled) ? 0.55f : 1.0f;

    iui_color_tok_t fg_tok = IUI_TOK_FG_PRIMARY;
    if (var == IUI_BTN_SOLID) {
        st.bg_kind = IUI_BG_SOLID;
        st.bg_tok  = IUI_TOK_ACCENT;
        fg_tok     = IUI_TOK_ACCENT_ON;
    } else if (var == IUI_BTN_TINTED) {
        st.bg_kind    = IUI_BG_SOLID;
        st.bg_tok     = IUI_TOK_SURFACE_TINTED;
        st.border_w   = 1.0f;
        st.border_tok = IUI_TOK_BORDER_STRONG;
        fg_tok        = IUI_TOK_FG_PRIMARY;
    } else if (var == IUI_BTN_DANGER) {
        st.bg_kind = IUI_BG_SOLID;
        st.bg_tok  = IUI_TOK_DANGER_BG;
        fg_tok     = IUI_TOK_DANGER_ON;
    } else if (var == IUI_BTN_SURFACE) {
        st.bg_kind    = IUI_BG_SOLID;
        st.bg_tok     = IUI_TOK_SURFACE_ELEVATED;
        st.border_w   = 1.0f;
        st.border_tok = IUI_TOK_BORDER_SUBTLE;
    } else if (var == IUI_BTN_OUTLINE) {
        st.bg_kind    = IUI_BG_NONE;
        st.border_w   = 1.0f;
        st.border_tok = IUI_TOK_BORDER_STRONG;
        fg_tok        = IUI_TOK_ACCENT_FG;
    } else {
        st.bg_kind = IUI_BG_NONE;
    }
    iui_node_set_style(ctx, node, &st);

    iui_a11y_set_role(ctx, node, IUI_A11Y_ROLE_BUTTON);
    iui_a11y_set_states(ctx, node, IUI_A11Y_STATE_FOCUSABLE, true);
    if (spec && spec->disabled) iui_a11y_set_states(ctx, node, IUI_A11Y_STATE_DISABLED, true);
    if (spec && spec->a11y_label) iui_a11y_set_label(ctx, node, spec->a11y_label);
    else if (spec && spec->label) iui_a11y_set_label(ctx, node, spec->label);

    iui_builder_push(ctx, node);
    if (spec && spec->icon != IUI_ICON_NONE) {
        iui_build_icon(ctx, spec->icon, &(iui_icon_spec_t){ .size_rem = 1.05f, .fg_tok = fg_tok });
    }
    if (spec && spec->label && spec->label[0]) {
        iui_build_text(ctx, spec->label, &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = fg_tok, .wrap = true });
    }
    iui_builder_pop(ctx);

    if (spec && spec->on_click && !spec->disabled) {
        iui_node_on(ctx, node, IUI_EV_CLICK, false, spec->on_click, spec->ud);
    }
    ctx->build_last = node;
    return node;
}

typedef struct {
    iui_alloc_t alloc;
    iui_node_t  track;
    iui_node_t  fill;
    iui_sig_t   val_sig;
    float       min_v;
    float       max_v;
    float       step;
} iui_slider_rt_t;

static void iui_slider_free(void *ud) {
    iui_slider_rt_t *s = (iui_slider_rt_t *)ud;
    if (!s) return;
    iui_alloc_t a = s->alloc;
    iui_mem_free(&a, s);
}

static void iui_slider_sync_fill(iui_ctx_t *ctx, void *ud) {
    iui_slider_rt_t *s = (iui_slider_rt_t *)ud;
    float v = iui_sig_get_f32(ctx, s->val_sig);
    float norm = (s->max_v > s->min_v) ? iui_clampf((v - s->min_v) / (s->max_v - s->min_v), 0.0f, 1.0f) : 0.0f;
    uint32_t fidx = 0u;
    if (iui_node_resolve(ctx, s->fill, &fidx)) {
        ctx->nodes.layout_in[fidx].width = iui_pct(norm * 100.0f);
        iui_node_mark_dirty(ctx, s->fill, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
    }
    iui_a11y_set_value_range(ctx, s->track, v, s->min_v, s->max_v);
}

static void iui_slider_apply_x(iui_ev_t *ev, iui_slider_rt_t *s) {
    iui_rect_t r = iui_node_rect(ev->ctx, s->track);
    if (r.w <= 1.0f) return;
    float norm = iui_clampf((ev->x - r.x) / r.w, 0.0f, 1.0f);
    iui_sig_set_f32(ev->ctx, s->val_sig, s->min_v + norm * (s->max_v - s->min_v));
}

static void iui_slider_on_down(iui_ev_t *ev, void *ud) {
    iui_slider_rt_t *s = (iui_slider_rt_t *)ud;
    iui_pointer_capture(ev->ctx, s->track);
    iui_slider_apply_x(ev, s);
}

static void iui_slider_on_move(iui_ev_t *ev, void *ud) {
    iui_slider_rt_t *s = (iui_slider_rt_t *)ud;
    if (iui_node_eq(iui_pointer_captured_node(ev->ctx), s->track)) {
        iui_slider_apply_x(ev, s);
    }
}

static void iui_slider_on_up(iui_ev_t *ev, void *ud) {
    iui_slider_rt_t *s = (iui_slider_rt_t *)ud;
    if (iui_node_eq(iui_pointer_captured_node(ev->ctx), s->track)) {
        iui_pointer_release(ev->ctx);
    }
}

static void iui_slider_on_key(iui_ev_t *ev, void *ud) {
    iui_slider_rt_t *s = (iui_slider_rt_t *)ud;
    float cur = iui_sig_get_f32(ev->ctx, s->val_sig);
    float nxt = cur;
    if (ev->key == IUI_KEY_LEFT || ev->key == IUI_KEY_DOWN)       nxt = cur - s->step;
    else if (ev->key == IUI_KEY_RIGHT || ev->key == IUI_KEY_UP)   nxt = cur + s->step;
    else if (ev->key == IUI_KEY_HOME)                             nxt = s->min_v;
    else if (ev->key == IUI_KEY_END)                              nxt = s->max_v;
    else return;
    iui_sig_set_f32(ev->ctx, s->val_sig, iui_clampf(nxt, s->min_v, s->max_v));
    ev->prevent_default = true;
}

iui_node_t iui_build_slider(iui_ctx_t *ctx, const iui_slider_t *spec) {
    iui_node_t wrap = iui_build_col(ctx, &(iui_col_t){ .gap = iui_rem(0.35f), .w = iui_pct(100.0f) });
    if (iui_node_is_null(wrap)) return wrap;

    iui_builder_push(ctx, wrap);
    if (spec && spec->label) {
        iui_build_text(ctx, spec->label, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY });
    }
    iui_node_t track = iui_build_box(ctx, &(iui_box_t){
        .layout = { .w = iui_pct(100.0f), .h = iui_rem(2.15f), .min_h = iui_rem(2.15f), .align_y = IUI_CENTER },
        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.5f },
        .role       = IUI_A11Y_ROLE_SLIDER,
        .a11y_label = (spec && spec->label) ? spec->label : "Slider"
    });
    {
        uint32_t tidx = 0u;
        if (iui_node_resolve(ctx, track, &tidx)) ctx->nodes.style[tidx].cursor = IUI_CURSOR_POINTER;
    }
    iui_a11y_set_states(ctx, track, IUI_A11Y_STATE_FOCUSABLE, true);

    iui_builder_push(ctx, track);
    iui_node_t fill = iui_build_box(ctx, &(iui_box_t){
        .layout = { .w = iui_pct(50.0f), .h = iui_pct(100.0f) },
        .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.45f }
    });
    iui_node_set_pointer_events(ctx, fill, IUI_PE_NONE);
    iui_builder_pop(ctx);
    iui_builder_pop(ctx);

    if (spec && !iui_sig_is_null(spec->value)) {
        iui_slider_rt_t *rt = (iui_slider_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_slider_rt_t));
        if (rt) {
            rt->alloc   = ctx->alloc;
            rt->track   = track;
            rt->fill    = fill;
            rt->val_sig = spec->value;
            rt->min_v   = spec->min_val;
            rt->max_v   = (spec->max_val > spec->min_val) ? spec->max_val : 1.0f;
            rt->step    = spec->step > 0.0f ? spec->step : (rt->max_v - rt->min_v) * 0.05f;
            iui_on_cleanup(ctx, iui_slider_free, rt);
            iui_effect_create(ctx, iui_slider_sync_fill, rt);
            iui_node_on(ctx, track, IUI_EV_POINTER_DOWN, false, iui_slider_on_down, rt);
            iui_node_on(ctx, track, IUI_EV_POINTER_MOVE, false, iui_slider_on_move, rt);
            iui_node_on(ctx, track, IUI_EV_POINTER_UP,   false, iui_slider_on_up,   rt);
            iui_node_on(ctx, track, IUI_EV_KEY_DOWN,     false, iui_slider_on_key,  rt);
        }
    }

    ctx->build_last = track;
    return track;
}

iui_node_t iui_build_icon(iui_ctx_t *ctx, iui_icon_t icon, const iui_icon_spec_t *spec) {
    iui_node_t node = iui_attach_new(ctx, IUI_NODE_ICON);
    if (iui_node_is_null(node)) return node;
    float sz = (spec && spec->size_rem > 0.0f) ? spec->size_rem : 1.15f;
    iui_color_tok_t tok = (spec && (spec->fg_tok != IUI_TOK_NONE || spec->fg_color.a > 0.0f))
                        ? spec->fg_tok : IUI_TOK_FG_PRIMARY;
    iui_rgba_t col = spec ? spec->fg_color : iui_rgba(0, 0, 0, 0);
    iui_node_set_icon(ctx, node, icon, sz, tok, col);
    uint32_t iidx = 0u;
    if (iui_node_resolve(ctx, node, &iidx)) ctx->nodes.layout_in[iidx].flex_shrink = 0.0f;
    return node;
}

iui_node_t iui_build_image(iui_ctx_t *ctx, uint32_t img_id, const iui_image_spec_t *spec) {
    iui_node_t node = iui_attach_new(ctx, IUI_NODE_IMAGE);
    if (iui_node_is_null(node)) return node;
    if (spec) {
        iui_layout_in_t li = iui_layout_in_default();
        li.width  = spec->w;
        li.height = spec->h;
        iui_node_set_layout(ctx, node, &li);
        if (spec->radius_rem > 0.0f) {
            iui_style_t st = iui_style_default();
            st.radius = iui_radii_all(spec->radius_rem * ctx->tokens.rem_px);
            iui_node_set_style(ctx, node, &st);
        }
        iui_node_set_image(ctx, node, img_id, spec->tint, spec->fit, spec->dimmed);
        if (spec->a11y_label) iui_a11y_set_label(ctx, node, spec->a11y_label);
    } else {
        iui_node_set_image(ctx, node, img_id, iui_rgba(1, 1, 1, 1), IUI_FIT_CONTAIN, false);
    }
    return node;
}

iui_node_t iui_build_spacer(iui_ctx_t *ctx) {
    iui_node_t node = iui_attach_new(ctx, IUI_NODE_BOX);
    iui_layout_in_t li = iui_layout_in_default();
    li.flex_grow = 1.0f;
    iui_node_set_layout(ctx, node, &li);
    iui_node_set_pointer_events(ctx, node, IUI_PE_NONE);
    return node;
}

/* ==================== Switch / Match Builder Helpers ==================== */

void iui_builder_switch_begin(iui_ctx_t *ctx, iui_sig_t key_sig) {
    if (!ctx) return;
    ctx->sw_key_sig    = key_sig;
    ctx->sw_case_count = 0u;
}

static void iui_builder_switch_add(iui_ctx_t *ctx, int32_t val, bool is_def, iui_mount_fn fn, void *ud) {
    if (!ctx) return;
    if (ctx->sw_case_count >= ctx->sw_case_cap) {
        uint32_t ncap = ctx->sw_case_cap ? ctx->sw_case_cap * 2u : 8u;
        iui_switch_case_t *nc = (iui_switch_case_t *)iui_mem_realloc(
            &ctx->alloc, ctx->sw_cases, (size_t)ncap * sizeof(iui_switch_case_t));
        if (!nc) return;
        ctx->sw_cases    = nc;
        ctx->sw_case_cap = ncap;
    }
    iui_switch_case_t *c = &ctx->sw_cases[ctx->sw_case_count++];
    c->match_val  = val;
    c->is_default = is_def;
    c->mount_fn   = fn;
    c->ud         = ud;
}

void iui_builder_switch_match(iui_ctx_t *ctx, int32_t val, iui_mount_fn fn, void *ud) {
    iui_builder_switch_add(ctx, val, false, fn, ud);
}

void iui_builder_switch_default(iui_ctx_t *ctx, iui_mount_fn fn, void *ud) {
    iui_builder_switch_add(ctx, 0, true, fn, ud);
}

void iui_builder_switch_end(iui_ctx_t *ctx) {
    if (!ctx) return;
    ctx->build_last = iui_switch(ctx, iui_builder_parent(ctx), ctx->sw_key_sig,
                                 ctx->sw_cases, ctx->sw_case_count);
    ctx->sw_case_count = 0u;
}
