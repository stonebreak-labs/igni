/*
 * tests/test_igni_check.c — Pure-C11 Verification Suite for `igni check` &
 *                           Upgraded `igni audit --explore` (Overlay Capture,
 *                           Semantic Defect Paths, & Contact-Sheet PNG Compositor)
 *
 * Zero Python, zero /bin/sh system()/popen() — direct POSIX fork/execv + PR_SET_PDEATHSIG.
 */
#define _POSIX_C_SOURCE 200809L

#include "../tools/ig_minipng.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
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

/* ==================== Direct fork/execv Helper ==================== */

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

static bool png_has_color(const uint8_t *rgba, uint32_t w, uint32_t h,
                          uint8_t tr, uint8_t tg, uint8_t tb) {
    size_t n = (size_t)w * (size_t)h;
    for (size_t i = 0u; i < n; i++) {
        const uint8_t *p = rgba + i * 4u;
        if (abs((int)p[0] - (int)tr) <= 4 &&
            abs((int)p[1] - (int)tg) <= 4 &&
            abs((int)p[2] - (int)tb) <= 4) {
            return true;
        }
    }
    return false;
}

/* ==================== Tests ==================== */

static void test_check_hello_app(void) {
    printf("  [1/5] igni check examples/hello_app --screenshots-dir /tmp/test_check_hello --json\n");
    (void)unlink("/tmp/test_check_hello/contact_sheet.png");
    char *av[] = {
        "./bin/igni", "check", "examples/hello_app",
        "--screenshots-dir", "/tmp/test_check_hello", "--json", NULL
    };
    char *out = NULL;
    int rc = run_capture(av, &out);
    CHECK(rc == 0, "igni check examples/hello_app exits 0");
    CHECK(out && is_valid_json(out), "igni check emits strict RFC 8259 JSON");
    CHECK(out && strstr(out, "\"ok\":true") != NULL, "igni check ok==true");
    CHECK(out && strstr(out, "\"build\":{\"ok\":true,\"skipped\":false") != NULL, "build step ran & passed");
    CHECK(out && strstr(out, "\"lint\":{\"ok\":true,\"skipped\":false") != NULL, "lint step ran & passed");
    CHECK(out && strstr(out, "\"verify\":{\"ok\":true,\"skipped\":false") != NULL, "verify step ran & passed");
    CHECK(out && strstr(out, "\"audit\":{\"ok\":true,\"skipped\":false") != NULL, "audit step ran & passed");
    CHECK(out && strstr(out, "\"contact_sheet\":\"/tmp/test_check_hello/contact_sheet.png\"") != NULL,
          "igni check auto-generated contact_sheet.png");

    uint32_t w = 0u, h = 0u;
    uint8_t *rgba = NULL;
    bool ok_png = ig_minipng_read_rgba("/tmp/test_check_hello/contact_sheet.png", &w, &h, &rgba);
    CHECK(ok_png && w >= 900u && h >= 300u, "hello_app contact_sheet.png is a valid multi-tile PNG");
    CHECK(ok_png && png_has_color(rgba, w, h, 63, 185, 80), "hello_app contact_sheet.png has green PASS badge");
    free(rgba);
    free(out);

    /* Remove build artifact left inside examples/hello_app so working tree stays clean */
    (void)unlink("examples/hello_app/hello_app");
}

