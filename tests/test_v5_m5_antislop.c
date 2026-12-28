/*
 * tests/test_v5_m5_antislop.c — Pure-C11 Verification Suite for v0.5.0-M5 Items 37 & 38
 *
 * Direct POSIX fork/execv (zero Python, zero /bin/sh, zero system()).
 * Verifies:
 *   1. COARSE_REACTIVE_SLOT 2-3 hop call-graph + interactive loop detection (+ suppression & clean pass)
 *   2. DEMO_BRANCH_BYPASS detection (+ suppression & single-codepath ig_channel_t clean pass)
 *   3. UNDEBOUNCED_INPUT_RPC 1-2 hop detection (+ .debounce_ms clean pass)
 *   4. `igni shader check` SH011 detection (direct, reversed, 1-step var, --strict, sh-lint-ok, clean)
 *   5. `igni check` chaos gate catches MENU_TOGGLE_FLICKER, MENU_ORPHANED_ON_TICK,
 *      DUPLICATE_TOAST, STALE_TOAST_ON_REMOUNT, and SHADER_TEMPORAL_JITTER
 *   6. Clean production app using ig_action_t + ig_channel_t replay/chaos + ig_smooth.h
 *      + ig_context_menu_open_at_node + .debounce_ms passes lint, shader check, AND igni check!
 */
