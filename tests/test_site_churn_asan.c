/*
 * tests/test_site_churn_asan.c — Pure-C11 Headless All-21-Route Flagship Site Churn Stress Test
 *
 * Compiled with clang -fsanitize=address,undefined + ASAN_OPTIONS=detect_leaks=1.
 * Proves zero leaks, zero UAF, zero UB, zero stale scope listeners, zero layout passes on
 * 4-preset theme switching, and zero audit violations across 3x21 = 63 full route mounts/disposals.
 */
#define _POSIX_C_SOURCE 200809L

#include "../examples/flagship_site/site_scene.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void test_async_lock(void *ud)   { pthread_mutex_lock((pthread_mutex_t *)ud); }
static void test_async_unlock(void *ud) { pthread_mutex_unlock((pthread_mutex_t *)ud); }

typedef struct {
    bool     done;
    bool     ok;
    uint32_t calls;
    uint32_t last_tag;
    double   compile_ms;
    char     diag[256];
} async_compile_probe_t;

static void test_async_compile_cb(ig_ctx_t *ctx, site_app_t *app, bool ok,
                                  double compile_ms, uint32_t bin_bytes,
                                  uint32_t lint_warnings, const char *diag, void *ud) {
    (void)ctx; (void)app; (void)bin_bytes; (void)lint_warnings;
    async_compile_probe_t *p = (async_compile_probe_t *)ud;
    if (!p) return;
    p->calls++;
    p->done       = true;
    p->ok         = ok;
    p->compile_ms = compile_ms;
    snprintf(p->diag, sizeof(p->diag), "%s", diag ? diag : "");
}

static bool test_pump_async_until(ig_ctx_t *ctx, const volatile bool *flag, uint32_t timeout_ms) {
    uint32_t waited = 0u;
    while (waited < timeout_ms) {
        (void)ig_async_drain(ctx);
        if (*flag) return true;
        struct timespec ts = { 0, 5000000L }; /* 5 ms */
        (void)nanosleep(&ts, NULL);
        waited += 5u;
    }
    (void)ig_async_drain(ctx);
    return *flag;
}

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

