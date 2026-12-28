/*
 * Igni — M10 Pure-C11 Agent-Native CLI Toolchain, Causal Trace & SDK Packaging Test Suite
 * Zero Python, zero system()/popen() — direct POSIX fork/execvp + strict RFC 8259 JSON verification.
 */
#define _XOPEN_SOURCE 700

#include <igni/igni.h>
#include "../tools/ig_minipng.h"
#include "../tools/ig_cdp_bridge.h"
#ifndef IGNI_VERSION_TAG
#define IGNI_VERSION_TAG "v" IGNI_VERSION_STRING
#endif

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

static bool j_val(const char **p, int depth);

static bool j_str(const char **p) {
    if (**p != '"') return false;
    (*p)++;
    while (**p && **p != '"') {
        unsigned char c = (unsigned char)**p;
        if (c < 0x20u) return false;
        if (c == '\\') {
            (*p)++;
            char e = **p;
            if (e == '"' || e == '\\' || e == '/' || e == 'b' || e == 'f' || e == 'n' || e == 'r' || e == 't') {
                (*p)++;
            } else if (e == 'u') {
                (*p)++;
                for (int i = 0; i < 4; i++) {
                    if (!isxdigit((unsigned char)**p)) return false;
                    (*p)++;
                }
            } else return false;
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
    else if (isdigit((unsigned char)**p)) {
        while (isdigit((unsigned char)**p)) (*p)++;
    } else return false;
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

static bool j_val(const char **p, int depth) {
    if (depth > 64) return false;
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

/* ==================== Direct POSIX Subprocess Capture ==================== */

typedef struct {
    int    rc;
    char  *out;
    size_t len;
} proc_res_t;

static proc_res_t run_exec(char *const argv[]) {
    proc_res_t r = { -1, NULL, 0u };
    int pfd[2];
    if (pipe(pfd) != 0) return r;
    pid_t pid = fork();
    if (pid < 0) { close(pfd[0]); close(pfd[1]); return r; }
    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGTERM);
        (void)dup2(pfd[1], STDOUT_FILENO);
        (void)dup2(pfd[1], STDERR_FILENO);
        close(pfd[0]); close(pfd[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(pfd[1]);
    size_t cap = 4096u;
    r.out = (char *)malloc(cap);
    if (r.out) {
        r.out[0] = '\0';
        for (;;) {
            if (r.len + 2048u >= cap) {
                cap *= 2u;
                char *nb = (char *)realloc(r.out, cap);
                if (!nb) break;
                r.out = nb;
            }
            ssize_t n = read(pfd[0], r.out + r.len, 2048u);
            if (n <= 0) break;
            r.len += (size_t)n;
            r.out[r.len] = '\0';
        }
    }
    close(pfd[0]);
    int st = 0;
    (void)waitpid(pid, &st, 0);
    r.rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128;
    return r;
}

static void proc_free(proc_res_t *r) {
    free(r->out);
    r->out = NULL;
    r->len = 0u;
}

static bool file_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static void sleep_ms(int ms) {
    struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };
    (void)nanosleep(&ts, NULL);
}

/* ==================== 1. Causal Trace Ring Buffer (Core + CLI) ==================== */

static void test_causal_trace(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "TraceTest", 640.0f, 480.0f, 1.0f);
    ig_sig_t  sig = ig_sig_i32(ctx, 1);

    CHECK(!ig_trace_is_enabled(ctx), "causal trace disabled by default (0 overhead)");
    ig_sig_set_i32(ctx, sig, 2);
    ig_layout_solve(ctx, win);
    CHECK(ig_trace_count(ctx) == 0u && ig_trace_total(ctx) == 0u,
          "disabled trace records 0 events");

    ig_trace_set_enabled(ctx, true);
    CHECK(ig_trace_is_enabled(ctx), "ig_trace_set_enabled turns tracing on");

    ig_node_t box = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, ig_win_root(ctx, win), box);
    ig_sig_set_i32(ctx, sig, 42);
    ig_node_mark_dirty(ctx, box, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    ig_layout_solve(ctx, win);

    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    (void)ig_render_plan_compile(ctx, win, &plan, true);
    ig_render_plan_free(&plan);

    ig_str_buf_t json;
    ig_str_buf_init(&json, ig_alloc_default());
    CHECK(ig_trace_write_json(ctx, &json), "ig_trace_write_json succeeds");
    const char *js = ig_str_buf_cstr(&json);
    CHECK(is_valid_json(js), "ig_trace_write_json emits strictly valid RFC 8259 JSON");
    CHECK(strstr(js, "\"signal_write\"") != NULL &&
          strstr(js, "\"node_dirty\"") != NULL &&
          strstr(js, "\"layout_solve\"") != NULL &&
          strstr(js, "\"render_compile\"") != NULL,
          "causal trace captures signal_write -> node_dirty -> layout_solve -> render_compile");

    /* Ring wrap test (> 300 events) */
    for (int i = 0; i < 300; i++) ig_sig_set_i32(ctx, sig, 100 + i);
    CHECK(ig_trace_count(ctx) == 256u && ig_trace_total(ctx) >= 300u,
          "causal trace ring buffer wraps cleanly at fixed capacity");

    ig_trace_clear(ctx);
    CHECK(ig_trace_count(ctx) == 0u && ig_trace_total(ctx) == 0u,
          "ig_trace_clear resets ring cleanly");

    ig_str_buf_free(&json);
    ig_ctx_destroy(ctx);

    /* CLI --trace-json on igni-hello */
    char *argv[] = { "./bin/igni-hello", "--trace-json", "--size", "640x480", NULL };
    proc_res_t r = run_exec(argv);
    CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
          strstr(r.out, "\"node_dirty\"") != NULL &&
          strstr(r.out, "\"layout_solve\"") != NULL &&
          strstr(r.out, "\"render_compile\"") != NULL,
          "igni-hello --trace-json emits valid causal trace JSON");
    proc_free(&r);
}

/* ==================== 0. Unified `igni` Dispatch, Help, Version & Unknown Subcommand ==================== */

static void test_igni_unified_dispatch(void) {
    {
        char *av[] = { "./bin/igni", "--version", NULL };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "igni " IGNI_VERSION_STRING " (Igni pure-C11 toolchain") != NULL,
              "igni --version prints canonical version banner");
        proc_free(&r);
    }
    {
        char *av[] = { "./bin/igni", "-V", NULL };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "igni " IGNI_VERSION_STRING) != NULL,
              "igni -V prints canonical version banner");
        proc_free(&r);
    }
    {
        char *av[] = { "./bin/igni", "--help", NULL };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "init") != NULL &&
              strstr(r.out, "lint") != NULL &&
              strstr(r.out, "verify") != NULL &&
              strstr(r.out, "audit") != NULL &&
              strstr(r.out, "ctl") != NULL &&
              strstr(r.out, "workbench") != NULL &&
              strstr(r.out, "doc") != NULL &&
              strstr(r.out, "schema") != NULL &&
              strstr(r.out, "doctor") != NULL &&
              strstr(r.out, "learn") != NULL,
              "igni --help lists all 10 unified subcommands");
        proc_free(&r);
    }
    {
        char *av[] = { "./bin/igni", "help", "lint", NULL };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "Usage: igni lint") != NULL,
              "igni help <subcmd> dispatches subcommand --help");
        proc_free(&r);
    }
    {
        char *av[] = { "./bin/igni", "nonexistent_subcmd_xyz", NULL };
        proc_res_t r = run_exec(av);
        CHECK(r.rc != 0 && r.out && strstr(r.out, "unknown command") != NULL,
              "igni <unknown> returns non-zero exit code with helpful message");
        proc_free(&r);
    }
    {
        const char *short_dir = "/tmp/ig_m10_init_shorthand";
        char *rm_av[] = { "rm", "-rf", (char *)short_dir, NULL };
        proc_res_t rm1 = run_exec(rm_av);
        proc_free(&rm1);

        char *av[] = { "./bin/igni", "init", "hello", (char *)short_dir, "--json", NULL };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"template\":\"hello\"") != NULL &&
              file_exists("/tmp/ig_m10_init_shorthand/main.c"),
              "igni init <template> <dir> positional shorthand scaffolds cleanly");
        proc_free(&r);

        proc_res_t rm2 = run_exec(rm_av);
        proc_free(&rm2);
    }
}

/* ==================== 2. igni doc ==================== */

static void test_doc_cli(void) {
    {
        char *argv[] = { "./bin/igni", "doc", "list", "--json", NULL };
        proc_res_t r = run_exec(argv);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"quick-start\"") != NULL &&
              strstr(r.out, "\"buttons\"") != NULL &&
              strstr(r.out, "\"igni-craft\"") != NULL,
              "igni doc list --json emits valid JSON with docs, components & skills");
        proc_free(&r);
    }
    {
        char *argv[] = { "./bin/igni", "doc", "skills", "--json", NULL };
        proc_res_t r = run_exec(argv);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"count\":5") != NULL &&
              strstr(r.out, "igni-craft") != NULL &&
              strstr(r.out, "igni-testing") != NULL &&
              strstr(r.out, "igni-components") != NULL &&
              strstr(r.out, "igni-shaders") != NULL &&
              strstr(r.out, "igni-backends") != NULL,
              "igni doc skills --json discovers all 5 " IGNI_VERSION_TAG " agent skills");
        proc_free(&r);
    }
    {
        char *argv[] = { "./bin/igni", "doc", "show", "buttons", "--json", NULL };
        proc_res_t r = run_exec(argv);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"slug\":\"buttons\"") != NULL &&
              strstr(r.out, "\"props\":[") != NULL,
              "igni doc show buttons --json returns component page & props");
        proc_free(&r);
    }
    {
        char *argv[] = { "./bin/igni", "doc", "show", "Spring Checkbox", "--json", NULL };
        proc_res_t r = run_exec(argv);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"matched_component\":\"Spring Checkbox\"") != NULL,
              "igni doc show <component name> resolves exact component");
        proc_free(&r);
    }
    {
        char *argv[] = { "./bin/igni", "doc", "show", "igni-testing", "--json", NULL };
        proc_res_t r = run_exec(argv);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"kind\":\"skill\"") != NULL &&
              strstr(r.out, "igni audit") != NULL,
              "igni doc show <skill> returns full skill markdown");
        proc_free(&r);
    }
    {
        char *argv[] = { "./bin/igni", "doc", "search", "slider", "--json", NULL };
        proc_res_t r = run_exec(argv);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "Horizontal Slider") != NULL,
              "igni doc search slider --json finds slider components");
        proc_free(&r);
    }
    {
        char *argv[] = { "./bin/gen_api_docs", "--check", NULL };
        proc_res_t r = run_exec(argv);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "up to date") != NULL,
              "gen_api_docs --check confirms site_api_data.h matches core headers (0 drift)");
        if (r.rc != 0 && r.out) fprintf(stderr, "gen_api_docs --check out:\n%s\n", r.out);
        proc_free(&r);
    }
    {
        char *argv[] = { "./bin/igni", "doc", "api", "--json", NULL };
        proc_res_t r = run_exec(argv);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"symbols\":[") != NULL &&
              strstr(r.out, "\"ig_scope_alloc\"") != NULL &&
              strstr(r.out, "\"IG_SHOW\"") != NULL &&
              strstr(r.out, "\"ig_ctx_t\"") != NULL,
              "igni doc api --json emits valid auto-generated C11 API catalog");
        proc_free(&r);
    }
    {
        char *argv[] = { "./bin/igni", "doc", "show", "ig_scope_alloc", "--json", NULL };
        proc_res_t r = run_exec(argv);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"kind\":\"api\"") != NULL &&
              strstr(r.out, "\"name\":\"ig_scope_alloc\"") != NULL &&
              strstr(r.out, "void *ig_scope_alloc(ig_ctx_t *ctx, size_t size)") != NULL &&
              strstr(r.out, "<igni/core/ig_signal.h>") != NULL &&
              strstr(r.out, "\"params\":[") != NULL &&
              strstr(r.out, "\"related\":[") != NULL,
              "igni doc show ig_scope_alloc --json prints exact C11 signature, header, params & related");
        proc_free(&r);
    }
    {
        char *argv[] = { "./bin/igni", "doc", "show", "IG_SHOW", "--json", NULL };
        proc_res_t r = run_exec(argv);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"kind\":\"api\"") != NULL &&
              strstr(r.out, "\"symbol_kind\":\"macro\"") != NULL &&
              strstr(r.out, "\"name\":\"IG_SHOW\"") != NULL,
              "igni doc show IG_SHOW --json resolves auto-generated C11 control-flow macro");
        proc_free(&r);
    }
    {
        char *argv[] = { "./bin/igni", "doc", "search", "ig_scope_alloc", "--json", NULL };
        proc_res_t r = run_exec(argv);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"kind\":\"api\"") != NULL &&
              strstr(r.out, "\"ig_scope_alloc\"") != NULL,
              "igni doc search ig_scope_alloc --json matches API reference symbol");
        proc_free(&r);
    }
    {
        char *argv[] = { "./bin/igni", "doc", "api", "ig_agent_create", "--json", NULL };
        proc_res_t r = run_exec(argv);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"kind\":\"api\"") != NULL &&
              strstr(r.out, "\"name\":\"ig_agent_create\"") != NULL &&
              strstr(r.out, "\"category\":\"AI & Agent\"") != NULL &&
              strstr(r.out, "<igni/core/ig_agent.h>") != NULL,
              "igni doc api ig_agent_create --json resolves AI & Agent API symbol");
        proc_free(&r);
    }
    {
        char *argv[] = { "./bin/igni", "doc", "api", "ig_build_chat_thread", "--json", NULL };
        proc_res_t r = run_exec(argv);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"kind\":\"api\"") != NULL &&
              strstr(r.out, "\"name\":\"ig_build_chat_thread\"") != NULL &&
              strstr(r.out, "\"category\":\"AI & Agent\"") != NULL,
              "igni doc api ig_build_chat_thread --json resolves AI & Agent component builder");
        proc_free(&r);
    }
}

/* ==================== 3. igni doctor & check_sdk_drift ==================== */

static void test_doctor_cli(void) {
    /* 1. Consumer `igni doctor`: toolchain readiness & generic `--wasm` web-shell health */
    {
        char *argv[] = { "./bin/igni", "doctor", "--skip-native-deps", "--json", NULL };
        proc_res_t r = run_exec(argv);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"ok\":true") != NULL &&
              strstr(r.out, "\"toolchain_ok\":true") != NULL &&
              strstr(r.out, "\"version\":\"" IGNI_VERSION_STRING "\"") != NULL,
              "consumer igni doctor --skip-native-deps --json PASS");
        if (r.rc != 0 && r.out) fprintf(stderr, "consumer doctor output:\n%s\n", r.out);
        proc_free(&r);
    }

    if (file_exists("site/igni_site.wasm")) {
        char *argv[] = { "./bin/igni", "doctor", "--wasm", "site", "--skip-native-deps", "--json", NULL };
        proc_res_t r = run_exec(argv);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"ok\":true") != NULL &&
              strstr(r.out, "\"wasm_checked\":true") != NULL &&
              strstr(r.out, "\"issue_count\":0") != NULL,
              "consumer igni doctor --wasm site --skip-native-deps --json PASS");
        if (r.rc != 0 && r.out) fprintf(stderr, "doctor --wasm site output:\n%s\n", r.out);
        proc_free(&r);
    }

    /* 2. Consumer `igni doctor` cleanly rejects internal SDK-only `--check-drift` flag */
    {
        char *argv[] = { "./bin/igni", "doctor", "--check-drift", NULL };
        proc_res_t r = run_exec(argv);
        CHECK(r.rc != 0 && r.out &&
              strstr(r.out, "make check-drift") != NULL,
              "consumer igni doctor --check-drift rejects cleanly with make check-drift guidance");
        proc_free(&r);
    }

    /* 3. Consumer `igni doctor --wasm <dir>` catches broken web-shell (100vh, missing overscroll/visualViewport/wasm) */
    {
        char bad_web[] = "/tmp/ig_m10_bad_web_XXXXXX";
        if (mkdtemp(bad_web)) {
            char html_p[320], js_p[320];
            snprintf(html_p, sizeof(html_p), "%s/index.html", bad_web);
            snprintf(js_p,   sizeof(js_p),   "%s/igni_host.js", bad_web);
            FILE *fp = fopen(html_p, "wb");
            if (fp) { fputs("<style>body{height:100vh;}</style>\n", fp); fclose(fp); }
            fp = fopen(js_p, "wb");
            if (fp) { fputs("function startTouchMomentum(){}\n", fp); fclose(fp); }

            char *argv[] = { "./bin/igni", "doctor", "--wasm", bad_web, "--skip-native-deps", "--json", NULL };
            proc_res_t r = run_exec(argv);
            CHECK(r.rc != 0 && r.out && is_valid_json(r.out) &&
                  strstr(r.out, "\"WEB_STATIC_100VH\"") != NULL &&
                  strstr(r.out, "\"WEB_NO_OVERSCROLL_LOCK\"") != NULL &&
                  strstr(r.out, "\"WEB_NO_VISUAL_VIEWPORT\"") != NULL &&
                  strstr(r.out, "\"WEB_JS_TOUCH_PHYSICS\"") != NULL &&
                  strstr(r.out, "\"WASM_MISSING\"") != NULL,
                  "consumer igni doctor --wasm catches generic web-shell & missing-wasm defects");
            proc_free(&r);
            unlink(html_p);
            unlink(js_p);
            rmdir(bad_web);
        }
    }

    /* 4. Internal SDK maintainer `bin/check_sdk_drift --json` PASS on real repo */
    {
        char *argv[] = { "./bin/check_sdk_drift", "--json", NULL };
        proc_res_t r = run_exec(argv);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"ok\":true") != NULL &&
              strstr(r.out, "\"drift_count\":0") != NULL &&
              strstr(r.out, "\"version\":\"" IGNI_VERSION_STRING "\"") != NULL,
              "bin/check_sdk_drift --json PASS (0 drift, 0 stale Clay/CLI/roadmap/skill refs)");
        if (r.rc != 0 && r.out) fprintf(stderr, "check_sdk_drift output:\n%s\n", r.out);
        proc_free(&r);
    }

    /* Negative check: WEB_HOST_APP_LEAK catches app-specific/Studio symbols across all 4 generic host JS modules */
    char tmp_root[] = "/tmp/ig_m10_host_leak_XXXXXX";
    if (mkdtemp(tmp_root)) {
        char site_dir[320], host_js[360], wgpu_js[360], wgl2_js[360], wos_js[360];
        snprintf(site_dir, sizeof(site_dir), "%s/site", tmp_root);
        snprintf(host_js,  sizeof(host_js),  "%s/igni_host.js",   site_dir);
        snprintf(wgpu_js,  sizeof(wgpu_js),  "%s/igni_webgpu.js", site_dir);
        snprintf(wgl2_js,  sizeof(wgl2_js),  "%s/igni_webgl2.js", site_dir);
        snprintf(wos_js,   sizeof(wos_js),   "%s/igni_web_os.js", site_dir);
        mkdir(site_dir, 0755);
        FILE *fp = fopen(host_js, "wb");
        if (fp) {
            fputs("const visualViewport = 1;\nconst ig_studio_compile_run = 1;\n", fp);
            fclose(fp);
        }
        fp = fopen(wgpu_js, "wb");
        if (fp) { fputs("const studioWorker = 1;\n", fp); fclose(fp); }
        fp = fopen(wgl2_js, "wb");
        if (fp) { fputs("const cc_worker = 1;\n", fp); fclose(fp); }
        fp = fopen(wos_js, "wb");
        if (fp) { fputs("const ollama = 1;\n", fp); fclose(fp); }

        char *neg_argv[] = { "./bin/check_sdk_drift", "--root", tmp_root, "--json", NULL };
        proc_res_t nr = run_exec(neg_argv);
        CHECK(nr.rc != 0 && nr.out &&
              strstr(nr.out, "\"kind\":\"WEB_HOST_APP_LEAK\"") != NULL &&
              strstr(nr.out, "ig_studio_") != NULL &&
              strstr(nr.out, "studioWorker") != NULL &&
              strstr(nr.out, "cc_worker") != NULL &&
              strstr(nr.out, "ollama") != NULL &&
              strstr(nr.out, "site/igni_webgpu.js") != NULL &&
              strstr(nr.out, "site/igni_webgl2.js") != NULL &&
              strstr(nr.out, "site/igni_web_os.js") != NULL,
              "check_sdk_drift flags WEB_HOST_APP_LEAK across all 4 generic host JS modules");
        proc_free(&nr);
        unlink(host_js);
        unlink(wgpu_js);
        unlink(wgl2_js);
        unlink(wos_js);
        rmdir(site_dir);
        rmdir(tmp_root);
    }

    /* Negative check: API_DOCS_COVERAGE_DRIFT, HANDBOOK_LINK_DRIFT, ROADMAP_MODULARITY_AND_STATUS & CONSUMER_SKILL_NO_SDK_DRIFT */
    char api_root[] = "/tmp/ig_m10_api_drift_XXXXXX";
    if (mkdtemp(api_root)) {
        char inc_dir[320], igni_dir[340], core_dir[360], ex_dir[320], site_dir[360], sk_dir[320], sk_c[360];
        char fake_hdr[400], short_hdr[400], nav_hdr[400], docs_hdr[400], api_hdr[400], sk_md[400], ag_md[400];
        snprintf(inc_dir,  sizeof(inc_dir),  "%s/include", api_root);
        snprintf(igni_dir, sizeof(igni_dir), "%s/include/igni", api_root);
        snprintf(core_dir, sizeof(core_dir), "%s/include/igni/core", api_root);
        snprintf(ex_dir,   sizeof(ex_dir),   "%s/examples", api_root);
        snprintf(site_dir, sizeof(site_dir), "%s/examples/flagship_site", api_root);
        snprintf(sk_dir,   sizeof(sk_dir),   "%s/skills", api_root);
        snprintf(sk_c,     sizeof(sk_c),     "%s/skills/igni-craft", api_root);
        snprintf(fake_hdr,  sizeof(fake_hdr),  "%s/ig_fake_widget.h", core_dir);
        snprintf(short_hdr, sizeof(short_hdr), "%s/short.h", igni_dir);
        snprintf(nav_hdr,   sizeof(nav_hdr),   "%s/site_nav_meta.h", site_dir);
        snprintf(docs_hdr,  sizeof(docs_hdr),  "%s/site_docs_data.h", site_dir);
        snprintf(api_hdr,   sizeof(api_hdr),   "%s/site_api_data.h", site_dir);
        snprintf(sk_md,     sizeof(sk_md),     "%s/SKILL.md", sk_c);
        snprintf(ag_md,     sizeof(ag_md),     "%s/AGENTS.md", api_root);
        mkdir(inc_dir, 0755); mkdir(igni_dir, 0755); mkdir(core_dir, 0755);
        mkdir(ex_dir, 0755);  mkdir(site_dir, 0755);
        mkdir(sk_dir, 0755);  mkdir(sk_c, 0755);

        FILE *fp = fopen(fake_hdr, "wb");
        if (fp) {
            fputs("#define IG_FAKE_WIDGET(s) (s)\n", fp);
            fclose(fp);
        }
        fp = fopen(short_hdr, "wb");
        if (fp) {
            fputs("#define FAKE_WIDGET(...) IG_FAKE_WIDGET(__VA_ARGS__)\n", fp);
            fclose(fp);
        }
        fp = fopen(nav_hdr, "wb");
        if (fp) {
            fputs("#define SITE_DOC_COUNT 2u\n"
                  "static const site_slug_meta_t k_site_doc_meta[SITE_DOC_COUNT] = {\n"
                  "    { \"quick-start\", \"Quick\", \"Quick\" },\n"
                  "    { \"api\", \"API\", \"API\" },\n"
                  "};\n", fp);
            fclose(fp);
        }
        fp = fopen(docs_hdr, "wb");
        if (fp) {
            fputs("#define SITE_DOC_COUNT 2u\n"
                  "#define SITE_DOC_HANDBOOK_COUNT 1u\n"
                  "#define SITE_DOC_API_IDX 1u\n", fp);
            fclose(fp);
        }
        fp = fopen(api_hdr, "wb");
        if (fp) {
            fputs("#define SITE_API_SYM_COUNT 1u\n"
                  "/* .name = \"ig_ctx_create\", .header = \"<igni/core/ig_scene.h>\", .chapter_slug = \"broken-slug\" */\n", fp);
            fclose(fp);
        }
        fp = fopen(sk_md, "wb");
        if (fp) {
            fputs("Run igni doctor --check-drift before commit.\n", fp);
            fclose(fp);
        }
        fp = fopen(ag_md, "wb");
        if (fp) {
            fputs("# Incomplete AGENTS\n", fp);
            fclose(fp);
        }

        char *neg_argv[] = { "./bin/check_sdk_drift", "--root", api_root, "--json", NULL };
        proc_res_t nr = run_exec(neg_argv);
        CHECK(nr.rc != 0 && nr.out &&
              strstr(nr.out, "\"kind\":\"API_DOCS_COVERAGE_DRIFT\"") != NULL &&
              strstr(nr.out, "ig_fake_widget.h") != NULL &&
              strstr(nr.out, "IG_FAKE_WIDGET") != NULL &&
              strstr(nr.out, "FAKE_WIDGET") != NULL &&
              strstr(nr.out, "\"kind\":\"HANDBOOK_LINK_DRIFT\"") != NULL &&
              strstr(nr.out, "broken-slug") != NULL &&
              strstr(nr.out, "\"kind\":\"ROADMAP_MODULARITY_AND_STATUS\"") != NULL &&
              strstr(nr.out, "\"kind\":\"CONSUMER_SKILL_NO_SDK_DRIFT\"") != NULL,
              "check_sdk_drift flags API_DOCS_COVERAGE_DRIFT, HANDBOOK_LINK_DRIFT, ROADMAP_MODULARITY_AND_STATUS, and CONSUMER_SKILL_NO_SDK_DRIFT");
        if (nr.rc == 0 || !nr.out || strstr(nr.out, "API_DOCS_COVERAGE_DRIFT") == NULL) {
            fprintf(stderr, "api drift neg output:\n%s\n", nr.out ? nr.out : "");
        }
        proc_free(&nr);
        unlink(fake_hdr); unlink(short_hdr); unlink(nav_hdr); unlink(docs_hdr);
        unlink(api_hdr); unlink(sk_md); unlink(ag_md);
        rmdir(sk_c); rmdir(sk_dir);
        rmdir(core_dir); rmdir(igni_dir); rmdir(inc_dir); rmdir(site_dir); rmdir(ex_dir); rmdir(api_root);
    }
}

