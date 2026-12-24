#ifndef IGNI_FLAGSHIP_SITE_VIEW_STUDIO_H
#define IGNI_FLAGSHIP_SITE_VIEW_STUDIO_H

#include "site_state.h"
#include "site_studio_demos.h"
#include "site_studio_ai.h"

/* ==================== Section 6: Agentic UI Studio (#/studio) ====================
 *
 * Calm, uncluttered 2-pane Agentic Coding Harness:
 *   - Left (~34% on >= LG): Agentic Chat + 3 Guided Workflows + + New Chat
 *     + Unified SSE-style Token Streamer (120 / 1,000 / 10,000 tok/s + Instant)
 *     + Collapsible inline read-only C11 code viewer (zero permanent code editor!)
 *     + Bidirectional Workbench context pills + Clean Model Picker IG_POPOVER
 *   - Right (~66% on >= LG): 100% REAL shared Igni Workbench (`ig_wb_mount`, embedded=true)
 *   - Narrow / Mobile (< LG): Clean 2-tab top switcher (`Agent` | `Workbench · ...`)
 */

/* Forward declarations */
static void studio_compile_source(studio_wb_t *st, const char *src, uint32_t turn_idx);
static void studio_execute_step_action(studio_wb_t *st, studio_step_action_t action, uint32_t turn_idx);
static void studio_start_guided_step(studio_wb_t *st, uint32_t step_idx, bool auto_continue);
static void studio_cancel_step_timer(studio_wb_t *st);
static void studio_stop_stream(studio_wb_t *st, const char *status_lbl, ig_tone_t tone);
static void studio_sync_panes_visibility(studio_wb_t *st);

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
    studio_compile_source(st, src, st->turn_count > 0u ? (st->turn_count - 1u) : 0u);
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
    st->last_compile_ok   = true;
    st->last_compile_ms   = 0.0;
    st->last_audit_issues = ig_wb_run_stage_audit(st->real_wb, &aud) ? aud.total_issues : 0u;
    st->wb_stage_updated  = false;
    ig_wb_notify_guest_reloaded(st->real_wb, ++st->reload_gen, 0.2, "GPU Telemetry Card", false);
    ig_wb_set_status(st->real_wb, "GPU Telemetry Card \xC2\xB7 0 issues", NULL);
    studio_sync_context_and_mobile(st);
}

/* ==================== Compile + Real Workbench Stage Audit Bridge ==================== */

static void studio_on_compile_result(ig_ctx_t *ctx, site_app_t *app, bool ok,
                                     double compile_ms, uint32_t bin_bytes,
                                     uint32_t lint_warnings, const char *diag, void *ud) {
    (void)bin_bytes; (void)lint_warnings; (void)ud;
    studio_wb_t *st = studio_wb_get(app);
    if (!ctx || !app || !st || !st->real_wb) return;

    st->last_compile_ok = ok;
    st->last_compile_ms = compile_ms;

    if (!ok) {
        snprintf(st->last_compile_err, sizeof(st->last_compile_err), "%s",
                 (diag && diag[0]) ? diag : "C11 compilation failed.");
        ig_wb_set_status(st->real_wb, "Build failed", st->last_compile_err);
        if (st->compile_turn_idx < st->turn_count) {
            IG_BATCH(ctx) {
                ig_sig_set_str(ctx, st->turns[st->compile_turn_idx].tool_badge_sig, "Edit studio.c \xC2\xB7 Build error");
                ig_sig_set_i32(ctx, st->turns[st->compile_turn_idx].tool_tone_sig, (int32_t)IG_TONE_DANGER);
            }
        }
        st->compile_pending_audit     = false;
        st->compile_pending_bp_check  = false;
        st->compile_pending_ab_open   = false;
        st->compile_pending_drop_pins = false;
        st->compile_pending_pins_fix  = false;
        studio_sync_context_and_mobile(st);
        return;
    }

    st->last_compile_err[0] = '\0';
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

    /* Post-compile guided actions driven against the REAL shared Workbench */
    if (st->compile_pending_bp_check) {
        st->compile_pending_bp_check = false;
        ig_wb_set_breakpoint(st->real_wb, IG_WB_BP_XS);
        ig_wb_audit_summary_t xs_aud;
        memset(&xs_aud, 0, sizeof(xs_aud));
        if (ig_wb_run_stage_audit(st->real_wb, &xs_aud) && xs_aud.total_issues > st->last_audit_issues) {
            st->last_audit_issues = xs_aud.total_issues;
        }
        ig_wb_set_breakpoint(st->real_wb, IG_WB_BP_FULL);
    }

    if (st->compile_pending_ab_open) {
        st->compile_pending_ab_open = false;
        st->wb_ab_baked = false;
        ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_REVIEW);
        (void)ig_wb_ab_select(st->real_wb, "edge_card_redesign", 0);
    }

    if (st->compile_pending_drop_pins) {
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
    }

    if (st->compile_pending_pins_fix) {
        st->compile_pending_pins_fix = false;
        ig_wb_set_breakpoint(st->real_wb, IG_WB_BP_XS);
        (void)ig_wb_run_stage_audit(st->real_wb, &aud);
        st->last_audit_issues = aud.total_issues;
        ig_wb_set_breakpoint(st->real_wb, IG_WB_BP_FULL);
    }

    st->compile_pending_audit = false;

    /* Update Workbench status bar & active turn tool pill */
    char wb_st[128];
    snprintf(wb_st, sizeof(wb_st), "studio.c \xC2\xB7 %.0f ms \xC2\xB7 %u %s",
             compile_ms, (unsigned)st->last_audit_issues,
             st->last_audit_issues == 1u ? "issue" : "issues");
    ig_wb_set_status(st->real_wb, wb_st, NULL);

    if (st->compile_turn_idx < st->turn_count) {
        char tb[64];
        if (st->last_audit_issues > 0u) {
            snprintf(tb, sizeof(tb), "studio.c \xC2\xB7 %u WCAG %s",
                     (unsigned)st->last_audit_issues,
                     st->last_audit_issues == 1u ? "issue" : "issues");
        } else {
            snprintf(tb, sizeof(tb), "studio.c \xC2\xB7 %.0f ms \xC2\xB7 0 issues", compile_ms);
        }
        IG_BATCH(ctx) {
            ig_sig_set_str(ctx, st->turns[st->compile_turn_idx].tool_badge_sig, tb);
            ig_sig_set_i32(ctx, st->turns[st->compile_turn_idx].tool_tone_sig,
                           (int32_t)(st->last_audit_issues == 0u ? IG_TONE_SUCCESS : IG_TONE_WARNING));
        }
    }

    studio_sync_context_and_mobile(st);
}

static void studio_compile_source(studio_wb_t *st, const char *src, uint32_t turn_idx) {
    if (!st || !st->ctx || !st->app || !st->real_wb || !src || !src[0]) return;
    ig_node_t stage = ig_wb_stage_root(st->real_wb);
    if (!ig_node_is_alive(st->ctx, stage)) return;

    ig_str_buf_set_cstr(&st->current_src, src);
    st->compile_turn_idx = turn_idx;
    ig_ab_begin_reload(st->ctx);

#ifdef __wasm__
    ig_wb_set_status(st->real_wb, "Compiling studio.c via cc.wasm...", NULL);
#endif
    if (st->app->studio_compile_fn) {
        st->app->studio_compile_fn(st->ctx, st->app, st->app->studio_host_scope, stage,
                                   src, strlen(src), studio_on_compile_result, st);
    }
}

/* ==================== Unified SSE-Style Frame-Paced Token Streamer ==================== */

static void studio_cancel_step_timer(studio_wb_t *st) {
    if (!st || !st->ctx) return;
    if (!ig_timer_is_null(st->step_timer)) {
        ig_timer_cancel(st->ctx, st->step_timer);
        st->step_timer = IG_TIMER_NULL;
    }
}

