#include "ig_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== Builder Parent Stack ==================== */

void ig_builder_push(ig_ctx_t *ctx, ig_node_t node) {
    if (!ctx) return;
    if (ctx->build_stack_len >= ctx->build_stack_cap) {
        uint32_t ncap = ctx->build_stack_cap ? ctx->build_stack_cap * 2u : 32u;
        ig_node_t *ns = (ig_node_t *)ig_mem_realloc(&ctx->alloc, ctx->build_stack,
                                                       (size_t)ncap * sizeof(ig_node_t));
        if (!ns) return;
        ctx->build_stack     = ns;
        ctx->build_stack_cap = ncap;
    }
    ctx->build_stack[ctx->build_stack_len++] = node;
    ctx->build_last = node;
}

void ig_builder_pop(ig_ctx_t *ctx) {
    if (!ctx || ctx->build_stack_len == 0u) return;
    ctx->build_stack_len--;
}

void ig_builder_mount_begin(ig_ctx_t *ctx, ig_node_t root) {
    ig_builder_push(ctx, root);
}

void ig_builder_mount_end(ig_ctx_t *ctx) {
    ig_builder_pop(ctx);
}

ig_node_t ig_builder_parent(const ig_ctx_t *ctx) {
    if (!ctx || ctx->build_stack_len == 0u) return IG_NODE_NULL;
    return ctx->build_stack[ctx->build_stack_len - 1u];
}

ig_node_t ig_builder_last(const ig_ctx_t *ctx) {
    return ctx ? ctx->build_last : IG_NODE_NULL;
}

static ig_node_t ig_attach_new(ig_ctx_t *ctx, ig_node_kind_t kind) {
    ig_node_t node = ig_node_create(ctx, kind);
    ig_node_t par  = ig_builder_parent(ctx);
    if (!ig_node_is_null(par)) ig_node_append(ctx, par, node);
    ctx->build_last = node;
    return node;
}

/* ==================== Containers ==================== */

ig_node_t ig_build_box_plain_(ig_ctx_t *ctx, const ig_box_t *spec) {
    ig_node_t node = ig_attach_new(ctx, IG_NODE_BOX);
    if (!spec || ig_node_is_null(node)) return node;

    ig_layout_in_t li = ig_layout_in_default();
    li.dir   = spec->layout.dir ? spec->layout.dir : IG_DIR_COL;
    li.wrap  = spec->layout.wrap;
    li.pad   = spec->layout.pad;
    li.margin = spec->layout.margin;
    li.pos    = spec->layout.pos;
    li.inset  = spec->layout.inset;
    li.aspect_ratio = spec->layout.aspect_ratio;
    li.gap_x = spec->layout.gap;
    li.gap_y = spec->layout.gap;
    if (li.dir == IG_DIR_ROW || li.dir == IG_DIR_ROW_REV) {
        if (spec->layout.align_x) li.justify     = spec->layout.align_x;
        if (spec->layout.align_y) li.align_items = spec->layout.align_y;
    } else {
        if (spec->layout.align_y) li.justify     = spec->layout.align_y;
        if (spec->layout.align_x) li.align_items = spec->layout.align_x;
    }
    if (spec->layout.fill) {
        li.width     = ig_grow(1.0f);
        li.height    = ig_grow(1.0f);
        li.flex_grow = 1.0f;
    }
    if (spec->layout.w.unit != IG_LEN_AUTO) li.width  = spec->layout.w;
    if (spec->layout.h.unit != IG_LEN_AUTO) li.height = spec->layout.h;
    li.min_w = spec->layout.min_w;
    li.max_w = spec->layout.max_w;
    li.min_h = spec->layout.min_h;
    li.max_h = spec->layout.max_h;
    li.scroll_x       = spec->layout.scroll_x;
    li.scroll_y       = spec->layout.scroll_y;
    li.clip_overflow  = spec->layout.clip_overflow;
    li.auto_gutter    = spec->layout.auto_gutter;
    li.show_from_bp   = spec->layout.show_from_bp;
    li.show_until_bp  = spec->layout.show_until_bp;
    li.stack_below_bp = spec->layout.stack_below_bp;
    if (spec->layout.no_shrink) {
        li.flex_shrink = 0.0f;
    } else if (spec->layout.flex_shrink_set || spec->layout.flex_shrink > 0.0f) {
        li.flex_shrink = spec->layout.flex_shrink;
    }
    ig_node_set_layout_core_(ctx, node, &li);
    if (spec->layout.portal_root) ig_node_set_portal_root(ctx, node, true);

    ig_style_t st = ig_style_default();
    if (spec->style.bg_tok != IG_TOK_NONE) {
        st.bg_kind = IG_BG_SOLID;
        st.bg_tok  = spec->style.bg_tok;
    } else if (spec->style.bg_color.a > 0.0f) {
        st.bg_kind  = IG_BG_SOLID;
        st.bg_color = spec->style.bg_color;
    }
    st.border_tok       = spec->style.border_tok;
    st.border_w         = spec->style.border_w;
    if (spec->style.radius_rem > 0.0f) {
        st.radius = ig_radii_all(spec->style.radius_rem * ctx->tokens.rem_px);
    }
    st.elev             = spec->style.elev;
    st.inner_rim        = spec->style.inner_rim;
    st.tactile_sheen    = spec->style.tactile_sheen;
    st.backdrop_blur_px = spec->style.backdrop_blur;
    st.glass_crystal    = spec->style.glass_crystal;
    st.glass_bevel_px   = spec->style.glass_bevel_px;
    if (spec->style.opacity > 0.0f) st.opacity = spec->style.opacity;
    st.z_index          = spec->style.z_index;
    st.pointer_events   = spec->style.pointer_events;
    if (spec->layout.cursor != IG_CURSOR_INHERIT) st.cursor = spec->layout.cursor;
    ig_node_set_style(ctx, node, &st);

    if (spec->role != IG_A11Y_ROLE_NONE)  ig_a11y_set_role(ctx, node, spec->role);
    if (spec->a11y_label)                 ig_a11y_set_label(ctx, node, spec->a11y_label);
    if (spec->user_id)                    ig_node_set_user_id(ctx, node, spec->user_id);
    return node;
}

ig_node_t (ig_build_box)(ig_ctx_t *ctx, const ig_box_t *spec) {
    return ig_build_box_dispatch_(ctx, spec);
}

