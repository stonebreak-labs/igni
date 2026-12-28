#ifndef IGNI_RESOURCE_H
#define IGNI_RESOURCE_H

#include "ig_types.h"
#include "ig_scene.h"
#include "ig_signal.h"
#include "ig_event.h"
#include "ig_builder.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Transport-Agnostic Async Resource (Pure ISO C11) ====================
 * SolidJS `createResource`-style reactive async primitive built on top of `ig_async_post`.
 * ZERO HTTP, TLS, socket, or POSIX dependencies in core — plugs into any background worker,
 * native IPC/socket/file thread, or browser fetch() callback.
 *
 * Guarantees:
 * - Stale-while-revalidate state machine: IDLE -> LOADING -> READY -> REFRESHING -> ERROR
 * - Monotonic request generation token: stale out-of-order completions are safely discarded
 * - Automatic ig_scope_t cleanup: disposing a route/view mid-flight cancels pending
 *   completions with 0 UAF and 0 leaks (generational scope validation before dereference)
 * - Dead-code strips to 0 B when unused.
 */

enum {
    IG_RES_IDLE = 0,
    IG_RES_LOADING,
    IG_RES_READY,
    IG_RES_REFRESHING, /* stale-while-revalidate: previous data remains readable while refetching */
    IG_RES_ERROR
};
typedef uint8_t ig_res_state_t;

typedef struct ig_resource ig_resource_t;

typedef void (*ig_res_data_free_fn)(void *data, void *ud);

/* Value-type completion token passed to fetchers; safe to pass across threads to
 * ig_resource_resolve() / ig_resource_reject() without touching UI state directly. */
typedef struct {
    ig_ctx_t           *ctx;
    ig_resource_t      *res;
    uint64_t            token;
    uint64_t            res_id;
    ig_scope_t          scope;
    ig_res_data_free_fn default_free_fn;
    void               *default_free_ud;
} ig_res_req_t;

typedef void (*ig_res_fetch_fn)(ig_ctx_t *ctx, ig_res_req_t req, void *ud);

typedef bool (*ig_res_is_empty_fn)(const void *data, void *ud);

typedef struct {
    ig_sig_t            source_sig;             /* optional reactive trigger signal (any type); refetches on change */
    ig_res_fetch_fn     fetch;                  /* transport-agnostic fetcher calling ig_resource_resolve/reject */
    ig_res_data_free_fn free_data;              /* optional default destructor for resolved payloads */
    void               *free_ud;                /* optional user data for default free_data */
    void               *ud;                     /* user data passed to fetch() and is_empty() */
    bool                lazy;                   /* true = start in IG_RES_IDLE until refetch() or source change */
    uint32_t            debounce_ms;            /* >0: coalesce rapid source_sig changes via scope-owned timer */
    bool                clear_on_source_change; /* true: clear stale data & enter LOADING when source_sig changes */
    uint8_t             cache_cap;              /* >0 (up to 16): built-in LRU cache keyed by source_sig (0ms tab switch!) */
    bool                revalidate_on_hit;      /* true: serve cached key immediately in REFRESHING and revalidate silently */
    ig_res_is_empty_fn  is_empty;               /* optional emptiness predicate for IG_RESOURCE_VIEW */
} ig_resource_desc_t;

/* Lifecycle (automatically owned by active ig_scope_t) */
ig_resource_t *ig_resource_create(ig_ctx_t *ctx, const ig_resource_desc_t *desc);
void           ig_resource_refetch(ig_ctx_t *ctx, ig_resource_t *res);
void           ig_resource_cancel(ig_ctx_t *ctx, ig_resource_t *res);
void           ig_resource_mutate(ig_ctx_t *ctx, ig_resource_t *res, void *new_data,
                                  ig_res_data_free_fn free_fn, void *free_ud);

/* Completion APIs (safe to call from background worker threads or synchronously; posts via ig_async_post) */
bool           ig_resource_resolve(ig_res_req_t req, void *data,
                                   ig_res_data_free_fn free_fn, void *free_ud);
bool           ig_resource_reject(ig_res_req_t req, const char *err_msg);

/* Reactive signals for declarative UI bindings */
ig_sig_t       ig_resource_state_sig(const ig_resource_t *res);   /* i32 (ig_res_state_t) */
ig_sig_t       ig_resource_loading_sig(const ig_resource_t *res); /* bool (LOADING || REFRESHING) */
ig_sig_t       ig_resource_error_sig(const ig_resource_t *res);   /* str ("" when no error) */
ig_sig_t       ig_resource_version_sig(const ig_resource_t *res); /* i32 (bumps on resolve/reject/mutate) */

/* Convenience reactive getters (auto-subscribe active memos/effects) */
ig_res_state_t ig_resource_state(ig_ctx_t *ctx, const ig_resource_t *res);
bool           ig_resource_loading(ig_ctx_t *ctx, const ig_resource_t *res);
const char    *ig_resource_error(ig_ctx_t *ctx, const ig_resource_t *res);
void          *ig_resource_data(ig_ctx_t *ctx, const ig_resource_t *res);
bool           ig_resource_has_data(const ig_resource_t *res);
bool           ig_resource_is_empty(ig_ctx_t *ctx, const ig_resource_t *res);
uint64_t       ig_resource_active_token(const ig_resource_t *res);

/* ==================== Loading & Status Components (WCAG 2.2 AA+, rem, Reduced Motion) ==================== */

