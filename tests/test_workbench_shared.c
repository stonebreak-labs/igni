#include <igni/igni.h>
#include <igni/workbench/ig_workbench.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, msg); } \
} while (0)

typedef struct {
    uint32_t comments_cb_calls;
    uint32_t last_open_comments;
    uint32_t last_total_comments;

    uint32_t ab_cb_calls;
    uint32_t last_ab_item;
    int32_t  last_ab_selected;
    int32_t  last_ab_picked;

    uint32_t zoom_cb_calls;
    float    last_zoom;

    uint32_t reload_cb_calls;

    char     saved_comments_json[8192];
    char     saved_ab_json[4096];
    char     route[128];
} test_host_t;

static double test_now_ms(void *ud) {
    (void)ud;
    return 1234.5;
}

static const char *test_get_route(void *ud) {
    test_host_t *h = (test_host_t *)ud;
    return h->route[0] ? h->route : "#/";
}

static void test_nav_route(const char *route, void *ud) {
    test_host_t *h = (test_host_t *)ud;
    snprintf(h->route, sizeof(h->route), "%s", route ? route : "#/");
}

static bool test_reload_req(void *ud) {
    test_host_t *h = (test_host_t *)ud;
    h->reload_cb_calls++;
    return true;
}

static bool test_save_comments(const char *json, size_t len, void *ud) {
    test_host_t *h = (test_host_t *)ud;
    if (len >= sizeof(h->saved_comments_json)) len = sizeof(h->saved_comments_json) - 1u;
    memcpy(h->saved_comments_json, json, len);
    h->saved_comments_json[len] = '\0';
    return true;
}

static bool test_load_comments(ig_str_buf_t *out, void *ud) {
    test_host_t *h = (test_host_t *)ud;
    if (!h->saved_comments_json[0]) return false;
    ig_str_buf_set_cstr(out, h->saved_comments_json);
    return true;
}

static bool test_save_ab(const char *json, size_t len, void *ud) {
    test_host_t *h = (test_host_t *)ud;
    if (len >= sizeof(h->saved_ab_json)) len = sizeof(h->saved_ab_json) - 1u;
    memcpy(h->saved_ab_json, json, len);
    h->saved_ab_json[len] = '\0';
    return true;
}

static bool test_load_ab(ig_str_buf_t *out, void *ud) {
    test_host_t *h = (test_host_t *)ud;
    if (!h->saved_ab_json[0]) return false;
    ig_str_buf_set_cstr(out, h->saved_ab_json);
    return true;
}

static void test_on_comments_changed(ig_wb_t *wb, uint32_t open_n, uint32_t total_n, void *ud) {
    (void)wb;
    test_host_t *h = (test_host_t *)ud;
    h->comments_cb_calls++;
    h->last_open_comments  = open_n;
    h->last_total_comments = total_n;
}

static void test_on_ab_changed(ig_wb_t *wb, uint32_t item_idx, int32_t sel, int32_t picked, void *ud) {
    (void)wb;
    test_host_t *h = (test_host_t *)ud;
    h->ab_cb_calls++;
    h->last_ab_item     = item_idx;
    h->last_ab_selected = sel;
    h->last_ab_picked   = picked;
}

static void test_on_zoom_changed(ig_wb_t *wb, float zoom, void *ud) {
    (void)wb;
    test_host_t *h = (test_host_t *)ud;
    h->zoom_cb_calls++;
    h->last_zoom = zoom;
}

typedef struct {
    ig_sig_i32_t hero_ab;
    ig_sig_str_t headline;
} guest_ab_t;

static void guest_ab_effect(ig_ctx_t *ctx, void *ud) {
    guest_ab_t *g = (guest_ab_t *)ud;
    int32_t v = ig_get(ctx, g->hero_ab);
    ig_set(ctx, g->headline, v == 1 ? "Hardware-First Pure C11 UI Studio" : "Original Baseline Headline");
}

static void settle(ig_ctx_t *ctx, ig_win_t win) {
    for (int i = 0; i < 2; i++) {
        ig_frame_begin(ctx);
        ig_layout_solve(ctx, win);
        ig_frame_end(ctx);
    }
    ig_async_drain(ctx);
    ig_frame_begin(ctx);
    ig_layout_solve(ctx, win);
    ig_frame_end(ctx);
}

