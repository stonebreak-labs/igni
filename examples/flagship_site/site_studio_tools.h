#ifndef IGNI_FLAGSHIP_SITE_STUDIO_TOOLS_H
#define IGNI_FLAGSHIP_SITE_STUDIO_TOOLS_H

/* ==================== Local AI Chat Live SSE Tool Bridge ==================== */

static void studio_send_ai_prompt(studio_wb_t *st, const char *prompt_override, bool include_wb_ctx) {
    studio_send_ai_prompt_internal(st, prompt_override, include_wb_ctx, false);
}

static void studio_send_ai_prompt_internal(studio_wb_t *st, const char *prompt_override,
                                           bool include_wb_ctx, bool is_auto_repair) {
    if (!st || !st->ctx || !st->app || !st->app->studio_ai_send_fn) return;
    studio_cancel_step_timer(st);
    studio_stop_stream(st, "Connecting...", IG_TONE_ACCENT, true);
    if (!is_auto_repair) st->auto_repair_attempts = 0u;

    ig_str_buf_t prompt_b, ep_b, mdl_b, ctx_b, payload;
    ig_str_buf_init(&prompt_b, ig_alloc_default());
    ig_str_buf_init(&ep_b,     ig_alloc_default());
    ig_str_buf_init(&mdl_b,    ig_alloc_default());
    ig_str_buf_init(&ctx_b,    ig_alloc_default());
    ig_str_buf_init(&payload,  ig_alloc_default());

    if (prompt_override && prompt_override[0]) {
        ig_str_buf_set_cstr(&prompt_b, prompt_override);
    } else if (ig_doc_is_alive(st->ctx, st->prompt_doc)) {
        (void)ig_doc_get_text(st->ctx, st->prompt_doc, &prompt_b);
        ig_doc_set_text(st->ctx, st->prompt_doc, "", 0u);
    }
    if (ig_doc_is_alive(st->ctx, st->endpoint_doc)) (void)ig_doc_get_text(st->ctx, st->endpoint_doc, &ep_b);
    if (ig_doc_is_alive(st->ctx, st->model_doc))    (void)ig_doc_get_text(st->ctx, st->model_doc, &mdl_b);

    const char *ps = ig_str_buf_cstr(&prompt_b);
    if (!ps || !ps[0]) ps = k_studio_prompt_chip_texts[0];

    if (ig_sig_get_i32(st->ctx, st->session_sig) != (int32_t)STUDIO_SESS_NEW_CHAT) {
        studio_select_session(st, STUDIO_SESS_NEW_CHAT, false, true);
    }

    uint32_t agent_tidx;
    if (is_auto_repair && st->turn_count > 0u && st->turns[st->turn_count - 1u].role == STUDIO_ROLE_AGENT) {
        agent_tidx = st->turn_count - 1u;
    } else {
        st->chat_pinned_bottom = true;
        (void)studio_turn_append(st, STUDIO_ROLE_USER, ps);
        agent_tidx = studio_turn_append(st, STUDIO_ROLE_AGENT, "");
    }
    uint32_t status_sidx = studio_turn_add_step(
        st, agent_tidx, STUDIO_STEP_ACTIVE,
        is_auto_repair ? "Streaming C11 self-repair..." : "Streaming from local model...",
        "SSE", NULL, NULL, NULL);
    st->compile_turn_idx    = agent_tidx;
    st->compile_step_idx    = status_sidx;
    st->ai_status_step_idx  = status_sidx;
    st->ai_turn_used_tools  = false;
    st->ai_need_prose_sep   = false;
    st->pending_tool_active = false;

    if (include_wb_ctx && st->real_wb) {
        if (st->last_compile_err[0]) {
            ig_str_buf_append_cstr(&ctx_b, "Compiler error:\n");
            ig_str_buf_append_cstr(&ctx_b, st->last_compile_err);
            ig_str_buf_append_cstr(&ctx_b, "\n");
        }
        if (st->last_audit_err[0]) {
            ig_str_buf_append_cstr(&ctx_b, "WCAG stage audit issues:\n");
            ig_str_buf_append_cstr(&ctx_b, st->last_audit_err);
            ig_str_buf_append_cstr(&ctx_b, "\n");
        }
        if (ig_wb_comment_open_count(st->real_wb) > 0u) {
            ig_str_buf_t pjson;
            ig_str_buf_init(&pjson, ig_alloc_default());
            if (ig_wb_comments_to_json(st->real_wb, true, &pjson)) {
                ig_str_buf_append_cstr(&ctx_b, "Open Workbench Review Pins JSON:\n");
                ig_str_buf_append_cstr(&ctx_b, ig_str_buf_cstr(&pjson));
                ig_str_buf_append_cstr(&ctx_b, "\n");
            }
            ig_str_buf_free(&pjson);
        }
        if (ig_ab_count(st->ctx) > 0u) {
            ig_str_buf_t ajson;
            ig_str_buf_init(&ajson, ig_alloc_default());
            if (ig_wb_ab_to_json(st->real_wb, false, &ajson)) {
                ig_str_buf_append_cstr(&ctx_b, "Workbench A/B Review JSON:\n");
                ig_str_buf_append_cstr(&ctx_b, ig_str_buf_cstr(&ajson));
                ig_str_buf_append_cstr(&ctx_b, "\n");
            }
            ig_str_buf_free(&ajson);
        }
    }

    studio_streamer_t *sm = &st->streamer;
    ig_str_buf_set_cstr(&sm->buf, "");
    sm->streaming      = true;
    sm->is_live_sse    = true;
    sm->turn_idx       = agent_tidx;
    sm->session_gen    = st->session_gen;
    sm->t0_ms          = site_now_ms_f64(st->ctx);
    sm->last_ms        = sm->t0_ms;
    sm->tokens_emitted = 0.0;
    sm->measured_tok_s = 0.0;
    sm->pending_action = STUDIO_ACT_NONE;

    st->ai_active_gen = ++st->ai_req_gen;
    st->ai_busy = true;
    IG_BATCH(st->ctx) {
        ig_sig_set_bool(st->ctx, st->ai_busy_sig, true);
        ig_sig_set_str(st->ctx, st->ai_send_label_sig, "Stop");
        ig_sig_set_bool(st->ctx, st->stream_active_sig, true);
        ig_sig_set_bool(st->ctx, st->telemetry_visible_sig, true);
        ig_sig_set_str(st->ctx, st->telemetry_sig, "0 tok/s \xC2\xB7 SSE");
        ig_sig_set_i32(st->ctx, st->telemetry_tone_sig, (int32_t)IG_TONE_ACCENT);
    }

    const char *cur_c = ig_str_buf_cstr(&st->current_src);
    const char *ep    = ig_str_buf_cstr(&ep_b);
    const char *mdl   = ig_str_buf_cstr(&mdl_b);
    ig_str_buf_append_cstr(&payload, (ep && ep[0]) ? ep : "http://localhost:11434/v1/chat/completions");
    ig_str_buf_append_cstr(&payload, "\x1f");
    ig_str_buf_append_cstr(&payload, (mdl && mdl[0]) ? mdl : "qwen2.5-coder:7b");
    ig_str_buf_append_cstr(&payload, "\x1f");
    ig_str_buf_append_cstr(&payload, ps);
    ig_str_buf_append_cstr(&payload, "\x1f");
    ig_str_buf_append_cstr(&payload, cur_c ? cur_c : "");
    ig_str_buf_append_cstr(&payload, "\x1f");
    ig_str_buf_append_cstr(&payload, ig_str_buf_cstr(&ctx_b));
    st->app->studio_ai_send_fn(STUDIO_AI_OP_SERVER, ig_str_buf_cstr(&payload), (uint32_t)payload.len);

    ig_str_buf_free(&prompt_b);
    ig_str_buf_free(&ep_b);
    ig_str_buf_free(&mdl_b);
    ig_str_buf_free(&ctx_b);
    ig_str_buf_free(&payload);
}

