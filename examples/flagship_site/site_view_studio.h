#ifndef IGNI_FLAGSHIP_SITE_VIEW_STUDIO_H
#define IGNI_FLAGSHIP_SITE_VIEW_STUDIO_H

#include "site_state.h"
#include "site_studio_demos.h"
#include "site_studio_ai.h"

/* ==================== Section 6: Agentic UI Studio (#/studio) ====================
 *
 * Calm, Antigravity / Claude Code-grade 2-pane Agentic Coding Harness:
 *   - Left (~34% on >= LG):
 *       * ONE slim 1-row top bar: Chat Thread IG_SELECT + '+' New Chat icon + Demo Replay
 *       * Clean borderless Agent turns with inline clickable tool-step timelines
 *         (expandable read-only syntax-highlighted C11 IG_CODE_BLOCK, zero permanent editor!)
 *       * Mode-adaptive footer:
 *           - Demo threads: ONE contextual CTA at checkpoints (Bake Option X / Fix N pins)
 *             + sleek 1-line Stream (tok/s) strip (10 | 100 | 1k) + 'Local AI ->'
 *           - Local AI Chat: real multi-turn tool-calling prompt composer + Model Picker IG_POPOVER
 *   - Right (~66% on >= LG): 100% REAL shared Igni Workbench (`ig_wb_mount`, embedded=true)
 *   - Narrow / Mobile (< LG): Clean 2-tab top switcher (`Agent` | `Workbench · ...`)
 */

/* Forward declarations */
static void studio_compile_source(studio_wb_t *st, const char *src, uint32_t turn_idx, uint32_t step_idx);
static void studio_execute_step_action(studio_wb_t *st, studio_step_action_t action,
                                       uint32_t turn_idx, uint32_t step_idx);
static void studio_start_guided_step(studio_wb_t *st, uint32_t step_idx, bool auto_continue);
static void studio_cancel_step_timer(studio_wb_t *st);
static void studio_stop_stream(studio_wb_t *st, const char *status_lbl, ig_tone_t tone, bool show_pill);
static void studio_sync_panes_visibility(studio_wb_t *st);
static void studio_select_session(studio_wb_t *st, uint32_t session_idx, bool auto_play, bool preserve_stage);
static void studio_step_timer_cb(ig_ctx_t *ctx, void *ud);
static void studio_send_ai_prompt_internal(studio_wb_t *st, const char *prompt_override,
                                           bool include_wb_ctx, bool is_auto_repair);
static void studio_send_tool_result(studio_wb_t *st, const char *call_id, const char *result_json);
static void studio_handle_tool_call(studio_wb_t *st, const char *payload, uint32_t len);
static void studio_on_start_demo_click(ig_ev_t *ev, void *ud);

static void studio_hairline(ig_ctx_t *ctx) {
    (void)ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .no_shrink = true },
        .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
    });
}

/* ==================== Real Shared Workbench Host Callbacks ==================== */

static bool studio_real_wb_tick_bridge(void *wb_raw, float dt_sec) {
    ig_wb_t *wb = (ig_wb_t *)wb_raw;
    return wb ? ig_wb_tick(wb, dt_sec) : false;
}

static double studio_wb_now_ms(void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    return (st && st->ctx) ? site_now_ms_f64(st->ctx) : 0.0;
}

static bool studio_wb_on_reload_req(void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || !st->ctx) return false;
    const char *src = ig_str_buf_cstr(&st->current_src);
    if (!src || !src[0]) src = k_studio_build_clean;
    uint32_t tidx = st->turn_count > 0u ? (st->turn_count - 1u) : 0u;
    studio_compile_source(st, src, tidx, STUDIO_MAX_TOOL_STEPS);
    return true;
}

static void studio_wb_on_comments_changed(ig_wb_t *wb, uint32_t open_count, uint32_t total_count, void *ud) {
    (void)wb;
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || !st->ctx) return;
    st->wb_open_pins  = open_count;
    st->wb_total_pins = total_count;
    studio_sync_context_and_mobile(st);
}

static void studio_wb_on_ab_changed(ig_wb_t *wb, uint32_t item_idx, int32_t selected_opt,
                                    int32_t picked_opt, void *ud) {
    (void)wb; (void)item_idx;
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || !st->ctx) return;
    st->wb_ab_selected = selected_opt;
    st->wb_ab_picked   = picked_opt;
    if (picked_opt >= 0) st->wb_ab_baked = false;
    studio_sync_context_and_mobile(st);
}

/* ==================== Chat Auto-Scroll (Only While Pinned to Bottom) ==================== */

static void studio_chat_maybe_autoscroll(studio_wb_t *st) {
    if (!st || !st->ctx || !st->chat_pinned_bottom) return;
    if (!ig_node_is_alive(st->ctx, st->chat_scroll)) return;
    const ig_layout_out_t *ro = ig_node_get_rect_out(st->ctx, st->chat_scroll);
    if (!ro) return;
    float max_y = ro->content_h - ro->rect.h;
    if (max_y < 0.0f) max_y = 0.0f;
    ig_node_set_scroll(st->ctx, st->chat_scroll, 0.0f, max_y);
}

static void studio_on_chat_scroll(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st || !ig_node_is_alive(ev->ctx, st->chat_scroll)) return;
    const ig_layout_out_t *ro = ig_node_get_rect_out(ev->ctx, st->chat_scroll);
    if (!ro) return;
    float max_y = ro->content_h - ro->rect.h;
    if (max_y <= 0.0f) {
        st->chat_pinned_bottom = true;
    } else {
        st->chat_pinned_bottom = (ro->scroll_y >= max_y - 24.0f);
    }
}

/* ==================== 0ms Default Clean Telemetry Stage Guest ==================== */

typedef struct {
    ig_sig_f32_t  load;
    ig_sig_bool_t turbo;
    ig_sig_bool_t thermal_cap;
    ig_sig_i32_t  pulses;
    ig_sig_t      readout;
    ig_sig_t      badge_txt;
    ig_sig_t      badge_tone;
} studio_def_dash_t;

static void studio_def_on_boost(ig_ev_t *ev, void *ud) {
    studio_def_dash_t *s = (studio_def_dash_t *)ud;
    IG_BATCH(ev->ctx) {
        float v = ig_get(ev->ctx, s->load) + 0.10f;
        ig_set(ev->ctx, s->load, v > 1.0f ? 1.0f : v);
        ig_set(ev->ctx, s->pulses, ig_get(ev->ctx, s->pulses) + 1);
    }
}

static void studio_def_on_reset(ig_ev_t *ev, void *ud) {
    studio_def_dash_t *s = (studio_def_dash_t *)ud;
    IG_BATCH(ev->ctx) {
        ig_set(ev->ctx, s->load, 0.58f);
        ig_set(ev->ctx, s->turbo, false);
        ig_set(ev->ctx, s->pulses, 0);
    }
}

static void studio_def_fmt_readout(ig_ctx_t *c, ig_str_buf_t *b, void *u) {
    studio_def_dash_t *s = (studio_def_dash_t *)u;
    int pct_v = (int)(ig_get(c, s->load) * 100.0f + 0.5f);
    ig_str_fmt(b, "Load: %d%% | Turbo: %s | Cap: %s | Events: %d",
               pct_v,
               ig_get(c, s->turbo) ? "On" : "Off",
               ig_get(c, s->thermal_cap) ? "85C" : "Off",
               ig_get(c, s->pulses));
}

static void studio_def_fmt_badge(ig_ctx_t *c, ig_str_buf_t *b, void *u) {
    float v = ig_get(c, ((studio_def_dash_t *)u)->load);
    ig_str_fmt(b, v >= 0.85f ? "Peak" : (v >= 0.45f ? "Nominal" : "Idle"));
}

static int32_t studio_def_calc_tone(ig_ctx_t *c, void *u) {
    float v = ig_get(c, ((studio_def_dash_t *)u)->load);
    if (v >= 0.85f) return (int32_t)IG_TONE_WARNING;
    if (v >= 0.45f) return (int32_t)IG_TONE_SUCCESS;
    return (int32_t)IG_TONE_ACCENT;
}

static void studio_mount_default_guest(studio_wb_t *st) {
    if (!st || !st->ctx || !st->app || !st->real_wb) return;
    ig_ctx_t *ctx = st->ctx;
    site_app_t *app = st->app;
    ig_node_t stage = ig_wb_stage_root(st->real_wb);
    if (!ig_node_is_alive(ctx, stage)) return;

    /* Invalidate any in-flight async compile before mounting clean default guest */
    st->compile_gen++;
    ig_ab_begin_reload(ctx);
    if (app->studio_detach_fn) {
        app->studio_detach_fn(ctx, app, stage);
    }
    app->studio_guest_host_scope = app->studio_host_scope;
    app->studio_guest_root       = stage;
    ig_scope_t parent_sc = ig_scope_is_alive(ctx, app->studio_host_scope)
                         ? app->studio_host_scope : ig_scope_current(ctx);
    app->studio_guest_scope = ig_scope_create(ctx, parent_sc);
    ig_scope_push(ctx, app->studio_guest_scope);
    app->studio_guest_scope_pushed = true;

    studio_def_dash_t *s = (studio_def_dash_t *)ig_scope_calloc(ctx, 1u, sizeof(*s));
    if (s) {
        s->load        = ig_tsig_f32(ctx, 0.58f);
        s->turbo       = ig_tsig_bool(ctx, false);
        s->thermal_cap = ig_tsig_bool(ctx, true);
        s->pulses      = ig_tsig_i32(ctx, 2);
        s->readout     = ig_memo_str(ctx, studio_def_fmt_readout, s);
        s->badge_txt   = ig_memo_str(ctx, studio_def_fmt_badge, s);
        s->badge_tone  = ig_memo_i32(ctx, studio_def_calc_tone, s);
        IG_MOUNT(ctx, stage) {
            IG_CARD(&(ig_card_t){ .title = "GPU Telemetry Card", .elev = IG_ELEV_1, .gap = ig_rem(0.65f) }) {
                IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                    .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.45f) }) {
                    IG_BADGE(&(ig_badge_t){ .label_sig = s->badge_txt, .tone_sig = s->badge_tone });
                    IG_TEXT_BIND(s->readout, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true, .wrap = true,
                    });
                }
                IG_SLIDER(&(ig_slider_t){ .label = "GPU Frame Load", .value = s->load.sig,
                                          .min_val = 0.0f, .max_val = 1.0f, .step = 0.01f });
                IG_PROGRESS_BAR(&(ig_progress_t){ .label = "Thermal Headroom", .value = s->load.sig, .tone = IG_TONE_ACCENT });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.85f), .wrap = true, .align_y = IG_CENTER }) {
                    IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = "Turbo Clocks", .checked = s->turbo.sig });
                    IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = "Thermal Cap", .checked = s->thermal_cap.sig });
                }
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){ .label = "Boost +10%", .icon = IG_ICON_ZAP,
                                           .variant = IG_BTN_SOLID, .on_click = studio_def_on_boost, .ud = s });
                    IG_BUTTON(&(ig_btn_t){ .label = "Reset Panel", .variant = IG_BTN_SURFACE,
                                           .on_click = studio_def_on_reset, .ud = s });
                }
            }
        }
    }

    if (app->studio_guest_scope_pushed) {
        ig_scope_pop(ctx);
        app->studio_guest_scope_pushed = false;
    }
    ig_ab_end_reload(ctx);
    ig_str_buf_set_cstr(&st->current_src, k_studio_build_clean);

    ig_wb_audit_summary_t aud;
    st->last_compile_ok      = true;
    st->last_compile_ms      = 0.0;
    st->last_compile_err[0]  = '\0';
    st->last_audit_err[0]    = '\0';
    st->last_audit_issues    = ig_wb_run_stage_audit(st->real_wb, &aud) ? aud.total_issues : 0u;
    st->wb_stage_updated  = false;
    ig_wb_notify_guest_reloaded(st->real_wb, ++st->reload_gen, 0.2, "GPU Telemetry Card", false);
    ig_wb_set_status(st->real_wb, "GPU Telemetry Card \xC2\xB7 0 issues", NULL);
    studio_sync_context_and_mobile(st);
}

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

