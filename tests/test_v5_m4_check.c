/*
 * tests/test_v5_m4_check.c — Pure-C11 Verification Suite for v0.5.0-M4 Items 25 & 27
 *
 * Proves via direct POSIX fork/execv (zero Python, zero /bin/sh):
 *   1. Deliberate bad app remounting a button inside a tick-driven IG_REACTIVE_SLOT
 *      FAILS `igni check` with TICK_REMOUNT, CLICK_CANCELLED, and TICK_LAYOUT_THRASH
 *      (and passes when --no-dynamic-gate is explicitly passed).
 *   2. Deliberate bad app drawing white text over a bright white IG_SHADER_CANVAS
 *      FAILS with SHADER_BACKDROP_CONTRAST (despite passing static token audit).
 *   3. Deliberate bad app mounting a bordered IG_CANVAS_2D whose on_paint draws nothing
 *      FAILS with BLANK_VECTOR_CANVAS (while a populated IG_CANVAS_2D passes cleanly).
 *   4. `igni check --ref` passes (ok: true, mae: 0.0000) against matching reference PNGs
 *      (both single-file and directory mode), and fails with REF_DIFF_EXCEEDED + valid
 *      3-column [Reference | Current | Diff Heatmap] PNG containing vivid diff pixels
 *      when target pixels drift.
 *   5. Real apps (hello_app, notes, sysmon, flagship_site routes) + static bin/musl/igni
 *      pass with 0 false positives.
 */
#define _POSIX_C_SOURCE 200809L

#include "../tools/ig_minipng.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); } \
} while (0)

/* ==================== Strict RFC 8259 JSON Validator ==================== */

static void j_ws(const char **p) {
    while (**p == ' ' || **p == '\t' || **p == '\n' || **p == '\r') (*p)++;
}

static bool j_val(const char **p);

static bool j_str(const char **p) {
    if (**p != '"') return false;
    (*p)++;
    while (**p && **p != '"') {
        unsigned char c = (unsigned char)**p;
        if (c < 0x20u) return false;
        if (c == '\\') {
            (*p)++;
            char e = **p;
            if (!e) return false;
            if (e == 'u') {
                for (int i = 0; i < 4; i++) {
                    (*p)++;
                    if (!isxdigit((unsigned char)**p)) return false;
                }
            } else if (!strchr("\"\\/bfnrt", e)) {
                return false;
            }
        }
        (*p)++;
    }
    if (**p != '"') return false;
    (*p)++;
    return true;
}

static bool j_num(const char **p) {
    if (**p == '-') (*p)++;
    if (**p == '0') (*p)++;
    else if (isdigit((unsigned char)**p)) { while (isdigit((unsigned char)**p)) (*p)++; }
    else return false;
    if (**p == '.') {
        (*p)++;
        if (!isdigit((unsigned char)**p)) return false;
        while (isdigit((unsigned char)**p)) (*p)++;
    }
    if (**p == 'e' || **p == 'E') {
        (*p)++;
        if (**p == '+' || **p == '-') (*p)++;
        if (!isdigit((unsigned char)**p)) return false;
        while (isdigit((unsigned char)**p)) (*p)++;
    }
    return true;
}

static bool j_val(const char **p) {
    j_ws(p);
    if (**p == '"') return j_str(p);
    if (**p == '{') {
        (*p)++; j_ws(p);
        if (**p == '}') { (*p)++; return true; }
        for (;;) {
            j_ws(p);
            if (!j_str(p)) return false;
            j_ws(p);
            if (**p != ':') return false;
            (*p)++;
            if (!j_val(p)) return false;
            j_ws(p);
            if (**p == '}') { (*p)++; return true; }
            if (**p != ',') return false;
            (*p)++;
        }
    }
    if (**p == '[') {
        (*p)++; j_ws(p);
        if (**p == ']') { (*p)++; return true; }
        for (;;) {
            if (!j_val(p)) return false;
            j_ws(p);
            if (**p == ']') { (*p)++; return true; }
            if (**p != ',') return false;
            (*p)++;
        }
    }
    if (strncmp(*p, "true", 4) == 0)  { *p += 4; return true; }
    if (strncmp(*p, "false", 5) == 0) { *p += 5; return true; }
    if (strncmp(*p, "null", 4) == 0)  { *p += 4; return true; }
    if (**p == '-' || isdigit((unsigned char)**p)) return j_num(p);
    return false;
}

static bool is_valid_json(const char *s) {
    if (!s || !s[0]) return false;
    const char *p = s;
    if (!j_val(&p)) return false;
    j_ws(&p);
    return *p == '\0';
}

/* ==================== Direct POSIX Process & File Helpers ==================== */

static bool write_text_file(const char *path, const char *content) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return false;
    size_t len = strlen(content);
    bool ok = (fwrite(content, 1u, len, fp) == len);
    if (fclose(fp) != 0) ok = false;
    return ok;
}

static int run_capture(char *const argv[], char **out_buf) {
    if (out_buf) *out_buf = NULL;
    int pfd[2] = { -1, -1 };
    if (pipe(pfd) != 0) return -1;
    pid_t pid = fork();
    if (pid < 0) { close(pfd[0]); close(pfd[1]); return -1; }
    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGKILL);
        close(pfd[0]);
        (void)dup2(pfd[1], STDOUT_FILENO);
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) { (void)dup2(devnull, STDERR_FILENO); close(devnull); }
        close(pfd[1]);
        execv(argv[0], argv);
        _exit(127);
    }
    close(pfd[1]);
    size_t cap = 4096u, len = 0u;
    char *buf = (char *)malloc(cap);
    if (buf) buf[0] = '\0';
    for (;;) {
        char tmp[2048];
        ssize_t r = read(pfd[0], tmp, sizeof(tmp));
        if (r > 0) {
            if (buf) {
                while (len + (size_t)r + 1u >= cap) {
                    cap *= 2u;
                    char *nb = (char *)realloc(buf, cap);
                    if (!nb) { free(buf); buf = NULL; break; }
                    buf = nb;
                }
                if (buf) {
                    memcpy(buf + len, tmp, (size_t)r);
                    len += (size_t)r;
                    buf[len] = '\0';
                }
            }
        } else if (r == 0) {
            break;
        } else if (errno != EINTR) {
            break;
        }
    }
    close(pfd[0]);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0) {
        if (errno != EINTR) return -1;
    }
    if (out_buf) *out_buf = buf;
    else free(buf);
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128;
}

static bool build_temp_app(const char *dir, const char *bin_out) {
    char *bav[] = { "./bin/igni", "build", (char *)dir, "--sdk", ".", "--out", (char *)bin_out, "--force", "--json", NULL };
    char *bout = NULL;
    int rc = run_capture(bav, &bout);
    bool ok = (rc == 0 && bout && strstr(bout, "\"ok\":true") != NULL);
    if (!ok && bout) fprintf(stderr, "build_temp_app(%s) failed: %s\n", dir, bout);
    free(bout);
    return ok;
}

/* ==================== Test 1: Tick-Driven IG_REACTIVE_SLOT Remount & Cancelled Click ==================== */

