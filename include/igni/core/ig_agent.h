#ifndef IGNI_AGENT_H
#define IGNI_AGENT_H

#include "ig_types.h"
#include "ig_scene.h"
#include "ig_signal.h"
#include "ig_event.h"
#include "ig_builder.h"
#include "ig_doc.h"
#include "ig_components.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Transport-Agnostic AI & Agent System (Pure ISO C11) ====================
 * Pure ISO C11 OpenAI-compatible streaming agent engine (`ig_agent_t`) + first-class
 * Stonebreak Core AI design-system components (`IG_CHAT_THREAD`, `IG_TOOL_STEP`,
 * `IG_CHAT_COMPOSER`).
 *
 * Guarantees:
 * - ZERO OS, POSIX, HTTP, TLS, socket, GPU, or font headers in core
 * - Scope-owned lifecycle (`ig_scope_t`) with monotonic request tokens (0 leaks / 0 UAF)
 * - Byte-granular SSE / NDJSON / JSON streaming + mid-stream tool-envelope suppression
 * - Native `delta.tool_calls` + universal inline tool-call extraction (`<tool_call>`,
 *   ```json```, bare brace-balanced JSON objects/arrays with loose newline recovery)
 * - Dead-code strips to 0 B in WASM/native binaries when unused.
 */

typedef struct ig_agent ig_agent_t;

enum {
    IG_AGENT_USER = 0,
    IG_AGENT_ASSISTANT,
    IG_AGENT_SYSTEM
};
typedef uint8_t ig_agent_turn_role_t;

enum {
    IG_AGENT_STEP_ACTIVE = 0,
    IG_AGENT_STEP_DONE,
    IG_AGENT_STEP_WARN,
    IG_AGENT_STEP_ERROR
};
typedef uint8_t ig_agent_step_state_t;

/* -------------------- Tool & Transport Callback Signatures -------------------- */

typedef void (*ig_agent_tool_exec_fn)(ig_ctx_t *ctx, ig_agent_t *agent,
                                      const char *call_id, const char *args_json, void *ud);

typedef struct {
    const char           *name;
    const char           *description;
    const char           *params_json; /* JSON Schema object (NULL -> {"type":"object","properties":{}}) */
    ig_agent_tool_exec_fn execute;
    void                 *ud;
} ig_agent_tool_t;

typedef void (*ig_agent_transport_fn)(ig_ctx_t *ctx, ig_agent_t *agent, uint64_t req_token,
                                      const char *endpoint, const char *model,
                                      const char *body_json, size_t body_len, void *ud);

typedef void (*ig_agent_cancel_fn)(ig_ctx_t *ctx, ig_agent_t *agent, uint64_t req_token, void *ud);

typedef void (*ig_agent_turn_done_fn)(ig_ctx_t *ctx, ig_agent_t *agent,
                                      uint32_t turn_idx, const char *final_text, void *ud);

typedef void (*ig_agent_error_fn)(ig_ctx_t *ctx, ig_agent_t *agent,
                                  const char *err_msg, void *ud);

typedef void (*ig_agent_status_fn)(ig_ctx_t *ctx, ig_agent_t *agent,
                                   const char *status, void *ud);

typedef void (*ig_agent_tool_stream_fn)(ig_ctx_t *ctx, ig_agent_t *agent,
                                        const char *tool_name,
                                        const char *arg_key,
                                        const char *partial_val,
                                        size_t total_arg_bytes,
                                        void *ud);

typedef struct {
    const char             *system_prompt;
    const char             *endpoint;
    const char             *model;
    float                   temperature;     /* default 0.2f unless has_temperature == true */
    bool                    has_temperature; /* set true to allow explicit 0.0f temperature */
    uint32_t                max_steps;       /* max tool-call round-trips per turn (default 6) */
    uint32_t                max_history_bytes; /* non-system wire history budget (0=14000B, 0xFFFFFFFFu=off) */
    const ig_agent_tool_t  *tools;
    uint32_t                tool_count;
    ig_agent_transport_fn   send_request;
    ig_agent_cancel_fn      cancel_request;
    ig_agent_turn_done_fn   on_turn_done;
    ig_agent_error_fn       on_error;
    ig_agent_status_fn      on_status;
    ig_agent_tool_stream_fn on_tool_stream;
    void                   *ud;
} ig_agent_desc_t;

/* -------------------- Lifecycle, Config & Streaming Feed APIs -------------------- */

/* Creates a scope-owned agent instance (auto-disposed with active ig_scope_t). */
ig_agent_t *ig_agent_create(ig_ctx_t *ctx, const ig_agent_desc_t *desc);

/* Cancels any in-flight request and clears all conversation history, turns, and steps. */
void        ig_agent_reset(ig_ctx_t *ctx, ig_agent_t *agent);

