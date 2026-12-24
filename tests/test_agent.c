/*
 * Pure-C11 AI & Agent Engine + Design-System Components Verification Suite:
 * - Byte-granular SSE / NDJSON / single-JSON streaming parser (1-byte & arbitrary chunk splits)
 * - Native delta.tool_calls streaming assembly across chunks
 * - Universal inline tool-call extraction (<tool_call>, ```json```, bare JSON, arrays, loose newlines)
 * - Mid-stream envelope suppression (0 raw JSON / 0 fenced C leaks during streaming AND after EOF)
 * - Multi-step sync & async tool loops, placeholder step pop, cancel, stale req_token,
 *   HTTP error rollback, and mid-flight ig_scope_dispose (0 leaks / 0 UAF under ASan+UBSan+LSan)
 * - IG_CHAT_THREAD, IG_TOOL_STEP, IG_CHAT_COMPOSER + short macros + pin-to-bottom scroll +
 *   ig_audit_window across XS (310x620), MD (760x620), XL (1280x760) in Dark & Light (0 defects!)
 */

#include <igni/igni.h>
#include <igni/short.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) \
    do { \
        if (cond) { \
            g_pass++; \
        } else { \
            g_fail++; \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
        } \
    } while (0)

typedef struct {
    uint32_t     send_count;
    uint32_t     cancel_count;
    uint32_t     done_count;
    uint32_t     err_count;
    uint64_t     last_req_token;
    uint64_t     last_cancel_token;
    char         last_endpoint[128];
    char         last_model[64];
    ig_str_buf_t last_body;
    ig_str_buf_t last_done_text;
    ig_str_buf_t last_err;

    uint32_t     tool_exec_count;
    char         tool_names[8][64];
    char         tool_ids[8][64];
    char         tool_args[8][512];
    bool         defer_first_tool;
    char         deferred_call_id[64];
} mock_transport_t;

static void mock_init(mock_transport_t *m) {
    memset(m, 0, sizeof(*m));
    ig_str_buf_init(&m->last_body, ig_alloc_default());
    ig_str_buf_init(&m->last_done_text, ig_alloc_default());
    ig_str_buf_init(&m->last_err, ig_alloc_default());
}

static void mock_free(mock_transport_t *m) {
    ig_str_buf_free(&m->last_body);
    ig_str_buf_free(&m->last_done_text);
    ig_str_buf_free(&m->last_err);
}

static void mock_send_req(ig_ctx_t *ctx, ig_agent_t *agent, uint64_t req_token,
                          const char *endpoint, const char *model,
                          const char *body_json, size_t body_len, void *ud) {
    (void)ctx; (void)agent;
    mock_transport_t *m = (mock_transport_t *)ud;
    m->send_count++;
    m->last_req_token = req_token;
    snprintf(m->last_endpoint, sizeof(m->last_endpoint), "%s", endpoint ? endpoint : "");
    snprintf(m->last_model, sizeof(m->last_model), "%s", model ? model : "");
    ig_str_buf_set(&m->last_body, body_json ? body_json : "", body_len);
}

static void mock_cancel_req(ig_ctx_t *ctx, ig_agent_t *agent, uint64_t req_token, void *ud) {
    (void)ctx; (void)agent;
    mock_transport_t *m = (mock_transport_t *)ud;
    m->cancel_count++;
    m->last_cancel_token = req_token;
}

static void mock_turn_done(ig_ctx_t *ctx, ig_agent_t *agent, uint32_t turn_idx,
                           const char *final_text, void *ud) {
    (void)ctx; (void)agent; (void)turn_idx;
    mock_transport_t *m = (mock_transport_t *)ud;
    m->done_count++;
    ig_str_buf_set_cstr(&m->last_done_text, final_text ? final_text : "");
}

static void mock_error(ig_ctx_t *ctx, ig_agent_t *agent, const char *err_msg, void *ud) {
    (void)ctx; (void)agent;
    mock_transport_t *m = (mock_transport_t *)ud;
    m->err_count++;
    ig_str_buf_set_cstr(&m->last_err, err_msg ? err_msg : "");
}

static void record_tool(mock_transport_t *m, const char *name, const char *call_id, const char *args) {
    if (m->tool_exec_count < 8u) {
        uint32_t i = m->tool_exec_count;
        snprintf(m->tool_names[i], sizeof(m->tool_names[i]), "%s", name ? name : "");
        snprintf(m->tool_ids[i], sizeof(m->tool_ids[i]), "%s", call_id ? call_id : "");
        snprintf(m->tool_args[i], sizeof(m->tool_args[i]), "%s", args ? args : "");
    }
    m->tool_exec_count++;
}

static void tool_write_code(ig_ctx_t *ctx, ig_agent_t *agent, const char *call_id,
                            const char *args_json, void *ud) {
    mock_transport_t *m = (mock_transport_t *)ud;
    record_tool(m, "write_studio_code", call_id, args_json);
    if (m->defer_first_tool && m->tool_exec_count == 1u) {
        snprintf(m->deferred_call_id, sizeof(m->deferred_call_id), "%s", call_id);
        return; /* async completion later */
    }
    ig_agent_tool_finish(ctx, agent, call_id, "{\"ok\":true,\"compiled\":true}");
}

static void tool_resolve_pin(ig_ctx_t *ctx, ig_agent_t *agent, const char *call_id,
                             const char *args_json, void *ud) {
    mock_transport_t *m = (mock_transport_t *)ud;
    record_tool(m, "workbench_resolve_pin", call_id, args_json);
    ig_agent_tool_finish(ctx, agent, call_id, "{\"ok\":true,\"resolved\":true}");
}

static void feed_by_stride(ig_ctx_t *ctx, ig_agent_t *ag, uint64_t tok,
                           const char *data, size_t stride) {
    size_t len = strlen(data);
    for (size_t off = 0u; off < len; off += stride) {
        size_t n = (off + stride <= len) ? stride : (len - off);
        ig_agent_feed_sse(ctx, ag, tok, data + off, n);
    }
}

/* ==================== A. SSE 1-Byte Splits, NDJSON & Single-JSON ==================== */

static void test_sse_chunk_splits_and_formats(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    mock_transport_t m;
    mock_init(&m);

    ig_agent_t *ag = ig_agent_create(ctx, &(ig_agent_desc_t){
        .system_prompt  = "You are a concise C11 assistant.",
        .endpoint       = "http://localhost:11434/v1/chat/completions",
        .model          = "qwen2.5-coder:7b",
        .send_request   = mock_send_req,
        .cancel_request = mock_cancel_req,
        .on_turn_done   = mock_turn_done,
        .on_error       = mock_error,
        .ud             = &m,
    });
    CHECK(ag != NULL, "agent created");

    /* 1. Standard SSE fed 1 byte at a time (with comments, CRLF, \u0021 escape, [DONE]) */
    CHECK(ig_agent_send(ctx, ag, "Say hello", NULL), "send #1 succeeds");
    CHECK(ig_sig_get_bool(ctx, ig_agent_busy_sig(ag)), "agent busy after send");
    CHECK(strstr(ig_str_buf_cstr(&m.last_body), "\"stream\":true") != NULL, "request sets stream:true");
    CHECK(strstr(ig_str_buf_cstr(&m.last_body), "qwen2.5-coder:7b") != NULL, "request includes model");

    const char *sse_payload =
        ": keepalive comment\r\n"
        "event: message\r\n"
        "data: {\"choices\":[{\"delta\":{\"content\":\"Hello \"}}]}\r\n\r\n"
        "data: {\"choices\":[{\"delta\":{\"content\":\"Igni\\u0021\"}}]}\r\n\r\n"
        "data: [DONE]\r\n\r\n";
    feed_by_stride(ctx, ag, m.last_req_token, sse_payload, 1u);
    ig_agent_feed_eof(ctx, ag, m.last_req_token);

    CHECK(!ig_sig_get_bool(ctx, ig_agent_busy_sig(ag)), "idle after EOF");
    CHECK(m.done_count == 1u, "on_turn_done called once");
    CHECK(strcmp(ig_str_buf_cstr(&m.last_done_text), "Hello Igni!") == 0,
          "1-byte SSE stream decoded Hello Igni!");

    /* 2. NDJSON fed in odd 7-byte chunks */
    CHECK(ig_agent_send(ctx, ag, "NDJSON test", NULL), "send #2 succeeds");
    const char *ndjson =
        "{\"message\":{\"content\":\"Part 1 \"}}\n"
        "{\"response\":\"and Part 2\"}\n";
    feed_by_stride(ctx, ag, m.last_req_token, ndjson, 7u);
    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    CHECK(strcmp(ig_str_buf_cstr(&m.last_done_text), "Part 1 and Part 2") == 0,
          "NDJSON 7-byte chunks decoded cleanly");

    /* 3. Pretty-printed multi-line single JSON body (no SSE prefix, no trailing newline) */
    CHECK(ig_agent_send(ctx, ag, "Single JSON test", NULL), "send #3 succeeds");
    const char *pretty_json =
        "{\n"
        "  \"choices\": [\n"
        "    {\n"
        "      \"message\": {\n"
        "        \"content\": \"Single body reply.\"\n"
        "      }\n"
        "    }\n"
        "  ]\n"
        "}";
    feed_by_stride(ctx, ag, m.last_req_token, pretty_json, 13u);
    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    CHECK(strcmp(ig_str_buf_cstr(&m.last_done_text), "Single body reply.") == 0,
          "pretty-printed single JSON decoded on EOF");

    /* 4. JSON helper verification */
    ig_str_buf_t esc;
    ig_str_buf_init(&esc, ig_alloc_default());
    CHECK(ig_agent_json_append_escaped(&esc, "line1\n\"quoted\"\t\\end"), "json_append_escaped succeeds");
    CHECK(strcmp(ig_str_buf_cstr(&esc), "\"line1\\n\\\"quoted\\\"\\t\\\\end\"") == 0,
          "json_append_escaped exact RFC 8259 output");

    ig_str_buf_t val;
    ig_str_buf_init(&val, ig_alloc_default());
    const char *sample_obj = "{\"code\":\"void on_mount() {\\n  return;\\n}\",\"pin_id\":42,\"neg\":-7}";
    CHECK(ig_agent_json_get_str(sample_obj, "code", &val), "json_get_str finds code");
    CHECK(strcmp(ig_str_buf_cstr(&val), "void on_mount() {\n  return;\n}") == 0,
          "json_get_str unescapes newlines");
    int32_t pid = 0, neg = 0;
    CHECK(ig_agent_json_get_i32(sample_obj, "pin_id", &pid) && pid == 42, "json_get_i32 parses 42");
    CHECK(ig_agent_json_get_i32(sample_obj, "neg", &neg) && neg == -7, "json_get_i32 parses -7");
    ig_str_buf_free(&esc);
    ig_str_buf_free(&val);

    mock_free(&m);
    ig_ctx_destroy(ctx);
}

/* ==================== B. Native delta.tool_calls Assembly ==================== */

