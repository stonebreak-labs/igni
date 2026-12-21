#define _GNU_SOURCE
#include "igni_cmds.h"
#include <igniteui/igniteui.h>
#include <igniteui/core/iui_workbench.h>
#include <igniteui/backends/wayland/iui_wayland.h>

#include <ctype.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/*
 * igni workbench — Ignite UI v0.1.0 Sub-Second .so Hot-Reload Host
 *
 * Zero-idle OS poll() inotify file & directory watcher (0% idle CPU, 0 polling timers!).
 *
 * Usage:
 *   igni workbench --module build/demo_mod.so
 *                  [--watch <file_or_dir> ... --build-cmd "make build/demo_mod.so"]
 *                  [--ctl-sock /tmp/wb.sock] [--headless]
 *                  [--size WxH] [--font-size N] [--dark|--light]
 *                  [--audit-json] [--dump-tree] [--trace-json] [--render-png PATH]
 */

#define WB_MAX_WATCHES 32u

typedef struct {
    char path[512];
    char dir[512];
    char base[256]; /* empty when watching an entire directory for .c/.h edits */
    bool is_dir;
    bool is_so;
    int  wd;
} wb_watch_entry_t;

typedef struct {
    char                          so_path[512];
    char                          loaded_copy[512];
    wb_watch_entry_t              watches[WB_MAX_WATCHES];
    uint32_t                      watch_count;
    char                          build_cmd[512];
    char                          ctl_sock[256];
    int                           inotify_fd;
    iui_timer_t                   debounce_timer;
    bool                          pending_src_rebuild;
    bool                          pending_so_reload;

    void                         *dl_handle;
    const iui_workbench_module_t *mod;
    void                         *mod_state;
    uint32_t                      mod_state_size;
    struct timespec               last_mtime;
    uint32_t                      reload_gen;
    double                        last_reload_ms;
    char                          last_err[256];
    char                          build_err[512];

    iui_ctx_t                    *ctx;
    iui_win_t                     win;
    iui_node_t                    toolbar_node;
    iui_node_t                    stage_wrap;
    iui_node_t                    stage_node;
    iui_scope_t                   mod_scope;
    iui_sig_t                     status_sig;
    iui_sig_t                     has_err_sig;
    iui_sig_t                     err_txt_sig;
    iui_sig_t                     bp_sig;
    iui_sig_t                     zoom_sig;
    iui_sig_t                     insp_label_sig;
    iui_node_t                    insp_btn;
    bool                          syncing_zoom;
    iui_inspector_t              *inspector;
} wb_host_t;

static double wb_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

static bool copy_file_bytes(const char *src, const char *dst) {
    int in_fd = open(src, O_RDONLY);
    if (in_fd < 0) return false;
    int out_fd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0700);
    if (out_fd < 0) { close(in_fd); return false; }
    char buf[16384];
    ssize_t n;
    bool ok = true;
    while ((n = read(in_fd, buf, sizeof(buf))) > 0) {
        ssize_t w = 0;
        while (w < n) {
            ssize_t r = write(out_fd, buf + w, (size_t)(n - w));
            if (r <= 0) { ok = false; break; }
            w += r;
        }
        if (!ok) break;
    }
    if (n < 0) ok = false;
    close(in_fd);
    close(out_fd);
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

static void wb_update_status(wb_host_t *wb) {
    char buf[256];
    if (wb->build_err[0]) {
        snprintf(buf, sizeof(buf), "BUILD ERR | Gen #%u", wb->reload_gen);
        iui_sig_set_bool(wb->ctx, wb->has_err_sig, true);
        iui_sig_set_str(wb->ctx, wb->err_txt_sig, wb->build_err);
    } else if (wb->last_err[0]) {
        snprintf(buf, sizeof(buf), "ERR: %.200s", wb->last_err);
        iui_sig_set_bool(wb->ctx, wb->has_err_sig, true);
        iui_sig_set_str(wb->ctx, wb->err_txt_sig, wb->last_err);
    } else {
        snprintf(buf, sizeof(buf), "%s  |  Gen #%u (%.2f ms)",
                 (wb->mod && wb->mod->title) ? wb->mod->title : "Workbench",
                 wb->reload_gen, wb->last_reload_ms);
        iui_sig_set_bool(wb->ctx, wb->has_err_sig, false);
        iui_sig_set_str(wb->ctx, wb->err_txt_sig, "");
    }
    iui_sig_set_str(wb->ctx, wb->status_sig, buf);
}

