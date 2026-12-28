#ifndef IGNI_INTERNAL_H
#define IGNI_INTERNAL_H

#include "igni/igni.h"

#include <math.h>

/* ==================== Shared Internal Constants ==================== */

#define IG_INVALID_IDX  0xFFFFFFFFu
#define IG_OBS_EFFECT   0x80000000u  /* high bit tags observer handle as ig_effect_t vs ig_sig_t memo */

/* ==================== Hot/Cold Split Node Payloads ==================== */

#define IG_LH_WRAP          (1u << 0)
#define IG_LH_FLIP_CLAMP    (1u << 1)
#define IG_LH_SCROLL_X      (1u << 2)
#define IG_LH_SCROLL_Y      (1u << 3)
#define IG_LH_CLIP_OVERFLOW (1u << 4)
#define IG_LH_AUTO_GUTTER   (1u << 5)
#define IG_LH_BP_SCOPE      (1u << 6)
#define IG_LH_PORTAL_ROOT   (1u << 7)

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
    uint8_t     width_u;         /* ig_len_unit_t */
    uint8_t     height_u;        /* ig_len_unit_t */
    uint8_t     gap_x_u;
    uint8_t     gap_y_u;
    uint8_t     pad_t_u;
    uint8_t     pad_r_u;
    uint8_t     pad_b_u;
    uint8_t     pad_l_u;
    uint8_t     display;         /* ig_display_t */
    uint8_t     dir;             /* ig_flex_dir_t */
    uint8_t     justify;         /* ig_align_t */
    uint8_t     align_items;     /* ig_align_t */
    uint8_t     align_self;      /* ig_align_t */
    uint8_t     align_content;   /* ig_align_t */
    uint8_t     pos;             /* ig_pos_mode_t */
    uint8_t     flags;           /* IG_LH_* bitmask */
    uint8_t     grid_col_start;  /* 0 = auto, 1-based */
    uint8_t     grid_row_start;  /* 0 = auto, 1-based */
    uint8_t     grid_col_span;   /* 0 or 1 = 1 */
    uint8_t     grid_row_span;   /* 0 or 1 = 1 */
    uint8_t     show_from_bp;    /* 0 = any; 1+bp = show when cur_bp >= bp */
    uint8_t     show_until_bp;   /* 0 = any; 1+bp = show when cur_bp <= bp */
    uint8_t     stack_below_bp;  /* 0 = never; 1+bp = flip ROW->COL when cur_bp < bp */
    uint8_t     _pad;
} ig_layout_hot_t;
_Static_assert(sizeof(ig_layout_hot_t) == 64u, "ig_layout_hot_t must remain 64 bytes (1 cache line)");

#define IG_ANCHOR_F_AUTO_SCROLL (1u << 0)
#define IG_ANCHOR_F_NO_GUTTER   (1u << 1)
#define IG_ANCHOR_F_POPOVER     (1u << 2)

/* Cold layout extensions (allocated ONLY when margin/min/max/flex_basis/inset/anchor/grid/bp_scope/aspect_ratio used) */
typedef struct {
    ig_len_t   flex_basis;
    ig_len_t   min_w;
    ig_len_t   max_w;
    ig_len_t   min_h;
    ig_len_t   max_h;
    ig_edges_t margin;
    ig_edges_t inset;            /* top/right/bottom/left insets for ABSOLUTE & STICKY */
    float      aspect_ratio;     /* optional width/height ratio (0 = off) */
    ig_len_t   inset_x;
    ig_len_t   inset_y;
    ig_node_t  anchor;
    ig_rect_t  last_anchor_rect; /* snapshot of anchor's last valid rect if anchor unmounts */
    float       anchor_offset_px;
    float       bp_scope_w;      /* > 0 = subtree breakpoint width override in px */
    uint8_t     anchor_side;     /* ig_side_t */
    uint8_t     anchor_align;    /* ig_align_t */
    bool        has_last_anchor_rect;
    uint8_t     anchor_flags;    /* IG_ANCHOR_F_* */
    uint32_t    grid_pool_idx;   /* IG_INVALID_IDX unless grid tracks defined */
} ig_layout_ext_t;

/* Cold CSS Grid track definition pool (allocated ONLY for grid containers) */
typedef struct {
    uint8_t          grid_col_count;
    uint8_t          grid_row_count;
    bool             grid_auto_fit;
    ig_grid_track_t grid_auto_fit_track;
    ig_grid_track_t grid_cols[IG_GRID_MAX_TRACKS];
    ig_grid_track_t grid_rows[IG_GRID_MAX_TRACKS];
} ig_grid_data_t;

#define IG_SH_FOCUS_RING    (1u << 0)
#define IG_SH_CUSTOM_RADII  (1u << 1)
#define IG_SH_BORDER_COLOR  (1u << 2)
#define IG_SH_TACTILE_SHEEN (1u << 3)
#define IG_SH_HOVER_REVEAL  (1u << 4)
#define IG_SH_INTERACTIVE   (1u << 5)

/* Compact cache-hot visual style (EXACTLY 40 bytes vs 264 bytes before!) */
typedef struct {
    ig_rgba_t  bg_color;
    float       border_w;
    float       radius_all;         /* uniform radius when !(flags & IG_SH_CUSTOM_RADII) */
    float       opacity;            /* 0..1, default 1.0f */
    int16_t     z_index;
    uint8_t     bg_kind;            /* ig_bg_kind_t */
    uint8_t     bg_tok;             /* ig_color_tok_t */
    uint8_t     border_tok;         /* ig_color_tok_t */
    uint8_t     elev;               /* ig_elev_t */
    uint8_t     pointer_events;     /* ig_pointer_events_t */
    uint8_t     cursor;             /* ig_cursor_t */
    uint8_t     flags;              /* IG_SH_* bitmask */
    uint8_t     inner_rim_q;        /* quantized 0..255 -> 0.0..1.0 curved inner top specular rim */
} ig_style_hot_t;
_Static_assert(sizeof(ig_style_hot_t) == 40u, "ig_style_hot_t must remain 40 bytes");

/* Cold extended style pool (gradients, shadows, transforms, blur, paint modulation, custom border/radii) */
typedef struct {
    ig_rgba_t      border_color;
    ig_radii_t     radius;
    float           grad_angle_deg;
    uint8_t         grad_stop_count;
    ig_grad_stop_t grad_stops[4];
    ig_shadow_t    shadow;
    bool            has_transform;
    ig_affine2d_t  transform;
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
    bool            has_accent_override;
    ig_rgba_t       accent_override;
} ig_style_ext_t;

/* Cold optional node metadata (user_id, drag_type, drag_payload — 0 B for plain nodes!) */
typedef struct {
    uint64_t user_id;
    uint64_t drag_type;
    void    *drag_payload;
} ig_node_meta_t;

/* ==================== Internal Per-Node Auxiliary Records ==================== */

typedef struct {
    char            *text;
    uint32_t         text_len;
    uint32_t         text_cap;
    ig_type_role_t  type_role;
    ig_color_tok_t  fg_tok;
    ig_rgba_t       fg_color;
    bool             has_fg_color;
    bool                wrap;
    bool                monospace;
    bool                selectable;
    bool                non_selectable;
    bool                fixed_box;
    ig_text_overflow_t overflow;
    uint16_t            max_lines;
    uint8_t             text_align;
    uint8_t             text_dyn_flags; /* IG_TEXT_DYN_BOUND | IG_TEXT_DYN_RUNTIME */
    bool                is_truncated;
    bool                ellipsis_tip_wired;
    bool                needs_prewrap;
    bool                prewrap_valid;
    uint32_t            sel_anchor;
    uint32_t            sel_cursor;
    float               prewrap_measured_w;
    float               prewrap_rem_px;

    ig_text_span_t  *spans;
    uint32_t          span_count;
    uint32_t          span_cap;
    ig_span_click_fn span_click_fn;
    void             *span_click_ud;

    ig_icon_t       icon;
    float            icon_size_rem;

    uint32_t         image_id;
    ig_rgba_t       image_tint;
    ig_image_fit_t  image_fit;
    bool             image_dimmed;
    float            image_blur_px;
    float            image_saturation;
    bool             image_has_sat;

    ig_path_cmd_t  *path_cmds;
    uint32_t         path_count;
    uint32_t         path_cap;
    ig_rgba_t       vec_fill;
    ig_rgba_t       vec_stroke;
    float            vec_stroke_w;
    float            vec_viewbox_w; /* 0 = 1:1 logical pixels; >0 = scale path to solved rect */
    float            vec_viewbox_h;
    uint32_t         vec_path_gen;
    uint8_t          vec_stroke_mode; /* ig_stroke_mode_t: 0 = IG_STROKE_VIEWBOX, 1 = IG_STROKE_RAW_PX */
    uint8_t          vec_fill_tok;    /* optional ig_color_tok_t resolved dynamically at render-plan time */
    uint8_t          vec_stroke_tok;  /* optional ig_color_tok_t resolved dynamically at render-plan time */

    /* Cached tessellated mesh for ICON & VECTOR (translated O(V) on scroll/move, 0 Bezier work!) */
    ig_vec_vtx_t   *vec_cache_verts;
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
    ig_rgba_t       vec_cache_fill;
    ig_rgba_t       vec_cache_stroke;
    bool             vec_cache_valid;

    /* Custom GPU Shader Canvas payload (cold, allocated only on IG_NODE_SHADER) */
    ig_shader_t     shader;
    float           *shader_params;
    uint32_t         shader_param_count;
    float            shader_time_sec;
    float            shader_dt_sec;
    bool             shader_has_time;
    uint32_t         image_b_id;

    /* Extended typography overrides (cold, zero impact on existing field offsets) */
    float            letter_spacing_em;
    uint8_t          font_weight_override; /* ig_font_weight_t: 0 = AUTO, 1..4 = explicit 400..700 */
    bool             tabular_nums;
} ig_node_content_t;

