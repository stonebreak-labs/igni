#define _GNU_SOURCE
#include "igni_cmds.h"
#include <igni/igni.h>
#include <igni/core/ig_shader_transpile.h>
#include <igni/core/ig_workbench.h>
#include <igni/backends/wayland/ig_wayland.h>

#include <ctype.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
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
 * igni workbench — Igni Sub-Second .so Hot-Reload Host
 *
 * Zero-idle OS poll() inotify file & directory watcher (0% idle CPU, 0 polling timers!).
 *
 * Usage:
 *   igni workbench --module build/demo_mod.so
 *                  [--watch <file_or_dir> ... --build-cmd "make build/demo_mod.so"]
 *   igni workbench --shader shaders/my_fx.frag [--live]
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
    bool is_shader;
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
    char     ab_id[64];
    int32_t  ab_option_idx; /* -1 for normal comments */
    char     ab_option_label[64];
    char     shader_name[64];
} wb_comment_t;

#define WB_DIFF_MAX_OUTLINES 24u
#define WB_DIFF_MAX_TEXTS     4u
#define WB_DIFF_MAX_WORDS    96u
#define WB_DIFF_MAX_SPANS   128u
#define WB_SNAP_MAX_NODES  1024u

typedef enum {
    WB_DIFF_NONE      = 0,
    WB_DIFF_MODIFIED  = 1, /* text or style changed -> Cyan */
    WB_DIFF_ADDED     = 2, /* new node not in Baseline -> Green */
    WB_DIFF_MOVED     = 3, /* geometry delta > 2px -> Amber */
    WB_DIFF_SPOTLIGHT = 4  /* Original target spotlight -> Cyan */
} wb_diff_kind_t;

typedef struct {
    char    id[64];
    int32_t selected_idx;
    int32_t picked_idx;
    char    picked_label[64];
} wb_ab_saved_t;

typedef struct {
    ig_node_t node;
    uint64_t  path_hash;
    uint64_t  parent_hash;
    uint32_t  parent_snap_idx;
    uint8_t   kind;
    uint8_t   role;
    bool      has_chrome;   /* true if box has visible bg/border/elevation/blur */
    float     cx, cy, w, h; /* scroll-invariant stage-content coordinates */
    uint64_t  style_hash;
    uint64_t  text_hash;
    char      text[256];
} wb_snap_node_t;

typedef struct {
    wb_snap_node_t *nodes;
    uint32_t        count;
    uint32_t        cap;
} wb_snap_list_t;

typedef struct {
    ig_node_t      target_node;
    ig_node_t      box_node;
    wb_diff_kind_t kind;
    float          last_x, last_y, last_w, last_h;
    bool           last_vis;
} wb_diff_outline_t;

typedef struct {
    char old_text[256];
    char new_text[256];
} wb_text_diff_t;

typedef struct {
    uint32_t   comment_id;
    ig_node_t node;
    ig_node_t anchor_node;
    bool       anchor_resolved;
    uint32_t   resolve_gen;
    float      last_x;
    float      last_y;
    bool       last_vis;
} wb_pin_view_t;

typedef struct {
    char                          so_path[512];
    char                          shader_path[512];
    char                          stage_dir[256];
    char                          loaded_copy[512];
    wb_watch_entry_t              watches[WB_MAX_WATCHES];
    uint32_t                      watch_count;
    char                          build_cmd[512];
    char                          ctl_sock[256];
    char                          comments_file[512];
    char                          ab_file[512];
    int                           inotify_fd;
    int                           sig_pipe[2];
    bool                          sig_reinstalled;
    ig_timer_t                   debounce_timer;
    bool                          pending_src_rebuild;
    bool                          pending_so_reload;
    bool                          pending_shader_reload;
    ig_sig_t                      shader_animate_sig;
    ig_doc_t                      shader_doc;

    void                         *dl_handle;
    const ig_workbench_module_t *mod;
    void                         *mod_state;
    uint32_t                      mod_state_size;
    struct timespec               last_mtime;
    uint32_t                      reload_gen;
    double                        last_reload_ms;
    char                          last_err[256];
    char                          build_err[512];

    ig_wl_backend_t             *be;
    ig_ctx_t                    *ctx;
    ig_win_t                     win;
    ig_node_t                    toolbar_node;
    ig_node_t                    stage_wrap;
    ig_node_t                    stage_node;
    ig_node_t                    stage_content;
    ig_scope_t                   mod_scope;
    ig_sig_t                     status_sig;
    ig_sig_t                     has_err_sig;
    ig_sig_t                     err_txt_sig;
    ig_sig_t                     bp_sig;
    ig_sig_t                     zoom_sig;
    ig_sig_t                     insp_label_sig;
    ig_node_t                    insp_btn;
    bool                          syncing_zoom;
    ig_inspector_t              *inspector;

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

    ig_sig_t                     comment_mode_sig;
    ig_sig_t                     comment_label_sig;
    ig_sig_t                     pins_label_sig;
    ig_sig_t                     composer_ctx_sig;
    ig_node_t                    comment_btn;
    ig_node_t                    pins_btn;

    ig_node_t                    comment_overlay;
    ig_node_t                    pins_layer;
    ig_node_t                    comment_hl_box;
    ig_node_t                    comment_hl_tag;
    ig_node_t                    comment_hl_tag_txt;
    ig_node_t                    draft_pin;
    ig_node_t                    composer_box;
    ig_node_t                    composer_tf;
    ig_doc_t                     composer_doc;
    ig_node_t                    thread_box;
    ig_node_t                    thread_body;
    ig_node_t                    drawer_box;
    ig_node_t                    drawer_body;
    ig_scope_t                   pins_scope;
    ig_scope_t                   thread_scope;
    ig_scope_t                   drawer_scope;
    ig_node_t                    comment_hovered;

    wb_comment_t                  draft_meta;
    float                         draft_click_x;
    float                         draft_click_y;
    float                         drawer_last_x;
    float                         drawer_last_y;
    float                         drawer_last_w;
    float                         drawer_last_max_h;
    bool                          drawer_last_open;

    /* Live scroll & route/subtree pin synchronization */
    ig_node_t                    scroll_watch_nodes[32];
    uint32_t                      scroll_watch_count;
    uint32_t                      tree_change_gen;
    uint32_t                      pending_jump_cid;
    uint8_t                       pins_need_sync_frames;
    bool                          pin_sync_posted;
    bool                          pin_sync_force_rebuild;
    bool                          pin_sync_needs_layout;
    bool                          in_layout_cb;

    /* Native Workbench A/B Review Mode */
    wb_ab_saved_t                 ab_saved[IG_AB_MAX_ITEMS];
    uint32_t                      ab_saved_count;
    int32_t                       ab_saved_active_idx;
    bool                          ab_saved_applied;
    int32_t                       drawer_tab; /* 0 = Review, 1 = Pins, 2 = Shaders */
    int32_t                       drawer_tab_map[3];
    uint32_t                      drawer_tab_count;
    ig_sig_t                      drawer_tab_sig;
    ig_sig_t                      review_label_sig;
    ig_node_t                     review_btn;
    ig_sig_t                      shaders_label_sig;
    ig_node_t                     shaders_btn;
    uint32_t                      shaders_last_count;
    int32_t                       sh_selected_idx;
    bool                          sh_isolated;
    char                          sh_isolated_name[64];
    ig_sig_t                      sh_stage_mode_sig;
    ig_node_t                     sh_iso_wrap;
    ig_scope_t                    sh_iso_scope;
    ig_node_t                     sh_iso_canvas;
    ig_sig_t                      sh_drs_en_sig;
    ig_sig_t                      sh_drs_scale_sig;
    ig_sig_t                      sh_param_sigs[8];
    float                         sh_param_defaults[8];
    uint32_t                      sh_param_loaded_id;
    ig_doc_t                      sh_editor_doc;
    char                          sh_editor_src_path[256];
    char                          sh_orig_glsl[16384];
    bool                          sh_peeking_orig;
    bool                          sh_syncing_ui;
    char                          sh_diag_summary[160];
    char                          sh_diag_lines[4][192];
    uint32_t                      sh_diag_count;
    bool                          sh_diag_ok;
    bool                          ab_auto_opened;
    char                          ab_last_first_id[64];
    bool                          ab_peeking;
    bool                          ab_pin_tag_mode;
    bool                          reopen_review_after_pin;
    ig_sig_t                      composer_ab_sig;
    ig_node_t                     composer_ab_row;

    ig_node_t                     diff_layer;
    ig_scope_t                    diff_scope;
    wb_diff_outline_t             diff_outlines[WB_DIFF_MAX_OUTLINES];
    uint32_t                      diff_outline_count;
    wb_snap_list_t                ab_base_snap;
    bool                          ab_base_valid;
    char                          ab_base_item_id[64];
    char                          ab_base_route[128];
    int32_t                       ab_base_stage_w;
    int32_t                       ab_base_stage_h;
    int32_t                       ab_base_rem_x10;
    bool                          ab_base_dark;
    int32_t                       ab_base_preset;
    uint32_t                      ab_base_reload_gen;

    uint32_t                      ab_diff_modified;
    uint32_t                      ab_diff_added;
    uint32_t                      ab_diff_moved;
    char                          ab_diff_summary[128];
    wb_text_diff_t                ab_text_diffs[WB_DIFF_MAX_TEXTS];
    uint32_t                      ab_text_diff_count;
    bool                          ab_sync_posted;
    bool                          ab_sync_want_scroll;
    bool                          ab_sync_want_diff;
    bool                          ab_sync_want_drawer;
} wb_host_t;

typedef struct {
    wb_host_t *wb;
    uint32_t   comment_id;
} wb_comment_cb_ud_t;

typedef struct {
    wb_host_t *wb;
    uint32_t   item_idx;
    int32_t    option_idx;
} wb_ab_opt_cb_ud_t;

static void wb_json_escape(ig_str_buf_t *out, const char *s);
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
static void wb_ab_load(wb_host_t *wb);
static bool wb_ab_save(const wb_host_t *wb);
static void wb_ab_apply_saved(wb_host_t *wb);
static void wb_ab_update_review_pill(wb_host_t *wb);
static void wb_ab_position_diff_outlines(wb_host_t *wb);
static void wb_ab_compute_diff(wb_host_t *wb);
static void wb_ab_set_diff_visible(wb_host_t *wb, bool visible);
static void wb_ab_scroll_to_active(wb_host_t *wb);
static void wb_ab_schedule_sync(wb_host_t *wb, bool want_diff, bool want_scroll, bool want_drawer);
static void wb_ab_jump_to(wb_host_t *wb, uint32_t item_idx, int32_t opt_idx_or_neg1, bool open_review);
static void wb_ab_end_peek(wb_host_t *wb);
static void wb_ab_toggle_review_sidebar(wb_host_t *wb);
static int32_t wb_ab_resolve_id_or_idx(const ig_ctx_t *ctx, const char *tok);
static void wb_shaders_update_pill(wb_host_t *wb);
static void wb_shader_set_isolated(wb_host_t *wb, int32_t idx_or_neg1);
static int32_t wb_shader_resolve_token(const ig_ctx_t *ctx, const char *tok);
static void wb_render_shaders_tab(wb_host_t *wb, float list_max_h);
static void wb_on_shaders_btn(ig_ev_t *ev, void *ud);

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
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb && wb->be) wb->be->running = false;
}

static double wb_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

static bool wb_ensure_stage_dir(wb_host_t *wb) {
    if (!wb) return false;
    if (wb->stage_dir[0]) return true;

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
                snprintf(wb->stage_dir, sizeof(wb->stage_dir), "%s", tmpl);
                return true;
            }
        }
    }

    char tmpl[256];
    snprintf(tmpl, sizeof(tmpl), "/tmp/igni-wb-XXXXXX");
    if (!mkdtemp(tmpl)) return false;
    (void)chmod(tmpl, 0700);
    snprintf(wb->stage_dir, sizeof(wb->stage_dir), "%s", tmpl);
    return true;
}

static bool wb_stage_so_copy(wb_host_t *wb, const char *src, char *out_path, size_t out_cap) {
    if (!wb || !src || !out_path || out_cap < 32u) return false;
    if (!wb_ensure_stage_dir(wb)) return false;

    int wn = snprintf(out_path, out_cap, "%s/gen_%u_XXXXXX.so",
                      wb->stage_dir, wb->reload_gen + 1u);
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

static const char *wb_path_base(const char *path) {
    if (!path || !path[0]) return "Workbench";
    const char *slash = strrchr(path, '/');
    return (slash && slash[1]) ? (slash + 1) : path;
}

static char *wb_read_shader_file(const char *path, size_t *out_len) {
    if (out_len) *out_len = 0u;
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 0L || sz > 4L * 1024L * 1024L) { fclose(fp); return NULL; }
    rewind(fp);
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return NULL; }
    size_t nr = (sz > 0L) ? fread(buf, 1u, (size_t)sz, fp) : 0u;
    fclose(fp);
    buf[nr] = '\0';
    if (out_len) *out_len = nr;
    return buf;
}

static void wb_update_status(wb_host_t *wb) {
    char buf[256];
    if (wb->build_err[0]) {
        snprintf(buf, sizeof(buf), "%s | Gen #%u",
                 wb->shader_path[0] ? "SHADER ERR" : "BUILD ERR", wb->reload_gen);
        ig_sig_set_bool(wb->ctx, wb->has_err_sig, true);
        ig_sig_set_str(wb->ctx, wb->err_txt_sig, wb->build_err);
    } else if (wb->last_err[0]) {
        snprintf(buf, sizeof(buf), "ERR: %.200s", wb->last_err);
        ig_sig_set_bool(wb->ctx, wb->has_err_sig, true);
        ig_sig_set_str(wb->ctx, wb->err_txt_sig, wb->last_err);
    } else {
        const char *title = (wb->mod && wb->mod->title) ? wb->mod->title
                          : (wb->shader_path[0] ? wb_path_base(wb->shader_path) : "Workbench");
        snprintf(buf, sizeof(buf), "%.120s  |  Gen #%u (%.2f ms)",
                 title, wb->reload_gen, wb->last_reload_ms);
        ig_sig_set_bool(wb->ctx, wb->has_err_sig, false);
        ig_sig_set_str(wb->ctx, wb->err_txt_sig, "");
    }
    ig_sig_set_str(wb->ctx, wb->status_sig, buf);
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
    if (!wb_stage_so_copy(wb, wb->so_path, copy_path, sizeof(copy_path))) {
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

    ig_workbench_entry_fn entry = NULL;
    *(void **)(&entry) = dlsym(h, "ig_workbench_entry");
    if (!entry) {
        snprintf(wb->last_err, sizeof(wb->last_err), "Missing symbol ig_workbench_entry");
        dlclose(h);
        unlink(copy_path);
        wb_update_status(wb);
        return false;
    }

    const ig_workbench_module_t *m = entry();
    if (!m || m->abi_version != IGNI_WORKBENCH_ABI_VERSION) {
        snprintf(wb->last_err, sizeof(wb->last_err), "ABI mismatch (got %u, want %u)",
                 m ? m->abi_version : 0u, IGNI_WORKBENCH_ABI_VERSION);
        dlclose(h);
        unlink(copy_path);
        wb_update_status(wb);
        return false;
    }

    bool was_sh_iso = wb->sh_isolated;
    char prev_sh_iso_name[64];
    snprintf(prev_sh_iso_name, sizeof(prev_sh_iso_name), "%s", wb->sh_isolated_name);
    if (wb->sh_isolated) {
        wb_shader_set_isolated(wb, -1);
    }

    if (!ig_scope_is_null(wb->mod_scope)) {
        ig_scope_dispose(wb->ctx, wb->mod_scope);
        wb->mod_scope = IG_SCOPE_NULL;
    }
    ig_node_clear_children(wb->ctx, wb->stage_content);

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

    wb->mod_scope = ig_scope_create(wb->ctx, ig_scope_current(wb->ctx));
    ig_scope_push(wb->ctx, wb->mod_scope);
    ig_ab_begin_reload(wb->ctx);
    if (fresh_state && m->on_init) m->on_init(wb->ctx, wb->mod_state);
    if (is_reload && m->on_reload) m->on_reload(wb->ctx, wb->mod_state, wb->reload_gen);
    if (m->on_mount) {
        ig_builder_push(wb->ctx, wb->stage_content);
        m->on_mount(wb->ctx, wb->stage_content, wb->mod_state);
        ig_builder_pop(wb->ctx);
    }
    ig_scope_pop(wb->ctx);
    ig_ab_end_reload(wb->ctx);

    if (wb->ab_peeking) wb->ab_peeking = false;
    wb->ab_base_valid = false;
    uint32_t ab_n = ig_ab_count(wb->ctx);
    ig_ab_item_info_t ab_first;
    bool ab_deck_changed = (ab_n > 0u && ig_ab_item_info(wb->ctx, 0u, &ab_first) &&
                            strcmp(wb->ab_last_first_id, ab_first.id) != 0);
    if (ab_n > 0u && !wb->ab_saved_applied) {
        wb_ab_apply_saved(wb);
    }
    wb_ab_update_review_pill(wb);
    if (ab_n > 0u && (!wb->ab_auto_opened || ab_deck_changed)) {
        wb->ab_auto_opened = true;
        if (ab_deck_changed) snprintf(wb->ab_last_first_id, sizeof(wb->ab_last_first_id), "%s", ab_first.id);
        int32_t ai = ig_ab_active_idx(wb->ctx);
        uint32_t target_idx = (ai >= 0 && (uint32_t)ai < ab_n) ? (uint32_t)ai : 0u;
        wb_ab_jump_to(wb, target_idx, -1, true);
    } else if (ab_n > 0u) {
        wb_ab_schedule_sync(wb, true, false, wb->drawer_open && wb->drawer_tab == 0);
    } else {
        wb->ab_auto_opened = false;
        wb->ab_last_first_id[0] = '\0';
        if (wb->drawer_open && wb->drawer_tab == 0) {
            wb->drawer_tab = 1;
            wb_comments_rebuild_drawer(wb);
        }
        wb_ab_set_diff_visible(wb, false);
    }

    if (wb->inspector && ig_inspector_is_enabled(wb->inspector)) {
        ig_node_t pin = ig_inspector_pinned(wb->inspector);
        if (!ig_node_is_null(pin) && !ig_node_is_alive(wb->ctx, pin)) {
            ig_inspector_pin(wb->inspector, IG_NODE_NULL);
        }
    }

    if (is_reload && !ig_node_is_null(wb->comment_overlay)) {
        wb->tree_change_gen++;
        wb->pins_need_sync_frames = 2u;
        wb_comments_rebuild_pins(wb);
        wb_schedule_pin_sync(wb, true, true, 0u);
    }

    wb_shaders_update_pill(wb);
    if (was_sh_iso && prev_sh_iso_name[0]) {
        int32_t sidx = wb_shader_resolve_token(wb->ctx, prev_sh_iso_name);
        if (sidx >= 0) wb_shader_set_isolated(wb, sidx);
    }
    if (wb->drawer_open && wb->drawer_tab == 2) {
        wb_comments_rebuild_drawer(wb);
    }

    wb_update_status(wb);
    return true;
}

static void wb_on_shader_status(ig_ctx_t *ctx, bool ok, const char *err_code,
                                const char *err_msg, void *ud) {
    (void)ctx;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb) return;
    if (ok) {
        wb->build_err[0] = '\0';
        wb->last_err[0]  = '\0';
    } else {
        if (err_code && err_code[0] && err_msg && err_msg[0]) {
            snprintf(wb->build_err, sizeof(wb->build_err), "%s %s", err_code, err_msg);
        } else if (err_msg && err_msg[0]) {
            snprintf(wb->build_err, sizeof(wb->build_err), "%s", err_msg);
        } else if (err_code && err_code[0]) {
            snprintf(wb->build_err, sizeof(wb->build_err), "%s", err_code);
        } else {
            snprintf(wb->build_err, sizeof(wb->build_err), "Shader compilation failed");
        }
        for (size_t i = 0u; wb->build_err[i]; i++) {
            if (wb->build_err[i] == '\r' || wb->build_err[i] == '\n') wb->build_err[i] = ' ';
        }
    }
    wb_update_status(wb);
}

static void wb_shader_doc_cleanup(void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !wb->ctx || ig_doc_is_null(wb->shader_doc)) return;
    ig_doc_destroy(wb->ctx, wb->shader_doc);
    wb->shader_doc = IG_DOC_NULL;
}

static bool wb_load_shader(wb_host_t *wb, bool is_reload) {
    if (!wb || !wb->ctx || !wb->shader_path[0]) return false;
    double t0 = wb_now_ms();

    struct stat st;
    if (stat(wb->shader_path, &st) != 0) {
        snprintf(wb->last_err, sizeof(wb->last_err), "Waiting for %.200s", wb->shader_path);
        wb_update_status(wb);
        return false;
    }

    size_t src_len = 0u;
    char *src = wb_read_shader_file(wb->shader_path, &src_len);
    if (!src) {
        snprintf(wb->last_err, sizeof(wb->last_err), "Failed to read %.200s", wb->shader_path);
        wb_update_status(wb);
        return false;
    }

    if (!ig_scope_is_null(wb->mod_scope)) {
        ig_scope_dispose(wb->ctx, wb->mod_scope);
        wb->mod_scope = IG_SCOPE_NULL;
    }
    ig_node_clear_children(wb->ctx, wb->stage_content);

    if (ig_sig_is_null(wb->shader_animate_sig)) {
        wb->shader_animate_sig = ig_sig_bool(wb->ctx, true);
    }

    wb->last_mtime = st.st_mtim;
    wb->reload_gen++;
    wb->last_err[0]  = '\0';
    wb->build_err[0] = '\0';

    const char *fname = wb_path_base(wb->shader_path);
    char pg_title[160];
    snprintf(pg_title, sizeof(pg_title), "Shader — %.120s", fname);
    char sh_name[128];
    snprintf(sh_name, sizeof(sh_name), "wb.shader.%u", wb->reload_gen);

    wb->mod_scope = ig_scope_create(wb->ctx, ig_scope_current(wb->ctx));
    ig_scope_push(wb->ctx, wb->mod_scope);
    ig_doc_t empty_doc = IG_DOC_NULL;
    if (src_len == 0u) {
        empty_doc = ig_doc_create(wb->ctx, "");
        wb->shader_doc = empty_doc;
        ig_on_cleanup(wb->ctx, wb_shader_doc_cleanup, wb);
    }
    IG_MOUNT(wb->ctx, wb->stage_content) {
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
                .animate_sig  = wb->shader_animate_sig,
                .on_status    = wb_on_shader_status,
                .on_status_ud = wb,
                .auto_compile = true,
                .w            = ig_pct(100.0f),
                .h            = ig_pct(100.0f),
                .radius_rem   = 0.65f,
                .a11y_label   = "Workbench live shader playground",
            });
        }
    }
    ig_scope_pop(wb->ctx);
    free(src);

    wb->last_reload_ms = wb_now_ms() - t0;

    if (wb->inspector && ig_inspector_is_enabled(wb->inspector)) {
        ig_node_t pin = ig_inspector_pinned(wb->inspector);
        if (!ig_node_is_null(pin) && !ig_node_is_alive(wb->ctx, pin)) {
            ig_inspector_pin(wb->inspector, IG_NODE_NULL);
        }
    }

    if (is_reload && !ig_node_is_null(wb->comment_overlay)) {
        wb->tree_change_gen++;
        wb->pins_need_sync_frames = 2u;
        wb_comments_rebuild_pins(wb);
        wb_schedule_pin_sync(wb, true, true, 0u);
    }

    wb_update_status(wb);
    return true;
}

static bool wb_reload_active(wb_host_t *wb, bool is_reload) {
    if (!wb) return false;
    if (wb->shader_path[0]) return wb_load_shader(wb, is_reload);
    return wb_load_module(wb, is_reload);
}

static bool wb_name_is_c_or_h(const char *name) {
    if (!name || !name[0] || name[0] == '.') return false;
    size_t n = strlen(name);
    if (n < 3u) return false;
    return (name[n - 2u] == '.' && (name[n - 1u] == 'c' || name[n - 1u] == 'h'));
}

static void wb_add_watch_entry(wb_host_t *wb, const char *path, bool is_so, bool is_shader) {
    if (!wb || !path || !path[0] || wb->watch_count >= WB_MAX_WATCHES) return;
    wb_watch_entry_t *e = &wb->watches[wb->watch_count++];
    memset(e, 0, sizeof(*e));
    e->wd        = -1;
    e->is_so     = is_so;
    e->is_shader = is_shader;
    snprintf(e->path, sizeof(e->path), "%s", path);
}

