#ifndef IGNITE_UI_INTERNAL_H
#define IGNITE_UI_INTERNAL_H

#include "igniteui/igniteui.h"

#include <math.h>

/* ==================== Shared Internal Constants ==================== */

#define IUI_INVALID_IDX  0xFFFFFFFFu
#define IUI_OBS_EFFECT   0x80000000u  /* high bit tags observer handle as iui_effect_t vs iui_sig_t memo */

/* ==================== Hot/Cold Split Node Payloads ==================== */

#define IUI_LH_WRAP          (1u << 0)
#define IUI_LH_FLIP_CLAMP    (1u << 1)
#define IUI_LH_SCROLL_X      (1u << 2)
#define IUI_LH_SCROLL_Y      (1u << 3)
#define IUI_LH_CLIP_OVERFLOW (1u << 4)
#define IUI_LH_AUTO_GUTTER   (1u << 5)
#define IUI_LH_BP_SCOPE      (1u << 6)
#define IUI_LH_PORTAL_ROOT   (1u << 7)

/* Compact cache-hot layout input (EXACTLY 64 bytes — 1 CPU cache line vs ~984 bytes before!) */
typedef struct {
    float       width_val;
    float       height_val;
    float       flex_grow;
    float       flex_shrink;     /* default 1.0f */
    float       gap_x_val;
    float       gap_y_val;
    float       pad_t;
    float       pad_r;
    float       pad_b;
    float       pad_l;
    uint8_t     width_u;         /* iui_len_unit_t */
    uint8_t     height_u;        /* iui_len_unit_t */
    uint8_t     gap_x_u;
    uint8_t     gap_y_u;
    uint8_t     pad_t_u;
    uint8_t     pad_r_u;
    uint8_t     pad_b_u;
    uint8_t     pad_l_u;
    uint8_t     display;         /* iui_display_t */
    uint8_t     dir;             /* iui_flex_dir_t */
    uint8_t     justify;         /* iui_align_t */
    uint8_t     align_items;     /* iui_align_t */
    uint8_t     align_self;      /* iui_align_t */
    uint8_t     align_content;   /* iui_align_t */
    uint8_t     pos;             /* iui_pos_mode_t */
    uint8_t     flags;           /* IUI_LH_* bitmask */
    uint8_t     grid_col_start;  /* 0 = auto, 1-based */
    uint8_t     grid_row_start;  /* 0 = auto, 1-based */
    uint8_t     grid_col_span;   /* 0 or 1 = 1 */
    uint8_t     grid_row_span;   /* 0 or 1 = 1 */
    uint8_t     show_from_bp;    /* 0 = any; 1+bp = show when cur_bp >= bp */
    uint8_t     show_until_bp;   /* 0 = any; 1+bp = show when cur_bp <= bp */
    uint8_t     stack_below_bp;  /* 0 = never; 1+bp = flip ROW->COL when cur_bp < bp */
    uint8_t     _pad;
} iui_layout_hot_t;
_Static_assert(sizeof(iui_layout_hot_t) == 64u, "iui_layout_hot_t must remain 64 bytes (1 cache line)");

/* Cold layout extensions (allocated ONLY when margin/min/max/flex_basis/inset/anchor/grid/bp_scope used) */
typedef struct {
    iui_len_t   flex_basis;
    iui_len_t   min_w;
    iui_len_t   max_w;
    iui_len_t   min_h;
    iui_len_t   max_h;
    iui_edges_t margin;
    iui_len_t   inset_x;
    iui_len_t   inset_y;
    iui_node_t  anchor;
    float       anchor_offset_px;
    float       bp_scope_w;      /* > 0 = subtree breakpoint width override in px */
    uint8_t     anchor_side;     /* iui_side_t */
    uint8_t     anchor_align;    /* iui_align_t */
    uint32_t    grid_pool_idx;   /* IUI_INVALID_IDX unless grid tracks defined */
} iui_layout_ext_t;

/* Cold CSS Grid track definition pool (allocated ONLY for grid containers) */
typedef struct {
    uint8_t          grid_col_count;
    uint8_t          grid_row_count;
    bool             grid_auto_fit;
    iui_grid_track_t grid_auto_fit_track;
    iui_grid_track_t grid_cols[IUI_GRID_MAX_TRACKS];
    iui_grid_track_t grid_rows[IUI_GRID_MAX_TRACKS];
} iui_grid_data_t;

#define IUI_SH_FOCUS_RING    (1u << 0)
#define IUI_SH_CUSTOM_RADII  (1u << 1)
#define IUI_SH_BORDER_COLOR  (1u << 2)
#define IUI_SH_TACTILE_SHEEN (1u << 3)

/* Compact cache-hot visual style (EXACTLY 40 bytes vs 264 bytes before!) */
typedef struct {
    iui_rgba_t  bg_color;
    float       border_w;
    float       radius_all;         /* uniform radius when !(flags & IUI_SH_CUSTOM_RADII) */
    float       opacity;            /* 0..1, default 1.0f */
    int16_t     z_index;
    uint8_t     bg_kind;            /* iui_bg_kind_t */
    uint8_t     bg_tok;             /* iui_color_tok_t */
    uint8_t     border_tok;         /* iui_color_tok_t */
    uint8_t     elev;               /* iui_elev_t */
    uint8_t     pointer_events;     /* iui_pointer_events_t */
    uint8_t     cursor;             /* iui_cursor_t */
    uint8_t     flags;              /* IUI_SH_* bitmask */
    uint8_t     inner_rim_q;        /* quantized 0..255 -> 0.0..1.0 curved inner top specular rim */
} iui_style_hot_t;
_Static_assert(sizeof(iui_style_hot_t) == 40u, "iui_style_hot_t must remain 40 bytes");

/* Cold extended style pool (gradients, shadows, transforms, blur, paint modulation, custom border/radii) */
typedef struct {
    iui_rgba_t      border_color;
    iui_radii_t     radius;
    float           grad_angle_deg;
    uint8_t         grad_stop_count;
    iui_grad_stop_t grad_stops[4];
    iui_shadow_t    shadow;
    bool            has_transform;
    iui_affine2d_t  transform;
    float           backdrop_blur_px;
    bool            glass_crystal;
    float           glass_bevel_px;
    bool            use_paint_frac;
    bool            paint_from_bottom;
    float           paint_w_frac;
    float           paint_h_frac;
    bool            use_paint_slide;
    float           paint_slide_x;
    float           paint_slide_y;
} iui_style_ext_t;