static void studio_stop_stream(studio_wb_t *st, const char *status_lbl, ig_tone_t tone) {
    if (!st || !st->ctx) return;
    st->streamer.streaming      = false;
    st->streamer.is_live_sse    = false;
    st->streamer.pending_action = STUDIO_ACT_NONE;
    IG_BATCH(st->ctx) {
        ig_sig_set_bool(st->ctx, st->stream_active_sig, false);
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
    if (!st->guided_auto || st->guided_paused) return;
    int32_t sid = ig_sig_get_i32(st->ctx, st->session_sig);
    if (sid < 0 || sid >= (int32_t)STUDIO_GUIDED_COUNT) return;
    const studio_session_spec_t *sess = studio_get_session((uint32_t)sid);
    if (st->guided_step < sess->step_count) {
        studio_start_guided_step(st, st->guided_step, true);
    }
}

static void studio_schedule_next_guided_step(studio_wb_t *st) {
    if (!st || !st->ctx || !st->guided_auto || st->guided_paused) return;
    int32_t sid = ig_sig_get_i32(st->ctx, st->session_sig);
    if (sid < 0 || sid >= (int32_t)STUDIO_GUIDED_COUNT) return;
    const studio_session_spec_t *sess = studio_get_session((uint32_t)sid);
    if (st->guided_step >= sess->step_count) {
        st->guided_auto = false;
        IG_BATCH(st->ctx) {
            ig_sig_set_bool(st->ctx, st->playing_sig, false);
            ig_sig_set_str(st->ctx, st->play_label_sig, "Play");
        }
        return;
    }
    int32_t rate = ig_sig_get_i32(st->ctx, st->rate_sig);
    uint64_t delay_ms = (rate == STUDIO_RATE_120) ? 380u
                      : (rate == STUDIO_RATE_1K)  ? 150u
                      : (rate == STUDIO_RATE_10K) ? 60u : 20u;
    studio_cancel_step_timer(st);
    st->step_timer = ig_timer_after(st->ctx, delay_ms, studio_step_timer_cb, st);
}

static void studio_execute_step_action(studio_wb_t *st, studio_step_action_t action, uint32_t turn_idx) {
    if (!st || !st->ctx || !st->real_wb) return;
    switch (action) {
        case STUDIO_ACT_COMPILE_AND_AUDIT:
            st->compile_pending_audit = true;
            studio_compile_source(st, k_studio_build_buggy, turn_idx);
            break;
        case STUDIO_ACT_COMPILE_FIX_AND_BP_CHECK:
            st->compile_pending_bp_check = true;
            studio_compile_source(st, k_studio_build_clean, turn_idx);
            break;
        case STUDIO_ACT_COMPILE_AB_OPEN_REVIEW:
            st->compile_pending_ab_open = true;
            studio_compile_source(st, k_studio_ab_live, turn_idx);
            break;
        case STUDIO_ACT_AB_SELECT_A:
            ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_REVIEW);
            (void)ig_wb_ab_select(st->real_wb, "edge_card_redesign", 1);
            if (turn_idx < st->turn_count) {
                IG_BATCH(st->ctx) {
                    ig_sig_set_str(st->ctx, st->turns[turn_idx].tool_badge_sig, "A/B Review \xC2\xB7 Option A active");
                    ig_sig_set_i32(st->ctx, st->turns[turn_idx].tool_tone_sig, (int32_t)IG_TONE_ACCENT);
                }
            }
            studio_sync_context_and_mobile(st);
            break;
        case STUDIO_ACT_AB_SELECT_B:
            ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_REVIEW);
            (void)ig_wb_ab_select(st->real_wb, "edge_card_redesign", 2);
            if (turn_idx < st->turn_count) {
                IG_BATCH(st->ctx) {
                    ig_sig_set_str(st->ctx, st->turns[turn_idx].tool_badge_sig, "A/B Review \xC2\xB7 Option B active");
                    ig_sig_set_i32(st->ctx, st->turns[turn_idx].tool_tone_sig, (int32_t)IG_TONE_SUCCESS);
                }
            }
            studio_sync_context_and_mobile(st);
            break;
        case STUDIO_ACT_COMPILE_AND_DROP_PINS:
            st->compile_pending_drop_pins = true;
            studio_compile_source(st, k_studio_pins_before, turn_idx);
            break;
        case STUDIO_ACT_COMPILE_PINS_FIX:
            st->compile_pending_pins_fix = true;
            studio_compile_source(st, k_studio_pins_after, turn_idx);
            break;
        case STUDIO_ACT_RESOLVE_PINS: {
            for (uint32_t i = 0u; i < st->pin_id_count; i++) {
                const char *reply = (i == 0u)
                    ? "Added .wrap = true to action row and verified 0 overflow at XS."
                    : "Added tinted status banner and reactive Deployment Progress bar.";
                (void)ig_wb_resolve_comment(st->real_wb, st->pin_ids[i], reply);
            }
            /* Also resolve any remaining open pins */
            uint32_t total = ig_wb_comment_count(st->real_wb);
            for (uint32_t i = 0u; i < total; i++) {
                ig_wb_comment_summary_t cs;
                if (ig_wb_get_comment_summary(st->real_wb, i, &cs) && !cs.resolved) {
                    (void)ig_wb_resolve_comment(st->real_wb, cs.id, "Resolved and verified with 0 WCAG issues.");
                }
            }
            ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_COMMENTS);
            if (turn_idx < st->turn_count) {
                IG_BATCH(st->ctx) {
                    ig_sig_set_str(st->ctx, st->turns[turn_idx].tool_badge_sig, "Review Pins \xC2\xB7 All resolved");
                    ig_sig_set_i32(st->ctx, st->turns[turn_idx].tool_tone_sig, (int32_t)IG_TONE_SUCCESS);
                }
            }
            studio_sync_context_and_mobile(st);
            break;
        }
        case STUDIO_ACT_NONE:
        default:
            break;
    }
}

static void studio_stream_finish_scripted(studio_wb_t *st, bool schedule_next) {
    if (!st || !st->ctx) return;
    studio_streamer_t *sm = &st->streamer;
    if (sm->script_src && sm->script_pos < sm->script_len) {
        size_t rem = sm->script_len - sm->script_pos;
        ig_str_buf_append(&sm->buf, sm->script_src + sm->script_pos, rem);
        sm->script_pos = sm->script_len;
        sm->tokens_emitted += (double)rem / 4.0;
        if (sm->turn_idx < st->turn_count) {
            ig_sig_set_str(st->ctx, st->turns[sm->turn_idx].text_sig, ig_str_buf_cstr(&sm->buf));
        }
    }

    int32_t rate = ig_sig_get_i32(st->ctx, st->rate_sig);
    char pill[64];
    if (rate == STUDIO_RATE_INSTANT) {
        snprintf(pill, sizeof(pill), "Instant \xC2\xB7 0.2 ms");
    } else {
        double tok_s = sm->measured_tok_s > 1.0 ? sm->measured_tok_s : studio_rate_target_tok_s(rate);
        double fms   = sm->last_frame_ms > 0.05 ? sm->last_frame_ms : 0.4;
        studio_format_tok_rate(tok_s, fms, false, pill, sizeof(pill));
    }

    studio_step_action_t act = sm->pending_action;
    uint32_t tidx            = sm->turn_idx;
    studio_stop_stream(st, pill, IG_TONE_SUCCESS);
    studio_chat_maybe_autoscroll(st);

    if (act != STUDIO_ACT_NONE) {
        studio_execute_step_action(st, act, tidx);
    }
    if (schedule_next) {
        studio_schedule_next_guided_step(st);
    }
}

