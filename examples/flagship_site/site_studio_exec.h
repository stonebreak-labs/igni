#ifndef IGNI_FLAGSHIP_SITE_STUDIO_EXEC_H
#define IGNI_FLAGSHIP_SITE_STUDIO_EXEC_H

/* ==================== Compile + Real Workbench Stage Audit Bridge ==================== */

static bool studio_mem_has(const char *hay, size_t hlen, const char *needle) {
    size_t nlen = strlen(needle);
    for (size_t i = 0u; i + nlen <= hlen; i++) {
        if (memcmp(hay + i, needle, nlen) == 0) return true;
    }
    return false;
}

static void studio_diag_push(char *out, size_t cap, size_t *pos, const char *s, size_t len) {
    while (len > 0u && (s[len - 1u] == '\r' || s[len - 1u] == ' ' || s[len - 1u] == '\t')) len--;
    if (len > 0u && s[0] == '/') {
        const char *col = (const char *)memchr(s, ':', len);
        if (col) {
            const char *sl = col;
            while (sl > s && sl[-1] != '/') sl--;
            if (sl > s && sl < col) { len -= (size_t)(sl - s); s = sl; }
        }
    }
    if (len == 0u || *pos + 2u >= cap) return;
    if (*pos > 0u) out[(*pos)++] = '\n';
    size_t avail = cap - 1u - *pos;
    if (len > avail) len = avail;
    memcpy(out + *pos, s, len);
    *pos += len;
    out[*pos] = '\0';
}

static void studio_compact_compile_errors(const char *diag, char *out, size_t cap) {
    if (!out || cap == 0u) return;
    out[0] = '\0';
    if (!diag || !diag[0]) { snprintf(out, cap, "C11 compilation failed"); return; }

    size_t pos = 0u, fn_len = 0u;
    const char *fn_line = NULL;
    bool fn_emitted = false, want_src = false;
    size_t dlen = strlen(diag);
    if (studio_mem_has(diag, dlen, "_Generic") ||
        (studio_mem_has(diag, dlen, "ig_sig_t") && studio_mem_has(diag, dlen, "has no member named"))) {
        static const char k_ghint[] =
            "Hint: use plain ig_sig_t with ig_sig_f32/i32/bool/str and ig_sig_get_*/ig_sig_set_*; pass s->x directly to widgets (no .sig).";
        studio_diag_push(out, cap, &pos, k_ghint, sizeof(k_ghint) - 1u);
    }
    for (const char *p = diag; *p && pos + 20u < cap; ) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if (studio_mem_has(p, len, "In function ")) {
            fn_line = p; fn_len = len; fn_emitted = false; want_src = false;
        } else if (studio_mem_has(p, len, "error:")) {
            if (fn_line && !fn_emitted && fn_len <= 96u) {
                studio_diag_push(out, cap, &pos, fn_line, fn_len);
                fn_emitted = true;
            }
            studio_diag_push(out, cap, &pos, p, len);
            want_src = true;
        } else if (studio_mem_has(p, len, "in expansion of macro") &&
                   !studio_mem_has(p, len, "include/igni/")) {
            studio_diag_push(out, cap, &pos, p, len);
            want_src = true;
        } else if (want_src) {
            const char *bar = (len <= 96u) ? (const char *)memchr(p, '|', len) : NULL;
            if (bar && !studio_mem_has(p, len, "note:") && !studio_mem_has(p, len, "#define")) {
                bool has_alnum = false;
                for (const char *q = bar + 1; q < p + len; q++) {
                    if ((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z')) { has_alnum = true; break; }
                }
                if (has_alnum) studio_diag_push(out, cap, &pos, p, len);
            }
            want_src = false;
        }
        p = nl ? (nl + 1) : (p + len);
    }
    if (pos == 0u) {
        for (const char *p = diag; *p && pos + 16u < cap; ) {
            const char *nl = strchr(p, '\n');
            size_t len = nl ? (size_t)(nl - p) : strlen(p);
            if (!studio_mem_has(p, len, "In file included from ") &&
                !studio_mem_has(p, len, "                 from ")) {
                studio_diag_push(out, cap, &pos, p, len);
            }
            p = nl ? (nl + 1) : (p + len);
        }
    }
    if (pos == 0u) snprintf(out, cap, "C11 compilation failed");
}

static void studio_first_diag_line(const char *diag, char *out, size_t cap) {
    if (!out || cap == 0u) return;
    out[0] = '\0';
    for (const char *p = diag ? diag : ""; *p; ) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if (studio_mem_has(p, len, "error:")) {
            size_t pos = 0u;
            studio_diag_push(out, cap, &pos, p, len);
            if (out[0]) return;
        }
        p = nl ? (nl + 1) : (p + len);
    }
    studio_compact_compile_errors(diag, out, cap);
    char *nl = strchr(out, '\n');
    if (nl) *nl = '\0';
}

#if STUDIO_HAS_DEMOS
static bool studio_action_is_async_compile(studio_step_action_t action) {
    return action == STUDIO_ACT_COMPILE_AND_AUDIT_XS ||
           action == STUDIO_ACT_COMPILE_FIX_AT_XS ||
           action == STUDIO_ACT_COMPILE_AB_OPEN_REVIEW ||
           action == STUDIO_ACT_COMPILE_AND_DROP_PINS ||
           action == STUDIO_ACT_COMPILE_PINS_FIX_XS ||
           action == STUDIO_ACT_COMPILE_CUSTOM_CLEAN ||
           action == STUDIO_ACT_COMPILE_AUTOFIX_FULL;
}
#endif