/* Cold optional node metadata (user_id, drag_type, drag_payload — 0 B for plain nodes!) */
typedef struct {
    uint64_t user_id;
    uint64_t drag_type;
    void    *drag_payload;
} iui_node_meta_t;

/* ==================== Internal Per-Node Auxiliary Records ==================== */

typedef struct {
    char            *text;
    uint32_t         text_len;
    uint32_t         text_cap;
    iui_type_role_t  type_role;
    iui_color_tok_t  fg_tok;
    iui_rgba_t       fg_color;
    bool             has_fg_color;
    bool                wrap;
    bool                monospace;
    bool                selectable;
    bool                non_selectable;
    bool                fixed_box;
    iui_text_overflow_t overflow;
    uint8_t             text_align;
    bool                is_truncated;
    bool                ellipsis_tip_wired;
    uint32_t            sel_anchor;
    uint32_t            sel_cursor;

    iui_text_span_t  *spans;
    uint32_t          span_count;
    uint32_t          span_cap;
    iui_span_click_fn span_click_fn;
    void             *span_click_ud;

    iui_icon_t       icon;
    float            icon_size_rem;

    uint32_t         image_id;
    iui_rgba_t       image_tint;
    iui_image_fit_t  image_fit;
    bool             image_dimmed;

    iui_path_cmd_t  *path_cmds;
    uint32_t         path_count;
    uint32_t         path_cap;
    iui_rgba_t       vec_fill;
    iui_rgba_t       vec_stroke;
    float            vec_stroke_w;
    float            vec_viewbox_w; /* 0 = 1:1 logical pixels; >0 = scale path to solved rect */
    float            vec_viewbox_h;
    uint32_t         vec_path_gen;

    /* Cached tessellated mesh for ICON & VECTOR (translated O(V) on scroll/move, 0 Bezier work!) */
    iui_vec_vtx_t   *vec_cache_verts;
    uint32_t        *vec_cache_indices;
    uint32_t         vec_cache_vtx_count;
    uint32_t         vec_cache_vtx_cap;
    uint32_t         vec_cache_idx_count;
    uint32_t         vec_cache_idx_cap;
    uint32_t         vec_cache_gen;
    float            vec_cache_ox;
    float            vec_cache_oy;
    float            vec_cache_w;
    float            vec_cache_h;
    float            vec_cache_vb_w;
    float            vec_cache_vb_h;
    float            vec_cache_stroke_w;
    iui_rgba_t       vec_cache_fill;
    iui_rgba_t       vec_cache_stroke;
    bool             vec_cache_valid;

    /* Custom GPU Shader Canvas payload (cold, allocated only on IUI_NODE_SHADER) */
    iui_shader_t     shader;
    float           *shader_params;
    uint32_t         shader_param_count;
} iui_node_content_t;

typedef struct {
    iui_a11y_role_t role;
    uint32_t        states;
    char           *label;
    char           *desc;
    char           *value_str;
    float           value_num;
    float           value_min;
    float           value_max;
    uint8_t         heading_level;
} iui_node_a11y_t;

typedef struct {
    bool          alive;
    uint32_t      id;
    iui_ev_type_t type;
    bool          capture;
    iui_ev_fn     fn;
    void         *ud;
    uint32_t      next;
    iui_node_t    node;
    iui_scope_t   owner_scope;
    uint32_t      scope_prev;
    uint32_t      scope_next;
} iui_ev_listener_t;

/* ==================== SoA Pools ==================== */

typedef struct {
    uint32_t           cap;
    uint32_t           count;
    uint32_t           alive_count;
    uint32_t          *free_stack;
    uint32_t           free_count;
    uint32_t           free_cap;

    /* Single contiguous 64-byte-aligned backing slab for ALL hot SoA arrays (1 alloc vs 27!) */
    void              *hot_slab;

    /* Topology SoA (sub-slices of hot_slab) */
    uint32_t          *parent;
    uint32_t          *first_child;
    uint32_t          *last_child;
    uint32_t          *prev_sib;
    uint32_t          *next_sib;
    uint32_t          *child_count;
    iui_scope_t       *scope;
    uint32_t          *scope_prev;
    uint32_t          *scope_next;
    iui_scope_t       *owned_scope;
    uint16_t          *generation;
    uint16_t          *window_idx; /* 0xFFFFu = invalid */
    uint8_t           *alive;
    uint8_t           *dirty;
    uint8_t           *kind;       /* iui_node_kind_t */
    uint8_t           *draggable;

    /* Hot Layout / Style SoA (sub-slices of hot_slab) */
    iui_layout_hot_t  *layout_hot;
    iui_layout_out_t  *layout_out;
    iui_style_hot_t   *style_hot;

    /* Sparse Cold Side-Pool Indices (IUI_INVALID_IDX = unallocated; sub-slices of hot_slab) */
    uint32_t          *ev_head;
    uint32_t          *content_idx;
    uint32_t          *a11y_idx;
    uint32_t          *style_ext_idx;
    uint32_t          *layout_ext_idx;
    uint32_t          *meta_idx;

    /* Cold Side Pools with Free-Lists (reclaimed on node destroy -> 0 leaks) */
    iui_node_content_t *content_pool;
    uint32_t            content_count;
    uint32_t            content_cap;
    uint32_t           *content_free;
    uint32_t            content_free_count;
    uint32_t            content_free_cap;

    iui_node_a11y_t    *a11y_pool;
    uint32_t            a11y_count;
    uint32_t            a11y_cap;
    uint32_t           *a11y_free;
    uint32_t            a11y_free_count;
    uint32_t            a11y_free_cap;

    iui_style_ext_t    *style_ext_pool;
    uint32_t            style_ext_count;
    uint32_t            style_ext_cap;
    uint32_t           *style_ext_free;
    uint32_t            style_ext_free_count;
    uint32_t            style_ext_free_cap;

    iui_layout_ext_t   *layout_ext_pool;
    uint32_t            layout_ext_count;
    uint32_t            layout_ext_cap;
    uint32_t           *layout_ext_free;
    uint32_t            layout_ext_free_count;
    uint32_t            layout_ext_free_cap;

    iui_grid_data_t    *grid_pool;
    uint32_t            grid_count;
    uint32_t            grid_cap;
    uint32_t           *grid_free;
    uint32_t            grid_free_count;
    uint32_t            grid_free_cap;

    iui_node_meta_t    *meta_pool;
    uint32_t            meta_count;
    uint32_t            meta_cap;
    uint32_t           *meta_free;
    uint32_t            meta_free_count;
    uint32_t            meta_free_cap;
} iui_nodes_soa_t;