static void studio_stream_on_frame(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ctx || !st || !st->streamer.streaming) {
        if (st && ctx) ig_sig_set_bool(ctx, st->stream_active_sig, false);
        return;
    }
    studio_streamer_t *sm = &st->streamer;

    /* Live SSE mode updates directly from host delta events; frame callback refreshes frame time */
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

    int32_t rate = ig_sig_get_i32(ctx, st->rate_sig);
    if (rate == STUDIO_RATE_INSTANT || ig_theme_reduced_motion(ctx)) {
        studio_stream_finish_scripted(st, true);
        return;
    }

    if (dt_sec < 0.001) dt_sec = 0.016;
    if (dt_sec > 0.050) dt_sec = 0.050;
    double target = studio_rate_target_tok_s(rate);
    sm->token_accum += dt_sec * target;

    uint32_t emit_toks = (uint32_t)sm->token_accum;
    if (emit_toks == 0u) return;
    sm->token_accum -= (double)emit_toks;

    /* Convert tokens (~4 UTF-8 bytes/token) to clean UTF-8 byte boundary */
    size_t want_bytes = (size_t)emit_toks * 4u;
    size_t next_pos   = sm->script_pos + want_bytes;
    if (next_pos > sm->script_len) next_pos = sm->script_len;
    while (next_pos < sm->script_len && ((unsigned char)sm->script_src[next_pos] & 0xC0u) == 0x80u) {
        next_pos++;
    }

    if (next_pos > sm->script_pos) {
        size_t chunk = next_pos - sm->script_pos;
        ig_str_buf_append(&sm->buf, sm->script_src + sm->script_pos, chunk);
        sm->script_pos = next_pos;
        sm->tokens_emitted += (double)chunk / 4.0;
    }

    double wall_ms   = (sm->last_ms > 0.0 && now_ms > sm->last_ms) ? (now_ms - sm->last_ms) : (dt_sec * 1000.0);
    double elapsed_s = (now_ms > sm->t0_ms) ? ((now_ms - sm->t0_ms) * 0.001) : dt_sec;
    double meas_tok  = (elapsed_s > 0.005) ? (sm->tokens_emitted / elapsed_s) : target;
    /* Keep early-frame wall-clock estimate smooth without wild spikes */
    if (elapsed_s < 0.04 && meas_tok > target * 1.35) meas_tok = target * 1.02;
    sm->measured_tok_s = meas_tok;
    sm->last_frame_ms  = wall_ms > 0.1 ? (wall_ms < 25.0 ? wall_ms : 16.6) : 0.4;
    sm->last_ms        = now_ms;

    char pill[64];
    studio_format_tok_rate(sm->measured_tok_s, sm->last_frame_ms, false, pill, sizeof(pill));

    IG_BATCH(ctx) {
        if (sm->turn_idx < st->turn_count) {
            ig_sig_set_str(ctx, st->turns[sm->turn_idx].text_sig, ig_str_buf_cstr(&sm->buf));
        }
        ig_sig_set_str(ctx, st->telemetry_sig, pill);
        ig_sig_set_i32(ctx, st->telemetry_tone_sig, (int32_t)IG_TONE_ACCENT);
    }
    studio_chat_maybe_autoscroll(st);

    if (sm->script_pos >= sm->script_len) {
        studio_stream_finish_scripted(st, true);
    }
}

static void studio_begin_scripted_stream(studio_wb_t *st, uint32_t turn_idx,
                                         const char *text, studio_step_action_t action) {
    if (!st || !st->ctx || !text) return;
    studio_streamer_t *sm = &st->streamer;
    ig_str_buf_set_cstr(&sm->buf, "");
    ig_str_buf_set_cstr(&sm->script_buf, text);
    sm->streaming      = true;
    sm->is_live_sse    = false;
    sm->turn_idx       = turn_idx;
    sm->script_src     = ig_str_buf_cstr(&sm->script_buf);
    sm->script_len     = sm->script_buf.len;
    sm->script_pos     = 0u;
    sm->t0_ms          = site_now_ms_f64(st->ctx);
    sm->last_ms        = sm->t0_ms;
    sm->token_accum    = 0.0;
    sm->tokens_emitted = 0.0;
    sm->last_frame_ms  = 0.4;
    sm->measured_tok_s = 0.0;
    sm->pending_action = action;

    int32_t rate = ig_sig_get_i32(st->ctx, st->rate_sig);
    if (rate == STUDIO_RATE_INSTANT || ig_theme_reduced_motion(st->ctx)) {
        studio_stream_finish_scripted(st, true);
        return;
    }
    char init_pill[64];
    studio_format_tok_rate(studio_rate_target_tok_s(rate), 0.4, false, init_pill, sizeof(init_pill));
    IG_BATCH(st->ctx) {
        ig_sig_set_str(st->ctx, st->telemetry_sig, init_pill);
        ig_sig_set_i32(st->ctx, st->telemetry_tone_sig, (int32_t)IG_TONE_ACCENT);
        ig_sig_set_bool(st->ctx, st->stream_active_sig, true);
    }
}

/* ==================== Guided Session Switching, Playback & Jump ==================== */

static void studio_start_guided_step(studio_wb_t *st, uint32_t step_idx, bool auto_continue) {
    if (!st || !st->ctx) return;
    int32_t sid = ig_sig_get_i32(st->ctx, st->session_sig);
    if (sid < 0 || sid >= (int32_t)STUDIO_GUIDED_COUNT) return;
    const studio_session_spec_t *sess = studio_get_session((uint32_t)sid);
    if (step_idx >= sess->step_count) return;

    const studio_guided_step_t *sp = &sess->steps[step_idx];
    st->guided_step   = step_idx + 1u;
    st->guided_auto   = auto_continue;
    st->guided_paused = false;

    IG_BATCH(st->ctx) {
        ig_sig_set_bool(st->ctx, st->playing_sig, auto_continue);
        ig_sig_set_str(st->ctx, st->play_label_sig, auto_continue ? "Pause" : "Play");
    }

    uint32_t tidx = studio_turn_append(st, STUDIO_ROLE_AGENT, "",
                                       sp->tool_label, sp->code_title,
                                       sp->code_src, NULL, (int32_t)step_idx);
    studio_begin_scripted_stream(st, tidx, sp->prompt_or_reply, sp->action);
}

