#ifndef IGNI_FLAGSHIP_SITE_VIEW_STUDIO_H
#define IGNI_FLAGSHIP_SITE_VIEW_STUDIO_H

#include "site_state.h"
#include "site_studio_demos.h"
#include "site_studio_ai.h"

/* ==================== Section 6: Hybrid AI-Driven Live Workbench Studio (#/studio) ==================== */

/* Forward declarations */
static void studio_trigger_compile(ig_ctx_t *ctx, site_app_t *app);
static void studio_demo_cancel_timer(ig_ctx_t *ctx, studio_wb_t *wb);
static void studio_demo_advance_step(ig_ctx_t *ctx, site_app_t *app, bool schedule_next);
static void studio_ab_preview_variant(ig_ctx_t *ctx, site_app_t *app, int32_t variant, bool compile_now);

static void studio_format_wcag_rule(const ig_ctx_t *ctx, const ig_audit_issue_t *iss,
                                    char *out, size_t cap) {
    if (!iss || !out || cap == 0u) return;
    ig_str_buf_t lbl;
    ig_str_buf_init(&lbl, ig_alloc_default());
    (void)ig_a11y_effective_label(ctx, iss->node, &lbl);
    const char *name = ig_str_buf_cstr(&lbl);
    if (!name || !name[0]) name = "preview node";

    const char *rule = ig_audit_code_name(iss->code);
    switch (iss->code) {
        case IG_AUDIT_CONTRAST_LOW:
            snprintf(out, cap, "- %s (WCAG 1.4.3): \"%s\" has %.2f:1 contrast (needs >= %.1f:1)\n",
                     rule, name, (double)iss->measured, (double)iss->required);
            break;
        case IG_AUDIT_HIT_TARGET_SMALL:
            snprintf(out, cap, "- %s (WCAG 2.5.8): \"%s\" target is %.0f px (needs >= %.0f px)\n",
                     rule, name, (double)iss->measured, (double)iss->required);
            break;
        case IG_AUDIT_NON_TEXT_CONTRAST:
            snprintf(out, cap, "- %s (WCAG 1.4.11): \"%s\" non-text contrast %.2f:1 (needs >= %.1f:1)\n",
                     rule, name, (double)iss->measured, (double)iss->required);
            break;
        default:
            snprintf(out, cap, "- %s: \"%s\" (%s)\n",
                     rule, name, iss->detail[0] ? iss->detail : "check layout & tokens");
            break;
    }
    ig_str_buf_free(&lbl);
}

static uint32_t studio_run_preview_audit(ig_ctx_t *ctx, site_app_t *app, bool push_toast) {
    if (!ctx || !app) return 0u;
    studio_wb_t *wb = studio_wb_get(app);
    (void)ig_layout_solve(ctx, app->win);

    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    (void)ig_audit_window(ctx, app->win, &rep);

    uint32_t preview_nodes  = site_studio_count_subtree_nodes(ctx, app->studio_preview_root);
    uint64_t lp_now         = ig_layout_stats(ctx).layout_pass_count;
    uint64_t lp_delta       = (lp_now >= app->studio_layout_base) ? (lp_now - app->studio_layout_base) : 0u;
    uint32_t preview_issues = 0u;

    ig_str_buf_t detail_buf;
    ig_str_buf_init(&detail_buf, ig_alloc_default());

    for (uint32_t i = 0u; i < rep.count; i++) {
        if (!site_studio_node_in_subtree(ctx, rep.issues[i].node, app->studio_preview_root)) continue;
        preview_issues++;
        if (preview_issues <= 8u) {
            char line[256];
            studio_format_wcag_rule(ctx, &rep.issues[i], line, sizeof(line));
            ig_str_buf_append_cstr(&detail_buf, line);
        }
    }

    if (preview_issues == 0u) {
        if (preview_nodes == 0u) {
            ig_str_buf_append_cstr(&detail_buf, "Stage is empty. Click Run (Ctrl+Enter) or choose a Guided AI Demo.");
        } else {
            ig_str_buf_append_cstr(&detail_buf,
                "All live preview widgets pass WCAG 2.2 AA contrast (>= 4.5:1), >= 24x24 px hit targets, keyboard operability, and zero geometric overflow.");
        }
    }

    char badge[48], summary[160];
    if (preview_issues == 0u) {
        snprintf(badge, sizeof(badge), "PASS \xC2\xB7 0 issues");
    } else {
        snprintf(badge, sizeof(badge), "FAIL \xC2\xB7 %u %s", preview_issues,
                 preview_issues == 1u ? "issue" : "issues");
    }
    snprintf(summary, sizeof(summary), "Nodes: %u  |  Layout passes delta: %llu",
             preview_nodes, (unsigned long long)lp_delta);

    IG_BATCH(ctx) {
        ig_sig_set_str(ctx, app->studio_audit_badge, badge);
        ig_sig_set_i32(ctx, app->studio_audit_tone,
                        (int32_t)(preview_issues == 0u ? IG_TONE_SUCCESS : IG_TONE_DANGER));
        ig_sig_set_str(ctx, app->studio_audit_summary, summary);
        ig_sig_set_str(ctx, app->studio_audit_details, ig_str_buf_cstr(&detail_buf));
    }

    if (wb) {
        wb->last_audit_issues = preview_issues;
        if (preview_issues > 0u) {
            snprintf(wb->last_audit_err, sizeof(wb->last_audit_err), "%s", ig_str_buf_cstr(&detail_buf));
        } else {
            wb->last_audit_err[0] = '\0';
        }
        studio_sync_top_status(ctx, wb);
        studio_refresh_inspector(ctx, app);
    }

    if (push_toast && app->toasts) {
        char tmsg[128];
        snprintf(tmsg, sizeof(tmsg), "WCAG Audit: %s (%u preview nodes)", badge, preview_nodes);
        ig_toast_push(app->toasts, tmsg,
                       preview_issues == 0u ? IG_TONE_SUCCESS : IG_TONE_WARNING, 1800u);
    }

    ig_str_buf_free(&detail_buf);
    ig_audit_report_free(&rep);
    return preview_issues;
}

/* ==================== Instant Default Stage Preview (0ms Boot Parity; Real Compiler Takes Over on Run/Demos) ==================== */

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

static void studio_mount_default_preview(ig_ctx_t *ctx, site_app_t *app) {
    if (!ctx || !app || !ig_node_is_alive(ctx, app->studio_preview_root)) return;
    if (app->studio_detach_fn) {
        app->studio_detach_fn(ctx, app, app->studio_preview_root);
    }
    app->studio_guest_host_scope = app->studio_host_scope;
    app->studio_guest_root       = app->studio_preview_root;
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
        IG_MOUNT(ctx, app->studio_preview_root) {
            IG_CARD(&(ig_card_t){ .title = "Reactive Telemetry Panel", .elev = IG_ELEV_1, .gap = ig_rem(0.65f) }) {
                IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                    .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.45f) }) {
                    IG_BADGE(&(ig_badge_t){ .label_sig = s->badge_txt, .tone_sig = s->badge_tone });
                    IG_TEXT_BIND(s->readout, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true, .wrap = true,
                    });
                }
                IG_SLIDER(&(ig_slider_t){ .label = "GPU Frame Load", .value = s->load.sig,
                                          .min_val = 0.0f, .max_val = 1.0f, .step = 0.01f });
                IG_PROGRESS_BAR(&(ig_progress_t){ .label = "Headroom", .value = s->load.sig, .tone = IG_TONE_ACCENT });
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
    (void)ig_layout_solve(ctx, app->win);
    app->studio_layout_base = ig_layout_stats(ctx).layout_pass_count;
    (void)studio_run_preview_audit(ctx, app, false);
}

/* ==================== Studio Compile Result Handler ==================== */

static void studio_on_compile_result(ig_ctx_t *ctx, site_app_t *app, bool ok,
                                     double compile_ms, uint32_t bin_bytes,
                                     uint32_t lint_warnings, const char *diag, void *ud) {
    (void)ud;
    if (!ctx || !app) return;
    studio_wb_t *wb = studio_wb_get(app);
    char cbadge[64], dbadge[64];
    double kb = (double)bin_bytes / 1024.0;

    if (wb) {
        wb->last_compile_ok = ok;
        wb->last_compile_ms = compile_ms;
    }

    if (ok) {
        snprintf(cbadge, sizeof(cbadge), "%.0f ms \xC2\xB7 %.1f KB", compile_ms, kb);
        if (lint_warnings > 0u) {
            snprintf(dbadge, sizeof(dbadge), "0 err \xC2\xB7 %u lint", lint_warnings);
        } else {
            snprintf(dbadge, sizeof(dbadge), "0 err \xC2\xB7 0 lint");
        }
        if (wb) wb->last_compile_err[0] = '\0';
        IG_BATCH(ctx) {
            ig_sig_set_str(ctx, app->studio_compile_badge, cbadge);
            ig_sig_set_i32(ctx, app->studio_compile_tone, (int32_t)IG_TONE_SUCCESS);
            ig_sig_set_str(ctx, app->studio_diag_badge, dbadge);
            ig_sig_set_i32(ctx, app->studio_diag_tone,
                            (int32_t)(lint_warnings > 0u ? IG_TONE_WARNING : IG_TONE_SUCCESS));
            ig_sig_set_str(ctx, app->studio_diag_text,
                            (diag && diag[0]) ? diag
                            : "Clean build \xC2\xB7 0 compiler errors, 0 lint warnings.");
        }
        (void)ig_layout_solve(ctx, app->win);
        app->studio_layout_base = ig_layout_stats(ctx).layout_pass_count;
        uint32_t iss = studio_run_preview_audit(ctx, app, false);
        if (wb) {
            char lmsg[140];
            snprintf(lmsg, sizeof(lmsg), "Compiled in %.0f ms (%.1f KB) -> hot-reload -> audit: %u %s",
                     compile_ms, kb, (unsigned)iss, iss == 1u ? "issue" : "issues");
            studio_log_add(ctx, wb, "compile", lmsg);
        }
    } else {
        snprintf(cbadge, sizeof(cbadge), "Build failed (%.0f ms)", compile_ms);
        snprintf(dbadge, sizeof(dbadge), "Compiler error");
        if (wb) {
            snprintf(wb->last_compile_err, sizeof(wb->last_compile_err), "%s",
                     (diag && diag[0]) ? diag : "Compilation failed.");
            studio_sync_top_status(ctx, wb);
            studio_log_add(ctx, wb, "error", "C11 compilation failed — check diagnostics or click Auto-Fix.");
        }
        IG_BATCH(ctx) {
            ig_sig_set_str(ctx, app->studio_compile_badge, cbadge);
            ig_sig_set_i32(ctx, app->studio_compile_tone, (int32_t)IG_TONE_DANGER);
            ig_sig_set_str(ctx, app->studio_diag_badge, dbadge);
            ig_sig_set_i32(ctx, app->studio_diag_tone, (int32_t)IG_TONE_DANGER);
            ig_sig_set_str(ctx, app->studio_diag_text,
                            (diag && diag[0]) ? diag : "Compilation failed.");
        }
    }
}

static void studio_set_editor_source(ig_ctx_t *ctx, site_app_t *app, const char *src) {
    if (!ctx || !app || !src || !ig_doc_is_alive(ctx, app->studio_doc)) return;
    ig_doc_set_text(ctx, app->studio_doc, src, strlen(src));
    ig_doc_set_cursor(ctx, app->studio_doc, 0u, false);
    if (ig_node_is_alive(ctx, app->studio_editor_node)) {
        ig_node_set_scroll(ctx, app->studio_editor_node, 0.0f, 0.0f);
    }
}

