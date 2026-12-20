#include "iui_controls.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== Horizontal Slider ==================== */

bool iui_w_slider_h(iui_ctx_t *ctx, Clay_ElementId id, float *value,
                    const iui_slider_opts_t *opts) {
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->in || !ctx->arena || !value) return false;

    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_input_state_t *in = ctx->in;

    float vmin = opts ? opts->min : 0.0f;
    float vmax = (opts && opts->max > vmin) ? opts->max : (vmin + 1.0f);
    float range = vmax - vmin;
    float step = (opts && opts->step > 0.0f) ? opts->step : (range * 0.05f);
    iui_tone_t tone = (opts && opts->tone != IUI_TONE_DEFAULT) ? opts->tone : IUI_TONE_ACCENT;
    const char *label = (opts && opts->label && opts->label[0]) ? opts->label : "Slider";

    float cur = *value;
    if (!isfinite(cur)) cur = vmin;
    if (cur < vmin) cur = vmin;
    if (cur > vmax) cur = vmax;
    bool changed = false;

    Clay_ElementId track_id = CLAY_IDI("IuiSlHTrk", id.id);
    if (ctx->focus) {
        iui_focus_register(ctx->focus, track_id.id, IUI_ROLE_SLIDER_H,
                           ctx->scroll_id, ctx->scope, tok->rad_sm, label);
    }

    bool hovered = Clay_PointerOver(track_id);
    bool kbd_foc = ctx->focus && iui_focus_is_focused_visible(ctx->focus, track_id.id);
    if (hovered) {
        if (in->want_cursor == IUI_CURSOR_DEFAULT) in->want_cursor = IUI_CURSOR_POINTER;
        if (opts && opts->tooltip && opts->tooltip[0]) iui_tip_set(ctx, opts->tooltip, NULL);
    } else if (kbd_foc && opts && opts->tooltip && opts->tooltip[0]) {
        iui_tip_set_focused(ctx, track_id.id, opts->tooltip, NULL);
    }

    /* Pointer drag tracking (via instance-owned iui_ui_state_t when present) */
    bool dragging = false;
    if (ctx->ui) {
        if (hovered && in->ptr_pressed) {
            ctx->ui->active_drag_id = track_id.id;
            if (ctx->focus) iui_focus_set_focused(ctx->focus, track_id.id, false);
        }
        dragging = (ctx->ui->active_drag_id == track_id.id && in->ptr_down);
    } else {
        dragging = hovered && in->ptr_down;
    }

    if (dragging) {
        if (in->want_cursor == IUI_CURSOR_DEFAULT) in->want_cursor = IUI_CURSOR_POINTER;
        Clay_ElementData ed = Clay_GetElementData(track_id);
        if (ed.found && ed.boundingBox.width > 8.0f) {
            float pad = 6.0f;
            float t = (in->ptr_x - (ed.boundingBox.x + pad)) / fmaxf(4.0f, ed.boundingBox.width - pad * 2.0f);
            if (t < 0.0f) t = 0.0f;
            if (t > 1.0f) t = 1.0f;
            float nv = vmin + t * range;
            if (fabsf(nv - cur) > 1e-5f) {
                cur = nv;
                *value = cur;
                changed = true;
            }
        }
    }

    /* Keyboard Left/Right/Home/End stepping */
    if (ctx->focus) {
        int kx = iui_focus_consume_step_x(ctx->focus, track_id.id);
        if (kx != 0) {
            float nv = cur;
            if (kx <= -900) nv = vmin;
            else if (kx >= 900) nv = vmax;
            else nv = cur + (float)kx * step;
            if (nv < vmin) nv = vmin;
            if (nv > vmax) nv = vmax;
            if (fabsf(nv - cur) > 1e-5f) {
                cur = nv;
                *value = cur;
                changed = true;
            }
        }
    }

    float norm = (cur - vmin) / range;
    if (norm < 0.0f) norm = 0.0f;
    if (norm > 1.0f) norm = 1.0f;

    char auto_val[32];
    const char *vtxt = (opts && opts->value_text && opts->value_text[0]) ? opts->value_text : NULL;
    if (!vtxt) {
        if (range >= 9.5f) snprintf(auto_val, sizeof(auto_val), "%.0f", cur);
        else snprintf(auto_val, sizeof(auto_val), "%.2f", cur);
        vtxt = auto_val;
    }
    if (ctx->focus) {
        iui_focus_set_value(ctx->focus, track_id.id, vtxt);
    }

    float track_h = fmaxf(24.0f, tok->btn_sm); /* WCAG 2.5.8 >= 24px interactive height */
    iui_draw_cmd_t *dc = ctx->draw ? iui_draw_pool_alloc(ctx->draw, IUI_DRAW_SLIDER_H) : NULL;
    if (dc) {
        dc->value      = norm;
        dc->active     = hovered || dragging || kbd_foc;
        dc->border_col = iui_rgba_a(tok->fg_primary, th->is_dark ? 0.18f : 0.15f);
        dc->tint       = iui_tone_solid(th, tok, tone);
        dc->aux_col    = tok->fg_primary;
    }

    CLAY(id, {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
            .childGap = (uint16_t)tok->space_2xs,
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
        },
    }) {
        if (opts && opts->label && opts->label[0]) {
            CLAY(CLAY_IDI("IuiSlHHdr", id.id), {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                    .childGap = (uint16_t)tok->space_sm,
                    .childAlignment = { CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
                    .layoutDirection = CLAY_LEFT_TO_RIGHT,
                },
            }) {
                CLAY(CLAY_IDI("IuiSlHLbl", id.id), {
                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) } },
                }) {
                    CLAY_TEXT(iui_dup(ctx->arena, opts->label),
                              IUI_TEXT_LINE(IUI_FONT_SEMIBOLD, th->fs_caption, tok->fg_secondary));
                }
                CLAY_TEXT(iui_dup(ctx->arena, vtxt),
                          IUI_TEXT_LINE(IUI_FONT_SEMIBOLD, th->fs_caption, iui_tone_fg(tok, tone)));
            }
        }
        CLAY(track_id, {
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(track_h) } },
            .custom = { .customData = dc },
        }) {}
    }
    return changed;
}

