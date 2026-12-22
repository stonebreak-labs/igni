#define _GNU_SOURCE
#include "igni_cmds.h"
#include <igniteui/igniteui.h>
#include <igniteui/core/iui_workbench.h>
#include <igniteui/backends/wayland/iui_wayland.h>

#include <ctype.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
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
 * igni workbench — Ignite UI Sub-Second .so Hot-Reload Host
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
    uint32_t id;
    char     route[128];
    bool     dark;
    float    win_w;
    float    win_h;
    float    font_px;
    char     target_kind[24];
    char     target_role[32];
    char     target_label[128];
    float    target_rect[4];
    float    rel_x;
    float    rel_y;
    float    stage_x;
    float    stage_y;
    char     text[512];
    char     reply[512];
    bool     resolved;
    char     snapshot_path[256];
} wb_comment_t;

typedef struct {
    uint32_t   comment_id;
    iui_node_t node;
    iui_node_t anchor_node;
    bool       anchor_resolved;
    uint32_t   resolve_gen;
    float      last_x;
    float      last_y;
    bool       last_vis;
} wb_pin_view_t;

typedef struct {
    char                          so_path[512];
    char                          loaded_copy[512];
    wb_watch_entry_t              watches[WB_MAX_WATCHES];
    uint32_t                      watch_count;
    char                          build_cmd[512];
    char                          ctl_sock[256];
    char                          comments_file[512];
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

    iui_wl_backend_t             *be;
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

    /* Inline Visual Review Comments */
    wb_comment_t                 *comments;
    uint32_t                      comment_count;
    uint32_t                      comment_cap;
    uint32_t                      next_comment_id;
    wb_pin_view_t                *pin_views;
    uint32_t                      pin_view_count;
    uint32_t                      pin_view_cap;

    bool                          comment_mode;
    bool                          composer_open;
    bool                          drawer_open;
    bool                          show_resolved;
    uint32_t                      active_thread_id;
    char                          last_route[128];

    iui_sig_t                     comment_mode_sig;
    iui_sig_t                     comment_label_sig;
    iui_sig_t                     pins_label_sig;
    iui_sig_t                     composer_ctx_sig;
    iui_node_t                    comment_btn;
    iui_node_t                    pins_btn;

    iui_node_t                    comment_overlay;
    iui_node_t                    pins_layer;
    iui_node_t                    comment_hl_box;
    iui_node_t                    comment_hl_tag;
    iui_node_t                    comment_hl_tag_txt;
    iui_node_t                    draft_pin;
    iui_node_t                    composer_box;
    iui_node_t                    composer_tf;
    iui_doc_t                     composer_doc;
    iui_node_t                    thread_box;
    iui_node_t                    thread_body;
    iui_node_t                    drawer_box;
    iui_node_t                    drawer_body;
    iui_scope_t                   pins_scope;
    iui_scope_t                   thread_scope;
    iui_scope_t                   drawer_scope;
    iui_node_t                    comment_hovered;

    wb_comment_t                  draft_meta;
    float                         draft_click_x;
    float                         draft_click_y;
    float                         drawer_last_x;
    float                         drawer_last_y;
    float                         drawer_last_w;
    float                         drawer_last_max_h;
    bool                          drawer_last_open;

    /* Live scroll & route/subtree pin synchronization */
    iui_node_t                    scroll_watch_nodes[32];
    uint32_t                      scroll_watch_count;
    uint32_t                      tree_change_gen;
    uint32_t                      pending_jump_cid;
    uint8_t                       pins_need_sync_frames;
    bool                          pin_sync_posted;
    bool                          pin_sync_force_rebuild;
    bool                          pin_sync_needs_layout;
    bool                          in_layout_cb;
} wb_host_t;

typedef struct {
    wb_host_t *wb;
    uint32_t   comment_id;
} wb_comment_cb_ud_t;

static void wb_json_escape(iui_str_buf_t *out, const char *s);
static void wb_set_comment_mode(wb_host_t *wb, bool enabled);
static void wb_comments_rebuild_pins(wb_host_t *wb);
static void wb_comments_position_pins(wb_host_t *wb);
static void wb_comments_rebuild_drawer(wb_host_t *wb);
static void wb_comments_open_thread(wb_host_t *wb, uint32_t id);
static void wb_comments_close_thread(wb_host_t *wb);
static void wb_comments_close_composer(wb_host_t *wb);
static void wb_comments_set_drawer_open(wb_host_t *wb, bool open);
static void wb_comments_update_pins_badge(wb_host_t *wb);
static void wb_comments_sync_route(wb_host_t *wb, bool force_rebuild);
static void wb_schedule_pin_sync(wb_host_t *wb, bool force_rebuild, bool needs_layout, uint32_t jump_cid);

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

    if (is_reload && !iui_node_is_null(wb->comment_overlay)) {
        wb->tree_change_gen++;
        wb->pins_need_sync_frames = 2u;
        wb_comments_rebuild_pins(wb);
        wb_schedule_pin_sync(wb, true, true, 0u);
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
    _Alignas(struct inotify_event) char evbuf[4096];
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

/* ==================== Inline Visual Review Comments (Figma-Style Pins) ==================== */

static const char *wb_kind_name(iui_node_kind_t k) {
    switch (k) {
        case IUI_NODE_BOX:    return "box";
        case IUI_NODE_TEXT:   return "text";
        case IUI_NODE_ICON:   return "icon";
        case IUI_NODE_IMAGE:  return "image";
        case IUI_NODE_VECTOR: return "vector";
        case IUI_NODE_CUSTOM: return "custom";
        case IUI_NODE_SHADER: return "shader";
        default:              return "box";
    }
}

static bool wb_node_is_descendant(const iui_ctx_t *ctx, iui_node_t node, iui_node_t ancestor) {
    if (!ctx || iui_node_is_null(node) || iui_node_is_null(ancestor)) return false;
    iui_node_t cur = node;
    for (int depth = 0; depth < 256 && !iui_node_is_null(cur); depth++) {
        if (iui_node_eq(cur, ancestor)) return true;
        cur = iui_node_parent(ctx, cur);
    }
    return false;
}

static bool wb_role_is_interactive_target(iui_a11y_role_t r) {
    switch (r) {
        case IUI_A11Y_ROLE_BUTTON:
        case IUI_A11Y_ROLE_CHECKBOX:
        case IUI_A11Y_ROLE_SWITCH:
        case IUI_A11Y_ROLE_RADIO:
        case IUI_A11Y_ROLE_SLIDER:
        case IUI_A11Y_ROLE_TEXTBOX:
        case IUI_A11Y_ROLE_TAB:
        case IUI_A11Y_ROLE_LINK:
        case IUI_A11Y_ROLE_MENUITEM:
        case IUI_A11Y_ROLE_TREEITEM:
        case IUI_A11Y_ROLE_COMBOBOX:
            return true;
        default:
            return false;
    }
}

static bool wb_route_is_valid_ascii(const char *s) {
    if (!s || !s[0]) return false;
    size_t n = 0u;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p < 0x20u || *p >= 0x7Fu) return false;
        if (++n >= 127u) return false;
    }
    return n > 0u;
}

static void wb_normalize_route(const char *in, char *out, size_t cap) {
    if (!out || cap == 0u) return;
    if (!wb_route_is_valid_ascii(in)) { snprintf(out, cap, "#/"); return; }
    while (*in && isspace((unsigned char)*in)) in++;
    if (!*in || strcmp(in, "/") == 0 || strcmp(in, "#") == 0 || strcmp(in, "#/") == 0) {
        snprintf(out, cap, "#/");
        return;
    }
    if (in[0] == '#' && in[1] == '/') {
        snprintf(out, cap, "%s", in);
    } else if (in[0] == '#') {
        snprintf(out, cap, "#/%s", in + 1);
    } else if (in[0] == '/') {
        snprintf(out, cap, "#%s", in);
    } else {
        snprintf(out, cap, "#/%s", in);
    }
    size_t len = strlen(out);
    while (len > 2u && out[len - 1u] == '/') out[--len] = '\0';
}

static void wb_current_route(const wb_host_t *wb, char *out, size_t cap) {
    const char *raw = NULL;
    if (wb && wb->be && wb_route_is_valid_ascii(wb->be->current_route)) {
        raw = wb->be->current_route;
    } else if (wb && wb->ctx) {
        const char *hr = iui_ctx_history_current(wb->ctx);
        if (wb_route_is_valid_ascii(hr)) raw = hr;
    }
    if (!raw && wb && wb_route_is_valid_ascii(wb->last_route)) {
        raw = wb->last_route;
    }
    wb_normalize_route(raw ? raw : "#/", out, cap);
}

static bool wb_routes_equal(const char *a, const char *b) {
    char na[128], nb[128];
    wb_normalize_route(a, na, sizeof(na));
    wb_normalize_route(b, nb, sizeof(nb));
    return strcmp(na, nb) == 0;
}

static void wb_sanitize_short(const char *src, char *dst, size_t dst_cap, size_t max_chars) {
    if (!dst || dst_cap == 0u) return;
    dst[0] = '\0';
    if (!src || !src[0]) return;
    while (*src && isspace((unsigned char)*src)) src++;
    size_t si = 0u, di = 0u, chars = 0u;
    bool prev_ws = false;
    while (src[si] && chars < max_chars && di + 5u < dst_cap) {
        unsigned char c = (unsigned char)src[si];
        if (c == '\n' || c == '\r' || c == '\t' || c == ' ') {
            if (!prev_ws && di > 0u) { dst[di++] = ' '; chars++; }
            prev_ws = true;
            si++;
        } else if (c < 0x80u) {
            dst[di++] = (char)c;
            prev_ws = false;
            si++;
            chars++;
        } else {
            size_t clen = 1u;
            if ((c & 0xE0u) == 0xC0u)      clen = 2u;
            else if ((c & 0xF0u) == 0xE0u) clen = 3u;
            else if ((c & 0xF8u) == 0xF0u) clen = 4u;
            if (di + clen + 4u >= dst_cap) break;
            bool ok = true;
            for (size_t k = 1u; k < clen; k++) {
                if (!src[si + k]) { ok = false; break; }
            }
            if (!ok) break;
            for (size_t k = 0u; k < clen; k++) dst[di++] = src[si++];
            prev_ws = false;
            chars++;
        }
    }
    while (di > 0u && dst[di - 1u] == ' ') di--;
    while (src[si] && isspace((unsigned char)src[si])) si++;
    if (src[si] != '\0' && di + 3u < dst_cap) {
        dst[di++] = '.'; dst[di++] = '.'; dst[di++] = '.';
    }
    dst[di] = '\0';
}

static iui_node_t wb_resolve_semantic_target(const wb_host_t *wb, iui_node_t hit) {
    if (!wb || !wb->ctx || iui_node_is_null(hit)) return hit;
    iui_a11y_info_t ai;
    memset(&ai, 0, sizeof(ai));
    (void)iui_a11y_get_info(wb->ctx, hit, &ai);
    if (wb_role_is_interactive_target(ai.role)) return hit;

    iui_node_t cur = iui_node_parent(wb->ctx, hit);
    for (int hop = 0; hop < 3 && !iui_node_is_null(cur); hop++) {
        if (iui_node_eq(cur, wb->stage_node)) break;
        memset(&ai, 0, sizeof(ai));
        if (iui_a11y_get_info(wb->ctx, cur, &ai) && wb_role_is_interactive_target(ai.role)) {
            return cur;
        }
        cur = iui_node_parent(wb->ctx, cur);
    }
    return hit;
}

static void wb_extract_node_identity(const iui_ctx_t *ctx, iui_node_t node,
                                     char *out_kind, size_t kind_cap,
                                     char *out_role, size_t role_cap,
                                     char *out_label, size_t label_cap) {
    iui_node_kind_t k = iui_node_kind(ctx, node);
    snprintf(out_kind, kind_cap, "%s", wb_kind_name(k));

    iui_a11y_info_t ai;
    memset(&ai, 0, sizeof(ai));
    (void)iui_a11y_get_info(ctx, node, &ai);
    const char *rname = (ai.role != IUI_A11Y_ROLE_NONE)
                      ? iui_a11y_role_name(ai.role)
                      : (k == IUI_NODE_TEXT ? "text" : "region");
    snprintf(out_role, role_cap, "%s", rname ? rname : "none");

    iui_str_buf_t lbuf;
    iui_str_buf_init(&lbuf, iui_alloc_default());
    (void)iui_a11y_effective_label(ctx, node, &lbuf);
    const char *raw = iui_str_buf_cstr(&lbuf);
    if ((!raw || !raw[0]) && k == IUI_NODE_TEXT) {
        raw = iui_node_get_text(ctx, node);
    }
    wb_sanitize_short(raw ? raw : "", out_label, label_cap, 96u);
    iui_str_buf_free(&lbuf);
}

static void wb_format_target_header(const char *kind, const char *role, const char *label,
                                    float rw, float rh, char *out, size_t cap) {
    char short_lbl[72];
    wb_sanitize_short(label ? label : "", short_lbl, sizeof(short_lbl), 20u);
    const char *tag = (role && role[0] && strcmp(role, "none") != 0 && strcmp(role, "region") != 0)
                    ? role : (kind && kind[0] ? kind : "box");
    if (short_lbl[0]) {
        snprintf(out, cap, "<%s> \"%s\" \xC2\xB7 %.0f\xC3\x97%.0f",
                 tag, short_lbl, (double)rw, (double)rh);
    } else {
        snprintf(out, cap, "<%s> \xC2\xB7 %.0f\xC3\x97%.0f",
                 tag, (double)rw, (double)rh);
    }
}

static void wb_capture_target_meta(const wb_host_t *wb, iui_node_t raw_target,
                                   float click_x, float click_y, wb_comment_t *out) {
    memset(out, 0, sizeof(*out));
    wb_current_route(wb, out->route, sizeof(out->route));

    const iui_tokens_t *tok = wb->ctx ? iui_ctx_tokens(wb->ctx) : NULL;
    float ww = 960.0f, wh = 680.0f;
    if (wb->ctx && !iui_win_is_null(wb->win)) iui_win_size(wb->ctx, wb->win, &ww, &wh);
    out->dark    = tok ? tok->is_dark : true;
    out->win_w   = ww;
    out->win_h   = wh;
    out->font_px = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;

    iui_rect_t sr = iui_node_rect(wb->ctx, wb->stage_node);
    out->stage_x = click_x - sr.x;
    out->stage_y = click_y - sr.y;

    iui_node_t target = wb_resolve_semantic_target(wb, raw_target);
    if (!iui_node_is_null(target) && iui_node_is_alive(wb->ctx, target)) {
        wb_extract_node_identity(wb->ctx, target,
                                 out->target_kind, sizeof(out->target_kind),
                                 out->target_role, sizeof(out->target_role),
                                 out->target_label, sizeof(out->target_label));
        iui_rect_t r = iui_node_rect(wb->ctx, target);
        out->target_rect[0] = r.x;
        out->target_rect[1] = r.y;
        out->target_rect[2] = r.w;
        out->target_rect[3] = r.h;
        float rx = (r.w > 1.0f) ? ((click_x - r.x) / r.w) : 0.5f;
        float ry = (r.h > 1.0f) ? ((click_y - r.y) / r.h) : 0.5f;
        out->rel_x = iui_clampf(rx, 0.0f, 1.0f);
        out->rel_y = iui_clampf(ry, 0.0f, 1.0f);
    } else {
        snprintf(out->target_kind, sizeof(out->target_kind), "box");
        snprintf(out->target_role, sizeof(out->target_role), "region");
        out->target_rect[0] = sr.x;
        out->target_rect[1] = sr.y;
        out->target_rect[2] = sr.w;
        out->target_rect[3] = sr.h;
        out->rel_x = 0.5f;
        out->rel_y = 0.5f;
    }
}