static void studio_on_compile_failed(ig_ctx_t *ctx, studio_wb_t *st, double compile_ms, const char *diag) {
    (void)compile_ms;
    snprintf(st->last_compile_err, sizeof(st->last_compile_err), "%s",
             (diag && diag[0]) ? diag : "C11 compilation failed.");
    ig_wb_set_status(st->real_wb, "Build failed", st->last_compile_err);
    char short_err[96], step_err[128];
    studio_first_diag_line(st->last_compile_err, short_err, sizeof(short_err));
    snprintf(step_err, sizeof(step_err), "Compile error: %.84s", short_err);
    if (st->agent && st->compile_turn_idx != STUDIO_STEP_NONE && st->compile_step_idx != STUDIO_STEP_NONE) {
        ig_agent_update_step(ctx, st->agent, st->compile_turn_idx, st->compile_step_idx,
                             IG_AGENT_STEP_ERROR, step_err, "error");
    }
    st->guided_auto                  = false;
    st->guided_wait_compile          = false;
    st->compile_pending_audit_xs     = false;
    st->compile_pending_fix_xs       = false;
    st->compile_pending_restore_full = false;
    st->compile_pending_ab_open      = false;
    st->compile_pending_drop_pins    = false;
    st->compile_pending_pins_fix     = false;
    st->pending_restore_full_bp      = false;

#if STUDIO_HAS_LOCAL_AI
    if (st->pending_tool_active && st->agent &&
        st->pending_tool_req_token == ig_agent_active_token(st->agent)) {
        char cid[96];
        snprintf(cid, sizeof(cid), "%s", st->pending_tool_call_id);
        bool is_patch = st->pending_tool_is_patch;
        st->pending_tool_active = false;
        if (st->compile_turn_idx != STUDIO_STEP_NONE && st->compile_step_idx != STUDIO_STEP_NONE) {
            char terr[128];
            snprintf(terr, sizeof(terr), "%s studio.c \xC2\xB7 compile error: %.64s",
                     is_patch ? "Patch" : "Write", short_err);
            ig_agent_update_step(ctx, st->agent, st->compile_turn_idx, st->compile_step_idx,
                                 IG_AGENT_STEP_ERROR, terr, "error");
        }
        char compact_err[480];
        studio_compact_compile_errors(st->last_compile_err, compact_err, sizeof(compact_err));
        ig_str_buf_t rj;
        ig_str_buf_init(&rj, ig_alloc_default());
        char head[96];
        snprintf(head, sizeof(head), "{\"ok\":false,\"compile_ms\":%.1f,\"error\":", compile_ms);
        ig_str_buf_set_cstr(&rj, head);
        (void)ig_agent_json_append_escaped(&rj, compact_err);
        ig_str_buf_append_cstr(&rj, ",\"audit_issues\":0,\"first_issue\":\"\"}");
        ig_agent_tool_finish(ctx, st->agent, cid, ig_str_buf_cstr(&rj));
        ig_str_buf_free(&rj);
        studio_sync_context_and_mobile(st);
        return;
    }
    st->pending_tool_active = false;

    /* Fallback for single-turn / non-tool models: up to 2 self-repair retries */
    int32_t sid = ig_sig_get_i32(ctx, st->session_sig);
    bool agent_busy = st->agent && ig_sig_get_bool(ctx, ig_agent_busy_sig(st->agent));
    if (sid == (int32_t)STUDIO_SESS_NEW_CHAT && st->auto_repair_attempts < 2u && !agent_busy) {
        st->auto_repair_attempts++;
        if (st->agent && st->compile_turn_idx != STUDIO_STEP_NONE) {
            char rep_step[64];
            snprintf(rep_step, sizeof(rep_step), "Auto-fixing compile error (%u/2)...",
                     (unsigned)st->auto_repair_attempts);
            (void)ig_agent_add_step(ctx, st->agent, st->compile_turn_idx, IG_AGENT_STEP_ACTIVE,
                                    rep_step, "retry", NULL, NULL);
        }
        char repair_prompt[320];
        snprintf(repair_prompt, sizeof(repair_prompt),
                 "Fix this exact C11 compiler error in studio.c and compile a working void on_mount(...): %.140s",
                 short_err);
        studio_send_ai_prompt_internal(st, repair_prompt, true, true);
        return;
    }
#endif /* STUDIO_HAS_LOCAL_AI */

    studio_sync_context_and_mobile(st);
}

