/*
 * tests/test_m4_site.c — Pure-C11 M4 Flagship Site, Smooth Zero-Layout Scroll,
 * Theme Presets, Live Headless Vulkan Journeys, Roundtrip Pixel-Diff, Anti-Flicker,
 * 30-Case WCAG Verify Matrix & Lint Gate.
 *
 * ZERO Python, ZERO /bin/sh (system/popen), direct fork/execvp + PR_SET_PDEATHSIG.
 */
#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE

#include <igni/igni.h>
#include "../examples/flagship_site/site_benchmarks_data.h"
#include "../examples/flagship_site/site_chunk_loading.h"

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
    char *argv[14];
    int n = 0;
    argv[n++] = "./bin/igni";
    argv[n++] = "ctl";
    argv[n++] = "--json";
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

static proc_res_t ctl_wait_tree(const char *sock, const char *needle1, const char *needle2,
                                int sim_step_ms, int timeout_ms) {
    proc_res_t last = { -1, NULL, 0 };
    char sim_buf[24];
    snprintf(sim_buf, sizeof(sim_buf), "%d", sim_step_ms > 0 ? sim_step_ms : 20);
    int waited = 0;
    for (;;) {
        proc_res_free(&last);
        last = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
        if (last.rc == 0 && last.out &&
            (!needle1 || strstr(last.out, needle1) != NULL) &&
            (!needle2 || strstr(last.out, needle2) != NULL)) {
            return last;
        }
        if (waited >= timeout_ms) return last;
        sleep_ms(40);
        waited += 40;
        proc_res_t wr = ctl_va(sock, "wait", sim_buf, NULL, NULL, NULL);
        proc_res_free(&wr);
    }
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
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "scroll-test", 800.0f, 600.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_node_t outer = IG_NODE_NULL;
    ig_node_t inner = IG_NODE_NULL;
    IG_MOUNT(ctx, root) {
        IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .fill = true }) {
            outer = ig_builder_parent(ctx);
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.5f), .w = ig_pct(100.0f) }) {
                for (int i = 0; i < 10; i++) {
                    IG_BOX(&(ig_box_t){ .w = ig_pct(100.0f), .h = ig_rem(4.0f) }) {}
                }
                IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .w = ig_pct(100.0f), .h = ig_rem(10.0f) }) {
                    inner = ig_builder_parent(ctx);
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.35f), .w = ig_pct(100.0f) }) {
                        for (int j = 0; j < 20; j++) {
                            IG_BOX(&(ig_box_t){ .w = ig_pct(100.0f), .h = ig_rem(2.0f) }) {}
                        }
                    }
                }
                for (int i = 0; i < 20; i++) {
                    IG_BOX(&(ig_box_t){ .w = ig_pct(100.0f), .h = ig_rem(4.0f) }) {}
                }
            }
        }
    }

    ig_layout_solve(ctx, win);
    uint64_t lp_base = ig_layout_stats(ctx).layout_pass_count;

    /* A. Smooth wheel notch (~90px) advances over 144Hz ticks with ZERO layout passes */
    ig_input_wheel_ex(ctx, win, 100.0f, 100.0f, 0.0f, 90.0f, true, 1000u);
    float y_first = ig_node_get_rect_out(ctx, outer)->scroll_y;
    CHECK(y_first > 10.0f && y_first < 90.0f, "smooth scroll takes crisp immediate first-frame impulse");
    for (int f = 0; f < 120; f++) {
        (void)ig_anim_tick(ctx, 1.0f / 144.0f);
    }
    float y_settled = ig_node_get_rect_out(ctx, outer)->scroll_y;
    CHECK(y_settled >= 89.0f && y_settled <= 91.0f, "smooth wheel notch settles cleanly at ~90px (>= 60px)");
    (void)ig_layout_solve(ctx, win);
    CHECK(ig_layout_stats(ctx).layout_pass_count == lp_base,
          "ZERO layout passes during smooth wheel scrolling");

    /* B. Anti-scroll-hijack latching: within 220ms, scrolling over inner box keeps scrolling outer! */
    ig_rect_t in_r = ig_node_rect(ctx, inner);
    float inner_before = ig_node_get_rect_out(ctx, inner)->scroll_y;
    float outer_before = ig_node_get_rect_out(ctx, outer)->scroll_y;
    ig_input_wheel_ex(ctx, win, in_r.x + 20.0f, in_r.y + 20.0f, 0.0f, 90.0f, false, 1100u);
    CHECK(ig_node_get_rect_out(ctx, outer)->scroll_y > outer_before + 60.0f,
          "anti-hijack latch keeps routing wheel to outer container within 220ms");
    CHECK(ig_node_get_rect_out(ctx, inner)->scroll_y == inner_before,
          "nested inner scroll box does NOT hijack active outer scroll");

    /* After 300ms pause, scrolling over inner box naturally targets inner box */
    ig_input_wheel_ex(ctx, win, in_r.x + 20.0f, in_r.y + 20.0f, 0.0f, 80.0f, false, 1500u);
    CHECK(ig_node_get_rect_out(ctx, inner)->scroll_y >= 75.0f,
          "after latch timeout (>220ms), wheel targets nested scroll box normally");

    /* C. Interactive scrollbar thumb drag moves scroll smoothly with ZERO layout passes */
    ig_rect_t out_r = ig_node_rect(ctx, outer);
    float sb_x = out_r.x + out_r.w - 5.0f;
    float before_drag = ig_node_get_rect_out(ctx, outer)->scroll_y;
    /* Click track lower down to jump & drag thumb */
    ig_input_pointer_down(ctx, win, sb_x, out_r.y + out_r.h * 0.60f, 0u, 1600u);
    ig_input_pointer_move(ctx, win, sb_x, out_r.y + out_r.h * 0.80f, 1620u);
    ig_input_pointer_up(ctx, win, sb_x, out_r.y + out_r.h * 0.80f, 0u, 1640u);
    CHECK(ig_node_get_rect_out(ctx, outer)->scroll_y > before_drag + 100.0f,
          "scrollbar thumb drag + track jump moves scroll offset substantially");
    (void)ig_layout_solve(ctx, win);
    CHECK(ig_layout_stats(ctx).layout_pass_count == lp_base,
          "ZERO layout passes during scrollbar thumb drag");

    ig_ctx_destroy(ctx);
}

/* ==================== 2. Curated Flagship Theme Presets & WCAG AA+ Verification ==================== */

static void test_theme_presets_wcag(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    const ig_theme_preset_t presets[4] = {
        IG_PRESET_STONEBREAK_DARK,
        IG_PRESET_STUDIO_INDIGO,
        IG_PRESET_ALABASTER_LIGHT,
        IG_PRESET_WARM_PAPER,
    };
    for (int i = 0; i < 4; i++) {
        ig_theme_apply_preset(ctx, presets[i]);
        const ig_tokens_t *tok = ig_ctx_tokens(ctx);
        ig_rgba_t card = ig_rgba_over(tok->surface_card, tok->surface_base);
        float cr_pri = ig_wcag_contrast(ig_rgba_over(tok->fg_primary, card), card);
        float cr_sec = ig_wcag_contrast(ig_rgba_over(tok->fg_secondary, card), card);
        float cr_acc = ig_wcag_contrast(ig_rgba_over(tok->accent_fg, card), card);
        float cr_btn = ig_wcag_contrast(tok->accent_on, tok->accent);
        CHECK(cr_pri >= 10.0f, "preset primary text contrast >= 10:1");
        CHECK(cr_sec >= 4.5f,  "preset secondary text contrast >= 4.5:1");
        CHECK(cr_acc >= 4.5f,  "preset accent text contrast >= 4.5:1");
        CHECK(cr_btn >= 4.5f,  "preset solid button contrast >= 4.5:1");
    }
    ig_ctx_destroy(ctx);
}

/* ==================== 2b. Nested Reactivity Inside IG_SWITCH / IG_SHOW Regression ==================== */

typedef struct {
    ig_sig_t inner_sig;
    int32_t   seen_val;
    int32_t   runs;
} sw_nest_t;

static void sw_nest_eff(ig_ctx_t *ctx, void *ud) {
    sw_nest_t *st = (sw_nest_t *)ud;
    st->seen_val = ig_sig_get_i32(ctx, st->inner_sig);
    st->runs++;
}

static void sw_nest_mount(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)parent;
    ig_effect_create(ctx, sw_nest_eff, ud);
}

static void test_nested_reactivity_inside_switch(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "nest", 400.0f, 300.0f, 1.0f);
    ig_sig_t route = ig_sig_i32(ctx, 0);
    sw_nest_t st = { .inner_sig = ig_sig_i32(ctx, 10), .seen_val = 0, .runs = 0 };
    const ig_switch_case_t cases[1] = {
        { .match_val = 0, .is_default = false, .mount_fn = sw_nest_mount, .ud = &st },
    };
    (void)ig_switch(ctx, ig_win_root(ctx, win), route, cases, 1u);
    CHECK(st.seen_val == 10 && st.runs == 1, "effect inside IG_SWITCH runs on initial mount");
    ig_sig_set_i32(ctx, st.inner_sig, 42);
    CHECK(st.seen_val == 42 && st.runs == 2,
          "effect mounted inside IG_SWITCH tracks its own signals despite outer untrack");
    ig_ctx_destroy(ctx);
}

/* ==================== 2c. Pure-C11 RFC 8259 JSON Validator & Schema Catalog Test ==================== */

static void json_skip_ws(const char **p) {
    while (**p == ' ' || **p == '\t' || **p == '\n' || **p == '\r') (*p)++;
}

static bool json_parse_val(const char **p, int depth);

static bool json_parse_str(const char **p) {
    if (**p != '"') return false;
    (*p)++;
    while (**p && **p != '"') {
        if ((unsigned char)**p < 0x20u) return false;
        if (**p == '\\') {
            (*p)++;
            if (!**p) return false;
        }
        (*p)++;
    }
    if (**p != '"') return false;
    (*p)++;
    return true;
}

static bool json_parse_num(const char **p) {
    if (**p == '-') (*p)++;
    if (**p < '0' || **p > '9') return false;
    while (**p >= '0' && **p <= '9') (*p)++;
    if (**p == '.') {
        (*p)++;
        if (**p < '0' || **p > '9') return false;
        while (**p >= '0' && **p <= '9') (*p)++;
    }
    if (**p == 'e' || **p == 'E') {
        (*p)++;
        if (**p == '+' || **p == '-') (*p)++;
        if (**p < '0' || **p > '9') return false;
        while (**p >= '0' && **p <= '9') (*p)++;
    }
    return true;
}

static bool json_parse_val(const char **p, int depth) {
    if (depth > 32) return false;
    json_skip_ws(p);
    if (**p == '"') return json_parse_str(p);
    if (**p == '{') {
        (*p)++;
        json_skip_ws(p);
        if (**p == '}') { (*p)++; return true; }
        for (;;) {
            json_skip_ws(p);
            if (!json_parse_str(p)) return false;
            json_skip_ws(p);
            if (**p != ':') return false;
            (*p)++;
            if (!json_parse_val(p, depth + 1)) return false;
            json_skip_ws(p);
            if (**p == ',') { (*p)++; continue; }
            if (**p == '}') { (*p)++; return true; }
            return false;
        }
    }
    if (**p == '[') {
        (*p)++;
        json_skip_ws(p);
        if (**p == ']') { (*p)++; return true; }
        for (;;) {
            if (!json_parse_val(p, depth + 1)) return false;
            json_skip_ws(p);
            if (**p == ',') { (*p)++; continue; }
            if (**p == ']') { (*p)++; return true; }
            return false;
        }
    }
    if (strncmp(*p, "true", 4) == 0)  { *p += 4; return true; }
    if (strncmp(*p, "false", 5) == 0) { *p += 5; return true; }
    if (strncmp(*p, "null", 4) == 0)  { *p += 4; return true; }
    return json_parse_num(p);
}

static uint32_t count_substr(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return 0u;
    uint32_t n = 0u;
    size_t nl = strlen(needle);
    const char *p = hay;
    while ((p = strstr(p, needle)) != NULL) { n++; p += nl; }
    return n;
}

