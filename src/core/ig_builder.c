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
    li.dir   = spec->dir ? spec->dir : IG_DIR_COL;
    li.wrap  = spec->wrap;
    li.pad   = spec->pad;
    li.margin = spec->margin;
    li.pos    = spec->pos;
    li.inset  = spec->inset;
    li.aspect_ratio = spec->aspect_ratio;
    li.gap_x = spec->gap;
    li.gap_y = spec->gap;
    if (li.dir == IG_DIR_ROW || li.dir == IG_DIR_ROW_REV) {
        if (spec->align_x) li.justify     = spec->align_x;
        if (spec->align_y) li.align_items = spec->align_y;
    } else {
        if (spec->align_y) li.justify     = spec->align_y;
        if (spec->align_x) li.align_items = spec->align_x;
    }
    if (spec->fill) {
        li.width     = ig_grow(1.0f);
        li.height    = ig_grow(1.0f);
        li.flex_grow = 1.0f;
    }
    if (ig_len_unit(spec->w) != IG_LEN_AUTO) li.width  = spec->w;
    if (ig_len_unit(spec->h) != IG_LEN_AUTO) li.height = spec->h;
    li.min_w = spec->min_w;
    li.max_w = spec->max_w;
    li.min_h = spec->min_h;
    li.max_h = spec->max_h;
    li.scroll_x       = spec->scroll_x;
    li.scroll_y       = spec->scroll_y;
    li.clip_overflow  = spec->clip_overflow;
    li.auto_gutter    = spec->auto_gutter;
    li.show_from_bp   = spec->show_from_bp;
    li.show_until_bp  = spec->show_until_bp;
    li.stack_below_bp = spec->stack_below_bp;
    if (spec->no_shrink) {
        li.flex_shrink = 0.0f;
    } else if (spec->flex_shrink_set || spec->flex_shrink > 0.0f) {
        li.flex_shrink = spec->flex_shrink;
    }
    ig_node_set_layout_core_(ctx, node, &li);
    if (spec->portal_root) ig_node_set_portal_root(ctx, node, true);

    ig_style_t st = ig_style_default();
    if (spec->bg_tok != IG_TOK_NONE) {
        st.bg_kind = IG_BG_SOLID;
        st.bg_tok  = spec->bg_tok;
    } else if (spec->bg_color.a > 0.0f) {
        st.bg_kind  = IG_BG_SOLID;
        st.bg_color = spec->bg_color;
    }
    st.border_tok       = spec->border_tok;
    st.border_w         = spec->border_w;
    if (spec->radius_rem > 0.0f) {
        st.radius = ig_radii_all(spec->radius_rem * ctx->tokens.rem_px);
    }
    st.elev             = spec->elev;
    st.inner_rim        = spec->inner_rim;
    st.tactile_sheen    = spec->tactile_sheen;
    st.backdrop_blur_px = spec->backdrop_blur;
    st.glass_crystal    = spec->glass_crystal;
    st.glass_bevel_px   = spec->glass_bevel_px;
    if (spec->opacity > 0.0f) st.opacity = spec->opacity;
    st.z_index          = spec->z_index;
    st.pointer_events   = spec->pointer_events;
    if (spec->cursor != IG_CURSOR_INHERIT) st.cursor = spec->cursor;
    ig_node_set_style(ctx, node, &st);

    if (spec->role != IG_A11Y_ROLE_NONE)  ig_a11y_set_role(ctx, node, spec->role);
    if (spec->a11y_label)                 ig_a11y_set_label(ctx, node, spec->a11y_label);
    if (spec->user_id)                    ig_node_set_user_id(ctx, node, spec->user_id);
    return node;
}

void ig_build_attach_box_ext_(ig_ctx_t *ctx, ig_node_t node, const ig_box_t *spec) {
    if (!ctx || !spec || ig_node_is_null(node)) return;
    if (spec->heading_level >= 1u && spec->heading_level <= 6u) {
        ig_a11y_set_role(ctx, node, IG_A11Y_ROLE_HEADING);
        ig_a11y_set_heading_level(ctx, node, spec->heading_level);
    }
    if (!ig_sig_is_null(spec->bg_sig))      ig_bind_bg_color(ctx, node, spec->bg_sig);
    if (!ig_sig_is_null(spec->opacity_sig)) ig_bind_opacity(ctx, node, spec->opacity_sig);
    if (!ig_sig_is_null(spec->visible_sig)) ig_bind_visible(ctx, node, spec->visible_sig);
    if (!ig_sig_is_null(spec->accent_sig))  ig_bind_accent(ctx, node, spec->accent_sig);
    else if (spec->has_accent)              ig_node_set_accent(ctx, node, &spec->accent_color);
}

