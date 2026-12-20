#ifndef IGNITE_UI_ASYNC_H
#define IGNITE_UI_ASYNC_H

#include "iui_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*iui_timer_fn)(iui_ctx_t *ctx, void *ud);
typedef void (*iui_async_fn)(iui_ctx_t *ctx, void *payload, void *ud);
typedef void (*iui_wake_fn)(void *ud);
typedef void (*iui_lock_fn)(void *ud);

/* Configure optional thread-safety mutex hooks and backend event-loop wake callback */
void iui_async_set_hooks(iui_ctx_t *ctx, iui_wake_fn wake_fn, void *wake_ud,
                         iui_lock_fn lock_fn, iui_lock_fn unlock_fn, void *lock_ud);

/* Scope-owned timers (auto-cancelled when owning scope is disposed!) */
iui_timer_t iui_timer_after(iui_ctx_t *ctx, uint64_t delay_ms, iui_timer_fn fn, void *ud);
iui_timer_t iui_timer_every(iui_ctx_t *ctx, uint64_t interval_ms, iui_timer_fn fn, void *ud);
void        iui_timer_cancel(iui_ctx_t *ctx, iui_timer_t timer);
bool        iui_timer_is_alive(const iui_ctx_t *ctx, iui_timer_t timer);
uint32_t    iui_timer_active_count(const iui_ctx_t *ctx);

/* Advance timer clock to `now_ms`, firing due timers inside an IUI_BATCH.
 * Returns timestamp (ms) of next scheduled timer, or UINT64_MAX if none active (0% CPU idle).
 */
uint64_t    iui_timers_tick(iui_ctx_t *ctx, uint64_t now_ms);
uint64_t    iui_timers_next_wake_ms(const iui_ctx_t *ctx);

/* Thread-safe-friendly async completion queue (background worker -> UI thread batch) */
bool        iui_async_post(iui_ctx_t *ctx, iui_async_fn fn, void *payload, void *ud);
uint32_t    iui_async_drain(iui_ctx_t *ctx);
uint32_t    iui_async_pending_count(const iui_ctx_t *ctx);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_ASYNC_H */
