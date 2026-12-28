#include <igni/short.h>
#include "../src/core/ig_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t g_pass = 0u;
static uint32_t g_fail = 0u;

#define CHECK(cond, msg) \
    do { \
        if (cond) { \
            g_pass++; \
        } else { \
            g_fail++; \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
        } \
    } while (0)

static void click_node(ig_ctx_t *ctx, ig_win_t win, ig_node_t node, uint64_t time_ms) {
    ig_layout_solve(ctx, win);
    ig_rect_t r = ig_node_rect(ctx, node);
    float cx = r.x + r.w * 0.5f;
    float cy = r.y + r.h * 0.5f;
    ig_input_pointer_move(ctx, win, cx, cy, time_ms);
    ig_input_pointer_down(ctx, win, cx, cy, 0u, time_ms + 1u);
    ig_input_pointer_up(ctx, win, cx, cy, 0u, time_ms + 2u);
}

/* ==================== 1. ig_action_t: DROP_WHILE_PENDING + Button/Icon/Menu ==================== */

typedef struct {
    uint32_t     run_count;
    uint32_t     done_count;
    uint32_t     click_after_count;
    int32_t      last_arg;
    ig_act_req_t reqs[8];
    uint32_t     req_count;
} act_drop_harness_t;

static void act_drop_run(ig_ctx_t *ctx, ig_act_req_t req, const void *arg, void *ud) {
    (void)ctx;
    act_drop_harness_t *h = (act_drop_harness_t *)ud;
    h->run_count++;
    if (arg) h->last_arg = *(const int32_t *)arg;
    if (h->req_count < 8u) h->reqs[h->req_count++] = req;
}

static void act_drop_done(ig_ctx_t *ctx, const void *arg, void *ud) {
    (void)ctx;
    act_drop_harness_t *h = (act_drop_harness_t *)ud;
    h->done_count++;
    if (arg) h->last_arg = *(const int32_t *)arg;
}

static void act_after_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    act_drop_harness_t *h = (act_drop_harness_t *)ud;
    h->click_after_count++;
}

static void test_action_drop_while_pending(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win  = ig_win_create(ctx, "Actions", 800.0f, 600.0f, 1.0f);

    act_drop_harness_t h;
    memset(&h, 0, sizeof(h));
    int32_t payload = 42;

    ig_action_t *act = ACTION(ctx,
        .policy      = IG_ACT_DROP_WHILE_PENDING,
        .run         = act_drop_run,
        .on_done     = act_drop_done,
        .arg_size    = sizeof(int32_t),
        .win         = win,
        .toast_start = "Starting radio...",
        .toast_done  = "Radio started",
        .toast_tone  = IG_TONE_ACCENT,
        .ud          = &h,
    );
    CHECK(act != NULL, "ACTION(ctx, ...) created action");

    ig_node_t btn = IG_NODE_NULL;
    ig_node_t ibtn = IG_NODE_NULL;
    MOUNT_WIN(ctx, win) {
        ROW(.gap = rem(0.5f), .pad = pad_rem(1.0f)) {
            btn = BUTTON(
                .label      = "Start Radio",
                .action     = act,
                .action_arg = &payload,
                .on_click   = act_after_click,
                .ud         = &h,
            );
            ibtn = ICON_BUTTON(
                .icon       = IG_ICON_RADIO,
                .a11y_label = "Radio icon",
                .action     = act,
                .action_arg = &payload,
            );
        }
    }
    ig_layout_solve(ctx, win);

    /* Rapid double-click on action-bound IG_BUTTON while pending */
    click_node(ctx, win, btn, 100u);
    click_node(ctx, win, btn, 120u);
    click_node(ctx, win, ibtn, 130u);

    CHECK(h.run_count == 1u, "DROP_WHILE_PENDING runs exactly ONCE across double-click & second button");
    CHECK(h.click_after_count == 1u, "on_click runs only when trigger was not dropped");
    CHECK(ig_action_pending(ctx, act), "action is pending");
    CHECK(ig_toast_active_count(ig_win_toasts(ctx, win)) == 1u, "exactly 1 start toast emitted");

    ig_a11y_info_t info;
    CHECK(ig_a11y_get_info(ctx, btn, &info) && (info.states & IG_A11Y_STATE_BUSY) != 0u,
          "button sets IG_A11Y_STATE_BUSY while pending");
    CHECK(ig_a11y_get_info(ctx, ibtn, &info) && (info.states & IG_A11Y_STATE_BUSY) != 0u,
          "icon button sets IG_A11Y_STATE_BUSY while pending");

    uint32_t bidx = 0u;
    CHECK(ig_node_resolve(ctx, btn, &bidx), "button resolves");
    CHECK(fabsf(ctx->nodes.style_hot[bidx].opacity - 0.68f) < 0.01f, "DROP button dims to 0.68 opacity");
    CHECK(ctx->nodes.style_hot[bidx].cursor == (uint8_t)IG_CURSOR_NOT_ALLOWED,
          "DROP button shows NOT_ALLOWED cursor while pending");

    /* Resolve action -> clears BUSY, restores opacity & cursor, emits toast_done */
    CHECK(ig_action_resolve(h.reqs[0]), "resolve queued");
    CHECK(ig_async_drain(ctx) == 1u, "resolve drained");
    CHECK(!ig_action_pending(ctx, act), "action no longer pending after resolve");
    CHECK(h.done_count == 1u, "on_done invoked once");
    CHECK(ig_sig_get_i32(ctx, ig_action_done_count_sig(act)) == 1, "done_count_sig == 1");
    CHECK(ig_a11y_get_info(ctx, btn, &info) && (info.states & IG_A11Y_STATE_BUSY) == 0u,
          "BUSY cleared on resolve");
    CHECK(fabsf(ctx->nodes.style_hot[bidx].opacity - 1.0f) < 0.01f, "button opacity restored to 1.0");
    CHECK(ctx->nodes.style_hot[bidx].cursor == (uint8_t)IG_CURSOR_POINTER, "cursor restored to POINTER");

    /* Menu item wired to .action triggers action cleanly */
    int32_t menu_arg = 99;
    ig_menu_item_t mitems[1] = {
        { .label = "Queue Radio", .action = act, .action_arg = &menu_arg },
    };
    ig_context_menu_t *menu = ig_win_menu(ctx, win);
    ig_context_menu_open(menu, 100.0f, 100.0f, mitems, 1u);
    ig_layout_solve(ctx, win);
    ig_node_t mitem = ig_a11y_find_by_label_exact(ctx, win, "Queue Radio");
    CHECK(!ig_node_is_null(mitem), "context menu item mounted");
    click_node(ctx, win, mitem, 200u);
    CHECK(h.run_count == 2u && h.last_arg == 99, "menu item triggered action with action_arg");
    CHECK(ig_action_resolve(h.reqs[1]) && ig_async_drain(ctx) == 1u, "menu action resolved");

    /* Verify action pending/resolve button state sync triggers 0 layout passes (paint-only!) */
    act_drop_harness_t h_nt;
    memset(&h_nt, 0, sizeof(h_nt));
    ig_action_t *quiet_act = ACTION(ctx, .policy = IG_ACT_DROP_WHILE_PENDING, .run = act_drop_run, .ud = &h_nt);
    MOUNT_WIN(ctx, win) {
        BUTTON(.label = "Quiet Action", .action = quiet_act);
    }
    ig_layout_solve(ctx, win);
    uint32_t lp_before = ig_layout_pass_count(ctx);
    CHECK(ig_action_trigger(ctx, quiet_act, NULL), "quiet action triggered");
    ig_layout_solve(ctx, win);
    CHECK(ig_layout_pass_count(ctx) == lp_before, "action pending transition causes 0 layout passes");
    CHECK(ig_action_resolve(h_nt.reqs[0]) && ig_async_drain(ctx) == 1u, "quiet action resolved");
    ig_layout_solve(ctx, win);
    CHECK(ig_layout_pass_count(ctx) == lp_before, "action resolve transition causes 0 layout passes");

    ig_ctx_destroy(ctx);
}

