#include "ig_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== 1. Transport-Agnostic Async Resource ==================== */

#define IG_RES_MAX_CACHE 16u

typedef struct {
    uint64_t            key;
    uint32_t            lru;
    void               *data;
    ig_res_data_free_fn free_fn;
    void               *free_ud;
    bool                occupied;
} ig_res_cache_slot_t;

struct ig_resource {
    ig_alloc_t          alloc;
    ig_ctx_t           *ctx;
    ig_scope_t          owner_scope;
    uint64_t            res_id;
    uint64_t            active_token;

    ig_sig_t            source_sig;
    ig_res_fetch_fn     fetch;
    ig_res_data_free_fn default_free_fn;
    void               *default_free_ud;
    void               *ud;
    bool                lazy;
    uint32_t            debounce_ms;
    bool                clear_on_source_change;
    uint8_t             cache_cap;
    bool                revalidate_on_hit;
    ig_res_is_empty_fn  is_empty_fn;
    ig_timer_t          debounce_timer;
    bool                debouncing;
    bool                source_inited;
    bool                disposed;

    void               *data;
    bool                has_data;
    int32_t             data_ver;
    ig_res_data_free_fn cur_free_fn;
    void               *cur_free_ud;
    bool                data_borrowed_from_cache;

    uint64_t            cur_key;
    uint32_t            cache_clock;
    ig_res_cache_slot_t cache[IG_RES_MAX_CACHE];

    ig_sig_t            state_sig;   /* i32 (ig_res_state_t) */
    ig_sig_t            loading_sig; /* bool */
    ig_sig_t            error_sig;   /* str */
    ig_sig_t            version_sig; /* i32 */
};

typedef struct {
    ig_alloc_t          alloc;
    ig_res_req_t        req;
    bool                ok;
    void               *data;
    ig_res_data_free_fn free_fn;
    void               *free_ud;
    char               *err_msg;
} ig_res_comp_t;

static uint64_t ig_res_source_key(ig_ctx_t *ctx, ig_sig_t sig) {
    uint32_t sidx = 0u;
    if (!ctx || !ig_sig_resolve(ctx, sig, &sidx)) return 0u;
    switch ((ig_val_kind_t)ctx->sigs.kind[sidx]) {
        case IG_VAL_BOOL: return (uint64_t)(ig_sig_get_bool(ctx, sig) ? 2u : 1u);
        case IG_VAL_I32:  return (uint64_t)(uint32_t)ig_sig_get_i32(ctx, sig) ^ 0x9e3779b97f4a7c15ULL;
        case IG_VAL_F32: {
            float v = ig_sig_get_f32(ctx, sig);
            uint32_t bits = 0u;
            memcpy(&bits, &v, sizeof(bits));
            return (uint64_t)bits ^ 0x517cc1b727220a95ULL;
        }
        case IG_VAL_RGBA: {
            ig_rgba_t c = ig_sig_get_rgba(ctx, sig);
            return ig_hash_bytes(&c, sizeof(c));
        }
        case IG_VAL_STR: {
            const char *s = ig_sig_get_str(ctx, sig);
            return ig_hash_str(s ? s : "");
        }
        case IG_VAL_PTR:
            return (uint64_t)(uintptr_t)ig_sig_get_ptr(ctx, sig);
    }
    return 0u;
}

static ig_res_cache_slot_t *ig_res_cache_find(ig_resource_t *res, uint64_t key) {
    if (!res || res->cache_cap == 0u) return NULL;
    uint32_t cap = res->cache_cap <= IG_RES_MAX_CACHE ? res->cache_cap : IG_RES_MAX_CACHE;
    for (uint32_t i = 0u; i < cap; i++) {
        if (res->cache[i].occupied && res->cache[i].key == key) {
            res->cache[i].lru = ++res->cache_clock;
            return &res->cache[i];
        }
    }
    return NULL;
}

static void ig_res_cache_put(ig_resource_t *res, uint64_t key, void *data,
                             ig_res_data_free_fn free_fn, void *free_ud) {
    if (!res || res->cache_cap == 0u) return;
    uint32_t cap = res->cache_cap <= IG_RES_MAX_CACHE ? res->cache_cap : IG_RES_MAX_CACHE;
    int slot = -1;
    uint32_t oldest = UINT32_MAX;
    int victim = 0;
    for (uint32_t i = 0u; i < cap; i++) {
        if (res->cache[i].occupied && res->cache[i].key == key) { slot = (int)i; break; }
        if (!res->cache[i].occupied && slot < 0) slot = (int)i;
        if (res->cache[i].occupied && res->cache[i].lru < oldest) { oldest = res->cache[i].lru; victim = (int)i; }
    }
    if (slot < 0) slot = victim;
    ig_res_cache_slot_t *s = &res->cache[slot];
    if (s->occupied && s->data) {
        if (res->data_borrowed_from_cache && res->data == s->data) {
            res->data = NULL;
            res->has_data = false;
            res->data_borrowed_from_cache = false;
        }
        ig_res_data_free_fn fn = s->free_fn ? s->free_fn : res->default_free_fn;
        void *fud = s->free_fn ? s->free_ud : res->default_free_ud;
        if (fn) fn(s->data, fud);
    }
    s->key      = key;
    s->lru      = ++res->cache_clock;
    s->data     = data;
    s->free_fn  = free_fn ? free_fn : res->default_free_fn;
    s->free_ud  = free_fn ? free_ud : res->default_free_ud;
    s->occupied = true;
}

