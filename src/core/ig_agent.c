#include "ig_internal.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ==================== Internal Types ==================== */

typedef struct {
    int32_t      index;
    ig_str_buf_t id;
    ig_str_buf_t name;
    ig_str_buf_t arguments;
} ag_tc_t;

typedef struct {
    char        *role;
    ig_str_buf_t content;
    bool         has_content;
    ig_str_buf_t tool_call_id;
    ag_tc_t     *tool_calls;
    uint32_t     tool_call_count;
} ag_msg_t;

typedef struct {
    ig_agent_step_state_t state;
    ig_sig_t              state_sig;
    ig_sig_t              label_sig;
    ig_sig_t              metric_sig;
    ig_sig_t              code_sig;
    ig_sig_t              expanded_sig;
    ig_sig_t              streaming_sig;
    ig_str_buf_t          code_title;
    ig_str_buf_t          code_text;
    bool                  has_code;
} ag_step_t;

typedef struct {
    ig_agent_turn_role_t role;
    ig_str_buf_t         text;
    ig_sig_t             text_sig;
    ag_step_t           *steps;
    uint32_t             step_count;
    uint32_t             step_cap;
} ag_turn_t;

typedef struct {
    ig_str_buf_t          name;
    ig_str_buf_t          description;
    ig_str_buf_t          params_json;
    ig_agent_tool_exec_fn execute;
    void                 *ud;
} ag_tool_def_t;

typedef enum {
    AG_STREAM_PROBE = 0,
    AG_STREAM_PROSE = 1,
    AG_STREAM_SUPPRESS = 2,
    AG_STREAM_SUPPRESS_TAG = 3,
    AG_STREAM_SUPPRESS_FENCE = 4,
    AG_STREAM_SUPPRESS_TOOL_TAG = 5,
    AG_STREAM_SUPPRESS_TOOL_FENCE = 6
} ag_stream_mode_t;

typedef enum {
    AG_ENV_NO = 0,
    AG_ENV_PREFIX = 1,
    AG_ENV_MATCH = 2
} ag_env_match_t;

typedef struct {
    size_t start;
    size_t end;
} ag_span_t;

struct ig_agent {
    ig_alloc_t            alloc;
    ig_ctx_t             *ctx;
    ig_scope_t            owner_scope;
    bool                  disposed;

    ig_str_buf_t          system_prompt;
    ig_str_buf_t          endpoint;
    ig_str_buf_t          model;
    float                 temperature;
    uint32_t              max_steps;
    uint32_t              max_history_bytes;

    ag_tool_def_t        *tools;
    uint32_t              tool_count;

    ig_agent_transport_fn   send_request;
    ig_agent_cancel_fn      cancel_request;
    ig_agent_turn_done_fn   on_turn_done;
    ig_agent_error_fn       on_error;
    ig_agent_status_fn      on_status;
    ig_agent_tool_stream_fn on_tool_stream;
    void                   *ud;

    /* Reactive signals */
    ig_sig_t              busy_sig;
    ig_sig_t              status_sig;
    ig_sig_t              tok_rate_sig;
    ig_sig_t              turns_rev_sig;

    /* Conversation message history (OpenAI wire format) */
    ag_msg_t             *msgs;
    uint32_t              msg_count;
    uint32_t              msg_cap;

    /* UI turn & tool-step timeline */
    ag_turn_t            *turns;
    uint32_t              turn_count;
    uint32_t              turn_cap;

    /* Active request & step streaming state */
    uint64_t              active_token;
    bool                  in_flight;
    bool                  waiting_tool;
    bool                  in_tool_dispatch;
    bool                  turn_used_tools;
    bool                  sse_done;
    uint32_t              step_idx;
    uint32_t              turn_msg_start;
    uint32_t              step_msg_start;
    uint32_t              active_turn_idx;
    uint32_t              sse_events_parsed;
    uint32_t              delta_count;
    double                stream_start_ms;
    ag_stream_mode_t      stream_mode;
    uint8_t               suppress_tag_kind;
    size_t                suppress_start;
    size_t                suppress_body_start;
    bool                  suppress_fence_has_nl;
    size_t                last_stream_obj_start;
    size_t                last_stream_arg_bytes;
    bool                  has_streamed_tool;

