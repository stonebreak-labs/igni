#ifndef IGNI_FLAGSHIP_SITE_STUDIO_TOOLS_H
#define IGNI_FLAGSHIP_SITE_STUDIO_TOOLS_H

/* ==================== Pure-C11 ig_agent_t Workbench Tools & Raw HTTP Bridge ==================== */

static uint32_t studio_tool_begin_step(studio_wb_t *st, bool keep_code_stream) {
    uint32_t tidx = studio_active_turn_idx(st);
    if (!st || !st->ctx || !st->agent || tidx == STUDIO_STEP_NONE) return STUDIO_STEP_NONE;
    if (st->ai_status_step_idx != STUDIO_STEP_NONE) {
        (void)ig_agent_pop_step(st->ctx, st->agent, tidx, st->ai_status_step_idx);
        if (st->compile_step_idx == st->ai_status_step_idx) {
            st->compile_step_idx = STUDIO_STEP_NONE;
        }
        st->ai_status_step_idx = STUDIO_STEP_NONE;
    }
    if (!keep_code_stream && st->ai_stream_step_idx != STUDIO_STEP_NONE) {
        (void)ig_agent_pop_step(st->ctx, st->agent, tidx, st->ai_stream_step_idx);
        if (st->compile_step_idx == st->ai_stream_step_idx) {
            st->compile_step_idx = STUDIO_STEP_NONE;
        }
        st->ai_stream_step_idx = STUDIO_STEP_NONE;
    }
    st->ai_turn_used_tools = true;
    return tidx;
}

static uint32_t studio_tool_take_code_step(ig_ctx_t *ctx, ig_agent_t *agent, studio_wb_t *st,
                                           uint32_t tidx, ig_agent_step_state_t state,
                                           const char *label, const char *metric,
                                           const char *final_code) {
    uint32_t sidx = st->ai_stream_step_idx;
    st->ai_stream_step_idx = STUDIO_STEP_NONE;
    if (tidx == STUDIO_STEP_NONE) return STUDIO_STEP_NONE;
    if (sidx != STUDIO_STEP_NONE) {
        IG_BATCH(ctx) {
            ig_agent_set_step_code(ctx, agent, tidx, sidx, final_code, false);
            ig_agent_set_step_streaming(ctx, agent, tidx, sidx, false);
            ig_agent_update_step(ctx, agent, tidx, sidx, state, label, metric);
        }
        return sidx;
    }
    return ig_agent_add_step(ctx, agent, tidx, state, label, metric,
                             final_code ? "studio.c" : NULL, final_code);
}

static void studio_tool_read_code_fn(ig_ctx_t *ctx, ig_agent_t *agent,
                                     const char *call_id, const char *args_json, void *ud) {
    (void)args_json;
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || !ctx || !agent) return;
    uint32_t tidx = studio_tool_begin_step(st, false);
    const char *cur = ig_str_buf_cstr(&st->current_src);
    if (!cur) cur = "";

    ig_str_buf_t numbered, res_json;
    ig_str_buf_init(&numbered, ig_alloc_default());
    ig_str_buf_init(&res_json, ig_alloc_default());
    uint32_t line_no = 0u;
    const char *p = cur;
    if (*p) line_no = 1u;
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
    if (tidx != STUDIO_STEP_NONE) {
        (void)ig_agent_add_step(ctx, agent, tidx, IG_AGENT_STEP_DONE, "Read studio.c", metric, NULL, NULL);
    }
    char head[64];
    snprintf(head, sizeof(head), "{\"ok\":true,\"lines\":%u,\"code\":", (unsigned)line_no);
    ig_str_buf_set_cstr(&res_json, head);
    (void)ig_agent_json_append_escaped(&res_json, ig_str_buf_cstr(&numbered));
    ig_str_buf_append_cstr(&res_json, "}");
    ig_str_buf_free(&numbered);
    ig_agent_tool_finish(ctx, agent, call_id, ig_str_buf_cstr(&res_json));
    ig_str_buf_free(&res_json);
}