static void test_bad_tick_remount_and_click_cancel(void) {
    printf("  [1/5] Dynamic gate catches TICK_REMOUNT + CLICK_CANCELLED + TICK_LAYOUT_THRASH\n");
    const char *dir = "/tmp/test_m4_bad_tick";
    (void)mkdir(dir, 0755);
    char src[256], bin[256];
    snprintf(src, sizeof(src), "%s/main.c", dir);
    snprintf(bin, sizeof(bin), "%s/bad_tick_app", dir);

    const char *code =
        "#include <igni/igni.h>\n"
        "typedef struct { ig_sig_i32_t ver; ig_sig_i32_t clicks; } bad_st_t;\n"
        "static void on_btn(ig_ev_t *ev, void *ud) {\n"
        "    bad_st_t *s = (bad_st_t *)ud;\n"
        "    ig_set(ev->ctx, s->clicks, ig_get(ev->ctx, s->clicks) + 1);\n"
        "}\n"
        "static void mount_bad_bar(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
        "    bad_st_t *s = (bad_st_t *)ud;\n"
        "    IG_MOUNT(ctx, parent) {\n"
        "        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.75f), .align_y = IG_CENTER }) {\n"
        "            IG_BUTTON(&(ig_btn_t){ .label = \"Commit Action\", .variant = IG_BTN_SOLID, .on_click = on_btn, .ud = s });\n"
        "        }\n"
        "    }\n"
        "}\n"
        "static bool on_tick_bad(ig_ctx_t *ctx, float dt, void *ud) {\n"
        "    (void)dt;\n"
        "    bad_st_t *s = (bad_st_t *)ud;\n"
        "    ig_set(ctx, s->ver, ig_get(ctx, s->ver) + 1);\n"
        "    return false;\n"
        "}\n"
        "static bad_st_t *g_st = NULL;\n"
        "static void mount_app(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
        "    (void)ud;\n"
        "    bad_st_t *s = (bad_st_t *)ig_scope_calloc(ctx, 1u, sizeof(bad_st_t));\n"
        "    s->ver    = ig_tsig_i32(ctx, 1);\n"
        "    s->clicks = ig_tsig_i32(ctx, 0);\n"
        "    g_st = s;\n"
        "    IG_MOUNT(ctx, ig_win_root(ctx, win)) {\n"
        "        IG_BOX(&(ig_box_t){\n"
        "            .layout = { .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_rem(1.5f), .gap = ig_rem(1.0f) },\n"
        "            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },\n"
        "            .role   = IG_A11Y_ROLE_REGION, .a11y_label = \"LiveToolbarApp\",\n"
        "        }) {\n"
        "            IG_TEXT(\"Live Streaming Toolbar\", &(ig_text_t){ .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });\n"
        "            IG_REACTIVE_SLOT(s->ver.sig, mount_bad_bar, s);\n"
        "        }\n"
        "    }\n"
        "}\n"
        "static bool tick_trampoline(ig_ctx_t *ctx, float dt, void *ud) {\n"
        "    (void)ud;\n"
        "    return g_st ? on_tick_bad(ctx, dt, g_st) : false;\n"
        "}\n"
        "int main(int argc, char **argv) {\n"
        "    ig_app_desc_t desc = {\n"
        "        .title = \"BadTick\", .app_id = \"bad-tick\",\n"
        "        .default_w = 800.0f, .default_h = 500.0f,\n"
        "        .on_mount = mount_app, .on_tick = tick_trampoline,\n"
        "    };\n"
        "    return ig_app_run(&desc, argc, argv);\n"
        "}\n";

    CHECK(write_text_file(src, code), "wrote bad tick remount test app");
    CHECK(build_temp_app(dir, bin), "built bad tick remount test app");

    char *av[] = { "./bin/igni", "check", bin, "--json", NULL };
    char *out = NULL;
    int rc = run_capture(av, &out);
    CHECK(rc == 1, "igni check FAILS on tick-driven IG_REACTIVE_SLOT remount");
    CHECK(out && is_valid_json(out), "bad tick check emits strict RFC 8259 JSON");
    CHECK(out && strstr(out, "\"ok\":false") != NULL, "bad tick check ok==false");
    CHECK(out && strstr(out, "CLICK_CANCELLED") != NULL, "detected CLICK_CANCELLED mid-press");
    CHECK(out && strstr(out, "TICK_REMOUNT") != NULL, "detected TICK_REMOUNT handle churn");
    CHECK(out && strstr(out, "TICK_LAYOUT_THRASH") != NULL, "detected TICK_LAYOUT_THRASH on every tick");
    CHECK(out && strstr(out, "Commit Action") != NULL, "reported remounted button semantic label/path");
    free(out);

    /* Confirm --no-dynamic-gate skips the dynamic gate cleanly */
    char *av_skip[] = { "./bin/igni", "check", bin, "--no-dynamic-gate", "--json", NULL };
    char *out_skip = NULL;
    int rc_skip = run_capture(av_skip, &out_skip);
    CHECK(rc_skip == 0 && out_skip && strstr(out_skip, "\"ok\":true") != NULL,
          "--no-dynamic-gate bypasses dynamic gate when static audit is clean");
    free(out_skip);

    (void)unlink(bin);
    (void)unlink(src);
    (void)rmdir(dir);
}

/* ==================== Test 1b: 1 Hz (1000ms) ig_timer_every Remount Detection ==================== */

static void test_bad_1hz_timer_remount(void) {
    printf("  [1b] Dynamic gate catches 1 Hz (1000ms) ig_timer_every remounts\n");
    const char *dir = "/tmp/test_m4_bad_1hz";
    (void)mkdir(dir, 0755);
    char src[256], bin[256];
    snprintf(src, sizeof(src), "%s/main.c", dir);
    snprintf(bin, sizeof(bin), "%s/bad_1hz_app", dir);

    const char *code =
        "#include <igni/igni.h>\n"
        "typedef struct { ig_sig_i32_t ver; } hz_st_t;\n"
        "static void on_btn_noop(ig_ev_t *ev, void *ud) { (void)ev; (void)ud; }\n"
        "static void mount_clock_bar(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
        "    (void)ud;\n"
        "    IG_MOUNT(ctx, parent) {\n"
        "        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.75f), .align_y = IG_CENTER }) {\n"
        "            IG_BUTTON(&(ig_btn_t){ .label = \"Sync Clock\", .variant = IG_BTN_SOLID, .on_click = on_btn_noop });\n"
        "        }\n"
        "    }\n"
        "}\n"
        "static void on_1hz(ig_ctx_t *ctx, void *ud) {\n"
        "    hz_st_t *s = (hz_st_t *)ud;\n"
        "    ig_set(ctx, s->ver, ig_get(ctx, s->ver) + 1);\n"
        "}\n"
        "static void mount_app(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
        "    (void)ud;\n"
        "    hz_st_t *s = (hz_st_t *)ig_scope_calloc(ctx, 1u, sizeof(hz_st_t));\n"
        "    s->ver = ig_tsig_i32(ctx, 1);\n"
        "    (void)ig_timer_every(ctx, 1000u, on_1hz, s);\n"
        "    IG_MOUNT(ctx, ig_win_root(ctx, win)) {\n"
        "        IG_BOX(&(ig_box_t){\n"
        "            .layout = { .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_rem(1.5f), .gap = ig_rem(1.0f) },\n"
        "            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },\n"
        "            .role   = IG_A11Y_ROLE_REGION, .a11y_label = \"ClockApp\",\n"
        "        }) {\n"
        "            IG_TEXT(\"1 Hz Clock Toolbar\", &(ig_text_t){ .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });\n"
        "            IG_REACTIVE_SLOT(s->ver.sig, mount_clock_bar, s);\n"
        "        }\n"
        "    }\n"
        "}\n"
        "int main(int argc, char **argv) {\n"
        "    ig_app_desc_t desc = {\n"
        "        .title = \"Bad1Hz\", .app_id = \"bad-1hz\",\n"
        "        .default_w = 800.0f, .default_h = 500.0f, .on_mount = mount_app,\n"
        "    };\n"
        "    return ig_app_run(&desc, argc, argv);\n"
        "}\n";

    CHECK(write_text_file(src, code), "wrote 1Hz timer remount test app");
    CHECK(build_temp_app(dir, bin), "built 1Hz timer remount test app");

    char *av[] = { "./bin/igni", "check", bin, "--json", NULL };
    char *out = NULL;
    int rc = run_capture(av, &out);
    CHECK(rc == 1, "igni check FAILS on 1000ms ig_timer_every remount");
    CHECK(out && is_valid_json(out), "1Hz remount check emits strict RFC 8259 JSON");
    CHECK(out && strstr(out, "CLICK_CANCELLED") != NULL, "1Hz timer triggers CLICK_CANCELLED");
    CHECK(out && strstr(out, "TICK_REMOUNT") != NULL, "1Hz timer triggers TICK_REMOUNT");
    CHECK(out && strstr(out, "Sync Clock") != NULL, "1Hz remount reports Sync Clock button");
    free(out);

    (void)unlink(bin);
    (void)unlink(src);
    (void)rmdir(dir);
}

