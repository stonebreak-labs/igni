/*
 * Ignite UI v1.0 — M2 Flagship Showcase
 * Compiles from this single pure-C11 file to BOTH:
 *   1. Native Linux Wayland + Vulkan (`bin/ignite-m2-showcase`)
 *   2. Freestanding WebAssembly WebGPU/WebGL2 (`site/ignite_m2.wasm`)
 */

#include "m2_showcase_scene.h"

static m2_showcase_t g_showcase;

#ifdef __wasm__

#include <igniteui/backends/wasm/iui_wasm.h>

static void wasm_mount(iui_ctx_t *ctx, iui_win_t win, void *ud) {
    m2_showcase_mount(ctx, win, (m2_showcase_t *)ud);
}

void iui_wasm_app_entry(void) {
    iui_wasm_app_t app = {
        .title    = "Ignite UI v1.0 — M2 Showcase",
        .on_mount = wasm_mount,
        .on_tick  = m2_showcase_tick,
        .ud       = &g_showcase,
    };
    iui_wasm_register_v1_app(&app);
}

#else

#include <igniteui/backends/wayland/iui_wayland.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    const char *shot_path = NULL;
    bool start_light = false;
    float dpi = 1.0f;
    float win_w = 1200.0f, win_h = 760.0f;
    for (int i = 1; i < argc; i++) {
        if ((strcmp(argv[i], "--screenshot") == 0 || strcmp(argv[i], "--render-png") == 0) && i + 1 < argc) {
            shot_path = argv[++i];
        } else if (strcmp(argv[i], "--light") == 0) start_light = true;
        else if (strcmp(argv[i], "--dpi") == 0 && i + 1 < argc) dpi = (float)atof(argv[++i]);
        else if (strcmp(argv[i], "--size") == 0 && i + 1 < argc) {
            int sw = 0, sh = 0;
            if (sscanf(argv[++i], "%dx%d", &sw, &sh) == 2 && sw >= 100 && sh >= 100) {
                win_w = (float)sw; win_h = (float)sh;
            }
        }
    }

    iui_ctx_t *ctx = iui_ctx_create();
    if (!ctx) return 1;

    iui_wl_backend_t be;
    if (!iui_wl_backend_init(&be, ctx, shot_path != NULL, "ignite-m2-showcase")) {
        fprintf(stderr, "Failed to initialize Ignite UI Wayland+Vulkan backend\n");
        iui_ctx_destroy(ctx);
        return 1;
    }
    if (start_light) iui_theme_set_dark(ctx, false);

    iui_win_t win = iui_win_create(ctx, "Ignite UI v1.0 — M2 Post-FX & Vector Showcase",
                                   win_w, win_h, dpi);
    m2_showcase_mount(ctx, win, &g_showcase);

    if (shot_path) {
        bool ok = iui_wl_backend_render_win(&be, win, true, shot_path, NULL);
        iui_wl_backend_destroy(&be);
        iui_ctx_destroy(ctx);
        return ok ? 0 : 1;
    }

    be.on_tick = m2_showcase_tick;
    be.on_tick_ud = &g_showcase;
    iui_wl_backend_run(&be, win);

    iui_wl_backend_destroy(&be);
    iui_ctx_destroy(ctx);
    return 0;
}

#endif
