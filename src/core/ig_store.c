/*
 * src/core/ig_store.c — SolidJS-Style Keyed List Store, Reconciler & Direct JSON-to-Signal Sync
 *
 * Pure freestanding ISO C11, zero OS/POSIX/stdio headers, 0 B hot_slab growth.
 * Dead-code strips cleanly to 0 B in freestanding WASM when unused.
 */
#include "ig_internal.h"
#include "ig_store.h"

#include <string.h>

/* ==================== 1. Direct JSON-to-Signal Wire Sync ==================== */

bool ig_sig_sync_str_(ig_ctx_t *ctx, ig_sig_t str_sig, ig_jval_t obj, const char *key,
                      const ig_action_t *lease_act) {
    if (!ctx || ig_sig_is_null(str_sig) || obj.type != IG_JSON_OBJECT || !key) return false;
    if (lease_act && ig_action_is_leased(ctx, lease_act)) return false;
    ig_jval_t v = ig_json_get(obj, key);
    if (v.type != IG_JSON_STRING) return false;
    char stack_buf[512];
    if (v.len < sizeof(stack_buf) - 2u) {
        if (!ig_json_str(v, stack_buf, sizeof(stack_buf))) return false;
        return ig_sig_set_str(ctx, str_sig, stack_buf);
    }
    size_t cap = v.len + 2u;
    char *heap_buf = (char *)ig_mem_realloc(&ctx->alloc, NULL, cap);
    if (!heap_buf) return false;
    bool ok = ig_json_str(v, heap_buf, cap);
    bool changed = ok ? ig_sig_set_str(ctx, str_sig, heap_buf) : false;
    ig_mem_free(&ctx->alloc, heap_buf);
    return changed;
}

bool ig_sig_sync_str_or_(ig_ctx_t *ctx, ig_sig_t str_sig, ig_jval_t obj, const char *key,
                         const char *fallback, const ig_action_t *lease_act) {
    if (!ctx || ig_sig_is_null(str_sig)) return false;
    if (lease_act && ig_action_is_leased(ctx, lease_act)) return false;
    if (obj.type == IG_JSON_OBJECT && key) {
        ig_jval_t v = ig_json_get(obj, key);
        if (v.type == IG_JSON_STRING) {
            return ig_sig_sync_str_(ctx, str_sig, obj, key, NULL);
        }
    }
    return ig_sig_set_str(ctx, str_sig, fallback ? fallback : "");
}

bool ig_sig_sync_bool_(ig_ctx_t *ctx, ig_sig_t bool_sig, ig_jval_t obj, const char *key,
                       const ig_action_t *lease_act) {
    if (!ctx || ig_sig_is_null(bool_sig) || obj.type != IG_JSON_OBJECT || !key) return false;
    if (lease_act && ig_action_is_leased(ctx, lease_act)) return false;
    ig_jval_t v = ig_json_get(obj, key);
    if (v.type != IG_JSON_BOOL) return false;
    return ig_sig_set_bool(ctx, bool_sig, ig_json_bool(v, false));
}

bool ig_sig_sync_i32_(ig_ctx_t *ctx, ig_sig_t i32_sig, ig_jval_t obj, const char *key,
                      const ig_action_t *lease_act) {
    if (!ctx || ig_sig_is_null(i32_sig) || obj.type != IG_JSON_OBJECT || !key) return false;
    if (lease_act && ig_action_is_leased(ctx, lease_act)) return false;
    ig_jval_t v = ig_json_get(obj, key);
    if (v.type != IG_JSON_NUMBER) return false;
    return ig_sig_set_i32(ctx, i32_sig, (int32_t)ig_json_i64(v, 0));
}

bool ig_sig_sync_f32_(ig_ctx_t *ctx, ig_sig_t f32_sig, ig_jval_t obj, const char *key,
                      const ig_action_t *lease_act) {
    if (!ctx || ig_sig_is_null(f32_sig) || obj.type != IG_JSON_OBJECT || !key) return false;
    if (lease_act && ig_action_is_leased(ctx, lease_act)) return false;
    ig_jval_t v = ig_json_get(obj, key);
    if (v.type != IG_JSON_NUMBER) return false;
    return ig_sig_set_f32(ctx, f32_sig, (float)ig_json_f64(v, 0.0));
}

