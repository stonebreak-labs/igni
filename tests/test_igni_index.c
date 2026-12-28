/*
 * tests/test_igni_index.c — Pure-C11 Test Suite for `igni index`
 *
 * Tests in-process `igni_cmd_index` (for full ASan+UBSan+LSan coverage with detect_leaks=1)
 * plus real `bin/igni` and static `bin/musl/igni` CLI invocations via fork/exec.
 */
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern int igni_cmd_index(int argc, char **argv);

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); g_fail++; } \
} while (0)

/* ==================== Strict RFC 8259 JSON + UTF-8 Validator ==================== */

typedef struct { const char *p; } jv_t;

static void jv_ws(jv_t *j) {
    while (*j->p == ' ' || *j->p == '\t' || *j->p == '\n' || *j->p == '\r') j->p++;
}

static bool jv_val(jv_t *j, int depth);

static bool jv_str(jv_t *j) {
    if (*j->p != '"') return false;
    j->p++;
    while (*j->p && *j->p != '"') {
        unsigned char c = (unsigned char)*j->p;
        if (c < 0x20u) return false;
        if (c == '\\') {
            j->p++;
            char e = *j->p;
            if (e == '"' || e == '\\' || e == '/' || e == 'b' || e == 'f' || e == 'n' || e == 'r' || e == 't') {
                j->p++;
            } else if (e == 'u') {
                j->p++;
                for (int k = 0; k < 4; k++) {
                    char h = *j->p++;
                    bool hex = (h >= '0' && h <= '9') || (h >= 'a' && h <= 'f') || (h >= 'A' && h <= 'F');
                    if (!hex) return false;
                }
            } else return false;
        } else if (c < 0x80u) {
            j->p++;
        } else {
            const unsigned char *u = (const unsigned char *)j->p;
            if ((c & 0xE0u) == 0xC0u && c >= 0xC2u && (u[1] & 0xC0u) == 0x80u) j->p += 2;
            else if ((c & 0xF0u) == 0xE0u && (u[1] & 0xC0u) == 0x80u && (u[2] & 0xC0u) == 0x80u) j->p += 3;
            else if ((c & 0xF8u) == 0xF0u && c <= 0xF4u &&
                     (u[1] & 0xC0u) == 0x80u && (u[2] & 0xC0u) == 0x80u && (u[3] & 0xC0u) == 0x80u) j->p += 4;
            else return false;
        }
    }
    if (*j->p != '"') return false;
    j->p++;
    return true;
}

static bool jv_num(jv_t *j) {
    if (*j->p == '-') j->p++;
    if (*j->p < '0' || *j->p > '9') return false;
    while (*j->p >= '0' && *j->p <= '9') j->p++;
    if (*j->p == '.') {
        j->p++;
        if (*j->p < '0' || *j->p > '9') return false;
        while (*j->p >= '0' && *j->p <= '9') j->p++;
    }
    if (*j->p == 'e' || *j->p == 'E') {
        j->p++;
        if (*j->p == '+' || *j->p == '-') j->p++;
        if (*j->p < '0' || *j->p > '9') return false;
        while (*j->p >= '0' && *j->p <= '9') j->p++;
    }
    return true;
}

static bool jv_val(jv_t *j, int depth) {
    if (depth > 32) return false;
    jv_ws(j);
    char c = *j->p;
    if (c == '"') return jv_str(j);
    if (c == '-' || (c >= '0' && c <= '9')) return jv_num(j);
    if (strncmp(j->p, "true", 4) == 0)  { j->p += 4; return true; }
    if (strncmp(j->p, "false", 5) == 0) { j->p += 5; return true; }
    if (strncmp(j->p, "null", 4) == 0)  { j->p += 4; return true; }
    if (c == '[') {
        j->p++; jv_ws(j);
        if (*j->p == ']') { j->p++; return true; }
        for (;;) {
            if (!jv_val(j, depth + 1)) return false;
            jv_ws(j);
            if (*j->p == ',') { j->p++; continue; }
            if (*j->p == ']') { j->p++; return true; }
            return false;
        }
    }
    if (c == '{') {
        j->p++; jv_ws(j);
        if (*j->p == '}') { j->p++; return true; }
        for (;;) {
            jv_ws(j);
            if (!jv_str(j)) return false;
            jv_ws(j);
            if (*j->p != ':') return false;
            j->p++;
            if (!jv_val(j, depth + 1)) return false;
            jv_ws(j);
            if (*j->p == ',') { j->p++; continue; }
            if (*j->p == '}') { j->p++; return true; }
            return false;
        }
    }
    return false;
}

static bool is_valid_json(const char *s) {
    if (!s || !s[0]) return false;
    jv_t j = { s };
    if (!jv_val(&j, 0)) return false;
    jv_ws(&j);
    return *j.p == '\0';
}

