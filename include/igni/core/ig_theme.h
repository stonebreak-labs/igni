#ifndef IGNI_THEME_H
#define IGNI_THEME_H

#include "ig_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Single Source-of-Truth Theme Palette ====================
 * Stonebreak Core Dark & Light default palettes + optional Studio Indigo & Warm Paper
 * presets + pluggable host loader. Tokens are always computed deterministically from
 * scratch (100% idempotent, 0.0000% roundtrip drift).
 */
typedef struct {
    bool       is_dark;
    bool       high_contrast;   /* WCAG AAA high-contrast boost (prefers-contrast: more / forced-colors) */
    float      popup_alpha;
    float      corner_radius;
    float      base_font_px;    /* 10.0 .. 28.0 px (WCAG 1.4.4 200% scaling) */
    float      zoom;            /* runtime zoom multiplier, default 1.0f (0.5 .. 2.5) */

    /* Base palette registers */
    ig_rgba_t bg;
    ig_rgba_t bg_dark;
    ig_rgba_t bg_card;
    ig_rgba_t bg_elevated;
    ig_rgba_t fg;
    ig_rgba_t fg_muted;
    ig_rgba_t fg_bright;
    ig_rgba_t accent;
    ig_rgba_t green;
    ig_rgba_t amber;
    ig_rgba_t crimson;
    ig_rgba_t purple;
} ig_theme_t;

typedef struct {
    bool       is_dark;
    bool       high_contrast;
    float      rem_px;          /* base_font_px * zoom (uncapped 1rem) */
    float      font_scale;      /* rem_px / 14.0f */

    /* 7-step typographic scale (px) */
    float      fs_display;
    float      fs_h1;
    float      fs_h2;
    float      fs_h3;
    float      fs_body;
    float      fs_small;
    float      fs_code;
    float      fs_code_sm;

    /* Semantic WCAG 2.2 AA+ color tokens */
    ig_rgba_t surface_base;
    ig_rgba_t surface_card;
    ig_rgba_t surface_elevated;
    ig_rgba_t surface_highest;
    ig_rgba_t surface_popover;
    ig_rgba_t surface_hover;
    ig_rgba_t surface_card_hover;
    ig_rgba_t surface_tinted;
    ig_rgba_t surface_scrim;
    ig_rgba_t surface_code;

    ig_rgba_t fg_primary;
    ig_rgba_t fg_secondary;
    ig_rgba_t fg_tertiary;

    ig_rgba_t border_subtle;
    ig_rgba_t border_strong;

    ig_rgba_t accent;
    ig_rgba_t accent_fg;
    ig_rgba_t accent_on;
    ig_rgba_t success_fg;
    ig_rgba_t warning_fg;
    ig_rgba_t warning_bg;
    ig_rgba_t warning_on;
    ig_rgba_t danger_fg;
    ig_rgba_t danger_bg;
    ig_rgba_t danger_on;
    ig_rgba_t focus_ring;

    /* Spatial rhythm & target tokens (px, derived from rem_px) */
    float      space_2xs;
    float      space_xs;
    float      space_sm;
    float      space_md;
    float      space_lg;
    float      space_xl;
    float      rad_sm;
    float      rad_md;
    float      rad_lg;
    float      gutter_sb;
    float      btn_sm;
    float      btn_md;
    float      btn_lg;
    float      pill_h;
    float      input_h;
    float      row_sm;
    float      row_md;
    float      max_col_w;
    float      icon_only_w;
} ig_tokens_t;

/* Optional host-supplied theme loader callback (zero OS/compositor coupling in core) */
typedef void (*ig_theme_loader_fn)(ig_theme_t *theme, void *ud);

/* Curated built-in flagship theme presets */
typedef enum {
    IG_PRESET_STONEBREAK_DARK  = 0, /* Basalt Obsidian + Electric Cyan + Molten Amber (default dark) */
    IG_PRESET_STUDIO_INDIGO    = 1, /* Deep studio graphite + crisp Indigo accent */
    IG_PRESET_STONEBREAK_LIGHT = 2, /* Cool Alabaster + Deep Cyan + Burnt Amber (default light) */
    IG_PRESET_ALABASTER_LIGHT  = 2, /* Source-compatible alias for IG_PRESET_STONEBREAK_LIGHT */
    IG_PRESET_WARM_PAPER       = 3  /* Editorial warm ivory paper + terracotta ink */
} ig_theme_preset_t;

