#ifndef IGNI_FLAGSHIP_SITE_STUDIO_COMPILER_H
#define IGNI_FLAGSHIP_SITE_STUDIO_COMPILER_H

#include "site_state.h"

typedef void (*site_studio_mount_fn)(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud);

#ifndef __wasm__

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    bool                 ok;
    double               compile_ms;
    uint32_t             binary_bytes;
    uint32_t             lint_warnings;
    void                *dl_handle;
    site_studio_mount_fn mount_fn;
    char                 diagnostics[4096];
} site_studio_native_res_t;

static double studio_native_now_ms(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
        return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
    }
    return 0.0;
}

static bool studio_file_exists(const char *path) {
    struct stat st;
    return path && stat(path, &st) == 0;
}

static int studio_exec_capture(char *const argv[], char *out, size_t out_cap) {
    if (out && out_cap > 0u) out[0] = '\0';
    int pfd[2];
    if (pipe(pfd) != 0) return -1;
    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return -1;
    }
    if (pid == 0) {
        (void)dup2(pfd[1], STDOUT_FILENO);
        (void)dup2(pfd[1], STDERR_FILENO);
        close(pfd[0]);
        close(pfd[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(pfd[1]);
    size_t len = 0u;
    for (;;) {
        char tmp[512];
        ssize_t n = read(pfd[0], tmp, sizeof(tmp));
        if (n <= 0) break;
        if (out && out_cap > 1u && len + 1u < out_cap) {
            size_t take = (size_t)n;
            if (len + take >= out_cap) take = out_cap - 1u - len;
            memcpy(out + len, tmp, take);
            len += take;
            out[len] = '\0';
        }
    }
    close(pfd[0]);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128;
}

static void studio_strip_tmp_path(char *buf, const char *c_path) {
    if (!buf || !c_path || !c_path[0]) return;
    size_t plen = strlen(c_path);
    const char *rep = "studio.c";
    size_t rlen = strlen(rep);
    char *p = buf;
    while ((p = strstr(p, c_path)) != NULL) {
        size_t tail_len = strlen(p + plen);
        memmove(p + rlen, p + plen, tail_len + 1u);
        memcpy(p, rep, rlen);
        p += rlen;
    }
}

static uint32_t studio_parse_lint_summary(const char *json, char *out, size_t cap) {
    if (!json || !out || cap == 0u) return 0u;
    out[0] = '\0';
    uint32_t count = 0u;
    const char *p = json;
    size_t pos = 0u;
    while ((p = strstr(p, "\"line\":")) != NULL) {
        int line_num = atoi(p + 7);
        const char *rp = strstr(p, "\"rule\":\"");
        if (!rp || rp > p + 96) { p += 7; continue; }
        rp += 8;
        char rule[48] = "";
        size_t ri = 0u;
        while (*rp && *rp != '"' && ri + 1u < sizeof(rule)) rule[ri++] = *rp++;
        rule[ri] = '\0';

        char msg[160] = "";
        const char *mp = strstr(rp, "\"message\":\"");
        if (mp && mp < rp + 128) {
            mp += 11;
            size_t mi = 0u;
            while (*mp && *mp != '"' && mi + 1u < sizeof(msg)) {
                if (*mp == '\\' && mp[1]) mp++;
                msg[mi++] = *mp++;
            }
            msg[mi] = '\0';
        }
        p = rp;
        count++;
        if (count <= 4u && pos + 24u < cap) {
            int nw = snprintf(out + pos, cap - pos, "[lint:%s] studio.c:%d: %s\n",
                              rule, line_num, msg);
            if (nw > 0) {
                if ((size_t)nw >= cap - pos) pos = cap - 1u;
                else                         pos += (size_t)nw;
            }
        }
    }
    return count;
}

static site_studio_native_res_t site_studio_compile_native(const char *src, size_t src_len, uint32_t gen) {
    (void)gen;
    site_studio_native_res_t res;
    memset(&res, 0, sizeof(res));
    if (!src || src_len == 0u) {
        snprintf(res.diagnostics, sizeof(res.diagnostics), "Empty source buffer.");
        return res;
    }

    double t0 = studio_native_now_ms();
    char tmp_dir[64] = "/tmp/ig_studio_XXXXXX";
    if (!mkdtemp(tmp_dir)) {
        snprintf(res.diagnostics, sizeof(res.diagnostics), "Failed to create private temp directory.");
        return res;
    }
    char c_path[128], so_path[128];
    snprintf(c_path,  sizeof(c_path),  "%s/studio.c",  tmp_dir);
    snprintf(so_path, sizeof(so_path), "%s/studio.so", tmp_dir);

    int cfd = open(c_path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (cfd < 0) {
        (void)rmdir(tmp_dir);
        snprintf(res.diagnostics, sizeof(res.diagnostics), "Failed to create %s", c_path);
        return res;
    }
    FILE *fp = fdopen(cfd, "wb");
    if (!fp) {
        close(cfd);
        (void)unlink(c_path);
        (void)rmdir(tmp_dir);
        snprintf(res.diagnostics, sizeof(res.diagnostics), "Failed to open %s", c_path);
        return res;
    }
    size_t nw = fwrite(src, 1u, src_len, fp);
    fclose(fp);
    if (nw != src_len) {
        (void)unlink(c_path);
        (void)rmdir(tmp_dir);
        snprintf(res.diagnostics, sizeof(res.diagnostics), "Short write to %s", c_path);
        return res;
    }

    /* Locate Igni include root cleanly across repo / build / installed PREFIX */
    const char *inc_root = "include";
    const char *inc_core = "include/igni/core";
    if (!studio_file_exists("include/igni/igni.h")) {
        if (studio_file_exists("../include/igni/igni.h")) {
            inc_root = "../include";
            inc_core = "../include/igni/core";
        } else {
            inc_root = "/usr/local/include";
            inc_core = "/usr/local/include/igni/core";
        }
    }
    char inc_a[160], inc_b[160];
    snprintf(inc_a, sizeof(inc_a), "-I%s", inc_root);
    snprintf(inc_b, sizeof(inc_b), "-I%s", inc_core);

    const char *cc_bin = getenv("CC");
    if (!cc_bin || !cc_bin[0]) cc_bin = "cc";

    char cc_diag[3072];
    char *cc_argv[] = {
        (char *)cc_bin,
        "-O0", "-shared", "-fPIC", "-std=c11",
        "-Wall", "-Wextra", "-Wno-unused-parameter",
        inc_a, inc_b,
        c_path, "-o", so_path, "-lm",
        NULL
    };
    int rc = studio_exec_capture(cc_argv, cc_diag, sizeof(cc_diag));
    studio_strip_tmp_path(cc_diag, c_path);

    /* Optionally run pure-C11 `igni lint --json` on the snippet (0 /bin/sh!) */
    char lint_summary[1024];
    lint_summary[0] = '\0';
    const char *igni_bin = NULL;
    if (studio_file_exists("./bin/igni")) igni_bin = "./bin/igni";
    else if (studio_file_exists("../bin/igni")) igni_bin = "../bin/igni";
    if (igni_bin) {
        char lint_json[2048];
        char *lint_argv[] = { (char *)igni_bin, "lint", "--json", c_path, NULL };
        (void)studio_exec_capture(lint_argv, lint_json, sizeof(lint_json));
        res.lint_warnings = studio_parse_lint_summary(lint_json, lint_summary, sizeof(lint_summary));
    }

    /* Always unlink temp .c immediately so /tmp stays clean even on crash */
    (void)unlink(c_path);

    res.compile_ms = studio_native_now_ms() - t0;
    if (res.compile_ms < 0.1) res.compile_ms = 0.1;

    if (rc != 0) {
        (void)unlink(so_path);
        (void)rmdir(tmp_dir);
        snprintf(res.diagnostics, sizeof(res.diagnostics), "%s%s%s",
                 cc_diag[0] ? cc_diag : "C11 compilation failed.",
                 (cc_diag[0] && lint_summary[0]) ? "\n" : "",
                 lint_summary);
        return res;
    }

    struct stat so_st;
    if (stat(so_path, &so_st) == 0 && so_st.st_size > 0) {
        res.binary_bytes = (uint32_t)so_st.st_size;
    }

    void *dl = dlopen(so_path, RTLD_NOW | RTLD_LOCAL);
    /* Safe on Linux/POSIX: open mapping stays alive until dlclose(), zero leftover /tmp files/dirs! */
    (void)unlink(so_path);
    (void)rmdir(tmp_dir);
    if (!dl) {
        const char *derr = dlerror();
        snprintf(res.diagnostics, sizeof(res.diagnostics), "dlopen failed: %s",
                 derr ? derr : "unknown error");
        return res;
    }

    void *sym = dlsym(dl, "on_mount");
    if (!sym) {
        dlclose(dl);
        snprintf(res.diagnostics, sizeof(res.diagnostics),
                 "Missing entry point: void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud)");
        return res;
    }

    /* ISO C11 strict function-pointer conversion via memcpy */
    site_studio_mount_fn fn = NULL;
    memcpy(&fn, &sym, sizeof(fn));

    res.ok        = true;
    res.dl_handle = dl;
    res.mount_fn  = fn;
    if (cc_diag[0] || lint_summary[0]) {
        snprintf(res.diagnostics, sizeof(res.diagnostics), "%s%s%s",
                 cc_diag, (cc_diag[0] && lint_summary[0]) ? "\n" : "", lint_summary);
    }
    return res;
}

#endif /* !__wasm__ */

/* ==================== Unified Isolated Guest Sandbox & Compiler Hook (Home + Studio) ==================== */

static void site_studio_dispose_guest(ig_ctx_t *ctx, site_app_t *app) {
    if (!ctx || !app) return;
    if (app->studio_guest_scope_pushed) {
        ig_scope_pop(ctx);
        app->studio_guest_scope_pushed = false;
    }
    /* Step 1: Dispose isolated guest scope FIRST so all guest cleanup callbacks run safely */
    if (ig_scope_is_alive(ctx, app->studio_guest_scope)) {
        ig_scope_dispose(ctx, app->studio_guest_scope);
    }
    app->studio_guest_scope = IG_SCOPE_NULL;

    /* Destroy any stray direct children left inside the active guest root */
    if (ig_node_is_alive(ctx, app->studio_guest_root)) {
        ig_node_t ch = ig_node_first_child(ctx, app->studio_guest_root);
        while (!ig_node_is_null(ch)) {
            ig_node_t nxt = ig_node_next_sibling(ctx, ch);
            ig_node_destroy(ctx, ch);
            ch = nxt;
        }
    }

#ifndef __wasm__
    /* Step 2: dlclose previous .so strictly AFTER guest scope disposal */
    if (app->studio_dl_handle) {
        dlclose(app->studio_dl_handle);
        app->studio_dl_handle = NULL;
    }
#endif
}

static void site_studio_detach_target(ig_ctx_t *ctx, site_app_t *app, ig_node_t expected_root) {
    if (!ctx || !app) return;
    bool matches = ig_node_is_null(expected_root) ||
                   ig_node_eq(app->studio_guest_root, expected_root) ||
                   !ig_node_is_alive(ctx, app->studio_guest_root);
    if (!matches) return;
#ifdef __wasm__
    ig_wasm_studio_register(NULL);
#endif
    site_studio_dispose_guest(ctx, app);
    app->studio_guest_root       = IG_NODE_NULL;
    app->studio_guest_host_scope = IG_SCOPE_NULL;
    app->studio_result_cb        = NULL;
    app->studio_result_ud        = NULL;
}

static void site_studio_mount_native_fn(ig_ctx_t *ctx, site_app_t *app,
                                        ig_scope_t host_scope, ig_node_t preview_root,
                                        site_studio_mount_fn mount_fn) {
    if (!ctx || !app || !mount_fn || !ig_node_is_alive(ctx, preview_root)) return;
    site_studio_dispose_guest(ctx, app);
    app->studio_guest_host_scope = host_scope;
    app->studio_guest_root       = preview_root;

    ig_scope_t parent_sc = ig_scope_is_alive(ctx, host_scope)
                          ? host_scope : ig_scope_current(ctx);
    app->studio_guest_scope = ig_scope_create(ctx, parent_sc);
    ig_scope_push(ctx, app->studio_guest_scope);
    app->studio_guest_scope_pushed = true;
    mount_fn(ctx, app->win, preview_root, NULL);
    if (app->studio_guest_scope_pushed) {
        ig_scope_pop(ctx);
        app->studio_guest_scope_pushed = false;
    }
}

#ifdef __wasm__

static uint32_t site_studio_wasm_get_root(void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !app->ctx || !ig_node_is_alive(app->ctx, app->studio_guest_root)) return 0u;
    return app->studio_guest_root.raw;
}

static uint32_t site_studio_wasm_prepare_remount(void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !app->ctx || !ig_node_is_alive(app->ctx, app->studio_guest_root)) return 0u;
    site_studio_dispose_guest(app->ctx, app);

    ig_scope_t parent_sc = ig_scope_is_alive(app->ctx, app->studio_guest_host_scope)
                          ? app->studio_guest_host_scope : ig_scope_current(app->ctx);
    app->studio_guest_scope = ig_scope_create(app->ctx, parent_sc);
    ig_scope_push(app->ctx, app->studio_guest_scope);
    app->studio_guest_scope_pushed = true;
    return app->studio_guest_root.raw;
}

static void site_studio_wasm_finish_remount(int ok, float compile_ms, uint32_t wasm_bytes,
                                            const char *diag, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !app->ctx) return;
    bool was_remounting = app->studio_guest_scope_pushed;
    if (app->studio_guest_scope_pushed) {
        ig_scope_pop(app->ctx);
        app->studio_guest_scope_pushed = false;
    }
    if (!ok && was_remounting) {
        /* Unwind any builder frames left pushed if guest trapped mid-IG_MOUNT / IG_BOX */
        for (uint32_t g = 0u; g < 64u; g++) {
            ig_node_t cur = ig_builder_parent(app->ctx);
            if (ig_node_is_null(cur)) break;
            if (!ig_node_is_alive(app->ctx, cur) ||
                site_studio_node_in_subtree(app->ctx, cur, app->studio_guest_root)) {
                ig_builder_pop(app->ctx);
            } else {
                break;
            }
        }
        /* Unconditionally dispose guest scope & partial nodes after a failed remount/trap */
        site_studio_dispose_guest(app->ctx, app);
    }
    if (app->studio_result_cb) {
        app->studio_result_cb(app->ctx, app, ok != 0, (double)compile_ms,
                              wasm_bytes, 0u, diag, app->studio_result_ud);
    }
}

