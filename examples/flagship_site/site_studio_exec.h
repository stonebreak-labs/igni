#ifndef IGNI_FLAGSHIP_SITE_STUDIO_EXEC_H
#define IGNI_FLAGSHIP_SITE_STUDIO_EXEC_H

/* ==================== Compile + Real Workbench Stage Audit Bridge ==================== */

static void studio_first_diag_line(const char *diag, char *out, size_t cap) {
    if (!out || cap == 0u) return;
    out[0] = '\0';
    if (!diag || !diag[0]) {
        snprintf(out, cap, "C11 compilation failed");
        return;
    }
    const char *p = diag;
    while (*p == '\n' || *p == '\r' || *p == ' ') p++;
    size_t n = 0u;
    while (p[n] && p[n] != '\n' && p[n] != '\r' && n + 1u < cap) {
        out[n] = p[n];
        n++;
    }
    out[n] = '\0';
    if (!out[0]) snprintf(out, cap, "C11 compilation failed");
}

static bool studio_action_is_async_compile(studio_step_action_t action) {
    return action == STUDIO_ACT_COMPILE_AND_AUDIT_XS ||
           action == STUDIO_ACT_COMPILE_FIX_AT_XS ||
           action == STUDIO_ACT_COMPILE_AB_OPEN_REVIEW ||
           action == STUDIO_ACT_COMPILE_AND_DROP_PINS ||
           action == STUDIO_ACT_COMPILE_PINS_FIX_XS ||
           action == STUDIO_ACT_COMPILE_CUSTOM_CLEAN ||
           action == STUDIO_ACT_COMPILE_AUTOFIX_FULL;
}