static void test_native_tool_calls_streaming(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    mock_transport_t m;
    mock_init(&m);

    ig_agent_tool_t tools[2] = {
        { .name = "write_studio_code", .description = "Write C11 code",
          .params_json = "{\"type\":\"object\",\"properties\":{\"code\":{\"type\":\"string\"}}}",
          .execute = tool_write_code, .ud = &m },
        { .name = "workbench_resolve_pin", .description = "Resolve pin",
          .params_json = "{\"type\":\"object\",\"properties\":{\"pin_id\":{\"type\":\"integer\"}}}",
          .execute = tool_resolve_pin, .ud = &m },
    };
    ig_agent_t *ag = ig_agent_create(ctx, &(ig_agent_desc_t){
        .endpoint = "http://localhost:11434/v1/chat/completions",
        .model = "qwen2.5-coder:7b",
        .tools = tools, .tool_count = 2u,
        .send_request = mock_send_req, .on_turn_done = mock_turn_done, .ud = &m,
    });

    CHECK(ig_agent_send(ctx, ag, "Patch and resolve pin 3", NULL), "send native tool test");
    const char *step0_sse =
        "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":1,\"id\":\"call_pin\",\"function\":{\"name\":\"workbench_resolve_\",\"arguments\":\"{\\\"pin_id\\\":\"}}]}}]}\n"
        "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,\"id\":\"call_code\",\"function\":{\"name\":\"write_studio_code\",\"arguments\":\"{\\\"code\\\":\\\"\"}}]}}]}\n"
        "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,\"function\":{\"arguments\":\"int x=1;\\\"}\"}}]}}]}\n"
        "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":1,\"function\":{\"name\":\"pin\",\"arguments\":\"3}\"}}]}}]}\n"
        "data: [DONE]\n";
    feed_by_stride(ctx, ag, m.last_req_token, step0_sse, 5u);
    ig_agent_feed_eof(ctx, ag, m.last_req_token);

    /* Both tools must execute in ascending index order (0 then 1), triggering step 1 request */
    CHECK(m.tool_exec_count == 2u, "both native delta.tool_calls executed");
    CHECK(strcmp(m.tool_names[0], "write_studio_code") == 0, "index 0 executed first");
    CHECK(strcmp(m.tool_names[1], "workbench_resolve_pin") == 0, "index 1 executed second");

    ig_str_buf_t code_v;
    ig_str_buf_init(&code_v, ig_alloc_default());
    int32_t pin_v = 0;
    CHECK(ig_agent_json_get_str(m.tool_args[0], "code", &code_v) &&
          strcmp(ig_str_buf_cstr(&code_v), "int x=1;") == 0, "chunked code args assembled");
    CHECK(ig_agent_json_get_i32(m.tool_args[1], "pin_id", &pin_v) && pin_v == 3,
          "chunked pin_id args assembled");
    ig_str_buf_free(&code_v);

    CHECK(m.send_count == 2u, "step 1 LLM request triggered after sync tools");
    CHECK(strstr(ig_str_buf_cstr(&m.last_body), "\"role\":\"tool\"") != NULL,
          "step 1 body contains role:tool");
    CHECK(strstr(ig_str_buf_cstr(&m.last_body), "call_code") != NULL &&
          strstr(ig_str_buf_cstr(&m.last_body), "call_pin") != NULL,
          "step 1 body contains both tool_call_ids");

    const char *step1_sse = "data: {\"choices\":[{\"delta\":{\"content\":\"Patched and resolved pin 3.\"}}]}\ndata: [DONE]\n";
    ig_agent_feed_sse(ctx, ag, m.last_req_token, step1_sse, strlen(step1_sse));
    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    CHECK(m.done_count == 1u, "turn done after step 1");
    CHECK(strcmp(ig_str_buf_cstr(&m.last_done_text), "Patched and resolved pin 3.") == 0,
          "final prose captured");

    mock_free(&m);
    ig_ctx_destroy(ctx);
}

/* ==================== C. Universal Inline Tool-Call Extraction ==================== */

static void test_inline_tool_calls_extraction(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    mock_transport_t m;
    mock_init(&m);

    ig_agent_tool_t tools[2] = {
        { .name = "write_studio_code", .description = "Write code", .execute = tool_write_code, .ud = &m },
        { .name = "workbench_resolve_pin", .description = "Resolve pin", .execute = tool_resolve_pin, .ud = &m },
    };
    ig_agent_t *ag = ig_agent_create(ctx, &(ig_agent_desc_t){
        .endpoint = "http://localhost:11434/v1/chat/completions",
        .model = "qwen2.5-coder:7b",
        .tools = tools, .tool_count = 2u,
        .send_request = mock_send_req, .on_turn_done = mock_turn_done, .ud = &m,
    });

    /* 1. <tool_call>...</tool_call> with literal unescaped newline inside JSON string */
    ig_agent_send(ctx, ag, "Use tag", NULL);
    const char *tag_json =
        "{\"choices\":[{\"message\":{\"content\":\"<tool_call>{\\\"name\\\":\\\"write_studio_code\\\",\\\"arguments\\\":{\\\"code\\\":\\\"line1\\nline2\\\"}}</tool_call>\"}}]}";
    /* Note: literal newline inside JSON string via raw string test below */
    (void)tag_json;
    const char *loose_tag_sse =
        "data: {\"choices\":[{\"delta\":{\"content\":\"<tool_call>{\\\"name\\\":\\\"write_studio_code\\\",\\\"arguments\\\":{\\\"code\\\":\\\"a\\nb\\\"}}</tool_call>\"}}]}\n";
    ig_agent_feed_sse(ctx, ag, m.last_req_token, loose_tag_sse, strlen(loose_tag_sse));
    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    CHECK(m.tool_exec_count == 1u && strcmp(m.tool_names[0], "write_studio_code") == 0,
          "<tool_call> extracted with literal newline inside string");
    ig_str_buf_t cv;
    ig_str_buf_init(&cv, ig_alloc_default());
    CHECK(ig_agent_json_get_str(m.tool_args[0], "code", &cv) &&
          strcmp(ig_str_buf_cstr(&cv), "a\nb") == 0, "literal newline normalized into valid JSON string");
    ig_str_buf_free(&cv);
    const char *done1 = "data: {\"choices\":[{\"delta\":{\"content\":\"Done.\"}}]}\n";
    ig_agent_feed_sse(ctx, ag, m.last_req_token, done1, strlen(done1));
    ig_agent_feed_eof(ctx, ag, m.last_req_token);

    /* 2. Fenced ```json array with 2 calls including {"function":{"name":...,"parameters":...}} */
    m.tool_exec_count = 0u;
    ig_agent_send(ctx, ag, "Use fenced json array", NULL);
    const char *fenced_sse =
        "data: {\"choices\":[{\"delta\":{\"content\":\"```json\\n[{\\\"name\\\":\\\"write_studio_code\\\",\\\"arguments\\\":{\\\"code\\\":\\\"ok\\\"}},{\\\"function\\\":{\\\"name\\\":\\\"workbench_resolve_pin\\\",\\\"parameters\\\":{\\\"pin_id\\\":9}}}]\\n```\"}}]}\n";
    ig_agent_feed_sse(ctx, ag, m.last_req_token, fenced_sse, strlen(fenced_sse));
    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    CHECK(m.tool_exec_count == 2u, "fenced ```json array extracted both tool calls");
    int32_t p9 = 0;
    CHECK(ig_agent_json_get_i32(m.tool_args[1], "pin_id", &p9) && p9 == 9,
          "parameters alias parsed pin_id=9");
    ig_agent_feed_sse(ctx, ag, m.last_req_token, done1, strlen(done1));
    ig_agent_feed_eof(ctx, ag, m.last_req_token);

    /* 3. Unregistered JSON object in normal prose MUST NOT trigger tool execution */
    m.tool_exec_count = 0u;
    ig_agent_send(ctx, ag, "Show config", NULL);
    const char *prose_obj =
        "data: {\"choices\":[{\"delta\":{\"content\":\"Example: {\\\"name\\\":\\\"Stonebreak\\\",\\\"version\\\":1}\"}}]}\n";
    ig_agent_feed_sse(ctx, ag, m.last_req_token, prose_obj, strlen(prose_obj));
    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    CHECK(m.tool_exec_count == 0u, "unknown JSON object not treated as tool call");
    CHECK(strstr(ig_str_buf_cstr(&m.last_done_text), "Stonebreak") != NULL,
          "non-tool prose preserved intact");

    mock_free(&m);
    ig_ctx_destroy(ctx);
}

/* ==================== D. Mid-Turn Suppression (ZERO JSON / Fenced C Leaks!) ==================== */

static void test_mid_turn_suppression_no_leak(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    mock_transport_t m;
    mock_init(&m);

    ig_agent_tool_t tools[1] = {
        { .name = "write_studio_code", .description = "Write code", .execute = tool_write_code, .ud = &m },
    };
    ig_agent_t *ag = ig_agent_create(ctx, &(ig_agent_desc_t){
        .endpoint = "http://localhost:11434/v1/chat/completions",
        .model = "qwen2.5-coder:7b",
        .tools = tools, .tool_count = 1u,
        .send_request = mock_send_req, .on_turn_done = mock_turn_done, .ud = &m,
    });

    ig_agent_send(ctx, ag, "Update card", NULL);
    uint32_t asst_turn = ig_agent_turn_count(ag) - 1u;

    /* Feed mid-turn prose + bare JSON tool call + redundant ```c block ONE BYTE AT A TIME! */
    const char *hostile_stream =
        "data: {\"choices\":[{\"delta\":{\"content\":\"Updating the card layout now.\\n\\n\"}}]}\n"
        "data: {\"choices\":[{\"delta\":{\"content\":\"{\\\"name\\\":\\\"write_studio_code\\\",\\\"arguments\\\":{\\\"code\\\":\\\"void on_mount(void){}\\\"}}\\n\\n\"}}]}\n"
        "data: {\"choices\":[{\"delta\":{\"content\":\"```c\\nvoid on_mount(void) { /* duplicate */ }\\n```\"}}]}\n"
        "data: [DONE]\n";

    bool leaked_json = false;
    bool leaked_fence = false;
    size_t hlen = strlen(hostile_stream);
    for (size_t i = 0u; i < hlen; i++) {
        ig_agent_feed_sse(ctx, ag, m.last_req_token, hostile_stream + i, 1u);
        ig_agent_turn_info_t ti;
        if (ig_agent_turn_info(ag, asst_turn, &ti) && ti.text) {
            if (strstr(ti.text, "{") != NULL || strstr(ti.text, "\"name\"") != NULL ||
                strstr(ti.text, "write_studio_code") != NULL) {
                leaked_json = true;
            }
            if (strstr(ti.text, "```") != NULL || strstr(ti.text, "duplicate") != NULL) {
                leaked_fence = true;
            }
        }
    }
    CHECK(!leaked_json, "ZERO raw JSON leaked into turn.text at any byte boundary during streaming");
    CHECK(!leaked_fence, "ZERO fenced C block leaked into turn.text during streaming");

    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    CHECK(m.tool_exec_count == 1u, "bare inline JSON tool call extracted on EOF");

    ig_agent_turn_info_t post_eof;
    CHECK(ig_agent_turn_info(ag, asst_turn, &post_eof), "turn info valid after EOF");
    CHECK(strcmp(post_eof.text, "Updating the card layout now.") == 0,
          "turn.text after EOF has ONLY clean prose (0 JSON, 0 fenced C)");

    /* Complete step 1 with prose + another redundant ```c block -> also stripped! */
    const char *step1 =
        "data: {\"choices\":[{\"delta\":{\"content\":\"Layout updated cleanly.\\n\\n```c\\nint unused;\\n```\"}}]}\n";
    feed_by_stride(ctx, ag, m.last_req_token, step1, 1u);
    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    CHECK(ig_agent_turn_info(ag, asst_turn, &post_eof), "turn info valid after final step");
    CHECK(strstr(post_eof.text, "```") == NULL && strstr(post_eof.text, "unused") == NULL,
          "redundant ```c block stripped on post-tool step too");
    CHECK(strcmp(post_eof.text, "Updating the card layout now.\n\nLayout updated cleanly.") == 0,
          "multi-step cleaned prose joined cleanly");

    /* Verify normal prose with braces "{ x, y }" is NOT suppressed */
    ig_agent_send(ctx, ag, "Explain coords", NULL);
    const char *braces_prose =
        "data: {\"choices\":[{\"delta\":{\"content\":\"Use { x, y } coordinates.\"}}]}\n";
    feed_by_stride(ctx, ag, m.last_req_token, braces_prose, 1u);
    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    CHECK(strcmp(ig_str_buf_cstr(&m.last_done_text), "Use { x, y } coordinates.") == 0,
          "normal prose braces { x, y } preserved");

    mock_free(&m);
    ig_ctx_destroy(ctx);
}

