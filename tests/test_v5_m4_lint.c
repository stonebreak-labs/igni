/*
 * Igni — v0.5.0-M4 Item 26: `igni lint` Anti-Off-Road Rules & Feature-Preserving Modular Split Suite
 *
 * Pure ISO C11 (direct POSIX fork/execvp, zero system()/popen(), zero Python/bash).
 * Covers positive detection, exact fix-hint guidance, `ig-lint-ok:` suppression,
 * clean-code passes, `<igni/short.h>` parity, `src/core/` exemption, and <15ms runtime.
 */
#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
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
    double elapsed_ms;
} proc_out_t;

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

static proc_out_t run_cmd(char *const argv[]) {
    proc_out_t res = { -1, NULL, 0u, 0.0 };
    int pfd[2];
    if (pipe(pfd) != 0) return res;
    double t0 = now_ms();
    pid_t pid = fork();
    if (pid < 0) { close(pfd[0]); close(pfd[1]); return res; }
    if (pid == 0) {
        (void)dup2(pfd[1], STDOUT_FILENO);
        (void)dup2(pfd[1], STDERR_FILENO);
        close(pfd[0]);
        close(pfd[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(pfd[1]);
    size_t cap = 4096u;
    res.out = (char *)malloc(cap);
    if (res.out) {
        res.out[0] = '\0';
        for (;;) {
            if (res.len + 2048u >= cap) {
                cap *= 2u;
                char *nb = (char *)realloc(res.out, cap);
                if (!nb) break;
                res.out = nb;
            }
            ssize_t n = read(pfd[0], res.out + res.len, 2048u);
            if (n <= 0) break;
            res.len += (size_t)n;
            res.out[res.len] = '\0';
        }
    }
    close(pfd[0]);
    int st = 0;
    (void)waitpid(pid, &st, 0);
    res.elapsed_ms = now_ms() - t0;
    res.rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128;
    return res;
}

static void write_file_str(const char *path, const char *content) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return;
    fputs(content, fp);
    fclose(fp);
}

static bool j_val(const char **p, int depth);

static void j_ws(const char **p) {
    while (**p == ' ' || **p == '\t' || **p == '\n' || **p == '\r') (*p)++;
}

static bool j_str(const char **p) {
    if (**p != '"') return false;
    (*p)++;
    while (**p && **p != '"') {
        unsigned char c = (unsigned char)**p;
        if (c < 0x20u) return false;
        if (c == '\\') {
            (*p)++;
            char e = **p;
            if (e == '"' || e == '\\' || e == '/' || e == 'b' || e == 'f' || e == 'n' || e == 'r' || e == 't') (*p)++;
            else return false;
        } else {
            (*p)++;
        }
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
    return true;
}

static bool j_val(const char **p, int depth) {
    if (depth > 32) return false;
    j_ws(p);
    if (**p == '"') return j_str(p);
    if (**p == '{') {
        (*p)++;
        j_ws(p);
        if (**p == '}') { (*p)++; return true; }
        for (;;) {
            j_ws(p);
            if (!j_str(p)) return false;
            j_ws(p);
            if (**p != ':') return false;
            (*p)++;
            if (!j_val(p, depth + 1)) return false;
            j_ws(p);
            if (**p == '}') { (*p)++; return true; }
            if (**p != ',') return false;
            (*p)++;
        }
    }
    if (**p == '[') {
        (*p)++;
        j_ws(p);
        if (**p == ']') { (*p)++; return true; }
        for (;;) {
            if (!j_val(p, depth + 1)) return false;
            j_ws(p);
            if (**p == ']') { (*p)++; return true; }
            if (**p != ',') return false;
            (*p)++;
        }
    }
    if (strncmp(*p, "true", 4) == 0)  { *p += 4; return true; }
    if (strncmp(*p, "false", 5) == 0) { *p += 5; return true; }
    if (strncmp(*p, "null", 4) == 0)  { *p += 4; return true; }
    return j_num(p);
}

static bool is_valid_json(const char *s) {
    if (!s || !s[0]) return false;
    const char *p = s;
    if (!j_val(&p, 0)) return false;
    j_ws(&p);
    return *p == '\0';
}

/* ==================== 1. RAW_BOX_SLIDER ==================== */

static void test_raw_box_slider(const char *igni_bin, int pid) {
    char f_bad[128], f_ok[128], f_clean[128];
    snprintf(f_bad,   sizeof(f_bad),   "/tmp/ig_m4l_slider_bad_%d.c",   pid);
    snprintf(f_ok,    sizeof(f_ok),    "/tmp/ig_m4l_slider_ok_%d.c",    pid);
    snprintf(f_clean, sizeof(f_clean), "/tmp/ig_m4l_slider_clean_%d.c", pid);

    write_file_str(f_bad,
        "#include <igni/short.h>\n"
        "static void on_scrub(ig_ev_t *ev, void *ud) {\n"
        "    ig_rect_t r = ig_node_rect(ev->ctx, ev->target);\n"
        "    float frac = (ev->x - r.x) / r.w;\n"
        "    (void)frac; (void)ud;\n"
        "}\n"
        "static void mount_bad_sliders(ig_ctx_t *ctx, my_rt_t *rt) {\n"
        "    ig_node_t rail = ig_build_box(ctx, &(ig_box_t){ .layout = { .w = ig_pct(100.0f) } });\n"
        "    ig_node_on(ctx, rail, IG_EV_POINTER_DOWN, false, on_scrub, rt);\n"
        "    ig_node_on(ctx, rail, IG_EV_POINTER_MOVE, false, on_scrub, rt);\n"
        "    rt->bar = ig_build_row(ctx, &(ig_row_t){ .w = ig_pct(100.0f) });\n"
        "    ig_node_on(ctx, rt->bar, IG_EV_POINTER_DOWN, false, on_scrub, rt);\n"
        "    ig_node_on(ctx, rt->bar, IG_EV_POINTER_MOVE, false, on_scrub, rt);\n"
        "    BOX(.w = pct(100.0f)) {\n"
        "        ig_node_on(ctx, ig_builder_parent(ctx), IG_EV_POINTER_DOWN, false, on_scrub, rt);\n"
        "        ig_node_on(ctx, ig_builder_parent(ctx), IG_EV_POINTER_MOVE, false, on_scrub, rt);\n"
        "    }\n"
        "}\n");

    char *av_bad[] = { (char *)igni_bin, "lint", "--json", f_bad, NULL };
    proc_out_t r = run_cmd(av_bad);
    CHECK(r.rc == 1 && r.out && is_valid_json(r.out) &&
          strstr(r.out, "\"ok\":false") != NULL &&
          strstr(r.out, "\"errors\":4") != NULL &&
          strstr(r.out, "\"RAW_BOX_SLIDER\"") != NULL &&
          strstr(r.out, "IG_SLIDER_SLIM") != NULL &&
          strstr(r.out, ".on_input") != NULL &&
          strstr(r.out, ".on_commit") != NULL,
          "RAW_BOX_SLIDER: catches manual (ev->x-r.x)/r.w and raw box/row/BOX pointer-drag sliders with idiomatic fix hint");
    if (r.rc != 1 || !r.out || strstr(r.out, "\"errors\":4") == NULL) {
        fprintf(stderr, "RAW_BOX_SLIDER bad out: %s\n", r.out ? r.out : "(null)");
    }
    free(r.out);

    write_file_str(f_ok,
        "#include <igni/short.h>\n"
        "/* ig-lint-ok: genuine custom 2D timeline canvas */\n"
        "static void on_canvas_drag(ig_ev_t *ev, void *ud) {\n"
        "    ig_rect_t r = ig_node_rect(ev->ctx, ev->target);\n"
        "    float frac = (ev->x - r.x) / r.w;\n"
        "    (void)frac; (void)ud;\n"
        "}\n"
        "static void mount_splitter(ig_ctx_t *ctx, void *ud) {\n"
        "    ig_node_t handle = ig_build_box(ctx, &(ig_box_t){ .layout = { .w = ig_rem(0.5f) } });\n"
        "    /* ig-lint-ok: custom pane splitter */\n"
        "    ig_node_on(ctx, handle, IG_EV_POINTER_DOWN, false, on_canvas_drag, ud);\n"
        "    ig_node_on(ctx, handle, IG_EV_POINTER_MOVE, false, on_canvas_drag, ud);\n"
        "}\n");
    char *av_ok[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_ok, NULL };
    r = run_cmd(av_ok);
    CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
          strstr(r.out, "\"ok\":true") != NULL &&
          strstr(r.out, "\"errors\":0") != NULL &&
          strstr(r.out, "\"warnings\":0") != NULL,
          "RAW_BOX_SLIDER: honors /* ig-lint-ok: ... */ on genuine custom canvases/splitters");
    free(r.out);

    write_file_str(f_clean,
        "#include <igni/short.h>\n"
        "static void mount_clean_slider(ig_ctx_t *ctx, ig_sig_t pos, ig_sig_t buf, void *ud) {\n"
        "    SLIDER(.variant = IG_SLIDER_SLIM, .a11y_label = \"Seek\", .value = pos,\n"
        "           .buffered_sig = buf, .on_input = on_in, .on_commit = on_ok, .ud = ud);\n"
        "}\n");
    char *av_clean[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_clean, NULL };
    r = run_cmd(av_clean);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true") != NULL &&
          strstr(r.out, "\"findings\":[]") != NULL,
          "RAW_BOX_SLIDER: idiomatic IG_SLIDER_SLIM passes cleanly with 0 findings");
    free(r.out);

    unlink(f_bad);
    unlink(f_ok);
    unlink(f_clean);
}

/* ==================== 2. VECTOR_RAW_PX_STROKE ==================== */

static void test_vector_raw_px_stroke(const char *igni_bin, int pid) {
    char f_bad[128], f_ok[128], f_clean[128];
    snprintf(f_bad,   sizeof(f_bad),   "/tmp/ig_m4l_vec_bad_%d.c",   pid);
    snprintf(f_ok,    sizeof(f_ok),    "/tmp/ig_m4l_vec_ok_%d.c",    pid);
    snprintf(f_clean, sizeof(f_clean), "/tmp/ig_m4l_vec_clean_%d.c", pid);

    write_file_str(f_bad,
        "static void mount_bad_vec(ig_ctx_t *ctx, ig_node_t v1, ig_node_t v2, ig_path_t p, ig_rgba_t c) {\n"
        "    ig_node_set_vector(ctx, v1, p.cmds, p.count, c, c, 1.5f);\n"
        "    ig_node_set_vector_stroke_mode(ctx, v1, IG_STROKE_RAW_PX);\n"
        "    ig_node_set_vector(ctx, v2, p.cmds, p.count, c, c, 3.5f);\n"
        "    ig_node_set_vector_viewbox(ctx, v2, 24.0f, 24.0f);\n"
        "    vec_cfg_t cfg = { .stroke_space = IG_STROKE_LOCAL_PX };\n"
        "    (void)cfg;\n"
        "}\n");
    char *av_bad[] = { (char *)igni_bin, "lint", "--json", f_bad, NULL };
    proc_out_t r = run_cmd(av_bad);
    CHECK(r.rc == 1 && r.out && is_valid_json(r.out) &&
          strstr(r.out, "\"ok\":false") != NULL &&
          strstr(r.out, "\"errors\":3") != NULL &&
          strstr(r.out, "\"VECTOR_RAW_PX_STROKE\"") != NULL &&
          strstr(r.out, "IG_STROKE_VIEWBOX") != NULL &&
          strstr(r.out, ".on_paint_vec") != NULL,
          "VECTOR_RAW_PX_STROKE: catches IG_STROKE_RAW_PX, IG_STROKE_LOCAL_PX, and >2.5f stroke in 24x24 viewBox");
    if (r.rc != 1 || !r.out || strstr(r.out, "\"errors\":3") == NULL) {
        fprintf(stderr, "VECTOR_RAW_PX_STROKE bad out: %s\n", r.out ? r.out : "(null)");
    }
    free(r.out);

    write_file_str(f_ok,
        "static void mount_sparkline(ig_ctx_t *ctx, ig_node_t v, ig_path_t p, ig_rgba_t c) {\n"
        "    ig_node_set_vector(ctx, v, p.cmds, p.count, c, c, 3.2f); /* ig-lint-ok: bold brand stroke */\n"
        "    ig_node_set_vector_viewbox(ctx, v, 24.0f, 24.0f);\n"
        "    ig_node_set_vector_stroke_mode(ctx, v, IG_STROKE_RAW_PX); /* ig-lint-ok: sparkline hairline */\n"
        "}\n");
    char *av_ok[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_ok, NULL };
    r = run_cmd(av_ok);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"findings\":[]") != NULL,
          "VECTOR_RAW_PX_STROKE: honors /* ig-lint-ok: ... */ suppression");
    free(r.out);

    write_file_str(f_clean,
        "static void mount_clean_vec(ig_ctx_t *ctx, ig_node_t v1, ig_node_t v2, ig_path_t p, ig_rgba_t c) {\n"
        "    ig_node_set_vector(ctx, v1, p.cmds, p.count, c, c, 1.8f);\n"
        "    ig_node_set_vector_viewbox(ctx, v1, 24.0f, 24.0f);\n"
        "    ig_node_set_vector(ctx, v2, p.cmds, p.count, c, c, 3.0f);\n"
        "    ig_node_set_vector_viewbox(ctx, v2, 24.0f, 24.0f);\n"
        "    ig_node_set_vector_stroke_mode(ctx, v2, IG_STROKE_VIEWBOX);\n"
        "}\n");
    char *av_clean[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_clean, NULL };
    r = run_cmd(av_clean);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"findings\":[]") != NULL,
          "VECTOR_RAW_PX_STROKE: <=2.5f viewBox stroke & explicit IG_STROKE_VIEWBOX pass cleanly");
    free(r.out);

    unlink(f_bad);
    unlink(f_ok);
    unlink(f_clean);
}

