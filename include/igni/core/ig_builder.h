#ifndef IGNI_BUILDER_H
#define IGNI_BUILDER_H

#include "ig_types.h"
#include "ig_scene.h"
#include "ig_signal.h"
#include "ig_event.h"
#include "ig_a11y.h"
#include "ig_vector.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Pure-C11 Declarative Builder API ====================
 * Zero templating syntax, zero DSLs, zero codegen outside the C11 compiler.
 * Restrained ISO C11 macros + designated initializers mounting retained SoA nodes once.
 */

struct ig_menu_item;
struct ig_action;

typedef struct {
    /* Hot fields packed into offsets 0..127 (x86-64 disp8 & 1-byte WASM ULEB128) */
    const char                *a11y_label;
    ig_ev_fn                   on_click;
    void                      *ud;
    ig_edges_t                 pad;
    ig_len_t                   w;
    ig_len_t                   h;
    ig_len_t                   min_w;
    ig_len_t                   max_w;
    ig_len_t                   min_h;
    ig_len_t                   max_h;
    ig_len_t                   gap;
    float                      border_w;
    float                      radius_rem;
    float                      inner_rim;            /* 0 = off; >0 = analytical curved 1px inner top specular rim (0..1) */
    float                      backdrop_blur;
    float                      opacity;              /* 0 = default 1.0f */
    int16_t                    z_index;
    ig_pos_mode_t              pos;                  /* IG_POS_RELATIVE (0), IG_POS_ABSOLUTE, IG_POS_STICKY */
    ig_align_t                 align_x;
    ig_align_t                 align_y;
    ig_flex_dir_t              dir;
    ig_cursor_t                cursor;
    ig_bp_rule_t               show_from_bp;         /* IG_FROM_BP(bp): visible when cur_bp >= bp */
    ig_bp_rule_t               show_until_bp;        /* IG_UNTIL_BP(bp): visible when cur_bp <= bp */
    ig_bp_rule_t               stack_below_bp;       /* IG_BELOW_BP(bp): switch ROW->COL when cur_bp < bp */
    ig_color_tok_t             bg_tok;
    ig_color_tok_t             border_tok;
    ig_elev_t                  elev;
    ig_pointer_events_t        pointer_events;       /* IG_PE_AUTO (0) default, IG_PE_NONE, IG_PE_BOX_ONLY */
    ig_a11y_role_t             role;
    uint8_t                    heading_level;        /* 1..6 (0 = none): auto-sets ROLE_HEADING + level */
    ig_color_tok_t             hover_bg_tok;         /* IG_TOK_NONE -> IG_TOK_SURFACE_HOVER when interactive */
    ig_color_tok_t             press_bg_tok;         /* IG_TOK_NONE -> IG_TOK_SURFACE_HIGHEST when interactive */
    bool                       fill;
    bool                       wrap;
    bool                       scroll_x;
    bool                       scroll_y;
    bool                       clip_overflow;
    bool                       auto_gutter;
    bool                       portal_root;          /* if true, marks node as overlay portal containment boundary */
    bool                       no_shrink;            /* if true, flex_shrink = 0.0f */
    bool                       flex_shrink_set;      /* if true, honors flex_shrink even when 0.0f */
    bool                       tactile_sheen;        /* subtle vertical studio-light bevel sheen */
    bool                       glass_crystal;
    bool                       show_on_parent_hover; /* reveal on ancestor hover or focus-within (0 layout shift!) */
    bool                       has_accent;           /* if true, applies accent_color as scoped subtree accent */
    bool                       interactive;          /* auto-implied when on_click/on_double_click/menu_items set */
    uint64_t                   user_id;
    /* Cold extended & reactive binding fields */
    ig_ev_fn                   on_double_click;
    ig_ev_fn                   on_right_click;
    const char                *tooltip;
    const struct ig_menu_item *menu_items;
    ig_edges_t                 margin;
    ig_edges_t                 inset;                /* top/right/bottom/left insets for ABSOLUTE & STICKY */
    ig_rgba_t                  bg_color;
    ig_rgba_t                  accent_color;         /* optional subtree accent override when has_accent == true */
    ig_wheel_step_fn           on_wheel_step;        /* optional normalized wheel step (+1/-1, stops propagation) */
    float                      aspect_ratio;         /* optional width/height ratio (0 = off) */
    float                      flex_shrink;          /* 0 default preserves 1.0f unless no_shrink or flex_shrink_set */
    float                      glass_bevel_px;
    float                      hover_lift_px;        /* >0: subtle GPU -ty lift on hover (0 layout!) */
    float                      press_scale;          /* >0 (e.g. 0.97f): spring GPU scale feedback on press */
    uint32_t                   menu_count;
    ig_sig_t                   bg_sig;               /* optional reactive rgba signal -> paint-only (0 layout!) */
    ig_sig_t                   opacity_sig;          /* optional reactive f32 signal  -> paint-only (0 layout!) */
    ig_sig_t                   visible_sig;          /* optional reactive bool signal -> toggles DISPLAY_NONE */
    ig_sig_t                   accent_sig;           /* optional reactive rgba signal -> subtree accent (0 layout!) */
    ig_sig_t                   active_sig;           /* optional bool signal marking selected/active state */
    ig_transition_kind_t       enter_trans;          /* optional declarative GPU enter transition */
    bool                       stop_click_propagation; /* stop click/pointer-down from bubbling to parent rows */
} ig_box_t;

typedef struct {
    const char         *a11y_label;
    ig_edges_t          pad;
    ig_len_t            gap;
    ig_len_t            w;
    ig_len_t            h;
    ig_align_t          align_x;
    ig_align_t          align_y;
    ig_a11y_role_t      role;
    ig_bp_rule_t        show_from_bp;
    ig_bp_rule_t        show_until_bp;
    ig_bp_rule_t        stack_below_bp;
    ig_pointer_events_t pointer_events;
    int16_t             z_index;
    bool                wrap;
    bool                fill;
} ig_row_t;

typedef struct {
    const char         *a11y_label;
    ig_edges_t          pad;
    ig_len_t            gap;
    ig_len_t            w;
    ig_len_t            h;
    ig_align_t          align_x;
    ig_align_t          align_y;
    ig_a11y_role_t      role;
    ig_bp_rule_t        show_from_bp;
    ig_bp_rule_t        show_until_bp;
    ig_pointer_events_t pointer_events;
    int16_t             z_index;
    bool                fill;
} ig_col_t;

typedef struct {
    const char *cols;   /* CSS Grid track spec, e.g. "16rem 1fr" or "repeat(auto-fit, minmax(14rem, 1fr))" */
    const char *rows;
    ig_edges_t  pad;
    ig_len_t    gap;
    ig_len_t    gap_x;
    ig_len_t    gap_y;
    bool        fill;
} ig_grid_t;

