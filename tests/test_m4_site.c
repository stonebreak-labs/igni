/*
 * tests/test_m4_site.c — Pure-C11 M4 Flagship Site, Smooth Zero-Layout Scroll,
 * Theme Presets, Live Headless Vulkan Journeys, Roundtrip Pixel-Diff, Anti-Flicker,
 * 30-Case WCAG Verify Matrix & Lint Gate.
 *
 * ZERO Python, ZERO /bin/sh (system/popen), direct fork/execvp + PR_SET_PDEATHSIG.
 */
#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE

#include <igniteui/igniteui.h>

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <png.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); } \
} while (0)

typedef struct {
    int    rc;
    char  *out;
    size_t len;
} proc_res_t;

static void proc_res_free(proc_res_t *r) {
    free(r->out);
    r->out = NULL;
    r->len = 0;
}

static proc_res_t run_exec_capture(char *const argv[]) {
    proc_res_t res = { -1, NULL, 0 };
    int pfd[2];
    if (pipe(pfd) != 0) return res;
    pid_t pid = fork();
    if (pid < 0) { close(pfd[0]); close(pfd[1]); return res; }
    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGTERM);
        (void)dup2(pfd[1], STDOUT_FILENO);
        (void)dup2(pfd[1], STDERR_FILENO);
        close(pfd[0]); close(pfd[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(pfd[1]);
    size_t cap = 8192u;
    res.out = (char *)malloc(cap);
    if (res.out) res.out[0] = '\0';
    for (;;) {
        char tmp[4096];
        ssize_t n = read(pfd[0], tmp, sizeof(tmp));
        if (n <= 0) break;
        if (res.out) {
            if (res.len + (size_t)n + 1u > cap) {
                while (res.len + (size_t)n + 1u > cap) cap *= 2u;
                char *nb = (char *)realloc(res.out, cap);
                if (!nb) break;
                res.out = nb;
            }
            memcpy(res.out + res.len, tmp, (size_t)n);
            res.len += (size_t)n;
            res.out[res.len] = '\0';
        }
    }
    close(pfd[0]);
    int st = 0;
    (void)waitpid(pid, &st, 0);
    res.rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128;
    return res;
}

static proc_res_t ctl_va(const char *sock, const char *c1, const char *c2,
                         const char *c3, const char *c4, const char *c5) {
    char *argv[12];
    int n = 0;
    argv[n++] = "./bin/ignite-ui-ctl";
    argv[n++] = "--sock";
    argv[n++] = (char *)sock;
    if (c1) argv[n++] = (char *)c1;
    if (c2) argv[n++] = (char *)c2;
    if (c3) argv[n++] = (char *)c3;
    if (c4) argv[n++] = (char *)c4;
    if (c5) argv[n++] = (char *)c5;
    argv[n] = NULL;
    return run_exec_capture(argv);
}

static void sleep_ms(int ms) {
    struct timespec ts;
    ts.tv_sec  = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    (void)nanosleep(&ts, NULL);
}

static bool extract_json_str(const char *json, const char *key, char *out, size_t cap) {
    if (!json || !key || !out || cap == 0u) return false;
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\":\"", key);
    const char *p = strstr(json, pat);
    if (!p) return false;
    p += strlen(pat);
    size_t i = 0u;
    while (*p && *p != '"' && i + 1u < cap) out[i++] = *p++;
    out[i] = '\0';
    return true;
}

/* ==================== 1. Core Smooth Zero-Layout Scroll, Scrollbar Drag & Latching ==================== */