/* ==================== 2. ig_action_t: SUPERSEDE_LATEST ==================== */

typedef struct {
    uint32_t     run_count;
    uint32_t     done_count;
    uint32_t     rollback_count;
    int32_t      done_arg;
    ig_act_req_t reqs[8];
} act_sup_harness_t;

static void act_sup_run(ig_ctx_t *ctx, ig_act_req_t req, const void *arg, void *ud) {
    (void)ctx; (void)arg;
    act_sup_harness_t *h = (act_sup_harness_t *)ud;
    if (h->run_count < 8u) h->reqs[h->run_count] = req;
    h->run_count++;
}

static void act_sup_done(ig_ctx_t *ctx, const void *arg, void *ud) {
    (void)ctx;
    act_sup_harness_t *h = (act_sup_harness_t *)ud;
    h->done_count++;
    if (arg) h->done_arg = *(const int32_t *)arg;
}

static void act_sup_rollback(ig_ctx_t *ctx, const void *arg, const char *err, void *ud) {
    (void)ctx; (void)arg; (void)err;
    act_sup_harness_t *h = (act_sup_harness_t *)ud;
    h->rollback_count++;
}

static void test_action_supersede_latest(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    act_sup_harness_t h;
    memset(&h, 0, sizeof(h));

    ig_action_t *act = ig_action_create(ctx, &(ig_action_desc_t){
        .policy   = IG_ACT_SUPERSEDE_LATEST,
        .run      = act_sup_run,
        .on_done  = act_sup_done,
        .rollback = act_sup_rollback,
        .arg_size = sizeof(int32_t),
        .ud       = &h,
    });

    for (int32_t i = 1; i <= 3; i++) {
        int32_t stack_arg = i * 10;
        CHECK(ig_action_trigger(ctx, act, &stack_arg), "SUPERSEDE_LATEST accepts trigger");
    }
    CHECK(h.run_count == 3u, "3 rapid triggers all dispatched");

    /* Late resolve(req1) & reject(req2) must be discarded cleanly */
    CHECK(ig_action_resolve(h.reqs[0]), "stale req1 queued");
    CHECK(ig_action_reject(h.reqs[1], "stale timeout"), "stale req2 queued");
    CHECK(ig_async_drain(ctx) == 2u, "stale completions drained");
    CHECK(h.done_count == 0u, "stale req1 did not fire on_done");
    CHECK(h.rollback_count == 0u, "stale req2 did not fire rollback");
    CHECK(ig_action_pending(ctx, act), "action still pending awaiting req3");

    /* Resolve req3 -> succeeds with arg == 30 */
    CHECK(ig_action_resolve(h.reqs[2]), "req3 queued");
    CHECK(ig_async_drain(ctx) == 1u, "req3 drained");
    CHECK(!ig_action_pending(ctx, act), "action finished after req3");
    CHECK(h.done_count == 1u && h.done_arg == 30, "req3 resolved cleanly with owned arg copy 30");

    ig_ctx_destroy(ctx);
}

/* ==================== 3. Optimistic + Rollback + Mutation Lease ==================== */

typedef struct {
    bool         playing;
    bool         rolled_back;
    int32_t      rollback_arg;
    char         last_err[64];
    ig_act_req_t last_req;
} act_opt_harness_t;

static void act_opt_optimistic(ig_ctx_t *ctx, const void *arg, void *ud) {
    (void)ctx;
    act_opt_harness_t *h = (act_opt_harness_t *)ud;
    h->playing = (*(const int32_t *)arg != 0);
}

static void act_opt_run(ig_ctx_t *ctx, ig_act_req_t req, const void *arg, void *ud) {
    (void)ctx; (void)arg;
    act_opt_harness_t *h = (act_opt_harness_t *)ud;
    h->last_req = req;
}

static void act_opt_rollback(ig_ctx_t *ctx, const void *arg, const char *err_msg, void *ud) {
    (void)ctx;
    act_opt_harness_t *h = (act_opt_harness_t *)ud;
    h->playing      = false;
    h->rolled_back  = true;
    h->rollback_arg = arg ? *(const int32_t *)arg : -1;
    snprintf(h->last_err, sizeof(h->last_err), "%s", err_msg ? err_msg : "");
}

static void test_action_optimistic_rollback_and_lease(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win  = ig_win_create(ctx, "Lease", 640.0f, 480.0f, 1.0f);
    ig_timers_tick(ctx, 1000u);

    act_opt_harness_t h;
    memset(&h, 0, sizeof(h));

    ig_action_t *act = ig_action_create(ctx, &(ig_action_desc_t){
        .policy          = IG_ACT_DROP_WHILE_PENDING,
        .run             = act_opt_run,
        .optimistic      = act_opt_optimistic,
        .rollback        = act_opt_rollback,
        .arg_size        = sizeof(int32_t),
        .lease_settle_ms = 250u,
        .win             = win,
        .toast_error     = "Playback toggle failed",
        .ud              = &h,
    });

    {
        int32_t want_play = 1;
        CHECK(ig_action_trigger(ctx, act, &want_play), "optimistic trigger #1");
    }
    CHECK(h.playing == true, "optimistic flipped playing=true immediately");
    CHECK(ig_action_is_leased(ctx, act), "leased while in flight");

    /* Stale background broadcast arrives while pending -> blocked by lease */
    if (!ig_action_is_leased(ctx, act)) h.playing = false;
    CHECK(h.playing == true, "stale broadcast blocked while in flight");

    /* Resolve at t=1100 -> lease extends through t=1350 */
    ig_timers_tick(ctx, 1100u);
    CHECK(ig_action_resolve(h.last_req) && ig_async_drain(ctx) == 1u, "trigger #1 resolved");
    CHECK(!ig_action_pending(ctx, act), "pending false after resolve");
    CHECK(ig_action_is_leased(ctx, act), "leased during 250ms settle window after resolve");

    ig_timers_tick(ctx, 1349u);
    CHECK(ig_action_is_leased(ctx, act), "still leased at t=1349");

    ig_timers_tick(ctx, 1350u);
    CHECK(!ig_action_is_leased(ctx, act), "lease expired cleanly at t=1350");

    /* Trigger #2 -> reject -> rollback restores playing=false and emits toast_error */
    h.playing = false;
    {
        int32_t want_play = 7;
        CHECK(ig_action_trigger(ctx, act, &want_play), "optimistic trigger #2");
    }
    CHECK(h.playing == true, "optimistic #2 flipped playing=true");
    CHECK(ig_action_reject(h.last_req, "502 Bad Gateway"), "reject #2 queued");
    CHECK(ig_async_drain(ctx) == 1u, "reject #2 drained");
    CHECK(h.rolled_back && h.playing == false, "rollback restored playing=false");
    CHECK(h.rollback_arg == 7, "rollback received copied stack arg == 7");
    CHECK(strcmp(ig_action_error(ctx, act), "502 Bad Gateway") == 0, "error_sig updated");
    CHECK(!ig_action_is_leased(ctx, act), "lease cleared on rollback");
    CHECK(ig_toast_active_count(ig_win_toasts(ctx, win)) == 1u, "toast_error emitted once");

    ig_ctx_destroy(ctx);
}

