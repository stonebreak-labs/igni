#include "iui_containers.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== Card Container ==================== */

iui_card_guard_t iui_card_begin(iui_ctx_t *ctx, Clay_ElementId id, const iui_card_opts_t *opts) {
    iui_card_guard_t g = { .open = false };
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->arena) return g;

    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_card_variant_t var = opts ? opts->variant : IUI_CARD_DEFAULT;
    iui_tone_t tone = opts ? opts->tone : IUI_TONE_DEFAULT;

    uint16_t pad = (uint16_t)fmaxf(4.0f, opts && opts->padding_rem > 0.0f
                                       ? iui_rem(tok, opts->padding_rem)
                                       : tok->space_md);
    uint16_t gap = (uint16_t)fmaxf(2.0f, opts && opts->gap_rem > 0.0f
                                       ? iui_rem(tok, opts->gap_rem)
                                       : tok->space_sm);
    float rad = (opts && opts->radius > 0.0f) ? opts->radius : tok->rad_md;

    iui_rgba_t bg = tok->surface_card;
    iui_rgba_t bdr = tok->border_subtle;
    switch (var) {
        case IUI_CARD_ELEVATED:
            bg = tok->surface_elevated;
            bdr = (tone != IUI_TONE_DEFAULT) ? iui_tone_border(tok, tone) : tok->border_subtle;
            break;
        case IUI_CARD_TINTED:
            bg = iui_tone_bg(th, tok, tone != IUI_TONE_DEFAULT ? tone : IUI_TONE_ACCENT);
            bdr = iui_tone_border(tok, tone != IUI_TONE_DEFAULT ? tone : IUI_TONE_ACCENT);
            break;
        case IUI_CARD_INSET:
            bg = th->is_dark ? iui_rgba_a(th->bg_dark, 0.56f) : iui_rgba_a(th->bg_card, 0.72f);
            bdr = tok->border_subtle;
            break;
        case IUI_CARD_OUTLINED:
            bg = iui_rgba_a(tok->surface_card, 0.20f);
            bdr = iui_tone_border(tok, tone != IUI_TONE_DEFAULT ? tone : IUI_TONE_DEFAULT);
            break;
        case IUI_CARD_DEFAULT:
        default:
            if (tone != IUI_TONE_DEFAULT) {
                bg = iui_tone_bg(th, tok, tone);
                bdr = iui_tone_border(tok, tone);
            }
            break;
    }

    Clay_SizingAxis w_axis = CLAY_SIZING_GROW(0);
    if (opts && opts->fixed_w_only && opts->width_px > 0.0f) {
        w_axis = CLAY_SIZING_FIXED(opts->width_px);
    } else if (opts && !opts->grow_x && opts->width_px > 0.0f) {
        w_axis = CLAY_SIZING_FIXED(opts->width_px);
    }
    Clay_SizingAxis h_axis = (opts && opts->grow_y) ? CLAY_SIZING_GROW(0) : CLAY_SIZING_FIT(0);

    Clay_ElementDeclaration decl = {
        .layout = {
            .sizing = { w_axis, h_axis },
            .padding = { pad, pad, pad, pad },
            .childGap = gap,
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
        },
        .backgroundColor = iui_clay_color(bg),
        .cornerRadius = CLAY_CORNER_RADIUS(rad),
        .border = { .color = iui_clay_color(bdr), .width = CLAY_BORDER_OUTSIDE(1) },
    };
    Clay__OpenElementWithId(id);
    Clay__ConfigureOpenElement(decl);
    g.open = true;

    if (opts && ((opts->title && opts->title[0]) || (opts->badge && opts->badge[0]))) {
        CLAY(CLAY_IDI("IuiCardHdr", id.id), {
            .layout = {
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                .childGap = (uint16_t)tok->space_sm,
                .childAlignment = { CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
                .layoutDirection = CLAY_LEFT_TO_RIGHT,
            },
        }) {
            CLAY(CLAY_IDI("IuiCardHdrTxt", id.id), {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                    .childGap = (uint16_t)tok->space_2xs,
                    .layoutDirection = CLAY_TOP_TO_BOTTOM,
                },
            }) {
                if (opts->title && opts->title[0]) {
                    CLAY_TEXT(iui_dup(ctx->arena, opts->title), CLAY_TEXT_CONFIG({
                        .fontId = IUI_FONT_BOLD,
                        .fontSize = th->fs_body,
                        .textColor = iui_clay_color(tok->fg_primary),
                        .wrapMode = CLAY_TEXT_WRAP_WORDS,
                    }));
                }
                if (opts->subtitle && opts->subtitle[0]) {
                    CLAY_TEXT(iui_dup(ctx->arena, opts->subtitle), CLAY_TEXT_CONFIG({
                        .fontId = IUI_FONT_REGULAR,
                        .fontSize = th->fs_caption,
                        .textColor = iui_clay_color(tok->fg_secondary),
                        .wrapMode = CLAY_TEXT_WRAP_WORDS,
                    }));
                }
            }
            if (opts->badge && opts->badge[0]) {
                iui_tone_t bt = opts->badge_tone != IUI_TONE_DEFAULT ? opts->badge_tone : tone;
                iui_w_badge(ctx, CLAY_IDI("IuiCardBadge", id.id), opts->badge,
                            iui_tone_bg(th, tok, bt), iui_tone_fg(tok, bt),
                            th->fs_caption, true);
            }
        }
    }
    return g;
}