static void studio_tool_patch_code_fn(ig_ctx_t *ctx, ig_agent_t *agent,
                                      const char *call_id, const char *args_json, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || !ctx || !agent) return;
    uint32_t tidx = studio_tool_begin_step(st, true);

    ig_str_buf_t search_b, replace_b, patched;
    ig_str_buf_init(&search_b,  ig_alloc_default());
    ig_str_buf_init(&replace_b, ig_alloc_default());
    ig_str_buf_init(&patched,   ig_alloc_default());
    bool has_s = ig_agent_json_get_str(args_json, "search", &search_b);
    bool has_r = ig_agent_json_get_str(args_json, "replace", &replace_b);
    const char *cur = ig_str_buf_cstr(&st->current_src);
    if (!cur || !cur[0]) cur = k_studio_build_clean;
    const char *srch = ig_str_buf_cstr(&search_b);
    const char *hit  = (has_s && has_r && srch && srch[0]) ? strstr(cur, srch) : NULL;

    if (!hit) {
        (void)studio_tool_take_code_step(ctx, agent, st, tidx, IG_AGENT_STEP_WARN,
                                         "Patch studio.c \xC2\xB7 search not found", "miss", NULL);
        ig_agent_tool_finish(
            ctx, agent, call_id,
            "{\"ok\":false,\"compile_ms\":0,\"error\":\"search string not found in current studio.c; call read_studio_code() first\",\"audit_issues\":0,\"first_issue\":\"\"}");
    } else {
        size_t prefix_len = (size_t)(hit - cur);
        ig_str_buf_append(&patched, cur, prefix_len);
        ig_str_buf_append(&patched, ig_str_buf_cstr(&replace_b), replace_b.len);
        ig_str_buf_append_cstr(&patched, hit + search_b.len);
        uint32_t sidx = studio_tool_take_code_step(
            ctx, agent, st, tidx, IG_AGENT_STEP_ACTIVE,
            "Patch studio.c \xC2\xB7 compiling...", "...", ig_str_buf_cstr(&patched));
        st->pending_tool_active    = true;
        st->pending_tool_is_patch  = true;
        st->pending_tool_req_token = ig_agent_active_token(agent);
        snprintf(st->pending_tool_call_id, sizeof(st->pending_tool_call_id), "%s", call_id ? call_id : "");
        studio_compile_source(st, ig_str_buf_cstr(&patched), tidx, sidx);
    }
    ig_str_buf_free(&search_b);
    ig_str_buf_free(&replace_b);
    ig_str_buf_free(&patched);
}

static void studio_tool_write_code_fn(ig_ctx_t *ctx, ig_agent_t *agent,
                                      const char *call_id, const char *args_json, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || !ctx || !agent) return;
    uint32_t tidx = studio_tool_begin_step(st, true);

    ig_str_buf_t code_b, final_code;
    ig_str_buf_init(&code_b,     ig_alloc_default());
    ig_str_buf_init(&final_code, ig_alloc_default());
    bool has_c = ig_agent_json_get_str(args_json, "code", &code_b);
    const char *cs = ig_str_buf_cstr(&code_b);
    if (!has_c || !cs || !cs[0] || !strstr(cs, "on_mount")) {
        (void)studio_tool_take_code_step(ctx, agent, st, tidx, IG_AGENT_STEP_WARN,
                                         "Write studio.c \xC2\xB7 missing on_mount()", "error", NULL);
        ig_agent_tool_finish(
            ctx, agent, call_id,
            "{\"ok\":false,\"compile_ms\":0,\"error\":\"code must define void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud)\",\"audit_issues\":0,\"first_issue\":\"\"}");
    } else {
        if (!strstr(cs, "#include")) ig_str_buf_append_cstr(&final_code, "#include <igni/short.h>\n\n");
        ig_str_buf_append_cstr(&final_code, cs);
        uint32_t sidx = studio_tool_take_code_step(
            ctx, agent, st, tidx, IG_AGENT_STEP_ACTIVE,
            "Write studio.c \xC2\xB7 compiling...", "...", ig_str_buf_cstr(&final_code));
        st->pending_tool_active    = true;
        st->pending_tool_is_patch  = false;
        st->pending_tool_req_token = ig_agent_active_token(agent);
        snprintf(st->pending_tool_call_id, sizeof(st->pending_tool_call_id), "%s", call_id ? call_id : "");
        studio_compile_source(st, ig_str_buf_cstr(&final_code), tidx, sidx);
    }
    ig_str_buf_free(&code_b);
    ig_str_buf_free(&final_code);
}

