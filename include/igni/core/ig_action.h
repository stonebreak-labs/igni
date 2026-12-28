#ifndef IGNI_ACTION_H
#define IGNI_ACTION_H

#include "ig_types.h"
#include "ig_scene.h"
#include "ig_signal.h"
#include "ig_event.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== First-Class Async Mutations & Optimistic Actions ====================
 * Scope-owned mutation primitive built on `ig_async_post` (100% pure freestanding ISO C11).
 *
 * Guarantees:
 * - Single-flight idempotency (`IG_ACT_DROP_WHILE_PENDING` default, or `IG_ACT_SUPERSEDE_LATEST`)
 * - Generational scope safety: disposing a view mid-flight discards late completions (0 UAF / 0 leaks)
 * - Optional synchronous `.optimistic` + `.rollback` with a monotonic mutation lease
 *   (`ig_action_is_leased`) preventing stale background broadcasts from snapping toggles backward
 * - Single-owner per-token toasts (fired at most once per unique execution token; never replayed)
 * - Dead-code strips to 0 B when unused.
 */

enum {
    IG_ACT_DROP_WHILE_PENDING = 0,
    IG_ACT_SUPERSEDE_LATEST   = 1
};
typedef uint8_t ig_act_policy_t;

typedef struct ig_action ig_action_t;
struct ig_toast_mgr;

/* Value-type completion handle safe to pass across worker threads or async timers. */
typedef struct {
    ig_ctx_t    *ctx;
    ig_action_t *act;
    uint64_t     token;
    uint64_t     act_id;
    ig_scope_t   scope;
} ig_act_req_t;

typedef void (*ig_act_run_fn)(ig_ctx_t *ctx, ig_act_req_t req, const void *arg, void *ud);
typedef void (*ig_act_opt_fn)(ig_ctx_t *ctx, const void *arg, void *ud);
typedef void (*ig_act_rollback_fn)(ig_ctx_t *ctx, const void *arg, const char *err_msg, void *ud);
typedef void (*ig_act_done_fn)(ig_ctx_t *ctx, const void *arg, void *ud);
typedef bool (*ig_act_reconcile_fn)(ig_ctx_t *ctx, void *ud);

typedef struct {
    ig_act_policy_t      policy;          /* IG_ACT_DROP_WHILE_PENDING (0) default, or SUPERSEDE_LATEST */
    ig_act_run_fn        run;             /* async mutation runner calling ig_action_resolve/reject */
    ig_act_opt_fn        optimistic;      /* optional synchronous optimistic state update before run */
    ig_act_rollback_fn   rollback;        /* optional rollback invoked if ig_action_reject/timeout fires */
    ig_act_done_fn       on_done;         /* optional success hook */
    ig_act_reconcile_fn  reconcile;       /* optional server convergence predicate (ends lease early when true) */
    size_t               arg_size;        /* optional >0: copies arg bytes per flight for safe rollback/done */
    uint32_t             lease_settle_ms; /* settle window after optimistic/resolve (default 250 ms) */
    uint32_t             timeout_ms;      /* optional >0: auto-reject pending flight after timeout_ms */
    ig_win_t             win;             /* toast target window (falls back to first active window) */
    struct ig_toast_mgr *toast_mgr;       /* optional explicit toast manager (default: nearest .portal_root) */
    const char          *toast_start;     /* optional toast on trigger (fired once per execution token) */
    const char          *toast_done;      /* optional toast on resolve (fired once per execution token) */
    const char          *toast_error;     /* optional toast on reject (fired once per execution token) */
    ig_tone_t            toast_tone;      /* tone for start/done toasts (error always uses IG_TONE_DANGER) */
    void                *ud;
} ig_action_desc_t;

/* Lifecycle & execution (automatically owned by active ig_scope_t) */
ig_action_t *ig_action_create(ig_ctx_t *ctx, const ig_action_desc_t *desc);
bool         ig_action_trigger(ig_ctx_t *ctx, ig_action_t *act, const void *arg);
void         ig_action_cancel(ig_ctx_t *ctx, ig_action_t *act);
void         ig_action_clear_lease(ig_ctx_t *ctx, ig_action_t *act);

/* Completion APIs (safe from background threads or synchronously; posts via ig_async_post) */
bool         ig_action_resolve(ig_act_req_t req);
bool         ig_action_reject(ig_act_req_t req, const char *err_msg);

/* Reactive signals for declarative UI bindings */
ig_sig_t     ig_action_pending_sig(const ig_action_t *act);    /* bool */
ig_sig_t     ig_action_error_sig(const ig_action_t *act);      /* str */
ig_sig_t     ig_action_done_count_sig(const ig_action_t *act); /* i32 */

/* Queries */
bool         ig_action_pending(ig_ctx_t *ctx, const ig_action_t *act);
const char  *ig_action_error(ig_ctx_t *ctx, const ig_action_t *act);
bool         ig_action_is_leased(const ig_ctx_t *ctx, const ig_action_t *act);
uint64_t     ig_action_active_token(const ig_action_t *act);

#define IG_ACTION(ctx, ...) ig_action_create((ctx), (__VA_ARGS__))

#ifdef __cplusplus
}
#endif

#endif /* IGNI_ACTION_H */