ig_node_t ig_build_row_plain_(ig_ctx_t *ctx, const ig_row_t *spec) {
    ig_node_t node = ig_attach_new(ctx, IG_NODE_BOX);
    ig_layout_in_t li = ig_layout_in_default();
    li.dir         = IG_DIR_ROW;
    li.align_items = IG_CENTER;
    if (spec) {
        li.gap_x = spec->gap;
        li.gap_y = spec->gap;
        li.pad   = spec->pad;
        li.pos   = spec->pos;
        li.inset = spec->inset;
        li.wrap  = spec->wrap;
        if (spec->align_x) li.justify     = spec->align_x;
        if (spec->align_y) li.align_items = spec->align_y;
        if (spec->fill) { li.width = ig_grow(1.0f); li.flex_grow = 1.0f; }
        if (spec->w.unit != IG_LEN_AUTO) li.width  = spec->w;
        if (spec->h.unit != IG_LEN_AUTO) li.height = spec->h;
        li.show_from_bp   = spec->show_from_bp;
        li.show_until_bp  = spec->show_until_bp;
        li.stack_below_bp = spec->stack_below_bp;
    }
    ig_node_set_layout_core_(ctx, node, &li);
    if (spec) {
        if (spec->role != IG_A11Y_ROLE_NONE) ig_a11y_set_role(ctx, node, spec->role);
        if (spec->a11y_label)                ig_a11y_set_label(ctx, node, spec->a11y_label);
    }
    return node;
}

ig_node_t (ig_build_row)(ig_ctx_t *ctx, const ig_row_t *spec) {
    return ig_build_row_dispatch_(ctx, spec);
}

ig_node_t ig_build_col_plain_(ig_ctx_t *ctx, const ig_col_t *spec) {
    ig_node_t node = ig_attach_new(ctx, IG_NODE_BOX);
    ig_layout_in_t li = ig_layout_in_default();
    li.dir = IG_DIR_COL;
    if (spec) {
        li.gap_x = spec->gap;
        li.gap_y = spec->gap;
        li.pad   = spec->pad;
        li.pos   = spec->pos;
        li.inset = spec->inset;
        if (spec->align_y) li.justify     = spec->align_y;
        if (spec->align_x) li.align_items = spec->align_x;
        if (spec->fill) { li.width = ig_grow(1.0f); li.height = ig_grow(1.0f); li.flex_grow = 1.0f; }
        if (spec->w.unit != IG_LEN_AUTO) li.width  = spec->w;
        if (spec->h.unit != IG_LEN_AUTO) li.height = spec->h;
        li.show_from_bp  = spec->show_from_bp;
        li.show_until_bp = spec->show_until_bp;
    }
    ig_node_set_layout_core_(ctx, node, &li);
    if (spec) {
        if (spec->role != IG_A11Y_ROLE_NONE) ig_a11y_set_role(ctx, node, spec->role);
        if (spec->a11y_label)                ig_a11y_set_label(ctx, node, spec->a11y_label);
    }
    return node;
}

ig_node_t (ig_build_col)(ig_ctx_t *ctx, const ig_col_t *spec) {
    return ig_build_col_dispatch_(ctx, spec);
}

ig_node_t ig_build_grid(ig_ctx_t *ctx, const ig_grid_t *spec) {
    ig_node_t node = ig_attach_new(ctx, IG_NODE_BOX);
    ig_layout_in_t li = ig_layout_in_default();
    li.display = IG_DISPLAY_GRID;
    if (spec) {
        li.pad = spec->pad;
        li.gap_x = (spec->gap_x.unit != IG_LEN_AUTO) ? spec->gap_x : spec->gap;
        li.gap_y = (spec->gap_y.unit != IG_LEN_AUTO) ? spec->gap_y : spec->gap;
        if (spec->fill) { li.width = ig_grow(1.0f); li.height = ig_grow(1.0f); li.flex_grow = 1.0f; }
        if (spec->cols) {
            ig_grid_parse_tracks(spec->cols, li.grid_cols, &li.grid_col_count,
                                  &li.grid_auto_fit, &li.grid_auto_fit_track);
        }
        if (spec->rows) {
            bool dummy = false;
            ig_grid_track_t dtr;
            ig_grid_parse_tracks(spec->rows, li.grid_rows, &li.grid_row_count, &dummy, &dtr);
        }
    }
    ig_node_set_layout(ctx, node, &li);
    return node;
}

ig_node_t ig_build_scroll(ig_ctx_t *ctx, const ig_scroll_t *spec) {
    ig_node_t node = ig_attach_new(ctx, IG_NODE_BOX);
    ig_layout_in_t li = ig_layout_in_default();
    li.scroll_y      = spec ? (spec->scroll_y || !spec->scroll_x) : true;
    li.scroll_x      = spec ? spec->scroll_x : false;
    li.clip_overflow = true;
    li.auto_gutter   = !(spec && spec->no_auto_gutter);
    /* Automatic gutter reserves scrollbar space when overflowing; user pad applies cleanly */
    if (spec) li.pad = spec->pad;
    if (spec && spec->fill) { li.width = ig_grow(1.0f); li.height = ig_grow(1.0f); li.flex_grow = 1.0f; }
    if (spec && spec->w.unit != IG_LEN_AUTO) li.width  = spec->w;
    if (spec && spec->h.unit != IG_LEN_AUTO) li.height = spec->h;
    ig_node_set_layout(ctx, node, &li);
    return node;
}

