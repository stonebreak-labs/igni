#ifndef IGNITE_UI_COMPONENTS_H
#define IGNITE_UI_COMPONENTS_H

#include "iui_types.h"
#include "iui_scene.h"
#include "iui_signal.h"
#include "iui_event.h"
#include "iui_builder.h"
#include "iui_doc.h"
#include "iui_shader.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Complete Retained Layers 1-3 Component Library ====================
 * 100% pure ISO C11, Solid-style mount-once + fine-grained signals, WCAG 2.2 AA+ compliant.
 */

/* -------------------- Controls -------------------- */

typedef struct {
    iui_icon_t        icon;
    const char       *a11y_label; /* REQUIRED for WCAG 2.2 AA+ */
    const char       *tooltip;
    iui_btn_variant_t variant;
    bool              disabled;
    iui_ev_fn         on_click;
    void             *ud;
    iui_bp_rule_t     show_from_bp;
    iui_bp_rule_t     show_until_bp;
} iui_icon_btn_t;

typedef struct {
    const char   *text;
    iui_sig_t     text_sig;  /* optional reactive str signal */
    iui_sig_t     label_sig; /* optional reactive str signal (ergonomic alias for text_sig) */
    iui_tone_t    tone;
    iui_sig_t     tone_sig;  /* optional reactive i32 (iui_tone_t) signal -> paint-only (0 layout!) */
    iui_bp_rule_t show_from_bp;
    iui_bp_rule_t show_until_bp;
} iui_badge_t;

typedef struct {
    const char *const *labels;
    uint32_t           count;
    iui_sig_t          active_sig; /* optional i32 reactive signal */
    void             (*on_select)(iui_ctx_t *ctx, int32_t index, void *ud);
    void              *ud;
} iui_chip_flow_t;

typedef struct {
    const char *label;
    const char *sublabel;
    iui_sig_t   checked; /* bool reactive signal */
    bool        disabled;
    void      (*on_change)(iui_ctx_t *ctx, bool checked, void *ud);
    void       *ud;
} iui_checkbox_t;

typedef struct {
    const char *label;
    const char *sublabel;
    iui_sig_t   checked; /* bool reactive signal */
    bool        disabled;
    void      (*on_change)(iui_ctx_t *ctx, bool checked, void *ud);
    void       *ud;
} iui_switch_t;

typedef struct {
    const char *const *options;
    uint32_t           count;
    iui_sig_t          selected; /* i32 reactive signal */
    bool               horizontal;
    const char        *a11y_label;
    void             (*on_change)(iui_ctx_t *ctx, int32_t index, void *ud);
    void              *ud;
} iui_radio_group_t;

typedef struct {
    const char *label;
    iui_sig_t   value;   /* f32 reactive signal in [min..max] */
    float       min_val;
    float       max_val;
    float       step;
    iui_len_t   h;       /* default 9rem */
} iui_slider_v_t;

typedef struct {
    const char *const *labels;
    uint32_t           count;
    iui_sig_t          active; /* i32 reactive signal */
    const char        *a11y_label;
    void             (*on_change)(iui_ctx_t *ctx, int32_t index, void *ud);
    void              *ud;
} iui_tabs_t;

typedef struct {
    const char *const *labels;
    uint32_t           count;
    iui_sig_t          active; /* i32 reactive signal */
    const char        *a11y_label;
    void             (*on_change)(iui_ctx_t *ctx, int32_t index, void *ud);
    void              *ud;
} iui_segmented_t;

typedef struct {
    const char        *label;
    const char *const *options;
    uint32_t           count;
    iui_sig_t          selected; /* i32 reactive signal */
    iui_len_t          w;
    void             (*on_change)(iui_ctx_t *ctx, int32_t index, void *ud);
    void              *ud;
} iui_select_t;

typedef struct {
    const char *label;
    iui_sig_t   value; /* f32 reactive signal in [0..1] */
    iui_tone_t  tone;
    iui_len_t   w;
} iui_progress_t;