static void ig_res_free_all_cache(ig_resource_t *res) {
    if (!res || res->cache_cap == 0u) return;
    uint32_t cap = res->cache_cap <= IG_RES_MAX_CACHE ? res->cache_cap : IG_RES_MAX_CACHE;
    for (uint32_t i = 0u; i < cap; i++) {
        if (res->cache[i].occupied) {
            void *d = res->cache[i].data;
            ig_res_data_free_fn fn = res->cache[i].free_fn ? res->cache[i].free_fn : res->default_free_fn;
            void *fud = res->cache[i].free_fn ? res->cache[i].free_ud : res->default_free_ud;
            res->cache[i].occupied = false;
            res->cache[i].data = NULL;
            if (d && fn) fn(d, fud);
        }
    }
}

static void ig_res_free_cur_data(ig_resource_t *res) {
    if (!res || !res->has_data) return;
    if (res->data_borrowed_from_cache) {
        res->data = NULL;
        res->has_data = false;
        res->cur_free_fn = NULL;
        res->cur_free_ud = NULL;
        res->data_borrowed_from_cache = false;
        return;
    }
    void *d = res->data;
    ig_res_data_free_fn fn = res->cur_free_fn ? res->cur_free_fn : res->default_free_fn;
    void *fud = res->cur_free_fn ? res->cur_free_ud : res->default_free_ud;
    res->data        = NULL;
    res->has_data    = false;
    res->cur_free_fn = NULL;
    res->cur_free_ud = NULL;
    if (d && fn) fn(d, fud);
}

static void ig_res_cancel_debounce(ig_resource_t *res) {
    if (!res) return;
    if (!ig_timer_is_null(res->debounce_timer)) {
        ig_timer_cancel(res->ctx, res->debounce_timer);
        res->debounce_timer = IG_TIMER_NULL;
    }
    res->debouncing = false;
}

static void ig_res_cleanup(void *ud) {
    ig_resource_t *res = (ig_resource_t *)ud;
    if (!res) return;
    res->disposed = true;
    res->active_token++;
    ig_res_cancel_debounce(res);
    ig_res_free_cur_data(res);
    ig_res_free_all_cache(res);
    ig_alloc_t a = res->alloc;
    ig_mem_free(&a, res);
}

static void ig_res_on_complete(ig_ctx_t *ctx, void *payload, void *ud) {
    (void)ud;
    ig_res_comp_t *comp = (ig_res_comp_t *)payload;
    if (!comp) return;
    ig_alloc_t a = comp->alloc;

    /* Generational scope liveness check BEFORE dereferencing comp->req.res!
     * Guarantees 0 UAF if the owning route/scope disposed while the fetch was in flight. */
    bool scope_alive = (ctx != NULL) && ig_scope_is_alive(ctx, comp->req.scope);
    ig_resource_t *res = scope_alive ? comp->req.res : NULL;

    bool accept = (res != NULL) &&
                  !res->disposed &&
                  (res->res_id == comp->req.res_id) &&
                  (res->active_token == comp->req.token);

    if (!accept) {
        if (comp->ok && comp->data) {
            ig_res_data_free_fn fn = comp->free_fn ? comp->free_fn
                                                   : (res ? res->default_free_fn : comp->req.default_free_fn);
            void *fud = comp->free_fn ? comp->free_ud
                                      : (res ? res->default_free_ud : comp->req.default_free_ud);
            if (fn) fn(comp->data, fud);
        }
        ig_mem_free(&a, comp->err_msg);
        ig_mem_free(&a, comp);
        return;
    }

    if (comp->ok) {
        ig_res_free_cur_data(res);
        if (res->cache_cap > 0u) {
            ig_res_cache_put(res, res->cur_key, comp->data, comp->free_fn, comp->free_ud);
            res->data = comp->data;
            res->has_data = true;
            res->data_borrowed_from_cache = true;
            res->cur_free_fn = NULL;
            res->cur_free_ud = NULL;
        } else {
            res->data        = comp->data;
            res->has_data    = true;
            res->cur_free_fn = comp->free_fn ? comp->free_fn : res->default_free_fn;
            res->cur_free_ud = comp->free_fn ? comp->free_ud : res->default_free_ud;
        }
        res->data_ver++;
        IG_BATCH(ctx) {
            ig_sig_set_i32(ctx, res->state_sig, (int32_t)IG_RES_READY);
            ig_sig_set_bool(ctx, res->loading_sig, false);
            ig_sig_set_str(ctx, res->error_sig, "");
            ig_sig_set_i32(ctx, res->version_sig, ig_sig_get_i32(ctx, res->version_sig) + 1);
        }
    } else {
        const char *msg = (comp->err_msg && comp->err_msg[0]) ? comp->err_msg : "Request failed";
        IG_BATCH(ctx) {
            ig_sig_set_i32(ctx, res->state_sig, (int32_t)IG_RES_ERROR);
            ig_sig_set_bool(ctx, res->loading_sig, false);
            ig_sig_set_str(ctx, res->error_sig, msg);
            ig_sig_set_i32(ctx, res->version_sig, ig_sig_get_i32(ctx, res->version_sig) + 1);
        }
    }

    ig_mem_free(&a, comp->err_msg);
    ig_mem_free(&a, comp);
}

static void ig_res_subscribe_any_sig(ig_ctx_t *ctx, ig_sig_t sig) {
    uint32_t sidx = 0u;
    if (!ig_sig_resolve(ctx, sig, &sidx)) return;
    switch ((ig_val_kind_t)ctx->sigs.kind[sidx]) {
        case IG_VAL_BOOL: (void)ig_sig_get_bool(ctx, sig); break;
        case IG_VAL_I32:  (void)ig_sig_get_i32(ctx, sig);  break;
        case IG_VAL_F32:  (void)ig_sig_get_f32(ctx, sig);  break;
        case IG_VAL_RGBA: (void)ig_sig_get_rgba(ctx, sig); break;
        case IG_VAL_STR:  (void)ig_sig_get_str(ctx, sig);  break;
        case IG_VAL_PTR:  (void)ig_sig_get_ptr(ctx, sig);  break;
    }
}

