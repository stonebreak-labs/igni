#ifndef IGNI_COLLECTIONS_H
#define IGNI_COLLECTIONS_H

#include "ig_types.h"
#include "ig_scene.h"
#include "ig_signal.h"
#include "ig_event.h"
#include "ig_builder.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Multi-Selection Controller (Pure ISO C11) ====================
 * Scope-owned 64-bit keyed selection state supporting desktop single, Ctrl/Cmd toggle,
 * Shift range extend, Ctrl+A select all, and keyboard focus-follow across FOR, VLIST,
 * VGRID, and DATA_GRID. Isolated in src/core/ig_collections.c (0 B when unused).
 */

enum {
    IG_SEL_SINGLE = 0,
    IG_SEL_MULTI  = 1
};
typedef uint8_t ig_selection_mode_t;

typedef struct ig_selection ig_selection_t;
typedef uint64_t (*ig_sel_key_fn)(uint32_t idx, void *ud);

/* Scope-owned multi-selection controller (auto-disposed with current ig_scope_t) */
ig_selection_t     *ig_selection_create(ig_ctx_t *ctx, ig_selection_mode_t mode);

/* Reactive signals (all i32; primary_key_sig carries low 32 bits, 0 when empty) */
ig_sig_t            ig_selection_version_sig(const ig_selection_t *sel);
ig_sig_t            ig_selection_count_sig(const ig_selection_t *sel);
ig_sig_t            ig_selection_primary_key_sig(const ig_selection_t *sel);

/* Queries */
ig_selection_mode_t ig_selection_mode(const ig_selection_t *sel);
bool                ig_selection_contains(const ig_selection_t *sel, uint64_t key);
uint32_t            ig_selection_count(const ig_selection_t *sel);
uint64_t            ig_selection_key_at(const ig_selection_t *sel, uint32_t pos);
uint64_t            ig_selection_primary_key(const ig_selection_t *sel);
int32_t             ig_selection_anchor_index(const ig_selection_t *sel);
int32_t             ig_selection_focus_index(const ig_selection_t *sel);

/* Programmatic mutations */
void                ig_selection_clear(ig_selection_t *sel);
void                ig_selection_select_one(ig_selection_t *sel, uint32_t index, uint64_t key);
void                ig_selection_toggle(ig_selection_t *sel, uint32_t index, uint64_t key);
void                ig_selection_select_all(ig_selection_t *sel, uint32_t total_count,
                                            ig_sel_key_fn key_at, void *ud);

/* Standard desktop click & keyboard handlers */
void                ig_selection_handle_click(ig_selection_t *sel, uint32_t index, uint64_t key,
                                              uint32_t total_count, ig_sel_key_fn key_at,
                                              void *ud, uint32_t mods);
bool                ig_selection_handle_key(ig_selection_t *sel, uint32_t key, uint32_t mods,
                                            uint32_t total_count, ig_sel_key_fn key_at, void *ud);

/* ==================== Keyed Struct-Slice Helper (IG_FOR_SLICE) ====================
 * Mounts a dynamic C struct array via 64-bit keyed IG_FOR reconciliation with
 * zero sibling scope teardown on insert, remove, or reorder.
 * Use ig_for_slice_get() / IG_SLICE_AT() inside memos, effects, and click handlers
 * to resolve the live element pointer safely across caller realloc/insert/reorder.
 */

typedef struct ig_for_slice_rt ig_for_slice_ctx_t;

typedef const void *(*ig_slice_items_fn)(void *ud, uint32_t *out_count);
typedef uint64_t    (*ig_slice_key_fn)(const void *item, uint32_t index, void *ud);
typedef void        (*ig_slice_mount_fn)(ig_ctx_t *ctx, uint64_t key, ig_sig_t index_sig,
                                         const ig_for_slice_ctx_t *slice,
                                         ig_scope_t row_scope, void *ud);

