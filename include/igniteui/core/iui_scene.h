#ifndef IGNITE_UI_SCENE_H
#define IGNITE_UI_SCENE_H

#include "iui_types.h"
#include "iui_theme.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== 3-Phase Dirty Flags ==================== */
#define IUI_DIRTY_NONE          0u
#define IUI_DIRTY_PAINT         (1u << 0) /* color/opacity/shadow/transform: 0 layout work! */
#define IUI_DIRTY_LAYOUT        (1u << 1) /* geometry/text/children/sizing changed */
#define IUI_DIRTY_SUBTREE       (1u << 2) /* descendant needs layout */
#define IUI_DIRTY_A11Y          (1u << 3) /* semantic a11y metadata changed */
#define IUI_DIRTY_PAINT_SUBTREE (1u << 4) /* descendant needs paint */

/* ==================== Node Kinds & Enums ==================== */

typedef enum {
    IUI_NODE_BOX = 0,
    IUI_NODE_TEXT,
    IUI_NODE_ICON,
    IUI_NODE_IMAGE,
    IUI_NODE_VECTOR,
    IUI_NODE_CUSTOM,
    IUI_NODE_SHADER
} iui_node_kind_t;

typedef enum {
    IUI_DISPLAY_FLEX = 0,
    IUI_DISPLAY_GRID,
    IUI_DISPLAY_NONE
} iui_display_t;

typedef enum {
    IUI_DIR_AUTO = 0,
    IUI_DIR_ROW,
    IUI_DIR_COL,
    IUI_DIR_ROW_REV,
    IUI_DIR_COL_REV
} iui_flex_dir_t;

typedef enum {
    IUI_ALIGN_AUTO = 0,
    IUI_START,
    IUI_CENTER,
    IUI_END,
    IUI_STRETCH,
    IUI_SPACE_BETWEEN,
    IUI_SPACE_AROUND,
    IUI_SPACE_EVENLY
} iui_align_t;

typedef enum {
    IUI_POS_RELATIVE = 0,
    IUI_POS_ABSOLUTE,
    IUI_POS_ANCHORED
} iui_pos_mode_t;

typedef enum {
    IUI_SIDE_BOTTOM = 0,
    IUI_SIDE_TOP,
    IUI_SIDE_LEFT,
    IUI_SIDE_RIGHT
} iui_side_t;

typedef enum {
    IUI_BG_NONE = 0,
    IUI_BG_SOLID,
    IUI_BG_LINEAR_GRAD,
    IUI_BG_RADIAL_GRAD
} iui_bg_kind_t;

typedef enum {
    IUI_PE_AUTO = 0,
    IUI_PE_NONE,
    IUI_PE_BOX_ONLY
} iui_pointer_events_t;

typedef enum {
    IUI_FIT_CONTAIN = 0,
    IUI_FIT_COVER,
    IUI_FIT_FILL
} iui_image_fit_t;

typedef enum {
    IUI_TEXT_OVERFLOW_DEFAULT = 0,
    IUI_TEXT_ELLIPSIS
} iui_text_overflow_t;

typedef enum {
    IUI_TEXT_LEFT = 0,
    IUI_TEXT_CENTER,
    IUI_TEXT_RIGHT
} iui_text_align_t;

/* ==================== Grid Track & Layout Input ==================== */

#define IUI_GRID_MAX_TRACKS 16u

typedef enum {
    IUI_TRACK_PX = 0,
    IUI_TRACK_REM,
    IUI_TRACK_PCT,
    IUI_TRACK_FR,
    IUI_TRACK_AUTO,
    IUI_TRACK_MINMAX
} iui_track_kind_t;

typedef struct {
    iui_track_kind_t kind;
    float            val;
    iui_track_kind_t min_kind; /* for MINMAX: PX, REM, PCT */
    float            min_val;
    iui_track_kind_t max_kind; /* for MINMAX: PX, REM, PCT, FR */
    float            max_val;
} iui_grid_track_t;