    ig_str_buf_t          sse_buf;
    ig_str_buf_t          raw_body_buf;
    ig_str_buf_t          step_content;
    ig_str_buf_t          probe_buf;
    ig_str_buf_t          prose_hold;
    ig_str_buf_t          live_prose;
    ig_str_buf_t          turn_clean_prose;
    ig_str_buf_t          req_body_buf;

    /* Native delta.tool_calls accumulator */
    ag_tc_t              *stream_tcs;
    uint32_t              stream_tc_count;
    uint32_t              stream_tc_cap;

    /* Queued tool calls for sequential execution */
    ag_tc_t              *pending_tools;
    uint32_t              pending_tool_count;
    uint32_t              pending_tool_idx;
};

#include "ig_agent_parse.h"

/* ==================== Lifecycle & Memory Helpers ==================== */

static void ag_msg_free(ig_alloc_t alloc, ag_msg_t *m) {
    ig_mem_free(&alloc, m->role);
    ig_str_buf_free(&m->content);
    ig_str_buf_free(&m->tool_call_id);
    ag_tc_list_free(alloc, &m->tool_calls, &m->tool_call_count, NULL);
}

static void ag_msgs_truncate(ig_agent_t *ag, uint32_t new_count) {
    if (!ag || new_count >= ag->msg_count) return;
    for (uint32_t i = new_count; i < ag->msg_count; i++) {
        ag_msg_free(ag->alloc, &ag->msgs[i]);
    }
    ag->msg_count = new_count;
}

static ag_msg_t *ag_msg_push(ig_agent_t *ag, const char *role, const char *content, bool has_content) {
    if (ag->msg_count >= ag->msg_cap) {
        uint32_t ncap = (ag->msg_cap == 0u) ? 8u : (ag->msg_cap * 2u);
        ag_msg_t *nm = (ag_msg_t *)ig_mem_realloc(&ag->alloc, ag->msgs, (size_t)ncap * sizeof(ag_msg_t));
        if (!nm) return NULL;
        ag->msgs = nm;
        ag->msg_cap = ncap;
    }
    ag_msg_t *m = &ag->msgs[ag->msg_count++];
    memset(m, 0, sizeof(*m));
    size_t rl = strlen(role);
    m->role = (char *)ig_mem_realloc(&ag->alloc, NULL, rl + 1u);
    if (m->role) memcpy(m->role, role, rl + 1u);
    ig_str_buf_init(&m->content, ag->alloc);
    ig_str_buf_init(&m->tool_call_id, ag->alloc);
    m->has_content = has_content;
    if (has_content && content) ig_str_buf_set_cstr(&m->content, content);
    return m;
}

static void ag_step_free(ag_step_t *sp) {
    ig_str_buf_free(&sp->code_title);
    ig_str_buf_free(&sp->code_text);
}

static void ag_turn_free(ig_alloc_t alloc, ag_turn_t *t) {
    ig_str_buf_free(&t->text);
    for (uint32_t i = 0u; i < t->step_count; i++) ag_step_free(&t->steps[i]);
    ig_mem_free(&alloc, t->steps);
    t->steps = NULL;
    t->step_count = 0u;
    t->step_cap = 0u;
}

