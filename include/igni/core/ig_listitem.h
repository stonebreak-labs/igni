#ifndef IGNI_LISTITEM_H
#define IGNI_LISTITEM_H

#include "ig_types.h"
#include "ig_scene.h"
#include "ig_signal.h"
#include "ig_event.h"
#include "ig_a11y.h"
#include "ig_image.h"
#include "ig_builder.h"
#include "ig_components.h"
#include "ig_collections.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Rich Multi-Slot List Item (IG_LIST_ITEM) ====================
 * Zero-boilerplate WCAG-compliant row composing:
 *   - Leading slot: icon / reactive icon_sig / GPU image / custom mount_leading
 *   - Flex-grow body column (min_w = 0) with auto-ellipsized title & optional subtitle
 *   - Right-aligned shrink-0 meta label & optional hover/focus-within trailing actions
 *   - Declarative selection (selected_sig or ig_selection_t with plain/Ctrl/Shift click),
 *     deep-cloned context menu, disabled_sig, and >= 24px WCAG 2.5.8 hit target.
 * Isolated in src/core/ig_comp_listitem.c (0 B in minimal WASM when unused).
 */

typedef void (*ig_list_slot_fn)(ig_ctx_t *ctx, void *ud);

typedef struct {
    /* Leading slot (priority: mount_leading > leading_image > leading_icon / leading_icon_sig) */
    ig_icon_t                  leading_icon;
    ig_sig_t                   leading_icon_sig;   /* optional reactive i32 (ig_icon_t) signal */
    ig_color_tok_t             leading_icon_tok;   /* default IG_TOK_FG_SECONDARY */
    ig_image_t                 leading_image;      /* optional GPU image handle (IG_IMAGE_NULL = none) */
    ig_sig_t                   leading_image_sig;  /* optional reactive i32 (ig_image_t) signal */
    float                      leading_size_rem;   /* default 2.0rem (image) / 1.05rem (icon) */
    float                      leading_radius_rem; /* default 0.35rem (image) */
    ig_list_slot_fn            mount_leading;      /* optional custom leading slot */

    /* Body column (ig_grow(1.0f), min_w = ig_px(0) so flex ellipsis never pushes trailing off-screen) */
    const char                *title;
    ig_sig_t                   title_sig;          /* optional reactive str signal */
    bool                       wrap_title;         /* false = IG_TEXT_ELLIPSIS; true = wrap + max_lines */
    uint16_t                   max_lines;          /* default 2 when wrap_title == true */

    const char                *subtitle;
    ig_sig_t                   subtitle_sig;       /* optional reactive str signal */
    uint16_t                   subtitle_max_lines; /* 0 = IG_TEXT_ELLIPSIS; >0 = wrap + max_lines */

    /* Meta & trailing slots (shrink 0) */
    const char                *meta;
    ig_sig_t                   meta_sig;           /* optional reactive str signal */
    ig_list_slot_fn            mount_trailing;     /* optional custom trailing actions slot */
    bool                       trailing_on_hover;  /* reveal on row hover / focus-within (0 layout shift) */

    /* Interactivity, selection & context menu */
    ig_sig_t                   selected_sig;       /* optional bool signal marking active/selected state */
    ig_selection_t            *selection;          /* optional multi-selection controller */
    uint64_t                   item_key;           /* 64-bit item key for ig_selection_t */
    uint32_t                   item_index;         /* static item index for ig_selection_t */
    ig_sig_t                   index_sig;          /* optional reactive i32 index (overrides item_index) */
    uint32_t                   total_count;        /* optional total item count for Shift+Click range */
    ig_sig_t                   total_count_sig;    /* optional reactive i32 total count for Shift+Click */
    ig_sel_key_fn              key_at;             /* optional key lookup callback for Shift+Click range */
    void                      *key_at_ud;          /* optional userdata for key_at (defaults to ud) */

    ig_ev_fn                   on_click;
    ig_ev_fn                   on_double_click;
    ig_ev_fn                   on_right_click;
    const struct ig_menu_item *menu_items;         /* deep-cloned so stack literals never dangle */
    uint32_t                   menu_count;
    void                      *ud;

    const char                *tooltip;
    const char                *a11y_label;         /* defaults to title */
    ig_a11y_role_t             role;               /* default IG_A11Y_ROLE_LISTITEM */
    ig_sig_t                   disabled_sig;       /* optional reactive bool signal (0 layout!) */
    bool                       disabled;
    bool                       compact;            /* compact density while preserving >= 24px target */
    ig_color_tok_t             hover_bg_tok;       /* IG_TOK_NONE -> IG_TOK_SURFACE_HOVER */
    ig_color_tok_t             press_bg_tok;       /* IG_TOK_NONE -> IG_TOK_SURFACE_HIGHEST */
} ig_list_item_t;

ig_node_t ig_build_list_item(ig_ctx_t *ctx, const ig_list_item_t *spec);

#define IG_LIST_ITEM(...) ig_build_list_item(_ig_ctx, (__VA_ARGS__))

/* ==================== Inline Click / F2 / Enter to Rename (IG_INLINE_EDIT) ====================
 * Display-mode focusable row that switches in-place into an inline TextField on double-click,
 * Enter, or F2 (or single-click when activate_on_single_click == true).
 *   - Enter / blur commits (updates value_sig & fires on_commit when changed & valid).
 *   - Escape cancels (stops propagation so enclosing modals/popovers stay open!), reverts
 *     without modifying value_sig, fires on_cancel, and restores focus to the display node.
 * Isolated in src/core/ig_comp_listitem.c (0 B in minimal WASM when unused).
 */

typedef void (*ig_inline_edit_commit_fn)(ig_ctx_t *ctx, const char *new_text, void *ud);
typedef void (*ig_inline_edit_cancel_fn)(ig_ctx_t *ctx, void *ud);

typedef struct {
    ig_sig_t                 value_sig;                /* optional bidirectional str signal */
    const char              *initial_text;             /* initial text when value_sig is null */
    const char              *placeholder;              /* fallback placeholder when empty */
    const char              *a11y_label;               /* accessible name (default "Inline rename") */
    ig_type_role_t           role;                     /* display text role (default IG_TYPE_BODY) */
    ig_len_t                 w;                        /* default ig_pct(100.0f) */
    bool                     activate_on_single_click; /* false = dblclick/Enter/F2; true = single-click too */
    bool                     select_all_on_edit;       /* default true; set no_select_all=true to disable */
    bool                     no_select_all;            /* true = place caret at end instead of selecting all */
    bool                     allow_empty;              /* false = reject/revert whitespace-only commits */
    ig_inline_edit_commit_fn on_commit;
    ig_inline_edit_cancel_fn on_cancel;
    void                    *ud;
    ig_sig_t                 disabled_sig;             /* optional reactive bool signal (0 layout!) */
    bool                     disabled;
} ig_inline_edit_t;

ig_node_t ig_build_inline_edit(ig_ctx_t *ctx, const ig_inline_edit_t *spec);

#define IG_INLINE_EDIT(...) ig_build_inline_edit(_ig_ctx, (__VA_ARGS__))

#ifdef __cplusplus
}
#endif

#endif /* IGNI_LISTITEM_H */