#define _POSIX_C_SOURCE 200809L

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
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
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
static bool j_val(const char **p, int d);
static bool j_str(const char **p) {
    if (**p != '"') return false;
    (*p)++;
    while (**p && **p != '"') {
        unsigned char c = (unsigned char)**p;
        if (c < 0x20u) return false;
        if (c == '\\') {
            (*p)++;
            if (!**p) return false;
            if (**p == 'u') {
                for (int i = 0; i < 4; i++) { (*p)++; if (!isxdigit((unsigned char)**p)) return false; }
            } else if (!strchr("\"\\/bfnrt", **p)) return false;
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
    if (**p == '.') { (*p)++; if (!isdigit((unsigned char)**p)) return false; while (isdigit((unsigned char)**p)) (*p)++; }
    if (**p == 'e' || **p == 'E') {
        (*p)++; if (**p == '+' || **p == '-') (*p)++;
        if (!isdigit((unsigned char)**p)) return false;
        while (isdigit((unsigned char)**p)) (*p)++;
    }
    return true;
}
static bool j_val(const char **p, int d) {
    if (d > 32) return false;
    j_ws(p);
    if (**p == '"') return j_str(p);
    if (**p == '{') {
        (*p)++; j_ws(p);
        if (**p == '}') { (*p)++; return true; }
        for (;;) {
            j_ws(p); if (!j_str(p)) return false;
            j_ws(p); if (**p != ':') return false;
            (*p)++; if (!j_val(p, d + 1)) return false;
            j_ws(p); if (**p == '}') { (*p)++; return true; }
            if (**p != ',') return false;
            (*p)++;
        }
    }
    if (**p == '[') {
        (*p)++; j_ws(p);
        if (**p == ']') { (*p)++; return true; }
        for (;;) {
            if (!j_val(p, d + 1)) return false;
            j_ws(p); if (**p == ']') { (*p)++; return true; }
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

/* ==================== Direct POSIX Process & Temp Helpers ==================== */

static bool write_text(const char *path, const char *content) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return false;
    size_t len = strlen(content);
    bool ok = (fwrite(content, 1u, len, fp) == len);
    return (fclose(fp) == 0) && ok;
}

static int run_exec(char *const argv[], char **out_buf) {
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
        if (r > 0 && buf) {
            while (len + (size_t)r + 1u >= cap) {
                char *nb = (char *)realloc(buf, (cap *= 2u));
                if (!nb) { free(buf); buf = NULL; break; }
                buf = nb;
            }
            if (buf) { memcpy(buf + len, tmp, (size_t)r); len += (size_t)r; buf[len] = '\0'; }
        } else if (r == 0 || (r < 0 && errno != EINTR)) {
            break;
        }
    }
    close(pfd[0]);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    if (out_buf) *out_buf = buf;
    else free(buf);
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128;
}

static bool build_app(const char *dir, const char *bin_out) {
    char *av[] = { "./bin/igni", "build", (char *)dir, "--sdk", ".", "--out", (char *)bin_out, "--force", "--json", NULL };
    char *out = NULL;
    int rc = run_exec(av, &out);
    bool ok = (rc == 0 && out && strstr(out, "\"ok\":true") != NULL);
    if (!ok && out) fprintf(stderr, "build_app(%s) failed: %s\n", dir, out);
    free(out);
    return ok;
}

/* ==================== 1. Deep Multi-Hop COARSE_REACTIVE_SLOT ==================== */

static void test_lint_coarse_slot_multihop(const char *igni_bin, int pid) {
    char f_bad1[128], f_bad2[128], f_ok[128], f_clean[128];
    snprintf(f_bad1,  sizeof(f_bad1),  "/tmp/ig_m5_slot_2hop_%d.c",  pid);
    snprintf(f_bad2,  sizeof(f_bad2),  "/tmp/ig_m5_slot_row_%d.c",   pid);
    snprintf(f_ok,    sizeof(f_ok),    "/tmp/ig_m5_slot_ok_%d.c",    pid);
    snprintf(f_clean, sizeof(f_clean), "/tmp/ig_m5_slot_clean_%d.c", pid);

    /* 2-hop helper hiding a for-loop mounting IG_BUTTON */
    write_text(f_bad1,
        "#include <igni/short.h>\n"
        "static void mount_leaf_loop(ig_ctx_t *ctx, int n) {\n"
        "    for (int i = 0; i < n; i++) {\n"
        "        BUTTON(.label = \"Play\", .on_click = on_play);\n"
        "    }\n"
        "}\n"
        "static void mount_mid_section(ig_ctx_t *ctx, int n) {\n"
        "    mount_leaf_loop(ctx, n);\n"
        "}\n"
        "static void mount_slot_cb(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
        "    (void)ud;\n"
        "    MOUNT(ctx, parent) { mount_mid_section(ctx, 4); }\n"
        "}\n"
        "static void mount_app(ig_ctx_t *ctx, ig_sig_t s, void *ud) {\n"
        "    REACTIVE_SLOT(s, mount_slot_cb, ud);\n"
        "}\n");

    char *av1[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_bad1, NULL };
    char *out = NULL;
    int rc = run_exec(av1, &out);
    CHECK(rc == 1 && out && is_valid_json(out) &&
          strstr(out, "\"COARSE_REACTIVE_SLOT\"") != NULL &&
          strstr(out, "mount_leaf_loop") != NULL &&
          strstr(out, "hop 2") != NULL,
          "COARSE_REACTIVE_SLOT catches interactive loop hidden 2 helper hops deep");
    free(out);

    /* Loop calling helper with ROW(.interactive = true) + ig_context_menu_open */
    write_text(f_bad2,
        "#include <igni/short.h>\n"
        "static void mount_track_row(ig_ctx_t *ctx) {\n"
        "    BOX(.dir = IG_DIR_ROW, .interactive = true, .on_click = on_row) { TEXT(\"Track\"); }\n"
        "}\n"
        "static void mount_list_slot(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
        "    (void)ud;\n"
        "    MOUNT(ctx, parent) {\n"
        "        for (int i = 0; i < 6; i++) mount_track_row(ctx);\n"
        "    }\n"
        "}\n"
        "static void mount_app(ig_ctx_t *ctx, ig_sig_t s, void *ud) {\n"
        "    IG_REACTIVE_SLOT(s, mount_list_slot, ud);\n"
        "}\n");

    char *av2[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_bad2, NULL };
    rc = run_exec(av2, &out);
    CHECK(rc == 1 && out && is_valid_json(out) &&
          strstr(out, "\"COARSE_REACTIVE_SLOT\"") != NULL &&
          strstr(out, "mount_track_row") != NULL,
          "COARSE_REACTIVE_SLOT propagates loop context into helper mounting ROW(.interactive = true)");
    free(out);

    /* Suppressed static non-streaming slot */
    write_text(f_ok,
        "#include <igni/short.h>\n"
        "static void mount_presets(ig_ctx_t *ctx) {\n"
        "    for (int i = 0; i < 3; i++) BUTTON(.label = \"Preset\");\n"
        "}\n"
        "/* ig-lint-ok: static non-streaming preset switcher */\n"
        "static void mount_slot_ok(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
        "    (void)ud;\n"
        "    MOUNT(ctx, parent) { mount_presets(ctx); }\n"
        "}\n"
        "static void mount_app(ig_ctx_t *ctx, ig_sig_t s, void *ud) {\n"
        "    REACTIVE_SLOT(s, mount_slot_ok, ud);\n"
        "}\n");
    char *av_ok[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_ok, NULL };
    rc = run_exec(av_ok, &out);
    CHECK(rc == 0 && out && strstr(out, "\"findings\":[]") != NULL,
          "COARSE_REACTIVE_SLOT honors /* ig-lint-ok: ... */ on static non-streaming slots");
    free(out);

    /* Clean retained IG_FOR_SLICE + compact label slot */
    write_text(f_clean,
        "#include <igni/short.h>\n"
        "static void mount_status_badge(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
        "    (void)ud;\n"
        "    MOUNT(ctx, parent) { BADGE(\"Synced\", .tone = IG_TONE_SUCCESS); }\n"
        "}\n"
        "static void mount_app(ig_ctx_t *ctx, ig_sig_t s, void *ud) {\n"
        "    REACTIVE_SLOT(s, mount_status_badge, ud);\n"
        "}\n");
    char *av_cl[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_clean, NULL };
    rc = run_exec(av_cl, &out);
    CHECK(rc == 0 && out && strstr(out, "\"findings\":[]") != NULL,
          "COARSE_REACTIVE_SLOT passes clean compact badge slot with 0 findings");
    free(out);

    /* Mutually exclusive if/else if/else branches (4-5 controls each, sum 13, max 5 -> clean!) */
    char f_br[128];
    snprintf(f_br, sizeof(f_br), "/tmp/ig_m5_slot_branch_%d.c", pid);
    write_text(f_br,
        "#include <igni/short.h>\n"
        "static void mount_b1(ig_ctx_t *ctx) { BUTTON(.label=\"A\"); BUTTON(.label=\"B\"); BUTTON(.label=\"C\"); BUTTON(.label=\"D\"); BUTTON(.label=\"E\"); }\n"
        "static void mount_b2(ig_ctx_t *ctx) { BUTTON(.label=\"F\"); BUTTON(.label=\"G\"); BUTTON(.label=\"H\"); BUTTON(.label=\"I\"); }\n"
        "static void mount_b3(ig_ctx_t *ctx) { BUTTON(.label=\"J\"); BUTTON(.label=\"K\"); BUTTON(.label=\"L\"); BUTTON(.label=\"M\"); }\n"
        "static void mount_branch_slot(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
        "    int k = *(int *)ud;\n"
        "    MOUNT(ctx, parent) {\n"
        "        if (k == 1) mount_b1(ctx);\n"
        "        else if (k == 2) mount_b2(ctx);\n"
        "        else mount_b3(ctx);\n"
        "    }\n"
        "}\n"
        "static void mount_app(ig_ctx_t *ctx, ig_sig_t s, void *ud) { REACTIVE_SLOT(s, mount_branch_slot, ud); }\n");
    char *av_br[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_br, NULL };
    rc = run_exec(av_br, &out);
    CHECK(rc == 0 && out && strstr(out, "\"findings\":[]") != NULL,
          "COARSE_REACTIVE_SLOT takes max across mutually-exclusive if/else-if/else branches");
    free(out);

    unlink(f_bad1); unlink(f_bad2); unlink(f_ok); unlink(f_clean); unlink(f_br);
}

/* ==================== 2. DEMO_BRANCH_BYPASS ==================== */

static void test_lint_demo_branch_bypass(const char *igni_bin, int pid) {
    char f_bad[128], f_ok[128], f_clean[128];
    snprintf(f_bad,   sizeof(f_bad),   "/tmp/ig_m5_demo_bad_%d.c",   pid);
    snprintf(f_ok,    sizeof(f_ok),    "/tmp/ig_m5_demo_ok_%d.c",    pid);
    snprintf(f_clean, sizeof(f_clean), "/tmp/ig_m5_demo_clean_%d.c", pid);

    write_text(f_bad,
        "static void on_play(my_st_t *s, bool is_demo) {\n"
        "    if (s->demo_mode) { s->playing = true; return; }\n"
        "    if (is_demo) return;\n"
        "    int ms = s->demo_mode ? 0 : 250;\n"
        "    (void)ms;\n"
        "}\n");
    char *av_b[] = { (char *)igni_bin, "lint", "--json", f_bad, NULL };
    char *out = NULL;
    int rc = run_exec(av_b, &out);
    CHECK(rc == 1 && out && is_valid_json(out) &&
          strstr(out, "\"DEMO_BRANCH_BYPASS\"") != NULL &&
          strstr(out, "\"errors\":3") != NULL &&
          strstr(out, "ig_channel_posix_connect_or_replay") != NULL &&
          strstr(out, "ig_channel_attach_replay_mem") != NULL,
          "DEMO_BRANCH_BYPASS catches if(s->demo_mode), if(is_demo), and ternary s->demo_mode");
    free(out);

    write_text(f_ok,
        "static void on_play(my_st_t *s) {\n"
        "    if (s->demo_mode) return; /* ig-lint-ok: external legacy CLI flag */\n"
        "}\n");
    char *av_o[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_ok, NULL };
    rc = run_exec(av_o, &out);
    CHECK(rc == 0 && out && strstr(out, "\"findings\":[]") != NULL,
          "DEMO_BRANCH_BYPASS honors /* ig-lint-ok: ... */");
    free(out);

    write_text(f_clean,
        "static void connect_backend(ig_channel_t *ch, const char *sock, const char *trace) {\n"
        "    ig_chaos_cfg_t cfg = { .enabled = true, .latency_min_ms = 250u, .latency_max_ms = 400u };\n"
        "    ig_channel_posix_connect_or_replay(ch, sock, trace, strlen(trace), &cfg);\n"
        "}\n");
    char *av_c[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_clean, NULL };
    rc = run_exec(av_c, &out);
    CHECK(rc == 0 && out && strstr(out, "\"findings\":[]") != NULL,
          "DEMO_BRANCH_BYPASS passes single-codepath ig_channel_posix_connect_or_replay cleanly");
    free(out);

    unlink(f_bad); unlink(f_ok); unlink(f_clean);
}

/* ==================== 3. UNDEBOUNCED_INPUT_RPC ==================== */

static void test_lint_undebounced_input_rpc(const char *igni_bin, int pid) {
    char f_bad[128], f_clean[128];
    snprintf(f_bad,   sizeof(f_bad),   "/tmp/ig_m5_rpc_bad_%d.c",   pid);
    snprintf(f_clean, sizeof(f_clean), "/tmp/ig_m5_rpc_clean_%d.c", pid);

    write_text(f_bad,
        "#include <igni/short.h>\n"
        "static void send_search(ig_channel_t *ch, const char *q) {\n"
        "    ig_channel_request(ch, \"search\", q, 3000u, NULL, NULL, NULL);\n"
        "}\n"
        "static void on_search_change(ig_ctx_t *ctx, const char *q, void *ud) {\n"
        "    (void)ctx;\n"
        "    send_search((ig_channel_t *)ud, q);\n"
        "}\n"
        "static void on_filter_change(ig_ctx_t *ctx, const char *q, void *ud) {\n"
        "    (void)q;\n"
        "    ig_resource_refetch(ctx, (ig_resource_t *)ud);\n"
        "}\n"
        "static void mount_search(ig_ctx_t *ctx, ig_doc_t *doc, void *ud) {\n"
        "    TEXTFIELD(.doc = doc, .on_change = on_search_change, .ud = ud, .a11y_label = \"Search\");\n"
        "    IG_TEXTFIELD(&(ig_textfield_t){ .doc = doc, .on_change = on_filter_change, .debounce_ms = 0, .ud = ud, .a11y_label = \"Filter\" });\n"
        "}\n");
    char *av_b[] = { (char *)igni_bin, "lint", "--json", f_bad, NULL };
    char *out = NULL;
    int rc = run_exec(av_b, &out);
    CHECK(rc == 1 && out && is_valid_json(out) &&
          strstr(out, "\"UNDEBOUNCED_INPUT_RPC\"") != NULL &&
          strstr(out, "\"errors\":2") != NULL &&
          strstr(out, ".debounce_ms") != NULL,
          "UNDEBOUNCED_INPUT_RPC catches 1-2 hop ig_channel_request and ig_resource_refetch without .debounce_ms");
    free(out);

    write_text(f_clean,
        "#include <igni/short.h>\n"
        "static void on_search_change(ig_ctx_t *ctx, const char *q, void *ud) {\n"
        "    (void)ctx;\n"
        "    ig_channel_request((ig_channel_t *)ud, \"search\", q, 3000u, NULL, NULL, NULL);\n"
        "}\n"
        "static void on_local_change(ig_ctx_t *ctx, const char *q, void *ud) {\n"
        "    (void)ctx; (void)q; (void)ud;\n"
        "}\n"
        "static void mount_search(ig_ctx_t *ctx, ig_doc_t *doc, void *ud) {\n"
        "    TEXTFIELD(.doc = doc, .on_change = on_search_change, .debounce_ms = 250, .ud = ud, .a11y_label = \"Search\");\n"
        "    TEXTFIELD(.doc = doc, .on_change = on_local_change, .ud = ud, .a11y_label = \"Local\");\n"
        "}\n");
    char *av_c[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_clean, NULL };
    rc = run_exec(av_c, &out);
    CHECK(rc == 0 && out && strstr(out, "\"findings\":[]") != NULL,
          "UNDEBOUNCED_INPUT_RPC passes .debounce_ms = 250 and non-RPC on_change with 0 findings");
    free(out);

    unlink(f_bad); unlink(f_clean);
}

/* ==================== 4. `igni shader check` SH011 ==================== */

static void test_shader_sh011(const char *igni_bin, int pid) {
    char f_bad[128], f_ok[128], f_clean[128];
    snprintf(f_bad,   sizeof(f_bad),   "/tmp/ig_m5_sh011_bad_%d.frag",   pid);
    snprintf(f_ok,    sizeof(f_ok),    "/tmp/ig_m5_sh011_ok_%d.frag",    pid);
    snprintf(f_clean, sizeof(f_clean), "/tmp/ig_m5_sh011_clean_%d.frag", pid);

    static const char k_hdr[] =
        "#version 450\n"
        "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
        "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
        "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent;\n"
        "    vec4 u_params[24];\n"
        "};\n"
        "layout(location = 0) in vec2 v_uv;\n"
        "layout(location = 1) in vec2 v_local_px;\n"
        "layout(location = 2) in vec2 v_screen_px;\n"
        "layout(location = 0) out vec4 out_color;\n";

    char buf[2048];
    snprintf(buf, sizeof(buf),
             "%svoid main() {\n"
             "    float spd = max(u_params[0].x, 0.2);\n"
             "    float p1 = u_time_dpi.x * u_params[0].y;\n"
             "    float p2 = spd * u_time_dpi.x;\n"
             "    float w = 0.5 + 0.5 * sin(v_uv.x * 6.0 + p1 + p2);\n"
             "    out_color = vec4(vec3(w * 0.2), 1.0);\n"
             "}\n", k_hdr);
    write_text(f_bad, buf);

    char *av_w[] = { (char *)igni_bin, "shader", "check", "--json", f_bad, NULL };
    char *out = NULL;
    int rc = run_exec(av_w, &out);
    CHECK(rc == 0 && out && is_valid_json(out) &&
          strstr(out, "\"warnings\":2") != NULL &&
          strstr(out, "\"code\":\"SH011\"") != NULL &&
          strstr(out, "ig_phase_step") != NULL &&
          strstr(out, "ig_smooth.h") != NULL,
          "SH011 flags direct u_time_dpi.x * u_params and 1-step local var * u_time_dpi.x");
    free(out);

    char *av_s[] = { (char *)igni_bin, "shader", "check", "--strict", "--json", f_bad, NULL };
    rc = run_exec(av_s, &out);
    CHECK(rc == 1 && out && is_valid_json(out) &&
          strstr(out, "\"ok\":false") != NULL &&
          strstr(out, "\"errors\":2") != NULL &&
          strstr(out, "\"code\":\"SH011\"") != NULL,
          "SH011 fails hard under `igni shader check --strict`");
    free(out);

    snprintf(buf, sizeof(buf),
             "%svoid main() {\n"
             "    float spd = max(u_params[0].x, 0.2);\n"
             "    float p = u_time_dpi.x * spd; /* sh-lint-ok: intentional static test */\n"
             "    out_color = vec4(vec3(0.5 + 0.2 * sin(p)), 1.0);\n"
             "}\n", k_hdr);
    write_text(f_ok, buf);
    char *av_ok[] = { (char *)igni_bin, "shader", "check", "--strict", "--json", f_ok, NULL };
    rc = run_exec(av_ok, &out);
    CHECK(rc == 0 && out && strstr(out, "\"warnings\":0") != NULL && strstr(out, "\"errors\":0") != NULL,
          "SH011 honors /* sh-lint-ok */ suppression even under --strict");
    free(out);

    snprintf(buf, sizeof(buf),
             "%svoid main() {\n"
             "    float phase = u_params[0].x;\n"
             "    float amp = u_params[0].w;\n"
             "    float dpi_w = u_params[0].y * max(u_time_dpi.z, 1.0);\n"
             "    float drift = u_time_dpi.x * 0.5;\n"
             "    float pulse = sin(u_time_dpi.x * 0.7) * u_params[0].x;\n"
             "    float v = 0.2 + 0.1 * sin(v_uv.x * 4.0 + phase + drift + dpi_w * 0.01) + pulse * amp * 0.01;\n"
             "    out_color = vec4(vec3(v), 1.0);\n"
             "}\n", k_hdr);
    write_text(f_clean, buf);
    char *av_cl[] = { (char *)igni_bin, "shader", "check", "--strict", "--json", f_clean, NULL };
    rc = run_exec(av_cl, &out);
    CHECK(rc == 0 && out && strstr(out, "\"warnings\":0") != NULL && strstr(out, "\"errors\":0") != NULL,
          "SH011 passes C-integrated phase, sin(time*const)*u_params amplitude scaling & DPI scale cleanly");
    free(out);

    /* `igni shader init` starter template MUST pass `igni shader check --strict` with 0 findings */
    char f_init[128], f_inarg[128];
    snprintf(f_init,  sizeof(f_init),  "/tmp/ig_m5_sh_init_%d.frag",  pid);
    snprintf(f_inarg, sizeof(f_inarg), "/tmp/ig_m5_sh_inarg_%d.frag", pid);
    char *av_in[] = { (char *)igni_bin, "shader", "init", f_init, "--force", NULL };
    rc = run_exec(av_in, &out);
    free(out);
    char *av_inc[] = { (char *)igni_bin, "shader", "check", "--strict", "--json", f_init, NULL };
    rc = run_exec(av_inc, &out);
    CHECK(rc == 0 && out && strstr(out, "\"warnings\":0") != NULL && strstr(out, "\"errors\":0") != NULL,
          "SH011 passes `igni shader init` starter template under --strict with 0 findings");
    free(out);

    /* Inside function args & grouping parens MUST still trigger SH011 */
    snprintf(buf, sizeof(buf),
             "%svoid main() {\n"
             "    float spd = u_params[0].x;\n"
             "    float a = sin(u_time_dpi.x * u_params[0].x);\n"
             "    float b = sin((u_time_dpi.x + 1.0) * spd);\n"
             "    out_color = vec4(vec3(0.5 + 0.1 * (a + b)), 1.0);\n"
             "}\n", k_hdr);
    write_text(f_inarg, buf);
    char *av_ia[] = { (char *)igni_bin, "shader", "check", "--strict", "--json", f_inarg, NULL };
    rc = run_exec(av_ia, &out);
    CHECK(rc == 1 && out && strstr(out, "\"errors\":2") != NULL && strstr(out, "\"code\":\"SH011\"") != NULL,
          "SH011 still catches sin(u_time_dpi.x * u_params) and sin((u_time_dpi.x + 1.0) * spd)");
    free(out);

    unlink(f_bad); unlink(f_ok); unlink(f_clean); unlink(f_init); unlink(f_inarg);
}

/* ==================== 5. `igni check` Bad Menu / Duplicate Toast / Stale Replay ==================== */

static void test_check_bad_menu_and_toasts(int pid) {
    char dir[128], src[192], bin[192];
    snprintf(dir, sizeof(dir), "/tmp/ig_m5_bad_mt_%d", pid);
    snprintf(src, sizeof(src), "%s/main.c", dir);
    snprintf(bin, sizeof(bin), "%s/bad_mt", dir);
    (void)mkdir(dir, 0755);

    const char *code =
        "#include <stdio.h>\n"
        "#include <string.h>\n"
        "#include <igni/short.h>\n"
        "typedef struct {\n"
        "    ig_win_t win; ig_context_menu_t *menu; ig_node_t menu_btn; ig_node_t queue_btn;\n"
        "    ig_sig_i32_t ver; int clicks; bool had_toast;\n"
        "} bad_mt_t;\n"
        "static bad_mt_t *g_st = NULL;\n"
        "static void noop_cb(ig_ctx_t *c, void *u) { (void)c; (void)u; }\n"
        "static void on_menu_click(ig_ev_t *ev, void *ud) {\n"
        "    bad_mt_t *s = (bad_mt_t *)ud;\n"
        "    /* Bug 1: opens menu by raw coords without open_anchor -> re-click reopens! */\n"
        "    static const ig_menu_item_t k_items[] = {\n"
        "        { .label = \"Refresh\", .on_select = noop_cb },\n"
        "        { .label = \"Inspect\", .on_select = noop_cb },\n"
        "    };\n"
        "    ig_rect_t r = ig_node_rect(ev->ctx, s->menu_btn);\n"
        "    ig_context_menu_open(s->menu, r.x, r.y + r.h + 4.0f, k_items, 2u);\n"
        "}\n"
        "static void on_queue_click(ig_ev_t *ev, void *ud) {\n"
        "    bad_mt_t *s = (bad_mt_t *)ud;\n"
        "    s->clicks++;\n"
        "    s->had_toast = true;\n"
        "    /* Bug 2: marks busy but still double-dispatches counter-numbered toasts on 16ms double-click */\n"
        "    ig_a11y_set_states(ev->ctx, s->queue_btn, IG_A11Y_STATE_BUSY, true);\n"
        "    char msg[64];\n"
        "    snprintf(msg, sizeof(msg), \"Queued track #%d\", s->clicks);\n"
        "    ig_toast_push(ig_win_toasts(ev->ctx, s->win), msg, IG_TONE_ACCENT, 1800u);\n"
        "}\n"
        "static void on_route(ig_ctx_t *ctx, const char *route, void *ud) {\n"
        "    (void)ud;\n"
        "    /* Bug 3: replays expired toast unconditionally on view/route remount */\n"
        "    if (g_st && g_st->had_toast && strcmp(route, \"/\") == 0) {\n"
        "        ig_toast_push(ig_win_toasts(ctx, g_st->win), \"Queued track #1\", IG_TONE_ACCENT, 1800u);\n"
        "    }\n"
        "}\n"
        "static void mount_app(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
        "    (void)ud;\n"
        "    bad_mt_t *s = STATE(ctx, bad_mt_t);\n"
        "    s->win = win; s->menu = ig_win_menu(ctx, win); g_st = s;\n"
        "    MOUNT_WIN(ctx, win) {\n"
        "        BOX(.dir = IG_DIR_COL, .fill = true, .pad = pad_rem(1.5f), .gap = rem(1.0f),\n"
        "            .bg_tok = IG_TOK_SURFACE_BASE) {\n"
        "            TEXT(\"Chaos Menu & Toast Probe\", .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);\n"
        "            ROW(.gap = rem(0.75f), .wrap = true) {\n"
        "                s->menu_btn = BUTTON(.label = \"More Options\", .variant = IG_BTN_SURFACE, .on_click = on_menu_click, .ud = s);\n"
        "                s->queue_btn = BUTTON(.label = \"Queue Track\", .variant = IG_BTN_SOLID, .on_click = on_queue_click, .ud = s);\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "}\n"
        "int main(int argc, char **argv) {\n"
        "    ig_app_desc_t d = { .title = \"BadMT\", .app_id = \"bad-mt\", .default_w = 800, .default_h = 500,\n"
        "                        .on_mount = mount_app, .on_route = on_route };\n"
        "    return ig_app_run(&d, argc, argv);\n"
        "}\n";

    CHECK(write_text(src, code) && build_app(dir, bin), "built bad menu/toast fixture");
    char *av[] = { "./bin/igni", "check", bin, "--json", NULL };
    char *out = NULL;
    int rc = run_exec(av, &out);
    CHECK(rc == 1 && out && is_valid_json(out) && strstr(out, "\"ok\":false") != NULL,
          "igni check FAILS on bad menu-toggle / duplicate-toast / stale-replay app");
    CHECK(out && strstr(out, "MENU_TOGGLE_FLICKER") != NULL,
          "igni check catches MENU_TOGGLE_FLICKER on coordinate-reopen menu trigger");
    CHECK(out && strstr(out, "DUPLICATE_TOAST") != NULL,
          "igni check catches DUPLICATE_TOAST on rapid 16ms double-click");
    CHECK(out && strstr(out, "ACTION_NOT_IDEMPOTENT") != NULL,
          "igni check catches ACTION_NOT_IDEMPOTENT when busy button double-dispatches");
    CHECK(out && strstr(out, "STALE_TOAST_ON_REMOUNT") != NULL,
          "igni check catches STALE_TOAST_ON_REMOUNT when expired toast replays on route remount");
    if (!out || !strstr(out, "MENU_TOGGLE_FLICKER") || !strstr(out, "DUPLICATE_TOAST") ||
        !strstr(out, "ACTION_NOT_IDEMPOTENT") || !strstr(out, "STALE_TOAST_ON_REMOUNT")) {
        fprintf(stderr, "bad_mt check out: %s\n", out ? out : "(null)");
    }
    free(out);

    unlink(bin); unlink(src); rmdir(dir);
}

/* ==================== 6. `igni check` Bad MENU_ORPHANED_ON_TICK + SHADER_TEMPORAL_JITTER ==================== */

static void test_check_bad_menu_orphan_and_shader_jitter(int pid) {
    char dir[128], sdir[160], frag[192], src[192], bin[192];
    snprintf(dir,  sizeof(dir),  "/tmp/ig_m5_bad_sh_%d", pid);
    snprintf(sdir, sizeof(sdir), "%s/shaders", dir);
    snprintf(frag, sizeof(frag), "%s/jitter.frag", sdir);
    snprintf(src,  sizeof(src),  "%s/main.c", dir);
    snprintf(bin,  sizeof(bin),  "%s/bad_sh", dir);
    (void)mkdir(dir, 0755);
    (void)mkdir(sdir, 0755);

    const char *sh_code =
        "#version 450\n"
        "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
        "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
        "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent;\n"
        "    vec4 u_params[24];\n"
        "};\n"
        "layout(location = 0) in vec2 v_uv;\n"
        "layout(location = 1) in vec2 v_local_px;\n"
        "layout(location = 2) in vec2 v_screen_px;\n"
        "layout(location = 0) out vec4 out_color;\n"
        "void main() {\n"
        "    float lvl = clamp(u_params[0].x, 0.0, 1.0);\n"
        "    vec3 col = mix(vec3(0.05, 0.06, 0.09), vec3(0.85, 0.72, 0.25), lvl);\n"
        "    out_color = vec4(col, 1.0);\n"
        "}\n";

    const char *app_code =
        "#include <igni/short.h>\n"
        "#include \"build/shaders/jitter.h\"\n"
        "typedef struct { ig_context_menu_t *menu; ig_node_t btn; ig_node_t cv; int ticks; int f; ig_sig_bool_t anim; } bsh_t;\n"
        "static bsh_t *g_b = NULL;\n"
        "static void noop_cb(ig_ctx_t *c, void *u) { (void)c; (void)u; }\n"
        "static void on_menu(ig_ev_t *ev, void *ud) {\n"
        "    (void)ev; bsh_t *s = (bsh_t *)ud; s->ticks = 0;\n"
        "    static const ig_menu_item_t k_m[] = { { .label = \"Item\", .on_select = noop_cb } };\n"
        "    ig_context_menu_open_at_node(s->menu, s->btn, k_m, 1u);\n"
        "}\n"
        "static void on_sh_frame(ig_ctx_t *ctx, double now_ms, double dt, void *ud) {\n"
        "    (void)now_ms; (void)dt; bsh_t *s = (bsh_t *)ud;\n"
        "    /* Bug: violent strobe jitter alternating 0.0 and 1.0 every 33ms step */\n"
        "    float p[4] = { (s->f++ & 1) ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f };\n"
        "    ig_shader_canvas_set_params(ctx, s->cv, p, 4u);\n"
        "}\n"
        "static bool on_tick(ig_ctx_t *ctx, float dt, void *ud) {\n"
        "    (void)ctx; (void)dt; (void)ud;\n"
        "    /* Bug: tears down open menu mid-stream during 30 Hz ticks */\n"
        "    if (g_b && g_b->menu && ig_context_menu_is_open(g_b->menu) && ++g_b->ticks >= 3) {\n"
        "        ig_context_menu_close(g_b->menu);\n"
        "    }\n"
        "    return false;\n"
        "}\n"
        "static void mount_app(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
        "    (void)ud; bsh_t *s = STATE(ctx, bsh_t); g_b = s;\n"
        "    s->menu = ig_win_menu(ctx, win); s->anim = ig_tsig_bool(ctx, true);\n"
        "    ig_shader_desc_t sd = ig_shader_desc_jitter(\"bad.jitter\");\n"
        "    ig_shader_t sh = ig_shader_register(ctx, &sd);\n"
        "    MOUNT_WIN(ctx, win) {\n"
        "        BOX(.dir = IG_DIR_COL, .fill = true, .pad = pad_rem(1.5f), .gap = rem(1.0f),\n"
        "            .bg_tok = IG_TOK_SURFACE_BASE) {\n"
        "            s->btn = BUTTON(.label = \"Actions Menu\", .variant = IG_BTN_SURFACE, .on_click = on_menu, .ud = s);\n"
        "            s->cv = SHADER_CANVAS(.shader = sh, .w = pct(100.0f), .h = rem(10.0f),\n"
        "                                  .animate_sig = s->anim.sig, .on_frame = on_sh_frame, .on_frame_ud = s,\n"
        "                                  .a11y_label = \"Jittering visualizer\");\n"
        "        }\n"
        "    }\n"
        "}\n"
        "int main(int argc, char **argv) {\n"
        "    ig_app_desc_t d = { .title = \"BadSh\", .app_id = \"bad-sh\", .default_w = 800, .default_h = 500,\n"
        "                        .on_mount = mount_app, .on_tick = on_tick };\n"
        "    return ig_app_run(&d, argc, argv);\n"
        "}\n";

    CHECK(write_text(frag, sh_code) && write_text(src, app_code) && build_app(dir, bin),
          "built bad menu-orphan + shader-jitter fixture");
    char *av[] = { "./bin/igni", "check", bin, "--json", NULL };
    char *out = NULL;
    int rc = run_exec(av, &out);
    CHECK(rc == 1 && out && is_valid_json(out) && strstr(out, "\"ok\":false") != NULL,
          "igni check FAILS on menu-orphan + shader-jitter app");
    CHECK(out && strstr(out, "MENU_ORPHANED_ON_TICK") != NULL,
          "igni check catches MENU_ORPHANED_ON_TICK when open menu vanishes during 30 Hz ticks");
    CHECK(out && strstr(out, "SHADER_TEMPORAL_JITTER") != NULL,
          "igni check catches SHADER_TEMPORAL_JITTER on violent 30 Hz strobe shader");
    if (!out || !strstr(out, "MENU_ORPHANED_ON_TICK") || !strstr(out, "SHADER_TEMPORAL_JITTER")) {
        fprintf(stderr, "bad_sh check out: %s\n", out ? out : "(null)");
    }
    free(out);

    char gen_h[224], bdir[192], bsdir[208];
    snprintf(bdir,  sizeof(bdir),  "%s/build", dir);
    snprintf(bsdir, sizeof(bsdir), "%s/build/shaders", dir);
    snprintf(gen_h, sizeof(gen_h), "%s/build/shaders/jitter.h", dir);
    unlink(bin); unlink(src); unlink(frag); unlink(gen_h);
    rmdir(bsdir); rmdir(bdir); rmdir(sdir); rmdir(dir);
}

/* ==================== 7. Clean M5 App Passes Lint, Shader Check & `igni check` ==================== */

static bool ctl_req(const char *sock, const char *cmd, char *out, size_t cap) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return false;
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    snprintf(sa.sun_path, sizeof(sa.sun_path), "%s", sock);
    if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) != 0) { close(fd); return false; }
    size_t clen = strlen(cmd);
    if (write(fd, cmd, clen) != (ssize_t)clen || write(fd, "\n", 1) != 1) { close(fd); return false; }
    size_t tot = 0u;
    while (tot + 1u < cap) {
        ssize_t r = read(fd, out + tot, cap - 1u - tot);
        if (r <= 0) break;
        tot += (size_t)r;
    }
    out[tot] = '\0';
    close(fd);
    return tot > 0u;
}