typedef struct {
    ig_edges_t pad;
    ig_len_t   w;
    ig_len_t   h;
    bool       scroll_x;
    bool       scroll_y;
    bool       fill;
    bool       no_auto_gutter; /* false = auto-reserve right/bottom gutter when overflowing */
} ig_scroll_t;

typedef struct {
    const char                *title;
    const char                *subtitle;
    const char                *badge;
    const char                *a11y_label;
    ig_ev_fn                   on_click;
    ig_ev_fn                   on_double_click;
    ig_ev_fn                   on_right_click;
    void                      *ud;
    const char                *tooltip;
    const struct ig_menu_item *menu_items;
    ig_len_t                   max_w;
    ig_len_t                   gap;
    float                      inner_rim;       /* 0 = default (0.075f); <0 = explicitly disabled */
    float                      backdrop_blur;
    float                      glass_bevel_px;
    float                      hover_lift_px;   /* >0: subtle GPU -ty lift on hover */
    float                      press_scale;     /* >0: spring GPU scale feedback on press */
    uint32_t                   menu_count;
    ig_sig_t                   active_sig;
    ig_tone_t                  tone;
    ig_elev_t                  elev;
    ig_color_tok_t             hover_bg_tok;
    ig_color_tok_t             press_bg_tok;
    ig_transition_kind_t       enter_trans;
    bool                       glass_crystal;
    bool                       interactive;
} ig_card_t;

typedef struct {
    float              letter_spacing_em; /* extra tracking per glyph cluster in em, clamped [-0.25..1.0] */
    ig_sig_t           fg_sig;            /* optional reactive rgba signal -> paint-only (0 layout!) */
    uint16_t           max_lines;         /* 0 = unlimited; with .wrap=true clamps & ellipsizes final line + auto-tooltip */
    ig_type_role_t     role;
    ig_color_tok_t     fg_tok;
    ig_text_overflow_t overflow;
    ig_text_align_t    align;
    ig_font_weight_t   weight;            /* IG_WEIGHT_AUTO (0) = role default; 1..4 = explicit 400..700 */
    uint8_t            heading_level;     /* 1..6 (0 = none): auto-sets ROLE_HEADING + level */
    ig_bp_rule_t       show_from_bp;
    ig_bp_rule_t       show_until_bp;
    bool               wrap;
    bool               monospace;
    bool               tabular_nums;      /* OpenType tnum / tabular-nums fixed-width proportional digits */
    bool               selectable;
    bool               non_selectable;
    bool               no_shrink;
    bool               fixed_box;         /* paint-only text updates when new text fits existing box (0 layout!) */
} ig_text_t;

enum {
    IG_BTN_SURFACE = 0,
    IG_BTN_SOLID,
    IG_BTN_TINTED,
    IG_BTN_GHOST,
    IG_BTN_OUTLINE,
    IG_BTN_DANGER
};
typedef uint8_t ig_btn_variant_t;

enum {
    IG_BTN_RECT   = 0,
    IG_BTN_CIRCLE = 1
};
typedef uint8_t ig_btn_shape_t;

typedef struct {
    const char       *label;
    const char       *a11y_label;
    const char       *href;         /* optional URL / route href stored in cold a11y_pool (0 B hot slab) */
    ig_ev_fn          on_click;
    void             *ud;
    ig_vec_paint_fn   on_paint_vec; /* optional custom 24x24 vector leading icon callback */
    void             *vec_ud;       /* userdata for on_paint_vec (falls back to .ud if NULL) */
    struct ig_action *action;       /* optional scope-owned async mutation action */
    const void       *action_arg;   /* optional argument passed to ig_action_trigger */
    ig_sig_t          disabled_sig; /* optional reactive bool signal -> paint-only (0 layout!) */
    ig_sig_t          label_sig;    /* optional reactive str signal */
    ig_sig_t          tone_sig;     /* optional reactive i32 (ig_tone_t) signal -> paint-only! */
    ig_sig_t          icon_sig;     /* optional reactive i32 (ig_icon_t) signal -> paint-only (0 layout!) */
    ig_sig_t          active_sig;   /* optional reactive bool signal -> active highlight (0 layout!) */
    float             size_rem;     /* 0 = default; >0 sets min/box size in rem (WCAG >= 24px enforced) */
    float             icon_rem;     /* 0 = optical default (~52% of size_rem or 1.05rem) */
    ig_icon_t         icon;
    ig_btn_variant_t  variant;
    ig_tone_t         tone;
    ig_btn_shape_t    shape;        /* IG_BTN_RECT (0) or IG_BTN_CIRCLE (1, pill SDF radius) */
    ig_bp_rule_t      show_from_bp;
    ig_bp_rule_t      show_until_bp;
    bool              disabled;
    bool              show_on_parent_hover; /* reveal on ancestor hover or focus-within (0 layout shift!) */
    bool              flat;                 /* zero-elevation surface: removes shadow, top rim & sheen; uses hairline border on TINTED/active */
    bool              stop_click_propagation; /* stop click/pointer-down from bubbling to enclosing interactive rows */
} ig_btn_t;

enum {
    IG_SLIDER_DEFAULT = 0,
    IG_SLIDER_SLIM    = 1
};
typedef uint8_t ig_slider_variant_t;

typedef struct {
    const char         *label;
    const char         *a11y_label;   /* accessible name; decoupled from visible label */
    void              (*on_input)(ig_ctx_t *ctx, float value, void *ud);
    void              (*on_commit)(ig_ctx_t *ctx, float value, void *ud);
    void               *ud;
    ig_sig_t            value;        /* f32 reactive signal in [min..max] */
    ig_sig_t            buffered_sig; /* optional f32 reactive signal in [min..max] */
    float               min_val;      /* default 0.0f */
    float               max_val;      /* default 1.0f if max_val <= min_val */
    float               step;         /* keyboard step, default 0.05f */
    ig_len_t            w;            /* default 100% for IG_SLIDER */
    ig_len_t            h;            /* default 8rem for IG_SLIDER_V */
    ig_slider_variant_t variant;      /* IG_SLIDER_DEFAULT (0) or IG_SLIDER_SLIM (1) */
    bool                show_value;   /* show numeric value readout even without .label */
} ig_slider_t;

typedef struct {
    ig_rgba_t      fg_color;
    float          size_rem;
    ig_color_tok_t fg_tok;
    ig_bp_rule_t   show_from_bp;
    ig_bp_rule_t   show_until_bp;
} ig_icon_spec_t;