static bool wb_run_build_cmd(wb_host_t *wb) {
    if (!wb->build_cmd[0]) return true;
    char cmd_copy[512];
    snprintf(cmd_copy, sizeof(cmd_copy), "%s", wb->build_cmd);
    char *argv[32];
    if (split_cmd_words(cmd_copy, argv, 32) == 0) return true;

    int pfd[2];
    if (pipe(pfd) != 0) return false;
    pid_t pid = fork();
    if (pid < 0) { close(pfd[0]); close(pfd[1]); return false; }
    if (pid == 0) {
        (void)dup2(pfd[1], STDOUT_FILENO);
        (void)dup2(pfd[1], STDERR_FILENO);
        close(pfd[0]); close(pfd[1]);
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
    (void)waitpid(pid, &st, 0);
    int rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128;
    if (rc != 0) {
        /* Sanitize newlines into concise banner text */
        for (size_t i = 0u; out[i]; i++) {
            if (out[i] == '\r') out[i] = ' ';
        }
        snprintf(wb->build_err, sizeof(wb->build_err), "Compile failed (rc=%d): %.440s",
                 rc, out[0] ? out : wb->build_cmd);
        wb_update_status(wb);
        return false;
    }
    wb->build_err[0] = '\0';
    return true;
}

static bool wb_load_module(wb_host_t *wb, bool is_reload) {
    double t0 = wb_now_ms();
    struct stat st;
    if (stat(wb->so_path, &st) != 0 || st.st_size < 1024) {
        snprintf(wb->last_err, sizeof(wb->last_err), "Waiting for %.200s", wb->so_path);
        wb_update_status(wb);
        return false;
    }

    char copy_path[512];
    snprintf(copy_path, sizeof(copy_path), "/tmp/iui_wb_%d_%u.so",
             (int)getpid(), wb->reload_gen + 1u);
    if (!copy_file_bytes(wb->so_path, copy_path)) {
        snprintf(wb->last_err, sizeof(wb->last_err), "Failed to stage %.200s", wb->so_path);
        wb_update_status(wb);
        return false;
    }

    void *h = dlopen(copy_path, RTLD_NOW | RTLD_LOCAL);
    if (!h) {
        snprintf(wb->last_err, sizeof(wb->last_err), "dlopen: %.180s", dlerror());
        unlink(copy_path);
        wb_update_status(wb);
        return false;
    }

    iui_workbench_entry_fn entry = NULL;
    *(void **)(&entry) = dlsym(h, "iui_workbench_entry");
    if (!entry) {
        snprintf(wb->last_err, sizeof(wb->last_err), "Missing symbol iui_workbench_entry");
        dlclose(h);
        unlink(copy_path);
        wb_update_status(wb);
        return false;
    }

    const iui_workbench_module_t *m = entry();
    if (!m || m->abi_version != IGNITE_UI_WORKBENCH_ABI_VERSION) {
        snprintf(wb->last_err, sizeof(wb->last_err), "ABI mismatch (got %u, want %u)",
                 m ? m->abi_version : 0u, IGNITE_UI_WORKBENCH_ABI_VERSION);
        dlclose(h);
        unlink(copy_path);
        wb_update_status(wb);
        return false;
    }

    if (!iui_scope_is_null(wb->mod_scope)) {
        iui_scope_dispose(wb->ctx, wb->mod_scope);
        wb->mod_scope = IUI_SCOPE_NULL;
    }
    iui_node_clear_children(wb->ctx, wb->stage_node);

    if (wb->dl_handle) {
        dlclose(wb->dl_handle);
        if (wb->loaded_copy[0]) unlink(wb->loaded_copy);
    }

    wb->dl_handle = h;
    snprintf(wb->loaded_copy, sizeof(wb->loaded_copy), "%s", copy_path);
    wb->mod            = m;
    wb->last_mtime     = st.st_mtim;
    wb->reload_gen++;
    wb->last_reload_ms = wb_now_ms() - t0;
    wb->last_err[0]    = '\0';
    wb->build_err[0]   = '\0';

    bool fresh_state = false;
    if (m->state_size > 0u && m->state_size != wb->mod_state_size) {
        free(wb->mod_state);
        wb->mod_state      = calloc(1u, m->state_size);
        wb->mod_state_size = m->state_size;
        fresh_state        = true;
    }

    wb->mod_scope = iui_scope_create(wb->ctx, iui_scope_current(wb->ctx));
    iui_scope_push(wb->ctx, wb->mod_scope);
    if (fresh_state && m->on_init) m->on_init(wb->ctx, wb->mod_state);
    if (is_reload && m->on_reload) m->on_reload(wb->ctx, wb->mod_state, wb->reload_gen);
    if (m->on_mount)               m->on_mount(wb->ctx, wb->stage_node, wb->mod_state);
    iui_scope_pop(wb->ctx);

    if (wb->inspector && iui_inspector_is_enabled(wb->inspector)) {
        iui_node_t pin = iui_inspector_pinned(wb->inspector);
        if (!iui_node_is_null(pin) && !iui_node_is_alive(wb->ctx, pin)) {
            iui_inspector_pin(wb->inspector, IUI_NODE_NULL);
        }
    }

    wb_update_status(wb);
    return true;
}

static bool wb_name_is_c_or_h(const char *name) {
    if (!name || !name[0] || name[0] == '.') return false;
    size_t n = strlen(name);
    if (n < 3u) return false;
    return (name[n - 2u] == '.' && (name[n - 1u] == 'c' || name[n - 1u] == 'h'));
}

static void wb_add_watch_entry(wb_host_t *wb, const char *path, bool is_so) {
    if (!wb || !path || !path[0] || wb->watch_count >= WB_MAX_WATCHES) return;
    wb_watch_entry_t *e = &wb->watches[wb->watch_count++];
    memset(e, 0, sizeof(*e));
    e->wd    = -1;
    e->is_so = is_so;
    snprintf(e->path, sizeof(e->path), "%s", path);
}

static void wb_init_inotify(wb_host_t *wb) {
    wb->inotify_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (wb->inotify_fd < 0) return;

    /* Always also watch the output .so file's parent directory for external rebuilds */
    if (wb->so_path[0]) wb_add_watch_entry(wb, wb->so_path, true);

    for (uint32_t i = 0u; i < wb->watch_count; i++) {
        wb_watch_entry_t *e = &wb->watches[i];
        struct stat st;
        if (!e->is_so && stat(e->path, &st) == 0 && S_ISDIR(st.st_mode)) {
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
        e->wd = inotify_add_watch(wb->inotify_fd, e->dir, IN_CLOSE_WRITE | IN_MOVED_TO);
    }
}

static void wb_drain_inotify_discard(wb_host_t *wb) {
    if (!wb || wb->inotify_fd < 0) return;
    char evbuf[4096];
    while (read(wb->inotify_fd, evbuf, sizeof(evbuf)) > 0) {
        /* discard events emitted by our own synchronous build */
    }
}

static void wb_debounce_fire(iui_ctx_t *ctx, void *ud) {
    (void)ctx;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb) return;
    wb->debounce_timer = IUI_TIMER_NULL;
    bool do_build  = wb->pending_src_rebuild;
    bool do_reload = wb->pending_so_reload;
    wb->pending_src_rebuild = false;
    wb->pending_so_reload   = false;

    if (do_build) {
        if (wb_run_build_cmd(wb)) {
            (void)wb_load_module(wb, wb->mod != NULL);
        }
        wb_drain_inotify_discard(wb);
        return;
    }
    if (do_reload && wb->so_path[0]) {
        struct stat st;
        if (stat(wb->so_path, &st) == 0 && st.st_size >= 1024) {
            if (!wb->mod ||
                st.st_mtim.tv_sec  != wb->last_mtime.tv_sec ||
                st.st_mtim.tv_nsec != wb->last_mtime.tv_nsec) {
                (void)wb_load_module(wb, wb->mod != NULL);
            }
        }
    }
}

static void wb_on_inotify_fd(int fd, short revents, void *ud) {
    (void)revents;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || fd < 0) return;

    char evbuf[4096];
    bool matched = false;
    for (;;) {
        ssize_t len = read(fd, evbuf, sizeof(evbuf));
        if (len <= 0) break;
        ssize_t off = 0;
        while (off < len) {
            const struct inotify_event *ev = (const struct inotify_event *)(evbuf + off);
            if (ev->len > 0u) {
                for (uint32_t i = 0u; i < wb->watch_count; i++) {
                    const wb_watch_entry_t *e = &wb->watches[i];
                    if (e->wd < 0 || e->wd != ev->wd) continue;
                    if (e->is_so) {
                        if (strcmp(ev->name, e->base) == 0) {
                            wb->pending_so_reload = true;
                            matched = true;
                        }
                    } else if (e->is_dir) {
                        if (wb_name_is_c_or_h(ev->name)) {
                            wb->pending_src_rebuild = true;
                            matched = true;
                        }
                    } else if (strcmp(ev->name, e->base) == 0) {
                        wb->pending_src_rebuild = true;
                        matched = true;
                    }
                }
            }
            off += (ssize_t)(sizeof(struct inotify_event) + ev->len);
        }
    }

    if (matched && wb->ctx) {
        if (!iui_timer_is_alive(wb->ctx, wb->debounce_timer)) {
            wb->debounce_timer = IUI_TIMER_NULL;
        } else {
            iui_timer_cancel(wb->ctx, wb->debounce_timer);
        }
        /* Short 40ms one-shot debounce on actual file save only -> 0 timers & 0% CPU at idle! */
        wb->debounce_timer = iui_timer_after(wb->ctx, 40u, wb_debounce_fire, wb);
    }
}