/* ==================== 4. ignite-ui-init (hello, dashboard, editor) ==================== */

static void test_init_templates(void) {
    static const char *const k_tmpls[3] = { "hello", "dashboard", "editor" };
    char cwd[512];
    CHECK(getcwd(cwd, sizeof(cwd)) != NULL, "getcwd succeeds");

    for (int i = 0; i < 3; i++) {
        char out_dir[256], app_name[64], main_c[320], app_bin[320];
        snprintf(out_dir, sizeof(out_dir), "/tmp/ig_m10_init_%s", k_tmpls[i]);
        snprintf(app_name, sizeof(app_name), "ig_m10_%s", k_tmpls[i]);
        snprintf(main_c, sizeof(main_c), "%s/main.c", out_dir);
        snprintf(app_bin, sizeof(app_bin), "%s/%s", out_dir, app_name);

        /* Clean previous temp dir if any */
        char *rm_argv[] = { "rm", "-rf", out_dir, NULL };
        proc_res_t rmr = run_exec(rm_argv);
        proc_free(&rmr);

        char *init_argv[] = {
            "./bin/igni", "init", app_name,
            "--template", (char *)k_tmpls[i],
            "--out", out_dir,
            "--igni-dir", cwd,
            "--json", NULL
        };
        proc_res_t ir = run_exec(init_argv);
        CHECK(ir.rc == 0 && ir.out && is_valid_json(ir.out) &&
              strstr(ir.out, "\"ok\":true") != NULL &&
              strstr(ir.out, "\"syntax\":\"short\"") != NULL,
              "igni init scaffolds template cleanly with default <igni/short.h>");
        proc_free(&ir);

        /* Verify default template uses <igni/short.h> idioms */
        {
            FILE *fm = fopen(main_c, "rb");
            char srcbuf[8192] = "";
            if (fm) {
                size_t sn = fread(srcbuf, 1u, sizeof(srcbuf) - 1u, fm);
                srcbuf[sn] = '\0';
                fclose(fm);
            }
            CHECK(strstr(srcbuf, "#include <igni/short.h>") != NULL &&
                  strstr(srcbuf, "STATE(") != NULL &&
                  strstr(srcbuf, "MOUNT_WIN(") != NULL &&
                  strstr(srcbuf, "APP_MAIN(") != NULL,
                  "default scaffolded template uses <igni/short.h>, STATE, MOUNT_WIN, APP_MAIN");
        }

        /* Compile with strict -Wall -Wextra -Werror */
        char *mk_argv[] = { "make", "-C", out_dir, NULL };
        proc_res_t mr = run_exec(mk_argv);
        CHECK(mr.rc == 0 && file_exists(app_bin),
              "scaffolded template compiles cleanly with gcc -Wall -Wextra -Werror");
        if (mr.rc != 0 && mr.out) fprintf(stderr, "make %s failed:\n%s\n", k_tmpls[i], mr.out);
        proc_free(&mr);

        /* Lint with igni lint --json (0 findings!) */
        char *ln_argv[] = { "./bin/igni", "lint", "--json", main_c, NULL };
        proc_res_t lr = run_exec(ln_argv);
        CHECK(lr.rc == 0 && lr.out && is_valid_json(lr.out) && strstr(lr.out, "\"ok\":true") != NULL,
              "scaffolded template passes igni lint --json (0 findings)");
        if (lr.rc != 0 && lr.out) fprintf(stderr, "lint %s failed:\n%s\n", k_tmpls[i], lr.out);
        proc_free(&lr);

        /* Run headless --audit-json (0 issues!) */
        char *au_argv[] = { app_bin, "--size", "960x640", "--audit-json", NULL };
        proc_res_t ar = run_exec(au_argv);
        CHECK(ar.rc == 0 && ar.out && is_valid_json(ar.out) && strstr(ar.out, "\"ok\":true") != NULL,
              "scaffolded template passes headless --audit-json (0 WCAG/overflow issues)");
        if (ar.rc != 0 && ar.out) fprintf(stderr, "audit %s failed:\n%s\n", k_tmpls[i], ar.out);
        proc_free(&ar);

        /* Gate `make verify` PASS (72/72 across viewports x DPI x fonts x themes) for ALL 3 templates */
        char *vf_argv[] = { "make", "-C", out_dir, "verify", NULL };
        proc_res_t vr = run_exec(vf_argv);
        CHECK(vr.rc == 0 && vr.out && strstr(vr.out, "ok: true") != NULL &&
              strstr(vr.out, "passed: 72") != NULL && strstr(vr.out, "failed: 0") != NULL,
              "scaffolded template passes full `make verify` matrix (72/72 with --dpi 1.0,1.25,1.5)");
        if (vr.rc != 0 && vr.out) fprintf(stderr, "verify %s failed:\n%s\n", k_tmpls[i], vr.out);
        proc_free(&vr);

        /* Verify generated Makefile & .gitignore include P1-B3 + P3-B4 hardening */
        char mk_path[320], gi_path[320];
        snprintf(mk_path, sizeof(mk_path), "%s/Makefile", out_dir);
        snprintf(gi_path, sizeof(gi_path), "%s/.gitignore", out_dir);
        FILE *fmk = fopen(mk_path, "rb");
        char mkbuf[8192] = "";
        if (fmk) {
            size_t mn = fread(mkbuf, 1u, sizeof(mkbuf) - 1u, fmk);
            mkbuf[mn] = '\0';
            fclose(fmk);
        }
        FILE *fgi = fopen(gi_path, "rb");
        char gibuf[1024] = "";
        if (fgi) {
            size_t gn = fread(gibuf, 1u, sizeof(gibuf) - 1u, fgi);
            gibuf[gn] = '\0';
            fclose(fgi);
        }
        char rel_entry[96];
        snprintf(rel_entry, sizeof(rel_entry), "%s-release", app_name);
        CHECK(strstr(mkbuf, "share/igni/wasm/wasm_core_unity.o") != NULL &&
              strstr(mkbuf, "build/wasm/wasm_core_unity.o") != NULL &&
              strstr(mkbuf, "--dpi 1.0,1.25,1.5") != NULL &&
              strstr(gibuf, rel_entry) != NULL,
              "generated Makefile checks installed SDK WASM objects + --dpi 1.0,1.25,1.5 and .gitignore includes <app>-release");

        proc_res_t rm2 = run_exec(rm_argv);
        proc_free(&rm2);
    }

    /* v0.5.0-M4 Item 28: Verify --canonical and --blueprint flags in igni init */
    {
        const char *can_dir = "/tmp/ig_m10_init_canonical";
        const char *bp_dir  = "/tmp/ig_m10_init_bp_popout";
        char *rm_c[] = { "rm", "-rf", (char *)can_dir, (char *)bp_dir, NULL };
        proc_res_t rm1 = run_exec(rm_c); proc_free(&rm1);

        char *av_c[] = { "./bin/igni", "init", (char *)can_dir, "--canonical", "--json", NULL };
        proc_res_t rc = run_exec(av_c);
        CHECK(rc.rc == 0 && rc.out && is_valid_json(rc.out) &&
              strstr(rc.out, "\"syntax\":\"canonical\"") != NULL &&
              file_exists("/tmp/ig_m10_init_canonical/main.c"),
              "igni init <dir> --canonical scaffolds <igni/igni.h> template cleanly");
        proc_free(&rc);

        char *av_b[] = { "./bin/igni", "init", (char *)bp_dir, "--blueprint", "utility-popout", "--json", NULL };
        proc_res_t rb = run_exec(av_b);
        CHECK(rb.rc == 0 && rb.out && is_valid_json(rb.out) &&
              strstr(rb.out, "\"blueprint\":\"utility-popout\"") != NULL &&
              file_exists("/tmp/ig_m10_init_bp_popout/main.c"),
              "igni init <dir> --blueprint utility-popout scaffolds cleanly");
        proc_free(&rb);

        proc_res_t rm2 = run_exec(rm_c); proc_free(&rm2);
    }

    /* P2-B1: `igni init --template hello /tmp/...` treats path as out_dir with zero `./tmp` leak in CWD */
    {
        const char *flag_dir = "/tmp/ig_m10_init_tpl_path";
        char *rm_f[] = { "rm", "-rf", (char *)flag_dir, NULL };
        proc_res_t rm1 = run_exec(rm_f); proc_free(&rm1);

        struct stat cwd_tmp_before;
        bool had_cwd_tmp = (stat("./tmp", &cwd_tmp_before) == 0);

        char *av[] = { "./bin/igni", "init", "--template", "hello", (char *)flag_dir, "--json", NULL };
        proc_res_t r = run_exec(av);
        struct stat cwd_tmp_after;
        bool leaked_cwd_tmp = (!had_cwd_tmp && stat("./tmp", &cwd_tmp_after) == 0);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"ok\":true") != NULL &&
              strstr(r.out, "\"app\":\"ig_m10_init_tpl_path\"") != NULL &&
              strstr(r.out, "\"dir\":\"/tmp/ig_m10_init_tpl_path\"") != NULL &&
              file_exists("/tmp/ig_m10_init_tpl_path/main.c") &&
              !leaked_cwd_tmp,
              "P2-B1: igni init --template hello /tmp/... scaffolds to target path with 0 ./tmp CWD leak");
        if (r.rc != 0 && r.out) fprintf(stderr, "init --template path output:\n%s\n", r.out);
        proc_free(&r);

        proc_res_t rm2 = run_exec(rm_f); proc_free(&rm2);
    }

    /* P2-A2: Hostile app name rejection + sanitized derived name with JSON escaping */
    {
        const char *bad_out = "/tmp/ig_m10_hostile_app_out";
        char *rm_b[] = { "rm", "-rf", (char *)bad_out, NULL };
        proc_res_t rm1 = run_exec(rm_b); proc_free(&rm1);

        char *av_bad[] = {
            "./bin/igni", "init", "evil\"name;id\n",
            "--out", (char *)bad_out, "--json", NULL
        };
        proc_res_t rb = run_exec(av_bad);
        CHECK(rb.rc == 2 && rb.out && is_valid_json(rb.out) &&
              strstr(rb.out, "\"ok\":false") != NULL &&
              !file_exists("/tmp/ig_m10_hostile_app_out/main.c"),
              "P2-A2: igni init rejects hostile app_name with rc=2 and valid JSON error");
        proc_free(&rb);

        const char *q_dir = "/tmp/ig_m10_dir\"quote";
        char *rm_q[] = { "rm", "-rf", (char *)q_dir, NULL };
        proc_res_t rmq1 = run_exec(rm_q); proc_free(&rmq1);

        char *av_q[] = { "./bin/igni", "init", "hello", (char *)q_dir, "--json", NULL };
        proc_res_t rq = run_exec(av_q);
        CHECK(rq.rc == 0 && rq.out && is_valid_json(rq.out) &&
              strstr(rq.out, "\"ok\":true") != NULL &&
              strstr(rq.out, "\"app\":\"ig_m10_dir_quote\"") != NULL &&
              strstr(rq.out, "\\\"quote") != NULL,
              "P2-A2: igni init sanitizes derived app_name to [A-Za-z0-9_-] and JSON-escapes quotes in --json output");
        if (rq.rc != 0 && rq.out) fprintf(stderr, "init quote dir output:\n%s\n", rq.out);
        proc_free(&rq);

        proc_res_t rmq2 = run_exec(rm_q); proc_free(&rmq2);
        proc_res_t rm2  = run_exec(rm_b); proc_free(&rm2);
    }

    /* Round 2 P1-1: Block Makefile/shell command injection via --igni-dir & reject overlong target_dir */
    {
        const char *pwn_dir  = "/tmp/ig_m10_pwn_out";
        const char *pwn_file = "/tmp/ig_pwn_test";
        char *rm_pwn[] = { "rm", "-rf", (char *)pwn_dir, (char *)pwn_file, NULL };
        proc_res_t rm1 = run_exec(rm_pwn); proc_free(&rm1);

        char *av_inj[] = {
            "./bin/igni", "init", "hello", (char *)pwn_dir,
            "--igni-dir", "$(shell touch /tmp/ig_pwn_test)",
            "--json", NULL
        };
        proc_res_t ri = run_exec(av_inj);
        CHECK(ri.rc != 0 && ri.out && is_valid_json(ri.out) &&
              strstr(ri.out, "\"ok\":false") != NULL &&
              !file_exists(pwn_file) &&
              !file_exists("/tmp/ig_m10_pwn_out/Makefile"),
              "P1-1: igni init rejects --igni-dir '$(shell touch /tmp/ig_pwn_test)' cleanly with 0 pwn file created");
        if (ri.rc == 0 && ri.out) fprintf(stderr, "init injection output:\n%s\n", ri.out);
        proc_free(&ri);

        char *av_semi[] = {
            "./bin/igni", "init", "hello", (char *)pwn_dir,
            "--igni-dir", "/tmp/bad;touch /tmp/ig_pwn_test",
            "--json", NULL
        };
        proc_res_t rs = run_exec(av_semi);
        CHECK(rs.rc != 0 && rs.out && is_valid_json(rs.out) &&
              strstr(rs.out, "\"ok\":false") != NULL &&
              !file_exists(pwn_file),
              "P1-1: igni init rejects semicolon metacharacter in --igni-dir");
        proc_free(&rs);

        char long_dir[600];
        memcpy(long_dir, "/tmp/ig_long_", 13u);
        memset(long_dir + 13u, 'a', 520u);
        long_dir[533] = '\0';
        char *av_long[] = { "./bin/igni", "init", "hello", long_dir, "--json", NULL };
        proc_res_t rl = run_exec(av_long);
        CHECK(rl.rc != 0 && rl.out && is_valid_json(rl.out) &&
              strstr(rl.out, "\"ok\":false") != NULL,
              "P1-1: igni init rejects >511-byte target_dir instead of silently truncating");
        proc_free(&rl);

        proc_res_t rm2 = run_exec(rm_pwn); proc_free(&rm2);
    }
}

/* ==================== 5. ignite-ui-audit ==================== */

static void test_audit_cli(void) {
    const char *sdir = "/tmp/ig_m10_audit_pngs";
    char *rm_argv[] = { "rm", "-rf", (char *)sdir, NULL };
    proc_res_t rmr = run_exec(rm_argv);
    proc_free(&rmr);

    char *argv[] = {
        "./bin/igni", "audit",
        "--bin", "./bin/igni-hello",
        "--size", "1280x760",
        "--json",
        "--screenshots-dir", (char *)sdir,
        NULL
    };
    proc_res_t r = run_exec(argv);
    CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
          strstr(r.out, "\"ok\":true") != NULL &&
          strstr(r.out, "\"total_issues\":0") != NULL &&
          strstr(r.out, "\"max_roundtrip_pct\":0.0000") != NULL &&
          strstr(r.out, "\"flicker_frames\":0") != NULL,
          "ignite-ui-audit PASS (0 issues, 0.0000% roundtrip, 0 flicker)");
    if (r.rc != 0 && r.out) fprintf(stderr, "audit output:\n%s\n", r.out);
    proc_free(&r);

    CHECK(file_exists("/tmp/ig_m10_audit_pngs/default_dark.png") &&
          file_exists("/tmp/ig_m10_audit_pngs/default_light.png"),
          "ignite-ui-audit exports dark & light screenshots");

    proc_res_t rm2 = run_exec(rm_argv);
    proc_free(&rm2);
}

/* ==================== 6. ignite-ui-learn ==================== */

static void test_learn_cli(void) {
    const char *sample_json = "/tmp/ig_m10_learn_in.json";
    const char *ledger      = "/tmp/ig_m10_learn.jsonl";
    unlink(sample_json);
    unlink(ledger);

    FILE *fp = fopen(sample_json, "wb");
    CHECK(fp != NULL, "create sample failure JSON for ignite-ui-learn");
    if (fp) {
        fputs("{\"ok\":false,\"files\":1,\"findings\":["
              "{\"file\":\"bad.c\",\"line\":10,\"rule\":\"RAW_FIXED_PX\",\"message\":\"Hardcoded layout > 6px\",\"fix\":\"Use ig_rem\"},"
              "{\"file\":\"bad.c\",\"line\":20,\"rule\":\"ICON_BTN_NO_A11Y\",\"message\":\"Missing a11y_label\",\"fix\":\"Add a11y_label\"}"
              "]}\n", fp);
        fclose(fp);
    }

    char *ing1[] = { "./bin/igni", "learn", "ingest", (char *)sample_json, "--ledger", (char *)ledger, "--json", NULL };
    proc_res_t r1 = run_exec(ing1);
    CHECK(r1.rc == 0 && r1.out && is_valid_json(r1.out) &&
          strstr(r1.out, "\"added\":2") != NULL && strstr(r1.out, "\"deduped\":0") != NULL,
          "igni learn ingest adds 2 unique findings to JSONL ledger");
    proc_free(&r1);

    proc_res_t r2 = run_exec(ing1);
    CHECK(r2.rc == 0 && r2.out && is_valid_json(r2.out) &&
          strstr(r2.out, "\"added\":0") != NULL && strstr(r2.out, "\"deduped\":2") != NULL,
          "igni learn ingest deduplicates repeat findings");
    proc_free(&r2);

    char *prop[] = { "./bin/igni", "learn", "propose", "--ledger", (char *)ledger, "--json", NULL };
    proc_res_t rp = run_exec(prop);
    CHECK(rp.rc == 0 && rp.out && is_valid_json(rp.out) &&
          strstr(rp.out, "RAW_FIXED_PX") != NULL &&
          strstr(rp.out, "ICON_BTN_NO_A11Y") != NULL &&
          strstr(rp.out, "skills/igni-craft/SKILL.md") != NULL &&
          strstr(rp.out, "skills/igni-components/SKILL.md") != NULL,
          "ignite-ui-learn propose --json generates concrete SKILL.md & regression test proposals");
    proc_free(&rp);

    unlink(sample_json);
    unlink(ledger);
}

/* ==================== 7. ignite-ui-lint (Multi-Line Lexer + ICON_BTN_NO_A11Y) ==================== */