/* ==================== 4. IG_RESOURCE_VIEW + Debounce + clear_on_source_change ==================== */

typedef struct {
    char         last_query[64];
    uint32_t     fetch_count;
    uint32_t     mount_ready_count;
    ig_res_req_t reqs[8];
    uint32_t     req_count;
    ig_node_t    ready_btn;
    ig_sig_str_t query_sig;
} rv_harness_t;

static void rv_free_str(void *data, void *ud) {
    (void)ud;
    free(data);
}

static char *dup_str(const char *s) {
    size_t n = strlen(s) + 1u;
    char *p = (char *)malloc(n);
    if (p) memcpy(p, s, n);
    return p;
}

static void rv_fetch(ig_ctx_t *ctx, ig_res_req_t req, void *ud) {
    rv_harness_t *h = (rv_harness_t *)ud;
    const char *q = ig_get(ctx, h->query_sig);
    snprintf(h->last_query, sizeof(h->last_query), "%s", q ? q : "");
    h->fetch_count++;
    if (h->req_count < 8u) h->reqs[h->req_count++] = req;
}

static bool rv_is_empty(const void *data, void *ud) {
    (void)ud;
    const char *s = (const char *)data;
    return !s || s[0] == '\0';
}

static void rv_mount_ready(ig_ctx_t *ctx, void *data, void *ud) {
    rv_harness_t *h = (rv_harness_t *)ud;
    const char *title = (const char *)data;
    h->mount_ready_count++;
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        h->ready_btn = BUTTON(.label = title);
    }
}

static void test_resource_view_and_debounce(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win  = ig_win_create(ctx, "ResView", 800.0f, 600.0f, 1.0f);
    ig_timers_tick(ctx, 2000u);

    rv_harness_t h;
    memset(&h, 0, sizeof(h));
    h.query_sig = ig_tsig_str(ctx, "");

    ig_resource_t *res = ig_resource_create(ctx, &(ig_resource_desc_t){
        .source_sig             = h.query_sig.sig,
        .fetch                  = rv_fetch,
        .free_data              = rv_free_str,
        .is_empty               = rv_is_empty,
        .ud                     = &h,
        .lazy                   = true,
        .debounce_ms            = 150u,
        .clear_on_source_change = true,
    });

    ig_node_t rv_node = IG_NODE_NULL;
    MOUNT_WIN(ctx, win) {
        rv_node = RESOURCE_VIEW(
            .resource       = res,
            .mount_ready    = rv_mount_ready,
            .ud             = &h,
            .skeleton_lines = 4u,
            .empty_title    = "No tracks found",
            .error_title    = "Catalog unavailable",
        );
    }

    CHECK(ig_resource_state(ctx, res) == IG_RES_IDLE, "starts IDLE");
    CHECK(ig_node_child_count(ctx, rv_node) == 0u, "IDLE resource view has 0 children");

    /* Rapid source_sig writes "a", "ab", "abc" within 150ms debounce window */
    ig_set(ctx, h.query_sig, "a");
    ig_timers_tick(ctx, 2040u);
    ig_set(ctx, h.query_sig, "ab");
    ig_timers_tick(ctx, 2080u);
    ig_set(ctx, h.query_sig, "abc");
    ig_timers_tick(ctx, 2220u);
    CHECK(h.fetch_count == 0u, "debounced resource does not fetch before 150ms");
    CHECK(ig_resource_state(ctx, res) == IG_RES_LOADING, "enters LOADING while debouncing");
    CHECK(ig_node_child_count(ctx, rv_node) == 1u, "skeleton mounted during debounced LOADING");

    ig_timers_tick(ctx, 2230u);
    CHECK(h.fetch_count == 1u, "exactly 1 debounced fetch fired at +150ms");
    CHECK(strcmp(h.last_query, "abc") == 0, "debounced fetch used latest key 'abc'");

    /* Resolve Album A -> READY */
    CHECK(ig_resource_resolve(h.reqs[0], dup_str("Album A"), rv_free_str, NULL), "resolve Album A");
    CHECK(ig_async_drain(ctx) == 1u, "Album A drained");
    CHECK(h.mount_ready_count == 1u, "mount_ready invoked once");
    ig_node_t saved_btn = h.ready_btn;
    CHECK(ig_node_is_alive(ctx, saved_btn), "ready button alive");

    /* Explicit refetch on SAME key -> REFRESHING WITHOUT remounting interactive button! */
    ig_resource_refetch(ctx, res);
    CHECK(ig_resource_state(ctx, res) == IG_RES_REFRESHING, "same-key refetch enters REFRESHING");
    CHECK(h.mount_ready_count == 1u, "READY -> REFRESHING did NOT remount mount_ready");
    CHECK(ig_node_is_alive(ctx, saved_btn) && ig_node_eq(saved_btn, h.ready_btn),
          "generational ig_node_t handle survives READY -> REFRESHING");
    ig_a11y_info_t rv_info;
    CHECK(ig_a11y_get_info(ctx, rv_node, &rv_info) && (rv_info.states & IG_A11Y_STATE_BUSY) != 0u,
          "IG_RESOURCE_VIEW marks root BUSY while REFRESHING");

    /* Resolve empty string -> IG_EMPTY_STATE */
    CHECK(ig_resource_resolve(h.reqs[1], dup_str(""), rv_free_str, NULL), "resolve empty");
    CHECK(ig_async_drain(ctx) == 1u, "empty drained");
    ig_layout_solve(ctx, win);
    CHECK(ig_resource_is_empty(ctx, res), "ig_resource_is_empty returns true");
    CHECK(!ig_node_is_null(ig_a11y_find_by_label(ctx, win, "No tracks found")),
          "IG_EMPTY_STATE rendered when is_empty == true");

    /* Resolve Album A again, then switch source_sig to Album B -> clear_on_source_change immediately clears! */
    ig_resource_mutate(ctx, res, dup_str("Album A2"), rv_free_str, NULL);
    CHECK(ig_resource_has_data(res) && h.mount_ready_count == 2u, "Album A2 mounted");
    ig_node_t btn_a2 = h.ready_btn;
    ig_set(ctx, h.query_sig, "album-b");
    CHECK(!ig_resource_has_data(res), "clear_on_source_change cleared Album A2 immediately");
    CHECK(ig_resource_state(ctx, res) == IG_RES_LOADING, "key switch enters LOADING (never REFRESHING)");
    CHECK(!ig_node_is_alive(ctx, btn_a2), "stale Album A2 view unmounted immediately");

    /* Fire Album B fetch -> reject -> ERROR renders Retry button -> click Retry triggers refetch */
    ig_timers_tick(ctx, 2500u);
    CHECK(h.fetch_count == 3u, "Album B fetch dispatched");
    CHECK(ig_resource_reject(h.reqs[2], "Offline"), "Album B rejected");
    CHECK(ig_async_drain(ctx) == 1u, "Album B error drained");
    CHECK(ig_resource_state(ctx, res) == IG_RES_ERROR, "entered IG_RES_ERROR");
    ig_layout_solve(ctx, win);
    ig_node_t retry_btn = ig_a11y_find_by_label_exact(ctx, win, "Retry");
    CHECK(!ig_node_is_null(retry_btn), "ERROR view mounted Retry button");
    click_node(ctx, win, retry_btn, 2600u);
    CHECK(h.fetch_count == 4u, "clicking Retry triggered ig_resource_refetch");
    CHECK(ig_resource_state(ctx, res) == IG_RES_LOADING, "Retry returned to LOADING");

    ig_ctx_destroy(ctx);
}