static void wb_on_backend_ready(iui_wl_backend_t *be, iui_ctx_t *ctx, iui_win_t win, void *ud) {
    (void)ctx; (void)win;
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb && be && wb->inotify_fd >= 0) {
        (void)iui_wl_backend_add_fd(be, wb->inotify_fd, POLLIN, wb_on_inotify_fd, wb);
    }
}

static void wb_on_reload_btn(iui_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb->build_cmd[0] && !wb_run_build_cmd(wb)) return;
    (void)wb_load_module(wb, true);
}

static void wb_on_theme_btn(iui_ev_t *ev, void *ud) {
    (void)ud;
    iui_theme_toggle(ev->ctx);
}

static void wb_sync_insp_visual(iui_ctx_t *ctx, wb_host_t *wb) {
    if (!ctx || !wb || !iui_node_is_alive(ctx, wb->insp_btn)) return;
    bool on = wb->inspector && iui_inspector_is_enabled(wb->inspector);
    iui_sig_set_str(ctx, wb->insp_label_sig, on ? "Inspecting" : "Inspector");
    iui_a11y_set_states(ctx, wb->insp_btn, IUI_A11Y_STATE_PRESSED, on);
    iui_a11y_set_label(ctx, wb->insp_btn,
                       on ? "Inspecting — click or press Escape to exit Inspector" : "Inspector");

    iui_style_t bst = *iui_node_get_style(ctx, wb->insp_btn);
    bst.bg_kind    = IUI_BG_SOLID;
    bst.bg_tok     = on ? IUI_TOK_ACCENT : IUI_TOK_SURFACE_ELEVATED;
    bst.border_tok = IUI_TOK_NONE;
    bst.border_w   = 0.0f;
    iui_node_set_style(ctx, wb->insp_btn, &bst);

    iui_color_tok_t fg = on ? IUI_TOK_ACCENT_ON : IUI_TOK_FG_PRIMARY;
    for (iui_node_t ch = iui_node_first_child(ctx, wb->insp_btn);
         !iui_node_is_null(ch);
         ch = iui_node_next_sibling(ctx, ch)) {
        iui_node_set_fg_tok(ctx, ch, fg);
    }
}

