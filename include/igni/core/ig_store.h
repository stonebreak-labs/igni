#ifndef IGNI_STORE_H
#define IGNI_STORE_H

#include "ig_types.h"
#include "ig_scene.h"
#include "ig_signal.h"
#include "ig_builder.h"
#include "ig_action.h"
#include "ig_json.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Direct JSON-to-Signal Wire Sync (Zero Shadow Structs) ====================
 * Parses JSON fields directly into reactive signals with stack scratch buffers, equality
 * short-circuiting, and optional optimistic action lease guards (`ig_action_is_leased`).
 * Returns `true` when the signal value actually changed (useful for entity/track switches).
 */

bool ig_sig_sync_str_(ig_ctx_t *ctx, ig_sig_t str_sig, ig_jval_t obj, const char *key,
                      const ig_action_t *lease_act);
bool ig_sig_sync_str_or_(ig_ctx_t *ctx, ig_sig_t str_sig, ig_jval_t obj, const char *key,
                         const char *fallback, const ig_action_t *lease_act);
bool ig_sig_sync_bool_(ig_ctx_t *ctx, ig_sig_t bool_sig, ig_jval_t obj, const char *key,
                       const ig_action_t *lease_act);
bool ig_sig_sync_i32_(ig_ctx_t *ctx, ig_sig_t i32_sig, ig_jval_t obj, const char *key,
                      const ig_action_t *lease_act);
bool ig_sig_sync_f32_(ig_ctx_t *ctx, ig_sig_t f32_sig, ig_jval_t obj, const char *key,
                      const ig_action_t *lease_act);

#if !defined(__cplusplus)
#define ig_sig_sync_str(ctx, sig, obj, key, act) \
    ig_sig_sync_str_((ctx), IG_SIG(sig), (obj), (key), (act))
#define ig_sig_sync_str_or(ctx, sig, obj, key, fb, act) \
    ig_sig_sync_str_or_((ctx), IG_SIG(sig), (obj), (key), (fb), (act))
#define ig_sig_sync_bool(ctx, sig, obj, key, act) \
    ig_sig_sync_bool_((ctx), IG_SIG(sig), (obj), (key), (act))
#define ig_sig_sync_i32(ctx, sig, obj, key, act) \
    ig_sig_sync_i32_((ctx), IG_SIG(sig), (obj), (key), (act))
#define ig_sig_sync_f32(ctx, sig, obj, key, act) \
    ig_sig_sync_f32_((ctx), IG_SIG(sig), (obj), (key), (act))
#else
static inline bool ig_sig_sync_str(ig_ctx_t *ctx, ig_sig_t sig, ig_jval_t obj, const char *key, const ig_action_t *act) {
    return ig_sig_sync_str_(ctx, sig, obj, key, act);
}
static inline bool ig_sig_sync_str_or(ig_ctx_t *ctx, ig_sig_t sig, ig_jval_t obj, const char *key, const char *fb, const ig_action_t *act) {
    return ig_sig_sync_str_or_(ctx, sig, obj, key, fb, act);
}
static inline bool ig_sig_sync_bool(ig_ctx_t *ctx, ig_sig_t sig, ig_jval_t obj, const char *key, const ig_action_t *act) {
    return ig_sig_sync_bool_(ctx, sig, obj, key, act);
}
static inline bool ig_sig_sync_i32(ig_ctx_t *ctx, ig_sig_t sig, ig_jval_t obj, const char *key, const ig_action_t *act) {
    return ig_sig_sync_i32_(ctx, sig, obj, key, act);
}
static inline bool ig_sig_sync_f32(ig_ctx_t *ctx, ig_sig_t sig, ig_jval_t obj, const char *key, const ig_action_t *act) {
    return ig_sig_sync_f32_(ctx, sig, obj, key, act);
}
#endif

/* ==================== Keyed-Row Reactive List Store (SolidJS reconcile in Pure C11) ====================
 * Scope-owned contiguous SoA collection keyed by 64-bit ID.
 * - `ig_list_store_reconcile()` / `ig_list_store_reconcile_json()` diff incoming snapshots by key
 *   inside a single IG_BATCH: untouched rows NEVER remount and keep hover/focus intact.
 * - Per-row `ver_sig` bumps ONLY when that specific row's bytes actually changed.
 * - Lazy zero-schema `ig_store_row_{str,bool,i32,f32}()` helpers bind any struct field via offsetof().
 * - Dead-code strips to 0 B when unused.
 */