static void test_lint_cli(void) {
    const char *bad_file = "/tmp/ig_m10_lint_test.c";
    FILE *fp = fopen(bad_file, "wb");
    CHECK(fp != NULL, "create temp C11 lint test file");
    if (fp) {
        fputs(
            "/* Comment mentioning ig_px(99.0f), ig_rgba(1,0,0,1), CLAY(x), fg_muted — MUST be ignored! */\n"
            "static const char *k_str = \"ig_px(99.0f) fg_muted CLAY(x)\";\n"
            "static void test_view(void) {\n"
            "    ig_len_t bad_w = ig_px(\n"
            "        48.0f\n"
            "    );\n"
            "    ig_rgba_t bad_col = ig_rgba(\n"
            "        1.0f, 0.2f, 0.2f, 1.0f\n"
            "    );\n"
            "    IG_ICON_BUTTON(&(ig_icon_btn_t){\n"
            "        .icon = IG_ICON_ZAP,\n"
            "    });\n"
            "    IG_ICON_BUTTON(&(ig_icon_btn_t){\n"
            "        .icon = IG_ICON_ZAP,\n"
            "        .a11y_label = \"Zap action\",\n"
            "    });\n"
            "}\n", fp);
        fclose(fp);
    }

    char *argv[] = { "./bin/igni", "lint", "--json", (char *)bad_file, NULL };
    proc_res_t r = run_exec(argv);
    CHECK(r.rc == 1 && r.out && is_valid_json(r.out) &&
          strstr(r.out, "\"ok\":false") != NULL &&
          strstr(r.out, "\"RAW_FIXED_PX\"") != NULL &&
          strstr(r.out, "\"RAW_COLOR_LIT\"") != NULL &&
          strstr(r.out, "\"ICON_BTN_NO_A11Y\"") != NULL &&
          strstr(r.out, "\"NO_LEGACY_CLAY\"") == NULL &&
          strstr(r.out, "\"DIM_FG_MUTED\"") == NULL,
          "ignite-ui-lint multi-line lexer catches multi-line ig_px/ig_rgba & missing a11y_label with 0 comment/string false positives");
    if (r.out && (r.rc != 1 || strstr(r.out, "NO_LEGACY_CLAY") != NULL)) {
        fprintf(stderr, "lint test output:\n%s\n", r.out);
    }
    proc_free(&r);
    unlink(bad_file);

    /* Verify igni lint also catches struct-free <igni/short.h> ICON_BUTTON missing .a11y_label & px(16) */
    const char *short_bad_file = "/tmp/ig_m10_short_lint_test.c";
    fp = fopen(short_bad_file, "wb");
    if (fp) {
        fputs(
            "#include <igni/short.h>\n"
            "static void short_view(ig_ctx_t *ctx, ig_node_t root) {\n"
            "    MOUNT(ctx, root) {\n"
            "        ROW(.w = px(16)) {\n"
            "            ICON_BUTTON(.icon = IG_ICON_CLOSE);\n"
            "            ICON_BUTTON(.icon = IG_ICON_CLOSE, .a11y_label = \"Close\");\n"
            "        }\n"
            "    }\n"
            "}\n", fp);
        fclose(fp);
    }
    char *sargv[] = { "./bin/igni", "lint", "--json", (char *)short_bad_file, NULL };
    proc_res_t sr = run_exec(sargv);
    CHECK(sr.rc == 1 && sr.out && is_valid_json(sr.out) &&
          strstr(sr.out, "\"RAW_FIXED_PX\"") != NULL &&
          strstr(sr.out, "\"ICON_BTN_NO_A11Y\"") != NULL,
          "igni lint catches struct-free <igni/short.h> ICON_BUTTON missing .a11y_label and px(16)");
    proc_free(&sr);
    unlink(short_bad_file);

    /* Verify CARD_RAW_BORDER negative (flagged), opt-out (passes), clean card (passes),
     * and core component file coverage (ig_components.c checked, ig_theme.c exempt). */
    const char *card_bad_file = "/tmp/ig_m10_card_border_bad.c";
    fp = fopen(card_bad_file, "wb");
    if (fp) {
        fputs(
            "#include <igni/short.h>\n"
            "static void bad_card_view(ig_ctx_t *ctx) {\n"
            "    IG_BOX(&(ig_box_t){\n"
            "        .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f,\n"
            "    }) {}\n"
            "    /* Opt-out must pass */\n"
            "    IG_BOX(&(ig_box_t){\n"
            "        .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_BORDER_SUBTLE, /* ig-lint-ok: test */\n"
            "    }) {}\n"
            "    /* Clean Stonebreak Core card must pass */\n"
            "    IG_BOX(&(ig_box_t){\n"
            "        .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE, .inner_rim = 0.145f,\n"
            "    }) {}\n"
            "    /* Flat short.h BOX() must also catch SURFACE_CARD + BORDER_SUBTLE */\n"
            "    BOX(.bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_BORDER_SUBTLE) {}\n"
            "}\n", fp);
        fclose(fp);
    }
    char *cargv[] = { "./bin/igni", "lint", "--json", (char *)card_bad_file, NULL };
    proc_res_t cr = run_exec(cargv);
    CHECK(cr.rc == 1 && cr.out && is_valid_json(cr.out) &&
          strstr(cr.out, "\"CARD_RAW_BORDER\"") != NULL &&
          strstr(cr.out, "\"line\":3") != NULL &&
          strstr(cr.out, "\"line\":15") != NULL &&
          strstr(cr.out, "\"line\":7") == NULL &&
          strstr(cr.out, "\"line\":11") == NULL,
          "igni lint CARD_RAW_BORDER catches flat IG_BOX and short.h BOX SURFACE_CARD+BORDER_SUBTLE while honoring ig-lint-ok & clean cards");
    proc_free(&cr);
    unlink(card_bad_file);

    /* Core component files (ig_components.c, ig_doc.c, ig_builder.c, ig_shader_playground.c) ARE checked
     * for CARD_RAW_BORDER and DIM_FG_MUTED, while low-level ig_theme.c remains exempt */
    {
        char *mk_dir[] = { "mkdir", "-p", "/tmp/ig_m10_core_lint/src/core", NULL };
        proc_res_t md = run_exec(mk_dir); proc_free(&md);
        const char *fake_comp  = "/tmp/ig_m10_core_lint/src/core/ig_components.c";
        const char *fake_theme = "/tmp/ig_m10_core_lint/src/core/ig_theme.c";
        FILE *cfp = fopen(fake_comp, "wb");
        if (cfp) {
            fputs("static void f(void) { ig_box_t b = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_BORDER_SUBTLE }; (void)th->fg_muted; }\n", cfp);
            fclose(cfp);
        }
        FILE *tfp = fopen(fake_theme, "wb");
        if (tfp) {
            fputs("static void f(void) { (void)th->fg_muted; }\n", tfp);
            fclose(tfp);
        }
        char *comp_av[]  = { "./bin/igni", "lint", "--json", (char *)fake_comp, NULL };
        char *theme_av[] = { "./bin/igni", "lint", "--json", (char *)fake_theme, NULL };
        proc_res_t ccr = run_exec(comp_av);
        proc_res_t ttr = run_exec(theme_av);
        CHECK(ccr.rc == 1 && ccr.out &&
              strstr(ccr.out, "\"CARD_RAW_BORDER\"") != NULL &&
              strstr(ccr.out, "\"DIM_FG_MUTED\"") != NULL,
              "igni lint enforces CARD_RAW_BORDER and DIM_FG_MUTED inside src/core/ig_components.c");
        CHECK(ttr.rc == 0 && ttr.out && strstr(ttr.out, "\"ok\":true") != NULL,
              "igni lint keeps low-level src/core/ig_theme.c exempt from view/component rules");
        proc_free(&ccr);
        proc_free(&ttr);
        char *rm_dir[] = { "rm", "-rf", "/tmp/ig_m10_core_lint", NULL };
        proc_res_t rmd = run_exec(rm_dir); proc_free(&rmd);
    }

    /* Verify repo core components + hello_app + sysmon + notes have 0 findings */
    char *repo_argv[] = {
        "./bin/igni", "lint", "--json",
        "src/core/ig_trace.c",
        "src/core/ig_comp_shared.c",
        "src/core/ig_comp_buttons.c",
        "src/core/ig_comp_sliders.c",
        "src/core/ig_doc.c",
        "src/core/ig_builder.c",
        "src/core/ig_shader_playground.c",
        "include/igni/core/ig_trace.h",
        "examples/hello_app/main.c",
        "examples/sysmon/main.c",
        "examples/notes/main.c",
        NULL
    };
    proc_res_t rr = run_exec(repo_argv);
    CHECK(rr.rc == 0 && rr.out && is_valid_json(rr.out) && strstr(rr.out, "\"ok\":true") != NULL,
          "ignite-ui-lint --json PASS (0 findings on core components + hello/sysmon/notes)");
    proc_free(&rr);
}

/* ==================== 8. ignite-ui-ctl (assertions, batch, trace) ==================== */

static void test_ctl_cli(void) {
    const char *sock = "/tmp/ig_m10_ctl.sock";
    unlink(sock);

    pid_t pid = fork();
    CHECK(pid >= 0, "fork igni-hello for ignite-ui-ctl tests");
    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGTERM);
        FILE *dn = fopen("/dev/null", "wb");
        if (dn) {
            (void)dup2(fileno(dn), STDOUT_FILENO);
            (void)dup2(fileno(dn), STDERR_FILENO);
            fclose(dn);
        }
        char *argv[] = {
            "./bin/igni-hello", "--headless", "--size", "800x600",
            "--ctl-sock", (char *)sock, NULL
        };
        execvp(argv[0], argv);
        _exit(127);
    }

    bool ready = false;
    for (int i = 0; i < 200; i++) {
        char *ping[] = { "./bin/igni", "ctl", "--json", "--sock", (char *)sock, "ping", NULL };
        proc_res_t pr = run_exec(ping);
        bool ok = (pr.rc == 0 && pr.out && strstr(pr.out, "\"ok\":true") != NULL);
        proc_free(&pr);
        if (ok) { ready = true; break; }
        sleep_ms(20);
    }
    CHECK(ready, "igni-hello control socket ready");
    if (ready) {
        struct stat sst;
        CHECK(stat(sock, &sst) == 0 && (sst.st_mode & 0777) == 0600,
              "P1-A1: AF_UNIX control socket enforces strict 0600 permissions");
    }

    if (ready) {
        {
            char *av[] = { "./bin/igni", "ctl", "--json", "--sock", (char *)sock, "assert-audit", NULL };
            proc_res_t r = run_exec(av);
            CHECK(r.rc == 0 && r.out && is_valid_json(r.out) && strstr(r.out, "\"ok\":true") != NULL,
                  "igni ctl assert-audit PASS");
            proc_free(&r);
        }
        {
            char *av[] = { "./bin/igni", "ctl", "--json", "--sock", (char *)sock, "check-flicker", "4", NULL };
            proc_res_t r = run_exec(av);
            CHECK(r.rc == 0 && r.out && is_valid_json(r.out) && strstr(r.out, "\"flicker_frames\":0") != NULL,
                  "igni ctl check-flicker 4 PASS (0 flicker)");
            proc_free(&r);
        }
        {
            char *av[] = { "./bin/igni", "ctl", "--json", "--sock", (char *)sock, "roundtrip-theme", NULL };
            proc_res_t r = run_exec(av);
            CHECK(r.rc == 0 && r.out && is_valid_json(r.out) && strstr(r.out, "\"roundtrip_pct\":0.0000") != NULL,
                  "igni ctl roundtrip-theme PASS (0.0000% drift)");
            proc_free(&r);
        }
        {
            char *av[] = { "./bin/igni", "ctl", "--json", "--sock", (char *)sock, "assert-zero-layout", "theme", "toggle", NULL };
            proc_res_t r = run_exec(av);
            CHECK(r.rc == 0 && r.out && is_valid_json(r.out) && strstr(r.out, "\"delta\":0") != NULL,
                  "igni ctl assert-zero-layout theme toggle PASS (0 layout passes)");
            proc_free(&r);
        }
        {
            char *av[] = { "./bin/igni", "ctl", "--json", "--sock", (char *)sock, "trace", NULL };
            proc_res_t r = run_exec(av);
            CHECK(r.rc == 0 && r.out && is_valid_json(r.out) && strstr(r.out, "\"events\":[") != NULL,
                  "igni ctl trace returns causal trace JSON");
            proc_free(&r);
        }
        {
            const char *bfile = "/tmp/ig_m10_batch.ctl";
            FILE *bf = fopen(bfile, "wb");
            if (bf) {
                fputs("# M10 ctl batch script\n"
                      "theme dark\n"
                      "assert-audit\n"
                      "check-flicker 3\n"
                      "assert-zero-layout theme light\n"
                      "theme dark\n", bf);
                fclose(bf);
            }
            char *av[] = { "./bin/igni", "ctl", "--json", "--sock", (char *)sock, "batch", (char *)bfile, NULL };
            proc_res_t r = run_exec(av);
            CHECK(r.rc == 0 && r.out && strstr(r.out, "\"batch_steps\":5,\"failures\":0") != NULL,
                  "igni ctl batch runs 5-step journey with 0 failures");
            proc_free(&r);
            unlink(bfile);
        }

        {
            char *av[] = { "./bin/igni", "ctl", "--json", "--sock", (char *)sock, "wait-visible", "Toggle Theme", "1000", NULL };
            proc_res_t r = run_exec(av);
            CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
                  strstr(r.out, "\"ok\":true") != NULL &&
                  strstr(r.out, "\"cmd\":\"wait-visible\"") != NULL &&
                  strstr(r.out, "\"label\":\"Toggle Theme\"") != NULL &&
                  strstr(r.out, "\"node\":") != NULL,
                  "igni ctl --sock wait-visible matches multi-word label with valid JSON");
            proc_free(&r);
        }

        char *qv[] = { "./bin/igni", "ctl", "--json", "--sock", (char *)sock, "quit", NULL };
        proc_res_t qr = run_exec(qv);
        proc_free(&qr);
    }

    kill(pid, SIGTERM);
    (void)waitpid(pid, NULL, 0);
    unlink(sock);
}

/* ==================== 9. ignite-ui-schema ==================== */

static void test_schema_cli(void) {
    {
        char *av[] = { "./bin/igni", "schema", "--compact", NULL };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"version\":\"" IGNI_VERSION_STRING "\"") != NULL &&
              strstr(r.out, "ig_scope_alloc") != NULL &&
              strstr(r.out, "igni doc") != NULL &&
              strstr(r.out, "igni learn") != NULL,
              "igni schema --compact emits valid " IGNI_VERSION_TAG " JSON with M9/M10/igni entries");
        proc_free(&r);
    }
    {
        char *av[] = { "./bin/igni", "schema", "--component", "buttons", "--json", NULL };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"count\": 3") != NULL &&
              strstr(r.out, "IG_ICON_BUTTON") != NULL,
              "igni schema --component buttons returns filtered valid JSON");
        proc_free(&r);
    }
    {
        char *av[] = { "./bin/igni", "schema", "--component", "ai-chat", "--json", NULL };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"count\": 3") != NULL &&
              strstr(r.out, "IG_CHAT_THREAD") != NULL &&
              strstr(r.out, "IG_TOOL_STEP") != NULL &&
              strstr(r.out, "IG_CHAT_COMPOSER") != NULL &&
              strstr(r.out, "\"AI & Agent\"") != NULL,
              "igni schema --component ai-chat returns all 3 AI & Agent components");
        proc_free(&r);
    }
    {
        char *av[] = { "./bin/igni", "schema", "--tokens", "--json", NULL };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "IG_PRESET_STONEBREAK_DARK") != NULL &&
              strstr(r.out, "IG_PRESET_STONEBREAK_DARK") != NULL &&
              strstr(r.out, "IG_TOK_FOCUS_RING") != NULL,
              "igni schema --tokens returns valid tokens & presets JSON");
        proc_free(&r);
    }
    {
        char *av[] = { "./bin/igni", "schema", "--cli", "--json", NULL };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"cli\": \"igni\"") != NULL &&
              strstr(r.out, "\"tool_count\": 15") != NULL &&
              strstr(r.out, "\"igni index\"") != NULL &&
              strstr(r.out, "\"igni build\"") != NULL &&
              strstr(r.out, "\"igni run\"") != NULL &&
              strstr(r.out, "\"igni check\"") != NULL &&
              strstr(r.out, "\"igni shader\"") != NULL &&
              strstr(r.out, "--trace-json") != NULL,
              "igni schema --cli returns unified igni CLI + all 15 subcommands & flags");
        proc_free(&r);
    }
    {
        char *av[] = { "./bin/igni", "schema", "--audit-rules", "--json", NULL };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"audit_rule_count\": 21") != NULL &&
              strstr(r.out, "SIBLING_OVERLAP") != NULL &&
              strstr(r.out, "NON_TEXT_CONTRAST") != NULL &&
              strstr(r.out, "FOCUS_RING_CONTRAST") != NULL &&
              strstr(r.out, "FOCUS_OBSCURED") != NULL &&
              strstr(r.out, "HEADING_ORDER") != NULL &&
              strstr(r.out, "DUPLICATE_LABEL") != NULL &&
              strstr(r.out, "SURFACE_UNSEPARATED") != NULL &&
              strstr(r.out, "CARD_CRAFT") != NULL &&
              strstr(r.out, "THEME_LADDER") != NULL &&
              strstr(r.out, "FORM_LABEL_UNBOUND") != NULL &&
              strstr(r.out, "IMAGE_ALT_MISSING") != NULL &&
              strstr(r.out, "IMAGE_BLUR_NO_MIPMAP") != NULL,
              "igni schema --audit-rules returns all 21 WCAG 2.2 AA, layout, visual & design-system audit rules");
        proc_free(&r);
    }
    {
        char *av[] = { "./bin/igni", "doc", "short", NULL };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "auto-generated from include/igni/short.h") != NULL &&
              strstr(r.out, "BUTTON(ig_btn_t): .label") != NULL &&
              strstr(r.out, "BADGE(ig_badge_t): .text") != NULL &&
              strstr(r.out, "SLIDER_V(ig_slider_v_t): .label") != NULL &&
              strstr(r.out, "VIEW(ctx)") != NULL,
              "igni doc short serves source-generated <igni/short.h> reference with live struct fields");
        proc_free(&r);
    }
}

/* ==================== 10. igni verify --json & igni workbench ==================== */

static void test_verify_and_workbench(void) {
    {
        char *av[] = {
            "./bin/igni", "verify", "--json",
            "--bin", "./bin/igni-hello",
            "--view", "default:",
            "--viewports", "310x620,1280x760",
            "--fonts", "12,16",
            "--themes", "dark,light",
            NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"ok\":true") != NULL &&
              strstr(r.out, "\"passed\":8,\"total\":8,\"failed\":0") != NULL,
              "igni verify --json 8/8 matrix PASS with valid JSON summary");
        proc_free(&r);
    }
    {
        char *av[] = {
            "./bin/igni", "workbench",
            "--module", "./build/demo_mod.so",
            "--watch", "examples/workbench_demo/demo_mod.c",
            "--build-cmd", "make build/demo_mod.so",
            "--size", "1040x700",
            "--audit-json",
            NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) && strstr(r.out, "\"ok\":true") != NULL,
              "igni workbench with --watch/--build-cmd & breakpoint toolbar passes headless WCAG audit");
        if (r.rc != 0 && r.out) fprintf(stderr, "workbench output:\n%s\n", r.out);
        proc_free(&r);
    }
}

/* ==================== 11. SDK Packaging (make install DESTDIR=...) ==================== */

static void test_sdk_install(void) {
    const char *dest = "/tmp/ig_m10_pkg";
    char *rm_argv[] = { "rm", "-rf", (char *)dest, NULL };
    proc_res_t rm1 = run_exec(rm_argv);
    proc_free(&rm1);

    char *inst_argv[] = { "make", "install", "DESTDIR=/tmp/ig_m10_pkg", "PREFIX=/usr/local", NULL };
    proc_res_t ir = run_exec(inst_argv);
    CHECK(ir.rc == 0, "make install DESTDIR=/tmp/ig_m10_pkg PREFIX=/usr/local succeeds");
    if (ir.rc != 0 && ir.out) fprintf(stderr, "make install output:\n%s\n", ir.out);
    proc_free(&ir);

    static const char *const k_expected[] = {
        "/tmp/ig_m10_pkg/usr/local/include/igni/igni.h",
        "/tmp/ig_m10_pkg/usr/local/include/igni/core/ig_types.h",
        "/tmp/ig_m10_pkg/usr/local/include/igni/core/ig_trace.h",
        "/tmp/ig_m10_pkg/usr/local/include/igni/core/ig_app.h",
        "/tmp/ig_m10_pkg/usr/local/include/igni/backends/wayland/ig_wayland.h",
        "/tmp/ig_m10_pkg/usr/local/lib/libigni_core.a",
        "/tmp/ig_m10_pkg/usr/local/lib/libigni_native.a",
        "/tmp/ig_m10_pkg/usr/local/lib/libigni.a",
        "/tmp/ig_m10_pkg/usr/local/lib/pkgconfig/igni.pc",
        "/tmp/ig_m10_pkg/usr/local/bin/igni",
        "/tmp/ig_m10_pkg/usr/local/share/igni/skills/igni-craft/SKILL.md",
        "/tmp/ig_m10_pkg/usr/local/share/igni/skills/igni-testing/SKILL.md",
        "/tmp/ig_m10_pkg/usr/local/share/igni/skills/igni-components/SKILL.md",
        "/tmp/ig_m10_pkg/usr/local/share/igni/skills/igni-backends/SKILL.md",
        "/tmp/ig_m10_pkg/usr/local/share/igni/wasm/igni_host.js",
        "/tmp/ig_m10_pkg/usr/local/share/igni/wasm/igni_webgpu.js",
        "/tmp/ig_m10_pkg/usr/local/share/igni/wasm/igni_webgl2.js",
        "/tmp/ig_m10_pkg/usr/local/share/igni/wasm/igni_web_os.js",
    };
    int missing = 0;
    for (size_t i = 0u; i < sizeof(k_expected) / sizeof(k_expected[0]); i++) {
        if (!file_exists(k_expected[i])) {
            fprintf(stderr, "MISSING installed SDK file: %s\n", k_expected[i]);
            missing++;
        }
    }
    CHECK(missing == 0, "all headers, 3 static libs, igni.pc, unified igni CLI & 4 skills installed cleanly");
    CHECK(!file_exists("/tmp/ig_m10_pkg/usr/local/bin/ignite-ui-lint") &&
          !file_exists("/tmp/ig_m10_pkg/usr/local/bin/ignite-ui-verify"),
          "legacy ignite-ui-* binaries are retired and not installed");

    /* Verify igni.pc version matches IGNI_VERSION_STRING */
    FILE *pc = fopen("/tmp/ig_m10_pkg/usr/local/lib/pkgconfig/igni.pc", "rb");
    char pcbuf[1024] = "";
    if (pc) {
        size_t n = fread(pcbuf, 1u, sizeof(pcbuf) - 1u, pc);
        pcbuf[n] = '\0';
        fclose(pc);
    }
    CHECK(strstr(pcbuf, "Version: " IGNI_VERSION_STRING) != NULL && strstr(pcbuf, "-ligni") != NULL,
          "installed igni.pc declares Version: " IGNI_VERSION_STRING " and -ligni");

    proc_res_t rm2 = run_exec(rm_argv);
    proc_free(&rm2);
}

/* ==================== 12. M11c: Playwright-Grade ignite-ui-ctl & Live Hot-Reload Workbench ==================== */

