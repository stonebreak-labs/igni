#include "ig_internal.h"

#include <math.h>
#include <string.h>

/* ==================== Stonebreak Core & Curated Palettes (Single Source of Truth) ==================== */

const char *ig_theme_preset_name(ig_theme_preset_t preset) {
    switch (preset) {
        case IG_PRESET_STUDIO_INDIGO:    return "Studio Indigo";
        case IG_PRESET_STONEBREAK_LIGHT: return "Stonebreak Light";
        case IG_PRESET_WARM_PAPER:       return "Warm Paper";
        case IG_PRESET_STONEBREAK_DARK:
        default:                          return "Stonebreak Dark";
    }
}

void ig_theme_init_preset(ig_theme_t *t, ig_theme_preset_t preset) {
    if (!t) return;
    memset(t, 0, sizeof(*t));
    t->corner_radius = 6.0f;
    t->base_font_px  = 14.0f;
    t->zoom          = 1.0f;

    switch (preset) {
        case IG_PRESET_STUDIO_INDIGO:
            /* Studio Indigo: refined cool carbon + crisp Linear-grade indigo */
            t->is_dark     = true;
            t->popup_alpha = 0.94f;
            t->bg          = ig_rgba_hex("#0b0c10", 1.0f);
            t->bg_dark     = ig_rgba_hex("#07080b", 1.0f);
            t->bg_card     = ig_rgba_hex("#13151d", 1.0f);
            t->bg_elevated = ig_rgba_hex("#1b1e29", 1.0f);
            t->fg          = ig_rgba_hex("#e4e6ef", 1.0f);
            t->fg_muted    = ig_rgba_hex("#8d93a8", 1.0f);
            t->fg_bright   = ig_rgba_hex("#f4f5fa", 1.0f);
            t->accent      = ig_rgba_hex("#818cf8", 1.0f);
            t->green       = ig_rgba_hex("#34d399", 1.0f);
            t->amber       = ig_rgba_hex("#fbbf24", 1.0f);
            t->crimson     = ig_rgba_hex("#fb7185", 1.0f);
            t->purple      = ig_rgba_hex("#c084fc", 1.0f);
            break;

        case IG_PRESET_WARM_PAPER:
            /* Warm Paper: editorial ivory surfaces + stepped tonal elevation + terracotta ink */
            t->is_dark     = false;
            t->popup_alpha = 0.97f;
            t->bg          = ig_rgba_hex("#f5f2eb", 1.0f);
            t->bg_dark     = ig_rgba_hex("#eae5db", 1.0f);
            t->bg_card     = ig_rgba_hex("#fffdf9", 1.0f);
            t->bg_elevated = ig_rgba_hex("#ede8de", 1.0f);
            t->fg          = ig_rgba_hex("#1c1917", 1.0f);
            t->fg_muted    = ig_rgba_hex("#615a52", 1.0f);
            t->fg_bright   = ig_rgba_hex("#12100e", 1.0f);
            t->accent      = ig_rgba_hex("#b43e14", 1.0f);
            t->green       = ig_rgba_hex("#157a40", 1.0f);
            t->amber       = ig_rgba_hex("#a15207", 1.0f);
            t->crimson     = ig_rgba_hex("#b91c3a", 1.0f);
            t->purple      = ig_rgba_hex("#6d28d9", 1.0f);
            break;

        case IG_PRESET_STONEBREAK_LIGHT:
            /* Stonebreak Core Light: Airy Alabaster + stepped tonal depth + Deep Cyan + Warm Amber */
            t->is_dark     = false;
            t->popup_alpha = 0.97f;
            t->bg          = ig_rgba_hex("#f8f9ff", 1.0f);
            t->bg_dark     = ig_rgba_hex("#eef0f7", 1.0f);
            t->bg_card     = ig_rgba_hex("#ffffff", 1.0f);
            t->bg_elevated = ig_rgba_hex("#e6e8ef", 1.0f);
            t->fg          = ig_rgba_hex("#191c21", 1.0f);
            t->fg_muted    = ig_rgba_hex("#3e484f", 1.0f);
            t->fg_bright   = ig_rgba_hex("#14171c", 1.0f);
            t->accent      = ig_rgba_hex("#006689", 1.0f);
            t->green       = ig_rgba_hex("#157a40", 1.0f);
            t->amber       = ig_rgba_hex("#b45309", 1.0f);
            t->crimson     = ig_rgba_hex("#ba1a1a", 1.0f);
            t->purple      = ig_rgba_hex("#6d28d9", 1.0f);
            break;

        case IG_PRESET_STONEBREAK_DARK:
        default:
            /* Stonebreak Core Dark: Basalt Obsidian + Electric Cyan + Warm Peach-Amber */
            t->is_dark     = true;
            t->popup_alpha = 0.94f;
            t->bg          = ig_rgba_hex("#0b0e13", 1.0f);
            t->bg_dark     = ig_rgba_hex("#07090d", 1.0f);
            t->bg_card     = ig_rgba_hex("#191c21", 1.0f);
            t->bg_elevated = ig_rgba_hex("#272a2f", 1.0f);
            t->fg          = ig_rgba_hex("#e1e2e9", 1.0f);
            t->fg_muted    = ig_rgba_hex("#87929a", 1.0f);
            t->fg_bright   = ig_rgba_hex("#e6e8f0", 1.0f);
            t->accent      = ig_rgba_hex("#00a3d9", 1.0f);
            t->green       = ig_rgba_hex("#34d399", 1.0f);
            t->amber       = ig_rgba_hex("#f2a879", 1.0f);
            t->crimson     = ig_rgba_hex("#f87171", 1.0f);
            t->purple      = ig_rgba_hex("#a78bfa", 1.0f);
            break;
    }
}