/* Extract a double value after `"key":` */
static bool json_get_double(const char *s, const char *key, double *out) {
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\":", key);
    const char *p = strstr(s, pat);
    if (!p) return false;
    p += strlen(pat);
    char *end = NULL;
    *out = strtod(p, &end);
    return end && end != p;
}

/* ==================== Capture Helpers ==================== */

typedef struct {
    int   rc;
    char *out;
    size_t len;
} cap_t;

static void cap_free(cap_t *c) { free(c->out); c->out = NULL; c->len = 0u; }

static char *read_all_fd(int fd, size_t *out_len) {
    size_t cap = 4096u, len = 0u;
    char *buf = (char *)malloc(cap);
    if (!buf) return NULL;
    for (;;) {
        if (len + 4096u + 1u > cap) {
            cap *= 2u;
            char *nb = (char *)realloc(buf, cap);
            if (!nb) { free(buf); return NULL; }
            buf = nb;
        }
        ssize_t r = read(fd, buf + len, cap - len - 1u);
        if (r <= 0) break;
        len += (size_t)r;
    }
    buf[len] = '\0';
    if (out_len) *out_len = len;
    return buf;
}

/* Run igni_cmd_index in-process (instrumented by ASan+UBSan+LSan!) capturing stdout into a temp fd */
static cap_t run_inproc(int argc, char **argv) {
    cap_t res = { -1, NULL, 0u };
    char tmpl[] = "/tmp/igni_idx_cap_XXXXXX";
    int tfd = mkstemp(tmpl);
    if (tfd < 0) return res;
    unlink(tmpl);

    fflush(stdout);
    fflush(stderr);
    int saved_out = dup(STDOUT_FILENO);
    int saved_err = dup(STDERR_FILENO);
    int devnull = open("/dev/null", O_WRONLY);
    dup2(tfd, STDOUT_FILENO);
    if (devnull >= 0) dup2(devnull, STDERR_FILENO);

    res.rc = igni_cmd_index(argc, argv);
    fflush(stdout);
    fflush(stderr);

    dup2(saved_out, STDOUT_FILENO);
    dup2(saved_err, STDERR_FILENO);
    close(saved_out);
    close(saved_err);
    if (devnull >= 0) close(devnull);

    lseek(tfd, 0, SEEK_SET);
    res.out = read_all_fd(tfd, &res.len);
    close(tfd);
    return res;
}

static cap_t run_exec(char *const argv[]) {
    cap_t res = { -1, NULL, 0u };
    int pfd[2];
    if (pipe(pfd) != 0) return res;
    pid_t pid = fork();
    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        int dn = open("/dev/null", O_WRONLY);
        if (dn >= 0) { dup2(dn, STDERR_FILENO); close(dn); }
        close(pfd[1]);
        execv(argv[0], argv);
        _exit(127);
    }
    close(pfd[1]);
    res.out = read_all_fd(pfd[0], &res.len);
    close(pfd[0]);
    int st = 0;
    if (pid > 0 && waitpid(pid, &st, 0) == pid && WIFEXITED(st)) res.rc = WEXITSTATUS(st);
    return res;
}

static bool write_bytes(const char *path, const void *data, size_t len) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return false;
    bool ok = (len == 0u || fwrite(data, 1u, len, fp) == len);
    fclose(fp);
    return ok;
}

/* ==================== Test Suites ==================== */