static void studio_on_compile_result(ig_ctx_t *ctx, site_app_t *app, bool ok,
                                     double compile_ms, uint32_t bin_bytes,
                                     uint32_t lint_warnings, const char *diag, void *ud) {
    (void)bin_bytes; (void)lint_warnings;
    studio_wb_t *st = studio_wb_get(app);
    if (!ctx || !app || !st || !st->real_wb) return;

    /* Monotonic race guard: discard stale async compile results immediately! */
    uint32_t req_gen = (uint32_t)(uintptr_t)ud;
    if (req_gen != st->compile_gen) return;

    st->last_compile_ok = ok;
    st->last_compile_ms = compile_ms;

    if (!ok) {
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
        st->compile_pending_audit_xs  = false;
        st->compile_pending_fix_xs    = false;
        st->compile_pending_ab_open   = false;
        st->compile_pending_drop_pins = false;
        st->compile_pending_pins_fix  = false;
        st->pending_restore_full_bp   = false;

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

        ig_str_buf_t rj;
        ig_str_buf_init(&rj, ig_alloc_default());
        char head[128];
        snprintf(head, sizeof(head),
                 "{\"ok\":true,\"compile_ms\":%.1f,\"error\":\"\",\"audit_issues\":%u,\"first_issue\":",
                 compile_ms, (unsigned)st->last_audit_issues);
        ig_str_buf_set_cstr(&rj, head);
        studio_json_append_escaped(&rj, st->last_audit_err);
        ig_str_buf_append_cstr(&rj, "}");
        studio_send_tool_result(st, cid, ig_str_buf_cstr(&rj));
        ig_str_buf_free(&rj);

        studio_sync_context_and_mobile(st);
        studio_chat_maybe_autoscroll(st);
        return;
    }
    st->pending_tool_active = false;

    /* Post-compile guided actions driven visibly against the REAL shared Workbench */
    if (st->compile_pending_audit_xs) {
        st->compile_pending_audit_xs = false;
        /* Visibly narrow real Workbench stage to XS (310px) and HOLD it there! */
        ig_wb_set_breakpoint(st->real_wb, IG_WB_BP_XS);
        memset(&aud, 0, sizeof(aud));
        if (ig_wb_run_stage_audit(st->real_wb, &aud)) {
            st->last_audit_issues = aud.total_issues;
        }
        if (st->compile_turn_idx < st->turn_count && st->compile_step_idx < STUDIO_MAX_TOOL_STEPS) {
            studio_turn_update_step(st, st->compile_turn_idx, st->compile_step_idx,
                                    STUDIO_STEP_DONE, "Compile & hot-reload", ms_buf);
        }
        if (st->compile_turn_idx < st->turn_count) {
            (void)studio_turn_add_step(st, st->compile_turn_idx, STUDIO_STEP_DONE,
                                       "Workbench: Breakpoint -> XS", "310px", NULL, NULL, NULL);
            char aud_lbl[72];
            if (st->last_audit_issues > 0u) {
                snprintf(aud_lbl, sizeof(aud_lbl), "igni audit -> %u WCAG %s",
                         (unsigned)st->last_audit_issues,
                         st->last_audit_issues == 1u ? "issue" : "issues");
                (void)studio_turn_add_step(st, st->compile_turn_idx, STUDIO_STEP_WARN,
                                           aud_lbl, "WCAG 2.2", NULL, NULL, NULL);
            } else {
                (void)studio_turn_add_step(st, st->compile_turn_idx, STUDIO_STEP_DONE,
                                           "igni audit -> 0 issues", "clean", NULL, NULL, NULL);
            }
        }
    } else if (st->compile_pending_fix_xs) {
        st->compile_pending_fix_xs = false;
        /* Keep real Workbench visibly at XS while auditing the fix; Step 2 restores Full! */
        ig_wb_set_breakpoint(st->real_wb, IG_WB_BP_XS);
        memset(&aud, 0, sizeof(aud));
        if (ig_wb_run_stage_audit(st->real_wb, &aud)) {
            st->last_audit_issues = aud.total_issues;
        }
        if (st->compile_turn_idx < st->turn_count && st->compile_step_idx < STUDIO_MAX_TOOL_STEPS) {
            char bp_lbl[80];
            snprintf(bp_lbl, sizeof(bp_lbl), "Re-audit at XS -> %u %s",
                     (unsigned)st->last_audit_issues,
                     st->last_audit_issues == 1u ? "issue" : "issues");
            studio_turn_update_step(st, st->compile_turn_idx, st->compile_step_idx,
                                    st->last_audit_issues == 0u ? STUDIO_STEP_DONE : STUDIO_STEP_WARN,
                                    bp_lbl, ms_buf);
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
                                    STUDIO_STEP_DONE, "Workbench: Open A/B Review (Original)", ms_buf);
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
                                    STUDIO_STEP_WARN, "Workbench: 2 review pins anchored (#1, #2)", ms_buf);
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
            snprintf(comp_lbl, sizeof(comp_lbl), "Compile & audit at XS -> %u %s",
                     (unsigned)st->last_audit_issues,
                     st->last_audit_issues == 1u ? "issue" : "issues");
            studio_turn_update_step(st, st->compile_turn_idx, st->compile_step_idx,
                                    st->last_audit_issues == 0u ? STUDIO_STEP_DONE : STUDIO_STEP_WARN,
                                    comp_lbl, ms_buf);
            (void)studio_turn_add_step(st, st->compile_turn_idx, STUDIO_STEP_DONE,
                                       "Workbench: Breakpoint -> XS", "310px", NULL, NULL, NULL);
            char res_lbl[72];
            if (resolved_n == 2u) {
                snprintf(res_lbl, sizeof(res_lbl), "Workbench: Resolved pins #1, #2");
            } else if (resolved_n > 0u) {
                snprintf(res_lbl, sizeof(res_lbl), "Workbench: Resolved %u %s",
                         (unsigned)resolved_n, resolved_n == 1u ? "pin" : "pins");
            } else {
                snprintf(res_lbl, sizeof(res_lbl), "Workbench: Verified pins");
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
        char comp_lbl[64];
        if (st->last_audit_issues > 0u) {
            snprintf(comp_lbl, sizeof(comp_lbl), "Compile & hot-reload");
            studio_turn_update_step(st, st->compile_turn_idx, st->compile_step_idx,
                                    STUDIO_STEP_DONE, comp_lbl, ms_buf);
            char aud_lbl[64];
            snprintf(aud_lbl, sizeof(aud_lbl), "igni audit -> %u WCAG %s",
                     (unsigned)st->last_audit_issues,
                     st->last_audit_issues == 1u ? "issue" : "issues");
            (void)studio_turn_add_step(st, st->compile_turn_idx, STUDIO_STEP_WARN,
                                       aud_lbl, "WCAG 2.2", NULL, NULL, NULL);
        } else {
            studio_turn_update_step(st, st->compile_turn_idx, st->compile_step_idx,
                                    STUDIO_STEP_DONE, "Compile & hot-reload", ms_buf);
            (void)studio_turn_add_step(st, st->compile_turn_idx, STUDIO_STEP_DONE,
                                       "igni audit -> 0 issues", "clean", NULL, NULL, NULL);
        }
    }

    char wb_st[128];
    snprintf(wb_st, sizeof(wb_st), "studio.c \xC2\xB7 %.0f ms \xC2\xB7 %u %s",
             compile_ms, (unsigned)st->last_audit_issues,
             st->last_audit_issues == 1u ? "issue" : "issues");
    ig_wb_set_status(st->real_wb, wb_st, NULL);

    studio_sync_context_and_mobile(st);
    studio_chat_maybe_autoscroll(st);
}

static void studio_compile_source(studio_wb_t *st, const char *src, uint32_t turn_idx, uint32_t step_idx) {
    if (!st || !st->ctx || !st->app || !st->real_wb || !src || !src[0]) return;
    ig_node_t stage = ig_wb_stage_root(st->real_wb);
    if (!ig_node_is_alive(st->ctx, stage)) return;

    uint32_t req_gen = ++st->compile_gen;
    ig_str_buf_set_cstr(&st->current_src, src);
    st->compile_turn_idx = turn_idx;
    st->compile_step_idx = step_idx;
    ig_ab_begin_reload(st->ctx);

#ifdef __wasm__
    ig_wb_set_status(st->real_wb, "Compiling studio.c via cc.wasm...", NULL);
#endif
    if (st->app->studio_compile_fn) {
        st->app->studio_compile_fn(st->ctx, st->app, st->app->studio_host_scope, stage,
                                   src, strlen(src), studio_on_compile_result, (void *)(uintptr_t)req_gen);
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
    st->streamer.streaming      = false;
    st->streamer.is_live_sse    = false;
    st->streamer.pending_action = STUDIO_ACT_NONE;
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
                                       "Workbench: Breakpoint -> Full", "clean", NULL, NULL, NULL);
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

static void studio_execute_step_action(studio_wb_t *st, studio_step_action_t action,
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
                                        "Workbench: Breakpoint -> Full", "0 issues");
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
                                        "Workbench: Select Option A", "diff active");
            }
            studio_sync_context_and_mobile(st);
            break;
        case STUDIO_ACT_AB_SELECT_B:
            ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_REVIEW);
            (void)ig_wb_ab_select(st->real_wb, "edge_card_redesign", 2);
            st->wb_ab_selected = 2;
            if (turn_idx < st->turn_count && step_idx < STUDIO_MAX_TOOL_STEPS) {
                studio_turn_update_step(st, turn_idx, step_idx, STUDIO_STEP_DONE,
                                        "Workbench: Select Option B", "diff active");
            }
            studio_sync_context_and_mobile(st);
            break;
        case STUDIO_ACT_COMPILE_AND_DROP_PINS:
            st->compile_pending_drop_pins = true;
            studio_compile_source(st, k_studio_pins_before, turn_idx, step_idx);
            break;
        case STUDIO_ACT_COMPILE_PINS_FIX_XS:
            st->compile_pending_pins_fix = true;
            studio_compile_source(st, k_studio_pins_after, turn_idx, step_idx);
            break;
        case STUDIO_ACT_NONE:
        default:
            break;
    }
}