static void verify_ctl_chaos_injection(const char *bin, int pid) {
    char sock[128];
    snprintf(sock, sizeof(sock), "/tmp/ig_m5_chaos_%d.sock", pid);
    unlink(sock);

    pid_t child = fork();
    if (child == 0) {
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        int devn = open("/dev/null", O_RDWR);
        if (devn >= 0) { dup2(devn, 1); dup2(devn, 2); close(devn); }
        char *av[] = { (char *)bin, "--headless", "--ctl-sock", sock, NULL };
        execv(bin, av);
        _exit(127);
    }
    CHECK(child > 0, "forked headless clean M5 app for live ctl chaos probe");
    if (child <= 0) return;

    char resp[4096] = "";
    bool ready = false;
    struct timespec ts = { 0, 20000000L };
    for (int i = 0; i < 60; i++) {
        if (ctl_req(sock, "ping", resp, sizeof(resp)) && strstr(resp, "\"ok\":true")) { ready = true; break; }
        nanosleep(&ts, NULL);
    }
    CHECK(ready, "headless app ctl socket ready for chaos injection test");
    if (ready) {
        bool q0 = ctl_req(sock, "chaos", resp, sizeof(resp)) &&
                  strstr(resp, "\"ok\":true") && strstr(resp, "\"enabled\":false");
        CHECK(q0, "app without hardcoded ig_ctx_set_chaos starts with chaos disabled");

        bool q1 = ctl_req(sock, "chaos 250 400 33", resp, sizeof(resp)) &&
                  strstr(resp, "\"ok\":true") && strstr(resp, "\"enabled\":true") &&
                  strstr(resp, "\"latency_min_ms\":250") && strstr(resp, "\"latency_max_ms\":400");
        CHECK(q1, "ctl `chaos 250 400 33` activates backend ctx->chaos_cfg cleanly");

        /* Find Queue Track button coords and click while chaos latency is active */
        char locs[8192] = "";
        float bx = 0.0f, by = 0.0f;
        if (ctl_req(sock, "locators interactive", locs, sizeof(locs))) {
            const char *qt = strstr(locs, "\"Queue Track\"");
            if (qt) {
                const char *rc = strstr(qt, "\"rect\":[");
                float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
                if (rc && sscanf(rc + 8, "%f,%f,%f,%f", &x, &y, &w, &h) == 4) {
                    bx = x + w * 0.5f; by = y + h * 0.5f;
                }
            }
        }
        char cmd[96], tree1[8192] = "", tree2[8192] = "";
        snprintf(cmd, sizeof(cmd), "click %.1f %.1f", (double)bx, (double)by);
        (void)ctl_req(sock, cmd, resp, sizeof(resp));
        (void)ctl_req(sock, "tick 100 100", resp, sizeof(resp));
        (void)ctl_req(sock, "tree", tree1, sizeof(tree1));
        CHECK(bx > 1.0f && strstr(tree1, "\"busy\":true") != NULL,
              "ctl-injected chaos genuinely holds action button busy across 100ms (< 250ms min latency)");

        (void)ctl_req(sock, "tick 400 100", resp, sizeof(resp));
        (void)ctl_req(sock, "tree", tree2, sizeof(tree2));
        CHECK(strstr(tree2, "\"busy\":true") == NULL && strstr(tree2, "Queued track") != NULL,
              "action resolves and emits toast after 400ms (> chaos max latency)");

        bool q2 = ctl_req(sock, "chaos off", resp, sizeof(resp)) &&
                  strstr(resp, "\"ok\":true") && strstr(resp, "\"enabled\":false");
        CHECK(q2, "ctl `chaos off` resets backend ctx->chaos_cfg cleanly");
    }
    (void)ctl_req(sock, "quit", resp, sizeof(resp));
    int st = 0;
    if (waitpid(child, &st, 0) < 0) kill(child, SIGKILL);
    unlink(sock);
}

