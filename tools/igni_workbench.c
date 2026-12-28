#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "igni_cmds.h"
#include "igni_toon.h"
#include <igni/igni.h>
#include <igni/core/ig_workbench.h>
#include <igni/workbench/ig_workbench.h>
#include <igni/backends/wayland/ig_wayland.h>

#include <ctype.h>
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/*
 * igni workbench — Native Linux OS Adapter for the Shared Pure-C11 Workbench UI
 *
 * Handles CLI argument parsing, --detach daemonization, zero-idle OS poll()
 * inotify watching, staged dlopen() .so hot-reloading, standalone --shader .frag
 * watching, atomic JSON file persistence, and Unix socket ctl dispatch.
 *
 * All UI, review pins, A/B diffing, Inspector integration, and Shaders Studio
 * rendering live in the shared pure-ISO-C11 module `src/workbench/ig_workbench_ui.c`.
 */

#define WB_MAX_WATCHES 256u

typedef struct {
    char path[512];
    char dir[512];
    char base[256]; /* empty when watching an entire directory for .c/.h edits */
    bool is_dir;
    bool is_so;
    bool is_shader;
    int  wd;
} wb_watch_entry_t;

typedef struct {
    char   build_cmd[512];
    char   auto_build_path[512];
    char   self_exe[512];
    char   so_path[512];
    char   extra_incs[8][256];
    size_t extra_inc_count;
    char   extra_libs[8][64];
    size_t extra_lib_count;
} wb_build_req_t;

typedef struct {
    char                          so_path[512];
    char                          shader_path[512];
    char                          stage_dir[256];
    char                          loaded_copy[512];
    wb_watch_entry_t              watches[WB_MAX_WATCHES];
    uint32_t                      watch_count;
    char                          build_cmd[512];
    char                          auto_build_path[512];
    char                          self_exe[512];
    char                          extra_incs[8][256];
    size_t                        extra_inc_count;
    char                          extra_libs[8][64];
    size_t                        extra_lib_count;
    bool                          auto_built_so;
    bool                          initial_build_done;
    bool                          detached_child;
    int                           ready_pipe_fd;
    char                          ctl_sock[256];
    char                          comments_file[512];
    char                          ab_file[512];
    int                           inotify_fd;
    int                           sig_pipe[2];
    bool                          sig_reinstalled;
    bool                          bare_mode;
    ig_timer_t                    debounce_timer;
    bool                          pending_src_rebuild;
    bool                          pending_so_reload;
    bool                          pending_shader_reload;
    ig_sig_t                      shader_animate_sig;
    ig_doc_t                      shader_doc;

    pthread_mutex_t               build_mu;
    bool                          build_mu_inited;
    pthread_t                     build_thread;
    bool                          build_thread_active;
    bool                          build_in_flight;
    bool                          build_pending_retrigger;
    bool                          build_shutting_down;
    bool                          build_force_reload;
    pid_t                         build_child_pid;
    wb_build_req_t                build_req;
    bool                          build_res_ready;
    bool                          build_res_ok;
    char                          build_res_err[512];

    void                         *dl_handle;
    void                         *state_dl;
    char                          state_copy[512];
    const ig_workbench_module_t  *mod;
    void                         *mod_state;
    uint32_t                      mod_state_size;
    bool                          mod_inited;
    bool                          reloading;
    bool                          pending_reload_retrigger;
    struct timespec               last_mtime;
    uint32_t                      reload_gen;
    double                        last_reload_ms;
    char                          last_err[256];
    char                          build_err[512];

    ig_wl_backend_t              *be;
    ig_ctx_t                     *ctx;
    ig_win_t                      win;
    ig_node_t                     bare_stage;
    ig_scope_t                    guest_scope_parent;
    ig_scope_t                    guest_owner_scope;
    ig_scope_t                    state_scope;
    ig_scope_t                    mod_scope;
    ig_wb_t                      *wb;
} wb_cli_t;

static volatile sig_atomic_t g_wb_quit       = 0;
static volatile sig_atomic_t g_wb_in_fatal   = 0;
static volatile int          g_wb_sig_pipe_w = -1;
static char                  g_wb_status_path[560] = "";
static char                  g_wb_sock_path[512]   = "";
static char                  g_wb_log_path[512]    = "";

static bool wb_write_file_atomic(const char *path, const char *data, size_t len);
static int wb_sock_connect_timeout(const char *, int, pid_t *, uid_t *, int *);
static bool wb_pid_is_igni_workbench(pid_t);
static void wb_cleanup_dead_child_sock(const char *);
static double wb_now_ms(void);
static bool wb_has_watch(const wb_cli_t *cli, const char *path);
#include "igni_workbench_monitor.h"

static void wb_write_status_file(const char *status, const char *reason,
                                 int code, const char *detail) {
    if (wb_event_fd >= 0) {
        if (strcmp(status, "running")) {
            snprintf(wb_current.reason, sizeof(wb_current.reason), "%s", reason);
            wb_current.code = code;
            wb_emit("exit", -1, detail);
        }
        return;
    }
    if (!g_wb_status_path[0]) return;
    char buf[1600];
    int n = snprintf(buf, sizeof(buf),
                     "status=%s\nreason=%s\ncode=%d\npid=%ld\nsock=%s\nlog=%s\ndetail=%s\n",
                     status ? status : "exited",
                     reason ? reason : "unknown",
                     code,
                     (long)getpid(),
                     g_wb_sock_path,
                     g_wb_log_path,
                     detail ? detail : "");
    if (n <= 0) return;
    size_t len = (size_t)n < sizeof(buf) ? (size_t)n : (sizeof(buf) - 1u);
    (void)wb_write_file_atomic(g_wb_status_path, buf, len);
}

static size_t wb_append_cstr_safe(char *dst, size_t pos, size_t cap, const char *s) {
    if (!dst || !s || pos >= cap) return pos;
    while (*s && pos + 1u < cap) dst[pos++] = *s++;
    dst[pos] = '\0';
    return pos;
}

static size_t wb_append_i32_safe(char *dst, size_t pos, size_t cap, int v) {
    char tmp[16];
    size_t n = 0u;
    unsigned int uv = (v < 0) ? (unsigned int)(-(long)v) : (unsigned int)v;
    if (v < 0 && pos + 1u < cap) dst[pos++] = '-';
    do {
        tmp[n++] = (char)('0' + (uv % 10u));
        uv /= 10u;
    } while (uv > 0u && n < sizeof(tmp));
    while (n > 0u && pos + 1u < cap) dst[pos++] = tmp[--n];
    if (pos < cap) dst[pos] = '\0';
    return pos;
}