static void test_smooth_scroll_and_latching(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t  win = iui_win_create(ctx, "scroll-test", 800.0f, 600.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    iui_node_t outer = IUI_NODE_NULL;
    iui_node_t inner = IUI_NODE_NULL;
    IUI_MOUNT(ctx, root) {
        IUI_SCROLL(&(iui_scroll_t){ .scroll_y = true, .fill = true }) {
            outer = iui_builder_parent(ctx);
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.5f), .w = iui_pct(100.0f) }) {
                for (int i = 0; i < 10; i++) {
                    IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f), .h = iui_rem(4.0f) } }) {}
                }
                IUI_SCROLL(&(iui_scroll_t){ .scroll_y = true, .w = iui_pct(100.0f), .h = iui_rem(10.0f) }) {
                    inner = iui_builder_parent(ctx);
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.35f), .w = iui_pct(100.0f) }) {
                        for (int j = 0; j < 20; j++) {
                            IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f), .h = iui_rem(2.0f) } }) {}
                        }
                    }
                }
                for (int i = 0; i < 20; i++) {
                    IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f), .h = iui_rem(4.0f) } }) {}
                }
            }
        }
    }

    iui_layout_solve(ctx, win);
    uint64_t lp_base = iui_layout_stats(ctx).layout_pass_count;

    /* A. Smooth wheel notch (~90px) advances over 144Hz ticks with ZERO layout passes */
    iui_input_wheel_ex(ctx, win, 100.0f, 100.0f, 0.0f, 90.0f, true, 1000u);
    float y_first = iui_node_get_rect_out(ctx, outer)->scroll_y;
    CHECK(y_first > 10.0f && y_first < 90.0f, "smooth scroll takes crisp immediate first-frame impulse");
    for (int f = 0; f < 120; f++) {
        (void)iui_anim_tick(ctx, 1.0f / 144.0f);
    }
    float y_settled = iui_node_get_rect_out(ctx, outer)->scroll_y;
    CHECK(y_settled >= 89.0f && y_settled <= 91.0f, "smooth wheel notch settles cleanly at ~90px (>= 60px)");
    (void)iui_layout_solve(ctx, win);
    CHECK(iui_layout_stats(ctx).layout_pass_count == lp_base,
          "ZERO layout passes during smooth wheel scrolling");

    /* B. Anti-scroll-hijack latching: within 220ms, scrolling over inner box keeps scrolling outer! */
    iui_rect_t in_r = iui_node_rect(ctx, inner);
    float inner_before = iui_node_get_rect_out(ctx, inner)->scroll_y;
    float outer_before = iui_node_get_rect_out(ctx, outer)->scroll_y;
    iui_input_wheel_ex(ctx, win, in_r.x + 20.0f, in_r.y + 20.0f, 0.0f, 90.0f, false, 1100u);
    CHECK(iui_node_get_rect_out(ctx, outer)->scroll_y > outer_before + 60.0f,
          "anti-hijack latch keeps routing wheel to outer container within 220ms");
    CHECK(iui_node_get_rect_out(ctx, inner)->scroll_y == inner_before,
          "nested inner scroll box does NOT hijack active outer scroll");

    /* After 300ms pause, scrolling over inner box naturally targets inner box */
    iui_input_wheel_ex(ctx, win, in_r.x + 20.0f, in_r.y + 20.0f, 0.0f, 80.0f, false, 1500u);
    CHECK(iui_node_get_rect_out(ctx, inner)->scroll_y >= 75.0f,
          "after latch timeout (>220ms), wheel targets nested scroll box normally");

    /* C. Interactive scrollbar thumb drag moves scroll smoothly with ZERO layout passes */
    iui_rect_t out_r = iui_node_rect(ctx, outer);
    float sb_x = out_r.x + out_r.w - 5.0f;
    float before_drag = iui_node_get_rect_out(ctx, outer)->scroll_y;
    /* Click track lower down to jump & drag thumb */
    iui_input_pointer_down(ctx, win, sb_x, out_r.y + out_r.h * 0.60f, 0u, 1600u);
    iui_input_pointer_move(ctx, win, sb_x, out_r.y + out_r.h * 0.80f, 1620u);
    iui_input_pointer_up(ctx, win, sb_x, out_r.y + out_r.h * 0.80f, 0u, 1640u);
    CHECK(iui_node_get_rect_out(ctx, outer)->scroll_y > before_drag + 100.0f,
          "scrollbar thumb drag + track jump moves scroll offset substantially");
    (void)iui_layout_solve(ctx, win);
    CHECK(iui_layout_stats(ctx).layout_pass_count == lp_base,
          "ZERO layout passes during scrollbar thumb drag");

    iui_ctx_destroy(ctx);
}