static void wb_init_inotify(wb_host_t *wb) {
    wb->inotify_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (wb->inotify_fd < 0) return;

    /* Watch output .so or live .frag parent directory (catches atomic vim/neovim/helix saves) */
    if (wb->so_path[0])     wb_add_watch_entry(wb, wb->so_path, true, false);
    if (wb->shader_path[0]) wb_add_watch_entry(wb, wb->shader_path, false, true);

    for (uint32_t i = 0u; i < wb->watch_count; i++) {
        wb_watch_entry_t *e = &wb->watches[i];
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

static void wb_debounce_fire(ig_ctx_t *ctx, void *ud) {
    (void)ctx;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb) return;
    wb->debounce_timer = IG_TIMER_NULL;
    bool do_build  = wb->pending_src_rebuild;
    bool do_reload = wb->pending_so_reload;
    bool do_shader = wb->pending_shader_reload;
    wb->pending_src_rebuild   = false;
    wb->pending_so_reload     = false;
    wb->pending_shader_reload = false;

    if (do_shader && wb->shader_path[0]) {
        (void)wb_load_shader(wb, wb->reload_gen > 0u);
        return;
    }
    if (do_build) {
        if (wb_run_build_cmd(wb)) {
            (void)wb_reload_active(wb, wb->mod != NULL || wb->reload_gen > 0u);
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
                    if (e->is_shader) {
                        if (strcmp(ev->name, e->base) == 0) {
                            wb->pending_shader_reload = true;
                            matched = true;
                        }
                    } else if (e->is_so) {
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
        if (!ig_timer_is_alive(wb->ctx, wb->debounce_timer)) {
            wb->debounce_timer = IG_TIMER_NULL;
        } else {
            ig_timer_cancel(wb->ctx, wb->debounce_timer);
        }
        /* Short one-shot debounce on actual file save only -> 0 timers & 0% CPU at idle! */
        uint32_t delay_ms = wb->pending_shader_reload ? 10u : 40u;
        wb->debounce_timer = ig_timer_after(wb->ctx, delay_ms, wb_debounce_fire, wb);
    }
}

/* ==================== Inline Visual Review Comments (Figma-Style Pins) ==================== */

static const char *wb_kind_name(ig_node_kind_t k) {
    switch (k) {
        case IG_NODE_BOX:    return "box";
        case IG_NODE_TEXT:   return "text";
        case IG_NODE_ICON:   return "icon";
        case IG_NODE_IMAGE:  return "image";
        case IG_NODE_VECTOR: return "vector";
        case IG_NODE_CUSTOM: return "custom";
        case IG_NODE_SHADER: return "shader";
        default:              return "box";
    }
}

static bool wb_node_is_descendant(const ig_ctx_t *ctx, ig_node_t node, ig_node_t ancestor) {
    if (!ctx || ig_node_is_null(node) || ig_node_is_null(ancestor)) return false;
    ig_node_t cur = node;
    for (int depth = 0; depth < 256 && !ig_node_is_null(cur); depth++) {
        if (ig_node_eq(cur, ancestor)) return true;
        cur = ig_node_parent(ctx, cur);
    }
    return false;
}

static bool wb_role_is_interactive_target(ig_a11y_role_t r) {
    switch (r) {
        case IG_A11Y_ROLE_BUTTON:
        case IG_A11Y_ROLE_CHECKBOX:
        case IG_A11Y_ROLE_SWITCH:
        case IG_A11Y_ROLE_RADIO:
        case IG_A11Y_ROLE_SLIDER:
        case IG_A11Y_ROLE_TEXTBOX:
        case IG_A11Y_ROLE_TAB:
        case IG_A11Y_ROLE_LINK:
        case IG_A11Y_ROLE_MENUITEM:
        case IG_A11Y_ROLE_TREEITEM:
        case IG_A11Y_ROLE_COMBOBOX:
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
        const char *hr = ig_ctx_history_current(wb->ctx);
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

static ig_node_t wb_resolve_semantic_target(const wb_host_t *wb, ig_node_t hit) {
    if (!wb || !wb->ctx || ig_node_is_null(hit)) return hit;
    ig_a11y_info_t ai;
    memset(&ai, 0, sizeof(ai));
    (void)ig_a11y_get_info(wb->ctx, hit, &ai);
    if (wb_role_is_interactive_target(ai.role)) return hit;

    ig_node_t cur = ig_node_parent(wb->ctx, hit);
    for (int hop = 0; hop < 3 && !ig_node_is_null(cur); hop++) {
        if (ig_node_eq(cur, wb->stage_content) || ig_node_eq(cur, wb->stage_node)) break;
        memset(&ai, 0, sizeof(ai));
        if (ig_a11y_get_info(wb->ctx, cur, &ai) && wb_role_is_interactive_target(ai.role)) {
            return cur;
        }
        cur = ig_node_parent(wb->ctx, cur);
    }
    return hit;
}

static void wb_extract_node_identity(const ig_ctx_t *ctx, ig_node_t node,
                                     char *out_kind, size_t kind_cap,
                                     char *out_role, size_t role_cap,
                                     char *out_label, size_t label_cap) {
    ig_node_kind_t k = ig_node_kind(ctx, node);
    snprintf(out_kind, kind_cap, "%s", wb_kind_name(k));

    ig_a11y_info_t ai;
    memset(&ai, 0, sizeof(ai));
    (void)ig_a11y_get_info(ctx, node, &ai);
    const char *rname = (ai.role != IG_A11Y_ROLE_NONE)
                      ? ig_a11y_role_name(ai.role)
                      : (k == IG_NODE_TEXT ? "text" : "region");
    snprintf(out_role, role_cap, "%s", rname ? rname : "none");

    ig_str_buf_t lbuf;
    ig_str_buf_init(&lbuf, ig_alloc_default());
    (void)ig_a11y_effective_label(ctx, node, &lbuf);
    const char *raw = ig_str_buf_cstr(&lbuf);
    if ((!raw || !raw[0]) && k == IG_NODE_TEXT) {
        raw = ig_node_get_text(ctx, node);
    }
    wb_sanitize_short(raw ? raw : "", out_label, label_cap, 96u);
    ig_str_buf_free(&lbuf);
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

static void wb_capture_target_meta(const wb_host_t *wb, ig_node_t raw_target,
                                   float click_x, float click_y, wb_comment_t *out) {
    memset(out, 0, sizeof(*out));
    out->ab_option_idx = -1;
    wb_current_route(wb, out->route, sizeof(out->route));

    /* Auto-tag pins dropped in Review mode with active A/B item & option */
    if (wb && wb->ctx && ig_ab_count(wb->ctx) > 0u &&
        (wb->ab_pin_tag_mode || (wb->drawer_open && wb->drawer_tab == 0))) {
        int32_t ai = ig_ab_active_idx(wb->ctx);
        ig_ab_item_info_t info;
        if (ai >= 0 && ig_ab_item_info(wb->ctx, (uint32_t)ai, &info)) {
            int32_t opt = wb->ab_peeking ? 0 : info.selected_idx;
            if (opt < 0 || (uint32_t)opt >= info.option_count) opt = 0;
            snprintf(out->ab_id, sizeof(out->ab_id), "%s", info.id);
            out->ab_option_idx = opt;
            snprintf(out->ab_option_label, sizeof(out->ab_option_label), "%s", info.options[opt]);
        }
    }

    /* Auto-tag pins dropped in Shaders tab or Isolated Stage with active shader name */
    if (wb && wb->ctx && ig_shader_count(wb->ctx) > 0u &&
        (wb->sh_isolated || (wb->drawer_open && wb->drawer_tab == 2))) {
        ig_shader_info_t sinfo;
        uint32_t sidx = (wb->sh_selected_idx >= 0) ? (uint32_t)wb->sh_selected_idx : 0u;
        if (ig_shader_get_info(wb->ctx, sidx, &sinfo) && sinfo.name && sinfo.name[0]) {
            snprintf(out->shader_name, sizeof(out->shader_name), "%s", sinfo.name);
        }
    }

    const ig_tokens_t *tok = wb->ctx ? ig_ctx_tokens(wb->ctx) : NULL;
    float ww = 960.0f, wh = 680.0f;
    if (wb->ctx && !ig_win_is_null(wb->win)) ig_win_size(wb->ctx, wb->win, &ww, &wh);
    out->dark    = tok ? tok->is_dark : true;
    out->win_w   = ww;
    out->win_h   = wh;
    out->font_px = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;

    ig_rect_t sr = ig_node_rect(wb->ctx, wb->stage_node);
    out->stage_x = click_x - sr.x;
    out->stage_y = click_y - sr.y;

    ig_node_t target = wb_resolve_semantic_target(wb, raw_target);
    if (!ig_node_is_null(target) && ig_node_is_alive(wb->ctx, target)) {
        wb_extract_node_identity(wb->ctx, target,
                                 out->target_kind, sizeof(out->target_kind),
                                 out->target_role, sizeof(out->target_role),
                                 out->target_label, sizeof(out->target_label));
        ig_rect_t r = ig_node_rect(wb->ctx, target);
        out->target_rect[0] = r.x;
        out->target_rect[1] = r.y;
        out->target_rect[2] = r.w;
        out->target_rect[3] = r.h;
        float rx = (r.w > 1.0f) ? ((click_x - r.x) / r.w) : 0.5f;
        float ry = (r.h > 1.0f) ? ((click_y - r.y) / r.h) : 0.5f;
        out->rel_x = ig_clampf(rx, 0.0f, 1.0f);
        out->rel_y = ig_clampf(ry, 0.0f, 1.0f);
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

static void wb_append_comment_json(ig_str_buf_t *out, const wb_comment_t *c) {
    char num[256];
    snprintf(num, sizeof(num),
             "{\"id\":%u,\"resolved\":%s,\"route\":",
             c->id, c->resolved ? "true" : "false");
    ig_str_buf_append_cstr(out, num);
    wb_json_escape(out, c->route);

    snprintf(num, sizeof(num),
             ",\"dark\":%s,\"viewport\":{\"w\":%.1f,\"h\":%.1f,\"font_px\":%.1f},"
             "\"target\":{\"kind\":",
             c->dark ? "true" : "false",
             (double)c->win_w, (double)c->win_h, (double)c->font_px);
    ig_str_buf_append_cstr(out, num);
    wb_json_escape(out, c->target_kind);
    ig_str_buf_append_cstr(out, ",\"role\":");
    wb_json_escape(out, c->target_role);
    ig_str_buf_append_cstr(out, ",\"label\":");
    wb_json_escape(out, c->target_label);

    snprintf(num, sizeof(num),
             ",\"rect\":[%.1f,%.1f,%.1f,%.1f]},"
             "\"anchor\":{\"rel_x\":%.3f,\"rel_y\":%.3f,\"stage_x\":%.1f,\"stage_y\":%.1f},"
             "\"text\":",
             (double)c->target_rect[0], (double)c->target_rect[1],
             (double)c->target_rect[2], (double)c->target_rect[3],
             (double)c->rel_x, (double)c->rel_y,
             (double)c->stage_x, (double)c->stage_y);
    ig_str_buf_append_cstr(out, num);
    wb_json_escape(out, c->text);
    ig_str_buf_append_cstr(out, ",\"reply\":");
    wb_json_escape(out, c->reply);
    ig_str_buf_append_cstr(out, ",\"snapshot_path\":");
    wb_json_escape(out, c->snapshot_path);
    if (c->ab_id[0]) {
        ig_str_buf_append_cstr(out, ",\"ab_id\":");
        wb_json_escape(out, c->ab_id);
        snprintf(num, sizeof(num), ",\"ab_option_idx\":%d,\"ab_option_label\":", c->ab_option_idx);
        ig_str_buf_append_cstr(out, num);
        wb_json_escape(out, c->ab_option_label);
    }
    if (c->shader_name[0]) {
        ig_str_buf_append_cstr(out, ",\"shader\":");
        wb_json_escape(out, c->shader_name);
    }
    ig_str_buf_append_cstr(out, "}");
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

static bool wb_comments_save(const wb_host_t *wb) {
    if (!wb || !wb->comments_file[0]) return false;
    ig_str_buf_t out;
    ig_str_buf_init(&out, ig_alloc_default());

    char head[128];
    snprintf(head, sizeof(head), "{\"version\":1,\"next_id\":%u,\"comments\":[",
             wb->next_comment_id ? wb->next_comment_id : 1u);
    ig_str_buf_set_cstr(&out, head);
    for (uint32_t i = 0u; i < wb->comment_count; i++) {
        if (i > 0u) ig_str_buf_append_cstr(&out, ",");
        wb_append_comment_json(&out, &wb->comments[i]);
    }
    ig_str_buf_append_cstr(&out, "]}\n");

    bool ok = wb_write_file_atomic(wb->comments_file, ig_str_buf_cstr(&out), out.len);
    ig_str_buf_free(&out);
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
    c->rel_x         = 0.5f;
    c->rel_y         = 0.5f;
    c->ab_option_idx = -1;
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
        } else if (strcmp(key, "ab_id") == 0) {
            if (!wb_j_str(p, c->ab_id, sizeof(c->ab_id))) return false;
        } else if (strcmp(key, "ab_option_idx") == 0) {
            double dv = -1.0;
            if (!wb_j_num(p, &dv)) return false;
            c->ab_option_idx = (int32_t)dv;
        } else if (strcmp(key, "ab_option_label") == 0) {
            if (!wb_j_str(p, c->ab_option_label, sizeof(c->ab_option_label))) return false;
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

static void wb_scroll_watch_noop(ig_ev_t *ev, void *ud) {
    (void)ev; (void)ud;
}

/*
 * Attach a scope-owned IG_EV_SCROLL observer to every scrollable ancestor of a
 * pinned element (owned by wb->pins_scope so it auto-cleans on rebuild/route change).
 * ig_scroll_apply_offset() only dispatches IG_EV_SCROLL when ev_head != INVALID,
 * so this guarantees live scroll capture on wb->stage_node fires for every scroll
 * container (wheel, smooth-scroll, scrollbar drag, keyboard, and ctl scroll).
 */
static void wb_watch_pin_scroll_ancestors(wb_host_t *wb, ig_node_t anchor) {
    if (!wb || !wb->ctx || ig_node_is_null(anchor) || ig_scope_is_null(wb->pins_scope)) return;
    ig_node_t cur = ig_node_parent(wb->ctx, anchor);
    for (int depth = 0; depth < 256 && !ig_node_is_null(cur); depth++) {
        if (!ig_node_is_alive(wb->ctx, cur)) break;
        const ig_layout_in_t *li = ig_node_get_layout(wb->ctx, cur);
        if (li && (li->scroll_x || li->scroll_y)) {
            bool seen = false;
            for (uint32_t i = 0u; i < wb->scroll_watch_count; i++) {
                if (ig_node_eq(wb->scroll_watch_nodes[i], cur)) { seen = true; break; }
            }
            if (!seen && wb->scroll_watch_count < 32u) {
                wb->scroll_watch_nodes[wb->scroll_watch_count++] = cur;
                ig_scope_push(wb->ctx, wb->pins_scope);
                (void)ig_node_on(wb->ctx, cur, IG_EV_SCROLL, false, wb_scroll_watch_noop, wb);
                ig_scope_pop(wb->ctx);
            }
        }
        if (ig_node_eq(cur, wb->stage_node)) break;
        cur = ig_node_parent(wb->ctx, cur);
    }
}

static bool wb_node_chain_is_visible(const ig_ctx_t *ctx, ig_node_t node, ig_node_t stage_node) {
    if (!ctx || ig_node_is_null(node) || ig_node_is_null(stage_node)) return false;
    ig_node_t cur = node;
    for (int depth = 0; depth < 256 && !ig_node_is_null(cur); depth++) {
        if (!ig_node_is_alive(ctx, cur)) return false;
        const ig_layout_in_t *li = ig_node_get_layout(ctx, cur);
        if (li && li->display == IG_DISPLAY_NONE) return false;
        const ig_style_t *st = ig_node_get_style(ctx, cur);
        if (st && st->opacity <= 0.01f) return false;
        if (ig_node_eq(cur, stage_node)) return true;
        cur = ig_node_parent(ctx, cur);
    }
    return false;
}

/*
 * Compute an element's true screen rect (ig_layout_out_t.rect is already shifted
 * in-place by ig_scroll_apply_offset / ig_shift_subtree) and its true visible clip
 * box intersected with stage_node, lo->clip_rect, and every intermediate scrolling /
 * clipping ancestor up to stage_node (which excludes sibling sticky headers).
 */
static bool wb_node_visible_clip_rect(const ig_ctx_t *ctx, ig_node_t node, ig_node_t stage_node,
                                      ig_rect_t *out_rect, ig_rect_t *out_clip) {
    if (!ctx || ig_node_is_null(node) || ig_node_is_null(stage_node)) return false;
    if (!ig_node_is_alive(ctx, node) || !ig_node_is_alive(ctx, stage_node)) return false;

    ig_rect_t sr = ig_node_rect(ctx, stage_node);
    if (sr.w <= 1.0f || sr.h <= 1.0f) return false;

    const ig_layout_out_t *nlo = ig_node_get_rect_out(ctx, node);
    if (!nlo) return false;
    ig_rect_t nr = nlo->rect;
    if (nr.w <= 1.0f || nr.h <= 1.0f) return false;

    const ig_layout_in_t *nli = ig_node_get_layout(ctx, node);
    if (nli && nli->display == IG_DISPLAY_NONE) return false;
    const ig_style_t *nst = ig_node_get_style(ctx, node);
    if (nst && nst->opacity <= 0.01f) return false;

    ig_rect_t clip_r = ig_rect_intersect(sr, nlo->clip_rect);
    bool reached_stage = ig_node_eq(node, stage_node);

    if (!reached_stage) {
        ig_node_t cur = ig_node_parent(ctx, node);
        for (int depth = 0; depth < 256 && !ig_node_is_null(cur); depth++) {
            if (!ig_node_is_alive(ctx, cur)) return false;
            const ig_layout_in_t *ali = ig_node_get_layout(ctx, cur);
            if (ali && ali->display == IG_DISPLAY_NONE) return false;
            const ig_style_t *ast = ig_node_get_style(ctx, cur);
            if (ast && ast->opacity <= 0.01f) return false;
            ig_rect_t ar = ig_node_rect(ctx, cur);
            if (ar.w <= 0.5f || ar.h <= 0.5f) return false;
            if (ig_node_eq(cur, stage_node)) {
                clip_r = ig_rect_intersect(clip_r, ar);
                reached_stage = true;
                break;
            }
            if (ali && (ali->clip_overflow || ali->scroll_x || ali->scroll_y)) {
                clip_r = ig_rect_intersect(clip_r, ar);
            }
            cur = ig_node_parent(ctx, cur);
        }
    }

    if (!reached_stage || clip_r.w <= 1.0f || clip_r.h <= 1.0f) return false;
    if (out_rect) *out_rect = nr;
    if (out_clip) *out_clip = clip_r;
    return true;
}

static void wb_find_anchor_walk(const ig_ctx_t *ctx, ig_node_t node, int depth,
                                const wb_comment_t *c,
                                ig_node_t *best_node, int *best_score, float *best_dist,
                                uint32_t *laid_out_seen) {
    if (ig_node_is_null(node) || !ig_node_is_alive(ctx, node)) return;
    const ig_layout_in_t *li = ig_node_get_layout(ctx, node);
    if (li && li->display == IG_DISPLAY_NONE) return;
    const ig_style_t *st = ig_node_get_style(ctx, node);
    if (st && st->opacity <= 0.01f) return;

    ig_rect_t r = ig_node_rect(ctx, node);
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

    for (ig_node_t ch = ig_node_first_child(ctx, node);
         !ig_node_is_null(ch);
         ch = ig_node_next_sibling(ctx, ch)) {
        wb_find_anchor_walk(ctx, ch, depth + 1, c, best_node, best_score, best_dist, laid_out_seen);
    }
}

static bool wb_compute_pin_screen_pos(const wb_host_t *wb, const wb_comment_t *c,
                                      ig_node_t *anchor_io, bool *resolved_io,
                                      uint32_t *resolve_gen_io,
                                      float *out_x, float *out_y) {
    if (!wb || !wb->ctx || !c || !ig_node_is_alive(wb->ctx, wb->stage_node)) return false;
    ig_rect_t sr = ig_node_rect(wb->ctx, wb->stage_node);
    if (sr.w <= 1.0f || sr.h <= 1.0f) return false;

    ig_rect_t clip_r = sr;
    float ax = sr.x + c->stage_x;
    float ay = sr.y + c->stage_y;

    if (c->target_label[0]) {
        ig_node_t anchor = IG_NODE_NULL;
        bool need_resolve = true;
        if (anchor_io && resolved_io && *resolved_io) {
            if (!ig_node_is_null(*anchor_io)) {
                bool valid = wb_node_chain_is_visible(wb->ctx, *anchor_io, wb->stage_node);
                if (valid) {
                    ig_rect_t ar = ig_node_rect(wb->ctx, *anchor_io);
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
                    *anchor_io   = IG_NODE_NULL;
                    *resolved_io = false;
                    need_resolve = true;
                }
            } else if (resolve_gen_io && *resolve_gen_io == wb->tree_change_gen) {
                /* Already searched this exact scene-graph generation; avoid per-frame walk */
                need_resolve = false;
            }
        }
        if (need_resolve) {
            ig_node_t best = IG_NODE_NULL;
            int best_score = 0;
            float best_dist = 1e9f;
            uint32_t laid_out_seen = 0u;
            ig_node_t walk_root = ig_node_is_alive(wb->ctx, wb->stage_content) ? wb->stage_content : wb->stage_node;
            wb_find_anchor_walk(wb->ctx, walk_root, 0, c, &best, &best_score, &best_dist, &laid_out_seen);
            if (!ig_node_is_null(best) && best_score >= 150) {
                anchor = best;
            }
            if (anchor_io && resolved_io) {
                *anchor_io   = anchor;
                /* Never poison negative cache before newly mounted children have been laid out */
                *resolved_io = (!ig_node_is_null(anchor) || laid_out_seen > 0u);
                if (resolve_gen_io) *resolve_gen_io = wb->tree_change_gen;
            }
        }
        /* Zero orphan pins: if a labeled target isn't currently mounted, hide the canvas pin */
        if (ig_node_is_null(anchor)) return false;

        ig_rect_t nr, vis_clip;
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

    const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float pw = fmaxf(28.0f, rem * 2.05f);
    float ph = fmaxf(26.0f, rem * 1.85f);
    *out_x = ax - pw * 0.5f;
    *out_y = ay - ph * 0.5f;
    return true;
}

static float wb_toolbar_bottom_y(const wb_host_t *wb) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->toolbar_node)) return 8.0f;
    ig_rect_t tr = ig_node_rect(wb->ctx, wb->toolbar_node);
    return (tr.h > 1.0f) ? (tr.y + tr.h + 8.0f) : 8.0f;
}

static void wb_position_floating_card(wb_host_t *wb, ig_node_t card,
                                      float anchor_x, float anchor_y,
                                      float card_w, float est_h) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, card)) return;
    float ww = 960.0f, wh = 680.0f;
    ig_win_size(wb->ctx, wb->win, &ww, &wh);
    const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
    float rem   = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float min_y = wb_toolbar_bottom_y(wb);
    float pad   = 10.0f;
    float cw    = fminf(card_w, fmaxf(200.0f, ww - pad * 2.0f));
    float max_h = fmaxf(rem * 9.0f, wh - min_y - pad);
    if (est_h > max_h) est_h = max_h;

    float cx = anchor_x + 20.0f;
    if (cx + cw > ww - pad) cx = anchor_x - cw - 20.0f;
    cx = ig_clampf(cx, pad, fmaxf(pad, ww - cw - pad));

    float cy = anchor_y - 16.0f;
    cy = ig_clampf(cy, min_y, fmaxf(min_y, wh - est_h - pad));

    ig_layout_in_t li = *ig_node_get_layout(wb->ctx, card);
    li.display       = IG_DISPLAY_FLEX;
    li.pos           = IG_POS_ABSOLUTE;
    li.inset_x       = ig_px(cx);
    li.inset_y       = ig_px(cy);
    li.width         = ig_px(cw);
    li.max_h         = ig_px(max_h);
    li.scroll_y      = true;
    li.clip_overflow = true;
    li.auto_gutter   = true;
    ig_node_set_layout(wb->ctx, card, &li);
}

static void wb_comments_update_pins_badge(wb_host_t *wb) {
    if (!wb || !wb->ctx) return;
    uint32_t open_n = wb_count_open_comments(wb);
    char lbl[48];
    snprintf(lbl, sizeof(lbl), "Pins (%u)", open_n);
    ig_sig_set_str(wb->ctx, wb->pins_label_sig, lbl);

    if (!ig_node_is_alive(wb->ctx, wb->pins_btn)) return;
    bool pins_open = wb->drawer_open && (ig_ab_count(wb->ctx) == 0u || wb->drawer_tab == 1);
    ig_a11y_set_states(wb->ctx, wb->pins_btn, IG_A11Y_STATE_PRESSED, pins_open);
    char albl[96];
    snprintf(albl, sizeof(albl), "Review comments list (%u open, %u total)", open_n, wb->comment_count);
    ig_a11y_set_label(wb->ctx, wb->pins_btn, albl);

    ig_style_t bst = *ig_node_get_style(wb->ctx, wb->pins_btn);
    bst.bg_kind    = IG_BG_SOLID;
    bst.bg_tok     = pins_open ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_ELEVATED;
    bst.border_tok = pins_open ? IG_TOK_ACCENT_FG : IG_TOK_NONE;
    bst.border_w   = pins_open ? 1.0f : 0.0f;
    ig_node_set_style(wb->ctx, wb->pins_btn, &bst);

    ig_color_tok_t fg = (pins_open || open_n > 0u) ? IG_TOK_ACCENT_FG : IG_TOK_FG_PRIMARY;
    for (ig_node_t ch = ig_node_first_child(wb->ctx, wb->pins_btn);
         !ig_node_is_null(ch);
         ch = ig_node_next_sibling(wb->ctx, ch)) {
        ig_node_set_fg_tok(wb->ctx, ch, fg);
    }
}

static void wb_sync_comment_btn_visual(ig_ctx_t *ctx, wb_host_t *wb) {
    if (!ctx || !wb) return;
    bool on = wb->comment_mode;
    ig_sig_set_str(ctx, wb->comment_label_sig, on ? "Commenting" : "Comment");
    if (ig_node_is_alive(ctx, wb->comment_btn)) {
        ig_a11y_set_states(ctx, wb->comment_btn, IG_A11Y_STATE_PRESSED, on);
        ig_a11y_set_label(ctx, wb->comment_btn,
                           on ? "Commenting — click an element to drop a pin, or press Escape to exit"
                              : "Comment (Ctrl+Shift+C)");

        ig_style_t bst = *ig_node_get_style(ctx, wb->comment_btn);
        bst.bg_kind    = IG_BG_SOLID;
        bst.bg_tok     = on ? IG_TOK_WARNING_BG : IG_TOK_SURFACE_ELEVATED;
        bst.border_tok = IG_TOK_NONE;
        bst.border_w   = 0.0f;
        ig_node_set_style(ctx, wb->comment_btn, &bst);

        ig_color_tok_t fg = on ? IG_TOK_WARNING_ON : IG_TOK_FG_PRIMARY;
        for (ig_node_t ch = ig_node_first_child(ctx, wb->comment_btn);
             !ig_node_is_null(ch);
             ch = ig_node_next_sibling(ctx, ch)) {
            ig_node_set_fg_tok(ctx, ch, fg);
        }
    }

    if (ig_node_is_alive(ctx, wb->comment_hl_box)) {
        const ig_tokens_t *tok = ig_ctx_tokens(ctx);
        ig_style_t hst = *ig_node_get_style(ctx, wb->comment_hl_box);
        hst.bg_kind    = IG_BG_SOLID;
        hst.bg_tok     = IG_TOK_NONE;
        hst.bg_color   = tok ? ig_rgba_a(tok->warning_fg, 0.14f) : hst.bg_color;
        hst.border_tok = IG_TOK_WARNING_FG;
        hst.border_w   = 2.0f;
        ig_node_set_style(ctx, wb->comment_hl_box, &hst);
    }
    wb_comments_update_pins_badge(wb);
    wb_ab_update_review_pill(wb);
    wb_ab_set_diff_visible(wb, ig_ab_count(wb->ctx) > 0u && !wb->ab_peeking && wb->drawer_tab == 0);
}

static void wb_hide_comment_hover(wb_host_t *wb) {
    if (!wb || !wb->ctx) return;
    wb->comment_hovered = IG_NODE_NULL;
    if (ig_node_is_alive(wb->ctx, wb->comment_hl_box)) {
        ig_node_set_display(wb->ctx, wb->comment_hl_box, IG_DISPLAY_NONE);
    }
    if (ig_node_is_alive(wb->ctx, wb->comment_hl_tag)) {
        ig_node_set_display(wb->ctx, wb->comment_hl_tag, IG_DISPLAY_NONE);
    }
}

static void wb_update_comment_hover(wb_host_t *wb, ig_node_t raw_target) {
    if (!wb || !wb->ctx || !wb->comment_mode || wb->composer_open) {
        wb_hide_comment_hover(wb);
        return;
    }
    if (ig_node_is_null(raw_target) ||
        !wb_node_is_descendant(wb->ctx, raw_target, wb->stage_node) ||
        wb_node_is_descendant(wb->ctx, raw_target, wb->toolbar_node) ||
        wb_node_is_descendant(wb->ctx, raw_target, wb->comment_overlay)) {
        wb_hide_comment_hover(wb);
        return;
    }

    ig_node_t target = wb_resolve_semantic_target(wb, raw_target);
    if (!ig_node_is_alive(wb->ctx, target)) {
        wb_hide_comment_hover(wb);
        return;
    }

    ig_rect_t tr, clip_r;
    if (!wb_node_visible_clip_rect(wb->ctx, target, wb->stage_node, &tr, &clip_r)) {
        wb_hide_comment_hover(wb);
        return;
    }
    ig_rect_t vis = ig_rect_intersect(tr, clip_r);
    if (vis.w <= 1.0f || vis.h <= 1.0f) {
        wb_hide_comment_hover(wb);
        return;
    }
    wb->comment_hovered = target;

    if (ig_node_is_alive(wb->ctx, wb->comment_hl_box)) {
        ig_layout_in_t li = *ig_node_get_layout(wb->ctx, wb->comment_hl_box);
        li.display = IG_DISPLAY_FLEX;
        li.pos     = IG_POS_ABSOLUTE;
        li.inset_x = ig_px(vis.x);
        li.inset_y = ig_px(vis.y);
        li.width   = ig_px(fmaxf(2.0f, vis.w));
        li.height  = ig_px(fmaxf(2.0f, vis.h));
        ig_node_set_layout(wb->ctx, wb->comment_hl_box, &li);
    }

    if (ig_node_is_alive(wb->ctx, wb->comment_hl_tag) &&
        ig_node_is_alive(wb->ctx, wb->comment_hl_tag_txt)) {
        char kind[24], role[32], label[128], tag_buf[180];
        wb_extract_node_identity(wb->ctx, target, kind, sizeof(kind), role, sizeof(role), label, sizeof(label));
        wb_format_target_header(kind, role, label, tr.w, tr.h, tag_buf, sizeof(tag_buf));
        ig_node_set_text(wb->ctx, wb->comment_hl_tag_txt, tag_buf);

        float ww = 960.0f, wh = 680.0f;
        ig_win_size(wb->ctx, wb->win, &ww, &wh);
        const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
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
        ty = ig_clampf(ty, min_y, fmaxf(min_y, wh - tag_h - 4.0f));
        float tx = ig_clampf(vis.x, 6.0f, fmaxf(6.0f, ww - fminf(max_tag_w, rem * 22.0f) - 6.0f));

        ig_layout_in_t tli = *ig_node_get_layout(wb->ctx, wb->comment_hl_tag);
        tli.display = IG_DISPLAY_FLEX;
        tli.pos     = IG_POS_ABSOLUTE;
        tli.inset_x = ig_px(tx);
        tli.inset_y = ig_px(ty);
        tli.max_w   = ig_px(max_tag_w);
        ig_node_set_layout(wb->ctx, wb->comment_hl_tag, &tli);
    }
}

static bool wb_comment_pointer_intercept(const ig_ctx_t *ctx, ig_node_t target,
                                         ig_cursor_t *out_cursor, void *ud) {
    const wb_host_t *wb = (const wb_host_t *)ud;
    if (!ctx || !wb || !wb->comment_mode || ig_node_is_null(target)) return false;
    if (wb_node_is_descendant(ctx, target, wb->toolbar_node)) return false;
    if (wb_node_is_descendant(ctx, target, wb->comment_overlay)) return false;
    if (!wb_node_is_descendant(ctx, target, wb->stage_node)) return false;
    if (out_cursor) *out_cursor = IG_CURSOR_CROSSHAIR;
    return true;
}

static void wb_set_comment_mode(wb_host_t *wb, bool enabled) {
    if (!wb || !wb->ctx) return;
    if (enabled && wb->inspector && ig_inspector_is_enabled(wb->inspector)) {
        ig_inspector_set_enabled(wb->inspector, false);
    }
    if (enabled) {
        if (!wb->ab_pin_tag_mode && wb->drawer_open && wb->drawer_tab == 0 && ig_ab_count(wb->ctx) > 0u) {
            wb->ab_pin_tag_mode = true;
        }
    } else {
        wb->ab_pin_tag_mode         = false;
        wb->reopen_review_after_pin = false;
    }
    wb->comment_mode = enabled;
    if (!enabled) {
        wb_hide_comment_hover(wb);
        wb_comments_close_composer(wb);
    } else {
        wb_comments_close_thread(wb);
        wb_comments_set_drawer_open(wb, false);
    }
    ig_sig_set_bool(wb->ctx, wb->comment_mode_sig, enabled);
    wb_sync_comment_btn_visual(wb->ctx, wb);
}

static void wb_comments_close_composer(wb_host_t *wb) {
    if (!wb || !wb->ctx) return;
    wb->composer_open = false;
    if (ig_node_is_alive(wb->ctx, wb->composer_box)) {
        ig_node_set_display(wb->ctx, wb->composer_box, IG_DISPLAY_NONE);
    }
    if (ig_node_is_alive(wb->ctx, wb->draft_pin)) {
        ig_node_set_display(wb->ctx, wb->draft_pin, IG_DISPLAY_NONE);
    }
    if (ig_node_eq(ig_focus_get(wb->ctx), wb->composer_tf)) {
        ig_focus_clear(wb->ctx);
    }
}

static void wb_comments_open_composer(wb_host_t *wb, ig_node_t raw_target, float x, float y) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->composer_box)) return;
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
    ig_sig_set_str(wb->ctx, wb->composer_ctx_sig, hdr);

    if (ig_node_is_alive(wb->ctx, wb->composer_ab_row)) {
        if (wb->draft_meta.ab_id[0]) {
            char ab_lbl[160];
            ig_ab_item_info_t info;
            int32_t ai = wb_ab_resolve_id_or_idx(wb->ctx, wb->draft_meta.ab_id);
            const char *t = (ai >= 0 && ig_ab_item_info(wb->ctx, (uint32_t)ai, &info))
                          ? info.title : wb->draft_meta.ab_id;
            snprintf(ab_lbl, sizeof(ab_lbl), "%.72s \xC2\xB7 %.56s",
                     t, wb->draft_meta.ab_option_label[0] ? wb->draft_meta.ab_option_label : "Option");
            ig_sig_set_str(wb->ctx, wb->composer_ab_sig, ab_lbl);
            ig_node_set_display(wb->ctx, wb->composer_ab_row, IG_DISPLAY_FLEX);
        } else {
            ig_sig_set_str(wb->ctx, wb->composer_ab_sig, "");
            ig_node_set_display(wb->ctx, wb->composer_ab_row, IG_DISPLAY_NONE);
        }
    }

    if (ig_doc_is_alive(wb->ctx, wb->composer_doc)) {
        ig_doc_set_text(wb->ctx, wb->composer_doc, "", 0u);
        ig_doc_set_cursor(wb->ctx, wb->composer_doc, 0u, false);
    }

    const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;

    /* Show subtle draft highlight on the target element and a draft pin at click point */
    ig_node_t sem_target = wb_resolve_semantic_target(wb, raw_target);
    ig_rect_t dr = { wb->draft_meta.target_rect[0], wb->draft_meta.target_rect[1],
                      wb->draft_meta.target_rect[2], wb->draft_meta.target_rect[3] };
    ig_rect_t clip_r = ig_node_rect(wb->ctx, wb->stage_node);
    if (!ig_node_is_null(sem_target)) {
        ig_rect_t sr_rect, sr_clip;
        if (wb_node_visible_clip_rect(wb->ctx, sem_target, wb->stage_node, &sr_rect, &sr_clip)) {
            dr     = sr_rect;
            clip_r = sr_clip;
        }
    }
    ig_rect_t vis = ig_rect_intersect(dr, clip_r);
    if (vis.w > 1.0f && vis.h > 1.0f && ig_node_is_alive(wb->ctx, wb->comment_hl_box)) {
        ig_layout_in_t hli = *ig_node_get_layout(wb->ctx, wb->comment_hl_box);
        hli.display = IG_DISPLAY_FLEX;
        hli.pos     = IG_POS_ABSOLUTE;
        hli.inset_x = ig_px(vis.x);
        hli.inset_y = ig_px(vis.y);
        hli.width   = ig_px(fmaxf(2.0f, vis.w));
        hli.height  = ig_px(fmaxf(2.0f, vis.h));
        ig_node_set_layout(wb->ctx, wb->comment_hl_box, &hli);
    }

    if (ig_node_is_alive(wb->ctx, wb->draft_pin)) {
        float dp_sz = fmaxf(26.0f, rem * 1.9f);
        float dx = x - dp_sz * 0.5f;
        float dy = y - dp_sz * 0.5f;
        ig_layout_in_t pli = *ig_node_get_layout(wb->ctx, wb->draft_pin);
        pli.display = IG_DISPLAY_FLEX;
        pli.pos     = IG_POS_ABSOLUTE;
        pli.inset_x = ig_px(dx);
        pli.inset_y = ig_px(dy);
        ig_node_set_layout(wb->ctx, wb->draft_pin, &pli);
    }

    wb_position_floating_card(wb, wb->composer_box, x, y, rem * 25.0f, rem * 14.5f);
    if (ig_node_is_alive(wb->ctx, wb->composer_tf)) {
        ig_focus_set(wb->ctx, wb->composer_tf);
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
    ig_str_buf_t tb;
    ig_str_buf_init(&tb, ig_alloc_default());
    (void)ig_doc_get_text(wb->ctx, wb->composer_doc, &tb);
    const char *raw = ig_str_buf_cstr(&tb);
    wb_comment_t *added = wb_create_comment_from_meta(wb, &wb->draft_meta, raw);
    ig_str_buf_free(&tb);
    if (added) {
        bool reopen = wb->reopen_review_after_pin;
        wb_comments_close_composer(wb);
        wb_hide_comment_hover(wb);
        if (reopen) {
            wb_set_comment_mode(wb, false);
            wb->drawer_tab = 0;
            if (!ig_sig_is_null(wb->drawer_tab_sig)) ig_sig_set_i32(wb->ctx, wb->drawer_tab_sig, 0);
            wb_comments_set_drawer_open(wb, true);
        }
    }
}

static void wb_composer_on_submit(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    wb_composer_commit((wb_host_t *)ud);
}

static void wb_composer_on_post_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_composer_commit((wb_host_t *)ud);
}

static void wb_composer_on_cancel_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    wb_comments_close_composer(wb);
    wb_hide_comment_hover(wb);
}

static void wb_navigate_to_route(wb_host_t *wb, const char *route) {
    if (!wb || !wb->ctx || !route) return;
    char norm[128];
    wb_normalize_route(route, norm, sizeof(norm));
    if (!ig_win_is_null(wb->win)) {
        ig_win_set_route(wb->ctx, wb->win, norm, NULL);
    }
    snprintf(wb->last_route, sizeof(wb->last_route), "%s", norm);
    if (wb->mod && wb->mod->on_route) {
        wb->mod->on_route(wb->ctx, norm, wb->mod_state);
    }
    wb->tree_change_gen++;
    wb->pins_need_sync_frames = 2u;
    if (!ig_win_is_null(wb->win) && !wb->in_layout_cb) {
        ig_frame_begin(wb->ctx);
        ig_layout_solve(wb->ctx, wb->win);
        ig_frame_end(wb->ctx);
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

static void wb_on_pin_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_comment_cb_ud_t *cu = (wb_comment_cb_ud_t *)ud;
    if (!cu || !cu->wb) return;
    if (cu->wb->active_thread_id == cu->comment_id) {
        wb_comments_close_thread(cu->wb);
    } else {
        wb_comments_open_thread(cu->wb, cu->comment_id);
    }
}

static void wb_on_thread_close_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_comments_close_thread((wb_host_t *)ud);
}

static void wb_on_thread_resolve_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_comment_cb_ud_t *cu = (wb_comment_cb_ud_t *)ud;
    if (!cu || !cu->wb) return;
    wb_comment_t *c = wb_find_comment(cu->wb, cu->comment_id);
    if (!c) return;
    wb_comment_toggle_resolve_by_id(cu->wb, cu->comment_id, !c->resolved, NULL);
}

static void wb_on_thread_delete_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_comment_cb_ud_t *cu = (wb_comment_cb_ud_t *)ud;
    if (!cu || !cu->wb) return;
    (void)wb_comment_delete_by_id(cu->wb, cu->comment_id);
}