typedef struct {
    ig_a11y_role_t role;
    uint32_t        states;
    char           *label;
    char           *desc;
    char           *value_str;
    char           *href;
    float           value_num;
    float           value_min;
    float           value_max;
    uint8_t         heading_level;
} ig_node_a11y_t;

typedef struct {
    bool          alive;
    uint32_t      id;
    ig_ev_type_t type;
    bool          capture;
    bool          passive;
    ig_ev_fn     fn;
    void         *ud;
    uint32_t      next;
    ig_node_t    node;
    ig_scope_t   owner_scope;
    uint32_t      scope_prev;
    uint32_t      scope_next;
} ig_ev_listener_t;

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
    ig_scope_t       *scope;
    uint32_t          *scope_prev;
    uint32_t          *scope_next;
    ig_scope_t       *owned_scope;
    uint16_t          *generation;
    uint16_t          *window_idx; /* 0xFFFFu = invalid */
    uint8_t           *alive;
    uint8_t           *dirty;
    uint8_t           *kind;       /* ig_node_kind_t */
    uint8_t           *draggable;

    /* Hot Layout / Style SoA (sub-slices of hot_slab) */
    ig_layout_hot_t  *layout_hot;
    ig_layout_out_t  *layout_out;
    ig_style_hot_t   *style_hot;

    /* Sparse Cold Side-Pool Indices (IG_INVALID_IDX = unallocated; sub-slices of hot_slab) */
    uint32_t          *ev_head;
    uint32_t          *content_idx;
    uint32_t          *a11y_idx;
    uint32_t          *style_ext_idx;
    uint32_t          *layout_ext_idx;
    uint32_t          *meta_idx;

    /* Cold Side Pools with Free-Lists (reclaimed on node destroy -> 0 leaks) */
    ig_node_content_t *content_pool;
    uint32_t            content_count;
    uint32_t            content_cap;
    uint32_t           *content_free;
    uint32_t            content_free_count;
    uint32_t            content_free_cap;

    ig_node_a11y_t    *a11y_pool;
    uint32_t            a11y_count;
    uint32_t            a11y_cap;
    uint32_t           *a11y_free;
    uint32_t            a11y_free_count;
    uint32_t            a11y_free_cap;

    ig_style_ext_t    *style_ext_pool;
    uint32_t            style_ext_count;
    uint32_t            style_ext_cap;
    uint32_t           *style_ext_free;
    uint32_t            style_ext_free_count;
    uint32_t            style_ext_free_cap;

    ig_layout_ext_t   *layout_ext_pool;
    uint32_t            layout_ext_count;
    uint32_t            layout_ext_cap;
    uint32_t           *layout_ext_free;
    uint32_t            layout_ext_free_count;
    uint32_t            layout_ext_free_cap;

    ig_grid_data_t    *grid_pool;
    uint32_t            grid_count;
    uint32_t            grid_cap;
    uint32_t           *grid_free;
    uint32_t            grid_free_count;
    uint32_t            grid_free_cap;

    ig_node_meta_t    *meta_pool;
    uint32_t            meta_count;
    uint32_t            meta_cap;
    uint32_t           *meta_free;
    uint32_t            meta_free_count;
    uint32_t            meta_free_cap;
} ig_nodes_soa_t;

#define IG_INVALID_WIN_IDX 0xFFFFu

/* Bit layout packed inside ctx->wins.is_popup[idx] (0 extra per-window arrays / 0 B overhead) */
#define IG_WIN_F_POPUP      (1u << 0)
#define IG_WIN_F_MAXIMIZED  (1u << 1)
#define IG_WIN_F_FULLSCREEN (1u << 2)
#define IG_WIN_F_HAS_SSD    (1u << 3)
#define IG_WIN_F_DEC_SHIFT  4u
#define IG_WIN_F_DEC_MASK   (3u << IG_WIN_F_DEC_SHIFT)
#define IG_WIN_F_CLOSE_REQ  (1u << 6)

typedef struct {
    uint32_t    cap;
    uint32_t    count;
    uint32_t   *free_stack;
    uint32_t    free_count;
    uint32_t    free_cap;

    uint8_t    *alive;
    uint16_t   *generation;
    ig_node_t *root;
    ig_win_t  *parent_win;
    uint8_t    *is_popup;
    ig_rect_t *anchor_rect;
    float      *w;
    float      *h;
    float       *dpi_scale;
    char       **title;
    ig_scope_t *svc_scope;
    void       **svc_toasts;
    void       **svc_tooltips;
    void       **svc_palette;
    void       **svc_menu;
    void       **svc_hints;
    void       **svc_inspector;
    ig_sig_t   *size_sig;
    ig_sig_t   *bp_sig;
} ig_wins_soa_t;

/* Reactive Scopes & Cleanups & Context KVs */
typedef struct {
    ig_cleanup_fn fn;
    void          *ud;
    uint32_t       next;
} ig_cleanup_rec_t;

typedef struct {
    ig_ctx_key_t key;
    void         *value;
    uint32_t      next;
} ig_ctx_kv_t;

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
} ig_scopes_soa_t;

/* Reactive Signals & Memos */
typedef enum {
    IG_REACT_CLEAN     = 0,
    IG_REACT_CHECK     = 1,
    IG_REACT_DIRTY     = 2,
    IG_REACT_COMPUTING = 3
} ig_react_state_t;

typedef struct {
    ig_sig_t sig;
    uint64_t  seen_ver;
} ig_dep_edge_t;

typedef struct {
    uint32_t *data;
    uint32_t  count;
    uint32_t  cap;
} ig_u32_vec_t;

typedef struct {
    ig_dep_edge_t *data;
    uint32_t        count;
    uint32_t        cap;
} ig_dep_vec_t;

typedef union {
    ig_memo_bool_fn fn_bool;
    ig_memo_i32_fn  fn_i32;
    ig_memo_f32_fn  fn_f32;
    ig_memo_rgba_fn fn_rgba;
    ig_memo_str_fn  fn_str;
    ig_memo_ptr_fn  fn_ptr;
} ig_memo_fn_u;

typedef struct {
    uint32_t          cap;
    uint32_t          count;
    uint32_t          alive_count;
    uint32_t         *free_stack;
    uint32_t          free_count;
    uint32_t          free_cap;

    uint8_t          *alive;
    uint16_t         *generation;
    ig_val_kind_t   *kind;
    uint8_t          *is_memo;
    uint8_t          *state;
    uint64_t         *version;
    uint32_t         *depth;
    uint32_t         *owner_scope;
    uint32_t         *scope_next;

    uint8_t          *val_bool;
    int32_t          *val_i32;
    float            *val_f32;
    ig_rgba_t       *val_rgba;
    ig_str_buf_t    *val_str;
    void            **val_ptr;

    ig_memo_fn_u    *memo_fn;
    void            **memo_ud;
    ig_u32_vec_t    *subs;
    ig_dep_vec_t    *deps;
} ig_sigs_soa_t;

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
    ig_effect_fn *fn;
    void         **ud;
    uint32_t      *owner_scope;
    ig_scope_t   *inner_scope;
    uint32_t      *scope_next;
    ig_dep_vec_t *deps;
} ig_effs_soa_t;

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
    ig_timer_fn  *fn;
    void         **ud;
} ig_timers_soa_t;

typedef struct {
    ig_async_fn fn;
    void        *payload;
    void        *ud;
} ig_async_item_t;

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
    ig_anim_prop_t  *prop;
    ig_node_t       *node;
    ig_sig_t        *sig;
    float            *val;
    float            *vel;
    float            *start_val;
    float            *target_val;
    ig_rgba_t       *start_rgba;
    ig_rgba_t       *target_rgba;
    uint8_t         *start_bg_tok;
    uint8_t         *target_bg_tok;
    uint8_t         *target_bg_kind;
    float            *elapsed;
    float            *duration;
    ig_ease_t       *ease;
    ig_spring_cfg_t *cfg;
} ig_anims_soa_t;

typedef struct {
    ig_node_t modal_root;
    ig_node_t restore_focus;
} ig_focus_trap_t;

typedef struct {
    float    x;
    float    y;
    uint64_t time_ms;
} ig_touch_sample_t;

typedef enum {
    IG_OVL_HINTS = 0,
    IG_OVL_INSPECTOR = 1,
    IG_OVL_PALETTE = 2,
    IG_OVL_MENU = 3,
    IG_OVL_SELECT = 4,
    IG_OVL_FIND = 5,
    IG_OVL_MODAL = 6,
    IG_OVL_DRAWER = 7,
    IG_OVL_POPOVER = 8,
    IG_OVL_COUNT = 9
} ig_overlay_layer_t;

typedef struct ig_doc_rec ig_doc_rec_t;

typedef struct {
    ig_doc_rec_t *items;
    uint32_t       count;
    uint32_t       cap;
    uint32_t       alive_count;
    uint32_t      *free_stack;
    uint32_t       free_count;
    uint32_t       free_cap;
} ig_docs_pool_t;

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
    char             *glsl450_src;
    uint64_t          spv_z_hash;
    uint32_t          spv_z_size;
    uint64_t          wgsl_z_hash;
    uint32_t          wgsl_z_size;
    uint64_t          webgl2_z_hash;
    uint32_t          webgl2_z_size;
    ig_shader_desc_t  desc;
    char              source_path[256];
    char              last_error[160];
    bool              compile_ok;
    uint32_t          frame_time_us;
} ig_shader_rec_t;

typedef struct {
    ig_shader_rec_t *items;
    uint32_t          count;
    uint32_t          cap;
    uint32_t          alive_count;
    uint32_t         *free_stack;
    uint32_t          free_count;
    uint32_t          free_cap;
} ig_shaders_pool_t;