typedef struct {
    const char         *a11y_label;
    const char         *alt;            /* accessible alt text (takes precedence over a11y_label when set) */
    const char         *url;            /* optional static local path / file:// / http(s):// URL (context LRU cached) */
    ig_rgba_t           tint;
    ig_edges_t          inset;          /* optional top/right/bottom/left insets */
    ig_len_t            w;
    ig_len_t            h;
    ig_sig_t            image_sig;      /* optional reactive i32 signal storing an ig_image_t handle */
    ig_sig_t            url_sig;        /* optional reactive str signal with image URL (0 manual art_cache!) */
    ig_sig_t            accent_out_sig; /* optional rgba signal updated with WCAG-calibrated image accent on load */
    float               aspect_ratio;   /* optional width/height ratio (e.g. 16.0f/9.0f) when one dim is AUTO */
    float               radius_rem;
    float               blur_px;        /* 0 = sharp; >0 = GPU blurred image backdrop radius in logical px */
    float               saturation;     /* 0 = neutral (1.0) unless has_saturation == true */
    int16_t             z_index;
    ig_icon_t           fallback_icon;  /* optional fallback icon shown when URL is empty or fails to load */
    ig_pos_mode_t       pos;            /* IG_POS_RELATIVE (0), IG_POS_ABSOLUTE, IG_POS_STICKY */
    ig_pointer_events_t pointer_events; /* IG_PE_AUTO (0), IG_PE_NONE, IG_PE_BOX_ONLY */
    ig_image_fit_t      fit;
    bool                decorative;     /* true = purely decorative (aria-hidden, exempt from WCAG 1.1.1 alt) */
    bool                dimmed;
    bool                has_saturation; /* set true to apply saturation == 0.0 (grayscale) */
    bool                placeholder_skeleton; /* true = show calm shimmer skeleton while URL image loads */
} ig_image_spec_t;

/* Builder stack state (instance-owned inside ig_ctx_t — zero static globals!) */
void       ig_builder_mount_begin(ig_ctx_t *ctx, ig_node_t root);
void       ig_builder_mount_end(ig_ctx_t *ctx);
void       ig_builder_push(ig_ctx_t *ctx, ig_node_t node);
void       ig_builder_pop(ig_ctx_t *ctx);
ig_node_t ig_builder_parent(const ig_ctx_t *ctx);
ig_node_t ig_builder_last(const ig_ctx_t *ctx);

/* Element creation helpers bound to current builder parent */
ig_node_t ig_build_box(ig_ctx_t *ctx, const ig_box_t *spec);
ig_node_t ig_build_box_plain_(ig_ctx_t *ctx, const ig_box_t *spec);
ig_node_t ig_build_box_push_(ig_ctx_t *ctx, const ig_box_t *spec);
ig_node_t ig_build_box_rich_(ig_ctx_t *ctx, const ig_box_t *spec, bool push);
ig_node_t ig_build_box_fast_(ig_ctx_t *ctx, uint64_t wh, uint64_t pad_xy, int32_t gap_raw,
                             uint64_t flags, float radius_rem, float border_w);
ig_node_t ig_build_stack_fast_(ig_ctx_t *ctx, uint64_t wh, uint64_t pad_xy, int32_t gap_raw,
                               uint32_t flags);
ig_node_t ig_build_row(ig_ctx_t *ctx, const ig_row_t *spec);
ig_node_t ig_build_row_plain_(ig_ctx_t *ctx, const ig_row_t *spec);
ig_node_t ig_build_row_push_(ig_ctx_t *ctx, const ig_row_t *spec);
ig_node_t ig_build_col(ig_ctx_t *ctx, const ig_col_t *spec);
ig_node_t ig_build_col_plain_(ig_ctx_t *ctx, const ig_col_t *spec);
ig_node_t ig_build_col_push_(ig_ctx_t *ctx, const ig_col_t *spec);
ig_node_t ig_build_grid(ig_ctx_t *ctx, const ig_grid_t *spec);
ig_node_t ig_build_grid_push_(ig_ctx_t *ctx, const ig_grid_t *spec);
ig_node_t ig_build_scroll(ig_ctx_t *ctx, const ig_scroll_t *spec);
ig_node_t ig_build_scroll_push_(ig_ctx_t *ctx, const ig_scroll_t *spec);
ig_node_t ig_build_card(ig_ctx_t *ctx, const ig_card_t *spec);
ig_node_t ig_build_card_plain_(ig_ctx_t *ctx, const ig_card_t *spec);
ig_node_t ig_build_card_push_(ig_ctx_t *ctx, const ig_card_t *spec);
ig_node_t ig_build_card_rich_(ig_ctx_t *ctx, const ig_card_t *spec, bool push);
ig_node_t ig_build_card_fast_(ig_ctx_t *ctx, const char *title, const char *subtitle,
                              const char *badge, uint64_t gap_maxw, uint32_t flags);
void      ig_build_attach_tooltip_(ig_ctx_t *ctx, ig_node_t node, const char *tooltip);
void      ig_build_attach_menu_(ig_ctx_t *ctx, ig_node_t node,
                                const struct ig_menu_item *items, uint32_t count);
void      ig_build_attach_hover_reveal_(ig_ctx_t *ctx, ig_node_t node);
void      ig_sticky_register_(ig_ctx_t *ctx);
void      ig_baseline_register_(ig_ctx_t *ctx);
void      ig_build_attach_box_inter_(ig_ctx_t *ctx, ig_node_t node, const ig_box_t *spec);
void      ig_build_attach_box_ext_(ig_ctx_t *ctx, ig_node_t node, const ig_box_t *spec);
void      ig_build_attach_card_inter_(ig_ctx_t *ctx, ig_node_t node, const ig_card_t *spec);
void      ig_build_attach_text_ov_(ig_ctx_t *ctx, ig_node_t node,
                                   ig_text_overflow_t overflow, uint16_t max_lines);
void      ig_build_attach_text_ext_(ig_ctx_t *ctx, ig_node_t node, const ig_text_t *spec);
void      ig_build_attach_btn_vec_(ig_ctx_t *ctx, ig_node_t node, const ig_btn_t *spec);
ig_node_t ig_build_text(ig_ctx_t *ctx, const char *str, const ig_text_t *spec);
ig_node_t ig_build_text_str(ig_ctx_t *ctx, const char *str);
ig_node_t ig_build_text_plain_(ig_ctx_t *ctx, const char *str, const ig_text_t *spec);
ig_node_t ig_build_text_rich_(ig_ctx_t *ctx, const char *str, const ig_text_t *spec);
ig_node_t ig_build_text_fast_(ig_ctx_t *ctx, const char *str, uint64_t packed);
ig_node_t ig_build_text_bind(ig_ctx_t *ctx, ig_sig_t str_sig, const ig_text_t *spec);
ig_node_t ig_build_text_bind_plain_(ig_ctx_t *ctx, ig_sig_t str_sig, const ig_text_t *spec);
ig_node_t ig_build_text_bind_rich_(ig_ctx_t *ctx, ig_sig_t str_sig, const ig_text_t *spec);
ig_node_t ig_build_text_bind_fast_(ig_ctx_t *ctx, ig_sig_t str_sig, uint64_t packed);
ig_node_t ig_build_button(ig_ctx_t *ctx, const ig_btn_t *spec);
ig_node_t ig_build_button_plain_(ig_ctx_t *ctx, const ig_btn_t *spec);
ig_node_t ig_build_button_fast_(ig_ctx_t *ctx, const char *label, ig_ev_fn on_click,
                                void *ud, uint32_t packed);