/* ==================== 3. MANUAL_HOVER_BOILERPLATE ==================== */

static void test_manual_hover_boilerplate(const char *igni_bin, int pid) {
    char f_bad[128], f_ok[128], f_clean[128];
    snprintf(f_bad,   sizeof(f_bad),   "/tmp/ig_m4l_hov_bad_%d.c",   pid);
    snprintf(f_ok,    sizeof(f_ok),    "/tmp/ig_m4l_hov_ok_%d.c",    pid);
    snprintf(f_clean, sizeof(f_clean), "/tmp/ig_m4l_hov_clean_%d.c", pid);

    write_file_str(f_bad,
        "static void mount_manual_pill(ig_ctx_t *ctx, ig_node_t pill, ig_node_t row, void *ud) {\n"
        "    ig_node_on(ctx, pill, IG_EV_POINTER_ENTER, false, on_en, ud);\n"
        "    ig_node_on(ctx, pill, IG_EV_POINTER_LEAVE, false, on_lv, ud);\n"
        "    ig_node_on(ctx, pill, IG_EV_POINTER_DOWN,  false, on_dn, ud);\n"
        "    ig_node_on(ctx, pill, IG_EV_POINTER_UP,    false, on_up, ud);\n"
        "    ig_node_on(ctx, row,  IG_EV_POINTER_ENTER, false, on_en, ud);\n"
        "    ig_node_on(ctx, row,  IG_EV_POINTER_LEAVE, false, on_lv, ud);\n"
        "    ig_node_on(ctx, row,  IG_EV_POINTER_DOWN,  false, on_dn, ud);\n"
        "}\n");
    char *av_bad[] = { (char *)igni_bin, "lint", "--json", f_bad, NULL };
    proc_out_t r = run_cmd(av_bad);
    CHECK(r.rc == 1 && r.out && is_valid_json(r.out) &&
          strstr(r.out, "\"ok\":false") != NULL &&
          strstr(r.out, "\"errors\":2") != NULL &&
          strstr(r.out, "\"MANUAL_HOVER_BOILERPLATE\"") != NULL &&
          strstr(r.out, ".interactive = true") != NULL &&
          strstr(r.out, ".hover_bg_tok") != NULL &&
          strstr(r.out, ".show_on_parent_hover = true") != NULL,
          "MANUAL_HOVER_BOILERPLATE: catches 3- and 4-callback imperative pointer-state boilerplate with declarative fix hint");
    if (r.rc != 1 || !r.out || strstr(r.out, "\"errors\":2") == NULL) {
        fprintf(stderr, "MANUAL_HOVER_BOILERPLATE bad out: %s\n", r.out ? r.out : "(null)");
    }
    free(r.out);

    write_file_str(f_ok,
        "static void mount_custom_hover(ig_ctx_t *ctx, ig_node_t tile, void *ud) {\n"
        "    /* ig-lint-ok: custom pressure-sensitive pad */\n"
        "    ig_node_on(ctx, tile, IG_EV_POINTER_ENTER, false, on_en, ud);\n"
        "    ig_node_on(ctx, tile, IG_EV_POINTER_LEAVE, false, on_lv, ud);\n"
        "    ig_node_on(ctx, tile, IG_EV_POINTER_DOWN,  false, on_dn, ud);\n"
        "    ig_node_on(ctx, tile, IG_EV_POINTER_UP,    false, on_up, ud);\n"
        "}\n");
    char *av_ok[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_ok, NULL };
    r = run_cmd(av_ok);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"findings\":[]") != NULL,
          "MANUAL_HOVER_BOILERPLATE: honors /* ig-lint-ok: ... */ suppression");
    free(r.out);

    write_file_str(f_clean,
        "#include <igni/short.h>\n"
        "static void mount_clean_row(ig_ctx_t *ctx, ig_node_t card, ig_sig_t act, void *ud) {\n"
        "    ROW(.interactive = true, .on_click = on_clk, .hover_bg_tok = IG_TOK_SURFACE_HOVER,\n"
        "        .press_bg_tok = IG_TOK_SURFACE_HIGHEST, .active_sig = act, .ud = ud) {\n"
        "        TEXT(\"Clean Row\");\n"
        "    }\n"
        "    ig_node_on(ctx, card, IG_EV_POINTER_ENTER, false, on_en, ud);\n"
        "    ig_node_on(ctx, card, IG_EV_POINTER_LEAVE, false, on_lv, ud);\n"
        "}\n");
    char *av_clean[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_clean, NULL };
    r = run_cmd(av_clean);
    CHECK(r.rc == 0 && r.out && strstr(r.out, "\"findings\":[]") != NULL,
          "MANUAL_HOVER_BOILERPLATE: declarative interactive row & 2-listener hover highlight pass cleanly");
    free(r.out);

    unlink(f_bad);
    unlink(f_ok);
    unlink(f_clean);
}

