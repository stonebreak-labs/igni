#define _GNU_SOURCE
#include <igniteui/igniteui.h>
#include <igniteui/core/iui_workbench.h>
#include <igniteui/backends/wayland/iui_wayland.h>

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/*
 * bin/ignite-ui-workbench — Ignite UI v1.0 Sub-Second .so Hot-Reload Host
 *
 * Usage:
 *   ignite-ui-workbench --module build/demo_mod.so [--ctl-sock /tmp/wb.sock]
 *                       [--headless] [--size WxH] [--font-size N] [--dark|--light]
 *                       [--audit-json] [--dump-tree] [--render-png PATH]
 */

typedef struct {
    char                          so_path[512];
    char                          loaded_copy[512];
    void                         *dl_handle;
    const iui_workbench_module_t *mod;
    void                         *mod_state;
    uint32_t                      mod_state_size;
    struct timespec               last_mtime;
    uint32_t                      reload_gen;
    double                        last_reload_ms;
    char                          last_err[256];

    iui_ctx_t                    *ctx;
    iui_win_t                     win;
    iui_node_t                    stage_node;
    iui_scope_t                   mod_scope;
    iui_sig_t                     status_sig;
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

static void wb_update_status(wb_host_t *wb) {
    char buf[256];
    if (wb->last_err[0]) {
        snprintf(buf, sizeof(buf), "ERR: %.200s", wb->last_err);
    } else {
        snprintf(buf, sizeof(buf), "%s  |  Gen #%u (%.2f ms)",
                 (wb->mod && wb->mod->title) ? wb->mod->title : "Workbench",
                 wb->reload_gen, wb->last_reload_ms);
    }
    iui_sig_set_str(wb->ctx, wb->status_sig, buf);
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

    /* Dispose old module's owned reactive scope cleanly BEFORE unloading old .so */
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

    wb_update_status(wb);
    return true;
}

static void wb_poll_timer(iui_ctx_t *ctx, void *ud) {
    (void)ctx;
    wb_host_t *wb = (wb_host_t *)ud;
    if (!wb || !wb->so_path[0]) return;
    struct stat st;
    if (stat(wb->so_path, &st) == 0 && st.st_size >= 1024) {
        if (!wb->mod ||
            st.st_mtim.tv_sec  != wb->last_mtime.tv_sec ||
            st.st_mtim.tv_nsec != wb->last_mtime.tv_nsec) {
            (void)wb_load_module(wb, wb->mod != NULL);
        }
    }
}

static void wb_on_reload_btn(iui_ev_t *ev, void *ud) {
    (void)ev;
    (void)wb_load_module((wb_host_t *)ud, true);
}

static void wb_on_theme_btn(iui_ev_t *ev, void *ud) {
    (void)ud;
    iui_theme_toggle(ev->ctx);
}

static void wb_on_insp_btn(iui_ev_t *ev, void *ud) {
    (void)ev;
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb->inspector) iui_inspector_toggle(wb->inspector);
}

static void wb_on_key_cap(iui_ev_t *ev, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    uint32_t ch = (ev->key >= IUI_KEY_CHAR) ? (ev->key - IUI_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';
    if ((ev->mods & IUI_MOD_CTRL) != 0u && ch == 'r') {
        (void)wb_load_module(wb, true);
        ev->prevent_default = true;
    }
}

static void wb_mount(iui_ctx_t *ctx, iui_win_t win, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    wb->ctx        = ctx;
    wb->win        = win;
    wb->status_sig = iui_sig_str(ctx, "Loading module...");
    wb->inspector  = iui_inspector_create(ctx, win);

    iui_node_t root = iui_win_root(ctx, win);
    IUI_MOUNT(ctx, root) {
        IUI_BOX(&(iui_box_t){
            .layout = { .fill = true, .dir = IUI_DIR_COL },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Ignite UI Workbench",
        }) {
            /* Top Workbench Toolbar */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .wrap = true, .align_x = IUI_SPACE_BETWEEN,
                            .align_y = IUI_CENTER, .gap = iui_rem(0.5f),
                            .pad = iui_pad_xy_rem(0.85f, 0.45f), .w = iui_pct(100.0f) },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE, .border_w = 1.0f },
                .role   = IUI_A11Y_ROLE_TOOLBAR, .a11y_label = "Workbench toolbar",
            }) {
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.5f), .align_y = IUI_CENTER }) {
                    IUI_BADGE(&(iui_badge_t){ .text = "WORKBENCH", .tone = IUI_TONE_ACCENT });
                    IUI_TEXT_BIND(wb->status_sig, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY });
                }
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.4f), .wrap = true }) {
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Reload", .icon = IUI_ICON_ZAP, .variant = IUI_BTN_SOLID,
                        .on_click = wb_on_reload_btn, .ud = wb,
                    });
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Inspector", .icon = IUI_ICON_EYE, .variant = IUI_BTN_SURFACE,
                        .on_click = wb_on_insp_btn, .ud = wb,
                    });
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Theme", .icon = IUI_ICON_SUN_MOON, .variant = IUI_BTN_GHOST,
                        .on_click = wb_on_theme_btn,
                    });
                }
            }

            /* Module Mount Stage */
            wb->stage_node = iui_build_box(ctx, &(iui_box_t){
                .layout = { .fill = true, .dir = IUI_DIR_COL },
                .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
            });
        }
    }

    iui_node_on(ctx, root, IUI_EV_KEY_DOWN, true, wb_on_key_cap, wb);
    (void)wb_load_module(wb, false);
    (void)iui_timer_every(ctx, 200u, wb_poll_timer, wb);
}

static bool wb_tick(iui_ctx_t *ctx, float dt_sec, void *ud) {
    wb_host_t *wb = (wb_host_t *)ud;
    if (wb && wb->mod && wb->mod->on_tick) {
        return wb->mod->on_tick(ctx, dt_sec, wb->mod_state);
    }
    return false;
}

int main(int argc, char **argv) {
    wb_host_t wb;
    memset(&wb, 0, sizeof(wb));

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--module") == 0 && i + 1 < argc) {
            snprintf(wb.so_path, sizeof(wb.so_path), "%s", argv[++i]);
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: ignite-ui-workbench --module <path.so> [--ctl-sock PATH] "
                   "[--headless] [--size WxH] [--font-size N] [--dark|--light]\n");
            return 0;
        }
    }
    if (!wb.so_path[0]) {
        fprintf(stderr, "ignite-ui-workbench: --module <path.so> is required\n");
        return 2;
    }

    iui_wl_app_desc_t desc = {
        .title     = "Ignite UI v1.0 — Hot-Reload Workbench",
        .app_id    = "ignite-ui-workbench",
        .default_w = 960.0f,
        .default_h = 680.0f,
        .on_mount  = wb_mount,
        .on_tick   = wb_tick,
        .ud        = &wb,
    };
    int rc = iui_wl_app_run(&desc, argc, argv);

    if (wb.dl_handle) dlclose(wb.dl_handle);
    if (wb.loaded_copy[0]) unlink(wb.loaded_copy);
    free(wb.mod_state);
    return rc;
}