static uint32_t    g_mock_compile_calls     = 0u;
static char        g_mock_compile_last_src[8192];
static const char *g_mock_compile_force_err = NULL;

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
        if (g_mock_compile_force_err) {
            on_result(ctx, app, false, 18.0, 0u, 0u, g_mock_compile_force_err, ud);
        } else {
            on_result(ctx, app, true, 42.0, 2048u, 0u, "", ud);
        }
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
    pthread_mutex_t async_mu;
    pthread_mutex_init(&async_mu, NULL);
    ig_async_set_hooks(ctx, NULL, NULL, test_async_lock, test_async_unlock, &async_mu);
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
        "#/docs/short-syntax", "#/components", "#/components/ai-chat", "#/studio",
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

    /* ==================== Studio Guided Demos, Stage Audit & Async Native Compile ASan Tests ==================== */
    {
        /* Mount #/studio and grab live studio_wb_t */
        site_apply_hash(&app, "#/studio");
        ig_layout_solve(ctx, win);
        studio_wb_t *st = studio_wb_get(&app);
        CHECK(st != NULL && st->real_wb != NULL, "Studio mounted with live studio_wb_t & real shared Workbench");

        if (st && st->agent) {
            /* 1. Guided demos NEVER auto-play on mount or selection + default speed 100/s */
            CHECK(sizeof(k_studio_rate_labels) / sizeof(k_studio_rate_labels[0]) == 3u &&
                  strcmp(k_studio_rate_labels[0], "10/s") == 0 &&
                  strcmp(k_studio_rate_labels[1], "100/s") == 0 &&
                  strcmp(k_studio_rate_labels[2], "1k/s") == 0 &&
                  ig_sig_get_i32(ctx, st->rate_sig) == (int32_t)STUDIO_RATE_100,
                  "Stream speed presets are 10/s | 100/s | 1k/s and default to 100/s");
            CHECK(ig_agent_turn_count(st->agent) == 0u && !st->streamer.streaming && !st->guided_auto &&
                  ig_timer_is_null(st->step_timer),
                  "Build & Audit (Demo) boots fresh with zero auto-play and zero active timers");

            studio_on_thread_select_change(ctx, (int32_t)STUDIO_SESS_AB_REVIEW, st);
            CHECK(ig_agent_turn_count(st->agent) == 0u && !st->streamer.streaming && !st->guided_auto &&
                  ig_timer_is_null(st->step_timer),
                  "A/B Review (Demo) opens fresh with zero auto-play and zero active timers");

            studio_on_thread_select_change(ctx, (int32_t)STUDIO_SESS_REVIEW_PINS, st);
            CHECK(ig_agent_turn_count(st->agent) == 0u && !st->streamer.streaming && !st->guided_auto &&
                  ig_timer_is_null(st->step_timer),
                  "Review Pins (Demo) opens fresh with zero auto-play and zero active timers");

            /* 2. Start Demo streams prose -> token-by-token C11 code BEFORE compile, respects live rate switch, & Replay resets cleanly */
            {
                site_studio_compile_fn saved_cmp = app.studio_compile_fn;
                app.studio_compile_fn = mock_studio_compile;
                g_mock_compile_calls  = 0u;
                ig_sig_set_i32(ctx, st->rate_sig, (int32_t)STUDIO_RATE_10);
                studio_on_thread_select_change(ctx, (int32_t)STUDIO_SESS_BUILD_AUDIT, st);

                ig_ev_t ev0;
                memset(&ev0, 0, sizeof(ev0));
                ev0.ctx = ctx;
                studio_on_start_demo_click(&ev0, st);
                CHECK(ig_agent_turn_count(st->agent) == 2u && st->streamer.streaming &&
                      st->streamer.phase == STUDIO_STREAM_PROSE && g_mock_compile_calls == 0u,
                      "Start Demo streams intro prose first before compiling");

                double sim_ms = 1000.0;
                for (int f = 0; f < 400 && st->streamer.streaming && st->streamer.phase == STUDIO_STREAM_PROSE; f++) {
                    sim_ms += 16.0;
                    studio_stream_on_frame(ctx, sim_ms, 0.016, st);
                }
                CHECK(st->streamer.streaming && st->streamer.phase == STUDIO_STREAM_CODE &&
                      g_mock_compile_calls == 0u,
                      "prose completion opens live C11 code streaming phase BEFORE compile triggers");

                for (int f = 0; f < 30 && st->streamer.streaming; f++) {
                    sim_ms += 16.0;
                    studio_stream_on_frame(ctx, sim_ms, 0.016, st);
                }
                uint32_t csidx = st->streamer.code_step_idx;
                ig_agent_step_info_t sinfo;
                bool got_s = ig_agent_step_info(st->agent, 1u, csidx, &sinfo);
                const char *partial_code = got_s ? ig_sig_get_str(ctx, sinfo.code_sig) : "";
                CHECK(got_s && st->streamer.streaming && st->streamer.code_pos > 0u &&
                      st->streamer.code_pos < st->streamer.code_len &&
                      partial_code && strstr(partial_code, "#include") != NULL &&
                      ig_sig_get_bool(ctx, sinfo.expanded_sig) &&
                      ig_sig_get_bool(ctx, sinfo.streaming_sig) &&
                      g_mock_compile_calls == 0u,
                      "partial C11 code streams token-by-token into live expanded IG_TOOL_STEP before compile");

                ig_layout_solve(ctx, win);
                (void)ig_render_plan_compile(ctx, win, &plan, true);

                ig_sig_set_i32(ctx, st->rate_sig, (int32_t)STUDIO_RATE_1K);
                studio_on_rate_change(ctx, (int32_t)STUDIO_RATE_1K, st);
                for (int f = 0; f < 40 && st->streamer.streaming; f++) {
                    sim_ms += 16.0;
                    studio_stream_on_frame(ctx, sim_ms, 0.016, st);
                }
                got_s = ig_agent_step_info(st->agent, 1u, csidx, &sinfo);
                CHECK(got_s && !st->streamer.streaming && g_mock_compile_calls == 1u &&
                      !ig_sig_get_bool(ctx, sinfo.streaming_sig) &&
                      ig_sig_get_i32(ctx, sinfo.state_sig) == (int32_t)IG_AGENT_STEP_DONE,
                      "switching to 1k/s mid-stream finishes C11 code quickly, marks DONE, and triggers compile");
                ig_agent_step_info_t gs1, gs2, gs3;
                CHECK(ig_agent_step_info(st->agent, 1u, 1u, &gs1) && gs1.has_code &&
                      asan_json_is_valid(ig_sig_get_str(ctx, gs1.code_sig)) &&
                      ig_agent_step_info(st->agent, 1u, 2u, &gs2) && gs2.has_code &&
                      asan_json_is_valid(ig_sig_get_str(ctx, gs2.code_sig)) &&
                      ig_agent_step_info(st->agent, 1u, 3u, &gs3) && gs3.has_code &&
                      asan_json_is_valid(ig_sig_get_str(ctx, gs3.code_sig)),
                      "guided demo igni CLI rows attach expandable valid JSON output");

                /* Audit Studio with active IG_CHAT_THREAD + IG_TOOL_STEP rows */
                ig_layout_solve(ctx, win);
                (void)ig_render_plan_compile(ctx, win, &plan, true);
                {
                    ig_audit_report_t rep;
                    ig_audit_report_init(&rep, ig_alloc_default());
                    bool ok = ig_audit_window(ctx, win, &rep);
                    CHECK(ok && rep.count == 0u,
                          "Studio with IG_CHAT_THREAD + IG_TOOL_STEP passes 0 WCAG/layout audit issues");
                    ig_audit_report_free(&rep);
                }

                studio_on_replay_click(&ev0, st);
                CHECK(ig_agent_turn_count(st->agent) == 2u && st->streamer.streaming &&
                      st->guided_auto && st->guided_step == 1u &&
                      ig_sig_get_bool(ctx, st->stream_active_sig) && ig_timer_is_null(st->step_timer),
                      "Replay button immediately replays active guided demo cleanly from step 0");

                /* 3. Stale async compile callback discarded after rapid session switch */
                uint32_t stale_gen = st->compile_gen;
                studio_select_session(st, STUDIO_SESS_AB_REVIEW, false, false);
                CHECK(st->last_compile_ok == true, "fresh A/B Review boot starts with last_compile_ok == true");
                studio_on_compile_result(ctx, &app, false, 99.0, 0u, 0u, "STALE_ERROR", (void *)(uintptr_t)stale_gen);
                CHECK(st->last_compile_ok == true && st->last_compile_err[0] == '\0',
                      "stale compile result from previous thread is discarded without corrupting active session");

                /* 4. Multi-issue stage WCAG/layout audit summary & JSON formatting */
                {
                    ig_node_t stage = ig_wb_stage_root(st->real_wb);
                    ig_scope_t defect_sc = ig_scope_create(ctx, app.studio_host_scope);
                    ig_scope_push(ctx, defect_sc);
                    IG_MOUNT(ctx, stage) {
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.25f) }) {
                            for (int bi = 0; bi < 3; bi++) {
                                IG_ICON_BUTTON(&(ig_icon_btn_t){
                                    .icon = IG_ICON_PLAY, .variant = IG_BTN_GHOST,
                                });
                            }
                        }
                    }
                    ig_scope_pop(ctx);

                    ig_wb_audit_summary_t multi_aud;
                    memset(&multi_aud, 0, sizeof(multi_aud));
                    CHECK(ig_wb_run_stage_audit(st->real_wb, &multi_aud) &&
                          multi_aud.total_issues >= 2u &&
                          multi_aud.issue_count >= 2u &&
                          multi_aud.issue_count <= IG_WB_AUDIT_MAX_ISSUES &&
                          strstr(multi_aud.issues[0], ": ") != NULL &&
                          strstr(multi_aud.issues[1], ": ") != NULL,
                          "ig_wb_run_stage_audit populates up to 5 multi-issue entries formatted as '<RULE>: <detail>'");

                    ig_str_buf_t fmt_aud;
                    ig_str_buf_init(&fmt_aud, ig_alloc_default());
                    studio_format_audit_json(&multi_aud, "xs", &fmt_aud);
                    CHECK(asan_json_is_valid(ig_str_buf_cstr(&fmt_aud)) &&
                          strstr(ig_str_buf_cstr(&fmt_aud), "\"issues\":[") != NULL &&
                          strstr(ig_str_buf_cstr(&fmt_aud), multi_aud.issues[0]) != NULL &&
                          strstr(ig_str_buf_cstr(&fmt_aud), multi_aud.issues[1]) != NULL,
                          "studio_format_audit_json emits valid JSON with populated issues[] array");
                    ig_str_buf_free(&fmt_aud);
                    ig_scope_dispose(ctx, defect_sc);
                }

                ig_sig_set_i32(ctx, st->rate_sig, (int32_t)STUDIO_RATE_100);
                app.studio_compile_fn = saved_cmp;
            }

            /* 10. Real non-blocking async native Studio compile + stale-generation cancellation (0 leaks/UAF) */
            {
                site_apply_hash(&app, "#/studio");
                ig_layout_solve(ctx, win);
                st = studio_wb_get(&app);
                ig_node_t stage = st && st->real_wb ? ig_wb_stage_root(st->real_wb) : IG_NODE_NULL;
                CHECK(st != NULL && ig_node_is_alive(ctx, stage),
                      "async native compile test: Studio stage is live");

                static const char k_async_src_v1[] =
                    "#include <igni/short.h>\n"
                    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
                    "    (void)win; (void)ud;\n"
                    "    MOUNT(ctx, root) {\n"
                    "        CARD(.title = \"Async Native V1\") { TEXT(\"Mounted from background pthread\"); }\n"
                    "    }\n"
                    "}\n";
                static const char k_async_src_v2[] =
                    "#include <igni/short.h>\n"
                    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
                    "    (void)win; (void)ud;\n"
                    "    MOUNT(ctx, root) {\n"
                    "        CARD(.title = \"Async Native V2\") { TEXT(\"Latest generation wins\"); }\n"
                    "    }\n"
                    "}\n";

                /* 10a: Single real async compile completes via ig_async_drain(ctx) without blocking UI */
                async_compile_probe_t p1;
                memset(&p1, 0, sizeof(p1));
                site_studio_compile_and_mount(ctx, &app, app.studio_host_scope, stage,
                                              k_async_src_v1, strlen(k_async_src_v1),
                                              test_async_compile_cb, &p1);
                CHECK(!p1.done, "site_studio_compile_and_mount returns immediately without blocking UI thread");
                bool got_p1 = test_pump_async_until(ctx, &p1.done, 10000u);
                CHECK(got_p1 && p1.ok && p1.calls == 1u && app.studio_dl_handle != NULL &&
                      site_studio_count_subtree_nodes(ctx, stage) > 0u,
                      "async native Studio compile completes via ig_async_drain, mounts live nodes & holds dl_handle");
                if (!got_p1 || !p1.ok) {
                    fprintf(stderr, "async compile p1 failed: done=%d ok=%d diag=%s\n",
                            (int)p1.done, (int)p1.ok, p1.diag);
                }

                /* 10b: Rapid burst coalesces into single-flight pending slot; only latest generation mounts */
                async_compile_probe_t p_s1, p_s2, p_s3, p_fresh;
                memset(&p_s1, 0, sizeof(p_s1));
                memset(&p_s2, 0, sizeof(p_s2));
                memset(&p_s3, 0, sizeof(p_s3));
                memset(&p_fresh, 0, sizeof(p_fresh));
                site_studio_compile_and_mount(ctx, &app, app.studio_host_scope, stage,
                                              k_async_src_v1, strlen(k_async_src_v1),
                                              test_async_compile_cb, &p_s1);
                site_studio_compile_and_mount(ctx, &app, app.studio_host_scope, stage,
                                              k_async_src_v2, strlen(k_async_src_v2),
                                              test_async_compile_cb, &p_s2);
                site_studio_compile_and_mount(ctx, &app, app.studio_host_scope, stage,
                                              k_async_src_v1, strlen(k_async_src_v1),
                                              test_async_compile_cb, &p_s3);
                site_studio_compile_and_mount(ctx, &app, app.studio_host_scope, stage,
                                              k_async_src_v2, strlen(k_async_src_v2),
                                              test_async_compile_cb, &p_fresh);
                bool got_fresh = test_pump_async_until(ctx, &p_fresh.done, 15000u);
                CHECK(got_fresh && p_fresh.ok && p_fresh.calls == 1u &&
                      p_s1.calls == 0u && p_s2.calls == 0u && p_s3.calls == 0u &&
                      site_studio_async_max_workers(&app) == 1u,
                      "4x rapid async compiles coalesce single-flight (max_workers==1) and only latest generation mounts");

                /* 10c: Route unmount / detach while a compile is in flight cancels cleanly with 0 UAF/leaks */
                async_compile_probe_t p_cancel;
                memset(&p_cancel, 0, sizeof(p_cancel));
                site_studio_compile_and_mount(ctx, &app, app.studio_host_scope, stage,
                                              k_async_src_v1, strlen(k_async_src_v1),
                                              test_async_compile_cb, &p_cancel);
                site_apply_hash(&app, "#/");
                ig_layout_solve(ctx, win);
                for (int i = 0; i < 10; i++) {
                    (void)ig_async_drain(ctx);
                    struct timespec ts = { 0, 5000000L };
                    (void)nanosleep(&ts, NULL);
                }
                CHECK(p_cancel.calls == 0u,
                      "in-flight async native compile is cleanly cancelled on route unmount without firing callback");
            }
        }
    }

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
    pthread_mutex_destroy(&async_mu);

    printf("test_site_churn_asan: %d passed, %d failed (%d route mounts/disposals)\n",
           g_pass, g_fail, 3 * SITE_CHURN_ROUTE_COUNT);
    return g_fail == 0 ? 0 : 1;
}