#define IUI_INVALID_WIN_IDX 0xFFFFu

typedef struct {
    uint32_t    cap;
    uint32_t    count;
    uint32_t   *free_stack;
    uint32_t    free_count;
    uint32_t    free_cap;

    uint8_t    *alive;
    uint16_t   *generation;
    iui_node_t *root;
    iui_win_t  *parent_win;
    uint8_t    *is_popup;
    iui_rect_t *anchor_rect;
    float      *w;
    float      *h;
    float       *dpi_scale;
    char       **title;
    iui_scope_t *svc_scope;
    void       **svc_toasts;
    void       **svc_tooltips;
    void       **svc_palette;
    void       **svc_menu;
    void       **svc_hints;
    void       **svc_inspector;
    iui_sig_t   *size_sig;
    iui_sig_t   *bp_sig;
} iui_wins_soa_t;

/* Reactive Scopes & Cleanups & Context KVs */
typedef struct {
    iui_cleanup_fn fn;
    void          *ud;
    uint32_t       next;
} iui_cleanup_rec_t;

typedef struct {
    iui_ctx_key_t key;
    void         *value;
    uint32_t      next;
} iui_ctx_kv_t;

typedef struct {
    uint32_t   cap;
    uint32_t   count;
    uint32_t   alive_count;
    uint32_t  *free_stack;
    uint32_t   free_count;
    uint32_t   free_cap;

    uint8_t   *alive;
    uint16_t  *generation;
    uint32_t  *parent;
    uint32_t  *first_child;
    uint32_t  *last_child;
    uint32_t  *prev_sib;
    uint32_t  *next_sib;

    uint32_t  *first_sig;
    uint32_t  *first_eff;
    uint32_t  *first_cleanup;
    uint32_t  *first_timer;
    uint32_t  *first_kv;
    uint32_t  *first_node;
    uint32_t  *first_listener;
    uint32_t  *first_frame_sub;
    uint32_t  *first_layout_obs;
} iui_scopes_soa_t;

/* Reactive Signals & Memos */
typedef enum {
    IUI_REACT_CLEAN     = 0,
    IUI_REACT_CHECK     = 1,
    IUI_REACT_DIRTY     = 2,
    IUI_REACT_COMPUTING = 3
} iui_react_state_t;

typedef struct {
    iui_sig_t sig;
    uint64_t  seen_ver;
} iui_dep_edge_t;

typedef struct {
    uint32_t *data;
    uint32_t  count;
    uint32_t  cap;
} iui_u32_vec_t;

typedef struct {
    iui_dep_edge_t *data;
    uint32_t        count;
    uint32_t        cap;
} iui_dep_vec_t;

typedef union {
    iui_memo_bool_fn fn_bool;
    iui_memo_i32_fn  fn_i32;
    iui_memo_f32_fn  fn_f32;
    iui_memo_rgba_fn fn_rgba;
    iui_memo_str_fn  fn_str;
    iui_memo_ptr_fn  fn_ptr;
} iui_memo_fn_u;

typedef struct {
    uint32_t          cap;
    uint32_t          count;
    uint32_t          alive_count;
    uint32_t         *free_stack;
    uint32_t          free_count;
    uint32_t          free_cap;

    uint8_t          *alive;
    uint16_t         *generation;
    iui_val_kind_t   *kind;
    uint8_t          *is_memo;
    uint8_t          *state;
    uint64_t         *version;
    uint32_t         *depth;
    uint32_t         *owner_scope;
    uint32_t         *scope_next;

    uint8_t          *val_bool;
    int32_t          *val_i32;
    float            *val_f32;
    iui_rgba_t       *val_rgba;
    iui_str_buf_t    *val_str;
    void            **val_ptr;

    iui_memo_fn_u    *memo_fn;
    void            **memo_ud;
    iui_u32_vec_t    *subs;
    iui_dep_vec_t    *deps;
} iui_sigs_soa_t;

typedef struct {
    uint32_t       cap;
    uint32_t       count;
    uint32_t       alive_count;
    uint32_t      *free_stack;
    uint32_t       free_count;
    uint32_t       free_cap;

    uint8_t       *alive;
    uint16_t      *generation;
    uint8_t       *state;
    uint8_t       *queued;
    uint32_t      *depth;
    iui_effect_fn *fn;
    void         **ud;
    uint32_t      *owner_scope;
    iui_scope_t   *inner_scope;
    uint32_t      *scope_next;
    iui_dep_vec_t *deps;
} iui_effs_soa_t;

/* Timers & Async Queue */
typedef struct {
    uint32_t       cap;
    uint32_t       count;
    uint32_t       active_count;
    uint32_t      *free_stack;
    uint32_t       free_count;
    uint32_t       free_cap;

    uint8_t       *alive;
    uint16_t      *generation;
    uint32_t      *owner_scope;
    uint32_t      *scope_next;
    uint64_t      *fire_at_ms;
    uint64_t      *interval_ms;
    uint8_t       *repeating;
    iui_timer_fn  *fn;
    void         **ud;
} iui_timers_soa_t;

typedef struct {
    iui_async_fn fn;
    void        *payload;
    void        *ud;
} iui_async_item_t;

/* Animations */
typedef struct {
    uint32_t          cap;
    uint32_t          count;
    uint32_t          active_count;
    uint32_t         *free_stack;
    uint32_t          free_count;
    uint32_t          free_cap;

    uint8_t          *alive;
    uint16_t         *generation;
    uint8_t          *is_spring;
    iui_anim_prop_t  *prop;
    iui_node_t       *node;
    iui_sig_t        *sig;
    float            *val;
    float            *vel;
    float            *start_val;
    float            *target_val;
    iui_rgba_t       *start_rgba;
    iui_rgba_t       *target_rgba;
    float            *elapsed;
    float            *duration;
    iui_ease_t       *ease;
    iui_spring_cfg_t *cfg;
} iui_anims_soa_t;

typedef struct {
    iui_node_t modal_root;
    iui_node_t restore_focus;
} iui_focus_trap_t;

typedef struct {
    float    x;
    float    y;
    uint64_t time_ms;
} iui_touch_sample_t;

typedef enum {
    IUI_OVL_HINTS = 0,
    IUI_OVL_INSPECTOR = 1,
    IUI_OVL_PALETTE = 2,
    IUI_OVL_MENU = 3,
    IUI_OVL_SELECT = 4,
    IUI_OVL_MODAL = 5,
    IUI_OVL_DRAWER = 6,
    IUI_OVL_POPOVER = 7,
    IUI_OVL_COUNT = 8
} iui_overlay_layer_t;