/* ==================== Multi-Turn OpenAI Tool Execution Against Real Shared Workbench ==================== */

static void studio_send_tool_result(studio_wb_t *st, const char *call_id, const char *result_json) {
    if (!st || !st->app || !st->app->studio_ai_send_fn) return;
    ig_str_buf_t msg;
    ig_str_buf_init(&msg, ig_alloc_default());
    ig_str_buf_append_cstr(&msg, (call_id && call_id[0]) ? call_id : "call_0");
    ig_str_buf_append_cstr(&msg, "\x1f");
    ig_str_buf_append_cstr(&msg, (result_json && result_json[0]) ? result_json : "{\"ok\":false}");
    st->app->studio_ai_send_fn(STUDIO_AI_OP_TOOL_RESULT, ig_str_buf_cstr(&msg), (uint32_t)msg.len);
    ig_str_buf_free(&msg);
}

static void studio_tool_read_code(studio_wb_t *st, uint32_t tidx, const char *call_id, ig_str_buf_t *res_json) {
    const char *cur = ig_str_buf_cstr(&st->current_src);
    if (!cur || !cur[0]) cur = k_studio_build_clean;
    ig_str_buf_t numbered;
    ig_str_buf_init(&numbered, ig_alloc_default());
    uint32_t line_no = 1u;
    const char *p = cur;
    while (*p) {
        const char *nl = strchr(p, '\n');
        char lbuf[20];
        snprintf(lbuf, sizeof(lbuf), "%u: ", (unsigned)line_no);
        ig_str_buf_append_cstr(&numbered, lbuf);
        if (nl) {
            ig_str_buf_append(&numbered, p, (size_t)(nl - p + 1));
            p = nl + 1;
            line_no++;
        } else {
            ig_str_buf_append_cstr(&numbered, p);
            break;
        }
    }
    char metric[32];
    snprintf(metric, sizeof(metric), "%u lines", (unsigned)line_no);
    (void)studio_turn_add_step(st, tidx, STUDIO_STEP_DONE, "Read studio.c", metric, NULL, NULL, NULL);
    char head[64];
    snprintf(head, sizeof(head), "{\"ok\":true,\"lines\":%u,\"code\":", (unsigned)line_no);
    ig_str_buf_set_cstr(res_json, head);
    studio_json_append_escaped(res_json, ig_str_buf_cstr(&numbered));
    ig_str_buf_append_cstr(res_json, "}");
    ig_str_buf_free(&numbered);
    studio_send_tool_result(st, call_id, ig_str_buf_cstr(res_json));
}