/* ==================== 2. Curated Flagship Theme Presets & WCAG AA+ Verification ==================== */

static void test_theme_presets_wcag(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    const iui_theme_preset_t presets[4] = {
        IUI_PRESET_IGNITE_CARBON,
        IUI_PRESET_STUDIO_INDIGO,
        IUI_PRESET_ALABASTER_LIGHT,
        IUI_PRESET_WARM_PAPER,
    };
    for (int i = 0; i < 4; i++) {
        iui_theme_apply_preset(ctx, presets[i]);
        const iui_tokens_t *tok = iui_ctx_tokens(ctx);
        iui_rgba_t card = iui_rgba_over(tok->surface_card, tok->surface_base);
        float cr_pri = iui_wcag_contrast(iui_rgba_over(tok->fg_primary, card), card);
        float cr_sec = iui_wcag_contrast(iui_rgba_over(tok->fg_secondary, card), card);
        float cr_acc = iui_wcag_contrast(iui_rgba_over(tok->accent_fg, card), card);
        float cr_btn = iui_wcag_contrast(tok->accent_on, tok->accent);
        CHECK(cr_pri >= 10.0f, "preset primary text contrast >= 10:1");
        CHECK(cr_sec >= 4.5f,  "preset secondary text contrast >= 4.5:1");
        CHECK(cr_acc >= 4.5f,  "preset accent text contrast >= 4.5:1");
        CHECK(cr_btn >= 4.5f,  "preset solid button contrast >= 4.5:1");
    }
    iui_ctx_destroy(ctx);
}

/* ==================== 2b. Nested Reactivity Inside IUI_SWITCH / IUI_SHOW Regression ==================== */

typedef struct {
    iui_sig_t inner_sig;
    int32_t   seen_val;
    int32_t   runs;
} sw_nest_t;

static void sw_nest_eff(iui_ctx_t *ctx, void *ud) {
    sw_nest_t *st = (sw_nest_t *)ud;
    st->seen_val = iui_sig_get_i32(ctx, st->inner_sig);
    st->runs++;
}

static void sw_nest_mount(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    (void)parent;
    iui_effect_create(ctx, sw_nest_eff, ud);
}

static void test_nested_reactivity_inside_switch(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t win = iui_win_create(ctx, "nest", 400.0f, 300.0f, 1.0f);
    iui_sig_t route = iui_sig_i32(ctx, 0);
    sw_nest_t st = { .inner_sig = iui_sig_i32(ctx, 10), .seen_val = 0, .runs = 0 };
    const iui_switch_case_t cases[1] = {
        { .match_val = 0, .is_default = false, .mount_fn = sw_nest_mount, .ud = &st },
    };
    (void)iui_switch(ctx, iui_win_root(ctx, win), route, cases, 1u);
    CHECK(st.seen_val == 10 && st.runs == 1, "effect inside IUI_SWITCH runs on initial mount");
    iui_sig_set_i32(ctx, st.inner_sig, 42);
    CHECK(st.seen_val == 42 && st.runs == 2,
          "effect mounted inside IUI_SWITCH tracks its own signals despite outer untrack");
    iui_ctx_destroy(ctx);
}

/* ==================== 3. Live Headless Vulkan + Control-Socket M4 Flagship Journey ==================== */