/* ==================== 5. IG_TEXTFIELD .debounce_ms ==================== */

typedef struct {
    uint32_t change_count;
    uint32_t submit_count;
    uint32_t seq;
    uint32_t last_change_seq;
    uint32_t last_submit_seq;
    char     last_text[64];
} tf_deb_harness_t;

static void tf_on_change(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    tf_deb_harness_t *h = (tf_deb_harness_t *)ud;
    h->change_count++;
    h->last_change_seq = ++h->seq;
    ig_str_buf_t sb;
    ig_str_buf_init(&sb, ctx->alloc);
    (void)ig_doc_get_text(ctx, doc, &sb);
    snprintf(h->last_text, sizeof(h->last_text), "%s", ig_str_buf_cstr(&sb));
    ig_str_buf_free(&sb);
}

static void tf_on_submit(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    tf_deb_harness_t *h = (tf_deb_harness_t *)ud;
    h->submit_count++;
    h->last_submit_seq = ++h->seq;
}

static void test_textfield_debounce(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win  = ig_win_create(ctx, "TFDebounce", 640.0f, 480.0f, 1.0f);
    ig_timers_tick(ctx, 3000u);

    tf_deb_harness_t h;
    memset(&h, 0, sizeof(h));
    ig_sig_str_t val_sig = ig_tsig_str(ctx, "");

    ig_node_t tf = IG_NODE_NULL;
    MOUNT_WIN(ctx, win) {
        tf = TEXTFIELD(
            .value_sig   = val_sig.sig,
            .placeholder = "Search",
            .debounce_ms = 180u,
            .on_change   = tf_on_change,
            .on_submit   = tf_on_submit,
            .ud          = &h,
        );
    }
    ig_layout_solve(ctx, win);
    ig_focus_set(ctx, tf);

    /* Type 5 characters within debounce window */
    const char *chars = "hello";
    for (uint32_t i = 0u; i < 5u; i++) {
        char s[2] = { chars[i], '\0' };
        ig_timers_tick(ctx, 3000u + (uint64_t)i * 20u);
        ig_input_text(ctx, win, s, 3000u + (uint64_t)i * 20u);
    }
    /* Gap buffer and value_sig update immediately at 360 Hz */
    CHECK(strcmp(ig_get(ctx, val_sig), "hello") == 0, "value_sig updated immediately");
    ig_timers_tick(ctx, 3250u); /* 170ms after last char at 3080 */
    CHECK(h.change_count == 0u, "on_change fired 0 times before 180ms");

    ig_timers_tick(ctx, 3260u); /* 180ms after 3080 */
    CHECK(h.change_count == 1u && strcmp(h.last_text, "hello") == 0,
          "on_change fired exactly once at 180ms with 'hello'");

    /* Type more + press Enter -> flushes pending on_change immediately BEFORE on_submit */
    ig_input_text(ctx, win, "!", 3300u);
    CHECK(h.change_count == 1u, "new char buffered in debounce timer");
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 3310u);
    CHECK(h.change_count == 2u && strcmp(h.last_text, "hello!") == 0,
          "Enter flushed pending debounced on_change immediately");
    CHECK(h.submit_count == 1u && h.last_change_seq < h.last_submit_seq,
          "flushed on_change ran BEFORE on_submit");
    ig_timers_tick(ctx, 3600u);
    CHECK(h.change_count == 2u, "cancelled timer did not double-fire after Enter flush");

    /* Type more + blur -> flushes pending on_change immediately */
    ig_input_text(ctx, win, "?", 3610u);
    CHECK(h.change_count == 2u, "char after Enter buffered");
    ig_focus_clear(ctx);
    CHECK(h.change_count == 3u && strcmp(h.last_text, "hello!?") == 0,
          "Blur flushed pending debounced on_change immediately");
    ig_timers_tick(ctx, 4000u);
    CHECK(h.change_count == 3u, "cancelled timer did not double-fire after Blur flush");

    ig_ctx_destroy(ctx);
}

/* ==================== 6. Scope Disposal Mid-Flight (0 UAF / 0 Leaks) ==================== */

typedef struct {
    uint32_t     post_dispose_hits;
    ig_act_req_t act_req;
    ig_res_req_t res_req;
    bool         has_res_req;
} dispose_harness_t;

static void disp_act_run(ig_ctx_t *ctx, ig_act_req_t req, const void *arg, void *ud) {
    (void)ctx; (void)arg;
    dispose_harness_t *h = (dispose_harness_t *)ud;
    h->act_req = req;
}

static void disp_act_done(ig_ctx_t *ctx, const void *arg, void *ud) {
    (void)ctx; (void)arg;
    ((dispose_harness_t *)ud)->post_dispose_hits++;
}

static void disp_res_fetch(ig_ctx_t *ctx, ig_res_req_t req, void *ud) {
    (void)ctx;
    dispose_harness_t *h = (dispose_harness_t *)ud;
    h->res_req     = req;
    h->has_res_req = true;
}