/* 100% async-signal-safe crash reporter: never calls snprintf(), malloc(), or
 * libgcc _Unwind_Backtrace() (which segfaults on unmapped PCs and corrupts cores). */
static void wb_on_fatal_signal(int sig) {
    if (g_wb_in_fatal) _exit(128 + (sig & 0x7F));
    g_wb_in_fatal = 1;
    if (wb_event_fd < 0 && g_wb_status_path[0]) {
        int fd = open(g_wb_status_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (fd >= 0) {
            char buf[256];
            size_t pos = 0u;
            pos = wb_append_cstr_safe(buf, pos, sizeof(buf), "status=crashed\nreason=signal\ncode=");
            pos = wb_append_i32_safe(buf, pos, sizeof(buf), sig);
            pos = wb_append_cstr_safe(buf, pos, sizeof(buf), "\ndetail=fatal signal ");
            pos = wb_append_i32_safe(buf, pos, sizeof(buf), sig);
            pos = wb_append_cstr_safe(buf, pos, sizeof(buf), "\n");
            ssize_t w = write(fd, buf, pos);
            (void)w;
            close(fd);
        }
    }
    if (wb_event_fd < 0 && g_wb_sock_path[0]) (void)unlink(g_wb_sock_path);
    {
        char msg[96];
        size_t pos = 0u;
        pos = wb_append_cstr_safe(msg, pos, sizeof(msg), "[igni workbench] CRASH fatal signal ");
        pos = wb_append_i32_safe(msg, pos, sizeof(msg), sig);
        pos = wb_append_cstr_safe(msg, pos, sizeof(msg), "\n");
        ssize_t w = write(STDERR_FILENO, msg, pos);
        (void)w;
    }
    struct sigaction dfl;
    memset(&dfl, 0, sizeof(dfl));
    dfl.sa_handler = SIG_DFL;
    sigemptyset(&dfl.sa_mask);
    (void)sigaction(sig, &dfl, NULL);
    raise(sig);
}

static void wb_sig_handler(int sig) {
    (void)sig;
    g_wb_quit = 1;
    int fd = g_wb_sig_pipe_w;
    if (fd >= 0) {
        char b = 1;
        ssize_t nw = write(fd, &b, 1u);
        (void)nw;
    }
}

static void wb_install_sig_handlers(struct sigaction *old_int, struct sigaction *old_term) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = wb_sig_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    (void)sigaction(SIGINT, &sa, old_int);
    (void)sigaction(SIGTERM, &sa, old_term);
}

static void wb_on_sig_pipe(int fd, short revents, void *ud) {
    (void)revents;
    char buf[32];
    while (read(fd, buf, sizeof(buf)) > 0) {}
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (cli && cli->be) cli->be->running = false;
}

static double wb_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

static double wb_ops_now_ms(void *ud) {
    (void)ud;
    return wb_now_ms();
}

static const char *wb_path_base(const char *path) {
    if (!path || !path[0]) return "Workbench";
    const char *slash = strrchr(path, '/');
    return (slash && slash[1]) ? (slash + 1) : path;
}

static bool wb_write_file_atomic(const char *path, const char *data, size_t len) {
    if (!path || !path[0]) return false;
    char tmp_path[576];
    int wn = snprintf(tmp_path, sizeof(tmp_path), "%s.XXXXXX", path);
    if (wn <= 0 || (size_t)wn >= sizeof(tmp_path)) return false;

    int fd = mkstemp(tmp_path);
    if (fd < 0) return false;

    FILE *fp = fdopen(fd, "wb");
    if (!fp) {
        close(fd);
        unlink(tmp_path);
        return false;
    }

    size_t w = (len > 0u) ? fwrite(data, 1u, len, fp) : 0u;
    bool ok = (w == len) && (fflush(fp) == 0) && !ferror(fp);
    if (fclose(fp) != 0) ok = false;
    if (ok) {
        if (rename(tmp_path, path) != 0) {
            unlink(tmp_path);
            ok = false;
        }
    } else {
        unlink(tmp_path);
    }
    return ok;
}

static char *wb_read_file_all(const char *path, size_t max_bytes, size_t *out_len) {
    if (out_len) *out_len = 0u;
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 0L || (size_t)sz > max_bytes) { fclose(fp); return NULL; }
    rewind(fp);
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return NULL; }
    size_t nr = (sz > 0L) ? fread(buf, 1u, (size_t)sz, fp) : 0u;
    fclose(fp);
    buf[nr] = '\0';
    if (out_len) *out_len = nr;
    return buf;
}

static void wb_json_escape_cli(ig_str_buf_t *out, const char *s) {
    ig_str_buf_append_cstr(out, "\"");
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        if (*p == '"' || *p == '\\') {
            char e[2] = { '\\', (char)*p };
            ig_str_buf_append(out, e, 2u);
        } else if (*p == '\n') {
            ig_str_buf_append_cstr(out, "\\n");
        } else if (*p == '\r') {
            ig_str_buf_append_cstr(out, "\\r");
        } else if (*p == '\t') {
            ig_str_buf_append_cstr(out, "\\t");
        } else if (*p < 0x20u) {
            char u[8];
            snprintf(u, sizeof(u), "\\u%04x", (unsigned)*p);
            ig_str_buf_append_cstr(out, u);
        } else {
            char ch = (char)*p;
            ig_str_buf_append(out, &ch, 1u);
        }
    }
    ig_str_buf_append_cstr(out, "\"");
}

#include "igni_workbench_build.h"
#include "igni_workbench_detach.h"

/* ==================== Host Adapter Callbacks for Shared Workbench UI ==================== */

static const char *wb_ops_get_route(void *ud) {
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (cli && cli->be && cli->be->current_route[0]) return cli->be->current_route;
    return NULL;
}