void iui_card_end(iui_card_guard_t *g) {
    if (!g || !g->open) return;
    Clay__CloseElement();
    g->open = false;
}

/* ==================== Section Header & Divider ==================== */

void iui_w_section_header(iui_ctx_t *ctx, Clay_ElementId id,
                          const char *title, const char *right_badge,
                          iui_tone_t tone) {
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->arena) return;
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_rgba_t title_col = (tone == IUI_TONE_DEFAULT) ? tok->fg_secondary : iui_tone_fg(tok, tone);

    CLAY(id, {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
            .padding = { 0, 0, (uint16_t)tok->space_2xs, (uint16_t)tok->space_2xs },
            .childGap = (uint16_t)tok->space_sm,
            .childAlignment = { CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
            .layoutDirection = CLAY_LEFT_TO_RIGHT,
        },
    }) {
        CLAY(CLAY_IDI("IuiSecT", id.id), {
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) } },
        }) {
            CLAY_TEXT(iui_dup(ctx->arena, title ? title : ""), CLAY_TEXT_CONFIG({
                .fontId = IUI_FONT_BOLD,
                .fontSize = th->fs_small,
                .textColor = iui_clay_color(title_col),
                .wrapMode = CLAY_TEXT_WRAP_WORDS,
            }));
        }
        if (right_badge && right_badge[0]) {
            iui_w_badge(ctx, CLAY_IDI("IuiSecB", id.id), right_badge,
                        iui_tone_bg(th, tok, tone), iui_tone_fg(tok, tone),
                        th->fs_caption, true);
        }
    }
}

void iui_w_divider(iui_ctx_t *ctx, Clay_ElementId id, bool vertical, iui_tone_t tone) {
    if (!ctx || !ctx->tok) return;
    iui_rgba_t col = (tone == IUI_TONE_DEFAULT)
        ? ctx->tok->border_subtle
        : iui_rgba_a(iui_tone_fg(ctx->tok, tone), 0.28f);
    Clay_Sizing sizing = vertical
        ? (Clay_Sizing){ CLAY_SIZING_FIXED(1.0f), CLAY_SIZING_GROW(0) }
        : (Clay_Sizing){ CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1.0f) };
    CLAY(id, {
        .layout = { .sizing = sizing },
        .backgroundColor = iui_clay_color(col),
    }) {}
}

/* ==================== Safe Scroll Area ==================== */

iui_scroll_guard_t iui_scroll_area_begin(iui_ctx_t *ctx, Clay_ElementId id,
                                         const iui_scroll_opts_t *opts) {
    iui_scroll_guard_t g = { .ctx = ctx, .prev_scroll_id = 0u, .open = false };
    if (!ctx || !ctx->tok) return g;

    const iui_tokens_t *tok = ctx->tok;
    bool horiz = opts ? opts->horizontal : false;
    bool vert  = opts ? (opts->vertical || !opts->horizontal) : true;
    uint16_t pad_r = (vert && !(opts && opts->no_gutter)) ? (uint16_t)tok->gutter_sb : 0u;
    uint16_t gap = (uint16_t)fmaxf(2.0f, opts && opts->gap_rem > 0.0f
                                       ? iui_rem(tok, opts->gap_rem)
                                       : tok->space_sm);

    Clay_SizingAxis h_axis = (opts && opts->max_height_px > 0.0f)
        ? CLAY_SIZING_FIXED(opts->max_height_px)
        : CLAY_SIZING_GROW(0);

    /* Open Clay element FIRST so Clay_GetScrollOffset() reads this exact scroll container's ID */
    Clay__OpenElementWithId(id);
    Clay_ElementDeclaration decl = {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), h_axis },
            .padding = { 0, pad_r, 0, 0 },
            .childGap = gap,
            .layoutDirection = (horiz && !vert) ? CLAY_LEFT_TO_RIGHT : CLAY_TOP_TO_BOTTOM,
        },
        .clip = { .horizontal = horiz, .vertical = vert, .childOffset = Clay_GetScrollOffset() },
    };
    Clay__ConfigureOpenElement(decl);

    g.prev_scroll_id = ctx->scroll_id;
    ctx->scroll_id = id.id;
    g.open = true;
    return g;
}

