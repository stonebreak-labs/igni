#include "iui_overlays.h"

#include <math.h>
#include <string.h>

static iui_overlay_guard_t overlay_open_common(iui_ctx_t *ctx, Clay_ElementId id,
                                               bool *is_open,
                                               const char *title, const char *subtitle,
                                               float win_w, float win_h,
                                               float box_w, float box_h,
                                               float off_x, float off_y,
                                               float radius,
                                               bool no_scrim_close) {
    iui_overlay_guard_t g = { .ctx = ctx, .prev_scope = IUI_FOCUS_SCOPE_MAIN, .prev_scroll_id = 0u, .open = false };
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->in || !ctx->arena || !is_open || !*is_open) {
        return g;
    }

    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_input_state_t *in = ctx->in;

    if (ctx->focus && ctx->focus->active_scope < IUI_FOCUS_SCOPE_MODAL) {
        iui_focus_push_scope(ctx->focus, IUI_FOCUS_SCOPE_MODAL);
    }

    /* 1. Full-viewport dimmed backdrop scrim */
    Clay_ElementId scrim_id = CLAY_IDI("IuiOvlScrim", id.id);
    Clay_ElementId card_id  = CLAY_IDI("IuiOvlCard", id.id);
    CLAY(scrim_id, {
        .layout = { .sizing = { CLAY_SIZING_FIXED(win_w), CLAY_SIZING_FIXED(win_h) } },
        .backgroundColor = iui_clay_color(tok->surface_scrim),
        .floating = { .attachTo = CLAY_ATTACH_TO_ROOT, .zIndex = 60 },
    }) {}

    bool over_card = Clay_PointerOver(card_id);
    bool over_scrim = Clay_PointerOver(scrim_id) && !over_card;
    bool want_close = false;
    if (!no_scrim_close && over_scrim && in->ptr_released && !in->ptr_down) {
        want_close = true;
    }

    /* 2. Outer fixed-size .floating frame (NO .clip here — avoids Clay openClipElementStack bug!) */
    uint16_t pad = (uint16_t)tok->space_lg;
    Clay_ElementDeclaration card_decl = {
        .layout = {
            .sizing = { CLAY_SIZING_FIXED(box_w), CLAY_SIZING_FIXED(box_h) },
            .padding = { pad, pad, pad, pad },
            .childGap = (uint16_t)tok->space_md,
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
        },
        .backgroundColor = iui_clay_color(tok->surface_popover),
        .cornerRadius = CLAY_CORNER_RADIUS(radius),
        .border = { .color = iui_clay_color(tok->border_strong), .width = CLAY_BORDER_OUTSIDE(1) },
        .floating = {
            .attachTo = CLAY_ATTACH_TO_ROOT,
            .offset = { off_x, off_y },
            .zIndex = 65,
        },
    };
    Clay__OpenElementWithId(card_id);
    Clay__ConfigureOpenElement(card_decl);

    /* Save outer scope/scroll and enter modal scope */
    g.prev_scope = ctx->scope;
    g.prev_scroll_id = ctx->scroll_id;
    ctx->scope = IUI_FOCUS_SCOPE_MODAL;
    ctx->scroll_id = 0u;
    if (ctx->ui) ctx->ui->scope_depth++;

    /* 3. Sticky Header Row with Title + Accessible Close Button */
    CLAY(CLAY_IDI("IuiOvlHdr", id.id), {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
            .childGap = (uint16_t)tok->space_sm,
            .childAlignment = { CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
            .layoutDirection = CLAY_LEFT_TO_RIGHT,
        },
    }) {
        CLAY(CLAY_IDI("IuiOvlHdrT", id.id), {
            .layout = {
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                .childGap = (uint16_t)tok->space_2xs,
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
            },
        }) {
            if (title && title[0]) {
                CLAY_TEXT(iui_dup(ctx->arena, title), CLAY_TEXT_CONFIG({
                    .fontId = IUI_FONT_BOLD,
                    .fontSize = th->fs_heading,
                    .textColor = iui_clay_color(tok->fg_primary),
                    .wrapMode = CLAY_TEXT_WRAP_WORDS,
                }));
            }
            if (subtitle && subtitle[0]) {
                CLAY_TEXT(iui_dup(ctx->arena, subtitle), CLAY_TEXT_CONFIG({
                    .fontId = IUI_FONT_REGULAR,
                    .fontSize = th->fs_caption,
                    .textColor = iui_clay_color(tok->fg_secondary),
                    .wrapMode = CLAY_TEXT_WRAP_WORDS,
                }));
            }
        }
        if (iui_w_icon_button(ctx, CLAY_IDI("IuiOvlCls", id.id), "\xC3\x97",
                              tok->btn_sm, th->fs_body, IUI_BTN_GHOST, false, "Close")) {
            want_close = true;
        }
    }

    iui_w_divider(ctx, CLAY_IDI("IuiOvlDiv", id.id), false, IUI_TONE_DEFAULT);

    /* 4. Inner .clip scroll body (inline Clay_GetScrollOffset() AFTER opening body_id) */
    Clay_ElementId body_id = CLAY_IDI("IuiOvlBody", id.id);
    Clay__OpenElementWithId(body_id);
    Clay_ElementDeclaration body_decl = {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
            .padding = { 0, (uint16_t)tok->gutter_sb, 0, 0 },
            .childGap = (uint16_t)tok->space_sm,
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
        },
        .clip = { .horizontal = false, .vertical = true, .childOffset = Clay_GetScrollOffset() },
    };
    Clay__ConfigureOpenElement(body_decl);
    ctx->scroll_id = body_id.id;

    if (want_close) {
        *is_open = false;
        if (ctx->focus && ctx->focus->active_scope == IUI_FOCUS_SCOPE_MODAL) {
            iui_focus_pop_scope(ctx->focus);
        }
    }

    g.open = true;
    return g;
}