/* Subpixel antialiasing policy for text rendering (paint-only, 0 layout passes) */
typedef enum {
    IG_SUBPIXEL_AUTO      = 0, /* Per-monitor auto: 3x linear-light LCD on opaque low-DPI RGB/BGR LCD, 0-LSB grayscale on OLED/HiDPI/transparent */
    IG_SUBPIXEL_GRAYSCALE = 1, /* Pure 8-bit 4-phase grayscale (0 LSB chroma, OLED-ideal) */
    IG_SUBPIXEL_RGB       = 2, /* Force 3x horizontal RGB linear-light LCD subpixel rendering (opaque surfaces) */
    IG_SUBPIXEL_BGR       = 3, /* Force 3x horizontal BGR linear-light LCD subpixel rendering (opaque surfaces) */
} ig_subpixel_policy_t;

/* Initialize Stonebreak Core Dark or Light defaults (zero I/O) */
void        ig_theme_init_defaults(ig_theme_t *theme, bool is_dark);
void        ig_theme_init_preset(ig_theme_t *theme, ig_theme_preset_t preset);
const char *ig_theme_preset_name(ig_theme_preset_t preset);

/* Load defaults and optionally invoke host loader callback */
void ig_theme_load_with(ig_theme_t *theme, bool is_dark,
                         ig_theme_loader_fn loader_or_null, void *ud);

/* Deterministically build all semantic color, typography & spacing tokens */
void ig_tokens_build(ig_tokens_t *out, const ig_theme_t *theme,
                      const ig_rgba_t *accent_override_or_null);

/* Token resolution helpers */
ig_rgba_t ig_tok_color(const ig_tokens_t *tok, ig_color_tok_t id);
float      ig_tok_font_px(const ig_tokens_t *tok, ig_type_role_t role);
ig_bp_t   ig_breakpoint(const ig_tokens_t *tok, float avail_w);
float      ig_rem_px(const ig_tokens_t *tok, float rem_val);
float      ig_clamp_rem_px(const ig_tokens_t *tok, float min_px, float rem_val, float max_px);

/* Linearized IEC 61966-2-1 WCAG 2.2 AA/AAA contrast math */
float      ig_wcag_luma(ig_rgba_t c);
float      ig_wcag_contrast(ig_rgba_t a, ig_rgba_t b);
ig_rgba_t ig_wcag_on_color(ig_rgba_t bg);
ig_rgba_t ig_wcag_adapt_fg(ig_rgba_t fg, ig_rgba_t bg, const ig_theme_t *th, float min_ratio);
ig_rgba_t ig_rgba_over(ig_rgba_t src, ig_rgba_t dst);

/* Atomic reactive theme operations on ig_ctx_t (between-frame commit, 100% idempotent) */
void                ig_theme_toggle(ig_ctx_t *ctx);
void                ig_theme_set_dark(ig_ctx_t *ctx, bool is_dark);
void                ig_theme_apply_preset(ig_ctx_t *ctx, ig_theme_preset_t preset);
ig_theme_preset_t  ig_theme_get_preset(const ig_ctx_t *ctx);
void                ig_theme_set_base_font(ig_ctx_t *ctx, float base_font_px);
void                ig_theme_set_zoom(ig_ctx_t *ctx, float zoom);
void                ig_theme_set_corner_radius(ig_ctx_t *ctx, float radius_px);
void                ig_theme_set_reduced_motion(ig_ctx_t *ctx, bool enabled);
bool                ig_theme_reduced_motion(const ig_ctx_t *ctx);
void                ig_theme_set_high_contrast(ig_ctx_t *ctx, bool enabled);
bool                ig_theme_high_contrast(const ig_ctx_t *ctx);
void                 ig_theme_set_subpixel_policy(ig_ctx_t *ctx, ig_subpixel_policy_t policy);
ig_subpixel_policy_t ig_theme_subpixel_policy(const ig_ctx_t *ctx);
void                ig_theme_set_loader(ig_ctx_t *ctx, ig_theme_loader_fn loader, void *ud);
void                ig_theme_reload(ig_ctx_t *ctx);
void                ig_theme_commit_pending(ig_ctx_t *ctx);
const ig_theme_t  *ig_ctx_theme(const ig_ctx_t *ctx);
const ig_tokens_t *ig_ctx_tokens(const ig_ctx_t *ctx);
ig_sig_t           ig_theme_signal(const ig_ctx_t *ctx);
ig_sig_t           ig_theme_is_dark_signal(const ig_ctx_t *ctx);

/* Runtime GPU capability tiering (paint-only reactive signal, 0 layout passes) */
ig_gpu_tier_t      ig_ctx_gpu_tier(const ig_ctx_t *ctx);
void                ig_ctx_set_gpu_tier(ig_ctx_t *ctx, ig_gpu_tier_t tier);
ig_sig_t           ig_gpu_tier_signal(const ig_ctx_t *ctx);
const char         *ig_gpu_tier_name(ig_gpu_tier_t tier);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_THEME_H */