void iui_scroll_area_end(iui_scroll_guard_t *g) {
    if (!g || !g->open) return;
    Clay__CloseElement();
    if (g->ctx) g->ctx->scroll_id = g->prev_scroll_id;
    g->open = false;
}

/* ==================== Accordion / Collapsible Section ==================== */

iui_accordion_guard_t iui_accordion_begin(iui_ctx_t *ctx, Clay_ElementId id,
                                          bool *is_open,
                                          const iui_accordion_opts_t *opts) {
    iui_accordion_guard_t g = { .open = false, .wrapper_open = false };
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->in || !ctx->arena || !is_open) return g;

    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_input_state_t *in = ctx->in;
    const char *title = (opts && opts->title && opts->title[0]) ? opts->title : "Section";
    const char *tip = (opts && opts->tooltip && opts->tooltip[0]) ? opts->tooltip : title;
    Clay_ElementId hdr_id = CLAY_IDI("IuiAccHdr", id.id);

    if (ctx->focus) {
        iui_focus_register(ctx->focus, hdr_id.id, IUI_ROLE_ACCORDION,
                           ctx->scroll_id, ctx->scope, tok->rad_sm, title);
        iui_focus_set_value(ctx->focus, hdr_id.id, *is_open ? "expanded" : "collapsed");
    }

    bool hovered = Clay_PointerOver(hdr_id);
    bool kbd_foc = ctx->focus && iui_focus_is_focused_visible(ctx->focus, hdr_id.id);
    if (hovered) {
        if (in->want_cursor == IUI_CURSOR_DEFAULT) in->want_cursor = IUI_CURSOR_POINTER;
        if (opts && opts->tooltip && opts->tooltip[0]) iui_tip_set(ctx, opts->tooltip, NULL);
    } else if (kbd_foc && tip && tip[0]) {
        iui_tip_set_focused(ctx, hdr_id.id, tip, NULL);
    }

    bool toggled = (hovered && in->ptr_released && !in->ptr_down)
                || (ctx->focus && iui_focus_consume_activate(ctx->focus, hdr_id.id));
    if (toggled) {
        *is_open = !*is_open;
        if (ctx->focus) {
            iui_focus_set_value(ctx->focus, hdr_id.id, *is_open ? "expanded" : "collapsed");
        }
    }

    iui_rgba_t hbg = *is_open
        ? tok->surface_elevated
        : (hovered ? tok->surface_hover : tok->surface_card);
    iui_rgba_t hbdr = (*is_open || hovered || kbd_foc) ? tok->border_strong : tok->border_subtle;
    float row_h = fmaxf(tok->row_sm, iui_rem(tok, 2.2f));
    uint16_t pad_x = (uint16_t)tok->space_md;
    uint16_t pad_y = (uint16_t)tok->space_xs;

    Clay_ElementDeclaration wrap_decl = {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
            .childGap = (uint16_t)tok->space_xs,
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
        },
    };
    Clay__OpenElementWithId(id);
    Clay__ConfigureOpenElement(wrap_decl);
    g.wrapper_open = true;

    CLAY(hdr_id, {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(row_h) },
            .padding = { pad_x, pad_x, pad_y, pad_y },
            .childGap = (uint16_t)tok->space_sm,
            .childAlignment = { CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
            .layoutDirection = CLAY_LEFT_TO_RIGHT,
        },
        .backgroundColor = iui_clay_color(hbg),
        .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_sm),
        .border = { .color = iui_clay_color(hbdr), .width = CLAY_BORDER_OUTSIDE(1) },
    }) {
        CLAY_TEXT(iui_str(*is_open ? "\xE2\x96\xBE" : "\xE2\x96\xB8"),
                  IUI_TEXT_LINE(IUI_FONT_BOLD, th->fs_small, tok->accent_fg));
        CLAY(CLAY_IDI("IuiAccTxt", id.id), {
            .layout = {
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                .childGap = (uint16_t)tok->space_2xs,
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
            },
        }) {
            CLAY_TEXT(iui_dup(ctx->arena, title), CLAY_TEXT_CONFIG({
                .fontId = IUI_FONT_SEMIBOLD,
                .fontSize = th->fs_small,
                .textColor = iui_clay_color(tok->fg_primary),
                .wrapMode = CLAY_TEXT_WRAP_WORDS,
            }));
            if (opts && opts->subtitle && opts->subtitle[0]) {
                CLAY_TEXT(iui_dup(ctx->arena, opts->subtitle), CLAY_TEXT_CONFIG({
                    .fontId = IUI_FONT_REGULAR,
                    .fontSize = th->fs_caption,
                    .textColor = iui_clay_color(tok->fg_secondary),
                    .wrapMode = CLAY_TEXT_WRAP_WORDS,
                }));
            }
        }
        if (opts && opts->badge && opts->badge[0]) {
            iui_tone_t bt = opts->badge_tone;
            iui_w_badge(ctx, CLAY_IDI("IuiAccBdg", id.id), opts->badge,
                        iui_tone_bg(th, tok, bt), iui_tone_fg(tok, bt),
                        th->fs_caption, true);
        }
    }

    if (!*is_open) {
        Clay__CloseElement(); /* Close wrapper immediately; body block won't execute */
        g.wrapper_open = false;
        g.open = false;
        return g;
    }

    uint16_t body_gap = (uint16_t)fmaxf(2.0f, opts && opts->gap_rem > 0.0f
                                            ? iui_rem(tok, opts->gap_rem)
                                            : tok->space_sm);
    Clay_ElementDeclaration body_decl = {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
            .padding = { (uint16_t)tok->space_sm, 0, (uint16_t)tok->space_xs, (uint16_t)tok->space_xs },
            .childGap = body_gap,
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
        },
    };
    Clay__OpenElementWithId(CLAY_IDI("IuiAccBody", id.id));
    Clay__ConfigureOpenElement(body_decl);
    g.open = true;
    return g;
}