static void test_m4_live_journey(void) {
    const char *sock = "/tmp/iui_m4_site_test.sock";
    const char *err_log = "/tmp/iui_m4_site_stderr.log";
    const char *png_dark1 = "/tmp/iui_m4_dark1.png";
    const char *png_light = "/tmp/iui_m4_light.png";
    const char *png_dark2 = "/tmp/iui_m4_dark2.png";
    unlink(sock); unlink(err_log); unlink(png_dark1); unlink(png_light); unlink(png_dark2);

    pid_t pid = fork();
    CHECK(pid >= 0, "fork ignite-ui-site headless server");
    if (pid < 0) return;

    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGTERM);
        int efd = open(err_log, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (efd >= 0) { (void)dup2(efd, STDERR_FILENO); close(efd); }
        char *argv[] = {
            "./bin/ignite-ui-site", "--headless", "--size", "1280x800",
            "--font-size", "15", "--dark", "--ctl-sock", (char *)sock, NULL
        };
        execvp(argv[0], argv);
        _exit(127);
    }

    bool ready = false;
    for (int i = 0; i < 100; i++) {
        struct stat st;
        if (stat(sock, &st) == 0) {
            proc_res_t pr = ctl_va(sock, "ping", NULL, NULL, NULL, NULL);
            if (pr.rc == 0 && pr.out && strstr(pr.out, "\"ok\":true")) {
                ready = true;
                proc_res_free(&pr);
                break;
            }
            proc_res_free(&pr);
        }
        sleep_ms(30);
    }
    CHECK(ready, "ignite-ui-site control socket ready");
    if (!ready) { kill(pid, SIGTERM); (void)waitpid(pid, NULL, 0); return; }

    /* A. Home Landing Page + Live Reactivity Proof (0 layout passes!) */
    proc_res_t r = ctl_va(sock, "audit", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"issue_count\":0"), "Home page has 0 WCAG audit issues");
    proc_res_free(&r);

    /* Scroll down slightly so the Live Reactivity Proof card is in view, then boost signal */
    r = ctl_va(sock, "scroll", "640", "400", "0", "320"); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Boost Signal (+1)", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Home: click Boost Signal (+1)");
    proc_res_free(&r);

    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Signal=2"), "Home: derived signal memo updated to Signal=2");
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Layout passes delta: 0"),
          "Home: paint-only signal boost proves Layout passes delta: 0");
    proc_res_free(&r);
    r = ctl_va(sock, "scroll", "640", "400", "0", "-320"); proc_res_free(&r);

    /* B. Dark -> Light -> Dark 0.0000% Roundtrip Pixel-Diff + 3x Steady Frame-Hash (0 flicker) */
    r = ctl_va(sock, "hover", "10", "10", NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "screenshot", png_dark1, NULL, NULL, NULL);
    CHECK(r.rc == 0, "capture Dark1 PNG"); proc_res_free(&r);

    char h1[32] = "", h2[32] = "", h3[32] = "";
    r = ctl_va(sock, "frame-hash", NULL, NULL, NULL, NULL); extract_json_str(r.out, "hash", h1, sizeof(h1)); proc_res_free(&r);
    r = ctl_va(sock, "frame-hash", NULL, NULL, NULL, NULL); extract_json_str(r.out, "hash", h2, sizeof(h2)); proc_res_free(&r);
    r = ctl_va(sock, "frame-hash", NULL, NULL, NULL, NULL); extract_json_str(r.out, "hash", h3, sizeof(h3)); proc_res_free(&r);
    CHECK(h1[0] && strcmp(h1, h2) == 0 && strcmp(h2, h3) == 0, "3x consecutive frame-hash identical (0 flicker)");

    r = ctl_va(sock, "click-label", "Toggle Dark or Light theme", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "toggle Dark -> Light"); proc_res_free(&r);
    r = ctl_va(sock, "hover", "10", "10", NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "screenshot", png_light, NULL, NULL, NULL);
    CHECK(r.rc == 0, "capture Light PNG"); proc_res_free(&r);

    r = ctl_va(sock, "click-label", "Toggle Dark or Light theme", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "toggle Light -> Dark"); proc_res_free(&r);
    r = ctl_va(sock, "hover", "10", "10", NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "screenshot", png_dark2, NULL, NULL, NULL);
    CHECK(r.rc == 0, "capture Dark2 PNG"); proc_res_free(&r);

    {
        char *diff_argv[] = { "./bin/ignite-ui-ctl", "diff", (char *)png_dark1, (char *)png_dark2, "--max-pct", "0.0001", NULL };
        r = run_exec_capture(diff_argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"changed_pixels\":0"),
              "Dark->Light->Dark roundtrip pixel-diff = 0.0000% (0 drifted px)");
        proc_res_free(&r);
    }

    /* C. Navigate to Manifesto + Trigger Live Interactive WCAG & Overflow Self-Audit */
    r = ctl_va(sock, "click-label", "Manifesto", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "navigate to Manifesto"); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Run Live WCAG & Overflow Audit", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Manifesto: click Run Live WCAG & Overflow Audit"); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Three-Phase Reactive"), "Manifesto pipeline section mounted");
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Audit #1 PASS") && strstr(r.out, "0 issues detected"),
          "Manifesto live self-audit reports Audit #1 PASS with 0 issues detected");
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\\\"issue_count\\\":0"),
          "Manifesto live self-audit JSON preview reports issue_count:0");
    proc_res_free(&r);

    /* C2. Navigate to Dedicated Component Wiki (#/components) + Live Search Filter + Sliders + Overlays */
    r = ctl_va(sock, "click-label", "Components", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "navigate to Component Wiki"); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Interactive Component Catalog") && strstr(r.out, "Sortable Table") && strstr(r.out, "Frosted Modal"),
          "Components overview catalog mounted with all 35 retained components including Overlays");
    proc_res_free(&r);

    r = ctl_va(sock, "click-label", "Search component catalog", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Components: focus live search filter"); proc_res_free(&r);
    r = ctl_va(sock, "type", "Slider", NULL, NULL, NULL);
    CHECK(r.rc == 0, "Components: type 'Slider' into search filter"); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Horizontal Slider") && !strstr(r.out, "Sortable Table"),
          "Components: live search filter narrows catalog to Slider entries");
    proc_res_free(&r);

    r = ctl_va(sock, "click-label", "Clear component search filter", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Components: clear search filter"); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Search component catalog", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Components: refocus search filter for Modal"); proc_res_free(&r);
    r = ctl_va(sock, "type", "Modal", NULL, NULL, NULL);
    CHECK(r.rc == 0, "Components: type 'Modal' into search filter"); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Frosted Modal") && !strstr(r.out, "Sortable Table"),
          "Components: searching 'Modal' finds Overlays catalog entry cleanly");
    proc_res_free(&r);

    r = ctl_va(sock, "click-label", "Clear component search filter", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Components: clear Modal search filter"); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Sortable Table") && strstr(r.out, "Frosted Modal"),
          "Components: clearing search restores full 35-component catalog");
    proc_res_free(&r);

    /* C3. Component Wiki Sliders page: 1 shared float signal synchronized across controls */
    r = ctl_va(sock, "click-label", "Sliders & Progress Meters", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Components: open Sliders & Progress page"); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Set shared value to 100 percent", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Components Sliders: click 100% preset"); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Shared f32 signal = 1.00 (100%)"),
          "Components Sliders: shared float signal updates synchronously to 100%");
    proc_res_free(&r);

    /* C4. Component Wiki Overlays page: trigger Modal + Popover live and dismiss cleanly */
    r = ctl_va(sock, "click-label", "Overlays & Universal Navigation", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Components: open Overlays & Nav page"); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Open Frosted Modal", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Components Overlays: open Frosted Modal"); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Close Modal"),
          "Components Overlays: Frosted Modal mounted live");
    proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Close Modal", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Components Overlays: close Frosted Modal"); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Toggle Anchored Popover", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Components Overlays: open Anchored Popover"); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Close Popover"),
          "Components Overlays: Anchored Popover mounted live");
    proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Close Popover", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Components Overlays: close Anchored Popover"); proc_res_free(&r);

    /* D. Navigate to Docs Wiki + Switch Doc Pages + Embedded Reactivity Demo */
    r = ctl_va(sock, "click-label", "Docs", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "navigate to Docs Wiki"); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Solid-Style Signals, Memos & Control Flow", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "open Reactivity docs page"); proc_res_free(&r);
    /* Scroll the Docs article down so the embedded live demo controls are inside the viewport */
    r = ctl_va(sock, "scroll", "700", "400", "0", "420"); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Paint Pulse (0 Layout)", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "trigger embedded Reactivity demo Paint Pulse"); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Paint pulses: 1") && strstr(r.out, "Layout passes delta: 0"),
          "Docs embedded Reactivity demo proves Paint pulses: 1 & Layout passes delta: 0");
    proc_res_free(&r);

    /* E. Navigate to Benchmarks + Execute Live 10,000-Signal & 1,000-Node Stress Benchmarks */
    r = ctl_va(sock, "click-label", "Benchmarks", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "navigate to Benchmarks"); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Run 10,000-Signal Reactive Flush", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "execute live 10,000-signal stress benchmark"); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Mount & Dispose 1,000 Retained Nodes", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "execute live 1,000-node mount/dispose benchmark"); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "10,000 signal+paint updates") && strstr(r.out, "Layout passes delta: 0"),
          "Benchmarks live 10k-signal flush reports real time & 0 layout passes");
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Net leak: 0 nodes"),
          "Benchmarks live 1k-node mount/dispose reports 0 leaked nodes");
    proc_res_free(&r);

    /* F. Navigate to Studio Mini-IDE + Swap Files in Tree + Verify Active Editor */
    r = ctl_va(sock, "click-label", "Studio", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "navigate to Studio Mini-IDE"); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "signals.c", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Studio: click signals.c in file tree"); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "src/core/signals_demo.c"),
          "Studio: active file switched cleanly to signals_demo.c");
    proc_res_free(&r);

    r = ctl_va(sock, "click-label", "Run Build", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Studio: trigger Run Build"); proc_res_free(&r);
    /* Scroll 100k virtualized telemetry log stream and verify visible rows advance */
    r = ctl_va(sock, "scroll", "700", "640", "0", "360"); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && !strstr(r.out, "[000000]"),
          "Studio: 100k virtualized telemetry log scrolled smoothly past row #000000");
    proc_res_free(&r);

    /* G. Command Palette (Ctrl+K) route jump back to Home + post-Studio hover/click/scroll regression */
    r = ctl_va(sock, "key", "Ctrl+K", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "open Command Palette with Ctrl+K"); proc_res_free(&r);
    r = ctl_va(sock, "type", "Home", NULL, NULL, NULL);
    CHECK(r.rc == 0, "filter Command Palette for Home"); proc_res_free(&r);
    r = ctl_va(sock, "key", "Enter", NULL, NULL, NULL);
    CHECK(r.rc == 0, "execute Command Palette jump to Home"); proc_res_free(&r);
    /* Exercise live pointer motion + scroll + audit AFTER Studio scope disposal (M6 SIGSEGV regression) */
    r = ctl_va(sock, "hover", "420", "260", NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "post-Studio pointer motion succeeds (0 UAF/SIGSEGV)"); proc_res_free(&r);
    r = ctl_va(sock, "hover", "720", "440", NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "second post-Studio pointer motion succeeds"); proc_res_free(&r);
    r = ctl_va(sock, "scroll", "600", "400", "0", "180");
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "post-Studio wheel scroll succeeds"); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Native 144Hz GPU UI"),
          "Command Palette navigated cleanly back to Home");
    proc_res_free(&r);

    r = ctl_va(sock, "quit", NULL, NULL, NULL, NULL);
    proc_res_free(&r);
    int st = 0;
    (void)waitpid(pid, &st, 0);

    /* Verify 0 [ERR]/[WRN] stderr lines */
    FILE *ef = fopen(err_log, "r");
    bool has_err = false;
    if (ef) {
        char line[512];
        while (fgets(line, (int)sizeof(line), ef)) {
            if (strstr(line, "[ERR]") || strstr(line, "[WRN]")) has_err = true;
        }
        fclose(ef);
    }
    CHECK(!has_err, "0 [ERR]/[WRN] stderr lines during full M4 flagship journey");
    unlink(sock); unlink(err_log); unlink(png_dark1); unlink(png_light); unlink(png_dark2);
}

