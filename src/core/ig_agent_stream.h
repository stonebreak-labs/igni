#ifndef IGNI_AGENT_STREAM_H
#define IGNI_AGENT_STREAM_H

/* ==================== OpenAI-Compatible Request Builder ==================== */

#define AG_COMPACT_THRESHOLD 256u

static const char k_ag_compact_placeholder[] =
    "{\"omitted\":\"earlier tool payload omitted; re-read current state if needed\"}";

static size_t ag_json_escaped_len(const char *s, size_t len) {
    size_t n = 2u;
    if (!s) return n;
    for (size_t i = 0u; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '"' || c == '\\' || c == '\b' || c == '\f' ||
            c == '\n' || c == '\r' || c == '\t') {
            n += 2u;
        } else if (c < 0x20u) {
            n += 6u;
        } else {
            n += 1u;
        }
    }
    return n;
}

static size_t ag_msg_serialized_bytes(const ag_msg_t *m, bool compact) {
    const char *role = m->role ? m->role : "user";
    size_t sz = 24u + strlen(role);
    if (!m->has_content) {
        sz += 4u;
    } else if (compact && strcmp(role, "tool") == 0 && m->content.len > AG_COMPACT_THRESHOLD) {
        sz += ag_json_escaped_len(k_ag_compact_placeholder, sizeof(k_ag_compact_placeholder) - 1u);
    } else {
        sz += ag_json_escaped_len(m->content.data, m->content.len);
    }
    if (m->tool_call_id.len > 0u) {
        sz += 16u + ag_json_escaped_len(m->tool_call_id.data, m->tool_call_id.len);
    }
    if (m->tool_call_count > 0u) {
        sz += 16u;
        for (uint32_t k = 0u; k < m->tool_call_count; k++) {
            const ag_tc_t *tc = &m->tool_calls[k];
            sz += 56u + ag_json_escaped_len(tc->id.data, tc->id.len)
                      + ag_json_escaped_len(tc->name.data, tc->name.len);
            if (compact && tc->arguments.len > AG_COMPACT_THRESHOLD) {
                sz += ag_json_escaped_len(k_ag_compact_placeholder, sizeof(k_ag_compact_placeholder) - 1u);
            } else {
                sz += ag_json_escaped_len(tc->arguments.data, tc->arguments.len);
            }
        }
    }
    return sz;
}

static void ag_append_msg_json(ig_str_buf_t *b, const ag_msg_t *m, bool compact) {
    const char *role = m->role ? m->role : "user";
    ig_str_buf_append_cstr(b, "{\"role\":");
    ig_agent_json_append_escaped(b, role);
    ig_str_buf_append_cstr(b, ",\"content\":");
    if (!m->has_content) {
        ig_str_buf_append_cstr(b, "null");
    } else if (compact && strcmp(role, "tool") == 0 && m->content.len > AG_COMPACT_THRESHOLD) {
        ig_agent_json_append_escaped(b, k_ag_compact_placeholder);
    } else {
        ig_agent_json_append_escaped(b, ig_str_buf_cstr(&m->content));
    }
    if (m->tool_call_id.len > 0u) {
        ig_str_buf_append_cstr(b, ",\"tool_call_id\":");
        ig_agent_json_append_escaped(b, ig_str_buf_cstr(&m->tool_call_id));
    }
    if (m->tool_call_count > 0u) {
        ig_str_buf_append_cstr(b, ",\"tool_calls\":[");
        for (uint32_t k = 0u; k < m->tool_call_count; k++) {
            const ag_tc_t *tc = &m->tool_calls[k];
            if (k > 0u) ig_str_buf_append_cstr(b, ",");
            ig_str_buf_append_cstr(b, "{\"id\":");
            ig_agent_json_append_escaped(b, ig_str_buf_cstr(&tc->id));
            ig_str_buf_append_cstr(b, ",\"type\":\"function\",\"function\":{\"name\":");
            ig_agent_json_append_escaped(b, ig_str_buf_cstr(&tc->name));
            ig_str_buf_append_cstr(b, ",\"arguments\":");
            if (compact && tc->arguments.len > AG_COMPACT_THRESHOLD) {
                ig_agent_json_append_escaped(b, k_ag_compact_placeholder);
            } else {
                ig_agent_json_append_escaped(b, ig_str_buf_cstr(&tc->arguments));
            }
            ig_str_buf_append_cstr(b, "}}");
        }
        ig_str_buf_append_cstr(b, "]");
    }
    ig_str_buf_append_cstr(b, "}");
}

static void ag_build_request_json(ig_agent_t *ag) {
    ig_str_buf_t *b = &ag->req_body_buf;
    ig_str_buf_clear(b);
    ig_str_buf_append_cstr(b, "{\"model\":");
    ig_agent_json_append_escaped(b, ig_str_buf_cstr(&ag->model));
    ig_str_buf_append_cstr(b, ",\"messages\":[");

    bool has_sys = (ag->msg_count > 0u && ag->msgs[0].role &&
                    strcmp(ag->msgs[0].role, "system") == 0);
    uint32_t hist_start   = has_sys ? 1u : 0u;
    uint32_t active_start = ag->turn_msg_start;
    if (active_start < hist_start)    active_start = hist_start;
    if (active_start > ag->msg_count) active_start = ag->msg_count;

    uint32_t latest_step_start = active_start;
    for (uint32_t i = ag->msg_count; i > active_start + 1u; i--) {
        uint32_t idx = i - 1u;
        if (ag->msgs[idx].role && strcmp(ag->msgs[idx].role, "assistant") == 0) {
            latest_step_start = idx;
            break;
        }
    }

    uint32_t emit_start       = hist_start;
    bool     compact_old      = false;
    bool     compact_same_old = false;
    if (ag->max_history_bytes != 0xFFFFFFFFu &&
        (active_start > hist_start || latest_step_start > active_start + 1u)) {
        size_t total_raw = 0u;
        for (uint32_t i = hist_start; i < ag->msg_count; i++) {
            total_raw += ag_msg_serialized_bytes(&ag->msgs[i], false);
        }
        if (total_raw > (size_t)ag->max_history_bytes) {
            compact_old = true;
            size_t total_comp = 0u;
            for (uint32_t i = hist_start; i < ag->msg_count; i++) {
                total_comp += ag_msg_serialized_bytes(&ag->msgs[i], i < active_start);
            }
            if (total_comp > (size_t)ag->max_history_bytes &&
                latest_step_start > active_start + 1u) {
                compact_same_old = true;
                total_comp = 0u;
                for (uint32_t i = hist_start; i < ag->msg_count; i++) {
                    bool should_compact = (i < active_start) ||
                                          (i > active_start && i < latest_step_start);
                    total_comp += ag_msg_serialized_bytes(&ag->msgs[i], should_compact);
                }
            }
            while (total_comp > (size_t)ag->max_history_bytes && emit_start < active_start) {
                uint32_t next_u = emit_start + 1u;
                while (next_u < active_start) {
                    if (ag->msgs[next_u].role && strcmp(ag->msgs[next_u].role, "user") == 0) break;
                    next_u++;
                }
                for (uint32_t i = emit_start; i < next_u; i++) {
                    size_t msz = ag_msg_serialized_bytes(&ag->msgs[i], true);
                    total_comp = (total_comp > msz) ? (total_comp - msz) : 0u;
                }
                emit_start = next_u;
            }
        }
    }

    bool emitted_any = false;
    if (has_sys) {
        ag_append_msg_json(b, &ag->msgs[0], false);
        emitted_any = true;
    }
    for (uint32_t i = emit_start; i < ag->msg_count; i++) {
        if (emitted_any) ig_str_buf_append_cstr(b, ",");
        bool should_compact = (compact_old && i < active_start) ||
                              (compact_same_old && i > active_start && i < latest_step_start);
        ag_append_msg_json(b, &ag->msgs[i], should_compact);
        emitted_any = true;
    }
    char tail[64];
    snprintf(tail, sizeof(tail), "],\"temperature\":%.3f,\"stream\":true", (double)ag->temperature);
    ig_str_buf_append_cstr(b, tail);
    if (ag->tool_count > 0u) {
        ig_str_buf_append_cstr(b, ",\"tools\":[");
        for (uint32_t i = 0u; i < ag->tool_count; i++) {
            if (i > 0u) ig_str_buf_append_cstr(b, ",");
            ig_str_buf_append_cstr(b, "{\"type\":\"function\",\"function\":{\"name\":");
            ig_agent_json_append_escaped(b, ig_str_buf_cstr(&ag->tools[i].name));
            ig_str_buf_append_cstr(b, ",\"description\":");
            ig_agent_json_append_escaped(b, ig_str_buf_cstr(&ag->tools[i].description));
            ig_str_buf_append_cstr(b, ",\"parameters\":");
            ig_str_buf_append_cstr(b, ig_str_buf_cstr(&ag->tools[i].params_json));
            ig_str_buf_append_cstr(b, "}}");
        }
        ig_str_buf_append_cstr(b, "]");
    }
    ig_str_buf_append_cstr(b, "}");
}