/* ==================== Vertical Slider ==================== */

bool iui_w_slider_v(iui_ctx_t *ctx, Clay_ElementId id, float *value,
                    const iui_slider_opts_t *opts) {
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->in || !ctx->arena || !value) return false;

    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_input_state_t *in = ctx->in;

    float vmin = opts ? opts->min : 0.0f;
    float vmax = (opts && opts->max > vmin) ? opts->max : (vmin + 1.0f);
    float range = vmax - vmin;
    float step = (opts && opts->step > 0.0f) ? opts->step : (range * 0.05f);
    iui_tone_t tone = (opts && opts->tone != IUI_TONE_DEFAULT) ? opts->tone : IUI_TONE_ACCENT;
    const char *label = (opts && opts->label && opts->label[0]) ? opts->label : "Vertical Slider";
    bool bipolar = opts ? opts->bipolar : false;

    float cur = *value;
    if (!isfinite(cur)) cur = vmin;
    if (cur < vmin) cur = vmin;
    if (cur > vmax) cur = vmax;
    bool changed = false;

    Clay_ElementId track_id = CLAY_IDI("IuiSlVTrk", id.id);
    if (ctx->focus) {
        iui_focus_register(ctx->focus, track_id.id, IUI_ROLE_SLIDER_V,
                           ctx->scroll_id, ctx->scope, tok->rad_sm, label);
    }

    bool hovered = Clay_PointerOver(track_id);
    bool kbd_foc = ctx->focus && iui_focus_is_focused_visible(ctx->focus, track_id.id);
    if (hovered) {
        if (in->want_cursor == IUI_CURSOR_DEFAULT) in->want_cursor = IUI_CURSOR_POINTER;
        if (opts && opts->tooltip && opts->tooltip[0]) iui_tip_set(ctx, opts->tooltip, NULL);
    } else if (kbd_foc && opts && opts->tooltip && opts->tooltip[0]) {
        iui_tip_set_focused(ctx, track_id.id, opts->tooltip, NULL);
    }

    bool dragging = false;
    if (ctx->ui) {
        if (hovered && in->ptr_pressed) {
            ctx->ui->active_drag_id = track_id.id;
            if (ctx->focus) iui_focus_set_focused(ctx->focus, track_id.id, false);
        }
        dragging = (ctx->ui->active_drag_id == track_id.id && in->ptr_down);
    } else {
        dragging = hovered && in->ptr_down;
    }

    if (dragging) {
        if (in->want_cursor == IUI_CURSOR_DEFAULT) in->want_cursor = IUI_CURSOR_POINTER;
        Clay_ElementData ed = Clay_GetElementData(track_id);
        if (ed.found && ed.boundingBox.height > 8.0f) {
            float pad = 6.0f;
            float t = 1.0f - (in->ptr_y - (ed.boundingBox.y + pad)) / fmaxf(4.0f, ed.boundingBox.height - pad * 2.0f);
            if (t < 0.0f) t = 0.0f;
            if (t > 1.0f) t = 1.0f;
            float nv = vmin + t * range;
            if (fabsf(nv - cur) > 1e-5f) {
                cur = nv;
                *value = cur;
                changed = true;
            }
        }
    }

    if (ctx->focus) {
        int ky = iui_focus_consume_step_y(ctx->focus, track_id.id);
        if (ky != 0) {
            float nv = cur;
            if (ky <= -900) nv = vmin;
            else if (ky >= 900) nv = vmax;
            else nv = cur + (float)ky * step;
            if (nv < vmin) nv = vmin;
            if (nv > vmax) nv = vmax;
            if (fabsf(nv - cur) > 1e-5f) {
                cur = nv;
                *value = cur;
                changed = true;
            }
        }
    }

    float norm = (cur - vmin) / range;
    if (norm < 0.0f) norm = 0.0f;
    if (norm > 1.0f) norm = 1.0f;
    float signed_v = bipolar ? (norm * 2.0f - 1.0f) : (norm * 2.0f - 1.0f);

    char auto_val[32];
    const char *vtxt = (opts && opts->value_text && opts->value_text[0]) ? opts->value_text : NULL;
    if (!vtxt) {
        if (bipolar) snprintf(auto_val, sizeof(auto_val), "%+.0f", cur);
        else if (range >= 9.5f) snprintf(auto_val, sizeof(auto_val), "%.0f", cur);
        else snprintf(auto_val, sizeof(auto_val), "%.2f", cur);
        vtxt = auto_val;
    }
    if (ctx->focus) {
        iui_focus_set_value(ctx->focus, track_id.id, vtxt);
    }

    float track_w = fmaxf(24.0f, tok->btn_sm);
    float track_h = (opts && opts->height_px > 32.0f) ? opts->height_px : iui_rem(tok, 7.5f);
    iui_draw_cmd_t *dc = ctx->draw ? iui_draw_pool_alloc(ctx->draw, IUI_DRAW_SLIDER_V) : NULL;
    if (dc) {
        dc->value      = signed_v;
        dc->active     = hovered || dragging || kbd_foc;
        dc->border_col = iui_rgba_a(tok->fg_primary, th->is_dark ? 0.18f : 0.15f);
        dc->tint       = iui_tone_solid(th, tok, tone);
        dc->aux_col    = tok->fg_primary;
    }

    CLAY(id, {
        .layout = {
            .sizing = { CLAY_SIZING_FIT(track_w), CLAY_SIZING_FIT(0) },
            .childGap = (uint16_t)tok->space_2xs,
            .childAlignment = { CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER },
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
        },
    }) {
        CLAY_TEXT(iui_dup(ctx->arena, vtxt),
                  IUI_TEXT_LINE(IUI_FONT_SEMIBOLD, th->fs_caption, iui_tone_fg(tok, tone)));
        CLAY(track_id, {
            .layout = { .sizing = { CLAY_SIZING_FIXED(track_w), CLAY_SIZING_FIXED(track_h) } },
            .custom = { .customData = dc },
        }) {}
        if (opts && opts->label && opts->label[0]) {
            CLAY_TEXT(iui_dup(ctx->arena, opts->label),
                      IUI_TEXT_LINE(IUI_FONT_REGULAR, th->fs_caption, tok->fg_secondary));
        }
    }
    return changed;
}