/* ==================== 2. Keyed-Row Reactive List Store ==================== */

struct ig_list_store {
    ig_alloc_t      alloc;
    ig_ctx_t       *ctx;
    ig_scope_t      owner_scope;
    size_t          elem_size;
    ig_store_key_fn key_fn;
    ig_store_eq_fn  eq_fn;
    uint32_t        max_cap;
    void           *ud;

    uint8_t        *data;
    uint64_t       *keys;
    ig_scope_t     *row_scopes;
    ig_sig_t       *row_ver_sigs;
    uint32_t        count;
    uint32_t        cap;

    int32_t         order_ver;
    ig_sig_t        order_ver_sig;
    ig_sig_t        count_sig;
    ig_sig_t        empty_sig;
};

static void store_cleanup_(void *ud) {
    ig_list_store_t *s = (ig_list_store_t *)ud;
    if (!s) return;
    if (s->ctx && s->ctx->active_list_stores > 0u) s->ctx->active_list_stores--;
    ig_alloc_t a = s->alloc;
    ig_mem_free(&a, s->data);
    ig_mem_free(&a, s->keys);
    ig_mem_free(&a, s->row_scopes);
    ig_mem_free(&a, s->row_ver_sigs);
    ig_mem_free(&a, s);
}

static uint64_t store_make_unique_key_(uint64_t base_key, const uint64_t *prev_keys, uint32_t prev_n) {
    uint64_t k = (base_key != 0u) ? base_key : 1u;
    for (uint32_t dup = 0u; dup < prev_n; ) {
        bool clash = false;
        for (uint32_t i = 0u; i < prev_n; i++) {
            if (prev_keys[i] == k) { clash = true; break; }
        }
        if (!clash) break;
        dup++;
        k = (k * 1099511628211ull) ^ (uint64_t)dup;
        if (k == 0u) k = 1u;
    }
    return k;
}

static int32_t store_find_key_idx_(const uint64_t *keys, uint32_t count, uint64_t key) {
    for (uint32_t i = 0u; i < count; i++) {
        if (keys[i] == key) return (int32_t)i;
    }
    return -1;
}

ig_list_store_t *ig_list_store_create(ig_ctx_t *ctx, const ig_list_store_desc_t *desc) {
    if (!ctx || !desc || desc->elem_size == 0u) return NULL;
    ig_list_store_t *s = (ig_list_store_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_list_store_t));
    if (!s) return NULL;
    s->alloc         = ctx->alloc;
    s->ctx           = ctx;
    s->owner_scope   = ig_scope_current(ctx);
    s->elem_size     = desc->elem_size;
    s->key_fn        = desc->key_fn;
    s->eq_fn         = desc->eq_fn;
    s->max_cap       = desc->cap;
    s->ud            = desc->ud;
    s->order_ver_sig = ig_sig_i32(ctx, 0);
    s->count_sig     = ig_sig_i32(ctx, 0);
    s->empty_sig     = ig_sig_bool(ctx, true);
    ctx->active_list_stores++;
    ig_on_cleanup(ctx, store_cleanup_, s);
    return s;
}