static void ag_start_step_request(ig_ctx_t *ctx, ig_agent_t *ag) {
    ag->active_token++;
    ag->step_msg_start  = ag->msg_count;
    ag->stream_start_ms = ig_now_ms_f64(ctx);
    ag->delta_count     = 0u;
    ag_reset_step_buffers(ag);
    ag_build_request_json(ag);

    if (ag->send_request) {
        ag->send_request(ctx, ag, ag->active_token,
                         ig_str_buf_cstr(&ag->endpoint),
                         ig_str_buf_cstr(&ag->model),
                         ig_str_buf_cstr(&ag->req_body_buf),
                         ag->req_body_buf.len, ag->ud);
    }
}

bool ig_agent_send(ig_ctx_t *ctx, ig_agent_t *agent,
                   const char *user_prompt, const char *extra_context) {
    if (!ctx || !agent || agent->disposed || !user_prompt || !user_prompt[0]) return false;
    if (agent->in_flight) ig_agent_cancel(ctx, agent);

    if (agent->msg_count == 0u && agent->system_prompt.len > 0u) {
        (void)ag_msg_push(agent, "system", ig_str_buf_cstr(&agent->system_prompt), true);
    }
    agent->turn_msg_start = agent->msg_count;

    ig_str_buf_t full_prompt;
    ig_str_buf_init(&full_prompt, agent->alloc);
    ig_str_buf_set_cstr(&full_prompt, user_prompt);
    if (extra_context && extra_context[0]) {
        ig_str_buf_append_cstr(&full_prompt, "\n\n");
        ig_str_buf_append_cstr(&full_prompt, extra_context);
    }
    (void)ag_msg_push(agent, "user", ig_str_buf_cstr(&full_prompt), true);
    ig_str_buf_free(&full_prompt);

    (void)ig_agent_append_turn(ctx, agent, IG_AGENT_USER, user_prompt);
    agent->active_turn_idx = ig_agent_append_turn(ctx, agent, IG_AGENT_ASSISTANT, "");
    agent->in_flight       = true;
    agent->waiting_tool    = false;
    agent->turn_used_tools = false;
    agent->step_idx        = 0u;
    ig_str_buf_clear(&agent->turn_clean_prose);
    ag_tc_list_free(agent->alloc, &agent->pending_tools, &agent->pending_tool_count, NULL);
    agent->pending_tool_idx = 0u;

    IG_BATCH(ctx) {
        ig_sig_set_bool(ctx, agent->busy_sig, true);
        ig_sig_set_str(ctx, agent->tok_rate_sig, "");
        ag_set_status(ctx, agent, "Streaming...");
    }
    ag_start_step_request(ctx, agent);
    return true;
}

void ig_agent_cancel(ig_ctx_t *ctx, ig_agent_t *agent) {
    if (!ctx || !agent || agent->disposed) return;
    uint64_t old_tok = agent->active_token;
    agent->active_token++;
    bool was_in_flight = agent->in_flight;
    agent->in_flight    = false;
    agent->waiting_tool = false;
    ag_tc_list_free(agent->alloc, &agent->pending_tools, &agent->pending_tool_count, NULL);
    agent->pending_tool_idx = 0u;

    if (was_in_flight) {
        if (agent->step_idx == 0u && agent->msg_count == agent->turn_msg_start + 1u) {
            ag_msgs_truncate(agent, agent->turn_msg_start);
        } else if (agent->msg_count > agent->step_msg_start) {
            ag_msgs_truncate(agent, agent->step_msg_start);
        }
        IG_BATCH(ctx) {
            ig_sig_set_bool(ctx, agent->busy_sig, false);
            ag_set_status(ctx, agent, "Cancelled");
        }
        if (agent->cancel_request) {
            agent->cancel_request(ctx, agent, old_tok, agent->ud);
        }
    }
}

/* ==================== Streaming SSE / NDJSON / Tool Assembly ==================== */

static void ag_emit_live_prose(ig_ctx_t *ctx, ig_agent_t *ag, const char *s, size_t len) {
    if (len == 0u) return;
    for (size_t i = 0u; i < len; i++) {
        char c = s[i];
        if (c == '\n') {
            size_t n = ag->live_prose.len;
            if (n >= 2u && ag->live_prose.data[n - 1u] == '\n' &&
                ag->live_prose.data[n - 2u] == '\n') {
                continue;
            }
        }
        ig_str_buf_append(&ag->live_prose, &c, 1u);
    }
    if (ag->turn_clean_prose.len > 0u) {
        ig_str_buf_t combined;
        ig_str_buf_init(&combined, ag->alloc);
        ig_str_buf_append(&combined, ig_str_buf_cstr(&ag->turn_clean_prose), ag->turn_clean_prose.len);
        ig_str_buf_append_cstr(&combined, "\n\n");
        ig_str_buf_append(&combined, ig_str_buf_cstr(&ag->live_prose), ag->live_prose.len);
        ag_sync_active_turn_text(ctx, ag, ig_str_buf_cstr(&combined));
        ig_str_buf_free(&combined);
    } else {
        ag_sync_active_turn_text(ctx, ag, ig_str_buf_cstr(&ag->live_prose));
    }
}

