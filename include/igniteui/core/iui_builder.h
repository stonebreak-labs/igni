#ifndef IGNITE_UI_BUILDER_H
#define IGNITE_UI_BUILDER_H

#include "iui_types.h"
#include "iui_scene.h"
#include "iui_signal.h"
#include "iui_event.h"
#include "iui_a11y.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Pure-C11 Declarative Builder API ====================
 * Zero templating syntax, zero DSLs, zero codegen outside the C11 compiler.
 * Restrained ISO C11 macros + designated initializers mounting retained SoA nodes once.
 */

typedef struct {
    iui_align_t align_x;
    iui_align_t align_y;
    iui_edges_t pad;
    iui_edges_t margin;
    iui_len_t   w;
    iui_len_t   h;
    iui_len_t   min_w;
    iui_len_t   max_w;
    iui_len_t   min_h;
    iui_len_t   max_h;
    iui_len_t      gap;
    bool           fill;
    bool           wrap;
    iui_flex_dir_t dir;
    bool           scroll_x;
    bool           scroll_y;
    bool           clip_overflow;
    bool           auto_gutter;
    bool           portal_root;     /* if true, marks node as overlay portal containment boundary */
    bool           no_shrink;       /* if true, flex_shrink = 0.0f */
    bool           flex_shrink_set; /* if true, honors flex_shrink even when 0.0f */
    float          flex_shrink;     /* 0 default preserves 1.0f unless no_shrink or flex_shrink_set */
    iui_cursor_t   cursor;
    iui_bp_rule_t  show_from_bp;    /* IUI_FROM_BP(bp): visible when cur_bp >= bp */
    iui_bp_rule_t  show_until_bp;   /* IUI_UNTIL_BP(bp): visible when cur_bp <= bp */
    iui_bp_rule_t  stack_below_bp;  /* IUI_BELOW_BP(bp): switch ROW->COL when cur_bp < bp */
} iui_box_layout_spec_t;

typedef struct {
    iui_color_tok_t bg_tok;
    iui_rgba_t      bg_color;
    iui_color_tok_t border_tok;
    float           border_w;
    float           radius_rem;
    iui_elev_t      elev;
    float           inner_rim;   /* 0 = off; >0 = analytical curved 1px inner top specular rim (0..1) */
    bool            tactile_sheen; /* subtle vertical studio-light bevel sheen */
    float           backdrop_blur;
    bool            glass_crystal;
    float           glass_bevel_px;
    float           opacity;     /* 0 = default 1.0f */
    int16_t         z_index;
    iui_sig_t       bg_sig;      /* optional reactive rgba signal -> paint-only (0 layout!) */
    iui_sig_t       opacity_sig; /* optional reactive f32 signal  -> paint-only (0 layout!) */
    iui_sig_t       visible_sig; /* optional reactive bool signal -> toggles DISPLAY_NONE */
} iui_box_style_spec_t;

typedef struct {
    iui_box_layout_spec_t layout;
    iui_box_style_spec_t  style;
    iui_a11y_role_t       role;
    const char           *a11y_label;
    uint64_t              user_id;
} iui_box_t;

typedef struct {
    iui_len_t     gap;
    iui_edges_t   pad;
    iui_align_t   align_x;
    iui_align_t   align_y;
    iui_len_t     w;
    iui_len_t     h;
    bool          wrap;
    bool          fill;
    iui_bp_rule_t show_from_bp;
    iui_bp_rule_t show_until_bp;
    iui_bp_rule_t stack_below_bp;
} iui_row_t;

typedef struct {
    iui_len_t     gap;
    iui_edges_t   pad;
    iui_align_t   align_x;
    iui_align_t   align_y;
    iui_len_t     w;
    iui_len_t     h;
    bool          fill;
    iui_bp_rule_t show_from_bp;
    iui_bp_rule_t show_until_bp;
} iui_col_t;

typedef struct {
    const char *cols;   /* CSS Grid track spec, e.g. "16rem 1fr" or "repeat(auto-fit, minmax(14rem, 1fr))" */
    const char *rows;
    iui_len_t   gap;
    iui_len_t   gap_x;
    iui_len_t   gap_y;
    iui_edges_t pad;
    bool        fill;
} iui_grid_t;

typedef struct {
    bool        scroll_x;
    bool        scroll_y;
    bool        fill;
    bool        no_auto_gutter; /* false = auto-reserve right/bottom gutter when overflowing */
    iui_len_t   w;
    iui_len_t   h;
    iui_edges_t pad;
} iui_scroll_t;

typedef struct {
    const char *title;
    const char *subtitle;
    const char *badge;
    iui_tone_t  tone;
    iui_len_t   max_w;
    iui_elev_t  elev;
    float       inner_rim;       /* 0 = default (0.075f); <0 = explicitly disabled */
    float       backdrop_blur;
    bool        glass_crystal;
    float       glass_bevel_px;
    iui_len_t   gap;
} iui_card_t;

