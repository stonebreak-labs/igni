#ifndef IGNITE_UI_DATA_H
#define IGNITE_UI_DATA_H

#include "iui_tokens.h"
#include "iui_widgets.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Ignite UI Design System — Layer 2 Data Display & Telemetry Widgets:
 *   - iui_w_kv_row       : Key-value metric row with tone coloring & pixel-exact ellipsis
 *   - iui_w_table_header : Column-weighted responsive table header
 *   - iui_w_table_row    : Accessible selectable table row (IUI_ROLE_TABLE_ROW, Up/Down/Enter)
 *   - iui_w_sparkline    : Native draw-pool polyline telemetry sparkline (zero custom_fn!)
 */

/* ==================== Key-Value Metric Row ==================== */

void iui_w_kv_row(iui_ctx_t *ctx, Clay_ElementId id,
                  const char *key, const char *value,
                  iui_tone_t value_tone, float max_val_w);

/* ==================== Responsive Data Table ==================== */

typedef struct {
    const char *header;
    float       width_frac; /* 0 = auto-equal weight; otherwise relative proportion (e.g. 0.40f) */
    bool        align_right;
} iui_table_col_t;

void iui_w_table_header(iui_ctx_t *ctx, Clay_ElementId id,
                        const iui_table_col_t *cols, uint32_t col_count);

/* Returns true if the row was clicked or keyboard-activated */
bool iui_w_table_row(iui_ctx_t *ctx, Clay_ElementId id,
                     const iui_table_col_t *cols,
                     const char *const *cells, uint32_t col_count,
                     float table_w, bool active, bool zebra,
                     const char *a11y_label);

/* ==================== Live Telemetry Sparkline ==================== */

typedef struct {
    const char *label;       /* Optional title above plot */
    const char *value_text;  /* Optional right-aligned current value (e.g. "6.94 ms") */
    iui_tone_t  tone;
    float       height_px;   /* Plot height; 0 = default (3.5 rem) */
    float       min_v;       /* Auto-scaled when max_v <= min_v */
    float       max_v;
    float       stroke_px;   /* 0 = default (1.1 px) */
    const char *tooltip;
} iui_sparkline_opts_t;

void iui_w_sparkline(iui_ctx_t *ctx, Clay_ElementId id,
                     const float *samples, uint32_t count,
                     const iui_sparkline_opts_t *opts);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_DATA_H */