static void studio_stream_finish_scripted(studio_wb_t *st, bool schedule_next) {
    if (!st || !st->ctx) return;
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
        if (sm->turn_idx < st->turn_count) {
            ig_sig_set_str(st->ctx, st->turns[sm->turn_idx].text_sig, ig_str_buf_cstr(&sm->buf));
        }
    }

    int32_t rate = ig_sig_get_i32(st->ctx, st->rate_sig);
    double tok_s = sm->measured_tok_s > 1.0 ? sm->measured_tok_s : studio_rate_target_tok_s(rate);
    double fms   = sm->last_frame_ms > 0.05 ? sm->last_frame_ms : 0.4;
    char pill[64];
    studio_format_tok_rate(tok_s, fms, false, pill, sizeof(pill));

    studio_step_action_t act = sm->pending_action;
    uint32_t tidx            = sm->turn_idx;
    uint32_t sidx            = st->compile_step_idx;
    studio_stop_stream(st, pill, IG_TONE_SUCCESS, true);
    studio_chat_maybe_autoscroll(st);

    if (act != STUDIO_ACT_NONE) {
        studio_execute_step_action(st, act, tidx, sidx);
    }
    if (schedule_next) {
        studio_schedule_next_guided_step(st);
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
    if (dt_sec < 0.001) dt_sec = 0.016;
    if (dt_sec > 0.050) dt_sec = 0.050;
    double target = studio_rate_target_tok_s(rate);
    sm->token_accum += dt_sec * target;

    uint32_t emit_toks = (uint32_t)sm->token_accum;
    if (emit_toks == 0u) return;
    sm->token_accum -= (double)emit_toks;

    const char *src_c = ig_str_buf_cstr(&sm->script_buf);
    size_t src_len    = sm->script_buf.len;

    /* Convert tokens (~4 UTF-8 bytes/token) to clean UTF-8 byte boundary */
    size_t want_bytes = (size_t)emit_toks * 4u;
    size_t next_pos   = sm->script_pos + want_bytes;
    if (next_pos > src_len) next_pos = src_len;
    while (next_pos < src_len && ((unsigned char)src_c[next_pos] & 0xC0u) == 0x80u) {
        next_pos++;
    }

    if (next_pos > sm->script_pos) {
        size_t chunk = next_pos - sm->script_pos;
        ig_str_buf_append(&sm->buf, src_c + sm->script_pos, chunk);
        sm->script_pos = next_pos;
        sm->tokens_emitted += (double)chunk / 4.0;
    }

    double wall_ms   = (sm->last_ms > 0.0 && now_ms > sm->last_ms) ? (now_ms - sm->last_ms) : (dt_sec * 1000.0);
    double elapsed_s = (now_ms > sm->t0_ms) ? ((now_ms - sm->t0_ms) * 0.001) : dt_sec;
    double meas_tok  = (elapsed_s > 0.02) ? (sm->tokens_emitted / elapsed_s) : target;
    if (elapsed_s < 0.08 && meas_tok > target * 1.35) meas_tok = target * 1.02;
    sm->measured_tok_s = meas_tok;
    sm->last_frame_ms  = wall_ms > 0.1 ? (wall_ms < 25.0 ? wall_ms : 16.6) : 0.4;
    sm->last_ms        = now_ms;

    char pill[64];
    studio_format_tok_rate(sm->measured_tok_s, sm->last_frame_ms, false, pill, sizeof(pill));

    IG_BATCH(ctx) {
        if (sm->turn_idx < st->turn_count) {
            ig_sig_set_str(ctx, st->turns[sm->turn_idx].text_sig, ig_str_buf_cstr(&sm->buf));
        }
        ig_sig_set_bool(ctx, st->telemetry_visible_sig, true);
        ig_sig_set_str(ctx, st->telemetry_sig, pill);
        ig_sig_set_i32(ctx, st->telemetry_tone_sig, (int32_t)IG_TONE_ACCENT);
    }
    studio_chat_maybe_autoscroll(st);

    if (sm->script_pos >= src_len) {
        studio_stream_finish_scripted(st, st->guided_auto);
    }
}

static void studio_begin_scripted_stream(studio_wb_t *st, uint32_t turn_idx, uint32_t status_step_idx,
                                         const char *text, studio_step_action_t action) {
    if (!st || !st->ctx || !text) return;
    studio_streamer_t *sm = &st->streamer;
    /* Copy into owned script_buf so stack-formatted strings never dangle across frames! */
    ig_str_buf_set_cstr(&sm->script_buf, text);
    ig_str_buf_set_cstr(&sm->buf, "");
    sm->streaming        = true;
    sm->is_live_sse      = false;
    sm->turn_idx         = turn_idx;
    sm->session_gen      = st->session_gen;
    sm->script_pos       = 0u;
    sm->t0_ms            = site_now_ms_f64(st->ctx);
    sm->last_ms          = sm->t0_ms;
    sm->token_accum      = 0.0;
    sm->tokens_emitted   = 0.0;
    sm->last_frame_ms    = 0.4;
    sm->measured_tok_s   = 0.0;
    sm->pending_action   = action;
    st->compile_step_idx = status_step_idx;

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

    /* Append subsequent steps of the same guided turn cleanly into the active Agent turn */
    uint32_t tidx;
    if (step_idx > 0u && st->turn_count > 0u && st->turns[st->turn_count - 1u].role == STUDIO_ROLE_AGENT) {
        tidx = st->turn_count - 1u;
    } else {
        tidx = studio_turn_append(st, STUDIO_ROLE_AGENT, "");
    }

    if (sp->code_src && sp->code_src[0]) {
        (void)studio_turn_add_step(st, tidx, STUDIO_STEP_DONE,
                                   sp->tool_label, NULL, sp->code_title, sp->code_src, NULL);
    }
    const char *active_lbl = (sp->action == STUDIO_ACT_COMPILE_AND_AUDIT_XS)   ? "Compiling & narrowing to XS..."
                           : (sp->action == STUDIO_ACT_COMPILE_FIX_AT_XS)      ? "Patching & re-auditing at XS..."
                           : (sp->action == STUDIO_ACT_RESTORE_FULL_BP)        ? "Restoring Full breakpoint..."
                           : (sp->action == STUDIO_ACT_COMPILE_AB_OPEN_REVIEW) ? "Opening Workbench A/B Review..."
                           : (sp->action == STUDIO_ACT_AB_SELECT_A)            ? "Switching to Option A..."
                           : (sp->action == STUDIO_ACT_AB_SELECT_B)            ? "Switching to Option B..."
                           : (sp->action == STUDIO_ACT_COMPILE_AND_DROP_PINS)  ? "Anchoring 2 review pins..."
                           : "Compiling studio.c...";
    uint32_t status_sidx = studio_turn_add_step(st, tidx, STUDIO_STEP_ACTIVE,
                                                active_lbl, "...", NULL, NULL, NULL);

    /* Execute Workbench action immediately so the right Workbench visibly updates while prose streams! */
    studio_execute_step_action(st, sp->action, tidx, status_sidx);
    studio_begin_scripted_stream(st, tidx, status_sidx, sp->prompt_or_reply, STUDIO_ACT_NONE);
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

    st->compile_pending_audit_xs  = false;
    st->compile_pending_fix_xs    = false;
    st->compile_pending_ab_open   = false;
    st->compile_pending_drop_pins = false;
    st->compile_pending_pins_fix  = false;
    st->pending_restore_full_bp   = false;
    st->pending_tool_active       = false;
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

/* ==================== Local AI Chat Live SSE / WebGPU Bridge ==================== */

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

    int32_t backend = ig_sig_get_i32(st->ctx, st->ai_backend_sig);
    const char *cur_c = ig_str_buf_cstr(&st->current_src);
    if (backend == 1) {
        int32_t wm = ig_sig_get_i32(st->ctx, st->ai_webgpu_model_sig);
        if (wm < 0 || wm >= (int32_t)STUDIO_WEBGPU_MODEL_COUNT) wm = 0;
        ig_str_buf_append_cstr(&payload, k_studio_webgpu_models[wm]);
        ig_str_buf_append_cstr(&payload, "\x1f");
        ig_str_buf_append_cstr(&payload, ps);
        ig_str_buf_append_cstr(&payload, "\x1f");
        ig_str_buf_append_cstr(&payload, cur_c ? cur_c : "");
        ig_str_buf_append_cstr(&payload, "\x1f");
        ig_str_buf_append_cstr(&payload, ig_str_buf_cstr(&ctx_b));
        st->app->studio_ai_send_fn(STUDIO_AI_OP_WEBGPU_GEN, ig_str_buf_cstr(&payload), (uint32_t)payload.len);
    } else {
        const char *ep  = ig_str_buf_cstr(&ep_b);
        const char *mdl = ig_str_buf_cstr(&mdl_b);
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
    }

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

    if (!st->ai_turn_used_tools && tidx < st->turn_count && st->ai_status_step_idx < STUDIO_MAX_TOOL_STEPS) {
        studio_turn_update_step(st, tidx, st->ai_status_step_idx,
                                STUDIO_STEP_ACTIVE, "Running Workbench agent tools...", "tools");
    }
    st->ai_turn_used_tools = true;
    st->ai_need_prose_sep  = true;

    ig_str_buf_t res_json;
    ig_str_buf_init(&res_json, ig_alloc_default());

    if (strcmp(tool_name, "read_studio_code") == 0) {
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
        ig_str_buf_set_cstr(&res_json, head);
        studio_json_append_escaped(&res_json, ig_str_buf_cstr(&numbered));
        ig_str_buf_append_cstr(&res_json, "}");
        ig_str_buf_free(&numbered);
        studio_send_tool_result(st, call_id, ig_str_buf_cstr(&res_json));
    } else if (strcmp(tool_name, "patch_studio_code") == 0) {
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
                &res_json,
                "{\"ok\":false,\"compile_ms\":0,\"error\":\"search string not found in current studio.c; call read_studio_code() first\",\"audit_issues\":0,\"first_issue\":\"\"}");
            studio_send_tool_result(st, call_id, ig_str_buf_cstr(&res_json));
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
    } else if (strcmp(tool_name, "write_studio_code") == 0) {
        ig_str_buf_t code_b, final_code;
        ig_str_buf_init(&code_b,     ig_alloc_default());
        ig_str_buf_init(&final_code, ig_alloc_default());
        bool has_c = studio_json_get_string(args_json, "code", &code_b);
        const char *cs = ig_str_buf_cstr(&code_b);
        if (!has_c || !cs || !cs[0] || !strstr(cs, "on_mount")) {
            (void)studio_turn_add_step(st, tidx, STUDIO_STEP_WARN,
                                       "Write studio.c \xC2\xB7 missing on_mount()", "error", NULL, NULL, NULL);
            ig_str_buf_set_cstr(
                &res_json,
                "{\"ok\":false,\"compile_ms\":0,\"error\":\"code must define void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud)\",\"audit_issues\":0,\"first_issue\":\"\"}");
            studio_send_tool_result(st, call_id, ig_str_buf_cstr(&res_json));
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
    } else if (strcmp(tool_name, "workbench_set_breakpoint") == 0) {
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
            ig_str_buf_set_cstr(&res_json, "{\"ok\":false,\"error\":\"invalid breakpoint; use full, xs, sm, md, or lg\"}");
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
            ig_str_buf_set_cstr(&res_json, head);
            studio_json_append_escaped(&res_json, st->last_audit_err);
            ig_str_buf_append_cstr(&res_json, "}");
        }
        ig_str_buf_free(&bp_b);
        studio_sync_context_and_mobile(st);
        studio_send_tool_result(st, call_id, ig_str_buf_cstr(&res_json));
    } else if (strcmp(tool_name, "workbench_get_pins") == 0) {
        uint32_t open_n = ig_wb_comment_open_count(st->real_wb);
        char step_lbl[64];
        snprintf(step_lbl, sizeof(step_lbl), "Workbench: Read %u open %s",
                 (unsigned)open_n, open_n == 1u ? "pin" : "pins");
        (void)studio_turn_add_step(st, tidx, STUDIO_STEP_DONE, step_lbl, "pins", NULL, NULL, NULL);
        if (!ig_wb_comments_to_json(st->real_wb, true, &res_json)) {
            ig_str_buf_set_cstr(&res_json, "{\"ok\":true,\"count\":0,\"open_count\":0,\"comments\":[]}");
        } else {
            while (res_json.len > 0u && (res_json.data[res_json.len - 1u] == '\n' || res_json.data[res_json.len - 1u] == '\r')) {
                res_json.data[--res_json.len] = '\0';
            }
        }
        studio_send_tool_result(st, call_id, ig_str_buf_cstr(&res_json));
    } else if (strcmp(tool_name, "workbench_resolve_pin") == 0) {
        int32_t pid = 0;
        bool has_id = studio_json_get_int(args_json, "id", &pid);
        ig_str_buf_t rep_b;
        ig_str_buf_init(&rep_b, ig_alloc_default());
        (void)studio_json_get_string(args_json, "reply", &rep_b);
        const char *reply = (rep_b.len > 0u) ? ig_str_buf_cstr(&rep_b) : "Resolved by local agent.";
        bool ok = (has_id && pid > 0) ? ig_wb_resolve_comment(st->real_wb, (uint32_t)pid, reply) : false;
        st->wb_open_pins = ig_wb_comment_open_count(st->real_wb);
        char step_lbl[64];
        if (ok) {
            snprintf(step_lbl, sizeof(step_lbl), "Workbench: Resolved pin #%d", (int)pid);
        } else {
            snprintf(step_lbl, sizeof(step_lbl), "Workbench: Pin #%d not found", (int)pid);
        }
        (void)studio_turn_add_step(st, tidx, ok ? STUDIO_STEP_DONE : STUDIO_STEP_WARN,
                                   step_lbl, ok ? "resolved" : "miss", NULL, NULL, NULL);
        char jbuf[128];
        snprintf(jbuf, sizeof(jbuf), "{\"ok\":%s,\"id\":%d,\"open_pins\":%u}",
                 ok ? "true" : "false", (int)pid, (unsigned)st->wb_open_pins);
        ig_str_buf_set_cstr(&res_json, jbuf);
        ig_str_buf_free(&rep_b);
        studio_sync_context_and_mobile(st);
        studio_send_tool_result(st, call_id, ig_str_buf_cstr(&res_json));
    } else if (strcmp(tool_name, "workbench_open_ab") == 0) {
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
        if (!ig_wb_ab_to_json(st->real_wb, false, &res_json)) {
            ig_str_buf_set_cstr(&res_json, "{\"ok\":true,\"count\":0,\"items\":[]}");
        } else {
            while (res_json.len > 0u && (res_json.data[res_json.len - 1u] == '\n' || res_json.data[res_json.len - 1u] == '\r')) {
                res_json.data[--res_json.len] = '\0';
            }
        }
        studio_sync_context_and_mobile(st);
        studio_send_tool_result(st, call_id, ig_str_buf_cstr(&res_json));
    } else {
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
        float frac = (float)progress_pct / 100.0f;
        if (frac < 0.0f) frac = 0.0f;
        if (frac > 1.0f) frac = 1.0f;
        IG_BATCH(ctx) {
            ig_sig_set_str(ctx, st->ai_status_sig, short_msg[0] ? short_msg : "Loading WebGPU model...");
            ig_sig_set_i32(ctx, st->ai_status_tone, (int32_t)IG_TONE_ACCENT);
            ig_sig_set_f32(ctx, st->ai_progress_sig, frac);
            ig_sig_set_bool(ctx, st->ai_show_progress, true);
        }
    } else if (kind == STUDIO_AI_EV_WEBGPU_READY) {
        st->ai_webgpu_ready   = true;
        st->ai_webgpu_loading = false;
        st->ai_busy           = false;
        IG_BATCH(ctx) {
            ig_sig_set_bool(ctx, st->ai_webgpu_ready_sig, true);
            ig_sig_set_bool(ctx, st->ai_busy_sig, false);
            ig_sig_set_str(ctx, st->ai_send_label_sig, "Send");
            ig_sig_set_f32(ctx, st->ai_progress_sig, 1.0f);
            ig_sig_set_bool(ctx, st->ai_show_progress, false);
            ig_sig_set_str(ctx, st->ai_status_sig, short_msg[0] ? short_msg : "WebGPU model ready");
            ig_sig_set_i32(ctx, st->ai_status_tone, (int32_t)IG_TONE_SUCCESS);
        }
        studio_sync_model_btn_label(st);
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
            ig_sig_set_bool(ctx, st->ai_show_progress, false);
            ig_sig_set_str(ctx, st->ai_status_sig, "Ready");
            ig_sig_set_i32(ctx, st->ai_status_tone, (int32_t)IG_TONE_SUCCESS);
        }

        const char *full_raw = (text && len > 0u) ? text : ig_str_buf_cstr(&st->streamer.buf);
        ig_str_buf_t prose_b, code_b;
        ig_str_buf_init(&prose_b, ig_alloc_default());
        ig_str_buf_init(&code_b,  ig_alloc_default());
        studio_parsed_actions_t act;
        studio_parse_ai_response(full_raw, &prose_b, &code_b, &act);

        if (tidx < st->turn_count) {
            if (st->ai_turn_used_tools && st->streamer.buf.len > 0u && !act.has_code) {
                ig_sig_set_str(ctx, st->turns[tidx].text_sig, ig_str_buf_cstr(&st->streamer.buf));
            } else {
                const char *ps = ig_str_buf_cstr(&prose_b);
                ig_sig_set_str(ctx, st->turns[tidx].text_sig,
                               (ps && ps[0]) ? ps : "Applied changes to studio.c and compiled live.");
            }
        }
        if (act.has_code) {
            (void)studio_turn_add_step(st, tidx, STUDIO_STEP_DONE,
                                       "Write studio.c", NULL, "studio.c", NULL, ig_str_buf_cstr(&code_b));
            studio_turn_update_step(st, tidx, st->ai_status_step_idx,
                                    STUDIO_STEP_ACTIVE, "Compiling studio.c...", "...");
            studio_compile_source(st, ig_str_buf_cstr(&code_b), tidx, st->ai_status_step_idx);
        } else if (st->ai_turn_used_tools) {
            studio_turn_update_step(st, tidx, st->ai_status_step_idx,
                                    STUDIO_STEP_DONE, "Workbench agent loop complete", "done");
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
        bool was_load = st->ai_webgpu_loading;
        if (!was_chat && !was_load) return;
        st->ai_busy           = false;
        st->ai_webgpu_loading = false;
        uint32_t tidx = st->streamer.turn_idx;
        if (was_chat) {
            studio_stop_stream(st, "Local AI offline", IG_TONE_WARNING, true);
        }
        IG_BATCH(ctx) {
            ig_sig_set_bool(ctx, st->ai_busy_sig, false);
            ig_sig_set_str(ctx, st->ai_send_label_sig, "Send");
            ig_sig_set_bool(ctx, st->ai_show_progress, false);
            ig_sig_set_str(ctx, st->ai_status_sig, short_msg[0] ? short_msg : "Local AI request failed.");
            ig_sig_set_i32(ctx, st->ai_status_tone, (int32_t)IG_TONE_WARNING);
        }
        if (was_chat && tidx < st->turn_count) {
            studio_turn_update_step(st, tidx, st->compile_step_idx,
                                    STUDIO_STEP_WARN, "Local AI note", "offline");
            ig_sig_set_str(ctx, st->turns[tidx].text_sig, short_msg[0] ? short_msg : "Local AI request failed.");
        }
    }
}

