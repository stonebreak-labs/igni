#ifndef IGNI_COMPONENTS_H
#define IGNI_COMPONENTS_H

#include "ig_types.h"
#include "ig_scene.h"
#include "ig_signal.h"
#include "ig_event.h"
#include "ig_builder.h"
#include "ig_doc.h"
#include "ig_shader.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Complete Retained Layers 1-3 Component Library ====================
 * 100% pure ISO C11, Solid-style mount-once + fine-grained signals, WCAG 2.2 AA+ compliant.
 */

/* -------------------- Controls -------------------- */

struct ig_action;

typedef struct {
    const char       *a11y_label; /* REQUIRED for WCAG 2.2 AA+ */
    const char       *tooltip;
    ig_ev_fn          on_click;
    void             *ud;
    ig_vec_paint_fn   on_paint_vec; /* optional custom 24x24 vector icon painter */
    void             *vec_ud;       /* userdata for on_paint_vec (falls back to .ud if NULL) */
    struct ig_action *action;       /* optional scope-owned async mutation action */
    const void       *action_arg;   /* optional argument passed to ig_action_trigger */
    ig_sig_t          icon_sig;     /* optional reactive i32 (ig_icon_t) signal -> paint-only (0 layout!) */
    ig_sig_t          tone_sig;     /* optional reactive i32 (ig_tone_t) signal -> paint-only (0 layout!) */
    ig_sig_t          disabled_sig; /* optional reactive bool signal -> paint-only (0 layout!) */
    ig_sig_t          active_sig;   /* optional reactive bool signal -> active highlight (0 layout!) */
    float             size_rem;     /* 0 = default; >0 sets square box ig_rem(size_rem) (WCAG >= 24px enforced) */
    float             icon_rem;     /* 0 = optical default (~52% of button size or 1.125rem) */
    ig_icon_t         icon;
    ig_btn_variant_t  variant;
    ig_tone_t         tone;
    ig_btn_shape_t    shape;        /* IG_BTN_RECT (0) or IG_BTN_CIRCLE (1, ig_radius_pill()) */
    ig_bp_rule_t      show_from_bp;
    ig_bp_rule_t      show_until_bp;
    bool              disabled;
    bool              show_on_parent_hover; /* reveal on ancestor hover or focus-within (0 layout shift!) */
    bool              flat;                 /* zero-elevation surface: removes shadow, top rim & sheen; uses hairline border on TINTED/active */
    bool              stop_click_propagation; /* stop click/pointer-down from bubbling to enclosing interactive rows */
} ig_icon_btn_t;

typedef struct {
    const char   *text;
    ig_sig_t      text_sig;  /* optional reactive str signal */
    ig_sig_t      label_sig; /* optional reactive str signal (ergonomic alias for text_sig) */
    ig_sig_t      tone_sig;  /* optional reactive i32 (ig_tone_t) signal -> paint-only (0 layout!) */
    ig_tone_t     tone;
    ig_bp_rule_t  show_from_bp;
    ig_bp_rule_t  show_until_bp;
    bool          flat;      /* zero-elevation surface: removes top rim and uses a crisp 1px tone-colored hairline border */
} ig_badge_t;

typedef struct {
    const char *const *labels;
    uint32_t           count;
    ig_sig_t          active_sig; /* optional i32 reactive signal */
    void             (*on_select)(ig_ctx_t *ctx, int32_t index, void *ud);
    void              *ud;
} ig_chip_flow_t;

typedef struct {
    const char *label;
    const char *sublabel;
    ig_sig_t   checked; /* bool reactive signal */
    bool        disabled;
    void      (*on_change)(ig_ctx_t *ctx, bool checked, void *ud);
    void       *ud;
} ig_checkbox_t;

typedef struct {
    const char *label;
    const char *sublabel;
    ig_sig_t   checked; /* bool reactive signal */
    bool        disabled;
    void      (*on_change)(ig_ctx_t *ctx, bool checked, void *ud);
    void       *ud;
} ig_switch_t;

typedef struct {
    const char *const *options;
    uint32_t           count;
    ig_sig_t          selected; /* i32 reactive signal */
    bool               horizontal;
    const char        *a11y_label;
    void             (*on_change)(ig_ctx_t *ctx, int32_t index, void *ud);
    void              *ud;
} ig_radio_group_t;

/* Vertical slider shares the full ig_slider_t spec (100% backward-compatible) */
typedef ig_slider_t ig_slider_v_t;

typedef struct {
    const char *const *labels;
    uint32_t           count;
    ig_sig_t          active; /* i32 reactive signal */
    const char        *a11y_label;
    void             (*on_change)(ig_ctx_t *ctx, int32_t index, void *ud);
    void              *ud;
} ig_tabs_t;

typedef struct {
    const char *const *labels;
    uint32_t           count;
    ig_sig_t          active; /* i32 reactive signal */
    const char        *a11y_label;
    void             (*on_change)(ig_ctx_t *ctx, int32_t index, void *ud);
    void              *ud;
} ig_segmented_t;

typedef struct {
    const char        *label;
    const char *const *options;
    uint32_t           count;
    ig_sig_t          selected; /* i32 reactive signal */
    ig_len_t          w;
    void             (*on_change)(ig_ctx_t *ctx, int32_t index, void *ud);
    void              *ud;
} ig_select_t;

typedef struct {
    const char *label;
    ig_sig_t   value; /* f32 reactive signal in [0..1] */
    ig_tone_t  tone;
    ig_len_t   w;
} ig_progress_t;