static void ig_res_debounce_fire(ig_ctx_t *ctx, void *ud) {
    ig_resource_t *res = (ig_resource_t *)ud;
    if (!res || res->disposed) return;
    res->debounce_timer = IG_TIMER_NULL;
    res->debouncing     = false;
    ig_resource_refetch(ctx, res);
}

static void ig_res_source_effect(ig_ctx_t *ctx, void *ud) {
    ig_resource_t *res = (ig_resource_t *)ud;
    if (!res || res->disposed) return;
    ig_res_subscribe_any_sig(ctx, res->source_sig);
    uint64_t new_key = ig_res_source_key(ctx, res->source_sig);
    if (!res->source_inited) {
        res->source_inited = true;
        res->cur_key       = new_key;
        if (res->lazy) return;
        IG_UNTRACK(ctx) {
            ig_resource_refetch(ctx, res);
        }
        return;
    }
    IG_UNTRACK(ctx) {
        /* Unconditionally invalidate any in-flight request from the previous source key. */
        res->active_token++;
        res->cur_key = new_key;
        if (res->cache_cap > 0u) {
            ig_res_cache_slot_t *hit = ig_res_cache_find(res, new_key);
            if (hit) {
                ig_res_cancel_debounce(res);
                ig_res_free_cur_data(res);
                res->data = hit->data;
                res->has_data = true;
                res->data_borrowed_from_cache = true;
                res->data_ver++;
                IG_BATCH(ctx) {
                    ig_sig_set_i32(ctx, res->state_sig,
                                   (int32_t)(res->revalidate_on_hit ? IG_RES_REFRESHING : IG_RES_READY));
                    ig_sig_set_bool(ctx, res->loading_sig, res->revalidate_on_hit);
                    ig_sig_set_str(ctx, res->error_sig, "");
                    ig_sig_set_i32(ctx, res->version_sig, ig_sig_get_i32(ctx, res->version_sig) + 1);
                }
                if (res->revalidate_on_hit) ig_resource_refetch(ctx, res);
                return;
            }
            /* Uncached key: immediately show LOADING skeleton instead of freezing on previous tab */
            ig_res_free_cur_data(res);
            res->data_ver++;
            IG_BATCH(ctx) {
                ig_sig_set_i32(ctx, res->state_sig, (int32_t)IG_RES_LOADING);
                ig_sig_set_bool(ctx, res->loading_sig, true);
                ig_sig_set_str(ctx, res->error_sig, "");
                ig_sig_set_i32(ctx, res->version_sig, ig_sig_get_i32(ctx, res->version_sig) + 1);
            }
        } else if (res->clear_on_source_change) {
            ig_res_free_cur_data(res);
            res->data_ver++;
            IG_BATCH(ctx) {
                ig_sig_set_i32(ctx, res->state_sig, (int32_t)IG_RES_LOADING);
                ig_sig_set_bool(ctx, res->loading_sig, true);
                ig_sig_set_str(ctx, res->error_sig, "");
                ig_sig_set_i32(ctx, res->version_sig, ig_sig_get_i32(ctx, res->version_sig) + 1);
            }
        }
        if (res->debounce_ms > 0u) {
            ig_res_cancel_debounce(res);
            res->debouncing = true;
            ig_res_state_t next_st = res->has_data ? IG_RES_REFRESHING : IG_RES_LOADING;
            IG_BATCH(ctx) {
                ig_sig_set_i32(ctx, res->state_sig, (int32_t)next_st);
                ig_sig_set_bool(ctx, res->loading_sig, true);
                ig_sig_set_str(ctx, res->error_sig, "");
            }
            if (ig_scope_is_alive(ctx, res->owner_scope)) {
                ig_scope_push(ctx, res->owner_scope);
                res->debounce_timer = ig_timer_after(ctx, (uint64_t)res->debounce_ms,
                                                     ig_res_debounce_fire, res);
                ig_scope_pop(ctx);
            } else {
                res->debounce_timer = ig_timer_after(ctx, (uint64_t)res->debounce_ms,
                                                     ig_res_debounce_fire, res);
            }
        } else {
            ig_resource_refetch(ctx, res);
        }
    }
}

ig_resource_t *ig_resource_create(ig_ctx_t *ctx, const ig_resource_desc_t *desc) {
    if (!ctx || !desc) return NULL;
    ig_resource_t *res = (ig_resource_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_resource_t));
    if (!res) return NULL;

    res->alloc                  = ctx->alloc;
    res->ctx                    = ctx;
    res->owner_scope            = ig_scope_current(ctx);
    res->res_id                 = ++ctx->next_res_id;
    res->source_sig             = desc->source_sig;
    res->fetch                  = desc->fetch;
    res->default_free_fn        = desc->free_data;
    res->default_free_ud        = desc->free_ud;
    res->ud                     = desc->ud;
    res->lazy                   = desc->lazy;
    res->debounce_ms            = desc->debounce_ms;
    res->clear_on_source_change = desc->clear_on_source_change;
    res->cache_cap              = desc->cache_cap <= IG_RES_MAX_CACHE ? desc->cache_cap : (uint8_t)IG_RES_MAX_CACHE;
    res->revalidate_on_hit      = desc->revalidate_on_hit;
    res->is_empty_fn            = desc->is_empty;
    res->debounce_timer         = IG_TIMER_NULL;

    res->state_sig   = ig_sig_i32(ctx, (int32_t)IG_RES_IDLE);
    res->loading_sig = ig_sig_bool(ctx, false);
    res->error_sig   = ig_sig_str(ctx, "");
    res->version_sig = ig_sig_i32(ctx, 0);

    ig_on_cleanup(ctx, ig_res_cleanup, res);

    if (!ig_sig_is_null(res->source_sig)) {
        ig_effect_create(ctx, ig_res_source_effect, res);
    } else if (!res->lazy) {
        ig_resource_refetch(ctx, res);
    }
    return res;
}

