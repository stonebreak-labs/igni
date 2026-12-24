#ifndef IGNI_FLAGSHIP_SITE_STUDIO_TOOLS_H
#define IGNI_FLAGSHIP_SITE_STUDIO_TOOLS_H

/* ==================== Pure-C11 ig_agent_t Workbench Tools & Raw HTTP Bridge ==================== */

#if STUDIO_HAS_LOCAL_AI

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
        if (!final_code) {
            (void)ig_agent_pop_step(ctx, agent, tidx, sidx);
            if (st->compile_step_idx == sidx) st->compile_step_idx = STUDIO_STEP_NONE;
            return ig_agent_add_step(ctx, agent, tidx, state, label, metric, NULL, NULL);
        }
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
        bool has_src = (numbered.len > 0u);
        (void)ig_agent_add_step(ctx, agent, tidx, IG_AGENT_STEP_DONE, "Read studio.c", metric,
                                has_src ? "studio.c" : NULL,
                                has_src ? ig_str_buf_cstr(&numbered) : NULL);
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
#if STUDIO_HAS_DEMOS
    if (!cur || !cur[0]) cur = k_studio_build_clean;
#else
    if (!cur) cur = "";
#endif
    uint32_t matches = 0u;
    studio_patch_status_t pst = (has_s && has_r)
        ? studio_apply_patch(cur, ig_str_buf_cstr(&search_b),
                             ig_str_buf_cstr(&replace_b), &patched, &matches)
        : STUDIO_PATCH_MISS;

    if (pst == STUDIO_PATCH_NOOP) {
        (void)studio_tool_take_code_step(ctx, agent, st, tidx, IG_AGENT_STEP_WARN,
                                         "Patch studio.c \xC2\xB7 no-op (unchanged)", "no-op", NULL);
        ig_agent_tool_finish(
            ctx, agent, call_id,
            "{\"ok\":false,\"compile_ms\":0,\"error\":\"no-op patch: replace is identical to search; change the broken line or call write_studio_code({ code })\",\"audit_issues\":0,\"first_issue\":\"\"}");
    } else if (pst == STUDIO_PATCH_MISS) {
        uint32_t cur_lines = studio_count_lines(cur);
        (void)studio_tool_take_code_step(ctx, agent, st, tidx, IG_AGENT_STEP_WARN,
                                         "Patch studio.c \xC2\xB7 search not found", "miss", NULL);
        char miss_json[320];
        snprintf(miss_json, sizeof(miss_json),
                 "{\"ok\":false,\"compile_ms\":0,\"error\":\"search string not found in current studio.c (%u lines); call read_studio_code() or use write_studio_code({ code }) to replace the file cleanly if patching keeps missing\",\"audit_issues\":0,\"first_issue\":\"\"}",
                 (unsigned)cur_lines);
        ig_agent_tool_finish(ctx, agent, call_id, miss_json);
    } else if (pst == STUDIO_PATCH_AMBIGUOUS) {
        (void)studio_tool_take_code_step(ctx, agent, st, tidx, IG_AGENT_STEP_WARN,
                                         "Patch studio.c \xC2\xB7 ambiguous match", "ambiguous", NULL);
        char amb_json[256];
        snprintf(amb_json, sizeof(amb_json),
                 "{\"ok\":false,\"compile_ms\":0,\"error\":\"ambiguous patch: search matched %u places in studio.c; include 1-2 surrounding lines to make search unique or call write_studio_code({ code })\",\"audit_issues\":0,\"first_issue\":\"\"}",
                 (unsigned)matches);
        ig_agent_tool_finish(ctx, agent, call_id, amb_json);
    } else {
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
    bool valid = true;
    if (site_str_icontains(bs, "xs"))        bp = IG_WB_BP_XS;
    else if (site_str_icontains(bs, "sm"))   bp = IG_WB_BP_SM;
    else if (site_str_icontains(bs, "md"))   bp = IG_WB_BP_MD;
    else if (site_str_icontains(bs, "lg"))   bp = IG_WB_BP_LG;
    else if (site_str_icontains(bs, "full")) bp = IG_WB_BP_FULL;
    else valid = false;

    if (!valid) {
        ig_str_buf_set_cstr(&res_json, "{\"ok\":false,\"error\":\"invalid breakpoint; use full, xs, sm, md, or lg\"}");
    } else {
        const char *bp_cmd = NULL, *bp_slug = NULL, *bp_dim = NULL;
        uint32_t bp_w = 1280u, bp_h = 720u;
        studio_bp_cli_cmd(bp, &bp_cmd, &bp_slug, &bp_dim, &bp_w, &bp_h);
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
        char head[160];
        snprintf(head, sizeof(head),
                 "{\"ok\":true,\"breakpoint\":\"%s\",\"width\":%u,\"height\":%u,\"audit_issues\":%u,\"first_issue\":",
                 bp_slug, (unsigned)bp_w, (unsigned)bp_h, (unsigned)st->last_audit_issues);
        ig_str_buf_set_cstr(&res_json, head);
        (void)ig_agent_json_append_escaped(&res_json, st->last_audit_err);
        studio_append_audit_issues_json(&res_json, &aud);
        ig_str_buf_append_cstr(&res_json, "}");
        char met[32];
        if (st->last_audit_issues > 0u) {
            snprintf(met, sizeof(met), "%u %s", (unsigned)st->last_audit_issues,
                     st->last_audit_issues == 1u ? "issue" : "issues");
        } else {
            snprintf(met, sizeof(met), "%s", bp_dim);
        }
        if (tidx != STUDIO_STEP_NONE) {
            (void)ig_agent_add_step(ctx, agent, tidx,
                                    st->last_audit_issues == 0u ? IG_AGENT_STEP_DONE : IG_AGENT_STEP_WARN,
                                    bp_cmd, met, "json", ig_str_buf_cstr(&res_json));
        }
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
    ig_str_buf_t res_json;
    ig_str_buf_init(&res_json, ig_alloc_default());
    studio_wb_json(st->real_wb, false, true, &res_json);
    if (tidx != STUDIO_STEP_NONE) {
        char met[24];
        snprintf(met, sizeof(met), "%u open", (unsigned)open_n);
        (void)ig_agent_add_step(ctx, agent, tidx, IG_AGENT_STEP_DONE,
                                "igni ctl comments --open", met, "json", ig_str_buf_cstr(&res_json));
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

    char step_lbl[64], jbuf[256];
    snprintf(step_lbl, sizeof(step_lbl), "igni ctl comment-resolve %d", (int)pid);
    if (!st->last_compile_ok || st->current_src.len == 0u) {
        st->wb_open_pins = ig_wb_comment_open_count(st->real_wb);
        snprintf(jbuf, sizeof(jbuf),
                 "{\"ok\":false,\"id\":%d,\"open_pins\":%u,\"error\":\"cannot resolve pin while studio.c has a build error; fix and compile studio.c first\"}",
                 (int)pid, (unsigned)st->wb_open_pins);
        if (tidx != STUDIO_STEP_NONE) {
            (void)ig_agent_add_step(ctx, agent, tidx, IG_AGENT_STEP_WARN,
                                    step_lbl, "blocked", "json", jbuf);
        }
        ig_str_buf_free(&rep_b);
        studio_sync_context_and_mobile(st);
        ig_agent_tool_finish(ctx, agent, call_id, jbuf);
        return;
    }

    bool ok = (has_id && pid > 0) ? ig_wb_resolve_comment(st->real_wb, (uint32_t)pid, reply) : false;
    st->wb_open_pins = ig_wb_comment_open_count(st->real_wb);

    snprintf(jbuf, sizeof(jbuf), "{\"ok\":%s,\"id\":%d,\"open_pins\":%u}",
             ok ? "true" : "false", (int)pid, (unsigned)st->wb_open_pins);
    if (tidx != STUDIO_STEP_NONE) {
        (void)ig_agent_add_step(ctx, agent, tidx,
                                ok ? IG_AGENT_STEP_DONE : IG_AGENT_STEP_WARN,
                                step_lbl, ok ? "resolved" : "miss", "json", jbuf);
    }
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
    ig_str_buf_t res_json;
    ig_str_buf_init(&res_json, ig_alloc_default());
    studio_wb_json(st->real_wb, true, false, &res_json);
    char step_lbl[64];
    const char *met = "A/B";
    if (has_opt && opt >= 0) {
        snprintf(step_lbl, sizeof(step_lbl), "igni ctl ab-select 0 %d", (int)opt);
        if (opt == 0)      met = "Original";
        else if (opt == 1) met = "Option A";
        else if (opt == 2) met = "Option B";
    } else {
        snprintf(step_lbl, sizeof(step_lbl), "igni ctl ab");
    }
    if (tidx != STUDIO_STEP_NONE) {
        (void)ig_agent_add_step(ctx, agent, tidx, IG_AGENT_STEP_DONE,
                                step_lbl, met, "json", ig_str_buf_cstr(&res_json));
    }
    studio_sync_context_and_mobile(st);
    ig_agent_tool_finish(ctx, agent, call_id, ig_str_buf_cstr(&res_json));
    ig_str_buf_free(&res_json);
}

static void studio_tool_set_theme_fn(ig_ctx_t *ctx, ig_agent_t *agent,
                                     const char *call_id, const char *args_json, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || !ctx || !agent || !st->real_wb) return;
    uint32_t tidx = studio_tool_begin_step(st, false);

    ig_str_buf_t th_b, res_json;
    ig_str_buf_init(&th_b,     ig_alloc_default());
    ig_str_buf_init(&res_json, ig_alloc_default());
    (void)ig_agent_json_get_str(args_json, "theme", &th_b);
    const char *ts = ig_str_buf_cstr(&th_b);
    bool want_dark  = site_str_icontains(ts, "dark");
    bool want_light = site_str_icontains(ts, "light");
    bool valid      = (want_dark != want_light);

    if (!valid) {
        ig_str_buf_set_cstr(&res_json, "{\"ok\":false,\"error\":\"invalid theme; use dark or light\"}");
    } else {
        bool is_dark = want_dark;
        ig_wb_set_dark(st->real_wb, is_dark);
        ig_wb_audit_summary_t aud;
        memset(&aud, 0, sizeof(aud));
        st->last_audit_issues = ig_wb_run_stage_audit(st->real_wb, &aud) ? aud.total_issues : 0u;
        if (st->last_audit_issues > 0u) {
            snprintf(st->last_audit_err, sizeof(st->last_audit_err), "%s",
                     aud.first_issue[0] ? aud.first_issue : "Stage WCAG audit reported issues.");
        } else {
            st->last_audit_err[0] = '\0';
        }
        char head[128];
        snprintf(head, sizeof(head),
                 "{\"ok\":true,\"theme\":\"%s\",\"audit_issues\":%u",
                 is_dark ? "dark" : "light", (unsigned)st->last_audit_issues);
        ig_str_buf_set_cstr(&res_json, head);
        studio_append_audit_issues_json(&res_json, &aud);
        ig_str_buf_append_cstr(&res_json, ",\"first_issue\":");
        (void)ig_agent_json_append_escaped(&res_json, st->last_audit_err);
        ig_str_buf_append_cstr(&res_json, "}");

        char met[32];
        if (st->last_audit_issues > 0u) {
            snprintf(met, sizeof(met), "%u %s", (unsigned)st->last_audit_issues,
                     st->last_audit_issues == 1u ? "issue" : "issues");
        } else {
            snprintf(met, sizeof(met), "%s", is_dark ? "Dark" : "Light");
        }
        if (tidx != STUDIO_STEP_NONE) {
            (void)ig_agent_add_step(ctx, agent, tidx,
                                    st->last_audit_issues == 0u ? IG_AGENT_STEP_DONE : IG_AGENT_STEP_WARN,
                                    is_dark ? "igni ctl theme dark" : "igni ctl theme light",
                                    met, "json", ig_str_buf_cstr(&res_json));
        }
    }
    ig_str_buf_free(&th_b);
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

    uint32_t tidx = studio_active_turn_idx(st);
    if (st->ai_status_step_idx == STUDIO_STEP_NONE && st->ai_stream_step_idx == STUDIO_STEP_NONE &&
        tidx != STUDIO_STEP_NONE) {
        st->ai_status_step_idx = ig_agent_add_step(
            ctx, agent, tidx, IG_AGENT_STEP_ACTIVE,
            st->ai_turn_used_tools ? "Streaming next step..." : "Streaming from local model...",
            "SSE", NULL, NULL);
    }
    if (!st->ai_turn_used_tools && tidx != STUDIO_STEP_NONE && st->ai_status_step_idx != STUDIO_STEP_NONE) {
        st->compile_turn_idx = tidx;
        st->compile_step_idx = st->ai_status_step_idx;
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
    if (tidx == STUDIO_STEP_NONE || st->ai_stream_step_idx != STUDIO_STEP_NONE) return;
    if (!ig_sig_get_bool(ctx, ig_agent_busy_sig(agent))) return;
    if (st->ai_status_step_idx != STUDIO_STEP_NONE) {
        ig_agent_update_step(ctx, agent, tidx, st->ai_status_step_idx,
                             IG_AGENT_STEP_ACTIVE, status, NULL);
    } else {
        st->ai_status_step_idx = ig_agent_add_step(
            ctx, agent, tidx, IG_AGENT_STEP_ACTIVE, status, "SSE", NULL, NULL);
    }
}

static const char *studio_tool_stream_label(const char *tool_name) {
    static const char *const k_map[8][2] = {
        { "write_studio_code",        "Writing studio.c..." },
        { "patch_studio_code",        "Patching studio.c..." },
        { "read_studio_code",         "Reading studio.c..." },
        { "workbench_set_breakpoint", "igni ctl resize..." },
        { "workbench_get_pins",       "igni ctl comments --open..." },
        { "workbench_resolve_pin",    "igni ctl comment-resolve..." },
        { "workbench_open_ab",        "igni ctl ab..." },
        { "workbench_set_theme",      "igni ctl theme..." },
    };
    if (tool_name && tool_name[0]) {
        for (uint32_t i = 0u; i < 8u; i++) {
            if (strcmp(tool_name, k_map[i][0]) == 0) return k_map[i][1];
        }
    }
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
        if (st->ai_status_step_idx != STUDIO_STEP_NONE) {
            (void)ig_agent_pop_step(ctx, agent, turn_idx, st->ai_status_step_idx);
            if (st->compile_step_idx == st->ai_status_step_idx) st->compile_step_idx = STUDIO_STEP_NONE;
            st->ai_status_step_idx = STUDIO_STEP_NONE;
        }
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
    const ig_agent_tool_t tools[8] = {
        {
            .name        = "read_studio_code",
            .description = "Read live studio.c with line numbers.",
            .params_json = "{\"type\":\"object\",\"properties\":{},\"required\":[]}",
            .execute     = studio_tool_read_code_fn,
            .ud          = st,
        },
        {
            .name        = "patch_studio_code",
            .description = "Replace one unique exact snippet in studio.c (no 'N: ' line numbers), compile, and audit.",
            .params_json = "{\"type\":\"object\",\"properties\":{\"search\":{\"type\":\"string\"},\"replace\":{\"type\":\"string\"}},\"required\":[\"search\",\"replace\"]}",
            .execute     = studio_tool_patch_code_fn,
            .ud          = st,
        },
        {
            .name        = "write_studio_code",
            .description = "Write complete pure-C11 studio.c defining void on_mount(...), compile, and audit.",
            .params_json = "{\"type\":\"object\",\"properties\":{\"code\":{\"type\":\"string\"}},\"required\":[\"code\"]}",
            .execute     = studio_tool_write_code_fn,
            .ud          = st,
        },
        {
            .name        = "workbench_set_breakpoint",
            .description = "Set Workbench viewport breakpoint and run stage audit.",
            .params_json = "{\"type\":\"object\",\"properties\":{\"breakpoint\":{\"type\":\"string\",\"enum\":[\"full\",\"xs\",\"sm\",\"md\",\"lg\"]}},\"required\":[\"breakpoint\"]}",
            .execute     = studio_tool_set_bp_fn,
            .ud          = st,
        },
        {
            .name        = "workbench_get_pins",
            .description = "Read open Workbench review pins as JSON.",
            .params_json = "{\"type\":\"object\",\"properties\":{},\"required\":[]}",
            .execute     = studio_tool_get_pins_fn,
            .ud          = st,
        },
        {
            .name        = "workbench_resolve_pin",
            .description = "Resolve an open review pin by ID with a short reply.",
            .params_json = "{\"type\":\"object\",\"properties\":{\"id\":{\"type\":\"integer\"},\"reply\":{\"type\":\"string\"}},\"required\":[\"id\"]}",
            .execute     = studio_tool_resolve_pin_fn,
            .ud          = st,
        },
        {
            .name        = "workbench_open_ab",
            .description = "Open Workbench A/B Review and optionally select option 0..2.",
            .params_json = "{\"type\":\"object\",\"properties\":{\"option\":{\"type\":\"integer\"}},\"required\":[]}",
            .execute     = studio_tool_open_ab_fn,
            .ud          = st,
        },
        {
            .name        = "workbench_set_theme",
            .description = "Switch Workbench theme to dark or light and run stage WCAG audit.",
            .params_json = "{\"type\":\"object\",\"properties\":{\"theme\":{\"type\":\"string\",\"enum\":[\"dark\",\"light\"]}},\"required\":[\"theme\"]}",
            .execute     = studio_tool_set_theme_fn,
            .ud          = st,
        },
    };
    const ig_agent_desc_t desc = {
        .system_prompt     = k_studio_ai_system_prompt,
        .endpoint          = "http://localhost:11434/v1/chat/completions",
        .model             = "qwen2.5-coder:14b",
        .temperature       = 0.0f,
        .has_temperature   = true,
        .max_steps         = 6u,
        .max_history_bytes = 3200u, /* trimmed prompt+8 tools ~1.7k tok; 3.2KB (~800 tok) fits 4k ctx & boosts 16k multi-turn memory */
        .tools             = tools,
        .tool_count        = 8u,
        .send_request      = studio_agent_send_http,
        .cancel_request    = studio_agent_cancel_http,
        .on_turn_done      = studio_agent_on_turn_done,
        .on_error          = studio_agent_on_error,
        .on_status         = studio_agent_on_status,
        .on_tool_stream    = studio_agent_on_tool_stream,
        .ud                = st,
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
    ig_agent_set_model(st->ctx, st->agent, (mdl && mdl[0]) ? mdl : "qwen2.5-coder:14b");

    if (include_wb_ctx && st->real_wb) {
        if (st->last_compile_err[0]) {
            char compact_err[1536];
            studio_format_compile_error(st->last_compile_err, ig_str_buf_cstr(&st->current_src),
                                        compact_err, sizeof(compact_err));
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

#else /* !STUDIO_HAS_LOCAL_AI (Guided Demos chunk: 0 bytes of Local AI prompt/tool/SSE code!) */

static ig_agent_t *studio_create_agent(ig_ctx_t *ctx, studio_wb_t *st) {
    (void)st;
    const ig_agent_desc_t desc = { 0 };
    return ig_agent_create(ctx, &desc);
}

#endif /* STUDIO_HAS_LOCAL_AI */

#endif /* IGNI_FLAGSHIP_SITE_STUDIO_TOOLS_H */