typedef struct {
    const char *label;
    ig_sig_t   value;    /* f32 reactive signal in [0..1] */
    float       size_rem; /* default 3.5rem */
    float       stroke_px;/* default 4.0px */
    ig_tone_t  tone;
} ig_progress_ring_t;

typedef struct {
    const char *title;
    const char *badge;
    ig_sig_t   open; /* bool reactive signal (optional; auto-created if NULL) */
} ig_accordion_t;

typedef struct {
    const char *const *items;
    uint32_t           count;
    void             (*on_click)(ig_ctx_t *ctx, uint32_t index, void *ud);
    void              *ud;
} ig_breadcrumbs_t;

typedef struct {
    const char *label;
    ig_icon_t  icon;
    const char *shortcut;      /* optional right-aligned hint in dropdown menu */
    ig_ev_fn   on_select;      /* optional; if NULL and prefetch_path set, calls ig_router_go() */
    void       *ud;
    const char *prefetch_path; /* optional route path to prefetch on hover/focus (lazy WASM chunk) */
} ig_nav_item_t;

typedef struct {
    const ig_nav_item_t *items;
    uint32_t              item_count;
    ig_sig_t             active_sig;       /* i32 active item index (or IG_SIG_NULL) */
    ig_bp_t              collapse_below;   /* collapse to hamburger when cur_bp < collapse_below (default IG_BP_XL) */
    float                 collapse_rem;     /* optional exact rem threshold (overrides collapse_below when > 0) */
    const char           *menu_label;       /* accessible name, default "Navigation menu" */
    bool                  show_active_pill; /* show active route label beside hamburger icon when space allows */
} ig_nav_menu_spec_t;

ig_node_t ig_build_icon_button(ig_ctx_t *ctx, const ig_icon_btn_t *spec);
ig_node_t ig_build_icon_button_plain_(ig_ctx_t *ctx, const ig_icon_btn_t *spec);
ig_node_t ig_build_icon_button_fast_(ig_ctx_t *ctx, const char *a11y_label, const char *tooltip,
                                     ig_ev_fn on_click, void *ud, uint32_t packed);
void      ig_build_attach_icon_btn_vec_(ig_ctx_t *ctx, ig_node_t btn, const ig_icon_btn_t *spec);

#if defined(__GNUC__) || defined(__clang__)
static inline __attribute__((always_inline)) ig_node_t ig_build_icon_button_dispatch_(ig_ctx_t *ctx, const ig_icon_btn_t *spec)
#else
static inline ig_node_t ig_build_icon_button_dispatch_(ig_ctx_t *ctx, const ig_icon_btn_t *spec)
#endif
{
    bool is_rich = spec && (!ig_sig_is_null(spec->icon_sig) || spec->on_paint_vec != NULL ||
                            spec->show_on_parent_hover);
#if (defined(__GNUC__) || defined(__clang__)) && defined(__OPTIMIZE__)
    if (!spec) return ig_build_icon_button_fast_(ctx, NULL, NULL, NULL, NULL, 0u);
    if (!is_rich && spec->vec_ud == NULL && spec->action == NULL && spec->action_arg == NULL &&
        ig_sig_is_null(spec->tone_sig) && ig_sig_is_null(spec->disabled_sig) &&
        ig_sig_is_null(spec->active_sig) && spec->size_rem == 0.0f && spec->icon_rem == 0.0f &&
        (spec->show_from_bp | spec->show_until_bp) == 0u && !spec->disabled && !spec->flat) {
        uint32_t pk = (uint32_t)(uint16_t)spec->icon |
                      ((uint32_t)(uint8_t)spec->variant << 16) |
                      ((uint32_t)(uint8_t)(spec->tone & 0xFu) << 24) |
                      ((uint32_t)(uint8_t)(spec->shape & 0xFu) << 28);
        return ig_build_icon_button_fast_(ctx, spec->a11y_label, spec->tooltip, spec->on_click, spec->ud, pk);
    }
#endif
    return is_rich ? (ig_build_icon_button)(ctx, spec) : ig_build_icon_button_plain_(ctx, spec);
}
#define ig_build_icon_button(ctx, ...) ig_build_icon_button_dispatch_((ctx), __VA_ARGS__)
ig_node_t ig_build_badge(ig_ctx_t *ctx, const ig_badge_t *spec);
ig_node_t ig_build_badge_fast_(ig_ctx_t *ctx, const char *text, uint32_t tone);
#if (defined(__GNUC__) || defined(__clang__)) && defined(__OPTIMIZE__)
static inline __attribute__((always_inline)) ig_node_t ig_build_badge_dispatch_(ig_ctx_t *ctx, const ig_badge_t *spec) {
    if (!spec) return ig_build_badge_fast_(ctx, NULL, 0u);
    if (ig_sig_is_null(spec->text_sig) && ig_sig_is_null(spec->label_sig) &&
        ig_sig_is_null(spec->tone_sig) && (spec->show_from_bp | spec->show_until_bp) == 0u &&
        !spec->flat) {
        return ig_build_badge_fast_(ctx, spec->text, (uint32_t)(uint8_t)spec->tone);
    }
    return (ig_build_badge)(ctx, spec);
}
#define ig_build_badge(ctx, ...) ig_build_badge_dispatch_((ctx), __VA_ARGS__)
#endif
ig_node_t ig_build_chip_flow(ig_ctx_t *ctx, const ig_chip_flow_t *spec);
ig_node_t ig_build_checkbox(ig_ctx_t *ctx, const ig_checkbox_t *spec);
ig_node_t ig_build_switch(ig_ctx_t *ctx, const ig_switch_t *spec);
ig_node_t ig_build_radio_group(ig_ctx_t *ctx, const ig_radio_group_t *spec);
ig_node_t ig_build_slider_v(ig_ctx_t *ctx, const ig_slider_v_t *spec);
ig_node_t ig_build_tabs(ig_ctx_t *ctx, const ig_tabs_t *spec);
ig_node_t ig_build_segmented(ig_ctx_t *ctx, const ig_segmented_t *spec);
ig_node_t ig_build_select(ig_ctx_t *ctx, const ig_select_t *spec);
ig_node_t ig_build_progress_bar(ig_ctx_t *ctx, const ig_progress_t *spec);
ig_node_t ig_build_progress_ring(ig_ctx_t *ctx, const ig_progress_ring_t *spec);
ig_node_t ig_build_accordion(ig_ctx_t *ctx, const ig_accordion_t *spec);
ig_node_t ig_build_breadcrumbs(ig_ctx_t *ctx, const ig_breadcrumbs_t *spec);
ig_node_t ig_build_nav_menu(ig_ctx_t *ctx, const ig_nav_menu_spec_t *spec);
ig_node_t ig_w_nav_menu(ig_ctx_t *ctx, ig_node_t parent, const ig_nav_menu_spec_t *spec);
typedef struct {
    const char *code;
    ig_lang_t  lang;
    const char *lang_name;       /* optional registered language name (e.g. "json", "c11") */
    const char *title;           /* optional header title (defaults to language name) */
    const char *a11y_label;
    bool        copy_button;     /* show Copy button in header */
    bool        show_copy_toast; /* push confirmation toast via ig_win_toasts() on copy */
} ig_code_block_t;