/* ==================== UI Callbacks ==================== */

typedef struct {
    studio_wb_t *st;
    uint32_t     turn_idx;
    uint32_t     step_idx;
} studio_step_ud_t;

typedef struct {
    studio_wb_t *st;
    uint32_t     idx;
} studio_btn_ud_t;

static void studio_on_thread_select_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    (void)ctx;
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || st->syncing_select) return;
    if (idx < 0 || idx >= (int32_t)STUDIO_SESSION_COUNT) idx = 0;
    /* Guided demos ALWAYS open in a clean, fresh ready state — ZERO auto-play until Start Demo! */
    studio_select_session(st, (uint32_t)idx, false, false);
}

static void studio_on_start_demo_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st) return;
    int32_t sid = ig_sig_get_i32(ev->ctx, st->session_sig);
    if (sid < 0 || sid >= (int32_t)STUDIO_GUIDED_COUNT) sid = 0;
    studio_select_session(st, (uint32_t)sid, true, false);
}

static void studio_on_new_chat_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    studio_select_session(st, STUDIO_SESS_NEW_CHAT, false, false);
}

static void studio_on_try_local_ai_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    /* Switch cleanly into Local AI Chat while preserving the current live stage! */
    studio_select_session(st, STUDIO_SESS_NEW_CHAT, false, true);
}

static void studio_on_replay_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st) return;
    int32_t sid = ig_sig_get_i32(ev->ctx, st->session_sig);
    if (sid < 0 || sid >= (int32_t)STUDIO_GUIDED_COUNT) sid = 0;
    /* Reset guided demo cleanly back to its fresh ready state (never auto-play). */
    studio_select_session(st, (uint32_t)sid, false, false);
}

static void studio_on_rate_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ctx || !st) return;
    /* Seamlessly adapt mid-stream pacing and tok/s window to the new speed! */
    if (st->streamer.streaming && !st->streamer.is_live_sse) {
        double now = site_now_ms_f64(ctx);
        st->streamer.t0_ms          = now;
        st->streamer.last_ms        = now;
        st->streamer.tokens_emitted = 0.0;
        st->streamer.token_accum    = 0.0;
        char pill[64];
        studio_format_tok_rate(studio_rate_target_tok_s(idx), 0.4, false, pill, sizeof(pill));
        ig_sig_set_str(ctx, st->telemetry_sig, pill);
    }
}

static void studio_on_toggle_step_code(ig_ev_t *ev, void *ud) {
    studio_step_ud_t *u = (studio_step_ud_t *)ud;
    if (!ev || !ev->ctx || !u || !u->st) return;
    if (u->turn_idx >= u->st->turn_count) return;
    studio_turn_t *t = &u->st->turns[u->turn_idx];
    if (u->step_idx >= t->step_count) return;
    ig_sig_t csig = t->steps[u->step_idx].code_open_sig;
    ig_sig_set_bool(ev->ctx, csig, !ig_sig_get_bool(ev->ctx, csig));
}

static void studio_on_step_code_key(ig_ev_t *ev, void *ud) {
    if (!ev) return;
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        studio_on_toggle_step_code(ev, ud);
        ev->prevent_default = true;
    }
}

static void studio_on_ctx_action_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st || !st->real_wb) return;
    int32_t sid = ig_sig_get_i32(ev->ctx, st->session_sig);
    bool is_new_chat = (sid == (int32_t)STUDIO_SESS_NEW_CHAT);

    if (st->ctx_kind == STUDIO_CTX_PINS) {
        if (is_new_chat) {
            studio_send_ai_prompt(st, "Address all open Workbench review pins cleanly in studio.c and resolve them.", true);
            return;
        }
        uint32_t open_n = ig_wb_comment_open_count(st->real_wb);
        char user_msg[96];
        snprintf(user_msg, sizeof(user_msg), "Fix %u open review %s and verify XS width.",
                 (unsigned)open_n, open_n == 1u ? "pin" : "pins");
        char reply_msg[224];
        snprintf(reply_msg, sizeof(reply_msg),
                 "Patched studio.c for all %u open review %s with responsive wrapping and live status progress, verified 0 WCAG issues at XS, and resolved every pin in the Workbench.",
                 (unsigned)open_n, open_n == 1u ? "pin" : "pins");

        const char *target_src = (sid == (int32_t)STUDIO_SESS_REVIEW_PINS)
                               ? k_studio_pins_after : k_studio_build_clean;
        (void)studio_turn_append(st, STUDIO_ROLE_USER, user_msg);
        uint32_t tidx = studio_turn_append(st, STUDIO_ROLE_AGENT, "");
        (void)studio_turn_add_step(st, tidx, STUDIO_STEP_DONE,
                                   "Patch studio.c", NULL, "studio.c", target_src, NULL);
        uint32_t status_sidx = studio_turn_add_step(st, tidx, STUDIO_STEP_ACTIVE,
                                                    "Compiling & resolving pins...", "...", NULL, NULL, NULL);
        st->compile_pending_pins_fix = true;
        studio_compile_source(st, target_src, tidx, status_sidx);
        studio_begin_scripted_stream(st, tidx, status_sidx, reply_msg, STUDIO_ACT_NONE);
        return;
    }

    if (st->ctx_kind == STUDIO_CTX_AB_BAKE) {
        if (is_new_chat) {
            studio_send_ai_prompt(st, "Bake the selected Workbench A/B Review winner into clean production C11 without ig_ab_register.", true);
            return;
        }
        int32_t win_opt = (st->wb_ab_picked >= 0) ? st->wb_ab_picked : st->wb_ab_selected;
        const char *short_name = (win_opt == 1) ? "Option A" : (win_opt == 2 ? "Option B" : "Original");
        const char *full_name  = (win_opt == 1) ? "Option A (Metrics)"
                               : (win_opt == 2 ? "Option B (Rollout)" : "Original");
        const char *baked = studio_ab_baked_code(win_opt);

        char user_msg[96];
        snprintf(user_msg, sizeof(user_msg), "Bake %s into clean production C11.", short_name);
        char step_lbl[64];
        snprintf(step_lbl, sizeof(step_lbl), "Bake studio.c (%s)", short_name);
        char reply_msg[224];
        snprintf(reply_msg, sizeof(reply_msg),
                 "Baked %s into clean production C11 with temporary ig_ab_register() hooks stripped and hot-reloaded the Workbench stage.",
                 full_name);

        st->wb_ab_baked = true;
        ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_NONE);

        (void)studio_turn_append(st, STUDIO_ROLE_USER, user_msg);
        uint32_t tidx = studio_turn_append(st, STUDIO_ROLE_AGENT, "");
        (void)studio_turn_add_step(st, tidx, STUDIO_STEP_DONE,
                                   step_lbl, NULL, "studio.c", baked, NULL);
        uint32_t status_sidx = studio_turn_add_step(st, tidx, STUDIO_STEP_ACTIVE,
                                                    "Compiling clean C11...", "...", NULL, NULL, NULL);
        studio_compile_source(st, baked, tidx, status_sidx);
        studio_begin_scripted_stream(st, tidx, status_sidx, reply_msg, STUDIO_ACT_NONE);
        return;
    }

    if (st->ctx_kind == STUDIO_CTX_AUTOFIX) {
        if (is_new_chat) {
            studio_send_ai_prompt(st, "Fix all compiler and WCAG stage audit issues while preserving functionality.", true);
            return;
        }
        (void)studio_turn_append(st, STUDIO_ROLE_USER, "Fix all WCAG stage audit issues.");
        uint32_t tidx = studio_turn_append(st, STUDIO_ROLE_AGENT, "");
        (void)studio_turn_add_step(st, tidx, STUDIO_STEP_DONE,
                                   "Patch studio.c", NULL, "studio.c", k_studio_build_clean, NULL);
        uint32_t status_sidx = studio_turn_add_step(st, tidx, STUDIO_STEP_ACTIVE,
                                                    "Re-auditing & checking XS...", "...", NULL, NULL, NULL);
        st->compile_pending_fix_xs = true;
        studio_compile_source(st, k_studio_build_clean, tidx, status_sidx);
        st->pending_restore_full_bp = true;
        studio_cancel_step_timer(st);
        st->timer_session_gen = st->session_gen;
        st->step_timer = ig_timer_after(ev->ctx, 850u, studio_step_timer_cb, st);
        studio_begin_scripted_stream(
            st, tidx, status_sidx,
            "Applied semantic Stonebreak tokens and >= 24px wrapping controls; live stage audit now reports 0 WCAG issues across XS and Full widths.",
            STUDIO_ACT_NONE);
    }
}