/* ==================== 4. COARSE_REACTIVE_SLOT ==================== */

static void test_coarse_reactive_slot(const char *igni_bin, int pid) {
    char f_lines[128], f_widgets[128], f_heavy[128], f_ok[128], f_clean[128];
    snprintf(f_lines,   sizeof(f_lines),   "/tmp/ig_m4l_slot_lines_%d.c",   pid);
    snprintf(f_widgets, sizeof(f_widgets), "/tmp/ig_m4l_slot_widgets_%d.c", pid);
    snprintf(f_heavy,   sizeof(f_heavy),   "/tmp/ig_m4l_slot_heavy_%d.c",   pid);
    snprintf(f_ok,      sizeof(f_ok),      "/tmp/ig_m4l_slot_ok_%d.c",      pid);
    snprintf(f_clean,   sizeof(f_clean),   "/tmp/ig_m4l_slot_clean_%d.c",   pid);

    /* 4a. > 60-line reactive slot callback */
    {
        FILE *fp = fopen(f_lines, "wb");
        if (fp) {
            fputs("static void mount_big_slot(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
                  "    int x = 0;\n", fp);
            for (int i = 0; i < 65; i++) fprintf(fp, "    x += %d;\n", i & 3);
            fputs("    (void)ctx; (void)parent; (void)ud; (void)x;\n"
                  "}\n"
                  "static void mount_app(ig_ctx_t *ctx, ig_sig_t s, void *ud) {\n"
                  "    IG_REACTIVE_SLOT(s, mount_big_slot, ud);\n"
                  "}\n", fp);
            fclose(fp);
        }
        /* Default mode -> warning */
        char *av_def[] = { (char *)igni_bin, "lint", "--json", f_lines, NULL };
        proc_out_t rd = run_cmd(av_def);
        CHECK(rd.rc == 0 && rd.out && is_valid_json(rd.out) &&
              strstr(rd.out, "\"ok\":true") != NULL &&
              strstr(rd.out, "\"warnings\":1") != NULL &&
              strstr(rd.out, "\"severity\":\"warning\"") != NULL &&
              strstr(rd.out, "\"COARSE_REACTIVE_SLOT\"") != NULL,
              "COARSE_REACTIVE_SLOT(>60 lines): emits warning in default mode");
        free(rd.out);

        /* Strict hygiene -> hard error */
        char *av_str[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_lines, NULL };
        proc_out_t rs = run_cmd(av_str);
        CHECK(rs.rc == 1 && rs.out && is_valid_json(rs.out) &&
              strstr(rs.out, "\"ok\":false") != NULL &&
              strstr(rs.out, "\"errors\":1") != NULL &&
              strstr(rs.out, "\"severity\":\"error\"") != NULL &&
              strstr(rs.out, "\"COARSE_REACTIVE_SLOT\"") != NULL &&
              strstr(rs.out, "Mount subtree once and bind fine-grained signals") != NULL &&
              strstr(rs.out, "IG_FOR_SLICE") != NULL,
              "COARSE_REACTIVE_SLOT(>60 lines): fails under --strict-hygiene with exact fine-grained fix hint");
        free(rs.out);
    }

    /* 4b. >= 8 interactive widgets in short REACTIVE_SLOT (<igni/short.h>) */
    write_file_str(f_widgets,
        "#include <igni/short.h>\n"
        "static void mount_many_controls(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
        "    MOUNT(ctx, parent) {\n"
        "        BUTTON(.label = \"A\"); BUTTON(.label = \"B\"); BUTTON(.label = \"C\"); BUTTON(.label = \"D\");\n"
        "        BUTTON(.label = \"E\"); BUTTON(.label = \"F\"); TOGGLE(.label = \"G\"); SLIDER(.a11y_label = \"H\");\n"
        "    }\n"
        "    (void)ud;\n"
        "}\n"
        "static void mount_view(ig_ctx_t *ctx, ig_sig_t s, void *ud) {\n"
        "    REACTIVE_SLOT(s, mount_many_controls, ud);\n"
        "}\n");
    {
        char *av[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_widgets, NULL };
        proc_out_t r = run_cmd(av);
        CHECK(r.rc == 1 && r.out && strstr(r.out, "\"COARSE_REACTIVE_SLOT\"") != NULL &&
              strstr(r.out, "8 interactive widgets") != NULL,
              "COARSE_REACTIVE_SLOT(>=8 widgets): catches heavy control count in short.h REACTIVE_SLOT");
        free(r.out);
    }

    /* 4c. Heavy entire-view widget (IG_SCROLL / IG_SHADER_CANVAS) in short callback */
    write_file_str(f_heavy,
        "static void mount_heavy_view(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
        "    IG_MOUNT(ctx, parent) {\n"
        "        IG_SCROLL(&(ig_scroll_t){ .scroll_y = true }) { IG_TEXT(\"Hi\", NULL); }\n"
        "    }\n"
        "    (void)ud;\n"
        "}\n"
        "static void mount_view(ig_ctx_t *ctx, ig_sig_t s, void *ud) {\n"
        "    IG_REACTIVE_SLOT(s, mount_heavy_view, ud);\n"
        "}\n");
    {
        char *av[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_heavy, NULL };
        proc_out_t r = run_cmd(av);
        CHECK(r.rc == 1 && r.out && strstr(r.out, "\"COARSE_REACTIVE_SLOT\"") != NULL &&
              strstr(r.out, "IG_SCROLL") != NULL,
              "COARSE_REACTIVE_SLOT(heavy view): catches IG_SCROLL mounted inside IG_REACTIVE_SLOT");
        free(r.out);
    }

    /* 4d. Suppression via ig-lint-ok */
    write_file_str(f_ok,
        "/* ig-lint-ok: user-switched isolated heavy preview */\n"
        "static void mount_heavy_ok(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
        "    IG_MOUNT(ctx, parent) {\n"
        "        IG_DATA_GRID(&(ig_data_grid_spec_t){ 0 });\n"
        "    }\n"
        "    (void)ud;\n"
        "}\n"
        "static void mount_view(ig_ctx_t *ctx, ig_sig_t s, void *ud) {\n"
        "    IG_REACTIVE_SLOT(s, mount_heavy_ok, ud);\n"
        "}\n");
    {
        char *av[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_ok, NULL };
        proc_out_t r = run_cmd(av);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"findings\":[]") != NULL,
              "COARSE_REACTIVE_SLOT: honors /* ig-lint-ok: ... */ suppression");
        free(r.out);
    }

    /* 4e. Clean compact slot */
    write_file_str(f_clean,
        "static void mount_compact_badge(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
        "    IG_MOUNT(ctx, parent) {\n"
        "        IG_BADGE(&(ig_badge_t){ .label = \"Live\" });\n"
        "        IG_BUTTON(&(ig_btn_t){ .label = \"Refresh\" });\n"
        "    }\n"
        "    (void)ud;\n"
        "}\n"
        "static void mount_view(ig_ctx_t *ctx, ig_sig_t s, void *ud) {\n"
        "    IG_REACTIVE_SLOT(s, mount_compact_badge, ud);\n"
        "}\n");
    {
        char *av[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_clean, NULL };
        proc_out_t r = run_cmd(av);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"findings\":[]") != NULL,
              "COARSE_REACTIVE_SLOT: compact reactive slot passes cleanly with 0 findings");
        free(r.out);
    }

    unlink(f_lines);
    unlink(f_widgets);
    unlink(f_heavy);
    unlink(f_ok);
    unlink(f_clean);
}