static void studio_tool_patch_code(studio_wb_t *st, uint32_t tidx, const char *call_id,
                                   const char *args_json, ig_str_buf_t *res_json) {
    ig_str_buf_t search_b, replace_b, patched;
    ig_str_buf_init(&search_b,  ig_alloc_default());
    ig_str_buf_init(&replace_b, ig_alloc_default());
    ig_str_buf_init(&patched,   ig_alloc_default());
    bool has_s = studio_json_get_string(args_json, "search", &search_b);
    bool has_r = studio_json_get_string(args_json, "replace", &replace_b);
    const char *cur = ig_str_buf_cstr(&st->current_src);
    if (!cur || !cur[0]) cur = k_studio_build_clean;
    const char *srch = ig_str_buf_cstr(&search_b);
    const char *hit  = (has_s && has_r && srch && srch[0]) ? strstr(cur, srch) : NULL;

    if (!hit) {
        (void)studio_turn_add_step(st, tidx, STUDIO_STEP_WARN,
                                   "Patch studio.c \xC2\xB7 search not found", "miss", NULL, NULL, NULL);
        ig_str_buf_set_cstr(
            res_json,
            "{\"ok\":false,\"compile_ms\":0,\"error\":\"search string not found in current studio.c; call read_studio_code() first\",\"audit_issues\":0,\"first_issue\":\"\"}");
        studio_send_tool_result(st, call_id, ig_str_buf_cstr(res_json));
    } else {
        size_t prefix_len = (size_t)(hit - cur);
        ig_str_buf_append(&patched, cur, prefix_len);
        ig_str_buf_append(&patched, ig_str_buf_cstr(&replace_b), replace_b.len);
        ig_str_buf_append_cstr(&patched, hit + search_b.len);
        uint32_t sidx = studio_turn_add_step(st, tidx, STUDIO_STEP_ACTIVE,
                                             "Patch studio.c \xC2\xB7 compiling...", "...",
                                             "studio.c", NULL, ig_str_buf_cstr(&patched));
        st->pending_tool_active   = true;
        st->pending_tool_is_patch = true;
        st->pending_tool_ai_gen   = st->ai_active_gen;
        snprintf(st->pending_tool_call_id, sizeof(st->pending_tool_call_id), "%s", call_id);
        studio_compile_source(st, ig_str_buf_cstr(&patched), tidx, sidx);
    }
    ig_str_buf_free(&search_b);
    ig_str_buf_free(&replace_b);
    ig_str_buf_free(&patched);
}

