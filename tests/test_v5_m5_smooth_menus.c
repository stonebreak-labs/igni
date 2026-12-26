/*
 * tests/test_v5_m5_smooth_menus.c — v0.5.0-M5 Slice A (Items 34 & 35) Pure-C11 Suite
 *
 * Verifies:
 *   1. Hot-slab invariants (sizeof(ig_layout_hot_t) == 64, sizeof(ig_style_hot_t) == 40).
 *   2. ig_smooth.h:
 *      - Exact dt-invariance between 60 Hz and 360 Hz over 0.5 s (< 1.5% tolerance).
 *      - Exact O(dt) kinematic peak-hold gravity with 0 dt^2 divergence (60 Hz vs 360 Hz).
 *      - 30 Hz quantized packet slewing at 360 Hz (eliminates staircase jumps) + bank + 3-tap spatial.
 *      - NaN / Inf / dt <= 0 safety.
 *      - Wrap-safe monotonic phase integrator (never reverses when bass drops 1.0 -> 0.0).
 *   3. Core context menu trigger-toggle idempotency (pointer click #1 open, #2 close with 0 reopen
 *      flicker, #3 open; aborted trigger drag; switching directly to another row's trigger;
 *      keyboard Enter/Space trigger toggle).
 *   4. Anchored overlay rect survival when anchor row is destroyed while menu is open
 *      (menu stays at anchor's last rect, never jumps to (0, 0); clicking item or outside
 *      dismisses cleanly with 0 ASan UAF).
 *   5. Context-level keyed toast deduplication across window remounts + identical active toast
 *      in-place timer refresh (0 duplicate twins, 0 stale replay after window destroy/recreate).
 */
#include <igni/igni.h>
#include "../src/core/ig_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do {                                                        \
    if (cond) {                                                                      \
        g_pass++;                                                                    \
    } else {                                                                         \
        g_fail++;                                                                    \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));            \
    }                                                                                \
} while (0)

static bool feq(float a, float b, float eps) {
    return fabsf(a - b) <= eps;
}

/* ==================== 1. Hot-Slab & ig_smooth.h ==================== */

