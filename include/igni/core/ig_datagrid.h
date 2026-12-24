#ifndef IGNI_DATAGRID_H
#define IGNI_DATAGRID_H

#include "ig_types.h"
#include "ig_scene.h"
#include "ig_signal.h"
#include "ig_event.h"
#include "ig_builder.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== 100k-Row Virtualized Reactive DataGrid (Pure ISO C11) ====================
 * O(visible) pooled row mounting scaling smoothly to 100,000+ rows with:
 * - Zero node churn on scroll & live cell data refreshes (pooled fixed_box cells)
 * - Fixed & flex column widths with interactive drag-to-resize headers (IG_CURSOR_EW_RESIZE)
 * - Clickable ascending/descending column sorting with crisp vector sort indicators
 * - Fine-grained reactive cell rendering (on_bind_row, signal-backed cells, or cell_text_fn)
 * - Full keyboard navigation (Up/Down/PageUp/PageDown/Home/End/Enter), WCAG 2.2 AA+ & rem scaling
 * - Dead-code strips to 0 B when unused.
 */

typedef struct ig_data_grid ig_data_grid_t;

typedef struct {
    const char     *title;
    float           width_rem;     /* explicit initial width in rem (> 0 = fixed; <= 0 = flex) */
    float           flex;          /* flex grow weight when width_rem <= 0 (default 1.0f) */
    float           min_width_rem; /* min width clamp for resize & narrow viewports (default 4.5rem) */
    float           max_width_rem; /* max width clamp for resize (default 48.0rem) */
    ig_text_align_t align;         /* IG_TEXT_LEFT / IG_TEXT_CENTER / IG_TEXT_RIGHT */
    bool            sortable;      /* clickable header sort toggle */
    bool            resizable;     /* interactive drag-to-resize handle on right edge */
} ig_data_grid_col_t;

/* Per-row view passed to on_bind_row (backed by pooled zero-churn scene nodes) */
typedef struct {
    ig_data_grid_t *grid;
    uint32_t        slot_idx;
    uint32_t        row_index;
    uint32_t        col_count;
    bool            selected;
    ig_node_t       row_node;
    ig_node_t      *cell_nodes;      /* array[col_count] of cell box nodes */
    ig_node_t      *cell_text_nodes; /* array[col_count] of fixed_box text nodes */
} ig_data_grid_row_t;

typedef void (*ig_data_grid_bind_row_fn)(ig_ctx_t *ctx, const ig_data_grid_row_t *row,
                                         uint32_t row_index, void *ud);
typedef void (*ig_data_grid_cell_text_fn)(uint32_t row_index, uint32_t col_index,
                                          char *out_buf, size_t out_cap, void *ud);
typedef void (*ig_data_grid_sort_fn)(ig_ctx_t *ctx, int32_t col_index, bool ascending, void *ud);
typedef void (*ig_data_grid_select_fn)(ig_ctx_t *ctx, int32_t row_index, void *ud);
typedef void (*ig_data_grid_resize_fn)(ig_ctx_t *ctx, uint32_t col_index, float new_width_rem, void *ud);

typedef struct {
    const ig_data_grid_col_t *cols;
    uint32_t                  col_count;

    /* Row count: supply either reactive i32 signal `row_count_sig` OR static `row_count` */
    ig_sig_t                  row_count_sig;
    uint32_t                  row_count;

    /* Optional reactive signals (auto-created in current scope if IG_SIG_NULL) */
    ig_sig_t                  selected_row;  /* i32 signal (-1 = none) */
    ig_sig_t                  sort_col;      /* i32 signal (-1 = unsorted) */
    ig_sig_t                  sort_asc;      /* bool signal (default true) */
    ig_sig_t                  data_version;  /* i32 signal: bump to rebind visible rows with 0 node churn */

    /* Sizing & virtualization tuning (all in CSS rem) */
    float                     row_height_rem; /* default 2.35rem */
    uint32_t                  overscan;       /* extra rows mounted above/below viewport (default 3) */
    ig_len_t                  w;              /* default 100% */
    ig_len_t                  h;              /* default 18rem (or grow(1) when fill=true) */
    bool                      fill;
    bool                      resizable_cols; /* enable drag-to-resize on all columns */

    /* Cell rendering callbacks (provide on_bind_row and/or get_cell_text) */
    ig_data_grid_bind_row_fn  on_bind_row;
    ig_data_grid_cell_text_fn get_cell_text;

    /* Interaction callbacks */
    ig_data_grid_sort_fn      on_sort;
    ig_data_grid_select_fn    on_select;
    ig_data_grid_select_fn    on_activate;    /* invoked on Enter/Space or double-click */
    ig_data_grid_resize_fn    on_col_resize;
    void                     *ud;

    const char               *a11y_label;
} ig_data_grid_spec_t;

typedef struct {
    ig_node_t       root;
    ig_node_t       viewport;
    ig_data_grid_t *grid;
} ig_data_grid_nodes_t;

ig_data_grid_nodes_t ig_build_data_grid(ig_ctx_t *ctx, const ig_data_grid_spec_t *spec);

/* Fine-grained zero-churn cell mutators (use inside on_bind_row) */
void ig_data_grid_cell_set_text(ig_ctx_t *ctx, const ig_data_grid_row_t *row,
                                uint32_t col, const char *text);
void ig_data_grid_cell_set_fg_tok(ig_ctx_t *ctx, const ig_data_grid_row_t *row,
                                  uint32_t col, ig_color_tok_t fg_tok);
void ig_data_grid_cell_bind_sig(ig_ctx_t *ctx, const ig_data_grid_row_t *row,
                                uint32_t col, ig_sig_t str_sig);

/* Runtime controls & introspection */
void      ig_data_grid_sync(ig_ctx_t *ctx, ig_data_grid_t *grid);
void      ig_data_grid_refresh(ig_ctx_t *ctx, ig_data_grid_t *grid);
void      ig_data_grid_scroll_to_row(ig_ctx_t *ctx, ig_data_grid_t *grid, uint32_t row_index);
void      ig_data_grid_set_col_width_rem(ig_ctx_t *ctx, ig_data_grid_t *grid,
                                         uint32_t col, float width_rem);
float     ig_data_grid_col_width_rem(const ig_data_grid_t *grid, uint32_t col);
uint32_t  ig_data_grid_mounted_count(const ig_data_grid_t *grid);
uint32_t  ig_data_grid_pool_capacity(const ig_data_grid_t *grid);
uint32_t  ig_data_grid_first_visible(const ig_data_grid_t *grid);
uint32_t  ig_data_grid_last_visible(const ig_data_grid_t *grid);
ig_sig_t  ig_data_grid_selected_sig(const ig_data_grid_t *grid);
ig_sig_t  ig_data_grid_sort_col_sig(const ig_data_grid_t *grid);
ig_sig_t  ig_data_grid_sort_asc_sig(const ig_data_grid_t *grid);
ig_node_t ig_data_grid_header_node(const ig_data_grid_t *grid, uint32_t col);
ig_node_t ig_data_grid_resize_handle(const ig_data_grid_t *grid, uint32_t col);
ig_node_t ig_data_grid_row_node(const ig_data_grid_t *grid, uint32_t row_index);

#define IG_DATA_GRID(...) ig_build_data_grid(_ig_ctx, (__VA_ARGS__))

#ifdef __cplusplus
}
#endif

#endif /* IGNI_DATAGRID_H */