typedef struct {
    ig_sig_t          list_sig;    /* Reactive signal (i32 version or ptr) triggering reconcile */
    ig_slice_items_fn items_fn;    /* Returns base pointer to struct slice and writes *out_count */
    size_t            elem_stride; /* sizeof(element_t) */
    uint32_t          key_offset;  /* Byte offset of uint64_t key field (used when key_fn == NULL & !index_keys) */
    bool              index_keys;  /* If true (and key_fn == NULL), key by element index */
    ig_slice_key_fn   key_fn;      /* Optional custom 64-bit key extractor (overrides key_offset) */
    ig_slice_mount_fn mount_item;  /* Mounts children into active builder parent inside row_scope */
    void             *ud;
    ig_edges_t        pad;         /* Optional host container padding */
    ig_len_t          gap;         /* Optional host container gap */
    ig_flex_dir_t     dir;         /* Optional host flex direction (default IG_DIR_COL) */
    bool              wrap;        /* Optional host flex wrap */
} ig_for_slice_t;

ig_node_t   ig_for_slice(ig_ctx_t *ctx, ig_node_t parent, const ig_for_slice_t *spec);
const void *ig_for_slice_get(ig_ctx_t *ctx, const ig_for_slice_ctx_t *slice, ig_sig_t index_sig);

#define IG_FOR_SLICE(...) ig_for_slice(_ig_ctx, ig_builder_parent(_ig_ctx), (__VA_ARGS__))
#define IG_SLICE_AT(ctx, slice, T, index_sig) \
    ((const T *)ig_for_slice_get((ctx), (slice), (index_sig)))

/* ==================== Virtualized 2D Responsive Grid (IG_VGRID) ====================
 * Retained O(visible) 2D virtualized card grid for 100k+ items at 144Hz.
 * Recomputes responsive auto-fit columns on layout resize and supports 2D keyboard
 * navigation (Left/Right/Up/Down/Home/End/PageUp/PageDown) + scroll-into-view.
 * Isolated in src/core/ig_vgrid.c (0 B when unused).
 */

typedef struct {
    ig_sig_t             total_count;    /* Reactive i32 total item count signal */
    ig_selection_t      *selection;      /* Optional multi-selection controller */
    ig_sig_t             selected_index; /* Optional i32 single-selected index signal */
    float                min_col_rem;    /* Min column width in rem (default 11.0f) */
    float                row_height_rem; /* Row height in rem (default 9.5f) */
    float                gap_rem;        /* Column & row gap in rem (default 0.65f) */
    uint32_t             overscan_rows;  /* Extra rows mounted above/below viewport (default 2) */
    ig_len_t             w;
    ig_len_t             h;
    bool                 fill;
    const char          *a11y_label;
    ig_virt_key_fn       key_fn;         /* Optional 64-bit key extractor (default: index) */
    ig_virt_mount_row_fn mount_cell;     /* Mounts cell content inside cell_container */
    void                *ud;
} ig_vgrid_t;

typedef struct ig_vgrid_rt ig_vgrid_rt_t;

typedef struct {
    ig_node_t      scroll_box;
    ig_vgrid_rt_t *vg;
} ig_vgrid_nodes_t;

ig_vgrid_nodes_t ig_build_vgrid(ig_ctx_t *ctx, const ig_vgrid_t *spec);
void             ig_vgrid_sync(ig_ctx_t *ctx, ig_vgrid_rt_t *vg);
uint32_t         ig_vgrid_cols(const ig_vgrid_rt_t *vg);
uint32_t         ig_vgrid_mounted_count(const ig_vgrid_rt_t *vg);
uint32_t         ig_vgrid_first_visible_row(const ig_vgrid_rt_t *vg);
uint32_t         ig_vgrid_last_visible_row(const ig_vgrid_rt_t *vg);
void             ig_vgrid_scroll_to_index(ig_ctx_t *ctx, ig_vgrid_rt_t *vg, uint32_t index);

#define IG_VGRID(...) ig_build_vgrid(_ig_ctx, (__VA_ARGS__))

#ifdef __cplusplus
}
#endif

#endif /* IGNI_COLLECTIONS_H */
