/*
 * tests/test_m3_journeys.c — Pure-C11 Live Headless Vulkan + Control-Socket
 * Interactive Journey Suite, Anti-Flicker Watchdog, Roundtrip Pixel-Diff,
 * Rotated-Quad AA Smoothness Regression, Workbench Audit, Verify Matrix & Lint Gate.
 *
 * ZERO Python, ZERO /bin/sh (system/popen), direct fork/execvp + PR_SET_PDEATHSIG.
 */
#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE

#include <igniteui/core/iui_version.h>

#include <ctype.h>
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
    if (pid < 0) {
        close(pfd[0]); close(pfd[1]);
        return res;
    }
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

static proc_res_t ctl_cmd_va(const char *sock, const char *c1, const char *c2,
                             const char *c3, const char *c4, const char *c5, const char *c6) {
    char *argv[12];
    int n = 0;
    argv[n++] = "./bin/igni";
    argv[n++] = "ctl";
    argv[n++] = "--sock";
    argv[n++] = (char *)sock;
    if (c1) argv[n++] = (char *)c1;
    if (c2) argv[n++] = (char *)c2;
    if (c3) argv[n++] = (char *)c3;
    if (c4) argv[n++] = (char *)c4;
    if (c5) argv[n++] = (char *)c5;
    if (c6) argv[n++] = (char *)c6;
    argv[n] = NULL;
    return run_exec_capture(argv);
}

static proc_res_t ctl1(const char *sock, const char *c1) {
    return ctl_cmd_va(sock, c1, NULL, NULL, NULL, NULL, NULL);
}
static proc_res_t ctl2(const char *sock, const char *c1, const char *c2) {
    return ctl_cmd_va(sock, c1, c2, NULL, NULL, NULL, NULL);
}
static proc_res_t ctl3(const char *sock, const char *c1, const char *c2, const char *c3) {
    return ctl_cmd_va(sock, c1, c2, c3, NULL, NULL, NULL);
}
static proc_res_t ctl5(const char *sock, const char *c1, const char *c2, const char *c3,
                       const char *c4, const char *c5) {
    return ctl_cmd_va(sock, c1, c2, c3, c4, c5, NULL);
}

typedef struct {
    float x, y, w, h;
} rect_f_t;

/* Parse `"label":"<needle>"` and find `"rect":[x,y,w,h]` in the SAME JSON object (rect precedes label) */
static bool find_label_rect(const char *tree_json, const char *exact_label, rect_f_t *out) {
    if (!tree_json || !exact_label || !out) return false;
    char pat[256];
    snprintf(pat, sizeof(pat), "\"label\":\"%s\"", exact_label);
    const char *p = strstr(tree_json, pat);
    if (!p) return false;
    /* Walk backward to the opening '{' of this JSON node object */
    const char *obj_start = p;
    while (obj_start > tree_json && *obj_start != '{') obj_start--;
    const char *rp = strstr(obj_start, "\"rect\":[");
    if (!rp || rp > p) return false;
    float x = 0, y = 0, w = 0, h = 0;
    if (sscanf(rp + 8, "%f,%f,%f,%f", &x, &y, &w, &h) == 4) {
        out->x = x; out->y = y; out->w = w; out->h = h;
        return (w > 0.0f && h > 0.0f);
    }
    return false;
}

static bool extract_json_str(const char *json, const char *key, char *out, size_t cap) {
    if (!json || !key || !out || cap == 0u) return false;
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\":\"", key);
    const char *p = strstr(json, pat);
    if (!p) return false;
    p += strlen(pat);
    size_t i = 0u;
    while (*p && *p != '"' && i + 1u < cap) {
        out[i++] = *p++;
    }
    out[i] = '\0';
    return true;
}

static bool extract_json_u32(const char *json, const char *key, uint32_t *out) {
    if (!json || !key || !out) return false;
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\":", key);
    const char *p = strstr(json, pat);
    if (!p) return false;
    p += strlen(pat);
    unsigned long v = 0;
    if (sscanf(p, "%lu", &v) == 1) {
        *out = (uint32_t)v;
        return true;
    }
    return false;
}

static void sleep_ms(int ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    (void)nanosleep(&ts, NULL);
}

/* ── Rotated-Quad AA Smoothness Regression Check (M2 Showcase PNG) ── */
static void test_rotated_quad_aa_smoothness(void) {
    const char *png_path = "/tmp/iui_m3_test_m2_aa.png";
    unlink(png_path);
    /* Test --render-png alias on m2-showcase as well */
    char *argv[] = {
        "./bin/ignite-m2-showcase", "--size", "960x720", "--dpi", "1.25",
        "--render-png", (char *)png_path, NULL
    };
    proc_res_t r = run_exec_capture(argv);
    CHECK(r.rc == 0, "m2-showcase renders 1.25x HiDPI screenshot cleanly");
    proc_res_free(&r);

    FILE *fp = fopen(png_path, "rb");
    CHECK(fp != NULL, "m2-showcase PNG created");
    if (!fp) return;

    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png ? png_create_info_struct(png) : NULL;
    if (!png || !info || setjmp(png_jmpbuf(png))) {
        if (png) png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        CHECK(false, "libpng decode m2-showcase screenshot");
        return;
    }
    png_init_io(png, fp);
    png_read_info(png, info);
    uint32_t w = png_get_image_width(png, info);
    uint32_t h = png_get_image_height(png, info);
    uint8_t *rgba = (uint8_t *)malloc((size_t)w * h * 4u);
    png_bytep *rows = (png_bytep *)malloc((size_t)h * sizeof(png_bytep));
    for (uint32_t y = 0; y < h; y++) rows[y] = rgba + (size_t)y * w * 4u;
    png_read_image(png, rows);
    free(rows);
    png_destroy_read_struct(&png, &info, NULL);
    fclose(fp);

    /* Expected physical size at 960x720 @ 1.25x = 1200x900 */
    CHECK(w == 1200u && h == 900u, "HiDPI 1.25x physical framebuffer is exact 1200x900");

    /*
     * Inspect gradient/AA transitions across the lower-right rotated affine card region.
     * A smooth Euclidean SDF anti-aliased edge produces multi-step intermediate luminance
     * transitions (8..180 delta between adjacent pixels) along diagonal borders instead
     * of clipped binary stair-stepping.
     */
    uint32_t smooth_aa_edges = 0u;
    uint32_t x0 = w / 2u, x1 = (w * 95u) / 100u;
    uint32_t y0 = (h * 45u) / 100u, y1 = (h * 92u) / 100u;
    for (uint32_t y = y0; y + 1u < y1; y++) {
        for (uint32_t x = x0; x + 1u < x1; x++) {
            size_t o  = ((size_t)y * w + x) * 4u;
            size_t ox = ((size_t)y * w + (x + 1u)) * 4u;
            size_t oy = ((size_t)(y + 1u) * w + x) * 4u;
            int d1 = abs((int)rgba[o] - (int)rgba[ox]) + abs((int)rgba[o + 1] - (int)rgba[ox + 1]) + abs((int)rgba[o + 2] - (int)rgba[ox + 2]);
            int d2 = abs((int)rgba[o] - (int)rgba[oy]) + abs((int)rgba[o + 1] - (int)rgba[oy + 1]) + abs((int)rgba[o + 2] - (int)rgba[oy + 2]);
            /* Diagonal AA pixel has partial non-zero slope along both X and Y */
            if (d1 >= 12 && d1 <= 180 && d2 >= 12 && d2 <= 180) {
                smooth_aa_edges++;
            }
        }
    }
    CHECK(smooth_aa_edges > 250u, "Rotated affine card exhibits smooth diagonal SDF anti-aliasing without triangle clipping");
    free(rgba);
    unlink(png_path);
}

