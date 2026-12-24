#ifndef IGNI_FLAGSHIP_SITE_COMP_AI_H
#define IGNI_FLAGSHIP_SITE_COMP_AI_H

#include "site_state.h"

/* ==================== Page 15 (ai-chat): AI & Agent Live Playground & Reference ====================
 * Demonstrates Igni's transport-agnostic OpenAI SSE + tool-call controller (`ig_agent_t`) wired to
 * `IG_CHAT_THREAD`, `IG_TOOL_STEP`, and `IG_CHAT_COMPOSER` with a deterministic in-memory mock-SSE
 * transport driven by `ig_timer_every` -> `ig_agent_feed_sse` (zero external server, 0% idle CPU).
 */

typedef struct {
    site_app_t        *app;
    ig_ctx_t          *ctx;
    ig_scope_t         owner_scope;
    ig_agent_t        *agent;
    ig_timer_t         timer;
    uint64_t           stream_token;
    const char *const *chunks;
    uint32_t           chunk_count;
    uint32_t           chunk_idx;
    uint32_t           prompt_kind;
    ig_sig_t           status_sig;
    ig_sig_t           demo_state_sig;
    ig_sig_t           demo_expanded_sig;
    ig_sig_t           ref_tab_sig;
} cw_ai_rt_t;

static const char *const k_cw_ai_chips[3] = {
    "Build a telemetry card",
    "Audit responsive layout",
    "Create a status badge",
};

static const char *const k_cw_ai_snippets[3] = {
    "/* Generated reactive telemetry card */\n"
    "CARD(.title = \"Frame Budget\", .elev = IG_ELEV_1) {\n"
    "    KV_ROW(.key = \"Layout\", .value = \"0 passes\", .tone = IG_TONE_SUCCESS);\n"
    "    PROGRESS_BAR(.label = \"GPU Load\", .value = load_sig, .tone = IG_TONE_ACCENT);\n"
    "}\n",
    "/* Responsive breakpoint layout verified across XS..XL */\n"
    "GRID(.cols = \"repeat(auto-fit, minmax(14rem, 1fr))\", .gap = rem(0.75f)) {\n"
    "    CARD(.title = \"Primary\", .elev = IG_ELEV_1) {\n"
    "        TEXT(\"Wraps cleanly at 310px and 200% zoom.\", .wrap = true);\n"
    "    }\n"
    "}\n",
    "/* Paint-only reactive status badge (0 layout passes on update) */\n"
    "ig_sig_str_t status = ig_tsig_str(ctx, \"Connected\");\n"
    "BADGE(.label_sig = status.sig, .tone = IG_TONE_SUCCESS);\n",
};

static const char *const k_cw_ai_titles[3] = {
    "telemetry_card.c",
    "responsive_grid.c",
    "status_badge.c",
};

static const char *const k_cw_ai_step0_chunks[3][6] = {
    {
        "data: {\"choices\":[{\"delta\":{\"content\":\"Planning a reactive telemetry card \"}}]}\n\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"with zero-layout signal updates. \"}}]}\n\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"Generating C11 code and verifying WCAG contrast...\"}}]}\n\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"\\n```json\\n[{\\\"name\\\":\\\"generate_widget\\\",\\\"arguments\\\":{\\\"kind\\\":\\\"0\\\"}},{\\\"name\\\":\\\"run_wcag_audit\\\",\\\"arguments\\\":{\\\"route\\\":\\\"telemetry\\\"}}]\\n```\"}}]}\n\n",
        "data: [DONE]\n\n",
        NULL
    },
    {
        "data: {\"choices\":[{\"delta\":{\"content\":\"Checking rem breakpoints from 310px XS tiles \"}}]}\n\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"up to wide desktop viewports. \"}}]}\n\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"Generating an auto-fit CSS Grid snippet and running audit...\"}}]}\n\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"\\n```json\\n[{\\\"name\\\":\\\"generate_widget\\\",\\\"arguments\\\":{\\\"kind\\\":\\\"1\\\"}},{\\\"name\\\":\\\"run_wcag_audit\\\",\\\"arguments\\\":{\\\"route\\\":\\\"grid\\\"}}]\\n```\"}}]}\n\n",
        "data: [DONE]\n\n",
        NULL
    },
    {
        "data: {\"choices\":[{\"delta\":{\"content\":\"Creating a paint-only status badge bound \"}}]}\n\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"directly to a typed ig_sig_str_t. \"}}]}\n\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"Writing the C11 snippet and verifying contrast...\"}}]}\n\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"\\n```json\\n[{\\\"name\\\":\\\"generate_widget\\\",\\\"arguments\\\":{\\\"kind\\\":\\\"2\\\"}},{\\\"name\\\":\\\"run_wcag_audit\\\",\\\"arguments\\\":{\\\"route\\\":\\\"badge\\\"}}]\\n```\"}}]}\n\n",
        "data: [DONE]\n\n",
        NULL
    },
};

