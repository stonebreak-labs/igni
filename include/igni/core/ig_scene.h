#ifndef IGNI_SCENE_H
#define IGNI_SCENE_H

#include "ig_types.h"
#include "ig_theme.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== 3-Phase Dirty Flags ==================== */
#define IG_DIRTY_NONE          0u
#define IG_DIRTY_PAINT         (1u << 0) /* color/opacity/shadow/transform: 0 layout work! */
#define IG_DIRTY_LAYOUT        (1u << 1) /* geometry/text/children/sizing changed */
#define IG_DIRTY_SUBTREE       (1u << 2) /* descendant needs layout */
#define IG_DIRTY_A11Y          (1u << 3) /* semantic a11y metadata changed */
#define IG_DIRTY_PAINT_SUBTREE (1u << 4) /* descendant needs paint */

/* ==================== Node Kinds & Enums ==================== */

enum {
    IG_NODE_BOX = 0,
    IG_NODE_TEXT,
    IG_NODE_ICON,
    IG_NODE_IMAGE,
    IG_NODE_VECTOR,
    IG_NODE_CUSTOM,
    IG_NODE_SHADER
};
typedef uint8_t ig_node_kind_t;

enum {
    IG_DISPLAY_FLEX = 0,
    IG_DISPLAY_GRID,
    IG_DISPLAY_NONE
};
typedef uint8_t ig_display_t;

enum {
    IG_DIR_AUTO = 0,
    IG_DIR_ROW,
    IG_DIR_COL,
    IG_DIR_ROW_REV,
    IG_DIR_COL_REV
};
typedef uint8_t ig_flex_dir_t;

enum {
    IG_ALIGN_AUTO = 0,
    IG_START,
    IG_CENTER,
    IG_END,
    IG_STRETCH,
    IG_SPACE_BETWEEN,
    IG_SPACE_AROUND,
    IG_SPACE_EVENLY,
    IG_ALIGN_BASELINE
};
typedef uint8_t ig_align_t;

#define IG_BASELINE IG_ALIGN_BASELINE

enum {
    IG_WEIGHT_AUTO     = 0, /* keep role's default weight (e.g. H1=Bold, Body=Regular) */
    IG_WEIGHT_REGULAR  = 1, /* 400 */
    IG_WEIGHT_MEDIUM   = 2, /* 500 */
    IG_WEIGHT_SEMIBOLD = 3, /* 600 */
    IG_WEIGHT_BOLD     = 4  /* 700 */
};
typedef uint8_t ig_font_weight_t;

#define IG_WEIGHT_DEFAULT IG_WEIGHT_AUTO

enum {
    IG_POS_RELATIVE = 0,
    IG_POS_ABSOLUTE,
    IG_POS_ANCHORED,
    IG_POS_STICKY
};
typedef uint8_t ig_pos_mode_t;

enum {
    IG_SIDE_BOTTOM = 0,
    IG_SIDE_TOP,
    IG_SIDE_LEFT,
    IG_SIDE_RIGHT
};
typedef uint8_t ig_side_t;

enum {
    IG_BG_NONE = 0,
    IG_BG_SOLID,
    IG_BG_LINEAR_GRAD,
    IG_BG_RADIAL_GRAD,
    IG_BG_SHIMMER
};
typedef uint8_t ig_bg_kind_t;

enum {
    IG_PE_AUTO = 0,
    IG_PE_NONE,
    IG_PE_BOX_ONLY
};
typedef uint8_t ig_pointer_events_t;

enum {
    IG_FIT_CONTAIN = 0,
    IG_FIT_COVER,
    IG_FIT_FILL
};
typedef uint8_t ig_image_fit_t;

enum {
    IG_TEXT_OVERFLOW_DEFAULT = 0,
    IG_TEXT_ELLIPSIS
};
typedef uint8_t ig_text_overflow_t;

enum {
    IG_TEXT_LEFT = 0,
    IG_TEXT_CENTER,
    IG_TEXT_RIGHT
};
typedef uint8_t ig_text_align_t;

/* ==================== Grid Track & Layout Input ==================== */

#define IG_GRID_MAX_TRACKS 16u

enum {
    IG_TRACK_PX = 0,
    IG_TRACK_REM,
    IG_TRACK_PCT,
    IG_TRACK_FR,
    IG_TRACK_AUTO,
    IG_TRACK_MINMAX
};
typedef uint8_t ig_track_kind_t;