typedef struct {
    const char *label;
    iui_sig_t   value;    /* f32 reactive signal in [0..1] */
    float       size_rem; /* default 3.5rem */
    float       stroke_px;/* default 4.0px */
    iui_tone_t  tone;
} iui_progress_ring_t;

typedef struct {
    const char *title;
    const char *badge;
    iui_sig_t   open; /* bool reactive signal (optional; auto-created if NULL) */
} iui_accordion_t;

typedef struct {
    const char *const *items;
    uint32_t           count;
    void             (*on_click)(iui_ctx_t *ctx, uint32_t index, void *ud);
    void              *ud;
} iui_breadcrumbs_t;

typedef struct {
    const char *label;
    iui_icon_t  icon;
    const char *shortcut;    /* optional right-aligned hint in dropdown menu */
    iui_ev_fn   on_select;
    void       *ud;
} iui_nav_item_t;

typedef struct {
    const iui_nav_item_t *items;
    uint32_t              item_count;
    iui_sig_t             active_sig;       /* i32 active item index (or IUI_SIG_NULL) */
    iui_bp_t              collapse_below;   /* collapse to hamburger when cur_bp < collapse_below (default IUI_BP_XL) */
    float                 collapse_rem;     /* optional exact rem threshold (overrides collapse_below when > 0) */
    const char           *menu_label;       /* accessible name, default "Navigation menu" */
    bool                  show_active_pill; /* show active route label beside hamburger icon when space allows */
} iui_nav_menu_spec_t;

iui_node_t iui_build_icon_button(iui_ctx_t *ctx, const iui_icon_btn_t *spec);
iui_node_t iui_build_badge(iui_ctx_t *ctx, const iui_badge_t *spec);
iui_node_t iui_build_chip_flow(iui_ctx_t *ctx, const iui_chip_flow_t *spec);
iui_node_t iui_build_checkbox(iui_ctx_t *ctx, const iui_checkbox_t *spec);
iui_node_t iui_build_switch(iui_ctx_t *ctx, const iui_switch_t *spec);
iui_node_t iui_build_radio_group(iui_ctx_t *ctx, const iui_radio_group_t *spec);
iui_node_t iui_build_slider_v(iui_ctx_t *ctx, const iui_slider_v_t *spec);
iui_node_t iui_build_tabs(iui_ctx_t *ctx, const iui_tabs_t *spec);
iui_node_t iui_build_segmented(iui_ctx_t *ctx, const iui_segmented_t *spec);
iui_node_t iui_build_select(iui_ctx_t *ctx, const iui_select_t *spec);
iui_node_t iui_build_progress_bar(iui_ctx_t *ctx, const iui_progress_t *spec);
iui_node_t iui_build_progress_ring(iui_ctx_t *ctx, const iui_progress_ring_t *spec);
iui_node_t iui_build_accordion(iui_ctx_t *ctx, const iui_accordion_t *spec);
iui_node_t iui_build_breadcrumbs(iui_ctx_t *ctx, const iui_breadcrumbs_t *spec);
iui_node_t iui_build_nav_menu(iui_ctx_t *ctx, const iui_nav_menu_spec_t *spec);
iui_node_t iui_w_nav_menu(iui_ctx_t *ctx, iui_node_t parent, const iui_nav_menu_spec_t *spec);
typedef struct {
    const char *code;
    iui_lang_t  lang;
    const char *lang_name;       /* optional registered language name (e.g. "json", "c11") */
    const char *title;           /* optional header title (defaults to language name) */
    const char *a11y_label;
    bool        copy_button;     /* show Copy button in header */
    bool        show_copy_toast; /* push confirmation toast via iui_win_toasts() on copy */
} iui_code_block_t;

iui_node_t iui_build_code_block(iui_ctx_t *ctx, const char *code, iui_lang_t lang, const char *a11y_label);
iui_node_t iui_build_code_block_spec(iui_ctx_t *ctx, const iui_code_block_t *spec);