static void studio_select_session(studio_wb_t *st, uint32_t session_idx, bool auto_play) {
    if (!st || !st->ctx || !st->real_wb) return;
    if (session_idx >= STUDIO_SESSION_COUNT) session_idx = 0u;
    const studio_session_spec_t *sess = studio_get_session(session_idx);

    studio_cancel_step_timer(st);
    studio_stop_stream(st, "Ready", IG_TONE_DEFAULT);
    studio_turns_clear(st);

    st->guided_step      = 0u;
    st->guided_paused    = false;
    st->guided_auto      = auto_play && (session_idx < STUDIO_GUIDED_COUNT);
    st->wb_ab_baked      = false;
    st->wb_ab_picked     = -1;
    st->wb_ab_selected   = 0;
    st->wb_stage_updated = false;
    st->chat_pinned_bottom = true;

    /* Reset Workbench chrome cleanly for the chosen workflow */
    ig_wb_set_breakpoint(st->real_wb, IG_WB_BP_FULL);
    ig_wb_clear_comments(st->real_wb);
    ig_wb_ab_clear_picks(st->real_wb);
    ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_NONE);

    bool is_guided = (session_idx < STUDIO_GUIDED_COUNT);
    IG_BATCH(st->ctx) {
        ig_sig_set_i32(st->ctx, st->session_sig, (int32_t)session_idx);
        ig_sig_set_bool(st->ctx, st->is_guided_sig, is_guided);
        ig_sig_set_bool(st->ctx, st->playing_sig, st->guided_auto);
        ig_sig_set_str(st->ctx, st->play_label_sig, st->guided_auto ? "Pause" : "Play");
    }

    if (is_guided) {
        (void)studio_turn_append(st, STUDIO_ROLE_USER, sess->user_prompt,
                                 NULL, NULL, NULL, NULL, -1);
        if (auto_play) {
            studio_start_guided_step(st, 0u, true);
        } else if (session_idx == STUDIO_SESS_BUILD_AUDIT) {
            /* Initial calm 0ms state for Build & Audit on route boot:
             * clean telemetry card live on stage, 0% idle CPU, ready to Play or Step! */
            studio_mount_default_guest(st);
            (void)studio_turn_append(st, STUDIO_ROLE_AGENT,
                                     "GPU Telemetry Card is mounted live on the Workbench stage (0 WCAG issues). Press Play or Next to watch the agent compile a buggy pass, run the live stage auditor, fix every defect, and verify XS width.",
                                     "studio.c \xC2\xB7 0 issues", "studio.c",
                                     k_studio_build_clean, NULL, 0);
            IG_BATCH(st->ctx) {
                ig_sig_set_str(st->ctx, st->telemetry_sig, "Ready");
                ig_sig_set_i32(st->ctx, st->telemetry_tone_sig, (int32_t)IG_TONE_SUCCESS);
            }
        }
    } else {
        /* + New Chat: keep stage clean and ready for user's own prompts */
        studio_mount_default_guest(st);
        IG_BATCH(st->ctx) {
            ig_sig_set_str(st->ctx, st->telemetry_sig, "Local AI");
            ig_sig_set_i32(st->ctx, st->telemetry_tone_sig, (int32_t)IG_TONE_DEFAULT);
        }
    }
    studio_sync_context_and_mobile(st);
}

static void studio_jump_to_guided_step(studio_wb_t *st, uint32_t target_step) {
    if (!st || !st->ctx) return;
    int32_t sid = ig_sig_get_i32(st->ctx, st->session_sig);
    if (sid < 0 || sid >= (int32_t)STUDIO_GUIDED_COUNT) return;
    const studio_session_spec_t *sess = studio_get_session((uint32_t)sid);
    if (target_step >= sess->step_count) target_step = sess->step_count - 1u;

    studio_cancel_step_timer(st);
    studio_stop_stream(st, "Jumped", IG_TONE_SUCCESS);
    studio_turns_clear(st);

    st->guided_auto   = false;
    st->guided_paused = false;
    st->guided_step   = target_step + 1u;
    IG_BATCH(st->ctx) {
        ig_sig_set_bool(st->ctx, st->playing_sig, false);
        ig_sig_set_str(st->ctx, st->play_label_sig, "Play");
    }

    (void)studio_turn_append(st, STUDIO_ROLE_USER, sess->user_prompt, NULL, NULL, NULL, NULL, -1);
    for (uint32_t i = 0u; i <= target_step; i++) {
        const studio_guided_step_t *sp = &sess->steps[i];
        uint32_t tidx = studio_turn_append(st, STUDIO_ROLE_AGENT, sp->prompt_or_reply,
                                           sp->tool_label, sp->code_title,
                                           sp->code_src, NULL, (int32_t)i);
        studio_execute_step_action(st, sp->action, tidx);
    }
    studio_chat_maybe_autoscroll(st);
}

/* ==================== + New Chat Live SSE / WebGPU AI Bridge ==================== */