static void wb_on_insp_btn(iui_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb && wb->inspector) iui_inspector_toggle(wb->inspector);
}

static void wb_sync_insp_effect(iui_ctx_t *ctx, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!ctx || !wb || !wb->inspector) return;
    (void)iui_sig_get_bool(ctx, iui_inspector_enabled_signal(wb->inspector));
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    wb_sync_insp_visual(ctx, wb);
}

static void wb_on_zoom_change(iui_ctx_t *ctx, int32_t idx, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || idx < 0 || idx > 2) return;
    static const float k_zooms[3] = { 1.0f, 1.25f, 1.50f };
    wb->syncing_zoom = true;
    iui_theme_set_zoom(ctx, k_zooms[idx]);
    wb->syncing_zoom = false;
}

static void wb_sync_viewport_effect(iui_ctx_t *ctx, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !ctx) return;
    int32_t bp = iui_sig_get_i32(ctx, wb->bp_sig);
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    if (bp < 0 || bp > 4) bp = 0;

    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    float rem_px = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 15.0f;

    /* Sync zoom segmented pill when the hosted app or Ctrl+/-/0 changes zoom */
    const iui_theme_t *th = iui_ctx_theme(ctx);
    if (th && !wb->syncing_zoom) {
        int32_t zi = 0;
        if (th->zoom >= 1.38f)      zi = 2;
        else if (th->zoom >= 1.12f) zi = 1;
        else                        zi = 0;
        if (iui_sig_get_i32(ctx, wb->zoom_sig) != zi) {
            wb->syncing_zoom = true;
            iui_sig_set_i32(ctx, wb->zoom_sig, zi);
            wb->syncing_zoom = false;
        }
    }

    static const float k_bp_rem[5] = { 0.0f, 22.0f, 31.0f, 45.0f, 60.0f };

    if (iui_node_is_alive(ctx, wb->stage_wrap)) {
        iui_layout_in_t wli = *iui_node_get_layout(ctx, wb->stage_wrap);
        wli.pad = (bp > 0) ? iui_pad_xy_rem(0.75f, 0.75f) : iui_pad_rem(0.0f);
        iui_node_set_layout(ctx, wb->stage_wrap, &wli);
    }

    if (iui_node_is_alive(ctx, wb->stage_node)) {
        iui_layout_in_t sli = *iui_node_get_layout(ctx, wb->stage_node);
        sli.dir           = IUI_DIR_COL;
        sli.width         = iui_pct(100.0f);
        sli.max_w         = (bp > 0) ? iui_rem(k_bp_rem[bp]) : iui_auto();
        sli.height        = iui_grow(1.0f);
        sli.flex_grow     = 1.0f;
        sli.clip_overflow = true;
        iui_node_set_layout(ctx, wb->stage_node, &sli);
        iui_node_set_bp_scope_width(ctx, wb->stage_node, (bp > 0) ? (k_bp_rem[bp] * rem_px) : 0.0f);

        iui_style_t sst = *iui_node_get_style(ctx, wb->stage_node);
        sst.bg_kind = IUI_BG_SOLID;
        sst.bg_tok  = IUI_TOK_SURFACE_BASE;
        if (bp > 0) {
            sst.border_w   = 1.0f;
            sst.border_tok = IUI_TOK_BORDER_STRONG;
            sst.elev       = IUI_ELEV_1;
            sst.radius     = iui_radii_all(rem_px * 0.55f);
        } else {
            sst.border_w   = 0.0f;
            sst.border_tok = IUI_TOK_NONE;
            sst.elev       = IUI_ELEV_0;
            sst.radius     = iui_radii_all(0.0f);
        }
        iui_node_set_style(ctx, wb->stage_node, &sst);
    }
}

