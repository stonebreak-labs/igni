#include "ig_internal.h"

#include <string.h>

/* ==================== First-Class Async Actions & Optimistic Mutations ==================== */

struct ig_action {
    ig_alloc_t         alloc;
    ig_ctx_t          *ctx;
    ig_scope_t         owner_scope;
    uint64_t           act_id;
    uint64_t           active_token;

    ig_act_policy_t      policy;
    ig_act_run_fn        run;
    ig_act_opt_fn        optimistic;
    ig_act_rollback_fn   rollback;
    ig_act_done_fn       on_done;
    ig_act_reconcile_fn  reconcile;
    size_t               arg_size;
    uint32_t             lease_settle_ms;
    uint32_t             timeout_ms;
    ig_win_t             win;
    ig_toast_mgr_t      *toast_mgr;
    ig_node_t            create_portal_node;
    ig_node_t            last_trigger_node;
    char                *toast_start;
    char                *toast_done;
    char                *toast_error;
    ig_tone_t            toast_tone;
    void                *ud;

    void                *active_arg_buf;
    const void          *active_arg_ptr;
    ig_timer_t           timeout_timer;
    bool                 pending;
    bool                 in_optimistic;
    bool                 has_lease;
    uint64_t             lease_until_ms;
    uint64_t             last_start_toast_token;
    uint64_t             last_finish_toast_token;
    bool                 disposed;

    ig_sig_t           pending_sig;    /* bool */
    ig_sig_t           error_sig;      /* str */
    ig_sig_t           done_count_sig; /* i32 */
};

typedef struct {
    ig_alloc_t   alloc;
    ig_act_req_t req;
    bool         ok;
    char        *err_msg;
} ig_act_comp_t;

typedef struct {
    ig_node_t    btn;
    ig_action_t *act;
    ig_scope_t   act_scope;
    uint64_t     act_id;
    const void  *act_arg;
    ig_ev_fn     on_click;
    void        *ud;
    bool         static_disabled;
    ig_sig_t     disabled_sig;
} ig_act_btn_rt_t;

static ig_scope_t ig_act_owner_scope_(const struct ig_action *act) {
    return act ? act->owner_scope : IG_SCOPE_NULL;
}

static uint64_t ig_act_now_ms(const ig_ctx_t *ctx) {
    if (!ctx) return 0u;
    uint64_t t = ctx->now_ms;
    if (ctx->has_backend) {
        if (ctx->backend.now_ms) {
            uint64_t b = ctx->backend.now_ms(ctx->backend.ud);
            if (b > t) t = b;
        } else if (ctx->backend.now_ms_f64) {
            double bf = ctx->backend.now_ms_f64(ctx->backend.ud);
            if (bf > 0.0 && (uint64_t)bf > t) t = (uint64_t)bf;
        }
    }
    return t;
}

static ig_win_t ig_act_resolve_win(ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx) return IG_WIN_NULL;
    if (!ig_win_is_null(win) && ig_win_resolve(ctx, win, NULL)) return win;
    for (uint32_t i = 0u; i < ctx->wins.count; i++) {
        if (ctx->wins.alive[i]) {
            ig_win_t h = { ig_handle_make(i, ctx->wins.generation[i]) };
            return h;
        }
    }
    return IG_WIN_NULL;
}

static void ig_act_set_pending_(ig_ctx_t *ctx, ig_action_t *act, bool pending) {
    if (!act || act->pending == pending) return;
    act->pending = pending;
    if (ctx) {
        if (pending) ctx->active_actions_pending++;
        else if (ctx->active_actions_pending > 0u) ctx->active_actions_pending--;
    }
}

static void ig_act_cancel_timeout_(ig_ctx_t *ctx, ig_action_t *act) {
    if (!ctx || !act || ig_timer_is_null(act->timeout_timer)) return;
    ig_timer_cancel(ctx, act->timeout_timer);
    act->timeout_timer = IG_TIMER_NULL;
}