ig_node_t ig_build_card_plain_(ig_ctx_t *ctx, const ig_card_t *spec) {
    ig_node_t node = ig_attach_new(ctx, IG_NODE_BOX);
    ig_layout_in_t li = ig_layout_in_default();
    li.dir   = IG_DIR_COL;
    li.pad   = ig_pad_rem(1.25f);
    li.gap_y = (spec && spec->gap.unit != IG_LEN_AUTO) ? spec->gap : ig_rem(0.75f);
    li.width = ig_pct(100.0f);
    if (spec && spec->max_w.unit != IG_LEN_AUTO) li.max_w = spec->max_w;
    ig_node_set_layout(ctx, node, &li);

    ig_style_t st = ig_style_default();
    st.bg_kind          = IG_BG_SOLID;
    st.bg_tok           = (spec && spec->tone == IG_TONE_ACCENT)
                        ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_CARD;
    st.border_w         = 0.0f;
    st.border_tok       = IG_TOK_NONE;
    st.radius           = ig_radii_all(ctx->tokens.rad_lg);
    st.elev             = (spec && spec->elev != IG_ELEV_0) ? spec->elev : IG_ELEV_1;
    st.inner_rim        = (spec && spec->inner_rim < 0.0f) ? 0.0f
                        : ((spec && spec->inner_rim > 0.0f) ? spec->inner_rim : 0.145f);
    st.backdrop_blur_px = spec ? spec->backdrop_blur : 0.0f;
    st.glass_crystal    = spec ? spec->glass_crystal : false;
    st.glass_bevel_px   = spec ? spec->glass_bevel_px : 0.0f;
    ig_node_set_style(ctx, node, &st);
    ig_a11y_set_role(ctx, node, IG_A11Y_ROLE_REGION);
    if (spec && spec->a11y_label) ig_a11y_set_label(ctx, node, spec->a11y_label);
    else if (spec && spec->title) ig_a11y_set_label(ctx, node, spec->title);

    /* Optional card header (wraps cleanly at narrow 310px / 20px-font viewports) */
    if (spec && (spec->title || spec->badge)) {
        ig_builder_push(ctx, node);
        ig_node_t hdr = ig_build_row_plain_(ctx, &(ig_row_t){
            .gap = ig_rem(0.5f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
            .wrap = true, .w = ig_pct(100.0f)
        });
        ig_builder_push(ctx, hdr);
        if (spec->title) {
            ig_node_t t = ig_build_text_plain_(ctx, spec->title, &(ig_text_t){
                .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true
            });
            if (!spec->badge && !ig_node_is_null(t)) {
                ig_layout_in_t tli = *ig_node_get_layout(ctx, t);
                tli.width = ig_pct(100.0f);
                ig_node_set_layout(ctx, t, &tli);
            }
            ig_a11y_set_role(ctx, t, IG_A11Y_ROLE_HEADING);
            ig_a11y_set_heading_level(ctx, t, 3u);
        }
        if (spec->badge) {
            ig_node_t b = ig_build_box_plain_(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .pad = ig_pad_xy_rem(0.26f, 0.12f),
                            .align_x = IG_CENTER, .align_y = IG_CENTER, .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .border_tok = IG_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .radius_rem = 0.45f, .inner_rim = 0.08f }
            });
            ig_builder_push(ctx, b);
            ig_build_text_plain_(ctx, spec->badge, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .non_selectable = true
            });
            ig_builder_pop(ctx);
        }
        ig_builder_pop(ctx);
        if (spec->subtitle) {
            ig_build_text_plain_(ctx, spec->subtitle, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true
            });
        }
        ig_builder_pop(ctx);
    }

    ctx->build_last = node;
    return node;
}

ig_node_t (ig_build_card)(ig_ctx_t *ctx, const ig_card_t *spec) {
    return ig_build_card_dispatch_(ctx, spec);
}

/* ==================== Leaves & Interactive Primitives ==================== */

ig_node_t ig_build_text_plain_(ig_ctx_t *ctx, const char *str, const ig_text_t *spec) {
    ig_node_t node = ig_attach_new(ctx, IG_NODE_TEXT);
    if (ig_node_is_null(node)) return node;
    ig_type_role_t role   = spec ? spec->role : IG_TYPE_BODY;
    ig_color_tok_t fg_tok = (spec && (spec->fg_tok != IG_TOK_NONE || spec->fg_color.a > 0.0f))
                           ? spec->fg_tok : IG_TOK_FG_PRIMARY;
    ig_rgba_t fg_col      = spec ? spec->fg_color : ig_rgba(0, 0, 0, 0);
    bool wrap              = spec ? spec->wrap : false;
    ig_node_set_text_style(ctx, node, role, fg_tok, fg_col, wrap);
    uint32_t idx = 0u;
    if (ig_node_resolve(ctx, node, &idx)) {
        if (spec && spec->monospace) {
            ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
            if (c) c->monospace = true;
        }
        if (spec && spec->no_shrink) ctx->nodes.layout_hot[idx].flex_shrink = 0.0f;
        if (spec && (spec->show_from_bp || spec->show_until_bp)) {
            ctx->nodes.layout_hot[idx].show_from_bp  = spec->show_from_bp;
            ctx->nodes.layout_hot[idx].show_until_bp = spec->show_until_bp;
        }
        if (spec && spec->non_selectable) {
            ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
            if (c) {
                c->selectable     = false;
                c->non_selectable = true;
                c->sel_anchor     = 0u;
                c->sel_cursor     = 0u;
            }
            ctx->nodes.style_hot[idx].cursor = (uint8_t)IG_CURSOR_INHERIT;
        }
    }
    if (spec && spec->fixed_box) {
        ig_node_set_text_fixed_box(ctx, node, true);
    }
    if (spec && spec->align != IG_TEXT_LEFT) {
        ig_node_set_text_align(ctx, node, spec->align);
    }
    ig_node_set_text_initial_(ctx, node, str ? str : "");
    return node;
}

ig_node_t (ig_build_text)(ig_ctx_t *ctx, const char *str, const ig_text_t *spec) {
    return ig_build_text_dispatch_(ctx, str, spec);
}

ig_node_t (ig_build_text_bind)(ig_ctx_t *ctx, ig_sig_t str_sig, const ig_text_t *spec) {
    ig_node_t node = ig_build_text(ctx, "", spec);
    if (!ig_node_is_null(node) && !ig_sig_is_null(str_sig)) {
        ig_bind_text(ctx, node, str_sig);
    }
    return node;
}

static ig_color_tok_t ig_btn_tone_fg(ig_tone_t tone, ig_color_tok_t fallback) {
    switch (tone) {
        case IG_TONE_ACCENT:  return IG_TOK_ACCENT_FG;
        case IG_TONE_SUCCESS: return IG_TOK_SUCCESS_FG;
        case IG_TONE_WARNING: return IG_TOK_WARNING_FG;
        case IG_TONE_DANGER:  return IG_TOK_DANGER_FG;
        case IG_TONE_MUTED:   return IG_TOK_FG_SECONDARY;
        case IG_TONE_DEFAULT:
        default:               return fallback;
    }
}