void        ig_agent_set_endpoint(ig_ctx_t *ctx, ig_agent_t *agent, const char *endpoint);
void        ig_agent_set_model(ig_ctx_t *ctx, ig_agent_t *agent, const char *model);
void        ig_agent_set_system_prompt(ig_ctx_t *ctx, ig_agent_t *agent, const char *prompt);
const char *ig_agent_endpoint(const ig_agent_t *agent);
const char *ig_agent_model(const ig_agent_t *agent);

/* Appends user turn + empty assistant turn, builds OpenAI JSON body, and invokes send_request. */
bool        ig_agent_send(ig_ctx_t *ctx, ig_agent_t *agent,
                          const char *user_prompt, const char *extra_context);

/* Increments generation token, calls cancel_request, and marks agent idle cleanly. */
void        ig_agent_cancel(ig_ctx_t *ctx, ig_agent_t *agent);

/* Streaming transport feed APIs (safe to feed 1-byte..64KB arbitrary chunk splits). */
void        ig_agent_feed_sse(ig_ctx_t *ctx, ig_agent_t *agent, uint64_t req_token,
                              const char *chunk, size_t len);
void        ig_agent_feed_eof(ig_ctx_t *ctx, ig_agent_t *agent, uint64_t req_token);
void        ig_agent_feed_error(ig_ctx_t *ctx, ig_agent_t *agent, uint64_t req_token,
                                const char *err_msg);

/* Completes a sync or async tool call (re-entrant safe), appends tool message & continues loop. */
void        ig_agent_tool_finish(ig_ctx_t *ctx, ig_agent_t *agent,
                                 const char *call_id, const char *result_json);

/* -------------------- Programmatic Turn & Step Timeline APIs -------------------- */

uint32_t    ig_agent_append_turn(ig_ctx_t *ctx, ig_agent_t *agent,
                                 ig_agent_turn_role_t role, const char *initial_text);
void        ig_agent_set_turn_text(ig_ctx_t *ctx, ig_agent_t *agent,
                                   uint32_t turn_idx, const char *text);
uint32_t    ig_agent_add_step(ig_ctx_t *ctx, ig_agent_t *agent, uint32_t turn_idx,
                              ig_agent_step_state_t state, const char *label, const char *metric,
                              const char *code_title, const char *code_text);
void        ig_agent_update_step(ig_ctx_t *ctx, ig_agent_t *agent, uint32_t turn_idx,
                                 uint32_t step_idx, ig_agent_step_state_t state,
                                 const char *label, const char *metric);
void        ig_agent_set_step_code(ig_ctx_t *ctx, ig_agent_t *agent, uint32_t turn_idx,
                                   uint32_t step_idx, const char *code_text, bool expanded);
void        ig_agent_set_step_streaming(ig_ctx_t *ctx, ig_agent_t *agent, uint32_t turn_idx,
                                        uint32_t step_idx, bool streaming);
bool        ig_agent_pop_step(ig_ctx_t *ctx, ig_agent_t *agent,
                              uint32_t turn_idx, uint32_t step_idx);
void        ig_agent_collapse_all_steps(ig_ctx_t *ctx, ig_agent_t *agent);

/* -------------------- Pure-C11 JSON Helpers for Tool Handlers -------------------- */

bool        ig_agent_json_get_str(const char *json, const char *key, ig_str_buf_t *out_buf);
bool        ig_agent_json_get_i32(const char *json, const char *key, int32_t *out_val);
bool        ig_agent_json_append_escaped(ig_str_buf_t *out_buf, const char *str);

/* -------------------- Reactive Signals & Inspection -------------------- */

ig_sig_t    ig_agent_busy_sig(const ig_agent_t *agent);       /* bool */
ig_sig_t    ig_agent_status_sig(const ig_agent_t *agent);     /* str */
ig_sig_t    ig_agent_tok_rate_sig(const ig_agent_t *agent);   /* str */
ig_sig_t    ig_agent_turns_rev_sig(const ig_agent_t *agent);  /* i32 */

uint32_t    ig_agent_turn_count(const ig_agent_t *agent);
uint64_t    ig_agent_active_token(const ig_agent_t *agent);

typedef struct {
    ig_agent_turn_role_t role;
    ig_sig_t             text_sig;
    const char          *text;
    uint32_t             step_count;
} ig_agent_turn_info_t;

typedef struct {
    ig_agent_step_state_t state;
    ig_sig_t              state_sig;
    ig_sig_t              label_sig;
    ig_sig_t              metric_sig;
    ig_sig_t              code_sig;
    ig_sig_t              expanded_sig;
    ig_sig_t              streaming_sig;
    const char           *code_title;
    bool                  has_code;
} ig_agent_step_info_t;

bool        ig_agent_turn_info(const ig_agent_t *agent, uint32_t turn_idx,
                               ig_agent_turn_info_t *out);
bool        ig_agent_step_info(const ig_agent_t *agent, uint32_t turn_idx, uint32_t step_idx,
                               ig_agent_step_info_t *out);

/* ==================== First-Class AI Design-System Components ==================== */

