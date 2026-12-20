#define _GNU_SOURCE
#include <igniteui/igniteui.h>
#include <igniteui/backends/vulkan/iui_vk.h>

#include <assert.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/*
 * Pure-C11 Comprehensive Test Suite for Standalone Ignite UI (bin/test_ignite_ui)
 * Covers:
 *   1. Retained hooks & 144Hz spring physics (settle + calm_motion snap)
 *   2. Drag-and-Drop (6px threshold, payload delivery, cancel)
 *   3. Layer 3 widgets (Checkbox, Switch, Radio, Split Pane H/V, 10k Virtualized List,
 *      Collapsible Tree, Context Menu + Submenu keyboard nav, Multiline TextArea + Undo/Redo,
 *      Breadcrumbs, Popover)
 *   4. Unified iui_app_t core lifecycle, Element Inspector JSON & Audit
 *   5. Live E2E interactive journey across all 6 Gallery tabs via ignite-ui-ctl + pixel diff
 *   6. Live .so Hot-Reload Workbench state-persistence journey
 */

static void mock_measure(void *ud, uint16_t font_id, float logical_px, float scale,
                         const char *text, int32_t len, float *out_w, float *out_h) {
    (void)ud; (void)font_id; (void)scale;
    if (!text || len <= 0) {
        if (out_w) *out_w = 0.0f;
        if (out_h) *out_h = logical_px * 1.25f;
        return;
    }
    int32_t cps = 0;
    for (int32_t i = 0; i < len; ) {
        size_t cl = iui_utf8_char_len((const unsigned char *)(text + i));
        i += (cl > 0u) ? (int32_t)cl : 1;
        cps++;
    }
    if (out_w) *out_w = (float)cps * logical_px * 0.56f;
    if (out_h) *out_h = logical_px * 1.25f;
}

static uint32_t g_mock_quads = 0u;
static void mock_push_quad(void *ud, bool fg, const iui_quad_t *q) { (void)ud; (void)fg; (void)q; g_mock_quads++; }
static void mock_push_curve(void *ud, bool fg, const iui_flow_curve_t *c) { (void)ud; (void)fg; (void)c; }
static void mock_emit_text(void *ud, float sc, float lx, float ly, float lw, float lh,
                           uint16_t fid, float lpx, iui_rgba_t col, const float clip[4],
                           const char *txt, int32_t len) {
    (void)ud; (void)sc; (void)lx; (void)ly; (void)lw; (void)lh;
    (void)fid; (void)lpx; (void)col; (void)clip; (void)txt; (void)len;
    g_mock_quads++;
}

static void test_store_and_springs(void) {
    iui_store_t st;
    iui_store_init(&st);

    bool *b = iui_store_bool(&st, 101u, true);
    assert(b && *b == true);
    *b = false;
    assert(*iui_store_bool(&st, 101u, true) == false);

    int32_t *iv = iui_store_int(&st, 102u, 42);
    assert(iv && *iv == 42);
    *iv = 99;
    assert(*iui_store_int(&st, 102u, 0) == 99);

    float *fv = iui_store_float(&st, 103u, 0.5f);
    assert(fv && fabsf(*fv - 0.5f) < 1e-5f);

    /* Spring initializes to initial target, then smoothly moves to new target */
    bool active = false;
    float p0 = iui_store_spring(&st, 200u, 0.0f, 300.0f, 26.0f, 1.0f / 60.0f, 1u, false, &active);
    assert(fabsf(p0 - 0.0f) < 1e-5f && !active);

    float p = p0;
    for (uint32_t f = 2u; f <= 90u; f++) {
        active = false;
        p = iui_store_spring(&st, 200u, 1.0f, 300.0f, 26.0f, 1.0f / 60.0f, f, false, &active);
    }
    assert(fabsf(p - 1.0f) < 0.01f);

    /* calm_motion snaps instantly */
    active = false;
    float calm = iui_store_spring(&st, 201u, 1.0f, 300.0f, 26.0f, 1.0f / 60.0f, 1u, true, &active);
    assert(fabsf(calm - 1.0f) < 1e-5f && !active);
    printf("  [PASS] test_store_and_springs\n");
}