static void ig_btn_resolve_visual(ig_btn_variant_t var, ig_tone_t tone,
                                   ig_bg_kind_t *out_bg_kind, ig_color_tok_t *out_bg_tok,
                                   float *out_border_w, ig_color_tok_t *out_border_tok,
                                   ig_color_tok_t *out_fg_tok) {
    *out_bg_kind    = IG_BG_NONE;
    *out_bg_tok     = IG_TOK_NONE;
    *out_border_w   = 0.0f;
    *out_border_tok = IG_TOK_NONE;
    *out_fg_tok     = IG_TOK_FG_PRIMARY;

    if (var == IG_BTN_SOLID) {
        *out_bg_kind = IG_BG_SOLID;
        if (tone == IG_TONE_DANGER) {
            *out_bg_tok = IG_TOK_DANGER_BG;
            *out_fg_tok = IG_TOK_DANGER_ON;
        } else {
            /* Stonebreak Core Monochrome High-Contrast Primary Action */
            *out_bg_tok = IG_TOK_FG_PRIMARY;
            *out_fg_tok = IG_TOK_SURFACE_BASE;
        }
    } else if (var == IG_BTN_TINTED) {
        *out_bg_kind    = IG_BG_SOLID;
        *out_bg_tok     = IG_TOK_SURFACE_TINTED;
        *out_border_w   = 0.0f;
        *out_border_tok = IG_TOK_NONE;
        *out_fg_tok     = ig_btn_tone_fg(tone, IG_TOK_ACCENT_FG);
    } else if (var == IG_BTN_DANGER) {
        *out_bg_kind = IG_BG_SOLID;
        *out_bg_tok  = IG_TOK_DANGER_BG;
        *out_fg_tok  = IG_TOK_DANGER_ON;
    } else if (var == IG_BTN_SURFACE) {
        /* Stonebreak Core Quiet Borderless Stepped Tonal Button */
        *out_bg_kind    = IG_BG_SOLID;
        *out_bg_tok     = IG_TOK_SURFACE_ELEVATED;
        *out_border_w   = 0.0f;
        *out_border_tok = IG_TOK_NONE;
        *out_fg_tok     = ig_btn_tone_fg(tone, IG_TOK_FG_PRIMARY);
    } else if (var == IG_BTN_OUTLINE) {
        *out_bg_kind    = IG_BG_NONE;
        *out_border_w   = 1.0f;
        *out_border_tok = IG_TOK_BORDER_SUBTLE;
        *out_fg_tok     = ig_btn_tone_fg(tone, IG_TOK_ACCENT_FG);
    } else {
        *out_bg_kind = IG_BG_NONE;
        *out_fg_tok  = ig_btn_tone_fg(tone, IG_TOK_FG_PRIMARY);
    }
}

typedef struct {
    ig_node_t        btn;
    ig_node_t        icon_node;
    ig_node_t        vec_fill_node;
    ig_node_t        vec_stroke_node;
    ig_node_t        text_node;
    ig_btn_variant_t variant;
    ig_tone_t        base_tone;
    ig_sig_t         disabled_sig;
    ig_sig_t         tone_sig;
    ig_sig_t         active_sig;
    ig_ev_fn         on_click;
    void            *ud;
    ig_vec_paint_fn  on_paint_vec;
    void            *vec_ud;
    bool             has_action;
} ig_btn_rt_t;

static void ig_btn_resolve_effective_visual_(ig_btn_variant_t var, ig_tone_t tone, bool active,
                                             ig_bg_kind_t *out_bg_kind, ig_color_tok_t *out_bg_tok,
                                             float *out_border_w, ig_color_tok_t *out_border_tok,
                                             ig_color_tok_t *out_fg_tok) {
    ig_btn_resolve_visual(var, tone, out_bg_kind, out_bg_tok, out_border_w, out_border_tok, out_fg_tok);
    if (active) {
        if (var == IG_BTN_GHOST || var == IG_BTN_OUTLINE || var == IG_BTN_SURFACE) {
            *out_bg_kind = IG_BG_SOLID;
            *out_bg_tok  = IG_TOK_SURFACE_TINTED;
            *out_fg_tok  = IG_TOK_ACCENT_FG;
            if (var == IG_BTN_OUTLINE) {
                *out_border_tok = IG_TOK_ACCENT;
                *out_border_w   = 1.0f;
            }
        } else if (var == IG_BTN_TINTED) {
            *out_bg_kind = IG_BG_SOLID;
            *out_bg_tok  = IG_TOK_ACCENT;
            *out_fg_tok  = IG_TOK_ACCENT_ON;
        }
    }
}

static void ig_btn_sync_vec_icon_(ig_ctx_t *ctx, ig_btn_rt_t *rt, ig_color_tok_t fg_tok) {
    if (!rt || !rt->on_paint_vec) return;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    ig_tokens_t ltok;
    const ig_tokens_t *tok = ig_node_tokens(ctx, rt->btn, &ltok);
    ig_rgba_t fg   = ig_tok_color(tok, fg_tok);
    ig_rgba_t none = ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
    ig_path_t pf, ps;
    ig_path_init(&pf, ctx->alloc);
    ig_path_init(&ps, ctx->alloc);
    float sw = 1.8f;
    rt->on_paint_vec(&pf, &ps, &sw, fg, rt->vec_ud);
    if (!ig_node_is_null(rt->vec_fill_node)) {
        ig_node_set_vector(ctx, rt->vec_fill_node, pf.cmds, pf.count, fg, none, 0.0f);
        ig_node_set_vector_viewbox(ctx, rt->vec_fill_node, 24.0f, 24.0f);
        uint32_t vidx = 0u;
        if (ig_node_resolve(ctx, rt->vec_fill_node, &vidx)) {
            ig_node_content_t *vcn = ig_node_content_mut_if(ctx, vidx);
            if (vcn) vcn->vec_fill_tok = (uint8_t)fg_tok;
        }
    }
    if (!ig_node_is_null(rt->vec_stroke_node)) {
        ig_node_set_vector(ctx, rt->vec_stroke_node, ps.cmds, ps.count, none, fg, sw);
        ig_node_set_vector_viewbox(ctx, rt->vec_stroke_node, 24.0f, 24.0f);
        uint32_t vidx = 0u;
        if (ig_node_resolve(ctx, rt->vec_stroke_node, &vidx)) {
            ig_node_content_t *vcn = ig_node_content_mut_if(ctx, vidx);
            if (vcn) vcn->vec_stroke_tok = (uint8_t)fg_tok;
        }
    }
    ig_path_free(&pf);
    ig_path_free(&ps);
}

