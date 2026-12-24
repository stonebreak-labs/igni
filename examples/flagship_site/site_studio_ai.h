#ifndef IGNI_FLAGSHIP_SITE_STUDIO_AI_H
#define IGNI_FLAGSHIP_SITE_STUDIO_AI_H

#include "site_state.h"
#include "site_studio_demos.h"
#include <igni/workbench/ig_workbench.h>
#include <stdlib.h>

/* ==================== Agentic UI Studio — Pure-C11 Agent State & Prompt Spec ==================== */

#if !defined(IG_WASM_CHUNK) || !defined(IG_WASM_CHUNK_STUDIO_AI)
#define STUDIO_HAS_DEMOS 1
#else
#define STUDIO_HAS_DEMOS 0
#endif

#if !defined(IG_WASM_CHUNK) || defined(IG_WASM_CHUNK_STUDIO_AI)
#define STUDIO_HAS_LOCAL_AI 1
#else
#define STUDIO_HAS_LOCAL_AI 0
#endif

#define STUDIO_PROMPT_CHIPS         4u
#define STUDIO_SERVER_PRESET_COUNT  3u
#define STUDIO_STEP_NONE            0xFFFFFFFFu

typedef enum {
    STUDIO_RATE_10  = 0,
    STUDIO_RATE_100 = 1,
    STUDIO_RATE_1K  = 2
} studio_rate_preset_t;

typedef enum {
    STUDIO_CTX_NONE    = 0,
    STUDIO_CTX_PINS    = 1,
    STUDIO_CTX_AB_BAKE = 2,
    STUDIO_CTX_AUTOFIX = 3
} studio_ctx_kind_t;

#if STUDIO_HAS_DEMOS
static const char *const k_studio_rate_labels[3] = {
    "10/s", "100/s", "1k/s"
};
#endif

#if STUDIO_HAS_LOCAL_AI
static const char *const k_studio_prompt_chip_labels[STUDIO_PROMPT_CHIPS] = {
    "Thermal Meter",
    "Pricing Grid",
    "Audio Mixer",
    "Deploy Checklist",
};

static const char *const k_studio_prompt_chip_texts[STUDIO_PROMPT_CHIPS] = {
    "Build a CPU thermal meter card with a temperature slider, warning badge above 80C, progress bar, and Reset button.",
    "Create a responsive 3-card pricing tier grid (Starter, Pro, Team) with feature badges and a plan selection signal.",
    "Make a 3-channel audio mixer card (Master, Music, Voice sliders) with a Mute All toggle and formatted dB readout.",
    "Build a compact deploy checklist card with 3 checkboxes, a live completion progress bar, and a Ship Release button.",
};

typedef struct {
    const char *label;
    const char *endpoint;
    const char *model;
} studio_server_preset_t;

static const studio_server_preset_t k_studio_server_presets[STUDIO_SERVER_PRESET_COUNT] = {
    { "Ollama",    "http://localhost:11434/v1/chat/completions", "qwen2.5-coder:14b" },
    { "llama.cpp", "http://localhost:8080/v1/chat/completions",  "qwen2.5-coder-14b-instruct" },
    { "LM Studio", "http://localhost:1234/v1/chat/completions",  "qwen2.5-coder-14b-instruct" },
};