static void mount_guest_into_stage(ig_ctx_t *ctx, ig_node_t stage, bool inject_stage_defect) {
    guest_ab_t *g = (guest_ab_t *)ig_scope_calloc(ctx, 1u, sizeof(guest_ab_t));
    static const char *const k_opts[2]  = { "Original", "Variant B" };
    static const char *const k_notes[2] = { "Current copy", "Sharper studio headline" };
    g->hero_ab = ig_ab_register(ctx, &(ig_ab_spec_t){
        .id           = "hero_copy",
        .title        = "Hero Headline Copy",
        .description  = "Compare baseline vs refined Studio headline.",
        .route        = "#/",
        .scroll_to    = "Launch Action",
        .options      = k_opts,
        .option_notes = k_notes,
        .option_count = 2u,
        .default_idx  = 0,
    });
    g->headline = ig_tsig_str(ctx, "Original Baseline Headline");
    (void)ig_effect_create(ctx, guest_ab_effect, g);

    IG_MOUNT(ctx, stage) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.75f), .pad = ig_pad_rem(1.0f),
                        .w = ig_pct(100.0f), .h = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            ig_node_t h = IG_TEXT_BIND(g->headline.sig, &(ig_text_t){
                .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
            });
            ig_ab_mark_node(ctx, "hero_copy", h);

            IG_BUTTON(&(ig_btn_t){
                .label = "Launch Action",
                .a11y_label = "Launch Action",
                .variant = IG_BTN_SOLID,
            });

            if (inject_stage_defect) {
                /* Deliberate WCAG defect strictly inside stage (empty a11y label on icon button) */
                ig_node_t bad = ig_build_box(ctx, &(ig_box_t){
                    .layout = { .w = ig_rem(1.0f), .h = ig_rem(1.0f) },
                    .style  = { .bg_tok = IG_TOK_ACCENT },
                    .role   = IG_A11Y_ROLE_BUTTON,
                    .a11y_label = "",
                });
                ig_a11y_set_states(ctx, bad, IG_A11Y_STATE_FOCUSABLE, true);
            }
        }
    }
}