#if STUDIO_HAS_DEMOS
static void studio_on_compile_guided_post(ig_ctx_t *ctx, studio_wb_t *st, double compile_ms,
                                          const ig_wb_audit_summary_t *init_aud, const char *ms_buf) {
    ig_wb_audit_summary_t aud;
    memset(&aud, 0, sizeof(aud));
    uint32_t tidx = st->compile_turn_idx;
    uint32_t sidx = st->compile_step_idx;
    ig_str_buf_t jb;
    ig_str_buf_init(&jb, ig_alloc_default());
    char bjson[128];
    snprintf(bjson, sizeof(bjson), "{\"ok\":true,\"file\":\"studio.c\",\"compile_ms\":%.1f,\"reload_gen\":%u}",
             compile_ms, (unsigned)st->reload_gen);

    if (st->compile_pending_audit_xs) {
        st->compile_pending_audit_xs = false;
        ig_wb_set_breakpoint(st->real_wb, IG_WB_BP_XS);
        if (ig_wb_run_stage_audit(st->real_wb, &aud)) st->last_audit_issues = aud.total_issues;
        studio_format_audit_json(&aud, "xs", &jb);
        if (st->agent && tidx != STUDIO_STEP_NONE) {
            studio_replace_step_code(ctx, st->agent, tidx, sidx, IG_AGENT_STEP_DONE,
                                     "igni build --mod && igni ctl reload", ms_buf, "json", bjson);
            studio_add_resize_step(ctx, st->agent, tidx, STUDIO_STEP_NONE, IG_WB_BP_XS, "XS");
            studio_add_audit_step(ctx, st->agent, tidx, st->last_audit_issues, ig_str_buf_cstr(&jb));
        }
    } else if (st->compile_pending_fix_xs) {
        st->compile_pending_fix_xs = false;
        ig_wb_set_breakpoint(st->real_wb, IG_WB_BP_XS);
        if (ig_wb_run_stage_audit(st->real_wb, &aud)) st->last_audit_issues = aud.total_issues;
        studio_format_audit_json(&aud, "xs", &jb);
        if (st->agent && tidx != STUDIO_STEP_NONE) {
            char bp_lbl[80];
            snprintf(bp_lbl, sizeof(bp_lbl), "igni check --stress-text -> %u %s",
                     (unsigned)st->last_audit_issues, st->last_audit_issues == 1u ? "issue" : "issues");
            studio_replace_step_code(ctx, st->agent, tidx, sidx,
                                     st->last_audit_issues == 0u ? IG_AGENT_STEP_DONE : IG_AGENT_STEP_WARN,
                                     bp_lbl, ms_buf, "json", ig_str_buf_cstr(&jb));
        }
        if (st->compile_pending_restore_full) {
            st->compile_pending_restore_full = false;
            st->pending_restore_full_bp = true;
            int32_t rate = ig_sig_get_i32(ctx, st->rate_sig);
            uint64_t hold_ms = (rate == STUDIO_RATE_10) ? 1100u : (rate == STUDIO_RATE_100 ? 850u : 220u);
            studio_cancel_step_timer(st);
            st->timer_session_gen = st->session_gen;
            st->step_timer = ig_timer_after(ctx, hold_ms, studio_step_timer_cb, st);
        }
    } else if (st->compile_pending_ab_open) {
        st->compile_pending_ab_open = false;
        st->wb_ab_baked = false;
        ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_REVIEW);
        (void)ig_wb_ab_select(st->real_wb, "edge_card_redesign", 0);
        st->wb_ab_selected = 0;
        studio_wb_json(st->real_wb, true, false, &jb);
        if (st->agent && tidx != STUDIO_STEP_NONE) {
            studio_replace_step_code(ctx, st->agent, tidx, sidx, IG_AGENT_STEP_DONE,
                                     "igni ctl ab (Original)", ms_buf, "json", ig_str_buf_cstr(&jb));
        }
    } else if (st->compile_pending_drop_pins) {
        st->compile_pending_drop_pins = false;
        ig_wb_clear_comments(st->real_wb);
        st->pin_id_count = 0u;
        uint32_t p1 = ig_wb_add_comment(st->real_wb, "Deploy", 0.0f, 0.0f,
                                        "Wrap action buttons cleanly on narrow XS widths.");
        uint32_t p2 = ig_wb_add_comment(st->real_wb, "Deploy Pipeline", 0.0f, 0.0f,
                                        "Add a live rollout status banner and reactive progress bar.");
        if (p1 > 0u) st->pin_ids[st->pin_id_count++] = p1;
        if (p2 > 0u) st->pin_ids[st->pin_id_count++] = p2;
        ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_COMMENTS);
        studio_wb_json(st->real_wb, false, true, &jb);
        if (st->agent && tidx != STUDIO_STEP_NONE) {
            studio_replace_step_code(ctx, st->agent, tidx, sidx, IG_AGENT_STEP_WARN,
                                     "igni ctl comments --open (2 pins)", ms_buf, "json", ig_str_buf_cstr(&jb));
        }
    } else if (st->compile_pending_pins_fix) {
        st->compile_pending_pins_fix = false;
        ig_wb_set_breakpoint(st->real_wb, IG_WB_BP_XS);
        (void)ig_wb_run_stage_audit(st->real_wb, &aud);
        st->last_audit_issues = aud.total_issues;
        uint32_t resolved_n = 0u, total = ig_wb_comment_count(st->real_wb);
        for (uint32_t i = 0u; i < total; i++) {
            ig_wb_comment_summary_t cs;
            if (ig_wb_get_comment_summary(st->real_wb, i, &cs) && !cs.resolved) {
                const char *reply = (resolved_n == 0u)
                    ? "Added .wrap = true to action row and verified 0 overflow at XS."
                    : "Added tinted status banner and reactive Deployment Progress bar.";
                if (ig_wb_resolve_comment(st->real_wb, cs.id, reply)) resolved_n++;
            }
        }
        ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_COMMENTS);
        studio_format_audit_json(&aud, "xs", &jb);
        if (st->agent && tidx != STUDIO_STEP_NONE) {
            char comp_lbl[64], res_lbl[72];
            snprintf(comp_lbl, sizeof(comp_lbl), "igni check --stress-text -> %u %s",
                     (unsigned)st->last_audit_issues, st->last_audit_issues == 1u ? "issue" : "issues");
            studio_replace_step_code(ctx, st->agent, tidx, sidx,
                                     st->last_audit_issues == 0u ? IG_AGENT_STEP_DONE : IG_AGENT_STEP_WARN,
                                     comp_lbl, ms_buf, "json", ig_str_buf_cstr(&jb));
            studio_add_resize_step(ctx, st->agent, tidx, STUDIO_STEP_NONE, IG_WB_BP_XS, "XS");
            if (resolved_n == 2u)      snprintf(res_lbl, sizeof(res_lbl), "igni ctl comment-resolve 1 2");
            else if (resolved_n > 0u)  snprintf(res_lbl, sizeof(res_lbl), "igni ctl comment-resolve (%u)", (unsigned)resolved_n);
            else                       snprintf(res_lbl, sizeof(res_lbl), "igni ctl comments --open");
            studio_wb_json(st->real_wb, false, false, &jb);
            (void)ig_agent_add_step(ctx, st->agent, tidx, IG_AGENT_STEP_DONE, res_lbl, "0 open",
                                    "json", ig_str_buf_cstr(&jb));
        }
        st->pending_restore_full_bp = true;
        int32_t rate = ig_sig_get_i32(ctx, st->rate_sig);
        uint64_t hold_ms = (rate == STUDIO_RATE_10) ? 1100u : (rate == STUDIO_RATE_100 ? 850u : 220u);
        studio_cancel_step_timer(st);
        st->timer_session_gen = st->session_gen;
        st->step_timer = ig_timer_after(ctx, hold_ms, studio_step_timer_cb, st);
    } else if (st->agent && tidx != STUDIO_STEP_NONE && sidx != STUDIO_STEP_NONE) {
        studio_format_audit_json(init_aud, "full", &jb);
        studio_replace_step_code(ctx, st->agent, tidx, sidx, IG_AGENT_STEP_DONE,
                                 "igni build --mod && igni ctl reload", ms_buf, "json", bjson);
        studio_add_audit_step(ctx, st->agent, tidx, st->last_audit_issues, ig_str_buf_cstr(&jb));
    }
    ig_str_buf_free(&jb);
}
#endif /* STUDIO_HAS_DEMOS */

