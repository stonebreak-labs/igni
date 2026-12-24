#ifdef IG_TEST_LINUX_OS
#define _POSIX_C_SOURCE 200809L
#include <igni/igni.h>
#include <igni/backends/wayland/ig_wayland.h>
#include "../src/backends/wayland/ig_linux_os.h"
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#else
#include <igni/igni.h>
#endif

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) \
    do { \
        if (cond) { g_pass++; } \
        else { g_fail++; fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); } \
    } while (0)

/* ==================== Mock Backend for Pure-Core OS Plumbing Tests ==================== */

typedef struct {
    bool                 allow_dialogs;
    bool                 cancel_next_dialog;
    uint32_t             open_calls;
    uint32_t             save_calls;
    char                 last_title[128];
    char                 last_default_name[128];
    bool                 last_multi;

    ig_win_decoration_t  dec_mode;
    uint32_t             win_state;
    uint32_t             move_calls;
    uint32_t             resize_calls;
    ig_win_resize_edge_t last_resize_edge;
    uint32_t             minimize_calls;
    uint32_t             close_calls;

    uint32_t             notify_calls;
    char                 last_notify_title[128];
    char                 last_notify_body[256];
    char                 last_notify_tag[64];
    ig_notify_urgency_t  last_notify_urgency;

    bool                 tray_alive;
    uint32_t             tray_updates;
    char                 tray_tooltip[128];
    uint32_t             tray_item_count;
    ig_tray_cb           tray_cb;
    void                *tray_ud;
    ig_ctx_t            *ctx;

    char                 open_url_last[256];
    uint32_t             open_url_calls;

    char                *prefs_blob;
    size_t               prefs_blob_len;
    char                 prefs_app_id[65];
    uint32_t             prefs_save_calls;
} mock_os_t;

static bool mock_file_open(void *ud, ig_win_t win, const ig_file_dialog_opts_t *opts,
                           ig_file_dialog_cb cb, void *cb_ud) {
    (void)win;
    mock_os_t *m = (mock_os_t *)ud;
    if (!m->allow_dialogs) return false;
    m->open_calls++;
    snprintf(m->last_title, sizeof(m->last_title), "%s",
             (opts && opts->title) ? opts->title : "");
    m->last_multi = opts ? opts->multi_select : false;

    if (m->cancel_next_dialog) {
        m->cancel_next_dialog = false;
        ig_file_dialog_result_t r = { .cancelled = true, .paths = NULL, .count = 0u };
        cb(m->ctx, &r, cb_ud);
        return true;
    }
    static const char *const k_paths[2] = { "/tmp/alpha.c", "/tmp/beta with space.h" };
    ig_file_dialog_result_t r = {
        .cancelled = false,
        .paths     = k_paths,
        .count     = m->last_multi ? 2u : 1u,
    };
    cb(m->ctx, &r, cb_ud);
    return true;
}

static bool mock_file_save(void *ud, ig_win_t win, const ig_file_dialog_opts_t *opts,
                           ig_file_dialog_cb cb, void *cb_ud) {
    (void)win;
    mock_os_t *m = (mock_os_t *)ud;
    if (!m->allow_dialogs) return false;
    m->save_calls++;
    snprintf(m->last_title, sizeof(m->last_title), "%s",
             (opts && opts->title) ? opts->title : "");
    snprintf(m->last_default_name, sizeof(m->last_default_name), "%s",
             (opts && opts->default_name) ? opts->default_name : "");

    static const char *const k_save[1] = { "/tmp/exported.txt" };
    ig_file_dialog_result_t r = { .cancelled = false, .paths = k_save, .count = 1u };
    cb(m->ctx, &r, cb_ud);
    return true;
}

static bool mock_win_set_dec(void *ud, ig_win_t win, ig_win_decoration_t mode) {
    (void)win;
    mock_os_t *m = (mock_os_t *)ud;
    m->dec_mode = mode;
    if (mode == IG_WIN_DECORATION_SSD || mode == IG_WIN_DECORATION_AUTO) {
        m->win_state |= IG_WIN_STATE_HAS_SSD;
    } else {
        m->win_state &= ~IG_WIN_STATE_HAS_SSD;
    }
    return true;
}

static bool mock_win_begin_move(void *ud, ig_win_t win) {
    (void)win;
    ((mock_os_t *)ud)->move_calls++;
    return true;
}

static bool mock_win_begin_resize(void *ud, ig_win_t win, ig_win_resize_edge_t edge) {
    (void)win;
    mock_os_t *m = (mock_os_t *)ud;
    m->resize_calls++;
    m->last_resize_edge = edge;
    return true;
}

static bool mock_win_minimize(void *ud, ig_win_t win) {
    (void)win;
    ((mock_os_t *)ud)->minimize_calls++;
    return true;
}

static bool mock_win_set_maximized(void *ud, ig_win_t win, bool maxd) {
    (void)win;
    mock_os_t *m = (mock_os_t *)ud;
    if (maxd) m->win_state |= IG_WIN_STATE_MAXIMIZED;
    else      m->win_state &= ~IG_WIN_STATE_MAXIMIZED;
    return true;
}

static bool mock_win_set_fullscreen(void *ud, ig_win_t win, bool full) {
    (void)win;
    mock_os_t *m = (mock_os_t *)ud;
    if (full) m->win_state |= IG_WIN_STATE_FULLSCREEN;
    else      m->win_state &= ~IG_WIN_STATE_FULLSCREEN;
    return true;
}

static bool mock_win_request_close(void *ud, ig_win_t win) {
    (void)win;
    mock_os_t *m = (mock_os_t *)ud;
    m->close_calls++;
    m->win_state |= IG_WIN_STATE_CLOSE_REQ;
    return true;
}

static uint32_t mock_win_get_state(void *ud, ig_win_t win) {
    (void)win;
    return ((mock_os_t *)ud)->win_state;
}

