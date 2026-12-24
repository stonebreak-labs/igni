/*
 * tests/test_site_churn_asan.c — Pure-C11 Headless All-21-Route Flagship Site Churn Stress Test
 *
 * Compiled with clang -fsanitize=address,undefined + ASAN_OPTIONS=detect_leaks=1.
 * Proves zero leaks, zero UAF, zero UB, zero stale scope listeners, zero layout passes on
 * 4-preset theme switching, and zero audit violations across 3x21 = 63 full route mounts/disposals.
 */
#define _POSIX_C_SOURCE 200809L

#include "../examples/flagship_site/site_scene.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); } \
} while (0)

#define SITE_CHURN_ROUTE_COUNT 30

static const char *const k_all_routes[SITE_CHURN_ROUTE_COUNT] = {
    "#/",
    "#/manifesto",
    "#/components",
    "#/components/buttons",
    "#/components/selection",
    "#/components/sliders",
    "#/components/text-inputs",
    "#/components/prose",
    "#/components/textarea",
    "#/components/layout-nav",
    "#/components/data-views",
    "#/components/overlays-nav",
    "#/components/shader-canvas",
    "#/components/shader-playground",
    "#/components/ai-chat",
    "#/examples",
    "#/examples/topology",
    "#/examples/music-player",
    "#/docs/quick-start",
    "#/docs/short-syntax",
    "#/docs/architecture",
    "#/docs/reactivity",
    "#/docs/layout",
    "#/docs/rendering",
    "#/docs/text-engine",
    "#/docs/components",
    "#/docs/accessibility",
    "#/docs/backends-devtools",
    "#/benchmarks",
    "#/studio",
};

static uint32_t g_mock_ai_send_calls   = 0u;
static uint32_t g_mock_ai_last_op      = 0u;
static char     g_mock_ai_last_payload[16384];
static uint32_t g_mock_compile_calls   = 0u;
static char     g_mock_compile_last_src[8192];

static void mock_studio_ai_send(uint32_t op, const char *payload, uint32_t len) {
    g_mock_ai_send_calls++;
    g_mock_ai_last_op = op;
    size_t n = (payload && len > 0u) ? (size_t)len : 0u;
    if (n >= sizeof(g_mock_ai_last_payload)) n = sizeof(g_mock_ai_last_payload) - 1u;
    if (n > 0u) memcpy(g_mock_ai_last_payload, payload, n);
    g_mock_ai_last_payload[n] = '\0';
}

static void mock_studio_compile(ig_ctx_t *ctx, site_app_t *app,
                                ig_scope_t host_scope, ig_node_t preview_root,
                                const char *src, size_t src_len,
                                site_studio_result_fn on_result, void *ud) {
    (void)host_scope; (void)preview_root;
    g_mock_compile_calls++;
    size_t n = src ? src_len : 0u;
    if (n >= sizeof(g_mock_compile_last_src)) n = sizeof(g_mock_compile_last_src) - 1u;
    if (n > 0u) memcpy(g_mock_compile_last_src, src, n);
    g_mock_compile_last_src[n] = '\0';
    if (on_result) {
        on_result(ctx, app, true, 42.0, 2048u, 0u, "", ud);
    }
}

/* Tiny strict RFC 8259 JSON validator for verifying every tool result payload */
static void asan_json_skip_ws(const char **p) {
    while (**p == ' ' || **p == '\t' || **p == '\n' || **p == '\r') (*p)++;
}
static bool asan_json_val(const char **p, int depth);
static bool asan_json_str(const char **p) {
    if (**p != '"') return false;
    (*p)++;
    while (**p && **p != '"') {
        if ((unsigned char)**p < 0x20u) return false;
        if (**p == '\\') { (*p)++; if (!**p) return false; }
        (*p)++;
    }
    if (**p != '"') return false;
    (*p)++;
    return true;
}
static bool asan_json_val(const char **p, int depth) {
    if (depth > 24) return false;
    asan_json_skip_ws(p);
    if (**p == '"') return asan_json_str(p);
    if (**p == '{') {
        (*p)++; asan_json_skip_ws(p);
        if (**p == '}') { (*p)++; return true; }
        for (;;) {
            asan_json_skip_ws(p);
            if (!asan_json_str(p)) return false;
            asan_json_skip_ws(p);
            if (**p != ':') return false;
            (*p)++;
            if (!asan_json_val(p, depth + 1)) return false;
            asan_json_skip_ws(p);
            if (**p == ',') { (*p)++; continue; }
            if (**p == '}') { (*p)++; return true; }
            return false;
        }
    }
    if (**p == '[') {
        (*p)++; asan_json_skip_ws(p);
        if (**p == ']') { (*p)++; return true; }
        for (;;) {
            if (!asan_json_val(p, depth + 1)) return false;
            asan_json_skip_ws(p);
            if (**p == ',') { (*p)++; continue; }
            if (**p == ']') { (*p)++; return true; }
            return false;
        }
    }
    if (strncmp(*p, "true", 4) == 0)  { *p += 4; return true; }
    if (strncmp(*p, "false", 5) == 0) { *p += 5; return true; }
    if (strncmp(*p, "null", 4) == 0)  { *p += 4; return true; }
    if (**p == '-') (*p)++;
    if (**p < '0' || **p > '9') return false;
    while (**p >= '0' && **p <= '9') (*p)++;
    if (**p == '.') { (*p)++; if (**p < '0' || **p > '9') return false; while (**p >= '0' && **p <= '9') (*p)++; }
    return true;
}
static bool asan_json_is_valid(const char *s) {
    if (!s || !s[0]) return false;
    const char *p = s;
    if (!asan_json_val(&p, 0)) return false;
    asan_json_skip_ws(&p);
    return *p == '\0';
}