static void studio_tool_write_code(studio_wb_t *st, uint32_t tidx, const char *call_id,
                                   const char *args_json, ig_str_buf_t *res_json) {
    ig_str_buf_t code_b, final_code;
    ig_str_buf_init(&code_b,     ig_alloc_default());
    ig_str_buf_init(&final_code, ig_alloc_default());
    bool has_c = studio_json_get_string(args_json, "code", &code_b);
    const char *cs = ig_str_buf_cstr(&code_b);
    if (!has_c || !cs || !cs[0] || !strstr(cs, "on_mount")) {
        (void)studio_turn_add_step(st, tidx, STUDIO_STEP_WARN,
                                   "Write studio.c \xC2\xB7 missing on_mount()", "error", NULL, NULL, NULL);
        ig_str_buf_set_cstr(
            res_json,
            "{\"ok\":false,\"compile_ms\":0,\"error\":\"code must define void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud)\",\"audit_issues\":0,\"first_issue\":\"\"}");
        studio_send_tool_result(st, call_id, ig_str_buf_cstr(res_json));
    } else {
        if (!strstr(cs, "#include")) {
            ig_str_buf_append_cstr(&final_code, "#include <igni/short.h>\n\n");
        }
        ig_str_buf_append_cstr(&final_code, cs);
        uint32_t sidx = studio_turn_add_step(st, tidx, STUDIO_STEP_ACTIVE,
                                             "Write studio.c \xC2\xB7 compiling...", "...",
                                             "studio.c", NULL, ig_str_buf_cstr(&final_code));
        st->pending_tool_active   = true;
        st->pending_tool_is_patch = false;
        st->pending_tool_ai_gen   = st->ai_active_gen;
        snprintf(st->pending_tool_call_id, sizeof(st->pending_tool_call_id), "%s", call_id);
        studio_compile_source(st, ig_str_buf_cstr(&final_code), tidx, sidx);
    }
    ig_str_buf_free(&code_b);
    ig_str_buf_free(&final_code);
}

static void studio_tool_set_breakpoint(studio_wb_t *st, uint32_t tidx, const char *call_id,
                                       const char *args_json, ig_str_buf_t *res_json) {
    ig_str_buf_t bp_b;
    ig_str_buf_init(&bp_b, ig_alloc_default());
    (void)studio_json_get_string(args_json, "breakpoint", &bp_b);
    const char *bs = ig_str_buf_cstr(&bp_b);
    ig_wb_bp_t bp = IG_WB_BP_FULL;
    const char *bp_disp = "Full";
    const char *bp_slug = "full";
    const char *bp_dim  = "Full";
    bool valid = true;
    if (site_str_icontains(bs, "xs"))        { bp = IG_WB_BP_XS;   bp_disp = "XS";   bp_slug = "xs";   bp_dim = "310px"; }
    else if (site_str_icontains(bs, "sm"))   { bp = IG_WB_BP_SM;   bp_disp = "SM";   bp_slug = "sm";   bp_dim = "450px"; }
    else if (site_str_icontains(bs, "md"))   { bp = IG_WB_BP_MD;   bp_disp = "MD";   bp_slug = "md";   bp_dim = "760px"; }
    else if (site_str_icontains(bs, "lg"))   { bp = IG_WB_BP_LG;   bp_disp = "LG";   bp_slug = "lg";   bp_dim = "1040px"; }
    else if (site_str_icontains(bs, "full")) { bp = IG_WB_BP_FULL; bp_disp = "Full"; bp_slug = "full"; bp_dim = "Full"; }
    else valid = false;

    if (!valid) {
        ig_str_buf_set_cstr(res_json, "{\"ok\":false,\"error\":\"invalid breakpoint; use full, xs, sm, md, or lg\"}");
    } else {
        ig_wb_set_breakpoint(st->real_wb, bp);
        ig_wb_audit_summary_t aud;
        memset(&aud, 0, sizeof(aud));
        bool audited = ig_wb_run_stage_audit(st->real_wb, &aud);
        st->last_audit_issues = audited ? aud.total_issues : 0u;
        if (st->last_audit_issues > 0u) {
            snprintf(st->last_audit_err, sizeof(st->last_audit_err), "%s",
                     aud.first_issue[0] ? aud.first_issue : "Stage WCAG audit reported issues.");
        } else {
            st->last_audit_err[0] = '\0';
        }
        char step_lbl[64];
        snprintf(step_lbl, sizeof(step_lbl), "Workbench: Breakpoint -> %s", bp_disp);
        char met[32];
        if (st->last_audit_issues > 0u) {
            snprintf(met, sizeof(met), "%u %s", (unsigned)st->last_audit_issues,
                     st->last_audit_issues == 1u ? "issue" : "issues");
        } else {
            snprintf(met, sizeof(met), "%s", bp_dim);
        }
        (void)studio_turn_add_step(st, tidx,
                                   st->last_audit_issues == 0u ? STUDIO_STEP_DONE : STUDIO_STEP_WARN,
                                   step_lbl, met, NULL, NULL, NULL);
        char head[128];
        snprintf(head, sizeof(head), "{\"ok\":true,\"breakpoint\":\"%s\",\"audit_issues\":%u,\"first_issue\":",
                 bp_slug, (unsigned)st->last_audit_issues);
        ig_str_buf_set_cstr(res_json, head);
        studio_json_append_escaped(res_json, st->last_audit_err);
        ig_str_buf_append_cstr(res_json, "}");
    }
    ig_str_buf_free(&bp_b);
    studio_sync_context_and_mobile(st);
    studio_send_tool_result(st, call_id, ig_str_buf_cstr(res_json));
}