static bool mock_notify(void *ud, const ig_notify_desc_t *desc) {
    mock_os_t *m = (mock_os_t *)ud;
    m->notify_calls++;
    snprintf(m->last_notify_title, sizeof(m->last_notify_title), "%s", desc->title ? desc->title : "");
    snprintf(m->last_notify_body, sizeof(m->last_notify_body), "%s", desc->body ? desc->body : "");
    snprintf(m->last_notify_tag, sizeof(m->last_notify_tag), "%s", desc->tag ? desc->tag : "");
    m->last_notify_urgency = desc->urgency;
    return true;
}

static ig_tray_t mock_tray_create(void *ud, const ig_tray_desc_t *desc) {
    mock_os_t *m = (mock_os_t *)ud;
    m->tray_alive = true;
    snprintf(m->tray_tooltip, sizeof(m->tray_tooltip), "%s", desc->tooltip ? desc->tooltip : "");
    m->tray_item_count = desc->item_count;
    m->tray_cb = desc->on_activate;
    m->tray_ud = desc->ud;
    ig_tray_t h = { 1u };
    return h;
}

static bool mock_tray_update(void *ud, ig_tray_t tray, const ig_tray_desc_t *desc) {
    mock_os_t *m = (mock_os_t *)ud;
    if (!m->tray_alive || tray.raw != 1u) return false;
    m->tray_updates++;
    snprintf(m->tray_tooltip, sizeof(m->tray_tooltip), "%s", desc->tooltip ? desc->tooltip : "");
    m->tray_item_count = desc->item_count;
    return true;
}

static void mock_tray_destroy(void *ud, ig_tray_t tray) {
    mock_os_t *m = (mock_os_t *)ud;
    if (tray.raw == 1u) m->tray_alive = false;
}

static bool mock_open_url(void *ud, const char *url) {
    mock_os_t *m = (mock_os_t *)ud;
    m->open_url_calls++;
    snprintf(m->open_url_last, sizeof(m->open_url_last), "%s", url ? url : "");
    return true;
}

static bool mock_prefs_load(void *ud, const char *app_id, ig_str_buf_t *out) {
    mock_os_t *m = (mock_os_t *)ud;
    snprintf(m->prefs_app_id, sizeof(m->prefs_app_id), "%s", app_id ? app_id : "");
    if (!m->prefs_blob || m->prefs_blob_len == 0u) return false;
    return ig_str_buf_set(out, m->prefs_blob, m->prefs_blob_len);
}

static bool mock_prefs_save(void *ud, const char *app_id, const char *data, size_t len) {
    mock_os_t *m = (mock_os_t *)ud;
    snprintf(m->prefs_app_id, sizeof(m->prefs_app_id), "%s", app_id ? app_id : "");
    free(m->prefs_blob);
    m->prefs_blob = (char *)malloc(len + 1u);
    if (!m->prefs_blob) return false;
    if (len > 0u) memcpy(m->prefs_blob, data, len);
    m->prefs_blob[len] = '\0';
    m->prefs_blob_len = len;
    m->prefs_save_calls++;
    return true;
}

/* ==================== Test 1: Null Backend & Capability Safety ==================== */

static void dummy_dialog_cb(ig_ctx_t *ctx, const ig_file_dialog_result_t *res, void *ud) {
    (void)ctx; (void)res; (void)ud;
}

static void test_null_backend_safety(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    CHECK(ctx != NULL, "ctx created");
    ig_win_t win = ig_win_create(ctx, "NoBackend", 640.0f, 480.0f, 1.0f);
    CHECK(ig_win_is_alive(ctx, win), "window alive");

    CHECK(ig_os_capabilities(NULL) == 0u, "capabilities(NULL) == 0");
    CHECK(ig_os_capabilities(ctx) == 0u, "capabilities(no backend) == 0");

    CHECK(!ig_os_file_open(ctx, win, NULL, dummy_dialog_cb, NULL), "file_open returns false without backend");
    CHECK(!ig_os_file_save(ctx, win, NULL, dummy_dialog_cb, NULL), "file_save returns false without backend");
    CHECK(!ig_os_file_open(ctx, win, NULL, NULL, NULL), "file_open rejects NULL callback");

    ig_notify_desc_t nd = { .title = "Hi", .body = "World" };
    CHECK(!ig_os_notify(ctx, &nd), "notify returns false without backend");
    CHECK(!ig_os_notify(ctx, NULL), "notify rejects NULL desc");

    ig_tray_desc_t td = { .id = "test", .title = "Test" };
    ig_tray_t tr = ig_os_tray_create(ctx, &td);
    CHECK(ig_tray_is_null(tr), "tray_create returns IG_TRAY_NULL without backend");
    CHECK(!ig_os_tray_update(ctx, tr, &td), "tray_update returns false for null tray");
    ig_os_tray_destroy(ctx, tr);

    CHECK(!ig_win_set_decoration(ctx, win, IG_WIN_DECORATION_CSD), "set_decoration returns false without backend");
    CHECK(ig_win_get_decoration(ctx, win) == IG_WIN_DECORATION_CSD, "core remembers requested decoration mode");
    CHECK(!ig_win_begin_move(ctx, win), "begin_move false without backend");
    CHECK(!ig_win_begin_resize(ctx, win, IG_WIN_RESIZE_BOTTOM_RIGHT), "begin_resize false without backend");
    CHECK(!ig_win_minimize(ctx, win), "minimize false without backend");
    CHECK(!ig_win_toggle_maximize(ctx, win), "toggle_maximize false without backend");
    CHECK(!ig_win_set_fullscreen(ctx, win, true), "set_fullscreen false without backend");
    CHECK(!ig_win_request_close(ctx, win), "request_close false without backend");
    CHECK(!ig_win_is_maximized(ctx, win), "is_maximized false initially");
    CHECK(!ig_win_is_fullscreen(ctx, win), "is_fullscreen false initially");
    CHECK(!ig_win_has_ssd(ctx, win), "has_ssd false initially");

    /* Backend state sync works even in core-only mode */
    ig_win_sync_os_state(ctx, win, IG_WIN_STATE_MAXIMIZED | IG_WIN_STATE_HAS_SSD);
    CHECK(ig_win_is_maximized(ctx, win), "sync_os_state sets maximized");
    CHECK(ig_win_has_ssd(ctx, win), "sync_os_state sets has_ssd");
    CHECK(!ig_win_is_fullscreen(ctx, win), "sync_os_state keeps fullscreen false");

    /* Prefs work in-memory without backend; flush returns false cleanly */
    ig_prefs_t *p = ig_prefs_open(ctx, "test.app");
    CHECK(p != NULL, "prefs_open succeeds without backend");
    CHECK(ig_prefs_set_i32(p, "count", 7), "prefs_set_i32 works in memory");
    CHECK(ig_prefs_get_i32(p, "count", 0) == 7, "prefs_get_i32 reads in memory");
    CHECK(!ig_prefs_flush(p), "prefs_flush returns false without backend");
    ig_prefs_close(p);

    CHECK(!ig_os_open_url(ctx, "https://igni.stonebreak.dev/"), "open_url false without backend");
    ig_ctx_destroy(ctx);
}