typedef struct {
    ig_track_kind_t kind;
    float            val;
    ig_track_kind_t min_kind; /* for MINMAX: PX, REM, PCT */
    float            min_val;
    ig_track_kind_t max_kind; /* for MINMAX: PX, REM, PCT, FR */
    float            max_val;
} ig_grid_track_t;

typedef struct {
    ig_display_t  display;
    ig_flex_dir_t dir;
    ig_align_t    justify;
    ig_align_t    align_items;
    ig_align_t    align_self;
    ig_align_t    align_content;

    float          flex_grow;
    float          flex_shrink;     /* default 1.0f */
    ig_len_t      flex_basis;

    ig_len_t      width;
    ig_len_t      height;
    ig_len_t      min_w;
    ig_len_t      max_w;
    ig_len_t      min_h;
    ig_len_t      max_h;

    ig_edges_t    pad;
    ig_edges_t    margin;
    ig_len_t      gap_x;
    ig_len_t      gap_y;

    /* CSS Grid */
    ig_grid_track_t grid_auto_fit_track;
    ig_grid_track_t grid_cols[IG_GRID_MAX_TRACKS];
    ig_grid_track_t grid_rows[IG_GRID_MAX_TRACKS];

    /* Positioning & Anchored Floating */
    ig_pos_mode_t pos;
    ig_edges_t    inset;            /* top/right/bottom/left insets for ABSOLUTE & STICKY */
    float         aspect_ratio;     /* optional width/height ratio (0 = off) */
    ig_len_t      inset_x;
    ig_len_t      inset_y;
    ig_node_t     anchor;
    ig_side_t     anchor_side;
    ig_align_t    anchor_align;
    float          anchor_offset_px;

    /* Packed 1-byte flags, grid indices & responsive breakpoints (16 B exact, 0 padding) */
    bool          wrap;
    uint8_t       grid_col_count;
    uint8_t       grid_row_count;
    bool          grid_auto_fit;
    uint8_t       grid_col_start;   /* 0 = auto, 1-based */
    uint8_t       grid_row_start;   /* 0 = auto, 1-based */
    uint8_t       grid_col_span;    /* 0 or 1 = 1 */
    uint8_t       grid_row_span;    /* 0 or 1 = 1 */
    bool          flip_clamp;
    bool          scroll_x;
    bool          scroll_y;
    bool          clip_overflow;
    bool          auto_gutter;      /* auto-reserve right/bottom gutter when overflowing */
    ig_bp_rule_t  show_from_bp;     /* 0 = unset/any; use IG_FROM_BP / IG_UNTIL_BP / IG_BELOW_BP */
    ig_bp_rule_t  show_until_bp;
    ig_bp_rule_t  stack_below_bp;
} ig_layout_in_t;

typedef struct {
    ig_rect_t rect;
    ig_rect_t clip_rect;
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
} ig_layout_out_t;

/* ==================== Visual Style & Rich Content ==================== */

typedef struct {
    ig_rgba_t color;
    float      pos; /* 0.0 .. 1.0 */
} ig_grad_stop_t;

typedef struct {
    bool            enabled;
    float           ox;
    float           oy;
    float           blur;
    float           spread;
    ig_rgba_t      color;
} ig_shadow_t;

typedef struct {
    ig_bg_kind_t        bg_kind;
    ig_color_tok_t      bg_tok;
    ig_rgba_t           bg_color;
    float                grad_angle_deg;
    uint8_t              grad_stop_count;
    ig_grad_stop_t      grad_stops[4];

    float                border_w;
    ig_color_tok_t      border_tok;
    ig_rgba_t           border_color;
    ig_radii_t          radius;

    ig_elev_t           elev;
    ig_shadow_t         shadow;
    float                inner_rim;         /* 0 = off; >0 = analytical curved 1px inner top specular rim (0..1) */
    bool                 tactile_sheen;     /* subtle convex vertical studio-light bevel sheen on buttons/pills */

    float                opacity;           /* 0..1, default 1.0f */
    bool                 has_transform;
    ig_affine2d_t       transform;
    float                backdrop_blur_px;
    bool                 glass_crystal;
    float                glass_bevel_px;

    int16_t              z_index;
    ig_pointer_events_t pointer_events;
    ig_cursor_t         cursor;
    bool                 focus_ring_enabled;

    /* Paint-only fractional rect / thumb modulation (0 layout passes, 100% resize-proof) */
    bool                 use_paint_frac;
    bool                 paint_from_bottom;
    float                paint_w_frac;      /* [0..1] width multiplier */
    float                paint_h_frac;      /* [0..1] height multiplier */
    bool                 use_paint_slide;
    float                paint_slide_x;     /* [0..1] horizontal travel inside parent */
    float                paint_slide_y;     /* [0..1] upward travel inside parent */
} ig_style_t;

