#ifndef IGNITE_UI_WIDGETS_H
#define IGNITE_UI_WIDGETS_H

#include "iui_tokens.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Ignite UI Design System — Core Leaf Primitives (Buttons, Chips, Artwork,
 * Badges, List Rows, TextFields, Toggles, Toasts, Tooltips, Command Palette).
 *
 * Tokens, semantic tones, instance UI state, and frame lifecycle live in iui_tokens.h.
 * Layer 1 containers & overlays live in iui_containers.h / iui_overlays.h.
 * Layer 2 controls & data display live in iui_controls.h / iui_data.h.
 */

typedef enum {
    IUI_BTN_GHOST = 0,
    IUI_BTN_SURFACE,
    IUI_BTN_TINTED,
    IUI_BTN_SOLID,
    IUI_BTN_DANGER,
} iui_btn_variant_t;

/*
 * Accessible Circular Icon Button (>= 24x24 WCAG target, focusable, hintable, tooltip-backed).
 * Returns true if clicked via pointer OR activated via Enter/Space/Vimium Hint.
 */
bool iui_w_icon_button(iui_ctx_t *ctx, Clay_ElementId id, const char *glyph,
                       float box_sz, uint16_t glyph_px,
                       iui_btn_variant_t variant, bool active, const char *tooltip);

/*
 * Accessible Pill / Label Button (optionally icon + label, single-line IUI_TEXT_LINE).
 * Returns true on pointer click OR keyboard/hint activation.
 */
bool iui_w_button(iui_ctx_t *ctx, Clay_ElementId id, const char *glyph,
                  Clay_String label, iui_btn_variant_t variant,
                  bool active, bool grow_x, const char *tooltip);

typedef struct {
    const char       *glyph;
    const char       *label;
    const char       *tooltip; /* Optional; omitted if NULL unless label gets truncated */
    iui_btn_variant_t variant;
    bool              active;
} iui_chip_item_t;

/*
 * Width-measured multi-row wrapping Chip/Pill Flow strip.
 * Measures exact glyph+label widths, wraps cleanly within avail_w across rows,
 * ellipsizes any single chip exceeding max_chip_w (auto-attaching full tooltip
 * only when truncated or explicitly provided), and prevents text bleed/overlap.
 * Returns clicked/activated chip index, or -1 if none.
 */
int iui_w_chip_flow(iui_ctx_t *ctx, int base_id,
                    const iui_chip_item_t *items, uint32_t count,
                    float avail_w, float max_chip_w, uint32_t max_rows);

/*
 * Typed Rounded/Circular Artwork Box with guaranteed full-opacity untinted rendering
 * (unless `dimmed` is explicitly true), crisp themed rim border, and icon fallback.
 * Uses ctx->draw (iui_draw_pool_t) natively — zero per-app custom_fn boilerplate.
 */
void iui_w_artwork(iui_ctx_t *ctx, Clay_ElementId id,
                   const iui_image_slot_t *slot,
                   float size, float radius, bool dimmed,
                   const char *fallback_glyph);

/*
 * High-contrast frosted Badge / Status Pill (safe over dynamic backdrops & visualizers).
 */
void iui_w_badge(iui_ctx_t *ctx, Clay_ElementId id, const char *text,
                 iui_rgba_t tint_bg, iui_rgba_t text_fg, uint16_t font_px, bool bold);

/*
 * Accessible Selectable List Row with pixel-exact ellipsis & automatic full-text tooltip.
 * Returns true on pointer click OR Enter/Space/Hint activation.
 */
bool iui_w_list_row(iui_ctx_t *ctx, Clay_ElementId id,
                    const char *title, const char *subtitle, const char *meta,
                    bool active, bool show_dot, float row_h, float max_text_w);

/*
 * Accessible Single-Line TextField with focus ring, caret, selection tint, and IME preedit.
 * Returns true if clicked this frame (caller should focus tf).
 */
bool iui_w_textfield(iui_ctx_t *ctx, Clay_ElementId id, iui_textfield_t *tf,
                     bool grow_x, const char *leading_glyph, const char *a11y_label);

/*
 * Accessible Full-Width Toggle Switch Row (WCAG checkbox/switch semantics).
 * Returns true if toggled via pointer click OR Enter/Space/Hint activation.
 */
bool iui_w_toggle_row(iui_ctx_t *ctx, Clay_ElementId id,
                      const char *label, const char *subtitle,
                      bool checked, const char *tooltip);

/*
 * Viewport-clamped Transient Toast Confirmation Pill (place as direct child of root, outside .clip!).
 */
void iui_w_toast_overlay(iui_ctx_t *ctx, const iui_toast_state_t *toast,
                         float win_w, float win_h, float bottom_margin, double now_ms);

/*
 * Viewport-clamped Floating Tooltip Overlay (place as direct child of root, outside .clip!).
 */
void iui_w_tooltip_overlay(iui_ctx_t *ctx, float win_w, float win_h, float col_w);

/*
 * Modal Fuzzy Command Palette Overlay (Ctrl+K / ':').
 * Emits dimmed scrim + centered modal card with search field & filtered command rows.
 * Sets *out_clicked_cmd if a row is clicked by pointer.
 */
void iui_w_palette_overlay(iui_ctx_t *ctx, iui_palette_t *pal,
                           float win_w, float win_h, uint32_t *out_clicked_cmd);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_WIDGETS_H */