typedef struct {
    bool           alive;
    uint16_t       generation;
    uint32_t       owner_scope;
    uint32_t       scope_next;
    ig_sig_t      active_sig;
    ig_frame_cb_t cb;
    void          *ud;
} ig_frame_sub_rec_t;

typedef struct {
    ig_frame_sub_rec_t *items;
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
} ig_frame_subs_pool_t;

/* Scope-Owned Post-Layout Geometry Observers */
typedef struct {
    bool            alive;
    uint16_t        generation;
    uint32_t        owner_scope;
    uint32_t        scope_next;
    ig_node_t      node;
    ig_layout_cb_t cb;
    void           *ud;
    ig_rect_t      last_rect;
    bool            has_fired;
} ig_layout_obs_rec_t;

typedef struct {
    ig_layout_obs_rec_t *items;
    uint32_t              count;
    uint32_t              cap;
    uint32_t              alive_count;
    uint32_t             *free_stack;
    uint32_t              free_count;
    uint32_t              free_cap;
} ig_layout_obs_pool_t;

typedef struct ig_ab_registry ig_ab_registry_t;

/* ==================== Master Context Structure ==================== */

struct ig_ctx {
    ig_alloc_t          alloc;
    bool                 has_backend;

    /* Core SoA Pools */
    ig_nodes_soa_t      nodes;
    ig_wins_soa_t       wins;
    ig_scopes_soa_t     scopes;
    ig_sigs_soa_t       sigs;
    ig_effs_soa_t       effs;
    ig_timers_soa_t     timers;
    ig_anims_soa_t       anims;
    ig_docs_pool_t       docs;
    ig_shaders_pool_t    shaders;
    ig_frame_subs_pool_t frame_subs;

    /* Pooled Cleanups, Context KVs, Event Listeners */
    ig_cleanup_rec_t   *cleanups;
    uint32_t             cleanup_count;
    uint32_t             cleanup_cap;
    uint32_t            *cleanup_free;
    uint32_t             cleanup_free_count;
    uint32_t             cleanup_free_cap;

    ig_ctx_kv_t        *kvs;
    uint32_t             kv_count;
    uint32_t             kv_cap;
    uint32_t            *kv_free;
    uint32_t             kv_free_count;
    uint32_t             kv_free_cap;

    ig_ev_listener_t   *listeners;
    uint32_t             listener_count;
    uint32_t             listener_cap;
    uint32_t            *listener_free;
    uint32_t             listener_free_count;
    uint32_t             listener_free_cap;
    uint32_t             next_listener_id;

    /* Reactive Runtime State */
    ig_scope_t          root_scope;
    ig_scope_t         *scope_stack;
    uint32_t             scope_stack_len;
    uint32_t             scope_stack_cap;

    uint32_t            *obs_stack; /* raw sig handle, or IG_OBS_EFFECT | eff_idx */
    uint32_t             obs_stack_len;
    uint32_t             obs_stack_cap;

    uint32_t            *pending_effs;
    uint32_t             pending_effs_len;
    uint32_t             pending_effs_cap;

    uint32_t             batch_depth;
    uint32_t             untrack_depth;
    bool                 flushing;

    /* Theme & Tokens (Atomic Idempotent Engine) */
    ig_theme_t          theme;
    ig_tokens_t         tokens;
    ig_theme_preset_t   theme_preset;
    ig_theme_preset_t   pending_preset;
    ig_theme_loader_fn  theme_loader;
    void                *theme_loader_ud;
    ig_sig_t            theme_ver_sig;
    ig_sig_t            theme_dark_sig;
    bool                 in_frame;
    bool                 pending_theme_change;
    bool                 pending_theme_layout_dirty;
    bool                 pending_dark;
    bool                 high_contrast;
    bool                 pending_high_contrast;
    uint8_t              subpixel_policy;
    float                pending_base_font;
    float                pending_zoom;
    float                pending_corner_radius;

    /* Layout Engine State */
    ig_measure_text_fn    measure_text;
    ig_measure_text_w_fn  measure_text_w;
    ig_measure_text_ex_fn measure_text_ex;
    ig_measure_advance_fn measure_advance;
    void                  *measure_text_ud;
    float                 sans_ascent_em;
    float                 sans_descent_em;
    float                 mono_ascent_em;
    float                 mono_descent_em;
    float                 active_dpi_scale;
    ig_layout_stats_t    layout_stats;
    ig_perf_stats_t      perf_stats;
    uint32_t              bp_scope_count;
    uint32_t              accent_scope_count;
    uint32_t              active_scroll_anims;
    ig_layout_obs_pool_t layout_obs;
    bool                  in_layout_obs_notify;

    /* Event / Focus / Pointer / Drag State */
    ig_node_t          *hover_chain;
    uint32_t             hover_chain_len;
    uint32_t             hover_chain_cap;
    ig_win_t             hover_win;
    float                hover_x;
    float                hover_y;
    bool                 has_hover_pos;
    ig_node_t           pointer_capture;
    ig_node_t           press_target;
    uint8_t              press_button;
    bool                 insp_suppressed_press;
    float                press_x;
    float                press_y;
    ig_node_t           last_click_target;
    uint64_t             last_click_ms;
    float                last_click_x;
    float                last_click_y;
    uint8_t              click_streak;

    bool                 drag_candidate;
    bool                 drag_active;
    ig_node_t           drag_source;
    ig_node_t           drag_over;
    uint64_t             drag_type;
    void                *drag_payload;

    ig_node_t           focus_node;
    ig_node_t           focus_anchor_node;
    ig_node_t           hover_href_node;
    uint32_t            input_mods;
    uint32_t            shortcut_flags;
    bool                tab_yield_at_boundary;
    bool                host_owns_nav_shortcuts;
    bool                last_key_consumed;
    bool                keyboard_mode;
    bool                key_entered_kb_mode;
    ig_focus_trap_t    *focus_traps;
    uint32_t            focus_trap_len;
    uint32_t            focus_trap_cap;

    /* Scope-owned LIFO Escape unwind handlers (invoked before POPOVER/MODAL/DRAWER close) */
    struct {
        ig_win_t     win;
        ig_escape_fn fn;
        void        *ud;
        uint32_t     id;
    } esc_stack[32];
    uint32_t            esc_stack_len;
    uint32_t            next_esc_id;

    /* Selectable static/rich text drag-highlight state (single & cross-paragraph multi-node, 0 heap allocs) */
    ig_node_t           active_text_sel_node;
    uint32_t            text_sel_anchor_off;
    ig_win_t            text_sel_win;
    ig_node_t           text_sel_scope_root;
    bool                text_sel_multi;
    bool                text_sel_dragging;
    bool                text_sel_fallback_pending;
    ig_win_t            text_sel_fallback_win;
    ig_node_t           text_sel_fallback_hit;
    ig_node_t           ime_caret_node;

    /* Interactive scrollbar hover/drag + anti-scroll-hijack latching */
    ig_node_t           sb_hover_node;
    bool                 sb_hover_horiz;
    ig_node_t           sb_drag_node;
    bool                 sb_drag_horiz;
    float                sb_drag_grab_px;
    ig_node_t           last_wheel_node;
    uint64_t             last_wheel_ms;

    /* Single-touch drag, tap discrimination, axis lock, fling & inertial momentum (0 heap allocs) */
    bool                 touch_active;
    int32_t              touch_id;
    ig_win_t            touch_win;
    float                touch_start_x;
    float                touch_start_y;
    float                touch_last_x;
    float                touch_last_y;
    uint64_t             touch_last_ms;
    bool                 touch_is_scrolling;
    uint8_t              touch_axis_lock;        /* 0 = none, 1 = x, 2 = y */
    bool                 touch_stopped_momentum;
    ig_touch_sample_t   touch_samples[12];
    uint8_t              touch_sample_head;
    uint8_t              touch_sample_count;

    bool                 touch_mom_active;
    ig_win_t            touch_mom_win;
    float                touch_mom_x;
    float                touch_mom_y;
    float                touch_mom_vx;           /* px/sec scroll delta direction */
    float                touch_mom_vy;
    ig_node_t           touch_scroll_node;       /* latched touch drag/fling scroll container */

    /* Async & Timers */
    uint64_t             now_ms;
    ig_async_item_t    *async_q;
    uint32_t             async_head;
    uint32_t             async_count;
    uint32_t             async_cap;
    ig_wake_fn          wake_fn;
    void                *wake_ud;
    ig_lock_fn          lock_fn;
    ig_lock_fn          unlock_fn;
    void                *lock_ud;

    /* Motion & Runtime GPU Capability Tiering */
    bool                 calm_motion;
    ig_gpu_tier_t       gpu_tier;
    ig_sig_t            gpu_tier_sig;

    /* Dynamic Resolution Scaling (DRS) for IG_SHADER_CANVAS */
    float                shader_render_scale;
    bool                 drs_enabled;
    float                drs_target_ms;
    float                drs_min_scale;
    float                drs_ema_ms;
    uint16_t             drs_slow_streak;
    uint16_t             drs_fast_streak;

    /* Lazily-initialized Built-in Route History Stack */
    bool                 history_inited;
    ig_history_t        history;
    void               (*history_free_fn)(ig_ctx_t *ctx, ig_history_t *h);

    /* Persistent A11y Incremental Change Log (bounded ring buffer, max 4096 entries) */
    ig_a11y_change_t   *a11y_changes;
    uint32_t             a11y_change_head;
    uint32_t             a11y_change_count;
    uint32_t             a11y_change_cap;
    bool                 a11y_change_overflow;

    /* Builder Stack State */
    ig_node_t          *build_stack;
    uint32_t             build_stack_len;
    uint32_t             build_stack_cap;
    ig_node_t           build_last;

