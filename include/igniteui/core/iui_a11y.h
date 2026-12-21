#ifndef IGNITE_UI_A11Y_H
#define IGNITE_UI_A11Y_H

#include "iui_types.h"
#include "iui_scene.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    IUI_A11Y_ROLE_NONE = 0,
    IUI_A11Y_ROLE_WINDOW,
    IUI_A11Y_ROLE_GROUP,
    IUI_A11Y_ROLE_REGION,
    IUI_A11Y_ROLE_HEADING,
    IUI_A11Y_ROLE_TEXT,
    IUI_A11Y_ROLE_BUTTON,
    IUI_A11Y_ROLE_CHECKBOX,
    IUI_A11Y_ROLE_SWITCH,
    IUI_A11Y_ROLE_RADIO,
    IUI_A11Y_ROLE_SLIDER,
    IUI_A11Y_ROLE_TEXTBOX,
    IUI_A11Y_ROLE_TABLIST,
    IUI_A11Y_ROLE_TAB,
    IUI_A11Y_ROLE_TABPANEL,
    IUI_A11Y_ROLE_LIST,
    IUI_A11Y_ROLE_LISTITEM,
    IUI_A11Y_ROLE_MENU,
    IUI_A11Y_ROLE_MENUITEM,
    IUI_A11Y_ROLE_DIALOG,
    IUI_A11Y_ROLE_ALERT,
    IUI_A11Y_ROLE_PROGRESSBAR,
    IUI_A11Y_ROLE_IMAGE,
    IUI_A11Y_ROLE_LINK,
    IUI_A11Y_ROLE_TOOLBAR,
    IUI_A11Y_ROLE_TABLE,
    IUI_A11Y_ROLE_ROW,
    IUI_A11Y_ROLE_CELL,
    IUI_A11Y_ROLE_TREE,
    IUI_A11Y_ROLE_TREEITEM,
    IUI_A11Y_ROLE_COMBOBOX,
    IUI_A11Y_ROLE_TOOLTIP,
    IUI_A11Y_ROLE_SEPARATOR
} iui_a11y_role_t;

/* Semantic state flags */
#define IUI_A11Y_STATE_NONE        0u
#define IUI_A11Y_STATE_FOCUSABLE   (1u << 0)
#define IUI_A11Y_STATE_FOCUSED     (1u << 1)
#define IUI_A11Y_STATE_DISABLED    (1u << 2)
#define IUI_A11Y_STATE_CHECKED     (1u << 3)
#define IUI_A11Y_STATE_EXPANDED    (1u << 4)
#define IUI_A11Y_STATE_SELECTED    (1u << 5)
#define IUI_A11Y_STATE_MODAL       (1u << 6)
#define IUI_A11Y_STATE_HIDDEN      (1u << 7)
#define IUI_A11Y_STATE_PRESSED     (1u << 8)
#define IUI_A11Y_STATE_ROVING_SKIP (1u << 9)

typedef struct {
    iui_a11y_role_t role;
    uint32_t        states;
    const char     *label;
    const char     *description;
    const char     *value_str;
    float           value_num;
    float           value_min;
    float           value_max;
    uint8_t         heading_level;
} iui_a11y_info_t;

/* Incremental OS accessibility tree change log (AT-SPI2 / ARIA ready) */
typedef enum {
    IUI_A11Y_CHG_CREATED = 0,
    IUI_A11Y_CHG_UPDATED,
    IUI_A11Y_CHG_REMOVED,
    IUI_A11Y_CHG_FOCUS,
    IUI_A11Y_CHG_VALUE,
    IUI_A11Y_CHG_BOUNDS
} iui_a11y_change_kind_t;

typedef struct {
    iui_a11y_change_kind_t kind;
    iui_node_t             node;
    iui_node_t             parent;
    iui_a11y_role_t        role;
    uint32_t               states;
} iui_a11y_change_t;