static const char *const k_cw_ai_step1_chunks[5] = {
    "data: {\"choices\":[{\"delta\":{\"content\":\"Done. Both tools completed in order: \"}}]}\n\n",
    "data: {\"choices\":[{\"delta\":{\"content\":\"click the code step row above to expand or copy the C11 snippet, \"}}]}\n\n",
    "data: {\"choices\":[{\"delta\":{\"content\":\"and notice the WCAG audit confirmed 0 defects across Dark and Light presets.\"}}]}\n\n",
    "data: [DONE]\n\n",
    NULL
};

static void cw_ai_stop_timer(cw_ai_rt_t *rt) {
    if (!rt || !rt->ctx) return;
    if (!ig_timer_is_null(rt->timer)) {
        ig_timer_cancel(rt->ctx, rt->timer);
        rt->timer = IG_TIMER_NULL;
    }
}

static void cw_ai_cleanup(void *ud) {
    cw_ai_stop_timer((cw_ai_rt_t *)ud);
}

static void cw_ai_drip_tick(ig_ctx_t *ctx, void *ud) {
    cw_ai_rt_t *rt = (cw_ai_rt_t *)ud;
    if (!rt || !rt->agent || rt->stream_token != ig_agent_active_token(rt->agent)) {
        cw_ai_stop_timer(rt);
        return;
    }
    if (rt->chunk_idx < rt->chunk_count && rt->chunks[rt->chunk_idx]) {
        const char *chunk = rt->chunks[rt->chunk_idx++];
        ig_agent_feed_sse(ctx, rt->agent, rt->stream_token, chunk, strlen(chunk));
        return;
    }
    uint64_t tok = rt->stream_token;
    cw_ai_stop_timer(rt);
    ig_agent_feed_eof(ctx, rt->agent, tok);
}

static uint32_t cw_ai_classify_prompt(const ig_agent_t *agent) {
    const char *prompt = NULL;
    uint32_t tcnt = ig_agent_turn_count(agent);
    for (uint32_t i = tcnt; i > 0u; i--) {
        ig_agent_turn_info_t info;
        if (ig_agent_turn_info(agent, i - 1u, &info) && info.role == IG_AGENT_USER && info.text) {
            prompt = info.text;
            break;
        }
    }
    if (!prompt) return 0u;
    if (strstr(prompt, "Audit") != NULL || strstr(prompt, "audit") != NULL ||
        strstr(prompt, "responsive") != NULL || strstr(prompt, "layout") != NULL ||
        strstr(prompt, "grid") != NULL) {
        return 1u;
    }
    if (strstr(prompt, "badge") != NULL || strstr(prompt, "Badge") != NULL ||
        strstr(prompt, "status") != NULL) {
        return 2u;
    }
    return 0u;
}