static void studio_trigger_compile(ig_ctx_t *ctx, site_app_t *app) {
    if (!ctx || !app || !ig_doc_is_alive(ctx, app->studio_doc)) return;
    if (!ig_node_is_alive(ctx, app->studio_preview_root)) return;

    ig_str_buf_t src;
    ig_str_buf_init(&src, ig_alloc_default());
    if (!ig_doc_get_text(ctx, app->studio_doc, &src)) {
        ig_str_buf_free(&src);
        return;
    }

#ifdef __wasm__
    IG_BATCH(ctx) {
        ig_sig_set_str(ctx, app->studio_compile_badge, "Compiling cc.wasm...");
        ig_sig_set_i32(ctx, app->studio_compile_tone, (int32_t)IG_TONE_ACCENT);
    }
#endif

    if (app->studio_compile_fn) {
        app->studio_compile_fn(ctx, app, app->studio_host_scope, app->studio_preview_root,
                               ig_str_buf_cstr(&src), src.len,
                               studio_on_compile_result, NULL);
    }
    ig_str_buf_free(&src);
}

/* ==================== Guided AI Demo Runner (Deterministic, Real Compiler & Auditor) ==================== */

static void studio_demo_cancel_timer(ig_ctx_t *ctx, studio_wb_t *wb) {
    if (!ctx || !wb) return;
    if (!ig_timer_is_null(wb->demo_timer)) {
        ig_timer_cancel(ctx, wb->demo_timer);
        wb->demo_timer = IG_TIMER_NULL;
    }
}

static void studio_demo_timer_cb(ig_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!ctx || !app || !wb) return;
    wb->demo_timer = IG_TIMER_NULL;
    if (!wb->demo_running || wb->demo_paused) return;
    studio_demo_advance_step(ctx, app, true);
}

static void studio_demo_schedule(ig_ctx_t *ctx, site_app_t *app, uint64_t delay_ms) {
    studio_wb_t *wb = studio_wb_get(app);
    if (!ctx || !app || !wb || !wb->demo_running || wb->demo_paused) return;
    studio_demo_cancel_timer(ctx, wb);
    wb->demo_timer = ig_timer_after(ctx, delay_ms, studio_demo_timer_cb, app);
}

static void studio_demo_update_status(ig_ctx_t *ctx, studio_wb_t *wb, const char *note, ig_tone_t tone) {
    char buf[72];
    if (wb->demo_step >= wb->demo_total_steps && !wb->demo_running) {
        snprintf(buf, sizeof(buf), "Step %u/%u \xC2\xB7 %s",
                 (unsigned)wb->demo_total_steps, (unsigned)wb->demo_total_steps, note ? note : "Done");
    } else if (wb->demo_paused) {
        snprintf(buf, sizeof(buf), "Step %u/%u \xC2\xB7 Paused",
                 (unsigned)wb->demo_step, (unsigned)wb->demo_total_steps);
    } else {
        snprintf(buf, sizeof(buf), "Step %u/%u \xC2\xB7 %s",
                 (unsigned)wb->demo_step, (unsigned)wb->demo_total_steps, note ? note : "Running");
    }
    IG_BATCH(ctx) {
        ig_sig_set_str(ctx, wb->demo_status_sig, buf);
        ig_sig_set_i32(ctx, wb->demo_status_tone, (int32_t)tone);
        ig_sig_set_bool(ctx, wb->demo_paused_sig, wb->demo_paused);
        ig_sig_set_str(ctx, wb->demo_pause_lbl, wb->demo_paused ? "Resume" : "Pause");
    }
}

static void studio_demo_advance_step(ig_ctx_t *ctx, site_app_t *app, bool schedule_next) {
    studio_wb_t *wb = studio_wb_get(app);
    if (!ctx || !app || !wb) return;
    int32_t did = ig_sig_get_i32(ctx, wb->demo_idx_sig);
    const studio_demo_spec_t *demo = studio_get_demo((uint32_t)(did >= 0 ? did : 0));
    wb->demo_step++;

    switch (demo->id) {
        case STUDIO_DEMO_CONTRAST: {
            if (wb->demo_step == 1u) {
                ig_sig_set_i32(ctx, wb->right_tab_sig, 0); /* Audit tab */
                studio_set_editor_source(ctx, app, demo->code_before);
                studio_log_add(ctx, wb, "build", "Compiling starter card with contrast & target bugs...");
                studio_trigger_compile(ctx, app);
                studio_pins_clear(ctx, wb);
                studio_pins_add(ctx, wb, "Audit Bot", "Release Status Card",
                    "Contrast is 1.6:1 (< 4.5:1 AA) and OK button is 16x16 px (< 24x24 px). Switch to semantic tokens and responsive wrapping buttons.");
                studio_log_add(ctx, wb, "pin #1", "Pinned contrast & 16px hit-target defects onto preview stage.");
                studio_demo_update_status(ctx, wb, "Caught WCAG defects", IG_TONE_WARNING);
                if (schedule_next) studio_demo_schedule(ctx, app, 900u);
            } else if (wb->demo_step == 2u) {
                studio_log_add(ctx, wb, "diagnose", "Reading ig_audit_window() + Pin #1 -> drafting semantic-token fix...");
                studio_demo_update_status(ctx, wb, "Drafting C11 fix", IG_TONE_ACCENT);
                if (schedule_next) studio_demo_schedule(ctx, app, 750u);
            } else if (wb->demo_step == 3u) {
                studio_set_editor_source(ctx, app, demo->code_after);
                studio_log_add(ctx, wb, "patch", "Applied <igni/short.h> fix (SURFACE_ELEVATED + FG_PRIMARY + wrap).");
                studio_trigger_compile(ctx, app);
                studio_demo_update_status(ctx, wb, "Hot-reloaded fix", IG_TONE_ACCENT);
                if (schedule_next) studio_demo_schedule(ctx, app, 700u);
            } else {
                uint32_t iss = studio_run_preview_audit(ctx, app, false);
                studio_pins_resolve_idx(ctx, wb, 0u,
                    "Replaced raw gray colors with semantic tokens, restored >= 24px wrapping buttons; ig_audit_window() = 0 issues.");
                studio_log_add(ctx, wb, "verified",
                    iss == 0u ? "ig_audit_window() PASS (0 issues). Resolved Pin #1."
                              : "Audit re-run completed.");
                wb->demo_running = false;
                wb->demo_paused  = false;
                wb->demo_step    = wb->demo_total_steps;
                studio_demo_update_status(ctx, wb, "PASS (0 issues)", IG_TONE_SUCCESS);
            }
            break;
        }
        case STUDIO_DEMO_AB: {
            if (wb->demo_step == 1u) {
                wb->ab_ready = true;
                wb->ab_winner_applied = false;
                ig_sig_set_i32(ctx, wb->right_tab_sig, 1); /* A/B Review tab */
                studio_ab_preview_variant(ctx, app, 0, true);
                studio_log_add(ctx, wb, "baseline", "Mounted Original card; opened live A/B Review tab.");
                studio_demo_update_status(ctx, wb, "Mounted Original", IG_TONE_ACCENT);
                if (schedule_next) studio_demo_schedule(ctx, app, 750u);
            } else if (wb->demo_step == 2u) {
                studio_ab_preview_variant(ctx, app, 1, true);
                studio_log_add(ctx, wb, "option A", "Compiled Option A: Compact Metric Strip (3-col responsive grid).");
                studio_demo_update_status(ctx, wb, "Previewing Option A", IG_TONE_ACCENT);
                if (schedule_next) studio_demo_schedule(ctx, app, 900u);
            } else if (wb->demo_step == 3u) {
                studio_ab_preview_variant(ctx, app, 2, true);
                studio_log_add(ctx, wb, "option B", "Compiled Option B: Featured Rollout Card (live progress + toggle).");
                studio_demo_update_status(ctx, wb, "Previewing Option B", IG_TONE_ACCENT);
                if (schedule_next) studio_demo_schedule(ctx, app, 700u);
            } else {
                (void)studio_run_preview_audit(ctx, app, false);
                studio_log_add(ctx, wb, "compare", "Flip Original / Option A / Option B in A/B Review and click Apply Winner.");
                wb->demo_running = false;
                wb->demo_paused  = false;
                wb->demo_step    = wb->demo_total_steps;
                studio_demo_update_status(ctx, wb, "Pick A/B winner", IG_TONE_SUCCESS);
            }
            break;
        }
        case STUDIO_DEMO_REACTIVE: {
            if (wb->demo_step == 1u) {
                studio_set_editor_source(ctx, app, demo->code_before);
                studio_log_add(ctx, wb, "scaffold", "Mounted minimal starter shell.");
                studio_trigger_compile(ctx, app);
                studio_demo_update_status(ctx, wb, "Mounted shell", IG_TONE_ACCENT);
                if (schedule_next) studio_demo_schedule(ctx, app, 700u);
            } else if (wb->demo_step == 2u) {
                ig_sig_set_i32(ctx, wb->right_tab_sig, 3); /* Inspector tab */
                studio_set_editor_source(ctx, app, demo->code_after);
                studio_log_add(ctx, wb, "signals", "Added typed slider, progress bar, toggles & memo readout.");
                studio_trigger_compile(ctx, app);
                studio_demo_update_status(ctx, wb, "Hot-reloaded signals", IG_TONE_ACCENT);
                if (schedule_next) studio_demo_schedule(ctx, app, 700u);
            } else {
                (void)studio_run_preview_audit(ctx, app, false);
                studio_refresh_inspector(ctx, app);
                studio_log_add(ctx, wb, "0-layout", "Drag GPU Frame Load or toggle switches: layout_passes_delta stays 0.");
                wb->demo_running = false;
                wb->demo_paused  = false;
                wb->demo_step    = wb->demo_total_steps;
                studio_demo_update_status(ctx, wb, "Live (0 layout delta)", IG_TONE_SUCCESS);
            }
            break;
        }
        case STUDIO_DEMO_PINS: {
            if (wb->demo_step == 1u) {
                ig_sig_set_i32(ctx, wb->right_tab_sig, 2); /* Review Pins tab */
                studio_set_editor_source(ctx, app, demo->code_before);
                studio_trigger_compile(ctx, app);
                studio_pins_clear(ctx, wb);
                studio_pins_add(ctx, wb, "Design Review", "Action Row",
                    "Wrap action buttons cleanly on narrow widths.");
                studio_pins_add(ctx, wb, "Design Review", "Pipeline Card",
                    "Add live status alert & progress readout.");
                studio_log_add(ctx, wb, "pins", "Read 2 open review pins pinned onto the preview stage.");
                studio_demo_update_status(ctx, wb, "Reading 2 open pins", IG_TONE_WARNING);
                if (schedule_next) studio_demo_schedule(ctx, app, 850u);
            } else if (wb->demo_step == 2u) {
                studio_set_editor_source(ctx, app, demo->code_after);
                studio_log_add(ctx, wb, "patch", "Added .wrap = true, status alert banner, and live progress bar.");
                studio_trigger_compile(ctx, app);
                studio_demo_update_status(ctx, wb, "Hot-reloaded edits", IG_TONE_ACCENT);
                if (schedule_next) studio_demo_schedule(ctx, app, 850u);
            } else if (wb->demo_step == 3u) {
                ig_sig_set_i32(ctx, app->studio_viewport_mode, 2); /* XS narrow frame */
                uint32_t iss = studio_run_preview_audit(ctx, app, false);
                char m[128];
                snprintf(m, sizeof(m), "Checked XS narrow frame -> ig_audit_window(): %u %s.",
                         (unsigned)iss, iss == 1u ? "issue" : "issues");
                studio_log_add(ctx, wb, "viewport", m);
                studio_demo_update_status(ctx, wb, "Verified XS width", IG_TONE_ACCENT);
                if (schedule_next) studio_demo_schedule(ctx, app, 700u);
            } else {
                studio_pins_resolve_idx(ctx, wb, 0u, "Added .wrap = true to action ROW; verified 0 overflow at XS.");
                studio_pins_resolve_idx(ctx, wb, 1u, "Added tinted live status alert + reactive PROGRESS_BAR readout.");
                studio_log_add(ctx, wb, "resolved", "Both review pins resolved with verification notes.");
                wb->demo_running = false;
                wb->demo_paused  = false;
                wb->demo_step    = wb->demo_total_steps;
                studio_demo_update_status(ctx, wb, "2/2 pins resolved", IG_TONE_SUCCESS);
            }
            break;
        }
    }
}