void ig_resource_refetch(ig_ctx_t *ctx, ig_resource_t *res) {
    if (!ctx || !res || res->disposed || !res->fetch) return;
    ig_res_cancel_debounce(res);
    res->active_token++;
    ig_res_state_t next_st = res->has_data ? IG_RES_REFRESHING : IG_RES_LOADING;
    IG_BATCH(ctx) {
        ig_sig_set_i32(ctx, res->state_sig, (int32_t)next_st);
        ig_sig_set_bool(ctx, res->loading_sig, true);
        ig_sig_set_str(ctx, res->error_sig, "");
    }
    ig_res_req_t req;
    req.ctx             = ctx;
    req.res             = res;
    req.token           = res->active_token;
    req.res_id          = res->res_id;
    req.scope           = res->owner_scope;
    req.default_free_fn = res->default_free_fn;
    req.default_free_ud = res->default_free_ud;
    res->fetch(ctx, req, res->ud);
}

void ig_resource_cancel(ig_ctx_t *ctx, ig_resource_t *res) {
    if (!ctx || !res || res->disposed) return;
    ig_res_cancel_debounce(res);
    res->active_token++;
    IG_BATCH(ctx) {
        ig_sig_set_i32(ctx, res->state_sig, (int32_t)(res->has_data ? IG_RES_READY : IG_RES_IDLE));
        ig_sig_set_bool(ctx, res->loading_sig, false);
    }
}

void ig_resource_mutate(ig_ctx_t *ctx, ig_resource_t *res, void *new_data,
                        ig_res_data_free_fn free_fn, void *free_ud) {
    if (!ctx || !res || res->disposed) return;
    ig_res_cancel_debounce(res);
    res->active_token++;
    ig_res_free_cur_data(res);
    if (res->cache_cap > 0u) {
        ig_res_cache_put(res, res->cur_key, new_data, free_fn, free_ud);
        res->data = new_data;
        res->has_data = true;
        res->data_borrowed_from_cache = true;
        res->cur_free_fn = NULL;
        res->cur_free_ud = NULL;
    } else {
        res->data        = new_data;
        res->has_data    = true;
        res->cur_free_fn = free_fn ? free_fn : res->default_free_fn;
        res->cur_free_ud = free_fn ? free_ud : res->default_free_ud;
    }
    res->data_ver++;
    IG_BATCH(ctx) {
        ig_sig_set_i32(ctx, res->state_sig, (int32_t)IG_RES_READY);
        ig_sig_set_bool(ctx, res->loading_sig, false);
        ig_sig_set_str(ctx, res->error_sig, "");
        ig_sig_set_i32(ctx, res->version_sig, ig_sig_get_i32(ctx, res->version_sig) + 1);
    }
}

bool ig_resource_resolve(ig_res_req_t req, void *data,
                         ig_res_data_free_fn free_fn, void *free_ud) {
    ig_res_data_free_fn eff_free = free_fn ? free_fn : req.default_free_fn;
    void *eff_fud = free_fn ? free_ud : req.default_free_ud;
    if (!req.ctx) {
        if (data && eff_free) eff_free(data, eff_fud);
        return false;
    }
    ig_alloc_t a = req.ctx->alloc;
    ig_res_comp_t *comp = (ig_res_comp_t *)ig_mem_calloc(&a, 1u, sizeof(ig_res_comp_t));
    if (!comp) {
        if (data && eff_free) eff_free(data, eff_fud);
        return false;
    }
    comp->alloc   = a;
    comp->req     = req;
    comp->ok      = true;
    comp->data    = data;
    comp->free_fn = free_fn;
    comp->free_ud = free_ud;
    if (!ig_async_post(req.ctx, ig_res_on_complete, comp, NULL)) {
        if (data && eff_free) eff_free(data, eff_fud);
        ig_mem_free(&a, comp);
        return false;
    }
    return true;
}

bool ig_resource_reject(ig_res_req_t req, const char *err_msg) {
    if (!req.ctx) return false;
    ig_alloc_t a = req.ctx->alloc;
    ig_res_comp_t *comp = (ig_res_comp_t *)ig_mem_calloc(&a, 1u, sizeof(ig_res_comp_t));
    if (!comp) return false;
    comp->alloc = a;
    comp->req   = req;
    comp->ok    = false;
    if (err_msg && err_msg[0]) {
        size_t len = strlen(err_msg);
        comp->err_msg = (char *)ig_mem_realloc(&a, NULL, len + 1u);
        if (comp->err_msg) {
            memcpy(comp->err_msg, err_msg, len + 1u);
        }
    }
    if (!ig_async_post(req.ctx, ig_res_on_complete, comp, NULL)) {
        ig_mem_free(&a, comp->err_msg);
        ig_mem_free(&a, comp);
        return false;
    }
    return true;
}

ig_sig_t ig_resource_state_sig(const ig_resource_t *res)   { return res ? res->state_sig   : IG_SIG_NULL; }
ig_sig_t ig_resource_loading_sig(const ig_resource_t *res) { return res ? res->loading_sig : IG_SIG_NULL; }
ig_sig_t ig_resource_error_sig(const ig_resource_t *res)   { return res ? res->error_sig   : IG_SIG_NULL; }
ig_sig_t ig_resource_version_sig(const ig_resource_t *res) { return res ? res->version_sig : IG_SIG_NULL; }

