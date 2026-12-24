#define _GNU_SOURCE
#include "igni_cmds.h"
#include <igni/igni.h>
#include <igni/workbench/ig_workbench.h>
#include <igni/backends/wayland/ig_wayland.h>

#include <ctype.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/*
 * igni workbench — Native Linux OS Adapter for the Shared Pure-C11 Workbench UI
 *
 * Handles CLI argument parsing, zero-idle OS poll() inotify watching,
 * staged dlopen() .so hot-reloading, standalone --shader .frag watching,
 * atomic JSON file persistence, and Unix socket ctl dispatch.
 *
 * All UI, review pins, A/B diffing, Inspector integration, and Shaders Studio
 * rendering live in the shared pure-ISO-C11 module `src/workbench/ig_workbench_ui.c`.
 */

#define WB_MAX_WATCHES 32u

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
    char build_cmd[512];
    char auto_build_path[512];
    char self_exe[512];
    char so_path[512];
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
    bool                          auto_built_so;
    char                          ctl_sock[256];
    char                          comments_file[512];
    char                          ab_file[512];
    int                           inotify_fd;
    int                           sig_pipe[2];
    bool                          sig_reinstalled;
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
    wb_build_req_t                build_req;
    bool                          build_res_ready;
    bool                          build_res_ok;
    char                          build_res_err[512];

    void                         *dl_handle;
    const ig_workbench_module_t  *mod;
    void                         *mod_state;
    uint32_t                      mod_state_size;
    struct timespec               last_mtime;
    uint32_t                      reload_gen;
    double                        last_reload_ms;
    char                          last_err[256];
    char                          build_err[512];

    ig_wl_backend_t              *be;
    ig_ctx_t                     *ctx;
    ig_win_t                      win;
    ig_scope_t                    mod_scope;
    ig_wb_t                      *wb;
} wb_cli_t;

static volatile sig_atomic_t g_wb_quit       = 0;
static volatile int          g_wb_sig_pipe_w = -1;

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

static bool wb_ensure_stage_dir(wb_cli_t *cli) {
    if (!cli) return false;
    if (cli->stage_dir[0]) return true;

    const char *xdg = getenv("XDG_RUNTIME_DIR");
    if (xdg && xdg[0] == '/') {
        struct stat st;
        if (lstat(xdg, &st) == 0 && S_ISDIR(st.st_mode) &&
            st.st_uid == geteuid() && (st.st_mode & 0077) == 0) {
            char tmpl[256];
            size_t xlen = strlen(xdg);
            while (xlen > 1u && xdg[xlen - 1u] == '/') xlen--;
            int wn = snprintf(tmpl, sizeof(tmpl), "%.*s/igni-wb-XXXXXX", (int)xlen, xdg);
            if (wn > 0 && (size_t)wn < sizeof(tmpl) && mkdtemp(tmpl) != NULL) {
                (void)chmod(tmpl, 0700);
                snprintf(cli->stage_dir, sizeof(cli->stage_dir), "%s", tmpl);
                return true;
            }
        }
    }

    char tmpl[256];
    snprintf(tmpl, sizeof(tmpl), "/tmp/igni-wb-XXXXXX");
    if (!mkdtemp(tmpl)) return false;
    (void)chmod(tmpl, 0700);
    snprintf(cli->stage_dir, sizeof(cli->stage_dir), "%s", tmpl);
    return true;
}

static bool wb_stage_so_copy(wb_cli_t *cli, const char *src, char *out_path, size_t out_cap) {
    if (!cli || !src || !out_path || out_cap < 32u) return false;
    if (!wb_ensure_stage_dir(cli)) return false;

    int wn = snprintf(out_path, out_cap, "%s/gen_%u_XXXXXX.so",
                      cli->stage_dir, cli->reload_gen + 1u);
    if (wn <= 0 || (size_t)wn >= out_cap) return false;

    int out_fd = mkstemps(out_path, 3);
    if (out_fd < 0) return false;
    if (fchmod(out_fd, 0700) != 0) {
        close(out_fd);
        unlink(out_path);
        return false;
    }

    int in_fd = open(src, O_RDONLY);
    if (in_fd < 0) {
        close(out_fd);
        unlink(out_path);
        return false;
    }

    char buf[16384];
    ssize_t n;
    bool ok = true;
    while ((n = read(in_fd, buf, sizeof(buf))) > 0 || (n < 0 && errno == EINTR)) {
        if (n < 0) continue;
        ssize_t w = 0;
        while (w < n) {
            ssize_t r = write(out_fd, buf + w, (size_t)(n - w));
            if (r < 0 && errno == EINTR) continue;
            if (r <= 0) { ok = false; break; }
            w += r;
        }
        if (!ok) break;
    }
    if (n < 0) ok = false;
    close(in_fd);
    if (close(out_fd) != 0) ok = false;
    if (!ok) unlink(out_path);
    return ok;
}

static int split_cmd_words(char *s, char **argv, int max_n) {
    int n = 0;
    char *p = s;
    while (*p && n + 1 < max_n) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        if (*p == '"' || *p == '\'') {
            char q = *p++;
            argv[n++] = p;
            while (*p && *p != q) p++;
            if (*p) *p++ = '\0';
        } else {
            argv[n++] = p;
            while (*p && !isspace((unsigned char)*p)) p++;
            if (*p) *p++ = '\0';
        }
    }
    argv[n] = NULL;
    return n;
}