/* 1. Skeleton Placeholder (text / rect / circle; freezes calmly under prefers-reduced-motion) */
enum {
    IG_SKELETON_RECT = 0,
    IG_SKELETON_TEXT,
    IG_SKELETON_CIRCLE
};
typedef uint8_t ig_skeleton_kind_t;

typedef struct {
    const char        *a11y_label; /* optional status label (when unset or decorative=true, aria-hidden) */
    ig_len_t           w;          /* default: 100% for RECT/TEXT, 2.5rem for CIRCLE */
    ig_len_t           h;          /* default: 3.5rem for RECT, 0.9rem/line for TEXT, w for CIRCLE */
    uint32_t           lines;      /* for IG_SKELETON_TEXT: line count (default 3; last line 72% width) */
    float              radius_rem; /* optional override radius in rem */
    ig_sig_t           active_sig; /* optional bool signal gating shimmer animation */
    ig_skeleton_kind_t kind;       /* IG_SKELETON_RECT (default), TEXT, CIRCLE */
    bool               decorative; /* true = hide from a11y tree (also default when a11y_label unset) */
} ig_skeleton_t;

ig_node_t ig_build_skeleton(ig_ctx_t *ctx, const ig_skeleton_t *spec);

/* 2. Vector Arc Spinner (4x MSAA via ig_on_frame, reduced-motion safe, accessible status role) */
typedef struct {
    const char *label;      /* optional visible text label beside spinner */
    const char *a11y_label; /* default "Loading" */
    float       size_rem;   /* default 1.75rem */
    float       stroke_px;  /* default 2.5px */
    ig_sig_t    active_sig; /* optional bool signal gating spin animation */
    ig_tone_t   tone;       /* default IG_TONE_ACCENT */
} ig_spinner_t;

ig_node_t ig_build_spinner(ig_ctx_t *ctx, const ig_spinner_t *spec);

/* 3. Accessible Live-Region Alert Banner (info / success / warning / error, optional dismiss) */
enum {
    IG_ALERT_INFO = 0,
    IG_ALERT_SUCCESS,
    IG_ALERT_WARNING,
    IG_ALERT_ERROR
};
typedef uint8_t ig_alert_tone_t;

typedef struct {
    const char     *title;
    const char     *description;
    const char     *a11y_label;
    ig_ev_fn        on_dismiss;
    void           *ud;
    ig_sig_t        title_sig;   /* optional reactive str title */
    ig_sig_t        desc_sig;    /* optional reactive str description */
    ig_sig_t        visible_sig; /* optional reactive bool visibility signal */
    ig_alert_tone_t tone;        /* INFO (default), SUCCESS, WARNING, ERROR */
    bool            dismissible; /* show WCAG >=24x24px close button */
    bool            assertive;   /* true = assertive live region (default true for ERROR, polite otherwise) */
} ig_alert_t;

ig_node_t ig_build_alert(ig_ctx_t *ctx, const ig_alert_t *spec);

/* 4. Centered Empty State (icon medallion, heading, description, optional primary action/retry) */
typedef struct {
    const char *title;        /* default "Nothing here yet" */
    const char *description;
    const char *action_label; /* optional primary button label (e.g. "Retry") */
    const char *a11y_label;
    ig_ev_fn    on_action;
    void       *ud;
    ig_icon_t   icon;         /* default IG_ICON_SEARCH */
    ig_icon_t   action_icon;  /* optional icon on action button */
} ig_empty_state_t;

ig_node_t ig_build_empty_state(ig_ctx_t *ctx, const ig_empty_state_t *spec);

/* 5. Declarative Async Resource View (IDLE / LOADING / ERROR+Retry / EMPTY / READY-no-flicker) */
typedef void (*ig_res_mount_ready_fn)(ig_ctx_t *ctx, void *data, void *ud);
typedef void (*ig_res_mount_loading_fn)(ig_ctx_t *ctx, void *ud);

typedef struct {
    ig_resource_t          *resource;
    ig_res_mount_ready_fn   mount_ready;
    ig_res_mount_loading_fn mount_loading;  /* optional; defaults to skeleton_lines (default 3) IG_SKELETON rows */
    void                   *ud;
    const char             *empty_title;    /* default "Nothing here yet" */
    const char             *empty_desc;
    const char             *error_title;    /* default "Could not load data" */
    uint32_t                skeleton_lines; /* default 3 */
    ig_len_t                w;              /* default 100% */
    ig_len_t                h;
    ig_len_t                gap;            /* default 0.5rem */
    ig_icon_t               empty_icon;     /* default IG_ICON_SEARCH */
    ig_transition_kind_t    transition;     /* optional enter transition on LOADING->READY / branch swap */
} ig_resource_view_t;

ig_node_t ig_build_resource_view(ig_ctx_t *ctx, const ig_resource_view_t *spec);

/* Declarative Builder Macros */
#define IG_SKELETON(...)      ig_build_skeleton(_ig_ctx, (__VA_ARGS__))
#define IG_SPINNER(...)       ig_build_spinner(_ig_ctx, (__VA_ARGS__))
#define IG_ALERT(...)         ig_build_alert(_ig_ctx, (__VA_ARGS__))
#define IG_EMPTY_STATE(...)   ig_build_empty_state(_ig_ctx, (__VA_ARGS__))
#define IG_RESOURCE_VIEW(...) ig_build_resource_view(_ig_ctx, (__VA_ARGS__))

#ifdef __cplusplus
}
#endif

#endif /* IGNI_RESOURCE_H */
