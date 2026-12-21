#ifndef IGNITE_UI_SIGNAL_H
#define IGNITE_UI_SIGNAL_H

#include "iui_types.h"
#include "iui_scene.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Owned Reactive Scopes ==================== */

typedef void (*iui_cleanup_fn)(void *ud);

iui_scope_t iui_scope_create(iui_ctx_t *ctx, iui_scope_t parent);
void        iui_scope_push(iui_ctx_t *ctx, iui_scope_t scope);
void        iui_scope_pop(iui_ctx_t *ctx);
iui_scope_t iui_scope_current(const iui_ctx_t *ctx);
void        iui_scope_dispose(iui_ctx_t *ctx, iui_scope_t scope);
bool        iui_scope_is_alive(const iui_ctx_t *ctx, iui_scope_t scope);
uint32_t    iui_scope_alive_count(const iui_ctx_t *ctx);
void        iui_on_cleanup(iui_ctx_t *ctx, iui_cleanup_fn fn, void *ud);

/* Scope-owned zero-initialized allocations: auto-freed when owning scope disposes */
void       *iui_scope_alloc(iui_ctx_t *ctx, size_t size);
void       *iui_scope_calloc(iui_ctx_t *ctx, size_t count, size_t size);

/* ==================== Scoped Context (Zero Globals / Zero Prop Drilling) ==================== */

typedef uint64_t iui_ctx_key_t;
#define IUI_CONTEXT_KEY(name_str) iui_hash_str(name_str)

void  iui_provide(iui_ctx_t *ctx, iui_ctx_key_t key, void *value);
void *iui_use_context(const iui_ctx_t *ctx, iui_ctx_key_t key);

/* ==================== Typed Reactive Signals ==================== */

typedef enum {
    IUI_VAL_BOOL = 0,
    IUI_VAL_I32,
    IUI_VAL_F32,
    IUI_VAL_RGBA,
    IUI_VAL_STR,
    IUI_VAL_PTR
} iui_val_kind_t;

/* Signal constructors (automatically owned by current scope) */
iui_sig_t iui_sig_bool(iui_ctx_t *ctx, bool initial);
iui_sig_t iui_sig_i32(iui_ctx_t *ctx, int32_t initial);
iui_sig_t iui_sig_f32(iui_ctx_t *ctx, float initial);
iui_sig_t iui_sig_rgba(iui_ctx_t *ctx, iui_rgba_t initial);
iui_sig_t iui_sig_str(iui_ctx_t *ctx, const char *initial);
iui_sig_t iui_sig_ptr(iui_ctx_t *ctx, void *initial);

bool      iui_sig_is_alive(const iui_ctx_t *ctx, iui_sig_t sig);
uint32_t  iui_sig_alive_count(const iui_ctx_t *ctx);

/* Signal getters (auto-subscribe active memo/effect unless inside iui_untrack) */
bool        iui_sig_get_bool(iui_ctx_t *ctx, iui_sig_t sig);
int32_t     iui_sig_get_i32(iui_ctx_t *ctx, iui_sig_t sig);
float       iui_sig_get_f32(iui_ctx_t *ctx, iui_sig_t sig);
iui_rgba_t  iui_sig_get_rgba(iui_ctx_t *ctx, iui_sig_t sig);
const char *iui_sig_get_str(iui_ctx_t *ctx, iui_sig_t sig);
void       *iui_sig_get_ptr(iui_ctx_t *ctx, iui_sig_t sig);

/* Signal setters (equality short-circuit: 0 downstream propagation if unchanged) */
bool iui_sig_set_bool(iui_ctx_t *ctx, iui_sig_t sig, bool v);
bool iui_sig_set_i32(iui_ctx_t *ctx, iui_sig_t sig, int32_t v);
bool iui_sig_set_f32(iui_ctx_t *ctx, iui_sig_t sig, float v);
bool iui_sig_set_rgba(iui_ctx_t *ctx, iui_sig_t sig, iui_rgba_t v);
bool iui_sig_set_str(iui_ctx_t *ctx, iui_sig_t sig, const char *v);
bool iui_sig_set_ptr(iui_ctx_t *ctx, iui_sig_t sig, void *v);
/* Force notification for in-place mutated ptr/list backing storage */
void iui_sig_notify(iui_ctx_t *ctx, iui_sig_t sig);