ig_node_t ig_build_code_block(ig_ctx_t *ctx, const char *code, ig_lang_t lang, const char *a11y_label);
ig_node_t ig_build_code_block_spec(ig_ctx_t *ctx, const ig_code_block_t *spec);

typedef struct {
    const char *cmd;             /* shell command text (syntax-highlighted as "sh" & copied on click) */
    const char *desc;            /* optional concise description tucked below the terminal bar */
    const char *prompt;          /* optional prompt prefix (default "$") */
    const char *a11y_label;      /* optional accessible label for copy button */
    bool        show_copy_toast; /* optional toast confirmation via ig_win_toasts() */
} ig_shell_cmd_t;

ig_node_t ig_build_shell_cmd(ig_ctx_t *ctx, const ig_shell_cmd_t *spec);

/* Inline Prose with Backtick Code Chips & Optional Clickable API Links (Zero DSL!) */
typedef uint32_t (*ig_prose_link_resolve_fn)(const char *sym, uint32_t len, void *ud);

typedef struct {
    const char               *text;           /* plain UTF-8 text; `code` tokens become rounded pills */
    ig_prose_link_resolve_fn  resolve_link;   /* optional: returns non-zero link_id for clickable API chip */
    ig_span_click_fn          on_link_click;  /* optional: invoked when a clickable chip is clicked */
    void                     *ud;
    const char               *a11y_label;
    ig_type_role_t            role;           /* default IG_TYPE_BODY (0) */
    ig_color_tok_t            fg_tok;         /* default IG_TOK_FG_SECONDARY when IG_TOK_NONE */
    ig_text_align_t           align;
    bool                      wrap;           /* prose wraps by default; set no_wrap=true to disable */
    bool                      no_wrap;        /* true = single-line (default false => wraps) */
    bool                      selectable;     /* prose is selectable by default; set non_selectable=true to disable */
    bool                      non_selectable; /* true = disable drag selection */
} ig_prose_t;

ig_node_t ig_build_prose(ig_ctx_t *ctx, const ig_prose_t *spec);

/* Multi-Line Soft-Wrapping TextArea (backed by UTF-8 gap-buffer ig_doc_t) */
typedef struct {
    ig_doc_t          doc;             /* optional; auto-created & scope-owned if IG_DOC_NULL */
    ig_sig_t          value_sig;       /* optional bidirectional str signal */
    const char        *placeholder;
    const char        *a11y_label;
    ig_len_t          w;               /* default 100% */
    uint32_t           min_rows;        /* default 3 (line-height rows) */
    uint32_t           max_rows;        /* default 6 (grows smoothly min_rows..max_rows then scrolls) */
    bool               monospace;       /* false = proportional body font, true = monospace code font */
    bool               disabled;
    bool               read_only;
    bool               submit_on_enter; /* true: Enter submits & Shift+Enter inserts newline;
                                           false: Enter inserts newline & Ctrl+Enter submits */
    ig_text_change_fn on_change;
    ig_text_change_fn on_submit;
    void              *ud;
} ig_textarea_t;

ig_node_t ig_build_textarea(ig_ctx_t *ctx, const ig_textarea_t *spec);

/* -------------------- Data & Layout -------------------- */

typedef struct {
    bool        vertical;      /* false = H split (left/right), true = V split (top/bottom) */
    ig_sig_t   ratio;         /* f32 reactive signal in [min_ratio..max_ratio] */
    float       default_ratio; /* double-click reset target, default 0.5f */
    float       min_ratio;     /* default 0.15f */
    float       max_ratio;     /* default 0.85f */
    ig_len_t   w;
    ig_len_t   h;
    bool        fill;
    const char *a11y_label;
} ig_split_pane_t;