/* ==================== Test 2: White Text Over Bright White IG_SHADER_CANVAS ==================== */

static void test_bad_shader_backdrop_contrast(void) {
    printf("  [2/5] Rendered-pixel audit catches white text over bright white IG_SHADER_CANVAS\n");
    const char *dir = "/tmp/test_m4_bad_shader";
    char sdir[256], frag[256], src[256], bin[256];
    snprintf(sdir, sizeof(sdir), "%s/shaders", dir);
    snprintf(frag, sizeof(frag), "%.220s/white_bg.frag", sdir);
    snprintf(src, sizeof(src), "%s/main.c", dir);
    snprintf(bin, sizeof(bin), "%s/bad_shader_app", dir);
    (void)mkdir(dir, 0755);
    (void)mkdir(sdir, 0755);

    const char *shader_src =
        "#version 450\n"
        "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
        "    vec4 u_rect_px;\n"
        "    vec4 u_clip_rect;\n"
        "    vec4 u_clip_radii;\n"
        "    vec4 u_radii;\n"
        "    vec4 u_time_dpi;\n"
        "    vec4 u_flags;\n"
        "    vec4 u_theme_bg;\n"
        "    vec4 u_theme_accent;\n"
        "    vec4 u_params[24];\n"
        "};\n"
        "layout(location = 0) in vec2 v_uv;\n"
        "layout(location = 1) in vec2 v_local_px;\n"
        "layout(location = 2) in vec2 v_screen_px;\n"
        "layout(location = 0) out vec4 out_color;\n"
        "void main() {\n"
        "    out_color = vec4(1.0, 1.0, 1.0, 1.0);\n"
        "}\n";

    const char *app_src =
        "#include <igni/igni.h>\n"
        "#include \"shaders/white_bg.h\"\n"
        "static void mount_app(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
        "    (void)ud;\n"
        "    ig_shader_desc_t sd = ig_shader_desc_white_bg(\"test.white_bg\");\n"
        "    ig_shader_t sh = ig_shader_register(ctx, &sd);\n"
        "    IG_MOUNT(ctx, ig_win_root(ctx, win)) {\n"
        "        IG_BOX(&(ig_box_t){\n"
        "            .layout = { .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_rem(1.5f), .gap = ig_rem(1.0f) },\n"
        "            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },\n"
        "            .role   = IG_A11Y_ROLE_REGION, .a11y_label = \"ShaderContrastDemo\",\n"
        "        }) {\n"
        "            IG_TEXT(\"Header outside shader\", &(ig_text_t){ .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });\n"
        "            IG_BOX(&(ig_box_t){\n"
        "                .layout = { .dir = IG_DIR_COL, .w = ig_rem(24.0f), .h = ig_rem(8.0f), .pad = ig_pad_rem(1.25f) },\n"
        "                .style  = { .bg_tok = IG_TOK_NONE },\n"
        "                .role   = IG_A11Y_ROLE_REGION, .a11y_label = \"BlownOutHero\",\n"
        "            }) {\n"
        "                IG_BOX(&(ig_box_t){\n"
        "                    .layout = { .pos = IG_POS_ABSOLUTE, .inset = ig_pad_px(0.0f) },\n"
        "                }) {\n"
        "                    IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){\n"
        "                        .shader = sh, .w = ig_pct(100.0f), .h = ig_pct(100.0f),\n"
        "                        .decorative = true,\n"
        "                    });\n"
        "                }\n"
        "                IG_TEXT(\"Invisible White Headline\", &(ig_text_t){\n"
        "                    .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,\n"
        "                });\n"
        "                IG_TEXT(\"Faint Gray Over White\", &(ig_text_t){\n"
        "                    .role = IG_TYPE_BODY, .fg_color = ig_rgba(0.6f, 0.6f, 0.6f, 1.0f), .wrap = true,\n"
        "                });\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "}\n"
        "int main(int argc, char **argv) {\n"
        "    ig_app_desc_t desc = {\n"
        "        .title = \"BadShader\", .app_id = \"bad-shader\",\n"
        "        .default_w = 800.0f, .default_h = 500.0f, .on_mount = mount_app,\n"
        "    };\n"
        "    return ig_app_run(&desc, argc, argv);\n"
        "}\n";

    CHECK(write_text_file(frag, shader_src), "wrote bright white .frag shader");
    CHECK(write_text_file(src, app_src), "wrote bad shader contrast app");
    CHECK(build_temp_app(dir, bin), "built bad shader contrast app");

    char *av[] = { "./bin/igni", "audit", "--bin", bin, "--size", "800x500", "--json", NULL };
    char *out = NULL;
    int rc = run_capture(av, &out);
    CHECK(rc == 1, "igni audit FAILS on white text over bright white IG_SHADER_CANVAS");
    CHECK(out && is_valid_json(out), "bad shader audit emits strict RFC 8259 JSON");
    CHECK(out && strstr(out, "\"audit_ok\":true") != NULL,
          "static token audit was blind (audit_ok==true) proving rendered-pixel audit caught it");
    CHECK(out && strstr(out, "SHADER_BACKDROP_CONTRAST") != NULL,
          "flagged SHADER_BACKDROP_CONTRAST defect");
    CHECK(out && strstr(out, "Invisible White Headline") != NULL,
          "reported exact invisible headline label/path");
    CHECK(out && strstr(out, "Faint Gray Over White") != NULL,
          "caught #999999 dark-on-light text (2.85:1) over bright #FFFFFF shader");
    free(out);

    (void)unlink(bin);
    (void)unlink(src);
    (void)unlink(frag);
    (void)rmdir(sdir);
    (void)rmdir(dir);
}

/* ==================== Test 3: Blank IG_CANVAS_2D vs Populated IG_CANVAS_2D ==================== */