/* Live-proven system prompt + single-type ig_sig_t <igni/short.h> cheatsheet (0 bytes in JS!) */
static const char k_studio_ai_system_prompt[] =
    "You are an Igni pure-ISO-C11 UI coding agent paired with the live Igni Workbench.\n"
    "Workflow:\n"
    "- ALWAYS use Workbench tools: write_studio_code({ code }) for new UIs, or read_studio_code() then patch_studio_code({ search, replace }) for small edits.\n"
    "- NEVER emit ```c fences, raw JSON, or <tool_response> tags; reply in 1-2 plain-English sentences.\n"
    "- write/patch compiles live and audits WCAG ({ ok, compile_ms, error, audit_issues, issues, open_pins, open_pin_ids, first_issue }). If ok is false or audit_issues > 0, you MUST call write_studio_code with a fixed complete file before replying (never loop patch_studio_code).\n"
    "- Use workbench_set_breakpoint / workbench_set_theme({ theme: \"dark\"|\"light\" }) to audit responsive widths and Dark/Light contrast.\n"
    "- If open_pins > 0: FIRST fix studio.c, THEN call workbench_resolve_pin({ id, reply }) for each ID in open_pin_ids.\n"
    "Igni C11 (<igni/short.h>) API:\n"
    "- Header: `#include <igni/short.h>` (ZERO OS/POSIX/stdio/stdlib/math.h headers; no log10f/powf -- use simple arithmetic like `dB = -60 + (int)(v * 0.6f)`). Entry: `void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud)`. State: `my_t *s = STATE(ctx, my_t);`.\n"
    "- Signals & Memos (ONE uniform type `ig_sig_t` everywhere -- NEVER use `ig_tsig_*`, `ig_sig_*_t`, `.sig`, or `ig_get`/`ig_set`!):\n"
    "  * Create: `ig_sig_f32(ctx, 55.0f)`, `ig_sig_i32(ctx, 0)`, `ig_sig_bool(ctx, false)`, `ig_sig_str(ctx, \"Starter\")`.\n"
    "  * Get/Set: `ig_sig_get_f32`/`ig_sig_set_f32`, `ig_sig_get_i32`/`ig_sig_set_i32`, `ig_sig_get_bool`/`ig_sig_set_bool`, `ig_sig_get_str`/`ig_sig_set_str`.\n"
    "  * Memos (same `ig_sig_t`; userdata param MUST be `void *u`!): `ig_memo_str(ctx, fn, s)` (`void fn(ig_ctx_t *c, ig_str_buf_t *b, void *u)`), `ig_memo_f32(ctx, fn, s)` (`float fn(ig_ctx_t *c, void *u)`), `ig_memo_i32(ctx, fn, s)` (`int32_t fn(ig_ctx_t *c, void *u)`).\n"
    "  * Widget props: pass `s->field` directly (`.value = s->temp`, `.checked = s->boost`, `.active = s->plan`, `.label_sig = s->b_txt`, `.tone_sig = s->b_tone`, `TEXT_BIND(s->ro, ...)`).\n"
    "- Macros take NAMED `.field = val` args (except `TEXT(\"lit\", ...)` and `TEXT_BIND(sig, ...)`). SLIDER/TOGGLE/CHECKBOX/SEGMENTED auto-update their ig_sig_t directly and have NO `.on_click` (only BUTTON has `.on_click`!):\n"
    "  * `MOUNT(ctx, root) {}`, `CARD(.title = \"...\", .elev = IG_ELEV_1, .gap = rem(0.6f)) {}`\n"
    "  * `BOX(.layout = { .dir = IG_DIR_COL, .gap = rem(0.5f), .pad = pad_rem(0.75f), .w = pct(100.0f) }, .style = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.5f }) {}`\n"
    "  * `ROW(.gap = rem(0.5f), .wrap = true, .align_y = IG_CENTER) {}`, `COL(.gap = rem(0.5f)) {}`, `GRID(.cols = \"repeat(auto-fit, minmax(14rem, 1fr))\", .gap = rem(0.75f)) {}`\n"
    "  * `TEXT(\"...\", .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true)` / `TEXT_BIND(s->ro, .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true)`\n"
    "  * `SLIDER(.label = \"Temp\", .value = s->temp, .min_val = 30.0f, .max_val = 100.0f, .step = 1.0f)` (`.min_val`/`.max_val`, NOT `.min`/`.max`!)\n"
    "  * `TOGGLE(.label = \"Boost\", .checked = s->boost)` / `CHECKBOX(.label = \"...\", .checked = s->ok)`\n"
    "  * `BUTTON(.label = \"Reset\", .variant = IG_BTN_SOLID, .on_click = on_reset, .ud = s)` (`IG_BTN_SOLID`/`SURFACE`/`GHOST`/`DANGER`; `static void on_foo(ig_ev_t *ev, void *ud)`; `ig_ctx_t` opaque, NO `ev->data` -- use separate handlers calling `ig_sig_set_i32(ev->ctx, s->plan, 0)`)\n"
    "  * `SEGMENTED(.labels = (const char *const[]){\"Starter\",\"Pro\",\"Team\"}, .count = 3, .active = s->plan);`\n"
    "  * `BADGE(.text = \"Nominal\", .tone = IG_TONE_SUCCESS)` or `BADGE(.label_sig = s->b_txt, .tone_sig = s->b_tone)` (`IG_TONE_DEFAULT`/`ACCENT`/`SUCCESS`/`WARNING`/`DANGER`/`MUTED`)\n"
    "  * `PROGRESS_BAR(.label = \"Load\", .value = s->norm, .tone = IG_TONE_ACCENT)` (`.value` in `[0.0f..1.0f]`, NO `.max`!)\n"
    "- ASCII only (`->`, write `C`), define ALL `static` helpers ABOVE `on_mount`, tokens: `IG_TOK_SURFACE_CARD`/`ELEVATED`/`TINTED`, `IG_TOK_FG_PRIMARY`/`SECONDARY`.\n"
    "- Example:\n"
    "```c\n"
    "#include <igni/short.h>\n"
    "typedef struct { ig_sig_t temp, boost, readout, norm, b_txt, b_tone; } cpu_t;\n"
    "static void on_reset(ig_ev_t *ev, void *ud) {\n"
    "    cpu_t *s = (cpu_t *)ud;\n"
    "    BATCH(ev->ctx) { ig_sig_set_f32(ev->ctx, s->temp, 55.0f); ig_sig_set_bool(ev->ctx, s->boost, false); }\n"
    "}\n"
    "static void fmt_ro(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "    cpu_t *s = (cpu_t *)u;\n"
    "    ig_str_fmt(b, \"CPU: %d C | Boost: %s\", (int)(ig_sig_get_f32(c, s->temp) + 0.5f), ig_sig_get_bool(c, s->boost) ? \"On\" : \"Off\");\n"
    "}\n"
    "static float calc_norm(ig_ctx_t *c, void *u) {\n"
    "    float n = (ig_sig_get_f32(c, ((cpu_t *)u)->temp) - 30.0f) / 70.0f;\n"
    "    return n < 0.0f ? 0.0f : (n > 1.0f ? 1.0f : n);\n"
    "}\n"
    "static void fmt_badge(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "    ig_str_fmt(b, ig_sig_get_f32(c, ((cpu_t *)u)->temp) >= 80.0f ? \"Hot\" : \"Nominal\");\n"
    "}\n"
    "static int32_t calc_tone(ig_ctx_t *c, void *u) {\n"
    "    return ig_sig_get_f32(c, ((cpu_t *)u)->temp) >= 80.0f ? (int32_t)IG_TONE_WARNING : (int32_t)IG_TONE_SUCCESS;\n"
    "}\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "    (void)win; (void)ud;\n"
    "    cpu_t *s = STATE(ctx, cpu_t);\n"
    "    s->temp = ig_sig_f32(ctx, 55.0f); s->boost = ig_sig_bool(ctx, false);\n"
    "    s->readout = ig_memo_str(ctx, fmt_ro, s); s->norm = ig_memo_f32(ctx, calc_norm, s);\n"
    "    s->b_txt = ig_memo_str(ctx, fmt_badge, s); s->b_tone = ig_memo_i32(ctx, calc_tone, s);\n"
    "    MOUNT(ctx, root) {\n"
    "        CARD(.title = \"CPU Thermal\", .elev = IG_ELEV_1, .gap = rem(0.6f)) {\n"
    "            ROW(.gap = rem(0.5f), .wrap = true, .align_y = IG_CENTER) {\n"
    "                TEXT_BIND(s->readout, .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);\n"
    "                BADGE(.label_sig = s->b_txt, .tone_sig = s->b_tone);\n"
    "            }\n"
    "            SLIDER(.label = \"Temp (30-100 C)\", .value = s->temp, .min_val = 30.0f, .max_val = 100.0f, .step = 1.0f);\n"
    "            PROGRESS_BAR(.label = \"Thermal Load\", .value = s->norm, .tone = IG_TONE_ACCENT);\n"
    "            ROW(.gap = rem(0.6f), .wrap = true, .align_y = IG_CENTER) {\n"
    "                TOGGLE(.label = \"Fan Boost\", .checked = s->boost);\n"
    "                BUTTON(.label = \"Reset\", .variant = IG_BTN_SOLID, .on_click = on_reset, .ud = s);\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "}\n"
    "```";
