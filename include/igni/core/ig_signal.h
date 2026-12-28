#ifndef IGNI_SIGNAL_H
#define IGNI_SIGNAL_H

#include <stdarg.h>
#include "ig_types.h"
#include "ig_scene.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Owned Reactive Scopes ==================== */

typedef void (*ig_cleanup_fn)(void *ud);

ig_scope_t ig_scope_create(ig_ctx_t *ctx, ig_scope_t parent);
void        ig_scope_push(ig_ctx_t *ctx, ig_scope_t scope);
void        ig_scope_pop(ig_ctx_t *ctx);
ig_scope_t ig_scope_current(const ig_ctx_t *ctx);
ig_scope_t ig_scope_root(const ig_ctx_t *ctx);
void        ig_scope_dispose(ig_ctx_t *ctx, ig_scope_t scope);
bool        ig_scope_is_alive(const ig_ctx_t *ctx, ig_scope_t scope);
uint32_t    ig_scope_alive_count(const ig_ctx_t *ctx);
void        ig_on_cleanup(ig_ctx_t *ctx, ig_cleanup_fn fn, void *ud);

/* Scope-owned zero-initialized allocations: auto-freed when owning scope disposes */
void       *ig_scope_alloc(ig_ctx_t *ctx, size_t size);
void       *ig_scope_calloc(ig_ctx_t *ctx, size_t count, size_t size);

/* ==================== Scoped Context (Zero Globals / Zero Prop Drilling) ==================== */

typedef uint64_t ig_ctx_key_t;
#define IG_CONTEXT_KEY(name_str) ig_hash_str(name_str)

void  ig_provide(ig_ctx_t *ctx, ig_ctx_key_t key, void *value);
void *ig_use_context(const ig_ctx_t *ctx, ig_ctx_key_t key);

/* ==================== Typed Reactive Signals ==================== */

typedef enum {
    IG_VAL_BOOL = 0,
    IG_VAL_I32,
    IG_VAL_F32,
    IG_VAL_RGBA,
    IG_VAL_STR,
    IG_VAL_PTR
} ig_val_kind_t;

/* Signal constructors (automatically owned by current scope) */
ig_sig_t ig_sig_bool(ig_ctx_t *ctx, bool initial);
ig_sig_t ig_sig_i32(ig_ctx_t *ctx, int32_t initial);
ig_sig_t ig_sig_f32(ig_ctx_t *ctx, float initial);
ig_sig_t ig_sig_rgba(ig_ctx_t *ctx, ig_rgba_t initial);
ig_sig_t ig_sig_str(ig_ctx_t *ctx, const char *initial);
ig_sig_t ig_sig_ptr(ig_ctx_t *ctx, void *initial);

bool      ig_sig_is_alive(const ig_ctx_t *ctx, ig_sig_t sig);
uint32_t  ig_sig_alive_count(const ig_ctx_t *ctx);

/* Signal getters (auto-subscribe active memo/effect unless inside ig_untrack) */
bool        ig_sig_get_bool(ig_ctx_t *ctx, ig_sig_t sig);
int32_t     ig_sig_get_i32(ig_ctx_t *ctx, ig_sig_t sig);
float       ig_sig_get_f32(ig_ctx_t *ctx, ig_sig_t sig);
ig_rgba_t  ig_sig_get_rgba(ig_ctx_t *ctx, ig_sig_t sig);
const char *ig_sig_get_str(ig_ctx_t *ctx, ig_sig_t sig);
void       *ig_sig_get_ptr(ig_ctx_t *ctx, ig_sig_t sig);