static void ag_update_tok_rate(ig_ctx_t *ctx, ig_agent_t *ag) {
    ag->delta_count++;
    double now_ms = ig_now_ms_f64(ctx);
    if (now_ms <= ag->stream_start_ms) return;
    double secs = (now_ms - ag->stream_start_ms) / 1000.0;
    if (secs < 0.05) return;
    size_t total_bytes = ag->step_content.len;
    for (uint32_t i = 0u; i < ag->stream_tc_count; i++) {
        total_bytes += ag->stream_tcs[i].name.len + ag->stream_tcs[i].arguments.len;
    }
    double est_toks = (double)total_bytes / 4.0;
    if (est_toks < (double)ag->delta_count) est_toks = (double)ag->delta_count;
    char pill[48];
    snprintf(pill, sizeof(pill), "%.0f tok/s", est_toks / secs);
    ig_sig_set_str(ctx, ag->tok_rate_sig, pill);
}

static bool ag_extract_partial_inline_tool(const ig_agent_t *ag, const char *s, size_t len,
                                           size_t start_off, ig_str_buf_t *out_name,
                                           const char **out_arg_key, ig_str_buf_t *out_val,
                                           size_t *out_arg_bytes, size_t *out_obj_start) {
    if (out_name) ig_str_buf_clear(out_name);
    if (out_arg_key) *out_arg_key = "";
    if (out_val) ig_str_buf_clear(out_val);
    if (out_arg_bytes) *out_arg_bytes = 0u;
    if (!ag || !s || start_off >= len) return false;

    size_t p = ag_skip_ws(s, len, start_off);
    if (p < len && s[p] == '<') {
        static const char *const k_o[2] = { "<tool_call>", "<|tool_call|>" };
        for (uint32_t ti = 0u; ti < 2u; ti++) {
            size_t ol = strlen(k_o[ti]);
            if (p + ol <= len && ag_ieq_n(s + p, k_o[ti], ol)) {
                p = ag_skip_ws(s, len, p + ol);
                break;
            }
        }
    } else if (p + 3u <= len && s[p] == '`' && s[p + 1u] == '`' && s[p + 2u] == '`') {
        size_t q = p + 3u;
        while (q < len && (isalnum((unsigned char)s[q]) || s[q] == '_' || s[q] == '-')) q++;
        size_t ll = q - (p + 3u);
        if (!((ll == 4u && ag_ieq_n(s + p + 3u, "json", 4u)) ||
              (ll == 9u && ag_ieq_n(s + p + 3u, "tool_call", 9u)))) {
            return false;
        }
        p = ag_skip_ws(s, len, q);
    }
    if (p < len && s[p] == '[') p = ag_skip_ws(s, len, p + 1u);
    if (p >= len || s[p] != '{') return false;

    size_t obj_start = p;
    size_t obj_end   = len;
    for (;;) {
        size_t chk = obj_start;
        if (!ag_skip_json_val(s, len, &chk, true, 0u)) { obj_end = len; break; }
        size_t nx = ag_skip_ws(s, len, chk);
        while (nx < len && (s[nx] == ',' || isspace((unsigned char)s[nx]))) nx++;
        for (uint32_t ti = 0u; ti < 2u && nx < len && s[nx] == '<'; ti++) {
            size_t gt = nx;
            while (gt < len && s[gt] != '>') gt++;
            if (gt < len) nx = ag_skip_ws(s, len, gt + 1u);
            else break;
        }
        if (nx < len && s[nx] == '{') { obj_start = nx; continue; }
        obj_end = chk;
        break;
    }
    if (out_obj_start) *out_obj_start = obj_start;

    ig_str_buf_t kbuf, tmp;
    ig_str_buf_init(&kbuf, ag->alloc);
    ig_str_buf_init(&tmp, ag->alloc);
    bool has_name = false;
    p = ag_skip_ws(s, obj_end, obj_start + 1u);
    while (p < obj_end && s[p] != '}') {
        if (s[p] != '"') break;
        bool kclosed = false;
        if (!ag_parse_partial_json_str(s, obj_end, &p, &kbuf, &kclosed) || !kclosed) break;
        p = ag_skip_ws(s, obj_end, p);
        if (p >= obj_end || s[p] != ':') break;
        p = ag_skip_ws(s, obj_end, p + 1u);
        if (p >= obj_end) break;

        const char *k = ig_str_buf_cstr(&kbuf);
        if (strcmp(k, "function") == 0 && s[p] == '{') {
            p = ag_skip_ws(s, obj_end, p + 1u);
            continue;
        }
        if (strcmp(k, "name") == 0 || strcmp(k, "tool") == 0) {
            if (s[p] != '"') break;
            bool nclosed = false;
            if (!ag_parse_partial_json_str(s, obj_end, &p, out_name, &nclosed) || !nclosed) break;
            has_name = true;
        } else if (strcmp(k, "arguments") == 0 || strcmp(k, "parameters") == 0) {
            size_t arg_s = p;
            if (s[p] == '{') {
                size_t ae = p;
                size_t alen = ag_skip_json_val(s, obj_end, &ae, true, 0u)
                            ? (ae - arg_s) : (obj_end - arg_s);
                if (out_arg_bytes) *out_arg_bytes = alen;
                (void)ag_extract_partial_arg(s + arg_s, alen, out_arg_key, out_val, ag->alloc);
                if (has_name || ae == p) break;
                p = ae;
            } else if (s[p] == '"') {
                bool aclosed = false;
                (void)ag_parse_partial_json_str(s, obj_end, &p, &tmp, &aclosed);
                if (out_arg_bytes) *out_arg_bytes = tmp.len;
                (void)ag_extract_partial_arg(tmp.data, tmp.len, out_arg_key, out_val, ag->alloc);
                if (has_name || !aclosed) break;
            } else {
                if (!ag_skip_json_val(s, obj_end, &p, true, 0u)) break;
            }
        } else {
            if (!ag_skip_json_val(s, obj_end, &p, true, 0u)) break;
        }
        p = ag_skip_ws(s, obj_end, p);
        if (p < obj_end && s[p] == ',') p = ag_skip_ws(s, obj_end, p + 1u);
    }
    ig_str_buf_free(&kbuf);
    ig_str_buf_free(&tmp);
    return has_name && out_name && out_name->len > 0u && ag_is_known_tool(ag, ig_str_buf_cstr(out_name));
}