static void studio_on_compile_result(ig_ctx_t *ctx, site_app_t *app, bool ok,
                                     double compile_ms, uint32_t bin_bytes,
                                     uint32_t lint_warnings, const char *diag, void *ud) {
    (void)bin_bytes; (void)lint_warnings;
    studio_wb_t *st = studio_wb_get(app);
    if (!ctx || !app || !st || !st->real_wb) return;
    if ((uint32_t)(uintptr_t)ud != st->compile_gen) return;

    st->compile_in_flight = false;
    st->last_compile_ok   = ok;
    st->last_compile_ms   = compile_ms;
    if (!ok) { studio_on_compile_failed(ctx, st, compile_ms, diag); return; }

    st->auto_repair_attempts = 0u;
    st->last_compile_err[0]  = '\0';
    ig_ab_end_reload(ctx);
    ig_wb_notify_guest_reloaded(st->real_wb, ++st->reload_gen, compile_ms, "studio.c", true);
    st->wb_stage_updated = true;

    ig_wb_audit_summary_t aud;
    memset(&aud, 0, sizeof(aud));
    st->last_audit_issues = ig_wb_run_stage_audit(st->real_wb, &aud) ? aud.total_issues : 0u;
    if (st->last_audit_issues > 0u) {
        snprintf(st->last_audit_err, sizeof(st->last_audit_err), "%s",
                 aud.first_issue[0] ? aud.first_issue : "Stage WCAG audit reported issues.");
    } else {
        st->last_audit_err[0] = '\0';
    }

    char ms_buf[32];
    snprintf(ms_buf, sizeof(ms_buf), "%.0f ms", compile_ms);

#if STUDIO_HAS_LOCAL_AI
    if (st->pending_tool_active && st->agent &&
        st->pending_tool_req_token == ig_agent_active_token(st->agent)) {
        char cid[96];
        snprintf(cid, sizeof(cid), "%s", st->pending_tool_call_id);
        bool is_patch = st->pending_tool_is_patch;
        st->pending_tool_active = false;
        if (st->compile_turn_idx != STUDIO_STEP_NONE && st->compile_step_idx != STUDIO_STEP_NONE) {
            ig_agent_update_step(ctx, st->agent, st->compile_turn_idx, st->compile_step_idx,
                                 IG_AGENT_STEP_DONE, is_patch ? "Patch studio.c" : "Write studio.c", ms_buf);
        }
        char wb_st[128];
        snprintf(wb_st, sizeof(wb_st), "studio.c \xC2\xB7 %.0f ms \xC2\xB7 %u %s",
                 compile_ms, (unsigned)st->last_audit_issues,
                 st->last_audit_issues == 1u ? "issue" : "issues");
        ig_wb_set_status(st->real_wb, wb_st, NULL);

        uint32_t open_pins = ig_wb_comment_open_count(st->real_wb);
        ig_str_buf_t rj;
        ig_str_buf_init(&rj, ig_alloc_default());
        char head[160];
        snprintf(head, sizeof(head),
                 "{\"ok\":true,\"compile_ms\":%.1f,\"error\":\"\",\"audit_issues\":%u,\"open_pins\":%u,\"open_pin_ids\":[",
                 compile_ms, (unsigned)st->last_audit_issues, (unsigned)open_pins);
        ig_str_buf_set_cstr(&rj, head);
        if (open_pins > 0u) {
            uint32_t total_c = ig_wb_comment_count(st->real_wb), emitted = 0u;
            for (uint32_t ci = 0u; ci < total_c; ci++) {
                ig_wb_comment_summary_t cs;
                if (ig_wb_get_comment_summary(st->real_wb, ci, &cs) && !cs.resolved) {
                    char idb[20];
                    snprintf(idb, sizeof(idb), "%s%u", emitted ? "," : "", (unsigned)cs.id);
                    ig_str_buf_append_cstr(&rj, idb);
                    emitted++;
                }
            }
        }
        ig_str_buf_append_cstr(&rj, "],\"first_issue\":");
        (void)ig_agent_json_append_escaped(&rj, st->last_audit_err);
        ig_str_buf_append_cstr(&rj, "}");
        studio_add_audit_step(ctx, st->agent, st->compile_turn_idx, st->last_audit_issues, ig_str_buf_cstr(&rj));
        studio_sync_context_and_mobile(st);
        ig_agent_tool_finish(ctx, st->agent, cid, ig_str_buf_cstr(&rj));
        ig_str_buf_free(&rj);
        return;
    }
    st->pending_tool_active = false;
#endif /* STUDIO_HAS_LOCAL_AI */

#if STUDIO_HAS_DEMOS
    studio_on_compile_guided_post(ctx, st, compile_ms, &aud, ms_buf);
#else
    if (st->agent && st->compile_turn_idx != STUDIO_STEP_NONE && st->compile_step_idx != STUDIO_STEP_NONE) {
        ig_agent_update_step(ctx, st->agent, st->compile_turn_idx, st->compile_step_idx,
                             IG_AGENT_STEP_DONE, "Compiled studio.c", ms_buf);
    }
#endif

    char wb_st[128];
    snprintf(wb_st, sizeof(wb_st), "studio.c \xC2\xB7 %.0f ms \xC2\xB7 %u %s",
             compile_ms, (unsigned)st->last_audit_issues,
             st->last_audit_issues == 1u ? "issue" : "issues");
    ig_wb_set_status(st->real_wb, wb_st, NULL);

#if STUDIO_HAS_DEMOS
    if (st->guided_wait_compile) {
        st->guided_wait_compile = false;
        if (st->guided_auto && !st->streamer.streaming) studio_schedule_next_guided_step(st);
    }
#endif
    studio_sync_context_and_mobile(st);
}

static void studio_compile_source(studio_wb_t *st, const char *src, uint32_t turn_idx, uint32_t step_idx) {
    if (!st || !st->ctx || !st->app || !st->real_wb || !src || !src[0]) return;
    ig_node_t stage = ig_wb_stage_root(st->real_wb);
    if (!ig_node_is_alive(st->ctx, stage)) return;

    uint32_t req_gen = ++st->compile_gen;
    ig_str_buf_set_cstr(&st->current_src, src);
    st->compile_turn_idx  = turn_idx;
    st->compile_step_idx  = step_idx;
    st->compile_in_flight = true;
    ig_ab_begin_reload(st->ctx);
#ifdef __wasm__
    ig_wb_set_status(st->real_wb, "Compiling studio.c via cc.wasm...", NULL);
#endif
    if (st->app->studio_compile_fn) {
        st->app->studio_compile_fn(st->ctx, st->app, st->app->studio_host_scope, stage,
                                   src, strlen(src), studio_on_compile_result, (void *)(uintptr_t)req_gen);
    } else {
        st->compile_in_flight = false;
    }
}

/* ==================== Guided Demo Frame-Paced Token Streamer (10 / 100 / 1k) ==================== */

static void studio_cancel_step_timer(studio_wb_t *st) {
    if (!st || !st->ctx) return;
    if (!ig_timer_is_null(st->step_timer)) {
        ig_timer_cancel(st->ctx, st->step_timer);
        st->step_timer = IG_TIMER_NULL;
    }
}