/* ==================== Test 2: Prefs Full Roundtrip & Edge Cases ==================== */

static void test_prefs_core_roundtrip(void) {
    char clean[65];
    CHECK(ig_prefs_sanitize_app_id("../../etc/passwd", clean, sizeof(clean)) &&
          strcmp(clean, "etcpasswd") == 0, "sanitize strips traversal and slashes");
    CHECK(ig_prefs_sanitize_app_id("...hidden.app.", clean, sizeof(clean)) &&
          strcmp(clean, "hidden.app") == 0, "sanitize strips leading/trailing dots");
    CHECK(ig_prefs_sanitize_app_id("", clean, sizeof(clean)) &&
          strcmp(clean, "igni") == 0, "sanitize falls back to igni");
    CHECK(ig_prefs_sanitize_app_id("com.stonebreak.notes-1", clean, sizeof(clean)) &&
          strcmp(clean, "com.stonebreak.notes-1") == 0, "sanitize preserves valid app_id");

    ig_ctx_t *ctx = ig_ctx_create();
    mock_os_t m;
    memset(&m, 0, sizeof(m));
    m.ctx = ctx;

    ig_backend_vtable_t vt;
    memset(&vt, 0, sizeof(vt));
    vt.name       = "mock";
    vt.ud         = &m;
    vt.prefs_load = mock_prefs_load;
    vt.prefs_save = mock_prefs_save;
    ig_ctx_set_backend(ctx, &vt);

    ig_prefs_t *p = ig_prefs_open(ctx, "com.stonebreak.test");
    CHECK(p != NULL, "prefs opened");
    CHECK(ig_prefs_count(p) == 0u, "empty prefs count is 0");

    /* Special characters: newlines, CR, tabs, backslashes, equals, quotes, UTF-8 */
    const char *tricky = "line1\nline2\r\n\tpath=C:\\Users\\Stone\\caf\xC3\xA9 \"hi\"";
    CHECK(ig_prefs_set_str(p, "note", tricky), "set tricky str");
    CHECK(ig_prefs_set_str(p, "empty", ""), "set empty str");
    CHECK(ig_prefs_set_i32(p, "zero", 0), "set i32 0");
    CHECK(ig_prefs_set_i32(p, "neg", -42123), "set negative i32");
    CHECK(ig_prefs_set_i32(p, "imax", 2147483647), "set INT32_MAX");
    CHECK(ig_prefs_set_i32(p, "imin", -2147483647 - 1), "set INT32_MIN");
    CHECK(ig_prefs_set_f32(p, "pi", 3.141593f), "set pi f32");
    CHECK(ig_prefs_set_f32(p, "negf", -0.0025f), "set negative f32");
    CHECK(ig_prefs_set_f32(p, "tiny", 1.25e-8f), "set scientific tiny f32");
    CHECK(!ig_prefs_set_f32(p, "nan_key", 0.0f / 0.0f), "reject NaN f32");
    CHECK(ig_prefs_set_bool(p, "dark", true), "set bool true");
    CHECK(ig_prefs_set_bool(p, "compact", false), "set bool false");

    /* Invalid keys rejected */
    CHECK(!ig_prefs_set_str(p, "", "x"), "reject empty key");
    CHECK(!ig_prefs_set_str(p, "bad=key", "x"), "reject '=' in key");
    CHECK(!ig_prefs_set_str(p, "bad\nkey", "x"), "reject newline in key");

    /* Overwrite key */
    CHECK(ig_prefs_set_i32(p, "neg", -99), "overwrite existing key");
    CHECK(ig_prefs_flush(p), "flush to mock backend");
    CHECK(m.prefs_save_calls == 1u, "mock prefs_save called once");
    ig_prefs_close(p);

    /* Reopen and verify exact roundtrip */
    ig_prefs_t *p2 = ig_prefs_open(ctx, "com.stonebreak.test");
    CHECK(p2 != NULL, "reopened prefs");
    CHECK(strcmp(ig_prefs_get_str(p2, "note", ""), tricky) == 0, "tricky str roundtripped losslessly");
    CHECK(strcmp(ig_prefs_get_str(p2, "empty", "fallback"), "") == 0, "empty str roundtripped");
    CHECK(ig_prefs_get_i32(p2, "zero", 99) == 0, "i32 0 roundtripped");
    CHECK(ig_prefs_get_i32(p2, "neg", 0) == -99, "overwritten i32 roundtripped");
    CHECK(ig_prefs_get_i32(p2, "imax", 0) == 2147483647, "INT32_MAX roundtripped");
    CHECK(ig_prefs_get_i32(p2, "imin", 0) == (-2147483647 - 1), "INT32_MIN roundtripped");
    CHECK(fabsf(ig_prefs_get_f32(p2, "pi", 0.0f) - 3.141593f) < 1e-5f, "pi f32 roundtripped");
    CHECK(fabsf(ig_prefs_get_f32(p2, "negf", 0.0f) - (-0.0025f)) < 1e-6f, "negative f32 roundtripped");
    CHECK(fabsf(ig_prefs_get_f32(p2, "tiny", 0.0f) - 1.25e-8f) < 1e-11f, "scientific f32 roundtripped");
    CHECK(ig_prefs_get_bool(p2, "dark", false) == true, "bool true roundtripped");
    CHECK(ig_prefs_get_bool(p2, "compact", true) == false, "bool false roundtripped");
    CHECK(ig_prefs_get_i32(p2, "note", 777) == 777, "non-numeric str falls back cleanly for i32");
    CHECK(ig_prefs_get_bool(p2, "note", true) == true, "non-bool str falls back cleanly for bool");

    /* Remove + flush + reopen */
    CHECK(ig_prefs_has(p2, "dark"), "has('dark') true");
    CHECK(ig_prefs_remove(p2, "dark"), "remove('dark') returns true");
    CHECK(!ig_prefs_has(p2, "dark"), "has('dark') false after remove");
    CHECK(!ig_prefs_remove(p2, "dark"), "remove missing key returns false");
    CHECK(ig_prefs_flush(p2), "flush after remove");
    ig_prefs_close(p2);

    ig_prefs_t *p3 = ig_prefs_open(ctx, "com.stonebreak.test");
    CHECK(!ig_prefs_has(p3, "dark"), "removed key stays gone after reload");
    CHECK(ig_prefs_has(p3, "note"), "other keys preserved after remove");
    ig_prefs_clear(p3);
    CHECK(ig_prefs_count(p3) == 0u, "clear resets count to 0");
    ig_prefs_close(p3);

    free(m.prefs_blob);
    ig_ctx_destroy(ctx);
}