static void studio_on_send_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st) return;
    if (st->ai_busy) {
        st->ai_req_gen++;
        st->pending_tool_active  = false;
        st->auto_repair_attempts = 2u; /* do not auto-retry after explicit Stop */
        if (st->app && st->app->studio_ai_send_fn) {
            st->app->studio_ai_send_fn(STUDIO_AI_OP_CANCEL, "", 0u);
        }
        st->ai_busy = false;
        uint32_t tidx = st->streamer.turn_idx;
        if (tidx < st->turn_count && st->ai_status_step_idx < STUDIO_MAX_TOOL_STEPS) {
            studio_turn_update_step(st, tidx, st->ai_status_step_idx,
                                    STUDIO_STEP_WARN, "Stopped by user", "cancelled");
        }
        studio_stop_stream(st, "Stopped", IG_TONE_WARNING, true);
        IG_BATCH(ev->ctx) {
            ig_sig_set_bool(ev->ctx, st->ai_busy_sig, false);
            ig_sig_set_str(ev->ctx, st->ai_send_label_sig, "Send");
        }
        return;
    }
    studio_send_ai_prompt(st, NULL, true);
}

static void studio_on_chip_click(ig_ev_t *ev, void *ud) {
    studio_btn_ud_t *u = (studio_btn_ud_t *)ud;
    if (!ev || !ev->ctx || !u || !u->st || u->idx >= STUDIO_PROMPT_CHIPS) return;
    if (ig_doc_is_alive(ev->ctx, u->st->prompt_doc)) {
        const char *txt = k_studio_prompt_chip_texts[u->idx];
        ig_doc_set_text(ev->ctx, u->st->prompt_doc, txt, strlen(txt));
        ig_doc_set_cursor(ev->ctx, u->st->prompt_doc, (uint32_t)strlen(txt), false);
    }
}

static void studio_on_model_btn_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st) return;
    bool open = ig_sig_get_bool(ev->ctx, st->model_pop_open);
    ig_sig_set_bool(ev->ctx, st->model_pop_open, !open);
}

static void studio_on_backend_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    (void)ctx; (void)idx;
    studio_sync_model_btn_label((studio_wb_t *)ud);
}

static void studio_on_webgpu_model_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    (void)ctx; (void)idx;
    studio_sync_model_btn_label((studio_wb_t *)ud);
}

static void studio_on_model_doc_change(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    studio_sync_model_btn_label((studio_wb_t *)ud);
}

static void studio_on_webgpu_load_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st || !st->app || !st->app->studio_ai_send_fn) return;
    if (st->ai_webgpu_loading) return;
    int32_t wm = ig_sig_get_i32(ev->ctx, st->ai_webgpu_model_sig);
    if (wm < 0 || wm >= (int32_t)STUDIO_WEBGPU_MODEL_COUNT) wm = 0;
    st->ai_webgpu_loading = true;
    IG_BATCH(ev->ctx) {
        ig_sig_set_str(ev->ctx, st->ai_status_sig, "Initializing WebGPU model on demand...");
        ig_sig_set_i32(ev->ctx, st->ai_status_tone, (int32_t)IG_TONE_ACCENT);
        ig_sig_set_f32(ev->ctx, st->ai_progress_sig, 0.08f);
        ig_sig_set_bool(ev->ctx, st->ai_show_progress, true);
    }
    st->app->studio_ai_send_fn(STUDIO_AI_OP_WEBGPU_LOAD, k_studio_webgpu_models[wm],
                               (uint32_t)strlen(k_studio_webgpu_models[wm]));
}

static void studio_on_mobile_tab_click(ig_ev_t *ev, void *ud) {
    studio_btn_ud_t *u = (studio_btn_ud_t *)ud;
    if (!ev || !ev->ctx || !u || !u->st) return;
    ig_sig_set_i32(ev->ctx, u->st->mobile_tab_sig, (int32_t)u->idx);
    if (u->idx == 1u) {
        u->st->wb_stage_updated = false;
        studio_sync_context_and_mobile(u->st);
    }
    studio_sync_panes_visibility(u->st);
}

static void studio_on_prompt_submit(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    studio_wb_t *st = (studio_wb_t *)ud;
    if (st && !st->ai_busy) studio_send_ai_prompt(st, NULL, true);
}

static void studio_on_key_capture(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st) return;
    if ((ev->mods & IG_MOD_CTRL) != 0u && ev->key == IG_KEY_ENTER) {
        if (!ig_sig_get_bool(ev->ctx, st->is_guided_sig)) {
            studio_send_ai_prompt(st, NULL, true);
            ev->prevent_default = true;
        }
    }
}

/* ==================== Responsive >= LG Split vs < LG 2-Tab Switcher ==================== */

static bool studio_is_compact_width(ig_ctx_t *ctx, site_app_t *app, ig_node_t node) {
    if (!ctx || !app) return false;
    float w_rem = 0.0f;
    if (ig_node_is_alive(ctx, node)) {
        w_rem = ig_node_bp_width_rem(ctx, node);
    }
    if (w_rem <= 1.0f) {
        float ww = 0.0f, wh = 0.0f;
        ig_win_size(ctx, app->win, &ww, &wh);
        float px_per_rem = ig_rem_px(ig_ctx_tokens(ctx), 1.0f);
        if (px_per_rem < 1.0f) px_per_rem = 16.0f;
        w_rem = ww / px_per_rem;
    }
    return (w_rem + 1e-3f) < 48.0f; /* < IG_BP_LG */
}