/* ── Live Headless Vulkan + --ctl-sock Interactive Journey Suite ── */
static void test_live_m3_journeys(void) {
    char sock[128];
    snprintf(sock, sizeof(sock), "/tmp/iui_m3_journey_%d.sock", (int)getpid());
    unlink(sock);

    int err_pipe[2];
    CHECK(pipe(err_pipe) == 0, "create stderr pipe for showcase");
    if (err_pipe[0] < 0) return;
    (void)fcntl(err_pipe[0], F_SETFL, O_NONBLOCK);

    pid_t pid = fork();
    CHECK(pid >= 0, "fork ignite-m3-showcase headless server");
    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGTERM);
        (void)dup2(err_pipe[1], STDERR_FILENO);
        close(err_pipe[0]); close(err_pipe[1]);
        char *argv[] = {
            "./bin/ignite-m3-showcase", "--headless", "--size", "1280x960",
            "--dark", "--ctl-sock", sock, NULL
        };
        execvp(argv[0], argv);
        _exit(127);
    }
    close(err_pipe[1]);

    /* Event-driven poll until socket accepts ping (max 4s) */
    bool ready = false;
    for (int i = 0; i < 80; i++) {
        struct stat st;
        if (stat(sock, &st) == 0) {
            proc_res_t pr = ctl1(sock, "ping");
            if (pr.rc == 0 && pr.out && strstr(pr.out, "\"ok\":true")) {
                ready = true;
                proc_res_free(&pr);
                break;
            }
            proc_res_free(&pr);
        }
        sleep_ms(25);
    }
    CHECK(ready, "ignite-m3-showcase headless server responds to ping");
    if (!ready) {
        kill(pid, SIGTERM);
        waitpid(pid, NULL, 0);
        close(err_pipe[0]);
        unlink(sock);
        return;
    }

    /* 1. Initial audit + tree + state */
    proc_res_t ra = ctl1(sock, "audit");
    CHECK(ra.rc == 0 && ra.out && strstr(ra.out, "\"ok\":true") != NULL, "initial live audit passes WCAG");
    proc_res_free(&ra);

    /* 1b. Dark -> Light -> Dark 100% Idempotent Roundtrip Pixel-Diff (clean state, no transient toast) */
    {
        const char *p_d1 = "/tmp/iui_m3_dark1.png";
        const char *p_lt = "/tmp/iui_m3_light.png";
        const char *p_d2 = "/tmp/iui_m3_dark2.png";
        unlink(p_d1); unlink(p_lt); unlink(p_d2);

        proc_res_t s1 = ctl2(sock, "screenshot", p_d1); CHECK(s1.rc == 0, "screenshot dark1"); proc_res_free(&s1);
        proc_res_t tl = ctl2(sock, "theme", "light");   CHECK(tl.rc == 0, "switch theme light"); proc_res_free(&tl);
        proc_res_t s2 = ctl2(sock, "screenshot", p_lt); CHECK(s2.rc == 0, "screenshot light"); proc_res_free(&s2);
        proc_res_t td = ctl2(sock, "theme", "dark");    CHECK(td.rc == 0, "switch theme dark"); proc_res_free(&td);
        proc_res_t s3 = ctl2(sock, "screenshot", p_d2); CHECK(s3.rc == 0, "screenshot dark2"); proc_res_free(&s3);

        char *diff_rt[] = { "./bin/igni", "ctl", "diff", (char *)p_d1, (char *)p_d2, "--max-pct", "0.0", NULL };
        proc_res_t dr = run_exec_capture(diff_rt);
        CHECK(dr.rc == 0 && dr.out && strstr(dr.out, "\"diff_pct\":0.0000") != NULL,
              "Dark->Light->Dark roundtrip pixel-diff is exact 0.0000%");
        if (dr.rc != 0) fprintf(stderr, "roundtrip diff: %s\n", dr.out ? dr.out : "");
        proc_res_free(&dr);

        char *diff_dl[] = { "./bin/igni", "ctl", "diff", (char *)p_d1, (char *)p_lt, "--min-pct", "30.0", NULL };
        proc_res_t dl = run_exec_capture(diff_dl);
        CHECK(dl.rc == 0 && dl.out && strstr(dl.out, "\"ok\":true") != NULL,
              "Dark vs Light theme screenshot differs >= 30%");
        proc_res_free(&dl);

        unlink(p_d1); unlink(p_lt); unlink(p_d2);
    }

    proc_res_t rt = ctl1(sock, "tree");
    CHECK(rt.rc == 0 && rt.out && strstr(rt.out, "tf=Ignite") != NULL, "initial telemetry shows tf=Ignite");

    /* 2. Cursor Inheritance Regression: hovering center of Pulse button (hits child text) -> IUI_CURSOR_POINTER (2) */
    rect_f_t r_pulse = {0};
    CHECK(find_label_rect(rt.out, "Pulse", &r_pulse), "locate Pulse button in tree");
    {
        char sx[32], sy[32];
        snprintf(sx, sizeof(sx), "%.1f", (double)(r_pulse.x + r_pulse.w * 0.5f));
        snprintf(sy, sizeof(sy), "%.1f", (double)(r_pulse.y + r_pulse.h * 0.5f));
        proc_res_t rh = ctl3(sock, "hover", sx, sy);
        uint32_t cur = 0u;
        CHECK(rh.rc == 0 && extract_json_u32(rh.out, "cursor", &cur) && cur == 2u,
              "hovering child text inside Button resolves inherited IUI_CURSOR_POINTER (2)");
        proc_res_free(&rh);
    }

    /* 3. TextField typing, Ctrl+A, Ctrl+C, Right, Ctrl+V, Ctrl+Z, Ctrl+Y */
    {
        proc_res_t c = ctl2(sock, "click-label", "Primary TextField");
        CHECK(c.rc == 0, "click-label Primary TextField");
        proc_res_free(&c);

        c = ctl2(sock, "key", "End"); proc_res_free(&c);
        c = ctl2(sock, "type", "UI"); CHECK(c.rc == 0, "type into TextField"); proc_res_free(&c);
        proc_res_t t1 = ctl1(sock, "tree");
        CHECK(t1.out && strstr(t1.out, "tf=IgniteUI") != NULL, "TextField updated to IgniteUI");
        proc_res_free(&t1);

        c = ctl2(sock, "key", "Ctrl+a"); proc_res_free(&c);
        c = ctl2(sock, "key", "Ctrl+c"); proc_res_free(&c);
        c = ctl2(sock, "key", "Right");  proc_res_free(&c);
        c = ctl2(sock, "key", "Ctrl+v"); proc_res_free(&c);
        proc_res_t t2 = ctl1(sock, "tree");
        CHECK(t2.out && strstr(t2.out, "tf=IgniteUIIgniteUI") != NULL, "TextField Ctrl+A/C/V duplicated text");
        proc_res_free(&t2);

        c = ctl2(sock, "key", "Ctrl+z"); proc_res_free(&c);
        proc_res_t t3 = ctl1(sock, "tree");
        CHECK(t3.out && strstr(t3.out, "tf=IgniteUI |") != NULL, "TextField Ctrl+Z undone paste");
        proc_res_free(&t3);

        c = ctl2(sock, "key", "Ctrl+y"); proc_res_free(&c);
        proc_res_t t4 = ctl1(sock, "tree");
        CHECK(t4.out && strstr(t4.out, "tf=IgniteUIIgniteUI") != NULL, "TextField Ctrl+Y redone paste");
        proc_res_free(&t4);
    }

    /* 4. Code Editor multiline editing & undo */
    {
        proc_res_t c = ctl2(sock, "click-label", "C11 Code Editor");
        CHECK(c.rc == 0, "click-label C11 Code Editor");
        proc_res_free(&c);

        proc_res_t tb = ctl1(sock, "tree");
        bool had_7 = tb.out && strstr(tb.out, "lines=7") != NULL;
        proc_res_free(&tb);
        CHECK(had_7, "Code Editor starts with 7 lines (trailing newline)");

        c = ctl2(sock, "key", "Enter"); proc_res_free(&c);
        c = ctl2(sock, "type", "// live edit"); proc_res_free(&c);
        proc_res_t ta = ctl1(sock, "tree");
        CHECK(ta.out && strstr(ta.out, "lines=8") != NULL, "Code Editor Enter + type incremented line count to 8");
        proc_res_free(&ta);

        c = ctl2(sock, "key", "Ctrl+z"); proc_res_free(&c);
        c = ctl2(sock, "key", "Ctrl+z"); proc_res_free(&c);
        proc_res_t tu = ctl1(sock, "tree");
        CHECK(tu.out && strstr(tu.out, "lines=7") != NULL, "Code Editor Ctrl+Z restored 7 lines");
        proc_res_free(&tu);
    }

    /* 5. Selectable static text drag-highlight + Ctrl+C -> paste into TextField */
    {
        rect_f_t r_title = {0};
        CHECK(find_label_rect(rt.out, "Component & Text Engine Showcase", &r_title),
              "locate selectable title text in tree");
        char x0[32], y0[32], x1[32], y1[32];
        snprintf(x0, sizeof(x0), "%.1f", (double)(r_title.x + 2.0f));
        snprintf(y0, sizeof(y0), "%.1f", (double)(r_title.y + r_title.h * 0.5f));
        snprintf(x1, sizeof(x1), "%.1f", (double)(r_title.x + 110.0f));
        snprintf(y1, sizeof(y1), "%.1f", (double)(r_title.y + r_title.h * 0.5f));
        proc_res_t d = ctl5(sock, "drag", x0, y0, x1, y1);
        CHECK(d.rc == 0, "drag-select across static heading text");
        proc_res_free(&d);

        proc_res_t c = ctl2(sock, "key", "Ctrl+c"); proc_res_free(&c);
        c = ctl2(sock, "click-label", "Primary TextField"); proc_res_free(&c);
        c = ctl2(sock, "key", "Ctrl+a"); proc_res_free(&c);
        c = ctl2(sock, "key", "Ctrl+v"); proc_res_free(&c);
        proc_res_t ts = ctl1(sock, "tree");
        CHECK(ts.out && strstr(ts.out, "tf=Comp") != NULL,
              "drag-highlighted static text copied via Ctrl+C and pasted into TextField");
        proc_res_free(&ts);
    }

    /* 6. Split Pane drag + double-click reset */
    {
        rect_f_t r_sash = {0};
        CHECK(find_label_rect(rt.out, "Workspace Split Handle", &r_sash), "locate Workspace Split Handle");
        char x0[32], y0[32], x1[32], y1[32];
        snprintf(x0, sizeof(x0), "%.1f", (double)(r_sash.x + r_sash.w * 0.5f));
        snprintf(y0, sizeof(y0), "%.1f", (double)(r_sash.y + r_sash.h * 0.5f));
        snprintf(x1, sizeof(x1), "%.1f", (double)(r_sash.x + r_sash.w * 0.5f + 160.0f));
        snprintf(y1, sizeof(y1), "%.1f", (double)(r_sash.y + r_sash.h * 0.5f));
        proc_res_t d = ctl5(sock, "drag", x0, y0, x1, y1);
        CHECK(d.rc == 0, "drag split pane sash right");
        proc_res_free(&d);

        proc_res_t t1 = ctl1(sock, "tree");
        CHECK(t1.out && strstr(t1.out, "split=50%") == NULL, "split ratio changed after sash drag");
        rect_f_t r_sash2 = {0};
        CHECK(find_label_rect(t1.out, "Workspace Split Handle", &r_sash2), "locate moved sash");
        proc_res_free(&t1);

        char dx[32], dy[32];
        snprintf(dx, sizeof(dx), "%.1f", (double)(r_sash2.x + r_sash2.w * 0.5f));
        snprintf(dy, sizeof(dy), "%.1f", (double)(r_sash2.y + r_sash2.h * 0.5f));
        proc_res_t dc = ctl3(sock, "dblclick", dx, dy);
        CHECK(dc.rc == 0, "dblclick split sash");
        proc_res_free(&dc);

        proc_res_t t2 = ctl1(sock, "tree");
        CHECK(t2.out && strstr(t2.out, "split=50%") != NULL, "dblclick sash reset split ratio to 50%");
        proc_res_free(&t2);
    }

    /* 7. 100k Virtual List wheel scroll */
    {
        rect_f_t r_vl = {0};
        CHECK(find_label_rect(rt.out, "100k Virtual List", &r_vl), "locate 100k Virtual List");
        char sx[32], sy[32];
        snprintf(sx, sizeof(sx), "%.1f", (double)(r_vl.x + r_vl.w * 0.5f));
        snprintf(sy, sizeof(sy), "%.1f", (double)(r_vl.y + r_vl.h * 0.5f));
        proc_res_t sc = ctl5(sock, "scroll", sx, sy, "0", "360");
        CHECK(sc.rc == 0, "wheel scroll 100k Virtual List");
        proc_res_free(&sc);

        proc_res_t t1 = ctl1(sock, "tree");
        CHECK(t1.out && strstr(t1.out, "vl=0") == NULL, "100k Virtual List first_visible advanced on scroll");
        proc_res_free(&t1);
    }

    /* 8. Collapsible Tree expand/collapse */
    {
        proc_res_t t0 = ctl1(sock, "tree");
        bool exp2 = t0.out && strstr(t0.out, "treeExp=2") != NULL;
        proc_res_free(&t0);
        CHECK(exp2, "Tree starts with 2 expanded directories");

        proc_res_t c = ctl2(sock, "click-label", "core");
        CHECK(c.rc == 0, "click-label core in tree");
        proc_res_free(&c);

        proc_res_t t1 = ctl1(sock, "tree");
        CHECK(t1.out && strstr(t1.out, "treeExp=1") != NULL, "Tree collapsed core -> treeExp=1");
        proc_res_free(&t1);

        c = ctl2(sock, "click-label", "core"); proc_res_free(&c);
        proc_res_t t2 = ctl1(sock, "tree");
        CHECK(t2.out && strstr(t2.out, "treeExp=2") != NULL, "Tree re-expanded core -> treeExp=2");
        proc_res_free(&t2);
    }

    /* 9. Drag-and-Drop Reorderable List (scroll body into view first) */
    {
        proc_res_t sc = ctl5(sock, "scroll", "640", "700", "0", "480");
        proc_res_free(&sc);
        proc_res_t t0 = ctl1(sock, "tree");
        rect_f_t r0 = {0}, r3 = {0};
        bool f0 = find_label_rect(t0.out, "Alpha Task", &r0);
        bool f3 = find_label_rect(t0.out, "Delta Signals", &r3);
        proc_res_free(&t0);
        CHECK(f0 && f3, "locate DnD list items Alpha Task and Delta Signals");
        if (f0 && f3) {
            char x0[32], y0[32], x1[32], y1[32];
            snprintf(x0, sizeof(x0), "%.1f", (double)(r0.x + r0.w * 0.5f));
            snprintf(y0, sizeof(y0), "%.1f", (double)(r0.y + r0.h * 0.5f));
            snprintf(x1, sizeof(x1), "%.1f", (double)(r3.x + r3.w * 0.5f));
            snprintf(y1, sizeof(y1), "%.1f", (double)(r3.y + r3.h * 0.5f));
            proc_res_t dr = ctl5(sock, "drag", x0, y0, x1, y1);
            CHECK(dr.rc == 0, "drag Alpha Task onto Delta Signals");
            proc_res_free(&dr);

            proc_res_t t1 = ctl1(sock, "tree");
            CHECK(t1.out && strstr(t1.out, "dnd0=Beta Shader") != NULL,
                  "DnD reorder moved Alpha Task and promoted Beta Shader to index 0");

            /* Bottom-to-top reorder: drag Alpha Task (now at bottom) back onto Beta Shader (top) */
            rect_f_t r_top = {0}, r_bot = {0};
            bool ft = find_label_rect(t1.out, "Beta Shader", &r_top);
            bool fb = find_label_rect(t1.out, "Alpha Task", &r_bot);
            proc_res_free(&t1);
            CHECK(ft && fb && r_bot.y > r_top.y, "locate Alpha Task below Beta Shader for bottom-to-top drag");
            if (ft && fb) {
                char bx0[32], by0[32], bx1[32], by1[32];
                snprintf(bx0, sizeof(bx0), "%.1f", (double)(r_bot.x + r_bot.w * 0.5f));
                snprintf(by0, sizeof(by0), "%.1f", (double)(r_bot.y + r_bot.h * 0.5f));
                snprintf(bx1, sizeof(bx1), "%.1f", (double)(r_top.x + r_top.w * 0.5f));
                snprintf(by1, sizeof(by1), "%.1f", (double)(r_top.y + r_top.h * 0.5f));
                proc_res_t dbu = ctl5(sock, "drag", bx0, by0, bx1, by1);
                CHECK(dbu.rc == 0, "drag bottom-to-top Alpha Task back onto Beta Shader");
                proc_res_free(&dbu);

                proc_res_t t2 = ctl1(sock, "tree");
                CHECK(t2.out && strstr(t2.out, "dnd0=Alpha Task") != NULL,
                      "DnD bottom-to-top reorder restored Alpha Task to index 0");

                /* Outside-drop cancel: drag Alpha Task horizontally far outside list (same Y) -> no reorder */
                rect_f_t r_a = {0};
                bool fa = find_label_rect(t2.out, "Alpha Task", &r_a);
                proc_res_free(&t2);
                if (fa) {
                    char ox0[32], oy0[32], ox1[32], oy1[32];
                    snprintf(ox0, sizeof(ox0), "%.1f", (double)(r_a.x + r_a.w * 0.5f));
                    snprintf(oy0, sizeof(oy0), "%.1f", (double)(r_a.y + r_a.h * 0.5f));
                    snprintf(ox1, sizeof(ox1), "12.0");
                    snprintf(oy1, sizeof(oy1), "%.1f", (double)(r_a.y + r_a.h * 0.5f));
                    proc_res_t dout = ctl5(sock, "drag", ox0, oy0, ox1, oy1);
                    CHECK(dout.rc == 0, "outside-list horizontal drag completes cleanly");
                    proc_res_free(&dout);
                    proc_res_t t3 = ctl1(sock, "tree");
                    CHECK(t3.out && strstr(t3.out, "dnd0=Alpha Task") != NULL,
                          "DnD outside-drop cancel preserves item order");
                    proc_res_free(&t3);
                }

                /* Keyboard grab + Escape cancel: Space grabs item, Escape cancels, Down does NOT reorder */
                proc_res_t ck_a = ctl2(sock, "click-label", "Alpha Task"); proc_res_free(&ck_a);
                proc_res_t sp_k = ctl2(sock, "key", "Space");              proc_res_free(&sp_k);
                proc_res_t es_k = ctl2(sock, "key", "Escape");             proc_res_free(&es_k);
                proc_res_t dn_k = ctl2(sock, "key", "Down");               proc_res_free(&dn_k);
                proc_res_t t4   = ctl1(sock, "tree");
                CHECK(t4.out && strstr(t4.out, "dnd0=Alpha Task") != NULL,
                      "DnD Space grab + Escape cancel prevents Down from reordering");
                proc_res_free(&t4);
            }
        }
        /* Scroll showcase body back to top */
        sc = ctl5(sock, "scroll", "640", "700", "0", "-480");
        proc_res_free(&sc);
    }

    /* 10. Cascading Context Menu, Submenu, Outside-Click Dismiss & Viewport Edge Clamp */
    {
        proc_res_t c = ctl2(sock, "click-label", "Menu");
        CHECK(c.rc == 0, "click-label Menu opens context menu");
        proc_res_free(&c);

        proc_res_t tm = ctl1(sock, "tree");
        rect_f_t r_exp = {0};
        CHECK(find_label_rect(tm.out, "Export", &r_exp), "locate Export parent menu item");
        CHECK(r_exp.w >= 160.0f && r_exp.w <= 420.0f,
              "Context Menu panel has compact bounded width (never 100% viewport stretch)");
        proc_res_free(&tm);

        char ex[32], ey[32];
        snprintf(ex, sizeof(ex), "%.1f", (double)(r_exp.x + r_exp.w * 0.5f));
        snprintf(ey, sizeof(ey), "%.1f", (double)(r_exp.y + r_exp.h * 0.5f));
        proc_res_t hv = ctl3(sock, "hover", ex, ey);
        CHECK(hv.rc == 0, "hover Export opens cascading submenu");
        proc_res_free(&hv);

        proc_res_t tsub = ctl1(sock, "tree");
        rect_f_t r_sub = {0};
        CHECK(find_label_rect(tsub.out, "Export PNG", &r_sub) && r_sub.w >= 160.0f && r_sub.w <= 420.0f,
              "Cascading Submenu panel also has compact bounded width");
        proc_res_free(&tsub);

        proc_res_t cs = ctl2(sock, "click-label", "Export PNG");
        CHECK(cs.rc == 0, "click-label Export PNG in cascading submenu");
        proc_res_free(&cs);

        proc_res_t ta = ctl1(sock, "tree");
        CHECK(ta.out && strstr(ta.out, "menu=export_png") != NULL, "submenu activated menu=export_png");
        proc_res_free(&ta);

        /* Outside-click dismiss + narrow viewport edge-flip/clamping */
        proc_res_t rsz = ctl3(sock, "resize", "460", "320");
        CHECK(rsz.rc == 0, "resize window to 460x320 to stress Context Menu edge clamping");
        proc_res_free(&rsz);

        proc_res_t cm2 = ctl2(sock, "click-label", "Menu");
        CHECK(cm2.rc == 0, "open Context Menu near narrow viewport edge");
        proc_res_free(&cm2);

        proc_res_t tm2 = ctl1(sock, "tree");
        rect_f_t r_m1 = {0}, r_m2 = {0};
        bool has_m1 = find_label_rect(tm2.out, "Copy Buffer", &r_m1);
        bool has_m2 = find_label_rect(tm2.out, "Toggle Theme", &r_m2);
        proc_res_free(&tm2);
        CHECK(has_m1 && has_m2 &&
              r_m1.x >= -0.5f && r_m1.y >= -0.5f &&
              (r_m1.x + r_m1.w) <= 460.5f && (r_m2.y + r_m2.h) <= 320.5f,
              "Context Menu clamps/flips cleanly strictly inside 460x320 viewport bounds");

        /* Click outside the menu at bottom-left corner -> must dismiss menu cleanly */
        proc_res_t clk_out = ctl3(sock, "click", "8", "312");
        CHECK(clk_out.rc == 0, "outside click while Context Menu open");
        proc_res_free(&clk_out);

        proc_res_t tm3 = ctl1(sock, "tree");
        rect_f_t r_gone = {0};
        CHECK(!find_label_rect(tm3.out, "Copy Buffer", &r_gone),
              "outside click dismissed Context Menu cleanly");
        proc_res_free(&tm3);

        proc_res_t rsz_back = ctl3(sock, "resize", "1280", "960");
        CHECK(rsz_back.rc == 0, "restore window to 1280x960 after Context Menu edge test");
        proc_res_free(&rsz_back);
    }

    /* 11. Focus-Trapped Modal + Multi-Tab Wrap Containment + Escape Exact Opener Focus Restore */
    {
        proc_res_t c = ctl2(sock, "click-label", "Modal");
        CHECK(c.rc == 0, "click-label Modal opens modal");
        proc_res_free(&c);

        proc_res_t t1 = ctl1(sock, "tree");
        CHECK(t1.out && strstr(t1.out, "modal=open") != NULL, "modal telemetry is open");
        proc_res_free(&t1);

        /* Multi-Tab cycle: press Tab 5 times -> every focused node MUST stay inside modal & wrap! */
        uint32_t seen_ids[5] = {0};
        bool all_inside_modal = true;
        bool saw_wrap = false;
        for (int ti = 0; ti < 5; ti++) {
            proc_res_t tb = ctl2(sock, "key", "Tab");
            proc_res_free(&tb);
            proc_res_t ff = ctl1(sock, "focus");
            uint32_t fid = 0u;
            char flbl[128] = "";
            bool ok_f = ff.out && extract_json_u32(ff.out, "id", &fid) && fid != 0u &&
                        extract_json_str(ff.out, "label", flbl, sizeof(flbl));
            if (!ok_f ||
                (strstr(flbl, "Modal") == NULL && strstr(flbl, "Close") == NULL)) {
                all_inside_modal = false;
            }
            seen_ids[ti] = fid;
            for (int prev = 0; prev < ti; prev++) {
                if (seen_ids[prev] == fid && fid != 0u) saw_wrap = true;
            }
            proc_res_free(&ff);
        }
        CHECK(all_inside_modal, "multi-Tab inside modal keeps focus strictly inside modal controls");
        CHECK(saw_wrap, "multi-Tab inside modal wraps cleanly back to start of modal focus ring");

        proc_res_t esc = ctl2(sock, "key", "Escape");
        CHECK(esc.rc == 0, "Escape closes modal");
        proc_res_free(&esc);

        proc_res_t t2 = ctl1(sock, "tree");
        CHECK(t2.out && strstr(t2.out, "modal=closed") != NULL, "Escape dismissed modal cleanly");
        proc_res_free(&t2);

        proc_res_t f_rest = ctl1(sock, "focus");
        char rlbl[128] = "";
        CHECK(f_rest.rc == 0 && f_rest.out &&
              extract_json_str(f_rest.out, "label", rlbl, sizeof(rlbl)) &&
              strcmp(rlbl, "Modal") == 0,
              "Escape restored focus strictly back to exact 'Modal' opener button");
        proc_res_free(&f_rest);
    }

    /* 11b. Context-Aware Mid-Page Focus Anchor: clicking non-focusable section heading anchors Tab locally */
    {
        proc_res_t f_top = ctl2(sock, "key", "Tab");
        proc_res_free(&f_top);
        /* Click non-focusable heading below top bar, then press Tab */
        proc_res_t clk_mid = ctl2(sock, "click-label", "Sortable Table");
        proc_res_free(&clk_mid);
        proc_res_t tab_mid = ctl2(sock, "key", "Tab");
        proc_res_free(&tab_mid);
        proc_res_t foc = ctl1(sock, "focus");
        CHECK(foc.rc == 0 && foc.out &&
              strstr(foc.out, "\"keyboard_mode\":true") != NULL &&
              strstr(foc.out, "\"id\":0") == NULL &&
              strstr(foc.out, "\"label\":\"Open Modal\"") == NULL,
              "mid-page non-focusable heading click anchors Tab locally instead of snapping to top-left");
        proc_res_free(&foc);
    }

    /* 12. Vimium Hints (Ctrl+J -> hint key -> close) */
    {
        proc_res_t c = ctl2(sock, "key", "Ctrl+j");
        CHECK(c.rc == 0, "Ctrl+J toggles Vimium hints overlay");
        proc_res_free(&c);

        proc_res_t th = ctl1(sock, "tree");
        CHECK(th.out && strstr(th.out, "Vimium Hints") != NULL, "Vimium Hints overlay visible in tree");
        proc_res_free(&th);

        proc_res_t hk = ctl2(sock, "key", "Escape");
        CHECK(hk.rc == 0, "Escape dismisses Vimium hints cleanly");
        proc_res_free(&hk);
    }

    /* 13. Fuzzy Command Palette: No-Match State, Escape Opener Focus Restore, Down/Up Arrow Nav & Filter */
    {
        /* Focus a known opener button ('Pulse'), then open Command Palette via Ctrl+K */
        proc_res_t c = ctl2(sock, "click-label", "Pulse"); proc_res_free(&c);
        c = ctl2(sock, "key", "Ctrl+k");
        CHECK(c.rc == 0, "Ctrl+K opens Command Palette");
        proc_res_free(&c);

        /* Zero-match query state */
        c = ctl2(sock, "type", "zzzznomatch"); proc_res_free(&c);
        proc_res_t tnm = ctl1(sock, "tree");
        CHECK(tnm.out && strstr(tnm.out, "No matching commands") != NULL,
              "Command Palette displays 'No matching commands' for zero-match query");
        proc_res_free(&tnm);

        /* Escape closes Palette and restores focus strictly back to opener ('Pulse') */
        c = ctl2(sock, "key", "Escape"); proc_res_free(&c);
        proc_res_t f_pal = ctl1(sock, "focus");
        char plbl[128] = "";
        CHECK(f_pal.rc == 0 && f_pal.out &&
              extract_json_str(f_pal.out, "label", plbl, sizeof(plbl)) &&
              strcmp(plbl, "Pulse") == 0,
              "Command Palette Escape restores focus strictly back to opener ('Pulse')");
        proc_res_free(&f_pal);

        /* Re-open via Ctrl+K -> Down, Down, Up navigates to item 1 ('Open Frosted Modal') -> Enter executes! */
        c = ctl2(sock, "key", "Ctrl+k"); proc_res_free(&c);
        c = ctl2(sock, "key", "Down");   proc_res_free(&c);
        c = ctl2(sock, "key", "Down");   proc_res_free(&c);
        c = ctl2(sock, "key", "Up");     proc_res_free(&c);
        c = ctl2(sock, "key", "Enter");  proc_res_free(&c);

        proc_res_t tp = ctl1(sock, "tree");
        CHECK(tp.out && strstr(tp.out, "pal=open_modal") != NULL && strstr(tp.out, "modal=open") != NULL,
              "Command Palette Down/Down/Up arrow navigation + Enter executed Open Frosted Modal");
        proc_res_free(&tp);

        c = ctl2(sock, "key", "Escape"); proc_res_free(&c);

        /* Also verify fuzzy filter ('split' -> Reset Split Pane Ratio) */
        c = ctl2(sock, "key", "Ctrl+k"); proc_res_free(&c);
        c = ctl2(sock, "type", "split"); proc_res_free(&c);
        c = ctl2(sock, "key", "Enter");  proc_res_free(&c);
        proc_res_t tp2 = ctl1(sock, "tree");
        CHECK(tp2.out && strstr(tp2.out, "pal=reset_split") != NULL,
              "Command Palette fuzzy filter 'split' + Enter executed Reset Split Pane Ratio");
        proc_res_free(&tp2);
    }

    /* 14. Interactive Element Inspector (Ctrl+Shift+I -> hover/click top-left header & pin -> JSON dump -> close) */
    {
        proc_res_t c = ctl2(sock, "key", "Ctrl+Shift+i");
        CHECK(c.rc == 0, "Ctrl+Shift+I enables Element Inspector");
        proc_res_free(&c);

        /* Regression: top-left badge/header area MUST hit underlying header, NOT Inspector HUD */
        rect_f_t r_badge = {0};
        CHECK(find_label_rect(rt.out, "IGNITE " IGNITE_UI_VERSION_TAG, &r_badge),
              "locate top-left IGNITE " IGNITE_UI_VERSION_TAG " badge");
        char bx[32], by[32];
        snprintf(bx, sizeof(bx), "%.1f", (double)(r_badge.x + r_badge.w * 0.5f));
        snprintf(by, sizeof(by), "%.1f", (double)(r_badge.y + r_badge.h * 0.5f));
        proc_res_t hvb = ctl3(sock, "hover", bx, by); proc_res_free(&hvb);
        proc_res_t ckb = ctl3(sock, "click", bx, by); proc_res_free(&ckb);
        proc_res_t ins_top = ctl1(sock, "inspect");
        CHECK(ins_top.rc == 0 && ins_top.out &&
              strstr(ins_top.out, "\"pinned\":true") != NULL &&
              strstr(ins_top.out, "IGNITE " IGNITE_UI_VERSION_TAG) != NULL,
              "Inspector click in top-left header hits IGNITE " IGNITE_UI_VERSION_TAG " badge (HUD does not intercept)");
        proc_res_free(&ins_top);

        char sx[32], sy[32];
        snprintf(sx, sizeof(sx), "%.1f", (double)(r_pulse.x + r_pulse.w * 0.5f));
        snprintf(sy, sizeof(sy), "%.1f", (double)(r_pulse.y + r_pulse.h * 0.5f));
        proc_res_t hv = ctl3(sock, "hover", sx, sy); proc_res_free(&hv);
        proc_res_t ck = ctl3(sock, "click", sx, sy); proc_res_free(&ck);

        proc_res_t ins = ctl1(sock, "inspect");
        CHECK(ins.rc == 0 && ins.out &&
              strstr(ins.out, "\"enabled\":true") != NULL &&
              strstr(ins.out, "\"pinned\":true") != NULL &&
              strstr(ins.out, "\"Pulse\"") != NULL,
              "Element Inspector hovered & pinned Pulse button cleanly");
        proc_res_free(&ins);

        c = ctl2(sock, "key", "Ctrl+Shift+i"); proc_res_free(&c);
    }

    /* 14b. Visual pixel regressions: Full-width Sparkline + Multi-line Multi-span C11 Code Block */
    {
        proc_res_t sc = ctl5(sock, "scroll", "20", "600", "0", "900"); proc_res_free(&sc);
        const char *p_low = "/tmp/iui_m3_low_check.png";
        unlink(p_low);
        proc_res_t ts = ctl1(sock, "tree");
        rect_f_t r_spk = {0}, r_cb = {0};
        bool has_spk = find_label_rect(ts.out, "Frame Throughput Sparkline", &r_spk);
        bool has_cb  = find_label_rect(ts.out, "Sample C11 Block", &r_cb);
        proc_res_free(&ts);
        CHECK(has_spk && r_spk.w > 400.0f, "locate full-width Frame Throughput Sparkline");
        CHECK(has_cb && r_cb.h > 80.0f,    "locate multi-line Sample C11 Block");

        proc_res_t ss = ctl2(sock, "screenshot", p_low);
        CHECK(ss.rc == 0, "screenshot scrolled lower grid for sparkline & code-block pixel check");
        proc_res_free(&ss);

        FILE *fp = fopen(p_low, "rb");
        if (fp) {
            png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
            png_infop info = png ? png_create_info_struct(png) : NULL;
            if (png && info && !setjmp(png_jmpbuf(png))) {
                png_init_io(png, fp);
                png_read_info(png, info);
                uint32_t iw = png_get_image_width(png, info);
                uint32_t ih = png_get_image_height(png, info);
                uint8_t *rgba = (uint8_t *)malloc((size_t)iw * ih * 4u);
                png_bytep *rows = (png_bytep *)malloc((size_t)ih * sizeof(png_bytep));
                for (uint32_t y = 0; y < ih; y++) rows[y] = rgba + (size_t)y * iw * 4u;
                png_read_image(png, rows);
                free(rows);

                /* Check Sparkline right quarter (75%..96% of width) has blue accent vector pixels */
                if (has_spk) {
                    uint32_t rx0 = (uint32_t)(r_spk.x + r_spk.w * 0.75f);
                    uint32_t rx1 = (uint32_t)(r_spk.x + r_spk.w * 0.96f);
                    uint32_t ry0 = (uint32_t)(r_spk.y + 4.0f);
                    uint32_t ry1 = (uint32_t)(r_spk.y + r_spk.h - 4.0f);
                    if (rx1 > iw) rx1 = iw;
                    if (ry1 > ih) ry1 = ih;
                    uint32_t accent_px = 0u;
                    for (uint32_t y = ry0; y < ry1; y++) {
                        for (uint32_t x = rx0; x < rx1; x++) {
                            size_t o = ((size_t)y * iw + x) * 4u;
                            int dr = (int)rgba[o + 0] - (int)rgba[o + 2];
                            if (dr > 25 || dr < -25) accent_px++;
                        }
                    }
                    CHECK(accent_px > 60u,
                          "Sparkline vector chart fills right quarter (>75%..96% width) via normalized viewBox");
                }
                /* Check Multi-line C11 Code Block has text pixels in BOTH line 1 AND line 2 bands */
                if (has_cb) {
                    uint32_t cx0 = (uint32_t)(r_cb.x + 10.0f);
                    uint32_t cx1 = (uint32_t)(r_cb.x + 220.0f);
                    /* Code block header is ~48px; line 1 is ~52..76, line 2 is ~80..108 */
                    uint32_t l1_px = 0u, l2_px = 0u;
                    uint32_t y_l1_0 = (uint32_t)(r_cb.y + 52.0f), y_l1_1 = (uint32_t)(r_cb.y + 78.0f);
                    uint32_t y_l2_0 = (uint32_t)(r_cb.y + 82.0f), y_l2_1 = (uint32_t)(r_cb.y + r_cb.h - 6.0f);
                    if (cx1 > iw) cx1 = iw;
                    if (y_l1_1 > ih) y_l1_1 = ih;
                    if (y_l2_1 > ih) y_l2_1 = ih;
                    for (uint32_t y = y_l1_0; y < y_l1_1; y++) {
                        for (uint32_t x = cx0; x < cx1; x++) {
                            size_t o = ((size_t)y * iw + x) * 4u;
                            if (rgba[o] > 70 || rgba[o + 1] > 70 || rgba[o + 2] > 90) l1_px++;
                        }
                    }
                    for (uint32_t y = y_l2_0; y < y_l2_1; y++) {
                        for (uint32_t x = cx0; x < cx1; x++) {
                            size_t o = ((size_t)y * iw + x) * 4u;
                            if (rgba[o] > 70 || rgba[o + 1] > 70 || rgba[o + 2] > 90) l2_px++;
                        }
                    }
                    CHECK(l1_px > 40u && l2_px > 30u,
                          "Multi-span C11 Code Block renders cleanly across both line 1 and line 2 (no newline tofu)");
                }
                free(rgba);
            }
            if (png) png_destroy_read_struct(&png, &info, NULL);
            fclose(fp);
        }
        unlink(p_low);
        sc = ctl5(sock, "scroll", "20", "600", "0", "-900"); proc_res_free(&sc);
    }

    /* 15. Steady-Cursor Anti-Flicker Watchdog (3 consecutive frame-hash identical) */
    {
        /* Expire any earlier 1800ms toast timers deterministically so heavy parallel load
           never catches a toast auto-dismiss mid-hash. */
        proc_res_t tk = ctl3(sock, "tick", "2000", "100");
        proc_res_free(&tk);
        char h1[64] = {0}, h2[64] = {0}, h3[64] = {0};
        proc_res_t f1 = ctl1(sock, "frame-hash");
        proc_res_t f2 = ctl1(sock, "frame-hash");
        proc_res_t f3 = ctl1(sock, "frame-hash");
        bool ok1 = extract_json_str(f1.out, "hash", h1, sizeof(h1));
        bool ok2 = extract_json_str(f2.out, "hash", h2, sizeof(h2));
        bool ok3 = extract_json_str(f3.out, "hash", h3, sizeof(h3));
        CHECK(ok1 && ok2 && ok3 && strcmp(h1, h2) == 0 && strcmp(h2, h3) == 0,
              "steady-cursor consecutive frame-hash is 100% deterministic (zero flicker)");
        proc_res_free(&f1); proc_res_free(&f2); proc_res_free(&f3);
    }

    proc_res_free(&rt);

    /* Clean shutdown & check 0 [ERR]/[WRN] stderr lines */
    proc_res_t rq = ctl1(sock, "quit");
    CHECK(rq.rc == 0, "quit headless showcase cleanly");
    proc_res_free(&rq);

    int st = 0;
    (void)waitpid(pid, &st, 0);
    CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0, "headless showcase exited with status 0");

    char err_buf[4096];
    ssize_t en = read(err_pipe[0], err_buf, sizeof(err_buf) - 1u);
    close(err_pipe[0]);
    if (en < 0) en = 0;
    err_buf[en] = '\0';
    CHECK(strstr(err_buf, "[ERR]") == NULL && strstr(err_buf, "[WRN]") == NULL,
          "zero [ERR]/[WRN] log lines on stderr");
    if (strstr(err_buf, "[ERR]") || strstr(err_buf, "[WRN]")) {
        fprintf(stderr, "stderr output:\n%s\n", err_buf);
    }
    unlink(sock);
}