static void disp_tf_change(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    ((dispose_harness_t *)ud)->post_dispose_hits++;
}

static void test_scope_dispose_mid_flight(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win  = ig_win_create(ctx, "Dispose", 640.0f, 480.0f, 1.0f);
    ig_timers_tick(ctx, 5000u);

    dispose_harness_t h;
    memset(&h, 0, sizeof(h));
    ig_sig_str_t q_sig = ig_tsig_str(ctx, "init");

    ig_scope_t view_scope = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, view_scope);

    ig_action_t *act = ig_action_create(ctx, &(ig_action_desc_t){
        .run     = disp_act_run,
        .on_done = disp_act_done,
        .arg_size = sizeof(int32_t),
        .ud      = &h,
    });
    ig_resource_t *res = ig_resource_create(ctx, &(ig_resource_desc_t){
        .source_sig             = q_sig.sig,
        .fetch                  = disp_res_fetch,
        .free_data              = rv_free_str,
        .ud                     = &h,
        .debounce_ms            = 120u,
        .clear_on_source_change = true,
    });

    ig_node_t tf = IG_NODE_NULL;
    MOUNT_WIN(ctx, win) {
        RESOURCE_VIEW(.resource = res, .mount_ready = rv_mount_ready, .ud = NULL);
        tf = TEXTFIELD(.debounce_ms = 180u, .on_change = disp_tf_change, .ud = &h);
    }

    int32_t a = 5;
    ig_action_trigger(ctx, act, &a);
    ig_set(ctx, q_sig, "next-key"); /* arms resource debounce timer */
    ig_focus_set(ctx, tf);
    ig_input_text(ctx, win, "abc", 5010u); /* arms textfield debounce timer */

    ig_scope_pop(ctx);

    /* Dispose view scope while action, resource debounce, and textfield debounce are ALL in flight! */
    ig_scope_dispose(ctx, view_scope);
    CHECK(!ig_scope_is_alive(ctx, view_scope), "view_scope disposed");

    CHECK(ig_action_resolve(h.act_req), "post-dispose action resolve queued");
    if (h.has_res_req) {
        CHECK(ig_resource_resolve(h.res_req, dup_str("orphan"), rv_free_str, NULL),
              "post-dispose resource resolve queued");
    }
    (void)ig_async_drain(ctx);
    ig_timers_tick(ctx, 6000u);

    CHECK(h.post_dispose_hits == 0u, "0 callbacks fired after scope disposal (0 UAF / 0 leaks)");
    ig_ctx_destroy(ctx);
}

/* ==================== 7. Review Edge Cases & Adversarial ASan Regressions ==================== */

/* 7a. IG_TEXTFIELD debounce flush re-entrancy (Enter & Blur disposing owning scope in on_change) */
typedef struct {
    ig_scope_t scope;
    uint32_t   change_hits;
    uint32_t   submit_hits;
} tf_reent_t;

static void tf_reent_change(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)doc;
    tf_reent_t *r = (tf_reent_t *)ud;
    r->change_hits++;
    if (!ig_scope_is_null(r->scope) && ig_scope_is_alive(ctx, r->scope)) {
        ig_scope_dispose(ctx, r->scope);
        r->scope = IG_SCOPE_NULL;
    }
}

static void tf_reent_submit(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    ((tf_reent_t *)ud)->submit_hits++;
}

static void test_textfield_flush_reentrancy_and_cmenu(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win  = ig_win_create(ctx, "TFEdge", 640.0f, 480.0f, 1.0f);
    ig_timers_tick(ctx, 1000u);

    /* Case A: Enter flushes on_change which disposes owning scope -> 0 UAF, on_submit skipped */
    tf_reent_t r1;
    memset(&r1, 0, sizeof(r1));
    r1.scope = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, r1.scope);
    ig_node_t tf1 = IG_NODE_NULL;
    MOUNT_WIN(ctx, win) {
        tf1 = TEXTFIELD(.debounce_ms = 200u, .on_change = tf_reent_change, .on_submit = tf_reent_submit, .ud = &r1);
    }
    ig_scope_pop(ctx);
    ig_layout_solve(ctx, win);
    ig_focus_set(ctx, tf1);
    ig_input_text(ctx, win, "x", 1010u);
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 1020u);
    CHECK(r1.change_hits == 1u && r1.submit_hits == 0u,
          "Enter flush disposing scope: 0 UAF and on_submit skipped cleanly");

    /* Case B: Blur flushes on_change which disposes owning scope -> 0 UAF */
    tf_reent_t r2;
    memset(&r2, 0, sizeof(r2));
    r2.scope = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, r2.scope);
    ig_node_t tf2 = IG_NODE_NULL;
    MOUNT_WIN(ctx, win) {
        tf2 = TEXTFIELD(.debounce_ms = 200u, .on_change = tf_reent_change, .ud = &r2);
    }
    ig_scope_pop(ctx);
    ig_layout_solve(ctx, win);
    ig_focus_set(ctx, tf2);
    ig_input_text(ctx, win, "y", 1030u);
    ig_focus_clear(ctx);
    CHECK(r2.change_hits == 1u, "Blur flush disposing scope: 0 UAF");

    /* Case C: Context-menu Cut via keyboard while debounce timer is STILL pending (no blur)
     * cancels the pending timer and fires on_change once (0 double-fire on timer expiry) */
    tf_deb_harness_t h3;
    memset(&h3, 0, sizeof(h3));
    ig_node_t tf3 = IG_NODE_NULL;
    MOUNT_WIN(ctx, win) {
        tf3 = TEXTFIELD(.debounce_ms = 200u, .on_change = tf_on_change, .ud = &h3);
    }
    ig_layout_solve(ctx, win);
    ig_focus_set(ctx, tf3);
    ig_input_text(ctx, win, "abcdef", 1100u);
    ig_doc_select_all(ctx, ig_node_get_doc(ctx, tf3));
    ig_rect_t tr = ig_node_rect(ctx, tf3);
    CHECK(ig_input_context_menu(ctx, win, tr.x + 10.0f, tr.y + 10.0f, 0u, 1110u),
          "textfield context menu opened");
    ig_layout_solve(ctx, win);
    CHECK(h3.change_count == 0u, "debounce timer still pending while context menu is open");
    ig_input_key(ctx, win, IG_KEY_DOWN,  0u, true, 1115u); /* highlight Cut (index 0) */
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 1120u); /* execute Cut without blurring tf3 */
    CHECK(h3.change_count == 1u && strcmp(h3.last_text, "") == 0,
          "Cut fired on_change once immediately with empty doc");
    ig_timers_tick(ctx, 1500u);
    CHECK(h3.change_count == 1u, "pending debounce timer cancelled by Cut (0 double-fire)");

    ig_ctx_destroy(ctx);
}

