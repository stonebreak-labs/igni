#define _GNU_SOURCE
#include <igniteui/igniteui.h>
#include <igniteui/core/iui_workbench.h>

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/*
 * bin/ignite-ui-workbench — Sub-Second .so Hot-Reload UI Prototype Host
 *
 * Usage:
 *   ignite-ui-workbench --module build/demo_mod.so [--ctl-sock /tmp/wb.sock]
 *                       [--headless] [--width W] [--height H] [--dark|--light]
 *
 * Watches the target .so mtime every frame (and on Ctrl+R), copies to a
 * unique temp path to bypass dlopen path caching, reloads the vtable in <1 ms,
 * and preserves the module's heap state intact as long as state_size matches.
 */

typedef struct {
    char                         so_path[512];
    char                         loaded_copy[512];
    void                        *dl_handle;
    const iui_workbench_module_t *mod;
    void                        *mod_state;
    uint32_t                     mod_state_size;
    struct timespec              last_mtime;
    uint32_t                     reload_gen;
    double                       last_stat_ms;
    double                       last_reload_ms;
    char                         last_err[256];
} wb_host_t;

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

static bool wb_load_module(wb_host_t *wb, iui_app_t *app, bool is_reload) {
    double t0 = iui_now_ms();
    struct stat st;
    if (stat(wb->so_path, &st) != 0 || st.st_size < 1024) {
        snprintf(wb->last_err, sizeof(wb->last_err), "Waiting for module %.200s", wb->so_path);
        return false;
    }

    char copy_path[512];
    snprintf(copy_path, sizeof(copy_path), "/tmp/iui_wb_%d_%u.so",
             (int)getpid(), wb->reload_gen + 1u);
    if (!copy_file_bytes(wb->so_path, copy_path)) {
        snprintf(wb->last_err, sizeof(wb->last_err), "Failed to stage %.200s", wb->so_path);
        return false;
    }

    void *h = dlopen(copy_path, RTLD_NOW | RTLD_LOCAL);
    if (!h) {
        snprintf(wb->last_err, sizeof(wb->last_err), "dlopen: %.180s", dlerror());
        unlink(copy_path);
        return false;
    }

    iui_workbench_entry_fn entry = NULL;
    *(void **)(&entry) = dlsym(h, "iui_workbench_entry");
    if (!entry) {
        snprintf(wb->last_err, sizeof(wb->last_err), "Missing symbol iui_workbench_entry");
        dlclose(h);
        unlink(copy_path);
        return false;
    }

    const iui_workbench_module_t *m = entry();
    if (!m || m->abi_version != IGNITE_UI_ABI_VERSION) {
        snprintf(wb->last_err, sizeof(wb->last_err), "ABI mismatch (got %u, want %u)",
                 m ? m->abi_version : 0u, IGNITE_UI_ABI_VERSION);
        dlclose(h);
        unlink(copy_path);
        return false;
    }

    /* Swap handles cleanly after new module is verified */
    if (wb->dl_handle) {
        dlclose(wb->dl_handle);
        if (wb->loaded_copy[0]) unlink(wb->loaded_copy);
    }
    wb->dl_handle = h;
    snprintf(wb->loaded_copy, sizeof(wb->loaded_copy), "%s", copy_path);
    wb->mod = m;
    wb->last_mtime = st.st_mtim;
    wb->reload_gen++;
    wb->last_reload_ms = iui_now_ms() - t0;
    wb->last_err[0] = '\0';

    bool fresh_state = false;
    if (m->state_size > 0u && m->state_size != wb->mod_state_size) {
        free(wb->mod_state);
        wb->mod_state = calloc(1, m->state_size);
        wb->mod_state_size = m->state_size;
        fresh_state = true;
    }

    if (fresh_state && m->on_init) {
        m->on_init(app, wb->mod_state);
    } else if (is_reload && m->on_reload) {
        m->on_reload(app, wb->mod_state, wb->reload_gen);
    } else if (!is_reload && m->on_init && m->state_size == 0u) {
        m->on_init(app, wb->mod_state);
    }

    if (is_reload) {
        char msg[128];
        snprintf(msg, sizeof(msg), "Hot-reloaded v%u (%.1f ms, state %s)",
                 wb->reload_gen, wb->last_reload_ms, fresh_state ? "reset" : "preserved");
        iui_app_toast(app, msg, 1800.0);
    }
    return true;
}

static void wb_check_hot_reload(wb_host_t *wb, iui_app_t *app) {
    double now = iui_now_ms();
    if (now - wb->last_stat_ms < 120.0) return;
    wb->last_stat_ms = now;
    struct stat st;
    if (stat(wb->so_path, &st) == 0) {
        if (st.st_mtim.tv_sec != wb->last_mtime.tv_sec ||
            st.st_mtim.tv_nsec != wb->last_mtime.tv_nsec) {
            wb_load_module(wb, app, true);
        }
    }
}