typedef struct {
    const char *cmd;             /* shell command text (syntax-highlighted as "sh" & copied on click) */
    const char *desc;            /* optional concise description tucked below the terminal bar */
    const char *prompt;          /* optional prompt prefix (default "$") */
    const char *a11y_label;      /* optional accessible label for copy button */
    bool        show_copy_toast; /* optional toast confirmation via iui_win_toasts() */
} iui_shell_cmd_t;

iui_node_t iui_build_shell_cmd(iui_ctx_t *ctx, const iui_shell_cmd_t *spec);

/* Inline Prose with Backtick Code Chips & Optional Clickable API Links (Zero DSL!) */
typedef uint32_t (*iui_prose_link_resolve_fn)(const char *sym, uint32_t len, void *ud);

typedef struct {
    const char               *text;           /* plain UTF-8 text; `code` tokens become rounded pills */
    iui_type_role_t           role;           /* default IUI_TYPE_BODY (0) */
    iui_color_tok_t           fg_tok;         /* default IUI_TOK_FG_SECONDARY when IUI_TOK_NONE */
    bool                      wrap;           /* prose wraps by default; set no_wrap=true to disable */
    bool                      no_wrap;        /* true = single-line (default false => wraps) */
    bool                      selectable;     /* prose is selectable by default; set non_selectable=true to disable */
    bool                      non_selectable; /* true = disable drag selection */
    iui_text_align_t          align;
    iui_prose_link_resolve_fn resolve_link;   /* optional: returns non-zero link_id for clickable API chip */
    iui_span_click_fn         on_link_click;  /* optional: invoked when a clickable chip is clicked */
    void                     *ud;
    const char               *a11y_label;
} iui_prose_t;

iui_node_t iui_build_prose(iui_ctx_t *ctx, const iui_prose_t *spec);

/* Multi-Line Soft-Wrapping TextArea (backed by UTF-8 gap-buffer iui_doc_t) */
typedef struct {
    iui_doc_t          doc;             /* optional; auto-created & scope-owned if IUI_DOC_NULL */
    iui_sig_t          value_sig;       /* optional bidirectional str signal */
    const char        *placeholder;
    const char        *a11y_label;
    iui_len_t          w;               /* default 100% */
    uint32_t           min_rows;        /* default 3 (line-height rows) */
    uint32_t           max_rows;        /* default 6 (grows smoothly min_rows..max_rows then scrolls) */
    bool               monospace;       /* false = proportional body font, true = monospace code font */
    bool               disabled;
    bool               read_only;
    bool               submit_on_enter; /* true: Enter submits & Shift+Enter inserts newline;
                                           false: Enter inserts newline & Ctrl+Enter submits */
    iui_text_change_fn on_change;
    iui_text_change_fn on_submit;
    void              *ud;
} iui_textarea_t;

iui_node_t iui_build_textarea(iui_ctx_t *ctx, const iui_textarea_t *spec);

/* -------------------- Data & Layout -------------------- */

typedef struct {
    bool        vertical;      /* false = H split (left/right), true = V split (top/bottom) */
    iui_sig_t   ratio;         /* f32 reactive signal in [min_ratio..max_ratio] */
    float       default_ratio; /* double-click reset target, default 0.5f */
    float       min_ratio;     /* default 0.15f */
    float       max_ratio;     /* default 0.85f */
    iui_len_t   w;
    iui_len_t   h;
    bool        fill;
    const char *a11y_label;
} iui_split_pane_t;

typedef struct {
    iui_node_t container;
    iui_node_t pane_a;
    iui_node_t handle;
    iui_node_t pane_b;
} iui_split_nodes_t;

iui_split_nodes_t iui_build_split_pane(iui_ctx_t *ctx, const iui_split_pane_t *spec);

typedef struct {
    const char *key;
    const char *value;
    iui_sig_t   value_sig; /* optional reactive str signal */
    iui_tone_t  tone;
    bool        selectable;
} iui_kv_row_t;

iui_node_t iui_build_kv_row(iui_ctx_t *ctx, const iui_kv_row_t *spec);

typedef struct {
    const char *title;
    float       weight; /* flex grow weight, default 1.0f */
    bool        sortable;
} iui_table_col_t;