static void cw_ai_send_request(ig_ctx_t *ctx, ig_agent_t *agent, uint64_t req_token,
                               const char *endpoint, const char *model,
                               const char *body_json, size_t body_len, void *ud) {
    (void)endpoint; (void)model; (void)body_len;
    cw_ai_rt_t *rt = (cw_ai_rt_t *)ud;
    if (!rt || !agent) return;
    cw_ai_stop_timer(rt);

    bool is_followup = (body_json && strstr(body_json, "\"role\":\"tool\"") != NULL);
    rt->stream_token = req_token;
    rt->chunk_idx    = 0u;

    if (!is_followup) {
        rt->prompt_kind = cw_ai_classify_prompt(agent);
        rt->chunks      = k_cw_ai_step0_chunks[rt->prompt_kind];
        rt->chunk_count = 5u;
        ig_sig_set_str(ctx, rt->status_sig, "Mock SSE: streaming step 1/2 (prose + inline JSON tool call)");
    } else {
        rt->chunks      = k_cw_ai_step1_chunks;
        rt->chunk_count = 4u;
        ig_sig_set_str(ctx, rt->status_sig, "Mock SSE: streaming step 2/2 (post-tool summary)");
    }

    if (ig_scope_is_alive(ctx, rt->owner_scope)) {
        ig_scope_push(ctx, rt->owner_scope);
        rt->timer = ig_timer_every(ctx, 45u, cw_ai_drip_tick, rt);
        ig_scope_pop(ctx);
    } else {
        rt->timer = ig_timer_every(ctx, 45u, cw_ai_drip_tick, rt);
    }
}

static void cw_ai_cancel_request(ig_ctx_t *ctx, ig_agent_t *agent, uint64_t req_token, void *ud) {
    (void)agent; (void)req_token;
    cw_ai_rt_t *rt = (cw_ai_rt_t *)ud;
    if (!rt) return;
    cw_ai_stop_timer(rt);
    ig_sig_set_str(ctx, rt->status_sig, "Stream cancelled (0 active timers, 0% idle CPU).");
}

static void cw_ai_on_turn_done(ig_ctx_t *ctx, ig_agent_t *agent, uint32_t turn_idx,
                               const char *final_text, void *ud) {
    (void)agent; (void)turn_idx; (void)final_text;
    cw_ai_rt_t *rt = (cw_ai_rt_t *)ud;
    if (!rt) return;
    ig_sig_set_str(ctx, rt->status_sig, "Turn complete — expand tool rows to inspect C11 code or send another prompt.");
}

static void cw_ai_tool_generate(ig_ctx_t *ctx, ig_agent_t *agent, const char *call_id,
                                const char *args_json, void *ud) {
    cw_ai_rt_t *rt = (cw_ai_rt_t *)ud;
    uint32_t kind = rt ? rt->prompt_kind : 0u;
    ig_str_buf_t kv;
    ig_str_buf_init(&kv, ig_alloc_default());
    if (ig_agent_json_get_str(args_json, "kind", &kv)) {
        const char *ks = ig_str_buf_cstr(&kv);
        if (ks[0] == '1') kind = 1u;
        else if (ks[0] == '2') kind = 2u;
        else if (ks[0] == '0') kind = 0u;
    }
    ig_str_buf_free(&kv);
    if (kind > 2u) kind = 0u;

    uint32_t tcnt = ig_agent_turn_count(agent);
    if (tcnt > 0u) {
        uint32_t ti = tcnt - 1u;
        char lbl[96];
        snprintf(lbl, sizeof(lbl), "generate_widget(%s)", k_cw_ai_titles[kind]);
        uint32_t si = ig_agent_add_step(ctx, agent, ti, IG_AGENT_STEP_DONE, lbl, "C11",
                                        k_cw_ai_titles[kind], k_cw_ai_snippets[kind]);
        if (si != 0xFFFFFFFFu) {
            ig_agent_set_step_code(ctx, agent, ti, si, k_cw_ai_snippets[kind], false);
        }
    }
    ig_agent_tool_finish(ctx, agent, call_id, "{\"ok\":true,\"compiled\":true}");
}

static void cw_ai_tool_audit(ig_ctx_t *ctx, ig_agent_t *agent, const char *call_id,
                             const char *args_json, void *ud) {
    (void)args_json; (void)ud;
    uint32_t tcnt = ig_agent_turn_count(agent);
    if (tcnt > 0u) {
        (void)ig_agent_add_step(ctx, agent, tcnt - 1u, IG_AGENT_STEP_DONE,
                                "run_wcag_audit (Dark + Light)", "0 issues", NULL, NULL);
    }
    ig_agent_tool_finish(ctx, agent, call_id, "{\"ok\":true,\"issues\":0,\"layout_passes\":0}");
}