static void studio_send_ai_prompt(studio_wb_t *st, const char *prompt_override, bool include_wb_ctx) {
    if (!st || !st->ctx || !st->app || !st->app->studio_ai_send_fn) return;
    studio_cancel_step_timer(st);
    studio_stop_stream(st, "Connecting...", IG_TONE_ACCENT);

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

    /* Switch cleanly into + New Chat if user typed directly while on a guided session */
    if (ig_sig_get_i32(st->ctx, st->session_sig) != (int32_t)STUDIO_SESS_NEW_CHAT) {
        studio_turns_clear(st);
        IG_BATCH(st->ctx) {
            ig_sig_set_i32(st->ctx, st->session_sig, (int32_t)STUDIO_SESS_NEW_CHAT);
            ig_sig_set_bool(st->ctx, st->is_guided_sig, false);
        }
    }

    (void)studio_turn_append(st, STUDIO_ROLE_USER, ps, NULL, NULL, NULL, NULL, -1);
    uint32_t agent_tidx = studio_turn_append(st, STUDIO_ROLE_AGENT, "",
                                             "Streaming response...", "studio.c",
                                             NULL, NULL, -1);

    /* Inject live Workbench context (open pins JSON, A/B JSON, compile/audit errors) */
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

    /* Arm unified streamer in live SSE mode */
    studio_streamer_t *sm = &st->streamer;
    ig_str_buf_set_cstr(&sm->buf, "");
    sm->streaming      = true;
    sm->is_live_sse    = true;
    sm->turn_idx       = agent_tidx;
    sm->t0_ms          = site_now_ms_f64(st->ctx);
    sm->last_ms        = sm->t0_ms;
    sm->tokens_emitted = 0.0;
    sm->measured_tok_s = 0.0;
    sm->pending_action = STUDIO_ACT_NONE;

    st->ai_busy = true;
    IG_BATCH(st->ctx) {
        ig_sig_set_bool(st->ctx, st->ai_busy_sig, true);
        ig_sig_set_str(st->ctx, st->ai_send_label_sig, "Stop");
        ig_sig_set_bool(st->ctx, st->stream_active_sig, true);
        ig_sig_set_str(st->ctx, st->telemetry_sig, "0 tok/s \xC2\xB7 SSE");
        ig_sig_set_i32(st->ctx, st->telemetry_tone_sig, (int32_t)IG_TONE_ACCENT);
    }

    int32_t backend = ig_sig_get_i32(st->ctx, st->ai_backend_sig);
    const char *cur_c = ig_str_buf_cstr(&st->current_src);
    if (backend == 1) {
        int32_t wm = ig_sig_get_i32(st->ctx, st->ai_webgpu_model_sig);
        if (wm < 0 || wm > 1) wm = 0;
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

static void studio_on_ai_host_event(uint32_t kind, uint32_t progress_pct,
                                    const char *text, uint32_t len, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *st = studio_wb_get(app);
    if (!app || !app->ctx || !st) return;
    ig_ctx_t *ctx = app->ctx;

    if (kind == STUDIO_AI_EV_DELTA) {
        studio_streamer_t *sm = &st->streamer;
        if (text && len > 0u && sm->turn_idx < st->turn_count) {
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
    uint32_t sn = len < (sizeof(short_msg) - 1u) ? len : (uint32_t)(sizeof(short_msg) - 1u);
    if (text && sn > 0u) memcpy(short_msg, text, sn);
    short_msg[sn] = '\0';

    if (kind == STUDIO_AI_EV_STATUS) {
        float frac = (float)progress_pct / 100.0f;
        if (frac < 0.0f) frac = 0.0f;
        if (frac > 1.0f) frac = 1.0f;
        IG_BATCH(ctx) {
            ig_sig_set_str(ctx, st->ai_status_sig, short_msg[0] ? short_msg : "Working...");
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
        st->ai_busy = false;
        uint32_t tidx = st->streamer.turn_idx;
        double tok_s  = st->streamer.measured_tok_s > 1.0 ? st->streamer.measured_tok_s : 120.0;
        char done_pill[64];
        studio_format_tok_rate(tok_s, 0.4, true, done_pill, sizeof(done_pill));
        studio_stop_stream(st, done_pill, IG_TONE_SUCCESS);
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
            const char *ps = ig_str_buf_cstr(&prose_b);
            ig_sig_set_str(ctx, st->turns[tidx].text_sig,
                           (ps && ps[0]) ? ps : "Applied changes to studio.c and compiled live.");
        }
        if (act.has_code) {
            studio_turn_set_code_owned(st, tidx, "studio.c", ig_str_buf_cstr(&code_b));
            studio_compile_source(st, ig_str_buf_cstr(&code_b), tidx);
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
        st->ai_busy           = false;
        st->ai_webgpu_loading = false;
        uint32_t tidx = st->streamer.turn_idx;
        studio_stop_stream(st, "Local AI note", IG_TONE_WARNING);
        IG_BATCH(ctx) {
            ig_sig_set_bool(ctx, st->ai_busy_sig, false);
            ig_sig_set_str(ctx, st->ai_send_label_sig, "Send");
            ig_sig_set_bool(ctx, st->ai_show_progress, false);
            ig_sig_set_str(ctx, st->ai_status_sig, short_msg[0] ? short_msg : "AI request failed.");
            ig_sig_set_i32(ctx, st->ai_status_tone, (int32_t)IG_TONE_WARNING);
        }
        if (tidx < st->turn_count) {
            IG_BATCH(ctx) {
                ig_sig_set_str(ctx, st->turns[tidx].text_sig, short_msg[0] ? short_msg : "AI request failed.");
                ig_sig_set_str(ctx, st->turns[tidx].tool_badge_sig, "Local AI offline");
                ig_sig_set_i32(ctx, st->turns[tidx].tool_tone_sig, (int32_t)IG_TONE_WARNING);
            }
        }
    }
}

/* ==================== UI Callbacks ==================== */

typedef struct {
    studio_wb_t *st;
    uint32_t     idx;
} studio_btn_ud_t;

static void studio_on_session_click(ig_ev_t *ev, void *ud) {
    studio_btn_ud_t *u = (studio_btn_ud_t *)ud;
    if (!ev || !ev->ctx || !u || !u->st) return;
    studio_select_session(u->st, u->idx, u->idx < STUDIO_GUIDED_COUNT);
}

static void studio_on_play_pause_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st) return;
    int32_t sid = ig_sig_get_i32(ev->ctx, st->session_sig);
    if (sid < 0 || sid >= (int32_t)STUDIO_GUIDED_COUNT) return;
    const studio_session_spec_t *sess = studio_get_session((uint32_t)sid);

    if (st->streamer.streaming && !st->streamer.is_live_sse) {
        st->guided_paused = true;
        st->guided_auto   = false;
        studio_cancel_step_timer(st);
        IG_BATCH(ev->ctx) {
            ig_sig_set_bool(ev->ctx, st->stream_active_sig, false);
            ig_sig_set_bool(ev->ctx, st->playing_sig, false);
            ig_sig_set_str(ev->ctx, st->play_label_sig, "Play");
            ig_sig_set_str(ev->ctx, st->telemetry_sig, "Paused");
            ig_sig_set_i32(ev->ctx, st->telemetry_tone_sig, (int32_t)IG_TONE_WARNING);
        }
        return;
    }

    if (st->guided_paused && st->streamer.script_src && st->streamer.script_pos < st->streamer.script_len) {
        st->guided_paused      = false;
        st->guided_auto        = true;
        st->streamer.streaming = true;
        st->streamer.t0_ms     = site_now_ms_f64(ev->ctx);
        st->streamer.last_ms   = st->streamer.t0_ms;
        st->streamer.tokens_emitted = 0.0;
        IG_BATCH(ev->ctx) {
            ig_sig_set_bool(ev->ctx, st->stream_active_sig, true);
            ig_sig_set_bool(ev->ctx, st->playing_sig, true);
            ig_sig_set_str(ev->ctx, st->play_label_sig, "Pause");
        }
        return;
    }

    if (st->guided_step >= sess->step_count) {
        studio_select_session(st, (uint32_t)sid, true);
    } else {
        if (st->guided_step == 0u && (uint32_t)sid == STUDIO_SESS_BUILD_AUDIT && st->turn_count == 2u) {
            studio_turns_clear(st);
            (void)studio_turn_append(st, STUDIO_ROLE_USER, sess->user_prompt, NULL, NULL, NULL, NULL, -1);
        }
        studio_start_guided_step(st, st->guided_step, true);
    }
}

static void studio_on_next_step_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st) return;
    int32_t sid = ig_sig_get_i32(ev->ctx, st->session_sig);
    if (sid < 0 || sid >= (int32_t)STUDIO_GUIDED_COUNT) return;
    const studio_session_spec_t *sess = studio_get_session((uint32_t)sid);

    studio_cancel_step_timer(st);
    st->guided_auto   = false;
    st->guided_paused = false;
    IG_BATCH(ev->ctx) {
        ig_sig_set_bool(ev->ctx, st->playing_sig, false);
        ig_sig_set_str(ev->ctx, st->play_label_sig, "Play");
    }

    if (st->streamer.streaming && !st->streamer.is_live_sse) {
        studio_stream_finish_scripted(st, false);
        return;
    }
    if (st->guided_step >= sess->step_count) {
        studio_select_session(st, (uint32_t)sid, false);
        if ((uint32_t)sid == STUDIO_SESS_BUILD_AUDIT) {
            /* Clear the initial idle intro turn before stepping from step 0 */
            studio_turns_clear(st);
            (void)studio_turn_append(st, STUDIO_ROLE_USER, sess->user_prompt, NULL, NULL, NULL, NULL, -1);
        }
        studio_start_guided_step(st, 0u, false);
    } else {
        if (st->guided_step == 0u && (uint32_t)sid == STUDIO_SESS_BUILD_AUDIT && st->turn_count == 2u) {
            /* Replace initial idle intro turn cleanly when stepping into Step 0 */
            studio_turns_clear(st);
            (void)studio_turn_append(st, STUDIO_ROLE_USER, sess->user_prompt, NULL, NULL, NULL, NULL, -1);
        }
        studio_start_guided_step(st, st->guided_step, false);
    }
}

static void studio_on_replay_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st) return;
    int32_t sid = ig_sig_get_i32(ev->ctx, st->session_sig);
    if (sid < 0 || sid >= (int32_t)STUDIO_GUIDED_COUNT) sid = 0;
    studio_select_session(st, (uint32_t)sid, true);
}

static void studio_on_rate_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ctx || !st) return;
    if (idx == STUDIO_RATE_INSTANT && st->streamer.streaming && !st->streamer.is_live_sse) {
        studio_stream_finish_scripted(st, st->guided_auto);
    }
}

static void studio_on_toggle_code_click(ig_ev_t *ev, void *ud) {
    studio_btn_ud_t *u = (studio_btn_ud_t *)ud;
    if (!ev || !ev->ctx || !u || !u->st || u->idx >= u->st->turn_count) return;
    ig_sig_t csig = u->st->turns[u->idx].code_open_sig;
    ig_sig_set_bool(ev->ctx, csig, !ig_sig_get_bool(ev->ctx, csig));
}

static void studio_on_jump_turn_click(ig_ev_t *ev, void *ud) {
    studio_btn_ud_t *u = (studio_btn_ud_t *)ud;
    if (!ev || !ev->ctx || !u || !u->st) return;
    studio_jump_to_guided_step(u->st, u->idx);
}

