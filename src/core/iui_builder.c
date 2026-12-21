#include "iui_internal.h"

#include <math.h>
#include <stdio.h>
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
    iui_node_set_layout(ctx, node, &li);
    if (spec->layout.portal_root) iui_node_set_portal_root(ctx, node, true);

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
    st.inner_rim        = spec->style.inner_rim;
    st.tactile_sheen    = spec->style.tactile_sheen;
    st.backdrop_blur_px = spec->style.backdrop_blur;
    st.glass_crystal    = spec->style.glass_crystal;
    st.glass_bevel_px   = spec->style.glass_bevel_px;
    if (spec->style.opacity > 0.0f) st.opacity = spec->style.opacity;
    st.z_index          = spec->style.z_index;
    if (spec->layout.cursor != IUI_CURSOR_INHERIT) st.cursor = spec->layout.cursor;
    iui_node_set_style(ctx, node, &st);

    if (!iui_sig_is_null(spec->style.bg_sig))      iui_bind_bg_color(ctx, node, spec->style.bg_sig);
    if (!iui_sig_is_null(spec->style.opacity_sig)) iui_bind_opacity(ctx, node, spec->style.opacity_sig);
    if (!iui_sig_is_null(spec->style.visible_sig)) iui_bind_visible(ctx, node, spec->style.visible_sig);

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
        li.show_from_bp   = spec->show_from_bp;
        li.show_until_bp  = spec->show_until_bp;
        li.stack_below_bp = spec->stack_below_bp;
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
        li.show_from_bp  = spec->show_from_bp;
        li.show_until_bp = spec->show_until_bp;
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
    li.auto_gutter   = !(spec && spec->no_auto_gutter);
    /* Automatic gutter reserves scrollbar space when overflowing; user pad applies cleanly */
    if (spec) li.pad = spec->pad;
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
    st.border_w         = 0.0f;
    st.border_tok       = IUI_TOK_NONE;
    st.radius           = iui_radii_all(ctx->tokens.rad_lg);
    st.elev             = (spec && spec->elev != IUI_ELEV_0) ? spec->elev : IUI_ELEV_1;
    st.inner_rim        = (spec && spec->inner_rim < 0.0f) ? 0.0f
                        : ((spec && spec->inner_rim > 0.0f) ? spec->inner_rim : 0.145f);
    st.backdrop_blur_px = spec ? spec->backdrop_blur : 0.0f;
    st.glass_crystal    = spec ? spec->glass_crystal : false;
    st.glass_bevel_px   = spec ? spec->glass_bevel_px : 0.0f;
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
                .layout = { .pad = iui_pad_xy_rem(0.45f, 0.16f), .align_x = IUI_CENTER, .align_y = IUI_CENTER },
                .style  = { .bg_tok = IUI_TOK_SURFACE_TINTED, .border_tok = IUI_TOK_NONE,
                            .border_w = 0.0f, .radius_rem = 0.22f }
            });
            iui_builder_push(ctx, b);
            iui_build_text(ctx, spec->badge, &(iui_text_t){
                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .non_selectable = true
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
    uint32_t idx = 0u;
    if (iui_node_resolve(ctx, node, &idx)) {
        if (spec && spec->monospace) {
            iui_node_content_t *c = iui_node_content_ensure(ctx, idx);
            if (c) c->monospace = true;
        }
        if (spec && spec->no_shrink) ctx->nodes.layout_hot[idx].flex_shrink = 0.0f;
        if (spec && (spec->show_from_bp || spec->show_until_bp)) {
            ctx->nodes.layout_hot[idx].show_from_bp  = spec->show_from_bp;
            ctx->nodes.layout_hot[idx].show_until_bp = spec->show_until_bp;
        }
    }
    if (spec && spec->non_selectable) {
        iui_node_set_text_selectable(ctx, node, false);
    } else if (spec && spec->selectable) {
        iui_node_set_text_selectable(ctx, node, true);
    }
    if (spec && spec->fixed_box) {
        iui_node_set_text_fixed_box(ctx, node, true);
    }
    if (spec && spec->overflow != IUI_TEXT_OVERFLOW_DEFAULT) {
        iui_node_set_text_overflow(ctx, node, spec->overflow);
    }
    if (spec && spec->align != IUI_TEXT_LEFT) {
        iui_node_set_text_align(ctx, node, spec->align);
    }
    if (spec && !iui_sig_is_null(spec->fg_sig)) {
        iui_bind_fg_color(ctx, node, spec->fg_sig);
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

static iui_color_tok_t iui_btn_tone_fg(iui_tone_t tone, iui_color_tok_t fallback) {
    switch (tone) {
        case IUI_TONE_ACCENT:  return IUI_TOK_ACCENT_FG;
        case IUI_TONE_SUCCESS: return IUI_TOK_SUCCESS_FG;
        case IUI_TONE_WARNING: return IUI_TOK_WARNING_FG;
        case IUI_TONE_DANGER:  return IUI_TOK_DANGER_FG;
        case IUI_TONE_MUTED:   return IUI_TOK_FG_SECONDARY;
        case IUI_TONE_DEFAULT:
        default:               return fallback;
    }
}

static void iui_btn_resolve_visual(iui_btn_variant_t var, iui_tone_t tone,
                                   iui_bg_kind_t *out_bg_kind, iui_color_tok_t *out_bg_tok,
                                   float *out_border_w, iui_color_tok_t *out_border_tok,
                                   iui_color_tok_t *out_fg_tok) {
    *out_bg_kind    = IUI_BG_NONE;
    *out_bg_tok     = IUI_TOK_NONE;
    *out_border_w   = 0.0f;
    *out_border_tok = IUI_TOK_NONE;
    *out_fg_tok     = IUI_TOK_FG_PRIMARY;

    if (var == IUI_BTN_SOLID) {
        *out_bg_kind = IUI_BG_SOLID;
        if (tone == IUI_TONE_DANGER) {
            *out_bg_tok = IUI_TOK_DANGER_BG;
            *out_fg_tok = IUI_TOK_DANGER_ON;
        } else {
            /* Stonebreak Core Monochrome High-Contrast Primary Action */
            *out_bg_tok = IUI_TOK_FG_PRIMARY;
            *out_fg_tok = IUI_TOK_SURFACE_BASE;
        }
    } else if (var == IUI_BTN_TINTED) {
        *out_bg_kind    = IUI_BG_SOLID;
        *out_bg_tok     = IUI_TOK_SURFACE_TINTED;
        *out_border_w   = 0.0f;
        *out_border_tok = IUI_TOK_NONE;
        *out_fg_tok     = iui_btn_tone_fg(tone, IUI_TOK_ACCENT_FG);
    } else if (var == IUI_BTN_DANGER) {
        *out_bg_kind = IUI_BG_SOLID;
        *out_bg_tok  = IUI_TOK_DANGER_BG;
        *out_fg_tok  = IUI_TOK_DANGER_ON;
    } else if (var == IUI_BTN_SURFACE) {
        /* Stonebreak Core Quiet Borderless Stepped Tonal Button */
        *out_bg_kind    = IUI_BG_SOLID;
        *out_bg_tok     = IUI_TOK_SURFACE_ELEVATED;
        *out_border_w   = 0.0f;
        *out_border_tok = IUI_TOK_NONE;
        *out_fg_tok     = iui_btn_tone_fg(tone, IUI_TOK_FG_PRIMARY);
    } else if (var == IUI_BTN_OUTLINE) {
        *out_bg_kind    = IUI_BG_NONE;
        *out_border_w   = 1.0f;
        *out_border_tok = IUI_TOK_BORDER_SUBTLE;
        *out_fg_tok     = iui_btn_tone_fg(tone, IUI_TOK_ACCENT_FG);
    } else {
        *out_bg_kind = IUI_BG_NONE;
        *out_fg_tok  = iui_btn_tone_fg(tone, IUI_TOK_FG_PRIMARY);
    }
}

typedef struct {
    iui_node_t        btn;
    iui_node_t        icon_node;
    iui_node_t        text_node;
    iui_btn_variant_t variant;
    iui_sig_t         disabled_sig;
    iui_sig_t         tone_sig;
    iui_ev_fn         on_click;
    void             *ud;
} iui_btn_rt_t;

static void iui_btn_resolve_tactile(iui_btn_variant_t var, bool disabled,
                                    iui_elev_t *out_elev, float *out_rim, bool *out_sheen) {
    if (disabled || var == IUI_BTN_GHOST || var == IUI_BTN_OUTLINE) {
        *out_elev  = IUI_ELEV_0;
        *out_rim   = 0.0f;
        *out_sheen = false;
    } else if (var == IUI_BTN_SURFACE) {
        *out_elev  = IUI_ELEV_1;
        *out_rim   = 0.19f;
        *out_sheen = true;
    } else if (var == IUI_BTN_TINTED) {
        *out_elev  = IUI_ELEV_1;
        *out_rim   = 0.18f;
        *out_sheen = true;
    } else if (var == IUI_BTN_DANGER) {
        /* Danger solid action: crisp curved top specular rim + grounded contact shadow */
        *out_elev  = IUI_ELEV_1;
        *out_rim   = 0.26f;
        *out_sheen = true;
    } else {
        /* IUI_BTN_SOLID: crisp top catch-light + grounded contact shadow */
        *out_elev  = IUI_ELEV_1;
        *out_rim   = 0.22f;
        *out_sheen = true;
    }
}

static void iui_btn_sync_disabled(iui_ctx_t *ctx, void *ud) {
    iui_btn_rt_t *rt = (iui_btn_rt_t *)ud;
    bool dis = iui_sig_get_bool(ctx, rt->disabled_sig);
    uint32_t idx = 0u;
    if (iui_node_resolve(ctx, rt->btn, &idx)) {
        iui_elev_t elev;
        float rim;
        bool sheen;
        iui_btn_resolve_tactile(rt->variant, dis, &elev, &rim, &sheen);
        ctx->nodes.style_hot[idx].opacity     = dis ? 0.55f : 1.0f;
        ctx->nodes.style_hot[idx].cursor      = (uint8_t)(dis ? IUI_CURSOR_NOT_ALLOWED : IUI_CURSOR_POINTER);
        ctx->nodes.style_hot[idx].elev        = (uint8_t)elev;
        ctx->nodes.style_hot[idx].inner_rim_q = (rim > 0.0f)
                                              ? (uint8_t)(iui_clampf(rim, 0.0f, 1.0f) * 255.0f + 0.5f)
                                              : 0u;
        if (sheen) ctx->nodes.style_hot[idx].flags |= IUI_SH_TACTILE_SHEEN;
        else       ctx->nodes.style_hot[idx].flags &= (uint8_t)~IUI_SH_TACTILE_SHEEN;
        iui_node_mark_dirty(ctx, rt->btn, IUI_DIRTY_PAINT);
    }
    iui_a11y_set_states(ctx, rt->btn, IUI_A11Y_STATE_DISABLED, dis);
    iui_a11y_set_states(ctx, rt->btn, IUI_A11Y_STATE_FOCUSABLE, !dis);
}

static void iui_btn_sync_tone(iui_ctx_t *ctx, void *ud) {
    iui_btn_rt_t *rt = (iui_btn_rt_t *)ud;
    iui_tone_t tone = (iui_tone_t)iui_sig_get_i32(ctx, rt->tone_sig);
    iui_bg_kind_t bgk;
    iui_color_tok_t bgt, bdt, fgt;
    float bdw;
    iui_btn_resolve_visual(rt->variant, tone, &bgk, &bgt, &bdw, &bdt, &fgt);
    uint32_t idx = 0u;
    if (iui_node_resolve(ctx, rt->btn, &idx)) {
        ctx->nodes.style_hot[idx].bg_kind    = (uint8_t)bgk;
        ctx->nodes.style_hot[idx].bg_tok     = (uint8_t)bgt;
        ctx->nodes.style_hot[idx].border_w   = bdw;
        ctx->nodes.style_hot[idx].border_tok = (uint8_t)bdt;
        iui_node_mark_dirty(ctx, rt->btn, IUI_DIRTY_PAINT);
    }
    if (!iui_node_is_null(rt->icon_node)) iui_node_set_fg_tok(ctx, rt->icon_node, fgt);
    if (!iui_node_is_null(rt->text_node)) iui_node_set_fg_tok(ctx, rt->text_node, fgt);
}

static void iui_btn_guarded_click(iui_ev_t *ev, void *ud) {
    iui_btn_rt_t *rt = (iui_btn_rt_t *)ud;
    if (!rt || !rt->on_click) return;
    if (!iui_sig_is_null(rt->disabled_sig) && iui_sig_get_bool(ev->ctx, rt->disabled_sig)) return;
    rt->on_click(ev, rt->ud);
}

iui_node_t iui_build_button(iui_ctx_t *ctx, const iui_btn_t *spec) {
    iui_node_t node = iui_attach_new(ctx, IUI_NODE_BOX);
    if (iui_node_is_null(node)) return node;

    iui_btn_variant_t var  = spec ? spec->variant : IUI_BTN_SURFACE;
    iui_tone_t        tone = spec ? spec->tone : IUI_TONE_DEFAULT;
    bool has_dis_sig   = (spec && !iui_sig_is_null(spec->disabled_sig));
    bool has_label_sig = (spec && !iui_sig_is_null(spec->label_sig));
    bool has_tone_sig  = (spec && !iui_sig_is_null(spec->tone_sig));
    bool init_disabled = (spec && spec->disabled) || (has_dis_sig && iui_sig_get_bool(ctx, spec->disabled_sig));

    iui_layout_in_t li = iui_layout_in_default();
    li.dir         = IUI_DIR_ROW;
    li.justify     = IUI_CENTER;
    li.align_items = IUI_CENTER;
    li.gap_x       = iui_rem(0.45f);
    li.pad         = iui_pad_xy_rem(0.90f, 0.45f);
    li.min_w       = iui_rem(2.35f);
    li.min_h       = iui_rem(2.35f); /* WCAG 2.5.8 >= 24px target size */
    if (spec) {
        li.show_from_bp  = spec->show_from_bp;
        li.show_until_bp = spec->show_until_bp;
    }
    iui_node_set_layout(ctx, node, &li);

    iui_style_t st = iui_style_default();
    st.radius   = iui_radii_all(ctx->tokens.rad_sm);
    st.cursor   = init_disabled ? IUI_CURSOR_NOT_ALLOWED : IUI_CURSOR_POINTER;
    st.opacity  = init_disabled ? 0.55f : 1.0f;

    iui_color_tok_t fg_tok = IUI_TOK_FG_PRIMARY;
    iui_btn_resolve_visual(var, tone, &st.bg_kind, &st.bg_tok, &st.border_w, &st.border_tok, &fg_tok);
    iui_btn_resolve_tactile(var, init_disabled, &st.elev, &st.inner_rim, &st.tactile_sheen);
    iui_node_set_style(ctx, node, &st);

    iui_a11y_set_role(ctx, node, IUI_A11Y_ROLE_BUTTON);
    iui_a11y_set_states(ctx, node, IUI_A11Y_STATE_FOCUSABLE, !init_disabled);
    if (init_disabled) iui_a11y_set_states(ctx, node, IUI_A11Y_STATE_DISABLED, true);
    if (spec && spec->a11y_label) iui_a11y_set_label(ctx, node, spec->a11y_label);
    else if (spec && spec->label) iui_a11y_set_label(ctx, node, spec->label);

    iui_node_t icon_node = IUI_NODE_NULL;
    iui_node_t text_node = IUI_NODE_NULL;
    iui_builder_push(ctx, node);
    if (spec && spec->icon != IUI_ICON_NONE) {
        icon_node = iui_build_icon(ctx, spec->icon, &(iui_icon_spec_t){ .size_rem = 1.05f, .fg_tok = fg_tok });
    }
    if (has_label_sig) {
        text_node = iui_build_text_bind(ctx, spec->label_sig, &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = fg_tok, .wrap = true });
    } else if (spec && spec->label && spec->label[0]) {
        text_node = iui_build_text(ctx, spec->label, &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = fg_tok, .wrap = true });
    }
    iui_builder_pop(ctx);

    if (has_dis_sig || has_tone_sig) {
        iui_btn_rt_t *rt = (iui_btn_rt_t *)iui_scope_alloc(ctx, sizeof(iui_btn_rt_t));
        if (rt) {
            rt->btn          = node;
            rt->icon_node    = icon_node;
            rt->text_node    = text_node;
            rt->variant      = var;
            rt->disabled_sig = spec->disabled_sig;
            rt->tone_sig     = spec->tone_sig;
            rt->on_click     = spec->on_click;
            rt->ud           = spec->ud;
            if (has_dis_sig)  iui_effect_create(ctx, iui_btn_sync_disabled, rt);
            if (has_tone_sig) iui_effect_create(ctx, iui_btn_sync_tone, rt);
            if (spec->on_click && !spec->disabled) {
                iui_node_on(ctx, node, IUI_EV_CLICK, false, iui_btn_guarded_click, rt);
            }
        }
    } else if (spec && spec->on_click && !spec->disabled) {
        iui_node_on(ctx, node, IUI_EV_CLICK, false, spec->on_click, spec->ud);
    }
    ctx->build_last = node;
    return node;
}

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
} iui_slider_rt_t;