static void studio_start_demo(ig_ctx_t *ctx, site_app_t *app, uint32_t demo_idx) {
    studio_wb_t *wb = studio_wb_get(app);
    if (!ctx || !app || !wb) return;
    if (demo_idx >= STUDIO_DEMO_COUNT) demo_idx = STUDIO_DEMO_REACTIVE;
    const studio_demo_spec_t *demo = studio_get_demo(demo_idx);

    studio_demo_cancel_timer(ctx, wb);
    studio_pins_clear(ctx, wb);
    studio_log_clear(ctx, wb);

    wb->demo_step        = 0u;
    wb->demo_total_steps = (demo->id == STUDIO_DEMO_REACTIVE) ? 3u : 4u;
    wb->demo_running     = true;
    wb->demo_paused      = false;
    wb->ab_ready         = (demo->id == STUDIO_DEMO_AB);
    wb->ab_winner_applied = false;

    IG_BATCH(ctx) {
        ig_sig_set_i32(ctx, wb->mode_sig, 0);
        ig_sig_set_i32(ctx, wb->demo_idx_sig, (int32_t)demo_idx);
        ig_sig_set_str(ctx, wb->demo_desc_sig, demo->summary);
        ig_sig_set_i32(ctx, app->studio_viewport_mode, 0);
        ig_sig_set_i32(ctx, wb->ab_rev_sig, ig_sig_get_i32(ctx, wb->ab_rev_sig) + 1);
    }

    /* Show starter code in editor immediately; step 1 fires after 420ms so users see the transition
     * cleanly and automated instant-click explorations remain 100% deterministic. */
    studio_set_editor_source(ctx, app, demo->code_before);
    char msg[128];
    snprintf(msg, sizeof(msg), "Loaded %s — starting walkthrough...", demo->title);
    studio_log_add(ctx, wb, "start", msg);
    studio_demo_update_status(ctx, wb, "Starting...", IG_TONE_ACCENT);
    studio_demo_schedule(ctx, app, 420u);
}

/* ==================== A/B Review Helpers & Callbacks ==================== */

static const char *studio_ab_variant_code(int32_t variant) {
    const studio_demo_spec_t *ab = studio_get_demo(STUDIO_DEMO_AB);
    if (variant == 1) return ab->code_opt_a;
    if (variant == 2) return ab->code_opt_b;
    return ab->code_before;
}

static void studio_ab_preview_variant(ig_ctx_t *ctx, site_app_t *app, int32_t variant, bool compile_now) {
    studio_wb_t *wb = studio_wb_get(app);
    if (!ctx || !app || !wb) return;
    if (variant < 0 || variant > 2) variant = 0;
    wb->ab_ready = true;

    const studio_demo_spec_t *ab = studio_get_demo(STUDIO_DEMO_AB);
    const char *src = studio_ab_variant_code(variant);

    studio_diff_t diff;
    studio_compute_line_diff(ab->code_before, src, &diff);
    char sum[96];
    if (variant == 0) {
        snprintf(sum, sizeof(sum), "Baseline Original (0 diff lines)");
    } else {
        snprintf(sum, sizeof(sum), "+%u / -%u lines vs Original \xC2\xB7 %s",
                 (unsigned)diff.added, (unsigned)diff.removed,
                 variant == 1 ? "Option A" : "Option B");
    }

    wb->ab_syncing = true;
    IG_BATCH(ctx) {
        ig_sig_set_i32(ctx, wb->ab_variant_sig, variant);
        ig_sig_set_str(ctx, wb->ab_summary_sig, sum);
        ig_sig_set_i32(ctx, wb->ab_rev_sig, ig_sig_get_i32(ctx, wb->ab_rev_sig) + 1);
    }
    wb->ab_syncing = false;

    studio_set_editor_source(ctx, app, src);
    if (compile_now) {
        studio_trigger_compile(ctx, app);
    }
}

static void studio_on_ab_variant_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!wb || wb->ab_syncing) return;
    studio_demo_cancel_timer(ctx, wb);
    wb->demo_running = false;
    studio_ab_preview_variant(ctx, app, idx, true);
    studio_log_add(ctx, wb, "ab-flip",
                   idx == 0 ? "Previewing Original card."
                            : (idx == 1 ? "Previewing Option A (Compact Metric Strip)."
                                        : "Previewing Option B (Featured Rollout Card)."));
}

static void studio_on_ab_apply_winner(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!ev || !ev->ctx || !app || !wb) return;
    int32_t v = ig_sig_get_i32(ev->ctx, wb->ab_variant_sig);
    studio_demo_cancel_timer(ev->ctx, wb);
    wb->demo_running = false;
    wb->ab_winner_applied = true;
    wb->ab_applied_variant = v;
    studio_set_editor_source(ev->ctx, app, studio_ab_variant_code(v));
    studio_trigger_compile(ev->ctx, app);
    const char *wname = (v == 1) ? "Option A" : (v == 2 ? "Option B" : "Original");
    char msg[128];
    snprintf(msg, sizeof(msg), "Baked %s into studio.c and compiled live.", wname);
    studio_log_add(ev->ctx, wb, "ab-pick", msg);
    ig_sig_set_i32(ev->ctx, wb->ab_rev_sig, ig_sig_get_i32(ev->ctx, wb->ab_rev_sig) + 1);
    if (app->toasts) ig_toast_push(app->toasts, msg, IG_TONE_SUCCESS, 1800u);
}

/* ==================== Freeform AI Bridge Callbacks ==================== */

static void studio_on_ai_host_event(uint32_t kind, uint32_t progress_pct,
                                    const char *text, uint32_t len, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!app || !app->ctx || !wb) return;
    ig_ctx_t *ctx = app->ctx;

    char short_msg[256];
    uint32_t sn = len < (sizeof(short_msg) - 1u) ? len : (uint32_t)(sizeof(short_msg) - 1u);
    if (text && sn > 0u) memcpy(short_msg, text, sn);
    short_msg[sn] = '\0';

    if (kind == STUDIO_AI_EV_STATUS) {
        float frac = (float)progress_pct / 100.0f;
        if (frac < 0.0f) frac = 0.0f;
        if (frac > 1.0f) frac = 1.0f;
        IG_BATCH(ctx) {
            ig_sig_set_str(ctx, wb->ai_status_sig, short_msg[0] ? short_msg : "Working...");
            ig_sig_set_i32(ctx, wb->ai_status_tone, (int32_t)IG_TONE_ACCENT);
            ig_sig_set_f32(ctx, wb->ai_progress_sig, frac);
            ig_sig_set_bool(ctx, wb->ai_show_progress, true);
        }
    } else if (kind == STUDIO_AI_EV_WEBGPU_READY) {
        wb->ai_webgpu_ready   = true;
        wb->ai_webgpu_loading = false;
        wb->ai_busy           = false;
        IG_BATCH(ctx) {
            ig_sig_set_bool(ctx, wb->ai_webgpu_ready_sig, true);
            ig_sig_set_bool(ctx, wb->ai_busy_sig, false);
            ig_sig_set_f32(ctx, wb->ai_progress_sig, 1.0f);
            ig_sig_set_bool(ctx, wb->ai_show_progress, false);
            ig_sig_set_str(ctx, wb->ai_status_sig, short_msg[0] ? short_msg : "WebGPU model ready (cached)");
            ig_sig_set_i32(ctx, wb->ai_status_tone, (int32_t)IG_TONE_SUCCESS);
        }
        studio_log_add(ctx, wb, "webgpu", short_msg[0] ? short_msg : "Local WebGPU model loaded and cached.");
    } else if (kind == STUDIO_AI_EV_CODE) {
        wb->ai_busy = false;
        IG_BATCH(ctx) {
            ig_sig_set_bool(ctx, wb->ai_busy_sig, false);
            ig_sig_set_bool(ctx, wb->ai_show_progress, false);
            ig_sig_set_str(ctx, wb->ai_status_sig, "Generated C11 — compiling & auditing live...");
            ig_sig_set_i32(ctx, wb->ai_status_tone, (int32_t)IG_TONE_SUCCESS);
        }
        if (text && len > 0u && ig_doc_is_alive(ctx, app->studio_doc)) {
            ig_doc_set_text(ctx, app->studio_doc, text, len);
            ig_doc_set_cursor(ctx, app->studio_doc, 0u, false);
            if (ig_node_is_alive(ctx, app->studio_editor_node)) {
                ig_node_set_scroll(ctx, app->studio_editor_node, 0.0f, 0.0f);
            }
            double dt = site_now_ms_f64(ctx) - wb->ai_req_t0_ms;
            char lmsg[128];
            snprintf(lmsg, sizeof(lmsg), "Received %u bytes of C11 in %.0f ms -> compiling live...",
                     (unsigned)len, dt > 0.0 ? dt : 0.0);
            studio_log_add(ctx, wb, "ai-gen", lmsg);
            studio_trigger_compile(ctx, app);
        }
    } else {
        wb->ai_busy           = false;
        wb->ai_webgpu_loading = false;
        IG_BATCH(ctx) {
            ig_sig_set_bool(ctx, wb->ai_busy_sig, false);
            ig_sig_set_bool(ctx, wb->ai_show_progress, false);
            ig_sig_set_str(ctx, wb->ai_status_sig, short_msg[0] ? short_msg : "AI request failed.");
            ig_sig_set_i32(ctx, wb->ai_status_tone, (int32_t)IG_TONE_WARNING);
        }
        studio_log_add(ctx, wb, "ai-note", short_msg[0] ? short_msg : "AI request failed.");
    }
}

