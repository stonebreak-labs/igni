#ifndef IGNI_CHANNEL_REPLAY_H
#define IGNI_CHANNEL_REPLAY_H

/* Pure freestanding ISO C11 recorded-trace & chaos replay transport (included by ig_channel.c). */

static void ch_replay_stream_tick(ig_ctx_t *ctx, void *ud) {
    (void)ctx;
    ig_chan_replay_t *rp = (ig_chan_replay_t *)ud;
    if (!rp || !rp->ch || !rp->connected || rp->stream_count == 0u) return;
    ig_channel_t *ch = rp->ch;
    if (ch->disposed || ch->state != IG_CHAN_CONNECTED) return;

    uint32_t idx = rp->stream_idx % rp->stream_count;
    rp->stream_idx = (idx + 1u) % rp->stream_count;
    ig_chan_frame_buf_t *fb = &rp->stream_frames[idx];
    if (fb->frame && fb->len > 0u) {
        ig_channel_feed_rx(ch, fb->frame, fb->len);
    }
}

static bool ch_replay_tp_connect(ig_channel_t *ch, void *tp_ud) {
    ig_chan_replay_t *rp = (ig_chan_replay_t *)tp_ud;
    if (!ch || !rp) return false;
    rp->connected = true;
    rp->stream_idx = 0u;
    ig_channel_notify_open(ch);

    if (ch->disposed || ch->replay != rp || ch->state != IG_CHAN_CONNECTED) {
        return true;
    }

    for (uint32_t i = 0u; !ch->disposed && ch->replay == rp && ch->state == IG_CHAN_CONNECTED &&
                          i < rp->connect_count; i++) {
        if (rp->connect_frames[i].frame && rp->connect_frames[i].len > 0u) {
            ig_channel_feed_rx(ch, rp->connect_frames[i].frame, rp->connect_frames[i].len);
        }
    }

    if (!ch->disposed && ch->replay == rp && ch->state == IG_CHAN_CONNECTED && rp->stream_count > 0u) {
        const ig_chaos_cfg_t *cfg = ch_effective_chaos(ch);
        uint32_t iv = rp->stream_interval_ms > 0u ? rp->stream_interval_ms : 33u;
        if (cfg && cfg->enabled && cfg->stream_interval_ms > 0u) {
            iv = cfg->stream_interval_ms;
        }
        if (!ig_timer_is_null(rp->stream_timer) && ch->ctx) {
            ig_timer_cancel(ch->ctx, rp->stream_timer);
        }
        rp->stream_timer = ch_timer_create(ch, (uint64_t)iv, true, ch_replay_stream_tick, rp);
    }
    return true;
}

static bool ch_replay_build_reply(uint64_t req_id, const ig_chan_match_rule_t *rule, ig_str_buf_t *out) {
    ig_str_buf_clear(out);
    if (!rule) {
        ig_str_buf_append_cstr(out, "{\"id\":");
        ch_append_u64(out, req_id);
        ig_str_buf_append_cstr(out, ",\"ok\":true}\n");
        return true;
    }
    if (!rule->reply || rule->reply_len < 2u || rule->reply[0] != '{') {
        ig_str_buf_append_cstr(out, "{\"id\":");
        ch_append_u64(out, req_id);
        if (rule->ok_false || (rule->error_msg && rule->error_msg[0])) {
            ig_str_buf_append_cstr(out, ",\"ok\":false,\"error\":");
            const char *em = (rule->error_msg && rule->error_msg[0]) ? rule->error_msg : "Request failed";
            ch_json_append_escaped(out, em, strlen(em));
        } else {
            ig_str_buf_append_cstr(out, ",\"ok\":true");
        }
        ig_str_buf_append_cstr(out, "}\n");
        return true;
    }

    size_t id_s = 0u, id_e = 0u;
    if (req_id > 0u && ch_json_find_top(rule->reply, rule->reply_len, "id", &id_s, &id_e)) {
        ig_str_buf_append(out, rule->reply, id_s);
        ch_append_u64(out, req_id);
        ig_str_buf_append(out, rule->reply + id_e, rule->reply_len - id_e);
    } else if (req_id > 0u) {
        size_t pos = 1u;
        while (pos < rule->reply_len && ch_is_ws(rule->reply[pos])) pos++;
        ig_str_buf_append_cstr(out, "{\"id\":");
        ch_append_u64(out, req_id);
        if (pos < rule->reply_len && rule->reply[pos] != '}') {
            ig_str_buf_append(out, ",", 1u);
        }
        ig_str_buf_append(out, rule->reply + pos, rule->reply_len - pos);
    } else {
        ig_str_buf_append(out, rule->reply, rule->reply_len);
    }
    if (out->len == 0u || out->data[out->len - 1u] != '\n') {
        ig_str_buf_append(out, "\n", 1u);
    }
    return true;
}