static void test_real_repo_map(void) {
    char *argv[] = { "igni", "--json", NULL };
    cap_t r = run_inproc(2, argv);
    CHECK(r.rc == 0, "igni index --json exits 0 on real repo");
    CHECK(is_valid_json(r.out), "igni index --json emits valid RFC 8259 JSON");

    double scan_ms = 999.0, files = 0.0, total_lines = 0.0, fns = 0.0, structs = 0.0;
    double routes = 0.0, shaders = 0.0, oversize = 0.0;
    CHECK(json_get_double(r.out, "scan_ms", &scan_ms), "summary has scan_ms");
#if defined(__SANITIZE_ADDRESS__)
    CHECK(scan_ms < 250.0, "real repo scan_ms < 250 ms (ASan)");
#elif defined(__has_feature)
#  if __has_feature(address_sanitizer)
    CHECK(scan_ms < 250.0, "real repo scan_ms < 250 ms (ASan)");
#  else
    CHECK(scan_ms < 100.0, "real repo scan_ms < 100 ms");
#  endif
#else
    CHECK(scan_ms < 100.0, "real repo scan_ms < 100 ms");
#endif
    CHECK(json_get_double(r.out, "files", &files) && files >= 150.0, "finds >= 150 files");
    CHECK(json_get_double(r.out, "total_lines", &total_lines) && total_lines >= 100000.0, "total_lines >= 100k");
    CHECK(json_get_double(r.out, "functions", &fns) && fns >= 2000.0, "functions >= 2000");
    CHECK(json_get_double(r.out, "structs", &structs) && structs >= 300.0, "structs >= 300");
    CHECK(json_get_double(r.out, "routes", &routes) && routes >= 20.0, "routes >= 20");
    CHECK(json_get_double(r.out, "shaders", &shaders) && shaders >= 10.0, "shaders >= 10");
    CHECK(json_get_double(r.out, "oversize_files", &oversize) && oversize >= 5.0, "oversize_files >= 5");

    CHECK(strstr(r.out, "\"path\":\"examples/flagship_site/site_view_studio.h\"") != NULL, "lists site_view_studio.h");
    CHECK(strstr(r.out, "\"path\":\"tools/igni_index.c\"") != NULL, "lists tools/igni_index.c");
    CHECK(strstr(r.out, "music_viz.frag") != NULL, "discovers .frag custom shaders");
    CHECK(strstr(r.out, "ig_shader_register_glsl") != NULL, "discovers ig_shader_register_glsl calls");
    CHECK(strstr(r.out, "\"route\":\"#/studio\"") != NULL, "discovers #/studio route");
    CHECK(strstr(r.out, "\"route\":\"/manifesto\"") != NULL, "discovers /manifesto ig_route_t entry");
    CHECK(strstr(r.out, "\"path\":\"site/chunks/") == NULL, "skips site/chunks");
    CHECK(strstr(r.out, "\"path\":\"site/studio/") == NULL, "skips site/studio");
    CHECK(strstr(r.out, "\"path\":\"build/") == NULL, "skips build/");
    CHECK(strstr(r.out, "\"path\":\".git/") == NULL, "skips .git/");
    printf("  [map] files=%.0f lines=%.0f fns=%.0f structs=%.0f routes=%.0f shaders=%.0f oversize=%.0f scan_ms=%.2f\n",
           files, total_lines, fns, structs, routes, shaders, oversize, scan_ms);
    cap_free(&r);

    /* Custom --max-lines threshold */
    char *argv2[] = { "igni", "--max-lines", "5000", "--json", NULL };
    cap_t r2 = run_inproc(4, argv2);
    double oversize_hi = 999.0;
    CHECK(r2.rc == 0 && is_valid_json(r2.out), "igni index --max-lines 5000 --json valid");
    CHECK(json_get_double(r2.out, "oversize_files", &oversize_hi) && oversize_hi < oversize,
          "--max-lines 5000 reports fewer oversize files than default 1000");
    cap_free(&r2);
}

static bool file_line_contains(const char *path, int target_line, const char *needle) {
    if (!path || target_line <= 0 || !needle) return false;
    FILE *fp = fopen(path, "r");
    if (!fp) return false;
    char buf[1024];
    int cur = 0;
    bool found = false;
    while (fgets(buf, sizeof(buf), fp)) {
        cur++;
        if (cur == target_line) {
            found = (strstr(buf, needle) != NULL);
            break;
        }
    }
    fclose(fp);
    return found;
}

static bool json_int_near(const char *pos, const char *key, int *out) {
    if (!pos || !key || !out) return false;
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\":", key);
    const char *p = strstr(pos, pat);
    if (!p) return false;
    p += strlen(pat);
    char *end = NULL;
    long v = strtol(p, &end, 10);
    if (end == p) return false;
    *out = (int)v;
    return true;
}

static bool check_outline_entry(const char *json, const char *file,
                                const char *entry_prefix, const char *disk_needle,
                                bool needle_on_end_line) {
    const char *p = strstr(json, entry_prefix);
    if (!p) return false;
    int s = 0, e = 0, l = 0;
    if (!json_int_near(p, "start_line", &s) ||
        !json_int_near(p, "end_line", &e) ||
        !json_int_near(p, "lines", &l)) return false;
    if (s <= 0 || e < s || l != (e - s + 1)) return false;
    return file_line_contains(file, needle_on_end_line ? e : s, disk_needle);
}