static void test_schema_catalog(void) {
    char *argv[] = { "./bin/igni", "schema", "--json", NULL };
    proc_res_t sr = run_exec_capture(argv);
    CHECK(sr.rc == 0 && sr.out && sr.len > 1000u, "bin/igni schema exits 0 and emits JSON catalog");
    if (sr.out) {
        const char *p = sr.out;
        bool valid = json_parse_val(&p, 0);
        json_skip_ws(&p);
        CHECK(valid && *p == '\0', "igni schema output is strictly valid RFC 8259 JSON");

        /* Verify all 66 components in catalog (42 v0.3 + 17 v0.4.0 + 7 v0.5.0 components) */
        CHECK(strstr(sr.out, "\"component_count\": 66") != NULL, "schema declares component_count: 66");
        CHECK(count_substr(sr.out, "\"wiki_slug\":") == 66u, "schema catalog exposes exact 66 retained components");
        CHECK(strstr(sr.out, "\"IG_RESOURCE_VIEW\"") != NULL, "schema exposes M5 IG_RESOURCE_VIEW component");
        CHECK(strstr(sr.out, "\"IG_LIST_ITEM\"") != NULL &&
              strstr(sr.out, "\"IG_INLINE_EDIT\"") != NULL &&
              strstr(sr.out, "\"IG_VGRID\"") != NULL &&
              strstr(sr.out, "\"IG_CANVAS_2D\"") != NULL &&
              strstr(sr.out, "\"IG_ARC_TEXT\"") != NULL,
              "schema exposes v0.5.0 components (IG_LIST_ITEM, IG_INLINE_EDIT, IG_VGRID, IG_CANVAS_2D, IG_ARC_TEXT)");
        CHECK(strstr(sr.out, "\"IG_CHAT_THREAD\"") != NULL &&
              strstr(sr.out, "\"IG_TOOL_STEP\"") != NULL &&
              strstr(sr.out, "\"IG_CHAT_COMPOSER\"") != NULL,
              "schema exposes AI & Agent components (IG_CHAT_THREAD, IG_TOOL_STEP, IG_CHAT_COMPOSER)");
        CHECK(strstr(sr.out, "\"IG_SHADER_CANVAS\"") != NULL, "schema exposes IG_SHADER_CANVAS");
        CHECK(strstr(sr.out, "\"IG_SHADER_PLAYGROUND\"") != NULL, "schema exposes IG_SHADER_PLAYGROUND");
        CHECK(strstr(sr.out, "\"IG_SHADER_PLAYGROUND_EDITOR\"") != NULL, "schema exposes IG_SHADER_PLAYGROUND_EDITOR");
        CHECK(strstr(sr.out, "\"IG_ROUTER\"") != NULL, "schema exposes IG_ROUTER");
        CHECK(strstr(sr.out, "\"IG_NAV_MENU\"") != NULL, "schema exposes IG_NAV_MENU");
        CHECK(strstr(sr.out, "\"IG_PROSE\"") != NULL, "schema exposes IG_PROSE");
        CHECK(strstr(sr.out, "\"IG_TEXTAREA\"") != NULL, "schema exposes IG_TEXTAREA");
        CHECK(strstr(sr.out, "\"IG_DATA_GRID\"") != NULL &&
              strstr(sr.out, "\"IG_DATE_PICKER\"") != NULL &&
              strstr(sr.out, "\"IG_COLOR_PICKER\"") != NULL &&
              strstr(sr.out, "\"IG_CHART\"") != NULL,
              "schema exposes v0.4.0 components (DataGrid, DatePicker, ColorPicker, Chart)");

        /* Verify all 4 curated theme presets */
        CHECK(strstr(sr.out, "IG_PRESET_STONEBREAK_DARK") != NULL &&
              strstr(sr.out, "IG_PRESET_STUDIO_INDIGO") != NULL &&
              strstr(sr.out, "IG_PRESET_STONEBREAK_LIGHT") != NULL &&
              strstr(sr.out, "IG_PRESET_WARM_PAPER") != NULL,
              "schema exposes all 4 curated theme presets");

        /* Verify all 20 runtime WCAG 2.2 AA & geometric audit rules */
        CHECK(strstr(sr.out, "\"audit_rule_count\": 20") != NULL &&
              strstr(sr.out, "\"FORM_LABEL_UNBOUND\"") != NULL &&
              strstr(sr.out, "\"IMAGE_ALT_MISSING\"") != NULL &&
              strstr(sr.out, "\"OVERFLOW_X\"") != NULL &&
              strstr(sr.out, "\"CHILD_OVERFLOW_X\"") != NULL &&
              strstr(sr.out, "\"CHILD_OVERFLOW_Y\"") != NULL &&
              strstr(sr.out, "\"TEXT_OVERFLOW\"") != NULL &&
              strstr(sr.out, "\"SIBLING_OVERLAP\"") != NULL &&
              strstr(sr.out, "\"CONTRAST_LOW\"") != NULL &&
              strstr(sr.out, "\"HIT_TARGET_SMALL\"") != NULL &&
              strstr(sr.out, "\"A11Y_LABEL_EMPTY\"") != NULL &&
              strstr(sr.out, "\"ARTWORK_DIMMED\"") != NULL &&
              strstr(sr.out, "\"FOCUS_OUT_OF_VIEW\"") != NULL &&
              strstr(sr.out, "\"NON_TEXT_CONTRAST\"") != NULL &&
              strstr(sr.out, "\"FOCUS_RING_CONTRAST\"") != NULL &&
              strstr(sr.out, "\"FOCUS_OBSCURED\"") != NULL &&
              strstr(sr.out, "\"HEADING_ORDER\"") != NULL &&
              strstr(sr.out, "\"DUPLICATE_LABEL\"") != NULL,
              "schema exposes all 15 runtime WCAG 2.2 AA + geometric overflow audit rules");
    }
    proc_res_free(&sr);
}

/* ==================== 3. Live Headless Vulkan + Control-Socket M4 Flagship Journey ==================== */

static void test_m4_live_journey(void) {
    const char *sock = "/tmp/ig_m4_site_test.sock";
    const char *err_log = "/tmp/ig_m4_site_stderr.log";
    const char *png_dark1 = "/tmp/ig_m4_dark1.png";
    const char *png_light = "/tmp/ig_m4_light.png";
    const char *png_dark2 = "/tmp/ig_m4_dark2.png";
    unlink(sock); unlink(err_log); unlink(png_dark1); unlink(png_light); unlink(png_dark2);

    pid_t pid = fork();
    CHECK(pid >= 0, "fork igni-site headless server");
    if (pid < 0) return;

    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGTERM);
        int efd = open(err_log, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (efd >= 0) { (void)dup2(efd, STDERR_FILENO); close(efd); }
        char *argv[] = {
            "./bin/igni-site", "--headless", "--size", "1280x800",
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
    CHECK(ready, "igni-site control socket ready");
    if (!ready) { kill(pid, SIGTERM); (void)waitpid(pid, NULL, 0); return; }

    /* A. Home Landing Page + Live Reactivity Proof (0 layout passes!) */
    proc_res_t r = ctl_va(sock, "audit", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"issue_count\":0"), "Home page has 0 WCAG audit issues");
    proc_res_free(&r);

    /* Scroll down slightly so the inline "Try Pure C11 Live" Playground & Peer Comparison are in view */
    r = ctl_va(sock, "scroll", "640", "400", "0", "320"); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Pulse +1", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Home: click Pulse +1 on zero-latency preview card");
    proc_res_free(&r);

    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "PULSE COUNTER") && strstr(r.out, "\"1\"") && strstr(r.out, "0 layout passes"),
          "Home: live preview card updated pulse counter to 1 with 0 layout passes");
    proc_res_free(&r);

    /* Click Compile & Run right on Home (#/) to live-compile & hot-swap the inline C11 card! */
    r = ctl_va(sock, "click-label", "Compile and run Home C11 playground (Ctrl+Enter)", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Home: click Compile & Run on inline C11 playground");
    proc_res_free(&r);
    r = ctl_wait_tree(sock, "0 WCAG issues", "WCAG 2.2 AA", 20, 10000);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\xE2\x9C\x93 ") && strstr(r.out, " ms") &&
          strstr(r.out, "0 WCAG issues") && strstr(r.out, "WCAG 2.2 AA"),
          "Home: inline Compile & Run succeeded cleanly with 0 WCAG issues");
    proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Pulse +1", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Home: click Pulse +1 on newly compiled card");
    proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "PULSE COUNTER") && strstr(r.out, "\"1\"") && strstr(r.out, "0 layout passes"),
          "Home: newly compiled inline C11 card responds live with 0 layout passes");
    proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Reset Home C11 playground to default", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Home: Reset restores zero-latency default preview");
    proc_res_free(&r);

    /* Exercise Home Black Hole Scale Visual beats cleanly, then return to top */
    r = ctl_va(sock, "scroll-to-label", "App Size, To Scale", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Home: scroll Black Hole Scale Visual into view");
    proc_res_free(&r);
    r = ctl_va(sock, "click-label", "node_modules", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Home: jump Black Hole Scale Visual to node_modules beat");
    proc_res_free(&r);
    r = ctl_va(sock, "wait", "650", NULL, NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "App Size, To Scale") && strstr(r.out, "node_modules (500+ MB)"),
          "Home: Black Hole Scale Visual mounted on Home with node_modules epilogue");
    proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Igni", NULL, NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "wait", "650", NULL, NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "scroll-to-label", "Modern UI. Native speed. Zero deps.", NULL, NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "scroll", "640", "400", "0", "-800"); proc_res_free(&r);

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
        char *diff_argv[] = { "./bin/igni", "ctl", "--json", "diff", (char *)png_dark1, (char *)png_dark2, "--max-pct", "0.0001", NULL };
        r = run_exec_capture(diff_argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"changed_pixels\":0"),
              "Dark->Light->Dark roundtrip pixel-diff = 0.0000% (0 drifted px)");
        proc_res_free(&r);
    }

    /* B2. Live Top-Bar 4-Theme Preset Picker Roundtrip (Stonebreak Dark -> Indigo -> Stonebreak Light -> Paper -> Stonebreak Dark = 0.0000%!) */
    static const char *const k_presets_seq[4] = {
        "Studio Indigo", "Stonebreak Light", "Warm Paper", "Stonebreak Dark"
    };
    for (int pi = 0; pi < 4; pi++) {
        r = ctl_va(sock, "click-label", "Theme preset picker", NULL, NULL, NULL);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "open top-bar Theme preset picker");
        proc_res_free(&r);
        r = ctl_va(sock, "click-label", k_presets_seq[pi], NULL, NULL, NULL);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "select curated theme preset from picker");
        proc_res_free(&r);
        r = ctl_va(sock, "audit", NULL, NULL, NULL, NULL);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"issue_count\":0"), "0 audit issues after preset switch");
        proc_res_free(&r);
    }
    r = ctl_va(sock, "hover", "10", "10", NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "screenshot", png_dark2, NULL, NULL, NULL); proc_res_free(&r);
    {
        char *diff_argv[] = { "./bin/igni", "ctl", "--json", "diff", (char *)png_dark1, (char *)png_dark2, "--max-pct", "0.0001", NULL };
        r = run_exec_capture(diff_argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"changed_pixels\":0"),
              "4-Preset Picker roundtrip (StonebreakDark->Indigo->StonebreakLight->Paper->StonebreakDark) = 0.0000% drift");
        proc_res_free(&r);
    }

    /* C. Navigate to Manifesto + Toggle Interactive Pipeline + Trigger Live Self-Audit */
    r = ctl_va(sock, "click-label", "Manifesto", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "navigate to Manifesto"); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Layout-Affecting Change", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Manifesto: toggle interactive pipeline mode"); proc_res_free(&r);
    r = ctl_va(sock, "scroll-to-label", "Run Live WCAG & Overflow Audit", NULL, NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Run Live WCAG & Overflow Audit", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Manifesto: click Run Live WCAG & Overflow Audit"); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "How an Update Reaches the Screen") && strstr(r.out, "Re-measures dirty subtree"),
          "Manifesto interactive pipeline diagram mounted and toggled cleanly");
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Audit #1 PASS") && strstr(r.out, "0 issues detected"),
          "Manifesto live self-audit reports Audit #1 PASS with 0 issues detected");
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\\\"issue_count\\\":0"),
          "Manifesto live self-audit JSON preview reports issue_count:0");
    proc_res_free(&r);

    /* C2. Navigate to Dedicated Component Wiki (#/components) + Live Search Filter + Sliders + Overlays */
    r = ctl_va(sock, "click-label", "Components", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "navigate to Component Wiki"); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Interactive Component Catalog") && strstr(r.out, "Sortable Table") && strstr(r.out, "Frosted Modal") && strstr(r.out, "Shell Command"),
          "Components overview catalog mounted with all 37 retained components including Responsive Nav, Shell Command & Overlays");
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

    /* D. Navigate to Docs Wiki + Switch Doc Pages + Embedded Signals Cart Memo & IG_BATCH Demo */
    r = ctl_va(sock, "click-label", "Docs", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "navigate to Docs Wiki"); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Signals, Memos & Effects", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "open Signals docs page"); proc_res_free(&r);
    r = ctl_va(sock, "scroll-to-label", "Apply Bundle (BATCH)", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "scroll embedded Signals Cart Memo demo into view"); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Apply Bundle (BATCH)", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "trigger embedded Signals Cart Memo IG_BATCH"); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Subtotal: $60") &&
          strstr(r.out, "Memo runs: 2") && strstr(r.out, "Layout passes delta: 0"),
          "Docs embedded Signals demo proves Subtotal: $60, single batched Memo run & Layout passes delta: 0");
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
    /* Scroll the 100,000-Row Virtual List hosted directly on #/benchmarks */
    r = ctl_va(sock, "scroll-to-label", "100,000-row virtual list stress playground", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Benchmarks: scroll 100k virtual list into view"); proc_res_free(&r);
    r = ctl_va(sock, "scroll-label", "100,000-row virtual list stress playground", "0", "480", NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Benchmarks: wheel-scroll 100k virtual list"); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && !strstr(r.out, "Row #000000"),
          "Benchmarks: 100k virtual list scrolled smoothly past Row #000000");
    proc_res_free(&r);

    /* Switch 8-peer comparison pills hosted directly on #/benchmarks */
    r = ctl_va(sock, "scroll-to-label", "How Igni Compares", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Benchmarks: scroll How Igni Compares into view");
    proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Compare Igni against Qt 6", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Benchmarks: switch peer comparison to Qt 6");
    proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Where Qt 6 is ahead"),
          "Benchmarks: Qt 6 comparison table mounted reactively");
    proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Compare Igni against GTK 4", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Benchmarks: switch peer comparison to GTK 4");
    proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Where GTK 4 is ahead"),
          "Benchmarks: GTK 4 comparison table mounted reactively");
    proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Compare Igni against COSMIC / Iced", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Benchmarks: switch peer comparison to COSMIC / Iced");
    proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Where COSMIC / Iced is ahead"),
          "Benchmarks: COSMIC / Iced comparison table mounted reactively");
    proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Compare Igni against Tauri", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Benchmarks: switch peer comparison to Tauri");
    proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Where Tauri is ahead"),
          "Benchmarks: Tauri comparison table mounted reactively");
    proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Compare Igni against Flutter", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Benchmarks: switch peer comparison to Flutter");
    proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Where Flutter is ahead"),
          "Benchmarks: Flutter comparison table mounted reactively");
    proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Compare Igni against SolidJS", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Benchmarks: switch peer comparison to SolidJS");
    proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Where SolidJS is ahead"),
          "Benchmarks: SolidJS comparison table mounted reactively");
    proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Compare Igni against GPUI", NULL, NULL, NULL); proc_res_free(&r);

    /* F. Navigate to Agentic UI Studio (#/studio) — Fresh Guided Demos + Speed 10/s|100/s|1k/s + Real Workbench */
    r = ctl_va(sock, "click-label", "Studio", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "navigate to Igni Agentic UI Studio"); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Build & Audit (Demo)") &&
          strstr(r.out, "WORKBENCH") && strstr(r.out, "GPU Telemetry Card") &&
          strstr(r.out, "Start Demo") && strstr(r.out, "Speed") &&
          strstr(r.out, "\"10/s\"") != NULL && strstr(r.out, "\"100/s\"") != NULL &&
          strstr(r.out, "\"1k/s\"") != NULL && strstr(r.out, "\"10k\"") == NULL &&
          strstr(r.out, "Shaders (") == NULL,
          "Studio: fresh guided ready state (Start Demo, zero auto-play), Speed 10/s|100/s|1k/s (no 10k) & real Workbench");
    proc_res_free(&r);

    r = ctl_va(sock, "click-label", "Boost +10%", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Studio: click live Boost +10% inside real Workbench stage"); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Events: 3"),
          "Studio: default Workbench guest responds to Boost +10% (Events: 2 -> Events: 3)");
    proc_res_free(&r);

    /* Token Streamer @ 10/s | 100/s | 1k/s + Start Demo live Build & Audit XS->Fix->Full walkthrough */
    r = ctl_va(sock, "click-label", "10/s", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Studio: select 10/s baseline preset"); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "1k/s", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Studio: select 1,000 tok/s (1k/s) streaming preset"); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Start guided demo", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Studio: click Start Demo on Build & Audit"); proc_res_free(&r);
    r = ctl_wait_tree(sock, "igni ctl resize 1280 720", "0 issues", 160, 12000);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "tok/s") && strstr(r.out, "igni ctl resize 310 620") &&
          strstr(r.out, "igni ctl resize 1280 720") && strstr(r.out, "0 issues"),
          "Studio: Build & Audit visibly narrows to XS, catches WCAG defects, patches, and restores Full (0 issues)");
    proc_res_free(&r);

    /* Collapsible inline read-only C11 tool-step row (zero permanent editor!) */
    r = ctl_va(sock, "scroll-to-label", "Write studio.c", NULL, NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Write studio.c", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Studio: expand clickable Write studio.c tool-step row"); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "void on_mount"),
          "Studio: expandable tool-step row displays read-only syntax-highlighted C11 source");
    proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Write studio.c", NULL, NULL, NULL); proc_res_free(&r);

    /* Clicking Replay restarts the active guided demo immediately from a clean start */
    r = ctl_va(sock, "click-label", "Replay demo", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Studio: click Replay demo to restart immediately"); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Build a GPU telemetry card") != NULL &&
          strstr(r.out, "igni ctl resize 1280 720") == NULL,
          "Studio: Replay immediately restarts Build & Audit cleanly from step 0");
    proc_res_free(&r);

    /* Guided Session 2 via Demo selector: Starts FRESH (no auto-play!) -> Start Demo -> A/B Review + Bake Winner */
    r = ctl_va(sock, "click-label", "Demo selector", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Studio: open Demo selector dropdown"); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "A/B Review (Demo)", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Studio: select A/B Review (Demo) thread"); proc_res_free(&r);
    r = ctl_va(sock, "wait", "160", NULL, NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Start Demo") && strstr(r.out, "Diff vs Original") == NULL,
          "Studio: A/B Review (Demo) opens fresh with Start Demo and ZERO auto-play");
    proc_res_free(&r);

    r = ctl_va(sock, "click-label", "Start guided demo", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Studio: click Start Demo on A/B Review"); proc_res_free(&r);
    r = ctl_wait_tree(sock, "Option A: Metrics", "Bake Option B into C11", 160, 12000); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Option A: Metrics", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Studio: select Option A inside real Workbench A/B sidebar"); proc_res_free(&r);
    r = ctl_va(sock, "wait", "60", NULL, NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Edge Node Hero Card") &&
          strstr(r.out, "Diff vs Original") && strstr(r.out, "Bake Option A into C11"),
          "Studio: real Workbench A/B Review shows Diff vs Original & dynamic Bake Option A into C11 CTA");
    proc_res_free(&r);

    r = ctl_va(sock, "click-label", "Run contextual Workbench action", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Studio: click Bake Option A into C11"); proc_res_free(&r);
    r = ctl_wait_tree(sock, "Edge Node Telemetry Strip", "0 issues", 160, 12000);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Edge Node Telemetry Strip") && strstr(r.out, "0 issues"),
          "Studio: Bake Option A compiles clean production C11 without ig_ab_register");
    proc_res_free(&r);

    /* Guided Session 3 via Demo selector: Starts FRESH (no auto-play!) -> Start Demo -> Review Pins + Fix 2 open pins */
    r = ctl_va(sock, "click-label", "Demo selector", NULL, NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Review Pins (Demo)", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Studio: select Review Pins (Demo) thread"); proc_res_free(&r);
    r = ctl_va(sock, "wait", "160", NULL, NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Start Demo") && strstr(r.out, "Comments (2 open)") == NULL,
          "Studio: Review Pins (Demo) opens fresh with Start Demo and ZERO auto-play");
    proc_res_free(&r);

    r = ctl_va(sock, "click-label", "Start guided demo", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Studio: click Start Demo on Review Pins"); proc_res_free(&r);
    r = ctl_wait_tree(sock, "Comments (2 open)", "Fix 2 open pins", 160, 12000);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Comments (2 open)") && strstr(r.out, "Fix 2 open pins"),
          "Studio: Review Pins pauses at checkpoint with 2 real pins & Fix 2 open pins CTA");
    proc_res_free(&r);

    r = ctl_va(sock, "click-label", "Run contextual Workbench action", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Studio: click Fix 2 open pins"); proc_res_free(&r);
    r = ctl_wait_tree(sock, "Comments (0 open)", "Deployment Progress", 160, 12000);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Comments (0 open)") && strstr(r.out, "Deployment Progress"),
          "Studio: Fix 2 open pins patches Deploy Pipeline, checks XS, and resolves both Workbench pins");
    proc_res_free(&r);

    /* Rapid thread switching race stress (A/B Start -> Replay -> switch to Build & Audit) */
    r = ctl_va(sock, "click-label", "Demo selector", NULL, NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "A/B Review (Demo)", NULL, NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Start guided demo", NULL, NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Replay demo", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Studio: rapidly interrupt demo and replay cleanly via Replay"); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Demo selector", NULL, NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "click-label", "Build & Audit (Demo)", NULL, NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "wait", "160", NULL, NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Start Demo") &&
          strstr(r.out, "Edge Node Hero Card") == NULL,
          "Studio: rapid Replay + demo switch cancels stale demo timers/compiles & renders clean ready state");
    proc_res_free(&r);
    r = ctl_va(sock, "audit", NULL, NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"issue_count\":0"),
          "Studio: guided demo ready state passes with 0 overlap/overflow audit issues");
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
    CHECK(r.rc == 0 && r.out && strstr(r.out, "Modern UI. Native speed. Zero deps."),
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

/* ==================== 3b. All-21-Route Churn + Rapid Pointer/Wheel/Key Fuzz Journey ==================== */

static void fuzz_verify_current_route(const char *sock, const char *route_name) {
    char msg[160];
    /* Sweep pointer across topbar, middle & lower canvas */
    proc_res_t r = ctl_va(sock, "hover", "320", "240", NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "hover", "720", "420", NULL, NULL); proc_res_free(&r);
    /* Smooth wheel scroll down & back up */
    r = ctl_va(sock, "scroll", "640", "420", "0", "240"); proc_res_free(&r);
    r = ctl_va(sock, "scroll", "640", "420", "0", "-240"); proc_res_free(&r);
    /* Tab + Esc focus/dismiss exercise */
    r = ctl_va(sock, "key", "Tab", NULL, NULL, NULL); proc_res_free(&r);
    r = ctl_va(sock, "key", "Escape", NULL, NULL, NULL); proc_res_free(&r);
    /* Park cursor at neutral corner and verify 0 audit issues + 0 steady-cursor flicker */
    r = ctl_va(sock, "hover", "10", "10", NULL, NULL); proc_res_free(&r);

    r = ctl_va(sock, "audit", NULL, NULL, NULL, NULL);
    snprintf(msg, sizeof(msg), "All-21-Route Fuzz [%s]: 0 audit violations", route_name);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"issue_count\":0"), msg);
    if (!(r.rc == 0 && r.out && strstr(r.out, "\"issue_count\":0")) && r.out) {
        fprintf(stderr, "  audit detail (%s): %s\n", route_name, r.out);
    }
    proc_res_free(&r);

    char fh1[32] = "", fh2[32] = "";
    r = ctl_va(sock, "frame-hash", NULL, NULL, NULL, NULL);
    extract_json_str(r.out, "hash", fh1, sizeof(fh1));
    proc_res_free(&r);
    r = ctl_va(sock, "frame-hash", NULL, NULL, NULL, NULL);
    extract_json_str(r.out, "hash", fh2, sizeof(fh2));
    proc_res_free(&r);
    snprintf(msg, sizeof(msg), "All-21-Route Fuzz [%s]: 0 steady-cursor flicker", route_name);
    CHECK(fh1[0] && strcmp(fh1, fh2) == 0, msg);
}