/* ==================== Test 3: text/uri-list Parsing & IG_EV_FILE_DROP Dispatch ==================== */

typedef struct {
    int  order_idx;
    char trace[8][16];
    uint32_t drop_count;
    char first_path[128];
    char second_path[128];
    float local_x;
    float local_y;
    bool stop_at_target;
} drop_spy_t;

static void on_drop_capture(ig_ev_t *ev, void *ud) {
    drop_spy_t *s = (drop_spy_t *)ud;
    if (s->order_idx < 8) snprintf(s->trace[s->order_idx++], 16u, "capture");
    (void)ev;
}

static void on_drop_target(ig_ev_t *ev, void *ud) {
    drop_spy_t *s = (drop_spy_t *)ud;
    if (s->order_idx < 8) snprintf(s->trace[s->order_idx++], 16u, "target");
    if (ev->file_drop) {
        s->drop_count = ev->file_drop->count;
        if (ev->file_drop->count > 0u) snprintf(s->first_path, sizeof(s->first_path), "%s", ev->file_drop->paths[0]);
        if (ev->file_drop->count > 1u) snprintf(s->second_path, sizeof(s->second_path), "%s", ev->file_drop->paths[1]);
    }
    s->local_x = ev->local_x;
    s->local_y = ev->local_y;
    ev->drop_accepted = true;
    if (s->stop_at_target) ev->stop_propagation = true;
}

static void on_drop_bubble(ig_ev_t *ev, void *ud) {
    drop_spy_t *s = (drop_spy_t *)ud;
    if (s->order_idx < 8) snprintf(s->trace[s->order_idx++], 16u, "bubble");
    (void)ev;
}

static void test_file_drop_and_uri_list(void) {
    const char *raw_uri_list =
        "# Comment line to ignore\r\n"
        "\r\n"
        "file:///path/with%20space.txt\r\n"
        "file://localhost/tmp/a%23b%25c.c\n"
        "https://example.com/ignored.png\r\n"
        "file://remote-host/etc/passwd\r\n"
        "file:///bad/nul%00inject.txt\r\n"
        "file:///utf8/caf%C3%A9.md\n";

    char **paths = NULL;
    uint32_t count = ig_uri_list_parse(raw_uri_list, strlen(raw_uri_list), &paths, NULL);
    CHECK(count == 3u, "uri-list parsed exactly 3 valid local file:// URIs");
    CHECK(count >= 1u && strcmp(paths[0], "/path/with space.txt") == 0,
          "decoded %20 space in path[0]");
    CHECK(count >= 2u && strcmp(paths[1], "/tmp/a#b%c.c") == 0,
          "decoded file://localhost and %23/%25 in path[1]");
    CHECK(count >= 3u && strcmp(paths[2], "/utf8/caf\xC3\xA9.md") == 0,
          "decoded UTF-8 percent-encoded bytes in path[2]");

    /* Build retained scene graph and dispatch IG_EV_FILE_DROP */
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "DropWin", 800.0f, 600.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_node_t container = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t lc = ig_layout_in_default();
    lc.pos = IG_POS_ABSOLUTE;
    lc.inset_x = ig_px(40.0f);
    lc.inset_y = ig_px(50.0f);
    lc.width = ig_px(400.0f);
    lc.height = ig_px(300.0f);
    ig_node_set_layout(ctx, container, &lc);
    ig_node_append(ctx, root, container);

    ig_node_t zone = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t lz = ig_layout_in_default();
    lz.pos = IG_POS_ABSOLUTE;
    lz.inset_x = ig_px(20.0f);
    lz.inset_y = ig_px(30.0f);
    lz.width = ig_px(200.0f);
    lz.height = ig_px(120.0f);
    ig_node_set_layout(ctx, zone, &lz);
    ig_node_append(ctx, container, zone);

    (void)ig_layout_solve(ctx, win);

    drop_spy_t spy;
    memset(&spy, 0, sizeof(spy));
    ig_node_on(ctx, container, IG_EV_FILE_DROP, true, on_drop_capture, &spy);
    ig_os_on_file_drop(ctx, zone, on_drop_target, &spy);
    ig_node_on(ctx, container, IG_EV_FILE_DROP, false, on_drop_bubble, &spy);

    /* Drop inside zone: container is at (40,50), zone is at (60,80)..(260,200) */
    bool accepted = ig_input_file_drop(ctx, win, 100.0f, 110.0f,
                                       (const char *const *)paths, count, 1234u);
    CHECK(accepted, "ig_input_file_drop returns true when drop_accepted");
    CHECK(spy.order_idx == 3 &&
          strcmp(spy.trace[0], "capture") == 0 &&
          strcmp(spy.trace[1], "target") == 0 &&
          strcmp(spy.trace[2], "bubble") == 0,
          "IG_EV_FILE_DROP routes Capture -> Target -> Bubble");
    CHECK(spy.drop_count == 3u, "target saw all 3 dropped files");
    CHECK(strcmp(spy.first_path, "/path/with space.txt") == 0, "target received decoded path[0]");
    CHECK(strcmp(spy.second_path, "/tmp/a#b%c.c") == 0, "target received decoded path[1]");
    CHECK(fabsf(spy.local_x - 40.0f) < 0.5f && fabsf(spy.local_y - 30.0f) < 0.5f,
          "local drop coordinates computed relative to hit target");

    /* Verify stop_propagation blocks bubble */
    memset(&spy, 0, sizeof(spy));
    spy.stop_at_target = true;
    accepted = ig_input_file_drop(ctx, win, 100.0f, 110.0f,
                                  (const char *const *)paths, count, 1235u);
    CHECK(accepted && spy.order_idx == 2 &&
          strcmp(spy.trace[0], "capture") == 0 && strcmp(spy.trace[1], "target") == 0,
          "stop_propagation halts bubble phase");

    ig_uri_list_free(paths, count, NULL);
    ig_ctx_destroy(ctx);
}