void ig_theme_init_defaults(ig_theme_t *t, bool is_dark) {
    ig_theme_init_preset(t, is_dark ? IG_PRESET_STONEBREAK_DARK : IG_PRESET_STONEBREAK_LIGHT);
}

void ig_theme_load_with(ig_theme_t *t, bool is_dark,
                         ig_theme_loader_fn loader_or_null, void *ud) {
    if (!t) return;
    ig_theme_init_defaults(t, is_dark);
    if (loader_or_null) loader_or_null(t, ud);
    t->base_font_px = ig_clampf(t->base_font_px, 10.0f, 36.0f);
    t->zoom         = ig_clampf(t->zoom > 0.0f ? t->zoom : 1.0f, 0.5f, 2.5f);
}

/* ==================== IEC 61966-2-1 WCAG 2.2 AA+ Contrast Math ==================== */

static float ig_srgb_to_lin(float c) {
    if (c <= 0.0f) return 0.0f;
    if (c >= 1.0f) return 1.0f;
    return (c <= 0.04045f) ? (c / 12.92f) : powf((c + 0.055f) / 1.055f, 2.4f);
}

float ig_wcag_luma(ig_rgba_t c) {
    return 0.2126f * ig_srgb_to_lin(c.r) +
           0.7152f * ig_srgb_to_lin(c.g) +
           0.0722f * ig_srgb_to_lin(c.b);
}

float ig_wcag_contrast(ig_rgba_t a, ig_rgba_t b) {
    float la = ig_wcag_luma(a);
    float lb = ig_wcag_luma(b);
    float hi = la > lb ? la : lb;
    float lo = la > lb ? lb : la;
    return (hi + 0.05f) / (lo + 0.05f);
}

ig_rgba_t ig_wcag_on_color(ig_rgba_t bg) {
    const ig_rgba_t dark_ink  = { 0.055f, 0.063f, 0.082f, 1.0f };
    const ig_rgba_t light_ink = { 0.980f, 0.988f, 1.000f, 1.0f };
    return (ig_wcag_contrast(dark_ink, bg) >= ig_wcag_contrast(light_ink, bg))
         ? dark_ink : light_ink;
}

ig_rgba_t ig_wcag_adapt_fg(ig_rgba_t fg, ig_rgba_t bg, const ig_theme_t *th, float min_ratio) {
    ig_rgba_t out = fg;
    out.a = 1.0f;
    ig_rgba_t target = th ? th->fg_bright : ig_wcag_on_color(bg);
    target.a = 1.0f;
    if (min_ratio < 3.0f) min_ratio = 3.0f;
    for (int i = 0; i < 24 && ig_wcag_contrast(out, bg) < min_ratio; i++) {
        out = ig_rgba_mix(out, target, 0.14f);
    }
    out.a = fg.a > 0.01f ? fg.a : 1.0f;
    return out;
}

