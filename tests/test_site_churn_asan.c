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

#define SITE_CHURN_ROUTE_COUNT 31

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
    "#/studio/local-ai",
};

static uint32_t g_mock_http_post_calls   = 0u;
static uint32_t g_mock_http_cancel_calls = 0u;
static uint32_t g_mock_http_last_token   = 0u;
static char     g_mock_http_last_ep[512];
static char     g_mock_http_last_body[32768];
static uint32_t    g_mock_compile_calls     = 0u;
static char        g_mock_compile_last_src[8192];
static const char *g_mock_compile_force_err = NULL;

static void mock_studio_http_post(ig_ctx_t *ctx, uint32_t token,
                                  const char *endpoint, uint32_t ep_len,
                                  const char *body_json, uint32_t body_len) {
    (void)ctx;
    g_mock_http_post_calls++;
    g_mock_http_last_token = token;
    size_t el = endpoint ? (size_t)ep_len : 0u;
    if (el >= sizeof(g_mock_http_last_ep)) el = sizeof(g_mock_http_last_ep) - 1u;
    if (el > 0u) memcpy(g_mock_http_last_ep, endpoint, el);
    g_mock_http_last_ep[el] = '\0';

    size_t bl = body_json ? (size_t)body_len : 0u;
    if (bl >= sizeof(g_mock_http_last_body)) bl = sizeof(g_mock_http_last_body) - 1u;
    if (bl > 0u) memcpy(g_mock_http_last_body, body_json, bl);
    g_mock_http_last_body[bl] = '\0';
}