/* ==================== 5. FILE_TOO_LARGE & FUNCTION_TOO_LARGE Modular Split Guidance ==================== */

static void test_modular_split_guidance(const char *igni_bin, int pid) {
    char f_big[128], f_fn[128];
    snprintf(f_big, sizeof(f_big), "/tmp/ig_m4l_bigf_%d.c",  pid);
    snprintf(f_fn,  sizeof(f_fn),  "/tmp/ig_m4l_bigfn_%d.c", pid);

    {
        FILE *fp = fopen(f_big, "wb");
        if (fp) {
            fputs("static const int k_tbl[] = {\n", fp);
            for (int i = 0; i < 1005; i++) fprintf(fp, "    %d,\n", i);
            fputs("};\n", fp);
            fclose(fp);
        }
        char *av[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_big, NULL };
        proc_out_t r = run_cmd(av);
        CHECK(r.rc == 1 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"FILE_TOO_LARGE\"") != NULL &&
              strstr(r.out, "NEVER delete features or controls to shrink line count") != NULL &&
              strstr(r.out, "<app>_<section>.h") != NULL &&
              strstr(r.out, "chunks/<route>.c") != NULL,
              "FILE_TOO_LARGE: emits explicit feature-preserving modular split guidance");
        free(r.out);
    }

    {
        FILE *fp = fopen(f_fn, "wb");
        if (fp) {
            fputs("static int mount_huge_panel(int x) {\n", fp);
            for (int i = 0; i < 225; i++) fprintf(fp, "    x += %d;\n", i & 7);
            fputs("    return x;\n}\n", fp);
            fclose(fp);
        }
        char *av[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_fn, NULL };
        proc_out_t r = run_cmd(av);
        CHECK(r.rc == 1 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"FUNCTION_TOO_LARGE\"") != NULL &&
              strstr(r.out, "NEVER delete features or controls to shrink line count") != NULL &&
              strstr(r.out, "static void mount_<section>(...)") != NULL &&
              strstr(r.out, "<app>_<section>.h") != NULL,
              "FUNCTION_TOO_LARGE: emits explicit feature-preserving modular split guidance");
        free(r.out);
    }

    unlink(f_big);
    unlink(f_fn);
}