static void studio_on_ctx_pill_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st || !st->real_wb) return;
    int32_t sid = ig_sig_get_i32(ev->ctx, st->session_sig);
    bool is_new_chat = (sid == (int32_t)STUDIO_SESS_NEW_CHAT);

    studio_cancel_step_timer(st);
    st->guided_auto   = false;
    st->guided_paused = false;
    IG_BATCH(ev->ctx) {
        ig_sig_set_bool(ev->ctx, st->playing_sig, false);
        ig_sig_set_str(ev->ctx, st->play_label_sig, "Play");
    }

    if (st->ctx_kind == STUDIO_CTX_PINS) {
        if (is_new_chat) {
            studio_send_ai_prompt(st, "Address all open Workbench review pins cleanly in studio.c and resolve them.", true);
            return;
        }
        /* Guided bidirectional pin loop: read visitor's real pin text, compile clean fix & resolve! */
        char pin_note[192] = "Addressing your open Workbench review pin on the stage.";
        uint32_t total = ig_wb_comment_count(st->real_wb);
        for (uint32_t i = 0u; i < total; i++) {
            ig_wb_comment_summary_t cs;
            if (ig_wb_get_comment_summary(st->real_wb, i, &cs) && !cs.resolved) {
                snprintf(pin_note, sizeof(pin_note),
                         "Read your pin on \"%.28s\": \"%.56s\". Applying a clean responsive C11 update and resolving the pin in Workbench.",
                         cs.target_label[0] ? cs.target_label : "stage",
                         cs.text[0] ? cs.text : "Update requested");
                break;
            }
        }
        const char *target_src = (sid == (int32_t)STUDIO_SESS_REVIEW_PINS) ? k_studio_pins_after : k_studio_build_clean;
        uint32_t tidx = studio_turn_append(st, STUDIO_ROLE_AGENT, "",
                                           "Edit studio.c + Resolve Pins", "studio.c",
                                           target_src, NULL, -1);
        studio_compile_source(st, target_src, tidx);
        for (uint32_t i = 0u; i < total; i++) {
            ig_wb_comment_summary_t cs;
            if (ig_wb_get_comment_summary(st->real_wb, i, &cs) && !cs.resolved) {
                (void)ig_wb_resolve_comment(st->real_wb, cs.id, "Updated studio.c and verified 0 WCAG issues.");
            }
        }
        ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_COMMENTS);
        studio_begin_scripted_stream(st, tidx, pin_note, STUDIO_ACT_NONE);
        studio_sync_context_and_mobile(st);
    } else if (st->ctx_kind == STUDIO_CTX_AB_BAKE) {
        if (is_new_chat) {
            studio_send_ai_prompt(st, "Bake the picked Workbench A/B Review winner into clean production C11 without ig_ab_register.", true);
            return;
        }
        int32_t win_opt = (st->wb_ab_picked >= 0) ? st->wb_ab_picked : st->wb_ab_selected;
        const char *wname = (win_opt == 1) ? "Option A (Metrics)"
                          : (win_opt == 2 ? "Option B (Rollout)" : "Original");
        const char *baked = studio_ab_baked_code(win_opt);
        char msg[224];
        snprintf(msg, sizeof(msg),
                 "Baked %s into clean production C11 (temporary ig_ab_register hooks stripped) and hot-reloaded the Workbench stage.",
                 wname);
        st->wb_ab_baked = true;
        ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_NONE);
        uint32_t tidx = studio_turn_append(st, STUDIO_ROLE_AGENT, "",
                                           "Bake Winner -> studio.c", "studio.c",
                                           baked, NULL, -1);
        studio_compile_source(st, baked, tidx);
        studio_begin_scripted_stream(st, tidx, msg, STUDIO_ACT_NONE);
        studio_sync_context_and_mobile(st);
    } else if (st->ctx_kind == STUDIO_CTX_AUTOFIX) {
        if (is_new_chat) {
            studio_send_ai_prompt(st, "Fix all compiler and WCAG stage audit issues while preserving functionality.", true);
            return;
        }
        uint32_t tidx = studio_turn_append(st, STUDIO_ROLE_AGENT, "",
                                           "Auto-Fix -> studio.c", "studio.c",
                                           k_studio_build_clean, NULL, -1);
        studio_compile_source(st, k_studio_build_clean, tidx);
        studio_begin_scripted_stream(st, tidx,
                                     "Applied semantic Stonebreak tokens and >= 24px wrapping controls; live stage audit now reports 0 WCAG issues.",
                                     STUDIO_ACT_NONE);
    }
}

static void studio_on_send_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st) return;
    if (st->ai_busy) {
        if (st->app && st->app->studio_ai_send_fn) {
            st->app->studio_ai_send_fn(STUDIO_AI_OP_CANCEL, "", 0u);
        }
        st->ai_busy = false;
        studio_stop_stream(st, "Stopped", IG_TONE_WARNING);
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
    if (wm < 0 || wm > 1) wm = 0;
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
        studio_send_ai_prompt(st, NULL, true);
        ev->prevent_default = true;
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

static void studio_mount_turn_code(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_btn_ud_t *u = (studio_btn_ud_t *)ud;
    if (!u || !u->st || u->idx >= u->st->turn_count) return;
    const studio_turn_t *t = &u->st->turns[u->idx];
    const char *src = studio_turn_code_str(t);
    if (!src || !src[0]) return;
    IG_MOUNT(ctx, parent) {
        ig_build_code_block_spec(ctx, &(ig_code_block_t){
            .title           = t->code_title[0] ? t->code_title : "studio.c",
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
        if (st->turn_count == 0u && sid == (int32_t)STUDIO_SESS_NEW_CHAT) {
            /* Clean empty state for + New Chat */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.75f), .pad = ig_pad_rem(1.0f),
                            .w = ig_pct(100.0f) },
                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.70f,
                            .elev = IG_ELEV_1, .inner_rim = 0.145f },
            }) {
                IG_TEXT("Start a local agent session", &(ig_text_t){
                    .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                });
                IG_TEXT("Ask a local Ollama/llama.cpp server or opt-in WebGPU model to generate, audit, or refine pure C11 UI live inside the Workbench stage. Zero network calls happen until you send.", &(ig_text_t){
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
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.25f),
                                .pad = ig_pad_xy_rem(0.80f, 0.60f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .radius_rem = 0.65f },
                }) {
                    IG_TEXT("YOU", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                    });
                    IG_TEXT_BIND(t->text_sig, &(ig_text_t){
                        .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                    });
                }
            } else {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.45f),
                                .pad = ig_pad_xy_rem(0.80f, 0.65f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.65f,
                                .elev = IG_ELEV_1, .inner_rim = 0.145f },
                }) {
                    IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                        .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.35f) }) {
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.30f), .align_y = IG_CENTER }) {
                            IG_ICON(IG_ICON_SPARKLES, &(ig_icon_spec_t){
                                .size_rem = 0.85f, .fg_tok = IG_TOK_ACCENT_FG,
                            });
                            IG_TEXT("AGENT", &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                            });
                        }
                        if (t->guided_step_idx >= 0) {
                            studio_btn_ud_t *ju = (studio_btn_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(*ju));
                            if (ju) { ju->st = st; ju->idx = (uint32_t)t->guided_step_idx; }
                            char jal[48];
                            snprintf(jal, sizeof(jal), "Jump to step %d", (int)t->guided_step_idx + 1);
                            IG_BUTTON(&(ig_btn_t){
                                .label = "Jump", .a11y_label = jal,
                                .variant = IG_BTN_GHOST,
                                .on_click = studio_on_jump_turn_click, .ud = ju,
                            });
                        }
                    }

                    IG_TEXT_BIND(t->text_sig, &(ig_text_t){
                        .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                    });

                    if (t->has_tool) {
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER, .wrap = true }) {
                            IG_BADGE(&(ig_badge_t){
                                .label_sig = t->tool_badge_sig,
                                .tone_sig  = t->tool_tone_sig,
                            });
                            if (t->has_code) {
                                studio_btn_ud_t *cu = (studio_btn_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(*cu));
                                if (cu) { cu->st = st; cu->idx = i; }
                                char cal[64];
                                snprintf(cal, sizeof(cal), "Toggle C11 source for step %u", (unsigned)i);
                                ig_node_t tb = IG_BUTTON(&(ig_btn_t){
                                    .label = "View C11", .a11y_label = cal,
                                    .icon = IG_ICON_CODE, .variant = IG_BTN_SURFACE,
                                    .on_click = studio_on_toggle_code_click, .ud = cu,
                                });
                                site_btn_borderless(ctx, tb);
                            }
                        }
                    }

                    if (t->has_code) {
                        studio_btn_ud_t *cu = (studio_btn_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(*cu));
                        if (cu) { cu->st = st; cu->idx = i; }
                        (void)IG_SHOW(t->code_open_sig, studio_mount_turn_code, NULL, cu);
                    }
                }
            }
        }
    }
}

