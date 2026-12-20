#include "iui_widgets.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

bool iui_w_icon_button(iui_ctx_t *ctx, Clay_ElementId id, const char *glyph,
                       float box_sz, uint16_t glyph_px,
                       iui_btn_variant_t variant, bool active, const char *tooltip) {
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->in) return false;
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_input_state_t *in = ctx->in;

    if (box_sz < 24.0f) box_sz = 24.0f; /* WCAG 2.5.8 target floor */
    float rad = box_sz * 0.5f;

    if (ctx->focus) {
        iui_focus_register(ctx->focus, id.id, IUI_ROLE_BUTTON,
                           ctx->scroll_id, ctx->scope, rad, tooltip ? tooltip : "");
        if (variant == IUI_BTN_SOLID) {
            iui_focus_mark_primary(ctx->focus, id.id);
        }
    }

    bool hovered = Clay_PointerOver(id);
    bool kbd_foc = ctx->focus && iui_focus_is_focused_visible(ctx->focus, id.id);
    if (hovered) {
        if (in->want_cursor == IUI_CURSOR_DEFAULT) in->want_cursor = IUI_CURSOR_POINTER;
        if (tooltip && tooltip[0]) iui_tip_set(ctx, tooltip, NULL);
    } else if (kbd_foc && tooltip && tooltip[0]) {
        iui_tip_set_focused(ctx, id.id, tooltip, NULL);
    }

    bool clicked = hovered && in->ptr_released && !in->ptr_down;
    bool kbd_act = ctx->focus && iui_focus_consume_activate(ctx->focus, id.id);
    if (clicked && ctx->focus) {
        iui_focus_set_focused(ctx->focus, id.id, false);
    }

    iui_rgba_t bg = { 0, 0, 0, 0 };
    iui_rgba_t fg = tok->fg_secondary;
    iui_rgba_t bdr = { 0, 0, 0, 0 };
    uint16_t bdr_w = 0u;

    if (variant == IUI_BTN_SOLID) {
        bg = (hovered || kbd_foc) ? iui_rgba_mix(tok->accent, tok->fg_primary, 0.14f) : tok->accent;
        bg.a = 0.96f;
        fg = iui_wcag_on_color(bg);
    } else if (variant == IUI_BTN_DANGER && active) {
        /* High-contrast neutral plate + >= 7:1 crimson glyph + crisp ring (unmistakable ON state) */
        bg = th->is_dark ? iui_rgba_a(th->bg_dark, 0.90f) : iui_rgba_a(th->bg_card, 0.94f);
        if (hovered || kbd_foc) bg = iui_rgba_mix(bg, th->crimson, 0.14f);
        fg = iui_wcag_adapt_fg(th->crimson, bg, th, 7.0f);
        bdr = iui_rgba_a(fg, 0.85f);
        bdr_w = 2u;
    } else if (variant == IUI_BTN_TINTED || active) {
        /* High-contrast neutral plate + >= 7:1 lifted accent glyph + crisp ring (unmistakable ON state) */
        bg = th->is_dark ? iui_rgba_a(th->bg_dark, 0.90f) : iui_rgba_a(th->bg_card, 0.94f);
        if (hovered || kbd_foc) bg = iui_rgba_mix(bg, tok->accent, 0.14f);
        fg = iui_wcag_adapt_fg(tok->accent, bg, th, 7.0f);
        bdr = iui_rgba_a(fg, 0.85f);
        bdr_w = 2u;
    } else if (variant == IUI_BTN_SURFACE) {
        bg = (hovered || kbd_foc) ? iui_rgba_mix(tok->surface_card, tok->fg_primary, 0.12f) : tok->surface_card;
        bdr = tok->border_subtle;
        bdr_w = 1u;
        fg = (hovered || kbd_foc) ? tok->fg_primary : tok->fg_secondary;
    } else if (hovered || kbd_foc) {
        bg = tok->surface_hover;
        fg = tok->fg_primary;
    }

    CLAY(id, {
        .layout = {
            .sizing = { CLAY_SIZING_FIXED(box_sz), CLAY_SIZING_FIXED(box_sz) },
            .childAlignment = { CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER },
        },
        .backgroundColor = iui_clay_color(bg),
        .cornerRadius = CLAY_CORNER_RADIUS(rad),
        .border = { .color = iui_clay_color(bdr), .width = CLAY_BORDER_OUTSIDE(bdr_w) },
    }) {
        if (glyph && glyph[0]) {
            CLAY_TEXT(iui_str(glyph), IUI_TEXT_LINE(IUI_FONT_ICON, glyph_px, fg));
        }
    }

    return clicked || kbd_act;
}

bool iui_w_button(iui_ctx_t *ctx, Clay_ElementId id, const char *glyph,
                  Clay_String label, iui_btn_variant_t variant,
                  bool active, bool grow_x, const char *tooltip) {
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->in) return false;
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_input_state_t *in = ctx->in;

    const char *a11y = (tooltip && tooltip[0]) ? tooltip : (label.chars ? label.chars : "");
    if (ctx->focus) {
        iui_focus_register(ctx->focus, id.id, IUI_ROLE_BUTTON,
                           ctx->scroll_id, ctx->scope, 8.0f, a11y);
    }

    bool hovered = Clay_PointerOver(id);
    bool kbd_foc = ctx->focus && iui_focus_is_focused_visible(ctx->focus, id.id);
    if (hovered) {
        if (in->want_cursor == IUI_CURSOR_DEFAULT) in->want_cursor = IUI_CURSOR_POINTER;
        if (tooltip && tooltip[0]) iui_tip_set(ctx, tooltip, NULL);
    } else if (kbd_foc && tooltip && tooltip[0]) {
        iui_tip_set_focused(ctx, id.id, tooltip, NULL);
    }

    bool clicked = hovered && in->ptr_released && !in->ptr_down;
    bool kbd_act = ctx->focus && iui_focus_consume_activate(ctx->focus, id.id);
    if (clicked && ctx->focus) {
        iui_focus_set_focused(ctx->focus, id.id, false);
    }

    iui_rgba_t bg = tok->surface_card;
    iui_rgba_t fg = tok->fg_secondary;
    iui_rgba_t bdr = tok->border_subtle;

    if (variant == IUI_BTN_SOLID) {
        bg = (hovered || kbd_foc) ? iui_rgba_mix(tok->accent, tok->fg_primary, 0.12f) : tok->accent;
        bg.a = 0.96f;
        bdr = iui_rgba_a(tok->accent_fg, 0.72f);
        fg = iui_wcag_on_color(bg);
    } else if (variant == IUI_BTN_DANGER && active) {
        bg = iui_surface_tinted(th, th->crimson);
        bdr = iui_rgba_a(tok->danger_fg, 0.58f);
        fg = tok->danger_fg;
    } else if (variant == IUI_BTN_TINTED || active) {
        bg = tok->surface_tinted;
        if (hovered || kbd_foc) bg = iui_rgba_mix(bg, tok->accent, 0.12f);
        bdr = iui_rgba_a(tok->accent_fg, 0.58f);
        fg = tok->accent_fg;
    } else if (variant == IUI_BTN_GHOST) {
        bg = (hovered || kbd_foc) ? tok->surface_hover : (iui_rgba_t){ 0, 0, 0, 0 };
        bdr = (iui_rgba_t){ 0, 0, 0, 0 };
        fg = (hovered || kbd_foc) ? tok->fg_primary : tok->fg_secondary;
    } else if (hovered || kbd_foc) {
        bg = iui_rgba_mix(tok->surface_card, tok->fg_primary, 0.12f);
        bdr = iui_rgba_a(tok->fg_primary, 0.24f);
        fg = tok->fg_primary;
    }

    CLAY(id, {
        .layout = {
            .sizing = { grow_x ? CLAY_SIZING_GROW(0) : CLAY_SIZING_FIT(0),
                        CLAY_SIZING_FIXED(tok->pill_h) },
            .padding = { 7, 7, 0, 0 },
            .childGap = 5,
            .childAlignment = { CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER },
            .layoutDirection = CLAY_LEFT_TO_RIGHT,
        },
        .backgroundColor = iui_clay_color(bg),
        .cornerRadius = CLAY_CORNER_RADIUS(8),
        .border = { .color = iui_clay_color(bdr), .width = CLAY_BORDER_OUTSIDE(bdr.a > 0.01f ? 1u : 0u) },
    }) {
        if (glyph && glyph[0]) {
            CLAY_TEXT(iui_str(glyph), IUI_TEXT_LINE(IUI_FONT_ICON, th->fs_small, fg));
        }
        if (label.length > 0) {
            CLAY_TEXT(label, IUI_TEXT_LINE(active ? IUI_FONT_SEMIBOLD : IUI_FONT_REGULAR,
                                           th->fs_caption, fg));
        }
    }

    return clicked || kbd_act;
}