static void wb_update_status(wb_cli_t *cli) {
    if (!cli || !cli->wb) return;
    char buf[256];
    if (cli->build_in_flight) {
        snprintf(buf, sizeof(buf), "Rebuilding...  |  Gen #%u", cli->reload_gen);
        ig_wb_set_status(cli->wb, buf, NULL);
    } else if (cli->build_err[0]) {
        snprintf(buf, sizeof(buf), "%s | Gen #%u",
                 cli->shader_path[0] ? "SHADER ERR" : "BUILD ERR", cli->reload_gen);
        ig_wb_set_status(cli->wb, buf, cli->build_err);
    } else if (cli->last_err[0]) {
        snprintf(buf, sizeof(buf), "ERR: %.200s", cli->last_err);
        ig_wb_set_status(cli->wb, buf, cli->last_err);
    } else {
        const char *title = (cli->mod && cli->mod->title) ? cli->mod->title
                          : (cli->shader_path[0] ? wb_path_base(cli->shader_path) : "Workbench");
        snprintf(buf, sizeof(buf), "%.120s  |  Gen #%u (%.2f ms)",
                 title, cli->reload_gen, cli->last_reload_ms);
        ig_wb_set_status(cli->wb, buf, NULL);
    }
}

static bool wb_exec_build(const wb_build_req_t *req, char *err_out, size_t err_cap) {
    if (err_out && err_cap > 0u) err_out[0] = '\0';
    if (!req || (!req->build_cmd[0] && !req->auto_build_path[0])) return true;

    char cmd_copy[512];
    char *argv[32];
    if (req->build_cmd[0]) {
        snprintf(cmd_copy, sizeof(cmd_copy), "%s", req->build_cmd);
        if (split_cmd_words(cmd_copy, argv, 32) == 0) return true;
    } else {
        int k = 0;
        argv[k++] = (char *)(req->self_exe[0] ? req->self_exe : "igni");
        argv[k++] = (char *)"build";
        argv[k++] = (char *)req->auto_build_path;
        argv[k++] = (char *)"--mod";
        argv[k++] = (char *)"--out";
        argv[k++] = (char *)req->so_path;
        argv[k++] = (char *)"--force";
        argv[k]   = NULL;
    }

    int pfd[2];
    if (pipe2(pfd, O_CLOEXEC) != 0) {
        if (err_out && err_cap > 0u) snprintf(err_out, err_cap, "Compile failed: pipe2() error");
        return false;
    }
    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        if (err_out && err_cap > 0u) snprintf(err_out, err_cap, "Compile failed: fork() error");
        return false;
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

    char out[512];
    size_t len = 0u;
    out[0] = '\0';
    for (;;) {
        char tmp[256];
        ssize_t r = read(pfd[0], tmp, sizeof(tmp));
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        if (len + 1u < sizeof(out)) {
            size_t cp = (size_t)r;
            if (cp > sizeof(out) - 1u - len) cp = sizeof(out) - 1u - len;
            memcpy(out + len, tmp, cp);
            len += cp;
            out[len] = '\0';
        }
    }
    close(pfd[0]);

    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    int rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128;
    if (rc != 0) {
        for (size_t i = 0u; out[i]; i++) {
            if (out[i] == '\r') out[i] = ' ';
        }
        if (err_out && err_cap > 0u) {
            snprintf(err_out, err_cap, "Compile failed (rc=%d): %.440s",
                     rc, out[0] ? out : (req->build_cmd[0] ? req->build_cmd : req->auto_build_path));
        }
        return false;
    }
    return true;
}

static void wb_fill_build_req(const wb_cli_t *cli, wb_build_req_t *req) {
    memset(req, 0, sizeof(*req));
    if (!cli) return;
    snprintf(req->build_cmd, sizeof(req->build_cmd), "%s", cli->build_cmd);
    snprintf(req->auto_build_path, sizeof(req->auto_build_path), "%s", cli->auto_build_path);
    snprintf(req->self_exe, sizeof(req->self_exe), "%s", cli->self_exe);
    snprintf(req->so_path, sizeof(req->so_path), "%s", cli->so_path);
}

static bool wb_run_build_cmd(wb_cli_t *cli) {
    if (!cli || (!cli->build_cmd[0] && !cli->auto_build_path[0])) return true;
    wb_build_req_t req;
    wb_fill_build_req(cli, &req);
    char err[512];
    if (!wb_exec_build(&req, err, sizeof(err))) {
        snprintf(cli->build_err, sizeof(cli->build_err), "%s", err);
        wb_update_status(cli);
        return false;
    }
    cli->build_err[0] = '\0';
    return true;
}

