#include "iui_tokens.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

iui_rgba_t iui_surface_tinted(const iui_theme_t *th, iui_rgba_t tint) {
    if (!th) return tint;
    iui_rgba_t base = th->is_dark ? th->bg_dark : th->bg_card;
    iui_rgba_t mixed = iui_rgba_mix(base, tint, th->is_dark ? 0.18f : 0.14f);
    mixed.a = th->is_dark ? 0.82f : 0.88f;
    return mixed;
}

void iui_tokens_build(iui_tokens_t *tok, const iui_theme_t *th,
                      const iui_rgba_t *accent_override_or_null) {
    if (!tok || !th) return;
    memset(tok, 0, sizeof(*tok));

    iui_rgba_t ref_bg = th->is_dark
        ? iui_rgba_mix(th->bg_dark, th->bg, 0.50f)
        : iui_rgba_mix(th->bg_card, th->bg, 0.50f);

    iui_rgba_t acc = accent_override_or_null ? *accent_override_or_null : th->accent;

    tok->fg_primary       = th->fg_bright;
    tok->fg_secondary     = iui_rgba_a(th->fg_bright, th->is_dark ? 0.84f : 0.82f);
    tok->fg_tertiary      = iui_rgba_a(th->fg_bright, th->is_dark ? 0.70f : 0.68f);

    tok->surface_base     = iui_rgba_a(th->bg, th->popup_alpha);
    tok->surface_card     = th->is_dark ? iui_rgba_a(th->bg_dark, 0.74f) : iui_rgba_a(th->bg_card, 0.84f);
    tok->surface_elevated = th->is_dark ? iui_rgba_a(th->bg_dark, 0.78f) : iui_rgba_a(th->bg_card, 0.86f);
    tok->surface_popover  = th->is_dark ? iui_rgba_a(th->bg_dark, 0.94f) : iui_rgba_a(th->bg_card, 0.96f);
    tok->surface_hover    = iui_rgba_a(th->fg_bright, th->is_dark ? 0.15f : 0.10f);
    tok->surface_tinted   = iui_surface_tinted(th, acc);
    tok->surface_scrim    = th->is_dark
        ? iui_rgba_a(th->bg_dark, 0.62f)
        : iui_rgba_a(th->fg_bright, 0.30f);

    tok->border_subtle    = iui_rgba_a(th->fg_bright, 0.16f);
    tok->accent           = acc;
    tok->accent_fg        = iui_wcag_adapt_fg(acc, ref_bg, th, 5.2f);
    tok->accent_on        = iui_wcag_on_color(acc);
    tok->border_strong    = iui_rgba_a(tok->accent_fg, 0.55f);

    tok->success_fg       = iui_wcag_adapt_fg(th->green, ref_bg, th, 5.2f);
    tok->warning_fg       = iui_wcag_adapt_fg(th->amber, ref_bg, th, 5.2f);
    tok->danger_fg        = iui_wcag_adapt_fg(th->crimson, ref_bg, th, 5.2f);

    tok->focus_ring       = iui_rgba_mix(tok->accent_fg, tok->fg_primary, 0.38f);
    tok->focus_halo       = th->is_dark
        ? (iui_rgba_t){ 0.04f, 0.05f, 0.07f, 0.92f } /* iui-lint-ok: dark WCAG focus halo */
        : (iui_rgba_t){ 0.98f, 0.99f, 1.00f, 0.92f }; /* iui-lint-ok: light WCAG focus halo */

    float rem = (th->base_font_px >= 10u) ? (float)th->base_font_px : 14.0f;
    tok->rem         = rem;
    tok->fs          = rem / 12.0f;
    tok->ctl_scale   = rem / 14.0f;

    tok->space_2xs   = fmaxf(2.0f, roundf(rem * 0.25f));
    tok->space_xs    = fmaxf(4.0f, roundf(rem * 0.375f));
    tok->space_sm    = fmaxf(6.0f, roundf(rem * 0.50f));
    tok->space_md    = fmaxf(8.0f, roundf(rem * 0.75f));
    tok->space_lg    = fmaxf(12.0f, roundf(rem * 1.00f));
    tok->space_xl    = fmaxf(16.0f, roundf(rem * 1.50f));
    tok->rad_sm      = iui_clamp_rem(tok, 4.0f, 0.375f, 8.0f);
    tok->rad_md      = iui_clamp_rem(tok, 6.0f, 0.55f, 12.0f);
    tok->rad_lg      = iui_clamp_rem(tok, 9.0f, 0.75f, 16.0f);
    tok->gutter_sb   = iui_clamp_rem(tok, 12.0f, 0.85f, 18.0f);

    tok->btn_sm      = fmaxf(24.0f, roundf(rem * 1.85f));
    tok->btn_md      = fmaxf(32.0f, roundf(rem * 2.35f));
    tok->btn_lg      = fmaxf(42.0f, roundf(rem * 2.95f));
    tok->pill_h      = fmaxf(26.0f, roundf(rem * 2.00f));
    tok->input_h     = fmaxf(32.0f, roundf(rem * 2.40f));
    tok->row_sm      = fmaxf(28.0f, roundf(rem * 2.15f));
    tok->row_md      = fmaxf(36.0f, roundf(rem * 2.75f));
    tok->max_col_w   = roundf(rem * 42.0f);
    tok->icon_only_w = roundf(rem * 24.0f);
}