typedef struct {
    ig_node_t container;
    ig_node_t pane_a;
    ig_node_t handle;
    ig_node_t pane_b;
} ig_split_nodes_t;

ig_split_nodes_t ig_build_split_pane(ig_ctx_t *ctx, const ig_split_pane_t *spec);

typedef struct {
    const char *key;
    const char *value;
    ig_sig_t   value_sig; /* optional reactive str signal */
    ig_tone_t  tone;
    bool        selectable;
} ig_kv_row_t;

ig_node_t ig_build_kv_row(ig_ctx_t *ctx, const ig_kv_row_t *spec);

typedef struct {
    const char *title;
    float       weight; /* flex grow weight, default 1.0f */
    bool        sortable;
} ig_table_col_t;

typedef struct {
    const ig_table_col_t *cols;
    uint32_t               col_count;
    const char *const     *cells;        /* row-major [row * col_count + col] */
    const ig_sig_t        *cell_sigs;    /* optional row-major [row * col_count + col] str signals (0 node churn!) */
    uint32_t               row_count;
    ig_sig_t              selected_row; /* optional i32 signal (-1 = none) */
    ig_sig_t              sort_col;     /* optional i32 signal (-1 = none) */
    ig_sig_t              sort_asc;     /* optional bool signal */
    const char            *a11y_label;
    void                 (*on_select)(ig_ctx_t *ctx, int32_t orig_row, void *ud);
    void                  *ud;
} ig_table_t;

ig_node_t ig_build_table(ig_ctx_t *ctx, const ig_table_t *spec);
ig_node_t ig_build_table_plain_(ig_ctx_t *ctx, const ig_table_t *spec);

#if defined(__GNUC__) || defined(__clang__)
static inline __attribute__((always_inline)) ig_node_t ig_build_table_dispatch_(ig_ctx_t *ctx, const ig_table_t *spec)
#else
static inline ig_node_t ig_build_table_dispatch_(ig_ctx_t *ctx, const ig_table_t *spec)
#endif
{
    if (spec && spec->cell_sigs != NULL) {
        return ig_build_table(ctx, spec);
    }
    return ig_build_table_plain_(ctx, spec);
}

/* Bind or replace a fine-grained reactive str signal on a single table cell (0 node churn!) */
bool      ig_table_set_cell_sig(ig_ctx_t *ctx, ig_node_t table_node,
                                uint32_t orig_row, uint32_t col, ig_sig_t str_sig);

typedef struct {
    const float *samples;
    const char  *a11y_label;
    uint32_t     count;
    ig_sig_t     version_sig; /* optional i32 signal to trigger redraw on in-place sample updates */
    float        range_min;
    float        range_max;
    ig_len_t     w;
    ig_len_t     h;
    ig_tone_t    tone;
    bool         area_fill;
    bool         fixed_range; /* when true, clamp/scale samples against [range_min, range_max] */
} ig_sparkline_t;

ig_node_t ig_build_sparkline(ig_ctx_t *ctx, const ig_sparkline_t *spec);

/* Custom GPU Shader Canvas (Vulkan SPIR-V, WebGPU WGSL, WebGL2 GLSL ES 3.00) */
typedef struct {
    ig_frame_cb_t on_frame;            /* optional display-rate callback */
    void         *on_frame_ud;
    const float  *initial_params;
    const char   *a11y_label;
    ig_ev_fn      on_click;
    void         *on_click_ud;
    ig_shader_t   shader;
    uint32_t      image;               /* optional ig_image_t texture bound as u_image (0 = none) */
    uint32_t      image_b;             /* optional secondary ig_image_t bound as u_image_b (0 = none) */
    ig_sig_t      image_sig;           /* optional i32 signal carrying ig_image_t for u_image */
    ig_sig_t      image_b_sig;         /* optional i32 signal carrying ig_image_t for u_image_b */
    ig_sig_t      animate_sig;         /* optional bool signal gating on_frame */
    ig_len_t      w;
    ig_len_t      h;
    ig_len_t      min_w;
    ig_len_t      min_h;
    ig_len_t      inset_top;
    ig_len_t      inset_right;
    ig_len_t      inset_bottom;
    ig_len_t      inset_left;
    float         grow;
    float         radius;              /* corner radius in px (0 = sharp) */
    float         radius_rem;          /* optional corner radius in rem */
    float         opacity;             /* 0..1 (<= 0 defaults to 1.0f) */
    uint32_t      initial_param_count;
    int16_t       z_index;
    ig_pos_mode_t position;            /* IG_POS_RELATIVE (default) or IG_POS_ABSOLUTE */
    ig_cursor_t   cursor;
    bool          decorative;          /* true = hidden from a11y + IG_PE_NONE unless on_click */
} ig_shader_canvas_spec_t;

ig_node_t ig_build_shader_canvas(ig_ctx_t *ctx, ig_node_t parent,
                                   const ig_shader_canvas_spec_t *spec);

/* Interactive Live GLSL 450 Shader Playground (Editor + Transpiler + Live Canvas / External Canvas) */
typedef bool (*ig_shader_compile_fn)(ig_ctx_t *ctx, const char *src, size_t src_len,
                                     ig_shader_desc_t *out_desc,
                                     char *err_buf, size_t err_cap, void *ud);

