#include "ig_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== Internal Growable Pool Helpers ==================== */

#define IG_SIG_GROW(alloc, ptr, old_cap, new_cap, type) \
    do { \
        type *_np = (type *)ig_grow_array_raw((alloc), (ptr), (old_cap), (new_cap), sizeof(type)); \
        if (!_np) return false; \
        (ptr) = _np; \
    } while (0)

static bool ig_scopes_grow(ig_ctx_t *ctx, uint32_t min_cap) {
    ig_scopes_soa_t *s = &ctx->scopes;
    if (min_cap <= s->cap) return true;
    uint32_t ncap = s->cap ? s->cap * 2u : 64u;
    while (ncap < min_cap) ncap *= 2u;
    if (ncap > IG_HANDLE_MAX_SLOTS) return false;
    const ig_alloc_t *a = &ctx->alloc;
    uint32_t ocap = s->cap;
    IG_SIG_GROW(a, s->alive,      ocap, ncap, uint8_t);
    IG_SIG_GROW(a, s->generation, ocap, ncap, uint16_t);
    uint32_t **u32s[14] = {
        &s->parent,        &s->first_child,     &s->last_child,   &s->prev_sib,
        &s->next_sib,      &s->first_sig,       &s->first_eff,    &s->first_cleanup,
        &s->first_timer,   &s->first_kv,        &s->first_node,   &s->first_listener,
        &s->first_frame_sub, &s->first_layout_obs
    };
    for (uint32_t k = 0u; k < 14u; k++) {
        uint32_t *np = (uint32_t *)ig_grow_array_raw(a, *u32s[k], ocap, ncap, sizeof(uint32_t));
        if (!np) return false;
        memset(np + ocap, 0xFF, (size_t)(ncap - ocap) * sizeof(uint32_t));
        *u32s[k] = np;
    }
    for (uint32_t i = ocap; i < ncap; i++) s->generation[i] = 1u;
    s->cap = ncap;
    return true;
}

static bool ig_sigs_grow(ig_ctx_t *ctx, uint32_t min_cap) {
    ig_sigs_soa_t *g = &ctx->sigs;
    if (min_cap <= g->cap) return true;
    uint32_t ncap = g->cap ? g->cap * 2u : 128u;
    while (ncap < min_cap) ncap *= 2u;
    if (ncap > IG_HANDLE_MAX_SLOTS) return false;
    const ig_alloc_t *a = &ctx->alloc;
    uint32_t ocap = g->cap;
    IG_SIG_GROW(a, g->alive,       ocap, ncap, uint8_t);
    IG_SIG_GROW(a, g->generation,  ocap, ncap, uint16_t);
    IG_SIG_GROW(a, g->kind,        ocap, ncap, ig_val_kind_t);
    IG_SIG_GROW(a, g->is_memo,     ocap, ncap, uint8_t);
    IG_SIG_GROW(a, g->state,       ocap, ncap, uint8_t);
    IG_SIG_GROW(a, g->version,     ocap, ncap, uint64_t);
    IG_SIG_GROW(a, g->depth,       ocap, ncap, uint32_t);
    IG_SIG_GROW(a, g->owner_scope, ocap, ncap, uint32_t);
    IG_SIG_GROW(a, g->scope_next,  ocap, ncap, uint32_t);
    IG_SIG_GROW(a, g->val_bool,    ocap, ncap, uint8_t);
    IG_SIG_GROW(a, g->val_i32,     ocap, ncap, int32_t);
    IG_SIG_GROW(a, g->val_f32,     ocap, ncap, float);
    IG_SIG_GROW(a, g->val_rgba,    ocap, ncap, ig_rgba_t);
    IG_SIG_GROW(a, g->val_str,     ocap, ncap, ig_str_buf_t);
    IG_SIG_GROW(a, g->val_ptr,     ocap, ncap, void *);
    IG_SIG_GROW(a, g->memo_fn,     ocap, ncap, ig_memo_fn_u);
    IG_SIG_GROW(a, g->memo_ud,     ocap, ncap, void *);
    IG_SIG_GROW(a, g->subs,        ocap, ncap, ig_u32_vec_t);
    IG_SIG_GROW(a, g->deps,        ocap, ncap, ig_dep_vec_t);
    for (uint32_t i = ocap; i < ncap; i++) {
        g->generation[i]  = 1u;
        g->owner_scope[i] = IG_INVALID_IDX;
        g->scope_next[i]  = IG_INVALID_IDX;
    }
    g->cap = ncap;
    return true;
}

static bool ig_effs_grow(ig_ctx_t *ctx, uint32_t min_cap) {
    ig_effs_soa_t *e = &ctx->effs;
    if (min_cap <= e->cap) return true;
    uint32_t ncap = e->cap ? e->cap * 2u : 64u;
    while (ncap < min_cap) ncap *= 2u;
    if (ncap > IG_HANDLE_MAX_SLOTS) return false;
    const ig_alloc_t *a = &ctx->alloc;
    uint32_t ocap = e->cap;
    IG_SIG_GROW(a, e->alive,       ocap, ncap, uint8_t);
    IG_SIG_GROW(a, e->generation,  ocap, ncap, uint16_t);
    IG_SIG_GROW(a, e->state,       ocap, ncap, uint8_t);
    IG_SIG_GROW(a, e->queued,      ocap, ncap, uint8_t);
    IG_SIG_GROW(a, e->depth,       ocap, ncap, uint32_t);
    IG_SIG_GROW(a, e->fn,          ocap, ncap, ig_effect_fn);
    IG_SIG_GROW(a, e->ud,          ocap, ncap, void *);
    IG_SIG_GROW(a, e->owner_scope, ocap, ncap, uint32_t);
    IG_SIG_GROW(a, e->inner_scope, ocap, ncap, ig_scope_t);
    IG_SIG_GROW(a, e->scope_next,  ocap, ncap, uint32_t);
    IG_SIG_GROW(a, e->deps,        ocap, ncap, ig_dep_vec_t);
    for (uint32_t i = ocap; i < ncap; i++) {
        e->generation[i]  = 1u;
        e->owner_scope[i] = IG_INVALID_IDX;
        e->scope_next[i]  = IG_INVALID_IDX;
    }
    e->cap = ncap;
    return true;
}

static void ig_dep_vec_push(const ig_alloc_t *a, ig_dep_vec_t *v, ig_sig_t sig, uint64_t ver) {
    for (uint32_t i = 0; i < v->count; i++) {
        if (v->data[i].sig.raw == sig.raw) {
            v->data[i].seen_ver = ver;
            return;
        }
    }
    if (v->count >= v->cap) {
        uint32_t ncap = v->cap ? v->cap * 2u : 4u;
        ig_dep_edge_t *nd = (ig_dep_edge_t *)ig_mem_realloc(a, v->data,
                                                               (size_t)ncap * sizeof(ig_dep_edge_t));
        if (!nd) return;
        v->data = nd;
        v->cap  = ncap;
    }
    v->data[v->count].sig      = sig;
    v->data[v->count].seen_ver = ver;
    v->count++;
}

static bool ig_obs_push(ig_ctx_t *ctx, uint32_t tag) {
    if (ctx->obs_stack_len >= ctx->obs_stack_cap) {
        uint32_t ncap = ctx->obs_stack_cap ? ctx->obs_stack_cap * 2u : 16u;
        uint32_t *np = (uint32_t *)ig_mem_realloc(&ctx->alloc, ctx->obs_stack,
                                                   (size_t)ncap * sizeof(uint32_t));
        if (!np) return false;
        ctx->obs_stack     = np;
        ctx->obs_stack_cap = ncap;
    }
    ctx->obs_stack[ctx->obs_stack_len++] = tag;
    return true;
}

static void ig_obs_pop(ig_ctx_t *ctx) {
    if (ctx->obs_stack_len > 0u) ctx->obs_stack_len--;
}

static void ig_enqueue_effect(ig_ctx_t *ctx, uint32_t eff_idx) {
    if (!ctx->effs.alive[eff_idx] || ctx->effs.queued[eff_idx]) return;
    if (ctx->pending_effs_len >= ctx->pending_effs_cap) {
        uint32_t ncap = ctx->pending_effs_cap ? ctx->pending_effs_cap * 2u : 32u;
        uint32_t *np = (uint32_t *)ig_mem_realloc(&ctx->alloc, ctx->pending_effs,
                                                   (size_t)ncap * sizeof(uint32_t));
        if (!np) return;
        ctx->pending_effs     = np;
        ctx->pending_effs_cap = ncap;
    }
    ctx->effs.queued[eff_idx] = 1u;
    ctx->pending_effs[ctx->pending_effs_len++] = eff_idx;
}

/* ==================== Context Init & Shutdown ==================== */

void ig_signal_init_ctx(ig_ctx_t *ctx) {
    ig_scopes_grow(ctx, 64u);
    ig_sigs_grow(ctx, 128u);
    ig_effs_grow(ctx, 64u);
    ctx->root_scope = ig_scope_create(ctx, IG_SCOPE_NULL);
    ig_scope_push(ctx, ctx->root_scope);
}

void ig_signal_shutdown_ctx(ig_ctx_t *ctx) {
    const ig_alloc_t *a = &ctx->alloc;

    for (uint32_t i = 0; i < ctx->sigs.count; i++) {
        ig_str_buf_free(&ctx->sigs.val_str[i]);
        ig_mem_free(a, ctx->sigs.subs[i].data);
        ig_mem_free(a, ctx->sigs.deps[i].data);
    }
    for (uint32_t i = 0; i < ctx->effs.count; i++) {
        ig_mem_free(a, ctx->effs.deps[i].data);
    }

    void *ptrs[56] = {
        ctx->scopes.free_stack, ctx->scopes.alive, ctx->scopes.generation, ctx->scopes.parent,
        ctx->scopes.first_child, ctx->scopes.last_child, ctx->scopes.prev_sib, ctx->scopes.next_sib,
        ctx->scopes.first_sig, ctx->scopes.first_eff, ctx->scopes.first_cleanup, ctx->scopes.first_timer,
        ctx->scopes.first_kv, ctx->scopes.first_node, ctx->scopes.first_listener,
        ctx->scopes.first_frame_sub, ctx->scopes.first_layout_obs,
        ctx->sigs.free_stack, ctx->sigs.alive, ctx->sigs.generation, ctx->sigs.kind, ctx->sigs.is_memo,
        ctx->sigs.state, ctx->sigs.version, ctx->sigs.depth, ctx->sigs.owner_scope, ctx->sigs.scope_next,
        ctx->sigs.val_bool, ctx->sigs.val_i32, ctx->sigs.val_f32, ctx->sigs.val_rgba, ctx->sigs.val_str,
        ctx->sigs.val_ptr, ctx->sigs.memo_fn, ctx->sigs.memo_ud, ctx->sigs.subs, ctx->sigs.deps,
        ctx->effs.free_stack, ctx->effs.alive, ctx->effs.generation, ctx->effs.state, ctx->effs.queued,
        ctx->effs.depth, ctx->effs.fn, ctx->effs.ud, ctx->effs.owner_scope, ctx->effs.inner_scope,
        ctx->effs.scope_next, ctx->effs.deps,
        ctx->cleanups, ctx->cleanup_free, ctx->kvs, ctx->kv_free,
        ctx->scope_stack, ctx->obs_stack, ctx->pending_effs
    };
    for (uint32_t k = 0u; k < 56u; k++) ig_mem_free(a, ptrs[k]);
}

/* ==================== Owned Reactive Scopes ==================== */

ig_scope_t ig_scope_create(ig_ctx_t *ctx, ig_scope_t parent) {
    if (!ctx) return IG_SCOPE_NULL;
    ig_scopes_soa_t *s = &ctx->scopes;
    uint32_t idx;
    if (s->free_count > 0u) {
        idx = s->free_stack[--s->free_count];
    } else {
        if (!ig_scopes_grow(ctx, s->count + 1u)) return IG_SCOPE_NULL;
        idx = s->count++;
    }

    uint32_t pidx = IG_INVALID_IDX;
    if (!ig_scope_is_null(parent)) {
        if (!ig_scope_resolve(ctx, parent, &pidx)) pidx = IG_INVALID_IDX;
    }

    s->alive[idx]         = 1u;
    s->parent[idx]        = pidx;
    s->first_child[idx]   = IG_INVALID_IDX;
    s->last_child[idx]    = IG_INVALID_IDX;
    s->prev_sib[idx]      = IG_INVALID_IDX;
    s->next_sib[idx]      = IG_INVALID_IDX;
    s->first_sig[idx]     = IG_INVALID_IDX;
    s->first_eff[idx]     = IG_INVALID_IDX;
    s->first_cleanup[idx] = IG_INVALID_IDX;
    s->first_timer[idx]   = IG_INVALID_IDX;
    s->first_kv[idx]       = IG_INVALID_IDX;
    s->first_node[idx]      = IG_INVALID_IDX;
    s->first_listener[idx]  = IG_INVALID_IDX;
    s->first_frame_sub[idx] = IG_INVALID_IDX;
    s->first_layout_obs[idx] = IG_INVALID_IDX;

    if (pidx != IG_INVALID_IDX) {
        uint32_t last = s->last_child[pidx];
        s->prev_sib[idx] = last;
        if (last != IG_INVALID_IDX) s->next_sib[last] = idx;
        else                         s->first_child[pidx] = idx;
        s->last_child[pidx] = idx;
    }

    s->alive_count++;
    ctx->perf_stats.scopes_created++;
    ig_scope_t h = { ig_handle_make(idx, s->generation[idx]) };
    return h;
}

void ig_scope_push(ig_ctx_t *ctx, ig_scope_t scope) {
    if (!ctx) return;
    if (ctx->scope_stack_len >= ctx->scope_stack_cap) {
        uint32_t ncap = ctx->scope_stack_cap ? ctx->scope_stack_cap * 2u : 16u;
        ig_scope_t *ns = (ig_scope_t *)ig_mem_realloc(&ctx->alloc, ctx->scope_stack,
                                                         (size_t)ncap * sizeof(ig_scope_t));
        if (!ns) return;
        ctx->scope_stack     = ns;
        ctx->scope_stack_cap = ncap;
    }
    ctx->scope_stack[ctx->scope_stack_len++] = scope;
}

void ig_scope_pop(ig_ctx_t *ctx) {
    if (!ctx || ctx->scope_stack_len == 0u) return;
    ctx->scope_stack_len--;
}

ig_scope_t ig_scope_current(const ig_ctx_t *ctx) {
    if (!ctx) return IG_SCOPE_NULL;
    if (ctx->scope_stack_len > 0u) return ctx->scope_stack[ctx->scope_stack_len - 1u];
    return ctx->root_scope;
}

ig_scope_t ig_scope_root(const ig_ctx_t *ctx) {
    return ctx ? ctx->root_scope : IG_SCOPE_NULL;
}

bool ig_scope_is_alive(const ig_ctx_t *ctx, ig_scope_t scope) {
    return ig_scope_resolve(ctx, scope, NULL);
}

uint32_t ig_scope_alive_count(const ig_ctx_t *ctx) {
    return ctx ? ctx->scopes.alive_count : 0u;
}