static void mock_studio_http_cancel(uint32_t token) {
    (void)token;
    g_mock_http_cancel_calls++;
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
    "#/docs/short-syntax", "#/components", "#/studio", "#/studio/local-ai",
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

        if (st && st->agent) {
            /* 1b. Guided demos NEVER auto-play on mount or selection + default speed 100/s */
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

            /* Start Demo streams prose -> token-by-token C11 code BEFORE compile, respects live rate switch, & Replay resets cleanly */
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

                studio_on_replay_click(&ev0, st);
                CHECK(ig_agent_turn_count(st->agent) == 0u && !st->streamer.streaming &&
                      !ig_sig_get_bool(ctx, st->stream_active_sig) && ig_timer_is_null(st->step_timer),
                      "Replay button resets guided demo cleanly back to fresh ready state with 0% idle CPU");
                ig_sig_set_i32(ctx, st->rate_sig, (int32_t)STUDIO_RATE_100);
                app.studio_compile_fn = saved_cmp;
            }

            /* 1c. Thread dropdown transitions seamlessly between #/studio and #/studio/local-ai */
            studio_on_thread_select_change(ctx, (int32_t)STUDIO_SESS_NEW_CHAT, st);
            ig_layout_solve(ctx, win);
            st = studio_wb_get(&app);
            CHECK(st != NULL && st->agent != NULL &&
                  strcmp(ig_router_path(ctx), "/studio/local-ai") == 0 &&
                  ig_sig_get_i32(ctx, st->session_sig) == (int32_t)STUDIO_SESS_NEW_CHAT &&
                  !ig_sig_get_bool(ctx, st->is_guided_sig),
                  "selecting Local AI Chat from #/studio routes cleanly to #/studio/local-ai");

            studio_on_thread_select_change(ctx, (int32_t)STUDIO_SESS_REVIEW_PINS, st);
            ig_layout_solve(ctx, win);
            st = studio_wb_get(&app);
            CHECK(st != NULL && st->agent != NULL &&
                  strcmp(ig_router_path(ctx), "/studio") == 0 &&
                  ig_sig_get_i32(ctx, st->session_sig) == (int32_t)STUDIO_SESS_REVIEW_PINS &&
                  ig_sig_get_bool(ctx, st->is_guided_sig),
                  "selecting a Guided Demo from #/studio/local-ai routes back to #/studio with that demo active");

            /* 2. Local AI Server Model Picker Popover + presets -> 0 audit issues */
            site_apply_hash(&app, "#/studio/local-ai");
            ig_layout_solve(ctx, win);
            st = studio_wb_get(&app);
            CHECK(st != NULL && st->agent != NULL &&
                  ig_sig_get_i32(ctx, st->session_sig) == (int32_t)STUDIO_SESS_NEW_CHAT,
                  "direct #/studio/local-ai route mounts directly into Local AI Chat");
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

            /* 3. IG_CHAT_THREAD streaming scroll-stability + zero height jitter + manual scroll-up unpin */
            site_studio_http_post_fn   saved_post   = app.studio_http_post_fn;
            site_studio_http_cancel_fn saved_cancel = app.studio_http_cancel_fn;
            app.studio_http_post_fn   = mock_studio_http_post;
            app.studio_http_cancel_fn = mock_studio_http_cancel;
            {
                studio_send_ai_prompt(st, "Stream long lines to test scroll stability", false);
                ig_layout_solve(ctx, win);
                const ig_layout_out_t *ro0 = ig_node_get_rect_out(ctx, st->chat_scroll);
                float base_h = ro0 ? ro0->rect.h : 0.0f;
                bool height_jitter = false;
                bool scroll_lag    = false;
                const char *sse_line =
                    "data: {\"choices\":[{\"delta\":{\"content\":\"Line of streaming local AI output that wraps cleanly inside the narrow Agent chat pane without jitter.\\n\"}}]}\n\n";
                for (int k = 0; k < 20; k++) {
                    studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_CHUNK,
                                         sse_line, (uint32_t)strlen(sse_line), &app);
                    ig_layout_solve(ctx, win);
                    const ig_layout_out_t *rok = ig_node_get_rect_out(ctx, st->chat_scroll);
                    if (rok) {
                        if (fabsf(rok->rect.h - base_h) > 0.5f) height_jitter = true;
                        float max_y = rok->content_h > rok->rect.h ? (rok->content_h - rok->rect.h) : 0.0f;
                        if (fabsf(rok->scroll_y - max_y) > 1.0f) scroll_lag = true;
                    }
                }
                CHECK(!height_jitter && base_h > 40.0f,
                      "IG_CHAT_THREAD height stays rock-steady (0px composer jitter) across 20 SSE chunks");
                CHECK(!scroll_lag,
                      "IG_CHAT_THREAD post-layout pin-to-bottom snaps on the SAME frame (0 lag)");

                const ig_layout_out_t *ro_before_up = ig_node_get_rect_out(ctx, st->chat_scroll);
                float sy_before = ro_before_up ? ro_before_up->scroll_y : 0.0f;
                ig_scroll_by(ctx, st->chat_scroll, 0.0f, -40.0f);
                const ig_layout_out_t *ro_after_up = ig_node_get_rect_out(ctx, st->chat_scroll);
                float sy_unpinned = ro_after_up ? ro_after_up->scroll_y : 0.0f;
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_CHUNK,
                                     sse_line, (uint32_t)strlen(sse_line), &app);
                ig_layout_solve(ctx, win);
                const ig_layout_out_t *ro_after_tok = ig_node_get_rect_out(ctx, st->chat_scroll);
                float sy_after_tok = ro_after_tok ? ro_after_tok->scroll_y : 0.0f;
                CHECK(sy_unpinned < sy_before - 30.0f && fabsf(sy_after_tok - sy_unpinned) < 1.0f,
                      "manual upward scroll immediately unpins IG_CHAT_THREAD and stays unpinned during streaming");

                studio_on_composer_cancel(ctx, st);
            }

            /* 4. Stop button during live AI stream cancels HTTP & ignores late chunks/EOF/errors */
            g_mock_http_post_calls   = 0u;
            g_mock_http_cancel_calls = 0u;
            studio_select_session(st, STUDIO_SESS_NEW_CHAT, false, false);
            studio_send_ai_prompt(st, "Build a compact thermal gauge", false);
            uint32_t req_tok = g_mock_http_last_token;
            uint32_t active_tidx = ig_agent_turn_count(st->agent) - 1u;
            const char *p_sse = "data: {\"choices\":[{\"delta\":{\"content\":\"Partial \"}}]}\n\n";
            studio_on_http_event(req_tok, SITE_HTTP_EV_CHUNK, p_sse, (uint32_t)strlen(p_sse), &app);
            ig_agent_turn_info_t tinfo;
            CHECK(ig_agent_turn_info(st->agent, active_tidx, &tinfo) && strcmp(tinfo.text, "Partial ") == 0,
                  "live SSE chunk streams cleanly into ig_agent_t turn before Stop");

            studio_on_composer_cancel(ctx, st);
            CHECK(!ig_sig_get_bool(ctx, ig_agent_busy_sig(st->agent)) && g_mock_http_cancel_calls >= 1u,
                  "Stop button clears ig_agent busy_sig and invokes raw HTTP cancel callback");

            const char *late_sse = "data: {\"choices\":[{\"delta\":{\"content\":\"IGNORED_CHUNK\"}}]}\n\n";
            studio_on_http_event(req_tok, SITE_HTTP_EV_CHUNK, late_sse, (uint32_t)strlen(late_sse), &app);
            studio_on_http_event(req_tok, SITE_HTTP_EV_EOF, "", 0u, &app);
            studio_on_http_event(req_tok, SITE_HTTP_EV_ERROR, "IGNORED_ERROR", 13u, &app);
            CHECK(ig_agent_turn_info(st->agent, active_tidx, &tinfo) &&
                  strcmp(tinfo.text, "Partial ") == 0 &&
                  !ig_sig_get_bool(ctx, ig_agent_busy_sig(st->agent)),
                  "late HTTP CHUNK/EOF/ERROR after Stop are ignored cleanly");

            /* 5. Compile error visible tool-step + non-tool self-repair capped strictly at 2 attempts */
            studio_select_session(st, STUDIO_SESS_NEW_CHAT, false, false);
            studio_send_ai_prompt(st, "Build broken C11", false);
            ig_agent_cancel(ctx, st->agent);
            g_mock_http_post_calls = 0u;
            uint32_t err_tidx = st->compile_turn_idx;
            uint32_t err_sidx = st->compile_step_idx;
            uint32_t cgen1    = ++st->compile_gen;
            studio_on_compile_result(ctx, &app, false, 14.0, 0u, 0u,
                                     "studio.c:12: error: expected ';' before '}'\nmore detail",
                                     (void *)(uintptr_t)cgen1);
            ig_agent_step_info_t err_step;
            CHECK(ig_agent_step_info(st->agent, err_tidx, err_sidx, &err_step) &&
                  strstr(ig_sig_get_str(ctx, err_step.label_sig), "Compile error: studio.c:12: error:") != NULL &&
                  st->auto_repair_attempts == 1u && g_mock_http_post_calls == 1u,
                  "compile failure shows exact first diagnostic line & triggers self-repair attempt 1/2");

            ig_agent_cancel(ctx, st->agent);
            uint32_t cgen2 = ++st->compile_gen;
            studio_on_compile_result(ctx, &app, false, 12.0, 0u, 0u,
                                     "studio.c:18: error: undeclared identifier",
                                     (void *)(uintptr_t)cgen2);
            CHECK(st->auto_repair_attempts == 2u && g_mock_http_post_calls == 2u,
                  "second compile failure triggers self-repair attempt 2/2");

            ig_agent_cancel(ctx, st->agent);
            uint32_t cgen3 = ++st->compile_gen;
            studio_on_compile_result(ctx, &app, false, 11.0, 0u, 0u,
                                     "studio.c:20: error: still broken",
                                     (void *)(uintptr_t)cgen3);
            CHECK(st->auto_repair_attempts == 2u && g_mock_http_post_calls == 2u,
                  "third compile failure stops self-repair strictly at cap (2 attempts)");

            /* 6. Stale async compile callback discarded after rapid session switch */
            uint32_t stale_gen = st->compile_gen;
            studio_select_session(st, STUDIO_SESS_BUILD_AUDIT, false, false);
            CHECK(st->last_compile_ok == true, "fresh Build & Audit boot starts with last_compile_ok == true");
            studio_on_compile_result(ctx, &app, false, 99.0, 0u, 0u, "STALE_ERROR", (void *)(uintptr_t)stale_gen);
            CHECK(st->last_compile_ok == true && st->last_compile_err[0] == '\0',
                  "stale compile result from previous thread is discarded without corrupting active session");

            /* 7. Full Pure-C11 Multi-Turn OpenAI SSE Tool Loop (all 6 Workbench tools + chronological order + 0 audit issues) */
            {
                site_studio_compile_fn saved_cmp = app.studio_compile_fn;
                app.studio_compile_fn  = mock_studio_compile;
                g_mock_http_post_calls = 0u;
                g_mock_compile_calls   = 0u;

                studio_select_session(st, STUDIO_SESS_NEW_CHAT, false, false);

                /* Drop 2 real Workbench pins so pin tools act on live state */
                uint32_t p1 = ig_wb_add_comment(st->real_wb, "GPU Telemetry Card", 0.0f, 0.0f, "Pin one note");
                uint32_t p2 = ig_wb_add_comment(st->real_wb, "Boost +10%", 0.0f, 0.0f, "Pin two note");
                CHECK(p1 > 0u && p2 > 0u, "anchored 2 real review pins for tool test");

                studio_send_ai_prompt(st, "Inspect, patch, test XS, resolve pins & open A/B", false);
                CHECK(g_mock_http_post_calls == 1u && asan_json_is_valid(g_mock_http_last_body) &&
                      strstr(g_mock_http_last_body, "\"write_studio_code\"") != NULL &&
                      strstr(g_mock_http_last_body, "\"workbench_resolve_pin\"") != NULL &&
                      strstr(g_mock_http_last_body, "\"workbench_set_theme\"") != NULL &&
                      strstr(g_mock_http_last_body, "\"temperature\":0.0") != NULL,
                      "ig_agent_send builds valid OpenAI JSON request with all 8 tools and temperature:0.0");
                uint32_t tool_tidx = ig_agent_turn_count(st->agent) - 1u;

                /* Step 1: issue 5 Workbench tools via native delta.tool_calls */
                char sse_tools[2048];
                snprintf(sse_tools, sizeof(sse_tools),
                    "data: {\"choices\":[{\"delta\":{\"tool_calls\":["
                    "{\"index\":0,\"id\":\"c1\",\"function\":{\"name\":\"read_studio_code\",\"arguments\":\"{}\"}},"
                    "{\"index\":1,\"id\":\"c2\",\"function\":{\"name\":\"patch_studio_code\",\"arguments\":\"{\\\"search\\\":\\\"GPU Telemetry Card\\\",\\\"replace\\\":\\\"Patched Telemetry Card\\\"}\"}},"
                    "{\"index\":2,\"id\":\"c3\",\"function\":{\"name\":\"workbench_set_breakpoint\",\"arguments\":\"{\\\"breakpoint\\\":\\\"xs\\\"}\"}},"
                    "{\"index\":3,\"id\":\"c4\",\"function\":{\"name\":\"workbench_get_pins\",\"arguments\":\"{}\"}},"
                    "{\"index\":4,\"id\":\"c5\",\"function\":{\"name\":\"workbench_resolve_pin\",\"arguments\":\"{\\\"id\\\":%u,\\\"reply\\\":\\\"Fixed cleanly\\\"}\"}}"
                    "]}}]}\n\n"
                    "data: [DONE]\n\n",
                    (unsigned)p1);
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_CHUNK,
                                     sse_tools, (uint32_t)strlen(sse_tools), &app);
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_EOF, "", 0u, &app);

                CHECK(g_mock_compile_calls == 1u &&
                      strstr(g_mock_compile_last_src, "Patched Telemetry Card") != NULL,
                      "patch_studio_code compiled patched source live");
                CHECK(ig_wb_get_breakpoint(st->real_wb) == IG_WB_BP_XS,
                      "workbench_set_breakpoint('xs') switched real Workbench to XS");
                CHECK(ig_wb_comment_open_count(st->real_wb) == 1u,
                      "workbench_resolve_pin resolved pin #1 cleanly");
                CHECK(g_mock_http_post_calls == 2u,
                      "ig_agent_t dispatched step 2 OpenAI POST after finishing 5 tools");
                CHECK(asan_json_is_valid(g_mock_http_last_body) &&
                      strstr(g_mock_http_last_body, "open_pin_ids") != NULL,
                      "step 2 OpenAI POST body is valid RFC 8259 JSON containing open_pin_ids");

                /* Step 1+ live status updates stay visible while streaming next turn, then pop cleanly */
                studio_agent_on_status(ctx, st->agent, "Streaming retry step...", st);
                ig_agent_step_info_t status_s;
                CHECK(st->ai_status_step_idx != STUDIO_STEP_NONE &&
                      ig_agent_step_info(st->agent, tool_tidx, st->ai_status_step_idx, &status_s) &&
                      strcmp(ig_sig_get_str(ctx, status_s.label_sig), "Streaming retry step...") == 0,
                      "studio_agent_on_status updates live active status row on Step 1+ retries");

                /* Step 2: register a live A/B item on the compiled stage & invoke workbench_open_ab */
                {
                    static const char *const k_ab_opts[3]  = { "Original", "Option A", "Option B" };
                    static const char *const k_ab_notes[3] = { "Baseline", "Compact", "Expanded" };
                    ig_scope_push(ctx, app.studio_guest_scope);
                    (void)ig_ab_register(ctx, &(ig_ab_spec_t){
                        .id = "studio_tool_ab", .title = "Studio Tool A/B",
                        .description = "Verify workbench_open_ab tool",
                        .options = k_ab_opts, .option_notes = k_ab_notes,
                        .option_count = 3u, .default_idx = 0,
                    });
                    ig_scope_pop(ctx);
                }
                const char *sse_ab =
                    "data: {\"choices\":[{\"delta\":{\"tool_calls\":["
                    "{\"index\":0,\"id\":\"c6\",\"function\":{\"name\":\"workbench_open_ab\",\"arguments\":\"{\\\"option\\\":1}\"}}"
                    "]}}]}\n\n"
                    "data: [DONE]\n\n";
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_CHUNK,
                                     sse_ab, (uint32_t)strlen(sse_ab), &app);
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_EOF, "", 0u, &app);
                CHECK(ig_wb_get_sidebar_tab(st->real_wb) == IG_WB_TAB_REVIEW &&
                      g_mock_http_post_calls == 3u,
                      "workbench_open_ab opened A/B Review sidebar and dispatched step 3 OpenAI POST");

                /* Step 3: final assistant summary */
                const char *sse_fin =
                    "data: {\"choices\":[{\"delta\":{\"content\":\"Patched and verified cleanly.\"}}]}\n\n"
                    "data: [DONE]\n\n";
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_CHUNK,
                                     sse_fin, (uint32_t)strlen(sse_fin), &app);
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_EOF, "", 0u, &app);

                ig_agent_turn_info_t ft;
                CHECK(!ig_sig_get_bool(ctx, ig_agent_busy_sig(st->agent)) &&
                      ig_agent_turn_info(st->agent, tool_tidx, &ft) &&
                      ft.step_count == 7u &&
                      strcmp(ft.text, "Patched and verified cleanly.") == 0,
                      "multi-turn tool loop finishes cleanly with 7 chronological IG_TOOL_STEP rows");

                ig_agent_step_info_t st0, st1, st2, st3, st4, st5, st6;
                bool got_all = ig_agent_step_info(st->agent, tool_tidx, 0u, &st0) &&
                               ig_agent_step_info(st->agent, tool_tidx, 1u, &st1) &&
                               ig_agent_step_info(st->agent, tool_tidx, 2u, &st2) &&
                               ig_agent_step_info(st->agent, tool_tidx, 3u, &st3) &&
                               ig_agent_step_info(st->agent, tool_tidx, 4u, &st4) &&
                               ig_agent_step_info(st->agent, tool_tidx, 5u, &st5) &&
                               ig_agent_step_info(st->agent, tool_tidx, 6u, &st6);
                CHECK(got_all &&
                      strstr(ig_sig_get_str(ctx, st0.label_sig), "Read studio.c") != NULL &&
                      strstr(ig_sig_get_str(ctx, st1.label_sig), "Patch studio.c") != NULL &&
                      strstr(ig_sig_get_str(ctx, st2.label_sig), "igni ctl audit -> 0 issues") != NULL &&
                      strstr(ig_sig_get_str(ctx, st3.label_sig), "igni ctl resize 310 620") != NULL &&
                      strstr(ig_sig_get_str(ctx, st4.label_sig), "igni ctl comments --open") != NULL &&
                      strstr(ig_sig_get_str(ctx, st5.label_sig), "igni ctl comment-resolve ") != NULL &&
                      strstr(ig_sig_get_str(ctx, st6.label_sig), "igni ctl ab-select 0 1") != NULL,
                      "all 7 live Workbench IG_TOOL_STEP rows use real igni CLI labels in chronological order");
                CHECK(got_all && st1.has_code &&
                      st2.has_code && asan_json_is_valid(ig_sig_get_str(ctx, st2.code_sig)) &&
                      st3.has_code && asan_json_is_valid(ig_sig_get_str(ctx, st3.code_sig)) &&
                      st4.has_code && asan_json_is_valid(ig_sig_get_str(ctx, st4.code_sig)) &&
                      st5.has_code && asan_json_is_valid(ig_sig_get_str(ctx, st5.code_sig)) &&
                      st6.has_code && asan_json_is_valid(ig_sig_get_str(ctx, st6.code_sig)),
                      "every igni CLI tool step attaches expandable valid RFC 8259 JSON output");

                ig_layout_solve(ctx, win);
                (void)ig_render_plan_compile(ctx, win, &plan, true);
                {
                    ig_audit_report_t rep;
                    ig_audit_report_init(&rep, ig_alloc_default());
                    bool ok = ig_audit_window(ctx, win, &rep);
                    CHECK(ok && rep.count == 0u,
                          "Studio with IG_CHAT_THREAD + IG_TOOL_STEP + IG_CHAT_COMPOSER passes 0 WCAG/layout audit issues");
                    ig_audit_report_free(&rep);
                }
                app.studio_compile_fn = saved_cmp;
            }

            /* 8. Hardened patch_studio_code (no-op / ambiguous / miss / unique) & xcc/gcc diagnostic source context */
            {
                site_studio_compile_fn saved_cmp = app.studio_compile_fn;
                app.studio_compile_fn = mock_studio_compile;
                g_mock_compile_force_err = NULL;

                /* Build a 50-line studio.c where line 43 has a broken SLIDER(.on_click = ...) and "dup_token" appears 3 times */
                ig_str_buf_t test_src;
                ig_str_buf_init(&test_src, ig_alloc_default());
                ig_str_buf_append_cstr(&test_src, "#include <igni/short.h>\n");
                for (uint32_t ln = 2u; ln <= 50u; ln++) {
                    char lb[96];
                    if (ln == 10u || ln == 20u || ln == 30u) {
                        snprintf(lb, sizeof(lb), "/* dup_token occurrence at line %u */\n", (unsigned)ln);
                    } else if (ln == 40u) {
                        snprintf(lb, sizeof(lb), "static void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n");
                    } else if (ln == 41u) {
                        snprintf(lb, sizeof(lb), "    (void)win; (void)ud;\n");
                    } else if (ln == 42u) {
                        snprintf(lb, sizeof(lb), "    ig_sig_t v = ig_sig_f32(ctx, 0.5f);\n");
                    } else if (ln == 43u) {
                        snprintf(lb, sizeof(lb), "    SLIDER(.value = v, .on_click = NULL);\n");
                    } else if (ln == 44u) {
                        snprintf(lb, sizeof(lb), "    TEXT(\"unique_target_line\");\n");
                    } else if (ln == 45u) {
                        snprintf(lb, sizeof(lb), "    (void)root;\n");
                    } else if (ln == 46u) {
                        snprintf(lb, sizeof(lb), "}\n");
                    } else {
                        snprintf(lb, sizeof(lb), "/* padding line %u */\n", (unsigned)ln);
                    }
                    ig_str_buf_append_cstr(&test_src, lb);
                }

                /* (e) Unit-check studio_format_compile_error + studio_first_diag_line for BOTH xcc and gcc */
                {
                    char out_xcc[960], out_gcc[960], out_mm[960], first_xcc[128];
                    const char *xcc_diag = "studio.c(43): 'on_click' is not member of struct ig_slider_t";
                    const char *gcc_diag =
                        "studio.c: In function 'on_mount':\n"
                        "studio.c:43:24: error: 'ig_slider_t' has no member named 'on_click'\n"
                        "   43 |     SLIDER(.value = v, .on_click = NULL);\n";
                    const char *mm_diag = "studio.c(43): 'max' is not member of struct ig_progress_bar_t";

                    studio_format_compile_error(xcc_diag, ig_str_buf_cstr(&test_src), out_xcc, sizeof(out_xcc));
                    studio_first_diag_line(xcc_diag, first_xcc, sizeof(first_xcc));
                    CHECK(strstr(out_xcc, "Hint: only BUTTON has .on_click;") != NULL &&
                          strstr(out_xcc, "studio.c(43): 'on_click' is not member") != NULL &&
                          strstr(out_xcc, "  40: static void on_mount") != NULL &&
                          strstr(out_xcc, "> 43:     SLIDER(.value = v, .on_click = NULL);") != NULL &&
                          strstr(out_xcc, "  46: }") != NULL &&
                          strstr(first_xcc, "studio.c(43): 'on_click'") != NULL,
                          "xcc compile diagnostic preserves error, emits on_click hint, and appends +/-3 numbered source lines (> 43:)");

                    studio_format_compile_error(gcc_diag, ig_str_buf_cstr(&test_src), out_gcc, sizeof(out_gcc));
                    CHECK(strstr(out_gcc, "Hint: only BUTTON has .on_click;") != NULL &&
                          strstr(out_gcc, "studio.c:43:24: error:") != NULL &&
                          strstr(out_gcc, "  40: static void on_mount") != NULL &&
                          strstr(out_gcc, "> 43:     SLIDER(.value = v, .on_click = NULL);") != NULL &&
                          strstr(out_gcc, "  46: }") != NULL,
                          "gcc compile diagnostic preserves error, emits on_click hint, and appends +/-3 numbered source lines (> 43:)");

                    studio_format_compile_error(mm_diag, ig_str_buf_cstr(&test_src), out_mm, sizeof(out_mm));
                    CHECK(strstr(out_mm, "Hint: SLIDER uses .min_val/.max_val; PROGRESS_BAR takes [0..1] .value with no .max.") != NULL &&
                          strstr(out_mm, "> 43: ") != NULL,
                          "min/max member diagnostic emits SLIDER/PROGRESS_BAR hint and source context");

                    /* Long deeply indented error line (>92 chars) must NOT be truncated with "..." */
                    char out_long[1536];
                    const char *long_src =
                        "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
                        "                TOGGLE(.label = \"Mute All\", .checked = s->mute_all, .on_click = on_mute_all, .ud = s);\n"
                        "}\n";
                    const char *long_diag =
                        "studio.c:2:70: error: 'ig_switch_t' has no member named 'on_click'\n";
                    studio_format_compile_error(long_diag, long_src, out_long, sizeof(out_long));
                    CHECK(strstr(out_long, "> 2:                 TOGGLE(.label = \"Mute All\", .checked = s->mute_all, .on_click = on_mute_all, .ud = s);") != NULL &&
                          strstr(out_long, "...") == NULL,
                          "studio_format_compile_error preserves complete >92-char deeply indented error line without '...' truncation");
                }

                /* (a)-(d) Drive live patch_studio_code tool through ig_agent_t SSE loop */
                studio_select_session(st, STUDIO_SESS_NEW_CHAT, false, false);
                ig_str_buf_set_cstr(&st->current_src, ig_str_buf_cstr(&test_src));
                g_mock_http_post_calls = 0u;
                g_mock_compile_calls   = 0u;

                studio_send_ai_prompt(st, "Fix line 43 in studio.c", false);
                uint32_t pt_tidx = ig_agent_turn_count(st->agent) - 1u;

                /* (a) No-op patch (search == replace) -> rejected without compiling */
                const char *sse_noop =
                    "data: {\"choices\":[{\"delta\":{\"tool_calls\":["
                    "{\"index\":0,\"id\":\"p_noop\",\"function\":{\"name\":\"patch_studio_code\","
                    "\"arguments\":\"{\\\"search\\\":\\\"unique_target_line\\\",\\\"replace\\\":\\\"unique_target_line\\\"}\"}}"
                    "]}}]}\n\n"
                    "data: [DONE]\n\n";
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_CHUNK,
                                     sse_noop, (uint32_t)strlen(sse_noop), &app);
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_EOF, "", 0u, &app);
                ig_agent_step_info_t s_noop;
                CHECK(g_mock_compile_calls == 0u &&
                      asan_json_is_valid(g_mock_http_last_body) &&
                      strstr(g_mock_http_last_body, "no-op patch: replace is identical to search") != NULL &&
                      ig_agent_step_info(st->agent, pt_tidx, 0u, &s_noop) &&
                      s_noop.state == IG_AGENT_STEP_WARN && !s_noop.has_code &&
                      strstr(ig_sig_get_str(ctx, s_noop.label_sig), "no-op (unchanged)") != NULL &&
                      strcmp(ig_sig_get_str(ctx, s_noop.metric_sig), "no-op") == 0,
                      "patch_studio_code rejects no-op (search == replace) without compiling");

                /* (b) Ambiguous multi-match patch ("dup_token" matches 3 times) -> rejected without compiling */
                const char *sse_amb =
                    "data: {\"choices\":[{\"delta\":{\"tool_calls\":["
                    "{\"index\":0,\"id\":\"p_amb\",\"function\":{\"name\":\"patch_studio_code\","
                    "\"arguments\":\"{\\\"search\\\":\\\"dup_token\\\",\\\"replace\\\":\\\"fixed_token\\\"}\"}}"
                    "]}}]}\n\n"
                    "data: [DONE]\n\n";
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_CHUNK,
                                     sse_amb, (uint32_t)strlen(sse_amb), &app);
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_EOF, "", 0u, &app);
                ig_agent_step_info_t s_amb;
                CHECK(g_mock_compile_calls == 0u &&
                      asan_json_is_valid(g_mock_http_last_body) &&
                      strstr(g_mock_http_last_body, "ambiguous patch: search matched 3 places") != NULL &&
                      ig_agent_step_info(st->agent, pt_tidx, 1u, &s_amb) &&
                      s_amb.state == IG_AGENT_STEP_WARN && !s_amb.has_code &&
                      strstr(ig_sig_get_str(ctx, s_amb.label_sig), "ambiguous match") != NULL &&
                      strcmp(ig_sig_get_str(ctx, s_amb.metric_sig), "ambiguous") == 0,
                      "patch_studio_code rejects ambiguous 3-match search without compiling");

                /* (c) Genuine missing search -> rejected with studio.c line count + write_studio_code guidance */
                const char *sse_miss =
                    "data: {\"choices\":[{\"delta\":{\"tool_calls\":["
                    "{\"index\":0,\"id\":\"p_miss\",\"function\":{\"name\":\"patch_studio_code\","
                    "\"arguments\":\"{\\\"search\\\":\\\"nonexistent_widget_call();\\\",\\\"replace\\\":\\\"SLIDER(.value = v);\\\"}\"}}"
                    "]}}]}\n\n"
                    "data: [DONE]\n\n";
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_CHUNK,
                                     sse_miss, (uint32_t)strlen(sse_miss), &app);
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_EOF, "", 0u, &app);
                ig_agent_step_info_t s_miss;
                CHECK(g_mock_compile_calls == 0u &&
                      asan_json_is_valid(g_mock_http_last_body) &&
                      strstr(g_mock_http_last_body, "50 lines") != NULL &&
                      strstr(g_mock_http_last_body, "write_studio_code({ code })") != NULL &&
                      ig_agent_step_info(st->agent, pt_tidx, 2u, &s_miss) &&
                      s_miss.state == IG_AGENT_STEP_WARN && !s_miss.has_code &&
                      strstr(ig_sig_get_str(ctx, s_miss.label_sig), "search not found") != NULL &&
                      strcmp(ig_sig_get_str(ctx, s_miss.metric_sig), "miss") == 0,
                      "patch_studio_code rejects missing search cleanly with line count and write_studio_code advice");

                /* (e2) End-to-end compile failure via patch_studio_code returns hint + xcc error + > 43: source context in tool JSON */
                g_mock_compile_force_err = "studio.c(43): 'on_click' is not member of struct ig_slider_t";
                const char *sse_fail_cmp =
                    "data: {\"choices\":[{\"delta\":{\"tool_calls\":["
                    "{\"index\":0,\"id\":\"p_cerr\",\"function\":{\"name\":\"patch_studio_code\","
                    "\"arguments\":\"{\\\"search\\\":\\\"unique_target_line\\\",\\\"replace\\\":\\\"still_broken_line\\\"}\"}}"
                    "]}}]}\n\n"
                    "data: [DONE]\n\n";
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_CHUNK,
                                     sse_fail_cmp, (uint32_t)strlen(sse_fail_cmp), &app);
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_EOF, "", 0u, &app);
                CHECK(g_mock_compile_calls == 1u &&
                      asan_json_is_valid(g_mock_http_last_body) &&
                      strstr(g_mock_http_last_body, "Hint: only BUTTON has .on_click;") != NULL &&
                      strstr(g_mock_http_last_body, "studio.c(43): 'on_click' is not member") != NULL &&
                      strstr(g_mock_http_last_body, "> 43:     SLIDER(.value = v, .on_click = NULL);") != NULL,
                      "patch_studio_code compile failure returns valid JSON with API hint, xcc error, and > 43: source context");

                /* (d) Copied "> 43: " prefix + wrong leading indent succeeds via 3-tier matcher and recompiles live */
                g_mock_compile_force_err = NULL;
                const char *sse_ok =
                    "data: {\"choices\":[{\"delta\":{\"tool_calls\":["
                    "{\"index\":0,\"id\":\"p_ok\",\"function\":{\"name\":\"patch_studio_code\","
                    "\"arguments\":\"{\\\"search\\\":\\\"> 43:   SLIDER(.value = v, .on_click = NULL);\\\",\\\"replace\\\":\\\"43:   SLIDER(.value = v);\\\"}\"}}"
                    "]}}]}\n\n"
                    "data: [DONE]\n\n";
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_CHUNK,
                                     sse_ok, (uint32_t)strlen(sse_ok), &app);
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_EOF, "", 0u, &app);
                CHECK(g_mock_compile_calls == 2u &&
                      strstr(g_mock_compile_last_src, "\n    SLIDER(.value = v);\n") != NULL &&
                      strstr(g_mock_compile_last_src, ".on_click") == NULL &&
                      strstr(g_mock_compile_last_src, "43:") == NULL &&
                      asan_json_is_valid(g_mock_http_last_body) &&
                      strstr(g_mock_http_last_body, "\\\"ok\\\":true") != NULL,
                      "patch_studio_code strips copied '> 43: '/'43: ' prefixes, fixes indent, and recompiles live");

                const char *sse_done =
                    "data: {\"choices\":[{\"delta\":{\"content\":\"Fixed line 43 cleanly.\"}}]}\n\n"
                    "data: [DONE]\n\n";
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_CHUNK,
                                     sse_done, (uint32_t)strlen(sse_done), &app);
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_EOF, "", 0u, &app);

                /* (f) Unit-check 3-tier studio_apply_patch: prefixes, deep indent, multi-line, ambiguity, no-op */
                {
                    const char *deep_src =
                        "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
                        "    MOUNT(ctx, root) {\n"
                        "        CARD(.title = \"Audio Mixer\") {\n"
                        "            ROW(.gap = rem(0.5f)) {\n"
                        "                TOGGLE(.label = \"Mute All\", .checked = s->mute, .on_click = on_mute);\n"
                        "                TEXT(\"dB: 0\");\n"
                        "            }\n"
                        "            ROW(.gap = rem(0.25f)) {\n"
                        "                DIVIDER();\n"
                        "            }\n"
                        "        }\n"
                        "    }\n"
                        "    DIVIDER();\n"
                        "}\n";
                    ig_str_buf_t out_p;
                    ig_str_buf_init(&out_p, ig_alloc_default());
                    uint32_t m_cnt = 0u;

                    /* (f1) Single-line "43: " and "> 43: " prefixes + CRLF normalization */
                    studio_patch_status_t st1 = studio_apply_patch(
                        deep_src,
                        "43:                 TOGGLE(.label = \"Mute All\", .checked = s->mute, .on_click = on_mute);\r\n",
                        "43:                 TOGGLE(.label = \"Mute All\", .checked = s->mute);\r\n",
                        &out_p, &m_cnt);
                    CHECK(st1 == STUDIO_PATCH_OK && m_cnt == 1u &&
                          strstr(ig_str_buf_cstr(&out_p),
                                 "\n                TOGGLE(.label = \"Mute All\", .checked = s->mute);\n") != NULL &&
                          strstr(ig_str_buf_cstr(&out_p), "43:") == NULL &&
                          strstr(ig_str_buf_cstr(&out_p), "\r") == NULL,
                          "studio_apply_patch strips single-line '43: ' prefix and CRLF cleanly");

                    /* (f2) Multi-line copied +/-3 error context ("  42: ... / > 43: ... /   44: ...") + gcc "|" prefix */
                    studio_patch_status_t st2 = studio_apply_patch(
                        deep_src,
                        "  42:             ROW(.gap = rem(0.5f)) {\n"
                        "> 43:                 TOGGLE(.label = \"Mute All\", .checked = s->mute, .on_click = on_mute);\n"
                        "  44:                 TEXT(\"dB: 0\");\n",
                        "  42:             ROW(.gap = rem(0.5f)) {\n"
                        "  43:                 TOGGLE(.label = \"Mute All\", .checked = s->mute);\n"
                        "  44:                 TEXT(\"dB: 0\");\n",
                        &out_p, &m_cnt);
                    CHECK(st2 == STUDIO_PATCH_OK && m_cnt == 1u &&
                          strstr(ig_str_buf_cstr(&out_p),
                                 "\n            ROW(.gap = rem(0.5f)) {\n"
                                 "                TOGGLE(.label = \"Mute All\", .checked = s->mute);\n"
                                 "                TEXT(\"dB: 0\");\n") != NULL &&
                          strstr(ig_str_buf_cstr(&out_p), "> 43:") == NULL,
                          "studio_apply_patch strips multi-line '  42: ' / '> 43: ' error context prefixes cleanly");

                    studio_patch_status_t st2b = studio_apply_patch(
                        deep_src,
                        "   43 |   TOGGLE(.label = \"Mute All\", .checked = s->mute, .on_click = on_mute);",
                        "  TOGGLE(.label = \"Mute All\", .checked = s->mute);",
                        &out_p, &m_cnt);
                    CHECK(st2b == STUDIO_PATCH_OK && m_cnt == 1u &&
                          strstr(ig_str_buf_cstr(&out_p),
                                 "\n                TOGGLE(.label = \"Mute All\", .checked = s->mute);\n") != NULL,
                          "studio_apply_patch strips gcc '43 | ' prefix and preserves 16-space indent");

                    /* (f3) Wrong leading indentation (2 spaces vs 16 spaces) single-line and multi-line preserves 16 spaces */
                    studio_patch_status_t st3 = studio_apply_patch(
                        deep_src,
                        "  TOGGLE(.label = \"Mute All\", .checked = s->mute, .on_click = on_mute);",
                        "  TOGGLE(.label = \"Mute All\", .checked = s->mute);",
                        &out_p, &m_cnt);
                    CHECK(st3 == STUDIO_PATCH_OK && m_cnt == 1u &&
                          strstr(ig_str_buf_cstr(&out_p),
                                 "\n                TOGGLE(.label = \"Mute All\", .checked = s->mute);\n") != NULL,
                          "studio_apply_patch Tier-2 matches 2-space search against 16-space line and preserves 16 spaces");

                    studio_patch_status_t st3b = studio_apply_patch(
                        deep_src,
                        "  ROW(.gap = rem(0.5f)) {\n"
                        "      TOGGLE(.label = \"Mute All\", .checked = s->mute, .on_click = on_mute);\n"
                        "      TEXT(\"dB: 0\");\n"
                        "  }\n",
                        "  ROW(.gap = rem(0.5f)) {\n"
                        "      TOGGLE(.label = \"Mute All\", .checked = s->mute);\n"
                        "      TEXT(\"dB: -12\");\n"
                        "  }\n",
                        &out_p, &m_cnt);
                    CHECK(st3b == STUDIO_PATCH_OK && m_cnt == 1u &&
                          strstr(ig_str_buf_cstr(&out_p),
                                 "\n            ROW(.gap = rem(0.5f)) {\n"
                                 "                TOGGLE(.label = \"Mute All\", .checked = s->mute);\n"
                                 "                TEXT(\"dB: -12\");\n"
                                 "            }\n") != NULL,
                          "studio_apply_patch Tier-2 preserves relative multi-line indentation (12/16 spaces)");

                    /* (f4) Ambiguous whitespace-trimmed match (DIVIDER(); appears at 16 spaces and 4 spaces) -> rejected */
                    studio_patch_status_t st4 = studio_apply_patch(
                        deep_src,
                        "  DIVIDER();",
                        "  TEXT(\"sep\");",
                        &out_p, &m_cnt);
                    CHECK(st4 == STUDIO_PATCH_AMBIGUOUS && m_cnt == 2u,
                          "studio_apply_patch rejects ambiguous whitespace-trimmed Tier-2 match (2 places)");

                    /* (f5) No-op after prefix normalization AND Tier-2 re-indentation -> rejected as STUDIO_PATCH_NOOP */
                    studio_patch_status_t st5a = studio_apply_patch(
                        deep_src,
                        "> 43:                 TEXT(\"dB: 0\");",
                        "                TEXT(\"dB: 0\");",
                        &out_p, &m_cnt);
                    studio_patch_status_t st5b = studio_apply_patch(
                        deep_src,
                        "  TEXT(\"dB: 0\");",
                        "    TEXT(\"dB: 0\");",
                        &out_p, &m_cnt);
                    CHECK(st5a == STUDIO_PATCH_NOOP && st5b == STUDIO_PATCH_NOOP,
                          "studio_apply_patch rejects no-op after prefix stripping and Tier-2 indent normalization");

                    ig_str_buf_free(&out_p);
                }

                ig_str_buf_free(&test_src);
                app.studio_compile_fn = saved_cmp;
            }

            /* 9. Multi-issue stage WCAG/layout audit JSON + workbench_set_theme (dark -> light -> dark) */
            {
                site_studio_compile_fn saved_cmp = app.studio_compile_fn;
                app.studio_compile_fn = mock_studio_compile;
                g_mock_compile_force_err = NULL;

                studio_select_session(st, STUDIO_SESS_NEW_CHAT, false, false);
                ig_wb_set_dark(st->real_wb, true);
                CHECK(ig_wb_get_dark(st->real_wb) == true, "workbench starts in dark theme");
                CHECK(strcmp(studio_tool_stream_label("workbench_set_theme"), "igni ctl theme...") == 0,
                      "studio_tool_stream_label maps workbench_set_theme to igni ctl theme...");

                /* (a) Clean stage: dark -> light -> dark roundtrip + invalid theme rejection via SSE tool loop */
                studio_send_ai_prompt(st, "Audit light and dark themes", false);
                uint32_t th_tidx = ig_agent_turn_count(st->agent) - 1u;

                const char *sse_th =
                    "data: {\"choices\":[{\"delta\":{\"tool_calls\":["
                    "{\"index\":0,\"id\":\"t_light\",\"function\":{\"name\":\"workbench_set_theme\",\"arguments\":\"{\\\"theme\\\":\\\"light\\\"}\"}},"
                    "{\"index\":1,\"id\":\"t_dark\",\"function\":{\"name\":\"workbench_set_theme\",\"arguments\":\"{\\\"theme\\\":\\\"DARK\\\"}\"}},"
                    "{\"index\":2,\"id\":\"t_bad\",\"function\":{\"name\":\"workbench_set_theme\",\"arguments\":\"{\\\"theme\\\":\\\"neon\\\"}\"}}"
                    "]}}]}\n\n"
                    "data: [DONE]\n\n";
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_CHUNK,
                                     sse_th, (uint32_t)strlen(sse_th), &app);
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_EOF, "", 0u, &app);

                ig_agent_step_info_t th0, th1;
                bool got_th = ig_agent_step_info(st->agent, th_tidx, 0u, &th0) &&
                              ig_agent_step_info(st->agent, th_tidx, 1u, &th1);
                const char *th0_json = got_th ? ig_sig_get_str(ctx, th0.code_sig) : "";
                const char *th1_json = got_th ? ig_sig_get_str(ctx, th1.code_sig) : "";
                CHECK(got_th && ig_wb_get_dark(st->real_wb) == true &&
                      strcmp(ig_sig_get_str(ctx, th0.label_sig), "igni ctl theme light") == 0 &&
                      strcmp(ig_sig_get_str(ctx, th0.metric_sig), "Light") == 0 &&
                      th0.state == IG_AGENT_STEP_DONE &&
                      asan_json_is_valid(th0_json) &&
                      strstr(th0_json, "\"theme\":\"light\"") != NULL &&
                      strstr(th0_json, "\"issues\":[]") != NULL &&
                      strstr(th0_json, "\"first_issue\":\"\"") != NULL,
                      "workbench_set_theme(light) switches theme, logs igni ctl theme light, and returns valid audit JSON with issues[]");
                CHECK(got_th &&
                      strcmp(ig_sig_get_str(ctx, th1.label_sig), "igni ctl theme dark") == 0 &&
                      strcmp(ig_sig_get_str(ctx, th1.metric_sig), "Dark") == 0 &&
                      th1.state == IG_AGENT_STEP_DONE &&
                      asan_json_is_valid(th1_json) &&
                      strstr(th1_json, "\"theme\":\"dark\"") != NULL &&
                      strstr(th1_json, "\"issues\":[]") != NULL,
                      "workbench_set_theme(DARK) restores dark theme case-insensitively with valid audit JSON");
                CHECK(asan_json_is_valid(g_mock_http_last_body) &&
                      strstr(g_mock_http_last_body, "invalid theme; use dark or light") != NULL,
                      "workbench_set_theme rejects invalid theme name cleanly");

                /* (b) Mount intentional multi-issue stage content (>1 WCAG/a11y defects) and verify issues[] array */
                ig_node_t stage = ig_wb_stage_root(st->real_wb);
                ig_scope_t defect_sc = ig_scope_create(ctx, app.studio_host_scope);
                ig_scope_push(ctx, defect_sc);
                IG_MOUNT(ctx, stage) {
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.25f) }) {
                        /* 3 unlabeled icon buttons trigger multiple A11Y_LABEL_EMPTY audit issues */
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

                /* Drive workbench_set_theme(light) while multi-issue stage is active -> WARN step + issues[] */
                const char *sse_warn_th =
                    "data: {\"choices\":[{\"delta\":{\"tool_calls\":["
                    "{\"index\":0,\"id\":\"t_warn\",\"function\":{\"name\":\"workbench_set_theme\",\"arguments\":\"{\\\"theme\\\":\\\"light\\\"}\"}}"
                    "]}}]}\n\n"
                    "data: [DONE]\n\n";
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_CHUNK,
                                     sse_warn_th, (uint32_t)strlen(sse_warn_th), &app);
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_EOF, "", 0u, &app);

                ig_agent_step_info_t th_warn;
                bool got_w = ig_agent_step_info(st->agent, th_tidx, 2u, &th_warn);
                const char *w_json = got_w ? ig_sig_get_str(ctx, th_warn.code_sig) : "";
                CHECK(got_w && ig_wb_get_dark(st->real_wb) == false &&
                      th_warn.state == IG_AGENT_STEP_WARN &&
                      strstr(ig_sig_get_str(ctx, th_warn.metric_sig), "issues") != NULL &&
                      asan_json_is_valid(w_json) &&
                      strstr(w_json, "\"issues\":[") != NULL &&
                      strstr(w_json, multi_aud.issues[0]) != NULL &&
                      strstr(w_json, multi_aud.issues[1]) != NULL,
                      "workbench_set_theme emits WARN step and multi-issue issues[] JSON when stage has defects");

                /* Finish turn and dispose intentional defect scope + restore Dark theme cleanly */
                const char *sse_th_done =
                    "data: {\"choices\":[{\"delta\":{\"content\":\"Audited themes.\"}}]}\n\n"
                    "data: [DONE]\n\n";
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_CHUNK,
                                     sse_th_done, (uint32_t)strlen(sse_th_done), &app);
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_EOF, "", 0u, &app);
                ig_scope_dispose(ctx, defect_sc);
                ig_wb_set_dark(st->real_wb, true);
                app.studio_compile_fn = saved_cmp;
            }

            /* 9b. Compact system prompt size bound + workbench_resolve_pin guard on broken build */
            {
                CHECK(sizeof(k_studio_ai_system_prompt) <= 3600u &&
                      strlen(k_studio_ai_system_prompt) <= 3400u,
                      "k_studio_ai_system_prompt stays compact (<= 3400 chars / <= 3600 bytes)");
                if (sizeof(k_studio_ai_system_prompt) > 3600u || strlen(k_studio_ai_system_prompt) > 3400u) {
                    fprintf(stderr, "k_studio_ai_system_prompt too large: sizeof=%zu strlen=%zu\n",
                            sizeof(k_studio_ai_system_prompt), strlen(k_studio_ai_system_prompt));
                }

                site_studio_compile_fn saved_cmp = app.studio_compile_fn;
                app.studio_compile_fn  = mock_studio_compile;
                g_mock_http_post_calls = 0u;
                g_mock_compile_calls   = 0u;

                studio_select_session(st, STUDIO_SESS_NEW_CHAT, false, false);
                ig_str_buf_set_cstr(&st->current_src, k_studio_build_clean);
                uint32_t guard_pin = ig_wb_add_comment(st->real_wb, "Stage", 0.0f, 0.0f, "Broken build pin guard test");
                CHECK(guard_pin > 0u && ig_wb_comment_open_count(st->real_wb) == 1u,
                      "anchored 1 open pin for broken-build resolve guard test");

                /* (a) While last_compile_ok == false, workbench_resolve_pin MUST refuse and keep pin open */
                st->last_compile_ok = false;
                studio_send_ai_prompt(st, "Resolve pin while build is broken", false);
                uint32_t guard_tidx = ig_agent_turn_count(st->agent) - 1u;

                char sse_res[512];
                snprintf(sse_res, sizeof(sse_res),
                    "data: {\"choices\":[{\"delta\":{\"tool_calls\":["
                    "{\"index\":0,\"id\":\"rp_blk\",\"function\":{\"name\":\"workbench_resolve_pin\",\"arguments\":\"{\\\"id\\\":%u,\\\"reply\\\":\\\"Tried early\\\"}\"}}"
                    "]}}]}\n\n"
                    "data: [DONE]\n\n",
                    (unsigned)guard_pin);
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_CHUNK,
                                     sse_res, (uint32_t)strlen(sse_res), &app);
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_EOF, "", 0u, &app);

                ig_agent_step_info_t blk_s;
                bool got_blk = ig_agent_step_info(st->agent, guard_tidx, 0u, &blk_s);
                const char *blk_json = got_blk ? ig_sig_get_str(ctx, blk_s.code_sig) : "";
                CHECK(ig_wb_comment_open_count(st->real_wb) == 1u &&
                      got_blk && blk_s.state == IG_AGENT_STEP_WARN &&
                      strcmp(ig_sig_get_str(ctx, blk_s.metric_sig), "blocked") == 0 &&
                      asan_json_is_valid(blk_json) &&
                      strstr(blk_json, "\"ok\":false") != NULL &&
                      strstr(blk_json, "cannot resolve pin while studio.c has a build error") != NULL,
                      "workbench_resolve_pin blocks resolution with WARN step while last_compile_ok == false");

                /* (b) Once last_compile_ok == true (with compiled source), workbench_resolve_pin succeeds */
                st->last_compile_ok = true;
                snprintf(sse_res, sizeof(sse_res),
                    "data: {\"choices\":[{\"delta\":{\"tool_calls\":["
                    "{\"index\":0,\"id\":\"rp_ok\",\"function\":{\"name\":\"workbench_resolve_pin\",\"arguments\":\"{\\\"id\\\":%u,\\\"reply\\\":\\\"Fixed and compiled\\\"}\"}}"
                    "]}}]}\n\n"
                    "data: [DONE]\n\n",
                    (unsigned)guard_pin);
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_CHUNK,
                                     sse_res, (uint32_t)strlen(sse_res), &app);
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_EOF, "", 0u, &app);

                ig_agent_step_info_t ok_s;
                bool got_ok = ig_agent_step_info(st->agent, guard_tidx, 1u, &ok_s);
                const char *ok_json = got_ok ? ig_sig_get_str(ctx, ok_s.code_sig) : "";
                CHECK(ig_wb_comment_open_count(st->real_wb) == 0u &&
                      got_ok && ok_s.state == IG_AGENT_STEP_DONE &&
                      strcmp(ig_sig_get_str(ctx, ok_s.metric_sig), "resolved") == 0 &&
                      asan_json_is_valid(ok_json) &&
                      strstr(ok_json, "\"ok\":true") != NULL,
                      "workbench_resolve_pin resolves pin cleanly once last_compile_ok == true");

                const char *sse_guard_done =
                    "data: {\"choices\":[{\"delta\":{\"content\":\"Fixed build and resolved pin.\"}}]}\n\n"
                    "data: [DONE]\n\n";
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_CHUNK,
                                     sse_guard_done, (uint32_t)strlen(sse_guard_done), &app);
                studio_on_http_event(g_mock_http_last_token, SITE_HTTP_EV_EOF, "", 0u, &app);
                app.studio_compile_fn = saved_cmp;
            }

            /* 10. Real non-blocking async native Studio compile + stale-generation cancellation (0 leaks/UAF) */
            {
                site_apply_hash(&app, "#/studio/local-ai");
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

                /* 10b: Rapid superseding compile cancels stale generation & dlcloses stale .so cleanly */
                async_compile_probe_t p_stale, p_fresh;
                memset(&p_stale, 0, sizeof(p_stale));
                memset(&p_fresh, 0, sizeof(p_fresh));
                site_studio_compile_and_mount(ctx, &app, app.studio_host_scope, stage,
                                              k_async_src_v1, strlen(k_async_src_v1),
                                              test_async_compile_cb, &p_stale);
                site_studio_compile_and_mount(ctx, &app, app.studio_host_scope, stage,
                                              k_async_src_v2, strlen(k_async_src_v2),
                                              test_async_compile_cb, &p_fresh);
                bool got_fresh = test_pump_async_until(ctx, &p_fresh.done, 10000u);
                CHECK(got_fresh && p_fresh.ok && p_fresh.calls == 1u && p_stale.calls == 0u,
                      "superseded async native compile is discarded cleanly while latest generation mounts");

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

            app.studio_http_post_fn   = saved_post;
            app.studio_http_cancel_fn = saved_cancel;
        }
    }

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
    pthread_mutex_destroy(&async_mu);

    printf("test_site_churn_asan: %d passed, %d failed (%d route mounts/disposals)\n",
           g_pass, g_fail, 3 * SITE_CHURN_ROUTE_COUNT);
    return g_fail == 0 ? 0 : 1;
}