static bool studio_tool_workbench_state(studio_wb_t *st, uint32_t tidx, const char *call_id,
                                        const char *tool_name, const char *args_json,
                                        ig_str_buf_t *res_json) {
    if (strcmp(tool_name, "workbench_get_pins") == 0) {
        uint32_t open_n = ig_wb_comment_open_count(st->real_wb);
        char step_lbl[64];
        snprintf(step_lbl, sizeof(step_lbl), "Workbench: Read %u open %s",
                 (unsigned)open_n, open_n == 1u ? "pin" : "pins");
        (void)studio_turn_add_step(st, tidx, STUDIO_STEP_DONE, step_lbl, "pins", NULL, NULL, NULL);
        if (!ig_wb_comments_to_json(st->real_wb, true, res_json)) {
            ig_str_buf_set_cstr(res_json, "{\"ok\":true,\"count\":0,\"open_count\":0,\"comments\":[]}");
        } else {
            while (res_json->len > 0u &&
                   (res_json->data[res_json->len - 1u] == '\n' || res_json->data[res_json->len - 1u] == '\r')) {
                res_json->data[--res_json->len] = '\0';
            }
        }
        studio_send_tool_result(st, call_id, ig_str_buf_cstr(res_json));
        return true;
    }
    if (strcmp(tool_name, "workbench_resolve_pin") == 0) {
        int32_t pid = 0;
        bool has_id = studio_json_get_int(args_json, "id", &pid);
        ig_str_buf_t rep_b;
        ig_str_buf_init(&rep_b, ig_alloc_default());
        (void)studio_json_get_string(args_json, "reply", &rep_b);
        const char *reply = (rep_b.len > 0u) ? ig_str_buf_cstr(&rep_b) : "Resolved by local agent.";
        bool ok = (has_id && pid > 0) ? ig_wb_resolve_comment(st->real_wb, (uint32_t)pid, reply) : false;
        st->wb_open_pins = ig_wb_comment_open_count(st->real_wb);
        char step_lbl[64];
        if (ok) snprintf(step_lbl, sizeof(step_lbl), "Workbench: Resolved pin #%d", (int)pid);
        else    snprintf(step_lbl, sizeof(step_lbl), "Workbench: Pin #%d not found", (int)pid);
        (void)studio_turn_add_step(st, tidx, ok ? STUDIO_STEP_DONE : STUDIO_STEP_WARN,
                                   step_lbl, ok ? "resolved" : "miss", NULL, NULL, NULL);
        char jbuf[128];
        snprintf(jbuf, sizeof(jbuf), "{\"ok\":%s,\"id\":%d,\"open_pins\":%u}",
                 ok ? "true" : "false", (int)pid, (unsigned)st->wb_open_pins);
        ig_str_buf_set_cstr(res_json, jbuf);
        ig_str_buf_free(&rep_b);
        studio_sync_context_and_mobile(st);
        studio_send_tool_result(st, call_id, ig_str_buf_cstr(res_json));
        return true;
    }
    if (strcmp(tool_name, "workbench_open_ab") == 0) {
        int32_t opt = -1;
        bool has_opt = studio_json_get_int(args_json, "option", &opt);
        ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_REVIEW);
        if (has_opt && opt >= 0 && ig_ab_count(st->ctx) > 0u) {
            (void)ig_wb_ab_select(st->real_wb, "0", opt);
            st->wb_ab_selected = opt;
        }
        char step_lbl[64];
        if (has_opt && opt >= 0) {
            snprintf(step_lbl, sizeof(step_lbl), "Workbench: Open A/B Review (Option %d)", (int)opt);
        } else {
            snprintf(step_lbl, sizeof(step_lbl), "Workbench: Open A/B Review");
        }
        (void)studio_turn_add_step(st, tidx, STUDIO_STEP_DONE, step_lbl, "A/B", NULL, NULL, NULL);
        if (!ig_wb_ab_to_json(st->real_wb, false, res_json)) {
            ig_str_buf_set_cstr(res_json, "{\"ok\":true,\"count\":0,\"items\":[]}");
        } else {
            while (res_json->len > 0u &&
                   (res_json->data[res_json->len - 1u] == '\n' || res_json->data[res_json->len - 1u] == '\r')) {
                res_json->data[--res_json->len] = '\0';
            }
        }
        studio_sync_context_and_mobile(st);
        studio_send_tool_result(st, call_id, ig_str_buf_cstr(res_json));
        return true;
    }
    return false;
}