typedef struct {
    iui_display_t  display;
    iui_flex_dir_t dir;
    bool           wrap;
    iui_align_t    justify;
    iui_align_t    align_items;
    iui_align_t    align_self;
    iui_align_t    align_content;

    float          flex_grow;
    float          flex_shrink;     /* default 1.0f */
    iui_len_t      flex_basis;

    iui_len_t      width;
    iui_len_t      height;
    iui_len_t      min_w;
    iui_len_t      max_w;
    iui_len_t      min_h;
    iui_len_t      max_h;

    iui_edges_t    pad;
    iui_edges_t    margin;
    iui_len_t      gap_x;
    iui_len_t      gap_y;

    /* CSS Grid */
    uint8_t          grid_col_count;
    uint8_t          grid_row_count;
    bool             grid_auto_fit;
    iui_grid_track_t grid_auto_fit_track;
    iui_grid_track_t grid_cols[IUI_GRID_MAX_TRACKS];
    iui_grid_track_t grid_rows[IUI_GRID_MAX_TRACKS];
    uint8_t          grid_col_start; /* 0 = auto, 1-based */
    uint8_t          grid_row_start; /* 0 = auto, 1-based */
    uint8_t          grid_col_span;  /* 0 or 1 = 1 */
    uint8_t          grid_row_span;  /* 0 or 1 = 1 */

    /* Positioning & Anchored Floating */
    iui_pos_mode_t pos;
    iui_len_t      inset_x;
    iui_len_t      inset_y;
    iui_node_t     anchor;
    iui_side_t     anchor_side;
    iui_align_t    anchor_align;
    float          anchor_offset_px;
    bool           flip_clamp;

    /* Scroll & Clip */
    bool           scroll_x;
    bool           scroll_y;
    bool           clip_overflow;
    bool           auto_gutter; /* auto-reserve right/bottom gutter when overflowing */

    /* Declarative Responsive Breakpoints (0 = unset/any; use IUI_FROM_BP / IUI_UNTIL_BP / IUI_BELOW_BP) */
    iui_bp_rule_t  show_from_bp;
    iui_bp_rule_t  show_until_bp;
    iui_bp_rule_t  stack_below_bp;
} iui_layout_in_t;

typedef struct {
    iui_rect_t rect;
    iui_rect_t clip_rect;
    float      content_w;
    float      content_h;
    float      gutter_r;
    float      gutter_b;
    float      scroll_x;
    float      scroll_y;
    float      scroll_target_x;
    float      scroll_target_y;

    /* Per-node measurement & placement cache */
    float      cache_avail_w;
    float      cache_avail_h;
    float      measure_rem_px;
    float      cache_out_w;
    float      cache_out_h;
    float      place_rem_px;
    bool       scroll_anim_active;
    bool       measure_valid;
    bool       place_valid;
} iui_layout_out_t;

/* ==================== Visual Style & Rich Content ==================== */

typedef struct {
    iui_rgba_t color;
    float      pos; /* 0.0 .. 1.0 */
} iui_grad_stop_t;

typedef struct {
    bool            enabled;
    float           ox;
    float           oy;
    float           blur;
    float           spread;
    iui_rgba_t      color;
} iui_shadow_t;

typedef struct {
    iui_bg_kind_t        bg_kind;
    iui_color_tok_t      bg_tok;
    iui_rgba_t           bg_color;
    float                grad_angle_deg;
    uint8_t              grad_stop_count;
    iui_grad_stop_t      grad_stops[4];

    float                border_w;
    iui_color_tok_t      border_tok;
    iui_rgba_t           border_color;
    iui_radii_t          radius;

    iui_elev_t           elev;
    iui_shadow_t         shadow;
    float                inner_rim;         /* 0 = off; >0 = analytical curved 1px inner top specular rim (0..1) */
    bool                 tactile_sheen;     /* subtle convex vertical studio-light bevel sheen on buttons/pills */

    float                opacity;           /* 0..1, default 1.0f */
    bool                 has_transform;
    iui_affine2d_t       transform;
    float                backdrop_blur_px;
    bool                 glass_crystal;
    float                glass_bevel_px;

    int16_t              z_index;
    iui_pointer_events_t pointer_events;
    iui_cursor_t         cursor;
    bool                 focus_ring_enabled;

    /* Paint-only fractional rect / thumb modulation (0 layout passes, 100% resize-proof) */
    bool                 use_paint_frac;
    bool                 paint_from_bottom;
    float                paint_w_frac;      /* [0..1] width multiplier */
    float                paint_h_frac;      /* [0..1] height multiplier */
    bool                 use_paint_slide;
    float                paint_slide_x;     /* [0..1] horizontal travel inside parent */
    float                paint_slide_y;     /* [0..1] upward travel inside parent */
} iui_style_t;