ig_res_state_t ig_resource_state(ig_ctx_t *ctx, const ig_resource_t *res) {
    if (!ctx || !res) return IG_RES_IDLE;
    return (ig_res_state_t)ig_sig_get_i32(ctx, res->state_sig);
}

bool ig_resource_loading(ig_ctx_t *ctx, const ig_resource_t *res) {
    if (!ctx || !res) return false;
    return ig_sig_get_bool(ctx, res->loading_sig);
}

const char *ig_resource_error(ig_ctx_t *ctx, const ig_resource_t *res) {
    if (!ctx || !res) return "";
    return ig_sig_get_str(ctx, res->error_sig);
}

void *ig_resource_data(ig_ctx_t *ctx, const ig_resource_t *res) {
    if (!ctx || !res) return NULL;
    (void)ig_sig_get_i32(ctx, res->version_sig);
    return res->has_data ? res->data : NULL;
}

bool ig_resource_has_data(const ig_resource_t *res) {
    return res && res->has_data;
}

bool ig_resource_is_empty(ig_ctx_t *ctx, const ig_resource_t *res) {
    if (!ctx || !res) return true;
    (void)ig_sig_get_i32(ctx, res->version_sig);
    if (!res->has_data) return true;
    return res->is_empty_fn ? res->is_empty_fn(res->data, res->ud) : false;
}

uint64_t ig_resource_active_token(const ig_resource_t *res) {
    return res ? res->active_token : 0u;
}

/* ==================== 2. IG_SKELETON ==================== */

typedef struct {
    ig_node_t nodes[16];
    uint32_t  count;
    float     phase;
} ig_skel_rt_t;

static void ig_skel_set_phase(ig_ctx_t *ctx, ig_node_t node, float phase) {
    uint32_t idx = 0u;
    if (!ctx || !ig_node_resolve(ctx, node, &idx)) return;
    ctx->nodes.style_hot[idx].bg_kind = (uint8_t)IG_BG_SHIMMER;
    ig_style_ext_t *ext = ig_node_style_ext_ensure(ctx, idx);
    if (ext) ext->grad_angle_deg = phase;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

static void ig_skel_frame_cb(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)dt_sec;
    ig_skel_rt_t *rt = (ig_skel_rt_t *)ud;
    if (!ctx || !rt || ig_theme_reduced_motion(ctx)) return;
    double cyc = now_ms * 0.00062;
    float ph = (float)(cyc - floor(cyc));
    rt->phase = ph;
    for (uint32_t i = 0u; i < rt->count; i++) {
        if (ig_node_is_alive(ctx, rt->nodes[i])) {
            ig_skel_set_phase(ctx, rt->nodes[i], ph);
        }
    }
}

static void ig_skel_motion_sync(ig_ctx_t *ctx, void *ud) {
    ig_skel_rt_t *rt = (ig_skel_rt_t *)ud;
    if (!ctx || !rt) return;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    float ph = ig_theme_reduced_motion(ctx) ? -1.0f : rt->phase;
    for (uint32_t i = 0u; i < rt->count; i++) {
        if (ig_node_is_alive(ctx, rt->nodes[i])) {
            ig_skel_set_phase(ctx, rt->nodes[i], ph);
            ig_node_set_opacity(ctx, rt->nodes[i], 0.88f);
        }
    }
}