static void ag_reset_step_buffers(ig_agent_t *ag) {
    ag->sse_done = false;
    ag->sse_events_parsed = 0u;
    ag->stream_mode = AG_STREAM_PROBE;
    ag->suppress_tag_kind = 0u;
    ag->suppress_start = 0u;
    ag->suppress_body_start = 0u;
    ag->suppress_fence_has_nl = false;
    ag->last_stream_obj_start = 0u;
    ag->last_stream_arg_bytes = 0u;
    ag->has_streamed_tool = false;
    ig_str_buf_clear(&ag->sse_buf);
    ig_str_buf_clear(&ag->raw_body_buf);
    ig_str_buf_clear(&ag->step_content);
    ig_str_buf_clear(&ag->probe_buf);
    ig_str_buf_clear(&ag->prose_hold);
    ig_str_buf_clear(&ag->live_prose);
    ag_tc_list_free(ag->alloc, &ag->stream_tcs, &ag->stream_tc_count, &ag->stream_tc_cap);
}

static void ag_set_status(ig_ctx_t *ctx, ig_agent_t *ag, const char *status) {
    const char *s = status ? status : "";
    ig_sig_set_str(ctx, ag->status_sig, s);
    if (ag->on_status) ag->on_status(ctx, ag, s, ag->ud);
}

static void ag_sync_active_turn_text(ig_ctx_t *ctx, ig_agent_t *ag, const char *text) {
    if (ag->active_turn_idx >= ag->turn_count) return;
    ig_agent_set_turn_text(ctx, ag, ag->active_turn_idx, text ? text : "");
}

static void ag_cleanup(void *ud) {
    ig_agent_t *ag = (ig_agent_t *)ud;
    if (!ag) return;
    ag->disposed = true;
    uint64_t old_tok = ag->active_token;
    ag->active_token++;
    if (ag->in_flight && ag->cancel_request) {
        ag->in_flight = false;
        ag->cancel_request(ag->ctx, ag, old_tok, ag->ud);
    }

    ig_alloc_t a = ag->alloc;
    ig_str_buf_free(&ag->system_prompt);
    ig_str_buf_free(&ag->endpoint);
    ig_str_buf_free(&ag->model);
    if (ag->tools) {
        for (uint32_t i = 0u; i < ag->tool_count; i++) {
            ig_str_buf_free(&ag->tools[i].name);
            ig_str_buf_free(&ag->tools[i].description);
            ig_str_buf_free(&ag->tools[i].params_json);
        }
        ig_mem_free(&a, ag->tools);
    }
    ag_msgs_truncate(ag, 0u);
    ig_mem_free(&a, ag->msgs);
    for (uint32_t i = 0u; i < ag->turn_count; i++) ag_turn_free(a, &ag->turns[i]);
    ig_mem_free(&a, ag->turns);

    ig_str_buf_free(&ag->sse_buf);
    ig_str_buf_free(&ag->raw_body_buf);
    ig_str_buf_free(&ag->step_content);
    ig_str_buf_free(&ag->probe_buf);
    ig_str_buf_free(&ag->prose_hold);
    ig_str_buf_free(&ag->live_prose);
    ig_str_buf_free(&ag->turn_clean_prose);
    ig_str_buf_free(&ag->req_body_buf);
    ag_tc_list_free(a, &ag->stream_tcs, &ag->stream_tc_count, &ag->stream_tc_cap);
    ag_tc_list_free(a, &ag->pending_tools, &ag->pending_tool_count, NULL);
    ig_mem_free(&a, ag);
}