static bool wb_load_module(wb_cli_t *cli, bool is_reload) {
    double t0 = wb_now_ms();
    struct stat st;
    if (stat(cli->so_path, &st) != 0 || st.st_size < 1024) {
        snprintf(cli->last_err, sizeof(cli->last_err), "Waiting for %.200s", cli->so_path);
        wb_update_status(cli);
        return false;
    }

    char copy_path[512];
    if (!wb_stage_so_copy(cli, cli->so_path, copy_path, sizeof(copy_path))) {
        snprintf(cli->last_err, sizeof(cli->last_err), "Failed to stage %.200s", cli->so_path);
        wb_update_status(cli);
        return false;
    }

    void *h = dlopen(copy_path, RTLD_NOW | RTLD_LOCAL);
    if (!h) {
        snprintf(cli->last_err, sizeof(cli->last_err), "dlopen: %.180s", dlerror());
        unlink(copy_path);
        wb_update_status(cli);
        return false;
    }

    ig_workbench_entry_fn entry = NULL;
    *(void **)(&entry) = dlsym(h, "ig_workbench_entry");
    if (!entry) {
        snprintf(cli->last_err, sizeof(cli->last_err), "Missing symbol ig_workbench_entry");
        dlclose(h);
        unlink(copy_path);
        wb_update_status(cli);
        return false;
    }

    const ig_workbench_module_t *m = entry();
    if (!m || m->abi_version != IGNI_WORKBENCH_ABI_VERSION) {
        snprintf(cli->last_err, sizeof(cli->last_err), "ABI mismatch (got %u, want %u)",
                 m ? m->abi_version : 0u, IGNI_WORKBENCH_ABI_VERSION);
        dlclose(h);
        unlink(copy_path);
        wb_update_status(cli);
        return false;
    }

    bool was_sh_iso = false;
    char prev_sh_iso_name[64];
    ig_wb_begin_guest_reload(cli->wb, &was_sh_iso, prev_sh_iso_name, sizeof(prev_sh_iso_name));

    ig_node_t stage_content = ig_wb_stage_root(cli->wb);
    if (!ig_scope_is_null(cli->mod_scope)) {
        ig_scope_dispose(cli->ctx, cli->mod_scope);
        cli->mod_scope = IG_SCOPE_NULL;
    }
    ig_node_clear_children(cli->ctx, stage_content);

    if (cli->dl_handle) {
        dlclose(cli->dl_handle);
        if (cli->loaded_copy[0]) unlink(cli->loaded_copy);
    }

    cli->dl_handle = h;
    snprintf(cli->loaded_copy, sizeof(cli->loaded_copy), "%s", copy_path);
    cli->mod            = m;
    cli->last_mtime     = st.st_mtim;
    cli->reload_gen++;
    cli->last_reload_ms = wb_now_ms() - t0;
    cli->last_err[0]    = '\0';
    cli->build_err[0]   = '\0';

    bool fresh_state = false;
    if (m->state_size > 0u && m->state_size != cli->mod_state_size) {
        free(cli->mod_state);
        cli->mod_state      = calloc(1u, m->state_size);
        cli->mod_state_size = m->state_size;
        fresh_state         = true;
    }

    cli->mod_scope = ig_scope_create(cli->ctx, ig_scope_current(cli->ctx));
    ig_scope_push(cli->ctx, cli->mod_scope);
    ig_ab_begin_reload(cli->ctx);
    if (fresh_state && m->on_init) m->on_init(cli->ctx, cli->mod_state);
    if (is_reload && m->on_reload) m->on_reload(cli->ctx, cli->mod_state, cli->reload_gen);
    if (m->on_mount) {
        ig_builder_push(cli->ctx, stage_content);
        m->on_mount(cli->ctx, stage_content, cli->mod_state);
        ig_builder_pop(cli->ctx);
    }
    ig_scope_pop(cli->ctx);
    ig_ab_end_reload(cli->ctx);

    ig_wb_notify_guest_reloaded(cli->wb, cli->reload_gen, cli->last_reload_ms, m->title, is_reload);
    ig_wb_finish_shader_restore(cli->wb, was_sh_iso, prev_sh_iso_name);
    wb_update_status(cli);
    return true;
}

static void wb_on_shader_status(ig_ctx_t *ctx, bool ok, const char *err_code,
                                const char *err_msg, void *ud) {
    (void)ctx;
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli) return;
    if (ok) {
        cli->build_err[0] = '\0';
        cli->last_err[0]  = '\0';
    } else {
        if (err_code && err_code[0] && err_msg && err_msg[0]) {
            snprintf(cli->build_err, sizeof(cli->build_err), "%s %s", err_code, err_msg);
        } else if (err_msg && err_msg[0]) {
            snprintf(cli->build_err, sizeof(cli->build_err), "%s", err_msg);
        } else if (err_code && err_code[0]) {
            snprintf(cli->build_err, sizeof(cli->build_err), "%s", err_code);
        } else {
            snprintf(cli->build_err, sizeof(cli->build_err), "Shader compilation failed");
        }
        for (size_t i = 0u; cli->build_err[i]; i++) {
            if (cli->build_err[i] == '\r' || cli->build_err[i] == '\n') cli->build_err[i] = ' ';
        }
    }
    wb_update_status(cli);
}

static void wb_shader_doc_cleanup(void *ud) {
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli || !cli->ctx || ig_doc_is_null(cli->shader_doc)) return;
    ig_doc_destroy(cli->ctx, cli->shader_doc);
    cli->shader_doc = IG_DOC_NULL;
}