ig_rgba_t ig_rgba_over(ig_rgba_t src, ig_rgba_t dst) {
    float sa = ig_clampf(src.a, 0.0f, 1.0f);
    float da = ig_clampf(dst.a, 0.0f, 1.0f);
    float oa = sa + da * (1.0f - sa);
    if (oa <= 1e-5f) return ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
    return ig_rgba(
        (src.r * sa + dst.r * da * (1.0f - sa)) / oa,
        (src.g * sa + dst.g * da * (1.0f - sa)) / oa,
        (src.b * sa + dst.b * da * (1.0f - sa)) / oa,
        oa
    );
}

/* ==================== Deterministic Token Builder ==================== */

void ig_tokens_build(ig_tokens_t *tok, const ig_theme_t *th,
                      const ig_rgba_t *accent_override_or_null) {
    if (!tok || !th) return;
    memset(tok, 0, sizeof(*tok));

    float base = ig_clampf(th->base_font_px > 0.0f ? th->base_font_px : 14.0f, 10.0f, 36.0f);
    float zoom = ig_clampf(th->zoom > 0.0f ? th->zoom : 1.0f, 0.5f, 2.5f);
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

    ig_rgba_t accent = accent_override_or_null ? *accent_override_or_null : th->accent;
    accent.a = 1.0f;

    tok->surface_base     = ig_rgba_a(th->bg, 1.0f);
    tok->surface_card     = th->is_dark ? ig_rgba_a(th->bg_card, 0.86f)
                                        : ig_rgba_a(th->bg_card, 0.90f);
    tok->surface_elevated = th->is_dark ? ig_rgba_a(th->bg_elevated, 0.88f)
                                        : ig_rgba_a(th->bg_elevated, 0.94f);
    tok->surface_highest  = ig_rgba_a(ig_rgba_mix(th->bg_elevated, th->fg,
                                                  th->is_dark ? 0.06f : 0.028f), 1.0f);
    tok->surface_popover  = th->is_dark ? ig_rgba_a(th->bg_elevated, 0.96f)
                                        : ig_rgba_a(th->bg_dark, 0.97f);
    tok->surface_hover    = ig_rgba_a(th->fg_bright, th->is_dark ? 0.075f : 0.055f);
    tok->surface_tinted   = ig_rgba_a(ig_rgba_mix(th->bg_card, accent, th->is_dark ? 0.14f : 0.10f), 0.90f);
    tok->surface_scrim    = ig_rgba(0.0f, 0.0f, 0.0f, th->is_dark ? 0.58f : 0.36f);

    /* Adapt semantic foregrounds against the hardest surface (elevated/highest/tinted/popover) so AA+ holds everywhere */
    ig_rgba_t ref_bg = th->bg_elevated;
    ref_bg.a = 1.0f;
    ig_rgba_t high_op   = ig_rgba_a(tok->surface_highest, 1.0f);
    ig_rgba_t tinted_op = ig_rgba_over(tok->surface_tinted, th->bg_card);
    ig_rgba_t pop_op    = ig_rgba_over(tok->surface_popover, th->bg_card);
    if (th->is_dark) {
        if (ig_wcag_luma(high_op)   > ig_wcag_luma(ref_bg)) ref_bg = high_op;
        if (ig_wcag_luma(tinted_op) > ig_wcag_luma(ref_bg)) ref_bg = tinted_op;
    } else {
        if (ig_wcag_luma(high_op)   < ig_wcag_luma(ref_bg)) ref_bg = high_op;
        if (ig_wcag_luma(tinted_op) < ig_wcag_luma(ref_bg)) ref_bg = tinted_op;
        if (ig_wcag_luma(pop_op)    < ig_wcag_luma(ref_bg)) ref_bg = pop_op;
    }

    /* Never dim fg_muted for readable copy — derive hierarchy from fg_bright */
    tok->fg_primary   = ig_rgba_a(th->fg_bright, 1.0f);
    tok->fg_secondary = ig_rgba_a(th->fg_bright, th->is_dark ? 0.82f : 0.84f);
    tok->fg_tertiary  = ig_rgba_a(th->fg_bright, th->is_dark ? 0.68f : 0.66f);

    /* Whisper-quiet hairlines calibrated for RGBA16F linear-light compositing (~13% sRGB Dark / ~7% Light) */
    tok->border_subtle = ig_rgba_a(th->fg_bright, th->is_dark ? 0.048f : 0.072f);
    tok->accent        = accent;
    tok->accent_fg     = ig_wcag_adapt_fg(accent, ref_bg, th, th->is_dark ? 6.0f : 5.0f);
    tok->accent_on     = ig_wcag_on_color(accent);
    {
        /* Guarantee WCAG 1.4.11 (>= 3.0:1) non-text contrast for neutral form/control borders */
        ig_rgba_t bd_ref = tok->surface_elevated;
        bd_ref.a = 1.0f;
        float bd_a = th->is_dark ? 0.34f : 0.42f;
        ig_rgba_t bd_s = ig_rgba_a(th->fg_bright, bd_a);
        while (bd_a < 0.99f && ig_wcag_contrast(ig_rgba_over(bd_s, bd_ref), bd_ref) < 3.15f) {
            bd_a += 0.03f;
            if (bd_a > 1.0f) bd_a = 1.0f;
            bd_s = ig_rgba_a(th->fg_bright, bd_a);
        }
        tok->border_strong = bd_s;
    }

    tok->success_fg = ig_wcag_adapt_fg(th->green, ref_bg, th, 4.8f);
    tok->warning_fg = ig_wcag_adapt_fg(th->amber, ref_bg, th, 4.8f);
    tok->warning_bg = ig_rgba_a(th->amber, 1.0f);
    tok->warning_on = ig_wcag_on_color(tok->warning_bg);
    tok->danger_fg  = ig_wcag_adapt_fg(th->crimson, ref_bg, th, 4.8f);
    tok->danger_bg  = ig_rgba_a(th->crimson, 1.0f);
    tok->danger_on  = ig_wcag_on_color(tok->danger_bg);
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
    tok->rad_sm      = ig_clampf(roundf(rem * 0.42f * rscale), 4.0f, 8.0f);
    tok->rad_md      = ig_clampf(roundf(rem * 0.50f * rscale), 5.0f, 12.0f);
    tok->rad_lg      = ig_clampf(roundf(rem * 0.85f * rscale), 8.0f, 18.0f);
    tok->gutter_sb   = ig_clampf(roundf(rem * 0.85f), 12.0f, 18.0f);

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

ig_rgba_t ig_tok_color(const ig_tokens_t *tok, ig_color_tok_t id) {
    if (!tok) return ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
    switch (id) {
        case IG_TOK_SURFACE_BASE:     return tok->surface_base;
        case IG_TOK_SURFACE_CARD:     return tok->surface_card;
        case IG_TOK_SURFACE_ELEVATED: return tok->surface_elevated;
        case IG_TOK_SURFACE_HIGHEST:  return tok->surface_highest;
        case IG_TOK_SURFACE_POPOVER:  return tok->surface_popover;
        case IG_TOK_SURFACE_HOVER:    return tok->surface_hover;
        case IG_TOK_SURFACE_TINTED:   return tok->surface_tinted;
        case IG_TOK_SURFACE_SCRIM:    return tok->surface_scrim;
        case IG_TOK_FG_PRIMARY:       return tok->fg_primary;
        case IG_TOK_FG_SECONDARY:     return tok->fg_secondary;
        case IG_TOK_FG_TERTIARY:      return tok->fg_tertiary;
        case IG_TOK_ACCENT:           return tok->accent;
        case IG_TOK_ACCENT_FG:        return tok->accent_fg;
        case IG_TOK_ACCENT_ON:        return tok->accent_on;
        case IG_TOK_BORDER_SUBTLE:    return tok->border_subtle;
        case IG_TOK_BORDER_STRONG:    return tok->border_strong;
        case IG_TOK_SUCCESS_FG:       return tok->success_fg;
        case IG_TOK_WARNING_FG:       return tok->warning_fg;
        case IG_TOK_WARNING_BG:       return tok->warning_bg;
        case IG_TOK_WARNING_ON:       return tok->warning_on;
        case IG_TOK_DANGER_FG:        return tok->danger_fg;
        case IG_TOK_DANGER_BG:        return tok->danger_bg;
        case IG_TOK_DANGER_ON:        return tok->danger_on;
        case IG_TOK_FOCUS_RING:       return tok->focus_ring;
        case IG_TOK_NONE:
        default:                       return ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
    }
}

float ig_tok_font_px(const ig_tokens_t *tok, ig_type_role_t role) {
    if (!tok) return 14.0f;
    switch (role) {
        case IG_TYPE_DISPLAY: return tok->fs_display;
        case IG_TYPE_H1:      return tok->fs_h1;
        case IG_TYPE_H2:      return tok->fs_h2;
        case IG_TYPE_H3:      return tok->fs_h3;
        case IG_TYPE_SMALL:   return tok->fs_small;
        case IG_TYPE_CODE:    return tok->fs_code;
        case IG_TYPE_CODE_SM: return tok->fs_code_sm;
        case IG_TYPE_BODY:
        default:               return tok->fs_body;
    }
}

ig_bp_t ig_breakpoint(const ig_tokens_t *tok, float avail_w) {
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float w_rem = avail_w / rem;
    if (w_rem < 24.0f) return IG_BP_XS;
    if (w_rem < 34.0f) return IG_BP_SM;
    if (w_rem < 48.0f) return IG_BP_MD;
    if (w_rem < 64.0f) return IG_BP_LG;
    return IG_BP_XL;
}

float ig_rem_px(const ig_tokens_t *tok, float rem_val) {
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    return roundf(rem * rem_val);
}

float ig_clamp_rem_px(const ig_tokens_t *tok, float min_px, float rem_val, float max_px) {
    return ig_clampf(ig_rem_px(tok, rem_val), min_px, max_px);
}

/* ==================== Atomic Between-Frame Reactive Theme Engine ==================== */

static void ig_theme_apply_now(ig_ctx_t *ctx, ig_theme_preset_t preset, float base_font_px,
                                float zoom, float corner_radius, bool layout_dirty) {
    ig_theme_t fresh;
    ig_theme_init_preset(&fresh, preset);
    if (ctx->theme_loader) ctx->theme_loader(&fresh, ctx->theme_loader_ud);
    if (base_font_px > 0.0f)  fresh.base_font_px  = ig_clampf(base_font_px, 10.0f, 36.0f);
    if (zoom > 0.0f)          fresh.zoom          = ig_clampf(zoom, 0.5f, 2.5f);
    if (corner_radius > 0.0f) fresh.corner_radius = ig_clampf(corner_radius, 2.0f, 16.0f);

    float old_rem = ctx->tokens.rem_px;
    ctx->theme_preset = preset;
    ctx->theme = fresh;
    ig_tokens_build(&ctx->tokens, &ctx->theme, NULL);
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
                 ? (uint8_t)(IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE | IG_DIRTY_PAINT)
                 : (layout_dirty ? (uint8_t)(IG_DIRTY_LAYOUT | IG_DIRTY_PAINT) : (uint8_t)IG_DIRTY_PAINT);
    for (uint32_t i = 0; i < ctx->wins.count; i++) {
        if (!ctx->wins.alive[i]) continue;
        ig_node_mark_dirty(ctx, ctx->wins.root[i], mask);
    }

    if (!ig_sig_is_null(ctx->theme_ver_sig)) {
        IG_BATCH(ctx) {
            if (rem_changed) ig_win_sync_breakpoints(ctx);
            ig_sig_set_bool(ctx, ctx->theme_dark_sig, ctx->theme.is_dark);
            ig_sig_set_i32(ctx, ctx->theme_ver_sig, ig_sig_get_i32(ctx, ctx->theme_ver_sig) + 1);
        }
    } else if (rem_changed) {
        ig_win_sync_breakpoints(ctx);
    }
}

void ig_theme_init_ctx(ig_ctx_t *ctx) {
    ctx->theme_preset   = IG_PRESET_STONEBREAK_DARK;
    ctx->pending_preset = IG_PRESET_STONEBREAK_DARK;
    ig_theme_init_preset(&ctx->theme, IG_PRESET_STONEBREAK_DARK);
    ig_tokens_build(&ctx->tokens, &ctx->theme, NULL);
    ctx->pending_dark          = ctx->theme.is_dark;
    ctx->pending_base_font     = ctx->theme.base_font_px;
    ctx->pending_zoom          = ctx->theme.zoom;
    ctx->pending_corner_radius = ctx->theme.corner_radius;
    ctx->theme_ver_sig         = ig_sig_i32(ctx, 1);
    ctx->theme_dark_sig        = ig_sig_bool(ctx, true);
    ctx->gpu_tier              = IG_GPU_TIER_FULL;
    ctx->gpu_tier_sig          = ig_sig_i32(ctx, (int32_t)IG_GPU_TIER_FULL);
}

static void ig_theme_schedule(ig_ctx_t *ctx, ig_theme_preset_t preset, float base_font,
                               float zoom, float corner_radius, bool layout_dirty) {
    if (!ctx) return;
    bool is_dark = (preset == IG_PRESET_STONEBREAK_DARK || preset == IG_PRESET_STUDIO_INDIGO);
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
        ig_theme_apply_now(ctx, preset, base_font, zoom, corner_radius, layout_dirty);
    }
}