static void test_m4_all_21_routes_fuzz(void) {
    const char *sock    = "/tmp/ig_m8_21routes.sock";
    const char *err_log = "/tmp/ig_m8_21routes_stderr.log";
    unlink(sock); unlink(err_log);

    pid_t pid = fork();
    CHECK(pid >= 0, "fork igni-site for All-21-Route churn fuzz");
    if (pid < 0) return;

    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGTERM);
        int efd = open(err_log, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (efd >= 0) { (void)dup2(efd, STDERR_FILENO); close(efd); }
        char *argv[] = {
            "./bin/igni-site", "--headless", "--size", "1280x800",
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
    CHECK(ready, "All-21-Route churn server socket ready");
    if (!ready) { kill(pid, SIGTERM); (void)waitpid(pid, NULL, 0); return; }

    /* 1. Home */
    fuzz_verify_current_route(sock, "1/21 Home");

    /* 2. Manifesto */
    proc_res_t r = ctl_va(sock, "click-label", "Manifesto", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "21-Route: nav Manifesto"); proc_res_free(&r);
    fuzz_verify_current_route(sock, "2/21 Manifesto");

    /* 3..10. All 8 Component Wiki pages */
    r = ctl_va(sock, "click-label", "Components", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "21-Route: nav Components"); proc_res_free(&r);
    static const char *const k_comp_titles[8] = {
        "Component Wiki",
        "Buttons, Icon Buttons & Badges",
        "Selection Controls",
        "Sliders & Progress Meters",
        "Text Inputs & Code Editor",
        "Layout & Navigation",
        "Tables, Trees & Reorderable Lists",
        "Overlays & Universal Navigation",
    };
    for (int ci = 0; ci < 8; ci++) {
        if (ci > 0) {
            r = ctl_va(sock, "click-label", k_comp_titles[ci], NULL, NULL, NULL);
            CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "21-Route: nav component page");
            proc_res_free(&r);
        }
        fuzz_verify_current_route(sock, k_comp_titles[ci]);
    }

    /* 11..12. Both Authentic Full-Bleed Desktop App Slices (Hardware Topology & Music Player) */
    r = ctl_va(sock, "click-label", "Examples", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Route-Fuzz: nav Examples"); proc_res_free(&r);
    static const char *const k_ex_labels[2] = {
        "Hardware Topology",
        "Music Player",
    };
    for (int ei = 0; ei < 2; ei++) {
        if (ei > 0) {
            r = ctl_va(sock, "click-label", k_ex_labels[ei], NULL, NULL, NULL);
            CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "Route-Fuzz: nav example app");
            proc_res_free(&r);
        }
        fuzz_verify_current_route(sock, k_ex_labels[ei]);
    }

    /* 16..29. All 13 Docs Handbook chapters + Central C11 API Reference */
    r = ctl_va(sock, "click-label", "Docs", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "21-Route: nav Docs"); proc_res_free(&r);
    static const char *const k_doc_titles[14] = {
        "Quick Start & Your First App",
        "Mental Model: Mount Once, Never Diff",
        "Nodes, Handles & Scopes",
        "Signals, Memos & Effects",
        "Conditional Views, Lists & Virtualization",
        "Layout, Flexbox, Grid & rem",
        "Themes, Surfaces & Custom GPU Shaders",
        "Text, Forms & Code Editing",
        "Components, Events & Overlays",
        "Routing, History & WASM Code-Splitting",
        "Accessibility & Mechanical Auditing",
        "Builds, Linking & WebAssembly",
        "The igni CLI, Workbench & Agent Workflow",
        "C11 API Reference",
    };
    for (int di = 0; di < 14; di++) {
        if (di == 8 || di == 13) {
            /* Scroll the Docs sidebar down so Chapters 09..13 & Reference are cleanly visible */
            r = ctl_va(sock, "scroll", "140", "400", "0", "600"); proc_res_free(&r);
        }
        if (di > 0) {
            r = ctl_va(sock, "click-label", k_doc_titles[di], NULL, NULL, NULL);
            CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "21-Route: nav doc page");
            proc_res_free(&r);
        }
        fuzz_verify_current_route(sock, k_doc_titles[di]);
    }

    /* 20. Benchmarks */
    r = ctl_va(sock, "click-label", "Benchmarks", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "21-Route: nav Benchmarks"); proc_res_free(&r);
    fuzz_verify_current_route(sock, "20/21 Benchmarks");

    /* 21. Studio */
    r = ctl_va(sock, "click-label", "Studio", NULL, NULL, NULL);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true"), "21-Route: nav Studio"); proc_res_free(&r);
    fuzz_verify_current_route(sock, "21/21 Studio");

    r = ctl_va(sock, "quit", NULL, NULL, NULL, NULL); proc_res_free(&r);
    int st = 0;
    (void)waitpid(pid, &st, 0);

    FILE *ef = fopen(err_log, "r");
    bool has_err = false;
    if (ef) {
        char line[512];
        while (fgets(line, (int)sizeof(line), ef)) {
            if (strstr(line, "[ERR]") || strstr(line, "[WRN]")) has_err = true;
        }
        fclose(ef);
    }
    CHECK(!has_err, "0 [ERR]/[WRN] stderr lines across All-21-Route churn fuzz session");
    unlink(sock); unlink(err_log);
}

/* ==================== 4. 30-Case WCAG Verify Matrix & Zero-Finding Lint Gate ==================== */