bool ig_list_store_reconcile(ig_ctx_t *ctx, ig_list_store_t *s, const void *items, uint32_t count) {
    if (!ctx || !s) return false;
    if (count > 0u && !items) count = 0u;
    if (s->max_cap > 0u && count > s->max_cap) count = s->max_cap;

    if (count == 0u) {
        if (s->count == 0u) return false;
        for (uint32_t i = 0u; i < s->count; i++) {
            if (!ig_scope_is_null(s->row_scopes[i]) && ig_scope_is_alive(ctx, s->row_scopes[i])) {
                ig_scope_dispose(ctx, s->row_scopes[i]);
            }
        }
        s->count = 0u;
        s->order_ver++;
        IG_BATCH(ctx) {
            ig_sig_set_i32(ctx, s->count_sig, 0);
            ig_sig_set_bool(ctx, s->empty_sig, true);
            ig_sig_set_i32(ctx, s->order_ver_sig, s->order_ver);
        }
        return true;
    }

    size_t   es     = s->elem_size;
    uint8_t *ndata  = (uint8_t *)ig_mem_realloc(&s->alloc, NULL, (size_t)count * es);
    uint64_t *nkeys = (uint64_t *)ig_mem_realloc(&s->alloc, NULL, (size_t)count * sizeof(uint64_t));
    ig_scope_t *nsc = (ig_scope_t *)ig_mem_realloc(&s->alloc, NULL, (size_t)count * sizeof(ig_scope_t));
    ig_sig_t *nsig  = (ig_sig_t *)ig_mem_realloc(&s->alloc, NULL, (size_t)count * sizeof(ig_sig_t));
    uint8_t *used   = (s->count > 0u) ? (uint8_t *)ig_mem_calloc(&s->alloc, s->count, 1u) : NULL;
    uint8_t *dirty  = (uint8_t *)ig_mem_calloc(&s->alloc, count, 1u);
    if (!ndata || !nkeys || !nsc || !nsig || (s->count > 0u && !used) || !dirty) {
        ig_mem_free(&s->alloc, ndata);
        ig_mem_free(&s->alloc, nkeys);
        ig_mem_free(&s->alloc, nsc);
        ig_mem_free(&s->alloc, nsig);
        ig_mem_free(&s->alloc, used);
        ig_mem_free(&s->alloc, dirty);
        return false;
    }

    memcpy(ndata, items, (size_t)count * es);
    bool order_changed = (count != s->count);
    bool any_changed   = order_changed;

    for (uint32_t i = 0u; i < count; i++) {
        const uint8_t *elem = ndata + (size_t)i * es;
        uint64_t raw_k = s->key_fn ? s->key_fn(elem, s->ud) : (uint64_t)(i + 1u);
        uint64_t k = store_make_unique_key_(raw_k, nkeys, i);
        nkeys[i] = k;

        int32_t old_idx = store_find_key_idx_(s->keys, s->count, k);
        if (old_idx >= 0 && used && !used[old_idx]) {
            used[old_idx] = 1u;
            if ((uint32_t)old_idx != i) {
                order_changed = true;
                any_changed   = true;
            }
            nsc[i]  = s->row_scopes[old_idx];
            nsig[i] = s->row_ver_sigs[old_idx];
            const uint8_t *old_elem = s->data + (size_t)old_idx * es;
            bool same = s->eq_fn ? s->eq_fn(old_elem, elem, s->ud)
                                 : (memcmp(old_elem, elem, es) == 0);
            if (!same) {
                dirty[i]    = 1u;
                any_changed = true;
            }
        } else {
            order_changed = true;
            any_changed   = true;
            ig_scope_t rsc = ig_scope_create(ctx, s->owner_scope);
            ig_scope_push(ctx, rsc);
            ig_sig_t rsig = ig_sig_i32(ctx, 1);
            ig_scope_pop(ctx);
            nsc[i]  = rsc;
            nsig[i] = rsig;
        }
    }

    /* Dispose row scopes for keys that left the store (0 signal leaks!) */
    for (uint32_t i = 0u; i < s->count; i++) {
        if (used && !used[i]) {
            order_changed = true;
            any_changed   = true;
            if (!ig_scope_is_null(s->row_scopes[i]) && ig_scope_is_alive(ctx, s->row_scopes[i])) {
                ig_scope_dispose(ctx, s->row_scopes[i]);
            }
        }
    }

    ig_mem_free(&s->alloc, s->data);
    ig_mem_free(&s->alloc, s->keys);
    ig_mem_free(&s->alloc, s->row_scopes);
    ig_mem_free(&s->alloc, s->row_ver_sigs);
    ig_mem_free(&s->alloc, used);

    s->data         = ndata;
    s->keys         = nkeys;
    s->row_scopes   = nsc;
    s->row_ver_sigs = nsig;
    s->count        = count;
    s->cap          = count;

    if (any_changed) {
        if (order_changed) s->order_ver++;
        IG_BATCH(ctx) {
            ig_sig_set_i32(ctx, s->count_sig, (int32_t)count);
            ig_sig_set_bool(ctx, s->empty_sig, false);
            for (uint32_t i = 0u; i < count; i++) {
                if (dirty[i]) {
                    int32_t cur_v = ig_sig_get_i32(ctx, s->row_ver_sigs[i]);
                    ig_sig_set_i32(ctx, s->row_ver_sigs[i], cur_v + 1);
                }
            }
            if (order_changed) {
                ig_sig_set_i32(ctx, s->order_ver_sig, s->order_ver);
            }
        }
    }
    ig_mem_free(&s->alloc, dirty);
    return any_changed;
}

