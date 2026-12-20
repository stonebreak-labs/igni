#ifndef IGNITE_UI_LAYER3_H
#define IGNITE_UI_LAYER3_H

#include "iui_containers.h"
#include "iui_controls.h"
#include "iui_tokens.h"
#include "iui_widgets.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Ignite UI Design System — Layer 3 GPUI/Qt/React-Parity Components:
 *   - Checkboxes, Radio Groups & Spring-Animated Switches
 *   - Resizable Split Panes (Horizontal & Vertical, pointer + double-click + keyboard)
 *   - Virtualized List (O(visible) layout for 10,000+ rows at 144Hz)
 *   - Collapsible Virtualized Tree View (file/outline/scene trees with keyboard expand/collapse)
 *   - Context Menus & Cascading Submenus (smart viewport flip/clamp + full keyboard nav)
 *   - Multiline Text Area (UTF-8, line numbers, selection, clipboard, 16-deep Undo/Redo)
 *   - Rich Anchored Popover & Breadcrumbs
 */

/* ==================== Checkbox, Radio Group & Animated Switch ==================== */

typedef struct {
    const char *sublabel;
    const char *tooltip;
    iui_tone_t  tone;
    bool        disabled;
    bool        grow_x;
} iui_check_opts_t;

bool iui_w_checkbox(iui_ctx_t *ctx, Clay_ElementId id, const char *label,
                    bool *checked, const iui_check_opts_t *opts);

bool iui_w_switch(iui_ctx_t *ctx, Clay_ElementId id, const char *label,
                  bool *on, const iui_check_opts_t *opts);

typedef struct {
    const char *group_label;
    bool        horizontal;
    iui_tone_t  tone;
} iui_radio_opts_t;

bool iui_w_radio_group(iui_ctx_t *ctx, Clay_ElementId id,
                       const char *const *labels, uint32_t count,
                       int *selected, const iui_radio_opts_t *opts);

/* ==================== Resizable Split Panes (H & V) ==================== */

typedef struct {
    bool        vertical;      /* false = left|right, true = top/bottom */
    float       min_ratio;     /* Default 0.15f */
    float       max_ratio;     /* Default 0.85f */
    float       default_ratio; /* Double-click reset target; default 0.35f */
    float       avail_span;    /* Total parent width (H) or height (V) in logical px */
    const char *label;         /* Accessible name for splitter separator */
} iui_split_opts_t;

/*
 * Evaluates pointer drag, double-click reset, and keyboard stepping for a split pane,
 * updating *ratio in [min_ratio..max_ratio] and outputting exact pane A/B sizes.
 * Returns true if *ratio changed this frame.
 */
bool iui_split_solve(iui_ctx_t *ctx, Clay_ElementId handle_id, float *ratio,
                     const iui_split_opts_t *opts,
                     float *out_first_px, float *out_second_px, float *out_handle_px);

/* Emits the interactive draggable/focusable splitter bar between Pane A and Pane B */
void iui_w_split_handle(iui_ctx_t *ctx, Clay_ElementId handle_id,
                        bool vertical, float ratio, const char *label);

/* ==================== Virtualized List (O(visible) 144Hz) ==================== */

typedef struct {
    uint32_t first_idx;
    uint32_t last_idx;   /* Exclusive */
    float    top_pad_px;
    float    bot_pad_px;
    float    row_h;
} iui_vlist_slice_t;

/*
 * Computes the visible row range [first_idx, last_idx) and spacer heights for a
 * virtualized scroll container holding total_count items of fixed height row_h.
 * Works with any Clay scroll container ID (inline Clay_GetScrollOffset()).
 */
iui_vlist_slice_t iui_vlist_compute(Clay_ElementId scroll_id, uint32_t total_count,
                                    float row_h, float viewport_h, uint32_t overscan);

void iui_vlist_spacer(Clay_ElementId id, float height_px);

/* ==================== Collapsible Virtualized Tree View ==================== */

typedef struct {
    uint32_t    id;
    int32_t     parent_idx;  /* -1 for root nodes */
    uint8_t     depth;
    bool        expandable;
    bool        expanded;
    const char *glyph;       /* Optional icon glyph */
    const char *label;
    const char *badge;       /* Optional right-aligned tag */
} iui_tree_node_t;

