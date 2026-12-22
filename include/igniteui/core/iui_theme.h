#ifndef IGNITE_UI_THEME_H
#define IGNITE_UI_THEME_H

#include "iui_types.h"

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
    float      popup_alpha;
    float      corner_radius;
    float      base_font_px;    /* 10.0 .. 28.0 px (WCAG 1.4.4 200% scaling) */
    float      zoom;            /* runtime zoom multiplier, default 1.0f (0.5 .. 2.5) */

    /* Base palette registers */
    iui_rgba_t bg;
    iui_rgba_t bg_dark;
    iui_rgba_t bg_card;
    iui_rgba_t bg_elevated;
    iui_rgba_t fg;
    iui_rgba_t fg_muted;
    iui_rgba_t fg_bright;
    iui_rgba_t accent;
    iui_rgba_t green;
    iui_rgba_t amber;
    iui_rgba_t crimson;
    iui_rgba_t purple;
} iui_theme_t;

typedef struct {
    bool       is_dark;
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
    iui_rgba_t surface_base;
    iui_rgba_t surface_card;
    iui_rgba_t surface_elevated;
    iui_rgba_t surface_popover;
    iui_rgba_t surface_hover;
    iui_rgba_t surface_tinted;
    iui_rgba_t surface_scrim;

    iui_rgba_t fg_primary;
    iui_rgba_t fg_secondary;
    iui_rgba_t fg_tertiary;

    iui_rgba_t border_subtle;
    iui_rgba_t border_strong;

    iui_rgba_t accent;
    iui_rgba_t accent_fg;
    iui_rgba_t accent_on;
    iui_rgba_t success_fg;
    iui_rgba_t warning_fg;
    iui_rgba_t warning_bg;
    iui_rgba_t warning_on;
    iui_rgba_t danger_fg;
    iui_rgba_t danger_bg;
    iui_rgba_t danger_on;
    iui_rgba_t focus_ring;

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
} iui_tokens_t;

/* Optional host-supplied theme loader callback (zero OS/compositor coupling in core) */
typedef void (*iui_theme_loader_fn)(iui_theme_t *theme, void *ud);

/* Curated built-in flagship theme presets */
typedef enum {
    IUI_PRESET_STONEBREAK_DARK  = 0, /* Basalt Obsidian + Electric Cyan + Molten Amber (default dark) */
    IUI_PRESET_IGNITE_CARBON    = 0, /* Source-compatible alias for IUI_PRESET_STONEBREAK_DARK */
    IUI_PRESET_STUDIO_INDIGO    = 1, /* Deep studio graphite + crisp Indigo accent */
    IUI_PRESET_STONEBREAK_LIGHT = 2, /* Cool Alabaster + Deep Cyan + Burnt Amber (default light) */
    IUI_PRESET_ALABASTER_LIGHT  = 2, /* Source-compatible alias for IUI_PRESET_STONEBREAK_LIGHT */
    IUI_PRESET_WARM_PAPER       = 3  /* Editorial warm ivory paper + terracotta ink */
} iui_theme_preset_t;

/* Initialize Stonebreak Core Dark or Light defaults (zero I/O) */
void        iui_theme_init_defaults(iui_theme_t *theme, bool is_dark);
void        iui_theme_init_preset(iui_theme_t *theme, iui_theme_preset_t preset);
const char *iui_theme_preset_name(iui_theme_preset_t preset);

/* Load defaults and optionally invoke host loader callback */
void iui_theme_load_with(iui_theme_t *theme, bool is_dark,
                         iui_theme_loader_fn loader_or_null, void *ud);

/* Deterministically build all semantic color, typography & spacing tokens */
void iui_tokens_build(iui_tokens_t *out, const iui_theme_t *theme,
                      const iui_rgba_t *accent_override_or_null);

/* Token resolution helpers */
iui_rgba_t iui_tok_color(const iui_tokens_t *tok, iui_color_tok_t id);
float      iui_tok_font_px(const iui_tokens_t *tok, iui_type_role_t role);
iui_bp_t   iui_breakpoint(const iui_tokens_t *tok, float avail_w);
float      iui_rem_px(const iui_tokens_t *tok, float rem_val);
float      iui_clamp_rem_px(const iui_tokens_t *tok, float min_px, float rem_val, float max_px);

/* Linearized IEC 61966-2-1 WCAG 2.2 AA/AAA contrast math */
float      iui_wcag_luma(iui_rgba_t c);
float      iui_wcag_contrast(iui_rgba_t a, iui_rgba_t b);
iui_rgba_t iui_wcag_on_color(iui_rgba_t bg);
iui_rgba_t iui_wcag_adapt_fg(iui_rgba_t fg, iui_rgba_t bg, const iui_theme_t *th, float min_ratio);
iui_rgba_t iui_rgba_over(iui_rgba_t src, iui_rgba_t dst);

/* Atomic reactive theme operations on iui_ctx_t (between-frame commit, 100% idempotent) */
void                iui_theme_toggle(iui_ctx_t *ctx);
void                iui_theme_set_dark(iui_ctx_t *ctx, bool is_dark);
void                iui_theme_apply_preset(iui_ctx_t *ctx, iui_theme_preset_t preset);
iui_theme_preset_t  iui_theme_get_preset(const iui_ctx_t *ctx);
void                iui_theme_set_base_font(iui_ctx_t *ctx, float base_font_px);
void                iui_theme_set_zoom(iui_ctx_t *ctx, float zoom);
void                iui_theme_set_corner_radius(iui_ctx_t *ctx, float radius_px);
void                iui_theme_set_reduced_motion(iui_ctx_t *ctx, bool enabled);
bool                iui_theme_reduced_motion(const iui_ctx_t *ctx);
void                iui_theme_set_loader(iui_ctx_t *ctx, iui_theme_loader_fn loader, void *ud);
void                iui_theme_reload(iui_ctx_t *ctx);
void                iui_theme_commit_pending(iui_ctx_t *ctx);
const iui_theme_t  *iui_ctx_theme(const iui_ctx_t *ctx);
const iui_tokens_t *iui_ctx_tokens(const iui_ctx_t *ctx);
iui_sig_t           iui_theme_signal(const iui_ctx_t *ctx);
iui_sig_t           iui_theme_is_dark_signal(const iui_ctx_t *ctx);

/* Runtime GPU capability tiering (paint-only reactive signal, 0 layout passes) */
iui_gpu_tier_t      iui_ctx_gpu_tier(const iui_ctx_t *ctx);
void                iui_ctx_set_gpu_tier(iui_ctx_t *ctx, iui_gpu_tier_t tier);
iui_sig_t           iui_gpu_tier_signal(const iui_ctx_t *ctx);
const char         *iui_gpu_tier_name(iui_gpu_tier_t tier);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_THEME_H */