static void test_check_clean_m5_app(int pid) {
    char dir[128], sdir[160], frag[192], src[192], bin[192];
    snprintf(dir,  sizeof(dir),  "/tmp/ig_m5_clean_%d", pid);
    snprintf(sdir, sizeof(sdir), "%s/shaders", dir);
    snprintf(frag, sizeof(frag), "%s/calm.frag", sdir);
    snprintf(src,  sizeof(src),  "%s/main.c", dir);
    snprintf(bin,  sizeof(bin),  "%s/clean_m5", dir);
    (void)mkdir(dir, 0755);
    (void)mkdir(sdir, 0755);

    const char *sh_code =
        "#version 450\n"
        "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
        "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
        "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent;\n"
        "    vec4 u_params[24];\n"
        "};\n"
        "layout(location = 0) in vec2 v_uv;\n"
        "layout(location = 1) in vec2 v_local_px;\n"
        "layout(location = 2) in vec2 v_screen_px;\n"
        "layout(location = 0) out vec4 out_color;\n"
        "void main() {\n"
        "    float ph = u_params[0].x;\n"
        "    float lvl = clamp(u_params[0].y, 0.0, 1.0);\n"
        "    float w = 0.5 + 0.5 * sin(v_uv.x * 4.0 + ph);\n"
        "    vec3 col = mix(vec3(0.06, 0.08, 0.12), vec3(0.18, 0.42, 0.65), w * (0.35 + 0.45 * lvl));\n"
        "    out_color = vec4(col, 1.0);\n"
        "}\n";

    const char *app_code =
        "#include <stdlib.h>\n"
        "#include <string.h>\n"
        "#include <igni/short.h>\n"
        "#include \"build/shaders/calm.h\"\n"
        "typedef struct {\n"
        "    ig_win_t win; ig_context_menu_t *menu; ig_node_t menu_btn; ig_node_t cv;\n"
        "    ig_channel_t *ch; ig_action_t *act; ig_doc_t search_doc;\n"
        "    ig_sig_bool_t anim; ig_smooth_val_t lvl; ig_phase_accum_t ph;\n"
        "} clean_m5_t;\n"
        "static const char k_trace[] =\n"
        "    \"{\\\"trace\\\":\\\"connect\\\",\\\"frame\\\":{\\\"op\\\":\\\"hello\\\"}}\\n\"\n"
        "    \"{\\\"trace\\\":\\\"match\\\",\\\"contains\\\":\\\"queue\\\",\\\"reply\\\":{\\\"ok\\\":true}}\\n\"\n"
        "    \"{\\\"trace\\\":\\\"match\\\",\\\"contains\\\":\\\"search\\\",\\\"reply\\\":{\\\"ok\\\":true}}\\n\"\n"
        "    \"{\\\"trace\\\":\\\"stream\\\",\\\"interval_ms\\\":33,\\\"frame\\\":{\\\"op\\\":\\\"rms\\\",\\\"v\\\":0.5}}\\n\";\n"
        "static void noop_cb(ig_ctx_t *c, void *u) { (void)c; (void)u; }\n"
        "static void on_act_reply(ig_ctx_t *c, ig_channel_t *ch, uint64_t id, const char *f, size_t n, void *ud) {\n"
        "    (void)c; (void)ch; (void)id; (void)f; (void)n;\n"
        "    ig_act_req_t *r = (ig_act_req_t *)ud;\n"
        "    ig_action_resolve(*r);\n"
        "    free(r);\n"
        "}\n"
        "static void on_act_err(ig_ctx_t *c, ig_channel_t *ch, uint64_t id, const char *e, void *ud) {\n"
        "    (void)c; (void)ch; (void)id;\n"
        "    ig_act_req_t *r = (ig_act_req_t *)ud;\n"
        "    ig_action_reject(*r, e);\n"
        "    free(r);\n"
        "}\n"
        "static void on_queue_run(ig_ctx_t *ctx, ig_act_req_t req, const void *arg, void *ud) {\n"
        "    (void)ctx; (void)arg; clean_m5_t *s = (clean_m5_t *)ud;\n"
        "    ig_act_req_t *box = (ig_act_req_t *)malloc(sizeof(*box));\n"
        "    if (!box) { ig_action_reject(req, \"OOM\"); return; }\n"
        "    *box = req;\n"
        "    if (!ig_channel_request(s->ch, \"queue\", \"{\\\"id\\\":1}\", 3000u, on_act_reply, on_act_err, box)) {\n"
        "        free(box); ig_action_reject(req, \"Channel offline\");\n"
        "    }\n"
        "}\n"
        "static void on_search(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {\n"
        "    (void)ctx; (void)doc; clean_m5_t *s = (clean_m5_t *)ud;\n"
        "    (void)ig_channel_request(s->ch, \"search\", \"{}\", 3000u, NULL, NULL, NULL);\n"
        "}\n"
        "static void on_ev(ig_ctx_t *ctx, ig_channel_t *ch, const char *f, size_t n, void *ud) {\n"
        "    (void)ctx; (void)ch; (void)f; (void)n; clean_m5_t *s = (clean_m5_t *)ud;\n"
        "    ig_smooth_feed_packet(&s->lvl, 0.55f);\n"
        "}\n"
        "static void on_menu(ig_ev_t *ev, void *ud) {\n"
        "    (void)ev; clean_m5_t *s = (clean_m5_t *)ud;\n"
        "    static const ig_menu_item_t k_m[] = {\n"
        "        { .label = \"Play Next\", .on_select = noop_cb },\n"
        "        { .label = \"Add to Mix\", .on_select = noop_cb },\n"
        "    };\n"
        "    ig_context_menu_open_at_node(s->menu, s->menu_btn, k_m, 2u);\n"
        "}\n"
        "static void on_frame(ig_ctx_t *ctx, double now_ms, double dt, void *ud) {\n"
        "    (void)now_ms; clean_m5_t *s = (clean_m5_t *)ud;\n"
        "    ig_smooth_cfg_t sc = ig_smooth_cfg_default();\n"
        "    sc.packet_interval_sec = 1.0f / 30.0f;\n"
        "    float lv = ig_smooth_step_packet(&s->lvl, (float)dt, &sc);\n"
        "    float ph = ig_phase_accum_step(&s->ph, (float)dt, lv);\n"
        "    float p[4] = { ph, lv, 0.0f, 0.0f };\n"
        "    ig_shader_canvas_set_params(ctx, s->cv, p, 4u);\n"
        "}\n"
        "static void on_route(ig_ctx_t *ctx, const char *route, void *ud) { (void)ctx; (void)route; (void)ud; }\n"
        "static void mount_app(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
        "    (void)ud; clean_m5_t *s = STATE(ctx, clean_m5_t);\n"
        "    s->win = win; s->menu = ig_win_menu(ctx, win);\n"
        "    s->anim = ig_tsig_bool(ctx, true);\n"
        "    s->search_doc = ig_doc_create_in_scope(ctx, \"\");\n"
        "    ig_smooth_val_init(&s->lvl, 0.45f);\n"
        "    ig_phase_accum_init(&s->ph, 0.6f, 0.8f, 0.0f);\n"
        "    /* No hardcoded ig_ctx_set_chaos(): igni check injects chaos dynamically via ctl! */\n"
        "    s->ch = ig_channel_create(ctx, &(ig_channel_desc_t){ .on_event = on_ev, .ud = s });\n"
        "    ig_channel_attach_replay_mem(s->ch, k_trace, sizeof(k_trace) - 1u, NULL);\n"
        "    ig_channel_connect(s->ch);\n"
        "    s->act = ACTION(ctx, .run = on_queue_run, .win = win, .toast_done = \"Queued track\", .ud = s);\n"
        "    ig_shader_desc_t sd = ig_shader_desc_calm(\"clean.calm\");\n"
        "    ig_shader_t sh = ig_shader_register(ctx, &sd);\n"
        "    MOUNT_WIN(ctx, win) {\n"
        "        BOX(.dir = IG_DIR_COL, .fill = true, .pad = pad_rem(1.5f), .gap = rem(0.9f), .scroll_y = true, .auto_gutter = true,\n"
        "            .bg_tok = IG_TOK_SURFACE_BASE) {\n"
        "            TEXT(\"Clean Async & Smooth App\", .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);\n"
        "            ALERT(.title = \"Notice\", .description = \"Static page banner\", .tone = IG_ALERT_INFO);\n"
        "            ALERT(.title = \"Notice\", .description = \"Static page banner\", .tone = IG_ALERT_INFO);\n"
        "            TEXTFIELD(.doc = s->search_doc, .on_change = on_search, .debounce_ms = 250, .ud = s,\n"
        "                      .placeholder = \"Search...\", .a11y_label = \"Search library\", .w = pct(100.0f));\n"
        "            ROW(.gap = rem(0.75f), .wrap = true) {\n"
        "                s->menu_btn = BUTTON(.label = \"More Options\", .variant = IG_BTN_SURFACE, .on_click = on_menu, .ud = s);\n"
        "                BUTTON(.label = \"Queue Track\", .variant = IG_BTN_SOLID, .action = s->act);\n"
        "            }\n"
        "            s->cv = SHADER_CANVAS(.shader = sh, .w = pct(100.0f), .h = rem(8.0f),\n"
        "                                  .animate_sig = s->anim.sig, .on_frame = on_frame, .on_frame_ud = s,\n"
        "                                  .a11y_label = \"Calm audio visualizer\");\n"
        "        }\n"
        "    }\n"
        "}\n"
        "int main(int argc, char **argv) {\n"
        "    ig_app_desc_t d = { .title = \"CleanM5\", .app_id = \"clean-m5\", .default_w = 800, .default_h = 540,\n"
        "                        .on_mount = mount_app, .on_route = on_route };\n"
        "    return ig_app_run(&d, argc, argv);\n"
        "}\n";

    CHECK(write_text(frag, sh_code) && write_text(src, app_code), "wrote clean M5 app fixture");

    char *out = NULL;
    char *av_sh[] = { "./bin/igni", "shader", "check", "--strict", "--json", frag, NULL };
    int rc = run_exec(av_sh, &out);
    CHECK(rc == 0 && out && strstr(out, "\"warnings\":0") != NULL && strstr(out, "\"errors\":0") != NULL,
          "Clean M5 shader passes `igni shader check --strict` with 0 warnings/errors");
    free(out);

    char *av_ln[] = { "./bin/igni", "lint", "--strict-hygiene", "--json", src, NULL };
    rc = run_exec(av_ln, &out);
    CHECK(rc == 0 && out && strstr(out, "\"findings\":[]") != NULL,
          "Clean M5 app passes `igni lint --strict-hygiene` with 0 findings");
    free(out);

    CHECK(build_app(dir, bin), "built clean M5 app");
    verify_ctl_chaos_injection(bin, pid);
    char *av_chk[] = { "./bin/igni", "check", bin, "--json", NULL };
    rc = run_exec(av_chk, &out);
    CHECK(rc == 0 && out && is_valid_json(out) && strstr(out, "\"ok\":true") != NULL,
          "Clean M5 app passes full `igni check` (including chaos, menu-toggle, double-click, remount & shader-jitter)");
    if (rc != 0 && out) fprintf(stderr, "clean_m5 check out: %s\n", out);
    free(out);

    char gen_h[224], bdir[192], bsdir[208];
    snprintf(bdir,  sizeof(bdir),  "%s/build", dir);
    snprintf(bsdir, sizeof(bsdir), "%s/build/shaders", dir);
    snprintf(gen_h, sizeof(gen_h), "%s/build/shaders/calm.h", dir);
    unlink(bin); unlink(src); unlink(frag); unlink(gen_h);
    rmdir(bsdir); rmdir(bdir); rmdir(sdir); rmdir(dir);
}