ig_agent_t *ig_agent_create(ig_ctx_t *ctx, const ig_agent_desc_t *desc) {
    if (!ctx) return NULL;
    ig_agent_t *ag = (ig_agent_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_agent_t));
    if (!ag) return NULL;

    ag->alloc       = ctx->alloc;
    ag->ctx         = ctx;
    ag->owner_scope = ig_scope_current(ctx);
    ag->temperature = (desc && (desc->has_temperature || desc->temperature > 0.0f))
                    ? desc->temperature : 0.2f;
    ag->max_steps   = (desc && desc->max_steps > 0u) ? desc->max_steps : 6u;
    ag->max_history_bytes = (desc && desc->max_history_bytes > 0u)
                          ? desc->max_history_bytes : 14000u;

    ig_str_buf_init(&ag->system_prompt, ag->alloc);
    ig_str_buf_init(&ag->endpoint, ag->alloc);
    ig_str_buf_init(&ag->model, ag->alloc);
    ig_str_buf_init(&ag->sse_buf, ag->alloc);
    ig_str_buf_init(&ag->raw_body_buf, ag->alloc);
    ig_str_buf_init(&ag->step_content, ag->alloc);
    ig_str_buf_init(&ag->probe_buf, ag->alloc);
    ig_str_buf_init(&ag->prose_hold, ag->alloc);
    ig_str_buf_init(&ag->live_prose, ag->alloc);
    ig_str_buf_init(&ag->turn_clean_prose, ag->alloc);
    ig_str_buf_init(&ag->req_body_buf, ag->alloc);

    if (desc) {
        if (desc->system_prompt) ig_str_buf_set_cstr(&ag->system_prompt, desc->system_prompt);
        if (desc->endpoint)      ig_str_buf_set_cstr(&ag->endpoint, desc->endpoint);
        if (desc->model)         ig_str_buf_set_cstr(&ag->model, desc->model);
        ag->send_request   = desc->send_request;
        ag->cancel_request = desc->cancel_request;
        ag->on_turn_done   = desc->on_turn_done;
        ag->on_error       = desc->on_error;
        ag->on_status      = desc->on_status;
        ag->on_tool_stream = desc->on_tool_stream;
        ag->ud             = desc->ud;

        if (desc->tools && desc->tool_count > 0u) {
            ag->tools = (ag_tool_def_t *)ig_mem_calloc(&ag->alloc, desc->tool_count, sizeof(ag_tool_def_t));
            if (ag->tools) {
                ag->tool_count = desc->tool_count;
                for (uint32_t i = 0u; i < desc->tool_count; i++) {
                    ig_str_buf_init(&ag->tools[i].name, ag->alloc);
                    ig_str_buf_init(&ag->tools[i].description, ag->alloc);
                    ig_str_buf_init(&ag->tools[i].params_json, ag->alloc);
                    ig_str_buf_set_cstr(&ag->tools[i].name, desc->tools[i].name ? desc->tools[i].name : "");
                    ig_str_buf_set_cstr(&ag->tools[i].description,
                                        desc->tools[i].description ? desc->tools[i].description : "");
                    const char *pj = (desc->tools[i].params_json && desc->tools[i].params_json[0])
                                   ? desc->tools[i].params_json
                                   : "{\"type\":\"object\",\"properties\":{}}";
                    ig_str_buf_set_cstr(&ag->tools[i].params_json, pj);
                    ag->tools[i].execute = desc->tools[i].execute;
                    ag->tools[i].ud      = desc->tools[i].ud;
                }
            }
        }
    }

    ag->busy_sig      = ig_sig_bool(ctx, false);
    ag->status_sig    = ig_sig_str(ctx, "");
    ag->tok_rate_sig  = ig_sig_str(ctx, "");
    ag->turns_rev_sig = ig_sig_i32(ctx, 0);

    ig_on_cleanup(ctx, ag_cleanup, ag);
    return ag;
}

void ig_agent_set_endpoint(ig_ctx_t *ctx, ig_agent_t *agent, const char *endpoint) {
    (void)ctx;
    if (!agent || agent->disposed) return;
    ig_str_buf_set_cstr(&agent->endpoint, endpoint ? endpoint : "");
}

void ig_agent_set_model(ig_ctx_t *ctx, ig_agent_t *agent, const char *model) {
    (void)ctx;
    if (!agent || agent->disposed) return;
    ig_str_buf_set_cstr(&agent->model, model ? model : "");
}

void ig_agent_set_system_prompt(ig_ctx_t *ctx, ig_agent_t *agent, const char *prompt) {
    (void)ctx;
    if (!agent || agent->disposed) return;
    ig_str_buf_set_cstr(&agent->system_prompt, prompt ? prompt : "");
    if (agent->msg_count > 0u && agent->msgs[0].role && strcmp(agent->msgs[0].role, "system") == 0) {
        ig_str_buf_set_cstr(&agent->msgs[0].content, prompt ? prompt : "");
    }
}

