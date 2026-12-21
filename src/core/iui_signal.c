#include "iui_internal.h"

#include <math.h>
#include <string.h>

/* ==================== Internal Growable Pool Helpers ==================== */

#define IUI_SIG_GROW(alloc, ptr, old_cap, new_cap, type) \
    do { \
        type *_np = (type *)iui_mem_realloc((alloc), (ptr), (size_t)(new_cap) * sizeof(type)); \
        if (!_np) return false; \
        if ((new_cap) > (old_cap)) { \
            memset(_np + (old_cap), 0, (size_t)((new_cap) - (old_cap)) * sizeof(type)); \
        } \
        (ptr) = _np; \
    } while (0)

static bool iui_scopes_grow(iui_ctx_t *ctx, uint32_t min_cap) {
    iui_scopes_soa_t *s = &ctx->scopes;
    if (min_cap <= s->cap) return true;
    uint32_t ncap = s->cap ? s->cap * 2u : 64u;
    while (ncap < min_cap) ncap *= 2u;
    if (ncap > IUI_HANDLE_MAX_SLOTS) return false;
    const iui_alloc_t *a = &ctx->alloc;
    uint32_t ocap = s->cap;
    IUI_SIG_GROW(a, s->alive,         ocap, ncap, uint8_t);
    IUI_SIG_GROW(a, s->generation,    ocap, ncap, uint16_t);
    IUI_SIG_GROW(a, s->parent,        ocap, ncap, uint32_t);
    IUI_SIG_GROW(a, s->first_child,   ocap, ncap, uint32_t);
    IUI_SIG_GROW(a, s->last_child,    ocap, ncap, uint32_t);
    IUI_SIG_GROW(a, s->prev_sib,      ocap, ncap, uint32_t);
    IUI_SIG_GROW(a, s->next_sib,      ocap, ncap, uint32_t);
    IUI_SIG_GROW(a, s->first_sig,     ocap, ncap, uint32_t);
    IUI_SIG_GROW(a, s->first_eff,     ocap, ncap, uint32_t);
    IUI_SIG_GROW(a, s->first_cleanup, ocap, ncap, uint32_t);
    IUI_SIG_GROW(a, s->first_timer,   ocap, ncap, uint32_t);
    IUI_SIG_GROW(a, s->first_kv,       ocap, ncap, uint32_t);
    IUI_SIG_GROW(a, s->first_node,      ocap, ncap, uint32_t);
    IUI_SIG_GROW(a, s->first_listener,  ocap, ncap, uint32_t);
    IUI_SIG_GROW(a, s->first_frame_sub, ocap, ncap, uint32_t);
    IUI_SIG_GROW(a, s->first_layout_obs, ocap, ncap, uint32_t);
    for (uint32_t i = ocap; i < ncap; i++) {
        s->generation[i]      = 1u;
        s->parent[i]          = IUI_INVALID_IDX;
        s->first_child[i]     = IUI_INVALID_IDX;
        s->last_child[i]      = IUI_INVALID_IDX;
        s->prev_sib[i]        = IUI_INVALID_IDX;
        s->next_sib[i]        = IUI_INVALID_IDX;
        s->first_sig[i]       = IUI_INVALID_IDX;
        s->first_eff[i]       = IUI_INVALID_IDX;
        s->first_cleanup[i]   = IUI_INVALID_IDX;
        s->first_timer[i]     = IUI_INVALID_IDX;
        s->first_kv[i]        = IUI_INVALID_IDX;
        s->first_node[i]      = IUI_INVALID_IDX;
        s->first_listener[i]  = IUI_INVALID_IDX;
        s->first_frame_sub[i] = IUI_INVALID_IDX;
        s->first_layout_obs[i] = IUI_INVALID_IDX;
    }
    s->cap = ncap;
    return true;
}

static bool iui_sigs_grow(iui_ctx_t *ctx, uint32_t min_cap) {
    iui_sigs_soa_t *g = &ctx->sigs;
    if (min_cap <= g->cap) return true;
    uint32_t ncap = g->cap ? g->cap * 2u : 128u;
    while (ncap < min_cap) ncap *= 2u;
    if (ncap > IUI_HANDLE_MAX_SLOTS) return false;
    const iui_alloc_t *a = &ctx->alloc;
    uint32_t ocap = g->cap;
    IUI_SIG_GROW(a, g->alive,       ocap, ncap, uint8_t);
    IUI_SIG_GROW(a, g->generation,  ocap, ncap, uint16_t);
    IUI_SIG_GROW(a, g->kind,        ocap, ncap, iui_val_kind_t);
    IUI_SIG_GROW(a, g->is_memo,     ocap, ncap, uint8_t);
    IUI_SIG_GROW(a, g->state,       ocap, ncap, uint8_t);
    IUI_SIG_GROW(a, g->version,     ocap, ncap, uint64_t);
    IUI_SIG_GROW(a, g->depth,       ocap, ncap, uint32_t);
    IUI_SIG_GROW(a, g->owner_scope, ocap, ncap, uint32_t);
    IUI_SIG_GROW(a, g->scope_next,  ocap, ncap, uint32_t);
    IUI_SIG_GROW(a, g->val_bool,    ocap, ncap, uint8_t);
    IUI_SIG_GROW(a, g->val_i32,     ocap, ncap, int32_t);
    IUI_SIG_GROW(a, g->val_f32,     ocap, ncap, float);
    IUI_SIG_GROW(a, g->val_rgba,    ocap, ncap, iui_rgba_t);
    IUI_SIG_GROW(a, g->val_str,     ocap, ncap, iui_str_buf_t);
    IUI_SIG_GROW(a, g->val_ptr,     ocap, ncap, void *);
    IUI_SIG_GROW(a, g->memo_fn,     ocap, ncap, iui_memo_fn_u);
    IUI_SIG_GROW(a, g->memo_ud,     ocap, ncap, void *);
    IUI_SIG_GROW(a, g->subs,        ocap, ncap, iui_u32_vec_t);
    IUI_SIG_GROW(a, g->deps,        ocap, ncap, iui_dep_vec_t);
    for (uint32_t i = ocap; i < ncap; i++) {
        g->generation[i]  = 1u;
        g->owner_scope[i] = IUI_INVALID_IDX;
        g->scope_next[i]  = IUI_INVALID_IDX;
    }
    g->cap = ncap;
    return true;
}

static bool iui_effs_grow(iui_ctx_t *ctx, uint32_t min_cap) {
    iui_effs_soa_t *e = &ctx->effs;
    if (min_cap <= e->cap) return true;
    uint32_t ncap = e->cap ? e->cap * 2u : 64u;
    while (ncap < min_cap) ncap *= 2u;
    if (ncap > IUI_HANDLE_MAX_SLOTS) return false;
    const iui_alloc_t *a = &ctx->alloc;
    uint32_t ocap = e->cap;
    IUI_SIG_GROW(a, e->alive,       ocap, ncap, uint8_t);
    IUI_SIG_GROW(a, e->generation,  ocap, ncap, uint16_t);
    IUI_SIG_GROW(a, e->state,       ocap, ncap, uint8_t);
    IUI_SIG_GROW(a, e->queued,      ocap, ncap, uint8_t);
    IUI_SIG_GROW(a, e->depth,       ocap, ncap, uint32_t);
    IUI_SIG_GROW(a, e->fn,          ocap, ncap, iui_effect_fn);
    IUI_SIG_GROW(a, e->ud,          ocap, ncap, void *);
    IUI_SIG_GROW(a, e->owner_scope, ocap, ncap, uint32_t);
    IUI_SIG_GROW(a, e->inner_scope, ocap, ncap, iui_scope_t);
    IUI_SIG_GROW(a, e->scope_next,  ocap, ncap, uint32_t);
    IUI_SIG_GROW(a, e->deps,        ocap, ncap, iui_dep_vec_t);
    for (uint32_t i = ocap; i < ncap; i++) {
        e->generation[i]  = 1u;
        e->owner_scope[i] = IUI_INVALID_IDX;
        e->scope_next[i]  = IUI_INVALID_IDX;
    }
    e->cap = ncap;
    return true;
}

static void iui_dep_vec_push(const iui_alloc_t *a, iui_dep_vec_t *v, iui_sig_t sig, uint64_t ver) {
    for (uint32_t i = 0; i < v->count; i++) {
        if (v->data[i].sig.raw == sig.raw) {
            v->data[i].seen_ver = ver;
            return;
        }
    }
    if (v->count >= v->cap) {
        uint32_t ncap = v->cap ? v->cap * 2u : 4u;
        iui_dep_edge_t *nd = (iui_dep_edge_t *)iui_mem_realloc(a, v->data,
                                                               (size_t)ncap * sizeof(iui_dep_edge_t));
        if (!nd) return;
        v->data = nd;
        v->cap  = ncap;
    }
    v->data[v->count].sig      = sig;
    v->data[v->count].seen_ver = ver;
    v->count++;
}

static bool iui_obs_push(iui_ctx_t *ctx, uint32_t tag) {
    if (ctx->obs_stack_len >= ctx->obs_stack_cap) {
        uint32_t ncap = ctx->obs_stack_cap ? ctx->obs_stack_cap * 2u : 16u;
        uint32_t *np = (uint32_t *)iui_mem_realloc(&ctx->alloc, ctx->obs_stack,
                                                   (size_t)ncap * sizeof(uint32_t));
        if (!np) return false;
        ctx->obs_stack     = np;
        ctx->obs_stack_cap = ncap;
    }
    ctx->obs_stack[ctx->obs_stack_len++] = tag;
    return true;
}

static void iui_obs_pop(iui_ctx_t *ctx) {
    if (ctx->obs_stack_len > 0u) ctx->obs_stack_len--;
}

static void iui_enqueue_effect(iui_ctx_t *ctx, uint32_t eff_idx) {
    if (!ctx->effs.alive[eff_idx] || ctx->effs.queued[eff_idx]) return;
    if (ctx->pending_effs_len >= ctx->pending_effs_cap) {
        uint32_t ncap = ctx->pending_effs_cap ? ctx->pending_effs_cap * 2u : 32u;
        uint32_t *np = (uint32_t *)iui_mem_realloc(&ctx->alloc, ctx->pending_effs,
                                                   (size_t)ncap * sizeof(uint32_t));
        if (!np) return;
        ctx->pending_effs     = np;
        ctx->pending_effs_cap = ncap;
    }
    ctx->effs.queued[eff_idx] = 1u;
    ctx->pending_effs[ctx->pending_effs_len++] = eff_idx;
}

/* ==================== Context Init & Shutdown ==================== */

void iui_signal_init_ctx(iui_ctx_t *ctx) {
    iui_scopes_grow(ctx, 64u);
    iui_sigs_grow(ctx, 128u);
    iui_effs_grow(ctx, 64u);
    ctx->root_scope = iui_scope_create(ctx, IUI_SCOPE_NULL);
    iui_scope_push(ctx, ctx->root_scope);
}