/* Signal setters (equality short-circuit: 0 downstream propagation if unchanged) */
bool ig_sig_set_bool(ig_ctx_t *ctx, ig_sig_t sig, bool v);
bool ig_sig_set_i32(ig_ctx_t *ctx, ig_sig_t sig, int32_t v);
bool ig_sig_set_f32(ig_ctx_t *ctx, ig_sig_t sig, float v);
bool ig_sig_set_rgba(ig_ctx_t *ctx, ig_sig_t sig, ig_rgba_t v);
bool ig_sig_set_str(ig_ctx_t *ctx, ig_sig_t sig, const char *v);
bool ig_sig_set_ptr(ig_ctx_t *ctx, ig_sig_t sig, void *v);
/* Zero-ceremony printf-style formatting straight into string signals (stack-first <=256 B,
 * equality short-circuit via ig_sig_set_str: 0 observer notifications & 0 dirty flags if unchanged) */
#if defined(__GNUC__) || defined(__clang__)
#define IG_PRINTF_ATTR_(fmt_i, arg_i) __attribute__((format(printf, fmt_i, arg_i)))
#else
#define IG_PRINTF_ATTR_(fmt_i, arg_i)
#endif
bool ig_sig_vfmt(ig_ctx_t *ctx, ig_sig_t sig, const char *fmt, va_list ap);
bool ig_sig_fmt(ig_ctx_t *ctx, ig_sig_t sig, const char *fmt, ...) IG_PRINTF_ATTR_(3, 4);
/* Force notification for in-place mutated ptr/list backing storage */
void ig_sig_notify(ig_ctx_t *ctx, ig_sig_t sig);

/* ==================== Compile-Time _Generic Typed Signals (ISO C11) ====================
 * Distinct zero-overhead wrappers around ig_sig_t enabling compile-time type-checked
 * ig_get(ctx, s) / ig_set(ctx, s, v) alongside the untyped ig_sig_t API.
 */
typedef struct { ig_sig_t sig; } ig_sig_bool_t;
typedef struct { ig_sig_t sig; } ig_sig_i32_t;
typedef struct { ig_sig_t sig; } ig_sig_f32_t;
typedef struct { ig_sig_t sig; } ig_sig_str_t;
typedef struct { ig_sig_t sig; } ig_sig_rgba_t;

static inline ig_sig_bool_t ig_tsig_bool(ig_ctx_t *ctx, bool initial) {
    ig_sig_bool_t s = { ig_sig_bool(ctx, initial) }; return s;
}
static inline ig_sig_i32_t ig_tsig_i32(ig_ctx_t *ctx, int32_t initial) {
    ig_sig_i32_t s = { ig_sig_i32(ctx, initial) }; return s;
}
static inline ig_sig_f32_t ig_tsig_f32(ig_ctx_t *ctx, float initial) {
    ig_sig_f32_t s = { ig_sig_f32(ctx, initial) }; return s;
}
static inline ig_sig_str_t ig_tsig_str(ig_ctx_t *ctx, const char *initial) {
    ig_sig_str_t s = { ig_sig_str(ctx, initial) }; return s;
}
static inline ig_sig_rgba_t ig_tsig_rgba(ig_ctx_t *ctx, ig_rgba_t initial) {
    ig_sig_rgba_t s = { ig_sig_rgba(ctx, initial) }; return s;
}

static inline bool        ig_tsig_get_bool(ig_ctx_t *ctx, ig_sig_bool_t s) { return ig_sig_get_bool(ctx, s.sig); }
static inline int32_t     ig_tsig_get_i32(ig_ctx_t *ctx, ig_sig_i32_t s)   { return ig_sig_get_i32(ctx, s.sig); }
static inline float       ig_tsig_get_f32(ig_ctx_t *ctx, ig_sig_f32_t s)   { return ig_sig_get_f32(ctx, s.sig); }
static inline const char *ig_tsig_get_str(ig_ctx_t *ctx, ig_sig_str_t s)   { return ig_sig_get_str(ctx, s.sig); }
static inline ig_rgba_t  ig_tsig_get_rgba(ig_ctx_t *ctx, ig_sig_rgba_t s) { return ig_sig_get_rgba(ctx, s.sig); }