    ig_sig_t            sw_key_sig;
    ig_switch_case_t   *sw_cases;
    uint32_t             sw_case_count;
    uint32_t             sw_case_cap;

    /* Reusable scratch index stack for iterative traversal */
    uint32_t            *scratch_u32;
    uint32_t             scratch_u32_cap;

    /* Portable fallback clipboard, registered Element Inspector & host pointer intercept */
    ig_str_buf_t            clipboard_buf;
    void                    *inspector_ptr;
    bool                  (*inspector_intercept_fn)(const ig_ctx_t *ctx, ig_node_t target);
    ig_pointer_intercept_fn pointer_intercept_fn;
    void                    *pointer_intercept_ud;

    /* Per-layer active overlay counts for strict single-layer Escape dismissal hierarchy */
    uint16_t             overlay_open[IG_OVL_COUNT];

    /* Optional causal trace ring buffer (0 overhead when disabled) */
    bool                 trace_enabled;
    ig_trace_ev_t      *trace_ring;
    uint32_t             trace_cap;
    uint32_t             trace_head;
    uint32_t             trace_count;
    uint64_t             trace_total;

    /* Scratch ring buffers for API-compatible ig_node_get_layout / ig_node_get_style */
    ig_layout_in_t      layout_scratch[4];
    uint8_t              layout_scratch_cursor;
    ig_style_t          style_scratch[4];
    uint8_t              style_scratch_cursor;

    /* Optional Workbench A/B Review Registry (NULL in all shipping apps: 0 heap, 0 signals) */
    ig_ab_registry_t    *ab;

    /* Optional Active Declarative Router (NULL when unused: dead-code strips ig_router.c!) */
    void                *router_ptr;
    void               (*router_post_layout)(ig_ctx_t *ctx);
    void               (*router_go)(ig_ctx_t *ctx, const char *path);
    void               (*router_prefetch)(ig_ctx_t *ctx, const char *path);
    void               (*router_handle_external)(ig_ctx_t *ctx, const char *raw);
    void               (*router_on_chunk_ready)(ig_ctx_t *ctx, const char *chunk, ig_mount_fn fn);
    void               (*router_on_chunk_error)(ig_ctx_t *ctx, const char *chunk, const char *err);
    const char        *(*router_chunk_at)(const ig_ctx_t *ctx, uint32_t idx);

    /* Built-in default context menu target snapshot & lazy hooks (NULL when unused: strips ig_comp_menus.c!) */
    ig_doc_t             cmenu_doc;
    ig_node_t            cmenu_node;
    ig_text_change_fn    cmenu_doc_on_change;
    void                *cmenu_doc_ud;
    bool                 cmenu_doc_read_only;
    char                 cmenu_href[512];
    bool               (*cmenu_is_open_win)(const ig_ctx_t *ctx, ig_win_t win);
    void               (*cmenu_close_win)(ig_ctx_t *ctx, ig_win_t win);
    bool               (*cmenu_default_for_node)(ig_ctx_t *ctx, ig_win_t win, float x, float y, ig_node_t target);

    /* Optional Core-First Find-in-Page Service (NULL when unused: dead-code strips ig_find.c!) */
    void                *find_head;
    /* Optional Scoped Command Palette / Jump Hints Lists (NULL when unused: 0 B dead-code!) */
    void                *palette_head;
    void                *hints_head;
    /* Optional Scoped Keymap Registry List (NULL when unused: dead-code strips ig_keymap.c!) */
    void                *keymap_head;
    uint32_t             keymap_next_token;
    /* Optional Reactive Table Runtime List (NULL when unused: dead-code strips ig_table!) */
    void                *table_head;
    /* Monotonic ID counter for scope-owned async resources (ig_resource.c) */
    uint64_t             next_res_id;
    /* Optional Async Action hooks (NULL when unused: dead-code strips ig_action.c to 0 B!) */
    uint64_t             next_act_id;
    bool               (*action_trigger_fn)(ig_ctx_t *ctx, struct ig_action *act, const void *arg);
    void               (*action_bind_btn_fn)(ig_ctx_t *ctx, ig_node_t btn, const ig_btn_t *spec);
    ig_scope_t         (*action_owner_scope_fn)(const struct ig_action *act);
    void               (*find_pre_compile)(ig_ctx_t *ctx, ig_win_t win);
    void               (*find_emit_highlights)(ig_ctx_t *ctx, uint32_t node_idx, ig_render_plan_t *plan,
                                               bool overlay_pills);
    bool               (*find_has_win)(const ig_ctx_t *ctx, ig_win_t win);
    bool               (*find_is_open_win)(const ig_ctx_t *ctx, ig_win_t win);

    /* Optional GPU Image Registry (NULL when unused: dead-code strips ig_image.c to 0 B!) */
    void                *image_reg;
    void               (*image_shutdown)(ig_ctx_t *ctx);
    void               (*image_fill_cmd)(const ig_ctx_t *ctx, ig_render_cmd_t *cmd,
                                         ig_rect_t box, const ig_node_content_t *cn);

    /* Optional FLIP layout-transition batch pool (NULL when unused: dead-code strips FLIP to 0 B!) */
    void                *flip_pool;
    void               (*flip_flush)(ig_ctx_t *ctx, ig_win_t win);
    void               (*flip_shutdown)(ig_ctx_t *ctx);

    /* Optional Sticky offset evaluator (NULL when unused: dead-code strips sticky math to 0 B!) */
    void               (*sticky_offset_fn)(const ig_ctx_t *ctx, uint32_t idx, bool include_ancestors,
                                           float *out_dx, float *out_dy);

    /* Optional Baseline alignment evaluator (NULL when unused: dead-code strips baseline math to 0 B!) */
    float              (*baseline_y_fn)(void *env_ptr, uint32_t idx, float box_w, float box_h);

    /* Optional Immediate-Inside-Retained 2D Canvas hooks (NULL when unused: 0 B dead-code strip!) */
    void                *canvas_head;
    void               (*canvas_compile_node)(ig_ctx_t *ctx, uint32_t node_idx,
                                              ig_render_plan_t *plan, ig_rect_t rect,
                                              ig_rect_t clip_rect, bool in_xform);
    bool               (*canvas_touch_hook)(ig_ctx_t *ctx, ig_win_t win, uint8_t kind,
                                            int32_t touch_id, float x, float y, uint64_t time_ms);

    /* Context-level ring of consumed keyed toast IDs (survives popout remounts; cleared on hot-reload) */
    uint64_t             consumed_toast_keys[64];
    uint8_t              consumed_toast_head;
    void                *toast_mgr_head; /* intrusive list of live ig_toast_mgr_t for portal lookup */

    /* Runtime async & store telemetry counters (0 B hot_slab growth; used by igni ctl state) */
    uint32_t             active_actions_pending;
    uint32_t             active_resources_loading;
    uint32_t             active_list_stores;
    uint32_t             active_url_images_loading;
    uint32_t             slot_remounts_total;
    uint32_t             slot_remounts_recent;
    uint64_t             slot_remount_window_ms;

    /* Context-wide deterministic network chaos config (ig_channel.c, 0 B hot_slab growth) */
    ig_chaos_cfg_t      chaos_cfg;

    /* Optional CSS Grid layout hooks (NULL when unused: dead-code strips ig_layout_grid.c to 0 B!) */
    void               (*grid_measure_fn)(void *env_ptr, uint32_t idx, float inner_avail_w, float inner_avail_h,
                                          float pad_x, float pad_y, float *out_w, float *out_h);
    void               (*grid_layout_fn)(void *env_ptr, uint32_t idx, float x, float y, float w, float h,
                                         ig_rect_t child_clip);

    /* Optional UTF-8 Gap-Buffer Doc hooks (NULL when unused: dead-code strips ig_doc.c to 0 B!) */
    void               (*doc_shutdown_fn)(ig_ctx_t *ctx);
    bool               (*doc_is_alive_fn)(const ig_ctx_t *ctx, ig_doc_t doc);
    void               (*doc_set_preedit_fn)(ig_ctx_t *ctx, ig_doc_t doc, const char *text, uint32_t len);

    /* Platform & GPU backend vtable (cold: keep at end so hot SoA pools stay at low offsets) */
    ig_backend_vtable_t backend;
};

/* ==================== Internal Cross-Module Helpers ==================== */

void ig_cmenu_register_(ig_ctx_t *ctx);

static inline bool ig_node_resolve(const ig_ctx_t *ctx, ig_node_t h, uint32_t *out_idx) {
    if (!ctx || h.raw == 0u) return false;
    uint32_t idx = ig_handle_idx(h.raw);
    if (idx >= ctx->nodes.count || !ctx->nodes.alive[idx]) return false;
    if (ctx->nodes.generation[idx] != ig_handle_gen(h.raw)) return false;
    if (out_idx) *out_idx = idx;
    return true;
}

static inline ig_node_t ig_node_from_idx(const ig_ctx_t *ctx, uint32_t idx) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx]) return IG_NODE_NULL;
    ig_node_t h = { ig_handle_make(idx, ctx->nodes.generation[idx]) };
    return h;
}

static inline bool ig_win_resolve(const ig_ctx_t *ctx, ig_win_t h, uint32_t *out_idx) {
    if (!ctx || h.raw == 0u) return false;
    uint32_t idx = ig_handle_idx(h.raw);
    if (idx >= ctx->wins.count || !ctx->wins.alive[idx]) return false;
    if (ctx->wins.generation[idx] != ig_handle_gen(h.raw)) return false;
    if (out_idx) *out_idx = idx;
    return true;
}