typedef struct ig_list_store ig_list_store_t;

typedef uint64_t (*ig_store_key_fn)(const void *elem, void *ud);
typedef bool     (*ig_store_eq_fn)(const void *a, const void *b, void *ud);
typedef bool     (*ig_store_parse_json_fn)(ig_jval_t elem_json, void *out_elem, void *ud);

typedef struct {
    size_t          elem_size; /* sizeof(element_t) */
    ig_store_key_fn key_fn;    /* stable 64-bit key extractor (e.g. ig_hash_str(el->id)) */
    ig_store_eq_fn  eq_fn;     /* optional custom equality (NULL = memcmp) */
    uint32_t        cap;       /* optional max items (0 = unbounded grow) */
    void           *ud;
} ig_list_store_desc_t;

/* Lifecycle & Reconciliation */
ig_list_store_t *ig_list_store_create(ig_ctx_t *ctx, const ig_list_store_desc_t *desc);
bool             ig_list_store_reconcile(ig_ctx_t *ctx, ig_list_store_t *store,
                                         const void *items, uint32_t count);
bool             ig_list_store_reconcile_json(ig_ctx_t *ctx, ig_list_store_t *store,
                                              ig_jval_t arr, ig_store_parse_json_fn parse_fn,
                                              void *parse_ud);
void             ig_list_store_clear(ig_ctx_t *ctx, ig_list_store_t *store);

/* Direct O(1) Store Queries & Aggregate Signals */
uint32_t         ig_list_store_count(const ig_list_store_t *store);
const void      *ig_list_store_at(const ig_list_store_t *store, uint32_t index);
const void      *ig_list_store_find(const ig_list_store_t *store, uint64_t key, uint32_t *out_index);
ig_sig_t         ig_list_store_count_sig(const ig_list_store_t *store); /* i32 */
ig_sig_t         ig_list_store_empty_sig(const ig_list_store_t *store); /* bool */
ig_sig_t         ig_list_store_order_sig(const ig_list_store_t *store); /* i32 (bumps on add/remove/reorder) */

/* ==================== Declarative Keyed Store View (IG_FOR_STORE / FOR_STORE) ==================== */

typedef struct {
    ig_list_store_t *store;
    uint64_t         key;
    ig_sig_t         index_sig; /* i32: live index across reorders & deletes */
    ig_sig_t         ver_sig;   /* i32: bumps ONLY when this row's bytes change */
} ig_store_row_t;

typedef void (*ig_store_mount_row_fn)(ig_ctx_t *ctx, const ig_store_row_t *row, void *ud);

typedef struct {
    ig_list_store_t       *store;
    ig_store_mount_row_fn  mount_row;
    void                  *ud;
    ig_edges_t             pad;
    ig_len_t               gap;
    ig_flex_dir_t          dir;
    bool                   wrap;
} ig_for_store_t;

ig_node_t   ig_for_store(ig_ctx_t *ctx, ig_node_t parent, const ig_for_store_t *spec);

/* Reactive & Click-Safe Row Field Accessors (auto-subscribe to row->ver_sig when inside memos/effects) */
const void *ig_store_row_get(ig_ctx_t *ctx, const ig_store_row_t *row);
int32_t     ig_store_row_index(ig_ctx_t *ctx, const ig_store_row_t *row);
ig_sig_t    ig_store_row_str(ig_ctx_t *ctx, const ig_store_row_t *row, size_t field_offset);
ig_sig_t    ig_store_row_bool(ig_ctx_t *ctx, const ig_store_row_t *row, size_t field_offset);
ig_sig_t    ig_store_row_i32(ig_ctx_t *ctx, const ig_store_row_t *row, size_t field_offset);
ig_sig_t    ig_store_row_f32(ig_ctx_t *ctx, const ig_store_row_t *row, size_t field_offset);

#define IG_FOR_STORE(...) ig_for_store(_ig_ctx, ig_builder_parent(_ig_ctx), (__VA_ARGS__))
#define IG_STORE_AT(store, T, idx) ((const T *)ig_list_store_at((store), (idx)))
#define IG_ROW_AT(ctx, row, T)     ((const T *)ig_store_row_get((ctx), (row)))

#ifdef __cplusplus
}
#endif

#endif /* IGNI_STORE_H */