static void test_smooth_dt_invariance_and_peaks(void) {
    CHECK(sizeof(ig_layout_hot_t) == 64u, "hot_slab invariant: sizeof(ig_layout_hot_t) == 64");
    CHECK(sizeof(ig_style_hot_t) == 40u,  "hot_slab invariant: sizeof(ig_style_hot_t) == 40");

    /* A. Attack & Release dt-invariance: 60 Hz (30 steps) vs 360 Hz (180 steps) over 0.5 s */
    ig_smooth_cfg_t cfg = {
        .attack_tau_sec      = 0.065f,
        .release_tau_sec     = 0.180f,
        .deadband            = 0.0f,
        .packet_interval_sec = 0.0f,
    };

    ig_smooth_val_t s60, s360;
    ig_smooth_val_init(&s60, 0.0f);
    ig_smooth_val_init(&s360, 0.0f);
    for (int i = 0; i < 6; i++)   ig_smooth_step(&s60,  1.0f, 1.0f / 60.0f,  &cfg); /* 0.10 s */
    for (int i = 0; i < 36; i++)  ig_smooth_step(&s360, 1.0f, 1.0f / 360.0f, &cfg); /* 0.10 s */
    float expected_atk = 1.0f - expf(-0.10f / 0.065f);
    CHECK(fabsf(s60.value - s360.value) < 0.001f &&
          fabsf(s60.value - expected_atk) < 0.001f,
          "ig_smooth: attack 60 Hz vs 360 Hz over 0.10s agrees within 0.1% & matches analytic");

    ig_smooth_val_init(&s60, 1.0f);
    ig_smooth_val_init(&s360, 1.0f);
    for (int i = 0; i < 30; i++)  ig_smooth_step(&s60,  0.0f, 1.0f / 60.0f,  &cfg); /* 0.50 s */
    for (int i = 0; i < 180; i++) ig_smooth_step(&s360, 0.0f, 1.0f / 360.0f, &cfg); /* 0.50 s */
    float expected_rel = expf(-0.50f / 0.180f);
    float rel_diff = fabsf(s60.value - s360.value);
    CHECK(rel_diff < 0.015f && fabsf(s360.value - expected_rel) < 0.001f,
          "ig_smooth: release 60 Hz vs 360 Hz over 0.50s agrees within <1.5% & matches analytic");

    /* Immediate snap when tau <= 1e-5f */
    ig_smooth_cfg_t snap_cfg = { .attack_tau_sec = 0.0f, .release_tau_sec = 0.0f };
    ig_smooth_val_t ssnap;
    ig_smooth_val_init(&ssnap, 0.2f);
    CHECK(feq(ig_smooth_step(&ssnap, 0.9f, 1.0f / 360.0f, &snap_cfg), 0.9f, 1e-5f),
          "ig_smooth: tau <= 1e-5f snaps immediately to target");

    /* B. Exact O(dt) kinematic peak-hold: 60 Hz vs 360 Hz over 0.58 s (0.08 s hang + 0.50 s fall) */
    ig_peak_hold_cfg_t pcfg = {
        .hang_sec         = 0.08f,
        .gravity_per_sec2 = 1.80f,
        .deadband         = 0.003f,
    };
    ig_peak_hold_t p60, p360;
    ig_peak_hold_init(&p60, 0.0f);
    ig_peak_hold_init(&p360, 0.0f);
    ig_peak_hold_step(&p60,  1.0f, 1.0f / 60.0f,  &pcfg);
    ig_peak_hold_step(&p360, 1.0f, 1.0f / 360.0f, &pcfg);
    for (int i = 0; i < 30; i++)  ig_peak_hold_step(&p60,  0.0f, 1.0f / 60.0f,  &pcfg); /* 0.50 s */
    for (int i = 0; i < 180; i++) ig_peak_hold_step(&p360, 0.0f, 1.0f / 360.0f, &pcfg); /* 0.50 s */
    /* Analytic: 0.08 s hang + 0.42 s fall => 1.0 - 0.5 * 1.8 * 0.42^2 = 0.84124 */
    float expected_peak = 1.0f - 0.5f * 1.80f * 0.42f * 0.42f;
    CHECK(fabsf(p60.peak - p360.peak) < 0.001f &&
          fabsf(p360.peak - expected_peak) < 0.001f,
          "ig_peak_hold: 60 Hz vs 360 Hz has 0 dt^2 divergence & matches exact kinematics");

    /* Explicit 30 Hz (18 x 1/30 s = 0.60 s) vs 360 Hz (216 x 1/360 s = 0.60 s) < 1e-4 convergence */
    {
        ig_smooth_val_t a30, a360, r30, r360;
        ig_smooth_val_init(&a30,  0.0f);
        ig_smooth_val_init(&a360, 0.0f);
        ig_smooth_val_init(&r30,  1.0f);
        ig_smooth_val_init(&r360, 1.0f);
        for (int i = 0; i < 18; i++) {
            ig_smooth_step(&a30, 1.0f, 1.0f / 30.0f, &cfg);
            ig_smooth_step(&r30, 0.0f, 1.0f / 30.0f, &cfg);
        }
        for (int i = 0; i < 216; i++) {
            ig_smooth_step(&a360, 1.0f, 1.0f / 360.0f, &cfg);
            ig_smooth_step(&r360, 0.0f, 1.0f / 360.0f, &cfg);
        }
        CHECK(fabsf(a30.value - a360.value) < 1e-4f &&
              fabsf(r30.value - r360.value) < 1e-4f,
              "ig_smooth: 30 Hz (18x) vs 360 Hz (216x) attack & release converge within < 1e-4");

        ig_peak_hold_t pk30, pk360;
        ig_peak_hold_init(&pk30, 0.0f);
        ig_peak_hold_init(&pk360, 0.0f);
        ig_peak_hold_cfg_t pkc = { .hang_sec = 0.08f, .gravity_per_sec2 = 1.80f, .deadband = 0.0f };
        ig_peak_hold_step(&pk30,  1.0f, 1.0f / 30.0f,  &pkc);
        ig_peak_hold_step(&pk360, 1.0f, 1.0f / 360.0f, &pkc);
        for (int i = 0; i < 18; i++)  ig_peak_hold_step(&pk30,  0.0f, 1.0f / 30.0f,  &pkc);
        for (int i = 0; i < 216; i++) ig_peak_hold_step(&pk360, 0.0f, 1.0f / 360.0f, &pkc);
        CHECK(fabsf(pk30.peak - pk360.peak) < 1e-4f,
              "ig_peak_hold: 30 Hz (18x) vs 360 Hz (216x) converge within < 1e-4");
    }

    /* Peak-hold bank helper */
    ig_peak_hold_t pbank[4];
    float pvals[4] = { 0.8f, 0.6f, 0.4f, 0.2f };
    float pout[4]  = { 0 };
    for (int i = 0; i < 4; i++) ig_peak_hold_init(&pbank[i], 0.0f);
    ig_peak_hold_bank_step(pbank, pvals, 4u, 1.0f / 60.0f, &pcfg, pout);
    CHECK(feq(pout[0], 0.8f, 1e-5f) && feq(pout[3], 0.2f, 1e-5f),
          "ig_peak_hold_bank_step: captures initial peaks across channels");
}