static void cw_ai_on_chip_click(ig_ctx_t *ctx, uint32_t chip_idx, const char *label, void *ud) {
    (void)chip_idx;
    cw_ai_rt_t *rt = (cw_ai_rt_t *)ud;
    if (!rt || !rt->agent || !label) return;
    (void)ig_agent_send(ctx, rt->agent, label, NULL);
}

static void cw_ai_on_reset_click(ig_ev_t *ev, void *ud) {
    cw_ai_rt_t *rt = (cw_ai_rt_t *)ud;
    if (!rt || !rt->agent) return;
    cw_ai_stop_timer(rt);
    ig_agent_reset(ev->ctx, rt->agent);
    ig_sig_set_str(ev->ctx, rt->status_sig, "Ready — click a prompt chip or send a message to stream mock SSE.");
}

static void cw_ai_mount_composer_left(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    cw_ai_rt_t *rt = (cw_ai_rt_t *)ud;
    IG_MOUNT(ctx, parent) {
        IG_BADGE(&(ig_badge_t){
            .text         = "mock-sse",
            .tone         = IG_TONE_ACCENT,
            .show_from_bp = IG_FROM_BP(IG_BP_MD),
        });
        IG_BUTTON(&(ig_btn_t){
            .label      = "Reset",
            .a11y_label = "Reset live AI conversation thread",
            .variant    = IG_BTN_GHOST,
            .on_click   = cw_ai_on_reset_click,
            .ud         = rt,
        });
    }
}

/* ── 1. Interactive Live Agent Playground Card ── */
static void cw_ai_mount_playground_card(ig_ctx_t *ctx, cw_ai_rt_t *rt) {
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_CARD(&(ig_card_t){
            .title    = "Live AI Agent Playground (In-Memory Mock SSE)",
            .subtitle = "Click a quick-prompt chip or send any message. A scope-owned ig_timer drips OpenAI SSE chunks and an inline JSON tool call into ig_agent_feed_sse() with zero external server.",
            .elev     = IG_ELEV_2,
            .gap      = ig_rem(0.70f),
        }) {
            IG_TEXT_BIND(rt->status_sig, &(ig_text_t){
                .role   = IG_TYPE_SMALL,
                .fg_tok = IG_TOK_ACCENT_FG,
                .wrap   = true,
            });

            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_rem(18.0f),
                            .clip_overflow = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_BASE,
                            .border_tok = IG_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f,
                            .radius_rem = 0.55f },
            }) {
                IG_CHAT_THREAD(&(ig_chat_thread_t){
                    .agent           = rt->agent,
                    .assistant_label = "Igni Agent",
                    .assistant_icon  = IG_ICON_SPARKLES,
                    .empty_title     = "Start a local mock-SSE turn",
                    .empty_desc      = "Pick a quick prompt below or type in the composer to watch mid-stream tool-call suppression, chronological tool steps, and expandable C11 code drawers.",
                    .chips           = k_cw_ai_chips,
                    .chip_count      = 3u,
                    .on_chip_click   = cw_ai_on_chip_click,
                    .ud              = rt,
                    .w               = ig_pct(100.0f),
                    .h               = ig_grow(1.0f),
                    .code_lang       = IG_LANG_C11,
                    .a11y_label      = "Live AI agent conversation thread",
                });
            }

            IG_CHAT_COMPOSER(&(ig_chat_composer_t){
                .agent           = rt->agent,
                .placeholder     = "Ask the mock agent to build or audit a widget...",
                .a11y_label      = "Live AI playground prompt composer",
                .min_rows        = 2u,
                .max_rows        = 4u,
                .mount_left_slot = cw_ai_mount_composer_left,
                .ud              = rt,
            });
        }
    }
}