static void test_m11c_playwright_ctl_and_live_workbench(void) {
    const char *p_before = "/tmp/ig_m11c_t_before.png";
    const char *p_after  = "/tmp/ig_m11c_t_after.png";
    const char *p_node   = "/tmp/ig_m11c_t_node.png";
    const char *p_full   = "/tmp/ig_m11c_t_full.png";
    const char *p_wb     = "/tmp/ig_m11c_t_wb.png";
    unlink(p_before); unlink(p_after); unlink(p_node); unlink(p_full); unlink(p_wb);

    /* 1. Full Playwright-grade `ignite-ui-ctl run` journey against Flagship Website */
    {
        char cmd_script[2048];
        snprintf(cmd_script, sizeof(cmd_script),
                 "locators interactive; "
                 "assert-visible \"Igni\"; "
                 "assert-not-visible \"NonexistentWidgetXYZ\"; "
                 "hover-label \"Theme preset picker\"; "
                 "wait 100; "
                 "assert-tooltip-hidden; "
                 "wait 400; "
                 "assert-tooltip-visible \"palettes\"; "
                 "move-sweep 1100 25 200 25 8 20; "
                 "assert-cursor \"Theme preset picker\" pointer; "
                 "scroll-info; "
                 "scroll-to-label \"Target Load\"; "
                 "screenshot %s; "
                 "drag-label \"Target Load\" 0.2 0.85 12; "
                 "screenshot %s; "
                 "assert-pixel-changed %s %s --min-pct 0.01; "
                 "screenshot-node \"Target Load\" %s 16; "
                 "screenshot-full %s; "
                 "scroll-bottom; "
                 "scroll-top; "
                 "clipboard-set \"Ignite C11 Clipboard\"; "
                 "clipboard; "
                 "route \"#/studio\"; "
                 "route; "
                 "theme preset 2; "
                 "assert-audit; "
                 "theme preset 0; "
                 "focus-label \"Studio\"; "
                 "focus; "
                 "assert-audit",
                 p_before, p_after, p_before, p_after, p_node, p_full);

        char *av[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x760",
            "--cmd", cmd_script,
            NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "\"failures\":0") != NULL &&
              strstr(r.out, "\"assert\":\"tooltip-hidden\",\"visible\":false") != NULL &&
              strstr(r.out, "\"assert\":\"tooltip-visible\",\"visible\":true") != NULL &&
              strstr(r.out, "\"assert\":\"cursor\",\"label\":\"Theme preset picker\",\"expected\":\"pointer\",\"actual\":\"pointer\"") != NULL &&
              strstr(r.out, "\"text\":\"Ignite C11 Clipboard\"") != NULL &&
              strstr(r.out, "\"route\":\"#/studio\"") != NULL &&
              strstr(r.out, "\"preset\":2") != NULL,
              "ignite-ui-ctl run executes full Playwright-grade journey on igni-site with 0 failures");
        if (r.rc != 0 && r.out) fprintf(stderr, "m11c site run output:\n%s\n", r.out);
        proc_free(&r);

        CHECK(file_exists(p_before) && file_exists(p_after) &&
              file_exists(p_node) && file_exists(p_full),
              "ignite-ui-ctl screenshot, screenshot-node & stitched screenshot-full write valid PNGs");
    }

    /* 2. Live Hot-Reload Workbench Collaboration: demo_mod.so */
    {
        char cmd_wb[512];
        snprintf(cmd_wb, sizeof(cmd_wb),
                 "workbench-status; locators interactive; click-label \"Increment State\"; "
                 "reload; workbench-status; assert-visible \"Clicks: 1\"; screenshot %s",
                 p_wb);
        char *av[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni", "--subcmd", "workbench",
            "--size", "1040x700",
            "--cmd", cmd_wb,
            "--", "--module", "./build/demo_mod.so",
            NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "\"failures\":0") != NULL &&
              strstr(r.out, "\"reload_gen\":1") != NULL &&
              strstr(r.out, "\"reload_gen\":2") != NULL &&
              file_exists(p_wb),
              "ignite-ui-workbench --headless demo_mod.so responds to workbench-status, locators, reload (state preserved) & screenshot");
        if (r.rc != 0 && r.out) fprintf(stderr, "m11c workbench demo output:\n%s\n", r.out);
        proc_free(&r);
    }

    /* 3. Live Hot-Reload Workbench Collaboration: full Flagship Website module (flagship_site_mod.so) */
    {
        char *av[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni", "--subcmd", "workbench",
            "--size", "1280x760",
            "--cmd", "workbench-status; route \"#/studio\"; locators interactive; reload; workbench-status; route; assert-audit",
            "--", "--module", "./build/flagship_site_mod.so",
            NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "\"failures\":0") != NULL &&
              strstr(r.out, "\"reload_gen\":2") != NULL &&
              strstr(r.out, "\"route\":\"#/studio\"") != NULL,
              "ignite-ui-workbench --headless flagship_site_mod.so hot-reloads full Flagship Site preserving route & 0 audit issues");
        if (r.rc != 0 && r.out) fprintf(stderr, "m11c workbench flagship output:\n%s\n", r.out);
        proc_free(&r);
    }

    /* 4. M11f: Click EVERY Workbench toolbar control (XS/SM/MD/LG/Full, 125%/150%/100%, Reload, Inspector, Theme)
     *    and assert 0 audit issues + OS window viewport stays [1280,760] (never stretched to 340x620!). */
    {
        char *av[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni", "--subcmd", "workbench",
            "--size", "1280x760",
            "--cmd",
            "click-label \"XS\"; locators interactive; assert-audit; "
            "click-label \"SM\"; assert-audit; "
            "click-label \"MD\"; assert-audit; "
            "click-label \"LG\"; assert-audit; "
            "click-label \"Full\"; assert-audit; "
            "click-label \"125%\"; assert-audit; "
            "click-label \"150%\"; assert-audit; "
            "click-label \"100%\"; assert-audit; "
            "click-label \"Reload\"; assert-audit; "
            "click-label \"Inspector\"; assert-audit; "
            "click-label \"Inspector\"; "
            "click-label \"Theme\"; assert-audit; "
            "click-label \"Theme\"; assert-audit",
            "--", "--module", "./build/flagship_site_mod.so",
            NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "\"failures\":0") != NULL &&
              strstr(r.out, "\"viewport\":[1280.0,760.0]") != NULL &&
              strstr(r.out, "\"viewport\":[340") == NULL &&
              strstr(r.out, "\"viewport\":[360") == NULL,
              "m11f: every Workbench toolbar button (XS/SM/MD/LG/Full/125%/150%/100%/Reload/Inspector/Theme) passes with 0 audit issues & preserved [1280,760] viewport");
        if (r.rc != 0 && r.out) fprintf(stderr, "m11f workbench toolbar output:\n%s\n", r.out);
        proc_free(&r);
    }

    /* 4b. Workbench Inspector UX: crosshair cursor, ignore_root toolbar, non-blocking pin, live hover while pinned, Ctrl+Shift+I & Esc sync */
    {
        char *av[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni", "--subcmd", "workbench",
            "--size", "1280x760",
            "--cmd",
            "route \"#/\"; "
            "click-label \"Inspector\"; "
            "assert-visible \"Inspecting\"; "
            "assert-cursor \"Inspecting\" pointer; "
            "assert-cursor \"Benchmarks\" crosshair; "
            "click-label \"Benchmarks\"; "
            "state; "
            "route; "
            "assert-cursor \"Read the Docs\" crosshair; "
            "assert-audit; "
            "assert-cursor \"Inspecting\" pointer; "
            "click-label \"Inspecting\"; "
            "assert-visible --exact \"Inspector\"; "
            "inspect; "
            "assert-cursor \"Benchmarks\" pointer; "
            "key Ctrl+Shift+i; "
            "assert-visible \"Inspecting\"; "
            "key Escape; "
            "assert-visible --exact \"Inspector\"",
            "--", "--module", "./build/flagship_site_mod.so",
            NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "\"failures\":0") != NULL &&
              strstr(r.out, "\"pinned\":{\"node\":") != NULL &&
              strstr(r.out, "\"label\":\"Benchmarks\"}") != NULL &&
              strstr(r.out, "\"route\":\"#/\"") != NULL &&
              strstr(r.out, "\"enabled\":false,\"pinned\":false") != NULL,
              "workbench_inspector_ux: crosshair cursor, toolbar ignore_root, non-blocking pin, live hover, and Ctrl+Shift+I/Esc reactive sync");
        if (r.rc != 0 || !r.out || !strstr(r.out, "\"enabled\":false,\"pinned\":false")) {
            fprintf(stderr, "workbench inspector ux output:\n%s\n", r.out ? r.out : "(null)");
        }
        proc_free(&r);
    }

    /* 5. focus-label prefers interactive focusable nodes over non-focusable text children, and focus synthesizes labels */
    {
        char *av[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-site",
            "--size", "1280x760",
            "--cmd", "focus-label \"Theme preset picker\"; focus; key Enter; focus; key Escape; focus",
            NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "\"failures\":0") != NULL &&
              strstr(r.out, "\"role\":\"button\",\"label\":\"Theme preset picker\"") != NULL &&
              strstr(r.out, "\"role\":\"menuitem\",\"label\":\"Stonebreak Dark\"") != NULL,
              "ctl focus-label resolves focusable button ('Themes' -> Theme preset picker) and focus reports synthesized labels");
        if (r.rc != 0 && r.out) fprintf(stderr, "ctl focus-label output:\n%s\n", r.out);
        proc_free(&r);
    }

    unlink(p_before); unlink(p_after); unlink(p_node); unlink(p_full); unlink(p_wb);
}

/* ==================== 13. M12: Zero-Idle Dir-Watching Workbench & Pinned Inspector State ==================== */

static void test_m12_workbench_dir_watch_and_pinned_state(void) {
    char dir[128], hdr[256], src[256], so[256], sock[128], bcmd[640];
    int pid_me = (int)getpid();
    snprintf(dir,  sizeof(dir),  "/tmp/ig_m12_wb_%d", pid_me);
    snprintf(hdr,  sizeof(hdr),  "%s/sub_banner.h", dir);
    snprintf(src,  sizeof(src),  "%s/dir_mod.c", dir);
    snprintf(so,   sizeof(so),   "%s/dir_mod.so", dir);
    snprintf(sock, sizeof(sock), "/tmp/ig_m12_wb_%d.sock", pid_me);
    unlink(sock);
    (void)mkdir(dir, 0700);

    FILE *hf = fopen(hdr, "wb");
    if (hf) {
        fputs("#define M12_BANNER_TEXT \"DirWatch V1\"\n", hf);
        fclose(hf);
    }
    FILE *sf = fopen(src, "wb");
    if (sf) {
        fputs("#include <igni/igni.h>\n"
              "#include <igni/core/ig_workbench.h>\n"
              "#include \"sub_banner.h\"\n"
              "static void m_mount(ig_ctx_t *ctx, ig_node_t root, void *st) {\n"
              "    (void)st;\n"
              "    IG_MOUNT(ctx, root) {\n"
              "        IG_BOX(&(ig_box_t){ .dir = IG_DIR_COL, .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.5f) }) {\n"
              "            IG_BUTTON(&(ig_btn_t){ .label = M12_BANNER_TEXT, .variant = IG_BTN_SOLID });\n"
              "        }\n"
              "    }\n"
              "}\n"
              "static const ig_workbench_module_t k_mod = {\n"
              "    .abi_version = IGNI_WORKBENCH_ABI_VERSION,\n"
              "    .title = \"M12 DirWatch\",\n"
              "    .state_size = 4u,\n"
              "    .on_mount = m_mount,\n"
              "};\n"
              "const ig_workbench_module_t *ig_workbench_entry(void) { return &k_mod; }\n", sf);
        fclose(sf);
    }

    char *cc_av[] = {
        "gcc", "-std=c11", "-O1", "-fPIC", "-shared",
        "-Iinclude", "-Iinclude/igni/core", src, "-o", so, NULL
    };
    proc_res_t ccr = run_exec(cc_av);
    CHECK(ccr.rc == 0 && file_exists(so), "m12: compiled temporary directory-watched workbench module");
    proc_free(&ccr);

    snprintf(bcmd, sizeof(bcmd),
             "gcc -std=c11 -O1 -fPIC -shared -Iinclude -Iinclude/igni/core %s -o %s",
             src, so);

    pid_t pid = fork();
    if (pid == 0) {
        prctl(PR_SET_PDEATHSIG, SIGTERM);
        char *wb_av[] = {
            "./bin/igni", "workbench",
            "--headless",
            "--size", "960x640",
            "--ctl-sock", sock,
            "--module", so,
            "--watch", dir,
            "--build-cmd", bcmd,
            NULL
        };
        execvp(wb_av[0], wb_av);
        _exit(127);
    }

    bool ready = false;
    for (int i = 0; i < 80; i++) {
        struct stat st;
        if (stat(sock, &st) == 0) {
            char *pv[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "ping", NULL };
            proc_res_t pr = run_exec(pv);
            if (pr.rc == 0 && pr.out && strstr(pr.out, "\"ok\":true")) ready = true;
            proc_free(&pr);
            if (ready) break;
        }
        sleep_ms(25);
    }
    CHECK(ready, "m12: zero-idle directory-watching workbench came online over --ctl-sock");

    if (ready) {
        /* 1. Verify initial state: watch_count==1, idle_timers==0 (ZERO 150ms polling timer!), reload_gen==1 */
        {
            char *sv[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "workbench-status", NULL };
            proc_res_t sr = run_exec(sv);
            CHECK(sr.rc == 0 && sr.out && is_valid_json(sr.out) &&
                  strstr(sr.out, "\"watch_count\":1") != NULL &&
                  strstr(sr.out, "\"idle_timers\":0") != NULL &&
                  strstr(sr.out, "\"reload_gen\":1") != NULL,
                  "m12: workbench reports watch_count=1, idle_timers=0 (0% idle CPU) & reload_gen=1");
            if (sr.rc != 0 || !sr.out || !strstr(sr.out, "\"idle_timers\":0")) {
                fprintf(stderr, "m12 initial workbench-status: %s\n", sr.out ? sr.out : "(null)");
            }
            proc_free(&sr);
        }
        {
            char *av[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "assert-visible", "DirWatch V1", NULL };
            proc_res_t ar = run_exec(av);
            CHECK(ar.rc == 0 && ar.out && strstr(ar.out, "\"ok\":true") != NULL,
                  "m12: initial module renders DirWatch V1");
            proc_free(&ar);
        }

        /* 2. Edit ONLY the sibling header sub_banner.h -> OS poll(inotify_fd) must auto-rebuild + reload! */
        FILE *hf2 = fopen(hdr, "wb");
        if (hf2) {
            fputs("#define M12_BANNER_TEXT \"DirWatch V2\"\n", hf2);
            fclose(hf2);
        }

        bool reloaded = false;
        bool zero_idle_after = false;
        for (int i = 0; i < 60; i++) {
            struct timespec ts = { 0, 50000000L };
            nanosleep(&ts, NULL);
            char *sv[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "workbench-status", NULL };
            proc_res_t sr = run_exec(sv);
            if (sr.rc == 0 && sr.out && strstr(sr.out, "\"reload_gen\":2") != NULL) {
                reloaded = true;
                zero_idle_after = (strstr(sr.out, "\"idle_timers\":0") != NULL);
                proc_free(&sr);
                break;
            }
            proc_free(&sr);
        }
        CHECK(reloaded, "m12: editing sibling .h in watched directory auto-rebuilds & hot-reloads to reload_gen=2");
        CHECK(zero_idle_after, "m12: workbench returns to idle_timers=0 after debounced hot-reload");

        {
            char *av[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "assert-visible", "DirWatch V2", NULL };
            proc_res_t ar = run_exec(av);
            CHECK(ar.rc == 0 && ar.out && strstr(ar.out, "\"ok\":true") != NULL,
                  "m12: hot-reloaded module renders updated header string DirWatch V2");
            proc_free(&ar);
        }

        /* 2b. Coalesce rapid back-to-back saves while async background build is in flight */
        {
            FILE *hf3 = fopen(hdr, "wb");
            if (hf3) { fputs("#define M12_BANNER_TEXT \"DirWatch V3\"\n", hf3); fclose(hf3); }
            sleep_ms(55); /* debounce (40ms) fires -> background build starts */
            FILE *hf4 = fopen(hdr, "wb");
            if (hf4) { fputs("#define M12_BANNER_TEXT \"DirWatch V4\"\n", hf4); fclose(hf4); }

            bool saw_v4 = false;
            bool idle_ok = false;
            for (int i = 0; i < 80; i++) {
                sleep_ms(50);
                char *av[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "assert-visible", "DirWatch V4", NULL };
                proc_res_t ar = run_exec(av);
                if (ar.rc == 0 && ar.out && strstr(ar.out, "\"ok\":true") != NULL) {
                    saw_v4 = true;
                    proc_free(&ar);
                    char *sv[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "workbench-status", NULL };
                    proc_res_t sr = run_exec(sv);
                    idle_ok = (sr.rc == 0 && sr.out && strstr(sr.out, "\"idle_timers\":0") != NULL);
                    proc_free(&sr);
                    break;
                }
                proc_free(&ar);
            }
            CHECK(saw_v4, "m12: mid-build save coalesces cleanly into follow-up async rebuild rendering DirWatch V4");
            CHECK(idle_ok, "m12: workbench returns to idle_timers=0 after coalesced async rebuild");
        }

        /* 3. Pin an element with Inspector and verify `state` JSON includes `"pinned":{...}` */
        {
            char *iv[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "click-label", "Inspector", NULL };
            proc_res_t ir = run_exec(iv);
            proc_free(&ir);

            char *pv[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "click-label", "DirWatch V4", NULL };
            proc_res_t pr = run_exec(pv);
            proc_free(&pr);

            char *stv[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "state", NULL };
            proc_res_t str = run_exec(stv);
            CHECK(str.rc == 0 && str.out && is_valid_json(str.out) &&
                  strstr(str.out, "\"pinned\":{\"node\":") != NULL &&
                  strstr(str.out, "\"kind\":") != NULL &&
                  strstr(str.out, "\"rect\":[") != NULL &&
                  strstr(str.out, "\"label\":") != NULL,
                  "m12: ignite-ui-ctl state JSON includes pinned Inspector summary (node/kind/rect/label)");
            if (!str.out || !strstr(str.out, "\"pinned\":")) {
                fprintf(stderr, "m12 state output: %s\n", str.out ? str.out : "(null)");
            }
            proc_free(&str);
        }

        char *qv[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "quit", NULL };
        proc_res_t qr = run_exec(qv);
        proc_free(&qr);
    }

    kill(pid, SIGTERM);
    (void)waitpid(pid, NULL, 0);
    unlink(sock);
    unlink(hdr);
    unlink(src);
    unlink(so);
    rmdir(dir);
}

static bool report_has_code(const ig_audit_report_t *rep, ig_audit_code_t code) {
    for (uint32_t i = 0u; i < rep->count; i++) {
        if (rep->issues[i].code == code) return true;
    }
    return false;
}

