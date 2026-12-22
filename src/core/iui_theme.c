#include "iui_internal.h"

#include <math.h>
#include <string.h>

/* ==================== Stonebreak Core & Curated Palettes (Single Source of Truth) ==================== */

const char *iui_theme_preset_name(iui_theme_preset_t preset) {
    switch (preset) {
        case IUI_PRESET_STUDIO_INDIGO:    return "Studio Indigo";
        case IUI_PRESET_STONEBREAK_LIGHT: return "Stonebreak Light";
        case IUI_PRESET_WARM_PAPER:       return "Warm Paper";
        case IUI_PRESET_STONEBREAK_DARK:
        default:                          return "Stonebreak Dark";
    }
}

void iui_theme_init_preset(iui_theme_t *t, iui_theme_preset_t preset) {
    if (!t) return;
    memset(t, 0, sizeof(*t));
    t->corner_radius = 6.0f;
    t->base_font_px  = 14.0f;
    t->zoom          = 1.0f;

    switch (preset) {
        case IUI_PRESET_STUDIO_INDIGO:
            /* Studio Indigo: refined cool carbon + crisp Linear-grade indigo */
            t->is_dark     = true;
            t->popup_alpha = 0.94f;
            t->bg          = iui_rgba_hex("#0b0c10", 1.0f);
            t->bg_dark     = iui_rgba_hex("#0f1117", 1.0f);
            t->bg_card     = iui_rgba_hex("#13151d", 1.0f);
            t->bg_elevated = iui_rgba_hex("#1b1e29", 1.0f);
            t->fg          = iui_rgba_hex("#e4e6ef", 1.0f);
            t->fg_muted    = iui_rgba_hex("#8d93a8", 1.0f);
            t->fg_bright   = iui_rgba_hex("#f4f5fa", 1.0f);
            t->accent      = iui_rgba_hex("#818cf8", 1.0f);
            t->green       = iui_rgba_hex("#34d399", 1.0f);
            t->amber       = iui_rgba_hex("#fbbf24", 1.0f);
            t->crimson     = iui_rgba_hex("#fb7185", 1.0f);
            t->purple      = iui_rgba_hex("#c084fc", 1.0f);
            break;

        case IUI_PRESET_WARM_PAPER:
            /* Warm Paper: editorial ivory surfaces + stepped tonal elevation + terracotta ink */
            t->is_dark     = false;
            t->popup_alpha = 0.97f;
            t->bg          = iui_rgba_hex("#f5f2eb", 1.0f);
            t->bg_dark     = iui_rgba_hex("#eae5db", 1.0f);
            t->bg_card     = iui_rgba_hex("#fffdf9", 1.0f);
            t->bg_elevated = iui_rgba_hex("#ede8de", 1.0f);
            t->fg          = iui_rgba_hex("#1c1917", 1.0f);
            t->fg_muted    = iui_rgba_hex("#615a52", 1.0f);
            t->fg_bright   = iui_rgba_hex("#12100e", 1.0f);
            t->accent      = iui_rgba_hex("#b43e14", 1.0f);
            t->green       = iui_rgba_hex("#157a40", 1.0f);
            t->amber       = iui_rgba_hex("#a15207", 1.0f);
            t->crimson     = iui_rgba_hex("#b91c3a", 1.0f);
            t->purple      = iui_rgba_hex("#6d28d9", 1.0f);
            break;

        case IUI_PRESET_STONEBREAK_LIGHT:
            /* Stonebreak Core Light: Airy Alabaster + stepped tonal depth + Deep Cyan + Warm Amber */
            t->is_dark     = false;
            t->popup_alpha = 0.97f;
            t->bg          = iui_rgba_hex("#f4f7fa", 1.0f);
            t->bg_dark     = iui_rgba_hex("#edf1f6", 1.0f);
            t->bg_card     = iui_rgba_hex("#ffffff", 1.0f);
            t->bg_elevated = iui_rgba_hex("#e8edf4", 1.0f);
            t->fg          = iui_rgba_hex("#191c21", 1.0f);
            t->fg_muted    = iui_rgba_hex("#3e484f", 1.0f);
            t->fg_bright   = iui_rgba_hex("#14171c", 1.0f);
            t->accent      = iui_rgba_hex("#006689", 1.0f);
            t->green       = iui_rgba_hex("#157a40", 1.0f);
            t->amber       = iui_rgba_hex("#b45309", 1.0f);
            t->crimson     = iui_rgba_hex("#ba1a1a", 1.0f);
            t->purple      = iui_rgba_hex("#6d28d9", 1.0f);
            break;

        case IUI_PRESET_STONEBREAK_DARK:
        default:
            /* Stonebreak Core Dark: Deep OLED Obsidian + Electric Cyan + Warm Peach-Amber */
            t->is_dark     = true;
            t->popup_alpha = 0.94f;
            t->bg          = iui_rgba_hex("#090b0f", 1.0f);
            t->bg_dark     = iui_rgba_hex("#0d1117", 1.0f);
            t->bg_card     = iui_rgba_hex("#13171f", 1.0f);
            t->bg_elevated = iui_rgba_hex("#1f242e", 1.0f);
            t->fg          = iui_rgba_hex("#e1e2e9", 1.0f);
            t->fg_muted    = iui_rgba_hex("#87929a", 1.0f);
            t->fg_bright   = iui_rgba_hex("#e6e8f0", 1.0f);
            t->accent      = iui_rgba_hex("#00a3d9", 1.0f);
            t->green       = iui_rgba_hex("#34d399", 1.0f);
            t->amber       = iui_rgba_hex("#f2a879", 1.0f);
            t->crimson     = iui_rgba_hex("#f87171", 1.0f);
            t->purple      = iui_rgba_hex("#a78bfa", 1.0f);
            break;
    }
}