/* ── 2. Standalone IG_TOOL_STEP States & Code Drawer Card ── */
static void cw_ai_mount_tool_step_card(ig_ctx_t *ctx, cw_ai_rt_t *rt) {
    static const char *const k_state_labels[4] = { "Active", "Done", "Warn", "Error" };
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_CARD(&(ig_card_t){
            .title    = "IG_TOOL_STEP States & Expandable Code Drawer",
            .subtitle = "Switch the reactive state signal or click the bottom row to toggle its syntax-highlighted C11 code drawer.",
            .elev     = IG_ELEV_1,
            .gap      = ig_rem(0.55f),
        }) {
            IG_CHIP_FLOW(&(ig_chip_flow_t){
                .labels     = k_state_labels,
                .count      = 4u,
                .active_sig = rt->demo_state_sig,
            });
            IG_COL(&(ig_col_t){ .w = ig_pct(100.0f), .gap = ig_rem(0.32f) }) {
                IG_TOOL_STEP(&(ig_tool_step_t){ .state = IG_AGENT_STEP_ACTIVE, .label = "Stream OpenAI SSE delta chunks",          .metric = "142 tok/s" });
                IG_TOOL_STEP(&(ig_tool_step_t){ .state = IG_AGENT_STEP_DONE,   .label = "ig_audit_window (Dark + Light)",          .metric = "0 issues" });
                IG_TOOL_STEP(&(ig_tool_step_t){ .state = IG_AGENT_STEP_WARN,   .label = "Inline JSON tool envelope suppressed",    .metric = "1 call" });
                IG_TOOL_STEP(&(ig_tool_step_t){ .state = IG_AGENT_STEP_ERROR,  .label = "Transport timeout (rolled back history)", .metric = "504" });
                IG_TOOL_STEP(&(ig_tool_step_t){
                    .state_sig    = rt->demo_state_sig,
                    .label        = "write_widget_code(telemetry_card.c)",
                    .metric       = "Click to inspect",
                    .code_title   = "telemetry_card.c",
                    .code         = k_cw_ai_snippets[0],
                    .expanded_sig = rt->demo_expanded_sig,
                    .lang         = IG_LANG_C11,
                    .a11y_label   = "Toggle sample tool step code preview",
                });
            }
        }
    }
}

/* ── 3. Per-Component API Props Tables & Copyable Snippets ── */
static void cw_ai_mount_prop_table(ig_ctx_t *ctx, const site_comp_prop_t *props, uint32_t count,
                                   const char *a11y_label) {
    ig_ctx_t *_ig_ctx = ctx;
    const char *cells[48];
    uint32_t rc = count > 12u ? 12u : count;
    for (uint32_t r = 0u; r < rc; r++) {
        cells[r * 4u + 0u] = props[r].name;
        cells[r * 4u + 1u] = props[r].type;
        cells[r * 4u + 2u] = props[r].def_val;
        cells[r * 4u + 3u] = props[r].desc;
    }
    static const ig_table_col_t k_cols[4] = {
        { "Field / API", 1.05f, false },
        { "C11 Type",    1.15f, false },
        { "Default",     0.90f, false },
        { "Description", 2.15f, false },
    };
    ig_node_t tsc = ig_build_box(ctx, &(ig_box_t){ .layout = { .w = ig_pct(100.0f) } });
    ig_layout_in_t tli = *ig_node_get_layout(ctx, tsc);
    tli.scroll_x = true; tli.clip_overflow = true;
    ig_node_set_layout(ctx, tsc, &tli);
    IG_INTO(tsc) {
        IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .min_w = ig_rem(38.0f) } }) {
            IG_TABLE(&(ig_table_t){
                .cols = k_cols, .col_count = 4u, .cells = cells, .row_count = rc,
                .a11y_label = a11y_label,
            });
        }
    }
}

