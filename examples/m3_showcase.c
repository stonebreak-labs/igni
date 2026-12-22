/*
 * Igni — M3 Complete Component Library & Text Engine Showcase
 * Compiles from this single pure-C11 source to BOTH:
 *   1. Native Linux Wayland + Vulkan (`bin/igni-m3-showcase`)
 *   2. Freestanding WebAssembly WebGPU/WebGL2 (`site/igni_m3.wasm`)
 */

#include "m3_showcase_scene.h"

static m3_showcase_t g_m3;

#ifdef __wasm__

#include <igni/backends/wasm/ig_wasm.h>

static void wasm_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {
    m3_showcase_mount(ctx, win, (m3_showcase_t *)ud);
}

void ig_wasm_app_entry(void) {
    ig_wasm_app_t app = {
        .title    = "Igni " IGNI_VERSION_TAG " — M3 Showcase",
        .on_mount = wasm_mount,
        .on_tick  = m3_showcase_tick,
        .ud       = &g_m3,
    };
    ig_wasm_register_v1_app(&app);
}

#else

#include <igni/backends/wayland/ig_wayland.h>

static void native_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {
    m3_showcase_mount(ctx, win, (m3_showcase_t *)ud);
}

int main(int argc, char **argv) {
    ig_wl_app_desc_t desc = {
        .title     = "Igni " IGNI_VERSION_TAG " — M3 Component & Text Showcase",
        .app_id    = "igni-m3-showcase",
        .default_w = 1280.0f,
        .default_h = 760.0f,
        .on_mount  = native_mount,
        .on_tick   = m3_showcase_tick,
        .ud        = &g_m3,
    };
    return ig_wl_app_run(&desc, argc, argv);
}

#endif