static void test_wcag22_mechanical_and_explorer(void) {
    /* 1. Core Mechanical WCAG 2.2 AA Auditor rules */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "WCAGTest", 800.0f, 600.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);

        /* Reduced motion preference (WCAG 2.3.3) snaps smooth scroll immediately */
        CHECK(!ig_theme_reduced_motion(ctx), "wcag22: reduced_motion defaults to false");
        ig_theme_set_reduced_motion(ctx, true);
        CHECK(ig_theme_reduced_motion(ctx), "wcag22: ig_theme_set_reduced_motion enables reduced motion");

        ig_node_t sc = IG_NODE_NULL;
        ig_node_t btn_cov = IG_NODE_NULL;
        ig_node_t btn_ok  = IG_NODE_NULL;
        ig_node_t obs_bar = IG_NODE_NULL;

        IG_MOUNT(ctx, root) {
            sc = ig_build_scroll(ctx, &(ig_scroll_t){ .scroll_y = true, .fill = true, .pad = ig_pad_rem(1.0f) });
            IG_INTO(sc) {
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
                    /* H1 followed by H4 (dramatic heading level skip -> HEADING_ORDER) */
                    ig_node_t h1 = IG_TEXT("Main Title", &(ig_text_t){ .role = IG_TYPE_H1, .fg_tok = IG_TOK_FG_PRIMARY });
                    ig_a11y_set_role(ctx, h1, IG_A11Y_ROLE_HEADING);
                    ig_a11y_set_heading_level(ctx, h1, 1u);

                    ig_node_t h4 = IG_TEXT("Skipped Heading", &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY });
                    ig_a11y_set_role(ctx, h4, IG_A11Y_ROLE_HEADING);
                    ig_a11y_set_heading_level(ctx, h4, 4u);

                    /* Low-contrast icon (NON_TEXT_CONTRAST) */
                    IG_ICON(IG_ICON_ZAP, &(ig_icon_spec_t){
                        .size_rem = 1.2f, .fg_color = ig_rgba(0.08f, 0.09f, 0.12f, 1.0f)
                    });

                    /* Form control missing programmatic a11y_label (A11Y_LABEL_EMPTY) */
                    ig_node_t bad_tb = ig_build_box(ctx, &(ig_box_t){
                        .w = ig_rem(14.0f), .h = ig_rem(2.4f),
                        .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_BORDER_STRONG, .border_w = 1.0f,
                        .role   = IG_A11Y_ROLE_TEXTBOX,
                    });
                    ig_a11y_set_states(ctx, bad_tb, IG_A11Y_STATE_FOCUSABLE, true);

                    /* Duplicate identical sibling button labels in same container (DUPLICATE_LABEL) */
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f) }) {
                        btn_cov = IG_BUTTON(&(ig_btn_t){ .label = "Action", .variant = IG_BTN_SURFACE });
                        btn_ok  = IG_BUTTON(&(ig_btn_t){ .label = "Action", .variant = IG_BTN_SURFACE });
                    }

                    /* Tall spacer to test reduced-motion smooth scroll snap */
                    IG_BOX(&(ig_box_t){ .w = ig_pct(100.0f), .h = ig_rem(60.0f) }) {}
                }
            }
            /* High-z floating sticky bar overlapping the top 280px to obscure btn_cov */
            obs_bar = ig_build_box(ctx, &(ig_box_t){
                .bg_tok = IG_TOK_SURFACE_ELEVATED, .z_index = 400,
                .a11y_label = "Sticky Overlay",
            });
            {
                ig_layout_in_t oli = ig_layout_in_default();
                oli.pos     = IG_POS_ABSOLUTE;
                oli.inset_x = ig_px(0.0f);
                oli.inset_y = ig_px(0.0f);
                oli.width   = ig_pct(100.0f);
                oli.height  = ig_rem(22.0f);
                ig_node_set_layout(ctx, obs_bar, &oli);
            }
        }
        ig_layout_solve(ctx, win);

        /* Reduced-motion smooth scroll snaps immediately with scroll_anim_active == false */
        CHECK(ig_scroll_by_smooth(ctx, sc, 0.0f, 120.0f), "wcag22: smooth scroll succeeds under reduced motion");
        const ig_layout_out_t *slo = ig_node_get_rect_out(ctx, sc);
        CHECK(slo && slo->scroll_y >= 119.0f && !slo->scroll_anim_active,
              "wcag22: reduced motion snaps smooth scroll immediately without easing tail");
        ig_node_set_scroll(ctx, sc, 0.0f, 0.0f);
        ig_layout_solve(ctx, win);

        /* Focus btn_cov which sits under obs_bar (z=400) */
        ig_focus_set(ctx, btn_cov);
        ig_node_t obs_hit = IG_NODE_NULL;
        CHECK(ig_a11y_check_focus_obscured(ctx, win, btn_cov, &obs_hit) &&
              ig_node_eq(obs_hit, obs_bar),
              "wcag22: ig_a11y_check_focus_obscured detects higher-z unrelated sticky bar covering focus");

        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        CHECK(!ig_audit_window(ctx, win, &rep), "wcag22: intentionally broken scene fails ig_audit_window");
        CHECK(report_has_code(&rep, IG_AUDIT_HEADING_ORDER),
              "wcag22: catches dramatic heading skip H1->H4 (HEADING_ORDER)");
        CHECK(report_has_code(&rep, IG_AUDIT_NON_TEXT_CONTRAST),
              "wcag22: catches low-contrast icon (NON_TEXT_CONTRAST)");
        CHECK(report_has_code(&rep, IG_AUDIT_A11Y_LABEL_EMPTY),
              "wcag22: catches form control missing programmatic a11y_label (A11Y_LABEL_EMPTY)");
        CHECK(report_has_code(&rep, IG_AUDIT_DUPLICATE_LABEL),
              "wcag22: catches duplicate sibling button label in same row (DUPLICATE_LABEL)");
        CHECK(report_has_code(&rep, IG_AUDIT_FOCUS_OBSCURED),
              "wcag22: catches focused control covered by sticky bar (FOCUS_OBSCURED)");

        /* Hide sticky bar -> focus is no longer obscured */
        ig_node_set_display(ctx, obs_bar, IG_DISPLAY_NONE);
        ig_layout_solve(ctx, win);
        CHECK(!ig_a11y_check_focus_obscured(ctx, win, btn_cov, &obs_hit),
              "wcag22: unobstructed focused button returns false from ig_a11y_check_focus_obscured");
        (void)btn_ok;

        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }

    /* 2. igni verify --wcag-200 (WCAG 1.4.4 200% zoom / 28px) */
    {
        char *av[] = {
            "./bin/igni", "verify", "--json",
            "--bin", "./bin/igni-hello",
            "--view", "default:",
            "--viewports", "1280x760",
            "--fonts", "14",
            "--themes", "dark,light",
            "--wcag-200",
            NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"ok\":true") != NULL &&
              strstr(r.out, "\"passed\":4,\"total\":4,\"failed\":0") != NULL,
              "wcag22: ignite-ui-verify --wcag-200 appends 28px (200% zoom) and passes 4/4 on igni-hello");
        if (r.rc != 0 && r.out) fprintf(stderr, "verify --wcag-200 output:\n%s\n", r.out);
        proc_free(&r);
    }

    /* 3. igni audit --explore PASSES on clean igni-hello */
    {
        char *av[] = {
            "./bin/igni", "audit",
            "--bin", "./bin/igni-hello",
            "--explore", "--json", NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"ok\":true") != NULL &&
              strstr(r.out, "\"explore\":true") != NULL &&
              strstr(r.out, "\"defect_count\":0") != NULL,
              "wcag22: ignite-ui-audit --explore PASS (0 defects) on clean igni-hello");
        if (r.rc != 0 && r.out) fprintf(stderr, "explore hello output:\n%s\n", r.out);
        proc_free(&r);
    }

    /* 4. ignite-ui-audit --explore CATCHES an intentionally broken trap + obscured focus app */
    {
        const char *dir  = "/tmp/ig_m10_broken_explore";
        const char *pngs = "/tmp/ig_m10_broken_pngs";
        char *rm_d[] = { "rm", "-rf", (char *)dir, (char *)pngs, NULL };
        proc_res_t rm1 = run_exec(rm_d);
        proc_free(&rm1);
        (void)mkdir(dir, 0755);

        char src[256], bin[256];
        snprintf(src, sizeof(src), "%s/broken.c", dir);
        snprintf(bin, sizeof(bin), "%s/broken_app", dir);

        FILE *fp = fopen(src, "wb");
        CHECK(fp != NULL, "wcag22: create intentionally broken trap+obscured test app source");
        if (fp) {
            fputs(
                "#include <igni/igni.h>\n"
                "typedef struct { ig_node_t trap_box; bool open; } st_t;\n"
                "static void on_open(ig_ev_t *ev, void *ud) {\n"
                "    st_t *s = (st_t *)ud;\n"
                "    s->open = !s->open;\n"
                "    ig_node_set_display(ev->ctx, s->trap_box, s->open ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);\n"
                "    if (s->open) {\n"
                "        ig_focus_trap_push(ev->ctx, s->trap_box, ev->current_target);\n"
                "        (void)ig_focus_first_in(ev->ctx, s->trap_box);\n"
                "    } else {\n"
                "        ig_focus_trap_pop(ev->ctx);\n"
                "    }\n"
                "}\n"
                "static void mount_broken(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
                "    (void)ud;\n"
                "    st_t *s = (st_t *)ig_scope_calloc(ctx, 1u, sizeof(st_t));\n"
                "    IG_MOUNT(ctx, ig_win_root(ctx, win)) {\n"
                "        IG_BOX(&(ig_box_t){ .fill = true, .dir = IG_DIR_COL, .pad = ig_pad_rem(1.5f), .gap = ig_rem(1.0f), .bg_tok = IG_TOK_SURFACE_BASE }) {\n"
                "            IG_BUTTON(&(ig_btn_t){ .label = \"Covered Top Button\", .variant = IG_BTN_SOLID });\n"
                "            IG_BUTTON(&(ig_btn_t){ .label = \"Open Popover\", .variant = IG_BTN_SURFACE, .on_click = on_open, .ud = s });\n"
                "            IG_BUTTON(&(ig_btn_t){ .label = \"Bottom Button\", .variant = IG_BTN_SURFACE });\n"
                "        }\n"
                "        ig_node_t obs = ig_build_box(ctx, &(ig_box_t){\n"
                "            .bg_tok = IG_TOK_SURFACE_CARD, .z_index = 400,\n"
                "            .a11y_label = \"Obscuring Sticky Header\",\n"
                "        });\n"
                "        { ig_layout_in_t li = ig_layout_in_default(); li.pos = IG_POS_ABSOLUTE; li.inset_x = ig_px(0.0f); li.inset_y = ig_px(0.0f); li.width = ig_pct(100.0f); li.height = ig_rem(5.0f); ig_node_set_layout(ctx, obs, &li); }\n"
                "        s->trap_box = ig_build_box(ctx, &(ig_box_t){\n"
                "            .bg_tok = IG_TOK_SURFACE_POPOVER, .border_tok = IG_TOK_BORDER_STRONG, .border_w = 1.0f, .z_index = 500,\n"
                "            .role  = IG_A11Y_ROLE_DIALOG, .a11y_label = \"Broken Non-Modal Trap\",\n"
                "        });\n"
                "        { ig_layout_in_t li = ig_layout_in_default(); li.display = IG_DISPLAY_NONE; li.pos = IG_POS_ABSOLUTE; li.inset_x = ig_rem(10.0f); li.inset_y = ig_rem(10.0f); li.dir = IG_DIR_COL; li.pad = ig_pad_rem(0.75f); li.gap_y = ig_rem(0.5f); ig_node_set_layout(ctx, s->trap_box, &li); }\n"
                "        IG_INTO(s->trap_box) {\n"
                "            IG_BUTTON(&(ig_btn_t){ .label = \"Choice Alpha\", .variant = IG_BTN_GHOST });\n"
                "            IG_BUTTON(&(ig_btn_t){ .label = \"Choice Beta\", .variant = IG_BTN_GHOST });\n"
                "        }\n"
                "    }\n"
                "}\n"
                "int main(int argc, char **argv) {\n"
                "    ig_app_desc_t d = { .title = \"Broken\", .app_id = \"broken\", .default_w = 800, .default_h = 600, .on_mount = mount_broken };\n"
                "    return ig_app_run(&d, argc, argv);\n"
                "}\n", fp);
            fclose(fp);
        }

        /* Compile broken test app against built libigni.a */
        char *cc_av[] = {
            "gcc", "-std=c11", "-O1", "-Iinclude", "-Iinclude/igni/core",
            src, "build/libigni.a", "-o", bin,
            "-lwayland-client", "-lxkbcommon", "-lvulkan", "-lharfbuzz",
            "-lfontconfig", "-lfreetype", "-lpng16", "-lm", NULL
        };
        proc_res_t cr = run_exec(cc_av);
        CHECK(cr.rc == 0 && file_exists(bin), "wcag22: broken test app compiles cleanly");
        if (cr.rc != 0 && cr.out) fprintf(stderr, "broken app cc failed:\n%s\n", cr.out);
        proc_free(&cr);

        if (file_exists(bin)) {
            char *ex_av[] = {
                "./bin/igni", "audit",
                "--bin", bin,
                "--size", "800x600",
                "--explore", "--json",
                "--screenshots-dir", (char *)pngs,
                NULL
            };
            proc_res_t er = run_exec(ex_av);
            CHECK(er.rc == 1 && er.out && is_valid_json(er.out) &&
                  strstr(er.out, "\"ok\":false") != NULL &&
                  strstr(er.out, "\"FOCUS_OBSCURED\"") != NULL &&
                  strstr(er.out, "\"OVERLAY_NONMODAL_TRAP\"") != NULL &&
                  strstr(er.out, "\"repro_steps\":[") != NULL &&
                  strstr(er.out, "\"screenshot\":\"/tmp/ig_m10_broken_pngs/") != NULL,
                  "wcag22: --explore catches BOTH obscured focus (FOCUS_OBSCURED) and non-modal trap (OVERLAY_NONMODAL_TRAP) with JSON repro & PNG screenshot");
            if (!er.out || !strstr(er.out, "FOCUS_OBSCURED") || !strstr(er.out, "OVERLAY_NONMODAL_TRAP")) {
                fprintf(stderr, "broken explore output:\n%s\n", er.out ? er.out : "(null)");
            }
            proc_free(&er);
        }

        proc_res_t rm2 = run_exec(rm_d);
        proc_free(&rm2);
    }
}

/* ==================== 14. Workbench Inline Visual Review Comments (Figma-Style Pins + ctl) ==================== */

static void test_m12_workbench_inline_comments(void) {
    const char *cfile = "/tmp/test_wb_comments.json";
    unlink(cfile);

    /* Session 1: Comment mode cursor, non-activating click -> Composer -> Enter posts #1,
     * JSON metadata, route filtering, drawer Jump across routes, ctl comment-resolve + persistence,
     * and 0 audit issues across Dark & Light (composer, pins+thread, drawer). */
    {
        char *av[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni",
            "--subcmd", "workbench",
            "--size", "1280x760",
            "--cmd",
            /* 1. Toggle Comment mode, verify mutual exclusion with Inspector & crosshair/pointer cursors */
            "route \"#/\"; "
            "click-label \"Inspector\"; "
            "assert-visible \"Inspecting\"; "
            "click-label \"Comment\"; "
            "assert-visible \"Commenting\"; "
            "assert-not-visible \"Inspecting\"; "
            "assert-cursor \"Reload\" pointer; "
            "assert-cursor \"Read the Docs\" crosshair; "
            /* 2. Click app button -> opens Composer WITHOUT navigating away from #/ */
            "click-label \"Read the Docs\"; "
            "assert-visible \"NEW PIN\"; "
            "route; "
            "type \"Tighten button padding by 4px\"; "
            "assert-audit; "
            "key Enter; "
            "assert-visible \"Pins (1)\"; "
            /* 3. Query JSON comments & verify rich target metadata */
            "comments; "
            /* 4. Exit comment mode, open pin #1 thread, audit Dark */
            "click-label \"Commenting\"; "
            "click-label \"Comment #1:\"; "
            "assert-visible \"#1 Open\"; "
            "assert-audit; "
            /* 5. Switch to #/benchmarks -> pin #1 from #/ must be hidden; drop #2 via ctl comment-add */
            "route \"#/benchmarks\"; "
            "assert-not-visible \"Comment #1:\"; "
            "comment-add 640 240 \"Compare median latency column\"; "
            "assert-visible \"Pins (2)\"; "
            /* 6. Open Comments drawer in Light mode, audit 0 issues, and Jump back to #1 on #/ */
            "theme light; "
            "click-label \"Pins (2)\"; "
            "assert-audit; "
            "click-label \"Jump to comment #1\"; "
            "route; "
            "assert-visible \"Comment #1:\"; "
            /* 7. Resolve #1 live via ctl with agent reply -> badge updates to Pins (1), persisted to JSON */
            "comment-resolve 1 \"Fixed in Round 2\"; "
            "assert-visible \"Pins (1)\"; "
            "comments --open; "
            "comments",
            "--", "--module", "./build/flagship_site_mod.so",
            "--comments-file", (char *)cfile,
            NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "\"failures\":0") != NULL &&
              strstr(r.out, "\"actual\":\"crosshair\"") != NULL &&
              strstr(r.out, "\"actual\":\"pointer\"") != NULL,
              "wb-comments: Comment mode switches cursor to crosshair over app, pointer over toolbar & enforces Inspector mutual exclusion");
        CHECK(r.out &&
              strstr(r.out, "\"route\":\"#/\"") != NULL &&
              strstr(r.out, "\"role\":\"link\"") != NULL &&
              strstr(r.out, "\"label\":\"Read the Docs\"") != NULL &&
              strstr(r.out, "\"rect\":[") != NULL &&
              strstr(r.out, "\"text\":\"Tighten button padding by 4px\"") != NULL,
              "wb-comments: clicking app element opens Composer without navigating and Enter posts pin #1 with exact route/role/label/rect/text");
        CHECK(r.out &&
              strstr(r.out, "\"route\":\"#/benchmarks\"") != NULL &&
              strstr(r.out, "\"text\":\"Compare median latency column\"") != NULL,
              "wb-comments: route switch hides other-route pins, comment-add drops pin #2 on #/benchmarks, and drawer Jump navigates back to #/");
        CHECK(r.out &&
              strstr(r.out, "\"resolved\":true") != NULL &&
              strstr(r.out, "\"reply\":\"Fixed in Round 2\"") != NULL &&
              strstr(r.out, "\"open_count\":1") != NULL,
              "wb-comments: comment-resolve updates open count badge live, attaches agent reply & passes 0-issue Dark/Light audit");
        if (r.rc != 0 && r.out) {
            fprintf(stderr, "wb-comments session 1 output:\n%s\n", r.out);
        }
        proc_free(&r);
    }

    /* Verify persisted JSON file is strictly valid RFC 8259 JSON */
    CHECK(file_exists(cfile), "wb-comments: --comments-file JSON persisted to disk");
    {
        FILE *fp = fopen(cfile, "rb");
        if (fp) {
            char buf[8192];
            size_t n = fread(buf, 1u, sizeof(buf) - 1u, fp);
            fclose(fp);
            buf[n] = '\0';
            CHECK(is_valid_json(buf) &&
                  strstr(buf, "\"reply\":\"Fixed in Round 2\"") != NULL &&
                  strstr(buf, "\"resolved\":true") != NULL &&
                  strstr(buf, "\"Read the Docs\"") != NULL,
                  "wb-comments: persisted JSON file is valid RFC 8259 JSON with resolved state & agent reply");
        }
    }

    /* Session 2: Fresh Workbench restart auto-loads persisted comments, supports reopen/delete/clear */
    {
        char *av[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni",
            "--subcmd", "workbench",
            "--size", "1280x760",
            "--cmd",
            "assert-visible \"Pins (1)\"; "
            "comments; "
            "comment-reopen 1; "
            "assert-visible \"Pins (2)\"; "
            "comment-delete 2; "
            "assert-visible \"Pins (1)\"; "
            "comment-clear; "
            "assert-visible \"Pins (0)\"; "
            "assert-audit",
            "--", "--module", "./build/flagship_site_mod.so",
            "--comments-file", (char *)cfile,
            NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "\"failures\":0") != NULL &&
              strstr(r.out, "\"reply\":\"Fixed in Round 2\"") != NULL &&
              strstr(r.out, "\"resolved\":true") != NULL &&
              strstr(r.out, "\"open_count\":0") != NULL,
              "wb-comments: fresh Workbench restart auto-loads persisted comments and supports comment-reopen, comment-delete & comment-clear");
        if (r.rc != 0 && r.out) {
            fprintf(stderr, "wb-comments session 2 output:\n%s\n", r.out);
        }
        proc_free(&r);
    }

    /* Session 3: Non-ASCII \uXXXX + UTF-16 surrogate pair decoding & click-outside dismissal */
    {
        FILE *fp = fopen(cfile, "wb");
        if (fp) {
            fputs("{\"version\":1,\"next_id\":2,\"comments\":[{\"id\":1,\"resolved\":false,\"route\":\"#/\","
                  "\"dark\":true,\"viewport\":{\"w\":1280.0,\"h\":760.0,\"font_px\":14.0},"
                  "\"target\":{\"kind\":\"box\",\"role\":\"link\",\"label\":\"Read the Docs\",\"rect\":[100,200,140,40]},"
                  "\"anchor\":{\"rel_x\":0.5,\"rel_y\":0.5,\"stage_x\":120.0,\"stage_y\":220.0},"
                  "\"text\":\"Caf\\u00e9 \\u2192 \\uD83D\\uDE80 Polish\",\"reply\":\"\",\"snapshot_path\":\"\"}]}\n",
                  fp);
            fclose(fp);
        }
        char *av[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni",
            "--subcmd", "workbench",
            "--size", "1280x760",
            "--cmd",
            /* 1. Verify UTF-8 decoded text in comments JSON */
            "route \"#/\"; "
            "comments; "
            /* 2. Open Drawer, click outside on left edge of canvas -> drawer dismisses */
            "click-label \"Pins (1)\"; "
            "assert-visible \"Comments (1 open)\"; "
            "click 40 300; "
            "assert-not-visible \"Comments (1 open)\"; "
            /* 3. Open Pin #1 thread, click outside -> thread dismisses */
            "click-label \"Comment #1:\"; "
            "assert-visible \"#1 Open\"; "
            "click 1200 700; "
            "assert-not-visible \"#1 Open\"; "
            "assert-audit",
            "--", "--module", "./build/flagship_site_mod.so",
            "--comments-file", (char *)cfile,
            NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "\"failures\":0") != NULL &&
              strstr(r.out, "Caf\xC3\xA9 \xE2\x86\x92 \xF0\x9F\x9A\x80 Polish") != NULL,
              "wb-comments: decodes non-ASCII \\uXXXX + surrogate pairs to valid UTF-8 and dismisses Drawer/Thread on click-outside");
        if (r.rc != 0 && r.out) {
            fprintf(stderr, "wb-comments session 3 output:\n%s\n", r.out);
        }
        proc_free(&r);
    }

    unlink(cfile);
}

/* ==================== 15. Programmatic Benchmark Generator (`gen_benchmarks`) ==================== */

static void test_gen_benchmarks(void) {
    char *chk_av[] = { "./bin/gen_benchmarks", "--check-loc", NULL };
    proc_res_t cr = run_exec(chk_av);
    CHECK(cr.rc == 0 && cr.out && strstr(cr.out, "PASS") != NULL,
          "gen_benchmarks --check-loc passes (site_benchmarks_data.h LOC within 5% of live tree)");
    if (cr.rc != 0 && cr.out) fprintf(stderr, "gen_benchmarks --check-loc failed:\n%s\n", cr.out);
    proc_free(&cr);

    char *ln_av[] = {
        "./bin/igni", "lint", "--json",
        "examples/flagship_site/site_benchmarks_data.h",
        "examples/flagship_site/site_view_benchmarks.h",
        NULL
    };
    proc_res_t lr = run_exec(ln_av);
    CHECK(lr.rc == 0 && lr.out && is_valid_json(lr.out) && strstr(lr.out, "\"ok\":true") != NULL,
          "site_benchmarks_data.h & site_view_benchmarks.h pass igni lint --json (0 findings)");
    if (lr.rc != 0 && lr.out) fprintf(stderr, "benchmarks lint failed:\n%s\n", lr.out);
    proc_free(&lr);
}

/* ==================== 16. Pure-C11 ig_minipng_read_rgba_mem & `igni verify --wasm` ==================== */

