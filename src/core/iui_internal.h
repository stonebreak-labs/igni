#ifndef IGNITE_UI_INTERNAL_H
#define IGNITE_UI_INTERNAL_H

#include "igniteui/igniteui.h"

/* ==================== Shared Internal Constants ==================== */

#define IUI_INVALID_IDX  0xFFFFFFFFu
#define IUI_OBS_EFFECT   0x80000000u  /* high bit tags observer handle as iui_effect_t vs iui_sig_t memo */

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
    bool                fixed_box;
    iui_text_overflow_t overflow;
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

    /* Topology SoA */
    uint32_t          *parent;
    uint32_t          *first_child;
    uint32_t          *last_child;
    uint32_t          *prev_sib;
    uint32_t          *next_sib;
    uint32_t          *child_count;
    iui_scope_t       *scope;
    uint32_t          *scope_prev;
    uint32_t          *scope_next;
    iui_scope_t       *owned_scope; /* optional scope destroyed when node is destroyed */
    uint16_t          *generation;
    uint8_t           *alive;
    uint8_t           *dirty;
    uint32_t          *window_idx;
    iui_node_kind_t   *kind;
    uint64_t          *user_id;

    /* Layout / Style / Content / A11y / Event SoA */
    iui_layout_in_t   *layout_in;
    iui_layout_out_t  *layout_out;
    iui_style_t       *style;
    iui_node_content_t *content;
    iui_node_a11y_t   *a11y;
    uint32_t          *ev_head;
    uint8_t           *draggable;
    uint64_t          *drag_type;
    void             **drag_payload;
} iui_nodes_soa_t;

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
} iui_scopes_soa_t;

/* Reactive Signals & Memos */
typedef enum {
    IUI_REACT_CLEAN = 0,
    IUI_REACT_CHECK = 1,
    IUI_REACT_DIRTY = 2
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
    iui_anims_soa_t      anims;
    iui_docs_pool_t      docs;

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
    bool                 keyboard_mode;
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

    /* Motion */
    bool                 calm_motion;

    /* Persistent A11y Incremental Change Log */
    iui_a11y_change_t   *a11y_changes;
    uint32_t             a11y_change_count;
    uint32_t             a11y_change_cap;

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

    /* Portable fallback clipboard & registered Element Inspector */
    iui_str_buf_t        clipboard_buf;
    void                *inspector_ptr;

    /* Per-layer active overlay counts for strict single-layer Escape dismissal hierarchy */
    uint16_t             overlay_open[IUI_OVL_COUNT];

    /* Optional causal trace ring buffer (0 overhead when disabled) */
    bool                 trace_enabled;
    iui_trace_ev_t      *trace_ring;
    uint32_t             trace_cap;
    uint32_t             trace_head;
    uint32_t             trace_count;
    uint64_t             trace_total;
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

/* Internal module init/shutdown/cleanup hooks */
void  iui_signal_init_ctx(iui_ctx_t *ctx);
void  iui_signal_shutdown_ctx(iui_ctx_t *ctx);
void  iui_signal_register_node(iui_ctx_t *ctx, uint32_t node_idx);
void  iui_signal_unregister_node(iui_ctx_t *ctx, uint32_t node_idx);
void  iui_signal_attach_owned_scope(iui_ctx_t *ctx, iui_node_t node, iui_scope_t scope);

void  iui_async_init_ctx(iui_ctx_t *ctx);
void  iui_async_shutdown_ctx(iui_ctx_t *ctx);
void  iui_async_cancel_scope_timers(iui_ctx_t *ctx, uint32_t scope_idx);

void  iui_anim_init_ctx(iui_ctx_t *ctx);
void  iui_anim_shutdown_ctx(iui_ctx_t *ctx);
void  iui_anim_cancel_for_node(iui_ctx_t *ctx, iui_node_t node);

void  iui_event_shutdown_ctx(iui_ctx_t *ctx);
void  iui_event_on_node_destroyed(iui_ctx_t *ctx, uint32_t node_idx, iui_node_t handle);
void  iui_event_cancel_scope_listeners(iui_ctx_t *ctx, uint32_t scope_idx);
bool  iui_node_is_tactile(const iui_ctx_t *ctx, uint32_t node_idx);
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

void  iui_theme_init_ctx(iui_ctx_t *ctx);

void  iui_doc_init_ctx(iui_ctx_t *ctx);
void  iui_doc_shutdown_ctx(iui_ctx_t *ctx);

void  iui_trace_record(iui_ctx_t *ctx, iui_trace_kind_t kind, uint32_t handle_raw,
                       uint32_t a, uint32_t b, uint64_t c);
void  iui_trace_shutdown_ctx(iui_ctx_t *ctx);

char *iui_strdup_alloc(const iui_alloc_t *a, const char *s);
char *iui_strndup_alloc(const iui_alloc_t *a, const char *s, size_t len);
bool  iui_u32_vec_push(const iui_alloc_t *a, iui_u32_vec_t *v, uint32_t val);
void  iui_u32_vec_remove_swap(iui_u32_vec_t *v, uint32_t val);

#endif /* IGNITE_UI_INTERNAL_H */