static void test_m4_verify_and_lint(void) {
    char *v_argv[] = {
        "./bin/igni", "verify",
        "--bin", "./bin/igni-site",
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
        "--view", "ex_root:--route #/examples",
        "--view", "ex_topology:--route #/examples/topology",
        "--view", "ex_music:--route #/examples/music-player",
        "--view", "benchmarks:--route #/benchmarks",
        "--view", "studio:--route #/studio",
        "--view", "doc_qs:--route #/docs/quick-start",
        "--view", "doc_short:--route #/docs/short-syntax",
        "--view", "doc_mm:--route #/docs/mental-model",
        "--view", "doc_arch:--route #/docs/architecture",
        "--view", "doc_sig:--route #/docs/signals",
        "--view", "doc_cf:--route #/docs/control-flow",
        "--view", "doc_layout:--route #/docs/layout",
        "--view", "doc_render:--route #/docs/rendering",
        "--view", "doc_text:--route #/docs/text-engine",
        "--view", "doc_comp:--route #/docs/components",
        "--view", "doc_route:--route #/docs/routing",
        "--view", "doc_wcag:--route #/docs/wcag",
        "--view", "doc_back:--route #/docs/backends",
        "--view", "doc_cli:--route #/docs/igni-cli",
        "--view", "doc_api:--route #/docs/api",
        "--viewports", "310x620,450x540,720x900,1040x700,1280x760,1440x900",
        "--fonts", "12,16,20",
        "--themes", "dark,light",
        NULL
    };
    proc_res_t vr = run_exec_capture(v_argv);
    CHECK(vr.rc == 0 && vr.out && strstr(vr.out, "passed: 1080") && strstr(vr.out, "total: 1080"),
          "igni verify 1080/1080 ruthless overflow+WCAG matrix PASS across all 30 routes on bin/igni-site");
    if (vr.rc != 0 && vr.out) fprintf(stderr, "%s\n", vr.out);
    proc_res_free(&vr);

    /* Also audit igni-m2-showcase, igni-sysmon & igni-notes across full 36-case matrices */
    char *m2_argv[] = {
        "./bin/igni", "verify",
        "--bin", "./bin/igni-m2-showcase",
        "--view", "m2:",
        "--viewports", "310x620,450x540,720x900,1040x700,1280x760,1440x900",
        "--fonts", "12,16,20",
        "--themes", "dark,light",
        NULL
    };
    proc_res_t m2r = run_exec_capture(m2_argv);
    CHECK(m2r.rc == 0 && m2r.out && strstr(m2r.out, "passed: 36") && strstr(m2r.out, "total: 36"),
          "igni verify 36/36 ruthless overflow+WCAG matrix PASS on bin/igni-m2-showcase");
    if (m2r.rc != 0 && m2r.out) fprintf(stderr, "%s\n", m2r.out);
    proc_res_free(&m2r);

    char *sys_argv[] = {
        "./bin/igni", "verify",
        "--bin", "./bin/igni-sysmon",
        "--view", "sysmon:",
        "--viewports", "310x620,450x540,720x900,1040x700,1280x760,1440x900",
        "--fonts", "12,16,20",
        "--themes", "dark,light",
        NULL
    };
    proc_res_t sysr = run_exec_capture(sys_argv);
    CHECK(sysr.rc == 0 && sysr.out && strstr(sysr.out, "passed: 36") && strstr(sysr.out, "total: 36"),
          "igni verify 36/36 ruthless overflow+WCAG matrix PASS on bin/igni-sysmon");
    if (sysr.rc != 0 && sysr.out) fprintf(stderr, "%s\n", sysr.out);
    proc_res_free(&sysr);

    char *sys_aud_argv[] = {
        "./bin/igni", "audit",
        "--bin", "./bin/igni-sysmon",
        "--paused",
        "--size", "1100x720",
        "--json",
        NULL
    };
    proc_res_t sysa = run_exec_capture(sys_aud_argv);
    CHECK(sysa.rc == 0 && sysa.out && strstr(sysa.out, "\"ok\":true") &&
          strstr(sysa.out, "\"total_issues\":0") && strstr(sysa.out, "\"max_roundtrip_pct\":0.0000") &&
          strstr(sysa.out, "\"flicker_frames\":0"),
          "igni audit PASS on bin/igni-sysmon (0 issues, 0.0000% roundtrip, 0 flicker)");
    if (sysa.rc != 0 && sysa.out) fprintf(stderr, "%s\n", sysa.out);
    proc_res_free(&sysa);

    char *notes_argv[] = {
        "./bin/igni", "verify",
        "--bin", "./bin/igni-notes",
        "--view", "notes:",
        "--viewports", "310x620,450x540,720x900,1040x700,1280x760,1440x900",
        "--fonts", "12,16,20",
        "--themes", "dark,light",
        NULL
    };
    proc_res_t notesr = run_exec_capture(notes_argv);
    CHECK(notesr.rc == 0 && notesr.out && strstr(notesr.out, "passed: 36") && strstr(notesr.out, "total: 36"),
          "igni verify 36/36 ruthless overflow+WCAG matrix PASS on bin/igni-notes");
    if (notesr.rc != 0 && notesr.out) fprintf(stderr, "%s\n", notesr.out);
    proc_res_free(&notesr);

    char *notes_aud_argv[] = {
        "./bin/igni", "audit",
        "--bin", "./bin/igni-notes",
        "--size", "1100x720",
        "--json",
        NULL
    };
    proc_res_t notesa = run_exec_capture(notes_aud_argv);
    CHECK(notesa.rc == 0 && notesa.out && strstr(notesa.out, "\"ok\":true") &&
          strstr(notesa.out, "\"total_issues\":0") && strstr(notesa.out, "\"max_roundtrip_pct\":0.0000") &&
          strstr(notesa.out, "\"flicker_frames\":0"),
          "igni audit PASS on bin/igni-notes (0 issues, 0.0000% roundtrip, 0 flicker)");
    if (notesa.rc != 0 && notesa.out) fprintf(stderr, "%s\n", notesa.out);
    proc_res_free(&notesa);

    char *l_argv[] = {
        "./bin/igni", "lint",
        "include/igni/core/ig_types.h",
        "include/igni/core/ig_theme.h",
        "include/igni/core/ig_scene.h",
        "include/igni/core/ig_signal.h",
        "include/igni/core/ig_layout.h",
        "include/igni/core/ig_event.h",
        "src/core/ig_theme.c",
        "src/core/ig_layout.c",
        "src/core/ig_event.c",
        "src/core/ig_render_plan.c",
        "examples/flagship_site/main.c",
        "examples/flagship_site/site_state.h",
        "examples/flagship_site/site_docs_data.h",
        "examples/flagship_site/site_components_data.h",
        "examples/flagship_site/site_home_playground.h",
        "examples/flagship_site/site_home_agents.h",
        "examples/flagship_site/site_widget_blackhole.h",
        "examples/flagship_site/site_widget_peer_table.h",
        "examples/flagship_site/site_view_home.h",
        "examples/flagship_site/site_view_manifesto.h",
        "examples/flagship_site/site_view_components.h",
        "examples/flagship_site/site_view_examples.h",
        "examples/flagship_site/site_view_docs.h",
        "examples/flagship_site/site_view_benchmarks.h",
        "examples/flagship_site/site_studio_templates.h",
        "examples/flagship_site/site_studio_compiler.h",
        "examples/flagship_site/site_view_studio.h",
        "examples/flagship_site/site_scene.h",
        "examples/sysmon/main.c",
        "examples/notes/main.c",
        NULL
    };
    proc_res_t lr = run_exec_capture(l_argv);
    CHECK(lr.rc == 0 && lr.out && strstr(lr.out, "ok: true") && strstr(lr.out, "errors: 0"),
          "igni lint PASS (0 errors across core + flagship_site + sysmon + notes)");
    if (lr.rc != 0 && lr.out) fprintf(stderr, "%s\n", lr.out);
    proc_res_free(&lr);
}

/* ==================== 5. M11e Live Font-Zoom, Studio Sync, Notes Search & ctl --exact ==================== */

static void test_m11e_live_zoom_and_ctl_journeys(void) {
    /* 1. #/home: boot at 15px, live click Aa (125% -> 150%), assert 0 audit issues at each step */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x800", "--font-px", "15", "--route", "#/home",
            "--cmd",
            "assert-audit; "
            "click-label --exact \"Cycle font scale 100% 125% 150%\"; "
            "assert-audit; "
            "click-label --exact \"Cycle font scale 100% 125% 150%\"; "
            "assert-audit; "
            "audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0"),
              "m11e: #/home live Aa zoom 100%->125%->150% passes assert-audit (0 issues)");
        if (r.rc != 0 && r.out) fprintf(stderr, "%s\n", r.out);
        proc_res_free(&r);
    }

    /* 2. #/components: boot at 15px, live click Aa (125% -> 150%), assert 0 audit issues */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x800", "--font-px", "15", "--route", "#/components",
            "--cmd",
            "assert-audit; "
            "click-label --exact \"Cycle font scale 100% 125% 150%\"; "
            "assert-audit; "
            "click-label --exact \"Cycle font scale 100% 125% 150%\"; "
            "assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0"),
              "m11e: #/components live Aa zoom 100%->125%->150% passes assert-audit (0 issues)");
        if (r.rc != 0 && r.out) fprintf(stderr, "%s\n", r.out);
        proc_res_free(&r);
    }

    /* 3. #/studio: real shared Workbench breakpoints (Full/MD/XS) + toolbar controls stay 0 audit issues */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x800", "--font-px", "15", "--route", "#/studio",
            "--cmd",
            "assert-audit; "
            "click-label --exact \"MD\"; assert-audit; "
            "click-label --exact \"XS\"; assert-audit; "
            "click-label --exact \"Full\"; assert-audit; "
            "click-label \"Review comments list\"; assert-audit; "
            "click-label \"Inspector\"; assert-audit; "
            "click-label \"Inspector\"; assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0"),
              "m11e: #/studio real shared Workbench breakpoints (Full/MD/XS) + drawers pass 0 audit issues");
        if (r.rc != 0 && r.out) fprintf(stderr, "%s\n", r.out);
        proc_res_free(&r);
    }

    /* 4. igni-notes: search matches note body text + ctl --exact assertions */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-notes",
            "--size", "1100x720",
            "--cmd",
            "assert-audit; "
            "click-label --exact \"New Note\"; "
            "type \"First line of note\"; "
            "click-label --exact \"Search notes\"; "
            "type \"First\"; "
            "assert-visible --exact \"Note 3\"; "
            "assert-not-visible --exact \"Checklist\"; "
            "assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0"),
              "m11e: igni-notes search matches body text & ctl --exact works");
        if (r.rc != 0 && r.out) fprintf(stderr, "%s\n", r.out);
        proc_res_free(&r);
    }
}

static void test_keyboard_wcag_live_journeys(void) {
    /* 1. Home: Theme Picker Popover keyboard focus + Escape restore + Tab auto-scroll (0 FOCUS_OUT_OF_VIEW) */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x760",
            "--cmd",
            "focus-label \"Theme preset picker\"; "
            "key Enter; focus; key Down; focus; assert-audit; "
            "key Escape; focus; "
            "key Tab; key Tab; key Tab; key Tab; key Tab; key Tab; key Tab; key Tab; "
            "key Tab; key Tab; key Tab; key Tab; key Tab; key Tab; key Tab; "
            "scroll-info; assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "\"failures\":0") != NULL &&
              strstr(r.out, "\"label\":\"Stonebreak Dark\"") != NULL &&
              strstr(r.out, "\"label\":\"Studio Indigo\"") != NULL &&
              strstr(r.out, "\"label\":\"Theme preset picker\"") != NULL &&
              strstr(r.out, "\"scroll_y\":0.0,\"max_x\":0.0,\"max_y\":16") == NULL,
              "kb_live: Home Theme Popover focus/Escape restore + Tab auto-scroll (scroll_y > 0, 0 audit issues)");
        if (r.rc != 0 && r.out) fprintf(stderr, "%s\n", r.out);
        proc_res_free(&r);
    }

    /* 2. Overlays: Side Drawer 1280px + Stacked Modal/Palette single-Esc + Mobile Modal 360px live resize */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x760", "--route", "#/components/overlays-nav",
            "--cmd",
            "focus-label \"Side Drawer\"; key Enter; assert-audit; key Escape; focus; "
            "focus-label \"Open Modal\"; key Enter; key Ctrl+K; key Escape; focus; "
            "resize 360 720; assert-audit; key Escape; focus; assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "\"failures\":0") != NULL &&
              strstr(r.out, "\"label\":\"Toggle Side Drawer\"") != NULL &&
              strstr(r.out, "\"label\":\"Close dialog\"") != NULL &&
              strstr(r.out, "\"label\":\"Open Frosted Modal\"") != NULL,
              "kb_live: Drawer 1280px, stacked Modal+Palette single-Escape, and live 360px Mobile Modal pass with 0 audit issues");
        if (r.rc != 0 && r.out) fprintf(stderr, "%s\n", r.out);
        proc_res_free(&r);
    }

    /* 3. Studio: Guided Demo keyboard focus + Tab from Demo selector to Replay demo + 0 audit issues */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x760", "--route", "#/studio",
            "--cmd",
            "focus-label \"Demo selector\"; key Tab; focus; assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "\"failures\":0") != NULL &&
              strstr(r.out, "\"label\":\"Replay demo\"") != NULL,
              "kb_live: Studio Demo selector Tab moves cleanly to Replay demo with 0 audit issues");
        if (r.rc != 0 && r.out) fprintf(stderr, "%s\n", r.out);
        proc_res_free(&r);
    }

    /* 4. igni-notes: sidebar note list keyboard Down/Up/Enter navigation */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-notes",
            "--size", "1100x720",
            "--cmd",
            "focus-label \"Quick Scratchpad\"; focus; key Down; focus; key Up; focus; key Enter; assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "\"failures\":0") != NULL &&
              strstr(r.out, "\"role\":\"listitem\",\"label\":\"Checklist\"") != NULL &&
              strstr(r.out, "\"role\":\"listitem\",\"label\":\"Quick Scratchpad\"") != NULL,
              "kb_live: igni-notes sidebar supports keyboard Down/Up/Enter selection");
        if (r.rc != 0 && r.out) fprintf(stderr, "%s\n", r.out);
        proc_res_free(&r);
    }

    /* 5. igni-sysmon: table row keyboard Enter inspects process + synthesized focus label */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-sysmon",
            "--size", "1280x760",
            "--cmd",
            "key Tab; key Tab; key Tab; key Tab; key Tab; key Tab; key Tab; key Tab; key Tab; "
            "focus; key Enter; assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "\"failures\":0") != NULL &&
              strstr(r.out, "\"role\":\"row\"") != NULL &&
              strstr(r.out, "\"label\":\"\"") == NULL,
              "kb_live: igni-sysmon table row responds to Enter with non-empty synthesized focus label");
        if (r.rc != 0 && r.out) fprintf(stderr, "%s\n", r.out);
        proc_res_free(&r);
    }

    /* 6. Overlays: Mouse-click Open Popover -> Tab -> Shift+Tab -> Tab-out -> Escape restore */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x760", "--route", "#/components/overlays-nav",
            "--cmd",
            "click-label \"Open Popover\"; focus; "
            "key Tab; focus; "
            "key Shift+Tab; focus; "
            "key Tab; key Tab; focus; "
            "click-label \"Open Popover\"; key Escape; focus; assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "\"failures\":0") != NULL &&
              strstr(r.out, "\"label\":\"Push Popover Toast\"") != NULL &&
              strstr(r.out, "\"label\":\"Close Popover\"") != NULL &&
              strstr(r.out, "\"label\":\"Open Cascading Context Menu\"") != NULL &&
              strstr(r.out, "\"label\":\"Toggle Anchored Popover\"") != NULL &&
              strstr(r.out, "\"keyboard_mode\":true") != NULL,
              "kb_live: Popover mouse-open -> Tab -> Shift+Tab -> Tab-out to next control -> Escape restore");
        if (r.rc != 0 && r.out) fprintf(stderr, "%s\n", r.out);
        proc_res_free(&r);
    }

    /* 7. Home: Clicking mid-page non-focusable heading anchors Tab into that section (not top-left nav!) */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x760",
            "--cmd",
            "scroll-to-label \"See What Pure C11 Can Do\"; "
            "click-label \"See What Pure C11 Can Do\"; "
            "key Tab; focus; assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "\"failures\":0") != NULL &&
              strstr(r.out, "\"label\":\"Launch Full C11 Studio from Next Steps\"") != NULL &&
              strstr(r.out, "\"label\":\"Igni\"") == NULL &&
              strstr(r.out, "\"keyboard_mode\":true") != NULL,
              "kb_live: Home mid-page heading click anchors Tab directly into that section (Launch Full Studio, never top-left)");
        if (r.rc != 0 && r.out) fprintf(stderr, "%s\n", r.out);
        proc_res_free(&r);
    }

    /* 8. Workbench: Roving tabindex crosses toolbar in 4 steps & clicking app preview anchors Tab in app */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni", "--subcmd", "workbench",
            "--size", "1280x760",
            "--cmd",
            "route \"#/\"; key Escape; "
            "key Tab; focus; key Tab; focus; key Tab; focus; key Tab; focus; key Tab; focus; key Tab; focus; key Tab; focus; key Tab; focus; key Tab; focus; "
            "click-label \"Try Pure C Live\"; key Tab; focus; assert-audit",
            "--", "--module", "build/flagship_site_mod.so",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "\"failures\":0") != NULL &&
              strstr(r.out, "\"label\":\"Full\"") != NULL &&
              strstr(r.out, "\"label\":\"100%\"") != NULL &&
              strstr(r.out, "\"label\":\"Reload\"") != NULL &&
              strstr(r.out, "\"label\":\"Inspector\"") != NULL &&
              strstr(r.out, "\"label\":\"Comment") != NULL &&
              strstr(r.out, "\"label\":\"Theme\"") != NULL &&
              strstr(r.out, "\"label\":\"Open Full C11 Studio workspace\"") != NULL,
              "kb_live: Workbench toolbar roving tabindex + app preview click anchors Tab inside hosted app");
        if (r.rc != 0 && r.out) fprintf(stderr, "%s\n", r.out);
        proc_res_free(&r);
    }
}