/* ==================== E. Sync/Async Loop, Pop Step, Cancel, Rollback & Scope Dispose ==================== */

static void test_lifecycle_async_cancel_rollback_dispose(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    mock_transport_t m;
    mock_init(&m);
    m.defer_first_tool = true;

    ig_agent_tool_t tools[2] = {
        { .name = "write_studio_code", .description = "Write code", .execute = tool_write_code, .ud = &m },
        { .name = "workbench_resolve_pin", .description = "Resolve pin", .execute = tool_resolve_pin, .ud = &m },
    };

    ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, sc);
    ig_agent_t *ag = ig_agent_create(ctx, &(ig_agent_desc_t){
        .system_prompt  = "System",
        .endpoint       = "http://localhost:11434/v1/chat/completions",
        .model          = "qwen2.5-coder:7b",
        .tools          = tools, .tool_count = 2u,
        .send_request   = mock_send_req,
        .cancel_request = mock_cancel_req,
        .on_turn_done   = mock_turn_done,
        .on_error       = mock_error,
        .ud             = &m,
    });
    ig_scope_pop(ctx);

    /* 1. Multi-tool async (write_studio_code) -> sync (workbench_resolve_pin) -> final prose */
    ig_agent_send(ctx, ag, "Fix pin 1", NULL);
    uint32_t tidx = ig_agent_turn_count(ag) - 1u;

    /* Add placeholder step, then real step, then pop placeholder -> chronological order preserved */
    uint32_t placeholder_s = ig_agent_add_step(ctx, ag, tidx, IG_AGENT_STEP_ACTIVE, "Streaming...", "", NULL, NULL);
    uint32_t real_s1       = ig_agent_add_step(ctx, ag, tidx, IG_AGENT_STEP_DONE, "write_studio_code", "12ms", "studio.c", "int a;");
    CHECK(placeholder_s == 0u && real_s1 == 1u, "steps appended");
    CHECK(ig_agent_pop_step(ctx, ag, tidx, 0u), "placeholder step popped cleanly");
    ig_agent_step_info_t s0;
    CHECK(ig_agent_step_info(ag, tidx, 0u, &s0) &&
          strcmp(ig_sig_get_str(ctx, s0.label_sig), "write_studio_code") == 0,
          "chronological step order preserved after pop");

    const char *two_tools =
        "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,\"id\":\"c1\",\"function\":{\"name\":\"write_studio_code\",\"arguments\":\"{\\\"code\\\":\\\"ok\\\"}\"}},{\"index\":1,\"id\":\"c2\",\"function\":{\"name\":\"workbench_resolve_pin\",\"arguments\":\"{\\\"pin_id\\\":1}\"}}]}}]}\n";
    ig_agent_feed_sse(ctx, ag, m.last_req_token, two_tools, strlen(two_tools));
    ig_agent_feed_eof(ctx, ag, m.last_req_token);

    CHECK(m.tool_exec_count == 1u, "paused on async tool #1 before dispatching tool #2");
    CHECK(strcmp(m.deferred_call_id, "c1") == 0, "async call_id c1 captured");

    /* Complete async tool #1 -> automatically runs sync tool #2 -> triggers step 1 LLM request! */
    ig_agent_tool_finish(ctx, ag, "c1", "{\"ok\":true,\"wasm_bytes\":1024}");
    CHECK(m.tool_exec_count == 2u, "tool #2 dispatched synchronously after async tool #1 finished");
    CHECK(m.send_count == 2u, "next LLM step fired after both tools completed");

    /* Stale req_token from step 0 MUST be ignored */
    uint64_t cur_tok = m.last_req_token;
    ig_agent_feed_sse(ctx, ag, cur_tok - 1u, "data: {\"choices\":[{\"delta\":{\"content\":\"STALE\"}}]}\n", 54u);
    ig_agent_feed_eof(ctx, ag, cur_tok - 1u);
    CHECK(ig_sig_get_bool(ctx, ig_agent_busy_sig(ag)), "stale EOF ignored, still busy");

    const char *final_step = "data: {\"choices\":[{\"delta\":{\"content\":\"Pin 1 resolved.\"}}]}\n";
    ig_agent_feed_sse(ctx, ag, cur_tok, final_step, strlen(final_step));
    ig_agent_feed_eof(ctx, ag, cur_tok);
    CHECK(!ig_sig_get_bool(ctx, ig_agent_busy_sig(ag)), "idle after final step");
    CHECK(strcmp(ig_str_buf_cstr(&m.last_done_text), "Pin 1 resolved.") == 0, "final prose exact");

    /* 2. Error rollback on step 0: unanswered user prompt must NOT stay in wire messages */
    ig_agent_send(ctx, ag, "BAD_REQUEST_PROMPT", NULL);
    uint64_t err_tok = m.last_req_token;
    ig_agent_feed_error(ctx, ag, err_tok, "HTTP 503 Unavailable");
    CHECK(m.err_count == 1u && !ig_sig_get_bool(ctx, ig_agent_busy_sig(ag)), "error handled cleanly");
    CHECK(strcmp(ig_sig_get_str(ctx, ig_agent_status_sig(ag)), "HTTP 503 Unavailable") == 0, "error status set");

    ig_agent_send(ctx, ag, "CLEAN_RETRY_PROMPT", NULL);
    CHECK(strstr(ig_str_buf_cstr(&m.last_body), "BAD_REQUEST_PROMPT") == NULL,
          "step-0 error rolled back unanswered user message");
    CHECK(strstr(ig_str_buf_cstr(&m.last_body), "CLEAN_RETRY_PROMPT") != NULL,
          "retry message sent cleanly");

    /* 3. Cancel mid-stream */
    uint64_t can_tok = m.last_req_token;
    ig_agent_cancel(ctx, ag);
    CHECK(m.cancel_count == 1u && m.last_cancel_token == can_tok, "cancel callback invoked with token");
    CHECK(!ig_sig_get_bool(ctx, ig_agent_busy_sig(ag)), "idle after cancel");
    ig_agent_feed_sse(ctx, ag, can_tok, "data: {\"choices\":[{\"delta\":{\"content\":\"IGNORED\"}}]}\n", 56u);
    ig_agent_feed_eof(ctx, ag, can_tok);
    CHECK(m.done_count == 1u, "cancelled token chunks & EOF ignored");

    /* 4. Mid-flight ig_scope_dispose -> cancels request and frees all memory (0 leaks / 0 UAF under ASan!) */
    ig_agent_send(ctx, ag, "In-flight before dispose", NULL);
    uint64_t disp_tok = m.last_req_token;
    ig_scope_dispose(ctx, sc);
    CHECK(m.cancel_count == 2u && m.last_cancel_token == disp_tok,
          "scope disposal mid-flight invoked cancel_request cleanly");

    mock_free(&m);
    ig_ctx_destroy(ctx);
}

typedef struct {
    mock_transport_t *m;
    uint32_t          call_count;
    uint32_t          code_calls;
    bool              saw_stray_backslash;
    bool              saw_monotonic_growth;
    size_t            prev_code_len;
    size_t            last_total_bytes;
    char              last_tool[64];
    char              last_key[32];
    ig_str_buf_t      last_val;
} tool_stream_cap_t;

static void on_test_tool_stream(ig_ctx_t *ctx, ig_agent_t *agent,
                                const char *tool_name, const char *arg_key,
                                const char *partial_val, size_t total_arg_bytes, void *ud) {
    (void)ctx; (void)agent;
    tool_stream_cap_t *c = (tool_stream_cap_t *)ud;
    c->call_count++;
    c->last_total_bytes = total_arg_bytes;
    snprintf(c->last_tool, sizeof(c->last_tool), "%s", tool_name ? tool_name : "");
    snprintf(c->last_key, sizeof(c->last_key), "%s", arg_key ? arg_key : "");
    ig_str_buf_set_cstr(&c->last_val, partial_val ? partial_val : "");
    if (partial_val && partial_val[0]) {
        size_t len = strlen(partial_val);
        c->code_calls++;
        if (len < c->prev_code_len) c->saw_monotonic_growth = false;
        c->prev_code_len = len;
        if (partial_val[len - 1u] == '\\') c->saw_stray_backslash = true;
    }
}

static void stream_cap_reset(tool_stream_cap_t *c) {
    c->call_count = 0u;
    c->code_calls = 0u;
    c->saw_stray_backslash = false;
    c->saw_monotonic_growth = true;
    c->prev_code_len = 0u;
    c->last_total_bytes = 0u;
    c->last_tool[0] = '\0';
    c->last_key[0] = '\0';
    ig_str_buf_clear(&c->last_val);
}

static void cap_send_req(ig_ctx_t *ctx, ig_agent_t *agent, uint64_t req_token,
                         const char *endpoint, const char *model,
                         const char *body_json, size_t body_len, void *ud) {
    tool_stream_cap_t *c = (tool_stream_cap_t *)ud;
    mock_send_req(ctx, agent, req_token, endpoint, model, body_json, body_len, c->m);
}

static void cap_turn_done(ig_ctx_t *ctx, ig_agent_t *agent, uint32_t turn_idx,
                          const char *final_text, void *ud) {
    tool_stream_cap_t *c = (tool_stream_cap_t *)ud;
    mock_turn_done(ctx, agent, turn_idx, final_text, c->m);
}

static void tool_patch_code(ig_ctx_t *ctx, ig_agent_t *agent, const char *call_id,
                            const char *args_json, void *ud) {
    mock_transport_t *m = (mock_transport_t *)ud;
    record_tool(m, "patch_studio_code", call_id, args_json);
    ig_agent_tool_finish(ctx, agent, call_id, "{\"ok\":true,\"patched\":true}");
}