ig_node_t ig_build_divider(ig_ctx_t *ctx);

/* Component root capture helpers (used by IG_COMPONENT / COMPONENT) */
ig_node_t ig_comp_begin_(ig_ctx_t *ctx);
ig_node_t ig_comp_end_(ig_ctx_t *ctx, ig_node_t prev_last_child);

/* Explicit Plain-C Node Decorators (compose cleanly on any built-in or custom ig_node_t) */
void      ig_node_set_tooltip(ig_ctx_t *ctx, ig_node_t node, const char *tooltip);
void      ig_node_set_menu(ig_ctx_t *ctx, ig_node_t node,
                           const struct ig_menu_item *items, uint32_t count);
void      ig_node_on_click(ig_ctx_t *ctx, ig_node_t node, ig_ev_fn fn, void *ud);
void      ig_node_on_double_click(ig_ctx_t *ctx, ig_node_t node, ig_ev_fn fn, void *ud);
void      ig_node_on_right_click(ig_ctx_t *ctx, ig_node_t node, ig_ev_fn fn, void *ud);
void      ig_node_set_hover_reveal(ig_ctx_t *ctx, ig_node_t node, bool enabled);

#ifndef IG_ALWAYS_INLINE_
#if defined(__GNUC__) || defined(__clang__)
#define IG_ALWAYS_INLINE_ static inline __attribute__((always_inline))
#else
#define IG_ALWAYS_INLINE_ static inline
#endif
#endif
#if defined(__GNUC__) || defined(__clang__)
#define IG_MAYBE_UNUSED_  __attribute__((unused))
#else
#define IG_MAYBE_UNUSED_
#endif

IG_ALWAYS_INLINE_ ig_node_t ig_build_box_dispatch_ex_(ig_ctx_t *ctx, const ig_box_t *spec, bool push) {
    bool is_rich     = spec && (spec->interactive || spec->on_click || spec->on_double_click ||
                                spec->on_right_click || spec->on_wheel_step ||
                                !ig_sig_is_null(spec->active_sig) ||
                                spec->hover_bg_tok != IG_TOK_NONE || spec->press_bg_tok != IG_TOK_NONE ||
                                spec->hover_lift_px != 0.0f || spec->press_scale != 0.0f ||
                                spec->enter_trans != IG_TRANS_NONE || spec->stop_click_propagation ||
                                (spec->menu_items && spec->menu_count > 0u) ||
                                spec->heading_level != 0u || !ig_sig_is_null(spec->bg_sig) ||
                                !ig_sig_is_null(spec->opacity_sig) || !ig_sig_is_null(spec->visible_sig) ||
                                !ig_sig_is_null(spec->accent_sig) || spec->has_accent ||
                                spec->tooltip != NULL || spec->show_on_parent_hover);
    const struct ig_menu_item *mi = spec ? spec->menu_items : NULL;
    uint32_t mc      = spec ? spec->menu_count : 0u;
    bool is_sticky   = spec && spec->pos == IG_POS_STICKY;
    bool is_baseline = spec && (spec->align_x == IG_ALIGN_BASELINE ||
                                spec->align_y == IG_ALIGN_BASELINE);
#if (defined(__GNUC__) || defined(__clang__)) && defined(__OPTIMIZE__)
    if (!spec) {
        return ig_build_box_fast_(ctx, 0u, 0u, 0, push ? (1ull << 55) : 0ull, 0.0f, 0.0f);
    }
    bool has_slow = is_rich || is_sticky || is_baseline ||
                    spec->a11y_label != NULL || spec->ud != NULL ||
                    spec->pad.top.raw != spec->pad.bottom.raw ||
                    spec->pad.left.raw != spec->pad.right.raw ||
                    (spec->min_w.raw | spec->max_w.raw | spec->min_h.raw | spec->max_h.raw) != 0 ||
                    spec->inner_rim != 0.0f || spec->backdrop_blur != 0.0f || spec->opacity != 0.0f ||
                    spec->z_index != 0 || spec->pos != IG_POS_RELATIVE ||
                    spec->cursor != IG_CURSOR_INHERIT ||
                    (spec->show_from_bp | spec->show_until_bp | spec->stack_below_bp) != 0u ||
                    spec->pointer_events != IG_PE_AUTO || spec->role != IG_A11Y_ROLE_NONE ||
                    spec->portal_root || spec->flex_shrink_set || spec->tactile_sheen || spec->glass_crystal ||
                    spec->user_id != 0u || spec->menu_items != NULL || spec->menu_count != 0u ||
                    (spec->margin.top.raw | spec->margin.right.raw | spec->margin.bottom.raw | spec->margin.left.raw) != 0 ||
                    (spec->inset.top.raw | spec->inset.right.raw | spec->inset.bottom.raw | spec->inset.left.raw) != 0 ||
                    spec->bg_color.a > 0.0f || spec->aspect_ratio != 0.0f ||
                    spec->flex_shrink != 0.0f || spec->glass_bevel_px != 0.0f;
    if (!has_slow) {
        uint64_t wh = (uint64_t)(uint32_t)spec->w.raw | ((uint64_t)(uint32_t)spec->h.raw << 32);
        uint64_t pxy = (uint64_t)(uint32_t)spec->pad.left.raw | ((uint64_t)(uint32_t)spec->pad.top.raw << 32);
        uint64_t fl = (uint64_t)(uint8_t)spec->dir |
                      ((uint64_t)(uint8_t)spec->align_x << 8) |
                      ((uint64_t)(uint8_t)spec->align_y << 16) |
                      ((uint64_t)(uint8_t)spec->bg_tok << 24) |
                      ((uint64_t)(uint8_t)spec->border_tok << 32) |
                      ((uint64_t)(uint8_t)spec->elev << 40) |
                      (spec->fill ? (1ull << 48) : 0ull) |
                      (spec->wrap ? (1ull << 49) : 0ull) |
                      (spec->scroll_x ? (1ull << 50) : 0ull) |
                      (spec->scroll_y ? (1ull << 51) : 0ull) |
                      (spec->clip_overflow ? (1ull << 52) : 0ull) |
                      (spec->auto_gutter ? (1ull << 53) : 0ull) |
                      (spec->no_shrink ? (1ull << 54) : 0ull) |
                      (push ? (1ull << 55) : 0ull);
        return ig_build_box_fast_(ctx, wh, pxy, spec->gap.raw, fl, spec->radius_rem, spec->border_w);
    }
#endif
    if (is_sticky)     ig_sticky_register_(ctx);
    if (is_baseline)   ig_baseline_register_(ctx);
    ig_node_t node = is_rich ? ig_build_box_rich_(ctx, spec, push)
                             : (push ? ig_build_box_push_(ctx, spec) : ig_build_box_plain_(ctx, spec));
    if (mi && mc > 0u) ig_build_attach_menu_(ctx, node, mi, mc);
    return node;
}