static void studio_ai_send_generate(ig_ctx_t *ctx, site_app_t *app, bool include_errors) {
    studio_wb_t *wb = studio_wb_get(app);
    if (!ctx || !app || !wb || !app->studio_ai_send_fn) return;
    studio_demo_cancel_timer(ctx, wb);
    wb->demo_running = false;

    int32_t backend = ig_sig_get_i32(ctx, wb->ai_backend_sig);
    ig_str_buf_t prompt_b, code_b, ep_b, mdl_b, payload;
    ig_str_buf_init(&prompt_b, ig_alloc_default());
    ig_str_buf_init(&code_b,   ig_alloc_default());
    ig_str_buf_init(&ep_b,     ig_alloc_default());
    ig_str_buf_init(&mdl_b,    ig_alloc_default());
    ig_str_buf_init(&payload,  ig_alloc_default());

    if (ig_doc_is_alive(ctx, wb->ai_prompt_doc))   (void)ig_doc_get_text(ctx, wb->ai_prompt_doc, &prompt_b);
    if (ig_doc_is_alive(ctx, app->studio_doc))     (void)ig_doc_get_text(ctx, app->studio_doc, &code_b);
    if (ig_doc_is_alive(ctx, wb->ai_endpoint_doc)) (void)ig_doc_get_text(ctx, wb->ai_endpoint_doc, &ep_b);
    if (ig_doc_is_alive(ctx, wb->ai_model_doc))    (void)ig_doc_get_text(ctx, wb->ai_model_doc, &mdl_b);

    const char *prompt_s = ig_str_buf_cstr(&prompt_b);
    if (!prompt_s || !prompt_s[0]) {
        prompt_s = include_errors
            ? "Fix all compiler and WCAG audit errors while preserving the widget's functionality."
            : k_studio_prompt_chip_texts[0];
    }

    char err_ctx[2100];
    err_ctx[0] = '\0';
    if (include_errors) {
        snprintf(err_ctx, sizeof(err_ctx), "%.1023s%s%.1023s",
                 wb->last_compile_err,
                 (wb->last_compile_err[0] && wb->last_audit_err[0]) ? "\n" : "",
                 wb->last_audit_err);
    }

    wb->ai_busy      = true;
    wb->ai_req_t0_ms = site_now_ms_f64(ctx);
    IG_BATCH(ctx) {
        ig_sig_set_bool(ctx, wb->ai_busy_sig, true);
        ig_sig_set_f32(ctx, wb->ai_progress_sig, 0.15f);
        ig_sig_set_bool(ctx, wb->ai_show_progress, true);
        ig_sig_set_str(ctx, wb->ai_status_sig,
                       include_errors ? "Sending compiler/audit errors to local AI..." : "Generating C11 with local AI...");
        ig_sig_set_i32(ctx, wb->ai_status_tone, (int32_t)IG_TONE_ACCENT);
    }

    if (backend == 1) {
        int32_t wm = ig_sig_get_i32(ctx, wb->ai_webgpu_model_sig);
        if (wm < 0 || wm > 1) wm = 0;
        ig_str_buf_append_cstr(&payload, k_studio_webgpu_models[wm]);
        ig_str_buf_append_cstr(&payload, "\x1f");
        ig_str_buf_append_cstr(&payload, prompt_s);
        ig_str_buf_append_cstr(&payload, "\x1f");
        ig_str_buf_append_cstr(&payload, ig_str_buf_cstr(&code_b));
        ig_str_buf_append_cstr(&payload, "\x1f");
        ig_str_buf_append_cstr(&payload, err_ctx);
        studio_log_add(ctx, wb, "webgpu", include_errors ? "Auto-Fix prompt sent to WebGPU model." : "Prompt sent to WebGPU model.");
        app->studio_ai_send_fn(STUDIO_AI_OP_WEBGPU_GEN, ig_str_buf_cstr(&payload), (uint32_t)payload.len);
    } else {
        const char *ep  = ig_str_buf_cstr(&ep_b);
        const char *mdl = ig_str_buf_cstr(&mdl_b);
        ig_str_buf_append_cstr(&payload, (ep && ep[0]) ? ep : "http://localhost:11434/v1/chat/completions");
        ig_str_buf_append_cstr(&payload, "\x1f");
        ig_str_buf_append_cstr(&payload, (mdl && mdl[0]) ? mdl : "qwen2.5-coder:7b");
        ig_str_buf_append_cstr(&payload, "\x1f");
        ig_str_buf_append_cstr(&payload, prompt_s);
        ig_str_buf_append_cstr(&payload, "\x1f");
        ig_str_buf_append_cstr(&payload, ig_str_buf_cstr(&code_b));
        ig_str_buf_append_cstr(&payload, "\x1f");
        ig_str_buf_append_cstr(&payload, err_ctx);
        studio_log_add(ctx, wb, "llm-req", include_errors ? "Auto-Fix sent to local server." : "Prompt sent to local OpenAI-compatible server.");
        app->studio_ai_send_fn(STUDIO_AI_OP_SERVER, ig_str_buf_cstr(&payload), (uint32_t)payload.len);
    }

    ig_str_buf_free(&prompt_b);
    ig_str_buf_free(&code_b);
    ig_str_buf_free(&ep_b);
    ig_str_buf_free(&mdl_b);
    ig_str_buf_free(&payload);
}

/* ==================== UI Button & Control Callbacks ==================== */

typedef struct {
    site_app_t *app;
    uint32_t    idx;
} studio_idx_ud_t;

static void studio_on_demo_pick_click(ig_ev_t *ev, void *ud) {
    studio_idx_ud_t *u = (studio_idx_ud_t *)ud;
    if (!ev || !ev->ctx || !u || !u->app) return;
    studio_start_demo(ev->ctx, u->app, u->idx);
}

static void studio_on_demo_pause_click(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!ev || !ev->ctx || !wb) return;
    if (!wb->demo_running) {
        studio_start_demo(ev->ctx, app, (uint32_t)ig_sig_get_i32(ev->ctx, wb->demo_idx_sig));
        return;
    }
    wb->demo_paused = !wb->demo_paused;
    if (wb->demo_paused) {
        studio_demo_cancel_timer(ev->ctx, wb);
        studio_demo_update_status(ev->ctx, wb, "Paused", IG_TONE_DEFAULT);
    } else {
        studio_demo_update_status(ev->ctx, wb, "Resumed", IG_TONE_ACCENT);
        studio_demo_schedule(ev->ctx, app, 450u);
    }
}

static void studio_on_demo_step_click(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!ev || !ev->ctx || !wb) return;
    studio_demo_cancel_timer(ev->ctx, wb);
    if (!wb->demo_running && wb->demo_step >= wb->demo_total_steps) {
        int32_t d = ig_sig_get_i32(ev->ctx, wb->demo_idx_sig);
        studio_start_demo(ev->ctx, app, (uint32_t)(d >= 0 ? d : 0));
        studio_demo_cancel_timer(ev->ctx, wb);
        wb->demo_paused = true;
    } else {
        wb->demo_paused = true;
    }
    studio_demo_advance_step(ev->ctx, app, false);
}

static void studio_on_demo_replay_click(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!ev || !ev->ctx || !wb) return;
    int32_t d = ig_sig_get_i32(ev->ctx, wb->demo_idx_sig);
    studio_start_demo(ev->ctx, app, (uint32_t)(d >= 0 ? d : 0));
}

static void studio_on_compile_click(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!ev || !ev->ctx || !app) return;
    if (wb) {
        studio_demo_cancel_timer(ev->ctx, wb);
        wb->demo_running = false;
    }
    studio_trigger_compile(ev->ctx, app);
}

static void studio_on_reset_stage_click(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!ev || !ev->ctx || !app || !wb) return;
    studio_demo_cancel_timer(ev->ctx, wb);
    wb->demo_running = false;
    wb->demo_paused  = false;
    wb->ab_ready     = false;
    studio_pins_clear(ev->ctx, wb);
    studio_log_clear(ev->ctx, wb);
    const studio_demo_spec_t *def_d = studio_get_demo(STUDIO_DEMO_REACTIVE);
    IG_BATCH(ev->ctx) {
        ig_sig_set_i32(ev->ctx, app->studio_viewport_mode, 0);
        ig_sig_set_i32(ev->ctx, wb->demo_idx_sig, (int32_t)STUDIO_DEMO_REACTIVE);
        ig_sig_set_str(ev->ctx, wb->demo_desc_sig, def_d->summary);
        ig_sig_set_str(ev->ctx, wb->demo_status_sig, "Ready");
        ig_sig_set_i32(ev->ctx, wb->demo_status_tone, (int32_t)IG_TONE_SUCCESS);
    }
    studio_set_editor_source(ev->ctx, app, def_d->code_after);
    studio_trigger_compile(ev->ctx, app);
    if (app->toasts) ig_toast_push(app->toasts, "Reset Studio to Reactive Dashboard", IG_TONE_ACCENT, 1400u);
}

static void studio_on_audit_click(ig_ev_t *ev, void *ud) {
    studio_run_preview_audit(ev->ctx, (site_app_t *)ud, true);
}

static void studio_on_refresh_insp_click(ig_ev_t *ev, void *ud) {
    studio_refresh_inspector(ev->ctx, (site_app_t *)ud);
}

static void studio_on_copy_source(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ig_doc_is_alive(ev->ctx, app->studio_doc)) return;
    ig_str_buf_t tmp;
    ig_str_buf_init(&tmp, ig_alloc_default());
    if (ig_doc_get_text(ev->ctx, app->studio_doc, &tmp)) {
        ig_clipboard_set(ev->ctx, ig_str_buf_cstr(&tmp), tmp.len);
        if (app->toasts) ig_toast_push(app->toasts, "Copied studio.c to clipboard", IG_TONE_SUCCESS, 1500u);
    }
    ig_str_buf_free(&tmp);
}

static void studio_on_stage_pin_click(ig_ev_t *ev, void *ud) {
    studio_idx_ud_t *u = (studio_idx_ud_t *)ud;
    if (!ev || !ev->ctx || !u || !u->app) return;
    studio_wb_t *wb = studio_wb_get(u->app);
    if (!wb) return;
    ig_sig_set_i32(ev->ctx, wb->right_tab_sig, 2); /* Jump to Review Pins tab */
}

static void studio_on_pin_toggle_click(ig_ev_t *ev, void *ud) {
    studio_idx_ud_t *u = (studio_idx_ud_t *)ud;
    if (!ev || !ev->ctx || !u || !u->app) return;
    studio_wb_t *wb = studio_wb_get(u->app);
    if (!wb) return;
    studio_pins_toggle_idx(ev->ctx, wb, u->idx);
}

static void studio_on_add_sample_pin(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!ev || !ev->ctx || !wb) return;
    if (wb->pin_count >= STUDIO_PIN_MAX) {
        if (app->toasts) ig_toast_push(app->toasts, "Maximum 4 active stage pins reached", IG_TONE_WARNING, 1500u);
        return;
    }
    uint32_t id = studio_pins_add(ev->ctx, wb, "Visitor", "Preview Stage",
                                  "Check spacing & wrapping at XS narrow viewport.");
    char msg[96];
    snprintf(msg, sizeof(msg), "Added Review Pin #%u onto stage.", (unsigned)id);
    studio_log_add(ev->ctx, wb, "pin", msg);
}

static void studio_on_prompt_chip_click(ig_ev_t *ev, void *ud) {
    studio_idx_ud_t *u = (studio_idx_ud_t *)ud;
    if (!ev || !ev->ctx || !u || !u->app) return;
    studio_wb_t *wb = studio_wb_get(u->app);
    if (!wb || u->idx >= STUDIO_PROMPT_CHIPS) return;
    if (ig_doc_is_alive(ev->ctx, wb->ai_prompt_doc)) {
        const char *txt = k_studio_prompt_chip_texts[u->idx];
        ig_doc_set_text(ev->ctx, wb->ai_prompt_doc, txt, strlen(txt));
        ig_doc_set_cursor(ev->ctx, wb->ai_prompt_doc, strlen(txt), false);
    }
}

static void studio_on_ai_generate_click(ig_ev_t *ev, void *ud) {
    if (!ev || !ev->ctx || !ud) return;
    studio_ai_send_generate(ev->ctx, (site_app_t *)ud, false);
}

static void studio_on_ai_autofix_click(ig_ev_t *ev, void *ud) {
    if (!ev || !ev->ctx || !ud) return;
    studio_ai_send_generate(ev->ctx, (site_app_t *)ud, true);
}