static void overlay_close_common(iui_overlay_guard_t *g) {
    if (!g || !g->open) return;
    Clay__CloseElement(); /* Close inner scroll body */
    Clay__CloseElement(); /* Close outer floating frame */
    if (g->ctx) {
        g->ctx->scope = g->prev_scope;
        g->ctx->scroll_id = g->prev_scroll_id;
        if (g->ctx->ui) g->ctx->ui->scope_depth--;
    }
    g->open = false;
}

iui_overlay_guard_t iui_modal_begin(iui_ctx_t *ctx, Clay_ElementId id,
                                    bool *is_open, const iui_modal_opts_t *opts) {
    if (!ctx || !ctx->tok || !opts || !is_open || !*is_open) {
        return (iui_overlay_guard_t){ 0 };
    }
    const iui_tokens_t *tok = ctx->tok;
    float win_w = fmaxf(200.0f, opts->win_w);
    float win_h = fmaxf(200.0f, opts->win_h);
    float margin = tok->space_lg;
    float want_w = iui_rem(tok, opts->max_w_rem > 8.0f ? opts->max_w_rem : 30.0f);
    float box_w = fminf(want_w, fmaxf(180.0f, win_w - margin * 2.0f));
    float frac = (opts->max_h_frac > 0.1f && opts->max_h_frac <= 0.96f) ? opts->max_h_frac : 0.82f;
    float box_h = fminf(floorf(win_h * frac), fmaxf(160.0f, win_h - margin * 2.0f));
    float off_x = floorf((win_w - box_w) * 0.5f);
    float off_y = floorf((win_h - box_h) * 0.5f);

    return overlay_open_common(ctx, id, is_open,
                               opts->title, opts->subtitle,
                               win_w, win_h, box_w, box_h, off_x, off_y,
                               tok->rad_lg, opts->no_scrim_close);
}

void iui_modal_end(iui_overlay_guard_t *g) {
    overlay_close_common(g);
}

iui_overlay_guard_t iui_drawer_begin(iui_ctx_t *ctx, Clay_ElementId id,
                                     bool *is_open, const iui_drawer_opts_t *opts) {
    if (!ctx || !ctx->tok || !opts || !is_open || !*is_open) {
        return (iui_overlay_guard_t){ 0 };
    }
    const iui_tokens_t *tok = ctx->tok;
    float win_w = fmaxf(200.0f, opts->win_w);
    float win_h = fmaxf(200.0f, opts->win_h);
    float inset = tok->space_sm;
    float want_sz = iui_rem(tok, opts->size_rem > 8.0f ? opts->size_rem : 24.0f);

    float box_w = 0.0f, box_h = 0.0f, off_x = 0.0f, off_y = 0.0f;
    if (opts->side == IUI_DRAWER_BOTTOM) {
        box_w = fmaxf(180.0f, win_w - inset * 2.0f);
        box_h = fminf(want_sz, fmaxf(160.0f, win_h - inset * 3.0f));
        off_x = inset;
        off_y = win_h - box_h - inset;
    } else if (opts->side == IUI_DRAWER_LEFT) {
        box_w = fminf(want_sz, fmaxf(180.0f, win_w - inset * 3.0f));
        box_h = fmaxf(160.0f, win_h - inset * 2.0f);
        off_x = inset;
        off_y = inset;
    } else {
        /* IUI_DRAWER_RIGHT */
        box_w = fminf(want_sz, fmaxf(180.0f, win_w - inset * 3.0f));
        box_h = fmaxf(160.0f, win_h - inset * 2.0f);
        off_x = win_w - box_w - inset;
        off_y = inset;
    }

    return overlay_open_common(ctx, id, is_open,
                               opts->title, opts->subtitle,
                               win_w, win_h, box_w, box_h, off_x, off_y,
                               tok->rad_md, opts->no_scrim_close);
}

void iui_drawer_end(iui_overlay_guard_t *g) {
    overlay_close_common(g);
}