/* ==================== Tabs ==================== */

bool iui_w_tabs(iui_ctx_t *ctx, Clay_ElementId id,
                const iui_tab_item_t *items, uint32_t count,
                int *active_idx, const iui_tabs_opts_t *opts) {
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->in || !ctx->arena || !items || count == 0u || !active_idx) {
        return false;
    }
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_input_state_t *in = ctx->in;
    iui_tone_t tone = (opts && opts->tone != IUI_TONE_DEFAULT) ? opts->tone : IUI_TONE_ACCENT;
    bool grow_eq = opts ? opts->grow_equal : false;
    bool compact = opts ? opts->icon_only : false;

    /* Auto-collapse to icon-only if avail_w is specified and full labels wouldn't fit */
    if (!compact && opts && opts->avail_w > 40.0f && ctx->measurer) {
        float sc = in->scale > 0.25f ? in->scale : 1.0f;
        float need_w = (float)(count > 1u ? count - 1u : 0u) * tok->space_xs;
        bool all_have_glyph = true;
        for (uint32_t i = 0u; i < count; i++) {
            if (!items[i].glyph || !items[i].glyph[0]) all_have_glyph = false;
            float tw = 0.0f, th_h = 0.0f;
            if (items[i].label && items[i].label[0]) {
                iui_measure_text_px(ctx->measurer, IUI_FONT_SEMIBOLD, th->fs_small, sc, items[i].label, &tw, &th_h);
            }
            need_w += ceilf(tw) + iui_rem(tok, (items[i].glyph && items[i].glyph[0]) ? 2.4f : 1.4f);
        }
        if (all_have_glyph && need_w > opts->avail_w) compact = true;
    }

    bool changed = false;
    float tab_h = fmaxf(tok->pill_h, 24.0f);
    uint16_t pad_x = (uint16_t)(compact ? tok->space_sm : tok->space_md);

    CLAY(id, {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
            .childGap = (uint16_t)tok->space_xs,
            .childAlignment = { CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
            .layoutDirection = CLAY_LEFT_TO_RIGHT,
        },
    }) {
        for (uint32_t i = 0u; i < count; i++) {
            const iui_tab_item_t *it = &items[i];
            Clay_ElementId tid = CLAY_IDI("IuiTab", id.id * 31u + i);
            bool active = (*active_idx == (int)i);
            const char *a11y = (it->tooltip && it->tooltip[0]) ? it->tooltip
                             : ((it->label && it->label[0]) ? it->label : "Tab");

            if (ctx->focus) {
                iui_focus_register(ctx->focus, tid.id, IUI_ROLE_TAB,
                                   ctx->scroll_id, ctx->scope, tok->rad_sm, a11y);
                iui_focus_set_value(ctx->focus, tid.id, active ? "selected" : "");
            }

            bool hov = Clay_PointerOver(tid);
            bool foc = ctx->focus && iui_focus_is_focused_visible(ctx->focus, tid.id);
            if (hov) {
                if (in->want_cursor == IUI_CURSOR_DEFAULT) in->want_cursor = IUI_CURSOR_POINTER;
                if (compact || (it->tooltip && it->tooltip[0])) iui_tip_set(ctx, a11y, NULL);
            } else if (foc && (compact || (it->tooltip && it->tooltip[0]))) {
                iui_tip_set_focused(ctx, tid.id, a11y, NULL);
            }

            bool act = (hov && in->ptr_released && !in->ptr_down)
                    || (ctx->focus && iui_focus_consume_activate(ctx->focus, tid.id));
            if (act && *active_idx != (int)i) {
                *active_idx = (int)i;
                active = true;
                changed = true;
            }

            iui_rgba_t bg  = active ? iui_tone_bg(th, tok, tone) : (hov ? tok->surface_hover : (iui_rgba_t){ 0, 0, 0, 0 });
            iui_rgba_t bdr = active ? iui_tone_border(tok, tone) : (hov ? tok->border_subtle : (iui_rgba_t){ 0, 0, 0, 0 });
            iui_rgba_t fg  = active ? iui_tone_fg(tok, tone) : (hov ? tok->fg_primary : tok->fg_secondary);

            Clay_SizingAxis wa = grow_eq ? CLAY_SIZING_GROW(0) : CLAY_SIZING_FIT(tab_h);
            CLAY(tid, {
                .layout = {
                    .sizing = { wa, CLAY_SIZING_FIXED(tab_h) },
                    .padding = { pad_x, pad_x, 0, 0 },
                    .childGap = (uint16_t)tok->space_xs,
                    .childAlignment = { CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER },
                    .layoutDirection = CLAY_LEFT_TO_RIGHT,
                },
                .backgroundColor = iui_clay_color(bg),
                .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_sm),
                .border = { .color = iui_clay_color(bdr), .width = CLAY_BORDER_OUTSIDE(bdr.a > 0.01f ? 1u : 0u) },
            }) {
                if (it->glyph && it->glyph[0]) {
                    CLAY_TEXT(iui_dup(ctx->arena, it->glyph),
                              IUI_TEXT_LINE(IUI_FONT_ICON, th->fs_small, fg));
                }
                if (!compact && it->label && it->label[0]) {
                    CLAY_TEXT(iui_dup(ctx->arena, it->label),
                              IUI_TEXT_LINE(active ? IUI_FONT_BOLD : IUI_FONT_SEMIBOLD, th->fs_small, fg));
                }
                if (!compact && it->badge && it->badge[0]) {
                    CLAY_TEXT(iui_dup(ctx->arena, it->badge),
                              IUI_TEXT_LINE(IUI_FONT_BOLD, th->fs_caption, iui_tone_fg(tok, tone)));
                }
            }
        }
    }
    return changed;
}

