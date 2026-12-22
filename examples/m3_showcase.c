/*
 * Ignite UI — M3 Complete Component Library & Text Engine Showcase
 * Compiles from this single pure-C11 source to BOTH:
 *   1. Native Linux Wayland + Vulkan (`bin/ignite-m3-showcase`)
 *   2. Freestanding WebAssembly WebGPU/WebGL2 (`site/ignite_m3.wasm`)
 */

#include "m3_showcase_scene.h"

static m3_showcase_t g_m3;

#ifdef __wasm__

#include <igniteui/backends/wasm/iui_wasm.h>

static void wasm_mount(iui_ctx_t *ctx, iui_win_t win, void *ud) {
    m3_showcase_mount(ctx, win, (m3_showcase_t *)ud);
}

void iui_wasm_app_entry(void) {
    iui_wasm_app_t app = {
        .title    = "Ignite UI " IGNITE_UI_VERSION_TAG " — M3 Showcase",
        .on_mount = wasm_mount,
        .on_tick  = m3_showcase_tick,
        .ud       = &g_m3,
    };
    iui_wasm_register_v1_app(&app);
}

#else

#include <igniteui/backends/wayland/iui_wayland.h>

static void native_mount(iui_ctx_t *ctx, iui_win_t win, void *ud) {
    m3_showcase_mount(ctx, win, (m3_showcase_t *)ud);
}

int main(int argc, char **argv) {
    iui_wl_app_desc_t desc = {
        .title     = "Ignite UI " IGNITE_UI_VERSION_TAG " — M3 Component & Text Showcase",
        .app_id    = "ignite-m3-showcase",
        .default_w = 1280.0f,
        .default_h = 760.0f,
        .on_mount  = native_mount,
        .on_tick   = m3_showcase_tick,
        .ud        = &g_m3,
    };
    return iui_wl_app_run(&desc, argc, argv);
}

#endif