bool ig_list_store_reconcile_json(ig_ctx_t *ctx, ig_list_store_t *s, ig_jval_t arr,
                                  ig_store_parse_json_fn parse_fn, void *parse_ud) {
    if (!ctx || !s || !parse_fn || arr.type != IG_JSON_ARRAY) return false;
    uint32_t cap = s->max_cap > 0u ? s->max_cap : 16u;
    uint32_t cnt = 0u;
    uint8_t *tmp = (uint8_t *)ig_mem_realloc(&s->alloc, NULL, (size_t)cap * s->elem_size);
    if (!tmp) return false;

    size_t cur = 0u;
    ig_jval_t el;
    while (ig_json_arr_next(arr, &cur, &el)) {
        if (s->max_cap > 0u && cnt >= s->max_cap) break;
        if (cnt >= cap) {
            uint32_t ncap = cap * 2u;
            uint8_t *ntmp = (uint8_t *)ig_mem_realloc(&s->alloc, tmp, (size_t)ncap * s->elem_size);
            if (!ntmp) break;
            tmp = ntmp;
            cap = ncap;
        }
        uint8_t *slot = tmp + (size_t)cnt * s->elem_size;
        memset(slot, 0, s->elem_size);
        if (parse_fn(el, slot, parse_ud)) cnt++;
    }

    bool changed = ig_list_store_reconcile(ctx, s, tmp, cnt);
    ig_mem_free(&s->alloc, tmp);
    return changed;
}

void ig_list_store_clear(ig_ctx_t *ctx, ig_list_store_t *s) {
    (void)ig_list_store_reconcile(ctx, s, NULL, 0u);
}

uint32_t ig_list_store_count(const ig_list_store_t *s) {
    return s ? s->count : 0u;
}

const void *ig_list_store_at(const ig_list_store_t *s, uint32_t index) {
    if (!s || index >= s->count || !s->data) return NULL;
    return s->data + (size_t)index * s->elem_size;
}

const void *ig_list_store_find(const ig_list_store_t *s, uint64_t key, uint32_t *out_index) {
    if (!s || !s->data || s->count == 0u) return NULL;
    int32_t idx = store_find_key_idx_(s->keys, s->count, key);
    if (idx < 0) return NULL;
    if (out_index) *out_index = (uint32_t)idx;
    return s->data + (size_t)idx * s->elem_size;
}

ig_sig_t ig_list_store_count_sig(const ig_list_store_t *s) { return s ? s->count_sig     : IG_SIG_NULL; }
ig_sig_t ig_list_store_empty_sig(const ig_list_store_t *s) { return s ? s->empty_sig     : IG_SIG_NULL; }
ig_sig_t ig_list_store_order_sig(const ig_list_store_t *s) { return s ? s->order_ver_sig : IG_SIG_NULL; }

/* ==================== 3. Declarative FOR_STORE & Lazy Row Field Binders ==================== */

typedef struct {
    ig_list_store_t       *store;
    ig_store_mount_row_fn  mount_row;
    void                  *ud;
} ig_for_store_rt_t;

static uint32_t for_store_count_cb_(const void *list_ptr, void *ud) {
    (void)list_ptr;
    ig_for_store_rt_t *rt = (ig_for_store_rt_t *)ud;
    return (rt && rt->store) ? rt->store->count : 0u;
}