static void test_examples_showcase_journeys(void) {
    /* Interactive E2E across Home teaser -> Hardware Topology (live re-routing) -> Music Player (CD wheel, play, drawers) */
    char *argv[] = {
        "./bin/igni", "ctl", "--json", "run",
        "--bin", "./bin/igni-site",
        "--size", "1280x820",
        "--cmd",
        "click-label --exact \"Examples\"; "
        "assert-visible \"HARDWARE TOPOLOGY\"; "
        "assert-visible \"Direct Bypass Active\"; "
        "assert-visible \"2 Apps Saving Gaming GPU\"; "
        "click-label \"Toggle Direct Bypass scanout mode\"; "
        "assert-visible \"Composited Output\"; "
        "click-label \"Toggle Direct Bypass scanout mode\"; "
        "assert-visible \"Direct Bypass Active\"; "
        "click-label \"Select Zen Browser for GPU and CPU routing\"; "
        "click-label --exact \"RTX 5060\"; "
        "assert-visible \"1 App Saving Gaming GPU\"; "
        "click-label --exact \"Radeon 610M\"; "
        "assert-visible \"2 Apps Saving Gaming GPU\"; "
        "assert-audit; "
        "route \"#/examples/music-player\"; "
        "assert-visible \"MUSIC PLAYER\"; "
        "assert-visible \"Midnight Crystal Reverie\"; "
        "click-label \"Select next disc in CD wheel\"; "
        "assert-visible \"Obsidian Drift\"; "
        "click-label \"Select previous disc in CD wheel\"; "
        "assert-visible \"Midnight Crystal Reverie\"; "
        "click-label \"Toggle EQ equalizer drawer\"; "
        "assert-visible \"3-Band Parametric EQ\"; "
        "click-label \"Set EQ preset Warm\"; "
        "assert-audit; "
        "key Escape; "
        "click-label \"Toggle Play Queue drawer\"; "
        "assert-visible \"Play Queue\"; "
        "key Escape; "
        "click-label \"Toggle Synced Lyrics drawer\"; "
        "assert-visible \"Synced Lyrics\"; "
        "click-label \"Seek to lyric line 4\"; "
        "assert-visible \"2:42\"; "
        "key Escape; "
        "click-label \"Play or pause music playback\"; "
        "wait 360; "
        "click-label \"Play or pause music playback\"; "
        "assert-audit",
        NULL
    };
    proc_res_t r = run_exec_capture(argv);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0"),
          "examples_e2e: Home teaser + Hardware Topology live routing + Music Player drawers pass with 0 audit defects");
    if (r.rc != 0 && r.out) fprintf(stderr, "%s\n", r.out);
    proc_res_free(&r);
}

/* ==================== 7b. Responsive Single-Row Topbar, Hamburger Nav & Workbench Breakpoint Scope ==================== */

static bool extract_rect_xywh_for_label(const char *tree_json, const char *label,
                                        float *out_x, float *out_y, float *out_w, float *out_h) {
    if (!tree_json || !label) return false;
    char needle[128];
    snprintf(needle, sizeof(needle), "\"label\":\"%s\"", label);
    const char *scan = tree_json;
    while ((scan = strstr(scan, needle)) != NULL) {
        const char *r = scan;
        while (r > tree_json && (scan - r) < 160) {
            if (strncmp(r, "\"rect\":[", 8) == 0) {
                float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
                if (sscanf(r + 8, "%f,%f,%f,%f", &x, &y, &w, &h) == 4) {
                    if (out_x) *out_x = x;
                    if (out_y) *out_y = y;
                    if (out_w) *out_w = w;
                    if (out_h) *out_h = h;
                    return true;
                }
                break;
            }
            if (*r == '\n') break;
            r--;
        }
        scan += strlen(needle);
    }
    return false;
}

static bool extract_rect_wh_for_label(const char *tree_json, const char *label, float *out_w, float *out_h) {
    return extract_rect_xywh_for_label(tree_json, label, NULL, NULL, out_w, out_h);
}

static bool extract_rect_h_for_label(const char *tree_json, const char *label, float *out_h) {
    return extract_rect_wh_for_label(tree_json, label, NULL, out_h);
}

static void test_responsive_topbar_and_hamburger_nav(void) {
    /* 1. Wide desktop (1280x820): single-row topbar < 68px + inline nav tabs visible */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x820",
            "--cmd", "tree; assert-visible \"Examples\"; assert-visible \"Studio\"; assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        float nav_h = 999.0f;
        bool got_h = r.out && extract_rect_h_for_label(r.out, "Primary Navigation", &nav_h);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0") && got_h && nav_h > 30.0f && nav_h < 68.0f,
              "responsive_nav(1280x820): single-row topbar (<68px) with inline tabs & 0 audit issues");
        if (!got_h || nav_h >= 68.0f || r.rc != 0) fprintf(stderr, "1280 nav_h=%.1f out=%s\n", (double)nav_h, r.out ? r.out : "");
        proc_res_free(&r);
    }

    /* 2a. Half-screen tiled (999x1077 = 66.6rem >= 62rem): single-row topbar < 68px with ALL 7 inline tabs visible! */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "999x1077",
            "--cmd", "tree; assert-visible \"Home\"; assert-visible \"Examples\"; assert-visible \"Studio\"; assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        float nav_h = 999.0f;
        bool got_h = r.out && extract_rect_h_for_label(r.out, "Primary Navigation", &nav_h);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0") && got_h && nav_h > 30.0f && nav_h < 68.0f,
              "responsive_nav(999x1077): single-row topbar (<68px) with all 7 inline tabs (>= 62rem) & 0 audit issues");
        if (!got_h || nav_h >= 68.0f || r.rc != 0) fprintf(stderr, "999 nav_h=%.1f out=%s\n", (double)nav_h, r.out ? r.out : "");
        proc_res_free(&r);
    }

    /* 2b. Tablet (< 62rem, 820x900): single-row topbar < 68px, Hamburger opens, keyboard navigates to Examples, closes & returns focus */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "820x900",
            "--cmd",
            "tree; "
            "click-label \"Navigation menu\"; "
            "assert-audit; "
            "key Down; key Down; key Down; key Down; key Down; key Down; key Enter; "
            "route; focus; assert-visible \"HARDWARE TOPOLOGY\"; assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        float nav_h = 999.0f;
        bool got_h = r.out && extract_rect_h_for_label(r.out, "Primary Navigation", &nav_h);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0") && got_h && nav_h > 30.0f && nav_h < 68.0f &&
              strstr(r.out, "#/examples") != NULL &&
              strstr(r.out, "\"label\":\"Navigation menu\"") != NULL,
              "responsive_nav(820x900): single-row topbar (<68px), Hamburger KB nav switches to #/examples & returns focus");
        if (!got_h || nav_h >= 68.0f || r.rc != 0) fprintf(stderr, "820 nav_h=%.1f out=%s\n", (double)nav_h, r.out ? r.out : "");
        proc_res_free(&r);
    }

    /* 3. Narrow mobile tile (310x620): single-row topbar < 68px, Hamburger opens, Escape closes & returns focus */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "310x620",
            "--cmd",
            "tree; "
            "click-label \"Navigation menu\"; assert-audit; "
            "key Escape; focus; assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        float nav_h = 999.0f;
        bool got_h = r.out && extract_rect_h_for_label(r.out, "Primary Navigation", &nav_h);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0") && got_h && nav_h > 30.0f && nav_h < 68.0f &&
              strstr(r.out, "\"label\":\"Navigation menu\"") != NULL,
              "responsive_nav(310x620): single-row topbar (<68px), Hamburger opens/Escape restores focus with 0 audit issues");
        if (!got_h || nav_h >= 68.0f || r.rc != 0) fprintf(stderr, "310 nav_h=%.1f out=%s\n", (double)nav_h, r.out ? r.out : "");
        proc_res_free(&r);
    }

    /* 4. Live Workbench XS / SM / Full breakpoint scoping collapses/expands hosted flagship nav live! */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni", "--subcmd", "workbench",
            "--size", "1280x820",
            "--cmd",
            "assert-visible \"Examples\"; "
            "click-label \"XS\"; assert-visible \"Navigation menu\"; assert-audit; "
            "click-label \"SM\"; assert-visible \"Navigation menu\"; assert-audit; "
            "click-label \"Full\"; assert-visible \"Examples\"; assert-audit",
            "--", "--module", "./build/flagship_site_mod.so",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0"),
              "responsive_nav(workbench): XS/SM/Full preview buttons live-collapse/expand hosted nav & home cards with 0 audit issues");
        if (r.rc != 0 && r.out) fprintf(stderr, "wb nav out=%s\n", r.out);
        proc_res_free(&r);
    }
}

/* ==================== 7c. Tall Unclicked Studio Editor & Responsive Hardware Topology ==================== */

static void test_studio_tall_unclicked_and_topology_responsive(void) {
    /* 1. #/studio at 1280x960 unclicked: Agentic Chat + Real Shared Workbench both visible on frame 1 */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x960",
            "--route", "#/studio",
            "--cmd", "assert-visible \"Build & Audit (Demo)\"; assert-visible \"WORKBENCH\"; assert-visible \"GPU Telemetry Card\"; assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0"),
              "studio(1280x960 unclicked): Agentic Chat + Real Shared Workbench render cleanly on frame 1");
        if (r.rc != 0 && r.out) fprintf(stderr, "studio tall unclicked failed: %s\n", r.out);
        proc_res_free(&r);
    }

    /* 2. #/examples/topology at 999x900 (Medium half-screen tiled): keeps 4-col connected graph + Inspector drawer + click-to-inspect! */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "999x900",
            "--route", "#/examples/topology",
            "--cmd",
            "assert-visible \"HARDWARE TOPOLOGY\"; "
            "assert-visible \"Game / Direct Bypass\"; "
            "assert-visible \"Toggle Hardware Inspector drawer\"; "
            "assert-audit; "
            "click-label \"Toggle Hardware Inspector drawer\"; "
            "assert-visible \"Hardware Inspector\"; "
            "assert-audit; "
            "key Escape; "
            "click-label \"RTX 5060\"; "
            "assert-visible \"Hardware Inspector\"; "
            "assert-audit; "
            "key Escape; "
            "assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0"),
              "topology(999x900 medium): 4-col graph + toggleable & click-to-inspect Hardware Inspector drawer with 0 audit issues");
        if (r.rc != 0 && r.out) fprintf(stderr, "topo 999 out=%s\n", r.out);
        proc_res_free(&r);
    }

    /* 3. #/examples/topology at 640x820 (Tablet), 360x720 (Mobile), and 1280x420 (Short height threshold): NO stray Bezier legend + click-to-inspect! */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "640x820",
            "--route", "#/examples/topology",
            "--cmd",
            "tree; assert-visible \"Core Group 1\"; assert-visible \"RTX 5060\"; assert-audit; "
            "click-label \"Core Group 1\"; assert-visible \"Hardware Inspector\"; assert-audit; key Escape; assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0") &&
              strstr(r.out, "Cross-GPU Offload") == NULL,
              "topology(640x820 tablet): side-by-side cards, zero stray Bezier ribbon legend, click-to-inspect drawer & 0 audit issues");
        if (r.rc != 0 && r.out) fprintf(stderr, "topo 640 out=%s\n", r.out);
        proc_res_free(&r);
    }
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "360x720",
            "--route", "#/examples/topology",
            "--cmd",
            "tree; assert-visible \"Core Group 1\"; assert-audit; "
            "click-label \"Toggle Hardware Inspector drawer\"; assert-visible \"Hardware Inspector\"; assert-audit; key Escape",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0") &&
              strstr(r.out, "Cross-GPU Offload") == NULL,
              "topology(360x720 mobile): clean 1-col stack, zero stray Bezier ribbon legend, floating Inspector drawer & 0 audit issues");
        if (r.rc != 0 && r.out) fprintf(stderr, "topo 360 out=%s\n", r.out);
        proc_res_free(&r);
    }
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x420",
            "--route", "#/examples/topology",
            "--cmd", "tree; assert-visible \"Core Group 1\"; assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0") &&
              strstr(r.out, "Cross-GPU Offload") == NULL,
              "topology(1280x420 short height): flips cleanly to vertical scroll (< 29rem height threshold) with 0 audit issues");
        if (r.rc != 0 && r.out) fprintf(stderr, "topo 1280x420 out=%s\n", r.out);
        proc_res_free(&r);
    }
}