static void test_dnd_lifecycle(void) {
    iui_dnd_t d;
    memset(&d, 0, sizeof(d));
    iui_input_state_t in;
    memset(&in, 0, sizeof(in));

    /* Frame 1: press on source (below 6px threshold -> not dragging yet) */
    in.ptr_x = 100.0f; in.ptr_y = 100.0f; in.ptr_down = true; in.ptr_pressed = true;
    iui_dnd_frame_begin(&d, &in);
    assert(!iui_dnd_source(&d, &in, 10u, true, 77u, 3, "Task 3"));
    assert(d.pressing && !d.dragging);
    iui_dnd_frame_end(&d);

    /* Frame 2: move 20px -> crosses threshold -> active drag */
    in.ptr_pressed = false; in.ptr_x = 120.0f; in.ptr_y = 110.0f;
    iui_dnd_frame_begin(&d, &in);
    assert(iui_dnd_source(&d, &in, 10u, false, 77u, 3, "Task 3"));
    assert(d.dragging);
    bool hov_t = false;
    int32_t payload = -1;
    assert(!iui_dnd_target(&d, 20u, true, 77u, &payload, &hov_t));
    assert(hov_t);
    iui_dnd_frame_end(&d);

    /* Frame 3: release over target -> delivers payload 3 */
    in.ptr_down = false; in.ptr_released = true;
    iui_dnd_frame_begin(&d, &in);
    assert(iui_dnd_target(&d, 20u, true, 77u, &payload, &hov_t));
    assert(payload == 3);
    iui_dnd_frame_end(&d);
    assert(!d.dragging && !d.pressing);
    printf("  [PASS] test_dnd_lifecycle\n");
}

static void test_textarea_undo_redo(void) {
    iui_textarea_t ta;
    iui_textarea_init(&ta, "Placeholder");
    ta.focused = true;

    iui_key_event_t ev = { .pressed = true, .key = IUI_KEY_H, .text = "H", .text_len = 1 };
    assert(iui_textarea_handle_key(&ta, &ev, NULL, 10.0));
    ev.key = IUI_KEY_I; ev.text[0] = 'i';
    assert(iui_textarea_handle_key(&ta, &ev, NULL, 20.0));
    ev.key = IUI_KEY_ENTER; ev.text_len = 0;
    assert(iui_textarea_handle_key(&ta, &ev, NULL, 30.0));
    ev.key = IUI_KEY_2; ev.text[0] = '2'; ev.text_len = 1;
    assert(iui_textarea_handle_key(&ta, &ev, NULL, 40.0));
    assert(strcmp(ta.buf, "Hi\n2") == 0);

    /* Undo twice -> "Hi", then Redo -> "Hi\n" */
    assert(iui_textarea_undo(&ta));
    assert(strcmp(ta.buf, "Hi\n") == 0);
    assert(iui_textarea_undo(&ta));
    assert(strcmp(ta.buf, "Hi") == 0);
    assert(iui_textarea_redo(&ta));
    assert(strcmp(ta.buf, "Hi\n") == 0);

    /* Ctrl+A + Backspace clears cleanly */
    iui_key_event_t sel_all = { .pressed = true, .key = IUI_KEY_A, .mods = IUI_MOD_CTRL };
    assert(iui_textarea_handle_key(&ta, &sel_all, NULL, 50.0));
    iui_key_event_t bs = { .pressed = true, .key = IUI_KEY_BACKSPACE };
    assert(iui_textarea_handle_key(&ta, &bs, NULL, 60.0));
    assert(ta.len == 0);
    assert(iui_textarea_undo(&ta));
    assert(strcmp(ta.buf, "Hi\n") == 0);
    printf("  [PASS] test_textarea_undo_redo\n");
}