static void cw_ai_mount_ref_thread(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    static const site_comp_prop_t k_props[] = {
        { "agent",           "ig_agent_t *",      "required",            "Live scope-owned agent backing turns, prose signals, and tool steps." },
        { "assistant_label", "const char *",      "\"Agent\"",           "Header label rendered above each assistant turn." },
        { "assistant_icon",  "ig_icon_t",         "IG_ICON_SPARKLES",    "Vector icon rendered beside assistant_label." },
        { "empty_title",     "const char *",      "NULL",                "Heading displayed when turn_count == 0." },
        { "empty_desc",      "const char *",      "NULL",                "Supporting copy shown in the empty state." },
        { "chips / chip_count", "const char*const*", "NULL / 0",         "Quick-prompt action buttons shown in the empty state." },
        { "on_chip_click",   "callback",          "NULL",                "Invoked with (ctx, chip_idx, label, ud) when a prompt chip is clicked." },
        { "no_pin_bottom",   "bool",              "false",               "false keeps post-layout pin-to-bottom active until the reader scrolls up." },
        { "code_lang",       "ig_lang_t",         "IG_LANG_C11",         "Syntax highlighting language passed to child IG_TOOL_STEP drawers." },
    };
    static const char *k_code =
        "CHAT_THREAD(\n"
        "    .agent           = app->agent,\n"
        "    .assistant_label = \"Igni Agent\",\n"
        "    .empty_title     = \"Ask the agent\",\n"
        "    .chips           = k_prompts, .chip_count = 3u,\n"
        "    .on_chip_click   = on_prompt_chip, .ud = app,\n"
        "    .h               = grow(1.0f),\n"
        ");";
    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .w = ig_pct(100.0f), .gap = ig_rem(0.65f) }) {
            cw_ai_mount_prop_table(ctx, k_props, (uint32_t)(sizeof(k_props) / sizeof(k_props[0])),
                                   "IG_CHAT_THREAD API properties");
            IG_CODE_BLOCK(&(ig_code_block_t){
                .title = "ig_chat_thread_t", .code = k_code, .lang = IG_LANG_C11,
                .copy_button = true, .show_copy_toast = true,
            });
        }
    }
}

static void cw_ai_mount_ref_step(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    static const site_comp_prop_t k_props[] = {
        { "state / state_sig",   "ig_agent_step_state_t", "ACTIVE",      "Static or reactive i32 state: ACTIVE, DONE, WARN, or ERROR." },
        { "label / label_sig",   "const char * / str",    "\"Tool step\"","Single-line ellipsizing step description with automatic tooltip." },
        { "metric / metric_sig", "const char * / str",    "NULL",        "Right-aligned monospace metric badge (e.g. \"0 issues\", \"42 ms\")." },
        { "code_title",          "const char *",          "\"code\"",    "Header title shown inside the collapsible code drawer." },
        { "code / code_sig",     "const char * / str",    "NULL",        "Static or live-streaming source code displayed in the drawer." },
        { "expanded / _sig",     "bool / bool sig",       "false",       "Controls drawer disclosure state; clicking or Enter/Space toggles." },
        { "streaming_sig",       "ig_sig_t (bool)",       "IG_SIG_NULL", "true renders a pin-to-bottom live stream box; false renders IG_CODE_BLOCK." },
        { "lang",                "ig_lang_t",             "IG_LANG_C11", "Syntax highlighting language when the final code block is shown." },
    };
    static const char *k_code =
        "TOOL_STEP(\n"
        "    .state_sig    = step_state.sig,\n"
        "    .label        = \"patch_file(main.c)\",\n"
        "    .metric       = \"+14 / -2\",\n"
        "    .code_title   = \"main.c\",\n"
        "    .code_sig     = step_code.sig,\n"
        "    .expanded_sig = step_open.sig,\n"
        "    .lang         = IG_LANG_C11,\n"
        ");";
    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .w = ig_pct(100.0f), .gap = ig_rem(0.65f) }) {
            cw_ai_mount_prop_table(ctx, k_props, (uint32_t)(sizeof(k_props) / sizeof(k_props[0])),
                                   "IG_TOOL_STEP API properties");
            IG_CODE_BLOCK(&(ig_code_block_t){
                .title = "ig_tool_step_t", .code = k_code, .lang = IG_LANG_C11,
                .copy_button = true, .show_copy_toast = true,
            });
        }
    }
}