/* 7b. IG_RESOURCE_VIEW REFRESHING -> ERROR preserves mount_ready + shows inline Retry banner,
 *     and debounced resource (clear_on_source_change=false) invalidates stale in-flight requests */
static void test_resource_refresh_error_and_stale_debounce(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win  = ig_win_create(ctx, "ResEdge", 800.0f, 600.0f, 1.0f);
    ig_timers_tick(ctx, 2000u);

    rv_harness_t h;
    memset(&h, 0, sizeof(h));
    h.query_sig = ig_tsig_str(ctx, "key-a");

    ig_resource_t *res = ig_resource_create(ctx, &(ig_resource_desc_t){
        .source_sig             = h.query_sig.sig,
        .fetch                  = rv_fetch,
        .free_data              = rv_free_str,
        .ud                     = &h,
        .debounce_ms            = 150u,
        .clear_on_source_change = false,
    });

    MOUNT_WIN(ctx, win) {
        RESOURCE_VIEW(
            .resource    = res,
            .mount_ready = rv_mount_ready,
            .error_title = "Refresh failed",
            .ud          = &h,
        );
    }

    /* Initial fetch for key-a resolves -> READY */
    CHECK(h.fetch_count == 1u, "eager initial fetch for key-a");
    CHECK(ig_resource_resolve(h.reqs[0], dup_str("Track A"), rv_free_str, NULL), "resolve Track A");
    CHECK(ig_async_drain(ctx) == 1u, "Track A drained");
    CHECK(h.mount_ready_count == 1u, "Track A mounted once");
    ig_node_t saved_btn = h.ready_btn;

    /* Same-key refetch -> REFRESHING -> REJECT -> inline error banner + Retry WITHOUT remounting READY! */
    ig_resource_refetch(ctx, res);
    CHECK(ig_resource_state(ctx, res) == IG_RES_REFRESHING, "entered REFRESHING");
    CHECK(ig_resource_reject(h.reqs[1], "503 Busy"), "reject refresh");
    CHECK(ig_async_drain(ctx) == 1u, "refresh rejection drained");
    CHECK(ig_resource_state(ctx, res) == IG_RES_ERROR && ig_resource_has_data(res),
          "REFRESHING -> ERROR keeps preserved data");
    CHECK(h.mount_ready_count == 1u && ig_node_is_alive(ctx, saved_btn),
          "REFRESHING -> ERROR did NOT tear down/remount unchanged READY subtree");

    ig_layout_solve(ctx, win);
    ig_node_t retry_btn = ig_a11y_find_by_label_exact(ctx, win, "Retry");
    CHECK(!ig_node_is_null(retry_btn), "inline error banner surfaced Retry button above READY view");
    click_node(ctx, win, retry_btn, 2050u);
    CHECK(h.fetch_count == 3u, "clicking inline Retry triggered refetch #3");
    CHECK(ig_resource_state(ctx, res) == IG_RES_REFRESHING, "inline Retry moved back to REFRESHING");
    CHECK(h.mount_ready_count == 1u && ig_node_is_alive(ctx, saved_btn),
          "READY subtree survived READY -> REFRESHING -> ERROR -> Retry -> REFRESHING");

    /* Stale in-flight invalidation when clear_on_source_change=false & source_sig changes during debounce */
    ig_set(ctx, h.query_sig, "key-b"); /* arms 150ms debounce AND must invalidate reqs[2] (key-a)! */
    CHECK(ig_resource_resolve(h.reqs[2], dup_str("Stale Key A"), rv_free_str, NULL),
          "stale key-a completion queued during key-b debounce");
    CHECK(ig_async_drain(ctx) == 1u, "stale key-a drained");
    CHECK(strcmp((const char *)ig_resource_data(ctx, res), "Track A") == 0,
          "stale key-a completion discarded during key-b debounce window");
    ig_timers_tick(ctx, 2250u);
    CHECK(h.fetch_count == 4u && strcmp(h.last_query, "key-b") == 0, "debounced key-b fetch fired");

    ig_ctx_destroy(ctx);
}

/* 7c. Button busy opacity/cursor vs active_sig + disabled_sig, keyboard Enter/Space,
 *     long-running lease (> settle_ms), transient child reopen, menu/optimistic UAF safety */
typedef struct {
    ig_action_t *act;
    ig_scope_t   dispose_scope;
    uint32_t     opt_calls;
    uint32_t     run_calls;
    bool         reenter_dropped;
    ig_act_req_t last_req;
} act_edge_t;

static void act_edge_opt(ig_ctx_t *ctx, const void *arg, void *ud) {
    (void)arg;
    act_edge_t *e = (act_edge_t *)ud;
    e->opt_calls++;
    if (e->act) {
        /* Re-entrant trigger during optimistic on DROP_WHILE_PENDING must be dropped */
        e->reenter_dropped = !ig_action_trigger(ctx, e->act, NULL);
    }
    if (!ig_scope_is_null(e->dispose_scope) && ig_scope_is_alive(ctx, e->dispose_scope)) {
        ig_scope_dispose(ctx, e->dispose_scope);
        e->dispose_scope = IG_SCOPE_NULL;
    }
}

static void act_edge_run(ig_ctx_t *ctx, ig_act_req_t req, const void *arg, void *ud) {
    (void)ctx; (void)arg;
    act_edge_t *e = (act_edge_t *)ud;
    e->run_calls++;
    e->last_req = req;
}