typedef struct {
    uint32_t        start;        /* byte offset into node text */
    uint32_t        len;          /* byte length */
    ig_color_tok_t fg_tok;
    ig_rgba_t      fg_color;
    ig_color_tok_t bg_tok;       /* optional pill background token (IG_TOK_NONE = none) */
    ig_rgba_t      bg_color;     /* resolved or explicit pill background RGBA */
    float           bg_radius_px; /* 0 = auto crisp ~4px rounded pill when bg active */
    bool            bold;
    bool            italic;
    bool            underline;
    bool            monospace;
    uint32_t        link_id;      /* 0 = plain styled text, != 0 = clickable inline link */
} ig_text_span_t;

typedef struct {
    float left_outer;   /* horizontal breathing gap before pill left edge (logical px) */
    float left_inner;   /* horizontal inner padding between pill left edge and text (logical px) */
    float right_inner;  /* horizontal inner padding between text and pill right edge (logical px) */
    float right_outer;  /* horizontal breathing gap after pill right edge (logical px) */
} ig_span_pill_insets_t;

static inline bool ig_span_has_pill(const ig_text_span_t *sp) {
    return sp != NULL && (sp->bg_tok != IG_TOK_NONE || sp->bg_color.a > 0.001f);
}

/* Single source of truth for optically balanced inline monospace code-chip sizing
 * (0.88x of base font size when monospace sits inside proportional prose), shared across
 * core layout measurement, event hit-testing/selection, Vulkan, and WebAssembly renderers. */
static inline float ig_span_font_px(const ig_text_span_t *sp, float base_fpx, bool base_mono) {
    if (sp && sp->monospace && !base_mono) {
        float s = (float)(int)(base_fpx * 0.88f + 0.5f);
        return s < 10.0f ? 10.0f : s;
    }
    return base_fpx;
}

/* Single source of truth for inline pill-backed span horizontal insets shared across
 * core layout measurement, event hit-testing/selection, Vulkan, and WebAssembly renderers. */