#endif /* STUDIO_HAS_LOCAL_AI */

typedef enum {
    STUDIO_STREAM_PROSE = 0,
    STUDIO_STREAM_CODE  = 1
} studio_stream_phase_t;

typedef struct {
    bool                  streaming;
    studio_stream_phase_t phase;
    uint32_t              turn_idx;
    uint32_t              code_step_idx;
    uint32_t              session_gen;
    ig_str_buf_t          script_buf;
    size_t                script_pos;
    ig_str_buf_t          buf;
    const char           *code_src;
    size_t                code_len;
    size_t                code_pos;
    ig_str_buf_t          code_buf;
    char                  code_title[48];
    char                  code_active_lbl[64];
    char                  code_final_lbl[64];
    char                  status_active_lbl[64];
    bool                  has_code_phase;
    double                t0_ms;
    double                last_ms;
    double                token_accum;
    double                tokens_emitted;
    double                last_frame_ms;
    double                measured_tok_s;
    studio_step_action_t  pending_action;
} studio_streamer_t;

typedef struct studio_wb {
    site_app_t      *app;
    ig_ctx_t        *ctx;
    ig_wb_t         *real_wb;
    ig_agent_t      *agent;
    ig_node_t        stage_root;
    bool             prev_ab_enabled;
    uint32_t         reload_gen;
    uint32_t         pin_ids[4];
    uint32_t         pin_id_count;

    /* Monotonic race guards across rapid session switches & async compiles */
    uint32_t         session_gen;
    uint32_t         compile_gen;
    uint32_t         timer_session_gen;
    uint64_t         active_req_token;

    /* Layout & Responsive 2-Pane / Mobile 2-Tab State */
    ig_sig_t         compact_sig;
    ig_sig_t         mobile_tab_sig;
    ig_sig_t         mobile_wb_label_sig;
    ig_sig_t         split_ratio_sig;
    ig_node_t        studio_root;
    ig_node_t        mobile_bar;
    ig_node_t        split_pane_a;
    ig_node_t        split_handle;
    ig_node_t        split_pane_b;
    ig_node_t        chat_scroll;
    bool             wb_stage_updated;

    /* Guided Walkthrough & Frame-Paced Streamer State */
    ig_sig_t         session_sig;
    ig_sig_t         is_guided_sig;
    ig_sig_t         rate_sig;             /* default STUDIO_RATE_100 (100/s) */
    ig_sig_t         stream_active_sig;
    ig_sig_t         telemetry_visible_sig;
    ig_sig_t         telemetry_sig;
    ig_sig_t         telemetry_tone_sig;
    ig_timer_t       step_timer;
    ig_frame_sub_t   frame_sub;
    uint32_t         guided_step;
    bool             guided_auto;
    bool             guided_wait_compile;
    bool             compile_in_flight;
    bool             build_audit_ran;
    bool             syncing_select;
    studio_streamer_t streamer;

    /* Current Compiled C11 Source */
    ig_str_buf_t     current_src;
    bool             compile_pending_audit_xs;
    bool             compile_pending_fix_xs;
    bool             compile_pending_restore_full;
    bool             compile_pending_ab_open;
    bool             compile_pending_drop_pins;
    bool             compile_pending_pins_fix;
    bool             pending_restore_full_bp;
    uint32_t         compile_turn_idx;
    uint32_t         compile_step_idx;
    uint32_t         auto_repair_attempts;

    /* Unified Contextual Action Bar / Bidirectional Workbench Context Pill */
    studio_ctx_kind_t ctx_kind;
    ig_sig_t         ctx_visible_sig;
    ig_sig_t         ctx_label_sig;
    ig_sig_t         ctx_btn_label_sig;
    ig_sig_t         ctx_tone_sig;
    uint32_t         wb_open_pins;
    uint32_t         wb_total_pins;
    int32_t          wb_ab_selected;
    int32_t          wb_ab_picked;
    bool             wb_ab_baked;
    bool             last_compile_ok;
    double           last_compile_ms;
    uint32_t         last_audit_issues;
    char             last_compile_err[1024];
    char             last_audit_err[1024];

    /* Local AI Composer & Local OpenAI-Compatible Server Popover */
    ig_doc_t         prompt_doc;
    ig_doc_t         endpoint_doc;
    ig_doc_t         model_doc;
    ig_sig_t         model_pop_open;
    ig_node_t        model_pop_anchor;
    ig_sig_t         model_btn_label;

    /* Multi-Turn Tool-Calling Async Compile State */
    bool             pending_tool_active;
    bool             pending_tool_is_patch;
    uint64_t         pending_tool_req_token;
    char             pending_tool_call_id[96];
    bool             ai_turn_used_tools;
    uint32_t         ai_status_step_idx;
    uint32_t         ai_stream_step_idx;
} studio_wb_t;