static void ig_btn_mount_vec_nodes_(ig_ctx_t *ctx, float ic_rem, bool optical_floor,
                                    ig_node_t *out_fill, ig_node_t *out_stroke) {
    ig_node_t wrap = ig_attach_new(ctx, IG_NODE_BOX);
    if (ig_node_is_null(wrap)) return;
    ig_layout_in_t wli = ig_layout_in_default();
    wli.width       = ig_rem(ic_rem);
    wli.height      = ig_rem(ic_rem);
    wli.flex_shrink = 0.0f;
    if (optical_floor) {
        wli.min_w = ig_px(12.5f); /* ig-lint-ok: optical icon floor inside 24px WCAG button */
        wli.min_h = ig_px(12.5f); /* ig-lint-ok: optical icon floor inside 24px WCAG button */
    }
    ig_node_set_layout(ctx, wrap, &wli);
    ig_node_set_pointer_events(ctx, wrap, IG_PE_NONE);

    ig_layout_in_t vli = ig_layout_in_default();
    vli.pos    = IG_POS_ABSOLUTE;
    vli.width  = ig_pct(100.0f);
    vli.height = ig_pct(100.0f);
    ig_node_t vf = ig_node_create(ctx, IG_NODE_VECTOR);
    ig_node_append(ctx, wrap, vf);
    ig_node_set_layout(ctx, vf, &vli);
    ig_node_set_pointer_events(ctx, vf, IG_PE_NONE);
    ig_node_t vs = ig_node_create(ctx, IG_NODE_VECTOR);
    ig_node_append(ctx, wrap, vs);
    ig_node_set_layout(ctx, vs, &vli);
    ig_node_set_pointer_events(ctx, vs, IG_PE_NONE);
    if (out_fill)   *out_fill   = vf;
    if (out_stroke) *out_stroke = vs;
}

static void ig_btn_resolve_tactile(ig_btn_variant_t var, bool active, bool disabled,
                                    ig_elev_t *out_elev, float *out_rim, bool *out_sheen) {
    if (disabled || ((var == IG_BTN_GHOST || var == IG_BTN_OUTLINE) && !active)) {
        *out_elev  = IG_ELEV_0;
        *out_rim   = 0.0f;
        *out_sheen = false;
    } else if (var == IG_BTN_SURFACE) {
        *out_elev  = IG_ELEV_1;
        *out_rim   = 0.19f;
        *out_sheen = true;
    } else if (var == IG_BTN_TINTED || var == IG_BTN_GHOST || var == IG_BTN_OUTLINE) {
        *out_elev  = IG_ELEV_1;
        *out_rim   = 0.18f;
        *out_sheen = true;
    } else if (var == IG_BTN_DANGER) {
        /* Danger solid action: crisp curved top specular rim + grounded contact shadow */
        *out_elev  = IG_ELEV_1;
        *out_rim   = 0.26f;
        *out_sheen = true;
    } else {
        /* IG_BTN_SOLID: crisp top catch-light + grounded contact shadow */
        *out_elev  = IG_ELEV_1;
        *out_rim   = 0.22f;
        *out_sheen = true;
    }
}

static void ig_btn_sync_disabled(ig_ctx_t *ctx, void *ud) {
    ig_btn_rt_t *rt = (ig_btn_rt_t *)ud;
    bool dis    = ig_sig_get_bool(ctx, rt->disabled_sig);
    bool active = !ig_sig_is_null(rt->active_sig) && ig_sig_get_bool(ctx, rt->active_sig);
    uint32_t idx = 0u;
    if (ig_node_resolve(ctx, rt->btn, &idx)) {
        ig_elev_t elev;
        float rim;
        bool sheen;
        ig_btn_resolve_tactile(rt->variant, active, dis, &elev, &rim, &sheen);
        if (!rt->has_action) {
            ctx->nodes.style_hot[idx].opacity = dis ? 0.55f : 1.0f;
            ctx->nodes.style_hot[idx].cursor  = (uint8_t)(dis ? IG_CURSOR_NOT_ALLOWED : IG_CURSOR_POINTER);
        }
        ctx->nodes.style_hot[idx].elev        = (uint8_t)elev;
        ctx->nodes.style_hot[idx].inner_rim_q = (rim > 0.0f)
                                              ? (uint8_t)(ig_clampf(rim, 0.0f, 1.0f) * 255.0f + 0.5f)
                                              : 0u;
        if (sheen) ctx->nodes.style_hot[idx].flags |= IG_SH_TACTILE_SHEEN;
        else       ctx->nodes.style_hot[idx].flags &= (uint8_t)~IG_SH_TACTILE_SHEEN;
        ig_node_mark_dirty(ctx, rt->btn, IG_DIRTY_PAINT);
    }
    ig_a11y_set_states(ctx, rt->btn, IG_A11Y_STATE_DISABLED, dis);
    ig_a11y_set_states(ctx, rt->btn, IG_A11Y_STATE_FOCUSABLE, !dis);
}

static void ig_btn_sync_visual(ig_ctx_t *ctx, void *ud) {
    ig_btn_rt_t *rt = (ig_btn_rt_t *)ud;
    ig_tone_t tone = !ig_sig_is_null(rt->tone_sig)
                   ? (ig_tone_t)ig_sig_get_i32(ctx, rt->tone_sig) : rt->base_tone;
    bool active    = !ig_sig_is_null(rt->active_sig) && ig_sig_get_bool(ctx, rt->active_sig);
    bool dis       = (!ig_sig_is_null(rt->disabled_sig) && ig_sig_get_bool(ctx, rt->disabled_sig));
    ig_bg_kind_t bgk;
    ig_color_tok_t bgt, bdt, fgt;
    float bdw;
    ig_btn_resolve_effective_visual_(rt->variant, tone, active, &bgk, &bgt, &bdw, &bdt, &fgt);
    uint32_t idx = 0u;
    if (ig_node_resolve(ctx, rt->btn, &idx)) {
        dis = dis || ((ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_DISABLED) != 0u);
        ig_elev_t elev;
        float rim;
        bool sheen;
        ig_btn_resolve_tactile(rt->variant, active, dis, &elev, &rim, &sheen);
        ctx->nodes.style_hot[idx].bg_kind     = (uint8_t)bgk;
        ctx->nodes.style_hot[idx].bg_tok      = (uint8_t)bgt;
        ctx->nodes.style_hot[idx].border_w    = bdw;
        ctx->nodes.style_hot[idx].border_tok  = (uint8_t)bdt;
        ctx->nodes.style_hot[idx].elev        = (uint8_t)elev;
        ctx->nodes.style_hot[idx].inner_rim_q = (rim > 0.0f)
                                              ? (uint8_t)(ig_clampf(rim, 0.0f, 1.0f) * 255.0f + 0.5f)
                                              : 0u;
        if (sheen) ctx->nodes.style_hot[idx].flags |= IG_SH_TACTILE_SHEEN;
        else       ctx->nodes.style_hot[idx].flags &= (uint8_t)~IG_SH_TACTILE_SHEEN;
        ig_node_mark_dirty(ctx, rt->btn, IG_DIRTY_PAINT);
    }
    if (!ig_sig_is_null(rt->active_sig)) {
        ig_a11y_set_states(ctx, rt->btn, IG_A11Y_STATE_PRESSED, active);
    }
    if (!ig_node_is_null(rt->icon_node)) ig_node_set_fg_tok(ctx, rt->icon_node, fgt);
    if (!ig_node_is_null(rt->text_node)) ig_node_set_fg_tok(ctx, rt->text_node, fgt);
    if (rt->on_paint_vec) ig_btn_sync_vec_icon_(ctx, rt, fgt);
}