/* ==================== Compile-Time _Generic Typed Signals (ISO C11) ====================
 * Distinct zero-overhead wrappers around iui_sig_t enabling compile-time type-checked
 * iui_get(ctx, s) / iui_set(ctx, s, v) alongside the untyped iui_sig_t API.
 */
typedef struct { iui_sig_t sig; } iui_sig_bool_t;
typedef struct { iui_sig_t sig; } iui_sig_i32_t;
typedef struct { iui_sig_t sig; } iui_sig_f32_t;
typedef struct { iui_sig_t sig; } iui_sig_str_t;
typedef struct { iui_sig_t sig; } iui_sig_rgba_t;

static inline iui_sig_bool_t iui_tsig_bool(iui_ctx_t *ctx, bool initial) {
    iui_sig_bool_t s = { iui_sig_bool(ctx, initial) }; return s;
}
static inline iui_sig_i32_t iui_tsig_i32(iui_ctx_t *ctx, int32_t initial) {
    iui_sig_i32_t s = { iui_sig_i32(ctx, initial) }; return s;
}
static inline iui_sig_f32_t iui_tsig_f32(iui_ctx_t *ctx, float initial) {
    iui_sig_f32_t s = { iui_sig_f32(ctx, initial) }; return s;
}
static inline iui_sig_str_t iui_tsig_str(iui_ctx_t *ctx, const char *initial) {
    iui_sig_str_t s = { iui_sig_str(ctx, initial) }; return s;
}
static inline iui_sig_rgba_t iui_tsig_rgba(iui_ctx_t *ctx, iui_rgba_t initial) {
    iui_sig_rgba_t s = { iui_sig_rgba(ctx, initial) }; return s;
}

static inline bool        iui_tsig_get_bool(iui_ctx_t *ctx, iui_sig_bool_t s) { return iui_sig_get_bool(ctx, s.sig); }
static inline int32_t     iui_tsig_get_i32(iui_ctx_t *ctx, iui_sig_i32_t s)   { return iui_sig_get_i32(ctx, s.sig); }
static inline float       iui_tsig_get_f32(iui_ctx_t *ctx, iui_sig_f32_t s)   { return iui_sig_get_f32(ctx, s.sig); }
static inline const char *iui_tsig_get_str(iui_ctx_t *ctx, iui_sig_str_t s)   { return iui_sig_get_str(ctx, s.sig); }
static inline iui_rgba_t  iui_tsig_get_rgba(iui_ctx_t *ctx, iui_sig_rgba_t s) { return iui_sig_get_rgba(ctx, s.sig); }

static inline bool iui_tsig_set_bool(iui_ctx_t *ctx, iui_sig_bool_t s, bool v)       { return iui_sig_set_bool(ctx, s.sig, v); }
static inline bool iui_tsig_set_i32(iui_ctx_t *ctx, iui_sig_i32_t s, int32_t v)      { return iui_sig_set_i32(ctx, s.sig, v); }
static inline bool iui_tsig_set_f32(iui_ctx_t *ctx, iui_sig_f32_t s, float v)        { return iui_sig_set_f32(ctx, s.sig, v); }
static inline bool iui_tsig_set_str(iui_ctx_t *ctx, iui_sig_str_t s, const char *v)  { return iui_sig_set_str(ctx, s.sig, v); }
static inline bool iui_tsig_set_rgba(iui_ctx_t *ctx, iui_sig_rgba_t s, iui_rgba_t v) { return iui_sig_set_rgba(ctx, s.sig, v); }

#if !defined(__cplusplus)
#define iui_get(ctx, s) _Generic((s), \
    iui_sig_bool_t: iui_tsig_get_bool, \
    iui_sig_i32_t:  iui_tsig_get_i32,  \
    iui_sig_f32_t:  iui_tsig_get_f32,  \
    iui_sig_str_t:  iui_tsig_get_str,  \
    iui_sig_rgba_t: iui_tsig_get_rgba  \
)((ctx), (s))

#define iui_set(ctx, s, v) _Generic((s), \
    iui_sig_bool_t: iui_tsig_set_bool, \
    iui_sig_i32_t:  iui_tsig_set_i32,  \
    iui_sig_f32_t:  iui_tsig_set_f32,  \
    iui_sig_str_t:  iui_tsig_set_str,  \
    iui_sig_rgba_t: iui_tsig_set_rgba  \
)((ctx), (s), (v))
#endif

/* ==================== Glitch-Free Derived Memos ==================== */