const char *ig_agent_endpoint(const ig_agent_t *agent) {
    return agent ? ig_str_buf_cstr(&agent->endpoint) : "";
}

const char *ig_agent_model(const ig_agent_t *agent) {
    return agent ? ig_str_buf_cstr(&agent->model) : "";
}

void ig_agent_reset(ig_ctx_t *ctx, ig_agent_t *agent) {
    if (!ctx || !agent || agent->disposed) return;
    if (agent->in_flight) ig_agent_cancel(ctx, agent);
    ag_msgs_truncate(agent, 0u);
    for (uint32_t i = 0u; i < agent->turn_count; i++) ag_turn_free(agent->alloc, &agent->turns[i]);
    agent->turn_count = 0u;
    ag_reset_step_buffers(agent);
    ig_str_buf_clear(&agent->turn_clean_prose);
    ag_tc_list_free(agent->alloc, &agent->pending_tools, &agent->pending_tool_count, NULL);
    agent->pending_tool_idx = 0u;
    IG_BATCH(ctx) {
        ig_sig_set_bool(ctx, agent->busy_sig, false);
        ig_sig_set_str(ctx, agent->status_sig, "");
        ig_sig_set_str(ctx, agent->tok_rate_sig, "");
        ig_sig_set_i32(ctx, agent->turns_rev_sig, ig_sig_get_i32(ctx, agent->turns_rev_sig) + 1);
    }
}

#include "ig_agent_stream.h"

/* ==================== Programmatic Turn & Step Timeline APIs ==================== */

uint32_t ig_agent_append_turn(ig_ctx_t *ctx, ig_agent_t *agent,
                              ig_agent_turn_role_t role, const char *initial_text) {
    if (!ctx || !agent || agent->disposed) return 0xFFFFFFFFu;
    if (agent->turn_count >= agent->turn_cap) {
        uint32_t ncap = (agent->turn_cap == 0u) ? 8u : (agent->turn_cap * 2u);
        ag_turn_t *nt = (ag_turn_t *)ig_mem_realloc(&agent->alloc, agent->turns,
                                                    (size_t)ncap * sizeof(ag_turn_t));
        if (!nt) return 0xFFFFFFFFu;
        agent->turns = nt;
        agent->turn_cap = ncap;
    }
    uint32_t idx = agent->turn_count++;
    ag_turn_t *t = &agent->turns[idx];
    memset(t, 0, sizeof(*t));
    t->role = role;
    ig_str_buf_init(&t->text, agent->alloc);
    ig_str_buf_set_cstr(&t->text, initial_text ? initial_text : "");

    ig_scope_push(ctx, agent->owner_scope);
    t->text_sig = ig_sig_str(ctx, ig_str_buf_cstr(&t->text));
    ig_scope_pop(ctx);

    ig_sig_set_i32(ctx, agent->turns_rev_sig, ig_sig_get_i32(ctx, agent->turns_rev_sig) + 1);
    return idx;
}

void ig_agent_set_turn_text(ig_ctx_t *ctx, ig_agent_t *agent, uint32_t turn_idx, const char *text) {
    if (!ctx || !agent || agent->disposed || turn_idx >= agent->turn_count) return;
    ag_turn_t *t = &agent->turns[turn_idx];
    ig_str_buf_set_cstr(&t->text, text ? text : "");
    ig_sig_set_str(ctx, t->text_sig, ig_str_buf_cstr(&t->text));
}