static void test_bad_blank_canvas_2d(void) {
    printf("  [3/5] Rendered-pixel audit catches BLANK_VECTOR_CANVAS (and passes populated canvas)\n");
    const char *dir = "/tmp/test_m4_blank_canvas";
    (void)mkdir(dir, 0755);
    char src[256], bin[256];
    snprintf(src, sizeof(src), "%s/main.c", dir);
    snprintf(bin, sizeof(bin), "%s/blank_canvas_app", dir);

    const char *bad_src =
        "#include <igni/igni.h>\n"
        "static void on_paint_nothing(ig_ctx_t *ctx, ig_painter_t *p, ig_rect_t r, void *ud) {\n"
        "    (void)ctx; (void)p; (void)r; (void)ud;\n"
        "}\n"
        "static void mount_app(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
        "    (void)ud;\n"
        "    IG_MOUNT(ctx, ig_win_root(ctx, win)) {\n"
        "        IG_BOX(&(ig_box_t){\n"
        "            .layout = { .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_rem(1.5f), .gap = ig_rem(1.0f) },\n"
        "            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },\n"
        "            .role   = IG_A11Y_ROLE_REGION, .a11y_label = \"BlankCanvasApp\",\n"
        "        }) {\n"
        "            IG_TEXT(\"Canvas Demo\", &(ig_text_t){ .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });\n"
        "            IG_CANVAS_2D(&(ig_canvas_2d_t){\n"
        "                .w = ig_pct(100.0f), .h = ig_rem(10.0f),\n"
        "                .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_BORDER_SUBTLE,\n"
        "                .radius_rem = 1.25f, .a11y_label = \"Empty Telemetry Plot\",\n"
        "                .on_paint = on_paint_nothing,\n"
        "            });\n"
        "        }\n"
        "    }\n"
        "}\n"
        "int main(int argc, char **argv) {\n"
        "    ig_app_desc_t desc = {\n"
        "        .title = \"BlankCanvas\", .app_id = \"blank-canvas\",\n"
        "        .default_w = 800.0f, .default_h = 500.0f, .on_mount = mount_app,\n"
        "    };\n"
        "    return ig_app_run(&desc, argc, argv);\n"
        "}\n";

    CHECK(write_text_file(src, bad_src), "wrote blank IG_CANVAS_2D test app");
    CHECK(build_temp_app(dir, bin), "built blank IG_CANVAS_2D test app");

    char *av[] = { "./bin/igni", "check", bin, "--json", NULL };
    char *out = NULL;
    int rc = run_capture(av, &out);
    CHECK(rc == 1, "igni check FAILS on blank IG_CANVAS_2D");
    CHECK(out && is_valid_json(out), "blank canvas check emits strict RFC 8259 JSON");
    CHECK(out && strstr(out, "BLANK_VECTOR_CANVAS") != NULL, "flagged BLANK_VECTOR_CANVAS defect");
    CHECK(out && strstr(out, "Empty Telemetry Plot") != NULL, "reported exact canvas a11y_label/path");
    free(out);

    /* Now replace on_paint with real drawing and prove it passes cleanly */
    const char *good_src =
        "#include <igni/igni.h>\n"
        "static void on_paint_good(ig_ctx_t *ctx, ig_painter_t *p, ig_rect_t r, void *ud) {\n"
        "    (void)ud;\n"
        "    ig_rgba_t acc = ig_tok_color(ig_ctx_tokens(ctx), IG_TOK_ACCENT);\n"
        "    ig_paint_line(p, (ig_vec2_t){ 16.0f, r.h - 16.0f }, (ig_vec2_t){ r.w - 16.0f, 16.0f }, 3.0f, acc);\n"
        "    ig_paint_circle(p, r.w * 0.5f, r.h * 0.5f, 18.0f, acc, 0.0f, acc);\n"
        "}\n"
        "static void mount_app(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
        "    (void)ud;\n"
        "    IG_MOUNT(ctx, ig_win_root(ctx, win)) {\n"
        "        IG_BOX(&(ig_box_t){\n"
        "            .layout = { .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_rem(1.5f), .gap = ig_rem(1.0f) },\n"
        "            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },\n"
        "            .role   = IG_A11Y_ROLE_REGION, .a11y_label = \"GoodCanvasApp\",\n"
        "        }) {\n"
        "            IG_TEXT(\"Canvas Demo\", &(ig_text_t){ .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });\n"
        "            IG_CANVAS_2D(&(ig_canvas_2d_t){\n"
        "                .w = ig_pct(100.0f), .h = ig_rem(10.0f),\n"
        "                .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_BORDER_SUBTLE,\n"
        "                .radius_rem = 0.5f, .a11y_label = \"Populated Telemetry Plot\",\n"
        "                .on_paint = on_paint_good,\n"
        "            });\n"
        "        }\n"
        "    }\n"
        "}\n"
        "int main(int argc, char **argv) {\n"
        "    ig_app_desc_t desc = {\n"
        "        .title = \"GoodCanvas\", .app_id = \"good-canvas\",\n"
        "        .default_w = 800.0f, .default_h = 500.0f, .on_mount = mount_app,\n"
        "    };\n"
        "    return ig_app_run(&desc, argc, argv);\n"
        "}\n";

    CHECK(write_text_file(src, good_src), "wrote populated IG_CANVAS_2D test app");
    CHECK(build_temp_app(dir, bin), "built populated IG_CANVAS_2D test app");

    char *av2[] = { "./bin/igni", "check", bin, "--json", NULL };
    char *out2 = NULL;
    int rc2 = run_capture(av2, &out2);
    CHECK(rc2 == 0 && out2 && strstr(out2, "\"ok\":true") != NULL,
          "populated IG_CANVAS_2D passes igni check cleanly");
    free(out2);

    (void)unlink(bin);
    (void)unlink(src);
    (void)rmdir(dir);
}

/* ==================== Test 4: Side-by-Side Reference Visual Diff (`igni check --ref`) ==================== */

static bool png_has_magenta_heatmap(const uint8_t *rgba, uint32_t w, uint32_t h) {
    size_t n = (size_t)w * (size_t)h;
    int hits = 0;
    for (size_t i = 0u; i < n; i++) {
        const uint8_t *p = rgba + i * 4u;
        if (p[0] >= 240u && p[1] <= 80u && p[2] >= 85u) {
            if (++hits >= 100) return true;
        }
    }
    return false;
}