static void studio_mount_model_popover_body(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    int32_t backend = ig_sig_get_i32(ctx, st->ai_backend_sig);

    IG_MOUNT(ctx, parent) {
        if (backend == 0) {
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.45f), .w = ig_pct(100.0f) }) {
                IG_TEXT("OpenAI-compatible SSE endpoint", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
                IG_TEXTFIELD(&(ig_textfield_t){
                    .doc         = st->endpoint_doc,
                    .placeholder = "http://localhost:11434/v1/chat/completions",
                    .a11y_label  = "Local AI endpoint URL",
                });
                IG_TEXT("Model name", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
                IG_TEXTFIELD(&(ig_textfield_t){
                    .doc         = st->model_doc,
                    .placeholder = "qwen2.5-coder:7b",
                    .a11y_label  = "Local AI model name",
                    .on_change   = studio_on_model_doc_change, .ud = st,
                });
                IG_TEXT("Run Ollama or llama.cpp locally with CORS enabled (OLLAMA_ORIGINS=\"*\" ollama serve). Streams live via SSE.", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true,
                });
            }
        } else {
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.45f), .w = ig_pct(100.0f) }) {
                IG_TEXT("In-Browser WebGPU Model (opt-in)", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
                IG_SEGMENTED(&(ig_segmented_t){
                    .labels = k_studio_webgpu_labels, .count = 2u,
                    .active = st->ai_webgpu_model_sig,
                    .a11y_label = "WebGPU model choice",
                    .on_change = studio_on_webgpu_model_change, .ud = st,
                });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Load WebGPU Model", .icon = IG_ICON_ZAP,
                        .variant = IG_BTN_SOLID,
                        .on_click = studio_on_webgpu_load_click, .ud = st,
                    });
                    IG_BADGE(&(ig_badge_t){
                        .label_sig = st->ai_status_sig, .tone_sig = st->ai_status_tone,
                    });
                }
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_pct(100.0f) },
                    .style  = { .visible_sig = st->ai_show_progress },
                }) {
                    IG_PROGRESS_BAR(&(ig_progress_t){
                        .label = "Model download & shader compile",
                        .value = st->ai_progress_sig,
                        .tone  = IG_TONE_ACCENT,
                    });
                }
                IG_TEXT("0 bytes fetched until you click Load. Weights stay cached locally in your browser.", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true,
                });
            }
        }
    }
}

static void studio_mount_session_pills(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    int32_t active = ig_sig_get_i32(ctx, st->session_sig);
    IG_MOUNT(ctx, parent) {
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.24f), .wrap = true, .w = ig_pct(100.0f) }) {
            for (uint32_t i = 0u; i < STUDIO_SESSION_COUNT; i++) {
                studio_btn_ud_t *u = (studio_btn_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(*u));
                if (u) { u->st = st; u->idx = i; }
                bool is_cur = (active == (int32_t)i);
                ig_node_t b = IG_BUTTON(&(ig_btn_t){
                    .label    = g_studio_sessions[i].label,
                    .variant  = is_cur ? IG_BTN_SOLID : IG_BTN_SURFACE,
                    .on_click = studio_on_session_click, .ud = u,
                });
                if (!ig_node_is_null(b)) {
                    if (!is_cur) site_btn_borderless(ctx, b);
                    ig_layout_in_t li = *ig_node_get_layout(ctx, b);
                    li.pad = ig_pad_xy_rem(0.50f, 0.28f);
                    ig_node_set_layout(ctx, b, &li);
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

static void studio_mount_guided_bar(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                        .wrap = true, .gap = ig_rem(0.32f),
                        .pad = ig_pad_xy_rem(0.55f, 0.36f), .w = ig_pct(100.0f), .no_shrink = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.55f },
        }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.25f), .align_y = IG_CENTER, .wrap = true }) {
                IG_BUTTON(&(ig_btn_t){
                    .label_sig = st->play_label_sig,
                    .a11y_label = "Play or pause guided walkthrough",
                    .icon = IG_ICON_PLAY, .variant = IG_BTN_SOLID,
                    .on_click = studio_on_play_pause_click, .ud = st,
                });
                ig_node_t nb = IG_BUTTON(&(ig_btn_t){
                    .label = "Next", .a11y_label = "Advance guided walkthrough one step",
                    .variant = IG_BTN_SURFACE,
                    .on_click = studio_on_next_step_click, .ud = st,
                });
                site_btn_borderless(ctx, nb);
                IG_BUTTON(&(ig_btn_t){
                    .label = "Replay", .a11y_label = "Replay guided session",
                    .variant = IG_BTN_GHOST,
                    .on_click = studio_on_replay_click, .ud = st,
                });
            }
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.30f), .align_y = IG_CENTER, .wrap = true }) {
                IG_SEGMENTED(&(ig_segmented_t){
                    .labels = k_studio_rate_labels, .count = 4u,
                    .active = st->rate_sig,
                    .a11y_label = "Streaming token throughput",
                    .on_change = studio_on_rate_change, .ud = st,
                });
                IG_BADGE(&(ig_badge_t){
                    .label_sig = st->telemetry_sig,
                    .tone_sig  = st->telemetry_tone_sig,
                });
            }
        }
    }
}

static void studio_mount_ctx_pill(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                        .wrap = true, .gap = ig_rem(0.35f),
                        .pad = ig_pad_xy_rem(0.60f, 0.36f), .w = ig_pct(100.0f), .no_shrink = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .radius_rem = 0.55f },
        }) {
            IG_BADGE(&(ig_badge_t){
                .label_sig = st->ctx_label_sig,
                .tone_sig  = st->ctx_tone_sig,
            });
            IG_BUTTON(&(ig_btn_t){
                .label_sig  = st->ctx_btn_label_sig,
                .a11y_label = "Send Workbench context to Agent",
                .icon = IG_ICON_ARROW_RIGHT, .variant = IG_BTN_SOLID,
                .on_click = studio_on_ctx_pill_click, .ud = st,
            });
        }
    }
}

/* ==================== Scope Cleanup (0 Leaks / 0 UAF on Route Leave) ==================== */