static void test_smooth_packet_slewing_spatial_safety_and_phase(void) {
    /* A. 30 Hz packet slewing at 360 Hz vs raw step staircase */
    const float pkts[6] = { 0.0f, 1.0f, 0.1f, 0.95f, 0.2f, 0.85f };
    ig_smooth_cfg_t raw_cfg = {
        .attack_tau_sec      = 0.008f,
        .release_tau_sec     = 0.012f,
        .deadband            = 0.0f,
        .packet_interval_sec = 0.0f,
    };
    ig_smooth_cfg_t slew_cfg = {
        .attack_tau_sec      = 0.008f,
        .release_tau_sec     = 0.012f,
        .deadband            = 0.0f,
        .packet_interval_sec = 1.0f / 30.0f,
    };

    ig_smooth_val_t s_raw, s_slew;
    ig_smooth_val_init(&s_raw, 0.0f);
    ig_smooth_val_init(&s_slew, 0.0f);
    float max_jump_raw = 0.0f, max_jump_slew = 0.0f;
    float prev_raw = 0.0f, prev_slew = 0.0f;
    const float dt = 1.0f / 360.0f; /* 12 frames per 30 Hz packet */
    for (int p = 0; p < 6; p++) {
        ig_smooth_feed_packet(&s_slew, pkts[p]);
        for (int f = 0; f < 12; f++) {
            float vr = ig_smooth_step(&s_raw, pkts[p], dt, &raw_cfg);
            float vs = ig_smooth_step_packet(&s_slew, dt, &slew_cfg);
            float dr = fabsf(vr - prev_raw);
            float ds = fabsf(vs - prev_slew);
            if (dr > max_jump_raw)  max_jump_raw  = dr;
            if (ds > max_jump_slew) max_jump_slew = ds;
            prev_raw  = vr;
            prev_slew = vs;
        }
    }
    CHECK(max_jump_slew < max_jump_raw * 0.45f,
          "ig_smooth: 30 Hz inter-packet slewing cuts 360 Hz max single-frame jump by >55%");

    /* Bank feed + step + 3-tap spatial smoother (in-place safe) */
    ig_smooth_bank_t bank;
    ig_smooth_bank_init(&bank, 4u, &slew_cfg);
    const float target4[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
    float out4[4] = { 0 };
    ig_smooth_bank_feed(&bank, target4, 4u);
    for (int f = 0; f < 12; f++) ig_smooth_bank_step(&bank, dt, out4);
    CHECK(out4[1] > 0.70f && out4[0] < 0.01f,
          "ig_smooth_bank: feeds and slews multi-channel packets smoothly");

    float sp[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
    ig_smooth_spatial_3tap(sp, sp, 4u, 0.5f); /* in-place! */
    CHECK(feq(sp[0], 0.25f, 1e-5f) && feq(sp[1], 0.50f, 1e-5f) &&
          feq(sp[2], 0.25f, 1e-5f) && feq(sp[3], 0.00f, 1e-5f),
          "ig_smooth_spatial_3tap: exact 0.25/0.5/0.25 kernel works in-place");

    /* B. NaN / Inf / dt <= 0 safety */
    const float nan_v = strtof("NAN", NULL);
    const float inf_v = strtof("INF", NULL);
    ig_smooth_val_t safe_s;
    ig_smooth_val_init(&safe_s, 0.42f);
    CHECK(feq(ig_smooth_step(&safe_s, nan_v, 0.016f, NULL), 0.42f, 1e-5f) &&
          feq(ig_smooth_step(&safe_s, 0.9f,  0.0f,   NULL), 0.42f, 1e-5f) &&
          feq(ig_smooth_step(&safe_s, 0.9f,  -0.5f,  NULL), 0.42f, 1e-5f) &&
          feq(ig_smooth_step(&safe_s, inf_v, nan_v,  NULL), 0.42f, 1e-5f) &&
          isfinite(safe_s.value),
          "ig_smooth: NaN, Inf, dt == 0, and dt < 0 never corrupt state");

    ig_peak_hold_t safe_p;
    ig_peak_hold_init(&safe_p, 0.5f);
    CHECK(feq(ig_peak_hold_step(&safe_p, nan_v, 0.016f, NULL), 0.5f, 1e-5f) &&
          feq(ig_peak_hold_step(&safe_p, 0.0f,  0.0f,   NULL), 0.5f, 1e-5f) &&
          isfinite(safe_p.peak),
          "ig_peak_hold: NaN and dt == 0 leave peak intact and finite");

    /* C. Monotonic phase integrator: bass drops 1.0 -> 0.0 never reverses phase */
    float phase = 0.0f;
    float unwrapped = 0.0f;
    float prev_p = 0.0f;
    bool monotonic_ok = true;
    for (int f = 0; f < 300; f++) {
        float bass = (f < 100) ? 1.0f : (f < 150 ? 0.0f : 0.6f);
        float p = ig_phase_step(&phase, 1.0f / 60.0f, 0.8f, bass, 2.5f, IG_SMOOTH_TWO_PI);
        float delta = p - prev_p;
        if (delta < 0.0f) delta += IG_SMOOTH_TWO_PI; /* wrap */
        if (delta <= 0.0f || delta > 0.5f) monotonic_ok = false;
        unwrapped += delta;
        prev_p = p;
    }
    CHECK(monotonic_ok && unwrapped > 6.0f && phase >= 0.0f && phase < IG_SMOOTH_TWO_PI,
          "ig_phase_step: strictly monotonic forward phase when bass drops 1.0 -> 0.0");

    ig_phase_accum_t acc;
    ig_phase_accum_init(&acc, 1.0f, 2.0f, IG_SMOOTH_TWO_PI);
    float a1 = ig_phase_accum_step(&acc, 0.05f, 1.0f); /* +0.15 rad */
    float a2 = ig_phase_accum_step(&acc, 0.05f, -5.0f); /* negative mod clamped to 0 -> +0.05 rad */
    float a3 = ig_phase_accum_step(&acc, nan_v, 1.0f);  /* NaN dt ignored */
    CHECK(feq(a1, 0.15f, 1e-5f) && feq(a2, 0.20f, 1e-5f) && feq(a3, 0.20f, 1e-5f),
          "ig_phase_accum: clamps negative modulation, stays monotonic, ignores NaN dt");

    /* Default wrap_period_rad <= 0 -> 2*pi, plus extreme overflow non-NaN guard */
    float p_def = 6.0f;
    float p_wrapped = ig_phase_step(&p_def, 0.10f, 10.0f, 0.0f, 0.0f, 0.0f);
    CHECK(p_wrapped >= 0.0f && p_wrapped < IG_SMOOTH_TWO_PI &&
          feq(p_wrapped, fmodf(7.0f, IG_SMOOTH_TWO_PI), 1e-4f),
          "ig_phase_step: wrap_period_rad <= 0 defaults to IG_SMOOTH_TWO_PI");

    float p_ovf = 1.25f;
    float p_after_ovf = ig_phase_step(&p_ovf, 0.05f, 1.0f, 1e38f, 1e38f, IG_SMOOTH_TWO_PI);
    CHECK(isfinite(p_after_ovf) && feq(p_after_ovf, 1.25f, 1e-5f),
          "ig_phase_step: guards float overflow so phase never becomes NaN");
}

/* ==================== 2. Context Menu Trigger Toggle & Anchor Survival ==================== */

typedef struct {
    ig_win_t  win;
    ig_node_t btn;
    int       item_clicks;
    int       last_row;
} menu_test_ud_t;

static void on_menu_action(ig_ctx_t *ctx, void *ud) {
    (void)ctx;
    menu_test_ud_t *u = (menu_test_ud_t *)ud;
    u->item_clicks++;
}

static void on_trigger_click(ig_ev_t *ev, void *ud) {
    menu_test_ud_t *u = (menu_test_ud_t *)ud;
    ig_context_menu_t *menu = ig_win_menu(ev->ctx, u->win);
    ig_menu_item_t items[2] = {
        { .label = "Start radio", .on_select = on_menu_action, .ud = u },
        { .label = "Add to queue", .on_select = on_menu_action, .ud = u },
    };
    ig_context_menu_open_at_node(menu, u->btn, items, 2u);
}

static void click_center(ig_ctx_t *ctx, ig_win_t win, ig_node_t node, uint64_t *t) {
    ig_rect_t r = ig_node_rect(ctx, node);
    float cx = r.x + r.w * 0.5f;
    float cy = r.y + r.h * 0.5f;
    *t += 20u;
    ig_input_pointer_move(ctx, win, cx, cy, *t);
    *t += 10u;
    ig_input_pointer_down(ctx, win, cx, cy, IG_MOUSE_LEFT, *t);
    *t += 10u;
    ig_input_pointer_up(ctx, win, cx, cy, IG_MOUSE_LEFT, *t);
    ig_layout_solve(ctx, win);
}

static void test_context_menu_toggle_and_anchor_survival(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "MenuTest", 640.0f, 480.0f, 1.0f);

    menu_test_ud_t u1 = { .win = win, .last_row = 1 };
    menu_test_ud_t u2 = { .win = win, .last_row = 2 };
    ig_node_t row1 = IG_NODE_NULL, row2 = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        ig_node_t col = ig_build_col(ctx, &(ig_col_t){
            .gap = ig_rem(1.0f), .pad = ig_pad_rem(2.0f), .w = ig_pct(100.0f),
        });
        ig_builder_push(ctx, col);
        {
            row1 = ig_build_row(ctx, &(ig_row_t){
                .gap = ig_rem(1.0f), .align_y = IG_CENTER, .w = ig_pct(100.0f),
            });
            ig_builder_push(ctx, row1);
            ig_build_text(ctx, "Track One", NULL);
            ig_build_spacer(ctx);
            u1.btn = ig_build_icon_button_plain_(ctx, &(ig_icon_btn_t){
                .icon = IG_ICON_MORE_VERT, .a11y_label = "Track 1 options",
                .on_click = on_trigger_click, .ud = &u1,
            });
            ig_builder_pop(ctx);

            /* Spacer pushes row2 well away from (0, 0) for anchor survival verification */
            ig_build_box(ctx, &(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_rem(8.0f) },
            });

            row2 = ig_build_row(ctx, &(ig_row_t){
                .gap = ig_rem(1.0f), .align_y = IG_CENTER, .w = ig_pct(100.0f),
            });
            ig_builder_push(ctx, row2);
            ig_build_text(ctx, "Track Two", NULL);
            ig_build_spacer(ctx);
            u2.btn = ig_build_icon_button_plain_(ctx, &(ig_icon_btn_t){
                .icon = IG_ICON_MORE_VERT, .a11y_label = "Track 2 options",
                .on_click = on_trigger_click, .ud = &u2,
            });
            ig_builder_pop(ctx);
        }
        ig_builder_pop(ctx);
    }
    (void)row1;
    ig_layout_solve(ctx, win);

    ig_context_menu_t *menu = ig_win_menu(ctx, win);
    uint64_t t = 1000u;

    /* 1. Click #1 on btn1 -> opens */
    click_center(ctx, win, u1.btn, &t);
    CHECK(ig_context_menu_is_open(menu),
          "cmenu toggle: click #1 on trigger button opens context menu");

    /* 2. Click #2 on SAME btn1 -> closes cleanly with 0 reopen flicker! */
    click_center(ctx, win, u1.btn, &t);
    CHECK(!ig_context_menu_is_open(menu),
          "cmenu toggle: click #2 on same trigger closes cleanly (0 reopen flicker)");

    /* 3. Click #3 on SAME btn1 -> opens again cleanly! */
    click_center(ctx, win, u1.btn, &t);
    CHECK(ig_context_menu_is_open(menu),
          "cmenu toggle: click #3 on same trigger opens cleanly again");

    /* 4. Aborted drag on open trigger + POINTER_CANCEL never leave suppressed_anchor latched */
    {
        ig_rect_t r1 = ig_node_rect(ctx, u1.btn);
        float r1x = r1.x + r1.w * 0.5f;
        float r1y = r1.y + r1.h * 0.5f;
        t += 20u;
        ig_input_pointer_move(ctx, win, r1x, r1y, t);
        t += 10u;
        ig_input_pointer_down(ctx, win, r1x, r1y, IG_MOUSE_LEFT, t);
        t += 10u;
        ig_input_pointer_move(ctx, win, 10.0f, 10.0f, t);
        t += 10u;
        ig_input_pointer_up(ctx, win, 10.0f, 10.0f, IG_MOUSE_LEFT, t);
        ig_layout_solve(ctx, win);
        CHECK(!ig_context_menu_is_open(menu),
              "cmenu toggle: pointer-down on trigger + release outside closes menu");

        /* Immediate programmatic open after aborted drag MUST succeed (suppressed_anchor cleared!) */
        ig_menu_item_t prog_items[1] = {
            { .label = "Quick Action", .on_select = on_menu_action, .ud = &u1 },
        };
        ig_context_menu_open_at_node(menu, u1.btn, prog_items, 1u);
        ig_layout_solve(ctx, win);
        CHECK(ig_context_menu_is_open(menu),
              "cmenu toggle: programmatic open immediately after aborted drag succeeds");

        /* Aborted off-window drag (-50, -50) -> immediate programmatic open MUST also succeed */
        t += 20u;
        ig_input_pointer_move(ctx, win, r1x, r1y, t);
        t += 10u;
        ig_input_pointer_down(ctx, win, r1x, r1y, IG_MOUSE_LEFT, t);
        t += 10u;
        ig_input_pointer_up(ctx, win, -50.0f, -50.0f, IG_MOUSE_LEFT, t);
        ig_layout_solve(ctx, win);
        CHECK(!ig_context_menu_is_open(menu),
              "cmenu toggle: off-window aborted drag closes open menu");
        ig_context_menu_open_at_node(menu, u1.btn, prog_items, 1u);
        ig_layout_solve(ctx, win);
        CHECK(ig_context_menu_is_open(menu),
              "cmenu toggle: programmatic open after off-window aborted drag succeeds");

        /* POINTER_CANCEL during trigger press -> keyboard Enter opens cleanly on first press */
        t += 20u;
        ig_input_pointer_move(ctx, win, r1x, r1y, t);
        t += 10u;
        ig_input_pointer_down(ctx, win, r1x, r1y, IG_MOUSE_LEFT, t);
        ig_input_pointer_cancel(ctx, win);
        ig_layout_solve(ctx, win);
        CHECK(!ig_context_menu_is_open(menu),
              "cmenu toggle: POINTER_CANCEL after trigger press leaves menu closed");
        ig_focus_set(ctx, u1.btn);
        t += 20u;
        ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, t);
        t += 10u;
        ig_input_key(ctx, win, IG_KEY_ENTER, 0u, false, t);
        ig_layout_solve(ctx, win);
        CHECK(ig_context_menu_is_open(menu),
              "cmenu toggle: keyboard Enter opens cleanly after POINTER_CANCEL on trigger");
    }

    /* 5. Clicking DIFFERENT row's trigger (btn2) switches directly to btn2's menu */
    click_center(ctx, win, u2.btn, &t);
    CHECK(ig_context_menu_is_open(menu),
          "cmenu toggle: clicking different row trigger switches cleanly to new menu");

    /* 6. Keyboard trigger toggle (Enter on focused btn2 while menu open -> closes; Enter -> opens) */
    ig_focus_set(ctx, u2.btn);
    t += 20u;
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, t);
    t += 10u;
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, false, t);
    ig_layout_solve(ctx, win);
    CHECK(!ig_context_menu_is_open(menu),
          "cmenu toggle: keyboard Enter on active trigger toggles menu closed");

    t += 20u;
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, t);
    t += 10u;
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, false, t);
    ig_layout_solve(ctx, win);
    CHECK(ig_context_menu_is_open(menu),
          "cmenu toggle: keyboard Enter on trigger re-opens menu cleanly");

    /* 7. Anchor survival: destroy row2 while menu anchored at u2.btn is open */
    ig_node_t panel_before = IG_NODE_NULL;
    ig_rect_t panel_rect_before = { 0 };
    /* Find open menu panel via hit-test or win_root's last child (panel appended to win_root) */
    {
        uint32_t widx = 0u;
        ig_node_resolve(ctx, ig_win_root(ctx, win), &widx);
        uint32_t last_c = ctx->nodes.last_child[widx];
        panel_before = ig_node_from_idx(ctx, last_c);
        panel_rect_before = ig_node_rect(ctx, panel_before);
    }
    CHECK(panel_rect_before.x > 50.0f && panel_rect_before.y > 100.0f,
          "anchor survival: initial menu positioned near row2 well away from (0, 0)");

    ig_node_destroy(ctx, row2);
    ig_layout_solve(ctx, win);
    ig_rect_t panel_rect_after = ig_node_rect(ctx, panel_before);
    CHECK(ig_context_menu_is_open(menu) &&
          feq(panel_rect_after.x, panel_rect_before.x, 1.0f) &&
          feq(panel_rect_after.y, panel_rect_before.y, 1.0f),
          "anchor survival: destroying anchor row keeps open menu at last rect (NOT (0, 0))");

    /* Clicking first menu item while anchor is destroyed invokes action & closes with 0 UAF */
    {
        uint32_t pidx = 0u;
        ig_node_resolve(ctx, panel_before, &pidx);
        uint32_t first_item_idx = ctx->nodes.first_child[pidx];
        ig_node_t first_item = ig_node_from_idx(ctx, first_item_idx);
        click_center(ctx, win, first_item, &t);
    }
    CHECK(!ig_context_menu_is_open(menu) && u2.item_clicks == 1,
          "anchor survival: clicking menu item after anchor destroy fires callback & closes cleanly");

    /* Also test outside-click dismissal after anchor destroy (using row1/u1.btn) */
    click_center(ctx, win, u1.btn, &t);
    CHECK(ig_context_menu_is_open(menu), "anchor survival: reopen on row1");
    ig_node_destroy(ctx, row1);
    ig_layout_solve(ctx, win);
    t += 20u;
    ig_input_pointer_move(ctx, win, 5.0f, 5.0f, t);
    t += 10u;
    ig_input_pointer_down(ctx, win, 5.0f, 5.0f, IG_MOUSE_LEFT, t);
    t += 10u;
    ig_input_pointer_up(ctx, win, 5.0f, 5.0f, IG_MOUSE_LEFT, t);
    ig_layout_solve(ctx, win);
    CHECK(!ig_context_menu_is_open(menu),
          "anchor survival: outside click dismisses menu cleanly after anchor destroy (0 ASan UAF)");

    ig_ctx_destroy(ctx);
}