static void wb_on_drawer_jump_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_comment_cb_ud_t *cu = (wb_comment_cb_ud_t *)ud;
    if (!cu || !cu->wb) return;
    wb_host_t *wb = cu->wb;
    wb_comment_t *c = wb_find_comment(wb, cu->comment_id);
    if (!c) return;
    char target_route[128];
    snprintf(target_route, sizeof(target_route), "%s", c->route);
    char target_ab_id[64];
    snprintf(target_ab_id, sizeof(target_ab_id), "%s", c->ab_id);
    int32_t target_ab_opt = c->ab_option_idx;
    uint32_t cid = c->id;
    bool was_resolved = c->resolved;

    wb_comments_set_drawer_open(wb, false);
    if (was_resolved && !wb->show_resolved) wb->show_resolved = true;

    if (target_ab_id[0]) {
        int32_t ai = wb_ab_resolve_id_or_idx(wb->ctx, target_ab_id);
        if (ai >= 0) {
            ig_ab_set_active_idx(wb->ctx, ai);
            if (target_ab_opt >= 0) (void)ig_ab_set_option(wb->ctx, (uint32_t)ai, target_ab_opt);
            wb_ab_schedule_sync(wb, true, false, false);
        }
    }

    char cur_r[128];
    wb_current_route(wb, cur_r, sizeof(cur_r));
    if (!wb_routes_equal(cur_r, target_route)) {
        wb_navigate_to_route(wb, target_route);
        /* Inside IG_EV_CLICK's IG_BATCH, the hosted app's IG_SWITCH will mount the
         * target route when the batch ends; finalize layout, pin anchoring, scroll-into-view,
         * and thread popover placement in the immediate post-batch async drain. */
        wb_schedule_pin_sync(wb, true, true, cid);
    } else {
        wb_comments_rebuild_pins(wb);
        for (uint32_t i = 0u; i < wb->pin_view_count; i++) {
            if (wb->pin_views[i].comment_id == cid &&
                !ig_node_is_null(wb->pin_views[i].anchor_node) &&
                ig_node_is_alive(wb->ctx, wb->pin_views[i].anchor_node)) {
                (void)ig_node_scroll_into_view(wb->ctx, wb->pin_views[i].anchor_node, NULL);
                wb_comments_position_pins(wb);
                break;
            }
        }
        wb_comments_open_thread(wb, cid);
    }
}

static void wb_on_drawer_close_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_comments_set_drawer_open((wb_host_t *)ud, false);
}

static void wb_on_drawer_toggle_resolved(ig_ev_t *ev, void *ud) {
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
    if (!ig_scope_is_null(wb->thread_scope)) {
        ig_scope_dispose(wb->ctx, wb->thread_scope);
        wb->thread_scope = IG_SCOPE_NULL;
    }
    if (ig_node_is_alive(wb->ctx, wb->thread_body)) {
        ig_node_clear_children(wb->ctx, wb->thread_body);
    }
    if (ig_node_is_alive(wb->ctx, wb->thread_box)) {
        ig_node_set_display(wb->ctx, wb->thread_box, IG_DISPLAY_NONE);
    }
    if (ig_node_is_alive(wb->ctx, wb->thread_box) &&
        wb_node_is_descendant(wb->ctx, ig_focus_get(wb->ctx), wb->thread_box)) {
        ig_focus_clear(wb->ctx);
    }
}

static void wb_comments_open_thread(wb_host_t *wb, uint32_t id) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->thread_box)) return;
    wb_comment_t *c = wb_find_comment(wb, id);
    if (!c) { wb_comments_close_thread(wb); return; }

    wb_comments_close_composer(wb);
    wb_comments_set_drawer_open(wb, false);

    if (!ig_scope_is_null(wb->thread_scope)) {
        ig_scope_dispose(wb->ctx, wb->thread_scope);
        wb->thread_scope = IG_SCOPE_NULL;
    }
    ig_node_clear_children(wb->ctx, wb->thread_body);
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
        ig_rect_t sr = ig_node_rect(wb->ctx, wb->stage_node);
        px = sr.x + 40.0f;
        py = sr.y + 40.0f;
    }

    const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;

    wb->thread_scope = ig_scope_create(wb->ctx, ig_scope_current(wb->ctx));
    ig_scope_push(wb->ctx, wb->thread_scope);
    wb_comment_cb_ud_t *cb_ud = (wb_comment_cb_ud_t *)ig_scope_alloc(wb->ctx, sizeof(wb_comment_cb_ud_t));
    if (cb_ud) { cb_ud->wb = wb; cb_ud->comment_id = id; }

    char badge_txt[32], hdr_txt[192], res_a11y[64], del_a11y[64];
    snprintf(badge_txt, sizeof(badge_txt), c->resolved ? "#%u Resolved" : "#%u Open", c->id);
    wb_format_target_header(c->target_kind, c->target_role, c->target_label,
                            c->target_rect[2], c->target_rect[3], hdr_txt, sizeof(hdr_txt));
    snprintf(res_a11y, sizeof(res_a11y), "%s comment #%u", c->resolved ? "Reopen" : "Resolve", c->id);
    snprintf(del_a11y, sizeof(del_a11y), "Delete comment #%u", c->id);

    IG_MOUNT(wb->ctx, wb->thread_body) {
        IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.4f), .w = ig_pct(100.0f) }) {
            IG_ROW(&(ig_row_t){ .align_y = IG_CENTER, .gap = ig_rem(0.35f) }) {
                IG_BADGE(&(ig_badge_t){
                    .text = badge_txt,
                    .tone = c->resolved ? IG_TONE_SUCCESS : IG_TONE_WARNING,
                });
                IG_TEXT(c->route, &(ig_text_t){
                    .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true,
                });
            }
            IG_ICON_BUTTON(&(ig_icon_btn_t){
                .icon = IG_ICON_CLOSE, .a11y_label = "Close comment thread",
                .variant = IG_BTN_GHOST, .on_click = wb_on_thread_close_btn, .ud = wb,
            });
        }

        IG_TEXT(hdr_txt, &(ig_text_t){
            .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true,
            .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
        });
        if (c->ab_id[0]) {
            char ab_tag[160];
            snprintf(ab_tag, sizeof(ab_tag), "A/B: %.64s \xC2\xB7 %.56s",
                     c->ab_id, c->ab_option_label[0] ? c->ab_option_label : "Option");
            IG_BADGE(&(ig_badge_t){ .text = ab_tag, .tone = IG_TONE_ACCENT });
        }

        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .pad = ig_pad_xy_rem(0.70f, 0.58f), .gap = ig_rem(0.35f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_NONE, .border_w = 0.0f, .radius_rem = 0.55f },
        }) {
            IG_TEXT(c->text, &(ig_text_t){
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
            });
        }

        if (c->reply[0]) {
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .pad = ig_pad_xy_rem(0.70f, 0.55f), .gap = ig_rem(0.25f) },
                .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .border_tok = IG_TOK_NONE, .border_w = 0.0f, .radius_rem = 0.55f },
            }) {
                IG_TEXT("Agent Reply", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .non_selectable = true,
                });
                IG_TEXT(c->reply, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                });
            }
        }

        IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.45f), .w = ig_pct(100.0f) }) {
            IG_BUTTON(&(ig_btn_t){
                .label = c->resolved ? "Reopen" : "Resolve",
                .a11y_label = res_a11y,
                .icon = IG_ICON_CHECK,
                .variant = c->resolved ? IG_BTN_SURFACE : IG_BTN_SOLID,
                .on_click = wb_on_thread_resolve_btn, .ud = cb_ud,
            });
            IG_BUTTON(&(ig_btn_t){
                .label = "Delete",
                .a11y_label = del_a11y,
                .variant = IG_BTN_GHOST, .tone = IG_TONE_DANGER,
                .on_click = wb_on_thread_delete_btn, .ud = cb_ud,
            });
        }
    }
    ig_scope_pop(wb->ctx);

    float est_h = c->reply[0] ? (rem * 16.5f) : (rem * 12.5f);
    wb_position_floating_card(wb, wb->thread_box, px + rem * 1.1f, py, rem * 24.0f, est_h);
    /* Clear any background focus that might sit obscured behind this floating popover */
    ig_node_t cur_f = ig_focus_get(wb->ctx);
    if (!ig_node_is_null(cur_f) && !wb_node_is_descendant(wb->ctx, cur_f, wb->thread_box)) {
        ig_focus_clear(wb->ctx);
    }
}

static void wb_comments_position_drawer(wb_host_t *wb) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->drawer_box)) return;
    float ww = 960.0f, wh = 680.0f;
    ig_win_size(wb->ctx, wb->win, &ww, &wh);
    const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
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

    ig_layout_in_t li = *ig_node_get_layout(wb->ctx, wb->drawer_box);
    li.display = wb->drawer_open ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE;
    li.pos     = IG_POS_ABSOLUTE;
    li.inset_x = ig_px(dx);
    li.inset_y = ig_px(min_y);
    li.width   = ig_px(dw);
    li.max_h   = ig_px(max_h);
    ig_node_set_layout(wb->ctx, wb->drawer_box, &li);
    wb->drawer_last_open  = wb->drawer_open;
    wb->drawer_last_x     = dx;
    wb->drawer_last_y     = min_y;
    wb->drawer_last_w     = dw;
    wb->drawer_last_max_h = max_h;
}

/* ==================== Native Workbench A/B Review Engine ==================== */

static uint32_t wb_ab_count_picked(const ig_ctx_t *ctx) {
    uint32_t n = ig_ab_count(ctx);
    uint32_t picked = 0u;
    for (uint32_t i = 0u; i < n; i++) {
        ig_ab_item_info_t info;
        if (ig_ab_item_info(ctx, i, &info) && info.picked_idx >= 0) picked++;
    }
    return picked;
}

static int32_t wb_ab_resolve_id_or_idx(const ig_ctx_t *ctx, const char *tok) {
    if (!ctx || !tok || !tok[0]) return -1;
    uint32_t n = ig_ab_count(ctx);
    if (n == 0u) return -1;
    for (uint32_t i = 0u; i < n; i++) {
        ig_ab_item_info_t info;
        if (ig_ab_item_info(ctx, i, &info) && strcmp(info.id, tok) == 0) return (int32_t)i;
    }
    char *ep = NULL;
    long v = strtol(tok, &ep, 10);
    if (ep && ep != tok && *ep == '\0' && v >= 0L && (uint32_t)v < n) {
        return (int32_t)v;
    }
    return -1;
}

static uint32_t wb_ab_count_option_pins(const wb_host_t *wb, const char *ab_id, int32_t opt_idx) {
    if (!wb || !ab_id || !ab_id[0]) return 0u;
    uint32_t cnt = 0u;
    for (uint32_t i = 0u; i < wb->comment_count; i++) {
        const wb_comment_t *c = &wb->comments[i];
        if (!c->resolved && strcmp(c->ab_id, ab_id) == 0 && c->ab_option_idx == opt_idx) {
            cnt++;
        }
    }
    return cnt;
}

static bool wb_ab_save(const wb_host_t *wb) {
    if (!wb || !wb->ctx || !wb->ab_file[0]) return false;
    uint32_t n = ig_ab_count(wb->ctx);

    ig_str_buf_t out;
    ig_str_buf_init(&out, ig_alloc_default());
    char head[128];
    snprintf(head, sizeof(head), "{\"version\":1,\"active_idx\":%d,\"items\":[",
             ig_ab_active_idx(wb->ctx));
    ig_str_buf_set_cstr(&out, head);

    for (uint32_t i = 0u; i < n; i++) {
        ig_ab_item_info_t info;
        if (!ig_ab_item_info(wb->ctx, i, &info)) continue;
        if (i > 0u) ig_str_buf_append_cstr(&out, ",");
        ig_str_buf_append_cstr(&out, "{\"id\":");
        wb_json_escape(&out, info.id);
        char nums[96];
        snprintf(nums, sizeof(nums), ",\"selected_idx\":%d,\"picked_idx\":%d,\"picked_label\":",
                 info.selected_idx, info.picked_idx);
        ig_str_buf_append_cstr(&out, nums);
        const char *plbl = (info.picked_idx >= 0 && (uint32_t)info.picked_idx < info.option_count)
                         ? info.options[info.picked_idx] : "";
        wb_json_escape(&out, plbl);
        ig_str_buf_append_cstr(&out, "}");
    }
    ig_str_buf_append_cstr(&out, "]}\n");

    bool ok = wb_write_file_atomic(wb->ab_file, ig_str_buf_cstr(&out), out.len);
    ig_str_buf_free(&out);
    return ok;
}

static void wb_ab_load(wb_host_t *wb) {
    if (!wb || !wb->ab_file[0]) return;
    wb->ab_saved_count      = 0u;
    wb->ab_saved_active_idx = 0;
    wb->ab_saved_applied    = false;

    FILE *fp = fopen(wb->ab_file, "rb");
    if (!fp) return;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return; }
    long sz = ftell(fp);
    if (sz <= 0 || sz > 2L * 1024L * 1024L) { fclose(fp); return; }
    rewind(fp);
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return; }
    size_t nr = fread(buf, 1u, (size_t)sz, fp);
    fclose(fp);
    buf[nr] = '\0';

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
            if (strcmp(key, "active_idx") == 0) {
                double dv = 0.0;
                if (wb_j_num(&p, &dv) && dv >= 0.0) wb->ab_saved_active_idx = (int32_t)dv;
            } else if (strcmp(key, "items") == 0 && *p == '[') {
                p++;
                wb_j_ws(&p);
                while (*p && *p != ']') {
                    if (*p != '{') break;
                    p++;
                    wb_j_ws(&p);
                    wb_ab_saved_t sv;
                    memset(&sv, 0, sizeof(sv));
                    sv.picked_idx = -1;
                    while (*p && *p != '}') {
                        char ik[64];
                        if (!wb_j_str(&p, ik, sizeof(ik))) break;
                        wb_j_ws(&p);
                        if (*p != ':') break;
                        p++;
                        wb_j_ws(&p);
                        double dv = 0.0;
                        if (strcmp(ik, "id") == 0) {
                            if (!wb_j_str(&p, sv.id, sizeof(sv.id))) break;
                        } else if (strcmp(ik, "selected_idx") == 0 && wb_j_num(&p, &dv)) {
                            sv.selected_idx = (int32_t)dv;
                        } else if (strcmp(ik, "picked_idx") == 0 && wb_j_num(&p, &dv)) {
                            sv.picked_idx = (int32_t)dv;
                        } else if (strcmp(ik, "picked_label") == 0) {
                            if (!wb_j_str(&p, sv.picked_label, sizeof(sv.picked_label))) break;
                        } else {
                            if (!wb_j_skip_val(&p, 1)) break;
                        }
                        wb_j_ws(&p);
                        if (*p == ',') p++;
                        wb_j_ws(&p);
                    }
                    if (*p == '}') p++;
                    if (sv.id[0] && wb->ab_saved_count < IG_AB_MAX_ITEMS) {
                        wb->ab_saved[wb->ab_saved_count++] = sv;
                    }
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
}

static void wb_ab_apply_saved(wb_host_t *wb) {
    if (!wb || !wb->ctx || wb->ab_saved_applied) return;
    wb->ab_saved_applied = true;
    uint32_t n = ig_ab_count(wb->ctx);
    if (n == 0u || wb->ab_saved_count == 0u) return;
    for (uint32_t i = 0u; i < wb->ab_saved_count; i++) {
        const wb_ab_saved_t *sv = &wb->ab_saved[i];
        int32_t idx = wb_ab_resolve_id_or_idx(wb->ctx, sv->id);
        if (idx < 0) continue;
        if (sv->picked_idx >= 0) {
            (void)ig_ab_pick_option(wb->ctx, (uint32_t)idx, sv->picked_idx);
        }
        if (sv->selected_idx >= 0) {
            (void)ig_ab_set_option(wb->ctx, (uint32_t)idx, sv->selected_idx);
        }
    }
    if (wb->ab_saved_active_idx >= 0 && (uint32_t)wb->ab_saved_active_idx < n) {
        ig_ab_set_active_idx(wb->ctx, wb->ab_saved_active_idx);
    }
}

static void wb_ab_update_review_pill(wb_host_t *wb) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->review_btn)) return;
    uint32_t n = ig_ab_count(wb->ctx);
    if (n == 0u) {
        ig_node_set_display(wb->ctx, wb->review_btn, IG_DISPLAY_NONE);
        return;
    }
    ig_node_set_display(wb->ctx, wb->review_btn, IG_DISPLAY_FLEX);
    uint32_t picked = wb_ab_count_picked(wb->ctx);
    bool all_picked = (picked == n);
    bool review_open = (wb->drawer_open && wb->drawer_tab == 0);

    char lbl[48], albl[96];
    snprintf(lbl, sizeof(lbl), "Review %u/%u", picked, n);
    snprintf(albl, sizeof(albl), "A/B Review mode (%u of %u items picked, Ctrl+Shift+A)", picked, n);
    ig_sig_set_str(wb->ctx, wb->review_label_sig, lbl);
    ig_a11y_set_label(wb->ctx, wb->review_btn, albl);
    ig_a11y_set_states(wb->ctx, wb->review_btn, IG_A11Y_STATE_PRESSED, review_open);

    ig_style_t bst = *ig_node_get_style(wb->ctx, wb->review_btn);
    bst.bg_kind = IG_BG_SOLID;
    ig_color_tok_t fg;
    if (all_picked) {
        bst.bg_tok     = IG_TOK_SURFACE_ELEVATED;
        bst.border_tok = IG_TOK_SUCCESS_FG;
        bst.border_w   = 1.5f;
        fg             = IG_TOK_SUCCESS_FG;
    } else if (review_open) {
        bst.bg_tok     = IG_TOK_SURFACE_TINTED;
        bst.border_tok = IG_TOK_ACCENT_FG;
        bst.border_w   = 1.0f;
        fg             = IG_TOK_ACCENT_FG;
    } else {
        bst.bg_tok     = IG_TOK_SURFACE_ELEVATED;
        bst.border_tok = IG_TOK_NONE;
        bst.border_w   = 0.0f;
        fg             = IG_TOK_ACCENT_FG;
    }
    ig_node_set_style(wb->ctx, wb->review_btn, &bst);

    for (ig_node_t ch = ig_node_first_child(wb->ctx, wb->review_btn);
         !ig_node_is_null(ch);
         ch = ig_node_next_sibling(wb->ctx, ch)) {
        ig_node_set_fg_tok(wb->ctx, ch, fg);
    }
}

/* ==================== Target Lookup & Scroll-to-Target ==================== */

static bool wb_str_contains_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nlen = strlen(needle);
    for (const char *h = hay; *h; h++) {
        size_t k = 0u;
        while (k < nlen && h[k]) {
            if (tolower((unsigned char)h[k]) != tolower((unsigned char)needle[k])) break;
            k++;
        }
        if (k == nlen) return true;
    }
    return false;
}

static void wb_ab_find_scroll_walk(const ig_ctx_t *ctx, ig_node_t node, int depth,
                                   const char *needle, ig_node_t *best, int *best_score) {
    if (ig_node_is_null(node) || !ig_node_is_alive(ctx, node) || *best_score >= 200) return;
    const ig_layout_in_t *li = ig_node_get_layout(ctx, node);
    if (li && li->display == IG_DISPLAY_NONE) return;
    const ig_style_t *st = ig_node_get_style(ctx, node);
    if (st && st->opacity <= 0.01f) return;

    if (depth > 0) {
        char kind[24], role[32], label[128];
        wb_extract_node_identity(ctx, node, kind, sizeof(kind), role, sizeof(role), label, sizeof(label));
        const char *txt = (ig_node_kind(ctx, node) == IG_NODE_TEXT) ? ig_node_get_text(ctx, node) : NULL;
        int score = 0;
        if (label[0] && strcmp(label, needle) == 0)           score = 200;
        else if (txt && txt[0] && strcmp(txt, needle) == 0)   score = 190;
        else if (label[0] && wb_str_contains_ci(label, needle)) score = 120;
        else if (txt && txt[0] && wb_str_contains_ci(txt, needle)) score = 100;
        if (score > *best_score) {
            *best_score = score;
            *best       = node;
        }
    }

    for (ig_node_t ch = ig_node_first_child(ctx, node);
         !ig_node_is_null(ch);
         ch = ig_node_next_sibling(ctx, ch)) {
        wb_ab_find_scroll_walk(ctx, ch, depth + 1, needle, best, best_score);
    }
}

static ig_node_t wb_ab_find_target_node(const wb_host_t *wb, const ig_ab_item_info_t *info) {
    if (!wb || !wb->ctx || !info) return IG_NODE_NULL;
    if (!ig_node_is_null(info->marked_node) &&
        ig_node_is_alive(wb->ctx, info->marked_node) &&
        wb_node_chain_is_visible(wb->ctx, info->marked_node, wb->stage_node)) {
        return info->marked_node;
    }
    if (info->scroll_to[0]) {
        ig_node_t best = IG_NODE_NULL;
        int best_score = 0;
        ig_node_t walk_root = ig_node_is_alive(wb->ctx, wb->stage_content) ? wb->stage_content : wb->stage_node;
        wb_ab_find_scroll_walk(wb->ctx, walk_root, 0, info->scroll_to, &best, &best_score);
        if (!ig_node_is_null(best)) return best;
    }
    return IG_NODE_NULL;
}

static void wb_ab_scroll_to_active(wb_host_t *wb) {
    if (!wb || !wb->ctx || ig_ab_count(wb->ctx) == 0u) return;
    int32_t ai = ig_ab_active_idx(wb->ctx);
    ig_ab_item_info_t info;
    if (ai < 0 || !ig_ab_item_info(wb->ctx, (uint32_t)ai, &info)) return;
    ig_node_t target = wb_ab_find_target_node(wb, &info);
    if (!ig_node_is_null(target)) {
        (void)ig_node_scroll_into_view(wb->ctx, target, NULL);
        wb_ab_position_diff_outlines(wb);
        wb_comments_position_pins(wb);
    }
}

/* ==================== Retained Scene-Graph Snapshot & Diff Engine ==================== */

static bool wb_snap_push(wb_snap_list_t *list, const wb_snap_node_t *item) {
    if (list->count >= WB_SNAP_MAX_NODES) return false;
    if (list->count >= list->cap) {
        uint32_t ncap = list->cap ? (list->cap * 2u) : 128u;
        if (ncap > WB_SNAP_MAX_NODES) ncap = WB_SNAP_MAX_NODES;
        wb_snap_node_t *nn = (wb_snap_node_t *)realloc(list->nodes, (size_t)ncap * sizeof(wb_snap_node_t));
        if (!nn) return false;
        list->nodes = nn;
        list->cap   = ncap;
    }
    list->nodes[list->count++] = *item;
    return true;
}

static uint64_t wb_hash_mix64(uint64_t h, uint64_t v) {
    h ^= v;
    h *= 1099511628211ULL;
    return h;
}

static void wb_snap_walk(const ig_ctx_t *ctx, ig_node_t node, int depth,
                         ig_rect_t stage_r, float sum_sx, float sum_sy,
                         uint64_t parent_hash, uint32_t parent_snap_idx,
                         wb_snap_list_t *out) {
    if (ig_node_is_null(node) || !ig_node_is_alive(ctx, node) || out->count >= WB_SNAP_MAX_NODES) return;
    const ig_layout_in_t *li = ig_node_get_layout(ctx, node);
    if (li && li->display == IG_DISPLAY_NONE) return;
    const ig_style_t *st = ig_node_get_style(ctx, node);
    if (st && st->opacity <= 0.01f) return;

    const ig_layout_out_t *lo = ig_node_get_rect_out(ctx, node);
    if (!lo) return;
    ig_rect_t r = lo->rect;

    uint32_t my_snap_idx = parent_snap_idx;
    uint64_t my_hash     = parent_hash;

    if (depth > 0 && r.w > 0.5f && r.h > 0.5f) {
        wb_snap_node_t sn;
        memset(&sn, 0, sizeof(sn));
        sn.node            = node;
        sn.path_hash       = parent_hash;
        sn.parent_hash     = parent_hash;
        sn.parent_snap_idx = parent_snap_idx;
        sn.kind            = (uint8_t)ig_node_kind(ctx, node);
        ig_a11y_info_t ai;
        memset(&ai, 0, sizeof(ai));
        (void)ig_a11y_get_info(ctx, node, &ai);
        sn.role       = (uint8_t)ai.role;
        sn.has_chrome = (st != NULL) &&
                        (st->bg_kind != IG_BG_NONE || st->border_w > 0.01f ||
                         st->elev != IG_ELEV_0 || st->backdrop_blur_px > 0.01f);
        sn.cx         = (r.x - stage_r.x) + sum_sx;
        sn.cy         = (r.y - stage_r.y) + sum_sy;
        sn.w          = r.w;
        sn.h          = r.h;
        sn.style_hash = ig_ab_node_visual_hash(ctx, node);
        if (sn.kind == (uint8_t)IG_NODE_TEXT) {
            const char *txt = ig_node_get_text(ctx, node);
            if (txt && txt[0]) {
                snprintf(sn.text, sizeof(sn.text), "%s", txt);
                sn.text_hash = ig_hash_str(txt);
            }
        } else if (ai.label && ai.label[0]) {
            sn.text_hash = ig_hash_str(ai.label);
        }
        my_snap_idx = out->count;
        (void)wb_snap_push(out, &sn);
    }

    float next_sx = sum_sx + ((li && li->scroll_x) ? lo->scroll_x : 0.0f);
    float next_sy = sum_sy + ((li && li->scroll_y) ? lo->scroll_y : 0.0f);

    uint32_t vis_idx = 0u;
    for (ig_node_t ch = ig_node_first_child(ctx, node);
         !ig_node_is_null(ch);
         ch = ig_node_next_sibling(ctx, ch)) {
        if (!ig_node_is_alive(ctx, ch)) continue;
        const ig_layout_in_t *cli = ig_node_get_layout(ctx, ch);
        if (cli && cli->display == IG_DISPLAY_NONE) continue;
        uint64_t ch_hash = wb_hash_mix64(my_hash, ((uint64_t)vis_idx << 8) | (uint64_t)ig_node_kind(ctx, ch));
        wb_snap_walk(ctx, ch, depth + 1, stage_r, next_sx, next_sy, ch_hash, my_snap_idx, out);
        vis_idx++;
    }
}

static void wb_ab_capture_snapshot(const wb_host_t *wb, wb_snap_list_t *out) {
    out->count = 0u;
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->stage_node)) return;
    ig_rect_t sr = ig_node_rect(wb->ctx, wb->stage_node);
    if (sr.w <= 1.0f || sr.h <= 1.0f) return;
    ig_node_t walk_root = ig_node_is_alive(wb->ctx, wb->stage_content) ? wb->stage_content : wb->stage_node;
    wb_snap_walk(wb->ctx, walk_root, 0, sr, 0.0f, 0.0f,
                 14695981039346656037ULL, UINT32_MAX, out);
}

static void wb_ab_set_diff_visible(wb_host_t *wb, bool visible) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->diff_layer)) return;
    ig_node_set_display(wb->ctx, wb->diff_layer, visible ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
}

static void wb_ab_position_diff_outlines(wb_host_t *wb) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->diff_layer)) return;
    bool show_layer = (ig_ab_count(wb->ctx) > 0u && !wb->ab_peeking && wb->drawer_tab == 0);
    ig_node_set_display(wb->ctx, wb->diff_layer, show_layer ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    if (!show_layer) return;

    for (uint32_t i = 0u; i < wb->diff_outline_count; i++) {
        wb_diff_outline_t *ol = &wb->diff_outlines[i];
        if (!ig_node_is_alive(wb->ctx, ol->box_node)) continue;
        ig_rect_t nr, clip_r;
        bool vis = ig_node_is_alive(wb->ctx, ol->target_node) &&
                   wb_node_visible_clip_rect(wb->ctx, ol->target_node, wb->stage_node, &nr, &clip_r);
        ig_rect_t vr = { 0.0f, 0.0f, 0.0f, 0.0f };
        if (vis) {
            const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
            float pad_x = tok ? ig_rem_px(tok, 0.38f) : 6.0f;
            float pad_y = tok ? ig_rem_px(tok, 0.26f) : 4.0f;
            ig_rect_t padded = {
                nr.x - pad_x,
                nr.y - pad_y,
                nr.w + 2.0f * pad_x,
                nr.h + 2.0f * pad_y,
            };
            vr = ig_rect_intersect(padded, clip_r);
            if (vr.w <= 2.0f || vr.h <= 2.0f) vis = false;
        }
        if (vis != ol->last_vis ||
            (vis && (fabsf(vr.x - ol->last_x) > 0.5f || fabsf(vr.y - ol->last_y) > 0.5f ||
                     fabsf(vr.w - ol->last_w) > 0.5f || fabsf(vr.h - ol->last_h) > 0.5f))) {
            ig_layout_in_t li = *ig_node_get_layout(wb->ctx, ol->box_node);
            li.display = vis ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE;
            li.pos     = IG_POS_ABSOLUTE;
            if (vis) {
                li.inset_x = ig_px(vr.x);
                li.inset_y = ig_px(vr.y);
                li.width   = ig_px(vr.w);
                li.height  = ig_px(vr.h);
            }
            ig_node_set_layout(wb->ctx, ol->box_node, &li);
            ol->last_vis = vis;
            ol->last_x   = vr.x;
            ol->last_y   = vr.y;
            ol->last_w   = vr.w;
            ol->last_h   = vr.h;
        }
    }
}

static void wb_ab_rebuild_diff_outlines(wb_host_t *wb) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->diff_layer)) return;
    if (!ig_scope_is_null(wb->diff_scope)) {
        ig_scope_dispose(wb->ctx, wb->diff_scope);
        wb->diff_scope = IG_SCOPE_NULL;
    }
    ig_node_clear_children(wb->ctx, wb->diff_layer);
    if (wb->diff_outline_count == 0u) {
        wb_ab_position_diff_outlines(wb);
        return;
    }

    const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
    wb->diff_scope = ig_scope_create(wb->ctx, ig_scope_current(wb->ctx));
    ig_scope_push(wb->ctx, wb->diff_scope);
    IG_MOUNT(wb->ctx, wb->diff_layer) {
        for (uint32_t i = 0u; i < wb->diff_outline_count; i++) {
            wb_diff_outline_t *ol = &wb->diff_outlines[i];
            ig_color_tok_t btok = IG_TOK_ACCENT_FG;
            float fill_alpha = 0.07f;
            if (ol->kind == WB_DIFF_ADDED) {
                btok = IG_TOK_SUCCESS_FG;
            } else if (ol->kind == WB_DIFF_MOVED) {
                btok = IG_TOK_WARNING_FG;
            } else if (ol->kind == WB_DIFF_SPOTLIGHT) {
                btok = IG_TOK_ACCENT_FG;
                fill_alpha = 0.04f;
            }
            ig_rgba_t tint = tok ? ig_rgba_a(ig_tok_color(tok, btok), fill_alpha)
                                 : ig_rgba_a(ig_tok_color(tok, IG_TOK_ACCENT_FG), fill_alpha);
            ig_node_t box = ig_build_box(wb->ctx, &(ig_box_t){
                .style = {
                    .bg_color   = tint,
                    .border_tok = btok,
                    .border_w   = 1.5f,
                    .radius_rem = 0.38f,
                },
            });
            ig_layout_in_t li = ig_layout_in_default();
            li.display = IG_DISPLAY_NONE;
            li.pos     = IG_POS_ABSOLUTE;
            ig_node_set_layout(wb->ctx, box, &li);
            ig_node_set_pointer_events(wb->ctx, box, IG_PE_NONE);
            ol->box_node = box;
            ol->last_vis = false;
        }
    }
    ig_scope_pop(wb->ctx);
    wb_ab_position_diff_outlines(wb);
}

static bool wb_ab_geom_changed(const wb_snap_node_t *a, const wb_snap_node_t *b) {
    float dx = fabsf(a->cx - b->cx);
    float dw = fabsf(a->w  - b->w);
    float dh = fabsf(a->h  - b->h);
    /* Suppress pure vertical document-flow push-downs (only dy changed while x/w/h stayed constant) */
    return dx > 2.0f || dw > 2.0f || dh > 2.0f;
}

static bool wb_ab_base_cache_valid(const wb_host_t *wb, const ig_ab_item_info_t *cur, const char *cur_route) {
    if (!wb || !wb->ab_base_valid || !cur) return false;
    ig_rect_t sr = ig_node_rect(wb->ctx, wb->stage_node);
    const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
    int32_t sw = (int32_t)lroundf(sr.w);
    int32_t sh = (int32_t)lroundf(sr.h);
    int32_t rx = tok ? (int32_t)lroundf(tok->rem_px * 10.0f) : 140;
    bool    dk = tok ? tok->is_dark : true;
    int32_t pr = (int32_t)ig_theme_get_preset(wb->ctx);

    return strcmp(wb->ab_base_item_id, cur->id) == 0 &&
           strcmp(wb->ab_base_route, cur_route) == 0 &&
           wb->ab_base_stage_w == sw &&
           wb->ab_base_stage_h == sh &&
           wb->ab_base_rem_x10 == rx &&
           wb->ab_base_dark == dk &&
           wb->ab_base_preset == pr &&
           wb->ab_base_reload_gen == wb->reload_gen;
}

static void wb_ab_store_base_cache_key(wb_host_t *wb, const ig_ab_item_info_t *cur, const char *cur_route) {
    ig_rect_t sr = ig_node_rect(wb->ctx, wb->stage_node);
    const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
    snprintf(wb->ab_base_item_id, sizeof(wb->ab_base_item_id), "%s", cur->id);
    snprintf(wb->ab_base_route, sizeof(wb->ab_base_route), "%s", cur_route);
    wb->ab_base_stage_w    = (int32_t)lroundf(sr.w);
    wb->ab_base_stage_h    = (int32_t)lroundf(sr.h);
    wb->ab_base_rem_x10    = tok ? (int32_t)lroundf(tok->rem_px * 10.0f) : 140;
    wb->ab_base_dark       = tok ? tok->is_dark : true;
    wb->ab_base_preset     = (int32_t)ig_theme_get_preset(wb->ctx);
    wb->ab_base_reload_gen = wb->reload_gen;
    wb->ab_base_valid      = true;
}