static uint64_t for_store_key_cb_(const void *list_ptr, uint32_t index, void *ud) {
    (void)list_ptr;
    ig_for_store_rt_t *rt = (ig_for_store_rt_t *)ud;
    if (!rt || !rt->store || index >= rt->store->count) return 0u;
    return rt->store->keys[index];
}

static void for_store_mount_cb_(ig_ctx_t *ctx, ig_node_t parent, uint64_t key,
                                ig_sig_t index_sig, void *ud) {
    ig_for_store_rt_t *rt = (ig_for_store_rt_t *)ud;
    if (!ctx || !rt || !rt->store || !rt->mount_row) return;
    uint32_t idx = (uint32_t)ig_sig_get_i32(ctx, index_sig);
    ig_sig_t vsig = (idx < rt->store->count && rt->store->keys[idx] == key)
                  ? rt->store->row_ver_sigs[idx]
                  : IG_SIG_NULL;
    if (ig_sig_is_null(vsig)) {
        int32_t f = store_find_key_idx_(rt->store->keys, rt->store->count, key);
        if (f >= 0) vsig = rt->store->row_ver_sigs[f];
    }
    ig_store_row_t *row = (ig_store_row_t *)ig_scope_alloc(ctx, sizeof(ig_store_row_t));
    if (!row) return;
    row->store     = rt->store;
    row->key       = key;
    row->index_sig = index_sig;
    row->ver_sig   = vsig;

    ig_builder_mount_begin(ctx, parent);
    rt->mount_row(ctx, row, rt->ud);
    ig_builder_mount_end(ctx);
}

ig_node_t ig_for_store(ig_ctx_t *ctx, ig_node_t parent, const ig_for_store_t *spec) {
    if (!ctx || !spec || !spec->store || !spec->mount_row) return IG_NODE_NULL;
    ig_for_store_rt_t *rt = (ig_for_store_rt_t *)ig_scope_alloc(ctx, sizeof(ig_for_store_rt_t));
    if (!rt) return IG_NODE_NULL;
    rt->store     = spec->store;
    rt->mount_row = spec->mount_row;
    rt->ud        = spec->ud;

    ig_node_t host = ig_for(ctx, parent, spec->store->order_ver_sig,
                            for_store_count_cb_, for_store_key_cb_, for_store_mount_cb_, rt);
    if (!ig_node_is_null(host)) {
        ig_layout_in_t li = ig_layout_in_default();
        li.dir  = spec->dir;
        li.wrap = spec->wrap;
        li.pad  = spec->pad;
        if (spec->gap.raw != 0) {
            li.gap_x = spec->gap;
            li.gap_y = spec->gap;
        }
        ig_node_set_layout(ctx, host, &li);
    }
    return host;
}

const void *ig_store_row_get(ig_ctx_t *ctx, const ig_store_row_t *row) {
    if (!ctx || !row || !row->store) return NULL;
    if (!ig_sig_is_null(row->ver_sig) && ig_sig_is_alive(ctx, row->ver_sig)) {
        (void)ig_sig_get_i32(ctx, row->ver_sig);
    }
    int32_t idx = (!ig_sig_is_null(row->index_sig) && ig_sig_is_alive(ctx, row->index_sig))
                ? ig_sig_get_i32(ctx, row->index_sig) : -1;
    if (idx >= 0 && (uint32_t)idx < row->store->count && row->store->keys[idx] == row->key) {
        return row->store->data + (size_t)idx * row->store->elem_size;
    }
    return ig_list_store_find(row->store, row->key, NULL);
}

int32_t ig_store_row_index(ig_ctx_t *ctx, const ig_store_row_t *row) {
    if (!ctx || !row || !row->store) return -1;
    int32_t idx = (!ig_sig_is_null(row->index_sig) && ig_sig_is_alive(ctx, row->index_sig))
                ? ig_sig_get_i32(ctx, row->index_sig) : -1;
    if (idx >= 0 && (uint32_t)idx < row->store->count && row->store->keys[idx] == row->key) {
        return idx;
    }
    uint32_t found = 0u;
    if (ig_list_store_find(row->store, row->key, &found)) return (int32_t)found;
    return -1;
}