/* ==================== 2b. Declarative .on_right_click & .menu_items Toggle ==================== */

static void on_box_right_click(ig_ev_t *ev, void *ud) {
    menu_test_ud_t *u = (menu_test_ud_t *)ud;
    ig_context_menu_t *menu = ig_win_menu(ev->ctx, u->win);
    ig_menu_item_t items[2] = {
        { .label = "Play next", .on_select = on_menu_action, .ud = u },
        { .label = "Copy link", .on_select = on_menu_action, .ud = u },
    };
    ig_context_menu_open_at_node(menu, u->btn, items, 2u);
    ev->prevent_default  = true;
    ev->stop_propagation = true;
}

static void test_context_menu_right_click_and_menu_items_toggle(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "RightClickMenuTest", 640.0f, 480.0f, 1.0f);

    menu_test_ud_t u_rc = { .win = win, .last_row = 1 };
    menu_test_ud_t u_mi = { .win = win, .last_row = 2 };
    ig_menu_item_t decl_items[2] = {
        { .label = "Queue album", .on_select = on_menu_action, .ud = &u_mi },
        { .label = "Open artist", .on_select = on_menu_action, .ud = &u_mi },
    };

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        ig_node_t col = ig_build_col(ctx, &(ig_col_t){
            .gap = ig_rem(1.0f), .pad = ig_pad_rem(1.5f), .w = ig_pct(100.0f),
        });
        ig_builder_push(ctx, col);
        {
            u_rc.btn = ig_build_box(ctx, &(ig_box_t){
                .layout = { .w = ig_rem(16.0f), .h = ig_rem(2.5f), .pad = ig_pad_rem(0.5f) },
                .interactive    = true,
                .on_right_click = on_box_right_click,
                .ud             = &u_rc,
                .a11y_label     = "Custom right-click row",
            });
            u_mi.btn = ig_build_box(ctx, &(ig_box_t){
                .layout = { .w = ig_rem(16.0f), .h = ig_rem(2.5f), .pad = ig_pad_rem(0.5f) },
                .interactive = true,
                .menu_items  = decl_items,
                .menu_count  = 2u,
                .a11y_label  = "Declarative menu_items row",
            });
        }
        ig_builder_pop(ctx);
    }
    ig_layout_solve(ctx, win);

    ig_context_menu_t *menu = ig_win_menu(ctx, win);
    uint64_t t = 5000u;

    /* A. Explicit .on_right_click: right-click opens + Shift+F10 toggles closed/open */
    {
        ig_rect_t r = ig_node_rect(ctx, u_rc.btn);
        t += 20u;
        bool handled = ig_input_context_menu(ctx, win, r.x + r.w * 0.5f, r.y + r.h * 0.5f, 0u, t);
        ig_layout_solve(ctx, win);
        CHECK(handled && ig_context_menu_is_open(menu),
              "on_right_click: right-click opens anchored context menu");

        /* Focus box and press Shift+F10 -> toggles closed */
        ig_focus_set(ctx, u_rc.btn);
        t += 20u;
        ig_input_key(ctx, win, IG_KEY_F10, IG_MOD_SHIFT, true, t);
        t += 10u;
        ig_input_key(ctx, win, IG_KEY_F10, IG_MOD_SHIFT, false, t);
        ig_layout_solve(ctx, win);
        CHECK(!ig_context_menu_is_open(menu),
              "on_right_click: Shift+F10 on open anchored box toggles menu closed");

        /* Shift+F10 again -> re-opens cleanly */
        t += 20u;
        ig_input_key(ctx, win, IG_KEY_F10, IG_MOD_SHIFT, true, t);
        t += 10u;
        ig_input_key(ctx, win, IG_KEY_F10, IG_MOD_SHIFT, false, t);
        ig_layout_solve(ctx, win);
        CHECK(ig_context_menu_is_open(menu),
              "on_right_click: second Shift+F10 re-opens anchored menu");
        ig_context_menu_close(menu);
    }

    /* B. Declarative .menu_items: right-click opens + Shift+F10 #1 open / #2 close */
    {
        ig_rect_t r = ig_node_rect(ctx, u_mi.btn);
        t += 20u;
        bool handled = ig_input_context_menu(ctx, win, r.x + r.w * 0.5f, r.y + r.h * 0.5f, 0u, t);
        ig_layout_solve(ctx, win);
        CHECK(handled && ig_context_menu_is_open(menu),
              "menu_items: right-click opens declarative context menu");
        ig_context_menu_close(menu);

        ig_focus_set(ctx, u_mi.btn);
        t += 20u;
        ig_input_key(ctx, win, IG_KEY_F10, IG_MOD_SHIFT, true, t);
        t += 10u;
        ig_input_key(ctx, win, IG_KEY_F10, IG_MOD_SHIFT, false, t);
        ig_layout_solve(ctx, win);
        CHECK(ig_context_menu_is_open(menu),
              "menu_items: Shift+F10 #1 opens anchored declarative context menu");

        t += 20u;
        ig_input_key(ctx, win, IG_KEY_F10, IG_MOD_SHIFT, true, t);
        t += 10u;
        ig_input_key(ctx, win, IG_KEY_F10, IG_MOD_SHIFT, false, t);
        ig_layout_solve(ctx, win);
        CHECK(!ig_context_menu_is_open(menu),
              "menu_items: Shift+F10 #2 on same node toggles declarative menu closed");
    }

    ig_ctx_destroy(ctx);
}