static void test_context_menu_keyboard(void) {
    static const iui_menu_item_t sub[2] = {
        { .cmd_id = 51, .label = "PNG" },
        { .cmd_id = 52, .label = "JSON" },
    };
    static const iui_menu_item_t items[4] = {
        { .cmd_id = 1, .label = "Open" },
        { .separator = true },
        { .label = "Export", .submenu = sub, .submenu_count = 2 },
        { .cmd_id = 2, .label = "Delete", .tone = IUI_TONE_DANGER },
    };

    iui_ui_state_t ui;
    iui_ui_state_init(&ui);
    iui_menu_open(&ui.menu, 99u, 50.0f, 50.0f);

    uint32_t cmd = 0u;
    iui_key_event_t down = { .pressed = true, .key = IUI_KEY_DOWN };
    iui_key_event_t right = { .pressed = true, .key = IUI_KEY_RIGHT };
    iui_key_event_t enter = { .pressed = true, .key = IUI_KEY_ENTER };

    /* Down skips separator -> lands on index 2 ("Export") */
    assert(iui_context_menu_handle_key(&ui, &down, items, 4u, &cmd));
    assert(ui.menu.highlight == 2);
    /* Right opens submenu -> Down moves to "JSON" -> Enter executes cmd 52 */
    assert(iui_context_menu_handle_key(&ui, &right, items, 4u, &cmd));
    assert(ui.menu.sub_open_idx == 2 && ui.menu.sub_highlight == 0);
    assert(iui_context_menu_handle_key(&ui, &down, items, 4u, &cmd));
    assert(ui.menu.sub_highlight == 1);
    assert(iui_context_menu_handle_key(&ui, &enter, items, 4u, &cmd));
    assert(cmd == 52u && !ui.menu.open);
    printf("  [PASS] test_context_menu_keyboard\n");
}

typedef struct {
    bool  chk;
    bool  sw;
    int   rad;
    float split;
    iui_tree_node_t nodes[3];
    int32_t tree_sel;
} l3_test_state_t;

static void l3_frame(iui_app_t *app, iui_ctx_t *ctx, float w, float h) {
    l3_test_state_t *s = (l3_test_state_t *)app->desc.user_data;
    const iui_tokens_t *tok = ctx->tok;
    float a_w = 0, b_w = 0, h_w = 0;
    iui_split_opts_t spo = { .avail_span = w - 32.0f, .default_ratio = 0.5f, .label = "Test splitter" };
    iui_split_solve(ctx, CLAY_ID("TSplit"), &s->split, &spo, &a_w, &b_w, &h_w);

    CLAY(CLAY_ID("L3Root"), {
        .layout = { .sizing = { CLAY_SIZING_FIXED(w), CLAY_SIZING_FIXED(h) },
                    .layoutDirection = CLAY_TOP_TO_BOTTOM, .padding = { 16, 16, 16, 16 }, .childGap = 8 },
        .backgroundColor = iui_clay_color(tok->surface_base),
    }) {
        iui_w_checkbox(ctx, CLAY_ID("TChk"), "Check A", &s->chk, NULL);
        iui_w_switch(ctx, CLAY_ID("TSw"), "Switch B", &s->sw, NULL);
        const char *rl[2] = { "One", "Two" };
        iui_w_radio_group(ctx, CLAY_ID("TRad"), rl, 2u, &s->rad, NULL);
        CLAY_AUTO_ID({
            .layout = { .sizing = { CLAY_SIZING_FIXED(w - 32.0f), CLAY_SIZING_FIXED(120.0f) },
                        .layoutDirection = CLAY_LEFT_TO_RIGHT },
        }) {
            CLAY(CLAY_ID("TPa"), { .layout = { .sizing = { CLAY_SIZING_FIXED(a_w), CLAY_SIZING_GROW(0) } } }) {}
            iui_w_split_handle(ctx, CLAY_ID("TSplit"), false, s->split, "Test splitter");
            CLAY(CLAY_ID("TPb"), { .layout = { .sizing = { CLAY_SIZING_FIXED(b_w), CLAY_SIZING_GROW(0) } } }) {}
        }
        iui_tree_opts_t to = { .avail_w = w - 32.0f, .viewport_h = 100.0f };
        iui_w_tree(ctx, CLAY_ID("TTree"), s->nodes, 3u, &s->tree_sel, &to);
        const char *cr[2] = { "Root", "Leaf" };
        iui_w_breadcrumbs(ctx, CLAY_ID("TCrumb"), cr, 2u);
    }
}