static void ig_act_emit_toast(ig_ctx_t *ctx, ig_action_t *act, const char *msg,
                              ig_tone_t tone, uint64_t token, bool is_start) {
    if (!ctx || !act || !msg || !msg[0] || token == 0u) return;
    if (is_start) {
        if (act->last_start_toast_token == token) return;
        act->last_start_toast_token = token;
    } else {
        if (act->last_finish_toast_token == token) return;
        act->last_finish_toast_token = token;
    }
    ig_toast_mgr_t *tm = act->toast_mgr;
    if (!tm) {
        ig_win_t w = ig_act_resolve_win(ctx, act->win);
        if (ig_win_is_null(w)) return;
        ig_node_t anchor = ig_node_is_alive(ctx, act->last_trigger_node)
                         ? act->last_trigger_node
                         : act->create_portal_node;
        tm = ig_toast_mgr_for_node(ctx, w, anchor);
    }
    if (tm) ig_toast_push(tm, msg, tone, 3200u);
}

static void ig_act_cleanup(void *ud) {
    ig_action_t *act = (ig_action_t *)ud;
    if (!act) return;
    ig_act_cancel_timeout_(act->ctx, act);
    ig_act_set_pending_(act->ctx, act, false);
    act->disposed = true;
    act->active_token++;
    ig_alloc_t a = act->alloc;
    ig_mem_free(&a, act->active_arg_buf);
    ig_mem_free(&a, act->toast_start);
    ig_mem_free(&a, act->toast_done);
    ig_mem_free(&a, act->toast_error);
    ig_mem_free(&a, act);
}

static void ig_act_timeout_cb_(ig_ctx_t *ctx, void *ud) {
    ig_action_t *act = (ig_action_t *)ud;
    if (!ctx || !act || act->disposed || !act->pending) return;
    act->timeout_timer = IG_TIMER_NULL;
    ig_act_req_t req;
    req.ctx    = ctx;
    req.act    = act;
    req.token  = act->active_token;
    req.act_id = act->act_id;
    req.scope  = act->owner_scope;
    (void)ig_action_reject(req, "Request timed out");
}

static void ig_act_on_complete(ig_ctx_t *ctx, void *payload, void *ud) {
    (void)ud;
    ig_act_comp_t *comp = (ig_act_comp_t *)payload;
    if (!comp) return;
    ig_alloc_t a = comp->alloc;

    /* Generational scope check BEFORE dereferencing comp->req.act (0 UAF on mid-flight dispose). */
    bool scope_alive = (ctx != NULL) && ig_scope_is_alive(ctx, comp->req.scope);
    ig_action_t *act = scope_alive ? comp->req.act : NULL;

    bool accept = (act != NULL) &&
                  !act->disposed &&
                  act->pending &&
                  (act->act_id == comp->req.act_id) &&
                  (act->active_token == comp->req.token);

    if (!accept) {
        ig_mem_free(&a, comp->err_msg);
        ig_mem_free(&a, comp);
        return;
    }

    /* Snapshot flight argument before invoking callbacks so re-entrancy is safe. */
    void *arg_copy = NULL;
    const void *cb_arg = act->active_arg_ptr;
    if (act->arg_size > 0u && act->active_arg_ptr != NULL) {
        arg_copy = ig_mem_realloc(&a, NULL, act->arg_size);
        if (arg_copy) {
            memcpy(arg_copy, act->active_arg_ptr, act->arg_size);
            cb_arg = arg_copy;
        }
    }

    uint64_t tok = comp->req.token;
    ig_act_cancel_timeout_(ctx, act);
    if (comp->ok) {
        ig_act_set_pending_(ctx, act, false);
        act->has_lease      = true;
        act->lease_until_ms = ig_act_now_ms(ctx) + (uint64_t)act->lease_settle_ms;
        IG_BATCH(ctx) {
            ig_sig_set_bool(ctx, act->pending_sig, false);
            ig_sig_set_str(ctx, act->error_sig, "");
            ig_sig_set_i32(ctx, act->done_count_sig, ig_sig_get_i32(ctx, act->done_count_sig) + 1);
        }
        ig_act_emit_toast(ctx, act, act->toast_done, act->toast_tone, tok, false);
        ig_act_done_fn on_done = act->on_done;
        void *cb_ud = act->ud;
        if (on_done) on_done(ctx, cb_arg, cb_ud);
    } else {
        const char *msg = (comp->err_msg && comp->err_msg[0]) ? comp->err_msg : "Action failed";
        ig_act_set_pending_(ctx, act, false);
        act->has_lease = false;
        IG_BATCH(ctx) {
            ig_sig_set_bool(ctx, act->pending_sig, false);
            ig_sig_set_str(ctx, act->error_sig, msg);
        }
        ig_act_emit_toast(ctx, act, act->toast_error, IG_TONE_DANGER, tok, false);
        ig_act_rollback_fn rollback = act->rollback;
        void *cb_ud = act->ud;
        if (rollback) rollback(ctx, cb_arg, msg, cb_ud);
    }

    ig_mem_free(&a, arg_copy);
    ig_mem_free(&a, comp->err_msg);
    ig_mem_free(&a, comp);
}