ig_node_t ig_build_skeleton(ig_ctx_t *ctx, const ig_skeleton_t *spec) {
    if (!ctx) return IG_NODE_NULL;
    ig_skeleton_kind_t kind = spec ? spec->kind : IG_SKELETON_RECT;
    bool is_dec = (!spec || spec->decorative || !spec->a11y_label || !spec->a11y_label[0]);
    const char *a11y = is_dec ? NULL : spec->a11y_label;
    ig_a11y_role_t role = is_dec ? IG_A11Y_ROLE_NONE : IG_A11Y_ROLE_STATUS;
    float calm_op = 0.88f;

    ig_skel_rt_t *rt = (ig_skel_rt_t *)ig_scope_alloc(ctx, sizeof(ig_skel_rt_t));
    if (!rt) return IG_NODE_NULL;
    rt->phase = 0.22f;

    ig_node_t root = IG_NODE_NULL;
    if (kind == IG_SKELETON_TEXT) {
        uint32_t lines = (spec && spec->lines > 0u) ? spec->lines : 3u;
        if (lines > 16u) lines = 16u;
        float rad = (spec && spec->radius_rem > 0.0f) ? spec->radius_rem : 0.30f;
        ig_len_t w = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f);
        ig_len_t lh = (spec && ig_len_unit(spec->h) != IG_LEN_AUTO) ? spec->h : ig_rem(0.90f);

        root = ig_build_box(ctx, &(const ig_box_t){
            .dir = IG_DIR_COL, .w = w, .gap = ig_rem(0.50f),
            .role       = role,
            .a11y_label = a11y,
        });
        if (ig_node_is_null(root)) return root;
        if (is_dec) ig_a11y_set_states(ctx, root, IG_A11Y_STATE_HIDDEN, true);
        ig_builder_push(ctx, root);
        for (uint32_t i = 0u; i < lines; i++) {
            ig_len_t lw = (lines > 1u && i == lines - 1u) ? ig_pct(72.0f) : ig_pct(100.0f);
            ig_node_t bar = ig_build_box(ctx, &(const ig_box_t){
                .w = lw, .h = lh,
                .bg_tok = IG_TOK_SURFACE_HIGHEST, .radius_rem = rad,
                            .inner_rim = 0.08f, .opacity = calm_op,
            });
            ig_node_set_pointer_events(ctx, bar, IG_PE_NONE);
            ig_a11y_set_states(ctx, bar, IG_A11Y_STATE_HIDDEN, true);
            rt->nodes[rt->count++] = bar;
        }
        ig_builder_pop(ctx);
    } else if (kind == IG_SKELETON_CIRCLE) {
        ig_len_t sz = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_rem(2.50f);
        float rad = (spec && spec->radius_rem > 0.0f) ? spec->radius_rem : 99.0f;
        root = ig_build_box(ctx, &(const ig_box_t){
            .w = sz, .h = sz, .no_shrink = true,
            .bg_tok = IG_TOK_SURFACE_HIGHEST, .radius_rem = rad,
                            .inner_rim = 0.08f, .opacity = calm_op,
            .role       = role,
            .a11y_label = a11y,
        });
        if (!ig_node_is_null(root)) {
            ig_node_set_pointer_events(ctx, root, IG_PE_NONE);
            if (is_dec) ig_a11y_set_states(ctx, root, IG_A11Y_STATE_HIDDEN, true);
            rt->nodes[rt->count++] = root;
        }
    } else {
        ig_len_t w = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f);
        ig_len_t h = (spec && ig_len_unit(spec->h) != IG_LEN_AUTO) ? spec->h : ig_rem(3.50f);
        float rad  = (spec && spec->radius_rem > 0.0f) ? spec->radius_rem : 0.45f;
        root = ig_build_box(ctx, &(const ig_box_t){
            .w = w, .h = h,
            .bg_tok = IG_TOK_SURFACE_HIGHEST, .radius_rem = rad,
                            .inner_rim = 0.08f, .opacity = calm_op,
            .role       = role,
            .a11y_label = a11y,
        });
        if (!ig_node_is_null(root)) {
            ig_node_set_pointer_events(ctx, root, IG_PE_NONE);
            if (is_dec) ig_a11y_set_states(ctx, root, IG_A11Y_STATE_HIDDEN, true);
            rt->nodes[rt->count++] = root;
        }
    }

    if (!ig_node_is_null(root)) {
        float init_ph = ig_theme_reduced_motion(ctx) ? -1.0f : rt->phase;
        for (uint32_t i = 0u; i < rt->count; i++) {
            ig_skel_set_phase(ctx, rt->nodes[i], init_ph);
        }
        ig_effect_create(ctx, ig_skel_motion_sync, rt);
        ig_on_frame(ctx, spec ? spec->active_sig : IG_SIG_NULL, ig_skel_frame_cb, rt);
    }
    ctx->build_last = root;
    return root;
}

/* ==================== 3. IG_SPINNER ==================== */

typedef struct {
    ig_node_t vec_node;
    float     size_rem;
    float     stroke_px;
    ig_tone_t tone;
    float     angle_rad;
} ig_spinner_rt_t;

static ig_rgba_t ig_res_tone_color(const ig_tokens_t *tok, ig_tone_t tone) {
    if (!tok) return ig_rgba(0.22f, 0.74f, 0.97f, 1.0f);
    switch (tone) {
        case IG_TONE_SUCCESS: return tok->success_fg;
        case IG_TONE_WARNING: return tok->warning_fg;
        case IG_TONE_DANGER:  return tok->danger_fg;
        case IG_TONE_MUTED:   return tok->fg_secondary;
        case IG_TONE_ACCENT:
        case IG_TONE_DEFAULT:
        default:              return tok->accent_fg;
    }
}

static void ig_spinner_sync_theme(ig_ctx_t *ctx, void *ud) {
    ig_spinner_rt_t *rt = (ig_spinner_rt_t *)ud;
    if (!ctx || !rt || !ig_node_is_alive(ctx, rt->vec_node)) return;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float vb = 24.0f;
    float cx = vb * 0.5f, cy = vb * 0.5f;
    float r  = 9.0f;

    ig_path_t p;
    ig_path_init(&p, ctx->alloc);
    uint32_t segs = 24u;
    float a0 = -1.57079632679f;
    float sweep = 4.71238898038f; /* 270 deg crisp arc */
    ig_path_move_to(&p, cx + r * cosf(a0), cy + r * sinf(a0));
    for (uint32_t i = 1u; i <= segs; i++) {
        float ang = a0 + sweep * ((float)i / (float)segs);
        ig_path_line_to(&p, cx + r * cosf(ang), cy + r * sinf(ang));
    }
    ig_rgba_t col = ig_res_tone_color(tok, rt->tone);
    ig_node_set_vector(ctx, rt->vec_node, p.cmds, p.count, ig_rgba(0, 0, 0, 0), col, rt->stroke_px);
    ig_node_set_vector_viewbox(ctx, rt->vec_node, vb, vb);
    ig_node_set_vector_stroke_mode(ctx, rt->vec_node, IG_STROKE_RAW_PX);
    ig_path_free(&p);

    if (ig_theme_reduced_motion(ctx)) {
        ig_affine2d_t tf = ig_affine_identity();
        ig_node_set_transform(ctx, rt->vec_node, tf);
    }
}

static void ig_spinner_frame_cb(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)now_ms;
    ig_spinner_rt_t *rt = (ig_spinner_rt_t *)ud;
    if (!ctx || !rt || ig_theme_reduced_motion(ctx) || !ig_node_is_alive(ctx, rt->vec_node)) return;
    rt->angle_rad += (float)(dt_sec * 5.2);
    if (rt->angle_rad > 6.283185307f) rt->angle_rad -= 6.283185307f;
    ig_affine2d_t tf = ig_affine_identity();
    tf.rot_rad = rt->angle_rad;
    ig_node_set_transform(ctx, rt->vec_node, tf);
}