typedef struct {
    const iui_table_col_t *cols;
    uint32_t               col_count;
    const char *const     *cells;        /* row-major [row * col_count + col] */
    uint32_t               row_count;
    iui_sig_t              selected_row; /* optional i32 signal (-1 = none) */
    iui_sig_t              sort_col;     /* optional i32 signal (-1 = none) */
    iui_sig_t              sort_asc;     /* optional bool signal */
    const char            *a11y_label;
    void                 (*on_select)(iui_ctx_t *ctx, int32_t orig_row, void *ud);
    void                  *ud;
} iui_table_t;

iui_node_t iui_build_table(iui_ctx_t *ctx, const iui_table_t *spec);

typedef struct {
    const float *samples;
    uint32_t     count;
    iui_sig_t    version_sig; /* optional i32 signal to trigger redraw on in-place sample updates */
    iui_tone_t   tone;
    bool         area_fill;
    bool         fixed_range; /* when true, clamp/scale samples against [range_min, range_max] */
    float        range_min;
    float        range_max;
    iui_len_t    w;
    iui_len_t    h;
    const char  *a11y_label;
} iui_sparkline_t;

iui_node_t iui_build_sparkline(iui_ctx_t *ctx, const iui_sparkline_t *spec);

/* Custom GPU Shader Canvas (Vulkan SPIR-V, WebGPU WGSL, WebGL2 GLSL ES 3.00) */
typedef struct {
    iui_shader_t   shader;
    iui_len_t      w;
    iui_len_t      h;
    iui_len_t      min_w;
    iui_len_t      min_h;
    float          grow;
    float          radius;              /* corner radius in px (0 = sharp) */
    float          radius_rem;          /* optional corner radius in rem */
    float          opacity;             /* 0..1 (<= 0 defaults to 1.0f) */
    iui_pos_mode_t position;            /* IUI_POS_RELATIVE (default) or IUI_POS_ABSOLUTE */
    iui_len_t      inset_top;
    iui_len_t      inset_right;
    iui_len_t      inset_bottom;
    iui_len_t      inset_left;
    int16_t        z_index;
    iui_sig_t      animate_sig;         /* optional bool signal gating on_frame */
    iui_frame_cb_t on_frame;            /* optional display-rate callback */
    void          *on_frame_ud;
    const float   *initial_params;
    uint32_t       initial_param_count;
    const char    *a11y_label;
    bool           decorative;          /* true = hidden from a11y + IUI_PE_NONE unless on_click */
    iui_ev_fn      on_click;
    void          *on_click_ud;
    iui_cursor_t   cursor;
} iui_shader_canvas_spec_t;

iui_node_t iui_build_shader_canvas(iui_ctx_t *ctx, iui_node_t parent,
                                   const iui_shader_canvas_spec_t *spec);

/* 100k-row Virtualized List wrapper with wheel & keyboard navigation */
typedef struct {
    iui_sig_t             total_count;
    iui_sig_t             selected_index; /* optional i32 signal */
    float                 row_height_rem; /* default 2.25rem */
    uint32_t              overscan;       /* default 3 */
    iui_len_t             w;
    iui_len_t             h;
    bool                  fill;
    const char           *a11y_label;
    iui_virt_key_fn       key_fn;
    iui_virt_mount_row_fn mount_row;
    void                 *ud;
} iui_vlist_t;

typedef struct {
    iui_node_t          scroll_box;
    iui_virtual_list_t *vl;
} iui_vlist_nodes_t;

iui_vlist_nodes_t iui_build_vlist(iui_ctx_t *ctx, const iui_vlist_t *spec);

/* Collapsible Virtualized Tree View */
typedef struct {
    uint32_t    id;
    uint32_t    parent_id;    /* 0 = root level */
    const char *label;
    const char *badge;
    iui_icon_t  icon;
    bool        has_children;
    bool        expanded;
} iui_tree_item_t;