static inline studio_wb_t *studio_wb_get(const site_app_t *app) {
    return app ? (studio_wb_t *)app->studio_wb : NULL;
}

static inline uint32_t studio_active_turn_idx(const studio_wb_t *st) {
    if (!st || !st->agent) return STUDIO_STEP_NONE;
    uint32_t n = ig_agent_turn_count(st->agent);
    return (n > 0u) ? (n - 1u) : STUDIO_STEP_NONE;
}

#if STUDIO_HAS_DEMOS
static inline double studio_rate_target_tok_s(int32_t preset) {
    switch (preset) {
        case STUDIO_RATE_10:  return 10.0;
        case STUDIO_RATE_100: return 100.0;
        case STUDIO_RATE_1K:  return 1000.0;
        default:              return 100.0;
    }
}

static inline void studio_format_tok_rate(double tok_s, char *out, size_t cap) {
    if (!out || cap == 0u) return;
    if (tok_s < 0.0) tok_s = 0.0;
    uint32_t t = (uint32_t)(tok_s + 0.5);
    if (t >= 1000u) snprintf(out, cap, "%u,%03u tok/s", (unsigned)(t / 1000u), (unsigned)(t % 1000u));
    else            snprintf(out, cap, "%u tok/s", (unsigned)t);
}

static inline const char *studio_active_code_label(const char *tool_label) {
    if (!tool_label) return "Writing studio.c...";
    if (strncmp(tool_label, "Patch", 5u) == 0) return "Patching studio.c...";
    if (strncmp(tool_label, "Bake", 4u) == 0)  return "Baking studio.c...";
    return "Writing studio.c...";
}