static void studio_tool_set_bp_fn(ig_ctx_t *ctx, ig_agent_t *agent,
                                  const char *call_id, const char *args_json, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || !ctx || !agent || !st->real_wb) return;
    uint32_t tidx = studio_tool_begin_step(st, false);

    ig_str_buf_t bp_b, res_json;
    ig_str_buf_init(&bp_b,     ig_alloc_default());
    ig_str_buf_init(&res_json, ig_alloc_default());
    (void)ig_agent_json_get_str(args_json, "breakpoint", &bp_b);
    const char *bs = ig_str_buf_cstr(&bp_b);
    ig_wb_bp_t bp = IG_WB_BP_FULL;
    const char *bp_disp = "Full", *bp_slug = "full", *bp_dim = "Full";
    bool valid = true;
    if (site_str_icontains(bs, "xs"))        { bp = IG_WB_BP_XS;   bp_disp = "XS";   bp_slug = "xs";   bp_dim = "310px"; }
    else if (site_str_icontains(bs, "sm"))   { bp = IG_WB_BP_SM;   bp_disp = "SM";   bp_slug = "sm";   bp_dim = "450px"; }
    else if (site_str_icontains(bs, "md"))   { bp = IG_WB_BP_MD;   bp_disp = "MD";   bp_slug = "md";   bp_dim = "760px"; }
    else if (site_str_icontains(bs, "lg"))   { bp = IG_WB_BP_LG;   bp_disp = "LG";   bp_slug = "lg";   bp_dim = "1040px"; }
    else if (site_str_icontains(bs, "full")) { bp = IG_WB_BP_FULL; bp_disp = "Full"; bp_slug = "full"; bp_dim = "Full"; }
    else valid = false;

    if (!valid) {
        ig_str_buf_set_cstr(&res_json, "{\"ok\":false,\"error\":\"invalid breakpoint; use full, xs, sm, md, or lg\"}");
    } else {
        ig_wb_set_breakpoint(st->real_wb, bp);
        ig_wb_audit_summary_t aud;
        memset(&aud, 0, sizeof(aud));
        st->last_audit_issues = ig_wb_run_stage_audit(st->real_wb, &aud) ? aud.total_issues : 0u;
        if (st->last_audit_issues > 0u) {
            snprintf(st->last_audit_err, sizeof(st->last_audit_err), "%s",
                     aud.first_issue[0] ? aud.first_issue : "Stage WCAG audit reported issues.");
        } else {
            st->last_audit_err[0] = '\0';
        }
        char step_lbl[64], met[32];
        snprintf(step_lbl, sizeof(step_lbl), "Workbench: Breakpoint -> %s", bp_disp);
        if (st->last_audit_issues > 0u) {
            snprintf(met, sizeof(met), "%u %s", (unsigned)st->last_audit_issues,
                     st->last_audit_issues == 1u ? "issue" : "issues");
        } else {
            snprintf(met, sizeof(met), "%s", bp_dim);
        }
        if (tidx != STUDIO_STEP_NONE) {
            (void)ig_agent_add_step(ctx, agent, tidx,
                                    st->last_audit_issues == 0u ? IG_AGENT_STEP_DONE : IG_AGENT_STEP_WARN,
                                    step_lbl, met, NULL, NULL);
        }
        char head[128];
        snprintf(head, sizeof(head), "{\"ok\":true,\"breakpoint\":\"%s\",\"audit_issues\":%u,\"first_issue\":",
                 bp_slug, (unsigned)st->last_audit_issues);
        ig_str_buf_set_cstr(&res_json, head);
        (void)ig_agent_json_append_escaped(&res_json, st->last_audit_err);
        ig_str_buf_append_cstr(&res_json, "}");
    }
    ig_str_buf_free(&bp_b);
    studio_sync_context_and_mobile(st);
    ig_agent_tool_finish(ctx, agent, call_id, ig_str_buf_cstr(&res_json));
    ig_str_buf_free(&res_json);
}

static void studio_tool_get_pins_fn(ig_ctx_t *ctx, ig_agent_t *agent,
                                    const char *call_id, const char *args_json, void *ud) {
    (void)args_json;
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || !ctx || !agent || !st->real_wb) return;
    uint32_t tidx = studio_tool_begin_step(st, false);
    uint32_t open_n = ig_wb_comment_open_count(st->real_wb);
    char step_lbl[64];
    snprintf(step_lbl, sizeof(step_lbl), "Workbench: Read %u open %s",
             (unsigned)open_n, open_n == 1u ? "pin" : "pins");
    if (tidx != STUDIO_STEP_NONE) {
        (void)ig_agent_add_step(ctx, agent, tidx, IG_AGENT_STEP_DONE, step_lbl, "pins", NULL, NULL);
    }
    ig_str_buf_t res_json;
    ig_str_buf_init(&res_json, ig_alloc_default());
    if (!ig_wb_comments_to_json(st->real_wb, true, &res_json)) {
        ig_str_buf_set_cstr(&res_json, "{\"ok\":true,\"count\":0,\"open_count\":0,\"comments\":[]}");
    } else {
        while (res_json.len > 0u &&
               (res_json.data[res_json.len - 1u] == '\n' || res_json.data[res_json.len - 1u] == '\r')) {
            res_json.data[--res_json.len] = '\0';
        }
    }
    ig_agent_tool_finish(ctx, agent, call_id, ig_str_buf_cstr(&res_json));
    ig_str_buf_free(&res_json);
}