static void test_embedded_workbench_full_journey(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    CHECK(ctx != NULL, "create ig_ctx_t");
    ig_win_t win = ig_win_create(ctx, "Studio Host", 1280.0f, 760.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    test_host_t host;
    memset(&host, 0, sizeof(host));
    snprintf(host.route, sizeof(host.route), "#/");

    ig_node_t navbar = IG_NODE_NULL;
    ig_node_t wb_slot = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .layout = { .fill = true, .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            /* Outer host navbar (with an intentional tiny non-stage button to test stage-scoped audit) */
            navbar = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .pad = ig_pad_xy_rem(1.0f, 0.5f),
                            .w = ig_pct(100.0f), .h = ig_rem(3.5f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_CARD },
                .role   = IG_A11Y_ROLE_BANNER, .a11y_label = "Host Navbar",
            });
            IG_INTO(navbar) {
                IG_TEXT("Igni Site Host", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY });
                /* Intentional outer defect outside stage: must NOT show up in stage-scoped audit */
                ig_node_t outer_bad = ig_build_box(ctx, &(ig_box_t){
                    .layout = { .w = ig_rem(0.75f), .h = ig_rem(0.75f) },
                    .style  = { .bg_tok = IG_TOK_ACCENT },
                    .role   = IG_A11Y_ROLE_BUTTON,
                    .a11y_label = "",
                });
                ig_a11y_set_states(ctx, outer_bad, IG_A11Y_STATE_FOCUSABLE, true);
            }

            wb_slot = ig_build_box(ctx, &(ig_box_t){
                .layout = { .fill = true, .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_grow(1.0f) },
                .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            });
        }
    }

    /* Mount embedded shared Workbench inside an owned child scope (simulating #/studio route) */
    ig_scope_t studio_scope = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, studio_scope);

    ig_wb_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.embedded       = true;
    cfg.badge_text     = "STUDIO";
    cfg.initial_status = "Ready · 0 issues";
    cfg.ud             = &host;
    cfg.ops.now_ms                = test_now_ms;
    cfg.ops.get_route             = test_get_route;
    cfg.ops.on_navigate_route     = test_nav_route;
    cfg.ops.on_reload_request     = test_reload_req;
    cfg.ops.on_save_comments_json = test_save_comments;
    cfg.ops.on_load_comments_json = test_load_comments;
    cfg.ops.on_save_ab_json       = test_save_ab;
    cfg.ops.on_load_ab_json       = test_load_ab;
    cfg.ops.on_comments_changed   = test_on_comments_changed;
    cfg.ops.on_ab_changed         = test_on_ab_changed;
    cfg.ops.on_stage_zoom_changed = test_on_zoom_changed;

    ig_wb_t *wb = ig_wb_mount(ctx, win, wb_slot, &cfg);
    CHECK(wb != NULL, "ig_wb_mount(embedded=true) succeeds");
    CHECK(!ig_node_is_null(ig_wb_stage_root(wb)), "stage_root is valid");
    CHECK(ig_node_is_portal_root(ctx, ig_wb_stage_frame(wb)), "stage_frame is portal_root");

    /* Mount guest app inside stage_root */
    ig_scope_t guest_scope = ig_scope_create(ctx, studio_scope);
    ig_scope_push(ctx, guest_scope);
    mount_guest_into_stage(ctx, ig_wb_stage_root(wb), false);
    ig_scope_pop(ctx);

    ig_wb_notify_guest_reloaded(wb, 1u, 1.25, "Studio Guest", false);
    settle(ctx, win);

    /* 1. Verify embedded zoom does NOT distort outer navbar */
    ig_rect_t nav_before = ig_node_rect(ctx, navbar);
    float theme_zoom_before = ig_ctx_theme(ctx)->zoom;
    ig_wb_set_zoom(wb, 1.25f);
    settle(ctx, win);
    ig_rect_t nav_after = ig_node_rect(ctx, navbar);
    CHECK(fabsf(ig_wb_get_zoom(wb) - 1.25f) < 0.01f, "embedded stage zoom updated to 1.25x");
    CHECK(host.zoom_cb_calls >= 1u && fabsf(host.last_zoom - 1.25f) < 0.01f, "on_stage_zoom_changed fired");
    CHECK(fabsf(ig_ctx_theme(ctx)->zoom - theme_zoom_before) < 0.001f, "outer host theme zoom untouched in embedded mode");
    CHECK(fabsf(nav_after.h - nav_before.h) < 0.5f, "outer host navbar height unchanged at 1.25x stage zoom");
    ig_wb_set_zoom(wb, 1.0f);
    settle(ctx, win);

    /* 2. Verify Breakpoint & Dark/Light controls */
    ig_wb_set_breakpoint(wb, IG_WB_BP_XS);
    settle(ctx, win);
    CHECK(ig_wb_get_breakpoint(wb) == IG_WB_BP_XS, "breakpoint set to XS");
    ig_rect_t sr_xs = ig_node_rect(ctx, ig_wb_stage_frame(wb));
    ig_wb_set_breakpoint(wb, IG_WB_BP_FULL);
    settle(ctx, win);
    ig_rect_t sr_full = ig_node_rect(ctx, ig_wb_stage_frame(wb));
    CHECK(sr_xs.w < sr_full.w - 100.0f, "XS breakpoint narrows stage frame cleanly");

    ig_wb_set_dark(wb, false);
    settle(ctx, win);
    CHECK(!ig_wb_get_dark(wb), "switched to light theme");
    ig_wb_set_dark(wb, true);
    settle(ctx, win);
    CHECK(ig_wb_get_dark(wb), "switched back to dark theme");

    /* 3. Verify Programmatic Comments + Callbacks + JSON Roundtrip */
    uint32_t cid1 = ig_wb_add_comment(wb, "Launch Action", 0.0f, 0.0f, "Add more contrast on hover");
    CHECK(cid1 == 1u, "programmatic comment #1 added");
    CHECK(ig_wb_comment_count(wb) == 1u && ig_wb_comment_open_count(wb) == 1u, "open=1 total=1");
    CHECK(host.comments_cb_calls >= 1u && host.last_open_comments == 1u && host.last_total_comments == 1u,
          "on_comments_changed fired on add");
    CHECK(strstr(host.saved_comments_json, "Add more contrast on hover") != NULL,
          "on_save_comments_json received serialized comment");

    ig_wb_comment_summary_t sum;
    CHECK(ig_wb_get_comment_summary(wb, 0u, &sum), "get_comment_summary(0) succeeds");
    CHECK(sum.id == cid1 && strcmp(sum.target_label, "Launch Action") == 0 && !sum.resolved,
          "comment anchored to semantic Launch Action target");

    CHECK(ig_wb_reply_comment(wb, cid1, "Working on hover contrast now."), "reply_comment succeeds");
    CHECK(ig_wb_resolve_comment(wb, cid1, "Fixed hover contrast."), "resolve_comment succeeds");
    CHECK(ig_wb_comment_open_count(wb) == 0u && host.last_open_comments == 0u, "resolved comment drops open_count to 0");
    CHECK(ig_wb_reopen_comment(wb, cid1), "reopen_comment succeeds");
    CHECK(ig_wb_comment_open_count(wb) == 1u && host.last_open_comments == 1u, "reopened comment restores open_count to 1");

    ig_str_buf_t cjson;
    ig_str_buf_init(&cjson, ig_alloc_default());
    CHECK(ig_wb_comments_to_json(wb, true, &cjson) && strstr(ig_str_buf_cstr(&cjson), "Launch Action") != NULL,
          "ig_wb_comments_to_json emits anchored comment JSON");
    ig_str_buf_free(&cjson);

    /* 4. Verify A/B Review Engine + Callbacks + Scene-Graph Diff */
    CHECK(ig_wb_ab_select(wb, "hero_copy", 1), "ig_wb_ab_select switches to Variant B");
    CHECK(host.ab_cb_calls >= 1u && host.last_ab_selected == 1, "on_ab_changed fired on ab_select");

    ig_str_buf_t abjson;
    ig_str_buf_init(&abjson, ig_alloc_default());
    CHECK(ig_wb_ab_to_json(wb, false, &abjson), "ig_wb_ab_to_json succeeds");
    CHECK(strstr(ig_str_buf_cstr(&abjson), "hero_copy") != NULL &&
          strstr(ig_str_buf_cstr(&abjson), "Variant B") != NULL &&
          strstr(ig_str_buf_cstr(&abjson), "modified") != NULL,
          "A/B JSON reports Variant B & scene-graph modified diff");
    ig_str_buf_free(&abjson);

    CHECK(ig_wb_ab_pick(wb, "hero_copy", 1), "ig_wb_ab_pick records winner");
    CHECK(host.last_ab_picked == 1 && strstr(host.saved_ab_json, "\"picked_idx\":1") != NULL,
          "on_ab_changed + on_save_ab_json fired on pick");

    /* 5. Verify Stage-Scoped Audit excludes outer navbar defect & catches stage defect */
    ig_wb_audit_summary_t aud;
    CHECK(ig_wb_run_stage_audit(wb, &aud), "run_stage_audit on clean guest");
    CHECK(aud.nodes_checked >= 3u && aud.total_issues == 0u,
          "clean stage reports 0 issues despite intentional defect in outer host navbar");

    /* Reload guest with an intentional stage defect and re-audit */
    ig_scope_dispose(ctx, guest_scope);
    ig_node_clear_children(ctx, ig_wb_stage_root(wb));
    guest_scope = ig_scope_create(ctx, studio_scope);
    ig_scope_push(ctx, guest_scope);
    mount_guest_into_stage(ctx, ig_wb_stage_root(wb), true);
    ig_scope_pop(ctx);
    ig_wb_notify_guest_reloaded(wb, 2u, 0.85, "Studio Guest", true);
    settle(ctx, win);

    CHECK(ig_wb_run_stage_audit(wb, &aud), "run_stage_audit on defective guest");
    CHECK(aud.total_issues >= 1u && aud.a11y_issues >= 1u && aud.first_issue[0] != '\0',
          "stage-scoped audit catches deliberate a11y defect inside stage");

    /* 6. Verify Shared ctl command dispatcher */
    ig_str_buf_t resp;
    ig_str_buf_init(&resp, ig_alloc_default());
    CHECK(ig_wb_handle_ctl_cmd(wb, "comments --open", &resp) && strstr(ig_str_buf_cstr(&resp), "\"open_count\":1") != NULL,
          "ctl comments --open works");
    CHECK(ig_wb_handle_ctl_cmd(wb, "breakpoint md", &resp) && ig_wb_get_breakpoint(wb) == IG_WB_BP_MD,
          "ctl breakpoint md works");
    CHECK(ig_wb_handle_ctl_cmd(wb, "ab-clear", &resp) && strstr(ig_str_buf_cstr(&resp), "\"picked_count\":0") != NULL,
          "ctl ab-clear works");
    CHECK(ig_wb_handle_ctl_cmd(wb, "comment-clear", &resp) && ig_wb_comment_count(wb) == 0u,
          "ctl comment-clear works");
    CHECK(!ig_wb_handle_ctl_cmd(wb, "state", &resp), "ctl passes non-workbench 'state' through to backend");
    ig_str_buf_free(&resp);

    /* 7. Verify Inspector & Sidebar Tab switching */
    ig_wb_set_sidebar_tab(wb, IG_WB_TAB_COMMENTS);
    CHECK(ig_wb_get_sidebar_tab(wb) == IG_WB_TAB_COMMENTS, "sidebar tab switched to COMMENTS");
    ig_wb_set_sidebar_tab(wb, IG_WB_TAB_INSPECTOR);
    CHECK(ig_wb_is_inspector_open(wb) && ig_wb_get_sidebar_tab(wb) == IG_WB_TAB_INSPECTOR,
          "sidebar tab switched to INSPECTOR");
    ig_wb_set_inspector_open(wb, false);
    ig_wb_set_sidebar_tab(wb, IG_WB_TAB_NONE);
    CHECK(ig_wb_get_sidebar_tab(wb) == IG_WB_TAB_NONE, "sidebar closed cleanly");

    /* 8. Dispose studio_scope (simulating navigating away from #/studio) -> 0 leaks, 0 UAF */
    ig_scope_pop(ctx);
    ig_scope_dispose(ctx, studio_scope);
    ig_node_clear_children(ctx, wb_slot);
    /* Drain any async callbacks queued before dispose — must NOT UAF! */
    ig_async_drain(ctx);
    settle(ctx, win);

    /* 9. Repeated mount/unmount churn (20 cycles) under ASan+LSan */
    for (int iter = 0; iter < 20; iter++) {
        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
        ig_scope_push(ctx, sc);
        ig_wb_t *w = ig_wb_mount(ctx, win, wb_slot, &cfg);
        CHECK(w != NULL, "churn mount succeeded");
        if (w) {
            ig_scope_t gsc = ig_scope_create(ctx, sc);
            ig_scope_push(ctx, gsc);
            mount_guest_into_stage(ctx, ig_wb_stage_root(w), false);
            ig_scope_pop(ctx);
            (void)ig_wb_add_comment(w, "Launch Action", 0.0f, 0.0f, "Churn pin");
            (void)ig_wb_ab_select(w, "hero_copy", iter & 1);
            ig_wb_set_sidebar_tab(w, IG_WB_TAB_COMMENTS);
            ig_wb_set_zoom(w, (iter & 1) ? 1.25f : 1.0f);
            (void)ig_wb_tick(w, 0.016f);
        }
        ig_scope_pop(ctx);
        /* Deliberately dispose BEFORE draining async queue to stress UAF safety */
        ig_scope_dispose(ctx, sc);
        ig_node_clear_children(ctx, wb_slot);
        ig_async_drain(ctx);
    }

    ig_ctx_destroy(ctx);
}

int main(void) {
    test_embedded_workbench_full_journey();
    printf("test_workbench_shared: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