iui_rgba_t iui_tone_fg(const iui_tokens_t *tok, iui_tone_t tone) {
    if (!tok) return (iui_rgba_t){ 1.0f, 1.0f, 1.0f, 1.0f }; /* iui-lint-ok: null fallback */
    switch (tone) {
        case IUI_TONE_ACCENT:  return tok->accent_fg;
        case IUI_TONE_SUCCESS: return tok->success_fg;
        case IUI_TONE_WARNING: return tok->warning_fg;
        case IUI_TONE_DANGER:  return tok->danger_fg;
        case IUI_TONE_MUTED:   return tok->fg_secondary;
        case IUI_TONE_DEFAULT:
        default:               return tok->fg_primary;
    }
}

iui_rgba_t iui_tone_solid(const iui_theme_t *th, const iui_tokens_t *tok, iui_tone_t tone) {
    if (!th || !tok) return (iui_rgba_t){ 0.5f, 0.5f, 0.5f, 1.0f }; /* iui-lint-ok: null fallback */
    switch (tone) {
        case IUI_TONE_ACCENT:  return tok->accent;
        case IUI_TONE_SUCCESS: return th->green;
        case IUI_TONE_WARNING: return th->amber;
        case IUI_TONE_DANGER:  return th->crimson;
        case IUI_TONE_MUTED:   return tok->fg_tertiary;
        case IUI_TONE_DEFAULT:
        default:               return tok->accent;
    }
}

iui_rgba_t iui_tone_bg(const iui_theme_t *th, const iui_tokens_t *tok, iui_tone_t tone) {
    if (!th || !tok) return (iui_rgba_t){ 0.0f, 0.0f, 0.0f, 0.0f }; /* iui-lint-ok: null fallback */
    switch (tone) {
        case IUI_TONE_ACCENT:  return iui_surface_tinted(th, tok->accent);
        case IUI_TONE_SUCCESS: return iui_surface_tinted(th, th->green);
        case IUI_TONE_WARNING: return iui_surface_tinted(th, th->amber);
        case IUI_TONE_DANGER:  return iui_surface_tinted(th, th->crimson);
        case IUI_TONE_MUTED:   return tok->surface_card;
        case IUI_TONE_DEFAULT:
        default:               return tok->surface_elevated;
    }
}

iui_rgba_t iui_tone_border(const iui_tokens_t *tok, iui_tone_t tone) {
    if (!tok) return (iui_rgba_t){ 1.0f, 1.0f, 1.0f, 0.16f }; /* iui-lint-ok: null fallback */
    switch (tone) {
        case IUI_TONE_ACCENT:  return iui_rgba_a(tok->accent_fg, 0.50f);
        case IUI_TONE_SUCCESS: return iui_rgba_a(tok->success_fg, 0.48f);
        case IUI_TONE_WARNING: return iui_rgba_a(tok->warning_fg, 0.48f);
        case IUI_TONE_DANGER:  return iui_rgba_a(tok->danger_fg, 0.52f);
        case IUI_TONE_MUTED:
        case IUI_TONE_DEFAULT:
        default:               return tok->border_subtle;
    }
}