static void test_minipng_mem_and_verify_wasm(void) {
    /* 1. Roundtrip ig_minipng_write_rgba -> read bytes -> ig_minipng_read_rgba_mem (0 disk decode!) */
    const char *tmp_png = "/tmp/ig_m10_mem_test.png";
    uint8_t src_px[4u * 2u * 4u];
    for (uint32_t i = 0u; i < 8u; i++) {
        src_px[i * 4u + 0u] = (uint8_t)(20u + i * 25u);
        src_px[i * 4u + 1u] = (uint8_t)(240u - i * 20u);
        src_px[i * 4u + 2u] = (uint8_t)(50u + i * 17u);
        src_px[i * 4u + 3u] = 255u;
    }
    CHECK(ig_minipng_write_rgba(tmp_png, src_px, 4u, 2u),
          "ig_minipng_write_rgba writes 4x2 test PNG");

    FILE *fp = fopen(tmp_png, "rb");
    uint8_t *file_buf = NULL;
    size_t file_len = 0u;
    if (fp) {
        (void)fseek(fp, 0, SEEK_END);
        long sz = ftell(fp);
        rewind(fp);
        if (sz > 0) {
            file_buf = (uint8_t *)malloc((size_t)sz);
            if (file_buf) file_len = fread(file_buf, 1u, (size_t)sz, fp);
        }
        fclose(fp);
    }
    unlink(tmp_png);

    uint32_t dw = 0u, dh = 0u;
    uint8_t *dec_px = NULL;
    bool dec_ok = (file_buf != NULL && file_len > 32u &&
                   ig_minipng_read_rgba_mem(file_buf, file_len, &dw, &dh, &dec_px));
    CHECK(dec_ok && dw == 4u && dh == 2u && dec_px != NULL &&
          memcmp(src_px, dec_px, sizeof(src_px)) == 0,
          "ig_minipng_read_rgba_mem decodes in-memory PNG bytes with exact bit-for-bit RGBA parity");
    free(dec_px);
    free(file_buf);

    /* Reject truncated/corrupt memory buffers safely */
    uint8_t bad_png[16] = { 0 };
    uint8_t *bad_out = NULL;
    uint32_t bw = 0u, bh = 0u;
    CHECK(!ig_minipng_read_rgba_mem(bad_png, sizeof(bad_png), &bw, &bh, &bad_out) && bad_out == NULL,
          "ig_minipng_read_rgba_mem cleanly rejects corrupt/truncated PNG buffer");

    /* P0.2: Valid 1x1 PNG with leading 0-byte IDAT chunk must decode with 0 UBSan memcpy(NULL,..,0) */
    {
        const char *one_png = "/tmp/ig_m10_1x1_zero_idat.png";
        uint8_t px1[4] = { 11u, 22u, 33u, 255u };
        CHECK(ig_minipng_write_rgba(one_png, px1, 1u, 1u), "write 1x1 PNG for 0-byte IDAT test");
        FILE *f1 = fopen(one_png, "rb");
        uint8_t *orig = NULL;
        size_t orig_len = 0u;
        if (f1) {
            (void)fseek(f1, 0, SEEK_END);
            long sz1 = ftell(f1);
            rewind(f1);
            if (sz1 > 33) {
                orig = (uint8_t *)malloc((size_t)sz1);
                if (orig) orig_len = fread(orig, 1u, (size_t)sz1, f1);
            }
            fclose(f1);
        }
        unlink(one_png);
        if (orig && orig_len > 33u) {
            /* Splice 12-byte empty IDAT chunk right after 8-byte sig + 25-byte IHDR (offset 33) */
            static const uint8_t k_zero_idat[12] = {
                0x00, 0x00, 0x00, 0x00, 'I', 'D', 'A', 'T', 0x35, 0xAF, 0x06, 0x1E
            };
            uint8_t *spliced = (uint8_t *)malloc(orig_len + sizeof(k_zero_idat));
            if (spliced) {
                memcpy(spliced, orig, 33u);
                memcpy(spliced + 33u, k_zero_idat, sizeof(k_zero_idat));
                memcpy(spliced + 33u + sizeof(k_zero_idat), orig + 33u, orig_len - 33u);
                uint32_t w1 = 0u, h1 = 0u;
                uint8_t *dec1 = NULL;
                bool ok1 = ig_minipng_read_rgba_mem(spliced, orig_len + sizeof(k_zero_idat), &w1, &h1, &dec1);
                CHECK(ok1 && w1 == 1u && h1 == 1u && dec1 != NULL && memcmp(dec1, px1, 4u) == 0,
                      "P0.2: ig_minipng_read_rgba_mem decodes leading 0-byte IDAT cleanly (0 UBSan UB)");
                free(dec1);

                /* P2.1: Mutate IHDR to color_type=3, bit_depth=16 -> must reject cleanly */
                spliced[24] = 16u; /* bit_depth */
                spliced[25] = 3u;  /* color_type = indexed */
                uint8_t *dec2 = NULL;
                uint32_t w2 = 0u, h2 = 0u;
                CHECK(!ig_minipng_read_rgba_mem(spliced, orig_len + sizeof(k_zero_idat), &w2, &h2, &dec2) &&
                      dec2 == NULL,
                      "P2.1: ig_minipng_read_rgba_mem rejects color_type=3 with bit_depth=16");
                free(spliced);
            }
        }
        free(orig);
    }

    /* P0.1: ig_ws_connect rejects >1024B path cleanly without stack buffer OOB read */
    {
        char huge_path[1502];
        huge_path[0] = '/';
        memset(huge_path + 1, 'a', 1500u);
        huge_path[1501] = '\0';
        ig_ws_t ws;
        memset(&ws, 0, sizeof(ws));
        ws.fd = -1;
        CHECK(!ig_ws_connect(&ws, 1u, huge_path, 200) && ws.fd < 0,
              "P0.1: ig_ws_connect rejects 1500B path cleanly without stack OOB read");
    }

    /* P1.5 + P2.2: HTTP server immediately returns 400 on embedded NUL byte (<500ms) & Base64 padding check */
    {
        ig_http_srv_t srv;
        bool started = ig_http_srv_start(&srv, "/tmp");
        CHECK(started && srv.port > 0u, "P1.5: loopback HTTP server starts cleanly");
        if (started) {
            int sfd = socket(AF_INET, SOCK_STREAM, 0);
            struct sockaddr_in sa;
            memset(&sa, 0, sizeof(sa));
            sa.sin_family = AF_INET;
            sa.sin_port = htons(srv.port);
            sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            double t0 = cdp_now_ms();
            bool got_400 = false;
            if (sfd >= 0 && connect(sfd, (struct sockaddr *)&sa, sizeof(sa)) == 0) {
                const char bad_req[20] = "GET / HTTP/1.1\r\n\0\r\n";
                (void)send(sfd, bad_req, sizeof(bad_req), 0);
                char resp[256];
                memset(resp, 0, sizeof(resp));
                struct pollfd pfd;
                pfd.fd = sfd;
                pfd.events = POLLIN;
                if (poll(&pfd, 1, 500) > 0) {
                    ssize_t r = recv(sfd, resp, sizeof(resp) - 1u, 0);
                    if (r > 0 && strstr(resp, "400 Bad Request") != NULL) got_400 = true;
                }
            }
            if (sfd >= 0) close(sfd);
            double dt = cdp_now_ms() - t0;
            ig_http_srv_stop(&srv);
            CHECK(got_400 && dt < 500.0,
                  "P1.5: HTTP server immediately rejects embedded NUL request with 400 (<500ms, no 3s stall)");
        }
        uint8_t *b64_out = NULL;
        size_t b64_len = 0u;
        CHECK(cdp_b64_decode("SGVsbG8=", 8u, &b64_out, &b64_len) && b64_len == 5u &&
              memcmp(b64_out, "Hello", 5u) == 0,
              "P2.2: cdp_b64_decode decodes valid padded Base64");
        free(b64_out);
        b64_out = NULL;
        CHECK(!cdp_b64_decode("SGVsbG8=AAAA", 12u, &b64_out, &b64_len) && b64_out == NULL,
              "P2.2: cdp_b64_decode rejects trailing non-whitespace data after '=' padding");
    }

    /* 2. CLI validation for `igni verify --wasm` (P0.4 + P1.2 + P2.3) */
    {
        char *av[] = { "./bin/igni", "verify", "--help", NULL };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "--wasm") != NULL &&
              strstr(r.out, "--routes") != NULL &&
              strstr(r.out, "--browser") != NULL &&
              strstr(r.out, "--settled-hash") != NULL &&
              strstr(r.out, "--max-rect-delta") != NULL &&
              strstr(r.out, "--max-mae") != NULL &&
              strstr(r.out, "--max-region-mae") != NULL &&
              strstr(r.out, "--no-zoom-out") != NULL &&
              strstr(r.out, "1-to-1") != NULL,
              "igni verify --help documents all --wasm & --routes parity flags & 1-to-1 viewport/DPI rule");
        proc_free(&r);
    }
    {
        char *av[] = {
            "./bin/igni", "verify", "--bin", "./bin/igni-site",
            "--wasm", "/tmp/ig_nonexistent_site_dir_xyz", "--json", NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc != 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"ok\":false") != NULL &&
              strstr(r.out, "\"passed\":0,\"total\":1,\"failed\":1") != NULL &&
              strstr(r.out, "\"WASM_PARITY_FATAL\"") != NULL &&
              strstr(r.out, "\"WASM_RUNTIME_FAIL\"") == NULL &&
              strstr(r.out, "\"wasm_parity\":{") != NULL,
              "P1.2: igni verify --wasm fatal error reports total=1, failed=1, WASM_PARITY_FATAL & 0 bogus WASM_RUNTIME_FAIL");
        if (r.out && strstr(r.out, "\"WASM_RUNTIME_FAIL\"") != NULL) {
            fprintf(stderr, "P1.2 failure output:\n%s\n", r.out);
        }
        proc_free(&r);
    }
    {
        char *av[] = {
            "./bin/igni", "verify", "--bin", "./bin/igni-site",
            "--wasm", "./site", "--browser", "bogus_engine", NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 2 && r.out && strstr(r.out, "invalid --browser") != NULL,
              "igni verify --wasm rejects invalid --browser mode with exit code 2");
        proc_free(&r);
    }
    {
        char *av[] = {
            "./bin/igni", "verify", "--bin", "./bin/igni-site",
            "--wasm", "./site", "--require-webgu", NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 2 && r.out && strstr(r.out, "unknown option") != NULL,
              "P0.4: igni verify rejects typo flag --require-webgu with exit code 2");
        proc_free(&r);
    }
    {
        char *av[] = {
            "./bin/igni", "verify", "--bin", "./bin/igni-site", "--wasm", NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 2 && r.out && strstr(r.out, "requires a value") != NULL,
              "P0.4: igni verify rejects missing --wasm directory value with exit code 2");
        proc_free(&r);
    }
    {
        char *av[] = {
            "./bin/igni", "verify", "--bin", "./bin/igni-site",
            "--wasm", "./site", "--max-mae", "nope", NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 2 && r.out && strstr(r.out, "invalid --max-mae") != NULL,
              "P2.3: igni verify rejects non-numeric --max-mae with exit code 2");
        proc_free(&r);
    }
    {
        char *av[] = {
            "./bin/igni", "verify", "--bin", "./bin/igni-site",
            "--wasm", "./site", "--viewports", "1280x720@abc", NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 2 && r.out && strstr(r.out, "invalid @DPR") != NULL,
              "P2.3: igni verify rejects invalid @DPR suffix with exit code 2");
        proc_free(&r);
    }
    /* Zero-browser CLI validation for `--routes` alongside `--wasm` */
    {
        char *av1[] = {
            "./bin/igni", "verify", "--bin", "./bin/igni-site",
            "--view", "home:", "--routes", "/,#/manifesto", NULL
        };
        proc_res_t r1 = run_exec(av1);
        CHECK(r1.rc == 2 && r1.out && strstr(r1.out, "--routes requires --wasm") != NULL,
              "igni verify rejects --routes without --wasm with exit code 2");
        proc_free(&r1);

        char *av2[] = {
            "./bin/igni", "verify", "--bin", "./bin/igni-site",
            "--wasm", "./site", "--routes", NULL
        };
        proc_res_t r2 = run_exec(av2);
        CHECK(r2.rc == 2 && r2.out && strstr(r2.out, "requires a value") != NULL,
              "igni verify rejects missing --routes value with exit code 2");
        proc_free(&r2);

        char *av3[] = {
            "./bin/igni", "verify", "--bin", "./bin/igni-site",
            "--wasm", "./site", "--routes", " , , ", NULL
        };
        proc_res_t r3 = run_exec(av3);
        CHECK(r3.rc == 2 && r3.out && strstr(r3.out, "at least one non-empty route") != NULL,
              "igni verify rejects empty --routes CSV with exit code 2");
        proc_free(&r3);

        /* Verify HTTP server request logging & chunk hit detection (0 browser) */
        const char *hdir = "/tmp/ig_m10_http_chunk_log";
        char *rm_h[] = { "rm", "-rf", (char *)hdir, NULL };
        proc_res_t rmh1 = run_exec(rm_h); proc_free(&rmh1);
        char cdir[256], cfile[300];
        snprintf(cdir, sizeof(cdir), "%s/chunks", hdir);
        snprintf(cfile, sizeof(cfile), "%s/igni_site_docs.wasm", cdir);
        (void)mkdir(hdir, 0755);
        (void)mkdir(cdir, 0755);
        FILE *cfp = fopen(cfile, "wb");
        if (cfp) {
            static const uint8_t k_wasm_hdr[8] = { 0x00u, 'a', 's', 'm', 0x01u, 0x00u, 0x00u, 0x00u };
            (void)fwrite(k_wasm_hdr, 1u, sizeof(k_wasm_hdr), cfp);
            fclose(cfp);
        }

        ig_http_srv_t hsrv;
        bool hok = ig_http_srv_start(&hsrv, hdir);
        CHECK(hok && hsrv.port > 0u, "loopback HTTP server starts for chunk-log unit test");
        if (hok) {
            const char *reqs[2] = {
                "GET /chunks/igni_site_docs.wasm HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n",
                "GET /chunks/missing.wasm HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n"
            };
            for (int qi = 0; qi < 2; qi++) {
                int sfd = socket(AF_INET, SOCK_STREAM, 0);
                struct sockaddr_in sa;
                memset(&sa, 0, sizeof(sa));
                sa.sin_family = AF_INET;
                sa.sin_port = htons(hsrv.port);
                sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
                if (sfd >= 0 && connect(sfd, (struct sockaddr *)&sa, sizeof(sa)) == 0) {
                    (void)send(sfd, reqs[qi], strlen(reqs[qi]), 0);
                    char rbuf[512];
                    while (recv(sfd, rbuf, sizeof(rbuf), 0) > 0) {}
                }
                if (sfd >= 0) close(sfd);
            }
            int ok200 = 0, cerr = 0;
            ig_http_srv_count_chunk_hits(&hsrv, 0, &ok200, &cerr);
            char chunks[4][96];
            int nc = ig_http_srv_copy_unique_chunks(&hsrv, chunks, 4);
            char ferr[256] = "";
            bool has_fe = ig_http_srv_first_error(&hsrv, 0, ferr, sizeof(ferr));
            CHECK(ok200 == 1 && cerr == 1 && ig_http_srv_error_count(&hsrv) == 1 &&
                  nc == 1 && strcmp(chunks[0], "igni_site_docs.wasm") == 0 &&
                  has_fe && strstr(ferr, "404") != NULL && strstr(ferr, "missing.wasm") != NULL,
                  "loopback HTTP server accurately logs 200 chunk hits, unique chunk names & 404 chunk errors");
            ig_http_srv_stop(&hsrv);
        }
        proc_res_t rmh2 = run_exec(rm_h); proc_free(&rmh2);
    }

    /* 3. Live `igni verify --wasm` parity test on igni-site when Chromium & site WASM exist */
    bool has_chr = (access("/usr/lib/chromium/chromium", X_OK) == 0 ||
                    access("/usr/bin/chromium", X_OK) == 0 ||
                    access("/usr/bin/google-chrome", X_OK) == 0);
    if (has_chr && file_exists("./site/igni_site.wasm") && file_exists("./bin/igni-site")) {
        char *av[] = {
            "./bin/igni", "verify", "--json",
            "--bin", "./bin/igni-site",
            "--wasm", "./site",
            "--browser", "chromium",
            "--viewports", "1280x720,390x844",
            "--dpi", "1.0,2.0",
            NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"ok\":true") != NULL &&
              strstr(r.out, "\"wasm_parity\":{\"ok\":true") != NULL &&
              strstr(r.out, "\"zoom_out\":{\"enabled\":true,\"ok\":true") != NULL &&
              strstr(r.out, "\"visual\":{\"enabled\":true,\"ok\":true") != NULL,
              "igni verify --wasm --json live Native-vs-Browser parity PASS on igni-site");
        if (r.rc != 0 && r.out) fprintf(stderr, "verify --wasm output:\n%s\n", r.out);
        proc_free(&r);
    }
}

static char *read_file_text(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 0) { fclose(fp); return NULL; }
    rewind(fp);
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return NULL; }
    size_t rd = sz > 0 ? fread(buf, 1u, (size_t)sz, fp) : 0u;
    fclose(fp);
    buf[rd] = '\0';
    return buf;
}