typedef struct {
    const char           *title;          /* optional header title (default "Shader Playground") */
    const char           *subtitle;       /* optional concise subtitle shown below title in header */
    const char           *shader_name;    /* base name for registered shaders (default "app.playground"); auto-suffixed ".live" if matching initial_shader */
    const char           *initial_src;    /* initial GLSL 450 source shown in CODE_EDITOR */
    ig_doc_t              doc;            /* optional caller-owned ig_doc_t (reused across close/reopen; not destroyed on unmount) */
    ig_shader_t           initial_shader; /* optional precompiled shader for instant frame-1 render & clean Reset */
    ig_node_t             external_canvas;/* optional existing SHADER_CANVAS node to drive (e.g. full-bleed hero) */
    ig_frame_cb_t         on_frame;       /* optional per-frame uniform callback for internal canvas */
    void                 *on_frame_ud;
    ig_sig_t              animate_sig;    /* optional external bool play/pause signal (creates internal bool sig if null) */
    ig_sig_t              param_sigs[4];  /* optional f32 signals pushed to u_params[0].xyzw (0 layout passes) */
    uint32_t              param_count;    /* number of active entries in param_sigs (0..4) */
    ig_shader_compile_fn  on_compile;     /* optional custom compiler override (NULL = built-in GLSL 450 transpiler + backend SPIR-V) */
    void                 *on_compile_ud;
    void                (*on_status)(ig_ctx_t *ctx, bool ok, const char *err_code,
                                     const char *err_msg, void *ud); /* optional compile status hook (ok=true on success/reset, ok=false on error) */
    void                 *on_status_ud;
    void                (*header_extra)(ig_ctx_t *ctx, ig_node_t actions_row, void *ud); /* optional extra buttons mounted into toolbar actions row */
    void                 *header_extra_ud;
    ig_len_t              w;
    ig_len_t              h;
    float                 split_ratio;    /* default 0.48f when split; stacks cleanly on compact viewports (< 44rem) */
    float                 radius_rem;
    bool                  editor_only;    /* true = omit internal canvas preview (ideal when driving external_canvas inside a drawer!) */
    bool                  frameless;      /* true = omit outer card bg/padding/rim (seamless inside IG_CARD, IG_DRAWER, IG_MODAL) */
    bool                  stacked;        /* true = force vertical preview-above-editor layout at all viewport widths */
    bool                  hide_header;    /* true = omit built-in toolbar row when host renders custom chrome */
    bool                  hide_title;     /* true = omit title text while keeping status badge & actions in one toolbar row */
    bool                  persist_shader_on_unmount; /* true = keep external_canvas shader & compiled shader alive on unmount */
    bool                  auto_compile;   /* if true, compile initial_src on mount when initial_shader is null */
    const char           *a11y_label;
} ig_shader_playground_t;

ig_node_t ig_build_shader_playground(ig_ctx_t *ctx, ig_node_t parent,
                                     const ig_shader_playground_t *spec);
ig_node_t ig_build_shader_playground_editor(ig_ctx_t *ctx, ig_node_t parent,
                                            const ig_shader_playground_t *spec);

/* 100k-row Virtualized List wrapper with wheel & keyboard navigation */
typedef struct {
    ig_sig_t             total_count;
    ig_sig_t             selected_index; /* optional i32 signal */
    float                 row_height_rem; /* default 2.25rem */
    uint32_t              overscan;       /* default 3 */
    ig_len_t             w;
    ig_len_t             h;
    bool                  fill;
    const char           *a11y_label;
    ig_virt_key_fn       key_fn;
    ig_virt_mount_row_fn mount_row;
    void                 *ud;
} ig_vlist_t;

typedef struct {
    ig_node_t          scroll_box;
    ig_virtual_list_t *vl;
} ig_vlist_nodes_t;

ig_vlist_nodes_t ig_build_vlist(ig_ctx_t *ctx, const ig_vlist_t *spec);

/* Collapsible Virtualized Tree View */
typedef struct {
    uint32_t    id;
    uint32_t    parent_id;    /* 0 = root level */
    const char *label;
    const char *badge;
    ig_icon_t  icon;
    bool        has_children;
    bool        expanded;
} ig_tree_item_t;

typedef struct {
    ig_tree_item_t *items;        /* mutable array: expanded flags updated live */
    uint32_t         count;
    ig_sig_t        selected_id;  /* optional i32 signal storing item.id */
    float            row_height_rem;
    ig_len_t        w;
    ig_len_t        h;
    bool             fill;
    const char      *a11y_label;
    void           (*on_activate)(ig_ctx_t *ctx, uint32_t item_id, void *ud);
    void           (*on_toggle)(ig_ctx_t *ctx, uint32_t item_id, bool expanded, void *ud);
    void            *ud;
} ig_tree_t;

typedef struct ig_tree_rt ig_tree_rt_t;

ig_node_t ig_build_tree(ig_ctx_t *ctx, const ig_tree_t *spec);

/* Drag-and-Drop Reorderable List (Legacy String Array OR 64-Bit Keyed Custom Rows) */
typedef struct {
    /* Legacy string-array mode (100% backward compatible) */
    const char **items;        /* mutable array reordered in-place on drop */
    uint32_t     count;
    ig_sig_t     order_sig;    /* optional i32 signal bumped on legacy reorder */
    ig_len_t     w;
    ig_len_t     gap;          /* optional row gap (default 0.4rem) */
    const char  *a11y_label;
    void       (*on_reorder)(ig_ctx_t *ctx, uint32_t from_idx, uint32_t to_idx, void *ud);

    /* 64-bit keyed custom-row mode (active when mount_row != NULL) */
    ig_sig_t     list_sig;     /* optional reactive trigger when external list changes */
    uint32_t   (*count_fn)(void *ud);
    uint64_t   (*key_fn)(uint32_t index, void *ud);
    const char *(*label_fn)(uint32_t index, void *ud); /* optional row a11y name & drag-preview pill label */
    void       (*mount_row)(ig_ctx_t *ctx, uint64_t key, ig_sig_t index_sig,
                            ig_node_t drag_handle, void *ud);
    void       (*on_move_item)(ig_ctx_t *ctx, uint32_t from_idx, uint32_t to_idx, void *ud);
    bool         handle_only;  /* true = drag only via drag_handle; false = row or handle */
    void        *ud;
} ig_dnd_list_t;