/* Node semantic metadata mutators & queries */
void            iui_a11y_set_role(iui_ctx_t *ctx, iui_node_t node, iui_a11y_role_t role);
void            iui_a11y_set_label(iui_ctx_t *ctx, iui_node_t node, const char *label);
void            iui_a11y_set_description(iui_ctx_t *ctx, iui_node_t node, const char *desc);
void            iui_a11y_set_value_str(iui_ctx_t *ctx, iui_node_t node, const char *val);
void            iui_a11y_set_value_range(iui_ctx_t *ctx, iui_node_t node, float val, float mn, float mx);
void            iui_a11y_set_states(iui_ctx_t *ctx, iui_node_t node, uint32_t state_mask, bool on);
void            iui_a11y_set_heading_level(iui_ctx_t *ctx, iui_node_t node, uint8_t level);
bool            iui_a11y_get_info(const iui_ctx_t *ctx, iui_node_t node, iui_a11y_info_t *out);
const char     *iui_a11y_role_name(iui_a11y_role_t role);

/* Drain incremental change log into caller buffer (or inspect count) */
uint32_t        iui_a11y_pending_changes(const iui_ctx_t *ctx);
uint32_t        iui_a11y_drain_changes(iui_ctx_t *ctx, iui_a11y_change_t *out, uint32_t max_count);

/* ==================== Runtime WCAG 2.2 AA+ & Layout Auditor ==================== */

typedef enum {
    IUI_AUDIT_OVERFLOW_X = 0,
    IUI_AUDIT_CONTRAST_LOW,
    IUI_AUDIT_HIT_TARGET_SMALL,
    IUI_AUDIT_A11Y_LABEL_EMPTY,
    IUI_AUDIT_ARTWORK_DIMMED,
    IUI_AUDIT_FOCUS_OUT_OF_VIEW,
    IUI_AUDIT_CHILD_OVERFLOW_X,
    IUI_AUDIT_CHILD_OVERFLOW_Y,
    IUI_AUDIT_TEXT_OVERFLOW,
    IUI_AUDIT_SIBLING_OVERLAP,
    IUI_AUDIT_NON_TEXT_CONTRAST,
    IUI_AUDIT_FOCUS_RING_CONTRAST,
    IUI_AUDIT_FOCUS_OBSCURED,
    IUI_AUDIT_HEADING_ORDER,
    IUI_AUDIT_DUPLICATE_LABEL
} iui_audit_code_t;

typedef struct {
    iui_audit_code_t code;
    iui_node_t       node;
    float            measured;
    float            required;
    char             detail[128];
} iui_audit_issue_t;

typedef struct {
    iui_audit_issue_t *issues;
    uint32_t           count;
    uint32_t           cap;
    uint32_t           nodes_checked;
    iui_alloc_t        alloc;
} iui_audit_report_t;

void iui_audit_report_init(iui_audit_report_t *rep, iui_alloc_t alloc);
void iui_audit_report_free(iui_audit_report_t *rep);
bool iui_audit_window(const iui_ctx_t *ctx, iui_win_t win, iui_audit_report_t *rep);
bool iui_a11y_check_focus_obscured(const iui_ctx_t *ctx, iui_win_t win,
                                   iui_node_t node, iui_node_t *out_obscuring_node);
const char *iui_audit_code_name(iui_audit_code_t code);

/* Pure-C11 JSON serializers (--audit-json, --dump-tree, locators & scroll-info) */
bool       iui_audit_write_json(const iui_audit_report_t *rep, iui_str_buf_t *out);
bool       iui_a11y_dump_json(const iui_ctx_t *ctx, iui_win_t win, iui_str_buf_t *out);
bool       iui_a11y_dump_locators_json(const iui_ctx_t *ctx, iui_win_t win,
                                       const char *role_filter, uint64_t layout_passes,
                                       iui_str_buf_t *out);
bool       iui_a11y_dump_scroll_info_json(const iui_ctx_t *ctx, iui_win_t win, iui_str_buf_t *out);
iui_node_t iui_a11y_find_by_label(const iui_ctx_t *ctx, iui_win_t win, const char *label_substr);
iui_node_t iui_a11y_find_by_label_exact(const iui_ctx_t *ctx, iui_win_t win, const char *exact_label);
iui_node_t iui_a11y_find_focusable_by_label(const iui_ctx_t *ctx, iui_win_t win, const char *label, bool exact);
bool       iui_a11y_effective_label(const iui_ctx_t *ctx, iui_node_t node, iui_str_buf_t *out);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_A11Y_H */