/* ==================== Test 4: Mock Backend Dialogs, Chrome, Notify, Tray, URL ==================== */

typedef struct {
    uint32_t calls;
    bool     cancelled;
    uint32_t count;
    char     first[128];
} dialog_spy_t;

static void on_dialog_done(ig_ctx_t *ctx, const ig_file_dialog_result_t *res, void *ud) {
    (void)ctx;
    dialog_spy_t *s = (dialog_spy_t *)ud;
    s->calls++;
    s->cancelled = res->cancelled;
    s->count = res->count;
    if (res->paths && res->count > 0u) snprintf(s->first, sizeof(s->first), "%s", res->paths[0]);
    else s->first[0] = '\0';
}

typedef struct {
    uint32_t calls;
    uint32_t last_item_id;
} tray_spy_t;

static void on_tray_act(ig_ctx_t *ctx, ig_tray_t tray, uint32_t item_id, void *ud) {
    (void)ctx; (void)tray;
    tray_spy_t *s = (tray_spy_t *)ud;
    s->calls++;
    s->last_item_id = item_id;
}

static void test_mock_backend_services(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    mock_os_t m;
    memset(&m, 0, sizeof(m));
    m.ctx = ctx;
    m.allow_dialogs = true;

    ig_backend_vtable_t vt;
    memset(&vt, 0, sizeof(vt));
    vt.name               = "mock-full";
    vt.ud                 = &m;
    vt.file_open          = mock_file_open;
    vt.file_save          = mock_file_save;
    vt.win_set_decoration = mock_win_set_dec;
    vt.win_begin_move     = mock_win_begin_move;
    vt.win_begin_resize   = mock_win_begin_resize;
    vt.win_minimize       = mock_win_minimize;
    vt.win_set_maximized  = mock_win_set_maximized;
    vt.win_set_fullscreen = mock_win_set_fullscreen;
    vt.win_request_close  = mock_win_request_close;
    vt.win_get_state      = mock_win_get_state;
    vt.os_notify          = mock_notify;
    vt.tray_create        = mock_tray_create;
    vt.tray_update        = mock_tray_update;
    vt.tray_destroy       = mock_tray_destroy;
    vt.open_url           = mock_open_url;
    vt.prefs_load         = mock_prefs_load;
    vt.prefs_save         = mock_prefs_save;
    ig_ctx_set_backend(ctx, &vt);

    uint32_t caps = ig_os_capabilities(ctx);
    CHECK((caps & IG_OS_CAP_FILE_DIALOG) != 0u &&
          (caps & IG_OS_CAP_WIN_CHROME) != 0u &&
          (caps & IG_OS_CAP_NOTIFY) != 0u &&
          (caps & IG_OS_CAP_TRAY) != 0u &&
          (caps & IG_OS_CAP_PREFS) != 0u &&
          (caps & IG_OS_CAP_OPEN_URL) != 0u,
          "capabilities reports all wired OS services");

    ig_win_t win = ig_win_create(ctx, "MockWin", 800.0f, 600.0f, 1.0f);

    /* File open (multi-select) + cancel + save */
    ig_file_filter_t flt = { .label = "C Sources", .extensions = "c,h" };
    ig_file_dialog_opts_t oopts = {
        .title = "Open C File", .filters = &flt, .filter_count = 1u, .multi_select = true
    };
    dialog_spy_t dspy;
    memset(&dspy, 0, sizeof(dspy));
    CHECK(ig_os_file_open(ctx, win, &oopts, on_dialog_done, &dspy), "file_open dispatched");
    CHECK(dspy.calls == 1u && !dspy.cancelled && dspy.count == 2u &&
          strcmp(dspy.first, "/tmp/alpha.c") == 0, "file_open multi-select delivered paths");

    m.cancel_next_dialog = true;
    CHECK(ig_os_file_open(ctx, win, &oopts, on_dialog_done, &dspy), "file_open cancel dispatched");
    CHECK(dspy.calls == 2u && dspy.cancelled && dspy.count == 0u, "file_open cancellation reported cleanly");

    ig_file_dialog_opts_t sopts = { .title = "Save Export", .default_name = "out.txt" };
    CHECK(ig_os_file_save(ctx, win, &sopts, on_dialog_done, &dspy), "file_save dispatched");
    CHECK(dspy.calls == 3u && !dspy.cancelled && strcmp(m.last_default_name, "out.txt") == 0 &&
          strcmp(dspy.first, "/tmp/exported.txt") == 0, "file_save delivered path");

    /* Window SSD/CSD decoration & chrome actions */
    CHECK(ig_win_set_decoration(ctx, win, IG_WIN_DECORATION_SSD), "set SSD");
    CHECK(ig_win_has_ssd(ctx, win), "has_ssd true for SSD");
    CHECK(ig_win_set_decoration(ctx, win, IG_WIN_DECORATION_FRAMELESS), "set FRAMELESS");
    CHECK(!ig_win_has_ssd(ctx, win), "has_ssd false for FRAMELESS");
    CHECK(ig_win_get_decoration(ctx, win) == IG_WIN_DECORATION_FRAMELESS, "get_decoration matches");

    CHECK(ig_win_begin_move(ctx, win) && m.move_calls == 1u, "begin_move invoked");
    CHECK(!ig_win_begin_resize(ctx, win, IG_WIN_RESIZE_NONE), "begin_resize rejects NONE");
    CHECK(ig_win_begin_resize(ctx, win, IG_WIN_RESIZE_BOTTOM_RIGHT) &&
          m.resize_calls == 1u && m.last_resize_edge == IG_WIN_RESIZE_BOTTOM_RIGHT,
          "begin_resize invoked with BOTTOM_RIGHT");
    CHECK(ig_win_minimize(ctx, win) && m.minimize_calls == 1u, "minimize invoked");
    CHECK(ig_win_toggle_maximize(ctx, win) && ig_win_is_maximized(ctx, win), "toggle_maximize -> true");
    CHECK(ig_win_toggle_maximize(ctx, win) && !ig_win_is_maximized(ctx, win), "toggle_maximize -> false");
    CHECK(ig_win_set_fullscreen(ctx, win, true) && ig_win_is_fullscreen(ctx, win), "fullscreen -> true");
    CHECK(ig_win_set_fullscreen(ctx, win, false) && !ig_win_is_fullscreen(ctx, win), "fullscreen -> false");
    CHECK(ig_win_request_close(ctx, win) && m.close_calls == 1u, "request_close invoked");

    /* Notifications */
    ig_notify_desc_t nd = {
        .title = "Build Succeeded",
        .body = "0 errors, 0 warnings",
        .tag = "build-status",
        .urgency = IG_NOTIFY_NORMAL,
        .timeout_ms = 3000,
    };
    CHECK(ig_os_notify(ctx, &nd) && m.notify_calls == 1u &&
          strcmp(m.last_notify_title, "Build Succeeded") == 0 &&
          strcmp(m.last_notify_tag, "build-status") == 0,
          "os_notify forwarded title/body/tag/urgency");
    ig_notify_desc_t bad_nd = { .title = "" };
    CHECK(!ig_os_notify(ctx, &bad_nd), "os_notify rejects empty title");

    /* System Tray */
    uint8_t icon_px[16] = { 255, 0, 128, 255, 0, 255, 128, 255, 0, 128, 255, 255, 255, 255, 255, 255 };
    ig_tray_item_t items[3] = {
        { .id = 10u, .label = "Show Window" },
        { .separator = true },
        { .id = 20u, .label = "Quit" },
    };
    tray_spy_t tspy = { 0u, 0u };
    ig_tray_desc_t td = {
        .id = "com.stonebreak.app",
        .title = "Igni",
        .tooltip = "Running",
        .icon_rgba = icon_px,
        .icon_w = 2u,
        .icon_h = 2u,
        .items = items,
        .item_count = 3u,
        .on_activate = on_tray_act,
        .ud = &tspy,
    };
    ig_tray_t tr = ig_os_tray_create(ctx, &td);
    CHECK(!ig_tray_is_null(tr) && m.tray_alive && m.tray_item_count == 3u, "tray created");
    td.tooltip = "Paused";
    CHECK(ig_os_tray_update(ctx, tr, &td) && m.tray_updates == 1u &&
          strcmp(m.tray_tooltip, "Paused") == 0, "tray updated");
    m.tray_cb(ctx, tr, 20u, m.tray_ud);
    CHECK(tspy.calls == 1u && tspy.last_item_id == 20u, "tray menu item callback fired");
    ig_os_tray_destroy(ctx, tr);
    CHECK(!m.tray_alive, "tray destroyed");

    /* External URL Open strict scheme validation */
    CHECK(ig_os_open_url(ctx, "https://igni.stonebreak.dev/docs"), "allows https://");
    CHECK(ig_os_open_url(ctx, "http://example.com/"), "allows http://");
    CHECK(ig_os_open_url(ctx, "mailto:hello@stonebreak.dev"), "allows mailto:");
    CHECK(m.open_url_calls == 3u, "valid schemes reached backend");
    CHECK(!ig_os_open_url(ctx, "javascript:alert(1)"), "rejects javascript:");
    CHECK(!ig_os_open_url(ctx, "file:///etc/passwd"), "rejects file://");
    CHECK(!ig_os_open_url(ctx, "data:text/html,hi"), "rejects data:");
    CHECK(!ig_os_open_url(ctx, "#/studio"), "ig_os_open_url rejects fragment-only href");
    CHECK(!ig_os_open_url(ctx, "/local/path"), "ig_os_open_url rejects relative path");
    CHECK(m.open_url_calls == 3u, "rejected URLs never reached backend");

    ig_ctx_destroy(ctx);
}