typedef struct {
    uint32_t        start;        /* byte offset into node text */
    uint32_t        len;          /* byte length */
    iui_color_tok_t fg_tok;
    iui_rgba_t      fg_color;
    iui_color_tok_t bg_tok;       /* optional pill background token (IUI_TOK_NONE = none) */
    iui_rgba_t      bg_color;     /* resolved or explicit pill background RGBA */
    float           bg_radius_px; /* 0 = auto crisp ~4px rounded pill when bg active */
    bool            bold;
    bool            italic;
    bool            underline;
    bool            monospace;
    uint32_t        link_id;      /* 0 = plain styled text, != 0 = clickable inline link */
} iui_text_span_t;

typedef struct {
    float left_outer;   /* horizontal breathing gap before pill left edge (logical px) */
    float left_inner;   /* horizontal inner padding between pill left edge and text (logical px) */
    float right_inner;  /* horizontal inner padding between text and pill right edge (logical px) */
    float right_outer;  /* horizontal breathing gap after pill right edge (logical px) */
} iui_span_pill_insets_t;

static inline bool iui_span_has_pill(const iui_text_span_t *sp) {
    return sp != NULL && (sp->bg_tok != IUI_TOK_NONE || sp->bg_color.a > 0.001f);
}

/* Single source of truth for optically balanced inline monospace code-chip sizing
 * (0.88x of base font size when monospace sits inside proportional prose), shared across
 * core layout measurement, event hit-testing/selection, Vulkan, and WebAssembly renderers. */
static inline float iui_span_font_px(const iui_text_span_t *sp, float base_fpx, bool base_mono) {
    if (sp && sp->monospace && !base_mono) {
        float s = (float)(int)(base_fpx * 0.88f + 0.5f);
        return s < 10.0f ? 10.0f : s;
    }
    return base_fpx;
}

/* Single source of truth for inline pill-backed span horizontal insets shared across
 * core layout measurement, event hit-testing/selection, Vulkan, and WebAssembly renderers. */
static inline iui_span_pill_insets_t iui_span_pill_insets(const iui_text_span_t *sp,
                                                          uint32_t run_start,
                                                          uint32_t run_end,
                                                          float rfpx) {
    iui_span_pill_insets_t out = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (!iui_span_has_pill(sp) || run_end <= run_start) return out;
    float eff = rfpx > 1.0f ? (rfpx < 256.0f ? rfpx : 256.0f) : 14.0f;
    float inner = (float)(int)(eff * 0.22f + 0.5f);
    if (inner < 2.5f) inner = 2.5f;
    float outer = (float)(int)(eff * 0.08f + 0.5f);
    if (outer < 1.0f) outer = 1.0f;
    if (run_start == sp->start) {
        out.left_outer = outer;
        out.left_inner = inner;
    }
    if (run_end == sp->start + sp->len) {
        out.right_inner = inner;
        out.right_outer = outer;
    }
    return out;
}

typedef void (*iui_span_click_fn)(iui_ctx_t *ctx, iui_node_t node, uint32_t link_id, void *ud);

typedef enum {
    IUI_PATH_MOVE_TO = 0,
    IUI_PATH_LINE_TO,
    IUI_PATH_QUAD_TO,
    IUI_PATH_CUBIC_TO,
    IUI_PATH_CLOSE
} iui_path_op_t;

typedef struct {
    iui_path_op_t op;
    float         x0, y0;
    float         x1, y1;
    float         x2, y2;
} iui_path_cmd_t;

/* ==================== Context & Window Lifecycle ==================== */

iui_ctx_t *iui_ctx_create(void);
iui_ctx_t *iui_ctx_create_with_alloc(iui_alloc_t alloc);
void       iui_ctx_destroy(iui_ctx_t *ctx);

/* Begin/end frame guard (ensures theme updates commit atomically between frames) */
void       iui_frame_begin(iui_ctx_t *ctx);
void       iui_frame_end(iui_ctx_t *ctx);

/* Multi-window / native popup handles */
iui_win_t  iui_win_create(iui_ctx_t *ctx, const char *title, float w, float h, float dpi_scale);
iui_win_t  iui_win_create_popup(iui_ctx_t *ctx, iui_win_t parent_win, iui_rect_t anchor_rect,
                                float w, float h);
void       iui_win_destroy(iui_ctx_t *ctx, iui_win_t win);
bool       iui_win_is_alive(const iui_ctx_t *ctx, iui_win_t win);
void       iui_win_resize(iui_ctx_t *ctx, iui_win_t win, float w, float h, float dpi_scale);
iui_node_t iui_win_root(const iui_ctx_t *ctx, iui_win_t win);
void       iui_win_size(const iui_ctx_t *ctx, iui_win_t win, float *out_w, float *out_h);
float      iui_win_dpi_scale(const iui_ctx_t *ctx, iui_win_t win);
iui_sig_t  iui_win_size_signal(const iui_ctx_t *ctx, iui_win_t win);
iui_sig_t  iui_win_bp_signal(const iui_ctx_t *ctx, iui_win_t win);
float      iui_win_width_rem(const iui_ctx_t *ctx, iui_win_t win);