static wb_comment_t *wb_find_comment(wb_host_t *wb, uint32_t id) {
    if (!wb || id == 0u) return NULL;
    for (uint32_t i = 0u; i < wb->comment_count; i++) {
        if (wb->comments[i].id == id) return &wb->comments[i];
    }
    return NULL;
}

static uint32_t wb_count_open_comments(const wb_host_t *wb) {
    if (!wb) return 0u;
    uint32_t n = 0u;
    for (uint32_t i = 0u; i < wb->comment_count; i++) {
        if (!wb->comments[i].resolved) n++;
    }
    return n;
}

static wb_comment_t *wb_append_comment_slot(wb_host_t *wb) {
    if (wb->comment_count >= wb->comment_cap) {
        uint32_t ncap = wb->comment_cap ? (wb->comment_cap * 2u) : 16u;
        wb_comment_t *nc = (wb_comment_t *)realloc(wb->comments, (size_t)ncap * sizeof(wb_comment_t));
        if (!nc) return NULL;
        wb->comments    = nc;
        wb->comment_cap = ncap;
    }
    wb_comment_t *c = &wb->comments[wb->comment_count++];
    memset(c, 0, sizeof(*c));
    return c;
}

/* ==================== RFC 8259 Comment JSON Serializer & Loader ==================== */

static void wb_append_comment_json(iui_str_buf_t *out, const wb_comment_t *c) {
    char num[256];
    snprintf(num, sizeof(num),
             "{\"id\":%u,\"resolved\":%s,\"route\":",
             c->id, c->resolved ? "true" : "false");
    iui_str_buf_append_cstr(out, num);
    wb_json_escape(out, c->route);

    snprintf(num, sizeof(num),
             ",\"dark\":%s,\"viewport\":{\"w\":%.1f,\"h\":%.1f,\"font_px\":%.1f},"
             "\"target\":{\"kind\":",
             c->dark ? "true" : "false",
             (double)c->win_w, (double)c->win_h, (double)c->font_px);
    iui_str_buf_append_cstr(out, num);
    wb_json_escape(out, c->target_kind);
    iui_str_buf_append_cstr(out, ",\"role\":");
    wb_json_escape(out, c->target_role);
    iui_str_buf_append_cstr(out, ",\"label\":");
    wb_json_escape(out, c->target_label);

    snprintf(num, sizeof(num),
             ",\"rect\":[%.1f,%.1f,%.1f,%.1f]},"
             "\"anchor\":{\"rel_x\":%.3f,\"rel_y\":%.3f,\"stage_x\":%.1f,\"stage_y\":%.1f},"
             "\"text\":",
             (double)c->target_rect[0], (double)c->target_rect[1],
             (double)c->target_rect[2], (double)c->target_rect[3],
             (double)c->rel_x, (double)c->rel_y,
             (double)c->stage_x, (double)c->stage_y);
    iui_str_buf_append_cstr(out, num);
    wb_json_escape(out, c->text);
    iui_str_buf_append_cstr(out, ",\"reply\":");
    wb_json_escape(out, c->reply);
    iui_str_buf_append_cstr(out, ",\"snapshot_path\":");
    wb_json_escape(out, c->snapshot_path);
    iui_str_buf_append_cstr(out, "}");
}

static bool wb_comments_save(const wb_host_t *wb) {
    if (!wb || !wb->comments_file[0]) return false;
    iui_str_buf_t out;
    iui_str_buf_init(&out, iui_alloc_default());

    char head[128];
    snprintf(head, sizeof(head), "{\"version\":1,\"next_id\":%u,\"comments\":[",
             wb->next_comment_id ? wb->next_comment_id : 1u);
    iui_str_buf_set_cstr(&out, head);
    for (uint32_t i = 0u; i < wb->comment_count; i++) {
        if (i > 0u) iui_str_buf_append_cstr(&out, ",");
        wb_append_comment_json(&out, &wb->comments[i]);
    }
    iui_str_buf_append_cstr(&out, "]}\n");

    char tmp_path[576];
    snprintf(tmp_path, sizeof(tmp_path), "%s.%ld.tmp", wb->comments_file, (long)getpid());
    FILE *fp = fopen(tmp_path, "wb");
    bool ok = false;
    if (fp) {
        size_t w = fwrite(iui_str_buf_cstr(&out), 1u, out.len, fp);
        ok = (w == out.len) && (fclose(fp) == 0);
        if (ok) {
            if (rename(tmp_path, wb->comments_file) != 0) {
                unlink(tmp_path);
                ok = false;
            }
        } else {
            unlink(tmp_path);
        }
    }
    if (!ok) {
        FILE *fp2 = fopen(wb->comments_file, "wb");
        if (fp2) {
            size_t w = fwrite(iui_str_buf_cstr(&out), 1u, out.len, fp2);
            ok = (w == out.len) && (fclose(fp2) == 0);
        }
    }
    iui_str_buf_free(&out);
    return ok;
}

static void wb_j_ws(const char **p) {
    while (**p == ' ' || **p == '\t' || **p == '\n' || **p == '\r') (*p)++;
}

static bool wb_j_hex4(const char **p, uint32_t *out) {
    uint32_t code = 0u;
    for (int k = 0; k < 4; k++) {
        unsigned char h = (unsigned char)**p;
        if (!isxdigit(h)) return false;
        (*p)++;
        uint32_t d = (h >= '0' && h <= '9') ? (uint32_t)(h - '0')
                   : (h >= 'a' && h <= 'f') ? (uint32_t)(h - 'a' + 10)
                   : (uint32_t)(h - 'A' + 10);
        code = (code << 4) | d;
    }
    *out = code;
    return true;
}

static size_t wb_utf8_encode(uint32_t cp, char dst[4]) {
    if (cp < 0x80u) {
        dst[0] = (char)cp;
        return 1u;
    }
    if (cp < 0x800u) {
        dst[0] = (char)(0xC0u | (cp >> 6));
        dst[1] = (char)(0x80u | (cp & 0x3Fu));
        return 2u;
    }
    if (cp < 0x10000u) {
        dst[0] = (char)(0xE0u | (cp >> 12));
        dst[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        dst[2] = (char)(0x80u | (cp & 0x3Fu));
        return 3u;
    }
    if (cp <= 0x10FFFFu) {
        dst[0] = (char)(0xF0u | (cp >> 18));
        dst[1] = (char)(0x80u | ((cp >> 12) & 0x3Fu));
        dst[2] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        dst[3] = (char)(0x80u | (cp & 0x3Fu));
        return 4u;
    }
    dst[0] = '?';
    return 1u;
}

static bool wb_j_str(const char **p, char *out, size_t cap) {
    wb_j_ws(p);
    if (**p != '"') return false;
    (*p)++;
    size_t oi = 0u;
    while (**p && **p != '"') {
        char ch = *(*p)++;
        if (ch == '\\' && **p) {
            char e = *(*p)++;
            if (e == 'n')      ch = '\n';
            else if (e == 'r') ch = '\r';
            else if (e == 't') ch = '\t';
            else if (e == 'b') ch = '\b';
            else if (e == 'f') ch = '\f';
            else if (e == 'u') {
                uint32_t cp = 0u;
                if (!wb_j_hex4(p, &cp)) return false;
                if (cp >= 0xD800u && cp <= 0xDBFFu && (*p)[0] == '\\' && (*p)[1] == 'u') {
                    const char *save = *p;
                    *p += 2;
                    uint32_t lo = 0u;
                    if (wb_j_hex4(p, &lo) && lo >= 0xDC00u && lo <= 0xDFFFu) {
                        cp = 0x10000u + (((cp - 0xD800u) << 10) | (lo - 0xDC00u));
                    } else {
                        *p = save;
                    }
                }
                char u8[4];
                size_t ulen = wb_utf8_encode(cp, u8);
                if (out && oi + ulen < cap) {
                    memcpy(out + oi, u8, ulen);
                    oi += ulen;
                }
                continue;
            } else {
                ch = e;
            }
        }
        if (out && oi + 1u < cap) out[oi++] = ch;
    }
    if (**p != '"') return false;
    (*p)++;
    if (out && cap > 0u) out[oi] = '\0';
    return true;
}

static bool wb_j_num(const char **p, double *out) {
    wb_j_ws(p);
    char *ep = NULL;
    double v = strtod(*p, &ep);
    if (ep == *p) return false;
    *p = ep;
    if (out) *out = v;
    return true;
}

static bool wb_j_bool(const char **p, bool *out) {
    wb_j_ws(p);
    if (strncmp(*p, "true", 4) == 0)  { *p += 4; if (out) *out = true; return true; }
    if (strncmp(*p, "false", 5) == 0) { *p += 5; if (out) *out = false; return true; }
    return false;
}

static bool wb_j_skip_val(const char **p, int depth) {
    if (depth > 32) return false;
    wb_j_ws(p);
    if (**p == '"') return wb_j_str(p, NULL, 0u);
    if (**p == '{') {
        (*p)++;
        wb_j_ws(p);
        if (**p == '}') { (*p)++; return true; }
        for (;;) {
            if (!wb_j_str(p, NULL, 0u)) return false;
            wb_j_ws(p);
            if (**p != ':') return false;
            (*p)++;
            if (!wb_j_skip_val(p, depth + 1)) return false;
            wb_j_ws(p);
            if (**p == '}') { (*p)++; return true; }
            if (**p != ',') return false;
            (*p)++;
        }
    }
    if (**p == '[') {
        (*p)++;
        wb_j_ws(p);
        if (**p == ']') { (*p)++; return true; }
        for (;;) {
            if (!wb_j_skip_val(p, depth + 1)) return false;
            wb_j_ws(p);
            if (**p == ']') { (*p)++; return true; }
            if (**p != ',') return false;
            (*p)++;
        }
    }
    if (strncmp(*p, "true", 4) == 0)  { *p += 4; return true; }
    if (strncmp(*p, "false", 5) == 0) { *p += 5; return true; }
    if (strncmp(*p, "null", 4) == 0)  { *p += 4; return true; }
    return wb_j_num(p, NULL);
}

static bool wb_j_parse_comment(const char **p, wb_comment_t *c) {
    memset(c, 0, sizeof(*c));
    snprintf(c->route, sizeof(c->route), "#/");
    c->rel_x = 0.5f;
    c->rel_y = 0.5f;
    wb_j_ws(p);
    if (**p != '{') return false;
    (*p)++;
    wb_j_ws(p);
    if (**p == '}') { (*p)++; return true; }
    for (;;) {
        char key[64];
        if (!wb_j_str(p, key, sizeof(key))) return false;
        wb_j_ws(p);
        if (**p != ':') return false;
        (*p)++;
        wb_j_ws(p);
        if (strcmp(key, "id") == 0) {
            double v = 0.0;
            if (!wb_j_num(p, &v)) return false;
            c->id = (v > 0.0) ? (uint32_t)v : 0u;
        } else if (strcmp(key, "resolved") == 0) {
            if (!wb_j_bool(p, &c->resolved)) return false;
        } else if (strcmp(key, "dark") == 0) {
            if (!wb_j_bool(p, &c->dark)) return false;
        } else if (strcmp(key, "route") == 0) {
            char raw_r[128];
            if (!wb_j_str(p, raw_r, sizeof(raw_r))) return false;
            wb_normalize_route(raw_r, c->route, sizeof(c->route));
        } else if (strcmp(key, "text") == 0) {
            if (!wb_j_str(p, c->text, sizeof(c->text))) return false;
        } else if (strcmp(key, "reply") == 0) {
            if (!wb_j_str(p, c->reply, sizeof(c->reply))) return false;
        } else if (strcmp(key, "snapshot_path") == 0) {
            if (!wb_j_str(p, c->snapshot_path, sizeof(c->snapshot_path))) return false;
        } else if (strcmp(key, "viewport") == 0 && **p == '{') {
            (*p)++;
            wb_j_ws(p);
            while (**p && **p != '}') {
                char vk[32];
                if (!wb_j_str(p, vk, sizeof(vk))) return false;
                wb_j_ws(p);
                if (**p != ':') return false;
                (*p)++;
                double dv = 0.0;
                if (strcmp(vk, "w") == 0 && wb_j_num(p, &dv))           c->win_w = (float)dv;
                else if (strcmp(vk, "h") == 0 && wb_j_num(p, &dv))      c->win_h = (float)dv;
                else if (strcmp(vk, "font_px") == 0 && wb_j_num(p, &dv)) c->font_px = (float)dv;
                else if (!wb_j_skip_val(p, 1)) return false;
                wb_j_ws(p);
                if (**p == ',') (*p)++;
            }
            if (**p != '}') return false;
            (*p)++;
        } else if (strcmp(key, "anchor") == 0 && **p == '{') {
            (*p)++;
            wb_j_ws(p);
            while (**p && **p != '}') {
                char ak[32];
                if (!wb_j_str(p, ak, sizeof(ak))) return false;
                wb_j_ws(p);
                if (**p != ':') return false;
                (*p)++;
                double dv = 0.0;
                if (strcmp(ak, "rel_x") == 0 && wb_j_num(p, &dv))        c->rel_x = (float)dv;
                else if (strcmp(ak, "rel_y") == 0 && wb_j_num(p, &dv))   c->rel_y = (float)dv;
                else if (strcmp(ak, "stage_x") == 0 && wb_j_num(p, &dv)) c->stage_x = (float)dv;
                else if (strcmp(ak, "stage_y") == 0 && wb_j_num(p, &dv)) c->stage_y = (float)dv;
                else if (!wb_j_skip_val(p, 1)) return false;
                wb_j_ws(p);
                if (**p == ',') (*p)++;
            }
            if (**p != '}') return false;
            (*p)++;
        } else if (strcmp(key, "target") == 0 && **p == '{') {
            (*p)++;
            wb_j_ws(p);
            while (**p && **p != '}') {
                char tk[32];
                if (!wb_j_str(p, tk, sizeof(tk))) return false;
                wb_j_ws(p);
                if (**p != ':') return false;
                (*p)++;
                wb_j_ws(p);
                if (strcmp(tk, "kind") == 0) {
                    if (!wb_j_str(p, c->target_kind, sizeof(c->target_kind))) return false;
                } else if (strcmp(tk, "role") == 0) {
                    if (!wb_j_str(p, c->target_role, sizeof(c->target_role))) return false;
                } else if (strcmp(tk, "label") == 0) {
                    if (!wb_j_str(p, c->target_label, sizeof(c->target_label))) return false;
                } else if (strcmp(tk, "rect") == 0 && **p == '[') {
                    (*p)++;
                    for (int ri = 0; ri < 4; ri++) {
                        double rv = 0.0;
                        if (!wb_j_num(p, &rv)) return false;
                        c->target_rect[ri] = (float)rv;
                        wb_j_ws(p);
                        if (ri < 3 && **p == ',') (*p)++;
                    }
                    wb_j_ws(p);
                    if (**p != ']') return false;
                    (*p)++;
                } else if (!wb_j_skip_val(p, 1)) return false;
                wb_j_ws(p);
                if (**p == ',') (*p)++;
            }
            if (**p != '}') return false;
            (*p)++;
        } else {
            if (!wb_j_skip_val(p, 1)) return false;
        }
        wb_j_ws(p);
        if (**p == '}') { (*p)++; return true; }
        if (**p != ',') return false;
        (*p)++;
    }
}

static void wb_comments_load(wb_host_t *wb) {
    if (!wb || !wb->comments_file[0]) return;
    FILE *fp = fopen(wb->comments_file, "rb");
    if (!fp) return;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return; }
    long sz = ftell(fp);
    if (sz <= 0 || sz > 8L * 1024L * 1024L) { fclose(fp); return; }
    rewind(fp);
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return; }
    size_t nr = fread(buf, 1u, (size_t)sz, fp);
    fclose(fp);
    buf[nr] = '\0';

    wb->comment_count = 0u;
    uint32_t max_id = 0u;
    uint32_t file_next_id = 1u;

    const char *p = buf;
    wb_j_ws(&p);
    if (*p == '{') {
        p++;
        wb_j_ws(&p);
        while (*p && *p != '}') {
            char key[64];
            if (!wb_j_str(&p, key, sizeof(key))) break;
            wb_j_ws(&p);
            if (*p != ':') break;
            p++;
            wb_j_ws(&p);
            if (strcmp(key, "next_id") == 0) {
                double dv = 1.0;
                if (wb_j_num(&p, &dv) && dv >= 1.0) file_next_id = (uint32_t)dv;
            } else if (strcmp(key, "comments") == 0 && *p == '[') {
                p++;
                wb_j_ws(&p);
                while (*p && *p != ']') {
                    wb_comment_t tmp;
                    if (!wb_j_parse_comment(&p, &tmp)) break;
                    if (tmp.id == 0u) tmp.id = ++max_id;
                    if (tmp.id > max_id) max_id = tmp.id;
                    wb_comment_t *slot = wb_append_comment_slot(wb);
                    if (slot) *slot = tmp;
                    wb_j_ws(&p);
                    if (*p == ',') p++;
                    wb_j_ws(&p);
                }
                if (*p == ']') p++;
            } else {
                if (!wb_j_skip_val(&p, 1)) break;
            }
            wb_j_ws(&p);
            if (*p == ',') p++;
            wb_j_ws(&p);
        }
    }
    free(buf);
    wb->next_comment_id = (file_next_id > max_id + 1u) ? file_next_id : (max_id + 1u);
}