#ifdef IG_TEST_LINUX_OS
/* ==================== Test 5: Real Linux XDG_CONFIG_HOME Atomic Prefs ==================== */

static void test_linux_xdg_prefs_only(void) {
    char tmp_xdg[128];
    snprintf(tmp_xdg, sizeof(tmp_xdg), "/tmp/ig_os_prefs_test_%u", (unsigned)getpid());
    (void)mkdir(tmp_xdg, 0700);
    const char *prev_xdg = getenv("XDG_CONFIG_HOME");
    char saved_xdg[512] = "";
    if (prev_xdg) snprintf(saved_xdg, sizeof(saved_xdg), "%s", prev_xdg);
    setenv("XDG_CONFIG_HOME", tmp_xdg, 1);

    ig_ctx_t *ctx = ig_ctx_create();
    ig_backend_vtable_t vt;
    memset(&vt, 0, sizeof(vt));
    vt.name       = "linux-prefs-only";
    vt.prefs_load = ig_linux_os_prefs_load;
    vt.prefs_save = ig_linux_os_prefs_save;
    ig_ctx_set_backend(ctx, &vt);

    /* Real atomic XDG_CONFIG_HOME prefs write -> inspect file -> reload -> remove */
    ig_prefs_t *p = ig_prefs_open(ctx, "com.stonebreak.os-test");
    CHECK(p != NULL, "Linux prefs opened");
    const char *multi_line = "Alpha\nBeta=Gamma\\Delta\tEnd";
    CHECK(ig_prefs_set_str(p, "greeting", multi_line), "set multiline str");
    CHECK(ig_prefs_set_i32(p, "port", 8080), "set i32 8080");
    CHECK(ig_prefs_set_f32(p, "zoom", 1.25f), "set f32 1.25");
    CHECK(ig_prefs_set_bool(p, "autosave", true), "set bool true");
    CHECK(ig_prefs_flush(p), "atomic XDG prefs_flush succeeded");
    ig_prefs_close(p);

    char expected_file[256];
    snprintf(expected_file, sizeof(expected_file), "%s/com.stonebreak.os-test/prefs.ini", tmp_xdg);
    struct stat st;
    CHECK(stat(expected_file, &st) == 0 && st.st_size > 0, "prefs.ini persisted atomically on disk");
    CHECK((st.st_mode & 0777) == 0600, "prefs.ini created with private 0600 permissions");

    /* Ensure zero leftover .tmp files in directory */
    char app_dir[224];
    snprintf(app_dir, sizeof(app_dir), "%s/com.stonebreak.os-test", tmp_xdg);
    DIR *dp = opendir(app_dir);
    uint32_t tmp_leftovers = 0u;
    if (dp) {
        struct dirent *de;
        while ((de = readdir(dp)) != NULL) {
            if (strncmp(de->d_name, ".prefs.ini.tmp", 14u) == 0) tmp_leftovers++;
        }
        closedir(dp);
    }
    CHECK(tmp_leftovers == 0u, "no leftover atomic temp files after rename");

    /* Reopen and verify all types */
    ig_prefs_t *p2 = ig_prefs_open(ctx, "com.stonebreak.os-test");
    CHECK(p2 != NULL, "reopened Linux prefs from disk");
    CHECK(strcmp(ig_prefs_get_str(p2, "greeting", ""), multi_line) == 0, "multiline str persisted");
    CHECK(ig_prefs_get_i32(p2, "port", 0) == 8080, "i32 persisted");
    CHECK(fabsf(ig_prefs_get_f32(p2, "zoom", 0.0f) - 1.25f) < 1e-5f, "f32 persisted");
    CHECK(ig_prefs_get_bool(p2, "autosave", false) == true, "bool persisted");
    CHECK(ig_prefs_remove(p2, "port") && ig_prefs_flush(p2), "remove + flush persisted");
    ig_prefs_close(p2);

    ig_prefs_t *p3 = ig_prefs_open(ctx, "com.stonebreak.os-test");
    CHECK(!ig_prefs_has(p3, "port") && ig_prefs_has(p3, "greeting"), "removed key stayed removed on disk");
    ig_prefs_close(p3);

    ig_ctx_destroy(ctx);

    /* Clean up temp XDG_CONFIG_HOME */
    (void)unlink(expected_file);
    (void)rmdir(app_dir);
    (void)rmdir(tmp_xdg);
    if (saved_xdg[0]) setenv("XDG_CONFIG_HOME", saved_xdg, 1);
    else unsetenv("XDG_CONFIG_HOME");
}