void iui_accordion_end(iui_accordion_guard_t *g) {
    if (!g || !g->open) return;
    Clay__CloseElement(); /* Close body */
    if (g->wrapper_open) Clay__CloseElement(); /* Close wrapper */
    g->open = false;
    g->wrapper_open = false;
}

/* ==================== Progress Bar ==================== */

void iui_w_progress(iui_ctx_t *ctx, Clay_ElementId id, float value_01,
                    const iui_progress_opts_t *opts) {
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->arena) return;
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_tone_t tone = opts ? opts->tone : IUI_TONE_ACCENT;
    if (tone == IUI_TONE_DEFAULT) tone = IUI_TONE_ACCENT;

    float v = value_01;
    if (!isfinite(v) || v < 0.0f) v = 0.0f;
    if (v > 1.0f) v = 1.0f;
    float disp_v = ctx->ui ? iui_ui_state_anim(ctx->ui, id.id, v, 14.0f) : v;

    float h = (opts && opts->height_px > 2.0f) ? opts->height_px : iui_clamp_rem(tok, 6.0f, 0.45f, 12.0f);
    float rad = h * 0.5f;
    iui_rgba_t track_col = iui_rgba_a(tok->fg_primary, th->is_dark ? 0.14f : 0.12f);
    iui_rgba_t fill_col  = iui_tone_solid(th, tok, tone);

    CLAY(id, {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
            .childGap = (uint16_t)tok->space_xs,
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
        },
    }) {
        if (opts && ((opts->label && opts->label[0]) || (opts->value_text && opts->value_text[0]))) {
            CLAY(CLAY_IDI("IuiProgHdr", id.id), {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                    .childGap = (uint16_t)tok->space_sm,
                    .childAlignment = { CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
                    .layoutDirection = CLAY_LEFT_TO_RIGHT,
                },
            }) {
                CLAY(CLAY_IDI("IuiProgL", id.id), {
                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) } },
                }) {
                    if (opts->label && opts->label[0]) {
                        CLAY_TEXT(iui_dup(ctx->arena, opts->label),
                                  IUI_TEXT_LINE(IUI_FONT_SEMIBOLD, th->fs_caption, tok->fg_secondary));
                    }
                }
                if (opts->value_text && opts->value_text[0]) {
                    CLAY_TEXT(iui_dup(ctx->arena, opts->value_text),
                              IUI_TEXT_LINE(IUI_FONT_SEMIBOLD, th->fs_caption, iui_tone_fg(tok, tone)));
                }
            }
        }
        CLAY(CLAY_IDI("IuiProgTrk", id.id), {
            .layout = {
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(h) },
                .layoutDirection = CLAY_LEFT_TO_RIGHT,
            },
            .backgroundColor = iui_clay_color(track_col),
            .cornerRadius = CLAY_CORNER_RADIUS(rad),
        }) {
            if (disp_v > 0.005f) {
                CLAY(CLAY_IDI("IuiProgFill", id.id), {
                    .layout = { .sizing = { CLAY_SIZING_PERCENT(disp_v), CLAY_SIZING_FIXED(h) } },
                    .backgroundColor = iui_clay_color(fill_col),
                    .cornerRadius = CLAY_CORNER_RADIUS(rad),
                }) {}
            }
        }
    }
}