static void ag_emit_inline_tool_stream(ig_ctx_t *ctx, ig_agent_t *ag, size_t limit_len) {
    if (!ag->on_tool_stream || limit_len <= ag->suppress_start) return;
    if (limit_len > ag->step_content.len) limit_len = ag->step_content.len;
    ig_str_buf_t tname, pval;
    ig_str_buf_init(&tname, ag->alloc);
    ig_str_buf_init(&pval, ag->alloc);
    const char *arg_key = "";
    size_t arg_bytes = 0u, obj_start = 0u;
    bool ok = ag_extract_partial_inline_tool(ag, ag->step_content.data, limit_len,
                                             ag->suppress_start, &tname, &arg_key, &pval,
                                             &arg_bytes, &obj_start);
    if (ok && (!ag->has_streamed_tool ||
               ag->last_stream_obj_start != obj_start ||
               ag->last_stream_arg_bytes != arg_bytes)) {
        ag->has_streamed_tool     = true;
        ag->last_stream_obj_start = obj_start;
        ag->last_stream_arg_bytes = arg_bytes;
        ag->on_tool_stream(ctx, ag, ig_str_buf_cstr(&tname), arg_key ? arg_key : "",
                           ig_str_buf_cstr(&pval), arg_bytes, ag->ud);
    }
    ig_str_buf_free(&tname);
    ig_str_buf_free(&pval);
}

static bool ag_mode_has_bounded_exit(ag_stream_mode_t mode) {
    return mode == AG_STREAM_SUPPRESS_TAG ||
           mode == AG_STREAM_SUPPRESS_FENCE ||
           mode == AG_STREAM_SUPPRESS_TOOL_TAG ||
           mode == AG_STREAM_SUPPRESS_TOOL_FENCE;
}

static void ag_enter_suppress(ig_ctx_t *ctx, ig_agent_t *ag, size_t env_start) {
    ig_str_buf_clear(&ag->probe_buf);
    ig_str_buf_clear(&ag->prose_hold);
    size_t olen = 0u;
    const char *env_s = (env_start < ag->step_content.len)
                      ? (ag->step_content.data + env_start) : NULL;
    size_t env_len = (env_start < ag->step_content.len)
                   ? (ag->step_content.len - env_start) : 0u;

    uint8_t ctrl_kind = env_s ? ag_match_ctrl_open(env_s, env_len, &olen) : 0u;
    if (ctrl_kind != 0u) {
        ag->stream_mode         = AG_STREAM_SUPPRESS_TAG;
        ag->suppress_tag_kind   = ctrl_kind;
        ag->suppress_start      = env_start;
        ag->suppress_body_start = env_start + olen;
        if (k_ag_ctrl_tags[ctrl_kind - 1u].is_think) {
            ag_set_status(ctx, ag, "Thinking...");
        }
        return;
    }

    uint8_t tc_kind = env_s ? ag_match_tc_tag_open(env_s, env_len, &olen) : 0u;
    if (tc_kind != 0u) {
        ag->stream_mode         = AG_STREAM_SUPPRESS_TOOL_TAG;
        ag->suppress_tag_kind   = tc_kind;
        ag->suppress_start      = env_start;
        ag->suppress_body_start = env_start + olen;
        ag_set_status(ctx, ag, "Preparing tool call...");
        return;
    }

    bool is_tool_fence = false, has_nl = false;
    size_t body_off = 0u;
    if (env_s && ag_classify_fence_open(env_s, env_len, &is_tool_fence, &body_off, &has_nl)) {
        ag->suppress_tag_kind     = 0u;
        ag->suppress_start        = env_start;
        ag->suppress_body_start   = env_start + body_off;
        ag->suppress_fence_has_nl = has_nl;
        if (is_tool_fence) {
            ag->stream_mode = AG_STREAM_SUPPRESS_TOOL_FENCE;
            ag_set_status(ctx, ag, "Preparing tool call...");
        } else {
            ag->stream_mode = AG_STREAM_SUPPRESS_FENCE;
            ag_set_status(ctx, ag, "Drafting code...");
        }
        return;
    }

    ag->stream_mode         = AG_STREAM_SUPPRESS;
    ag->suppress_tag_kind   = 0u;
    ag->suppress_start      = env_start;
    ag->suppress_body_start = env_start;
    ag_set_status(ctx, ag, "Preparing tool call...");
    ag_emit_inline_tool_stream(ctx, ag, ag->step_content.len);
}

static void ag_flush_prose_scan(ig_ctx_t *ctx, ig_agent_t *ag) {
    bool has_tools = (ag->tool_count > 0u);
    while (ag->prose_hold.len > 0u) {
        const char *d = ag->prose_hold.data;
        size_t n = ag->prose_hold.len;
        size_t idx = n;
        for (size_t i = 0u; i < n; i++) {
            char c = d[i];
            if (c == '<' || c == '`' || c == '{' || c == '[') { idx = i; break; }
        }
        if (idx == n) {
            ag_emit_live_prose(ctx, ag, d, n);
            ig_str_buf_clear(&ag->prose_hold);
            return;
        }
        if (idx > 0u) {
            ag_emit_live_prose(ctx, ag, d, idx);
            memmove(ag->prose_hold.data, ag->prose_hold.data + idx, n - idx);
            ag->prose_hold.len = n - idx;
            ag->prose_hold.data[ag->prose_hold.len] = '\0';
        }
        ag_env_match_t m = ag_match_stream_envelope(ag->prose_hold.data, ag->prose_hold.len, has_tools);
        if (m == AG_ENV_MATCH) {
            size_t env_start = (ag->step_content.len >= ag->prose_hold.len)
                             ? (ag->step_content.len - ag->prose_hold.len) : 0u;
            ag_enter_suppress(ctx, ag, env_start);
            return;
        }
        if (m == AG_ENV_PREFIX) return;
        ag_emit_live_prose(ctx, ag, ag->prose_hold.data, 1u);
        memmove(ag->prose_hold.data, ag->prose_hold.data + 1u, ag->prose_hold.len - 1u);
        ag->prose_hold.len--;
        ag->prose_hold.data[ag->prose_hold.len] = '\0';
    }
}