int iui_w_chip_flow(iui_ctx_t *ctx, int base_id,
                    const iui_chip_item_t *items, uint32_t count,
                    float avail_w, float max_chip_w, uint32_t max_rows) {
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->arena || !items || count == 0u) return -1;
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    float sc = (ctx->in && ctx->in->scale > 0.25f) ? ctx->in->scale : 1.0f;
    float gap = 6.0f;
    float row_limit = fmaxf(80.0f, avail_w);
    float chip_cap = (max_chip_w > 40.0f) ? fminf(row_limit, max_chip_w) : row_limit;

    /* Pre-measure & ellipsize each chip so row packing matches Clay's layout 1:1 */
    float widths[32];
    bool truncated[32];
    char labels[32][160];
    uint32_t n = (count > 32u) ? 32u : count;
    float glyph_pad = ceilf((float)th->fs_small * 1.1f) + 5.0f;

    for (uint32_t i = 0; i < n; i++) {
        const char *raw = items[i].label ? items[i].label : "";
        bool has_glyph = (items[i].glyph && items[i].glyph[0]);
        float extra_w = 16.0f + (has_glyph ? glyph_pad : 0.0f);
        float max_txt_w = fmaxf(24.0f, chip_cap - extra_w);
        uint16_t fid = items[i].active ? IUI_FONT_SEMIBOLD : IUI_FONT_REGULAR;

        float raw_w = 0.0f, raw_h = 0.0f;
        iui_measure_text_px(ctx->measurer, fid, th->fs_caption, sc, raw, &raw_w, &raw_h);
        if (raw_w > max_txt_w) {
            iui_ellipsize_px(labels[i], sizeof(labels[i]), raw, ctx->measurer,
                             fid, th->fs_caption, sc, max_txt_w);
            truncated[i] = true;
            iui_measure_text_px(ctx->measurer, fid, th->fs_caption, sc, labels[i], &raw_w, &raw_h);
        } else {
            snprintf(labels[i], sizeof(labels[i]), "%s", raw);
            truncated[i] = false;
        }
        widths[i] = ceilf(raw_w + extra_w + 2.0f);
        if (widths[i] > row_limit) widths[i] = row_limit;
    }

    int activated = -1;
    uint32_t idx = 0u;
    uint32_t row = 0u;

    CLAY(CLAY_IDI("IuiChipFlow", base_id), {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
            .childGap = 6,
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
        },
    }) {
        while (idx < n && (max_rows == 0u || row < max_rows)) {
            uint32_t start = idx;
            float used = 0.0f;
            while (idx < n) {
                float add = (idx == start) ? widths[idx] : (gap + widths[idx]);
                if (idx > start && used + add > row_limit) break;
                used += add;
                idx++;
            }
            if (idx == start) idx++; /* Always place at least one chip per row */

            CLAY(CLAY_IDI("IuiChipRow", base_id * 16 + (int)row), {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                    .childGap = (uint16_t)gap,
                    .childAlignment = { CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
                    .layoutDirection = CLAY_LEFT_TO_RIGHT,
                },
            }) {
                for (uint32_t k = start; k < idx; k++) {
                    const char *tip = items[k].tooltip;
                    if (!tip && truncated[k]) tip = items[k].label;
                    if (iui_w_button(ctx, CLAY_IDI("IuiChip", base_id * 64 + (int)k),
                                     items[k].glyph,
                                     labels[k][0] ? iui_dup(ctx->arena, labels[k]) : iui_str(""),
                                     items[k].variant, items[k].active, false, tip)) {
                        activated = (int)k;
                    }
                }
            }
            row++;
        }
    }

    (void)tok;
    return activated;
}

void iui_w_artwork(iui_ctx_t *ctx, Clay_ElementId id,
                   const iui_image_slot_t *slot,
                   float size, float radius, bool dimmed,
                   const char *fallback_glyph) {
    if (!ctx || !ctx->theme || !ctx->tok) return;
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    if (size < 16.0f) size = 16.0f;

    if (slot && slot->state == IUI_IMG_READY && ctx->draw) {
        iui_draw_cmd_t *dc = iui_draw_pool_alloc(ctx->draw, IUI_DRAW_ARTWORK);
        if (dc) {
            dc->art        = slot;
            dc->radius     = radius;
            dc->border_w   = 1.0f;
            dc->dimmed     = dimmed;
            dc->tint       = dimmed ? (iui_rgba_t){ 1.0f, 1.0f, 1.0f, 0.55f }
                                    : (iui_rgba_t){ 1.0f, 1.0f, 1.0f, 1.0f };
            dc->border_col = iui_rgba_a(th->fg, th->is_dark ? 0.16f : 0.14f);
        }
        CLAY(id, {
            .layout = { .sizing = { CLAY_SIZING_FIXED(size), CLAY_SIZING_FIXED(size) } },
            .custom = { .customData = dc },
        }) {}
    } else {
        uint16_t gpx = (size >= iui_rem(tok, 4.0f)) ? th->fs_title : th->fs_small;
        CLAY(id, {
            .layout = {
                .sizing = { CLAY_SIZING_FIXED(size), CLAY_SIZING_FIXED(size) },
                .childAlignment = { CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER },
            },
            .backgroundColor = iui_clay_color(tok->surface_card),
            .cornerRadius = CLAY_CORNER_RADIUS(radius),
            .border = { .color = iui_clay_color(tok->border_subtle), .width = CLAY_BORDER_OUTSIDE(1) },
        }) {
            if (fallback_glyph && fallback_glyph[0]) {
                CLAY_TEXT(iui_str(fallback_glyph), IUI_TEXT_LINE(IUI_FONT_ICON, gpx, tok->fg_tertiary));
            }
        }
    }
}

