#ifndef IGNITE_UI_CONTAINERS_H
#define IGNITE_UI_CONTAINERS_H

#include "iui_tokens.h"
#include "iui_widgets.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Ignite UI Design System — Layer 1 Core Containers & Feedback Primitives:
 *   - IUI_CARD         : Scoped frosted card with optional header/badge & semantic tone
 *   - IUI_SCROLL_AREA  : Scoped scroll region enforcing inline Clay_GetScrollOffset(),
 *                        dedicated scrollbar gutter, and automatic ctx->scroll_id tracking
 *   - IUI_ACCORDION    : Collapsible section with keyboard/pointer toggle & count badge
 *   - iui_w_section_header, iui_w_divider, iui_w_progress, iui_w_empty_state
 */

#define IUI_CAT2_(a, b) a##b
#define IUI_CAT_(a, b)  IUI_CAT2_(a, b)

/* ==================== Card Container ==================== */

typedef enum {
    IUI_CARD_DEFAULT = 0,
    IUI_CARD_ELEVATED,
    IUI_CARD_TINTED,
    IUI_CARD_INSET,
    IUI_CARD_OUTLINED,
} iui_card_variant_t;

typedef struct {
    iui_card_variant_t variant;
    iui_tone_t         tone;
    const char        *title;        /* Optional card header title */
    const char        *subtitle;     /* Optional subtitle under title */
    const char        *badge;        /* Optional right-aligned status badge */
    iui_tone_t         badge_tone;
    float              padding_rem;  /* 0 = default (0.75 rem) */
    float              gap_rem;      /* 0 = default (0.50 rem) */
    float              radius;       /* 0 = default (tok->rad_md) */
    bool               grow_x;       /* Default true when opts == NULL; set grow_y for height */
    bool               fixed_w_only; /* Set true with width_px > 0 for fixed-width cards */
    float              width_px;
    bool               grow_y;
} iui_card_opts_t;

typedef struct {
    bool open;
} iui_card_guard_t;

iui_card_guard_t iui_card_begin(iui_ctx_t *ctx, Clay_ElementId id, const iui_card_opts_t *opts);
void             iui_card_end(iui_card_guard_t *g);

#define IUI_CARD(ctx, id, ...) \
    for (iui_card_guard_t IUI_CAT_(_iui_card_, __LINE__) = iui_card_begin((ctx), (id), (__VA_ARGS__)); \
         IUI_CAT_(_iui_card_, __LINE__).open; \
         iui_card_end(&IUI_CAT_(_iui_card_, __LINE__)))

/* ==================== Section Header & Divider ==================== */

void iui_w_section_header(iui_ctx_t *ctx, Clay_ElementId id,
                          const char *title, const char *right_badge,
                          iui_tone_t tone);

void iui_w_divider(iui_ctx_t *ctx, Clay_ElementId id, bool vertical, iui_tone_t tone);

/* ==================== Safe Scroll Area ==================== */

typedef struct {
    bool  horizontal;     /* Enable horizontal scrolling (default: vertical only) */
    bool  vertical;       /* Ignored if both false -> defaults to vertical = true */
    bool  no_gutter;      /* Skip automatic right scrollbar gutter (only for horizontal-only) */
    float gap_rem;        /* 0 = default (0.45 rem) */
    float max_height_px;  /* 0 = GROW(0) */
} iui_scroll_opts_t;

typedef struct {
    iui_ctx_t *ctx;
    uint32_t   prev_scroll_id;
    bool       open;
} iui_scroll_guard_t;

iui_scroll_guard_t iui_scroll_area_begin(iui_ctx_t *ctx, Clay_ElementId id,
                                         const iui_scroll_opts_t *opts);
void               iui_scroll_area_end(iui_scroll_guard_t *g);

#define IUI_SCROLL_AREA(ctx, id, ...) \
    for (iui_scroll_guard_t IUI_CAT_(_iui_scr_, __LINE__) = iui_scroll_area_begin((ctx), (id), (__VA_ARGS__)); \
         IUI_CAT_(_iui_scr_, __LINE__).open; \
         iui_scroll_area_end(&IUI_CAT_(_iui_scr_, __LINE__)))

/* ==================== Accordion / Collapsible Section ==================== */

typedef struct {
    const char *title;
    const char *subtitle;
    const char *badge;
    iui_tone_t  badge_tone;
    const char *tooltip;
    float       gap_rem;      /* Body child gap; 0 = default (0.45 rem) */
} iui_accordion_opts_t;

typedef struct {
    bool open;
    bool wrapper_open;
} iui_accordion_guard_t;

iui_accordion_guard_t iui_accordion_begin(iui_ctx_t *ctx, Clay_ElementId id,
                                          bool *is_open,
                                          const iui_accordion_opts_t *opts);
void                  iui_accordion_end(iui_accordion_guard_t *g);

#define IUI_ACCORDION(ctx, id, is_open_ptr, ...) \
    for (iui_accordion_guard_t IUI_CAT_(_iui_acc_, __LINE__) = iui_accordion_begin((ctx), (id), (is_open_ptr), (__VA_ARGS__)); \
         IUI_CAT_(_iui_acc_, __LINE__).open; \
         iui_accordion_end(&IUI_CAT_(_iui_acc_, __LINE__)))

/* ==================== Progress Bar & Empty State ==================== */

typedef struct {
    const char *label;       /* Optional left label above track */
    const char *value_text;  /* Optional right value readout (e.g. "64% · 5.1 GiB") */
    iui_tone_t  tone;
    float       height_px;   /* 0 = default (clamped 0.45 rem) */
} iui_progress_opts_t;

void iui_w_progress(iui_ctx_t *ctx, Clay_ElementId id, float value_01,
                    const iui_progress_opts_t *opts);

typedef struct {
    const char *glyph;       /* Optional Nerd Font / icon glyph */
    const char *title;
    const char *subtitle;
    const char *cta_label;   /* Optional primary CTA button label */
    const char *cta_glyph;
    iui_tone_t  tone;
} iui_empty_opts_t;

/* Returns true if the optional CTA button was clicked or keyboard-activated */
bool iui_w_empty_state(iui_ctx_t *ctx, Clay_ElementId id, const iui_empty_opts_t *opts);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_CONTAINERS_H */