static inline bool ig_scope_resolve(const ig_ctx_t *ctx, ig_scope_t h, uint32_t *out_idx) {
    if (!ctx || h.raw == 0u) return false;
    uint32_t idx = ig_handle_idx(h.raw);
    if (idx >= ctx->scopes.count || !ctx->scopes.alive[idx]) return false;
    if (ctx->scopes.generation[idx] != ig_handle_gen(h.raw)) return false;
    if (out_idx) *out_idx = idx;
    return true;
}

static inline bool ig_sig_resolve(const ig_ctx_t *ctx, ig_sig_t h, uint32_t *out_idx) {
    if (!ctx || h.raw == 0u) return false;
    uint32_t idx = ig_handle_idx(h.raw);
    if (idx >= ctx->sigs.count || !ctx->sigs.alive[idx]) return false;
    if (ctx->sigs.generation[idx] != ig_handle_gen(h.raw)) return false;
    if (out_idx) *out_idx = idx;
    return true;
}

static inline bool ig_eff_resolve(const ig_ctx_t *ctx, ig_effect_t h, uint32_t *out_idx) {
    if (!ctx || h.raw == 0u) return false;
    uint32_t idx = ig_handle_idx(h.raw);
    if (idx >= ctx->effs.count || !ctx->effs.alive[idx]) return false;
    if (ctx->effs.generation[idx] != ig_handle_gen(h.raw)) return false;
    if (out_idx) *out_idx = idx;
    return true;
}

/* ==================== Hot/Cold Side-Pool Accessors ==================== */

static inline const ig_node_content_t *ig_node_content_ro(const ig_ctx_t *ctx, uint32_t idx) {
    uint32_t cidx = ctx->nodes.content_idx[idx];
    return (cidx != IG_INVALID_IDX) ? &ctx->nodes.content_pool[cidx] : NULL;
}

static inline ig_node_content_t *ig_node_content_mut_if(ig_ctx_t *ctx, uint32_t idx) {
    uint32_t cidx = ctx->nodes.content_idx[idx];
    return (cidx != IG_INVALID_IDX) ? &ctx->nodes.content_pool[cidx] : NULL;
}

static inline const char *ig_node_text_ro(const ig_ctx_t *ctx, uint32_t idx) {
    const ig_node_content_t *c = ig_node_content_ro(ctx, idx);
    return (c && c->text) ? c->text : NULL;
}

static inline const ig_node_a11y_t *ig_node_a11y_ro(const ig_ctx_t *ctx, uint32_t idx) {
    uint32_t aidx = ctx->nodes.a11y_idx[idx];
    return (aidx != IG_INVALID_IDX) ? &ctx->nodes.a11y_pool[aidx] : NULL;
}

static inline ig_node_a11y_t *ig_node_a11y_mut_if(ig_ctx_t *ctx, uint32_t idx) {
    uint32_t aidx = ctx->nodes.a11y_idx[idx];
    return (aidx != IG_INVALID_IDX) ? &ctx->nodes.a11y_pool[aidx] : NULL;
}

static inline ig_a11y_role_t ig_node_a11y_role(const ig_ctx_t *ctx, uint32_t idx) {
    uint32_t aidx = ctx->nodes.a11y_idx[idx];
    if (aidx != IG_INVALID_IDX) return ctx->nodes.a11y_pool[aidx].role;
    ig_node_kind_t k = ctx->nodes.kind[idx];
    if (k == IG_NODE_TEXT)  return IG_A11Y_ROLE_TEXT;
    if (k == IG_NODE_IMAGE) return IG_A11Y_ROLE_IMAGE;
    return IG_A11Y_ROLE_NONE;
}

static inline uint32_t ig_node_a11y_states(const ig_ctx_t *ctx, uint32_t idx) {
    uint32_t aidx = ctx->nodes.a11y_idx[idx];
    return (aidx != IG_INVALID_IDX) ? ctx->nodes.a11y_pool[aidx].states : 0u;
}

static inline const char *ig_node_a11y_label_ro(const ig_ctx_t *ctx, uint32_t idx) {
    uint32_t aidx = ctx->nodes.a11y_idx[idx];
    return (aidx != IG_INVALID_IDX) ? ctx->nodes.a11y_pool[aidx].label : NULL;
}

static inline const ig_style_ext_t *ig_node_style_ext_ro(const ig_ctx_t *ctx, uint32_t idx) {
    uint32_t sidx = ctx->nodes.style_ext_idx[idx];
    return (sidx != IG_INVALID_IDX) ? &ctx->nodes.style_ext_pool[sidx] : NULL;
}

static inline ig_style_ext_t *ig_node_style_ext_mut_if(ig_ctx_t *ctx, uint32_t idx) {
    uint32_t sidx = ctx->nodes.style_ext_idx[idx];
    return (sidx != IG_INVALID_IDX) ? &ctx->nodes.style_ext_pool[sidx] : NULL;
}

static inline bool ig_node_has_transform(const ig_ctx_t *ctx, uint32_t idx) {
    const ig_style_ext_t *ext = ig_node_style_ext_ro(ctx, idx);
    return ext != NULL && ext->has_transform;
}

static inline ig_len_t ig_lh_len(float val, uint8_t unit) {
    return ig_len_make((ig_len_unit_t)unit, val);
}

static inline void ig_lh_set_w(ig_layout_hot_t *lh, ig_len_t l) {
    lh->width_val = ig_len_val(l); lh->width_u = (uint8_t)ig_len_unit(l);
}

static inline void ig_lh_set_h(ig_layout_hot_t *lh, ig_len_t l) {
    lh->height_val = ig_len_val(l); lh->height_u = (uint8_t)ig_len_unit(l);
}

static inline void ig_lh_set_pad(ig_layout_hot_t *lh, ig_edges_t e) {
    lh->pad_t = ig_len_val(e.top);    lh->pad_t_u = (uint8_t)ig_len_unit(e.top);
    lh->pad_r = ig_len_val(e.right);  lh->pad_r_u = (uint8_t)ig_len_unit(e.right);
    lh->pad_b = ig_len_val(e.bottom); lh->pad_b_u = (uint8_t)ig_len_unit(e.bottom);
    lh->pad_l = ig_len_val(e.left);   lh->pad_l_u = (uint8_t)ig_len_unit(e.left);
}

static inline ig_edges_t ig_lh_pad(const ig_layout_hot_t *lh) {
    ig_edges_t e = {
        ig_lh_len(lh->pad_t, lh->pad_t_u),
        ig_lh_len(lh->pad_r, lh->pad_r_u),
        ig_lh_len(lh->pad_b, lh->pad_b_u),
        ig_lh_len(lh->pad_l, lh->pad_l_u),
    };
    return e;
}

static inline ig_len_t ig_lh_width(const ig_layout_hot_t *lh)  { return ig_lh_len(lh->width_val, lh->width_u); }
static inline ig_len_t ig_lh_height(const ig_layout_hot_t *lh) { return ig_lh_len(lh->height_val, lh->height_u); }
static inline ig_len_t ig_lh_gap_x(const ig_layout_hot_t *lh)  { return ig_lh_len(lh->gap_x_val, lh->gap_x_u); }
static inline ig_len_t ig_lh_gap_y(const ig_layout_hot_t *lh)  { return ig_lh_len(lh->gap_y_val, lh->gap_y_u); }

static inline ig_radii_t ig_node_radii(const ig_ctx_t *ctx, uint32_t idx) {
    const ig_style_hot_t *sh = &ctx->nodes.style_hot[idx];
    if (sh->flags & IG_SH_CUSTOM_RADII) {
        uint32_t sidx = ctx->nodes.style_ext_idx[idx];
        if (sidx != IG_INVALID_IDX) return ctx->nodes.style_ext_pool[sidx].radius;
    }
    return ig_radii_all(sh->radius_all);
}

static inline ig_rgba_t ig_node_border_color_raw(const ig_ctx_t *ctx, uint32_t idx) {
    const ig_style_hot_t *sh = &ctx->nodes.style_hot[idx];
    if (sh->flags & IG_SH_BORDER_COLOR) {
        uint32_t sidx = ctx->nodes.style_ext_idx[idx];
        if (sidx != IG_INVALID_IDX) return ctx->nodes.style_ext_pool[sidx].border_color;
    }
    return ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
}

static inline const ig_layout_ext_t *ig_node_layout_ext_ro(const ig_ctx_t *ctx, uint32_t idx) {
    uint32_t lidx = ctx->nodes.layout_ext_idx[idx];
    return (lidx != IG_INVALID_IDX) ? &ctx->nodes.layout_ext_pool[lidx] : NULL;
}

static inline ig_layout_ext_t *ig_node_layout_ext_mut_if(ig_ctx_t *ctx, uint32_t idx) {
    uint32_t lidx = ctx->nodes.layout_ext_idx[idx];
    return (lidx != IG_INVALID_IDX) ? &ctx->nodes.layout_ext_pool[lidx] : NULL;
}

static inline const ig_grid_data_t *ig_node_grid_ro(const ig_ctx_t *ctx, uint32_t idx) {
    const ig_layout_ext_t *lx = ig_node_layout_ext_ro(ctx, idx);
    return (lx && lx->grid_pool_idx != IG_INVALID_IDX) ? &ctx->nodes.grid_pool[lx->grid_pool_idx] : NULL;
}

static inline const ig_node_meta_t *ig_node_meta_ro(const ig_ctx_t *ctx, uint32_t idx) {
    uint32_t midx = ctx->nodes.meta_idx[idx];
    return (midx != IG_INVALID_IDX) ? &ctx->nodes.meta_pool[midx] : NULL;
}

float    ig_node_bp_width_idx(const ig_ctx_t *ctx, uint32_t idx);
bool     ig_node_is_display_hidden(const ig_ctx_t *ctx, uint32_t idx);