/* ==================== 7. Static Perf-Smell Lint Rules (4 Rules) ==================== */

static void test_lint_perf_smell_rules(const char *igni_bin, int pid) {
    char f_cyc[128], f_hot[128], f_hov[128], f_clean[128];
    snprintf(f_cyc,   sizeof(f_cyc),   "/tmp/ig_m5_perf_cyc_%d.c",   pid);
    snprintf(f_hot,   sizeof(f_hot),   "/tmp/ig_m5_perf_hot_%d.c",   pid);
    snprintf(f_hov,   sizeof(f_hov),   "/tmp/ig_m5_perf_hov_%d.c",   pid);
    snprintf(f_clean, sizeof(f_clean), "/tmp/ig_m5_perf_clean_%d.c", pid);

    /* 7a. SIGNAL_EFFECT_CYCLE (1-hop self-cycle + 2-hop ping-pong) */
    write_text(f_cyc,
        "#include <igni/short.h>\n"
        "typedef struct { ig_sig_i32_t a, b, c; } st_t;\n"
        "static void eff_self(ig_ctx_t *ctx, void *ud) {\n"
        "    st_t *s = (st_t *)ud;\n"
        "    int v = ig_get(ctx, s->a);\n"
        "    ig_set(ctx, s->a, v + 1);\n"
        "}\n"
        "static void eff_ping(ig_ctx_t *ctx, void *ud) {\n"
        "    st_t *s = (st_t *)ud;\n"
        "    int v = ig_get(ctx, s->b);\n"
        "    ig_set(ctx, s->c, v + 1);\n"
        "}\n"
        "static void eff_pong(ig_ctx_t *ctx, void *ud) {\n"
        "    st_t *s = (st_t *)ud;\n"
        "    int v = ig_get(ctx, s->c);\n"
        "    ig_set(ctx, s->b, v + 1);\n"
        "}\n"
        "static void mount_app(ig_ctx_t *ctx, st_t *s) {\n"
        "    ig_effect_create(ctx, eff_self, s);\n"
        "    ig_effect_create(ctx, eff_ping, s);\n"
        "    ig_effect_create(ctx, eff_pong, s);\n"
        "}\n");
    char *av_cyc[] = { (char *)igni_bin, "lint", "--json", f_cyc, NULL };
    char *out = NULL;
    int rc = run_exec(av_cyc, &out);
    CHECK(rc == 1 && out && is_valid_json(out) &&
          strstr(out, "\"SIGNAL_EFFECT_CYCLE\"") != NULL &&
          strstr(out, "1-hop reactive cycle") != NULL &&
          strstr(out, "2-hop reactive cycle") != NULL,
          "SIGNAL_EFFECT_CYCLE catches both 1-hop self-cycle and 2-hop ping-pong cycle");
    free(out);

    /* 7b. ALLOC_IN_HOT_CALLBACK + TICK_OR_FRAME_REMOUNT */
    write_text(f_hot,
        "#include <igni/short.h>\n"
        "static void frame_alloc(ig_ctx_t *ctx, double now, double dt, void *ud) {\n"
        "    (void)ctx; (void)now; (void)dt; (void)ud;\n"
        "    void *p = malloc(64);\n"
        "    free(p);\n"
        "}\n"
        "static void frame_remount(ig_ctx_t *ctx, double now, double dt, void *ud) {\n"
        "    (void)now; (void)dt;\n"
        "    ig_sig_bool_t *vis = (ig_sig_bool_t *)ud;\n"
        "    ig_set(ctx, *vis, true);\n"
        "}\n"
        "static void mount_app(ig_ctx_t *ctx, ig_sig_t active, ig_sig_bool_t *vis) {\n"
        "    ig_on_frame(ctx, active, frame_alloc, NULL);\n"
        "    ig_on_frame(ctx, active, frame_remount, vis);\n"
        "    SHOW(*vis) { TEXT(\"x\"); }\n"
        "}\n");
    char *av_hot[] = { (char *)igni_bin, "lint", "--json", f_hot, NULL };
    rc = run_exec(av_hot, &out);
    CHECK(rc == 1 && out && is_valid_json(out) &&
          strstr(out, "\"ALLOC_IN_HOT_CALLBACK\"") != NULL &&
          strstr(out, "\"TICK_OR_FRAME_REMOUNT\"") != NULL,
          "ALLOC_IN_HOT_CALLBACK and TICK_OR_FRAME_REMOUNT catch per-frame malloc and structural signal writes");
    free(out);

    /* 7c. OPAQUE_HOVER_ALPHA_MISMATCH */
    write_text(f_hov,
        "#include <igni/short.h>\n"
        "static void mount_card(ig_ctx_t *ctx) {\n"
        "    BOX(.bg_tok = IG_TOK_SURFACE_CARD, .hover_bg_tok = IG_TOK_SURFACE_HOVER, .interactive = true) {\n"
        "        TEXT(\"Card\");\n"
        "    }\n"
        "}\n");
    char *av_hov[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_hov, NULL };
    rc = run_exec(av_hov, &out);
    CHECK(rc == 1 && out && is_valid_json(out) &&
          strstr(out, "\"OPAQUE_HOVER_ALPHA_MISMATCH\"") != NULL &&
          strstr(out, "IG_TOK_SURFACE_CARD_HOVER") != NULL,
          "OPAQUE_HOVER_ALPHA_MISMATCH catches SURFACE_CARD + SURFACE_HOVER and recommends SURFACE_CARD_HOVER");
    free(out);

    /* 7d. Clean idiomatic code passes with 0 findings */
    write_text(f_clean,
        "#include <igni/short.h>\n"
        "typedef struct { ig_sig_i32_t count; ig_node_t box; } ok_t;\n"
        "static void eff_clamp(ig_ctx_t *ctx, void *ud) {\n"
        "    ok_t *s = (ok_t *)ud;\n"
        "    int v = ig_get(ctx, s->count);\n"
        "    if (v > 10) ig_set(ctx, s->count, 10);\n"
        "}\n"
        "static void frame_gpu(ig_ctx_t *ctx, double now, double dt, void *ud) {\n"
        "    (void)dt; ok_t *s = (ok_t *)ud;\n"
        "    ig_node_set_opacity(ctx, s->box, (float)(now * 0.001));\n"
        "}\n"
        "static void mount_ok(ig_ctx_t *ctx, ok_t *s, ig_sig_t anim) {\n"
        "    ig_effect_create(ctx, eff_clamp, s);\n"
        "    ig_on_frame(ctx, anim, frame_gpu, s);\n"
        "    BOX(.bg_tok = IG_TOK_SURFACE_CARD, .hover_bg_tok = IG_TOK_SURFACE_CARD_HOVER, .interactive = true) {\n"
        "        TEXT(\"Clean Card\");\n"
        "    }\n"
        "}\n");
    char *av_cl[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_clean, NULL };
    rc = run_exec(av_cl, &out);
    CHECK(rc == 0 && out && strstr(out, "\"findings\":[]") != NULL,
          "Perf-smell rules pass conditional clamp, GPU-only frame callback, and SURFACE_CARD_HOVER cleanly");
    free(out);

    unlink(f_cyc); unlink(f_hot); unlink(f_hov); unlink(f_clean);
}