typedef struct {
    iui_type_role_t     role;
    iui_color_tok_t     fg_tok;
    iui_rgba_t          fg_color;
    bool                wrap;
    bool                monospace;
    bool                selectable;
    bool                non_selectable;
    bool                no_shrink;
    bool                fixed_box;  /* paint-only text updates when new text fits existing box (0 layout!) */
    iui_text_overflow_t overflow;
    iui_text_align_t    align;
    iui_sig_t           fg_sig; /* optional reactive rgba signal -> paint-only (0 layout!) */
    iui_bp_rule_t       show_from_bp;
    iui_bp_rule_t       show_until_bp;
} iui_text_t;

typedef enum {
    IUI_BTN_SURFACE = 0,
    IUI_BTN_SOLID,
    IUI_BTN_TINTED,
    IUI_BTN_GHOST,
    IUI_BTN_OUTLINE,
    IUI_BTN_DANGER
} iui_btn_variant_t;

typedef struct {
    const char       *label;
    const char       *a11y_label;
    iui_icon_t        icon;
    iui_btn_variant_t variant;
    iui_tone_t        tone;
    bool              disabled;
    iui_sig_t         disabled_sig; /* optional reactive bool signal -> paint-only (0 layout!) */
    iui_sig_t         label_sig;    /* optional reactive str signal */
    iui_sig_t         tone_sig;     /* optional reactive i32 (iui_tone_t) signal -> paint-only! */
    iui_ev_fn         on_click;
    void             *ud;
    iui_bp_rule_t     show_from_bp;
    iui_bp_rule_t     show_until_bp;
} iui_btn_t;

typedef struct {
    const char *label;
    iui_sig_t   value;      /* f32 reactive signal in [min..max] */
    float       min_val;    /* default 0.0f */
    float       max_val;    /* default 1.0f if max_val <= min_val */
    float       step;       /* keyboard step, default 0.05f */
} iui_slider_t;

typedef struct {
    float           size_rem;
    iui_color_tok_t fg_tok;
    iui_rgba_t      fg_color;
    iui_bp_rule_t   show_from_bp;
    iui_bp_rule_t   show_until_bp;
} iui_icon_spec_t;

typedef struct {
    iui_len_t       w;
    iui_len_t       h;
    float           radius_rem;
    iui_rgba_t      tint;
    iui_image_fit_t fit;
    bool            dimmed;
    const char     *a11y_label;
} iui_image_spec_t;

/* Builder stack state (instance-owned inside iui_ctx_t — zero static globals!) */
void       iui_builder_mount_begin(iui_ctx_t *ctx, iui_node_t root);
void       iui_builder_mount_end(iui_ctx_t *ctx);
void       iui_builder_push(iui_ctx_t *ctx, iui_node_t node);
void       iui_builder_pop(iui_ctx_t *ctx);
iui_node_t iui_builder_parent(const iui_ctx_t *ctx);
iui_node_t iui_builder_last(const iui_ctx_t *ctx);

/* Element creation helpers bound to current builder parent */
iui_node_t iui_build_box(iui_ctx_t *ctx, const iui_box_t *spec);
iui_node_t iui_build_row(iui_ctx_t *ctx, const iui_row_t *spec);
iui_node_t iui_build_col(iui_ctx_t *ctx, const iui_col_t *spec);
iui_node_t iui_build_grid(iui_ctx_t *ctx, const iui_grid_t *spec);
iui_node_t iui_build_scroll(iui_ctx_t *ctx, const iui_scroll_t *spec);
iui_node_t iui_build_card(iui_ctx_t *ctx, const iui_card_t *spec);
iui_node_t iui_build_text(iui_ctx_t *ctx, const char *str, const iui_text_t *spec);
iui_node_t iui_build_text_bind(iui_ctx_t *ctx, iui_sig_t str_sig, const iui_text_t *spec);
iui_node_t iui_build_button(iui_ctx_t *ctx, const iui_btn_t *spec);
iui_node_t iui_build_slider(iui_ctx_t *ctx, const iui_slider_t *spec);
iui_node_t iui_build_icon(iui_ctx_t *ctx, iui_icon_t icon, const iui_icon_spec_t *spec);
iui_node_t iui_build_image(iui_ctx_t *ctx, uint32_t img_id, const iui_image_spec_t *spec);
iui_node_t iui_build_spacer(iui_ctx_t *ctx);