void iui_signal_shutdown_ctx(iui_ctx_t *ctx) {
    const iui_alloc_t *a = &ctx->alloc;

    for (uint32_t i = 0; i < ctx->sigs.count; i++) {
        iui_str_buf_free(&ctx->sigs.val_str[i]);
        iui_mem_free(a, ctx->sigs.subs[i].data);
        iui_mem_free(a, ctx->sigs.deps[i].data);
    }
    for (uint32_t i = 0; i < ctx->effs.count; i++) {
        iui_mem_free(a, ctx->effs.deps[i].data);
    }

    iui_mem_free(a, ctx->scopes.free_stack);
    iui_mem_free(a, ctx->scopes.alive);
    iui_mem_free(a, ctx->scopes.generation);
    iui_mem_free(a, ctx->scopes.parent);
    iui_mem_free(a, ctx->scopes.first_child);
    iui_mem_free(a, ctx->scopes.last_child);
    iui_mem_free(a, ctx->scopes.prev_sib);
    iui_mem_free(a, ctx->scopes.next_sib);
    iui_mem_free(a, ctx->scopes.first_sig);
    iui_mem_free(a, ctx->scopes.first_eff);
    iui_mem_free(a, ctx->scopes.first_cleanup);
    iui_mem_free(a, ctx->scopes.first_timer);
    iui_mem_free(a, ctx->scopes.first_kv);
    iui_mem_free(a, ctx->scopes.first_node);
    iui_mem_free(a, ctx->scopes.first_listener);
    iui_mem_free(a, ctx->scopes.first_frame_sub);
    iui_mem_free(a, ctx->scopes.first_layout_obs);

    iui_mem_free(a, ctx->sigs.free_stack);
    iui_mem_free(a, ctx->sigs.alive);
    iui_mem_free(a, ctx->sigs.generation);
    iui_mem_free(a, ctx->sigs.kind);
    iui_mem_free(a, ctx->sigs.is_memo);
    iui_mem_free(a, ctx->sigs.state);
    iui_mem_free(a, ctx->sigs.version);
    iui_mem_free(a, ctx->sigs.depth);
    iui_mem_free(a, ctx->sigs.owner_scope);
    iui_mem_free(a, ctx->sigs.scope_next);
    iui_mem_free(a, ctx->sigs.val_bool);
    iui_mem_free(a, ctx->sigs.val_i32);
    iui_mem_free(a, ctx->sigs.val_f32);
    iui_mem_free(a, ctx->sigs.val_rgba);
    iui_mem_free(a, ctx->sigs.val_str);
    iui_mem_free(a, ctx->sigs.val_ptr);
    iui_mem_free(a, ctx->sigs.memo_fn);
    iui_mem_free(a, ctx->sigs.memo_ud);
    iui_mem_free(a, ctx->sigs.subs);
    iui_mem_free(a, ctx->sigs.deps);

    iui_mem_free(a, ctx->effs.free_stack);
    iui_mem_free(a, ctx->effs.alive);
    iui_mem_free(a, ctx->effs.generation);
    iui_mem_free(a, ctx->effs.state);
    iui_mem_free(a, ctx->effs.queued);
    iui_mem_free(a, ctx->effs.depth);
    iui_mem_free(a, ctx->effs.fn);
    iui_mem_free(a, ctx->effs.ud);
    iui_mem_free(a, ctx->effs.owner_scope);
    iui_mem_free(a, ctx->effs.inner_scope);
    iui_mem_free(a, ctx->effs.scope_next);
    iui_mem_free(a, ctx->effs.deps);

    iui_mem_free(a, ctx->cleanups);
    iui_mem_free(a, ctx->cleanup_free);
    iui_mem_free(a, ctx->kvs);
    iui_mem_free(a, ctx->kv_free);
    iui_mem_free(a, ctx->scope_stack);
    iui_mem_free(a, ctx->obs_stack);
    iui_mem_free(a, ctx->pending_effs);
}

/* ==================== Owned Reactive Scopes ==================== */

iui_scope_t iui_scope_create(iui_ctx_t *ctx, iui_scope_t parent) {
    if (!ctx) return IUI_SCOPE_NULL;
    iui_scopes_soa_t *s = &ctx->scopes;
    uint32_t idx;
    if (s->free_count > 0u) {
        idx = s->free_stack[--s->free_count];
    } else {
        if (!iui_scopes_grow(ctx, s->count + 1u)) return IUI_SCOPE_NULL;
        idx = s->count++;
    }

    uint32_t pidx = IUI_INVALID_IDX;
    if (!iui_scope_is_null(parent)) {
        if (!iui_scope_resolve(ctx, parent, &pidx)) pidx = IUI_INVALID_IDX;
    }

    s->alive[idx]         = 1u;
    s->parent[idx]        = pidx;
    s->first_child[idx]   = IUI_INVALID_IDX;
    s->last_child[idx]    = IUI_INVALID_IDX;
    s->prev_sib[idx]      = IUI_INVALID_IDX;
    s->next_sib[idx]      = IUI_INVALID_IDX;
    s->first_sig[idx]     = IUI_INVALID_IDX;
    s->first_eff[idx]     = IUI_INVALID_IDX;
    s->first_cleanup[idx] = IUI_INVALID_IDX;
    s->first_timer[idx]   = IUI_INVALID_IDX;
    s->first_kv[idx]       = IUI_INVALID_IDX;
    s->first_node[idx]      = IUI_INVALID_IDX;
    s->first_listener[idx]  = IUI_INVALID_IDX;
    s->first_frame_sub[idx] = IUI_INVALID_IDX;
    s->first_layout_obs[idx] = IUI_INVALID_IDX;

    if (pidx != IUI_INVALID_IDX) {
        uint32_t last = s->last_child[pidx];
        s->prev_sib[idx] = last;
        if (last != IUI_INVALID_IDX) s->next_sib[last] = idx;
        else                         s->first_child[pidx] = idx;
        s->last_child[pidx] = idx;
    }

    s->alive_count++;
    iui_scope_t h = { iui_handle_make(idx, s->generation[idx]) };
    return h;
}

void iui_scope_push(iui_ctx_t *ctx, iui_scope_t scope) {
    if (!ctx) return;
    if (ctx->scope_stack_len >= ctx->scope_stack_cap) {
        uint32_t ncap = ctx->scope_stack_cap ? ctx->scope_stack_cap * 2u : 16u;
        iui_scope_t *ns = (iui_scope_t *)iui_mem_realloc(&ctx->alloc, ctx->scope_stack,
                                                         (size_t)ncap * sizeof(iui_scope_t));
        if (!ns) return;
        ctx->scope_stack     = ns;
        ctx->scope_stack_cap = ncap;
    }
    ctx->scope_stack[ctx->scope_stack_len++] = scope;
}

void iui_scope_pop(iui_ctx_t *ctx) {
    if (!ctx || ctx->scope_stack_len == 0u) return;
    ctx->scope_stack_len--;
}

iui_scope_t iui_scope_current(const iui_ctx_t *ctx) {
    if (!ctx) return IUI_SCOPE_NULL;
    if (ctx->scope_stack_len > 0u) return ctx->scope_stack[ctx->scope_stack_len - 1u];
    return ctx->root_scope;
}

bool iui_scope_is_alive(const iui_ctx_t *ctx, iui_scope_t scope) {
    return iui_scope_resolve(ctx, scope, NULL);
}

uint32_t iui_scope_alive_count(const iui_ctx_t *ctx) {
    return ctx ? ctx->scopes.alive_count : 0u;
}