/* ==================== E2. Real-Time Partial Tool-Call Streaming ==================== */

static void test_partial_tool_call_streaming(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    mock_transport_t m;
    mock_init(&m);

    tool_stream_cap_t cap;
    memset(&cap, 0, sizeof(cap));
    cap.m = &m;
    ig_str_buf_init(&cap.last_val, ig_alloc_default());
    stream_cap_reset(&cap);

    ig_agent_tool_t tools[2] = {
        { .name = "write_studio_code", .description = "Write C11 code",
          .params_json = "{\"type\":\"object\",\"properties\":{\"code\":{\"type\":\"string\"}}}",
          .execute = tool_write_code, .ud = &m },
        { .name = "patch_studio_code", .description = "Patch C11 code",
          .params_json = "{\"type\":\"object\",\"properties\":{\"search\":{\"type\":\"string\"},\"replace\":{\"type\":\"string\"}}}",
          .execute = tool_patch_code, .ud = &m },
    };

    ig_agent_t *ag = ig_agent_create(ctx, &(ig_agent_desc_t){
        .endpoint       = "http://localhost:11434/v1/chat/completions",
        .model          = "qwen2.5-coder:7b",
        .tools          = tools,
        .tool_count     = 2u,
        .send_request   = cap_send_req,
        .on_turn_done   = cap_turn_done,
        .on_tool_stream = on_test_tool_stream,
        .ud             = &cap,
    });
    CHECK(ag != NULL, "streaming agent created");

    /* 1. Inline JSON write_studio_code streamed chunk-by-chunk with split \n and \" escapes */
    ig_timers_tick(ctx, 1000u);
    CHECK(ig_agent_send(ctx, ag, "Build a counter card", NULL), "inline stream send succeeds");
    uint32_t asst_t = ig_agent_turn_count(ag) - 1u;

    const char *inline_chunks[] = {
        "data: {\"choices\":[{\"delta\":{\"content\":\"{\\\"name\\\":\\\"write_studio_\"}}]}\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"code\\\",\\\"arguments\\\":{\\\"code\\\":\\\"#include <igni/short.h>\\\\\"}}]}\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"nvoid on_mount(void) {\\\\n  TEXT(\\\\\\\"Hi\"}}]}\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"\\\\\\\");\\\\n}\\\"}}\"}}]}\n",
    };

    bool leaked_json = false;
    uint64_t sim_ms = 1000u;
    for (size_t i = 0u; i < 4u; i++) {
        sim_ms += 100u;
        ig_timers_tick(ctx, sim_ms);
        ig_agent_feed_sse(ctx, ag, m.last_req_token, inline_chunks[i], strlen(inline_chunks[i]));
        ig_agent_turn_info_t ti;
        if (ig_agent_turn_info(ag, asst_t, &ti) && ti.text &&
            (strstr(ti.text, "{") != NULL || strstr(ti.text, "write_studio_code") != NULL)) {
            leaked_json = true;
        }
        if (i == 0u) {
            CHECK(cap.call_count == 0u, "inline on_tool_stream waits until tool name closing quote");
        } else if (i == 1u) {
            CHECK(cap.call_count == 1u && strcmp(cap.last_tool, "write_studio_code") == 0,
                  "inline on_tool_stream fires once tool name closes");
            CHECK(strcmp(cap.last_key, "code") == 0 &&
                  strcmp(ig_str_buf_cstr(&cap.last_val), "#include <igni/short.h>") == 0,
                  "inline partial code stops cleanly before incomplete trailing backslash");
        } else if (i == 2u) {
            CHECK(strcmp(ig_str_buf_cstr(&cap.last_val),
                         "#include <igni/short.h>\nvoid on_mount(void) {\n  TEXT(\"Hi") == 0,
                  "inline partial code unescapes \\n and \\\" mid-stream");
        }
    }
    CHECK(!leaked_json, "ZERO raw JSON leaked into turn.text during inline partial tool streaming");
    CHECK(cap.code_calls == 3u && cap.saw_monotonic_growth && !cap.saw_stray_backslash,
          "inline partial code grew monotonically with zero stray trailing backslash");
    CHECK(strcmp(ig_str_buf_cstr(&cap.last_val),
                 "#include <igni/short.h>\nvoid on_mount(void) {\n  TEXT(\"Hi\");\n}") == 0,
          "inline partial code matches full unescaped C11 source before EOF");

    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    CHECK(m.tool_exec_count == 1u && strcmp(m.tool_names[0], "write_studio_code") == 0,
          "inline write_studio_code executed on EOF");
    const char *fin0 = "data: {\"choices\":[{\"delta\":{\"content\":\"Built counter card.\"}}]}\n";
    ig_agent_feed_sse(ctx, ag, m.last_req_token, fin0, strlen(fin0));
    ig_agent_feed_eof(ctx, ag, m.last_req_token);

    /* 2. Inline patch_studio_code: skips streaming "search", then streams "replace" */
    stream_cap_reset(&cap);
    m.tool_exec_count = 0u;
    ig_timers_tick(ctx, 2000u);
    CHECK(ig_agent_send(ctx, ag, "Patch title", NULL), "patch stream send succeeds");
    const char *patch_chunks[] = {
        "data: {\"choices\":[{\"delta\":{\"content\":\"<tool_call>{\\\"name\\\":\\\"patch_studio_code\\\",\\\"arguments\\\":{\\\"search\\\":\\\"Hi\\\"\"}}]}\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\",\\\"replace\\\":\\\"TEXT(\\\\\\\"Hello\\\\\\\");\\\\n\\\"}}</tool_call>\"}}]}\n",
    };
    ig_timers_tick(ctx, 2100u);
    ig_agent_feed_sse(ctx, ag, m.last_req_token, patch_chunks[0], strlen(patch_chunks[0]));
    CHECK(cap.call_count == 1u && strcmp(cap.last_tool, "patch_studio_code") == 0 &&
          cap.last_key[0] == '\0', "patch_studio_code emits tool name while search streams");
    ig_timers_tick(ctx, 2200u);
    ig_agent_feed_sse(ctx, ag, m.last_req_token, patch_chunks[1], strlen(patch_chunks[1]));
    CHECK(strcmp(cap.last_key, "replace") == 0 &&
          strcmp(ig_str_buf_cstr(&cap.last_val), "TEXT(\"Hello\");\n") == 0,
          "patch_studio_code streams unescaped replace value cleanly");
    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    CHECK(m.tool_exec_count == 1u && strcmp(m.tool_names[0], "patch_studio_code") == 0,
          "patch_studio_code executed on EOF");
    ig_agent_feed_sse(ctx, ag, m.last_req_token, fin0, strlen(fin0));
    ig_agent_feed_eof(ctx, ag, m.last_req_token);

    /* 3. Native delta.tool_calls streaming: progressive partial_val + live tok_rate_sig! */
    stream_cap_reset(&cap);
    m.tool_exec_count = 0u;
    ig_timers_tick(ctx, 3000u);
    CHECK(ig_agent_send(ctx, ag, "Native tool stream", NULL), "native stream send succeeds");
    uint32_t native_t = ig_agent_turn_count(ag) - 1u;

    const char *native_chunks[] = {
        "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,\"id\":\"call_n0\",\"function\":{\"name\":\"write_studio_code\",\"arguments\":\"{\\\"code\\\":\\\"#include <igni/short.h>\\\\\"}}]}}]}\n",
        "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,\"function\":{\"arguments\":\"nvoid on_mount(void) {\\\\n  TEXT(\\\\\\\"OK\\\\\\\");\\\\n}\\\"}\"}}]}}]}\n",
    };

    ig_timers_tick(ctx, 3100u);
    ig_agent_feed_sse(ctx, ag, m.last_req_token, native_chunks[0], strlen(native_chunks[0]));
    CHECK(cap.call_count == 1u && strcmp(cap.last_tool, "write_studio_code") == 0 &&
          strcmp(cap.last_key, "code") == 0 &&
          strcmp(ig_str_buf_cstr(&cap.last_val), "#include <igni/short.h>") == 0,
          "native delta.tool_calls streams partial code and guards incomplete trailing backslash");
    const char *rate_str = ig_sig_get_str(ctx, ig_agent_tok_rate_sig(ag));
    CHECK(rate_str != NULL && strstr(rate_str, "tok/s") != NULL,
          "tok_rate_sig updates live during native delta.tool_calls streaming");

    ig_timers_tick(ctx, 3200u);
    ig_agent_feed_sse(ctx, ag, m.last_req_token, native_chunks[1], strlen(native_chunks[1]));
    CHECK(cap.call_count == 2u && cap.code_calls == 2u && cap.saw_monotonic_growth &&
          !cap.saw_stray_backslash &&
          strcmp(ig_str_buf_cstr(&cap.last_val),
                 "#include <igni/short.h>\nvoid on_mount(void) {\n  TEXT(\"OK\");\n}") == 0,
          "native delta.tool_calls unescapes \\n and \\\" across chunk boundaries");

    ig_agent_turn_info_t nti;
    CHECK(ig_agent_turn_info(ag, native_t, &nti) && nti.text && nti.text[0] == '\0',
          "ZERO raw JSON in turn.text during native delta.tool_calls streaming");

    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    CHECK(m.tool_exec_count == 1u && strcmp(m.tool_names[0], "write_studio_code") == 0,
          "native write_studio_code executed on EOF");
    ig_agent_feed_sse(ctx, ag, m.last_req_token, fin0, strlen(fin0));
    ig_agent_feed_eof(ctx, ag, m.last_req_token);

    ig_str_buf_free(&cap.last_val);
    mock_free(&m);
    ig_ctx_destroy(ctx);
}

/* ==================== F. UI Components, Pin-to-Bottom Scroll & WCAG Audit Matrix ==================== */

static uint32_t run_audit(const ig_ctx_t *ctx, ig_win_t win, const char *tag) {
    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    (void)ig_audit_window(ctx, win, &rep);
    if (rep.count > 0u) {
        fprintf(stderr, "AUDIT [%s]: %u issue(s)\n", tag, (unsigned)rep.count);
        for (uint32_t i = 0u; i < rep.count; i++) {
            fprintf(stderr, "  - %s (measured=%.2f req=%.2f): %s\n",
                    ig_audit_code_name(rep.issues[i].code),
                    (double)rep.issues[i].measured,
                    (double)rep.issues[i].required,
                    rep.issues[i].detail);
        }
    }
    uint32_t cnt = rep.count;
    ig_audit_report_free(&rep);
    return cnt;
}

typedef struct {
    ig_agent_t *agent;
    uint32_t    chip_clicks;
    uint32_t    send_clicks;
    char        last_sent[128];
} ui_test_ud_t;

static void on_ui_chip(ig_ctx_t *ctx, uint32_t idx, const char *label, void *ud) {
    (void)ctx; (void)idx; (void)label;
    ((ui_test_ud_t *)ud)->chip_clicks++;
}

static void on_ui_send(ig_ctx_t *ctx, const char *text, void *ud) {
    (void)ctx;
    ui_test_ud_t *u = (ui_test_ud_t *)ud;
    u->send_clicks++;
    snprintf(u->last_sent, sizeof(u->last_sent), "%s", text ? text : "");
}

static void mount_test_banner(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    IG_MOUNT(ctx, parent) {
        IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER }) {
            IG_BADGE(&(ig_badge_t){ .text = "1 open pin", .tone = IG_TONE_WARNING });
        }
    }
}