static void test_real_repo_outline(void) {
    char *argv[] = { "igni", "outline", "examples/flagship_site/site_view_studio.h", "--json", NULL };
    cap_t r = run_inproc(4, argv);
    CHECK(r.rc == 0, "outline site_view_studio.h exits 0");
    CHECK(is_valid_json(r.out), "outline emits valid JSON");
    CHECK(check_outline_entry(r.out, "examples/flagship_site/site_view_studio.h",
                              "{\"kind\":\"struct\",\"name\":\"studio_def_dash_t\",",
                              "studio_def_dash_t", true),
          "outline exact struct studio_def_dash_t matches disk span");
    CHECK(check_outline_entry(r.out, "examples/flagship_site/site_view_studio.h",
                              "{\"name\":\"studio_hairline\",",
                              "studio_hairline", false),
          "outline exact static fn studio_hairline matches disk span");
    CHECK(check_outline_entry(r.out, "examples/flagship_site/site_view_studio.h",
                              "\"name\":\"studio_mount_section\",",
                              "studio_mount_section", false),
          "outline exact fn studio_mount_section matches disk span");
    CHECK((strstr(r.out, "\"BUTTON\"") != NULL || strstr(r.out, "\"IG_BUTTON\"") != NULL) &&
          (strstr(r.out, "\"BOX\"") != NULL || strstr(r.out, "\"IG_BOX\"") != NULL),
          "outline records short.h / IG_* widgets used inside functions");
    cap_free(&r);

    char *argv2[] = { "igni", "outline", "examples/flagship_site/site_studio_ui.h", "--json", NULL };
    cap_t r2 = run_inproc(4, argv2);
    CHECK(r2.rc == 0 && is_valid_json(r2.out), "outline site_studio_ui.h emits valid JSON");
    CHECK(check_outline_entry(r2.out, "examples/flagship_site/site_studio_ui.h",
                              "{\"name\":\"studio_mount_empty_state\",",
                              "studio_mount_empty_state", false),
          "outline exact fn studio_mount_empty_state matches disk span");
    cap_free(&r2);
}

static void test_real_repo_find(void) {
    /* 1. Function symbol definition + call sites + enclosing fn */
    char *argv1[] = { "igni", "find", "ig_wb_mount", "--json", NULL };
    cap_t r1 = run_inproc(4, argv1);
    CHECK(r1.rc == 0 && is_valid_json(r1.out), "find ig_wb_mount valid JSON");
    const char *def_pos = strstr(r1.out, "\"category\":\"definition\",\"kind\":\"function\",\"name\":\"ig_wb_mount\",\"file\":\"src/workbench/wb_mount.h\",");
    const char *ref_pos = strstr(r1.out, "\"category\":\"reference\",\"kind\":\"call\",\"name\":\"ig_wb_mount\",\"file\":\"examples/flagship_site/site_view_studio.h\",");
    int def_s = 0, def_e = 0, ref_l = 0, ref_fs = 0, ref_fe = 0;
    CHECK(def_pos != NULL &&
          json_int_near(def_pos, "start_line", &def_s) &&
          json_int_near(def_pos, "end_line", &def_e) &&
          def_s > 0 && def_e >= def_s &&
          file_line_contains("src/workbench/wb_mount.h", def_s, "ig_wb_mount"),
          "find ig_wb_mount locates exact definition matching disk line");
    CHECK(ref_pos != NULL &&
          strstr(ref_pos, "\"enclosing_fn\":\"studio_mount_right_workbench\"") != NULL &&
          json_int_near(ref_pos, "line", &ref_l) &&
          json_int_near(ref_pos, "enclosing_fn_start", &ref_fs) &&
          json_int_near(ref_pos, "enclosing_fn_end", &ref_fe) &&
          ref_l >= ref_fs && ref_l <= ref_fe &&
          file_line_contains("examples/flagship_site/site_view_studio.h", ref_l, "ig_wb_mount"),
          "find ig_wb_mount locates exact call site + enclosing_fn matching disk line");
    CHECK(def_pos && ref_pos && def_pos < ref_pos, "find prioritizes definitions before references");
    cap_free(&r1);

    /* 2. UI string label + enclosing function line range + enclosing IG_* widget */
    char *argv2[] = { "igni", "find", "Start Demo", "--json", NULL };
    cap_t r2 = run_inproc(4, argv2);
    CHECK(r2.rc == 0 && is_valid_json(r2.out), "find \"Start Demo\" valid JSON");
    const char *lbl_pos = strstr(r2.out, "\"category\":\"ui_label\",\"kind\":\"ui_label\",\"name\":\"Start Demo\",\"file\":\"examples/flagship_site/site_studio_ui.h\",");
    int lbl_l = 0, lbl_fs = 0, lbl_fe = 0;
    CHECK(lbl_pos != NULL &&
          strstr(lbl_pos, "\"enclosing_fn\":\"studio_mount_empty_state\"") != NULL &&
          (strstr(lbl_pos, "\"enclosing_widget\":\"BUTTON\"") != NULL ||
           strstr(lbl_pos, "\"enclosing_widget\":\"IG_BUTTON\"") != NULL) &&
          json_int_near(lbl_pos, "line", &lbl_l) &&
          json_int_near(lbl_pos, "enclosing_fn_start", &lbl_fs) &&
          json_int_near(lbl_pos, "enclosing_fn_end", &lbl_fe) &&
          lbl_l >= lbl_fs && lbl_l <= lbl_fe &&
          file_line_contains("examples/flagship_site/site_studio_ui.h", lbl_l, "Start Demo"),
          "find \"Start Demo\" returns exact disk line, fn span, and widget BUTTON");
    cap_free(&r2);

    /* 3. --limit cap with total_matches */
    char *argv3[] = { "igni", "find", "ig_", "--limit", "5", "--json", NULL };
    cap_t r3 = run_inproc(6, argv3);
    double total_m = 0.0, shown_m = 0.0, lim_m = 0.0;
    CHECK(r3.rc == 0 && is_valid_json(r3.out), "find ig_ --limit 5 valid JSON");
    CHECK(json_get_double(r3.out, "total_matches", &total_m) && total_m > 50.0, "total_matches > 50");
    CHECK(json_get_double(r3.out, "shown", &shown_m) && shown_m == 5.0, "shown == 5");
    CHECK(json_get_double(r3.out, "limit", &lim_m) && lim_m == 5.0, "limit == 5");
    cap_free(&r3);
}