typedef struct iui_doc_rec iui_doc_rec_t;

typedef struct {
    iui_doc_rec_t *items;
    uint32_t       count;
    uint32_t       cap;
    uint32_t       alive_count;
    uint32_t      *free_stack;
    uint32_t       free_count;
    uint32_t       free_cap;
} iui_docs_pool_t;

/* Custom GPU Shader Registry & Display-Rate Frame Subscriptions */
typedef struct {
    bool              alive;
    uint16_t          generation;
    uint32_t          version;
    char             *name;
    uint32_t         *spirv_words;
    uint32_t          spirv_word_count;
    char             *wgsl_src;
    char             *glsl_es300_src;
    iui_shader_desc_t desc;
} iui_shader_rec_t;

typedef struct {
    iui_shader_rec_t *items;
    uint32_t          count;
    uint32_t          cap;
    uint32_t          alive_count;
    uint32_t         *free_stack;
    uint32_t          free_count;
    uint32_t          free_cap;
} iui_shaders_pool_t;

typedef struct {
    bool           alive;
    uint16_t       generation;
    uint32_t       owner_scope;
    uint32_t       scope_next;
    iui_sig_t      active_sig;
    iui_frame_cb_t cb;
    void          *ud;
} iui_frame_sub_rec_t;

typedef struct {
    iui_frame_sub_rec_t *items;
    uint32_t             count;
    uint32_t             cap;
    uint32_t             alive_count;
    uint32_t            *free_stack;
    uint32_t             free_count;
    uint32_t             free_cap;
    double               last_ms;
    double               time_sec;
    double               dt_sec;
    bool                 clock_inited;
} iui_frame_subs_pool_t;

/* Scope-Owned Post-Layout Geometry Observers */
typedef struct {
    bool            alive;
    uint16_t        generation;
    uint32_t        owner_scope;
    uint32_t        scope_next;
    iui_node_t      node;
    iui_layout_cb_t cb;
    void           *ud;
    iui_rect_t      last_rect;
    bool            has_fired;
} iui_layout_obs_rec_t;

typedef struct {
    iui_layout_obs_rec_t *items;
    uint32_t              count;
    uint32_t              cap;
    uint32_t              alive_count;
    uint32_t             *free_stack;
    uint32_t              free_count;
    uint32_t              free_cap;
} iui_layout_obs_pool_t;

/* ==================== Master Context Structure ==================== */

struct iui_ctx {
    iui_alloc_t          alloc;
    iui_backend_vtable_t backend;
    bool                 has_backend;

    /* Core SoA Pools */
    iui_nodes_soa_t      nodes;
    iui_wins_soa_t       wins;
    iui_scopes_soa_t     scopes;
    iui_sigs_soa_t       sigs;
    iui_effs_soa_t       effs;
    iui_timers_soa_t     timers;
    iui_anims_soa_t       anims;
    iui_docs_pool_t       docs;
    iui_shaders_pool_t    shaders;
    iui_frame_subs_pool_t frame_subs;

    /* Pooled Cleanups, Context KVs, Event Listeners */
    iui_cleanup_rec_t   *cleanups;
    uint32_t             cleanup_count;
    uint32_t             cleanup_cap;
    uint32_t            *cleanup_free;
    uint32_t             cleanup_free_count;
    uint32_t             cleanup_free_cap;

    iui_ctx_kv_t        *kvs;
    uint32_t             kv_count;
    uint32_t             kv_cap;
    uint32_t            *kv_free;
    uint32_t             kv_free_count;
    uint32_t             kv_free_cap;

    iui_ev_listener_t   *listeners;
    uint32_t             listener_count;
    uint32_t             listener_cap;
    uint32_t            *listener_free;
    uint32_t             listener_free_count;
    uint32_t             listener_free_cap;
    uint32_t             next_listener_id;

    /* Reactive Runtime State */
    iui_scope_t          root_scope;
    iui_scope_t         *scope_stack;
    uint32_t             scope_stack_len;
    uint32_t             scope_stack_cap;

    uint32_t            *obs_stack; /* raw sig handle, or IUI_OBS_EFFECT | eff_idx */
    uint32_t             obs_stack_len;
    uint32_t             obs_stack_cap;

    uint32_t            *pending_effs;
    uint32_t             pending_effs_len;
    uint32_t             pending_effs_cap;

    uint32_t             batch_depth;
    uint32_t             untrack_depth;
    bool                 flushing;

    /* Theme & Tokens (Atomic Idempotent Engine) */
    iui_theme_t          theme;
    iui_tokens_t         tokens;
    iui_theme_preset_t   theme_preset;
    iui_theme_preset_t   pending_preset;
    iui_theme_loader_fn  theme_loader;
    void                *theme_loader_ud;
    iui_sig_t            theme_ver_sig;
    iui_sig_t            theme_dark_sig;
    bool                 in_frame;
    bool                 pending_theme_change;
    bool                 pending_theme_layout_dirty;
    bool                 pending_dark;
    float                pending_base_font;
    float                pending_zoom;
    float                pending_corner_radius;

    /* Layout Engine State */
    iui_measure_text_fn    measure_text;
    iui_measure_text_w_fn  measure_text_w;
    iui_measure_advance_fn measure_advance;
    void                  *measure_text_ud;
    iui_layout_stats_t    layout_stats;
    uint32_t              bp_scope_count;
    uint32_t              active_scroll_anims;
    iui_layout_obs_pool_t layout_obs;
    bool                  in_layout_obs_notify;

    /* Event / Focus / Pointer / Drag State */
    iui_node_t          *hover_chain;
    uint32_t             hover_chain_len;
    uint32_t             hover_chain_cap;
    float                hover_x;
    float                hover_y;
    bool                 has_hover_pos;
    iui_node_t           pointer_capture;
    iui_node_t           press_target;
    uint8_t              press_button;
    bool                 insp_suppressed_press;
    float                press_x;
    float                press_y;
    iui_node_t           last_click_target;
    uint64_t             last_click_ms;
    float                last_click_x;
    float                last_click_y;
    uint8_t              click_streak;

    bool                 drag_candidate;
    bool                 drag_active;
    iui_node_t           drag_source;
    iui_node_t           drag_over;
    uint64_t             drag_type;
    void                *drag_payload;