static void studio_handle_tool_call(studio_wb_t *st, const char *payload, uint32_t len) {
    if (!st || !st->ctx || !st->real_wb) return;
    if (!st->ai_busy || st->ai_active_gen != st->ai_req_gen) return;

    ig_str_buf_t raw;
    ig_str_buf_init(&raw, ig_alloc_default());
    if (payload && len > 0u) ig_str_buf_append(&raw, payload, len);
    const char *s = ig_str_buf_cstr(&raw);

    const char *sep1 = strchr(s, '\x1f');
    const char *sep2 = sep1 ? strchr(sep1 + 1, '\x1f') : NULL;
    char call_id[96] = "call_0";
    char tool_name[64] = "";
    const char *args_json = "{}";

    if (sep1) {
        size_t n1 = (size_t)(sep1 - s);
        if (n1 >= sizeof(call_id)) n1 = sizeof(call_id) - 1u;
        memcpy(call_id, s, n1);
        call_id[n1] = '\0';
        if (sep2) {
            size_t n2 = (size_t)(sep2 - (sep1 + 1));
            if (n2 >= sizeof(tool_name)) n2 = sizeof(tool_name) - 1u;
            memcpy(tool_name, sep1 + 1, n2);
            tool_name[n2] = '\0';
            if (sep2[1]) args_json = sep2 + 1;
        } else {
            snprintf(tool_name, sizeof(tool_name), "%s", sep1 + 1);
        }
    } else if (s[0]) {
        snprintf(tool_name, sizeof(tool_name), "%s", s);
    }

    uint32_t tidx = st->streamer.turn_idx;
    if (tidx >= st->turn_count && st->turn_count > 0u) tidx = st->turn_count - 1u;

    if (!st->ai_turn_used_tools && tidx < st->turn_count) {
        studio_turn_t *t = &st->turns[tidx];
        if (st->ai_status_step_idx < t->step_count &&
            st->ai_status_step_idx == t->step_count - 1u) {
            studio_tool_step_t *sp = &t->steps[st->ai_status_step_idx];
            free(sp->code_owned);
            sp->code_owned  = NULL;
            sp->code_static = NULL;
            sp->has_code    = false;
            t->step_count--;
            if (st->compile_step_idx == st->ai_status_step_idx) {
                st->compile_step_idx = STUDIO_MAX_TOOL_STEPS;
            }
            ig_sig_set_i32(st->ctx, st->turns_rev_sig, ig_sig_get_i32(st->ctx, st->turns_rev_sig) + 1);
        }
        st->ai_status_step_idx = STUDIO_MAX_TOOL_STEPS;
    }
    st->ai_turn_used_tools = true;
    st->ai_need_prose_sep  = true;

    ig_str_buf_t res_json;
    ig_str_buf_init(&res_json, ig_alloc_default());

    if (strcmp(tool_name, "read_studio_code") == 0) {
        studio_tool_read_code(st, tidx, call_id, &res_json);
    } else if (strcmp(tool_name, "patch_studio_code") == 0) {
        studio_tool_patch_code(st, tidx, call_id, args_json, &res_json);
    } else if (strcmp(tool_name, "write_studio_code") == 0) {
        studio_tool_write_code(st, tidx, call_id, args_json, &res_json);
    } else if (strcmp(tool_name, "workbench_set_breakpoint") == 0) {
        studio_tool_set_breakpoint(st, tidx, call_id, args_json, &res_json);
    } else if (!studio_tool_workbench_state(st, tidx, call_id, tool_name, args_json, &res_json)) {
        char step_lbl[96];
        snprintf(step_lbl, sizeof(step_lbl), "Unknown tool: %.48s", tool_name[0] ? tool_name : "(empty)");
        (void)studio_turn_add_step(st, tidx, STUDIO_STEP_WARN, step_lbl, "error", NULL, NULL, NULL);
        ig_str_buf_set_cstr(&res_json, "{\"ok\":false,\"error\":\"unknown tool name\"}");
        studio_send_tool_result(st, call_id, ig_str_buf_cstr(&res_json));
    }

    studio_chat_maybe_autoscroll(st);
    ig_str_buf_free(&res_json);
    ig_str_buf_free(&raw);
}