void ig_theme_commit_pending(ig_ctx_t *ctx) {
    if (!ctx || !ctx->pending_theme_change) return;
    bool ld = ctx->pending_theme_layout_dirty;
    ig_theme_preset_t pr = ctx->pending_preset;
    float bf = ctx->pending_base_font;
    float zm = ctx->pending_zoom;
    float cr = ctx->pending_corner_radius;
    ctx->pending_theme_change       = false;
    ctx->pending_theme_layout_dirty = false;
    ig_theme_apply_now(ctx, pr, bf, zm, cr, ld);
}

void ig_theme_toggle(ig_ctx_t *ctx) {
    if (!ctx) return;
    bool cur_dark = ctx->pending_theme_change ? ctx->pending_dark : ctx->theme.is_dark;
    float bf      = ctx->pending_theme_change ? ctx->pending_base_font : ctx->theme.base_font_px;
    float zm      = ctx->pending_theme_change ? ctx->pending_zoom : ctx->theme.zoom;
    float cr      = ctx->pending_theme_change ? ctx->pending_corner_radius : ctx->theme.corner_radius;
    ig_theme_preset_t next = cur_dark ? IG_PRESET_STONEBREAK_LIGHT : IG_PRESET_STONEBREAK_DARK;
    ig_theme_schedule(ctx, next, bf, zm, cr, false);
}