enum {
    WB_CMD_RELOAD    = 9001,
    WB_CMD_INSPECTOR = 9002,
    WB_CMD_THEME     = 9003,
};

static void wb_on_init(iui_app_t *app) {
    wb_host_t *wb = (wb_host_t *)app->desc.user_data;
    iui_palette_add_cmd(&app->palette, WB_CMD_RELOAD,    "Workbench", "Hot-Reload Module (.so)", "Ctrl+R", false);
    iui_palette_add_cmd(&app->palette, WB_CMD_INSPECTOR, "DevTools",  "Toggle Element Inspector", "Ctrl+Shift+I", false);
    iui_palette_add_cmd(&app->palette, WB_CMD_THEME,     "Theme",     "Toggle Dark / Light", "Ctrl+T", false);
    wb_load_module(wb, app, false);
}

static void wb_on_frame(iui_app_t *app, iui_ctx_t *ctx, float w, float h) {
    wb_host_t *wb = (wb_host_t *)app->desc.user_data;
    wb_check_hot_reload(wb, app);

    if (wb->mod && wb->mod->on_frame) {
        wb->mod->on_frame(app, ctx, wb->mod_state, w, h);
    } else {
        const iui_tokens_t *tok = ctx->tok;
        CLAY(CLAY_ID("WbEmptyRoot"), {
            .layout = {
                .sizing = { CLAY_SIZING_FIXED(w), CLAY_SIZING_FIXED(h) },
                .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER },
            },
            .backgroundColor = iui_clay_color(tok->surface_base),
        }) {
            iui_w_empty_state(ctx, CLAY_ID("WbErrEmpty"), &(iui_empty_opts_t){
                .title = "Ignite UI Workbench",
                .subtitle = wb->last_err[0] ? wb->last_err : "Pass --module <path.so> to launch hot-reload sandbox",
                .tone = IUI_TONE_WARNING,
            });
        }
    }
}

static bool wb_on_key(iui_app_t *app, const iui_key_event_t *ev) {
    wb_host_t *wb = (wb_host_t *)app->desc.user_data;
    if ((ev->mods & IUI_MOD_CTRL) && ev->key == IUI_KEY_R && !ev->is_repeat) {
        wb_load_module(wb, app, true);
        return true;
    }
    if ((ev->mods & IUI_MOD_CTRL) && ev->key == IUI_KEY_T && !ev->is_repeat) {
        iui_app_set_dark(app, !app->theme.is_dark);
        return true;
    }
    if (wb->mod && wb->mod->on_key) {
        return wb->mod->on_key(app, wb->mod_state, ev);
    }
    return false;
}

static void wb_on_palette(iui_app_t *app, uint32_t cmd) {
    wb_host_t *wb = (wb_host_t *)app->desc.user_data;
    if (cmd == WB_CMD_RELOAD) wb_load_module(wb, app, true);
    else if (cmd == WB_CMD_INSPECTOR) app->ui.inspector.enabled = !app->ui.inspector.enabled;
    else if (cmd == WB_CMD_THEME) iui_app_set_dark(app, !app->theme.is_dark);
    else if (wb->mod && wb->mod->on_palette_cmd) wb->mod->on_palette_cmd(app, wb->mod_state, cmd);
}

static void wb_on_destroy(iui_app_t *app) {
    wb_host_t *wb = (wb_host_t *)app->desc.user_data;
    if (wb->dl_handle) dlclose(wb->dl_handle);
    if (wb->loaded_copy[0]) unlink(wb->loaded_copy);
    free(wb->mod_state);
}

int main(int argc, char **argv) {
    wb_host_t wb;
    memset(&wb, 0, sizeof(wb));

    for (int i = 1; i < argc; i++) {
        if ((strcmp(argv[i], "--module") == 0 || strcmp(argv[i], "-m") == 0) && i + 1 < argc) {
            snprintf(wb.so_path, sizeof(wb.so_path), "%s", argv[++i]);
        }
    }
    if (!wb.so_path[0]) {
        fprintf(stderr, "Usage: %s --module <path.so> [--ctl-sock <path>] [--headless] [--width W] [--height H]\n", argv[0]);
        return 2;
    }

    iui_app_desc_t desc = {
        .title          = "Ignite UI — Live Workbench",
        .app_id         = "ignite-ui-workbench",
        .width          = 1024,
        .height         = 680,
        .user_data      = &wb,
        .on_init        = wb_on_init,
        .on_frame       = wb_on_frame,
        .on_key         = wb_on_key,
        .on_palette_cmd = wb_on_palette,
        .on_destroy     = wb_on_destroy,
    };
    return iui_app_run(&desc, argc, argv);
}