/* ==================== Button / Icon-Button Action Binding ==================== */

static void ig_act_btn_sync(ig_ctx_t *ctx, void *ud) {
    ig_act_btn_rt_t *rt = (ig_act_btn_rt_t *)ud;
    if (!ctx || !rt || !rt->act || !ig_node_is_alive(ctx, rt->btn)) return;
    if (!ig_scope_is_alive(ctx, rt->act_scope) || rt->act->disposed || rt->act->act_id != rt->act_id) {
        return;
    }

    bool pending = ig_sig_get_bool(ctx, rt->act->pending_sig);
    bool dis     = rt->static_disabled ||
                   (!ig_sig_is_null(rt->disabled_sig) && ig_sig_get_bool(ctx, rt->disabled_sig));

    ig_a11y_set_states(ctx, rt->btn, IG_A11Y_STATE_BUSY, pending);

    uint32_t idx = 0u;
    if (ig_node_resolve(ctx, rt->btn, &idx)) {
        if (dis) {
            ctx->nodes.style_hot[idx].opacity = 0.55f;
            ctx->nodes.style_hot[idx].cursor  = (uint8_t)IG_CURSOR_NOT_ALLOWED;
        } else if (pending && rt->act->policy == IG_ACT_DROP_WHILE_PENDING) {
            ctx->nodes.style_hot[idx].opacity = 0.68f;
            ctx->nodes.style_hot[idx].cursor  = (uint8_t)IG_CURSOR_NOT_ALLOWED;
        } else {
            ctx->nodes.style_hot[idx].opacity = 1.0f;
            ctx->nodes.style_hot[idx].cursor  = (uint8_t)IG_CURSOR_POINTER;
        }
        ig_node_mark_dirty(ctx, rt->btn, IG_DIRTY_PAINT);
    }
}

static void ig_act_btn_click(ig_ev_t *ev, void *ud) {
    ig_act_btn_rt_t *rt = (ig_act_btn_rt_t *)ud;
    if (!ev || !ev->ctx || !rt || !rt->act) return;
    if (rt->static_disabled) return;
    if (!ig_sig_is_null(rt->disabled_sig) && ig_sig_get_bool(ev->ctx, rt->disabled_sig)) return;
    if (!ig_scope_is_alive(ev->ctx, rt->act_scope) || rt->act->disposed || rt->act->act_id != rt->act_id) {
        return;
    }

    ig_node_t btn = rt->btn;
    ig_ev_fn fn   = rt->on_click;
    void *cb_ud   = rt->ud;
    rt->act->last_trigger_node = btn;

    bool triggered = ig_action_trigger(ev->ctx, rt->act, rt->act_arg);
    if (triggered && fn && ig_node_is_alive(ev->ctx, btn)) {
        fn(ev, cb_ud);
    }
}

static void ig_act_bind_btn_(ig_ctx_t *ctx, ig_node_t btn, const ig_btn_t *spec) {
    if (!ctx || !spec || !spec->action || ig_node_is_null(btn)) return;
    ig_act_btn_rt_t *rt = (ig_act_btn_rt_t *)ig_scope_alloc(ctx, sizeof(ig_act_btn_rt_t));
    if (!rt) return;
    rt->btn             = btn;
    rt->act             = spec->action;
    rt->act_scope       = spec->action->owner_scope;
    rt->act_id          = spec->action->act_id;
    rt->act_arg         = spec->action_arg;
    rt->on_click        = spec->on_click;
    rt->ud              = spec->ud;
    rt->static_disabled = spec->disabled;
    rt->disabled_sig    = spec->disabled_sig;

    ig_effect_create(ctx, ig_act_btn_sync, rt);
    if (!spec->disabled) {
        ig_node_on(ctx, btn, IG_EV_CLICK, false, ig_act_btn_click, rt);
    }
}

/* ==================== Public API ==================== */