/* ==================== 8. Runtime Perf-Smell Gate (INFINITE_EFFECT_LOOP) ==================== */

static void test_check_runtime_perf_smell_gate(int pid) {
    char dir[128], src[160], bin[160];
    snprintf(dir, sizeof(dir), "/tmp/ig_m5_perf_bad_%d", pid);
    snprintf(src, sizeof(src), "%s/main.c", dir);
    snprintf(bin, sizeof(bin), "%s/app", dir);
    mkdir(dir, 0755);

    static const char *k_bad_cycle_app =
        "#include <igni/short.h>\n"
        "typedef struct { ig_sig_i32_t x; } cyc_t;\n"
        "static void bad_cycle_eff(ig_ctx_t *ctx, void *ud) {\n"
        "    cyc_t *s = (cyc_t *)ud;\n"
        "    int v = ig_get(ctx, s->x);\n"
        "    ig_set(ctx, s->x, v + 1);\n"
        "}\n"
        "static void mount_app(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
        "    (void)ud; cyc_t *s = STATE(ctx, cyc_t);\n"
        "    s->x = ig_tsig_i32(ctx, 0);\n"
        "    ig_effect_create(ctx, bad_cycle_eff, s);\n"
        "    MOUNT_WIN(ctx, win) {\n"
        "        BOX(.dir = IG_DIR_COL, .fill = true, .pad = pad_rem(1.0f), .bg_tok = IG_TOK_SURFACE_BASE) {\n"
        "            TEXT(\"Cycle App\", .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY);\n"
        "            BUTTON(.label = \"Ping\", .variant = IG_BTN_SOLID);\n"
        "        }\n"
        "    }\n"
        "}\n"
        "int main(int argc, char **argv) {\n"
        "    ig_app_desc_t d = { .title = \"CycApp\", .app_id = \"cyc-app\", .default_w = 640, .default_h = 400,\n"
        "                        .on_mount = mount_app };\n"
        "    return ig_app_run(&d, argc, argv);\n"
        "}\n";

    CHECK(write_text(src, k_bad_cycle_app), "wrote runtime cycle fixture");
    CHECK(build_app(dir, bin), "built runtime cycle fixture");

    char *out = NULL;
    char *av_aud[] = { "./bin/igni", "audit", "--bin", bin, "--dynamic-gate", "--json", NULL };
    int rc = run_exec(av_aud, &out);
    CHECK(rc != 0 && out && strstr(out, "\"INFINITE_EFFECT_LOOP\"") != NULL,
          "igni audit --dynamic-gate catches INFINITE_EFFECT_LOOP automatically at runtime");
    free(out);

    char bdir[160];
    snprintf(bdir, sizeof(bdir), "%s/build", dir);
    unlink(bin); unlink(src); rmdir(bdir); rmdir(dir);
}