static inline const char *studio_action_active_label(studio_step_action_t action) {
    switch (action) {
        case STUDIO_ACT_COMPILE_AND_AUDIT_XS:   return "igni build --mod && igni ctl audit...";
        case STUDIO_ACT_COMPILE_FIX_AT_XS:      return "igni check --stress-text...";
        case STUDIO_ACT_RESTORE_FULL_BP:        return "igni ctl resize 1280 720...";
        case STUDIO_ACT_COMPILE_AB_OPEN_REVIEW: return "igni workbench --live && igni ctl ab...";
        case STUDIO_ACT_AB_SELECT_A:            return "igni ctl ab-select 0 1...";
        case STUDIO_ACT_AB_SELECT_B:            return "igni ctl ab-select 0 2...";
        case STUDIO_ACT_COMPILE_AND_DROP_PINS:  return "igni ctl comments --open...";
        case STUDIO_ACT_COMPILE_PINS_FIX_XS:    return "igni check && igni ctl comment-resolve...";
        case STUDIO_ACT_COMPILE_CUSTOM_CLEAN:   return "igni build --mod && igni ctl reload...";
        case STUDIO_ACT_COMPILE_AUTOFIX_FULL:   return "igni check --stress-text...";
        case STUDIO_ACT_NONE:
        default:                                return "igni build --mod...";
    }
}
#endif /* STUDIO_HAS_DEMOS */

/* ==================== Shared CLI Step Output Helpers ==================== */

static void studio_trim_trailing_nl(ig_str_buf_t *b) {
    while (b && b->len > 0u &&
           (b->data[b->len - 1u] == '\n' || b->data[b->len - 1u] == '\r')) {
        b->data[--b->len] = '\0';
    }
}

#if STUDIO_HAS_DEMOS
static void studio_replace_step_code(ig_ctx_t *ctx, ig_agent_t *agent,
                                     uint32_t tidx, uint32_t sidx,
                                     ig_agent_step_state_t state,
                                     const char *label, const char *metric,
                                     const char *code_title, const char *code_text) {
    if (!ctx || !agent || tidx == STUDIO_STEP_NONE) return;
    IG_BATCH(ctx) {
        if (sidx != STUDIO_STEP_NONE) (void)ig_agent_pop_step(ctx, agent, tidx, sidx);
        (void)ig_agent_add_step(ctx, agent, tidx, state, label, metric, code_title, code_text);
    }
}
#endif /* STUDIO_HAS_DEMOS */

static void studio_add_audit_step(ig_ctx_t *ctx, ig_agent_t *agent, uint32_t tidx,
                                  uint32_t issues, const char *json) {
    if (!ctx || !agent || tidx == STUDIO_STEP_NONE) return;
    char lbl[72];
    if (issues > 0u) {
        snprintf(lbl, sizeof(lbl), "igni ctl audit -> %u WCAG %s",
                 (unsigned)issues, issues == 1u ? "issue" : "issues");
        (void)ig_agent_add_step(ctx, agent, tidx, IG_AGENT_STEP_WARN, lbl, "WCAG 2.2", "json", json);
    } else {
        (void)ig_agent_add_step(ctx, agent, tidx, IG_AGENT_STEP_DONE, "igni ctl audit -> 0 issues",
                                "clean", "json", json);
    }
}