/* ==================== Smart Pin Re-Anchoring & Overlay Positioning ==================== */

static void wb_scroll_watch_noop(iui_ev_t *ev, void *ud) {
    (void)ev; (void)ud;
}

/*
 * Attach a scope-owned IUI_EV_SCROLL observer to every scrollable ancestor of a
 * pinned element (owned by wb->pins_scope so it auto-cleans on rebuild/route change).
 * iui_scroll_apply_offset() only dispatches IUI_EV_SCROLL when ev_head != INVALID,
 * so this guarantees live scroll capture on wb->stage_node fires for every scroll
 * container (wheel, smooth-scroll, scrollbar drag, keyboard, and ctl scroll).
 */
static void wb_watch_pin_scroll_ancestors(wb_host_t *wb, iui_node_t anchor) {
    if (!wb || !wb->ctx || iui_node_is_null(anchor) || iui_scope_is_null(wb->pins_scope)) return;
    iui_node_t cur = iui_node_parent(wb->ctx, anchor);
    for (int depth = 0; depth < 256 && !iui_node_is_null(cur); depth++) {
        if (!iui_node_is_alive(wb->ctx, cur)) break;
        const iui_layout_in_t *li = iui_node_get_layout(wb->ctx, cur);
        if (li && (li->scroll_x || li->scroll_y)) {
            bool seen = false;
            for (uint32_t i = 0u; i < wb->scroll_watch_count; i++) {
                if (iui_node_eq(wb->scroll_watch_nodes[i], cur)) { seen = true; break; }
            }
            if (!seen && wb->scroll_watch_count < 32u) {
                wb->scroll_watch_nodes[wb->scroll_watch_count++] = cur;
                iui_scope_push(wb->ctx, wb->pins_scope);
                (void)iui_node_on(wb->ctx, cur, IUI_EV_SCROLL, false, wb_scroll_watch_noop, wb);
                iui_scope_pop(wb->ctx);
            }
        }
        if (iui_node_eq(cur, wb->stage_node)) break;
        cur = iui_node_parent(wb->ctx, cur);
    }
}

static bool wb_node_chain_is_visible(const iui_ctx_t *ctx, iui_node_t node, iui_node_t stage_node) {
    if (!ctx || iui_node_is_null(node) || iui_node_is_null(stage_node)) return false;
    iui_node_t cur = node;
    for (int depth = 0; depth < 256 && !iui_node_is_null(cur); depth++) {
        if (!iui_node_is_alive(ctx, cur)) return false;
        const iui_layout_in_t *li = iui_node_get_layout(ctx, cur);
        if (li && li->display == IUI_DISPLAY_NONE) return false;
        const iui_style_t *st = iui_node_get_style(ctx, cur);
        if (st && st->opacity <= 0.01f) return false;
        if (iui_node_eq(cur, stage_node)) return true;
        cur = iui_node_parent(ctx, cur);
    }
    return false;
}

/*
 * Compute an element's true screen rect (iui_layout_out_t.rect is already shifted
 * in-place by iui_scroll_apply_offset / iui_shift_subtree) and its true visible clip
 * box intersected with stage_node, lo->clip_rect, and every intermediate scrolling /
 * clipping ancestor up to stage_node (which excludes sibling sticky headers).
 */
static bool wb_node_visible_clip_rect(const iui_ctx_t *ctx, iui_node_t node, iui_node_t stage_node,
                                      iui_rect_t *out_rect, iui_rect_t *out_clip) {
    if (!ctx || iui_node_is_null(node) || iui_node_is_null(stage_node)) return false;
    if (!iui_node_is_alive(ctx, node) || !iui_node_is_alive(ctx, stage_node)) return false;

    iui_rect_t sr = iui_node_rect(ctx, stage_node);
    if (sr.w <= 1.0f || sr.h <= 1.0f) return false;

    const iui_layout_out_t *nlo = iui_node_get_rect_out(ctx, node);
    if (!nlo) return false;
    iui_rect_t nr = nlo->rect;
    if (nr.w <= 1.0f || nr.h <= 1.0f) return false;

    const iui_layout_in_t *nli = iui_node_get_layout(ctx, node);
    if (nli && nli->display == IUI_DISPLAY_NONE) return false;
    const iui_style_t *nst = iui_node_get_style(ctx, node);
    if (nst && nst->opacity <= 0.01f) return false;

    iui_rect_t clip_r = iui_rect_intersect(sr, nlo->clip_rect);
    bool reached_stage = iui_node_eq(node, stage_node);

    if (!reached_stage) {
        iui_node_t cur = iui_node_parent(ctx, node);
        for (int depth = 0; depth < 256 && !iui_node_is_null(cur); depth++) {
            if (!iui_node_is_alive(ctx, cur)) return false;
            const iui_layout_in_t *ali = iui_node_get_layout(ctx, cur);
            if (ali && ali->display == IUI_DISPLAY_NONE) return false;
            const iui_style_t *ast = iui_node_get_style(ctx, cur);
            if (ast && ast->opacity <= 0.01f) return false;
            iui_rect_t ar = iui_node_rect(ctx, cur);
            if (ar.w <= 0.5f || ar.h <= 0.5f) return false;
            if (iui_node_eq(cur, stage_node)) {
                clip_r = iui_rect_intersect(clip_r, ar);
                reached_stage = true;
                break;
            }
            if (ali && (ali->clip_overflow || ali->scroll_x || ali->scroll_y)) {
                clip_r = iui_rect_intersect(clip_r, ar);
            }
            cur = iui_node_parent(ctx, cur);
        }
    }

    if (!reached_stage || clip_r.w <= 1.0f || clip_r.h <= 1.0f) return false;
    if (out_rect) *out_rect = nr;
    if (out_clip) *out_clip = clip_r;
    return true;
}

static void wb_find_anchor_walk(const iui_ctx_t *ctx, iui_node_t node, int depth,
                                const wb_comment_t *c,
                                iui_node_t *best_node, int *best_score, float *best_dist,
                                uint32_t *laid_out_seen) {
    if (iui_node_is_null(node) || !iui_node_is_alive(ctx, node)) return;
    const iui_layout_in_t *li = iui_node_get_layout(ctx, node);
    if (li && li->display == IUI_DISPLAY_NONE) return;
    const iui_style_t *st = iui_node_get_style(ctx, node);
    if (st && st->opacity <= 0.01f) return;

    iui_rect_t r = iui_node_rect(ctx, node);
    if (depth > 0 && r.w > 1.0f && r.h > 1.0f) {
        if (laid_out_seen) (*laid_out_seen)++;
        if (c->target_label[0]) {
            char kind[24], role[32], label[128];
            wb_extract_node_identity(ctx, node, kind, sizeof(kind), role, sizeof(role), label, sizeof(label));
            if (label[0] && strcmp(label, c->target_label) == 0) {
                int score = 150;
                if (strcmp(role, c->target_role) == 0) score += 70;
                if (strcmp(kind, c->target_kind) == 0) score += 80;
                float cx = r.x + r.w * 0.5f;
                float cy = r.y + r.h * 0.5f;
                float sx = c->target_rect[0] + c->target_rect[2] * 0.5f;
                float sy = c->target_rect[1] + c->target_rect[3] * 0.5f;
                float dist = hypotf(cx - sx, cy - sy);
                if (score > *best_score || (score == *best_score && dist < *best_dist)) {
                    *best_score = score;
                    *best_dist  = dist;
                    *best_node  = node;
                }
            }
        }
    }

    for (iui_node_t ch = iui_node_first_child(ctx, node);
         !iui_node_is_null(ch);
         ch = iui_node_next_sibling(ctx, ch)) {
        wb_find_anchor_walk(ctx, ch, depth + 1, c, best_node, best_score, best_dist, laid_out_seen);
    }
}