/* Subtree breakpoint scoping & visibility queries (supports preview frames like Workbench/Studio) */
void       iui_node_set_bp_scope_width(iui_ctx_t *ctx, iui_node_t node, float width_px);
float      iui_node_bp_width_px(const iui_ctx_t *ctx, iui_node_t node);
float      iui_node_bp_width_rem(const iui_ctx_t *ctx, iui_node_t node);
iui_bp_t   iui_node_breakpoint(const iui_ctx_t *ctx, iui_node_t node);
bool       iui_node_is_visible(const iui_ctx_t *ctx, iui_node_t node);

/* Overlay portal containment boundary (drawers/modals/popovers/selects stay inside nearest portal root) */
void       iui_node_set_portal_root(iui_ctx_t *ctx, iui_node_t node, bool enabled);
bool       iui_node_is_portal_root(const iui_ctx_t *ctx, iui_node_t node);

/* ==================== Retained Node CRUD & Tree Operations ==================== */

bool       iui_nodes_reserve(iui_ctx_t *ctx, uint32_t capacity);
iui_node_t iui_node_create(iui_ctx_t *ctx, iui_node_kind_t kind);
bool       iui_node_is_alive(const iui_ctx_t *ctx, iui_node_t node);
uint32_t   iui_node_alive_count(const iui_ctx_t *ctx);

bool       iui_node_append(iui_ctx_t *ctx, iui_node_t parent, iui_node_t child);
bool       iui_node_insert_before(iui_ctx_t *ctx, iui_node_t parent, iui_node_t child, iui_node_t before);
bool       iui_node_remove(iui_ctx_t *ctx, iui_node_t child);
void       iui_node_clear_children(iui_ctx_t *ctx, iui_node_t parent);
void       iui_node_destroy(iui_ctx_t *ctx, iui_node_t node);

/* Tree traversal */
iui_node_t iui_node_parent(const iui_ctx_t *ctx, iui_node_t node);
iui_node_t iui_node_first_child(const iui_ctx_t *ctx, iui_node_t node);
iui_node_t iui_node_last_child(const iui_ctx_t *ctx, iui_node_t node);
iui_node_t iui_node_next_sibling(const iui_ctx_t *ctx, iui_node_t node);
iui_node_t iui_node_prev_sibling(const iui_ctx_t *ctx, iui_node_t node);
uint32_t   iui_node_child_count(const iui_ctx_t *ctx, iui_node_t node);
iui_node_kind_t iui_node_kind(const iui_ctx_t *ctx, iui_node_t node);
iui_scope_t     iui_node_scope(const iui_ctx_t *ctx, iui_node_t node);
iui_win_t       iui_node_window(const iui_ctx_t *ctx, iui_node_t node);
void            iui_node_set_user_id(iui_ctx_t *ctx, iui_node_t node, uint64_t user_id);
uint64_t        iui_node_user_id(const iui_ctx_t *ctx, iui_node_t node);

/* Dirty flag management */
void       iui_node_mark_dirty(iui_ctx_t *ctx, iui_node_t node, uint8_t mask);
uint8_t    iui_node_dirty_mask(const iui_ctx_t *ctx, iui_node_t node);

/* Layout & Style accessors */
iui_layout_in_t        iui_layout_in_default(void);
iui_style_t            iui_style_default(void);
void                   iui_node_set_layout(iui_ctx_t *ctx, iui_node_t node, const iui_layout_in_t *in);
const iui_layout_in_t *iui_node_get_layout(const iui_ctx_t *ctx, iui_node_t node);
const iui_layout_out_t *iui_node_get_rect_out(const iui_ctx_t *ctx, iui_node_t node);
iui_rect_t             iui_node_rect(const iui_ctx_t *ctx, iui_node_t node);