/* ── Workbench Hot-Reload Module Audit, Verify Matrix & Static Lint Gate ── */
static void test_devtools_and_verify_matrices(void) {
    /* 1. Workbench .so hot-reload headless audit */
    {
        char *argv[] = {
            "./bin/igni", "workbench", "--module", "./build/demo_mod.so",
            "--size", "900x640", "--headless", "--audit-json", NULL
        };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true") != NULL,
              "igni workbench loads build/demo_mod.so and passes headless WCAG audit");
        if (r.rc != 0) fprintf(stderr, "workbench out: %s\n", r.out ? r.out : "");
        proc_res_free(&r);
    }

    /* 2. igni schema JSON catalog */
    {
        char *argv[] = { "./bin/igni", "schema", NULL };
        proc_res_t r = run_exec_capture(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"version\": \"" IGNITE_UI_VERSION_STRING "\"") != NULL &&
              strstr(r.out, "IUI_CODE_EDITOR") != NULL,
              "igni schema emits valid " IGNITE_UI_VERSION_TAG " component catalog");
        proc_res_free(&r);
    }

    /* 3. igni verify 30-case matrix on ignite-m3-showcase */
    {
        char *argv[] = {
            "./bin/igni", "verify",
            "--bin", "./bin/ignite-m3-showcase",
            "--view", "default:",
            "--viewports", "310x620,450x540,760x620,1040x700,1280x760",
            "--fonts", "12,16,20",
            "--themes", "dark,light",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        printf("%s", r.out ? r.out : "");
        CHECK(r.rc == 0 && r.out && strstr(r.out, "30/30 matrix cases passed") != NULL,
              "igni verify 30/30 matrix PASS on ignite-m3-showcase (0 WCAG violations)");
        proc_res_free(&r);
    }

    /* 4. igni verify 30-case matrix on ignite-ui-hello */
    {
        char *argv[] = {
            "./bin/igni", "verify",
            "--bin", "./bin/ignite-ui-hello",
            "--view", "default:",
            "--viewports", "310x620,450x540,760x620,1040x700,1280x760",
            "--fonts", "12,16,20",
            "--themes", "dark,light",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        printf("%s", r.out ? r.out : "");
        CHECK(r.rc == 0 && r.out && strstr(r.out, "30/30 matrix cases passed") != NULL,
              "igni verify 30/30 matrix PASS on ignite-ui-hello (0 WCAG violations)");
        proc_res_free(&r);
    }

    /* 5. igni lint static core-isolation + design-system lint (0 findings) */
    {
        char *argv[] = {
            "./bin/igni", "lint",
            "include/igniteui/igniteui.h",
            "include/igniteui/core/iui_types.h",
            "include/igniteui/core/iui_theme.h",
            "include/igniteui/core/iui_scene.h",
            "include/igniteui/core/iui_signal.h",
            "include/igniteui/core/iui_layout.h",
            "include/igniteui/core/iui_event.h",
            "include/igniteui/core/iui_anim.h",
            "include/igniteui/core/iui_async.h",
            "include/igniteui/core/iui_a11y.h",
            "include/igniteui/core/iui_vector.h",
            "include/igniteui/core/iui_render_plan.h",
            "include/igniteui/core/iui_backend.h",
            "include/igniteui/core/iui_builder.h",
            "include/igniteui/core/iui_doc.h",
            "include/igniteui/core/iui_components.h",
            "include/igniteui/core/iui_workbench.h",
            "src/core/iui_types.c",
            "src/core/iui_theme.c",
            "src/core/iui_scene.c",
            "src/core/iui_signal.c",
            "src/core/iui_layout.c",
            "src/core/iui_event.c",
            "src/core/iui_anim.c",
            "src/core/iui_async.c",
            "src/core/iui_a11y.c",
            "src/core/iui_vector.c",
            "src/core/iui_render_plan.c",
            "src/core/iui_builder.c",
            "src/core/iui_doc.c",
            "src/core/iui_components.c",
            "examples/hello_app/main.c",
            "examples/workbench_demo/demo_mod.c",
            "examples/m3_showcase.c",
            "examples/m3_showcase_scene.h",
            NULL
        };
        proc_res_t r = run_exec_capture(argv);
        printf("%s", r.out ? r.out : "");
        CHECK(r.rc == 0, "ignite-ui-lint PASS (0 findings across core + M3 examples)");
        proc_res_free(&r);
    }
}

/* ── Live Workbench Multi-Line IUI_TEXTAREA Composer & Clean Route JSON Journey ── */
static void test_workbench_textarea_composer_and_route_journey(void) {
    char sock[128], cfile[128];
    snprintf(sock, sizeof(sock), "/tmp/iui_wb_ta_%ld.sock", (long)getpid());
    snprintf(cfile, sizeof(cfile), "/tmp/iui_wb_ta_%ld_comments.json", (long)getpid());
    unlink(sock);
    unlink(cfile);

    int err_pipe[2];
    if (pipe(err_pipe) != 0) { CHECK(false, "wb_ta: pipe"); return; }

    pid_t pid = fork();
    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGTERM);
        dup2(err_pipe[1], STDERR_FILENO);
        close(err_pipe[0]); close(err_pipe[1]);
        char *argv[] = {
            "./bin/igni", "workbench",
            "--module", "./build/demo_mod.so",
            "--comments-file", cfile,
            "--size", "1040x700",
            "--headless",
            "--ctl-sock", sock,
            NULL
        };
        execv(argv[0], argv);
        _exit(127);
    }
    close(err_pipe[1]);

    bool ready = false;
    for (int i = 0; i < 120; i++) {
        struct stat st_s;
        if (stat(sock, &st_s) == 0) {
            proc_res_t pr = ctl1(sock, "ping");
            if (pr.rc == 0 && pr.out && strstr(pr.out, "\"ok\":true")) {
                ready = true;
                proc_res_free(&pr);
                break;
            }
            proc_res_free(&pr);
        }
        sleep_ms(25);
    }
    CHECK(ready, "wb_ta: headless workbench ctl socket ready");
    if (!ready) {
        kill(pid, SIGTERM);
        (void)waitpid(pid, NULL, 0);
        close(err_pipe[0]);
        unlink(sock);
        unlink(cfile);
        return;
    }

    /* 1. Verify comments --open returns clean ASCII route "#/" (regression for route corruption bug!) */
    {
        proc_res_t rc = ctl2(sock, "comments", "--open");
        CHECK(rc.rc == 0 && rc.out && strstr(rc.out, "\"ok\":true") != NULL &&
              strstr(rc.out, "\"route\":\"#/\"") != NULL &&
              strstr(rc.out, "\\u00") == NULL,
              "wb_ta: comments --open emits clean ASCII route \"#/\" with zero binary corruption");
        proc_res_free(&rc);
    }

    /* 2. Toggle Comment mode (Ctrl+Shift+C), click inside stage to open multi-line IUI_TEXTAREA composer */
    {
        proc_res_t r1 = ctl2(sock, "key", "Ctrl+Shift+c");
        CHECK(r1.rc == 0, "wb_ta: Ctrl+Shift+C enables comment mode");
        proc_res_free(&r1);

        proc_res_t r2 = ctl3(sock, "click", "340", "260");
        CHECK(r2.rc == 0, "wb_ta: clicking stage opens multi-line IUI_TEXTAREA composer");
        proc_res_free(&r2);

        /* Verify composer textarea is focused and exposes Review comment note */
        proc_res_t rf = ctl1(sock, "focus");
        CHECK(rf.rc == 0 && rf.out && strstr(rf.out, "Review comment note") != NULL,
              "wb_ta: composer auto-focuses multi-line IUI_TEXTAREA");
        proc_res_free(&rf);

        /* Type multi-line soft-wrapped note using Shift+Enter newlines (must NOT submit early!) */
        proc_res_t t1  = ctl2(sock, "type", "First line of detailed multi-line review feedback that wraps cleanly across rows.");
        proc_res_t nl1 = ctl2(sock, "key", "Shift+Enter");
        proc_res_t t2  = ctl2(sock, "type", "Second line verifies Shift+Enter newline insertion and vertical scrolling.");
        proc_res_t nl2 = ctl2(sock, "key", "Shift+Enter");
        proc_res_t t3  = ctl2(sock, "type", "Third line with Up/Down navigation and selection support.");
        CHECK(t1.rc == 0 && nl1.rc == 0 && t2.rc == 0 && nl2.rc == 0 && t3.rc == 0,
              "wb_ta: typed 3 wrapped lines with Shift+Enter newlines inside IUI_TEXTAREA");
        proc_res_free(&t1); proc_res_free(&nl1); proc_res_free(&t2); proc_res_free(&nl2); proc_res_free(&t3);

        /* Capture Dark & Light PNGs of the live multi-line IUI_TEXTAREA composer for visual inspection */
        (void)mkdir("/tmp/prose_textarea_verify", 0755);
        proc_res_t sd = ctl2(sock, "screenshot", "/tmp/prose_textarea_verify/workbench_textarea_dark.png");
        proc_res_t tl = ctl2(sock, "theme", "light");
        proc_res_t sl = ctl2(sock, "screenshot", "/tmp/prose_textarea_verify/workbench_textarea_light.png");
        proc_res_t td = ctl2(sock, "theme", "dark");
        CHECK(sd.rc == 0 && tl.rc == 0 && sl.rc == 0 && td.rc == 0,
              "wb_ta: captured live Dark & Light workbench_textarea PNGs");
        proc_res_free(&sd); proc_res_free(&tl); proc_res_free(&sl); proc_res_free(&td);

        /* Select all -> verify audit clean with active composer + multi-line selection */
        proc_res_t ra = ctl2(sock, "key", "Ctrl+a");
        proc_res_t rd = ctl1(sock, "audit");
        CHECK(ra.rc == 0 && rd.rc == 0 && rd.out && strstr(rd.out, "\"ok\":true") != NULL,
              "wb_ta: multi-line IUI_TEXTAREA composer with active selection passes WCAG/layout audit");
        proc_res_free(&ra); proc_res_free(&rd);

        /* Clear selection with End and submit with plain Enter */
        proc_res_t re1 = ctl2(sock, "key", "End");
        proc_res_t re2 = ctl2(sock, "key", "Enter");
        CHECK(re1.rc == 0 && re2.rc == 0, "wb_ta: plain Enter posts multi-line review comment");
        proc_res_free(&re1); proc_res_free(&re2);

        /* Verify posted comment contains both explicit \n newlines and clean route "#/" */
        proc_res_t rc = ctl2(sock, "comments", "--open");
        CHECK(rc.rc == 0 && rc.out &&
              strstr(rc.out, "\"open_count\":1") != NULL &&
              strstr(rc.out, "\"route\":\"#/\"") != NULL &&
              strstr(rc.out, "First line of detailed") != NULL &&
              strstr(rc.out, "\\nSecond line verifies") != NULL &&
              strstr(rc.out, "\\nThird line with") != NULL,
              "wb_ta: posted comment preserves multi-line newlines and clean route \"#/\"");
        proc_res_free(&rc);
    }

    proc_res_t rq = ctl1(sock, "quit");
    CHECK(rq.rc == 0, "wb_ta: quit workbench cleanly");
    proc_res_free(&rq);

    int st = 0;
    (void)waitpid(pid, &st, 0);
    CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0, "wb_ta: headless workbench exited 0");
    close(err_pipe[0]);
    unlink(sock);
    unlink(cfile);
}

int main(void) {
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);

    test_rotated_quad_aa_smoothness();
    test_live_m3_journeys();
    test_workbench_textarea_composer_and_route_journey();
    test_devtools_and_verify_matrices();

    clock_gettime(CLOCK_MONOTONIC, &t1);
    double ms = (double)(t1.tv_sec - t0.tv_sec) * 1000.0 +
                (double)(t1.tv_nsec - t0.tv_nsec) * 1e-6;
    printf("test_m3_journeys: %d/%d assertions passed (%.0f ms)\n",
           g_pass, g_pass + g_fail, ms);
    return g_fail == 0 ? 0 : 1;
}