typedef struct {
    const ig_store_row_t *row;
    size_t                offset;
} ig_store_fld_rt_t;

static void store_fld_str_memo_(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    ig_store_fld_rt_t *f = (ig_store_fld_rt_t *)ud;
    const uint8_t *el = (const uint8_t *)ig_store_row_get(ctx, f->row);
    const char *s = (el && f->offset < f->row->store->elem_size) ? (const char *)(el + f->offset) : "";
    ig_str_buf_set_cstr(out, s ? s : "");
}

static bool store_fld_bool_memo_(ig_ctx_t *ctx, void *ud) {
    ig_store_fld_rt_t *f = (ig_store_fld_rt_t *)ud;
    const uint8_t *el = (const uint8_t *)ig_store_row_get(ctx, f->row);
    if (!el || f->offset + sizeof(bool) > f->row->store->elem_size) return false;
    bool v = false;
    memcpy(&v, el + f->offset, sizeof(bool));
    return v;
}

static int32_t store_fld_i32_memo_(ig_ctx_t *ctx, void *ud) {
    ig_store_fld_rt_t *f = (ig_store_fld_rt_t *)ud;
    const uint8_t *el = (const uint8_t *)ig_store_row_get(ctx, f->row);
    if (!el || f->offset + sizeof(int32_t) > f->row->store->elem_size) return 0;
    int32_t v = 0;
    memcpy(&v, el + f->offset, sizeof(int32_t));
    return v;
}

static float store_fld_f32_memo_(ig_ctx_t *ctx, void *ud) {
    ig_store_fld_rt_t *f = (ig_store_fld_rt_t *)ud;
    const uint8_t *el = (const uint8_t *)ig_store_row_get(ctx, f->row);
    if (!el || f->offset + sizeof(float) > f->row->store->elem_size) return 0.0f;
    float v = 0.0f;
    memcpy(&v, el + f->offset, sizeof(float));
    return v;
}

ig_sig_t ig_store_row_str(ig_ctx_t *ctx, const ig_store_row_t *row, size_t field_offset) {
    if (!ctx || !row || !row->store) return IG_SIG_NULL;
    ig_store_fld_rt_t *f = (ig_store_fld_rt_t *)ig_scope_alloc(ctx, sizeof(ig_store_fld_rt_t));
    if (!f) return IG_SIG_NULL;
    f->row = row; f->offset = field_offset;
    return ig_memo_str(ctx, store_fld_str_memo_, f);
}

ig_sig_t ig_store_row_bool(ig_ctx_t *ctx, const ig_store_row_t *row, size_t field_offset) {
    if (!ctx || !row || !row->store) return IG_SIG_NULL;
    ig_store_fld_rt_t *f = (ig_store_fld_rt_t *)ig_scope_alloc(ctx, sizeof(ig_store_fld_rt_t));
    if (!f) return IG_SIG_NULL;
    f->row = row; f->offset = field_offset;
    return ig_memo_bool(ctx, store_fld_bool_memo_, f);
}

ig_sig_t ig_store_row_i32(ig_ctx_t *ctx, const ig_store_row_t *row, size_t field_offset) {
    if (!ctx || !row || !row->store) return IG_SIG_NULL;
    ig_store_fld_rt_t *f = (ig_store_fld_rt_t *)ig_scope_alloc(ctx, sizeof(ig_store_fld_rt_t));
    if (!f) return IG_SIG_NULL;
    f->row = row; f->offset = field_offset;
    return ig_memo_i32(ctx, store_fld_i32_memo_, f);
}

ig_sig_t ig_store_row_f32(ig_ctx_t *ctx, const ig_store_row_t *row, size_t field_offset) {
    if (!ctx || !row || !row->store) return IG_SIG_NULL;
    ig_store_fld_rt_t *f = (ig_store_fld_rt_t *)ig_scope_alloc(ctx, sizeof(ig_store_fld_rt_t));
    if (!f) return IG_SIG_NULL;
    f->row = row; f->offset = field_offset;
    return ig_memo_f32(ctx, store_fld_f32_memo_, f);
}