static inline ig_bp_t ig_node_cur_bp(const ig_ctx_t *ctx, uint32_t idx) {
    if (!ctx) return IG_BP_XL;
    return ig_breakpoint(&ctx->tokens, ig_node_bp_width_idx(ctx, idx));
}

static inline bool ig_node_bp_hidden_at(const ig_layout_hot_t *lh, ig_bp_t cur_bp) {
    if (!lh) return false;
    if (lh->show_from_bp > 0u && (uint32_t)cur_bp < (uint32_t)(lh->show_from_bp - 1u)) return true;
    if (lh->show_until_bp > 0u && (uint32_t)cur_bp > (uint32_t)(lh->show_until_bp - 1u)) return true;
    return false;
}

static inline bool ig_node_bp_hidden(const ig_ctx_t *ctx, uint32_t idx) {
    const ig_layout_hot_t *lh = &ctx->nodes.layout_hot[idx];
    if (lh->show_from_bp == 0u && lh->show_until_bp == 0u) return false;
    return ig_node_bp_hidden_at(lh, ig_node_cur_bp(ctx, idx));
}

static inline uint8_t ig_layout_eff_dir(const ig_layout_hot_t *lh, ig_bp_t cur_bp) {
    uint8_t d = lh->dir;
    if (lh->stack_below_bp > 0u && (uint32_t)cur_bp < (uint32_t)(lh->stack_below_bp - 1u)) {
        if (d == (uint8_t)IG_DIR_ROW)     return (uint8_t)IG_DIR_COL;
        if (d == (uint8_t)IG_DIR_ROW_REV) return (uint8_t)IG_DIR_COL_REV;
    }
    return d;
}

ig_node_content_t *ig_node_content_ensure(ig_ctx_t *ctx, uint32_t idx);
void                ig_node_content_release(ig_ctx_t *ctx, uint32_t idx);
ig_node_a11y_t    *ig_node_a11y_ensure(ig_ctx_t *ctx, uint32_t idx);
void                ig_node_a11y_release(ig_ctx_t *ctx, uint32_t idx);
ig_style_ext_t    *ig_node_style_ext_ensure(ig_ctx_t *ctx, uint32_t idx);
void                ig_node_style_ext_release(ig_ctx_t *ctx, uint32_t idx);
ig_layout_ext_t   *ig_node_layout_ext_ensure(ig_ctx_t *ctx, uint32_t idx);
void                ig_node_layout_ext_release(ig_ctx_t *ctx, uint32_t idx);
ig_grid_data_t    *ig_node_grid_ensure(ig_ctx_t *ctx, uint32_t idx);
void                ig_node_grid_release(ig_ctx_t *ctx, uint32_t idx);
ig_node_meta_t    *ig_node_meta_ensure(ig_ctx_t *ctx, uint32_t idx);
void                ig_node_meta_release(ig_ctx_t *ctx, uint32_t idx);

/* Internal module init/shutdown/cleanup hooks */
void  ig_signal_init_ctx(ig_ctx_t *ctx);
void  ig_signal_shutdown_ctx(ig_ctx_t *ctx);
void  ig_signal_register_node(ig_ctx_t *ctx, uint32_t node_idx);
void  ig_signal_unregister_node(ig_ctx_t *ctx, uint32_t node_idx);
void  ig_signal_attach_owned_scope(ig_ctx_t *ctx, ig_node_t node, ig_scope_t scope);
void  ig_sig_dispose(ig_ctx_t *ctx, ig_sig_t sig);
void  ig_memo_ensure_fresh(ig_ctx_t *ctx, uint32_t idx);