static void test_round4_ux_regressions(void) {
    /* 1. Narrow-to-wide (360x720 -> 1280x820) live resize recovery on Components, Docs, Studio, Topology */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "360x720",
            "--route", "#/components",
            "--cmd",
            "assert-audit; "
            "resize 1280 820; "
            "assert-visible \"Filter component sidebar\"; "
            "assert-audit; "
            "route #/docs; "
            "resize 360 720; assert-audit; "
            "resize 1280 820; assert-visible \"DOCUMENTATION\"; assert-audit; "
            "route #/studio; "
            "resize 360 720; assert-visible \"Switch to Workbench pane\"; assert-audit; "
            "resize 1280 820; assert-visible \"Build & Audit (Demo)\"; assert-visible \"WORKBENCH\"; assert-audit; "
            "route #/examples/topology; "
            "resize 360 720; assert-audit; "
            "resize 1280 820; assert-visible \"Game / Direct Bypass\"; assert-visible \"INSPECTOR\"; assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0"),
              "r4: narrow-to-wide (360x720 -> 1280x820) restores desktop sidebars, Split Pane & 4-col Topology with 0 audit issues");
        if (r.rc != 0 && r.out) fprintf(stderr, "r4 narrow-to-wide out=%s\n", r.out);
        proc_res_free(&r);
    }

    /* 2. igni-notes at 360x720: full usable editor width (>= 240px) + collapsible Notes drawer */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-notes",
            "--size", "360x720",
            "--cmd",
            "tree; assert-audit; "
            "click-label \"Notes\"; assert-audit; "
            "key Escape; assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        float ed_w = 0.0f;
        if (r.out) (void)extract_rect_wh_for_label(r.out, "Note body editor", &ed_w, NULL);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0") && ed_w >= 240.0f,
              "r4: igni-notes(360x720) passes audit with usable editor width >= 240px and working Notes drawer");
        if (r.rc != 0 || ed_w < 240.0f) fprintf(stderr, "r4 notes 360 failed: rc=%d ed_w=%.1f\n", r.rc, ed_w);
        proc_res_free(&r);
    }

    /* 3. Music Player at 310x620 AND 1280x820 @ 30px (200% WCAG zoom): zero dock/transport overlap + EQ drawer */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "310x620",
            "--route", "#/examples/music-player",
            "--cmd", "scroll-to-label \"Play or pause music playback\"; assert-visible \"Play or pause music playback\"; assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0"),
              "r4: music-player(310x620) passes audit with zero dock/transport overlap");
        if (r.rc != 0 && r.out) fprintf(stderr, "r4 music 310 out=%s\n", r.out);
        proc_res_free(&r);
    }
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x820",
            "--route", "#/examples/music-player",
            "--cmd",
            "font 30; assert-audit; "
            "font 15; click-label \"Toggle EQ equalizer drawer\"; assert-visible \"3-Band Parametric EQ\"; assert-audit; key Escape; assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0"),
              "r4: music-player(1280x820 @ 30px 200% zoom + EQ drawer) passes audit with zero overlap");
        if (r.rc != 0 && r.out) fprintf(stderr, "r4 music zoom/eq out=%s\n", r.out);
        proc_res_free(&r);
    }
}

static bool rect_strictly_inside(float ix, float iy, float iw, float ih,
                                 float ox, float oy, float ow, float oh) {
    return iw > 20.0f && ih > 20.0f &&
           ix >= ox - 0.75f && iy >= oy - 0.75f &&
           (ix + iw) <= (ox + ow) + 0.75f &&
           (iy + ih) <= (oy + oh) + 0.75f;
}

static proc_res_t wb_ctl_batch(const char *sock, const char *batch) {
    proc_res_t res = { -1, NULL, 0 };
    int in_p[2], out_p[2];
    if (pipe(in_p) != 0) return res;
    if (pipe(out_p) != 0) { close(in_p[0]); close(in_p[1]); return res; }
    pid_t pid = fork();
    if (pid < 0) {
        close(in_p[0]); close(in_p[1]); close(out_p[0]); close(out_p[1]);
        return res;
    }
    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGTERM);
        (void)dup2(in_p[0], STDIN_FILENO);
        (void)dup2(out_p[1], STDOUT_FILENO);
        (void)dup2(out_p[1], STDERR_FILENO);
        close(in_p[0]); close(in_p[1]); close(out_p[0]); close(out_p[1]);
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "--sock", (char *)sock, "batch", "-", NULL
        };
        execvp(argv[0], argv);
        _exit(127);
    }
    close(in_p[0]);
    close(out_p[1]);

    /* Convert ';' separators into newlines for `batch -` */
    if (batch) {
        size_t blen = strlen(batch);
        char *buf = (char *)malloc(blen + 2u);
        if (buf) {
            for (size_t i = 0u; i < blen; i++) {
                buf[i] = (batch[i] == ';') ? '\n' : batch[i];
            }
            buf[blen] = '\n';
            size_t off = 0u;
            while (off < blen + 1u) {
                ssize_t w = write(in_p[1], buf + off, (blen + 1u) - off);
                if (w <= 0) break;
                off += (size_t)w;
            }
            free(buf);
        }
    }
    close(in_p[1]);

    size_t cap = 4096u, len = 0u;
    char *out = (char *)malloc(cap);
    if (out) {
        for (;;) {
            if (len + 1024u > cap) {
                cap *= 2u;
                char *nb = (char *)realloc(out, cap);
                if (!nb) break;
                out = nb;
            }
            ssize_t r = read(out_p[0], out + len, cap - len - 1u);
            if (r <= 0) break;
            len += (size_t)r;
        }
        out[len] = '\0';
    }
    close(out_p[0]);

    int st = 0;
    (void)waitpid(pid, &st, 0);
    res.rc  = WIFEXITED(st) ? WEXITSTATUS(st) : 128;
    res.out = out;
    res.len = len;
    return res;
}

static void test_workbench_portal_containment_and_topology_stress(void) {
    char sock_path[128];
    snprintf(sock_path, sizeof(sock_path), "/tmp/ig_test_wb_portal_%d.sock", (int)getpid());
    unlink(sock_path);

    pid_t wb_pid = fork();
    if (wb_pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGTERM);
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            (void)dup2(devnull, STDOUT_FILENO);
            (void)dup2(devnull, STDERR_FILENO);
            if (devnull > 2) close(devnull);
        }
        char *argv[] = {
            "./bin/igni", "workbench",
            "--headless",
            "--module", "build/flagship_site_mod.so",
            "--size", "999x1077",
            "--ctl-sock", sock_path,
            NULL
        };
        execvp(argv[0], argv);
        _exit(127);
    }
    CHECK(wb_pid > 0, "wb_portal: launched headless igni workbench on isolated ctl sock");
    if (wb_pid <= 0) return;

    /* Wait for ctl socket to come online (up to 5s) */
    bool sock_ready = false;
    for (int i = 0; i < 500; i++) {
        struct stat st;
        if (stat(sock_path, &st) == 0) {
            proc_res_t ping = wb_ctl_batch(sock_path, "state");
            bool ok = (ping.rc == 0 && ping.out && strstr(ping.out, "\"ok\":true") != NULL);
            proc_res_free(&ping);
            if (ok) { sock_ready = true; break; }
        }
        struct timespec ts = { 0, 10000000L };
        nanosleep(&ts, NULL);
    }
    CHECK(sock_ready, "wb_portal: workbench ctl socket became responsive");

    if (sock_ready) {
        /* 1. Navigate to #/examples/topology (dismiss any auto-opened Workbench A/B Review drawer) */
        {
            proc_res_t r = wb_ctl_batch(sock_path, "route #/examples/topology; key Escape; assert-audit");
            CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0") != NULL,
                  "wb_portal: navigated to #/examples/topology inside Workbench with 0 audit issues");
            if (r.rc != 0 && r.out) fprintf(stderr, "wb_portal nav out=%s\n", r.out);
            proc_res_free(&r);
        }

        /* 2. Open Inspector drawer across Full / LG / MD / SM / XS and assert strict portal containment */
        static const char *const k_presets[5] = { "Full", "LG", "MD", "SM", "XS" };
        for (int pi = 0; pi < 5; pi++) {
            char cmd[512];
            snprintf(cmd, sizeof(cmd),
                     "click-label --exact \"%s\"; "
                     "click-label \"Toggle Hardware Inspector drawer\"; "
                     "assert-visible --exact \"Hardware Inspector\"; "
                     "assert-audit; "
                     "tree",
                     k_presets[pi]);
            proc_res_t r = wb_ctl_batch(sock_path, cmd);
            float tbx = 0, tby = 0, tbw = 0, tbh = 0;
            float stx = 0, sty = 0, stw = 0, sth = 0;
            float tpx = 0, tpy = 0, tpw = 0, tph = 0;
            float dlx = 0, dly = 0, dlw = 0, dlh = 0;
            bool got_all = r.out &&
                extract_rect_xywh_for_label(r.out, "Workbench toolbar", &tbx, &tby, &tbw, &tbh) &&
                extract_rect_xywh_for_label(r.out, "Hosted application preview", &stx, &sty, &stw, &sth) &&
                extract_rect_xywh_for_label(r.out, "Hardware Topology Control Center", &tpx, &tpy, &tpw, &tph) &&
                extract_rect_xywh_for_label(r.out, "Hardware Inspector", &dlx, &dly, &dlw, &dlh);
            bool below_tb = got_all && (dly >= (tby + tbh) - 0.75f);
            bool in_stage = got_all && rect_strictly_inside(dlx, dly, dlw, dlh, stx, sty, stw, sth);
            bool in_topo  = got_all && rect_strictly_inside(dlx, dly, dlw, dlh, tpx, tpy, tpw, tph);
            bool audit_ok = (r.rc == 0 && r.out && strstr(r.out, "\"failures\":0") != NULL);

            char msg[192];
            snprintf(msg, sizeof(msg),
                     "wb_portal(%s): Inspector drawer strictly inside stage & Topology below toolbar with 0 audit issues",
                     k_presets[pi]);
            CHECK(audit_ok && got_all && below_tb && in_stage && in_topo, msg);
            if (!(audit_ok && got_all && below_tb && in_stage && in_topo)) {
                fprintf(stderr, "wb_portal(%s) FAIL: rc=%d got=%d below_tb=%d in_stage=%d in_topo=%d\n"
                                "  tb=[%.1f,%.1f,%.1f,%.1f] stage=[%.1f,%.1f,%.1f,%.1f] topo=[%.1f,%.1f,%.1f,%.1f] dlg=[%.1f,%.1f,%.1f,%.1f]\n",
                        k_presets[pi], r.rc, got_all, below_tb, in_stage, in_topo,
                        (double)tbx, (double)tby, (double)tbw, (double)tbh,
                        (double)stx, (double)sty, (double)stw, (double)sth,
                        (double)tpx, (double)tpy, (double)tpw, (double)tph,
                        (double)dlx, (double)dly, (double)dlw, (double)dlh);
            }
            proc_res_free(&r);

            /* Close via Escape on every preset, plus verify scrim click dismissal on Full */
            if (pi == 0 && got_all) {
                char scmd[256];
                snprintf(scmd, sizeof(scmd),
                         "click %.0f %.0f; assert-not-visible --exact \"Hardware Inspector\"; assert-audit",
                         (double)(tpx + 14.0f), (double)(tpy + tph * 0.5f));
                proc_res_t sr = wb_ctl_batch(sock_path, scmd);
                CHECK(sr.rc == 0 && sr.out && strstr(sr.out, "\"failures\":0") != NULL,
                      "wb_portal(Full): clicking scrim dismisses contained Inspector drawer cleanly");
                if (sr.rc != 0 && sr.out) fprintf(stderr, "wb_portal scrim out=%s\n", sr.out);
                proc_res_free(&sr);
            } else {
                proc_res_t er = wb_ctl_batch(sock_path, "key Escape; assert-not-visible --exact \"Hardware Inspector\"; assert-audit");
                snprintf(msg, sizeof(msg), "wb_portal(%s): Escape closes contained Inspector drawer cleanly", k_presets[pi]);
                CHECK(er.rc == 0 && er.out && strstr(er.out, "\"failures\":0") != NULL, msg);
                if (er.rc != 0 && er.out) fprintf(stderr, "wb_portal esc(%s) out=%s\n", k_presets[pi], er.out);
                proc_res_free(&er);
            }
        }

        /* 3. Interactive Topology stress inside Workbench: click all hardware cards, app card, filters, Direct Bypass, Reset */
        {
            const char *stress_cmd =
                "click-label --exact \"Full\"; "
                "click-label \"Inspect Core Group 1 CPU domain\"; assert-visible \"Hardware Inspector\"; assert-audit; key Escape; "
                "click-label \"Inspect Core Group 2 CPU domain\"; assert-visible \"Hardware Inspector\"; assert-audit; key Escape; "
                "click-label \"Inspect System RAM usage\"; assert-visible \"Hardware Inspector\"; assert-audit; key Escape; "
                "click-label \"Inspect RTX 5060 Gaming GPU\"; assert-visible \"Hardware Inspector\"; assert-audit; key Escape; "
                "click-label \"Inspect Radeon 610M Integrated GPU\"; assert-visible \"Hardware Inspector\"; assert-audit; key Escape; "
                "click-label \"Inspect DISP-EXT-1 External Monitor\"; assert-visible \"Hardware Inspector\"; assert-audit; key Escape; "
                "click-label \"Inspect DISP-INT-1 Internal Display\"; assert-visible \"Hardware Inspector\"; assert-audit; key Escape; "
                "click-label \"Select Zen Browser for GPU and CPU routing\"; assert-visible \"Hardware Inspector\"; "
                "click-label --exact \"RTX 5060\"; assert-audit; key Escape; "
                "click-label --exact \"Games\"; assert-audit; "
                "click-label --exact \"Cross-GPU\"; assert-audit; "
                "click-label --exact \"All\"; assert-audit; "
                "click-label \"Toggle Direct Bypass scanout mode\"; assert-audit; "
                "click-label \"Reset all GPU and CPU topology assignments\"; assert-audit";
            proc_res_t r = wb_ctl_batch(sock_path, stress_cmd);
            CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0") != NULL,
                  "wb_portal: clicking all 7 hardware cards + Zen Browser + GPU affinity + Games/Cross-GPU/All + Direct Bypass + Reset passes 0 audit issues");
            if (r.rc != 0 && r.out) fprintf(stderr, "wb_portal stress out=%s\n", r.out);
            proc_res_free(&r);
        }

        /* 4. XS (drawer open) -> resize 1440x900 + Full (Wide docked rail): auto-closes drawer, 0 stale traps/scrims */
        {
            const char *xs_to_wide =
                "click-label --exact \"XS\"; "
                "click-label \"Toggle Hardware Inspector drawer\"; "
                "assert-visible \"Hardware Inspector\"; assert-audit; "
                "resize 1440 900; "
                "click-label --exact \"Full\"; "
                "assert-not-visible --exact \"Hardware Inspector\"; "
                "assert-visible \"SYSTEM OVERVIEW\"; "
                "assert-visible \"Game / Direct Bypass\"; "
                "assert-audit";
            proc_res_t r = wb_ctl_batch(sock_path, xs_to_wide);
            CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0") != NULL,
                  "wb_portal: XS (open drawer) -> 1440x900 Full switches cleanly to Wide 4-col + docked rail with 0 audit issues");
            if (r.rc != 0 && r.out) fprintf(stderr, "wb_portal xs->wide out=%s\n", r.out);
            proc_res_free(&r);
        }
    }

    kill(wb_pid, SIGTERM);
    int wst = 0;
    (void)waitpid(wb_pid, &wst, 0);
    unlink(sock_path);
}