#if STUDIO_HAS_DEMOS
static void studio_stop_stream(studio_wb_t *st, const char *status_lbl, ig_tone_t tone, bool show_pill) {
    if (!st || !st->ctx) return;
    studio_streamer_t *sm = &st->streamer;
    if (sm->streaming && sm->phase == STUDIO_STREAM_CODE && st->agent &&
        sm->turn_idx != STUDIO_STEP_NONE && sm->code_step_idx != STUDIO_STEP_NONE) {
        ig_agent_set_step_streaming(st->ctx, st->agent, sm->turn_idx, sm->code_step_idx, false);
    }
    sm->streaming      = false;
    sm->phase          = STUDIO_STREAM_PROSE;
    sm->has_code_phase = false;
    sm->code_src       = NULL;
    sm->code_len       = 0u;
    sm->code_pos       = 0u;
    sm->pending_action = STUDIO_ACT_NONE;
    IG_BATCH(st->ctx) {
        ig_sig_set_bool(st->ctx, st->stream_active_sig, false);
        ig_sig_set_bool(st->ctx, st->telemetry_visible_sig, show_pill);
        if (status_lbl) {
            ig_sig_set_str(st->ctx, st->telemetry_sig, status_lbl);
            ig_sig_set_i32(st->ctx, st->telemetry_tone_sig, (int32_t)tone);
        }
    }
}

static void studio_step_timer_cb(ig_ctx_t *ctx, void *ud) {
    (void)ctx;
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || !st->ctx) return;
    st->step_timer = IG_TIMER_NULL;
    if (st->timer_session_gen != st->session_gen) return;

    if (st->pending_restore_full_bp && st->real_wb) {
        st->pending_restore_full_bp = false;
        ig_wb_set_breakpoint(st->real_wb, IG_WB_BP_FULL);
        uint32_t tidx = studio_active_turn_idx(st);
        ig_agent_turn_info_t ti;
        if (st->agent && tidx != STUDIO_STEP_NONE &&
            ig_agent_turn_info(st->agent, tidx, &ti) && ti.role == IG_AGENT_ASSISTANT) {
            studio_add_resize_step(st->ctx, st->agent, tidx, STUDIO_STEP_NONE, IG_WB_BP_FULL, "Full");
        }
        studio_sync_context_and_mobile(st);
        return;
    }

    if (!st->guided_auto) return;
    int32_t sid = ig_sig_get_i32(st->ctx, st->session_sig);
    if (sid < 0 || sid >= (int32_t)STUDIO_GUIDED_COUNT) return;
    const studio_session_spec_t *sess = studio_get_session((uint32_t)sid);
    if (st->guided_step < sess->step_count) {
        studio_start_guided_step(st, st->guided_step, true);
    } else {
        st->guided_auto = false;
        studio_sync_context_and_mobile(st);
    }
}

static void studio_schedule_next_guided_step(studio_wb_t *st) {
    if (!st || !st->ctx || !st->guided_auto) return;
    int32_t sid = ig_sig_get_i32(st->ctx, st->session_sig);
    if (sid < 0 || sid >= (int32_t)STUDIO_GUIDED_COUNT) { st->guided_auto = false; return; }
    const studio_session_spec_t *sess = studio_get_session((uint32_t)sid);
    if (st->guided_step >= sess->step_count) {
        st->guided_auto = false;
        studio_sync_context_and_mobile(st);
        return;
    }
    int32_t rate = ig_sig_get_i32(st->ctx, st->rate_sig);
    uint64_t delay_ms = (rate == STUDIO_RATE_10) ? 1200u : (rate == STUDIO_RATE_100 ? 900u : 220u);
    studio_cancel_step_timer(st);
    st->timer_session_gen = st->session_gen;
    st->step_timer = ig_timer_after(st->ctx, delay_ms, studio_step_timer_cb, st);
}

static void studio_execute_step_action_src(studio_wb_t *st, studio_step_action_t action,
                                           const char *src_override,
                                           uint32_t turn_idx, uint32_t step_idx) {
    if (!st || !st->ctx || !st->real_wb) return;
    switch (action) {
        case STUDIO_ACT_COMPILE_AND_AUDIT_XS:
            st->compile_pending_audit_xs = true;
            studio_compile_source(st, k_studio_build_buggy, turn_idx, step_idx);
            break;
        case STUDIO_ACT_COMPILE_FIX_AT_XS:
            st->compile_pending_fix_xs = true;
            studio_compile_source(st, k_studio_build_clean, turn_idx, step_idx);
            break;
        case STUDIO_ACT_RESTORE_FULL_BP:
            ig_wb_set_breakpoint(st->real_wb, IG_WB_BP_FULL);
            studio_add_resize_step(st->ctx, st->agent, turn_idx, step_idx, IG_WB_BP_FULL, "Full");
            studio_sync_context_and_mobile(st);
            break;
        case STUDIO_ACT_COMPILE_AB_OPEN_REVIEW:
            st->compile_pending_ab_open = true;
            studio_compile_source(st, k_studio_ab_live, turn_idx, step_idx);
            break;
        case STUDIO_ACT_AB_SELECT_A:
        case STUDIO_ACT_AB_SELECT_B: {
            int32_t opt = (action == STUDIO_ACT_AB_SELECT_A) ? 1 : 2;
            ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_REVIEW);
            (void)ig_wb_ab_select(st->real_wb, "edge_card_redesign", opt);
            st->wb_ab_selected = opt;
            ig_str_buf_t aj;
            ig_str_buf_init(&aj, ig_alloc_default());
            studio_wb_json(st->real_wb, true, false, &aj);
            studio_replace_step_code(st->ctx, st->agent, turn_idx, step_idx, IG_AGENT_STEP_DONE,
                                     opt == 1 ? "igni ctl ab-select 0 1" : "igni ctl ab-select 0 2",
                                     opt == 1 ? "Option A" : "Option B", "json", ig_str_buf_cstr(&aj));
            ig_str_buf_free(&aj);
            studio_sync_context_and_mobile(st);
            break;
        }
        case STUDIO_ACT_COMPILE_AND_DROP_PINS:
            st->compile_pending_drop_pins = true;
            studio_compile_source(st, k_studio_pins_before, turn_idx, step_idx);
            break;
        case STUDIO_ACT_COMPILE_PINS_FIX_XS:
            st->compile_pending_pins_fix = true;
            studio_compile_source(st, (src_override && src_override[0]) ? src_override : k_studio_pins_after,
                                  turn_idx, step_idx);
            break;
        case STUDIO_ACT_COMPILE_CUSTOM_CLEAN:
            studio_compile_source(st, (src_override && src_override[0]) ? src_override : k_studio_build_clean,
                                  turn_idx, step_idx);
            break;
        case STUDIO_ACT_COMPILE_AUTOFIX_FULL:
            st->compile_pending_fix_xs       = true;
            st->compile_pending_restore_full = true;
            studio_compile_source(st, k_studio_build_clean, turn_idx, step_idx);
            break;
        case STUDIO_ACT_NONE:
        default:
            break;
    }
}