typedef struct {
    iui_tree_item_t *items;        /* mutable array: expanded flags updated live */
    uint32_t         count;
    iui_sig_t        selected_id;  /* optional i32 signal storing item.id */
    float            row_height_rem;
    iui_len_t        w;
    iui_len_t        h;
    bool             fill;
    const char      *a11y_label;
    void           (*on_activate)(iui_ctx_t *ctx, uint32_t item_id, void *ud);
    void           (*on_toggle)(iui_ctx_t *ctx, uint32_t item_id, bool expanded, void *ud);
    void            *ud;
} iui_tree_t;

typedef struct iui_tree_rt iui_tree_rt_t;

iui_node_t iui_build_tree(iui_ctx_t *ctx, const iui_tree_t *spec);

/* Drag-and-Drop Reorderable List with Floating Ghost */
typedef struct {
    const char **items;      /* mutable array reordered in-place on drop */
    uint32_t     count;
    iui_len_t    w;
    const char  *a11y_label;
    void       (*on_reorder)(iui_ctx_t *ctx, uint32_t from_idx, uint32_t to_idx, void *ud);
    void        *ud;
} iui_dnd_list_t;

iui_node_t iui_build_dnd_list(iui_ctx_t *ctx, const iui_dnd_list_t *spec);

/* -------------------- Overlays & Universal Navigation -------------------- */

typedef struct {
    const char *title;
    iui_sig_t   open;        /* bool reactive signal */
    iui_len_t   max_w;       /* default 28rem */
    bool        dismiss_scrim; /* default true */
} iui_modal_t;

/* Returns modal body container node (use inside IUI_MODAL(...) { ... }) */
iui_node_t iui_build_modal(iui_ctx_t *ctx, const iui_modal_t *spec);

typedef struct {
    const char *title;
    iui_sig_t   open;      /* bool reactive signal */
    bool        from_left; /* false = right side drawer (default), true = left */
    iui_len_t   width;     /* default 20rem */
} iui_drawer_t;

iui_node_t iui_build_drawer(iui_ctx_t *ctx, const iui_drawer_t *spec);

typedef struct {
    iui_node_t  anchor;
    iui_side_t  side;     /* default IUI_SIDE_BOTTOM */
    iui_sig_t   open;     /* bool reactive signal */
    iui_len_t   max_w;    /* default 20rem */
    const char *a11y_label;
} iui_popover_t;

iui_node_t iui_build_popover(iui_ctx_t *ctx, const iui_popover_t *spec);

/* Cascading Context Menu & Submenus */
typedef struct iui_menu_item iui_menu_item_t;
struct iui_menu_item {
    const char            *label;
    const char            *shortcut;
    iui_icon_t             icon;
    bool                   separator;
    bool                   disabled;
    void                 (*on_select)(iui_ctx_t *ctx, void *ud);
    void                  *ud;
    const iui_menu_item_t *children;
    uint32_t               child_count;
};

typedef struct iui_context_menu iui_context_menu_t;

iui_context_menu_t *iui_context_menu_create(iui_ctx_t *ctx, iui_win_t win);
void                iui_context_menu_open(iui_context_menu_t *menu, float x, float y,
                                          const iui_menu_item_t *items, uint32_t count);
void                iui_context_menu_open_at_node(iui_context_menu_t *menu, iui_node_t anchor,
                                                  const iui_menu_item_t *items, uint32_t count);
void                iui_context_menu_close(iui_context_menu_t *menu);
bool                iui_context_menu_is_open(const iui_context_menu_t *menu);

/* Viewport-Clamped Tooltip Manager */
typedef struct iui_tooltip_mgr iui_tooltip_mgr_t;

iui_tooltip_mgr_t *iui_tooltip_mgr_create(iui_ctx_t *ctx, iui_win_t win);
void               iui_tooltip_mgr_set_delay_ms(iui_tooltip_mgr_t *mgr, uint64_t delay_ms);
void               iui_tooltip_attach(iui_tooltip_mgr_t *mgr, iui_node_t target, const char *text);
bool               iui_tooltip_is_visible(const iui_tooltip_mgr_t *mgr);
const char        *iui_tooltip_active_text(const iui_tooltip_mgr_t *mgr);
iui_rect_t         iui_tooltip_active_rect(const iui_tooltip_mgr_t *mgr);
iui_node_t         iui_tooltip_active_target(const iui_tooltip_mgr_t *mgr);