static bool wb_load_shader(wb_cli_t *cli, bool is_reload) {
    if (!cli || !cli->ctx || !cli->shader_path[0]) return false;
    double t0 = wb_now_ms();

    struct stat st;
    if (stat(cli->shader_path, &st) != 0) {
        snprintf(cli->last_err, sizeof(cli->last_err), "Waiting for %.200s", cli->shader_path);
        wb_update_status(cli);
        return false;
    }

    size_t src_len = 0u;
    char *src = wb_read_file_all(cli->shader_path, 4u * 1024u * 1024u, &src_len);
    if (!src) {
        snprintf(cli->last_err, sizeof(cli->last_err), "Failed to read %.200s", cli->shader_path);
        wb_update_status(cli);
        return false;
    }

    ig_node_t stage_content = ig_wb_stage_root(cli->wb);
    if (!ig_scope_is_null(cli->mod_scope)) {
        ig_scope_dispose(cli->ctx, cli->mod_scope);
        cli->mod_scope = IG_SCOPE_NULL;
    }
    ig_node_clear_children(cli->ctx, stage_content);

    if (ig_sig_is_null(cli->shader_animate_sig)) {
        cli->shader_animate_sig = ig_sig_bool(cli->ctx, true);
    }

    cli->last_mtime = st.st_mtim;
    cli->reload_gen++;
    cli->last_err[0]  = '\0';
    cli->build_err[0] = '\0';

    const char *fname = wb_path_base(cli->shader_path);
    char pg_title[160];
    snprintf(pg_title, sizeof(pg_title), "Shader \xE2\x80\x94 %.120s", fname);
    char sh_name[128];
    snprintf(sh_name, sizeof(sh_name), "wb.shader.%u", cli->reload_gen);

    cli->mod_scope = ig_scope_create(cli->ctx, ig_scope_current(cli->ctx));
    ig_scope_push(cli->ctx, cli->mod_scope);
    ig_doc_t empty_doc = IG_DOC_NULL;
    if (src_len == 0u) {
        empty_doc = ig_doc_create(cli->ctx, "");
        cli->shader_doc = empty_doc;
        ig_on_cleanup(cli->ctx, wb_shader_doc_cleanup, cli);
    }
    IG_MOUNT(cli->ctx, stage_content) {
        IG_BOX(&(ig_box_t){
            .layout = {
                .dir = IG_DIR_COL,
                .pad = ig_pad_rem(0.75f),
                .w   = ig_pct(100.0f),
                .h   = ig_pct(100.0f),
            },
            .style = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            (void)IG_SHADER_PLAYGROUND(&(ig_shader_playground_t){
                .title        = pg_title,
                .shader_name  = sh_name,
                .doc          = empty_doc,
                .initial_src  = src,
                .animate_sig  = cli->shader_animate_sig,
                .on_status    = wb_on_shader_status,
                .on_status_ud = cli,
                .auto_compile = true,
                .w            = ig_pct(100.0f),
                .h            = ig_pct(100.0f),
                .radius_rem   = 0.65f,
                .a11y_label   = "Workbench live shader playground",
            });
        }
    }
    ig_scope_pop(cli->ctx);
    free(src);

    cli->last_reload_ms = wb_now_ms() - t0;
    ig_wb_notify_guest_reloaded(cli->wb, cli->reload_gen, cli->last_reload_ms, fname, is_reload);
    wb_update_status(cli);
    return true;
}

static bool wb_reload_active(wb_cli_t *cli, bool is_reload) {
    if (!cli) return false;
    if (cli->shader_path[0]) return wb_load_shader(cli, is_reload);
    return wb_load_module(cli, is_reload);
}

/* ==================== Non-Blocking Background Build Worker (Wayland-Safe) ==================== */

static bool wb_name_is_c_or_h(const char *name);
static bool wb_start_async_build(wb_cli_t *cli);

static void wb_drain_inotify_after_build(wb_cli_t *cli) {
    if (!cli || cli->inotify_fd < 0) return;
    _Alignas(struct inotify_event) char evbuf[4096];
    for (;;) {
        ssize_t len = read(cli->inotify_fd, evbuf, sizeof(evbuf));
        if (len <= 0) break;
        ssize_t off = 0;
        while (off + (ssize_t)sizeof(struct inotify_event) <= len) {
            const struct inotify_event *ev = (const struct inotify_event *)(const void *)(evbuf + off);
            size_t avail = (size_t)(len - off) - sizeof(struct inotify_event);
            if (ev->len > avail) break;
            if (ev->len > 0u) {
                for (uint32_t i = 0u; i < cli->watch_count; i++) {
                    const wb_watch_entry_t *e = &cli->watches[i];
                    if (e->wd < 0 || e->wd != ev->wd) continue;
                    if (e->is_so || e->is_shader) continue;
                    if (e->is_dir) {
                        if (wb_name_is_c_or_h(ev->name)) cli->build_pending_retrigger = true;
                    } else if (strcmp(ev->name, e->base) == 0) {
                        cli->build_pending_retrigger = true;
                    }
                }
            }
            off += (ssize_t)(sizeof(struct inotify_event) + ev->len);
        }
    }
}

static void wb_on_async_build_done(ig_ctx_t *ctx, void *payload, void *ud) {
    (void)ctx;
    (void)payload;
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli || !cli->build_mu_inited) return;

    bool shutting_down = false;
    bool ready = false;
    bool ok = false;
    char err_buf[512];
    err_buf[0] = '\0';

    pthread_mutex_lock(&cli->build_mu);
    shutting_down = cli->build_shutting_down;
    ready         = cli->build_res_ready;
    if (ready) {
        ok = cli->build_res_ok;
        snprintf(err_buf, sizeof(err_buf), "%s", cli->build_res_err);
        cli->build_res_ready = false;
    }
    pthread_mutex_unlock(&cli->build_mu);

    if (shutting_down || !ready) return;

    if (cli->build_thread_active) {
        (void)pthread_join(cli->build_thread, NULL);
        cli->build_thread_active = false;
    }

    if (ok) {
        cli->build_err[0] = '\0';
        wb_drain_inotify_after_build(cli);
        cli->build_in_flight = false;
        (void)wb_reload_active(cli, cli->mod != NULL || cli->reload_gen > 0u);
    } else {
        snprintf(cli->build_err, sizeof(cli->build_err), "%s", err_buf);
        cli->build_in_flight = false;
        wb_update_status(cli);
    }

    if (cli->build_pending_retrigger && !cli->build_shutting_down) {
        cli->build_pending_retrigger = false;
        (void)wb_start_async_build(cli);
    }
}

