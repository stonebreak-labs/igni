#ifndef IGNI_LAYOUT_H
#define IGNI_LAYOUT_H

#include "ig_types.h"
#include "ig_scene.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Pluggable text measurement callbacks (pure C11 fallback used if unset) */
#define IG_TEXT_MEAS_TABULAR_NUMS  (1u << 0)
#define IG_TEXT_MEAS_EXACT_ADVANCE (1u << 1)

typedef struct {
    uint8_t weight;            /* 0=400, 1=500, 2=600, 3=700 */
    uint8_t flags;             /* IG_TEXT_MEAS_* bitmask */
    float   letter_spacing_em; /* extra tracking per glyph cluster in em, clamped [-0.25..1.0] */
    bool    monospace;
    bool    wrap;
} ig_text_meas_opts_t;

typedef ig_vec2_t (*ig_measure_text_fn)(const char *text, size_t len, float font_px,
                                          bool monospace, bool wrap, float max_w, void *ud);
typedef ig_vec2_t (*ig_measure_text_w_fn)(const char *text, size_t len, float font_px,
                                            bool monospace, uint8_t weight, bool wrap,
                                            float max_w, void *ud);
typedef ig_vec2_t (*ig_measure_text_ex_fn)(const char *text, size_t len, float font_px,
                                             const ig_text_meas_opts_t *opts, float max_w,
                                             void *ud);
typedef float      (*ig_measure_advance_fn)(const char *text, size_t len, float font_px,
                                             bool monospace, void *ud);

typedef struct {
    uint64_t layout_pass_count;  /* increments ONLY when dirty layout work executes */
    uint64_t layout_node_visits; /* nodes visited in most recent solve (0 when paint-only) */
    uint64_t total_node_visits;  /* cumulative visits across context lifetime */
    uint64_t cache_hits;         /* clean subtrees / cached measurements skipped in O(1) */
} ig_layout_stats_t;

/* Install an extended text measurer (weight + OpenType tnum + letter-spacing). */
void ig_layout_set_measurer_ex(ig_ctx_t *ctx, ig_measure_text_ex_fn fn, void *ud);

/* Optional cached font ascent/descent ratios (em units, 0 = fallback 0.80 / 0.20) for IG_ALIGN_BASELINE. */
void ig_layout_set_font_metrics(ig_ctx_t *ctx, float sans_ascent_em, float sans_descent_em,
                                float mono_ascent_em, float mono_descent_em);

/* Install a weight-aware text measurer (preferred — matches HarfBuzz/Canvas weight shaping 1:1). */
void ig_layout_set_measurer_w(ig_ctx_t *ctx, ig_measure_text_w_fn fn, void *ud);

/* Legacy unweighted measurer wrapper: automatically applies conservative bold/semibold width scaling
 * for Display/H1/H2/H3 roles so headings cannot silently under-measure vs. weighted renderers.
 * Prefer ig_layout_set_measurer_w() for exact shaped metrics. */
void ig_layout_set_measurer(ig_ctx_t *ctx, ig_measure_text_fn fn, void *ud);

/* Solve dirty subtrees for window `win`.
 * Returns true if layout actually ran, false if skipped (0 layout work on paint-only updates).
 */
bool ig_layout_solve(ig_ctx_t *ctx, ig_win_t win);

/* Side-effect-free natural content measurement for auto-fit windows (layer-shell / popup).
 * Never mutates win->w/h, bp_sig, size_sig, focus, scroll_x/y, layout_out, observers, or flip_flush. */
void ig_layout_measure_win_content(const ig_ctx_t *ctx, ig_win_t win,
                                   float avail_w, float avail_h,
                                   bool fit_w, bool fit_h,
                                   float *out_w, float *out_h);

/* Toggle vertical edge-scroll on an auto-fit window root only when natural height exceeds workarea cap. */
void ig_layout_set_win_edge_scroll(ig_ctx_t *ctx, ig_win_t win, bool enable_y);

/* Scope-owned post-layout geometry observer callback.
 * Fires at the end of ig_layout_solve() whenever `node`'s solved rect (x, y, w, h)
 * changes by > 0.5px (or on its first non-empty layout solve). Automatically cleaned up
 * on owner scope disposal and on `node` destruction.
 */
typedef void (*ig_layout_cb_t)(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud);
void ig_node_on_layout(ig_ctx_t *ctx, ig_node_t node, ig_layout_cb_t cb, void *ud);

/* Query deterministic layout instrumentation counters */
ig_layout_stats_t ig_layout_stats(const ig_ctx_t *ctx);
uint32_t           ig_layout_pass_count(const ig_ctx_t *ctx);
void               ig_layout_stats_reset(ig_ctx_t *ctx);

/* Zero-cost monotonic runtime render-loop & reactivity telemetry counters */
typedef struct {
    uint64_t signal_writes;
    uint64_t effect_runs;
    uint32_t effect_max_flush_depth;
    uint32_t effect_cycle_trips;
    uint64_t nodes_created;
    uint64_t nodes_destroyed;
    uint64_t scopes_created;
    uint64_t scopes_disposed;
    uint64_t layout_passes;
    uint64_t layout_nodes_visited;
    uint64_t paint_dirty_frames;
    uint64_t render_plan_rebuilds;
    uint32_t active_frame_cbs;
    uint32_t active_anims;
    uint32_t alive_nodes;
    uint32_t alive_scopes;
    uint32_t alive_signals;
    uint32_t alive_effects;
    uint32_t active_list_stores;
    uint32_t active_actions_pending;
    uint32_t slot_remounts_total;
    uint32_t slot_remounts_recent;
} ig_perf_stats_t;

ig_perf_stats_t ig_ctx_perf_stats(const ig_ctx_t *ctx);
void            ig_ctx_perf_stats_reset(ig_ctx_t *ctx);

/* Resolve any ig_len_t into logical pixels given available extent and rem_px */
float ig_len_resolve(ig_len_t len, float avail_px, float rem_px, float fallback_px);

/* Scroll helpers: zero-layout-cost O(children) translation (0 layout passes!) */
bool       ig_scroll_by(ig_ctx_t *ctx, ig_node_t node, float dx, float dy);
bool       ig_scroll_by_smooth(ig_ctx_t *ctx, ig_node_t node, float dx, float dy);
void       ig_scroll_into_view(ig_ctx_t *ctx, ig_node_t scroll_node, ig_node_t target_node);
bool       ig_node_scroll_into_view(ig_ctx_t *ctx, ig_node_t target_node, float *out_scroll_y);
ig_node_t ig_find_primary_scroll_y(const ig_ctx_t *ctx, ig_win_t win);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_LAYOUT_H */