static void studio_sync_panes_visibility(studio_wb_t *st) {
    if (!st || !st->ctx) return;
    ig_ctx_t *ctx = st->ctx;
    bool compact = ig_sig_get_bool(ctx, st->compact_sig);
    int32_t mtab = ig_sig_get_i32(ctx, st->mobile_tab_sig);

    if (ig_node_is_alive(ctx, st->mobile_bar)) {
        ig_node_set_display(ctx, st->mobile_bar, compact ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    }
    if (ig_node_is_alive(ctx, st->split_handle)) {
        ig_node_set_display(ctx, st->split_handle, compact ? IG_DISPLAY_NONE : IG_DISPLAY_FLEX);
    }
    if (ig_node_is_alive(ctx, st->split_pane_a)) {
        bool show_a = !compact || (mtab == 0);
        ig_node_set_display(ctx, st->split_pane_a, show_a ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    }
    if (ig_node_is_alive(ctx, st->split_pane_b)) {
        bool show_b = !compact || (mtab == 1);
        ig_node_set_display(ctx, st->split_pane_b, show_b ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    }
}

static void studio_bp_watch_effect(ig_ctx_t *ctx, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || !st->app) return;
    (void)ig_sig_get_i32(ctx, ig_win_size_signal(ctx, st->app->win));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    (void)ig_sig_get_i32(ctx, st->mobile_tab_sig);
    bool want_compact = studio_is_compact_width(ctx, st->app, st->studio_root);
    if (ig_sig_get_bool(ctx, st->compact_sig) != want_compact) {
        ig_sig_set_bool(ctx, st->compact_sig, want_compact);
    }
    studio_sync_panes_visibility(st);
}

/* ==================== Left Pane Mount Helpers ==================== */

static void studio_mount_step_icon(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_step_ud_t *u = (studio_step_ud_t *)ud;
    if (!u || !u->st || u->turn_idx >= u->st->turn_count) return;
    const studio_turn_t *t = &u->st->turns[u->turn_idx];
    if (u->step_idx >= t->step_count) return;
    int32_t s = ig_sig_get_i32(ctx, t->steps[u->step_idx].status_sig);
    ig_icon_t ic = IG_ICON_ZAP;
    ig_color_tok_t fg = IG_TOK_ACCENT_FG;
    if (s == (int32_t)STUDIO_STEP_DONE) {
        ic = IG_ICON_CHECK;
        fg = IG_TOK_SUCCESS_FG;
    } else if (s == (int32_t)STUDIO_STEP_WARN) {
        ic = IG_ICON_WARNING;
        fg = IG_TOK_WARNING_FG;
    } else if (s == (int32_t)STUDIO_STEP_ERROR) {
        ic = IG_ICON_ERROR;
        fg = IG_TOK_DANGER_FG;
    }
    IG_MOUNT(ctx, parent) {
        IG_ICON(ic, &(ig_icon_spec_t){ .size_rem = 0.85f, .fg_tok = fg });
    }
}

static void studio_mount_step_chevron(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_step_ud_t *u = (studio_step_ud_t *)ud;
    if (!u || !u->st || u->turn_idx >= u->st->turn_count) return;
    const studio_turn_t *t = &u->st->turns[u->turn_idx];
    if (u->step_idx >= t->step_count) return;
    bool open = ig_sig_get_bool(ctx, t->steps[u->step_idx].code_open_sig);
    IG_MOUNT(ctx, parent) {
        IG_ICON(open ? IG_ICON_CHEVRON_DOWN : IG_ICON_CHEVRON_RIGHT,
                &(ig_icon_spec_t){ .size_rem = 0.85f, .fg_tok = IG_TOK_ACCENT_FG });
    }
}

static void studio_mount_step_code(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_step_ud_t *u = (studio_step_ud_t *)ud;
    if (!u || !u->st || u->turn_idx >= u->st->turn_count) return;
    const studio_turn_t *t = &u->st->turns[u->turn_idx];
    if (u->step_idx >= t->step_count) return;
    const studio_tool_step_t *sp = &t->steps[u->step_idx];
    const char *src = studio_step_code_str(sp);
    if (!src || !src[0]) return;
    IG_MOUNT(ctx, parent) {
        ig_build_code_block_spec(ctx, &(ig_code_block_t){
            .title           = sp->code_title[0] ? sp->code_title : "studio.c",
            .code            = src,
            .lang            = IG_LANG_C11,
            .a11y_label      = "Read-only generated C11 source",
            .copy_button     = true,
            .show_copy_toast = true,
        });
    }
}

static void studio_mount_chat_turns(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    int32_t sid = ig_sig_get_i32(ctx, st->session_sig);

    IG_MOUNT(ctx, parent) {
        if (st->turn_count == 0u && sid >= 0 && sid < (int32_t)STUDIO_GUIDED_COUNT) {
            /* Clean, welcoming ready state for every guided demo — ZERO auto-play until Start Demo! */
            const studio_session_spec_t *sess = studio_get_session((uint32_t)sid);
            static const char *const k_demo_titles[STUDIO_GUIDED_COUNT] = {
                "Build & Audit",
                "A/B Review",
                "Review Pins",
            };
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.75f), .pad = ig_pad_xy_rem(0.25f, 0.55f), .w = ig_pct(100.0f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_ICON(IG_ICON_SPARKLES, &(ig_icon_spec_t){
                        .size_rem = 0.95f, .fg_tok = IG_TOK_ACCENT_FG,
                    });
                    IG_TEXT(k_demo_titles[sid], &(ig_text_t){
                        .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                    });
                }
                IG_TEXT(sess->summary, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true, .align_y = IG_CENTER }) {
                    IG_BUTTON(&(ig_btn_t){
                        .label      = "Start Demo",
                        .a11y_label = "Start guided demo",
                        .icon       = IG_ICON_PLAY,
                        .variant    = IG_BTN_SOLID,
                        .on_click   = studio_on_start_demo_click,
                        .ud         = st,
                    });
                }
            }
            return;
        }

        if (st->turn_count == 0u && sid == (int32_t)STUDIO_SESS_NEW_CHAT) {
            /* Calm borderless empty state for Local AI Chat */
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.65f), .pad = ig_pad_xy_rem(0.25f, 0.45f), .w = ig_pct(100.0f) }) {
                IG_TEXT("Start a local AI chat", &(ig_text_t){
                    .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                });
                IG_TEXT("Connect a local 7B+ tool-calling server (Ollama / llama.cpp) to inspect, patch, compile, and audit studio.c across multiple turns — or try WebGPU for a single-turn C11 preview. Zero network calls happen until you send.", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .wrap = true }) {
                    for (uint32_t ci = 0u; ci < STUDIO_PROMPT_CHIPS; ci++) {
                        studio_btn_ud_t *cu = (studio_btn_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(*cu));
                        if (cu) { cu->st = st; cu->idx = ci; }
                        ig_node_t b = IG_BUTTON(&(ig_btn_t){
                            .label = k_studio_prompt_chip_labels[ci],
                            .variant = IG_BTN_SURFACE,
                            .on_click = studio_on_chip_click, .ud = cu,
                        });
                        site_btn_borderless(ctx, b);
                    }
                }
            }
            return;
        }

        for (uint32_t i = 0u; i < st->turn_count; i++) {
            const studio_turn_t *t = &st->turns[i];
            if (t->role == STUDIO_ROLE_USER) {
                /* Unmistakably right-aligned compact user bubble (zero loud 'YOU' header!) */
                IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_END }) {
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.75f, 0.55f),
                                    .max_w = ig_pct(86.0f) },
                        .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .radius_rem = 0.75f },
                    }) {
                        IG_TEXT_BIND(t->text_sig, &(ig_text_t){
                            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                        });
                    }
                }
            } else {
                /* Left-aligned open borderless Agent prose + indented Workbench Tool-Call rows */
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.42f), .pad = ig_pad_xy_rem(0.08f, 0.12f),
                                    .w = ig_pct(100.0f) }) {
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.28f), .align_y = IG_CENTER }) {
                        IG_ICON(IG_ICON_SPARKLES, &(ig_icon_spec_t){
                            .size_rem = 0.78f, .fg_tok = IG_TOK_ACCENT_FG,
                        });
                        IG_TEXT("Agent", &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                        });
                    }

                    /* Open borderless prose directly on chat surface */
                    IG_TEXT_BIND(t->text_sig, &(ig_text_t){
                        .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                    });

                    /* Compact indented Workbench Tool-Call rows underneath */
                    if (t->step_count > 0u) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.20f),
                                        .pad = ig_pad_trbl_rem(0.08f, 0.0f, 0.0f, 0.65f),
                                        .w = ig_pct(100.0f) },
                        }) {
                            for (uint32_t si = 0u; si < t->step_count; si++) {
                                const studio_tool_step_t *sp = &t->steps[si];
                                studio_step_ud_t *su = (studio_step_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(*su));
                                if (su) { su->st = st; su->turn_idx = i; su->step_idx = si; }

                                if (sp->has_code) {
                                    /* Clickable expandable code tool-step row (>= 24px even at 12px font!) */
                                    char a11y[96];
                                    const char *lbl_now = ig_sig_get_str(ctx, sp->label_sig);
                                    snprintf(a11y, sizeof(a11y), "Toggle C11 code for %s",
                                             (lbl_now && lbl_now[0]) ? lbl_now : "studio.c");
                                    ig_node_t row = ig_build_box(ctx, &(ig_box_t){
                                        .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN,
                                                    .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.35f),
                                                    .pad = ig_pad_xy_rem(0.50f, 0.28f),
                                                    .w = ig_pct(100.0f), .min_h = ig_rem(2.05f) },
                                        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.42f },
                                        .role   = IG_A11Y_ROLE_BUTTON,
                                        .a11y_label = a11y,
                                    });
                                    if (!ig_node_is_null(row)) {
                                        ig_style_t rsty = *ig_node_get_style(ctx, row);
                                        rsty.cursor = IG_CURSOR_POINTER;
                                        ig_node_set_style(ctx, row, &rsty);
                                        ig_a11y_set_states(ctx, row, IG_A11Y_STATE_FOCUSABLE, true);
                                        ig_node_on(ctx, row, IG_EV_CLICK,    false, studio_on_toggle_step_code, su);
                                        ig_node_on(ctx, row, IG_EV_KEY_DOWN, false, studio_on_step_code_key,    su);
                                        IG_INTO(row) {
                                            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER, .wrap = true }) {
                                                (void)IG_REACTIVE_SLOT(sp->code_open_sig, studio_mount_step_chevron, su);
                                                IG_TEXT_BIND(sp->label_sig, &(ig_text_t){
                                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                                                    .monospace = true, .wrap = true,
                                                });
                                            }
                                            IG_TEXT("Code", &(ig_text_t){
                                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                                            });
                                        }
                                    }
                                    (void)IG_SHOW(sp->code_open_sig, studio_mount_step_code, NULL, su);
                                } else {
                                    /* Crisp 1-line Workbench tool status row */
                                    IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                                        .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.35f),
                                                        .pad = ig_pad_xy_rem(0.35f, 0.14f) }) {
                                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.38f), .align_y = IG_CENTER, .wrap = true }) {
                                            (void)IG_REACTIVE_SLOT(sp->status_sig, studio_mount_step_icon, su);
                                            IG_TEXT_BIND(sp->label_sig, &(ig_text_t){
                                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                                            });
                                        }
                                        IG_TEXT_BIND(sp->metric_sig, &(ig_text_t){
                                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true,
                                        });
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

static void studio_mount_webgpu_progress(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    IG_MOUNT(ctx, parent) {
        IG_PROGRESS_BAR(&(ig_progress_t){
            .label = "Model download & shader compile",
            .value = st->ai_progress_sig,
            .tone  = IG_TONE_ACCENT,
        });
    }
}

static void studio_mount_model_popover_body(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    int32_t backend = ig_sig_get_i32(ctx, st->ai_backend_sig);

    IG_MOUNT(ctx, parent) {
        if (backend == 0) {
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.45f), .w = ig_pct(100.0f) }) {
                IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                    .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.35f) }) {
                    IG_TEXT("OpenAI-compatible SSE endpoint", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                    });
                    IG_BADGE(&(ig_badge_t){ .text = "Recommended", .tone = IG_TONE_SUCCESS });
                }
                IG_TEXT("Full multi-turn Workbench tool loop (read, patch, compile, audit, pins & A/B).", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
                IG_TEXTFIELD(&(ig_textfield_t){
                    .doc         = st->endpoint_doc,
                    .placeholder = "http://localhost:11434/v1/chat/completions",
                    .a11y_label  = "Local AI endpoint URL",
                });
                IG_TEXT("Model name (7B+ tool-calling recommended)", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
                IG_TEXTFIELD(&(ig_textfield_t){
                    .doc         = st->model_doc,
                    .placeholder = "qwen2.5-coder:7b",
                    .a11y_label  = "Local AI model name",
                    .on_change   = studio_on_model_doc_change, .ud = st,
                });
                IG_TEXT("Run Ollama or llama.cpp with qwen2.5-coder:7b or qwen3:8b and CORS enabled (OLLAMA_ORIGINS=\"*\" ollama serve).", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true,
                });
            }
        } else {
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.50f), .w = ig_pct(100.0f) }) {
                IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                    .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.35f) }) {
                    IG_TEXT("In-Browser WebGPU", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                    });
                    IG_BADGE(&(ig_badge_t){ .text = "Experimental", .tone = IG_TONE_WARNING });
                }
                IG_TEXT("Experimental sandbox (single-turn C11 preview)", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
                {
                    ig_node_t msel = IG_SELECT(&(ig_select_t){
                        .options   = k_studio_webgpu_labels,
                        .count     = STUDIO_WEBGPU_MODEL_COUNT,
                        .selected  = st->ai_webgpu_model_sig,
                        .w         = ig_pct(100.0f),
                        .on_change = studio_on_webgpu_model_change,
                        .ud        = st,
                    });
                    if (!ig_node_is_null(msel)) {
                        ig_a11y_set_label(ctx, msel, "WebGPU model choice");
                    }
                }
                ig_node_t load_btn = IG_BUTTON(&(ig_btn_t){
                    .label = "Load WebGPU Model", .icon = IG_ICON_ZAP,
                    .variant = IG_BTN_SOLID,
                    .on_click = studio_on_webgpu_load_click, .ud = st,
                });
                if (!ig_node_is_null(load_btn)) {
                    ig_layout_in_t lbi = *ig_node_get_layout(ctx, load_btn);
                    lbi.width = ig_pct(100.0f);
                    ig_node_set_layout(ctx, load_btn, &lbi);
                }
                /* IG_SHOW guarantees 0px height when hidden and clean in-flow layout when loading! */
                {
                    ig_node_t ps = IG_SHOW(st->ai_show_progress, studio_mount_webgpu_progress, NULL, st);
                    if (!ig_node_is_null(ps)) {
                        ig_layout_in_t pli = *ig_node_get_layout(ctx, ps);
                        pli.width = ig_pct(100.0f);
                        ig_node_set_layout(ctx, ps, &pli);
                    }
                }
                /* Full-width wrapping status well — NEVER a non-wrapping IG_BADGE! */
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.55f, 0.42f),
                                .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .radius_rem = 0.42f },
                }) {
                    IG_TEXT_BIND(st->ai_status_sig, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                    });
                }
                IG_TEXT("0 bytes fetched until you click Load. For multi-turn Workbench tools, use Local Server with a 7B+ model.", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true,
                });
            }
        }
    }
}

static void studio_mount_replay_btn(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    IG_MOUNT(ctx, parent) {
        IG_ICON_BUTTON(&(ig_icon_btn_t){
            .icon       = IG_ICON_PLAY,
            .a11y_label = "Replay demo",
            .tooltip    = "Reset demo to clean start",
            .variant    = IG_BTN_GHOST,
            .on_click   = studio_on_replay_click,
            .ud         = st,
        });
    }
}

static void studio_mount_telemetry_pill(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    IG_MOUNT(ctx, parent) {
        IG_BADGE(&(ig_badge_t){
            .label_sig = st->telemetry_sig,
            .tone_sig  = st->telemetry_tone_sig,
        });
    }
}