    iui_node_t           focus_node;
    iui_node_t           focus_anchor_node;
    bool                 keyboard_mode;
    bool                 key_entered_kb_mode;
    iui_focus_trap_t    *focus_traps;
    uint32_t             focus_trap_len;
    uint32_t             focus_trap_cap;

    /* Selectable static/rich text drag-highlight state */
    iui_node_t           active_text_sel_node;
    bool                 text_sel_dragging;

    /* Interactive scrollbar hover/drag + anti-scroll-hijack latching */
    iui_node_t           sb_hover_node;
    bool                 sb_hover_horiz;
    iui_node_t           sb_drag_node;
    bool                 sb_drag_horiz;
    float                sb_drag_grab_px;
    iui_node_t           last_wheel_node;
    uint64_t             last_wheel_ms;

    /* Single-touch drag, tap discrimination, axis lock, fling & inertial momentum (0 heap allocs) */
    bool                 touch_active;
    int32_t              touch_id;
    iui_win_t            touch_win;
    float                touch_start_x;
    float                touch_start_y;
    float                touch_last_x;
    float                touch_last_y;
    uint64_t             touch_last_ms;
    bool                 touch_is_scrolling;
    uint8_t              touch_axis_lock;        /* 0 = none, 1 = x, 2 = y */
    bool                 touch_stopped_momentum;
    iui_touch_sample_t   touch_samples[12];
    uint8_t              touch_sample_head;
    uint8_t              touch_sample_count;

    bool                 touch_mom_active;
    iui_win_t            touch_mom_win;
    float                touch_mom_x;
    float                touch_mom_y;
    float                touch_mom_vx;           /* px/sec scroll delta direction */
    float                touch_mom_vy;

    /* Async & Timers */
    uint64_t             now_ms;
    iui_async_item_t    *async_q;
    uint32_t             async_head;
    uint32_t             async_count;
    uint32_t             async_cap;
    iui_wake_fn          wake_fn;
    void                *wake_ud;
    iui_lock_fn          lock_fn;
    iui_lock_fn          unlock_fn;
    void                *lock_ud;

    /* Motion & Runtime GPU Capability Tiering */
    bool                 calm_motion;
    iui_gpu_tier_t       gpu_tier;
    iui_sig_t            gpu_tier_sig;

    /* Dynamic Resolution Scaling (DRS) for IUI_SHADER_CANVAS */
    float                shader_render_scale;
    bool                 drs_enabled;
    float                drs_target_ms;
    float                drs_min_scale;
    float                drs_ema_ms;
    uint16_t             drs_slow_streak;
    uint16_t             drs_fast_streak;

    /* Lazily-initialized Built-in Route History Stack */
    bool                 history_inited;
    iui_history_t        history;

    /* Persistent A11y Incremental Change Log (bounded ring buffer, max 4096 entries) */
    iui_a11y_change_t   *a11y_changes;
    uint32_t             a11y_change_head;
    uint32_t             a11y_change_count;
    uint32_t             a11y_change_cap;
    bool                 a11y_change_overflow;

    /* Builder Stack State */
    iui_node_t          *build_stack;
    uint32_t             build_stack_len;
    uint32_t             build_stack_cap;
    iui_node_t           build_last;

    iui_sig_t            sw_key_sig;
    iui_switch_case_t   *sw_cases;
    uint32_t             sw_case_count;
    uint32_t             sw_case_cap;

    /* Reusable scratch index stack for iterative traversal */
    uint32_t            *scratch_u32;
    uint32_t             scratch_u32_cap;

    /* Portable fallback clipboard, registered Element Inspector & host pointer intercept */
    iui_str_buf_t            clipboard_buf;
    void                    *inspector_ptr;
    iui_pointer_intercept_fn pointer_intercept_fn;
    void                    *pointer_intercept_ud;

    /* Per-layer active overlay counts for strict single-layer Escape dismissal hierarchy */
    uint16_t             overlay_open[IUI_OVL_COUNT];

    /* Optional causal trace ring buffer (0 overhead when disabled) */
    bool                 trace_enabled;
    iui_trace_ev_t      *trace_ring;
    uint32_t             trace_cap;
    uint32_t             trace_head;
    uint32_t             trace_count;
    uint64_t             trace_total;

    /* Scratch ring buffers for API-compatible iui_node_get_layout / iui_node_get_style */
    iui_layout_in_t      layout_scratch[4];
    uint8_t              layout_scratch_cursor;
    iui_style_t          style_scratch[4];
    uint8_t              style_scratch_cursor;
};

/* ==================== Internal Cross-Module Helpers ==================== */

static inline bool iui_node_resolve(const iui_ctx_t *ctx, iui_node_t h, uint32_t *out_idx) {
    if (!ctx || h.raw == 0u) return false;
    uint32_t idx = iui_handle_idx(h.raw);
    if (idx >= ctx->nodes.count || !ctx->nodes.alive[idx]) return false;
    if (ctx->nodes.generation[idx] != iui_handle_gen(h.raw)) return false;
    if (out_idx) *out_idx = idx;
    return true;
}

static inline iui_node_t iui_node_from_idx(const iui_ctx_t *ctx, uint32_t idx) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx]) return IUI_NODE_NULL;
    iui_node_t h = { iui_handle_make(idx, ctx->nodes.generation[idx]) };
    return h;
}

static inline bool iui_win_resolve(const iui_ctx_t *ctx, iui_win_t h, uint32_t *out_idx) {
    if (!ctx || h.raw == 0u) return false;
    uint32_t idx = iui_handle_idx(h.raw);
    if (idx >= ctx->wins.count || !ctx->wins.alive[idx]) return false;
    if (ctx->wins.generation[idx] != iui_handle_gen(h.raw)) return false;
    if (out_idx) *out_idx = idx;
    return true;
}

static inline bool iui_scope_resolve(const iui_ctx_t *ctx, iui_scope_t h, uint32_t *out_idx) {
    if (!ctx || h.raw == 0u) return false;
    uint32_t idx = iui_handle_idx(h.raw);
    if (idx >= ctx->scopes.count || !ctx->scopes.alive[idx]) return false;
    if (ctx->scopes.generation[idx] != iui_handle_gen(h.raw)) return false;
    if (out_idx) *out_idx = idx;
    return true;
}

static inline bool iui_sig_resolve(const iui_ctx_t *ctx, iui_sig_t h, uint32_t *out_idx) {
    if (!ctx || h.raw == 0u) return false;
    uint32_t idx = iui_handle_idx(h.raw);
    if (idx >= ctx->sigs.count || !ctx->sigs.alive[idx]) return false;
    if (ctx->sigs.generation[idx] != iui_handle_gen(h.raw)) return false;
    if (out_idx) *out_idx = idx;
    return true;
}