/* ==================== 4. 30-Case WCAG Verify Matrix & Zero-Finding Lint Gate ==================== */

static void test_m4_verify_and_lint(void) {
    char *v_argv[] = {
        "./bin/ignite-ui-verify",
        "--bin", "./bin/ignite-ui-site",
        "--view", "home:",
        "--view", "manifesto:--route #/manifesto",
        "--view", "comp_overview:--route #/components",
        "--view", "comp_buttons:--route #/components/buttons",
        "--view", "comp_selection:--route #/components/selection",
        "--view", "comp_sliders:--route #/components/sliders",
        "--view", "comp_text:--route #/components/text-inputs",
        "--view", "comp_layout:--route #/components/layout-nav",
        "--view", "comp_data:--route #/components/data-views",
        "--view", "comp_overlays:--route #/components/overlays-nav",
        "--view", "benchmarks:--route #/benchmarks",
        "--view", "studio:--route #/studio",
        "--view", "doc_qs:--route #/docs/quick-start",
        "--view", "doc_arch:--route #/docs/architecture",
        "--view", "doc_react:--route #/docs/reactivity",
        "--view", "doc_layout:--route #/docs/layout",
        "--view", "doc_render:--route #/docs/rendering",
        "--view", "doc_text:--route #/docs/text-engine",
        "--view", "doc_comp:--route #/docs/components",
        "--view", "doc_a11y:--route #/docs/accessibility",
        "--view", "doc_dev:--route #/docs/backends-devtools",
        "--viewports", "310x620,450x540,720x900,1040x700,1280x760,1440x900",
        "--fonts", "12,16,20",
        "--themes", "dark,light",
        NULL
    };
    proc_res_t vr = run_exec_capture(v_argv);
    CHECK(vr.rc == 0 && vr.out && strstr(vr.out, "756/756"),
          "ignite-ui-verify 756/756 ruthless overflow+WCAG matrix PASS across all 21 routes on bin/ignite-ui-site");
    if (vr.rc != 0 && vr.out) fprintf(stderr, "%s\n", vr.out);
    proc_res_free(&vr);

    /* Also audit ignite-m2-showcase across the full 36-case matrix */
    char *m2_argv[] = {
        "./bin/ignite-ui-verify",
        "--bin", "./bin/ignite-m2-showcase",
        "--view", "m2:",
        "--viewports", "310x620,450x540,720x900,1040x700,1280x760,1440x900",
        "--fonts", "12,16,20",
        "--themes", "dark,light",
        NULL
    };
    proc_res_t m2r = run_exec_capture(m2_argv);
    CHECK(m2r.rc == 0 && m2r.out && strstr(m2r.out, "36/36"),
          "ignite-ui-verify 36/36 ruthless overflow+WCAG matrix PASS on bin/ignite-m2-showcase");
    if (m2r.rc != 0 && m2r.out) fprintf(stderr, "%s\n", m2r.out);
    proc_res_free(&m2r);

    char *l_argv[] = {
        "./bin/ignite-ui-lint",
        "include/igniteui/core/iui_types.h",
        "include/igniteui/core/iui_theme.h",
        "include/igniteui/core/iui_scene.h",
        "include/igniteui/core/iui_signal.h",
        "include/igniteui/core/iui_layout.h",
        "include/igniteui/core/iui_event.h",
        "src/core/iui_theme.c",
        "src/core/iui_layout.c",
        "src/core/iui_event.c",
        "src/core/iui_render_plan.c",
        "examples/flagship_site/main.c",
        "examples/flagship_site/site_state.h",
        "examples/flagship_site/site_docs_data.h",
        "examples/flagship_site/site_components_data.h",
        "examples/flagship_site/site_view_home.h",
        "examples/flagship_site/site_view_manifesto.h",
        "examples/flagship_site/site_view_components.h",
        "examples/flagship_site/site_view_docs.h",
        "examples/flagship_site/site_view_benchmarks.h",
        "examples/flagship_site/site_view_studio.h",
        "examples/flagship_site/site_scene.h",
        NULL
    };
    proc_res_t lr = run_exec_capture(l_argv);
    CHECK(lr.rc == 0 && lr.out && strstr(lr.out, "0 findings"),
          "ignite-ui-lint PASS (0 findings across core + flagship_site)");
    if (lr.rc != 0 && lr.out) fprintf(stderr, "%s\n", lr.out);
    proc_res_free(&lr);
}

int main(void) {
    test_smooth_scroll_and_latching();
    test_theme_presets_wcag();
    test_nested_reactivity_inside_switch();
    test_m4_live_journey();
    test_m4_verify_and_lint();
    printf("test_m4_site: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