#endif /* __wasm__ */

static void site_studio_compile_and_mount(ig_ctx_t *ctx, site_app_t *app,
                                          ig_scope_t host_scope, ig_node_t preview_root,
                                          const char *src, size_t src_len,
                                          site_studio_result_fn on_result, void *ud) {
    if (!ctx || !app || !src || src_len == 0u || !ig_node_is_alive(ctx, preview_root)) return;

    app->studio_guest_host_scope = host_scope;
    app->studio_guest_root       = preview_root;
    app->studio_result_cb        = on_result;
    app->studio_result_ud        = ud;

#ifdef __wasm__
    {
        ig_wasm_studio_hooks_t hooks = {
            .on_prepare_remount   = site_studio_wasm_prepare_remount,
            .on_finish_remount    = site_studio_wasm_finish_remount,
            .get_preview_root_raw = site_studio_wasm_get_root,
            .ud                   = app,
        };
        ig_wasm_studio_register(&hooks);
    }
    ig_wasm_studio_compile_run(src, (uint32_t)src_len);
#else
    app->studio_compile_gen++;
    site_studio_native_res_t res = site_studio_compile_native(src, src_len, app->studio_compile_gen);
    if (!res.ok) {
        if (on_result) {
            on_result(ctx, app, false, res.compile_ms, 0u, res.lint_warnings, res.diagnostics, ud);
        }
    } else {
        site_studio_dispose_guest(ctx, app);
        app->studio_dl_handle = res.dl_handle;

        ig_scope_t parent_sc = ig_scope_is_alive(ctx, host_scope)
                              ? host_scope : ig_scope_current(ctx);
        app->studio_guest_scope = ig_scope_create(ctx, parent_sc);
        ig_scope_push(ctx, app->studio_guest_scope);
        app->studio_guest_scope_pushed = true;
        res.mount_fn(ctx, app->win, preview_root, NULL);
        if (app->studio_guest_scope_pushed) {
            ig_scope_pop(ctx);
            app->studio_guest_scope_pushed = false;
        }

        if (on_result) {
            on_result(ctx, app, true, res.compile_ms, res.binary_bytes,
                      res.lint_warnings, res.diagnostics, ud);
        }
    }
#endif
}