static void ag_handle_content_delta(ig_ctx_t *ctx, ig_agent_t *ag, const char *delta, size_t len) {
    if (!delta || len == 0u) return;
    size_t slice_off = ag->step_content.len;
    ig_str_buf_append(&ag->step_content, delta, len);
    ag_update_tok_rate(ctx, ag);

    for (;;) {
        if (ag->stream_mode == AG_STREAM_SUPPRESS) {
            ag_emit_inline_tool_stream(ctx, ag, ag->step_content.len);
            return;
        }
        if (ag->stream_mode == AG_STREAM_SUPPRESS_TAG) {
            size_t close_end = 0u;
            if (!ag_find_ctrl_close(ag->step_content.data, ag->step_content.len,
                                    ag->suppress_body_start, ag->suppress_tag_kind, &close_end)) {
                return;
            }
            ag->suppress_tag_kind = 0u;
            ag->stream_mode = (ag->live_prose.len == 0u) ? AG_STREAM_PROBE : AG_STREAM_PROSE;
            ag_set_status(ctx, ag, "Streaming...");
            slice_off = close_end;
            if (slice_off >= ag->step_content.len) return;
        } else if (ag->stream_mode == AG_STREAM_SUPPRESS_FENCE) {
            size_t close_end = 0u;
            if (!ag_find_fence_close(ag->step_content.data, ag->step_content.len,
                                     ag->suppress_body_start, ag->suppress_fence_has_nl,
                                     NULL, &close_end)) {
                return;
            }
            ag->stream_mode = (ag->live_prose.len == 0u) ? AG_STREAM_PROBE : AG_STREAM_PROSE;
            ag_set_status(ctx, ag, "Streaming...");
            slice_off = close_end;
            if (slice_off >= ag->step_content.len) return;
        } else if (ag->stream_mode == AG_STREAM_SUPPRESS_TOOL_TAG) {
            size_t close_start = 0u, close_end = 0u;
            bool closed = ag_find_tc_tag_close(ag->step_content.data, ag->step_content.len,
                                               ag->suppress_body_start, ag->suppress_tag_kind,
                                               &close_start, &close_end);
            ag_emit_inline_tool_stream(ctx, ag, closed ? close_start : ag->step_content.len);
            if (!closed) return;
            ag->suppress_tag_kind = 0u;
            ag->stream_mode = (ag->live_prose.len == 0u) ? AG_STREAM_PROBE : AG_STREAM_PROSE;
            ag_set_status(ctx, ag, "Streaming...");
            slice_off = close_end;
            if (slice_off >= ag->step_content.len) return;
        } else if (ag->stream_mode == AG_STREAM_SUPPRESS_TOOL_FENCE) {
            size_t close_start = 0u, close_end = 0u;
            bool closed = ag_find_fence_close(ag->step_content.data, ag->step_content.len,
                                              ag->suppress_body_start, ag->suppress_fence_has_nl,
                                              &close_start, &close_end);
            ag_emit_inline_tool_stream(ctx, ag, closed ? close_start : ag->step_content.len);
            if (!closed) return;
            ag->stream_mode = (ag->live_prose.len == 0u) ? AG_STREAM_PROBE : AG_STREAM_PROSE;
            ag_set_status(ctx, ag, "Streaming...");
            slice_off = close_end;
            if (slice_off >= ag->step_content.len) return;
        }

        const char *sp = ag->step_content.data + slice_off;
        size_t slen = ag->step_content.len - slice_off;
        if (slen == 0u) return;

        if (ag->stream_mode == AG_STREAM_PROBE) {
            ig_str_buf_append(&ag->probe_buf, sp, slen);
            size_t ts = ag_skip_ws(ag->probe_buf.data, ag->probe_buf.len, 0u);
            if (ts >= ag->probe_buf.len) return;
            ag_env_match_t m = ag_match_stream_envelope(ag->probe_buf.data + ts,
                                                        ag->probe_buf.len - ts, ag->tool_count > 0u);
            if (m == AG_ENV_MATCH) {
                size_t rem_after_ts = ag->probe_buf.len - ts;
                size_t env_start = (ag->step_content.len >= rem_after_ts)
                                 ? (ag->step_content.len - rem_after_ts) : 0u;
                ag_enter_suppress(ctx, ag, env_start);
                if (ag_mode_has_bounded_exit(ag->stream_mode)) continue;
                return;
            }
            if (m == AG_ENV_PREFIX) return;
            ag->stream_mode = AG_STREAM_PROSE;
            if (ag->live_prose.len == 0u && ts > 0u) {
                ig_str_buf_set(&ag->prose_hold, ag->probe_buf.data + ts, ag->probe_buf.len - ts);
            } else {
                ig_str_buf_set(&ag->prose_hold, ag->probe_buf.data, ag->probe_buf.len);
            }
            ig_str_buf_clear(&ag->probe_buf);
            ag_flush_prose_scan(ctx, ag);
            if (ag_mode_has_bounded_exit(ag->stream_mode)) continue;
            return;
        }

        ig_str_buf_append(&ag->prose_hold, sp, slen);
        ag_flush_prose_scan(ctx, ag);
        if (ag_mode_has_bounded_exit(ag->stream_mode)) continue;
        return;
    }
}

static ag_tc_t *ag_find_or_add_stream_tc(ig_agent_t *ag, int32_t index) {
    for (uint32_t i = 0u; i < ag->stream_tc_count; i++) {
        if (ag->stream_tcs[i].index == index) return &ag->stream_tcs[i];
    }
    if (!ag_tc_push(ag->alloc, &ag->stream_tcs, &ag->stream_tc_count, &ag->stream_tc_cap,
                    index, "", "", "")) {
        return NULL;
    }
    ig_str_buf_clear(&ag->stream_tcs[ag->stream_tc_count - 1u].arguments);
    return &ag->stream_tcs[ag->stream_tc_count - 1u];
}

