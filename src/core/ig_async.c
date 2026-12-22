#include "ig_internal.h"

#include <string.h>

#define IG_TMR_GROW(alloc, ptr, old_cap, new_cap, type) \
    do { \
        type *_np = (type *)ig_mem_realloc((alloc), (ptr), (size_t)(new_cap) * sizeof(type)); \
        if (!_np) return false; \
        if ((new_cap) > (old_cap)) { \
            memset(_np + (old_cap), 0, (size_t)((new_cap) - (old_cap)) * sizeof(type)); \
        } \
        (ptr) = _np; \
    } while (0)

static bool ig_timers_grow(ig_ctx_t *ctx, uint32_t min_cap) {
    ig_timers_soa_t *t = &ctx->timers;
    if (min_cap <= t->cap) return true;
    uint32_t ncap = t->cap ? t->cap * 2u : 32u;
    while (ncap < min_cap) ncap *= 2u;
    const ig_alloc_t *a = &ctx->alloc;
    uint32_t ocap = t->cap;
    IG_TMR_GROW(a, t->alive,       ocap, ncap, uint8_t);
    IG_TMR_GROW(a, t->generation,  ocap, ncap, uint16_t);
    IG_TMR_GROW(a, t->owner_scope, ocap, ncap, uint32_t);
    IG_TMR_GROW(a, t->scope_next,  ocap, ncap, uint32_t);
    IG_TMR_GROW(a, t->fire_at_ms,  ocap, ncap, uint64_t);
    IG_TMR_GROW(a, t->interval_ms, ocap, ncap, uint64_t);
    IG_TMR_GROW(a, t->repeating,   ocap, ncap, uint8_t);
    IG_TMR_GROW(a, t->fn,          ocap, ncap, ig_timer_fn);
    IG_TMR_GROW(a, t->ud,          ocap, ncap, void *);
    for (uint32_t i = ocap; i < ncap; i++) {
        t->generation[i]  = 1u;
        t->owner_scope[i] = IG_INVALID_IDX;
        t->scope_next[i]  = IG_INVALID_IDX;
    }
    t->cap = ncap;
    return true;
}

void ig_async_init_ctx(ig_ctx_t *ctx) {
    ig_timers_grow(ctx, 32u);
}

void ig_async_shutdown_ctx(ig_ctx_t *ctx) {
    const ig_alloc_t *a = &ctx->alloc;
    ig_mem_free(a, ctx->timers.free_stack);
    ig_mem_free(a, ctx->timers.alive);
    ig_mem_free(a, ctx->timers.generation);
    ig_mem_free(a, ctx->timers.owner_scope);
    ig_mem_free(a, ctx->timers.scope_next);
    ig_mem_free(a, ctx->timers.fire_at_ms);
    ig_mem_free(a, ctx->timers.interval_ms);
    ig_mem_free(a, ctx->timers.repeating);
    ig_mem_free(a, ctx->timers.fn);
    ig_mem_free(a, ctx->timers.ud);
    ig_mem_free(a, ctx->async_q);
}

void ig_async_set_hooks(ig_ctx_t *ctx, ig_wake_fn wake_fn, void *wake_ud,
                         ig_lock_fn lock_fn, ig_lock_fn unlock_fn, void *lock_ud) {
    if (!ctx) return;
    ctx->wake_fn   = wake_fn;
    ctx->wake_ud   = wake_ud;
    ctx->lock_fn   = lock_fn;
    ctx->unlock_fn = unlock_fn;
    ctx->lock_ud   = lock_ud;
}

static void ig_timer_free_idx(ig_ctx_t *ctx, uint32_t idx) {
    ig_timers_soa_t *t = &ctx->timers;
    if (!t->alive[idx]) return;

    uint32_t sidx = t->owner_scope[idx];
    if (sidx != IG_INVALID_IDX && ctx->scopes.alive[sidx]) {
        uint32_t *pp = &ctx->scopes.first_timer[sidx];
        while (*pp != IG_INVALID_IDX) {
            if (*pp == idx) { *pp = t->scope_next[idx]; break; }
            pp = &t->scope_next[*pp];
        }
    }

    t->alive[idx]       = 0u;
    t->generation[idx]  = ig_gen_next(t->generation[idx]);
    t->owner_scope[idx] = IG_INVALID_IDX;
    t->scope_next[idx]  = IG_INVALID_IDX;
    t->fn[idx]          = NULL;
    t->ud[idx]          = NULL;
    if (t->active_count > 0u) t->active_count--;

    if (t->free_count >= t->free_cap) {
        uint32_t ncap = t->free_cap ? t->free_cap * 2u : 32u;
        uint32_t *nf = (uint32_t *)ig_mem_realloc(&ctx->alloc, t->free_stack,
                                                   (size_t)ncap * sizeof(uint32_t));
        if (nf) { t->free_stack = nf; t->free_cap = ncap; }
    }
    if (t->free_count < t->free_cap) t->free_stack[t->free_count++] = idx;
}