static void test_edge_cases_and_torture(void) {
    char root[] = "/tmp/igni_idx_test_XXXXXX";
    CHECK(mkdtemp(root) != NULL, "mkdtemp succeeds");
    if (!root[0]) return;

    char empty_dir[256], src_path[256], frag_path[256], bin_path[256];
    char site_dir[256], chunks_dir[256], studio_dir[256], bld_dir[256], nm_dir[256];
    char skip1[280], skip2[280], skip3[280], skip4[280];
    snprintf(empty_dir,  sizeof(empty_dir),  "%s/empty", root);
    snprintf(src_path,   sizeof(src_path),   "%s/torture.c", root);
    snprintf(frag_path,  sizeof(frag_path),  "%s/fx.frag", root);
    snprintf(bin_path,   sizeof(bin_path),   "%s/binary.c", root);
    snprintf(site_dir,   sizeof(site_dir),   "%s/site", root);
    snprintf(chunks_dir, sizeof(chunks_dir), "%s/site/chunks", root);
    snprintf(studio_dir, sizeof(studio_dir), "%s/site/studio", root);
    snprintf(bld_dir,    sizeof(bld_dir),    "%s/build", root);
    snprintf(nm_dir,     sizeof(nm_dir),     "%s/node_modules", root);
    snprintf(skip1,      sizeof(skip1),      "%s/skip_chunk.c", chunks_dir);
    snprintf(skip2,      sizeof(skip2),      "%s/skip_studio.c", studio_dir);
    snprintf(skip3,      sizeof(skip3),      "%s/skip_build.c", bld_dir);
    snprintf(skip4,      sizeof(skip4),      "%s/skip_nm.c", nm_dir);
    CHECK(mkdir(empty_dir, 0755) == 0, "mkdir empty_dir");
    CHECK(mkdir(site_dir, 0755) == 0 && mkdir(chunks_dir, 0755) == 0 && mkdir(studio_dir, 0755) == 0 &&
          mkdir(bld_dir, 0755) == 0 && mkdir(nm_dir, 0755) == 0, "mkdir skipped dirs");
    CHECK(write_bytes(skip1, "void s1(void){}\n", 16u) && write_bytes(skip2, "void s2(void){}\n", 16u) &&
          write_bytes(skip3, "void s3(void){}\n", 16u) && write_bytes(skip4, "void s4(void){}\n", 16u),
          "write skipped files");

    /* 1. Torture C11 file: comments/strings/chars with braces, #ifdef split, extern "C", short widgets, routes, shaders */
    const char *torture_c =
        "#ifdef __cplusplus\n"
        "extern \"C\" {\n"
        "#endif\n"
        "#define TRICKY_MACRO(x) do { if (x) { /* { */ } } while (0)\n"
        "/* block comment with { { { unbalanced braces */\n"
        "// line comment with } } } braces\n"
        "typedef struct {\n"
        "    int x;\n"
        "    const char *s;\n"
        "} torture_cfg_t;\n"
        "enum torture_mode {\n"
        "    MODE_A = 0,\n"
        "    MODE_B = 1\n"
        "};\n"
        "static inline const char *\n"
        "torture_build_ui(\n"
        "    int flag)\n"
        "{\n"
        "    const char *tricky = \"escaped \\\" { { } } quote\";\n"
        "    char ch_open = '{';\n"
        "    char ch_close = '}';\n"
        "    ig_router_add(r, \"/custom/path\", mount_cb);\n"
        "    ig_shader_register_custom(ctx, &desc);\n"
        "    CARD(.pad = 1) {\n"
        "        BUTTON(.label = \"Launch Rocket\", .href = \"#/rocket\")\n"
        "    }\n"
        "#ifdef BRANCH_A\n"
        "    if (flag) {\n"
        "#else\n"
        "    if (!flag) {\n"
        "#endif\n"
        "        return tricky;\n"
        "    }\n"
        "    return NULL;\n"
        "}\n"
        "void after_torture(void) { (void)0; }\n"
        "#ifdef __cplusplus\n"
        "}\n"
        "#endif\n";
    CHECK(write_bytes(src_path, torture_c, strlen(torture_c)), "write torture.c");
    const char *frag_src = "void main() { out_color = vec4(1.0); }\n";
    CHECK(write_bytes(frag_path, frag_src, strlen(frag_src)), "write fx.frag");

    /* Outline torture.c */
    char *o_argv[] = { "igni", "outline", src_path, "--json", NULL };
    cap_t ro = run_inproc(4, o_argv);
    CHECK(ro.rc == 0 && is_valid_json(ro.out), "outline torture.c valid JSON");
    CHECK(strstr(ro.out, "{\"kind\":\"struct\",\"name\":\"torture_cfg_t\",\"start_line\":7,\"end_line\":10,\"lines\":4}") != NULL,
          "torture.c struct torture_cfg_t L7..10");
    CHECK(strstr(ro.out, "{\"kind\":\"enum\",\"name\":\"torture_mode\",\"start_line\":11,\"end_line\":14,\"lines\":4}") != NULL,
          "torture.c enum torture_mode L11..14");
    CHECK(strstr(ro.out, "{\"name\":\"torture_build_ui\",\"start_line\":15,\"end_line\":35,\"lines\":21,\"static\":true") != NULL,
          "torture.c multi-line static inline ptr fn L15..35 despite string/char/comment/#ifdef braces");
    CHECK(strstr(ro.out, "{\"name\":\"after_torture\",\"start_line\":36,\"end_line\":36,\"lines\":1,\"static\":false") != NULL,
          "torture.c fn after_torture L36..36 intact after #ifdef + extern C");
    CHECK(strstr(ro.out, "\"CARD\"") != NULL && strstr(ro.out, "\"BUTTON\"") != NULL,
          "torture.c tracks short.h widgets CARD and BUTTON");
    cap_free(&ro);

    /* Map torture dir */
    char *m_argv[] = { "igni", root, "--json", NULL };
    cap_t rm = run_inproc(3, m_argv);
    CHECK(rm.rc == 0 && is_valid_json(rm.out), "map torture dir valid JSON");
    CHECK(strstr(rm.out, "\"route\":\"/custom/path\"") != NULL, "map finds ig_router_add route");
    CHECK(strstr(rm.out, "\"route\":\"#/rocket\"") != NULL, "map finds #/rocket route");
    CHECK(strstr(rm.out, "fx.frag") != NULL, "map finds fx.frag shader");
    CHECK(strstr(rm.out, "ig_shader_register_custom") != NULL, "map finds ig_shader_register_custom call");
    CHECK(strstr(rm.out, "skip_chunk.c") == NULL, "map skips site/chunks");
    CHECK(strstr(rm.out, "skip_studio.c") == NULL, "map skips site/studio");
    CHECK(strstr(rm.out, "skip_build.c") == NULL, "map skips build");
    CHECK(strstr(rm.out, "skip_nm.c") == NULL, "map skips node_modules");
    cap_free(&rm);

    /* Find short-syntax widget label */
    char *f_argv[] = { "igni", "find", "Launch Rocket", root, "--json", NULL };
    cap_t rf = run_inproc(5, f_argv);
    CHECK(rf.rc == 0 && is_valid_json(rf.out), "find Launch Rocket valid JSON");
    CHECK(strstr(rf.out, "\"enclosing_fn\":\"torture_build_ui\",\"enclosing_fn_start\":15,\"enclosing_fn_end\":35,\"enclosing_widget\":\"BUTTON\"") != NULL,
          "find Launch Rocket captures exact enclosing_fn L15..35 & short widget BUTTON");
    cap_free(&rf);

    /* 2. Empty directory */
    char *e_argv[] = { "igni", empty_dir, "--json", NULL };
    cap_t re = run_inproc(3, e_argv);
    double ef = -1.0;
    CHECK(re.rc == 0 && is_valid_json(re.out), "empty dir map exits 0 + valid JSON");
    CHECK(json_get_double(re.out, "files", &ef) && ef == 0.0, "empty dir has files == 0");
    cap_free(&re);

    char *ef_argv[] = { "igni", "find", "nothing", empty_dir, "--json", NULL };
    cap_t ref = run_inproc(5, ef_argv);
    double em = -1.0;
    CHECK(ref.rc == 0 && is_valid_json(ref.out), "empty dir find exits 0 + valid JSON");
    CHECK(json_get_double(ref.out, "total_matches", &em) && em == 0.0, "empty dir find has 0 matches");
    cap_free(&ref);

    /* 3. Non-UTF8 / binary file safety */
    const unsigned char bin_data[] = {
        'v','o','i','d',' ','b','i','n','_','f','n','(','v','o','i','d',')',' ','{','\n',
        ' ',' ','c','o','n','s','t',' ','c','h','a','r',' ','*','s',' ','=',' ','"',
        'B','i','n','L','a','b','e','l', 0xFF, 0xFE, 0x01, 0x00, 0x80, 0xE2, 0x80, 0x94, 'o','k','"',';','\n',
        '}','\n'
    };
    CHECK(write_bytes(bin_path, bin_data, sizeof(bin_data)), "write binary.c");
    char *bo_argv[] = { "igni", "outline", bin_path, "--json", NULL };
    cap_t rbo = run_inproc(4, bo_argv);
    CHECK(rbo.rc == 0 && is_valid_json(rbo.out), "outline binary.c produces valid RFC 8259 UTF-8 JSON");
    CHECK(strstr(rbo.out, "\"name\":\"bin_fn\"") != NULL, "outline binary.c still finds bin_fn");
    cap_free(&rbo);

    char *bf_argv[] = { "igni", "find", "BinLabel", root, "--json", NULL };
    cap_t rbf = run_inproc(5, bf_argv);
    CHECK(rbf.rc == 0 && is_valid_json(rbf.out), "find on non-UTF8/binary file emits valid RFC 8259 JSON");
    CHECK(strstr(rbf.out, "\"enclosing_fn\":\"bin_fn\"") != NULL, "find on binary file identifies enclosing_fn");
    cap_free(&rbf);

    /* 4. Nonexistent paths & CLI errors */
    char *bad1[] = { "igni", "outline", "/tmp/definitely_missing_igni_99999.c", "--json", NULL };
    cap_t rb1 = run_inproc(4, bad1);
    CHECK(rb1.rc == 1, "outline nonexistent file returns 1");
    cap_free(&rb1);

    char *bad2[] = { "igni", "/tmp/definitely_missing_igni_dir_99999", "--json", NULL };
    cap_t rb2 = run_inproc(3, bad2);
    CHECK(rb2.rc == 1, "map nonexistent dir returns 1");
    cap_free(&rb2);

    char *bad3[] = { "igni", "find", "foo", "/tmp/definitely_missing_igni_dir_99999", "--json", NULL };
    cap_t rb3 = run_inproc(5, bad3);
    CHECK(rb3.rc == 1, "find nonexistent dir returns 1");
    cap_free(&rb3);

    char *bad4[] = { "igni", "outline", NULL };
    cap_t rb4 = run_inproc(2, bad4);
    CHECK(rb4.rc == 2, "outline missing arg returns 2");
    cap_free(&rb4);

    char *bad5[] = { "igni", "find", NULL };
    cap_t rb5 = run_inproc(2, bad5);
    CHECK(rb5.rc == 2, "find missing arg returns 2");
    cap_free(&rb5);

    char *help_a[] = { "igni", "--help", NULL };
    cap_t rh = run_inproc(2, help_a);
    CHECK(rh.rc == 0 && strstr(rh.out, "igni index outline") != NULL, "--help prints usage and exits 0");
    cap_free(&rh);

    /* Cleanup temp files */
    unlink(src_path);
    unlink(frag_path);
    unlink(bin_path);
    unlink(skip1); unlink(skip2); unlink(skip3); unlink(skip4);
    rmdir(chunks_dir); rmdir(studio_dir); rmdir(site_dir); rmdir(bld_dir); rmdir(nm_dir);
    rmdir(empty_dir);
    rmdir(root);
}