static void test_ref_diff_pass_and_drift(void) {
    printf("  [4/5] igni check --ref passes at MAE=0.0 and emits 3-col heatmap sheet on pixel drift\n");
    const char *ref_dir  = "/tmp/test_m4_ref_golden";
    const char *pass_dir = "/tmp/test_m4_ref_pass";
    const char *fail_dir = "/tmp/test_m4_ref_fail";
    (void)mkdir(ref_dir, 0755);
    (void)mkdir(pass_dir, 0755);
    (void)mkdir(fail_dir, 0755);

    /* Capture golden reference screenshots of bin/igni-hello */
    char *gav[] = {
        "./bin/igni", "audit", "--bin", "./bin/igni-hello",
        "--size", "1280x760", "--screenshots-dir", (char *)ref_dir, "--json", NULL
    };
    char *gout = NULL;
    int grc = run_capture(gav, &gout);
    CHECK(grc == 0, "captured golden reference PNGs for bin/igni-hello");
    free(gout);

    /* 4a. Matching directory --ref -> PASS with mae == 0.0000 */
    char *pav[] = {
        "./bin/igni", "check", "./bin/igni-hello",
        "--ref", (char *)ref_dir,
        "--screenshots-dir", (char *)pass_dir,
        "--json", NULL
    };
    char *pout = NULL;
    int prc = run_capture(pav, &pout);
    CHECK(prc == 0, "igni check --ref <dir> passes against matching golden PNGs");
    CHECK(pout && is_valid_json(pout), "ref pass emits strict RFC 8259 JSON");
    CHECK(pout && strstr(pout, "\"ok\":true") != NULL, "ref pass overall ok==true");
    CHECK(pout && strstr(pout, "\"ref_diff\":{\"ok\":true") != NULL, "ref_diff.ok==true");
    CHECK(pout && strstr(pout, "\"mae\":0.0000") != NULL, "ref_diff.mae==0.0000 on exact match");
    CHECK(pout && strstr(pout, "/tmp/test_m4_ref_pass/ref_diff_sheet.png") != NULL,
          "emitted ref_diff_sheet.png path");
    {
        const char *pd = pout ? strstr(pout, "default_dark.png") : NULL;
        const char *pl = pout ? strstr(pout, "default_light.png") : NULL;
        CHECK(pd && pl && pd < pl, "--ref directory pairs sorted deterministically (dark before light)");
    }
    free(pout);

    uint32_t pw = 0u, ph = 0u;
    uint8_t *prgba = NULL;
    bool ok_pass_png = ig_minipng_read_rgba("/tmp/test_m4_ref_pass/ref_diff_sheet.png", &pw, &ph, &prgba);
    CHECK(ok_pass_png && pw >= 1280u && ph >= 300u, "pass ref_diff_sheet.png is a valid 3-column PNG");
    free(prgba);

    /* 4b. Mutate a 260x180 block in golden dark PNG to simulate visual regression */
    uint32_t rw = 0u, rh = 0u;
    uint8_t *rrgba = NULL;
    bool ok_load = ig_minipng_read_rgba("/tmp/test_m4_ref_golden/default_dark.png", &rw, &rh, &rrgba);
    CHECK(ok_load && rw == 1280u && rh == 760u, "loaded golden default_dark.png");
    if (ok_load && rrgba) {
        for (uint32_t y = 200u; y < 380u && y < rh; y++) {
            for (uint32_t x = 300u; x < 560u && x < rw; x++) {
                size_t o = ((size_t)y * (size_t)rw + (size_t)x) * 4u;
                rrgba[o + 0] = (uint8_t)(255u - rrgba[o + 0]);
                rrgba[o + 1] = (uint8_t)(255u - rrgba[o + 1]);
                rrgba[o + 2] = (uint8_t)(255u - rrgba[o + 2]);
            }
        }
        CHECK(ig_minipng_write_rgba("/tmp/test_m4_ref_drift.png", rrgba, rw, rh),
              "wrote mutated reference PNG");
        free(rrgba);
    }

    char *fav[] = {
        "./bin/igni", "check", "./bin/igni-hello",
        "--ref", "/tmp/test_m4_ref_drift.png",
        "--max-diff-mae", "0.5",
        "--screenshots-dir", (char *)fail_dir,
        "--json", NULL
    };
    char *fout = NULL;
    int frc = run_capture(fav, &fout);
    CHECK(frc == 1, "igni check --ref FAILS when pixels drift beyond --max-diff-mae");
    CHECK(fout && is_valid_json(fout), "ref fail emits strict RFC 8259 JSON");
    CHECK(fout && strstr(fout, "\"ref_diff\":{\"ok\":false") != NULL, "ref_diff.ok==false on drift");
    CHECK(fout && strstr(fout, "REF_DIFF_EXCEEDED") != NULL, "findings include REF_DIFF_EXCEEDED");
    free(fout);

    uint32_t fw = 0u, fh = 0u;
    uint8_t *frgba = NULL;
    bool ok_fail_png = ig_minipng_read_rgba("/tmp/test_m4_ref_fail/ref_diff_sheet.png", &fw, &fh, &frgba);
    CHECK(ok_fail_png && fw >= 1280u && fh >= 300u, "fail ref_diff_sheet.png is a valid 3-column PNG");
    CHECK(ok_fail_png && png_has_magenta_heatmap(frgba, fw, fh),
          "fail ref_diff_sheet.png renders vivid magenta/red diff heatmap pixels");
    free(frgba);

    /* 4c. Dimension mismatch emits REF_SIZE_MISMATCH with exact dims & tiny heatmap tile */
    const char *mm_dir = "/tmp/test_m4_ref_mismatch";
    (void)mkdir(mm_dir, 0755);
    uint8_t *small_px = (uint8_t *)calloc(320u * 200u * 4u, 1u);
    CHECK(small_px && ig_minipng_write_rgba("/tmp/test_m4_ref_small.png", small_px, 320u, 200u),
          "wrote 320x200 mismatched reference PNG");
    free(small_px);

    char *mav[] = {
        "./bin/igni", "check", "./bin/igni-hello",
        "--ref", "/tmp/test_m4_ref_small.png",
        "--screenshots-dir", (char *)mm_dir, "--json", NULL
    };
    char *mout = NULL;
    int mrc = run_capture(mav, &mout);
    CHECK(mrc == 1 && mout && is_valid_json(mout), "dimension mismatch fails with strict JSON");
    CHECK(mout && strstr(mout, "REF_SIZE_MISMATCH") != NULL, "emits REF_SIZE_MISMATCH rule");
    CHECK(mout && strstr(mout, "Reference 320x200 != Current 1280x760") != NULL,
          "reports exact mismatched dimensions");
    free(mout);
    uint32_t mw = 0u, mh = 0u;
    uint8_t *mrgba = NULL;
    CHECK(ig_minipng_read_rgba("/tmp/test_m4_ref_mismatch/ref_diff_sheet.png", &mw, &mh, &mrgba) &&
          mw >= 1280u && mh >= 300u, "dimension mismatch emits valid 3-col ref_diff_sheet.png");
    free(mrgba);

    /* 4d. Corrupt PNG in --ref dir fails cleanly while still emitting sheet for valid pairs */
    const char *cor_ref = "/tmp/test_m4_ref_corrupt";
    (void)mkdir(cor_ref, 0755);
    uint32_t gdw = 0u, gdh = 0u;
    uint8_t *gdpx = NULL;
    if (ig_minipng_read_rgba("/tmp/test_m4_ref_golden/default_dark.png", &gdw, &gdh, &gdpx)) {
        (void)ig_minipng_write_rgba("/tmp/test_m4_ref_corrupt/default_dark.png", gdpx, gdw, gdh);
        free(gdpx);
    }
    CHECK(write_text_file("/tmp/test_m4_ref_corrupt/default_light.png", "NOT A VALID PNG"),
          "wrote corrupt PNG into --ref directory");
    char *cav[] = {
        "./bin/igni", "check", "./bin/igni-hello",
        "--ref", (char *)cor_ref,
        "--contact-sheet", "/tmp/test_m4_cs_keep.png", "--json", NULL
    };
    char *cout = NULL;
    int crc = run_capture(cav, &cout);
    CHECK(crc == 1 && cout && is_valid_json(cout), "corrupt --ref PNG fails with strict JSON");
    CHECK(cout && strstr(cout, "REF_DIFF_ERROR") != NULL, "corrupt --ref PNG emits REF_DIFF_ERROR");
    CHECK(cout && strstr(cout, "/tmp/test_m4_cs_keep_ref_diff.png") != NULL,
          "--contact-sheet derives distinct _ref_diff.png path (no clobber)");
    free(cout);
    CHECK(access("/tmp/test_m4_cs_keep.png", R_OK) == 0 &&
          access("/tmp/test_m4_cs_keep_ref_diff.png", R_OK) == 0,
          "both contact_sheet and derived _ref_diff.png exist separately");
}

/* ==================== Test 5: Real Apps & Static bin/musl/igni Parity ==================== */