static void ag_merge_tool_calls_arr(ig_ctx_t *ctx, ig_agent_t *ag, const char *arr, size_t len) {
    size_t p = ag_skip_ws(arr, len, 0u);
    if (p >= len || arr[p] != '[') return;
    size_t cur = p + 1u;
    size_t es = 0u, ee = 0u;
    int32_t fallback_idx = 0;
    ig_str_buf_t tmp, pval;
    ig_str_buf_init(&tmp, ag->alloc);
    ig_str_buf_init(&pval, ag->alloc);
    bool any_delta = false;

    while (ag_json_arr_next(arr, len, &cur, &es, &ee, true)) {
        const char *obj = arr + es;
        size_t olen = ee - es;
        int32_t tc_idx = fallback_idx++;
        size_t vs = 0u, ve = 0u;
        if (ag_json_find_key(obj, olen, "index", &vs, &ve, true, ag->alloc)) {
            (void)ag_parse_i32_slice(obj + vs, ve - vs, &tc_idx);
        }
        ag_tc_t *rec = ag_find_or_add_stream_tc(ag, tc_idx);
        if (!rec) continue;
        bool rec_updated = false;

        if (ag_json_find_key(obj, olen, "id", &vs, &ve, true, ag->alloc) && obj[vs] == '"') {
            size_t sp = vs;
            if (ag_parse_json_str(obj, ve, &sp, &tmp, true) && tmp.len > 0u) {
                ig_str_buf_set(&rec->id, tmp.data, tmp.len);
            }
        }
        if (ag_json_find_key(obj, olen, "function", &vs, &ve, true, ag->alloc) && obj[vs] == '{') {
            const char *fn = obj + vs;
            size_t flen = ve - vs;
            size_t fs = 0u, fe = 0u;
            if (ag_json_find_key(fn, flen, "name", &fs, &fe, true, ag->alloc) && fn[fs] == '"') {
                size_t sp = fs;
                if (ag_parse_json_str(fn, fe, &sp, &tmp, true) && tmp.len > 0u) {
                    ig_str_buf_append(&rec->name, tmp.data, tmp.len);
                    rec_updated = true;
                }
            }
            if (ag_json_find_key(fn, flen, "arguments", &fs, &fe, true, ag->alloc)) {
                if (fn[fs] == '"') {
                    size_t sp = fs;
                    if (ag_parse_json_str(fn, fe, &sp, &tmp, true) && tmp.len > 0u) {
                        ig_str_buf_append(&rec->arguments, tmp.data, tmp.len);
                        rec_updated = true;
                    }
                } else if (fn[fs] == '{' || fn[fs] == '[') {
                    ag_normalize_loose_json(fn + fs, fe - fs, &rec->arguments);
                    rec_updated = true;
                }
            }
        }
        if (rec_updated) {
            any_delta = true;
            const char *tname = ig_str_buf_cstr(&rec->name);
            if (ag->on_tool_stream && ag_is_known_tool(ag, tname)) {
                const char *arg_key = "";
                (void)ag_extract_partial_arg(rec->arguments.data, rec->arguments.len,
                                             &arg_key, &pval, ag->alloc);
                ag->on_tool_stream(ctx, ag, tname, arg_key ? arg_key : "",
                                   ig_str_buf_cstr(&pval), rec->arguments.len, ag->ud);
            }
        }
    }
    if (any_delta) ag_update_tok_rate(ctx, ag);
    ig_str_buf_free(&pval);
    ig_str_buf_free(&tmp);
}

static bool ag_parse_sse_obj(ig_ctx_t *ctx, ig_agent_t *ag, const char *s, size_t len) {
    size_t p = ag_skip_ws(s, len, 0u);
    if (p >= len || s[p] != '{') return false;
    size_t chk = p;
    if (!ag_skip_json_val(s, len, &chk, true, 0u)) return false;

    const char *obj = s + p;
    size_t olen = chk - p;
    ig_str_buf_t tmp;
    ig_str_buf_init(&tmp, ag->alloc);

    size_t vs = 0u, ve = 0u;
    const char *sub_d = NULL, *sub_m = NULL;
    size_t sub_dl = 0u, sub_ml = 0u;

    if (ag_json_find_key(obj, olen, "choices", &vs, &ve, true, ag->alloc) && obj[vs] == '[') {
        size_t cur = vs + 1u, c0s = 0u, c0e = 0u;
        if (ag_json_arr_next(obj, ve, &cur, &c0s, &c0e, true)) {
            const char *c0 = obj + c0s;
            size_t c0l = c0e - c0s;
            size_t ds = 0u, de = 0u;
            if (ag_json_find_key(c0, c0l, "delta", &ds, &de, true, ag->alloc) && c0[ds] == '{') {
                sub_d = c0 + ds; sub_dl = de - ds;
            }
            if (ag_json_find_key(c0, c0l, "message", &ds, &de, true, ag->alloc) && c0[ds] == '{') {
                sub_m = c0 + ds; sub_ml = de - ds;
            }
        }
    }
    if (!sub_m && ag_json_find_key(obj, olen, "message", &vs, &ve, true, ag->alloc) && obj[vs] == '{') {
        sub_m = obj + vs; sub_ml = ve - vs;
    }

    bool emitted = false;
    if (sub_d && ag_json_find_key(sub_d, sub_dl, "content", &vs, &ve, true, ag->alloc) && sub_d[vs] == '"') {
        size_t sp = vs;
        if (ag_parse_json_str(sub_d, ve, &sp, &tmp, true) && tmp.len > 0u) {
            ag_handle_content_delta(ctx, ag, tmp.data, tmp.len);
            emitted = true;
        }
    }
    if (!emitted && sub_m && ag_json_find_key(sub_m, sub_ml, "content", &vs, &ve, true, ag->alloc) && sub_m[vs] == '"') {
        size_t sp = vs;
        if (ag_parse_json_str(sub_m, ve, &sp, &tmp, true) && tmp.len > 0u) {
            ag_handle_content_delta(ctx, ag, tmp.data, tmp.len);
            emitted = true;
        }
    }
    if (!emitted && ag_json_find_key(obj, olen, "response", &vs, &ve, true, ag->alloc) && obj[vs] == '"') {
        size_t sp = vs;
        if (ag_parse_json_str(obj, ve, &sp, &tmp, true) && tmp.len > 0u) {
            ag_handle_content_delta(ctx, ag, tmp.data, tmp.len);
        }
    }

    if (sub_d && ag_json_find_key(sub_d, sub_dl, "tool_calls", &vs, &ve, true, ag->alloc)) {
        ag_merge_tool_calls_arr(ctx, ag, sub_d + vs, ve - vs);
    }
    if (sub_m && ag_json_find_key(sub_m, sub_ml, "tool_calls", &vs, &ve, true, ag->alloc)) {
        ag_merge_tool_calls_arr(ctx, ag, sub_m + vs, ve - vs);
    }

    ig_str_buf_free(&tmp);
    ag->sse_events_parsed++;
    return true;
}

static void ag_process_sse_line(ig_ctx_t *ctx, ig_agent_t *ag, const char *line, size_t len) {
    while (len > 0u && (line[len - 1u] == '\r' || line[len - 1u] == ' ' || line[len - 1u] == '\t')) len--;
    size_t s = 0u;
    while (s < len && (line[s] == ' ' || line[s] == '\t')) s++;
    line += s; len -= s;
    if (len == 0u || line[0] == ':') return;
    if ((len >= 6u && memcmp(line, "event:", 6u) == 0) ||
        (len >= 3u && memcmp(line, "id:", 3u) == 0) ||
        (len >= 6u && memcmp(line, "retry:", 6u) == 0)) {
        return;
    }
    if (len >= 5u && memcmp(line, "data:", 5u) == 0) {
        line += 5u; len -= 5u;
        while (len > 0u && (*line == ' ' || *line == '\t')) { line++; len--; }
    }
    if (len == 0u) return;
    if (len == 6u && memcmp(line, "[DONE]", 6u) == 0) {
        ag->sse_done = true;
        return;
    }
    (void)ag_parse_sse_obj(ctx, ag, line, len);
}