void ig_async_cancel_scope_timers(ig_ctx_t *ctx, uint32_t scope_idx) {
    uint32_t cur = ctx->scopes.first_timer[scope_idx];
    ctx->scopes.first_timer[scope_idx] = IG_INVALID_IDX;
    while (cur != IG_INVALID_IDX) {
        uint32_t next = ctx->timers.scope_next[cur];
        ctx->timers.owner_scope[cur] = IG_INVALID_IDX;
        ctx->timers.scope_next[cur]  = IG_INVALID_IDX;
        ig_timer_free_idx(ctx, cur);
        cur = next;
    }
}

static ig_timer_t ig_timer_create_common(ig_ctx_t *ctx, uint64_t delay_ms, bool repeating,
                                           ig_timer_fn fn, void *ud) {
    if (!ctx || !fn) return IG_TIMER_NULL;
    ig_timers_soa_t *t = &ctx->timers;
    uint32_t idx;
    if (t->free_count > 0u) {
        idx = t->free_stack[--t->free_count];
    } else {
        if (!ig_timers_grow(ctx, t->count + 1u)) return IG_TIMER_NULL;
        idx = t->count++;
    }

    uint64_t base_ms = ctx->now_ms;
    if (ctx->backend.now_ms) {
        uint64_t bnow = ctx->backend.now_ms(ctx->backend.ud);
        if (bnow > base_ms) { base_ms = bnow; ctx->now_ms = bnow; }
    } else if (ctx->backend.now_ms_f64) {
        double bnow_f = ctx->backend.now_ms_f64(ctx->backend.ud);
        if (bnow_f > 0.0 && (uint64_t)bnow_f > base_ms) {
            base_ms = (uint64_t)bnow_f;
            ctx->now_ms = base_ms;
        }
    }

    t->alive[idx]       = 1u;
    t->fire_at_ms[idx]  = base_ms + delay_ms;
    t->interval_ms[idx] = delay_ms > 0u ? delay_ms : 1u;
    t->repeating[idx]   = repeating ? 1u : 0u;
    t->fn[idx]          = fn;
    t->ud[idx]          = ud;

    uint32_t sidx = IG_INVALID_IDX;
    if (ig_scope_resolve(ctx, ig_scope_current(ctx), &sidx)) {
        t->owner_scope[idx] = sidx;
        t->scope_next[idx]  = ctx->scopes.first_timer[sidx];
        ctx->scopes.first_timer[sidx] = idx;
    } else {
        t->owner_scope[idx] = IG_INVALID_IDX;
        t->scope_next[idx]  = IG_INVALID_IDX;
    }

    t->active_count++;
    ig_timer_t h = { ig_handle_make(idx, t->generation[idx]) };
    return h;
}

ig_timer_t ig_timer_after(ig_ctx_t *ctx, uint64_t delay_ms, ig_timer_fn fn, void *ud) {
    return ig_timer_create_common(ctx, delay_ms, false, fn, ud);
}

ig_timer_t ig_timer_every(ig_ctx_t *ctx, uint64_t interval_ms, ig_timer_fn fn, void *ud) {
    return ig_timer_create_common(ctx, interval_ms, true, fn, ud);
}

void ig_timer_cancel(ig_ctx_t *ctx, ig_timer_t timer) {
    if (!ctx || timer.raw == 0u) return;
    uint32_t idx = ig_handle_idx(timer.raw);
    if (idx >= ctx->timers.count || !ctx->timers.alive[idx]) return;
    if (ctx->timers.generation[idx] != ig_handle_gen(timer.raw)) return;
    ig_timer_free_idx(ctx, idx);
}

bool ig_timer_is_alive(const ig_ctx_t *ctx, ig_timer_t timer) {
    if (!ctx || timer.raw == 0u) return false;
    uint32_t idx = ig_handle_idx(timer.raw);
    return idx < ctx->timers.count && ctx->timers.alive[idx] &&
           ctx->timers.generation[idx] == ig_handle_gen(timer.raw);
}

uint32_t ig_timer_active_count(const ig_ctx_t *ctx) {
    return ctx ? ctx->timers.active_count : 0u;
}

uint64_t ig_timers_next_wake_ms(const ig_ctx_t *ctx) {
    if (!ctx || ctx->timers.active_count == 0u) return UINT64_MAX;
    uint64_t best = UINT64_MAX;
    for (uint32_t i = 0; i < ctx->timers.count; i++) {
        if (ctx->timers.alive[i] && ctx->timers.fire_at_ms[i] < best) {
            best = ctx->timers.fire_at_ms[i];
        }
    }
    return best;
}