static void studio_mount_demo_ctx_bar(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    IG_MOUNT(ctx, parent) {
        ig_node_t btn = IG_BUTTON(&(ig_btn_t){
            .label_sig  = st->ctx_btn_label_sig,
            .a11y_label = "Run contextual Workbench action",
            .icon       = IG_ICON_ARROW_RIGHT,
            .variant    = IG_BTN_SOLID,
            .on_click   = studio_on_ctx_action_click, .ud = st,
        });
        if (!ig_node_is_null(btn)) {
            ig_layout_in_t li = *ig_node_get_layout(ctx, btn);
            li.width = ig_pct(100.0f);
            ig_node_set_layout(ctx, btn, &li);
        }
    }
}

static void studio_mount_demo_footer(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.42f), .w = ig_pct(100.0f), .no_shrink = true },
        }) {
            /* ONE contextual action button (Watch WCAG fix / Bake Option A / Fix 2 open pins) */
            {
                ig_node_t cb = IG_SHOW(st->ctx_visible_sig, studio_mount_demo_ctx_bar, NULL, st);
                if (!ig_node_is_null(cb)) {
                    ig_layout_in_t li = *ig_node_get_layout(ctx, cb);
                    li.width       = ig_pct(100.0f);
                    li.flex_shrink = 0.0f;
                    ig_node_set_layout(ctx, cb, &li);
                }
            }
            studio_hairline(ctx);
            /* Self-explanatory Demo Footer: Stream (tok/s) [10 | 100 | 1k] + live tok/s pill + Local AI -> */
            IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.32f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.32f), .align_y = IG_CENTER, .wrap = true }) {
                    ig_node_t lbl_full = IG_TEXT("Stream (tok/s)", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                        .show_from_bp = IG_FROM_BP(IG_BP_SM),
                    });
                    ig_node_t lbl_short = IG_TEXT("tok/s", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                        .show_until_bp = IG_UNTIL_BP(IG_BP_XS),
                    });
                    ig_node_t rate_seg = IG_SEGMENTED(&(ig_segmented_t){
                        .labels     = k_studio_rate_labels,
                        .count      = 3u,
                        .active     = st->rate_sig,
                        .a11y_label = "Simulated live SSE token stream speed",
                        .on_change  = studio_on_rate_change,
                        .ud         = st,
                    });
                    ig_tooltip_mgr_t *tt = (st->app && st->app->tooltips)
                        ? st->app->tooltips : (st->app ? ig_win_tooltips(ctx, st->app->win) : NULL);
                    if (tt) {
                        const char *tip = "Simulates live SSE token streaming speed so you can see Igni's retained UI stay smooth up to 1,000 tok/s.";
                        if (!ig_node_is_null(rate_seg))  ig_tooltip_attach(tt, rate_seg,  tip);
                        if (!ig_node_is_null(lbl_full))  ig_tooltip_attach(tt, lbl_full,  tip);
                        if (!ig_node_is_null(lbl_short)) ig_tooltip_attach(tt, lbl_short, tip);
                    }
                    (void)IG_SHOW(st->telemetry_visible_sig, studio_mount_telemetry_pill, NULL, st);
                }
                ig_node_t try_btn = IG_BUTTON(&(ig_btn_t){
                    .label      = "Local AI",
                    .a11y_label = "Switch to Local AI Chat",
                    .icon       = IG_ICON_ARROW_RIGHT,
                    .variant    = IG_BTN_GHOST,
                    .on_click   = studio_on_try_local_ai_click,
                    .ud         = st,
                });
                if (!ig_node_is_null(try_btn)) {
                    ig_layout_in_t tli = *ig_node_get_layout(ctx, try_btn);
                    tli.pad = ig_pad_xy_rem(0.40f, 0.28f);
                    ig_node_set_layout(ctx, try_btn, &tli);
                }
            }
        }
    }
}

static void studio_mount_local_ctx_pill(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                        .wrap = true, .gap = ig_rem(0.35f),
                        .pad = ig_pad_xy_rem(0.55f, 0.32f), .w = ig_pct(100.0f), .no_shrink = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .radius_rem = 0.50f },
        }) {
            IG_BADGE(&(ig_badge_t){
                .label_sig = st->ctx_label_sig,
                .tone_sig  = st->ctx_tone_sig,
            });
            IG_BUTTON(&(ig_btn_t){
                .label_sig  = st->ctx_btn_label_sig,
                .a11y_label = "Send Workbench context to Local AI",
                .icon       = IG_ICON_ARROW_RIGHT,
                .variant    = IG_BTN_SOLID,
                .on_click   = studio_on_ctx_action_click, .ud = st,
            });
        }
    }
}

static void studio_mount_local_ai_composer(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    static const char *const k_backend_labels[2] = { "Local Server", "WebGPU" };

    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.42f), .w = ig_pct(100.0f), .no_shrink = true },
        }) {
            /* Live Workbench Pin / A-B / Error Context Pill when present */
            {
                ig_node_t cp = IG_SHOW(st->ctx_visible_sig, studio_mount_local_ctx_pill, NULL, st);
                if (!ig_node_is_null(cp)) {
                    ig_layout_in_t cli = *ig_node_get_layout(ctx, cp);
                    cli.width       = ig_pct(100.0f);
                    cli.flex_shrink = 0.0f;
                    ig_node_set_layout(ctx, cp, &cli);
                }
            }

            /* Real Local AI Prompt Composer */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.38f),
                            .pad = ig_pad_rem(0.52f), .w = ig_pct(100.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.60f,
                            .inner_rim = 0.12f },
            }) {
                IG_TEXTAREA(&(ig_textarea_t){
                    .doc             = st->prompt_doc,
                    .placeholder     = "Ask local AI to build or refine C11 UI...",
                    .a11y_label      = "Agent prompt composer",
                    .min_rows        = 2u,
                    .max_rows        = 4u,
                    .submit_on_enter = true,
                    .on_submit       = studio_on_prompt_submit,
                    .ud              = st,
                });
                IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                    .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.35f) }) {
                    st->model_pop_anchor = IG_BUTTON(&(ig_btn_t){
                        .label_sig  = st->model_btn_label,
                        .a11y_label = "Configure local AI model",
                        .icon       = IG_ICON_SLIDERS,
                        .variant    = IG_BTN_GHOST,
                        .on_click   = studio_on_model_btn_click, .ud = st,
                    });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.30f), .align_y = IG_CENTER, .wrap = true }) {
                        (void)IG_SHOW(st->telemetry_visible_sig, studio_mount_telemetry_pill, NULL, st);
                        IG_BUTTON(&(ig_btn_t){
                            .label_sig  = st->ai_send_label_sig,
                            .a11y_label = "Send prompt to local AI",
                            .icon       = IG_ICON_ARROW_RIGHT,
                            .variant    = IG_BTN_SOLID,
                            .on_click   = studio_on_send_click, .ud = st,
                        });
                    }
                }
            }

            /* Clean Model Picker Popover (owned in the same scope as its anchor!) */
            IG_POPOVER(&(ig_popover_t){
                .open       = st->model_pop_open,
                .anchor     = st->model_pop_anchor,
                .side       = IG_SIDE_TOP,
                .max_w      = ig_rem(24.0f),
                .a11y_label = "Local AI model settings",
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.55f),
                                .w = ig_rem(22.0f), .max_w = ig_pct(100.0f) },
                }) {
                    IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                        .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.35f) }) {
                        IG_TEXT("Model & Runtime", &(ig_text_t){
                            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
                        });
                        IG_BADGE(&(ig_badge_t){ .text = "100% Local", .tone = IG_TONE_SUCCESS });
                    }
                    IG_SEGMENTED(&(ig_segmented_t){
                        .labels     = k_backend_labels,
                        .count      = 2u,
                        .active     = st->ai_backend_sig,
                        .a11y_label = "AI runtime backend",
                        .on_change  = studio_on_backend_change, .ud = st,
                    });
                    IG_REACTIVE_SLOT(st->ai_backend_sig, studio_mount_model_popover_body, st);
                }
            }
        }
    }
}

static void studio_mount_mobile_tabs(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    int32_t active = ig_sig_get_i32(ctx, st->mobile_tab_sig);
    IG_MOUNT(ctx, parent) {
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.30f), .w = ig_pct(100.0f), .wrap = true, .align_y = IG_CENTER }) {
            studio_btn_ud_t *u0 = (studio_btn_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(*u0));
            studio_btn_ud_t *u1 = (studio_btn_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(*u1));
            if (u0) { u0->st = st; u0->idx = 0u; }
            if (u1) { u1->st = st; u1->idx = 1u; }
            ig_node_t b0 = IG_BUTTON(&(ig_btn_t){
                .label = "Agent", .a11y_label = "Switch to Agent pane",
                .variant = (active == 0) ? IG_BTN_SOLID : IG_BTN_SURFACE,
                .on_click = studio_on_mobile_tab_click, .ud = u0,
            });
            ig_node_t b1 = IG_BUTTON(&(ig_btn_t){
                .label_sig = st->mobile_wb_label_sig,
                .a11y_label = "Switch to Workbench pane",
                .variant = (active == 1) ? IG_BTN_SOLID : IG_BTN_SURFACE,
                .on_click = studio_on_mobile_tab_click, .ud = u1,
            });
            if (!ig_node_is_null(b0)) {
                if (active != 0) site_btn_borderless(ctx, b0);
                ig_layout_in_t li = *ig_node_get_layout(ctx, b0);
                li.flex_grow = 1.0f;
                li.pad       = ig_pad_xy_rem(0.45f, 0.35f);
                ig_node_set_layout(ctx, b0, &li);
            }
            if (!ig_node_is_null(b1)) {
                if (active != 1) site_btn_borderless(ctx, b1);
                ig_layout_in_t li = *ig_node_get_layout(ctx, b1);
                li.flex_grow = 1.0f;
                li.pad       = ig_pad_xy_rem(0.45f, 0.35f);
                ig_node_set_layout(ctx, b1, &li);
            }
        }
    }
}

/* ==================== Scope Cleanup (0 Leaks / 0 UAF on Route Leave) ==================== */

static void studio_unmount_cleanup(void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    ig_ctx_t   *ctx = st->ctx;
    site_app_t *app = st->app;

    st->session_gen++;
    st->compile_gen++;
    st->ai_req_gen++;
    st->pending_tool_active = false;

    if (ctx) {
        studio_cancel_step_timer(st);
        if (!ig_frame_sub_is_null(st->frame_sub)) {
            ig_frame_sub_cancel(ctx, st->frame_sub);
            st->frame_sub = IG_FRAME_SUB_NULL;
        }
    }
    if (app) {
        app->studio_tick_fn = NULL;
        app->studio_real_wb = NULL;
        if (app->studio_wb == st) app->studio_wb = NULL;
        if (app->studio_ai_reg_fn) app->studio_ai_reg_fn(NULL, NULL);
        if (app->studio_ai_send_fn && st->ai_busy) {
            app->studio_ai_send_fn(STUDIO_AI_OP_CANCEL, "", 0u);
        }
        if (ctx && app->studio_detach_fn && !ig_node_is_null(st->stage_root)) {
            app->studio_detach_fn(ctx, app, st->stage_root);
        }
    }

    for (uint32_t i = 0u; i < STUDIO_MAX_TURNS; i++) {
        studio_turn_free_owned(&st->turns[i]);
    }
    ig_str_buf_free(&st->streamer.script_buf);
    ig_str_buf_free(&st->streamer.buf);
    ig_str_buf_free(&st->current_src);

    if (ctx) {
        if (ig_doc_is_alive(ctx, st->prompt_doc))   ig_doc_destroy(ctx, st->prompt_doc);
        if (ig_doc_is_alive(ctx, st->endpoint_doc)) ig_doc_destroy(ctx, st->endpoint_doc);
        if (ig_doc_is_alive(ctx, st->model_doc))    ig_doc_destroy(ctx, st->model_doc);
        ig_ab_enable(ctx, st->prev_ab_enabled);
    }

    st->real_wb = NULL;
    st->ctx     = NULL;
}

/* ==================== Main Studio Section Mount (#/studio) ==================== */