static void wb_ops_navigate_route(const char *route, void *ud) {
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli || !cli->mod || !cli->mod->on_route) return;
    bool pushed = false;
    if (cli->ctx && !ig_scope_is_null(cli->mod_scope) &&
        ig_scope_is_alive(cli->ctx, cli->mod_scope)) {
        ig_scope_push(cli->ctx, cli->mod_scope);
        pushed = true;
    }
    cli->mod->on_route(cli->ctx, route, cli->mod_state);
    if (pushed) ig_scope_pop(cli->ctx);
}

static bool wb_ops_reload_request(void *ud) {
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli) return false;
    if (cli->build_cmd[0] || cli->auto_build_path[0]) {
        return wb_start_async_build_ex(cli, true);
    }
    return wb_reload_active(cli, true);
}

static bool wb_ops_save_comments(const char *json, size_t len, void *ud) {
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli || !cli->comments_file[0]) return false;
    return wb_write_file_atomic(cli->comments_file, json, len);
}

static bool wb_ops_load_comments(ig_str_buf_t *out, void *ud) {
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli || !cli->comments_file[0] || !out) return false;
    size_t len = 0u;
    char *buf = wb_read_file_all(cli->comments_file, 8u * 1024u * 1024u, &len);
    if (!buf) return false;
    ig_str_buf_set(out, buf, len);
    free(buf);
    return len > 0u;
}

static bool wb_ops_save_ab(const char *json, size_t len, void *ud) {
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli || !cli->ab_file[0]) return false;
    return wb_write_file_atomic(cli->ab_file, json, len);
}

static bool wb_ops_load_ab(ig_str_buf_t *out, void *ud) {
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli || !cli->ab_file[0] || !out) return false;
    size_t len = 0u;
    char *buf = wb_read_file_all(cli->ab_file, 2u * 1024u * 1024u, &len);
    if (!buf) return false;
    ig_str_buf_set(out, buf, len);
    free(buf);
    return len > 0u;
}

static bool wb_try_shader_cand(const char *cand, char *out, size_t cap) {
    if (!cand || !cand[0] || !out || cap == 0u) return false;
    if (access(cand, R_OK) != 0) return false;
    size_t n = strlen(cand);
    if (n >= cap) n = cap - 1u;
    memcpy(out, cand, n);
    out[n] = '\0';
    return true;
}

static bool wb_shader_find_in_dir(const char *dir, const char *stem, char *out, size_t cap) {
    if (!dir || !dir[0] || !stem || !stem[0]) return false;
    char cand[640];
    snprintf(cand, sizeof(cand), "%.450s/shaders/%.120s.frag", dir, stem);
    if (wb_try_shader_cand(cand, out, cap)) return true;
    snprintf(cand, sizeof(cand), "%.446s/src/shaders/%.120s.frag", dir, stem);
    if (wb_try_shader_cand(cand, out, cap)) return true;
    snprintf(cand, sizeof(cand), "%.458s/%.120s.frag", dir, stem);
    if (wb_try_shader_cand(cand, out, cap)) return true;
    return false;
}

static bool wb_shader_find_src_path(const wb_cli_t *cli, const ig_shader_info_t *info,
                                    char *out, size_t cap) {
    if (!out || cap == 0u) return false;
    out[0] = '\0';
    if (!info) return false;
    if (info->source_path && info->source_path[0] &&
        wb_try_shader_cand(info->source_path, out, cap)) {
        return true;
    }
    if (!info->name || !info->name[0]) return false;

    const char *stem = strrchr(info->name, '.');
    stem = stem ? (stem + 1) : info->name;
    const char *sl = strrchr(stem, '/');
    if (sl) stem = sl + 1;

    if (cli && cli->auto_build_path[0]) {
        char base_dir[512];
        struct stat st;
        snprintf(base_dir, sizeof(base_dir), "%s", cli->auto_build_path);
        if (stat(base_dir, &st) != 0 || !S_ISDIR(st.st_mode)) {
            char *sep = strrchr(base_dir, '/');
            if (sep) *sep = '\0';
            else snprintf(base_dir, sizeof(base_dir), ".");
        }
        if (wb_shader_find_in_dir(base_dir, stem, out, cap)) return true;
    }
    if (cli) {
        for (uint32_t i = 0u; i < cli->watch_count && i < WB_MAX_WATCHES; i++) {
            const char *wdir = cli->watches[i].dir[0] ? cli->watches[i].dir : cli->watches[i].path;
            if (wb_shader_find_in_dir(wdir, stem, out, cap)) return true;
        }
    }

    char cand[640];
    static const char *const k_dirs[3] = {
        "shaders", "src/shaders", "."
    };
    for (int i = 0; i < 3; i++) {
        snprintf(cand, sizeof(cand), "%s/%.120s.frag", k_dirs[i], stem);
        if (wb_try_shader_cand(cand, out, cap)) return true;
    }
    if (cli && cli->so_path[0]) {
        char dir[512];
        snprintf(dir, sizeof(dir), "%s", cli->so_path);
        char *s = strrchr(dir, '/');
        if (s) {
            *s = '\0';
            snprintf(cand, sizeof(cand), "%.450s/shaders/%.120s.frag", dir, stem);
            if (wb_try_shader_cand(cand, out, cap)) return true;
            snprintf(cand, sizeof(cand), "%.447s/../shaders/%.120s.frag", dir, stem);
            if (wb_try_shader_cand(cand, out, cap)) return true;
        }
    }
    return false;
}

static bool wb_ops_load_shader_source(const ig_shader_info_t *info, ig_str_buf_t *out_src,
                                      char *out_path, size_t path_cap, void *ud) {
    const wb_cli_t *cli = (const wb_cli_t *)ud;
    if (!cli || !info || !out_src) return false;
    char found[256];
    if (!wb_shader_find_src_path(cli, info, found, sizeof(found))) return false;
    size_t len = 0u;
    char *src = wb_read_file_all(found, 4u * 1024u * 1024u, &len);
    if (!src) return false;
    ig_str_buf_set(out_src, src, len);
    free(src);
    if (out_path && path_cap > 0u) snprintf(out_path, path_cap, "%s", found);
    return len > 0u;
}

/* ==================== Wayland App Hooks ==================== */