ig_action_t *ig_action_create(ig_ctx_t *ctx, const ig_action_desc_t *desc) {
    if (!ctx || !desc) return NULL;
    ig_action_t *act = (ig_action_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_action_t));
    if (!act) return NULL;

    /* Register core hooks dynamically so ig_action.c dead-code strips to 0 B when unused. */
    ctx->action_trigger_fn     = ig_action_trigger;
    ctx->action_bind_btn_fn    = ig_act_bind_btn_;
    ctx->action_owner_scope_fn = ig_act_owner_scope_;

    act->alloc           = ctx->alloc;
    act->ctx             = ctx;
    act->owner_scope     = ig_scope_current(ctx);
    act->act_id          = ++ctx->next_act_id;
    act->policy             = desc->policy;
    act->run                = desc->run;
    act->optimistic         = desc->optimistic;
    act->rollback           = desc->rollback;
    act->on_done            = desc->on_done;
    act->reconcile          = desc->reconcile;
    act->arg_size           = desc->arg_size;
    act->lease_settle_ms    = desc->lease_settle_ms > 0u ? desc->lease_settle_ms : 250u;
    act->timeout_ms         = desc->timeout_ms;
    act->win                = desc->win;
    act->toast_mgr          = desc->toast_mgr;
    act->create_portal_node = ig_builder_parent(ctx);
    act->toast_tone         = desc->toast_tone;
    act->ud                 = desc->ud;

    if (desc->toast_start && desc->toast_start[0]) {
        act->toast_start = ig_strdup_alloc(&ctx->alloc, desc->toast_start);
    }
    if (desc->toast_done && desc->toast_done[0]) {
        act->toast_done = ig_strdup_alloc(&ctx->alloc, desc->toast_done);
    }
    if (desc->toast_error && desc->toast_error[0]) {
        act->toast_error = ig_strdup_alloc(&ctx->alloc, desc->toast_error);
    }

    act->pending_sig    = ig_sig_bool(ctx, false);
    act->error_sig      = ig_sig_str(ctx, "");
    act->done_count_sig = ig_sig_i32(ctx, 0);

    ig_on_cleanup(ctx, ig_act_cleanup, act);
    return act;
}

bool ig_action_trigger(ig_ctx_t *ctx, ig_action_t *act, const void *arg) {
    if (!ctx || !act || act->disposed) return false;
    if (act->policy == IG_ACT_DROP_WHILE_PENDING && (act->pending || act->in_optimistic)) {
        return false;
    }

    ig_scope_t owner_scope = act->owner_scope;
    uint64_t act_id        = act->act_id;
    bool has_run           = (act->run != NULL);

    act->active_token++;
    uint64_t tok = act->active_token;

    const void *flight_arg = arg;
    if (act->arg_size > 0u) {
        if (arg != NULL) {
            if (!act->active_arg_buf) {
                act->active_arg_buf = ig_mem_realloc(&act->alloc, NULL, act->arg_size);
            }
            if (act->active_arg_buf) {
                memcpy(act->active_arg_buf, arg, act->arg_size);
                flight_arg = act->active_arg_buf;
            }
        } else {
            flight_arg = NULL;
        }
    }
    act->active_arg_ptr = flight_arg;

    act->has_lease      = true;
    act->lease_until_ms = ig_act_now_ms(ctx) + (uint64_t)act->lease_settle_ms;
    ig_act_cancel_timeout_(ctx, act);
    ig_act_set_pending_(ctx, act, has_run);
    act->in_optimistic  = true;

    if (has_run) {
        IG_BATCH(ctx) {
            ig_sig_set_bool(ctx, act->pending_sig, true);
            ig_sig_set_str(ctx, act->error_sig, "");
        }
    }

    if (act->optimistic) {
        act->optimistic(ctx, flight_arg, act->ud);
        if (!ig_scope_is_alive(ctx, owner_scope) || act->disposed || act->act_id != act_id) {
            return false;
        }
        /* If optimistic re-entrantly cancelled or superseded this token, stop cleanly. */
        if (act->active_token != tok) {
            act->in_optimistic = false;
            return true;
        }
    }
    act->in_optimistic = false;

    if (!has_run) {
        IG_BATCH(ctx) {
            ig_sig_set_bool(ctx, act->pending_sig, false);
            ig_sig_set_str(ctx, act->error_sig, "");
            ig_sig_set_i32(ctx, act->done_count_sig, ig_sig_get_i32(ctx, act->done_count_sig) + 1);
        }
        ig_act_emit_toast(ctx, act, act->toast_done, act->toast_tone, tok, false);
        if (act->on_done) act->on_done(ctx, flight_arg, act->ud);
        return true;
    }

    ig_act_emit_toast(ctx, act, act->toast_start, act->toast_tone, tok, true);

    if (act->timeout_ms > 0u) {
        ig_scope_push(ctx, owner_scope);
        act->timeout_timer = ig_timer_after(ctx, (uint64_t)act->timeout_ms, ig_act_timeout_cb_, act);
        ig_scope_pop(ctx);
    }

    ig_act_req_t req;
    req.ctx    = ctx;
    req.act    = act;
    req.token  = tok;
    req.act_id = act_id;
    req.scope  = owner_scope;
    act->run(ctx, req, flight_arg, act->ud);
    return true;
}