static void test_igni_shader_cli(void) {
    const char *dir = "/tmp/ig_m10_shader_test";
    char *rm_av[] = { "rm", "-rf", (char *)dir, NULL };
    proc_res_t rm1 = run_exec(rm_av);
    proc_free(&rm1);
    (void)mkdir(dir, 0755);

    char f_init[256], f_hdr[256], f_bad[256], f_c[256], f_bin[256];
    snprintf(f_init, sizeof(f_init), "%s/starter.frag", dir);
    snprintf(f_hdr,  sizeof(f_hdr),  "%s/starter.h",    dir);
    snprintf(f_bad,  sizeof(f_bad),  "%s/broken.frag",  dir);
    snprintf(f_c,    sizeof(f_c),    "%s/smoke.c",      dir);
    snprintf(f_bin,  sizeof(f_bin),  "%s/smoke_bin",    dir);

    /* 1. igni shader --help */
    {
        char *av[] = { "./bin/igni", "shader", "--help", NULL };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "igni shader init") != NULL &&
              strstr(r.out, "igni shader check") != NULL &&
              strstr(r.out, "igni shader compile") != NULL,
              "igni shader --help prints init/check/compile usage");
        proc_free(&r);
    }

    /* 2. igni shader init -> igni shader check --json -> igni shader compile --json */
    {
        char *av[] = { "./bin/igni", "shader", "init", f_init, NULL };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && file_exists(f_init), "igni shader init scaffolds starter.frag");
        proc_free(&r);
    }
    {
        char *av[] = { "./bin/igni", "shader", "check", "--json", f_init, NULL };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"ok\":true") != NULL && strstr(r.out, "\"errors\":0") != NULL,
              "igni shader check --json passes on starter.frag");
        proc_free(&r);
    }
    {
        char *av[] = {
            "./bin/igni", "shader", "compile", "--json", f_init,
            "--out", f_hdr, "--prefix", "starter_fx", NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) && file_exists(f_hdr) &&
              strstr(r.out, "\"ok\":true") != NULL &&
              strstr(r.out, "\"deflate\":true") != NULL,
              "igni shader compile --json emits DEFLATE-packed header cleanly");
        proc_free(&r);
    }

    /* 3. Compile & run C11 consumer of generated header to verify core inflate roundtrip */
    {
        FILE *fp = fopen(f_c, "wb");
        if (fp) {
            fprintf(fp,
                    "#include <igni/igni.h>\n"
                    "#include <stdio.h>\n"
                    "#include \"starter.h\"\n"
                    "int main(void) {\n"
                    "    ig_ctx_t *ctx = ig_ctx_create();\n"
                    "    ig_shader_desc_t d = ig_shader_desc_starter_fx(\"test.starter\");\n"
                    "    ig_shader_t sh = ig_shader_register(ctx, &d);\n"
                    "    const ig_shader_desc_t *got = ig_shader_get_desc(ctx, sh);\n"
                    "    int ok = (got && got->spirv_words && got->spirv_word_count > 10u && got->spirv_words[0] == 0x07230203u);\n"
                    "    ig_ctx_destroy(ctx);\n"
                    "    return ok ? 0 : 1;\n"
                    "}\n");
            fclose(fp);
        }
        char inc_dir[280];
        snprintf(inc_dir, sizeof(inc_dir), "-I%s", dir);
        char *cc_av[] = {
            "gcc", "-std=c11", "-Wall", "-Wextra", "-Werror",
            "-Iinclude", "-Iinclude/igni/core", inc_dir,
            f_c, "build/libigni_core.a", "-o", f_bin, "-lm", NULL
        };
        proc_res_t cr = run_exec(cc_av);
        CHECK(cr.rc == 0 && file_exists(f_bin), "generated starter.h compiles cleanly under -std=c11 -Werror");
        proc_free(&cr);
        if (file_exists(f_bin)) {
            char *rv[] = { f_bin, NULL };
            proc_res_t rr = run_exec(rv);
            CHECK(rr.rc == 0, "generated starter.h inflates valid SPIR-V magic 0x07230203 via ig_shader_register()");
            proc_free(&rr);
        }
    }

    /* 4. Check all 6 flagship shaders pass `igni shader check --json` */
    {
        char *av[] = {
            "./bin/igni", "shader", "check", "--json",
            "examples/flagship_site/shaders/stage_dots.frag",
            "examples/flagship_site/shaders/stonebreak_bg.frag",
            "examples/flagship_site/shaders/nocturne_hero.frag",
            "examples/flagship_site/shaders/music_viz.frag",
            "examples/flagship_site/shaders/scale_blackhole.frag",
            "examples/flagship_site/shaders/playground_waves.frag",
            NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"ok\":true") != NULL && strstr(r.out, "\"files\":6") != NULL,
              "igni shader check --json passes on all 6 flagship shaders");
        proc_free(&r);
    }

    /* 4b. --embed-source and --wasm-from-glsl options */
    {
        char f_emb[256], f_wfg[256], f_wfg_c[256], f_wfg_bin[256], f_bad_out[256];
        snprintf(f_emb,     sizeof(f_emb),     "%s/starter_emb.h",   dir);
        snprintf(f_wfg,     sizeof(f_wfg),     "%s/starter_wfg.h",   dir);
        snprintf(f_wfg_c,   sizeof(f_wfg_c),   "%s/smoke_wfg.c",     dir);
        snprintf(f_wfg_bin, sizeof(f_wfg_bin), "%s/smoke_wfg_bin",   dir);
        snprintf(f_bad_out, sizeof(f_bad_out), "%s/broken_wfg.h",    dir);

        char *emb_av[] = {
            "./bin/igni", "shader", "compile", "--json", f_init,
            "--out", f_emb, "--prefix", "starter_emb", "--embed-source", NULL
        };
        proc_res_t er = run_exec(emb_av);
        char *emb_txt = read_file_text(f_emb);
        CHECK(er.rc == 0 && er.out && is_valid_json(er.out) &&
              strstr(er.out, "\"embed_source\":true") != NULL &&
              strstr(er.out, "\"wasm_from_glsl\":false") != NULL &&
              emb_txt != NULL &&
              strstr(emb_txt, "k_starter_emb_glsl450") != NULL &&
              strstr(emb_txt, ".glsl450_src") != NULL &&
              strstr(emb_txt, "k_starter_emb_wgsl") != NULL &&
              strstr(emb_txt, "k_starter_emb_webgl2") != NULL,
              "igni shader compile --embed-source embeds glsl450_src alongside WGSL/WebGL2");
        free(emb_txt);
        proc_free(&er);

        char *wfg_av[] = {
            "./bin/igni", "shader", "compile", "--json", f_init,
            "--out", f_wfg, "--prefix", "starter_wfg", "--wasm-from-glsl", NULL
        };
        proc_res_t wr = run_exec(wfg_av);
        char *wfg_txt = read_file_text(f_wfg);
        CHECK(wr.rc == 0 && wr.out && is_valid_json(wr.out) &&
              strstr(wr.out, "\"embed_source\":true") != NULL &&
              strstr(wr.out, "\"wasm_from_glsl\":true") != NULL &&
              wfg_txt != NULL &&
              strstr(wfg_txt, "k_starter_wfg_glsl450") != NULL &&
              strstr(wfg_txt, ".glsl450_src") != NULL &&
              strstr(wfg_txt, "k_starter_wfg_wgsl") == NULL &&
              strstr(wfg_txt, "k_starter_wfg_webgl2") == NULL,
              "igni shader compile --wasm-from-glsl omits WGSL/WebGL2 arrays and keeps glsl450_src");
        free(wfg_txt);
        proc_free(&wr);

        /* Compile & run C11 consumer using ig_shader_register_glsl() on --wasm-from-glsl header */
        FILE *fp = fopen(f_wfg_c, "wb");
        if (fp) {
            fprintf(fp,
                    "#include <igni/igni.h>\n"
                    "#include <string.h>\n"
                    "#include \"starter_wfg.h\"\n"
                    "int main(void) {\n"
                    "    ig_ctx_t *ctx = ig_ctx_create();\n"
                    "    ig_shader_desc_t d = ig_shader_desc_starter_wfg(\"test.wfg\");\n"
                    "    char err[128] = \"\";\n"
                    "    ig_shader_t sh = ig_shader_register_glsl(ctx, &d, err, sizeof(err));\n"
                    "    const ig_shader_desc_t *got = ig_shader_get_desc(ctx, sh);\n"
                    "    int ok = (got && got->glsl450_src && strstr(got->glsl450_src, \"#version 450\") != NULL &&\n"
                    "              got->spirv_words && got->spirv_word_count > 10u && got->spirv_words[0] == 0x07230203u);\n"
                    "    ig_ctx_destroy(ctx);\n"
                    "    return ok ? 0 : 1;\n"
                    "}\n");
            fclose(fp);
        }
        char inc_dir[280];
        snprintf(inc_dir, sizeof(inc_dir), "-I%s", dir);
        char *cc_av[] = {
            "gcc", "-std=c11", "-Wall", "-Wextra", "-Werror",
            "-Iinclude", "-Iinclude/igni/core", inc_dir,
            f_wfg_c, "build/libigni_core.a", "-o", f_wfg_bin, "-lm", NULL
        };
        proc_res_t cr = run_exec(cc_av);
        CHECK(cr.rc == 0 && file_exists(f_wfg_bin),
              "--wasm-from-glsl header compiles cleanly under -std=c11 -Werror with ig_shader_register_glsl()");
        proc_free(&cr);
        if (file_exists(f_wfg_bin)) {
            char *rv[] = { f_wfg_bin, NULL };
            proc_res_t rr = run_exec(rv);
            CHECK(rr.rc == 0,
                  "--wasm-from-glsl header exposes embedded glsl450_src + valid SPIR-V natively");
            proc_free(&rr);
        }

        /* Verify --wasm-from-glsl still fails build mechanically on invalid GLSL */
        char *bad_wfg_av[] = {
            "./bin/igni", "shader", "compile", "--json", f_bad,
            "--out", f_bad_out, "--prefix", "broken_wfg", "--wasm-from-glsl", "--no-spv", NULL
        };
        FILE *bfp = fopen(f_bad, "wb");
        if (bfp) {
            fputs("#version 450\n"
                  "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
                  "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
                  "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent; vec4 u_params[24];\n"
                  "};\n"
                  "layout(location = 0) in vec2 v_uv;\n"
                  "layout(location = 0) out vec4 out_color;\n"
                  "void main() { float x = 1; out_color = vec4(x, 0.0, 0.0, 1.0); }\n", bfp);
            fclose(bfp);
        }
        proc_res_t br = run_exec(bad_wfg_av);
        CHECK(br.rc == 1 && br.out && is_valid_json(br.out) &&
              strstr(br.out, "\"ok\":false") != NULL &&
              strstr(br.out, "\"SH006\"") != NULL &&
              !file_exists(f_bad_out),
              "igni shader compile --wasm-from-glsl still rejects invalid GLSL (SH006) at build time");
        proc_free(&br);
    }

    /* 5. Intentional portability errors caught with exact JSON codes & hints */
    {
        FILE *fp = fopen(f_bad, "wb");
        if (fp) {
            fputs("#version 450\n"
                  "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
                  "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
                  "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent;\n"
                  "    vec4 u_params[24];\n"
                  "};\n"
                  "layout(location = 0) in vec2 v_uv;\n"
                  "layout(location = 0) out vec4 out_color;\n"
                  "void main() {\n"
                  "    float bad_int = 1;\n"
                  "    float typo = u_param[0].x;\n"
                  "    float oob = u_params[25].x;\n"
                  "    float fw = 0.0;\n"
                  "    if (v_uv.x > 0.5) { fw = fwidth(v_uv.x); }\n"
                  "    out_color = vec4(bad_int, typo, oob, fw);\n"
                  "}\n", fp);
            fclose(fp);
        }
        char *av[] = { "./bin/igni", "shader", "check", "--json", f_bad, NULL };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 1 && r.out && is_valid_json(r.out) &&
              strstr(r.out, "\"ok\":false") != NULL &&
              strstr(r.out, "\"SH005\"") != NULL &&
              strstr(r.out, "Did you mean `u_params`?") != NULL &&
              strstr(r.out, "\"SH006\"") != NULL &&
              strstr(r.out, "\"SH007\"") != NULL &&
              strstr(r.out, "\"SH009\"") != NULL,
              "igni shader check --json catches SH005 (u_param typo), SH006 (int->float), SH007 (non-uniform fwidth), SH009 (u_params[25] OOB)");
        if (r.rc != 1 || !r.out || !strstr(r.out, "\"SH007\"")) {
            fprintf(stderr, "shader bad check output:\n%s\n", r.out ? r.out : "(null)");
        }
        proc_free(&r);
    }

    /* 6. Round 1 QA Parser Hardening: stray ')' no-hang, deep nesting no-overflow, huge #version no-UBSan */
    {
        char f_edge[256];
        snprintf(f_edge, sizeof(f_edge), "%s/edge.frag", dir);
        FILE *fp = fopen(f_edge, "wb");
        if (fp) {
            fputs("#version 450\n"
                  "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
                  "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
                  "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent;\n"
                  "    vec4 u_params[24];\n"
                  "};\n"
                  "layout(location = 0) in vec2 v_uv;\n"
                  "layout(location = 0) out vec4 out_color;\n"
                  "void main() {\n"
                  "    float x = 1.0);\n"
                  "    out_color = vec4(x, 0.0, 0.0, 1.0);\n"
                  "}\n", fp);
            fclose(fp);
        }
        char *av[] = { "./bin/igni", "shader", "check", "--json", f_edge, NULL };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 1 && r.out && is_valid_json(r.out) && strstr(r.out, "\"ok\":false") != NULL,
              "igni shader check handles stray ')' cleanly with zero hang");
        proc_free(&r);

        /* Deep nesting (180 nested parens) -> cleanly rejected at depth cap without stack overflow */
        fp = fopen(f_edge, "wb");
        if (fp) {
            fputs("#version 450\n"
                  "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
                  "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
                  "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent;\n"
                  "    vec4 u_params[24];\n"
                  "};\n"
                  "layout(location = 0) in vec2 v_uv;\n"
                  "layout(location = 0) out vec4 out_color;\n"
                  "void main() {\n    float x = ", fp);
            for (int k = 0; k < 180; k++) fputc('(', fp);
            fputs("1.0", fp);
            for (int k = 0; k < 180; k++) fputc(')', fp);
            fputs(";\n    out_color = vec4(x, 0.0, 0.0, 1.0);\n}\n", fp);
            fclose(fp);
        }
        r = run_exec(av);
        CHECK(r.rc == 1 && r.out && is_valid_json(r.out) && strstr(r.out, "depth") != NULL,
              "igni shader check rejects 180-level nesting safely without stack overflow");
        proc_free(&r);

        /* Huge #version integer -> cleanly rejected without signed integer overflow / UBSan */
        fp = fopen(f_edge, "wb");
        if (fp) {
            fputs("#version 99999999999999999999\n"
                  "layout(location = 0) out vec4 out_color;\n"
                  "void main() { out_color = vec4(1.0); }\n", fp);
            fclose(fp);
        }
        r = run_exec(av);
        CHECK(r.rc == 1 && r.out && is_valid_json(r.out) && strstr(r.out, "\"ok\":false") != NULL,
              "igni shader check rejects #version 99999999999999999999 cleanly without UBSan");
        proc_free(&r);

        /* Inverted smoothstep(1.0, 0.0, x) rejected with SH007 */
        fp = fopen(f_edge, "wb");
        if (fp) {
            fputs("#version 450\n"
                  "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
                  "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
                  "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent;\n"
                  "    vec4 u_params[24];\n"
                  "};\n"
                  "layout(location = 0) in vec2 v_uv;\n"
                  "layout(location = 0) out vec4 out_color;\n"
                  "void main() {\n"
                  "    float s = smoothstep(1.0, 0.0, v_uv.x);\n"
                  "    out_color = vec4(s, 0.0, 0.0, 1.0);\n"
                  "}\n", fp);
            fclose(fp);
        }
        r = run_exec(av);
        CHECK(r.rc == 1 && r.out && is_valid_json(r.out) && strstr(r.out, "\"SH007\"") != NULL &&
              strstr(r.out, "smoothstep") != NULL,
              "igni shader check rejects inverted smoothstep(1.0, 0.0, x) with SH007");
        proc_free(&r);

        /* Multi-component swizzle assign WGSL + precision highp int WebGL2 + --deflate-native-only */
        char f_swz_h[256];
        snprintf(f_swz_h, sizeof(f_swz_h), "%s/swizzle.h", dir);
        fp = fopen(f_edge, "wb");
        if (fp) {
            fputs("#version 450\n"
                  "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
                  "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
                  "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent;\n"
                  "    vec4 u_params[24];\n"
                  "};\n"
                  "layout(location = 0) in vec2 v_uv;\n"
                  "layout(location = 0) out vec4 out_color;\n"
                  "void main() {\n"
                  "    vec4 c = vec4(0.0, 0.0, 0.5, 1.0);\n"
                  "    c.xy = v_uv;\n"
                  "    out_color = c;\n"
                  "}\n", fp);
            fclose(fp);
        }
        char *cav[] = {
            "./bin/igni", "shader", "compile", "--json", "--deflate-native-only",
            f_edge, "--out", f_swz_h, "--prefix", "swz_fx", NULL
        };
        r = run_exec(cav);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) && file_exists(f_swz_h) &&
              strstr(r.out, "\"ok\":true") != NULL,
              "igni shader compile --deflate-native-only succeeds on multi-component swizzle assign");
        proc_free(&r);

        FILE *hfp = fopen(f_swz_h, "rb");
        char hbuf[16384] = "";
        if (hfp) {
            size_t hn = fread(hbuf, 1u, sizeof(hbuf) - 1u, hfp);
            hbuf[hn] = '\0';
            fclose(hfp);
        }
        /* Decode hex-escaped WGSL/WebGL2 byte arrays directly to verify emitted shaders */
        char decoded[4096];
        size_t dlen = 0u;
        for (const char *p = hbuf; *p && dlen + 1u < sizeof(decoded); p++) {
            if (p[0] == '0' && p[1] == 'x' && p[2] && p[3]) {
                unsigned int byte_val = 0u;
                if (sscanf(p + 2, "%2x", &byte_val) == 1 && byte_val >= 0x20u && byte_val <= 0x7Eu) {
                    decoded[dlen++] = (char)byte_val;
                }
                p += 3;
            }
        }
        decoded[dlen] = '\0';
        CHECK(strstr(hbuf, "k_swz_fx_wgsl") != NULL &&
              strstr(hbuf, "k_swz_fx_webgl2") != NULL &&
              strstr(hbuf, "k_swz_fx_spv_z") != NULL &&
              strstr(decoded, "precision highp int;") != NULL &&
              strstr(decoded, "let _s0=v_uv;c=vec4<f32>(_s0.x,_s0.y,c.z,c.w);") != NULL,
              "generated --deflate-native-only header has WGSL swizzle rewrite, WebGL2 `precision highp int;`, plain WGSL, and DEFLATE SPIR-V");
    }

    /* 7. P2-A1: Sanitize comment breakout (`*` + `/`) in generated header banner & leading `-` in glslc */
    {
        char star_dir[300], star_frag[360], star_hdr[300];
        snprintf(star_dir,  sizeof(star_dir),  "%s/evil*", dir);
        snprintf(star_frag, sizeof(star_frag), "%s/break.frag", star_dir);
        snprintf(star_hdr,  sizeof(star_hdr),  "%s/sanitized.h", dir);
        (void)mkdir(star_dir, 0755);

        char *in_av[] = { "./bin/igni", "shader", "init", star_frag, NULL };
        proc_res_t ir = run_exec(in_av); proc_free(&ir);

        char *cm_av[] = {
            "./bin/igni", "shader", "compile", "--json", star_frag,
            "--out", star_hdr, "--prefix", "san_fx", NULL
        };
        proc_res_t cr = run_exec(cm_av);
        CHECK(cr.rc == 0 && cr.out && is_valid_json(cr.out) && file_exists(star_hdr),
              "P2-A1: igni shader compile succeeds on path containing '*/'");
        proc_free(&cr);

        FILE *shfp = fopen(star_hdr, "rb");
        char first_line[1024] = "";
        if (shfp) {
            if (!fgets(first_line, (int)sizeof(first_line), shfp)) first_line[0] = '\0';
            fclose(shfp);
        }
        const char *close_pos = strstr(first_line, "*/");
        const char *end_pos   = strstr(first_line, "DO NOT EDIT. */");
        CHECK(close_pos != NULL && end_pos != NULL && close_pos == end_pos + 13,
              "P2-A1: generated header banner sanitizes '*/' in in_path (0 premature block-comment breakout)");
    }

    proc_res_t rm2 = run_exec(rm_av);
    proc_free(&rm2);
}

/* ==================== 18. Workbench --shader Live Mode & WASM Chunk Contract ==================== */

static void test_workbench_shader_and_wasm_chunks(void) {
    /* 1. Help documents --shader <path.frag> */
    {
        char *av[] = { "./bin/igni", "workbench", "--help", NULL };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "--shader <path.frag>") != NULL &&
              strstr(r.out, "Ctrl+Enter") != NULL,
              "igni workbench --help documents --shader <path.frag> and Ctrl+Enter");
        proc_free(&r);
    }

    /* 2. CLI validation: missing shader file & mutually exclusive --module + --shader */
    {
        char *av_missing[] = { "./bin/igni", "workbench", "--shader", "/tmp/ig_nonexistent_shader_999.frag", NULL };
        proc_res_t r = run_exec(av_missing);
        CHECK(r.rc == 2 && r.out && strstr(r.out, "not readable") != NULL,
              "igni workbench --shader rejects missing file cleanly (rc=2)");
        proc_free(&r);

        char *av_both[] = {
            "./bin/igni", "workbench",
            "--module", "build/flagship_site_mod.so",
            "--shader", "/tmp/ig_nonexistent_shader_999.frag", NULL
        };
        r = run_exec(av_both);
        CHECK(r.rc == 2 && r.out && strstr(r.out, "mutually exclusive") != NULL,
              "igni workbench rejects mutually exclusive --module and --shader (rc=2)");
        proc_free(&r);
    }

    /* 3. Live headless igni workbench --shader <file.frag>: mounts IG_SHADER_PLAYGROUND,
     *    passes audit, reloads via ctl & atomic rename inotify save */
    {
        const char *dir = "/tmp/ig_m10_wb_shader";
        char *rm_av[] = { "rm", "-rf", (char *)dir, NULL };
        proc_res_t rm1 = run_exec(rm_av);
        proc_free(&rm1);
        (void)mkdir(dir, 0755);

        char frag_path[256];
        snprintf(frag_path, sizeof(frag_path), "%s/live.frag", dir);
        char *init_av[] = { "./bin/igni", "shader", "init", frag_path, NULL };
        proc_res_t ir = run_exec(init_av);
        CHECK(ir.rc == 0 && file_exists(frag_path), "igni shader init creates starter .frag for workbench --shader test");
        proc_free(&ir);

        if (file_exists(frag_path)) {
            char *wb_av[] = {
                "./bin/igni", "ctl", "--json", "run",
                "--bin", "./bin/igni",
                "--subcmd", "workbench",
                "--size", "1280x760",
                "--cmd", "workbench-status; assert-audit; reload; workbench-status",
                "--", "--shader", frag_path,
                NULL
            };
            proc_res_t wr = run_exec(wb_av);
            CHECK(wr.rc == 0 && wr.out &&
                  strstr(wr.out, "\"shader\":\"/tmp/ig_m10_wb_shader/live.frag\"") != NULL &&
                  strstr(wr.out, "\"reload_gen\":1") != NULL &&
                  strstr(wr.out, "\"reload_gen\":2") != NULL &&
                  strstr(wr.out, "\"failures\":0") != NULL,
                  "igni workbench --shader mounts live playground, audits with 0 issues & reloads cleanly");
            if (wr.rc != 0 || !wr.out || strstr(wr.out, "\"reload_gen\":2") == NULL) {
                fprintf(stderr, "workbench --shader output:\n%s\n", wr.out ? wr.out : "(null)");
            }
            proc_free(&wr);
        }

        /* 3b. P2-B3: 0-byte .frag file mounts interactive IG_SHADER_PLAYGROUND + SH001 (never "Waiting for") */
        {
            char empty_frag[256];
            snprintf(empty_frag, sizeof(empty_frag), "%s/empty.frag", dir);
            FILE *efp = fopen(empty_frag, "wb");
            if (efp) fclose(efp);
            CHECK(file_exists(empty_frag), "P2-B3: created 0-byte .frag file");

            char *wb_empty_av[] = {
                "./bin/igni", "ctl", "--json", "run",
                "--bin", "./bin/igni",
                "--subcmd", "workbench",
                "--size", "1280x760",
                "--cmd", "workbench-status; assert-visible \"SH001\"; assert-audit",
                "--", "--shader", empty_frag,
                NULL
            };
            proc_res_t er = run_exec(wb_empty_av);
            CHECK(er.rc == 0 && er.out &&
                  strstr(er.out, "\"reload_gen\":1") != NULL &&
                  strstr(er.out, "SH001") != NULL &&
                  strstr(er.out, "Waiting for") == NULL &&
                  strstr(er.out, "\"failures\":0") != NULL,
                  "P2-B3: igni workbench --shader mounts editor + SH001 diagnostic on 0-byte .frag file");
            if (er.rc != 0 || !er.out || strstr(er.out, "SH001") == NULL) {
                fprintf(stderr, "workbench --shader 0-byte output:\n%s\n", er.out ? er.out : "(null)");
            }
            proc_free(&er);
        }

        proc_res_t rm2 = run_exec(rm_av);
        proc_free(&rm2);
    }

    /* 4. WASM chunk contract check when site/igni_site.wasm is built (consumer & SDK gate) */
    if (file_exists("site/igni_site.wasm")) {
        char *av[] = { "./bin/check_sdk_drift", "--check-wasm-chunks", "--json", NULL };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out && is_valid_json(r.out) && strstr(r.out, "\"ok\":true") != NULL,
              "bin/check_sdk_drift --check-wasm-chunks --json PASSES with chunk-local shader playground");
        if (r.rc != 0 && r.out) fprintf(stderr, "check-wasm-chunks output:\n%s\n", r.out);
        proc_free(&r);
    }
}