void iui_w_badge(iui_ctx_t *ctx, Clay_ElementId id, const char *text,
                 iui_rgba_t tint_bg, iui_rgba_t text_fg, uint16_t font_px, bool bold) {
    if (!ctx || !ctx->theme || !text || !text[0]) return;
    float min_w = 0.0f;
    if (ctx->measurer) {
        float tw = 0.0f, th = 0.0f;
        float sc = (ctx->in && ctx->in->scale > 0.25f) ? ctx->in->scale : 1.0f;
        iui_measure_text_px(ctx->measurer, bold ? IUI_FONT_BOLD : IUI_FONT_SEMIBOLD,
                            font_px, sc, text, &tw, &th);
        min_w = ceilf(tw) + 16.0f;
    }
    CLAY(id, {
        .layout = {
            .sizing = { min_w > 0.0f ? CLAY_SIZING_FIT(min_w) : CLAY_SIZING_FIT(0), CLAY_SIZING_FIT(0) },
            .padding = { 7, 7, 2, 2 },
            .childAlignment = { CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER },
        },
        .backgroundColor = iui_clay_color(tint_bg),
        .cornerRadius = CLAY_CORNER_RADIUS(6),
        .border = { .color = iui_clay_color(iui_rgba_a(text_fg, 0.38f)), .width = CLAY_BORDER_OUTSIDE(1) },
    }) {
        CLAY_TEXT(ctx->arena ? iui_dup(ctx->arena, text) : iui_str(text),
                  IUI_TEXT_LINE(bold ? IUI_FONT_BOLD : IUI_FONT_SEMIBOLD, font_px, text_fg));
    }
}

bool iui_w_list_row(iui_ctx_t *ctx, Clay_ElementId id,
                    const char *title, const char *subtitle, const char *meta,
                    bool active, bool show_dot, float row_h, float max_text_w) {
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->in || !ctx->arena) return false;
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_input_state_t *in = ctx->in;

    if (ctx->focus) {
        iui_focus_register(ctx->focus, id.id, IUI_ROLE_LIST_ROW,
                           ctx->scroll_id, ctx->scope, 8.0f, title ? title : "");
    }

    bool hovered = Clay_PointerOver(id);
    bool kbd_foc = ctx->focus && iui_focus_is_focused_visible(ctx->focus, id.id);
    if (hovered) {
        if (in->want_cursor == IUI_CURSOR_DEFAULT) in->want_cursor = IUI_CURSOR_POINTER;
        if (title && title[0]) iui_tip_set(ctx, title, subtitle);
    } else if (kbd_foc && title && title[0]) {
        iui_tip_set_focused(ctx, id.id, title, subtitle);
    }

    bool clicked = hovered && in->ptr_released && !in->ptr_down;
    bool kbd_act = ctx->focus && iui_focus_consume_activate(ctx->focus, id.id);
    if (clicked && ctx->focus) {
        iui_focus_set_focused(ctx->focus, id.id, false);
    }

    uint16_t sub_fs = (uint16_t)(th->fs_caption > 10 ? th->fs_caption - 1 : 9);
    char el_title[160], el_sub[160];
    iui_ellipsize_px(el_title, sizeof(el_title), title ? title : "", ctx->measurer,
                     active ? IUI_FONT_SEMIBOLD : IUI_FONT_REGULAR,
                     th->fs_caption, in->scale, max_text_w);
    if (subtitle && subtitle[0]) {
        iui_ellipsize_px(el_sub, sizeof(el_sub), subtitle, ctx->measurer,
                         IUI_FONT_REGULAR, sub_fs, in->scale, max_text_w);
    } else {
        el_sub[0] = '\0';
    }

    iui_rgba_t rbg = active ? tok->surface_tinted
                            : ((hovered || kbd_foc) ? tok->surface_hover : (iui_rgba_t){ 0, 0, 0, 0 });
    iui_rgba_t rbdr = active ? iui_rgba_a(tok->accent_fg, 0.50f) : (iui_rgba_t){ 0, 0, 0, 0 };

    CLAY(id, {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(row_h > 24.0f ? row_h : tok->row_sm) },
            .padding = { 8, 8, 3, 3 },
            .childGap = 8,
            .childAlignment = { CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
            .layoutDirection = CLAY_LEFT_TO_RIGHT,
        },
        .backgroundColor = iui_clay_color(rbg),
        .cornerRadius = CLAY_CORNER_RADIUS(8),
        .border = { .color = iui_clay_color(rbdr), .width = CLAY_BORDER_OUTSIDE(rbdr.a > 0.01f ? 1u : 0u) },
    }) {
        if (show_dot) {
            CLAY(CLAY_IDI("IuiRowDot", (int)(id.id & 0xFFFFu)), {
                .layout = { .sizing = { CLAY_SIZING_FIXED(7), CLAY_SIZING_FIXED(7) } },
                .backgroundColor = iui_clay_color(active ? tok->accent_fg : iui_rgba_a(tok->fg_primary, 0.35f)),
                .cornerRadius = CLAY_CORNER_RADIUS(4),
            }) {}
        }
        CLAY(CLAY_IDI("IuiRowMeta", (int)(id.id & 0xFFFFu)), {
            .layout = {
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                .childGap = 1,
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
            },
        }) {
            CLAY_TEXT(iui_dup(ctx->arena, el_title),
                      IUI_TEXT_LINE(active ? IUI_FONT_SEMIBOLD : IUI_FONT_REGULAR,
                                    th->fs_caption,
                                    (active || hovered || kbd_foc) ? tok->fg_primary : tok->fg_secondary));
            if (el_sub[0]) {
                CLAY_TEXT(iui_dup(ctx->arena, el_sub),
                          IUI_TEXT_LINE(IUI_FONT_REGULAR, sub_fs, tok->fg_tertiary));
            }
        }
        if (meta && meta[0]) {
            CLAY_TEXT(iui_dup(ctx->arena, meta),
                      IUI_TEXT_LINE(IUI_FONT_REGULAR, sub_fs, tok->fg_tertiary));
        }
    }

    return clicked || kbd_act;
}