static void iui_slider_free(void *ud) {
    iui_slider_rt_t *s = (iui_slider_rt_t *)ud;
    if (!s) return;
    iui_alloc_t a = s->alloc;
    iui_mem_free(&a, s);
}

static void iui_slider_fmt_val(float v, float min_v, float max_v, float step, char *out, size_t cap) {
    if (!out || cap == 0u) return;
    if (fabsf(min_v) < 1e-4f && fabsf(max_v - 1.0f) < 1e-4f) {
        int pct = (int)floorf(v * 100.0f + 0.5f);
        snprintf(out, cap, "%d%%", pct);
    } else if (step >= 0.99f || (max_v - min_v) >= 6.0f) {
        int iv = (int)floorf(v + (v >= 0.0f ? 0.5f : -0.5f));
        snprintf(out, cap, "%d", iv);
    } else if (step >= 0.09f) {
        snprintf(out, cap, "%.1f", (double)v);
    } else {
        snprintf(out, cap, "%.2f", (double)v);
    }
}

static void iui_slider_sync_thumb_visual(iui_ctx_t *ctx, iui_slider_rt_t *s) {
    uint32_t tidx = 0u;
    if (!ctx || !s || !iui_node_resolve(ctx, s->thumb, &tidx)) return;
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!tok) return;

    iui_style_t st = *iui_node_get_style(ctx, s->thumb);
    st.bg_kind         = IUI_BG_SOLID;
    st.bg_tok          = IUI_TOK_NONE;
    st.border_tok      = IUI_TOK_NONE;
    st.use_paint_slide = true;
    st.paint_slide_x   = s->norm;
    st.paint_slide_y   = 0.0f;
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