void ig_on_cleanup(ig_ctx_t *ctx, ig_cleanup_fn fn, void *ud) {
    if (!ctx || !fn) return;
    uint32_t sidx = 0u;
    if (!ig_scope_resolve(ctx, ig_scope_current(ctx), &sidx)) return;

    uint32_t rec_idx;
    if (ctx->cleanup_free_count > 0u) {
        rec_idx = ctx->cleanup_free[--ctx->cleanup_free_count];
    } else {
        if (ctx->cleanup_count >= ctx->cleanup_cap) {
            uint32_t ncap = ctx->cleanup_cap ? ctx->cleanup_cap * 2u : 32u;
            ig_cleanup_rec_t *nc = (ig_cleanup_rec_t *)ig_mem_realloc(
                &ctx->alloc, ctx->cleanups, (size_t)ncap * sizeof(ig_cleanup_rec_t));
            if (!nc) return;
            ctx->cleanups    = nc;
            ctx->cleanup_cap = ncap;
        }
        rec_idx = ctx->cleanup_count++;
    }
    ctx->cleanups[rec_idx].fn   = fn;
    ctx->cleanups[rec_idx].ud   = ud;
    ctx->cleanups[rec_idx].next = ctx->scopes.first_cleanup[sidx];
    ctx->scopes.first_cleanup[sidx] = rec_idx;
}

typedef union {
    ig_alloc_t alloc;
    uint64_t    _align_u64;
    double      _align_f64;
    void       *_align_ptr;
    uint8_t     _pad[32];
} ig_scope_alloc_hdr_t;

static void ig_scope_alloc_free(void *ud) {
    ig_scope_alloc_hdr_t *hdr = (ig_scope_alloc_hdr_t *)ud;
    if (!hdr) return;
    ig_alloc_t a = hdr->alloc;
    ig_mem_free(&a, hdr);
}

void *ig_scope_alloc(ig_ctx_t *ctx, size_t size) {
    if (!ctx || size == 0u) return NULL;
    if (!ig_scope_resolve(ctx, ig_scope_current(ctx), NULL)) return NULL;
    size_t total = sizeof(ig_scope_alloc_hdr_t) + size;
    if (total < size) return NULL;
    ig_scope_alloc_hdr_t *hdr = (ig_scope_alloc_hdr_t *)ig_mem_calloc(&ctx->alloc, 1u, total);
    if (!hdr) return NULL;
    hdr->alloc = ctx->alloc;
    ig_on_cleanup(ctx, ig_scope_alloc_free, hdr);
    return (void *)(hdr + 1);
}

void *ig_scope_calloc(ig_ctx_t *ctx, size_t count, size_t size) {
    if (!ctx || count == 0u || size == 0u) return NULL;
    if (count > ((size_t)-1) / size) return NULL;
    return ig_scope_alloc(ctx, count * size);
}

/* ==================== Scoped Context (ig_provide / ig_use_context) ==================== */

void ig_provide(ig_ctx_t *ctx, ig_ctx_key_t key, void *value) {
    if (!ctx) return;
    uint32_t sidx = 0u;
    if (!ig_scope_resolve(ctx, ig_scope_current(ctx), &sidx)) return;

    /* Update existing key in same scope if present */
    for (uint32_t k = ctx->scopes.first_kv[sidx]; k != IG_INVALID_IDX; k = ctx->kvs[k].next) {
        if (ctx->kvs[k].key == key) {
            ctx->kvs[k].value = value;
            return;
        }
    }

    uint32_t kv_idx;
    if (ctx->kv_free_count > 0u) {
        kv_idx = ctx->kv_free[--ctx->kv_free_count];
    } else {
        if (ctx->kv_count >= ctx->kv_cap) {
            uint32_t ncap = ctx->kv_cap ? ctx->kv_cap * 2u : 32u;
            ig_ctx_kv_t *nk = (ig_ctx_kv_t *)ig_mem_realloc(
                &ctx->alloc, ctx->kvs, (size_t)ncap * sizeof(ig_ctx_kv_t));
            if (!nk) return;
            ctx->kvs    = nk;
            ctx->kv_cap = ncap;
        }
        kv_idx = ctx->kv_count++;
    }
    ctx->kvs[kv_idx].key   = key;
    ctx->kvs[kv_idx].value = value;
    ctx->kvs[kv_idx].next  = ctx->scopes.first_kv[sidx];
    ctx->scopes.first_kv[sidx] = kv_idx;
}

void *ig_use_context(const ig_ctx_t *ctx, ig_ctx_key_t key) {
    if (!ctx) return NULL;
    uint32_t sidx = 0u;
    if (!ig_scope_resolve(ctx, ig_scope_current(ctx), &sidx)) return NULL;
    while (sidx != IG_INVALID_IDX && ctx->scopes.alive[sidx]) {
        for (uint32_t k = ctx->scopes.first_kv[sidx]; k != IG_INVALID_IDX; k = ctx->kvs[k].next) {
            if (ctx->kvs[k].key == key) return ctx->kvs[k].value;
        }
        sidx = ctx->scopes.parent[sidx];
    }
    return NULL;
}

/* Node <-> Scope O(1) doubly-linked registration hooks */
void ig_signal_register_node(ig_ctx_t *ctx, uint32_t node_idx) {
    ig_scope_t cur = ig_scope_current(ctx);
    uint32_t sidx = 0u;
    if (!ig_scope_resolve(ctx, cur, &sidx)) return;
    uint32_t head = ctx->scopes.first_node[sidx];
    ctx->nodes.scope[node_idx]      = cur;
    ctx->nodes.scope_prev[node_idx] = IG_INVALID_IDX;
    ctx->nodes.scope_next[node_idx] = head;
    if (head != IG_INVALID_IDX) ctx->nodes.scope_prev[head] = node_idx;
    ctx->scopes.first_node[sidx]    = node_idx;
}

void ig_signal_unregister_node(ig_ctx_t *ctx, uint32_t node_idx) {
    ig_scope_t sc = ctx->nodes.scope[node_idx];
    ctx->nodes.scope[node_idx] = IG_SCOPE_NULL;
    uint32_t prev = ctx->nodes.scope_prev[node_idx];
    uint32_t next = ctx->nodes.scope_next[node_idx];
    ctx->nodes.scope_prev[node_idx] = IG_INVALID_IDX;
    ctx->nodes.scope_next[node_idx] = IG_INVALID_IDX;

    /* Always relink doubly-linked neighbors unconditionally, even if scope is mid-teardown */
    if (prev != IG_INVALID_IDX) {
        ctx->nodes.scope_next[prev] = next;
    } else if (sc.raw != 0u) {
        uint32_t raw_sidx = ig_handle_idx(sc.raw);
        if (raw_sidx < ctx->scopes.count && ctx->scopes.first_node[raw_sidx] == node_idx) {
            ctx->scopes.first_node[raw_sidx] = next;
        }
    }
    if (next != IG_INVALID_IDX) {
        ctx->nodes.scope_prev[next] = prev;
    }
}

void ig_signal_attach_owned_scope(ig_ctx_t *ctx, ig_node_t node, ig_scope_t scope) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ctx->nodes.owned_scope[idx] = scope;
}

/* ==================== Internal Signal/Effect Teardown ==================== */

static void ig_sig_clear_deps(ig_ctx_t *ctx, uint32_t memo_idx) {
    ig_dep_vec_t *deps = &ctx->sigs.deps[memo_idx];
    for (uint32_t i = 0; i < deps->count; i++) {
        uint32_t src_idx = 0u;
        if (ig_sig_resolve(ctx, deps->data[i].sig, &src_idx)) {
            ig_u32_vec_remove_swap(&ctx->sigs.subs[src_idx], memo_idx);
        }
    }
    deps->count = 0u;
}

static void ig_eff_clear_deps(ig_ctx_t *ctx, uint32_t eff_idx) {
    ig_dep_vec_t *deps = &ctx->effs.deps[eff_idx];
    uint32_t tag = IG_OBS_EFFECT | eff_idx;
    for (uint32_t i = 0; i < deps->count; i++) {
        uint32_t src_idx = 0u;
        if (ig_sig_resolve(ctx, deps->data[i].sig, &src_idx)) {
            ig_u32_vec_remove_swap(&ctx->sigs.subs[src_idx], tag);
        }
    }
    deps->count = 0u;
}

static void ig_sig_destroy_idx(ig_ctx_t *ctx, uint32_t idx) {
    ig_sigs_soa_t *g = &ctx->sigs;
    if (!g->alive[idx]) return;
    ig_sig_clear_deps(ctx, idx);

    g->alive[idx]      = 0u;
    g->generation[idx] = ig_gen_next(g->generation[idx]);
    g->subs[idx].count = 0u;
    g->owner_scope[idx] = IG_INVALID_IDX;
    g->scope_next[idx]  = IG_INVALID_IDX;
    ig_str_buf_clear(&g->val_str[idx]);
    if (g->alive_count > 0u) g->alive_count--;

    if (g->free_count >= g->free_cap) {
        uint32_t ncap = g->free_cap ? g->free_cap * 2u : 64u;
        uint32_t *nf = (uint32_t *)ig_mem_realloc(&ctx->alloc, g->free_stack,
                                                   (size_t)ncap * sizeof(uint32_t));
        if (nf) { g->free_stack = nf; g->free_cap = ncap; }
    }
    if (g->free_count < g->free_cap) g->free_stack[g->free_count++] = idx;
}

void ig_sig_dispose(ig_ctx_t *ctx, ig_sig_t sig) {
    uint32_t idx = 0u;
    if (!ig_sig_resolve(ctx, sig, &idx)) return;
    uint32_t sidx = ctx->sigs.owner_scope[idx];
    if (sidx != IG_INVALID_IDX && sidx < ctx->scopes.count && ctx->scopes.alive[sidx]) {
        uint32_t *pp = &ctx->scopes.first_sig[sidx];
        while (*pp != IG_INVALID_IDX) {
            if (*pp == idx) {
                *pp = ctx->sigs.scope_next[idx];
                break;
            }
            pp = &ctx->sigs.scope_next[*pp];
        }
    }
    ig_sig_destroy_idx(ctx, idx);
}

static void ig_eff_destroy_idx(ig_ctx_t *ctx, uint32_t idx) {
    ig_effs_soa_t *e = &ctx->effs;
    if (!e->alive[idx]) return;

    ig_scope_t inner = e->inner_scope[idx];
    e->alive[idx]       = 0u;
    e->queued[idx]      = 0u;
    e->generation[idx]  = ig_gen_next(e->generation[idx]);
    e->inner_scope[idx] = IG_SCOPE_NULL;
    e->owner_scope[idx] = IG_INVALID_IDX;
    e->scope_next[idx]  = IG_INVALID_IDX;
    if (e->alive_count > 0u) e->alive_count--;

    ig_eff_clear_deps(ctx, idx);

    if (!ig_scope_is_null(inner)) ig_scope_dispose(ctx, inner);

    if (e->free_count >= e->free_cap) {
        uint32_t ncap = e->free_cap ? e->free_cap * 2u : 32u;
        uint32_t *nf = (uint32_t *)ig_mem_realloc(&ctx->alloc, e->free_stack,
                                                   (size_t)ncap * sizeof(uint32_t));
        if (nf) { e->free_stack = nf; e->free_cap = ncap; }
    }
    if (e->free_count < e->free_cap) e->free_stack[e->free_count++] = idx;
}