static inline bool ig_tsig_set_bool(ig_ctx_t *ctx, ig_sig_bool_t s, bool v)       { return ig_sig_set_bool(ctx, s.sig, v); }
static inline bool ig_tsig_set_i32(ig_ctx_t *ctx, ig_sig_i32_t s, int32_t v)      { return ig_sig_set_i32(ctx, s.sig, v); }
static inline bool ig_tsig_set_f32(ig_ctx_t *ctx, ig_sig_f32_t s, float v)        { return ig_sig_set_f32(ctx, s.sig, v); }
static inline bool ig_tsig_set_str(ig_ctx_t *ctx, ig_sig_str_t s, const char *v)  { return ig_sig_set_str(ctx, s.sig, v); }
static inline bool ig_tsig_set_rgba(ig_ctx_t *ctx, ig_sig_rgba_t s, ig_rgba_t v) { return ig_sig_set_rgba(ctx, s.sig, v); }
static inline bool ig_tsig_fmt(ig_ctx_t *ctx, ig_sig_str_t s, const char *fmt, ...) IG_PRINTF_ATTR_(3, 4);
static inline bool ig_tsig_fmt(ig_ctx_t *ctx, ig_sig_str_t s, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    bool changed = ig_sig_vfmt(ctx, s.sig, fmt, ap);
    va_end(ap);
    return changed;
}

#if !defined(__cplusplus)
static inline ig_sig_t ig_sig_unwrap_raw_(ig_sig_t s)       { return s; }
static inline ig_sig_t ig_sig_unwrap_bool_(ig_sig_bool_t s) { return s.sig; }
static inline ig_sig_t ig_sig_unwrap_i32_(ig_sig_i32_t s)   { return s.sig; }
static inline ig_sig_t ig_sig_unwrap_f32_(ig_sig_f32_t s)   { return s.sig; }
static inline ig_sig_t ig_sig_unwrap_str_(ig_sig_str_t s)   { return s.sig; }
static inline ig_sig_t ig_sig_unwrap_rgba_(ig_sig_rgba_t s) { return s.sig; }

#define IG_SIG(s) _Generic((s), \
    ig_sig_t:      ig_sig_unwrap_raw_, \
    ig_sig_bool_t: ig_sig_unwrap_bool_, \
    ig_sig_i32_t:  ig_sig_unwrap_i32_, \
    ig_sig_f32_t:  ig_sig_unwrap_f32_, \
    ig_sig_str_t:  ig_sig_unwrap_str_, \
    ig_sig_rgba_t: ig_sig_unwrap_rgba_ \
)((s))

#define ig_get(ctx, s) _Generic((s), \
    ig_sig_bool_t: ig_tsig_get_bool, \
    ig_sig_i32_t:  ig_tsig_get_i32,  \
    ig_sig_f32_t:  ig_tsig_get_f32,  \
    ig_sig_str_t:  ig_tsig_get_str,  \
    ig_sig_rgba_t: ig_tsig_get_rgba  \
)((ctx), (s))

#define ig_set(ctx, s, v) _Generic((s), \
    ig_sig_bool_t: ig_tsig_set_bool, \
    ig_sig_i32_t:  ig_tsig_set_i32,  \
    ig_sig_f32_t:  ig_tsig_set_f32,  \
    ig_sig_str_t:  ig_tsig_set_str,  \
    ig_sig_rgba_t: ig_tsig_set_rgba  \
)((ctx), (s), (v))
#endif

/* ==================== Glitch-Free Derived Memos ==================== */

typedef bool       (*ig_memo_bool_fn)(ig_ctx_t *ctx, void *ud);
typedef int32_t    (*ig_memo_i32_fn)(ig_ctx_t *ctx, void *ud);
typedef float      (*ig_memo_f32_fn)(ig_ctx_t *ctx, void *ud);
typedef ig_rgba_t (*ig_memo_rgba_fn)(ig_ctx_t *ctx, void *ud);
typedef void       (*ig_memo_str_fn)(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud);
typedef void      *(*ig_memo_ptr_fn)(ig_ctx_t *ctx, void *ud);