static bool ch_replay_tp_send(ig_channel_t *ch, const char *bytes, size_t len, void *tp_ud) {
    ig_chan_replay_t *rp = (ig_chan_replay_t *)tp_ud;
    if (!ch || !rp || !rp->connected) return false;

    size_t id_s = 0u, id_e = 0u;
    uint64_t req_id = 0u;
    bool has_id = ch_json_find_top(bytes, len, "id", &id_s, &id_e) &&
                  ch_parse_u64(bytes + id_s, id_e - id_s, &req_id) && req_id > 0u;

    const ig_chan_match_rule_t *matched = NULL;
    for (uint32_t i = 0u; i < rp->rule_count; i++) {
        const ig_chan_match_rule_t *r = &rp->rules[i];
        if (!r->contains || r->contains_len == 0u) {
            matched = r;
            break;
        }
        if (r->contains_len <= len) {
            for (size_t off = 0u; off + r->contains_len <= len; off++) {
                if (memcmp(bytes + off, r->contains, r->contains_len) == 0) {
                    matched = r;
                    break;
                }
            }
            if (matched) break;
        }
    }

    if (!matched && !has_id) return true;

    const ig_chaos_cfg_t *cfg = ch_effective_chaos(ch);
    uint32_t seq = ++ch->chaos_req_count;
    bool chaos_fail = (has_id && cfg && cfg->enabled &&
                       cfg->fail_every_n > 0u && (seq % cfg->fail_every_n) == 0u);

    ig_str_buf_t reply_buf;
    ig_str_buf_init(&reply_buf, ch->alloc);
    if (chaos_fail) {
        ig_str_buf_append_cstr(&reply_buf, "{\"id\":");
        ch_append_u64(&reply_buf, req_id);
        ig_str_buf_append_cstr(&reply_buf, ",\"ok\":false,\"error\":\"Chaos injected failure\"}\n");
    } else {
        ch_replay_build_reply(req_id, matched, &reply_buf);
    }

    bool has_exp = (matched && matched->has_delay_ms);
    uint32_t exp_ms = has_exp ? matched->delay_ms : 0u;
    bool ok = ch_schedule_delayed(ch, ig_str_buf_cstr(&reply_buf), reply_buf.len,
                                  exp_ms, has_exp, false, has_id);
    ig_str_buf_free(&reply_buf);
    return ok;
}

static void ch_replay_tp_close(ig_channel_t *ch, void *tp_ud) {
    ig_chan_replay_t *rp = (ig_chan_replay_t *)tp_ud;
    if (!rp) return;
    rp->connected = false;
    if (!ig_timer_is_null(rp->stream_timer) && ch && ch->ctx) {
        ig_timer_cancel(ch->ctx, rp->stream_timer);
        rp->stream_timer = IG_TIMER_NULL;
    }
}

static void ch_replay_tp_destroy(void *tp_ud) {
    ig_chan_replay_t *rp = (ig_chan_replay_t *)tp_ud;
    if (!rp) return;
    ig_alloc_t a = rp->alloc;
    for (uint32_t i = 0u; i < rp->connect_count; i++) ig_mem_free(&a, rp->connect_frames[i].frame);
    ig_mem_free(&a, rp->connect_frames);
    for (uint32_t i = 0u; i < rp->stream_count; i++) ig_mem_free(&a, rp->stream_frames[i].frame);
    ig_mem_free(&a, rp->stream_frames);
    for (uint32_t i = 0u; i < rp->rule_count; i++) {
        ig_mem_free(&a, rp->rules[i].contains);
        ig_mem_free(&a, rp->rules[i].reply);
        ig_mem_free(&a, rp->rules[i].error_msg);
    }
    ig_mem_free(&a, rp->rules);
    ig_mem_free(&a, rp);
}