void iui_grid_layout(const iui_tokens_t *tok, float avail_w, float min_card_rem,
                     float gap, uint32_t min_cols, uint32_t max_cols,
                     uint32_t *out_cols, float *out_card_w) {
    if (min_cols < 1u) min_cols = 1u;
    if (max_cols < min_cols) max_cols = min_cols;
    float card_min = iui_rem(tok, min_card_rem > 2.0f ? min_card_rem : 8.5f);
    float raw_cols = floorf((avail_w + gap) / fmaxf(24.0f, card_min + gap));
    uint32_t cols = (raw_cols < (float)min_cols) ? min_cols : (uint32_t)raw_cols;
    if (cols > max_cols) cols = max_cols;
    float card_w = floorf((avail_w - gap * (float)(cols - 1u)) / (float)cols);
    float floor_w = iui_rem(tok, 5.5f);
    if (card_w < floor_w) card_w = fmaxf(48.0f, floor_w);
    if (out_cols) *out_cols = cols;
    if (out_card_w) *out_card_w = card_w;
}

void iui_ui_state_init(iui_ui_state_t *st) {
    if (!st) return;
    memset(st, 0, sizeof(*st));
    st->popup_highlight = -1;
    st->menu.sub_open_idx = -1;
    iui_store_init(&st->store);
}

float iui_ui_state_spring(iui_ui_state_t *st, uint32_t id, float target,
                          float stiffness, float damping) {
    if (!st || id == 0u) return target;
    bool active = false;
    float v = iui_store_spring(&st->store, id, target, stiffness, damping,
                               st->dt, st->frame_seq, st->calm_motion, &active);
    if (active) st->any_animating = true;
    return v;
}

void iui_ui_state_close_popup(iui_ui_state_t *st) {
    if (!st) return;
    st->open_popup_id = 0u;
    st->popup_highlight = -1;
    st->popup_just_opened = false;
}

float iui_ui_state_anim(iui_ui_state_t *st, uint32_t id, float target, float speed) {
    if (!st || id == 0u || st->dt <= 0.0f || speed <= 0.0f) return target;
    int free_idx = -1;
    int oldest_idx = 0;
    uint32_t oldest_frame = st->anims[0].last_frame;

    for (int i = 0; i < (int)IUI_UI_ANIM_SLOTS; i++) {
        if (st->anims[i].id == id) {
            float cur = st->anims[i].value;
            float nxt = iui_damp(cur, target, speed, st->dt);
            if (fabsf(nxt - target) < 0.002f) {
                nxt = target;
            } else {
                st->any_animating = true;
            }
            st->anims[i].value = nxt;
            st->anims[i].last_frame = st->frame_seq;
            return nxt;
        }
        if (st->anims[i].id == 0u && free_idx < 0) free_idx = i;
        if (st->anims[i].last_frame < oldest_frame) {
            oldest_frame = st->anims[i].last_frame;
            oldest_idx = i;
        }
    }

    int slot = (free_idx >= 0) ? free_idx : oldest_idx;
    st->anims[slot].id = id;
    st->anims[slot].value = target;
    st->anims[slot].last_frame = st->frame_seq;
    return target;
}

void iui_frame_begin(iui_ctx_t *ctx, float dt) {
    if (!ctx) return;
    if (ctx->arena) iui_str_arena_reset(ctx->arena);
    if (ctx->draw)  iui_draw_pool_reset(ctx->draw);
    if (ctx->focus) iui_focus_begin_frame(ctx->focus);
    if (ctx->tip)   iui_tooltip_reset(ctx->tip);
    if (ctx->in)    ctx->in->want_cursor = IUI_CURSOR_DEFAULT;
    ctx->scroll_id = 0u;
    ctx->scope     = IUI_FOCUS_SCOPE_MAIN;

    if (ctx->ui) {
        ctx->ui->frame_seq++;
        ctx->ui->dt = (dt > 0.0f && dt < 0.25f) ? dt : 0.0f;
        ctx->ui->any_animating = false;
        ctx->ui->popup_just_opened = false;
        ctx->ui->scope_depth = 0;
        ctx->ui->scope_unbalanced = false;
        if (ctx->in && !ctx->in->ptr_down && ctx->ui->active_drag_id != 0u) {
            ctx->ui->active_drag_id = 0u;
        }
        ctx->ui->menu.just_opened = false;
        if (ctx->in) {
            iui_dnd_frame_begin(&ctx->ui->dnd, ctx->in);
            if (ctx->ui->dnd.dragging) {
                ctx->in->want_cursor = IUI_CURSOR_GRABBING;
            }
        }
    }
}