static void iui_slider_sync_fill(iui_ctx_t *ctx, void *ud) {
    iui_slider_rt_t *s = (iui_slider_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    float v = iui_sig_get_f32(ctx, s->val_sig);
    if (!s->has_last || fabsf(v - s->last_v) > 1e-6f) {
        s->has_last = true;
        s->last_v   = v;
        float norm = (s->max_v > s->min_v) ? iui_clampf((v - s->min_v) / (s->max_v - s->min_v), 0.0f, 1.0f) : 0.0f;
        s->norm = norm;
        /* Pure paint-only fill bar modulation: 0 layout passes, 100% resize-proof! */
        uint32_t fidx = 0u;
        if (iui_node_resolve(ctx, s->fill, &fidx)) {
            iui_style_t fst = *iui_node_get_style(ctx, s->fill);
            fst.use_paint_frac    = true;
            fst.paint_from_bottom = false;
            fst.paint_w_frac      = norm;
            fst.paint_h_frac      = 1.0f;
            iui_node_set_style(ctx, s->fill, &fst);
        }
        if (iui_node_is_alive(ctx, s->val_txt)) {
            char buf[32];
            iui_slider_fmt_val(v, s->min_v, s->max_v, s->step, buf, sizeof(buf));
            iui_node_set_text_paint_only(ctx, s->val_txt, buf);
        }
        iui_a11y_set_value_range(ctx, s->track, v, s->min_v, s->max_v);
    }
    iui_slider_sync_thumb_visual(ctx, s);
}

static void iui_slider_apply_x(iui_ev_t *ev, iui_slider_rt_t *s) {
    iui_rect_t r = iui_node_rect(ev->ctx, s->track);
    if (r.w <= 1.0f) return;
    float thumb_r = 0.48f * ev->ctx->tokens.rem_px;
    float usable  = r.w - 2.0f * thumb_r;
    float norm;
    if (usable > 4.0f) {
        norm = iui_clampf((ev->x - (r.x + thumb_r)) / usable, 0.0f, 1.0f);
    } else {
        norm = iui_clampf((ev->x - r.x) / r.w, 0.0f, 1.0f);
    }
    float raw = s->min_v + norm * (s->max_v - s->min_v);
    iui_sig_set_f32(ev->ctx, s->val_sig, iui_clampf(raw, s->min_v, s->max_v));
}

static void iui_slider_on_enter(iui_ev_t *ev, void *ud) {
    iui_slider_rt_t *s = (iui_slider_rt_t *)ud;
    s->hovered = true;
    iui_slider_sync_thumb_visual(ev->ctx, s);
}

static void iui_slider_on_leave(iui_ev_t *ev, void *ud) {
    iui_slider_rt_t *s = (iui_slider_rt_t *)ud;
    s->hovered = false;
    iui_slider_sync_thumb_visual(ev->ctx, s);
}

static void iui_slider_on_down(iui_ev_t *ev, void *ud) {
    iui_slider_rt_t *s = (iui_slider_rt_t *)ud;
    s->dragging = true;
    iui_pointer_capture(ev->ctx, s->track);
    iui_slider_sync_thumb_visual(ev->ctx, s);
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
    if (s->dragging) {
        s->dragging = false;
        iui_slider_sync_thumb_visual(ev->ctx, s);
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
    iui_node_t wrap = iui_build_col(ctx, &(iui_col_t){ .gap = iui_rem(0.25f), .w = iui_pct(100.0f) });
    if (iui_node_is_null(wrap)) return wrap;

    iui_node_t val_txt = IUI_NODE_NULL;
    iui_builder_push(ctx, wrap);
    if (spec && spec->label) {
        iui_node_t hdr = iui_build_row(ctx, &(iui_row_t){
            .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
            .gap = iui_rem(0.50f), .w = iui_pct(100.0f),
        });
        iui_builder_push(ctx, hdr);
        iui_node_t lbl = iui_build_text(ctx, spec->label, &(iui_text_t){
            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
        });
        {
            uint32_t lidx = 0u;
            if (iui_node_resolve(ctx, lbl, &lidx)) {
                iui_lh_set_w(&ctx->nodes.layout_hot[lidx], iui_grow(1.0f));
                ctx->nodes.layout_hot[lidx].flex_grow = 1.0f;
            }
        }
        val_txt = iui_build_text(ctx, "", &(iui_text_t){
            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY,
            .monospace = true, .no_shrink = true, .fixed_box = true,
        });
        {
            uint32_t vidx = 0u;
            if (iui_node_resolve(ctx, val_txt, &vidx)) {
                iui_layout_ext_t *vlx = iui_node_layout_ext_ensure(ctx, vidx);
                if (vlx) vlx->min_w = iui_rem(3.5f);
            }
        }
        iui_builder_pop(ctx);
    }

    /* Full >= 24px WCAG hit target with transparent background */
    iui_node_t track = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_ROW, .w = iui_pct(100.0f), .h = iui_rem(2.15f),
                    .min_h = iui_rem(2.15f), .align_y = IUI_CENTER },
        .style  = { .bg_tok = IUI_TOK_NONE, .radius_rem = 0.50f },
        .role       = IUI_A11Y_ROLE_SLIDER,
        .a11y_label = (spec && spec->label) ? spec->label : "Slider"
    });
    {
        uint32_t tidx = 0u;
        if (iui_node_resolve(ctx, track, &tidx)) ctx->nodes.style_hot[tidx].cursor = (uint8_t)IUI_CURSOR_POINTER;
    }
    iui_a11y_set_states(ctx, track, IUI_A11Y_STATE_FOCUSABLE, true);

    iui_builder_push(ctx, track);
    /* 1. Substantial pill rail + solid cyan fill modulated paint-only via use_paint_frac (0 layout passes!) */
    iui_node_t rail = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_ROW, .w = iui_pct(100.0f), .h = iui_rem(0.38f),
                    .align_y = IUI_CENTER, .clip_overflow = true },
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

    /* 2. Out-of-flow lane with solid cyan thumb positioned paint-only via paint_slide_x (0 layout passes!) */
    iui_node_t lane = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_ROW, .w = iui_pct(100.0f), .h = iui_pct(100.0f),
                    .align_x = IUI_START, .align_y = IUI_CENTER },
        .style  = { .z_index = 2 },
    });
    {
        uint32_t lane_idx = 0u;
        if (iui_node_resolve(ctx, lane, &lane_idx)) {
            ctx->nodes.layout_hot[lane_idx].pos = (uint8_t)IUI_POS_ABSOLUTE;
            iui_layout_ext_t *llx = iui_node_layout_ext_ensure(ctx, lane_idx);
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
    iui_builder_pop(ctx);

    if (spec && !iui_sig_is_null(spec->value)) {
        iui_slider_rt_t *rt = (iui_slider_rt_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_slider_rt_t));
        if (rt) {
            rt->alloc   = ctx->alloc;
            rt->track   = track;
            rt->fill    = fill;
            rt->thumb   = thumb;
            rt->val_txt = val_txt;
            rt->val_sig = spec->value;
            rt->min_v   = spec->min_val;
            rt->max_v   = (spec->max_val > spec->min_val) ? spec->max_val : 1.0f;
            rt->step    = spec->step > 0.0f ? spec->step : (rt->max_v - rt->min_v) * 0.05f;
            iui_on_cleanup(ctx, iui_slider_free, rt);
            iui_effect_create(ctx, iui_slider_sync_fill, rt);
            iui_node_on(ctx, track, IUI_EV_POINTER_ENTER, false, iui_slider_on_enter, rt);
            iui_node_on(ctx, track, IUI_EV_POINTER_LEAVE, false, iui_slider_on_leave, rt);
            iui_node_on(ctx, track, IUI_EV_POINTER_DOWN,  false, iui_slider_on_down,  rt);
            iui_node_on(ctx, track, IUI_EV_POINTER_MOVE,  false, iui_slider_on_move,  rt);
            iui_node_on(ctx, track, IUI_EV_POINTER_UP,    false, iui_slider_on_up,    rt);
            iui_node_on(ctx, track, IUI_EV_KEY_DOWN,      false, iui_slider_on_key,   rt);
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
    if (spec && (spec->show_from_bp || spec->show_until_bp)) {
        uint32_t idx = 0u;
        if (iui_node_resolve(ctx, node, &idx)) {
            ctx->nodes.layout_hot[idx].show_from_bp  = spec->show_from_bp;
            ctx->nodes.layout_hot[idx].show_until_bp = spec->show_until_bp;
        }
    }
    uint32_t iidx = 0u;
    if (iui_node_resolve(ctx, node, &iidx)) ctx->nodes.layout_hot[iidx].flex_shrink = 0.0f;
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