ig_node_t (ig_build_box)(ig_ctx_t *ctx, const ig_box_t *spec) {
    return ig_build_box_core_(ctx, spec, false);
}

ig_node_t ig_build_box_push_(ig_ctx_t *ctx, const ig_box_t *spec) {
    ig_node_t node = ig_build_box_plain_(ctx, spec);
    ig_builder_push(ctx, node);
    return node;
}

ig_node_t ig_build_box_fast_(ig_ctx_t *ctx, uint64_t wh, uint64_t pad_xy, int32_t gap_raw,
                             uint64_t flags, float radius_rem, float border_w) {
    ig_box_t s;
    memset(&s, 0, sizeof(s));
    s.w.raw          = (int32_t)(uint32_t)wh;
    s.h.raw          = (int32_t)(uint32_t)(wh >> 32);
    s.pad.left.raw   = (int32_t)(uint32_t)pad_xy;
    s.pad.right.raw  = s.pad.left.raw;
    s.pad.top.raw    = (int32_t)(uint32_t)(pad_xy >> 32);
    s.pad.bottom.raw = s.pad.top.raw;
    s.gap.raw        = gap_raw;
    s.border_w       = border_w;
    s.radius_rem     = radius_rem;
    s.dir            = (ig_flex_dir_t)(uint8_t)flags;
    s.align_x        = (ig_align_t)(uint8_t)(flags >> 8);
    s.align_y        = (ig_align_t)(uint8_t)(flags >> 16);
    s.bg_tok         = (ig_color_tok_t)(uint8_t)(flags >> 24);
    s.border_tok     = (ig_color_tok_t)(uint8_t)(flags >> 32);
    s.elev           = (ig_elev_t)(uint8_t)(flags >> 40);
    s.fill           = (flags & (1ull << 48)) != 0u;
    s.wrap           = (flags & (1ull << 49)) != 0u;
    s.scroll_x       = (flags & (1ull << 50)) != 0u;
    s.scroll_y       = (flags & (1ull << 51)) != 0u;
    s.clip_overflow  = (flags & (1ull << 52)) != 0u;
    s.auto_gutter    = (flags & (1ull << 53)) != 0u;
    s.no_shrink      = (flags & (1ull << 54)) != 0u;
    ig_node_t node   = ig_build_box_plain_(ctx, &s);
    if ((flags & (1ull << 55)) != 0u) ig_builder_push(ctx, node);
    return node;
}

ig_node_t ig_build_divider(ig_ctx_t *ctx) {
    static const ig_box_t k_div = {
        .w = IG_PCT_CONST(100.0f), .h = IG_PX_CONST(1.0f),
        .bg_tok = IG_TOK_BORDER_SUBTLE, .opacity = 0.70f,
    };
    return ig_build_box_plain_(ctx, &k_div);
}

ig_node_t ig_comp_begin_(ig_ctx_t *ctx) {
    if (!ctx) return IG_NODE_NULL;
    ig_node_t par = ig_builder_parent(ctx);
    return ig_node_is_null(par) ? IG_NODE_NULL : ig_node_last_child(ctx, par);
}

ig_node_t ig_comp_end_(ig_ctx_t *ctx, ig_node_t prev_last_child) {
    if (!ctx) return IG_NODE_NULL;
    ig_node_t par = ig_builder_parent(ctx);
    if (ig_node_is_null(par)) return IG_NODE_NULL;
    ig_node_t root = ig_node_is_null(prev_last_child)
                   ? ig_node_first_child(ctx, par)
                   : ig_node_next_sibling(ctx, prev_last_child);
    if (!ig_node_is_null(root)) ctx->build_last = root;
    return root;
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
        li.wrap  = spec->wrap;
        if (spec->align_x) li.justify     = spec->align_x;
        if (spec->align_y) li.align_items = spec->align_y;
        if (spec->fill) { li.width = ig_grow(1.0f); li.flex_grow = 1.0f; }
        if (ig_len_unit(spec->w) != IG_LEN_AUTO) li.width  = spec->w;
        if (ig_len_unit(spec->h) != IG_LEN_AUTO) li.height = spec->h;
        li.show_from_bp   = spec->show_from_bp;
        li.show_until_bp  = spec->show_until_bp;
        li.stack_below_bp = spec->stack_below_bp;
    }
    ig_node_set_layout_core_(ctx, node, &li);
    if (spec) {
        if (spec->z_index != 0) ig_node_set_z_index(ctx, node, spec->z_index);
        if (spec->pointer_events != IG_PE_AUTO) ig_node_set_pointer_events(ctx, node, spec->pointer_events);
        if (spec->role != IG_A11Y_ROLE_NONE) ig_a11y_set_role(ctx, node, spec->role);
        if (spec->a11y_label)                ig_a11y_set_label(ctx, node, spec->a11y_label);
    }
    return node;
}