static void *wb_build_worker(void *arg) {
    wb_cli_t *cli = (wb_cli_t *)arg;
    char err_buf[512];
    bool ok = wb_exec_build(&cli->build_req, err_buf, sizeof(err_buf));

    pthread_mutex_lock(&cli->build_mu);
    cli->build_res_ok = ok;
    snprintf(cli->build_res_err, sizeof(cli->build_res_err), "%s", err_buf);
    cli->build_res_ready = true;
    bool shutting_down = cli->build_shutting_down;
    ig_ctx_t *ctx = cli->ctx;
    pthread_mutex_unlock(&cli->build_mu);

    if (!shutting_down && ctx) {
        (void)ig_async_post(ctx, wb_on_async_build_done, NULL, cli);
    }
    return NULL;
}

static bool wb_start_async_build(wb_cli_t *cli) {
    if (!cli) return false;
    if (!cli->build_cmd[0] && !cli->auto_build_path[0]) {
        return wb_reload_active(cli, cli->mod != NULL || cli->reload_gen > 0u);
    }
    if (cli->build_in_flight) {
        cli->build_pending_retrigger = true;
        return true;
    }
    if (cli->build_thread_active) {
        (void)pthread_join(cli->build_thread, NULL);
        cli->build_thread_active = false;
    }
    if (!cli->build_mu_inited || !cli->ctx) {
        if (!wb_run_build_cmd(cli)) return false;
        return wb_reload_active(cli, cli->mod != NULL || cli->reload_gen > 0u);
    }

    wb_fill_build_req(cli, &cli->build_req);
    pthread_mutex_lock(&cli->build_mu);
    cli->build_res_ready  = false;
    cli->build_res_ok     = false;
    cli->build_res_err[0] = '\0';
    pthread_mutex_unlock(&cli->build_mu);

    cli->build_in_flight         = true;
    cli->build_pending_retrigger = false;
    wb_update_status(cli);

    if (pthread_create(&cli->build_thread, NULL, wb_build_worker, cli) != 0) {
        cli->build_in_flight = false;
        snprintf(cli->build_err, sizeof(cli->build_err), "Failed to spawn background build thread");
        wb_update_status(cli);
        return false;
    }
    cli->build_thread_active = true;
    return true;
}

static void wb_join_build_thread(wb_cli_t *cli) {
    if (!cli) return;
    if (cli->build_mu_inited) {
        pthread_mutex_lock(&cli->build_mu);
        cli->build_shutting_down = true;
        pthread_mutex_unlock(&cli->build_mu);
    }
    if (cli->build_thread_active) {
        (void)pthread_join(cli->build_thread, NULL);
        cli->build_thread_active = false;
    }
    cli->build_in_flight         = false;
    cli->build_pending_retrigger = false;
}

static void wb_on_cleanup(void *ud) {
    wb_join_build_thread((wb_cli_t *)ud);
}

static void wb_pump_wl_while_building(wb_cli_t *cli) {
    if (!cli || !cli->be || !cli->ctx) return;
    ig_wl_backend_t *be = cli->be;
    int wl_fd = (!be->headless && be->dpy) ? wl_display_get_fd(be->dpy) : -1;

    while (cli->build_in_flight && !g_wb_quit && be->running) {
        (void)ig_async_drain(cli->ctx);
        if (!cli->build_in_flight) break;

        if (wl_fd >= 0 && be->dpy) {
            if (wl_display_get_error(be->dpy) != 0) break;
            while (wl_display_prepare_read(be->dpy) != 0) {
                if (wl_display_dispatch_pending(be->dpy) < 0) {
                    be->running = false;
                    return;
                }
            }
            bool need_out = false;
            if (wl_display_flush(be->dpy) < 0) {
                if (errno == EAGAIN) need_out = true;
                else { wl_display_cancel_read(be->dpy); break; }
            }
            struct pollfd pfds[2] = {
                { .fd = wl_fd,       .events = (short)(POLLIN | (need_out ? POLLOUT : 0)), .revents = 0 },
                { .fd = be->wake_fd, .events = POLLIN,                                    .revents = 0 },
            };
            int pr = poll(pfds, 2, 16);
            if (pr > 0 && (pfds[0].revents & POLLIN)) {
                if (wl_display_read_events(be->dpy) < 0 ||
                    wl_display_dispatch_pending(be->dpy) < 0) {
                    be->running = false;
                    break;
                }
            } else {
                wl_display_cancel_read(be->dpy);
            }
            if (pr > 0 && (pfds[0].revents & (POLLHUP | POLLERR | POLLNVAL))) {
                break;
            }
            if (pr > 0 && (pfds[0].revents & POLLOUT)) {
                if (wl_display_flush(be->dpy) < 0 && errno != EAGAIN) break;
            }
            if (pr > 0 && be->wake_fd >= 0 && (pfds[1].revents & POLLIN)) {
                uint64_t exp = 0u;
                ssize_t nr = read(be->wake_fd, &exp, sizeof(exp));
                (void)nr;
            }
        } else {
            struct pollfd pfd = { .fd = be->wake_fd, .events = POLLIN, .revents = 0 };
            int pr = poll(&pfd, 1, 16);
            if (pr > 0 && be->wake_fd >= 0 && (pfd.revents & POLLIN)) {
                uint64_t exp = 0u;
                ssize_t nr = read(be->wake_fd, &exp, sizeof(exp));
                (void)nr;
            }
        }
    }
    (void)ig_async_drain(cli->ctx);
}

/* ==================== Host Adapter Callbacks for Shared Workbench UI ==================== */

static const char *wb_ops_get_route(void *ud) {
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (cli && cli->be && cli->be->current_route[0]) return cli->be->current_route;
    return NULL;
}

static void wb_ops_navigate_route(const char *route, void *ud) {
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (cli && cli->mod && cli->mod->on_route) {
        cli->mod->on_route(cli->ctx, route, cli->mod_state);
    }
}