void iui_theme_init_defaults(iui_theme_t *t, bool is_dark) {
    iui_theme_init_preset(t, is_dark ? IUI_PRESET_STONEBREAK_DARK : IUI_PRESET_STONEBREAK_LIGHT);
}

void iui_theme_load_with(iui_theme_t *t, bool is_dark,
                         iui_theme_loader_fn loader_or_null, void *ud) {
    if (!t) return;
    iui_theme_init_defaults(t, is_dark);
    if (loader_or_null) loader_or_null(t, ud);
    t->base_font_px = iui_clampf(t->base_font_px, 10.0f, 36.0f);
    t->zoom         = iui_clampf(t->zoom > 0.0f ? t->zoom : 1.0f, 0.5f, 2.5f);
}

/* ==================== IEC 61966-2-1 WCAG 2.2 AA+ Contrast Math ==================== */

static float iui_srgb_to_lin(float c) {
    if (c <= 0.0f) return 0.0f;
    if (c >= 1.0f) return 1.0f;
    return (c <= 0.04045f) ? (c / 12.92f) : powf((c + 0.055f) / 1.055f, 2.4f);
}

float iui_wcag_luma(iui_rgba_t c) {
    return 0.2126f * iui_srgb_to_lin(c.r) +
           0.7152f * iui_srgb_to_lin(c.g) +
           0.0722f * iui_srgb_to_lin(c.b);
}

float iui_wcag_contrast(iui_rgba_t a, iui_rgba_t b) {
    float la = iui_wcag_luma(a);
    float lb = iui_wcag_luma(b);
    float hi = la > lb ? la : lb;
    float lo = la > lb ? lb : la;
    return (hi + 0.05f) / (lo + 0.05f);
}

iui_rgba_t iui_wcag_on_color(iui_rgba_t bg) {
    const iui_rgba_t dark_ink  = { 0.055f, 0.063f, 0.082f, 1.0f };
    const iui_rgba_t light_ink = { 0.980f, 0.988f, 1.000f, 1.0f };
    return (iui_wcag_contrast(dark_ink, bg) >= iui_wcag_contrast(light_ink, bg))
         ? dark_ink : light_ink;
}