typedef bool       (*iui_memo_bool_fn)(iui_ctx_t *ctx, void *ud);
typedef int32_t    (*iui_memo_i32_fn)(iui_ctx_t *ctx, void *ud);
typedef float      (*iui_memo_f32_fn)(iui_ctx_t *ctx, void *ud);
typedef iui_rgba_t (*iui_memo_rgba_fn)(iui_ctx_t *ctx, void *ud);
typedef void       (*iui_memo_str_fn)(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud);
typedef void      *(*iui_memo_ptr_fn)(iui_ctx_t *ctx, void *ud);

iui_sig_t iui_memo_bool(iui_ctx_t *ctx, iui_memo_bool_fn fn, void *ud);
iui_sig_t iui_memo_i32(iui_ctx_t *ctx, iui_memo_i32_fn fn, void *ud);
iui_sig_t iui_memo_f32(iui_ctx_t *ctx, iui_memo_f32_fn fn, void *ud);
iui_sig_t iui_memo_rgba(iui_ctx_t *ctx, iui_memo_rgba_fn fn, void *ud);
iui_sig_t iui_memo_str(iui_ctx_t *ctx, iui_memo_str_fn fn, void *ud);
iui_sig_t iui_memo_ptr(iui_ctx_t *ctx, iui_memo_ptr_fn fn, void *ud);

static inline iui_sig_bool_t iui_tmemo_bool(iui_ctx_t *ctx, iui_memo_bool_fn fn, void *ud) {
    iui_sig_bool_t s = { iui_memo_bool(ctx, fn, ud) }; return s;
}
static inline iui_sig_i32_t iui_tmemo_i32(iui_ctx_t *ctx, iui_memo_i32_fn fn, void *ud) {
    iui_sig_i32_t s = { iui_memo_i32(ctx, fn, ud) }; return s;
}
static inline iui_sig_f32_t iui_tmemo_f32(iui_ctx_t *ctx, iui_memo_f32_fn fn, void *ud) {
    iui_sig_f32_t s = { iui_memo_f32(ctx, fn, ud) }; return s;
}
static inline iui_sig_str_t iui_tmemo_str(iui_ctx_t *ctx, iui_memo_str_fn fn, void *ud) {
    iui_sig_str_t s = { iui_memo_str(ctx, fn, ud) }; return s;
}
static inline iui_sig_rgba_t iui_tmemo_rgba(iui_ctx_t *ctx, iui_memo_rgba_fn fn, void *ud) {
    iui_sig_rgba_t s = { iui_memo_rgba(ctx, fn, ud) }; return s;
}

/* ==================== Reactive Effects, Batching & Untracking ==================== */

typedef void (*iui_effect_fn)(iui_ctx_t *ctx, void *ud);

iui_effect_t iui_effect_create(iui_ctx_t *ctx, iui_effect_fn fn, void *ud);
void         iui_effect_dispose(iui_ctx_t *ctx, iui_effect_t eff);
bool         iui_effect_is_alive(const iui_ctx_t *ctx, iui_effect_t eff);
uint32_t     iui_effect_alive_count(const iui_ctx_t *ctx);

void iui_batch_begin(iui_ctx_t *ctx);
void iui_batch_end(iui_ctx_t *ctx);
void iui_reactive_flush(iui_ctx_t *ctx);

void iui_untrack_begin(iui_ctx_t *ctx);
void iui_untrack_end(iui_ctx_t *ctx);
void iui_untrack_call(iui_ctx_t *ctx, iui_effect_fn fn, void *ud);

#define IUI_PP_CAT_(a, b) a##b
#define IUI_PP_CAT(a, b)  IUI_PP_CAT_(a, b)

#define IUI_BATCH(ctx) \
    for (int IUI_PP_CAT(_iui_b_, __LINE__) = (iui_batch_begin((ctx)), 0); \
         IUI_PP_CAT(_iui_b_, __LINE__) == 0; \
         iui_batch_end((ctx)), IUI_PP_CAT(_iui_b_, __LINE__) = 1)

#define IUI_UNTRACK(ctx) \
    for (int IUI_PP_CAT(_iui_u_, __LINE__) = (iui_untrack_begin((ctx)), 0); \
         IUI_PP_CAT(_iui_u_, __LINE__) == 0; \
         iui_untrack_end((ctx)), IUI_PP_CAT(_iui_u_, __LINE__) = 1)

/* ==================== Direct Node Property Bindings ====================
 * Paint-only bindings mark ONLY IUI_DIRTY_PAINT (0 layout work!).
 */