static void studio_tool_resolve_pin_fn(ig_ctx_t *ctx, ig_agent_t *agent,
                                       const char *call_id, const char *args_json, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || !ctx || !agent || !st->real_wb) return;
    uint32_t tidx = studio_tool_begin_step(st, false);
    int32_t pid = 0;
    bool has_id = ig_agent_json_get_i32(args_json, "id", &pid);
    ig_str_buf_t rep_b;
    ig_str_buf_init(&rep_b, ig_alloc_default());
    (void)ig_agent_json_get_str(args_json, "reply", &rep_b);
    const char *reply = (rep_b.len > 0u) ? ig_str_buf_cstr(&rep_b) : "Resolved by local agent.";
    bool ok = (has_id && pid > 0) ? ig_wb_resolve_comment(st->real_wb, (uint32_t)pid, reply) : false;
    st->wb_open_pins = ig_wb_comment_open_count(st->real_wb);

    char step_lbl[64];
    if (ok) snprintf(step_lbl, sizeof(step_lbl), "Workbench: Resolved pin #%d", (int)pid);
    else    snprintf(step_lbl, sizeof(step_lbl), "Workbench: Pin #%d not found", (int)pid);
    if (tidx != STUDIO_STEP_NONE) {
        (void)ig_agent_add_step(ctx, agent, tidx,
                                ok ? IG_AGENT_STEP_DONE : IG_AGENT_STEP_WARN,
                                step_lbl, ok ? "resolved" : "miss", NULL, NULL);
    }
    char jbuf[128];
    snprintf(jbuf, sizeof(jbuf), "{\"ok\":%s,\"id\":%d,\"open_pins\":%u}",
             ok ? "true" : "false", (int)pid, (unsigned)st->wb_open_pins);
    ig_str_buf_free(&rep_b);
    studio_sync_context_and_mobile(st);
    ig_agent_tool_finish(ctx, agent, call_id, jbuf);
}

static void studio_tool_open_ab_fn(ig_ctx_t *ctx, ig_agent_t *agent,
                                   const char *call_id, const char *args_json, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || !ctx || !agent || !st->real_wb) return;
    uint32_t tidx = studio_tool_begin_step(st, false);
    int32_t opt = -1;
    bool has_opt = ig_agent_json_get_i32(args_json, "option", &opt);
    ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_REVIEW);
    if (has_opt && opt >= 0 && ig_ab_count(ctx) > 0u) {
        (void)ig_wb_ab_select(st->real_wb, "0", opt);
        st->wb_ab_selected = opt;
    }
    char step_lbl[64];
    if (has_opt && opt >= 0) snprintf(step_lbl, sizeof(step_lbl), "Workbench: Open A/B Review (Option %d)", (int)opt);
    else                     snprintf(step_lbl, sizeof(step_lbl), "Workbench: Open A/B Review");
    if (tidx != STUDIO_STEP_NONE) {
        (void)ig_agent_add_step(ctx, agent, tidx, IG_AGENT_STEP_DONE, step_lbl, "A/B", NULL, NULL);
    }
    ig_str_buf_t res_json;
    ig_str_buf_init(&res_json, ig_alloc_default());
    if (!ig_wb_ab_to_json(st->real_wb, false, &res_json)) {
        ig_str_buf_set_cstr(&res_json, "{\"ok\":true,\"count\":0,\"items\":[]}");
    } else {
        while (res_json.len > 0u &&
               (res_json.data[res_json.len - 1u] == '\n' || res_json.data[res_json.len - 1u] == '\r')) {
            res_json.data[--res_json.len] = '\0';
        }
    }
    studio_sync_context_and_mobile(st);
    ig_agent_tool_finish(ctx, agent, call_id, ig_str_buf_cstr(&res_json));
    ig_str_buf_free(&res_json);
}

/* ==================== ig_agent_t Transport & Lifecycle Callbacks ==================== */