static void ig_btn_guarded_click(ig_ev_t *ev, void *ud) {
    ig_btn_rt_t *rt = (ig_btn_rt_t *)ud;
    if (!rt || !rt->on_click) return;
    if (!ig_sig_is_null(rt->disabled_sig) && ig_sig_get_bool(ev->ctx, rt->disabled_sig)) return;
    ig_ev_fn fn = rt->on_click;
    void *cb_ud = rt->ud;
    fn(ev, cb_ud);
}

ig_node_t ig_build_button_plain_(ig_ctx_t *ctx, const ig_btn_t *spec) {
    ig_node_t node = ig_attach_new(ctx, IG_NODE_BOX);
    if (ig_node_is_null(node)) return node;

    ig_btn_variant_t var  = spec ? spec->variant : IG_BTN_SURFACE;
    ig_tone_t        tone = spec ? spec->tone : IG_TONE_DEFAULT;
    bool has_dis_sig    = (spec && !ig_sig_is_null(spec->disabled_sig));
    bool has_label_sig  = (spec && !ig_sig_is_null(spec->label_sig));
    bool has_tone_sig   = (spec && !ig_sig_is_null(spec->tone_sig));
    bool has_active_sig = (spec && !ig_sig_is_null(spec->active_sig));
    bool has_vec_cb     = (spec && spec->on_paint_vec != NULL);
    bool has_label_txt  = (spec && spec->label && spec->label[0]);
    bool init_disabled  = (spec && spec->disabled) || (has_dis_sig && ig_sig_get_bool(ctx, spec->disabled_sig));
    bool init_active    = has_active_sig && ig_sig_get_bool(ctx, spec->active_sig);
    ig_tone_t init_tone = has_tone_sig ? (ig_tone_t)ig_sig_get_i32(ctx, spec->tone_sig) : tone;

    ig_layout_in_t li = ig_layout_in_default();
    li.dir         = IG_DIR_ROW;
    li.justify     = IG_CENTER;
    li.align_items = IG_CENTER;
    li.gap_x       = ig_rem(0.45f);
    li.pad         = ig_pad_xy_rem(0.90f, 0.45f);
    li.min_w       = ig_rem(2.40f);
    li.min_h       = ig_rem(2.40f); /* WCAG 2.5.8 >= 24px target size even at 10px font */
    li.max_w       = ig_pct(100.0f);
    bool icon_only = !has_label_sig && !has_label_txt;
    if (spec && (spec->size_rem > 0.0f || (spec->shape == IG_BTN_CIRCLE && icon_only))) {
        float box_rem = (spec->size_rem > 0.0f) ? spec->size_rem : 2.40f;
        if (icon_only) {
            li.width       = ig_rem(box_rem);
            li.height      = ig_rem(box_rem);
            li.pad         = ig_pad_px(0.0f);
            li.flex_shrink = 0.0f;
        } else {
            li.height = ig_rem(box_rem);
        }
        li.min_w = ig_px(24.0f); /* ig-lint-ok: WCAG 2.5.8 24px minimum hit target */
        li.min_h = ig_px(24.0f); /* ig-lint-ok: WCAG 2.5.8 24px minimum hit target */
    }
    if (spec) {
        li.show_from_bp  = spec->show_from_bp;
        li.show_until_bp = spec->show_until_bp;
    }
    ig_node_set_layout(ctx, node, &li);

    ig_style_t st = ig_style_default();
    st.radius   = (spec && spec->shape == IG_BTN_CIRCLE)
                ? ig_radius_pill() : ig_radii_all(ctx->tokens.rad_sm);
    st.cursor   = init_disabled ? IG_CURSOR_NOT_ALLOWED : IG_CURSOR_POINTER;
    st.opacity  = init_disabled ? 0.55f : 1.0f;

    ig_color_tok_t fg_tok = IG_TOK_FG_PRIMARY;
    ig_btn_resolve_effective_visual_(var, init_tone, init_active, &st.bg_kind, &st.bg_tok,
                                     &st.border_w, &st.border_tok, &fg_tok);
    ig_btn_resolve_tactile(var, init_active, init_disabled, &st.elev, &st.inner_rim, &st.tactile_sheen);
    ig_node_set_style(ctx, node, &st);

    bool has_href = (spec && spec->href && spec->href[0]);
    ig_a11y_set_role(ctx, node, has_href ? IG_A11Y_ROLE_LINK : IG_A11Y_ROLE_BUTTON);
    ig_a11y_set_states(ctx, node, IG_A11Y_STATE_FOCUSABLE, !init_disabled);
    if (init_disabled) ig_a11y_set_states(ctx, node, IG_A11Y_STATE_DISABLED, true);
    if (has_active_sig) ig_a11y_set_states(ctx, node, IG_A11Y_STATE_PRESSED, init_active);
    if (spec && spec->a11y_label) ig_a11y_set_label(ctx, node, spec->a11y_label);
    else if (spec && spec->label) ig_a11y_set_label(ctx, node, spec->label);

    bool optical_ic_floor = icon_only && (!spec || spec->icon_rem <= 0.0f) &&
                            (spec && spec->size_rem > 0.0f);
    float ic_rem = (spec && spec->icon_rem > 0.0f)
                 ? spec->icon_rem
                 : ((spec && spec->size_rem > 0.0f) ? (spec->size_rem * 0.52f)
                                                    : (icon_only ? 1.125f : 1.05f));
    ig_node_t icon_node = IG_NODE_NULL, vec_fill_node = IG_NODE_NULL;
    ig_node_t vec_stroke_node = IG_NODE_NULL, text_node = IG_NODE_NULL;
    ig_builder_push(ctx, node);
    if (has_vec_cb) {
        ig_btn_mount_vec_nodes_(ctx, ic_rem, optical_ic_floor, &vec_fill_node, &vec_stroke_node);
    } else if (spec && spec->icon != IG_ICON_NONE) {
        icon_node = ig_build_icon(ctx, spec->icon, &(ig_icon_spec_t){ .size_rem = ic_rem, .fg_tok = fg_tok });
        uint32_t iidx = 0u;
        if (ig_node_resolve(ctx, icon_node, &iidx)) {
            ctx->nodes.layout_hot[iidx].flex_shrink = 0.0f;
            if (optical_ic_floor) {
                ig_layout_ext_t *icx = ig_node_layout_ext_ensure(ctx, iidx);
                if (icx) {
                    icx->min_w = ig_px(12.5f); /* ig-lint-ok: optical icon floor inside 24px WCAG button */
                    icx->min_h = ig_px(12.5f); /* ig-lint-ok: optical icon floor inside 24px WCAG button */
                }
            }
        }
    }
    if (has_label_sig) {
        text_node = ig_build_text_bind(ctx, spec->label_sig, &(ig_text_t){
            .role = IG_TYPE_BODY, .fg_tok = fg_tok, .overflow = IG_TEXT_ELLIPSIS,
        });
    } else if (has_label_txt) {
        text_node = ig_build_text(ctx, spec->label, &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = fg_tok, .wrap = true });
    }
    ig_builder_pop(ctx);

    bool has_action = (spec && spec->action != NULL);
    if (has_dis_sig || has_tone_sig || has_active_sig || has_vec_cb) {
        ig_btn_rt_t *rt = (ig_btn_rt_t *)ig_scope_alloc(ctx, sizeof(ig_btn_rt_t));
        if (rt) {
            rt->btn             = node;
            rt->icon_node       = icon_node;
            rt->vec_fill_node   = vec_fill_node;
            rt->vec_stroke_node = vec_stroke_node;
            rt->text_node       = text_node;
            rt->variant         = var;
            rt->base_tone       = tone;
            rt->disabled_sig    = spec->disabled_sig;
            rt->tone_sig        = spec->tone_sig;
            rt->active_sig      = spec->active_sig;
            rt->on_click        = spec->on_click;
            rt->ud              = spec->ud;
            rt->on_paint_vec    = spec->on_paint_vec;
            rt->vec_ud          = spec->vec_ud ? spec->vec_ud : spec->ud;
            rt->has_action      = has_action;
            if (has_dis_sig) ig_effect_create(ctx, ig_btn_sync_disabled, rt);
            if (has_tone_sig || has_active_sig || has_vec_cb) {
                ig_effect_create(ctx, ig_btn_sync_visual, rt);
            }
            if (!has_action && spec->on_click && !spec->disabled) {
                ig_node_on(ctx, node, IG_EV_CLICK, false, ig_btn_guarded_click, rt);
            }
        }
    } else if (!has_action && spec && spec->on_click && !spec->disabled) {
        ig_node_on(ctx, node, IG_EV_CLICK, false, spec->on_click, spec->ud);
    }
    if (has_action && ctx->action_bind_btn_fn) {
        ctx->action_bind_btn_fn(ctx, node, spec);
    }
    ctx->build_last = node;
    return node;
}