static void studio_append_audit_issues_json(ig_str_buf_t *out, const ig_wb_audit_summary_t *aud) {
    if (!out) return;
    ig_str_buf_append_cstr(out, ",\"issues\":[");
    if (aud) {
        uint32_t n = aud->issue_count;
        if (n > IG_WB_AUDIT_MAX_ISSUES) n = IG_WB_AUDIT_MAX_ISSUES;
        for (uint32_t i = 0u; i < n; i++) {
            if (i > 0u) ig_str_buf_append_cstr(out, ",");
            (void)ig_agent_json_append_escaped(out, aud->issues[i]);
        }
    }
    ig_str_buf_append_cstr(out, "]");
}

#if STUDIO_HAS_DEMOS
static void studio_format_audit_json(const ig_wb_audit_summary_t *aud,
                                     const char *bp_slug, ig_str_buf_t *out) {
    if (!out) return;
    uint32_t tot = aud ? aud->total_issues : 0u;
    char head[192];
    snprintf(head, sizeof(head),
             "{\"ok\":%s,\"breakpoint\":\"%s\",\"audit_issues\":%u,\"overflow\":%u,\"contrast\":%u,\"a11y\":%u,\"nodes_checked\":%u,\"first_issue\":",
             tot == 0u ? "true" : "false", (bp_slug && bp_slug[0]) ? bp_slug : "full",
             (unsigned)tot, (unsigned)(aud ? aud->overflow_issues : 0u),
             (unsigned)(aud ? aud->contrast_issues : 0u), (unsigned)(aud ? aud->a11y_issues : 0u),
             (unsigned)(aud ? aud->nodes_checked : 0u));
    ig_str_buf_set_cstr(out, head);
    (void)ig_agent_json_append_escaped(out, (aud && aud->first_issue[0]) ? aud->first_issue : "");
    studio_append_audit_issues_json(out, aud);
    ig_str_buf_append_cstr(out, "}");
}
#endif /* STUDIO_HAS_DEMOS */

static void studio_bp_cli_cmd(ig_wb_bp_t bp, const char **out_cmd,
                              const char **out_slug, const char **out_dim,
                              uint32_t *out_w, uint32_t *out_h) {
    static const char *const k_cmds[5]  = {
        "igni ctl resize 1280 720", "igni ctl resize 310 620",
        "igni ctl resize 450 540",  "igni ctl resize 760 620", "igni ctl resize 1040 700",
    };
    static const char *const k_slugs[5] = { "full", "xs", "sm", "md", "lg" };
    static const char *const k_dims[5]  = { "Full", "310px", "450px", "760px", "1040px" };
    static const uint16_t k_ws[5]       = { 1280u, 310u, 450u, 760u, 1040u };
    static const uint16_t k_hs[5]       = { 720u,  620u, 540u, 620u, 700u };
    uint32_t i = (bp >= IG_WB_BP_FULL && bp <= IG_WB_BP_LG) ? (uint32_t)bp : 0u;
    if (out_cmd)  *out_cmd  = k_cmds[i];
    if (out_slug) *out_slug = k_slugs[i];
    if (out_dim)  *out_dim  = k_dims[i];
    if (out_w)    *out_w    = k_ws[i];
    if (out_h)    *out_h    = k_hs[i];
}

static void studio_wb_json(ig_wb_t *wb, bool is_ab, bool only_open, ig_str_buf_t *out) {
    bool ok = wb && (is_ab ? ig_wb_ab_to_json(wb, only_open, out)
                           : ig_wb_comments_to_json(wb, only_open, out));
    if (!ok) ig_str_buf_set_cstr(out, is_ab ? "{\"ok\":true,\"items\":[]}" : "{\"ok\":true,\"comments\":[]}");
    else     studio_trim_trailing_nl(out);
}

#if STUDIO_HAS_DEMOS
static void studio_add_resize_step(ig_ctx_t *ctx, ig_agent_t *agent, uint32_t tidx,
                                   uint32_t replace_sidx, ig_wb_bp_t bp, const char *metric) {
    const char *cmd = NULL, *slug = NULL, *dim = NULL;
    uint32_t w = 1280u, h = 720u;
    studio_bp_cli_cmd(bp, &cmd, &slug, &dim, &w, &h);
    char rj[96];
    snprintf(rj, sizeof(rj), "{\"ok\":true,\"breakpoint\":\"%s\",\"width\":%u,\"height\":%u}",
             slug, (unsigned)w, (unsigned)h);
    studio_replace_step_code(ctx, agent, tidx, replace_sidx, IG_AGENT_STEP_DONE,
                             cmd, metric ? metric : dim, "json", rj);
}
#endif /* STUDIO_HAS_DEMOS */