static void studio_agent_send_http(ig_ctx_t *ctx, ig_agent_t *agent, uint64_t req_token,
                                   const char *endpoint, const char *model,
                                   const char *body_json, size_t body_len, void *ud) {
    (void)model;
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || !ctx || !agent) return;
    st->active_req_token = req_token;

    if (!st->ai_turn_used_tools && st->ai_status_step_idx == STUDIO_STEP_NONE) {
        uint32_t tidx = studio_active_turn_idx(st);
        if (tidx != STUDIO_STEP_NONE) {
            st->ai_status_step_idx = ig_agent_add_step(
                ctx, agent, tidx, IG_AGENT_STEP_ACTIVE,
                "Streaming from local model...", "SSE", NULL, NULL);
            st->compile_turn_idx = tidx;
            st->compile_step_idx = st->ai_status_step_idx;
        }
    }

    if (st->app && st->app->studio_http_post_fn) {
        const char *ep = (endpoint && endpoint[0]) ? endpoint : "http://localhost:11434/v1/chat/completions";
        st->app->studio_http_post_fn(ctx, (uint32_t)req_token, ep, (uint32_t)strlen(ep),
                                     body_json ? body_json : "", (uint32_t)body_len);
    } else {
        ig_agent_feed_error(ctx, agent, req_token, "No HTTP transport configured.");
    }
}

static void studio_agent_cancel_http(ig_ctx_t *ctx, ig_agent_t *agent, uint64_t req_token, void *ud) {
    (void)ctx; (void)agent;
    studio_wb_t *st = (studio_wb_t *)ud;
    if (st && st->app && st->app->studio_http_cancel_fn) {
        st->app->studio_http_cancel_fn((uint32_t)req_token);
    }
}

static void studio_agent_on_status(ig_ctx_t *ctx, ig_agent_t *agent, const char *status, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || !ctx || !agent || !status || !status[0]) return;
    uint32_t tidx = studio_active_turn_idx(st);
    if (!st->ai_turn_used_tools && tidx != STUDIO_STEP_NONE && st->ai_status_step_idx != STUDIO_STEP_NONE &&
        ig_sig_get_bool(ctx, ig_agent_busy_sig(agent))) {
        ig_agent_update_step(ctx, agent, tidx, st->ai_status_step_idx,
                             IG_AGENT_STEP_ACTIVE, status, NULL);
    }
}

static const char *studio_tool_stream_label(const char *tool_name) {
    if (!tool_name || !tool_name[0]) return "Preparing tool call...";
    if (strcmp(tool_name, "write_studio_code") == 0)        return "Writing studio.c...";
    if (strcmp(tool_name, "patch_studio_code") == 0)        return "Patching studio.c...";
    if (strcmp(tool_name, "read_studio_code") == 0)         return "Reading studio.c...";
    if (strcmp(tool_name, "workbench_set_breakpoint") == 0) return "Resizing Workbench stage...";
    if (strcmp(tool_name, "workbench_get_pins") == 0)       return "Reading Workbench review pins...";
    if (strcmp(tool_name, "workbench_resolve_pin") == 0)    return "Resolving Workbench review pin...";
    if (strcmp(tool_name, "workbench_open_ab") == 0)        return "Opening Workbench A/B Review...";
    return "Preparing tool call...";
}