static void studio_mount_section(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ctx || !app) return;

    studio_wb_t *st = (studio_wb_t *)ig_scope_calloc(ctx, 1u, sizeof(studio_wb_t));
    if (!st) return;
    st->app                = app;
    st->ctx                = ctx;
    st->prev_ab_enabled    = ig_ab_is_enabled(ctx);
    st->chat_pinned_bottom = true;
    st->wb_ab_picked       = -1;
    st->last_compile_ok    = true;
    ig_str_buf_init(&st->streamer.script_buf, ig_alloc_default());
    ig_str_buf_init(&st->streamer.buf,        ig_alloc_default());
    ig_str_buf_init(&st->current_src,         ig_alloc_default());

    app->studio_wb         = st;
    app->studio_host_scope = ig_scope_current(ctx);

    /* Scope-owned reactive signals */
    st->compact_sig           = ig_sig_bool(ctx, studio_is_compact_width(ctx, app, parent));
    st->mobile_tab_sig        = ig_sig_i32(ctx, 0);
    st->mobile_wb_label_sig   = ig_sig_str(ctx, "Workbench");
    st->split_ratio_sig       = ig_sig_f32(ctx, 0.34f);

    st->session_sig           = ig_sig_i32(ctx, (int32_t)STUDIO_SESS_BUILD_AUDIT);
    st->is_guided_sig         = ig_sig_bool(ctx, true);
    st->rate_sig              = ig_sig_i32(ctx, (int32_t)STUDIO_RATE_100);
    st->stream_active_sig     = ig_sig_bool(ctx, false);
    st->telemetry_visible_sig = ig_sig_bool(ctx, false);
    st->telemetry_sig         = ig_sig_str(ctx, "");
    st->telemetry_tone_sig    = ig_sig_i32(ctx, (int32_t)IG_TONE_ACCENT);
    st->turns_rev_sig         = ig_sig_i32(ctx, 0);

    st->ctx_visible_sig       = ig_sig_bool(ctx, false);
    st->ctx_label_sig         = ig_sig_str(ctx, "");
    st->ctx_btn_label_sig     = ig_sig_str(ctx, "");
    st->ctx_tone_sig          = ig_sig_i32(ctx, (int32_t)IG_TONE_ACCENT);

    st->prompt_doc            = ig_doc_create(ctx, "");
    st->endpoint_doc          = ig_doc_create(ctx, "http://localhost:11434/v1/chat/completions");
    st->model_doc             = ig_doc_create(ctx, "qwen2.5-coder:7b");
    st->model_pop_open        = ig_sig_bool(ctx, false);
    st->model_btn_label       = ig_sig_str(ctx, "Model: qwen2.5");
    st->ai_backend_sig        = ig_sig_i32(ctx, 0);
    st->ai_webgpu_model_sig   = ig_sig_i32(ctx, 0);
    st->ai_status_sig         = ig_sig_str(ctx, "0 bytes fetched");
    st->ai_status_tone        = ig_sig_i32(ctx, (int32_t)IG_TONE_DEFAULT);
    st->ai_progress_sig       = ig_sig_f32(ctx, 0.0f);
    st->ai_show_progress      = ig_sig_bool(ctx, false);
    st->ai_busy_sig           = ig_sig_bool(ctx, false);
    st->ai_send_label_sig     = ig_sig_str(ctx, "Send");
    st->ai_webgpu_ready_sig   = ig_sig_bool(ctx, false);

    if (app->studio_ai_reg_fn) {
        app->studio_ai_reg_fn(studio_on_ai_host_event, app);
    }
    ig_on_cleanup(ctx, studio_unmount_cleanup, st);

    /* Unified frame-paced SSE streamer subscription (0% idle CPU when stream_active_sig == false) */
    st->frame_sub = ig_on_frame(ctx, st->stream_active_sig, studio_stream_on_frame, st);

    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .fill = true, .w = ig_pct(100.0f), .h = ig_grow(1.0f),
                        .pad = ig_pad_xy_rem(0.65f, 0.45f), .gap = ig_rem(0.45f),
                        .clip_overflow = true },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Igni Agentic UI Studio",
        }) {
            st->studio_root = ig_builder_parent(ctx);

            /* ── Mobile / Narrow (< LG) 2-Tab Top Switcher ────────────────── */
            st->mobile_bar = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .no_shrink = true },
                .role   = IG_A11Y_ROLE_TABLIST, .a11y_label = "Studio pane switcher",
            });
            IG_INTO(st->mobile_bar) {
                ig_node_t mt_slot = IG_REACTIVE_SLOT(st->mobile_tab_sig, studio_mount_mobile_tabs, st);
                if (!ig_node_is_null(mt_slot)) {
                    ig_layout_in_t mli = *ig_node_get_layout(ctx, mt_slot);
                    mli.width       = ig_pct(100.0f);
                    mli.flex_shrink = 0.0f;
                    ig_node_set_layout(ctx, mt_slot, &mli);
                }
            }

            /* ── Calm 2-Pane Split (>= LG: 34% Agent | 66% Real Workbench) ── */
            ig_split_nodes_t sp = ig_build_split_pane(ctx, &(ig_split_pane_t){
                .ratio         = st->split_ratio_sig,
                .default_ratio = 0.34f,
                .min_ratio     = 0.28f,
                .max_ratio     = 0.46f,
                .fill          = true,
                .a11y_label    = "Agent chat and Workbench divider",
            });
            st->split_pane_a = sp.pane_a;
            st->split_handle = sp.handle;
            st->split_pane_b = sp.pane_b;

            /* ── LEFT PANE: Calm Agentic Harness Chat ─────────────────────── */
            IG_INTO(sp.pane_a) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .fill = true, .w = ig_pct(100.0f), .h = ig_grow(1.0f),
                                .pad = ig_pad_xy_rem(0.70f, 0.55f), .gap = ig_rem(0.50f),
                                .clip_overflow = true },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.75f,
                                .elev = IG_ELEV_1, .inner_rim = 0.145f },
                    .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Agentic Harness Chat",
                }) {
                    /* ONE Slim 1-Row Top Bar (~36-40px): Thread Dropdown + '+' New Chat + Replay */
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .align_y = IG_CENTER,
                                    .gap = ig_rem(0.28f), .no_shrink = true },
                    }) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .w = ig_grow(1.0f), .min_w = ig_rem(5.0f) },
                        }) {
                            ig_node_t sel = IG_SELECT(&(ig_select_t){
                                .options   = k_studio_thread_labels,
                                .count     = STUDIO_SESSION_COUNT,
                                .selected  = st->session_sig,
                                .w         = ig_pct(100.0f),
                                .on_change = studio_on_thread_select_change,
                                .ud        = st,
                            });
                            if (!ig_node_is_null(sel)) {
                                ig_a11y_set_label(ctx, sel, "Chat thread");
                                ig_layout_in_t sli = *ig_node_get_layout(ctx, sel);
                                sli.pad   = ig_pad_xy_rem(0.60f, 0.28f);
                                sli.min_h = ig_rem(2.10f);
                                ig_node_set_layout(ctx, sel, &sli);
                            }
                        }
                        IG_ICON_BUTTON(&(ig_icon_btn_t){
                            .icon       = IG_ICON_PLUS,
                            .a11y_label = "New local AI chat",
                            .tooltip    = "New Chat",
                            .variant    = IG_BTN_GHOST,
                            .on_click   = studio_on_new_chat_click,
                            .ud         = st,
                        });
                        (void)IG_SHOW(st->is_guided_sig, studio_mount_replay_btn, NULL, st);
                    }

                    studio_hairline(ctx);

                    /* Scrollable Borderless Chat Thread (starts ~65px from top of Studio pane!) */
                    st->chat_scroll = ig_build_box(ctx, &(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .fill = true, .w = ig_pct(100.0f),
                                    .h = ig_grow(1.0f), .min_h = ig_rem(4.0f),
                                    .gap = ig_rem(0.75f), .pad = ig_pad_xy_rem(0.05f, 0.15f),
                                    .scroll_y = true, .auto_gutter = true },
                        .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Agent conversation transcript",
                    });
                    if (!ig_node_is_null(st->chat_scroll)) {
                        ig_node_on(ctx, st->chat_scroll, IG_EV_SCROLL, false, studio_on_chat_scroll, st);
                        IG_INTO(st->chat_scroll) {
                            ig_node_t tr_slot = IG_REACTIVE_SLOT(st->turns_rev_sig, studio_mount_chat_turns, st);
                            if (!ig_node_is_null(tr_slot)) {
                                ig_layout_in_t tli = *ig_node_get_layout(ctx, tr_slot);
                                tli.width       = ig_pct(100.0f);
                                tli.gap_y       = ig_rem(0.75f);
                                tli.flex_shrink = 0.0f;
                                ig_node_set_layout(ctx, tr_slot, &tli);
                            }
                        }
                    }

                    /* Mode-Adaptive Footer: Demo Action + Speed Strip vs Local AI Composer */
                    {
                        ig_node_t ftr = IG_SHOW(st->is_guided_sig,
                                                studio_mount_demo_footer,
                                                studio_mount_local_ai_composer, st);
                        if (!ig_node_is_null(ftr)) {
                            ig_layout_in_t fli = *ig_node_get_layout(ctx, ftr);
                            fli.width       = ig_pct(100.0f);
                            fli.flex_shrink = 0.0f;
                            ig_node_set_layout(ctx, ftr, &fli);
                        }
                    }
                }
            }

            /* ── RIGHT PANE: 100% REAL Shared Igni Workbench ──────────────── */
            IG_INTO(sp.pane_b) {
                ig_node_t wb_host = ig_build_box(ctx, &(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .fill = true, .w = ig_pct(100.0f), .h = ig_grow(1.0f),
                                .clip_overflow = true },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .radius_rem = 0.75f,
                                .elev = IG_ELEV_1, .inner_rim = 0.145f },
                });

                ig_wb_config_t wb_cfg;
                memset(&wb_cfg, 0, sizeof(wb_cfg));
                wb_cfg.embedded                = true;
                wb_cfg.hide_theme_btn          = false;
                wb_cfg.hide_reload_btn         = false;
                wb_cfg.badge_text              = "WORKBENCH";
                wb_cfg.initial_status          = "GPU Telemetry Card \xC2\xB7 0 issues";
                wb_cfg.ud                      = st;
                wb_cfg.ops.now_ms              = studio_wb_now_ms;
                wb_cfg.ops.on_reload_request   = studio_wb_on_reload_req;
                wb_cfg.ops.on_comments_changed = studio_wb_on_comments_changed;
                wb_cfg.ops.on_ab_changed       = studio_wb_on_ab_changed;

                st->real_wb = ig_wb_mount(ctx, app->win, wb_host, &wb_cfg);
                if (st->real_wb) {
                    app->studio_real_wb = st->real_wb;
                    app->studio_tick_fn = studio_real_wb_tick_bridge;

                    ig_node_t stage = ig_wb_stage_root(st->real_wb);
                    st->stage_root  = stage;
                    if (ig_node_is_alive(ctx, stage)) {
                        ig_layout_in_t sli = *ig_node_get_layout(ctx, stage);
                        sli.pad         = ig_pad_rem(1.15f);
                        sli.gap_x       = ig_rem(0.75f);
                        sli.gap_y       = ig_rem(0.75f);
                        sli.scroll_y    = true;
                        sli.auto_gutter = true;
                        ig_node_set_layout(ctx, stage, &sli);
                    }
                }
            }
        }
    }

    if (!ig_node_is_null(st->studio_root)) {
        ig_node_on(ctx, st->studio_root, IG_EV_KEY_DOWN, true, studio_on_key_capture, st);
    }
    (void)ig_effect_create(ctx, studio_bp_watch_effect, st);
    studio_sync_panes_visibility(st);

    /* Boot calmly on Build & Audit with live 0ms default telemetry card (0% idle CPU) */
    studio_select_session(st, STUDIO_SESS_BUILD_AUDIT, false, false);
}

#endif /* IGNI_FLAGSHIP_SITE_VIEW_STUDIO_H */