iui_rgba_t iui_wcag_adapt_fg(iui_rgba_t fg, iui_rgba_t bg, const iui_theme_t *th, float min_ratio) {
    iui_rgba_t out = fg;
    out.a = 1.0f;
    iui_rgba_t target = th ? th->fg_bright : iui_wcag_on_color(bg);
    target.a = 1.0f;
    if (min_ratio < 3.0f) min_ratio = 3.0f;
    for (int i = 0; i < 24 && iui_wcag_contrast(out, bg) < min_ratio; i++) {
        out = iui_rgba_mix(out, target, 0.14f);
    }
    out.a = fg.a > 0.01f ? fg.a : 1.0f;
    return out;
}

iui_rgba_t iui_rgba_over(iui_rgba_t src, iui_rgba_t dst) {
    float sa = iui_clampf(src.a, 0.0f, 1.0f);
    float da = iui_clampf(dst.a, 0.0f, 1.0f);
    float oa = sa + da * (1.0f - sa);
    if (oa <= 1e-5f) return iui_rgba(0.0f, 0.0f, 0.0f, 0.0f);
    return iui_rgba(
        (src.r * sa + dst.r * da * (1.0f - sa)) / oa,
        (src.g * sa + dst.g * da * (1.0f - sa)) / oa,
        (src.b * sa + dst.b * da * (1.0f - sa)) / oa,
        oa
    );
}

/* ==================== Deterministic Token Builder ==================== */

