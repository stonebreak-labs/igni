#include "ig_internal.h"

#include <math.h>
#include <string.h>

#if defined(__GNUC__) || defined(__clang__)
#define IG_THEME_NOINLINE __attribute__((noinline))
#else
#define IG_THEME_NOINLINE
#endif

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

static IG_THEME_NOINLINE void ig_unpack_rgb_arr(ig_rgba_t *dst, const uint32_t *src, uint32_t n) {
    for (uint32_t i = 0u; i < n; i++) {
        uint32_t c = src[i];
        dst[i].r = (float)((c >> 16) & 0xFFu) / 255.0f;
        dst[i].g = (float)((c >>  8) & 0xFFu) / 255.0f;
        dst[i].b = (float)( c        & 0xFFu) / 255.0f;
        dst[i].a = 1.0f;
    }
}

void ig_theme_init_preset(ig_theme_t *t, ig_theme_preset_t preset) {
    if (!t) return;
    /* 12 palette registers per preset: bg, bg_dark, bg_card, bg_elevated,
     * fg, fg_muted, fg_bright, accent, green, amber, crimson, purple */
    static const uint32_t k_rgb[4][12] = {
        { /* IG_PRESET_STONEBREAK_DARK */
            0x101418u, 0x06080cu, 0x191c21u, 0x272a2fu,
            0xe1e2e9u, 0x87929au, 0xe6e8f0u, 0x00a3d9u,
            0x34d399u, 0xf2a879u, 0xf87171u, 0xa78bfau,
        },
        { /* IG_PRESET_STUDIO_INDIGO */
            0x0f1119u, 0x05060au, 0x161924u, 0x1f2331u,
            0xe4e6efu, 0x8d93a8u, 0xf4f5fau, 0x818cf8u,
            0x34d399u, 0xfbbf24u, 0xfb7185u, 0xc084fcu,
        },
        { /* IG_PRESET_STONEBREAK_LIGHT */
            0xf8f9ffu, 0xeef0f7u, 0xffffffu, 0xe6e8efu,
            0x191c21u, 0x3e484fu, 0x14171cu, 0x006689u,
            0x157a40u, 0xb45309u, 0xba1a1au, 0x6d28d9u,
        },
        { /* IG_PRESET_WARM_PAPER */
            0xf5f2ebu, 0xeae5dbu, 0xfffdf9u, 0xede8deu,
            0x1c1917u, 0x615a52u, 0x12100eu, 0xb43e14u,
            0x157a40u, 0xa15207u, 0xb91c3au, 0x6d28d9u,
        },
    };
    uint32_t pi = ((uint32_t)preset <= 3u) ? (uint32_t)preset : 0u;
    memset(t, 0, sizeof(*t));
    t->is_dark       = (pi < 2u);
    t->popup_alpha   = t->is_dark ? 0.94f : 0.97f;
    t->corner_radius = 6.0f;
    t->base_font_px  = 14.0f;
    t->zoom          = 1.0f;
    ig_unpack_rgb_arr(&t->bg, k_rgb[pi], 12u);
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

static IG_THEME_NOINLINE float ig_srgb_to_lin(float c) {
    if (c <= 0.0f) return 0.0f;
    if (c >= 1.0f) return 1.0f;
    return (c <= 0.04045f) ? (c / 12.92f) : powf((c + 0.055f) / 1.055f, 2.4f);
}

IG_THEME_NOINLINE float ig_wcag_luma(ig_rgba_t c) {
    return 0.2126f * ig_srgb_to_lin(c.r) +
           0.7152f * ig_srgb_to_lin(c.g) +
           0.0722f * ig_srgb_to_lin(c.b);
}

IG_THEME_NOINLINE float ig_wcag_contrast(ig_rgba_t a, ig_rgba_t b) {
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

static IG_THEME_NOINLINE void ig_wcag_adapt_to_p(ig_rgba_t *out, const ig_rgba_t *bg,
                                                 const ig_rgba_t *target, float min_ratio) {
    ig_rgba_t c = *out, b = *bg, t = *target;
    c.a = 1.0f; b.a = 1.0f; t.a = 1.0f;
    for (int i = 0; i < 40 && ig_wcag_contrast(c, b) < min_ratio; i++) {
        c = ig_rgba_mix(c, t, 0.16f);
    }
    *out = c;
}

ig_rgba_t ig_wcag_adapt_fg(ig_rgba_t fg, ig_rgba_t bg, const ig_theme_t *th, float min_ratio) {
    ig_rgba_t out = fg;
    ig_rgba_t target = th ? th->fg_bright : ig_wcag_on_color(bg);
    if (min_ratio < 3.0f) min_ratio = 3.0f;
    ig_wcag_adapt_to_p(&out, &bg, &target, min_ratio);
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

static IG_THEME_NOINLINE void ig_rgba_mix_p(ig_rgba_t *out, const ig_rgba_t *a,
                                            const ig_rgba_t *b, float t) {
    *out = ig_rgba_mix(*a, *b, t);
}

static void (*g_ig_hc_tokens_fn)(ig_tokens_t *tok, const ig_theme_t *th, ig_rgba_t accent) = NULL;

static IG_THEME_NOINLINE void ig_tokens_apply_hc(ig_tokens_t *tok, const ig_theme_t *th,
                                                 ig_rgba_t accent) {
    /* Deterministic WCAG AAA neutral ramps: >= 9.6:1 text & >= 6.1:1 borders vs all surfaces */
    static const uint32_t k_hc[2][10] = {
        { /* Light: base, card, elevated, highest, popover, fg1, fg2, fg3, bd_sub, bd_str */
            0xffffffu, 0xffffffu, 0xf2f4f8u, 0xe7eaf1u, 0xffffffu,
            0x000000u, 0x111622u, 0x262e3fu, 0x4d5769u, 0x1b2230u,
        },
        { /* Dark: base, card, elevated, highest, popover, fg1, fg2, fg3, bd_sub, bd_str */
            0x000000u, 0x0a0c12u, 0x131722u, 0x1a1f2cu, 0x0e1119u,
            0xffffffu, 0xe6e9f2u, 0xc4cbd9u, 0x9aa5b8u, 0xd8dfecu,
        },
    };
    const int d = th->is_dark ? 1 : 0;
    ig_unpack_rgb_arr(&tok->surface_base, &k_hc[d][0], 5u);
    ig_unpack_rgb_arr(&tok->fg_primary,   &k_hc[d][5], 5u);
    const ig_rgba_t *ink = &tok->fg_primary;
    const ig_rgba_t *on  = &tok->surface_base;
    tok->surface_hover  = ig_rgba_a(*ink, d ? 0.16f : 0.10f);
    tok->surface_card_hover = ig_rgba_a(ig_rgba_over(tok->surface_hover, tok->surface_card), tok->surface_card.a);
    ig_rgba_mix_p(&tok->surface_tinted, &tok->surface_card, &accent, d ? 0.14f : 0.07f);
    tok->surface_tinted.a = 1.0f;
    tok->surface_scrim  = ig_rgba(0.0f, 0.0f, 0.0f, d ? 0.78f : 0.56f);
    if (d) {
        tok->surface_code = tok->surface_highest;
    } else {
        ig_rgba_mix_p(&tok->surface_code, &tok->surface_highest, ink, 0.05f);
        tok->surface_code.a = 1.0f;
    }

    const ig_rgba_t *ref = &tok->surface_highest;
    if (d ? (ig_wcag_luma(tok->surface_tinted) > ig_wcag_luma(*ref))
          : (ig_wcag_luma(tok->surface_tinted) < ig_wcag_luma(*ref))) {
        ref = &tok->surface_tinted;
    }
    if (!d && ig_wcag_luma(tok->surface_code) < ig_wcag_luma(*ref)) {
        ref = &tok->surface_code;
    }

    const ig_rgba_t *sem_src[4] = { &accent, &th->green, &th->amber, &th->crimson };
    ig_rgba_t       *sem_dst[4] = { &tok->accent_fg, &tok->success_fg, &tok->warning_fg, &tok->danger_fg };
    for (uint32_t i = 0u; i < 4u; i++) {
        *sem_dst[i] = *sem_src[i];
        ig_wcag_adapt_to_p(sem_dst[i], ref, ink, 7.2f);
    }
    tok->focus_ring = tok->accent_fg;

    const ig_rgba_t *bg_src[3] = { &accent, &th->amber, &th->crimson };
    ig_rgba_t       *bg_dst[3] = { &tok->accent, &tok->warning_bg, &tok->danger_bg };
    ig_rgba_t       *on_dst[3] = { &tok->accent_on, &tok->warning_on, &tok->danger_on };
    for (uint32_t i = 0u; i < 3u; i++) {
        *bg_dst[i] = *bg_src[i];
        ig_wcag_adapt_to_p(bg_dst[i], ref, ink, 4.7f);
        ig_wcag_adapt_to_p(bg_dst[i], on,  ink, 7.2f);
        *on_dst[i] = *on;
    }
}

/* ==================== Deterministic Token Builder ==================== */

IG_THEME_NOINLINE void ig_tokens_build(ig_tokens_t *tok, const ig_theme_t *th,
                                       const ig_rgba_t *accent_override_or_null) {
    if (!tok || !th) return;
    memset(tok, 0, sizeof(*tok));

    float base = ig_clampf(th->base_font_px > 0.0f ? th->base_font_px : 14.0f, 10.0f, 36.0f);
    float zoom = ig_clampf(th->zoom > 0.0f ? th->zoom : 1.0f, 0.5f, 2.5f);
    float rem  = base * zoom;

    tok->is_dark       = th->is_dark;
    tok->high_contrast = th->high_contrast;
    tok->rem_px        = rem;
    tok->font_scale    = rem / 14.0f;

    /* 8-step typographic scale */
    static const float k_fs_mul[8] = { 2.78f, 1.85f, 1.375f, 1.125f, 1.00f, 0.875f, 0.9375f, 0.785f };
    float *fs_dst = &tok->fs_display;
    for (uint32_t i = 0u; i < 8u; i++) {
        float v = roundf(rem * k_fs_mul[i]);
        fs_dst[i] = (i >= 5u && v < 10.0f) ? 10.0f : v;
    }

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
    tok->surface_card_hover = ig_rgba_a(ig_rgba_over(tok->surface_hover, tok->surface_card), tok->surface_card.a);
    tok->surface_tinted   = ig_rgba_a(ig_rgba_mix(th->is_dark ? th->bg_card : th->bg, accent,
                                                  th->is_dark ? 0.14f : 0.10f), 0.90f);
    tok->surface_scrim    = ig_rgba(0.0f, 0.0f, 0.0f, th->is_dark ? 0.58f : 0.36f);
    tok->surface_code     = th->is_dark
                          ? ig_rgba_a(th->bg_dark, 1.0f)
                          : ig_rgba_a(ig_rgba_mix(th->bg_elevated, th->fg, 0.055f), 1.0f);

    /* Adapt semantic foregrounds against the hardest surface (elevated/highest/tinted/popover/code) so AA+ holds everywhere */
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
        if (ig_wcag_luma(tok->surface_code) < ig_wcag_luma(ref_bg)) ref_bg = tok->surface_code;
    }

    /* Never dim fg_muted for readable copy — derive hierarchy from fg_bright */
    tok->fg_primary   = ig_rgba_a(th->fg_bright, 1.0f);
    tok->fg_secondary = ig_rgba_a(th->fg_bright, th->is_dark ? 0.82f : 0.84f);
    tok->fg_tertiary  = ig_rgba_a(th->fg_bright, th->is_dark ? 0.68f : 0.66f);

    /* Whisper-quiet hairlines calibrated for RGBA16F linear-light compositing (~13% sRGB Dark / ~7% Light) */
    tok->border_subtle = ig_rgba_a(th->fg_bright, th->is_dark ? 0.048f : 0.072f);
    ig_rgba_t eff_accent = accent;
    if (accent_override_or_null != NULL && ig_wcag_contrast(eff_accent, ref_bg) < 3.2f) {
        eff_accent = ig_wcag_adapt_fg(eff_accent, ref_bg, th, 3.2f);
    }
    tok->accent        = eff_accent;
    tok->accent_fg     = ig_wcag_adapt_fg(accent, ref_bg, th, th->is_dark ? 6.0f : 5.0f);
    tok->accent_on     = ig_wcag_on_color(eff_accent);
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

    if (th->high_contrast && g_ig_hc_tokens_fn) {
        g_ig_hc_tokens_fn(tok, th, accent);
    }

    /* Spatial rhythm, radii & WCAG 2.5.8 target floors derived strictly from rem_px */
    float rscale = (th->corner_radius > 0.5f) ? (th->corner_radius / 6.0f) : 1.0f;
    static const float k_sp_mul[6] = { 0.25f, 0.375f, 0.50f, 0.75f, 1.00f, 1.50f };
    float *sp_dst = &tok->space_2xs;
    for (uint32_t i = 0u; i < 6u; i++) sp_dst[i] = roundf(rem * k_sp_mul[i]);

    tok->rad_sm      = ig_clampf(roundf(rem * 0.42f * rscale), 4.0f, 8.0f);
    tok->rad_md      = ig_clampf(roundf(rem * 0.50f * rscale), 5.0f, 12.0f);
    tok->rad_lg      = ig_clampf(roundf(rem * 0.85f * rscale), 8.0f, 18.0f);
    tok->gutter_sb   = ig_clampf(roundf(rem * 0.85f), 12.0f, 18.0f);

    static const float k_tgt_mul[9] = { 1.85f, 2.35f, 2.95f, 2.00f, 2.40f, 2.15f, 2.75f, 42.0f, 24.0f };
    static const float k_tgt_min[9] = { 24.0f, 32.0f, 42.0f, 26.0f, 32.0f, 28.0f, 36.0f,  0.0f,  0.0f };
    float *tgt_dst = &tok->btn_sm;
    for (uint32_t i = 0u; i < 9u; i++) {
        tgt_dst[i] = fmaxf(k_tgt_min[i], roundf(rem * k_tgt_mul[i]));
    }
}

ig_rgba_t ig_tok_color(const ig_tokens_t *tok, ig_color_tok_t id) {
    if (!tok) return ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
    switch (id) {
        case IG_TOK_SURFACE_BASE:     return tok->surface_base;
        case IG_TOK_SURFACE_CARD:     return tok->surface_card;
        case IG_TOK_SURFACE_ELEVATED: return tok->surface_elevated;
        case IG_TOK_SURFACE_HIGHEST:  return tok->surface_highest;
        case IG_TOK_SURFACE_POPOVER:  return tok->surface_popover;
        case IG_TOK_SURFACE_HOVER:      return tok->surface_hover;
        case IG_TOK_SURFACE_CARD_HOVER: return tok->surface_card_hover;
        case IG_TOK_SURFACE_TINTED:   return tok->surface_tinted;
        case IG_TOK_SURFACE_SCRIM:    return tok->surface_scrim;
        case IG_TOK_SURFACE_CODE:     return tok->surface_code;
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
                                float zoom, float corner_radius, bool high_contrast, bool layout_dirty) {
    ig_theme_t fresh;
    ig_theme_init_preset(&fresh, preset);
    if (ctx->theme_loader) ctx->theme_loader(&fresh, ctx->theme_loader_ud);
    if (base_font_px > 0.0f)  fresh.base_font_px  = ig_clampf(base_font_px, 10.0f, 36.0f);
    if (zoom > 0.0f)          fresh.zoom          = ig_clampf(zoom, 0.5f, 2.5f);
    if (corner_radius > 0.0f) fresh.corner_radius = ig_clampf(corner_radius, 2.0f, 16.0f);
    fresh.high_contrast = high_contrast;

    float old_rem = ctx->tokens.rem_px;
    ctx->theme_preset  = preset;
    ctx->high_contrast = high_contrast;
    ctx->theme         = fresh;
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
    ctx->high_contrast         = false;
    ctx->pending_high_contrast = false;
    ctx->subpixel_policy       = (uint8_t)IG_SUBPIXEL_AUTO;
    ctx->pending_base_font     = ctx->theme.base_font_px;
    ctx->pending_zoom          = ctx->theme.zoom;
    ctx->pending_corner_radius = ctx->theme.corner_radius;
    ctx->theme_ver_sig         = ig_sig_i32(ctx, 1);
    ctx->theme_dark_sig        = ig_sig_bool(ctx, true);
    ctx->gpu_tier              = IG_GPU_TIER_FULL;
    ctx->gpu_tier_sig          = ig_sig_i32(ctx, (int32_t)IG_GPU_TIER_FULL);
}

static void ig_theme_schedule(ig_ctx_t *ctx, ig_theme_preset_t preset, float base_font,
                               float zoom, float corner_radius, bool high_contrast, bool layout_dirty) {
    if (!ctx) return;
    bool is_dark = (preset == IG_PRESET_STONEBREAK_DARK || preset == IG_PRESET_STUDIO_INDIGO);
    if (ctx->in_frame) {
        /* Defer until frame boundary so mid-frame reads stay atomic */
        ctx->pending_theme_change = true;
        ctx->pending_theme_layout_dirty = ctx->pending_theme_layout_dirty || layout_dirty;
        ctx->pending_preset        = preset;
        ctx->pending_dark          = is_dark;
        ctx->pending_high_contrast = high_contrast;
        ctx->pending_base_font     = base_font;
        ctx->pending_zoom          = zoom;
        ctx->pending_corner_radius = corner_radius;
    } else {
        ig_theme_apply_now(ctx, preset, base_font, zoom, corner_radius, high_contrast, layout_dirty);
    }
}

void ig_theme_commit_pending(ig_ctx_t *ctx) {
    if (!ctx || !ctx->pending_theme_change) return;
    bool ld = ctx->pending_theme_layout_dirty;
    ig_theme_preset_t pr = ctx->pending_preset;
    bool hc = ctx->pending_high_contrast;
    float bf = ctx->pending_base_font;
    float zm = ctx->pending_zoom;
    float cr = ctx->pending_corner_radius;
    ctx->pending_theme_change       = false;
    ctx->pending_theme_layout_dirty = false;
    ig_theme_apply_now(ctx, pr, bf, zm, cr, hc, ld);
}

static void ig_theme_cur_params(const ig_ctx_t *ctx, ig_theme_preset_t *pr, float *bf,
                                float *zm, float *cr, bool *hc) {
    bool p = ctx->pending_theme_change;
    *pr = p ? ctx->pending_preset        : ctx->theme_preset;
    *bf = p ? ctx->pending_base_font     : ctx->theme.base_font_px;
    *zm = p ? ctx->pending_zoom          : ctx->theme.zoom;
    *cr = p ? ctx->pending_corner_radius : ctx->theme.corner_radius;
    *hc = p ? ctx->pending_high_contrast : ctx->high_contrast;
}

void ig_theme_toggle(ig_ctx_t *ctx) {
    if (!ctx) return;
    ig_theme_preset_t pr; float bf, zm, cr; bool hc;
    ig_theme_cur_params(ctx, &pr, &bf, &zm, &cr, &hc);
    bool cur_dark = ctx->pending_theme_change ? ctx->pending_dark : ctx->theme.is_dark;
    ig_theme_schedule(ctx, cur_dark ? IG_PRESET_STONEBREAK_LIGHT : IG_PRESET_STONEBREAK_DARK,
                      bf, zm, cr, hc, false);
}

void ig_theme_set_dark(ig_ctx_t *ctx, bool is_dark) {
    if (!ctx) return;
    ig_theme_preset_t pr; float bf, zm, cr; bool hc;
    ig_theme_cur_params(ctx, &pr, &bf, &zm, &cr, &hc);
    ig_theme_schedule(ctx, is_dark ? IG_PRESET_STONEBREAK_DARK : IG_PRESET_STONEBREAK_LIGHT,
                      bf, zm, cr, hc, false);
}

void ig_theme_apply_preset(ig_ctx_t *ctx, ig_theme_preset_t preset) {
    if (!ctx) return;
    ig_theme_preset_t pr; float bf, zm, cr; bool hc;
    ig_theme_cur_params(ctx, &pr, &bf, &zm, &cr, &hc);
    ig_theme_schedule(ctx, preset, bf, zm, cr, hc, false);
}

ig_theme_preset_t ig_theme_get_preset(const ig_ctx_t *ctx) {
    if (!ctx) return IG_PRESET_STONEBREAK_DARK;
    return ctx->pending_theme_change ? ctx->pending_preset : ctx->theme_preset;
}

void ig_theme_set_base_font(ig_ctx_t *ctx, float base_font_px) {
    if (!ctx) return;
    ig_theme_preset_t pr; float bf, zm, cr; bool hc;
    ig_theme_cur_params(ctx, &pr, &bf, &zm, &cr, &hc);
    ig_theme_schedule(ctx, pr, ig_clampf(base_font_px, 10.0f, 36.0f), zm, cr, hc, true);
}

void ig_theme_set_zoom(ig_ctx_t *ctx, float zoom) {
    if (!ctx) return;
    ig_theme_preset_t pr; float bf, zm, cr; bool hc;
    ig_theme_cur_params(ctx, &pr, &bf, &zm, &cr, &hc);
    ig_theme_schedule(ctx, pr, bf, ig_clampf(zoom, 0.5f, 2.5f), cr, hc, true);
}

void ig_theme_set_corner_radius(ig_ctx_t *ctx, float radius_px) {
    if (!ctx) return;
    ig_theme_preset_t pr; float bf, zm, cr; bool hc;
    ig_theme_cur_params(ctx, &pr, &bf, &zm, &cr, &hc);
    ig_theme_schedule(ctx, pr, bf, zm, ig_clampf(radius_px, 2.0f, 16.0f), hc, false);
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

void ig_theme_set_high_contrast(ig_ctx_t *ctx, bool enabled) {
    if (!ctx) return;
    g_ig_hc_tokens_fn = ig_tokens_apply_hc;
    ig_theme_preset_t pr; float bf, zm, cr; bool hc;
    ig_theme_cur_params(ctx, &pr, &bf, &zm, &cr, &hc);
    if (hc == enabled) return;
    ig_theme_schedule(ctx, pr, bf, zm, cr, enabled, false);
}

bool ig_theme_high_contrast(const ig_ctx_t *ctx) {
    if (!ctx) return false;
    return ctx->pending_theme_change ? ctx->pending_high_contrast : ctx->high_contrast;
}

void ig_theme_set_subpixel_policy(ig_ctx_t *ctx, ig_subpixel_policy_t policy) {
    if (!ctx) return;
    uint8_t p = ((uint32_t)policy <= (uint32_t)IG_SUBPIXEL_BGR)
              ? (uint8_t)policy : (uint8_t)IG_SUBPIXEL_AUTO;
    if (ctx->subpixel_policy == p) return;
    ctx->subpixel_policy = p;
    /* Paint-only invalidation across all windows (0 layout passes!) */
    for (uint32_t i = 0u; i < ctx->wins.count; i++) {
        if (!ctx->wins.alive[i]) continue;
        ig_node_mark_dirty(ctx, ctx->wins.root[i], (uint8_t)IG_DIRTY_PAINT);
    }
}

ig_subpixel_policy_t ig_theme_subpixel_policy(const ig_ctx_t *ctx) {
    return ctx ? (ig_subpixel_policy_t)ctx->subpixel_policy : IG_SUBPIXEL_AUTO;
}

void ig_theme_set_loader(ig_ctx_t *ctx, ig_theme_loader_fn loader, void *ud) {
    if (!ctx) return;
    ctx->theme_loader    = loader;
    ctx->theme_loader_ud = ud;
}

void ig_theme_reload(ig_ctx_t *ctx) {
    if (!ctx) return;
    ig_theme_preset_t pr; float bf, zm, cr; bool hc;
    ig_theme_cur_params(ctx, &pr, &bf, &zm, &cr, &hc);
    /* Pass base_font=0 so theme_loader's discovered system font size is honored */
    ig_theme_schedule(ctx, pr, 0.0f, zm, cr, hc, true);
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
    if (tier > IG_GPU_TIER_FULL) tier = IG_GPU_TIER_FULL;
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