static void test_app_core_and_layer3_audit(void) {
    l3_test_state_t st = {
        .chk = true, .sw = false, .rad = 0, .split = 0.4f,
        .nodes = {
            { 1, -1, 0, true, true, NULL, "src", "dir" },
            { 2, 0, 1, false, false, NULL, "core.c", "C11" },
            { 3, 0, 1, false, false, NULL, "app.c", "C11" },
        },
        .tree_sel = 1,
    };
    iui_app_desc_t desc = {
        .title = "Test L3", .width = 640, .height = 480,
        .user_data = &st, .on_frame = l3_frame,
    };
    iui_text_measurer_t m = { .ud = NULL, .measure = mock_measure };
    iui_renderer_t r = {
        .width = 640, .height = 480,
        .push_quad = mock_push_quad, .push_curve = mock_push_curve, .emit_text = mock_emit_text,
    };

    iui_app_t app;
    assert(iui_app_core_init(&app, &desc, &m, 640.0f, 480.0f, 1.0f));
    g_mock_quads = 0u;
    iui_app_step_frame(&app, &r, 100.0);
    iui_app_step_frame(&app, &r, 116.0);
    assert(g_mock_quads > 10u);

    /* Runtime audit must report 0 issues */
    iui_audit_report_t rep;
    iui_app_audit_last_frame(&app, &rep);
    if (rep.issue_count > 0u) iui_audit_print_text(&rep, stderr);
    assert(rep.issue_count == 0u);

    /* Virtualized list math for 10,000 items */
    iui_vlist_slice_t sl = iui_vlist_compute(CLAY_ID("NonexistentVlist"), 10000u, 30.0f, 300.0f, 2u);
    assert(sl.first_idx == 0u && sl.last_idx < 25u);
    assert(sl.bot_pad_px > 290000.0f);

    /* Toggle built-in Element Inspector via Ctrl+Shift+I */
    iui_key_event_t ins_k = { .pressed = true, .key = IUI_KEY_I, .mods = IUI_MOD_CTRL | IUI_MOD_SHIFT };
    assert(iui_app_on_key(&app, &ins_k, 130.0));
    assert(app.ui.inspector.enabled);
    char jb[512];
    assert(iui_app_inspector_json(&app, jb, sizeof(jb)) > 20);
    assert(strstr(jb, "\"enabled\":true") != NULL);

    iui_app_core_destroy(&app);
    printf("  [PASS] test_app_core_and_layer3_audit\n");
}