static void test_action_button_signals_lease_reopen_and_uaf(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win  = ig_win_create(ctx, "ActEdge", 800.0f, 600.0f, 1.0f);
    ig_timers_tick(ctx, 1000u);

    act_edge_t e;
    memset(&e, 0, sizeof(e));
    ig_sig_bool_t active_s = ig_tsig_bool(ctx, false);
    ig_sig_bool_t dis_s    = ig_tsig_bool(ctx, false);

    ig_action_t *parent_act = ACTION(ctx,
        .policy          = IG_ACT_DROP_WHILE_PENDING,
        .run             = act_edge_run,
        .lease_settle_ms = 250u,
        .win             = win,
        .toast_start     = "Syncing...",
        .toast_done      = "Synced",
        .ud              = &e,
    );

    ig_node_t btn = IG_NODE_NULL;
    MOUNT_WIN(ctx, win) {
        btn = BUTTON(
            .label        = "Toggle Sync",
            .action       = parent_act,
            .active_sig   = active_s.sig,
            .disabled_sig = dis_s.sig,
        );
    }
    ig_layout_solve(ctx, win);

    /* Keyboard Enter triggers action; repeat Enter/Space while pending is dropped */
    ig_focus_set(ctx, btn);
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 1000u);
    ig_input_key(ctx, win, IG_KEY_SPACE, 0u, true, 1020u);
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 1040u);
    CHECK(e.run_calls == 1u, "keyboard Enter/Space honors DROP_WHILE_PENDING");

    /* Flipping active_sig while pending MUST NOT clobber busy opacity (0.68) / NOT_ALLOWED cursor! */
    uint32_t bidx = 0u;
    CHECK(ig_node_resolve(ctx, btn, &bidx), "button resolves");
    ig_set(ctx, active_s, true);
    CHECK(fabsf(ctx->nodes.style_hot[bidx].opacity - 0.68f) < 0.01f,
          "active_sig update does not clobber busy opacity 0.68");
    CHECK(ctx->nodes.style_hot[bidx].cursor == (uint8_t)IG_CURSOR_NOT_ALLOWED,
          "active_sig update does not clobber busy NOT_ALLOWED cursor");

    /* Flipping disabled_sig true -> false while pending transitions 0.55 -> 0.68 cleanly */
    ig_set(ctx, dis_s, true);
    CHECK(fabsf(ctx->nodes.style_hot[bidx].opacity - 0.55f) < 0.01f, "disabled overrides busy to 0.55");
    ig_set(ctx, dis_s, false);
    CHECK(fabsf(ctx->nodes.style_hot[bidx].opacity - 0.68f) < 0.01f, "re-enabling while pending restores 0.68");

    /* Long-running run (600ms > 250ms lease_settle_ms) stays leased entire 600ms + 250ms post-resolve */
    ig_timers_tick(ctx, 1600u);
    CHECK(ig_action_is_leased(ctx, parent_act), "long-running 600ms action remains leased while pending");

    /* Transient child scope mounting IG_BUTTON(.action = parent_act) closes mid-flight & reopens -> 0 UAF, 0 replayed toasts */
    uint32_t toasts_before = ig_toast_active_count(ig_win_toasts(ctx, win));
    ig_scope_t pop1 = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, pop1);
    MOUNT_WIN(ctx, win) { BUTTON(.label = "Child Btn 1", .action = parent_act); }
    ig_scope_pop(ctx);
    ig_scope_dispose(ctx, pop1);

    ig_scope_t pop2 = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, pop2);
    ig_node_t child_btn2 = IG_NODE_NULL;
    MOUNT_WIN(ctx, win) { child_btn2 = BUTTON(.label = "Child Btn 2", .action = parent_act); }
    ig_scope_pop(ctx);
    CHECK(ig_toast_active_count(ig_win_toasts(ctx, win)) == toasts_before,
          "child reopen does not replay toasts");
    ig_a11y_info_t cinfo;
    CHECK(ig_a11y_get_info(ctx, child_btn2, &cinfo) && (cinfo.states & IG_A11Y_STATE_BUSY) != 0u,
          "reopened child button reflects live BUSY state");

    /* Resolve at t=1600 -> leased through t=1849, expires at t=1850 */
    CHECK(ig_action_resolve(e.last_req) && ig_async_drain(ctx) == 1u, "long-running action resolved");
    CHECK(ig_action_is_leased(ctx, parent_act), "leased right after 600ms resolve");
    ig_timers_tick(ctx, 1849u);
    CHECK(ig_action_is_leased(ctx, parent_act), "still leased at +249ms post-resolve");
    ig_timers_tick(ctx, 1850u);
    CHECK(!ig_action_is_leased(ctx, parent_act), "lease expired cleanly at +250ms post-resolve");
    ig_scope_dispose(ctx, pop2);

    /* Context menu holding child-scoped action: dispose child scope BEFORE clicking menu -> 0 UAF */
    act_edge_t em;
    memset(&em, 0, sizeof(em));
    ig_scope_t row_sc = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, row_sc);
    ig_action_t *row_act = ACTION(ctx, .run = act_edge_run, .ud = &em);
    ig_scope_pop(ctx);

    ig_menu_item_t mitems[1] = { { .label = "Delete Row", .action = row_act } };
    ig_context_menu_open(ig_win_menu(ctx, win), 50.0f, 50.0f, mitems, 1u);
    ig_layout_solve(ctx, win);
    ig_scope_dispose(ctx, row_sc); /* row_act freed while menu is STILL open! */
    ig_node_t del_item = ig_a11y_find_by_label_exact(ctx, win, "Delete Row");
    CHECK(!ig_node_is_null(del_item), "open menu item still mounted");
    click_node(ctx, win, del_item, 1900u);
    CHECK(em.run_calls == 0u, "disposed menu action safely skipped (0 UAF)");

    /* Optimistic re-entrancy & self-disposal safety */
    act_edge_t eo;
    memset(&eo, 0, sizeof(eo));
    ig_scope_t opt_sc = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, opt_sc);
    eo.dispose_scope = opt_sc;
    eo.act = ACTION(ctx, .policy = IG_ACT_DROP_WHILE_PENDING, .optimistic = act_edge_opt, .run = act_edge_run, .ud = &eo);
    ig_scope_pop(ctx);
    CHECK(!ig_action_trigger(ctx, eo.act, NULL), "trigger returns false when optimistic disposes owner scope");
    CHECK(eo.opt_calls == 1u && eo.reenter_dropped && eo.run_calls == 0u,
          "optimistic re-entrant trigger dropped & self-disposal skips run with 0 UAF");

    ig_ctx_destroy(ctx);
}

/* ==================== 7d. Keyed SWR Resource Cache & GPU Shimmer Skeletons ==================== */

typedef struct {
    ig_sig_i32_t tab_sig;
    uint32_t     fetch_count;
    uint32_t     free_count;
    int32_t      last_tab;
    ig_res_req_t reqs[16];
} swr_harness_t;

static void swr_free_str(void *data, void *ud) {
    swr_harness_t *h = (swr_harness_t *)ud;
    if (h) h->free_count++;
    free(data);
}

static void swr_fetch(ig_ctx_t *ctx, ig_res_req_t req, void *ud) {
    swr_harness_t *h = (swr_harness_t *)ud;
    h->last_tab = ig_get(ctx, h->tab_sig);
    if (h->fetch_count < 16u) h->reqs[h->fetch_count] = req;
    h->fetch_count++;
}

static void swr_mount_ready(ig_ctx_t *ctx, void *data, void *ud) {
    (void)ud;
    const char *s = (const char *)data;
    ig_build_text_str(ctx, s ? s : "");
}