static void cw_ai_mount_ref_composer(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    static const site_comp_prop_t k_props[] = {
        { "agent",              "ig_agent_t *",      "NULL",                  "Auto-binds busy_sig, tok_rate_sig, ig_agent_send, and ig_agent_cancel." },
        { "doc",                "ig_doc_t",          "auto-created",          "Optional caller-owned gap-buffer document; scope-owned if omitted." },
        { "placeholder",        "const char *",      "\"Message the agent...\"","Hint copy displayed inside the soft-wrapping IG_TEXTAREA." },
        { "send_label / stop",  "const char *",      "\"Send\" / \"Stop\"",   "Button text swapped reactively when busy_sig flips." },
        { "min_rows / max_rows","uint32_t",          "2u / 5u",               "Auto-grow row bounds before internal vertical scrolling activates." },
        { "hide_tok_rate",      "bool",              "false",                 "Hides the fixed-box paint-only tok/s readout in the footer row." },
        { "mount_banner_slot",  "ig_mount_fn",       "NULL",                  "Optional contextual banner mounted directly above the composer card." },
        { "mount_left_slot",    "ig_mount_fn",       "NULL",                  "Optional footer accessory slot on the left (e.g. model picker or reset)." },
        { "on_send / on_cancel","callbacks",         "agent methods",         "Optional overrides when custom pre-processing or transport routing is needed." },
    };
    static const char *k_code =
        "CHAT_COMPOSER(\n"
        "    .agent           = app->agent,\n"
        "    .placeholder     = \"Describe a UI change...\",\n"
        "    .min_rows        = 2u, .max_rows = 5u,\n"
        "    .mount_left_slot = mount_model_picker,\n"
        "    .ud              = app,\n"
        ");";
    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .w = ig_pct(100.0f), .gap = ig_rem(0.65f) }) {
            cw_ai_mount_prop_table(ctx, k_props, (uint32_t)(sizeof(k_props) / sizeof(k_props[0])),
                                   "IG_CHAT_COMPOSER API properties");
            IG_CODE_BLOCK(&(ig_code_block_t){
                .title = "ig_chat_composer_t", .code = k_code, .lang = IG_LANG_C11,
                .copy_button = true, .show_copy_toast = true,
            });
        }
    }
}

static void cw_ai_mount_ref_agent(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    static const site_comp_prop_t k_props[] = {
        { "ig_agent_create",      "ig_agent_t *",  "scope-owned",  "Creates an agent bound to the active ig_scope_t (auto-cancels and frees on dispose)." },
        { "send_request",         "transport fn",  "required",     "Pluggable HTTP/fetch/mock callback receiving OpenAI JSON body + monotonic req_token." },
        { "cancel_request",       "cancel fn",     "NULL",         "Aborts any in-flight transport request when ig_agent_cancel() or scope dispose runs." },
        { "tools / tool_count",   "ig_agent_tool_t*","NULL / 0",   "Registered pure-C11 tools with JSON Schema parameters and execute callbacks." },
        { "ig_agent_send",        "bool",          "starts turn",  "Appends user + assistant turns, serializes history, and invokes send_request." },
        { "ig_agent_feed_sse",    "void",          "1B..64KB",     "Feeds arbitrary SSE, NDJSON, or JSON byte slices; suppresses inline tool envelopes." },
        { "ig_agent_feed_eof",    "void",          "ends step",    "Finalizes stream, dispatches native or inline tool calls, or completes the turn." },
        { "ig_agent_tool_finish", "void",          "re-entrant",   "Appends role:\"tool\" result JSON and advances the multi-step tool loop." },
        { "ig_agent_add_step",    "uint32_t",      "timeline row", "Adds a reactive IG_TOOL_STEP row with optional expandable code drawer to a turn." },
    };
    static const char *k_code =
        "ig_agent_tool_t tools[1] = {\n"
        "    { .name = \"audit_ui\", .description = \"Run WCAG audit\", .execute = on_audit, .ud = app },\n"
        "};\n"
        "ig_agent_t *ag = ig_agent_create(ctx, &(ig_agent_desc_t){\n"
        "    .system_prompt  = \"You are a concise C11 UI engineer.\",\n"
        "    .endpoint       = \"http://localhost:11434/v1/chat/completions\",\n"
        "    .model          = \"qwen2.5-coder:7b\",\n"
        "    .tools          = tools, .tool_count = 1u,\n"
        "    .send_request   = host_post_sse,\n"
        "    .cancel_request = host_abort_sse,\n"
        "    .ud             = app,\n"
        "});";
    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .w = ig_pct(100.0f), .gap = ig_rem(0.65f) }) {
            cw_ai_mount_prop_table(ctx, k_props, (uint32_t)(sizeof(k_props) / sizeof(k_props[0])),
                                   "ig_agent_t controller API");
            IG_CODE_BLOCK(&(ig_code_block_t){
                .title = "ig_agent_t", .code = k_code, .lang = IG_LANG_C11,
                .copy_button = true, .show_copy_toast = true,
            });
        }
    }
}