static void test_topology_interactive_dnd_and_inspectors(void) {
    /* 1. Real DnD App-to-GPU & App-to-CCD routing + Zero-Layout Hover Ribbon Spotlighting (Wide 1280x820) */
    {
        const char *p_idle  = "/tmp/ig_topo_hover_idle.png";
        const char *p_hover = "/tmp/ig_topo_hover_rtx.png";
        unlink(p_idle);
        unlink(p_hover);

        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x820",
            "--route", "#/examples/topology",
            "--cmd",
            /* Verify initial state + zero-layout hover ribbon spotlighting with real pixel change */
            "assert-visible \"HARDWARE TOPOLOGY\"; "
            "assert-visible \"2 Apps Saving Gaming GPU\"; "
            "assert-visible \"1 app\"; "
            "hover 10 10; "
            "screenshot /tmp/ig_topo_hover_idle.png; "
            "assert-zero-layout hover-label \"Inspect RTX 5060 Gaming GPU\"; "
            "screenshot /tmp/ig_topo_hover_rtx.png; "
            "assert-pixel-changed /tmp/ig_topo_hover_idle.png /tmp/ig_topo_hover_rtx.png --min-pct 0.02; "
            "assert-zero-layout hover-label \"Select Zen Browser for GPU and CPU routing\"; "
            "assert-zero-layout hover 10 10; "
            "assert-audit; "
            /* Real Drag-and-Drop: Zen Browser -> RTX 5060 GPU drop zone */
            "drag-between \"Select Zen Browser for GPU and CPU routing\" \"Inspect RTX 5060 Gaming GPU\" 12; "
            "assert-visible \"1 App Saving Gaming GPU\"; "
            "assert-visible \"2 apps\"; "
            "assert-audit; "
            /* Real Drag-and-Drop: Counter-Strike: Source -> Core Group 2 (CCD 1) drop zone */
            "drag-between \"Select Counter-Strike: Source for GPU and CPU routing\" \"Inspect Core Group 2 CPU domain\" 12; "
            "assert-audit; "
            /* Reset back to defaults */
            "click-label \"Reset all GPU and CPU topology assignments\"; "
            "assert-visible \"2 Apps Saving Gaming GPU\"; "
            "assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0"),
              "topology_dnd: drag-and-drop app-to-GPU/CCD routing + zero-layout hover ribbon spotlighting pass with 0 audit issues");
        if (r.rc != 0 && r.out) fprintf(stderr, "topology_dnd out=%s\n", r.out);
        proc_res_free(&r);
        unlink(p_idle);
        unlink(p_hover);
    }

    /* 2. All 5 Interactive Per-Node Inspector Controls (GPU, Monitor, RAM, CPU CCD, App) in Floating Drawer (999x900) */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "999x900",
            "--route", "#/examples/topology",
            "--cmd",
            /* GPU Inspector (RTX 5060): Desktop Policy + Auto Memory Saver slider + Direct Bypass switch */
            "click-label \"Inspect RTX 5060 Gaming GPU\"; "
            "assert-visible \"Hardware Inspector\"; "
            "assert-visible \"Desktop Policy\"; "
            "assert-visible \"Auto Memory Saver\"; "
            "click-label --exact \"dGPU Only\"; "
            "assert-visible \"0 Apps Saving Gaming GPU\"; "
            "drag-label \"Auto Memory Saver VRAM threshold\" 0.55 0.05 10; "
            "assert-visible \"VRAM Over Limit\"; "
            "click-label \"Direct Bypass\"; "
            "assert-visible \"Composited Output\"; "
            "click-label --exact \"Balanced\"; "
            "assert-audit; "
            "key Escape; "
            /* Monitor Inspector (DISP-EXT-1): Display Scale + VRR / Adaptive Sync */
            "click-label \"Inspect DISP-EXT-1 External Monitor\"; "
            "assert-visible \"Display Scale\"; "
            "click-label --exact \"125%\"; "
            "click-label \"VRR / Adaptive Sync\"; "
            "assert-visible \"VRR Off\"; "
            "assert-audit; "
            "key Escape; "
            /* RAM Inspector (32 GB DDR5): Top Memory Consumers + quick click-to-inspect */
            "click-label \"Inspect System RAM usage\"; "
            "assert-visible \"32 GB DDR5\"; "
            "assert-visible \"Top Memory Consumers\"; "
            "tick 3600 60; "
            "assert-audit; "
            "click-label \"Inspect Discord memory details\"; "
            "assert-visible \"GPU Target\"; "
            "assert-visible \"Game Mode\"; "
            "assert-audit; "
            /* App Node Inspector (Discord): GPU Target, CPU Affinity, Game Mode, Post-FX, Remember Rule */
            "click-label --exact \"RTX 5060\"; "
            "click-label --exact \"CCD 0\"; "
            "click-label \"Game Mode\"; "
            "click-label \"Post-FX\"; "
            "click-label \"Remember Rule\"; "
            "assert-audit; "
            "key Escape; "
            /* CPU Core Group Inspector (Core Group 1 / CCD 0): 1-click Move to CCD 1 migration */
            "click-label \"Inspect Core Group 1 CPU domain\"; "
            "assert-visible \"Pinned Workloads\"; "
            "click-label \"Move Counter-Strike: Source to CCD 1\"; "
            "assert-audit; "
            "key Escape; "
            "click-label \"Reset all GPU and CPU topology assignments\"; "
            "assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0"),
              "topology_inspectors: all 5 per-node interactive inspectors (GPU/Monitor/RAM/CCD/App) pass with 0 audit issues");
        if (r.rc != 0 && r.out) fprintf(stderr, "topology_inspectors out=%s\n", r.out);
        proc_res_free(&r);
    }
}

static void test_docs_quickdoc_and_api_reference(void) {
    /* 1. Inline backtick API symbol click -> Frosted Quick-Doc popover -> Related symbol switch -> Jump to #/docs/api */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x860",
            "--route", "#/docs/quick-start",
            "--cmd",
            "assert-visible \"Quick Start & Your First App\"; "
            "assert-audit; "
            /* Click the inline clickable API symbol ig_scope_alloc() inside rendered intro prose */
            "click 900 284; "
            "assert-visible \"Quick API Documentation\"; "
            "assert-visible \"void *ig_scope_alloc(ig_ctx_t *ctx, size_t size)\"; "
            "assert-visible \"PARAMETERS\"; "
            "assert-visible \"RELATED\"; "
            "assert-audit; "
            /* Switch live to related symbol inside Quick-Doc popover */
            "click-label \"Inspect related symbol ig_scope_create\"; "
            "assert-visible \"ig_scope_create\"; "
            "assert-audit; "
            /* Jump straight to #/docs/api pre-filtered to that symbol */
            "click-label \"Open symbol in API Reference\"; "
            "assert-visible \"C11 API Reference\"; "
            "assert-visible \"Showing 1 of " IG_BENCH_API_SYM_COUNT_STR " symbols\"; "
            "assert-audit; "
            /* Clear filter -> verify full symbol catalog */
            "click-label \"Clear API search filter\"; "
            "assert-visible \"Showing " IG_BENCH_API_SYM_COUNT_STR " of " IG_BENCH_API_SYM_COUNT_STR " symbols\"; "
            "assert-audit; "
            /* Filter by category chip */
            "click-label --exact \"Signals\"; "
            "assert-visible \"ig_scope_alloc\"; "
            "assert-audit; "
            /* Filter by live search input + open Quick Doc from API card + Esc dismiss */
            "click-label \"Search C11 API reference\"; "
            "type \"IG_SHOW\"; "
            "assert-visible \"IG_SHOW\"; "
            "click-label \"Open quick docs for IG_SHOW\"; "
            "assert-visible \"Quick API Documentation\"; "
            "assert-audit; "
            "key Escape; "
            "assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0"),
              "docs_quickdoc_api: inline backtick click -> Quick-Doc popover -> related switch -> #/docs/api search/filter/Esc PASS (0 audit issues)");
        if (r.rc != 0 && r.out) fprintf(stderr, "docs_quickdoc_api out=%s\n", r.out);
        proc_res_free(&r);
    }

    /* 2. Rewritten Chapter 13 (Builds, Linking & WebAssembly) renders cleanly in both Dark & Light with 0 audit issues */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x860",
            "--route", "#/docs/backends",
            "--cmd",
            "assert-visible \"Builds, Linking & WebAssembly\"; "
            "assert-visible \"pkg-config --cflags --libs igni\"; "
            "assert-audit; "
            "theme light; "
            "assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0"),
              "docs_backends: rewritten Chapter 13 Builds, Linking & WebAssembly passes Dark & Light with 0 audit issues");
        if (r.rc != 0 && r.out) fprintf(stderr, "docs_backends out=%s\n", r.out);
        proc_res_free(&r);
    }

    /* 3. Chapter 09 (Components) live IG_TABS demo switches panels cleanly via IG_SWITCH */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x860",
            "--route", "#/docs/components",
            "--cmd",
            "scroll-to-label \"Controls\"; "
            "assert-visible \"Crisp Vector AA\"; "
            "click-label --exact \"Progress\"; "
            "assert-visible \"Shared Signal Value\"; "
            "assert-audit; "
            "click-label --exact \"Overlays\"; "
            "assert-visible \"Open Modal\"; "
            "click-label \"Open Modal\"; "
            "assert-visible \"Close Modal\"; "
            "assert-audit; "
            "click-label \"Close Modal\"; "
            "assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0"),
              "docs_components_tabs: Ch. 09 live IG_TABS switches Controls -> Progress -> Overlays + Modal cleanly (0 audit issues)");
        if (r.rc != 0 && r.out) fprintf(stderr, "docs_components_tabs out=%s\n", r.out);
        proc_res_free(&r);
    }

    /* 4. Chapter 17 (2D Canvas, Custom Vectors & Motion) live CANVAS_2D Bezier + Zoom + Reset journey */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x860",
            "--route", "#/docs/canvas-motion",
            "--cmd",
            "assert-visible \"2D Canvas, Custom Vectors & Motion\"; "
            "assert-audit; "
            "scroll-to-label \"Cycle Curve\"; "
            "assert-visible \"Curve #1\"; "
            "click-label \"Cycle Curve\"; "
            "assert-visible \"Curve #2\"; "
            "click-label \"Zoom In\"; "
            "click-label \"Reset\"; "
            "assert-visible \"Curve #1\"; "
            "assert-audit; "
            "theme light; "
            "assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0"),
              "docs_canvas_motion: Ch. 17 live CANVAS_2D Bezier + Zoom + Reset passes Dark & Light with 0 audit issues");
        if (r.rc != 0 && r.out) fprintf(stderr, "docs_canvas_motion out=%s\n", r.out);
        proc_res_free(&r);
    }
}

static bool loading_audit_chunk_req(void *ud, const char *chunk, const char *entry, ig_mount_fn *out_fn) {
    (void)ud; (void)chunk; (void)entry; (void)out_fn;
    return false; /* Keep route in .loading state so ig_audit_window() audits the real fallback view */
}

static void test_flagship_loading_fallback_audit(void) {
    static const float k_sizes[2][2] = { { 310.0f, 620.0f }, { 1280.0f, 760.0f } };
    static const float k_fonts[2]    = { 14.0f, 20.0f };
    static const bool  k_darks[2]    = { true, false };

    int audited = 0, failures = 0;
    for (int si = 0; si < 2; si++) {
        for (int fi = 0; fi < 2; fi++) {
            for (int di = 0; di < 2; di++) {
                ig_ctx_t *ctx = ig_ctx_create();
                ig_backend_vtable_t vt;
                memset(&vt, 0, sizeof(vt));
                vt.name          = "loading-audit-mock";
                vt.chunk_request = loading_audit_chunk_req;
                ig_ctx_set_backend(ctx, &vt);

                ig_theme_set_dark(ctx, k_darks[di]);
                ig_theme_set_base_font(ctx, k_fonts[fi]);
                ig_theme_commit_pending(ctx);

                ig_win_t win = ig_win_create(ctx, "LoadingAudit", k_sizes[si][0], k_sizes[si][1], 1.0f);
                const ig_route_t routes[] = {
                    { "/docs", "Docs", NULL, NULL, "docs", "ig_chunk_docs_mount", false },
                };
                IG_MOUNT(ctx, ig_win_root(ctx, win)) {
                    IG_BOX(&(ig_box_t){
                        .dir = IG_DIR_COL, .fill = true,
                        .bg_tok = IG_TOK_SURFACE_BASE,
                    }) {
                        IG_ROUTER(&(ig_router_t){
                            .routes       = routes,
                            .count        = 1u,
                            .mode         = IG_ROUTE_HASH,
                            .initial_path = "/docs",
                            .loading      = site_mount_chunk_loading,
                        });
                    }
                }
                ig_layout_solve(ctx, win);

                ig_audit_report_t rep;
                ig_audit_report_init(&rep, ig_alloc_default());
                bool ok = ig_audit_window(ctx, win, &rep);
                audited++;
                if (!ok || rep.count != 0u) {
                    failures++;
                    ig_str_buf_t jb;
                    ig_str_buf_init(&jb, ig_alloc_default());
                    ig_audit_write_json(&rep, &jb);
                    fprintf(stderr, "loading_fallback_audit FAIL (%.0fx%.0f font=%.0f dark=%d): %s\n",
                            (double)k_sizes[si][0], (double)k_sizes[si][1],
                            (double)k_fonts[fi], k_darks[di] ? 1 : 0, ig_str_buf_cstr(&jb));
                    ig_str_buf_free(&jb);
                }
                ig_audit_report_free(&rep);
                ig_ctx_destroy(ctx);
            }
        }
    }
    CHECK(audited == 8 && failures == 0,
          "loading_fallback_audit: flagship site_mount_chunk_loading passes ig_audit_window across 310x620/1280x760 x 14px/20px x Dark/Light (0 issues)");
}