void iui_on_cleanup(iui_ctx_t *ctx, iui_cleanup_fn fn, void *ud) {
    if (!ctx || !fn) return;
    uint32_t sidx = 0u;
    if (!iui_scope_resolve(ctx, iui_scope_current(ctx), &sidx)) return;

    uint32_t rec_idx;
    if (ctx->cleanup_free_count > 0u) {
        rec_idx = ctx->cleanup_free[--ctx->cleanup_free_count];
    } else {
        if (ctx->cleanup_count >= ctx->cleanup_cap) {
            uint32_t ncap = ctx->cleanup_cap ? ctx->cleanup_cap * 2u : 32u;
            iui_cleanup_rec_t *nc = (iui_cleanup_rec_t *)iui_mem_realloc(
                &ctx->alloc, ctx->cleanups, (size_t)ncap * sizeof(iui_cleanup_rec_t));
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
    iui_alloc_t alloc;
    uint64_t    _align_u64;
    double      _align_f64;
    void       *_align_ptr;
    uint8_t     _pad[32];
} iui_scope_alloc_hdr_t;

static void iui_scope_alloc_free(void *ud) {
    iui_scope_alloc_hdr_t *hdr = (iui_scope_alloc_hdr_t *)ud;
    if (!hdr) return;
    iui_alloc_t a = hdr->alloc;
    iui_mem_free(&a, hdr);
}

void *iui_scope_alloc(iui_ctx_t *ctx, size_t size) {
    if (!ctx || size == 0u) return NULL;
    if (!iui_scope_resolve(ctx, iui_scope_current(ctx), NULL)) return NULL;
    size_t total = sizeof(iui_scope_alloc_hdr_t) + size;
    if (total < size) return NULL;
    iui_scope_alloc_hdr_t *hdr = (iui_scope_alloc_hdr_t *)iui_mem_calloc(&ctx->alloc, 1u, total);
    if (!hdr) return NULL;
    hdr->alloc = ctx->alloc;
    iui_on_cleanup(ctx, iui_scope_alloc_free, hdr);
    return (void *)(hdr + 1);
}

void *iui_scope_calloc(iui_ctx_t *ctx, size_t count, size_t size) {
    if (!ctx || count == 0u || size == 0u) return NULL;
    if (count > ((size_t)-1) / size) return NULL;
    return iui_scope_alloc(ctx, count * size);
}

/* ==================== Scoped Context (iui_provide / iui_use_context) ==================== */

void iui_provide(iui_ctx_t *ctx, iui_ctx_key_t key, void *value) {
    if (!ctx) return;
    uint32_t sidx = 0u;
    if (!iui_scope_resolve(ctx, iui_scope_current(ctx), &sidx)) return;

    /* Update existing key in same scope if present */
    for (uint32_t k = ctx->scopes.first_kv[sidx]; k != IUI_INVALID_IDX; k = ctx->kvs[k].next) {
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
            iui_ctx_kv_t *nk = (iui_ctx_kv_t *)iui_mem_realloc(
                &ctx->alloc, ctx->kvs, (size_t)ncap * sizeof(iui_ctx_kv_t));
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

void *iui_use_context(const iui_ctx_t *ctx, iui_ctx_key_t key) {
    if (!ctx) return NULL;
    uint32_t sidx = 0u;
    if (!iui_scope_resolve(ctx, iui_scope_current(ctx), &sidx)) return NULL;
    while (sidx != IUI_INVALID_IDX && ctx->scopes.alive[sidx]) {
        for (uint32_t k = ctx->scopes.first_kv[sidx]; k != IUI_INVALID_IDX; k = ctx->kvs[k].next) {
            if (ctx->kvs[k].key == key) return ctx->kvs[k].value;
        }
        sidx = ctx->scopes.parent[sidx];
    }
    return NULL;
}

/* Node <-> Scope O(1) doubly-linked registration hooks */
void iui_signal_register_node(iui_ctx_t *ctx, uint32_t node_idx) {
    iui_scope_t cur = iui_scope_current(ctx);
    uint32_t sidx = 0u;
    if (!iui_scope_resolve(ctx, cur, &sidx)) return;
    uint32_t head = ctx->scopes.first_node[sidx];
    ctx->nodes.scope[node_idx]      = cur;
    ctx->nodes.scope_prev[node_idx] = IUI_INVALID_IDX;
    ctx->nodes.scope_next[node_idx] = head;
    if (head != IUI_INVALID_IDX) ctx->nodes.scope_prev[head] = node_idx;
    ctx->scopes.first_node[sidx]    = node_idx;
}

void iui_signal_unregister_node(iui_ctx_t *ctx, uint32_t node_idx) {
    iui_scope_t sc = ctx->nodes.scope[node_idx];
    ctx->nodes.scope[node_idx] = IUI_SCOPE_NULL;
    uint32_t prev = ctx->nodes.scope_prev[node_idx];
    uint32_t next = ctx->nodes.scope_next[node_idx];
    ctx->nodes.scope_prev[node_idx] = IUI_INVALID_IDX;
    ctx->nodes.scope_next[node_idx] = IUI_INVALID_IDX;

    /* Always relink doubly-linked neighbors unconditionally, even if scope is mid-teardown */
    if (prev != IUI_INVALID_IDX) {
        ctx->nodes.scope_next[prev] = next;
    } else if (sc.raw != 0u) {
        uint32_t raw_sidx = iui_handle_idx(sc.raw);
        if (raw_sidx < ctx->scopes.count && ctx->scopes.first_node[raw_sidx] == node_idx) {
            ctx->scopes.first_node[raw_sidx] = next;
        }
    }
    if (next != IUI_INVALID_IDX) {
        ctx->nodes.scope_prev[next] = prev;
    }
}

void iui_signal_attach_owned_scope(iui_ctx_t *ctx, iui_node_t node, iui_scope_t scope) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    ctx->nodes.owned_scope[idx] = scope;
}

/* ==================== Internal Signal/Effect Teardown ==================== */

static void iui_sig_clear_deps(iui_ctx_t *ctx, uint32_t memo_idx) {
    iui_dep_vec_t *deps = &ctx->sigs.deps[memo_idx];
    for (uint32_t i = 0; i < deps->count; i++) {
        uint32_t src_idx = 0u;
        if (iui_sig_resolve(ctx, deps->data[i].sig, &src_idx)) {
            iui_u32_vec_remove_swap(&ctx->sigs.subs[src_idx], memo_idx);
        }
    }
    deps->count = 0u;
}

static void iui_eff_clear_deps(iui_ctx_t *ctx, uint32_t eff_idx) {
    iui_dep_vec_t *deps = &ctx->effs.deps[eff_idx];
    uint32_t tag = IUI_OBS_EFFECT | eff_idx;
    for (uint32_t i = 0; i < deps->count; i++) {
        uint32_t src_idx = 0u;
        if (iui_sig_resolve(ctx, deps->data[i].sig, &src_idx)) {
            iui_u32_vec_remove_swap(&ctx->sigs.subs[src_idx], tag);
        }
    }
    deps->count = 0u;
}

static void iui_sig_destroy_idx(iui_ctx_t *ctx, uint32_t idx) {
    iui_sigs_soa_t *g = &ctx->sigs;
    if (!g->alive[idx]) return;
    iui_sig_clear_deps(ctx, idx);

    g->alive[idx]      = 0u;
    g->generation[idx] = iui_gen_next(g->generation[idx]);
    g->subs[idx].count = 0u;
    g->owner_scope[idx] = IUI_INVALID_IDX;
    g->scope_next[idx]  = IUI_INVALID_IDX;
    iui_str_buf_clear(&g->val_str[idx]);
    if (g->alive_count > 0u) g->alive_count--;

    if (g->free_count >= g->free_cap) {
        uint32_t ncap = g->free_cap ? g->free_cap * 2u : 64u;
        uint32_t *nf = (uint32_t *)iui_mem_realloc(&ctx->alloc, g->free_stack,
                                                   (size_t)ncap * sizeof(uint32_t));
        if (nf) { g->free_stack = nf; g->free_cap = ncap; }
    }
    if (g->free_count < g->free_cap) g->free_stack[g->free_count++] = idx;
}

void iui_sig_dispose(iui_ctx_t *ctx, iui_sig_t sig) {
    uint32_t idx = 0u;
    if (!iui_sig_resolve(ctx, sig, &idx)) return;
    uint32_t sidx = ctx->sigs.owner_scope[idx];
    if (sidx != IUI_INVALID_IDX && sidx < ctx->scopes.count && ctx->scopes.alive[sidx]) {
        uint32_t *pp = &ctx->scopes.first_sig[sidx];
        while (*pp != IUI_INVALID_IDX) {
            if (*pp == idx) {
                *pp = ctx->sigs.scope_next[idx];
                break;
            }
            pp = &ctx->sigs.scope_next[*pp];
        }
    }
    iui_sig_destroy_idx(ctx, idx);
}

static void iui_eff_destroy_idx(iui_ctx_t *ctx, uint32_t idx) {
    iui_effs_soa_t *e = &ctx->effs;
    if (!e->alive[idx]) return;

    iui_scope_t inner = e->inner_scope[idx];
    e->alive[idx]       = 0u;
    e->queued[idx]      = 0u;
    e->generation[idx]  = iui_gen_next(e->generation[idx]);
    e->inner_scope[idx] = IUI_SCOPE_NULL;
    e->owner_scope[idx] = IUI_INVALID_IDX;
    e->scope_next[idx]  = IUI_INVALID_IDX;
    if (e->alive_count > 0u) e->alive_count--;

    iui_eff_clear_deps(ctx, idx);

    if (!iui_scope_is_null(inner)) iui_scope_dispose(ctx, inner);

    if (e->free_count >= e->free_cap) {
        uint32_t ncap = e->free_cap ? e->free_cap * 2u : 32u;
        uint32_t *nf = (uint32_t *)iui_mem_realloc(&ctx->alloc, e->free_stack,
                                                   (size_t)ncap * sizeof(uint32_t));
        if (nf) { e->free_stack = nf; e->free_cap = ncap; }
    }
    if (e->free_count < e->free_cap) e->free_stack[e->free_count++] = idx;
}

void iui_scope_dispose(iui_ctx_t *ctx, iui_scope_t scope) {
    uint32_t sidx = 0u;
    if (!iui_scope_resolve(ctx, scope, &sidx)) return;

    iui_scopes_soa_t *s = &ctx->scopes;

    /* Unlink from parent scope */
    uint32_t pidx = s->parent[sidx];
    if (pidx != IUI_INVALID_IDX && s->alive[pidx]) {
        uint32_t prev = s->prev_sib[sidx];
        uint32_t next = s->next_sib[sidx];
        if (prev != IUI_INVALID_IDX) s->next_sib[prev] = next;
        else                         s->first_child[pidx] = next;
        if (next != IUI_INVALID_IDX) s->prev_sib[next] = prev;
        else                         s->last_child[pidx] = prev;
    }

    /* Mark dead + bump generation BEFORE cascading to guarantee re-entrancy safety */
    s->alive[sidx]      = 0u;
    s->generation[sidx] = iui_gen_next(s->generation[sidx]);
    if (s->alive_count > 0u) s->alive_count--;

    /* Wrap entire scope teardown in a reactive batch so no mid-teardown signal
     * write from a cleanup can flush against half-disposed sibling effects/listeners. */
    iui_batch_begin(ctx);

    /* 1. Snapshot & detach child scopes, then dispose via generational handles */
    {
        iui_scope_t stack_ch[32];
        iui_scope_t *ch_list = stack_ch;
        uint32_t ch_cnt = 0u, ch_cap = 32u;
        uint32_t c = s->first_child[sidx];
        s->first_child[sidx] = IUI_INVALID_IDX;
        s->last_child[sidx]  = IUI_INVALID_IDX;
        while (c != IUI_INVALID_IDX) {
            uint32_t next = s->next_sib[c];
            s->parent[c]   = IUI_INVALID_IDX;
            s->prev_sib[c] = IUI_INVALID_IDX;
            s->next_sib[c] = IUI_INVALID_IDX;
            if (s->alive[c]) {
                if (ch_cnt >= ch_cap) {
                    uint32_t ncap = ch_cap * 2u;
                    iui_scope_t *nl = (iui_scope_t *)iui_mem_realloc(
                        &ctx->alloc, ch_list == stack_ch ? NULL : ch_list,
                        (size_t)ncap * sizeof(iui_scope_t));
                    if (nl) {
                        if (ch_list == stack_ch) memcpy(nl, stack_ch, sizeof(stack_ch));
                        ch_list = nl;
                        ch_cap  = ncap;
                    }
                }
                if (ch_cnt < ch_cap) {
                    ch_list[ch_cnt++].raw = iui_handle_make(c, s->generation[c]);
                }
            }
            c = next;
        }
        for (uint32_t i = 0u; i < ch_cnt; i++) {
            iui_scope_dispose(ctx, ch_list[i]);
        }
        if (ch_list != stack_ch) iui_mem_free(&ctx->alloc, ch_list);
    }

    /* 2. Cancel scope-owned timers, frame subs, layout observers & event listeners BEFORE freeing heap userdata in cleanups */
    iui_async_cancel_scope_timers(ctx, sidx);
    iui_shader_cancel_scope_frames(ctx, sidx);
    iui_layout_cancel_scope_obs(ctx, sidx);
    iui_event_cancel_scope_listeners(ctx, sidx);

    /* 3. Snapshot & detach effects owned by this scope, then dispose via generational handles */
    {
        iui_effect_t stack_ef[32];
        iui_effect_t *ef_list = stack_ef;
        uint32_t ef_cnt = 0u, ef_cap = 32u;
        uint32_t eff = s->first_eff[sidx];
        s->first_eff[sidx] = IUI_INVALID_IDX;
        while (eff != IUI_INVALID_IDX) {
            uint32_t next = ctx->effs.scope_next[eff];
            ctx->effs.owner_scope[eff] = IUI_INVALID_IDX;
            ctx->effs.scope_next[eff]  = IUI_INVALID_IDX;
            if (ctx->effs.alive[eff]) {
                if (ef_cnt >= ef_cap) {
                    uint32_t ncap = ef_cap * 2u;
                    iui_effect_t *nl = (iui_effect_t *)iui_mem_realloc(
                        &ctx->alloc, ef_list == stack_ef ? NULL : ef_list,
                        (size_t)ncap * sizeof(iui_effect_t));
                    if (nl) {
                        if (ef_list == stack_ef) memcpy(nl, stack_ef, sizeof(stack_ef));
                        ef_list = nl;
                        ef_cap  = ncap;
                    }
                }
                if (ef_cnt < ef_cap) {
                    ef_list[ef_cnt++].raw = iui_handle_make(eff, ctx->effs.generation[eff]);
                }
            }
            eff = next;
        }
        for (uint32_t i = 0u; i < ef_cnt; i++) {
            uint32_t eidx = 0u;
            if (iui_eff_resolve(ctx, ef_list[i], &eidx)) {
                iui_eff_destroy_idx(ctx, eidx);
            }
        }
        if (ef_list != stack_ef) iui_mem_free(&ctx->alloc, ef_list);
    }

    /* 4. Snapshot & detach scene nodes created inside this scope, then destroy via handles
     * (immune to reparenting where destroying node C also destroys earlier sibling B) */
    {
        iui_node_t stack_nd[32];
        iui_node_t *nd_list = stack_nd;
        uint32_t nd_cnt = 0u, nd_cap = 32u;
        uint32_t nidx = s->first_node[sidx];
        s->first_node[sidx] = IUI_INVALID_IDX;
        while (nidx != IUI_INVALID_IDX) {
            uint32_t next = ctx->nodes.scope_next[nidx];
            ctx->nodes.scope[nidx]      = IUI_SCOPE_NULL;
            ctx->nodes.scope_prev[nidx] = IUI_INVALID_IDX;
            ctx->nodes.scope_next[nidx] = IUI_INVALID_IDX;
            if (ctx->nodes.alive[nidx]) {
                if (nd_cnt >= nd_cap) {
                    uint32_t ncap = nd_cap * 2u;
                    iui_node_t *nl = (iui_node_t *)iui_mem_realloc(
                        &ctx->alloc, nd_list == stack_nd ? NULL : nd_list,
                        (size_t)ncap * sizeof(iui_node_t));
                    if (nl) {
                        if (nd_list == stack_nd) memcpy(nl, stack_nd, sizeof(stack_nd));
                        nd_list = nl;
                        nd_cap  = ncap;
                    }
                }
                if (nd_cnt < nd_cap) {
                    nd_list[nd_cnt++] = iui_node_from_idx(ctx, nidx);
                }
            }
            nidx = next;
        }
        for (uint32_t i = 0u; i < nd_cnt; i++) {
            if (iui_node_is_alive(ctx, nd_list[i])) {
                iui_node_destroy(ctx, nd_list[i]);
            }
        }
        if (nd_list != stack_nd) iui_mem_free(&ctx->alloc, nd_list);
    }

    /* 5. Run on_cleanup callbacks in LIFO order */
    uint32_t cl = s->first_cleanup[sidx];
    s->first_cleanup[sidx] = IUI_INVALID_IDX;
    while (cl != IUI_INVALID_IDX) {
        uint32_t next = ctx->cleanups[cl].next;
        iui_cleanup_fn fn = ctx->cleanups[cl].fn;
        void          *ud = ctx->cleanups[cl].ud;
        ctx->cleanups[cl].fn = NULL;
        ctx->cleanups[cl].ud = NULL;
        if (ctx->cleanup_free_count >= ctx->cleanup_free_cap) {
            uint32_t ncap = ctx->cleanup_free_cap ? ctx->cleanup_free_cap * 2u : 32u;
            uint32_t *nf = (uint32_t *)iui_mem_realloc(&ctx->alloc, ctx->cleanup_free,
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
    s->first_sig[sidx] = IUI_INVALID_IDX;
    while (sig != IUI_INVALID_IDX) {
        uint32_t next = ctx->sigs.scope_next[sig];
        iui_sig_destroy_idx(ctx, sig);
        sig = next;
    }

    /* 7. Release scoped context KV records */
    uint32_t kv = s->first_kv[sidx];
    s->first_kv[sidx] = IUI_INVALID_IDX;
    while (kv != IUI_INVALID_IDX) {
        uint32_t next = ctx->kvs[kv].next;
        if (ctx->kv_free_count >= ctx->kv_free_cap) {
            uint32_t ncap = ctx->kv_free_cap ? ctx->kv_free_cap * 2u : 32u;
            uint32_t *nf = (uint32_t *)iui_mem_realloc(&ctx->alloc, ctx->kv_free,
                                                       (size_t)ncap * sizeof(uint32_t));
            if (nf) { ctx->kv_free = nf; ctx->kv_free_cap = ncap; }
        }
        if (ctx->kv_free_count < ctx->kv_free_cap) ctx->kv_free[ctx->kv_free_count++] = kv;
        kv = next;
    }

    /* Return scope slot to freelist */
    s->parent[sidx]   = IUI_INVALID_IDX;
    s->prev_sib[sidx] = IUI_INVALID_IDX;
    s->next_sib[sidx] = IUI_INVALID_IDX;
    if (s->free_count >= s->free_cap) {
        uint32_t ncap = s->free_cap ? s->free_cap * 2u : 32u;
        uint32_t *nf = (uint32_t *)iui_mem_realloc(&ctx->alloc, s->free_stack,
                                                   (size_t)ncap * sizeof(uint32_t));
        if (nf) { s->free_stack = nf; s->free_cap = ncap; }
    }
    if (s->free_count < s->free_cap) s->free_stack[s->free_count++] = sidx;

    /* Flush any surviving outer effects triggered by cleanup callbacks */
    iui_batch_end(ctx);
}

/* ==================== Push-Pull Glitch-Free Reactive Propagation ==================== */


static void iui_track_read(iui_ctx_t *ctx, uint32_t sig_idx) {
    if (ctx->untrack_depth > 0u || ctx->obs_stack_len == 0u) return;
    uint32_t obs = ctx->obs_stack[ctx->obs_stack_len - 1u];
    iui_sig_t sig_h = { iui_handle_make(sig_idx, ctx->sigs.generation[sig_idx]) };
    uint64_t ver = ctx->sigs.version[sig_idx];
    uint32_t src_depth = ctx->sigs.depth[sig_idx];

    if (obs & IUI_OBS_EFFECT) {
        uint32_t eidx = obs & ~IUI_OBS_EFFECT;
        if (!ctx->effs.alive[eidx]) return;
        iui_dep_vec_push(&ctx->alloc, &ctx->effs.deps[eidx], sig_h, ver);
        iui_u32_vec_push(&ctx->alloc, &ctx->sigs.subs[sig_idx], obs);
        if (src_depth + 1u > ctx->effs.depth[eidx]) ctx->effs.depth[eidx] = src_depth + 1u;
    } else {
        uint32_t midx = obs;
        if (midx == sig_idx || !ctx->sigs.alive[midx]) return;
        iui_dep_vec_push(&ctx->alloc, &ctx->sigs.deps[midx], sig_h, ver);
        iui_u32_vec_push(&ctx->alloc, &ctx->sigs.subs[sig_idx], midx);
        if (src_depth + 1u > ctx->sigs.depth[midx]) ctx->sigs.depth[midx] = src_depth + 1u;
    }
}

static void iui_mark_downstream(iui_ctx_t *ctx, uint32_t sig_idx, uint8_t target_state) {
    iui_u32_vec_t *subs = &ctx->sigs.subs[sig_idx];
    for (uint32_t i = 0; i < subs->count; i++) {
        uint32_t obs = subs->data[i];
        if (obs & IUI_OBS_EFFECT) {
            uint32_t eidx = obs & ~IUI_OBS_EFFECT;
            if (!ctx->effs.alive[eidx]) continue;
            if (ctx->effs.state[eidx] < target_state) ctx->effs.state[eidx] = target_state;
            iui_enqueue_effect(ctx, eidx);
        } else {
            uint32_t midx = obs;
            if (!ctx->sigs.alive[midx]) continue;
            if (ctx->sigs.state[midx] < target_state) {
                ctx->sigs.state[midx] = target_state;
                /* Transitive subscribers become CHECK so equality short-circuiting works */
                iui_mark_downstream(ctx, midx, IUI_REACT_CHECK);
            }
        }
    }
}

static void iui_sig_changed(iui_ctx_t *ctx, uint32_t idx) {
    ctx->sigs.version[idx]++;
    if (ctx->trace_enabled) {
        iui_trace_record(ctx, IUI_TRACE_SIGNAL_WRITE,
                         iui_handle_make(idx, ctx->sigs.generation[idx]),
                         (uint32_t)ctx->sigs.kind[idx],
                         ctx->sigs.subs[idx].count,
                         ctx->sigs.version[idx]);
    }
    iui_mark_downstream(ctx, idx, IUI_REACT_DIRTY);
    if (ctx->batch_depth == 0u && !ctx->flushing) {
        iui_reactive_flush(ctx);
    }
}

static void iui_memo_recompute(iui_ctx_t *ctx, uint32_t idx) {
    iui_sigs_soa_t *g = &ctx->sigs;
    if (g->state[idx] == IUI_REACT_COMPUTING) return; /* break cyclic memo evaluation safely */
    g->state[idx] = IUI_REACT_COMPUTING;
    iui_sig_clear_deps(ctx, idx);
    g->depth[idx] = 1u;

    if (!iui_obs_push(ctx, idx)) {
        g->state[idx] = IUI_REACT_CLEAN;
        return;
    }
    uint32_t saved_untrack = ctx->untrack_depth;
    ctx->untrack_depth = 0u;
    bool changed = false;
    void *ud = g->memo_ud[idx];

    switch (g->kind[idx]) {
        case IUI_VAL_BOOL: {
            bool nv = g->memo_fn[idx].fn_bool ? g->memo_fn[idx].fn_bool(ctx, ud) : false;
            if ((g->val_bool[idx] != 0u) != nv || g->version[idx] == 0u) {
                g->val_bool[idx] = nv ? 1u : 0u;
                changed = true;
            }
            break;
        }
        case IUI_VAL_I32: {
            int32_t nv = g->memo_fn[idx].fn_i32 ? g->memo_fn[idx].fn_i32(ctx, ud) : 0;
            if (g->val_i32[idx] != nv || g->version[idx] == 0u) {
                g->val_i32[idx] = nv;
                changed = true;
            }
            break;
        }
        case IUI_VAL_F32: {
            float nv = g->memo_fn[idx].fn_f32 ? g->memo_fn[idx].fn_f32(ctx, ud) : 0.0f;
            if (fabsf(g->val_f32[idx] - nv) > 1e-6f || g->version[idx] == 0u) {
                g->val_f32[idx] = nv;
                changed = true;
            }
            break;
        }
        case IUI_VAL_RGBA: {
            iui_rgba_t nv = g->memo_fn[idx].fn_rgba
                          ? g->memo_fn[idx].fn_rgba(ctx, ud) : iui_rgba(0, 0, 0, 0);
            if (!iui_rgba_eq(g->val_rgba[idx], nv) || g->version[idx] == 0u) {
                g->val_rgba[idx] = nv;
                changed = true;
            }
            break;
        }
        case IUI_VAL_STR: {
            iui_str_buf_t tmp;
            iui_str_buf_init(&tmp, ctx->alloc);
            if (g->memo_fn[idx].fn_str) g->memo_fn[idx].fn_str(ctx, &tmp, ud);
            const char *ns = iui_str_buf_cstr(&tmp);
            const char *os = iui_str_buf_cstr(&g->val_str[idx]);
            if (strcmp(ns, os) != 0 || g->version[idx] == 0u) {
                iui_str_buf_set(&g->val_str[idx], ns, tmp.len);
                changed = true;
            }
            iui_str_buf_free(&tmp);
            break;
        }
        case IUI_VAL_PTR: {
            void *nv = g->memo_fn[idx].fn_ptr ? g->memo_fn[idx].fn_ptr(ctx, ud) : NULL;
            if (g->val_ptr[idx] != nv || g->version[idx] == 0u) {
                g->val_ptr[idx] = nv;
                changed = true;
            }
            break;
        }
    }
    ctx->untrack_depth = saved_untrack;
    iui_obs_pop(ctx);

    g->state[idx] = IUI_REACT_CLEAN;
    if (changed) g->version[idx]++;
}

void iui_memo_ensure_fresh(iui_ctx_t *ctx, uint32_t idx) {
    iui_sigs_soa_t *g = &ctx->sigs;
    if (!g->alive[idx] || !g->is_memo[idx] ||
        g->state[idx] == IUI_REACT_CLEAN || g->state[idx] == IUI_REACT_COMPUTING) {
        return;
    }

    if (g->state[idx] == IUI_REACT_CHECK) {
        g->state[idx] = IUI_REACT_COMPUTING;
        bool any_changed = false;
        for (uint32_t i = 0; i < g->deps[idx].count; i++) {
            iui_dep_edge_t edge = g->deps[idx].data[i];
            uint32_t dep_idx = 0u;
            if (!iui_sig_resolve(ctx, edge.sig, &dep_idx)) {
                any_changed = true;
                break;
            }
            if (g->is_memo[dep_idx] && g->state[dep_idx] != IUI_REACT_CLEAN &&
                g->state[dep_idx] != IUI_REACT_COMPUTING) {
                iui_memo_ensure_fresh(ctx, dep_idx);
            }
            if (g->version[dep_idx] != edge.seen_ver) {
                any_changed = true;
                break;
            }
        }
        if (!any_changed) {
            g->state[idx] = IUI_REACT_CLEAN;
            return;
        }
        g->state[idx] = IUI_REACT_DIRTY;
    }

    if (g->state[idx] == IUI_REACT_DIRTY) {
        iui_memo_recompute(ctx, idx);
    }
}

static void iui_eff_run_idx(iui_ctx_t *ctx, uint32_t eidx) {
    iui_effs_soa_t *e = &ctx->effs;
    if (!e->alive[eidx]) return;

    if (e->state[eidx] == IUI_REACT_CHECK) {
        bool any_changed = false;
        for (uint32_t i = 0; i < e->deps[eidx].count; i++) {
            iui_dep_edge_t edge = e->deps[eidx].data[i];
            uint32_t dep_idx = 0u;
            if (!iui_sig_resolve(ctx, edge.sig, &dep_idx)) {
                any_changed = true;
                break;
            }
            if (ctx->sigs.is_memo[dep_idx] && ctx->sigs.state[dep_idx] != IUI_REACT_CLEAN) {
                iui_memo_ensure_fresh(ctx, dep_idx);
            }
            if (ctx->sigs.version[dep_idx] != edge.seen_ver) {
                any_changed = true;
                break;
            }
        }
        if (!any_changed) {
            e->state[eidx] = IUI_REACT_CLEAN;
            return;
        }
    }

    /* Dispose previous execution's inner scope before re-running effect */
    if (!iui_scope_is_null(e->inner_scope[eidx])) {
        iui_scope_t old_inner = e->inner_scope[eidx];
        e->inner_scope[eidx] = IUI_SCOPE_NULL;
        iui_scope_dispose(ctx, old_inner);
    }
    if (!e->alive[eidx]) return;

    iui_scope_t owner_h = IUI_SCOPE_NULL;
    if (e->owner_scope[eidx] != IUI_INVALID_IDX && ctx->scopes.alive[e->owner_scope[eidx]]) {
        owner_h.raw = iui_handle_make(e->owner_scope[eidx], ctx->scopes.generation[e->owner_scope[eidx]]);
    }
    iui_scope_t inner = iui_scope_create(ctx, owner_h);
    e->inner_scope[eidx] = inner;

    iui_eff_clear_deps(ctx, eidx);
    e->state[eidx] = IUI_REACT_CLEAN;
    e->depth[eidx] = 1u;

    iui_scope_push(ctx, inner);
    if (iui_obs_push(ctx, IUI_OBS_EFFECT | eidx)) {
        uint32_t saved_untrack = ctx->untrack_depth;
        ctx->untrack_depth = 0u;
        if (e->fn[eidx]) e->fn[eidx](ctx, e->ud[eidx]);
        ctx->untrack_depth = saved_untrack;
        iui_obs_pop(ctx);
    }
    iui_scope_pop(ctx);
}

void iui_reactive_flush(iui_ctx_t *ctx) {
    if (!ctx || ctx->batch_depth > 0u || ctx->flushing) return;
    ctx->flushing = true;

    uint64_t guard = 0u;
    uint64_t max_steps = (uint64_t)ctx->effs.alive_count * 8u + 4096u;
    while (ctx->pending_effs_len > 0u) {
        uint64_t dyn_cap = (uint64_t)ctx->effs.alive_count * 8u + 4096u;
        if (dyn_cap > max_steps) max_steps = dyn_cap;
        if (guard >= max_steps) {
            /* Infinite reactive cycle detected: clear remaining queued flags so nothing wedges */
            for (uint32_t i = 0u; i < ctx->pending_effs_len; i++) {
                uint32_t rem_idx = ctx->pending_effs[i];
                if (rem_idx < ctx->effs.count) ctx->effs.queued[rem_idx] = 0u;
            }
            ctx->pending_effs_len = 0u;
            break;
        }
        guard++;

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

        if (ctx->effs.alive[eidx] && ctx->effs.state[eidx] != IUI_REACT_CLEAN) {
            iui_eff_run_idx(ctx, eidx);
        }
    }

    ctx->flushing = false;
}

void iui_batch_begin(iui_ctx_t *ctx) {
    if (ctx) ctx->batch_depth++;
}

void iui_batch_end(iui_ctx_t *ctx) {
    if (!ctx || ctx->batch_depth == 0u) return;
    ctx->batch_depth--;
    if (ctx->batch_depth == 0u) iui_reactive_flush(ctx);
}

void iui_untrack_begin(iui_ctx_t *ctx) {
    if (ctx) ctx->untrack_depth++;
}

void iui_untrack_end(iui_ctx_t *ctx) {
    if (ctx && ctx->untrack_depth > 0u) ctx->untrack_depth--;
}

void iui_untrack_call(iui_ctx_t *ctx, iui_effect_fn fn, void *ud) {
    if (!ctx || !fn) return;
    iui_untrack_begin(ctx);
    fn(ctx, ud);
    iui_untrack_end(ctx);
}

/* ==================== Signal & Memo Constructors ==================== */

static iui_sig_t iui_sig_alloc_slot(iui_ctx_t *ctx, iui_val_kind_t kind, bool is_memo, uint32_t *out_idx) {
    if (!ctx) return IUI_SIG_NULL;
    iui_sigs_soa_t *g = &ctx->sigs;
    uint32_t idx;
    if (g->free_count > 0u) {
        idx = g->free_stack[--g->free_count];
    } else {
        if (!iui_sigs_grow(ctx, g->count + 1u)) return IUI_SIG_NULL;
        idx = g->count++;
    }

    g->alive[idx]       = 1u;
    g->kind[idx]        = kind;
    g->is_memo[idx]     = is_memo ? 1u : 0u;
    g->state[idx]       = is_memo ? IUI_REACT_DIRTY : IUI_REACT_CLEAN;
    g->version[idx]     = is_memo ? 0u : 1u;
    g->depth[idx]       = 0u;
    g->val_bool[idx]    = 0u;
    g->val_i32[idx]     = 0;
    g->val_f32[idx]     = 0.0f;
    g->val_rgba[idx]    = iui_rgba(0, 0, 0, 0);
    g->val_ptr[idx]     = NULL;
    g->subs[idx].count  = 0u;
    g->deps[idx].count  = 0u;
    if (kind == IUI_VAL_STR && !g->val_str[idx].alloc.realloc_fn) {
        iui_str_buf_init(&g->val_str[idx], ctx->alloc);
    } else {
        iui_str_buf_clear(&g->val_str[idx]);
    }

    uint32_t sidx = IUI_INVALID_IDX;
    if (iui_scope_resolve(ctx, iui_scope_current(ctx), &sidx)) {
        g->owner_scope[idx] = sidx;
        g->scope_next[idx]  = ctx->scopes.first_sig[sidx];
        ctx->scopes.first_sig[sidx] = idx;
    } else {
        g->owner_scope[idx] = IUI_INVALID_IDX;
        g->scope_next[idx]  = IUI_INVALID_IDX;
    }

    g->alive_count++;
    if (out_idx) *out_idx = idx;
    iui_sig_t h = { iui_handle_make(idx, g->generation[idx]) };
    return h;
}

iui_sig_t iui_sig_bool(iui_ctx_t *ctx, bool initial) {
    uint32_t idx = 0u;
    iui_sig_t h = iui_sig_alloc_slot(ctx, IUI_VAL_BOOL, false, &idx);
    if (!iui_sig_is_null(h)) ctx->sigs.val_bool[idx] = initial ? 1u : 0u;
    return h;
}

iui_sig_t iui_sig_i32(iui_ctx_t *ctx, int32_t initial) {
    uint32_t idx = 0u;
    iui_sig_t h = iui_sig_alloc_slot(ctx, IUI_VAL_I32, false, &idx);
    if (!iui_sig_is_null(h)) ctx->sigs.val_i32[idx] = initial;
    return h;
}

iui_sig_t iui_sig_f32(iui_ctx_t *ctx, float initial) {
    uint32_t idx = 0u;
    iui_sig_t h = iui_sig_alloc_slot(ctx, IUI_VAL_F32, false, &idx);
    if (!iui_sig_is_null(h)) ctx->sigs.val_f32[idx] = initial;
    return h;
}

iui_sig_t iui_sig_rgba(iui_ctx_t *ctx, iui_rgba_t initial) {
    uint32_t idx = 0u;
    iui_sig_t h = iui_sig_alloc_slot(ctx, IUI_VAL_RGBA, false, &idx);
    if (!iui_sig_is_null(h)) ctx->sigs.val_rgba[idx] = initial;
    return h;
}

iui_sig_t iui_sig_str(iui_ctx_t *ctx, const char *initial) {
    uint32_t idx = 0u;
    iui_sig_t h = iui_sig_alloc_slot(ctx, IUI_VAL_STR, false, &idx);
    if (!iui_sig_is_null(h)) iui_str_buf_set_cstr(&ctx->sigs.val_str[idx], initial ? initial : "");
    return h;
}

iui_sig_t iui_sig_ptr(iui_ctx_t *ctx, void *initial) {
    uint32_t idx = 0u;
    iui_sig_t h = iui_sig_alloc_slot(ctx, IUI_VAL_PTR, false, &idx);
    if (!iui_sig_is_null(h)) ctx->sigs.val_ptr[idx] = initial;
    return h;
}

bool iui_sig_is_alive(const iui_ctx_t *ctx, iui_sig_t sig) {
    return iui_sig_resolve(ctx, sig, NULL);
}

uint32_t iui_sig_alive_count(const iui_ctx_t *ctx) {
    return ctx ? ctx->sigs.alive_count : 0u;
}

/* ==================== Memos ==================== */

iui_sig_t iui_memo_bool(iui_ctx_t *ctx, iui_memo_bool_fn fn, void *ud) {
    uint32_t idx = 0u;
    iui_sig_t h = iui_sig_alloc_slot(ctx, IUI_VAL_BOOL, true, &idx);
    if (!iui_sig_is_null(h)) {
        ctx->sigs.memo_fn[idx].fn_bool = fn;
        ctx->sigs.memo_ud[idx]         = ud;
    }
    return h;
}

iui_sig_t iui_memo_i32(iui_ctx_t *ctx, iui_memo_i32_fn fn, void *ud) {
    uint32_t idx = 0u;
    iui_sig_t h = iui_sig_alloc_slot(ctx, IUI_VAL_I32, true, &idx);
    if (!iui_sig_is_null(h)) {
        ctx->sigs.memo_fn[idx].fn_i32 = fn;
        ctx->sigs.memo_ud[idx]        = ud;
    }
    return h;
}

iui_sig_t iui_memo_f32(iui_ctx_t *ctx, iui_memo_f32_fn fn, void *ud) {
    uint32_t idx = 0u;
    iui_sig_t h = iui_sig_alloc_slot(ctx, IUI_VAL_F32, true, &idx);
    if (!iui_sig_is_null(h)) {
        ctx->sigs.memo_fn[idx].fn_f32 = fn;
        ctx->sigs.memo_ud[idx]        = ud;
    }
    return h;
}

iui_sig_t iui_memo_rgba(iui_ctx_t *ctx, iui_memo_rgba_fn fn, void *ud) {
    uint32_t idx = 0u;
    iui_sig_t h = iui_sig_alloc_slot(ctx, IUI_VAL_RGBA, true, &idx);
    if (!iui_sig_is_null(h)) {
        ctx->sigs.memo_fn[idx].fn_rgba = fn;
        ctx->sigs.memo_ud[idx]         = ud;
    }
    return h;
}

iui_sig_t iui_memo_str(iui_ctx_t *ctx, iui_memo_str_fn fn, void *ud) {
    uint32_t idx = 0u;
    iui_sig_t h = iui_sig_alloc_slot(ctx, IUI_VAL_STR, true, &idx);
    if (!iui_sig_is_null(h)) {
        ctx->sigs.memo_fn[idx].fn_str = fn;
        ctx->sigs.memo_ud[idx]        = ud;
    }
    return h;
}

iui_sig_t iui_memo_ptr(iui_ctx_t *ctx, iui_memo_ptr_fn fn, void *ud) {
    uint32_t idx = 0u;
    iui_sig_t h = iui_sig_alloc_slot(ctx, IUI_VAL_PTR, true, &idx);
    if (!iui_sig_is_null(h)) {
        ctx->sigs.memo_fn[idx].fn_ptr = fn;
        ctx->sigs.memo_ud[idx]        = ud;
    }
    return h;
}

/* ==================== Getters & Setters ==================== */

bool iui_sig_get_bool(iui_ctx_t *ctx, iui_sig_t sig) {
    uint32_t idx = 0u;
    if (!iui_sig_resolve(ctx, sig, &idx)) return false;
    if (ctx->sigs.is_memo[idx]) iui_memo_ensure_fresh(ctx, idx);
    iui_track_read(ctx, idx);
    return ctx->sigs.val_bool[idx] != 0u;
}

int32_t iui_sig_get_i32(iui_ctx_t *ctx, iui_sig_t sig) {
    uint32_t idx = 0u;
    if (!iui_sig_resolve(ctx, sig, &idx)) return 0;
    if (ctx->sigs.is_memo[idx]) iui_memo_ensure_fresh(ctx, idx);
    iui_track_read(ctx, idx);
    return ctx->sigs.val_i32[idx];
}

float iui_sig_get_f32(iui_ctx_t *ctx, iui_sig_t sig) {
    uint32_t idx = 0u;
    if (!iui_sig_resolve(ctx, sig, &idx)) return 0.0f;
    if (ctx->sigs.is_memo[idx]) iui_memo_ensure_fresh(ctx, idx);
    iui_track_read(ctx, idx);
    return ctx->sigs.val_f32[idx];
}

iui_rgba_t iui_sig_get_rgba(iui_ctx_t *ctx, iui_sig_t sig) {
    uint32_t idx = 0u;
    if (!iui_sig_resolve(ctx, sig, &idx)) return iui_rgba(0, 0, 0, 0);
    if (ctx->sigs.is_memo[idx]) iui_memo_ensure_fresh(ctx, idx);
    iui_track_read(ctx, idx);
    return ctx->sigs.val_rgba[idx];
}

const char *iui_sig_get_str(iui_ctx_t *ctx, iui_sig_t sig) {
    uint32_t idx = 0u;
    if (!iui_sig_resolve(ctx, sig, &idx)) return "";
    if (ctx->sigs.is_memo[idx]) iui_memo_ensure_fresh(ctx, idx);
    iui_track_read(ctx, idx);
    return iui_str_buf_cstr(&ctx->sigs.val_str[idx]);
}

void *iui_sig_get_ptr(iui_ctx_t *ctx, iui_sig_t sig) {
    uint32_t idx = 0u;
    if (!iui_sig_resolve(ctx, sig, &idx)) return NULL;
    if (ctx->sigs.is_memo[idx]) iui_memo_ensure_fresh(ctx, idx);
    iui_track_read(ctx, idx);
    return ctx->sigs.val_ptr[idx];
}

bool iui_sig_set_bool(iui_ctx_t *ctx, iui_sig_t sig, bool v) {
    uint32_t idx = 0u;
    if (!iui_sig_resolve(ctx, sig, &idx) || ctx->sigs.is_memo[idx]) return false;
    if ((ctx->sigs.val_bool[idx] != 0u) == v) return false;
    ctx->sigs.val_bool[idx] = v ? 1u : 0u;
    iui_sig_changed(ctx, idx);
    return true;
}

bool iui_sig_set_i32(iui_ctx_t *ctx, iui_sig_t sig, int32_t v) {
    uint32_t idx = 0u;
    if (!iui_sig_resolve(ctx, sig, &idx) || ctx->sigs.is_memo[idx]) return false;
    if (ctx->sigs.val_i32[idx] == v) return false;
    ctx->sigs.val_i32[idx] = v;
    iui_sig_changed(ctx, idx);
    return true;
}

bool iui_sig_set_f32(iui_ctx_t *ctx, iui_sig_t sig, float v) {
    uint32_t idx = 0u;
    if (!iui_sig_resolve(ctx, sig, &idx) || ctx->sigs.is_memo[idx]) return false;
    if (fabsf(ctx->sigs.val_f32[idx] - v) <= 1e-6f) return false;
    ctx->sigs.val_f32[idx] = v;
    iui_sig_changed(ctx, idx);
    return true;
}

bool iui_sig_set_rgba(iui_ctx_t *ctx, iui_sig_t sig, iui_rgba_t v) {
    uint32_t idx = 0u;
    if (!iui_sig_resolve(ctx, sig, &idx) || ctx->sigs.is_memo[idx]) return false;
    if (iui_rgba_eq(ctx->sigs.val_rgba[idx], v)) return false;
    ctx->sigs.val_rgba[idx] = v;
    iui_sig_changed(ctx, idx);
    return true;
}

bool iui_sig_set_str(iui_ctx_t *ctx, iui_sig_t sig, const char *v) {
    uint32_t idx = 0u;
    if (!iui_sig_resolve(ctx, sig, &idx) || ctx->sigs.is_memo[idx]) return false;
    const char *nv = v ? v : "";
    if (strcmp(iui_str_buf_cstr(&ctx->sigs.val_str[idx]), nv) == 0) return false;
    iui_str_buf_set_cstr(&ctx->sigs.val_str[idx], nv);
    iui_sig_changed(ctx, idx);
    return true;
}

bool iui_sig_set_ptr(iui_ctx_t *ctx, iui_sig_t sig, void *v) {
    uint32_t idx = 0u;
    if (!iui_sig_resolve(ctx, sig, &idx) || ctx->sigs.is_memo[idx]) return false;
    if (ctx->sigs.val_ptr[idx] == v) return false;
    ctx->sigs.val_ptr[idx] = v;
    iui_sig_changed(ctx, idx);
    return true;
}

void iui_sig_notify(iui_ctx_t *ctx, iui_sig_t sig) {
    uint32_t idx = 0u;
    if (!iui_sig_resolve(ctx, sig, &idx) || ctx->sigs.is_memo[idx]) return;
    iui_sig_changed(ctx, idx);
}

/* ==================== Effects ==================== */

iui_effect_t iui_effect_create(iui_ctx_t *ctx, iui_effect_fn fn, void *ud) {
    if (!ctx || !fn) return IUI_EFFECT_NULL;
    iui_effs_soa_t *e = &ctx->effs;
    uint32_t idx;
    if (e->free_count > 0u) {
        idx = e->free_stack[--e->free_count];
    } else {
        if (!iui_effs_grow(ctx, e->count + 1u)) return IUI_EFFECT_NULL;
        idx = e->count++;
    }

    e->alive[idx]       = 1u;
    e->state[idx]       = IUI_REACT_DIRTY;
    e->queued[idx]      = 0u;
    e->depth[idx]       = 1u;
    e->fn[idx]          = fn;
    e->ud[idx]          = ud;
    e->inner_scope[idx] = IUI_SCOPE_NULL;
    e->deps[idx].count  = 0u;

    uint32_t sidx = IUI_INVALID_IDX;
    if (iui_scope_resolve(ctx, iui_scope_current(ctx), &sidx)) {
        e->owner_scope[idx] = sidx;
        e->scope_next[idx]  = ctx->scopes.first_eff[sidx];
        ctx->scopes.first_eff[sidx] = idx;
    } else {
        e->owner_scope[idx] = IUI_INVALID_IDX;
        e->scope_next[idx]  = IUI_INVALID_IDX;
    }
    e->alive_count++;

    iui_effect_t handle = { iui_handle_make(idx, e->generation[idx]) };
    iui_eff_run_idx(ctx, idx);
    return handle;
}

void iui_effect_dispose(iui_ctx_t *ctx, iui_effect_t eff) {
    uint32_t idx = 0u;
    if (!iui_eff_resolve(ctx, eff, &idx)) return;
    uint32_t sidx = ctx->effs.owner_scope[idx];
    if (sidx != IUI_INVALID_IDX && ctx->scopes.alive[sidx]) {
        uint32_t *pp = &ctx->scopes.first_eff[sidx];
        while (*pp != IUI_INVALID_IDX) {
            if (*pp == idx) { *pp = ctx->effs.scope_next[idx]; break; }
            pp = &ctx->effs.scope_next[*pp];
        }
    }
    iui_eff_destroy_idx(ctx, idx);
}

bool iui_effect_is_alive(const iui_ctx_t *ctx, iui_effect_t eff) {
    return iui_eff_resolve(ctx, eff, NULL);
}

uint32_t iui_effect_alive_count(const iui_ctx_t *ctx) {
    return ctx ? ctx->effs.alive_count : 0u;
}

/* ==================== Direct Node Property Bindings ==================== */

typedef enum {
    IUI_BIND_TEXT = 0,
    IUI_BIND_BG_COLOR,
    IUI_BIND_FG_COLOR,
    IUI_BIND_OPACITY,
    IUI_BIND_TX,
    IUI_BIND_TY,
    IUI_BIND_SCALE,
    IUI_BIND_ROT,
    IUI_BIND_W_REM,
    IUI_BIND_H_REM,
    IUI_BIND_VISIBLE
} iui_bind_kind_t;

typedef struct {
    iui_alloc_t     alloc;
    iui_node_t      node;
    iui_sig_t       sig;
    iui_bind_kind_t kind;
    iui_display_t   saved_display;
} iui_prop_bind_t;

static void iui_prop_bind_free(void *ud) {
    iui_prop_bind_t *b = (iui_prop_bind_t *)ud;
    if (!b) return;
    iui_alloc_t a = b->alloc;
    iui_mem_free(&a, b);
}

static void iui_prop_bind_run(iui_ctx_t *ctx, void *ud) {
    iui_prop_bind_t *b = (iui_prop_bind_t *)ud;
    uint32_t nidx = 0u;
    if (!iui_node_resolve(ctx, b->node, &nidx)) return;

    switch (b->kind) {
        case IUI_BIND_TEXT:
            iui_node_set_text(ctx, b->node, iui_sig_get_str(ctx, b->sig));
            break;
        case IUI_BIND_BG_COLOR:
            iui_node_set_bg_color(ctx, b->node, iui_sig_get_rgba(ctx, b->sig));
            break;
        case IUI_BIND_FG_COLOR:
            iui_node_set_fg_color(ctx, b->node, iui_sig_get_rgba(ctx, b->sig));
            break;
        case IUI_BIND_OPACITY:
            iui_node_set_opacity(ctx, b->node, iui_sig_get_f32(ctx, b->sig));
            break;
        case IUI_BIND_TX: {
            const iui_style_ext_t *ext = iui_node_style_ext_ro(ctx, nidx);
            iui_affine2d_t tf = ext ? ext->transform : iui_affine_identity();
            tf.tx = iui_sig_get_f32(ctx, b->sig);
            iui_node_set_transform(ctx, b->node, tf);
            break;
        }
        case IUI_BIND_TY: {
            const iui_style_ext_t *ext = iui_node_style_ext_ro(ctx, nidx);
            iui_affine2d_t tf = ext ? ext->transform : iui_affine_identity();
            tf.ty = iui_sig_get_f32(ctx, b->sig);
            iui_node_set_transform(ctx, b->node, tf);
            break;
        }
        case IUI_BIND_SCALE: {
            const iui_style_ext_t *ext = iui_node_style_ext_ro(ctx, nidx);
            iui_affine2d_t tf = ext ? ext->transform : iui_affine_identity();
            float s = iui_sig_get_f32(ctx, b->sig);
            tf.sx = s; tf.sy = s;
            iui_node_set_transform(ctx, b->node, tf);
            break;
        }
        case IUI_BIND_ROT: {
            const iui_style_ext_t *ext = iui_node_style_ext_ro(ctx, nidx);
            iui_affine2d_t tf = ext ? ext->transform : iui_affine_identity();
            tf.rot_rad = iui_sig_get_f32(ctx, b->sig);
            iui_node_set_transform(ctx, b->node, tf);
            break;
        }
        case IUI_BIND_W_REM:
            iui_lh_set_w(&ctx->nodes.layout_hot[nidx], iui_rem(iui_sig_get_f32(ctx, b->sig)));
            iui_node_mark_dirty(ctx, b->node, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
            break;
        case IUI_BIND_H_REM:
            iui_lh_set_h(&ctx->nodes.layout_hot[nidx], iui_rem(iui_sig_get_f32(ctx, b->sig)));
            iui_node_mark_dirty(ctx, b->node, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
            break;
        case IUI_BIND_VISIBLE: {
            bool vis = iui_sig_get_bool(ctx, b->sig);
            iui_node_set_display(ctx, b->node, vis ? b->saved_display : IUI_DISPLAY_NONE);
            break;
        }
    }
}

static iui_effect_t iui_bind_create(iui_ctx_t *ctx, iui_node_t node, iui_sig_t sig, iui_bind_kind_t kind) {
    uint32_t nidx = 0u;
    if (!ctx || !iui_node_resolve(ctx, node, &nidx) || !iui_sig_is_alive(ctx, sig)) return IUI_EFFECT_NULL;
    iui_prop_bind_t *b = (iui_prop_bind_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_prop_bind_t));
    if (!b) return IUI_EFFECT_NULL;
    b->alloc         = ctx->alloc;
    b->node          = node;
    b->sig           = sig;
    b->kind          = kind;
    b->saved_display = (iui_display_t)ctx->nodes.layout_hot[nidx].display;
    if (b->saved_display == IUI_DISPLAY_NONE) b->saved_display = IUI_DISPLAY_FLEX;
    iui_on_cleanup(ctx, iui_prop_bind_free, b);
    return iui_effect_create(ctx, iui_prop_bind_run, b);
}

iui_effect_t iui_bind_text(iui_ctx_t *ctx, iui_node_t node, iui_sig_t sig)        { return iui_bind_create(ctx, node, sig, IUI_BIND_TEXT); }
iui_effect_t iui_bind_bg_color(iui_ctx_t *ctx, iui_node_t node, iui_sig_t sig)    { return iui_bind_create(ctx, node, sig, IUI_BIND_BG_COLOR); }
iui_effect_t iui_bind_fg_color(iui_ctx_t *ctx, iui_node_t node, iui_sig_t sig)    { return iui_bind_create(ctx, node, sig, IUI_BIND_FG_COLOR); }
iui_effect_t iui_bind_opacity(iui_ctx_t *ctx, iui_node_t node, iui_sig_t sig)     { return iui_bind_create(ctx, node, sig, IUI_BIND_OPACITY); }
iui_effect_t iui_bind_translate_x(iui_ctx_t *ctx, iui_node_t node, iui_sig_t sig) { return iui_bind_create(ctx, node, sig, IUI_BIND_TX); }
iui_effect_t iui_bind_translate_y(iui_ctx_t *ctx, iui_node_t node, iui_sig_t sig) { return iui_bind_create(ctx, node, sig, IUI_BIND_TY); }
iui_effect_t iui_bind_scale(iui_ctx_t *ctx, iui_node_t node, iui_sig_t sig)       { return iui_bind_create(ctx, node, sig, IUI_BIND_SCALE); }
iui_effect_t iui_bind_rotate(iui_ctx_t *ctx, iui_node_t node, iui_sig_t sig)      { return iui_bind_create(ctx, node, sig, IUI_BIND_ROT); }
iui_effect_t iui_bind_width_rem(iui_ctx_t *ctx, iui_node_t node, iui_sig_t sig)   { return iui_bind_create(ctx, node, sig, IUI_BIND_W_REM); }
iui_effect_t iui_bind_height_rem(iui_ctx_t *ctx, iui_node_t node, iui_sig_t sig)  { return iui_bind_create(ctx, node, sig, IUI_BIND_H_REM); }
iui_effect_t iui_bind_visible(iui_ctx_t *ctx, iui_node_t node, iui_sig_t sig)     { return iui_bind_create(ctx, node, sig, IUI_BIND_VISIBLE); }

/* ==================== Solid-Style Control Flow: IUI_SHOW ==================== */

typedef struct {
    iui_alloc_t  alloc;
    iui_ctx_t   *ctx;
    iui_node_t   host;
    iui_sig_t    cond_sig;
    iui_mount_fn mount_then;
    iui_mount_fn mount_else;
    void        *ud;
    int8_t       active_branch; /* -1 = unmounted, 0 = else, 1 = then */
    iui_scope_t  branch_scope;
    iui_scope_t  owner_scope;
} iui_show_state_t;

static void iui_show_cleanup(void *ud) {
    iui_show_state_t *st = (iui_show_state_t *)ud;
    if (!st) return;
    if (!iui_scope_is_null(st->branch_scope)) {
        iui_scope_dispose(st->ctx, st->branch_scope);
    }
    iui_alloc_t a = st->alloc;
    iui_mem_free(&a, st);
}

static void iui_show_effect(iui_ctx_t *ctx, void *ud) {
    iui_show_state_t *st = (iui_show_state_t *)ud;
    bool cond = iui_sig_get_bool(ctx, st->cond_sig);
    int8_t want = cond ? 1 : 0;
    if (want == st->active_branch) return;

    iui_untrack_begin(ctx);
    if (!iui_scope_is_null(st->branch_scope)) {
        iui_scope_dispose(ctx, st->branch_scope);
        st->branch_scope = IUI_SCOPE_NULL;
    }
    iui_node_clear_children(ctx, st->host);

    st->active_branch = want;
    iui_mount_fn fn = cond ? st->mount_then : st->mount_else;
    if (fn) {
        st->branch_scope = iui_scope_create(ctx, st->owner_scope);
        iui_scope_push(ctx, st->branch_scope);
        fn(ctx, st->host, st->ud);
        iui_scope_pop(ctx);
    }
    iui_untrack_end(ctx);
}

iui_node_t iui_show(iui_ctx_t *ctx, iui_node_t parent, iui_sig_t cond_sig,
                    iui_mount_fn mount_then, iui_mount_fn mount_else, void *ud) {
    if (!ctx) return IUI_NODE_NULL;
    iui_node_t host = iui_node_create(ctx, IUI_NODE_BOX);
    if (iui_node_is_null(host)) return IUI_NODE_NULL;
    if (!iui_node_is_null(parent)) iui_node_append(ctx, parent, host);

    iui_show_state_t *st = (iui_show_state_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_show_state_t));
    if (!st) return host;
    st->alloc         = ctx->alloc;
    st->ctx           = ctx;
    st->host          = host;
    st->cond_sig      = cond_sig;
    st->mount_then    = mount_then;
    st->mount_else    = mount_else;
    st->ud            = ud;
    st->active_branch = -1;
    st->owner_scope   = iui_scope_current(ctx);

    iui_on_cleanup(ctx, iui_show_cleanup, st);
    iui_effect_create(ctx, iui_show_effect, st);
    return host;
}

/* ==================== Solid-Style Control Flow: IUI_REACTIVE_SLOT ==================== */

typedef struct {
    iui_ctx_t   *ctx;
    iui_node_t   host;
    iui_sig_t    dep_sig;
    iui_mount_fn mount_fn;
    void        *ud;
    iui_scope_t  child_scope;
    iui_scope_t  owner_scope;
} iui_slot_state_t;

static void iui_slot_cleanup(void *ud) {
    iui_slot_state_t *st = (iui_slot_state_t *)ud;
    if (!st) return;
    if (!iui_scope_is_null(st->child_scope)) {
        iui_scope_dispose(st->ctx, st->child_scope);
        st->child_scope = IUI_SCOPE_NULL;
    }
}

static void iui_sig_track_any(iui_ctx_t *ctx, iui_sig_t sig) {
    uint32_t idx = 0u;
    if (!iui_sig_resolve(ctx, sig, &idx)) return;
    switch (ctx->sigs.kind[idx]) {
        case IUI_VAL_BOOL: (void)iui_sig_get_bool(ctx, sig); break;
        case IUI_VAL_I32:  (void)iui_sig_get_i32(ctx, sig);  break;
        case IUI_VAL_F32:  (void)iui_sig_get_f32(ctx, sig);  break;
        case IUI_VAL_RGBA: (void)iui_sig_get_rgba(ctx, sig); break;
        case IUI_VAL_STR:  (void)iui_sig_get_str(ctx, sig);  break;
        case IUI_VAL_PTR:  (void)iui_sig_get_ptr(ctx, sig);  break;
    }
}

static void iui_slot_effect(iui_ctx_t *ctx, void *ud) {
    iui_slot_state_t *st = (iui_slot_state_t *)ud;
    iui_sig_track_any(ctx, st->dep_sig);

    iui_untrack_begin(ctx);
    if (!iui_scope_is_null(st->child_scope)) {
        iui_scope_dispose(ctx, st->child_scope);
        st->child_scope = IUI_SCOPE_NULL;
    }
    if (iui_node_is_alive(ctx, st->host)) {
        iui_node_clear_children(ctx, st->host);
        if (st->mount_fn) {
            st->child_scope = iui_scope_create(ctx, st->owner_scope);
            iui_scope_push(ctx, st->child_scope);
            st->mount_fn(ctx, st->host, st->ud);
            iui_scope_pop(ctx);
        }
    }
    iui_untrack_end(ctx);
}

iui_node_t iui_reactive_slot(iui_ctx_t *ctx, iui_node_t parent, iui_sig_t dep_sig,
                             iui_mount_fn mount_fn, void *ud) {
    if (!ctx) return IUI_NODE_NULL;
    iui_node_t host = iui_node_create(ctx, IUI_NODE_BOX);
    if (iui_node_is_null(host)) return IUI_NODE_NULL;
    if (!iui_node_is_null(parent)) iui_node_append(ctx, parent, host);

    iui_slot_state_t *st = (iui_slot_state_t *)iui_scope_alloc(ctx, sizeof(iui_slot_state_t));
    if (!st) return host;
    st->ctx         = ctx;
    st->host        = host;
    st->dep_sig     = dep_sig;
    st->mount_fn    = mount_fn;
    st->ud          = ud;
    st->child_scope = IUI_SCOPE_NULL;
    st->owner_scope = iui_scope_current(ctx);

    iui_on_cleanup(ctx, iui_slot_cleanup, st);
    iui_effect_create(ctx, iui_slot_effect, st);
    return host;
}

/* ==================== Solid-Style Control Flow: IUI_SWITCH / IUI_MATCH ==================== */

typedef struct {
    iui_alloc_t        alloc;
    iui_ctx_t         *ctx;
    iui_node_t         host;
    iui_sig_t          key_sig;
    iui_switch_case_t *cases;
    uint32_t           case_count;
    int32_t            active_case; /* -1 = none */
    iui_scope_t        branch_scope;
    iui_scope_t        owner_scope;
} iui_switch_state_t;

static void iui_switch_cleanup(void *ud) {
    iui_switch_state_t *st = (iui_switch_state_t *)ud;
    if (!st) return;
    if (!iui_scope_is_null(st->branch_scope)) iui_scope_dispose(st->ctx, st->branch_scope);
    iui_alloc_t a = st->alloc;
    iui_mem_free(&a, st->cases);
    iui_mem_free(&a, st);
}

static void iui_switch_effect(iui_ctx_t *ctx, void *ud) {
    iui_switch_state_t *st = (iui_switch_state_t *)ud;
    int32_t val = iui_sig_get_i32(ctx, st->key_sig);
    int32_t matched = -1;
    int32_t def_idx = -1;
    for (uint32_t i = 0; i < st->case_count; i++) {
        if (st->cases[i].is_default) def_idx = (int32_t)i;
        else if (st->cases[i].match_val == val) { matched = (int32_t)i; break; }
    }
    if (matched < 0) matched = def_idx;
    if (matched == st->active_case) return;

    iui_untrack_begin(ctx);
    if (!iui_scope_is_null(st->branch_scope)) {
        iui_scope_dispose(ctx, st->branch_scope);
        st->branch_scope = IUI_SCOPE_NULL;
    }
    iui_node_clear_children(ctx, st->host);

    st->active_case = matched;
    if (matched >= 0 && st->cases[matched].mount_fn) {
        st->branch_scope = iui_scope_create(ctx, st->owner_scope);
        iui_scope_push(ctx, st->branch_scope);
        st->cases[matched].mount_fn(ctx, st->host, st->cases[matched].ud);
        iui_scope_pop(ctx);
    }
    iui_untrack_end(ctx);
}

iui_node_t iui_switch(iui_ctx_t *ctx, iui_node_t parent, iui_sig_t key_sig,
                      const iui_switch_case_t *cases, uint32_t case_count) {
    if (!ctx) return IUI_NODE_NULL;
    iui_node_t host = iui_node_create(ctx, IUI_NODE_BOX);
    if (iui_node_is_null(host)) return IUI_NODE_NULL;
    {
        iui_layout_in_t hli = iui_layout_in_default();
        hli.dir       = IUI_DIR_COL;
        hli.width     = iui_pct(100.0f);
        hli.height    = iui_grow(1.0f);
        hli.flex_grow = 1.0f;
        iui_node_set_layout(ctx, host, &hli);
    }
    if (!iui_node_is_null(parent)) iui_node_append(ctx, parent, host);

    iui_switch_state_t *st = (iui_switch_state_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_switch_state_t));
    if (!st) return host;
    st->alloc       = ctx->alloc;
    st->ctx         = ctx;
    st->host        = host;
    st->key_sig     = key_sig;
    st->case_count  = case_count;
    st->active_case = -2;
    st->owner_scope = iui_scope_current(ctx);
    if (case_count > 0u && cases) {
        st->cases = (iui_switch_case_t *)iui_mem_realloc(&ctx->alloc, NULL,
                                                         (size_t)case_count * sizeof(iui_switch_case_t));
        if (st->cases) memcpy(st->cases, cases, (size_t)case_count * sizeof(iui_switch_case_t));
        else st->case_count = 0u;
    }
    iui_on_cleanup(ctx, iui_switch_cleanup, st);
    iui_effect_create(ctx, iui_switch_effect, st);
    return host;
}

/* ==================== Solid-Style Control Flow: Keyed 64-Bit IUI_FOR ==================== */

typedef struct {
    uint64_t    key;
    iui_scope_t scope;
    iui_node_t  node;
    iui_sig_t   index_sig;
    bool        kept;
} iui_for_entry_t;

typedef struct {
    iui_alloc_t       alloc;
    iui_ctx_t        *ctx;
    iui_node_t        host;
    iui_sig_t         list_sig;
    iui_list_count_fn count_fn;
    iui_list_key_fn   key_fn;
    iui_mount_row_fn  mount_row;
    void             *ud;
    iui_scope_t       owner_scope;

    iui_for_entry_t  *entries;
    uint32_t          count;
    uint32_t          cap;
} iui_for_state_t;

typedef struct {
    uint64_t key;
    uint32_t idx;
    uint8_t  used;
} iui_key_slot_t;

static uint32_t iui_hash_u64(uint64_t k) {
    k ^= k >> 33;
    k *= 0xff51afd7ed558ccdULL;
    k ^= k >> 33;
    return (uint32_t)k;
}

static void iui_for_cleanup(void *ud) {
    iui_for_state_t *st = (iui_for_state_t *)ud;
    if (!st) return;
    for (uint32_t i = 0; i < st->count; i++) {
        if (!iui_scope_is_null(st->entries[i].scope)) {
            iui_scope_dispose(st->ctx, st->entries[i].scope);
        }
    }
    iui_alloc_t a = st->alloc;
    iui_mem_free(&a, st->entries);
    iui_mem_free(&a, st);
}

static void iui_for_reconcile(iui_ctx_t *ctx, void *ud) {
    iui_for_state_t *st = (iui_for_state_t *)ud;
    const void *list_ptr = iui_sig_get_ptr(ctx, st->list_sig);

    iui_untrack_begin(ctx);
    uint32_t new_n = st->count_fn ? st->count_fn(list_ptr, st->ud) : 0u;

    /* Build O(old) open-addressing map from key -> old index */
    uint32_t map_cap = 16u;
    while (map_cap < st->count * 2u + 8u) map_cap *= 2u;
    iui_key_slot_t *map = (iui_key_slot_t *)iui_mem_calloc(&st->alloc, map_cap, sizeof(iui_key_slot_t));
    for (uint32_t i = 0; i < st->count; i++) {
        st->entries[i].kept = false;
        uint32_t h = iui_hash_u64(st->entries[i].key) & (map_cap - 1u);
        while (map && map[h].used) h = (h + 1u) & (map_cap - 1u);
        if (map) { map[h].used = 1u; map[h].key = st->entries[i].key; map[h].idx = i; }
    }

    iui_for_entry_t *next_entries = NULL;
    if (new_n > 0u) {
        next_entries = (iui_for_entry_t *)iui_mem_calloc(&st->alloc, new_n, sizeof(iui_for_entry_t));
    }

    /* Match existing keys or mount newly inserted keys in fresh scopes */
    for (uint32_t i = 0; i < new_n; i++) {
        uint64_t k = st->key_fn ? st->key_fn(list_ptr, i, st->ud) : (uint64_t)i;
        uint32_t found = IUI_INVALID_IDX;
        if (map) {
            uint32_t h = iui_hash_u64(k) & (map_cap - 1u);
            while (map[h].used) {
                if (map[h].key == k) { found = map[h].idx; break; }
                h = (h + 1u) & (map_cap - 1u);
            }
        }
        if (found != IUI_INVALID_IDX && !st->entries[found].kept) {
            st->entries[found].kept = true;
            next_entries[i] = st->entries[found];
            iui_sig_set_i32(ctx, next_entries[i].index_sig, (int32_t)i);
        } else {
            iui_scope_t rsc = iui_scope_create(ctx, st->owner_scope);
            iui_scope_push(ctx, rsc);
            iui_sig_t idx_sig = iui_sig_i32(ctx, (int32_t)i);
            iui_node_t row_wrapper = iui_node_create(ctx, IUI_NODE_BOX);
            iui_node_append(ctx, st->host, row_wrapper);
            if (st->mount_row) st->mount_row(ctx, row_wrapper, k, idx_sig, st->ud);
            iui_scope_pop(ctx);

            next_entries[i].key       = k;
            next_entries[i].scope     = rsc;
            next_entries[i].node      = row_wrapper;
            next_entries[i].index_sig = idx_sig;
            next_entries[i].kept      = true;
        }
    }

    /* Dispose removed keys' scopes in O(k) */
    for (uint32_t i = 0; i < st->count; i++) {
        if (!st->entries[i].kept && !iui_scope_is_null(st->entries[i].scope)) {
            iui_scope_dispose(ctx, st->entries[i].scope);
        }
    }

    /* Reorder scene children to match `next_entries[0..new_n-1]` without recreating nodes */
    iui_node_t cursor = iui_node_first_child(ctx, st->host);
    for (uint32_t i = 0; i < new_n; i++) {
        iui_node_t want = next_entries[i].node;
        if (iui_node_eq(cursor, want)) {
            cursor = iui_node_next_sibling(ctx, cursor);
        } else {
            iui_node_insert_before(ctx, st->host, want, cursor);
        }
    }

    iui_mem_free(&st->alloc, map);
    iui_mem_free(&st->alloc, st->entries);
    st->entries = next_entries;
    st->count   = new_n;
    st->cap     = new_n;
    iui_untrack_end(ctx);
}

iui_node_t iui_for(iui_ctx_t *ctx, iui_node_t parent, iui_sig_t list_sig,
                   iui_list_count_fn count_fn, iui_list_key_fn key_fn,
                   iui_mount_row_fn mount_row, void *ud) {
    if (!ctx) return IUI_NODE_NULL;
    iui_node_t host = iui_node_create(ctx, IUI_NODE_BOX);
    if (iui_node_is_null(host)) return IUI_NODE_NULL;
    if (!iui_node_is_null(parent)) iui_node_append(ctx, parent, host);

    iui_for_state_t *st = (iui_for_state_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_for_state_t));
    if (!st) return host;
    st->alloc       = ctx->alloc;
    st->ctx         = ctx;
    st->host        = host;
    st->list_sig    = list_sig;
    st->count_fn    = count_fn;
    st->key_fn      = key_fn;
    st->mount_row   = mount_row;
    st->ud          = ud;
    st->owner_scope = iui_scope_current(ctx);

    iui_on_cleanup(ctx, iui_for_cleanup, st);
    iui_effect_create(ctx, iui_for_reconcile, st);
    return host;
}

/* ==================== O(visible) Virtualized Viewport Helper ==================== */

typedef struct {
    uint32_t    index;
    uint64_t    key;
    iui_scope_t scope;
    iui_node_t  node;
    bool        kept;
} iui_virt_slot_t;

struct iui_virtual_list {
    iui_alloc_t           alloc;
    iui_ctx_t            *ctx;
    iui_node_t            scroll_parent;
    iui_node_t            spacer;
    iui_sig_t             total_count_sig;
    float                 row_height_rem;
    uint32_t              overscan;
    iui_virt_key_fn       key_fn;
    iui_virt_mount_row_fn mount_row;
    void                 *ud;
    iui_scope_t           owner_scope;

    iui_virt_slot_t      *slots;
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

static void iui_virt_apply_selection_paint(iui_ctx_t *ctx, iui_virtual_list_t *vl) {
    if (!ctx || !vl || !vl->has_sel) return;
    for (uint32_t i = 0u; i < vl->slot_count; i++) {
        iui_node_t row = vl->slots[i].node;
        uint32_t nidx = 0u;
        if (!iui_node_resolve(ctx, row, &nidx)) continue;
        bool active = (vl->sel_idx >= 0 && vl->slots[i].index == (uint32_t)vl->sel_idx);
        iui_style_hot_t *sh = &ctx->nodes.style_hot[nidx];
        uint8_t want_bg   = (uint8_t)(active ? IUI_BG_SOLID : IUI_BG_NONE);
        uint8_t want_tok  = (uint8_t)(active ? IUI_TOK_SURFACE_TINTED : IUI_TOK_NONE);
        float   want_bw   = 0.0f;
        uint8_t want_btok = (uint8_t)IUI_TOK_NONE;
        if (sh->bg_kind != want_bg || sh->bg_tok != want_tok ||
            fabsf(sh->border_w - want_bw) > 0.01f || sh->border_tok != want_btok) {
            sh->bg_kind    = want_bg;
            sh->bg_tok     = want_tok;
            sh->border_w   = want_bw;
            sh->border_tok = want_btok;
            iui_node_mark_dirty(ctx, row, IUI_DIRTY_PAINT);
        }
        uint32_t fc = ctx->nodes.first_child[nidx];
        if (fc != IUI_INVALID_IDX) {
            iui_a11y_set_states(ctx, iui_node_from_idx(ctx, fc), IUI_A11Y_STATE_SELECTED, active);
        }
    }
}

void iui_virtual_list_set_selected(iui_ctx_t *ctx, iui_virtual_list_t *vl, int32_t sel_idx) {
    if (!ctx || !vl) return;
    vl->has_sel = true;
    vl->sel_idx = sel_idx;
    iui_virt_apply_selection_paint(ctx, vl);
}

static void iui_virt_cleanup(void *ud) {
    iui_virtual_list_t *vl = (iui_virtual_list_t *)ud;
    if (!vl) return;
    for (uint32_t i = 0; i < vl->slot_count; i++) {
        if (!iui_scope_is_null(vl->slots[i].scope)) {
            iui_scope_dispose(vl->ctx, vl->slots[i].scope);
        }
    }
    iui_alloc_t a = vl->alloc;
    iui_mem_free(&a, vl->slots);
    iui_mem_free(&a, vl);
}

void iui_virtual_list_sync(iui_ctx_t *ctx, iui_virtual_list_t *vl) {
    if (!ctx || !vl) return;
    uint32_t pidx = 0u, sidx = 0u;
    if (!iui_node_resolve(ctx, vl->scroll_parent, &pidx) ||
        !iui_node_resolve(ctx, vl->spacer, &sidx)) return;

    int32_t raw_tot = iui_sig_get_i32(ctx, vl->total_count_sig);
    uint32_t total  = raw_tot > 0 ? (uint32_t)raw_tot : 0u;
    float rem       = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    float row_h     = fmaxf(1.0f, vl->row_height_rem * rem);

    vl->has_synced  = true;
    vl->last_total  = raw_tot;
    vl->last_rem_px = rem;

    /* Update spacer total height in true rem so runtime zoom scales automatically */
    float tot_rem = (float)total * vl->row_height_rem;
    if (ctx->nodes.layout_hot[sidx].height_u != (uint8_t)IUI_LEN_REM ||
        fabsf(ctx->nodes.layout_hot[sidx].height_val - tot_rem) > 0.01f) {
        iui_lh_set_h(&ctx->nodes.layout_hot[sidx], iui_rem(tot_rem));
        iui_lh_set_w(&ctx->nodes.layout_hot[sidx], iui_pct(100.0f));
        iui_node_mark_dirty(ctx, vl->spacer, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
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

    iui_untrack_begin(ctx);
    uint32_t want_n = total > 0u ? (last - first + 1u) : 0u;
    for (uint32_t i = 0; i < vl->slot_count; i++) vl->slots[i].kept = false;

    iui_virt_slot_t *next_slots = NULL;
    if (want_n > 0u) {
        next_slots = (iui_virt_slot_t *)iui_mem_calloc(&vl->alloc, want_n, sizeof(iui_virt_slot_t));
    }

    for (uint32_t wi = 0; wi < want_n; wi++) {
        uint32_t row_idx = first + wi;
        uint64_t key = vl->key_fn ? vl->key_fn(row_idx, vl->ud) : (uint64_t)row_idx;
        uint32_t found = IUI_INVALID_IDX;
        for (uint32_t oi = 0; oi < vl->slot_count; oi++) {
            if (!vl->slots[oi].kept && vl->slots[oi].key == key) { found = oi; break; }
        }
        if (found != IUI_INVALID_IDX) {
            vl->slots[found].kept = true;
            next_slots[wi] = vl->slots[found];
            next_slots[wi].index = row_idx;
            uint32_t nidx = 0u;
            if (iui_node_resolve(ctx, next_slots[wi].node, &nidx)) {
                float new_y_rem = (float)row_idx * vl->row_height_rem;
                iui_layout_hot_t *rli = &ctx->nodes.layout_hot[nidx];
                iui_layout_ext_t *rlx = iui_node_layout_ext_ensure(ctx, nidx);
                if (rlx && (rlx->inset_y.unit != IUI_LEN_REM || fabsf(rlx->inset_y.val - new_y_rem) > 0.001f ||
                    rli->height_u != (uint8_t)IUI_LEN_REM  || fabsf(rli->height_val - vl->row_height_rem) > 0.001f)) {
                    rlx->inset_y = iui_rem(new_y_rem);
                    iui_lh_set_h(rli, iui_rem(vl->row_height_rem));
                    iui_node_mark_dirty(ctx, next_slots[wi].node, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
                }
            }
        } else {
            iui_scope_t rsc = iui_scope_create(ctx, vl->owner_scope);
            iui_scope_push(ctx, rsc);
            iui_node_t row = iui_node_create(ctx, IUI_NODE_BOX);
            iui_layout_in_t li = iui_layout_in_default();
            li.pos     = IUI_POS_ABSOLUTE;
            li.inset_x = iui_px(0.0f);
            li.inset_y = iui_rem((float)row_idx * vl->row_height_rem);
            li.width   = (ctx->nodes.layout_hot[pidx].flags & IUI_LH_SCROLL_X) ? iui_auto() : iui_pct(100.0f);
            li.min_w   = iui_pct(100.0f);
            li.height  = iui_rem(vl->row_height_rem);
            iui_node_set_layout(ctx, row, &li);
            iui_node_append(ctx, vl->spacer, row);
            if (vl->mount_row) vl->mount_row(ctx, row, row_idx, key, vl->ud);
            iui_scope_pop(ctx);

            next_slots[wi].index = row_idx;
            next_slots[wi].key   = key;
            next_slots[wi].scope = rsc;
            next_slots[wi].node  = row;
            next_slots[wi].kept  = true;
        }
    }

    for (uint32_t i = 0; i < vl->slot_count; i++) {
        if (!vl->slots[i].kept && !iui_scope_is_null(vl->slots[i].scope)) {
            iui_scope_dispose(ctx, vl->slots[i].scope);
        }
    }

    iui_mem_free(&vl->alloc, vl->slots);
    vl->slots      = next_slots;
    vl->slot_count = want_n;
    iui_virt_apply_selection_paint(ctx, vl);
    iui_untrack_end(ctx);
}

static void iui_virt_count_effect(iui_ctx_t *ctx, void *ud) {
    iui_virtual_list_t *vl = (iui_virtual_list_t *)ud;
    (void)iui_sig_get_i32(ctx, ctx->theme_ver_sig);
    int32_t raw_tot = iui_sig_get_i32(ctx, vl->total_count_sig);
    float rem       = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    if (vl->has_synced && raw_tot == vl->last_total && fabsf(rem - vl->last_rem_px) < 1e-4f) {
        return; /* Dark<->Light theme toggle with unchanged rem_px: 0 layout work */
    }
    iui_virtual_list_sync(ctx, vl);
}

static void iui_virt_on_scroll(iui_ev_t *ev, void *ud) {
    iui_virtual_list_t *vl = (iui_virtual_list_t *)ud;
    if (!vl) return;
    iui_virtual_list_sync(ev->ctx, vl);
}

static void iui_virt_on_layout(iui_ctx_t *ctx, iui_node_t node, iui_rect_t rect, void *ud) {
    (void)node;
    iui_virtual_list_t *vl = (iui_virtual_list_t *)ud;
    if (!ctx || !vl || rect.h <= 0.0f) return;
    float rem   = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    float row_h = fmaxf(1.0f, vl->row_height_rem * rem);
    if (fabsf(rect.h - vl->last_view_h) > row_h * 0.5f) {
        iui_virtual_list_sync(ctx, vl);
    }
}

iui_virtual_list_t *iui_virtual_list_create(iui_ctx_t *ctx, iui_node_t scroll_parent,
                                            iui_sig_t total_count_sig, float row_height_rem,
                                            uint32_t overscan, iui_virt_key_fn key_fn,
                                            iui_virt_mount_row_fn mount_row, void *ud) {
    if (!ctx || !iui_node_is_alive(ctx, scroll_parent)) return NULL;
    iui_virtual_list_t *vl = (iui_virtual_list_t *)iui_mem_calloc(&ctx->alloc, 1u, sizeof(iui_virtual_list_t));
    if (!vl) return NULL;

    iui_node_t spacer = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_append(ctx, scroll_parent, spacer);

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
    vl->owner_scope     = iui_scope_current(ctx);

    iui_on_cleanup(ctx, iui_virt_cleanup, vl);
    iui_effect_create(ctx, iui_virt_count_effect, vl);
    iui_node_on(ctx, scroll_parent, IUI_EV_SCROLL, false, iui_virt_on_scroll, vl);
    iui_node_on_layout(ctx, scroll_parent, iui_virt_on_layout, vl);
    return vl;
}

uint32_t iui_virtual_list_mounted_count(const iui_virtual_list_t *vl) {
    return vl ? vl->slot_count : 0u;
}

uint32_t iui_virtual_list_first_visible(const iui_virtual_list_t *vl) {
    return vl ? vl->first_vis : 0u;
}

uint32_t iui_virtual_list_last_visible(const iui_virtual_list_t *vl) {
    return vl ? vl->last_vis : 0u;
}
