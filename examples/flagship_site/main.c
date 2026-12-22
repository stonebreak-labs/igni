/*
 * Igni — 100% Dogfooded Flagship Website, Component Wiki, Docs & Developer Studio
 *
 * Compiles from this single pure ISO C11 codebase to BOTH:
 *   1. Native Linux Wayland + Vulkan (`bin/igni-site`)
 *   2. Freestanding zero-Emscripten WebAssembly (`site/igni_site.wasm`, WebGPU WGSL + WebGL2)
 */
#define _POSIX_C_SOURCE 200809L

#include "site_scene.h"

static site_app_t g_site_app;

#ifdef __wasm__

#include <igni/backends/wasm/ig_wasm.h>

static void wasm_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {
    site_app_mount(ctx, win, (site_app_t *)ud);
}

static void wasm_hash_change(ig_ctx_t *ctx, const char *hash, void *ud) {
    (void)ctx;
    site_apply_hash((site_app_t *)ud, hash);
}

void ig_wasm_app_entry(void) {
    ig_wasm_app_t app = {
        .title          = "Igni " IGNI_VERSION_TAG " — Pure ISO C11 DOD Retained UI Framework",
        .on_mount       = wasm_mount,
        .on_tick        = site_app_tick,
        .on_hash_change = wasm_hash_change,
        .ud             = &g_site_app,
    };
    ig_wasm_register_v1_app(&app);
}

#else

#include <igni/backends/wayland/ig_wayland.h>

static void native_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {
    site_app_mount(ctx, win, (site_app_t *)ud);
}

static void native_route(ig_ctx_t *ctx, const char *hash, void *ud) {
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

    ig_wl_app_desc_t desc = {
        .title     = "Igni " IGNI_VERSION_TAG " — Pure ISO C11 DOD Retained UI Framework",
        .app_id    = "igni-site",
        .default_w = 1440.0f,
        .default_h = 900.0f,
        .on_mount  = native_mount,
        .on_tick   = site_app_tick,
        .on_route  = native_route,
        .ud        = &g_site_app,
    };
    return ig_wl_app_run(&desc, argc, argv);
}

#endif
