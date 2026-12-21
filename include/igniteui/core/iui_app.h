#ifndef IGNITE_UI_APP_H
#define IGNITE_UI_APP_H

#include "iui_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Unified Cross-Platform App Entry (Pure ISO C11) ====================
 * Write ONE main() with zero #ifdef __wasm__ boilerplate.
 * Implemented by the active platform backend (Wayland+Vulkan or Freestanding WASM).
 *
 * Lifetime note: On WebAssembly, iui_app_run() registers callbacks and returns to the
 * browser event loop. Prefer allocating per-window app state via iui_scope_alloc() inside
 * on_mount() (or passing static/heap storage in `ud`) rather than stack variables in main().
 */

typedef struct {
    const char *title;
    const char *app_id;
    float       default_w;
    float       default_h;
    void      (*on_mount)(iui_ctx_t *ctx, iui_win_t win, void *ud);
    bool      (*on_tick)(iui_ctx_t *ctx, float dt_sec, void *ud);
    void      (*on_route)(iui_ctx_t *ctx, const char *hash, void *ud);
    void       *ud;
} iui_app_desc_t;

int iui_app_run(const iui_app_desc_t *desc, int argc, char **argv);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_APP_H */