/* ==================== Test 6: Headless Wayland+Vulkan Chrome & OS Plumbing ==================== */

static void test_linux_headless_wayland(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_wl_backend_t be;
    bool init_ok = ig_wl_backend_init(&be, ctx, true, "test-os-plumbing");
    CHECK(init_ok, "headless Wayland+Vulkan backend initialized");
    if (!init_ok) {
        ig_ctx_destroy(ctx);
        return;
    }

    uint32_t caps = ig_os_capabilities(ctx);
    CHECK((caps & IG_OS_CAP_PREFS) != 0u &&
          (caps & IG_OS_CAP_WIN_CHROME) != 0u &&
          (caps & IG_OS_CAP_OPEN_URL) != 0u,
          "Linux Wayland backend advertises prefs, chrome, and open_url");

    /* Headless Wayland window SSD/CSD chrome state */
    ig_win_t win = ig_win_create(ctx, "HeadlessOS", 800.0f, 600.0f, 1.0f);
    CHECK(ig_win_is_alive(ctx, win), "headless window created");
    CHECK(ig_win_has_ssd(ctx, win), "AUTO decoration defaults to SSD in headless Wayland");
    CHECK(ig_win_set_decoration(ctx, win, IG_WIN_DECORATION_CSD), "switch to CSD");
    CHECK(!ig_win_has_ssd(ctx, win), "has_ssd false under CSD");
    CHECK(ig_win_set_decoration(ctx, win, IG_WIN_DECORATION_FRAMELESS), "switch to FRAMELESS");
    CHECK(!ig_win_has_ssd(ctx, win), "has_ssd false under FRAMELESS");
    CHECK(ig_win_set_decoration(ctx, win, IG_WIN_DECORATION_SSD), "switch back to SSD");
    CHECK(ig_win_has_ssd(ctx, win), "has_ssd true under SSD");
    CHECK(ig_win_begin_move(ctx, win), "headless begin_move succeeds");
    CHECK(ig_win_begin_resize(ctx, win, IG_WIN_RESIZE_RIGHT), "headless begin_resize succeeds");
    CHECK(ig_win_minimize(ctx, win), "headless minimize succeeds");
    CHECK(ig_win_toggle_maximize(ctx, win) && ig_win_is_maximized(ctx, win), "headless maximize on");
    CHECK(ig_win_toggle_maximize(ctx, win) && !ig_win_is_maximized(ctx, win), "headless maximize off");
    CHECK(ig_win_set_fullscreen(ctx, win, true) && ig_win_is_fullscreen(ctx, win), "headless fullscreen on");
    CHECK(ig_win_set_fullscreen(ctx, win, false) && !ig_win_is_fullscreen(ctx, win), "headless fullscreen off");
    CHECK(ig_win_request_close(ctx, win), "headless request_close succeeds");

    /* Headless desktop D-Bus services degrade gracefully without spamming developer desktop */
    CHECK(!ig_os_file_open(ctx, win, NULL, dummy_dialog_cb, NULL), "headless file_open degrades cleanly");
    ig_notify_desc_t nd = { .title = "CI Test" };
    CHECK(!ig_os_notify(ctx, &nd), "headless notify degrades cleanly");
    ig_tray_desc_t td = { .id = "ci.tray", .title = "CI" };
    CHECK(ig_tray_is_null(ig_os_tray_create(ctx, &td)), "headless tray degrades cleanly");
    CHECK(ig_os_open_url(ctx, "https://igni.stonebreak.dev/"), "headless open_url validates https");
    CHECK(!ig_os_open_url(ctx, "javascript:void(0)"), "headless open_url rejects javascript");

    ig_ctx_destroy(ctx);
    ig_wl_backend_destroy(&be);
}
#endif