/* ==================== 6. SDK Internal Exemption + Zero-FP Repo & Latency Check ==================== */

static void test_internal_exemption_and_speed(const char *igni_bin, int pid) {
    char dir_base[128], dir_src[160], dir_core[192], f_core[224];
    snprintf(dir_base, sizeof(dir_base), "/tmp/ig_m4l_sdk_%d", pid);
    snprintf(dir_src,  sizeof(dir_src),  "%s/src", dir_base);
    snprintf(dir_core, sizeof(dir_core), "%s/core", dir_src);
    snprintf(f_core,   sizeof(f_core),   "%s/ig_comp_custom.c", dir_core);

    (void)mkdir(dir_base, 0755);
    (void)mkdir(dir_src,  0755);
    (void)mkdir(dir_core, 0755);

    write_file_str(f_core,
        "static void sdk_internal(ig_ctx_t *ctx, ig_node_t v, ig_ev_t *ev, void *ud) {\n"
        "    ig_node_t rail = ig_build_box(ctx, NULL);\n"
        "    ig_node_on(ctx, rail, IG_EV_POINTER_ENTER, false, on_e, ud);\n"
        "    ig_node_on(ctx, rail, IG_EV_POINTER_LEAVE, false, on_l, ud);\n"
        "    ig_node_on(ctx, rail, IG_EV_POINTER_DOWN,  false, on_d, ud);\n"
        "    ig_node_on(ctx, rail, IG_EV_POINTER_MOVE,  false, on_m, ud);\n"
        "    ig_node_set_vector_stroke_mode(ctx, v, IG_STROKE_RAW_PX);\n"
        "    ig_rect_t r = ig_node_rect(ctx, rail);\n"
        "    float f = (ev->x - r.x) / r.w;\n"
        "    (void)f;\n"
        "}\n");

    char *av_core[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_core, NULL };
    proc_out_t rc = run_cmd(av_core);
    CHECK(rc.rc == 0 && rc.out && strstr(rc.out, "\"findings\":[]") != NULL,
          "SDK internals (src/core/) remain exempt from app-level anti-off-road rules");
    free(rc.out);

    unlink(f_core);
    rmdir(dir_core);
    rmdir(dir_src);
    rmdir(dir_base);

    /* Fast real-app check: hello_app + notes + sysmon + flagship main + peer_table */
    char *av_repo[] = {
        (char *)igni_bin, "lint", "--strict-hygiene", "--json",
        "examples/hello_app/main.c",
        "examples/notes/main.c",
        "examples/sysmon/main.c",
        "examples/flagship_site/main.c",
        "examples/flagship_site/site_widget_peer_table.h",
        NULL
    };
    proc_out_t rr = run_cmd(av_repo);
    CHECK(rr.rc == 0 && rr.out && is_valid_json(rr.out) &&
          strstr(rr.out, "\"ok\":true") != NULL &&
          strstr(rr.out, "\"errors\":0") != NULL &&
          strstr(rr.out, "\"warnings\":0") != NULL,
          "Zero false positives across hello_app, notes, sysmon, flagship main & site_widget_peer_table");
    CHECK(rr.elapsed_ms < 50.0,
          "igni lint runs fast (< 50 ms including fork/exec across 5 real app files)");
    printf("  [%s] 5-file strict-hygiene lint elapsed: %.2f ms\n", igni_bin, rr.elapsed_ms);
    free(rr.out);
}