static void test_resource_keyed_swr_cache_and_shimmer(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win  = ig_win_create(ctx, "SwrTest", 800.0f, 600.0f, 1.0f);
    ig_timers_tick(ctx, 1000u);

    swr_harness_t h;
    memset(&h, 0, sizeof(h));
    h.tab_sig = ig_tsig_i32(ctx, 0);

    ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, sc);
    ig_resource_t *res = ig_resource_create(ctx, &(ig_resource_desc_t){
        .source_sig = h.tab_sig.sig,
        .fetch      = swr_fetch,
        .free_data  = swr_free_str,
        .free_ud    = &h,
        .ud         = &h,
        .cache_cap  = 2u,
    });
    ig_node_t skel = IG_NODE_NULL;
    MOUNT_WIN(ctx, win) {
        RESOURCE_VIEW(
            .resource    = res,
            .mount_ready = swr_mount_ready,
            .transition  = IG_TRANS_FADE_UP,
            .ud          = &h,
        );
        skel = SKELETON(.kind = IG_SKELETON_RECT, .w = ig_px(200.0f), .h = ig_px(32.0f));
    }
    ig_scope_pop(ctx);

    /* GPU Shimmer skeleton: bg_kind == IG_BG_SHIMMER and animates phase (>= 0) normally, < 0 in reduced motion */
    const ig_style_t *sk_st = ig_node_get_style(ctx, skel);
    CHECK(sk_st != NULL && sk_st->bg_kind == IG_BG_SHIMMER && sk_st->grad_angle_deg >= 0.0f,
          "skeleton uses GPU IG_BG_SHIMMER with active phase");
    ig_theme_set_reduced_motion(ctx, true);
    sk_st = ig_node_get_style(ctx, skel);
    CHECK(sk_st->grad_angle_deg < 0.0f, "skeleton freezes shimmer cleanly under reduced_motion");
    ig_theme_set_reduced_motion(ctx, false);

    /* Tab 0 initial fetch -> READY */
    CHECK(h.fetch_count == 1u && ig_resource_state(ctx, res) == IG_RES_LOADING, "tab 0 eager LOADING");
    CHECK(ig_resource_resolve(h.reqs[0], dup_str("Tab0"), swr_free_str, &h) && ig_async_drain(ctx) == 1u,
          "tab 0 resolved");
    CHECK(strcmp((const char *)ig_resource_data(ctx, res), "Tab0") == 0, "tab 0 data matches");

    /* Switch to uncached Tab 1 -> immediately clears stale data and enters LOADING */
    ig_set(ctx, h.tab_sig, 1);
    CHECK(ig_resource_state(ctx, res) == IG_RES_LOADING && !ig_resource_has_data(res),
          "uncached tab 1 immediately enters LOADING (no stale Tab0 freeze)");
    CHECK(h.fetch_count == 2u && h.last_tab == 1, "tab 1 fetch fired");
    CHECK(ig_resource_resolve(h.reqs[1], dup_str("Tab1"), swr_free_str, &h) && ig_async_drain(ctx) == 1u,
          "tab 1 resolved");

    /* Switch back to cached Tab 0 -> 0ms instant READY with 0 fetches */
    ig_set(ctx, h.tab_sig, 0);
    CHECK(ig_resource_state(ctx, res) == IG_RES_READY && h.fetch_count == 2u,
          "cached tab 0 switches instantaneously with 0 network fetches");
    CHECK(strcmp((const char *)ig_resource_data(ctx, res), "Tab0") == 0, "cached tab 0 payload intact");

    /* Mutate Tab 0 -> updates cache slot cleanly */
    ig_resource_mutate(ctx, res, dup_str("Tab0-Mut"), swr_free_str, &h);
    CHECK(h.free_count == 1u, "mutating cached tab 0 freed old payload once");
    ig_set(ctx, h.tab_sig, 1);
    ig_set(ctx, h.tab_sig, 0);
    CHECK(strcmp((const char *)ig_resource_data(ctx, res), "Tab0-Mut") == 0,
          "mutated tab 0 persisted across tab switches");

    /* Tab 2 evicts LRU (Tab 1 since Tab 0 was just hit) */
    ig_set(ctx, h.tab_sig, 2);
    CHECK(ig_resource_state(ctx, res) == IG_RES_LOADING && h.fetch_count == 3u, "tab 2 fetched");
    CHECK(ig_resource_resolve(h.reqs[2], dup_str("Tab2"), swr_free_str, &h) && ig_async_drain(ctx) == 1u,
          "tab 2 resolved");
    CHECK(h.free_count == 2u, "LRU eviction freed evicted tab 1 payload once");

    /* Tab 1 is now evicted -> cache miss -> LOADING */
    ig_set(ctx, h.tab_sig, 1);
    CHECK(ig_resource_state(ctx, res) == IG_RES_LOADING && h.fetch_count == 4u,
          "evicted tab 1 triggers fresh LOADING fetch");

    /* Disposing scope frees remaining 2 cached payloads with 0 leaks & 0 double-frees */
    ig_scope_dispose(ctx, sc);
    CHECK(h.free_count == 4u, "scope disposal freed all remaining cached payloads exactly once");

    /* revalidate_on_hit = true: cache hit serves immediately in REFRESHING and triggers silent refetch */
    swr_harness_t h2;
    memset(&h2, 0, sizeof(h2));
    h2.tab_sig = ig_tsig_i32(ctx, 10);
    ig_resource_t *res2 = ig_resource_create(ctx, &(ig_resource_desc_t){
        .source_sig        = h2.tab_sig.sig,
        .fetch             = swr_fetch,
        .free_data         = swr_free_str,
        .free_ud           = &h2,
        .ud                = &h2,
        .cache_cap         = 4u,
        .revalidate_on_hit = true,
    });
    CHECK(ig_resource_resolve(h2.reqs[0], dup_str("V1"), swr_free_str, &h2) && ig_async_drain(ctx) == 1u,
          "swr tab 10 resolved");
    ig_set(ctx, h2.tab_sig, 11);
    CHECK(ig_resource_resolve(h2.reqs[1], dup_str("B1"), swr_free_str, &h2) && ig_async_drain(ctx) == 1u,
          "swr tab 11 resolved");
    ig_set(ctx, h2.tab_sig, 10);
    CHECK(ig_resource_state(ctx, res2) == IG_RES_REFRESHING &&
          strcmp((const char *)ig_resource_data(ctx, res2), "V1") == 0 &&
          h2.fetch_count == 3u,
          "revalidate_on_hit serves cached V1 immediately in REFRESHING while refetching silently");

    ig_ctx_destroy(ctx);
    CHECK(h2.free_count == 2u, "ctx destroy freed swr2 cache cleanly");
}

/* ==================== 8. Hot-Slab Size Invariants ==================== */

static void test_hot_slab_sizes(void) {
    CHECK(sizeof(ig_layout_hot_t) == 64u, "sizeof(ig_layout_hot_t) == 64 B");
    CHECK(sizeof(ig_style_hot_t) == 40u, "sizeof(ig_style_hot_t) == 40 B");
}

int main(void) {
    test_action_drop_while_pending();
    test_action_supersede_latest();
    test_action_optimistic_rollback_and_lease();
    test_resource_view_and_debounce();
    test_textfield_debounce();
    test_scope_dispose_mid_flight();
    test_textfield_flush_reentrancy_and_cmenu();
    test_resource_refresh_error_and_stale_debounce();
    test_action_button_signals_lease_reopen_and_uaf();
    test_resource_keyed_swr_cache_and_shimmer();
    test_hot_slab_sizes();

    printf("test_v5_m5_async_ui: %u passed, %u failed\n", g_pass, g_fail);
    return g_fail == 0u ? 0 : 1;
}