static void test_audit_overlays_and_contact_sheet(void) {
    printf("  [2/5] igni audit --bin ./bin/igni-site --explore overlays + contact-sheet\n");
    (void)unlink("/tmp/test_audit_ov/sheet.png");
    char *av[] = {
        "./bin/igni", "audit", "--bin", "./bin/igni-site",
        "--size", "1280x760",
        "--routes", "#/components/forms-pickers,#/studio",
        "--explore",
        "--screenshots-dir", "/tmp/test_audit_ov",
        "--contact-sheet", "/tmp/test_audit_ov/sheet.png",
        "--json", NULL
    };
    char *out = NULL;
    int rc = run_capture(av, &out);
    CHECK(rc == 0, "igni audit --explore on forms-pickers + studio exits 0");
    CHECK(out && is_valid_json(out), "igni audit emits strict RFC 8259 JSON");
    CHECK(out && strstr(out, "\"ok\":true") != NULL, "igni audit ok==true");
    CHECK(out && strstr(out, "\"contact_sheet\":\"/tmp/test_audit_ov/sheet.png\"") != NULL,
          "igni audit emits contact_sheet field");
    CHECK(out && strstr(out, "\"overlays_captured\":[") != NULL,
          "igni audit emits overlays_captured array");
    CHECK(out && strstr(out, "/tmp/test_audit_ov/overlay_01_") != NULL,
          "captured overlay_01_*.png");
    CHECK(out && strstr(out, "Render Backend") != NULL,
          "captured Combobox overlay");
    CHECK(out && strstr(out, "Deploy Timestamp") != NULL,
          "captured DatePicker overlay");
    CHECK(out && strstr(out, "Demo selector") != NULL,
          "captured Studio popover/dropdown overlay");

    uint32_t w = 0u, h = 0u;
    uint8_t *rgba = NULL;
    bool ok_png = ig_minipng_read_rgba("/tmp/test_audit_ov/sheet.png", &w, &h, &rgba);
    CHECK(ok_png && w >= 1500u && h >= 1000u, "sheet.png is a valid crisp 3-column contact sheet PNG");
    CHECK(ok_png && png_has_color(rgba, w, h, 63, 185, 80), "sheet.png has green PASS dots");
    free(rgba);
    free(out);
}

static void test_check_prebuilt_binary(void) {
    printf("  [3/5] igni check ./bin/igni-site (prebuilt binary + --contact-sheet)\n");
    (void)unlink("/tmp/test_check_site_sheet.png");
    char *av[] = {
        "./bin/igni", "check", "./bin/igni-site",
        "--routes", "#/studio",
        "--contact-sheet", "/tmp/test_check_site_sheet.png",
        "--json", NULL
    };
    char *out = NULL;
    int rc = run_capture(av, &out);
    CHECK(rc == 0, "igni check prebuilt binary exits 0");
    CHECK(out && is_valid_json(out), "prebuilt binary check emits valid JSON");
    CHECK(out && strstr(out, "\"build\":{\"ok\":true,\"skipped\":true") != NULL, "build skipped for binary");
    CHECK(out && strstr(out, "\"lint\":{\"ok\":true,\"skipped\":true") != NULL, "lint skipped for binary");
    CHECK(out && strstr(out, "\"verify\":{\"ok\":true,\"skipped\":false") != NULL, "verify passed");
    CHECK(out && strstr(out, "\"audit\":{\"ok\":true,\"skipped\":false") != NULL, "audit passed");

    uint32_t w = 0u, h = 0u;
    uint8_t *rgba = NULL;
    bool ok_png = ig_minipng_read_rgba("/tmp/test_check_site_sheet.png", &w, &h, &rgba);
    CHECK(ok_png && w >= 900u && h >= 300u, "explicit --contact-sheet PNG generated & valid");
    free(rgba);
    (void)unlink("/tmp/test_check_site_sheet.png");
    free(out);
}