void iui_tokens_build(iui_tokens_t *tok, const iui_theme_t *th,
                      const iui_rgba_t *accent_override_or_null) {
    if (!tok || !th) return;
    memset(tok, 0, sizeof(*tok));

    float base = iui_clampf(th->base_font_px > 0.0f ? th->base_font_px : 14.0f, 10.0f, 36.0f);
    float zoom = iui_clampf(th->zoom > 0.0f ? th->zoom : 1.0f, 0.5f, 2.5f);
    float rem  = base * zoom;

    tok->is_dark    = th->is_dark;
    tok->rem_px     = rem;
    tok->font_scale = rem / 14.0f;

    /* 8-step typographic scale */
    tok->fs_display = roundf(rem * 2.78f);
    tok->fs_h1      = roundf(rem * 1.85f);
    tok->fs_h2      = roundf(rem * 1.375f);
    tok->fs_h3      = roundf(rem * 1.125f);
    tok->fs_body    = roundf(rem * 1.00f);
    tok->fs_small   = fmaxf(10.0f, roundf(rem * 0.875f));
    tok->fs_code    = fmaxf(10.0f, roundf(rem * 0.9375f));
    tok->fs_code_sm = fmaxf(10.0f, roundf(rem * 0.785f));

    iui_rgba_t accent = accent_override_or_null ? *accent_override_or_null : th->accent;
    accent.a = 1.0f;

    tok->surface_base     = iui_rgba_a(th->bg, 1.0f);
    tok->surface_card     = th->is_dark ? iui_rgba_a(th->bg_card, 0.76f)
                                        : iui_rgba_a(th->bg_card, 0.90f);
    tok->surface_elevated = th->is_dark ? iui_rgba_a(th->bg_elevated, 0.88f)
                                        : iui_rgba_a(th->bg_elevated, 0.94f);
    tok->surface_popover  = th->is_dark ? iui_rgba_a(th->bg_elevated, 0.96f)
                                        : iui_rgba_a(th->bg_card, 0.97f);
    tok->surface_hover    = iui_rgba_a(th->fg_bright, th->is_dark ? 0.075f : 0.055f);
    tok->surface_tinted   = iui_rgba_a(iui_rgba_mix(th->bg_card, accent, th->is_dark ? 0.14f : 0.10f), 0.90f);
    tok->surface_scrim    = iui_rgba(0.0f, 0.0f, 0.0f, th->is_dark ? 0.58f : 0.36f);

    /* Adapt semantic foregrounds against the hardest surface (elevated/tinted) so AA+ holds everywhere */
    iui_rgba_t ref_bg = th->bg_elevated;
    ref_bg.a = 1.0f;
    iui_rgba_t tinted_op = iui_rgba_over(tok->surface_tinted, th->bg_card);
    if (th->is_dark) {
        if (iui_wcag_luma(tinted_op) > iui_wcag_luma(ref_bg)) ref_bg = tinted_op;
    } else {
        if (iui_wcag_luma(tinted_op) < iui_wcag_luma(ref_bg)) ref_bg = tinted_op;
    }

    /* Never dim fg_muted for readable copy — derive hierarchy from fg_bright */
    tok->fg_primary   = iui_rgba_a(th->fg_bright, 1.0f);
    tok->fg_secondary = iui_rgba_a(th->fg_bright, th->is_dark ? 0.82f : 0.84f);
    tok->fg_tertiary  = iui_rgba_a(th->fg_bright, th->is_dark ? 0.68f : 0.66f);

    /* Whisper-quiet hairlines calibrated for RGBA16F linear-light compositing (~7% sRGB Dark / ~7% Light) */
    tok->border_subtle = iui_rgba_a(th->fg_bright, th->is_dark ? 0.022f : 0.072f);
    tok->accent        = accent;
    tok->accent_fg     = iui_wcag_adapt_fg(accent, ref_bg, th, th->is_dark ? 6.0f : 5.0f);
    tok->accent_on     = iui_wcag_on_color(accent);
    {
        /* Guarantee WCAG 1.4.11 (>= 3.0:1) non-text contrast for neutral form/control borders */
        iui_rgba_t bd_ref = tok->surface_elevated;
        bd_ref.a = 1.0f;
        float bd_a = th->is_dark ? 0.34f : 0.42f;
        iui_rgba_t bd_s = iui_rgba_a(th->fg_bright, bd_a);
        while (bd_a < 0.99f && iui_wcag_contrast(iui_rgba_over(bd_s, bd_ref), bd_ref) < 3.15f) {
            bd_a += 0.03f;
            if (bd_a > 1.0f) bd_a = 1.0f;
            bd_s = iui_rgba_a(th->fg_bright, bd_a);
        }
        tok->border_strong = bd_s;
    }

    tok->success_fg = iui_wcag_adapt_fg(th->green, ref_bg, th, 4.8f);
    tok->warning_fg = iui_wcag_adapt_fg(th->amber, ref_bg, th, 4.8f);
    tok->warning_bg = iui_rgba_a(th->amber, 1.0f);
    tok->warning_on = iui_wcag_on_color(tok->warning_bg);
    tok->danger_fg  = iui_wcag_adapt_fg(th->crimson, ref_bg, th, 4.8f);
    tok->danger_bg  = iui_rgba_a(th->crimson, 1.0f);
    tok->danger_on  = iui_wcag_on_color(tok->danger_bg);
    tok->focus_ring = tok->accent_fg;

    /* Spatial rhythm in px derived strictly from rem_px */
    tok->space_2xs   = roundf(rem * 0.25f);
    tok->space_xs    = roundf(rem * 0.375f);
    tok->space_sm    = roundf(rem * 0.50f);
    tok->space_md    = roundf(rem * 0.75f);
    tok->space_lg    = roundf(rem * 1.00f);
    tok->space_xl    = roundf(rem * 1.50f);

    /* Stonebreak Core architectural radii (default corner_radius = 6px) */
    float rscale     = (th->corner_radius > 0.5f) ? (th->corner_radius / 6.0f) : 1.0f;
    tok->rad_sm      = iui_clampf(roundf(rem * 0.42f * rscale), 4.0f, 8.0f);
    tok->rad_md      = iui_clampf(roundf(rem * 0.50f * rscale), 5.0f, 12.0f);
    tok->rad_lg      = iui_clampf(roundf(rem * 0.85f * rscale), 8.0f, 18.0f);
    tok->gutter_sb   = iui_clampf(roundf(rem * 0.85f), 12.0f, 18.0f);

    /* WCAG 2.5.8 target size floor >= 24px */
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

iui_rgba_t iui_tok_color(const iui_tokens_t *tok, iui_color_tok_t id) {
    if (!tok) return iui_rgba(0.0f, 0.0f, 0.0f, 0.0f);
    switch (id) {
        case IUI_TOK_SURFACE_BASE:     return tok->surface_base;
        case IUI_TOK_SURFACE_CARD:     return tok->surface_card;
        case IUI_TOK_SURFACE_ELEVATED: return tok->surface_elevated;
        case IUI_TOK_SURFACE_POPOVER:  return tok->surface_popover;
        case IUI_TOK_SURFACE_HOVER:    return tok->surface_hover;
        case IUI_TOK_SURFACE_TINTED:   return tok->surface_tinted;
        case IUI_TOK_SURFACE_SCRIM:    return tok->surface_scrim;
        case IUI_TOK_FG_PRIMARY:       return tok->fg_primary;
        case IUI_TOK_FG_SECONDARY:     return tok->fg_secondary;
        case IUI_TOK_FG_TERTIARY:      return tok->fg_tertiary;
        case IUI_TOK_ACCENT:           return tok->accent;
        case IUI_TOK_ACCENT_FG:        return tok->accent_fg;
        case IUI_TOK_ACCENT_ON:        return tok->accent_on;
        case IUI_TOK_BORDER_SUBTLE:    return tok->border_subtle;
        case IUI_TOK_BORDER_STRONG:    return tok->border_strong;
        case IUI_TOK_SUCCESS_FG:       return tok->success_fg;
        case IUI_TOK_WARNING_FG:       return tok->warning_fg;
        case IUI_TOK_WARNING_BG:       return tok->warning_bg;
        case IUI_TOK_WARNING_ON:       return tok->warning_on;
        case IUI_TOK_DANGER_FG:        return tok->danger_fg;
        case IUI_TOK_DANGER_BG:        return tok->danger_bg;
        case IUI_TOK_DANGER_ON:        return tok->danger_on;
        case IUI_TOK_FOCUS_RING:       return tok->focus_ring;
        case IUI_TOK_NONE:
        default:                       return iui_rgba(0.0f, 0.0f, 0.0f, 0.0f);
    }
}

float iui_tok_font_px(const iui_tokens_t *tok, iui_type_role_t role) {
    if (!tok) return 14.0f;
    switch (role) {
        case IUI_TYPE_DISPLAY: return tok->fs_display;
        case IUI_TYPE_H1:      return tok->fs_h1;
        case IUI_TYPE_H2:      return tok->fs_h2;
        case IUI_TYPE_H3:      return tok->fs_h3;
        case IUI_TYPE_SMALL:   return tok->fs_small;
        case IUI_TYPE_CODE:    return tok->fs_code;
        case IUI_TYPE_CODE_SM: return tok->fs_code_sm;
        case IUI_TYPE_BODY:
        default:               return tok->fs_body;
    }
}

iui_bp_t iui_breakpoint(const iui_tokens_t *tok, float avail_w) {
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float w_rem = avail_w / rem;
    if (w_rem < 24.0f) return IUI_BP_XS;
    if (w_rem < 34.0f) return IUI_BP_SM;
    if (w_rem < 48.0f) return IUI_BP_MD;
    if (w_rem < 64.0f) return IUI_BP_LG;
    return IUI_BP_XL;
}

float iui_rem_px(const iui_tokens_t *tok, float rem_val) {
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    return roundf(rem * rem_val);
}

float iui_clamp_rem_px(const iui_tokens_t *tok, float min_px, float rem_val, float max_px) {
    return iui_clampf(iui_rem_px(tok, rem_val), min_px, max_px);
}

/* ==================== Atomic Between-Frame Reactive Theme Engine ==================== */

static void iui_theme_apply_now(iui_ctx_t *ctx, iui_theme_preset_t preset, float base_font_px,
                                float zoom, float corner_radius, bool layout_dirty) {
    iui_theme_t fresh;
    iui_theme_init_preset(&fresh, preset);
    if (ctx->theme_loader) ctx->theme_loader(&fresh, ctx->theme_loader_ud);
    if (base_font_px > 0.0f)  fresh.base_font_px  = iui_clampf(base_font_px, 10.0f, 36.0f);
    if (zoom > 0.0f)          fresh.zoom          = iui_clampf(zoom, 0.5f, 2.5f);
    if (corner_radius > 0.0f) fresh.corner_radius = iui_clampf(corner_radius, 2.0f, 16.0f);

    float old_rem = ctx->tokens.rem_px;
    ctx->theme_preset = preset;
    ctx->theme = fresh;
    iui_tokens_build(&ctx->tokens, &ctx->theme, NULL);
    bool rem_changed = fabsf(ctx->tokens.rem_px - old_rem) > 1e-4f;

    /* Whenever root rem_px actually changes, invalidate per-node measure & place caches across
     * all live nodes so clean definite-size subtrees always re-solve at the new rem scale.
     * Dark<->Light / preset / corner-radius toggles leave rem_px unchanged -> 0 layout passes! */
    if (rem_changed) {
        for (uint32_t i = 0u; i < ctx->nodes.count; i++) {
            if (!ctx->nodes.alive[i]) continue;
            ctx->nodes.layout_out[i].measure_valid = false;
            ctx->nodes.layout_out[i].place_valid   = false;
        }
    }

    /* Mark all window roots dirty: paint-only for dark/light/radius switch, layout+paint for font/zoom */
    uint8_t mask = rem_changed
                 ? (uint8_t)(IUI_DIRTY_LAYOUT | IUI_DIRTY_SUBTREE | IUI_DIRTY_PAINT)
                 : (layout_dirty ? (uint8_t)(IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT) : (uint8_t)IUI_DIRTY_PAINT);
    for (uint32_t i = 0; i < ctx->wins.count; i++) {
        if (!ctx->wins.alive[i]) continue;
        iui_node_mark_dirty(ctx, ctx->wins.root[i], mask);
    }

    if (!iui_sig_is_null(ctx->theme_ver_sig)) {
        IUI_BATCH(ctx) {
            if (rem_changed) iui_win_sync_breakpoints(ctx);
            iui_sig_set_bool(ctx, ctx->theme_dark_sig, ctx->theme.is_dark);
            iui_sig_set_i32(ctx, ctx->theme_ver_sig, iui_sig_get_i32(ctx, ctx->theme_ver_sig) + 1);
        }
    } else if (rem_changed) {
        iui_win_sync_breakpoints(ctx);
    }
}

void iui_theme_init_ctx(iui_ctx_t *ctx) {
    ctx->theme_preset   = IUI_PRESET_STONEBREAK_DARK;
    ctx->pending_preset = IUI_PRESET_STONEBREAK_DARK;
    iui_theme_init_preset(&ctx->theme, IUI_PRESET_STONEBREAK_DARK);
    iui_tokens_build(&ctx->tokens, &ctx->theme, NULL);
    ctx->pending_dark          = ctx->theme.is_dark;
    ctx->pending_base_font     = ctx->theme.base_font_px;
    ctx->pending_zoom          = ctx->theme.zoom;
    ctx->pending_corner_radius = ctx->theme.corner_radius;
    ctx->theme_ver_sig         = iui_sig_i32(ctx, 1);
    ctx->theme_dark_sig        = iui_sig_bool(ctx, true);
    ctx->gpu_tier              = IUI_GPU_TIER_FULL;
    ctx->gpu_tier_sig          = iui_sig_i32(ctx, (int32_t)IUI_GPU_TIER_FULL);
}

static void iui_theme_schedule(iui_ctx_t *ctx, iui_theme_preset_t preset, float base_font,
                               float zoom, float corner_radius, bool layout_dirty) {
    if (!ctx) return;
    bool is_dark = (preset == IUI_PRESET_STONEBREAK_DARK || preset == IUI_PRESET_STUDIO_INDIGO);
    if (ctx->in_frame) {
        /* Defer until frame boundary so mid-frame reads stay atomic */
        ctx->pending_theme_change = true;
        ctx->pending_theme_layout_dirty = ctx->pending_theme_layout_dirty || layout_dirty;
        ctx->pending_preset        = preset;
        ctx->pending_dark          = is_dark;
        ctx->pending_base_font     = base_font;
        ctx->pending_zoom          = zoom;
        ctx->pending_corner_radius = corner_radius;
    } else {
        iui_theme_apply_now(ctx, preset, base_font, zoom, corner_radius, layout_dirty);
    }
}

void iui_theme_commit_pending(iui_ctx_t *ctx) {
    if (!ctx || !ctx->pending_theme_change) return;
    bool ld = ctx->pending_theme_layout_dirty;
    iui_theme_preset_t pr = ctx->pending_preset;
    float bf = ctx->pending_base_font;
    float zm = ctx->pending_zoom;
    float cr = ctx->pending_corner_radius;
    ctx->pending_theme_change       = false;
    ctx->pending_theme_layout_dirty = false;
    iui_theme_apply_now(ctx, pr, bf, zm, cr, ld);
}

void iui_theme_toggle(iui_ctx_t *ctx) {
    if (!ctx) return;
    bool cur_dark = ctx->pending_theme_change ? ctx->pending_dark : ctx->theme.is_dark;
    float bf      = ctx->pending_theme_change ? ctx->pending_base_font : ctx->theme.base_font_px;
    float zm      = ctx->pending_theme_change ? ctx->pending_zoom : ctx->theme.zoom;
    float cr      = ctx->pending_theme_change ? ctx->pending_corner_radius : ctx->theme.corner_radius;
    iui_theme_preset_t next = cur_dark ? IUI_PRESET_STONEBREAK_LIGHT : IUI_PRESET_STONEBREAK_DARK;
    iui_theme_schedule(ctx, next, bf, zm, cr, false);
}

void iui_theme_set_dark(iui_ctx_t *ctx, bool is_dark) {
    if (!ctx) return;
    float bf = ctx->pending_theme_change ? ctx->pending_base_font : ctx->theme.base_font_px;
    float zm = ctx->pending_theme_change ? ctx->pending_zoom : ctx->theme.zoom;
    float cr = ctx->pending_theme_change ? ctx->pending_corner_radius : ctx->theme.corner_radius;
    iui_theme_preset_t pr = is_dark ? IUI_PRESET_STONEBREAK_DARK : IUI_PRESET_STONEBREAK_LIGHT;
    iui_theme_schedule(ctx, pr, bf, zm, cr, false);
}

void iui_theme_apply_preset(iui_ctx_t *ctx, iui_theme_preset_t preset) {
    if (!ctx) return;
    float bf = ctx->pending_theme_change ? ctx->pending_base_font : ctx->theme.base_font_px;
    float zm = ctx->pending_theme_change ? ctx->pending_zoom : ctx->theme.zoom;
    float cr = ctx->pending_theme_change ? ctx->pending_corner_radius : ctx->theme.corner_radius;
    iui_theme_schedule(ctx, preset, bf, zm, cr, false);
}

iui_theme_preset_t iui_theme_get_preset(const iui_ctx_t *ctx) {
    if (!ctx) return IUI_PRESET_STONEBREAK_DARK;
    return ctx->pending_theme_change ? ctx->pending_preset : ctx->theme_preset;
}

void iui_theme_set_base_font(iui_ctx_t *ctx, float base_font_px) {
    if (!ctx) return;
    iui_theme_preset_t pr = ctx->pending_theme_change ? ctx->pending_preset : ctx->theme_preset;
    float zm  = ctx->pending_theme_change ? ctx->pending_zoom : ctx->theme.zoom;
    float cr  = ctx->pending_theme_change ? ctx->pending_corner_radius : ctx->theme.corner_radius;
    iui_theme_schedule(ctx, pr, iui_clampf(base_font_px, 10.0f, 36.0f), zm, cr, true);
}

void iui_theme_set_zoom(iui_ctx_t *ctx, float zoom) {
    if (!ctx) return;
    iui_theme_preset_t pr = ctx->pending_theme_change ? ctx->pending_preset : ctx->theme_preset;
    float bf  = ctx->pending_theme_change ? ctx->pending_base_font : ctx->theme.base_font_px;
    float cr  = ctx->pending_theme_change ? ctx->pending_corner_radius : ctx->theme.corner_radius;
    iui_theme_schedule(ctx, pr, bf, iui_clampf(zoom, 0.5f, 2.5f), cr, true);
}

void iui_theme_set_corner_radius(iui_ctx_t *ctx, float radius_px) {
    if (!ctx) return;
    iui_theme_preset_t pr = ctx->pending_theme_change ? ctx->pending_preset : ctx->theme_preset;
    float bf  = ctx->pending_theme_change ? ctx->pending_base_font : ctx->theme.base_font_px;
    float zm  = ctx->pending_theme_change ? ctx->pending_zoom : ctx->theme.zoom;
    iui_theme_schedule(ctx, pr, bf, zm, iui_clampf(radius_px, 2.0f, 16.0f), false);
}

void iui_theme_set_reduced_motion(iui_ctx_t *ctx, bool enabled) {
    if (!ctx) return;
    ctx->calm_motion = enabled;
}

bool iui_theme_reduced_motion(const iui_ctx_t *ctx) {
    return ctx ? ctx->calm_motion : false;
}

void iui_theme_set_loader(iui_ctx_t *ctx, iui_theme_loader_fn loader, void *ud) {
    if (!ctx) return;
    ctx->theme_loader    = loader;
    ctx->theme_loader_ud = ud;
}

void iui_theme_reload(iui_ctx_t *ctx) {
    if (!ctx) return;
    iui_theme_preset_t pr = ctx->pending_theme_change ? ctx->pending_preset : ctx->theme_preset;
    float zm  = ctx->pending_theme_change ? ctx->pending_zoom : ctx->theme.zoom;
    float cr  = ctx->pending_theme_change ? ctx->pending_corner_radius : ctx->theme.corner_radius;
    /* Pass base_font=0 so theme_loader's discovered system font size is honored */
    iui_theme_schedule(ctx, pr, 0.0f, zm, cr, true);
}

const iui_theme_t  *iui_ctx_theme(const iui_ctx_t *ctx)  { return ctx ? &ctx->theme : NULL; }
const iui_tokens_t *iui_ctx_tokens(const iui_ctx_t *ctx) { return ctx ? &ctx->tokens : NULL; }
iui_sig_t           iui_theme_signal(const iui_ctx_t *ctx) { return ctx ? ctx->theme_ver_sig : IUI_SIG_NULL; }
iui_sig_t           iui_theme_is_dark_signal(const iui_ctx_t *ctx) { return ctx ? ctx->theme_dark_sig : IUI_SIG_NULL; }

const char *iui_gpu_tier_name(iui_gpu_tier_t tier) {
    switch (tier) {
        case IUI_GPU_TIER_SOFTWARE:  return "software";
        case IUI_GPU_TIER_LOW_POWER: return "low";
        case IUI_GPU_TIER_FULL:
        default:                     return "full";
    }
}

iui_gpu_tier_t iui_ctx_gpu_tier(const iui_ctx_t *ctx) {
    return ctx ? ctx->gpu_tier : IUI_GPU_TIER_FULL;
}

void iui_ctx_set_gpu_tier(iui_ctx_t *ctx, iui_gpu_tier_t tier) {
    if (!ctx) return;
    if ((int)tier < (int)IUI_GPU_TIER_SOFTWARE)  tier = IUI_GPU_TIER_SOFTWARE;
    if ((int)tier > (int)IUI_GPU_TIER_FULL)      tier = IUI_GPU_TIER_FULL;
    if (ctx->gpu_tier == tier) return;
    ctx->gpu_tier = tier;
    /* Paint-only invalidation across all windows (0 layout passes!) */
    for (uint32_t i = 0u; i < ctx->wins.count; i++) {
        if (!ctx->wins.alive[i]) continue;
        iui_node_mark_dirty(ctx, ctx->wins.root[i], (uint8_t)IUI_DIRTY_PAINT);
    }
    if (!iui_sig_is_null(ctx->gpu_tier_sig)) {
        iui_sig_set_i32(ctx, ctx->gpu_tier_sig, (int32_t)tier);
    }
}

iui_sig_t iui_gpu_tier_signal(const iui_ctx_t *ctx) {
    return ctx ? ctx->gpu_tier_sig : IUI_SIG_NULL;
}