static void wb_on_key_cap(iui_ev_t *ev, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    uint32_t ch = (ev->key >= IUI_KEY_CHAR) ? (ev->key - IUI_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';
    if ((ev->mods & IUI_MOD_CTRL) != 0u && ch == 'r') {
        if (!wb->build_cmd[0] || wb_run_build_cmd(wb)) {
            (void)wb_load_module(wb, true);
        }
        ev->prevent_default = true;
    }
}

static void wb_mount(iui_ctx_t *ctx, iui_win_t win, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    wb->ctx            = ctx;
    wb->win            = win;
    wb->toolbar_node   = IUI_NODE_NULL;
    wb->status_sig     = iui_sig_str(ctx, "Loading module...");
    wb->has_err_sig  = iui_sig_bool(ctx, false);
    wb->err_txt_sig  = iui_sig_str(ctx, "");
    wb->bp_sig         = iui_sig_i32(ctx, 0);
    wb->zoom_sig       = iui_sig_i32(ctx, 0);
    wb->insp_label_sig = iui_sig_str(ctx, "Inspector");
    wb->insp_btn       = IUI_NODE_NULL;
    wb->syncing_zoom   = false;
    wb->inspector      = iui_win_inspector(ctx, win);

    static const char *const k_bp_labels[5]   = { "Full", "XS", "SM", "MD", "LG" };
    static const char *const k_zoom_labels[3] = { "100%", "125%", "150%" };

    iui_node_t root = iui_win_root(ctx, win);
    IUI_MOUNT(ctx, root) {
        IUI_BOX(&(iui_box_t){
            .layout = { .fill = true, .dir = IUI_DIR_COL },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Ignite UI Workbench",
        }) {
            /* Top Workbench Toolbar (single crisp row at 1280px; wraps cleanly on narrow windows) */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .wrap = true, .align_x = IUI_SPACE_BETWEEN,
                            .align_y = IUI_CENTER, .gap = iui_rem(0.45f),
                            .pad = iui_pad_xy_rem(0.75f, 0.38f), .w = iui_pct(100.0f), .no_shrink = true },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE, .border_w = 1.0f },
                .role   = IUI_A11Y_ROLE_TOOLBAR, .a11y_label = "Workbench toolbar",
            }) {
                wb->toolbar_node = iui_builder_parent(ctx);
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_y = IUI_CENTER, .wrap = true }) {
                    IUI_BADGE(&(iui_badge_t){ .text = "WORKBENCH", .tone = IUI_TONE_ACCENT });
                    IUI_TEXT_BIND(wb->status_sig, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY });
                }
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .wrap = true, .align_y = IUI_CENTER }) {
                    IUI_SEGMENTED(&(iui_segmented_t){
                        .labels = k_bp_labels, .count = 5u,
                        .active = wb->bp_sig,
                        .a11y_label = "Viewport preview width",
                    });
                    IUI_SEGMENTED(&(iui_segmented_t){
                        .labels = k_zoom_labels, .count = 3u,
                        .active = wb->zoom_sig,
                        .a11y_label = "Font scale",
                        .on_change = wb_on_zoom_change, .ud = wb,
                    });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Reload", .icon = IUI_ICON_ZAP, .variant = IUI_BTN_SOLID, .on_click = wb_on_reload_btn, .ud = wb });
                    wb->insp_btn = IUI_BUTTON(&(iui_btn_t){ .label_sig = wb->insp_label_sig, .icon = IUI_ICON_EYE, .variant = IUI_BTN_SURFACE, .on_click = wb_on_insp_btn, .ud = wb });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Theme", .icon = IUI_ICON_SUN_MOON, .variant = IUI_BTN_GHOST, .on_click = wb_on_theme_btn });
                }
            }

            /* Inline Compiler / Reload Error Banner (reactive visibility) */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .w = iui_pct(100.0f),
                            .pad = iui_pad_xy_rem(0.85f, 0.50f), .gap = iui_rem(0.5f), .align_y = IUI_CENTER },
                .style  = { .bg_tok = IUI_TOK_DANGER_BG, .visible_sig = wb->has_err_sig },
                .role   = IUI_A11Y_ROLE_ALERT, .a11y_label = "Build error banner",
            }) {
                IUI_TEXT_BIND(wb->err_txt_sig, &(iui_text_t){
                    .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_DANGER_ON, .monospace = true, .wrap = true,
                });
            }

            /* Outer Stage Container + Centered Inner Viewport Preview Frame */
            IUI_BOX(&(iui_box_t){
                .layout = { .fill = true, .dir = IUI_DIR_COL, .align_x = IUI_CENTER, .clip_overflow = true },
                .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
            }) {
                wb->stage_wrap = iui_builder_parent(ctx);
                wb->stage_node = iui_build_box(ctx, &(iui_box_t){
                    .layout = { .fill = true, .dir = IUI_DIR_COL,
                                .w = iui_pct(100.0f), .h = iui_grow(1.0f),
                                .clip_overflow = true, .portal_root = true },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
                    .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Hosted application preview",
                });
                iui_node_set_portal_root(ctx, wb->stage_node, true);
            }
        }
    }

    if (wb->inspector && !iui_node_is_null(wb->toolbar_node)) {
        iui_inspector_set_ignore_root(wb->inspector, wb->toolbar_node);
    }

    (void)iui_effect_create(ctx, wb_sync_viewport_effect, wb);
    (void)iui_effect_create(ctx, wb_sync_insp_effect,     wb);
    iui_node_on(ctx, root, IUI_EV_KEY_DOWN, true, wb_on_key_cap, wb);
    wb_init_inotify(wb);
    (void)wb_load_module(wb, false);
}