void ig_action_cancel(ig_ctx_t *ctx, ig_action_t *act) {
    if (!ctx || !act || act->disposed) return;
    act->active_token++;
    ig_act_cancel_timeout_(ctx, act);
    ig_act_set_pending_(ctx, act, false);
    act->has_lease = false;
    IG_BATCH(ctx) {
        ig_sig_set_bool(ctx, act->pending_sig, false);
    }
}

void ig_action_clear_lease(ig_ctx_t *ctx, ig_action_t *act) {
    (void)ctx;
    if (!act || act->disposed) return;
    act->has_lease = false;
    act->lease_until_ms = 0u;
}

bool ig_action_resolve(ig_act_req_t req) {
    if (!req.ctx) return false;
    ig_alloc_t a = req.ctx->alloc;
    ig_act_comp_t *comp = (ig_act_comp_t *)ig_mem_calloc(&a, 1u, sizeof(ig_act_comp_t));
    if (!comp) return false;
    comp->alloc = a;
    comp->req   = req;
    comp->ok    = true;
    if (!ig_async_post(req.ctx, ig_act_on_complete, comp, NULL)) {
        ig_mem_free(&a, comp);
        return false;
    }
    return true;
}

bool ig_action_reject(ig_act_req_t req, const char *err_msg) {
    if (!req.ctx) return false;
    ig_alloc_t a = req.ctx->alloc;
    ig_act_comp_t *comp = (ig_act_comp_t *)ig_mem_calloc(&a, 1u, sizeof(ig_act_comp_t));
    if (!comp) return false;
    comp->alloc = a;
    comp->req   = req;
    comp->ok    = false;
    if (err_msg && err_msg[0]) {
        size_t len = strlen(err_msg);
        comp->err_msg = (char *)ig_mem_realloc(&a, NULL, len + 1u);
        if (comp->err_msg) memcpy(comp->err_msg, err_msg, len + 1u);
    }
    if (!ig_async_post(req.ctx, ig_act_on_complete, comp, NULL)) {
        ig_mem_free(&a, comp->err_msg);
        ig_mem_free(&a, comp);
        return false;
    }
    return true;
}

ig_sig_t ig_action_pending_sig(const ig_action_t *act)    { return act ? act->pending_sig    : IG_SIG_NULL; }
ig_sig_t ig_action_error_sig(const ig_action_t *act)      { return act ? act->error_sig      : IG_SIG_NULL; }
ig_sig_t ig_action_done_count_sig(const ig_action_t *act) { return act ? act->done_count_sig : IG_SIG_NULL; }

bool ig_action_pending(ig_ctx_t *ctx, const ig_action_t *act) {
    if (!ctx || !act) return false;
    return ig_sig_get_bool(ctx, act->pending_sig);
}

const char *ig_action_error(ig_ctx_t *ctx, const ig_action_t *act) {
    if (!ctx || !act) return "";
    return ig_sig_get_str(ctx, act->error_sig);
}

bool ig_action_is_leased(const ig_ctx_t *ctx, const ig_action_t *act) {
    if (!ctx || !act || act->disposed) return false;
    if (act->pending) return true;
    if (!act->has_lease) return false;
    if (ig_act_now_ms(ctx) >= act->lease_until_ms) return false;
    if (act->reconcile && act->reconcile((ig_ctx_t *)ctx, act->ud)) {
        ((ig_action_t *)act)->has_lease = false;
        return false;
    }
    return true;
}

uint64_t ig_action_active_token(const ig_action_t *act) {
    return act ? act->active_token : 0u;
}