static void studio_agent_on_tool_stream(ig_ctx_t *ctx, ig_agent_t *agent,
                                        const char *tool_name, const char *arg_key,
                                        const char *partial_val, size_t total_arg_bytes,
                                        void *ud) {
    (void)arg_key; (void)total_arg_bytes;
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || !ctx || !agent) return;
    uint32_t tidx = studio_active_turn_idx(st);
    if (tidx == STUDIO_STEP_NONE) return;

    const char *label = studio_tool_stream_label(tool_name);
    bool is_code_tool = tool_name && (strcmp(tool_name, "write_studio_code") == 0 ||
                                      strcmp(tool_name, "patch_studio_code") == 0);

    if (is_code_tool && partial_val && partial_val[0]) {
        uint32_t lines = 1u;
        for (const char *p = partial_val; *p; p++) {
            if (*p == '\n') lines++;
        }
        char metric[32];
        snprintf(metric, sizeof(metric), "%u %s",
                 (unsigned)lines, lines == 1u ? "line" : "lines");

        uint32_t sidx = st->ai_stream_step_idx;
        if (sidx == STUDIO_STEP_NONE) {
            if (st->ai_status_step_idx != STUDIO_STEP_NONE) {
                uint32_t old_idx = st->ai_status_step_idx;
                st->ai_status_step_idx = STUDIO_STEP_NONE;
                if (st->compile_step_idx == old_idx) st->compile_step_idx = STUDIO_STEP_NONE;
                IG_BATCH(ctx) {
                    (void)ig_agent_pop_step(ctx, agent, tidx, old_idx);
                    sidx = ig_agent_add_step(ctx, agent, tidx, IG_AGENT_STEP_ACTIVE,
                                             label, metric, "studio.c", partial_val);
                    if (sidx != STUDIO_STEP_NONE) {
                        ig_agent_set_step_streaming(ctx, agent, tidx, sidx, true);
                        ig_agent_set_step_code(ctx, agent, tidx, sidx, partial_val, true);
                    }
                }
            } else {
                IG_BATCH(ctx) {
                    sidx = ig_agent_add_step(ctx, agent, tidx, IG_AGENT_STEP_ACTIVE,
                                             label, metric, "studio.c", partial_val);
                    if (sidx != STUDIO_STEP_NONE) {
                        ig_agent_set_step_streaming(ctx, agent, tidx, sidx, true);
                        ig_agent_set_step_code(ctx, agent, tidx, sidx, partial_val, true);
                    }
                }
            }
            st->ai_stream_step_idx = sidx;
            return;
        }

        IG_BATCH(ctx) {
            ig_agent_update_step(ctx, agent, tidx, sidx, IG_AGENT_STEP_ACTIVE, label, metric);
            ig_agent_set_step_streaming(ctx, agent, tidx, sidx, true);
            ig_agent_set_step_code(ctx, agent, tidx, sidx, partial_val, true);
        }
        return;
    }

    if (st->ai_stream_step_idx != STUDIO_STEP_NONE) return;
    if (st->ai_status_step_idx != STUDIO_STEP_NONE) {
        ig_agent_update_step(ctx, agent, tidx, st->ai_status_step_idx,
                             IG_AGENT_STEP_ACTIVE, label, NULL);
    } else {
        st->ai_status_step_idx = ig_agent_add_step(ctx, agent, tidx, IG_AGENT_STEP_ACTIVE,
                                                   label, "SSE", NULL, NULL);
    }
}

static void studio_agent_on_turn_done(ig_ctx_t *ctx, ig_agent_t *agent,
                                      uint32_t turn_idx, const char *final_text, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || !ctx || !agent) return;
    if (st->ai_stream_step_idx != STUDIO_STEP_NONE) {
        ig_agent_set_step_streaming(ctx, agent, turn_idx, st->ai_stream_step_idx, false);
        st->ai_stream_step_idx = STUDIO_STEP_NONE;
    }

    if (st->ai_turn_used_tools) {
        if (!final_text || !final_text[0]) {
            ig_agent_set_turn_text(ctx, agent, turn_idx,
                                   st->last_compile_ok
                                       ? "Applied changes to studio.c and compiled live."
                                       : "Build failed. Click Fix build error or refine your prompt to retry.");
        }
        studio_sync_context_and_mobile(st);
        return;
    }

    /* Non-tool local model fallback: extract fenced ```c on_mount() block cleanly */
    ig_str_buf_t prose_b, code_b;
    ig_str_buf_init(&prose_b, ig_alloc_default());
    ig_str_buf_init(&code_b,  ig_alloc_default());
    studio_parsed_actions_t act;
    studio_parse_ai_response(final_text ? final_text : "", &prose_b, &code_b, &act);

    if (act.has_code) {
        const char *ps = ig_str_buf_cstr(&prose_b);
        ig_agent_set_turn_text(ctx, agent, turn_idx,
                               (ps && ps[0]) ? ps : "Applied changes to studio.c and compiled live.");
        if (st->ai_status_step_idx != STUDIO_STEP_NONE) {
            (void)ig_agent_pop_step(ctx, agent, turn_idx, st->ai_status_step_idx);
            st->ai_status_step_idx = STUDIO_STEP_NONE;
        }
        (void)ig_agent_add_step(ctx, agent, turn_idx, IG_AGENT_STEP_DONE,
                                "Write studio.c", "Code", "studio.c", ig_str_buf_cstr(&code_b));
        uint32_t cmp_sidx = ig_agent_add_step(ctx, agent, turn_idx, IG_AGENT_STEP_ACTIVE,
                                              "Compiling studio.c...", "...", NULL, NULL);
        studio_compile_source(st, ig_str_buf_cstr(&code_b), turn_idx, cmp_sidx);
    } else if (st->ai_status_step_idx != STUDIO_STEP_NONE) {
        ig_agent_update_step(ctx, agent, turn_idx, st->ai_status_step_idx,
                             IG_AGENT_STEP_DONE, "Assistant replied", "done");
        st->ai_status_step_idx = STUDIO_STEP_NONE;
    }

    ig_str_buf_free(&prose_b);
    ig_str_buf_free(&code_b);
    studio_sync_context_and_mobile(st);
}