typedef struct {
    float       avail_w;
    float       viewport_h;  /* Scroll container height for virtualization */
    const char *a11y_label;
} iui_tree_opts_t;

/*
 * Renders a virtualized collapsible tree view inside an internal scroll container.
 * Clicking a chevron or pressing Left/Right toggles node->expanded.
 * Clicking a row or pressing Enter/Space updates *selected_idx and returns true.
 */
bool iui_w_tree(iui_ctx_t *ctx, Clay_ElementId id,
                iui_tree_node_t *nodes, uint32_t count,
                int32_t *selected_idx, const iui_tree_opts_t *opts);

/* ==================== Context Menu & Cascading Submenus ==================== */

#define IUI_MENU_MAX_SUB 16u

typedef struct iui_menu_item iui_menu_item_t;

struct iui_menu_item {
    uint32_t               cmd_id;
    const char            *label;
    const char            *shortcut;
    const char            *glyph;
    iui_tone_t             tone;
    bool                   separator;
    bool                   disabled;
    bool                   checked;
    const iui_menu_item_t *submenu;
    uint32_t               submenu_count;
};

/* Handle keyboard navigation (Up/Down/Left/Right/Enter/Esc) while ctx->ui->menu.open */
bool iui_context_menu_handle_key(iui_ui_state_t *ui, const iui_key_event_t *ev,
                                 const iui_menu_item_t *items, uint32_t count,
                                 uint32_t *out_cmd_id);

/*
 * Renders the floating context menu (and active submenu) when ctx->ui->menu.open
 * matches menu_id. Smartly flips/clamps within [win_w, win_h] and dismisses on
 * outside click. Returns the activated cmd_id (or 0 if none).
 */
uint32_t iui_w_context_menu(iui_ctx_t *ctx, uint32_t menu_id,
                            const iui_menu_item_t *items, uint32_t count,
                            float win_w, float win_h);

/* ==================== Multiline Text Area (Undo/Redo + Line Numbers) ==================== */

#define IUI_TEXTAREA_CAP       4096u
#define IUI_TEXTAREA_UNDO_CAP  16u

typedef struct {
    char buf[IUI_TEXTAREA_CAP];
    int  len;
    int  cursor;
    int  sel_anchor;
} iui_ta_snap_t;

typedef struct {
    char          buf[IUI_TEXTAREA_CAP];
    int           len;
    int           cursor;
    int           sel_anchor;
    char          placeholder[128];
    bool          focused;
    bool          changed;
    double        last_edit_ms;

    /* Ring Undo/Redo history (zero heap allocations) */
    iui_ta_snap_t undo_ring[IUI_TEXTAREA_UNDO_CAP];
    int           undo_head;
    int           undo_count;
    int           undo_pos;   /* Current index in [0..undo_count-1] */
} iui_textarea_t;

typedef struct {
    const char *label;
    float       height_px;    /* 0 = default 10 rem */
    bool        line_numbers;
    bool        readonly;
} iui_textarea_opts_t;

void iui_textarea_init(iui_textarea_t *ta, const char *placeholder);
void iui_textarea_set_text(iui_textarea_t *ta, const char *utf8);
bool iui_textarea_undo(iui_textarea_t *ta);
bool iui_textarea_redo(iui_textarea_t *ta);
bool iui_textarea_handle_key(iui_textarea_t *ta, const iui_key_event_t *ev,
                             const iui_clipboard_ops_t *clip_or_null, double now_ms);
void iui_w_textarea(iui_ctx_t *ctx, Clay_ElementId id, iui_textarea_t *ta,
                    const iui_textarea_opts_t *opts);

/* ==================== Breadcrumbs & Rich Popover ==================== */

/* Returns clicked breadcrumb index (0..count-1) or -1 if none clicked */
int iui_w_breadcrumbs(iui_ctx_t *ctx, Clay_ElementId id,
                      const char *const *segments, uint32_t count);

bool iui_popover_begin(iui_ctx_t *ctx, Clay_ElementId id, bool open,
                       float anchor_x, float anchor_y, float width_px,
                       float win_w, float win_h, bool *out_dismissed);
void iui_popover_end(iui_ctx_t *ctx);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_LAYER3_H */