static bool wb_compute_pin_screen_pos(const wb_host_t *wb, const wb_comment_t *c,
                                      iui_node_t *anchor_io, bool *resolved_io,
                                      uint32_t *resolve_gen_io,
                                      float *out_x, float *out_y) {
    if (!wb || !wb->ctx || !c || !iui_node_is_alive(wb->ctx, wb->stage_node)) return false;
    iui_rect_t sr = iui_node_rect(wb->ctx, wb->stage_node);
    if (sr.w <= 1.0f || sr.h <= 1.0f) return false;

    iui_rect_t clip_r = sr;
    float ax = sr.x + c->stage_x;
    float ay = sr.y + c->stage_y;

    if (c->target_label[0]) {
        iui_node_t anchor = IUI_NODE_NULL;
        bool need_resolve = true;
        if (anchor_io && resolved_io && *resolved_io) {
            if (!iui_node_is_null(*anchor_io)) {
                bool valid = wb_node_chain_is_visible(wb->ctx, *anchor_io, wb->stage_node);
                if (valid) {
                    iui_rect_t ar = iui_node_rect(wb->ctx, *anchor_io);
                    if (ar.w <= 1.0f || ar.h <= 1.0f) valid = false;
                }
                if (valid) {
                    char kind[24], role[32], label[128];
                    wb_extract_node_identity(wb->ctx, *anchor_io,
                                             kind, sizeof(kind), role, sizeof(role),
                                             label, sizeof(label));
                    if (strcmp(label, c->target_label) != 0) valid = false;
                }
                if (valid) {
                    anchor       = *anchor_io;
                    need_resolve = false;
                } else {
                    /* Cached handle died, hid, detached, or changed label: invalidate & re-resolve once */
                    *anchor_io   = IUI_NODE_NULL;
                    *resolved_io = false;
                    need_resolve = true;
                }
            } else if (resolve_gen_io && *resolve_gen_io == wb->tree_change_gen) {
                /* Already searched this exact scene-graph generation; avoid per-frame walk */
                need_resolve = false;
            }
        }
        if (need_resolve) {
            iui_node_t best = IUI_NODE_NULL;
            int best_score = 0;
            float best_dist = 1e9f;
            uint32_t laid_out_seen = 0u;
            wb_find_anchor_walk(wb->ctx, wb->stage_node, 0, c, &best, &best_score, &best_dist, &laid_out_seen);
            if (!iui_node_is_null(best) && best_score >= 150) {
                anchor = best;
            }
            if (anchor_io && resolved_io) {
                *anchor_io   = anchor;
                /* Never poison negative cache before newly mounted children have been laid out */
                *resolved_io = (!iui_node_is_null(anchor) || laid_out_seen > 0u);
                if (resolve_gen_io) *resolve_gen_io = wb->tree_change_gen;
            }
        }
        /* Zero orphan pins: if a labeled target isn't currently mounted, hide the canvas pin */
        if (iui_node_is_null(anchor)) return false;

        iui_rect_t nr, vis_clip;
        if (!wb_node_visible_clip_rect(wb->ctx, anchor, wb->stage_node, &nr, &vis_clip)) {
            return false;
        }
        clip_r = vis_clip;
        ax = nr.x + c->rel_x * nr.w;
        ay = nr.y + c->rel_y * nr.h;
    }

    /* Hide cleanly when anchor point scrolls outside visible ancestor clip box (zero edge-sticking) */
    if (ax < clip_r.x - 2.0f || ax > clip_r.x + clip_r.w + 2.0f ||
        ay < clip_r.y - 2.0f || ay > clip_r.y + clip_r.h + 2.0f) {
        return false;
    }

    const iui_tokens_t *tok = iui_ctx_tokens(wb->ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float pw = fmaxf(28.0f, rem * 2.05f);
    float ph = fmaxf(26.0f, rem * 1.85f);
    *out_x = ax - pw * 0.5f;
    *out_y = ay - ph * 0.5f;
    return true;
}

static float wb_toolbar_bottom_y(const wb_host_t *wb) {
    if (!wb || !wb->ctx || !iui_node_is_alive(wb->ctx, wb->toolbar_node)) return 8.0f;
    iui_rect_t tr = iui_node_rect(wb->ctx, wb->toolbar_node);
    return (tr.h > 1.0f) ? (tr.y + tr.h + 8.0f) : 8.0f;
}

static void wb_position_floating_card(wb_host_t *wb, iui_node_t card,
                                      float anchor_x, float anchor_y,
                                      float card_w, float est_h) {
    if (!wb || !wb->ctx || !iui_node_is_alive(wb->ctx, card)) return;
    float ww = 960.0f, wh = 680.0f;
    iui_win_size(wb->ctx, wb->win, &ww, &wh);
    const iui_tokens_t *tok = iui_ctx_tokens(wb->ctx);
    float rem   = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float min_y = wb_toolbar_bottom_y(wb);
    float pad   = 10.0f;
    float cw    = fminf(card_w, fmaxf(200.0f, ww - pad * 2.0f));
    float max_h = fmaxf(rem * 9.0f, wh - min_y - pad);
    if (est_h > max_h) est_h = max_h;

    float cx = anchor_x + 20.0f;
    if (cx + cw > ww - pad) cx = anchor_x - cw - 20.0f;
    cx = iui_clampf(cx, pad, fmaxf(pad, ww - cw - pad));

    float cy = anchor_y - 16.0f;
    cy = iui_clampf(cy, min_y, fmaxf(min_y, wh - est_h - pad));

    iui_layout_in_t li = *iui_node_get_layout(wb->ctx, card);
    li.display       = IUI_DISPLAY_FLEX;
    li.pos           = IUI_POS_ABSOLUTE;
    li.inset_x       = iui_px(cx);
    li.inset_y       = iui_px(cy);
    li.width         = iui_px(cw);
    li.max_h         = iui_px(max_h);
    li.scroll_y      = true;
    li.clip_overflow = true;
    li.auto_gutter   = true;
    iui_node_set_layout(wb->ctx, card, &li);
}

static void wb_comments_update_pins_badge(wb_host_t *wb) {
    if (!wb || !wb->ctx) return;
    uint32_t open_n = wb_count_open_comments(wb);
    char lbl[48];
    snprintf(lbl, sizeof(lbl), "Pins (%u)", open_n);
    iui_sig_set_str(wb->ctx, wb->pins_label_sig, lbl);

    if (!iui_node_is_alive(wb->ctx, wb->pins_btn)) return;
    iui_a11y_set_states(wb->ctx, wb->pins_btn, IUI_A11Y_STATE_PRESSED, wb->drawer_open);
    char albl[96];
    snprintf(albl, sizeof(albl), "Review comments list (%u open, %u total)", open_n, wb->comment_count);
    iui_a11y_set_label(wb->ctx, wb->pins_btn, albl);

    iui_style_t bst = *iui_node_get_style(wb->ctx, wb->pins_btn);
    bst.bg_kind    = IUI_BG_SOLID;
    bst.bg_tok     = wb->drawer_open ? IUI_TOK_SURFACE_TINTED : IUI_TOK_SURFACE_ELEVATED;
    bst.border_tok = wb->drawer_open ? IUI_TOK_ACCENT_FG : IUI_TOK_NONE;
    bst.border_w   = wb->drawer_open ? 1.0f : 0.0f;
    iui_node_set_style(wb->ctx, wb->pins_btn, &bst);

    iui_color_tok_t fg = (wb->drawer_open || open_n > 0u) ? IUI_TOK_ACCENT_FG : IUI_TOK_FG_PRIMARY;
    for (iui_node_t ch = iui_node_first_child(wb->ctx, wb->pins_btn);
         !iui_node_is_null(ch);
         ch = iui_node_next_sibling(wb->ctx, ch)) {
        iui_node_set_fg_tok(wb->ctx, ch, fg);
    }
}

static void wb_sync_comment_btn_visual(iui_ctx_t *ctx, wb_host_t *wb) {
    if (!ctx || !wb) return;
    bool on = wb->comment_mode;
    iui_sig_set_str(ctx, wb->comment_label_sig, on ? "Commenting" : "Comment");
    if (iui_node_is_alive(ctx, wb->comment_btn)) {
        iui_a11y_set_states(ctx, wb->comment_btn, IUI_A11Y_STATE_PRESSED, on);
        iui_a11y_set_label(ctx, wb->comment_btn,
                           on ? "Commenting — click an element to drop a pin, or press Escape to exit"
                              : "Comment (Ctrl+Shift+C)");

        iui_style_t bst = *iui_node_get_style(ctx, wb->comment_btn);
        bst.bg_kind    = IUI_BG_SOLID;
        bst.bg_tok     = on ? IUI_TOK_WARNING_BG : IUI_TOK_SURFACE_ELEVATED;
        bst.border_tok = IUI_TOK_NONE;
        bst.border_w   = 0.0f;
        iui_node_set_style(ctx, wb->comment_btn, &bst);

        iui_color_tok_t fg = on ? IUI_TOK_WARNING_ON : IUI_TOK_FG_PRIMARY;
        for (iui_node_t ch = iui_node_first_child(ctx, wb->comment_btn);
             !iui_node_is_null(ch);
             ch = iui_node_next_sibling(ctx, ch)) {
            iui_node_set_fg_tok(ctx, ch, fg);
        }
    }

    if (iui_node_is_alive(ctx, wb->comment_hl_box)) {
        const iui_tokens_t *tok = iui_ctx_tokens(ctx);
        iui_style_t hst = *iui_node_get_style(ctx, wb->comment_hl_box);
        hst.bg_kind    = IUI_BG_SOLID;
        hst.bg_tok     = IUI_TOK_NONE;
        hst.bg_color   = tok ? iui_rgba_a(tok->warning_fg, 0.14f) : hst.bg_color;
        hst.border_tok = IUI_TOK_WARNING_FG;
        hst.border_w   = 2.0f;
        iui_node_set_style(ctx, wb->comment_hl_box, &hst);
    }
    wb_comments_update_pins_badge(wb);
}

static void wb_hide_comment_hover(wb_host_t *wb) {
    if (!wb || !wb->ctx) return;
    wb->comment_hovered = IUI_NODE_NULL;
    if (iui_node_is_alive(wb->ctx, wb->comment_hl_box)) {
        iui_node_set_display(wb->ctx, wb->comment_hl_box, IUI_DISPLAY_NONE);
    }
    if (iui_node_is_alive(wb->ctx, wb->comment_hl_tag)) {
        iui_node_set_display(wb->ctx, wb->comment_hl_tag, IUI_DISPLAY_NONE);
    }
}

static void wb_update_comment_hover(wb_host_t *wb, iui_node_t raw_target) {
    if (!wb || !wb->ctx || !wb->comment_mode || wb->composer_open) {
        wb_hide_comment_hover(wb);
        return;
    }
    if (iui_node_is_null(raw_target) ||
        !wb_node_is_descendant(wb->ctx, raw_target, wb->stage_node) ||
        wb_node_is_descendant(wb->ctx, raw_target, wb->toolbar_node) ||
        wb_node_is_descendant(wb->ctx, raw_target, wb->comment_overlay)) {
        wb_hide_comment_hover(wb);
        return;
    }

    iui_node_t target = wb_resolve_semantic_target(wb, raw_target);
    if (!iui_node_is_alive(wb->ctx, target)) {
        wb_hide_comment_hover(wb);
        return;
    }

    iui_rect_t tr, clip_r;
    if (!wb_node_visible_clip_rect(wb->ctx, target, wb->stage_node, &tr, &clip_r)) {
        wb_hide_comment_hover(wb);
        return;
    }
    iui_rect_t vis = iui_rect_intersect(tr, clip_r);
    if (vis.w <= 1.0f || vis.h <= 1.0f) {
        wb_hide_comment_hover(wb);
        return;
    }
    wb->comment_hovered = target;

    if (iui_node_is_alive(wb->ctx, wb->comment_hl_box)) {
        iui_layout_in_t li = *iui_node_get_layout(wb->ctx, wb->comment_hl_box);
        li.display = IUI_DISPLAY_FLEX;
        li.pos     = IUI_POS_ABSOLUTE;
        li.inset_x = iui_px(vis.x);
        li.inset_y = iui_px(vis.y);
        li.width   = iui_px(fmaxf(2.0f, vis.w));
        li.height  = iui_px(fmaxf(2.0f, vis.h));
        iui_node_set_layout(wb->ctx, wb->comment_hl_box, &li);
    }

    if (iui_node_is_alive(wb->ctx, wb->comment_hl_tag) &&
        iui_node_is_alive(wb->ctx, wb->comment_hl_tag_txt)) {
        char kind[24], role[32], label[128], tag_buf[180];
        wb_extract_node_identity(wb->ctx, target, kind, sizeof(kind), role, sizeof(role), label, sizeof(label));
        wb_format_target_header(kind, role, label, tr.w, tr.h, tag_buf, sizeof(tag_buf));
        iui_node_set_text(wb->ctx, wb->comment_hl_tag_txt, tag_buf);

        float ww = 960.0f, wh = 680.0f;
        iui_win_size(wb->ctx, wb->win, &ww, &wh);
        const iui_tokens_t *tok = iui_ctx_tokens(wb->ctx);
        float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
        float tag_h = fmaxf(24.0f, rem * 1.75f);
        float max_tag_w = fmaxf(100.0f, ww - 16.0f);
        float min_y = wb_toolbar_bottom_y(wb);
        float ty = vis.y - tag_h - 4.0f;
        if (ty < min_y) {
            ty = (vis.y + vis.h + 4.0f + tag_h <= wh - 4.0f)
               ? (vis.y + vis.h + 4.0f)
               : fmaxf(min_y, vis.y + 4.0f);
        }
        ty = iui_clampf(ty, min_y, fmaxf(min_y, wh - tag_h - 4.0f));
        float tx = iui_clampf(vis.x, 6.0f, fmaxf(6.0f, ww - fminf(max_tag_w, rem * 22.0f) - 6.0f));

        iui_layout_in_t tli = *iui_node_get_layout(wb->ctx, wb->comment_hl_tag);
        tli.display = IUI_DISPLAY_FLEX;
        tli.pos     = IUI_POS_ABSOLUTE;
        tli.inset_x = iui_px(tx);
        tli.inset_y = iui_px(ty);
        tli.max_w   = iui_px(max_tag_w);
        iui_node_set_layout(wb->ctx, wb->comment_hl_tag, &tli);
    }
}

static bool wb_comment_pointer_intercept(const iui_ctx_t *ctx, iui_node_t target,
                                         iui_cursor_t *out_cursor, void *ud) {
    const wb_host_t *wb = (const wb_host_t *)ud;
    if (!ctx || !wb || !wb->comment_mode || iui_node_is_null(target)) return false;
    if (wb_node_is_descendant(ctx, target, wb->toolbar_node)) return false;
    if (wb_node_is_descendant(ctx, target, wb->comment_overlay)) return false;
    if (!wb_node_is_descendant(ctx, target, wb->stage_node)) return false;
    if (out_cursor) *out_cursor = IUI_CURSOR_CROSSHAIR;
    return true;
}

static void wb_set_comment_mode(wb_host_t *wb, bool enabled) {
    if (!wb || !wb->ctx) return;
    if (enabled && wb->inspector && iui_inspector_is_enabled(wb->inspector)) {
        iui_inspector_set_enabled(wb->inspector, false);
    }
    wb->comment_mode = enabled;
    if (!enabled) {
        wb_hide_comment_hover(wb);
        wb_comments_close_composer(wb);
    } else {
        wb_comments_close_thread(wb);
        wb_comments_set_drawer_open(wb, false);
    }
    iui_sig_set_bool(wb->ctx, wb->comment_mode_sig, enabled);
    wb_sync_comment_btn_visual(wb->ctx, wb);
}

static void wb_comments_close_composer(wb_host_t *wb) {
    if (!wb || !wb->ctx) return;
    wb->composer_open = false;
    if (iui_node_is_alive(wb->ctx, wb->composer_box)) {
        iui_node_set_display(wb->ctx, wb->composer_box, IUI_DISPLAY_NONE);
    }
    if (iui_node_is_alive(wb->ctx, wb->draft_pin)) {
        iui_node_set_display(wb->ctx, wb->draft_pin, IUI_DISPLAY_NONE);
    }
    if (iui_node_eq(iui_focus_get(wb->ctx), wb->composer_tf)) {
        iui_focus_clear(wb->ctx);
    }
}

static void wb_comments_open_composer(wb_host_t *wb, iui_node_t raw_target, float x, float y) {
    if (!wb || !wb->ctx || !iui_node_is_alive(wb->ctx, wb->composer_box)) return;
    wb_comments_close_thread(wb);
    wb_comments_set_drawer_open(wb, false);
    wb_hide_comment_hover(wb);

    wb_capture_target_meta(wb, raw_target, x, y, &wb->draft_meta);
    wb->draft_click_x = x;
    wb->draft_click_y = y;
    wb->composer_open = true;

    char hdr[192];
    wb_format_target_header(wb->draft_meta.target_kind, wb->draft_meta.target_role,
                            wb->draft_meta.target_label,
                            wb->draft_meta.target_rect[2], wb->draft_meta.target_rect[3],
                            hdr, sizeof(hdr));
    iui_sig_set_str(wb->ctx, wb->composer_ctx_sig, hdr);

    if (iui_doc_is_alive(wb->ctx, wb->composer_doc)) {
        iui_doc_set_text(wb->ctx, wb->composer_doc, "", 0u);
        iui_doc_set_cursor(wb->ctx, wb->composer_doc, 0u, false);
    }

    const iui_tokens_t *tok = iui_ctx_tokens(wb->ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;

    /* Show subtle draft highlight on the target element and a draft pin at click point */
    iui_node_t sem_target = wb_resolve_semantic_target(wb, raw_target);
    iui_rect_t dr = { wb->draft_meta.target_rect[0], wb->draft_meta.target_rect[1],
                      wb->draft_meta.target_rect[2], wb->draft_meta.target_rect[3] };
    iui_rect_t clip_r = iui_node_rect(wb->ctx, wb->stage_node);
    if (!iui_node_is_null(sem_target)) {
        iui_rect_t sr_rect, sr_clip;
        if (wb_node_visible_clip_rect(wb->ctx, sem_target, wb->stage_node, &sr_rect, &sr_clip)) {
            dr     = sr_rect;
            clip_r = sr_clip;
        }
    }
    iui_rect_t vis = iui_rect_intersect(dr, clip_r);
    if (vis.w > 1.0f && vis.h > 1.0f && iui_node_is_alive(wb->ctx, wb->comment_hl_box)) {
        iui_layout_in_t hli = *iui_node_get_layout(wb->ctx, wb->comment_hl_box);
        hli.display = IUI_DISPLAY_FLEX;
        hli.pos     = IUI_POS_ABSOLUTE;
        hli.inset_x = iui_px(vis.x);
        hli.inset_y = iui_px(vis.y);
        hli.width   = iui_px(fmaxf(2.0f, vis.w));
        hli.height  = iui_px(fmaxf(2.0f, vis.h));
        iui_node_set_layout(wb->ctx, wb->comment_hl_box, &hli);
    }

    if (iui_node_is_alive(wb->ctx, wb->draft_pin)) {
        float dp_sz = fmaxf(26.0f, rem * 1.9f);
        float dx = x - dp_sz * 0.5f;
        float dy = y - dp_sz * 0.5f;
        iui_layout_in_t pli = *iui_node_get_layout(wb->ctx, wb->draft_pin);
        pli.display = IUI_DISPLAY_FLEX;
        pli.pos     = IUI_POS_ABSOLUTE;
        pli.inset_x = iui_px(dx);
        pli.inset_y = iui_px(dy);
        iui_node_set_layout(wb->ctx, wb->draft_pin, &pli);
    }

    wb_position_floating_card(wb, wb->composer_box, x, y, rem * 25.0f, rem * 14.5f);
    if (iui_node_is_alive(wb->ctx, wb->composer_tf)) {
        iui_focus_set(wb->ctx, wb->composer_tf);
    }
}

static wb_comment_t *wb_create_comment_from_meta(wb_host_t *wb, const wb_comment_t *meta, const char *text) {
    if (!wb || !meta || !text) return NULL;
    char trimmed[512];
    while (*text && isspace((unsigned char)*text)) text++;
    snprintf(trimmed, sizeof(trimmed), "%s", text);
    size_t tlen = strlen(trimmed);
    while (tlen > 0u && isspace((unsigned char)trimmed[tlen - 1u])) trimmed[--tlen] = '\0';
    if (tlen == 0u) return NULL;

    wb_comment_t *slot = wb_append_comment_slot(wb);
    if (!slot) return NULL;
    *slot = *meta;
    if (wb->next_comment_id == 0u) wb->next_comment_id = 1u;
    slot->id       = wb->next_comment_id++;
    slot->resolved = false;
    slot->reply[0] = '\0';
    snprintf(slot->text, sizeof(slot->text), "%s", trimmed);

    (void)wb_comments_save(wb);
    wb_comments_rebuild_pins(wb);
    wb_comments_update_pins_badge(wb);
    if (wb->drawer_open) wb_comments_rebuild_drawer(wb);
    return slot;
}

static void wb_composer_commit(wb_host_t *wb) {
    if (!wb || !wb->ctx || !wb->composer_open) return;
    iui_str_buf_t tb;
    iui_str_buf_init(&tb, iui_alloc_default());
    (void)iui_doc_get_text(wb->ctx, wb->composer_doc, &tb);
    const char *raw = iui_str_buf_cstr(&tb);
    wb_comment_t *added = wb_create_comment_from_meta(wb, &wb->draft_meta, raw);
    iui_str_buf_free(&tb);
    if (added) {
        wb_comments_close_composer(wb);
        wb_hide_comment_hover(wb);
    }
}

static void wb_composer_on_submit(iui_ctx_t *ctx, iui_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    wb_composer_commit((wb_host_t *)ud);
}

static void wb_composer_on_post_btn(iui_ev_t *ev, void *ud) {
    (void)ev;
    wb_composer_commit((wb_host_t *)ud);
}

static void wb_composer_on_cancel_btn(iui_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    wb_comments_close_composer(wb);
    wb_hide_comment_hover(wb);
}

static void wb_navigate_to_route(wb_host_t *wb, const char *route) {
    if (!wb || !wb->ctx || !route) return;
    char norm[128];
    wb_normalize_route(route, norm, sizeof(norm));
    if (!iui_win_is_null(wb->win)) {
        iui_win_set_route(wb->ctx, wb->win, norm, NULL);
    }
    snprintf(wb->last_route, sizeof(wb->last_route), "%s", norm);
    if (wb->mod && wb->mod->on_route) {
        wb->mod->on_route(wb->ctx, norm, wb->mod_state);
    }
    wb->tree_change_gen++;
    wb->pins_need_sync_frames = 2u;
    if (!iui_win_is_null(wb->win) && !wb->in_layout_cb) {
        iui_frame_begin(wb->ctx);
        iui_layout_solve(wb->ctx, wb->win);
        iui_frame_end(wb->ctx);
    }
    wb_comments_rebuild_pins(wb);
    wb_schedule_pin_sync(wb, true, true, 0u);
}

static void wb_comment_toggle_resolve_by_id(wb_host_t *wb, uint32_t id, bool resolved, const char *reply_or_null) {
    wb_comment_t *c = wb_find_comment(wb, id);
    if (!c) return;
    c->resolved = resolved;
    if (reply_or_null) {
        snprintf(c->reply, sizeof(c->reply), "%s", reply_or_null);
    }
    (void)wb_comments_save(wb);
    wb_comments_rebuild_pins(wb);
    wb_comments_update_pins_badge(wb);
    if (wb->active_thread_id == id) {
        if (resolved && !wb->show_resolved) wb_comments_close_thread(wb);
        else wb_comments_open_thread(wb, id);
    }
    if (wb->drawer_open) wb_comments_rebuild_drawer(wb);
}

static bool wb_comment_delete_by_id(wb_host_t *wb, uint32_t id) {
    if (!wb) return false;
    for (uint32_t i = 0u; i < wb->comment_count; i++) {
        if (wb->comments[i].id == id) {
            if (i + 1u < wb->comment_count) {
                memmove(&wb->comments[i], &wb->comments[i + 1u],
                        (size_t)(wb->comment_count - i - 1u) * sizeof(wb_comment_t));
            }
            wb->comment_count--;
            if (wb->active_thread_id == id) wb_comments_close_thread(wb);
            (void)wb_comments_save(wb);
            wb_comments_rebuild_pins(wb);
            wb_comments_update_pins_badge(wb);
            if (wb->drawer_open) wb_comments_rebuild_drawer(wb);
            return true;
        }
    }
    return false;
}

static void wb_on_pin_click(iui_ev_t *ev, void *ud) {
    (void)ev;
    wb_comment_cb_ud_t *cu = (wb_comment_cb_ud_t *)ud;
    if (!cu || !cu->wb) return;
    if (cu->wb->active_thread_id == cu->comment_id) {
        wb_comments_close_thread(cu->wb);
    } else {
        wb_comments_open_thread(cu->wb, cu->comment_id);
    }
}

static void wb_on_thread_close_btn(iui_ev_t *ev, void *ud) {
    (void)ev;
    wb_comments_close_thread((wb_host_t *)ud);
}

static void wb_on_thread_resolve_btn(iui_ev_t *ev, void *ud) {
    (void)ev;
    wb_comment_cb_ud_t *cu = (wb_comment_cb_ud_t *)ud;
    if (!cu || !cu->wb) return;
    wb_comment_t *c = wb_find_comment(cu->wb, cu->comment_id);
    if (!c) return;
    wb_comment_toggle_resolve_by_id(cu->wb, cu->comment_id, !c->resolved, NULL);
}

static void wb_on_thread_delete_btn(iui_ev_t *ev, void *ud) {
    (void)ev;
    wb_comment_cb_ud_t *cu = (wb_comment_cb_ud_t *)ud;
    if (!cu || !cu->wb) return;
    (void)wb_comment_delete_by_id(cu->wb, cu->comment_id);
}

static void wb_on_drawer_jump_btn(iui_ev_t *ev, void *ud) {
    (void)ev;
    wb_comment_cb_ud_t *cu = (wb_comment_cb_ud_t *)ud;
    if (!cu || !cu->wb) return;
    wb_host_t *wb = cu->wb;
    wb_comment_t *c = wb_find_comment(wb, cu->comment_id);
    if (!c) return;
    char target_route[128];
    snprintf(target_route, sizeof(target_route), "%s", c->route);
    uint32_t cid = c->id;
    bool was_resolved = c->resolved;

    wb_comments_set_drawer_open(wb, false);
    if (was_resolved && !wb->show_resolved) wb->show_resolved = true;

    char cur_r[128];
    wb_current_route(wb, cur_r, sizeof(cur_r));
    if (!wb_routes_equal(cur_r, target_route)) {
        wb_navigate_to_route(wb, target_route);
        /* Inside IUI_EV_CLICK's IUI_BATCH, the hosted app's IUI_SWITCH will mount the
         * target route when the batch ends; finalize layout, pin anchoring, scroll-into-view,
         * and thread popover placement in the immediate post-batch async drain. */
        wb_schedule_pin_sync(wb, true, true, cid);
    } else {
        wb_comments_rebuild_pins(wb);
        for (uint32_t i = 0u; i < wb->pin_view_count; i++) {
            if (wb->pin_views[i].comment_id == cid &&
                !iui_node_is_null(wb->pin_views[i].anchor_node) &&
                iui_node_is_alive(wb->ctx, wb->pin_views[i].anchor_node)) {
                (void)iui_node_scroll_into_view(wb->ctx, wb->pin_views[i].anchor_node, NULL);
                wb_comments_position_pins(wb);
                break;
            }
        }
        wb_comments_open_thread(wb, cid);
    }
}

static void wb_on_drawer_close_btn(iui_ev_t *ev, void *ud) {
    (void)ev;
    wb_comments_set_drawer_open((wb_host_t *)ud, false);
}

static void wb_on_drawer_toggle_resolved(iui_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb) return;
    wb->show_resolved = !wb->show_resolved;
    wb_comments_rebuild_pins(wb);
    wb_comments_rebuild_drawer(wb);
}

static void wb_comments_close_thread(wb_host_t *wb) {
    if (!wb || !wb->ctx) return;
    wb->active_thread_id = 0u;
    if (!iui_scope_is_null(wb->thread_scope)) {
        iui_scope_dispose(wb->ctx, wb->thread_scope);
        wb->thread_scope = IUI_SCOPE_NULL;
    }
    if (iui_node_is_alive(wb->ctx, wb->thread_body)) {
        iui_node_clear_children(wb->ctx, wb->thread_body);
    }
    if (iui_node_is_alive(wb->ctx, wb->thread_box)) {
        iui_node_set_display(wb->ctx, wb->thread_box, IUI_DISPLAY_NONE);
    }
    if (iui_node_is_alive(wb->ctx, wb->thread_box) &&
        wb_node_is_descendant(wb->ctx, iui_focus_get(wb->ctx), wb->thread_box)) {
        iui_focus_clear(wb->ctx);
    }
}

static void wb_comments_open_thread(wb_host_t *wb, uint32_t id) {
    if (!wb || !wb->ctx || !iui_node_is_alive(wb->ctx, wb->thread_box)) return;
    wb_comment_t *c = wb_find_comment(wb, id);
    if (!c) { wb_comments_close_thread(wb); return; }

    wb_comments_close_composer(wb);
    wb_comments_set_drawer_open(wb, false);

    if (!iui_scope_is_null(wb->thread_scope)) {
        iui_scope_dispose(wb->ctx, wb->thread_scope);
        wb->thread_scope = IUI_SCOPE_NULL;
    }
    iui_node_clear_children(wb->ctx, wb->thread_body);
    wb->active_thread_id = id;

    float px = 120.0f, py = 120.0f;
    wb_pin_view_t *pv_match = NULL;
    for (uint32_t i = 0u; i < wb->pin_view_count; i++) {
        if (wb->pin_views[i].comment_id == id) { pv_match = &wb->pin_views[i]; break; }
    }
    if (!wb_compute_pin_screen_pos(wb, c,
                                   pv_match ? &pv_match->anchor_node : NULL,
                                   pv_match ? &pv_match->anchor_resolved : NULL,
                                   pv_match ? &pv_match->resolve_gen : NULL,
                                   &px, &py)) {
        iui_rect_t sr = iui_node_rect(wb->ctx, wb->stage_node);
        px = sr.x + 40.0f;
        py = sr.y + 40.0f;
    }

    const iui_tokens_t *tok = iui_ctx_tokens(wb->ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;

    wb->thread_scope = iui_scope_create(wb->ctx, iui_scope_current(wb->ctx));
    iui_scope_push(wb->ctx, wb->thread_scope);
    wb_comment_cb_ud_t *cb_ud = (wb_comment_cb_ud_t *)iui_scope_alloc(wb->ctx, sizeof(wb_comment_cb_ud_t));
    if (cb_ud) { cb_ud->wb = wb; cb_ud->comment_id = id; }

    char badge_txt[32], hdr_txt[192], res_a11y[64], del_a11y[64];
    snprintf(badge_txt, sizeof(badge_txt), c->resolved ? "#%u Resolved" : "#%u Open", c->id);
    wb_format_target_header(c->target_kind, c->target_role, c->target_label,
                            c->target_rect[2], c->target_rect[3], hdr_txt, sizeof(hdr_txt));
    snprintf(res_a11y, sizeof(res_a11y), "%s comment #%u", c->resolved ? "Reopen" : "Resolve", c->id);
    snprintf(del_a11y, sizeof(del_a11y), "Delete comment #%u", c->id);

    IUI_MOUNT(wb->ctx, wb->thread_body) {
        IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .gap = iui_rem(0.4f), .w = iui_pct(100.0f) }) {
            IUI_ROW(&(iui_row_t){ .align_y = IUI_CENTER, .gap = iui_rem(0.35f) }) {
                IUI_BADGE(&(iui_badge_t){
                    .text = badge_txt,
                    .tone = c->resolved ? IUI_TONE_SUCCESS : IUI_TONE_WARNING,
                });
                IUI_TEXT(c->route, &(iui_text_t){
                    .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true,
                });
            }
            IUI_ICON_BUTTON(&(iui_icon_btn_t){
                .icon = IUI_ICON_CLOSE, .a11y_label = "Close comment thread",
                .variant = IUI_BTN_GHOST, .on_click = wb_on_thread_close_btn, .ud = wb,
            });
        }

        IUI_TEXT(hdr_txt, &(iui_text_t){
            .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true,
            .overflow = IUI_TEXT_ELLIPSIS, .non_selectable = true,
        });

        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f), .pad = iui_pad_xy_rem(0.70f, 0.58f), .gap = iui_rem(0.35f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_NONE, .border_w = 0.0f, .radius_rem = 0.55f },
        }) {
            IUI_TEXT(c->text, &(iui_text_t){
                .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
            });
        }

        if (c->reply[0]) {
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f), .pad = iui_pad_xy_rem(0.70f, 0.55f), .gap = iui_rem(0.25f) },
                .style  = { .bg_tok = IUI_TOK_SURFACE_TINTED, .border_tok = IUI_TOK_NONE, .border_w = 0.0f, .radius_rem = 0.55f },
            }) {
                IUI_TEXT("Agent Reply", &(iui_text_t){
                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .non_selectable = true,
                });
                IUI_TEXT(c->reply, &(iui_text_t){
                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                });
            }
        }

        IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .gap = iui_rem(0.45f), .w = iui_pct(100.0f) }) {
            IUI_BUTTON(&(iui_btn_t){
                .label = c->resolved ? "Reopen" : "Resolve",
                .a11y_label = res_a11y,
                .icon = IUI_ICON_CHECK,
                .variant = c->resolved ? IUI_BTN_SURFACE : IUI_BTN_SOLID,
                .on_click = wb_on_thread_resolve_btn, .ud = cb_ud,
            });
            IUI_BUTTON(&(iui_btn_t){
                .label = "Delete",
                .a11y_label = del_a11y,
                .variant = IUI_BTN_GHOST, .tone = IUI_TONE_DANGER,
                .on_click = wb_on_thread_delete_btn, .ud = cb_ud,
            });
        }
    }
    iui_scope_pop(wb->ctx);

    float est_h = c->reply[0] ? (rem * 16.5f) : (rem * 12.5f);
    wb_position_floating_card(wb, wb->thread_box, px + rem * 1.1f, py, rem * 24.0f, est_h);
    /* Clear any background focus that might sit obscured behind this floating popover */
    iui_node_t cur_f = iui_focus_get(wb->ctx);
    if (!iui_node_is_null(cur_f) && !wb_node_is_descendant(wb->ctx, cur_f, wb->thread_box)) {
        iui_focus_clear(wb->ctx);
    }
}

