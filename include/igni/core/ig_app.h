#ifndef IGNI_APP_H
#define IGNI_APP_H

#include "ig_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Unified Cross-Platform App Entry (Pure ISO C11) ====================
 * Write ONE main() with zero #ifdef __wasm__ boilerplate.
 * Implemented by the active platform backend (Wayland+Vulkan or Freestanding WASM).
 *
 * Lifetime note: On WebAssembly, ig_app_run() registers callbacks and returns to the
 * browser event loop. Prefer allocating per-window app state via ig_scope_alloc() inside
 * on_mount() (or passing static/heap storage in `ud`) rather than stack variables in main().
 */

typedef struct {
    const char *title;
    const char *app_id;
    float       default_w;
    float       default_h;
    void      (*on_mount)(ig_ctx_t *ctx, ig_win_t win, void *ud);
    bool      (*on_tick)(ig_ctx_t *ctx, float dt_sec, void *ud);
    void      (*on_route)(ig_ctx_t *ctx, const char *hash, void *ud);
    void       *ud;
    uint8_t     decoration; /* ig_win_decoration_t: 0 = AUTO, 1 = SSD, 2 = CSD, 3 = FRAMELESS */
} ig_app_desc_t;

int ig_app_run(const ig_app_desc_t *desc, int argc, char **argv);

/* ==================== Reactive Route History Stack (Pure ISO C11) ====================
 * Capped 64-entry navigation history stack with reactive can_back / can_forward signals,
 * consecutive-route deduplication, forward truncation on push-after-back, and oldest-entry
 * eviction at capacity. Works identically across Native Desktop and WebAssembly.
 */
#define IG_HISTORY_MAX_ENTRIES 64u

typedef struct {
    char     *entries[IG_HISTORY_MAX_ENTRIES];
    uint32_t  count;
    int32_t   cursor;         /* -1 when empty, else [0 .. count-1] */
    ig_sig_t can_back_sig;   /* bool signal: cursor > 0 */
    ig_sig_t can_forward_sig;/* bool signal: cursor >= 0 && cursor + 1 < count */
} ig_history_t;

void        ig_history_init(ig_ctx_t *ctx, ig_history_t *h);
void        ig_history_free(ig_ctx_t *ctx, ig_history_t *h);
void        ig_history_push(ig_ctx_t *ctx, ig_history_t *h, const char *route);
const char *ig_history_back(ig_ctx_t *ctx, ig_history_t *h);
const char *ig_history_forward(ig_ctx_t *ctx, ig_history_t *h);
const char *ig_history_current(const ig_history_t *h);
bool        ig_history_can_back(const ig_history_t *h);
bool        ig_history_can_forward(const ig_history_t *h);
uint32_t    ig_history_count(const ig_history_t *h);

/* Built-in context-owned route history stack (lazily initialized, auto-freed on ctx destroy) */
ig_history_t *ig_ctx_history(ig_ctx_t *ctx);
void           ig_ctx_history_push(ig_ctx_t *ctx, const char *route);
const char    *ig_ctx_history_back(ig_ctx_t *ctx);
const char    *ig_ctx_history_forward(ig_ctx_t *ctx);
const char    *ig_ctx_history_current(const ig_ctx_t *ctx);
ig_sig_t      ig_ctx_history_can_back_sig(ig_ctx_t *ctx);
ig_sig_t      ig_ctx_history_can_forward_sig(ig_ctx_t *ctx);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_APP_H */
