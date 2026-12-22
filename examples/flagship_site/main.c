/*
 * Ignite UI — 100% Dogfooded Flagship Website, Component Wiki, Docs & Developer Studio
 *
 * Compiles from this single pure ISO C11 codebase to BOTH:
 *   1. Native Linux Wayland + Vulkan (`bin/ignite-ui-site`)
 *   2. Freestanding zero-Emscripten WebAssembly (`site/ignite_site.wasm`, WebGPU WGSL + WebGL2)
 */
#define _POSIX_C_SOURCE 200809L

#include "site_scene.h"

static site_app_t g_site_app;

#ifdef __wasm__

#include <igniteui/backends/wasm/iui_wasm.h>

static void wasm_mount(iui_ctx_t *ctx, iui_win_t win, void *ud) {
    site_app_mount(ctx, win, (site_app_t *)ud);
}

static void wasm_hash_change(iui_ctx_t *ctx, const char *hash, void *ud) {
    (void)ctx;
    site_apply_hash((site_app_t *)ud, hash);
}

void iui_wasm_app_entry(void) {
    iui_wasm_app_t app = {
        .title          = "Ignite UI " IGNITE_UI_VERSION_TAG " — Pure ISO C11 DOD Retained UI Framework",
        .on_mount       = wasm_mount,
        .on_tick        = site_app_tick,
        .on_hash_change = wasm_hash_change,
        .ud             = &g_site_app,
    };
    iui_wasm_register_v1_app(&app);
}

#else

#include <igniteui/backends/wayland/iui_wayland.h>

static void native_mount(iui_ctx_t *ctx, iui_win_t win, void *ud) {
    site_app_mount(ctx, win, (site_app_t *)ud);
}

static void native_route(iui_ctx_t *ctx, const char *hash, void *ud) {
    (void)ctx;
    site_apply_hash((site_app_t *)ud, hash);
}

int main(int argc, char **argv) {
    memset(&g_site_app, 0, sizeof(g_site_app));
    for (int i = 1; i + 1 < argc; i++) {
        if (strcmp(argv[i], "--route") == 0) {
            snprintf(g_site_app.initial_route, sizeof(g_site_app.initial_route), "%s", argv[i + 1]);
        }
    }

    iui_wl_app_desc_t desc = {
        .title     = "Ignite UI " IGNITE_UI_VERSION_TAG " — Pure ISO C11 DOD Retained UI Framework",
        .app_id    = "ignite-ui-site",
        .default_w = 1440.0f,
        .default_h = 900.0f,
        .on_mount  = native_mount,
        .on_tick   = site_app_tick,
        .on_route  = native_route,
        .ud        = &g_site_app,
    };
    return iui_wl_app_run(&desc, argc, argv);
}

#endif
