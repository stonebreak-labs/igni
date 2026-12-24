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
 *             + sleek 1-line Speed strip (10/s | 100/s | 1k/s) + 'Local AI ->'
 *           - Local AI Chat: real multi-turn tool-calling prompt composer + Model Picker IG_POPOVER
 *   - Right (~66% on >= LG): 100% REAL shared Igni Workbench (`ig_wb_mount`, embedded=true)
 *   - Narrow / Mobile (< LG): Clean 2-tab top switcher (`Agent` | `Workbench · ...`)
 *
 * Modular unity headers (<= 950 lines each):
 *   - site_studio_exec.h  : Compile/audit bridge, frame-paced streamer & guided sessions
 *   - site_studio_tools.h : Multi-turn OpenAI Workbench tools & AI host events
 *   - site_studio_ui.h    : UI callbacks, chat turns, model popover & mode-adaptive footers
 *   - site_view_studio.h  : Workbench host bridges, default guest & top-level mount hub
 */

/* Forward declarations shared across studio unity headers */
static void studio_compile_source(studio_wb_t *st, const char *src, uint32_t turn_idx, uint32_t step_idx);
static void studio_execute_step_action_src(studio_wb_t *st, studio_step_action_t action,
                                           const char *src_override,
                                           uint32_t turn_idx, uint32_t step_idx);
static void studio_start_guided_step(studio_wb_t *st, uint32_t step_idx, bool auto_continue);
static void studio_schedule_next_guided_step(studio_wb_t *st);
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

/* ==================== Chat Auto-Scroll (Post-Layout Same-Frame Snap, Zero Bounce) ==================== */

static void studio_chat_maybe_autoscroll(studio_wb_t *st) {
    if (!st || !st->ctx || !st->chat_pinned_bottom) return;
    if (!ig_node_is_alive(st->ctx, st->chat_scroll)) return;
    const ig_layout_out_t *ro = ig_node_get_rect_out(st->ctx, st->chat_scroll);
    if (!ro) return;
    float max_y = ro->content_h > ro->rect.h ? (ro->content_h - ro->rect.h) : 0.0f;
    if (fabsf(ro->scroll_y - max_y) <= 0.5f) return;
    st->chat_autoscrolling = true;
    ig_node_set_scroll(st->ctx, st->chat_scroll, 0.0f, max_y);
    st->chat_autoscrolling = false;
}

static void studio_on_chat_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)ctx; (void)node; (void)rect;
    studio_chat_maybe_autoscroll((studio_wb_t *)ud);
}

static void studio_code_maybe_autoscroll(studio_wb_t *st) {
    if (!st || !st->ctx) return;
    if (!ig_node_is_alive(st->ctx, st->streamer.code_scroll)) return;
    const ig_layout_out_t *ro = ig_node_get_rect_out(st->ctx, st->streamer.code_scroll);
    if (!ro) return;
    float max_y = ro->content_h > ro->rect.h ? (ro->content_h - ro->rect.h) : 0.0f;
    if (fabsf(ro->scroll_y - max_y) <= 0.5f) return;
    ig_node_set_scroll(st->ctx, st->streamer.code_scroll, 0.0f, max_y);
}

static void studio_on_code_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)ctx; (void)node; (void)rect;
    studio_code_maybe_autoscroll((studio_wb_t *)ud);
}

static void studio_on_chat_scroll(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st || !ig_node_is_alive(ev->ctx, st->chat_scroll)) return;
    if (st->chat_autoscrolling) return;
    if (ev->dy < -0.5f) {
        /* User scrolled UP: immediately unpin so streaming never fights manual scroll! */
        st->chat_pinned_bottom = false;
        return;
    }
    const ig_layout_out_t *ro = ig_node_get_rect_out(ev->ctx, st->chat_scroll);
    if (!ro) return;
    float max_y = ro->content_h - ro->rect.h;
    if (max_y <= 0.0f) {
        st->chat_pinned_bottom = true;
    } else {
        st->chat_pinned_bottom = (ro->scroll_y >= max_y - 16.0f);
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
    st->compile_in_flight = false;
    st->guided_wait_compile = false;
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
                }
                IG_TEXT_BIND(s->readout, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true, .wrap = true,
                });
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

/* ==================== Modular Studio Sub-Headers (Unity Build) ==================== */

#include "site_studio_exec.h"
#include "site_studio_tools.h"
#include "site_studio_ui.h"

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
    st->compile_in_flight   = false;
    st->guided_wait_compile = false;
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
    ig_str_buf_free(&st->streamer.code_buf);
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

static void studio_init_signals(ig_ctx_t *ctx, site_app_t *app, ig_node_t parent, studio_wb_t *st) {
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
    st->model_btn_label       = ig_sig_str(ctx, "qwen2.5");
    st->ai_busy_sig           = ig_sig_bool(ctx, false);
    st->ai_send_label_sig     = ig_sig_str(ctx, "Send");
}

static void studio_mount_left_pane(ig_ctx_t *ctx, ig_node_t pane_a, studio_wb_t *st) {
    IG_MOUNT(ctx, pane_a) {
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
                ig_node_on_layout(ctx, st->chat_scroll, studio_on_chat_layout, st);
                IG_INTO(st->chat_scroll) {
                    ig_node_t tr_slot = IG_REACTIVE_SLOT(st->turns_rev_sig, studio_mount_chat_turns, st);
                    if (!ig_node_is_null(tr_slot)) {
                        ig_layout_in_t tli = *ig_node_get_layout(ctx, tr_slot);
                        tli.width       = ig_pct(100.0f);
                        tli.gap_y       = ig_rem(0.75f);
                        tli.flex_shrink = 0.0f;
                        ig_node_set_layout(ctx, tr_slot, &tli);
                        ig_node_on_layout(ctx, tr_slot, studio_on_chat_layout, st);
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
}

static void studio_mount_right_workbench(ig_ctx_t *ctx, site_app_t *app, ig_node_t pane_b, studio_wb_t *st) {
    IG_MOUNT(ctx, pane_b) {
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
    ig_str_buf_init(&st->streamer.code_buf,   ig_alloc_default());
    ig_str_buf_init(&st->current_src,         ig_alloc_default());

    app->studio_wb         = st;
    app->studio_host_scope = ig_scope_current(ctx);

    studio_init_signals(ctx, app, parent, st);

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

            studio_mount_left_pane(ctx, sp.pane_a, st);
            studio_mount_right_workbench(ctx, app, sp.pane_b, st);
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