static void studio_on_ai_host_event(uint32_t kind, uint32_t progress_pct,
                                    const char *text, uint32_t len, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *st = studio_wb_get(app);
    if (!app || !app->ctx || !st) return;
    ig_ctx_t *ctx = app->ctx;

    if (kind == STUDIO_AI_EV_TOOL_CALL) {
        studio_handle_tool_call(st, text, len);
        return;
    }

    if (kind == STUDIO_AI_EV_DELTA) {
        if (!st->ai_busy || st->ai_active_gen != st->ai_req_gen) return;
        studio_streamer_t *sm = &st->streamer;
        if (progress_pct == 1u) {
            /* Prose-replace sync from host: replaces st->streamer.buf and text_sig cleanly */
            if (sm->turn_idx < st->turn_count) {
                ig_str_buf_set_cstr(&sm->buf, "");
                if (text && len > 0u) ig_str_buf_append(&sm->buf, text, len);
                st->ai_need_prose_sep = false;
                ig_sig_set_str(ctx, st->turns[sm->turn_idx].text_sig, ig_str_buf_cstr(&sm->buf));
                studio_chat_maybe_autoscroll(st);
            }
            return;
        }
        if (text && len > 0u && sm->turn_idx < st->turn_count) {
            if (st->ai_need_prose_sep) {
                if (sm->buf.len > 0u) ig_str_buf_append_cstr(&sm->buf, "\n\n");
                st->ai_need_prose_sep = false;
            }
            ig_str_buf_append(&sm->buf, text, len);
            sm->tokens_emitted += ((double)len > 4.0) ? ((double)len / 4.0) : 1.0;
            double now = site_now_ms_f64(ctx);
            double el  = (now > sm->t0_ms) ? ((now - sm->t0_ms) * 0.001) : 0.016;
            sm->measured_tok_s = (el > 0.005) ? (sm->tokens_emitted / el) : 60.0;
            char pill[64];
            studio_format_tok_rate(sm->measured_tok_s, 0.4, true, pill, sizeof(pill));
            IG_BATCH(ctx) {
                ig_sig_set_str(ctx, st->turns[sm->turn_idx].text_sig, ig_str_buf_cstr(&sm->buf));
                ig_sig_set_str(ctx, st->telemetry_sig, pill);
            }
            studio_chat_maybe_autoscroll(st);
        }
        return;
    }

    char short_msg[256];
    uint32_t sn = 0u;
    uint32_t run_len = 0u;
    for (uint32_t si = 0u; text && si < len && sn + 2u < sizeof(short_msg); si++) {
        char c = text[si];
        short_msg[sn++] = c;
        if (c == ' ' || c == '\n' || c == '\t') {
            run_len = 0u;
        } else {
            run_len++;
            /* Insert wrap opportunity after '-' or '/' inside long unbroken MLC model IDs / URLs */
            if (run_len >= 18u && (c == '-' || c == '/' || c == ':') && sn + 2u < sizeof(short_msg)) {
                short_msg[sn++] = ' ';
                run_len = 0u;
            }
        }
    }
    short_msg[sn] = '\0';

    if (kind == STUDIO_AI_EV_STATUS) {
        if (!st->ai_busy || st->ai_active_gen != st->ai_req_gen) return;
        studio_streamer_t *sm = &st->streamer;
        if (progress_pct > 0u) {
            if ((double)progress_pct > sm->tokens_emitted) sm->tokens_emitted = (double)progress_pct;
            double now = site_now_ms_f64(ctx);
            double el  = (now > sm->t0_ms) ? ((now - sm->t0_ms) * 0.001) : 0.016;
            sm->measured_tok_s = (el > 0.005) ? (sm->tokens_emitted / el) : 40.0;
            char pill[64];
            studio_format_tok_rate(sm->measured_tok_s, 0.4, true, pill, sizeof(pill));
            ig_sig_set_str(ctx, st->telemetry_sig, pill);
        }
        if (short_msg[0] && sm->turn_idx < st->turn_count && st->ai_status_step_idx < STUDIO_MAX_TOOL_STEPS) {
            studio_turn_update_step(st, sm->turn_idx, st->ai_status_step_idx,
                                    STUDIO_STEP_ACTIVE, short_msg, NULL);
        }
    } else if (kind == STUDIO_AI_EV_CODE) {
        if (!st->ai_busy || st->ai_active_gen != st->ai_req_gen) return;
        st->ai_busy = false;
        uint32_t tidx = st->streamer.turn_idx;
        double tok_s  = st->streamer.measured_tok_s > 1.0 ? st->streamer.measured_tok_s : 100.0;
        char done_pill[64];
        studio_format_tok_rate(tok_s, 0.4, true, done_pill, sizeof(done_pill));
        studio_stop_stream(st, done_pill, IG_TONE_SUCCESS, true);
        IG_BATCH(ctx) {
            ig_sig_set_bool(ctx, st->ai_busy_sig, false);
            ig_sig_set_str(ctx, st->ai_send_label_sig, "Send");
        }

        const char *full_raw = (text && len > 0u) ? text : ig_str_buf_cstr(&st->streamer.buf);
        ig_str_buf_t prose_b, code_b;
        ig_str_buf_init(&prose_b, ig_alloc_default());
        ig_str_buf_init(&code_b,  ig_alloc_default());
        studio_parsed_actions_t act;
        studio_parse_ai_response(full_raw, &prose_b, &code_b, &act);

        if (tidx < st->turn_count) {
            if (st->ai_turn_used_tools && !act.has_code) {
                const char *ps = (text && len > 0u) ? text : ig_str_buf_cstr(&st->streamer.buf);
                ig_sig_set_str(ctx, st->turns[tidx].text_sig,
                               (ps && ps[0]) ? ps : "Applied changes to studio.c and compiled live.");
            } else {
                const char *ps = ig_str_buf_cstr(&prose_b);
                ig_sig_set_str(ctx, st->turns[tidx].text_sig,
                               (ps && ps[0]) ? ps : "Applied changes to studio.c and compiled live.");
            }
        }
        if (act.has_code) {
            (void)studio_turn_add_step(st, tidx, STUDIO_STEP_DONE,
                                       "Write studio.c", NULL, "studio.c", NULL, ig_str_buf_cstr(&code_b));
            uint32_t cmp_sidx = st->ai_status_step_idx;
            if (cmp_sidx < STUDIO_MAX_TOOL_STEPS) {
                studio_turn_update_step(st, tidx, cmp_sidx,
                                        STUDIO_STEP_ACTIVE, "Compiling studio.c...", "...");
            } else {
                cmp_sidx = studio_turn_add_step(st, tidx, STUDIO_STEP_ACTIVE,
                                                "Compiling studio.c...", "...", NULL, NULL, NULL);
            }
            studio_compile_source(st, ig_str_buf_cstr(&code_b), tidx, cmp_sidx);
        } else if (st->ai_turn_used_tools) {
            if (st->ai_status_step_idx < STUDIO_MAX_TOOL_STEPS) {
                studio_turn_update_step(st, tidx, st->ai_status_step_idx,
                                        STUDIO_STEP_DONE, "Workbench agent loop complete", "done");
            }
        } else {
            const char *ps = ig_str_buf_cstr(&prose_b);
            if (ps && ps[0]) {
                studio_turn_update_step(st, tidx, st->ai_status_step_idx,
                                        STUDIO_STEP_DONE, "Assistant replied", "done");
            } else {
                studio_turn_update_step(st, tidx, st->ai_status_step_idx,
                                        STUDIO_STEP_WARN, "No on_mount() C11 block found", "skipped");
            }
        }
        if (st->real_wb) {
            if (act.set_bp)     ig_wb_set_breakpoint(st->real_wb, act.bp);
            if (act.open_ab)    ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_REVIEW);
            if (act.set_theme)  ig_wb_set_dark(st->real_wb, act.theme_dark);
            if (act.resolve_pins) {
                uint32_t n = ig_wb_comment_count(st->real_wb);
                for (uint32_t i = 0u; i < n; i++) {
                    ig_wb_comment_summary_t cs;
                    if (ig_wb_get_comment_summary(st->real_wb, i, &cs) && !cs.resolved) {
                        (void)ig_wb_resolve_comment(st->real_wb, cs.id, "Resolved by local agent.");
                    }
                }
            }
        }
        ig_str_buf_free(&prose_b);
        ig_str_buf_free(&code_b);
        studio_sync_context_and_mobile(st);
    } else {
        /* Error or native offline note — ignore stale chat errors after Stop! */
        bool was_chat = st->ai_busy && (st->ai_active_gen == st->ai_req_gen);
        if (!was_chat) return;
        st->ai_busy = false;
        uint32_t tidx = st->streamer.turn_idx;
        studio_stop_stream(st, "Local AI offline", IG_TONE_WARNING, true);
        IG_BATCH(ctx) {
            ig_sig_set_bool(ctx, st->ai_busy_sig, false);
            ig_sig_set_str(ctx, st->ai_send_label_sig, "Send");
        }
        if (tidx < st->turn_count) {
            if (st->ai_status_step_idx < STUDIO_MAX_TOOL_STEPS) {
                studio_turn_update_step(st, tidx, st->ai_status_step_idx,
                                        STUDIO_STEP_WARN, "Local AI note", "offline");
            } else {
                (void)studio_turn_add_step(st, tidx, STUDIO_STEP_WARN,
                                           "Local AI note", "offline", NULL, NULL, NULL);
            }
            ig_sig_set_str(ctx, st->turns[tidx].text_sig, short_msg[0] ? short_msg : "Local AI request failed.");
        }
    }
}

#endif /* IGNI_FLAGSHIP_SITE_STUDIO_TOOLS_H */
