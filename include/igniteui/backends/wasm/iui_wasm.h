#ifndef IGNITE_UI_WASM_H
#define IGNITE_UI_WASM_H

#include "../../core/iui_app.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Ignite UI — Freestanding WebAssembly (wasm32) Backend
 *
 * Compiles pure ISO C11 apps (via iui_app_desc_t) directly to a tiny zero-Emscripten
 * .wasm binary driving WebGPU (WGSL primary) with automatic WebGL2 (GLSL ES 3.00) fallback.
 */

/* App registers its iui_app_desc_t descriptor before WASM init */
void iui_wasm_register_app(void (*make_desc_fn)(iui_app_desc_t *out));

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_WASM_H */