static void wb_ab_compute_diff(wb_host_t *wb) {
    if (!wb || !wb->ctx || wb->in_layout_cb) return;
    wb->diff_outline_count = 0u;
    wb->ab_diff_modified   = 0u;
    wb->ab_diff_added      = 0u;
    wb->ab_diff_moved      = 0u;
    wb->ab_text_diff_count = 0u;
    wb->ab_diff_summary[0] = '\0';

    uint32_t ab_n = ig_ab_count(wb->ctx);
    int32_t  ai   = ig_ab_active_idx(wb->ctx);
    ig_ab_item_info_t cur;
    if (ab_n == 0u || ai < 0 || !ig_ab_item_info(wb->ctx, (uint32_t)ai, &cur)) {
        wb_ab_rebuild_diff_outlines(wb);
        return;
    }

    char cur_route[128];
    wb_current_route(wb, cur_route, sizeof(cur_route));

    /* Option 0 (Original): cache baseline directly & draw subtle spotlight on target */
    if (cur.selected_idx == 0) {
        wb_ab_capture_snapshot(wb, &wb->ab_base_snap);
        wb_ab_store_base_cache_key(wb, &cur, cur_route);
        snprintf(wb->ab_diff_summary, sizeof(wb->ab_diff_summary), "Original");
        ig_node_t tgt = wb_ab_find_target_node(wb, &cur);
        if (!ig_node_is_null(tgt)) {
            wb->diff_outlines[0].target_node = tgt;
            wb->diff_outlines[0].kind        = WB_DIFF_SPOTLIGHT;
            wb->diff_outline_count           = 1u;
        }
        wb_ab_rebuild_diff_outlines(wb);
        return;
    }

    /* Candidate Option > 0: lazily capture Baseline (Option 0) synchronously with 0 visible flash */
    if (!wb_ab_base_cache_valid(wb, &cur, cur_route) && !ig_sig_is_null(cur.sig)) {
        int32_t saved_opt = cur.selected_idx;
        (void)ig_ab_preview_set_now(wb->ctx, cur.sig, 0);
        ig_layout_solve(wb->ctx, wb->win);
        wb_ab_capture_snapshot(wb, &wb->ab_base_snap);
        wb_ab_store_base_cache_key(wb, &cur, cur_route);

        (void)ig_ab_preview_set_now(wb->ctx, cur.sig, saved_opt);
        ig_layout_solve(wb->ctx, wb->win);
    }

    wb_snap_list_t cand;
    memset(&cand, 0, sizeof(cand));
    wb_ab_capture_snapshot(wb, &cand);

    uint32_t bn = wb->ab_base_snap.count;
    uint32_t cn = cand.count;
    if (cn == 0u) {
        free(cand.nodes);
        snprintf(wb->ab_diff_summary, sizeof(wb->ab_diff_summary), "Matches Original");
        wb_ab_rebuild_diff_outlines(wb);
        return;
    }

    uint8_t *base_used  = (uint8_t *)calloc(bn ? bn : 1u, 1u);
    int32_t *cand_match = (int32_t *)malloc((size_t)cn * sizeof(int32_t));
    uint8_t *cand_diff  = (uint8_t *)calloc(cn, 1u);
    if (!base_used || !cand_match || !cand_diff) {
        free(base_used); free(cand_match); free(cand_diff); free(cand.nodes);
        return;
    }
    for (uint32_t ci = 0u; ci < cn; ci++) cand_match[ci] = -1;

    /* Pass 1: exact (path_hash, kind, text_hash, style_hash) */
    for (uint32_t ci = 0u; ci < cn; ci++) {
        const wb_snap_node_t *c = &cand.nodes[ci];
        for (uint32_t bi = 0u; bi < bn; bi++) {
            if (base_used[bi]) continue;
            const wb_snap_node_t *b = &wb->ab_base_snap.nodes[bi];
            if (b->path_hash == c->path_hash && b->kind == c->kind &&
                b->text_hash == c->text_hash && b->style_hash == c->style_hash) {
                base_used[bi]  = 1u;
                cand_match[ci] = (int32_t)bi;
                cand_diff[ci]  = wb_ab_geom_changed(c, b) ? (uint8_t)WB_DIFF_MOVED : (uint8_t)WB_DIFF_NONE;
                break;
            }
        }
    }

    /* Pass 2: relocated unchanged text nodes (same kind, non-empty text_hash, style_hash, nearest) */
    for (uint32_t ci = 0u; ci < cn; ci++) {
        if (cand_match[ci] >= 0) continue;
        const wb_snap_node_t *c = &cand.nodes[ci];
        if (c->kind != (uint8_t)IG_NODE_TEXT || !c->text[0]) continue;
        int32_t best_bi = -1;
        float best_d = 1e9f;
        for (uint32_t bi = 0u; bi < bn; bi++) {
            if (base_used[bi]) continue;
            const wb_snap_node_t *b = &wb->ab_base_snap.nodes[bi];
            if (b->kind == c->kind && b->text_hash == c->text_hash && b->style_hash == c->style_hash) {
                float d = hypotf(c->cx - b->cx, c->cy - b->cy);
                if (d < best_d) { best_d = d; best_bi = (int32_t)bi; }
            }
        }
        if (best_bi >= 0) {
            base_used[best_bi] = 1u;
            cand_match[ci]     = best_bi;
            cand_diff[ci]      = wb_ab_geom_changed(c, &wb->ab_base_snap.nodes[best_bi])
                               ? (uint8_t)WB_DIFF_MOVED : (uint8_t)WB_DIFF_NONE;
        }
    }

    /* Pass 3: same (path_hash, kind) -> modified text/style or resized/moved */
    for (uint32_t ci = 0u; ci < cn; ci++) {
        if (cand_match[ci] >= 0) continue;
        const wb_snap_node_t *c = &cand.nodes[ci];
        for (uint32_t bi = 0u; bi < bn; bi++) {
            if (base_used[bi]) continue;
            const wb_snap_node_t *b = &wb->ab_base_snap.nodes[bi];
            if (b->path_hash == c->path_hash && b->kind == c->kind) {
                base_used[bi]  = 1u;
                cand_match[ci] = (int32_t)bi;
                bool mod = (b->text_hash != c->text_hash || b->style_hash != c->style_hash);
                if (mod)                         cand_diff[ci] = (uint8_t)WB_DIFF_MODIFIED;
                else if (wb_ab_geom_changed(c, b)) cand_diff[ci] = (uint8_t)WB_DIFF_MOVED;
                else                             cand_diff[ci] = (uint8_t)WB_DIFF_NONE;
                break;
            }
        }
    }

    /* Pass 4: shifted text nodes near same vertical band -> modified text */
    for (uint32_t ci = 0u; ci < cn; ci++) {
        if (cand_match[ci] >= 0) continue;
        const wb_snap_node_t *c = &cand.nodes[ci];
        if (c->kind != (uint8_t)IG_NODE_TEXT || !c->text[0]) continue;
        int32_t best_bi = -1;
        float best_d = 96.0f;
        for (uint32_t bi = 0u; bi < bn; bi++) {
            if (base_used[bi]) continue;
            const wb_snap_node_t *b = &wb->ab_base_snap.nodes[bi];
            if (b->kind == (uint8_t)IG_NODE_TEXT && b->text[0] && b->role == c->role) {
                float d = hypotf(c->cx - b->cx, c->cy - b->cy);
                if (d < best_d) { best_d = d; best_bi = (int32_t)bi; }
            }
        }
        if (best_bi >= 0) {
            base_used[best_bi] = 1u;
            cand_match[ci]     = best_bi;
            cand_diff[ci]      = (uint8_t)WB_DIFF_MODIFIED;
        }
    }

    /* Pass 5: remaining unmatched nodes are Added */
    for (uint32_t ci = 0u; ci < cn; ci++) {
        if (cand_match[ci] < 0) {
            cand_diff[ci] = (uint8_t)WB_DIFF_ADDED;
        }
    }

    /* Propagate flagged descendants bottom-up in O(N) (pre-order guarantees parent_snap_idx < ci) */
    uint8_t *desc_changed = (uint8_t *)calloc(cn, 1u);
    if (desc_changed) {
        for (uint32_t ci = cn; ci-- > 0u; ) {
            if (cand_diff[ci] != (uint8_t)WB_DIFF_NONE || desc_changed[ci]) {
                uint32_t p = cand.nodes[ci].parent_snap_idx;
                if (p != UINT32_MAX && p < cn) desc_changed[p] = 1u;
            }
        }
    }

    /* Suppress flow-ripple wrappers & redundant nested outlines, then gather summary + word diffs */
    uint8_t *emit_flag = (uint8_t *)calloc(cn, 1u);
    if (emit_flag) {
        ig_rect_t sr = ig_node_rect(wb->ctx, wb->stage_node);
        for (uint32_t ci = 0u; ci < cn; ci++) {
            uint8_t dk = cand_diff[ci];
            if (dk == (uint8_t)WB_DIFF_NONE) continue;
            const wb_snap_node_t *c = &cand.nodes[ci];

            /* Skip full-stage / page-tall transparent scroll-content wrapper noise */
            if (dk == (uint8_t)WB_DIFF_MOVED && c->kind == (uint8_t)IG_NODE_BOX) {
                if (c->w >= sr.w - 4.0f && c->h >= sr.h - 4.0f) continue;
                if (!c->has_chrome && desc_changed && desc_changed[ci]) continue;
            }

            /* Suppress passive ancestor height-ripple containers (own style, x, and width
             * unchanged; height only grew/shrank because a flagged descendant changed) */
            if (dk == (uint8_t)WB_DIFF_MOVED && c->kind == (uint8_t)IG_NODE_BOX &&
                cand_match[ci] >= 0 && desc_changed && desc_changed[ci]) {
                const wb_snap_node_t *b = &wb->ab_base_snap.nodes[cand_match[ci]];
                if (fabsf(c->cx - b->cx) <= 2.0f && fabsf(c->w - b->w) <= 2.0f) {
                    continue;
                }
            }

            /* Suppress passive flex/grid stretch-ripple siblings (e.g. adjacent card or
             * accent bar stretched vertically only because a sibling in the same row grew) */
            if (dk == (uint8_t)WB_DIFF_MOVED && c->kind == (uint8_t)IG_NODE_BOX &&
                cand_match[ci] >= 0 && c->parent_snap_idx != UINT32_MAX && c->parent_snap_idx < cn) {
                uint32_t p = c->parent_snap_idx;
                if (desc_changed && desc_changed[p] && cand_match[p] >= 0) {
                    const wb_snap_node_t *b  = &wb->ab_base_snap.nodes[cand_match[ci]];
                    const wb_snap_node_t *pc = &cand.nodes[p];
                    const wb_snap_node_t *pb = &wb->ab_base_snap.nodes[cand_match[p]];
                    float dh  = c->h  - b->h;
                    float pdh = pc->h - pb->h;
                    if (fabsf(c->cx - b->cx) <= 2.0f && fabsf(c->w - b->w) <= 2.0f &&
                        fabsf(dh - pdh) <= 2.5f && fabsf(pdh) > 2.0f) {
                        bool sib_changed = false;
                        for (uint32_t si = 0u; si < cn; si++) {
                            if (si != ci && cand.nodes[si].parent_snap_idx == p &&
                                (cand_diff[si] == (uint8_t)WB_DIFF_MODIFIED ||
                                 cand_diff[si] == (uint8_t)WB_DIFF_ADDED ||
                                 desc_changed[si])) {
                                sib_changed = true;
                                break;
                            }
                        }
                        if (sib_changed) continue;
                    }
                }
            }

            /* Suppress child ADDED outlines inside an already-ADDED ancestor */
            if (dk == (uint8_t)WB_DIFF_ADDED) {
                bool anc_added = false;
                uint32_t p = c->parent_snap_idx;
                while (p != UINT32_MAX && p < cn) {
                    if (cand_diff[p] == (uint8_t)WB_DIFF_ADDED) { anc_added = true; break; }
                    p = cand.nodes[p].parent_snap_idx;
                }
                if (anc_added) continue;
            }

            /* Deduplicate child MOVED outlines already explained by an emitted MOVED ancestor */
            if (dk == (uint8_t)WB_DIFF_MOVED && cand_match[ci] >= 0) {
                const wb_snap_node_t *b = &wb->ab_base_snap.nodes[cand_match[ci]];
                float dx = c->cx - b->cx;
                float dw = c->w  - b->w,  dh = c->h  - b->h;
                bool anc_explained = false;
                uint32_t p = c->parent_snap_idx;
                while (p != UINT32_MAX && p < cn) {
                    if (emit_flag[p] == (uint8_t)WB_DIFF_MOVED && cand_match[p] >= 0) {
                        const wb_snap_node_t *pc = &cand.nodes[p];
                        const wb_snap_node_t *pb = &wb->ab_base_snap.nodes[cand_match[p]];
                        float pdx = pc->cx - pb->cx;
                        float pdw = pc->w  - pb->w, pdh = pc->h - pb->h;
                        if (fabsf(dx - pdx) <= 2.5f &&
                            (fabsf(dw) <= 2.0f || fabsf(dw - pdw) <= 2.5f) &&
                            (fabsf(dh) <= 2.0f || fabsf(dh - pdh) <= 2.5f)) {
                            anc_explained = true;
                            break;
                        }
                    }
                    p = cand.nodes[p].parent_snap_idx;
                }
                if (anc_explained) continue;
            }

            emit_flag[ci] = dk;
            if (dk == (uint8_t)WB_DIFF_MODIFIED) {
                wb->ab_diff_modified++;
                if (c->kind == (uint8_t)IG_NODE_TEXT && cand_match[ci] >= 0 &&
                    wb->ab_text_diff_count < WB_DIFF_MAX_TEXTS) {
                    const wb_snap_node_t *b = &wb->ab_base_snap.nodes[cand_match[ci]];
                    if (b->text[0] && c->text[0] && strcmp(b->text, c->text) != 0) {
                        bool dup = false;
                        for (uint32_t ti = 0u; ti < wb->ab_text_diff_count; ti++) {
                            if (strcmp(wb->ab_text_diffs[ti].old_text, b->text) == 0 &&
                                strcmp(wb->ab_text_diffs[ti].new_text, c->text) == 0) {
                                dup = true; break;
                            }
                        }
                        if (!dup) {
                            wb_text_diff_t *td = &wb->ab_text_diffs[wb->ab_text_diff_count++];
                            snprintf(td->old_text, sizeof(td->old_text), "%s", b->text);
                            snprintf(td->new_text, sizeof(td->new_text), "%s", c->text);
                        }
                    }
                }
            } else if (dk == (uint8_t)WB_DIFF_ADDED) {
                wb->ab_diff_added++;
            } else if (dk == (uint8_t)WB_DIFF_MOVED) {
                wb->ab_diff_moved++;
            }
        }

        /* Prioritize MODIFIED -> ADDED -> MOVED for stage diff outlines */
        static const uint8_t k_prio[3] = {
            (uint8_t)WB_DIFF_MODIFIED, (uint8_t)WB_DIFF_ADDED, (uint8_t)WB_DIFF_MOVED
        };
        for (int pass = 0; pass < 3 && wb->diff_outline_count < WB_DIFF_MAX_OUTLINES; pass++) {
            for (uint32_t ci = 0u; ci < cn && wb->diff_outline_count < WB_DIFF_MAX_OUTLINES; ci++) {
                if (emit_flag[ci] != k_prio[pass]) continue;
                wb_diff_outline_t *ol = &wb->diff_outlines[wb->diff_outline_count++];
                memset(ol, 0, sizeof(*ol));
                ol->target_node = cand.nodes[ci].node;
                ol->kind        = (wb_diff_kind_t)emit_flag[ci];
            }
        }
        free(emit_flag);
    }
    free(desc_changed);

    /* Format 1-line summary */
    size_t pos = 0u;
    if (wb->ab_diff_modified > 0u) {
        pos += (size_t)snprintf(wb->ab_diff_summary + pos, sizeof(wb->ab_diff_summary) - pos,
                                "%u modified", wb->ab_diff_modified);
    }
    if (wb->ab_diff_added > 0u) {
        pos += (size_t)snprintf(wb->ab_diff_summary + pos, sizeof(wb->ab_diff_summary) - pos,
                                "%s%u added", pos ? " \xC2\xB7 " : "", wb->ab_diff_added);
    }
    if (wb->ab_diff_moved > 0u) {
        pos += (size_t)snprintf(wb->ab_diff_summary + pos, sizeof(wb->ab_diff_summary) - pos,
                                "%s%u moved/resized", pos ? " \xC2\xB7 " : "", wb->ab_diff_moved);
    }
    if (pos == 0u) {
        snprintf(wb->ab_diff_summary, sizeof(wb->ab_diff_summary), "Matches Original");
    }

    free(base_used);
    free(cand_match);
    free(cand_diff);
    free(cand.nodes);
    wb_ab_rebuild_diff_outlines(wb);
}

/* ==================== Pure-C11 Word-Level LCS Diff for Sidebar ==================== */

typedef struct {
    const char *ptr;
    uint32_t    len;
} wb_word_slice_t;

static uint32_t wb_split_words(const char *s, wb_word_slice_t *out, uint32_t max_w) {
    uint32_t n = 0u;
    const char *p = s ? s : "";
    while (*p && n < max_w) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        const char *st = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        out[n].ptr = st;
        out[n].len = (uint32_t)(p - st);
        n++;
    }
    return n;
}

static bool wb_word_eq(wb_word_slice_t a, wb_word_slice_t b) {
    return a.len == b.len && memcmp(a.ptr, b.ptr, a.len) == 0;
}

typedef struct {
    uint8_t         op; /* 0 = EQ, 1 = DEL, 2 = INS */
    wb_word_slice_t w;
} wb_diff_tok_t;

static void wb_build_word_diff(const char *old_s, const char *new_s,
                               char *out_txt, size_t out_cap,
                               ig_text_span_t *out_spans, uint32_t *out_span_count,
                               uint32_t max_spans) {
    out_txt[0] = '\0';
    *out_span_count = 0u;

    wb_word_slice_t ow[WB_DIFF_MAX_WORDS], nw[WB_DIFF_MAX_WORDS];
    uint32_t m = wb_split_words(old_s, ow, WB_DIFF_MAX_WORDS);
    uint32_t n = wb_split_words(new_s, nw, WB_DIFF_MAX_WORDS);

    uint32_t cols = n + 1u;
    uint16_t *dp = (uint16_t *)calloc((size_t)(m + 1u) * cols, sizeof(uint16_t));
    wb_diff_tok_t *ops = (wb_diff_tok_t *)malloc((size_t)(m + n + 1u) * sizeof(wb_diff_tok_t));
    if (!dp || !ops) {
        free(dp); free(ops);
        snprintf(out_txt, out_cap, "%s", new_s ? new_s : "");
        return;
    }

    for (uint32_t i = m; i > 0u; i--) {
        for (uint32_t j = n; j > 0u; j--) {
            if (wb_word_eq(ow[i - 1u], nw[j - 1u])) {
                dp[(i - 1u) * cols + (j - 1u)] = (uint16_t)(dp[i * cols + j] + 1u);
            } else {
                uint16_t a = dp[i * cols + (j - 1u)];
                uint16_t b = dp[(i - 1u) * cols + j];
                dp[(i - 1u) * cols + (j - 1u)] = (a >= b) ? a : b;
            }
        }
    }

    uint32_t oc = 0u;
    uint32_t i = 0u, j = 0u;
    while (i < m || j < n) {
        if (i < m && j < n && wb_word_eq(ow[i], nw[j])) {
            ops[oc].op = 0u; ops[oc].w = ow[i]; oc++;
            i++; j++;
        } else if (i < m && (j == n || dp[(i + 1u) * cols + j] >= dp[i * cols + (j + 1u)])) {
            ops[oc].op = 1u; ops[oc].w = ow[i]; oc++;
            i++;
        } else {
            ops[oc].op = 2u; ops[oc].w = nw[j]; oc++;
            j++;
        }
    }

    /* Emit merged EQ / [-DEL] / [+INS] segments */
    size_t pos = 0u;
    uint32_t sp_n = 0u;
    uint32_t k = 0u;
    while (k < oc && pos + 8u < out_cap) {
        uint8_t op = ops[k].op;
        uint32_t k_end = k + 1u;
        while (k_end < oc && ops[k_end].op == op) k_end++;

        if (pos > 0u && pos + 2u < out_cap) out_txt[pos++] = ' ';
        uint32_t span_start = (uint32_t)pos;
        if (op == 1u && pos + 3u < out_cap) { out_txt[pos++] = '['; out_txt[pos++] = '-'; }
        else if (op == 2u && pos + 3u < out_cap) { out_txt[pos++] = '['; out_txt[pos++] = '+'; }

        for (uint32_t t = k; t < k_end; t++) {
            if (t > k && pos + 2u < out_cap) out_txt[pos++] = ' ';
            uint32_t wlen = ops[t].w.len;
            if (pos + wlen + 6u >= out_cap) {
                if (pos + 4u < out_cap) {
                    memcpy(out_txt + pos, "...", 3u);
                    pos += 3u;
                }
                break;
            }
            memcpy(out_txt + pos, ops[t].w.ptr, wlen);
            pos += wlen;
        }
        if ((op == 1u || op == 2u) && pos + 2u < out_cap) out_txt[pos++] = ']';

        uint32_t span_len = (uint32_t)pos - span_start;
        if ((op == 1u || op == 2u) && span_len > 0u && sp_n < max_spans) {
            ig_text_span_t *sp = &out_spans[sp_n++];
            memset(sp, 0, sizeof(*sp));
            sp->start  = span_start;
            sp->len    = span_len;
            sp->fg_tok = (op == 1u) ? IG_TOK_DANGER_FG : IG_TOK_SUCCESS_FG;
            sp->bold   = (op == 2u);
        }
        k = k_end;
    }
    out_txt[pos] = '\0';
    *out_span_count = sp_n;

    free(dp);
    free(ops);
}

/* ==================== A/B Review Interactive Handlers & Async Sync ==================== */

static void wb_on_async_ab_sync(ig_ctx_t *ctx, void *payload, void *ud) {
    (void)payload;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !ctx || ig_win_is_null(wb->win)) return;
    bool want_diff   = wb->ab_sync_want_diff;
    bool want_scroll = wb->ab_sync_want_scroll;
    bool want_drawer = wb->ab_sync_want_drawer;
    wb->ab_sync_posted      = false;
    wb->ab_sync_want_diff   = false;
    wb->ab_sync_want_scroll = false;
    wb->ab_sync_want_drawer = false;

    if (ig_ab_count(ctx) == 0u) return;
    if (!wb->in_layout_cb) {
        ig_frame_begin(ctx);
        ig_layout_solve(ctx, wb->win);
        ig_frame_end(ctx);
    }
    if (want_scroll) wb_ab_scroll_to_active(wb);
    if (want_diff)   wb_ab_compute_diff(wb);
    wb_comments_rebuild_pins(wb);
    wb_ab_update_review_pill(wb);
    if (want_drawer && wb->drawer_open && wb->drawer_tab == 0) {
        wb_comments_rebuild_drawer(wb);
    }
}

static void wb_ab_schedule_sync(wb_host_t *wb, bool want_diff, bool want_scroll, bool want_drawer) {
    if (!wb || !wb->ctx) return;
    if (want_diff)   wb->ab_sync_want_diff   = true;
    if (want_scroll) wb->ab_sync_want_scroll = true;
    if (want_drawer) wb->ab_sync_want_drawer = true;
    if (!wb->ab_sync_posted) {
        wb->ab_sync_posted = ig_async_post(wb->ctx, wb_on_async_ab_sync, NULL, wb);
    }
}

static void wb_ab_jump_to(wb_host_t *wb, uint32_t item_idx, int32_t opt_idx_or_neg1, bool open_review) {
    if (!wb || !wb->ctx) return;
    uint32_t n = ig_ab_count(wb->ctx);
    if (n == 0u || item_idx >= n) return;
    if (wb->ab_peeking) wb_ab_end_peek(wb);

    ig_ab_set_active_idx(wb->ctx, (int32_t)item_idx);
    if (opt_idx_or_neg1 >= 0) {
        (void)ig_ab_set_option(wb->ctx, item_idx, opt_idx_or_neg1);
    }

    ig_ab_item_info_t info;
    if (!ig_ab_item_info(wb->ctx, item_idx, &info)) return;

    if (open_review) {
        wb->drawer_tab = 0;
        if (!ig_sig_is_null(wb->drawer_tab_sig)) ig_sig_set_i32(wb->ctx, wb->drawer_tab_sig, 0);
        if (!wb->drawer_open) wb_comments_set_drawer_open(wb, true);
    }

    if (info.route[0]) {
        char cur_r[128];
        wb_current_route(wb, cur_r, sizeof(cur_r));
        if (!wb_routes_equal(cur_r, info.route)) {
            wb_navigate_to_route(wb, info.route);
        }
    }
    (void)wb_ab_save(wb);
    wb_ab_update_review_pill(wb);
    wb_ab_schedule_sync(wb, true, true, true);
}

static void wb_ab_end_peek(wb_host_t *wb) {
    if (!wb || !wb->ctx || !wb->ab_peeking) return;
    wb->ab_peeking = false;
    int32_t ai = ig_ab_active_idx(wb->ctx);
    ig_ab_item_info_t info;
    if (ai >= 0 && ig_ab_item_info(wb->ctx, (uint32_t)ai, &info) && !ig_sig_is_null(info.sig)) {
        ig_sig_set_i32(wb->ctx, info.sig, info.selected_idx);
    }
    wb_ab_set_diff_visible(wb, wb->drawer_tab == 0);
    wb_comments_rebuild_pins(wb);
    wb_ab_position_diff_outlines(wb);
}

static void wb_ab_on_peek_down(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !wb->ctx) return;
    int32_t ai = ig_ab_active_idx(wb->ctx);
    ig_ab_item_info_t info;
    if (ai < 0 || !ig_ab_item_info(wb->ctx, (uint32_t)ai, &info)) return;
    if (info.selected_idx <= 0 || ig_sig_is_null(info.sig)) return;
    wb->ab_peeking = true;
    ig_sig_set_i32(wb->ctx, info.sig, 0);
    wb_ab_set_diff_visible(wb, false);
    wb_comments_rebuild_pins(wb);
}

static void wb_ab_on_peek_up(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_ab_end_peek((wb_host_t *)ud);
}

static void wb_ab_on_item_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_ab_opt_cb_ud_t *ou = (wb_ab_opt_cb_ud_t *)ud;
    if (!ou || !ou->wb) return;
    wb_ab_jump_to(ou->wb, ou->item_idx, -1, true);
}

static void wb_ab_on_opt_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_ab_opt_cb_ud_t *ou = (wb_ab_opt_cb_ud_t *)ud;
    if (!ou || !ou->wb) return;
    wb_host_t *wb = ou->wb;
    if (wb->ab_peeking) wb_ab_end_peek(wb);
    ig_ab_item_info_t info;
    bool has_info = ig_ab_item_info(wb->ctx, ou->item_idx, &info);
    bool need_jump = false;
    if (has_info) {
        if (ou->option_idx == info.selected_idx) {
            need_jump = true;
        } else if (info.route[0]) {
            char cur_r[128];
            wb_current_route(wb, cur_r, sizeof(cur_r));
            if (!wb_routes_equal(cur_r, info.route)) need_jump = true;
        }
    }
    if (need_jump) {
        wb_ab_jump_to(wb, ou->item_idx, ou->option_idx, true);
        return;
    }
    (void)ig_ab_set_option(wb->ctx, ou->item_idx, ou->option_idx);
    (void)wb_ab_save(wb);
    wb_ab_update_review_pill(wb);
    wb_ab_schedule_sync(wb, true, false, true);
}

static void wb_ab_on_prev_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !wb->ctx) return;
    uint32_t n = ig_ab_count(wb->ctx);
    if (n <= 1u) return;
    int32_t ai = ig_ab_active_idx(wb->ctx);
    uint32_t prev = (ai <= 0) ? (n - 1u) : (uint32_t)(ai - 1);
    wb_ab_jump_to(wb, prev, -1, true);
}

static void wb_ab_on_next_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !wb->ctx) return;
    uint32_t n = ig_ab_count(wb->ctx);
    if (n <= 1u) return;
    int32_t ai = ig_ab_active_idx(wb->ctx);
    uint32_t next = ((uint32_t)(ai + 1)) % n;
    wb_ab_jump_to(wb, next, -1, true);
}

static void wb_ab_on_pick_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !wb->ctx) return;
    uint32_t n = ig_ab_count(wb->ctx);
    int32_t ai = ig_ab_active_idx(wb->ctx);
    ig_ab_item_info_t info;
    if (n == 0u || ai < 0 || !ig_ab_item_info(wb->ctx, (uint32_t)ai, &info)) return;
    if (wb->ab_peeking) wb_ab_end_peek(wb);

    (void)ig_ab_pick_option(wb->ctx, (uint32_t)ai, info.selected_idx);
    (void)wb_ab_save(wb);

    /* Advance to next unpicked item, or next item in queue */
    uint32_t next_idx = (uint32_t)ai;
    if (n > 1u) {
        bool found_unpicked = false;
        for (uint32_t step = 1u; step < n; step++) {
            uint32_t cand = ((uint32_t)ai + step) % n;
            ig_ab_item_info_t ci;
            if (ig_ab_item_info(wb->ctx, cand, &ci) && ci.picked_idx < 0) {
                next_idx = cand;
                found_unpicked = true;
                break;
            }
        }
        if (!found_unpicked) {
            next_idx = ((uint32_t)ai + 1u) % n;
        }
    }
    if (next_idx != (uint32_t)ai) {
        wb_ab_jump_to(wb, next_idx, -1, true);
    } else {
        wb_ab_update_review_pill(wb);
        wb_comments_rebuild_drawer(wb);
    }
}

static void wb_ab_on_pin_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !wb->ctx) return;
    wb->ab_pin_tag_mode         = true;
    wb->reopen_review_after_pin = true;
    wb_set_comment_mode(wb, true);
}

static void wb_on_drawer_tab_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    (void)ctx;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb) return;
    if (idx >= 0 && (uint32_t)idx < wb->drawer_tab_count) {
        wb->drawer_tab = wb->drawer_tab_map[idx];
    } else {
        wb->drawer_tab = 1;
    }
    wb_ab_set_diff_visible(wb, wb->drawer_tab == 0 && !wb->ab_peeking && ig_ab_count(wb->ctx) > 0u);
    wb_ab_update_review_pill(wb);
    wb_shaders_update_pill(wb);
    wb_comments_update_pins_badge(wb);
    wb_comments_rebuild_drawer(wb);
}

static void wb_ab_toggle_review_sidebar(wb_host_t *wb) {
    if (!wb || !wb->ctx || ig_ab_count(wb->ctx) == 0u) return;
    if (wb->drawer_open && wb->drawer_tab == 0) {
        wb_comments_set_drawer_open(wb, false);
    } else {
        wb->drawer_tab = 0;
        if (!ig_sig_is_null(wb->drawer_tab_sig)) ig_sig_set_i32(wb->ctx, wb->drawer_tab_sig, 0);
        wb_comments_set_drawer_open(wb, true);
        wb_ab_schedule_sync(wb, true, false, true);
    }
    wb_ab_update_review_pill(wb);
}

static void wb_on_review_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_ab_toggle_review_sidebar((wb_host_t *)ud);
}

static void wb_sync_ab_effect(ig_ctx_t *ctx, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!ctx || !wb) return;
    ig_sig_t vs = ig_ab_version_signal(ctx);
    if (!ig_sig_is_null(vs)) (void)ig_sig_get_i32(ctx, vs);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    wb_ab_update_review_pill(wb);
    if (wb->diff_outline_count > 0u) {
        wb_ab_rebuild_diff_outlines(wb);
    }
}