void ig_agent_feed_sse(ig_ctx_t *ctx, ig_agent_t *agent, uint64_t req_token,
                       const char *chunk, size_t len) {
    if (!ctx || !agent || agent->disposed || !agent->in_flight) return;
    if (req_token != agent->active_token || !chunk || len == 0u) return;

    if (agent->sse_events_parsed == 0u && agent->raw_body_buf.len < (2u * 1024u * 1024u)) {
        ig_str_buf_append(&agent->raw_body_buf, chunk, len);
    }
    ig_str_buf_append(&agent->sse_buf, chunk, len);

    for (;;) {
        if (!agent->sse_buf.data || agent->sse_buf.len == 0u) break;
        const char *nl = (const char *)memchr(agent->sse_buf.data, '\n', agent->sse_buf.len);
        if (!nl) break;
        size_t line_len = (size_t)(nl - agent->sse_buf.data);
        ag_process_sse_line(ctx, agent, agent->sse_buf.data, line_len);
        size_t rem = agent->sse_buf.len - (line_len + 1u);
        if (rem > 0u) memmove(agent->sse_buf.data, nl + 1u, rem);
        agent->sse_buf.len = rem;
        agent->sse_buf.data[rem] = '\0';
        if (agent->sse_events_parsed > 0u && agent->raw_body_buf.len > 0u) {
            ig_str_buf_clear(&agent->raw_body_buf);
        }
    }
}

static void ag_finish_turn(ig_ctx_t *ctx, ig_agent_t *ag, const char *final_text) {
    const char *txt = final_text ? final_text : "";
    ag->in_flight    = false;
    ag->waiting_tool = false;
    ag_sync_active_turn_text(ctx, ag, txt);
    IG_BATCH(ctx) {
        ig_sig_set_bool(ctx, ag->busy_sig, false);
        ag_set_status(ctx, ag, "Done");
    }
    if (ag->on_turn_done) {
        ag->on_turn_done(ctx, ag, ag->active_turn_idx, txt, ag->ud);
    }
}

static void ag_dispatch_next_tool(ig_ctx_t *ctx, ig_agent_t *ag) {
    if (ag->in_tool_dispatch) return;
    ag->in_tool_dispatch = true;
    ig_scope_t scope = ag->owner_scope;

    while (ig_scope_is_alive(ctx, scope) && !ag->disposed && ag->in_flight) {
        if (ag->pending_tool_idx >= ag->pending_tool_count) {
            ag_tc_list_free(ag->alloc, &ag->pending_tools, &ag->pending_tool_count, NULL);
            ag->pending_tool_idx = 0u;
            ag->in_tool_dispatch = false;
            if (ag->step_idx + 1u >= ag->max_steps) {
                ag_finish_turn(ctx, ag, ig_str_buf_cstr(&ag->turn_clean_prose));
                return;
            }
            ag->step_idx++;
            ag_start_step_request(ctx, ag);
            return;
        }

        ag_tc_t *tc = &ag->pending_tools[ag->pending_tool_idx];
        const ag_tool_def_t *def = NULL;
        for (uint32_t i = 0u; i < ag->tool_count; i++) {
            if (strcmp(ig_str_buf_cstr(&ag->tools[i].name), ig_str_buf_cstr(&tc->name)) == 0) {
                def = &ag->tools[i];
                break;
            }
        }
        if (!def || !def->execute) {
            ag_msg_t *tm = ag_msg_push(ag, "tool", "{\"error\":\"unknown tool\"}", true);
            if (tm) ig_str_buf_set_cstr(&tm->tool_call_id, ig_str_buf_cstr(&tc->id));
            ag->pending_tool_idx++;
            continue;
        }

        uint64_t tok = ag->active_token;
        uint32_t idx_before = ag->pending_tool_idx;
        ag->waiting_tool = true;
        def->execute(ctx, ag, ig_str_buf_cstr(&tc->id), ig_str_buf_cstr(&tc->arguments), def->ud);

        if (!ig_scope_is_alive(ctx, scope) || ag->disposed || !ag->in_flight ||
            ag->active_token != tok) {
            if (ig_scope_is_alive(ctx, scope) && !ag->disposed) ag->in_tool_dispatch = false;
            return;
        }
        if (ag->pending_tool_idx == idx_before && ag->waiting_tool) {
            /* Async tool execution: wait for ig_agent_tool_finish() later */
            ag->in_tool_dispatch = false;
            return;
        }
    }
    if (ig_scope_is_alive(ctx, scope) && !ag->disposed) ag->in_tool_dispatch = false;
}

void ig_agent_tool_finish(ig_ctx_t *ctx, ig_agent_t *agent,
                          const char *call_id, const char *result_json) {
    if (!ctx || !agent || agent->disposed || !agent->in_flight || !agent->waiting_tool) return;
    if (agent->pending_tool_idx >= agent->pending_tool_count) return;
    const ag_tc_t *tc = &agent->pending_tools[agent->pending_tool_idx];
    if (call_id && call_id[0] && strcmp(call_id, ig_str_buf_cstr(&tc->id)) != 0) return;

    ag_msg_t *tm = ag_msg_push(agent, "tool", (result_json && result_json[0]) ? result_json : "{}", true);
    if (tm) ig_str_buf_set_cstr(&tm->tool_call_id, ig_str_buf_cstr(&tc->id));
    agent->pending_tool_idx++;
    agent->waiting_tool = false;
    if (!agent->in_tool_dispatch) {
        ag_dispatch_next_tool(ctx, agent);
    }
}