static void test_os_adversarial_inputs(void) {
    /* 1. Path traversal & tiny buffer in app_id sanitization */
    char clean[65];
    CHECK(ig_prefs_sanitize_app_id("../evil", clean, sizeof(clean)) &&
          strcmp(clean, "evil") == 0 && strstr(clean, "..") == NULL && strchr(clean, '/') == NULL,
          "sanitize strips ../evil traversal");
    CHECK(ig_prefs_sanitize_app_id("a/../../etc/passwd", clean, sizeof(clean)) &&
          strstr(clean, "..") == NULL && strchr(clean, '/') == NULL,
          "sanitize strips nested /../ traversal");
    CHECK(ig_prefs_sanitize_app_id("...", clean, sizeof(clean)) && strcmp(clean, "igni") == 0,
          "sanitize converts dots-only app_id to safe fallback 'igni'");
    char tiny[3] = { 'X', 'Y', 'Z' };
    CHECK(!ig_prefs_sanitize_app_id("...", tiny, sizeof(tiny)) && tiny[0] == '\0',
          "sanitize returns false and NUL-terminates when fallback exceeds out_cap");

    /* 2. Malformed % sequences, %00, embedded NUL, and huge text/uri-list */
    const char bad_uris[] =
        "file:///ok/trail%\n"
        "file:///ok/short%2\n"
        "file:///ok/hex%ZZx\n"
        "file:///bad/nul%00tail\n"
        "file:///bad/raw\0tail\n";
    char **paths = NULL;
    uint32_t cnt = ig_uri_list_parse(bad_uris, sizeof(bad_uris) - 1u, &paths, NULL);
    CHECK(cnt == 3u, "malformed % preserved safely while %00 and raw NUL rejected");
    if (cnt >= 3u) {
        CHECK(strcmp(paths[0], "/ok/trail%") == 0, "trailing % safe");
        CHECK(strcmp(paths[1], "/ok/short%2") == 0, "short %2 safe");
        CHECK(strcmp(paths[2], "/ok/hex%ZZx") == 0, "non-hex %ZZ safe");
    }
    ig_uri_list_free(paths, cnt, NULL);

    /* Huge 8192-byte URI line is rejected safely (>4096 cap) */
    char *huge_uri = (char *)malloc(8220u);
    if (huge_uri) {
        memcpy(huge_uri, "file:///", 8u);
        memset(huge_uri + 8u, 'a', 8192u);
        huge_uri[8200u] = '\n';
        huge_uri[8201u] = '\0';
        char **hp = NULL;
        uint32_t hc = ig_uri_list_parse(huge_uri, 8201u, &hp, NULL);
        CHECK(hc == 0u && hp == NULL, "oversized >4096-byte URI rejected safely");
        ig_uri_list_free(hp, hc, NULL);
        free(huge_uri);
    }

    /* 3. Corrupt INI lines in prefs (embedded NUL in key, missing '=', garbage ints/floats/bools) */
    mock_os_t m;
    memset(&m, 0, sizeof(m));
    static const char k_corrupt_ini[] =
        "good=ok\n"
        "no_equals_line\n"
        "=empty_key\n"
        "bad\0key=sneaky\n"
        "bad_int=99999999999999999\n"
        "bad_f32=1e9999\n"
        "bad_bool=maybe\n"
        "trail_bs=abc\\\n";
    m.prefs_blob = (char *)malloc(sizeof(k_corrupt_ini));
    memcpy(m.prefs_blob, k_corrupt_ini, sizeof(k_corrupt_ini));
    m.prefs_blob_len = sizeof(k_corrupt_ini) - 1u;

    ig_ctx_t *ctx = ig_ctx_create();
    ig_backend_vtable_t vt;
    memset(&vt, 0, sizeof(vt));
    vt.ud         = &m;
    vt.prefs_load = mock_prefs_load;
    vt.prefs_save = mock_prefs_save;
    ig_ctx_set_backend(ctx, &vt);

    ig_prefs_t *pr = ig_prefs_open(ctx, "../evil.app");
    CHECK(pr != NULL, "prefs open succeeds on corrupt INI & traversal app_id");
    CHECK(strcmp(ig_prefs_get_str(pr, "good", ""), "ok") == 0, "valid INI key parsed");
    CHECK(!ig_prefs_has(pr, "bad"), "embedded-NUL key rejected instead of truncating to 'bad'");
    CHECK(ig_prefs_get_i32(pr, "bad_int", 42) == 42, "overflow i32 returns fallback");
    CHECK(ig_prefs_get_f32(pr, "bad_f32", 3.5f) == 3.5f, "overflow f32 returns fallback");
    CHECK(ig_prefs_get_bool(pr, "bad_bool", true) == true, "invalid bool returns fallback");
    ig_prefs_close(pr);
    free(m.prefs_blob);
    ig_ctx_destroy(ctx);
}

int main(int argc, char **argv) {
    bool skip_vulkan = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--no-vulkan") == 0) skip_vulkan = true;
    }
    (void)skip_vulkan;
    test_null_backend_safety();
    test_prefs_core_roundtrip();
    test_file_drop_and_uri_list();
    test_mock_backend_services();
    test_os_adversarial_inputs();
#ifdef IG_TEST_LINUX_OS
    test_linux_xdg_prefs_only();
    if (!skip_vulkan) test_linux_headless_wayland();
#endif
    printf("[test_os_plumbing%s] %d passed, %d failed\n",
#ifdef IG_TEST_LINUX_OS
           "_native",
#else
           "",
#endif
           g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