static void studio_stream_enter_code_phase(studio_wb_t *st) {
    if (!st || !st->ctx || !st->agent) return;
    studio_streamer_t *sm = &st->streamer;
    if (!sm->has_code_phase || !sm->code_src || sm->code_len == 0u || sm->turn_idx == STUDIO_STEP_NONE) return;

    uint32_t sidx = ig_agent_add_step(
        st->ctx, st->agent, sm->turn_idx, IG_AGENT_STEP_ACTIVE,
        sm->code_active_lbl[0] ? sm->code_active_lbl : "Writing studio.c...",
        "live", sm->code_title[0] ? sm->code_title : "studio.c", "");
    if (sidx == STUDIO_STEP_NONE) return;

    ig_str_buf_set_cstr(&sm->code_buf, "");
    sm->phase         = STUDIO_STREAM_CODE;
    sm->code_step_idx = sidx;
    sm->code_pos      = 0u;
    ig_agent_set_step_streaming(st->ctx, st->agent, sm->turn_idx, sidx, true);
    ig_agent_set_step_code(st->ctx, st->agent, sm->turn_idx, sidx, "", true);

    if (st->real_wb) {
        ig_wb_set_status(st->real_wb,
                         sm->code_active_lbl[0] ? sm->code_active_lbl : "Writing studio.c...", NULL);
    }
}

static void studio_stream_finish_scripted(studio_wb_t *st, bool schedule_next) {
    if (!st || !st->ctx || !st->agent) return;
    studio_streamer_t *sm = &st->streamer;
    if (sm->session_gen != st->session_gen) {
        studio_stop_stream(st, NULL, IG_TONE_DEFAULT, false);
        return;
    }

    const char *src_c = ig_str_buf_cstr(&sm->script_buf);
    size_t src_len = sm->script_buf.len;
    if (src_c && sm->script_pos < src_len) {
        size_t rem = src_len - sm->script_pos;
        ig_str_buf_append(&sm->buf, src_c + sm->script_pos, rem);
        sm->script_pos = src_len;
        sm->tokens_emitted += (double)rem / 4.0;
        ig_agent_set_turn_text(st->ctx, st->agent, sm->turn_idx, ig_str_buf_cstr(&sm->buf));
    }

    const char *custom_src = sm->code_src;
    if (sm->has_code_phase && sm->code_src && sm->code_len > 0u && sm->turn_idx != STUDIO_STEP_NONE) {
        uint32_t csidx = sm->code_step_idx;
        if (sm->phase == STUDIO_STREAM_PROSE) {
            csidx = ig_agent_add_step(
                st->ctx, st->agent, sm->turn_idx, IG_AGENT_STEP_DONE,
                sm->code_final_lbl[0] ? sm->code_final_lbl : "Write studio.c",
                "Code", sm->code_title[0] ? sm->code_title : "studio.c", sm->code_src);
            if (csidx != STUDIO_STEP_NONE) {
                ig_agent_set_step_streaming(st->ctx, st->agent, sm->turn_idx, csidx, false);
                ig_agent_set_step_code(st->ctx, st->agent, sm->turn_idx, csidx, sm->code_src, true);
            }
        } else if (csidx != STUDIO_STEP_NONE) {
            if (sm->code_pos < sm->code_len) {
                size_t rem = sm->code_len - sm->code_pos;
                ig_str_buf_append(&sm->code_buf, sm->code_src + sm->code_pos, rem);
                sm->code_pos = sm->code_len;
                sm->tokens_emitted += (double)rem / 4.0;
            }
            ig_agent_set_step_code(st->ctx, st->agent, sm->turn_idx, csidx,
                                   ig_str_buf_cstr(&sm->code_buf), true);
            ig_agent_set_step_streaming(st->ctx, st->agent, sm->turn_idx, csidx, false);
            ig_agent_update_step(st->ctx, st->agent, sm->turn_idx, csidx, IG_AGENT_STEP_DONE,
                                 sm->code_final_lbl[0] ? sm->code_final_lbl : "Write studio.c", "Code");
        }
    }

    int32_t rate = ig_sig_get_i32(st->ctx, st->rate_sig);
    double tok_s = sm->measured_tok_s > 1.0 ? sm->measured_tok_s : studio_rate_target_tok_s(rate);
    char pill[64];
    studio_format_tok_rate(tok_s, pill, sizeof(pill));

    studio_step_action_t act = sm->pending_action;
    uint32_t tidx            = sm->turn_idx;
    char status_lbl[64];
    snprintf(status_lbl, sizeof(status_lbl), "%s",
             sm->status_active_lbl[0] ? sm->status_active_lbl : studio_action_active_label(act));

    studio_stop_stream(st, pill, IG_TONE_SUCCESS, true);

    if (act != STUDIO_ACT_NONE && tidx != STUDIO_STEP_NONE) {
        uint32_t status_sidx = ig_agent_add_step(st->ctx, st->agent, tidx, IG_AGENT_STEP_ACTIVE,
                                                 status_lbl, "...", NULL, NULL);
        st->guided_wait_compile = false;
        studio_execute_step_action_src(st, act, custom_src, tidx, status_sidx);
        if (studio_action_is_async_compile(act) && st->compile_in_flight) {
            st->guided_wait_compile = true;
        }
    }

    if (schedule_next && st->guided_auto) {
        if (st->compile_in_flight) {
            st->guided_wait_compile = true;
            studio_sync_context_and_mobile(st);
        } else {
            studio_schedule_next_guided_step(st);
        }
    } else {
        studio_sync_context_and_mobile(st);
    }
}