/* ==================== Segmented Control ==================== */

bool iui_w_segmented(iui_ctx_t *ctx, Clay_ElementId id,
                     const char *const *labels, uint32_t count,
                     int *active_idx, const iui_segmented_opts_t *opts) {
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->in || !ctx->arena || !labels || count == 0u || !active_idx) {
        return false;
    }
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_input_state_t *in = ctx->in;
    iui_tone_t tone = (opts && opts->tone != IUI_TONE_DEFAULT) ? opts->tone : IUI_TONE_ACCENT;
    bool grow_eq = opts ? opts->grow_equal : true;

    bool changed = false;
    float seg_h = fmaxf(tok->btn_sm, 24.0f);
    uint16_t pad = (uint16_t)tok->space_2xs;

    CLAY(id, {
        .layout = {
            .sizing = { grow_eq ? CLAY_SIZING_GROW(0) : CLAY_SIZING_FIT(0), CLAY_SIZING_FIT(0) },
            .padding = { pad, pad, pad, pad },
            .childGap = (uint16_t)tok->space_2xs,
            .childAlignment = { CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
            .layoutDirection = CLAY_LEFT_TO_RIGHT,
        },
        .backgroundColor = iui_clay_color(tok->surface_card),
        .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_sm),
        .border = { .color = iui_clay_color(tok->border_subtle), .width = CLAY_BORDER_OUTSIDE(1) },
    }) {
        for (uint32_t i = 0u; i < count; i++) {
            const char *lbl = labels[i] ? labels[i] : "";
            Clay_ElementId sid = CLAY_IDI("IuiSeg", id.id * 31u + i);
            bool active = (*active_idx == (int)i);

            char a11y[96];
            if (opts && opts->label && opts->label[0]) {
                snprintf(a11y, sizeof(a11y), "%s: %s", opts->label, lbl);
            } else {
                snprintf(a11y, sizeof(a11y), "%s", lbl[0] ? lbl : "Option");
            }

            if (ctx->focus) {
                iui_focus_register(ctx->focus, sid.id, IUI_ROLE_TAB,
                                   ctx->scroll_id, ctx->scope, tok->rad_sm, a11y);
                iui_focus_set_value(ctx->focus, sid.id, active ? "selected" : "");
            }

            bool hov = Clay_PointerOver(sid);
            if (hov && in->want_cursor == IUI_CURSOR_DEFAULT) in->want_cursor = IUI_CURSOR_POINTER;

            bool act = (hov && in->ptr_released && !in->ptr_down)
                    || (ctx->focus && iui_focus_consume_activate(ctx->focus, sid.id));
            if (act && *active_idx != (int)i) {
                *active_idx = (int)i;
                active = true;
                changed = true;
            }

            iui_rgba_t bg = active ? iui_tone_solid(th, tok, tone) : (hov ? tok->surface_hover : (iui_rgba_t){ 0, 0, 0, 0 });
            iui_rgba_t fg = active ? iui_wcag_on_color(bg) : (hov ? tok->fg_primary : tok->fg_secondary);

            CLAY(sid, {
                .layout = {
                    .sizing = { grow_eq ? CLAY_SIZING_GROW(0) : CLAY_SIZING_FIT(seg_h), CLAY_SIZING_FIXED(seg_h) },
                    .padding = { (uint16_t)tok->space_sm, (uint16_t)tok->space_sm, 0, 0 },
                    .childAlignment = { CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER },
                    .layoutDirection = CLAY_LEFT_TO_RIGHT,
                },
                .backgroundColor = iui_clay_color(bg),
                .cornerRadius = CLAY_CORNER_RADIUS(fmaxf(3.0f, tok->rad_sm - 2.0f)),
            }) {
                CLAY_TEXT(iui_dup(ctx->arena, lbl),
                          IUI_TEXT_LINE(active ? IUI_FONT_BOLD : IUI_FONT_SEMIBOLD, th->fs_caption, fg));
            }
        }
    }
    return changed;
}