IG_ALWAYS_INLINE_ ig_node_t ig_build_box_dispatch_(ig_ctx_t *ctx, const ig_box_t *spec) {
    return ig_build_box_dispatch_ex_(ctx, spec, false);
}

IG_ALWAYS_INLINE_ ig_node_t ig_build_box_push_dispatch_(ig_ctx_t *ctx, const ig_box_t *spec) {
    return ig_build_box_dispatch_ex_(ctx, spec, true);
}

IG_ALWAYS_INLINE_ ig_node_t ig_build_text_dispatch_(ig_ctx_t *ctx, const char *str, const ig_text_t *spec) {
    bool is_sel  = spec && spec->selectable && !spec->non_selectable;
    bool is_rich = spec && (spec->heading_level != 0u || spec->weight != IG_WEIGHT_AUTO ||
                            spec->tabular_nums || spec->letter_spacing_em != 0.0f ||
                            !ig_sig_is_null(spec->fg_sig));
#if (defined(__GNUC__) || defined(__clang__)) && defined(__OPTIMIZE__)
    if (!spec) return ig_build_text_str(ctx, str);
    if (!is_rich && !is_sel && (spec->show_from_bp | spec->show_until_bp) == 0u) {
        uint64_t pk = (uint64_t)(uint8_t)spec->role |
                      ((uint64_t)(uint8_t)spec->fg_tok << 8) |
                      ((uint64_t)(uint8_t)spec->overflow << 16) |
                      ((uint64_t)(uint8_t)spec->align << 24) |
                      ((uint64_t)spec->max_lines << 32) |
                      (spec->wrap ? (1ull << 48) : 0ull) |
                      (spec->monospace ? (1ull << 49) : 0ull) |
                      (spec->no_shrink ? (1ull << 50) : 0ull) |
                      (spec->non_selectable ? (1ull << 51) : 0ull) |
                      (spec->fixed_box ? (1ull << 52) : 0ull);
        return ig_build_text_fast_(ctx, str, pk);
    }
#endif
    ig_node_t node = is_rich ? ig_build_text_rich_(ctx, str, spec)
                             : ig_build_text_plain_(ctx, str, spec);
    if (is_sel) ig_node_set_text_selectable(ctx, node, true);
    return node;
}

IG_ALWAYS_INLINE_ ig_node_t ig_build_text_bind_dispatch_(ig_ctx_t *ctx, ig_sig_t str_sig, const ig_text_t *spec) {
    bool is_sel  = spec && spec->selectable && !spec->non_selectable;
    bool is_rich = spec && (spec->heading_level != 0u || spec->weight != IG_WEIGHT_AUTO ||
                            spec->tabular_nums || spec->letter_spacing_em != 0.0f ||
                            !ig_sig_is_null(spec->fg_sig));
#if (defined(__GNUC__) || defined(__clang__)) && defined(__OPTIMIZE__)
    if (!spec) return ig_build_text_bind_fast_(ctx, str_sig, 0ull);
    if (!is_rich && !is_sel && (spec->show_from_bp | spec->show_until_bp) == 0u) {
        uint64_t pk = (uint64_t)(uint8_t)spec->role |
                      ((uint64_t)(uint8_t)spec->fg_tok << 8) |
                      ((uint64_t)(uint8_t)spec->overflow << 16) |
                      ((uint64_t)(uint8_t)spec->align << 24) |
                      ((uint64_t)spec->max_lines << 32) |
                      (spec->wrap ? (1ull << 48) : 0ull) |
                      (spec->monospace ? (1ull << 49) : 0ull) |
                      (spec->no_shrink ? (1ull << 50) : 0ull) |
                      (spec->non_selectable ? (1ull << 51) : 0ull) |
                      (spec->fixed_box ? (1ull << 52) : 0ull);
        return ig_build_text_bind_fast_(ctx, str_sig, pk);
    }
#endif
    ig_node_t node = is_rich ? ig_build_text_bind_rich_(ctx, str_sig, spec)
                             : ig_build_text_bind_plain_(ctx, str_sig, spec);
    if (is_sel) ig_node_set_text_selectable(ctx, node, true);
    return node;
}

IG_ALWAYS_INLINE_ ig_node_t ig_build_row_dispatch_ex_(ig_ctx_t *ctx, const ig_row_t *spec, bool push) {
    bool is_baseline = spec && (spec->align_x == IG_ALIGN_BASELINE || spec->align_y == IG_ALIGN_BASELINE);
#if (defined(__GNUC__) || defined(__clang__)) && defined(__OPTIMIZE__)
    if (!spec) return ig_build_stack_fast_(ctx, 0u, 0u, 0, push ? (1u << 19) : 0u);
    if (!is_baseline && spec->a11y_label == NULL && spec->role == IG_A11Y_ROLE_NONE &&
        spec->z_index == 0 && spec->pointer_events == IG_PE_AUTO &&
        (spec->show_from_bp | spec->show_until_bp | spec->stack_below_bp) == 0u &&
        spec->pad.top.raw == spec->pad.bottom.raw && spec->pad.left.raw == spec->pad.right.raw) {
        uint64_t wh = (uint64_t)(uint32_t)spec->w.raw | ((uint64_t)(uint32_t)spec->h.raw << 32);
        uint64_t pxy = (uint64_t)(uint32_t)spec->pad.left.raw | ((uint64_t)(uint32_t)spec->pad.top.raw << 32);
        uint32_t fl = (uint32_t)(uint8_t)spec->align_x |
                      ((uint32_t)(uint8_t)spec->align_y << 8) |
                      (spec->wrap ? (1u << 16) : 0u) |
                      (spec->fill ? (1u << 17) : 0u) |
                      (push ? (1u << 19) : 0u);
        return ig_build_stack_fast_(ctx, wh, pxy, spec->gap.raw, fl);
    }
#endif
    if (is_baseline) ig_baseline_register_(ctx);
    ig_node_t node = push ? ig_build_row_push_(ctx, spec) : ig_build_row_plain_(ctx, spec);
    return node;
}

IG_ALWAYS_INLINE_ ig_node_t ig_build_row_dispatch_(ig_ctx_t *ctx, const ig_row_t *spec) {
    return ig_build_row_dispatch_ex_(ctx, spec, false);
}

IG_ALWAYS_INLINE_ ig_node_t ig_build_row_push_dispatch_(ig_ctx_t *ctx, const ig_row_t *spec) {
    return ig_build_row_dispatch_ex_(ctx, spec, true);
}