static inline float ig_node_dpi_scale(const ig_ctx_t *ctx, ig_node_t node) {
    if (!ctx) return 1.0f;
    if (!ig_node_is_null(node)) {
        ig_win_t win = ig_node_window(ctx, node);
        if (!ig_win_is_null(win)) {
            float sc = ig_win_dpi_scale(ctx, win);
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

static inline float ig_snap_phys_px(float logical_px, float dpi_scale) {
    return (dpi_scale >= 0.5f) ? (roundf(logical_px * dpi_scale) / dpi_scale) : logical_px;
}

/* Overflow-safe geometric uint32_t capacity doubling */
static inline uint32_t ig_next_cap_u32(uint32_t cur, uint32_t min_cap, uint32_t initial, uint32_t max_cap) {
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

void  ig_async_init_ctx(ig_ctx_t *ctx);
void  ig_async_shutdown_ctx(ig_ctx_t *ctx);
void  ig_async_cancel_scope_timers(ig_ctx_t *ctx, uint32_t scope_idx);

void  ig_anim_init_ctx(ig_ctx_t *ctx);
void  ig_anim_shutdown_ctx(ig_ctx_t *ctx);
void  ig_anim_cancel_for_node(ig_ctx_t *ctx, ig_node_t node);
void  ig_anim_flip_flush_after_layout(ig_ctx_t *ctx, ig_win_t win);
ig_anim_t ig_transition_bg_tok(ig_ctx_t *ctx, ig_node_t node,
                               ig_color_tok_t target_tok, ig_bg_kind_t final_kind,
                               ig_rgba_t fallback_rgba, float duration_sec, ig_ease_t ease);
ig_color_tok_t ig_anim_active_bg_tok(const ig_ctx_t *ctx, ig_node_t node);

/* Sticky positioning dynamic scroll offset helpers (0 layout passes on scroll, 0 B when unused!) */
static inline void ig_node_sticky_offset(const ig_ctx_t *ctx, uint32_t idx, float *out_dx, float *out_dy) {
    if (ctx && ctx->sticky_offset_fn) {
        ctx->sticky_offset_fn(ctx, idx, false, out_dx, out_dy);
    } else {
        if (out_dx) *out_dx = 0.0f;
        if (out_dy) *out_dy = 0.0f;
    }
}
static inline void ig_node_sticky_total_offset(const ig_ctx_t *ctx, uint32_t idx, float *out_dx, float *out_dy) {
    if (ctx && ctx->sticky_offset_fn) {
        ctx->sticky_offset_fn(ctx, idx, true, out_dx, out_dy);
    } else {
        if (out_dx) *out_dx = 0.0f;
        if (out_dy) *out_dy = 0.0f;
    }
}
#undef ig_node_set_layout
#define ig_node_set_layout(ctx, node, ...) ig_node_set_layout_core_((ctx), (node), __VA_ARGS__)

IG_ALWAYS_INLINE_ ig_node_t ig_build_box_core_(ig_ctx_t *ctx, const ig_box_t *spec, bool push) {
    bool has_inter = spec && (spec->interactive || spec->on_click || spec->on_double_click ||
                              spec->on_right_click || spec->on_wheel_step ||
                              !ig_sig_is_null(spec->active_sig) ||
                              spec->hover_bg_tok != IG_TOK_NONE || spec->press_bg_tok != IG_TOK_NONE ||
                              spec->hover_lift_px != 0.0f || spec->press_scale != 0.0f ||
                              spec->stop_click_propagation ||
                              (spec->menu_items && spec->menu_count > 0u));
    bool has_ext   = spec && (spec->heading_level != 0u || !ig_sig_is_null(spec->bg_sig) ||
                              !ig_sig_is_null(spec->opacity_sig) || !ig_sig_is_null(spec->visible_sig) ||
                              !ig_sig_is_null(spec->accent_sig) || spec->has_accent);
    bool is_sticky   = spec && spec->pos == IG_POS_STICKY;
    bool is_baseline = spec && (spec->align_x == IG_ALIGN_BASELINE ||
                                spec->align_y == IG_ALIGN_BASELINE);
    if (is_sticky)                          ig_sticky_register_(ctx);
    if (is_baseline)                        ig_baseline_register_(ctx);
    ig_node_t node = push ? ig_build_box_push_(ctx, spec) : ig_build_box_plain_(ctx, spec);
    if (has_ext)                            ig_build_attach_box_ext_(ctx, node, spec);
    if (has_inter)                          ig_build_attach_box_inter_(ctx, node, spec);
    if (spec && spec->tooltip)              ig_build_attach_tooltip_(ctx, node, spec->tooltip);
    if (spec && spec->menu_items && spec->menu_count > 0u) ig_build_attach_menu_(ctx, node, spec->menu_items, spec->menu_count);
    if (spec && spec->show_on_parent_hover) ig_build_attach_hover_reveal_(ctx, node);
    if (spec && spec->enter_trans != IG_TRANS_NONE) ig_node_enter(ctx, node, spec->enter_trans, 150u);
    return node;
}
IG_ALWAYS_INLINE_ ig_node_t ig_build_box_core_push_(ig_ctx_t *ctx, const ig_box_t *spec) {
    return ig_build_box_core_(ctx, spec, true);
}
#undef ig_build_box
#define ig_build_box(ctx, ...) ig_build_box_core_((ctx), __VA_ARGS__, false)
#undef IG_BOX
#define IG_BOX(...) IG_CONTAINER_SCOPE_PUSH_(ig_build_box_core_push_, __VA_ARGS__)

/* Declarative interactive container & group-hover reveal helpers (src/core/ig_interactive.c) */
typedef struct {
    bool                       interactive;
    ig_ev_fn                   on_click;
    ig_ev_fn                   on_double_click;
    ig_ev_fn                   on_right_click;
    ig_wheel_step_fn           on_wheel_step;
    void                      *ud;
    const char                *tooltip;
    const struct ig_menu_item *menu_items;
    uint32_t                   menu_count;
    ig_sig_t                   active_sig;
    ig_color_tok_t             hover_bg_tok;
    ig_color_tok_t             press_bg_tok;
    float                      hover_lift_px;
    float                      press_scale;
    bool                       explicit_cursor;
    bool                       stop_click_propagation;
} ig_interactive_cfg_t;

void  ig_interactive_attach(ig_ctx_t *ctx, ig_node_t node, const ig_interactive_cfg_t *cfg);
void  ig_hover_reveal_attach(ig_ctx_t *ctx, ig_node_t node);
bool  ig_escape_try_unwind(ig_ctx_t *ctx, ig_win_t win);

void  ig_event_shutdown_ctx(ig_ctx_t *ctx);
void  ig_event_on_node_destroyed(ig_ctx_t *ctx, uint32_t node_idx, ig_node_t handle, ig_node_t parent_hint);
void  ig_event_cancel_scope_listeners(ig_ctx_t *ctx, uint32_t scope_idx);
bool  ig_touch_momentum_tick(ig_ctx_t *ctx, float dt_sec);
void  ig_touch_cancel_momentum(ig_ctx_t *ctx);
void  ig_resync_hover_(ig_ctx_t *ctx, uint64_t time_ms);
bool  ig_node_is_tactile(const ig_ctx_t *ctx, uint32_t node_idx);
bool  ig_node_is_text_selectable(const ig_ctx_t *ctx, uint32_t idx);
bool  ig_ctx_node_in_text_selection(const ig_ctx_t *ctx, ig_node_t node);
bool  ig_node_is_effectively_visible(const ig_ctx_t *ctx, ig_node_t node);
void  ig_focus_enter_keyboard_mode(ig_ctx_t *ctx);
void  ig_event_collect_focusables(const ig_ctx_t *ctx, uint32_t root_idx, bool respect_roving,
                                   ig_node_t **list, uint32_t *count, uint32_t *cap);
void  ig_focus_trap_pop_node(ig_ctx_t *ctx, ig_node_t modal_root, bool restore);
void  ig_virtual_list_set_selected(ig_ctx_t *ctx, ig_virtual_list_t *vl, int32_t sel_idx);

void  ig_a11y_push_change(ig_ctx_t *ctx, ig_a11y_change_kind_t kind,
                           ig_node_t node, ig_node_t parent,
                           ig_a11y_role_t role, uint32_t states);
void  ig_a11y_free_node_strings(ig_ctx_t *ctx, uint32_t node_idx);
void  ig_a11y_shutdown_ctx(ig_ctx_t *ctx);

/* Zero-layout-cost scroll offset application, 144Hz smooth scroll tick & scrollbar geometry */
bool       ig_scroll_apply_offset(ig_ctx_t *ctx, uint32_t idx, float nx, float ny, bool sync_target);
bool       ig_scroll_tick_all(ig_ctx_t *ctx, float dt_sec);
bool       ig_sb_compute_geom(const ig_ctx_t *ctx, uint32_t idx, bool horiz,
                               ig_rect_t *out_track, ig_rect_t *out_thumb);
#define IG_TEXT_DYN_BOUND       (1u << 0)
#define IG_TEXT_DYN_RUNTIME     (1u << 1)
#define IG_TEXT_DYN_PLACEHOLDER (1u << 2) /* Input placeholder: non-scrollable, never ellipsize-excused, preserved under --stress-text */
#define IG_TEXT_DYN_INPUT_FIXED (1u << 3) /* Fixed-format/disabled input value: must fit intact, preserved under --stress-text */

static inline void ig_node_set_text_dyn_flag(ig_ctx_t *ctx, ig_node_t node, uint8_t flag, bool on) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    if (on) c->text_dyn_flags |= flag;
    else    c->text_dyn_flags &= (uint8_t)~flag;
}

typedef struct {
    uint32_t start;
    uint32_t end;
    uint32_t next_pos;
    float    width;
    bool     hard_break;
    bool     mid_word_break;
} ig_text_line_t;

ig_vec2_t ig_layout_measure_text_node_ex(const ig_ctx_t *ctx, uint32_t idx, float max_w,
                                         bool *out_needs_prewrap);
ig_vec2_t ig_layout_measure_text_node(const ig_ctx_t *ctx, uint32_t idx, float max_w);
uint8_t    ig_type_role_weight(ig_type_role_t role);

static inline float ig_clamp_letter_spacing_em(float em) {
    if (!isfinite(em) || fabsf(em) < 1e-5f) return 0.0f;
    if (em < -0.25f) return -0.25f;
    if (em >  1.0f)  return  1.0f;
    return em;
}

static inline float ig_text_track_step_px(const ig_ctx_t *ctx, float fpx, float ls_em) {
    if (ls_em == 0.0f) return 0.0f;
    if (ctx && (ctx->measure_text_ex || ctx->measure_text_w || ctx->measure_text)) {
        float sc = (ctx->active_dpi_scale >= 0.25f)
                 ? ctx->active_dpi_scale
                 : ig_node_dpi_scale(ctx, IG_NODE_NULL);
        if (sc >= 0.25f) {
            float phys_px = floorf(fpx * sc + 0.5f);
            if (phys_px < 8.0f) phys_px = 8.0f;
            return (ls_em * phys_px) / sc;
        }
    }
    return ls_em * fpx;
}

static inline uint8_t ig_text_effective_weight(const ig_node_content_t *c, ig_type_role_t role) {
    if (c && c->font_weight_override >= 1u && c->font_weight_override <= 4u) {
        return (uint8_t)(c->font_weight_override - 1u);
    }
    return ig_type_role_weight(role);
}

static inline uint8_t ig_text_meas_flags(const ig_node_content_t *c) {
    return (c && c->tabular_nums) ? (uint8_t)IG_TEXT_MEAS_TABULAR_NUMS : 0u;
}

const ig_text_span_t *ig_layout_span_at(const ig_text_span_t *spans, uint32_t span_count,
                                        uint32_t pos, uint32_t limit, uint32_t *out_end);
float      ig_layout_measure_run_exact_ex(const ig_ctx_t *ctx, const char *s, size_t len,
                                          float fpx, bool mono, uint8_t wt,
                                          uint8_t flags, float ls_em);
static inline float ig_layout_measure_run_exact(const ig_ctx_t *ctx, const char *s, size_t len,
                                                float fpx, bool mono, uint8_t wt) {
    return ig_layout_measure_run_exact_ex(ctx, s, len, fpx, mono, wt, 0u, 0.0f);
}
float      ig_layout_measure_range_exact_ex(const ig_ctx_t *ctx, const char *txt,
                                            const ig_text_span_t *spans, uint32_t span_count,
                                            float fpx, bool mono, uint8_t wt,
                                            uint8_t flags, float ls_em,
                                            uint32_t r0, uint32_t r1);
static inline float ig_layout_measure_range_exact(const ig_ctx_t *ctx, const char *txt,
                                                  const ig_text_span_t *spans, uint32_t span_count,
                                                  float fpx, bool mono, uint8_t wt,
                                                  uint32_t r0, uint32_t r1) {
    return ig_layout_measure_range_exact_ex(ctx, txt, spans, span_count, fpx, mono, wt, 0u, 0.0f, r0, r1);
}
void       ig_text_measure_highlight_x(const ig_ctx_t *ctx, const ig_node_content_t *cn,
                                       float fpx, bool mono, uint8_t wt,
                                       uint32_t line_start, uint32_t r0, uint32_t r1,
                                       float *out_x0, float *out_x1);

static inline bool ig_text_range_overlaps_pill(const ig_node_content_t *cn,
                                               uint32_t r0, uint32_t r1) {
    if (!cn || !cn->spans || cn->span_count == 0u || r1 <= r0) return false;
    for (uint32_t i = 0u; i < cn->span_count; i++) {
        const ig_text_span_t *sp = &cn->spans[i];
        if (sp->len == 0u || !ig_span_has_pill(sp)) continue;
        uint32_t s0 = sp->start;
        uint32_t s1 = sp->start + sp->len;
        if (s1 > r0 && s0 < r1) return true;
    }
    return false;
}
bool       ig_text_next_line_ex(const ig_ctx_t *ctx, const char *txt, uint32_t len,
                                const ig_text_span_t *spans, uint32_t span_count,
                                float fpx, bool mono, uint8_t wt, uint8_t flags, float ls_em,
                                bool wrap, float max_w, uint32_t pos, ig_text_line_t *out);
static inline bool ig_text_next_line(const ig_ctx_t *ctx, const char *txt, uint32_t len,
                                     const ig_text_span_t *spans, uint32_t span_count,
                                     float fpx, bool mono, uint8_t wt, bool wrap, float max_w,
                                     uint32_t pos, ig_text_line_t *out) {
    return ig_text_next_line_ex(ctx, txt, len, spans, span_count, fpx, mono, wt, 0u, 0.0f,
                                wrap, max_w, pos, out);
}
uint32_t   ig_text_fit_utf8_prefix_ex(const ig_ctx_t *ctx, const char *txt,
                                      const ig_text_span_t *spans, uint32_t span_count,
                                      float fpx, bool mono, uint8_t wt, uint8_t flags, float ls_em,
                                      uint32_t start, uint32_t end, float max_w,
                                      bool allow_empty, float *out_w);
static inline uint32_t ig_text_fit_utf8_prefix(const ig_ctx_t *ctx, const char *txt,
                                               const ig_text_span_t *spans, uint32_t span_count,
                                               float fpx, bool mono, uint8_t wt,
                                               uint32_t start, uint32_t end, float max_w,
                                               bool allow_empty, float *out_w) {
    return ig_text_fit_utf8_prefix_ex(ctx, txt, spans, span_count, fpx, mono, wt, 0u, 0.0f,
                                      start, end, max_w, allow_empty, out_w);
}
float      ig_measure_str_px_ex(const ig_ctx_t *ctx, const char *s, size_t len,
                                float font_px, bool mono, uint8_t weight,
                                uint8_t flags, float ls_em);
static inline float ig_measure_str_px_w(const ig_ctx_t *ctx, const char *s, size_t len,
                                        float font_px, bool mono, uint8_t weight) {
    return ig_measure_str_px_ex(ctx, s, len, font_px, mono, weight, 0u, 0.0f);
}
float      ig_measure_advance_px(const ig_ctx_t *ctx, const char *s, size_t len,
                                  float font_px, bool mono);
bool       ig_text_node_is_truncated(const ig_ctx_t *ctx, uint32_t idx);
void       ig_node_set_text_initial_(ig_ctx_t *ctx, ig_node_t node, const char *text);
void       ig_node_set_text_raw_n_(ig_ctx_t *ctx, uint32_t idx, const char *text, size_t len);
void       ig_tooltip_show_for(ig_tooltip_mgr_t *mgr, ig_node_t target, const char *text);
void       ig_tooltip_hide_for(ig_tooltip_mgr_t *mgr, ig_node_t target);
void  ig_ellipsis_wire_tooltip(ig_ctx_t *ctx, ig_node_t node);
uint32_t ig_node_on_passive(ig_ctx_t *ctx, ig_node_t node, ig_ev_type_t type,
                             bool capture, ig_ev_fn fn, void *ud);
bool  ig_inspector_should_intercept(const ig_ctx_t *ctx, ig_node_t target);
bool  ig_default_context_menu_for_doc(ig_ctx_t *ctx, ig_win_t win, float x, float y,
                                      ig_doc_t doc, bool read_only,
                                      ig_text_change_fn on_change, void *ud);
bool  ig_default_context_menu_for_node(ig_ctx_t *ctx, ig_win_t win, float x, float y,
                                       ig_node_t target);
ig_node_t ig_find_href_node(const ig_ctx_t *ctx, ig_node_t start, const char **out_href);
bool  ig_win_has_open_menu(const ig_ctx_t *ctx, ig_win_t win);
void  ig_win_close_open_menu(ig_ctx_t *ctx, ig_win_t win);
bool  ig_context_menu_is_anchored_at_(const ig_context_menu_t *menu, ig_node_t anchor);
void  ig_palette_remove_by_ud(ig_palette_t *pal, ig_palette_cmd_fn fn, void *ud);

/* Intrusive close-watcher list for ig_prefs_t (0 symbol coupling from ig_os.c -> ig_psig.c) */
typedef struct ig_prefs_watch {
    struct ig_prefs_watch *next;
    struct ig_prefs_watch *prev;
    ig_prefs_t           **owner_ptr;
} ig_prefs_watch_t;

void  ig_prefs_watch_add(ig_prefs_t *prefs, ig_prefs_watch_t *w, ig_prefs_t **owner_ptr);
void  ig_prefs_watch_remove(ig_prefs_t *prefs, ig_prefs_watch_t *w);

void  ig_theme_init_ctx(ig_ctx_t *ctx);
void  ig_win_sync_breakpoints(ig_ctx_t *ctx);

void  ig_collect_subtree_text_(const ig_ctx_t *ctx, uint32_t idx, ig_str_buf_t *out);

static inline bool ig_role_is_interactive_(ig_a11y_role_t role) {
    switch (role) {
        case IG_A11Y_ROLE_BUTTON:
        case IG_A11Y_ROLE_CHECKBOX:
        case IG_A11Y_ROLE_SWITCH:
        case IG_A11Y_ROLE_RADIO:
        case IG_A11Y_ROLE_SLIDER:
        case IG_A11Y_ROLE_TEXTBOX:
        case IG_A11Y_ROLE_TAB:
        case IG_A11Y_ROLE_MENUITEM:
        case IG_A11Y_ROLE_LINK:
        case IG_A11Y_ROLE_COMBOBOX:
        case IG_A11Y_ROLE_TREEITEM:
            return true;
        default:
            return false;
    }
}

void  ig_shader_init_ctx(ig_ctx_t *ctx);
void  ig_shader_shutdown_ctx(ig_ctx_t *ctx);
void  ig_shader_cancel_scope_frames(ig_ctx_t *ctx, uint32_t scope_idx);
void  ig_shader_canvas_set_time(ig_ctx_t *ctx, ig_node_t node, float time_sec, float dt_sec);
void  ig_shader_canvas_attach_local_clock(ig_ctx_t *ctx, ig_node_t node, ig_sig_t animate_sig);

void  ig_layout_cancel_scope_obs(ig_ctx_t *ctx, uint32_t scope_idx);
void  ig_layout_cancel_node_obs(ig_ctx_t *ctx, ig_node_t node);
void  ig_layout_shutdown_ctx(ig_ctx_t *ctx);

void  ig_trace_record(ig_ctx_t *ctx, ig_trace_kind_t kind, uint32_t handle_raw,
                       uint32_t a, uint32_t b, uint64_t c);
void  ig_trace_shutdown_ctx(ig_ctx_t *ctx);

/* Optional Find-in-Page LTO dead-code-strip gate & render-plan quad helper */
extern uint32_t g_ig_find_hooks_registered;
/* Optional GPU Image Registry LTO dead-code-strip gate */
extern uint32_t g_ig_image_hooks_registered;
/* Optional Custom GPU Shader LTO dead-code-strip gate */
extern uint32_t g_ig_shader_hooks_registered;
extern uint32_t g_ig_runtime_glsl_registered;
/* Optional Immediate-Inside-Retained 2D Canvas LTO dead-code-strip gate */
extern uint32_t g_ig_canvas_hooks_registered;
void  ig_canvas_hook_retain_(void);
void  ig_canvas_hook_release_(void);

/* Optional Baseline Alignment & Extended Typography LTO dead-code-strip gates */
extern uint32_t g_ig_baseline_hooks_registered;
extern uint32_t g_ig_typo_ext_registered;
extern uint32_t g_ig_doc_hooks_registered;
extern uint32_t g_ig_textbox_registered;
extern uint32_t g_ig_spans_registered;
extern uint32_t g_ig_wrapped_spans_registered;
extern uint32_t g_ig_span_pills_registered;
extern uint32_t g_ig_span_links_registered;
extern uint32_t g_ig_href_registered;
extern uint32_t g_ig_router_hooks_registered;
extern uint32_t g_ig_trace_registered;
extern uint32_t g_ig_drs_registered;
extern uint32_t g_ig_frame_subs_registered;
extern uint32_t g_ig_sticky_hooks_registered;
extern uint32_t g_ig_vector_node_registered;
extern uint32_t g_ig_sel_text_registered;
extern uint32_t g_ig_blur_registered;
typedef ig_vec2_t (*ig_grid_fit_measure_fn_t)(void *fit_env_ptr, uint32_t idx, float inner_avail_w, float inner_avail_h,
                                              bool shrink_w, bool shrink_h, uint32_t depth,
                                              ig_vec2_t (*measure_child)(void *fit_env, uint32_t c, float cw, float ch,
                                                                         bool sw, bool sh, uint32_t d));
struct ig_ab_registry {
    bool              enabled;
    bool              in_reload;
    uint32_t          count;
    int32_t           active_idx;
    int32_t           version;
    ig_sig_t          version_sig;
    ig_ab_item_info_t items[IG_AB_MAX_ITEMS];
    bool              seen[IG_AB_MAX_ITEMS];
};

static inline void ig_ab_bump_version_(ig_ctx_t *ctx, ig_ab_registry_t *ab) {
    if (!ctx || !ab) return;
    ab->version++;
    if (!ig_sig_is_null(ab->version_sig)) {
        ig_sig_set_i32(ctx, ab->version_sig, ab->version);
    }
}

typedef uint32_t (*ig_image_drain_fn_t)(ig_ctx_t *ctx, ig_image_sync_cb_t cb, void *ud);
extern ig_image_drain_fn_t g_ig_image_drain_fn;

typedef bool (*ig_inflate_raw_fn_t)(const uint8_t *src, size_t src_len,
                                    uint8_t *dst, size_t dst_cap, size_t *out_len);
extern ig_inflate_raw_fn_t g_ig_shader_inflate_fn;
void ig_shader_enable_wasm_deflate_(void);
void ig_shader_rec_free_payload_(const ig_alloc_t *a, ig_shader_rec_t *r);
bool ig_shader_resolve_(const ig_ctx_t *ctx, ig_shader_t sh, uint32_t *out_idx);
bool ig_frame_sub_resolve_(const ig_ctx_t *ctx, ig_frame_sub_t sub, uint32_t *out_idx);
void ig_frame_sub_release_idx_(ig_ctx_t *ctx, uint32_t idx);

extern ig_grid_fit_measure_fn_t g_ig_grid_fit_measure_fn;
extern uint32_t g_ig_grid_hooks_registered;
void  ig_render_plan_push_highlight_rect(ig_render_plan_t *plan, ig_node_t node,
                                         ig_rect_t rect, float radius,
                                         ig_rgba_t fill, float border_w, ig_rgba_t border);
ig_render_cmd_t *ig_render_plan_push_cmd(ig_render_plan_t *plan, ig_cmd_kind_t kind, ig_node_t node);
uint32_t         ig_render_plan_copy_text(ig_render_plan_t *plan, const char *s, uint32_t len);

char *ig_strdup_alloc(const ig_alloc_t *a, const char *s);
char *ig_strndup_alloc(const ig_alloc_t *a, const char *s, size_t len);
void *ig_grow_array_raw(const ig_alloc_t *a, void *ptr, uint32_t old_cap, uint32_t new_cap, size_t elem_sz);
bool  ig_u32_vec_push(const ig_alloc_t *a, ig_u32_vec_t *v, uint32_t val);
void  ig_u32_vec_remove_swap(ig_u32_vec_t *v, uint32_t val);

void ig_shader_canvas_bind_imgs_(ig_ctx_t *ctx, ig_node_t node, ig_sig_t sig_a, ig_sig_t sig_b);

#endif /* IGNI_INTERNAL_H */