/* Toast Notification Manager */
typedef struct iui_toast_mgr iui_toast_mgr_t;

iui_toast_mgr_t *iui_toast_mgr_create(iui_ctx_t *ctx, iui_win_t win);
void             iui_toast_push(iui_toast_mgr_t *mgr, const char *message, iui_tone_t tone, uint64_t duration_ms);
uint32_t         iui_toast_active_count(const iui_toast_mgr_t *mgr);

/* Fuzzy Command Palette (Ctrl+K / ':') */
typedef struct iui_palette iui_palette_t;
typedef void (*iui_palette_cmd_fn)(iui_ctx_t *ctx, uint32_t cmd_id, void *ud);

iui_palette_t *iui_palette_create(iui_ctx_t *ctx, iui_win_t win);
void           iui_palette_add_cmd(iui_palette_t *pal, uint32_t id, const char *category,
                                   const char *label, const char *shortcut,
                                   iui_palette_cmd_fn fn, void *ud);
void           iui_palette_clear_cmds(iui_palette_t *pal);
void           iui_palette_open(iui_palette_t *pal);
void           iui_palette_close(iui_palette_t *pal);
bool           iui_palette_is_open(const iui_palette_t *pal);
uint32_t       iui_palette_match_count(const iui_palette_t *pal);
void           iui_palette_set_query(iui_palette_t *pal, const char *query);

/* Vimium Hint Overlay (f / Ctrl+J) */
typedef struct iui_hints iui_hints_t;

iui_hints_t *iui_hints_create(iui_ctx_t *ctx, iui_win_t win);
void         iui_hints_open(iui_hints_t *h);
void         iui_hints_close(iui_hints_t *h);
void         iui_hints_toggle(iui_hints_t *h);
bool         iui_hints_is_open(const iui_hints_t *h);
uint32_t     iui_hints_count(const iui_hints_t *h);
const char  *iui_hints_key_for_index(const iui_hints_t *h, uint32_t idx);

/* Built-In Interactive Element Inspector (Ctrl+Shift+I) */
typedef struct iui_inspector iui_inspector_t;

iui_inspector_t *iui_inspector_create(iui_ctx_t *ctx, iui_win_t win);
void             iui_inspector_set_enabled(iui_inspector_t *insp, bool enabled);
void             iui_inspector_toggle(iui_inspector_t *insp);
bool             iui_inspector_is_enabled(const iui_inspector_t *insp);
iui_sig_t        iui_inspector_enabled_signal(const iui_inspector_t *insp);
void             iui_inspector_set_ignore_root(iui_inspector_t *insp, iui_node_t ignore_root);
void             iui_inspector_pin(iui_inspector_t *insp, iui_node_t node);
iui_node_t       iui_inspector_pinned(const iui_inspector_t *insp);
iui_node_t       iui_inspector_hovered(const iui_inspector_t *insp);
bool             iui_inspector_dump_json(const iui_ctx_t *ctx, const iui_inspector_t *insp, iui_str_buf_t *out);
iui_inspector_t *iui_ctx_inspector(const iui_ctx_t *ctx);

/* Lazy Per-Window Built-In Services (auto-created on first call, auto-disposed with window) */
iui_toast_mgr_t    *iui_win_toasts(iui_ctx_t *ctx, iui_win_t win);
iui_tooltip_mgr_t  *iui_win_tooltips(iui_ctx_t *ctx, iui_win_t win);
iui_tooltip_mgr_t  *iui_win_tooltips_peek(const iui_ctx_t *ctx, iui_win_t win);
iui_palette_t      *iui_win_palette(iui_ctx_t *ctx, iui_win_t win);
iui_context_menu_t *iui_win_menu(iui_ctx_t *ctx, iui_win_t win);
iui_hints_t        *iui_win_hints(iui_ctx_t *ctx, iui_win_t win);
iui_inspector_t    *iui_win_inspector(iui_ctx_t *ctx, iui_win_t win);

