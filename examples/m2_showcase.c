/*
 * Igni — M2 Showcase
 * Compiles from this single pure-C11 file to BOTH:
 *   1. Native Linux Wayland + Vulkan (`bin/igni-m2-showcase`)
 *   2. Freestanding WebAssembly WebGPU/WebGL2 (`site/igni_m2.wasm`)
 */

#include "m2_showcase_scene.h"

static m2_showcase_t g_showcase;

#ifdef __wasm__

#include <igni/backends/wasm/ig_wasm.h>

static void wasm_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {
    m2_showcase_mount(ctx, win, (m2_showcase_t *)ud);
}

void ig_wasm_app_entry(void) {
    ig_wasm_app_t app = {
        .title    = "Igni " IGNI_VERSION_TAG " — M2 Showcase",
        .on_mount = wasm_mount,
        .on_tick  = m2_showcase_tick,
        .ud       = &g_showcase,
    };
    ig_wasm_register_v1_app(&app);
}

#else

#include <igni/backends/wayland/ig_wayland.h>

static void native_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {
    m2_showcase_mount(ctx, win, (m2_showcase_t *)ud);
}

int main(int argc, char **argv) {
    ig_wl_app_desc_t desc = {
        .title     = "Igni " IGNI_VERSION_TAG " — M2 Post-FX & Vector Showcase",
        .app_id    = "igni-m2-showcase",
        .default_w = 1200.0f,
        .default_h = 760.0f,
        .on_mount  = native_mount,
        .on_tick   = m2_showcase_tick,
        .ud        = &g_showcase,
    };
    return ig_wl_app_run(&desc, argc, argv);
}

#endif
