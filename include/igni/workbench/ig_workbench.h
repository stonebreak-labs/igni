#ifndef IGNI_WORKBENCH_UI_H
#define IGNI_WORKBENCH_UI_H

#include <igni/igni.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Igni Shared Pure-ISO-C11 Workbench UI Module
 *
 * Powers BOTH the native CLI (`bin/igni workbench`) AND the flagship website's
 * embedded `#/studio` Agentic Studio (including freestanding wasm32) from one
 * single pure-C11 codebase with zero OS/POSIX/GPU headers and zero visual drift.
 */

typedef struct ig_wb ig_wb_t;

typedef enum {
    IG_WB_BP_FULL = 0,
    IG_WB_BP_XS   = 1,
    IG_WB_BP_SM   = 2,
    IG_WB_BP_MD   = 3,
    IG_WB_BP_LG   = 4
} ig_wb_bp_t;

typedef enum {
    IG_WB_TAB_NONE      = -1,
    IG_WB_TAB_REVIEW    = 0,
    IG_WB_TAB_COMMENTS  = 1,
    IG_WB_TAB_SHADERS   = 2,
    IG_WB_TAB_INSPECTOR = 3
} ig_wb_sidebar_tab_t;

typedef struct {
    /* Optional monotonic timestamp in milliseconds (CLI: clock_gettime, WASM/embedded: optional) */
    double (*now_ms)(void *ud);

    /* Optional route bridge (CLI reads backend route / calls guest mod->on_route;
       when NULL, Workbench reads ig_ctx_history_current() and tracks stage route internally) */
    const char *(*get_route)(void *ud);
    void        (*on_navigate_route)(const char *route, void *ud);

    /* Optional reload trigger (CLI rebuilds & dlopen-reloads .so; Studio triggers cc.wasm compile) */
    bool (*on_reload_request)(void *ud);

    /* Optional JSON persistence for inline review comments (.igni-comments.json) */
    bool (*on_save_comments_json)(const char *json, size_t len, void *ud);
    bool (*on_load_comments_json)(ig_str_buf_t *out, void *ud);

    /* Optional JSON persistence for A/B review picks (.igni-ab.json) */
    bool (*on_save_ab_json)(const char *json, size_t len, void *ud);
    bool (*on_load_ab_json)(ig_str_buf_t *out, void *ud);

    /* Optional live event notifications (e.g. for #/studio Agent Chat context pills) */
    void (*on_comments_changed)(ig_wb_t *wb, uint32_t open_count, uint32_t total_count, void *ud);
    void (*on_ab_changed)(ig_wb_t *wb, uint32_t item_idx, int32_t selected_opt, int32_t picked_opt, void *ud);
    void (*on_stage_zoom_changed)(ig_wb_t *wb, float zoom, void *ud);

    /* Optional shader source loader (CLI reads .frag from disk) & live edit/isolate hooks */
    bool (*on_load_shader_source)(const ig_shader_info_t *info, ig_str_buf_t *out_src,
                                  char *out_path, size_t path_cap, void *ud);
    void (*on_shader_source_edit)(ig_wb_t *wb, const char *shader_name, const char *glsl_src,
                                  bool applied_live, void *ud);
    void (*on_shader_isolate)(ig_wb_t *wb, int32_t shader_idx, const char *shader_name_or_null, void *ud);
} ig_wb_host_ops_t;

typedef struct {
    bool              embedded;         /* true = mount inside any parent container (#/studio); false = standalone CLI */
    bool              shader_only_mode; /* true = standalone --shader mode (hides module Shaders pill) */
    bool              hide_theme_btn;   /* optional: hide toolbar Theme toggle when outer host owns theme switch */
    bool              hide_reload_btn;  /* optional: hide toolbar Reload button */
    const char       *badge_text;       /* toolbar badge label; defaults to "WORKBENCH" */
    const char       *initial_status;   /* initial status text; defaults to "Loading module..." or "Ready" */
    ig_wb_host_ops_t  ops;
    void             *ud;
} ig_wb_config_t;

typedef struct {
    uint32_t id;
    bool     resolved;
    char     route[128];
    char     target_kind[24];
    char     target_role[32];
    char     target_label[128];
    float    stage_x;
    float    stage_y;
    char     text[512];
    char     reply[512];
    char     ab_id[64];
    int32_t  ab_option_idx;
    char     ab_option_label[64];
    char     shader_name[64];
} ig_wb_comment_summary_t;

#define IG_WB_AUDIT_MAX_ISSUES 5u

typedef struct {
    uint32_t total_issues;
    uint32_t overflow_issues;
    uint32_t contrast_issues;
    uint32_t a11y_issues;
    uint32_t nodes_checked;
    char     first_issue[192];
    uint32_t issue_count;
    char     issues[IG_WB_AUDIT_MAX_ISSUES][160];
} ig_wb_audit_summary_t;

/* ==================== Lifecycle ==================== */

ig_wb_t  *ig_wb_create(const ig_wb_config_t *cfg);
bool      ig_wb_mount_into(ig_wb_t *wb, ig_ctx_t *ctx, ig_win_t win, ig_node_t parent);
ig_wb_t  *ig_wb_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t parent, const ig_wb_config_t *cfg);
void      ig_wb_destroy(ig_wb_t *wb);