static void wb_comments_position_drawer(wb_host_t *wb) {
    if (!wb || !wb->ctx || !iui_node_is_alive(wb->ctx, wb->drawer_box)) return;
    float ww = 960.0f, wh = 680.0f;
    iui_win_size(wb->ctx, wb->win, &ww, &wh);
    const iui_tokens_t *tok = iui_ctx_tokens(wb->ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float min_y = wb_toolbar_bottom_y(wb);
    float pad = 10.0f;
    float dw = fminf(rem * 26.0f, fmaxf(220.0f, ww - pad * 2.0f));
    float dx = fmaxf(pad, ww - dw - pad);
    float max_h = fmaxf(rem * 12.0f, wh - min_y - pad);

    if (wb->drawer_last_open == wb->drawer_open &&
        fabsf(wb->drawer_last_x - dx) < 0.5f &&
        fabsf(wb->drawer_last_y - min_y) < 0.5f &&
        fabsf(wb->drawer_last_w - dw) < 0.5f &&
        fabsf(wb->drawer_last_max_h - max_h) < 0.5f) {
        return;
    }

    iui_layout_in_t li = *iui_node_get_layout(wb->ctx, wb->drawer_box);
    li.display = wb->drawer_open ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE;
    li.pos     = IUI_POS_ABSOLUTE;
    li.inset_x = iui_px(dx);
    li.inset_y = iui_px(min_y);
    li.width   = iui_px(dw);
    li.max_h   = iui_px(max_h);
    iui_node_set_layout(wb->ctx, wb->drawer_box, &li);
    wb->drawer_last_open  = wb->drawer_open;
    wb->drawer_last_x     = dx;
    wb->drawer_last_y     = min_y;
    wb->drawer_last_w     = dw;
    wb->drawer_last_max_h = max_h;
}

static void wb_comments_rebuild_drawer(wb_host_t *wb) {
    if (!wb || !wb->ctx || !iui_node_is_alive(wb->ctx, wb->drawer_body)) return;
    if (!iui_scope_is_null(wb->drawer_scope)) {
        iui_scope_dispose(wb->ctx, wb->drawer_scope);
        wb->drawer_scope = IUI_SCOPE_NULL;
    }
    iui_node_clear_children(wb->ctx, wb->drawer_body);
    if (!wb->drawer_open) return;

    const iui_tokens_t *tok = iui_ctx_tokens(wb->ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float ww = 960.0f, wh = 680.0f;
    iui_win_size(wb->ctx, wb->win, &ww, &wh);
    float min_y = wb_toolbar_bottom_y(wb);
    float list_max_h = fmaxf(rem * 8.0f, wh - min_y - rem * 6.5f);

    wb->drawer_scope = iui_scope_create(wb->ctx, iui_scope_current(wb->ctx));
    iui_scope_push(wb->ctx, wb->drawer_scope);

    uint32_t open_n = wb_count_open_comments(wb);
    char summary[64];
    snprintf(summary, sizeof(summary), "Comments (%u open)", open_n);

    IUI_MOUNT(wb->ctx, wb->drawer_body) {
        IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .gap = iui_rem(0.4f), .w = iui_pct(100.0f), .wrap = true }) {
            IUI_TEXT(summary, &(iui_text_t){
                .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .non_selectable = true,
            });
            IUI_ROW(&(iui_row_t){ .align_y = IUI_CENTER, .gap = iui_rem(0.25f) }) {
                IUI_BUTTON(&(iui_btn_t){
                    .label = wb->show_resolved ? "Hide Done" : "Show Done",
                    .a11y_label = wb->show_resolved ? "Hide resolved pins on canvas" : "Show resolved pins on canvas",
                    .variant = IUI_BTN_GHOST,
                    .on_click = wb_on_drawer_toggle_resolved, .ud = wb,
                });
                IUI_ICON_BUTTON(&(iui_icon_btn_t){
                    .icon = IUI_ICON_CLOSE, .a11y_label = "Close comments drawer",
                    .variant = IUI_BTN_GHOST, .on_click = wb_on_drawer_close_btn, .ud = wb,
                });
            }
        }

        iui_node_t sc = iui_build_scroll(wb->ctx, &(iui_scroll_t){
            .scroll_y = true, .w = iui_pct(100.0f),
        });
        {
            iui_layout_in_t sli = *iui_node_get_layout(wb->ctx, sc);
            sli.max_h = iui_px(list_max_h);
            iui_node_set_layout(wb->ctx, sc, &sli);
        }

        IUI_INTO(sc) {
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.50f), .w = iui_pct(100.0f) }) {
                if (wb->comment_count == 0u) {
                    IUI_TEXT("No review comments yet. Click Comment (Ctrl+Shift+C) and click any element to drop a pin.",
                             &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                } else {
                    /* Render open comments first, then resolved comments */
                    for (int pass = 0; pass < 2; pass++) {
                        bool want_res = (pass == 1);
                        for (uint32_t i = 0u; i < wb->comment_count; i++) {
                            const wb_comment_t *c = &wb->comments[i];
                            if (c->resolved != want_res) continue;

                            wb_comment_cb_ud_t *cu = (wb_comment_cb_ud_t *)iui_scope_alloc(
                                wb->ctx, sizeof(wb_comment_cb_ud_t));
                            if (cu) { cu->wb = wb; cu->comment_id = c->id; }

                            char pid[24], meta[160], j_a11y[176], r_a11y[64], d_a11y[64];
                            snprintf(pid, sizeof(pid), c->resolved ? "#%u Done" : "#%u", c->id);
                            wb_format_target_header(c->target_kind, c->target_role, c->target_label,
                                                    c->target_rect[2], c->target_rect[3], meta, sizeof(meta));
                            snprintf(j_a11y, sizeof(j_a11y), "Jump to comment #%u on %s", c->id, c->route);
                            snprintf(r_a11y, sizeof(r_a11y), "%s comment #%u", c->resolved ? "Reopen" : "Resolve", c->id);
                            snprintf(d_a11y, sizeof(d_a11y), "Delete comment #%u", c->id);

                            IUI_BOX(&(iui_box_t){
                                .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f),
                                            .pad = iui_pad_xy_rem(0.70f, 0.58f), .gap = iui_rem(0.32f) },
                                .style  = { .bg_tok = IUI_TOK_SURFACE_BASE,
                                            .border_tok = IUI_TOK_NONE, .border_w = 0.0f,
                                            .radius_rem = 0.55f },
                            }) {
                                IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .gap = iui_rem(0.35f), .w = iui_pct(100.0f), .wrap = true }) {
                                    IUI_BADGE(&(iui_badge_t){
                                        .text = pid,
                                        .tone = c->resolved ? IUI_TONE_SUCCESS : IUI_TONE_WARNING,
                                    });
                                    IUI_TEXT(c->route, &(iui_text_t){
                                        .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true,
                                    });
                                }
                                IUI_TEXT(meta, &(iui_text_t){
                                    .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true,
                                    .overflow = IUI_TEXT_ELLIPSIS, .non_selectable = true,
                                });
                                IUI_TEXT(c->text, &(iui_text_t){
                                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                                });
                                if (c->reply[0]) {
                                    char rep_line[540];
                                    snprintf(rep_line, sizeof(rep_line), "Reply: %.500s", c->reply);
                                    IUI_TEXT(rep_line, &(iui_text_t){
                                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true,
                                    });
                                }
                                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.30f), .wrap = true, .align_y = IUI_CENTER }) {
                                    IUI_BUTTON(&(iui_btn_t){
                                        .label = "Jump", .a11y_label = j_a11y,
                                        .variant = IUI_BTN_TINTED,
                                        .on_click = wb_on_drawer_jump_btn, .ud = cu,
                                    });
                                    IUI_BUTTON(&(iui_btn_t){
                                        .label = c->resolved ? "Reopen" : "Resolve", .a11y_label = r_a11y,
                                        .variant = IUI_BTN_SURFACE,
                                        .on_click = wb_on_thread_resolve_btn, .ud = cu,
                                    });
                                    IUI_BUTTON(&(iui_btn_t){
                                        .label = "Delete", .a11y_label = d_a11y,
                                        .variant = IUI_BTN_GHOST, .tone = IUI_TONE_DANGER,
                                        .on_click = wb_on_thread_delete_btn, .ud = cu,
                                    });
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    iui_scope_pop(wb->ctx);
    wb_comments_position_drawer(wb);
}