static float tf_measure_slice(const iui_text_measurer_t *m, uint16_t font_px,
                              float scale, const char *s, int nbytes) {
    if (!m || !s || nbytes <= 0) return 0.0f;
    char tmp[IUI_TEXTFIELD_CAP + IUI_TEXTFIELD_PRE_CAP + 4];
    if (nbytes >= (int)sizeof(tmp)) nbytes = (int)sizeof(tmp) - 1;
    memcpy(tmp, s, (size_t)nbytes);
    tmp[nbytes] = '\0';
    float w = 0.0f, h = 0.0f;
    iui_measure_text_px(m, IUI_FONT_REGULAR, font_px, scale, tmp, &w, &h);
    (void)h;
    return w;
}

bool iui_w_textfield(iui_ctx_t *ctx, Clay_ElementId id, iui_textfield_t *tf,
                     bool grow_x, const char *leading_glyph, const char *a11y_label) {
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->in || !ctx->arena || !tf) return false;
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_input_state_t *in = ctx->in;
    float sc = (in->scale > 0.25f) ? in->scale : 1.0f;

    if (ctx->focus) {
        iui_focus_register(ctx->focus, id.id, IUI_ROLE_TEXTFIELD,
                           ctx->scroll_id, ctx->scope, 8.0f,
                           a11y_label ? a11y_label : tf->placeholder);
    }

    bool hovered = Clay_PointerOver(id);
    if (hovered && in->want_cursor == IUI_CURSOR_DEFAULT) {
        in->want_cursor = IUI_CURSOR_TEXT;
    }

    int sub_id = (int)(id.id & 0x3fffffffu);
    Clay_ElementId txt_box_id = CLAY_IDI("IuiTfBox", sub_id);
    Clay_ElementData box_ed = Clay_GetElementData(txt_box_id);
    float vis_w = (box_ed.found && box_ed.boundingBox.width > 20.0f) ? box_ed.boundingBox.width : 0.0f;

    bool clicked = hovered && in->ptr_pressed;
    if (in->ptr_pressed && !hovered) {
        if (tf->focused) {
            tf->focused = false;
            tf->sel_anchor = -1;
        }
        if (ctx->focus && iui_focus_is_focused(ctx->focus, id.id)) {
            iui_focus_set_focused(ctx->focus, 0u, false);
        }
    }

    int cpos = tf->cursor;
    if (cpos < 0) cpos = 0;
    if (cpos > tf->len) cpos = tf->len;

    /* Compute horizontal caret-tracking scroll offset using previous frame's measured width */
    float pre_caret_x = tf_measure_slice(ctx->measurer, th->fs_body, sc, tf->buf, cpos);
    float preedit_w = (tf->preedit_len > 0)
        ? tf_measure_slice(ctx->measurer, th->fs_body, sc, tf->preedit, tf->preedit_len)
        : 0.0f;
    float caret_x = pre_caret_x + preedit_w;
    float scroll_x = 0.0f;
    if (vis_w > 24.0f && caret_x + 6.0f > vis_w) {
        scroll_x = (caret_x + 6.0f) - vis_w;
    }

    /* Click inside textfield: focus & place caret at exact clicked UTF-8 codepoint */
    if (clicked) {
        tf->focused = true;
        tf->sel_anchor = -1;
        if (ctx->focus) {
            iui_focus_set_focused(ctx->focus, id.id, false);
        }
        if (box_ed.found && tf->len > 0) {
            float rel_x = (in->ptr_x - box_ed.boundingBox.x) + scroll_x;
            if (rel_x <= 0.0f) {
                tf->cursor = 0;
            } else {
                int best = tf->len;
                float prev_w = 0.0f;
                int pos = 0;
                while (pos < tf->len) {
                    int next = iui_utf8_next_cp(tf->buf, tf->len, pos);
                    float nw = tf_measure_slice(ctx->measurer, th->fs_body, sc, tf->buf, next);
                    if (rel_x < (prev_w + nw) * 0.5f) {
                        best = pos;
                        break;
                    }
                    prev_w = nw;
                    pos = next;
                }
                tf->cursor = best;
                cpos = best;
                pre_caret_x = tf_measure_slice(ctx->measurer, th->fs_body, sc, tf->buf, cpos);
                caret_x = pre_caret_x + preedit_w;
                scroll_x = (vis_w > 24.0f && caret_x + 6.0f > vis_w) ? ((caret_x + 6.0f) - vis_w) : 0.0f;
            }
        }
    }

    bool is_foc = tf->focused || (ctx->focus && iui_focus_is_focused(ctx->focus, id.id));

    /* Build clean display text (NEVER inject literal '|' pipe characters!) */
    char disp[IUI_TEXTFIELD_CAP + IUI_TEXTFIELD_PRE_CAP + 4];
    bool empty = (tf->len == 0 && tf->preedit_len == 0);
    if (empty) {
        snprintf(disp, sizeof(disp), "%s", tf->placeholder);
    } else if (tf->preedit_len > 0) {
        snprintf(disp, sizeof(disp), "%.*s%s%s",
                 cpos, tf->buf, tf->preedit, tf->buf + cpos);
    } else {
        snprintf(disp, sizeof(disp), "%s", tf->buf);
    }

    /* Check visibility against enclosing scroll viewport so floating caret never pokes outside */
    bool caret_vis = is_foc;
    if (caret_vis && ctx->scroll_id != 0u && box_ed.found && box_ed.boundingBox.height > 0.0f) {
        Clay_ElementData sc_ed = Clay_GetElementData((Clay_ElementId){ .id = ctx->scroll_id });
        if (sc_ed.found && sc_ed.boundingBox.height > 0.0f) {
            float cy = box_ed.boundingBox.y + box_ed.boundingBox.height * 0.5f;
            if (cy < sc_ed.boundingBox.y + 4.0f || cy > sc_ed.boundingBox.y + sc_ed.boundingBox.height - 4.0f) {
                caret_vis = false;
            }
        }
    }

    int16_t overlay_z = (ctx->scope == IUI_FOCUS_SCOPE_MODAL) ? 95 : 5;
    float caret_h = roundf((float)th->fs_body * 1.18f);
    if (caret_h > tok->input_h - 8.0f) caret_h = tok->input_h - 8.0f;
    if (caret_h < 12.0f) caret_h = 12.0f;

    iui_rgba_t bg = is_foc ? tok->surface_elevated : tok->surface_card;
    iui_rgba_t bdr = is_foc ? tok->accent_fg : (hovered ? iui_rgba_a(tok->fg_primary, 0.28f) : tok->border_subtle);
    iui_rgba_t fg = empty ? tok->fg_tertiary : tok->fg_primary;

    CLAY(id, {
        .layout = {
            .sizing = { grow_x ? CLAY_SIZING_GROW(0) : CLAY_SIZING_FIXED(iui_rem(tok, 16.0f)),
                        CLAY_SIZING_FIXED(tok->input_h) },
            .padding = { 10, 10, 0, 0 },
            .childGap = 8,
            .childAlignment = { CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
            .layoutDirection = CLAY_LEFT_TO_RIGHT,
        },
        .backgroundColor = iui_clay_color(bg),
        .cornerRadius = CLAY_CORNER_RADIUS(8),
        .border = { .color = iui_clay_color(bdr), .width = CLAY_BORDER_OUTSIDE(is_foc ? 2u : 1u) },
    }) {
        if (leading_glyph && leading_glyph[0]) {
            CLAY_TEXT(iui_str(leading_glyph),
                      IUI_TEXT_LINE(IUI_FONT_ICON, th->fs_small, is_foc ? tok->accent_fg : tok->fg_tertiary));
        }

        /* Horizontally clipped inner text viewport (prevents long input from overflowing buttons!) */
        CLAY(txt_box_id, {
            .layout = {
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                .childAlignment = { CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
                .layoutDirection = CLAY_LEFT_TO_RIGHT,
            },
            .clip = { .horizontal = true, .childOffset = { -scroll_x, 0.0f } },
        }) {
            CLAY_TEXT(iui_dup(ctx->arena, disp), IUI_TEXT_LINE(IUI_FONT_REGULAR, th->fs_body, fg));

            /* Selection highlight behind selected range */
            if (caret_vis && !empty && iui_textfield_has_selection(tf)) {
                int s0 = 0, s1 = 0;
                iui_textfield_selection_range(tf, &s0, &s1);
                float x0 = tf_measure_slice(ctx->measurer, th->fs_body, sc, tf->buf, s0) - scroll_x;
                float x1 = tf_measure_slice(ctx->measurer, th->fs_body, sc, tf->buf, s1) - scroll_x;
                float sw = x1 - x0;
                if (sw > 1.0f) {
                    CLAY(CLAY_IDI("IuiTfSel", sub_id), {
                        .layout = { .sizing = { CLAY_SIZING_FIXED(sw), CLAY_SIZING_FIXED(caret_h) } },
                        .backgroundColor = iui_clay_color(iui_rgba_a(tok->accent_fg, 0.28f)),
                        .cornerRadius = CLAY_CORNER_RADIUS(3),
                        .floating = {
                            .attachTo = CLAY_ATTACH_TO_PARENT,
                            .attachPoints = {
                                .element = CLAY_ATTACH_POINT_LEFT_CENTER,
                                .parent  = CLAY_ATTACH_POINT_LEFT_CENTER,
                            },
                            .offset = { x0, 0.0f },
                            .zIndex = (int16_t)(overlay_z - 1),
                            .pointerCaptureMode = CLAY_POINTER_CAPTURE_MODE_PASSTHROUGH,
                            .clipTo = CLAY_CLIP_TO_ATTACHED_PARENT,
                        },
                    }) {}
                }
            }

            /* Subtle accent underline under active IME preedit span */
            if (caret_vis && tf->preedit_len > 0 && preedit_w > 1.0f) {
                CLAY(CLAY_IDI("IuiTfPre", sub_id), {
                    .layout = { .sizing = { CLAY_SIZING_FIXED(preedit_w), CLAY_SIZING_FIXED(2) } },
                    .backgroundColor = iui_clay_color(tok->accent_fg),
                    .floating = {
                        .attachTo = CLAY_ATTACH_TO_PARENT,
                        .attachPoints = {
                            .element = CLAY_ATTACH_POINT_LEFT_CENTER,
                            .parent  = CLAY_ATTACH_POINT_LEFT_CENTER,
                        },
                        .offset = { pre_caret_x - scroll_x, caret_h * 0.5f },
                        .zIndex = overlay_z,
                        .pointerCaptureMode = CLAY_POINTER_CAPTURE_MODE_PASSTHROUGH,
                        .clipTo = CLAY_CLIP_TO_ATTACHED_PARENT,
                    },
                }) {}
            }

            /* Crisp 2px analytical vertical caret bar (zero text shift, zero pipe hack!) */
            if (caret_vis) {
                float cx = empty ? 0.0f : (caret_x - scroll_x);
                if (cx < 0.0f) cx = 0.0f;
                CLAY(CLAY_IDI("IuiTfCur", sub_id), {
                    .layout = { .sizing = { CLAY_SIZING_FIXED(2), CLAY_SIZING_FIXED(caret_h) } },
                    .backgroundColor = iui_clay_color(tok->accent_fg),
                    .cornerRadius = CLAY_CORNER_RADIUS(1),
                    .floating = {
                        .attachTo = CLAY_ATTACH_TO_PARENT,
                        .attachPoints = {
                            .element = CLAY_ATTACH_POINT_LEFT_CENTER,
                            .parent  = CLAY_ATTACH_POINT_LEFT_CENTER,
                        },
                        .offset = { cx, 0.0f },
                        .zIndex = overlay_z,
                        .pointerCaptureMode = CLAY_POINTER_CAPTURE_MODE_PASSTHROUGH,
                        .clipTo = CLAY_CLIP_TO_ATTACHED_PARENT,
                    },
                }) {}
            }
        }
    }

    return clicked;
}

bool iui_w_toggle_row(iui_ctx_t *ctx, Clay_ElementId id,
                      const char *label, const char *subtitle,
                      bool checked, const char *tooltip) {
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->in || !ctx->arena) return false;
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_input_state_t *in = ctx->in;

    const char *a11y = (tooltip && tooltip[0]) ? tooltip : (label ? label : "Toggle");
    if (ctx->focus) {
        iui_focus_register(ctx->focus, id.id, IUI_ROLE_TOGGLE,
                           ctx->scroll_id, ctx->scope, 8.0f, a11y);
        iui_focus_set_value(ctx->focus, id.id, checked ? "on" : "off");
    }

    bool hov = Clay_PointerOver(id);
    if (hov && in->want_cursor == IUI_CURSOR_DEFAULT) in->want_cursor = IUI_CURSOR_POINTER;
    bool kfoc = ctx->focus && iui_focus_is_focused_visible(ctx->focus, id.id);
    if (hov && tooltip && tooltip[0]) iui_tip_set(ctx, tooltip, NULL);
    else if (kfoc && tooltip && tooltip[0]) iui_tip_set_focused(ctx, id.id, tooltip, NULL);

    bool clicked = hov && in->ptr_released && !in->ptr_down;
    bool kbd_act = ctx->focus && iui_focus_consume_activate(ctx->focus, id.id);
    if (clicked && ctx->focus) iui_focus_set_focused(ctx->focus, id.id, false);
    bool activated = clicked || kbd_act;

    float sw_w = roundf(36.0f * tok->ctl_scale);
    float sw_h = roundf(20.0f * tok->ctl_scale);
    float knob = sw_h - 6.0f;
    if (knob < 10.0f) knob = 10.0f;

    iui_rgba_t bg = (hov || kfoc) ? tok->surface_hover : tok->surface_card;
    iui_rgba_t bdr = checked ? iui_rgba_a(tok->accent_fg, 0.40f) : tok->border_subtle;
    iui_rgba_t track_bg = checked ? tok->accent : iui_rgba_a(tok->fg_primary, 0.16f);
    iui_rgba_t track_bdr = checked ? tok->accent_fg : iui_rgba_a(tok->fg_primary, 0.24f);
    iui_rgba_t knob_col = checked ? iui_wcag_on_color(tok->accent) : tok->fg_secondary;

    CLAY(id, {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(tok->row_md) },
            .padding = { 10, 10, 7, 7 },
            .childGap = 10,
            .childAlignment = { CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
            .layoutDirection = CLAY_LEFT_TO_RIGHT,
        },
        .backgroundColor = iui_clay_color(bg),
        .cornerRadius = CLAY_CORNER_RADIUS(9),
        .border = { .color = iui_clay_color(bdr), .width = CLAY_BORDER_OUTSIDE(1) },
    }) {
        CLAY(CLAY_IDI("IuiTogTxt", (int)(id.id & 0x7fffffffu)), {
            .layout = {
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                .childGap = 2,
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
            },
        }) {
            if (label && label[0]) {
                CLAY_TEXT(iui_dup(ctx->arena, label), ((Clay_TextElementConfig){
                    .fontId = IUI_FONT_SEMIBOLD,
                    .fontSize = th->fs_small,
                    .textColor = iui_clay_color(tok->fg_primary),
                    .wrapMode = CLAY_TEXT_WRAP_WORDS,
                }));
            }
            if (subtitle && subtitle[0]) {
                CLAY_TEXT(iui_dup(ctx->arena, subtitle), ((Clay_TextElementConfig){
                    .fontId = IUI_FONT_REGULAR,
                    .fontSize = th->fs_caption,
                    .textColor = iui_clay_color(tok->fg_tertiary),
                    .wrapMode = CLAY_TEXT_WRAP_WORDS,
                }));
            }
        }

        CLAY(CLAY_IDI("IuiTogTrack", (int)(id.id & 0x7fffffffu)), {
            .layout = {
                .sizing = { CLAY_SIZING_FIXED(sw_w), CLAY_SIZING_FIXED(sw_h) },
                .padding = { 3, 3, 3, 3 },
                .childAlignment = { checked ? CLAY_ALIGN_X_RIGHT : CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
                .layoutDirection = CLAY_LEFT_TO_RIGHT,
            },
            .backgroundColor = iui_clay_color(track_bg),
            .cornerRadius = CLAY_CORNER_RADIUS(sw_h * 0.5f),
            .border = { .color = iui_clay_color(track_bdr), .width = CLAY_BORDER_OUTSIDE(1) },
        }) {
            CLAY(CLAY_IDI("IuiTogKnob", (int)(id.id & 0x7fffffffu)), {
                .layout = { .sizing = { CLAY_SIZING_FIXED(knob), CLAY_SIZING_FIXED(knob) } },
                .backgroundColor = iui_clay_color(knob_col),
                .cornerRadius = CLAY_CORNER_RADIUS(knob * 0.5f),
            }) {}
        }
    }
    return activated;
}