static bool ch_push_frame_buf(const ig_alloc_t *a, ig_chan_frame_buf_t **arr, uint32_t *count,
                              const char *data, size_t len) {
    ig_chan_frame_buf_t *na = (ig_chan_frame_buf_t *)ig_mem_realloc(
        a, *arr, (size_t)(*count + 1u) * sizeof(ig_chan_frame_buf_t));
    if (!na) return false;
    *arr = na;
    bool need_nl = (len == 0u || data[len - 1u] != '\n');
    size_t flen = len + (need_nl ? 1u : 0u);
    char *cp = (char *)ig_mem_realloc(a, NULL, flen + 1u);
    if (!cp) return false;
    if (len > 0u) memcpy(cp, data, len);
    if (need_nl) cp[len] = '\n';
    cp[flen] = '\0';
    na[*count].frame = cp;
    na[*count].len = flen;
    (*count)++;
    return true;
}

static void ch_replay_parse_line(ig_chan_replay_t *rp, const char *line, size_t len) {
    size_t ts = 0u, te = 0u;
    if (!ch_json_find_top(line, len, "trace", &ts, &te)) return;

    ig_str_buf_t tmp;
    ig_str_buf_init(&tmp, rp->alloc);
    if (!ch_json_unescape(line + ts, te - ts, &tmp)) {
        ig_str_buf_free(&tmp);
        return;
    }
    const char *kind = ig_str_buf_cstr(&tmp);

    if (strcmp(kind, "connect") == 0) {
        size_t fs = 0u, fe = 0u;
        if (ch_json_find_top(line, len, "frame", &fs, &fe) && fe > fs) {
            ch_push_frame_buf(&rp->alloc, &rp->connect_frames, &rp->connect_count,
                              line + fs, fe - fs);
        }
    } else if (strcmp(kind, "stream") == 0) {
        size_t is = 0u, ie = 0u, fs = 0u, fe = 0u;
        uint64_t iv = 0u;
        if (ch_json_find_top(line, len, "interval_ms", &is, &ie) &&
            ch_parse_u64(line + is, ie - is, &iv) && iv > 0u && rp->stream_interval_ms == 0u) {
            rp->stream_interval_ms = (uint32_t)(iv > 60000u ? 60000u : iv);
        }
        if (ch_json_find_top(line, len, "frame", &fs, &fe) && fe > fs) {
            ch_push_frame_buf(&rp->alloc, &rp->stream_frames, &rp->stream_count,
                              line + fs, fe - fs);
        }
    } else if (strcmp(kind, "match") == 0) {
        ig_chan_match_rule_t *nr = (ig_chan_match_rule_t *)ig_mem_realloc(
            &rp->alloc, rp->rules, (size_t)(rp->rule_count + 1u) * sizeof(ig_chan_match_rule_t));
        if (nr) {
            rp->rules = nr;
            ig_chan_match_rule_t *r = &nr[rp->rule_count++];
            memset(r, 0, sizeof(*r));
            size_t vs = 0u, ve = 0u;
            ig_str_buf_t ubuf;
            ig_str_buf_init(&ubuf, rp->alloc);
            if (ch_json_find_top(line, len, "contains", &vs, &ve) &&
                ch_json_unescape(line + vs, ve - vs, &ubuf)) {
                r->contains = ig_strndup_alloc(&rp->alloc, ig_str_buf_cstr(&ubuf), ubuf.len);
                r->contains_len = ubuf.len;
            } else if (ch_json_find_top(line, len, "op", &vs, &ve) &&
                       ch_json_unescape(line + vs, ve - vs, &ubuf)) {
                ig_str_buf_t pat;
                ig_str_buf_init(&pat, rp->alloc);
                ig_str_buf_append_cstr(&pat, "\"op\":");
                ch_json_append_escaped(&pat, ig_str_buf_cstr(&ubuf), ubuf.len);
                r->contains = ig_strndup_alloc(&rp->alloc, ig_str_buf_cstr(&pat), pat.len);
                r->contains_len = pat.len;
                ig_str_buf_free(&pat);
            }
            if (ch_json_find_top(line, len, "reply", &vs, &ve) && ve > vs) {
                r->reply = ig_strndup_alloc(&rp->alloc, line + vs, ve - vs);
                r->reply_len = ve - vs;
            }
            if (ch_json_find_top(line, len, "ok", &vs, &ve) &&
                (ve - vs) == 5u && memcmp(line + vs, "false", 5u) == 0) {
                r->ok_false = true;
            }
            if (ch_json_find_top(line, len, "error", &vs, &ve) &&
                ch_json_unescape(line + vs, ve - vs, &ubuf)) {
                r->error_msg = ig_strndup_alloc(&rp->alloc, ig_str_buf_cstr(&ubuf), ubuf.len);
            }
            uint64_t dm = 0u;
            if (ch_json_find_top(line, len, "delay_ms", &vs, &ve) &&
                ch_parse_u64(line + vs, ve - vs, &dm)) {
                r->has_delay_ms = true;
                r->delay_ms = (uint32_t)(dm > 600000u ? 600000u : dm);
            }
            ig_str_buf_free(&ubuf);
        }
    }
    ig_str_buf_free(&tmp);
}