void ig_scope_dispose(ig_ctx_t *ctx, ig_scope_t scope) {
    uint32_t sidx = 0u;
    if (!ig_scope_resolve(ctx, scope, &sidx)) return;
    ctx->perf_stats.scopes_disposed++;

    ig_scopes_soa_t *s = &ctx->scopes;

    /* Unlink from parent scope */
    uint32_t pidx = s->parent[sidx];
    if (pidx != IG_INVALID_IDX && s->alive[pidx]) {
        uint32_t prev = s->prev_sib[sidx];
        uint32_t next = s->next_sib[sidx];
        if (prev != IG_INVALID_IDX) s->next_sib[prev] = next;
        else                         s->first_child[pidx] = next;
        if (next != IG_INVALID_IDX) s->prev_sib[next] = prev;
        else                         s->last_child[pidx] = prev;
    }

    /* Mark dead + bump generation BEFORE cascading to guarantee re-entrancy safety */
    s->alive[sidx]      = 0u;
    s->generation[sidx] = ig_gen_next(s->generation[sidx]);
    if (s->alive_count > 0u) s->alive_count--;

    /* Wrap entire scope teardown in a reactive batch so no mid-teardown signal
     * write from a cleanup can flush against half-disposed sibling effects/listeners. */
    ig_batch_begin(ctx);

    /* 1. Snapshot & detach child scopes, then dispose via generational handles */
    {
        ig_scope_t stack_ch[32];
        ig_scope_t *ch_list = stack_ch;
        uint32_t ch_cnt = 0u, ch_cap = 32u;
        uint32_t c = s->first_child[sidx];
        s->first_child[sidx] = IG_INVALID_IDX;
        s->last_child[sidx]  = IG_INVALID_IDX;
        while (c != IG_INVALID_IDX) {
            uint32_t next = s->next_sib[c];
            s->parent[c]   = IG_INVALID_IDX;
            s->prev_sib[c] = IG_INVALID_IDX;
            s->next_sib[c] = IG_INVALID_IDX;
            if (s->alive[c]) {
                if (ch_cnt >= ch_cap) {
                    uint32_t ncap = ch_cap * 2u;
                    ig_scope_t *nl = (ig_scope_t *)ig_mem_realloc(
                        &ctx->alloc, ch_list == stack_ch ? NULL : ch_list,
                        (size_t)ncap * sizeof(ig_scope_t));
                    if (nl) {
                        if (ch_list == stack_ch) memcpy(nl, stack_ch, sizeof(stack_ch));
                        ch_list = nl;
                        ch_cap  = ncap;
                    }
                }
                if (ch_cnt < ch_cap) {
                    ch_list[ch_cnt++].raw = ig_handle_make(c, s->generation[c]);
                }
            }
            c = next;
        }
        for (uint32_t i = 0u; i < ch_cnt; i++) {
            ig_scope_dispose(ctx, ch_list[i]);
        }
        if (ch_list != stack_ch) ig_mem_free(&ctx->alloc, ch_list);
    }

    /* 2. Cancel scope-owned timers, frame subs, layout observers & event listeners BEFORE freeing heap userdata in cleanups */
    ig_async_cancel_scope_timers(ctx, sidx);
    ig_shader_cancel_scope_frames(ctx, sidx);
    ig_layout_cancel_scope_obs(ctx, sidx);
    ig_event_cancel_scope_listeners(ctx, sidx);

    /* 3. Snapshot & detach effects owned by this scope, then dispose via generational handles */
    {
        ig_effect_t stack_ef[32];
        ig_effect_t *ef_list = stack_ef;
        uint32_t ef_cnt = 0u, ef_cap = 32u;
        uint32_t eff = s->first_eff[sidx];
        s->first_eff[sidx] = IG_INVALID_IDX;
        while (eff != IG_INVALID_IDX) {
            uint32_t next = ctx->effs.scope_next[eff];
            ctx->effs.owner_scope[eff] = IG_INVALID_IDX;
            ctx->effs.scope_next[eff]  = IG_INVALID_IDX;
            if (ctx->effs.alive[eff]) {
                if (ef_cnt >= ef_cap) {
                    uint32_t ncap = ef_cap * 2u;
                    ig_effect_t *nl = (ig_effect_t *)ig_mem_realloc(
                        &ctx->alloc, ef_list == stack_ef ? NULL : ef_list,
                        (size_t)ncap * sizeof(ig_effect_t));
                    if (nl) {
                        if (ef_list == stack_ef) memcpy(nl, stack_ef, sizeof(stack_ef));
                        ef_list = nl;
                        ef_cap  = ncap;
                    }
                }
                if (ef_cnt < ef_cap) {
                    ef_list[ef_cnt++].raw = ig_handle_make(eff, ctx->effs.generation[eff]);
                }
            }
            eff = next;
        }
        for (uint32_t i = 0u; i < ef_cnt; i++) {
            uint32_t eidx = 0u;
            if (ig_eff_resolve(ctx, ef_list[i], &eidx)) {
                ig_eff_destroy_idx(ctx, eidx);
            }
        }
        if (ef_list != stack_ef) ig_mem_free(&ctx->alloc, ef_list);
    }

    /* 4. Snapshot & detach scene nodes created inside this scope, then destroy via handles
     * (immune to reparenting where destroying node C also destroys earlier sibling B) */
    {
        ig_node_t stack_nd[32];
        ig_node_t *nd_list = stack_nd;
        uint32_t nd_cnt = 0u, nd_cap = 32u;
        uint32_t nidx = s->first_node[sidx];
        s->first_node[sidx] = IG_INVALID_IDX;
        while (nidx != IG_INVALID_IDX) {
            uint32_t next = ctx->nodes.scope_next[nidx];
            ctx->nodes.scope[nidx]      = IG_SCOPE_NULL;
            ctx->nodes.scope_prev[nidx] = IG_INVALID_IDX;
            ctx->nodes.scope_next[nidx] = IG_INVALID_IDX;
            if (ctx->nodes.alive[nidx]) {
                if (nd_cnt >= nd_cap) {
                    uint32_t ncap = nd_cap * 2u;
                    ig_node_t *nl = (ig_node_t *)ig_mem_realloc(
                        &ctx->alloc, nd_list == stack_nd ? NULL : nd_list,
                        (size_t)ncap * sizeof(ig_node_t));
                    if (nl) {
                        if (nd_list == stack_nd) memcpy(nl, stack_nd, sizeof(stack_nd));
                        nd_list = nl;
                        nd_cap  = ncap;
                    }
                }
                if (nd_cnt < nd_cap) {
                    nd_list[nd_cnt++] = ig_node_from_idx(ctx, nidx);
                }
            }
            nidx = next;
        }
        for (uint32_t i = 0u; i < nd_cnt; i++) {
            if (ig_node_is_alive(ctx, nd_list[i])) {
                ig_node_destroy(ctx, nd_list[i]);
            }
        }
        if (nd_list != stack_nd) ig_mem_free(&ctx->alloc, nd_list);
    }

    /* 5. Run on_cleanup callbacks in LIFO order */
    uint32_t cl = s->first_cleanup[sidx];
    s->first_cleanup[sidx] = IG_INVALID_IDX;
    while (cl != IG_INVALID_IDX) {
        uint32_t next = ctx->cleanups[cl].next;
        ig_cleanup_fn fn = ctx->cleanups[cl].fn;
        void          *ud = ctx->cleanups[cl].ud;
        ctx->cleanups[cl].fn = NULL;
        ctx->cleanups[cl].ud = NULL;
        if (ctx->cleanup_free_count >= ctx->cleanup_free_cap) {
            uint32_t ncap = ctx->cleanup_free_cap ? ctx->cleanup_free_cap * 2u : 32u;
            uint32_t *nf = (uint32_t *)ig_mem_realloc(&ctx->alloc, ctx->cleanup_free,
                                                       (size_t)ncap * sizeof(uint32_t));
            if (nf) { ctx->cleanup_free = nf; ctx->cleanup_free_cap = ncap; }
        }
        if (ctx->cleanup_free_count < ctx->cleanup_free_cap) {
            ctx->cleanup_free[ctx->cleanup_free_count++] = cl;
        }
        if (fn) fn(ud);
        cl = next;
    }

    /* 6. Destroy signals/memos owned by this scope */
    uint32_t sig = s->first_sig[sidx];
    s->first_sig[sidx] = IG_INVALID_IDX;
    while (sig != IG_INVALID_IDX) {
        uint32_t next = ctx->sigs.scope_next[sig];
        ig_sig_destroy_idx(ctx, sig);
        sig = next;
    }

    /* 7. Release scoped context KV records */
    uint32_t kv = s->first_kv[sidx];
    s->first_kv[sidx] = IG_INVALID_IDX;
    while (kv != IG_INVALID_IDX) {
        uint32_t next = ctx->kvs[kv].next;
        if (ctx->kv_free_count >= ctx->kv_free_cap) {
            uint32_t ncap = ctx->kv_free_cap ? ctx->kv_free_cap * 2u : 32u;
            uint32_t *nf = (uint32_t *)ig_mem_realloc(&ctx->alloc, ctx->kv_free,
                                                       (size_t)ncap * sizeof(uint32_t));
            if (nf) { ctx->kv_free = nf; ctx->kv_free_cap = ncap; }
        }
        if (ctx->kv_free_count < ctx->kv_free_cap) ctx->kv_free[ctx->kv_free_count++] = kv;
        kv = next;
    }

    /* Return scope slot to freelist */
    s->parent[sidx]   = IG_INVALID_IDX;
    s->prev_sib[sidx] = IG_INVALID_IDX;
    s->next_sib[sidx] = IG_INVALID_IDX;
    if (s->free_count >= s->free_cap) {
        uint32_t ncap = s->free_cap ? s->free_cap * 2u : 32u;
        uint32_t *nf = (uint32_t *)ig_mem_realloc(&ctx->alloc, s->free_stack,
                                                   (size_t)ncap * sizeof(uint32_t));
        if (nf) { s->free_stack = nf; s->free_cap = ncap; }
    }
    if (s->free_count < s->free_cap) s->free_stack[s->free_count++] = sidx;

    /* Flush any surviving outer effects triggered by cleanup callbacks */
    ig_batch_end(ctx);
}

/* ==================== Push-Pull Glitch-Free Reactive Propagation ==================== */


static void ig_track_read(ig_ctx_t *ctx, uint32_t sig_idx) {
    if (ctx->untrack_depth > 0u || ctx->obs_stack_len == 0u) return;
    uint32_t obs = ctx->obs_stack[ctx->obs_stack_len - 1u];
    ig_sig_t sig_h = { ig_handle_make(sig_idx, ctx->sigs.generation[sig_idx]) };
    uint64_t ver = ctx->sigs.version[sig_idx];
    uint32_t src_depth = ctx->sigs.depth[sig_idx];

    if (obs & IG_OBS_EFFECT) {
        uint32_t eidx = obs & ~IG_OBS_EFFECT;
        if (!ctx->effs.alive[eidx]) return;
        ig_dep_vec_push(&ctx->alloc, &ctx->effs.deps[eidx], sig_h, ver);
        ig_u32_vec_push(&ctx->alloc, &ctx->sigs.subs[sig_idx], obs);
        if (src_depth + 1u > ctx->effs.depth[eidx]) ctx->effs.depth[eidx] = src_depth + 1u;
    } else {
        uint32_t midx = obs;
        if (midx == sig_idx || !ctx->sigs.alive[midx]) return;
        ig_dep_vec_push(&ctx->alloc, &ctx->sigs.deps[midx], sig_h, ver);
        ig_u32_vec_push(&ctx->alloc, &ctx->sigs.subs[sig_idx], midx);
        if (src_depth + 1u > ctx->sigs.depth[midx]) ctx->sigs.depth[midx] = src_depth + 1u;
    }
}

static void ig_mark_downstream(ig_ctx_t *ctx, uint32_t sig_idx, uint8_t target_state) {
    ig_u32_vec_t *subs = &ctx->sigs.subs[sig_idx];
    for (uint32_t i = 0; i < subs->count; i++) {
        uint32_t obs = subs->data[i];
        if (obs & IG_OBS_EFFECT) {
            uint32_t eidx = obs & ~IG_OBS_EFFECT;
            if (!ctx->effs.alive[eidx]) continue;
            if (ctx->effs.state[eidx] < target_state) ctx->effs.state[eidx] = target_state;
            ig_enqueue_effect(ctx, eidx);
        } else {
            uint32_t midx = obs;
            if (!ctx->sigs.alive[midx]) continue;
            if (ctx->sigs.state[midx] < target_state) {
                ctx->sigs.state[midx] = target_state;
                /* Transitive subscribers become CHECK so equality short-circuiting works */
                ig_mark_downstream(ctx, midx, IG_REACT_CHECK);
            }
        }
    }
}

static void ig_sig_changed(ig_ctx_t *ctx, uint32_t idx) {
    ctx->sigs.version[idx]++;
    ctx->perf_stats.signal_writes++;
    if (ctx->trace_enabled) {
        ig_trace_record(ctx, IG_TRACE_SIGNAL_WRITE,
                         ig_handle_make(idx, ctx->sigs.generation[idx]),
                         (uint32_t)ctx->sigs.kind[idx],
                         ctx->sigs.subs[idx].count,
                         ctx->sigs.version[idx]);
    }
    ig_mark_downstream(ctx, idx, IG_REACT_DIRTY);
    if (ctx->batch_depth == 0u && !ctx->flushing) {
        ig_reactive_flush(ctx);
    }
}

static void ig_memo_recompute(ig_ctx_t *ctx, uint32_t idx) {
    ig_sigs_soa_t *g = &ctx->sigs;
    if (g->state[idx] == IG_REACT_COMPUTING) return; /* break cyclic memo evaluation safely */
    g->state[idx] = IG_REACT_COMPUTING;
    ig_sig_clear_deps(ctx, idx);
    g->depth[idx] = 1u;

    if (!ig_obs_push(ctx, idx)) {
        g->state[idx] = IG_REACT_CLEAN;
        return;
    }
    uint32_t saved_untrack = ctx->untrack_depth;
    ctx->untrack_depth = 0u;
    bool changed = false;
    void *ud = g->memo_ud[idx];

    switch (g->kind[idx]) {
        case IG_VAL_BOOL: {
            bool nv = g->memo_fn[idx].fn_bool ? g->memo_fn[idx].fn_bool(ctx, ud) : false;
            if ((g->val_bool[idx] != 0u) != nv || g->version[idx] == 0u) {
                g->val_bool[idx] = nv ? 1u : 0u;
                changed = true;
            }
            break;
        }
        case IG_VAL_I32: {
            int32_t nv = g->memo_fn[idx].fn_i32 ? g->memo_fn[idx].fn_i32(ctx, ud) : 0;
            if (g->val_i32[idx] != nv || g->version[idx] == 0u) {
                g->val_i32[idx] = nv;
                changed = true;
            }
            break;
        }
        case IG_VAL_F32: {
            float nv = g->memo_fn[idx].fn_f32 ? g->memo_fn[idx].fn_f32(ctx, ud) : 0.0f;
            if (fabsf(g->val_f32[idx] - nv) > 1e-6f || g->version[idx] == 0u) {
                g->val_f32[idx] = nv;
                changed = true;
            }
            break;
        }
        case IG_VAL_RGBA: {
            ig_rgba_t nv = g->memo_fn[idx].fn_rgba
                          ? g->memo_fn[idx].fn_rgba(ctx, ud) : ig_rgba(0, 0, 0, 0);
            if (!ig_rgba_eq(g->val_rgba[idx], nv) || g->version[idx] == 0u) {
                g->val_rgba[idx] = nv;
                changed = true;
            }
            break;
        }
        case IG_VAL_STR: {
            ig_str_buf_t tmp;
            ig_str_buf_init(&tmp, ctx->alloc);
            if (g->memo_fn[idx].fn_str) g->memo_fn[idx].fn_str(ctx, &tmp, ud);
            const char *ns = ig_str_buf_cstr(&tmp);
            const char *os = ig_str_buf_cstr(&g->val_str[idx]);
            if (strcmp(ns, os) != 0 || g->version[idx] == 0u) {
                ig_str_buf_set(&g->val_str[idx], ns, tmp.len);
                changed = true;
            }
            ig_str_buf_free(&tmp);
            break;
        }
        case IG_VAL_PTR: {
            void *nv = g->memo_fn[idx].fn_ptr ? g->memo_fn[idx].fn_ptr(ctx, ud) : NULL;
            if (g->val_ptr[idx] != nv || g->version[idx] == 0u) {
                g->val_ptr[idx] = nv;
                changed = true;
            }
            break;
        }
    }
    ctx->untrack_depth = saved_untrack;
    ig_obs_pop(ctx);

    g->state[idx] = IG_REACT_CLEAN;
    if (changed) g->version[idx]++;
}

void ig_memo_ensure_fresh(ig_ctx_t *ctx, uint32_t idx) {
    ig_sigs_soa_t *g = &ctx->sigs;
    if (!g->alive[idx] || !g->is_memo[idx] ||
        g->state[idx] == IG_REACT_CLEAN || g->state[idx] == IG_REACT_COMPUTING) {
        return;
    }

    if (g->state[idx] == IG_REACT_CHECK) {
        g->state[idx] = IG_REACT_COMPUTING;
        bool any_changed = false;
        for (uint32_t i = 0; i < g->deps[idx].count; i++) {
            ig_dep_edge_t edge = g->deps[idx].data[i];
            uint32_t dep_idx = 0u;
            if (!ig_sig_resolve(ctx, edge.sig, &dep_idx)) {
                any_changed = true;
                break;
            }
            if (g->is_memo[dep_idx] && g->state[dep_idx] != IG_REACT_CLEAN &&
                g->state[dep_idx] != IG_REACT_COMPUTING) {
                ig_memo_ensure_fresh(ctx, dep_idx);
            }
            if (g->version[dep_idx] != edge.seen_ver) {
                any_changed = true;
                break;
            }
        }
        if (!any_changed) {
            g->state[idx] = IG_REACT_CLEAN;
            return;
        }
        g->state[idx] = IG_REACT_DIRTY;
    }

    if (g->state[idx] == IG_REACT_DIRTY) {
        ig_memo_recompute(ctx, idx);
    }
}

static bool ig_scope_is_empty(const ig_ctx_t *ctx, ig_scope_t scope) {
    uint32_t sidx = 0u;
    if (!ig_scope_resolve(ctx, scope, &sidx)) return false;
    const ig_scopes_soa_t *s = &ctx->scopes;
    return s->first_child[sidx]      == IG_INVALID_IDX &&
           s->first_sig[sidx]        == IG_INVALID_IDX &&
           s->first_eff[sidx]        == IG_INVALID_IDX &&
           s->first_cleanup[sidx]    == IG_INVALID_IDX &&
           s->first_timer[sidx]      == IG_INVALID_IDX &&
           s->first_kv[sidx]         == IG_INVALID_IDX &&
           s->first_node[sidx]       == IG_INVALID_IDX &&
           s->first_listener[sidx]   == IG_INVALID_IDX &&
           s->first_frame_sub[sidx]  == IG_INVALID_IDX &&
           s->first_layout_obs[sidx] == IG_INVALID_IDX;
}