static void wb_render_review_tab(wb_host_t *wb, float list_max_h) {
    uint32_t n      = ig_ab_count(wb->ctx);
    uint32_t picked = wb_ab_count_picked(wb->ctx);
    int32_t  ai     = ig_ab_active_idx(wb->ctx);
    ig_ab_item_info_t info;
    if (n == 0u || ai < 0 || !ig_ab_item_info(wb->ctx, (uint32_t)ai, &info)) return;

    ig_node_t sc = ig_build_scroll(wb->ctx, &(ig_scroll_t){
        .scroll_y = true, .w = ig_pct(100.0f),
    });
    {
        ig_layout_in_t sli = *ig_node_get_layout(wb->ctx, sc);
        sli.max_h = ig_px(list_max_h);
        ig_node_set_layout(wb->ctx, sc, &sli);
    }

    IG_MOUNT(wb->ctx, sc) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.60f), .w = ig_pct(100.0f) }) {
            /* All-picked ready banner */
            if (picked == n) {
                char ready_txt[96];
                snprintf(ready_txt, sizeof(ready_txt), "All %u picked \xE2\x80\x94 ready for agent", n);
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.45f),
                                .w = ig_pct(100.0f), .pad = ig_pad_xy_rem(0.65f, 0.45f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_SUCCESS_FG,
                                .border_w = 1.0f, .radius_rem = 0.55f },
                }) {
                    IG_ICON(IG_ICON_CHECK, &(ig_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IG_TOK_SUCCESS_FG });
                    IG_TEXT(ready_txt, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true, .non_selectable = true,
                    });
                }
            }

            /* 1. Queue Header: < Prev | 1 / N · Title | Next > */
            char q_hdr[144];
            snprintf(q_hdr, sizeof(q_hdr), "%d / %u \xC2\xB7 %s", ai + 1, n, info.title);
            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.35f), .w = ig_pct(100.0f) }) {
                IG_ICON_BUTTON(&(ig_icon_btn_t){
                    .icon = IG_ICON_CHEVRON_LEFT, .a11y_label = "Previous review item",
                    .variant = IG_BTN_SURFACE, .disabled = (n <= 1u),
                    .on_click = wb_ab_on_prev_btn, .ud = wb,
                });
                wb_ab_opt_cb_ud_t *iu = (wb_ab_opt_cb_ud_t *)ig_scope_alloc(
                    wb->ctx, sizeof(wb_ab_opt_cb_ud_t));
                if (iu) { iu->wb = wb; iu->item_idx = (uint32_t)ai; iu->option_idx = -1; }
                ig_node_t item_hdr = ig_build_box(wb->ctx, &(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .w = ig_grow(1.0f), .min_h = ig_rem(2.1f),
                                .pad = ig_pad_xy_rem(0.35f, 0.25f), .gap = ig_rem(0.18f),
                                .align_x = IG_CENTER, .align_y = IG_CENTER,
                                .cursor = IG_CURSOR_POINTER },
                    .style  = { .radius_rem = 0.45f },
                    .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Jump to active review item",
                });
                ig_a11y_set_states(wb->ctx, item_hdr, IG_A11Y_STATE_FOCUSABLE, true);
                ig_node_on(wb->ctx, item_hdr, IG_EV_CLICK, false, wb_ab_on_item_click, iu);
                IG_INTO(item_hdr) {
                    IG_TEXT(q_hdr, &(ig_text_t){
                        .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
                        .wrap = true, .align = IG_TEXT_CENTER, .non_selectable = true,
                    });
                    if (info.picked_idx >= 0) {
                        IG_BADGE(&(ig_badge_t){ .text = "Picked", .tone = IG_TONE_SUCCESS });
                    }
                }
                IG_ICON_BUTTON(&(ig_icon_btn_t){
                    .icon = IG_ICON_CHEVRON_RIGHT, .a11y_label = "Next review item",
                    .variant = IG_BTN_SURFACE, .disabled = (n <= 1u),
                    .on_click = wb_ab_on_next_btn, .ud = wb,
                });
            }
            if (info.description[0]) {
                IG_TEXT(info.description, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true, .non_selectable = true,
                });
            }

            /* 2. Option Cards Stack */
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.40f), .w = ig_pct(100.0f) }) {
                for (uint32_t oi = 0u; oi < info.option_count; oi++) {
                    bool is_sel    = ((int32_t)oi == info.selected_idx);
                    bool is_picked = ((int32_t)oi == info.picked_idx);
                    wb_ab_opt_cb_ud_t *ou = (wb_ab_opt_cb_ud_t *)ig_scope_alloc(
                        wb->ctx, sizeof(wb_ab_opt_cb_ud_t));
                    if (ou) { ou->wb = wb; ou->item_idx = (uint32_t)ai; ou->option_idx = (int32_t)oi; }

                    char opt_a11y[128];
                    snprintf(opt_a11y, sizeof(opt_a11y), "Option %u: %s%s",
                             oi + 1u, info.options[oi], is_picked ? " (picked)" : "");

                    ig_node_t card = ig_build_box(wb->ctx, &(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .min_h = ig_rem(2.3f),
                                    .pad = ig_pad_xy_rem(0.68f, 0.52f), .gap = ig_rem(0.22f) },
                        .style  = { .bg_tok = is_sel ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_BASE,
                                    .border_tok = is_sel ? IG_TOK_ACCENT_FG : IG_TOK_NONE,
                                    .border_w = is_sel ? 1.5f : 0.0f,
                                    .inner_rim = is_sel ? 0.12f : 0.0f,
                                    .radius_rem = 0.55f },
                        .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = opt_a11y,
                    });
                    {
                        ig_style_t cst = *ig_node_get_style(wb->ctx, card);
                        cst.cursor = IG_CURSOR_POINTER;
                        ig_node_set_style(wb->ctx, card, &cst);
                    }
                    ig_a11y_set_states(wb->ctx, card, IG_A11Y_STATE_FOCUSABLE, true);
                    ig_a11y_set_states(wb->ctx, card, IG_A11Y_STATE_PRESSED, is_sel);
                    ig_node_on(wb->ctx, card, IG_EV_CLICK, false, wb_ab_on_opt_click, ou);

                    IG_INTO(card) {
                        IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.35f), .w = ig_pct(100.0f) }) {
                            IG_TEXT(info.options[oi], &(ig_text_t){
                                .role = IG_TYPE_SMALL,
                                .fg_tok = is_sel ? IG_TOK_ACCENT_FG : IG_TOK_FG_PRIMARY,
                                .wrap = true, .non_selectable = true,
                            });
                            IG_ROW(&(ig_row_t){ .align_y = IG_CENTER, .gap = ig_rem(0.25f) }) {
                                if (is_picked) {
                                    IG_ICON(IG_ICON_CHECK, &(ig_icon_spec_t){
                                        .size_rem = 0.85f, .fg_tok = IG_TOK_SUCCESS_FG,
                                    });
                                } else if (oi == 0u) {
                                    IG_TEXT("Base", &(ig_text_t){
                                        .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_TERTIARY, .non_selectable = true,
                                    });
                                }
                            }
                        }
                        if (info.option_notes[oi][0]) {
                            IG_TEXT(info.option_notes[oi], &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                                .wrap = true, .non_selectable = true,
                            });
                        }
                    }
                }
            }

            /* 3. Action Row: Peek Original | Pick | Pin */
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .wrap = true, .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                ig_node_t peek_btn = IG_BUTTON(&(ig_btn_t){
                    .label = "Peek Original",
                    .a11y_label = "Hold to peek Original baseline",
                    .icon = IG_ICON_EYE,
                    .variant = IG_BTN_SURFACE,
                    .disabled = (info.selected_idx == 0),
                });
                if (info.selected_idx > 0 && ig_node_is_alive(wb->ctx, peek_btn)) {
                    ig_node_on(wb->ctx, peek_btn, IG_EV_POINTER_DOWN,  false, wb_ab_on_peek_down, wb);
                    ig_node_on(wb->ctx, peek_btn, IG_EV_POINTER_UP,    false, wb_ab_on_peek_up,   wb);
                    ig_node_on(wb->ctx, peek_btn, IG_EV_POINTER_LEAVE, false, wb_ab_on_peek_up,   wb);
                }
                IG_BUTTON(&(ig_btn_t){
                    .label = "Pick",
                    .a11y_label = "Pick active option and advance",
                    .icon = IG_ICON_CHECK,
                    .variant = IG_BTN_SOLID,
                    .on_click = wb_ab_on_pick_btn, .ud = wb,
                });
                IG_BUTTON(&(ig_btn_t){
                    .label = "Pin",
                    .a11y_label = "Drop review pin on active option",
                    .icon = IG_ICON_MESSAGE,
                    .variant = IG_BTN_SURFACE,
                    .on_click = wb_ab_on_pin_btn, .ud = wb,
                });
            }

            /* 4. Automatic Rich Diff Section (when viewing candidate > 0) */
            if (info.selected_idx > 0) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                                .pad = ig_pad_xy_rem(0.68f, 0.55f), .gap = ig_rem(0.38f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .radius_rem = 0.55f },
                }) {
                    IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.35f), .w = ig_pct(100.0f), .wrap = true }) {
                        IG_TEXT("Diff vs Original", &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true,
                        });
                        IG_TEXT(wb->ab_diff_summary[0] ? wb->ab_diff_summary : "Matches Original", &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .non_selectable = true,
                        });
                    }
                    if (wb->ab_diff_modified > 0u || wb->ab_diff_added > 0u || wb->ab_diff_moved > 0u) {
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .wrap = true, .align_y = IG_CENTER }) {
                            if (wb->ab_diff_modified > 0u) {
                                IG_TEXT("\xE2\x97\x8F Modified", &(ig_text_t){
                                    .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG, .non_selectable = true,
                                });
                            }
                            if (wb->ab_diff_added > 0u) {
                                IG_TEXT("\xE2\x97\x8F Added", &(ig_text_t){
                                    .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_SUCCESS_FG, .non_selectable = true,
                                });
                            }
                            if (wb->ab_diff_moved > 0u) {
                                IG_TEXT("\xE2\x97\x8F Moved/Resized", &(ig_text_t){
                                    .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_WARNING_FG, .non_selectable = true,
                                });
                            }
                        }
                    }
                    for (uint32_t ti = 0u; ti < wb->ab_text_diff_count; ti++) {
                        char diff_buf[512];
                        ig_text_span_t spans[WB_DIFF_MAX_SPANS];
                        uint32_t sp_n = 0u;
                        wb_build_word_diff(wb->ab_text_diffs[ti].old_text,
                                           wb->ab_text_diffs[ti].new_text,
                                           diff_buf, sizeof(diff_buf),
                                           spans, &sp_n, WB_DIFF_MAX_SPANS);
                        if (diff_buf[0]) {
                            ig_node_t tn = ig_build_text(wb->ctx, diff_buf, &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                            });
                            if (sp_n > 0u) ig_node_set_text_spans(wb->ctx, tn, spans, sp_n);
                        }
                    }
                }
            }

            /* 5. Option-Scoped Pins & Sibling Option Pin Badges */
            uint32_t cur_pin_n = 0u;
            for (uint32_t ci = 0u; ci < wb->comment_count; ci++) {
                const wb_comment_t *c = &wb->comments[ci];
                if (strcmp(c->ab_id, info.id) == 0 && c->ab_option_idx == info.selected_idx &&
                    (!c->resolved || wb->show_resolved)) {
                    cur_pin_n++;
                }
            }

            bool has_sib_pins = false;
            for (uint32_t oi = 0u; oi < info.option_count; oi++) {
                if ((int32_t)oi != info.selected_idx && wb_ab_count_option_pins(wb, info.id, (int32_t)oi) > 0u) {
                    has_sib_pins = true;
                    break;
                }
            }

            if (cur_pin_n > 0u || has_sib_pins) {
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.38f), .w = ig_pct(100.0f) }) {
                    char pin_hdr[96];
                    snprintf(pin_hdr, sizeof(pin_hdr), "Pins on %s (%u)",
                             info.options[info.selected_idx], cur_pin_n);
                    IG_TEXT(pin_hdr, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .non_selectable = true,
                    });

                    for (uint32_t ci = 0u; ci < wb->comment_count; ci++) {
                        const wb_comment_t *c = &wb->comments[ci];
                        if (strcmp(c->ab_id, info.id) != 0 || c->ab_option_idx != info.selected_idx) continue;
                        if (c->resolved && !wb->show_resolved) continue;

                        wb_comment_cb_ud_t *cu = (wb_comment_cb_ud_t *)ig_scope_alloc(
                            wb->ctx, sizeof(wb_comment_cb_ud_t));
                        if (cu) { cu->wb = wb; cu->comment_id = c->id; }

                        char pid[24], j_a11y[96], r_a11y[64];
                        snprintf(pid, sizeof(pid), c->resolved ? "#%u Done" : "#%u", c->id);
                        snprintf(j_a11y, sizeof(j_a11y), "Jump to option pin #%u", c->id);
                        snprintf(r_a11y, sizeof(r_a11y), "%s option pin #%u", c->resolved ? "Reopen" : "Resolve", c->id);

                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                                        .pad = ig_pad_xy_rem(0.60f, 0.48f), .gap = ig_rem(0.28f) },
                            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .radius_rem = 0.50f },
                        }) {
                            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.30f), .w = ig_pct(100.0f) }) {
                                IG_BADGE(&(ig_badge_t){
                                    .text = pid,
                                    .tone = c->resolved ? IG_TONE_SUCCESS : IG_TONE_WARNING,
                                });
                                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.25f), .align_y = IG_CENTER }) {
                                    IG_BUTTON(&(ig_btn_t){
                                        .label = "Jump", .a11y_label = j_a11y,
                                        .variant = IG_BTN_TINTED,
                                        .on_click = wb_on_drawer_jump_btn, .ud = cu,
                                    });
                                    IG_BUTTON(&(ig_btn_t){
                                        .label = c->resolved ? "Reopen" : "Resolve", .a11y_label = r_a11y,
                                        .variant = IG_BTN_SURFACE,
                                        .on_click = wb_on_thread_resolve_btn, .ud = cu,
                                    });
                                }
                            }
                            IG_TEXT(c->text, &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                            });
                        }
                    }

                    if (has_sib_pins) {
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.30f), .wrap = true, .align_y = IG_CENTER }) {
                            for (uint32_t oi = 0u; oi < info.option_count; oi++) {
                                if ((int32_t)oi == info.selected_idx) continue;
                                uint32_t sp = wb_ab_count_option_pins(wb, info.id, (int32_t)oi);
                                if (sp == 0u) continue;
                                wb_ab_opt_cb_ud_t *ou = (wb_ab_opt_cb_ud_t *)ig_scope_alloc(
                                    wb->ctx, sizeof(wb_ab_opt_cb_ud_t));
                                if (ou) { ou->wb = wb; ou->item_idx = (uint32_t)ai; ou->option_idx = (int32_t)oi; }
                                char slbl[96], sa11y[128];
                                snprintf(slbl, sizeof(slbl), "%s (%u pin%s)", info.options[oi], sp, sp == 1u ? "" : "s");
                                snprintf(sa11y, sizeof(sa11y), "Switch to %s with %u open pin%s",
                                         info.options[oi], sp, sp == 1u ? "" : "s");
                                IG_BUTTON(&(ig_btn_t){
                                    .label = slbl, .a11y_label = sa11y,
                                    .variant = IG_BTN_TINTED,
                                    .on_click = wb_ab_on_opt_click, .ud = ou,
                                });
                            }
                        }
                    }
                }
            }
        }
    }
}

/* ==================== Module Mode: Dedicated Shaders Studio Tab ==================== */

typedef struct {
    wb_host_t *wb;
    int32_t    shader_idx;
} wb_sh_sel_ud_t;

static void wb_shaders_update_pill(wb_host_t *wb) {
    if (!wb || !wb->ctx || wb->shader_path[0]) return;
    uint32_t n = ig_shader_count(wb->ctx);
    wb->shaders_last_count = n;
    if (!ig_sig_is_null(wb->shaders_label_sig)) {
        char buf[48];
        if (wb->sh_isolated && wb->sh_isolated_name[0]) {
            snprintf(buf, sizeof(buf), "Shaders (%u)*", n);
        } else {
            snprintf(buf, sizeof(buf), "Shaders (%u)", n);
        }
        ig_sig_set_str(wb->ctx, wb->shaders_label_sig, buf);
    }
    if (ig_node_is_alive(wb->ctx, wb->shaders_btn)) {
        ig_node_set_display(wb->ctx, wb->shaders_btn, n > 0u ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    }
}

static int32_t wb_shader_resolve_token(const ig_ctx_t *ctx, const char *tok) {
    if (!ctx || !tok || !tok[0]) return -1;
    uint32_t n = ig_shader_count(ctx);
    if (n == 0u) return -1;
    /* 1. Exact name match */
    for (uint32_t i = 0u; i < n; i++) {
        ig_shader_info_t info;
        if (ig_shader_get_info(ctx, i, &info) && info.name && strcmp(info.name, tok) == 0) {
            return (int32_t)i;
        }
    }
    /* 2. Numeric handle ID or 0-based index */
    char *ep = NULL;
    unsigned long v = strtoul(tok, &ep, 10);
    if (ep && ep != tok && *ep == '\0') {
        for (uint32_t i = 0u; i < n; i++) {
            ig_shader_info_t info;
            if (ig_shader_get_info(ctx, i, &info) && info.id == (uint32_t)v) {
                return (int32_t)i;
            }
        }
        if (v < (unsigned long)n) return (int32_t)v;
    }
    return -1;
}

static bool wb_shader_find_src_path(const wb_host_t *wb, const ig_shader_info_t *info,
                                    char *out, size_t cap) {
    out[0] = '\0';
    if (!info) return false;
    if (info->source_path && info->source_path[0] && access(info->source_path, R_OK) == 0) {
        snprintf(out, cap, "%s", info->source_path);
        return true;
    }
    if (!info->name || !info->name[0]) return false;

    /* Sanitize shader name to leaf stem (e.g. "site.music_viz" -> "music_viz") */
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
    if (wb && wb->so_path[0]) {
        char dir[512];
        snprintf(dir, sizeof(dir), "%s", wb->so_path);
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

static void wb_shader_run_check_only(wb_host_t *wb, const char *src, const char *fname) {
    wb->sh_diag_count = 0u;
    wb->sh_diag_ok    = true;
    wb->sh_diag_summary[0] = '\0';
    if (!src || !src[0]) {
        snprintf(wb->sh_diag_summary, sizeof(wb->sh_diag_summary),
                 "No GLSL 450 source attached (precompiled SPIR-V binary).");
        return;
    }
    ig_shader_transpile_result_t res;
    bool ok = ig_shader_transpile_glsl(src, strlen(src), fname ? fname : "shader.frag", false, &res);
    wb->sh_diag_ok = ok && res.error_count == 0u;
    if (wb->sh_diag_ok) {
        snprintf(wb->sh_diag_summary, sizeof(wb->sh_diag_summary),
                 "igni shader check: 0 errors, %u warning%s (portable GLSL 450)",
                 res.warning_count, res.warning_count == 1u ? "" : "s");
    } else {
        snprintf(wb->sh_diag_summary, sizeof(wb->sh_diag_summary),
                 "igni shader check: %u error%s, %u warning%s",
                 res.error_count, res.error_count == 1u ? "" : "s",
                 res.warning_count, res.warning_count == 1u ? "" : "s");
    }
    for (uint32_t i = 0u; i < res.diag_count && wb->sh_diag_count < 4u; i++) {
        const ig_shader_diag_t *d = &res.diags[i];
        snprintf(wb->sh_diag_lines[wb->sh_diag_count], sizeof(wb->sh_diag_lines[0]),
                 "L%u:%u [%s] %.140s",
                 (unsigned)d->line, (unsigned)d->col, d->code, d->message);
        wb->sh_diag_count++;
    }
    ig_shader_transpile_result_free(&res);
}

static void wb_shader_load_selected(wb_host_t *wb, bool force_reload) {
    if (!wb || !wb->ctx) return;
    uint32_t n = ig_shader_count(wb->ctx);
    if (n == 0u) return;
    if (wb->sh_selected_idx < 0 || (uint32_t)wb->sh_selected_idx >= n) wb->sh_selected_idx = 0;

    ig_shader_info_t info;
    if (!ig_shader_get_info(wb->ctx, (uint32_t)wb->sh_selected_idx, &info)) return;
    if (!force_reload && wb->sh_param_loaded_id == info.id) return;

    wb->sh_param_loaded_id = info.id;
    wb->sh_peeking_orig    = false;
    wb->sh_syncing_ui      = true;
    for (uint32_t i = 0u; i < 8u; i++) {
        float v = (i < info.param_count) ? info.params[i] : 0.0f;
        wb->sh_param_defaults[i] = v;
        if (!ig_sig_is_null(wb->sh_param_sigs[i])) {
            ig_sig_set_f32(wb->ctx, wb->sh_param_sigs[i], v);
        }
    }
    if (!ig_sig_is_null(wb->sh_drs_en_sig))    ig_sig_set_bool(wb->ctx, wb->sh_drs_en_sig, info.drs_enabled);
    if (!ig_sig_is_null(wb->sh_drs_scale_sig)) {
        float norm_sc = (info.drs_scale - 0.25f) / 0.75f;
        if (norm_sc < 0.0f) norm_sc = 0.0f;
        if (norm_sc > 1.0f) norm_sc = 1.0f;
        ig_sig_set_f32(wb->ctx, wb->sh_drs_scale_sig, norm_sc);
    }
    wb->sh_syncing_ui = false;

    char *disk_src = NULL;
    const char *src = info.glsl450_src;
    wb->sh_editor_src_path[0] = '\0';
    if ((!src || !src[0]) && wb_shader_find_src_path(wb, &info, wb->sh_editor_src_path, sizeof(wb->sh_editor_src_path))) {
        size_t slen = 0u;
        disk_src = wb_read_shader_file(wb->sh_editor_src_path, &slen);
        if (disk_src) {
            src = disk_src;
            ig_shader_set_source_path(wb->ctx, info.handle, wb->sh_editor_src_path);
        }
    }
    if (!src || !src[0]) {
        src = "// Precompiled SPIR-V shader (no .frag source found on disk).\n"
              "// Edit or paste portable GLSL 450 here and click Apply Live.\n";
        wb->sh_orig_glsl[0] = '\0';
    } else {
        snprintf(wb->sh_orig_glsl, sizeof(wb->sh_orig_glsl), "%s", src);
    }
    if (!ig_doc_is_null(wb->sh_editor_doc)) {
        ig_doc_set_text(wb->ctx, wb->sh_editor_doc, src, strlen(src));
    }
    wb_shader_run_check_only(wb, wb->sh_orig_glsl[0] ? wb->sh_orig_glsl : NULL,
                             wb->sh_editor_src_path[0] ? wb->sh_editor_src_path : info.name);
    free(disk_src);
}

static void wb_shader_apply_params_to_nodes(wb_host_t *wb, ig_shader_t sh,
                                            const float *params, uint32_t count) {
    if (!wb || !wb->ctx || ig_shader_is_null(sh)) return;
    /* Update all bound IG_NODE_SHADER nodes in the hosted app (paint-only, 0 layout passes) */
    ig_shader_info_t info;
    for (uint32_t i = 0u; i < ig_shader_count(wb->ctx); i++) {
        if (ig_shader_get_info(wb->ctx, i, &info) && info.handle.raw == sh.raw) {
            if (ig_node_is_alive(wb->ctx, info.primary_node)) {
                ig_shader_canvas_set_params(wb->ctx, info.primary_node, params, count);
            }
            break;
        }
    }
    if (ig_node_is_alive(wb->ctx, wb->sh_iso_canvas)) {
        ig_shader_canvas_set_params(wb->ctx, wb->sh_iso_canvas, params, count);
    }
}

static void wb_on_shader_back_in_context(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb) return;
    wb_shader_set_isolated(wb, -1);
    wb_comments_rebuild_drawer(wb);
}

static void wb_shader_set_isolated(wb_host_t *wb, int32_t idx_or_neg1) {
    if (!wb || !wb->ctx) return;

    if (!ig_scope_is_null(wb->sh_iso_scope)) {
        ig_scope_dispose(wb->ctx, wb->sh_iso_scope);
        wb->sh_iso_scope  = IG_SCOPE_NULL;
        wb->sh_iso_wrap   = IG_NODE_NULL;
        wb->sh_iso_canvas = IG_NODE_NULL;
    } else if (ig_node_is_alive(wb->ctx, wb->sh_iso_wrap)) {
        ig_node_destroy(wb->ctx, wb->sh_iso_wrap);
        wb->sh_iso_wrap   = IG_NODE_NULL;
        wb->sh_iso_canvas = IG_NODE_NULL;
    }

    if (idx_or_neg1 < 0) {
        wb->sh_isolated         = false;
        wb->sh_isolated_name[0] = '\0';
        if (ig_node_is_alive(wb->ctx, wb->stage_content)) {
            ig_node_set_display(wb->ctx, wb->stage_content, IG_DISPLAY_FLEX);
        }
        wb->sh_syncing_ui = true;
        if (!ig_sig_is_null(wb->sh_stage_mode_sig)) ig_sig_set_i32(wb->ctx, wb->sh_stage_mode_sig, 0);
        wb->sh_syncing_ui = false;
        wb_shaders_update_pill(wb);
        return;
    }

    ig_shader_info_t info;
    if (!ig_shader_get_info(wb->ctx, (uint32_t)idx_or_neg1, &info)) return;

    wb->sh_selected_idx = idx_or_neg1;
    wb_shader_load_selected(wb, false);
    wb->sh_isolated = true;
    snprintf(wb->sh_isolated_name, sizeof(wb->sh_isolated_name), "%s", info.name ? info.name : "");
    wb->sh_syncing_ui = true;
    if (!ig_sig_is_null(wb->sh_stage_mode_sig)) ig_sig_set_i32(wb->ctx, wb->sh_stage_mode_sig, 1);
    wb->sh_syncing_ui = false;

    if (ig_node_is_alive(wb->ctx, wb->stage_content)) {
        ig_node_set_display(wb->ctx, wb->stage_content, IG_DISPLAY_NONE);
    }

    if (ig_sig_is_null(wb->shader_animate_sig)) {
        wb->shader_animate_sig = ig_sig_bool(wb->ctx, true);
    }

    wb->sh_iso_scope = ig_scope_create(wb->ctx, ig_scope_current(wb->ctx));
    ig_scope_push(wb->ctx, wb->sh_iso_scope);
    IG_MOUNT(wb->ctx, wb->stage_node) {
        wb->sh_iso_wrap = ig_build_box(wb->ctx, &(ig_box_t){
            .layout = { .fill = true, .dir = IG_DIR_COL, .gap = ig_rem(0.55f),
                        .pad = ig_pad_rem(0.75f), .w = ig_pct(100.0f), .h = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Isolated shader stage",
        });
        IG_INTO(wb->sh_iso_wrap) {
            char hdr[160];
            snprintf(hdr, sizeof(hdr), "Isolated Stage · %.80s (v%u · DRS %.0f%%)",
                     info.name ? info.name : "shader", info.version, (double)(info.drs_scale * 100.0f));
            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.5f), .w = ig_pct(100.0f), .wrap = true }) {
                IG_ROW(&(ig_row_t){ .align_y = IG_CENTER, .gap = ig_rem(0.45f), .wrap = true }) {
                    IG_BADGE(&(ig_badge_t){ .text = "ISOLATED", .tone = IG_TONE_ACCENT });
                    IG_TEXT(hdr, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true });
                }
                IG_BUTTON(&(ig_btn_t){
                    .label = "Back to In-Context", .a11y_label = "Return to In-Context application stage",
                    .variant = IG_BTN_SURFACE, .on_click = wb_on_shader_back_in_context, .ud = wb,
                });
            }
            wb->sh_iso_canvas = ig_build_shader_canvas(wb->ctx, wb->sh_iso_wrap, &(ig_shader_canvas_spec_t){
                .shader              = info.handle,
                .initial_params      = info.param_count > 0u ? info.params : NULL,
                .initial_param_count = info.param_count,
                .animate_sig         = wb->shader_animate_sig,
                .w                   = ig_pct(100.0f),
                .h                   = ig_grow(1.0f),
                .radius_rem          = 0.55f,
                .a11y_label          = "Isolated custom shader preview",
            });
        }
    }
    ig_scope_pop(wb->ctx);
    wb_shaders_update_pill(wb);
}

static bool wb_shader_lint_and_apply(wb_host_t *wb, bool apply_live) {
    if (!wb || !wb->ctx || ig_doc_is_null(wb->sh_editor_doc)) return false;
    ig_shader_info_t info;
    if (wb->sh_selected_idx < 0 || !ig_shader_get_info(wb->ctx, (uint32_t)wb->sh_selected_idx, &info)) {
        return false;
    }

    ig_str_buf_t sbuf;
    ig_str_buf_init(&sbuf, ig_alloc_default());
    ig_doc_get_text(wb->ctx, wb->sh_editor_doc, &sbuf);
    const char *src = sbuf.data ? sbuf.data : "";
    size_t slen = sbuf.len;

    ig_shader_transpile_result_t tres;
    bool tok = ig_shader_transpile_glsl(src, slen,
                                        wb->sh_editor_src_path[0] ? wb->sh_editor_src_path : info.name,
                                        apply_live, &tres);
    wb->sh_diag_count = 0u;
    wb->sh_diag_ok    = tok && tres.error_count == 0u;
    if (wb->sh_diag_ok) {
        snprintf(wb->sh_diag_summary, sizeof(wb->sh_diag_summary),
                 apply_live ? "Compiled & applied live (0 errors)" : "igni shader check: 0 errors, %u warnings",
                 tres.warning_count);
    } else {
        snprintf(wb->sh_diag_summary, sizeof(wb->sh_diag_summary),
                 "igni shader check: %u error%s, %u warning%s",
                 tres.error_count, tres.error_count == 1u ? "" : "s",
                 tres.warning_count, tres.warning_count == 1u ? "" : "s");
    }
    for (uint32_t i = 0u; i < tres.diag_count && wb->sh_diag_count < 4u; i++) {
        const ig_shader_diag_t *d = &tres.diags[i];
        snprintf(wb->sh_diag_lines[wb->sh_diag_count], sizeof(wb->sh_diag_lines[0]),
                 "L%u:%u [%s] %.140s",
                 (unsigned)d->line, (unsigned)d->col, d->code, d->message);
        wb->sh_diag_count++;
    }

    if (!wb->sh_diag_ok) {
        ig_shader_set_status(wb->ctx, info.handle, false,
                             wb->sh_diag_count > 0u ? wb->sh_diag_lines[0] : "Shader check failed");
        ig_shader_transpile_result_free(&tres);
        ig_str_buf_free(&sbuf);
        return false;
    }

    bool ok = true;
    if (apply_live) {
        uint32_t *spv_words = NULL;
        uint32_t  spv_count = 0u;
        char err_buf[256] = "";
        const ig_backend_vtable_t *be = ig_ctx_backend(wb->ctx);
        if (be && be->compile_glsl_spv) {
            if (!be->compile_glsl_spv(be->ud, src, slen, &spv_words, &spv_count, err_buf, sizeof(err_buf))) {
                ok = false;
                wb->sh_diag_ok = false;
                snprintf(wb->sh_diag_summary, sizeof(wb->sh_diag_summary), "SPIR-V compile failed");
                snprintf(wb->sh_diag_lines[0], sizeof(wb->sh_diag_lines[0]), "%.180s",
                         err_buf[0] ? err_buf : "glslc failed");
                wb->sh_diag_count = 1u;
                ig_shader_set_status(wb->ctx, info.handle, false, wb->sh_diag_lines[0]);
            }
        }
        if (ok) {
            ig_shader_desc_t desc = {
                .name             = info.name,
                .spirv_words      = spv_words,
                .spirv_word_count = spv_count,
                .wgsl_src         = tres.wgsl,
                .glsl_es300_src   = tres.webgl2,
                .glsl450_src      = src,
            };
            ig_shader_t updated = ig_shader_register(wb->ctx, &desc);
            if (!ig_shader_is_null(updated)) {
                ig_shader_set_status(wb->ctx, updated, true, "");
                ig_node_mark_dirty(wb->ctx, wb->stage_node, IG_DIRTY_PAINT);
            }
        }
        free(spv_words);
    }

    ig_shader_transpile_result_free(&tres);
    ig_str_buf_free(&sbuf);
    return ok;
}

static void wb_on_shaders_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !wb->ctx || ig_shader_count(wb->ctx) == 0u) return;
    if (wb->drawer_open && wb->drawer_tab == 2) {
        wb_comments_set_drawer_open(wb, false);
    } else {
        wb->drawer_tab = 2;
        wb_comments_set_drawer_open(wb, true);
    }
}

static void wb_on_shader_select_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_sh_sel_ud_t *su = (wb_sh_sel_ud_t *)ud;
    if (!su || !su->wb) return;
    wb_host_t *wb = su->wb;
    wb->sh_selected_idx = su->shader_idx;
    wb_shader_load_selected(wb, true);
    if (wb->sh_isolated) wb_shader_set_isolated(wb, wb->sh_selected_idx);
    wb_comments_rebuild_drawer(wb);
}

static void wb_on_shader_stage_mode_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    (void)ctx;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || wb->sh_syncing_ui) return;
    if (idx == 1) {
        wb_shader_set_isolated(wb, wb->sh_selected_idx >= 0 ? wb->sh_selected_idx : 0);
    } else {
        wb_shader_set_isolated(wb, -1);
    }
    wb_comments_rebuild_drawer(wb);
}

static void wb_shader_params_effect(ig_ctx_t *ctx, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !ctx) return;
    float vals[8];
    for (uint32_t i = 0u; i < 8u; i++) {
        vals[i] = !ig_sig_is_null(wb->sh_param_sigs[i]) ? ig_sig_get_f32(ctx, wb->sh_param_sigs[i]) : 0.0f;
    }
    if (wb->sh_syncing_ui) return;
    ig_shader_info_t info;
    if (wb->sh_selected_idx < 0 || !ig_shader_get_info(ctx, (uint32_t)wb->sh_selected_idx, &info)) return;
    float params[IG_SHADER_MAX_PARAMS];
    memset(params, 0, sizeof(params));
    uint32_t cnt = info.param_count > 8u ? info.param_count : 8u;
    if (info.param_count > 0u) memcpy(params, info.params, (size_t)info.param_count * sizeof(float));
    memcpy(params, vals, sizeof(vals));
    wb_shader_apply_params_to_nodes(wb, info.handle, params, cnt);
}

static void wb_shader_drs_scale_effect(ig_ctx_t *ctx, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !ctx || ig_sig_is_null(wb->sh_drs_scale_sig)) return;
    float val = ig_sig_get_f32(ctx, wb->sh_drs_scale_sig);
    if (wb->sh_syncing_ui) return;
    float sc = 0.25f + val * 0.75f;
    ig_shader_set_render_scale(ctx, sc);
}

static void wb_on_shader_reset_params(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !wb->ctx) return;
    ig_shader_info_t info;
    if (wb->sh_selected_idx < 0 || !ig_shader_get_info(wb->ctx, (uint32_t)wb->sh_selected_idx, &info)) return;
    wb->sh_syncing_ui = true;
    for (uint32_t i = 0u; i < 8u; i++) {
        if (!ig_sig_is_null(wb->sh_param_sigs[i])) {
            ig_sig_set_f32(wb->ctx, wb->sh_param_sigs[i], wb->sh_param_defaults[i]);
        }
    }
    wb->sh_syncing_ui = false;
    uint32_t cnt = info.param_count > 8u ? info.param_count : 8u;
    float params[IG_SHADER_MAX_PARAMS];
    memset(params, 0, sizeof(params));
    if (info.param_count > 0u) memcpy(params, info.params, (size_t)info.param_count * sizeof(float));
    memcpy(params, wb->sh_param_defaults, sizeof(wb->sh_param_defaults));
    wb_shader_apply_params_to_nodes(wb, info.handle, params, cnt);
}