/* ==================== 3. Keyed & Active Toast Deduplication ==================== */

static void test_toast_dedup_and_remount_watermark(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win1 = ig_win_create(ctx, "ToastWin1", 640.0f, 480.0f, 1.0f);
    ig_layout_solve(ctx, win1);
    ig_timers_tick(ctx, 1000u);

    ig_toast_mgr_t *mgr1 = ig_win_toasts(ctx, win1);

    /* A. Identical active toasts in same frame deduplicate in-place (active_count == 1) */
    ig_toast_push(mgr1, "Starting radio", IG_TONE_ACCENT, 1000u);
    ig_toast_push(mgr1, "Starting radio", IG_TONE_ACCENT, 1000u);
    CHECK(ig_toast_active_count(mgr1) == 1u,
          "toast dedup: two identical active toasts in same frame keep active_count == 1");

    /* Timer refresh on duplicate: advance 600ms, re-push 1000ms -> still alive at t=2200ms */
    ig_timers_tick(ctx, 1600u);
    ig_toast_push(mgr1, "Starting radio", IG_TONE_ACCENT, 1000u);
    CHECK(ig_toast_active_count(mgr1) == 1u,
          "toast dedup: re-pushing identical active toast keeps active_count == 1");
    ig_timers_tick(ctx, 2200u);
    CHECK(ig_toast_active_count(mgr1) == 1u,
          "toast dedup: duplicate push refreshed active toast timer past original 2000ms expiry");

    /* Different tone is distinct */
    ig_toast_push(mgr1, "Starting radio", IG_TONE_DANGER, 1000u);
    CHECK(ig_toast_active_count(mgr1) == 2u,
          "toast dedup: same message with different tone shows as distinct toast");

    /* Let both expire */
    ig_timers_tick(ctx, 4000u);
    CHECK(ig_toast_active_count(mgr1) == 0u,
          "toast dedup: toasts expire cleanly after duration");

    /* B. Keyed toast watermark survives window destroy + recreate on same ig_ctx_t */
    bool ok42_first = ig_toast_push_keyed(mgr1, 42u, "Starting radio", IG_TONE_ACCENT, 2000u);
    bool ok42_dup   = ig_toast_push_keyed(mgr1, 42u, "Starting radio", IG_TONE_ACCENT, 2000u);
    CHECK(ok42_first && !ok42_dup && ig_toast_active_count(mgr1) == 1u,
          "toast keyed: event_key=42 shows once and suppresses immediate duplicate");

    ig_win_destroy(ctx, win1);
    ig_win_t win2 = ig_win_create(ctx, "ToastWin2", 640.0f, 480.0f, 1.0f);
    ig_layout_solve(ctx, win2);
    ig_toast_mgr_t *mgr2 = ig_win_toasts(ctx, win2);

    bool ok42_replay = ig_toast_push_keyed(mgr2, 42u, "Starting radio", IG_TONE_ACCENT, 2000u);
    CHECK(!ok42_replay && ig_toast_active_count(mgr2) == 0u,
          "toast keyed: event_key=42 returns false after window remount (0 stale toast replay)");

    bool ok43_new = ig_toast_push_keyed(mgr2, 43u, "Queued next track", IG_TONE_SUCCESS, 2000u);
    CHECK(ok43_new && ig_toast_active_count(mgr2) == 1u,
          "toast keyed: fresh event_key=43 displays normally on recreated window");

    /* Ring wraparound safety (> 64 keys) */
    bool ring_ok = true;
    for (uint64_t k = 100u; k < 170u; k++) {
        char buf[32];
        snprintf(buf, sizeof(buf), "Toast %llu", (unsigned long long)k);
        if (!ig_toast_push_keyed(mgr2, k, buf, IG_TONE_MUTED, 500u)) ring_ok = false;
    }
    bool recent_suppressed = !ig_toast_push_keyed(mgr2, 169u, "Toast 169", IG_TONE_MUTED, 500u);
    CHECK(ring_ok && recent_suppressed,
          "toast keyed: 64-slot ring wraps cleanly and suppresses recent keys");

    ig_ctx_destroy(ctx);
}

int main(void) {
    test_smooth_dt_invariance_and_peaks();
    test_smooth_packet_slewing_spatial_safety_and_phase();
    test_context_menu_toggle_and_anchor_survival();
    test_context_menu_right_click_and_menu_items_toggle();
    test_toast_dedup_and_remount_watermark();

    printf("test_v5_m5_smooth_menus: %d passed, %d failed\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
