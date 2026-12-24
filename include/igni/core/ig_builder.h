#ifndef IGNI_BUILDER_H
#define IGNI_BUILDER_H

#include "ig_types.h"
#include "ig_scene.h"
#include "ig_signal.h"
#include "ig_event.h"
#include "ig_a11y.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Pure-C11 Declarative Builder API ====================
 * Zero templating syntax, zero DSLs, zero codegen outside the C11 compiler.
 * Restrained ISO C11 macros + designated initializers mounting retained SoA nodes once.
 */

typedef struct {
    ig_edges_t    pad;
    ig_edges_t    margin;
    ig_len_t      w;
    ig_len_t      h;
    ig_len_t      min_w;
    ig_len_t      max_w;
    ig_len_t      min_h;
    ig_len_t      max_h;
    ig_len_t      gap;
    ig_align_t    align_x;
    ig_align_t    align_y;
    ig_flex_dir_t dir;
    float         flex_shrink;      /* 0 default preserves 1.0f unless no_shrink or flex_shrink_set */
    ig_cursor_t   cursor;
    bool          fill;
    bool          wrap;
    bool          scroll_x;
    bool          scroll_y;
    bool          clip_overflow;
    bool          auto_gutter;
    bool          portal_root;      /* if true, marks node as overlay portal containment boundary */
    bool          no_shrink;        /* if true, flex_shrink = 0.0f */
    bool          flex_shrink_set;  /* if true, honors flex_shrink even when 0.0f */
    ig_bp_rule_t  show_from_bp;     /* IG_FROM_BP(bp): visible when cur_bp >= bp */
    ig_bp_rule_t  show_until_bp;    /* IG_UNTIL_BP(bp): visible when cur_bp <= bp */
    ig_bp_rule_t  stack_below_bp;   /* IG_BELOW_BP(bp): switch ROW->COL when cur_bp < bp */
} ig_box_layout_spec_t;

typedef struct {
    ig_rgba_t      bg_color;
    ig_color_tok_t bg_tok;
    ig_color_tok_t border_tok;
    ig_elev_t      elev;
    float          border_w;
    float          radius_rem;
    float          inner_rim;       /* 0 = off; >0 = analytical curved 1px inner top specular rim (0..1) */
    float          backdrop_blur;
    float          glass_bevel_px;
    float          opacity;         /* 0 = default 1.0f */
    ig_sig_t       bg_sig;          /* optional reactive rgba signal -> paint-only (0 layout!) */
    ig_sig_t       opacity_sig;     /* optional reactive f32 signal  -> paint-only (0 layout!) */
    ig_sig_t       visible_sig;     /* optional reactive bool signal -> toggles DISPLAY_NONE */
    int16_t        z_index;
    bool           tactile_sheen;   /* subtle vertical studio-light bevel sheen */
    bool           glass_crystal;
} ig_box_style_spec_t;

typedef struct {
    const char           *a11y_label;
    uint64_t              user_id;
    ig_box_layout_spec_t  layout;
    ig_box_style_spec_t   style;
    ig_a11y_role_t        role;
} ig_box_t;

typedef struct {
    ig_edges_t   pad;
    ig_len_t     gap;
    ig_len_t     w;
    ig_len_t     h;
    ig_align_t   align_x;
    ig_align_t   align_y;
    bool         wrap;
    bool         fill;
    ig_bp_rule_t show_from_bp;
    ig_bp_rule_t show_until_bp;
    ig_bp_rule_t stack_below_bp;
} ig_row_t;

typedef struct {
    ig_edges_t   pad;
    ig_len_t     gap;
    ig_len_t     w;
    ig_len_t     h;
    ig_align_t   align_x;
    ig_align_t   align_y;
    bool         fill;
    ig_bp_rule_t show_from_bp;
    ig_bp_rule_t show_until_bp;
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
    const char *title;
    const char *subtitle;
    const char *badge;
    ig_len_t    max_w;
    ig_len_t    gap;
    ig_tone_t   tone;
    ig_elev_t   elev;
    float       inner_rim;       /* 0 = default (0.075f); <0 = explicitly disabled */
    float       backdrop_blur;
    float       glass_bevel_px;
    bool        glass_crystal;
} ig_card_t;