static void mount_test_left_slot(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    IG_MOUNT(ctx, parent) {
        IG_BADGE(&(ig_badge_t){ .text = "qwen2.5", .tone = IG_TONE_MUTED });
    }
}

static void test_ui_components_and_wcag_audit_matrix(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "Agent UI Test", 760.0f, 620.0f, 1.0f);

    static const char *const k_chips[2] = { "Audit layout", "Add dark toggle" };
    ui_test_ud_t u = { 0 };
    ig_agent_t *ag = ig_agent_create(ctx, &(ig_agent_desc_t){
        .model = "qwen2.5-coder:7b",
    });
    u.agent = ag;

    ig_doc_t prompt_doc = ig_doc_create_in_scope(ctx, "Build a compact metrics card");
    ig_node_t thread_node = IG_NODE_NULL;

    MOUNT_WIN(ctx, win) {
        BOX(.layout = { .dir = IG_DIR_COL, .fill = true, .pad = pad_rem(0.75f), .gap = rem(0.60f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE }) {
            thread_node = CHAT_THREAD(
                .agent       = ag,
                .empty_title = "Start an agent session",
                .empty_desc  = "Ask the local agent to inspect, edit, and audit your C11 interface.",
                .chips       = k_chips,
                .chip_count  = 2u,
                .on_chip_click = on_ui_chip,
                .ud          = &u,
            );
            CHAT_COMPOSER(
                .agent             = ag,
                .doc               = prompt_doc,
                .mount_banner_slot = mount_test_banner,
                .mount_left_slot   = mount_test_left_slot,
                .on_send           = on_ui_send,
                .ud                = &u,
            );
        }
    }

    CHECK(!ig_node_is_null(thread_node), "IG_CHAT_THREAD mounted");

    /* 1. Audit empty state across XS, MD, XL in Dark & Light */
    const float widths[3]  = { 310.0f, 760.0f, 1280.0f };
    const float heights[3] = { 620.0f, 620.0f, 760.0f };
    const char *bp_names[3] = { "XS", "MD", "XL" };

    for (int theme_i = 0; theme_i < 2; theme_i++) {
        ig_theme_apply_preset(ctx, theme_i == 0 ? IG_PRESET_STONEBREAK_DARK : IG_PRESET_STONEBREAK_LIGHT);
        ig_theme_commit_pending(ctx);
        for (int vi = 0; vi < 3; vi++) {
            ig_win_resize(ctx, win, widths[vi], heights[vi], 1.0f);
            ig_layout_solve(ctx, win);
            char tag[64];
            snprintf(tag, sizeof(tag), "empty-%s-%s", bp_names[vi], theme_i == 0 ? "dark" : "light");
            CHECK(run_audit(ctx, win, tag) == 0u, tag);
        }
    }

    /* 2. Populate multi-turn conversation with streaming prose + tool steps + expanded code drawer */
    uint32_t u0 = ig_agent_append_turn(ctx, ag, IG_AGENT_USER,
                                       "Fix the narrow XS wrapping issue and add a live telemetry card.");
    (void)u0;
    uint32_t a0 = ig_agent_append_turn(ctx, ag, IG_AGENT_ASSISTANT,
                                       "I updated the metrics card to wrap cleanly down to 310px and verified 0 WCAG issues.");
    uint32_t s0 = ig_agent_add_step(ctx, ag, a0, IG_AGENT_STEP_DONE,
                                    "write_studio_code", "18ms", "studio.c",
                                    "void on_mount(ig_ctx_t *ctx) {\n    /* responsive card */\n}");
    uint32_t s1 = ig_agent_add_step(ctx, ag, a0, IG_AGENT_STEP_DONE,
                                    "igni audit --explore", "0 issues", NULL, NULL);
    (void)s1;
    ig_agent_set_step_code(ctx, ag, a0, s0,
                           "void on_mount(ig_ctx_t *ctx) {\n    /* responsive card */\n}", true);

    /* Add enough turns to overflow scroll container and test pin-to-bottom behavior */
    for (int k = 0; k < 6; k++) {
        ig_agent_append_turn(ctx, ag, IG_AGENT_USER, "Follow-up prompt to test vertical thread scrolling cleanly.");
        ig_agent_append_turn(ctx, ag, IG_AGENT_ASSISTANT,
                             "Longer streaming response text verifying that zero-flicker post-layout pin-to-bottom tracks content growth accurately.");
    }

    ig_win_resize(ctx, win, 760.0f, 620.0f, 1.0f);
    ig_layout_solve(ctx, win);
    const ig_layout_out_t *ro = ig_node_get_rect_out(ctx, thread_node);
    CHECK(ro != NULL && ro->content_h > ro->rect.h, "chat thread overflows vertically");
    float max_y = ro->content_h - ro->rect.h;
    CHECK(fabsf(ro->scroll_y - max_y) <= 1.5f, "pin-to-bottom snapped to bottom on layout");

    /* Simulate user scrolling UP -> unpins cleanly */
    ig_rect_t tr = ig_node_rect(ctx, thread_node);
    ig_input_wheel(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0.0f, -120.0f, 100u);
    ig_layout_solve(ctx, win);
    ro = ig_node_get_rect_out(ctx, thread_node);
    float scrolled_up_y = ro->scroll_y;
    CHECK(scrolled_up_y < max_y - 10.0f, "wheel up scrolled thread upward");

    /* Stream more text into last turn -> MUST NOT yank user back to bottom while unpinned! */
    uint32_t last_t = ig_agent_turn_count(ag) - 1u;
    ig_agent_set_turn_text(ctx, ag, last_t,
                           "Streaming more lines...\nLine 2\nLine 3\nLine 4\nLine 5\nLine 6\nLine 7");
    ig_layout_solve(ctx, win);
    ro = ig_node_get_rect_out(ctx, thread_node);
    CHECK(fabsf(ro->scroll_y - scrolled_up_y) <= 1.5f, "unpinned scroll stays where user scrolled");

    /* Appending a new USER turn re-pins automatically */
    ig_agent_append_turn(ctx, ag, IG_AGENT_USER, "Re-pin test message");
    ig_layout_solve(ctx, win);
    ro = ig_node_get_rect_out(ctx, thread_node);
    float new_max_y = ro->content_h - ro->rect.h;
    CHECK(fabsf(ro->scroll_y - new_max_y) <= 1.5f, "new user message re-pins thread to bottom");

    /* 3. Full WCAG & layout audit of populated thread + expanded code drawer + composer across XS/MD/XL Dark & Light */
    for (int theme_i = 0; theme_i < 2; theme_i++) {
        ig_theme_apply_preset(ctx, theme_i == 0 ? IG_PRESET_STONEBREAK_DARK : IG_PRESET_STONEBREAK_LIGHT);
        ig_theme_commit_pending(ctx);
        for (int vi = 0; vi < 3; vi++) {
            ig_win_resize(ctx, win, widths[vi], heights[vi], 1.0f);
            ig_layout_solve(ctx, win);
            char tag[64];
            snprintf(tag, sizeof(tag), "populated-%s-%s", bp_names[vi], theme_i == 0 ? "dark" : "light");
            CHECK(run_audit(ctx, win, tag) == 0u, tag);
        }
    }

    /* 4. Live streaming code drawer audit in Light & Dark */
    ig_agent_set_step_streaming(ctx, ag, a0, s0, true);
    ig_win_resize(ctx, win, 310.0f, 620.0f, 1.0f);
    ig_layout_solve(ctx, win);
    CHECK(run_audit(ctx, win, "live-code-XS-light") == 0u, "live streaming code drawer passes XS light audit");
    ig_theme_apply_preset(ctx, IG_PRESET_STONEBREAK_DARK);
    ig_theme_commit_pending(ctx);
    ig_layout_solve(ctx, win);
    CHECK(run_audit(ctx, win, "live-code-XS-dark") == 0u, "live streaming code drawer passes XS dark audit");

    ig_ctx_destroy(ctx);
}

/* ==================== D2. Control Tag Suppression (<tool_response> / <think>) ==================== */