static void wb_on_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {
    wb_cli_t *cli = (wb_cli_t *)ud;
    cli->ctx = ctx;
    cli->win = win;

    ig_wb_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.embedded         = false;
    cfg.shader_only_mode = (cli->shader_path[0] != '\0');
    cfg.badge_text       = "WORKBENCH";
    cfg.initial_status   = "Loading module...";
    cfg.ud               = cli;
    cfg.ops.now_ms                = wb_ops_now_ms;
    cfg.ops.get_route             = wb_ops_get_route;
    cfg.ops.on_navigate_route     = wb_ops_navigate_route;
    cfg.ops.on_reload_request     = wb_ops_reload_request;
    cfg.ops.on_save_comments_json = wb_ops_save_comments;
    cfg.ops.on_load_comments_json = wb_ops_load_comments;
    cfg.ops.on_save_ab_json       = wb_ops_save_ab;
    cfg.ops.on_load_ab_json       = wb_ops_load_ab;
    cfg.ops.on_load_shader_source = wb_ops_load_shader_source;

    if (!cli->bare_mode) {
        cli->wb = ig_wb_create(&cfg);
        if (cli->wb) {
            (void)ig_wb_mount_into(cli->wb, ctx, win, ig_win_root(ctx, win));
        }
    } else {
        /* Dedicated full-bleed stage inside win_root so clearing guest children
         * on reload never wipes window overlay services (palette/toasts/menus/hints). */
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            cli->bare_stage = ig_build_box(ctx, &(const ig_box_t){
                .fill = true, .dir = IG_DIR_COL,
                .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                .clip_overflow = true,
            });
        }
    }
    /* Anchor guest teardown on a child scope disposed BEFORE wb->ui_scope destroys stage_content.
     * Module scopes are siblings created after it so wb_on_cleanup (on_unmount) still runs
     * while state_scope / mod_scope are alive during context teardown. */
    cli->guest_scope_parent = ig_scope_current(ctx);
    cli->guest_owner_scope  = ig_scope_create(ctx, cli->guest_scope_parent);
    ig_scope_push(ctx, cli->guest_owner_scope);
    ig_on_cleanup(ctx, wb_on_cleanup, cli);
    ig_scope_pop(ctx);

    if (!cli->bare_mode) wb_init_inotify(cli);
    if (cli->auto_build_path[0] && !cli->initial_build_done) {
        struct stat st;
        if (cli->auto_built_so || stat(cli->so_path, &st) != 0) {
            (void)wb_run_build_cmd(cli);
            cli->initial_build_done = true;
        }
    }
    (void)wb_reload_active(cli, false);
    if (cli->wb) ig_wb_sync_from_host(cli->wb);
}

static void wb_on_backend_ready(ig_wl_backend_t *be, ig_ctx_t *ctx, ig_win_t win, void *ud) {
    (void)ctx; (void)win;
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli) return;
    cli->be = be;
    if (be && cli->detached_child) {
        be->on_ctl_done = wb_control_done;
        be->ctl_sock_keep_on_destroy = (wb_event_fd >= 0);
    }
    if (be && cli->inotify_fd >= 0) {
        (void)ig_wl_backend_add_fd(be, cli->inotify_fd, POLLIN, wb_on_inotify_fd, cli);
    }
    if (be && cli->sig_pipe[0] >= 0) {
        (void)ig_wl_backend_add_fd(be, cli->sig_pipe[0], POLLIN, wb_on_sig_pipe, cli);
    }
    if (be && g_wb_quit) {
        be->running = false;
    }
    if (cli->wb) ig_wb_sync_from_host(cli->wb);
}

static void wb_on_route(ig_ctx_t *ctx, const char *hash, void *ud) {
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli || cli->reloading) return;
    if (hash) {
        size_t n = strspn(hash, "#/abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-");
        snprintf(wb_current.route, sizeof(wb_current.route), "%.*s", (int)n, hash);
        wb_emit("route", 0, NULL);
    }
    if (cli->mod && cli->mod->on_route) {
        bool pushed = false;
        if (ctx && !ig_scope_is_null(cli->mod_scope) && ig_scope_is_alive(ctx, cli->mod_scope)) {
            ig_scope_push(ctx, cli->mod_scope);
            pushed = true;
        }
        cli->mod->on_route(ctx, hash, cli->mod_state);
        if (pushed) ig_scope_pop(ctx);
    }
    if (cli->wb) ig_wb_notify_route(cli->wb, hash);
}

static bool wb_tick(ig_ctx_t *ctx, float dt_sec, void *ud) {
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli) return false;
    if (!cli->sig_reinstalled) {
        cli->sig_reinstalled = true;
        wb_install_sig_handlers(NULL, NULL);
    }
    if (cli->ready_pipe_fd >= 0 && cli->be && cli->be->ctl_fd >= 0) {
        if (cli->so_path[0] && !cli->mod) {
            wb_detach_signal_error(cli, *cli->last_err ? cli->last_err : cli->build_err);
            cli->be->running = false;
            return false;
        }
        wb_detach_signal_ready(cli);
    }
    if (g_wb_quit) {
        if (cli->be) cli->be->running = false;
        return false;
    }
    if (cli->pending_reload_retrigger && !cli->reloading && !cli->build_in_flight) {
        cli->pending_reload_retrigger = false;
        (void)wb_reload_active(cli, cli->mod != NULL || cli->reload_gen > 0u);
    }
    bool wants = false;
    if (!cli->reloading && cli->mod && cli->mod->on_tick) {
        bool pushed = false;
        if (ctx && !ig_scope_is_null(cli->mod_scope) && ig_scope_is_alive(ctx, cli->mod_scope)) {
            ig_scope_push(ctx, cli->mod_scope);
            pushed = true;
        }
        wants = cli->mod->on_tick(ctx, dt_sec, cli->mod_state);
        if (pushed) ig_scope_pop(ctx);
    }
    if (cli->wb && ig_wb_tick(cli->wb, dt_sec)) wants = true;
    return wants;
}