iui_effect_t iui_bind_text(iui_ctx_t *ctx, iui_node_t node, iui_sig_t str_sig);
iui_effect_t iui_bind_bg_color(iui_ctx_t *ctx, iui_node_t node, iui_sig_t rgba_sig);
iui_effect_t iui_bind_fg_color(iui_ctx_t *ctx, iui_node_t node, iui_sig_t rgba_sig);
iui_effect_t iui_bind_opacity(iui_ctx_t *ctx, iui_node_t node, iui_sig_t f32_sig);
iui_effect_t iui_bind_translate_x(iui_ctx_t *ctx, iui_node_t node, iui_sig_t f32_sig);
iui_effect_t iui_bind_translate_y(iui_ctx_t *ctx, iui_node_t node, iui_sig_t f32_sig);
iui_effect_t iui_bind_scale(iui_ctx_t *ctx, iui_node_t node, iui_sig_t f32_sig);
iui_effect_t iui_bind_rotate(iui_ctx_t *ctx, iui_node_t node, iui_sig_t f32_sig);
iui_effect_t iui_bind_width_rem(iui_ctx_t *ctx, iui_node_t node, iui_sig_t f32_sig);
iui_effect_t iui_bind_height_rem(iui_ctx_t *ctx, iui_node_t node, iui_sig_t f32_sig);
iui_effect_t iui_bind_visible(iui_ctx_t *ctx, iui_node_t node, iui_sig_t bool_sig);

/* ==================== Solid-Style Control Flow ==================== */

typedef void     (*iui_mount_fn)(iui_ctx_t *ctx, iui_node_t parent, void *ud);
typedef uint32_t (*iui_list_count_fn)(const void *list_ptr, void *ud);
typedef uint64_t (*iui_list_key_fn)(const void *list_ptr, uint32_t index, void *ud);
typedef void     (*iui_mount_row_fn)(iui_ctx_t *ctx, iui_node_t parent, uint64_t key,
                                     iui_sig_t index_sig, void *ud);

/* Conditional mount: swaps child scope ONLY when boolean flips */
iui_node_t iui_show(iui_ctx_t *ctx, iui_node_t parent, iui_sig_t cond_sig,
                    iui_mount_fn mount_then, iui_mount_fn mount_else, void *ud);

/* Reactive slot: cleanly disposes prior child scope & re-mounts whenever dep_sig changes */
iui_node_t iui_reactive_slot(iui_ctx_t *ctx, iui_node_t parent, iui_sig_t dep_sig,
                             iui_mount_fn mount_fn, void *ud);

/* Multi-branch switch/match */
typedef struct {
    int32_t      match_val;
    bool         is_default;
    iui_mount_fn mount_fn;
    void        *ud;
} iui_switch_case_t;

iui_node_t iui_switch(iui_ctx_t *ctx, iui_node_t parent, iui_sig_t key_sig,
                      const iui_switch_case_t *cases, uint32_t case_count);

/* Keyed 64-bit list reconciler: mounts each key once, moves/disposes only changed keys */
iui_node_t iui_for(iui_ctx_t *ctx, iui_node_t parent, iui_sig_t list_sig,
                   iui_list_count_fn count_fn, iui_list_key_fn key_fn,
                   iui_mount_row_fn mount_row, void *ud);

/* O(visible) virtualized viewport for 100,000+ rows at 144Hz */
typedef uint64_t (*iui_virt_key_fn)(uint32_t index, void *ud);
typedef void     (*iui_virt_mount_row_fn)(iui_ctx_t *ctx, iui_node_t row_container,
                                          uint32_t index, uint64_t key, void *ud);

typedef struct iui_virtual_list iui_virtual_list_t;

iui_virtual_list_t *iui_virtual_list_create(iui_ctx_t *ctx, iui_node_t scroll_parent,
                                            iui_sig_t total_count_sig, float row_height_rem,
                                            uint32_t overscan, iui_virt_key_fn key_fn,
                                            iui_virt_mount_row_fn mount_row, void *ud);
void                iui_virtual_list_sync(iui_ctx_t *ctx, iui_virtual_list_t *vl);
uint32_t            iui_virtual_list_mounted_count(const iui_virtual_list_t *vl);
uint32_t            iui_virtual_list_first_visible(const iui_virtual_list_t *vl);
uint32_t            iui_virtual_list_last_visible(const iui_virtual_list_t *vl);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_SIGNAL_H */