static void wb_on_shader_drs_toggle(ig_ctx_t *ctx, bool en, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || wb->sh_syncing_ui) return;
    ig_shader_set_dynamic_scale(ctx, en, 60.0f, 0.50f);
    wb->sh_syncing_ui = true;
    float norm_sc = (ig_shader_render_scale(ctx) - 0.25f) / 0.75f;
    if (norm_sc < 0.0f) norm_sc = 0.0f;
    if (norm_sc > 1.0f) norm_sc = 1.0f;
    if (!ig_sig_is_null(wb->sh_drs_scale_sig)) ig_sig_set_f32(ctx, wb->sh_drs_scale_sig, norm_sc);
    wb->sh_syncing_ui = false;
}

static void wb_on_shader_check_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb) return;
    (void)wb_shader_lint_and_apply(wb, false);
    wb_comments_rebuild_drawer(wb);
}

static void wb_on_shader_apply_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb) return;
    wb->sh_peeking_orig = false;
    (void)wb_shader_lint_and_apply(wb, true);
    wb_comments_rebuild_drawer(wb);
}

static void wb_on_shader_peek_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !wb->ctx || !wb->sh_orig_glsl[0]) return;
    wb->sh_peeking_orig = !wb->sh_peeking_orig;
    if (wb->sh_peeking_orig) {
        ig_shader_info_t info;
        if (wb->sh_selected_idx >= 0 && ig_shader_get_info(wb->ctx, (uint32_t)wb->sh_selected_idx, &info)) {
            ig_shader_transpile_result_t tres;
            if (ig_shader_transpile_glsl(wb->sh_orig_glsl, strlen(wb->sh_orig_glsl), info.name, true, &tres) &&
                tres.error_count == 0u) {
                uint32_t *spv_w = NULL;
                uint32_t  spv_n = 0u;
                char eb[128] = "";
                const ig_backend_vtable_t *be = ig_ctx_backend(wb->ctx);
                if (!be || !be->compile_glsl_spv ||
                    be->compile_glsl_spv(be->ud, wb->sh_orig_glsl, strlen(wb->sh_orig_glsl),
                                         &spv_w, &spv_n, eb, sizeof(eb))) {
                    ig_shader_desc_t d = {
                        .name = info.name, .spirv_words = spv_w, .spirv_word_count = spv_n,
                        .wgsl_src = tres.wgsl, .glsl_es300_src = tres.webgl2, .glsl450_src = wb->sh_orig_glsl,
                    };
                    (void)ig_shader_register(wb->ctx, &d);
                    ig_node_mark_dirty(wb->ctx, wb->stage_node, IG_DIRTY_PAINT);
                }
                free(spv_w);
            }
            ig_shader_transpile_result_free(&tres);
        }
    } else {
        (void)wb_shader_lint_and_apply(wb, true);
    }
    wb_comments_rebuild_drawer(wb);
}

static void wb_on_shader_pin_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb) return;
    wb_set_comment_mode(wb, true);
}

static void wb_render_shaders_tab(wb_host_t *wb, float list_max_h) {
    ig_ctx_t *_ig_ctx = wb->ctx;
    uint32_t sh_n = ig_shader_count(wb->ctx);
    if (sh_n == 0u) {
        IG_TEXT("No custom shaders registered in the running app yet.",
                &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
        return;
    }

    wb_shader_load_selected(wb, false);
    ig_shader_info_t sel;
    if (!ig_shader_get_info(wb->ctx, (uint32_t)wb->sh_selected_idx, &sel)) {
        wb->sh_selected_idx = 0;
        if (!ig_shader_get_info(wb->ctx, 0u, &sel)) return;
    }

    ig_node_t sc = ig_build_scroll(wb->ctx, &(ig_scroll_t){
        .scroll_y = true, .w = ig_pct(100.0f),
    });
    {
        ig_layout_in_t sli = *ig_node_get_layout(wb->ctx, sc);
        sli.max_h = ig_px(list_max_h);
        ig_node_set_layout(wb->ctx, sc, &sli);
    }

    static const char *const k_stage_modes[2] = { "In-Context", "Isolated Stage" };

    IG_INTO(sc) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.55f), .w = ig_pct(100.0f) }) {
            /* 1. Registered Shaders List */
            char sh_hdr[64];
            snprintf(sh_hdr, sizeof(sh_hdr), "Custom Shaders (%u)", sh_n);
            IG_TEXT(sh_hdr, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .non_selectable = true });

            for (uint32_t i = 0u; i < sh_n; i++) {
                ig_shader_info_t info;
                if (!ig_shader_get_info(wb->ctx, i, &info)) continue;
                bool active = ((int32_t)i == wb->sh_selected_idx);

                wb_sh_sel_ud_t *su = (wb_sh_sel_ud_t *)ig_scope_alloc(wb->ctx, sizeof(wb_sh_sel_ud_t));
                if (su) { su->wb = wb; su->shader_idx = (int32_t)i; }

                char meta[96], a11y[128];
                if (info.frame_time_us >= 1000u) {
                    snprintf(meta, sizeof(meta), "%.1f ms · %u node%s",
                             (double)info.frame_time_us / 1000.0, info.node_count,
                             info.node_count == 1u ? "" : "s");
                } else {
                    snprintf(meta, sizeof(meta), "%u us · %u node%s",
                             info.frame_time_us, info.node_count,
                             info.node_count == 1u ? "" : "s");
                }
                snprintf(a11y, sizeof(a11y), "Select shader %.80s", info.name ? info.name : "shader");

                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                .gap = ig_rem(0.35f), .pad = ig_pad_xy_rem(0.55f, 0.38f), .w = ig_pct(100.0f) },
                    .style  = {
                        .bg_tok     = active ? IG_TOK_SURFACE_ELEVATED : IG_TOK_SURFACE_CARD,
                        .border_tok = active ? IG_TOK_ACCENT : IG_TOK_NONE,
                        .border_w   = active ? 1.5f : 0.0f,
                        .radius_rem = 0.40f,
                        .elev       = IG_ELEV_1,
                        .inner_rim  = 0.145f,
                    },
                }) {
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.10f), .w = ig_grow(1.0f) }) {
                        IG_TEXT(info.name && info.name[0] ? info.name : "(unnamed)", &(ig_text_t){
                            .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true,
                        });
                        IG_TEXT(meta, &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .non_selectable = true,
                        });
                    }
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.28f), .align_y = IG_CENTER }) {
                        IG_BADGE(&(ig_badge_t){
                            .text = info.compile_ok ? "OK" : "ERR",
                            .tone = info.compile_ok ? IG_TONE_SUCCESS : IG_TONE_DANGER,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = active ? "Active" : "Inspect", .a11y_label = a11y,
                            .variant = active ? IG_BTN_TINTED : IG_BTN_GHOST,
                            .on_click = wb_on_shader_select_btn, .ud = su,
                        });
                    }
                }
            }

            /* 2. Stage Mode (In-Context vs Isolated) + Pin & A/B Compare */
            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.35f), .w = ig_pct(100.0f), .wrap = true }) {
                IG_SEGMENTED(&(ig_segmented_t){
                    .labels = k_stage_modes, .count = 2u,
                    .active = wb->sh_stage_mode_sig,
                    .a11y_label = "Shader stage view mode",
                    .on_change = wb_on_shader_stage_mode_change, .ud = wb,
                });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.25f), .align_y = IG_CENTER }) {
                    if (wb->sh_orig_glsl[0]) {
                        IG_BUTTON(&(ig_btn_t){
                            .label = wb->sh_peeking_orig ? "Viewing Orig" : "A/B Orig",
                            .a11y_label = "Toggle between baseline and edited shader",
                            .variant = wb->sh_peeking_orig ? IG_BTN_SOLID : IG_BTN_SURFACE,
                            .on_click = wb_on_shader_peek_btn, .ud = wb,
                        });
                    }
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Pin", .a11y_label = "Drop shader-scoped review pin",
                        .icon = IG_ICON_MESSAGE, .variant = IG_BTN_SURFACE,
                        .on_click = wb_on_shader_pin_btn, .ud = wb,
                    });
                }
            }

            /* 3. DRS Scale Toggle & Readout */
            {
                char drs_lbl[64];
                snprintf(drs_lbl, sizeof(drs_lbl), "DRS Scale (%.0f%% · %u us)",
                         (double)(sel.drs_scale * 100.0f), sel.frame_time_us);
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.35f),
                                .pad = ig_pad_xy_rem(0.55f, 0.45f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.40f, .inner_rim = 0.145f },
                }) {
                    IG_TOGGLE_SWITCH(&(ig_switch_t){
                        .label = "Dynamic Resolution Scaling",
                        .checked = wb->sh_drs_en_sig,
                        .on_change = wb_on_shader_drs_toggle, .ud = wb,
                    });
                    wb->sh_syncing_ui = true;
                    float norm_sc = (sel.drs_scale - 0.25f) / 0.75f;
                    if (norm_sc < 0.0f) norm_sc = 0.0f;
                    if (norm_sc > 1.0f) norm_sc = 1.0f;
                    ig_sig_set_f32(wb->ctx, wb->sh_drs_scale_sig, norm_sc);
                    wb->sh_syncing_ui = false;
                    IG_SLIDER(&(ig_slider_t){
                        .label = drs_lbl, .value = wb->sh_drs_scale_sig,
                    });
                }
            }

            /* 4. Live Interactive Uniform Parameter Sliders */
            {
                uint32_t show_p = sel.param_count > 4u ? sel.param_count : 4u;
                if (show_p > 8u) show_p = 8u;
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.35f),
                                .pad = ig_pad_xy_rem(0.55f, 0.45f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.40f, .inner_rim = 0.145f },
                }) {
                    IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                        IG_TEXT("Uniform Parameters (u_params)", &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Reset", .a11y_label = "Reset uniform parameters to initial values",
                            .variant = IG_BTN_GHOST, .on_click = wb_on_shader_reset_params, .ud = wb,
                        });
                    }
                    static const char *const k_p_names[8] = {
                        "u_params[0].x", "u_params[0].y", "u_params[0].z", "u_params[0].w",
                        "u_params[1].x", "u_params[1].y", "u_params[1].z", "u_params[1].w"
                    };
                    for (uint32_t pi = 0u; pi < show_p; pi++) {
                        IG_SLIDER(&(ig_slider_t){
                            .label = k_p_names[pi], .value = wb->sh_param_sigs[pi],
                        });
                    }
                    ig_effect_create(wb->ctx, wb_shader_params_effect, wb);
                    ig_effect_create(wb->ctx, wb_shader_drs_scale_effect, wb);
                }
            }

            /* 5. Live GLSL 450 Source Viewer/Editor + Built-In `igni shader check` Diagnostics */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.40f),
                            .pad = ig_pad_xy_rem(0.55f, 0.45f), .w = ig_pct(100.0f) },
                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.40f, .inner_rim = 0.145f },
            }) {
                IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.3f), .w = ig_pct(100.0f), .wrap = true }) {
                    IG_TEXT("GLSL 450 Source", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true,
                    });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.25f), .align_y = IG_CENTER }) {
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Check", .a11y_label = "Run igni shader check diagnostics",
                            .variant = IG_BTN_SURFACE, .on_click = wb_on_shader_check_btn, .ud = wb,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Apply Live", .a11y_label = "Compile and hot-apply edited GLSL shader",
                            .variant = IG_BTN_SOLID, .on_click = wb_on_shader_apply_btn, .ud = wb,
                        });
                    }
                }
                IG_BADGE(&(ig_badge_t){
                    .text = wb->sh_diag_summary[0] ? wb->sh_diag_summary : "Ready",
                    .tone = wb->sh_diag_ok ? IG_TONE_SUCCESS : IG_TONE_DANGER,
                });
                for (uint32_t di = 0u; di < wb->sh_diag_count; di++) {
                    IG_TEXT(wb->sh_diag_lines[di], &(ig_text_t){
                        .role = IG_TYPE_CODE_SM,
                        .fg_tok = wb->sh_diag_ok ? IG_TOK_WARNING_FG : IG_TOK_DANGER_FG,
                        .monospace = true, .wrap = true,
                    });
                }
                if (!ig_doc_is_null(wb->sh_editor_doc)) {
                    IG_CODE_EDITOR(&(ig_editor_t){
                        .doc          = wb->sh_editor_doc,
                        .lang         = IG_LANG_C11,
                        .line_numbers = true,
                        .w            = ig_pct(100.0f),
                        .h            = ig_rem(14.0f),
                        .wrap         = true,
                        .compact      = true,
                        .flush        = true,
                        .a11y_label   = "Live GLSL 450 shader source editor",
                    });
                }
            }
        }
    }
}

static void wb_comments_rebuild_drawer(wb_host_t *wb) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->drawer_body)) return;
    if (!ig_scope_is_null(wb->drawer_scope)) {
        ig_scope_dispose(wb->ctx, wb->drawer_scope);
        wb->drawer_scope = IG_SCOPE_NULL;
    }
    ig_node_clear_children(wb->ctx, wb->drawer_body);
    if (!wb->drawer_open) return;

    const ig_tokens_t *tok = ig_ctx_tokens(wb->ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float ww = 960.0f, wh = 680.0f;
    ig_win_size(wb->ctx, wb->win, &ww, &wh);
    float min_y = wb_toolbar_bottom_y(wb);
    float list_max_h = fmaxf(rem * 8.0f, wh - min_y - rem * 6.5f);

    uint32_t ab_n = ig_ab_count(wb->ctx);
    uint32_t sh_n = (!wb->shader_path[0]) ? ig_shader_count(wb->ctx) : 0u;

    const char *tab_labels[3];
    wb->drawer_tab_count = 0u;
    if (ab_n > 0u) {
        tab_labels[wb->drawer_tab_count]         = "Review";
        wb->drawer_tab_map[wb->drawer_tab_count] = 0;
        wb->drawer_tab_count++;
    }
    if (sh_n > 0u) {
        tab_labels[wb->drawer_tab_count]         = "Shaders";
        wb->drawer_tab_map[wb->drawer_tab_count] = 2;
        wb->drawer_tab_count++;
    }
    tab_labels[wb->drawer_tab_count]         = "Pins";
    wb->drawer_tab_map[wb->drawer_tab_count] = 1;
    wb->drawer_tab_count++;

    if (wb->drawer_tab == 0 && ab_n == 0u) wb->drawer_tab = (sh_n > 0u) ? 2 : 1;
    if (wb->drawer_tab == 2 && sh_n == 0u) wb->drawer_tab = (ab_n > 0u) ? 0 : 1;

    int32_t seg_idx = 0;
    for (uint32_t ti = 0u; ti < wb->drawer_tab_count; ti++) {
        if (wb->drawer_tab_map[ti] == wb->drawer_tab) { seg_idx = (int32_t)ti; break; }
    }
    if (!ig_sig_is_null(wb->drawer_tab_sig)) {
        ig_sig_set_i32(wb->ctx, wb->drawer_tab_sig, seg_idx);
    }

    wb->drawer_scope = ig_scope_create(wb->ctx, ig_scope_current(wb->ctx));
    ig_scope_push(wb->ctx, wb->drawer_scope);

    uint32_t open_n = wb_count_open_comments(wb);
    char summary[64];
    snprintf(summary, sizeof(summary), "Comments (%u open)", open_n);

    IG_MOUNT(wb->ctx, wb->drawer_body) {
        if (wb->drawer_tab_count > 1u) {
            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.4f), .w = ig_pct(100.0f), .wrap = true }) {
                IG_SEGMENTED(&(ig_segmented_t){
                    .labels = tab_labels, .count = wb->drawer_tab_count,
                    .active = wb->drawer_tab_sig,
                    .a11y_label = "Studio sidebar tab",
                    .on_change = wb_on_drawer_tab_change, .ud = wb,
                });
                IG_ICON_BUTTON(&(ig_icon_btn_t){
                    .icon = IG_ICON_CLOSE, .a11y_label = "Close studio sidebar",
                    .variant = IG_BTN_GHOST, .on_click = wb_on_drawer_close_btn, .ud = wb,
                });
            }
        }

        if (ab_n > 0u && wb->drawer_tab == 0) {
            wb_render_review_tab(wb, list_max_h);
        } else if (sh_n > 0u && wb->drawer_tab == 2) {
            wb_render_shaders_tab(wb, list_max_h);
        } else {
            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.4f), .w = ig_pct(100.0f), .wrap = true }) {
                IG_TEXT(summary, &(ig_text_t){
                    .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true,
                });
                IG_ROW(&(ig_row_t){ .align_y = IG_CENTER, .gap = ig_rem(0.25f) }) {
                    IG_BUTTON(&(ig_btn_t){
                        .label = wb->show_resolved ? "Hide Done" : "Show Done",
                        .a11y_label = wb->show_resolved ? "Hide resolved pins on canvas" : "Show resolved pins on canvas",
                        .variant = IG_BTN_GHOST,
                        .on_click = wb_on_drawer_toggle_resolved, .ud = wb,
                    });
                    if (wb->drawer_tab_count <= 1u) {
                        IG_ICON_BUTTON(&(ig_icon_btn_t){
                            .icon = IG_ICON_CLOSE, .a11y_label = "Close comments drawer",
                            .variant = IG_BTN_GHOST, .on_click = wb_on_drawer_close_btn, .ud = wb,
                        });
                    }
                }
            }

            ig_node_t sc = ig_build_scroll(wb->ctx, &(ig_scroll_t){
                .scroll_y = true, .w = ig_pct(100.0f),
            });
            {
                ig_layout_in_t sli = *ig_node_get_layout(wb->ctx, sc);
                sli.max_h = ig_px(list_max_h);
                ig_node_set_layout(wb->ctx, sc, &sli);
            }

            IG_INTO(sc) {
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.50f), .w = ig_pct(100.0f) }) {
                    if (wb->comment_count == 0u) {
                        IG_TEXT("No review comments yet. Click Comment (Ctrl+Shift+C) and click any element to drop a pin.",
                                 &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                    } else {
                        /* Render open comments first, then resolved comments */
                        for (int pass = 0; pass < 2; pass++) {
                            bool want_res = (pass == 1);
                            for (uint32_t i = 0u; i < wb->comment_count; i++) {
                                const wb_comment_t *c = &wb->comments[i];
                                if (c->resolved != want_res) continue;

                                wb_comment_cb_ud_t *cu = (wb_comment_cb_ud_t *)ig_scope_alloc(
                                    wb->ctx, sizeof(wb_comment_cb_ud_t));
                                if (cu) { cu->wb = wb; cu->comment_id = c->id; }

                                char pid[24], meta[160], j_a11y[176], r_a11y[64], d_a11y[64];
                                snprintf(pid, sizeof(pid), c->resolved ? "#%u Done" : "#%u", c->id);
                                wb_format_target_header(c->target_kind, c->target_role, c->target_label,
                                                        c->target_rect[2], c->target_rect[3], meta, sizeof(meta));
                                snprintf(j_a11y, sizeof(j_a11y), "Jump to comment #%u on %s", c->id, c->route);
                                snprintf(r_a11y, sizeof(r_a11y), "%s comment #%u", c->resolved ? "Reopen" : "Resolve", c->id);
                                snprintf(d_a11y, sizeof(d_a11y), "Delete comment #%u", c->id);

                                IG_BOX(&(ig_box_t){
                                    .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                                                .pad = ig_pad_xy_rem(0.70f, 0.58f), .gap = ig_rem(0.32f) },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE,
                                                .border_tok = IG_TOK_NONE, .border_w = 0.0f,
                                                .radius_rem = 0.55f },
                                }) {
                                    IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.35f), .w = ig_pct(100.0f), .wrap = true }) {
                                        IG_BADGE(&(ig_badge_t){
                                            .text = pid,
                                            .tone = c->resolved ? IG_TONE_SUCCESS : IG_TONE_WARNING,
                                        });
                                        IG_TEXT(c->route, &(ig_text_t){
                                            .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true,
                                        });
                                    }
                                    if (c->ab_id[0]) {
                                        char ab_tag[160];
                                        snprintf(ab_tag, sizeof(ab_tag), "A/B: %.64s \xC2\xB7 %.56s",
                                                 c->ab_id, c->ab_option_label[0] ? c->ab_option_label : "Option");
                                        IG_BADGE(&(ig_badge_t){ .text = ab_tag, .tone = IG_TONE_ACCENT });
                                    }
                                    IG_TEXT(meta, &(ig_text_t){
                                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true,
                                        .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                                    });
                                    IG_TEXT(c->text, &(ig_text_t){
                                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                                    });
                                    if (c->reply[0]) {
                                        char rep_line[540];
                                        snprintf(rep_line, sizeof(rep_line), "Reply: %.500s", c->reply);
                                        IG_TEXT(rep_line, &(ig_text_t){
                                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
                                        });
                                    }
                                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.30f), .wrap = true, .align_y = IG_CENTER }) {
                                        IG_BUTTON(&(ig_btn_t){
                                            .label = "Jump", .a11y_label = j_a11y,
                                            .variant = IG_BTN_TINTED,
                                            .on_click = wb_on_drawer_jump_btn, .ud = cu,
                                        });
                                        IG_BUTTON(&(ig_btn_t){
                                            .label = c->resolved ? "Reopen" : "Resolve", .a11y_label = r_a11y,
                                            .variant = IG_BTN_SURFACE,
                                            .on_click = wb_on_thread_resolve_btn, .ud = cu,
                                        });
                                        IG_BUTTON(&(ig_btn_t){
                                            .label = "Delete", .a11y_label = d_a11y,
                                            .variant = IG_BTN_GHOST, .tone = IG_TONE_DANGER,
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
    }
    ig_scope_pop(wb->ctx);
    wb_comments_position_drawer(wb);
}

static void wb_comments_set_drawer_open(wb_host_t *wb, bool open) {
    if (!wb || !wb->ctx) return;
    wb->drawer_open = open;
    if (open) {
        wb_comments_close_composer(wb);
        wb_comments_close_thread(wb);
        wb_comments_rebuild_drawer(wb);
        ig_node_t cur_f = ig_focus_get(wb->ctx);
        if (!ig_node_is_null(cur_f) && !wb_node_is_descendant(wb->ctx, cur_f, wb->drawer_box)) {
            ig_focus_clear(wb->ctx);
        }
    } else {
        if (!ig_scope_is_null(wb->drawer_scope)) {
            ig_scope_dispose(wb->ctx, wb->drawer_scope);
            wb->drawer_scope = IG_SCOPE_NULL;
        }
        if (ig_node_is_alive(wb->ctx, wb->drawer_body)) {
            ig_node_clear_children(wb->ctx, wb->drawer_body);
        }
        if (ig_node_is_alive(wb->ctx, wb->drawer_box)) {
            ig_node_set_display(wb->ctx, wb->drawer_box, IG_DISPLAY_NONE);
        }
        wb->drawer_last_open = false;
    }
    wb_comments_update_pins_badge(wb);
    wb_ab_update_review_pill(wb);
    wb_ab_set_diff_visible(wb, ig_ab_count(wb->ctx) > 0u && !wb->ab_peeking && wb->drawer_tab == 0);
}

static void wb_comments_position_pins(wb_host_t *wb) {
    if (!wb || !wb->ctx) return;
    for (uint32_t i = 0u; i < wb->pin_view_count; i++) {
        wb_pin_view_t *pv = &wb->pin_views[i];
        if (!ig_node_is_alive(wb->ctx, pv->node)) continue;
        const wb_comment_t *c = wb_find_comment(wb, pv->comment_id);
        float px = 0.0f, py = 0.0f;
        bool vis = (c != NULL) && wb_compute_pin_screen_pos(wb, c,
                                                            &pv->anchor_node,
                                                            &pv->anchor_resolved,
                                                            &pv->resolve_gen,
                                                            &px, &py);
        if (!ig_node_is_null(pv->anchor_node)) {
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
            ig_layout_in_t li = *ig_node_get_layout(wb->ctx, pv->node);
            li.display = vis ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE;
            li.pos     = IG_POS_ABSOLUTE;
            if (vis) {
                li.inset_x = ig_px(px);
                li.inset_y = ig_px(py);
            }
            ig_node_set_layout(wb->ctx, pv->node, &li);
            pv->last_vis = vis;
            pv->last_x   = px;
            pv->last_y   = py;
        }
    }
    if (wb->drawer_open) wb_comments_position_drawer(wb);
}

static void wb_comments_rebuild_pins(wb_host_t *wb) {
    if (!wb || !wb->ctx || !ig_node_is_alive(wb->ctx, wb->pins_layer)) return;
    if (!ig_scope_is_null(wb->pins_scope)) {
        ig_scope_dispose(wb->ctx, wb->pins_scope);
        wb->pins_scope = IG_SCOPE_NULL;
    }
    ig_node_clear_children(wb->ctx, wb->pins_layer);
    wb->pin_view_count     = 0u;
    wb->scroll_watch_count = 0u;
    wb->tree_change_gen++;

    char cur_route[128];
    wb_current_route(wb, cur_route, sizeof(cur_route));
    snprintf(wb->last_route, sizeof(wb->last_route), "%s", cur_route);

    wb->pins_scope = ig_scope_create(wb->ctx, ig_scope_current(wb->ctx));
    ig_scope_push(wb->ctx, wb->pins_scope);

    IG_MOUNT(wb->ctx, wb->pins_layer) {
        for (uint32_t i = 0u; i < wb->comment_count; i++) {
            const wb_comment_t *c = &wb->comments[i];
            if (!wb_routes_equal(c->route, cur_route)) continue;
            if (c->resolved && !wb->show_resolved) continue;
            if (c->ab_id[0]) {
                uint32_t ab_n = ig_ab_count(wb->ctx);
                int32_t  ab_i = ig_ab_active_idx(wb->ctx);
                ig_ab_item_info_t cur_ab;
                if (ab_n == 0u || ab_i < 0 || (uint32_t)ab_i >= ab_n ||
                    !ig_ab_item_info(wb->ctx, (uint32_t)ab_i, &cur_ab)) {
                    continue;
                }
                int32_t vis_opt = wb->ab_peeking ? 0 : cur_ab.selected_idx;
                if (strcmp(c->ab_id, cur_ab.id) != 0 || c->ab_option_idx != vis_opt) {
                    continue;
                }
            }

            wb_comment_cb_ud_t *cu = (wb_comment_cb_ud_t *)ig_scope_alloc(
                wb->ctx, sizeof(wb_comment_cb_ud_t));
            if (cu) { cu->wb = wb; cu->comment_id = c->id; }

            char num_lbl[24], preview[64], albl[128];
            snprintf(num_lbl, sizeof(num_lbl), c->resolved ? "\xE2\x9C\x93%u" : "#%u", c->id);
            wb_sanitize_short(c->text, preview, sizeof(preview), 40u);
            snprintf(albl, sizeof(albl), "Comment #%u: %s", c->id, preview[0] ? preview : "Review pin");

            ig_node_t pin = ig_build_box(wb->ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                            .min_w = ig_rem(2.05f), .min_h = ig_rem(1.85f),
                            .pad = ig_pad_xy_rem(0.38f, 0.15f) },
                .style  = { .bg_tok = c->resolved ? IG_TOK_SURFACE_POPOVER : IG_TOK_WARNING_BG,
                            .border_tok = c->resolved ? IG_TOK_SUCCESS_FG : IG_TOK_SURFACE_BASE,
                            .border_w = 1.5f,
                            .radius_rem = 999.0f,
                            .elev = IG_ELEV_2 },
                .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = albl,
            });
            {
                ig_style_t pst = *ig_node_get_style(wb->ctx, pin);
                pst.cursor = IG_CURSOR_POINTER;
                ig_node_set_style(wb->ctx, pin, &pst);
            }
            ig_node_set_pointer_events(wb->ctx, pin, IG_PE_AUTO);
            ig_a11y_set_states(wb->ctx, pin, IG_A11Y_STATE_FOCUSABLE, true);
            ig_node_on(wb->ctx, pin, IG_EV_CLICK, false, wb_on_pin_click, cu);
            {
                ig_layout_in_t pli = *ig_node_get_layout(wb->ctx, pin);
                pli.display = IG_DISPLAY_NONE;
                pli.pos     = IG_POS_ABSOLUTE;
                ig_node_set_layout(wb->ctx, pin, &pli);
            }
            IG_INTO(pin) {
                ig_node_t ptxt = ig_build_text(wb->ctx, num_lbl, &(ig_text_t){
                    .role = IG_TYPE_SMALL,
                    .fg_tok = c->resolved ? IG_TOK_SUCCESS_FG : IG_TOK_WARNING_ON,
                    .non_selectable = true,
                });
                ig_node_set_pointer_events(wb->ctx, ptxt, IG_PE_NONE);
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
                pv->anchor_node     = IG_NODE_NULL;
                pv->anchor_resolved = false;
                pv->resolve_gen     = 0u;
                pv->last_x          = -9999.0f;
                pv->last_y          = -9999.0f;
                pv->last_vis        = false;
            }
        }
    }
    ig_scope_pop(wb->ctx);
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

static void wb_on_async_pin_sync(ig_ctx_t *ctx, void *payload, void *ud) {
    (void)payload;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !ctx || ig_win_is_null(wb->win)) return;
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
        ig_frame_begin(ctx);
        ig_layout_solve(ctx, wb->win);
        ig_frame_end(ctx);
    }
    wb_comments_sync_route(wb, force_rebuild || route_changed);

    if (jump_cid != 0u) {
        for (uint32_t i = 0u; i < wb->pin_view_count; i++) {
            if (wb->pin_views[i].comment_id == jump_cid &&
                !ig_node_is_null(wb->pin_views[i].anchor_node) &&
                ig_node_is_alive(ctx, wb->pin_views[i].anchor_node)) {
                (void)ig_node_scroll_into_view(ctx, wb->pin_views[i].anchor_node, NULL);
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
        wb->pin_sync_posted = ig_async_post(wb->ctx, wb_on_async_pin_sync, NULL, wb);
    }
}

static void wb_on_stage_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)ctx; (void)node; (void)rect;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb) return;
    wb->in_layout_cb = true;
    wb->tree_change_gen++;
    wb_comments_sync_route(wb, false);
    if (wb->diff_outline_count > 0u) wb_ab_position_diff_outlines(wb);
    wb->in_layout_cb = false;
}

static void wb_on_stage_scroll_cap(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb && wb->pin_view_count > 0u) {
        wb_comments_position_pins(wb);
    }
    if (wb && wb->diff_outline_count > 0u) {
        wb_ab_position_diff_outlines(wb);
    }
}

static void wb_on_stage_wheel_bubble(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb && wb->comment_count > 0u) {
        wb->pins_need_sync_frames = 2u;
    }
}

static void wb_on_stage_click_cap(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb && wb->comment_count > 0u) {
        wb->tree_change_gen++;
        wb->pins_need_sync_frames = 2u;
        wb_schedule_pin_sync(wb, false, true, 0u);
    }
}

static void wb_on_comment_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb) wb_set_comment_mode(wb, !wb->comment_mode);
}

static void wb_on_pins_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb) return;
    if (wb->drawer_open && wb->drawer_tab == 1) {
        wb_comments_set_drawer_open(wb, false);
    } else {
        wb->drawer_tab = 1;
        if (!ig_sig_is_null(wb->drawer_tab_sig)) ig_sig_set_i32(wb->ctx, wb->drawer_tab_sig, 1);
        wb_comments_set_drawer_open(wb, true);
    }
}

static void wb_sync_comment_effect(ig_ctx_t *ctx, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!ctx || !wb) return;
    (void)ig_sig_get_bool(ctx, wb->comment_mode_sig);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    wb_sync_comment_btn_visual(ctx, wb);
}

static void wb_on_ptr_move_cap(ig_ev_t *ev, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !wb->comment_mode) return;
    wb_update_comment_hover(wb, ev->target);
}

static void wb_on_ptr_down_cap(ig_ev_t *ev, void *ud) {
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
        !(wb->drawer_tab == 0 && ig_ab_count(wb->ctx) > 0u) &&
        !wb_node_is_descendant(ev->ctx, ev->target, wb->drawer_box) &&
        !wb_node_is_descendant(ev->ctx, ev->target, wb->pins_btn) &&
        !wb_node_is_descendant(ev->ctx, ev->target, wb->review_btn)) {
        wb_comments_set_drawer_open(wb, false);
    }

    if (!wb->comment_mode) return;
    if (wb_comment_pointer_intercept(ev->ctx, ev->target, NULL, wb)) {
        wb_comments_open_composer(wb, ev->target, ev->x, ev->y);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void wb_on_ptr_up_cap(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb && wb->ab_peeking) wb_ab_end_peek(wb);
}

static void wb_on_ptr_leave(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb && wb->comment_mode && !wb->composer_open) wb_hide_comment_hover(wb);
}

static void wb_on_win_click_bubble(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || wb->comment_count == 0u) return;
    /* Hosted app clicks may switch routes or sub-tabs inside IG_BATCH; sync immediately
     * for synchronous route updates and schedule a post-batch sync via async drain + wb_tick. */
    wb->tree_change_gen++;
    wb->pins_need_sync_frames = 2u;
    wb_comments_sync_route(wb, false);
    wb_schedule_pin_sync(wb, false, true, 0u);
}

static void wb_on_win_nav_bubble(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || wb->comment_count == 0u) return;
    wb->tree_change_gen++;
    wb->pins_need_sync_frames = 2u;
    wb_comments_sync_route(wb, false);
    wb_schedule_pin_sync(wb, false, true, 0u);
}