static void wb_json_escape(iui_str_buf_t *out, const char *s) {
    iui_str_buf_append_cstr(out, "\"");
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        if (*p == '"' || *p == '\\') {
            char e[2] = { '\\', (char)*p };
            iui_str_buf_append(out, e, 2u);
        } else if (*p == '\n') {
            iui_str_buf_append_cstr(out, "\\n");
        } else if (*p == '\r') {
            iui_str_buf_append_cstr(out, "\\r");
        } else if (*p == '\t') {
            iui_str_buf_append_cstr(out, "\\t");
        } else if (*p < 0x20u) {
            char u[8];
            snprintf(u, sizeof(u), "\\u%04x", (unsigned)*p);
            iui_str_buf_append_cstr(out, u);
        } else {
            char ch = (char)*p;
            iui_str_buf_append(out, &ch, 1u);
        }
    }
    iui_str_buf_append_cstr(out, "\"");
}

static bool wb_on_ctl_cmd(iui_ctx_t *ctx, const char *line, iui_str_buf_t *resp, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !line) return false;

    if (strcmp(line, "workbench-status") == 0) {
        const char *err = wb->build_err[0] ? wb->build_err : wb->last_err;
        bool has_err = (err && err[0] != '\0');
        const char *first_watch = "";
        uint32_t user_watches = 0u;
        for (uint32_t i = 0u; i < wb->watch_count; i++) {
            if (!wb->watches[i].is_so) {
                if (!first_watch[0]) first_watch = wb->watches[i].path;
                user_watches++;
            }
        }
        iui_str_buf_set_cstr(resp, "{\"ok\":true,\"module\":");
        wb_json_escape(resp, wb->so_path);
        iui_str_buf_append_cstr(resp, ",\"watch\":");
        wb_json_escape(resp, first_watch);
        iui_str_buf_append_cstr(resp, ",\"title\":");
        wb_json_escape(resp, (wb->mod && wb->mod->title) ? wb->mod->title : "");
        iui_str_buf_append_cstr(resp, ",\"ctl_sock\":");
        wb_json_escape(resp, wb->ctl_sock);
        char nums[224];
        snprintf(nums, sizeof(nums),
                 ",\"watch_count\":%u,\"idle_timers\":%u,\"reload_gen\":%u,\"last_reload_ms\":%.3f,\"has_error\":%s,\"error\":",
                 user_watches, ctx ? iui_timer_active_count(ctx) : 0u,
                 wb->reload_gen, wb->last_reload_ms, has_err ? "true" : "false");
        iui_str_buf_append_cstr(resp, nums);
        wb_json_escape(resp, has_err ? err : "");
        iui_str_buf_append_cstr(resp, "}\n");
        return true;
    }

    if (strcmp(line, "reload") == 0) {
        bool ok = true;
        if (wb->build_cmd[0]) ok = wb_run_build_cmd(wb);
        if (ok) ok = wb_load_module(wb, true);
        if (ctx && !iui_win_is_null(wb->win)) {
            iui_frame_begin(ctx);
            iui_layout_solve(ctx, wb->win);
            iui_frame_end(ctx);
        }
        const char *err = wb->build_err[0] ? wb->build_err : wb->last_err;
        char head[128];
        snprintf(head, sizeof(head),
                 "{\"ok\":%s,\"reload_gen\":%u,\"last_reload_ms\":%.3f,\"title\":",
                 ok ? "true" : "false", wb->reload_gen, wb->last_reload_ms);
        iui_str_buf_set_cstr(resp, head);
        wb_json_escape(resp, (wb->mod && wb->mod->title) ? wb->mod->title : "");
        if (!ok) {
            iui_str_buf_append_cstr(resp, ",\"error\":");
            wb_json_escape(resp, (err && err[0]) ? err : "reload failed");
        }
        iui_str_buf_append_cstr(resp, "}\n");
        return true;
    }

    return false;
}