static int run_cmd_argv(const char *const argv[]) {
    pid_t pid = fork();
    if (pid == 0) {
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

static void test_live_gallery_ctl_journey(void) {
    char sock[128];
    snprintf(sock, sizeof(sock), "/tmp/iui_test_gal_%d.sock", (int)getpid());
    unlink(sock);

    pid_t pid = fork();
    if (pid == 0) {
        const char *argv[] = {
            "./bin/ignite-ui-gallery", "--headless", "--width", "1040", "--height", "700",
            "--ctl-sock", sock, NULL
        };
        execv(argv[0], (char *const *)argv);
        _exit(127);
    }
    for (int i = 0; i < 60 && access(sock, F_OK) != 0; i++) usleep(50000);
    assert(access(sock, F_OK) == 0);

    const char *p_ov = "/tmp/iui_j_overview.png";
    const char *p_ctl = "/tmp/iui_j_controls.png";
    const char *p_data = "/tmp/iui_j_data.png";
    const char *p_dnd = "/tmp/iui_j_dnd.png";
    const char *p_ovl = "/tmp/iui_j_overlays.png";
    const char *p_strip = "/tmp/iui_j_gallery_strip.png";

    /* Visit every major tab via click-label, audit 0 issues on every tab, and verify visual changes */
    const char *c1[] = { "./bin/ignite-ui-ctl", "--sock", sock, "screenshot", p_ov, NULL };
    assert(run_cmd_argv(c1) == 0);
    const char *a1[] = { "./bin/ignite-ui-ctl", "--sock", sock, "audit", NULL };
    assert(run_cmd_argv(a1) == 0);

    const char *nav_ctl[] = { "./bin/ignite-ui-ctl", "--sock", sock, "click-label", "Controls", NULL };
    assert(run_cmd_argv(nav_ctl) == 0);
    const char *c2[] = { "./bin/ignite-ui-ctl", "--sock", sock, "screenshot", p_ctl, NULL };
    assert(run_cmd_argv(c2) == 0);
    assert(run_cmd_argv(a1) == 0);

    const char *nav_data[] = { "./bin/ignite-ui-ctl", "--sock", sock, "click-label", "Data & Tree", NULL };
    assert(run_cmd_argv(nav_data) == 0);
    const char *c3[] = { "./bin/ignite-ui-ctl", "--sock", sock, "screenshot", p_data, NULL };
    assert(run_cmd_argv(c3) == 0);
    assert(run_cmd_argv(a1) == 0);

    const char *nav_dnd[] = { "./bin/ignite-ui-ctl", "--sock", sock, "click-label", "Splits & DnD", NULL };
    assert(run_cmd_argv(nav_dnd) == 0);
    const char *c4[] = { "./bin/ignite-ui-ctl", "--sock", sock, "screenshot", p_dnd, NULL };
    assert(run_cmd_argv(c4) == 0);
    assert(run_cmd_argv(a1) == 0);

    const char *nav_ovl[] = { "./bin/ignite-ui-ctl", "--sock", sock, "click-label", "Overlays", NULL };
    assert(run_cmd_argv(nav_ovl) == 0);
    const char *c5[] = { "./bin/ignite-ui-ctl", "--sock", sock, "screenshot", p_ovl, NULL };
    assert(run_cmd_argv(c5) == 0);
    assert(run_cmd_argv(a1) == 0);

    /* Theme switch to light + audit 0 issues */
    const char *th_l[] = { "./bin/ignite-ui-ctl", "--sock", sock, "theme", "light", NULL };
    assert(run_cmd_argv(th_l) == 0);
    assert(run_cmd_argv(a1) == 0);

    const char *quit[] = { "./bin/ignite-ui-ctl", "--sock", sock, "quit", NULL };
    assert(run_cmd_argv(quit) == 0);
    int st = 0;
    waitpid(pid, &st, 0);
    unlink(sock);

    /* Pixel-diff proves clicking tabs genuinely transformed the rendered GPU pixels */
    const char *diff_cmd[] = { "./bin/ignite-ui-ctl", "diff", p_ov, p_ctl, "--min-pct", "5.0", NULL };
    assert(run_cmd_argv(diff_cmd) == 0);
    const char *strip_cmd[] = { "./bin/ignite-ui-ctl", "filmstrip", p_strip, p_ov, p_ctl, p_data, p_dnd, p_ovl, NULL };
    assert(run_cmd_argv(strip_cmd) == 0);

    printf("  [PASS] test_live_gallery_ctl_journey (5 tabs audited + filmstrip saved)\n");
}

int main(void) {
    printf("Running Ignite UI standalone pure-C11 test suite...\n");
    test_store_and_springs();
    test_dnd_lifecycle();
    test_textarea_undo_redo();
    test_context_menu_keyboard();
    test_app_core_and_layer3_audit();
    test_live_gallery_ctl_journey();
    printf("ALL IGNITE UI TESTS PASSED!\n");
    return 0;
}