static void wb_comments_set_drawer_open(wb_host_t *wb, bool open) {
    if (!wb || !wb->ctx) return;
    wb->drawer_open = open;
    if (open) {
        wb_comments_close_composer(wb);
        wb_comments_close_thread(wb);
        wb_comments_rebuild_drawer(wb);
        iui_node_t cur_f = iui_focus_get(wb->ctx);
        if (!iui_node_is_null(cur_f) && !wb_node_is_descendant(wb->ctx, cur_f, wb->drawer_box)) {
            iui_focus_clear(wb->ctx);
        }
    } else {
        if (!iui_scope_is_null(wb->drawer_scope)) {
            iui_scope_dispose(wb->ctx, wb->drawer_scope);
            wb->drawer_scope = IUI_SCOPE_NULL;
        }
        if (iui_node_is_alive(wb->ctx, wb->drawer_body)) {
            iui_node_clear_children(wb->ctx, wb->drawer_body);
        }
        if (iui_node_is_alive(wb->ctx, wb->drawer_box)) {
            iui_node_set_display(wb->ctx, wb->drawer_box, IUI_DISPLAY_NONE);
        }
        wb->drawer_last_open = false;
    }
    wb_comments_update_pins_badge(wb);
}

static void wb_comments_position_pins(wb_host_t *wb) {
    if (!wb || !wb->ctx) return;
    for (uint32_t i = 0u; i < wb->pin_view_count; i++) {
        wb_pin_view_t *pv = &wb->pin_views[i];
        if (!iui_node_is_alive(wb->ctx, pv->node)) continue;
        const wb_comment_t *c = wb_find_comment(wb, pv->comment_id);
        float px = 0.0f, py = 0.0f;
        bool vis = (c != NULL) && wb_compute_pin_screen_pos(wb, c,
                                                            &pv->anchor_node,
                                                            &pv->anchor_resolved,
                                                            &pv->resolve_gen,
                                                            &px, &py);
        if (!iui_node_is_null(pv->anchor_node)) {
            wb_watch_pin_scroll_ancestors(wb, pv->anchor_node);
        }
        if (vis) {
            /* Gentle nudge if an earlier visible pin sits on the exact same pixel */
            for (uint32_t j = 0u; j < i; j++) {
                if (wb->pin_views[j].last_vis &&
                    fabsf(wb->pin_views[j].last_x - px) < 18.0f &&
                    fabsf(wb->pin_views[j].last_y - py) < 18.0f) {
                    px += 26.0f;
                }
            }
        }
        if (vis != pv->last_vis ||
            (vis && (fabsf(px - pv->last_x) > 0.5f || fabsf(py - pv->last_y) > 0.5f))) {
            iui_layout_in_t li = *iui_node_get_layout(wb->ctx, pv->node);
            li.display = vis ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE;
            li.pos     = IUI_POS_ABSOLUTE;
            if (vis) {
                li.inset_x = iui_px(px);
                li.inset_y = iui_px(py);
            }
            iui_node_set_layout(wb->ctx, pv->node, &li);
            pv->last_vis = vis;
            pv->last_x   = px;
            pv->last_y   = py;
        }
    }
    if (wb->drawer_open) wb_comments_position_drawer(wb);
}

static void wb_comments_rebuild_pins(wb_host_t *wb) {
    if (!wb || !wb->ctx || !iui_node_is_alive(wb->ctx, wb->pins_layer)) return;
    if (!iui_scope_is_null(wb->pins_scope)) {
        iui_scope_dispose(wb->ctx, wb->pins_scope);
        wb->pins_scope = IUI_SCOPE_NULL;
    }
    iui_node_clear_children(wb->ctx, wb->pins_layer);
    wb->pin_view_count     = 0u;
    wb->scroll_watch_count = 0u;
    wb->tree_change_gen++;

    char cur_route[128];
    wb_current_route(wb, cur_route, sizeof(cur_route));
    snprintf(wb->last_route, sizeof(wb->last_route), "%s", cur_route);

    wb->pins_scope = iui_scope_create(wb->ctx, iui_scope_current(wb->ctx));
    iui_scope_push(wb->ctx, wb->pins_scope);

    IUI_MOUNT(wb->ctx, wb->pins_layer) {
        for (uint32_t i = 0u; i < wb->comment_count; i++) {
            const wb_comment_t *c = &wb->comments[i];
            if (!wb_routes_equal(c->route, cur_route)) continue;
            if (c->resolved && !wb->show_resolved) continue;

            wb_comment_cb_ud_t *cu = (wb_comment_cb_ud_t *)iui_scope_alloc(
                wb->ctx, sizeof(wb_comment_cb_ud_t));
            if (cu) { cu->wb = wb; cu->comment_id = c->id; }

            char num_lbl[24], preview[64], albl[128];
            snprintf(num_lbl, sizeof(num_lbl), c->resolved ? "\xE2\x9C\x93%u" : "#%u", c->id);
            wb_sanitize_short(c->text, preview, sizeof(preview), 40u);
            snprintf(albl, sizeof(albl), "Comment #%u: %s", c->id, preview[0] ? preview : "Review pin");

            iui_node_t pin = iui_build_box(wb->ctx, &(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                            .min_w = iui_rem(2.05f), .min_h = iui_rem(1.85f),
                            .pad = iui_pad_xy_rem(0.38f, 0.15f) },
                .style  = { .bg_tok = c->resolved ? IUI_TOK_SURFACE_POPOVER : IUI_TOK_WARNING_BG,
                            .border_tok = c->resolved ? IUI_TOK_SUCCESS_FG : IUI_TOK_SURFACE_BASE,
                            .border_w = 1.5f,
                            .radius_rem = 999.0f,
                            .elev = IUI_ELEV_2 },
                .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = albl,
            });
            {
                iui_style_t pst = *iui_node_get_style(wb->ctx, pin);
                pst.cursor = IUI_CURSOR_POINTER;
                iui_node_set_style(wb->ctx, pin, &pst);
            }
            iui_node_set_pointer_events(wb->ctx, pin, IUI_PE_AUTO);
            iui_a11y_set_states(wb->ctx, pin, IUI_A11Y_STATE_FOCUSABLE, true);
            iui_node_on(wb->ctx, pin, IUI_EV_CLICK, false, wb_on_pin_click, cu);
            {
                iui_layout_in_t pli = *iui_node_get_layout(wb->ctx, pin);
                pli.display = IUI_DISPLAY_NONE;
                pli.pos     = IUI_POS_ABSOLUTE;
                iui_node_set_layout(wb->ctx, pin, &pli);
            }
            IUI_INTO(pin) {
                iui_node_t ptxt = iui_build_text(wb->ctx, num_lbl, &(iui_text_t){
                    .role = IUI_TYPE_SMALL,
                    .fg_tok = c->resolved ? IUI_TOK_SUCCESS_FG : IUI_TOK_WARNING_ON,
                    .non_selectable = true,
                });
                iui_node_set_pointer_events(wb->ctx, ptxt, IUI_PE_NONE);
            }

            if (wb->pin_view_count >= wb->pin_view_cap) {
                uint32_t ncap = wb->pin_view_cap ? (wb->pin_view_cap * 2u) : 16u;
                wb_pin_view_t *npv = (wb_pin_view_t *)realloc(wb->pin_views, (size_t)ncap * sizeof(wb_pin_view_t));
                if (npv) { wb->pin_views = npv; wb->pin_view_cap = ncap; }
            }
            if (wb->pin_view_count < wb->pin_view_cap) {
                wb_pin_view_t *pv = &wb->pin_views[wb->pin_view_count++];
                pv->comment_id      = c->id;
                pv->node            = pin;
                pv->anchor_node     = IUI_NODE_NULL;
                pv->anchor_resolved = false;
                pv->resolve_gen     = 0u;
                pv->last_x          = -9999.0f;
                pv->last_y          = -9999.0f;
                pv->last_vis        = false;
            }
        }
    }
    iui_scope_pop(wb->ctx);
    wb_comments_position_pins(wb);
}

static void wb_comments_sync_route(wb_host_t *wb, bool force_rebuild) {
    if (!wb || !wb->ctx) return;
    char cur[128];
    wb_current_route(wb, cur, sizeof(cur));
    if (force_rebuild || strcmp(cur, wb->last_route) != 0) {
        if (wb->active_thread_id != 0u) {
            wb_comment_t *ac = wb_find_comment(wb, wb->active_thread_id);
            if (!ac || !wb_routes_equal(ac->route, cur)) wb_comments_close_thread(wb);
        }
        wb_comments_rebuild_pins(wb);
    } else {
        wb_comments_position_pins(wb);
    }
}

static void wb_on_async_pin_sync(iui_ctx_t *ctx, void *payload, void *ud) {
    (void)payload;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !ctx || iui_win_is_null(wb->win)) return;
    bool force_rebuild = wb->pin_sync_force_rebuild;
    bool needs_layout  = wb->pin_sync_needs_layout;
    uint32_t jump_cid  = wb->pending_jump_cid;
    wb->pin_sync_posted        = false;
    wb->pin_sync_force_rebuild = false;
    wb->pin_sync_needs_layout  = false;
    wb->pending_jump_cid       = 0u;

    if (wb->comment_count == 0u) return;

    char cur[128];
    wb_current_route(wb, cur, sizeof(cur));
    bool route_changed = (strcmp(cur, wb->last_route) != 0);
    wb->tree_change_gen++;
    if (!wb->in_layout_cb && (needs_layout || route_changed || force_rebuild)) {
        iui_frame_begin(ctx);
        iui_layout_solve(ctx, wb->win);
        iui_frame_end(ctx);
    }
    wb_comments_sync_route(wb, force_rebuild || route_changed);

    if (jump_cid != 0u) {
        for (uint32_t i = 0u; i < wb->pin_view_count; i++) {
            if (wb->pin_views[i].comment_id == jump_cid &&
                !iui_node_is_null(wb->pin_views[i].anchor_node) &&
                iui_node_is_alive(ctx, wb->pin_views[i].anchor_node)) {
                (void)iui_node_scroll_into_view(ctx, wb->pin_views[i].anchor_node, NULL);
                wb_comments_position_pins(wb);
                break;
            }
        }
        wb_comments_open_thread(wb, jump_cid);
    }
    wb->pins_need_sync_frames = 0u;
}

static void wb_schedule_pin_sync(wb_host_t *wb, bool force_rebuild, bool needs_layout, uint32_t jump_cid) {
    if (!wb || !wb->ctx || wb->comment_count == 0u) return;
    if (force_rebuild)  wb->pin_sync_force_rebuild = true;
    if (needs_layout)   wb->pin_sync_needs_layout  = true;
    if (jump_cid != 0u) wb->pending_jump_cid       = jump_cid;
    if (!wb->pin_sync_posted) {
        wb->pin_sync_posted = iui_async_post(wb->ctx, wb_on_async_pin_sync, NULL, wb);
    }
}

static void wb_on_stage_layout(iui_ctx_t *ctx, iui_node_t node, iui_rect_t rect, void *ud) {
    (void)ctx; (void)node; (void)rect;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb) return;
    wb->in_layout_cb = true;
    wb->tree_change_gen++;
    wb_comments_sync_route(wb, false);
    wb->in_layout_cb = false;
}

static void wb_on_stage_scroll_cap(iui_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb && wb->pin_view_count > 0u) {
        wb_comments_position_pins(wb);
    }
}

static void wb_on_stage_wheel_bubble(iui_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb && wb->comment_count > 0u) {
        wb->pins_need_sync_frames = 2u;
    }
}