/* -------------------- Ergonomic Declarative Macros -------------------- */

#define IUI_ICON_BUTTON(...)   iui_build_icon_button(_iui_ctx, (__VA_ARGS__))
#define IUI_BADGE(...)         iui_build_badge(_iui_ctx, (__VA_ARGS__))
#define IUI_CHIP_FLOW(...)     iui_build_chip_flow(_iui_ctx, (__VA_ARGS__))
#define IUI_CHECKBOX(...)      iui_build_checkbox(_iui_ctx, (__VA_ARGS__))
#define IUI_TOGGLE_SWITCH(...) iui_build_switch(_iui_ctx, (__VA_ARGS__))
#define IUI_RADIO_GROUP(...)   iui_build_radio_group(_iui_ctx, (__VA_ARGS__))
#define IUI_SLIDER_V(...)      iui_build_slider_v(_iui_ctx, (__VA_ARGS__))
#define IUI_TABS(...)          iui_build_tabs(_iui_ctx, (__VA_ARGS__))
#define IUI_SEGMENTED(...)     iui_build_segmented(_iui_ctx, (__VA_ARGS__))
#define IUI_SELECT(...)        iui_build_select(_iui_ctx, (__VA_ARGS__))
#define IUI_PROGRESS_BAR(...)  iui_build_progress_bar(_iui_ctx, (__VA_ARGS__))
#define IUI_PROGRESS_RING(...) iui_build_progress_ring(_iui_ctx, (__VA_ARGS__))
#define IUI_BREADCRUMBS(...)   iui_build_breadcrumbs(_iui_ctx, (__VA_ARGS__))
#define IUI_NAV_MENU(...)      iui_build_nav_menu(_iui_ctx, (__VA_ARGS__))
#define IUI_CODE_BLOCK(...)    iui_build_code_block_spec(_iui_ctx, (__VA_ARGS__))
#define IUI_SHELL_CMD(...)     iui_build_shell_cmd(_iui_ctx, (__VA_ARGS__))
#define IUI_PROSE(...)         iui_build_prose(_iui_ctx, (__VA_ARGS__))
#define IUI_TEXTAREA(...)      iui_build_textarea(_iui_ctx, (__VA_ARGS__))
#define IUI_SPLIT_PANE(...)    iui_build_split_pane(_iui_ctx, (__VA_ARGS__))
#define IUI_KV_ROW(...)        iui_build_kv_row(_iui_ctx, (__VA_ARGS__))
#define IUI_TABLE(...)         iui_build_table(_iui_ctx, (__VA_ARGS__))
#define IUI_SPARKLINE(...)     iui_build_sparkline(_iui_ctx, (__VA_ARGS__))
#define IUI_SHADER_CANVAS(...)                 iui_build_shader_canvas(_iui_ctx, iui_builder_parent(_iui_ctx), (__VA_ARGS__))
#define IUI_SHADER_CANVAS_IN(ctx, parent, ...) iui_build_shader_canvas((ctx), (parent), (__VA_ARGS__))
#define IUI_VLIST(...)         iui_build_vlist(_iui_ctx, (__VA_ARGS__))
#define IUI_TREE(...)          iui_build_tree(_iui_ctx, (__VA_ARGS__))
#define IUI_DND_LIST(...)      iui_build_dnd_list(_iui_ctx, (__VA_ARGS__))

#define IUI_ACCORDION(...)     IUI_CONTAINER_SCOPE_(iui_build_accordion, __VA_ARGS__)
#define IUI_MODAL(...)         IUI_CONTAINER_SCOPE_(iui_build_modal, __VA_ARGS__)
#define IUI_DRAWER(...)        IUI_CONTAINER_SCOPE_(iui_build_drawer, __VA_ARGS__)
#define IUI_POPOVER(...)       IUI_CONTAINER_SCOPE_(iui_build_popover, __VA_ARGS__)

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_COMPONENTS_H */