static void test_control_tag_suppression(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    mock_transport_t m;
    mock_init(&m);

    tool_stream_cap_t cap;
    memset(&cap, 0, sizeof(cap));
    cap.m = &m;
    ig_str_buf_init(&cap.last_val, ig_alloc_default());
    stream_cap_reset(&cap);

    ig_agent_tool_t tools[1] = {
        { .name = "write_studio_code", .description = "Write code", .execute = tool_write_code, .ud = &m },
    };
    ig_agent_t *ag = ig_agent_create(ctx, &(ig_agent_desc_t){
        .endpoint       = "http://localhost:11434/v1/chat/completions",
        .model          = "qwen2.5-coder:7b",
        .tools          = tools, .tool_count = 1u,
        .send_request   = cap_send_req,
        .on_turn_done   = cap_turn_done,
        .on_error       = mock_error,
        .on_tool_stream = on_test_tool_stream,
        .ud             = &cap,
    });

    /* 1. Echoed <tool_response>{"ok":false,...}</tool_response> (0 tool calls) -> 0 leak, clean empty turn */
    CHECK(ig_agent_send(ctx, ag, "Retry build", NULL), "ctrl test #1 send");
    uint32_t t1 = ig_agent_turn_count(ag) - 1u;
    const char *echo_resp =
        "data: {\"choices\":[{\"delta\":{\"content\":\"<tool_response>{\\\"ok\\\":false,\\\"error\\\":\\\"bad\\\"}</tool_response>\"}}]}\n"
        "data: [DONE]\n";
    bool leaked = false;
    for (size_t i = 0u; i < strlen(echo_resp); i++) {
        ig_agent_feed_sse(ctx, ag, m.last_req_token, echo_resp + i, 1u);
        ig_agent_turn_info_t ti;
        if (ig_agent_turn_info(ag, t1, &ti) && ti.text && ti.text[0] != '\0') leaked = true;
    }
    CHECK(!leaked, "ZERO <tool_response> or JSON leaked during 1-byte streaming");
    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    ig_agent_turn_info_t ti1;
    CHECK(ig_agent_turn_info(ag, t1, &ti1) && ti1.text[0] == '\0',
          "empty turn after stripping <tool_response> stays clean at EOF");
    CHECK(m.err_count == 0u && m.done_count == 1u, "echoed <tool_response> finishes cleanly without error");

    /* 2. Unclosed trailing <tool_response>{... -> 0 leak during streaming or at EOF */
    CHECK(ig_agent_send(ctx, ag, "Unclosed test", NULL), "ctrl test #2 send");
    uint32_t t2 = ig_agent_turn_count(ag) - 1u;
    const char *unclosed_resp =
        "data: {\"choices\":[{\"delta\":{\"content\":\"<tool_response>{\\\"ok\\\":false,\\\"error\\\":\\\"trunc\"}}]}\n";
    leaked = false;
    for (size_t i = 0u; i < strlen(unclosed_resp); i++) {
        ig_agent_feed_sse(ctx, ag, m.last_req_token, unclosed_resp + i, 1u);
        ig_agent_turn_info_t ti;
        if (ig_agent_turn_info(ag, t2, &ti) && ti.text && ti.text[0] != '\0') leaked = true;
    }
    CHECK(!leaked, "ZERO unclosed <tool_response> leaked during streaming");
    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    ig_agent_turn_info_t ti2;
    CHECK(ig_agent_turn_info(ag, t2, &ti2) && ti2.text[0] == '\0',
          "unclosed <tool_response> stripped completely at EOF");

    /* 3. <think>reasoning</think>Final answer. + <|tool_response|>...<|/tool_response|> -> only Final answer. */
    CHECK(ig_agent_send(ctx, ag, "Think test", NULL), "ctrl test #3 send");
    uint32_t t3 = ig_agent_turn_count(ag) - 1u;
    const char *think_resp =
        "data: {\"choices\":[{\"delta\":{\"content\":\"<think>secret reasoning</think>\"}}]}\n"
        "data: {\"choices\":[{\"delta\":{\"content\":\"<|tool_response|>{\\\"ok\\\":true}<|/tool_response|>\"}}]}\n"
        "data: {\"choices\":[{\"delta\":{\"content\":\"Final answer.\"}}]}\n";
    leaked = false;
    for (size_t i = 0u; i < strlen(think_resp); i++) {
        ig_agent_feed_sse(ctx, ag, m.last_req_token, think_resp + i, 1u);
        ig_agent_turn_info_t ti;
        if (ig_agent_turn_info(ag, t3, &ti) && ti.text &&
            (strstr(ti.text, "<think>") || strstr(ti.text, "secret") ||
             strstr(ti.text, "tool_response") || strstr(ti.text, "\"ok\""))) {
            leaked = true;
        }
    }
    CHECK(!leaked, "ZERO <think> or <|tool_response|> leaked during streaming");
    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    ig_agent_turn_info_t ti3;
    CHECK(ig_agent_turn_info(ag, t3, &ti3) && strcmp(ti3.text, "Final answer.") == 0,
          "<think>reasoning</think>Final answer. keeps exact Final answer. at EOF");

    /* 4. <tool_response> followed by <tool_call> -> 0 leak, streams code live, executes tool on EOF */
    stream_cap_reset(&cap);
    m.tool_exec_count = 0u;
    CHECK(ig_agent_send(ctx, ag, "Resp then call", NULL), "ctrl test #4 send");
    uint32_t t4 = ig_agent_turn_count(ag) - 1u;
    const char *resp_then_call =
        "data: {\"choices\":[{\"delta\":{\"content\":\"<tool_response>{\\\"ok\\\":false,\\\"error\\\":\\\"err\\\"}</tool_response>\"}}]}\n"
        "data: {\"choices\":[{\"delta\":{\"content\":\"<tool_call>{\\\"name\\\":\\\"write_studio_code\\\",\\\"arguments\\\":{\\\"code\\\":\\\"void on_mount(void){}\\\"}}</tool_call>\"}}]}\n";
    leaked = false;
    for (size_t i = 0u; i < strlen(resp_then_call); i++) {
        ig_agent_feed_sse(ctx, ag, m.last_req_token, resp_then_call + i, 1u);
        ig_agent_turn_info_t ti;
        if (ig_agent_turn_info(ag, t4, &ti) && ti.text && ti.text[0] != '\0') leaked = true;
    }
    CHECK(!leaked, "ZERO leak when <tool_response> is followed by <tool_call>");
    CHECK(cap.call_count > 0u && strcmp(cap.last_tool, "write_studio_code") == 0 &&
          strcmp(ig_str_buf_cstr(&cap.last_val), "void on_mount(void){}") == 0,
          "partial tool-call streaming fires cleanly after </tool_response>");
    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    CHECK(m.tool_exec_count == 1u && strcmp(m.tool_names[0], "write_studio_code") == 0,
          "<tool_call> after <tool_response> executed cleanly on EOF");
    const char *fin = "data: {\"choices\":[{\"delta\":{\"content\":\"Fixed build.\\n```\"}}]}\n";
    ig_agent_feed_sse(ctx, ag, m.last_req_token, fin, strlen(fin));
    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    ig_agent_turn_info_t ti4;
    CHECK(ig_agent_turn_info(ag, t4, &ti4) && strcmp(ti4.text, "Fixed build.") == 0,
          "clean final prose after tool_response -> tool_call -> fix (and bare trailing ``` stripped)");

    ig_str_buf_free(&cap.last_val);
    mock_free(&m);
    ig_ctx_destroy(ctx);
}

/* ==================== G. Pin-Preserving Context-Budget History Compaction ==================== */

static void agt_skip_ws(const char **p) {
    while (**p == ' ' || **p == '\t' || **p == '\n' || **p == '\r') (*p)++;
}
static bool agt_json_val(const char **p, int depth);
static bool agt_json_str(const char **p) {
    if (**p != '"') return false;
    (*p)++;
    while (**p && **p != '"') {
        if ((unsigned char)**p < 0x20u) return false;
        if (**p == '\\') { (*p)++; if (!**p) return false; }
        (*p)++;
    }
    if (**p != '"') return false;
    (*p)++;
    return true;
}
static bool agt_json_val(const char **p, int depth) {
    if (depth > 24) return false;
    agt_skip_ws(p);
    if (**p == '"') return agt_json_str(p);
    if (**p == '{') {
        (*p)++; agt_skip_ws(p);
        if (**p == '}') { (*p)++; return true; }
        for (;;) {
            agt_skip_ws(p);
            if (!agt_json_str(p)) return false;
            agt_skip_ws(p);
            if (**p != ':') return false;
            (*p)++;
            if (!agt_json_val(p, depth + 1)) return false;
            agt_skip_ws(p);
            if (**p == ',') { (*p)++; continue; }
            if (**p == '}') { (*p)++; return true; }
            return false;
        }
    }
    if (**p == '[') {
        (*p)++; agt_skip_ws(p);
        if (**p == ']') { (*p)++; return true; }
        for (;;) {
            if (!agt_json_val(p, depth + 1)) return false;
            agt_skip_ws(p);
            if (**p == ',') { (*p)++; continue; }
            if (**p == ']') { (*p)++; return true; }
            return false;
        }
    }
    if (strncmp(*p, "true", 4) == 0)  { *p += 4; return true; }
    if (strncmp(*p, "false", 5) == 0) { *p += 5; return true; }
    if (strncmp(*p, "null", 4) == 0)  { *p += 4; return true; }
    if (**p == '-') (*p)++;
    if (**p < '0' || **p > '9') return false;
    while (**p >= '0' && **p <= '9') (*p)++;
    if (**p == '.') { (*p)++; if (**p < '0' || **p > '9') return false; while (**p >= '0' && **p <= '9') (*p)++; }
    return true;
}
static bool agt_json_is_valid(const char *s) {
    if (!s || !s[0]) return false;
    const char *p = s;
    if (!agt_json_val(&p, 0)) return false;
    agt_skip_ws(&p);
    return *p == '\0';
}

/* Walks "messages":[...] and checks structural invariants:
 * - first non-system message is "user" (never an orphaned "tool" or "assistant")
 * - every "tool" message immediately follows either an assistant message with "tool_calls" or another "tool" message
 */
static bool agt_messages_have_no_orphans(const char *body, bool expect_sys) {
    const char *mp = strstr(body, "\"messages\":[");
    if (!mp) return false;
    const char *p = mp + 12;
    char prev_role[24] = "";
    bool prev_had_tcs = false;
    uint32_t idx = 0u;
    for (;;) {
        agt_skip_ws(&p);
        if (*p == ']') break;
        if (*p != '{') return false;
        const char *obj_s = p;
        if (!agt_json_val(&p, 0)) return false;
        size_t olen = (size_t)(p - obj_s);
        char *slice = (char *)malloc(olen + 1u);
        if (!slice) return false;
        memcpy(slice, obj_s, olen);
        slice[olen] = '\0';

        ig_str_buf_t role_b;
        ig_str_buf_init(&role_b, ig_alloc_default());
        bool ok_r = ig_agent_json_get_str(slice, "role", &role_b);
        const char *role = ok_r ? ig_str_buf_cstr(&role_b) : "";
        bool has_tcs = (strstr(slice, "\"tool_calls\":[") != NULL);

        bool valid = ok_r;
        if (idx == 0u && expect_sys) {
            valid = valid && (strcmp(role, "system") == 0);
        } else if ((idx == 0u && !expect_sys) || (idx == 1u && expect_sys)) {
            valid = valid && (strcmp(role, "user") == 0);
        }
        if (strcmp(role, "tool") == 0) {
            bool after_tc = (strcmp(prev_role, "assistant") == 0 && prev_had_tcs) ||
                            (strcmp(prev_role, "tool") == 0);
            valid = valid && after_tc;
        }
        snprintf(prev_role, sizeof(prev_role), "%s", role);
        prev_had_tcs = has_tcs;
        ig_str_buf_free(&role_b);
        free(slice);
        if (!valid) return false;
        idx++;
        agt_skip_ws(&p);
        if (*p == ',') { p++; continue; }
        if (*p == ']') break;
        return false;
    }
    return idx > 0u;
}

static void tool_bulky_echo(ig_ctx_t *ctx, ig_agent_t *agent, const char *call_id,
                            const char *args_json, void *ud) {
    mock_transport_t *m = (mock_transport_t *)ud;
    record_tool(m, "bulky_tool", call_id, args_json);
    char big_res[700];
    memset(big_res, 'R', sizeof(big_res));
    memcpy(big_res, "{\"ok\":true,\"payload\":\"", 22u);
    snprintf(big_res + 580, sizeof(big_res) - 580u, "_%s\"}", call_id ? call_id : "x");
    ig_agent_tool_finish(ctx, agent, call_id, big_res);
}

static void run_bulky_turn(ig_ctx_t *ctx, ig_agent_t *ag, mock_transport_t *m,
                           const char *user_msg, const char *call_id,
                           const char *marker, const char *final_reply) {
    CHECK(ig_agent_send(ctx, ag, user_msg, NULL), "compaction turn send");
    char big_code[520];
    memset(big_code, 'X', sizeof(big_code));
    snprintf(big_code + 480, sizeof(big_code) - 480u, "_%s", marker);
    char sse[1024];
    snprintf(sse, sizeof(sse),
             "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,\"id\":\"%s\","
             "\"function\":{\"name\":\"bulky_tool\",\"arguments\":\"{\\\"code\\\":\\\"%s\\\"}\"}}]}}]}\n"
             "data: [DONE]\n",
             call_id, big_code);
    ig_agent_feed_sse(ctx, ag, m->last_req_token, sse, strlen(sse));
    ig_agent_feed_eof(ctx, ag, m->last_req_token);

    char fin[256];
    snprintf(fin, sizeof(fin),
             "data: {\"choices\":[{\"delta\":{\"content\":\"%s\"}}]}\ndata: [DONE]\n",
             final_reply);
    ig_agent_feed_sse(ctx, ag, m->last_req_token, fin, strlen(fin));
    ig_agent_feed_eof(ctx, ag, m->last_req_token);
}