ig_node_t ig_wb_stage_root(const ig_wb_t *wb);
ig_node_t ig_wb_stage_frame(const ig_wb_t *wb);

void      ig_wb_begin_guest_reload(ig_wb_t *wb, bool *out_was_shader_isolated,
                                   char *out_prev_shader_name, size_t name_cap);
void      ig_wb_notify_guest_reloaded(ig_wb_t *wb, uint32_t reload_gen, double reload_ms,
                                      const char *title_or_null, bool is_reload);
void      ig_wb_finish_shader_restore(ig_wb_t *wb, bool was_isolated, const char *prev_shader_name);
void      ig_wb_set_status(ig_wb_t *wb, const char *status_text, const char *err_text_or_null);
void      ig_wb_sync_from_host(ig_wb_t *wb);
void      ig_wb_notify_route(ig_wb_t *wb, const char *route_hash);
bool      ig_wb_tick(ig_wb_t *wb, float dt_sec);

/* ==================== View Controls ==================== */

void                ig_wb_set_breakpoint(ig_wb_t *wb, ig_wb_bp_t bp);
ig_wb_bp_t          ig_wb_get_breakpoint(const ig_wb_t *wb);
void                ig_wb_set_zoom(ig_wb_t *wb, float zoom);
float               ig_wb_get_zoom(const ig_wb_t *wb);
void                ig_wb_set_dark(ig_wb_t *wb, bool is_dark);
bool                ig_wb_get_dark(const ig_wb_t *wb);
void                ig_wb_set_sidebar_tab(ig_wb_t *wb, ig_wb_sidebar_tab_t tab);
ig_wb_sidebar_tab_t ig_wb_get_sidebar_tab(const ig_wb_t *wb);
void                ig_wb_set_inspector_open(ig_wb_t *wb, bool open);
bool                ig_wb_is_inspector_open(const ig_wb_t *wb);

/* ==================== Inline Review Comments / Pins ==================== */

void     ig_wb_set_comment_mode(ig_wb_t *wb, bool enabled);
bool     ig_wb_is_comment_mode(const ig_wb_t *wb);
uint32_t ig_wb_add_comment(ig_wb_t *wb, const char *target_label_or_null,
                           float stage_x, float stage_y, const char *text);
uint32_t ig_wb_add_comment_at_screen(ig_wb_t *wb, float screen_x, float screen_y, const char *text);
bool     ig_wb_resolve_comment(ig_wb_t *wb, uint32_t id, const char *reply_or_null);
bool     ig_wb_reopen_comment(ig_wb_t *wb, uint32_t id);
bool     ig_wb_reply_comment(ig_wb_t *wb, uint32_t id, const char *reply);
bool     ig_wb_delete_comment(ig_wb_t *wb, uint32_t id);
void     ig_wb_clear_comments(ig_wb_t *wb);
uint32_t ig_wb_comment_count(const ig_wb_t *wb);
uint32_t ig_wb_comment_open_count(const ig_wb_t *wb);
bool     ig_wb_get_comment_summary(const ig_wb_t *wb, uint32_t index, ig_wb_comment_summary_t *out);
bool     ig_wb_comments_to_json(ig_wb_t *wb, bool only_open, ig_str_buf_t *out);
bool     ig_wb_comments_load_json(ig_wb_t *wb, const char *json);

/* ==================== Native A/B Review Engine ==================== */

bool ig_wb_ab_select(ig_wb_t *wb, const char *id_or_idx, int32_t opt_idx_or_neg1);
bool ig_wb_ab_pick(ig_wb_t *wb, const char *id_or_idx, int32_t opt_idx_or_neg1);
void ig_wb_ab_clear_picks(ig_wb_t *wb);
void ig_wb_ab_set_diff_visible(ig_wb_t *wb, bool visible);
void ig_wb_ab_sync(ig_wb_t *wb, bool compute_diff, bool scroll_to_active, bool rebuild_drawer);
bool ig_wb_ab_to_json(ig_wb_t *wb, bool only_pending, ig_str_buf_t *out);
bool ig_wb_ab_load_json(ig_wb_t *wb, const char *json);

/* ==================== Module Shaders Studio ==================== */

bool ig_wb_shader_isolate(ig_wb_t *wb, const char *id_name_or_off);
bool ig_wb_shader_set_param(ig_wb_t *wb, const char *id_or_name, uint32_t param_idx, float value);
bool ig_wb_shader_set_drs(ig_wb_t *wb, bool set_mode, bool drs_enabled, float manual_scale);
bool ig_wb_shaders_to_json(const ig_wb_t *wb, ig_str_buf_t *out);

/* ==================== Stage-Scoped Audit & Shared Ctl Dispatch ==================== */

bool ig_wb_run_stage_audit(ig_wb_t *wb, ig_wb_audit_summary_t *out);
bool ig_wb_handle_ctl_cmd(ig_wb_t *wb, const char *line, ig_str_buf_t *resp);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_WORKBENCH_UI_H */