static void test_real_apps_and_musl_parity(void) {
    printf("  [5/5] Zero false positives on notes/sysmon/flagship_site + static bin/musl/igni\n");
    char *nav[] = { "./bin/igni", "check", "./bin/igni-notes", "--json", NULL };
    char *nout = NULL;
    int nrc = run_capture(nav, &nout);
    CHECK(nrc == 0 && nout && strstr(nout, "\"ok\":true") != NULL, "igni-notes passes full M4 check");
    free(nout);

    char *sav[] = { "./bin/igni", "check", "./bin/igni-sysmon", "--json", NULL };
    char *sout = NULL;
    int src = run_capture(sav, &sout);
    CHECK(src == 0 && sout && strstr(sout, "\"ok\":true") != NULL, "igni-sysmon passes full M4 check");
    free(sout);

    if (access("./bin/igni-site", X_OK) == 0) {
        char *site_av[] = {
            "./bin/igni", "check", "./bin/igni-site",
            "--routes", "/,#/manifesto,#/components/shader-canvas,#/docs/canvas-motion",
            "--json", NULL
        };
        char *site_out = NULL;
        int site_rc = run_capture(site_av, &site_out);
        CHECK(site_rc == 0 && site_out && is_valid_json(site_out) &&
              strstr(site_out, "\"ok\":true") != NULL,
              "bin/igni-site routes (/, #/manifesto, shader-canvas, canvas-motion) pass full M4 check");
        free(site_out);
    }

    if (access("./bin/musl/igni", X_OK) == 0) {
        char *m1[] = { "./bin/musl/igni", "check", "--help", NULL };
        char *mo1 = NULL;
        int mrc1 = run_capture(m1, &mo1);
        CHECK(mrc1 == 0 && mo1 && strstr(mo1, "--ref") != NULL &&
              strstr(mo1, "--max-diff-mae") != NULL && strstr(mo1, "--no-dynamic-gate") != NULL &&
              strstr(mo1, "--app-arg") != NULL && strstr(mo1, "--size") != NULL,
              "static bin/musl/igni check --help exposes all M4 + dogfooding flags");
        free(mo1);

        char *m2[] = {
            "./bin/musl/igni", "check", "./bin/igni-hello",
            "--ref", "/tmp/test_m4_ref_golden/default_dark.png", "--json", NULL
        };
        char *mo2 = NULL;
        int mrc2 = run_capture(m2, &mo2);
        CHECK(mrc2 == 0 && mo2 && is_valid_json(mo2) &&
              strstr(mo2, "\"ok\":true") != NULL && strstr(mo2, "\"mae\":0.0000") != NULL,
              "static bin/musl/igni check --ref passes end-to-end with MAE=0.0000");
        free(mo2);
    }
}

/* ==================== Test 6: High-Z Overlay Occlusion Guard for SHADER_BACKDROP_CONTRAST ==================== */

static void test_shader_contrast_overlay_occlusion(void) {
    printf("  [6/8] Open high-z dialog/drawer over IG_SHADER_CANVAS triggers 0 false SHADER_BACKDROP_CONTRAST\n");
    const char *dir = "/tmp/test_m4_shader_occl";
    char sdir[256], frag[256], src[256], bin[256];
    snprintf(sdir, sizeof(sdir), "%s/shaders", dir);
    snprintf(frag, sizeof(frag), "%.220s/dark_bg.frag", sdir);
    snprintf(src, sizeof(src), "%s/main.c", dir);
    snprintf(bin, sizeof(bin), "%s/occl_shader_app", dir);
    (void)mkdir(dir, 0755);
    (void)mkdir(sdir, 0755);

    const char *shader_src =
        "#version 450\n"
        "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
        "    vec4 u_rect_px;\n"
        "    vec4 u_clip_rect;\n"
        "    vec4 u_clip_radii;\n"
        "    vec4 u_radii;\n"
        "    vec4 u_time_dpi;\n"
        "    vec4 u_flags;\n"
        "    vec4 u_theme_bg;\n"
        "    vec4 u_theme_accent;\n"
        "    vec4 u_params[24];\n"
        "};\n"
        "layout(location = 0) in vec2 v_uv;\n"
        "layout(location = 1) in vec2 v_local_px;\n"
        "layout(location = 2) in vec2 v_screen_px;\n"
        "layout(location = 0) out vec4 out_color;\n"
        "void main() {\n"
        "    vec3 base = mix(vec3(0.04, 0.05, 0.08), vec3(0.94, 0.95, 0.97), step(0.5, u_theme_bg.r));\n"
        "    out_color = vec4(base, 1.0);\n"
        "}\n";

    /* Background text over IG_SHADER_CANVAS (z_index = 10) is occluded by a higher-z
     * open drawer/dialog (z_index = 600) containing a solid bright white button directly
     * over the hidden cyan text — must produce 0 SHADER_BACKDROP_CONTRAST false positives!
     * Also pass --unoccluded-bad to prove unoccluded low-contrast text over the same shader
     * STILL fails SHADER_BACKDROP_CONTRAST 100% of the time. */
    const char *app_src =
        "#include <igni/igni.h>\n"
        "#include <string.h>\n"
        "#include \"shaders/dark_bg.h\"\n"
        "static bool g_bad_unoccluded = false;\n"
        "static void on_noop(ig_ev_t *ev, void *ud) { (void)ev; (void)ud; }\n"
        "static void mount_app(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
        "    (void)ud;\n"
        "    ig_shader_desc_t sd = ig_shader_desc_dark_bg(\"test.dark_bg\");\n"
        "    ig_shader_t sh = ig_shader_register(ctx, &sd);\n"
        "    IG_MOUNT(ctx, ig_win_root(ctx, win)) {\n"
        "        IG_BOX(&(ig_box_t){\n"
        "            .layout = { .dir = IG_DIR_COL, .fill = true },\n"
        "            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },\n"
        "            .role   = IG_A11Y_ROLE_REGION, .a11y_label = \"OcclApp\",\n"
        "        }) {\n"
        "            /* High-z open side drawer mounted BEFORE hero in DOM to prove z_index paint order too */\n"
        "            if (!g_bad_unoccluded) {\n"
        "                IG_BOX(&(ig_box_t){\n"
        "                    .layout = { .pos = IG_POS_ABSOLUTE, .inset = ig_pad_px(0.0f),\n"
        "                                .w = ig_rem(24.0f), .h = ig_pct(100.0f),\n"
        "                                .dir = IG_DIR_COL, .pad = ig_pad_rem(1.5f), .gap = ig_rem(0.75f) },\n"
        "                    .style  = { .bg_tok = IG_TOK_SURFACE_POPOVER,\n"
        "                                .backdrop_blur = 18.0f, .elev = IG_ELEV_3, .z_index = 600 },\n"
        "                    .role   = IG_A11Y_ROLE_DIALOG, .a11y_label = \"Overlay Drawer\",\n"
        "                }) {\n"
        "                    IG_BOX(&(ig_box_t){\n"
        "                        .layout = { .w = ig_pct(100.0f), .h = ig_rem(4.0f) },\n"
        "                        .style  = { .bg_color = ig_rgba(1.0f, 1.0f, 1.0f, 1.0f), .radius_rem = 0.5f },\n"
        "                    });\n"
        "                    IG_BUTTON(&(ig_btn_t){ .label = \"Drawer Primary CTA\", .variant = IG_BTN_SOLID, .on_click = on_noop });\n"
        "                }\n"
        "            }\n"
        "            IG_BOX(&(ig_box_t){\n"
        "                .layout = { .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_rem(1.5f), .gap = ig_rem(0.75f) },\n"
        "                .style  = { .bg_tok = IG_TOK_NONE, .z_index = 10 },\n"
        "                .role   = IG_A11Y_ROLE_REGION, .a11y_label = \"ShaderHero\",\n"
        "            }) {\n"
        "                IG_BOX(&(ig_box_t){\n"
        "                    .layout = { .pos = IG_POS_ABSOLUTE, .inset = ig_pad_px(0.0f) },\n"
        "                }) {\n"
        "                    IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){\n"
        "                        .shader = sh, .w = ig_pct(100.0f), .h = ig_pct(100.0f),\n"
        "                        .decorative = true,\n"
        "                    });\n"
        "                }\n"
        "                IG_TEXT(\"Built with Igni v0.5.0\", &(ig_text_t){\n"
        "                    .role = IG_TYPE_H2,\n"
        "                    .fg_tok = g_bad_unoccluded ? IG_TOK_NONE : IG_TOK_FG_PRIMARY,\n"
        "                    .fg_color = ig_rgba(0.08f, 0.09f, 0.12f, 1.0f),\n"
        "                    .wrap = true,\n"
        "                });\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "}\n"
        "int main(int argc, char **argv) {\n"
        "    for (int i = 1; i < argc; i++) {\n"
        "        if (strcmp(argv[i], \"--unoccluded-bad\") == 0) g_bad_unoccluded = true;\n"
        "    }\n"
        "    ig_app_desc_t desc = {\n"
        "        .title = \"OcclShader\", .app_id = \"occl-shader\",\n"
        "        .default_w = 800.0f, .default_h = 500.0f, .on_mount = mount_app,\n"
        "    };\n"
        "    return ig_app_run(&desc, argc, argv);\n"
        "}\n";

    CHECK(write_text_file(frag, shader_src), "wrote theme-aware dark_bg.frag");
    CHECK(write_text_file(src, app_src), "wrote shader overlay occlusion test app");
    CHECK(build_temp_app(dir, bin), "built shader overlay occlusion test app");

    char *av_ok[] = { "./bin/igni", "audit", "--bin", bin, "--size", "800x500", "--json", NULL };
    char *out_ok = NULL;
    int rc_ok = run_capture(av_ok, &out_ok);
    CHECK(out_ok && is_valid_json(out_ok), "occluded shader audit emits strict RFC 8259 JSON");
    CHECK(out_ok && strstr(out_ok, "SHADER_BACKDROP_CONTRAST") == NULL,
          "open high-z dialog/drawer over background text triggers 0 false SHADER_BACKDROP_CONTRAST");
    CHECK(rc_ok == 0 && out_ok && strstr(out_ok, "\"ok\":true") != NULL,
          "occluded shader audit passes cleanly");
    free(out_ok);

    char *av_bad[] = { "./bin/igni", "audit", "--bin", bin, "--size", "800x500", "--app-arg", "--unoccluded-bad", "--json", NULL };
    char *out_bad = NULL;
    int rc_bad = run_capture(av_bad, &out_bad);
    CHECK(rc_bad == 1 && out_bad && is_valid_json(out_bad),
          "unoccluded low-contrast text over IG_SHADER_CANVAS still fails audit");
    CHECK(out_bad && strstr(out_bad, "SHADER_BACKDROP_CONTRAST") != NULL,
          "unoccluded low-contrast text still triggers SHADER_BACKDROP_CONTRAST");
    free(out_bad);

    (void)unlink(bin);
    (void)unlink(src);
    (void)unlink(frag);
    (void)rmdir(sdir);
    (void)rmdir(dir);
}