/* Switch builder helpers for IUI_SWITCH / IUI_MATCH ergonomics */
void       iui_builder_switch_begin(iui_ctx_t *ctx, iui_sig_t key_sig);
void       iui_builder_switch_match(iui_ctx_t *ctx, int32_t val, iui_mount_fn fn, void *ud);
void       iui_builder_switch_default(iui_ctx_t *ctx, iui_mount_fn fn, void *ud);
void       iui_builder_switch_end(iui_ctx_t *ctx);

/* ==================== Declarative Pure-C11 Macros ====================
 * Inside IUI_MOUNT(ctx, root), `_iui_ctx` is bound cleanly to the local context.
 * All internal loop flags are line-unique to guarantee zero -Wshadow warnings.
 */
#define IUI_MOUNT(ctx, root) \
    for (iui_ctx_t *_iui_ctx = (iui_builder_mount_begin((ctx), (root)), (ctx)); \
         _iui_ctx != NULL; \
         iui_builder_mount_end(_iui_ctx), _iui_ctx = NULL)

/* Mount children into an existing node inside an active IUI_MOUNT scope (zero -Wshadow) */
#define IUI_INTO(node) \
    for (int IUI_PP_CAT(_iui_i_, __LINE__) = (iui_builder_push(_iui_ctx, (node)), 0); \
         IUI_PP_CAT(_iui_i_, __LINE__) == 0; \
         iui_builder_pop(_iui_ctx), IUI_PP_CAT(_iui_i_, __LINE__) = 1)

#define IUI_CONTAINER_SCOPE_(fn, ...) \
    for (int IUI_PP_CAT(_iui_c_, __LINE__) = (iui_builder_push(_iui_ctx, (fn)(_iui_ctx, (__VA_ARGS__))), 0); \
         IUI_PP_CAT(_iui_c_, __LINE__) == 0; \
         iui_builder_pop(_iui_ctx), IUI_PP_CAT(_iui_c_, __LINE__) = 1)

#define IUI_BOX(...)    IUI_CONTAINER_SCOPE_(iui_build_box, __VA_ARGS__)
#define IUI_ROW(...)    IUI_CONTAINER_SCOPE_(iui_build_row, __VA_ARGS__)
#define IUI_COL(...)    IUI_CONTAINER_SCOPE_(iui_build_col, __VA_ARGS__)
#define IUI_GRID(...)   IUI_CONTAINER_SCOPE_(iui_build_grid, __VA_ARGS__)
#define IUI_SCROLL(...) IUI_CONTAINER_SCOPE_(iui_build_scroll, __VA_ARGS__)
#define IUI_CARD(...)   IUI_CONTAINER_SCOPE_(iui_build_card, __VA_ARGS__)

#define IUI_TEXT(str, ...)          iui_build_text(_iui_ctx, (str), (__VA_ARGS__))
#define IUI_TEXT_BIND(str_sig, ...) iui_build_text_bind(_iui_ctx, (str_sig), (__VA_ARGS__))
#define IUI_BUTTON(...)             iui_build_button(_iui_ctx, (__VA_ARGS__))
#define IUI_SLIDER(...)             iui_build_slider(_iui_ctx, (__VA_ARGS__))
#define IUI_ICON(ic, ...)           iui_build_icon(_iui_ctx, (ic), (__VA_ARGS__))
#define IUI_IMAGE(id, ...)          iui_build_image(_iui_ctx, (id), (__VA_ARGS__))
#define IUI_SPACER()                iui_build_spacer(_iui_ctx)

#define IUI_SHOW(cond_sig, mount_then, mount_else, ud) \
    iui_show(_iui_ctx, iui_builder_parent(_iui_ctx), (cond_sig), (mount_then), (mount_else), (ud))

#define IUI_REACTIVE_SLOT(dep_sig, mount_fn, ud) \
    iui_reactive_slot(_iui_ctx, iui_builder_parent(_iui_ctx), (dep_sig), (mount_fn), (ud))

#define IUI_SWITCH(key_sig) \
    for (int IUI_PP_CAT(_iui_sw_, __LINE__) = (iui_builder_switch_begin(_iui_ctx, (key_sig)), 0); \
         IUI_PP_CAT(_iui_sw_, __LINE__) == 0; \
         iui_builder_switch_end(_iui_ctx), IUI_PP_CAT(_iui_sw_, __LINE__) = 1)

#define IUI_MATCH(val, mount_fn, ud) \
    iui_builder_switch_match(_iui_ctx, (val), (mount_fn), (ud))

#define IUI_MATCH_DEFAULT(mount_fn, ud) \
    iui_builder_switch_default(_iui_ctx, (mount_fn), (ud))

#define IUI_FOR(list_sig, count_fn, key_fn, mount_row, ud) \
    iui_for(_iui_ctx, iui_builder_parent(_iui_ctx), (list_sig), (count_fn), (key_fn), (mount_row), (ud))

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_BUILDER_H */