/* Style setters — visual-only setters mark ONLY IUI_DIRTY_PAINT (0 layout work!) */
void               iui_node_set_style(iui_ctx_t *ctx, iui_node_t node, const iui_style_t *style);
const iui_style_t *iui_node_get_style(const iui_ctx_t *ctx, iui_node_t node);
void               iui_node_set_bg_color(iui_ctx_t *ctx, iui_node_t node, iui_rgba_t color);
void               iui_node_set_bg_tok(iui_ctx_t *ctx, iui_node_t node, iui_color_tok_t tok);
void               iui_node_set_opacity(iui_ctx_t *ctx, iui_node_t node, float opacity);
void               iui_node_set_transform(iui_ctx_t *ctx, iui_node_t node, iui_affine2d_t tf);
void               iui_node_set_shadow(iui_ctx_t *ctx, iui_node_t node, iui_shadow_t shadow);
void               iui_node_set_backdrop_blur(iui_ctx_t *ctx, iui_node_t node, float blur_px);
void               iui_node_set_glass_crystal(iui_ctx_t *ctx, iui_node_t node, bool enabled, float bevel_px);
void               iui_node_set_z_index(iui_ctx_t *ctx, iui_node_t node, int16_t z);
void               iui_node_set_pointer_events(iui_ctx_t *ctx, iui_node_t node, iui_pointer_events_t pe);
void               iui_node_set_scroll(iui_ctx_t *ctx, iui_node_t node, float sx, float sy);
void               iui_node_set_display(iui_ctx_t *ctx, iui_node_t node, iui_display_t display);

/* Text, Icon, Image & Vector Content */
void        iui_node_set_text(iui_ctx_t *ctx, iui_node_t node, const char *text);
void        iui_node_set_text_n(iui_ctx_t *ctx, iui_node_t node, const char *text, size_t len);
void        iui_node_set_text_paint_only(iui_ctx_t *ctx, iui_node_t node, const char *text);
void        iui_node_set_text_n_paint_only(iui_ctx_t *ctx, iui_node_t node, const char *text, size_t len);
void        iui_node_set_text_fixed_box(iui_ctx_t *ctx, iui_node_t node, bool fixed_box);
const char *iui_node_get_text(const iui_ctx_t *ctx, iui_node_t node);
void        iui_node_set_text_style(iui_ctx_t *ctx, iui_node_t node, iui_type_role_t role,
                                    iui_color_tok_t fg_tok, iui_rgba_t fg_color, bool wrap);
void        iui_node_set_fg_color(iui_ctx_t *ctx, iui_node_t node, iui_rgba_t color);
void        iui_node_set_fg_tok(iui_ctx_t *ctx, iui_node_t node, iui_color_tok_t tok);
void        iui_node_set_text_overflow(iui_ctx_t *ctx, iui_node_t node, iui_text_overflow_t overflow);
void        iui_node_set_text_align(iui_ctx_t *ctx, iui_node_t node, iui_text_align_t align);
bool        iui_node_is_text_truncated(const iui_ctx_t *ctx, iui_node_t node);
void        iui_node_set_text_spans(iui_ctx_t *ctx, iui_node_t node, const iui_text_span_t *spans, uint32_t count);
void        iui_node_set_span_click(iui_ctx_t *ctx, iui_node_t node, iui_span_click_fn fn, void *ud);
bool        iui_open_url(iui_ctx_t *ctx, const char *url);
void        iui_node_set_text_selectable(iui_ctx_t *ctx, iui_node_t node, bool selectable);
void        iui_node_set_text_selection(iui_ctx_t *ctx, iui_node_t node, uint32_t start, uint32_t end);
bool        iui_node_get_text_selection(const iui_ctx_t *ctx, iui_node_t node, uint32_t *out_lo, uint32_t *out_hi);
bool        iui_node_get_selected_text(const iui_ctx_t *ctx, iui_node_t node, iui_str_buf_t *out);

void        iui_node_set_icon(iui_ctx_t *ctx, iui_node_t node, iui_icon_t icon, float size_rem,
                              iui_color_tok_t fg_tok, iui_rgba_t fg_color);
void        iui_node_set_image(iui_ctx_t *ctx, iui_node_t node, uint32_t image_id,
                               iui_rgba_t tint, iui_image_fit_t fit, bool explicit_dimmed);
void        iui_node_set_vector(iui_ctx_t *ctx, iui_node_t node, const iui_path_cmd_t *cmds, uint32_t count,
                                iui_rgba_t fill, iui_rgba_t stroke, float stroke_w);
void        iui_node_set_vector_viewbox(iui_ctx_t *ctx, iui_node_t node, float vb_w, float vb_h);

/* CSS Grid track spec parser (e.g. "16rem 1fr", "repeat(auto-fit, minmax(14rem, 1fr))") */
bool        iui_grid_parse_tracks(const char *spec, iui_grid_track_t *out_tracks, uint8_t *out_count,
                                  bool *out_auto_fit, iui_grid_track_t *out_auto_fit_track);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_SCENE_H */