ig_node_t (ig_build_button)(ig_ctx_t *ctx, const ig_btn_t *spec) {
    if (!spec || ig_sig_is_null(spec->icon_sig) || spec->on_paint_vec != NULL) {
        ig_node_t btn = ig_build_button_plain_(ctx, spec);
        if (spec && spec->href && spec->href[0]) ig_a11y_set_href(ctx, btn, spec->href);
        return btn;
    }
    ig_btn_t copy = *spec;
    ig_icon_t ic = (ig_icon_t)ig_sig_get_i32(ctx, spec->icon_sig);
    copy.icon = (ic != IG_ICON_NONE) ? ic : IG_ICON_PLUS;
    ig_node_t btn = ig_build_button_plain_(ctx, &copy);
    if (spec->href && spec->href[0]) ig_a11y_set_href(ctx, btn, spec->href);
    ig_bind_icon(ctx, ig_node_first_child(ctx, btn), spec->icon_sig);
    return btn;
}

ig_node_t ig_build_icon(ig_ctx_t *ctx, ig_icon_t icon, const ig_icon_spec_t *spec) {
    ig_node_t node = ig_attach_new(ctx, IG_NODE_ICON);
    if (ig_node_is_null(node)) return node;
    float sz = (spec && spec->size_rem > 0.0f) ? spec->size_rem : 1.15f;
    ig_color_tok_t tok = (spec && (spec->fg_tok != IG_TOK_NONE || spec->fg_color.a > 0.0f))
                        ? spec->fg_tok : IG_TOK_FG_PRIMARY;
    ig_rgba_t col = spec ? spec->fg_color : ig_rgba(0, 0, 0, 0);
    ig_node_set_icon(ctx, node, icon, sz, tok, col);
    if (spec && (spec->show_from_bp || spec->show_until_bp)) {
        uint32_t idx = 0u;
        if (ig_node_resolve(ctx, node, &idx)) {
            ctx->nodes.layout_hot[idx].show_from_bp  = spec->show_from_bp;
            ctx->nodes.layout_hot[idx].show_until_bp = spec->show_until_bp;
        }
    }
    uint32_t iidx = 0u;
    if (ig_node_resolve(ctx, node, &iidx)) ctx->nodes.layout_hot[iidx].flex_shrink = 0.0f;
    return node;
}

typedef struct {
    ig_node_t      node;
    ig_sig_t       image_sig;
    ig_rgba_t      tint;
    ig_image_fit_t fit;
    bool           dimmed;
    float          blur_px;
    float          saturation;
    bool           has_saturation;
} ig_img_rt_t;

static void ig_img_apply_fx(ig_ctx_t *ctx, ig_node_t node, const ig_img_rt_t *rt) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_mut_if(ctx, idx);
    if (!c) return;
    c->image_blur_px = rt->blur_px > 0.0f ? rt->blur_px : 0.0f;
    if (rt->has_saturation || rt->saturation > 0.0f) {
        c->image_saturation = ig_clampf(rt->saturation, 0.0f, 3.0f);
        c->image_has_sat    = true;
    }
}