static void studio_unmount_cleanup(void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    ig_ctx_t   *ctx = st->ctx;
    site_app_t *app = st->app;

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

    for (uint32_t i = 0u; i < st->turn_count; i++) {
        free(st->turns[i].code_owned);
        st->turns[i].code_owned = NULL;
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
    ig_str_buf_init(&st->streamer.buf, ig_alloc_default());
    ig_str_buf_init(&st->current_src,  ig_alloc_default());

    app->studio_wb         = st;
    app->studio_host_scope = ig_scope_current(ctx);

    /* Scope-owned reactive signals */
    st->compact_sig         = ig_sig_bool(ctx, studio_is_compact_width(ctx, app, parent));
    st->mobile_tab_sig      = ig_sig_i32(ctx, 0);
    st->mobile_wb_label_sig = ig_sig_str(ctx, "Workbench");
    st->split_ratio_sig     = ig_sig_f32(ctx, 0.34f);

    st->session_sig         = ig_sig_i32(ctx, (int32_t)STUDIO_SESS_BUILD_AUDIT);
    st->is_guided_sig       = ig_sig_bool(ctx, true);
    st->playing_sig         = ig_sig_bool(ctx, false);
    st->play_label_sig      = ig_sig_str(ctx, "Play");
    st->rate_sig            = ig_sig_i32(ctx, (int32_t)STUDIO_RATE_120);
    st->stream_active_sig   = ig_sig_bool(ctx, false);
    st->telemetry_sig       = ig_sig_str(ctx, "Ready");
    st->telemetry_tone_sig  = ig_sig_i32(ctx, (int32_t)IG_TONE_SUCCESS);
    st->turns_rev_sig       = ig_sig_i32(ctx, 0);

    st->ctx_visible_sig     = ig_sig_bool(ctx, false);
    st->ctx_label_sig       = ig_sig_str(ctx, "");
    st->ctx_btn_label_sig   = ig_sig_str(ctx, "Send to Agent");
    st->ctx_tone_sig        = ig_sig_i32(ctx, (int32_t)IG_TONE_ACCENT);

    st->prompt_doc          = ig_doc_create(ctx, "");
    st->endpoint_doc        = ig_doc_create(ctx, "http://localhost:11434/v1/chat/completions");
    st->model_doc           = ig_doc_create(ctx, "qwen2.5-coder:7b");
    st->model_pop_open      = ig_sig_bool(ctx, false);
    st->model_btn_label     = ig_sig_str(ctx, "Model: qwen2.5");
    st->ai_backend_sig      = ig_sig_i32(ctx, 0);
    st->ai_webgpu_model_sig = ig_sig_i32(ctx, 0);
    st->ai_status_sig       = ig_sig_str(ctx, "0 bytes fetched");
    st->ai_status_tone      = ig_sig_i32(ctx, (int32_t)IG_TONE_DEFAULT);
    st->ai_progress_sig     = ig_sig_f32(ctx, 0.0f);
    st->ai_show_progress    = ig_sig_bool(ctx, false);
    st->ai_busy_sig         = ig_sig_bool(ctx, false);
    st->ai_send_label_sig   = ig_sig_str(ctx, "Send");
    st->ai_webgpu_ready_sig = ig_sig_bool(ctx, false);

    if (app->studio_ai_reg_fn) {
        app->studio_ai_reg_fn(studio_on_ai_host_event, app);
    }
    ig_on_cleanup(ctx, studio_unmount_cleanup, st);

    /* Unified frame-paced SSE streamer subscription (0% idle CPU when stream_active_sig == false) */
    st->frame_sub = ig_on_frame(ctx, st->stream_active_sig, studio_stream_on_frame, st);

    static const char *const k_backend_labels[2] = { "Local Server", "WebGPU" };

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

            /* ── LEFT PANE: Agentic Harness Chat ──────────────────────────── */
            IG_INTO(sp.pane_a) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .fill = true, .w = ig_pct(100.0f), .h = ig_grow(1.0f),
                                .pad = ig_pad_rem(0.75f), .gap = ig_rem(0.55f),
                                .scroll_y = true, .auto_gutter = true },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.75f,
                                .elev = IG_ELEV_1, .inner_rim = 0.145f },
                    .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Agentic Harness Chat",
                }) {
                    /* Compact Header + Session Switcher */
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.40f),
                                    .w = ig_pct(100.0f), .no_shrink = true },
                    }) {
                        IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                            .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.35f) }) {
                            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER }) {
                                IG_ICON(IG_ICON_TERMINAL, &(ig_icon_spec_t){
                                    .size_rem = 0.95f, .fg_tok = IG_TOK_ACCENT_FG,
                                });
                                ig_node_t h1 = IG_TEXT("Agentic Studio", &(ig_text_t){
                                    .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                                });
                                ig_a11y_set_role(ctx, h1, IG_A11Y_ROLE_HEADING);
                                ig_a11y_set_heading_level(ctx, h1, 1u);
                            }
                            IG_TEXT("Pure C11 \xC2\xB7 Workbench", &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true,
                            });
                        }
                        ig_node_t sp_slot = IG_REACTIVE_SLOT(st->session_sig, studio_mount_session_pills, st);
                        if (!ig_node_is_null(sp_slot)) {
                            ig_layout_in_t sli = *ig_node_get_layout(ctx, sp_slot);
                            sli.width       = ig_pct(100.0f);
                            sli.flex_shrink = 0.0f;
                            ig_node_set_layout(ctx, sp_slot, &sli);
                        }
                    }

                    /* Compact Guided Playback + Throughput Bar (120 / 1k / 10k / Instant) */
                    {
                        ig_node_t gb_slot = IG_SHOW(st->is_guided_sig, studio_mount_guided_bar, NULL, st);
                        if (!ig_node_is_null(gb_slot)) {
                            ig_layout_in_t gli = *ig_node_get_layout(ctx, gb_slot);
                            gli.width       = ig_pct(100.0f);
                            gli.flex_shrink = 0.0f;
                            ig_node_set_layout(ctx, gb_slot, &gli);
                        }
                    }

                    /* Scrollable Chat Thread (auto-scrolls only while pinned to bottom) */
                    st->chat_scroll = ig_build_box(ctx, &(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .fill = true, .w = ig_pct(100.0f),
                                    .h = ig_grow(1.0f), .min_h = ig_rem(4.0f),
                                    .gap = ig_rem(0.65f), .pad = ig_pad_xy_rem(0.10f, 0.15f),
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
                                tli.gap_y       = ig_rem(0.65f);
                                tli.flex_shrink = 0.0f;
                                ig_node_set_layout(ctx, tr_slot, &tli);
                            }
                        }
                    }

                    /* Bidirectional Workbench Context Pill (Pins / A/B Winner / Auto-Fix) */
                    {
                        ig_node_t cp_slot = IG_SHOW(st->ctx_visible_sig, studio_mount_ctx_pill, NULL, st);
                        if (!ig_node_is_null(cp_slot)) {
                            ig_layout_in_t cli = *ig_node_get_layout(ctx, cp_slot);
                            cli.width       = ig_pct(100.0f);
                            cli.flex_shrink = 0.0f;
                            ig_node_set_layout(ctx, cp_slot, &cli);
                        }
                    }

                    /* Calm Chat Composer + Clean Model Picker Popover */
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.40f),
                                    .pad = ig_pad_rem(0.55f), .w = ig_pct(100.0f), .no_shrink = true },
                        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.65f,
                                    .inner_rim = 0.12f },
                    }) {
                        IG_TEXTAREA(&(ig_textarea_t){
                            .doc             = st->prompt_doc,
                            .placeholder     = "Ask the agent to build, audit, or refine C11 UI...",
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
                            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER }) {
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

                    /* Clean Model Picker Popover (zero permanent config forms!) */
                    IG_POPOVER(&(ig_popover_t){
                        .open       = st->model_pop_open,
                        .anchor     = st->model_pop_anchor,
                        .side       = IG_SIDE_TOP,
                        .max_w      = ig_rem(21.0f),
                        .a11y_label = "Local AI model settings",
                    }) {
                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.55f), .w = ig_pct(100.0f) }) {
                            IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                                .align_y = IG_CENTER, .gap = ig_rem(0.35f) }) {
                                IG_TEXT("Model & Runtime", &(ig_text_t){
                                    .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
                                });
                                IG_BADGE(&(ig_badge_t){ .text = "100% Local", .tone = IG_TONE_SUCCESS });
                            }
                            IG_SEGMENTED(&(ig_segmented_t){
                                .labels = k_backend_labels, .count = 2u,
                                .active = st->ai_backend_sig,
                                .a11y_label = "AI runtime backend",
                                .on_change = studio_on_backend_change, .ud = st,
                            });
                            IG_REACTIVE_SLOT(st->ai_backend_sig, studio_mount_model_popover_body, st);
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
    studio_select_session(st, STUDIO_SESS_BUILD_AUDIT, false);
}

#endif /* IGNI_FLAGSHIP_SITE_VIEW_STUDIO_H */