ig_node_t ig_build_dnd_list(ig_ctx_t *ctx, const ig_dnd_list_t *spec);

/* -------------------- Overlays & Universal Navigation -------------------- */

typedef struct {
    const char *title;
    ig_sig_t   open;        /* bool reactive signal */
    ig_len_t   max_w;       /* default 28rem */
    bool        dismiss_scrim; /* default true */
} ig_modal_t;

/* Returns modal body container node (use inside IG_MODAL(...) { ... }) */
ig_node_t ig_build_modal(ig_ctx_t *ctx, const ig_modal_t *spec);

typedef struct {
    const char *title;
    ig_sig_t   open;      /* bool reactive signal */
    bool        from_left; /* false = right side drawer (default), true = left */
    ig_len_t   width;     /* default 20rem */
} ig_drawer_t;

ig_node_t ig_build_drawer(ig_ctx_t *ctx, const ig_drawer_t *spec);

typedef struct {
    ig_node_t        anchor;
    const ig_node_t *exclude_roots; /* optional extra trigger roots skipped by outside-click dismiss */
    uint32_t         exclude_count;
    ig_side_t        side;          /* default IG_SIDE_BOTTOM */
    ig_align_t       align;         /* default IG_START; IG_CENTER centers under bar pills, IG_END right-aligns */
    float            offset_px;     /* gap from anchor in px (default 6.0f unless offset_set) */
    float            radius_rem;    /* optional corner radius override (also clips edge-scrolled frameless cards) */
    ig_sig_t         open;          /* bool reactive signal */
    ig_len_t         w;             /* explicit width (e.g. rem(22.75f)) or IG_LEN_AUTO */
    ig_len_t         h;             /* IG_LEN_AUTO (default = expand-first, scroll-at-edge) or explicit height */
    ig_len_t         max_w;         /* default 20rem when both w and max_w are IG_LEN_AUTO */
    ig_len_t         max_h;         /* optional explicit max height */
    ig_edges_t       pad;           /* custom padding (default 0.85rem when framed, 0 when frameless) */
    ig_len_t         gap;           /* custom vertical gap (default 0.5rem when framed, 0 when frameless) */
    bool             frameless;     /* true = omit outer card bg/border/padding/shadow */
    bool             pad_set;       /* true = honor explicit 0 padding on framed popover */
    bool             offset_set;    /* true = honor explicit 0.0f offset_px */
    bool             auto_toggle;   /* true = wire click toggle on anchor automatically */
    bool             frosted;       /* true = optical crystal frosted-glass surface (backdrop blur + bevel) */
    const char      *a11y_label;
} ig_popover_t;

ig_node_t ig_build_popover(ig_ctx_t *ctx, const ig_popover_t *spec);

typedef struct {
    ig_node_t   anchor;
    ig_side_t   side;         /* default IG_SIDE_BOTTOM */
    ig_align_t  align;        /* default IG_CENTER */
    float       offset_px;    /* gap from anchor in px (default 6.0f unless offset_set) */
    uint32_t    delay_ms;     /* hover delay in ms (0 = default 420u) */
    ig_sig_t    suppress_sig; /* optional bool signal: hides & suppresses hover card while true */
    ig_sig_t    open_sig;     /* optional bool signal reflecting/controlling visibility */
    ig_len_t    w;            /* optional explicit width */
    ig_len_t    max_w;        /* default 20rem when both w and max_w are IG_LEN_AUTO */
    ig_edges_t  pad;          /* default pad_xy_rem(0.75f, 0.55f) when framed, 0 when frameless */
    ig_len_t    gap;          /* default rem(0.35f) when framed, 0 when frameless */
    bool        frameless;    /* true = omit default popover frame */
    bool        pad_set;      /* true = honor explicit 0 padding on framed hover card */
    bool        offset_set;   /* true = honor explicit 0.0f offset_px */
    bool        interactive;  /* false = IG_PE_NONE preview (default); true = pointer may enter card */
    bool        frosted;      /* true = optical crystal frosted-glass surface (backdrop blur + bevel) */
    const char *a11y_label;
} ig_hover_card_t;

ig_node_t ig_build_hover_card(ig_ctx_t *ctx, const ig_hover_card_t *spec);

/* Cascading Context Menu & Submenus */
typedef struct ig_menu_item ig_menu_item_t;
struct ig_menu_item {
    const char            *label;
    const char            *shortcut;
    ig_icon_t             icon;
    bool                   separator;
    bool                   disabled;
    void                 (*on_select)(ig_ctx_t *ctx, void *ud);
    void                  *ud;
    struct ig_action      *action;     /* optional scope-owned async mutation action */
    const void            *action_arg; /* optional argument passed to ig_action_trigger */
    const ig_menu_item_t *children;
    uint32_t               child_count;
};