/* ==================== Accessible Dropdown / Select ==================== */

bool iui_select_handle_key(iui_ui_state_t *ui, iui_focus_t *focus,
                           const iui_key_event_t *ev, uint32_t option_count,
                           int *out_commit_idx) {
    if (out_commit_idx) *out_commit_idx = -1;
    if (!ui || ui->open_popup_id == 0u || !ev || !ev->pressed || option_count == 0u) return false;

    if (ev->key == IUI_KEY_ESC) {
        iui_ui_state_close_popup(ui);
        if (focus && focus->active_scope == IUI_FOCUS_SCOPE_POPUP) {
            iui_focus_pop_scope(focus);
        }
        return true;
    }
    if (ev->key == IUI_KEY_DOWN || (ev->key == IUI_KEY_N && (ev->mods & IUI_MOD_CTRL))) {
        ui->popup_highlight = (ui->popup_highlight + 1) % (int)option_count;
        return true;
    }
    if (ev->key == IUI_KEY_UP || (ev->key == IUI_KEY_P && (ev->mods & IUI_MOD_CTRL))) {
        ui->popup_highlight = (ui->popup_highlight <= 0) ? ((int)option_count - 1) : (ui->popup_highlight - 1);
        return true;
    }
    if (ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_SPACE) {
        if (out_commit_idx && ui->popup_highlight >= 0 && ui->popup_highlight < (int)option_count) {
            *out_commit_idx = ui->popup_highlight;
        }
        iui_ui_state_close_popup(ui);
        if (focus && focus->active_scope == IUI_FOCUS_SCOPE_POPUP) {
            iui_focus_pop_scope(focus);
        }
        return true;
    }
    return false;
}