static void ig_eff_run_idx(ig_ctx_t *ctx, uint32_t eidx) {
    ig_effs_soa_t *e = &ctx->effs;
    if (!e->alive[eidx]) return;

    if (e->state[eidx] == IG_REACT_CHECK) {
        bool any_changed = false;
        for (uint32_t i = 0; i < e->deps[eidx].count; i++) {
            ig_dep_edge_t edge = e->deps[eidx].data[i];
            uint32_t dep_idx = 0u;
            if (!ig_sig_resolve(ctx, edge.sig, &dep_idx)) {
                any_changed = true;
                break;
            }
            if (ctx->sigs.is_memo[dep_idx] && ctx->sigs.state[dep_idx] != IG_REACT_CLEAN) {
                ig_memo_ensure_fresh(ctx, dep_idx);
            }
            if (ctx->sigs.version[dep_idx] != edge.seen_ver) {
                any_changed = true;
                break;
            }
        }
        if (!any_changed) {
            e->state[eidx] = IG_REACT_CLEAN;
            return;
        }
    }

    /* Reuse previous empty inner scope in O(1) (0 scope churn on pure ig_bind_* /
     * stateless effects); only dispose & recreate when the previous run owned resources. */
    ig_scope_t inner = IG_SCOPE_NULL;
    if (!ig_scope_is_null(e->inner_scope[eidx])) {
        ig_scope_t old_inner = e->inner_scope[eidx];
        if (ig_scope_is_empty(ctx, old_inner)) {
            inner = old_inner;
        } else {
            e->inner_scope[eidx] = IG_SCOPE_NULL;
            ig_scope_dispose(ctx, old_inner);
        }
    }
    if (!e->alive[eidx]) return;

    if (ig_scope_is_null(inner)) {
        ig_scope_t owner_h = IG_SCOPE_NULL;
        if (e->owner_scope[eidx] != IG_INVALID_IDX && ctx->scopes.alive[e->owner_scope[eidx]]) {
            owner_h.raw = ig_handle_make(e->owner_scope[eidx], ctx->scopes.generation[e->owner_scope[eidx]]);
        }
        inner = ig_scope_create(ctx, owner_h);
        e->inner_scope[eidx] = inner;
    }

    ig_eff_clear_deps(ctx, eidx);
    e->state[eidx] = IG_REACT_CLEAN;
    e->depth[eidx] = 1u;

    ig_scope_push(ctx, inner);
    if (ig_obs_push(ctx, IG_OBS_EFFECT | eidx)) {
        uint32_t saved_untrack = ctx->untrack_depth;
        ctx->untrack_depth = 0u;
        ctx->perf_stats.effect_runs++;
        if (e->fn[eidx]) e->fn[eidx](ctx, e->ud[eidx]);
        ctx->untrack_depth = saved_untrack;
        ig_obs_pop(ctx);
    }
    ig_scope_pop(ctx);
}

void ig_reactive_flush(ig_ctx_t *ctx) {
    if (!ctx || ctx->batch_depth > 0u || ctx->flushing) return;
    ctx->flushing = true;

    uint64_t guard = 0u;
    uint64_t max_steps = (uint64_t)ctx->effs.alive_count * 8u + 4096u;
    while (ctx->pending_effs_len > 0u) {
        uint64_t dyn_cap = (uint64_t)ctx->effs.alive_count * 8u + 4096u;
        if (dyn_cap > max_steps) max_steps = dyn_cap;
        if (guard >= max_steps) {
            /* Infinite reactive cycle detected: clear remaining queued flags so nothing wedges */
            ctx->perf_stats.effect_cycle_trips++;
            for (uint32_t i = 0u; i < ctx->pending_effs_len; i++) {
                uint32_t rem_idx = ctx->pending_effs[i];
                if (rem_idx < ctx->effs.count) ctx->effs.queued[rem_idx] = 0u;
            }
            ctx->pending_effs_len = 0u;
            break;
        }
        guard++;
        if (guard > (uint64_t)ctx->perf_stats.effect_max_flush_depth) {
            ctx->perf_stats.effect_max_flush_depth = (uint32_t)guard;
        }

        /* Pick the pending effect with minimum topological depth (O(1) fast-path for depth <= 1) */
        uint32_t best_pos   = 0u;
        uint32_t best_depth = ctx->effs.depth[ctx->pending_effs[0]];
        if (best_depth > 1u) {
            for (uint32_t i = 1u; i < ctx->pending_effs_len; i++) {
                uint32_t ei = ctx->pending_effs[i];
                if (ctx->effs.depth[ei] < best_depth) {
                    best_depth = ctx->effs.depth[ei];
                    best_pos   = i;
                    if (best_depth <= 1u) break;
                }
            }
        }
        uint32_t eidx = ctx->pending_effs[best_pos];
        ctx->pending_effs[best_pos] = ctx->pending_effs[--ctx->pending_effs_len];
        ctx->effs.queued[eidx] = 0u;

        if (ctx->effs.alive[eidx] && ctx->effs.state[eidx] != IG_REACT_CLEAN) {
            ig_eff_run_idx(ctx, eidx);
        }
    }

    ctx->flushing = false;
}

void ig_batch_begin(ig_ctx_t *ctx) {
    if (ctx) ctx->batch_depth++;
}

void ig_batch_end(ig_ctx_t *ctx) {
    if (!ctx || ctx->batch_depth == 0u) return;
    ctx->batch_depth--;
    if (ctx->batch_depth == 0u) ig_reactive_flush(ctx);
}

void ig_untrack_begin(ig_ctx_t *ctx) {
    if (ctx) ctx->untrack_depth++;
}

void ig_untrack_end(ig_ctx_t *ctx) {
    if (ctx && ctx->untrack_depth > 0u) ctx->untrack_depth--;
}

void ig_untrack_call(ig_ctx_t *ctx, ig_effect_fn fn, void *ud) {
    if (!ctx || !fn) return;
    ig_untrack_begin(ctx);
    fn(ctx, ud);
    ig_untrack_end(ctx);
}

/* ==================== Signal & Memo Constructors ==================== */

static ig_sig_t ig_sig_alloc_slot(ig_ctx_t *ctx, ig_val_kind_t kind, bool is_memo, uint32_t *out_idx) {
    if (!ctx) return IG_SIG_NULL;
    ig_sigs_soa_t *g = &ctx->sigs;
    uint32_t idx;
    if (g->free_count > 0u) {
        idx = g->free_stack[--g->free_count];
    } else {
        if (!ig_sigs_grow(ctx, g->count + 1u)) return IG_SIG_NULL;
        idx = g->count++;
    }

    g->alive[idx]       = 1u;
    g->kind[idx]        = kind;
    g->is_memo[idx]     = is_memo ? 1u : 0u;
    g->state[idx]       = is_memo ? IG_REACT_DIRTY : IG_REACT_CLEAN;
    g->version[idx]     = is_memo ? 0u : 1u;
    g->depth[idx]       = 0u;
    g->val_bool[idx]    = 0u;
    g->val_i32[idx]     = 0;
    g->val_f32[idx]     = 0.0f;
    g->val_rgba[idx]    = ig_rgba(0, 0, 0, 0);
    g->val_ptr[idx]     = NULL;
    g->subs[idx].count  = 0u;
    g->deps[idx].count  = 0u;
    if (kind == IG_VAL_STR && !g->val_str[idx].alloc.realloc_fn) {
        ig_str_buf_init(&g->val_str[idx], ctx->alloc);
    } else {
        ig_str_buf_clear(&g->val_str[idx]);
    }

    uint32_t sidx = IG_INVALID_IDX;
    if (ig_scope_resolve(ctx, ig_scope_current(ctx), &sidx)) {
        g->owner_scope[idx] = sidx;
        g->scope_next[idx]  = ctx->scopes.first_sig[sidx];
        ctx->scopes.first_sig[sidx] = idx;
    } else {
        g->owner_scope[idx] = IG_INVALID_IDX;
        g->scope_next[idx]  = IG_INVALID_IDX;
    }

    g->alive_count++;
    if (out_idx) *out_idx = idx;
    ig_sig_t h = { ig_handle_make(idx, g->generation[idx]) };
    return h;
}

ig_sig_t ig_sig_bool(ig_ctx_t *ctx, bool initial) {
    uint32_t idx = 0u;
    ig_sig_t h = ig_sig_alloc_slot(ctx, IG_VAL_BOOL, false, &idx);
    if (!ig_sig_is_null(h)) ctx->sigs.val_bool[idx] = initial ? 1u : 0u;
    return h;
}

ig_sig_t ig_sig_i32(ig_ctx_t *ctx, int32_t initial) {
    uint32_t idx = 0u;
    ig_sig_t h = ig_sig_alloc_slot(ctx, IG_VAL_I32, false, &idx);
    if (!ig_sig_is_null(h)) ctx->sigs.val_i32[idx] = initial;
    return h;
}

ig_sig_t ig_sig_f32(ig_ctx_t *ctx, float initial) {
    uint32_t idx = 0u;
    ig_sig_t h = ig_sig_alloc_slot(ctx, IG_VAL_F32, false, &idx);
    if (!ig_sig_is_null(h)) ctx->sigs.val_f32[idx] = initial;
    return h;
}

ig_sig_t ig_sig_rgba(ig_ctx_t *ctx, ig_rgba_t initial) {
    uint32_t idx = 0u;
    ig_sig_t h = ig_sig_alloc_slot(ctx, IG_VAL_RGBA, false, &idx);
    if (!ig_sig_is_null(h)) ctx->sigs.val_rgba[idx] = initial;
    return h;
}

ig_sig_t ig_sig_str(ig_ctx_t *ctx, const char *initial) {
    uint32_t idx = 0u;
    ig_sig_t h = ig_sig_alloc_slot(ctx, IG_VAL_STR, false, &idx);
    if (!ig_sig_is_null(h)) ig_str_buf_set_cstr(&ctx->sigs.val_str[idx], initial ? initial : "");
    return h;
}

ig_sig_t ig_sig_ptr(ig_ctx_t *ctx, void *initial) {
    uint32_t idx = 0u;
    ig_sig_t h = ig_sig_alloc_slot(ctx, IG_VAL_PTR, false, &idx);
    if (!ig_sig_is_null(h)) ctx->sigs.val_ptr[idx] = initial;
    return h;
}

bool ig_sig_is_alive(const ig_ctx_t *ctx, ig_sig_t sig) {
    return ig_sig_resolve(ctx, sig, NULL);
}

uint32_t ig_sig_alive_count(const ig_ctx_t *ctx) {
    return ctx ? ctx->sigs.alive_count : 0u;
}

/* ==================== Memos ==================== */

ig_sig_t ig_memo_bool(ig_ctx_t *ctx, ig_memo_bool_fn fn, void *ud) {
    uint32_t idx = 0u;
    ig_sig_t h = ig_sig_alloc_slot(ctx, IG_VAL_BOOL, true, &idx);
    if (!ig_sig_is_null(h)) {
        ctx->sigs.memo_fn[idx].fn_bool = fn;
        ctx->sigs.memo_ud[idx]         = ud;
    }
    return h;
}

ig_sig_t ig_memo_i32(ig_ctx_t *ctx, ig_memo_i32_fn fn, void *ud) {
    uint32_t idx = 0u;
    ig_sig_t h = ig_sig_alloc_slot(ctx, IG_VAL_I32, true, &idx);
    if (!ig_sig_is_null(h)) {
        ctx->sigs.memo_fn[idx].fn_i32 = fn;
        ctx->sigs.memo_ud[idx]        = ud;
    }
    return h;
}

ig_sig_t ig_memo_f32(ig_ctx_t *ctx, ig_memo_f32_fn fn, void *ud) {
    uint32_t idx = 0u;
    ig_sig_t h = ig_sig_alloc_slot(ctx, IG_VAL_F32, true, &idx);
    if (!ig_sig_is_null(h)) {
        ctx->sigs.memo_fn[idx].fn_f32 = fn;
        ctx->sigs.memo_ud[idx]        = ud;
    }
    return h;
}

ig_sig_t ig_memo_rgba(ig_ctx_t *ctx, ig_memo_rgba_fn fn, void *ud) {
    uint32_t idx = 0u;
    ig_sig_t h = ig_sig_alloc_slot(ctx, IG_VAL_RGBA, true, &idx);
    if (!ig_sig_is_null(h)) {
        ctx->sigs.memo_fn[idx].fn_rgba = fn;
        ctx->sigs.memo_ud[idx]         = ud;
    }
    return h;
}

ig_sig_t ig_memo_str(ig_ctx_t *ctx, ig_memo_str_fn fn, void *ud) {
    uint32_t idx = 0u;
    ig_sig_t h = ig_sig_alloc_slot(ctx, IG_VAL_STR, true, &idx);
    if (!ig_sig_is_null(h)) {
        ctx->sigs.memo_fn[idx].fn_str = fn;
        ctx->sigs.memo_ud[idx]        = ud;
    }
    return h;
}

ig_sig_t ig_memo_ptr(ig_ctx_t *ctx, ig_memo_ptr_fn fn, void *ud) {
    uint32_t idx = 0u;
    ig_sig_t h = ig_sig_alloc_slot(ctx, IG_VAL_PTR, true, &idx);
    if (!ig_sig_is_null(h)) {
        ctx->sigs.memo_fn[idx].fn_ptr = fn;
        ctx->sigs.memo_ud[idx]        = ud;
    }
    return h;
}

/* ==================== Lightweight Reactive String Formatting Memos ==================== */

typedef struct {
    ig_sig_t      src;
    ig_val_kind_t kind;
    bool          has_bool_pair;
    char          fmt[96];
    char          alt[64];
} ig_fmt_memo_t;

static void ig_fmt_memo_copy(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0u) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1u;
    if (n > 0u) memcpy(dst, src, n);
    dst[n] = '\0';
}

static void ig_fmt_memo_run(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    ig_fmt_memo_t *m = (ig_fmt_memo_t *)ud;
    if (!m || !out) return;
    switch (m->kind) {
        case IG_VAL_I32: {
            int32_t v = ig_sig_get_i32(ctx, m->src);
            ig_str_fmt(out, m->fmt[0] ? m->fmt : "%d", (int)v);
            break;
        }
        case IG_VAL_F32: {
            float v = ig_sig_get_f32(ctx, m->src);
            ig_str_fmt(out, m->fmt[0] ? m->fmt : "%.2f", (double)v);
            break;
        }
        case IG_VAL_BOOL: {
            bool v = ig_sig_get_bool(ctx, m->src);
            if (m->has_bool_pair) {
                ig_str_buf_set_cstr(out, v ? m->fmt : m->alt);
            } else if (m->fmt[0]) {
                ig_str_fmt(out, m->fmt, v ? "true" : "false");
            } else {
                ig_str_buf_set_cstr(out, v ? "true" : "false");
            }
            break;
        }
        case IG_VAL_STR: {
            const char *s = ig_sig_get_str(ctx, m->src);
            if (m->fmt[0]) ig_str_fmt(out, m->fmt, s ? s : "");
            else           ig_str_buf_set_cstr(out, s ? s : "");
            break;
        }
        default:
            ig_str_buf_set_cstr(out, "");
            break;
    }
}