IG_ALWAYS_INLINE_ ig_node_t ig_build_col_dispatch_ex_(ig_ctx_t *ctx, const ig_col_t *spec, bool push) {
    bool is_baseline = spec && (spec->align_x == IG_ALIGN_BASELINE || spec->align_y == IG_ALIGN_BASELINE);
#if (defined(__GNUC__) || defined(__clang__)) && defined(__OPTIMIZE__)
    if (!spec) return ig_build_stack_fast_(ctx, 0u, 0u, 0, (1u << 18) | (push ? (1u << 19) : 0u));
    if (!is_baseline && spec->a11y_label == NULL && spec->role == IG_A11Y_ROLE_NONE &&
        spec->z_index == 0 && spec->pointer_events == IG_PE_AUTO &&
        (spec->show_from_bp | spec->show_until_bp) == 0u &&
        spec->pad.top.raw == spec->pad.bottom.raw && spec->pad.left.raw == spec->pad.right.raw) {
        uint64_t wh = (uint64_t)(uint32_t)spec->w.raw | ((uint64_t)(uint32_t)spec->h.raw << 32);
        uint64_t pxy = (uint64_t)(uint32_t)spec->pad.left.raw | ((uint64_t)(uint32_t)spec->pad.top.raw << 32);
        uint32_t fl = (uint32_t)(uint8_t)spec->align_x |
                      ((uint32_t)(uint8_t)spec->align_y << 8) |
                      (spec->fill ? (1u << 17) : 0u) |
                      (1u << 18) |
                      (push ? (1u << 19) : 0u);
        return ig_build_stack_fast_(ctx, wh, pxy, spec->gap.raw, fl);
    }
#endif
    if (is_baseline) ig_baseline_register_(ctx);
    ig_node_t node = push ? ig_build_col_push_(ctx, spec) : ig_build_col_plain_(ctx, spec);
    return node;
}

IG_ALWAYS_INLINE_ ig_node_t ig_build_col_dispatch_(ig_ctx_t *ctx, const ig_col_t *spec) {
    return ig_build_col_dispatch_ex_(ctx, spec, false);
}

IG_ALWAYS_INLINE_ ig_node_t ig_build_col_push_dispatch_(ig_ctx_t *ctx, const ig_col_t *spec) {
    return ig_build_col_dispatch_ex_(ctx, spec, true);
}

IG_ALWAYS_INLINE_ ig_node_t ig_build_card_dispatch_ex_(ig_ctx_t *ctx, const ig_card_t *spec, bool push) {
    bool is_rich = spec && (spec->interactive || spec->on_click || spec->on_double_click ||
                            spec->on_right_click || !ig_sig_is_null(spec->active_sig) ||
                            spec->hover_bg_tok != IG_TOK_NONE || spec->press_bg_tok != IG_TOK_NONE ||
                            spec->hover_lift_px != 0.0f || spec->press_scale != 0.0f ||
                            spec->enter_trans != IG_TRANS_NONE ||
                            (spec->menu_items && spec->menu_count > 0u) ||
                            spec->tooltip != NULL);
    const struct ig_menu_item *mi = spec ? spec->menu_items : NULL;
    uint32_t mc      = spec ? spec->menu_count : 0u;
#if (defined(__GNUC__) || defined(__clang__)) && defined(__OPTIMIZE__)
    if (!spec) return ig_build_card_fast_(ctx, NULL, NULL, NULL, 0u, push ? (1u << 16) : 0u);
    if (!is_rich && spec->a11y_label == NULL && spec->ud == NULL &&
        spec->menu_items == NULL && spec->menu_count == 0u &&
        spec->inner_rim == 0.0f && spec->backdrop_blur == 0.0f &&
        spec->glass_bevel_px == 0.0f && !spec->glass_crystal) {
        uint64_t gm = (uint64_t)(uint32_t)spec->gap.raw | ((uint64_t)(uint32_t)spec->max_w.raw << 32);
        uint32_t fl = (uint32_t)(uint8_t)spec->tone |
                      ((uint32_t)(uint8_t)spec->elev << 8) |
                      (push ? (1u << 16) : 0u);
        return ig_build_card_fast_(ctx, spec->title, spec->subtitle, spec->badge, gm, fl);
    }
#endif
    ig_node_t node = is_rich ? ig_build_card_rich_(ctx, spec, push)
                             : (push ? ig_build_card_push_(ctx, spec) : ig_build_card_plain_(ctx, spec));
    if (mi && mc > 0u) ig_build_attach_menu_(ctx, node, mi, mc);
    return node;
}

IG_ALWAYS_INLINE_ ig_node_t ig_build_card_dispatch_(ig_ctx_t *ctx, const ig_card_t *spec) {
    return ig_build_card_dispatch_ex_(ctx, spec, false);
}

IG_ALWAYS_INLINE_ ig_node_t ig_build_card_push_dispatch_(ig_ctx_t *ctx, const ig_card_t *spec) {
    return ig_build_card_dispatch_ex_(ctx, spec, true);
}

IG_ALWAYS_INLINE_ ig_node_t ig_build_button_dispatch_(ig_ctx_t *ctx, const ig_btn_t *spec) {
    bool is_rich = spec && (!ig_sig_is_null(spec->icon_sig) || spec->on_paint_vec != NULL ||
                            spec->show_on_parent_hover || spec->stop_click_propagation ||
                            (spec->href && spec->href[0]));
#if (defined(__GNUC__) || defined(__clang__)) && defined(__OPTIMIZE__)
    if (!spec) return ig_build_button_fast_(ctx, NULL, NULL, NULL, 0u);
    if (!is_rich && spec->a11y_label == NULL && spec->vec_ud == NULL &&
        spec->action == NULL && spec->action_arg == NULL &&
        ig_sig_is_null(spec->disabled_sig) && ig_sig_is_null(spec->label_sig) &&
        ig_sig_is_null(spec->tone_sig) && ig_sig_is_null(spec->active_sig) &&
        spec->size_rem == 0.0f && spec->icon_rem == 0.0f &&
        spec->shape == IG_BTN_RECT && (spec->show_from_bp | spec->show_until_bp) == 0u &&
        !spec->disabled && !spec->flat) {
        uint32_t pk = (uint32_t)(uint16_t)spec->icon |
                      ((uint32_t)(uint8_t)spec->variant << 16) |
                      ((uint32_t)(uint8_t)spec->tone << 24);
        return ig_build_button_fast_(ctx, spec->label, spec->on_click, spec->ud, pk);
    }
#endif
    return is_rich ? (ig_build_button)(ctx, spec) : ig_build_button_plain_(ctx, spec);
}