static inline bool iui_eff_resolve(const iui_ctx_t *ctx, iui_effect_t h, uint32_t *out_idx) {
    if (!ctx || h.raw == 0u) return false;
    uint32_t idx = iui_handle_idx(h.raw);
    if (idx >= ctx->effs.count || !ctx->effs.alive[idx]) return false;
    if (ctx->effs.generation[idx] != iui_handle_gen(h.raw)) return false;
    if (out_idx) *out_idx = idx;
    return true;
}

/* ==================== Hot/Cold Side-Pool Accessors ==================== */

static inline const iui_node_content_t *iui_node_content_ro(const iui_ctx_t *ctx, uint32_t idx) {
    uint32_t cidx = ctx->nodes.content_idx[idx];
    return (cidx != IUI_INVALID_IDX) ? &ctx->nodes.content_pool[cidx] : NULL;
}

static inline iui_node_content_t *iui_node_content_mut_if(iui_ctx_t *ctx, uint32_t idx) {
    uint32_t cidx = ctx->nodes.content_idx[idx];
    return (cidx != IUI_INVALID_IDX) ? &ctx->nodes.content_pool[cidx] : NULL;
}

static inline const char *iui_node_text_ro(const iui_ctx_t *ctx, uint32_t idx) {
    const iui_node_content_t *c = iui_node_content_ro(ctx, idx);
    return (c && c->text) ? c->text : NULL;
}

static inline const iui_node_a11y_t *iui_node_a11y_ro(const iui_ctx_t *ctx, uint32_t idx) {
    uint32_t aidx = ctx->nodes.a11y_idx[idx];
    return (aidx != IUI_INVALID_IDX) ? &ctx->nodes.a11y_pool[aidx] : NULL;
}

static inline iui_node_a11y_t *iui_node_a11y_mut_if(iui_ctx_t *ctx, uint32_t idx) {
    uint32_t aidx = ctx->nodes.a11y_idx[idx];
    return (aidx != IUI_INVALID_IDX) ? &ctx->nodes.a11y_pool[aidx] : NULL;
}

static inline iui_a11y_role_t iui_node_a11y_role(const iui_ctx_t *ctx, uint32_t idx) {
    uint32_t aidx = ctx->nodes.a11y_idx[idx];
    if (aidx != IUI_INVALID_IDX) return ctx->nodes.a11y_pool[aidx].role;
    iui_node_kind_t k = ctx->nodes.kind[idx];
    if (k == IUI_NODE_TEXT)  return IUI_A11Y_ROLE_TEXT;
    if (k == IUI_NODE_IMAGE) return IUI_A11Y_ROLE_IMAGE;
    return IUI_A11Y_ROLE_NONE;
}

static inline uint32_t iui_node_a11y_states(const iui_ctx_t *ctx, uint32_t idx) {
    uint32_t aidx = ctx->nodes.a11y_idx[idx];
    return (aidx != IUI_INVALID_IDX) ? ctx->nodes.a11y_pool[aidx].states : 0u;
}

static inline const char *iui_node_a11y_label_ro(const iui_ctx_t *ctx, uint32_t idx) {
    uint32_t aidx = ctx->nodes.a11y_idx[idx];
    return (aidx != IUI_INVALID_IDX) ? ctx->nodes.a11y_pool[aidx].label : NULL;
}

static inline const iui_style_ext_t *iui_node_style_ext_ro(const iui_ctx_t *ctx, uint32_t idx) {
    uint32_t sidx = ctx->nodes.style_ext_idx[idx];
    return (sidx != IUI_INVALID_IDX) ? &ctx->nodes.style_ext_pool[sidx] : NULL;
}

static inline iui_style_ext_t *iui_node_style_ext_mut_if(iui_ctx_t *ctx, uint32_t idx) {
    uint32_t sidx = ctx->nodes.style_ext_idx[idx];
    return (sidx != IUI_INVALID_IDX) ? &ctx->nodes.style_ext_pool[sidx] : NULL;
}

static inline bool iui_node_has_transform(const iui_ctx_t *ctx, uint32_t idx) {
    const iui_style_ext_t *ext = iui_node_style_ext_ro(ctx, idx);
    return ext != NULL && ext->has_transform;
}

static inline iui_len_t iui_lh_len(float val, uint8_t unit) {
    iui_len_t l = { (iui_len_unit_t)unit, val, 0.0f, 0u };
    return l;
}

static inline void iui_lh_set_w(iui_layout_hot_t *lh, iui_len_t l) {
    lh->width_val = l.val; lh->width_u = (uint8_t)l.unit;
}

static inline void iui_lh_set_h(iui_layout_hot_t *lh, iui_len_t l) {
    lh->height_val = l.val; lh->height_u = (uint8_t)l.unit;
}

static inline void iui_lh_set_pad(iui_layout_hot_t *lh, iui_edges_t e) {
    lh->pad_t = e.top.val;    lh->pad_t_u = (uint8_t)e.top.unit;
    lh->pad_r = e.right.val;  lh->pad_r_u = (uint8_t)e.right.unit;
    lh->pad_b = e.bottom.val; lh->pad_b_u = (uint8_t)e.bottom.unit;
    lh->pad_l = e.left.val;   lh->pad_l_u = (uint8_t)e.left.unit;
}

static inline iui_edges_t iui_lh_pad(const iui_layout_hot_t *lh) {
    iui_edges_t e = {
        iui_lh_len(lh->pad_t, lh->pad_t_u),
        iui_lh_len(lh->pad_r, lh->pad_r_u),
        iui_lh_len(lh->pad_b, lh->pad_b_u),
        iui_lh_len(lh->pad_l, lh->pad_l_u),
    };
    return e;
}

static inline iui_len_t iui_lh_width(const iui_layout_hot_t *lh)  { return iui_lh_len(lh->width_val, lh->width_u); }
static inline iui_len_t iui_lh_height(const iui_layout_hot_t *lh) { return iui_lh_len(lh->height_val, lh->height_u); }
static inline iui_len_t iui_lh_gap_x(const iui_layout_hot_t *lh)  { return iui_lh_len(lh->gap_x_val, lh->gap_x_u); }
static inline iui_len_t iui_lh_gap_y(const iui_layout_hot_t *lh)  { return iui_lh_len(lh->gap_y_val, lh->gap_y_u); }