static bool wb_ops_reload_request(void *ud) {
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli) return false;
    if (cli->build_cmd[0] || cli->auto_build_path[0]) {
        return wb_start_async_build(cli);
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

static bool wb_shader_find_src_path(const wb_cli_t *cli, const ig_shader_info_t *info,
                                    char *out, size_t cap) {
    out[0] = '\0';
    if (!info) return false;
    if (info->source_path && info->source_path[0] && access(info->source_path, R_OK) == 0) {
        snprintf(out, cap, "%s", info->source_path);
        return true;
    }
    if (!info->name || !info->name[0]) return false;

    const char *stem = strrchr(info->name, '.');
    stem = stem ? (stem + 1) : info->name;
    const char *sl = strrchr(stem, '/');
    if (sl) stem = sl + 1;

    char cand[640];
    static const char *const k_dirs[4] = {
        "shaders", "examples/flagship_site/shaders", "src/shaders", "."
    };
    for (int i = 0; i < 4; i++) {
        snprintf(cand, sizeof(cand), "%s/%.120s.frag", k_dirs[i], stem);
        if (access(cand, R_OK) == 0) {
            snprintf(out, cap, "%.250s", cand);
            return true;
        }
    }
    if (cli && cli->so_path[0]) {
        char dir[512];
        snprintf(dir, sizeof(dir), "%s", cli->so_path);
        char *s = strrchr(dir, '/');
        if (s) {
            *s = '\0';
            snprintf(cand, sizeof(cand), "%.180s/shaders/%.60s.frag", dir, stem);
            if (access(cand, R_OK) == 0) { snprintf(out, cap, "%.250s", cand); return true; }
            snprintf(cand, sizeof(cand), "%.175s/../shaders/%.60s.frag", dir, stem);
            if (access(cand, R_OK) == 0) { snprintf(out, cap, "%.250s", cand); return true; }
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

/* ==================== Zero-Idle OS poll() inotify File & Dir Watcher ==================== */

static bool wb_name_is_c_or_h(const char *name) {
    if (!name || !name[0] || name[0] == '.') return false;
    size_t n = strlen(name);
    if (n >= 3u && name[n - 2u] == '.' && (name[n - 1u] == 'c' || name[n - 1u] == 'h')) return true;
    if (n >= 6u && strcmp(name + n - 5u, ".frag") == 0) return true;
    return false;
}

static void wb_add_watch_entry(wb_cli_t *cli, const char *path, bool is_so, bool is_shader) {
    if (!cli || !path || !path[0] || cli->watch_count >= WB_MAX_WATCHES) return;
    wb_watch_entry_t *e = &cli->watches[cli->watch_count++];
    memset(e, 0, sizeof(*e));
    e->wd        = -1;
    e->is_so     = is_so;
    e->is_shader = is_shader;
    snprintf(e->path, sizeof(e->path), "%s", path);
}

static void wb_init_inotify(wb_cli_t *cli) {
    cli->inotify_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (cli->inotify_fd < 0) return;

    if (cli->so_path[0])     wb_add_watch_entry(cli, cli->so_path, true, false);
    if (cli->shader_path[0]) wb_add_watch_entry(cli, cli->shader_path, false, true);

    for (uint32_t i = 0u; i < cli->watch_count; i++) {
        wb_watch_entry_t *e = &cli->watches[i];
        struct stat st;
        if (!e->is_so && !e->is_shader && stat(e->path, &st) == 0 && S_ISDIR(st.st_mode)) {
            e->is_dir = true;
            snprintf(e->dir, sizeof(e->dir), "%s", e->path);
            size_t dl = strlen(e->dir);
            while (dl > 1u && e->dir[dl - 1u] == '/') e->dir[--dl] = '\0';
            e->base[0] = '\0';
        } else {
            e->is_dir = false;
            snprintf(e->dir, sizeof(e->dir), "%s", e->path);
            char *slash = strrchr(e->dir, '/');
            if (slash) {
                snprintf(e->base, sizeof(e->base), "%.255s", slash + 1);
                if (slash == e->dir) e->dir[1] = '\0';
                else *slash = '\0';
            } else {
                snprintf(e->base, sizeof(e->base), "%.255s", e->path);
                snprintf(e->dir, sizeof(e->dir), ".");
            }
        }
        e->wd = inotify_add_watch(cli->inotify_fd, e->dir, IN_CLOSE_WRITE | IN_MOVED_TO);
    }
}

static void wb_debounce_fire(ig_ctx_t *ctx, void *ud) {
    (void)ctx;
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli) return;
    cli->debounce_timer = IG_TIMER_NULL;
    bool do_build  = cli->pending_src_rebuild;
    bool do_reload = cli->pending_so_reload;
    bool do_shader = cli->pending_shader_reload;
    cli->pending_src_rebuild   = false;
    cli->pending_so_reload     = false;
    cli->pending_shader_reload = false;

    if (do_shader && cli->shader_path[0]) {
        (void)wb_load_shader(cli, cli->reload_gen > 0u);
        return;
    }
    if (do_build) {
        (void)wb_start_async_build(cli);
        return;
    }
    if (do_reload && cli->so_path[0]) {
        if (cli->build_in_flight) return;
        struct stat st;
        if (stat(cli->so_path, &st) == 0 && st.st_size >= 1024) {
            if (!cli->mod ||
                st.st_mtim.tv_sec  != cli->last_mtime.tv_sec ||
                st.st_mtim.tv_nsec != cli->last_mtime.tv_nsec) {
                (void)wb_load_module(cli, cli->mod != NULL);
            }
        }
    }
}

static void wb_on_inotify_fd(int fd, short revents, void *ud) {
    (void)revents;
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli || fd < 0) return;

    _Alignas(struct inotify_event) char evbuf[4096];
    bool matched = false;
    for (;;) {
        ssize_t len = read(fd, evbuf, sizeof(evbuf));
        if (len <= 0) break;
        ssize_t off = 0;
        while (off + (ssize_t)sizeof(struct inotify_event) <= len) {
            const struct inotify_event *ev = (const struct inotify_event *)(const void *)(evbuf + off);
            size_t avail = (size_t)(len - off) - sizeof(struct inotify_event);
            if (ev->len > avail) break;
            if (ev->len > 0u) {
                for (uint32_t i = 0u; i < cli->watch_count; i++) {
                    const wb_watch_entry_t *e = &cli->watches[i];
                    if (e->wd < 0 || e->wd != ev->wd) continue;
                    if (e->is_shader) {
                        if (strcmp(ev->name, e->base) == 0) {
                            cli->pending_shader_reload = true;
                            matched = true;
                        }
                    } else if (e->is_so) {
                        if (!cli->build_in_flight && strcmp(ev->name, e->base) == 0) {
                            cli->pending_so_reload = true;
                            matched = true;
                        }
                    } else if (e->is_dir) {
                        if (wb_name_is_c_or_h(ev->name)) {
                            cli->pending_src_rebuild = true;
                            matched = true;
                        }
                    } else if (strcmp(ev->name, e->base) == 0) {
                        cli->pending_src_rebuild = true;
                        matched = true;
                    }
                }
            }
            off += (ssize_t)(sizeof(struct inotify_event) + ev->len);
        }
    }

    if (matched && cli->ctx) {
        if (!ig_timer_is_alive(cli->ctx, cli->debounce_timer)) {
            cli->debounce_timer = IG_TIMER_NULL;
        } else {
            ig_timer_cancel(cli->ctx, cli->debounce_timer);
        }
        uint32_t delay_ms = cli->pending_shader_reload ? 10u : 40u;
        cli->debounce_timer = ig_timer_after(cli->ctx, delay_ms, wb_debounce_fire, cli);
    }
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

    cli->wb = ig_wb_create(&cfg);
    if (cli->wb) {
        (void)ig_wb_mount_into(cli->wb, ctx, win, ig_win_root(ctx, win));
    }
    ig_on_cleanup(ctx, wb_on_cleanup, cli);

    wb_init_inotify(cli);
    if (cli->auto_build_path[0]) {
        struct stat st;
        if (cli->auto_built_so || stat(cli->so_path, &st) != 0) {
            (void)wb_run_build_cmd(cli);
        }
    }
    (void)wb_reload_active(cli, false);
    ig_wb_sync_from_host(cli->wb);
}

static void wb_on_backend_ready(ig_wl_backend_t *be, ig_ctx_t *ctx, ig_win_t win, void *ud) {
    (void)ctx; (void)win;
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli) return;
    cli->be = be;
    if (be && cli->inotify_fd >= 0) {
        (void)ig_wl_backend_add_fd(be, cli->inotify_fd, POLLIN, wb_on_inotify_fd, cli);
    }
    if (be && cli->sig_pipe[0] >= 0) {
        (void)ig_wl_backend_add_fd(be, cli->sig_pipe[0], POLLIN, wb_on_sig_pipe, cli);
    }
    if (be && g_wb_quit) {
        be->running = false;
    }
    ig_wb_sync_from_host(cli->wb);
}

static void wb_on_route(ig_ctx_t *ctx, const char *hash, void *ud) {
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli) return;
    if (cli->mod && cli->mod->on_route) {
        cli->mod->on_route(ctx, hash, cli->mod_state);
    }
    ig_wb_notify_route(cli->wb, hash);
}