void ig_agent_feed_eof(ig_ctx_t *ctx, ig_agent_t *agent, uint64_t req_token) {
    if (!ctx || !agent || agent->disposed || !agent->in_flight) return;
    if (req_token != agent->active_token) return;

    if (agent->sse_buf.len > 0u) {
        ag_process_sse_line(ctx, agent, agent->sse_buf.data, agent->sse_buf.len);
        ig_str_buf_clear(&agent->sse_buf);
    }
    if (agent->sse_events_parsed == 0u && agent->raw_body_buf.len > 0u) {
        (void)ag_parse_sse_obj(ctx, agent, agent->raw_body_buf.data, agent->raw_body_buf.len);
    }
    ig_str_buf_clear(&agent->raw_body_buf);

    /* Sort native delta.tool_calls by index and filter to registered tools */
    ag_tc_t *tcs = NULL;
    uint32_t tc_n = 0u, tc_cap = 0u;
    for (uint32_t a = 1u; a < agent->stream_tc_count; a++) {
        ag_tc_t key = agent->stream_tcs[a];
        uint32_t b = a;
        while (b > 0u && agent->stream_tcs[b - 1u].index > key.index) {
            agent->stream_tcs[b] = agent->stream_tcs[b - 1u];
            b--;
        }
        agent->stream_tcs[b] = key;
    }
    for (uint32_t i = 0u; i < agent->stream_tc_count; i++) {
        const ag_tc_t *src = &agent->stream_tcs[i];
        if (!ag_is_known_tool(agent, ig_str_buf_cstr(&src->name))) continue;
        char id_fb[48];
        const char *id = src->id.len > 0u ? ig_str_buf_cstr(&src->id) : id_fb;
        if (src->id.len == 0u) {
            snprintf(id_fb, sizeof(id_fb), "call_%u_%u", (unsigned)agent->step_idx, (unsigned)i);
        }
        ag_tc_push(agent->alloc, &tcs, &tc_n, &tc_cap, (int32_t)tc_n,
                   id, ig_str_buf_cstr(&src->name),
                   src->arguments.len > 0u ? ig_str_buf_cstr(&src->arguments) : "{}");
    }

    /* Strip echoed control tags (<tool_response>, <think>, etc.) BEFORE inline tool extraction & final prose */
    ig_str_buf_t stripped_step;
    ig_str_buf_init(&stripped_step, agent->alloc);
    ag_strip_control_tags(ig_str_buf_cstr(&agent->step_content), agent->step_content.len, &stripped_step);

    /* Universal inline tool-call fallback + prose cleaning */
    ig_str_buf_t final_content;
    ig_str_buf_init(&final_content, agent->alloc);
    ig_str_buf_set(&final_content, ig_str_buf_cstr(&stripped_step), stripped_step.len);

    if (stripped_step.len > 0u && agent->tool_count > 0u) {
        ag_tc_t *inline_tcs = NULL;
        uint32_t inline_n = 0u, inline_cap = 0u;
        ig_str_buf_t cleaned;
        ig_str_buf_init(&cleaned, agent->alloc);
        ag_extract_inline_tool_calls(agent, stripped_step.data, stripped_step.len,
                                     &inline_tcs, &inline_n, &inline_cap, &cleaned);
        if (inline_n > 0u) {
            if (tc_n == 0u) {
                tcs = inline_tcs; tc_n = inline_n; tc_cap = inline_cap;
                inline_tcs = NULL; inline_n = 0u;
            }
            ig_str_buf_set(&final_content, ig_str_buf_cstr(&cleaned), cleaned.len);
        }
        ig_str_buf_free(&cleaned);
        ag_tc_list_free(agent->alloc, &inline_tcs, &inline_n, &inline_cap);
    }
    ig_str_buf_free(&stripped_step);

    if (tc_n > 0u) {
        agent->turn_used_tools = true;
        ig_str_buf_t step_clean;
        ig_str_buf_init(&step_clean, agent->alloc);
        ag_strip_redundant_fences(ig_str_buf_cstr(&final_content), final_content.len, &step_clean);
        if (step_clean.len > 0u) {
            if (agent->turn_clean_prose.len > 0u) ig_str_buf_append_cstr(&agent->turn_clean_prose, "\n\n");
            ig_str_buf_append(&agent->turn_clean_prose, step_clean.data, step_clean.len);
        }
        ag_sync_active_turn_text(ctx, agent, ig_str_buf_cstr(&agent->turn_clean_prose));

        ag_msg_t *am = ag_msg_push(agent, "assistant",
                                   step_clean.len > 0u ? ig_str_buf_cstr(&step_clean) : NULL,
                                   step_clean.len > 0u);
        if (am) {
            am->tool_calls = (ag_tc_t *)ig_mem_calloc(&agent->alloc, tc_n, sizeof(ag_tc_t));
            if (am->tool_calls) {
                am->tool_call_count = tc_n;
                for (uint32_t i = 0u; i < tc_n; i++) {
                    ig_str_buf_init(&am->tool_calls[i].id, agent->alloc);
                    ig_str_buf_init(&am->tool_calls[i].name, agent->alloc);
                    ig_str_buf_init(&am->tool_calls[i].arguments, agent->alloc);
                    ig_str_buf_set_cstr(&am->tool_calls[i].id, ig_str_buf_cstr(&tcs[i].id));
                    ig_str_buf_set_cstr(&am->tool_calls[i].name, ig_str_buf_cstr(&tcs[i].name));
                    ig_str_buf_set_cstr(&am->tool_calls[i].arguments, ig_str_buf_cstr(&tcs[i].arguments));
                }
            }
        }
        ig_str_buf_free(&step_clean);
        ig_str_buf_free(&final_content);

        ag_tc_list_free(agent->alloc, &agent->pending_tools, &agent->pending_tool_count, NULL);
        agent->pending_tools      = tcs;
        agent->pending_tool_count = tc_n;
        agent->pending_tool_idx   = 0u;
        ag_dispatch_next_tool(ctx, agent);
        return;
    }

    ag_tc_list_free(agent->alloc, &tcs, &tc_n, &tc_cap);
    if (agent->turn_used_tools) {
        ig_str_buf_t step_clean;
        ig_str_buf_init(&step_clean, agent->alloc);
        ag_strip_redundant_fences(ig_str_buf_cstr(&final_content), final_content.len, &step_clean);
        if (step_clean.len > 0u) {
            if (agent->turn_clean_prose.len > 0u) ig_str_buf_append_cstr(&agent->turn_clean_prose, "\n\n");
            ig_str_buf_append(&agent->turn_clean_prose, step_clean.data, step_clean.len);
        }
        const char *fin = ig_str_buf_cstr(&agent->turn_clean_prose);
        (void)ag_msg_push(agent, "assistant", step_clean.len > 0u ? ig_str_buf_cstr(&step_clean) : fin, true);
        ig_str_buf_free(&step_clean);
        ig_str_buf_free(&final_content);
        ag_finish_turn(ctx, agent, fin);
        return;
    }

    ag_trim_buf(&final_content);
    if (final_content.len == 0u && agent->step_content.len == 0u && agent->step_idx == 0u) {
        ig_str_buf_free(&final_content);
        ig_agent_feed_error(ctx, agent, req_token, "Model returned an empty response.");
        return;
    }
    if (final_content.len > 0u) {
        (void)ag_msg_push(agent, "assistant", ig_str_buf_cstr(&final_content), true);
    }
    ag_finish_turn(ctx, agent, ig_str_buf_cstr(&final_content));
    ig_str_buf_free(&final_content);
}

void ig_agent_feed_error(ig_ctx_t *ctx, ig_agent_t *agent, uint64_t req_token,
                         const char *err_msg) {
    if (!ctx || !agent || agent->disposed || !agent->in_flight) return;
    if (req_token != agent->active_token) return;

    const char *msg = (err_msg && err_msg[0]) ? err_msg : "Agent request failed";
    if (agent->step_idx == 0u && agent->msg_count == agent->turn_msg_start + 1u) {
        ag_msgs_truncate(agent, agent->turn_msg_start);
    }
    agent->in_flight    = false;
    agent->waiting_tool = false;
    ag_tc_list_free(agent->alloc, &agent->pending_tools, &agent->pending_tool_count, NULL);
    agent->pending_tool_idx = 0u;

    IG_BATCH(ctx) {
        ig_sig_set_bool(ctx, agent->busy_sig, false);
        ag_set_status(ctx, agent, msg);
    }
    if (agent->on_error) agent->on_error(ctx, agent, msg, agent->ud);
}

#endif /* IGNI_AGENT_STREAM_H */