static inline iui_radii_t iui_node_radii(const iui_ctx_t *ctx, uint32_t idx) {
    const iui_style_hot_t *sh = &ctx->nodes.style_hot[idx];
    if (sh->flags & IUI_SH_CUSTOM_RADII) {
        uint32_t sidx = ctx->nodes.style_ext_idx[idx];
        if (sidx != IUI_INVALID_IDX) return ctx->nodes.style_ext_pool[sidx].radius;
    }
    return iui_radii_all(sh->radius_all);
}

static inline iui_rgba_t iui_node_border_color_raw(const iui_ctx_t *ctx, uint32_t idx) {
    const iui_style_hot_t *sh = &ctx->nodes.style_hot[idx];
    if (sh->flags & IUI_SH_BORDER_COLOR) {
        uint32_t sidx = ctx->nodes.style_ext_idx[idx];
        if (sidx != IUI_INVALID_IDX) return ctx->nodes.style_ext_pool[sidx].border_color;
    }
    return iui_rgba(0.0f, 0.0f, 0.0f, 0.0f);
}

static inline const iui_layout_ext_t *iui_node_layout_ext_ro(const iui_ctx_t *ctx, uint32_t idx) {
    uint32_t lidx = ctx->nodes.layout_ext_idx[idx];
    return (lidx != IUI_INVALID_IDX) ? &ctx->nodes.layout_ext_pool[lidx] : NULL;
}

static inline iui_layout_ext_t *iui_node_layout_ext_mut_if(iui_ctx_t *ctx, uint32_t idx) {
    uint32_t lidx = ctx->nodes.layout_ext_idx[idx];
    return (lidx != IUI_INVALID_IDX) ? &ctx->nodes.layout_ext_pool[lidx] : NULL;
}

static inline const iui_grid_data_t *iui_node_grid_ro(const iui_ctx_t *ctx, uint32_t idx) {
    const iui_layout_ext_t *lx = iui_node_layout_ext_ro(ctx, idx);
    return (lx && lx->grid_pool_idx != IUI_INVALID_IDX) ? &ctx->nodes.grid_pool[lx->grid_pool_idx] : NULL;
}

static inline const iui_node_meta_t *iui_node_meta_ro(const iui_ctx_t *ctx, uint32_t idx) {
    uint32_t midx = ctx->nodes.meta_idx[idx];
    return (midx != IUI_INVALID_IDX) ? &ctx->nodes.meta_pool[midx] : NULL;
}

float    iui_node_bp_width_idx(const iui_ctx_t *ctx, uint32_t idx);
bool     iui_node_is_display_hidden(const iui_ctx_t *ctx, uint32_t idx);

static inline iui_bp_t iui_node_cur_bp(const iui_ctx_t *ctx, uint32_t idx) {
    if (!ctx) return IUI_BP_XL;
    return iui_breakpoint(&ctx->tokens, iui_node_bp_width_idx(ctx, idx));
}

static inline bool iui_node_bp_hidden_at(const iui_layout_hot_t *lh, iui_bp_t cur_bp) {
    if (!lh) return false;
    if (lh->show_from_bp > 0u && (uint32_t)cur_bp < (uint32_t)(lh->show_from_bp - 1u)) return true;
    if (lh->show_until_bp > 0u && (uint32_t)cur_bp > (uint32_t)(lh->show_until_bp - 1u)) return true;
    return false;
}

static inline bool iui_node_bp_hidden(const iui_ctx_t *ctx, uint32_t idx) {
    const iui_layout_hot_t *lh = &ctx->nodes.layout_hot[idx];
    if (lh->show_from_bp == 0u && lh->show_until_bp == 0u) return false;
    return iui_node_bp_hidden_at(lh, iui_node_cur_bp(ctx, idx));
}

static inline uint8_t iui_layout_eff_dir(const iui_layout_hot_t *lh, iui_bp_t cur_bp) {
    uint8_t d = lh->dir;
    if (lh->stack_below_bp > 0u && (uint32_t)cur_bp < (uint32_t)(lh->stack_below_bp - 1u)) {
        if (d == (uint8_t)IUI_DIR_ROW)     return (uint8_t)IUI_DIR_COL;
        if (d == (uint8_t)IUI_DIR_ROW_REV) return (uint8_t)IUI_DIR_COL_REV;
    }
    return d;
}

iui_node_content_t *iui_node_content_ensure(iui_ctx_t *ctx, uint32_t idx);
void                iui_node_content_release(iui_ctx_t *ctx, uint32_t idx);
iui_node_a11y_t    *iui_node_a11y_ensure(iui_ctx_t *ctx, uint32_t idx);
void                iui_node_a11y_release(iui_ctx_t *ctx, uint32_t idx);
iui_style_ext_t    *iui_node_style_ext_ensure(iui_ctx_t *ctx, uint32_t idx);
void                iui_node_style_ext_release(iui_ctx_t *ctx, uint32_t idx);
iui_layout_ext_t   *iui_node_layout_ext_ensure(iui_ctx_t *ctx, uint32_t idx);
void                iui_node_layout_ext_release(iui_ctx_t *ctx, uint32_t idx);
iui_grid_data_t    *iui_node_grid_ensure(iui_ctx_t *ctx, uint32_t idx);
void                iui_node_grid_release(iui_ctx_t *ctx, uint32_t idx);
iui_node_meta_t    *iui_node_meta_ensure(iui_ctx_t *ctx, uint32_t idx);
void                iui_node_meta_release(iui_ctx_t *ctx, uint32_t idx);

/* Internal module init/shutdown/cleanup hooks */
void  iui_signal_init_ctx(iui_ctx_t *ctx);
void  iui_signal_shutdown_ctx(iui_ctx_t *ctx);
void  iui_signal_register_node(iui_ctx_t *ctx, uint32_t node_idx);
void  iui_signal_unregister_node(iui_ctx_t *ctx, uint32_t node_idx);
void  iui_signal_attach_owned_scope(iui_ctx_t *ctx, iui_node_t node, iui_scope_t scope);
void  iui_sig_dispose(iui_ctx_t *ctx, iui_sig_t sig);
void  iui_memo_ensure_fresh(iui_ctx_t *ctx, uint32_t idx);