typedef struct {
    ig_rgba_t          fg_color;
    ig_type_role_t     role;
    ig_color_tok_t     fg_tok;
    ig_text_overflow_t overflow;
    ig_text_align_t    align;
    ig_sig_t           fg_sig; /* optional reactive rgba signal -> paint-only (0 layout!) */
    uint16_t           max_lines; /* 0 = unlimited; with .wrap=true clamps & ellipsizes final line + auto-tooltip */
    bool               wrap;
    bool               monospace;
    bool               selectable;
    bool               non_selectable;
    bool               no_shrink;
    bool               fixed_box;  /* paint-only text updates when new text fits existing box (0 layout!) */
    ig_bp_rule_t       show_from_bp;
    ig_bp_rule_t       show_until_bp;
} ig_text_t;

typedef enum {
    IG_BTN_SURFACE = 0,
    IG_BTN_SOLID,
    IG_BTN_TINTED,
    IG_BTN_GHOST,
    IG_BTN_OUTLINE,
    IG_BTN_DANGER
} ig_btn_variant_t;

typedef struct {
    const char       *label;
    const char       *a11y_label;
    const char       *href;         /* optional URL / route href stored in cold a11y_pool (0 B hot slab) */
    ig_ev_fn          on_click;
    void             *ud;
    ig_icon_t         icon;
    ig_btn_variant_t  variant;
    ig_tone_t         tone;
    ig_sig_t          disabled_sig; /* optional reactive bool signal -> paint-only (0 layout!) */
    ig_sig_t          label_sig;    /* optional reactive str signal */
    ig_sig_t          tone_sig;     /* optional reactive i32 (ig_tone_t) signal -> paint-only! */
    bool              disabled;
    ig_bp_rule_t      show_from_bp;
    ig_bp_rule_t      show_until_bp;
    ig_sig_t          icon_sig;     /* optional reactive i32 (ig_icon_t) signal -> paint-only (0 layout!) */
} ig_btn_t;

typedef struct {
    const char *label;
    ig_sig_t   value;      /* f32 reactive signal in [min..max] */
    float       min_val;    /* default 0.0f */
    float       max_val;    /* default 1.0f if max_val <= min_val */
    float       step;       /* keyboard step, default 0.05f */
} ig_slider_t;

typedef struct {
    float           size_rem;
    ig_color_tok_t fg_tok;
    ig_rgba_t      fg_color;
    ig_bp_rule_t   show_from_bp;
    ig_bp_rule_t   show_until_bp;
} ig_icon_spec_t;