static void wb_on_stage_click_cap(iui_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb && wb->comment_count > 0u) {
        wb->tree_change_gen++;
        wb->pins_need_sync_frames = 2u;
        wb_schedule_pin_sync(wb, false, true, 0u);
    }
}

static void wb_on_comment_btn(iui_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb) wb_set_comment_mode(wb, !wb->comment_mode);
}

static void wb_on_pins_btn(iui_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb) wb_comments_set_drawer_open(wb, !wb->drawer_open);
}

static void wb_sync_comment_effect(iui_ctx_t *ctx, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!ctx || !wb) return;
    (void)iui_sig_get_bool(ctx, wb->comment_mode_sig);
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    wb_sync_comment_btn_visual(ctx, wb);
}

static void wb_on_ptr_move_cap(iui_ev_t *ev, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !wb->comment_mode) return;
    wb_update_comment_hover(wb, ev->target);
}

static void wb_on_ptr_down_cap(iui_ev_t *ev, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || ev->button != 0u) return;

    /* Click-outside dismissal for Workbench floating review dialogs */
    if (wb->composer_open &&
        !wb_node_is_descendant(ev->ctx, ev->target, wb->composer_box) &&
        !wb_node_is_descendant(ev->ctx, ev->target, wb->toolbar_node)) {
        wb_comments_close_composer(wb);
        wb_hide_comment_hover(wb);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }
    if (wb->active_thread_id != 0u &&
        !wb_node_is_descendant(ev->ctx, ev->target, wb->thread_box) &&
        !wb_node_is_descendant(ev->ctx, ev->target, wb->pins_layer)) {
        wb_comments_close_thread(wb);
    }
    if (wb->drawer_open &&
        !wb_node_is_descendant(ev->ctx, ev->target, wb->drawer_box) &&
        !wb_node_is_descendant(ev->ctx, ev->target, wb->pins_btn)) {
        wb_comments_set_drawer_open(wb, false);
    }

    if (!wb->comment_mode) return;
    if (wb_comment_pointer_intercept(ev->ctx, ev->target, NULL, wb)) {
        wb_comments_open_composer(wb, ev->target, ev->x, ev->y);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void wb_on_ptr_leave(iui_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb && wb->comment_mode && !wb->composer_open) wb_hide_comment_hover(wb);
}

static void wb_on_win_click_bubble(iui_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || wb->comment_count == 0u) return;
    /* Hosted app clicks may switch routes or sub-tabs inside IUI_BATCH; sync immediately
     * for synchronous route updates and schedule a post-batch sync via async drain + wb_tick. */
    wb->tree_change_gen++;
    wb->pins_need_sync_frames = 2u;
    wb_comments_sync_route(wb, false);
    wb_schedule_pin_sync(wb, false, true, 0u);
}

static void wb_on_win_nav_bubble(iui_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || wb->comment_count == 0u) return;
    wb->tree_change_gen++;
    wb->pins_need_sync_frames = 2u;
    wb_comments_sync_route(wb, false);
    wb_schedule_pin_sync(wb, false, true, 0u);
}

static void wb_on_backend_ready(iui_wl_backend_t *be, iui_ctx_t *ctx, iui_win_t win, void *ud) {
    (void)ctx; (void)win;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb) return;
    wb->be = be;
    if (be && wb->inotify_fd >= 0) {
        (void)iui_wl_backend_add_fd(be, wb->inotify_fd, POLLIN, wb_on_inotify_fd, wb);
    }
    if (wb->comment_count > 0u) {
        wb->pins_need_sync_frames = 2u;
        wb_schedule_pin_sync(wb, true, true, 0u);
    }
    wb_comments_sync_route(wb, true);
    wb_comments_update_pins_badge(wb);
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
    bool on = iui_sig_get_bool(ctx, iui_inspector_enabled_signal(wb->inspector));
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    if (on && wb->comment_mode) {
        wb_set_comment_mode(wb, false);
    }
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
            sst.border_tok = IUI_TOK_BORDER_SUBTLE;
            sst.inner_rim  = 0.12f;
            sst.elev       = IUI_ELEV_1;
            sst.radius     = iui_radii_all(rem_px * 0.55f);
        } else {
            sst.border_w   = 0.0f;
            sst.border_tok = IUI_TOK_NONE;
            sst.inner_rim  = 0.0f;
            sst.elev       = IUI_ELEV_0;
            sst.radius     = iui_radii_all(0.0f);
        }
        iui_node_set_style(ctx, wb->stage_node, &sst);
    }
    if (wb->comment_count > 0u) {
        wb->tree_change_gen++;
        wb->pins_need_sync_frames = 2u;
        wb_schedule_pin_sync(wb, false, true, 0u);
    }
}

static void wb_on_key_cap(iui_ev_t *ev, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    uint32_t ch = (ev->key >= IUI_KEY_CHAR) ? (ev->key - IUI_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';
    if ((ev->mods & IUI_MOD_CTRL) != 0u && (ev->mods & IUI_MOD_SHIFT) != 0u && ch == 'c') {
        wb_set_comment_mode(wb, !wb->comment_mode);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }
    if (ev->key == IUI_KEY_ESCAPE) {
        if (wb->composer_open) {
            wb_comments_close_composer(wb);
            wb_hide_comment_hover(wb);
            ev->stop_propagation = true;
            ev->prevent_default  = true;
            return;
        }
        if (wb->active_thread_id != 0u) {
            wb_comments_close_thread(wb);
            ev->stop_propagation = true;
            ev->prevent_default  = true;
            return;
        }
        if (wb->drawer_open) {
            wb_comments_set_drawer_open(wb, false);
            ev->stop_propagation = true;
            ev->prevent_default  = true;
            return;
        }
        if (wb->comment_mode) {
            wb_set_comment_mode(wb, false);
            ev->stop_propagation = true;
            ev->prevent_default  = true;
            return;
        }
    }
    if ((ev->mods & IUI_MOD_CTRL) != 0u && (ev->mods & IUI_MOD_SHIFT) == 0u && ch == 'r') {
        if (!wb->build_cmd[0] || wb_run_build_cmd(wb)) {
            (void)wb_load_module(wb, true);
        }
        ev->prevent_default = true;
        return;
    }
    if (wb && wb->comment_count > 0u) {
        /* Keyboard nav/tabs/Enter/Space/PageDown may change route, sub-tab, or scroll */
        wb->tree_change_gen++;
        wb->pins_need_sync_frames = 2u;
        wb_schedule_pin_sync(wb, false, true, 0u);
    }
}

static void wb_mount(iui_ctx_t *ctx, iui_win_t win, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    wb->ctx               = ctx;
    wb->win               = win;
    wb->toolbar_node      = IUI_NODE_NULL;
    wb->status_sig        = iui_sig_str(ctx, "Loading module...");
    wb->has_err_sig       = iui_sig_bool(ctx, false);
    wb->err_txt_sig       = iui_sig_str(ctx, "");
    wb->bp_sig            = iui_sig_i32(ctx, 0);
    wb->zoom_sig          = iui_sig_i32(ctx, 0);
    wb->insp_label_sig    = iui_sig_str(ctx, "Inspector");
    wb->insp_btn          = IUI_NODE_NULL;
    wb->syncing_zoom      = false;
    wb->inspector         = iui_win_inspector(ctx, win);

    wb->next_comment_id   = 1u;
    wb->comment_mode_sig  = iui_sig_bool(ctx, false);
    wb->comment_label_sig = iui_sig_str(ctx, "Comment");
    wb->pins_label_sig    = iui_sig_str(ctx, "Pins (0)");
    wb->composer_ctx_sig  = iui_sig_str(ctx, "");
    wb->composer_doc      = iui_doc_create(ctx, "");
    snprintf(wb->last_route, sizeof(wb->last_route), "#/");

    wb_comments_load(wb);

    static const char *const k_bp_labels[5]   = { "Full", "XS", "SM", "MD", "LG" };
    static const char *const k_zoom_labels[3] = { "100%", "125%", "150%" };

    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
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
                    wb->comment_btn = IUI_BUTTON(&(iui_btn_t){
                        .label_sig = wb->comment_label_sig, .a11y_label = "Comment (Ctrl+Shift+C)",
                        .icon = IUI_ICON_MESSAGE, .variant = IUI_BTN_SURFACE,
                        .on_click = wb_on_comment_btn, .ud = wb,
                    });
                    wb->pins_btn = IUI_BUTTON(&(iui_btn_t){
                        .label_sig = wb->pins_label_sig, .a11y_label = "Review comments list",
                        .variant = IUI_BTN_SURFACE,
                        .on_click = wb_on_pins_btn, .ud = wb,
                    });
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

        /* Visual Review Comments Overlay Layer (z_index = 955, strictly below Inspector 960) */
        wb->comment_overlay = iui_build_box(ctx, &(iui_box_t){
            .style = { .z_index = 955 },
        });
        {
            iui_layout_in_t oli = iui_layout_in_default();
            oli.pos     = IUI_POS_ABSOLUTE;
            oli.inset_x = iui_px(0.0f);
            oli.inset_y = iui_px(0.0f);
            oli.width   = iui_pct(100.0f);
            oli.height  = iui_pct(100.0f);
            iui_node_set_layout(ctx, wb->comment_overlay, &oli);
            iui_node_set_pointer_events(ctx, wb->comment_overlay, IUI_PE_NONE);
        }

        IUI_INTO(wb->comment_overlay) {
            /* 1. Live hover highlight box (Molten Amber, non-interactive) */
            wb->comment_hl_box = iui_build_box(ctx, &(iui_box_t){
                .style = {
                    .bg_color   = tok ? iui_rgba_a(tok->warning_fg, 0.14f) : iui_rgba_a(iui_tok_color(tok, IUI_TOK_WARNING_FG), 0.14f),
                    .border_tok = IUI_TOK_WARNING_FG,
                    .border_w   = 2.0f,
                    .radius_rem = 0.30f,
                },
            });
            {
                iui_layout_in_t hli = iui_layout_in_default();
                hli.display = IUI_DISPLAY_NONE;
                hli.pos     = IUI_POS_ABSOLUTE;
                iui_node_set_layout(ctx, wb->comment_hl_box, &hli);
                iui_node_set_pointer_events(ctx, wb->comment_hl_box, IUI_PE_NONE);
            }

            /* 2. Live hover element tag badge (non-interactive) */
            wb->comment_hl_tag = iui_build_box(ctx, &(iui_box_t){
                .layout = { .pad = iui_pad_xy_rem(0.45f, 0.20f) },
                .style  = { .bg_tok = IUI_TOK_SURFACE_POPOVER, .border_tok = IUI_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .radius_rem = 0.35f, .elev = IUI_ELEV_3,
                            .inner_rim = 0.14f, .backdrop_blur = 16.0f },
            });
            {
                iui_layout_in_t tli = iui_layout_in_default();
                tli.display = IUI_DISPLAY_NONE;
                tli.pos     = IUI_POS_ABSOLUTE;
                tli.pad     = iui_pad_xy_rem(0.45f, 0.20f);
                iui_node_set_layout(ctx, wb->comment_hl_tag, &tli);
                iui_node_set_pointer_events(ctx, wb->comment_hl_tag, IUI_PE_NONE);
            }
            IUI_INTO(wb->comment_hl_tag) {
                wb->comment_hl_tag_txt = iui_build_text(ctx, "", &(iui_text_t){
                    .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_PRIMARY, .monospace = true,
                    .overflow = IUI_TEXT_ELLIPSIS, .non_selectable = true,
                });
                iui_node_set_pointer_events(ctx, wb->comment_hl_tag_txt, IUI_PE_NONE);
            }

            /* 3. Draft pin indicator shown at click point while composing */
            wb->draft_pin = iui_build_box(ctx, &(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                            .min_w = iui_rem(1.9f), .min_h = iui_rem(1.9f) },
                .style  = { .bg_tok = IUI_TOK_WARNING_BG, .border_tok = IUI_TOK_SURFACE_BASE,
                            .border_w = 1.5f, .radius_rem = 999.0f, .elev = IUI_ELEV_2 },
            });
            {
                iui_layout_in_t dli = *iui_node_get_layout(ctx, wb->draft_pin);
                dli.display = IUI_DISPLAY_NONE;
                dli.pos     = IUI_POS_ABSOLUTE;
                iui_node_set_layout(ctx, wb->draft_pin, &dli);
                iui_node_set_pointer_events(ctx, wb->draft_pin, IUI_PE_NONE);
            }
            IUI_INTO(wb->draft_pin) {
                iui_node_t pt = iui_build_text(ctx, "+", &(iui_text_t){
                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_WARNING_ON, .non_selectable = true,
                });
                iui_node_set_pointer_events(ctx, pt, IUI_PE_NONE);
            }

            /* 4. Anchored numbered pin bubbles container */
            wb->pins_layer = iui_build_box(ctx, &(iui_box_t){ 0 });
            {
                iui_layout_in_t pli = iui_layout_in_default();
                pli.pos     = IUI_POS_ABSOLUTE;
                pli.inset_x = iui_px(0.0f);
                pli.inset_y = iui_px(0.0f);
                pli.width   = iui_pct(100.0f);
                pli.height  = iui_pct(100.0f);
                iui_node_set_layout(ctx, wb->pins_layer, &pli);
                iui_node_set_pointer_events(ctx, wb->pins_layer, IUI_PE_NONE);
            }

            /* 5. Frosted Composer Popover (Stonebreak Core) */
            wb->composer_box = iui_build_box(ctx, &(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_rem(0.85f), .gap = iui_rem(0.55f),
                            .w = iui_rem(25.0f), .scroll_y = true, .clip_overflow = true, .auto_gutter = true },
                .style  = { .bg_tok = IUI_TOK_SURFACE_POPOVER, .border_tok = IUI_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .radius_rem = 0.85f,
                            .elev = IUI_ELEV_3, .inner_rim = 0.155f, .backdrop_blur = 20.0f },
                .role   = IUI_A11Y_ROLE_DIALOG, .a11y_label = "New review comment",
            });
            {
                iui_layout_in_t cli = *iui_node_get_layout(ctx, wb->composer_box);
                cli.display = IUI_DISPLAY_NONE;
                cli.pos     = IUI_POS_ABSOLUTE;
                iui_node_set_layout(ctx, wb->composer_box, &cli);
                iui_node_set_pointer_events(ctx, wb->composer_box, IUI_PE_AUTO);
            }
            IUI_INTO(wb->composer_box) {
                IUI_ROW(&(iui_row_t){ .align_y = IUI_CENTER, .gap = iui_rem(0.45f), .w = iui_pct(100.0f) }) {
                    IUI_BADGE(&(iui_badge_t){ .text = "NEW PIN", .tone = IUI_TONE_WARNING });
                    IUI_TEXT("Drop review note on element", &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .non_selectable = true,
                    });
                }
                IUI_TEXT_BIND(wb->composer_ctx_sig, &(iui_text_t){
                    .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true,
                    .overflow = IUI_TEXT_ELLIPSIS, .non_selectable = true,
                });
                wb->composer_tf = IUI_TEXTAREA(&(iui_textarea_t){
                    .doc             = wb->composer_doc,
                    .placeholder     = "Add a review note...",
                    .a11y_label      = "Review comment note",
                    .w               = iui_pct(100.0f),
                    .min_rows        = 3u,
                    .max_rows        = 6u,
                    .submit_on_enter = true,
                    .on_submit       = wb_composer_on_submit,
                    .ud              = wb,
                });
                IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .gap = iui_rem(0.45f), .w = iui_pct(100.0f), .wrap = true }) {
                    IUI_TEXT("Enter: post \xC2\xB7 Shift+Enter: newline \xC2\xB7 Esc: cancel", &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .non_selectable = true,
                    });
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .align_y = IUI_CENTER }) {
                        IUI_BUTTON(&(iui_btn_t){
                            .label = "Cancel", .a11y_label = "Cancel review comment",
                            .variant = IUI_BTN_GHOST,
                            .on_click = wb_composer_on_cancel_btn, .ud = wb,
                        });
                        IUI_BUTTON(&(iui_btn_t){
                            .label = "Post", .a11y_label = "Post review comment",
                            .variant = IUI_BTN_SOLID,
                            .on_click = wb_composer_on_post_btn, .ud = wb,
                        });
                    }
                }
            }

            /* 6. Frosted Pin Thread Popover (Stonebreak Core) */
            wb->thread_box = iui_build_box(ctx, &(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_rem(0.85f), .w = iui_rem(24.0f),
                            .scroll_y = true, .clip_overflow = true, .auto_gutter = true },
                .style  = { .bg_tok = IUI_TOK_SURFACE_POPOVER, .border_tok = IUI_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .radius_rem = 0.85f,
                            .elev = IUI_ELEV_3, .inner_rim = 0.155f, .backdrop_blur = 20.0f },
                .role   = IUI_A11Y_ROLE_DIALOG, .a11y_label = "Review comment thread",
            });
            {
                iui_layout_in_t tli = *iui_node_get_layout(ctx, wb->thread_box);
                tli.display = IUI_DISPLAY_NONE;
                tli.pos     = IUI_POS_ABSOLUTE;
                iui_node_set_layout(ctx, wb->thread_box, &tli);
                iui_node_set_pointer_events(ctx, wb->thread_box, IUI_PE_AUTO);
            }
            IUI_INTO(wb->thread_box) {
                wb->thread_body = iui_build_col(ctx, &(iui_col_t){ .gap = iui_rem(0.50f), .w = iui_pct(100.0f) });
            }

            /* 7. Floating Comments Drawer / Popover (Stonebreak Core) */
            wb->drawer_box = iui_build_box(ctx, &(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_rem(0.85f), .w = iui_rem(26.0f) },
                .style  = { .bg_tok = IUI_TOK_SURFACE_POPOVER, .border_tok = IUI_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .radius_rem = 0.85f,
                            .elev = IUI_ELEV_3, .inner_rim = 0.155f, .backdrop_blur = 20.0f },
                .role   = IUI_A11Y_ROLE_DIALOG, .a11y_label = "Review comments list",
            });
            {
                iui_layout_in_t dli = *iui_node_get_layout(ctx, wb->drawer_box);
                dli.display = IUI_DISPLAY_NONE;
                dli.pos     = IUI_POS_ABSOLUTE;
                iui_node_set_layout(ctx, wb->drawer_box, &dli);
                iui_node_set_pointer_events(ctx, wb->drawer_box, IUI_PE_AUTO);
            }
            IUI_INTO(wb->drawer_box) {
                wb->drawer_body = iui_build_col(ctx, &(iui_col_t){ .gap = iui_rem(0.55f), .w = iui_pct(100.0f) });
            }
        }
    }

    if (wb->inspector && !iui_node_is_null(wb->toolbar_node)) {
        iui_inspector_set_ignore_root(wb->inspector, wb->toolbar_node);
    }

    iui_ctx_set_pointer_intercept(ctx, wb_comment_pointer_intercept, wb);
    (void)iui_effect_create(ctx, wb_sync_viewport_effect, wb);
    (void)iui_effect_create(ctx, wb_sync_insp_effect,     wb);
    (void)iui_effect_create(ctx, wb_sync_comment_effect,  wb);
    iui_node_on_layout(ctx, wb->stage_node, wb_on_stage_layout, wb);
    iui_node_on(ctx, wb->stage_node, IUI_EV_SCROLL,  true,  wb_on_stage_scroll_cap,   wb);
    iui_node_on(ctx, wb->stage_node, IUI_EV_CLICK,   true,  wb_on_stage_click_cap,    wb);
    iui_node_on(ctx, wb->stage_node, IUI_EV_CLICK,   false, wb_on_win_click_bubble,   wb);
    iui_node_on(ctx, wb->stage_node, IUI_EV_WHEEL,   false, wb_on_stage_wheel_bubble, wb);
    iui_node_on(ctx, root, IUI_EV_KEY_DOWN,      true,  wb_on_key_cap,           wb);
    iui_node_on(ctx, root, IUI_EV_POINTER_MOVE,  true,  wb_on_ptr_move_cap,      wb);
    iui_node_on(ctx, root, IUI_EV_POINTER_DOWN,  true,  wb_on_ptr_down_cap,      wb);
    iui_node_on(ctx, root, IUI_EV_POINTER_LEAVE, false, wb_on_ptr_leave,         wb);
    iui_node_on(ctx, root, IUI_EV_NAV_BACK,      false, wb_on_win_nav_bubble,    wb);
    iui_node_on(ctx, root, IUI_EV_NAV_FORWARD,   false, wb_on_win_nav_bubble,    wb);
    wb_init_inotify(wb);
    (void)wb_load_module(wb, false);
    wb_comments_update_pins_badge(wb);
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