/* ==================== Mobile Tab & Unified Contextual Action Sync ==================== */

static inline void studio_sync_context_and_mobile(studio_wb_t *st) {
    if (!st || !st->ctx) return;
    char m_lbl[48];
    if (st->wb_open_pins > 0u) {
        snprintf(m_lbl, sizeof(m_lbl), "Workbench \xC2\xB7 %u %s",
                 (unsigned)st->wb_open_pins, st->wb_open_pins == 1u ? "pin" : "pins");
    } else if (st->real_wb && ig_ab_count(st->ctx) > 0u) {
        snprintf(m_lbl, sizeof(m_lbl), "Workbench \xC2\xB7 A/B");
    } else if (st->wb_stage_updated) {
        snprintf(m_lbl, sizeof(m_lbl), "Workbench \xC2\xB7 Updated");
    } else {
        snprintf(m_lbl, sizeof(m_lbl), "Workbench");
    }

    int32_t sid = ig_sig_get_i32(st->ctx, st->session_sig);
    bool is_demo = (sid >= 0 && sid < (int32_t)STUDIO_GUIDED_COUNT);
    bool demo_busy = is_demo && (st->streamer.streaming || st->guided_auto ||
                                 st->compile_in_flight || !ig_timer_is_null(st->step_timer));
    uint32_t turn_n = st->agent ? ig_agent_turn_count(st->agent) : 0u;

    studio_ctx_kind_t kind = STUDIO_CTX_NONE;
    char pill[96] = "", btn_lbl[64] = "";
    ig_tone_t tone = IG_TONE_ACCENT;

    if (st->compile_in_flight || demo_busy || (is_demo && turn_n == 0u)) {
        kind = STUDIO_CTX_NONE;
    } else if (st->wb_open_pins > 0u) {
        kind = STUDIO_CTX_PINS;
        snprintf(pill, sizeof(pill), "%u open %s",
                 (unsigned)st->wb_open_pins, st->wb_open_pins == 1u ? "pin" : "pins");
        snprintf(btn_lbl, sizeof(btn_lbl), "Fix %u open %s",
                 (unsigned)st->wb_open_pins, st->wb_open_pins == 1u ? "pin" : "pins");
        tone = IG_TONE_WARNING;
    } else if (st->real_wb && ig_ab_count(st->ctx) > 0u && !st->wb_ab_baked) {
        kind = STUDIO_CTX_AB_BAKE;
        int32_t opt = (st->wb_ab_picked >= 0) ? st->wb_ab_picked : st->wb_ab_selected;
        const char *oname = (opt == 1) ? "Option A" : (opt == 2 ? "Option B" : "Original");
        snprintf(pill, sizeof(pill), "%s %s", st->wb_ab_picked >= 0 ? "Picked" : "Comparing", oname);
        tone = st->wb_ab_picked >= 0 ? IG_TONE_SUCCESS : IG_TONE_ACCENT;
        snprintf(btn_lbl, sizeof(btn_lbl), "Bake %s into C11", oname);
    } else if (!st->last_compile_ok || st->last_audit_issues > 0u) {
        kind = STUDIO_CTX_AUTOFIX;
        if (!st->last_compile_ok) {
            snprintf(pill, sizeof(pill), "Build error");
            snprintf(btn_lbl, sizeof(btn_lbl), "Fix build error");
            tone = IG_TONE_DANGER;
        } else {
            snprintf(pill, sizeof(pill), "%u WCAG %s",
                     (unsigned)st->last_audit_issues,
                     st->last_audit_issues == 1u ? "issue" : "issues");
            snprintf(btn_lbl, sizeof(btn_lbl), "Auto-fix WCAG issues");
            tone = IG_TONE_WARNING;
        }
    }

    st->ctx_kind = kind;
    IG_BATCH(st->ctx) {
        ig_sig_set_str(st->ctx, st->mobile_wb_label_sig, m_lbl);
        ig_sig_set_bool(st->ctx, st->ctx_visible_sig, kind != STUDIO_CTX_NONE);
        ig_sig_set_str(st->ctx, st->ctx_label_sig, pill);
        ig_sig_set_str(st->ctx, st->ctx_btn_label_sig, btn_lbl);
        ig_sig_set_i32(st->ctx, st->ctx_tone_sig, (int32_t)tone);
    }
}