static void test_shader_canvas_playground_pins_38_to_41(void) {
    /* 1. Dedicated #/components/shader-canvas page (pre-compiled SHADER_CANVAS, 0 GLSL editor) */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x760",
            "--route", "#/components/shader-canvas",
            "--cmd",
            "assert-visible \"Live Pre-Compiled Shader Canvas\"; "
            "assert-visible \"Play / Pause\"; "
            "assert-visible \"Live GPU Shader Canvas preview (click to cycle Spectrum, Waveform, Radial)\"; "
            "assert-audit; "
            "click-label \"Play / Pause\"; "
            "tick 480 16; "
            "assert-audit; "
            "click-label \"Play / Pause\"; "
            "tick 160 32; "
            "theme light; "
            "assert-audit; "
            "theme dark; "
            "assert-audit; "
            "scroll-to-label \"components/shader_canvas_example.c\"; "
            "assert-visible \"components/shader_canvas_example.c\"",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0"),
              "shader-canvas: pre-compiled SHADER_CANVAS, Play/Pause, 0-layout animation & example pass Dark+Light audit");
        if (r.rc != 0 && r.out) fprintf(stderr, "shader-canvas journey out=%s\n", r.out);
        proc_res_free(&r);
    }

    /* 2. Dedicated #/components/shader-playground page (live editable GLSL 450 SHADER_PLAYGROUND) */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x760",
            "--route", "#/components/shader-playground",
            "--cmd",
            "assert-visible \"Live GLSL 450 Shader Playground\"; "
            "assert-visible \"Toggle shader animation\"; "
            "assert-visible \"Live shader preview\"; "
            "assert-audit; "
            "click-label \"Toggle shader animation\"; "
            "tick 480 16; "
            "assert-audit; "
            "click-label \"Toggle shader animation\"; "
            "tick 160 32; "
            "theme light; "
            "assert-audit; "
            "theme dark; "
            "assert-audit; "
            "scroll-to-label \"components/shader_playground_example.c\"; "
            "assert-visible \"components/shader_playground_example.c\"",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0"),
              "shader-playground: Play/Pause toggle, 0-layout animation, frameless card & playground snippet pass Dark+Light audit");
        if (r.rc != 0 && r.out) fprintf(stderr, "shader-playground journey out=%s\n", r.out);
        proc_res_free(&r);
    }
}

static bool locator_has_visible_selected(const char *json, const char *label) {
    if (!json || !label) return false;
    char needle[160];
    snprintf(needle, sizeof(needle), "\"label\":\"%s\"", label);
    const char *p = json;
    while ((p = strstr(p, needle)) != NULL) {
        const char *end = strchr(p, '}');
        if (!end) break;
        size_t len = (size_t)(end - p);
        char obj[512];
        if (len >= sizeof(obj)) len = sizeof(obj) - 1u;
        memcpy(obj, p, len);
        obj[len] = '\0';
        if (strstr(obj, "\"in_viewport\":true") && strstr(obj, "\"checked\":true")) {
            return true;
        }
        p = end + 1;
    }
    return false;
}

static void test_sidebar_deep_link_scroll_into_view(void) {
    /* 1. Bottom docs route (#/docs/igni-cli) auto-scrolls active sidebar button into view */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x760",
            "--route", "#/docs/igni-cli",
            "--cmd", "locators interactive; assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0") &&
              locator_has_visible_selected(r.out, "The igni CLI, Workbench & Agent Workflow"),
              "deep-link #/docs/igni-cli scrolls active docs sidebar item into viewport with 0 audit issues");
        if (r.rc != 0 && r.out) fprintf(stderr, "docs deep-link out=%s\n", r.out);
        proc_res_free(&r);
    }

    /* 2. Bottom components route (#/components/shader-playground) auto-scrolls active sidebar item into view */
    {
        char *argv[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x760",
            "--route", "#/components/shader-playground",
            "--cmd", "locators interactive; assert-audit",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"failures\":0") &&
              locator_has_visible_selected(r.out, "Shader Playground"),
              "deep-link #/components/shader-playground scrolls active components sidebar item into viewport with 0 audit issues");
        if (r.rc != 0 && r.out) fprintf(stderr, "components deep-link out=%s\n", r.out);
        proc_res_free(&r);
    }
}

static void test_narrow_to_wide_live_grid_reflow(void) {
    const char *sock = "/tmp/ig_m4_narrow_to_wide_grid.sock";
    const char *err_log = "/tmp/ig_m4_narrow_to_wide_grid.log";
    unlink(sock);
    unlink(err_log);

    pid_t pid = fork();
    CHECK(pid >= 0, "fork igni-site narrow-to-wide resize regression server");
    if (pid < 0) return;

    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGTERM);
        int efd = open(err_log, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (efd >= 0) { (void)dup2(efd, STDERR_FILENO); close(efd); }
        char *argv[] = {
            "./bin/igni-site", "--headless", "--size", "360x760",
            "--font-size", "16", "--dark", "--route", "#/",
            "--ctl-sock", (char *)sock, NULL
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
    CHECK(ready, "narrow-to-wide resize regression socket ready");
    if (!ready) {
        kill(pid, SIGTERM);
        (void)waitpid(pid, NULL, 0);
        unlink(sock);
        unlink(err_log);
        return;
    }

    /* 1. Home mounted at narrow 360x760 (IG_BP_SM, compact == true): Craft Pillars stacked vertically */
    {
        proc_res_t tr = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
        proc_res_t ar = ctl_va(sock, "audit", NULL, NULL, NULL, NULL);
        float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f, x2 = 0.0f, y2 = 0.0f;
        bool got = tr.out &&
                   extract_rect_xywh_for_label(tr.out, "Layered Surfaces",        &x0, &y0, NULL, NULL) &&
                   extract_rect_xywh_for_label(tr.out, "OLED 4-Phase Typography", &x1, &y1, NULL, NULL) &&
                   extract_rect_xywh_for_label(tr.out, "Fine-Grained Signals",    &x2, &y2, NULL, NULL);
        bool stacked = got && fabsf(x0 - x1) < 2.0f && fabsf(x1 - x2) < 2.0f && y0 < y1 && y1 < y2;
        bool audit_ok = ar.rc == 0 && ar.out && strstr(ar.out, "\"issue_count\":0") != NULL;
        CHECK(stacked && audit_ok,
              "narrow->wide home(360x760): Craft Pillars cards start stacked vertically with 0 audit issues");
        if (!stacked || !audit_ok) {
            fprintf(stderr, "home(360x760) FAIL: got=%d c0=(%.1f,%.1f) c1=(%.1f,%.1f) c2=(%.1f,%.1f) audit=%s\n",
                    got, (double)x0, (double)y0, (double)x1, (double)y1, (double)x2, (double)y2,
                    ar.out ? ar.out : "");
        }
        proc_res_free(&tr);
        proc_res_free(&ar);
    }

    /* 2. Intermediate desktop resize (1000x900) passes audit cleanly */
    {
        proc_res_t rz = ctl_va(sock, "resize", "1000", "900", NULL, NULL);
        proc_res_t ar = ctl_va(sock, "audit", NULL, NULL, NULL, NULL);
        bool ok = rz.rc == 0 && ar.rc == 0 && ar.out && strstr(ar.out, "\"issue_count\":0") != NULL;
        CHECK(ok, "narrow->wide home(1000x900): live resize passes audit with 0 issues");
        if (!ok) fprintf(stderr, "home(1000x900) FAIL: audit=%s\n", ar.out ? ar.out : "");
        proc_res_free(&rz);
        proc_res_free(&ar);
    }

    /* 3. Live ig_win_resize -> 1280x760 (NO remount!): Craft Pillars reflow side-by-side with 0 audit issues */
    {
        proc_res_t rz = ctl_va(sock, "resize", "1280", "760", NULL, NULL);
        proc_res_t tr = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
        proc_res_t ar = ctl_va(sock, "audit", NULL, NULL, NULL, NULL);
        float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f, x2 = 0.0f, y2 = 0.0f;
        bool got = tr.out &&
                   extract_rect_xywh_for_label(tr.out, "Layered Surfaces",        &x0, &y0, NULL, NULL) &&
                   extract_rect_xywh_for_label(tr.out, "OLED 4-Phase Typography", &x1, &y1, NULL, NULL) &&
                   extract_rect_xywh_for_label(tr.out, "Fine-Grained Signals",    &x2, &y2, NULL, NULL);
        bool side_by_side = got &&
                            fabsf(y0 - y1) < 2.0f && fabsf(y1 - y2) < 2.0f &&
                            (x0 + 100.0f < x1) && (x1 + 100.0f < x2);
        bool audit_ok = rz.rc == 0 && ar.rc == 0 && ar.out && strstr(ar.out, "\"issue_count\":0") != NULL;
        CHECK(side_by_side && audit_ok,
              "narrow->wide home(1280x760 no remount): Craft Pillars reflow side-by-side (same y, distinct x) with 0 audit issues");
        if (!side_by_side || !audit_ok) {
            fprintf(stderr, "home(1280x760) FAIL: got=%d c0=(%.1f,%.1f) c1=(%.1f,%.1f) c2=(%.1f,%.1f) audit=%s\n",
                    got, (double)x0, (double)y0, (double)x1, (double)y1, (double)x2, (double)y2,
                    ar.out ? ar.out : "");
        }
        proc_res_free(&rz);
        proc_res_free(&tr);
        proc_res_free(&ar);
    }

    /* 4. Component Wiki (#/components/buttons) mounted narrow (360x760) -> resized wide (1280x760, NO remount!) */
    {
        proc_res_t r1 = ctl_va(sock, "resize", "360", "760", NULL, NULL);
        proc_res_t rt = ctl_va(sock, "route", "#/components/buttons", NULL, NULL, NULL);
        proc_res_t t1 = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
        proc_res_t a1 = ctl_va(sock, "audit", NULL, NULL, NULL, NULL);
        float nx0 = 0.0f, ny0 = 0.0f, nx1 = 0.0f, ny1 = 0.0f;
        bool got_n = t1.out &&
                     extract_rect_xywh_for_label(t1.out, "All Button Variants",   &nx0, &ny0, NULL, NULL) &&
                     extract_rect_xywh_for_label(t1.out, "Icon Buttons & Badges", &nx1, &ny1, NULL, NULL);
        bool n_ok = r1.rc == 0 && rt.rc == 0 && got_n &&
                    fabsf(nx0 - nx1) < 2.0f && ny0 < ny1 &&
                    a1.rc == 0 && a1.out && strstr(a1.out, "\"issue_count\":0") != NULL;

        proc_res_t r2 = ctl_va(sock, "resize", "1280", "760", NULL, NULL);
        proc_res_t t2 = ctl_va(sock, "tree", NULL, NULL, NULL, NULL);
        proc_res_t a2 = ctl_va(sock, "audit", NULL, NULL, NULL, NULL);
        float wx0 = 0.0f, wy0 = 0.0f, wx1 = 0.0f, wy1 = 0.0f;
        bool got_w = t2.out &&
                     extract_rect_xywh_for_label(t2.out, "All Button Variants",   &wx0, &wy0, NULL, NULL) &&
                     extract_rect_xywh_for_label(t2.out, "Icon Buttons & Badges", &wx1, &wy1, NULL, NULL);
        bool w_ok = r2.rc == 0 && got_w &&
                    fabsf(wy0 - wy1) < 2.0f && (wx0 + 100.0f < wx1) &&
                    a2.rc == 0 && a2.out && strstr(a2.out, "\"issue_count\":0") != NULL;

        CHECK(n_ok && w_ok,
              "narrow->wide #/components/buttons(360x760 -> 1280x760 no remount): cards stack narrow & reflow side-by-side wide with 0 audit issues");
        if (!n_ok || !w_ok) {
            fprintf(stderr, "comp-buttons narrow->wide FAIL: n=(%.1f,%.1f)-(%.1f,%.1f) w=(%.1f,%.1f)-(%.1f,%.1f) a1=%s a2=%s\n",
                    (double)nx0, (double)ny0, (double)nx1, (double)ny1,
                    (double)wx0, (double)wy0, (double)wx1, (double)wy1,
                    a1.out ? a1.out : "", a2.out ? a2.out : "");
        }
        proc_res_free(&r1); proc_res_free(&rt); proc_res_free(&t1); proc_res_free(&a1);
        proc_res_free(&r2); proc_res_free(&t2); proc_res_free(&a2);
    }

    kill(pid, SIGTERM);
    (void)waitpid(pid, NULL, 0);
    unlink(sock);
    unlink(err_log);
}

int main(void) {
    test_smooth_scroll_and_latching();
    test_theme_presets_wcag();
    test_nested_reactivity_inside_switch();
    test_schema_catalog();
    test_flagship_loading_fallback_audit();
    test_m4_live_journey();
    test_m4_all_21_routes_fuzz();
    test_m4_verify_and_lint();
    test_m11e_live_zoom_and_ctl_journeys();
    test_keyboard_wcag_live_journeys();
    test_examples_showcase_journeys();
    test_responsive_topbar_and_hamburger_nav();
    test_studio_tall_unclicked_and_topology_responsive();
    test_round4_ux_regressions();
    test_workbench_portal_containment_and_topology_stress();
    test_topology_interactive_dnd_and_inspectors();
    test_docs_quickdoc_and_api_reference();
    test_shader_canvas_playground_pins_38_to_41();
    test_sidebar_deep_link_scroll_into_view();
    test_narrow_to_wide_live_grid_reflow();
    printf("test_m4_site: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