bool iui_frame_end(iui_ctx_t *ctx) {
    if (!ctx) return false;
    bool anim = false;
    if (ctx->focus) {
        if (iui_focus_end_frame(ctx->focus)) anim = true;
    }
    if (ctx->ui) {
        if (ctx->ui->scope_depth != 0) ctx->ui->scope_unbalanced = true;
        if (ctx->ui->any_animating) anim = true;
        iui_dnd_frame_end(&ctx->ui->dnd);
    }
    return anim;
}

bool *iui_use_bool(iui_ctx_t *ctx, uint32_t id, bool initial) {
    return (ctx && ctx->ui) ? iui_store_bool(&ctx->ui->store, id, initial) : NULL;
}

int32_t *iui_use_int(iui_ctx_t *ctx, uint32_t id, int32_t initial) {
    return (ctx && ctx->ui) ? iui_store_int(&ctx->ui->store, id, initial) : NULL;
}

float *iui_use_float(iui_ctx_t *ctx, uint32_t id, float initial) {
    return (ctx && ctx->ui) ? iui_store_float(&ctx->ui->store, id, initial) : NULL;
}

float iui_use_spring(iui_ctx_t *ctx, uint32_t id, float target,
                     float stiffness, float damping) {
    if (!ctx || !ctx->ui) return target;
    return iui_ui_state_spring(ctx->ui, id, target, stiffness, damping);
}

void iui_tooltip_reset(iui_tooltip_state_t *tip) {
    if (!tip) return;
    tip->visible = false;
    tip->title[0] = '\0';
    tip->sub[0] = '\0';
    tip->from_keyboard = false;
    tip->anchor_x = tip->anchor_y = tip->anchor_w = tip->anchor_h = 0.0f;
}

void iui_tip_set(iui_ctx_t *ctx, const char *title, const char *sub) {
    if (!ctx || !ctx->tip || !title || !title[0]) return;
    ctx->tip->visible = true;
    ctx->tip->from_keyboard = false;
    snprintf(ctx->tip->title, sizeof(ctx->tip->title), "%s", title);
    if (sub && sub[0]) snprintf(ctx->tip->sub, sizeof(ctx->tip->sub), "%s", sub);
    else ctx->tip->sub[0] = '\0';
}

void iui_tip_set_focused(iui_ctx_t *ctx, uint32_t elem_id, const char *title, const char *sub) {
    if (!ctx || !ctx->tip || !title || !title[0]) return;
    if (ctx->tip->visible && !ctx->tip->from_keyboard) return; /* Pointer hover wins */
    Clay_ElementData ed = Clay_GetElementData((Clay_ElementId){ .id = elem_id });
    if (!ed.found || ed.boundingBox.width < 1.0f) return;
    ctx->tip->visible = true;
    ctx->tip->from_keyboard = true;
    ctx->tip->anchor_x = ed.boundingBox.x;
    ctx->tip->anchor_y = ed.boundingBox.y;
    ctx->tip->anchor_w = ed.boundingBox.width;
    ctx->tip->anchor_h = ed.boundingBox.height;
    snprintf(ctx->tip->title, sizeof(ctx->tip->title), "%s", title);
    if (sub && sub[0]) snprintf(ctx->tip->sub, sizeof(ctx->tip->sub), "%s", sub);
    else ctx->tip->sub[0] = '\0';
}

void iui_toast_show(iui_toast_state_t *toast, const char *msg, double now_ms, double duration_ms) {
    if (!toast || !msg || !msg[0]) return;
    snprintf(toast->message, sizeof(toast->message), "%s", msg);
    toast->visible = true;
    toast->shown_until_ms = now_ms + (duration_ms > 0.0 ? duration_ms : 1800.0);
}

bool iui_toast_is_visible(const iui_toast_state_t *toast, double now_ms) {
    return toast && toast->visible && toast->message[0] && now_ms < toast->shown_until_ms;
}