typedef struct {
    const char     *a11y_label;
    const char     *alt;            /* accessible alt text (takes precedence over a11y_label when set) */
    bool            decorative;     /* true = purely decorative (aria-hidden, exempt from WCAG 1.1.1 alt) */
    ig_sig_t        image_sig;      /* optional reactive i32 signal storing an ig_image_t handle */
    ig_rgba_t       tint;
    ig_len_t        w;
    ig_len_t        h;
    float           aspect_ratio;   /* optional width/height ratio (e.g. 16.0f/9.0f) when one dim is AUTO */
    float           radius_rem;
    ig_image_fit_t  fit;
    bool            dimmed;
    float           blur_px;        /* 0 = sharp; >0 = GPU blurred image backdrop radius in logical px */
    float           saturation;     /* 0 = neutral (1.0) unless has_saturation == true */
    bool            has_saturation; /* set true to apply saturation == 0.0 (grayscale) */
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
ig_node_t ig_build_row(ig_ctx_t *ctx, const ig_row_t *spec);
ig_node_t ig_build_col(ig_ctx_t *ctx, const ig_col_t *spec);
ig_node_t ig_build_grid(ig_ctx_t *ctx, const ig_grid_t *spec);
ig_node_t ig_build_scroll(ig_ctx_t *ctx, const ig_scroll_t *spec);
ig_node_t ig_build_card(ig_ctx_t *ctx, const ig_card_t *spec);
ig_node_t ig_build_text(ig_ctx_t *ctx, const char *str, const ig_text_t *spec);
ig_node_t ig_build_text_bind(ig_ctx_t *ctx, ig_sig_t str_sig, const ig_text_t *spec);
ig_node_t ig_build_button(ig_ctx_t *ctx, const ig_btn_t *spec);
ig_node_t ig_build_button_plain_(ig_ctx_t *ctx, const ig_btn_t *spec);

#if defined(__GNUC__) || defined(__clang__)
static inline __attribute__((always_inline)) ig_node_t ig_build_button_dispatch_(ig_ctx_t *ctx, const ig_btn_t *spec)
#else
static inline ig_node_t ig_build_button_dispatch_(ig_ctx_t *ctx, const ig_btn_t *spec)
#endif
{
    if (spec && !ig_sig_is_null(spec->icon_sig)) {
        return ig_build_button(ctx, spec);
    }
    return ig_build_button_plain_(ctx, spec);
}
ig_node_t ig_build_slider(ig_ctx_t *ctx, const ig_slider_t *spec);
ig_node_t ig_build_icon(ig_ctx_t *ctx, ig_icon_t icon, const ig_icon_spec_t *spec);
ig_node_t ig_build_image(ig_ctx_t *ctx, uint32_t img_id, const ig_image_spec_t *spec);
ig_node_t ig_build_spacer(ig_ctx_t *ctx);

/* Switch builder helpers for IG_SWITCH / IG_MATCH ergonomics */
void       ig_builder_switch_begin(ig_ctx_t *ctx, ig_sig_t key_sig);
void       ig_builder_switch_match(ig_ctx_t *ctx, int32_t val, ig_mount_fn fn, void *ud);
void       ig_builder_switch_default(ig_ctx_t *ctx, ig_mount_fn fn, void *ud);
void       ig_builder_switch_end(ig_ctx_t *ctx);

/* ==================== Declarative Pure-C11 Macros ====================
 * Inside IG_MOUNT(ctx, root), `_ig_ctx` is bound cleanly to the local context.
 * All internal loop flags are line-unique to guarantee zero -Wshadow warnings.
 */
#define IG_MOUNT(ctx, root) \
    for (ig_ctx_t *_ig_ctx = (ig_builder_mount_begin((ctx), (root)), (ctx)); \
         _ig_ctx != NULL; \
         ig_builder_mount_end(_ig_ctx), _ig_ctx = NULL)

/* Mount children into an existing node inside an active IG_MOUNT scope (zero -Wshadow) */
#define IG_INTO(node) \
    for (int IG_PP_CAT(_ig_i_, __LINE__) = (ig_builder_push(_ig_ctx, (node)), 0); \
         IG_PP_CAT(_ig_i_, __LINE__) == 0; \
         ig_builder_pop(_ig_ctx), IG_PP_CAT(_ig_i_, __LINE__) = 1)

#define IG_CONTAINER_SCOPE_(fn, ...) \
    for (int IG_PP_CAT(_ig_c_, __LINE__) = (ig_builder_push(_ig_ctx, (fn)(_ig_ctx, (__VA_ARGS__))), 0); \
         IG_PP_CAT(_ig_c_, __LINE__) == 0; \
         ig_builder_pop(_ig_ctx), IG_PP_CAT(_ig_c_, __LINE__) = 1)

#define IG_BOX(...)    IG_CONTAINER_SCOPE_(ig_build_box, __VA_ARGS__)
#define IG_ROW(...)    IG_CONTAINER_SCOPE_(ig_build_row, __VA_ARGS__)
#define IG_COL(...)    IG_CONTAINER_SCOPE_(ig_build_col, __VA_ARGS__)
#define IG_GRID(...)   IG_CONTAINER_SCOPE_(ig_build_grid, __VA_ARGS__)
#define IG_SCROLL(...) IG_CONTAINER_SCOPE_(ig_build_scroll, __VA_ARGS__)
#define IG_CARD(...)   IG_CONTAINER_SCOPE_(ig_build_card, __VA_ARGS__)

#define IG_TEXT(str, ...)          ig_build_text(_ig_ctx, (str), (__VA_ARGS__))
#define IG_TEXT_BIND(str_sig, ...) ig_build_text_bind(_ig_ctx, (str_sig), (__VA_ARGS__))
#define IG_TEXT_SIG(str_sig, ...)  ig_build_text_bind(_ig_ctx, (str_sig), (__VA_ARGS__))
#define IG_BUTTON(...)             ig_build_button_dispatch_(_ig_ctx, (__VA_ARGS__))
#define IG_SLIDER(...)             ig_build_slider(_ig_ctx, (__VA_ARGS__))
#define IG_ICON(ic, ...)           ig_build_icon(_ig_ctx, (ic), (__VA_ARGS__))
#define IG_IMAGE(id, ...)          ig_build_image(_ig_ctx, (id), (__VA_ARGS__))
#define IG_SPACER()                ig_build_spacer(_ig_ctx)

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