static void studio_stream_on_frame(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ctx || !st || !st->agent || !st->streamer.streaming) {
        if (st && ctx) ig_sig_set_bool(ctx, st->stream_active_sig, false);
        return;
    }
    studio_streamer_t *sm = &st->streamer;
    if (sm->session_gen != st->session_gen) {
        studio_stop_stream(st, NULL, IG_TONE_DEFAULT, false);
        return;
    }
    if (ig_theme_reduced_motion(ctx)) {
        studio_stream_finish_scripted(st, st->guided_auto);
        return;
    }

    int32_t rate = ig_sig_get_i32(ctx, st->rate_sig);
    double step_s = dt_sec;
    if (sm->last_ms <= 0.0) { sm->t0_ms = now_ms; sm->last_ms = now_ms; }
    else if (now_ms > sm->last_ms) {
        double wall_s = (now_ms - sm->last_ms) * 0.001;
        if (wall_s > step_s) step_s = wall_s;
        sm->last_ms = now_ms;
    }
    if (step_s < 0.001) step_s = 0.016;
    if (step_s > 0.250) step_s = 0.250;
    double target = studio_rate_target_tok_s(rate);
    sm->token_accum += step_s * target;
    uint32_t emit_toks = (uint32_t)sm->token_accum;
    if (emit_toks == 0u) return;
    sm->token_accum -= (double)emit_toks;

    bool is_code = (sm->phase == STUDIO_STREAM_CODE);
    const char *src_c = is_code ? sm->code_src : ig_str_buf_cstr(&sm->script_buf);
    size_t src_len    = is_code ? sm->code_len : sm->script_buf.len;
    size_t cur_pos    = is_code ? sm->code_pos : sm->script_pos;

    size_t next_pos = cur_pos + (size_t)emit_toks * 4u;
    if (next_pos > src_len) next_pos = src_len;
    while (src_c && next_pos < src_len && ((unsigned char)src_c[next_pos] & 0xC0u) == 0x80u) next_pos++;

    if (src_c && next_pos > cur_pos) {
        size_t chunk = next_pos - cur_pos;
        if (is_code) { ig_str_buf_append(&sm->code_buf, src_c + cur_pos, chunk); sm->code_pos = next_pos; }
        else         { ig_str_buf_append(&sm->buf,      src_c + cur_pos, chunk); sm->script_pos = next_pos; }
        sm->tokens_emitted += (double)chunk / 4.0;
    }

    double elapsed_s = (now_ms > sm->t0_ms) ? ((now_ms - sm->t0_ms) * 0.001) : step_s;
    double meas_tok  = (elapsed_s > 0.02) ? (sm->tokens_emitted / elapsed_s) : target;
    if (elapsed_s < 0.08 && meas_tok > target * 1.35) meas_tok = target * 1.02;
    sm->measured_tok_s = meas_tok;
    sm->last_frame_ms  = dt_sec * 1000.0;

    char pill[64];
    studio_format_tok_rate(sm->measured_tok_s, pill, sizeof(pill));

    IG_BATCH(ctx) {
        if (is_code && sm->code_step_idx != STUDIO_STEP_NONE) {
            ig_agent_set_step_code(ctx, st->agent, sm->turn_idx, sm->code_step_idx,
                                   ig_str_buf_cstr(&sm->code_buf), true);
        } else {
            ig_agent_set_turn_text(ctx, st->agent, sm->turn_idx, ig_str_buf_cstr(&sm->buf));
        }
        ig_sig_set_bool(ctx, st->telemetry_visible_sig, true);
        ig_sig_set_str(ctx, st->telemetry_sig, pill);
        ig_sig_set_i32(ctx, st->telemetry_tone_sig, (int32_t)IG_TONE_ACCENT);
    }

    if (is_code) {
        if (sm->code_pos >= sm->code_len) studio_stream_finish_scripted(st, st->guided_auto);
    } else if (sm->script_pos >= src_len) {
        if (sm->has_code_phase && sm->code_src && sm->code_len > 0u) studio_stream_enter_code_phase(st);
        else studio_stream_finish_scripted(st, st->guided_auto);
    }
}

static void studio_begin_scripted_stream(studio_wb_t *st, uint32_t turn_idx,
                                         const char *prose, const char *code_title,
                                         const char *code_tool_label, const char *code_src,
                                         studio_step_action_t action, const char *status_active_lbl) {
    if (!st || !st->ctx || !prose) return;
    studio_streamer_t *sm = &st->streamer;
    ig_str_buf_set_cstr(&sm->script_buf, prose);
    ig_str_buf_set_cstr(&sm->buf, "");
    ig_str_buf_set_cstr(&sm->code_buf, "");
    sm->streaming      = true;
    sm->phase          = STUDIO_STREAM_PROSE;
    sm->turn_idx       = turn_idx;
    sm->code_step_idx  = STUDIO_STEP_NONE;
    sm->session_gen    = st->session_gen;
    sm->script_pos     = 0u;
    sm->code_src       = (code_src && code_src[0]) ? code_src : NULL;
    sm->code_len       = sm->code_src ? strlen(sm->code_src) : 0u;
    sm->code_pos       = 0u;
    sm->has_code_phase = (sm->code_src != NULL && sm->code_len > 0u);
    snprintf(sm->code_title, sizeof(sm->code_title), "%s",
             (code_title && code_title[0]) ? code_title : "studio.c");
    snprintf(sm->code_final_lbl, sizeof(sm->code_final_lbl), "%s",
             (code_tool_label && code_tool_label[0]) ? code_tool_label : "Write studio.c");
    snprintf(sm->code_active_lbl, sizeof(sm->code_active_lbl), "%s",
             studio_active_code_label(sm->code_final_lbl));
    snprintf(sm->status_active_lbl, sizeof(sm->status_active_lbl), "%s",
             (status_active_lbl && status_active_lbl[0]) ? status_active_lbl
                                                         : studio_action_active_label(action));
    sm->t0_ms = sm->last_ms = sm->token_accum = sm->tokens_emitted = sm->measured_tok_s = 0.0;
    sm->last_frame_ms  = 0.4;
    sm->pending_action = action;

    if (ig_theme_reduced_motion(st->ctx)) {
        studio_stream_finish_scripted(st, st->guided_auto);
        return;
    }
    int32_t rate = ig_sig_get_i32(st->ctx, st->rate_sig);
    char init_pill[64];
    studio_format_tok_rate(studio_rate_target_tok_s(rate), init_pill, sizeof(init_pill));
    IG_BATCH(st->ctx) {
        ig_sig_set_bool(st->ctx, st->telemetry_visible_sig, true);
        ig_sig_set_str(st->ctx, st->telemetry_sig, init_pill);
        ig_sig_set_i32(st->ctx, st->telemetry_tone_sig, (int32_t)IG_TONE_ACCENT);
        ig_sig_set_bool(st->ctx, st->stream_active_sig, true);
    }
    studio_sync_context_and_mobile(st);
}