static void test_lint_state_hygiene_rules(const char *igni_bin, int pid) {
    char f_bad[128];
    snprintf(f_bad, sizeof(f_bad), "/tmp/ig_state_hyg_%d.c", pid);
    write_text(f_bad,
        "#include <igni/short.h>\n"
        "static void sb_sync_signals(ig_ctx_t *ctx, app_t *c) {\n"
        "    ig_set(ctx, c->s0, 1);  ig_set(ctx, c->s1, 1);  ig_set(ctx, c->s2, 1);\n"
        "    ig_set(ctx, c->s3, 1);  ig_set(ctx, c->s4, 1);  ig_set(ctx, c->s5, 1);\n"
        "    ig_set(ctx, c->s6, 1);  ig_set(ctx, c->s7, 1);  ig_set(ctx, c->s8, 1);\n"
        "    ig_set(ctx, c->s9, 1);  ig_set(ctx, c->s10, 1); ig_set(ctx, c->s11, 1);\n"
        "    ig_set(ctx, c->s12, 1); ig_set(ctx, c->s13, 1); ig_set(ctx, c->s14, 1);\n"
        "}\n"
        "static void mount_tab(ig_ctx_t *ctx, ig_node_t p, void *ud) {\n"
        "    (void)p; (void)ud;\n"
        "    ig_image_load_url_async(ctx, \"http://example.com/a.png\", 0u, on_img, NULL);\n"
        "    ICON_BUTTON(.on_paint_vec = draw_heart_vec, .a11y_label = \"Like\");\n"
        "}\n"
        "static void mount_app(ig_ctx_t *ctx, ig_sig_t cond, void *ud) {\n"
        "    SHOW(cond, mount_tab, NULL, ud);\n"
        "}\n");

    char *av[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", f_bad, NULL };
    char *out = NULL;
    int rc = run_exec(av, &out);
    CHECK(rc == 1 && out && is_valid_json(out) &&
          strstr(out, "\"SYNC_ADAPTER_MONOLITH\"") != NULL &&
          strstr(out, "igni doc show state-management") != NULL,
          "SYNC_ADAPTER_MONOLITH catches >= 15 signal sync monolith and directs to igni doc show state-management");
    CHECK(out && strstr(out, "\"ASYNC_LOAD_IN_TRANSIENT_SCOPE\"") != NULL,
          "ASYNC_LOAD_IN_TRANSIENT_SCOPE catches bare ig_image_load_url_async inside SHOW mount");
    CHECK(out && strstr(out, "\"CUSTOM_VEC_FOR_BUILTIN_ICON\"") != NULL &&
          strstr(out, "igni doc show ig_icon_t") != NULL,
          "CUSTOM_VEC_FOR_BUILTIN_ICON catches custom heart vector and directs to igni doc show ig_icon_t");
    free(out);
    unlink(f_bad);
}

int main(void) {
    int pid = (int)getpid();
    const char *bins[2] = { "./bin/igni", "./bin/musl/igni" };
    int nbins = (access(bins[1], X_OK) == 0) ? 2 : 1;

    printf("=== Igni v0.5.0-M5 Items 37-38 Anti-Slop Lint, SH011 & Chaos Gate Suite ===\n");
    for (int b = 0; b < nbins; b++) {
        test_lint_coarse_slot_multihop(bins[b], pid + b * 10);
        test_lint_demo_branch_bypass(bins[b], pid + b * 10);
        test_lint_undebounced_input_rpc(bins[b], pid + b * 10);
        test_shader_sh011(bins[b], pid + b * 10);
        test_lint_perf_smell_rules(bins[b], pid + b * 10);
        test_lint_state_hygiene_rules(bins[b], pid + b * 10);
    }
    test_check_bad_menu_and_toasts(pid);
    test_check_bad_menu_orphan_and_shader_jitter(pid);
    test_check_clean_m5_app(pid);
    test_check_runtime_perf_smell_gate(pid);

    printf("test_v5_m5_antislop: %d/%d assertions passed (failures=%d)\n",
           g_pass, g_pass + g_fail, g_fail);
    return g_fail == 0 ? 0 : 1;
}