void ig_theme_set_dark(ig_ctx_t *ctx, bool is_dark) {
    if (!ctx) return;
    float bf = ctx->pending_theme_change ? ctx->pending_base_font : ctx->theme.base_font_px;
    float zm = ctx->pending_theme_change ? ctx->pending_zoom : ctx->theme.zoom;
    float cr = ctx->pending_theme_change ? ctx->pending_corner_radius : ctx->theme.corner_radius;
    ig_theme_preset_t pr = is_dark ? IG_PRESET_STONEBREAK_DARK : IG_PRESET_STONEBREAK_LIGHT;
    ig_theme_schedule(ctx, pr, bf, zm, cr, false);
}

void ig_theme_apply_preset(ig_ctx_t *ctx, ig_theme_preset_t preset) {
    if (!ctx) return;
    float bf = ctx->pending_theme_change ? ctx->pending_base_font : ctx->theme.base_font_px;
    float zm = ctx->pending_theme_change ? ctx->pending_zoom : ctx->theme.zoom;
    float cr = ctx->pending_theme_change ? ctx->pending_corner_radius : ctx->theme.corner_radius;
    ig_theme_schedule(ctx, preset, bf, zm, cr, false);
}

ig_theme_preset_t ig_theme_get_preset(const ig_ctx_t *ctx) {
    if (!ctx) return IG_PRESET_STONEBREAK_DARK;
    return ctx->pending_theme_change ? ctx->pending_preset : ctx->theme_preset;
}