/* ==================== Test 7: Non-Defect Audit Route Failures & Controls Count ==================== */

static void test_audit_non_defect_route_failures_and_controls(void) {
    printf("  [7/8] igni check forwards THEME_NO_DIFF when defect_count==0 & reports accurate controls\n");
    const char *dir = "/tmp/test_m4_nodiff";
    (void)mkdir(dir, 0755);
    char src[256], bin[256];
    snprintf(src, sizeof(src), "%s/main.c", dir);
    snprintf(bin, sizeof(bin), "%s/nodiff_app", dir);

    /* Full-bleed constant dark shader over SURFACE_BASE: static tokens pass, 2 clickable buttons
     * get tested (controls_tested == 2), defect_count == 0, while Dark & Light renders differ by
     * < 5% (roundtrip_ok == false -> THEME_NO_DIFF). */
    char sdir[256], frag[256];
    snprintf(sdir, sizeof(sdir), "%s/shaders", dir);
    snprintf(frag, sizeof(frag), "%.220s/const_dark.frag", sdir);
    (void)mkdir(sdir, 0755);
    const char *shader_src =
        "#version 450\n"
        "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
        "    vec4 u_rect_px;\n"
        "    vec4 u_clip_rect;\n"
        "    vec4 u_clip_radii;\n"
        "    vec4 u_radii;\n"
        "    vec4 u_time_dpi;\n"
        "    vec4 u_flags;\n"
        "    vec4 u_theme_bg;\n"
        "    vec4 u_theme_accent;\n"
        "    vec4 u_params[24];\n"
        "};\n"
        "layout(location = 0) in vec2 v_uv;\n"
        "layout(location = 1) in vec2 v_local_px;\n"
        "layout(location = 2) in vec2 v_screen_px;\n"
        "layout(location = 0) out vec4 out_color;\n"
        "void main() {\n"
        "    out_color = vec4(0.06, 0.07, 0.10, 1.0);\n"
        "}\n";
    const char *app_src =
        "#include <igni/igni.h>\n"
        "#include \"shaders/const_dark.h\"\n"
        "static void on_btn_a(ig_ev_t *ev, void *ud) { (void)ev; (void)ud; }\n"
        "static void mount_app(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
        "    (void)ud;\n"
        "    ig_shader_desc_t sd = ig_shader_desc_const_dark(\"test.const_dark\");\n"
        "    ig_shader_t sh = ig_shader_register(ctx, &sd);\n"
        "    IG_MOUNT(ctx, ig_win_root(ctx, win)) {\n"
        "        IG_BOX(&(ig_box_t){\n"
        "            .layout = { .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_rem(1.5f), .gap = ig_rem(1.0f) },\n"
        "            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },\n"
        "            .role   = IG_A11Y_ROLE_REGION, .a11y_label = \"StaticColorApp\",\n"
        "        }) {\n"
        "            IG_BOX(&(ig_box_t){\n"
        "                .layout = { .pos = IG_POS_ABSOLUTE, .inset = ig_pad_px(0.0f) },\n"
        "            }) {\n"
        "                IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){\n"
        "                    .shader = sh, .w = ig_pct(100.0f), .h = ig_pct(100.0f),\n"
        "                    .decorative = true,\n"
        "                });\n"
        "            }\n"
        "            IG_TEXT(\"Constant Theme Surface\", &(ig_text_t){\n"
        "                .role = IG_TYPE_H2, .fg_color = ig_rgba(0.95f, 0.96f, 0.98f, 1.0f), .wrap = true,\n"
        "            });\n"
        "            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.75f), .align_y = IG_CENTER }) {\n"
        "                IG_BUTTON(&(ig_btn_t){ .label = \"Run Probe\", .variant = IG_BTN_SOLID, .on_click = on_btn_a });\n"
        "                IG_BUTTON(&(ig_btn_t){ .label = \"Sync State\", .variant = IG_BTN_SOLID, .on_click = on_btn_a });\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "}\n"
        "int main(int argc, char **argv) {\n"
        "    ig_app_desc_t desc = {\n"
        "        .title = \"NoDiff\", .app_id = \"no-diff\",\n"
        "        .default_w = 800.0f, .default_h = 500.0f, .on_mount = mount_app,\n"
        "    };\n"
        "    return ig_app_run(&desc, argc, argv);\n"
        "}\n";

    CHECK(write_text_file(frag, shader_src), "wrote constant dark shader");
    CHECK(write_text_file(src, app_src), "wrote no-theme-diff test app");
    CHECK(build_temp_app(dir, bin), "built no-theme-diff test app");

    char *av[] = { "./bin/igni", "check", bin, "--json", NULL };
    char *out = NULL;
    int rc = run_capture(av, &out);
    CHECK(rc == 1 && out && is_valid_json(out), "no-theme-diff check fails with strict RFC 8259 JSON");
    CHECK(out && strstr(out, "\"defects\":0") != NULL, "audit defect_count is 0");
    CHECK(out && strstr(out, "\"rule\":\"THEME_NO_DIFF\"") != NULL,
          "igni check forwards explicit THEME_NO_DIFF finding instead of generic AUDIT_FAILED");
    CHECK(out && strstr(out, "\"rule\":\"AUDIT_FAILED\"") == NULL,
          "does not fall back to generic AUDIT_FAILED when route failure reason is known");
    CHECK(out && strstr(out, "\"controls\":2") != NULL,
          "steps.audit.controls accurately reports controls_tested == 2 (not 0)");
    free(out);

    (void)unlink(bin);
    (void)unlink(src);
    (void)unlink(frag);
    (void)rmdir(sdir);
    (void)rmdir(dir);
}