static void wb_on_route(iui_ctx_t *ctx, const char *hash, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb && wb->mod && wb->mod->on_route) {
        wb->mod->on_route(ctx, hash, wb->mod_state);
    }
}

static bool wb_tick(iui_ctx_t *ctx, float dt_sec, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb && wb->mod && wb->mod->on_tick) {
        return wb->mod->on_tick(ctx, dt_sec, wb->mod_state);
    }
    return false;
}

int igni_cmd_workbench(int argc, char **argv) {
    wb_host_t wb;
    memset(&wb, 0, sizeof(wb));
    wb.inotify_fd = -1;

    char *extra_argv[128];
    int eff_argc = 0;
    bool live_shorthand = false;
    for (int i = 0; i < argc && eff_argc < 124; i++) {
        extra_argv[eff_argc++] = argv[i];
    }

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--module") == 0 && i + 1 < argc) {
            snprintf(wb.so_path, sizeof(wb.so_path), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--watch") == 0 && i + 1 < argc) {
            wb_add_watch_entry(&wb, argv[++i], false);
        } else if (strcmp(argv[i], "--build-cmd") == 0 && i + 1 < argc) {
            snprintf(wb.build_cmd, sizeof(wb.build_cmd), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--ctl-sock") == 0 && i + 1 < argc) {
            snprintf(wb.ctl_sock, sizeof(wb.ctl_sock), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--live") == 0) {
            live_shorthand = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: igni workbench --module <path.so> [--watch <file_or_dir> ... --build-cmd \"<cmd>\"]\n"
                   "       [--ctl-sock PATH | --live] [--headless] [--size WxH] [--font-size N] [--dark|--light]\n"
                   "\nLive collaboration commands over --ctl-sock (via `igni ctl`):\n"
                   "  workbench-status   Report loaded .so module, watch count, idle timers, reload count & errors\n"
                   "  reload             Rebuild (if --build-cmd set) and hot-reload .so in-place\n"
                   "  route [hash]       Read or navigate route inside hot-reloaded module\n"
                   "  + all standard `igni ctl` discovery, input, visual & assertion commands\n");
            return 0;
        }
    }
    if (!wb.so_path[0]) {
        fprintf(stderr, "igni workbench: --module <path.so> is required\n");
        return 2;
    }
    if (live_shorthand && !wb.ctl_sock[0] && eff_argc + 2 < 128) {
        snprintf(wb.ctl_sock, sizeof(wb.ctl_sock), "/tmp/ignite-workbench.sock");
        extra_argv[eff_argc++] = "--ctl-sock";
        extra_argv[eff_argc++] = wb.ctl_sock;
    }
    extra_argv[eff_argc] = NULL;
    if (wb.ctl_sock[0]) {
        fprintf(stderr, "[igni workbench] live ctl socket: %s (module: %s)\n",
                wb.ctl_sock, wb.so_path);
    }

    iui_wl_app_desc_t desc = {
        .title            = "Ignite UI v0.1.0 — Hot-Reload Workbench",
        .app_id           = "ignite-ui-workbench",
        .default_w        = 960.0f,
        .default_h        = 680.0f,
        .on_mount         = wb_mount,
        .on_backend_ready = wb_on_backend_ready,
        .on_tick          = wb_tick,
        .on_route         = wb_on_route,
        .on_ctl_cmd       = wb_on_ctl_cmd,
        .ud               = &wb,
    };
    int rc = iui_wl_app_run(&desc, eff_argc, extra_argv);

    if (wb.inotify_fd >= 0) close(wb.inotify_fd);
    if (wb.dl_handle) dlclose(wb.dl_handle);
    if (wb.loaded_copy[0]) unlink(wb.loaded_copy);
    free(wb.mod_state);
    return rc;
}