ig_sig_t ig_memo_bool(ig_ctx_t *ctx, ig_memo_bool_fn fn, void *ud);
ig_sig_t ig_memo_i32(ig_ctx_t *ctx, ig_memo_i32_fn fn, void *ud);
ig_sig_t ig_memo_f32(ig_ctx_t *ctx, ig_memo_f32_fn fn, void *ud);
ig_sig_t ig_memo_rgba(ig_ctx_t *ctx, ig_memo_rgba_fn fn, void *ud);
ig_sig_t ig_memo_str(ig_ctx_t *ctx, ig_memo_str_fn fn, void *ud);
ig_sig_t ig_memo_ptr(ig_ctx_t *ctx, ig_memo_ptr_fn fn, void *ud);

static inline ig_sig_bool_t ig_tmemo_bool(ig_ctx_t *ctx, ig_memo_bool_fn fn, void *ud) {
    ig_sig_bool_t s = { ig_memo_bool(ctx, fn, ud) }; return s;
}
static inline ig_sig_i32_t ig_tmemo_i32(ig_ctx_t *ctx, ig_memo_i32_fn fn, void *ud) {
    ig_sig_i32_t s = { ig_memo_i32(ctx, fn, ud) }; return s;
}
static inline ig_sig_f32_t ig_tmemo_f32(ig_ctx_t *ctx, ig_memo_f32_fn fn, void *ud) {
    ig_sig_f32_t s = { ig_memo_f32(ctx, fn, ud) }; return s;
}
static inline ig_sig_str_t ig_tmemo_str(ig_ctx_t *ctx, ig_memo_str_fn fn, void *ud) {
    ig_sig_str_t s = { ig_memo_str(ctx, fn, ud) }; return s;
}
static inline ig_sig_rgba_t ig_tmemo_rgba(ig_ctx_t *ctx, ig_memo_rgba_fn fn, void *ud) {
    ig_sig_rgba_t s = { ig_memo_rgba(ctx, fn, ud) }; return s;
}

/* Lightweight zero-churn reactive string formatting & derived combinator memos */
ig_sig_t ig_memo_fmt_i32(ig_ctx_t *ctx, ig_sig_t i32_sig, const char *fmt);
ig_sig_t ig_memo_fmt_f32(ig_ctx_t *ctx, ig_sig_t f32_sig, const char *fmt);
ig_sig_t ig_memo_fmt_bool(ig_ctx_t *ctx, ig_sig_t bool_sig,
                          const char *true_str, const char *false_str);
ig_sig_t ig_fmt_sig(ig_ctx_t *ctx, ig_sig_t src_sig, const char *fmt);

/* 1-line SolidJS-style derived signal combinators (0 custom callbacks, dead-code-stripped) */
ig_sig_t ig_memo_not(ig_ctx_t *ctx, ig_sig_t bool_sig);
ig_sig_t ig_memo_and(ig_ctx_t *ctx, ig_sig_t a_bool_sig, ig_sig_t b_bool_sig);
ig_sig_t ig_memo_or(ig_ctx_t *ctx, ig_sig_t a_bool_sig, ig_sig_t b_bool_sig);
ig_sig_t ig_memo_eq_i32(ig_ctx_t *ctx, ig_sig_t i32_sig, int32_t match_val);
ig_sig_t ig_memo_eq_sig_i32(ig_ctx_t *ctx, ig_sig_t a_i32_sig, ig_sig_t b_i32_sig);
ig_sig_t ig_memo_eq_str(ig_ctx_t *ctx, ig_sig_t str_sig, const char *literal);
ig_sig_t ig_memo_eq_sig_str(ig_ctx_t *ctx, ig_sig_t a_str_sig, ig_sig_t b_str_sig);
ig_sig_t ig_memo_select_i32(ig_ctx_t *ctx, ig_sig_t cond_bool_sig, int32_t true_val, int32_t false_val);
ig_sig_t ig_memo_select_str(ig_ctx_t *ctx, ig_sig_t cond_bool_sig, const char *true_str, const char *false_str);
ig_sig_t ig_memo_select_rgba(ig_ctx_t *ctx, ig_sig_t cond_bool_sig, ig_rgba_t true_col, ig_rgba_t false_col);

