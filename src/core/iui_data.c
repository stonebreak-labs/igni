#include "iui_data.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== Key-Value Metric Row ==================== */

void iui_w_kv_row(iui_ctx_t *ctx, Clay_ElementId id,
                  const char *key, const char *value,
                  iui_tone_t value_tone, float max_val_w) {
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->arena) return;
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    float sc = (ctx->in && ctx->in->scale > 0.25f) ? ctx->in->scale : 1.0f;

    char vbuf[160];
    const char *vraw = value ? value : "";
    if (max_val_w > 16.0f && ctx->measurer) {
        iui_ellipsize_px(vbuf, sizeof(vbuf), vraw, ctx->measurer,
                         IUI_FONT_SEMIBOLD, th->fs_small, sc, max_val_w);
    } else {
        snprintf(vbuf, sizeof(vbuf), "%s", vraw);
    }
    iui_rgba_t vcol = iui_tone_fg(tok, value_tone);

    CLAY(id, {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
            .padding = { 0, 0, (uint16_t)tok->space_2xs, (uint16_t)tok->space_2xs },
            .childGap = (uint16_t)tok->space_sm,
            .childAlignment = { CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
            .layoutDirection = CLAY_LEFT_TO_RIGHT,
        },
    }) {
        CLAY(CLAY_IDI("IuiKvK", id.id), {
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) } },
        }) {
            CLAY_TEXT(iui_dup(ctx->arena, key ? key : ""),
                      IUI_TEXT_LINE(IUI_FONT_REGULAR, th->fs_small, tok->fg_secondary));
        }
        CLAY_TEXT(iui_dup(ctx->arena, vbuf),
                  IUI_TEXT_LINE(IUI_FONT_SEMIBOLD, th->fs_small, vcol));
    }
}

/* ==================== Responsive Data Table ==================== */

static float table_col_weight(const iui_table_col_t *cols, uint32_t col_count, uint32_t idx) {
    float sum = 0.0f;
    for (uint32_t i = 0u; i < col_count; i++) {
        sum += (cols[i].width_frac > 0.01f) ? cols[i].width_frac : (1.0f / (float)col_count);
    }
    float w = (cols[idx].width_frac > 0.01f) ? cols[idx].width_frac : (1.0f / (float)col_count);
    return (sum > 0.01f) ? (w / sum) : (1.0f / (float)col_count);
}

void iui_w_table_header(iui_ctx_t *ctx, Clay_ElementId id,
                        const iui_table_col_t *cols, uint32_t col_count) {
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->arena || !cols || col_count == 0u) return;
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    float h = fmaxf(tok->row_sm, 24.0f);

    CLAY(id, {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(h) },
            .padding = { (uint16_t)tok->space_sm, (uint16_t)tok->space_sm, 0, 0 },
            .childGap = (uint16_t)tok->space_sm,
            .childAlignment = { CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
            .layoutDirection = CLAY_LEFT_TO_RIGHT,
        },
        .backgroundColor = iui_clay_color(tok->surface_elevated),
        .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_sm),
        .border = { .color = iui_clay_color(tok->border_subtle), .width = CLAY_BORDER_OUTSIDE(1) },
    }) {
        for (uint32_t i = 0u; i < col_count; i++) {
            float frac = table_col_weight(cols, col_count, i);
            CLAY(CLAY_IDI("IuiTblH", id.id * 31u + i), {
                .layout = {
                    .sizing = { CLAY_SIZING_PERCENT(frac), CLAY_SIZING_FIT(0) },
                    .childAlignment = { cols[i].align_right ? CLAY_ALIGN_X_RIGHT : CLAY_ALIGN_X_LEFT,
                                        CLAY_ALIGN_Y_CENTER },
                },
            }) {
                CLAY_TEXT(iui_dup(ctx->arena, cols[i].header ? cols[i].header : ""),
                          IUI_TEXT_LINE(IUI_FONT_BOLD, th->fs_caption, tok->fg_secondary));
            }
        }
    }
}