void iui_w_toast_overlay(iui_ctx_t *ctx, const iui_toast_state_t *toast,
                         float win_w, float win_h, float bottom_margin, double now_ms) {
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->arena || !ctx->measurer) return;
    if (!iui_toast_is_visible(toast, now_ms)) return;

    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    float fs = tok->fs;

    float max_w = fmaxf(140.0f, fminf(win_w - 28.0f, roundf(360.0f * fs)));
    float text_w = 0.0f, text_h = 0.0f;
    float sc = (ctx->in && ctx->in->scale > 0.25f) ? ctx->in->scale : 1.0f;
    iui_measure_text_px(ctx->measurer, IUI_FONT_SEMIBOLD, th->fs_caption, sc,
                        toast->message, &text_w, &text_h);
    (void)text_h;
    float pill_w = fminf(max_w, ceilf(text_w + 42.0f));
    float pill_h = fmaxf(30.0f, roundf(30.0f * tok->ctl_scale));
    float tx = floorf((win_w - pill_w) * 0.5f);
    float ty = floorf(win_h - bottom_margin - pill_h);
    if (ty < 8.0f) ty = 8.0f;

    char ell[192];
    iui_ellipsize_px(ell, sizeof(ell), toast->message, ctx->measurer,
                     IUI_FONT_SEMIBOLD, th->fs_caption, sc, pill_w - 38.0f);

    CLAY(CLAY_ID("IuiToastOverlay"), {
        .layout = {
            .sizing = { CLAY_SIZING_FIXED(pill_w), CLAY_SIZING_FIXED(pill_h) },
            .padding = { 12, 12, 0, 0 },
            .childGap = 6,
            .childAlignment = { CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER },
            .layoutDirection = CLAY_LEFT_TO_RIGHT,
        },
        .backgroundColor = iui_clay_color(tok->surface_popover),
        .cornerRadius = CLAY_CORNER_RADIUS(pill_h * 0.5f),
        .border = { .color = iui_clay_color(tok->accent_fg), .width = CLAY_BORDER_OUTSIDE(1) },
        .floating = {
            .attachTo = CLAY_ATTACH_TO_ROOT,
            .offset = { tx, ty },
            .zIndex = 85,
        },
    }) {
        CLAY_TEXT(iui_str("\xe2\x9c\x93"), IUI_TEXT_LINE(IUI_FONT_SEMIBOLD, th->fs_caption, tok->accent_fg));
        CLAY_TEXT(iui_dup(ctx->arena, ell), IUI_TEXT_LINE(IUI_FONT_SEMIBOLD, th->fs_caption, tok->fg_primary));
    }
}

