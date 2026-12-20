#ifndef IGNITE_UI_NAV_H
#define IGNITE_UI_NAV_H

#include "iui_clay.h"
#include "iui_input.h"
#include "iui_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * WCAG 2.2 AA+ Keyboard Focus Manager, Vimium Hint Overlay, and
 * Fuzzy Command Palette for libigniteui core.
 *
 * Strictly OS-, GPU-, and application-agnostic. Zero per-frame heap allocations.
 */

#define IUI_FOCUS_MAX_ITEMS     384u
#define IUI_FOCUS_SCOPE_MAIN    0u
#define IUI_FOCUS_SCOPE_MODAL   100u
#define IUI_FOCUS_SCOPE_POPUP   150u
#define IUI_FOCUS_SCOPE_PALETTE 200u

typedef enum {
    IUI_ROLE_BUTTON = 0,
    IUI_ROLE_TOGGLE,
    IUI_ROLE_TAB,
    IUI_ROLE_SLIDER_H,
    IUI_ROLE_SLIDER_V,
    IUI_ROLE_LIST_ROW,
    IUI_ROLE_TEXTFIELD,
    IUI_ROLE_ACCORDION,
    IUI_ROLE_SELECT,
    IUI_ROLE_TABLE_ROW,
    IUI_ROLE_CHECKBOX,
    IUI_ROLE_RADIO,
    IUI_ROLE_SWITCH,
    IUI_ROLE_SPLITTER,
    IUI_ROLE_TREE_ROW,
    IUI_ROLE_MENU_ITEM,
    IUI_ROLE_TEXTAREA,
} iui_focus_role_t;

typedef struct {
    uint32_t         id;         /* Clay_ElementId.id */
    uint32_t         scroll_id;  /* Optional enclosing scroll container Clay_ElementId.id (0 = none) */
    iui_focus_role_t role;
    uint8_t          scope;
    bool             is_primary; /* Primary CTA (e.g. IUI_BTN_SOLID) gets first hint key in its row */
    float            x, y, w, h; /* Logical bounding box from Clay_GetElementData */
    float            radius;     /* Corner radius for matching focus ring */
    char             label[64];  /* Accessible name / description */
    char             value[64];  /* Optional live accessible value (slider %, select option, on/off) */
} iui_focus_item_t;

typedef struct {
    iui_focus_item_t items[IUI_FOCUS_MAX_ITEMS];
    uint32_t         item_count;

    /* Per-frame duplicate element-ID detection (fed into iui_audit_frame) */
    uint32_t         dup_ids[16];
    uint32_t         dup_count;

    uint32_t         focused_id;
    bool             keyboard_mode;       /* True while navigating via keyboard; cleared on pointer click */
    uint8_t          active_scope;        /* Active focus-trap scope (0 = main view) */
    uint8_t          prev_scope;
    uint32_t         saved_focus_id;      /* Restored when modal scope pops */
    bool             want_focus_first;    /* Focus first item in active_scope on end_frame */
    bool             want_scroll_visible; /* Auto-scroll focused item into view on end_frame */

    /* One-shot pending keyboard actions consumed during build_layout */
    uint32_t         pending_activate_id;
    uint32_t         pending_step_id;
    int              pending_step_x;      /* -1/+1 step, -999=Home, +999=End */
    int              pending_step_y;      /* -1/+1 step, -999=Home, +999=End */

    /* Cached bounding box of currently focused item (for ring rendering) */
    bool             has_focused_box;
    float            focus_x, focus_y, focus_w, focus_h, focus_r;
    float            focus_clip[4];       /* Logical clip rect from enclosing scroll container */
    bool             has_focus_clip;
} iui_focus_t;

void iui_focus_init(iui_focus_t *f);
void iui_focus_begin_frame(iui_focus_t *f);

void iui_focus_register(iui_focus_t *f, uint32_t elem_id, iui_focus_role_t role,
                        uint32_t scroll_id, uint8_t scope, float radius, const char *label);

void iui_focus_mark_primary(iui_focus_t *f, uint32_t elem_id);
void iui_focus_set_value(iui_focus_t *f, uint32_t elem_id, const char *value_str);

bool iui_focus_end_frame(iui_focus_t *f);

void iui_focus_on_pointer_down(iui_focus_t *f);
void iui_focus_set_focused(iui_focus_t *f, uint32_t elem_id, bool keyboard_mode);

void iui_focus_push_scope(iui_focus_t *f, uint8_t scope);
void iui_focus_pop_scope(iui_focus_t *f);

bool iui_focus_is_focused(const iui_focus_t *f, uint32_t elem_id);
bool iui_focus_is_focused_visible(const iui_focus_t *f, uint32_t elem_id);
bool iui_focus_consume_activate(iui_focus_t *f, uint32_t elem_id);
int  iui_focus_consume_step_x(iui_focus_t *f, uint32_t elem_id);
int  iui_focus_consume_step_y(iui_focus_t *f, uint32_t elem_id);
bool iui_focus_active_is_textfield(const iui_focus_t *f);
const iui_focus_item_t *iui_focus_find(const iui_focus_t *f, uint32_t elem_id);