static void wb_on_backend_ready(ig_wl_backend_t *be, ig_ctx_t *ctx, ig_win_t win, void *ud) {
    (void)ctx; (void)win;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb) return;
    wb->be = be;
    if (be && wb->inotify_fd >= 0) {
        (void)ig_wl_backend_add_fd(be, wb->inotify_fd, POLLIN, wb_on_inotify_fd, wb);
    }
    if (be && wb->sig_pipe[0] >= 0) {
        (void)ig_wl_backend_add_fd(be, wb->sig_pipe[0], POLLIN, wb_on_sig_pipe, wb);
    }
    if (be && g_wb_quit) {
        be->running = false;
    }
    if (wb->comment_count > 0u) {
        wb->pins_need_sync_frames = 2u;
        wb_schedule_pin_sync(wb, true, true, 0u);
    }
    wb_comments_sync_route(wb, true);
    wb_comments_update_pins_badge(wb);
    wb_ab_update_review_pill(wb);
    wb_ab_set_diff_visible(wb, ig_ab_count(wb->ctx) > 0u && !wb->ab_peeking && wb->drawer_tab == 0);
}

static void wb_on_reload_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb->build_cmd[0] && !wb_run_build_cmd(wb)) return;
    (void)wb_reload_active(wb, true);
}

static void wb_on_theme_btn(ig_ev_t *ev, void *ud) {
    (void)ud;
    ig_theme_toggle(ev->ctx);
}

static void wb_sync_insp_visual(ig_ctx_t *ctx, wb_host_t *wb) {
    if (!ctx || !wb || !ig_node_is_alive(ctx, wb->insp_btn)) return;
    bool on = wb->inspector && ig_inspector_is_enabled(wb->inspector);
    ig_sig_set_str(ctx, wb->insp_label_sig, on ? "Inspecting" : "Inspector");
    ig_a11y_set_states(ctx, wb->insp_btn, IG_A11Y_STATE_PRESSED, on);
    ig_a11y_set_label(ctx, wb->insp_btn,
                       on ? "Inspecting — click or press Escape to exit Inspector" : "Inspector");

    ig_style_t bst = *ig_node_get_style(ctx, wb->insp_btn);
    bst.bg_kind    = IG_BG_SOLID;
    bst.bg_tok     = on ? IG_TOK_ACCENT : IG_TOK_SURFACE_ELEVATED;
    bst.border_tok = IG_TOK_NONE;
    bst.border_w   = 0.0f;
    ig_node_set_style(ctx, wb->insp_btn, &bst);

    ig_color_tok_t fg = on ? IG_TOK_ACCENT_ON : IG_TOK_FG_PRIMARY;
    for (ig_node_t ch = ig_node_first_child(ctx, wb->insp_btn);
         !ig_node_is_null(ch);
         ch = ig_node_next_sibling(ctx, ch)) {
        ig_node_set_fg_tok(ctx, ch, fg);
    }
}

static void wb_on_insp_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb && wb->inspector) ig_inspector_toggle(wb->inspector);
}

static void wb_sync_insp_effect(ig_ctx_t *ctx, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!ctx || !wb || !wb->inspector) return;
    bool on = ig_sig_get_bool(ctx, ig_inspector_enabled_signal(wb->inspector));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    if (on && wb->comment_mode) {
        wb_set_comment_mode(wb, false);
    }
    wb_sync_insp_visual(ctx, wb);
}

static void wb_on_zoom_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || idx < 0 || idx > 2) return;
    static const float k_zooms[3] = { 1.0f, 1.25f, 1.50f };
    wb->syncing_zoom = true;
    ig_theme_set_zoom(ctx, k_zooms[idx]);
    wb->syncing_zoom = false;
}

static void wb_sync_viewport_effect(ig_ctx_t *ctx, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !ctx) return;
    int32_t bp = ig_sig_get_i32(ctx, wb->bp_sig);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    if (bp < 0 || bp > 4) bp = 0;

    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float rem_px = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 15.0f;

    /* Sync zoom segmented pill when the hosted app or Ctrl+/-/0 changes zoom */
    const ig_theme_t *th = ig_ctx_theme(ctx);
    if (th && !wb->syncing_zoom) {
        int32_t zi = 0;
        if (th->zoom >= 1.38f)      zi = 2;
        else if (th->zoom >= 1.12f) zi = 1;
        else                        zi = 0;
        if (ig_sig_get_i32(ctx, wb->zoom_sig) != zi) {
            wb->syncing_zoom = true;
            ig_sig_set_i32(ctx, wb->zoom_sig, zi);
            wb->syncing_zoom = false;
        }
    }

    static const float k_bp_rem[5] = { 0.0f, 22.0f, 31.0f, 45.0f, 60.0f };

    if (ig_node_is_alive(ctx, wb->stage_wrap)) {
        ig_layout_in_t wli = *ig_node_get_layout(ctx, wb->stage_wrap);
        wli.pad = (bp > 0) ? ig_pad_xy_rem(0.75f, 0.75f) : ig_pad_rem(0.0f);
        ig_node_set_layout(ctx, wb->stage_wrap, &wli);
    }

    if (ig_node_is_alive(ctx, wb->stage_node)) {
        ig_layout_in_t sli = *ig_node_get_layout(ctx, wb->stage_node);
        sli.dir           = IG_DIR_COL;
        sli.width         = ig_pct(100.0f);
        sli.max_w         = (bp > 0) ? ig_rem(k_bp_rem[bp]) : ig_auto();
        sli.height        = ig_grow(1.0f);
        sli.flex_grow     = 1.0f;
        sli.clip_overflow = true;
        ig_node_set_layout(ctx, wb->stage_node, &sli);
        ig_node_set_bp_scope_width(ctx, wb->stage_node, (bp > 0) ? (k_bp_rem[bp] * rem_px) : 0.0f);

        ig_style_t sst = *ig_node_get_style(ctx, wb->stage_node);
        sst.bg_kind = IG_BG_SOLID;
        sst.bg_tok  = IG_TOK_SURFACE_BASE;
        if (bp > 0) {
            sst.border_w   = 1.0f;
            sst.border_tok = IG_TOK_BORDER_SUBTLE;
            sst.inner_rim  = 0.12f;
            sst.elev       = IG_ELEV_1;
            sst.radius     = ig_radii_all(rem_px * 0.55f);
        } else {
            sst.border_w   = 0.0f;
            sst.border_tok = IG_TOK_NONE;
            sst.inner_rim  = 0.0f;
            sst.elev       = IG_ELEV_0;
            sst.radius     = ig_radii_all(0.0f);
        }
        ig_node_set_style(ctx, wb->stage_node, &sst);
    }
    if (wb->comment_count > 0u) {
        wb->tree_change_gen++;
        wb->pins_need_sync_frames = 2u;
        wb_schedule_pin_sync(wb, false, true, 0u);
    }
    if (ig_ab_count(ctx) > 0u) {
        wb->ab_base_valid = false;
        wb_ab_schedule_sync(wb, true, false, wb->drawer_open && wb->drawer_tab == 0);
    }
}

static void wb_on_key_cap(ig_ev_t *ev, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    uint32_t ch = (ev->key >= IG_KEY_CHAR) ? (ev->key - IG_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';
    if ((ev->mods & IG_MOD_CTRL) != 0u && (ev->mods & IG_MOD_SHIFT) != 0u && ch == 'c') {
        wb_set_comment_mode(wb, !wb->comment_mode);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }
    if (!ig_focus_is_text_input(ev->ctx)) {
        if ((ev->mods & IG_MOD_CTRL) != 0u && (ev->mods & IG_MOD_SHIFT) != 0u && ch == 'a') {
            if (ig_ab_count(ev->ctx) > 0u) {
                wb_ab_toggle_review_sidebar(wb);
                ev->stop_propagation = true;
                ev->prevent_default  = true;
                return;
            }
        }
        if ((ev->mods & IG_MOD_ALT) != 0u && (ev->mods & (IG_MOD_CTRL | IG_MOD_SUPER)) == 0u &&
            ig_ab_count(ev->ctx) > 0u) {
            if (ch >= '1' && ch <= '6') {
                int32_t opt = (int32_t)(ch - '1');
                int32_t ai  = ig_ab_active_idx(ev->ctx);
                ig_ab_item_info_t info;
                if (ai >= 0 && ig_ab_item_info(ev->ctx, (uint32_t)ai, &info) && (uint32_t)opt < info.option_count) {
                    if (wb->ab_peeking) wb_ab_end_peek(wb);
                    (void)ig_ab_set_option(ev->ctx, (uint32_t)ai, opt);
                    (void)wb_ab_save(wb);
                    wb_ab_update_review_pill(wb);
                    wb_ab_schedule_sync(wb, true, false, true);
                    ev->stop_propagation = true;
                    ev->prevent_default  = true;
                    return;
                }
            } else if (ch == '[') {
                wb_ab_on_prev_btn(ev, wb);
                ev->stop_propagation = true;
                ev->prevent_default  = true;
                return;
            } else if (ch == ']') {
                wb_ab_on_next_btn(ev, wb);
                ev->stop_propagation = true;
                ev->prevent_default  = true;
                return;
            }
        }
    }
    if (ev->key == IG_KEY_ESCAPE) {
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
    if ((ev->mods & IG_MOD_CTRL) != 0u && (ev->mods & IG_MOD_SHIFT) == 0u && ch == 'r') {
        if (!wb->build_cmd[0] || wb_run_build_cmd(wb)) {
            (void)wb_reload_active(wb, true);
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

static void wb_compact_toolbar_btn(ig_ctx_t *ctx, ig_node_t btn, ig_color_tok_t fg_tok) {
    if (!ctx || !ig_node_is_alive(ctx, btn)) return;
    ig_layout_in_t li = *ig_node_get_layout(ctx, btn);
    li.gap_x = ig_rem(0.30f);
    li.pad   = ig_pad_xy_rem(0.52f, 0.16f);
    li.min_w = ig_rem(2.02f); /* >= 24.2px at 12px font (WCAG 2.5.8) */
    li.min_h = ig_rem(2.02f);
    ig_node_set_layout(ctx, btn, &li);
    for (ig_node_t ch = ig_node_first_child(ctx, btn);
         !ig_node_is_null(ch);
         ch = ig_node_next_sibling(ctx, ch)) {
        ig_node_kind_t k = ig_node_kind(ctx, ch);
        if (k == IG_NODE_TEXT) {
            ig_node_set_text_style(ctx, ch, IG_TYPE_SMALL, fg_tok,
                                   ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), true);
        } else if (k == IG_NODE_VECTOR) {
            ig_layout_in_t vli = *ig_node_get_layout(ctx, ch);
            vli.width  = ig_rem(0.88f);
            vli.height = ig_rem(0.88f);
            ig_node_set_layout(ctx, ch, &vli);
        }
    }
}

static void wb_compact_toolbar_seg(ig_ctx_t *ctx, ig_node_t seg) {
    if (!ctx || !ig_node_is_alive(ctx, seg)) return;
    ig_layout_in_t sli = *ig_node_get_layout(ctx, seg);
    sli.pad   = ig_pad_rem(0.12f);
    sli.gap_x = ig_rem(0.10f);
    ig_node_set_layout(ctx, seg, &sli);
    for (ig_node_t ch = ig_node_first_child(ctx, seg);
         !ig_node_is_null(ch);
         ch = ig_node_next_sibling(ctx, ch)) {
        ig_layout_in_t bli = *ig_node_get_layout(ctx, ch);
        bli.pad   = ig_pad_xy_rem(0.50f, 0.14f);
        bli.min_w = ig_rem(2.02f); /* >= 24.2px at 12px font (WCAG 2.5.8) */
        bli.min_h = ig_rem(2.02f);
        ig_node_set_layout(ctx, ch, &bli);
    }
}

static void wb_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    wb->ctx               = ctx;
    wb->win               = win;
    wb->toolbar_node      = IG_NODE_NULL;
    wb->status_sig        = ig_sig_str(ctx, "Loading module...");
    wb->has_err_sig       = ig_sig_bool(ctx, false);
    wb->err_txt_sig       = ig_sig_str(ctx, "");
    wb->bp_sig            = ig_sig_i32(ctx, 0);
    wb->zoom_sig          = ig_sig_i32(ctx, 0);
    wb->insp_label_sig    = ig_sig_str(ctx, "Inspector");
    wb->insp_btn          = IG_NODE_NULL;
    wb->syncing_zoom      = false;
    wb->inspector         = ig_win_inspector(ctx, win);

    wb->next_comment_id   = 1u;
    wb->comment_mode_sig  = ig_sig_bool(ctx, false);
    wb->comment_label_sig = ig_sig_str(ctx, "Comment");
    wb->pins_label_sig    = ig_sig_str(ctx, "Pins (0)");
    wb->composer_ctx_sig  = ig_sig_str(ctx, "");
    wb->composer_ab_sig   = ig_sig_str(ctx, "");
    wb->drawer_tab_sig    = ig_sig_i32(ctx, 0);
    wb->review_label_sig  = ig_sig_str(ctx, "Review 0/0");
    wb->shaders_label_sig = ig_sig_str(ctx, "Shaders (0)");
    wb->sh_stage_mode_sig = ig_sig_i32(ctx, 0);
    wb->sh_drs_en_sig     = ig_sig_bool(ctx, false);
    wb->sh_drs_scale_sig  = ig_sig_f32(ctx, 1.0f);
    for (uint32_t pi = 0u; pi < 8u; pi++) wb->sh_param_sigs[pi] = ig_sig_f32(ctx, 0.0f);
    wb->sh_editor_doc     = ig_doc_create(ctx, "");
    wb->sh_diag_ok        = true;
    wb->composer_doc      = ig_doc_create(ctx, "");
    snprintf(wb->last_route, sizeof(wb->last_route), "#/");

    ig_ab_enable(ctx, true);
    wb_ab_load(wb);
    wb_comments_load(wb);

    static const char *const k_bp_labels[5]   = { "Full", "XS", "SM", "MD", "LG" };
    static const char *const k_zoom_labels[3] = { "100%", "125%", "150%" };

    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    ig_node_t root = ig_win_root(ctx, win);
    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .layout = { .fill = true, .dir = IG_DIR_COL },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Igni Workbench",
        }) {
            /* Top Workbench Toolbar (slim single crisp row at 1280px; wraps cleanly on narrow windows) */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .wrap = true, .align_x = IG_SPACE_BETWEEN,
                            .align_y = IG_CENTER, .gap = ig_rem(0.32f),
                            .pad = ig_pad_xy_rem(0.60f, 0.22f), .w = ig_pct(100.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .inner_rim = 0.145f },
                .role   = IG_A11Y_ROLE_TOOLBAR, .a11y_label = "Workbench toolbar",
            }) {
                wb->toolbar_node = ig_builder_parent(ctx);
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER, .wrap = true }) {
                    ig_node_t wb_badge = IG_BADGE(&(ig_badge_t){ .text = "WORKBENCH", .tone = IG_TONE_ACCENT });
                    if (ig_node_is_alive(ctx, wb_badge)) {
                        ig_layout_in_t bli = *ig_node_get_layout(ctx, wb_badge);
                        bli.pad = ig_pad_xy_rem(0.42f, 0.12f);
                        ig_node_set_layout(ctx, wb_badge, &bli);
                    }
                    IG_TEXT_BIND(wb->status_sig, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY });
                }
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.24f), .wrap = true, .align_y = IG_CENTER }) {
                    ig_node_t bp_seg = IG_SEGMENTED(&(ig_segmented_t){
                        .labels = k_bp_labels, .count = 5u,
                        .active = wb->bp_sig,
                        .a11y_label = "Viewport preview width",
                    });
                    wb_compact_toolbar_seg(ctx, bp_seg);
                    ig_node_t zm_seg = IG_SEGMENTED(&(ig_segmented_t){
                        .labels = k_zoom_labels, .count = 3u,
                        .active = wb->zoom_sig,
                        .a11y_label = "Font scale",
                        .on_change = wb_on_zoom_change, .ud = wb,
                    });
                    wb_compact_toolbar_seg(ctx, zm_seg);
                    ig_node_t reload_btn = IG_BUTTON(&(ig_btn_t){ .label = "Reload", .icon = IG_ICON_ZAP, .variant = IG_BTN_SOLID, .on_click = wb_on_reload_btn, .ud = wb });
                    wb_compact_toolbar_btn(ctx, reload_btn, IG_TOK_ACCENT_ON);
                    wb->insp_btn = IG_BUTTON(&(ig_btn_t){ .label_sig = wb->insp_label_sig, .icon = IG_ICON_EYE, .variant = IG_BTN_SURFACE, .on_click = wb_on_insp_btn, .ud = wb });
                    wb_compact_toolbar_btn(ctx, wb->insp_btn, IG_TOK_FG_PRIMARY);
                    wb->comment_btn = IG_BUTTON(&(ig_btn_t){
                        .label_sig = wb->comment_label_sig, .a11y_label = "Comment (Ctrl+Shift+C)",
                        .icon = IG_ICON_MESSAGE, .variant = IG_BTN_SURFACE,
                        .on_click = wb_on_comment_btn, .ud = wb,
                    });
                    wb_compact_toolbar_btn(ctx, wb->comment_btn, IG_TOK_FG_PRIMARY);
                    wb->review_btn = IG_BUTTON(&(ig_btn_t){
                        .label_sig = wb->review_label_sig, .a11y_label = "A/B Review mode (Ctrl+Shift+A)",
                        .icon = IG_ICON_LAYERS, .variant = IG_BTN_SURFACE,
                        .on_click = wb_on_review_btn, .ud = wb,
                    });
                    wb_compact_toolbar_btn(ctx, wb->review_btn, IG_TOK_FG_PRIMARY);
                    ig_node_set_display(ctx, wb->review_btn, IG_DISPLAY_NONE);
                    wb->shaders_btn = IG_BUTTON(&(ig_btn_t){
                        .label_sig = wb->shaders_label_sig, .a11y_label = "Custom Shaders Studio tab",
                        .icon = IG_ICON_SPARKLES, .variant = IG_BTN_SURFACE,
                        .on_click = wb_on_shaders_btn, .ud = wb,
                    });
                    wb_compact_toolbar_btn(ctx, wb->shaders_btn, IG_TOK_FG_PRIMARY);
                    ig_node_set_display(ctx, wb->shaders_btn, IG_DISPLAY_NONE);
                    wb->pins_btn = IG_BUTTON(&(ig_btn_t){
                        .label_sig = wb->pins_label_sig, .a11y_label = "Review comments list",
                        .variant = IG_BTN_SURFACE,
                        .on_click = wb_on_pins_btn, .ud = wb,
                    });
                    wb_compact_toolbar_btn(ctx, wb->pins_btn, IG_TOK_FG_PRIMARY);
                    ig_node_t theme_btn = IG_BUTTON(&(ig_btn_t){ .label = "Theme", .icon = IG_ICON_SUN_MOON, .variant = IG_BTN_GHOST, .on_click = wb_on_theme_btn });
                    wb_compact_toolbar_btn(ctx, theme_btn, IG_TOK_FG_PRIMARY);
                }
            }

            /* Inline Compiler / Reload Error Banner (reactive visibility) */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .w = ig_pct(100.0f),
                            .pad = ig_pad_xy_rem(0.85f, 0.50f), .gap = ig_rem(0.5f), .align_y = IG_CENTER },
                .style  = { .bg_tok = IG_TOK_DANGER_BG, .visible_sig = wb->has_err_sig },
                .role   = IG_A11Y_ROLE_ALERT, .a11y_label = "Build error banner",
            }) {
                IG_TEXT_BIND(wb->err_txt_sig, &(ig_text_t){
                    .role = IG_TYPE_CODE, .fg_tok = IG_TOK_DANGER_ON, .monospace = true, .wrap = true,
                });
            }

            /* Outer Stage Container + Centered Inner Viewport Preview Frame */
            IG_BOX(&(ig_box_t){
                .layout = { .fill = true, .dir = IG_DIR_COL, .align_x = IG_CENTER, .clip_overflow = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            }) {
                wb->stage_wrap = ig_builder_parent(ctx);
                wb->stage_node = ig_build_box(ctx, &(ig_box_t){
                    .layout = { .fill = true, .dir = IG_DIR_COL,
                                .w = ig_pct(100.0f), .h = ig_grow(1.0f),
                                .clip_overflow = true, .portal_root = true },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
                    .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Hosted application preview",
                });
                ig_node_set_portal_root(ctx, wb->stage_node, true);
                IG_INTO(wb->stage_node) {
                    wb->stage_content = ig_build_box(ctx, &(ig_box_t){
                        .layout = { .fill = true, .dir = IG_DIR_COL,
                                    .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                                    .clip_overflow = true },
                    });
                }
            }
        }

        /* Visual Review Comments Overlay Layer (z_index = 955, strictly below Inspector 960) */
        wb->comment_overlay = ig_build_box(ctx, &(ig_box_t){
            .style = { .z_index = 955 },
        });
        {
            ig_layout_in_t oli = ig_layout_in_default();
            oli.pos     = IG_POS_ABSOLUTE;
            oli.inset_x = ig_px(0.0f);
            oli.inset_y = ig_px(0.0f);
            oli.width   = ig_pct(100.0f);
            oli.height  = ig_pct(100.0f);
            ig_node_set_layout(ctx, wb->comment_overlay, &oli);
            ig_node_set_pointer_events(ctx, wb->comment_overlay, IG_PE_NONE);
        }

        IG_INTO(wb->comment_overlay) {
            /* 1. Live hover highlight box (Molten Amber, non-interactive) */
            wb->comment_hl_box = ig_build_box(ctx, &(ig_box_t){
                .style = {
                    .bg_color   = tok ? ig_rgba_a(tok->warning_fg, 0.14f) : ig_rgba_a(ig_tok_color(tok, IG_TOK_WARNING_FG), 0.14f),
                    .border_tok = IG_TOK_WARNING_FG,
                    .border_w   = 2.0f,
                    .radius_rem = 0.30f,
                },
            });
            {
                ig_layout_in_t hli = ig_layout_in_default();
                hli.display = IG_DISPLAY_NONE;
                hli.pos     = IG_POS_ABSOLUTE;
                ig_node_set_layout(ctx, wb->comment_hl_box, &hli);
                ig_node_set_pointer_events(ctx, wb->comment_hl_box, IG_PE_NONE);
            }

            /* 2. Live hover element tag badge (non-interactive) */
            wb->comment_hl_tag = ig_build_box(ctx, &(ig_box_t){
                .layout = { .pad = ig_pad_xy_rem(0.45f, 0.20f) },
                .style  = { .bg_tok = IG_TOK_SURFACE_POPOVER, .border_tok = IG_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .radius_rem = 0.35f, .elev = IG_ELEV_3,
                            .inner_rim = 0.14f, .backdrop_blur = 16.0f },
            });
            {
                ig_layout_in_t tli = ig_layout_in_default();
                tli.display = IG_DISPLAY_NONE;
                tli.pos     = IG_POS_ABSOLUTE;
                tli.pad     = ig_pad_xy_rem(0.45f, 0.20f);
                ig_node_set_layout(ctx, wb->comment_hl_tag, &tli);
                ig_node_set_pointer_events(ctx, wb->comment_hl_tag, IG_PE_NONE);
            }
            IG_INTO(wb->comment_hl_tag) {
                wb->comment_hl_tag_txt = ig_build_text(ctx, "", &(ig_text_t){
                    .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true,
                    .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                });
                ig_node_set_pointer_events(ctx, wb->comment_hl_tag_txt, IG_PE_NONE);
            }

            /* 3. Draft pin indicator shown at click point while composing */
            wb->draft_pin = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                            .min_w = ig_rem(1.9f), .min_h = ig_rem(1.9f) },
                .style  = { .bg_tok = IG_TOK_WARNING_BG, .border_tok = IG_TOK_SURFACE_BASE,
                            .border_w = 1.5f, .radius_rem = 999.0f, .elev = IG_ELEV_2 },
            });
            {
                ig_layout_in_t dli = *ig_node_get_layout(ctx, wb->draft_pin);
                dli.display = IG_DISPLAY_NONE;
                dli.pos     = IG_POS_ABSOLUTE;
                ig_node_set_layout(ctx, wb->draft_pin, &dli);
                ig_node_set_pointer_events(ctx, wb->draft_pin, IG_PE_NONE);
            }
            IG_INTO(wb->draft_pin) {
                ig_node_t pt = ig_build_text(ctx, "+", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_WARNING_ON, .non_selectable = true,
                });
                ig_node_set_pointer_events(ctx, pt, IG_PE_NONE);
            }

            /* 3b. Automatic A/B Scene-Graph Diff Outlines Layer (non-blocking IG_PE_NONE, below pins & drawer) */
            wb->diff_layer = ig_build_box(ctx, &(ig_box_t){ 0 });
            {
                ig_layout_in_t dli = ig_layout_in_default();
                dli.display = IG_DISPLAY_NONE;
                dli.pos     = IG_POS_ABSOLUTE;
                dli.inset_x = ig_px(0.0f);
                dli.inset_y = ig_px(0.0f);
                dli.width   = ig_pct(100.0f);
                dli.height  = ig_pct(100.0f);
                ig_node_set_layout(ctx, wb->diff_layer, &dli);
                ig_node_set_pointer_events(ctx, wb->diff_layer, IG_PE_NONE);
            }

            /* 4. Anchored numbered pin bubbles container */
            wb->pins_layer = ig_build_box(ctx, &(ig_box_t){ 0 });
            {
                ig_layout_in_t pli = ig_layout_in_default();
                pli.pos     = IG_POS_ABSOLUTE;
                pli.inset_x = ig_px(0.0f);
                pli.inset_y = ig_px(0.0f);
                pli.width   = ig_pct(100.0f);
                pli.height  = ig_pct(100.0f);
                ig_node_set_layout(ctx, wb->pins_layer, &pli);
                ig_node_set_pointer_events(ctx, wb->pins_layer, IG_PE_NONE);
            }

            /* 5. Frosted Composer Popover (Stonebreak Core) */
            wb->composer_box = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(0.85f), .gap = ig_rem(0.55f),
                            .w = ig_rem(25.0f), .scroll_y = true, .clip_overflow = true, .auto_gutter = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_POPOVER, .border_tok = IG_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .radius_rem = 0.85f,
                            .elev = IG_ELEV_3, .inner_rim = 0.155f, .backdrop_blur = 20.0f },
                .role   = IG_A11Y_ROLE_DIALOG, .a11y_label = "New review comment",
            });
            {
                ig_layout_in_t cli = *ig_node_get_layout(ctx, wb->composer_box);
                cli.display = IG_DISPLAY_NONE;
                cli.pos     = IG_POS_ABSOLUTE;
                ig_node_set_layout(ctx, wb->composer_box, &cli);
                ig_node_set_pointer_events(ctx, wb->composer_box, IG_PE_AUTO);
            }
            IG_INTO(wb->composer_box) {
                IG_ROW(&(ig_row_t){ .align_y = IG_CENTER, .gap = ig_rem(0.45f), .w = ig_pct(100.0f) }) {
                    IG_BADGE(&(ig_badge_t){ .text = "NEW PIN", .tone = IG_TONE_WARNING });
                    IG_TEXT("Drop review note on element", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .non_selectable = true,
                    });
                }
                IG_TEXT_BIND(wb->composer_ctx_sig, &(ig_text_t){
                    .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true,
                    .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                });
                wb->composer_ab_row = ig_build_row(ctx, &(ig_row_t){
                    .align_y = IG_CENTER, .gap = ig_rem(0.35f), .w = ig_pct(100.0f),
                });
                ig_node_set_display(ctx, wb->composer_ab_row, IG_DISPLAY_NONE);
                IG_INTO(wb->composer_ab_row) {
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                                    .w = ig_pct(100.0f), .pad = ig_pad_xy_rem(0.55f, 0.25f) },
                        .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .radius_rem = 0.45f },
                    }) {
                        IG_TEXT_BIND(wb->composer_ab_sig, &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                            .wrap = true, .non_selectable = true,
                        });
                    }
                }
                wb->composer_tf = IG_TEXTAREA(&(ig_textarea_t){
                    .doc             = wb->composer_doc,
                    .placeholder     = "Add a review note...",
                    .a11y_label      = "Review comment note",
                    .w               = ig_pct(100.0f),
                    .min_rows        = 3u,
                    .max_rows        = 6u,
                    .submit_on_enter = true,
                    .on_submit       = wb_composer_on_submit,
                    .ud              = wb,
                });
                IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.45f), .w = ig_pct(100.0f), .wrap = true }) {
                    IG_TEXT("Enter: post \xC2\xB7 Shift+Enter: newline \xC2\xB7 Esc: cancel", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .non_selectable = true,
                    });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER }) {
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Cancel", .a11y_label = "Cancel review comment",
                            .variant = IG_BTN_GHOST,
                            .on_click = wb_composer_on_cancel_btn, .ud = wb,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Post", .a11y_label = "Post review comment",
                            .variant = IG_BTN_SOLID,
                            .on_click = wb_composer_on_post_btn, .ud = wb,
                        });
                    }
                }
            }

            /* 6. Frosted Pin Thread Popover (Stonebreak Core) */
            wb->thread_box = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(0.85f), .w = ig_rem(24.0f),
                            .scroll_y = true, .clip_overflow = true, .auto_gutter = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_POPOVER, .border_tok = IG_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .radius_rem = 0.85f,
                            .elev = IG_ELEV_3, .inner_rim = 0.155f, .backdrop_blur = 20.0f },
                .role   = IG_A11Y_ROLE_DIALOG, .a11y_label = "Review comment thread",
            });
            {
                ig_layout_in_t tli = *ig_node_get_layout(ctx, wb->thread_box);
                tli.display = IG_DISPLAY_NONE;
                tli.pos     = IG_POS_ABSOLUTE;
                ig_node_set_layout(ctx, wb->thread_box, &tli);
                ig_node_set_pointer_events(ctx, wb->thread_box, IG_PE_AUTO);
            }
            IG_INTO(wb->thread_box) {
                wb->thread_body = ig_build_col(ctx, &(ig_col_t){ .gap = ig_rem(0.50f), .w = ig_pct(100.0f) });
            }

            /* 7. Floating Comments Drawer / Popover (Stonebreak Core) */
            wb->drawer_box = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(0.85f), .w = ig_rem(26.0f) },
                .style  = { .bg_tok = IG_TOK_SURFACE_POPOVER, .border_tok = IG_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .radius_rem = 0.85f,
                            .elev = IG_ELEV_3, .inner_rim = 0.155f, .backdrop_blur = 20.0f },
                .role   = IG_A11Y_ROLE_DIALOG, .a11y_label = "Review comments list",
            });
            {
                ig_layout_in_t dli = *ig_node_get_layout(ctx, wb->drawer_box);
                dli.display = IG_DISPLAY_NONE;
                dli.pos     = IG_POS_ABSOLUTE;
                ig_node_set_layout(ctx, wb->drawer_box, &dli);
                ig_node_set_pointer_events(ctx, wb->drawer_box, IG_PE_AUTO);
            }
            IG_INTO(wb->drawer_box) {
                wb->drawer_body = ig_build_col(ctx, &(ig_col_t){ .gap = ig_rem(0.55f), .w = ig_pct(100.0f) });
            }
        }
    }

    if (wb->inspector && !ig_node_is_null(wb->toolbar_node)) {
        ig_inspector_set_ignore_root(wb->inspector, wb->toolbar_node);
    }

    ig_ctx_set_pointer_intercept(ctx, wb_comment_pointer_intercept, wb);
    (void)ig_effect_create(ctx, wb_sync_viewport_effect, wb);
    (void)ig_effect_create(ctx, wb_sync_insp_effect,     wb);
    (void)ig_effect_create(ctx, wb_sync_comment_effect,  wb);
    (void)ig_effect_create(ctx, wb_sync_ab_effect,       wb);
    ig_node_on_layout(ctx, wb->stage_node, wb_on_stage_layout, wb);
    ig_node_on(ctx, wb->stage_node, IG_EV_SCROLL,  true,  wb_on_stage_scroll_cap,   wb);
    ig_node_on(ctx, wb->stage_node, IG_EV_CLICK,   true,  wb_on_stage_click_cap,    wb);
    ig_node_on(ctx, wb->stage_node, IG_EV_CLICK,   false, wb_on_win_click_bubble,   wb);
    ig_node_on(ctx, wb->stage_node, IG_EV_WHEEL,   false, wb_on_stage_wheel_bubble, wb);
    ig_node_on(ctx, root, IG_EV_KEY_DOWN,      true,  wb_on_key_cap,           wb);
    ig_node_on(ctx, root, IG_EV_POINTER_MOVE,  true,  wb_on_ptr_move_cap,      wb);
    ig_node_on(ctx, root, IG_EV_POINTER_DOWN,  true,  wb_on_ptr_down_cap,      wb);
    ig_node_on(ctx, root, IG_EV_POINTER_UP,    true,  wb_on_ptr_up_cap,        wb);
    ig_node_on(ctx, root, IG_EV_POINTER_LEAVE, false, wb_on_ptr_leave,         wb);
    ig_node_on(ctx, root, IG_EV_NAV_BACK,      false, wb_on_win_nav_bubble,    wb);
    ig_node_on(ctx, root, IG_EV_NAV_FORWARD,   false, wb_on_win_nav_bubble,    wb);
    wb_init_inotify(wb);
    (void)wb_reload_active(wb, false);
    wb_comments_update_pins_badge(wb);
    wb_ab_update_review_pill(wb);
    wb_ab_set_diff_visible(wb, ig_ab_count(wb->ctx) > 0u && !wb->ab_peeking && wb->drawer_tab == 0);
}

