#ifndef IGNITE_UI_THEME_H
#define IGNITE_UI_THEME_H

#include "iui_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool       is_dark;
    float      popup_alpha;
    float      corner_radius;
    uint16_t   base_font_px;
    float      font_scale;
    uint16_t   fs_caption;
    uint16_t   fs_small;
    uint16_t   fs_body;
    uint16_t   fs_heading;
    uint16_t   fs_title;
    iui_rgba_t bg;
    iui_rgba_t bg_dark;
    iui_rgba_t bg_card;
    iui_rgba_t fg;
    iui_rgba_t fg_muted;
    iui_rgba_t fg_bright;
    iui_rgba_t accent;
    iui_rgba_t green;
    iui_rgba_t amber;
    iui_rgba_t crimson;
    iui_rgba_t purple;
} iui_theme_t;

/* Optional host-supplied theme loader callback (e.g. desktop theme bridge) */
typedef void (*iui_theme_loader_fn)(iui_theme_t *t, void *ud);

/* Initialize a clean dark or light default Ignite UI theme (zero OS/filesystem I/O) */
void iui_theme_init_defaults(iui_theme_t *t, bool is_dark);

/* Recompute font_scale and typography ramp from base_px (10..28px, WCAG 1.4.4 200%) */
void iui_theme_recompute_scale(iui_theme_t *t, uint16_t base_px,
                               uint16_t ov_cap, uint16_t ov_sm, uint16_t ov_body,
                               uint16_t ov_sub, uint16_t ov_title);

/* Load defaults and optionally invoke a host-supplied theme loader hook */
void iui_theme_load_with(iui_theme_t *t, bool default_dark,
                         iui_theme_loader_fn loader_or_null, void *ud);

/* WCAG 2.2 AA/AAA Accessibility Color Primitives (IEC 61966-2-1 linear relative luminance) */
float      iui_wcag_luma(iui_rgba_t c);
float      iui_wcag_contrast(iui_rgba_t a, iui_rgba_t b);
/* Returns optimal ink color (#0e1015 vs #fafcff) for maximum contrast on solid surface `bg` */
iui_rgba_t iui_wcag_on_color(iui_rgba_t bg);
/* Adapts foreground `fg` toward theme fg_bright until WCAG contrast vs `bg` >= `min_ratio` (e.g. 4.5f) */
iui_rgba_t iui_wcag_adapt_fg(iui_rgba_t fg, iui_rgba_t bg, const iui_theme_t *th, float min_ratio);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_THEME_H */
