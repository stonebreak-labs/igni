#ifndef IGNITE_UI_AUDIT_H
#define IGNITE_UI_AUDIT_H

#include "iui_clay.h"
#include "iui_nav.h"
#include "iui_theme.h"
#include "iui_tokens.h"

#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Agent-Native Runtime Layout, Contrast & Accessibility Auditor + Standard CLI Helper
 *
 * Inspects real Clay_RenderCommandArray frames + iui_focus_t trees to catch:
 *   - OVERFLOW_X        : unclipped content bleeding past viewport horizontal bounds
 *   - TEXT_OVERFLOW     : unclipped text wider than its enclosing pill/button/card box
 *   - TEXT_COLLISION    : sibling text elements overlapping on the same row
 *   - CONTRAST_LOW      : WCAG 2.2 AA linearized contrast failures (< 4.5:1 text / < 3.0:1 large/icon)
 *   - HIT_TARGET_SMALL  : WCAG 2.5.8 interactive controls smaller than 24x24 px
 *   - A11Y_LABEL_EMPTY  : interactive controls missing accessible names
 *   - ARTWORK_DIMMED    : UI artwork quads accidentally tinted below 90% opacity
 *   - SCISSOR_UNBALANCED: unmatched Clay clip start/end pairs
 */

#define IUI_AUDIT_MAX_ISSUES 128u

typedef enum {
    IUI_AUDIT_OVERFLOW_X = 1,
    IUI_AUDIT_TEXT_OVERFLOW,
    IUI_AUDIT_TEXT_COLLISION,
    IUI_AUDIT_CONTRAST_LOW,
    IUI_AUDIT_HIT_TARGET_SMALL,
    IUI_AUDIT_A11Y_LABEL_EMPTY,
    IUI_AUDIT_ARTWORK_DIMMED,
    IUI_AUDIT_SCISSOR_UNBALANCED,
    IUI_AUDIT_DUPLICATE_ID,
    IUI_AUDIT_SCOPE_UNBALANCED,
} iui_audit_rule_t;

typedef struct {
    iui_audit_rule_t rule;
    uint32_t         elem_id;
    float            x, y, w, h;
    char             subject[96];
    char             detail[160];
    char             fix_hint[160];
} iui_audit_issue_t;

typedef struct {
    iui_audit_issue_t issues[IUI_AUDIT_MAX_ISSUES];
    uint32_t          issue_count;
    uint32_t          overflow_count;
    uint32_t          text_count;
    uint32_t          contrast_count;
    uint32_t          a11y_count;
    uint32_t          artwork_count;
    uint32_t          checked_texts;
    uint32_t          checked_targets;
    uint32_t          checked_artworks;
    float             min_text_contrast;
} iui_audit_report_t;

/* Standard agent-native CLI options shared across all libigniteui binaries */
typedef struct {
    uint32_t    width;
    uint32_t    height;
    uint16_t    font_size;
    int         theme_mode;   /* 0 = system/default, 1 = force dark, 2 = force light */
    bool        audit_layout;
    bool        audit_json;
    bool        dump_tree;
    const char *render_png;
} iui_cli_opts_t;

void iui_cli_parse(iui_cli_opts_t *opts, int argc, char **argv);
void iui_cli_apply_theme(iui_theme_t *th, const iui_cli_opts_t *opts);

const char *iui_audit_rule_name(iui_audit_rule_t rule);

void iui_audit_frame(Clay_RenderCommandArray cmds,
                     const iui_focus_t *focus_or_null,
                     const iui_draw_pool_t *draw_pool_or_null,
                     const iui_text_measurer_t *measurer,
                     const iui_theme_t *th,
                     float win_w, float win_h, float scale,
                     iui_audit_report_t *out);

void iui_audit_check_ui_state(const iui_ui_state_t *ui, iui_audit_report_t *out);

void iui_audit_print_text(const iui_audit_report_t *rep, FILE *fp);
void iui_audit_print_json(const iui_audit_report_t *rep,
                          float win_w, float win_h, uint16_t font_px,
                          bool is_dark, FILE *fp);

/* Dump Playwright-style Accessibility & Focus Tree in Tab reading order */
void iui_audit_dump_tree_json(const iui_focus_t *focus,
                              float win_w, float win_h, FILE *fp);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_AUDIT_H */