/* ==================== Test 8: Repeatable --app-arg & --size Forwarding in igni check ==================== */

static void test_check_app_arg_and_size_forwarding(void) {
    printf("  [8/8] igni check forwards repeatable --app-arg and --size to verify, audit & live-tick\n");
    const char *dir  = "/tmp/test_m4_apparg";
    const char *sdir = "/tmp/test_m4_apparg_shots";
    (void)mkdir(dir, 0755);
    (void)mkdir(sdir, 0755);
    char src[256], bin[256];
    snprintf(src, sizeof(src), "%s/main.c", dir);
    snprintf(bin, sizeof(bin), "%s/multimode_app", dir);

    const char *app_src =
        "#include <igni/igni.h>\n"
        "#include <string.h>\n"
        "static void on_act(ig_ev_t *ev, void *ud) { (void)ev; (void)ud; }\n"
        "static void mount_app(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
        "    (void)ud;\n"
        "    IG_MOUNT(ctx, ig_win_root(ctx, win)) {\n"
        "        IG_BOX(&(ig_box_t){\n"
        "            .layout = { .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_rem(1.25f), .gap = ig_rem(0.75f) },\n"
        "            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },\n"
        "            .role   = IG_A11Y_ROLE_REGION, .a11y_label = \"LibraryPopout\",\n"
        "        }) {\n"
        "            IG_TEXT(\"Library Mode Active\", &(ig_text_t){ .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });\n"
        "            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f), .align_y = IG_CENTER, .wrap = true }) {\n"
        "                IG_BUTTON(&(ig_btn_t){ .label = \"Queue Track\", .variant = IG_BTN_SOLID, .on_click = on_act });\n"
        "                IG_BUTTON(&(ig_btn_t){ .label = \"Start Radio\", .variant = IG_BTN_SURFACE, .on_click = on_act });\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "}\n"
        "int main(int argc, char **argv) {\n"
        "    bool got_mode = false, got_flag = false;\n"
        "    for (int i = 1; i < argc; i++) {\n"
        "        if (strcmp(argv[i], \"--mode\") == 0 && i + 1 < argc && strcmp(argv[i + 1], \"library\") == 0) got_mode = true;\n"
        "        if (strcmp(argv[i], \"--popout\") == 0) got_flag = true;\n"
        "    }\n"
        "    if (!got_mode || !got_flag) return 3;\n"
        "    ig_app_desc_t desc = {\n"
        "        .title = \"MultiMode\", .app_id = \"multi-mode\",\n"
        "        .default_w = 640.0f, .default_h = 480.0f, .on_mount = mount_app,\n"
        "    };\n"
        "    return ig_app_run(&desc, argc, argv);\n"
        "}\n";

    CHECK(write_text_file(src, app_src), "wrote multi-mode --app-arg test app");
    CHECK(build_temp_app(dir, bin), "built multi-mode --app-arg test app");

    /* Without --app-arg the binary exits 3 -> igni check must fail */
    char *av_fail[] = { "./bin/igni", "check", bin, "--json", NULL };
    char *out_fail = NULL;
    int rc_fail = run_capture(av_fail, &out_fail);
    CHECK(rc_fail == 1 && out_fail && strstr(out_fail, "\"ok\":false") != NULL,
          "multi-mode binary fails igni check when required --app-arg is omitted");
    free(out_fail);

    /* With repeatable --app-arg and custom --size 640x480 -> passes all steps & captures 640x480 PNG */
    char *av_ok[] = {
        "./bin/igni", "check", bin,
        "--app-arg", "--mode", "--app-arg", "library", "--app-arg", "--popout",
        "--size", "640x480",
        "--screenshots-dir", (char *)sdir,
        "--json", NULL
    };
    char *out_ok = NULL;
    int rc_ok = run_capture(av_ok, &out_ok);
    CHECK(rc_ok == 0 && out_ok && is_valid_json(out_ok) && strstr(out_ok, "\"ok\":true") != NULL,
          "igni check forwards repeatable --app-arg and --size cleanly across verify, audit & live-tick");
    CHECK(out_ok && strstr(out_ok, "\"controls\":2") != NULL,
          "forwarded --app-arg mode exercises both controls (controls==2)");
    free(out_ok);

    uint32_t sw = 0u, sh = 0u;
    uint8_t *spx = NULL;
    char dark_png[320];
    snprintf(dark_png, sizeof(dark_png), "%s/default_dark.png", sdir);
    bool png_ok = ig_minipng_read_rgba(dark_png, &sw, &sh, &spx);
    CHECK(png_ok && sw == 640u && sh == 480u,
          "igni check --size 640x480 produced exact 640x480 audit screenshot");
    free(spx);

    (void)unlink(dark_png);
    char light_png[320], sheet_png[320];
    snprintf(light_png, sizeof(light_png), "%s/default_light.png", sdir);
    snprintf(sheet_png, sizeof(sheet_png), "%s/contact_sheet.png", sdir);
    (void)unlink(light_png);
    (void)unlink(sheet_png);
    (void)rmdir(sdir);
    (void)unlink(bin);
    (void)unlink(src);
    (void)rmdir(dir);
}

int main(void) {
    printf("=== Igni v0.5.0-M4 Dynamic Gate, Pixel Audit & Ref-Diff Suite ===\n");
    test_bad_tick_remount_and_click_cancel();
    test_bad_1hz_timer_remount();
    test_bad_shader_backdrop_contrast();
    test_bad_blank_canvas_2d();
    test_ref_diff_pass_and_drift();
    test_real_apps_and_musl_parity();
    test_shader_contrast_overlay_occlusion();
    test_audit_non_defect_route_failures_and_controls();
    test_check_app_arg_and_size_forwarding();
    printf("test_v5_m4_check: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