uint32_t ig_agent_add_step(ig_ctx_t *ctx, ig_agent_t *agent, uint32_t turn_idx,
                           ig_agent_step_state_t state, const char *label, const char *metric,
                           const char *code_title, const char *code_text) {
    if (!ctx || !agent || agent->disposed || turn_idx >= agent->turn_count) return 0xFFFFFFFFu;
    ag_turn_t *t = &agent->turns[turn_idx];
    if (t->step_count >= t->step_cap) {
        uint32_t ncap = (t->step_cap == 0u) ? 4u : (t->step_cap * 2u);
        ag_step_t *ns = (ag_step_t *)ig_mem_realloc(&agent->alloc, t->steps,
                                                    (size_t)ncap * sizeof(ag_step_t));
        if (!ns) return 0xFFFFFFFFu;
        t->steps = ns;
        t->step_cap = ncap;
    }
    uint32_t sidx = t->step_count++;
    ag_step_t *sp = &t->steps[sidx];
    memset(sp, 0, sizeof(*sp));
    sp->state    = state;
    sp->has_code = (code_text && code_text[0]) || (code_title && code_title[0]);
    ig_str_buf_init(&sp->code_title, agent->alloc);
    ig_str_buf_init(&sp->code_text, agent->alloc);
    if (code_title) ig_str_buf_set_cstr(&sp->code_title, code_title);
    if (code_text)  ig_str_buf_set_cstr(&sp->code_text, code_text);

    ig_scope_push(ctx, agent->owner_scope);
    sp->state_sig     = ig_sig_i32(ctx, (int32_t)state);
    sp->label_sig     = ig_sig_str(ctx, label ? label : "");
    sp->metric_sig    = ig_sig_str(ctx, metric ? metric : "");
    sp->code_sig      = ig_sig_str(ctx, code_text ? code_text : "");
    sp->expanded_sig  = ig_sig_bool(ctx, false);
    sp->streaming_sig = ig_sig_bool(ctx, false);
    ig_scope_pop(ctx);

    ig_sig_set_i32(ctx, agent->turns_rev_sig, ig_sig_get_i32(ctx, agent->turns_rev_sig) + 1);
    return sidx;
}

void ig_agent_update_step(ig_ctx_t *ctx, ig_agent_t *agent, uint32_t turn_idx, uint32_t step_idx,
                          ig_agent_step_state_t state, const char *label, const char *metric) {
    if (!ctx || !agent || agent->disposed || turn_idx >= agent->turn_count) return;
    ag_turn_t *t = &agent->turns[turn_idx];
    if (step_idx >= t->step_count) return;
    ag_step_t *sp = &t->steps[step_idx];
    sp->state = state;
    IG_BATCH(ctx) {
        ig_sig_set_i32(ctx, sp->state_sig, (int32_t)state);
        if (label)  ig_sig_set_str(ctx, sp->label_sig, label);
        if (metric) ig_sig_set_str(ctx, sp->metric_sig, metric);
    }
}

void ig_agent_set_step_code(ig_ctx_t *ctx, ig_agent_t *agent, uint32_t turn_idx, uint32_t step_idx,
                            const char *code_text, bool expanded) {
    if (!ctx || !agent || agent->disposed || turn_idx >= agent->turn_count) return;
    ag_turn_t *t = &agent->turns[turn_idx];
    if (step_idx >= t->step_count) return;
    ag_step_t *sp = &t->steps[step_idx];
    bool upgraded = !sp->has_code && code_text != NULL;
    if (code_text) {
        sp->has_code = true;
        ig_str_buf_set_cstr(&sp->code_text, code_text);
    }
    IG_BATCH(ctx) {
        if (code_text) ig_sig_set_str(ctx, sp->code_sig, code_text);
        ig_sig_set_bool(ctx, sp->expanded_sig, expanded);
        if (upgraded) {
            ig_sig_set_i32(ctx, agent->turns_rev_sig, ig_sig_get_i32(ctx, agent->turns_rev_sig) + 1);
        }
    }
}