/* ==================== Guided Session Switching & Tool-Step Execution ==================== */

static void studio_start_guided_step(studio_wb_t *st, uint32_t step_idx, bool auto_continue) {
    if (!st || !st->ctx || !st->agent) return;
    int32_t sid = ig_sig_get_i32(st->ctx, st->session_sig);
    if (sid < 0 || sid >= (int32_t)STUDIO_GUIDED_COUNT) return;
    const studio_session_spec_t *sess = studio_get_session((uint32_t)sid);
    if (step_idx >= sess->step_count) return;

    const studio_guided_step_t *sp = &sess->steps[step_idx];
    st->guided_step = step_idx + 1u;
    st->guided_auto = auto_continue;
    if ((uint32_t)sid == STUDIO_SESS_BUILD_AUDIT) st->build_audit_ran = true;

    ig_agent_collapse_all_steps(st->ctx, st->agent);

    uint32_t tidx = STUDIO_STEP_NONE;
    uint32_t last = studio_active_turn_idx(st);
    ig_agent_turn_info_t ti;
    if (step_idx > 0u && last != STUDIO_STEP_NONE &&
        ig_agent_turn_info(st->agent, last, &ti) && ti.role == IG_AGENT_ASSISTANT) {
        tidx = last;
    } else {
        tidx = ig_agent_append_turn(st->ctx, st->agent, IG_AGENT_ASSISTANT, "");
    }

    studio_begin_scripted_stream(st, tidx, sp->prompt_or_reply,
                                 sp->code_title, sp->tool_label, sp->code_src,
                                 sp->action, studio_action_active_label(sp->action));
}
#else
static inline void studio_stop_stream(studio_wb_t *st, const char *status_lbl, ig_tone_t tone, bool show_pill) {
    (void)st; (void)status_lbl; (void)tone; (void)show_pill;
}
#endif /* STUDIO_HAS_DEMOS */

static void studio_select_session(studio_wb_t *st, uint32_t session_idx, bool auto_play, bool preserve_stage) {
    if (!st || !st->ctx || !st->real_wb || !st->agent) return;
    if (session_idx >= STUDIO_SESSION_COUNT) session_idx = 0u;
#if !STUDIO_HAS_DEMOS
    session_idx = STUDIO_SESS_NEW_CHAT;
    auto_play   = false;
#elif !STUDIO_HAS_LOCAL_AI
    if (session_idx >= STUDIO_GUIDED_COUNT) session_idx = STUDIO_SESS_BUILD_AUDIT;
#endif
#if STUDIO_HAS_DEMOS
    const studio_session_spec_t *sess = studio_get_session(session_idx);
#endif

    st->session_gen++;
    st->compile_gen++;
    st->pending_tool_active = false;
    studio_cancel_step_timer(st);
    studio_stop_stream(st, "", IG_TONE_DEFAULT, false);

    st->compile_in_flight            = false;
    st->guided_wait_compile          = false;
    st->compile_pending_audit_xs     = false;
    st->compile_pending_fix_xs       = false;
    st->compile_pending_restore_full = false;
    st->compile_pending_ab_open      = false;
    st->compile_pending_drop_pins    = false;
    st->compile_pending_pins_fix     = false;
    st->pending_restore_full_bp      = false;
    st->ai_turn_used_tools           = false;
    st->ai_status_step_idx           = STUDIO_STEP_NONE;
    st->ai_stream_step_idx           = STUDIO_STEP_NONE;
    st->auto_repair_attempts         = 0u;
    st->guided_step                  = 0u;
    st->guided_auto                  = auto_play && (session_idx < STUDIO_GUIDED_COUNT);
    st->build_audit_ran              = auto_play && (session_idx == STUDIO_SESS_BUILD_AUDIT);

    if (!preserve_stage) {
        st->wb_ab_baked          = false;
        st->wb_ab_picked         = -1;
        st->wb_ab_selected       = 0;
        st->wb_stage_updated     = false;
        st->wb_open_pins         = 0u;
        st->wb_total_pins        = 0u;
        st->last_compile_ok      = true;
        st->last_compile_err[0]  = '\0';
        st->last_audit_err[0]    = '\0';
        st->last_audit_issues    = 0u;

        ig_node_t stage = ig_wb_stage_root(st->real_wb);
        if (st->app && st->app->studio_detach_fn && ig_node_is_alive(st->ctx, stage)) {
            st->app->studio_detach_fn(st->ctx, st->app, stage);
        }
        ig_wb_set_breakpoint(st->real_wb, IG_WB_BP_FULL);
        ig_wb_clear_comments(st->real_wb);
        ig_wb_ab_clear_picks(st->real_wb);
        ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_NONE);
    }

    bool is_guided = (session_idx < STUDIO_GUIDED_COUNT);
    st->syncing_select = true;
    IG_BATCH(st->ctx) {
        ig_sig_set_i32(st->ctx, st->session_sig, (int32_t)session_idx);
        ig_sig_set_bool(st->ctx, st->is_guided_sig, is_guided);
#if STUDIO_HAS_LOCAL_AI
        if (!ig_sig_is_null(st->model_pop_open)) ig_sig_set_bool(st->ctx, st->model_pop_open, false);
#endif
    }
    st->syncing_select = false;

    /* Reset agent AFTER session_sig updates so IG_CHAT_THREAD empty-state mounts for the new session */
    ig_agent_reset(st->ctx, st->agent);

#if STUDIO_HAS_DEMOS
    if (is_guided) {
        if (auto_play) {
            ig_wb_set_status(st->real_wb, "Drafting studio.c...", NULL);
            (void)ig_agent_append_turn(st->ctx, st->agent, IG_AGENT_USER, sess->user_prompt);
            studio_start_guided_step(st, 0u, true);
        } else {
            studio_mount_default_guest(st);
            if (session_idx == STUDIO_SESS_AB_REVIEW) {
                ig_wb_set_status(st->real_wb, "Ready for A/B Review \xC2\xB7 0 issues", NULL);
            } else if (session_idx == STUDIO_SESS_REVIEW_PINS) {
                ig_wb_set_status(st->real_wb, "Ready for Review Pins \xC2\xB7 0 issues", NULL);
            }
        }
    } else
#endif
    if (!preserve_stage) {
#if STUDIO_HAS_LOCAL_AI
        studio_mount_empty_local_stage(st);
#endif
    }
    studio_sync_context_and_mobile(st);
}

#endif /* IGNI_FLAGSHIP_SITE_STUDIO_EXEC_H */