static inline ig_sig_str_t ig_tmemo_fmt_i32(ig_ctx_t *ctx, ig_sig_i32_t s, const char *fmt) {
    ig_sig_str_t out = { ig_memo_fmt_i32(ctx, s.sig, fmt) }; return out;
}
static inline ig_sig_str_t ig_tmemo_fmt_f32(ig_ctx_t *ctx, ig_sig_f32_t s, const char *fmt) {
    ig_sig_str_t out = { ig_memo_fmt_f32(ctx, s.sig, fmt) }; return out;
}
static inline ig_sig_str_t ig_tmemo_fmt_bool(ig_ctx_t *ctx, ig_sig_bool_t s,
                                             const char *true_str, const char *false_str) {
    ig_sig_str_t out = { ig_memo_fmt_bool(ctx, s.sig, true_str, false_str) }; return out;
}

/* ==================== Reactive Effects, Batching & Untracking ==================== */

typedef void (*ig_effect_fn)(ig_ctx_t *ctx, void *ud);

ig_effect_t ig_effect_create(ig_ctx_t *ctx, ig_effect_fn fn, void *ud);
void         ig_effect_dispose(ig_ctx_t *ctx, ig_effect_t eff);
bool         ig_effect_is_alive(const ig_ctx_t *ctx, ig_effect_t eff);
uint32_t     ig_effect_alive_count(const ig_ctx_t *ctx);

void ig_batch_begin(ig_ctx_t *ctx);
void ig_batch_end(ig_ctx_t *ctx);
void ig_reactive_flush(ig_ctx_t *ctx);

void ig_untrack_begin(ig_ctx_t *ctx);
void ig_untrack_end(ig_ctx_t *ctx);
void ig_untrack_call(ig_ctx_t *ctx, ig_effect_fn fn, void *ud);

#define IG_PP_CAT_(a, b) a##b
#define IG_PP_CAT(a, b)  IG_PP_CAT_(a, b)

#define IG_BATCH(ctx) \
    for (int IG_PP_CAT(_ig_b_, __LINE__) = (ig_batch_begin((ctx)), 0); \
         IG_PP_CAT(_ig_b_, __LINE__) == 0; \
         ig_batch_end((ctx)), IG_PP_CAT(_ig_b_, __LINE__) = 1)

#define IG_UNTRACK(ctx) \
    for (int IG_PP_CAT(_ig_u_, __LINE__) = (ig_untrack_begin((ctx)), 0); \
         IG_PP_CAT(_ig_u_, __LINE__) == 0; \
         ig_untrack_end((ctx)), IG_PP_CAT(_ig_u_, __LINE__) = 1)

/* ==================== Direct Node Property Bindings ====================
 * Paint-only bindings mark ONLY IG_DIRTY_PAINT (0 layout work!).
 */