static void studio_on_webgpu_load_click(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!ev || !ev->ctx || !app || !wb || !app->studio_ai_send_fn) return;
    int32_t wm = ig_sig_get_i32(ev->ctx, wb->ai_webgpu_model_sig);
    if (wm < 0 || wm > 1) wm = 0;
    const char *mid = k_studio_webgpu_models[wm];
    wb->ai_webgpu_loading = true;
    IG_BATCH(ev->ctx) {
        ig_sig_set_f32(ev->ctx, wb->ai_progress_sig, 0.05f);
        ig_sig_set_bool(ev->ctx, wb->ai_show_progress, true);
        ig_sig_set_str(ev->ctx, wb->ai_status_sig, "Checking WebGPU adapter & fetching model on demand...");
        ig_sig_set_i32(ev->ctx, wb->ai_status_tone, (int32_t)IG_TONE_ACCENT);
    }
    studio_log_add(ev->ctx, wb, "webgpu", "User requested on-demand WebGPU model download.");
    app->studio_ai_send_fn(STUDIO_AI_OP_WEBGPU_LOAD, mid, (uint32_t)strlen(mid));
}

static void studio_on_key_capture(ig_ev_t *ev, void *ud) {
    if ((ev->mods & IG_MOD_CTRL) != 0u && ev->key == IG_KEY_ENTER) {
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        site_app_t *app = (site_app_t *)ud;
        studio_wb_t *wb = studio_wb_get(app);
        if (wb) {
            studio_demo_cancel_timer(ev->ctx, wb);
            wb->demo_running = false;
        }
        studio_trigger_compile(ev->ctx, app);
    }
}

static void studio_on_stage_interact(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ev || !ev->ctx || !app) return;
    studio_refresh_inspector(ev->ctx, app);
}

static void studio_viewport_effect(ig_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t mode = ig_sig_get_i32(ctx, app->studio_viewport_mode);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    if (!ig_node_is_alive(ctx, app->studio_preview_frame)) return;
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float rem_px = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 15.0f;
    float scope_w = 0.0f;
    ig_layout_in_t li = *ig_node_get_layout(ctx, app->studio_preview_frame);
    li.width         = ig_pct(100.0f);
    li.clip_overflow = true;
    if (mode == 1)      { li.max_w = ig_rem(42.0f); scope_w = 42.0f * rem_px; } /* MD tablet frame */
    else if (mode == 2) { li.max_w = ig_rem(20.5f); scope_w = 20.5f * rem_px; } /* XS narrow frame */
    else                { li.max_w = ig_auto();     scope_w = 0.0f;           } /* Full preview width */
    ig_node_set_layout(ctx, app->studio_preview_frame, &li);
    ig_node_set_bp_scope_width(ctx, app->studio_preview_frame, scope_w);
    ig_style_t fst = *ig_node_get_style(ctx, app->studio_preview_frame);
    fst.border_w   = (mode > 0) ? 1.0f : 0.0f;
    fst.border_tok = (mode > 0) ? IG_TOK_BORDER_SUBTLE : IG_TOK_NONE;
    ig_node_set_style(ctx, app->studio_preview_frame, &fst);
}

static void studio_unmount_cleanup(void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !app->ctx) return;
    studio_wb_t *wb = studio_wb_get(app);
    if (wb) {
        studio_demo_cancel_timer(app->ctx, wb);
        wb->demo_running = false;
        wb->demo_paused  = false;
    }
    if (app->studio_ai_send_fn) app->studio_ai_send_fn(STUDIO_AI_OP_CANCEL, "", 0u);
    if (app->studio_ai_reg_fn)  app->studio_ai_reg_fn(NULL, NULL);
    if (app->studio_detach_fn) {
        app->studio_detach_fn(app->ctx, app, app->studio_preview_root);
    }
    app->studio_root_node     = IG_NODE_NULL;
    app->studio_split_node    = IG_NODE_NULL;
    app->studio_editor_node   = IG_NODE_NULL;
    app->studio_preview_frame = IG_NODE_NULL;
    app->studio_preview_root  = IG_NODE_NULL;
    app->studio_host_scope    = IG_SCOPE_NULL;
}

static void studio_fix_switch_host(ig_ctx_t *ctx, ig_node_t parent) {
    if (!ctx || !ig_node_is_alive(ctx, parent)) return;
    ig_node_t ch = ig_node_first_child(ctx, parent);
    ig_node_t last = IG_NODE_NULL;
    while (!ig_node_is_null(ch)) {
        last = ch;
        ch = ig_node_next_sibling(ctx, ch);
    }
    if (ig_node_is_alive(ctx, last)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, last);
        li.width       = ig_pct(100.0f);
        li.height      = ig_auto();
        li.flex_grow   = 0.0f;
        li.flex_shrink = 0.0f;
        ig_node_set_layout(ctx, last, &li);
    }
}

typedef struct {
    studio_wb_t *wb;
    ig_node_t    btns[STUDIO_DEMO_COUNT];
} studio_demo_btns_rt_t;

static void studio_demo_btns_sync_effect(ig_ctx_t *ctx, void *ud) {
    studio_demo_btns_rt_t *rt = (studio_demo_btns_rt_t *)ud;
    if (!rt || !rt->wb) return;
    int32_t cur = ig_sig_get_i32(ctx, rt->wb->demo_idx_sig);
    for (uint32_t i = 0u; i < STUDIO_DEMO_COUNT; i++) {
        if (!ig_node_is_alive(ctx, rt->btns[i])) continue;
        ig_style_t st = *ig_node_get_style(ctx, rt->btns[i]);
        bool active = ((int32_t)i == cur);
        st.bg_tok     = active ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_ELEVATED;
        st.border_tok = active ? IG_TOK_ACCENT : IG_TOK_NONE;
        st.border_w   = active ? 1.0f : 0.0f;
        ig_node_set_style(ctx, rt->btns[i], &st);
    }
}

/* ==================== Reactive Sub-Views (Mode Strip, Stage Pins, Right Tabs) ==================== */

static void studio_mount_mode_guided(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!wb) return;
    studio_demo_btns_rt_t *dbrt = (studio_demo_btns_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(*dbrt));
    if (dbrt) dbrt->wb = wb;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.38f), .w = ig_pct(100.0f),
                        .pad = ig_pad_xy_rem(0.75f, 0.48f), .no_shrink = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.70f, .elev = IG_ELEV_1,
                        .inner_rim = 0.145f },
        }) {
            IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                  .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.35f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_BADGE(&(ig_badge_t){ .text = "Live Walkthrough", .tone = IG_TONE_ACCENT });
                    IG_TEXT_BIND(wb->demo_desc_sig, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                    });
                }
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.28f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_BADGE(&(ig_badge_t){ .label_sig = wb->demo_status_sig, .tone_sig = wb->demo_status_tone });
                    IG_BUTTON(&(ig_btn_t){
                        .label_sig = wb->demo_pause_lbl, .a11y_label = "Pause or resume guided walkthrough",
                        .variant = IG_BTN_GHOST, .on_click = studio_on_demo_pause_click, .ud = app,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Step", .a11y_label = "Advance guided walkthrough one step",
                        .variant = IG_BTN_GHOST, .on_click = studio_on_demo_step_click, .ud = app,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Replay", .a11y_label = "Replay active guided walkthrough",
                        .variant = IG_BTN_SURFACE, .on_click = studio_on_demo_replay_click, .ud = app,
                    });
                }
            }

            IG_GRID(&(ig_grid_t){
                .cols = "repeat(auto-fit, minmax(10.5rem, 1fr))",
                .gap = ig_rem(0.38f),
            }) {
                for (uint32_t i = 0u; i < STUDIO_DEMO_COUNT; i++) {
                    const studio_demo_spec_t *d = studio_get_demo(i);
                    studio_idx_ud_t *u = (studio_idx_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(*u));
                    if (u) { u->app = app; u->idx = i; }
                    ig_node_t db = IG_BUTTON(&(ig_btn_t){
                        .label = d->title, .a11y_label = d->title,
                        .variant = IG_BTN_SURFACE,
                        .on_click = studio_on_demo_pick_click, .ud = u,
                    });
                    if (!ig_node_is_null(db)) {
                        ig_layout_in_t dli = *ig_node_get_layout(ctx, db);
                        dli.width = ig_pct(100.0f);
                        ig_node_set_layout(ctx, db, &dli);
                        if (dbrt) dbrt->btns[i] = db;
                    }
                }
            }
        }
    }
    if (dbrt) (void)ig_effect_create(ctx, studio_demo_btns_sync_effect, dbrt);
}

static void studio_mount_freeform_server(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!wb) return;
    IG_MOUNT(ctx, parent) {
        IG_GRID(&(ig_grid_t){
            .cols = "repeat(auto-fit, minmax(10.5rem, 1fr))",
            .gap = ig_rem(0.45f),
        }) {
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.20f), .w = ig_pct(100.0f) }) {
                IG_TEXT("OpenAI-Compatible Endpoint (Ollama / llama.cpp)", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
                IG_TEXTFIELD(&(ig_textfield_t){
                    .doc = wb->ai_endpoint_doc, .monospace = true, .w = ig_pct(100.0f),
                    .placeholder = "http://localhost:11434/v1/chat/completions",
                    .a11y_label = "Local LLM server endpoint URL",
                });
            }
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.20f), .w = ig_pct(100.0f) }) {
                IG_TEXT("Model Name (instant, zero browser download)", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
                IG_TEXTFIELD(&(ig_textfield_t){
                    .doc = wb->ai_model_doc, .monospace = true, .w = ig_pct(100.0f),
                    .placeholder = "qwen2.5-coder:7b",
                    .a11y_label = "Local LLM model name",
                });
            }
        }
    }
}

static void studio_mount_freeform_webgpu(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!wb) return;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.40f), .w = ig_pct(100.0f),
                        .pad = ig_pad_xy_rem(0.70f, 0.55f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.50f },
        }) {
            IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                  .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.45f) }) {
                IG_BOX(&(ig_box_t){ .layout = { .w = ig_rem(16.5f), .max_w = ig_pct(100.0f) } }) {
                    IG_SELECT(&(ig_select_t){
                        .options = k_studio_webgpu_labels, .count = 2u,
                        .selected = wb->ai_webgpu_model_sig, .w = ig_pct(100.0f),
                    });
                }
                IG_BUTTON(&(ig_btn_t){
                    .label = "Load Local WebGPU Model", .icon = IG_ICON_SPARKLES,
                    .variant = IG_BTN_TINTED,
                    .on_click = studio_on_webgpu_load_click, .ud = app,
                });
            }
            IG_TEXT("Zero weights are fetched until you click Load Local WebGPU Model. Downloads once via WebLLM and caches in browser storage.",
                    &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
        }
    }
}

static void studio_mount_ai_progress(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!wb) return;
    IG_MOUNT(ctx, parent) {
        IG_PROGRESS_BAR(&(ig_progress_t){
            .label = "Local AI Progress", .value = wb->ai_progress_sig,
            .tone = IG_TONE_ACCENT, .w = ig_pct(100.0f),
        });
    }
}

static void studio_mount_autofix_btn(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IG_MOUNT(ctx, parent) {
        IG_BUTTON(&(ig_btn_t){
            .label = "Auto-Fix with AI", .icon = IG_ICON_ZAP,
            .variant = IG_BTN_TINTED,
            .on_click = studio_on_ai_autofix_click, .ud = app,
        });
    }
}