void ig_theme_set_base_font(ig_ctx_t *ctx, float base_font_px) {
    if (!ctx) return;
    ig_theme_preset_t pr = ctx->pending_theme_change ? ctx->pending_preset : ctx->theme_preset;
    float zm  = ctx->pending_theme_change ? ctx->pending_zoom : ctx->theme.zoom;
    float cr  = ctx->pending_theme_change ? ctx->pending_corner_radius : ctx->theme.corner_radius;
    ig_theme_schedule(ctx, pr, ig_clampf(base_font_px, 10.0f, 36.0f), zm, cr, true);
}

void ig_theme_set_zoom(ig_ctx_t *ctx, float zoom) {
    if (!ctx) return;
    ig_theme_preset_t pr = ctx->pending_theme_change ? ctx->pending_preset : ctx->theme_preset;
    float bf  = ctx->pending_theme_change ? ctx->pending_base_font : ctx->theme.base_font_px;
    float cr  = ctx->pending_theme_change ? ctx->pending_corner_radius : ctx->theme.corner_radius;
    ig_theme_schedule(ctx, pr, bf, ig_clampf(zoom, 0.5f, 2.5f), cr, true);
}

void ig_theme_set_corner_radius(ig_ctx_t *ctx, float radius_px) {
    if (!ctx) return;
    ig_theme_preset_t pr = ctx->pending_theme_change ? ctx->pending_preset : ctx->theme_preset;
    float bf  = ctx->pending_theme_change ? ctx->pending_base_font : ctx->theme.base_font_px;
    float zm  = ctx->pending_theme_change ? ctx->pending_zoom : ctx->theme.zoom;
    ig_theme_schedule(ctx, pr, bf, zm, ig_clampf(radius_px, 2.0f, 16.0f), false);
}

