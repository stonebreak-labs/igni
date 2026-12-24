#ifndef IGNI_WASM_H
#define IGNI_WASM_H

#include "../../igni.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Igni v1.0 — Freestanding WebAssembly (wasm32) Backend
 * Zero Emscripten overhead; compiles pure ISO C11 apps to a tiny .wasm binary
 * driving WebGPU (WGSL primary) + automatic WebGL2 (GLSL ES 3.00 fallback)
 * with 100% Full Post-FX & Vector parity against native Wayland+Vulkan.
 */

typedef struct {
    const char *title;
    void (*on_mount)(ig_ctx_t *ctx, ig_win_t primary_win, void *ud);
    bool (*on_tick)(ig_ctx_t *ctx, float dt_sec, void *ud);
    void (*on_hash_change)(ig_ctx_t *ctx, const char *hash, void *ud);
    void *ud;
} ig_wasm_app_t;

void        ig_wasm_register_v1_app(const ig_wasm_app_t *app);
void        ig_wasm_set_hash(const char *hash);
void        ig_wasm_set_title(const char *title);
const char *ig_wasm_initial_hash(void);
double      ig_wasm_now_ms_f64(void);

/* In-browser Studio C11 live compiler bridge (lazy-loaded cc.wasm Worker) */
typedef struct {
    uint32_t sandbox_ptr;
    uint32_t sandbox_size;
    uint32_t ctx_ptr;
    uint32_t preview_root_raw;
    uint32_t win_raw;
} ig_wasm_studio_info_t;

typedef struct {
    uint32_t (*on_prepare_remount)(void *ud);
    void     (*on_finish_remount)(int ok, float compile_ms, uint32_t wasm_bytes,
                                  const char *diag, void *ud);
    uint32_t (*get_preview_root_raw)(void *ud);
    void     *ud;
} ig_wasm_studio_hooks_t;

void ig_wasm_studio_register(const ig_wasm_studio_hooks_t *hooks);
void ig_wasm_studio_compile_run(const char *src, uint32_t len);

/* Optional on-demand Studio Freeform AI bridge (Ollama/llama.cpp fetch + WebGPU WebLLM) */
typedef void (*ig_wasm_studio_ai_cb_t)(uint32_t kind, uint32_t progress_pct,
                                      const char *text, uint32_t len, void *ud);
void ig_wasm_studio_ai_register(ig_wasm_studio_ai_cb_t cb, void *ud);
void ig_wasm_studio_ai_send(uint32_t op, const char *payload, uint32_t len);

/* App defines this entry point when compiled for __wasm__ */
extern void ig_wasm_app_entry(void);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_WASM_H */
