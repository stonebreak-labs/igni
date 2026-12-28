#ifndef IGNI_A11Y_H
#define IGNI_A11Y_H

#include "ig_types.h"
#include "ig_scene.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    IG_A11Y_ROLE_NONE = 0,
    IG_A11Y_ROLE_WINDOW,
    IG_A11Y_ROLE_GROUP,
    IG_A11Y_ROLE_REGION,
    IG_A11Y_ROLE_HEADING,
    IG_A11Y_ROLE_TEXT,
    IG_A11Y_ROLE_BUTTON,
    IG_A11Y_ROLE_CHECKBOX,
    IG_A11Y_ROLE_SWITCH,
    IG_A11Y_ROLE_RADIO,
    IG_A11Y_ROLE_SLIDER,
    IG_A11Y_ROLE_TEXTBOX,
    IG_A11Y_ROLE_TABLIST,
    IG_A11Y_ROLE_TAB,
    IG_A11Y_ROLE_TABPANEL,
    IG_A11Y_ROLE_LIST,
    IG_A11Y_ROLE_LISTITEM,
    IG_A11Y_ROLE_MENU,
    IG_A11Y_ROLE_MENUITEM,
    IG_A11Y_ROLE_DIALOG,
    IG_A11Y_ROLE_ALERT,
    IG_A11Y_ROLE_PROGRESSBAR,
    IG_A11Y_ROLE_IMAGE,
    IG_A11Y_ROLE_LINK,
    IG_A11Y_ROLE_TOOLBAR,
    IG_A11Y_ROLE_TABLE,
    IG_A11Y_ROLE_ROW,
    IG_A11Y_ROLE_CELL,
    IG_A11Y_ROLE_TREE,
    IG_A11Y_ROLE_TREEITEM,
    IG_A11Y_ROLE_COMBOBOX,
    IG_A11Y_ROLE_TOOLTIP,
    IG_A11Y_ROLE_SEPARATOR,
    IG_A11Y_ROLE_MAIN,
    IG_A11Y_ROLE_NAVIGATION,
    IG_A11Y_ROLE_BANNER,
    IG_A11Y_ROLE_CONTENTINFO,
    IG_A11Y_ROLE_SEARCH,
    IG_A11Y_ROLE_STATUS
};
typedef uint8_t ig_a11y_role_t;

/* Semantic state flags */
#define IG_A11Y_STATE_NONE        0u
#define IG_A11Y_STATE_FOCUSABLE   (1u << 0)
#define IG_A11Y_STATE_FOCUSED     (1u << 1)
#define IG_A11Y_STATE_DISABLED    (1u << 2)
#define IG_A11Y_STATE_CHECKED     (1u << 3)
#define IG_A11Y_STATE_EXPANDED    (1u << 4)
#define IG_A11Y_STATE_SELECTED    (1u << 5)
#define IG_A11Y_STATE_MODAL       (1u << 6)
#define IG_A11Y_STATE_HIDDEN      (1u << 7)
#define IG_A11Y_STATE_PRESSED     (1u << 8)
#define IG_A11Y_STATE_ROVING_SKIP (1u << 9)
#define IG_A11Y_STATE_INVALID     (1u << 10)
#define IG_A11Y_STATE_REQUIRED    (1u << 11)
#define IG_A11Y_STATE_BUSY        (1u << 12)

typedef struct {
    ig_a11y_role_t role;
    uint32_t        states;
    const char     *label;
    const char     *description;
    const char     *value_str;
    const char     *href;
    float           value_num;
    float           value_min;
    float           value_max;
    uint8_t         heading_level;
} ig_a11y_info_t;

enum {
    IG_A11Y_ACTION_ACTIVATE = 0,
    IG_A11Y_ACTION_FOCUS,
    IG_A11Y_ACTION_SCROLL_INTO_VIEW
};
typedef uint8_t ig_a11y_action_t;

/* Incremental OS accessibility tree change log (AT-SPI2 / ARIA ready) */
enum {
    IG_A11Y_CHG_CREATED = 0,
    IG_A11Y_CHG_UPDATED,
    IG_A11Y_CHG_REMOVED,
    IG_A11Y_CHG_FOCUS,
    IG_A11Y_CHG_VALUE,
    IG_A11Y_CHG_BOUNDS
};
typedef uint8_t ig_a11y_change_kind_t;

typedef struct {
    ig_a11y_change_kind_t kind;
    ig_node_t             node;
    ig_node_t             parent;
    ig_a11y_role_t        role;
    uint32_t               states;
} ig_a11y_change_t;

/* Node semantic metadata mutators & queries */
void            ig_a11y_set_role(ig_ctx_t *ctx, ig_node_t node, ig_a11y_role_t role);
void            ig_a11y_set_label(ig_ctx_t *ctx, ig_node_t node, const char *label);
void            ig_a11y_set_description(ig_ctx_t *ctx, ig_node_t node, const char *desc);
void            ig_a11y_set_value_str(ig_ctx_t *ctx, ig_node_t node, const char *val);
void            ig_a11y_set_value_range(ig_ctx_t *ctx, ig_node_t node, float val, float mn, float mx);
void            ig_a11y_set_states(ig_ctx_t *ctx, ig_node_t node, uint32_t state_mask, bool on);
void            ig_a11y_set_heading_level(ig_ctx_t *ctx, ig_node_t node, uint8_t level);
void            ig_a11y_set_href(ig_ctx_t *ctx, ig_node_t node, const char *href);
const char     *ig_a11y_get_href(const ig_ctx_t *ctx, ig_node_t node);
bool            ig_a11y_perform_action(ig_ctx_t *ctx, ig_node_t node, ig_a11y_action_t action);
ig_node_t       ig_a11y_find_landmark(const ig_ctx_t *ctx, ig_win_t win, ig_a11y_role_t landmark_role);
bool            ig_a11y_get_info(const ig_ctx_t *ctx, ig_node_t node, ig_a11y_info_t *out);
const char     *ig_a11y_role_name(ig_a11y_role_t role);