static inline ig_span_pill_insets_t ig_span_pill_insets(const ig_text_span_t *sp,
                                                          uint32_t run_start,
                                                          uint32_t run_end,
                                                          float rfpx) {
    ig_span_pill_insets_t out = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (!ig_span_has_pill(sp) || run_end <= run_start) return out;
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

typedef void (*ig_span_click_fn)(ig_ctx_t *ctx, ig_node_t node, uint32_t link_id, void *ud);

enum {
    IG_PATH_MOVE_TO = 0,
    IG_PATH_LINE_TO,
    IG_PATH_QUAD_TO,
    IG_PATH_CUBIC_TO,
    IG_PATH_CLOSE
};
typedef uint8_t ig_path_op_t;

typedef struct {
    ig_path_op_t op;
    float         x0, y0;
    float         x1, y1;
    float         x2, y2;
} ig_path_cmd_t;

/* ==================== Context & Window Lifecycle ==================== */

ig_ctx_t *ig_ctx_create(void);
ig_ctx_t *ig_ctx_create_with_alloc(ig_alloc_t alloc);
void       ig_ctx_destroy(ig_ctx_t *ctx);

/* Begin/end frame guard (ensures theme updates commit atomically between frames) */
void       ig_frame_begin(ig_ctx_t *ctx);
void       ig_frame_end(ig_ctx_t *ctx);

/* Multi-window / native popup handles */
ig_win_t  ig_win_create(ig_ctx_t *ctx, const char *title, float w, float h, float dpi_scale);
ig_win_t  ig_win_create_popup(ig_ctx_t *ctx, ig_win_t parent_win, ig_rect_t anchor_rect,
                                float w, float h);
void       ig_win_destroy(ig_ctx_t *ctx, ig_win_t win);
bool       ig_win_is_alive(const ig_ctx_t *ctx, ig_win_t win);
void       ig_win_resize(ig_ctx_t *ctx, ig_win_t win, float w, float h, float dpi_scale);
ig_node_t ig_win_root(const ig_ctx_t *ctx, ig_win_t win);
void       ig_win_size(const ig_ctx_t *ctx, ig_win_t win, float *out_w, float *out_h);
float      ig_win_dpi_scale(const ig_ctx_t *ctx, ig_win_t win);
ig_sig_t  ig_win_size_signal(const ig_ctx_t *ctx, ig_win_t win);
ig_sig_t  ig_win_bp_signal(const ig_ctx_t *ctx, ig_win_t win);
float      ig_win_width_rem(const ig_ctx_t *ctx, ig_win_t win);

/* Subtree breakpoint scoping & visibility queries (supports preview frames like Workbench/Studio) */
void       ig_node_set_bp_scope_width(ig_ctx_t *ctx, ig_node_t node, float width_px);
float      ig_node_bp_width_px(const ig_ctx_t *ctx, ig_node_t node);
float      ig_node_bp_width_rem(const ig_ctx_t *ctx, ig_node_t node);
ig_bp_t   ig_node_breakpoint(const ig_ctx_t *ctx, ig_node_t node);
bool       ig_node_is_visible(const ig_ctx_t *ctx, ig_node_t node);

/* Overlay portal containment boundary (drawers/modals/popovers/selects stay inside nearest portal root) */
void       ig_node_set_portal_root(ig_ctx_t *ctx, ig_node_t node, bool enabled);
bool       ig_node_is_portal_root(const ig_ctx_t *ctx, ig_node_t node);

/* Scoped subtree accent override (cold style_ext pool, 0 B hot_slab growth, 0 layout passes) */
void               ig_node_set_accent(ig_ctx_t *ctx, ig_node_t node, const ig_rgba_t *accent_or_null);
const ig_tokens_t *ig_node_tokens(const ig_ctx_t *ctx, ig_node_t node, ig_tokens_t *scratch);

/* ==================== Retained Node CRUD & Tree Operations ==================== */

bool       ig_nodes_reserve(ig_ctx_t *ctx, uint32_t capacity);
ig_node_t ig_node_create(ig_ctx_t *ctx, ig_node_kind_t kind);
bool       ig_node_is_alive(const ig_ctx_t *ctx, ig_node_t node);
uint32_t   ig_node_alive_count(const ig_ctx_t *ctx);

bool       ig_node_append(ig_ctx_t *ctx, ig_node_t parent, ig_node_t child);
bool       ig_node_insert_before(ig_ctx_t *ctx, ig_node_t parent, ig_node_t child, ig_node_t before);
bool       ig_node_remove(ig_ctx_t *ctx, ig_node_t child);
void       ig_node_clear_children(ig_ctx_t *ctx, ig_node_t parent);
void       ig_node_destroy(ig_ctx_t *ctx, ig_node_t node);

/* Tree traversal */
ig_node_t ig_node_parent(const ig_ctx_t *ctx, ig_node_t node);
ig_node_t ig_node_first_child(const ig_ctx_t *ctx, ig_node_t node);
ig_node_t ig_node_last_child(const ig_ctx_t *ctx, ig_node_t node);
ig_node_t ig_node_next_sibling(const ig_ctx_t *ctx, ig_node_t node);
ig_node_t ig_node_prev_sibling(const ig_ctx_t *ctx, ig_node_t node);
uint32_t   ig_node_child_count(const ig_ctx_t *ctx, ig_node_t node);
ig_node_kind_t ig_node_kind(const ig_ctx_t *ctx, ig_node_t node);
ig_scope_t     ig_node_scope(const ig_ctx_t *ctx, ig_node_t node);
ig_win_t       ig_node_window(const ig_ctx_t *ctx, ig_node_t node);
void            ig_node_set_user_id(ig_ctx_t *ctx, ig_node_t node, uint64_t user_id);
uint64_t        ig_node_user_id(const ig_ctx_t *ctx, ig_node_t node);

/* Dirty flag management */
void       ig_node_mark_dirty(ig_ctx_t *ctx, ig_node_t node, uint8_t mask);
uint8_t    ig_node_dirty_mask(const ig_ctx_t *ctx, ig_node_t node);

/* Layout & Style accessors */
ig_layout_in_t        ig_layout_in_default(void);
ig_style_t            ig_style_default(void);
void                   ig_node_set_layout(ig_ctx_t *ctx, ig_node_t node, const ig_layout_in_t *in);
void                   ig_node_set_layout_core_(ig_ctx_t *ctx, ig_node_t node, const ig_layout_in_t *in);
void                   ig_sticky_register_(ig_ctx_t *ctx);
void                   ig_baseline_register_(ig_ctx_t *ctx);
void                   ig_grid_register_(ig_ctx_t *ctx);
#if (defined(__GNUC__) || defined(__clang__)) && defined(__OPTIMIZE__)
static inline __attribute__((always_inline)) void ig_node_set_layout_dispatch_(
    ig_ctx_t *ctx, ig_node_t node, const ig_layout_in_t *in)
{
    if (!in || (__builtin_constant_p(in->pos) &&
                __builtin_constant_p(in->align_items) &&
                __builtin_constant_p(in->align_self) &&
                __builtin_constant_p(in->display) &&
                __builtin_constant_p(in->grid_col_count) &&
                __builtin_constant_p(in->grid_row_count) &&
                __builtin_constant_p(in->grid_auto_fit))) {
        bool is_sticky   = in && in->pos == IG_POS_STICKY;
        bool is_baseline = in && (in->align_items == IG_ALIGN_BASELINE || in->align_self == IG_ALIGN_BASELINE);
        bool is_grid     = in && (in->display == IG_DISPLAY_GRID || in->grid_col_count > 0u ||
                                  in->grid_row_count > 0u || in->grid_auto_fit);
        if (is_sticky)   ig_sticky_register_(ctx);
        if (is_baseline) ig_baseline_register_(ctx);
        if (is_grid)     ig_grid_register_(ctx);
        ig_node_set_layout_core_(ctx, node, in);
    } else {
        (ig_node_set_layout)(ctx, node, in);
    }
}
#else
static inline void ig_node_set_layout_dispatch_(
    ig_ctx_t *ctx, ig_node_t node, const ig_layout_in_t *in)
{
    bool is_sticky   = in && in->pos == IG_POS_STICKY;
    bool is_baseline = in && (in->align_items == IG_ALIGN_BASELINE || in->align_self == IG_ALIGN_BASELINE);
    bool is_grid     = in && (in->display == IG_DISPLAY_GRID || in->grid_col_count > 0u ||
                              in->grid_row_count > 0u || in->grid_auto_fit);
    if (is_sticky)   ig_sticky_register_(ctx);
    if (is_baseline) ig_baseline_register_(ctx);
    if (is_grid)     ig_grid_register_(ctx);
    ig_node_set_layout_core_(ctx, node, in);
}
#endif
#define ig_node_set_layout(ctx, node, ...) ig_node_set_layout_dispatch_((ctx), (node), __VA_ARGS__)
const ig_layout_in_t *ig_node_get_layout(const ig_ctx_t *ctx, ig_node_t node);
const ig_layout_out_t *ig_node_get_rect_out(const ig_ctx_t *ctx, ig_node_t node);
ig_rect_t             ig_node_rect(const ig_ctx_t *ctx, ig_node_t node);

/* Style setters — visual-only setters mark ONLY IG_DIRTY_PAINT (0 layout work!) */
void               ig_node_set_style(ig_ctx_t *ctx, ig_node_t node, const ig_style_t *style);
const ig_style_t *ig_node_get_style(const ig_ctx_t *ctx, ig_node_t node);
void               ig_node_set_bg_color(ig_ctx_t *ctx, ig_node_t node, ig_rgba_t color);
void               ig_node_set_bg_tok(ig_ctx_t *ctx, ig_node_t node, ig_color_tok_t tok);
void               ig_node_set_opacity(ig_ctx_t *ctx, ig_node_t node, float opacity);
void               ig_node_set_transform(ig_ctx_t *ctx, ig_node_t node, ig_affine2d_t tf);
void               ig_node_set_shadow(ig_ctx_t *ctx, ig_node_t node, ig_shadow_t shadow);
void               ig_node_set_backdrop_blur(ig_ctx_t *ctx, ig_node_t node, float blur_px);
void               ig_node_set_glass_crystal(ig_ctx_t *ctx, ig_node_t node, bool enabled, float bevel_px);
void               ig_node_set_z_index(ig_ctx_t *ctx, ig_node_t node, int16_t z);
void               ig_node_set_pointer_events(ig_ctx_t *ctx, ig_node_t node, ig_pointer_events_t pe);
void               ig_node_set_scroll(ig_ctx_t *ctx, ig_node_t node, float sx, float sy);
void               ig_node_set_display(ig_ctx_t *ctx, ig_node_t node, ig_display_t display);

/* Text, Icon, Image & Vector Content */
void        ig_node_set_text(ig_ctx_t *ctx, ig_node_t node, const char *text);
void        ig_node_set_text_n(ig_ctx_t *ctx, ig_node_t node, const char *text, size_t len);
void        ig_node_set_text_paint_only(ig_ctx_t *ctx, ig_node_t node, const char *text);
void        ig_node_set_text_n_paint_only(ig_ctx_t *ctx, ig_node_t node, const char *text, size_t len);
void        ig_node_set_text_fixed_box(ig_ctx_t *ctx, ig_node_t node, bool fixed_box);
const char *ig_node_get_text(const ig_ctx_t *ctx, ig_node_t node);
void        ig_node_set_text_style(ig_ctx_t *ctx, ig_node_t node, ig_type_role_t role,
                                    ig_color_tok_t fg_tok, ig_rgba_t fg_color, bool wrap);
void        ig_node_set_fg_color(ig_ctx_t *ctx, ig_node_t node, ig_rgba_t color);
void        ig_node_set_fg_tok(ig_ctx_t *ctx, ig_node_t node, ig_color_tok_t tok);
void        ig_node_set_text_overflow(ig_ctx_t *ctx, ig_node_t node, ig_text_overflow_t overflow);
void        ig_node_set_text_max_lines(ig_ctx_t *ctx, ig_node_t node, uint16_t max_lines);
void        ig_node_set_text_align(ig_ctx_t *ctx, ig_node_t node, ig_text_align_t align);
void        ig_node_set_text_weight(ig_ctx_t *ctx, ig_node_t node, ig_font_weight_t weight);
void        ig_node_set_text_tabular_nums(ig_ctx_t *ctx, ig_node_t node, bool tabular_nums);
void        ig_node_set_text_letter_spacing(ig_ctx_t *ctx, ig_node_t node, float letter_spacing_em);
bool        ig_node_is_text_truncated(const ig_ctx_t *ctx, ig_node_t node);
void        ig_node_set_text_spans(ig_ctx_t *ctx, ig_node_t node, const ig_text_span_t *spans, uint32_t count);
void        ig_node_set_span_click(ig_ctx_t *ctx, ig_node_t node, ig_span_click_fn fn, void *ud);
bool        ig_url_is_safe(const char *url);
bool        ig_url_is_safe_href(const char *url);
bool        ig_open_url(ig_ctx_t *ctx, const char *url);
bool        ig_resolve_url(ig_ctx_t *ctx, const char *url, char *out_buf, uint32_t out_cap);
void        ig_node_set_text_selectable(ig_ctx_t *ctx, ig_node_t node, bool selectable);
void        ig_node_set_text_selection(ig_ctx_t *ctx, ig_node_t node, uint32_t start, uint32_t end);
bool        ig_node_get_text_selection(const ig_ctx_t *ctx, ig_node_t node, uint32_t *out_lo, uint32_t *out_hi);
bool        ig_node_get_selected_text(const ig_ctx_t *ctx, ig_node_t node, ig_str_buf_t *out);
bool        ig_ctx_has_text_selection(const ig_ctx_t *ctx);
bool        ig_ctx_get_selected_text(const ig_ctx_t *ctx, ig_str_buf_t *out);

void        ig_node_set_icon(ig_ctx_t *ctx, ig_node_t node, ig_icon_t icon, float size_rem,
                              ig_color_tok_t fg_tok, ig_rgba_t fg_color);
void        ig_node_set_image(ig_ctx_t *ctx, ig_node_t node, uint32_t image_id,
                               ig_rgba_t tint, ig_image_fit_t fit, bool explicit_dimmed);
void        ig_node_set_vector(ig_ctx_t *ctx, ig_node_t node, const ig_path_cmd_t *cmds, uint32_t count,
                                ig_rgba_t fill, ig_rgba_t stroke, float stroke_w);
void        ig_node_set_vector_viewbox(ig_ctx_t *ctx, ig_node_t node, float vb_w, float vb_h);

/* CSS Grid track spec parser (e.g. "16rem 1fr", "repeat(auto-fit, minmax(14rem, 1fr))") */
bool        ig_grid_parse_tracks(const char *spec, ig_grid_track_t *out_tracks, uint8_t *out_count,
                                  bool *out_auto_fit, ig_grid_track_t *out_auto_fit_track);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_SCENE_H */