ig_node_t ig_build_spinner(ig_ctx_t *ctx, const ig_spinner_t *spec) {
    if (!ctx) return IG_NODE_NULL;
    float sz_rem = (spec && spec->size_rem > 0.4f) ? spec->size_rem : 1.75f;
    float sw     = (spec && spec->stroke_px > 0.5f) ? spec->stroke_px : 2.5f;
    const char *a11y = (spec && spec->a11y_label && spec->a11y_label[0])
                     ? spec->a11y_label
                     : ((spec && spec->label && spec->label[0]) ? spec->label : "Loading");

    ig_node_t row = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.55f),
        .role       = IG_A11Y_ROLE_STATUS,
        .a11y_label = a11y,
    });
    if (ig_node_is_null(row)) return row;
    ig_a11y_set_value_str(ctx, row, "busy");

    ig_builder_push(ctx, row);
    ig_node_t vn = ig_node_create(ctx, IG_NODE_VECTOR);
    ig_node_append(ctx, row, vn);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.width       = ig_rem(sz_rem);
        li.height      = ig_rem(sz_rem);
        li.flex_shrink = 0.0f;
        ig_node_set_layout(ctx, vn, &li);
        ig_node_set_pointer_events(ctx, vn, IG_PE_NONE);
    }

    if (spec && spec->label && spec->label[0]) {
        ig_build_text(ctx, spec->label, &(const ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
        });
    }
    ig_builder_pop(ctx);

    ig_spinner_rt_t *rt = (ig_spinner_rt_t *)ig_scope_alloc(ctx, sizeof(ig_spinner_rt_t));
    if (rt) {
        rt->vec_node  = vn;
        rt->size_rem  = sz_rem;
        rt->stroke_px = sw;
        rt->tone      = spec ? spec->tone : IG_TONE_ACCENT;
        ig_effect_create(ctx, ig_spinner_sync_theme, rt);
        ig_on_frame(ctx, spec ? spec->active_sig : IG_SIG_NULL, ig_spinner_frame_cb, rt);
    }

    ctx->build_last = row;
    return row;
}

/* ==================== 4. IG_ALERT ==================== */

typedef struct {
    ig_node_t root;
    ig_sig_t  vis_sig;
    ig_ev_fn  on_dismiss;
    void     *ud;
} ig_alert_rt_t;

static void ig_alert_dismiss_cb(ig_ev_t *ev, void *ud) {
    ig_alert_rt_t *rt = (ig_alert_rt_t *)ud;
    if (!rt) return;
    if (!ig_sig_is_null(rt->vis_sig)) {
        ig_sig_set_bool(ev->ctx, rt->vis_sig, false);
    } else if (ig_node_is_alive(ev->ctx, rt->root)) {
        ig_node_set_display(ev->ctx, rt->root, IG_DISPLAY_NONE);
    }
    if (rt->on_dismiss) rt->on_dismiss(ev, rt->ud);
}

static ig_icon_t ig_alert_tone_icon(ig_alert_tone_t t) {
    switch (t) {
        case IG_ALERT_SUCCESS: return IG_ICON_CHECK;
        case IG_ALERT_WARNING: return IG_ICON_WARNING;
        case IG_ALERT_ERROR:   return IG_ICON_ERROR;
        case IG_ALERT_INFO:
        default:               return IG_ICON_INFO;
    }
}

static ig_color_tok_t ig_alert_tone_fg(ig_alert_tone_t t) {
    switch (t) {
        case IG_ALERT_SUCCESS: return IG_TOK_SUCCESS_FG;
        case IG_ALERT_WARNING: return IG_TOK_WARNING_FG;
        case IG_ALERT_ERROR:   return IG_TOK_DANGER_FG;
        case IG_ALERT_INFO:
        default:               return IG_TOK_ACCENT_FG;
    }
}