uint64_t ig_timers_tick(ig_ctx_t *ctx, uint64_t now_ms) {
    if (!ctx) return UINT64_MAX;
    if (now_ms > ctx->now_ms) ctx->now_ms = now_ms;
    if (ctx->timers.active_count == 0u) return UINT64_MAX;

    ig_timers_soa_t *t = &ctx->timers;
    uint64_t max_fires = (uint64_t)t->active_count * 64u + 4096u;
    IG_BATCH(ctx) {
        for (uint64_t guard = 0u; guard < max_fires; guard++) {
            uint64_t dyn_cap = (uint64_t)t->active_count * 64u + 4096u;
            if (dyn_cap > max_fires) max_fires = dyn_cap;
            uint32_t best_idx = IG_INVALID_IDX;
            uint64_t best_ts  = UINT64_MAX;
            for (uint32_t i = 0; i < t->count; i++) {
                if (t->alive[i] && t->fire_at_ms[i] <= ctx->now_ms && t->fire_at_ms[i] < best_ts) {
                    best_ts  = t->fire_at_ms[i];
                    best_idx = i;
                }
            }
            if (best_idx == IG_INVALID_IDX) break;

            ig_timer_fn fn = t->fn[best_idx];
            void        *ud = t->ud[best_idx];
            if (t->repeating[best_idx]) {
                uint64_t iv = t->interval_ms[best_idx] > 0u ? t->interval_ms[best_idx] : 1u;
                uint64_t next_ts = best_ts + iv;
                if (next_ts <= ctx->now_ms) {
                    uint64_t skip = (ctx->now_ms - best_ts) / iv + 1u;
                    next_ts = best_ts + skip * iv;
                }
                t->fire_at_ms[best_idx] = next_ts;
            } else {
                ig_timer_free_idx(ctx, best_idx);
            }
            if (fn) fn(ctx, ud);
        }
    }
    return ig_timers_next_wake_ms(ctx);
}

/* ==================== Async Wake Queue ==================== */

bool ig_async_post(ig_ctx_t *ctx, ig_async_fn fn, void *payload, void *ud) {
    if (!ctx || !fn) return false;
    if (ctx->lock_fn) ctx->lock_fn(ctx->lock_ud);

    if (ctx->async_count >= ctx->async_cap) {
        uint32_t ncap = ctx->async_cap ? ctx->async_cap * 2u : 32u;
        ig_async_item_t *nq = (ig_async_item_t *)ig_mem_realloc(
            &ctx->alloc, NULL, (size_t)ncap * sizeof(ig_async_item_t));
        if (!nq) {
            if (ctx->unlock_fn) ctx->unlock_fn(ctx->lock_ud);
            return false;
        }
        for (uint32_t i = 0; i < ctx->async_count; i++) {
            nq[i] = ctx->async_q[(ctx->async_head + i) % ctx->async_cap];
        }
        ig_mem_free(&ctx->alloc, ctx->async_q);
        ctx->async_q    = nq;
        ctx->async_head = 0u;
        ctx->async_cap  = ncap;
    }

    uint32_t tail = (ctx->async_head + ctx->async_count) % ctx->async_cap;
    ctx->async_q[tail].fn      = fn;
    ctx->async_q[tail].payload = payload;
    ctx->async_q[tail].ud      = ud;
    ctx->async_count++;

    ig_wake_fn wake = ctx->wake_fn;
    void       *wud  = ctx->wake_ud;
    if (ctx->unlock_fn) ctx->unlock_fn(ctx->lock_ud);

    if (wake) wake(wud);
    return true;
}

uint32_t ig_async_drain(ig_ctx_t *ctx) {
    if (!ctx) return 0u;
    uint32_t drained = 0u;

    IG_BATCH(ctx) {
        for (;;) {
            if (ctx->lock_fn) ctx->lock_fn(ctx->lock_ud);
            if (ctx->async_count == 0u) {
                if (ctx->unlock_fn) ctx->unlock_fn(ctx->lock_ud);
                break;
            }
            ig_async_item_t item = ctx->async_q[ctx->async_head];
            ctx->async_head = (ctx->async_head + 1u) % ctx->async_cap;
            ctx->async_count--;
            if (ctx->unlock_fn) ctx->unlock_fn(ctx->lock_ud);

            if (item.fn) item.fn(ctx, item.payload, item.ud);
            drained++;
        }
    }
    return drained;
}

uint32_t ig_async_pending_count(const ig_ctx_t *ctx) {
    if (!ctx) return 0u;
    if (ctx->lock_fn) ctx->lock_fn(ctx->lock_ud);
    uint32_t c = ctx->async_count;
    if (ctx->unlock_fn) ctx->unlock_fn(ctx->lock_ud);
    return c;
}