static void studio_agent_on_error(ig_ctx_t *ctx, ig_agent_t *agent, const char *err_msg, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || !ctx || !agent) return;
    uint32_t tidx = studio_active_turn_idx(st);
    const char *msg = (err_msg && err_msg[0]) ? err_msg : "Local AI request failed.";
    if (tidx != STUDIO_STEP_NONE) {
        if (st->ai_stream_step_idx != STUDIO_STEP_NONE) {
            IG_BATCH(ctx) {
                ig_agent_set_step_streaming(ctx, agent, tidx, st->ai_stream_step_idx, false);
                ig_agent_update_step(ctx, agent, tidx, st->ai_stream_step_idx,
                                     IG_AGENT_STEP_WARN, "Local AI note", "offline");
            }
            st->ai_stream_step_idx = STUDIO_STEP_NONE;
        } else if (st->ai_status_step_idx != STUDIO_STEP_NONE) {
            ig_agent_update_step(ctx, agent, tidx, st->ai_status_step_idx,
                                 IG_AGENT_STEP_WARN, "Local AI note", "offline");
            st->ai_status_step_idx = STUDIO_STEP_NONE;
        } else {
            (void)ig_agent_add_step(ctx, agent, tidx, IG_AGENT_STEP_WARN,
                                    "Local AI note", "offline", NULL, NULL);
        }
        ig_agent_set_turn_text(ctx, agent, tidx, msg);
    }
    st->ai_stream_step_idx = STUDIO_STEP_NONE;
    studio_sync_context_and_mobile(st);
}

static void studio_on_http_event(uint32_t token, uint32_t kind,
                                 const char *data, uint32_t len, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *st = studio_wb_get(app);
    if (!st || !st->ctx || !st->agent) return;
    if ((uint32_t)st->active_req_token != token) return;

    if (kind == SITE_HTTP_EV_CHUNK) {
        ig_agent_feed_sse(st->ctx, st->agent, st->active_req_token, data, (size_t)len);
    } else if (kind == SITE_HTTP_EV_EOF) {
        ig_agent_feed_eof(st->ctx, st->agent, st->active_req_token);
    } else {
        ig_agent_feed_error(st->ctx, st->agent, st->active_req_token,
                            (data && len > 0u) ? data : "Local AI HTTP error.");
    }
}