static void wb_unquote_tail(const char *src, char *out, size_t cap) {
    if (!out || cap == 0u) return;
    out[0] = '\0';
    if (!src) return;
    while (*src && isspace((unsigned char)*src)) src++;
    size_t len = strlen(src);
    while (len > 0u && isspace((unsigned char)src[len - 1u])) len--;
    if (len >= 2u && ((src[0] == '"' && src[len - 1u] == '"') ||
                      (src[0] == '\'' && src[len - 1u] == '\''))) {
        src++;
        len -= 2u;
    }
    if (len >= cap) len = cap - 1u;
    memcpy(out, src, len);
    out[len] = '\0';
}

static void wb_settle_now(wb_host_t *wb) {
    if (!wb || !wb->ctx || iui_win_is_null(wb->win)) return;
    for (int i = 0; i < 2; i++) {
        iui_frame_begin(wb->ctx);
        iui_layout_solve(wb->ctx, wb->win);
        iui_frame_end(wb->ctx);
    }
}

static bool wb_on_ctl_cmd(iui_ctx_t *ctx, const char *line, iui_str_buf_t *resp, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !line) return false;

    if (strcmp(line, "comments") == 0 || strcmp(line, "comments --open") == 0) {
        bool only_open = (strstr(line, "--open") != NULL);
        wb->tree_change_gen++;
        wb_comments_sync_route(wb, false);
        char cur_r[128];
        wb_current_route(wb, cur_r, sizeof(cur_r));
        uint32_t open_n = wb_count_open_comments(wb);
        uint32_t emit_n = only_open ? open_n : wb->comment_count;

        char head[160];
        snprintf(head, sizeof(head),
                 "{\"ok\":true,\"count\":%u,\"open_count\":%u,\"route\":",
                 emit_n, open_n);
        iui_str_buf_set_cstr(resp, head);
        wb_json_escape(resp, cur_r);
        iui_str_buf_append_cstr(resp, ",\"comments\":[");
        uint32_t written = 0u;
        for (uint32_t i = 0u; i < wb->comment_count; i++) {
            if (only_open && wb->comments[i].resolved) continue;
            if (written > 0u) iui_str_buf_append_cstr(resp, ",");
            wb_append_comment_json(resp, &wb->comments[i]);
            written++;
        }
        iui_str_buf_append_cstr(resp, "]}\n");
        return true;
    }

    if (strncmp(line, "comment-add ", 12) == 0) {
        const char *p = line + 12;
        char *ep1 = NULL, *ep2 = NULL;
        double x = strtod(p, &ep1);
        double y = (ep1 && ep1 != p) ? strtod(ep1, &ep2) : 0.0;
        char note[512];
        wb_unquote_tail((ep2 && ep2 != ep1) ? ep2 : "", note, sizeof(note));
        if (!ep1 || ep1 == p || !ep2 || ep2 == ep1 || !note[0]) {
            iui_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"Usage: comment-add <x> <y> <text...>\"}\n");
            return true;
        }
        wb_settle_now(wb);
        /* Hit-test the hosted app underneath our comment overlay */
        bool had_ovl = iui_node_is_alive(ctx, wb->comment_overlay);
        if (had_ovl) iui_node_set_display(ctx, wb->comment_overlay, IUI_DISPLAY_NONE);
        iui_node_t hit = iui_hit_test(ctx, wb->win, (float)x, (float)y, NULL);
        if (had_ovl) iui_node_set_display(ctx, wb->comment_overlay, IUI_DISPLAY_FLEX);

        wb_comment_t meta;
        wb_capture_target_meta(wb, hit, (float)x, (float)y, &meta);
        wb_comment_t *added = wb_create_comment_from_meta(wb, &meta, note);
        wb_settle_now(wb);
        if (!added) {
            iui_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"failed to create comment\"}\n");
            return true;
        }
        char head[96];
        snprintf(head, sizeof(head), "{\"ok\":true,\"id\":%u,\"comment\":", added->id);
        iui_str_buf_set_cstr(resp, head);
        wb_append_comment_json(resp, added);
        iui_str_buf_append_cstr(resp, "}\n");
        return true;
    }

    if (strncmp(line, "comment-resolve ", 16) == 0) {
        const char *p = line + 16;
        char *ep = NULL;
        unsigned long id = strtoul(p, &ep, 10);
        if (!ep || ep == p || id == 0ul) {
            iui_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"Usage: comment-resolve <id> [reply...]\"}\n");
            return true;
        }
        wb_comment_t *c = wb_find_comment(wb, (uint32_t)id);
        if (!c) {
            iui_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"comment not found\"}\n");
            return true;
        }
        char reply[512];
        wb_unquote_tail(ep, reply, sizeof(reply));
        wb_comment_toggle_resolve_by_id(wb, (uint32_t)id, true, reply[0] ? reply : NULL);
        wb_settle_now(wb);
        char head[128];
        snprintf(head, sizeof(head),
                 "{\"ok\":true,\"id\":%lu,\"resolved\":true,\"open_count\":%u,\"reply\":",
                 id, wb_count_open_comments(wb));
        iui_str_buf_set_cstr(resp, head);
        wb_json_escape(resp, c->reply);
        iui_str_buf_append_cstr(resp, "}\n");
        return true;
    }

    if (strncmp(line, "comment-reopen ", 15) == 0) {
        const char *p = line + 15;
        char *ep = NULL;
        unsigned long id = strtoul(p, &ep, 10);
        if (!ep || ep == p || id == 0ul || !wb_find_comment(wb, (uint32_t)id)) {
            iui_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"comment not found\"}\n");
            return true;
        }
        wb_comment_toggle_resolve_by_id(wb, (uint32_t)id, false, NULL);
        wb_settle_now(wb);
        char out[128];
        snprintf(out, sizeof(out),
                 "{\"ok\":true,\"id\":%lu,\"resolved\":false,\"open_count\":%u}\n",
                 id, wb_count_open_comments(wb));
        iui_str_buf_set_cstr(resp, out);
        return true;
    }

    if (strncmp(line, "comment-delete ", 15) == 0) {
        const char *p = line + 15;
        char *ep = NULL;
        unsigned long id = strtoul(p, &ep, 10);
        if (!ep || ep == p || id == 0ul || !wb_comment_delete_by_id(wb, (uint32_t)id)) {
            iui_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"comment not found\"}\n");
            return true;
        }
        wb_settle_now(wb);
        char out[128];
        snprintf(out, sizeof(out),
                 "{\"ok\":true,\"id\":%lu,\"count\":%u,\"open_count\":%u}\n",
                 id, wb->comment_count, wb_count_open_comments(wb));
        iui_str_buf_set_cstr(resp, out);
        return true;
    }

    if (strcmp(line, "comment-clear") == 0) {
        wb->comment_count = 0u;
        wb_comments_close_thread(wb);
        (void)wb_comments_save(wb);
        wb_comments_rebuild_pins(wb);
        wb_comments_update_pins_badge(wb);
        if (wb->drawer_open) wb_comments_rebuild_drawer(wb);
        wb_settle_now(wb);
        iui_str_buf_set_cstr(resp, "{\"ok\":true,\"count\":0,\"open_count\":0}\n");
        return true;
    }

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
    if (!wb) return;
    if (wb->mod && wb->mod->on_route) {
        wb->mod->on_route(ctx, hash, wb->mod_state);
    }
    if (hash) wb_normalize_route(hash, wb->last_route, sizeof(wb->last_route));
    wb->tree_change_gen++;
    wb->pins_need_sync_frames = 2u;
    if (!wb->in_layout_cb && wb->ctx && !iui_win_is_null(wb->win)) {
        iui_frame_begin(wb->ctx);
        iui_layout_solve(wb->ctx, wb->win);
        iui_frame_end(wb->ctx);
    }
    wb_comments_sync_route(wb, true);
    wb_schedule_pin_sync(wb, true, true, 0u);
}

static bool wb_tick(iui_ctx_t *ctx, float dt_sec, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb) return false;
    bool wants = false;
    if (wb->mod && wb->mod->on_tick) {
        wants = wb->mod->on_tick(ctx, dt_sec, wb->mod_state);
    }
    if (wb->comment_count > 0u) {
        char cur[128];
        wb_current_route(wb, cur, sizeof(cur));
        bool route_changed = (strcmp(cur, wb->last_route) != 0);
        if (route_changed || wb->pins_need_sync_frames > 0u) {
            if (wb->pins_need_sync_frames > 0u) wb->pins_need_sync_frames--;
            wb->tree_change_gen++;
            if (!wb->in_layout_cb && ctx && !iui_win_is_null(wb->win)) {
                /* Settle newly mounted route/tab subtrees before resolving anchor rects */
                iui_layout_solve(ctx, wb->win);
            }
            wb_comments_sync_route(wb, route_changed);
            if (wb->pins_need_sync_frames > 0u) wants = true;
        } else if (wb->pin_view_count > 0u) {
            /* O(P) cached-handle rect & clip check (zero scene-graph walk, zero layout!) */
            wb_comments_position_pins(wb);
        }
    }
    return wants;
}

int igni_cmd_workbench(int argc, char **argv) {
    wb_host_t wb;
    memset(&wb, 0, sizeof(wb));
    wb.inotify_fd      = -1;
    wb.next_comment_id = 1u;
    snprintf(wb.comments_file, sizeof(wb.comments_file), ".igni-comments.json");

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
        } else if (strcmp(argv[i], "--comments-file") == 0 && i + 1 < argc) {
            snprintf(wb.comments_file, sizeof(wb.comments_file), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--live") == 0) {
            live_shorthand = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: igni workbench --module <path.so> [--watch <file_or_dir> ... --build-cmd \"<cmd>\"]\n"
                   "       [--comments-file PATH] [--ctl-sock PATH | --live] [--headless]\n"
                   "       [--size WxH] [--font-size N] [--dark|--light]\n"
                   "\nShortcuts:\n"
                   "  Ctrl+R         Rebuild & hot-reload .so in-place\n"
                   "  Ctrl+Shift+I   Toggle Element Inspector\n"
                   "  Ctrl+Shift+C   Toggle Inline Visual Review Comments mode\n"
                   "\nLive collaboration commands over --ctl-sock (via `igni ctl`):\n"
                   "  workbench-status                  Report loaded .so module, watch count, idle timers, reload count & errors\n"
                   "  reload                            Rebuild (if --build-cmd set) and hot-reload .so in-place\n"
                   "  route [hash]                      Read or navigate route inside hot-reloaded module\n"
                   "  comments [--open]                 List visual review comments & target element metadata as JSON\n"
                   "  comment-add <x> <y> <text...>     Drop a numbered review pin at (x, y) on the hosted element\n"
                   "  comment-resolve <id> [reply...]   Resolve review comment #id with optional agent reply\n"
                   "  comment-reopen <id>               Reopen resolved review comment #id\n"
                   "  comment-delete <id>               Delete review comment #id\n"
                   "  comment-clear                     Clear all review comments\n"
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
        .title            = "Ignite UI " IGNITE_UI_VERSION_TAG " — Hot-Reload Workbench",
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
    free(wb.comments);
    free(wb.pin_views);
    free(wb.mod_state);
    return rc;
}