static void cw_ai_mount_api_ref_card(ig_ctx_t *ctx, cw_ai_rt_t *rt) {
    static const char *const k_ref_tabs[4] = {
        "IG_CHAT_THREAD", "IG_TOOL_STEP", "IG_CHAT_COMPOSER", "ig_agent_t"
    };
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_CARD(&(ig_card_t){
            .title    = "Per-Component API & Snippets",
            .subtitle = "Inspect exact struct fields, defaults, and copyable C11 snippets for each AI primitive.",
            .elev     = IG_ELEV_1,
            .gap      = ig_rem(0.70f),
        }) {
            IG_CHIP_FLOW(&(ig_chip_flow_t){
                .labels     = k_ref_tabs,
                .count      = 4u,
                .active_sig = rt->ref_tab_sig,
            });
            IG_SWITCH(rt->ref_tab_sig) {
                IG_MATCH(0, cw_ai_mount_ref_thread,   rt);
                IG_MATCH(1, cw_ai_mount_ref_step,     rt);
                IG_MATCH(2, cw_ai_mount_ref_composer, rt);
                IG_MATCH(3, cw_ai_mount_ref_agent,    rt);
            }
        }
    }
}

static void cw_mount_playground_ai(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    (void)compact;
    cw_ai_rt_t *rt = (cw_ai_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_ai_rt_t));
    if (!rt) return;
    rt->app               = app;
    rt->ctx               = ctx;
    rt->owner_scope       = ig_scope_current(ctx);
    rt->timer             = IG_TIMER_NULL;
    rt->status_sig        = ig_sig_str(ctx, "Ready — click a prompt chip or send a message to stream mock SSE.");
    rt->demo_state_sig    = ig_sig_i32(ctx, (int32_t)IG_AGENT_STEP_DONE);
    rt->demo_expanded_sig = ig_sig_bool(ctx, false);
    rt->ref_tab_sig       = ig_sig_i32(ctx, 0);

    ig_agent_tool_t tools[2] = {
        {
            .name        = "generate_widget",
            .description = "Generate a pure-C11 Igni widget snippet",
            .params_json = "{\"type\":\"object\",\"properties\":{\"kind\":{\"type\":\"string\"}}}",
            .execute     = cw_ai_tool_generate,
            .ud          = rt,
        },
        {
            .name        = "run_wcag_audit",
            .description = "Audit contrast and layout across Dark and Light themes",
            .params_json = "{\"type\":\"object\",\"properties\":{\"route\":{\"type\":\"string\"}}}",
            .execute     = cw_ai_tool_audit,
            .ud          = rt,
        },
    };

    rt->agent = ig_agent_create(ctx, &(ig_agent_desc_t){
        .system_prompt  = "You are a concise pure-C11 Igni UI assistant.",
        .endpoint       = "in-memory://mock-sse",
        .model          = "mock-sse-c11",
        .tools          = tools,
        .tool_count     = 2u,
        .send_request   = cw_ai_send_request,
        .cancel_request = cw_ai_cancel_request,
        .on_turn_done   = cw_ai_on_turn_done,
        .ud             = rt,
    });
    ig_on_cleanup(ctx, cw_ai_cleanup, rt);

    cw_ai_mount_playground_card(ctx, rt);
    cw_ai_mount_tool_step_card(ctx, rt);
    cw_ai_mount_api_ref_card(ctx, rt);
}

#endif /* IGNI_FLAGSHIP_SITE_COMP_AI_H */