ig_effect_t ig_bind_text(ig_ctx_t *ctx, ig_node_t node, ig_sig_t str_sig);
ig_effect_t ig_bind_bg_color(ig_ctx_t *ctx, ig_node_t node, ig_sig_t rgba_sig);
ig_effect_t ig_bind_fg_color(ig_ctx_t *ctx, ig_node_t node, ig_sig_t rgba_sig);
ig_effect_t ig_bind_opacity(ig_ctx_t *ctx, ig_node_t node, ig_sig_t f32_sig);
ig_effect_t ig_bind_translate_x(ig_ctx_t *ctx, ig_node_t node, ig_sig_t f32_sig);
ig_effect_t ig_bind_translate_y(ig_ctx_t *ctx, ig_node_t node, ig_sig_t f32_sig);
ig_effect_t ig_bind_scale(ig_ctx_t *ctx, ig_node_t node, ig_sig_t f32_sig);
ig_effect_t ig_bind_rotate(ig_ctx_t *ctx, ig_node_t node, ig_sig_t f32_sig);
ig_effect_t ig_bind_width_rem(ig_ctx_t *ctx, ig_node_t node, ig_sig_t f32_sig);
ig_effect_t ig_bind_height_rem(ig_ctx_t *ctx, ig_node_t node, ig_sig_t f32_sig);
ig_effect_t ig_bind_visible(ig_ctx_t *ctx, ig_node_t node, ig_sig_t bool_sig);
ig_effect_t ig_bind_icon(ig_ctx_t *ctx, ig_node_t node, ig_sig_t i32_sig);
ig_effect_t ig_bind_accent(ig_ctx_t *ctx, ig_node_t node, ig_sig_t rgba_sig);

/* ==================== Solid-Style Control Flow ==================== */

typedef void     (*ig_mount_fn)(ig_ctx_t *ctx, ig_node_t parent, void *ud);
typedef uint32_t (*ig_list_count_fn)(const void *list_ptr, void *ud);
typedef uint64_t (*ig_list_key_fn)(const void *list_ptr, uint32_t index, void *ud);
typedef void     (*ig_mount_row_fn)(ig_ctx_t *ctx, ig_node_t parent, uint64_t key,
                                     ig_sig_t index_sig, void *ud);

/* Conditional mount: swaps child scope ONLY when boolean flips */
ig_node_t ig_show(ig_ctx_t *ctx, ig_node_t parent, ig_sig_t cond_sig,
                    ig_mount_fn mount_then, ig_mount_fn mount_else, void *ud);

/* Reactive slot: cleanly disposes prior child scope & re-mounts whenever dep_sig changes */
ig_node_t ig_reactive_slot(ig_ctx_t *ctx, ig_node_t parent, ig_sig_t dep_sig,
                             ig_mount_fn mount_fn, void *ud);

/* Multi-branch switch/match */
typedef struct {
    int32_t      match_val;
    bool         is_default;
    ig_mount_fn mount_fn;
    void        *ud;
} ig_switch_case_t;

ig_node_t ig_switch(ig_ctx_t *ctx, ig_node_t parent, ig_sig_t key_sig,
                      const ig_switch_case_t *cases, uint32_t case_count);

/* Keyed 64-bit list reconciler: mounts each key once, moves/disposes only changed keys */
ig_node_t ig_for(ig_ctx_t *ctx, ig_node_t parent, ig_sig_t list_sig,
                   ig_list_count_fn count_fn, ig_list_key_fn key_fn,
                   ig_mount_row_fn mount_row, void *ud);

/* O(visible) virtualized viewport for 100,000+ rows at 144Hz */
typedef uint64_t (*ig_virt_key_fn)(uint32_t index, void *ud);
typedef void     (*ig_virt_mount_row_fn)(ig_ctx_t *ctx, ig_node_t row_container,
                                          uint32_t index, uint64_t key, void *ud);

typedef struct ig_virtual_list ig_virtual_list_t;

ig_virtual_list_t *ig_virtual_list_create(ig_ctx_t *ctx, ig_node_t scroll_parent,
                                            ig_sig_t total_count_sig, float row_height_rem,
                                            uint32_t overscan, ig_virt_key_fn key_fn,
                                            ig_virt_mount_row_fn mount_row, void *ud);
void                ig_virtual_list_sync(ig_ctx_t *ctx, ig_virtual_list_t *vl);
uint32_t            ig_virtual_list_mounted_count(const ig_virtual_list_t *vl);
uint32_t            ig_virtual_list_first_visible(const ig_virtual_list_t *vl);
uint32_t            ig_virtual_list_last_visible(const ig_virtual_list_t *vl);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_SIGNAL_H */