static void studio_on_compile_failed(ig_ctx_t *ctx, studio_wb_t *st, double compile_ms, const char *diag) {
    snprintf(st->last_compile_err, sizeof(st->last_compile_err), "%s",
             (diag && diag[0]) ? diag : "C11 compilation failed.");
    ig_wb_set_status(st->real_wb, "Build failed", st->last_compile_err);
    char short_err[96];
    studio_first_diag_line(st->last_compile_err, short_err, sizeof(short_err));
    char step_err[128];
    snprintf(step_err, sizeof(step_err), "Compile error: %.84s", short_err);
    if (st->compile_turn_idx < st->turn_count && st->compile_step_idx < STUDIO_MAX_TOOL_STEPS) {
        studio_turn_update_step(st, st->compile_turn_idx, st->compile_step_idx,
                                STUDIO_STEP_ERROR, step_err, "error");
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

    /* Multi-turn tool-calling agent receives exact JSON compile error directly in its tool response! */
    if (st->pending_tool_active && st->pending_tool_ai_gen == st->ai_req_gen) {
        char cid[96];
        snprintf(cid, sizeof(cid), "%s", st->pending_tool_call_id);
        bool is_patch = st->pending_tool_is_patch;
        st->pending_tool_active = false;
        if (st->compile_turn_idx < st->turn_count && st->compile_step_idx < STUDIO_MAX_TOOL_STEPS) {
            char terr[128];
            snprintf(terr, sizeof(terr), "%s studio.c \xC2\xB7 compile error: %.64s",
                     is_patch ? "Patch" : "Write", short_err);
            studio_turn_update_step(st, st->compile_turn_idx, st->compile_step_idx,
                                    STUDIO_STEP_ERROR, terr, "error");
        }
        ig_str_buf_t rj;
        ig_str_buf_init(&rj, ig_alloc_default());
        char head[96];
        snprintf(head, sizeof(head), "{\"ok\":false,\"compile_ms\":%.1f,\"error\":", compile_ms);
        ig_str_buf_set_cstr(&rj, head);
        studio_json_append_escaped(&rj, st->last_compile_err);
        ig_str_buf_append_cstr(&rj, ",\"audit_issues\":0,\"first_issue\":\"\"}");
        studio_send_tool_result(st, cid, ig_str_buf_cstr(&rj));
        ig_str_buf_free(&rj);
        studio_sync_context_and_mobile(st);
        return;
    }
    st->pending_tool_active = false;

    /* Fallback for single-turn / non-tool models: feed compiler error back for up to 2 self-repair attempts */
    int32_t sid = ig_sig_get_i32(ctx, st->session_sig);
    if (sid == (int32_t)STUDIO_SESS_NEW_CHAT && st->auto_repair_attempts < 2u && !st->ai_busy) {
        st->auto_repair_attempts++;
        char rep_step[64];
        snprintf(rep_step, sizeof(rep_step), "Auto-fixing compile error (%u/2)...",
                 (unsigned)st->auto_repair_attempts);
        if (st->compile_turn_idx < st->turn_count) {
            (void)studio_turn_add_step(st, st->compile_turn_idx, STUDIO_STEP_ACTIVE,
                                       rep_step, "retry", NULL, NULL, NULL);
        }
        char repair_prompt[320];
        snprintf(repair_prompt, sizeof(repair_prompt),
                 "Fix this exact C11 compiler error in studio.c and return a complete compiling ```c ... ``` block defining void on_mount(...): %.140s",
                 short_err);
        studio_send_ai_prompt_internal(st, repair_prompt, true, true);
        return;
    }

    studio_sync_context_and_mobile(st);
}

static void studio_on_compile_guided_post(ig_ctx_t *ctx, studio_wb_t *st, const char *ms_buf) {
    ig_wb_audit_summary_t aud;
    memset(&aud, 0, sizeof(aud));

    if (st->compile_pending_audit_xs) {
        st->compile_pending_audit_xs = false;
        /* Visibly narrow real Workbench stage to XS (310px) and HOLD it there! */
        ig_wb_set_breakpoint(st->real_wb, IG_WB_BP_XS);
        if (ig_wb_run_stage_audit(st->real_wb, &aud)) {
            st->last_audit_issues = aud.total_issues;
        }
        if (st->compile_turn_idx < st->turn_count && st->compile_step_idx < STUDIO_MAX_TOOL_STEPS) {
            studio_turn_update_step(st, st->compile_turn_idx, st->compile_step_idx,
                                    STUDIO_STEP_DONE, "igni build --mod && igni ctl reload", ms_buf);
        }
        if (st->compile_turn_idx < st->turn_count) {
            (void)studio_turn_add_step(st, st->compile_turn_idx, STUDIO_STEP_DONE,
                                       "igni ctl resize 310 620", "XS", NULL, NULL, NULL);
            char aud_lbl[72];
            if (st->last_audit_issues > 0u) {
                snprintf(aud_lbl, sizeof(aud_lbl), "igni ctl audit -> %u WCAG %s",
                         (unsigned)st->last_audit_issues,
                         st->last_audit_issues == 1u ? "issue" : "issues");
                (void)studio_turn_add_step(st, st->compile_turn_idx, STUDIO_STEP_WARN,
                                           aud_lbl, "WCAG 2.2", NULL, NULL, NULL);
            } else {
                (void)studio_turn_add_step(st, st->compile_turn_idx, STUDIO_STEP_DONE,
                                           "igni ctl audit -> 0 issues", "clean", NULL, NULL, NULL);
            }
        }
    } else if (st->compile_pending_fix_xs) {
        st->compile_pending_fix_xs = false;
        /* Keep real Workbench visibly at XS while auditing the fix; Step 2 restores Full! */
        ig_wb_set_breakpoint(st->real_wb, IG_WB_BP_XS);
        if (ig_wb_run_stage_audit(st->real_wb, &aud)) {
            st->last_audit_issues = aud.total_issues;
        }
        if (st->compile_turn_idx < st->turn_count && st->compile_step_idx < STUDIO_MAX_TOOL_STEPS) {
            char bp_lbl[80];
            snprintf(bp_lbl, sizeof(bp_lbl), "igni check --stress-text -> %u %s",
                     (unsigned)st->last_audit_issues,
                     st->last_audit_issues == 1u ? "issue" : "issues");
            studio_turn_update_step(st, st->compile_turn_idx, st->compile_step_idx,
                                    st->last_audit_issues == 0u ? STUDIO_STEP_DONE : STUDIO_STEP_WARN,
                                    bp_lbl, ms_buf);
        }
        if (st->compile_pending_restore_full) {
            st->compile_pending_restore_full = false;
            st->pending_restore_full_bp = true;
            int32_t rate = ig_sig_get_i32(ctx, st->rate_sig);
            uint64_t hold_ms = (rate == STUDIO_RATE_10)  ? 1100u
                             : (rate == STUDIO_RATE_100) ? 850u : 220u;
            studio_cancel_step_timer(st);
            st->timer_session_gen = st->session_gen;
            st->step_timer = ig_timer_after(ctx, hold_ms, studio_step_timer_cb, st);
        }
    } else if (st->compile_pending_ab_open) {
        st->compile_pending_ab_open = false;
        st->wb_ab_baked = false;
        /* Open real Workbench A/B Review sidebar on Original baseline first; Step 1/2 visibly switch A -> B! */
        ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_REVIEW);
        (void)ig_wb_ab_select(st->real_wb, "edge_card_redesign", 0);
        st->wb_ab_selected = 0;
        if (st->compile_turn_idx < st->turn_count && st->compile_step_idx < STUDIO_MAX_TOOL_STEPS) {
            studio_turn_update_step(st, st->compile_turn_idx, st->compile_step_idx,
                                    STUDIO_STEP_DONE, "igni ctl ab (Original)", ms_buf);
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
        if (st->compile_turn_idx < st->turn_count && st->compile_step_idx < STUDIO_MAX_TOOL_STEPS) {
            studio_turn_update_step(st, st->compile_turn_idx, st->compile_step_idx,
                                    STUDIO_STEP_WARN, "igni ctl comments --open (2 pins)", ms_buf);
        }
    } else if (st->compile_pending_pins_fix) {
        st->compile_pending_pins_fix = false;
        /* Visibly narrow real Workbench to XS to verify wrap, then restore Full after a visible hold! */
        ig_wb_set_breakpoint(st->real_wb, IG_WB_BP_XS);
        (void)ig_wb_run_stage_audit(st->real_wb, &aud);
        st->last_audit_issues = aud.total_issues;

        uint32_t resolved_n = 0u;
        uint32_t total = ig_wb_comment_count(st->real_wb);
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

        if (st->compile_turn_idx < st->turn_count && st->compile_step_idx < STUDIO_MAX_TOOL_STEPS) {
            char comp_lbl[64];
            snprintf(comp_lbl, sizeof(comp_lbl), "igni check --stress-text -> %u %s",
                     (unsigned)st->last_audit_issues,
                     st->last_audit_issues == 1u ? "issue" : "issues");
            studio_turn_update_step(st, st->compile_turn_idx, st->compile_step_idx,
                                    st->last_audit_issues == 0u ? STUDIO_STEP_DONE : STUDIO_STEP_WARN,
                                    comp_lbl, ms_buf);
            (void)studio_turn_add_step(st, st->compile_turn_idx, STUDIO_STEP_DONE,
                                       "igni ctl resize 310 620", "XS", NULL, NULL, NULL);
            char res_lbl[72];
            if (resolved_n == 2u) {
                snprintf(res_lbl, sizeof(res_lbl), "igni ctl comment-resolve 1 2");
            } else if (resolved_n > 0u) {
                snprintf(res_lbl, sizeof(res_lbl), "igni ctl comment-resolve (%u)",
                         (unsigned)resolved_n);
            } else {
                snprintf(res_lbl, sizeof(res_lbl), "igni ctl comments --open");
            }
            (void)studio_turn_add_step(st, st->compile_turn_idx, STUDIO_STEP_DONE,
                                       res_lbl, "0 open", NULL, NULL, NULL);
        }

        /* Schedule visible timed restore back to Full width */
        st->pending_restore_full_bp = true;
        int32_t rate = ig_sig_get_i32(ctx, st->rate_sig);
        uint64_t hold_ms = (rate == STUDIO_RATE_10)  ? 1100u
                         : (rate == STUDIO_RATE_100) ? 850u : 220u;
        studio_cancel_step_timer(st);
        st->timer_session_gen = st->session_gen;
        st->step_timer = ig_timer_after(ctx, hold_ms, studio_step_timer_cb, st);
    } else if (st->compile_turn_idx < st->turn_count && st->compile_step_idx < STUDIO_MAX_TOOL_STEPS) {
        if (st->last_audit_issues > 0u) {
            studio_turn_update_step(st, st->compile_turn_idx, st->compile_step_idx,
                                    STUDIO_STEP_DONE, "igni build --mod && igni ctl reload", ms_buf);
            char aud_lbl[64];
            snprintf(aud_lbl, sizeof(aud_lbl), "igni ctl audit -> %u WCAG %s",
                     (unsigned)st->last_audit_issues,
                     st->last_audit_issues == 1u ? "issue" : "issues");
            (void)studio_turn_add_step(st, st->compile_turn_idx, STUDIO_STEP_WARN,
                                       aud_lbl, "WCAG 2.2", NULL, NULL, NULL);
        } else {
            studio_turn_update_step(st, st->compile_turn_idx, st->compile_step_idx,
                                    STUDIO_STEP_DONE, "igni build --mod && igni ctl reload", ms_buf);
            (void)studio_turn_add_step(st, st->compile_turn_idx, STUDIO_STEP_DONE,
                                       "igni ctl audit -> 0 issues", "clean", NULL, NULL, NULL);
        }
    }
}

static void studio_on_compile_result(ig_ctx_t *ctx, site_app_t *app, bool ok,
                                     double compile_ms, uint32_t bin_bytes,
                                     uint32_t lint_warnings, const char *diag, void *ud) {
    (void)bin_bytes; (void)lint_warnings;
    studio_wb_t *st = studio_wb_get(app);
    if (!ctx || !app || !st || !st->real_wb) return;

    /* Monotonic race guard: discard stale async compile results immediately! */
    uint32_t req_gen = (uint32_t)(uintptr_t)ud;
    if (req_gen != st->compile_gen) return;

    st->compile_in_flight = false;
    st->last_compile_ok   = ok;
    st->last_compile_ms   = compile_ms;

    if (!ok) {
        studio_on_compile_failed(ctx, st, compile_ms, diag);
        return;
    }

    st->auto_repair_attempts = 0u;
    st->last_compile_err[0]  = '\0';
    ig_ab_end_reload(ctx);
    ig_wb_notify_guest_reloaded(st->real_wb, ++st->reload_gen, compile_ms, "studio.c", true);
    st->wb_stage_updated = true;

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

    char ms_buf[32];
    snprintf(ms_buf, sizeof(ms_buf), "%.0f ms", compile_ms);

    /* Pending multi-turn tool call (`patch_studio_code` / `write_studio_code`) completion */
    if (st->pending_tool_active && st->pending_tool_ai_gen == st->ai_req_gen) {
        char cid[96];
        snprintf(cid, sizeof(cid), "%s", st->pending_tool_call_id);
        bool is_patch = st->pending_tool_is_patch;
        st->pending_tool_active = false;
        if (st->compile_turn_idx < st->turn_count && st->compile_step_idx < STUDIO_MAX_TOOL_STEPS) {
            char tlbl[96];
            snprintf(tlbl, sizeof(tlbl), "%s studio.c \xC2\xB7 %.0f ms \xC2\xB7 %u %s",
                     is_patch ? "Patch" : "Write", compile_ms,
                     (unsigned)st->last_audit_issues,
                     st->last_audit_issues == 1u ? "issue" : "issues");
            studio_turn_update_step(st, st->compile_turn_idx, st->compile_step_idx,
                                    st->last_audit_issues == 0u ? STUDIO_STEP_DONE : STUDIO_STEP_WARN,
                                    tlbl, ms_buf);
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
            uint32_t total_c = ig_wb_comment_count(st->real_wb);
            uint32_t emitted = 0u;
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
        studio_json_append_escaped(&rj, st->last_audit_err);
        ig_str_buf_append_cstr(&rj, "}");
        studio_send_tool_result(st, cid, ig_str_buf_cstr(&rj));
        ig_str_buf_free(&rj);

        studio_sync_context_and_mobile(st);
        studio_chat_maybe_autoscroll(st);
        return;
    }
    st->pending_tool_active = false;

    studio_on_compile_guided_post(ctx, st, ms_buf);

    char wb_st[128];
    snprintf(wb_st, sizeof(wb_st), "studio.c \xC2\xB7 %.0f ms \xC2\xB7 %u %s",
             compile_ms, (unsigned)st->last_audit_issues,
             st->last_audit_issues == 1u ? "issue" : "issues");
    ig_wb_set_status(st->real_wb, wb_st, NULL);

    if (st->guided_wait_compile) {
        st->guided_wait_compile = false;
        if (st->guided_auto && !st->streamer.streaming) {
            studio_schedule_next_guided_step(st);
        }
    }

    studio_sync_context_and_mobile(st);
    studio_chat_maybe_autoscroll(st);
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

/* ==================== Unified SSE-Style Frame-Paced Token Streamer (10 / 100 / 1k) ==================== */

static void studio_cancel_step_timer(studio_wb_t *st) {
    if (!st || !st->ctx) return;
    if (!ig_timer_is_null(st->step_timer)) {
        ig_timer_cancel(st->ctx, st->step_timer);
        st->step_timer = IG_TIMER_NULL;
    }
}

static void studio_stop_stream(studio_wb_t *st, const char *status_lbl, ig_tone_t tone, bool show_pill) {
    if (!st || !st->ctx) return;
    studio_streamer_t *sm = &st->streamer;
    if (sm->streaming && sm->phase == STUDIO_STREAM_CODE &&
        sm->turn_idx < st->turn_count && sm->code_step_idx < st->turns[sm->turn_idx].step_count) {
        studio_tool_step_t *sp = &st->turns[sm->turn_idx].steps[sm->code_step_idx];
        if (!ig_sig_is_null(sp->code_live_sig)) ig_sig_set_bool(st->ctx, sp->code_live_sig, false);
    }
    sm->streaming      = false;
    sm->is_live_sse    = false;
    sm->phase          = STUDIO_STREAM_PROSE;
    sm->has_code_phase = false;
    sm->code_src       = NULL;
    sm->code_len       = 0u;
    sm->code_pos       = 0u;
    sm->code_scroll    = IG_NODE_NULL;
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
    /* Generation guard: discard timers from previous threads */
    if (st->timer_session_gen != st->session_gen) return;

    if (st->pending_restore_full_bp && st->real_wb) {
        st->pending_restore_full_bp = false;
        ig_wb_set_breakpoint(st->real_wb, IG_WB_BP_FULL);
        if (st->turn_count > 0u && st->turns[st->turn_count - 1u].role == STUDIO_ROLE_AGENT) {
            (void)studio_turn_add_step(st, st->turn_count - 1u, STUDIO_STEP_DONE,
                                       "igni ctl resize 1280 720", "Full", NULL, NULL, NULL);
        }
        studio_sync_context_and_mobile(st);
        studio_chat_maybe_autoscroll(st);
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
    if (sid < 0 || sid >= (int32_t)STUDIO_GUIDED_COUNT) {
        st->guided_auto = false;
        return;
    }
    const studio_session_spec_t *sess = studio_get_session((uint32_t)sid);
    if (st->guided_step >= sess->step_count) {
        st->guided_auto = false;
        studio_sync_context_and_mobile(st);
        return;
    }
    int32_t rate = ig_sig_get_i32(st->ctx, st->rate_sig);
    /* Generous visible hold so the user literally sees XS narrow / A/B Original -> Option A -> Option B! */
    uint64_t delay_ms = (rate == STUDIO_RATE_10)  ? 1200u
                      : (rate == STUDIO_RATE_100) ? 900u : 220u;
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
            if (turn_idx < st->turn_count && step_idx < STUDIO_MAX_TOOL_STEPS) {
                studio_turn_update_step(st, turn_idx, step_idx, STUDIO_STEP_DONE,
                                        "igni ctl resize 1280 720", "Full");
            }
            studio_sync_context_and_mobile(st);
            break;
        case STUDIO_ACT_COMPILE_AB_OPEN_REVIEW:
            st->compile_pending_ab_open = true;
            studio_compile_source(st, k_studio_ab_live, turn_idx, step_idx);
            break;
        case STUDIO_ACT_AB_SELECT_A:
            ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_REVIEW);
            (void)ig_wb_ab_select(st->real_wb, "edge_card_redesign", 1);
            st->wb_ab_selected = 1;
            if (turn_idx < st->turn_count && step_idx < STUDIO_MAX_TOOL_STEPS) {
                studio_turn_update_step(st, turn_idx, step_idx, STUDIO_STEP_DONE,
                                        "igni ctl ab-select 0 1", "Option A");
            }
            studio_sync_context_and_mobile(st);
            break;
        case STUDIO_ACT_AB_SELECT_B:
            ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_REVIEW);
            (void)ig_wb_ab_select(st->real_wb, "edge_card_redesign", 2);
            st->wb_ab_selected = 2;
            if (turn_idx < st->turn_count && step_idx < STUDIO_MAX_TOOL_STEPS) {
                studio_turn_update_step(st, turn_idx, step_idx, STUDIO_STEP_DONE,
                                        "igni ctl ab-select 0 2", "Option B");
            }
            studio_sync_context_and_mobile(st);
            break;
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
    if (!st || !st->ctx) return;
    studio_streamer_t *sm = &st->streamer;
    if (!sm->has_code_phase || !sm->code_src || sm->code_len == 0u) return;
    if (sm->turn_idx >= st->turn_count) return;

    uint32_t sidx = studio_turn_add_step(
        st, sm->turn_idx, STUDIO_STEP_ACTIVE,
        sm->code_active_lbl[0] ? sm->code_active_lbl : "Writing studio.c...",
        "live",
        sm->code_title[0] ? sm->code_title : "studio.c",
        sm->code_src, NULL);
    if (sidx >= STUDIO_MAX_TOOL_STEPS) return;

    studio_tool_step_t *sp = &st->turns[sm->turn_idx].steps[sidx];
    ig_str_buf_set_cstr(&sm->code_buf, "");
    sm->phase         = STUDIO_STREAM_CODE;
    sm->code_step_idx = sidx;
    sm->code_pos      = 0u;
    sm->code_scroll   = IG_NODE_NULL;

    IG_BATCH(st->ctx) {
        ig_sig_set_str(st->ctx, sp->code_text_sig, "");
        ig_sig_set_bool(st->ctx, sp->code_live_sig, true);
        ig_sig_set_bool(st->ctx, sp->code_open_sig, true);
    }
    if (st->real_wb) {
        ig_wb_set_status(st->real_wb,
                         sm->code_active_lbl[0] ? sm->code_active_lbl : "Writing studio.c...", NULL);
    }
    studio_chat_maybe_autoscroll(st);
}

static void studio_stream_finish_scripted(studio_wb_t *st, bool schedule_next) {
    if (!st || !st->ctx) return;
    studio_streamer_t *sm = &st->streamer;
    if (sm->session_gen != st->session_gen) {
        studio_stop_stream(st, NULL, IG_TONE_DEFAULT, false);
        return;
    }

    /* 1. Flush any remaining prose bytes */
    const char *src_c = ig_str_buf_cstr(&sm->script_buf);
    size_t src_len = sm->script_buf.len;
    if (src_c && sm->script_pos < src_len) {
        size_t rem = src_len - sm->script_pos;
        ig_str_buf_append(&sm->buf, src_c + sm->script_pos, rem);
        sm->script_pos = src_len;
        sm->tokens_emitted += (double)rem / 4.0;
        if (sm->turn_idx < st->turn_count) {
            ig_sig_set_str(st->ctx, st->turns[sm->turn_idx].text_sig, ig_str_buf_cstr(&sm->buf));
        }
    }

    /* 2. Finalize or instantly mount code tool step (e.g. reduced-motion flush) */
    const char *custom_src = sm->code_src;
    if (sm->has_code_phase && sm->code_src && sm->code_len > 0u && sm->turn_idx < st->turn_count) {
        uint32_t csidx = sm->code_step_idx;
        if (sm->phase == STUDIO_STREAM_PROSE) {
            csidx = studio_turn_add_step(
                st, sm->turn_idx, STUDIO_STEP_DONE,
                sm->code_final_lbl[0] ? sm->code_final_lbl : "Write studio.c",
                "Code",
                sm->code_title[0] ? sm->code_title : "studio.c",
                sm->code_src, NULL);
            if (csidx < st->turns[sm->turn_idx].step_count) {
                studio_tool_step_t *sp = &st->turns[sm->turn_idx].steps[csidx];
                IG_BATCH(st->ctx) {
                    ig_sig_set_str(st->ctx, sp->code_text_sig, sm->code_src);
                    ig_sig_set_bool(st->ctx, sp->code_live_sig, false);
                    ig_sig_set_bool(st->ctx, sp->code_open_sig, true);
                }
            }
        } else if (csidx < st->turns[sm->turn_idx].step_count) {
            if (sm->code_pos < sm->code_len) {
                size_t rem = sm->code_len - sm->code_pos;
                ig_str_buf_append(&sm->code_buf, sm->code_src + sm->code_pos, rem);
                sm->code_pos = sm->code_len;
                sm->tokens_emitted += (double)rem / 4.0;
            }
            studio_tool_step_t *sp = &st->turns[sm->turn_idx].steps[csidx];
            IG_BATCH(st->ctx) {
                ig_sig_set_str(st->ctx, sp->code_text_sig, ig_str_buf_cstr(&sm->code_buf));
                ig_sig_set_i32(st->ctx, sp->status_sig, (int32_t)STUDIO_STEP_DONE);
                ig_sig_set_str(st->ctx, sp->label_sig,
                               sm->code_final_lbl[0] ? sm->code_final_lbl : "Write studio.c");
                ig_sig_set_str(st->ctx, sp->metric_sig, "Code");
                ig_sig_set_bool(st->ctx, sp->code_live_sig, false);
            }
        }
    }

    int32_t rate = ig_sig_get_i32(st->ctx, st->rate_sig);
    double tok_s = sm->measured_tok_s > 1.0 ? sm->measured_tok_s : studio_rate_target_tok_s(rate);
    double fms   = sm->last_frame_ms > 0.05 ? sm->last_frame_ms : 0.4;
    char pill[64];
    studio_format_tok_rate(tok_s, fms, false, pill, sizeof(pill));

    studio_step_action_t act = sm->pending_action;
    uint32_t tidx            = sm->turn_idx;
    char status_lbl[64];
    snprintf(status_lbl, sizeof(status_lbl), "%s",
             sm->status_active_lbl[0] ? sm->status_active_lbl : studio_action_active_label(act));

    studio_stop_stream(st, pill, IG_TONE_SUCCESS, true);

    /* 3. Now add the compile/audit status step and execute the real Workbench action! */
    if (act != STUDIO_ACT_NONE && tidx < st->turn_count) {
        uint32_t status_sidx = studio_turn_add_step(st, tidx, STUDIO_STEP_ACTIVE,
                                                    status_lbl, "...", NULL, NULL, NULL);
        st->guided_wait_compile = false;
        studio_execute_step_action_src(st, act, custom_src, tidx, status_sidx);
        if (studio_action_is_async_compile(act) && st->compile_in_flight) {
            st->guided_wait_compile = true;
        }
    }
    studio_chat_maybe_autoscroll(st);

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
    if (!ctx || !st || !st->streamer.streaming) {
        if (st && ctx) ig_sig_set_bool(ctx, st->stream_active_sig, false);
        return;
    }
    studio_streamer_t *sm = &st->streamer;
    if (sm->session_gen != st->session_gen) {
        studio_stop_stream(st, NULL, IG_TONE_DEFAULT, false);
        return;
    }

    if (sm->is_live_sse) {
        double elapsed_s = (now_ms - sm->t0_ms) * 0.001;
        if (elapsed_s > 0.05 && sm->tokens_emitted > 0.0) {
            sm->measured_tok_s = sm->tokens_emitted / elapsed_s;
            char pill[64];
            studio_format_tok_rate(sm->measured_tok_s, dt_sec * 1000.0, true, pill, sizeof(pill));
            ig_sig_set_str(ctx, st->telemetry_sig, pill);
        }
        return;
    }

    if (ig_theme_reduced_motion(ctx)) {
        studio_stream_finish_scripted(st, st->guided_auto);
        return;
    }

    int32_t rate = ig_sig_get_i32(ctx, st->rate_sig);
    double step_s = dt_sec;
    if (sm->last_ms <= 0.0) {
        sm->t0_ms   = now_ms;
        sm->last_ms = now_ms;
    } else if (now_ms > sm->last_ms) {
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

    /* Convert tokens (~4 UTF-8 bytes/token) to clean UTF-8 byte boundary */
    size_t want_bytes = (size_t)emit_toks * 4u;
    size_t next_pos   = cur_pos + want_bytes;
    if (next_pos > src_len) next_pos = src_len;
    while (src_c && next_pos < src_len && ((unsigned char)src_c[next_pos] & 0xC0u) == 0x80u) {
        next_pos++;
    }

    if (src_c && next_pos > cur_pos) {
        size_t chunk = next_pos - cur_pos;
        if (is_code) {
            ig_str_buf_append(&sm->code_buf, src_c + cur_pos, chunk);
            sm->code_pos = next_pos;
        } else {
            ig_str_buf_append(&sm->buf, src_c + cur_pos, chunk);
            sm->script_pos = next_pos;
        }
        sm->tokens_emitted += (double)chunk / 4.0;
    }

    double frame_ms  = dt_sec * 1000.0;
    double elapsed_s = (now_ms > sm->t0_ms) ? ((now_ms - sm->t0_ms) * 0.001) : step_s;
    double meas_tok  = (elapsed_s > 0.02) ? (sm->tokens_emitted / elapsed_s) : target;
    if (elapsed_s < 0.08 && meas_tok > target * 1.35) meas_tok = target * 1.02;
    sm->measured_tok_s = meas_tok;
    sm->last_frame_ms  = frame_ms > 0.1 ? (frame_ms < 25.0 ? frame_ms : 16.6) : 0.4;

    char pill[64];
    studio_format_tok_rate(sm->measured_tok_s, sm->last_frame_ms, false, pill, sizeof(pill));

    IG_BATCH(ctx) {
        if (is_code) {
            if (sm->turn_idx < st->turn_count &&
                sm->code_step_idx < st->turns[sm->turn_idx].step_count) {
                ig_sig_set_str(ctx, st->turns[sm->turn_idx].steps[sm->code_step_idx].code_text_sig,
                               ig_str_buf_cstr(&sm->code_buf));
            }
        } else if (sm->turn_idx < st->turn_count) {
            ig_sig_set_str(ctx, st->turns[sm->turn_idx].text_sig, ig_str_buf_cstr(&sm->buf));
        }
        ig_sig_set_bool(ctx, st->telemetry_visible_sig, true);
        ig_sig_set_str(ctx, st->telemetry_sig, pill);
        ig_sig_set_i32(ctx, st->telemetry_tone_sig, (int32_t)IG_TONE_ACCENT);
    }
    if (is_code) studio_code_maybe_autoscroll(st);
    studio_chat_maybe_autoscroll(st);

    if (is_code) {
        if (sm->code_pos >= sm->code_len) {
            studio_stream_finish_scripted(st, st->guided_auto);
        }
    } else if (sm->script_pos >= src_len) {
        if (sm->has_code_phase && sm->code_src && sm->code_len > 0u) {
            studio_stream_enter_code_phase(st);
        } else {
            studio_stream_finish_scripted(st, st->guided_auto);
        }
    }
}

static void studio_begin_scripted_stream(studio_wb_t *st, uint32_t turn_idx,
                                         const char *prose,
                                         const char *code_title,
                                         const char *code_tool_label,
                                         const char *code_src,
                                         studio_step_action_t action,
                                         const char *status_active_lbl) {
    if (!st || !st->ctx || !prose) return;
    studio_streamer_t *sm = &st->streamer;
    /* Copy prose into owned script_buf so stack-formatted strings never dangle across frames! */
    ig_str_buf_set_cstr(&sm->script_buf, prose);
    ig_str_buf_set_cstr(&sm->buf, "");
    ig_str_buf_set_cstr(&sm->code_buf, "");
    sm->streaming      = true;
    sm->is_live_sse    = false;
    sm->phase          = STUDIO_STREAM_PROSE;
    sm->turn_idx       = turn_idx;
    sm->code_step_idx  = STUDIO_MAX_TOOL_STEPS;
    sm->session_gen    = st->session_gen;
    sm->script_pos     = 0u;
    sm->code_src       = (code_src && code_src[0]) ? code_src : NULL;
    sm->code_len       = sm->code_src ? strlen(sm->code_src) : 0u;
    sm->code_pos       = 0u;
    sm->code_scroll    = IG_NODE_NULL;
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
    sm->t0_ms          = 0.0;
    sm->last_ms        = 0.0;
    sm->token_accum    = 0.0;
    sm->tokens_emitted = 0.0;
    sm->last_frame_ms  = 0.4;
    sm->measured_tok_s = 0.0;
    sm->pending_action = action;

    if (ig_theme_reduced_motion(st->ctx)) {
        studio_stream_finish_scripted(st, st->guided_auto);
        return;
    }
    int32_t rate = ig_sig_get_i32(st->ctx, st->rate_sig);
    char init_pill[64];
    studio_format_tok_rate(studio_rate_target_tok_s(rate), 0.4, false, init_pill, sizeof(init_pill));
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
    if (!st || !st->ctx) return;
    int32_t sid = ig_sig_get_i32(st->ctx, st->session_sig);
    if (sid < 0 || sid >= (int32_t)STUDIO_GUIDED_COUNT) return;
    const studio_session_spec_t *sess = studio_get_session((uint32_t)sid);
    if (step_idx >= sess->step_count) return;

    const studio_guided_step_t *sp = &sess->steps[step_idx];
    st->guided_step = step_idx + 1u;
    st->guided_auto = auto_continue;
    if ((uint32_t)sid == STUDIO_SESS_BUILD_AUDIT) st->build_audit_ran = true;

    /* Collapse any previously expanded code block cleanly when starting the next step */
    studio_collapse_open_code_steps(st);

    /* Append subsequent steps of the same guided turn cleanly into the active Agent turn */
    uint32_t tidx;
    if (step_idx > 0u && st->turn_count > 0u && st->turns[st->turn_count - 1u].role == STUDIO_ROLE_AGENT) {
        tidx = st->turn_count - 1u;
    } else {
        tidx = studio_turn_append(st, STUDIO_ROLE_AGENT, "");
    }

    studio_begin_scripted_stream(st, tidx, sp->prompt_or_reply,
                                 sp->code_title, sp->tool_label, sp->code_src,
                                 sp->action, studio_action_active_label(sp->action));
}

static void studio_select_session(studio_wb_t *st, uint32_t session_idx, bool auto_play, bool preserve_stage) {
    if (!st || !st->ctx || !st->real_wb) return;
    if (session_idx >= STUDIO_SESSION_COUNT) session_idx = 0u;
    const studio_session_spec_t *sess = studio_get_session(session_idx);

    /* Bulletproof race cancellation across threads, timers, streams, compiles & AI requests */
    st->session_gen++;
    st->compile_gen++;
    st->ai_req_gen++;
    st->pending_tool_active = false;
    studio_cancel_step_timer(st);
    studio_stop_stream(st, "", IG_TONE_DEFAULT, false);

    if (st->ai_busy) {
        if (st->app && st->app->studio_ai_send_fn) {
            st->app->studio_ai_send_fn(STUDIO_AI_OP_CANCEL, "", 0u);
        }
        st->ai_busy = false;
        IG_BATCH(st->ctx) {
            ig_sig_set_bool(st->ctx, st->ai_busy_sig, false);
            ig_sig_set_str(st->ctx, st->ai_send_label_sig, "Send");
        }
    }

    st->compile_in_flight            = false;
    st->guided_wait_compile          = false;
    st->compile_pending_audit_xs     = false;
    st->compile_pending_fix_xs       = false;
    st->compile_pending_restore_full = false;
    st->compile_pending_ab_open      = false;
    st->compile_pending_drop_pins    = false;
    st->compile_pending_pins_fix     = false;
    st->pending_restore_full_bp      = false;
    st->pending_tool_active          = false;
    st->ai_turn_used_tools        = false;
    st->ai_need_prose_sep         = false;
    st->auto_repair_attempts      = 0u;
    st->guided_step               = 0u;
    st->guided_auto               = auto_play && (session_idx < STUDIO_GUIDED_COUNT);
    st->build_audit_ran           = auto_play && (session_idx == STUDIO_SESS_BUILD_AUDIT);
    st->chat_pinned_bottom        = true;

    /* Reset JS multi-turn messages[] when starting a fresh Local AI Chat (NOT when preserving stage) */
    if (session_idx == STUDIO_SESS_NEW_CHAT && !preserve_stage && st->app && st->app->studio_ai_send_fn) {
        st->app->studio_ai_send_fn(STUDIO_AI_OP_CANCEL, "reset", 5u);
    }

    studio_turns_clear(st);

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
        ig_sig_set_bool(st->ctx, st->model_pop_open, false);
    }
    st->syncing_select = false;

    if (is_guided) {
        if (auto_play) {
            ig_wb_set_status(st->real_wb, "Drafting studio.c...", NULL);
            (void)studio_turn_append(st, STUDIO_ROLE_USER, sess->user_prompt);
            studio_start_guided_step(st, 0u, true);
        } else {
            /* Fresh, clean ready state — ZERO auto-play, ZERO timers, ZERO token streaming until Start Demo! */
            studio_mount_default_guest(st);
            if (session_idx == STUDIO_SESS_AB_REVIEW) {
                ig_wb_set_status(st->real_wb, "Ready for A/B Review \xC2\xB7 0 issues", NULL);
            } else if (session_idx == STUDIO_SESS_REVIEW_PINS) {
                ig_wb_set_status(st->real_wb, "Ready for Review Pins \xC2\xB7 0 issues", NULL);
            }
        }
    } else if (!preserve_stage) {
        studio_mount_default_guest(st);
    }
    studio_sync_context_and_mobile(st);
}

#endif /* IGNI_FLAGSHIP_SITE_STUDIO_EXEC_H */