bool iui_w_select(iui_ctx_t *ctx, Clay_ElementId id,
                  const iui_select_option_t *options, uint32_t count,
                  int *selected_idx, const iui_select_opts_t *opts) {
    if (!ctx || !ctx->theme || !ctx->tok || !ctx->in || !ctx->arena || !options || count == 0u || !selected_idx) {
        return false;
    }
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_input_state_t *in = ctx->in;
    const char *label = (opts && opts->label && opts->label[0]) ? opts->label : "Select";
    const char *cur_txt = (*selected_idx >= 0 && *selected_idx < (int)count && options[*selected_idx].label)
        ? options[*selected_idx].label
        : ((opts && opts->placeholder && opts->placeholder[0]) ? opts->placeholder : "Choose...");

    bool is_open = (ctx->ui && ctx->ui->open_popup_id == id.id);
    bool changed = false;

    if (ctx->focus) {
        iui_focus_register(ctx->focus, id.id, IUI_ROLE_SELECT,
                           ctx->scroll_id, ctx->scope, tok->rad_sm, label);
        iui_focus_set_value(ctx->focus, id.id, cur_txt);
    }

    bool hov = Clay_PointerOver(id);
    bool foc = ctx->focus && iui_focus_is_focused_visible(ctx->focus, id.id);
    if (hov) {
        if (in->want_cursor == IUI_CURSOR_DEFAULT) in->want_cursor = IUI_CURSOR_POINTER;
        if (opts && opts->tooltip && opts->tooltip[0]) iui_tip_set(ctx, opts->tooltip, NULL);
    } else if (foc && opts && opts->tooltip && opts->tooltip[0]) {
        iui_tip_set_focused(ctx, id.id, opts->tooltip, NULL);
    }

    bool trig = (hov && in->ptr_released && !in->ptr_down)
             || (ctx->focus && iui_focus_consume_activate(ctx->focus, id.id));
    if (trig && ctx->ui) {
        if (is_open) {
            iui_ui_state_close_popup(ctx->ui);
            if (ctx->focus && ctx->focus->active_scope == IUI_FOCUS_SCOPE_POPUP) {
                iui_focus_pop_scope(ctx->focus);
            }
            is_open = false;
        } else {
            ctx->ui->open_popup_id = id.id;
            ctx->ui->popup_highlight = (*selected_idx >= 0 && *selected_idx < (int)count) ? *selected_idx : 0;
            ctx->ui->popup_just_opened = true;
            if (ctx->focus) iui_focus_push_scope(ctx->focus, IUI_FOCUS_SCOPE_POPUP);
            is_open = true;
        }
    }

    float trig_h = fmaxf(tok->input_h, 24.0f);
    iui_rgba_t bg  = is_open ? tok->surface_elevated : (hov ? tok->surface_hover : tok->surface_card);
    iui_rgba_t bdr = (is_open || foc) ? tok->border_strong : tok->border_subtle;
    bool grow_x = opts ? opts->grow_x : true;

    CLAY(id, {
        .layout = {
            .sizing = { grow_x ? CLAY_SIZING_GROW(0) : CLAY_SIZING_FIT(iui_rem(tok, 10.0f)),
                        CLAY_SIZING_FIXED(trig_h) },
            .padding = { (uint16_t)tok->space_md, (uint16_t)tok->space_sm, 0, 0 },
            .childGap = (uint16_t)tok->space_sm,
            .childAlignment = { CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
            .layoutDirection = CLAY_LEFT_TO_RIGHT,
        },
        .backgroundColor = iui_clay_color(bg),
        .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_sm),
        .border = { .color = iui_clay_color(bdr), .width = CLAY_BORDER_OUTSIDE(1) },
    }) {
        CLAY(CLAY_IDI("IuiSelVal", id.id), {
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) } },
        }) {
            CLAY_TEXT(iui_dup(ctx->arena, cur_txt),
                      IUI_TEXT_LINE(IUI_FONT_SEMIBOLD, th->fs_small, tok->fg_primary));
        }
        CLAY_TEXT(iui_str(is_open ? "\xE2\x96\xB4" : "\xE2\x96\xBE"),
                  IUI_TEXT_LINE(IUI_FONT_BOLD, th->fs_small, tok->fg_secondary));
    }

    if (!is_open || !ctx->ui) return false;

    /* Anchored floating dropdown popover */
    Clay_ElementData ted = Clay_GetElementData(id);
    float pop_w = (ted.found && ted.boundingBox.width > 80.0f) ? ted.boundingBox.width : iui_rem(tok, 14.0f);
    float row_h = fmaxf(tok->row_sm, 24.0f);
    float max_list_h = fminf((float)count * (row_h + tok->space_2xs) + tok->space_sm * 2.0f, iui_rem(tok, 16.0f));
    float px = ted.found ? ted.boundingBox.x : tok->space_md;
    float py = ted.found ? (ted.boundingBox.y + ted.boundingBox.height + tok->space_2xs) : tok->space_xl;
    float min_clamp = iui_rem(tok, 6.0f);
    if (opts && opts->win_w > min_clamp && px + pop_w > opts->win_w - tok->space_sm) {
        px = fmaxf(tok->space_sm, opts->win_w - pop_w - tok->space_sm);
    }
    if (opts && opts->win_h > min_clamp && py + max_list_h > opts->win_h - tok->space_sm) {
        float above = ted.found ? (ted.boundingBox.y - max_list_h - tok->space_2xs) : tok->space_sm;
        py = fmaxf(tok->space_sm, above);
    }

    Clay_ElementId pop_id  = CLAY_IDI("IuiSelPop", id.id);
    Clay_ElementId list_id = CLAY_IDI("IuiSelList", id.id);
    uint8_t prev_scope = ctx->scope;
    uint32_t prev_scroll = ctx->scroll_id;
    ctx->scope = IUI_FOCUS_SCOPE_POPUP;

    /* Outer fixed-height .floating frame (NO .clip), inner .clip scroll list */
    CLAY(pop_id, {
        .layout = {
            .sizing = { CLAY_SIZING_FIXED(pop_w), CLAY_SIZING_FIXED(max_list_h) },
            .padding = { (uint16_t)tok->space_xs, (uint16_t)tok->space_xs,
                         (uint16_t)tok->space_xs, (uint16_t)tok->space_xs },
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
        },
        .backgroundColor = iui_clay_color(tok->surface_popover),
        .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_md),
        .border = { .color = iui_clay_color(tok->border_strong), .width = CLAY_BORDER_OUTSIDE(1) },
        .floating = {
            .attachTo = CLAY_ATTACH_TO_ROOT,
            .offset = { px, py },
            .zIndex = 80,
        },
    }) {
        CLAY(list_id, {
            .layout = {
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                .childGap = (uint16_t)tok->space_2xs,
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
            },
            .clip = { .horizontal = false, .vertical = true, .childOffset = Clay_GetScrollOffset() },
        }) {
            ctx->scroll_id = list_id.id;
            for (uint32_t i = 0u; i < count; i++) {
                Clay_ElementId oid = CLAY_IDI("IuiSelOpt", id.id * 63u + i);
                const char *olbl = options[i].label ? options[i].label : "";
                bool sel = (*selected_idx == (int)i);
                bool hl  = (ctx->ui->popup_highlight == (int)i);

                if (ctx->focus) {
                    iui_focus_register(ctx->focus, oid.id, IUI_ROLE_LIST_ROW,
                                       list_id.id, IUI_FOCUS_SCOPE_POPUP, tok->rad_sm, olbl);
                }

                bool ohov = Clay_PointerOver(oid);
                if (ohov) {
                    if (in->want_cursor == IUI_CURSOR_DEFAULT) in->want_cursor = IUI_CURSOR_POINTER;
                    ctx->ui->popup_highlight = (int)i;
                    hl = true;
                }
                bool pick = (ohov && in->ptr_released && !in->ptr_down)
                         || (ctx->focus && iui_focus_consume_activate(ctx->focus, oid.id));
                if (pick) {
                    if (*selected_idx != (int)i) {
                        *selected_idx = (int)i;
                        changed = true;
                    }
                    iui_ui_state_close_popup(ctx->ui);
                    if (ctx->focus && ctx->focus->active_scope == IUI_FOCUS_SCOPE_POPUP) {
                        iui_focus_pop_scope(ctx->focus);
                    }
                }

                iui_rgba_t obg = sel ? tok->surface_tinted : (hl ? tok->surface_hover : (iui_rgba_t){ 0, 0, 0, 0 });
                iui_rgba_t ofg = sel ? tok->accent_fg : tok->fg_primary;
                CLAY(oid, {
                    .layout = {
                        .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(row_h) },
                        .padding = { (uint16_t)tok->space_sm, (uint16_t)tok->space_sm, 0, 0 },
                        .childGap = (uint16_t)tok->space_xs,
                        .childAlignment = { CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER },
                        .layoutDirection = CLAY_LEFT_TO_RIGHT,
                    },
                    .backgroundColor = iui_clay_color(obg),
                    .cornerRadius = CLAY_CORNER_RADIUS(fmaxf(3.0f, tok->rad_sm - 1.0f)),
                }) {
                    if (options[i].glyph && options[i].glyph[0]) {
                        CLAY_TEXT(iui_dup(ctx->arena, options[i].glyph),
                                  IUI_TEXT_LINE(IUI_FONT_ICON, th->fs_small, ofg));
                    }
                    CLAY(CLAY_IDI("IuiSelOT", id.id * 63u + i), {
                        .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) } },
                    }) {
                        CLAY_TEXT(iui_dup(ctx->arena, olbl),
                                  IUI_TEXT_LINE(sel ? IUI_FONT_BOLD : IUI_FONT_REGULAR, th->fs_small, ofg));
                    }
                    if (sel) {
                        CLAY_TEXT(iui_str("\xE2\x9C\x93"),
                                  IUI_TEXT_LINE(IUI_FONT_BOLD, th->fs_small, tok->accent_fg));
                    }
                }
            }
        }
    }

    /* Dismiss when clicking outside both trigger and popover */
    if (!ctx->ui->popup_just_opened && !changed && in->ptr_released && !in->ptr_down &&
        !hov && !Clay_PointerOver(pop_id)) {
        iui_ui_state_close_popup(ctx->ui);
        if (ctx->focus && ctx->focus->active_scope == IUI_FOCUS_SCOPE_POPUP) {
            iui_focus_pop_scope(ctx->focus);
        }
    }

    ctx->scope = prev_scope;
    ctx->scroll_id = prev_scroll;
    return changed;
}