static void ig_img_sync_sig(ig_ctx_t *ctx, void *ud) {
    ig_img_rt_t *rt = (ig_img_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->node)) return;
    uint32_t id = (uint32_t)ig_sig_get_i32(ctx, rt->image_sig);
    ig_node_set_image(ctx, rt->node, id, rt->tint, rt->fit, rt->dimmed);
    ig_img_apply_fx(ctx, rt->node, rt);
}

ig_node_t ig_build_image_plain_(ig_ctx_t *ctx, uint32_t img_id, const ig_image_spec_t *spec) {
    ig_node_t node = ig_attach_new(ctx, IG_NODE_IMAGE);
    if (ig_node_is_null(node)) return node;
    if (spec) {
        ig_layout_in_t li = ig_layout_in_default();
        li.width        = spec->w;
        li.height       = spec->h;
        li.pos          = spec->pos;
        li.inset        = spec->inset;
        li.aspect_ratio = spec->aspect_ratio;
        ig_node_set_layout(ctx, node, &li);
        if (spec->radius_rem > 0.0f || spec->pointer_events != IG_PE_AUTO || spec->z_index != 0) {
            ig_style_t st = ig_style_default();
            if (spec->radius_rem > 0.0f) {
                st.radius = ig_radii_all(spec->radius_rem * ctx->tokens.rem_px);
            }
            st.pointer_events = spec->pointer_events;
            st.z_index        = spec->z_index;
            ig_node_set_style(ctx, node, &st);
        }
        uint32_t init_id = img_id;
        if (init_id == 0u && !ig_sig_is_null(spec->image_sig)) {
            init_id = (uint32_t)ig_sig_get_i32(ctx, spec->image_sig);
        }
        ig_node_set_image(ctx, node, init_id, spec->tint, spec->fit, spec->dimmed);
        if (spec->blur_px > 0.0f || spec->has_saturation || spec->saturation > 0.0f) {
            uint32_t idx = 0u;
            if (ig_node_resolve(ctx, node, &idx)) {
                ig_node_content_t *c = ig_node_content_mut_if(ctx, idx);
                if (c) {
                    c->image_blur_px = spec->blur_px > 0.0f ? spec->blur_px : 0.0f;
                    if (spec->has_saturation || spec->saturation > 0.0f) {
                        c->image_saturation = ig_clampf(spec->saturation, 0.0f, 3.0f);
                        c->image_has_sat    = true;
                    }
                }
            }
        }
        if (spec->decorative) {
            ig_a11y_set_role(ctx, node, IG_A11Y_ROLE_NONE);
            ig_a11y_set_states(ctx, node, IG_A11Y_STATE_HIDDEN, true);
        } else {
            const char *lbl = (spec->alt && spec->alt[0]) ? spec->alt : spec->a11y_label;
            if (lbl && lbl[0]) {
                ig_a11y_set_role(ctx, node, IG_A11Y_ROLE_IMAGE);
                ig_a11y_set_label(ctx, node, lbl);
            }
        }
        if (!ig_sig_is_null(spec->image_sig)) {
            ig_img_rt_t *rt = (ig_img_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_img_rt_t));
            if (rt) {
                rt->node           = node;
                rt->image_sig      = spec->image_sig;
                rt->tint           = spec->tint;
                rt->fit            = spec->fit;
                rt->dimmed         = spec->dimmed;
                rt->blur_px        = spec->blur_px;
                rt->saturation     = spec->saturation;
                rt->has_saturation = spec->has_saturation;
                ig_effect_create(ctx, ig_img_sync_sig, rt);
            }
        }
    } else {
        ig_node_set_image(ctx, node, img_id, ig_rgba(1, 1, 1, 1), IG_FIT_CONTAIN, false);
    }
    return node;
}

ig_node_t (ig_build_image)(ig_ctx_t *ctx, uint32_t img_id, const ig_image_spec_t *spec) {
    return ig_build_image_dispatch_(ctx, img_id, spec);
}

ig_node_t ig_build_spacer(ig_ctx_t *ctx) {
    ig_node_t node = ig_attach_new(ctx, IG_NODE_BOX);
    ig_layout_in_t li = ig_layout_in_default();
    li.flex_grow = 1.0f;
    ig_node_set_layout(ctx, node, &li);
    ig_node_set_pointer_events(ctx, node, IG_PE_NONE);
    return node;
}

/* ==================== Switch / Match Builder Helpers ==================== */

void ig_builder_switch_begin(ig_ctx_t *ctx, ig_sig_t key_sig) {
    if (!ctx) return;
    ctx->sw_key_sig    = key_sig;
    ctx->sw_case_count = 0u;
}

static void ig_builder_switch_add(ig_ctx_t *ctx, int32_t val, bool is_def, ig_mount_fn fn, void *ud) {
    if (!ctx) return;
    if (ctx->sw_case_count >= ctx->sw_case_cap) {
        uint32_t ncap = ctx->sw_case_cap ? ctx->sw_case_cap * 2u : 8u;
        ig_switch_case_t *nc = (ig_switch_case_t *)ig_mem_realloc(
            &ctx->alloc, ctx->sw_cases, (size_t)ncap * sizeof(ig_switch_case_t));
        if (!nc) return;
        ctx->sw_cases    = nc;
        ctx->sw_case_cap = ncap;
    }
    ig_switch_case_t *c = &ctx->sw_cases[ctx->sw_case_count++];
    c->match_val  = val;
    c->is_default = is_def;
    c->mount_fn   = fn;
    c->ud         = ud;
}

void ig_builder_switch_match(ig_ctx_t *ctx, int32_t val, ig_mount_fn fn, void *ud) {
    ig_builder_switch_add(ctx, val, false, fn, ud);
}

void ig_builder_switch_default(ig_ctx_t *ctx, ig_mount_fn fn, void *ud) {
    ig_builder_switch_add(ctx, 0, true, fn, ud);
}

void ig_builder_switch_end(ig_ctx_t *ctx) {
    if (!ctx) return;
    ctx->build_last = ig_switch(ctx, ig_builder_parent(ctx), ctx->sw_key_sig,
                                 ctx->sw_cases, ctx->sw_case_count);
    ctx->sw_case_count = 0u;
}