void ig_theme_set_reduced_motion(ig_ctx_t *ctx, bool enabled) {
    if (!ctx || ctx->calm_motion == enabled) return;
    ctx->calm_motion = enabled;
    if (!ig_sig_is_null(ctx->theme_ver_sig)) {
        ig_sig_set_i32(ctx, ctx->theme_ver_sig, ig_sig_get_i32(ctx, ctx->theme_ver_sig) + 1);
    }
}

bool ig_theme_reduced_motion(const ig_ctx_t *ctx) {
    return ctx ? ctx->calm_motion : false;
}

void ig_theme_set_loader(ig_ctx_t *ctx, ig_theme_loader_fn loader, void *ud) {
    if (!ctx) return;
    ctx->theme_loader    = loader;
    ctx->theme_loader_ud = ud;
}

void ig_theme_reload(ig_ctx_t *ctx) {
    if (!ctx) return;
    ig_theme_preset_t pr = ctx->pending_theme_change ? ctx->pending_preset : ctx->theme_preset;
    float zm  = ctx->pending_theme_change ? ctx->pending_zoom : ctx->theme.zoom;
    float cr  = ctx->pending_theme_change ? ctx->pending_corner_radius : ctx->theme.corner_radius;
    /* Pass base_font=0 so theme_loader's discovered system font size is honored */
    ig_theme_schedule(ctx, pr, 0.0f, zm, cr, true);
}

const ig_theme_t  *ig_ctx_theme(const ig_ctx_t *ctx)  { return ctx ? &ctx->theme : NULL; }
const ig_tokens_t *ig_ctx_tokens(const ig_ctx_t *ctx) { return ctx ? &ctx->tokens : NULL; }
ig_sig_t           ig_theme_signal(const ig_ctx_t *ctx) { return ctx ? ctx->theme_ver_sig : IG_SIG_NULL; }
ig_sig_t           ig_theme_is_dark_signal(const ig_ctx_t *ctx) { return ctx ? ctx->theme_dark_sig : IG_SIG_NULL; }

const char *ig_gpu_tier_name(ig_gpu_tier_t tier) {
    switch (tier) {
        case IG_GPU_TIER_SOFTWARE:  return "software";
        case IG_GPU_TIER_LOW_POWER: return "low";
        case IG_GPU_TIER_FULL:
        default:                     return "full";
    }
}

ig_gpu_tier_t ig_ctx_gpu_tier(const ig_ctx_t *ctx) {
    return ctx ? ctx->gpu_tier : IG_GPU_TIER_FULL;
}

void ig_ctx_set_gpu_tier(ig_ctx_t *ctx, ig_gpu_tier_t tier) {
    if (!ctx) return;
    if ((int)tier < (int)IG_GPU_TIER_SOFTWARE)  tier = IG_GPU_TIER_SOFTWARE;
    if ((int)tier > (int)IG_GPU_TIER_FULL)      tier = IG_GPU_TIER_FULL;
    if (ctx->gpu_tier == tier) return;
    ctx->gpu_tier = tier;
    /* Paint-only invalidation across all windows (0 layout passes!) */
    for (uint32_t i = 0u; i < ctx->wins.count; i++) {
        if (!ctx->wins.alive[i]) continue;
        ig_node_mark_dirty(ctx, ctx->wins.root[i], (uint8_t)IG_DIRTY_PAINT);
    }
    if (!ig_sig_is_null(ctx->gpu_tier_sig)) {
        ig_sig_set_i32(ctx, ctx->gpu_tier_sig, (int32_t)tier);
    }
}

ig_sig_t ig_gpu_tier_signal(const ig_ctx_t *ctx) {
    return ctx ? ctx->gpu_tier_sig : IG_SIG_NULL;
}