#if STUDIO_HAS_LOCAL_AI
static inline void studio_sync_model_btn_label(studio_wb_t *st) {
    if (!st || !st->ctx) return;
    ig_str_buf_t mb;
    ig_str_buf_init(&mb, ig_alloc_default());
    const char *ms = "qwen2.5";
    if (ig_doc_is_alive(st->ctx, st->model_doc) && ig_doc_get_text(st->ctx, st->model_doc, &mb)) {
        const char *s = ig_str_buf_cstr(&mb);
        if (s && s[0]) ms = s;
    }
    char short_m[12];
    size_t mi = 0u;
    while (ms[mi] && ms[mi] != ':' && ms[mi] != '-' && ms[mi] != '/' && mi + 1u < sizeof(short_m)) {
        short_m[mi] = ms[mi];
        mi++;
    }
    short_m[mi] = '\0';
    ig_str_buf_free(&mb);
    ig_sig_set_str(st->ctx, st->model_btn_label, short_m[0] ? short_m : "local");
}

/* ==================== Fallback Fenced-Code Parser (Non-Tool Local Models) ==================== */

typedef struct {
    bool       has_code;
    bool       set_bp;
    ig_wb_bp_t bp;
    bool       open_ab;
    bool       resolve_pins;
    bool       set_theme;
    bool       theme_dark;
} studio_parsed_actions_t;

static inline void studio_parse_ai_response(const char *raw, ig_str_buf_t *out_prose,
                                            ig_str_buf_t *out_code, studio_parsed_actions_t *act) {
    memset(act, 0, sizeof(*act));
    if (!raw) return;
    const char *trim = raw;
    while (*trim == ' ' || *trim == '\t' || *trim == '\n' || *trim == '\r') trim++;
    bool looks_json = (*trim == '{' || *trim == '[') && strstr(trim, "\"name\"") != NULL &&
                      (strstr(trim, "\"arguments\"") != NULL || strstr(trim, "\"parameters\"") != NULL);

    const char *fence = looks_json ? NULL : strstr(raw, "```");
    const char *cbegin = NULL, *cend = NULL;
    if (fence) {
        const char *nl = strchr(fence + 3, '\n');
        bool is_json = nl && nl >= fence + 7 &&
                       (strncmp(fence + 3, "json", 4) == 0 || strncmp(fence + 3, "JSON", 4) == 0);
        if (nl && !is_json) {
            cbegin = nl + 1;
            cend   = strstr(cbegin, "```");
        }
    }
    if (cbegin && (!cend || cend > cbegin)) {
        const char *eptr = cend ? cend : (cbegin + strlen(cbegin));
        size_t clen = (size_t)(eptr - cbegin);
        while (clen > 0u && (cbegin[clen - 1u] == '\n' || cbegin[clen - 1u] == '\r')) clen--;
        if (clen > 0u) {
            const char *inc = strstr(cbegin, "#include");
            if (!inc || (size_t)(inc - cbegin) >= clen) {
                ig_str_buf_append_cstr(out_code, "#include <igni/short.h>\n\n");
            }
            ig_str_buf_append(out_code, cbegin, clen);
            act->has_code = (strstr(ig_str_buf_cstr(out_code), "on_mount") != NULL);
        }
        size_t pre = (size_t)(fence - raw);
        while (pre > 0u && (raw[pre - 1u] == '\n' || raw[pre - 1u] == ' ')) pre--;
        if (pre > 0u) ig_str_buf_append(out_prose, raw, pre);
        if (cend) {
            const char *after = cend + 3;
            while (*after == '\n' || *after == '\r' || *after == ' ') after++;
            if (*after) {
                if (out_prose->len > 0u) ig_str_buf_append_cstr(out_prose, "\n\n");
                ig_str_buf_append_cstr(out_prose, after);
            }
        }
    } else if (!looks_json && strstr(raw, "void on_mount")) {
        if (!strstr(raw, "#include")) ig_str_buf_append_cstr(out_code, "#include <igni/short.h>\n\n");
        ig_str_buf_append_cstr(out_code, raw);
        act->has_code = true;
        ig_str_buf_append_cstr(out_prose, "Generated pure C11 UI code and compiled it live into the Workbench stage.");
    } else if (!looks_json) {
        ig_str_buf_append_cstr(out_prose, raw);
    }
}
#endif /* STUDIO_HAS_LOCAL_AI */

#endif /* IGNI_FLAGSHIP_SITE_STUDIO_AI_H */