static ig_sig_t ig_fmt_memo_create(ig_ctx_t *ctx, ig_sig_t src_sig, ig_val_kind_t kind,
                                   const char *fmt, const char *alt, bool bool_pair) {
    if (!ctx || !ig_sig_is_alive(ctx, src_sig)) return IG_SIG_NULL;
    ig_fmt_memo_t *m = (ig_fmt_memo_t *)ig_scope_alloc(ctx, sizeof(ig_fmt_memo_t));
    if (!m) return IG_SIG_NULL;
    m->src           = src_sig;
    m->kind          = kind;
    m->has_bool_pair = bool_pair;
    ig_fmt_memo_copy(m->fmt, sizeof(m->fmt), fmt);
    ig_fmt_memo_copy(m->alt, sizeof(m->alt), alt);
    return ig_memo_str(ctx, ig_fmt_memo_run, m);
}

ig_sig_t ig_memo_fmt_i32(ig_ctx_t *ctx, ig_sig_t i32_sig, const char *fmt) {
    return ig_fmt_memo_create(ctx, i32_sig, IG_VAL_I32, fmt, NULL, false);
}

ig_sig_t ig_memo_fmt_f32(ig_ctx_t *ctx, ig_sig_t f32_sig, const char *fmt) {
    return ig_fmt_memo_create(ctx, f32_sig, IG_VAL_F32, fmt, NULL, false);
}

ig_sig_t ig_memo_fmt_bool(ig_ctx_t *ctx, ig_sig_t bool_sig,
                          const char *true_str, const char *false_str) {
    return ig_fmt_memo_create(ctx, bool_sig, IG_VAL_BOOL,
                              true_str ? true_str : "true",
                              false_str ? false_str : "false", true);
}

ig_sig_t ig_fmt_sig(ig_ctx_t *ctx, ig_sig_t src_sig, const char *fmt) {
    uint32_t sidx = 0u;
    if (!ig_sig_resolve(ctx, src_sig, &sidx)) return IG_SIG_NULL;
    ig_val_kind_t k = (ig_val_kind_t)ctx->sigs.kind[sidx];
    return ig_fmt_memo_create(ctx, src_sig, k, fmt, NULL, false);
}

/* ==================== 1-Line SolidJS-Style Derived Memo Combinators ==================== */

typedef struct {
    ig_sig_t  a;
    ig_sig_t  b;
    int32_t   i0;
    int32_t   i1;
    ig_rgba_t c0;
    ig_rgba_t c1;
    char     *s0;
    char     *s1;
} ig_comb_memo_t;

static char *ig_comb_scope_strdup_(ig_ctx_t *ctx, const char *s) {
    const char *src = s ? s : "";
    size_t n = strlen(src);
    char *dst = (char *)ig_scope_alloc(ctx, n + 1u);
    if (dst) memcpy(dst, src, n + 1u);
    return dst;
}

static bool ig_comb_not_fn_(ig_ctx_t *ctx, void *ud) {
    ig_comb_memo_t *m = (ig_comb_memo_t *)ud;
    return !ig_sig_get_bool(ctx, m->a);
}
static bool ig_comb_and_fn_(ig_ctx_t *ctx, void *ud) {
    ig_comb_memo_t *m = (ig_comb_memo_t *)ud;
    bool av = ig_sig_get_bool(ctx, m->a);
    bool bv = ig_sig_get_bool(ctx, m->b);
    return av && bv;
}
static bool ig_comb_or_fn_(ig_ctx_t *ctx, void *ud) {
    ig_comb_memo_t *m = (ig_comb_memo_t *)ud;
    bool av = ig_sig_get_bool(ctx, m->a);
    bool bv = ig_sig_get_bool(ctx, m->b);
    return av || bv;
}
static bool ig_comb_eq_i32_fn_(ig_ctx_t *ctx, void *ud) {
    ig_comb_memo_t *m = (ig_comb_memo_t *)ud;
    return ig_sig_get_i32(ctx, m->a) == m->i0;
}
static bool ig_comb_eq_sig_i32_fn_(ig_ctx_t *ctx, void *ud) {
    ig_comb_memo_t *m = (ig_comb_memo_t *)ud;
    return ig_sig_get_i32(ctx, m->a) == ig_sig_get_i32(ctx, m->b);
}
static bool ig_comb_eq_str_fn_(ig_ctx_t *ctx, void *ud) {
    ig_comb_memo_t *m = (ig_comb_memo_t *)ud;
    const char *cur = ig_sig_get_str(ctx, m->a);
    return cur && m->s0 && strcmp(cur, m->s0) == 0;
}
static bool ig_comb_eq_sig_str_fn_(ig_ctx_t *ctx, void *ud) {
    ig_comb_memo_t *m = (ig_comb_memo_t *)ud;
    const char *av = ig_sig_get_str(ctx, m->a);
    const char *bv = ig_sig_get_str(ctx, m->b);
    return av && bv && strcmp(av, bv) == 0;
}
static int32_t ig_comb_sel_i32_fn_(ig_ctx_t *ctx, void *ud) {
    ig_comb_memo_t *m = (ig_comb_memo_t *)ud;
    return ig_sig_get_bool(ctx, m->a) ? m->i0 : m->i1;
}
static void ig_comb_sel_str_fn_(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    ig_comb_memo_t *m = (ig_comb_memo_t *)ud;
    ig_str_buf_set_cstr(out, ig_sig_get_bool(ctx, m->a) ? (m->s0 ? m->s0 : "") : (m->s1 ? m->s1 : ""));
}
static ig_rgba_t ig_comb_sel_rgba_fn_(ig_ctx_t *ctx, void *ud) {
    ig_comb_memo_t *m = (ig_comb_memo_t *)ud;
    return ig_sig_get_bool(ctx, m->a) ? m->c0 : m->c1;
}

ig_sig_t ig_memo_not(ig_ctx_t *ctx, ig_sig_t bool_sig) {
    if (!ctx) return IG_SIG_NULL;
    ig_comb_memo_t *m = (ig_comb_memo_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_comb_memo_t));
    if (!m) return IG_SIG_NULL;
    m->a = bool_sig;
    return ig_memo_bool(ctx, ig_comb_not_fn_, m);
}

ig_sig_t ig_memo_and(ig_ctx_t *ctx, ig_sig_t a_bool_sig, ig_sig_t b_bool_sig) {
    if (!ctx) return IG_SIG_NULL;
    ig_comb_memo_t *m = (ig_comb_memo_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_comb_memo_t));
    if (!m) return IG_SIG_NULL;
    m->a = a_bool_sig; m->b = b_bool_sig;
    return ig_memo_bool(ctx, ig_comb_and_fn_, m);
}

ig_sig_t ig_memo_or(ig_ctx_t *ctx, ig_sig_t a_bool_sig, ig_sig_t b_bool_sig) {
    if (!ctx) return IG_SIG_NULL;
    ig_comb_memo_t *m = (ig_comb_memo_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_comb_memo_t));
    if (!m) return IG_SIG_NULL;
    m->a = a_bool_sig; m->b = b_bool_sig;
    return ig_memo_bool(ctx, ig_comb_or_fn_, m);
}

ig_sig_t ig_memo_eq_i32(ig_ctx_t *ctx, ig_sig_t i32_sig, int32_t match_val) {
    if (!ctx) return IG_SIG_NULL;
    ig_comb_memo_t *m = (ig_comb_memo_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_comb_memo_t));
    if (!m) return IG_SIG_NULL;
    m->a = i32_sig; m->i0 = match_val;
    return ig_memo_bool(ctx, ig_comb_eq_i32_fn_, m);
}

ig_sig_t ig_memo_eq_sig_i32(ig_ctx_t *ctx, ig_sig_t a_i32_sig, ig_sig_t b_i32_sig) {
    if (!ctx) return IG_SIG_NULL;
    ig_comb_memo_t *m = (ig_comb_memo_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_comb_memo_t));
    if (!m) return IG_SIG_NULL;
    m->a = a_i32_sig; m->b = b_i32_sig;
    return ig_memo_bool(ctx, ig_comb_eq_sig_i32_fn_, m);
}

ig_sig_t ig_memo_eq_str(ig_ctx_t *ctx, ig_sig_t str_sig, const char *literal) {
    if (!ctx) return IG_SIG_NULL;
    ig_comb_memo_t *m = (ig_comb_memo_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_comb_memo_t));
    if (!m) return IG_SIG_NULL;
    m->a = str_sig; m->s0 = ig_comb_scope_strdup_(ctx, literal);
    return ig_memo_bool(ctx, ig_comb_eq_str_fn_, m);
}

ig_sig_t ig_memo_eq_sig_str(ig_ctx_t *ctx, ig_sig_t a_str_sig, ig_sig_t b_str_sig) {
    if (!ctx) return IG_SIG_NULL;
    ig_comb_memo_t *m = (ig_comb_memo_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_comb_memo_t));
    if (!m) return IG_SIG_NULL;
    m->a = a_str_sig; m->b = b_str_sig;
    return ig_memo_bool(ctx, ig_comb_eq_sig_str_fn_, m);
}

ig_sig_t ig_memo_select_i32(ig_ctx_t *ctx, ig_sig_t cond_bool_sig, int32_t true_val, int32_t false_val) {
    if (!ctx) return IG_SIG_NULL;
    ig_comb_memo_t *m = (ig_comb_memo_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_comb_memo_t));
    if (!m) return IG_SIG_NULL;
    m->a = cond_bool_sig; m->i0 = true_val; m->i1 = false_val;
    return ig_memo_i32(ctx, ig_comb_sel_i32_fn_, m);
}

ig_sig_t ig_memo_select_str(ig_ctx_t *ctx, ig_sig_t cond_bool_sig, const char *true_str, const char *false_str) {
    if (!ctx) return IG_SIG_NULL;
    ig_comb_memo_t *m = (ig_comb_memo_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_comb_memo_t));
    if (!m) return IG_SIG_NULL;
    m->a = cond_bool_sig;
    m->s0 = ig_comb_scope_strdup_(ctx, true_str);
    m->s1 = ig_comb_scope_strdup_(ctx, false_str);
    return ig_memo_str(ctx, ig_comb_sel_str_fn_, m);
}

ig_sig_t ig_memo_select_rgba(ig_ctx_t *ctx, ig_sig_t cond_bool_sig, ig_rgba_t true_col, ig_rgba_t false_col) {
    if (!ctx) return IG_SIG_NULL;
    ig_comb_memo_t *m = (ig_comb_memo_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_comb_memo_t));
    if (!m) return IG_SIG_NULL;
    m->a = cond_bool_sig; m->c0 = true_col; m->c1 = false_col;
    return ig_memo_rgba(ctx, ig_comb_sel_rgba_fn_, m);
}

/* ==================== Getters & Setters ==================== */

bool ig_sig_get_bool(ig_ctx_t *ctx, ig_sig_t sig) {
    uint32_t idx = 0u;
    if (!ig_sig_resolve(ctx, sig, &idx)) return false;
    if (ctx->sigs.is_memo[idx]) ig_memo_ensure_fresh(ctx, idx);
    ig_track_read(ctx, idx);
    return ctx->sigs.val_bool[idx] != 0u;
}

int32_t ig_sig_get_i32(ig_ctx_t *ctx, ig_sig_t sig) {
    uint32_t idx = 0u;
    if (!ig_sig_resolve(ctx, sig, &idx)) return 0;
    if (ctx->sigs.is_memo[idx]) ig_memo_ensure_fresh(ctx, idx);
    ig_track_read(ctx, idx);
    return ctx->sigs.val_i32[idx];
}

float ig_sig_get_f32(ig_ctx_t *ctx, ig_sig_t sig) {
    uint32_t idx = 0u;
    if (!ig_sig_resolve(ctx, sig, &idx)) return 0.0f;
    if (ctx->sigs.is_memo[idx]) ig_memo_ensure_fresh(ctx, idx);
    ig_track_read(ctx, idx);
    return ctx->sigs.val_f32[idx];
}

ig_rgba_t ig_sig_get_rgba(ig_ctx_t *ctx, ig_sig_t sig) {
    uint32_t idx = 0u;
    if (!ig_sig_resolve(ctx, sig, &idx)) return ig_rgba(0, 0, 0, 0);
    if (ctx->sigs.is_memo[idx]) ig_memo_ensure_fresh(ctx, idx);
    ig_track_read(ctx, idx);
    return ctx->sigs.val_rgba[idx];
}

const char *ig_sig_get_str(ig_ctx_t *ctx, ig_sig_t sig) {
    uint32_t idx = 0u;
    if (!ig_sig_resolve(ctx, sig, &idx)) return "";
    if (ctx->sigs.is_memo[idx]) ig_memo_ensure_fresh(ctx, idx);
    ig_track_read(ctx, idx);
    return ig_str_buf_cstr(&ctx->sigs.val_str[idx]);
}

void *ig_sig_get_ptr(ig_ctx_t *ctx, ig_sig_t sig) {
    uint32_t idx = 0u;
    if (!ig_sig_resolve(ctx, sig, &idx)) return NULL;
    if (ctx->sigs.is_memo[idx]) ig_memo_ensure_fresh(ctx, idx);
    ig_track_read(ctx, idx);
    return ctx->sigs.val_ptr[idx];
}

bool ig_sig_set_bool(ig_ctx_t *ctx, ig_sig_t sig, bool v) {
    uint32_t idx = 0u;
    if (!ig_sig_resolve(ctx, sig, &idx) || ctx->sigs.is_memo[idx]) return false;
    if ((ctx->sigs.val_bool[idx] != 0u) == v) return false;
    ctx->sigs.val_bool[idx] = v ? 1u : 0u;
    ig_sig_changed(ctx, idx);
    return true;
}

bool ig_sig_set_i32(ig_ctx_t *ctx, ig_sig_t sig, int32_t v) {
    uint32_t idx = 0u;
    if (!ig_sig_resolve(ctx, sig, &idx) || ctx->sigs.is_memo[idx]) return false;
    if (ctx->sigs.val_i32[idx] == v) return false;
    ctx->sigs.val_i32[idx] = v;
    ig_sig_changed(ctx, idx);
    return true;
}

bool ig_sig_set_f32(ig_ctx_t *ctx, ig_sig_t sig, float v) {
    uint32_t idx = 0u;
    if (!ig_sig_resolve(ctx, sig, &idx) || ctx->sigs.is_memo[idx]) return false;
    if (fabsf(ctx->sigs.val_f32[idx] - v) <= 1e-6f) return false;
    ctx->sigs.val_f32[idx] = v;
    ig_sig_changed(ctx, idx);
    return true;
}