static void test_history_compaction(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    mock_transport_t m;
    mock_init(&m);

    ig_agent_tool_t tools[1] = {
        { .name = "bulky_tool", .description = "Bulky tool",
          .params_json = "{\"type\":\"object\",\"properties\":{\"code\":{\"type\":\"string\"}}}",
          .execute = tool_bulky_echo, .ud = &m },
    };

    /* 1. Pass 1: compact bulky earlier tool args & results while preserving system prompt & active turn */
    ig_agent_t *ag = ig_agent_create(ctx, &(ig_agent_desc_t){
        .system_prompt     = "PINNED_SYSTEM_PROMPT_V1",
        .endpoint          = "http://localhost:11434/v1/chat/completions",
        .model             = "qwen2.5-coder:14b",
        .max_history_bytes = 1000u,
        .tools             = tools,
        .tool_count        = 1u,
        .send_request      = mock_send_req,
        .on_turn_done      = mock_turn_done,
        .ud                = &m,
    });
    run_bulky_turn(ctx, ag, &m, "TURN1_USER_PROMPT", "call_t1", "TURN1_CODE_MARK", "TURN1_REPLY");

    /* Start Turn 2 with its own bulky tool call (> 384 B) to verify active turn stays verbatim while Turn 1 compacts */
    CHECK(ig_agent_send(ctx, ag, "TURN2_ACTIVE_USER", NULL), "turn 2 send");
    const char *body_t2_step0 = ig_str_buf_cstr(&m.last_body);
    CHECK(agt_json_is_valid(body_t2_step0) && agt_messages_have_no_orphans(body_t2_step0, true),
          "Pass 1 request JSON is valid RFC 8259 with zero orphaned tool messages");
    CHECK(strstr(body_t2_step0, "PINNED_SYSTEM_PROMPT_V1") != NULL,
          "Pass 1 preserves pinned system prompt verbatim");
    CHECK(strstr(body_t2_step0, "TURN1_USER_PROMPT") != NULL &&
          strstr(body_t2_step0, "TURN1_REPLY") != NULL &&
          strstr(body_t2_step0, "TURN2_ACTIVE_USER") != NULL,
          "Pass 1 keeps earlier turn conversation text and active turn user prompt");
    CHECK(strstr(body_t2_step0, "TURN1_CODE_MARK") == NULL &&
          strstr(body_t2_step0, "_call_t1") == NULL &&
          strstr(body_t2_step0, "\\\"omitted\\\":") != NULL,
          "Pass 1 compacts bulky (>384B) earlier tool args & results into valid JSON placeholders");

    /* Active turn bulky tool call + bulky tool result MUST stay verbatim in step 1 POST */
    char big_active[520];
    memset(big_active, 'A', sizeof(big_active));
    snprintf(big_active + 470, sizeof(big_active) - 470u, "_ACTIVE_TURN2_CODE");
    char sse_t2[1024];
    snprintf(sse_t2, sizeof(sse_t2),
             "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,\"id\":\"call_t2\","
             "\"function\":{\"name\":\"bulky_tool\",\"arguments\":\"{\\\"code\\\":\\\"%s\\\"}\"}}]}}]}\n"
             "data: [DONE]\n",
             big_active);
    ig_agent_feed_sse(ctx, ag, m.last_req_token, sse_t2, strlen(sse_t2));
    ig_agent_feed_eof(ctx, ag, m.last_req_token);

    const char *body_t2_step1 = ig_str_buf_cstr(&m.last_body);
    CHECK(agt_json_is_valid(body_t2_step1) && agt_messages_have_no_orphans(body_t2_step1, true),
          "active-turn step 1 POST is valid JSON with zero orphans");
    CHECK(strstr(body_t2_step1, "PINNED_SYSTEM_PROMPT_V1") != NULL &&
          strstr(body_t2_step1, "_ACTIVE_TURN2_CODE") != NULL &&
          strstr(body_t2_step1, "_call_t2") != NULL,
          "active turn bulky tool arguments and tool result stay verbatim (never compacted mid-turn)");

    const char *fin_t2 = "data: {\"choices\":[{\"delta\":{\"content\":\"TURN2_REPLY\"}}]}\ndata: [DONE]\n";
    ig_agent_feed_sse(ctx, ag, m.last_req_token, fin_t2, strlen(fin_t2));
    ig_agent_feed_eof(ctx, ag, m.last_req_token);

    /* 2. Pass 2: very tight budget forces dropping oldest completed turn groups cleanly at user boundaries */
    ig_agent_t *ag2 = ig_agent_create(ctx, &(ig_agent_desc_t){
        .system_prompt     = "PINNED_SYS_TIGHT",
        .endpoint          = "http://localhost:11434/v1/chat/completions",
        .model             = "qwen2.5-coder:14b",
        .max_history_bytes = 700u,
        .tools             = tools,
        .tool_count        = 1u,
        .send_request      = mock_send_req,
        .on_turn_done      = mock_turn_done,
        .ud                = &m,
    });
    run_bulky_turn(ctx, ag2, &m, "OLD_TURN_1", "c_old1", "MARK1", "OLD_REPLY_1");
    run_bulky_turn(ctx, ag2, &m, "MID_TURN_2", "c_old2", "MARK2", "MID_REPLY_2");
    CHECK(ig_agent_send(ctx, ag2, "LATEST_ACTIVE_TURN_3", NULL), "tight turn 3 send");
    const char *body_tight = ig_str_buf_cstr(&m.last_body);
    CHECK(agt_json_is_valid(body_tight) && agt_messages_have_no_orphans(body_tight, true),
          "Pass 2 turn-group drop produces valid JSON with zero orphaned tool messages");
    CHECK(strstr(body_tight, "PINNED_SYS_TIGHT") != NULL &&
          strstr(body_tight, "LATEST_ACTIVE_TURN_3") != NULL,
          "Pass 2 preserves system prompt and active turn verbatim");
    CHECK(strstr(body_tight, "OLD_TURN_1") == NULL && strstr(body_tight, "c_old1") == NULL,
          "Pass 2 drops oldest completed turn group completely (user + assistant tool_calls + tool)");
    CHECK(ig_agent_turn_count(ag2) == 6u,
          "UI turn timeline stays completely untouched by wire-time compaction");

    /* 3. 0xFFFFFFFFu disables compaction completely */
    ig_agent_t *ag3 = ig_agent_create(ctx, &(ig_agent_desc_t){
        .system_prompt     = "SYS_NOCOMPACT",
        .endpoint          = "http://localhost:11434/v1/chat/completions",
        .model             = "qwen2.5-coder:14b",
        .max_history_bytes = 0xFFFFFFFFu,
        .tools             = tools,
        .tool_count        = 1u,
        .send_request      = mock_send_req,
        .on_turn_done      = mock_turn_done,
        .ud                = &m,
    });
    run_bulky_turn(ctx, ag3, &m, "KEEP_ALL_1", "c_keep1", "KEEP_MARK_1", "KEEP_REPLY_1");
    CHECK(ig_agent_send(ctx, ag3, "KEEP_ALL_2", NULL), "disabled compaction turn 2 send");
    CHECK(strstr(ig_str_buf_cstr(&m.last_body), "KEEP_MARK_1") != NULL &&
          strstr(ig_str_buf_cstr(&m.last_body), "_c_keep1") != NULL,
          "max_history_bytes == 0xFFFFFFFFu disables compaction completely");

    /* 4. Multi-step same-turn compaction: keeps system, active turn user, and latest step verbatim
     *    while compacting earlier bulky (>256B) steps within the SAME turn under max_history_bytes! */
    ig_agent_t *ag4 = ig_agent_create(ctx, &(ig_agent_desc_t){
        .system_prompt     = "PINNED_SYS_SAME_TURN",
        .endpoint          = "http://localhost:11434/v1/chat/completions",
        .model             = "qwen2.5-coder:7b",
        .max_history_bytes = 1800u,
        .tools             = tools,
        .tool_count        = 1u,
        .send_request      = mock_send_req,
        .on_turn_done      = mock_turn_done,
        .ud                = &m,
    });
    CHECK(ig_agent_send(ctx, ag4, "SAME_TURN_USER_PROMPT", NULL), "same-turn multi-step send");

    /* Step 0: bulky (~300B > 256B threshold, < 384B) tool call + bulky (~600B) tool result */
    char med_code[310];
    memset(med_code, 'M', sizeof(med_code));
    snprintf(med_code + 280, sizeof(med_code) - 280u, "_STEP0_MARK");
    char sse_s0[768];
    snprintf(sse_s0, sizeof(sse_s0),
             "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,\"id\":\"call_s0\","
             "\"function\":{\"name\":\"bulky_tool\",\"arguments\":\"{\\\"code\\\":\\\"%s\\\"}\"}}]}}]}\n"
             "data: [DONE]\n",
             med_code);
    ig_agent_feed_sse(ctx, ag4, m.last_req_token, sse_s0, strlen(sse_s0));
    ig_agent_feed_eof(ctx, ag4, m.last_req_token);

    /* Step 1 request: Step 0 is still the MOST RECENT step -> stays verbatim! */
    const char *body_s1 = ig_str_buf_cstr(&m.last_body);
    CHECK(agt_json_is_valid(body_s1) && agt_messages_have_no_orphans(body_s1, true),
          "same-turn step 1 POST is valid JSON with zero orphans");
    CHECK(strstr(body_s1, "_STEP0_MARK") != NULL && strstr(body_s1, "_call_s0") != NULL,
          "step 0 stays verbatim when it is the most recent step");

    /* Step 1 executes another bulky tool call + bulky result -> triggers Step 2 POST (total > 1800B) */
    char big_s1[520];
    memset(big_s1, 'B', sizeof(big_s1));
    snprintf(big_s1 + 480, sizeof(big_s1) - 480u, "_STEP1_MARK");
    char sse_s1[1024];
    snprintf(sse_s1, sizeof(sse_s1),
             "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,\"id\":\"call_s1\","
             "\"function\":{\"name\":\"bulky_tool\",\"arguments\":\"{\\\"code\\\":\\\"%s\\\"}\"}}]}}]}\n"
             "data: [DONE]\n",
             big_s1);
    ig_agent_feed_sse(ctx, ag4, m.last_req_token, sse_s1, strlen(sse_s1));
    ig_agent_feed_eof(ctx, ag4, m.last_req_token);

    const char *body_s2 = ig_str_buf_cstr(&m.last_body);
    CHECK(agt_json_is_valid(body_s2) && agt_messages_have_no_orphans(body_s2, true),
          "same-turn step 2 POST is valid RFC 8259 JSON with zero orphaned tool messages");
    CHECK(strstr(body_s2, "PINNED_SYS_SAME_TURN") != NULL,
          "same-turn compaction preserves msgs[0] system prompt verbatim");
    CHECK(strstr(body_s2, "SAME_TURN_USER_PROMPT") != NULL,
          "same-turn compaction preserves active turn user prompt verbatim");
    CHECK(strstr(body_s2, "_STEP1_MARK") != NULL && strstr(body_s2, "_call_s1") != NULL,
          "same-turn compaction preserves latest step tool call and tool result verbatim");
    CHECK(strstr(body_s2, "_STEP0_MARK") == NULL && strstr(body_s2, "_call_s0") == NULL &&
          strstr(body_s2, "\\\"omitted\\\":") != NULL,
          "same-turn compaction compacts earlier (>256B) same-turn step args & result cleanly");

    const char *fin_s2 = "data: {\"choices\":[{\"delta\":{\"content\":\"All steps done.\"}}]}\ndata: [DONE]\n";
    ig_agent_feed_sse(ctx, ag4, m.last_req_token, fin_s2, strlen(fin_s2));
    ig_agent_feed_eof(ctx, ag4, m.last_req_token);

    mock_free(&m);
    ig_ctx_destroy(ctx);
}