static bool wb_resolve_incident(wb_cli_t *cli, const char *args) {
    char id[33], proof[128], tail;
    if (wb_event_fd < 0 || cli->build_in_flight || cli->reloading || !cli->reload_gen ||
        *cli->build_err || *cli->last_err ||
        sscanf(args, "%32[0-9a-f] %127[a-zA-Z0-9_.:/-] %c", id, proof, &tail) != 2 ||
        strlen(id) != 32 || args[32] != ' ' || !strcmp(id, wb_session)) return false;
    char path[384], evidence[384], buf[256];
    snprintf(path, sizeof(path), "%s.%s.incident.json", cli->ctl_sock, id);
    snprintf(evidence, sizeof(evidence), "%s.%s.resolved.json", cli->ctl_sock, id);
    struct stat st;
    if (lstat(path, &st) || !S_ISREG(st.st_mode) || st.st_uid != geteuid() ||
        access(evidence, F_OK) == 0) return false;
    char *snapshot = wb_read_file_all(path, 65536, NULL);
    char cwd[PATH_MAX];
    ig_str_buf_t key;
    ig_str_buf_init(&key, ig_alloc_default());
    ig_str_buf_set_cstr(&key, "\"cwd\":");
    if (getcwd(cwd, sizeof(cwd))) wb_json_escape_cli(&key, cwd);
    else cwd[0] = 0;
    bool matches = *cwd && snapshot && !strncmp(snapshot, "{\"session\":\"", 12) &&
                   !strncmp(snapshot + 12, id, 32) && strstr(snapshot, ig_str_buf_cstr(&key));
    ig_str_buf_free(&key);
    free(snapshot);
    if (!matches) return false;
    snprintf(buf, sizeof(buf), "{\"session\":\"%s\",\"verified_in\":\"%s\",\"regression\":\"%s\"}\n", id, wb_session, proof);
    if (!wb_write_file_atomic(evidence, buf, strlen(buf))) return false;
    wb_emit("resolved", 0, id);
    return true;
}

static bool wb_on_ctl_cmd(ig_ctx_t *ctx, const char *line, ig_str_buf_t *resp, void *ud) {
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli || !line) return false;

    if (cli->detached_child) {
        size_t n = strspn(line, "abcdefghijklmnopqrstuvwxyz-");
        snprintf(wb_current.action, sizeof(wb_current.action), "%.*s", (int)n, line);
        wb_emit("control", 1, NULL);
        if (!strcmp(line, "workbench-replace")) {
            wb_replaced = true;
            cli->be->running = false;
            ig_str_buf_set_cstr(resp, "{\"ok\":true}\n");
            return true;
        }
        if (!strncmp(line, "incident-resolve ", 17)) {
            bool ok = wb_resolve_incident(cli, line + 17);
            ig_str_buf_set_cstr(resp, ok ? "{\"ok\":true}\n" :
                "{\"ok\":false,\"error\":\"need healthy preview, unresolved session and regression name\"}\n");
            return true;
        }
    }
    if (strcmp(line, "workbench-status") == 0) {
        const char *err = cli->build_err[0] ? cli->build_err : cli->last_err;
        bool has_err = (err && err[0] != '\0');
        const char *first_watch = "";
        uint32_t user_watches = 0u;
        for (uint32_t i = 0u; i < cli->watch_count; i++) {
            if (!cli->watches[i].is_so) {
                if (!first_watch[0]) first_watch = cli->watches[i].path;
                user_watches++;
            }
        }
        const char *st_title = (cli->mod && cli->mod->title) ? cli->mod->title
                             : (cli->shader_path[0] ? wb_path_base(cli->shader_path) : "");
        ig_str_buf_set_cstr(resp, "{\"ok\":true,\"module\":");
        wb_json_escape_cli(resp, cli->so_path);
        ig_str_buf_append_cstr(resp, ",\"shader\":");
        wb_json_escape_cli(resp, cli->shader_path);
        ig_str_buf_append_cstr(resp, ",\"watch\":");
        wb_json_escape_cli(resp, first_watch);
        ig_str_buf_append_cstr(resp, ",\"title\":");
        wb_json_escape_cli(resp, st_title);
        ig_str_buf_append_cstr(resp, ",\"ctl_sock\":");
        wb_json_escape_cli(resp, cli->ctl_sock);
        char nums[224];
        snprintf(nums, sizeof(nums),
                 ",\"watch_count\":%u,\"idle_timers\":%u,\"reload_gen\":%u,\"last_reload_ms\":%.3f,\"has_error\":%s,\"error\":",
                 user_watches, ctx ? ig_timer_active_count(ctx) : 0u,
                 cli->reload_gen, cli->last_reload_ms, has_err ? "true" : "false");
        ig_str_buf_append_cstr(resp, nums);
        wb_json_escape_cli(resp, has_err ? err : "");
        ig_str_buf_append_cstr(resp, ",\"session\":");
        wb_json_escape_cli(resp, wb_session);
        ig_str_buf_append_cstr(resp, ",\"targets\":[]}\n");
        return true;
    }

    if (strcmp(line, "reload") == 0) {
        bool ok = true;
        bool has_build = (cli->build_cmd[0] != '\0' || cli->auto_build_path[0] != '\0');
        bool is_live_wl = (cli->be && !cli->be->headless && cli->be->dpy != NULL);
        if (has_build && is_live_wl) {
            uint32_t gen_before = cli->reload_gen;
            if (!cli->build_in_flight) {
                ok = wb_start_async_build_ex(cli, true);
            } else {
                cli->build_force_reload = true;
            }
            if (ok) {
                wb_pump_wl_while_building(cli);
                ok = (cli->build_err[0] == '\0' && cli->last_err[0] == '\0' &&
                      cli->reload_gen > gen_before);
            }
        } else {
            uint32_t gen_before_pump = cli->reload_gen;
            if (cli->build_in_flight) {
                wb_pump_wl_while_building(cli);
            }
            if (cli->reload_gen > gen_before_pump && !cli->build_err[0]) {
                /* The in-flight build already rebuilt and loaded the current source
                 * during the pump; never hot-reload the same content a second time. */
                ok = true;
            } else {
                if (has_build) ok = wb_run_build_cmd(cli);
                if (ok) ok = wb_reload_active(cli, true);
            }
        }
        if (ctx && !ig_win_is_null(cli->win)) {
            ig_frame_begin(ctx);
            ig_layout_solve(ctx, cli->win);
            ig_frame_end(ctx);
            if (cli->wb && ig_ab_count(ctx) > 0u) {
                ig_wb_ab_sync(cli->wb, true, false, true);
            }
        }
        const char *err = cli->build_err[0] ? cli->build_err : cli->last_err;
        const char *rl_title = (cli->mod && cli->mod->title) ? cli->mod->title
                             : (cli->shader_path[0] ? wb_path_base(cli->shader_path) : "");
        char head[128];
        snprintf(head, sizeof(head),
                 "{\"ok\":%s,\"reload_gen\":%u,\"last_reload_ms\":%.3f,\"title\":",
                 ok ? "true" : "false", cli->reload_gen, cli->last_reload_ms);
        ig_str_buf_set_cstr(resp, head);
        wb_json_escape_cli(resp, rl_title);
        if (!ok) {
            ig_str_buf_append_cstr(resp, ",\"error\":");
            wb_json_escape_cli(resp, (err && err[0]) ? err : "reload failed");
        }
        ig_str_buf_append_cstr(resp, "}\n");
        return true;
    }

    return ig_wb_handle_ctl_cmd(cli->wb, line, resp);
}

