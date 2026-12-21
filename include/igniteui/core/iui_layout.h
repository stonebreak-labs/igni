#ifndef IGNITE_UI_LAYOUT_H
#define IGNITE_UI_LAYOUT_H

#include "iui_types.h"
#include "iui_scene.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Pluggable text measurement callbacks (pure C11 fallback used if unset) */
typedef iui_vec2_t (*iui_measure_text_fn)(const char *text, size_t len, float font_px,
                                          bool monospace, bool wrap, float max_w, void *ud);
typedef iui_vec2_t (*iui_measure_text_w_fn)(const char *text, size_t len, float font_px,
                                            bool monospace, uint8_t weight, bool wrap,
                                            float max_w, void *ud);
typedef float      (*iui_measure_advance_fn)(const char *text, size_t len, float font_px,
                                             bool monospace, void *ud);

typedef struct {
    uint64_t layout_pass_count;  /* increments ONLY when dirty layout work executes */
    uint64_t layout_node_visits; /* nodes visited in most recent solve (0 when paint-only) */
    uint64_t total_node_visits;  /* cumulative visits across context lifetime */
    uint64_t cache_hits;         /* clean subtrees / cached measurements skipped in O(1) */
} iui_layout_stats_t;

/* Install a weight-aware text measurer (preferred — matches HarfBuzz/Canvas weight shaping 1:1). */
void iui_layout_set_measurer_w(iui_ctx_t *ctx, iui_measure_text_w_fn fn, void *ud);

/* Legacy unweighted measurer wrapper: automatically applies conservative bold/semibold width scaling
 * for Display/H1/H2/H3 roles so headings cannot silently under-measure vs. weighted renderers.
 * Prefer iui_layout_set_measurer_w() for exact shaped metrics. */
void iui_layout_set_measurer(iui_ctx_t *ctx, iui_measure_text_fn fn, void *ud);

/* Solve dirty subtrees for window `win`.
 * Returns true if layout actually ran, false if skipped (0 layout work on paint-only updates).
 */
bool iui_layout_solve(iui_ctx_t *ctx, iui_win_t win);

/* Scope-owned post-layout geometry observer callback.
 * Fires at the end of iui_layout_solve() whenever `node`'s solved rect (x, y, w, h)
 * changes by > 0.5px (or on its first non-empty layout solve). Automatically cleaned up
 * on owner scope disposal and on `node` destruction.
 */
typedef void (*iui_layout_cb_t)(iui_ctx_t *ctx, iui_node_t node, iui_rect_t rect, void *ud);
void iui_node_on_layout(iui_ctx_t *ctx, iui_node_t node, iui_layout_cb_t cb, void *ud);

/* Query deterministic layout instrumentation counters */
iui_layout_stats_t iui_layout_stats(const iui_ctx_t *ctx);
uint32_t           iui_layout_pass_count(const iui_ctx_t *ctx);
void               iui_layout_stats_reset(iui_ctx_t *ctx);

/* Resolve any iui_len_t into logical pixels given available extent and rem_px */
float iui_len_resolve(iui_len_t len, float avail_px, float rem_px, float fallback_px);

/* Scroll helpers: zero-layout-cost O(children) translation (0 layout passes!) */
bool       iui_scroll_by(iui_ctx_t *ctx, iui_node_t node, float dx, float dy);
bool       iui_scroll_by_smooth(iui_ctx_t *ctx, iui_node_t node, float dx, float dy);
void       iui_scroll_into_view(iui_ctx_t *ctx, iui_node_t scroll_node, iui_node_t target_node);
bool       iui_node_scroll_into_view(iui_ctx_t *ctx, iui_node_t target_node, float *out_scroll_y);
iui_node_t iui_find_primary_scroll_y(const iui_ctx_t *ctx, iui_win_t win);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_LAYOUT_H */