/* 1. IG_TOOL_STEP — Stepped tonal tool execution row with optional collapsible code drawer */
typedef struct {
    const char           *label;         /* static label when label_sig is NULL */
    const char           *metric;        /* static right-aligned metric when metric_sig is NULL */
    const char           *code_title;    /* optional code drawer header title */
    const char           *code;          /* optional static code payload */
    const char           *a11y_label;    /* optional accessible label override */
    ig_sig_t              state_sig;     /* optional reactive i32 (ig_agent_step_state_t) */
    ig_sig_t              label_sig;     /* optional reactive str label */
    ig_sig_t              metric_sig;    /* optional reactive str metric */
    ig_sig_t              code_sig;      /* optional reactive str code payload (live streaming!) */
    ig_sig_t              expanded_sig;  /* optional bidirectional bool signal for drawer state */
    ig_sig_t              streaming_sig; /* optional bool signal: live stream view vs IG_CODE_BLOCK */
    ig_agent_step_state_t state;         /* static initial state when state_sig is NULL */
    ig_lang_t             lang;          /* syntax highlight language (default IG_LANG_C11) */
    bool                  expanded;      /* initial expanded state when expanded_sig is NULL */
} ig_tool_step_t;

ig_node_t ig_build_tool_step(ig_ctx_t *ctx, const ig_tool_step_t *spec);

/* 2. IG_CHAT_THREAD — Zero-flicker pin-to-bottom conversation thread with streaming prose & steps */
typedef struct {
    ig_agent_t        *agent;            /* required: live agent & turn/step store */
    const char        *assistant_label;  /* header label for assistant turns (default "Agent") */
    const char        *empty_title;      /* optional empty-state heading when turn_count == 0 */
    const char        *empty_desc;       /* optional empty-state description */
    const char *const *chips;            /* optional quick-prompt chip labels shown in empty state */
    void             (*on_chip_click)(ig_ctx_t *ctx, uint32_t chip_idx, const char *label, void *ud);
    ig_mount_fn        mount_empty;      /* optional custom empty-state mount callback */
    void              *ud;               /* user data passed to on_chip_click / mount_empty */
    const char        *a11y_label;       /* default "Chat conversation" */
    uint32_t           chip_count;
    ig_len_t           w;                /* default 100% */
    ig_len_t           h;                /* default ig_grow(1.0f) */
    ig_icon_t          assistant_icon;   /* header icon (default IG_ICON_SPARKLES) */
    ig_lang_t          code_lang;        /* syntax language for tool code drawers (default IG_LANG_C11) */
    bool               fill;             /* true = grow to fill parent height */
    bool               no_pin_bottom;    /* false (default) = zero-flicker post-layout pin-to-bottom */
} ig_chat_thread_t;

ig_node_t ig_build_chat_thread(ig_ctx_t *ctx, const ig_chat_thread_t *spec);

/* 3. IG_CHAT_COMPOSER — Fixed-height footer prompt composer with Send/Stop, tok/s & accessory slots */
typedef struct {
    ig_agent_t *agent;             /* optional (recommended): auto-binds busy, tok/s, send/cancel */
    ig_doc_t    doc;               /* optional; auto-created scope-owned ig_doc_t if IG_DOC_NULL */
    const char *placeholder;       /* default "Message the agent..." */
    const char *send_label;        /* default "Send" */
    const char *stop_label;        /* default "Stop" */
    const char *a11y_label;        /* default "Chat prompt composer" */
    uint32_t    min_rows;          /* default 2 */
    uint32_t    max_rows;          /* default 5 */
    ig_sig_t    busy_sig;          /* optional override (defaults to ig_agent_busy_sig(agent)) */
    ig_sig_t    tok_rate_sig;      /* optional override (defaults to ig_agent_tok_rate_sig(agent)) */
    bool        hide_tok_rate;     /* true = hide live tok/s readout */
    bool        disabled;
    ig_mount_fn mount_banner_slot; /* optional top contextual banner slot (e.g. "Fix 1 open pin") */
    ig_mount_fn mount_left_slot;   /* optional left footer accessory slot (e.g. model/speed picker) */
    void      (*on_send)(ig_ctx_t *ctx, const char *text, void *ud);
    void      (*on_cancel)(ig_ctx_t *ctx, void *ud);
    void       *ud;
} ig_chat_composer_t;

ig_node_t ig_build_chat_composer(ig_ctx_t *ctx, const ig_chat_composer_t *spec);

/* -------------------- Declarative Pure-C11 Macros -------------------- */

#define IG_TOOL_STEP(...)     ig_build_tool_step(_ig_ctx, (__VA_ARGS__))
#define IG_CHAT_THREAD(...)   ig_build_chat_thread(_ig_ctx, (__VA_ARGS__))
#define IG_CHAT_COMPOSER(...) ig_build_chat_composer(_ig_ctx, (__VA_ARGS__))

#ifdef __cplusplus
}
#endif

#endif /* IGNI_AGENT_H */