bool ig_sig_set_rgba(ig_ctx_t *ctx, ig_sig_t sig, ig_rgba_t v) {
    uint32_t idx = 0u;
    if (!ig_sig_resolve(ctx, sig, &idx) || ctx->sigs.is_memo[idx]) return false;
    if (ig_rgba_eq(ctx->sigs.val_rgba[idx], v)) return false;
    ctx->sigs.val_rgba[idx] = v;
    ig_sig_changed(ctx, idx);
    return true;
}

bool ig_sig_set_str(ig_ctx_t *ctx, ig_sig_t sig, const char *v) {
    uint32_t idx = 0u;
    if (!ig_sig_resolve(ctx, sig, &idx) || ctx->sigs.is_memo[idx]) return false;
    const char *nv = v ? v : "";
    if (strcmp(ig_str_buf_cstr(&ctx->sigs.val_str[idx]), nv) == 0) return false;
    ig_str_buf_set_cstr(&ctx->sigs.val_str[idx], nv);
    ig_sig_changed(ctx, idx);
    return true;
}

bool ig_sig_vfmt(ig_ctx_t *ctx, ig_sig_t sig, const char *fmt, va_list ap) {
    uint32_t idx = 0u;
    if (!ig_sig_resolve(ctx, sig, &idx) || ctx->sigs.is_memo[idx]) return false;
    if (!fmt) return ig_sig_set_str(ctx, sig, "");
    char stack_buf[256];
    va_list ap_copy;
    va_copy(ap_copy, ap);
    int n = vsnprintf(stack_buf, sizeof(stack_buf), fmt, ap);
    if (n < 0) {
        va_end(ap_copy);
        return false;
    }
    if ((size_t)n < sizeof(stack_buf)) {
        va_end(ap_copy);
        return ig_sig_set_str(ctx, sig, stack_buf);
    }
    size_t need = (size_t)n + 1u;
    char *heap_buf = (char *)ig_mem_realloc(&ctx->alloc, NULL, need);
    if (!heap_buf) {
        va_end(ap_copy);
        return ig_sig_set_str(ctx, sig, stack_buf);
    }
    int n2 = vsnprintf(heap_buf, need, fmt, ap_copy);
    va_end(ap_copy);
    bool changed = (n2 >= 0) ? ig_sig_set_str(ctx, sig, heap_buf) : false;
    ig_mem_free(&ctx->alloc, heap_buf);
    return changed;
}

bool ig_sig_fmt(ig_ctx_t *ctx, ig_sig_t sig, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    bool changed = ig_sig_vfmt(ctx, sig, fmt, ap);
    va_end(ap);
    return changed;
}

bool ig_sig_set_ptr(ig_ctx_t *ctx, ig_sig_t sig, void *v) {
    uint32_t idx = 0u;
    if (!ig_sig_resolve(ctx, sig, &idx) || ctx->sigs.is_memo[idx]) return false;
    if (ctx->sigs.val_ptr[idx] == v) return false;
    ctx->sigs.val_ptr[idx] = v;
    ig_sig_changed(ctx, idx);
    return true;
}

void ig_sig_notify(ig_ctx_t *ctx, ig_sig_t sig) {
    uint32_t idx = 0u;
    if (!ig_sig_resolve(ctx, sig, &idx) || ctx->sigs.is_memo[idx]) return;
    ig_sig_changed(ctx, idx);
}

/* ==================== Effects ==================== */

ig_effect_t ig_effect_create(ig_ctx_t *ctx, ig_effect_fn fn, void *ud) {
    if (!ctx || !fn) return IG_EFFECT_NULL;
    ig_effs_soa_t *e = &ctx->effs;
    uint32_t idx;
    if (e->free_count > 0u) {
        idx = e->free_stack[--e->free_count];
    } else {
        if (!ig_effs_grow(ctx, e->count + 1u)) return IG_EFFECT_NULL;
        idx = e->count++;
    }

    e->alive[idx]       = 1u;
    e->state[idx]       = IG_REACT_DIRTY;
    e->queued[idx]      = 0u;
    e->depth[idx]       = 1u;
    e->fn[idx]          = fn;
    e->ud[idx]          = ud;
    e->inner_scope[idx] = IG_SCOPE_NULL;
    e->deps[idx].count  = 0u;

    uint32_t sidx = IG_INVALID_IDX;
    if (ig_scope_resolve(ctx, ig_scope_current(ctx), &sidx)) {
        e->owner_scope[idx] = sidx;
        e->scope_next[idx]  = ctx->scopes.first_eff[sidx];
        ctx->scopes.first_eff[sidx] = idx;
    } else {
        e->owner_scope[idx] = IG_INVALID_IDX;
        e->scope_next[idx]  = IG_INVALID_IDX;
    }
    e->alive_count++;

    ig_effect_t handle = { ig_handle_make(idx, e->generation[idx]) };
    ig_eff_run_idx(ctx, idx);
    return handle;
}

void ig_effect_dispose(ig_ctx_t *ctx, ig_effect_t eff) {
    uint32_t idx = 0u;
    if (!ig_eff_resolve(ctx, eff, &idx)) return;
    uint32_t sidx = ctx->effs.owner_scope[idx];
    if (sidx != IG_INVALID_IDX && ctx->scopes.alive[sidx]) {
        uint32_t *pp = &ctx->scopes.first_eff[sidx];
        while (*pp != IG_INVALID_IDX) {
            if (*pp == idx) { *pp = ctx->effs.scope_next[idx]; break; }
            pp = &ctx->effs.scope_next[*pp];
        }
    }
    ig_eff_destroy_idx(ctx, idx);
}

bool ig_effect_is_alive(const ig_ctx_t *ctx, ig_effect_t eff) {
    return ig_eff_resolve(ctx, eff, NULL);
}

uint32_t ig_effect_alive_count(const ig_ctx_t *ctx) {
    return ctx ? ctx->effs.alive_count : 0u;
}

/* ==================== Direct Node Property Bindings ==================== */

typedef enum {
    IG_BIND_TEXT = 0,
    IG_BIND_BG_COLOR,
    IG_BIND_FG_COLOR,
    IG_BIND_OPACITY,
    IG_BIND_TX,
    IG_BIND_TY,
    IG_BIND_SCALE,
    IG_BIND_ROT,
    IG_BIND_W_REM,
    IG_BIND_H_REM,
    IG_BIND_VISIBLE,
    IG_BIND_ACCENT
} ig_bind_kind_t;

typedef struct {
    ig_alloc_t     alloc;
    ig_node_t      node;
    ig_sig_t       sig;
    ig_bind_kind_t kind;
    ig_display_t   saved_display;
} ig_prop_bind_t;

static void ig_prop_bind_free(void *ud) {
    ig_prop_bind_t *b = (ig_prop_bind_t *)ud;
    if (!b) return;
    ig_alloc_t a = b->alloc;
    ig_mem_free(&a, b);
}

static void ig_prop_bind_run(ig_ctx_t *ctx, void *ud) {
    ig_prop_bind_t *b = (ig_prop_bind_t *)ud;
    uint32_t nidx = 0u;
    if (!ig_node_resolve(ctx, b->node, &nidx)) return;

    switch (b->kind) {
        case IG_BIND_TEXT:
            ig_node_set_text(ctx, b->node, ig_sig_get_str(ctx, b->sig));
            break;
        case IG_BIND_BG_COLOR:
            ig_node_set_bg_color(ctx, b->node, ig_sig_get_rgba(ctx, b->sig));
            break;
        case IG_BIND_FG_COLOR:
            ig_node_set_fg_color(ctx, b->node, ig_sig_get_rgba(ctx, b->sig));
            break;
        case IG_BIND_OPACITY:
            ig_node_set_opacity(ctx, b->node, ig_sig_get_f32(ctx, b->sig));
            break;
        case IG_BIND_TX: {
            const ig_style_ext_t *ext = ig_node_style_ext_ro(ctx, nidx);
            ig_affine2d_t tf = ext ? ext->transform : ig_affine_identity();
            tf.tx = ig_sig_get_f32(ctx, b->sig);
            ig_node_set_transform(ctx, b->node, tf);
            break;
        }
        case IG_BIND_TY: {
            const ig_style_ext_t *ext = ig_node_style_ext_ro(ctx, nidx);
            ig_affine2d_t tf = ext ? ext->transform : ig_affine_identity();
            tf.ty = ig_sig_get_f32(ctx, b->sig);
            ig_node_set_transform(ctx, b->node, tf);
            break;
        }
        case IG_BIND_SCALE: {
            const ig_style_ext_t *ext = ig_node_style_ext_ro(ctx, nidx);
            ig_affine2d_t tf = ext ? ext->transform : ig_affine_identity();
            float s = ig_sig_get_f32(ctx, b->sig);
            tf.sx = s; tf.sy = s;
            ig_node_set_transform(ctx, b->node, tf);
            break;
        }
        case IG_BIND_ROT: {
            const ig_style_ext_t *ext = ig_node_style_ext_ro(ctx, nidx);
            ig_affine2d_t tf = ext ? ext->transform : ig_affine_identity();
            tf.rot_rad = ig_sig_get_f32(ctx, b->sig);
            ig_node_set_transform(ctx, b->node, tf);
            break;
        }
        case IG_BIND_W_REM:
            ig_lh_set_w(&ctx->nodes.layout_hot[nidx], ig_rem(ig_sig_get_f32(ctx, b->sig)));
            ig_node_mark_dirty(ctx, b->node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
            break;
        case IG_BIND_H_REM:
            ig_lh_set_h(&ctx->nodes.layout_hot[nidx], ig_rem(ig_sig_get_f32(ctx, b->sig)));
            ig_node_mark_dirty(ctx, b->node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
            break;
        case IG_BIND_VISIBLE: {
            bool vis = ig_sig_get_bool(ctx, b->sig);
            ig_node_set_display(ctx, b->node, vis ? b->saved_display : IG_DISPLAY_NONE);
            break;
        }
        case IG_BIND_ACCENT: {
            ig_rgba_t col = ig_sig_get_rgba(ctx, b->sig);
            ig_node_set_accent(ctx, b->node, (col.a > 0.001f) ? &col : NULL);
            break;
        }
    }
}

static ig_effect_t ig_bind_create(ig_ctx_t *ctx, ig_node_t node, ig_sig_t sig, ig_bind_kind_t kind) {
    uint32_t nidx = 0u;
    if (!ctx || !ig_node_resolve(ctx, node, &nidx) || !ig_sig_is_alive(ctx, sig)) return IG_EFFECT_NULL;
    ig_prop_bind_t *b = (ig_prop_bind_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_prop_bind_t));
    if (!b) return IG_EFFECT_NULL;
    b->alloc         = ctx->alloc;
    b->node          = node;
    b->sig           = sig;
    b->kind          = kind;
    b->saved_display = (ig_display_t)ctx->nodes.layout_hot[nidx].display;
    if (b->saved_display == IG_DISPLAY_NONE) b->saved_display = IG_DISPLAY_FLEX;
    ig_on_cleanup(ctx, ig_prop_bind_free, b);
    return ig_effect_create(ctx, ig_prop_bind_run, b);
}

ig_effect_t ig_bind_text(ig_ctx_t *ctx, ig_node_t node, ig_sig_t sig) {
    uint32_t nidx = 0u;
    if (ctx && ig_node_resolve(ctx, node, &nidx)) {
        ig_node_content_t *c = ig_node_content_ensure(ctx, nidx);
        if (c) c->text_dyn_flags |= IG_TEXT_DYN_BOUND;
    }
    return ig_bind_create(ctx, node, sig, IG_BIND_TEXT);
}
ig_effect_t ig_bind_bg_color(ig_ctx_t *ctx, ig_node_t node, ig_sig_t sig)    { return ig_bind_create(ctx, node, sig, IG_BIND_BG_COLOR); }
ig_effect_t ig_bind_fg_color(ig_ctx_t *ctx, ig_node_t node, ig_sig_t sig)    { return ig_bind_create(ctx, node, sig, IG_BIND_FG_COLOR); }
ig_effect_t ig_bind_opacity(ig_ctx_t *ctx, ig_node_t node, ig_sig_t sig)     { return ig_bind_create(ctx, node, sig, IG_BIND_OPACITY); }
ig_effect_t ig_bind_translate_x(ig_ctx_t *ctx, ig_node_t node, ig_sig_t sig) { return ig_bind_create(ctx, node, sig, IG_BIND_TX); }
ig_effect_t ig_bind_translate_y(ig_ctx_t *ctx, ig_node_t node, ig_sig_t sig) { return ig_bind_create(ctx, node, sig, IG_BIND_TY); }
ig_effect_t ig_bind_scale(ig_ctx_t *ctx, ig_node_t node, ig_sig_t sig)       { return ig_bind_create(ctx, node, sig, IG_BIND_SCALE); }
ig_effect_t ig_bind_rotate(ig_ctx_t *ctx, ig_node_t node, ig_sig_t sig)      { return ig_bind_create(ctx, node, sig, IG_BIND_ROT); }
ig_effect_t ig_bind_width_rem(ig_ctx_t *ctx, ig_node_t node, ig_sig_t sig)   { return ig_bind_create(ctx, node, sig, IG_BIND_W_REM); }
ig_effect_t ig_bind_height_rem(ig_ctx_t *ctx, ig_node_t node, ig_sig_t sig)  { return ig_bind_create(ctx, node, sig, IG_BIND_H_REM); }
ig_effect_t ig_bind_visible(ig_ctx_t *ctx, ig_node_t node, ig_sig_t sig)     { return ig_bind_create(ctx, node, sig, IG_BIND_VISIBLE); }
ig_effect_t ig_bind_accent(ig_ctx_t *ctx, ig_node_t node, ig_sig_t sig)      { return ig_bind_create(ctx, node, sig, IG_BIND_ACCENT); }

typedef struct {
    ig_node_t node;
    ig_sig_t  sig;
} ig_icon_bind_t;

static void ig_bind_icon_run(ig_ctx_t *ctx, void *ud) {
    ig_icon_bind_t *b = (ig_icon_bind_t *)ud;
    if (!b || !ig_node_is_alive(ctx, b->node)) return;
    ig_icon_t ic = (ig_icon_t)ig_sig_get_i32(ctx, b->sig);
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, b->node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    if (c->icon != ic) {
        c->icon = ic;
        c->vec_path_gen++;
        c->vec_cache_valid = false;
        ig_node_mark_dirty(ctx, b->node, IG_DIRTY_PAINT);
    }
}

ig_effect_t ig_bind_icon(ig_ctx_t *ctx, ig_node_t node, ig_sig_t i32_sig) {
    if (!ctx || !ig_node_is_alive(ctx, node) || ig_node_kind(ctx, node) != IG_NODE_ICON ||
        !ig_sig_is_alive(ctx, i32_sig)) return IG_EFFECT_NULL;
    ig_icon_bind_t *b = (ig_icon_bind_t *)ig_scope_alloc(ctx, sizeof(ig_icon_bind_t));
    if (!b) return IG_EFFECT_NULL;
    b->node = node;
    b->sig  = i32_sig;
    return ig_effect_create(ctx, ig_bind_icon_run, b);
}

/* ==================== Solid-Style Control Flow: IG_SHOW ==================== */

typedef struct {
    ig_alloc_t  alloc;
    ig_ctx_t   *ctx;
    ig_node_t   host;
    ig_sig_t    cond_sig;
    ig_mount_fn mount_then;
    ig_mount_fn mount_else;
    void        *ud;
    int8_t       active_branch; /* -1 = unmounted, 0 = else, 1 = then */
    ig_scope_t  branch_scope;
    ig_scope_t  owner_scope;
} ig_show_state_t;

static void ig_show_cleanup(void *ud) {
    ig_show_state_t *st = (ig_show_state_t *)ud;
    if (!st) return;
    if (!ig_scope_is_null(st->branch_scope)) {
        ig_scope_dispose(st->ctx, st->branch_scope);
    }
    ig_alloc_t a = st->alloc;
    ig_mem_free(&a, st);
}

static void ig_show_effect(ig_ctx_t *ctx, void *ud) {
    ig_show_state_t *st = (ig_show_state_t *)ud;
    bool cond = ig_sig_get_bool(ctx, st->cond_sig);
    int8_t want = cond ? 1 : 0;
    if (want == st->active_branch) return;

    ig_untrack_begin(ctx);
    if (!ig_scope_is_null(st->branch_scope)) {
        ig_scope_dispose(ctx, st->branch_scope);
        st->branch_scope = IG_SCOPE_NULL;
    }
    ig_node_clear_children(ctx, st->host);

    st->active_branch = want;
    ig_mount_fn fn = cond ? st->mount_then : st->mount_else;
    if (fn) {
        st->branch_scope = ig_scope_create(ctx, st->owner_scope);
        ig_scope_push(ctx, st->branch_scope);
        fn(ctx, st->host, st->ud);
        ig_scope_pop(ctx);
    }
    ig_untrack_end(ctx);
}

ig_node_t ig_show(ig_ctx_t *ctx, ig_node_t parent, ig_sig_t cond_sig,
                    ig_mount_fn mount_then, ig_mount_fn mount_else, void *ud) {
    if (!ctx) return IG_NODE_NULL;
    ig_node_t host = ig_node_create(ctx, IG_NODE_BOX);
    if (ig_node_is_null(host)) return IG_NODE_NULL;
    if (!ig_node_is_null(parent)) ig_node_append(ctx, parent, host);

    ig_show_state_t *st = (ig_show_state_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_show_state_t));
    if (!st) return host;
    st->alloc         = ctx->alloc;
    st->ctx           = ctx;
    st->host          = host;
    st->cond_sig      = cond_sig;
    st->mount_then    = mount_then;
    st->mount_else    = mount_else;
    st->ud            = ud;
    st->active_branch = -1;
    st->owner_scope   = ig_scope_current(ctx);

    ig_on_cleanup(ctx, ig_show_cleanup, st);
    ig_effect_create(ctx, ig_show_effect, st);
    return host;
}