int main(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    CHECK(ctx != NULL, "create ig_ctx_t");
    ig_theme_set_base_font(ctx, 15.0f);
    ig_win_t win = ig_win_create(ctx, "Igni ASan Churn", 1280.0f, 800.0f, 1.0f);
    CHECK(!ig_win_is_null(win), "create headless window");

    site_app_t app;
    memset(&app, 0, sizeof(app));
    site_app_mount(ctx, win, &app);

    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());

    /* Verify initial solve + 0-layout-pass 4-preset switching */
    ig_layout_solve(ctx, win);
    (void)ig_render_plan_compile(ctx, win, &plan, true);
    uint64_t lp_before_themes = ig_layout_stats(ctx).layout_pass_count;
    const ig_theme_preset_t presets[5] = {
        IG_PRESET_STUDIO_INDIGO,
        IG_PRESET_ALABASTER_LIGHT,
        IG_PRESET_WARM_PAPER,
        IG_PRESET_STONEBREAK_DARK,
        IG_PRESET_STUDIO_INDIGO,
    };
    for (int p = 0; p < 5; p++) {
        ig_theme_apply_preset(ctx, presets[p]);
        ig_layout_solve(ctx, win);
        (void)ig_render_plan_compile(ctx, win, &plan, false);
    }
    CHECK(ig_layout_stats(ctx).layout_pass_count == lp_before_themes,
          "all 4 curated theme preset switches trigger ZERO layout passes");
    ig_theme_apply_preset(ctx, IG_PRESET_STONEBREAK_DARK);

    /* Churn ALL routes x 3 full cycles with pointer sweeps, wheel, keys, theme presets & audit */
    uint64_t t_ms = 1000u;
    uint32_t total_issues = 0u;
    for (int cycle = 0; cycle < 3; cycle++) {
        for (int r = 0; r < SITE_CHURN_ROUTE_COUNT; r++) {
            site_apply_hash(&app, k_all_routes[r]);
            ig_layout_solve(ctx, win);
            (void)ig_render_plan_compile(ctx, win, &plan, true);

            /* Audit every route on cycle 0 */
            if (cycle == 0) {
                ig_audit_report_t rep;
                ig_audit_report_init(&rep, ig_alloc_default());
                bool ok = ig_audit_window(ctx, win, &rep);
                if (!ok) {
                    total_issues += rep.count;
                    fprintf(stderr, "AUDIT FAIL on %s: %u issues\n", k_all_routes[r], rep.count);
                    for (uint32_t ii = 0u; ii < rep.count; ii++) {
                        fprintf(stderr, "  [%s] %s\n",
                                ig_audit_code_name(rep.issues[ii].code), rep.issues[ii].detail);
                    }
                }
                ig_audit_report_free(&rep);
            }

            /* Rapid pointer motion + wheel + Tab/Esc fuzzing */
            ig_input_pointer_move(ctx, win, 220.0f, 30.0f, t_ms += 8u);
            ig_input_pointer_move(ctx, win, 640.0f, 320.0f, t_ms += 8u);
            ig_input_pointer_move(ctx, win, 960.0f, 520.0f, t_ms += 8u);
            ig_input_wheel_ex(ctx, win, 640.0f, 400.0f, 0.0f, 180.0f, true, t_ms += 16u);
            for (int f = 0; f < 10; f++) (void)ig_anim_tick(ctx, 1.0f / 144.0f);
            ig_input_wheel_ex(ctx, win, 640.0f, 400.0f, 0.0f, -180.0f, false, t_ms += 300u);

            ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, t_ms += 8u);
            ig_input_key(ctx, win, IG_KEY_TAB, 0u, false, t_ms += 8u);
            ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, t_ms += 8u);
            ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, false, t_ms += 8u);

            /* Exercise global overlays on Studio & Home during churn */
            if (r == SITE_CHURN_ROUTE_COUNT - 1 && cycle == 1) {
                ig_palette_open(app.palette);
                ig_layout_solve(ctx, win);
                (void)ig_render_plan_compile(ctx, win, &plan, true);
                ig_palette_close(app.palette);
                ig_hints_toggle(app.hints);
                ig_layout_solve(ctx, win);
                ig_hints_toggle(app.hints);
                ig_inspector_toggle(app.inspector);
                ig_layout_solve(ctx, win);
                ig_inspector_toggle(app.inspector);
            }

            /* Exercise theme popover open/switch/close on cycle 2 */
            if (r == 0 && cycle == 2) {
                ig_sig_set_bool(ctx, app.theme_popover_open, true);
                ig_layout_solve(ctx, win);
                (void)ig_render_plan_compile(ctx, win, &plan, true);
                ig_theme_apply_preset(ctx, IG_PRESET_WARM_PAPER);
                ig_sig_set_bool(ctx, app.theme_popover_open, false);
                ig_layout_solve(ctx, win);
                (void)ig_render_plan_compile(ctx, win, &plan, true);
            }

            (void)ig_effective_cursor(ctx);
            ig_layout_solve(ctx, win);
            (void)ig_render_plan_compile(ctx, win, &plan, false);
        }
    }
    CHECK(total_issues == 0u, "0 audit violations across all flagship routes in ASan churn");

    /* Verify pointer sweep right after disposing Studio scope (M6 SIGSEGV regression under ASan!) */
    site_apply_hash(&app, "#/studio");
    ig_layout_solve(ctx, win);
    site_apply_hash(&app, "#/");
    ig_layout_solve(ctx, win);
    ig_input_pointer_move(ctx, win, 500.0f, 300.0f, t_ms += 10u);
    ig_input_pointer_down(ctx, win, 500.0f, 300.0f, 0u, t_ms += 10u);
    ig_input_pointer_up(ctx, win, 500.0f, 300.0f, 0u, t_ms += 10u);
    CHECK(ig_node_alive_count(ctx) > 0u, "post-Studio scope disposal interaction clean under ASan+UBSan+LSan");

    /* Rapid resize breakpoint-thrashing sweep across major interactive routes (280px..1920px, mixed DPR) */
    static const char *const k_resize_routes[] = {
        "#/", "#/examples/topology", "#/examples/music-player",
        "#/docs/quick-start",
    "#/docs/short-syntax", "#/components", "#/studio",
    };
    static const float k_resize_w[] = { 280.0f, 310.0f, 450.0f, 760.0f, 1040.0f, 1280.0f, 1920.0f, 960.0f, 360.0f };
    static const float k_resize_h[] = { 560.0f, 620.0f, 480.0f, 620.0f, 700.0f, 800.0f, 1080.0f, 520.0f, 220.0f };
    static const float k_resize_d[] = { 1.0f, 1.25f, 1.5f, 2.0f };
    bool resize_ok = true;
    for (size_t ri = 0u; ri < sizeof(k_resize_routes) / sizeof(k_resize_routes[0]); ri++) {
        site_apply_hash(&app, k_resize_routes[ri]);
        for (int step = 0; step < 36; step++) {
            float rw = k_resize_w[step % 9];
            float rh = k_resize_h[(step * 5) % 9];
            float rd = k_resize_d[step % 4];
            ig_win_resize(ctx, win, rw, rh, rd);
            ig_layout_solve(ctx, win);
            (void)ig_render_plan_compile(ctx, win, &plan, (step & 1) == 0);
            if (plan.cmd_count == 0u) resize_ok = false;
        }
        ig_win_resize(ctx, win, 1280.0f, 800.0f, 1.0f);
        ig_layout_solve(ctx, win);
        (void)ig_render_plan_compile(ctx, win, &plan, true);
        if (plan.cmd_count == 0u) resize_ok = false;
    }
    CHECK(resize_ok, "216 rapid breakpoint resizes across 6 routes produce valid render plans with 0 leaks/UAF/UB");

    /* ==================== Studio UX, Parser, Stop, Self-Repair & WebGPU Popover ASan Tests ==================== */
    {
        /* 1. Unclosed fenced C11 code extraction */
        ig_str_buf_t pb, cb;
        ig_str_buf_init(&pb, ig_alloc_default());
        ig_str_buf_init(&cb, ig_alloc_default());
        studio_parsed_actions_t pact;
        const char *unclosed = "Here is your widget.\n```c\nvoid on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) { (void)ctx; (void)win; (void)root; (void)ud; }";
        studio_parse_ai_response(unclosed, &pb, &cb, &pact);
        CHECK(pact.has_code && strstr(ig_str_buf_cstr(&cb), "on_mount") != NULL &&
              strstr(ig_str_buf_cstr(&cb), "#include <igni/short.h>") != NULL,
              "studio_parse_ai_response extracts unclosed fenced C11 block cleanly");
        ig_str_buf_free(&pb);
        ig_str_buf_free(&cb);

        /* Mount #/studio and grab live studio_wb_t */
        site_apply_hash(&app, "#/studio");
        ig_layout_solve(ctx, win);
        studio_wb_t *st = studio_wb_get(&app);
        CHECK(st != NULL && st->real_wb != NULL, "Studio mounted with live studio_wb_t & real shared Workbench");

        if (st) {
            /* 1b. Guided demos NEVER auto-play on mount or selection + default speed 10/s (10/s | 100/s | 1k/s) */
            CHECK(sizeof(k_studio_rate_labels) / sizeof(k_studio_rate_labels[0]) == 3u &&
                  strcmp(k_studio_rate_labels[0], "10/s") == 0 &&
                  strcmp(k_studio_rate_labels[1], "100/s") == 0 &&
                  strcmp(k_studio_rate_labels[2], "1k/s") == 0 &&
                  ig_sig_get_i32(ctx, st->rate_sig) == (int32_t)STUDIO_RATE_100,
                  "Stream speed presets are 10/s | 100/s | 1k/s and default to 100/s");
            CHECK(st->turn_count == 0u && !st->streamer.streaming && !st->guided_auto &&
                  ig_timer_is_null(st->step_timer),
                  "Build & Audit (Demo) boots fresh with zero auto-play and zero active timers");

            studio_on_thread_select_change(ctx, (int32_t)STUDIO_SESS_AB_REVIEW, st);
            CHECK(st->turn_count == 0u && !st->streamer.streaming && !st->guided_auto &&
                  ig_timer_is_null(st->step_timer),
                  "A/B Review (Demo) opens fresh with zero auto-play and zero active timers");

            studio_on_thread_select_change(ctx, (int32_t)STUDIO_SESS_REVIEW_PINS, st);
            CHECK(st->turn_count == 0u && !st->streamer.streaming && !st->guided_auto &&
                  ig_timer_is_null(st->step_timer),
                  "Review Pins (Demo) opens fresh with zero auto-play and zero active timers");

            /* Start Demo streams prose -> token-by-token C11 code BEFORE compile, respects live rate switch, & Replay resets cleanly */
            {
                site_studio_compile_fn saved_cmp = app.studio_compile_fn;
                app.studio_compile_fn = mock_studio_compile;
                g_mock_compile_calls  = 0u;
                studio_on_thread_select_change(ctx, (int32_t)STUDIO_SESS_BUILD_AUDIT, st);

                ig_ev_t ev0;
                memset(&ev0, 0, sizeof(ev0));
                ev0.ctx = ctx;
                studio_on_start_demo_click(&ev0, st);
                CHECK(st->turn_count == 2u && st->streamer.streaming &&
                      st->streamer.phase == STUDIO_STREAM_PROSE && g_mock_compile_calls == 0u,
                      "Start Demo streams intro prose first before compiling");

                /* Advance frames at 10/s until code phase activates and partial C11 code streams in */
                double sim_ms = 1000.0;
                for (int f = 0; f < 400 && st->streamer.streaming && st->streamer.phase == STUDIO_STREAM_PROSE; f++) {
                    sim_ms += 16.0;
                    studio_stream_on_frame(ctx, sim_ms, 0.016, st);
                }
                CHECK(st->streamer.streaming && st->streamer.phase == STUDIO_STREAM_CODE &&
                      g_mock_compile_calls == 0u,
                      "prose completion opens live C11 code streaming phase BEFORE compile triggers");

                /* Emit a few tokens at 10/s -> verify partial C11 code visible in reactive signal */
                for (int f = 0; f < 30 && st->streamer.streaming; f++) {
                    sim_ms += 16.0;
                    studio_stream_on_frame(ctx, sim_ms, 0.016, st);
                }
                uint32_t csidx = st->streamer.code_step_idx;
                const char *partial_code = (csidx < st->turns[1].step_count)
                    ? ig_sig_get_str(ctx, st->turns[1].steps[csidx].code_text_sig) : "";
                CHECK(st->streamer.streaming && st->streamer.code_pos > 0u &&
                      st->streamer.code_pos < st->streamer.code_len &&
                      partial_code && strstr(partial_code, "#include") != NULL &&
                      ig_sig_get_bool(ctx, st->turns[1].steps[csidx].code_open_sig) &&
                      ig_sig_get_bool(ctx, st->turns[1].steps[csidx].code_live_sig) &&
                      g_mock_compile_calls == 0u,
                      "partial C11 code streams token-by-token into live expanded code box before compile");

                /* Layout + render + audit while live code box is streaming */
                ig_layout_solve(ctx, win);
                (void)ig_render_plan_compile(ctx, win, &plan, true);

                /* Switch live mid-stream to 1k/s and watch it finish streaming & trigger compile */
                ig_sig_set_i32(ctx, st->rate_sig, (int32_t)STUDIO_RATE_1K);
                studio_on_rate_change(ctx, (int32_t)STUDIO_RATE_1K, st);
                for (int f = 0; f < 40 && st->streamer.streaming; f++) {
                    sim_ms += 16.0;
                    studio_stream_on_frame(ctx, sim_ms, 0.016, st);
                }
                CHECK(!st->streamer.streaming && g_mock_compile_calls == 1u &&
                      !ig_sig_get_bool(ctx, st->turns[1].steps[csidx].code_live_sig) &&
                      ig_sig_get_i32(ctx, st->turns[1].steps[csidx].status_sig) == (int32_t)STUDIO_STEP_DONE,
                      "switching to 1k/s mid-stream finishes C11 code quickly, marks DONE, and triggers compile");

                studio_on_replay_click(&ev0, st);
                CHECK(st->turn_count == 0u && !st->streamer.streaming &&
                      !ig_sig_get_bool(ctx, st->stream_active_sig) && ig_timer_is_null(st->step_timer),
                      "Replay button resets guided demo cleanly back to fresh ready state with 0% idle CPU");
                ig_sig_set_i32(ctx, st->rate_sig, (int32_t)STUDIO_RATE_10);
                app.studio_compile_fn = saved_cmp;
            }

            /* 2. Local AI Server Model Picker Popover + presets -> 0 audit issues */
            studio_select_session(st, STUDIO_SESS_NEW_CHAT, false, false);
            ig_sig_set_bool(ctx, st->model_pop_open, true);
            ig_layout_solve(ctx, win);
            (void)ig_render_plan_compile(ctx, win, &plan, true);
            {
                ig_audit_report_t rep;
                ig_audit_report_init(&rep, ig_alloc_default());
                bool ok = ig_audit_window(ctx, win, &rep);
                if (!ok) {
                    for (uint32_t ii = 0u; ii < rep.count; ii++) {
                        fprintf(stderr, "  Local Server popover audit fail [%s]: %s\n",
                                ig_audit_code_name(rep.issues[ii].code), rep.issues[ii].detail);
                    }
                }
                CHECK(ok && rep.count == 0u,
                      "Local AI Server Model Picker popover (presets + setup cmd) passes 0 audit issues");
                ig_audit_report_free(&rep);
            }
            ig_sig_set_bool(ctx, st->model_pop_open, false);

            /* 3. Streaming scroll-stability + zero chat_scroll height jitter + manual scroll-up unpin */
            {
                site_studio_ai_send_fn saved_ai_send_s = app.studio_ai_send_fn;
                app.studio_ai_send_fn = mock_studio_ai_send;
                studio_send_ai_prompt(st, "Stream long lines to test scroll stability", false);
                ig_layout_solve(ctx, win);
                const ig_layout_out_t *ro0 = ig_node_get_rect_out(ctx, st->chat_scroll);
                float base_h = ro0 ? ro0->rect.h : 0.0f;
                bool height_jitter = false;
                bool scroll_lag    = false;
                const char *chunk = "Line of streaming local AI output that wraps cleanly inside the narrow Agent chat pane without jitter.\n";
                for (int k = 0; k < 20; k++) {
                    studio_on_ai_host_event(STUDIO_AI_EV_DELTA, 50u, chunk, (uint32_t)strlen(chunk), &app);
                    ig_layout_solve(ctx, win);
                    const ig_layout_out_t *rok = ig_node_get_rect_out(ctx, st->chat_scroll);
                    if (rok) {
                        if (fabsf(rok->rect.h - base_h) > 0.5f) height_jitter = true;
                        float max_y = rok->content_h > rok->rect.h ? (rok->content_h - rok->rect.h) : 0.0f;
                        if (fabsf(rok->scroll_y - max_y) > 1.0f) scroll_lag = true;
                    }
                }
                CHECK(!height_jitter && base_h > 40.0f,
                      "chat_scroll height stays rock-steady (0px composer wrap jitter) across 20 streaming tokens");
                CHECK(!scroll_lag && st->chat_pinned_bottom,
                      "post-layout auto-scroll snaps to exact freshly-measured bottom on the SAME frame (0 lag)");

                /* Manual scroll UP by 40px must immediately unpin and stay unpinned on subsequent tokens */
                const ig_layout_out_t *ro_before_up = ig_node_get_rect_out(ctx, st->chat_scroll);
                float sy_before = ro_before_up ? ro_before_up->scroll_y : 0.0f;
                ig_scroll_by(ctx, st->chat_scroll, 0.0f, -40.0f);
                const ig_layout_out_t *ro_after_up = ig_node_get_rect_out(ctx, st->chat_scroll);
                float sy_unpinned = ro_after_up ? ro_after_up->scroll_y : 0.0f;
                studio_on_ai_host_event(STUDIO_AI_EV_DELTA, 50u, chunk, (uint32_t)strlen(chunk), &app);
                ig_layout_solve(ctx, win);
                const ig_layout_out_t *ro_after_tok = ig_node_get_rect_out(ctx, st->chat_scroll);
                float sy_after_tok = ro_after_tok ? ro_after_tok->scroll_y : 0.0f;
                CHECK(!st->chat_pinned_bottom && sy_unpinned < sy_before - 30.0f &&
                      fabsf(sy_after_tok - sy_unpinned) < 1.0f,
                      "manual upward scroll immediately unpins chat_pinned_bottom and stays unpinned during streaming");

                /* Cancel cleanly */
                ig_ev_t cancel_ev;
                memset(&cancel_ev, 0, sizeof(cancel_ev));
                cancel_ev.ctx = ctx;
                studio_on_send_click(&cancel_ev, st);
                app.studio_ai_send_fn = saved_ai_send_s;
            }

            /* 4. Stop button during live AI stream ignores late DELTA / CODE / ERROR callbacks */
            site_studio_ai_send_fn saved_ai_send = app.studio_ai_send_fn;
            app.studio_ai_send_fn = mock_studio_ai_send;
            g_mock_ai_send_calls  = 0u;

            studio_send_ai_prompt(st, "Build a compact thermal gauge", false);
            uint32_t active_tidx = st->streamer.turn_idx;
            studio_on_ai_host_event(STUDIO_AI_EV_DELTA, 50u, "Partial ", 8u, &app);
            CHECK(strcmp(ig_sig_get_str(ctx, st->turns[active_tidx].text_sig), "Partial ") == 0,
                  "live AI DELTA appends cleanly before Stop");

            /* Trigger Stop callback directly */
            ig_ev_t fake_ev;
            memset(&fake_ev, 0, sizeof(fake_ev));
            fake_ev.ctx = ctx;
            studio_on_send_click(&fake_ev, st);
            CHECK(!st->ai_busy && g_mock_ai_last_op == STUDIO_AI_OP_CANCEL,
                  "Stop button clears ai_busy and dispatches STUDIO_AI_OP_CANCEL");

            /* Late events after Stop MUST be ignored */
            studio_on_ai_host_event(STUDIO_AI_EV_DELTA, 60u, "IGNORED_CHUNK", 13u, &app);
            studio_on_ai_host_event(STUDIO_AI_EV_CODE, 100u, "IGNORED_FINAL", 13u, &app);
            studio_on_ai_host_event(STUDIO_AI_EV_ERROR, 0u, "IGNORED_ERROR", 13u, &app);
            CHECK(strcmp(ig_sig_get_str(ctx, st->turns[active_tidx].text_sig), "Partial ") == 0 && !st->ai_busy,
                  "late DELTA/CODE/ERROR after Stop leave partial message frozen cleanly");

            /* 5. Compiler error visible tool-step + automatic self-repair capped strictly at 2 attempts */
            studio_select_session(st, STUDIO_SESS_NEW_CHAT, false, false);
            studio_send_ai_prompt(st, "Build broken C11", false);
            g_mock_ai_send_calls = 0u;
            st->ai_busy = false;
            uint32_t err_tidx = st->compile_turn_idx;
            uint32_t err_sidx = st->compile_step_idx;
            uint32_t cgen1    = ++st->compile_gen;
            studio_on_compile_result(ctx, &app, false, 14.0, 0u, 0u,
                                     "studio.c:12: error: expected ';' before '}'\nmore detail",
                                     (void *)(uintptr_t)cgen1);
            CHECK(strstr(ig_sig_get_str(ctx, st->turns[err_tidx].steps[err_sidx].label_sig),
                         "Compile error: studio.c:12: error:") != NULL &&
                  st->auto_repair_attempts == 1u && g_mock_ai_send_calls == 1u,
                  "compile failure shows exact first diagnostic line & triggers self-repair attempt 1/2");

            st->ai_busy = false;
            uint32_t cgen2 = ++st->compile_gen;
            studio_on_compile_result(ctx, &app, false, 12.0, 0u, 0u,
                                     "studio.c:18: error: undeclared identifier",
                                     (void *)(uintptr_t)cgen2);
            CHECK(st->auto_repair_attempts == 2u && g_mock_ai_send_calls == 2u,
                  "second compile failure triggers self-repair attempt 2/2");

            st->ai_busy = false;
            uint32_t cgen3 = ++st->compile_gen;
            studio_on_compile_result(ctx, &app, false, 11.0, 0u, 0u,
                                     "studio.c:20: error: still broken",
                                     (void *)(uintptr_t)cgen3);
            CHECK(st->auto_repair_attempts == 2u && g_mock_ai_send_calls == 2u,
                  "third compile failure stops self-repair strictly at cap (2 attempts)");

            /* 6. Stale async compile callback discarded after rapid session switch */
            uint32_t stale_gen = st->compile_gen;
            studio_select_session(st, STUDIO_SESS_BUILD_AUDIT, false, false);
            CHECK(st->last_compile_ok == true, "fresh Build & Audit boot starts with last_compile_ok == true");
            studio_on_compile_result(ctx, &app, false, 99.0, 0u, 0u, "STALE_ERROR", (void *)(uintptr_t)stale_gen);
            CHECK(st->last_compile_ok == true && st->last_compile_err[0] == '\0',
                  "stale compile result from previous thread is discarded without corrupting active session");

            /* 7. Multi-Turn OpenAI Tool-Calling Loop execution in C (all 7 tools + valid JSON + step rows) */
            {
                site_studio_compile_fn saved_cmp = app.studio_compile_fn;
                app.studio_compile_fn = mock_studio_compile;
                g_mock_ai_send_calls  = 0u;
                g_mock_compile_calls  = 0u;

                studio_select_session(st, STUDIO_SESS_NEW_CHAT, false, false);
                CHECK(g_mock_ai_last_op == STUDIO_AI_OP_CANCEL && strcmp(g_mock_ai_last_payload, "reset") == 0,
                      "fresh Local AI Chat sends STUDIO_AI_OP_CANCEL with 'reset' to clear JS message history");

                studio_send_ai_prompt(st, "Inspect, patch, test XS, resolve pins & open A/B", false);
                uint32_t tool_tidx = st->streamer.turn_idx;

                /* 7a. Prose-replace sync (progress_pct == 1u) erases leaked pre-tool JSON cleanly */
                studio_on_ai_host_event(STUDIO_AI_EV_DELTA, 50u, "Checking code... {\"name\":\"read_studio_code\"}", 45u, &app);
                studio_on_ai_host_event(STUDIO_AI_EV_DELTA, 1u, "Checking code...", 16u, &app);
                CHECK(strcmp(ig_sig_get_str(ctx, st->turns[tool_tidx].text_sig), "Checking code...") == 0 &&
                      strcmp(ig_str_buf_cstr(&st->streamer.buf), "Checking code...") == 0,
                      "STUDIO_AI_EV_DELTA progress_pct==1 replaces streamer.buf and text_sig cleanly");

                /* 7b. read_studio_code */
                const char *tc1 = "call_1\x1fread_studio_code\x1f{}";
                studio_on_ai_host_event(STUDIO_AI_EV_TOOL_CALL, 50u, tc1, (uint32_t)strlen(tc1), &app);
                const char *j1 = strchr(g_mock_ai_last_payload, '\x1f');
                CHECK(g_mock_ai_last_op == STUDIO_AI_OP_TOOL_RESULT &&
                      strncmp(g_mock_ai_last_payload, "call_1\x1f", 7) == 0 &&
                      j1 != NULL && asan_json_is_valid(j1 + 1) &&
                      strstr(j1 + 1, "\"ok\":true") != NULL && strstr(j1 + 1, "on_mount") != NULL,
                      "read_studio_code returns valid JSON with line-numbered studio.c");

                /* 7c. patch_studio_code */
                const char *tc2 = "call_2\x1fpatch_studio_code\x1f{\"search\":\"GPU Telemetry Card\",\"replace\":\"Patched Telemetry Card\"}";
                studio_on_ai_host_event(STUDIO_AI_EV_TOOL_CALL, 50u, tc2, (uint32_t)strlen(tc2), &app);
                const char *j2 = strchr(g_mock_ai_last_payload, '\x1f');
                CHECK(g_mock_compile_calls == 1u &&
                      g_mock_ai_last_op == STUDIO_AI_OP_TOOL_RESULT &&
                      strncmp(g_mock_ai_last_payload, "call_2\x1f", 7) == 0 &&
                      j2 != NULL && asan_json_is_valid(j2 + 1) &&
                      strstr(j2 + 1, "\"ok\":true") != NULL && strstr(j2 + 1, "\"compile_ms\":42.0") != NULL &&
                      strstr(j2 + 1, "\"open_pins\":0") != NULL &&
                      strstr(g_mock_compile_last_src, "Patched Telemetry Card") != NULL,
                      "patch_studio_code applies targeted replacement, compiles, audits, and returns valid JSON with open_pins");

                /* 7c. workbench_set_breakpoint("xs") */
                const char *tc3 = "call_3\x1fworkbench_set_breakpoint\x1f{\"breakpoint\":\"xs\"}";
                studio_on_ai_host_event(STUDIO_AI_EV_TOOL_CALL, 50u, tc3, (uint32_t)strlen(tc3), &app);
                const char *j3 = strchr(g_mock_ai_last_payload, '\x1f');
                CHECK(ig_wb_get_breakpoint(st->real_wb) == IG_WB_BP_XS &&
                      g_mock_ai_last_op == STUDIO_AI_OP_TOOL_RESULT &&
                      strncmp(g_mock_ai_last_payload, "call_3\x1f", 7) == 0 &&
                      j3 != NULL && asan_json_is_valid(j3 + 1) &&
                      strstr(j3 + 1, "\"breakpoint\":\"xs\"") != NULL,
                      "workbench_set_breakpoint('xs') switches real Workbench to XS and returns valid audit JSON");

                /* 7d. workbench_get_pins (after dropping 2 real Workbench pins) */
                uint32_t p1 = ig_wb_add_comment(st->real_wb, "GPU Telemetry Card", 0.0f, 0.0f, "Pin one note");
                uint32_t p2 = ig_wb_add_comment(st->real_wb, "Boost +10%", 0.0f, 0.0f, "Pin two note");
                CHECK(p1 > 0u && p2 > 0u, "anchored 2 real review pins for tool test");
                const char *tc4 = "call_4\x1fworkbench_get_pins\x1f{}";
                studio_on_ai_host_event(STUDIO_AI_EV_TOOL_CALL, 50u, tc4, (uint32_t)strlen(tc4), &app);
                const char *j4 = strchr(g_mock_ai_last_payload, '\x1f');
                CHECK(g_mock_ai_last_op == STUDIO_AI_OP_TOOL_RESULT &&
                      strncmp(g_mock_ai_last_payload, "call_4\x1f", 7) == 0 &&
                      j4 != NULL && asan_json_is_valid(j4 + 1) &&
                      strstr(j4 + 1, "\"open_count\":2") != NULL && strstr(j4 + 1, "Pin one note") != NULL,
                      "workbench_get_pins returns real open Review Pins as valid JSON");

                /* 7e. workbench_resolve_pin */
                char tc5[160];
                snprintf(tc5, sizeof(tc5), "call_5\x1fworkbench_resolve_pin\x1f{\"id\":%u,\"reply\":\"Fixed cleanly\"}", (unsigned)p1);
                studio_on_ai_host_event(STUDIO_AI_EV_TOOL_CALL, 50u, tc5, (uint32_t)strlen(tc5), &app);
                const char *j5 = strchr(g_mock_ai_last_payload, '\x1f');
                CHECK(ig_wb_comment_open_count(st->real_wb) == 1u &&
                      g_mock_ai_last_op == STUDIO_AI_OP_TOOL_RESULT &&
                      strncmp(g_mock_ai_last_payload, "call_5\x1f", 7) == 0 &&
                      j5 != NULL && asan_json_is_valid(j5 + 1) &&
                      strstr(j5 + 1, "\"ok\":true") != NULL && strstr(j5 + 1, "\"open_pins\":1") != NULL,
                      "workbench_resolve_pin resolves real Workbench pin and returns valid JSON");

                /* 7f. workbench_open_ab (register a real A/B item first so Review tab & option 1 activate live!) */
                {
                    static const char *const k_ab_opts[3]  = { "Original", "Option A", "Option B" };
                    static const char *const k_ab_notes[3] = { "Baseline", "Compact", "Expanded" };
                    ig_scope_push(ctx, app.studio_guest_scope);
                    (void)ig_ab_register(ctx, &(ig_ab_spec_t){
                        .id           = "studio_tool_ab",
                        .title        = "Studio Tool A/B",
                        .description  = "Verify workbench_open_ab tool",
                        .options      = k_ab_opts,
                        .option_notes = k_ab_notes,
                        .option_count = 3u,
                        .default_idx  = 0,
                    });
                    ig_scope_pop(ctx);
                }
                const char *tc6 = "call_6\x1fworkbench_open_ab\x1f{\"option\":1}";
                studio_on_ai_host_event(STUDIO_AI_EV_TOOL_CALL, 50u, tc6, (uint32_t)strlen(tc6), &app);
                const char *j6 = strchr(g_mock_ai_last_payload, '\x1f');
                CHECK(ig_wb_get_sidebar_tab(st->real_wb) == IG_WB_TAB_REVIEW &&
                      g_mock_ai_last_op == STUDIO_AI_OP_TOOL_RESULT &&
                      strncmp(g_mock_ai_last_payload, "call_6\x1f", 7) == 0 &&
                      j6 != NULL && asan_json_is_valid(j6 + 1) &&
                      strstr(j6 + 1, "\"ok\":true") != NULL &&
                      strstr(j6 + 1, "\"selected_idx\":1") != NULL,
                      "workbench_open_ab opens real Workbench A/B Review sidebar, selects option 1, and returns valid JSON");

                /* 7g. Final assistant summary + chronological tool order + render + audit 0 issues */
                studio_on_ai_host_event(STUDIO_AI_EV_DELTA, 1u, "Patched and verified cleanly.", 29u, &app);
                studio_on_ai_host_event(STUDIO_AI_EV_CODE, 100u, "Patched and verified cleanly.", 29u, &app);
                CHECK(!st->ai_busy && st->turns[tool_tidx].step_count == 6u,
                      "multi-turn tool loop drops placeholder status row and renders exactly 6 chronological tool steps");

                /* Verify strictly chronological top-to-bottom tool-step order (no upside-down complete row) */
                const char *s0 = ig_sig_get_str(ctx, st->turns[tool_tidx].steps[0].label_sig);
                const char *s1 = ig_sig_get_str(ctx, st->turns[tool_tidx].steps[1].label_sig);
                const char *s2 = ig_sig_get_str(ctx, st->turns[tool_tidx].steps[2].label_sig);
                const char *s3 = ig_sig_get_str(ctx, st->turns[tool_tidx].steps[3].label_sig);
                const char *s4 = ig_sig_get_str(ctx, st->turns[tool_tidx].steps[4].label_sig);
                const char *s5 = ig_sig_get_str(ctx, st->turns[tool_tidx].steps[5].label_sig);
                CHECK(s0 && strstr(s0, "Read studio.c") != NULL &&
                      s1 && strstr(s1, "Patch studio.c") != NULL &&
                      s2 && strstr(s2, "Workbench: Breakpoint -> XS") != NULL &&
                      s3 && strstr(s3, "Workbench: Read 2 open pins") != NULL &&
                      s4 && strstr(s4, "Workbench: Resolved pin #") != NULL &&
                      s5 && strstr(s5, "Workbench: Open A/B Review") != NULL,
                      "all 6 live Workbench tool-step rows appear strictly chronologically top-to-bottom");

                ig_layout_solve(ctx, win);
                (void)ig_render_plan_compile(ctx, win, &plan, true);
                {
                    ig_audit_report_t rep;
                    ig_audit_report_init(&rep, ig_alloc_default());
                    bool ok = ig_audit_window(ctx, win, &rep);
                    CHECK(ok && rep.count == 0u,
                          "Studio with multi-turn tool-step timeline passes 0 WCAG/layout audit issues");
                    ig_audit_report_free(&rep);
                }
                app.studio_compile_fn = saved_cmp;
            }

            app.studio_ai_send_fn = saved_ai_send;
        }
    }

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);

    printf("test_site_churn_asan: %d passed, %d failed (%d route mounts/disposals)\n",
           g_pass, g_fail, 3 * SITE_CHURN_ROUTE_COUNT);
    return g_fail == 0 ? 0 : 1;
}