typedef struct ig_context_menu ig_context_menu_t;

ig_context_menu_t *ig_context_menu_create(ig_ctx_t *ctx, ig_win_t win);
void                ig_context_menu_open(ig_context_menu_t *menu, float x, float y,
                                          const ig_menu_item_t *items, uint32_t count);
void                ig_context_menu_open_at_node(ig_context_menu_t *menu, ig_node_t anchor,
                                                  const ig_menu_item_t *items, uint32_t count);
void                ig_context_menu_close(ig_context_menu_t *menu);
bool                ig_context_menu_is_open(const ig_context_menu_t *menu);

/* Viewport-Clamped Tooltip Manager */
typedef struct ig_tooltip_mgr ig_tooltip_mgr_t;

ig_tooltip_mgr_t *ig_tooltip_mgr_create(ig_ctx_t *ctx, ig_win_t win);
void               ig_tooltip_mgr_set_delay_ms(ig_tooltip_mgr_t *mgr, uint64_t delay_ms);
void               ig_tooltip_attach(ig_tooltip_mgr_t *mgr, ig_node_t target, const char *text);
bool               ig_tooltip_is_visible(const ig_tooltip_mgr_t *mgr);
const char        *ig_tooltip_active_text(const ig_tooltip_mgr_t *mgr);
ig_rect_t         ig_tooltip_active_rect(const ig_tooltip_mgr_t *mgr);
ig_node_t         ig_tooltip_active_target(const ig_tooltip_mgr_t *mgr);

/* Toast Notification Manager */
typedef struct ig_toast_mgr ig_toast_mgr_t;

ig_toast_mgr_t *ig_toast_mgr_create(ig_ctx_t *ctx, ig_win_t win);
ig_toast_mgr_t *ig_toast_mgr_for_node(ig_ctx_t *ctx, ig_win_t win, ig_node_t anchor);
void             ig_toast_push(ig_toast_mgr_t *mgr, const char *message, ig_tone_t tone, uint64_t duration_ms);
bool             ig_toast_push_keyed(ig_toast_mgr_t *mgr, uint64_t event_key, const char *msg,
                                     ig_tone_t tone, uint32_t duration_ms);
void             ig_toast_clear_consumed_keys(ig_ctx_t *ctx);
uint32_t         ig_toast_active_count(const ig_toast_mgr_t *mgr);

/* Fuzzy Command Palette (Ctrl+K / ':') */
typedef struct ig_palette ig_palette_t;
typedef void (*ig_palette_cmd_fn)(ig_ctx_t *ctx, uint32_t cmd_id, void *ud);

ig_palette_t *ig_palette_create(ig_ctx_t *ctx, ig_win_t win);
void           ig_palette_add_cmd(ig_palette_t *pal, uint32_t id, const char *category,
                                   const char *label, const char *shortcut,
                                   ig_palette_cmd_fn fn, void *ud);
void           ig_palette_clear_cmds(ig_palette_t *pal);
bool           ig_palette_remove_where(ig_palette_t *pal,
                                       bool (*pred)(ig_palette_cmd_fn fn, void *ud, void *pred_ud),
                                       void *pred_ud);
void           ig_palette_open(ig_palette_t *pal);
void           ig_palette_close(ig_palette_t *pal);
bool           ig_palette_is_open(const ig_palette_t *pal);
uint32_t       ig_palette_match_count(const ig_palette_t *pal);
void           ig_palette_set_query(ig_palette_t *pal, const char *query);

/* Vimium Hint Overlay (f / Ctrl+J) */
typedef struct ig_hints ig_hints_t;

ig_hints_t *ig_hints_create(ig_ctx_t *ctx, ig_win_t win);
void         ig_hints_open(ig_hints_t *h);
void         ig_hints_close(ig_hints_t *h);
void         ig_hints_toggle(ig_hints_t *h);
bool         ig_hints_is_open(const ig_hints_t *h);
uint32_t     ig_hints_count(const ig_hints_t *h);
const char  *ig_hints_key_for_index(const ig_hints_t *h, uint32_t idx);

/* Built-In Interactive Element Inspector (Ctrl+Shift+I) */
typedef struct ig_inspector ig_inspector_t;

ig_inspector_t *ig_inspector_create(ig_ctx_t *ctx, ig_win_t win);
void             ig_inspector_set_enabled(ig_inspector_t *insp, bool enabled);
void             ig_inspector_toggle(ig_inspector_t *insp);
bool             ig_inspector_is_enabled(const ig_inspector_t *insp);
ig_sig_t        ig_inspector_enabled_signal(const ig_inspector_t *insp);
void             ig_inspector_set_ignore_root(ig_inspector_t *insp, ig_node_t ignore_root);
void             ig_inspector_pin(ig_inspector_t *insp, ig_node_t node);
ig_node_t       ig_inspector_pinned(const ig_inspector_t *insp);
ig_node_t       ig_inspector_hovered(const ig_inspector_t *insp);
bool             ig_inspector_dump_json(const ig_ctx_t *ctx, const ig_inspector_t *insp, ig_str_buf_t *out);
ig_inspector_t *ig_ctx_inspector(const ig_ctx_t *ctx);

