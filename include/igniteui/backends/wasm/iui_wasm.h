#ifndef IGNITE_UI_WASM_H
#define IGNITE_UI_WASM_H

#include "../../igniteui.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Ignite UI v1.0 — Freestanding WebAssembly (wasm32) Backend
 * Zero Emscripten overhead; compiles pure ISO C11 apps to a tiny .wasm binary
 * driving WebGPU (WGSL primary) + automatic WebGL2 (GLSL ES 3.00 fallback)
 * with 100% Full Post-FX & Vector parity against native Wayland+Vulkan.
 */

typedef struct {
    const char *title;
    void (*on_mount)(iui_ctx_t *ctx, iui_win_t primary_win, void *ud);
    void (*on_tick)(iui_ctx_t *ctx, float dt_sec, void *ud);
    void *ud;
} iui_wasm_app_t;

void iui_wasm_register_v1_app(const iui_wasm_app_t *app);

/* App defines this entry point when compiled for __wasm__ */
extern void iui_wasm_app_entry(void);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_WASM_H */