/* Drain incremental change log into caller buffer (or inspect count) */
uint32_t        ig_a11y_pending_changes(const ig_ctx_t *ctx);
uint32_t        ig_a11y_drain_changes(ig_ctx_t *ctx, ig_a11y_change_t *out, uint32_t max_count);

/* ==================== Runtime WCAG 2.2 AA+ & Layout Auditor ==================== */

typedef enum {
    IG_AUDIT_OVERFLOW_X = 0,
    IG_AUDIT_CONTRAST_LOW,
    IG_AUDIT_HIT_TARGET_SMALL,
    IG_AUDIT_A11Y_LABEL_EMPTY,
    IG_AUDIT_ARTWORK_DIMMED,
    IG_AUDIT_FOCUS_OUT_OF_VIEW,
    IG_AUDIT_CHILD_OVERFLOW_X,
    IG_AUDIT_CHILD_OVERFLOW_Y,
    IG_AUDIT_TEXT_OVERFLOW,
    IG_AUDIT_SIBLING_OVERLAP,
    IG_AUDIT_NON_TEXT_CONTRAST,
    IG_AUDIT_FOCUS_RING_CONTRAST,
    IG_AUDIT_FOCUS_OBSCURED,
    IG_AUDIT_HEADING_ORDER,
    IG_AUDIT_DUPLICATE_LABEL,
    IG_AUDIT_SURFACE_UNSEPARATED,
    IG_AUDIT_CARD_CRAFT,
    IG_AUDIT_THEME_LADDER,
    IG_AUDIT_FORM_LABEL_UNBOUND,
    IG_AUDIT_IMAGE_ALT_MISSING,
    IG_AUDIT_OVERLAY_UNBOUNDED,
    IG_AUDIT_TICK_REMOUNT,
    IG_AUDIT_CLICK_CANCELLED,
    IG_AUDIT_TICK_LAYOUT_THRASH,
    IG_AUDIT_SHADER_BACKDROP_CONTRAST,
    IG_AUDIT_BLANK_VECTOR_CANVAS,
    IG_AUDIT_ZERO_SIZE_CONTENT,
    IG_AUDIT_FIT_POPOUT_SCROLL,
    IG_AUDIT_IMAGE_BLUR_NO_MIPMAP
} ig_audit_code_t;

typedef struct {
    ig_audit_code_t code;
    ig_node_t       node;
    float            measured;
    float            required;
    char             detail[128];
} ig_audit_issue_t;

typedef struct {
    ig_audit_issue_t *issues;
    uint32_t           count;
    uint32_t           cap;
    uint32_t           nodes_checked;
    ig_alloc_t        alloc;
} ig_audit_report_t;

void ig_audit_report_init(ig_audit_report_t *rep, ig_alloc_t alloc);
void ig_audit_report_free(ig_audit_report_t *rep);
bool ig_audit_window(const ig_ctx_t *ctx, ig_win_t win, ig_audit_report_t *rep);
bool ig_audit_stress_text_window(ig_ctx_t *ctx, ig_win_t win, ig_audit_report_t *rep);
bool ig_a11y_check_focus_obscured(const ig_ctx_t *ctx, ig_win_t win,
                                   ig_node_t node, ig_node_t *out_obscuring_node);
const char *ig_audit_code_name(ig_audit_code_t code);

/* Pure-C11 JSON serializers (--audit-json, --dump-tree, locators & scroll-info) */
bool       ig_audit_write_json(const ig_audit_report_t *rep, ig_str_buf_t *out);
bool       ig_a11y_dump_json(const ig_ctx_t *ctx, ig_win_t win, ig_str_buf_t *out);
bool       ig_a11y_dump_locators_json(const ig_ctx_t *ctx, ig_win_t win,
                                       const char *role_filter, uint64_t layout_passes,
                                       ig_str_buf_t *out);
bool       ig_a11y_dump_scroll_info_json(const ig_ctx_t *ctx, ig_win_t win, ig_str_buf_t *out);
bool       ig_a11y_dump_diagnose_json(const ig_ctx_t *ctx, ig_win_t win,
                                       const char *route, uint64_t layout_passes,
                                       ig_str_buf_t *out);
ig_node_t ig_a11y_find_by_label(const ig_ctx_t *ctx, ig_win_t win, const char *label_substr);
ig_node_t ig_a11y_find_by_label_exact(const ig_ctx_t *ctx, ig_win_t win, const char *exact_label);
ig_node_t ig_a11y_find_focusable_by_label(const ig_ctx_t *ctx, ig_win_t win, const char *label, bool exact);
bool       ig_a11y_effective_label(const ig_ctx_t *ctx, ig_node_t node, ig_str_buf_t *out);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_A11Y_H */