static site_studio_ai_cb_fn g_site_studio_ai_native_cb = NULL;
static void                *g_site_studio_ai_native_ud = NULL;

static void site_studio_ai_register(site_studio_ai_cb_fn cb, void *ud) {
#ifdef __wasm__
    ig_wasm_studio_ai_register(cb, ud);
#else
    g_site_studio_ai_native_cb = cb;
    g_site_studio_ai_native_ud = ud;
#endif
}

static void site_studio_ai_send(uint32_t op, const char *payload, uint32_t len) {
#ifdef __wasm__
    ig_wasm_studio_ai_send(op, payload, len);
#else
    (void)payload; (void)len;
    if (op == 4u) return; /* cancel */
    if (g_site_studio_ai_native_cb) {
        const char *msg = (op == 2u || op == 3u)
            ? "In-browser WebGPU LLM runs in the WebAssembly build (site/igni_host.js). In native desktop builds, pair `igni workbench --live` with your local coding agent."
            : "Local Server HTTP fetch runs in the browser build (site/igni_host.js) so core native binaries stay zero-network. Run `igni workbench --live` locally to drive edits from Ollama, Claude Code, Codex, or Gemini CLI.";
        g_site_studio_ai_native_cb(4u, 0u, msg, (uint32_t)strlen(msg), g_site_studio_ai_native_ud);
    }
#endif
}

#endif /* IGNI_FLAGSHIP_SITE_STUDIO_COMPILER_H */