ig_node_t (ig_build_row)(ig_ctx_t *ctx, const ig_row_t *spec) {
    return ig_build_row_dispatch_(ctx, spec);
}

ig_node_t ig_build_row_push_(ig_ctx_t *ctx, const ig_row_t *spec) {
    ig_node_t node = ig_build_row_plain_(ctx, spec);
    ig_builder_push(ctx, node);
    return node;
}

ig_node_t ig_build_col_plain_(ig_ctx_t *ctx, const ig_col_t *spec) {
    ig_node_t node = ig_attach_new(ctx, IG_NODE_BOX);
    ig_layout_in_t li = ig_layout_in_default();
    li.dir = IG_DIR_COL;
    if (spec) {
        li.gap_x = spec->gap;
        li.gap_y = spec->gap;
        li.pad   = spec->pad;
        if (spec->align_y) li.justify     = spec->align_y;
        if (spec->align_x) li.align_items = spec->align_x;
        if (spec->fill) { li.width = ig_grow(1.0f); li.height = ig_grow(1.0f); li.flex_grow = 1.0f; }
        if (ig_len_unit(spec->w) != IG_LEN_AUTO) li.width  = spec->w;
        if (ig_len_unit(spec->h) != IG_LEN_AUTO) li.height = spec->h;
        li.show_from_bp  = spec->show_from_bp;
        li.show_until_bp = spec->show_until_bp;
    }
    ig_node_set_layout_core_(ctx, node, &li);
    if (spec) {
        if (spec->z_index != 0) ig_node_set_z_index(ctx, node, spec->z_index);
        if (spec->pointer_events != IG_PE_AUTO) ig_node_set_pointer_events(ctx, node, spec->pointer_events);
        if (spec->role != IG_A11Y_ROLE_NONE) ig_a11y_set_role(ctx, node, spec->role);
        if (spec->a11y_label)                ig_a11y_set_label(ctx, node, spec->a11y_label);
    }
    return node;
}

ig_node_t (ig_build_col)(ig_ctx_t *ctx, const ig_col_t *spec) {
    return ig_build_col_dispatch_(ctx, spec);
}

ig_node_t ig_build_col_push_(ig_ctx_t *ctx, const ig_col_t *spec) {
    ig_node_t node = ig_build_col_plain_(ctx, spec);
    ig_builder_push(ctx, node);
    return node;
}

ig_node_t ig_build_stack_fast_(ig_ctx_t *ctx, uint64_t wh, uint64_t pad_xy, int32_t gap_raw,
                               uint32_t flags) {
    ig_node_t node;
    if ((flags & (1u << 18)) == 0u) {
        ig_row_t s;
        memset(&s, 0, sizeof(s));
        s.w.raw          = (int32_t)(uint32_t)wh;
        s.h.raw          = (int32_t)(uint32_t)(wh >> 32);
        s.pad.left.raw   = (int32_t)(uint32_t)pad_xy;
        s.pad.right.raw  = s.pad.left.raw;
        s.pad.top.raw    = (int32_t)(uint32_t)(pad_xy >> 32);
        s.pad.bottom.raw = s.pad.top.raw;
        s.gap.raw        = gap_raw;
        s.align_x        = (ig_align_t)(uint8_t)flags;
        s.align_y        = (ig_align_t)(uint8_t)(flags >> 8);
        s.wrap           = (flags & (1u << 16)) != 0u;
        s.fill           = (flags & (1u << 17)) != 0u;
        node             = ig_build_row_plain_(ctx, &s);
    } else {
        ig_col_t s;
        memset(&s, 0, sizeof(s));
        s.w.raw          = (int32_t)(uint32_t)wh;
        s.h.raw          = (int32_t)(uint32_t)(wh >> 32);
        s.pad.left.raw   = (int32_t)(uint32_t)pad_xy;
        s.pad.right.raw  = s.pad.left.raw;
        s.pad.top.raw    = (int32_t)(uint32_t)(pad_xy >> 32);
        s.pad.bottom.raw = s.pad.top.raw;
        s.gap.raw        = gap_raw;
        s.align_x        = (ig_align_t)(uint8_t)flags;
        s.align_y        = (ig_align_t)(uint8_t)(flags >> 8);
        s.fill           = (flags & (1u << 17)) != 0u;
        node             = ig_build_col_plain_(ctx, &s);
    }
    if ((flags & (1u << 19)) != 0u) ig_builder_push(ctx, node);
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
    if (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) li.width  = spec->w;
    if (spec && ig_len_unit(spec->h) != IG_LEN_AUTO) li.height = spec->h;
    ig_node_set_layout(ctx, node, &li);
    return node;
}

