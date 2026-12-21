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

/* ==================== Reactive Route History Stack (Pure ISO C11) ====================
 * Capped 64-entry navigation history stack with reactive can_back / can_forward signals,
 * consecutive-route deduplication, forward truncation on push-after-back, and oldest-entry
 * eviction at capacity. Works identically across Native Desktop and WebAssembly.
 */
#define IUI_HISTORY_MAX_ENTRIES 64u

typedef struct {
    char     *entries[IUI_HISTORY_MAX_ENTRIES];
    uint32_t  count;
    int32_t   cursor;         /* -1 when empty, else [0 .. count-1] */
    iui_sig_t can_back_sig;   /* bool signal: cursor > 0 */
    iui_sig_t can_forward_sig;/* bool signal: cursor >= 0 && cursor + 1 < count */
} iui_history_t;

void        iui_history_init(iui_ctx_t *ctx, iui_history_t *h);
void        iui_history_free(iui_ctx_t *ctx, iui_history_t *h);
void        iui_history_push(iui_ctx_t *ctx, iui_history_t *h, const char *route);
const char *iui_history_back(iui_ctx_t *ctx, iui_history_t *h);
const char *iui_history_forward(iui_ctx_t *ctx, iui_history_t *h);
const char *iui_history_current(const iui_history_t *h);
bool        iui_history_can_back(const iui_history_t *h);
bool        iui_history_can_forward(const iui_history_t *h);
uint32_t    iui_history_count(const iui_history_t *h);

/* Built-in context-owned route history stack (lazily initialized, auto-freed on ctx destroy) */
iui_history_t *iui_ctx_history(iui_ctx_t *ctx);
void           iui_ctx_history_push(iui_ctx_t *ctx, const char *route);
const char    *iui_ctx_history_back(iui_ctx_t *ctx);
const char    *iui_ctx_history_forward(iui_ctx_t *ctx);
const char    *iui_ctx_history_current(const iui_ctx_t *ctx);
iui_sig_t      iui_ctx_history_can_back_sig(iui_ctx_t *ctx);
iui_sig_t      iui_ctx_history_can_forward_sig(iui_ctx_t *ctx);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_APP_H */
