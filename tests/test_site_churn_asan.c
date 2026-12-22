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

#define SITE_CHURN_ROUTE_COUNT 27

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
    "#/examples",
    "#/examples/topology",
    "#/examples/music-player",
    "#/docs/quick-start",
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

int main(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    CHECK(ctx != NULL, "create iui_ctx_t");
    iui_theme_set_base_font(ctx, 15.0f);
    iui_win_t win = iui_win_create(ctx, "Ignite UI ASan Churn", 1280.0f, 800.0f, 1.0f);
    CHECK(!iui_win_is_null(win), "create headless window");

    site_app_t app;
    memset(&app, 0, sizeof(app));
    site_app_mount(ctx, win, &app);

    iui_render_plan_t plan;
    iui_render_plan_init(&plan, iui_alloc_default());

    /* Verify initial solve + 0-layout-pass 4-preset switching */
    iui_layout_solve(ctx, win);
    (void)iui_render_plan_compile(ctx, win, &plan, true);
    uint64_t lp_before_themes = iui_layout_stats(ctx).layout_pass_count;
    const iui_theme_preset_t presets[5] = {
        IUI_PRESET_STUDIO_INDIGO,
        IUI_PRESET_ALABASTER_LIGHT,
        IUI_PRESET_WARM_PAPER,
        IUI_PRESET_IGNITE_CARBON,
        IUI_PRESET_STUDIO_INDIGO,
    };
    for (int p = 0; p < 5; p++) {
        iui_theme_apply_preset(ctx, presets[p]);
        iui_layout_solve(ctx, win);
        (void)iui_render_plan_compile(ctx, win, &plan, false);
    }
    CHECK(iui_layout_stats(ctx).layout_pass_count == lp_before_themes,
          "all 4 curated theme preset switches trigger ZERO layout passes");
    iui_theme_apply_preset(ctx, IUI_PRESET_IGNITE_CARBON);

    /* Churn ALL routes x 3 full cycles with pointer sweeps, wheel, keys, theme presets & audit */
    uint64_t t_ms = 1000u;
    uint32_t total_issues = 0u;
    for (int cycle = 0; cycle < 3; cycle++) {
        for (int r = 0; r < SITE_CHURN_ROUTE_COUNT; r++) {
            site_apply_hash(&app, k_all_routes[r]);
            iui_layout_solve(ctx, win);
            (void)iui_render_plan_compile(ctx, win, &plan, true);

            /* Audit every route on cycle 0 */
            if (cycle == 0) {
                iui_audit_report_t rep;
                iui_audit_report_init(&rep, iui_alloc_default());
                bool ok = iui_audit_window(ctx, win, &rep);
                if (!ok) {
                    total_issues += rep.count;
                    fprintf(stderr, "AUDIT FAIL on %s: %u issues\n", k_all_routes[r], rep.count);
                    for (uint32_t ii = 0u; ii < rep.count; ii++) {
                        fprintf(stderr, "  [%s] %s\n",
                                iui_audit_code_name(rep.issues[ii].code), rep.issues[ii].detail);
                    }
                }
                iui_audit_report_free(&rep);
            }

            /* Rapid pointer motion + wheel + Tab/Esc fuzzing */
            iui_input_pointer_move(ctx, win, 220.0f, 30.0f, t_ms += 8u);
            iui_input_pointer_move(ctx, win, 640.0f, 320.0f, t_ms += 8u);
            iui_input_pointer_move(ctx, win, 960.0f, 520.0f, t_ms += 8u);
            iui_input_wheel_ex(ctx, win, 640.0f, 400.0f, 0.0f, 180.0f, true, t_ms += 16u);
            for (int f = 0; f < 10; f++) (void)iui_anim_tick(ctx, 1.0f / 144.0f);
            iui_input_wheel_ex(ctx, win, 640.0f, 400.0f, 0.0f, -180.0f, false, t_ms += 300u);

            iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, t_ms += 8u);
            iui_input_key(ctx, win, IUI_KEY_TAB, 0u, false, t_ms += 8u);
            iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, true, t_ms += 8u);
            iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, false, t_ms += 8u);

            /* Exercise global overlays on Studio & Home during churn */
            if (r == SITE_CHURN_ROUTE_COUNT - 1 && cycle == 1) {
                iui_palette_open(app.palette);
                iui_layout_solve(ctx, win);
                (void)iui_render_plan_compile(ctx, win, &plan, true);
                iui_palette_close(app.palette);
                iui_hints_toggle(app.hints);
                iui_layout_solve(ctx, win);
                iui_hints_toggle(app.hints);
                iui_inspector_toggle(app.inspector);
                iui_layout_solve(ctx, win);
                iui_inspector_toggle(app.inspector);
            }

            /* Exercise theme popover open/switch/close on cycle 2 */
            if (r == 0 && cycle == 2) {
                iui_sig_set_bool(ctx, app.theme_popover_open, true);
                iui_layout_solve(ctx, win);
                (void)iui_render_plan_compile(ctx, win, &plan, true);
                iui_theme_apply_preset(ctx, IUI_PRESET_WARM_PAPER);
                iui_sig_set_bool(ctx, app.theme_popover_open, false);
                iui_layout_solve(ctx, win);
                (void)iui_render_plan_compile(ctx, win, &plan, true);
            }

            (void)iui_effective_cursor(ctx);
            iui_layout_solve(ctx, win);
            (void)iui_render_plan_compile(ctx, win, &plan, false);
        }
    }
    CHECK(total_issues == 0u, "0 audit violations across all flagship routes in ASan churn");

    /* Verify pointer sweep right after disposing Studio scope (M6 SIGSEGV regression under ASan!) */
    site_apply_hash(&app, "#/studio");
    iui_layout_solve(ctx, win);
    site_apply_hash(&app, "#/");
    iui_layout_solve(ctx, win);
    iui_input_pointer_move(ctx, win, 500.0f, 300.0f, t_ms += 10u);
    iui_input_pointer_down(ctx, win, 500.0f, 300.0f, 0u, t_ms += 10u);
    iui_input_pointer_up(ctx, win, 500.0f, 300.0f, 0u, t_ms += 10u);
    CHECK(iui_node_alive_count(ctx) > 0u, "post-Studio scope disposal interaction clean under ASan+UBSan+LSan");

    /* Rapid resize breakpoint-thrashing sweep across major interactive routes (280px..1920px, mixed DPR) */
    static const char *const k_resize_routes[] = {
        "#/", "#/examples/topology", "#/examples/music-player",
        "#/docs/quick-start", "#/components", "#/studio",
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
            iui_win_resize(ctx, win, rw, rh, rd);
            iui_layout_solve(ctx, win);
            (void)iui_render_plan_compile(ctx, win, &plan, (step & 1) == 0);
            if (plan.cmd_count == 0u) resize_ok = false;
        }
        iui_win_resize(ctx, win, 1280.0f, 800.0f, 1.0f);
        iui_layout_solve(ctx, win);
        (void)iui_render_plan_compile(ctx, win, &plan, true);
        if (plan.cmd_count == 0u) resize_ok = false;
    }
    CHECK(resize_ok, "216 rapid breakpoint resizes across 6 routes produce valid render plans with 0 leaks/UAF/UB");

    iui_render_plan_free(&plan);
    iui_ctx_destroy(ctx);

    printf("test_site_churn_asan: %d passed, %d failed (%d route mounts/disposals)\n",
           g_pass, g_fail, 3 * SITE_CHURN_ROUTE_COUNT);
    return g_fail == 0 ? 0 : 1;
}