bool iui_w_table_row(iui_ctx_t *ctx, Clay_ElementId id,
                     const iui_table_col_t *cols,
                     const char *const *cells, uint32_t col_count,
                     float table_w, bool active, bool zebra,
                     const char *a11y_label) {
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->in || !ctx->arena || !cols || !cells || col_count == 0u) {
        return false;
    }
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_input_state_t *in = ctx->in;
    float sc = in->scale > 0.25f ? in->scale : 1.0f;

    const char *lbl = (a11y_label && a11y_label[0]) ? a11y_label
                    : ((cells[0] && cells[0][0]) ? cells[0] : "Row");
    if (ctx->focus) {
        iui_focus_register(ctx->focus, id.id, IUI_ROLE_TABLE_ROW,
                           ctx->scroll_id, ctx->scope, tok->rad_sm, lbl);
        if (col_count >= 2u && cells[1] && cells[1][0]) {
            iui_focus_set_value(ctx->focus, id.id, cells[1]);
        }
    }

    bool hov = Clay_PointerOver(id);
    if (hov && in->want_cursor == IUI_CURSOR_DEFAULT) in->want_cursor = IUI_CURSOR_POINTER;

    bool clicked = (hov && in->ptr_released && !in->ptr_down)
                || (ctx->focus && iui_focus_consume_activate(ctx->focus, id.id));

    iui_rgba_t bg = active
        ? tok->surface_tinted
        : (hov ? tok->surface_hover
               : (zebra ? iui_rgba_a(tok->fg_primary, th->is_dark ? 0.03f : 0.04f)
                        : (iui_rgba_t){ 0, 0, 0, 0 }));
    iui_rgba_t bdr = active ? tok->border_strong : (iui_rgba_t){ 0, 0, 0, 0 };
    float h = fmaxf(tok->row_sm, 24.0f);
    float inner_w = fmaxf(80.0f, (table_w > 40.0f ? table_w : iui_rem(tok, 24.0f))
                               - tok->space_sm * 2.0f - (float)(col_count > 1u ? col_count - 1u : 0u) * tok->space_sm);

    CLAY(id, {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(h) },
            .padding = { (uint16_t)tok->space_sm, (uint16_t)tok->space_sm, 0, 0 },
            .childGap = (uint16_t)tok->space_sm,
            .childAlignment = { CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
            .layoutDirection = CLAY_LEFT_TO_RIGHT,
        },
        .backgroundColor = iui_clay_color(bg),
        .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_sm),
        .border = { .color = iui_clay_color(bdr), .width = CLAY_BORDER_OUTSIDE(active ? 1u : 0u) },
    }) {
        for (uint32_t i = 0u; i < col_count; i++) {
            float frac = table_col_weight(cols, col_count, i);
            float col_w = fmaxf(20.0f, inner_w * frac - 4.0f);
            char cbuf[128];
            const char *raw = cells[i] ? cells[i] : "";
            if (ctx->measurer) {
                iui_ellipsize_px(cbuf, sizeof(cbuf), raw, ctx->measurer,
                                 (i == 0u && active) ? IUI_FONT_BOLD : IUI_FONT_REGULAR,
                                 th->fs_small, sc, col_w);
            } else {
                snprintf(cbuf, sizeof(cbuf), "%s", raw);
            }
            iui_rgba_t fg = (i == 0u)
                ? (active ? tok->accent_fg : tok->fg_primary)
                : tok->fg_secondary;
            CLAY(CLAY_IDI("IuiTblC", id.id * 31u + i), {
                .layout = {
                    .sizing = { CLAY_SIZING_PERCENT(frac), CLAY_SIZING_FIT(0) },
                    .childAlignment = { cols[i].align_right ? CLAY_ALIGN_X_RIGHT : CLAY_ALIGN_X_LEFT,
                                        CLAY_ALIGN_Y_CENTER },
                },
            }) {
                CLAY_TEXT(iui_dup(ctx->arena, cbuf),
                          IUI_TEXT_LINE((i == 0u && active) ? IUI_FONT_BOLD : IUI_FONT_REGULAR, th->fs_small, fg));
            }
        }
    }
    return clicked;
}

/* ==================== Live Telemetry Sparkline ==================== */

void iui_w_sparkline(iui_ctx_t *ctx, Clay_ElementId id,
                     const float *samples, uint32_t count,
                     const iui_sparkline_opts_t *opts) {
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->arena) return;
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_tone_t tone = (opts && opts->tone != IUI_TONE_DEFAULT) ? opts->tone : IUI_TONE_ACCENT;

    float plot_h = (opts && opts->height_px > 20.0f) ? opts->height_px : iui_rem(tok, 3.5f);
    iui_draw_cmd_t *dc = (ctx->draw && samples && count >= 2u)
        ? iui_draw_pool_alloc(ctx->draw, IUI_DRAW_SPARKLINE)
        : NULL;
    if (dc) {
        dc->samples      = samples;
        dc->sample_count = count;
        dc->sample_min   = opts ? opts->min_v : 0.0f;
        dc->sample_max   = opts ? opts->max_v : 0.0f;
        dc->radius       = (opts && opts->stroke_px > 0.2f) ? opts->stroke_px : 1.15f;
        dc->border_w     = 3.0f;
        dc->tint         = iui_rgba_a(iui_tone_solid(th, tok, tone), 0.96f);
    }

    Clay_ElementId plot_id = CLAY_IDI("IuiSpkPlot", id.id);
    if (Clay_PointerOver(plot_id) && opts && opts->tooltip && opts->tooltip[0]) {
        iui_tip_set(ctx, opts->label && opts->label[0] ? opts->label : "Telemetry", opts->tooltip);
    }

    CLAY(id, {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
            .childGap = (uint16_t)tok->space_xs,
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
        },
    }) {
        if (opts && ((opts->label && opts->label[0]) || (opts->value_text && opts->value_text[0]))) {
            CLAY(CLAY_IDI("IuiSpkHdr", id.id), {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                    .childGap = (uint16_t)tok->space_sm,
                    .childAlignment = { CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
                    .layoutDirection = CLAY_LEFT_TO_RIGHT,
                },
            }) {
                CLAY(CLAY_IDI("IuiSpkL", id.id), {
                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) } },
                }) {
                    if (opts->label && opts->label[0]) {
                        CLAY_TEXT(iui_dup(ctx->arena, opts->label),
                                  IUI_TEXT_LINE(IUI_FONT_SEMIBOLD, th->fs_caption, tok->fg_secondary));
                    }
                }
                if (opts->value_text && opts->value_text[0]) {
                    CLAY_TEXT(iui_dup(ctx->arena, opts->value_text),
                              IUI_TEXT_LINE(IUI_FONT_BOLD, th->fs_caption, iui_tone_fg(tok, tone)));
                }
            }
        }
        CLAY(plot_id, {
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(plot_h) } },
            .backgroundColor = iui_clay_color(tok->surface_card),
            .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_sm),
            .border = { .color = iui_clay_color(tok->border_subtle), .width = CLAY_BORDER_OUTSIDE(1) },
            .custom = { .customData = dc },
        }) {}
    }
}