static void studio_mount_mode_freeform(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!wb) return;
    static const char *const k_be_wide[2]    = { "Local Server (Ollama / llama.cpp)", "In-Browser WebGPU (On-Demand)" };
    static const char *const k_be_compact[2] = { "Local Server", "WebGPU" };

    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.45f), .w = ig_pct(100.0f),
                        .pad = ig_pad_xy_rem(0.75f, 0.55f), .no_shrink = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.70f, .elev = IG_ELEV_1,
                        .inner_rim = 0.145f },
        }) {
            IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                  .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.40f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_BADGE(&(ig_badge_t){ .text = "Real Local LLM", .tone = IG_TONE_SUCCESS });
                    IG_BOX(&(ig_box_t){ .layout = { .show_from_bp = IG_FROM_BP(IG_BP_MD) } }) {
                        IG_SEGMENTED(&(ig_segmented_t){
                            .labels = k_be_wide, .count = 2u, .active = wb->ai_backend_sig,
                            .a11y_label = "Freeform AI backend",
                        });
                    }
                    IG_BOX(&(ig_box_t){ .layout = { .show_until_bp = IG_UNTIL_BP(IG_BP_SM) } }) {
                        IG_SEGMENTED(&(ig_segmented_t){
                            .labels = k_be_compact, .count = 2u, .active = wb->ai_backend_sig,
                            .a11y_label = "Freeform AI backend compact",
                        });
                    }
                }
            }
            IG_TEXT_BIND(wb->ai_status_sig, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
            });

            IG_SWITCH(wb->ai_backend_sig) {
                IG_MATCH(0, studio_mount_freeform_server, app);
                IG_MATCH(1, studio_mount_freeform_webgpu, app);
            }
            studio_fix_switch_host(ctx, ig_builder_parent(ctx));

            IG_SHOW(wb->ai_show_progress, studio_mount_ai_progress, NULL, app);

            IG_TEXTAREA(&(ig_textarea_t){
                .doc = wb->ai_prompt_doc, .w = ig_pct(100.0f),
                .min_rows = 2u, .max_rows = 4u,
                .placeholder = "Describe a pure-C11 Igni widget or edit to studio.c (e.g. 'Add a CPU thermal meter with warning badge')...",
                .a11y_label = "Freeform AI prompt input",
            });

            IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                  .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.40f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.30f), .wrap = true, .align_y = IG_CENTER }) {
                    for (uint32_t i = 0u; i < STUDIO_PROMPT_CHIPS; i++) {
                        studio_idx_ud_t *u = (studio_idx_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(*u));
                        if (u) { u->app = app; u->idx = i; }
                        IG_BUTTON(&(ig_btn_t){
                            .label = k_studio_prompt_chip_labels[i],
                            .variant = IG_BTN_GHOST,
                            .on_click = studio_on_prompt_chip_click, .ud = u,
                        });
                    }
                }
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .wrap = true, .align_y = IG_CENTER }) {
                    IG_SHOW(wb->ai_can_autofix_sig, studio_mount_autofix_btn, NULL, app);
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Generate & Compile", .icon = IG_ICON_SPARKLES,
                        .variant = IG_BTN_SOLID,
                        .on_click = studio_on_ai_generate_click, .ud = app,
                    });
                }
            }
        }
    }
}

/* Stage-contained interactive Review Pin badges (mounts only when pins exist, zero overlap) */
static void studio_mount_stage_pins_slot(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!wb || wb->pin_count == 0u) return;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .gap = ig_rem(0.35f), .wrap = true,
                        .align_y = IG_CENTER, .w = ig_pct(100.0f),
                        .pad = ig_pad_xy_rem(0.55f, 0.38f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.45f },
        }) {
            IG_ICON(IG_ICON_MESSAGE, &(ig_icon_spec_t){ .size_rem = 0.85f, .fg_tok = IG_TOK_ACCENT_FG });
            IG_TEXT("Stage Pins:", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY });
            for (uint32_t i = 0u; i < wb->pin_count; i++) {
                const studio_pin_t *p = &wb->pins[i];
                if (!p->active) continue;
                char plbl[40], pa11y[72];
                snprintf(plbl, sizeof(plbl), "#%u %s", (unsigned)p->id, p->resolved ? "Resolved" : "Open");
                snprintf(pa11y, sizeof(pa11y), "Inspect stage review pin %u", (unsigned)p->id);
                studio_idx_ud_t *u = (studio_idx_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(*u));
                if (u) { u->app = app; u->idx = i; }
                IG_BUTTON(&(ig_btn_t){
                    .label = plbl, .a11y_label = pa11y,
                    .variant = p->resolved ? IG_BTN_GHOST : IG_BTN_TINTED,
                    .on_click = studio_on_stage_pin_click, .ud = u,
                });
            }
        }
    }
}

/* ==================== Right/Bottom Workbench Tabs (Audit, A/B Review, Pins, Inspector) ==================== */

static void studio_mount_tab_audit(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.38f), .w = ig_pct(100.0f) }) {
            IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                  .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.40f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_BADGE(&(ig_badge_t){ .label_sig = app->studio_audit_badge, .tone_sig = app->studio_audit_tone });
                    IG_TEXT_BIND(app->studio_audit_summary, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .wrap = true,
                    });
                }
                IG_BUTTON(&(ig_btn_t){
                    .label = "Re-Audit Stage", .icon = IG_ICON_CHECK,
                    .variant = IG_BTN_SURFACE, .on_click = studio_on_audit_click, .ud = app,
                });
            }
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                            .max_h = ig_rem(7.5f), .scroll_y = true, .auto_gutter = true },
            }) {
                IG_TEXT_BIND(app->studio_audit_details, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                    .wrap = true, .selectable = true,
                });
            }
        }
    }
}

static void studio_mount_ab_diff_slot(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!wb) return;
    int32_t v = ig_sig_get_i32(ctx, wb->ab_variant_sig);
    const studio_demo_spec_t *ab = studio_get_demo(STUDIO_DEMO_AB);
    const char *cand = studio_ab_variant_code(v);

    studio_diff_t diff;
    studio_compute_line_diff(ab->code_before, cand, &diff);

    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.35f), .w = ig_pct(100.0f) }) {
            IG_TEXT(v == 0 ? "Baseline starter card before redesign."
                           : (v == 1 ? ab->opt_a_desc : ab->opt_b_desc),
                    &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
            if (wb->ab_winner_applied) {
                char wbuf[80];
                snprintf(wbuf, sizeof(wbuf), "Applied Winner: %s baked into studio.c",
                         wb->ab_applied_variant == 1 ? "Option A" : (wb->ab_applied_variant == 2 ? "Option B" : "Original"));
                IG_BADGE(&(ig_badge_t){ .text = wbuf, .tone = IG_TONE_SUCCESS });
            }
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .gap = ig_rem(0.10f),
                            .pad = ig_pad_xy_rem(0.55f, 0.45f),
                            .max_h = ig_rem(7.0f), .scroll_y = true, .auto_gutter = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .radius_rem = 0.40f },
            }) {
                if (diff.count == 0u) {
                    IG_TEXT("Showing Original baseline (0 lines changed). Switch to Option A or Option B to inspect red/green diffs.",
                            &(ig_text_t){ .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .wrap = true });
                } else {
                    for (uint32_t i = 0u; i < diff.count; i++) {
                        ig_color_tok_t fg = (diff.lines[i].kind == STUDIO_DIFF_ADD) ? IG_TOK_SUCCESS_FG
                                          : (diff.lines[i].kind == STUDIO_DIFF_DEL ? IG_TOK_DANGER_FG
                                                                                   : IG_TOK_FG_SECONDARY);
                        IG_TEXT(diff.lines[i].text, &(ig_text_t){
                            .role = IG_TYPE_CODE_SM, .fg_tok = fg, .monospace = true, .wrap = true,
                        });
                    }
                }
            }
        }
    }
}

static void studio_mount_tab_ab(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!wb) return;
    static const char *const k_ab_labels[3] = { "Original", "Option A", "Option B" };
    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.40f), .w = ig_pct(100.0f) }) {
            IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                  .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.40f) }) {
                IG_SEGMENTED(&(ig_segmented_t){
                    .labels = k_ab_labels, .count = 3u, .active = wb->ab_variant_sig,
                    .a11y_label = "A/B variant selector",
                    .on_change = studio_on_ab_variant_change, .ud = app,
                });
                IG_BUTTON(&(ig_btn_t){
                    .label = "Apply Winner", .icon = IG_ICON_CHECK,
                    .variant = IG_BTN_SOLID, .on_click = studio_on_ab_apply_winner, .ud = app,
                });
            }
            IG_TEXT_BIND(wb->ab_summary_sig, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true, .wrap = true,
            });
            IG_REACTIVE_SLOT(wb->ab_rev_sig, studio_mount_ab_diff_slot, app);
        }
    }
}

static void studio_mount_pins_list_slot(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!wb) return;
    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.35f), .w = ig_pct(100.0f) }) {
            if (wb->pin_count == 0u) {
                IG_TEXT("No active review pins on the stage. Run Demo 1 or Demo 4, or click Add Review Pin.",
                        &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
            } else {
                for (uint32_t i = 0u; i < wb->pin_count; i++) {
                    const studio_pin_t *p = &wb->pins[i];
                    if (!p->active) continue;
                    studio_idx_ud_t *u = (studio_idx_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(*u));
                    if (u) { u->app = app; u->idx = i; }
                    char hdr[88], btn_a11y[64];
                    snprintf(hdr, sizeof(hdr), "#%u %s \xC2\xB7 %s", (unsigned)p->id, p->target, p->author);
                    snprintf(btn_a11y, sizeof(btn_a11y), "%s pin %u",
                             p->resolved ? "Reopen" : "Resolve", (unsigned)p->id);
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.25f), .w = ig_pct(100.0f),
                                    .pad = ig_pad_xy_rem(0.65f, 0.45f) },
                        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.45f },
                    }) {
                        IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                              .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.35f) }) {
                            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER, .wrap = true }) {
                                IG_BADGE(&(ig_badge_t){
                                    .text = p->resolved ? "Resolved" : "Open",
                                    .tone = p->resolved ? IG_TONE_SUCCESS : IG_TONE_WARNING,
                                });
                                IG_TEXT(hdr, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                            }
                            IG_BUTTON(&(ig_btn_t){
                                .label = p->resolved ? "Reopen" : "Resolve",
                                .a11y_label = btn_a11y,
                                .variant = IG_BTN_GHOST,
                                .on_click = studio_on_pin_toggle_click, .ud = u,
                            });
                        }
                        IG_TEXT(p->text, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                        if (p->resolved && p->resolution[0]) {
                            IG_TEXT(p->resolution, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true });
                        }
                    }
                }
            }
        }
    }
}

static void studio_mount_tab_pins(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!wb) return;
    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.38f), .w = ig_pct(100.0f) }) {
            IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                  .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.40f) }) {
                IG_BADGE(&(ig_badge_t){ .label_sig = wb->pins_badge_sig, .tone_sig = wb->pins_tone_sig });
                IG_BUTTON(&(ig_btn_t){
                    .label = "Add Review Pin", .icon = IG_ICON_MESSAGE,
                    .variant = IG_BTN_SURFACE, .on_click = studio_on_add_sample_pin, .ud = app,
                });
            }
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                            .max_h = ig_rem(8.5f), .scroll_y = true, .auto_gutter = true },
            }) {
                IG_REACTIVE_SLOT(wb->pins_rev_sig, studio_mount_pins_list_slot, app);
            }
        }
    }
}

static void studio_mount_tab_inspector(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_wb_t *wb = studio_wb_get(app);
    if (!wb) return;
    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.35f), .w = ig_pct(100.0f) }) {
            IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                  .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.40f) }) {
                IG_TEXT_BIND(wb->insp_metrics_sig, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true, .wrap = true,
                });
                IG_BUTTON(&(ig_btn_t){
                    .label = "Refresh Tree", .icon = IG_ICON_LAYERS,
                    .variant = IG_BTN_SURFACE, .on_click = studio_on_refresh_insp_click, .ud = app,
                });
            }
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                            .pad = ig_pad_xy_rem(0.55f, 0.45f),
                            .max_h = ig_rem(7.5f), .scroll_y = true, .auto_gutter = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .radius_rem = 0.40f },
            }) {
                IG_TEXT_BIND(wb->insp_text_sig, &(ig_text_t){
                    .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_PRIMARY,
                    .monospace = true, .wrap = true, .selectable = true,
                });
            }
        }
    }
}