void iui_w_tooltip_overlay(iui_ctx_t *ctx, float win_w, float win_h, float col_w) {
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->in || !ctx->tip || !ctx->arena) return;
    if (ctx->focus && ctx->focus->active_scope != IUI_FOCUS_SCOPE_MAIN) return;
    const iui_tooltip_state_t *tip = ctx->tip;
    if (!tip->visible || !tip->title[0]) return;
    if (!tip->from_keyboard && ctx->in->ptr_x < -500.0f) return;

    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    const iui_input_state_t *in = ctx->in;

    float tip_max_w = fminf(fminf(win_w - iui_rem(tok, 1.5f), col_w - tok->space_lg), iui_rem(tok, 20.0f));
    if (tip_max_w < iui_rem(tok, 8.0f)) tip_max_w = fmaxf(iui_rem(tok, 6.0f), win_w - iui_rem(tok, 1.25f));

    float est_tw = 0.0f, est_th = 0.0f;
    iui_measure_text_px(ctx->measurer, IUI_FONT_SEMIBOLD, th->fs_caption, in->scale,
                        tip->title, &est_tw, &est_th);
    float tip_box_w = fminf(tip_max_w, fmaxf(iui_rem(tok, 5.5f), ceilf(est_tw) + iui_rem(tok, 1.25f)));
    float tip_box_h = iui_rem(tok, tip->sub[0] ? 3.5f : 2.1f);
    float max_y = (win_h > iui_rem(tok, 8.0f)) ? win_h : iui_rem(tok, 32.0f);

    float ax = tip->from_keyboard ? (tip->anchor_x + tip->anchor_w * 0.5f) : in->ptr_x;
    float ay_top = tip->from_keyboard ? tip->anchor_y : in->ptr_y;
    float ay_bot = tip->from_keyboard ? (tip->anchor_y + tip->anchor_h) : (in->ptr_y + 18.0f);

    float tx = iui_clampf(ax - tip_box_w * 0.5f, 10.0f, fmaxf(10.0f, win_w - tip_box_w - 10.0f));
    float ty = (ay_top > tip_box_h + 18.0f)
        ? (ay_top - tip_box_h - 8.0f)
        : (ay_bot + 8.0f);
    ty = iui_clampf(ty, 8.0f, fmaxf(8.0f, max_y - tip_box_h - 8.0f));

    CLAY(CLAY_ID("IuiTooltip"), {
        .layout = {
            .sizing = { CLAY_SIZING_FIT(0, tip_max_w), CLAY_SIZING_FIT(0) },
            .padding = { 9, 9, 6, 6 },
            .childGap = 2,
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
        },
        .backgroundColor = iui_clay_color(tok->surface_popover),
        .cornerRadius = CLAY_CORNER_RADIUS(8),
        .border = { .color = iui_clay_color(iui_rgba_a(tok->accent_fg, 0.48f)), .width = CLAY_BORDER_OUTSIDE(1) },
        .floating = {
            .attachTo = CLAY_ATTACH_TO_ROOT,
            .offset = { tx, ty },
            .zIndex = 60,
            .pointerCaptureMode = CLAY_POINTER_CAPTURE_MODE_PASSTHROUGH,
        },
    }) {
        CLAY_TEXT(iui_dup(ctx->arena, tip->title), CLAY_TEXT_CONFIG({
            .fontId = IUI_FONT_SEMIBOLD,
            .fontSize = th->fs_caption,
            .textColor = iui_clay_color(tok->fg_primary),
            .wrapMode = CLAY_TEXT_WRAP_WORDS,
        }));
        if (tip->sub[0]) {
            uint16_t sfs = (uint16_t)(th->fs_caption > 10 ? th->fs_caption - 1 : 9);
            CLAY_TEXT(iui_dup(ctx->arena, tip->sub), CLAY_TEXT_CONFIG({
                .fontId = IUI_FONT_REGULAR,
                .fontSize = sfs,
                .textColor = iui_clay_color(tok->fg_secondary),
                .wrapMode = CLAY_TEXT_WRAP_WORDS,
            }));
        }
    }
}