static inline float iui_node_dpi_scale(const iui_ctx_t *ctx, iui_node_t node) {
    if (!ctx) return 1.0f;
    if (!iui_node_is_null(node)) {
        iui_win_t win = iui_node_window(ctx, node);
        if (!iui_win_is_null(win)) {
            float sc = iui_win_dpi_scale(ctx, win);
            if (sc >= 0.5f) return sc;
        }
    }
    for (uint32_t i = 0u; i < ctx->wins.count; i++) {
        if (ctx->wins.alive[i] && ctx->wins.dpi_scale[i] >= 0.5f) {
            return ctx->wins.dpi_scale[i];
        }
    }
    return 1.0f;
}

static inline float iui_snap_phys_px(float logical_px, float dpi_scale) {
    return (dpi_scale >= 0.5f) ? (roundf(logical_px * dpi_scale) / dpi_scale) : logical_px;
}

/* Overflow-safe geometric uint32_t capacity doubling */
static inline uint32_t iui_next_cap_u32(uint32_t cur, uint32_t min_cap, uint32_t initial, uint32_t max_cap) {
    if (min_cap > max_cap) return 0u;
    uint32_t ncap = cur ? cur : initial;
    if (ncap < min_cap) {
        while (ncap < min_cap) {
            if (ncap > max_cap / 2u) { ncap = max_cap; break; }
            ncap *= 2u;
        }
    } else if (cur > 0u) {
        if (cur >= max_cap) return 0u;
        ncap = (cur > max_cap / 2u) ? max_cap : (cur * 2u);
    }
    return (ncap >= min_cap && ncap <= max_cap) ? ncap : 0u;
}

void  iui_async_init_ctx(iui_ctx_t *ctx);
void  iui_async_shutdown_ctx(iui_ctx_t *ctx);
void  iui_async_cancel_scope_timers(iui_ctx_t *ctx, uint32_t scope_idx);

void  iui_anim_init_ctx(iui_ctx_t *ctx);
void  iui_anim_shutdown_ctx(iui_ctx_t *ctx);
void  iui_anim_cancel_for_node(iui_ctx_t *ctx, iui_node_t node);

void  iui_event_shutdown_ctx(iui_ctx_t *ctx);
void  iui_event_on_node_destroyed(iui_ctx_t *ctx, uint32_t node_idx, iui_node_t handle, iui_node_t parent_hint);
void  iui_event_cancel_scope_listeners(iui_ctx_t *ctx, uint32_t scope_idx);
bool  iui_touch_momentum_tick(iui_ctx_t *ctx, float dt_sec);
void  iui_touch_cancel_momentum(iui_ctx_t *ctx);
bool  iui_node_is_tactile(const iui_ctx_t *ctx, uint32_t node_idx);
bool  iui_node_is_text_selectable(const iui_ctx_t *ctx, uint32_t idx);
bool  iui_node_is_effectively_visible(const iui_ctx_t *ctx, iui_node_t node);
void  iui_focus_enter_keyboard_mode(iui_ctx_t *ctx);
void  iui_event_collect_focusables(const iui_ctx_t *ctx, uint32_t root_idx, bool respect_roving,
                                   iui_node_t **list, uint32_t *count, uint32_t *cap);
void  iui_focus_trap_pop_node(iui_ctx_t *ctx, iui_node_t modal_root, bool restore);
void  iui_virtual_list_set_selected(iui_ctx_t *ctx, iui_virtual_list_t *vl, int32_t sel_idx);

void  iui_a11y_push_change(iui_ctx_t *ctx, iui_a11y_change_kind_t kind,
                           iui_node_t node, iui_node_t parent,
                           iui_a11y_role_t role, uint32_t states);
void  iui_a11y_free_node_strings(iui_ctx_t *ctx, uint32_t node_idx);
void  iui_a11y_shutdown_ctx(iui_ctx_t *ctx);

/* Zero-layout-cost scroll offset application, 144Hz smooth scroll tick & scrollbar geometry */
bool       iui_scroll_apply_offset(iui_ctx_t *ctx, uint32_t idx, float nx, float ny, bool sync_target);
bool       iui_scroll_tick_all(iui_ctx_t *ctx, float dt_sec);
bool       iui_sb_compute_geom(const iui_ctx_t *ctx, uint32_t idx, bool horiz,
                               iui_rect_t *out_track, iui_rect_t *out_thumb);
iui_vec2_t iui_layout_measure_text_node(const iui_ctx_t *ctx, uint32_t idx, float max_w);
float      iui_measure_str_px_w(const iui_ctx_t *ctx, const char *s, size_t len,
                                float font_px, bool mono, uint8_t weight);
float      iui_measure_advance_px(const iui_ctx_t *ctx, const char *s, size_t len,
                                  float font_px, bool mono);
bool       iui_text_node_is_truncated(const iui_ctx_t *ctx, uint32_t idx);
void       iui_tooltip_show_for(iui_tooltip_mgr_t *mgr, iui_node_t target, const char *text);
void       iui_tooltip_hide_for(iui_tooltip_mgr_t *mgr, iui_node_t target);
void       iui_ellipsis_wire_tooltip(iui_ctx_t *ctx, iui_node_t node);
bool       iui_inspector_should_intercept(const iui_ctx_t *ctx, iui_node_t target);

void  iui_theme_init_ctx(iui_ctx_t *ctx);
void  iui_win_sync_breakpoints(iui_ctx_t *ctx);

void  iui_doc_init_ctx(iui_ctx_t *ctx);
void  iui_doc_shutdown_ctx(iui_ctx_t *ctx);

void  iui_shader_init_ctx(iui_ctx_t *ctx);
void  iui_shader_shutdown_ctx(iui_ctx_t *ctx);
void  iui_shader_cancel_scope_frames(iui_ctx_t *ctx, uint32_t scope_idx);

void  iui_layout_cancel_scope_obs(iui_ctx_t *ctx, uint32_t scope_idx);
void  iui_layout_cancel_node_obs(iui_ctx_t *ctx, iui_node_t node);
void  iui_layout_shutdown_ctx(iui_ctx_t *ctx);

void  iui_trace_record(iui_ctx_t *ctx, iui_trace_kind_t kind, uint32_t handle_raw,
                       uint32_t a, uint32_t b, uint64_t c);
void  iui_trace_shutdown_ctx(iui_ctx_t *ctx);

char *iui_strdup_alloc(const iui_alloc_t *a, const char *s);
char *iui_strndup_alloc(const iui_alloc_t *a, const char *s, size_t len);
bool  iui_u32_vec_push(const iui_alloc_t *a, iui_u32_vec_t *v, uint32_t val);
void  iui_u32_vec_remove_swap(iui_u32_vec_t *v, uint32_t val);

#endif /* IGNITE_UI_INTERNAL_H */