ig_node_t ig_build_alert(ig_ctx_t *ctx, const ig_alert_t *spec) {
    if (!ctx) return IG_NODE_NULL;
    ig_alert_tone_t tone = spec ? spec->tone : IG_ALERT_INFO;
    ig_color_tok_t  ftok = ig_alert_tone_fg(tone);
    bool assertive = (spec && spec->assertive) || (tone == IG_ALERT_ERROR);

    const char *a11y = (spec && spec->a11y_label && spec->a11y_label[0])
                     ? spec->a11y_label
                     : ((spec && spec->title && spec->title[0]) ? spec->title : "Alert");

    ig_node_t root = ig_build_box(ctx, &(const ig_box_t){
                    .dir     = IG_DIR_ROW,
            .align_y = IG_CENTER,
            .w       = ig_pct(100.0f),
            .gap     = ig_rem(0.50f),
            .pad     = ig_pad_xy_rem(0.65f, 0.60f),
                    .bg_tok      = IG_TOK_SURFACE_ELEVATED,
            .radius_rem  = 0.55f,
            .elev        = IG_ELEV_1,
            .inner_rim   = 0.14f,
            .visible_sig = spec ? spec->visible_sig : IG_SIG_NULL,
        .role       = assertive ? IG_A11Y_ROLE_ALERT : IG_A11Y_ROLE_STATUS,
        .a11y_label = a11y,
    });
    if (ig_node_is_null(root)) return root;
    ig_a11y_set_value_str(ctx, root, assertive ? "assertive" : "polite");

    ig_builder_push(ctx, root);

    /* Subtle 3px semantic left accent strip */
    {
        ig_node_t bar = ig_build_box(ctx, &(const ig_box_t){
            .w = ig_px(3.0f), .h = ig_rem(1.85f), .no_shrink = true,
            .bg_tok = ftok, .radius_rem = 0.15f,
        });
        ig_node_set_pointer_events(ctx, bar, IG_PE_NONE);
    }

    /* Tone icon */
    ig_build_icon(ctx, ig_alert_tone_icon(tone), &(const ig_icon_spec_t){
        .size_rem = 1.15f, .fg_tok = ftok,
    });

    /* Title + Description column (grows cleanly and wraps down to 310px) */
    ig_node_t body = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_COL, .w = ig_grow(1.0f), .min_w = ig_px(0.0f), .gap = ig_rem(0.20f),
    });
    ig_builder_push(ctx, body);
    if (spec && !ig_sig_is_null(spec->title_sig)) {
        ig_build_text_bind(ctx, spec->title_sig, &(const ig_text_t){
            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
        });
    } else if (spec && spec->title && spec->title[0]) {
        ig_build_text(ctx, spec->title, &(const ig_text_t){
            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
        });
    }
    if (spec && !ig_sig_is_null(spec->desc_sig)) {
        ig_build_text_bind(ctx, spec->desc_sig, &(const ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
        });
    } else if (spec && spec->description && spec->description[0]) {
        ig_build_text(ctx, spec->description, &(const ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
        });
    }
    ig_builder_pop(ctx);

    if (spec && spec->dismissible) {
        ig_alert_rt_t *rt = (ig_alert_rt_t *)ig_scope_alloc(ctx, sizeof(ig_alert_rt_t));
        if (rt) {
            rt->root       = root;
            rt->vis_sig    = spec->visible_sig;
            rt->on_dismiss = spec->on_dismiss;
            rt->ud         = spec->ud;
            char dlbl[112];
            if (spec->title && spec->title[0]) {
                snprintf(dlbl, sizeof(dlbl), "Dismiss %.88s", spec->title);
            } else {
                snprintf(dlbl, sizeof(dlbl), "Dismiss alert");
            }
            ig_build_icon_button_plain_(ctx, &(const ig_icon_btn_t){
                .icon       = IG_ICON_CLOSE,
                .a11y_label = dlbl,
                .variant    = IG_BTN_GHOST,
                .on_click   = ig_alert_dismiss_cb,
                .ud         = rt,
            });
        }
    }

    ig_builder_pop(ctx);
    ctx->build_last = root;
    return root;
}

/* ==================== 5. IG_EMPTY_STATE ==================== */

ig_node_t ig_build_empty_state(ig_ctx_t *ctx, const ig_empty_state_t *spec) {
    if (!ctx) return IG_NODE_NULL;
    ig_icon_t icon = (spec && spec->icon != IG_ICON_NONE) ? spec->icon : IG_ICON_SEARCH;
    const char *title = (spec && spec->title && spec->title[0]) ? spec->title : "Nothing here yet";
    const char *a11y  = (spec && spec->a11y_label && spec->a11y_label[0]) ? spec->a11y_label : title;

    ig_node_t root = ig_build_box(ctx, &(const ig_box_t){
                    .dir     = IG_DIR_COL,
            .align_x = IG_CENTER,
            .align_y = IG_CENTER,
            .w       = ig_pct(100.0f),
            .pad     = ig_pad_xy_rem(0.95f, 1.45f),
            .gap     = ig_rem(0.65f),
                    .bg_tok     = IG_TOK_SURFACE_CARD,
            .radius_rem = 0.70f,
            .elev       = IG_ELEV_1,
            .inner_rim  = 0.14f,
        .role       = IG_A11Y_ROLE_REGION,
        .a11y_label = a11y,
    });
    if (ig_node_is_null(root)) return root;

    ig_builder_push(ctx, root);

    /* Circular tonal icon medallion */
    ig_node_t med = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .w = ig_rem(3.25f), .h = ig_rem(3.25f), .no_shrink = true,
        .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 1.65f, .inner_rim = 0.12f,
    });
    ig_builder_push(ctx, med);
    ig_build_icon(ctx, icon, &(const ig_icon_spec_t){
        .size_rem = 1.45f, .fg_tok = IG_TOK_FG_SECONDARY,
    });
    ig_builder_pop(ctx);

    /* Centered wrapping title */
    ig_build_text(ctx, title, &(const ig_text_t){
        .role   = IG_TYPE_H3,
        .fg_tok = IG_TOK_FG_PRIMARY,
        .wrap   = true,
        .align  = IG_TEXT_CENTER,
    });

    /* Centered wrapping description capped for comfortable reading */
    if (spec && spec->description && spec->description[0]) {
        ig_node_t dwrap = ig_build_box(ctx, &(const ig_box_t){
            .dir = IG_DIR_COL, .w = ig_pct(100.0f), .max_w = ig_rem(28.0f), .align_x = IG_CENTER,
        });
        ig_builder_push(ctx, dwrap);
        ig_build_text(ctx, spec->description, &(const ig_text_t){
            .role   = IG_TYPE_BODY,
            .fg_tok = IG_TOK_FG_SECONDARY,
            .wrap   = true,
            .align  = IG_TEXT_CENTER,
        });
        ig_builder_pop(ctx);
    }

    /* Optional primary Retry / Action button */
    if (spec && spec->action_label && spec->action_label[0]) {
        ig_build_button_plain_(ctx, &(const ig_btn_t){
            .label    = spec->action_label,
            .icon     = spec->action_icon,
            .variant  = IG_BTN_SOLID,
            .on_click = spec->on_action,
            .ud       = spec->ud,
        });
    }

    ig_builder_pop(ctx);
    ctx->build_last = root;
    return root;
}

/* ==================== 6. IG_RESOURCE_VIEW ==================== */
#include "ig_resource_view.h"