static ig_agent_t *studio_create_agent(ig_ctx_t *ctx, studio_wb_t *st) {
    const ig_agent_tool_t tools[7] = {
        {
            .name        = "read_studio_code",
            .description = "Read the current live studio.c source code with 1-based line numbers.",
            .params_json = "{\"type\":\"object\",\"properties\":{},\"required\":[]}",
            .execute     = studio_tool_read_code_fn,
            .ud          = st,
        },
        {
            .name        = "patch_studio_code",
            .description = "Apply a targeted in-place replacement in studio.c, compile live, and run the WCAG/layout stage auditor.",
            .params_json = "{\"type\":\"object\",\"properties\":{\"search\":{\"type\":\"string\",\"description\":\"Exact existing snippet in studio.c to replace.\"},\"replace\":{\"type\":\"string\",\"description\":\"Replacement C11 snippet.\"}},\"required\":[\"search\",\"replace\"]}",
            .execute     = studio_tool_patch_code_fn,
            .ud          = st,
        },
        {
            .name        = "write_studio_code",
            .description = "Write a complete studio.c file defining void on_mount(...), compile live, and run the WCAG/layout stage auditor.",
            .params_json = "{\"type\":\"object\",\"properties\":{\"code\":{\"type\":\"string\",\"description\":\"Complete pure ISO C11 studio.c source starting with #include <igni/short.h>.\"}},\"required\":[\"code\"]}",
            .execute     = studio_tool_write_code_fn,
            .ud          = st,
        },
        {
            .name        = "workbench_set_breakpoint",
            .description = "Switch the real Igni Workbench viewport breakpoint and run the stage auditor.",
            .params_json = "{\"type\":\"object\",\"properties\":{\"breakpoint\":{\"type\":\"string\",\"enum\":[\"full\",\"xs\",\"sm\",\"md\",\"lg\"],\"description\":\"Target Workbench breakpoint.\"}},\"required\":[\"breakpoint\"]}",
            .execute     = studio_tool_set_bp_fn,
            .ud          = st,
        },
        {
            .name        = "workbench_get_pins",
            .description = "Read all open user Review Pins anchored on the Workbench stage as JSON.",
            .params_json = "{\"type\":\"object\",\"properties\":{},\"required\":[]}",
            .execute     = studio_tool_get_pins_fn,
            .ud          = st,
        },
        {
            .name        = "workbench_resolve_pin",
            .description = "Resolve an open Workbench Review Pin by ID with a concise verification reply.",
            .params_json = "{\"type\":\"object\",\"properties\":{\"id\":{\"type\":\"integer\",\"description\":\"Numeric Review Pin ID.\"},\"reply\":{\"type\":\"string\",\"description\":\"Short resolution note describing what was fixed.\"}},\"required\":[\"id\"]}",
            .execute     = studio_tool_resolve_pin_fn,
            .ud          = st,
        },
        {
            .name        = "workbench_open_ab",
            .description = "Open the Workbench A/B Review sidebar and optionally select variant index 0, 1, or 2.",
            .params_json = "{\"type\":\"object\",\"properties\":{\"option\":{\"type\":\"integer\",\"description\":\"Optional A/B option index (0=Original, 1=Option A, 2=Option B).\"}},\"required\":[]}",
            .execute     = studio_tool_open_ab_fn,
            .ud          = st,
        },
    };
    const ig_agent_desc_t desc = {
        .system_prompt  = k_studio_ai_system_prompt,
        .endpoint       = "http://localhost:11434/v1/chat/completions",
        .model          = "qwen2.5-coder:7b",
        .temperature    = 0.2f,
        .max_steps      = 6u,
        .tools          = tools,
        .tool_count     = 7u,
        .send_request   = studio_agent_send_http,
        .cancel_request = studio_agent_cancel_http,
        .on_turn_done   = studio_agent_on_turn_done,
        .on_error       = studio_agent_on_error,
        .on_status      = studio_agent_on_status,
        .on_tool_stream = studio_agent_on_tool_stream,
        .ud             = st,
    };
    return ig_agent_create(ctx, &desc);
}

static void studio_send_ai_prompt_internal(studio_wb_t *st, const char *prompt_override,
                                           bool include_wb_ctx, bool is_auto_repair) {
    if (!st || !st->ctx || !st->agent) return;
    studio_cancel_step_timer(st);
    studio_stop_stream(st, NULL, IG_TONE_ACCENT, false);
    if (!is_auto_repair) st->auto_repair_attempts = 0u;

    ig_str_buf_t prompt_b, ep_b, mdl_b, ctx_b;
    ig_str_buf_init(&prompt_b, ig_alloc_default());
    ig_str_buf_init(&ep_b,     ig_alloc_default());
    ig_str_buf_init(&mdl_b,    ig_alloc_default());
    ig_str_buf_init(&ctx_b,    ig_alloc_default());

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

    const char *ep  = ig_str_buf_cstr(&ep_b);
    const char *mdl = ig_str_buf_cstr(&mdl_b);
    ig_agent_set_endpoint(st->ctx, st->agent, (ep && ep[0]) ? ep : "http://localhost:11434/v1/chat/completions");
    ig_agent_set_model(st->ctx, st->agent, (mdl && mdl[0]) ? mdl : "qwen2.5-coder:7b");

    if (include_wb_ctx && st->real_wb) {
        if (st->last_compile_err[0]) {
            char compact_err[480];
            studio_compact_compile_errors(st->last_compile_err, compact_err, sizeof(compact_err));
            ig_str_buf_append_cstr(&ctx_b, "Compiler error:\n");
            ig_str_buf_append_cstr(&ctx_b, compact_err);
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

    st->ai_turn_used_tools  = false;
    st->pending_tool_active = false;
    st->ai_status_step_idx  = STUDIO_STEP_NONE;
    st->ai_stream_step_idx  = STUDIO_STEP_NONE;
    (void)ig_agent_send(st->ctx, st->agent, ps, ctx_b.len > 0u ? ig_str_buf_cstr(&ctx_b) : NULL);

    ig_str_buf_free(&prompt_b);
    ig_str_buf_free(&ep_b);
    ig_str_buf_free(&mdl_b);
    ig_str_buf_free(&ctx_b);
}

static void studio_send_ai_prompt(studio_wb_t *st, const char *prompt_override, bool include_wb_ctx) {
    studio_send_ai_prompt_internal(st, prompt_override, include_wb_ctx, false);
}

#endif /* IGNI_FLAGSHIP_SITE_STUDIO_TOOLS_H */