ig_node_t ig_build_scroll_push_(ig_ctx_t *ctx, const ig_scroll_t *spec) {
    ig_node_t node = ig_build_scroll(ctx, spec);
    ig_builder_push(ctx, node);
    return node;
}

ig_node_t ig_build_card_plain_(ig_ctx_t *ctx, const ig_card_t *spec) {
    ig_node_t node = ig_attach_new(ctx, IG_NODE_BOX);
    ig_layout_in_t li = ig_layout_in_default();
    li.dir   = IG_DIR_COL;
    li.pad   = ig_pad_rem(1.25f);
    li.gap_y = (spec && ig_len_unit(spec->gap) != IG_LEN_AUTO) ? spec->gap : ig_rem(0.75f);
    li.width = ig_pct(100.0f);
    if (spec && ig_len_unit(spec->max_w) != IG_LEN_AUTO) li.max_w = spec->max_w;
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
        ig_node_t hdr = ig_build_row_plain_(ctx, &(const ig_row_t){
            .gap = ig_rem(0.5f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
            .wrap = true, .w = ig_pct(100.0f)
        });
        ig_builder_push(ctx, hdr);
        if (spec->title) {
            ig_node_t t = ig_build_text_plain_(ctx, spec->title, &(const ig_text_t){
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
            ig_node_t b = ig_build_box_plain_(ctx, &(const ig_box_t){
                .dir = IG_DIR_ROW, .pad = ig_pad_xy_rem(0.26f, 0.12f),
                .align_x = IG_CENTER, .align_y = IG_CENTER, .no_shrink = true,
                .bg_tok = IG_TOK_SURFACE_TINTED, .border_tok = IG_TOK_BORDER_SUBTLE,
                .border_w = 1.0f, .radius_rem = 0.45f, .inner_rim = 0.08f
            });
            ig_builder_push(ctx, b);
            ig_build_text_plain_(ctx, spec->badge, &(const ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .non_selectable = true
            });
            ig_builder_pop(ctx);
        }
        ig_builder_pop(ctx);
        if (spec->subtitle) {
            ig_build_text_plain_(ctx, spec->subtitle, &(const ig_text_t){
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

ig_node_t ig_build_card_push_(ig_ctx_t *ctx, const ig_card_t *spec) {
    ig_node_t node = ig_build_card_plain_(ctx, spec);
    ig_builder_push(ctx, node);
    return node;
}

ig_node_t ig_build_card_fast_(ig_ctx_t *ctx, const char *title, const char *subtitle,
                              const char *badge, uint64_t gap_maxw, uint32_t flags) {
    ig_card_t s;
    memset(&s, 0, sizeof(s));
    s.title     = title;
    s.subtitle  = subtitle;
    s.badge     = badge;
    s.gap.raw   = (int32_t)(uint32_t)gap_maxw;
    s.max_w.raw = (int32_t)(uint32_t)(gap_maxw >> 32);
    s.tone      = (ig_tone_t)(uint8_t)flags;
    s.elev      = (ig_elev_t)(uint8_t)(flags >> 8);
    ig_node_t node = ig_build_card_plain_(ctx, &s);
    if ((flags & (1u << 16)) != 0u) ig_builder_push(ctx, node);
    return node;
}

/* ==================== Leaves & Interactive Primitives ==================== */

ig_node_t ig_build_text_plain_(ig_ctx_t *ctx, const char *str, const ig_text_t *spec) {
    ig_node_t node = ig_attach_new(ctx, IG_NODE_TEXT);
    if (ig_node_is_null(node)) return node;
    ig_type_role_t role   = spec ? spec->role : IG_TYPE_BODY;
    ig_color_tok_t fg_tok = (spec && spec->fg_tok != IG_TOK_NONE)
                           ? spec->fg_tok : IG_TOK_FG_PRIMARY;
    bool wrap             = spec ? spec->wrap : false;
    ig_node_set_text_style(ctx, node, role, fg_tok, ig_rgba(0, 0, 0, 0), wrap);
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
    if (spec) {
        if (spec->fixed_box) ig_node_set_text_fixed_box(ctx, node, true);
        if (spec->align != IG_TEXT_LEFT) ig_node_set_text_align(ctx, node, spec->align);
        if (spec->overflow != IG_TEXT_OVERFLOW_DEFAULT) ig_node_set_text_overflow(ctx, node, spec->overflow);
        if (spec->max_lines > 0u) ig_node_set_text_max_lines(ctx, node, spec->max_lines);
    }
    ig_node_set_text_initial_(ctx, node, str ? str : "");
    return node;
}

void ig_build_attach_text_ov_(ig_ctx_t *ctx, ig_node_t node,
                              ig_text_overflow_t overflow, uint16_t max_lines) {
    if (!ctx || ig_node_is_null(node)) return;
    if (overflow != IG_TEXT_OVERFLOW_DEFAULT) ig_node_set_text_overflow(ctx, node, overflow);
    if (max_lines > 0u)                       ig_node_set_text_max_lines(ctx, node, max_lines);
}

void ig_build_attach_text_ext_(ig_ctx_t *ctx, ig_node_t node, const ig_text_t *spec) {
    if (!ctx || !spec || ig_node_is_null(node)) return;
    if (spec->heading_level >= 1u && spec->heading_level <= 6u) {
        ig_a11y_set_role(ctx, node, IG_A11Y_ROLE_HEADING);
        ig_a11y_set_heading_level(ctx, node, spec->heading_level);
    }
    if (spec->weight != IG_WEIGHT_AUTO)  ig_node_set_text_weight(ctx, node, spec->weight);
    if (spec->tabular_nums)              ig_node_set_text_tabular_nums(ctx, node, true);
    if (spec->letter_spacing_em != 0.0f) ig_node_set_text_letter_spacing(ctx, node, spec->letter_spacing_em);
    if (!ig_sig_is_null(spec->fg_sig))   ig_bind_fg_color(ctx, node, spec->fg_sig);
}

ig_node_t ig_build_text_rich_(ig_ctx_t *ctx, const char *str, const ig_text_t *spec) {
    ig_node_t node = ig_build_text_plain_(ctx, str, spec);
    if (spec && !ig_node_is_null(node)) {
        ig_build_attach_text_ext_(ctx, node, spec);
    }
    return node;
}

static void ig_unpack_text_fast_(uint64_t pk, ig_text_t *s) {
    memset(s, 0, sizeof(*s));
    s->role           = (ig_type_role_t)(uint8_t)pk;
    s->fg_tok         = (ig_color_tok_t)(uint8_t)(pk >> 8);
    s->overflow       = (ig_text_overflow_t)(uint8_t)(pk >> 16);
    s->align          = (ig_text_align_t)(uint8_t)(pk >> 24);
    s->max_lines      = (uint16_t)(pk >> 32);
    s->wrap           = (pk & (1ull << 48)) != 0u;
    s->monospace      = (pk & (1ull << 49)) != 0u;
    s->no_shrink      = (pk & (1ull << 50)) != 0u;
    s->non_selectable = (pk & (1ull << 51)) != 0u;
    s->fixed_box      = (pk & (1ull << 52)) != 0u;
}

ig_node_t ig_build_text_fast_(ig_ctx_t *ctx, const char *str, uint64_t packed) {
    ig_text_t s;
    ig_unpack_text_fast_(packed, &s);
    return ig_build_text_plain_(ctx, str, &s);
}

ig_node_t ig_build_text_bind_fast_(ig_ctx_t *ctx, ig_sig_t str_sig, uint64_t packed) {
    ig_text_t s;
    ig_unpack_text_fast_(packed, &s);
    return ig_build_text_bind_plain_(ctx, str_sig, &s);
}

ig_node_t ig_build_text_str(ig_ctx_t *ctx, const char *str) {
    return ig_build_text_plain_(ctx, str, NULL);
}

ig_node_t (ig_build_text)(ig_ctx_t *ctx, const char *str, const ig_text_t *spec) {
    return ig_build_text_dispatch_(ctx, str, spec);
}

ig_node_t ig_build_text_bind_plain_(ig_ctx_t *ctx, ig_sig_t str_sig, const ig_text_t *spec) {
    ig_node_t node = ig_build_text_plain_(ctx, "", spec);
    if (!ig_node_is_null(node) && !ig_sig_is_null(str_sig)) {
        ig_bind_text(ctx, node, str_sig);
    }
    return node;
}

ig_node_t ig_build_text_bind_rich_(ig_ctx_t *ctx, ig_sig_t str_sig, const ig_text_t *spec) {
    ig_node_t node = ig_build_text_bind_plain_(ctx, str_sig, spec);
    if (spec && !ig_node_is_null(node)) {
        ig_build_attach_text_ext_(ctx, node, spec);
    }
    return node;
}

ig_node_t (ig_build_text_bind)(ig_ctx_t *ctx, ig_sig_t str_sig, const ig_text_t *spec) {
    return ig_build_text_bind_dispatch_(ctx, str_sig, spec);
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

static void ig_btn_resolve_visual(ig_btn_variant_t var, ig_tone_t tone, bool flat,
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
        } else if (tone == IG_TONE_ACCENT) {
            *out_bg_tok = IG_TOK_ACCENT;
            *out_fg_tok = IG_TOK_ACCENT_ON;
        } else {
            /* Stonebreak Core Monochrome High-Contrast Primary Action */
            *out_bg_tok = IG_TOK_FG_PRIMARY;
            *out_fg_tok = IG_TOK_SURFACE_BASE;
        }
    } else if (var == IG_BTN_TINTED) {
        *out_bg_kind    = IG_BG_SOLID;
        *out_bg_tok     = IG_TOK_SURFACE_TINTED;
        *out_border_w   = flat ? 1.25f : 0.0f;
        *out_border_tok = flat ? ((tone == IG_TONE_DANGER) ? IG_TOK_DANGER_FG : IG_TOK_ACCENT) : IG_TOK_NONE;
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
        *out_border_tok = (tone == IG_TONE_ACCENT) ? IG_TOK_ACCENT : IG_TOK_BORDER_SUBTLE;
        *out_fg_tok     = ig_btn_tone_fg(tone, IG_TOK_ACCENT_FG);
    } else {
        *out_bg_kind = IG_BG_NONE;
        *out_fg_tok  = ig_btn_tone_fg(tone, IG_TOK_FG_PRIMARY);
    }
}

typedef struct {
    ig_node_t        btn;
    ig_node_t        icon_node;
    ig_node_t        text_node;
    ig_btn_variant_t variant;
    ig_tone_t        base_tone;
    ig_sig_t         disabled_sig;
    ig_sig_t         tone_sig;
    ig_sig_t         active_sig;
    ig_ev_fn         on_click;
    void            *ud;
    bool             has_action;
    bool             flat;
} ig_btn_rt_t;

typedef struct {
    ig_node_t        btn;
    ig_node_t        vec_fill_node;
    ig_node_t        vec_stroke_node;
    ig_btn_variant_t variant;
    ig_tone_t        base_tone;
    ig_sig_t         tone_sig;
    ig_sig_t         active_sig;
    ig_vec_paint_fn  on_paint_vec;
    void            *vec_ud;
    bool             flat;
} ig_btn_vec_rt_t;

static void ig_btn_resolve_effective_visual_(ig_btn_variant_t var, ig_tone_t tone, bool active, bool flat,
                                             ig_bg_kind_t *out_bg_kind, ig_color_tok_t *out_bg_tok,
                                             float *out_border_w, ig_color_tok_t *out_border_tok,
                                             ig_color_tok_t *out_fg_tok) {
    ig_btn_resolve_visual(var, tone, flat, out_bg_kind, out_bg_tok, out_border_w, out_border_tok, out_fg_tok);
    if (active) {
        if (var == IG_BTN_GHOST && flat) {
            /* Flat ghost toggle (Like, Pin, Shuffle, Repeat): keep transparent flat silhouette, tint fg only */
            *out_bg_kind    = IG_BG_NONE;
            *out_bg_tok     = IG_TOK_NONE;
            *out_border_w   = 0.0f;
            *out_border_tok = IG_TOK_NONE;
            *out_fg_tok     = ig_btn_tone_fg(tone, IG_TOK_ACCENT_FG);
        } else if (var == IG_BTN_GHOST || var == IG_BTN_OUTLINE || var == IG_BTN_SURFACE) {
            *out_bg_kind = IG_BG_SOLID;
            *out_bg_tok  = IG_TOK_SURFACE_TINTED;
            *out_fg_tok  = ig_btn_tone_fg(tone, IG_TOK_ACCENT_FG);
            if (flat) {
                *out_border_tok = (tone == IG_TONE_DANGER) ? IG_TOK_DANGER_FG : IG_TOK_ACCENT;
                *out_border_w   = 1.25f;
            } else if (var == IG_BTN_OUTLINE) {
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

static void ig_btn_sync_vec_effect_(ig_ctx_t *ctx, void *ud) {
    ig_btn_vec_rt_t *rt = (ig_btn_vec_rt_t *)ud;
    if (!rt || !rt->on_paint_vec) return;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    ig_tone_t tone = !ig_sig_is_null(rt->tone_sig)
                   ? (ig_tone_t)ig_sig_get_i32(ctx, rt->tone_sig) : rt->base_tone;
    bool active    = !ig_sig_is_null(rt->active_sig) && ig_sig_get_bool(ctx, rt->active_sig);
    ig_bg_kind_t bgk;
    ig_color_tok_t bgt, bdt, fg_tok;
    float bdw;
    ig_btn_resolve_effective_visual_(rt->variant, tone, active, rt->flat, &bgk, &bgt, &bdw, &bdt, &fg_tok);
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

void ig_build_attach_btn_vec_(ig_ctx_t *ctx, ig_node_t node, const ig_btn_t *spec) {
    if (!ctx || ig_node_is_null(node) || !spec || !spec->on_paint_vec) return;
    bool has_label_sig    = !ig_sig_is_null(spec->label_sig);
    bool has_label_txt    = (spec->label && spec->label[0]);
    bool icon_only        = !has_label_sig && !has_label_txt;
    bool optical_ic_floor = icon_only && spec->icon_rem <= 0.0f && spec->size_rem > 0.0f;
    float ic_rem          = (spec->icon_rem > 0.0f)
                          ? spec->icon_rem
                          : ((spec->size_rem > 0.0f) ? (spec->size_rem * 0.52f)
                                                     : (icon_only ? 1.125f : 1.05f));

    ig_node_t wrap = ig_node_create(ctx, IG_NODE_BOX);
    if (ig_node_is_null(wrap)) return;
    ig_node_t first = ig_node_first_child(ctx, node);
    if (!ig_node_is_null(first)) ig_node_insert_before(ctx, node, wrap, first);
    else                         ig_node_append(ctx, node, wrap);

    ig_layout_in_t wli = ig_layout_in_default();
    wli.width       = ig_rem(ic_rem);
    wli.height      = ig_rem(ic_rem);
    wli.flex_shrink = 0.0f;
    if (optical_ic_floor) {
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

    ig_btn_vec_rt_t *vrt = (ig_btn_vec_rt_t *)ig_scope_alloc(ctx, sizeof(ig_btn_vec_rt_t));
    if (vrt) {
        vrt->btn             = node;
        vrt->vec_fill_node   = vf;
        vrt->vec_stroke_node = vs;
        vrt->variant         = spec->variant;
        vrt->base_tone       = spec->tone;
        vrt->tone_sig        = spec->tone_sig;
        vrt->active_sig      = spec->active_sig;
        vrt->on_paint_vec    = spec->on_paint_vec;
        vrt->vec_ud          = spec->vec_ud ? spec->vec_ud : spec->ud;
        vrt->flat            = spec->flat;
        ig_effect_create(ctx, ig_btn_sync_vec_effect_, vrt);
    }
}

static void ig_btn_resolve_tactile(ig_btn_variant_t var, bool active, bool disabled, bool flat,
                                    ig_elev_t *out_elev, float *out_rim, bool *out_sheen) {
    if (disabled || flat || ((var == IG_BTN_GHOST || var == IG_BTN_OUTLINE) && !active)) {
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
        ig_btn_resolve_tactile(rt->variant, active, dis, rt->flat, &elev, &rim, &sheen);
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
    ig_btn_resolve_effective_visual_(rt->variant, tone, active, rt->flat, &bgk, &bgt, &bdw, &bdt, &fgt);
    uint32_t idx = 0u;
    if (ig_node_resolve(ctx, rt->btn, &idx)) {
        dis = dis || ((ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_DISABLED) != 0u);
        ig_elev_t elev;
        float rim;
        bool sheen;
        ig_btn_resolve_tactile(rt->variant, active, dis, rt->flat, &elev, &rim, &sheen);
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
            li.min_w = ig_px(24.0f); /* ig-lint-ok: WCAG 2.5.8 24px minimum hit target */
            li.min_h = ig_rem(box_rem);
            if (box_rem < 2.1f) {
                li.pad   = ig_pad_xy_rem(0.46f, 0.18f);
                li.gap_x = ig_rem(0.24f);
            }
        }
        if (icon_only) {
            li.min_w = ig_px(24.0f); /* ig-lint-ok: WCAG 2.5.8 24px minimum hit target */
            li.min_h = ig_px(24.0f); /* ig-lint-ok: WCAG 2.5.8 24px minimum hit target */
        }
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

    bool flat = spec && spec->flat;
    ig_color_tok_t fg_tok = IG_TOK_FG_PRIMARY;
    ig_btn_resolve_effective_visual_(var, init_tone, init_active, flat, &st.bg_kind, &st.bg_tok,
                                     &st.border_w, &st.border_tok, &fg_tok);
    ig_btn_resolve_tactile(var, init_active, init_disabled, flat, &st.elev, &st.inner_rim, &st.tactile_sheen);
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
    ig_node_t icon_node = IG_NODE_NULL, text_node = IG_NODE_NULL;
    ig_builder_push(ctx, node);
    if (!has_vec_cb && spec && spec->icon != IG_ICON_NONE) {
        icon_node = ig_build_icon(ctx, spec->icon, &(const ig_icon_spec_t){ .size_rem = ic_rem, .fg_tok = fg_tok });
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
        text_node = ig_build_text_bind(ctx, spec->label_sig, &(const ig_text_t){
            .role = IG_TYPE_BODY, .fg_tok = fg_tok, .overflow = IG_TEXT_ELLIPSIS,
        });
    } else if (has_label_txt) {
        text_node = ig_build_text(ctx, spec->label, &(const ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = fg_tok, .wrap = true });
    }
    ig_builder_pop(ctx);

    bool has_action = (spec && spec->action != NULL);
    if (has_dis_sig || has_tone_sig || has_active_sig) {
        ig_btn_rt_t *rt = (ig_btn_rt_t *)ig_scope_alloc(ctx, sizeof(ig_btn_rt_t));
        if (rt) {
            rt->btn          = node;
            rt->icon_node    = icon_node;
            rt->text_node    = text_node;
            rt->variant      = var;
            rt->base_tone    = tone;
            rt->disabled_sig = spec->disabled_sig;
            rt->tone_sig     = spec->tone_sig;
            rt->active_sig   = spec->active_sig;
            rt->on_click     = spec->on_click;
            rt->ud           = spec->ud;
            rt->has_action   = has_action;
            rt->flat         = flat;
            if (has_dis_sig) ig_effect_create(ctx, ig_btn_sync_disabled, rt);
            if (has_tone_sig || has_active_sig) {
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

ig_node_t ig_build_button_fast_(ig_ctx_t *ctx, const char *label, ig_ev_fn on_click,
                                void *ud, uint32_t packed) {
    ig_btn_t s;
    memset(&s, 0, sizeof(s));
    s.label    = label;
    s.on_click = on_click;
    s.ud       = ud;
    s.icon     = (ig_icon_t)(uint16_t)packed;
    s.variant  = (ig_btn_variant_t)(uint8_t)(packed >> 16);
    s.tone     = (ig_tone_t)(uint8_t)(packed >> 24);
    return ig_build_button_plain_(ctx, &s);
}

static void ig_btn_stop_prop_cb(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (ev) ev->stop_propagation = true;
}

ig_node_t (ig_build_button)(ig_ctx_t *ctx, const ig_btn_t *spec) {
    ig_node_t btn;
    if (spec && !ig_sig_is_null(spec->icon_sig) && spec->on_paint_vec == NULL) {
        ig_btn_t copy = *spec;
        ig_icon_t ic = (ig_icon_t)ig_sig_get_i32(ctx, spec->icon_sig);
        copy.icon = (ic != IG_ICON_NONE) ? ic : IG_ICON_PLUS;
        btn = ig_build_button_plain_(ctx, &copy);
        ig_bind_icon(ctx, ig_node_first_child(ctx, btn), spec->icon_sig);
    } else {
        btn = ig_build_button_plain_(ctx, spec);
    }
    if (spec && !ig_node_is_null(btn)) {
        if (spec->href && spec->href[0])  ig_a11y_set_href(ctx, btn, spec->href);
        if (spec->on_paint_vec)           ig_build_attach_btn_vec_(ctx, btn, spec);
        if (spec->show_on_parent_hover)   ig_build_attach_hover_reveal_(ctx, btn);
        if (spec->stop_click_propagation) {
            ig_node_on(ctx, btn, IG_EV_CLICK, false, ig_btn_stop_prop_cb, NULL);
            ig_node_on(ctx, btn, IG_EV_POINTER_DOWN, false, ig_btn_stop_prop_cb, NULL);
        }
    }
    return btn;
}

#include "ig_builder_media.h"