static void test_actionable_defect_semantic_path(void) {
    printf("  [4/5] igni audit actionable defect semantic path + measured/required + FAIL sheet\n");
    const char *dir = "/tmp/test_igni_defect_app";
    const char *sdir = "/tmp/test_igni_defect_shots";
    (void)mkdir(dir, 0755);
    (void)mkdir(sdir, 0755);

    char src_path[256];
    snprintf(src_path, sizeof(src_path), "%s/main.c", dir);
    FILE *fp = fopen(src_path, "wb");
    CHECK(fp != NULL, "create temp defect test app");
    if (fp) {
        fputs(
            "#include <igni/igni.h>\n"
            "static void mount_app(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
            "    (void)ud;\n"
            "    IG_MOUNT(ctx, ig_win_root(ctx, win)) {\n"
            "        IG_BOX(&(ig_box_t){\n"
            "            .layout = { .fill = true, .pad = ig_pad_rem(1.5f), .gap = ig_rem(1.0f) },\n"
            "            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },\n"
            "            .role   = IG_A11Y_ROLE_REGION, .a11y_label = \"StudioDefectCard\",\n"
            "        }) {\n"
            "            IG_BOX(&(ig_box_t){\n"
            "                .layout = { .pad = ig_pad_rem(1.0f) },\n"
            "                .style  = { .bg_color = { 0x1Au, 0x1Du, 0x24u, 0xFFu } },\n"
            "                .role   = IG_A11Y_ROLE_DIALOG, .a11y_label = \"Model & Runtime\",\n"
            "            }) {\n"
            "                IG_TEXT(\"status\", &(ig_text_t){\n"
            "                    .role     = IG_TYPE_BODY,\n"
            "                    .fg_color = { 0x26u, 0x2Au, 0x34u, 0xFFu },\n"
            "                });\n"
            "            }\n"
            "        }\n"
            "    }\n"
            "}\n"
            "int main(int argc, char **argv) {\n"
            "    ig_app_desc_t desc = {\n"
            "        .title = \"DefectTest\", .app_id = \"defect-test\",\n"
            "        .default_w = 640.0f, .default_h = 400.0f, .on_mount = mount_app,\n"
            "    };\n"
            "    return ig_app_run(&desc, argc, argv);\n"
            "}\n",
            fp);
        fclose(fp);
    }

    char bin_path[256];
    snprintf(bin_path, sizeof(bin_path), "%s/defect_app", dir);
    char *bav[] = { "./bin/igni", "build", (char *)dir, "--sdk", ".", "--out", bin_path, "--json", NULL };
    char *bout = NULL;
    int brc = run_capture(bav, &bout);
    CHECK(brc == 0, "built temp defect app");
    free(bout);

    char fail_sheet[256];
    snprintf(fail_sheet, sizeof(fail_sheet), "%s/fail_sheet.png", sdir);
    (void)unlink(fail_sheet);

    char *aav[] = {
        "./bin/igni", "audit", "--bin", bin_path, "--size", "640x400",
        "--screenshots-dir", (char *)sdir,
        "--contact-sheet", fail_sheet,
        "--json", NULL
    };
    char *aout = NULL;
    int arc = run_capture(aav, &aout);
    CHECK(arc == 1, "audit fails on intentional CONTRAST_LOW defect");
    CHECK(aout && is_valid_json(aout), "failing audit emits valid RFC 8259 JSON");
    CHECK(aout && strstr(aout, "\"rule\":\"CONTRAST_LOW\"") != NULL, "defect rule is CONTRAST_LOW");
    CHECK(aout && strstr(aout, "Region(StudioDefectCard) > Dialog(Model & Runtime) > Text(status)") != NULL,
          "defect includes exact semantic ancestor path from a11y tree");
    CHECK(aout && strstr(aout, "\"measured\":") != NULL && strstr(aout, "\"required\":4.50") != NULL,
          "defect includes exact measured & required values");
    CHECK(aout && strstr(aout, "\"screenshot\":\"/tmp/test_igni_defect_shots/") != NULL,
          "defect automatically saved PNG screenshot");

    uint32_t w = 0u, h = 0u;
    uint8_t *rgba = NULL;
    bool ok_png = ig_minipng_read_rgba(fail_sheet, &w, &h, &rgba);
    CHECK(ok_png && w > 0u && h > 0u, "FAIL contact sheet generated & valid");
    CHECK(ok_png && png_has_color(rgba, w, h, 248, 81, 73), "FAIL contact sheet renders red FAIL dot/border");
    free(rgba);
    free(aout);

    (void)unlink(bin_path);
    (void)unlink(src_path);
    (void)unlink(fail_sheet);
    (void)rmdir(dir);
}

static void test_musl_cli_smoke(void) {
    printf("  [5/5] static bin/musl/igni check & audit --help smoke\n");
    if (access("./bin/musl/igni", X_OK) != 0) {
        printf("    (skipped: ./bin/musl/igni not built)\n");
        return;
    }
    char *av1[] = { "./bin/musl/igni", "check", "--help", NULL };
    char *o1 = NULL;
    int rc1 = run_capture(av1, &o1);
    CHECK(rc1 == 0 && o1 && strstr(o1, "igni check") != NULL, "musl igni check --help works");
    free(o1);

    char *av2[] = { "./bin/musl/igni", "audit", "--help", NULL };
    char *o2 = NULL;
    int rc2 = run_capture(av2, &o2);
    CHECK(rc2 == 0 && o2 && strstr(o2, "--contact-sheet") != NULL &&
          strstr(o2, "--capture-overlays") != NULL,
          "musl igni audit --help lists --contact-sheet & --capture-overlays");
    free(o2);
}

int main(void) {
    printf("=== Igni Check & Contact-Sheet Verification Suite ===\n");
    test_check_hello_app();
    test_audit_overlays_and_contact_sheet();
    test_check_prebuilt_binary();
    test_actionable_defect_semantic_path();
    test_musl_cli_smoke();
    printf("test_igni_check: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