/* ==================== CLI Entry Point ==================== */

static bool wb_is_app_target(const char *path, bool *is_dir_out) {
    if (is_dir_out) *is_dir_out = false;
    if (!path || !path[0]) return false;
    struct stat st;
    if (stat(path, &st) != 0) return false;
    if (S_ISDIR(st.st_mode)) {
        if (is_dir_out) *is_dir_out = true;
        return true;
    }
    size_t n = strlen(path);
    return S_ISREG(st.st_mode) && n > 2u && strcmp(path + n - 2u, ".c") == 0;
}

static bool wb_flag_takes_value(const char *arg) {
    static const char *const k_val_flags[] = {
        "--size", "--font-size", "--dpi", "--route", "--dump-png", "--screenshot",
        "--trace-json", "--theme", "--frames", "--export-png", "--click", "--hover",
        "--scroll", "--type", "--key", "--wait-ms", "--scale"
    };
    for (size_t i = 0u; i < sizeof(k_val_flags) / sizeof(k_val_flags[0]); i++) {
        if (strcmp(arg, k_val_flags[i]) == 0) return true;
    }
    return false;
}

static bool wb_has_watch(const wb_cli_t *cli, const char *path) {
    for (uint32_t i = 0u; i < cli->watch_count; i++) {
        if (strcmp(cli->watches[i].path, path) == 0) return true;
    }
    return false;
}

static void wb_print_help(void) {
    printf("Usage: igni workbench (<app_dir|entry.c> | --module <path.so> | --shader <path.frag>) [-I <dir>] [-l <lib>]\n"
           "       [--watch <file_or_dir> ... --build-cmd \"<cmd>\"] [--bare] [--comments-file PATH] [--ab-file PATH]\n"
           "       [--ctl-sock PATH | --live] [--detach [--log PATH] [--json]] [--headless] [--size WxH] [--font-size N] [--dark|--light]\n"
           "\nZero-Config Live Dev:\n"
           "  igni workbench <app_dir> --live              Auto-builds `-O0` .so via `igni build --mod` and hot-reloads on save\n"
           "  igni workbench <app_dir> --detach [--json]   Detaches live Workbench into background once ready (implies --live)\n"
           "\nShortcuts:\n"
           "  Ctrl+R         Rebuild & hot-reload .so or shader file in-place\n"
           "  Ctrl+Enter     Compile & run edited GLSL 450 inside --shader playground\n"
           "  Ctrl+Shift+I   Toggle Element Inspector\n"
           "  Ctrl+Shift+C   Toggle Inline Visual Review Comments mode\n"
           "  Ctrl+Shift+A   Toggle A/B Review sidebar\n"
           "  Alt+1..Alt+6   Flip active A/B item option 1..6\n"
           "  Alt+[ / Alt+]  Previous / Next A/B review item\n"
           "\nLive collaboration commands over --ctl-sock (via `igni ctl`):\n"
           "  workbench-status                  Report loaded .so/shader, watch count, idle timers, reload count & errors\n"
           "  reload                            Rebuild (if --build-cmd or <app_dir> set) and hot-reload .so or shader in-place\n"
           "  route [hash]                      Read or navigate route inside hot-reloaded module\n"
           "  comments [--open]                 List visual review comments & target element metadata as JSON\n"
           "  comment-add <x> <y> <text...>     Drop a numbered review pin at (x, y) on the hosted element\n"
           "  comment-resolve <id> [reply...]   Resolve review comment #id with optional agent reply\n"
           "  comment-reopen <id>               Reopen resolved review comment #id\n"
           "  comment-delete <id>               Delete review comment #id\n"
           "  comment-clear                     Clear all review comments\n"
           "  ab [--pending]                    List registered A/B review items, options, picks, diffs & pin counts\n"
           "  ab-select <id_or_idx> [opt_idx]   Open Review tab, jump to item/route/scroll target & switch option\n"
           "  ab-pick <id_or_idx> [opt_idx]     Record winning option pick & save .igni-ab.json\n"
           "  ab-clear                          Clear all saved A/B review picks\n"
           "  quit                              Cleanly stop Workbench and unlink its --ctl-sock\n"
           "  + all standard `igni ctl` discovery, input, visual & assertion commands\n");
}

static void wb_resolve_auto_app(wb_cli_t *cli, const char *auto_app_path) {
    if (!auto_app_path[0] || cli->shader_path[0]) return;
    if (!cli->so_path[0]) {
        if (!wb_ensure_stage_dir(cli)) return;
        snprintf(cli->so_path, sizeof(cli->so_path), "%.220s/auto_mod.so", cli->stage_dir);
        cli->auto_built_so = true;
    }
    if (!cli->build_cmd[0]) {
        snprintf(cli->auto_build_path, sizeof(cli->auto_build_path), "%s", auto_app_path);
    }
    struct stat st;
    if (stat(auto_app_path, &st) == 0 && S_ISREG(st.st_mode)) {
        char pdir[512];
        snprintf(pdir, sizeof(pdir), "%s", auto_app_path);
        char *sl = strrchr(pdir, '/');
        if (sl && sl != pdir) *sl = '\0';
        else if (sl == pdir) pdir[1] = '\0';
        else snprintf(pdir, sizeof(pdir), ".");
        if (!wb_has_watch(cli, pdir)) wb_add_watch_entry(cli, pdir, false, false);
    } else if (!wb_has_watch(cli, auto_app_path)) {
        wb_add_watch_entry(cli, auto_app_path, false, false);
    }
}