void iui_w_palette_overlay(iui_ctx_t *ctx, iui_palette_t *pal,
                           float win_w, float win_h, uint32_t *out_clicked_cmd) {
    if (out_clicked_cmd) *out_clicked_cmd = 0u;
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->in || !ctx->arena || !pal || !pal->open) return;

    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_input_state_t *in = ctx->in;

    float max_fit_w = fmaxf(120.0f, win_w - tok->space_lg); /* iui-lint-ok: viewport sanity floor */
    float pal_w = fminf(max_fit_w, iui_rem(tok, 28.0f));
    float px = floorf((win_w - pal_w) * 0.5f);
    float py = iui_clampf(win_h * 0.10f, tok->space_md, iui_rem(tok, 3.0f));
    float sc = (in->scale > 0.25f) ? in->scale : 1.0f;
    bool narrow_pal = (pal_w < iui_rem(tok, 22.0f));

    uint8_t prev_scope = ctx->scope;
    uint32_t prev_scroll = ctx->scroll_id;
    ctx->scope = IUI_FOCUS_SCOPE_PALETTE;
    ctx->scroll_id = 0u;

    /* Modal scrim */
    CLAY(CLAY_ID("IuiPalScrim"), {
        .layout = { .sizing = { CLAY_SIZING_FIXED(win_w), CLAY_SIZING_FIXED(win_h) } },
        .backgroundColor = iui_clay_color(tok->surface_scrim),
        .floating = {
            .attachTo = CLAY_ATTACH_TO_ROOT,
            .offset = { 0, 0 },
            .zIndex = 80,
        },
    }) {}

    uint16_t sub_fs = (uint16_t)(th->fs_caption > 10 ? th->fs_caption - 1 : 9);
    uint32_t max_vis = (win_h < iui_rem(tok, 24.0f)) ? 5u : 8u;

    /* Track real pointer movement so a stationary cursor NEVER fights keyboard Up/Down */
    bool ptr_moved = (pal->last_ptr_x > -5000.0f) &&
                     (fabsf(in->ptr_x - pal->last_ptr_x) > 1.0f ||
                      fabsf(in->ptr_y - pal->last_ptr_y) > 1.0f);
    pal->last_ptr_x = in->ptr_x;
    pal->last_ptr_y = in->ptr_y;

    /* Click on scrim outside card dismisses palette cleanly */
    if (Clay_PointerOver(CLAY_ID("IuiPalScrim")) &&
        !Clay_PointerOver(CLAY_ID("IuiPalCard")) &&
        in->ptr_released && !in->ptr_down) {
        iui_palette_close(pal, ctx->focus);
        ctx->scope = prev_scope;
        ctx->scroll_id = prev_scroll;
        return;
    }

    CLAY(CLAY_ID("IuiPalCard"), {
        .layout = {
            .sizing = { CLAY_SIZING_FIXED(pal_w), CLAY_SIZING_FIT(0) },
            .padding = { 12, 12, 10, 10 },
            .childGap = 8,
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
        },
        .backgroundColor = iui_clay_color(tok->surface_popover),
        .cornerRadius = CLAY_CORNER_RADIUS(12),
        .border = { .color = iui_clay_color(iui_rgba_a(tok->accent_fg, 0.55f)), .width = CLAY_BORDER_OUTSIDE(1) },
        .floating = {
            .attachTo = CLAY_ATTACH_TO_ROOT,
            .offset = { px, py },
            .zIndex = 90,
        },
    }) {
        CLAY(CLAY_ID("IuiPalHdr"), {
            .layout = {
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                .childGap = 6,
                .childAlignment = { CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
                .layoutDirection = CLAY_LEFT_TO_RIGHT,
            },
        }) {
            CLAY_TEXT(iui_str(narrow_pal ? "Commands" : "Command Palette"),
                      IUI_TEXT_LINE(IUI_FONT_SEMIBOLD, th->fs_small, tok->fg_primary));
            CLAY(CLAY_ID("IuiPalHdrSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
            if (pal->filtered_count > 0u) {
                Clay_String hdr_hint = narrow_pal
                    ? iui_fmt(ctx->arena, "%d/%u", pal->selected + 1, pal->filtered_count)
                    : iui_fmt(ctx->arena, "%d/%u \xc2\xb7 \xe2\x86\x91\xe2\x86\x93 / ^N ^P \xc2\xb7 Esc",
                              pal->selected + 1, pal->filtered_count);
                CLAY_TEXT(hdr_hint, IUI_TEXT_LINE(IUI_FONT_REGULAR, sub_fs, tok->fg_tertiary));
            } else {
                CLAY_TEXT(iui_str(narrow_pal ? "Esc" : "Esc to close"),
                          IUI_TEXT_LINE(IUI_FONT_REGULAR, sub_fs, tok->fg_tertiary));
            }
        }

        (void)iui_w_textfield(ctx, CLAY_ID("IuiPalInput"), &pal->query, true, NULL, "Search commands");

        if (pal->filtered_count == 0u) {
            CLAY_TEXT(iui_str("No matching commands"), IUI_TEXT_LINE(IUI_FONT_REGULAR, th->fs_caption, tok->fg_tertiary));
        } else {
            uint32_t start = 0u;
            if ((uint32_t)pal->selected >= max_vis) {
                start = (uint32_t)pal->selected - max_vis + 1u;
            }
            for (uint32_t vi = 0; vi < max_vis && (start + vi) < pal->filtered_count; vi++) {
                uint32_t fi = start + vi;
                const iui_palette_cmd_t *cmd = &pal->cmds[pal->filtered[fi]];
                bool sel = ((int)fi == pal->selected);
                Clay_ElementId rid = CLAY_IDI("IuiPalRow", (int)vi);
                bool hov = Clay_PointerOver(rid);
                if (hov) {
                    if (in->want_cursor == IUI_CURSOR_DEFAULT) in->want_cursor = IUI_CURSOR_POINTER;
                    if (ptr_moved) pal->selected = (int)fi;
                }
                if (hov && in->ptr_released && !in->ptr_down) {
                    if (out_clicked_cmd) *out_clicked_cmd = cmd->cmd_id;
                }
                float row_inner_w = pal_w - 40.0f; /* 12*2 card pad + 8*2 row pad */
                float used_w = 0.0f;
                if (cmd->category[0]) {
                    float cw = 0.0f, ch = 0.0f;
                    iui_measure_text_px(ctx->measurer, IUI_FONT_SEMIBOLD, sub_fs, sc, cmd->category, &cw, &ch);
                    used_w += ceilf(cw) + 8.0f;
                }
                if (cmd->active) {
                    float bw = 0.0f, bh = 0.0f;
                    iui_measure_text_px(ctx->measurer, IUI_FONT_BOLD, sub_fs, sc, "ON", &bw, &bh);
                    used_w += ceilf(bw) + 20.0f;
                }
                if (cmd->shortcut[0]) {
                    float sw = 0.0f, sh = 0.0f;
                    iui_measure_text_px(ctx->measurer, IUI_FONT_SEMIBOLD, sub_fs, sc, cmd->shortcut, &sw, &sh);
                    used_w += ceilf(sw) + 10.0f;
                }
                float lbl_max_w = fmaxf(iui_rem(tok, 4.0f), row_inner_w - used_w - 8.0f);
                char lbl_fit[160];
                iui_ellipsize_px(lbl_fit, sizeof(lbl_fit), cmd->label, ctx->measurer,
                                 sel ? IUI_FONT_SEMIBOLD : IUI_FONT_REGULAR, th->fs_caption, sc, lbl_max_w);
                if (hov && strcmp(lbl_fit, cmd->label) != 0) {
                    iui_tip_set(ctx, cmd->label, cmd->category[0] ? cmd->category : NULL);
                }
                iui_rgba_t rbg = sel ? tok->surface_tinted
                                     : (hov ? tok->surface_hover : (iui_rgba_t){ 0, 0, 0, 0 });
                iui_rgba_t rbdr = sel ? iui_rgba_a(tok->accent_fg, 0.55f) : (iui_rgba_t){ 0, 0, 0, 0 };
                CLAY(rid, {
                    .layout = {
                        .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(tok->row_sm) },
                        .padding = { 8, 8, 0, 0 },
                        .childGap = 8,
                        .childAlignment = { CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
                        .layoutDirection = CLAY_LEFT_TO_RIGHT,
                    },
                    .backgroundColor = iui_clay_color(rbg),
                    .cornerRadius = CLAY_CORNER_RADIUS(8),
                    .border = { .color = iui_clay_color(rbdr), .width = CLAY_BORDER_OUTSIDE(rbdr.a > 0.01f ? 1u : 0u) },
                }) {
                    if (cmd->category[0]) {
                        CLAY_TEXT(iui_dup(ctx->arena, cmd->category),
                                  IUI_TEXT_LINE(IUI_FONT_SEMIBOLD, sub_fs, tok->accent_fg));
                    }
                    CLAY_TEXT(iui_dup(ctx->arena, lbl_fit),
                              IUI_TEXT_LINE(sel ? IUI_FONT_SEMIBOLD : IUI_FONT_REGULAR,
                                            th->fs_caption, sel ? tok->fg_primary : tok->fg_secondary));
                    CLAY(CLAY_IDI("IuiPalSp", (int)vi), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
                    if (cmd->active) {
                        iui_w_badge(ctx, CLAY_IDI("IuiPalAct", (int)vi), "ON",
                                    tok->surface_tinted, tok->accent_fg, sub_fs, true);
                    }
                    if (cmd->shortcut[0]) {
                        CLAY_TEXT(iui_dup(ctx->arena, cmd->shortcut),
                                  IUI_TEXT_LINE(IUI_FONT_SEMIBOLD, sub_fs, tok->fg_tertiary));
                    }
                }
            }
        }
    }

    ctx->scope = prev_scope;
    ctx->scroll_id = prev_scroll;
}