/* ==================== Solid-Style Control Flow: IG_REACTIVE_SLOT ==================== */

typedef struct {
    ig_ctx_t   *ctx;
    ig_node_t   host;
    ig_sig_t    dep_sig;
    ig_mount_fn mount_fn;
    void        *ud;
    ig_scope_t  child_scope;
    ig_scope_t  owner_scope;
} ig_slot_state_t;

static void ig_slot_cleanup(void *ud) {
    ig_slot_state_t *st = (ig_slot_state_t *)ud;
    if (!st) return;
    if (!ig_scope_is_null(st->child_scope)) {
        ig_scope_dispose(st->ctx, st->child_scope);
        st->child_scope = IG_SCOPE_NULL;
    }
}

static void ig_sig_track_any(ig_ctx_t *ctx, ig_sig_t sig) {
    uint32_t idx = 0u;
    if (!ig_sig_resolve(ctx, sig, &idx)) return;
    switch (ctx->sigs.kind[idx]) {
        case IG_VAL_BOOL: (void)ig_sig_get_bool(ctx, sig); break;
        case IG_VAL_I32:  (void)ig_sig_get_i32(ctx, sig);  break;
        case IG_VAL_F32:  (void)ig_sig_get_f32(ctx, sig);  break;
        case IG_VAL_RGBA: (void)ig_sig_get_rgba(ctx, sig); break;
        case IG_VAL_STR:  (void)ig_sig_get_str(ctx, sig);  break;
        case IG_VAL_PTR:  (void)ig_sig_get_ptr(ctx, sig);  break;
    }
}

static void ig_slot_effect(ig_ctx_t *ctx, void *ud) {
    ig_slot_state_t *st = (ig_slot_state_t *)ud;
    ig_sig_track_any(ctx, st->dep_sig);

    ig_untrack_begin(ctx);
    if (!ig_scope_is_null(st->child_scope)) {
        ctx->slot_remounts_total++;
        uint64_t now = ctx->now_ms;
        if (now < ctx->slot_remount_window_ms || (now - ctx->slot_remount_window_ms) >= 1000u) {
            ctx->slot_remount_window_ms = now;
            ctx->slot_remounts_recent   = 1u;
        } else {
            ctx->slot_remounts_recent++;
        }
        ig_scope_dispose(ctx, st->child_scope);
        st->child_scope = IG_SCOPE_NULL;
    }
    if (ig_node_is_alive(ctx, st->host)) {
        ig_node_clear_children(ctx, st->host);
        if (st->mount_fn) {
            st->child_scope = ig_scope_create(ctx, st->owner_scope);
            ig_scope_push(ctx, st->child_scope);
            st->mount_fn(ctx, st->host, st->ud);
            ig_scope_pop(ctx);
        }
    }
    ig_untrack_end(ctx);
}

ig_node_t ig_reactive_slot(ig_ctx_t *ctx, ig_node_t parent, ig_sig_t dep_sig,
                             ig_mount_fn mount_fn, void *ud) {
    if (!ctx) return IG_NODE_NULL;
    ig_node_t host = ig_node_create(ctx, IG_NODE_BOX);
    if (ig_node_is_null(host)) return IG_NODE_NULL;
    if (!ig_node_is_null(parent)) ig_node_append(ctx, parent, host);

    ig_slot_state_t *st = (ig_slot_state_t *)ig_scope_alloc(ctx, sizeof(ig_slot_state_t));
    if (!st) return host;
    st->ctx         = ctx;
    st->host        = host;
    st->dep_sig     = dep_sig;
    st->mount_fn    = mount_fn;
    st->ud          = ud;
    st->child_scope = IG_SCOPE_NULL;
    st->owner_scope = ig_scope_current(ctx);

    ig_on_cleanup(ctx, ig_slot_cleanup, st);
    ig_effect_create(ctx, ig_slot_effect, st);
    return host;
}

/* ==================== Solid-Style Control Flow: IG_SWITCH / IG_MATCH ==================== */

typedef struct {
    ig_alloc_t        alloc;
    ig_ctx_t         *ctx;
    ig_node_t         host;
    ig_sig_t          key_sig;
    ig_switch_case_t *cases;
    uint32_t           case_count;
    int32_t            active_case; /* -1 = none */
    ig_scope_t        branch_scope;
    ig_scope_t        owner_scope;
} ig_switch_state_t;

static void ig_switch_cleanup(void *ud) {
    ig_switch_state_t *st = (ig_switch_state_t *)ud;
    if (!st) return;
    if (!ig_scope_is_null(st->branch_scope)) ig_scope_dispose(st->ctx, st->branch_scope);
    ig_alloc_t a = st->alloc;
    ig_mem_free(&a, st->cases);
    ig_mem_free(&a, st);
}

static void ig_switch_effect(ig_ctx_t *ctx, void *ud) {
    ig_switch_state_t *st = (ig_switch_state_t *)ud;
    int32_t val = ig_sig_get_i32(ctx, st->key_sig);
    int32_t matched = -1;
    int32_t def_idx = -1;
    for (uint32_t i = 0; i < st->case_count; i++) {
        if (st->cases[i].is_default) def_idx = (int32_t)i;
        else if (st->cases[i].match_val == val) { matched = (int32_t)i; break; }
    }
    if (matched < 0) matched = def_idx;
    if (matched == st->active_case) return;

    ig_untrack_begin(ctx);
    if (!ig_scope_is_null(st->branch_scope)) {
        ig_scope_dispose(ctx, st->branch_scope);
        st->branch_scope = IG_SCOPE_NULL;
    }
    ig_node_clear_children(ctx, st->host);

    st->active_case = matched;
    if (matched >= 0 && st->cases[matched].mount_fn) {
        st->branch_scope = ig_scope_create(ctx, st->owner_scope);
        ig_scope_push(ctx, st->branch_scope);
        st->cases[matched].mount_fn(ctx, st->host, st->cases[matched].ud);
        ig_scope_pop(ctx);
    }
    ig_untrack_end(ctx);
}

ig_node_t ig_switch(ig_ctx_t *ctx, ig_node_t parent, ig_sig_t key_sig,
                      const ig_switch_case_t *cases, uint32_t case_count) {
    if (!ctx) return IG_NODE_NULL;
    ig_node_t host = ig_node_create(ctx, IG_NODE_BOX);
    if (ig_node_is_null(host)) return IG_NODE_NULL;
    {
        ig_layout_in_t hli = ig_layout_in_default();
        hli.dir       = IG_DIR_COL;
        hli.width     = ig_pct(100.0f);
        hli.height    = ig_grow(1.0f);
        hli.flex_grow = 1.0f;
        ig_node_set_layout(ctx, host, &hli);
    }
    if (!ig_node_is_null(parent)) ig_node_append(ctx, parent, host);

    ig_switch_state_t *st = (ig_switch_state_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_switch_state_t));
    if (!st) return host;
    st->alloc       = ctx->alloc;
    st->ctx         = ctx;
    st->host        = host;
    st->key_sig     = key_sig;
    st->case_count  = case_count;
    st->active_case = -2;
    st->owner_scope = ig_scope_current(ctx);
    if (case_count > 0u && cases) {
        st->cases = (ig_switch_case_t *)ig_mem_realloc(&ctx->alloc, NULL,
                                                         (size_t)case_count * sizeof(ig_switch_case_t));
        if (st->cases) memcpy(st->cases, cases, (size_t)case_count * sizeof(ig_switch_case_t));
        else st->case_count = 0u;
    }
    ig_on_cleanup(ctx, ig_switch_cleanup, st);
    ig_effect_create(ctx, ig_switch_effect, st);
    return host;
}

/* ==================== Solid-Style Control Flow: Keyed 64-Bit IG_FOR ==================== */

typedef struct {
    uint64_t    key;
    ig_scope_t scope;
    ig_node_t  node;
    ig_sig_t   index_sig;
    bool        kept;
} ig_for_entry_t;

typedef struct {
    ig_alloc_t       alloc;
    ig_ctx_t        *ctx;
    ig_node_t        host;
    ig_sig_t         list_sig;
    ig_list_count_fn count_fn;
    ig_list_key_fn   key_fn;
    ig_mount_row_fn  mount_row;
    void             *ud;
    ig_scope_t       owner_scope;

    ig_for_entry_t  *entries;
    uint32_t          count;
    uint32_t          cap;
} ig_for_state_t;

typedef struct {
    uint64_t key;
    uint32_t idx;
    uint8_t  used;
} ig_key_slot_t;

static uint32_t ig_hash_u64(uint64_t k) {
    k ^= k >> 33;
    k *= 0xff51afd7ed558ccdULL;
    k ^= k >> 33;
    return (uint32_t)k;
}

static void ig_for_cleanup(void *ud) {
    ig_for_state_t *st = (ig_for_state_t *)ud;
    if (!st) return;
    for (uint32_t i = 0; i < st->count; i++) {
        if (!ig_scope_is_null(st->entries[i].scope)) {
            ig_scope_dispose(st->ctx, st->entries[i].scope);
        }
    }
    ig_alloc_t a = st->alloc;
    ig_mem_free(&a, st->entries);
    ig_mem_free(&a, st);
}

static void ig_for_reconcile(ig_ctx_t *ctx, void *ud) {
    ig_for_state_t *st = (ig_for_state_t *)ud;
    const void *list_ptr = ig_sig_get_ptr(ctx, st->list_sig);

    ig_untrack_begin(ctx);
    uint32_t new_n = st->count_fn ? st->count_fn(list_ptr, st->ud) : 0u;
    bool flip_recorded = false;
    if (st->count > 0u && !ctx->calm_motion && ctx->layout_stats.layout_pass_count > 0u) {
        ig_anim_flip_record(ctx, st->host);
        flip_recorded = true;
    }

    /* Build O(old) open-addressing map from key -> old index */
    uint32_t map_cap = 16u;
    while (map_cap < st->count * 2u + 8u) map_cap *= 2u;
    ig_key_slot_t *map = (ig_key_slot_t *)ig_mem_calloc(&st->alloc, map_cap, sizeof(ig_key_slot_t));
    for (uint32_t i = 0; i < st->count; i++) {
        st->entries[i].kept = false;
        uint32_t h = ig_hash_u64(st->entries[i].key) & (map_cap - 1u);
        while (map && map[h].used) h = (h + 1u) & (map_cap - 1u);
        if (map) { map[h].used = 1u; map[h].key = st->entries[i].key; map[h].idx = i; }
    }

    ig_for_entry_t *next_entries = NULL;
    if (new_n > 0u) {
        next_entries = (ig_for_entry_t *)ig_mem_calloc(&st->alloc, new_n, sizeof(ig_for_entry_t));
    }

    /* Match existing keys or mount newly inserted keys in fresh scopes */
    bool any_kept = false;
    for (uint32_t i = 0; i < new_n; i++) {
        uint64_t k = st->key_fn ? st->key_fn(list_ptr, i, st->ud) : (uint64_t)i;
        uint32_t found = IG_INVALID_IDX;
        if (map) {
            uint32_t h = ig_hash_u64(k) & (map_cap - 1u);
            while (map[h].used) {
                if (map[h].key == k) { found = map[h].idx; break; }
                h = (h + 1u) & (map_cap - 1u);
            }
        }
        if (found != IG_INVALID_IDX && !st->entries[found].kept) {
            st->entries[found].kept = true;
            next_entries[i] = st->entries[found];
            ig_sig_set_i32(ctx, next_entries[i].index_sig, (int32_t)i);
            any_kept = true;
        } else {
            ig_scope_t rsc = ig_scope_create(ctx, st->owner_scope);
            ig_scope_push(ctx, rsc);
            ig_sig_t idx_sig = ig_sig_i32(ctx, (int32_t)i);
            ig_node_t row_wrapper = ig_node_create(ctx, IG_NODE_BOX);
            ig_node_append(ctx, st->host, row_wrapper);
            if (st->mount_row) st->mount_row(ctx, row_wrapper, k, idx_sig, st->ud);
            ig_scope_pop(ctx);

            next_entries[i].key       = k;
            next_entries[i].scope     = rsc;
            next_entries[i].node      = row_wrapper;
            next_entries[i].index_sig = idx_sig;
            next_entries[i].kept      = true;
        }
    }

    /* Dispose removed keys' scopes in O(k) */
    for (uint32_t i = 0; i < st->count; i++) {
        if (!st->entries[i].kept && !ig_scope_is_null(st->entries[i].scope)) {
            ig_scope_dispose(ctx, st->entries[i].scope);
        }
    }

    /* Reorder scene children to match `next_entries[0..new_n-1]` without recreating nodes */
    bool any_reordered = (new_n != st->count);
    ig_node_t cursor = ig_node_first_child(ctx, st->host);
    for (uint32_t i = 0; i < new_n; i++) {
        ig_node_t want = next_entries[i].node;
        if (ig_node_eq(cursor, want)) {
            cursor = ig_node_next_sibling(ctx, cursor);
        } else {
            ig_node_insert_before(ctx, st->host, want, cursor);
            any_reordered = true;
        }
    }

    if (flip_recorded) {
        if (any_kept && any_reordered) {
            ig_anim_flip_play(ctx, st->host, 0.16f, IG_EASE_OUT_CUBIC);
        } else {
            ig_anim_flip_play(ctx, st->host, 0.0f, IG_EASE_LINEAR);
        }
    }

    ig_mem_free(&st->alloc, map);
    ig_mem_free(&st->alloc, st->entries);
    st->entries = next_entries;
    st->count   = new_n;
    st->cap     = new_n;
    ig_untrack_end(ctx);
}