bool ig_channel_attach_replay_mem(ig_channel_t *ch, const char *trace_ndjson,
                                  size_t trace_len, const ig_chaos_cfg_t *chaos_cfg) {
    if (!ch || ch->disposed) return false;
    ig_chan_replay_t *rp = (ig_chan_replay_t *)ig_mem_calloc(&ch->alloc, 1u, sizeof(*rp));
    if (!rp) return false;
    rp->alloc = ch->alloc;
    rp->ch = ch;
    if (chaos_cfg) rp->chaos = *chaos_cfg;

    if (trace_ndjson && trace_len > 0u) {
        size_t pos = 0u;
        while (pos < trace_len) {
            const char *nl = (const char *)memchr(trace_ndjson + pos, '\n', trace_len - pos);
            size_t end = nl ? (size_t)(nl - trace_ndjson) : trace_len;
            size_t llen = end - pos;
            if (llen > 0u && trace_ndjson[pos + llen - 1u] == '\r') llen--;
            if (llen > 0u) ch_replay_parse_line(rp, trace_ndjson + pos, llen);
            pos = nl ? (end + 1u) : trace_len;
        }
    }

    ig_channel_transport_t tp;
    memset(&tp, 0, sizeof(tp));
    tp.connect       = ch_replay_tp_connect;
    tp.send_raw      = ch_replay_tp_send;
    tp.close         = ch_replay_tp_close;
    tp.destroy       = ch_replay_tp_destroy;
    tp.tp_ud         = rp;
    tp.transport_tag = IG_CHAN_TP_TAG_REPLAY;

    if (!ig_channel_set_transport(ch, &tp)) {
        ch_replay_tp_destroy(rp);
        return false;
    }
    ch->replay = rp;
    ch->chaos_req_count = 0u;
    if (chaos_cfg && chaos_cfg->enabled) {
        ch->chaos_rng = chaos_cfg->seed ? chaos_cfg->seed : 0x9E3779B9u;
    } else if (ch->ctx && ch->ctx->chaos_cfg.enabled) {
        ch->chaos_rng = ch->ctx->chaos_cfg.seed ? ch->ctx->chaos_cfg.seed : 0x9E3779B9u;
    }
    return true;
}

bool ig_channel_attach_replay(ig_channel_t *ch, const char *trace_ndjson,
                              const ig_chaos_cfg_t *chaos_cfg) {
    size_t len = trace_ndjson ? strlen(trace_ndjson) : 0u;
    return ig_channel_attach_replay_mem(ch, trace_ndjson, len, chaos_cfg);
}

#endif /* IGNI_CHANNEL_REPLAY_H */