/* ==================== Empty State ==================== */

bool iui_w_empty_state(iui_ctx_t *ctx, Clay_ElementId id, const iui_empty_opts_t *opts) {
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->arena) return false;
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_tone_t tone = opts ? opts->tone : IUI_TONE_ACCENT;
    if (tone == IUI_TONE_DEFAULT) tone = IUI_TONE_ACCENT;

    uint16_t pad_y = (uint16_t)tok->space_xl;
    uint16_t pad_x = (uint16_t)tok->space_lg;
    bool cta_clicked = false;

    CLAY(id, {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
            .padding = { pad_x, pad_x, pad_y, pad_y },
            .childGap = (uint16_t)tok->space_sm,
            .childAlignment = { CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER },
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
        },
        .backgroundColor = iui_clay_color(tok->surface_card),
        .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_md),
        .border = { .color = iui_clay_color(tok->border_subtle), .width = CLAY_BORDER_OUTSIDE(1) },
    }) {
        if (opts && opts->glyph && opts->glyph[0]) {
            float ico_box = iui_clamp_rem(tok, 36.0f, 2.75f, 56.0f);
            CLAY(CLAY_IDI("IuiEmpIco", id.id), {
                .layout = {
                    .sizing = { CLAY_SIZING_FIXED(ico_box), CLAY_SIZING_FIXED(ico_box) },
                    .childAlignment = { CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER },
                },
                .backgroundColor = iui_clay_color(iui_tone_bg(th, tok, tone)),
                .cornerRadius = CLAY_CORNER_RADIUS(ico_box * 0.5f),
                .border = { .color = iui_clay_color(iui_tone_border(tok, tone)), .width = CLAY_BORDER_OUTSIDE(1) },
            }) {
                CLAY_TEXT(iui_dup(ctx->arena, opts->glyph),
                          IUI_TEXT_LINE(IUI_FONT_ICON, th->fs_title, iui_tone_fg(tok, tone)));
            }
        }
        if (opts && opts->title && opts->title[0]) {
            CLAY_TEXT(iui_dup(ctx->arena, opts->title), CLAY_TEXT_CONFIG({
                .fontId = IUI_FONT_BOLD,
                .fontSize = th->fs_heading,
                .textColor = iui_clay_color(tok->fg_primary),
                .wrapMode = CLAY_TEXT_WRAP_WORDS,
            }));
        }
        if (opts && opts->subtitle && opts->subtitle[0]) {
            CLAY_TEXT(iui_dup(ctx->arena, opts->subtitle), CLAY_TEXT_CONFIG({
                .fontId = IUI_FONT_REGULAR,
                .fontSize = th->fs_small,
                .textColor = iui_clay_color(tok->fg_secondary),
                .wrapMode = CLAY_TEXT_WRAP_WORDS,
            }));
        }
        if (opts && opts->cta_label && opts->cta_label[0]) {
            cta_clicked = iui_w_button(ctx, CLAY_IDI("IuiEmpCta", id.id),
                                       opts->cta_glyph, iui_dup(ctx->arena, opts->cta_label),
                                       IUI_BTN_SOLID, false, false, opts->cta_label);
        }
    }
    return cta_clicked;
}