/* ==================== 7. Adversarial Review Regressions ==================== */

static void test_adversarial_regressions(const char *igni_bin, int pid) {
    char f_cv[128], f_sc[128], f_col[128], f_fs[128], f_hdr[128];
    char dir_mf[128], f_mf_c[160], f_mf_h[160];
    snprintf(f_cv,   sizeof(f_cv),   "/tmp/ig_m4l_adv_canvas_%d.c", pid);
    snprintf(f_sc,   sizeof(f_sc),   "/tmp/ig_m4l_adv_scope_%d.c",  pid);
    snprintf(f_col,  sizeof(f_col),  "/tmp/ig_m4l_adv_col_%d.c",    pid);
    snprintf(f_fs,   sizeof(f_fs),   "/tmp/ig_m4l_adv_fscope_%d.c", pid);
    snprintf(f_hdr,  sizeof(f_hdr),  "/tmp/ig_m4l_adv_split_%d.h",  pid);
    snprintf(dir_mf, sizeof(dir_mf), "/tmp/ig_m4l_adv_mf_%d",       pid);
    snprintf(f_mf_c, sizeof(f_mf_c), "%s/main.c",                   dir_mf);
    snprintf(f_mf_h, sizeof(f_mf_h), "%s/section.h",                dir_mf);

    /* 7a. Zero-FP on IG_CANVAS_2D .on_hit / .on_pointer / .on_paint & non-event helpers */
    write_file_str(f_cv,
        "#include <igni/short.h>\n"
        "static float helper_norm(const pt_t *pt, ig_rect_t r) {\n"
        "    return (pt->x - r.x) / r.w;\n"
        "}\n"
        "static void on_paint(ig_ctx_t *ctx, ig_painter_t *p, ig_rect_t r, void *ud) {\n"
        "    float fx = (p->x - r.x) / r.w;\n"
        "    (void)ctx; (void)fx; (void)ud;\n"
        "}\n"
        "static void on_hit_sig(ig_ctx_t *ctx, uint64_t hit_id, ig_ev_t *ev, void *ud) {\n"
        "    ig_rect_t r = ig_node_rect(ctx, ev->target);\n"
        "    float fx = (ev->x - r.x) / r.w;\n"
        "    float fy = ev->local_y / r.h;\n"
        "    (void)hit_id; (void)fx; (void)fy; (void)ud;\n"
        "}\n"
        "static void on_canvas_ptr(ig_ev_t *ev, void *ud) {\n"
        "    ig_rect_t r = ig_node_rect(ev->ctx, ev->target);\n"
        "    float fx = (ev->x - r.x) / r.w;\n"
        "    (void)fx; (void)ud;\n"
        "}\n"
        "static void on_short_ptr(ig_ev_t *ev, void *ud) {\n"
        "    ig_rect_t r = ig_node_rect(ev->ctx, ev->target);\n"
        "    float fy = (ev->y - r.y) / r.h;\n"
        "    (void)fy; (void)ud;\n"
        "}\n"
        "static void mount_canvases(ig_ctx_t *ctx, void *ud) {\n"
        "    IG_CANVAS_2D(&(ig_canvas_2d_t){ .on_paint = on_paint, .on_hit = on_hit_sig,\n"
        "                                    .on_pointer = on_canvas_ptr, .ud = ud });\n"
        "    CANVAS_2D(.on_paint = on_paint, .on_pointer = &on_short_ptr, .ud = ud);\n"
        "}\n");
    {
        char *av[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_cv, NULL };
        proc_out_t r = run_cmd(av);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"findings\":[]") != NULL,
              "Adv #1: IG_CANVAS_2D .on_hit/.on_pointer/.on_paint & non-event helpers produce 0 FP");
        if (r.rc != 0) fprintf(stderr, "Adv #1 out: %s\n", r.out ? r.out : "(null)");
        free(r.out);
    }

    /* 7b. Accurate container-scope stack & ig_builder_last() tracking */
    write_file_str(f_sc,
        "static void mount_nested_clean(ig_ctx_t *ctx, void *ud) {\n"
        "    IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f) } }) {\n"
        "        IG_CANVAS_2D(&(ig_canvas_2d_t){ .a11y_label = \"Graph\" });\n"
        "        ig_node_on(ctx, ig_builder_last(ctx), IG_EV_POINTER_DOWN, false, on_d, ud);\n"
        "        ig_node_on(ctx, ig_builder_last(ctx), IG_EV_POINTER_MOVE, false, on_m, ud);\n"
        "        IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){ .decorative = true });\n"
        "        ig_node_t sh = ig_builder_last(ctx);\n"
        "        ig_node_on(ctx, sh, IG_EV_POINTER_DOWN, false, on_d, ud);\n"
        "        ig_node_on(ctx, sh, IG_EV_POINTER_MOVE, false, on_m, ud);\n"
        "        IG_CARD(&(ig_card_t){ .title = \"Card\" }) {\n"
        "            ig_node_on(ctx, ig_builder_parent(ctx), IG_EV_POINTER_DOWN, false, on_d, ud);\n"
        "            ig_node_on(ctx, ig_builder_parent(ctx), IG_EV_POINTER_MOVE, false, on_m, ud);\n"
        "        }\n"
        "    }\n"
        "}\n"
        "static void mount_last_raw_bad(ig_ctx_t *ctx, void *ud) {\n"
        "    IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f) } }) {\n"
        "        ig_node_on(ctx, ig_builder_last(ctx), IG_EV_POINTER_DOWN, false, on_d, ud);\n"
        "        ig_node_on(ctx, ig_builder_last(ctx), IG_EV_POINTER_MOVE, false, on_m, ud);\n"
        "    }\n"
        "}\n");
    {
        char *av[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_sc, NULL };
        proc_out_t r = run_cmd(av);
        CHECK(r.rc == 1 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"errors\":1") != NULL &&
              strstr(r.out, "\"RAW_BOX_SLIDER\"") != NULL,
              "Adv #2: IG_BOX{IG_CANVAS_2D;last} & IG_BOX{IG_CARD{parent}} = 0 FP; IG_BOX{last} = 1 error");
        if (r.rc != 1 || !r.out || strstr(r.out, "\"errors\":1") == NULL) {
            fprintf(stderr, "Adv #2 out: %s\n", r.out ? r.out : "(null)");
        }
        free(r.out);
    }

    /* 7c. IG_COL / COL / ig_build_col vertical slider + indexed array rt->bars[i] */
    write_file_str(f_col,
        "#include <igni/short.h>\n"
        "static void mount_col_and_arr(ig_ctx_t *ctx, my_rt_t *rt, int i) {\n"
        "    rt->bars[i] = ig_build_box(ctx, &(ig_box_t){ .layout = { .w = ig_pct(100.0f) } });\n"
        "    ig_node_on(ctx, rt->bars[i], IG_EV_POINTER_DOWN, false, on_d, rt);\n"
        "    ig_node_on(ctx, rt->bars[i], IG_EV_POINTER_MOVE, false, on_m, rt);\n"
        "    rt->cols[i] = ig_build_col(ctx, &(ig_col_t){ .h = ig_pct(100.0f) });\n"
        "    ig_node_on(ctx, rt->cols[i], IG_EV_POINTER_DOWN, false, on_d, rt);\n"
        "    ig_node_on(ctx, rt->cols[i], IG_EV_POINTER_MOVE, false, on_m, rt);\n"
        "    IG_COL(&(ig_col_t){ .h = ig_pct(100.0f) }) {\n"
        "        ig_node_on(ctx, ig_builder_parent(ctx), IG_EV_POINTER_DOWN, false, on_d, rt);\n"
        "        ig_node_on(ctx, ig_builder_parent(ctx), IG_EV_POINTER_MOVE, false, on_m, rt);\n"
        "    }\n"
        "    COL(.h = pct(100.0f)) {\n"
        "        ig_node_on(ctx, ig_builder_parent(ctx), IG_EV_POINTER_DOWN, false, on_d, rt);\n"
        "        ig_node_on(ctx, ig_builder_parent(ctx), IG_EV_POINTER_MOVE, false, on_m, rt);\n"
        "    }\n"
        "}\n");
    {
        char *av[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_col, NULL };
        proc_out_t r = run_cmd(av);
        CHECK(r.rc == 1 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"errors\":4") != NULL &&
              strstr(r.out, "\"RAW_BOX_SLIDER\"") != NULL,
              "Adv #4: catches rt->bars[i], rt->cols[i], IG_COL, and COL vertical slider evasions");
        if (r.rc != 1 || !r.out || strstr(r.out, "\"errors\":4") == NULL) {
            fprintf(stderr, "Adv #4 out: %s\n", r.out ? r.out : "(null)");
        }
        free(r.out);
    }

    /* 7d. File-scope IG_STROKE_RAW_PX / IG_STROKE_LOCAL_PX + &cb in IG_REACTIVE_SLOT */
    write_file_str(f_fs,
        "#include <igni/short.h>\n"
        "static const vec_cfg_t k_bad_a = { .mode = IG_STROKE_RAW_PX };\n"
        "static const vec_cfg_t k_bad_b = { .mode = IG_STROKE_LOCAL_PX };\n"
        "static const vec_cfg_t k_ok_c  = { .mode = IG_STROKE_RAW_PX }; /* ig-lint-ok: custom hairline */\n"
        "static void mount_heavy_amp(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
        "    MOUNT(ctx, parent) {\n"
        "        SCROLL(.scroll_y = true) { TEXT(\"Body\"); }\n"
        "    }\n"
        "    (void)ud;\n"
        "}\n"
        "static void mount_amp_caller(ig_ctx_t *ctx, ig_sig_t s, void *ud) {\n"
        "    IG_REACTIVE_SLOT(s, &mount_heavy_amp, ud);\n"
        "    (void)k_bad_a; (void)k_bad_b; (void)k_ok_c;\n"
        "}\n");
    {
        char *av[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_fs, NULL };
        proc_out_t r = run_cmd(av);
        CHECK(r.rc == 1 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"errors\":3") != NULL &&
              strstr(r.out, "\"VECTOR_RAW_PX_STROKE\"") != NULL &&
              strstr(r.out, "\"COARSE_REACTIVE_SLOT\"") != NULL,
              "Adv #5: catches file-scope IG_STROKE_RAW_PX/LOCAL_PX (honoring ig-lint-ok) & &cb in IG_REACTIVE_SLOT");
        if (r.rc != 1 || !r.out || strstr(r.out, "\"errors\":3") == NULL) {
            fprintf(stderr, "Adv #5 out: %s\n", r.out ? r.out : "(null)");
        }
        free(r.out);
    }

    /* 7e. Split .h short-macro auto-detection (standalone) & multi-file propagation */
    write_file_str(f_hdr,
        "static void mount_heavy_hdr(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
        "    MOUNT(ctx, parent) {\n"
        "        SCROLL(.scroll_y = true) { TEXT(\"Split\"); }\n"
        "    }\n"
        "    (void)ud;\n"
        "}\n"
        "static void mount_split_hdr(ig_ctx_t *ctx, ig_sig_t s, void *ud) {\n"
        "    BOX(.w = pct(100.0f)) {\n"
        "        ig_node_on(ctx, ig_builder_parent(ctx), IG_EV_POINTER_DOWN, false, on_d, ud);\n"
        "        ig_node_on(ctx, ig_builder_parent(ctx), IG_EV_POINTER_MOVE, false, on_m, ud);\n"
        "    }\n"
        "    REACTIVE_SLOT(s, &mount_heavy_hdr, ud);\n"
        "}\n");
    {
        char *av[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_hdr, NULL };
        proc_out_t r = run_cmd(av);
        CHECK(r.rc == 1 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"errors\":2") != NULL &&
              strstr(r.out, "\"RAW_BOX_SLIDER\"") != NULL &&
              strstr(r.out, "\"COARSE_REACTIVE_SLOT\"") != NULL,
              "Adv #3a: standalone split .h auto-enables short-macro detection without #include <igni/short.h>");
        if (r.rc != 1 || !r.out || strstr(r.out, "\"errors\":2") == NULL) {
            fprintf(stderr, "Adv #3a out: %s\n", r.out ? r.out : "(null)");
        }
        free(r.out);
    }

    (void)mkdir(dir_mf, 0755);
    write_file_str(f_mf_c,
        "#include <igni/short.h>\n"
        "#include \"section.h\"\n"
        "static void app_entry(ig_ctx_t *ctx, ig_sig_t s) { mount_sec(ctx, s); }\n");
    write_file_str(f_mf_h,
        "static void mount_sec(ig_ctx_t *ctx, ig_sig_t s) {\n"
        "    TEXT_BIND(s);\n"
        "    ig_len_t bad_w = px(40.0f);\n"
        "    (void)ctx; (void)bad_w;\n"
        "}\n");
    {
        /* Pass section.h BEFORE main.c to verify order-independent multi-file propagation */
        char *av[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_mf_h, f_mf_c, NULL };
        proc_out_t r = run_cmd(av);
        CHECK(r.rc == 1 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"errors\":2") != NULL &&
              strstr(r.out, "\"DYNAMIC_TEXT_UNBOUNDED\"") != NULL &&
              strstr(r.out, "\"RAW_FIXED_PX\"") != NULL,
              "Adv #3b: multi-file lint propagates <igni/short.h> from main.c to sibling section.h regardless of arg order");
        if (r.rc != 1 || !r.out || strstr(r.out, "\"errors\":2") == NULL) {
            fprintf(stderr, "Adv #3b out: %s\n", r.out ? r.out : "(null)");
        }
        free(r.out);
    }

    unlink(f_cv);
    unlink(f_sc);
    unlink(f_col);
    unlink(f_fs);
    unlink(f_hdr);
    unlink(f_mf_c);
    unlink(f_mf_h);
    rmdir(dir_mf);
}

int main(void) {
    const char *bins[2] = { "./bin/igni", "./bin/musl/igni" };
    int pid = (int)getpid();
    int tested_bins = 0;

    for (int i = 0; i < 2; i++) {
        if (access(bins[i], X_OK) != 0) {
            if (i == 0) {
                fprintf(stderr, "FAIL: %s not executable\n", bins[i]);
                g_fail++;
            }
            continue;
        }
        tested_bins++;
        test_raw_box_slider(bins[i], pid * 10 + i);
        test_vector_raw_px_stroke(bins[i], pid * 10 + i);
        test_manual_hover_boilerplate(bins[i], pid * 10 + i);
        test_coarse_reactive_slot(bins[i], pid * 10 + i);
        test_modular_split_guidance(bins[i], pid * 10 + i);
        test_internal_exemption_and_speed(bins[i], pid * 10 + i);
        test_adversarial_regressions(bins[i], pid * 10 + i);
    }

    CHECK(tested_bins >= 1, "at least bin/igni executed full v5-m4-lint suite");
    printf("test_v5_m4_lint: %d/%d assertions passed across %d CLI binaries (failures=%d)\n",
           g_pass, g_pass + g_fail, tested_bins, g_fail);
    return g_fail == 0 ? 0 : 1;
}