static void wb_json_escape(ig_str_buf_t *out, const char *s) {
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
    if (!wb || !wb->ctx || ig_win_is_null(wb->win)) return;
    for (int i = 0; i < 2; i++) {
        ig_frame_begin(wb->ctx);
        ig_layout_solve(wb->ctx, wb->win);
        ig_frame_end(wb->ctx);
    }
}

static bool wb_on_ctl_cmd(ig_ctx_t *ctx, const char *line, ig_str_buf_t *resp, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !line) return false;

    if (strcmp(line, "ab") == 0 || strcmp(line, "ab --pending") == 0) {
        bool only_pending = (strstr(line, "--pending") != NULL);
        wb_settle_now(wb);
        if (ig_ab_count(ctx) > 0u) wb_ab_compute_diff(wb);

        uint32_t total  = ig_ab_count(ctx);
        uint32_t picked = wb_ab_count_picked(ctx);
        uint32_t pend   = (total >= picked) ? (total - picked) : 0u;
        int32_t  act    = ig_ab_active_idx(ctx);

        char head[192];
        snprintf(head, sizeof(head),
                 "{\"ok\":true,\"count\":%u,\"picked_count\":%u,\"pending_count\":%u,\"active_idx\":%d,\"items\":[",
                 total, picked, pend, act);
        ig_str_buf_set_cstr(resp, head);

        uint32_t written = 0u;
        for (uint32_t i = 0u; i < total; i++) {
            ig_ab_item_info_t info;
            if (!ig_ab_item_info(ctx, i, &info)) continue;
            if (only_pending && info.picked_idx >= 0) continue;
            if (written > 0u) ig_str_buf_append_cstr(resp, ",");
            written++;

            char ibuf[128];
            snprintf(ibuf, sizeof(ibuf), "{\"idx\":%u,\"id\":", i);
            ig_str_buf_append_cstr(resp, ibuf);
            wb_json_escape(resp, info.id);
            ig_str_buf_append_cstr(resp, ",\"title\":");
            wb_json_escape(resp, info.title);
            ig_str_buf_append_cstr(resp, ",\"description\":");
            wb_json_escape(resp, info.description);
            ig_str_buf_append_cstr(resp, ",\"route\":");
            wb_json_escape(resp, info.route);
            ig_str_buf_append_cstr(resp, ",\"scroll_to\":");
            wb_json_escape(resp, info.scroll_to);

            const char *sel_lbl = (info.selected_idx >= 0 && (uint32_t)info.selected_idx < info.option_count)
                                ? info.options[info.selected_idx] : "";
            const char *pk_lbl  = (info.picked_idx >= 0 && (uint32_t)info.picked_idx < info.option_count)
                                ? info.options[info.picked_idx] : "";
            snprintf(ibuf, sizeof(ibuf), ",\"selected_idx\":%d,\"selected_label\":", info.selected_idx);
            ig_str_buf_append_cstr(resp, ibuf);
            wb_json_escape(resp, sel_lbl);
            snprintf(ibuf, sizeof(ibuf), ",\"picked_idx\":%d,\"picked_label\":", info.picked_idx);
            ig_str_buf_append_cstr(resp, ibuf);
            wb_json_escape(resp, pk_lbl);

            const char *ds = ((int32_t)i == act) ? wb->ab_diff_summary
                           : (info.selected_idx == 0 ? "Original" : "");
            ig_str_buf_append_cstr(resp, ",\"diff_summary\":");
            wb_json_escape(resp, ds);

            if ((int32_t)i == act) {
                snprintf(ibuf, sizeof(ibuf),
                         ",\"diff\":{\"modified\":%u,\"added\":%u,\"moved\":%u,\"text_diffs\":%u}",
                         wb->ab_diff_modified, wb->ab_diff_added, wb->ab_diff_moved, wb->ab_text_diff_count);
                ig_str_buf_append_cstr(resp, ibuf);
            }

            ig_str_buf_append_cstr(resp, ",\"options\":[");
            for (uint32_t oi = 0u; oi < info.option_count; oi++) {
                if (oi > 0u) ig_str_buf_append_cstr(resp, ",");
                uint32_t pins_n = wb_ab_count_option_pins(wb, info.id, (int32_t)oi);
                snprintf(ibuf, sizeof(ibuf), "{\"idx\":%u,\"label\":", oi);
                ig_str_buf_append_cstr(resp, ibuf);
                wb_json_escape(resp, info.options[oi]);
                ig_str_buf_append_cstr(resp, ",\"note\":");
                wb_json_escape(resp, info.option_notes[oi]);
                snprintf(ibuf, sizeof(ibuf), ",\"pin_count\":%u}", pins_n);
                ig_str_buf_append_cstr(resp, ibuf);
            }
            ig_str_buf_append_cstr(resp, "]}");
        }
        ig_str_buf_append_cstr(resp, "]}\n");
        return true;
    }

    if (strncmp(line, "ab-select ", 10) == 0) {
        const char *p = line + 10;
        while (*p && isspace((unsigned char)*p)) p++;
        char tok1[128] = "", tok2[64] = "";
        size_t t1 = 0u;
        while (*p && !isspace((unsigned char)*p) && t1 + 1u < sizeof(tok1)) tok1[t1++] = *p++;
        tok1[t1] = '\0';
        while (*p && isspace((unsigned char)*p)) p++;
        size_t t2 = 0u;
        while (*p && !isspace((unsigned char)*p) && t2 + 1u < sizeof(tok2)) tok2[t2++] = *p++;
        tok2[t2] = '\0';

        int32_t idx = wb_ab_resolve_id_or_idx(ctx, tok1);
        if (idx < 0) {
            ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"A/B item not found\"}\n");
            return true;
        }
        ig_ab_item_info_t info;
        (void)ig_ab_item_info(ctx, (uint32_t)idx, &info);
        int32_t opt_idx = -1;
        if (tok2[0]) {
            char *ep = NULL;
            long v = strtol(tok2, &ep, 10);
            if (!ep || ep == tok2 || *ep != '\0' || v < 0L || (uint32_t)v >= info.option_count) {
                ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"invalid option_idx\"}\n");
                return true;
            }
            opt_idx = (int32_t)v;
        }

        if (wb->ab_peeking) wb_ab_end_peek(wb);
        ig_ab_set_active_idx(ctx, idx);
        if (opt_idx >= 0) (void)ig_ab_set_option(ctx, (uint32_t)idx, opt_idx);
        (void)ig_ab_item_info(ctx, (uint32_t)idx, &info);

        wb->drawer_tab = 0;
        if (!ig_sig_is_null(wb->drawer_tab_sig)) ig_sig_set_i32(ctx, wb->drawer_tab_sig, 0);
        if (!wb->drawer_open) wb_comments_set_drawer_open(wb, true);
        if (info.route[0]) {
            char cur_r[128];
            wb_current_route(wb, cur_r, sizeof(cur_r));
            if (!wb_routes_equal(cur_r, info.route)) wb_navigate_to_route(wb, info.route);
        }
        wb_settle_now(wb);
        wb_ab_scroll_to_active(wb);
        wb_ab_compute_diff(wb);
        wb_comments_rebuild_pins(wb);
        wb_ab_update_review_pill(wb);
        wb_comments_rebuild_drawer(wb);
        wb_settle_now(wb);
        (void)wb_ab_save(wb);

        char head[192];
        snprintf(head, sizeof(head),
                 "{\"ok\":true,\"idx\":%d,\"id\":", idx);
        ig_str_buf_set_cstr(resp, head);
        wb_json_escape(resp, info.id);
        snprintf(head, sizeof(head), ",\"selected_idx\":%d,\"selected_label\":", info.selected_idx);
        ig_str_buf_append_cstr(resp, head);
        wb_json_escape(resp, info.options[info.selected_idx]);
        ig_str_buf_append_cstr(resp, ",\"diff_summary\":");
        wb_json_escape(resp, wb->ab_diff_summary);
        snprintf(head, sizeof(head),
                 ",\"modified\":%u,\"added\":%u,\"moved\":%u,\"text_diffs\":%u}\n",
                 wb->ab_diff_modified, wb->ab_diff_added, wb->ab_diff_moved, wb->ab_text_diff_count);
        ig_str_buf_append_cstr(resp, head);
        return true;
    }

    if (strncmp(line, "ab-pick ", 8) == 0) {
        const char *p = line + 8;
        while (*p && isspace((unsigned char)*p)) p++;
        char tok1[128] = "", tok2[64] = "";
        size_t t1 = 0u;
        while (*p && !isspace((unsigned char)*p) && t1 + 1u < sizeof(tok1)) tok1[t1++] = *p++;
        tok1[t1] = '\0';
        while (*p && isspace((unsigned char)*p)) p++;
        size_t t2 = 0u;
        while (*p && !isspace((unsigned char)*p) && t2 + 1u < sizeof(tok2)) tok2[t2++] = *p++;
        tok2[t2] = '\0';

        int32_t idx = wb_ab_resolve_id_or_idx(ctx, tok1);
        if (idx < 0) {
            ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"A/B item not found\"}\n");
            return true;
        }
        ig_ab_item_info_t info;
        (void)ig_ab_item_info(ctx, (uint32_t)idx, &info);
        int32_t opt_idx = info.selected_idx;
        if (tok2[0]) {
            char *ep = NULL;
            long v = strtol(tok2, &ep, 10);
            if (!ep || ep == tok2 || *ep != '\0' || v < 0L || (uint32_t)v >= info.option_count) {
                ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"invalid option_idx\"}\n");
                return true;
            }
            opt_idx = (int32_t)v;
        }
        if (wb->ab_peeking) wb_ab_end_peek(wb);
        (void)ig_ab_pick_option(ctx, (uint32_t)idx, opt_idx);
        (void)wb_ab_save(wb);
        (void)ig_ab_item_info(ctx, (uint32_t)idx, &info);
        wb_ab_update_review_pill(wb);
        if (wb->drawer_open && wb->drawer_tab == 0) wb_comments_rebuild_drawer(wb);
        wb_settle_now(wb);

        char head[160];
        snprintf(head, sizeof(head), "{\"ok\":true,\"idx\":%d,\"id\":", idx);
        ig_str_buf_set_cstr(resp, head);
        wb_json_escape(resp, info.id);
        snprintf(head, sizeof(head), ",\"picked_idx\":%d,\"picked_label\":", info.picked_idx);
        ig_str_buf_append_cstr(resp, head);
        wb_json_escape(resp, (info.picked_idx >= 0) ? info.options[info.picked_idx] : "");
        snprintf(head, sizeof(head), ",\"picked_count\":%u,\"count\":%u}\n",
                 wb_ab_count_picked(ctx), ig_ab_count(ctx));
        ig_str_buf_append_cstr(resp, head);
        return true;
    }

    if (strcmp(line, "ab-clear") == 0) {
        ig_ab_clear_picks(ctx);
        (void)wb_ab_save(wb);
        wb_ab_update_review_pill(wb);
        if (wb->drawer_open && wb->drawer_tab == 0) wb_comments_rebuild_drawer(wb);
        wb_settle_now(wb);
        char out[96];
        snprintf(out, sizeof(out), "{\"ok\":true,\"picked_count\":0,\"count\":%u}\n", ig_ab_count(ctx));
        ig_str_buf_set_cstr(resp, out);
        return true;
    }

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
        ig_str_buf_set_cstr(resp, head);
        wb_json_escape(resp, cur_r);
        ig_str_buf_append_cstr(resp, ",\"comments\":[");
        uint32_t written = 0u;
        for (uint32_t i = 0u; i < wb->comment_count; i++) {
            if (only_open && wb->comments[i].resolved) continue;
            if (written > 0u) ig_str_buf_append_cstr(resp, ",");
            wb_append_comment_json(resp, &wb->comments[i]);
            written++;
        }
        ig_str_buf_append_cstr(resp, "]}\n");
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
            ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"Usage: comment-add <x> <y> <text...>\"}\n");
            return true;
        }
        wb_settle_now(wb);
        /* Hit-test the hosted app underneath our comment overlay */
        bool had_ovl = ig_node_is_alive(ctx, wb->comment_overlay);
        if (had_ovl) ig_node_set_display(ctx, wb->comment_overlay, IG_DISPLAY_NONE);
        ig_node_t hit = ig_hit_test(ctx, wb->win, (float)x, (float)y, NULL);
        if (had_ovl) ig_node_set_display(ctx, wb->comment_overlay, IG_DISPLAY_FLEX);

        wb_comment_t meta;
        wb_capture_target_meta(wb, hit, (float)x, (float)y, &meta);
        wb_comment_t *added = wb_create_comment_from_meta(wb, &meta, note);
        wb_settle_now(wb);
        if (!added) {
            ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"failed to create comment\"}\n");
            return true;
        }
        char head[96];
        snprintf(head, sizeof(head), "{\"ok\":true,\"id\":%u,\"comment\":", added->id);
        ig_str_buf_set_cstr(resp, head);
        wb_append_comment_json(resp, added);
        ig_str_buf_append_cstr(resp, "}\n");
        return true;
    }

    if (strncmp(line, "comment-resolve ", 16) == 0) {
        const char *p = line + 16;
        char *ep = NULL;
        unsigned long id = strtoul(p, &ep, 10);
        if (!ep || ep == p || id == 0ul) {
            ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"Usage: comment-resolve <id> [reply...]\"}\n");
            return true;
        }
        wb_comment_t *c = wb_find_comment(wb, (uint32_t)id);
        if (!c) {
            ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"comment not found\"}\n");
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
        ig_str_buf_set_cstr(resp, head);
        wb_json_escape(resp, c->reply);
        ig_str_buf_append_cstr(resp, "}\n");
        return true;
    }

    if (strncmp(line, "comment-reopen ", 15) == 0) {
        const char *p = line + 15;
        char *ep = NULL;
        unsigned long id = strtoul(p, &ep, 10);
        if (!ep || ep == p || id == 0ul || !wb_find_comment(wb, (uint32_t)id)) {
            ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"comment not found\"}\n");
            return true;
        }
        wb_comment_toggle_resolve_by_id(wb, (uint32_t)id, false, NULL);
        wb_settle_now(wb);
        char out[128];
        snprintf(out, sizeof(out),
                 "{\"ok\":true,\"id\":%lu,\"resolved\":false,\"open_count\":%u}\n",
                 id, wb_count_open_comments(wb));
        ig_str_buf_set_cstr(resp, out);
        return true;
    }

    if (strncmp(line, "comment-delete ", 15) == 0) {
        const char *p = line + 15;
        char *ep = NULL;
        unsigned long id = strtoul(p, &ep, 10);
        if (!ep || ep == p || id == 0ul || !wb_comment_delete_by_id(wb, (uint32_t)id)) {
            ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"comment not found\"}\n");
            return true;
        }
        wb_settle_now(wb);
        char out[128];
        snprintf(out, sizeof(out),
                 "{\"ok\":true,\"id\":%lu,\"count\":%u,\"open_count\":%u}\n",
                 id, wb->comment_count, wb_count_open_comments(wb));
        ig_str_buf_set_cstr(resp, out);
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
        ig_str_buf_set_cstr(resp, "{\"ok\":true,\"count\":0,\"open_count\":0}\n");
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
        const char *st_title = (wb->mod && wb->mod->title) ? wb->mod->title
                             : (wb->shader_path[0] ? wb_path_base(wb->shader_path) : "");
        ig_str_buf_set_cstr(resp, "{\"ok\":true,\"module\":");
        wb_json_escape(resp, wb->so_path);
        ig_str_buf_append_cstr(resp, ",\"shader\":");
        wb_json_escape(resp, wb->shader_path);
        ig_str_buf_append_cstr(resp, ",\"watch\":");
        wb_json_escape(resp, first_watch);
        ig_str_buf_append_cstr(resp, ",\"title\":");
        wb_json_escape(resp, st_title);
        ig_str_buf_append_cstr(resp, ",\"ctl_sock\":");
        wb_json_escape(resp, wb->ctl_sock);
        char nums[224];
        snprintf(nums, sizeof(nums),
                 ",\"watch_count\":%u,\"idle_timers\":%u,\"reload_gen\":%u,\"last_reload_ms\":%.3f,\"has_error\":%s,\"error\":",
                 user_watches, ctx ? ig_timer_active_count(ctx) : 0u,
                 wb->reload_gen, wb->last_reload_ms, has_err ? "true" : "false");
        ig_str_buf_append_cstr(resp, nums);
        wb_json_escape(resp, has_err ? err : "");
        ig_str_buf_append_cstr(resp, "}\n");
        return true;
    }

    if (strcmp(line, "reload") == 0) {
        bool ok = true;
        if (wb->build_cmd[0]) ok = wb_run_build_cmd(wb);
        if (ok) ok = wb_reload_active(wb, true);
        if (ctx && !ig_win_is_null(wb->win)) {
            ig_frame_begin(ctx);
            ig_layout_solve(ctx, wb->win);
            ig_frame_end(ctx);
            if (ig_ab_count(ctx) > 0u) {
                wb_ab_compute_diff(wb);
                if (wb->drawer_open && wb->drawer_tab == 0) wb_comments_rebuild_drawer(wb);
                wb_settle_now(wb);
            }
        }
        const char *err = wb->build_err[0] ? wb->build_err : wb->last_err;
        const char *rl_title = (wb->mod && wb->mod->title) ? wb->mod->title
                             : (wb->shader_path[0] ? wb_path_base(wb->shader_path) : "");
        char head[128];
        snprintf(head, sizeof(head),
                 "{\"ok\":%s,\"reload_gen\":%u,\"last_reload_ms\":%.3f,\"title\":",
                 ok ? "true" : "false", wb->reload_gen, wb->last_reload_ms);
        ig_str_buf_set_cstr(resp, head);
        wb_json_escape(resp, rl_title);
        if (!ok) {
            ig_str_buf_append_cstr(resp, ",\"error\":");
            wb_json_escape(resp, (err && err[0]) ? err : "reload failed");
        }
        ig_str_buf_append_cstr(resp, "}\n");
        return true;
    }

    if (strcmp(line, "shaders") == 0) {
        uint32_t sh_n = ig_shader_count(ctx);
        char head[256];
        snprintf(head, sizeof(head),
                 "{\"ok\":true,\"count\":%u,\"isolated\":%s,\"isolated_shader\":",
                 sh_n, wb->sh_isolated ? "true" : "false");
        ig_str_buf_set_cstr(resp, head);
        wb_json_escape(resp, wb->sh_isolated ? wb->sh_isolated_name : "");
        snprintf(head, sizeof(head),
                 ",\"drs_enabled\":%s,\"drs_scale\":%.2f,\"shaders\":[",
                 (sh_n > 0u && ig_shader_render_scale(ctx) < 0.999f) ? "true" : "false",
                 (double)ig_shader_render_scale(ctx));
        ig_str_buf_append_cstr(resp, head);
        for (uint32_t i = 0u; i < sh_n; i++) {
            ig_shader_info_t info;
            if (!ig_shader_get_info(ctx, i, &info)) continue;
            if (i > 0u) ig_str_buf_append_cstr(resp, ",");
            snprintf(head, sizeof(head), "{\"idx\":%u,\"id\":%u,\"version\":%u,\"name\":",
                     i, info.id, info.version);
            ig_str_buf_append_cstr(resp, head);
            wb_json_escape(resp, info.name ? info.name : "");
            ig_str_buf_append_cstr(resp, ",\"source_path\":");
            wb_json_escape(resp, info.source_path ? info.source_path : "");
            snprintf(head, sizeof(head),
                     ",\"node_count\":%u,\"param_count\":%u,\"compile_ok\":%s,\"drs_scale\":%.2f,\"frame_time_us\":%u,\"has_spirv\":%s,\"has_wgsl\":%s,\"has_webgl2\":%s,\"last_error\":",
                     info.node_count, info.param_count,
                     info.compile_ok ? "true" : "false",
                     (double)info.drs_scale, info.frame_time_us,
                     info.has_spirv ? "true" : "false",
                     info.has_wgsl ? "true" : "false",
                     info.has_webgl2 ? "true" : "false");
            ig_str_buf_append_cstr(resp, head);
            wb_json_escape(resp, info.last_error ? info.last_error : "");
            ig_str_buf_append_cstr(resp, "}");
        }
        ig_str_buf_append_cstr(resp, "]}\n");
        return true;
    }

    if (strncmp(line, "shader-isolate ", 15) == 0) {
        const char *p = line + 15;
        while (*p && isspace((unsigned char)*p)) p++;
        char tok[128] = "";
        size_t tl = 0u;
        while (*p && !isspace((unsigned char)*p) && tl + 1u < sizeof(tok)) tok[tl++] = *p++;
        tok[tl] = '\0';

        if (!tok[0] || strcmp(tok, "off") == 0 || strcmp(tok, "none") == 0) {
            wb_shader_set_isolated(wb, -1);
            if (wb->drawer_open && wb->drawer_tab == 2) wb_comments_rebuild_drawer(wb);
            wb_settle_now(wb);
            ig_str_buf_set_cstr(resp, "{\"ok\":true,\"isolated\":false,\"shader\":\"\"}\n");
            return true;
        }
        int32_t sidx = wb_shader_resolve_token(ctx, tok);
        if (sidx < 0) {
            ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"shader not found\"}\n");
            return true;
        }
        wb->drawer_tab = 2;
        if (!wb->drawer_open) wb_comments_set_drawer_open(wb, true);
        wb_shader_set_isolated(wb, sidx);
        wb_comments_rebuild_drawer(wb);
        wb_settle_now(wb);
        ig_shader_info_t info;
        (void)ig_shader_get_info(ctx, (uint32_t)sidx, &info);
        char out[192];
        snprintf(out, sizeof(out), "{\"ok\":true,\"isolated\":true,\"idx\":%d,\"id\":%u,\"shader\":",
                 sidx, info.id);
        ig_str_buf_set_cstr(resp, out);
        wb_json_escape(resp, info.name ? info.name : "");
        ig_str_buf_append_cstr(resp, "}\n");
        return true;
    }

    if (strncmp(line, "shader-param ", 13) == 0) {
        const char *p = line + 13;
        while (*p && isspace((unsigned char)*p)) p++;
        char tok[128] = "";
        size_t tl = 0u;
        while (*p && !isspace((unsigned char)*p) && tl + 1u < sizeof(tok)) tok[tl++] = *p++;
        tok[tl] = '\0';
        char *ep1 = NULL, *ep2 = NULL;
        long pidx = strtol(p, &ep1, 10);
        double val = (ep1 && ep1 != p) ? strtod(ep1, &ep2) : 0.0;
        int32_t sidx = wb_shader_resolve_token(ctx, tok);
        if (sidx < 0 || !ep1 || ep1 == p || !ep2 || ep2 == ep1 || pidx < 0 || pidx >= (long)IG_SHADER_MAX_PARAMS) {
            ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"Usage: shader-param <id|name> <param_idx> <value>\"}\n");
            return true;
        }
        ig_shader_info_t info;
        (void)ig_shader_get_info(ctx, (uint32_t)sidx, &info);
        float params[IG_SHADER_MAX_PARAMS];
        memset(params, 0, sizeof(params));
        uint32_t cnt = info.param_count;
        if (cnt > 0u) memcpy(params, info.params, (size_t)cnt * sizeof(float));
        params[pidx] = (float)val;
        if ((uint32_t)pidx + 1u > cnt) cnt = (uint32_t)pidx + 1u;
        wb_shader_apply_params_to_nodes(wb, info.handle, params, cnt);
        if (sidx == wb->sh_selected_idx && pidx < 8L && !ig_sig_is_null(wb->sh_param_sigs[pidx])) {
            wb->sh_syncing_ui = true;
            ig_sig_set_f32(ctx, wb->sh_param_sigs[pidx], (float)val);
            wb->sh_syncing_ui = false;
        }
        wb_settle_now(wb);
        char out[160];
        snprintf(out, sizeof(out), "{\"ok\":true,\"idx\":%d,\"param_idx\":%ld,\"value\":%.4f}\n",
                 sidx, pidx, val);
        ig_str_buf_set_cstr(resp, out);
        return true;
    }

    if (strncmp(line, "shader-drs ", 11) == 0) {
        const char *p = line + 11;
        while (*p && isspace((unsigned char)*p)) p++;
        if (strcmp(p, "on") == 0) {
            ig_shader_set_dynamic_scale(ctx, true, 60.0f, 0.50f);
        } else if (strcmp(p, "off") == 0) {
            ig_shader_set_dynamic_scale(ctx, false, 60.0f, 0.50f);
        } else {
            char *ep = NULL;
            double sc = strtod(p, &ep);
            if (!ep || ep == p) {
                ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"Usage: shader-drs <on|off|0.25..1.0>\"}\n");
                return true;
            }
            ig_shader_set_render_scale(ctx, (float)sc);
        }
        if (wb->drawer_open && wb->drawer_tab == 2) wb_comments_rebuild_drawer(wb);
        wb_settle_now(wb);
        char out[128];
        snprintf(out, sizeof(out), "{\"ok\":true,\"drs_scale\":%.2f}\n", (double)ig_shader_render_scale(ctx));
        ig_str_buf_set_cstr(resp, out);
        return true;
    }

    return false;
}

static void wb_on_route(ig_ctx_t *ctx, const char *hash, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb) return;
    if (wb->mod && wb->mod->on_route) {
        wb->mod->on_route(ctx, hash, wb->mod_state);
    }
    if (hash) wb_normalize_route(hash, wb->last_route, sizeof(wb->last_route));
    wb->tree_change_gen++;
    wb->pins_need_sync_frames = 2u;
    if (!wb->in_layout_cb && wb->ctx && !ig_win_is_null(wb->win)) {
        ig_frame_begin(wb->ctx);
        ig_layout_solve(wb->ctx, wb->win);
        ig_frame_end(wb->ctx);
    }
    wb_comments_sync_route(wb, true);
    wb_schedule_pin_sync(wb, true, true, 0u);
    if (ig_ab_count(wb->ctx) > 0u) {
        wb->ab_base_valid = false;
        wb_ab_schedule_sync(wb, true, false, wb->drawer_open && wb->drawer_tab == 0);
    }
    if (!wb->shader_path[0] && ig_shader_count(wb->ctx) != wb->shaders_last_count) {
        wb_shaders_update_pill(wb);
        if (wb->drawer_open && wb->drawer_tab == 2) wb_comments_rebuild_drawer(wb);
    }
}

static bool wb_tick(ig_ctx_t *ctx, float dt_sec, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb) return false;
    if (!wb->sig_reinstalled) {
        wb->sig_reinstalled = true;
        wb_install_sig_handlers(NULL, NULL);
    }
    if (g_wb_quit) {
        if (wb->be) wb->be->running = false;
        return false;
    }
    bool wants = false;
    if (wb->mod && wb->mod->on_tick) {
        wants = wb->mod->on_tick(ctx, dt_sec, wb->mod_state);
    }
    if (!wb->shader_path[0]) {
        uint32_t sh_n = ig_shader_count(ctx);
        if (sh_n != wb->shaders_last_count) {
            wb_shaders_update_pill(wb);
            if (wb->drawer_open && wb->drawer_tab == 2) wb_comments_rebuild_drawer(wb);
        }
        if (sh_n > 0u && dt_sec > 0.00001f && dt_sec < 0.25f) {
            uint32_t us = (uint32_t)(dt_sec * 1e6f + 0.5f);
            for (uint32_t si = 0u; si < sh_n; si++) {
                ig_shader_info_t sinfo;
                if (ig_shader_get_info(ctx, si, &sinfo) && sinfo.node_count > 0u) {
                    ig_shader_set_frame_time_us(ctx, sinfo.handle, us);
                }
            }
        }
    }
    if (wb->diff_outline_count > 0u) {
        wb_ab_position_diff_outlines(wb);
    }
    if (wb->comment_count > 0u) {
        char cur[128];
        wb_current_route(wb, cur, sizeof(cur));
        bool route_changed = (strcmp(cur, wb->last_route) != 0);
        if (route_changed || wb->pins_need_sync_frames > 0u) {
            if (wb->pins_need_sync_frames > 0u) wb->pins_need_sync_frames--;
            wb->tree_change_gen++;
            if (!wb->in_layout_cb && ctx && !ig_win_is_null(wb->win)) {
                /* Settle newly mounted route/tab subtrees before resolving anchor rects */
                ig_layout_solve(ctx, wb->win);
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
    wb.sig_pipe[0]     = -1;
    wb.sig_pipe[1]     = -1;
    wb.next_comment_id = 1u;
    snprintf(wb.comments_file, sizeof(wb.comments_file), ".igni-comments.json");
    snprintf(wb.ab_file, sizeof(wb.ab_file), ".igni-ab.json");

    char *extra_argv[128];
    int eff_argc = 0;
    bool live_shorthand = false;
    for (int i = 0; i < argc && eff_argc < 124; i++) {
        extra_argv[eff_argc++] = argv[i];
    }

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--module") == 0 && i + 1 < argc) {
            snprintf(wb.so_path, sizeof(wb.so_path), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--shader") == 0) {
            if (i + 1 >= argc || !argv[i + 1][0] || argv[i + 1][0] == '-') {
                fprintf(stderr, "igni workbench: --shader requires a <path.frag> argument\n");
                return 2;
            }
            snprintf(wb.shader_path, sizeof(wb.shader_path), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--watch") == 0 && i + 1 < argc) {
            wb_add_watch_entry(&wb, argv[++i], false, false);
        } else if (strcmp(argv[i], "--build-cmd") == 0 && i + 1 < argc) {
            snprintf(wb.build_cmd, sizeof(wb.build_cmd), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--ctl-sock") == 0 && i + 1 < argc) {
            snprintf(wb.ctl_sock, sizeof(wb.ctl_sock), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--comments-file") == 0 && i + 1 < argc) {
            snprintf(wb.comments_file, sizeof(wb.comments_file), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--ab-file") == 0 && i + 1 < argc) {
            snprintf(wb.ab_file, sizeof(wb.ab_file), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--live") == 0) {
            live_shorthand = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: igni workbench (--module <path.so> | --shader <path.frag>) [--watch <file_or_dir> ... --build-cmd \"<cmd>\"]\n"
                   "       [--comments-file PATH] [--ab-file PATH] [--ctl-sock PATH | --live] [--headless]\n"
                   "       [--size WxH] [--font-size N] [--dark|--light]\n"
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
                   "  reload                            Rebuild (if --build-cmd set) and hot-reload .so or shader in-place\n"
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
        }
    }
    if (!wb.so_path[0] && !wb.shader_path[0]) {
        fprintf(stderr, "igni workbench: --module <path.so> or --shader <path.frag> is required\n");
        return 2;
    }
    if (wb.so_path[0] && wb.shader_path[0]) {
        fprintf(stderr, "igni workbench: --module and --shader are mutually exclusive\n");
        return 2;
    }
    if (wb.shader_path[0] && access(wb.shader_path, R_OK) != 0) {
        fprintf(stderr, "igni workbench: shader file not readable: %s\n", wb.shader_path);
        return 2;
    }
    if (live_shorthand && !wb.ctl_sock[0] && eff_argc + 2 < 128) {
        snprintf(wb.ctl_sock, sizeof(wb.ctl_sock), "/tmp/igni-workbench.sock");
        extra_argv[eff_argc++] = "--ctl-sock";
        extra_argv[eff_argc++] = wb.ctl_sock;
    }
    extra_argv[eff_argc] = NULL;
    if (wb.ctl_sock[0]) {
        if (wb.shader_path[0]) {
            fprintf(stderr, "[igni workbench] live ctl socket: %s (shader: %s)\n",
                    wb.ctl_sock, wb.shader_path);
        } else {
            fprintf(stderr, "[igni workbench] live ctl socket: %s (module: %s)\n",
                    wb.ctl_sock, wb.so_path);
        }
    }

    ig_wl_app_desc_t desc = {
        .title            = wb.shader_path[0]
                              ? "Igni " IGNI_VERSION_TAG " — Live Shader Workbench"
                              : "Igni " IGNI_VERSION_TAG " — Hot-Reload Workbench",
        .app_id           = "igni-workbench",
        .default_w        = 960.0f,
        .default_h        = 680.0f,
        .on_mount         = wb_mount,
        .on_backend_ready = wb_on_backend_ready,
        .on_tick          = wb_tick,
        .on_route         = wb_on_route,
        .on_ctl_cmd       = wb_on_ctl_cmd,
        .ud               = &wb,
    };
    g_wb_quit       = 0;
    g_wb_sig_pipe_w = -1;
    if (pipe2(wb.sig_pipe, O_NONBLOCK | O_CLOEXEC) == 0) {
        g_wb_sig_pipe_w = wb.sig_pipe[1];
    } else {
        wb.sig_pipe[0] = -1;
        wb.sig_pipe[1] = -1;
    }
    struct sigaction old_int, old_term;
    wb_install_sig_handlers(&old_int, &old_term);

    int rc = ig_wl_app_run(&desc, eff_argc, extra_argv);

    g_wb_sig_pipe_w = -1;
    (void)sigaction(SIGINT, &old_int, NULL);
    (void)sigaction(SIGTERM, &old_term, NULL);
    if (wb.sig_pipe[0] >= 0) close(wb.sig_pipe[0]);
    if (wb.sig_pipe[1] >= 0) close(wb.sig_pipe[1]);
    if (wb.inotify_fd >= 0) close(wb.inotify_fd);
    if (wb.dl_handle) dlclose(wb.dl_handle);
    if (wb.loaded_copy[0]) unlink(wb.loaded_copy);
    if (wb.stage_dir[0]) (void)rmdir(wb.stage_dir);
    free(wb.comments);
    free(wb.pin_views);
    free(wb.ab_base_snap.nodes);
    free(wb.mod_state);
    return rc;
}