#define ig_build_box(ctx, ...)            ig_build_box_dispatch_((ctx), __VA_ARGS__)
#define ig_build_row(ctx, ...)            ig_build_row_dispatch_((ctx), __VA_ARGS__)
#define ig_build_col(ctx, ...)            ig_build_col_dispatch_((ctx), __VA_ARGS__)
#define ig_build_card(ctx, ...)           ig_build_card_dispatch_((ctx), __VA_ARGS__)
#define ig_build_text(ctx, str, ...)      ig_build_text_dispatch_((ctx), (str), __VA_ARGS__)
#define ig_build_text_bind(ctx, sig, ...) ig_build_text_bind_dispatch_((ctx), (sig), __VA_ARGS__)
#define ig_build_button(ctx, ...)         ig_build_button_dispatch_((ctx), __VA_ARGS__)
ig_node_t ig_build_slider(ig_ctx_t *ctx, const ig_slider_t *spec);
ig_node_t ig_build_icon(ig_ctx_t *ctx, ig_icon_t icon, const ig_icon_spec_t *spec);
ig_node_t ig_build_image(ig_ctx_t *ctx, uint32_t img_id, const ig_image_spec_t *spec);
ig_node_t ig_build_image_plain_(ig_ctx_t *ctx, uint32_t img_id, const ig_image_spec_t *spec);
ig_node_t ig_build_image_url_(ig_ctx_t *ctx, const ig_image_spec_t *spec);
IG_ALWAYS_INLINE_ ig_node_t ig_build_image_dispatch_(ig_ctx_t *ctx, uint32_t img_id, const ig_image_spec_t *spec) {
    bool is_sticky = spec && spec->pos == IG_POS_STICKY;
    if (is_sticky) ig_sticky_register_(ctx);
    bool has_url = spec && ((spec->url && spec->url[0]) || !ig_sig_is_null(spec->url_sig));
    if (has_url) return ig_build_image_url_(ctx, spec);
    return ig_build_image_plain_(ctx, img_id, spec);
}
#define ig_build_image(ctx, id, ...) ig_build_image_dispatch_((ctx), (id), __VA_ARGS__)
ig_node_t ig_build_spacer(ig_ctx_t *ctx);

/* Switch builder helpers for IG_SWITCH / IG_MATCH ergonomics */
void       ig_builder_switch_begin(ig_ctx_t *ctx, ig_sig_t key_sig);
void       ig_builder_switch_match(ig_ctx_t *ctx, int32_t val, ig_mount_fn fn, void *ud);
void       ig_builder_switch_default(ig_ctx_t *ctx, ig_mount_fn fn, void *ud);
void       ig_builder_switch_end(ig_ctx_t *ctx);

/* ==================== Pure ISO C11 Optional-Spec Dispatch ==================== */
#define IG_PP_EXPAND_(x) x

#define IG_PP_ARG64_( \
    _1,_2,_3,_4,_5,_6,_7,_8,_9,_10,_11,_12,_13,_14,_15,_16, \
    _17,_18,_19,_20,_21,_22,_23,_24,_25,_26,_27,_28,_29,_30,_31,_32, \
    _33,_34,_35,_36,_37,_38,_39,_40,_41,_42,_43,_44,_45,_46,_47,_48, \
    _49,_50,_51,_52,_53,_54,_55,_56,_57,_58,_59,_60,_61,_62,_63,_64, N, ...) N

#define IG_PP_HAS_COMMA_(...) IG_PP_EXPAND_(IG_PP_ARG64_( \
    __VA_ARGS__, \
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1, \
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1, \
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1, \
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1, 0, 0))

#define IG_PP_TRIGGER_PAREN_(...) ,
#define IG_PP_PASTE5_(_0, _1, _2, _3, _4) _0 ## _1 ## _2 ## _3 ## _4
#define IG_PP_IS_EMPTY_CASE_0001 ,
#define IG_PP_IS_EMPTY_2_(_0, _1, _2, _3) \
    IG_PP_HAS_COMMA_(IG_PP_PASTE5_(IG_PP_IS_EMPTY_CASE_, _0, _1, _2, _3))
#define IG_PP_IS_EMPTY_(...) \
    IG_PP_IS_EMPTY_2_( \
        IG_PP_HAS_COMMA_(__VA_ARGS__), \
        IG_PP_HAS_COMMA_(IG_PP_TRIGGER_PAREN_ __VA_ARGS__), \
        IG_PP_HAS_COMMA_(__VA_ARGS__ ()), \
        IG_PP_HAS_COMMA_(IG_PP_TRIGGER_PAREN_ __VA_ARGS__ ()) \
    )

#define IG_SPEC_OPT_0_(T, ...)      (&(const T){ __VA_ARGS__ })
#define IG_SPEC_OPT_1_(T, ...)      ((const T *)NULL)
#define IG_SPEC_OPT_E2_(T, e, ...)  IG_PP_EXPAND_(IG_SPEC_OPT_ ## e ## _(T, __VA_ARGS__))
#define IG_SPEC_OPT_E_(T, e, ...)   IG_SPEC_OPT_E2_(T, e, __VA_ARGS__)
#define IG_SPEC_OPT_(T, ...)        IG_SPEC_OPT_E_(T, IG_PP_IS_EMPTY_(__VA_ARGS__), __VA_ARGS__)

#define IG_COMP_SPEC_0_(T)          ((const T *)NULL)
#define IG_COMP_SPEC_1_(T, ...)     IG_SPEC_OPT_(T, __VA_ARGS__)
#define IG_COMP_SPEC_E2_(c, ...)    IG_PP_EXPAND_(IG_COMP_SPEC_ ## c ## _(__VA_ARGS__))
#define IG_COMP_SPEC_E_(c, ...)     IG_COMP_SPEC_E2_(c, __VA_ARGS__)
#define IG_COMP_SPEC_(...)          IG_COMP_SPEC_E_(IG_PP_HAS_COMMA_(__VA_ARGS__), __VA_ARGS__)

/* ==================== Declarative Pure-C11 Macros ====================
 * Inside IG_MOUNT(ctx, root) or IG_VIEW(ctx), `_ig_ctx` is bound cleanly to the local context.
 * All internal loop flags are line-unique to guarantee zero -Wshadow warnings.
 */
#define IG_MOUNT(ctx, root) \
    for (ig_ctx_t *_ig_ctx = (ig_builder_mount_begin((ctx), (root)), (ctx)), \
                  *IG_PP_CAT(_ig_mo_, __LINE__) = (ig_ctx_t *)(uintptr_t)1u; \
         IG_PP_CAT(_ig_mo_, __LINE__) != NULL; \
         ig_builder_mount_end(_ig_ctx), IG_PP_CAT(_ig_mo_, __LINE__) = NULL)

/* Bind `_ig_ctx` inside plain C helper functions without touching the builder parent stack */
#define IG_VIEW(ctx) \
    for (ig_ctx_t *_ig_ctx = (ctx), *IG_PP_CAT(_ig_vo_, __LINE__) = (ig_ctx_t *)(uintptr_t)1u; \
         IG_PP_CAT(_ig_vo_, __LINE__) != NULL; \
         IG_PP_CAT(_ig_vo_, __LINE__) = NULL)

/* Mount children into an existing node inside an active IG_MOUNT scope (zero -Wshadow) */
#define IG_INTO(node) \
    for (int IG_PP_CAT(_ig_i_, __LINE__) = (ig_builder_push(_ig_ctx, (node)), 0); \
         IG_PP_CAT(_ig_i_, __LINE__) == 0; \
         ig_builder_pop(_ig_ctx), IG_PP_CAT(_ig_i_, __LINE__) = 1)

