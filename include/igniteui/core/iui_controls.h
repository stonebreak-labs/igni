#ifndef IGNITE_UI_CONTROLS_H
#define IGNITE_UI_CONTROLS_H

#include "iui_tokens.h"
#include "iui_widgets.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Ignite UI Design System — Layer 2 App-Ready Interactive Controls:
 *   - iui_w_slider_h   : Accessible horizontal slider (pointer drag + Left/Right/Home/End)
 *   - iui_w_slider_v   : Accessible vertical slider (pointer drag + Up/Down/Home/End)
 *   - iui_w_tabs       : Horizontal tab strip with Left/Right nav & narrow icon-only collapse
 *   - iui_w_segmented  : Compact segmented pill control (e.g. Auto | APU | dGPU)
 *   - iui_w_select     : Accessible dropdown trigger + anchored floating menu (Up/Down/Enter/Esc)
 */

/* ==================== Sliders (Horizontal & Vertical) ==================== */

typedef struct {
    float       min;        /* Default 0.0f */
    float       max;        /* Default 1.0f (used if max <= min) */
    float       step;       /* Keyboard step; 0 = 5% of range */
    const char *label;      /* Accessible name & optional visible header label */
    const char *value_text; /* Optional formatted readout (auto-formatted if NULL) */
    const char *tooltip;
    iui_tone_t  tone;
    float       height_px;  /* For vertical slider track height; 0 = default (8.0 rem) */
    bool        bipolar;    /* For vertical slider: center-zero [-1..+1] bar rendering */
} iui_slider_opts_t;

/* Returns true if *value changed this frame via pointer drag or keyboard step */
bool iui_w_slider_h(iui_ctx_t *ctx, Clay_ElementId id, float *value,
                    const iui_slider_opts_t *opts);

bool iui_w_slider_v(iui_ctx_t *ctx, Clay_ElementId id, float *value,
                    const iui_slider_opts_t *opts);

/* ==================== Tabs & Segmented Controls ==================== */

typedef struct {
    const char *glyph;
    const char *label;
    const char *tooltip;
    const char *badge;
} iui_tab_item_t;

typedef struct {
    float avail_w;       /* Optional container width for automatic icon-only collapse */
    bool  icon_only;     /* Force compact icon-only tabs */
    bool  grow_equal;    /* Stretch tabs equally across row */
    iui_tone_t tone;
} iui_tabs_opts_t;

/* Returns true if *active_idx changed */
bool iui_w_tabs(iui_ctx_t *ctx, Clay_ElementId id,
                const iui_tab_item_t *items, uint32_t count,
                int *active_idx, const iui_tabs_opts_t *opts);

typedef struct {
    const char *label;      /* Optional accessible group prefix */
    bool        grow_equal; /* Stretch segments evenly */
    iui_tone_t  tone;
} iui_segmented_opts_t;

/* Returns true if *active_idx changed */
bool iui_w_segmented(iui_ctx_t *ctx, Clay_ElementId id,
                     const char *const *labels, uint32_t count,
                     int *active_idx, const iui_segmented_opts_t *opts);

/* ==================== Accessible Dropdown / Select ==================== */

typedef struct {
    const char *label;       /* Visible option label */
    const char *sublabel;    /* Optional secondary description */
    const char *glyph;       /* Optional leading icon glyph */
} iui_select_option_t;

typedef struct {
    const char *label;       /* Accessible name & optional left/top label */
    const char *placeholder; /* Shown when *selected_idx < 0 */
    const char *tooltip;
    float       win_w;       /* Viewport width for popup clamping (0 = no clamp) */
    float       win_h;       /* Viewport height for popup clamping (0 = no clamp) */
    bool        grow_x;
} iui_select_opts_t;

/*
 * Handles keyboard navigation (Up/Down/Enter/Esc) for the currently open select popup.
 * Call from app key handler BEFORE focus/global shortcuts when ctx->ui->open_popup_id != 0.
 * Returns true if the key was consumed.
 */
bool iui_select_handle_key(iui_ui_state_t *ui, iui_focus_t *focus,
                           const iui_key_event_t *ev, uint32_t option_count,
                           int *out_commit_idx);

/*
 * Renders the Select trigger button and (when open via ctx->ui->open_popup_id)
 * its anchored floating dropdown menu.
 * Returns true if *selected_idx changed this frame.
 */
bool iui_w_select(iui_ctx_t *ctx, Clay_ElementId id,
                  const iui_select_option_t *options, uint32_t count,
                  int *selected_idx, const iui_select_opts_t *opts);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_CONTROLS_H */
