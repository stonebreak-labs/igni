#ifndef IGNI_ASYNC_H
#define IGNI_ASYNC_H

#include "ig_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*ig_timer_fn)(ig_ctx_t *ctx, void *ud);
typedef void (*ig_async_fn)(ig_ctx_t *ctx, void *payload, void *ud);
typedef void (*ig_wake_fn)(void *ud);
typedef void (*ig_lock_fn)(void *ud);

/* Configure optional thread-safety mutex hooks and backend event-loop wake callback */
void ig_async_set_hooks(ig_ctx_t *ctx, ig_wake_fn wake_fn, void *wake_ud,
                         ig_lock_fn lock_fn, ig_lock_fn unlock_fn, void *lock_ud);

/* Scope-owned timers (auto-cancelled when owning scope is disposed!) */
ig_timer_t ig_timer_after(ig_ctx_t *ctx, uint64_t delay_ms, ig_timer_fn fn, void *ud);
ig_timer_t ig_timer_every(ig_ctx_t *ctx, uint64_t interval_ms, ig_timer_fn fn, void *ud);
void        ig_timer_cancel(ig_ctx_t *ctx, ig_timer_t timer);
bool        ig_timer_is_alive(const ig_ctx_t *ctx, ig_timer_t timer);
uint32_t    ig_timer_active_count(const ig_ctx_t *ctx);

/* Advance timer clock to `now_ms`, firing due timers inside an IG_BATCH.
 * Returns timestamp (ms) of next scheduled timer, or UINT64_MAX if none active (0% CPU idle).
 */
uint64_t    ig_timers_tick(ig_ctx_t *ctx, uint64_t now_ms);
uint64_t    ig_timers_next_wake_ms(const ig_ctx_t *ctx);

/* Thread-safe-friendly async completion queue (background worker -> UI thread batch) */
bool        ig_async_post(ig_ctx_t *ctx, ig_async_fn fn, void *payload, void *ud);
uint32_t    ig_async_drain(ig_ctx_t *ctx);
uint32_t    ig_async_pending_count(const ig_ctx_t *ctx);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_ASYNC_H */