/* ==================== H. Bounded Suppression Exit (Code Fences & Inline Tool Envelopes) ==================== */

static void test_bounded_suppression_exit(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    mock_transport_t m;
    mock_init(&m);

    ig_agent_tool_t tools[2] = {
        { .name = "write_studio_code", .description = "Write code", .execute = tool_write_code, .ud = &m },
        { .name = "workbench_resolve_pin", .description = "Resolve pin", .execute = tool_resolve_pin, .ud = &m },
    };
    ig_agent_t *ag = ig_agent_create(ctx, &(ig_agent_desc_t){
        .endpoint = "http://localhost:11434/v1/chat/completions",
        .model = "qwen2.5-coder:7b",
        .tools = tools, .tool_count = 2u,
        .send_request = mock_send_req, .on_turn_done = mock_turn_done, .ud = &m,
    });

    /* (a) Prose -> ```c ... ``` -> follow-up prose (after a tool call so ag_strip_redundant_fences runs at EOF):
     *     status = "Drafting code..." during fence (NOT "Preparing tool call..."),
     *     exits cleanly on closing ``` line, streams follow-up prose LIVE before EOF, 0 leaked fence at EOF! */
    CHECK(ig_agent_send(ctx, ag, "Update mixer", NULL), "bounded fence test send");
    uint32_t t_a = ig_agent_turn_count(ag) - 1u;

    const char *step0_tc =
        "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,\"id\":\"c_f0\","
        "\"function\":{\"name\":\"write_studio_code\",\"arguments\":\"{\\\"code\\\":\\\"void on_mount(void){}\\\"}\"}}]}}]}\n"
        "data: [DONE]\n";
    ig_agent_feed_sse(ctx, ag, m.last_req_token, step0_tc, strlen(step0_tc));
    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    CHECK(m.tool_exec_count == 1u, "step 0 tool executed before post-tool fenced step");

    const char *fence_part1 =
        "data: {\"choices\":[{\"delta\":{\"content\":\"Updated the mixer.\\n\\n```c\\nvoid on_mount(void) { /* hidden */ }\\n\"}}]}\n";
    feed_by_stride(ctx, ag, m.last_req_token, fence_part1, 1u);

    const char *st_mid = ig_sig_get_str(ctx, ig_agent_status_sig(ag));
    CHECK(st_mid != NULL && strcmp(st_mid, "Drafting code...") == 0,
          "non-tool ```c fence sets status to 'Drafting code...' (NOT 'Preparing tool call...')");
    ig_agent_turn_info_t ti_mid;
    CHECK(ig_agent_turn_info(ag, t_a, &ti_mid) &&
          strstr(ti_mid.text, "Updated the mixer.") != NULL &&
          strstr(ti_mid.text, "```") == NULL &&
          strstr(ti_mid.text, "hidden") == NULL,
          "during ```c fence, prior prose visible and ZERO code fence leaked");

    /* Feed closing fence line (with leading spaces) + follow-up prose BEFORE EOF */
    const char *fence_part2 =
        "data: {\"choices\":[{\"delta\":{\"content\":\"  ```\\n\\nAll controls now reset to 50.\"}}]}\n";
    feed_by_stride(ctx, ag, m.last_req_token, fence_part2, 1u);

    const char *st_after = ig_sig_get_str(ctx, ig_agent_status_sig(ag));
    CHECK(st_after != NULL && strcmp(st_after, "Streaming...") == 0,
          "closing ``` fence line exits Drafting code... cleanly back to Streaming...");
    CHECK(ig_agent_turn_info(ag, t_a, &ti_mid) &&
          strstr(ti_mid.text, "All controls now reset to 50.") != NULL &&
          strstr(ti_mid.text, "```") == NULL &&
          strstr(ti_mid.text, "hidden") == NULL,
          "follow-up prose streams LIVE BEFORE EOF with zero leaked fence");

    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    CHECK(ig_agent_turn_info(ag, t_a, &ti_mid) &&
          strcmp(ti_mid.text, "Updated the mixer.\n\nAll controls now reset to 50.") == 0,
          "EOF clean prose has both pre- and post-fence prose and zero leaked fence");

    /* (a2) Also verify ```c11 fence fed 1 byte at a time (prefix handling) */
    CHECK(ig_agent_send(ctx, ag, "Show C11", NULL), "c11 fence send");
    uint32_t t_a2 = ig_agent_turn_count(ag) - 1u;
    const char *c11_p1 = "data: {\"choices\":[{\"delta\":{\"content\":\"```c11\\nint k = 1;\\n\"}}]}\n";
    feed_by_stride(ctx, ag, m.last_req_token, c11_p1, 1u);
    CHECK(strcmp(ig_sig_get_str(ctx, ig_agent_status_sig(ag)), "Drafting code...") == 0,
          "1-byte ```c11 fence enters Drafting code... cleanly");
    const char *c11_p2 = "data: {\"choices\":[{\"delta\":{\"content\":\"```\\nReady to compile.\"}}]}\n";
    feed_by_stride(ctx, ag, m.last_req_token, c11_p2, 1u);
    CHECK(ig_agent_turn_info(ag, t_a2, &ti_mid) &&
          strcmp(ti_mid.text, "Ready to compile.") == 0,
          "closing ```c11 fence with no prior prose resumes PROBE and streams follow-up live before EOF");
    ig_agent_feed_eof(ctx, ag, m.last_req_token);

    /* (b) <tool_call>...</tool_call> followed by prose: exits at </tool_call>,
     *     streams prose LIVE before EOF, AND executes the tool call cleanly on EOF! */
    m.tool_exec_count = 0u;
    CHECK(ig_agent_send(ctx, ag, "Call tool then explain", NULL), "bounded tool_call test send");
    uint32_t t_b = ig_agent_turn_count(ag) - 1u;

    const char *tc_p1 =
        "data: {\"choices\":[{\"delta\":{\"content\":\"<tool_call>{\\\"name\\\":\\\"write_studio_code\\\",\\\"arguments\\\":{\\\"code\\\":\\\"void on_mount(void){}\\\"}}</tool_call>\"}}]}\n";
    feed_by_stride(ctx, ag, m.last_req_token, tc_p1, 1u);
    CHECK(ig_agent_turn_info(ag, t_b, &ti_mid) && ti_mid.text[0] == '\0',
          "ZERO <tool_call> JSON leaked during 1-byte streaming");

    const char *tc_p2 =
        "data: {\"choices\":[{\"delta\":{\"content\":\"\\nApplying your reset button now.\"}}]}\n";
    feed_by_stride(ctx, ag, m.last_req_token, tc_p2, 1u);
    CHECK(ig_agent_turn_info(ag, t_b, &ti_mid) &&
          strcmp(ti_mid.text, "Applying your reset button now.") == 0,
          "prose after </tool_call> streams LIVE BEFORE EOF");
    CHECK(strcmp(ig_sig_get_str(ctx, ig_agent_status_sig(ag)), "Streaming...") == 0,
          "status exits Preparing tool call... cleanly after </tool_call>");

    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    CHECK(m.tool_exec_count == 1u && strcmp(m.tool_names[0], "write_studio_code") == 0,
          "<tool_call> still extracted and executed cleanly on EOF");
    const char *tc_fin = "data: {\"choices\":[{\"delta\":{\"content\":\"Compiled cleanly.\"}}]}\ndata: [DONE]\n";
    ig_agent_feed_sse(ctx, ag, m.last_req_token, tc_fin, strlen(tc_fin));
    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    CHECK(ig_agent_turn_info(ag, t_b, &ti_mid) &&
          strcmp(ti_mid.text, "Applying your reset button now.\n\nCompiled cleanly.") == 0,
          "final multi-step prose clean after bounded <tool_call> exit");

    /* (b2) ```json ... ``` inline tool fence followed by prose -> exits on closing ``` before EOF, executes tool on EOF */
    m.tool_exec_count = 0u;
    CHECK(ig_agent_send(ctx, ag, "Fenced json tool then prose", NULL), "bounded ```json test send");
    uint32_t t_b2 = ig_agent_turn_count(ag) - 1u;
    const char *jf_p1 =
        "data: {\"choices\":[{\"delta\":{\"content\":\"```json\\n{\\\"name\\\":\\\"workbench_resolve_pin\\\",\\\"arguments\\\":{\\\"id\\\":7}}\\n\"}}]}\n";
    feed_by_stride(ctx, ag, m.last_req_token, jf_p1, 1u);
    CHECK(strcmp(ig_sig_get_str(ctx, ig_agent_status_sig(ag)), "Preparing tool call...") == 0,
          "```json tool fence sets status to 'Preparing tool call...'");
    const char *jf_p2 =
        "data: {\"choices\":[{\"delta\":{\"content\":\"```\\nResolving pin 7.\"}}]}\n";
    feed_by_stride(ctx, ag, m.last_req_token, jf_p2, 1u);
    CHECK(ig_agent_turn_info(ag, t_b2, &ti_mid) &&
          strcmp(ti_mid.text, "Resolving pin 7.") == 0,
          "prose after ```json...``` streams LIVE BEFORE EOF");
    ig_agent_feed_eof(ctx, ag, m.last_req_token);
    CHECK(m.tool_exec_count == 1u && strcmp(m.tool_names[0], "workbench_resolve_pin") == 0,
          "```json tool call still extracted and executed cleanly on EOF");
    ig_agent_feed_sse(ctx, ag, m.last_req_token, tc_fin, strlen(tc_fin));
    ig_agent_feed_eof(ctx, ag, m.last_req_token);

    mock_free(&m);
    ig_ctx_destroy(ctx);
}

int main(void) {
    test_sse_chunk_splits_and_formats();
    test_native_tool_calls_streaming();
    test_inline_tool_calls_extraction();
    test_mid_turn_suppression_no_leak();
    test_lifecycle_async_cancel_rollback_dispose();
    test_partial_tool_call_streaming();
    test_control_tag_suppression();
    test_history_compaction();
    test_bounded_suppression_exit();
    test_ui_components_and_wcag_audit_matrix();

    printf("test_agent: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