static bool wb_tick(ig_ctx_t *ctx, float dt_sec, void *ud) {
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli) return false;
    if (!cli->sig_reinstalled) {
        cli->sig_reinstalled = true;
        wb_install_sig_handlers(NULL, NULL);
    }
    if (g_wb_quit) {
        if (cli->be) cli->be->running = false;
        return false;
    }
    bool wants = false;
    if (cli->mod && cli->mod->on_tick) {
        wants = cli->mod->on_tick(ctx, dt_sec, cli->mod_state);
    }
    if (ig_wb_tick(cli->wb, dt_sec)) wants = true;
    return wants;
}

static bool wb_on_ctl_cmd(ig_ctx_t *ctx, const char *line, ig_str_buf_t *resp, void *ud) {
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli || !line) return false;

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
        ig_str_buf_append_cstr(resp, "}\n");
        return true;
    }

    if (strcmp(line, "reload") == 0) {
        bool ok = true;
        bool has_build = (cli->build_cmd[0] != '\0' || cli->auto_build_path[0] != '\0');
        bool is_live_wl = (cli->be && !cli->be->headless && cli->be->dpy != NULL);
        if (has_build && is_live_wl) {
            uint32_t gen_before = cli->reload_gen;
            if (!cli->build_in_flight) {
                ok = wb_start_async_build(cli);
            }
            if (ok) {
                wb_pump_wl_while_building(cli);
                ok = (cli->build_err[0] == '\0' && cli->last_err[0] == '\0' &&
                      cli->reload_gen > gen_before);
            }
        } else {
            if (cli->build_in_flight) {
                wb_pump_wl_while_building(cli);
            }
            if (has_build) ok = wb_run_build_cmd(cli);
            if (ok) ok = wb_reload_active(cli, true);
        }
        if (ctx && !ig_win_is_null(cli->win)) {
            ig_frame_begin(ctx);
            ig_layout_solve(ctx, cli->win);
            ig_frame_end(ctx);
            if (ig_ab_count(ctx) > 0u) {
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

int igni_cmd_workbench(int argc, char **argv) {
    wb_cli_t cli;
    memset(&cli, 0, sizeof(cli));
    cli.inotify_fd  = -1;
    cli.sig_pipe[0] = -1;
    cli.sig_pipe[1] = -1;
    if (pthread_mutex_init(&cli.build_mu, NULL) == 0) {
        cli.build_mu_inited = true;
    }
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
            wb_add_watch_entry(&cli, argv[++i], false, false);
        } else if (strcmp(argv[i], "--build-cmd") == 0 && i + 1 < argc) {
            snprintf(cli.build_cmd, sizeof(cli.build_cmd), "%s", argv[++i]);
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
        } else if (strcmp(argv[i], "--live") == 0) {
            live_shorthand = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: igni workbench (<app_dir> | --module <path.so> | --shader <path.frag>) [--watch <file_or_dir> ... --build-cmd \"<cmd>\"]\n"
                   "       [--comments-file PATH] [--ab-file PATH] [--ctl-sock PATH | --live] [--headless]\n"
                   "       [--size WxH] [--font-size N] [--dark|--light]\n"
                   "\nZero-Config Live Dev:\n"
                   "  igni workbench <app_dir> --live   Auto-builds `-O0` .so via `igni build --mod` and hot-reloads on save\n"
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
                   "  + all standard `igni ctl` discovery, input, visual & assertion commands\n");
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

    /* Auto-detect <app_dir> from --watch <dir> when --build-cmd is omitted */
    if (!auto_app_path[0] && !cli.shader_path[0] && cli.watch_count > 0u) {
        bool w_is_dir = false;
        if (wb_is_app_target(cli.watches[0].path, &w_is_dir) && (!cli.so_path[0] || (w_is_dir && !cli.build_cmd[0]))) {
            snprintf(auto_app_path, sizeof(auto_app_path), "%s", cli.watches[0].path);
        }
    }
    if (auto_app_path[0] && !cli.shader_path[0]) {
        if (!cli.so_path[0]) {
            if (!wb_ensure_stage_dir(&cli)) {
                fprintf(stderr, "igni workbench: failed to create staging directory\n");
                return 1;
            }
            snprintf(cli.so_path, sizeof(cli.so_path), "%.220s/auto_mod.so", cli.stage_dir);
            cli.auto_built_so = true;
        }
        if (!cli.build_cmd[0]) {
            snprintf(cli.auto_build_path, sizeof(cli.auto_build_path), "%s", auto_app_path);
        }
        if (!wb_has_watch(&cli, auto_app_path)) {
            wb_add_watch_entry(&cli, auto_app_path, false, false);
        }
        bool is_dir = false;
        if (wb_is_app_target(auto_app_path, &is_dir) && is_dir) {
            static const char *const k_sub[2] = { "src", "shaders" };
            for (int s = 0; s < 2; s++) {
                char sub[512];
                snprintf(sub, sizeof(sub), "%.490s/%s", auto_app_path, k_sub[s]);
                struct stat st;
                if (stat(sub, &st) == 0 && S_ISDIR(st.st_mode) && !wb_has_watch(&cli, sub)) {
                    wb_add_watch_entry(&cli, sub, false, false);
                }
            }
        }
    }

    if (!cli.so_path[0] && !cli.shader_path[0]) {
        fprintf(stderr, "igni workbench: <app_dir>, --module <path.so>, or --shader <path.frag> is required\n");
        return 2;
    }
    if (cli.so_path[0] && cli.shader_path[0]) {
        fprintf(stderr, "igni workbench: --module and --shader are mutually exclusive\n");
        return 2;
    }
    if (cli.shader_path[0] && access(cli.shader_path, R_OK) != 0) {
        fprintf(stderr, "igni workbench: shader file not readable: %s\n", cli.shader_path);
        return 2;
    }
    if (live_shorthand && !cli.ctl_sock[0] && eff_argc + 2 < 128) {
        snprintf(cli.ctl_sock, sizeof(cli.ctl_sock), "/tmp/igni-workbench.sock");
        extra_argv[eff_argc++] = "--ctl-sock";
        extra_argv[eff_argc++] = cli.ctl_sock;
    }
    extra_argv[eff_argc] = NULL;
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
    struct sigaction old_int, old_term;
    wb_install_sig_handlers(&old_int, &old_term);

    int rc = ig_wl_app_run(&desc, eff_argc, extra_argv);

    wb_join_build_thread(&cli);
    if (cli.build_mu_inited) {
        pthread_mutex_destroy(&cli.build_mu);
        cli.build_mu_inited = false;
    }
    g_wb_sig_pipe_w = -1;
    (void)sigaction(SIGINT, &old_int, NULL);
    (void)sigaction(SIGTERM, &old_term, NULL);
    if (cli.sig_pipe[0] >= 0) close(cli.sig_pipe[0]);
    if (cli.sig_pipe[1] >= 0) close(cli.sig_pipe[1]);
    if (cli.inotify_fd >= 0) close(cli.inotify_fd);
    if (cli.dl_handle) dlclose(cli.dl_handle);
    if (cli.loaded_copy[0]) unlink(cli.loaded_copy);
    if (cli.auto_built_so && cli.so_path[0]) unlink(cli.so_path);
    if (cli.stage_dir[0]) (void)rmdir(cli.stage_dir);
    ig_wb_destroy(cli.wb);
    free(cli.mod_state);
    return rc;
}