int igni_cmd_workbench(int argc, char **argv) {
    static wb_cli_t cli;
    memset(&cli, 0, sizeof(cli));
    cli.inotify_fd    = -1;
    cli.sig_pipe[0]   = -1;
    cli.sig_pipe[1]   = -1;
    cli.ready_pipe_fd = -1;
    snprintf(cli.comments_file, sizeof(cli.comments_file), ".igni-comments.json");
    snprintf(cli.ab_file, sizeof(cli.ab_file), ".igni-ab.json");
    {
        ssize_t n = readlink("/proc/self/exe", cli.self_exe, sizeof(cli.self_exe) - 1u);
        if (n > 0) cli.self_exe[n] = '\0';
        else if (argc > 0 && argv[0]) snprintf(cli.self_exe, sizeof(cli.self_exe), "%s", argv[0]);
    }

    char *extra_argv[128];
    int eff_argc = 0;
    bool live_shorthand = false;
    bool detach_mode    = false;
    bool json_out       = false;
    char log_path[512]  = "/tmp/igni-workbench.log";
    char auto_app_path[512] = "";
    if (argc > 0) extra_argv[eff_argc++] = argv[0];

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--module") == 0 && i + 1 < argc) {
            snprintf(cli.so_path, sizeof(cli.so_path), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--shader") == 0) {
            if (i + 1 >= argc || !argv[i + 1][0] || argv[i + 1][0] == '-') {
                fprintf(stderr, "igni workbench: --shader requires a <path.frag> argument\n");
                return 2;
            }
            snprintf(cli.shader_path, sizeof(cli.shader_path), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--watch") == 0 && i + 1 < argc) {
            const char *wp = argv[++i];
            size_t wl = strlen(wp);
            bool w_is_so = (wl > 3u && strcmp(wp + wl - 3u, ".so") == 0);
            wb_add_watch_entry(&cli, wp, w_is_so, false);
        } else if (strcmp(argv[i], "--build-cmd") == 0 && i + 1 < argc) {
            snprintf(cli.build_cmd, sizeof(cli.build_cmd), "%s", argv[++i]);
        } else if ((strcmp(argv[i], "-I") == 0 || strcmp(argv[i], "--include") == 0) && i + 1 < argc) {
            const char *inc = argv[++i];
            if (cli.extra_inc_count < 8u) {
                snprintf(cli.extra_incs[cli.extra_inc_count++], 256u, "%s", inc);
            }
        } else if (strncmp(argv[i], "-I", 2u) == 0 && argv[i][2]) {
            if (cli.extra_inc_count < 8u) {
                snprintf(cli.extra_incs[cli.extra_inc_count++], 256u, "%s", argv[i] + 2);
            }
        } else if (strcmp(argv[i], "-l") == 0 && i + 1 < argc) {
            const char *lib = argv[++i];
            if (cli.extra_lib_count < 8u) {
                snprintf(cli.extra_libs[cli.extra_lib_count++], 64u, "%s", lib);
            }
        } else if (strncmp(argv[i], "-l", 2u) == 0 && argv[i][2]) {
            if (cli.extra_lib_count < 8u) {
                snprintf(cli.extra_libs[cli.extra_lib_count++], 64u, "%s", argv[i] + 2);
            }
        } else if (strcmp(argv[i], "--ctl-sock") == 0 && i + 1 < argc) {
            snprintf(cli.ctl_sock, sizeof(cli.ctl_sock), "%s", argv[++i]);
            if (eff_argc + 2 < 124) {
                extra_argv[eff_argc++] = "--ctl-sock";
                extra_argv[eff_argc++] = cli.ctl_sock;
            }
        } else if (strcmp(argv[i], "--comments-file") == 0 && i + 1 < argc) {
            snprintf(cli.comments_file, sizeof(cli.comments_file), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--ab-file") == 0 && i + 1 < argc) {
            snprintf(cli.ab_file, sizeof(cli.ab_file), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--bare") == 0) {
            cli.bare_mode = true;
        } else if (strcmp(argv[i], "--live") == 0) {
            live_shorthand = true;
        } else if (strcmp(argv[i], "--detach") == 0) {
            detach_mode    = true;
            live_shorthand = true;
        } else if (strcmp(argv[i], "--json") == 0) {
            json_out = true;
        } else if (strcmp(argv[i], "--log") == 0) {
            if (i + 1 >= argc || !argv[i + 1][0]) {
                fprintf(stderr, "igni workbench: --log requires a <path> argument\n");
                return 2;
            }
            snprintf(log_path, sizeof(log_path), "%s", argv[++i]);
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            wb_print_help();
            return 0;
        } else if (argv[i][0] != '-' && !auto_app_path[0] && wb_is_app_target(argv[i], NULL)) {
            snprintf(auto_app_path, sizeof(auto_app_path), "%s", argv[i]);
        } else {
            if (eff_argc < 124) extra_argv[eff_argc++] = argv[i];
            if (wb_flag_takes_value(argv[i]) && i + 1 < argc) {
                if (eff_argc < 124) extra_argv[eff_argc++] = argv[++i];
                else i++;
            }
        }
    }

    if (!auto_app_path[0] && !cli.shader_path[0] && cli.watch_count > 0u) {
        bool w_is_dir = false;
        if (wb_is_app_target(cli.watches[0].path, &w_is_dir) && (!cli.so_path[0] || (w_is_dir && !cli.build_cmd[0]))) {
            snprintf(auto_app_path, sizeof(auto_app_path), "%s", cli.watches[0].path);
        }
    }
    if (auto_app_path[0] && !cli.shader_path[0]) {
        wb_resolve_auto_app(&cli, auto_app_path);
        if (!cli.so_path[0]) {
            wb_detach_print_result(false, detach_mode && json_out, -1, cli.ctl_sock, log_path,
                                   "failed to create staging directory");
            return 1;
        }
    }

    if (!cli.so_path[0] && !cli.shader_path[0]) {
        wb_detach_print_result(false, detach_mode && json_out, -1, cli.ctl_sock, log_path,
                               "<app_dir>, --module <path.so>, or --shader <path.frag> is required");
        return 2;
    }
    if (cli.so_path[0] && cli.shader_path[0]) {
        wb_cleanup_stage_files(&cli);
        wb_detach_print_result(false, detach_mode && json_out, -1, cli.ctl_sock, log_path,
                               "--module and --shader are mutually exclusive");
        return 2;
    }
    if (cli.shader_path[0] && access(cli.shader_path, R_OK) != 0) {
        char msg[600];
        snprintf(msg, sizeof(msg), "shader file not readable: %.500s", cli.shader_path);
        wb_detach_print_result(false, detach_mode && json_out, -1, cli.ctl_sock, log_path, msg);
        return 2;
    }
    if (live_shorthand && !cli.ctl_sock[0] && eff_argc + 2 < 128) {
        snprintf(cli.ctl_sock, sizeof(cli.ctl_sock), "/tmp/igni-workbench.sock");
        extra_argv[eff_argc++] = "--ctl-sock";
        extra_argv[eff_argc++] = cli.ctl_sock;
    }
    extra_argv[eff_argc] = NULL;

    if (detach_mode) {
        bool is_child = false;
        int parent_rc = 1;
        (void)wb_detach_launch(&cli, json_out, log_path, &is_child, &parent_rc);
        if (!is_child) return parent_rc;
    } else if (cli.auto_build_path[0] && !cli.initial_build_done) {
        /* Build BEFORE connecting to Wayland so compilation never stalls the
         * compositor ping/event loop during startup (live errors still surface in-UI). */
        struct stat st;
        if (cli.auto_built_so || stat(cli.so_path, &st) != 0) {
            (void)wb_run_build_cmd(&cli);
            cli.initial_build_done = true;
        }
    }

    if (pthread_mutex_init(&cli.build_mu, NULL) == 0) {
        cli.build_mu_inited = true;
    }

    if (cli.ctl_sock[0]) {
        if (cli.shader_path[0]) {
            fprintf(stderr, "[igni workbench] live ctl socket: %s (shader: %s)\n",
                    cli.ctl_sock, cli.shader_path);
        } else if (cli.auto_build_path[0]) {
            fprintf(stderr, "[igni workbench] live ctl socket: %s (app: %s -> %s)\n",
                    cli.ctl_sock, cli.auto_build_path, cli.so_path);
        } else {
            fprintf(stderr, "[igni workbench] live ctl socket: %s (module: %s)\n",
                    cli.ctl_sock, cli.so_path);
        }
    }

    ig_wl_app_desc_t desc = {
        .title            = cli.shader_path[0]
                              ? "Igni " IGNI_VERSION_TAG " \xE2\x80\x94 Live Shader Workbench"
                              : "Igni " IGNI_VERSION_TAG " \xE2\x80\x94 Hot-Reload Workbench",
        .app_id           = "igni-workbench",
        .default_w        = 960.0f,
        .default_h        = 680.0f,
        .on_mount         = wb_on_mount,
        .on_backend_ready = wb_on_backend_ready,
        .on_tick          = wb_tick,
        .on_route         = wb_on_route,
        .on_ctl_cmd       = wb_on_ctl_cmd,
        .ud               = &cli,
    };
    g_wb_quit       = 0;
    g_wb_sig_pipe_w = -1;
    if (pipe2(cli.sig_pipe, O_NONBLOCK | O_CLOEXEC) == 0) {
        g_wb_sig_pipe_w = cli.sig_pipe[1];
    } else {
        cli.sig_pipe[0] = -1;
        cli.sig_pipe[1] = -1;
    }
    snprintf(g_wb_sock_path, sizeof(g_wb_sock_path), "%s", cli.ctl_sock);
    snprintf(g_wb_log_path, sizeof(g_wb_log_path), "%s", log_path);
    if (cli.ctl_sock[0]) {
        snprintf(g_wb_status_path, sizeof(g_wb_status_path), "%s.status", cli.ctl_sock);
        wb_write_status_file("running", "active", 0, "");
    }
    struct sigaction old_int, old_term, fa;
    wb_install_sig_handlers(&old_int, &old_term);
    g_wb_in_fatal = 0;
    struct sigaction old_segv, old_abrt, old_bus, old_fpe;
    memset(&fa, 0, sizeof(fa));
    fa.sa_handler = wb_on_fatal_signal;
    sigemptyset(&fa.sa_mask);
    fa.sa_flags = SA_RESETHAND;
    (void)sigaction(SIGSEGV, &fa, &old_segv);
    (void)sigaction(SIGABRT, &fa, &old_abrt);
    (void)sigaction(SIGBUS,  &fa, &old_bus);
    (void)sigaction(SIGFPE,  &fa, &old_fpe);

    int rc = ig_wl_app_run(&desc, eff_argc, extra_argv);
    const char *wl_disc = ig_wl_last_disconnect_msg();
    if (wl_disc && wl_disc[0]) {
        wb_write_status_file("exited", "compositor_disconnect", rc, wl_disc);
    } else if (wb_replaced) {
        wb_write_status_file("exited", "replaced", rc, "intentional replacement");
    } else if (g_wb_quit || ig_wl_sig_stopped()) {
        wb_write_status_file("exited", "signal_stop", rc, "stopped by SIGINT/SIGTERM");
    } else if (rc != 0) {
        wb_write_status_file("exited", "error", rc, "workbench returned non-zero exit code");
    } else {
        wb_write_status_file("exited", "user_close", 0, "window closed normally");
    }
    if (cli.ready_pipe_fd >= 0) {
        wb_detach_signal_error(&cli, "workbench exited before ctl socket became ready");
    }

    wb_join_build_thread(&cli);
    if (cli.build_mu_inited) {
        pthread_mutex_destroy(&cli.build_mu);
        cli.build_mu_inited = false;
    }
    g_wb_sig_pipe_w = -1;
    (void)sigaction(SIGINT,  &old_int,  NULL);
    (void)sigaction(SIGTERM, &old_term, NULL);
    (void)sigaction(SIGSEGV, &old_segv, NULL);
    (void)sigaction(SIGABRT, &old_abrt, NULL);
    (void)sigaction(SIGBUS,  &old_bus,  NULL);
    (void)sigaction(SIGFPE,  &old_fpe,  NULL);
    if (cli.sig_pipe[0] >= 0) close(cli.sig_pipe[0]);
    if (cli.sig_pipe[1] >= 0) close(cli.sig_pipe[1]);
    if (cli.inotify_fd >= 0) close(cli.inotify_fd);
    if (cli.wb) ig_wb_destroy(cli.wb);
    wb_close_all_dls(&cli);
    wb_cleanup_stage_files(&cli);
    free(cli.mod_state);
    return rc;
}