ig_node_t ig_for(ig_ctx_t *ctx, ig_node_t parent, ig_sig_t list_sig,
                   ig_list_count_fn count_fn, ig_list_key_fn key_fn,
                   ig_mount_row_fn mount_row, void *ud) {
    if (!ctx) return IG_NODE_NULL;
    ig_node_t host = ig_node_create(ctx, IG_NODE_BOX);
    if (ig_node_is_null(host)) return IG_NODE_NULL;
    if (!ig_node_is_null(parent)) ig_node_append(ctx, parent, host);

    ig_for_state_t *st = (ig_for_state_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_for_state_t));
    if (!st) return host;
    st->alloc       = ctx->alloc;
    st->ctx         = ctx;
    st->host        = host;
    st->list_sig    = list_sig;
    st->count_fn    = count_fn;
    st->key_fn      = key_fn;
    st->mount_row   = mount_row;
    st->ud          = ud;
    st->owner_scope = ig_scope_current(ctx);

    ig_on_cleanup(ctx, ig_for_cleanup, st);
    ig_effect_create(ctx, ig_for_reconcile, st);
    return host;
}

/* ==================== O(visible) Virtualized Viewport Helper ==================== */

typedef struct {
    uint32_t    index;
    uint64_t    key;
    ig_scope_t scope;
    ig_node_t  node;
    bool        kept;
} ig_virt_slot_t;

struct ig_virtual_list {
    ig_alloc_t           alloc;
    ig_ctx_t            *ctx;
    ig_node_t            scroll_parent;
    ig_node_t            spacer;
    ig_sig_t             total_count_sig;
    float                 row_height_rem;
    uint32_t              overscan;
    ig_virt_key_fn       key_fn;
    ig_virt_mount_row_fn mount_row;
    void                 *ud;
    ig_scope_t           owner_scope;

    ig_virt_slot_t      *slots;
    uint32_t              slot_count;
    uint32_t              first_vis;
    uint32_t              last_vis;
    bool                  has_synced;
    int32_t               last_total;
    float                 last_rem_px;
    float                 last_view_h;
    bool                  has_sel;
    int32_t               sel_idx;
};

static void ig_virt_apply_selection_paint(ig_ctx_t *ctx, ig_virtual_list_t *vl) {
    if (!ctx || !vl || !vl->has_sel) return;
    for (uint32_t i = 0u; i < vl->slot_count; i++) {
        ig_node_t row = vl->slots[i].node;
        uint32_t nidx = 0u;
        if (!ig_node_resolve(ctx, row, &nidx)) continue;
        bool active = (vl->sel_idx >= 0 && vl->slots[i].index == (uint32_t)vl->sel_idx);
        ig_style_hot_t *sh = &ctx->nodes.style_hot[nidx];
        uint8_t want_bg   = (uint8_t)(active ? IG_BG_SOLID : IG_BG_NONE);
        uint8_t want_tok  = (uint8_t)(active ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE);
        float   want_bw   = 0.0f;
        uint8_t want_btok = (uint8_t)IG_TOK_NONE;
        if (sh->bg_kind != want_bg || sh->bg_tok != want_tok ||
            fabsf(sh->border_w - want_bw) > 0.01f || sh->border_tok != want_btok) {
            sh->bg_kind    = want_bg;
            sh->bg_tok     = want_tok;
            sh->border_w   = want_bw;
            sh->border_tok = want_btok;
            ig_node_mark_dirty(ctx, row, IG_DIRTY_PAINT);
        }
        uint32_t fc = ctx->nodes.first_child[nidx];
        if (fc != IG_INVALID_IDX) {
            ig_a11y_set_states(ctx, ig_node_from_idx(ctx, fc), IG_A11Y_STATE_SELECTED, active);
        }
    }
}

void ig_virtual_list_set_selected(ig_ctx_t *ctx, ig_virtual_list_t *vl, int32_t sel_idx) {
    if (!ctx || !vl) return;
    vl->has_sel = true;
    vl->sel_idx = sel_idx;
    ig_virt_apply_selection_paint(ctx, vl);
}

static void ig_virt_cleanup(void *ud) {
    ig_virtual_list_t *vl = (ig_virtual_list_t *)ud;
    if (!vl) return;
    for (uint32_t i = 0; i < vl->slot_count; i++) {
        if (!ig_scope_is_null(vl->slots[i].scope)) {
            ig_scope_dispose(vl->ctx, vl->slots[i].scope);
        }
    }
    ig_alloc_t a = vl->alloc;
    ig_mem_free(&a, vl->slots);
    ig_mem_free(&a, vl);
}

void ig_virtual_list_sync(ig_ctx_t *ctx, ig_virtual_list_t *vl) {
    if (!ctx || !vl) return;
    uint32_t pidx = 0u, sidx = 0u;
    if (!ig_node_resolve(ctx, vl->scroll_parent, &pidx) ||
        !ig_node_resolve(ctx, vl->spacer, &sidx)) return;

    int32_t raw_tot = ig_sig_get_i32(ctx, vl->total_count_sig);
    uint32_t total  = raw_tot > 0 ? (uint32_t)raw_tot : 0u;
    float rem       = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    float row_h     = fmaxf(1.0f, vl->row_height_rem * rem);

    vl->has_synced  = true;
    vl->last_total  = raw_tot;
    vl->last_rem_px = rem;

    /* Update spacer total height in true rem so runtime zoom scales automatically */
    float tot_rem = (float)total * vl->row_height_rem;
    if (ctx->nodes.layout_hot[sidx].height_u != (uint8_t)IG_LEN_REM ||
        fabsf(ctx->nodes.layout_hot[sidx].height_val - tot_rem) > 0.01f) {
        ig_lh_set_h(&ctx->nodes.layout_hot[sidx], ig_rem(tot_rem));
        ig_lh_set_w(&ctx->nodes.layout_hot[sidx], ig_pct(100.0f));
        ig_node_mark_dirty(ctx, vl->spacer, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }

    float scroll_y   = ctx->nodes.layout_out[pidx].scroll_y;
    float raw_view_h = ctx->nodes.layout_out[pidx].rect.h;
    float view_h     = raw_view_h;
    if (view_h <= 0.0f) view_h = 400.0f;
    vl->last_view_h = raw_view_h;

    uint32_t first = 0u, last = 0u;
    if (total > 0u) {
        float sy_pos    = (isfinite(scroll_y) && scroll_y > 0.0f) ? scroll_y : 0.0f;
        float rf        = floorf(sy_pos / row_h);
        float rl        = ceilf((sy_pos + view_h) / row_h);
        uint32_t raw_first = (isfinite(rf) && rf > 0.0f) ? (rf >= (float)total ? total - 1u : (uint32_t)rf) : 0u;
        uint32_t raw_last  = (isfinite(rl) && rl > 0.0f) ? (rl >= (float)total ? total - 1u : (uint32_t)rl) : 0u;
        first = raw_first > vl->overscan ? (raw_first - vl->overscan) : 0u;
        last  = (raw_last <= total - 1u - vl->overscan && total > vl->overscan)
              ? (raw_last + vl->overscan)
              : (total - 1u);
        if (last >= total) last = total - 1u;
        if (first > last) first = last;
    }

    vl->first_vis = first;
    vl->last_vis  = total > 0u ? last : 0u;

    ig_untrack_begin(ctx);
    uint32_t want_n = total > 0u ? (last - first + 1u) : 0u;
    for (uint32_t i = 0; i < vl->slot_count; i++) vl->slots[i].kept = false;

    ig_virt_slot_t *next_slots = NULL;
    if (want_n > 0u) {
        next_slots = (ig_virt_slot_t *)ig_mem_calloc(&vl->alloc, want_n, sizeof(ig_virt_slot_t));
    }

    for (uint32_t wi = 0; wi < want_n; wi++) {
        uint32_t row_idx = first + wi;
        uint64_t key = vl->key_fn ? vl->key_fn(row_idx, vl->ud) : (uint64_t)row_idx;
        uint32_t found = IG_INVALID_IDX;
        for (uint32_t oi = 0; oi < vl->slot_count; oi++) {
            if (!vl->slots[oi].kept && vl->slots[oi].key == key) { found = oi; break; }
        }
        if (found != IG_INVALID_IDX) {
            vl->slots[found].kept = true;
            next_slots[wi] = vl->slots[found];
            next_slots[wi].index = row_idx;
            uint32_t nidx = 0u;
            if (ig_node_resolve(ctx, next_slots[wi].node, &nidx)) {
                float new_y_rem = (float)row_idx * vl->row_height_rem;
                ig_layout_hot_t *rli = &ctx->nodes.layout_hot[nidx];
                ig_layout_ext_t *rlx = ig_node_layout_ext_ensure(ctx, nidx);
                if (rlx && (ig_len_unit(rlx->inset_y) != IG_LEN_REM || fabsf(ig_len_val(rlx->inset_y) - new_y_rem) > 0.001f ||
                    rli->height_u != (uint8_t)IG_LEN_REM  || fabsf(rli->height_val - vl->row_height_rem) > 0.001f)) {
                    rlx->inset_y = ig_rem(new_y_rem);
                    ig_lh_set_h(rli, ig_rem(vl->row_height_rem));
                    ig_node_mark_dirty(ctx, next_slots[wi].node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
                }
            }
        } else {
            ig_scope_t rsc = ig_scope_create(ctx, vl->owner_scope);
            ig_scope_push(ctx, rsc);
            ig_node_t row = ig_node_create(ctx, IG_NODE_BOX);
            ig_layout_in_t li = ig_layout_in_default();
            li.pos     = IG_POS_ABSOLUTE;
            li.inset_x = ig_px(0.0f);
            li.inset_y = ig_rem((float)row_idx * vl->row_height_rem);
            li.width   = (ctx->nodes.layout_hot[pidx].flags & IG_LH_SCROLL_X) ? ig_auto() : ig_pct(100.0f);
            li.min_w   = ig_pct(100.0f);
            li.height  = ig_rem(vl->row_height_rem);
            ig_node_set_layout(ctx, row, &li);
            ig_node_append(ctx, vl->spacer, row);
            if (vl->mount_row) vl->mount_row(ctx, row, row_idx, key, vl->ud);
            ig_scope_pop(ctx);

            next_slots[wi].index = row_idx;
            next_slots[wi].key   = key;
            next_slots[wi].scope = rsc;
            next_slots[wi].node  = row;
            next_slots[wi].kept  = true;
        }
    }

    for (uint32_t i = 0; i < vl->slot_count; i++) {
        if (!vl->slots[i].kept && !ig_scope_is_null(vl->slots[i].scope)) {
            ig_scope_dispose(ctx, vl->slots[i].scope);
        }
    }

    ig_mem_free(&vl->alloc, vl->slots);
    vl->slots      = next_slots;
    vl->slot_count = want_n;
    ig_virt_apply_selection_paint(ctx, vl);
    ig_untrack_end(ctx);
}

static void ig_virt_count_effect(ig_ctx_t *ctx, void *ud) {
    ig_virtual_list_t *vl = (ig_virtual_list_t *)ud;
    (void)ig_sig_get_i32(ctx, ctx->theme_ver_sig);
    int32_t raw_tot = ig_sig_get_i32(ctx, vl->total_count_sig);
    float rem       = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    if (vl->has_synced && raw_tot == vl->last_total && fabsf(rem - vl->last_rem_px) < 1e-4f) {
        return; /* Dark<->Light theme toggle with unchanged rem_px: 0 layout work */
    }
    ig_virtual_list_sync(ctx, vl);
}

static void ig_virt_on_scroll(ig_ev_t *ev, void *ud) {
    ig_virtual_list_t *vl = (ig_virtual_list_t *)ud;
    if (!vl) return;
    ig_virtual_list_sync(ev->ctx, vl);
}

static void ig_virt_on_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    ig_virtual_list_t *vl = (ig_virtual_list_t *)ud;
    if (!ctx || !vl || rect.h <= 0.0f) return;
    float rem   = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    float row_h = fmaxf(1.0f, vl->row_height_rem * rem);
    if (fabsf(rect.h - vl->last_view_h) > row_h * 0.5f) {
        ig_virtual_list_sync(ctx, vl);
    }
}

ig_virtual_list_t *ig_virtual_list_create(ig_ctx_t *ctx, ig_node_t scroll_parent,
                                            ig_sig_t total_count_sig, float row_height_rem,
                                            uint32_t overscan, ig_virt_key_fn key_fn,
                                            ig_virt_mount_row_fn mount_row, void *ud) {
    if (!ctx || !ig_node_is_alive(ctx, scroll_parent)) return NULL;
    ig_virtual_list_t *vl = (ig_virtual_list_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_virtual_list_t));
    if (!vl) return NULL;

    ig_node_t spacer = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, scroll_parent, spacer);

    vl->alloc           = ctx->alloc;
    vl->ctx             = ctx;
    vl->scroll_parent   = scroll_parent;
    vl->spacer          = spacer;
    vl->total_count_sig = total_count_sig;
    vl->row_height_rem  = row_height_rem > 0.1f ? row_height_rem : 2.25f;
    vl->overscan        = overscan;
    vl->key_fn          = key_fn;
    vl->mount_row       = mount_row;
    vl->ud              = ud;
    vl->owner_scope     = ig_scope_current(ctx);

    ig_on_cleanup(ctx, ig_virt_cleanup, vl);
    ig_effect_create(ctx, ig_virt_count_effect, vl);
    ig_node_on(ctx, scroll_parent, IG_EV_SCROLL, false, ig_virt_on_scroll, vl);
    ig_node_on_layout(ctx, scroll_parent, ig_virt_on_layout, vl);
    return vl;
}

uint32_t ig_virtual_list_mounted_count(const ig_virtual_list_t *vl) {
    return vl ? vl->slot_count : 0u;
}

uint32_t ig_virtual_list_first_visible(const ig_virtual_list_t *vl) {
    return vl ? vl->first_vis : 0u;
}

uint32_t ig_virtual_list_last_visible(const ig_virtual_list_t *vl) {
    return vl ? vl->last_vis : 0u;
}