/* Lazy Per-Window Built-In Services (auto-created on first call, auto-disposed with window) */
ig_toast_mgr_t    *ig_win_toasts(ig_ctx_t *ctx, ig_win_t win);
ig_tooltip_mgr_t  *ig_win_tooltips(ig_ctx_t *ctx, ig_win_t win);
ig_tooltip_mgr_t  *ig_win_tooltips_peek(const ig_ctx_t *ctx, ig_win_t win);
ig_palette_t      *ig_win_palette(ig_ctx_t *ctx, ig_win_t win);
ig_palette_t      *ig_win_palette_peek(const ig_ctx_t *ctx, ig_win_t win);
ig_context_menu_t *ig_win_menu(ig_ctx_t *ctx, ig_win_t win);
ig_hints_t        *ig_win_hints(ig_ctx_t *ctx, ig_win_t win);
ig_hints_t        *ig_win_hints_peek(const ig_ctx_t *ctx, ig_win_t win);
ig_inspector_t    *ig_win_inspector(ig_ctx_t *ctx, ig_win_t win);

/* -------------------- Ergonomic Declarative Macros -------------------- */

#define IG_ICON_BUTTON(...)   ig_build_icon_button_dispatch_(_ig_ctx, (__VA_ARGS__))
#define IG_BADGE(...)         ig_build_badge(_ig_ctx, (__VA_ARGS__))
#define IG_CHIP_FLOW(...)     ig_build_chip_flow(_ig_ctx, (__VA_ARGS__))
#define IG_CHECKBOX(...)      ig_build_checkbox(_ig_ctx, (__VA_ARGS__))
#define IG_TOGGLE_SWITCH(...) ig_build_switch(_ig_ctx, (__VA_ARGS__))
#define IG_RADIO_GROUP(...)   ig_build_radio_group(_ig_ctx, (__VA_ARGS__))
#define IG_SLIDER_V(...)      ig_build_slider_v(_ig_ctx, (__VA_ARGS__))
#define IG_TABS(...)          ig_build_tabs(_ig_ctx, (__VA_ARGS__))
#define IG_SEGMENTED(...)     ig_build_segmented(_ig_ctx, (__VA_ARGS__))
#define IG_SELECT(...)        ig_build_select(_ig_ctx, (__VA_ARGS__))
#define IG_PROGRESS_BAR(...)  ig_build_progress_bar(_ig_ctx, (__VA_ARGS__))
#define IG_PROGRESS_RING(...) ig_build_progress_ring(_ig_ctx, (__VA_ARGS__))
#define IG_BREADCRUMBS(...)   ig_build_breadcrumbs(_ig_ctx, (__VA_ARGS__))
#define IG_NAV_MENU(...)      ig_build_nav_menu(_ig_ctx, (__VA_ARGS__))
#define IG_CODE_BLOCK(...)    ig_build_code_block_spec(_ig_ctx, (__VA_ARGS__))
#define IG_SHELL_CMD(...)     ig_build_shell_cmd(_ig_ctx, (__VA_ARGS__))
#define IG_PROSE(...)         ig_build_prose(_ig_ctx, (__VA_ARGS__))
#define IG_TEXTAREA(...)      ig_build_textarea(_ig_ctx, (__VA_ARGS__))
#define IG_SPLIT_PANE(...)    ig_build_split_pane(_ig_ctx, (__VA_ARGS__))
#define IG_KV_ROW(...)        ig_build_kv_row(_ig_ctx, (__VA_ARGS__))
#define IG_TABLE(...)         ig_build_table_dispatch_(_ig_ctx, (__VA_ARGS__))
#define IG_SPARKLINE(...)     ig_build_sparkline(_ig_ctx, (__VA_ARGS__))
#define IG_SHADER_CANVAS(...)                     ig_build_shader_canvas(_ig_ctx, ig_builder_parent(_ig_ctx), (__VA_ARGS__))
#define IG_SHADER_CANVAS_IN(ctx, parent, ...)     ig_build_shader_canvas((ctx), (parent), (__VA_ARGS__))
#define IG_SHADER_PLAYGROUND(...)                        ig_build_shader_playground(_ig_ctx, ig_builder_parent(_ig_ctx), (__VA_ARGS__))
#define IG_SHADER_PLAYGROUND_IN(ctx, parent, ...)        ig_build_shader_playground((ctx), (parent), (__VA_ARGS__))
#define IG_SHADER_PLAYGROUND_EDITOR(...)                 ig_build_shader_playground_editor(_ig_ctx, ig_builder_parent(_ig_ctx), (__VA_ARGS__))
#define IG_SHADER_PLAYGROUND_EDITOR_IN(ctx, parent, ...) ig_build_shader_playground_editor((ctx), (parent), (__VA_ARGS__))
#define IG_VLIST(...)         ig_build_vlist(_ig_ctx, (__VA_ARGS__))
#define IG_TREE(...)          ig_build_tree(_ig_ctx, (__VA_ARGS__))
#define IG_DND_LIST(...)      ig_build_dnd_list(_ig_ctx, (__VA_ARGS__))

#define IG_ACCORDION(...)     IG_CONTAINER_SCOPE_(ig_build_accordion, __VA_ARGS__)
#define IG_MODAL(...)         IG_CONTAINER_SCOPE_(ig_build_modal, __VA_ARGS__)
#define IG_DRAWER(...)        IG_CONTAINER_SCOPE_(ig_build_drawer, __VA_ARGS__)
#define IG_POPOVER(...)       IG_CONTAINER_SCOPE_(ig_build_popover, __VA_ARGS__)
#define IG_HOVER_CARD(...)    IG_CONTAINER_SCOPE_(ig_build_hover_card, __VA_ARGS__)

#ifdef __cplusplus
}
#endif

#endif /* IGNI_COMPONENTS_H */