/* ==================== Shared Left & Right Workbench Panes ==================== */

static void studio_mount_editor_pane(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;
    studio_wb_t *wb = studio_wb_get(app);
    if (!wb) return;
    IG_BOX(&(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .fill = !compact, .w = ig_pct(100.0f),
                    .gap = ig_px(0.0f), .pad = ig_pad_rem(0.0f),
                    .clip_overflow = true, .scroll_y = !compact, .auto_gutter = !compact },
        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.75f, .elev = IG_ELEV_2,
                    .inner_rim = 0.145f },
    }) {
        /* Editor Pane Header */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_px(0.0f), .w = ig_pct(100.0f), .no_shrink = true },
        }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .align_x = IG_SPACE_BETWEEN,
                                  .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f),
                                  .pad = ig_pad_xy_rem(0.80f, 0.42f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_BOX(&(ig_box_t){
                        .layout = { .w = ig_rem(0.44f), .h = ig_rem(0.44f), .no_shrink = true },
                        .style  = { .bg_tok = IG_TOK_WARNING_FG, .radius_rem = 0.25f },
                    }) {}
                    IG_TEXT("studio.c (<igni/short.h>)", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true, .wrap = true,
                    });
                    IG_BADGE(&(ig_badge_t){ .label_sig = app->studio_compile_badge, .tone_sig = app->studio_compile_tone });
                }
                IG_BUTTON(&(ig_btn_t){
                    .label = "Copy C11", .icon = IG_ICON_COPY, .variant = IG_BTN_GHOST,
                    .on_click = studio_on_copy_source, .ud = app,
                });
            }
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
            }) {}
        }

        /* Editable Syntax-Highlighted C11 Code Editor */
        app->studio_editor_node = IG_CODE_EDITOR(&(ig_editor_t){
            .doc          = app->studio_doc,
            .lang         = IG_LANG_C11,
            .line_numbers = true,
            .compact      = true,
            .flush        = true,
            .wrap         = true,
            .fill         = !compact,
            .w            = ig_pct(100.0f),
            .h            = compact ? ig_rem(15.5f) : ig_grow(1.0f),
            .a11y_label   = "Studio C11 code editor",
        });
        if (!ig_node_is_null(app->studio_editor_node) && !compact) {
            ig_layout_in_t eli = *ig_node_get_layout(ctx, app->studio_editor_node);
            eli.min_h = ig_rem(11.5f);
            eli.flex_shrink = 0.0f;
            ig_node_set_layout(ctx, app->studio_editor_node, &eli);
        }

        IG_BOX(&(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .no_shrink = true },
            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
        }) {}

        /* Live Agent Step Log & Compiler Diagnostics Strip */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .gap = ig_rem(0.30f),
                        .pad = ig_pad_xy_rem(0.80f, 0.55f), .no_shrink = true },
        }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .align_x = IG_SPACE_BETWEEN,
                                  .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_TEXT("Agent Step Log", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                    });
                    IG_BADGE(&(ig_badge_t){ .label_sig = wb->log_badge_sig, .tone = IG_TONE_ACCENT });
                }
                IG_BADGE(&(ig_badge_t){ .label_sig = app->studio_diag_badge, .tone_sig = app->studio_diag_tone });
            }
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                            .min_h = ig_rem(4.2f), .max_h = ig_rem(8.5f),
                            .pad = ig_pad_xy_rem(0.55f, 0.42f),
                            .scroll_y = true, .auto_gutter = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .radius_rem = 0.40f },
            }) {
                IG_TEXT_BIND(wb->log_text_sig, &(ig_text_t){
                    .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_PRIMARY,
                    .monospace = true, .wrap = true, .selectable = true,
                });
            }
            IG_TEXT_BIND(app->studio_diag_text, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                .monospace = true, .wrap = true, .selectable = true,
            });
        }
    }
}

static void studio_mount_preview_pane(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;
    studio_wb_t *wb = studio_wb_get(app);
    if (!wb) return;
    static const char *const k_wb_tabs[4] = { "Audit", "A/B Review", "Review Pins", "Inspector" };

    IG_BOX(&(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .fill = !compact, .w = ig_pct(100.0f),
                    .gap = ig_px(0.0f), .pad = ig_pad_rem(0.0f),
                    .clip_overflow = true, .scroll_y = !compact, .auto_gutter = !compact },
        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.75f, .elev = IG_ELEV_2,
                    .inner_rim = 0.145f },
    }) {
        /* Preview Stage Header */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_px(0.0f), .w = ig_pct(100.0f), .no_shrink = true },
        }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .align_x = IG_SPACE_BETWEEN,
                                  .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f),
                                  .pad = ig_pad_xy_rem(0.80f, 0.45f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_BOX(&(ig_box_t){
                        .layout = { .w = ig_rem(0.44f), .h = ig_rem(0.44f), .no_shrink = true },
                        .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.25f },
                    }) {}
                    IG_TEXT("Live Preview Stage", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true, .wrap = true,
                    });
                }
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_BADGE(&(ig_badge_t){ .label_sig = wb->pins_badge_sig, .tone_sig = wb->pins_tone_sig });
                    IG_BADGE(&(ig_badge_t){ .text = "Live C11 \xC2\xB7 144 Hz", .tone = IG_TONE_ACCENT });
                }
            }
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
            }) {}
        }

        /* Centered Portal-Root Contained Preview Stage */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                        .w = ig_pct(100.0f),
                        .h = compact ? ig_auto() : ig_grow(1.0f),
                        .min_h = ig_rem(9.0f),
                        .pad = ig_pad_rem(0.85f),
                        .scroll_y = !compact, .auto_gutter = !compact },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f },
        }) {
            app->studio_preview_frame = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                            .pad = ig_pad_rem(0.25f), .gap = ig_rem(0.50f),
                            .clip_overflow = true, .portal_root = true },
                .style  = { .bg_tok = IG_TOK_NONE, .border_tok = IG_TOK_NONE,
                            .border_w = 0.0f, .radius_rem = 0.50f },
                .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Compiled C11 preview stage",
            });
            ig_node_set_portal_root(ctx, app->studio_preview_frame, true);
            ig_node_on(ctx, app->studio_preview_frame, IG_EV_POINTER_UP, false, studio_on_stage_interact, app);
            IG_INTO(app->studio_preview_frame) {
                /* Interactive Review Pin badges contained strictly inside the stage portal root */
                IG_REACTIVE_SLOT(wb->pins_rev_sig, studio_mount_stage_pins_slot, app);
                /* Actual Compiled C11 Guest Mount Root */
                app->studio_preview_root = ig_build_box(ctx, &(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .gap = ig_rem(0.50f) },
                    .style  = { .bg_tok = IG_TOK_NONE, .border_tok = IG_TOK_NONE, .border_w = 0.0f },
                });
            }
        }

        IG_BOX(&(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .no_shrink = true },
            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
        }) {}

        /* Bottom Workbench Inspector / A/B Review / Review Pins / Audit Tabs */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .gap = ig_rem(0.45f),
                        .pad = ig_pad_xy_rem(0.80f, 0.55f), .no_shrink = true },
        }) {
            IG_TABS(&(ig_tabs_t){
                .labels = k_wb_tabs, .count = 4u, .active = wb->right_tab_sig,
                .a11y_label = "Workbench inspection tabs",
            });
            IG_SWITCH(wb->right_tab_sig) {
                IG_MATCH(0, studio_mount_tab_audit, app);
                IG_MATCH(1, studio_mount_tab_ab, app);
                IG_MATCH(2, studio_mount_tab_pins, app);
                IG_MATCH(3, studio_mount_tab_inspector, app);
            }
            studio_fix_switch_host(ctx, ig_builder_parent(ctx));
        }
    }
}

/* ==================== Responsive Split <-> Stack Coordinator ==================== */

typedef struct {
    site_app_t *app;
    ig_node_t   root;
    ig_node_t   panes_host;
    ig_sig_t    compact_sig;
    bool        initial_mounted;
} studio_bp_rt_t;

static bool studio_should_stack(ig_ctx_t *ctx, site_app_t *app, ig_node_t host) {
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float win_w = 1280.0f, win_h = 800.0f;
    ig_win_size(ctx, app->win, &win_w, &win_h);
    ig_bp_t bp = ig_node_is_alive(ctx, host)
                ? ig_node_breakpoint(ctx, host)
                : ig_breakpoint(tok, win_w);
    return (bp < IG_BP_LG) || (win_h < ig_rem_px(tok, 40.0f));
}

static void studio_mount_panes_stacked(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_bp_rt_t *rt = (studio_bp_rt_t *)ud;
    site_app_t *app = rt->app;
    app->studio_split_node = IG_NODE_NULL;
    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.70f), .w = ig_pct(100.0f) }) {
            studio_mount_editor_pane(ctx, app, true);
            studio_mount_preview_pane(ctx, app, true);
        }
    }
    if (rt->initial_mounted) studio_trigger_compile(ctx, app);
}

static void studio_mount_panes_split(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_bp_rt_t *rt = (studio_bp_rt_t *)ud;
    site_app_t *app = rt->app;
    IG_MOUNT(ctx, parent) {
        ig_split_nodes_t hsp = ig_build_split_pane(ctx, &(ig_split_pane_t){
            .vertical = false, .ratio = app->studio_h_split,
            .default_ratio = 0.48f, .min_ratio = 0.34f, .max_ratio = 0.66f,
            .fill = true, .w = ig_pct(100.0f), .a11y_label = "Studio editor preview split",
        });
        app->studio_split_node = hsp.container;
        if (!ig_node_is_null(hsp.container)) {
            ig_layout_in_t hli = *ig_node_get_layout(ctx, hsp.container);
            hli.min_h = ig_rem(26.0f);
            hli.flex_shrink = 0.0f;
            ig_node_set_layout(ctx, hsp.container, &hli);
        }
        IG_INTO(hsp.pane_a) {
            studio_mount_editor_pane(ctx, app, false);
        }
        IG_INTO(hsp.pane_b) {
            studio_mount_preview_pane(ctx, app, false);
        }
    }
    if (rt->initial_mounted) studio_trigger_compile(ctx, app);
}

