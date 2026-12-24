#ifndef IGNI_FLAGSHIP_SITE_STUDIO_COMPILER_H
#define IGNI_FLAGSHIP_SITE_STUDIO_COMPILER_H

#include "site_state.h"

typedef void (*site_studio_mount_fn)(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud);

#ifndef __wasm__

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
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
    (void)fcntl(pfd[0], F_SETFD, FD_CLOEXEC);
    (void)fcntl(pfd[1], F_SETFD, FD_CLOEXEC);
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
        if (n < 0 && errno == EINTR) continue;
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

struct studio_async_state;

static bool studio_async_is_stale(struct studio_async_state *st, uint32_t gen);

static site_studio_native_res_t site_studio_compile_native_checked(
    struct studio_async_state *st, const char *src, size_t src_len, uint32_t gen) {
    site_studio_native_res_t res;
    memset(&res, 0, sizeof(res));
    if (!src || src_len == 0u) {
        snprintf(res.diagnostics, sizeof(res.diagnostics), "Empty source buffer.");
        return res;
    }
    if (studio_async_is_stale(st, gen)) return res;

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

    /* Discard superseded / cancelled generations immediately before lint or dlopen */
    if (studio_async_is_stale(st, gen)) {
        (void)unlink(c_path);
        (void)unlink(so_path);
        (void)rmdir(tmp_dir);
        return res;
    }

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

    /* Re-check staleness right before dlopen() so superseded .so files are never loaded */
    if (studio_async_is_stale(st, gen)) {
        (void)unlink(so_path);
        (void)rmdir(tmp_dir);
        return res;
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

/* ==================== Non-Blocking Single-Flight Native Compiler Worker ==================== */

typedef struct studio_compile_msg {
    struct studio_compile_msg *next;
    struct studio_async_state *state;
    uint32_t                   gen;
    ig_scope_t                 host_scope;
    ig_node_t                  preview_root;
    site_studio_result_fn      on_result;
    void                      *ud;
    site_studio_native_res_t   res;
} studio_compile_msg_t;

typedef struct {
    uint32_t              gen;
    ig_scope_t            host_scope;
    ig_node_t             preview_root;
    site_studio_result_fn on_result;
    void                 *ud;
    char                 *src;
    size_t                src_len;
} studio_compile_req_t;

typedef struct studio_async_state {
    pthread_mutex_t       mu;
    pthread_cond_t        done_cv;
    ig_ctx_t             *ctx;
    site_app_t           *app;
    bool                  alive;
    uint32_t              active_gen;
    bool                  worker_running;
    uint32_t              active_workers;
    uint32_t              max_active_workers;
    bool                  has_pending;
    studio_compile_req_t  pending;
    studio_compile_msg_t *pending_msgs;
} studio_async_state_t;

static void site_studio_dispose_guest(ig_ctx_t *ctx, site_app_t *app);

static bool studio_async_is_stale(studio_async_state_t *st, uint32_t gen) {
    if (!st) return false;
    pthread_mutex_lock(&st->mu);
    bool stale = !st->alive || st->has_pending || (gen != st->active_gen);
    pthread_mutex_unlock(&st->mu);
    return stale;
}

static inline uint32_t site_studio_async_max_workers(const site_app_t *app) {
    if (!app || !app->studio_async) return 0u;
    studio_async_state_t *st = (studio_async_state_t *)app->studio_async;
    pthread_mutex_lock(&st->mu);
    uint32_t m = st->max_active_workers;
    pthread_mutex_unlock(&st->mu);
    return m;
}

static studio_async_state_t *studio_async_ensure(site_app_t *app) {
    if (!app) return NULL;
    if (app->studio_async) return (studio_async_state_t *)app->studio_async;
    studio_async_state_t *st = (studio_async_state_t *)calloc(1u, sizeof(*st));
    if (!st) return NULL;
    if (pthread_mutex_init(&st->mu, NULL) != 0) {
        free(st);
        return NULL;
    }
    if (pthread_cond_init(&st->done_cv, NULL) != 0) {
        pthread_mutex_destroy(&st->mu);
        free(st);
        return NULL;
    }
    st->ctx        = app->ctx;
    st->app        = app;
    st->alive      = true;
    st->active_gen = app->studio_compile_gen;
    app->studio_async = st;
    return st;
}

static void site_studio_invalidate_async(site_app_t *app) {
    if (!app) return;
    studio_async_state_t *st = (studio_async_state_t *)app->studio_async;
    if (!st) {
        app->studio_compile_gen++;
        return;
    }
    pthread_mutex_lock(&st->mu);
    st->active_gen = ++app->studio_compile_gen;
    if (st->has_pending) {
        free(st->pending.src);
        memset(&st->pending, 0, sizeof(st->pending));
        st->has_pending = false;
    }
    pthread_mutex_unlock(&st->mu);
}

static void studio_compile_async_deliver(ig_ctx_t *ctx, void *payload, void *ud) {
    (void)ud;
    studio_compile_msg_t *msg = (studio_compile_msg_t *)payload;
    if (!msg) return;
    studio_async_state_t *st = msg->state;
    if (!st) {
        if (msg->res.dl_handle) dlclose(msg->res.dl_handle);
        free(msg);
        return;
    }

    pthread_mutex_lock(&st->mu);
    studio_compile_msg_t **pp = &st->pending_msgs;
    while (*pp) {
        if (*pp == msg) { *pp = msg->next; break; }
        pp = &(*pp)->next;
    }
    bool valid = st->alive && !st->has_pending && (msg->gen == st->active_gen);
    site_app_t *app = st->app;
    pthread_mutex_unlock(&st->mu);

    if (!valid || !ctx || !app ||
        !ig_node_is_alive(ctx, msg->preview_root) ||
        !ig_node_eq(app->studio_guest_root, msg->preview_root)) {
        if (msg->res.dl_handle) dlclose(msg->res.dl_handle);
        free(msg);
        return;
    }

    if (!msg->res.ok) {
        if (msg->on_result) {
            msg->on_result(ctx, app, false, msg->res.compile_ms, 0u,
                           msg->res.lint_warnings, msg->res.diagnostics, msg->ud);
        }
        free(msg);
        return;
    }

    site_studio_dispose_guest(ctx, app);
    app->studio_dl_handle = msg->res.dl_handle;
    msg->res.dl_handle    = NULL;

    ig_scope_t parent_sc = ig_scope_is_alive(ctx, msg->host_scope)
                          ? msg->host_scope : ig_scope_current(ctx);
    app->studio_guest_scope = ig_scope_create(ctx, parent_sc);
    ig_scope_push(ctx, app->studio_guest_scope);
    app->studio_guest_scope_pushed = true;
    msg->res.mount_fn(ctx, app->win, msg->preview_root, NULL);
    if (app->studio_guest_scope_pushed) {
        ig_scope_pop(ctx);
        app->studio_guest_scope_pushed = false;
    }

    if (msg->on_result) {
        msg->on_result(ctx, app, true, msg->res.compile_ms, msg->res.binary_bytes,
                       msg->res.lint_warnings, msg->res.diagnostics, msg->ud);
    }
    free(msg);
}

static void *studio_compile_worker(void *arg) {
    studio_async_state_t *st = (studio_async_state_t *)arg;

    pthread_mutex_lock(&st->mu);
    st->active_workers++;
    if (st->active_workers > st->max_active_workers) {
        st->max_active_workers = st->active_workers;
    }
    pthread_mutex_unlock(&st->mu);

    for (;;) {
        studio_compile_req_t req;
        memset(&req, 0, sizeof(req));

        pthread_mutex_lock(&st->mu);
        if (!st->alive || !st->has_pending) {
            if (st->has_pending) {
                free(st->pending.src);
                memset(&st->pending, 0, sizeof(st->pending));
                st->has_pending = false;
            }
            if (st->active_workers > 0u) st->active_workers--;
            st->worker_running = false;
            pthread_cond_broadcast(&st->done_cv);
            pthread_mutex_unlock(&st->mu);
            return NULL;
        }
        req = st->pending;
        memset(&st->pending, 0, sizeof(st->pending));
        st->has_pending = false;
        bool stale_already = (req.gen != st->active_gen);
        pthread_mutex_unlock(&st->mu);

        if (stale_already) {
            free(req.src);
            continue;
        }

        site_studio_native_res_t res =
            site_studio_compile_native_checked(st, req.src, req.src_len, req.gen);
        free(req.src);
        req.src = NULL;

        void *stale_dl = NULL;
        pthread_mutex_lock(&st->mu);
        bool current = st->alive && !st->has_pending && (req.gen == st->active_gen) && st->ctx != NULL;
        bool posted  = false;
        if (current) {
            studio_compile_msg_t *msg = (studio_compile_msg_t *)calloc(1u, sizeof(*msg));
            if (msg) {
                msg->state        = st;
                msg->gen          = req.gen;
                msg->host_scope   = req.host_scope;
                msg->preview_root = req.preview_root;
                msg->on_result    = req.on_result;
                msg->ud           = req.ud;
                msg->res          = res;
                msg->next         = st->pending_msgs;
                st->pending_msgs  = msg;
                posted = ig_async_post(st->ctx, studio_compile_async_deliver, msg, NULL);
                if (!posted) {
                    st->pending_msgs = msg->next;
                    free(msg);
                }
            }
        }
        if (!posted) stale_dl = res.dl_handle;
        pthread_mutex_unlock(&st->mu);

        if (stale_dl) dlclose(stale_dl);
    }
}

static void site_studio_shutdown_async(ig_ctx_t *ctx, site_app_t *app) {
    if (!app) return;
    studio_async_state_t *st = (studio_async_state_t *)app->studio_async;
    if (st) {
        pthread_mutex_lock(&st->mu);
        st->alive      = false;
        st->active_gen = ++app->studio_compile_gen;
        if (st->has_pending) {
            free(st->pending.src);
            memset(&st->pending, 0, sizeof(st->pending));
            st->has_pending = false;
        }
        while (st->worker_running) {
            pthread_cond_wait(&st->done_cv, &st->mu);
        }
        pthread_mutex_unlock(&st->mu);

        /* Drain queued callbacks while st is still valid (each sees !alive, dlcloses & frees) */
        if (ctx) (void)ig_async_drain(ctx);

        pthread_mutex_lock(&st->mu);
        studio_compile_msg_t *cur = st->pending_msgs;
        st->pending_msgs = NULL;
        pthread_mutex_unlock(&st->mu);

        while (cur) {
            studio_compile_msg_t *nxt = cur->next;
            if (cur->res.dl_handle) dlclose(cur->res.dl_handle);
            free(cur);
            cur = nxt;
        }

        pthread_cond_destroy(&st->done_cv);
        pthread_mutex_destroy(&st->mu);
        free(st);
        app->studio_async = NULL;
    }
    if (app->studio_dl_handle) {
        dlclose(app->studio_dl_handle);
        app->studio_dl_handle = NULL;
    }
}

#else

static inline void site_studio_shutdown_async(ig_ctx_t *ctx, site_app_t *app) {
    (void)ctx;
    (void)app;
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
    site_studio_invalidate_async(app);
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
    studio_async_state_t *ast = studio_async_ensure(app);
    if (!ast) {
        if (on_result) {
            on_result(ctx, app, false, 0.0, 0u, 0u, "Failed to initialize async compiler state.", ud);
        }
        return;
    }

    char *src_copy = (char *)malloc(src_len + 1u);
    if (!src_copy) {
        if (on_result) {
            on_result(ctx, app, false, 0.0, 0u, 0u, "Out of memory starting native compile.", ud);
        }
        return;
    }
    memcpy(src_copy, src, src_len);
    src_copy[src_len] = '\0';

    bool spawn_failed = false;
    pthread_mutex_lock(&ast->mu);
    if (!ast->alive) {
        pthread_mutex_unlock(&ast->mu);
        free(src_copy);
        return;
    }
    uint32_t gen = ++app->studio_compile_gen;
    ast->ctx        = ctx;
    ast->active_gen = gen;

    /* Single-flight coalescing: replace any queued pending compile with the latest request */
    if (ast->has_pending) {
        free(ast->pending.src);
        memset(&ast->pending, 0, sizeof(ast->pending));
    }
    ast->pending.gen          = gen;
    ast->pending.host_scope   = host_scope;
    ast->pending.preview_root = preview_root;
    ast->pending.on_result    = on_result;
    ast->pending.ud           = ud;
    ast->pending.src          = src_copy;
    ast->pending.src_len      = src_len;
    ast->has_pending          = true;

    if (!ast->worker_running) {
        ast->worker_running = true;
        pthread_t th;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        if (pthread_create(&th, &attr, studio_compile_worker, ast) != 0) {
            ast->worker_running = false;
            free(ast->pending.src);
            memset(&ast->pending, 0, sizeof(ast->pending));
            ast->has_pending = false;
            pthread_cond_broadcast(&ast->done_cv);
            spawn_failed = true;
        }
        pthread_attr_destroy(&attr);
    }
    pthread_mutex_unlock(&ast->mu);

    if (spawn_failed && on_result) {
        on_result(ctx, app, false, 0.0, 0u, 0u, "Failed to spawn native compiler thread.", ud);
    }
#endif
}

#endif /* IGNI_FLAGSHIP_SITE_STUDIO_COMPILER_H */