static void test_ctl_async_wait_and_stale_native_sdk(void) {
    /* 1. igni ctl run: wait-visible (immediate + post-click + alias wait-for + --exact)
     *    and wait-hidden (timer-driven toast auto-dismiss + alias wait-gone + --exact) */
    {
        char *av[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-hello",
            "--size", "800x600",
            "--cmd",
            "wait-visible \"Turbo Active\" 1500; "
            "click-label \"Increment\"; "
            "wait-visible \"Counter incremented!\" 1500; "
            "wait-hidden \"Counter incremented!\" 3500; "
            "click-label \"Turbo Springs\"; "
            "wait-for --exact \"Calm Mode\" 1500; "
            "wait-gone --exact \"Turbo Active\" 1500",
            NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "\"failures\":0") != NULL &&
              strstr(r.out, "\"cmd\":\"wait-visible\",\"label\":\"Turbo Active\"") != NULL &&
              strstr(r.out, "\"cmd\":\"wait-visible\",\"label\":\"Counter incremented!\"") != NULL &&
              strstr(r.out, "\"cmd\":\"wait-hidden\",\"label\":\"Counter incremented!\"") != NULL &&
              strstr(r.out, "\"cmd\":\"wait-visible\",\"label\":\"Calm Mode\"") != NULL &&
              strstr(r.out, "\"cmd\":\"wait-hidden\",\"label\":\"Turbo Active\"") != NULL,
              "igni ctl run wait-visible/wait-for/wait-hidden/wait-gone pass immediate, post-click & timer-dismiss waits");
        if (r.rc != 0 && r.out) fprintf(stderr, "async wait pass output:\n%s\n", r.out);
        proc_free(&r);
    }

    /* 2. igni ctl run: wait-visible timeout fails cleanly with non-zero exit & crisp JSON */
    {
        char *av[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-hello",
            "--size", "800x600",
            "--cmd", "wait-visible \"NonExistentLabel\" 150",
            NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc != 0 && r.out &&
              strstr(r.out, "\"ok\":false") != NULL &&
              strstr(r.out, "\"cmd\":\"wait-visible\"") != NULL &&
              strstr(r.out, "timeout waiting for visible 'NonExistentLabel'") != NULL &&
              strstr(r.out, "\"waited_ms\":") != NULL &&
              strstr(r.out, "\"failures\":1") != NULL,
              "igni ctl run wait-visible timeout exits non-zero with structured JSON error");
        if (r.rc == 0 && r.out) fprintf(stderr, "async wait-visible timeout output:\n%s\n", r.out);
        proc_free(&r);
    }

    /* 3. igni ctl run: wait-hidden timeout fails cleanly with non-zero exit & crisp JSON */
    {
        char *av[] = {
            "./bin/igni", "ctl", "--json", "run",
            "--bin", "./bin/igni-hello",
            "--size", "800x600",
            "--cmd", "wait-hidden \"Toggle Theme\" 150",
            NULL
        };
        proc_res_t r = run_exec(av);
        CHECK(r.rc != 0 && r.out &&
              strstr(r.out, "\"ok\":false") != NULL &&
              strstr(r.out, "\"cmd\":\"wait-hidden\"") != NULL &&
              strstr(r.out, "timeout waiting for hidden 'Toggle Theme'") != NULL &&
              strstr(r.out, "\"waited_ms\":") != NULL &&
              strstr(r.out, "\"failures\":1") != NULL,
              "igni ctl run wait-hidden timeout exits non-zero with structured JSON error");
        if (r.rc == 0 && r.out) fprintf(stderr, "async wait-hidden timeout output:\n%s\n", r.out);
        proc_free(&r);
    }

    /* 4. igni build: in-repo stale native SDK guard (build/libigni.a & ig_workbench_ui.o) */
    {
        char sdir[] = "/tmp/igni-stale-native-XXXXXX";
        char appdir[] = "/tmp/igni-stale-app-XXXXXX";
        if (mkdtemp(sdir) != NULL && mkdtemp(appdir) != NULL) {
            char p[512];
            const char *dirs[] = {
                "include", "include/igni", "include/igni/core", "include/igni/workbench",
                "src", "src/core", "src/backends", "src/backends/wayland", "src/backends/wasm",
                "src/workbench", "build", "build/gcc", "build/gcc/tools"
            };
            for (size_t i = 0u; i < sizeof(dirs) / sizeof(dirs[0]); i++) {
                snprintf(p, sizeof(p), "%s/%s", sdir, dirs[i]);
                (void)mkdir(p, 0755);
            }
            const char *files[] = {
                "include/igni/igni.h",
                "include/igni/core/ig_types.h",
                "include/igni/workbench/ig_workbench.h",
                "src/core/ig_types.c",
                "src/backends/wayland/ig_wayland.c",
                "src/backends/wasm/ig_wasm.c",
                "src/workbench/ig_workbench_ui.c",
                "build/libigni.a",
                "build/gcc/tools/ig_workbench_ui.o"
            };
            struct timespec ts_old[2], ts_mid[2], ts_new[2];
            clock_gettime(CLOCK_REALTIME, &ts_mid[0]);
            ts_old[0] = ts_mid[0]; ts_old[0].tv_sec -= 120; ts_old[1] = ts_old[0];
            ts_mid[0].tv_sec -= 60; ts_mid[1] = ts_mid[0];
            clock_gettime(CLOCK_REALTIME, &ts_new[0]);
            ts_new[0].tv_sec += 10; ts_new[1] = ts_new[0];

            for (size_t i = 0u; i < sizeof(files) / sizeof(files[0]); i++) {
                snprintf(p, sizeof(p), "%s/%s", sdir, files[i]);
                FILE *tf = fopen(p, "wb");
                if (tf) { fputs("/* stub */\n", tf); fclose(tf); }
                (void)utimensat(AT_FDCWD, p, ts_old, 0);
            }
            snprintf(p, sizeof(p), "%s/build/libigni.a", sdir);
            (void)utimensat(AT_FDCWD, p, ts_mid, 0);
            snprintf(p, sizeof(p), "%s/build/gcc/tools/ig_workbench_ui.o", sdir);
            (void)utimensat(AT_FDCWD, p, ts_mid, 0);

            char main_c[512], out_bin[512];
            snprintf(main_c, sizeof(main_c), "%s/main.c", appdir);
            snprintf(out_bin, sizeof(out_bin), "%s/app", appdir);
            FILE *mf = fopen(main_c, "wb");
            if (mf) { fputs("int main(void) { return 0; }\n", mf); fclose(mf); }

            /* 4a. Header under include/igni/core newer than build/libigni.a -> fail fast */
            snprintf(p, sizeof(p), "%s/include/igni/core/ig_types.h", sdir);
            (void)utimensat(AT_FDCWD, p, ts_new, 0);
            {
                char *av[] = { "./bin/igni", "build", appdir, "--out", out_bin, "--sdk", sdir, "--json", NULL };
                proc_res_t r = run_exec(av);
                CHECK(r.rc != 0 && r.out &&
                      strstr(r.out, "\"ok\":false") != NULL &&
                      strstr(r.out, "in-repo build/libigni.a is stale — run 'make build/libigni.a' first") != NULL,
                      "igni build fails fast when include/igni/ header is newer than build/libigni.a");
                proc_free(&r);
            }
            (void)utimensat(AT_FDCWD, p, ts_old, 0);

            /* 4b. Source under src/backends/wayland newer than build/libigni.a -> fail fast */
            snprintf(p, sizeof(p), "%s/src/backends/wayland/ig_wayland.c", sdir);
            (void)utimensat(AT_FDCWD, p, ts_new, 0);
            {
                char *av[] = { "./bin/igni", "build", appdir, "--out", out_bin, "--sdk", sdir, "--json", NULL };
                proc_res_t r = run_exec(av);
                CHECK(r.rc != 0 && r.out &&
                      strstr(r.out, "\"ok\":false") != NULL &&
                      strstr(r.out, "in-repo build/libigni.a is stale — run 'make build/libigni.a' first") != NULL,
                      "igni build fails fast when src/backends/wayland/ source is newer than build/libigni.a");
                proc_free(&r);
            }
            (void)utimensat(AT_FDCWD, p, ts_old, 0);

            /* 4c. Source under src/backends/wasm newer than build/libigni.a -> NOT flagged stale */
            snprintf(p, sizeof(p), "%s/src/backends/wasm/ig_wasm.c", sdir);
            (void)utimensat(AT_FDCWD, p, ts_new, 0);
            {
                char *av[] = { "./bin/igni", "build", appdir, "--out", out_bin, "--sdk", sdir, "--json", NULL };
                proc_res_t r = run_exec(av);
                CHECK(r.out && strstr(r.out, "in-repo build/libigni.a is stale") == NULL,
                      "igni build ignores newer src/backends/wasm/ files for native libigni.a freshness");
                proc_free(&r);
            }
            (void)utimensat(AT_FDCWD, p, ts_old, 0);

            /* 4d. Workbench source newer than build/gcc/tools/ig_workbench_ui.o when app uses workbench */
            mf = fopen(main_c, "wb");
            if (mf) {
                fputs("#include <igni/workbench/ig_workbench.h>\nint main(void) { return 0; }\n", mf);
                fclose(mf);
            }
            snprintf(p, sizeof(p), "%s/src/workbench/ig_workbench_ui.c", sdir);
            (void)utimensat(AT_FDCWD, p, ts_new, 0);
            {
                char *av[] = { "./bin/igni", "build", appdir, "--out", out_bin, "--sdk", sdir, "--json", NULL };
                proc_res_t r = run_exec(av);
                CHECK(r.rc != 0 && r.out &&
                      strstr(r.out, "\"ok\":false") != NULL &&
                      strstr(r.out, "in-repo ig_workbench_ui.o is stale") != NULL,
                      "igni build fails fast when src/workbench/ is newer than ig_workbench_ui.o");
                proc_free(&r);
            }

            char *rm_av[] = { "rm", "-rf", sdir, appdir, NULL };
            proc_res_t rr = run_exec(rm_av);
            proc_free(&rr);
        }
    }
}

static void test_m12_shader_include_order_and_ctl_rclick_parity(void) {
    char cwd[512];
    if (!getcwd(cwd, sizeof(cwd))) return;

    /* 1. App-local build/shaders/<name>.h MUST win over <sdk_root>/build/shaders/<name>.h (in-SDK & external) */
    {
        char f_sdk[] = "/tmp/ig_m12_sdk_XXXXXX";
        char ext_dir[] = "/tmp/ig_m12_ext_XXXXXX";
        if (mkdtemp(f_sdk) && mkdtemp(ext_dir)) {
            char p[768], src_p[768], app_dir[640], app_sh_dir[700], app_frag[768], app_main[768], app_mod[768];
            snprintf(p, sizeof(p), "%s/include", f_sdk);
            snprintf(src_p, sizeof(src_p), "%s/include", cwd);
            (void)symlink(src_p, p);

            snprintf(p, sizeof(p), "%s/build", f_sdk); (void)mkdir(p, 0755);
            snprintf(p, sizeof(p), "%s/build/shaders", f_sdk); (void)mkdir(p, 0755);
            snprintf(p, sizeof(p), "%s/build/libigni_core.a", f_sdk);
            snprintf(src_p, sizeof(src_p), "%s/build/libigni_core.a", cwd);
            (void)symlink(src_p, p);
            snprintf(p, sizeof(p), "%s/build/libigni_native.a", f_sdk);
            snprintf(src_p, sizeof(src_p), "%s/build/libigni_native.a", cwd);
            (void)symlink(src_p, p);
            snprintf(p, sizeof(p), "%s/build/wasm", f_sdk);
            snprintf(src_p, sizeof(src_p), "%s/build/wasm", cwd);
            (void)symlink(src_p, p);
            snprintf(p, sizeof(p), "%s/src", f_sdk); (void)mkdir(p, 0755);
            snprintf(p, sizeof(p), "%s/src/backends", f_sdk); (void)mkdir(p, 0755);
            snprintf(p, sizeof(p), "%s/src/backends/wasm", f_sdk); (void)mkdir(p, 0755);
            snprintf(p, sizeof(p), "%s/src/backends/wasm/wasm_libc", f_sdk);
            snprintf(src_p, sizeof(src_p), "%s/src/backends/wasm/wasm_libc", cwd);
            (void)symlink(src_p, p);

            /* Poison <sdk_root>/build/shaders/shadow_fx.h so shadowing causes an immediate compile error */
            char sdk_poison[768];
            snprintf(sdk_poison, sizeof(sdk_poison), "%s/build/shaders/shadow_fx.h", f_sdk);
            FILE *pf = fopen(sdk_poison, "wb");
            if (pf) { fputs("#error \"SDK build/shaders/shadow_fx.h shadowed app-local build/shaders/shadow_fx.h\"\n", pf); fclose(pf); }

            struct timespec ts_old[2], ts_new[2];
            clock_gettime(CLOCK_REALTIME, &ts_old[0]);
            ts_old[0].tv_sec -= 60; ts_old[1] = ts_old[0];
            clock_gettime(CLOCK_REALTIME, &ts_new[0]);
            ts_new[0].tv_sec += 10; ts_new[1] = ts_new[0];
            (void)utimensat(AT_FDCWD, sdk_poison, ts_old, 0);

            /* 1a. In-SDK app whose shaders/shadow_fx.frag is newer than poisoned SDK header */
            snprintf(p, sizeof(p), "%s/examples", f_sdk); (void)mkdir(p, 0755);
            snprintf(app_dir, sizeof(app_dir), "%s/examples/shapp", f_sdk); (void)mkdir(app_dir, 0755);
            snprintf(app_sh_dir, sizeof(app_sh_dir), "%s/shaders", app_dir); (void)mkdir(app_sh_dir, 0755);
            snprintf(app_frag, sizeof(app_frag), "%s/shadow_fx.frag", app_sh_dir);
            snprintf(app_main, sizeof(app_main), "%s/main.c", app_dir);
            snprintf(app_mod, sizeof(app_mod), "%s/shapp_mod.c", app_dir);

            const char *valid_frag =
                "#version 450\n"
                "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
                "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
                "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent; vec4 u_params[24];\n"
                "};\n"
                "layout(location = 0) in vec2 v_uv;\n"
                "layout(location = 1) in vec2 v_local_px;\n"
                "layout(location = 2) in vec2 v_screen_px;\n"
                "layout(location = 0) out vec4 out_color;\n"
                "void main() { out_color = vec4(v_uv.x, v_uv.y, 0.25, 1.0); }\n";
            const char *valid_main =
                "#include <igni/igni.h>\n"
                "#include \"shaders/shadow_fx.h\"\n"
                "static void on_m(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
                "    (void)ud;\n"
                "    ig_shader_desc_t d = ig_shader_desc_shadow_fx(\"shadow_fx\");\n"
                "    ig_shader_t sh = ig_shader_register(ctx, &d);\n"
                "    IG_MOUNT(ctx, ig_win_root(ctx, win)) {\n"
                "        IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){ .shader = sh, .w = ig_rem(6.0f), .h = ig_rem(4.0f) });\n"
                "    }\n"
                "}\n"
                "int main(int argc, char **argv) {\n"
                "    ig_app_desc_t a = { .title = \"ShApp\", .default_w = 320.0f, .default_h = 240.0f, .on_mount = on_m };\n"
                "    return ig_app_run(&a, argc, argv);\n"
                "}\n";
            const char *valid_mod =
                "#include <igni/igni.h>\n"
                "#include \"shaders/shadow_fx.h\"\n"
                "void ig_workbench_entry(ig_ctx_t *ctx, ig_node_t root) {\n"
                "    ig_shader_desc_t d = ig_shader_desc_shadow_fx(\"shadow_fx\");\n"
                "    ig_shader_t sh = ig_shader_register(ctx, &d);\n"
                "    IG_MOUNT(ctx, root) {\n"
                "        IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){ .shader = sh, .w = ig_rem(6.0f), .h = ig_rem(4.0f) });\n"
                "    }\n"
                "}\n";

            FILE *f = fopen(app_frag, "wb"); if (f) { fputs(valid_frag, f); fclose(f); }
            (void)utimensat(AT_FDCWD, app_frag, ts_new, 0);
            f = fopen(app_main, "wb"); if (f) { fputs(valid_main, f); fclose(f); }
            f = fopen(app_mod,  "wb"); if (f) { fputs(valid_mod,  f); fclose(f); }

            char app_inc_flag[700], sdk_inc_flag[700];
            snprintf(app_inc_flag, sizeof(app_inc_flag), "-I%s/build", app_dir);
            snprintf(sdk_inc_flag, sizeof(sdk_inc_flag), "-I%s/build", f_sdk);

            {
                char *av[] = { "./bin/igni", "build", app_dir, "--sdk", f_sdk, "--json", NULL };
                proc_res_t r = run_exec(av);
                const char *p_app = r.out ? strstr(r.out, app_inc_flag) : NULL;
                const char *p_sdk = r.out ? strstr(r.out, sdk_inc_flag) : NULL;
                CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true") != NULL &&
                      strstr(r.out, "\"shaders_compiled\":1") != NULL &&
                      p_app != NULL && p_sdk != NULL && p_app < p_sdk,
                      "igni build native places -I<app_dir>/build before -I<sdk_root>/build so app shader headers win");
                if (r.rc != 0 && r.out) fprintf(stderr, "in-sdk native build out:\n%s\n", r.out);
                proc_free(&r);
            }
            {
                char *av[] = { "./bin/igni", "build", app_dir, "--mod", "--sdk", f_sdk, "--json", NULL };
                proc_res_t r = run_exec(av);
                const char *p_app = r.out ? strstr(r.out, app_inc_flag) : NULL;
                const char *p_sdk = r.out ? strstr(r.out, sdk_inc_flag) : NULL;
                CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true") != NULL &&
                      p_app != NULL && p_sdk != NULL && p_app < p_sdk,
                      "igni build --mod places -I<app_dir>/build before -I<sdk_root>/build so app shader headers win");
                if (r.rc != 0 && r.out) fprintf(stderr, "in-sdk mod build out:\n%s\n", r.out);
                proc_free(&r);
            }
            if (file_exists("build/wasm/sdk/wasm_core_unity.o")) {
                char ch_dir[700], ch_src[768];
                snprintf(ch_dir, sizeof(ch_dir), "%s/chunks", app_dir); (void)mkdir(ch_dir, 0755);
                snprintf(ch_src, sizeof(ch_src), "%s/chunk_sh.c", ch_dir);
                f = fopen(ch_src, "wb");
                if (f) {
                    fputs("#include <igni/igni.h>\n"
                          "#include \"shaders/shadow_fx.h\"\n"
                          "__attribute__((visibility(\"default\")))\n"
                          "void ig_chunk_sh_mount(ig_ctx_t *ctx) {\n"
                          "    ig_shader_desc_t d = ig_shader_desc_shadow_fx(\"chunk_sh\");\n"
                          "    (void)ig_shader_register(ctx, &d);\n"
                          "}\n", f);
                    fclose(f);
                }
                char *av[] = { "./bin/igni", "build", app_dir, "--wasm", "--sdk", f_sdk, "--json", NULL };
                proc_res_t r = run_exec(av);
                CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true") != NULL &&
                      strstr(r.out, "\"chunks_built\":1") != NULL,
                      "igni build --wasm + chunks/*.c resolves app-local build/shaders/*.h ahead of SDK build");
                if (r.rc != 0 && r.out) fprintf(stderr, "in-sdk wasm build out:\n%s\n", r.out);
                proc_free(&r);
            }

            /* 1b. External app with shaders/shadow_fx.frag OLDER than poisoned SDK header still compiles locally */
            (void)utimensat(AT_FDCWD, sdk_poison, ts_new, 0);
            char ext_sh[700], ext_frag[768], ext_main[768];
            snprintf(ext_sh, sizeof(ext_sh), "%s/shaders", ext_dir); (void)mkdir(ext_sh, 0755);
            snprintf(ext_frag, sizeof(ext_frag), "%s/shadow_fx.frag", ext_sh);
            snprintf(ext_main, sizeof(ext_main), "%s/main.c", ext_dir);
            f = fopen(ext_frag, "wb"); if (f) { fputs(valid_frag, f); fclose(f); }
            (void)utimensat(AT_FDCWD, ext_frag, ts_old, 0);
            f = fopen(ext_main, "wb"); if (f) { fputs(valid_main, f); fclose(f); }
            {
                char ext_inc_flag[700];
                snprintf(ext_inc_flag, sizeof(ext_inc_flag), "-I%s/build", ext_dir);
                char *av[] = { "./bin/igni", "build", ext_dir, "--sdk", f_sdk, "--json", NULL };
                proc_res_t r = run_exec(av);
                const char *p_app = r.out ? strstr(r.out, ext_inc_flag) : NULL;
                const char *p_sdk = r.out ? strstr(r.out, sdk_inc_flag) : NULL;
                CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true") != NULL &&
                      strstr(r.out, "\"shaders_compiled\":1") != NULL &&
                      p_app != NULL && p_sdk != NULL && p_app < p_sdk,
                      "external app always compiles its own shaders/*.frag and prioritizes -I<app>/build over SDK");
                if (r.rc != 0 && r.out) fprintf(stderr, "ext native build out:\n%s\n", r.out);
                proc_free(&r);
            }

            char *rm_av[] = { "rm", "-rf", f_sdk, ext_dir, NULL };
            proc_res_t rr = run_exec(rm_av);
            proc_free(&rr);
        }
    }

    /* 2. igni ctl rclick & rclick-label dispatch IG_EV_CONTEXT_MENU identically to real right-click (once!) */
    {
        char rc_dir[] = "/tmp/ig_m12_rclick_XXXXXX";
        if (mkdtemp(rc_dir)) {
            char main_c[512], app_bin[512];
            snprintf(main_c, sizeof(main_c), "%s/main.c", rc_dir);
            snprintf(app_bin, sizeof(app_bin), "%s/rc_app", rc_dir);
            FILE *f = fopen(main_c, "wb");
            if (f) {
                fputs("#include <igni/igni.h>\n"
                      "#include <igni/short.h>\n"
                      "typedef struct { ig_sig_str_t status; int count; } rc_st_t;\n"
                      "static void on_rc(ig_ev_t *ev, void *ud) {\n"
                      "    (void)ev;\n"
                      "    rc_st_t *s = (rc_st_t *)ud;\n"
                      "    s->count++;\n"
                      "    ig_tsig_fmt(ev->ctx, s->status, \"rclick=%d\", s->count);\n"
                      "}\n"
                      "static void on_noop(ig_ctx_t *ctx, void *ud) { (void)ctx; (void)ud; }\n"
                      "static void on_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
                      "    (void)ud;\n"
                      "    rc_st_t *s = STATE(ctx, rc_st_t);\n"
                      "    s->status = ig_tsig_str(ctx, \"rclick=0\");\n"
                      "    static const ig_menu_item_t k_menu[2] = {\n"
                      "        { .label = \"Rename Layer\", .on_select = on_noop },\n"
                      "        { .label = \"Delete Layer\", .on_select = on_noop },\n"
                      "    };\n"
                      "    MOUNT_WIN(ctx, win) {\n"
                      "        COL(.pad = pad_rem(1.0f), .gap = rem(0.75f), .w = pct(100.0f), .h = pct(100.0f)) {\n"
                      "            BOX(.w = rem(14.0f), .h = rem(4.0f), .pad = pad_rem(0.75f),\n"
                      "                .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.5f,\n"
                      "                .a11y_label = \"Context Target\", .interactive = true,\n"
                      "                .on_right_click = on_rc, .ud = s,\n"
                      "                .menu_items = k_menu, .menu_count = 2u) {\n"
                      "                TEXT(\"Context Target\", .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY);\n"
                      "            }\n"
                      "            IG_TEXT_BIND(s->status.sig, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .overflow = IG_TEXT_ELLIPSIS });\n"
                      "        }\n"
                      "    }\n"
                      "}\n"
                      "int main(int argc, char **argv) {\n"
                      "    ig_app_desc_t a = { .title = \"RClickTest\", .default_w = 640.0f, .default_h = 420.0f, .on_mount = on_mount };\n"
                      "    return ig_app_run(&a, argc, argv);\n"
                      "}\n", f);
                fclose(f);
            }

            char *bav[] = { "./bin/igni", "build", rc_dir, "--out", app_bin, "--json", NULL };
            proc_res_t br = run_exec(bav);
            CHECK(br.rc == 0 && file_exists(app_bin), "m12 rclick test app builds cleanly");
            if (br.rc != 0 && br.out) fprintf(stderr, "rclick app build out:\n%s\n", br.out);
            proc_free(&br);

            if (file_exists(app_bin)) {
                char *cav[] = {
                    "./bin/igni", "ctl", "--json", "run",
                    "--bin", app_bin,
                    "--size", "640x420",
                    "--cmd",
                    "assert-visible \"rclick=0\"; "
                    "rclick-label \"Context Target\"; "
                    "assert-visible \"Rename Layer\"; "
                    "assert-visible \"rclick=1\"; "
                    "key Escape; "
                    "assert-not-visible \"Rename Layer\"; "
                    "rclick 80 48; "
                    "assert-visible \"Rename Layer\"; "
                    "assert-visible \"rclick=2\"",
                    NULL
                };
                proc_res_t cr = run_exec(cav);
                CHECK(cr.rc == 0 && cr.out && strstr(cr.out, "\"failures\":0") != NULL,
                      "igni ctl rclick-label & rclick dispatch IG_EV_CONTEXT_MENU once and open context menu");
                if (cr.rc != 0 && cr.out) fprintf(stderr, "ctl rclick journey out:\n%s\n", cr.out);
                proc_free(&cr);
            }

            char *rm_av[] = { "rm", "-rf", rc_dir, NULL };
            proc_res_t rr = run_exec(rm_av);
            proc_free(&rr);
        }
    }
}

int main(void) {
    printf("=== Igni " IGNI_VERSION_TAG " M10 Unified `igni` CLI Toolchain & SDK Packaging Suite ===\n");
    test_igni_unified_dispatch();
    test_causal_trace();
    test_doc_cli();
    test_doctor_cli();
    test_init_templates();
    test_audit_cli();
    test_learn_cli();
    test_lint_cli();
    test_igni_shader_cli();
    test_ctl_cli();
    test_ctl_async_wait_and_stale_native_sdk();
    test_m12_shader_include_order_and_ctl_rclick_parity();
    test_schema_cli();
    test_verify_and_workbench();
    test_sdk_install();
    test_m11c_playwright_ctl_and_live_workbench();
    test_m12_workbench_dir_watch_and_pinned_state();
    test_m12_workbench_inline_comments();
    test_wcag22_mechanical_and_explorer();
    test_gen_benchmarks();
    test_minipng_mem_and_verify_wasm();
    test_workbench_shader_and_wasm_chunks();

    printf("=== M10 Result: %d passed, %d failed ===\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
