#include "iui_theme.h"

#include <math.h>

void iui_theme_recompute_scale(iui_theme_t *t, uint16_t base_px,
                               uint16_t ov_cap, uint16_t ov_sm, uint16_t ov_body,
                               uint16_t ov_sub, uint16_t ov_title) {
    if (!t) return;
    if (base_px < 10) base_px = 10;
    if (base_px > 28) base_px = 28;
    t->base_font_px = base_px;
    t->font_scale   = (float)base_px / 12.0f;
    t->fs_caption   = ov_cap   ? ov_cap   : (uint16_t)lroundf((float)base_px * 0.833f);
    t->fs_small     = ov_sm    ? ov_sm    : (uint16_t)lroundf((float)base_px * 0.917f);
    t->fs_body      = ov_body  ? ov_body  : base_px;
    t->fs_heading   = ov_sub   ? ov_sub   : (uint16_t)lroundf((float)base_px * 1.083f);
    t->fs_title     = ov_title ? ov_title : (uint16_t)lroundf((float)base_px * 1.167f);
    if (t->fs_caption < 10) t->fs_caption = 10;
    if (t->fs_small < 11)   t->fs_small = 11;
}

void iui_theme_init_defaults(iui_theme_t *t, bool is_dark) {
    if (!t) return;
    t->is_dark       = is_dark;
    t->popup_alpha   = 0.28f;
    t->corner_radius = 8.0f;
    iui_theme_recompute_scale(t, 12, 0, 0, 0, 0, 0);
    if (is_dark) {
        t->bg        = iui_rgba_hex("#1c0c28", 1.0f);
        t->bg_dark   = iui_rgba_hex("#0d0514", 1.0f);
        t->bg_card   = iui_rgba_hex("#231438", 1.0f);
        t->fg        = iui_rgba_hex("#dce6ff", 1.0f);
        t->fg_muted  = iui_rgba_hex("#8b72bd", 1.0f);
        t->fg_bright = iui_rgba_hex("#f0f4ff", 1.0f);
        t->accent    = iui_rgba_hex("#00D2F7", 1.0f);
        t->green     = iui_rgba_hex("#00D974", 1.0f);
        t->amber     = (iui_rgba_t){ 0.96f, 0.65f, 0.14f, 1.0f };
        t->crimson   = iui_rgba_hex("#EB3E5E", 1.0f);
        t->purple    = iui_rgba_hex("#9963ff", 1.0f);
    } else {
        t->bg        = iui_rgba_hex("#f2f4f8", 1.0f);
        t->bg_dark   = iui_rgba_hex("#e4e8f0", 1.0f);
        t->bg_card   = iui_rgba_hex("#ffffff", 1.0f);
        t->fg        = iui_rgba_hex("#1c202c", 1.0f);
        t->fg_muted  = iui_rgba_hex("#5a6275", 1.0f);
        t->fg_bright = iui_rgba_hex("#0f131c", 1.0f);
        t->accent    = iui_rgba_hex("#0066cc", 1.0f);
        t->green     = iui_rgba_hex("#0e8a4a", 1.0f);
        t->amber     = iui_rgba_hex("#b25900", 1.0f);
        t->crimson   = iui_rgba_hex("#c92a48", 1.0f);
        t->purple    = iui_rgba_hex("#6b38cc", 1.0f);
    }
}

void iui_theme_load_with(iui_theme_t *t, bool default_dark,
                         iui_theme_loader_fn loader_or_null, void *ud) {
    if (!t) return;
    iui_theme_init_defaults(t, default_dark);
    if (loader_or_null) {
        loader_or_null(t, ud);
    }
}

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
    float hi = (la > lb) ? la : lb;
    float lo = (la > lb) ? lb : la;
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
    for (int i = 0; i < 20 && iui_wcag_contrast(out, bg) < min_ratio; i++) {
        out = iui_rgba_mix(out, target, 0.14f);
    }
    out.a = fg.a > 0.01f ? fg.a : 1.0f;
    return out;
}