static void test_cli_binaries(void) {
    if (access("./bin/igni", X_OK) == 0) {
        char *a1[] = { "./bin/igni", "index", "--json", NULL };
        cap_t r1 = run_exec(a1);
        CHECK(r1.rc == 0 && is_valid_json(r1.out), "bin/igni index --json exits 0 + valid JSON");
        cap_free(&r1);

        char *a2[] = { "./bin/igni", "help", "index", NULL };
        cap_t r2 = run_exec(a2);
        CHECK(r2.rc == 0 && strstr(r2.out, "igni index") != NULL, "bin/igni help index exits 0");
        cap_free(&r2);
    }
    if (access("./bin/musl/igni", X_OK) == 0) {
        char *a3[] = { "./bin/musl/igni", "index", "outline", "examples/flagship_site/site_view_studio.h", "--json", NULL };
        cap_t r3 = run_exec(a3);
        CHECK(r3.rc == 0 && is_valid_json(r3.out), "bin/musl/igni index outline exits 0 + valid JSON");
        CHECK(strstr(r3.out, "studio_mount_section") != NULL, "bin/musl/igni outline finds studio_mount_section");
        cap_free(&r3);
    }
}

static void test_static_analysis_queries(void) {
    /* 1. Semantic refs: def, proto, call, field_write vs comments excluded */
    char *r1_av[] = { "igni", "refs", "ig_win_palette_peek", ".", "--json", NULL };
    cap_t r1 = run_inproc(5, r1_av);
    CHECK(r1.rc == 0 && is_valid_json(r1.out), "index refs ig_win_palette_peek valid JSON");
    CHECK(strstr(r1.out, "\"role\":\"def\"") != NULL &&
          strstr(r1.out, "\"role\":\"proto\"") != NULL &&
          strstr(r1.out, "\"role\":\"call\"") != NULL &&
          strstr(r1.out, "wb_reset_guest_overlays") != NULL,
          "index refs classifies def, proto, and callers accurately");
    cap_free(&r1);

    /* 2. Member-only refs (.portal_root) classify field_write & field_read */
    char *r2_av[] = { "igni", "refs", ".portal_root", "src/core", "--json", NULL };
    cap_t r2 = run_inproc(5, r2_av);
    CHECK(r2.rc == 0 && is_valid_json(r2.out), "index refs .portal_root valid JSON");
    CHECK(strstr(r2.out, "\"role\":\"field_write\"") != NULL &&
          strstr(r2.out, "\"role\":\"field_read\"") != NULL,
          "index refs .portal_root distinguishes field_write and field_read");
    cap_free(&r2);

    /* 3. Call graph: callers catches callback registrations + callees resolves defined functions */
    char *cg1_av[] = { "igni", "callers", "pal_key_cap", "src/core", "--json", NULL };
    cap_t cg1 = run_inproc(5, cg1_av);
    CHECK(cg1.rc == 0 && is_valid_json(cg1.out), "index callers pal_key_cap valid JSON");
    CHECK(strstr(cg1.out, "\"caller\":\"ig_palette_create\"") != NULL &&
          strstr(cg1.out, "\"via\":\"callback\"") != NULL,
          "index callers resolves callback registration (ig_node_on -> pal_key_cap)");
    cap_free(&cg1);

    char *cg2_av[] = { "igni", "callees", "pal_key_cap", "src/core", "--json", NULL };
    cap_t cg2 = run_inproc(5, cg2_av);
    CHECK(cg2.rc == 0 && is_valid_json(cg2.out), "index callees pal_key_cap valid JSON");
    CHECK(strstr(cg2.out, "\"callee\":\"ig_palette_open\"") != NULL &&
          strstr(cg2.out, "\"defined\":true") != NULL,
          "index callees lists project-defined callees");
    cap_free(&cg2);

    /* 4. Signal dataflow merges .sig bindings with creates/reads/writes */
    char *sg_av[] = { "igni", "signals", "examples/hello_app", "--json", NULL };
    cap_t sg = run_inproc(4, sg_av);
    CHECK(sg.rc == 0 && is_valid_json(sg.out), "index signals examples/hello_app valid JSON");
    CHECK(strstr(sg.out, "\"signal\":\"s->count\"") != NULL &&
          strstr(sg.out, "\"signal\":\"s->turbo\"") != NULL &&
          strstr(sg.out, "\"signal\":\"s->turbo.sig\"") == NULL,
          "index signals normalizes .sig bindings and tracks count/turbo");
    cap_free(&sg);

    /* 5. Include graph resolves local & system includes transitively */
    char *inc_av[] = { "igni", "includes", "tools/igni_index.c", "--json", NULL };
    cap_t inc = run_inproc(4, inc_av);
    CHECK(inc.rc == 0 && is_valid_json(inc.out), "index includes tools/igni_index.c valid JSON");
    CHECK(strstr(inc.out, "\"include\":\"igni_index_analyze.h\",\"system\":false") != NULL &&
          strstr(inc.out, "\"include\":\"../include/igni/core/ig_version.h\",\"system\":false") != NULL,
          "index includes resolves transitive local headers");
    cap_free(&inc);
}

int main(void) {
    printf("Running test_igni_index...\n");
    test_real_repo_map();
    test_real_repo_outline();
    test_real_repo_find();
    test_edge_cases_and_torture();
    test_static_analysis_queries();
    test_cli_binaries();
    printf("test_igni_index: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