void ig_agent_set_step_streaming(ig_ctx_t *ctx, ig_agent_t *agent, uint32_t turn_idx,
                                 uint32_t step_idx, bool streaming) {
    if (!ctx || !agent || agent->disposed || turn_idx >= agent->turn_count) return;
    ag_turn_t *t = &agent->turns[turn_idx];
    if (step_idx >= t->step_count) return;
    ig_sig_set_bool(ctx, t->steps[step_idx].streaming_sig, streaming);
}

bool ig_agent_pop_step(ig_ctx_t *ctx, ig_agent_t *agent, uint32_t turn_idx, uint32_t step_idx) {
    if (!ctx || !agent || agent->disposed || turn_idx >= agent->turn_count) return false;
    ag_turn_t *t = &agent->turns[turn_idx];
    if (step_idx >= t->step_count) return false;
    ag_step_free(&t->steps[step_idx]);
    if (step_idx + 1u < t->step_count) {
        memmove(&t->steps[step_idx], &t->steps[step_idx + 1u],
                (size_t)(t->step_count - step_idx - 1u) * sizeof(ag_step_t));
    }
    t->step_count--;
    ig_sig_set_i32(ctx, agent->turns_rev_sig, ig_sig_get_i32(ctx, agent->turns_rev_sig) + 1);
    return true;
}

void ig_agent_collapse_all_steps(ig_ctx_t *ctx, ig_agent_t *agent) {
    if (!ctx || !agent || agent->disposed) return;
    IG_BATCH(ctx) {
        for (uint32_t ti = 0u; ti < agent->turn_count; ti++) {
            for (uint32_t si = 0u; si < agent->turns[ti].step_count; si++) {
                ig_sig_set_bool(ctx, agent->turns[ti].steps[si].expanded_sig, false);
            }
        }
    }
}

/* ==================== Reactive Signals & Read-Only Inspection ==================== */

ig_sig_t ig_agent_busy_sig(const ig_agent_t *agent)      { return agent ? agent->busy_sig      : IG_SIG_NULL; }
ig_sig_t ig_agent_status_sig(const ig_agent_t *agent)    { return agent ? agent->status_sig    : IG_SIG_NULL; }
ig_sig_t ig_agent_tok_rate_sig(const ig_agent_t *agent)  { return agent ? agent->tok_rate_sig  : IG_SIG_NULL; }
ig_sig_t ig_agent_turns_rev_sig(const ig_agent_t *agent) { return agent ? agent->turns_rev_sig : IG_SIG_NULL; }
uint32_t ig_agent_turn_count(const ig_agent_t *agent)    { return agent ? agent->turn_count    : 0u; }
uint64_t ig_agent_active_token(const ig_agent_t *agent)  { return agent ? agent->active_token  : 0u; }

bool ig_agent_turn_info(const ig_agent_t *agent, uint32_t turn_idx, ig_agent_turn_info_t *out) {
    if (!agent || !out || turn_idx >= agent->turn_count) return false;
    const ag_turn_t *t = &agent->turns[turn_idx];
    out->role       = t->role;
    out->text_sig   = t->text_sig;
    out->text       = ig_str_buf_cstr(&t->text);
    out->step_count = t->step_count;
    return true;
}

bool ig_agent_step_info(const ig_agent_t *agent, uint32_t turn_idx, uint32_t step_idx,
                        ig_agent_step_info_t *out) {
    if (!agent || !out || turn_idx >= agent->turn_count) return false;
    const ag_turn_t *t = &agent->turns[turn_idx];
    if (step_idx >= t->step_count) return false;
    const ag_step_t *sp = &t->steps[step_idx];
    out->state         = sp->state;
    out->state_sig     = sp->state_sig;
    out->label_sig     = sp->label_sig;
    out->metric_sig    = sp->metric_sig;
    out->code_sig      = sp->code_sig;
    out->expanded_sig  = sp->expanded_sig;
    out->streaming_sig = sp->streaming_sig;
    out->code_title    = ig_str_buf_cstr(&sp->code_title);
    out->has_code      = sp->has_code;
    return true;
}