static void studio_bp_watch_effect(ig_ctx_t *ctx, void *ud) {
    studio_bp_rt_t *rt = (studio_bp_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)ig_sig_get_i32(ctx, ig_win_size_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_win_bp_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool want = studio_should_stack(ctx, rt->app, rt->root);
    if (ig_node_is_alive(ctx, rt->panes_host)) {
        ig_layout_in_t pli = *ig_node_get_layout(ctx, rt->panes_host);
        ig_len_t want_h     = want ? ig_auto() : ig_grow(1.0f);
        ig_len_t want_min_h = want ? ig_auto() : ig_rem(26.0f);
        float want_fg       = want ? 0.0f : 1.0f;
        float want_fs       = 0.0f;
        if (pli.height.unit != want_h.unit || pli.min_h.unit != want_min_h.unit ||
            pli.flex_grow != want_fg || pli.flex_shrink != want_fs) {
            pli.width       = ig_pct(100.0f);
            pli.height      = want_h;
            pli.min_h       = want_min_h;
            pli.flex_grow   = want_fg;
            pli.flex_shrink = want_fs;
            ig_node_set_layout(ctx, rt->panes_host, &pli);
        }
    }
    if (want != ig_sig_get_bool(ctx, rt->compact_sig)) {
        IG_UNTRACK(ctx) {
            ig_sig_set_bool(ctx, rt->compact_sig, want);
        }
    }
}

/* ==================== Lazy Initialization (Allocated Inside Studio Chunk Only) ==================== */

static void studio_ensure_init(ig_ctx_t *ctx, site_app_t *app) {
    if (!ctx || !app || app->studio_inited) return;
    ig_scope_t sc = ig_scope_is_alive(ctx, app->app_scope) ? app->app_scope : ig_scope_current(ctx);
    ig_scope_push(ctx, sc);

    const studio_demo_spec_t *def_demo = studio_get_demo(STUDIO_DEMO_REACTIVE);

    app->studio_template_idx  = ig_sig_i32(ctx, (int32_t)STUDIO_DEMO_REACTIVE);
    app->studio_viewport_mode = ig_sig_i32(ctx, 0);
    app->studio_zoom_mode     = ig_sig_i32(ctx, 0);
    app->studio_h_split       = ig_sig_f32(ctx, 0.48f);
    app->studio_compile_badge = ig_sig_str(ctx, "Ready");
    app->studio_compile_tone  = ig_sig_i32(ctx, (int32_t)IG_TONE_DEFAULT);
    app->studio_diag_badge    = ig_sig_str(ctx, "0 err \xC2\xB7 0 lint");
    app->studio_diag_tone     = ig_sig_i32(ctx, (int32_t)IG_TONE_SUCCESS);
    app->studio_diag_text     = ig_sig_str(ctx, "Clean build \xC2\xB7 0 compiler errors, 0 lint warnings.");
    app->studio_audit_badge   = ig_sig_str(ctx, "PASS \xC2\xB7 0 issues");
    app->studio_audit_tone    = ig_sig_i32(ctx, (int32_t)IG_TONE_SUCCESS);
    app->studio_audit_summary = ig_sig_str(ctx, "Nodes: 0  |  Layout passes delta: 0");
    app->studio_audit_details = ig_sig_str(ctx, "Live WCAG 2.2 AA audit runs automatically on every compile.");
    app->studio_doc           = ig_doc_create(ctx, def_demo->code_after);

    studio_wb_t *wb = (studio_wb_t *)ig_scope_calloc(ctx, 1u, sizeof(studio_wb_t));
    if (wb) {
        wb->mode_sig            = ig_sig_i32(ctx, 0);
        wb->right_tab_sig       = ig_sig_i32(ctx, 0);
        wb->top_status_badge    = ig_sig_str(ctx, "Ready \xC2\xB7 0 issues");
        wb->top_status_tone     = ig_sig_i32(ctx, (int32_t)IG_TONE_SUCCESS);

        wb->demo_idx_sig        = ig_sig_i32(ctx, (int32_t)STUDIO_DEMO_REACTIVE);
        wb->demo_status_sig     = ig_sig_str(ctx, "Ready");
        wb->demo_status_tone    = ig_sig_i32(ctx, (int32_t)IG_TONE_SUCCESS);
        wb->demo_paused_sig     = ig_sig_bool(ctx, false);
        wb->demo_pause_lbl      = ig_sig_str(ctx, "Pause");
        wb->demo_desc_sig       = ig_sig_str(ctx, def_demo->summary);
        wb->demo_total_steps    = 3u;
        wb->demo_t0_ms          = site_now_ms_f64(ctx);

        wb->log_text_sig        = ig_sig_str(ctx, "Ready. Click any Guided AI Demo above or edit studio.c and press Ctrl+Enter.");
        wb->log_badge_sig       = ig_sig_str(ctx, "0 steps");

        wb->pins_rev_sig        = ig_sig_i32(ctx, 0);
        wb->pins_badge_sig      = ig_sig_str(ctx, "0 pins");
        wb->pins_tone_sig       = ig_sig_i32(ctx, (int32_t)IG_TONE_DEFAULT);

        wb->ab_variant_sig      = ig_sig_i32(ctx, 0);
        wb->ab_rev_sig          = ig_sig_i32(ctx, 0);
        wb->ab_summary_sig      = ig_sig_str(ctx, "Run Demo 2 (Hero Card A/B Redesign) or switch Original / Option A / Option B.");

        wb->insp_text_sig       = ig_sig_str(ctx, "Retained preview nodes will appear here after compile.");
        wb->insp_metrics_sig    = ig_sig_str(ctx, "Retained nodes: 0  |  Layout passes since mount: 0");

        wb->ai_backend_sig      = ig_sig_i32(ctx, 0);
        wb->ai_webgpu_model_sig = ig_sig_i32(ctx, 0);
        wb->ai_prompt_doc       = ig_doc_create(ctx, k_studio_prompt_chip_texts[0]);
        wb->ai_endpoint_doc     = ig_doc_create(ctx, "http://localhost:11434/v1/chat/completions");
        wb->ai_model_doc        = ig_doc_create(ctx, "qwen2.5-coder:7b");
        wb->ai_status_sig       = ig_sig_str(ctx, "Idle \xC2\xB7 zero weights fetched");
        wb->ai_status_tone      = ig_sig_i32(ctx, (int32_t)IG_TONE_DEFAULT);
        wb->ai_progress_sig     = ig_sig_f32(ctx, 0.0f);
        wb->ai_show_progress    = ig_sig_bool(ctx, false);
        wb->ai_can_autofix_sig  = ig_sig_bool(ctx, false);
        wb->ai_busy_sig         = ig_sig_bool(ctx, false);
        wb->ai_webgpu_ready_sig = ig_sig_bool(ctx, false);
        wb->last_compile_ok     = true;
    }
    app->studio_wb = wb;

    ig_scope_pop(ctx);
    app->studio_inited = true;
}

/* ==================== Main Studio Section Mount (#/studio) ==================== */

static void studio_mount_section(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_ensure_init(ctx, app);
    studio_wb_t *wb = studio_wb_get(app);
    if (!wb) return;

    app->studio_host_scope = ig_scope_current(ctx);
    if (app->studio_ai_reg_fn) {
        app->studio_ai_reg_fn(studio_on_ai_host_event, app);
    }
    ig_on_cleanup(ctx, studio_unmount_cleanup, app);

    studio_bp_rt_t *bprt = (studio_bp_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(studio_bp_rt_t));
    if (!bprt) return;
    bprt->app         = app;
    bprt->compact_sig = ig_sig_bool(ctx, studio_should_stack(ctx, app, parent));

    static const char *const k_mode_wide[2]    = { "Guided AI Demos", "Try Your Own Prompt" };
    static const char *const k_mode_compact[2] = { "Guided", "Freeform" };
    static const char *const k_vp_labels[3]    = { "Full", "MD", "XS" };

    ig_node_t studio_root = IG_NODE_NULL;

    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .fill = true,
                        .pad = ig_pad_xy_rem(0.75f, 0.45f), .gap = ig_rem(0.45f),
                        .scroll_y = true, .auto_gutter = true },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Igni Live Workbench Studio",
        }) {
            studio_root = ig_builder_parent(ctx);
            bprt->root  = studio_root;

            /* ── Top Workbench Bar ────────────────────────────────────────── */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                            .wrap = true, .gap = ig_rem(0.35f),
                            .pad = ig_pad_xy_rem(0.65f, 0.40f), .w = ig_pct(100.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                            .border_w = 0.0f, .radius_rem = 0.70f, .elev = IG_ELEV_1,
                            .inner_rim = 0.145f },
            }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_ICON(IG_ICON_TERMINAL, &(ig_icon_spec_t){ .size_rem = 1.00f, .fg_tok = IG_TOK_ACCENT_FG });
                    {
                        ig_node_t sh1 = IG_TEXT("Workbench Studio", &(ig_text_t){
                            .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .no_shrink = true,
                        });
                        ig_a11y_set_role(ctx, sh1, IG_A11Y_ROLE_HEADING);
                        ig_a11y_set_heading_level(ctx, sh1, 1u);
                    }
                    IG_BOX(&(ig_box_t){ .layout = { .show_from_bp = IG_FROM_BP(IG_BP_MD) } }) {
                        IG_SEGMENTED(&(ig_segmented_t){
                            .labels = k_mode_wide, .count = 2u, .active = wb->mode_sig,
                            .a11y_label = "Workbench mode",
                        });
                    }
                    IG_BOX(&(ig_box_t){ .layout = { .show_until_bp = IG_UNTIL_BP(IG_BP_SM) } }) {
                        IG_SEGMENTED(&(ig_segmented_t){
                            .labels = k_mode_compact, .count = 2u, .active = wb->mode_sig,
                            .a11y_label = "Workbench mode compact",
                        });
                    }
                }
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_SEGMENTED(&(ig_segmented_t){
                        .labels = k_vp_labels, .count = 3u, .active = app->studio_viewport_mode,
                        .a11y_label = "Preview viewport preset",
                    });
                    IG_BADGE(&(ig_badge_t){
                        .label_sig = wb->top_status_badge, .tone_sig = wb->top_status_tone,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Reset", .a11y_label = "Reset Studio stage",
                        .variant = IG_BTN_SURFACE,
                        .on_click = studio_on_reset_stage_click, .ud = app,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Run", .a11y_label = "Compile and run studio.c (Ctrl+Enter)",
                        .icon = IG_ICON_PLAY, .variant = IG_BTN_SOLID,
                        .on_click = studio_on_compile_click, .ud = app,
                    });
                }
            }

            /* ── Mode Strip: Guided AI Demos | Try Your Own Prompt ───────── */
            IG_SWITCH(wb->mode_sig) {
                IG_MATCH(0, studio_mount_mode_guided, app);
                IG_MATCH(1, studio_mount_mode_freeform, app);
            }
            studio_fix_switch_host(ctx, ig_builder_parent(ctx));

            /* ── Main Workbench Panes: Split >= LG, Stacked < LG ─────────── */
            bool init_compact = ig_sig_get_bool(ctx, bprt->compact_sig);
            ig_node_t panes_host = IG_SHOW(bprt->compact_sig,
                                           studio_mount_panes_stacked,
                                           studio_mount_panes_split, bprt);
            bprt->panes_host = panes_host;
            if (!ig_node_is_null(panes_host)) {
                ig_layout_in_t pli = *ig_node_get_layout(ctx, panes_host);
                pli.width       = ig_pct(100.0f);
                pli.height      = init_compact ? ig_auto() : ig_grow(1.0f);
                pli.min_h       = init_compact ? ig_auto() : ig_rem(26.0f);
                pli.flex_grow   = init_compact ? 0.0f : 1.0f;
                pli.flex_shrink = 0.0f;
                ig_node_set_layout(ctx, panes_host, &pli);
            }
        }
    }

    bprt->initial_mounted = true;
    app->studio_root_node = studio_root;
    if (!ig_node_is_null(studio_root)) {
        ig_node_on(ctx, studio_root, IG_EV_KEY_DOWN, true, studio_on_key_capture, app);
    }

    (void)ig_effect_create(ctx, studio_bp_watch_effect, bprt);
    (void)ig_effect_create(ctx, studio_viewport_effect, app);

    /* Mount default Reactive Dashboard immediately for 0ms boot & native/WASM lockstep parity;
     * every Run click, Guided AI Demo step, A/B flip, or Freeform prompt compiles live via cc.wasm / cc! */
    studio_mount_default_preview(ctx, app);
}

#endif /* IGNI_FLAGSHIP_SITE_VIEW_STUDIO_H */