/* First-class custom leaf/composite component & slotted container builders */
#define IG_COMPONENT(fn_name, spec_t, ctx_var, spec_var) \
    static inline void IG_PP_CAT(_ig_comp_body_, fn_name)(ig_ctx_t *, ig_ctx_t *, const spec_t *); \
    static inline ig_node_t fn_name(ig_ctx_t *_ig_c_ctx, const spec_t *_ig_c_spec) { \
        static const spec_t _ig_def; \
        ig_node_t _ig_prev = ig_comp_begin_(_ig_c_ctx); \
        IG_PP_CAT(_ig_comp_body_, fn_name)(_ig_c_ctx, _ig_c_ctx, _ig_c_spec ? _ig_c_spec : &_ig_def); \
        return ig_comp_end_(_ig_c_ctx, _ig_prev); \
    } \
    static inline void IG_PP_CAT(_ig_comp_body_, fn_name)( \
        ig_ctx_t *_ig_ctx IG_MAYBE_UNUSED_, ig_ctx_t *ctx_var IG_MAYBE_UNUSED_, \
        const spec_t *spec_var IG_MAYBE_UNUSED_)

#define IG_CALL_COMPONENT(fn_name, ...) \
    (fn_name)(_ig_ctx, IG_COMP_SPEC_(__VA_ARGS__))

#define IG_CONTAINER(fn_name, spec_t, ctx_var, spec_var) \
    static inline ig_node_t IG_PP_CAT(_ig_cont_body_, fn_name)(ig_ctx_t *, ig_ctx_t *, const spec_t *); \
    static inline ig_node_t fn_name(ig_ctx_t *_ig_c_ctx, const spec_t *_ig_c_spec) { \
        static const spec_t _ig_def; \
        return IG_PP_CAT(_ig_cont_body_, fn_name)(_ig_c_ctx, _ig_c_ctx, _ig_c_spec ? _ig_c_spec : &_ig_def); \
    } \
    static inline ig_node_t IG_PP_CAT(_ig_cont_body_, fn_name)( \
        ig_ctx_t *_ig_ctx IG_MAYBE_UNUSED_, ig_ctx_t *ctx_var IG_MAYBE_UNUSED_, \
        const spec_t *spec_var IG_MAYBE_UNUSED_)

#define IG_CALL_CONTAINER(fn_name, ...) \
    for (ig_node_t IG_PP_CAT(_ig_cs_, __LINE__) = IG_CALL_COMPONENT(fn_name, __VA_ARGS__); \
         !ig_node_is_null(IG_PP_CAT(_ig_cs_, __LINE__)) && (ig_builder_push(_ig_ctx, IG_PP_CAT(_ig_cs_, __LINE__)), 1); \
         ig_builder_pop(_ig_ctx), IG_PP_CAT(_ig_cs_, __LINE__) = IG_NODE_NULL)

#define IG_CONTAINER_SCOPE_(fn, ...) \
    for (int IG_PP_CAT(_ig_c_, __LINE__) = (ig_builder_push(_ig_ctx, (fn)(_ig_ctx, (__VA_ARGS__))), 0); \
         IG_PP_CAT(_ig_c_, __LINE__) == 0; \
         ig_builder_pop(_ig_ctx), IG_PP_CAT(_ig_c_, __LINE__) = 1)

#define IG_CONTAINER_SCOPE_PUSH_(fn, ...) \
    for (int IG_PP_CAT(_ig_c_, __LINE__) = ((void)(fn)(_ig_ctx, (__VA_ARGS__)), 0); \
         IG_PP_CAT(_ig_c_, __LINE__) == 0; \
         ig_builder_pop(_ig_ctx), IG_PP_CAT(_ig_c_, __LINE__) = 1)

#define IG_BOX(...)    IG_CONTAINER_SCOPE_PUSH_(ig_build_box_push_dispatch_, __VA_ARGS__)
#define IG_ROW(...)    IG_CONTAINER_SCOPE_PUSH_(ig_build_row_push_dispatch_, __VA_ARGS__)
#define IG_COL(...)    IG_CONTAINER_SCOPE_PUSH_(ig_build_col_push_dispatch_, __VA_ARGS__)
#define IG_GRID(...)   IG_CONTAINER_SCOPE_PUSH_(ig_build_grid_push_, __VA_ARGS__)
#define IG_SCROLL(...) IG_CONTAINER_SCOPE_PUSH_(ig_build_scroll_push_, __VA_ARGS__)
#define IG_CARD(...)   IG_CONTAINER_SCOPE_PUSH_(ig_build_card_push_dispatch_, __VA_ARGS__)

#define IG_TEXT(str, ...)          ig_build_text_dispatch_(_ig_ctx, (str), (__VA_ARGS__))
#define IG_TEXT_BIND(str_sig, ...) ig_build_text_bind_dispatch_(_ig_ctx, (str_sig), (__VA_ARGS__))
#define IG_TEXT_SIG(str_sig, ...)  ig_build_text_bind_dispatch_(_ig_ctx, (str_sig), (__VA_ARGS__))
#define IG_BUTTON(...)             ig_build_button_dispatch_(_ig_ctx, (__VA_ARGS__))
#define IG_SLIDER(...)             ig_build_slider(_ig_ctx, (__VA_ARGS__))
#define IG_ICON(ic, ...)           ig_build_icon(_ig_ctx, (ic), (__VA_ARGS__))
#define IG_IMAGE(id, ...)          ig_build_image_dispatch_(_ig_ctx, (id), (__VA_ARGS__))
#define IG_SPACER()                ig_build_spacer(_ig_ctx)
#define IG_DIVIDER()               ig_build_divider(_ig_ctx)

#define IG_SHOW(cond_sig, mount_then, mount_else, ud) \
    ig_show(_ig_ctx, ig_builder_parent(_ig_ctx), (cond_sig), (mount_then), (mount_else), (ud))

#define IG_REACTIVE_SLOT(dep_sig, mount_fn, ud) \
    ig_reactive_slot(_ig_ctx, ig_builder_parent(_ig_ctx), (dep_sig), (mount_fn), (ud))

#define IG_SWITCH(key_sig) \
    for (int IG_PP_CAT(_ig_sw_, __LINE__) = (ig_builder_switch_begin(_ig_ctx, (key_sig)), 0); \
         IG_PP_CAT(_ig_sw_, __LINE__) == 0; \
         ig_builder_switch_end(_ig_ctx), IG_PP_CAT(_ig_sw_, __LINE__) = 1)

#define IG_MATCH(val, mount_fn, ud) \
    ig_builder_switch_match(_ig_ctx, (val), (mount_fn), (ud))

#define IG_MATCH_DEFAULT(mount_fn, ud) \
    ig_builder_switch_default(_ig_ctx, (mount_fn), (ud))

#define IG_FOR(list_sig, count_fn, key_fn, mount_row, ud) \
    ig_for(_ig_ctx, ig_builder_parent(_ig_ctx), (list_sig), (count_fn), (key_fn), (mount_row), (ud))

#ifdef __cplusplus
}
#endif

#endif /* IGNI_BUILDER_H */