bool iui_focus_handle_key(iui_focus_t *f, const iui_key_event_t *ev);

void iui_focus_emit_ring(const iui_focus_t *f, const iui_renderer_t *r, float scale,
                         iui_rgba_t ring_col, iui_rgba_t halo_col);

/* ==================== Vimium-Style Hint Overlay ==================== */

typedef struct {
    uint32_t elem_id;
    bool     is_primary;
    float    x, y, w, h;
    char     code[4];
} iui_hint_target_t;

typedef struct {
    bool              active;
    char              prefix[4];
    int               prefix_len;
    char              shortcut_bar[160];
    iui_hint_target_t targets[IUI_FOCUS_MAX_ITEMS];
    uint32_t          target_count;
} iui_hints_t;

void iui_hints_init(iui_hints_t *h);
void iui_hints_set_summary(iui_hints_t *h, const char *summary);
bool iui_hints_open(iui_hints_t *h, const iui_focus_t *f);
void iui_hints_close(iui_hints_t *h);

bool iui_hints_handle_key(iui_hints_t *h, iui_focus_t *f, const iui_key_event_t *ev);

void iui_hints_emit_overlay(const iui_hints_t *h, const iui_renderer_t *r,
                            const iui_text_measurer_t *measurer, float scale,
                            float win_w, float win_h,
                            iui_rgba_t bg_col, iui_rgba_t fg_col,
                            iui_rgba_t card_bg, iui_rgba_t card_fg,
                            iui_rgba_t border_col);

/* ==================== Fuzzy Command Palette ==================== */

#define IUI_PALETTE_MAX_CMDS 128u

typedef struct {
    uint32_t cmd_id;
    char     category[24];
    char     label[64];
    char     shortcut[16];
    bool     active;
} iui_palette_cmd_t;

typedef struct {
    bool              open;
    iui_textfield_t   query;
    iui_palette_cmd_t cmds[IUI_PALETTE_MAX_CMDS];
    uint32_t          cmd_count;

    uint32_t          filtered[IUI_PALETTE_MAX_CMDS];
    int               scores[IUI_PALETTE_MAX_CMDS];
    uint32_t          filtered_count;
    int               selected;
    float             last_ptr_x;
    float             last_ptr_y;
} iui_palette_t;

int  iui_fuzzy_score(const char *query, const char *text);

void iui_palette_init(iui_palette_t *p);
void iui_palette_clear_cmds(iui_palette_t *p);
void iui_palette_add_cmd(iui_palette_t *p, uint32_t cmd_id, const char *category,
                         const char *label, const char *shortcut, bool active);
void iui_palette_refilter(iui_palette_t *p);

void iui_palette_open(iui_palette_t *p, iui_focus_t *f);
void iui_palette_close(iui_palette_t *p, iui_focus_t *f);

bool iui_palette_handle_key(iui_palette_t *p, iui_focus_t *f, const iui_key_event_t *ev,
                            const iui_clipboard_ops_t *clip, double now_ms,
                            uint32_t *out_exec_cmd);

/* Universal Ignite UI overlay triggers (consistent across every app):
 *   Command Palette : Ctrl+K (always) or ':' (outside text fields)
 *   Vimium Hints    : 'f' (outside text fields), Ctrl+J, or Alt+F */
static inline bool iui_is_palette_trigger(const iui_key_event_t *ev, bool in_textfield) {
    if (!ev || !ev->pressed) return false;
    bool ctrl  = (ev->mods & IUI_MOD_CTRL) != 0u;
    bool alt   = (ev->mods & IUI_MOD_ALT) != 0u;
    bool shift = (ev->mods & IUI_MOD_SHIFT) != 0u;
    bool super = (ev->mods & IUI_MOD_SUPER) != 0u;
    if (ctrl && !alt && !super && ev->key == IUI_KEY_K) return true;
    if (!in_textfield && !ctrl && !alt && !super &&
        ((ev->text_len == 1 && ev->text[0] == ':') || (shift && ev->key == IUI_KEY_SEMICOLON))) {
        return true;
    }
    return false;
}

static inline bool iui_is_hints_trigger(const iui_key_event_t *ev, bool in_textfield) {
    if (!ev || !ev->pressed || ev->is_repeat) return false;
    bool ctrl  = (ev->mods & IUI_MOD_CTRL) != 0u;
    bool alt   = (ev->mods & IUI_MOD_ALT) != 0u;
    bool shift = (ev->mods & IUI_MOD_SHIFT) != 0u;
    bool super = (ev->mods & IUI_MOD_SUPER) != 0u;
    if (ctrl && !alt && !super && ev->key == IUI_KEY_J) return true;
    if (alt && !ctrl && !super && ev->key == IUI_KEY_F) return true;
    if (!in_textfield && !ctrl && !shift && !alt && !super && ev->key == IUI_KEY_F) return true;
    return false;
}

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_NAV_H */
