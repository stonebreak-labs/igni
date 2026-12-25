/*
 * tests/test_v5_m3_input.c — v0.5.0-M3 Items 22 & 23 Pure-C11 Input & Gesture Suite
 *
 * Verifies:
 *   1. 0 B hot_slab invariant (sizeof(ig_layout_hot_t) == 64, sizeof(ig_style_hot_t) == 40).
 *   2. Discrete mouse v120 vs smooth 120 Hz touchpad ig_wheel_stepper_t (0-lag mouse steps,
 *      smooth pixel accumulation, instant sign-reversal reset, >250ms pause reset).
 *   3. Core gesture recognizers: ig_drag_gesture_t (slop, X/Y auto axis-lock, fling velocity,
 *      IG_EV_POINTER_CANCEL abort), ig_long_press_t (450ms fire vs slop cancel vs cancel),
 *      ig_pinch_gesture_t (2-finger centroid, pan delta, scale factor & ig_viewport_zoom_at).
 *   4. Normalized single-character IG_KEY_CHAR + ev->text + punctuation ig_keymap_t chords
 *      ("/", "?", "Ctrl+/", "[", "]", ",", ".", "+", "-").
 *   5. Universal ev->click_count (1/2/3) across POINTER_DOWN/UP/CLICK/DBLCLICK/TRIPLECLICK
 *      + declarative .on_double_click / IG_EV_DOUBLE_CLICK (timing <=400ms & slop <=6px).
 *   6. First-class IG_EV_POINTER_CANCEL aborting in-flight slider scrub (no on_commit),
 *      button press (no on_click), IG_DND_LIST drag (ghost dismissed, order preserved),
 *      split pane sash drag, and IG_CANVAS_2D pan cleanly with zero leaked capture.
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

/* ==================== 1. Hot-Slab & Wheel v120 + Stepper ==================== */

typedef struct {
    ig_wheel_stepper_t stepper;
    int32_t            total_steps;
    int32_t            last_step;
    int32_t            last_ev_steps;
    int32_t            last_v120_y;
    ig_wheel_source_t  last_source;
    int                events;
} wheel_probe_t;

static void on_wheel_probe(ig_ev_t *ev, void *ud) {
    wheel_probe_t *p = (wheel_probe_t *)ud;
    p->events++;
    p->last_ev_steps = ev->wheel_steps;
    p->last_v120_y   = ev->wheel_v120_y;
    p->last_source   = ev->wheel_source;
    p->last_step     = ig_wheel_stepper_feed(&p->stepper, ev);
    p->total_steps  += p->last_step;
    ev->prevent_default = true;
}

static void test_wheel_v120_and_stepper(void) {
    CHECK(sizeof(ig_layout_hot_t) == 64u, "hot_slab invariant: sizeof(ig_layout_hot_t) == 64");
    CHECK(sizeof(ig_style_hot_t) == 40u,  "hot_slab invariant: sizeof(ig_style_hot_t) == 40");

    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "WheelV120", 400.0f, 300.0f, 1.0f);

    ig_node_t box = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        box = ig_build_box(ctx, &(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_pct(100.0f) }
        });
    }
    ig_layout_solve(ctx, win);

    wheel_probe_t probe;
    memset(&probe, 0, sizeof(probe));
    ig_wheel_stepper_init(&probe.stepper, 48.0f);
    ig_node_on(ctx, box, IG_EV_WHEEL, false, on_wheel_probe, &probe);

    /* 1. Discrete mouse notch (+120 v120) -> immediate +1 step, 0 accumulator lag */
    ig_input_wheel_v120(ctx, win, 200.0f, 150.0f, 0.0f, 90.0f, 0, 120,
                        IG_WHEEL_MOUSE, true, 1000u);
    CHECK(probe.last_source == IG_WHEEL_MOUSE && probe.last_v120_y == 120 &&
          probe.last_ev_steps == 1 && probe.last_step == 1 && probe.total_steps == 1,
          "wheel: discrete +120 mouse notch emits immediate +1 step");

    /* Immediate reverse discrete notch (-120 v120) -> -1 step */
    ig_input_wheel_v120(ctx, win, 200.0f, 150.0f, 0.0f, -90.0f, 0, -120,
                        IG_WHEEL_MOUSE, true, 1016u);
    CHECK(probe.last_ev_steps == -1 && probe.last_step == -1 && probe.total_steps == 0,
          "wheel: discrete -120 mouse notch reverses immediately with 0 lag");

    /* High-res mouse half-notches (+60 + +60 = +120 -> 1 step on 2nd tick) */
    ig_input_wheel_v120(ctx, win, 200.0f, 150.0f, 0.0f, 45.0f, 0, 60,
                        IG_WHEEL_MOUSE, true, 1032u);
    CHECK(probe.last_ev_steps == 0 && probe.last_step == 0,
          "wheel: half-notch +60 v120 holds cleanly until full detent");
    ig_input_wheel_v120(ctx, win, 200.0f, 150.0f, 0.0f, 45.0f, 0, 60,
                        IG_WHEEL_MOUSE, true, 1040u);
    CHECK(probe.last_step == 1 && probe.total_steps == 1,
          "wheel: second +60 v120 completes 1 full detent step");

    /* High-res remainder preservation: +60 + +180 = +240 -> 2 steps with 0 lost remainder */
    probe.total_steps = 0;
    ig_wheel_stepper_reset(&probe.stepper);
    ig_input_wheel_v120(ctx, win, 200.0f, 150.0f, 0.0f, 45.0f, 0, 60,
                        IG_WHEEL_MOUSE, true, 1100u);
    CHECK(probe.last_step == 0 && probe.stepper.accum_v120 == 60,
          "wheel: +60 v120 buffers 60 remainder");
    ig_input_wheel_v120(ctx, win, 200.0f, 150.0f, 0.0f, 135.0f, 0, 180,
                        IG_WHEEL_MOUSE, true, 1116u);
    CHECK(probe.last_step == 2 && probe.total_steps == 2 && probe.stepper.accum_v120 == 0,
          "wheel: +60 + +180 v120 emits 2 steps with 0 lost remainder");
    /* Reverse high-res: -180 -> -1 (rem -60), then -60 -> -1 (rem 0) */
    ig_input_wheel_v120(ctx, win, 200.0f, 150.0f, 0.0f, -135.0f, 0, -180,
                        IG_WHEEL_MOUSE, true, 1132u);
    CHECK(probe.last_step == -1 && probe.stepper.accum_v120 == -60,
          "wheel: -180 v120 emits -1 and keeps -60 sub-notch remainder");
    ig_input_wheel_v120(ctx, win, 200.0f, 150.0f, 0.0f, -45.0f, 0, -60,
                        IG_WHEEL_MOUSE, true, 1148u);
    CHECK(probe.last_step == -1 && probe.total_steps == 0 && probe.stepper.accum_v120 == 0,
          "wheel: follow-up -60 v120 completes -2nd step with 0 remainder");

    /* 2. Smooth 120 Hz touchpad stream: 12 frames * 4.0px = 48.0px -> exactly 1 step! */
    probe.total_steps = 0;
    ig_wheel_stepper_reset(&probe.stepper);
    uint64_t t = 2000u;
    int fired_at = -1;
    for (int i = 1; i <= 12; i++) {
        t += 8u; /* 120 Hz */
        ig_input_wheel_v120(ctx, win, 200.0f, 150.0f, 0.0f, 4.0f, 0, 0,
                            IG_WHEEL_TOUCHPAD, false, t);
        CHECK(probe.last_source == IG_WHEEL_TOUCHPAD && probe.last_ev_steps == 0,
              "wheel: touchpad stream reports IG_WHEEL_TOUCHPAD & wheel_steps == 0");
        if (probe.last_step != 0 && fired_at < 0) fired_at = i;
    }
    CHECK(fired_at == 12 && probe.total_steps == 1,
          "wheel: 120 Hz touchpad (12x4px) steps once at threshold 48px without hyper-scroll");

    /* 3. Instant sign-reversal reset: accumulate +40px (below 48px), then reverse -48px */
    t += 8u;
    ig_input_wheel_v120(ctx, win, 200.0f, 150.0f, 0.0f, 40.0f, 0, 0,
                        IG_WHEEL_TOUCHPAD, false, t);
    CHECK(probe.last_step == 0 && feq(probe.stepper.accum_px, 40.0f, 0.01f),
          "wheel: touchpad +40px buffered below 48px threshold");
    t += 8u;
    ig_input_wheel_v120(ctx, win, 200.0f, 150.0f, 0.0f, -48.0f, 0, 0,
                        IG_WHEEL_TOUCHPAD, false, t);
    CHECK(probe.last_step == -1 && feq(probe.stepper.accum_px, 0.0f, 0.01f),
          "wheel: sign reversal resets +40px accumulator immediately so -48px fires -1");

    /* 4. Pause reset (> 250 ms idle gap clears stale partial accumulator) */
    t += 8u;
    ig_input_wheel_v120(ctx, win, 200.0f, 150.0f, 0.0f, 42.0f, 0, 0,
                        IG_WHEEL_TOUCHPAD, false, t);
    CHECK(probe.last_step == 0 && feq(probe.stepper.accum_px, 42.0f, 0.01f),
          "wheel: +42px buffered prior to pause");
    t += 300u; /* > 250ms pause */
    ig_input_wheel_v120(ctx, win, 200.0f, 150.0f, 0.0f, 12.0f, 0, 0,
                        IG_WHEEL_TOUCHPAD, false, t);
    CHECK(probe.last_step == 0 && feq(probe.stepper.accum_px, 12.0f, 0.01f),
          "wheel: >250ms pause resets stale +42px so +12px does not spuriously fire");

    ig_ctx_destroy(ctx);
}

/* ==================== 2. Core Gesture Recognizers ==================== */

static void test_core_gesture_recognizers(void) {
    /* A. ig_drag_gesture_t: slop, X/Y auto axis-lock, rolling fling velocity, cancel */
    {
        ig_drag_gesture_t g;
        ig_drag_gesture_init(&g, 8.0f, IG_AXIS_AUTO);

        ig_ev_t ev;
        memset(&ev, 0, sizeof(ev));
        ev.type = IG_EV_POINTER_DOWN; ev.button = IG_MOUSE_LEFT;
        ev.x = 100.0f; ev.y = 100.0f; ev.time_ms = 1000u;
        CHECK(ig_drag_gesture_on_event(&g, &ev) == IG_GESTURE_PENDING,
              "drag: POINTER_DOWN enters PENDING");

        /* Within 8px slop -> stays PENDING */
        ev.type = IG_EV_POINTER_MOVE; ev.x = 104.0f; ev.y = 101.0f; ev.time_ms = 1010u;
        CHECK(ig_drag_gesture_on_event(&g, &ev) == IG_GESTURE_PENDING,
              "drag: movement inside slop stays PENDING");

        /* Cross slop horizontally -> ACTIVE + IG_AXIS_LOCK_X (dy zeroed!) */
        ev.x = 116.0f; ev.y = 103.0f; ev.time_ms = 1020u;
        CHECK(ig_drag_gesture_on_event(&g, &ev) == IG_GESTURE_ACTIVE &&
              g.locked_axis == IG_AXIS_LOCK_X &&
              feq(g.dx, 16.0f, 0.01f) && feq(g.dy, 0.0f, 0.01f),
              "drag: crossing slop horizontally locks X axis and suppresses dy");

        /* Continue swiping right with vertical drift -> dy stays 0 */
        ev.x = 146.0f; ev.y = 120.0f; ev.time_ms = 1040u;
        CHECK(ig_drag_gesture_on_event(&g, &ev) == IG_GESTURE_ACTIVE &&
              feq(g.dx, 30.0f, 0.01f) && feq(g.dy, 0.0f, 0.01f) &&
              feq(g.total_dx, 46.0f, 0.01f) && feq(g.total_dy, 0.0f, 0.01f),
              "drag: locked X axis tracks total_dx while keeping total_dy == 0");

        /* Release -> ENDED with positive horizontal fling velocity, vy == 0 */
        ev.type = IG_EV_POINTER_UP; ev.x = 186.0f; ev.y = 130.0f; ev.time_ms = 1060u;
        CHECK(ig_drag_gesture_on_event(&g, &ev) == IG_GESTURE_ENDED &&
              g.vx_px_s > 1000.0f && feq(g.vy_px_s, 0.0f, 0.01f),
              "drag: release computes rolling-window fling vx_px_s (>1000 px/s) & vy == 0");

        /* Vertical auto-lock + IG_EV_POINTER_CANCEL abort */
        ig_drag_gesture_reset(&g);
        ev.type = IG_EV_POINTER_DOWN; ev.x = 50.0f; ev.y = 50.0f; ev.time_ms = 2000u;
        (void)ig_drag_gesture_on_event(&g, &ev);
        ev.type = IG_EV_POINTER_MOVE; ev.x = 52.0f; ev.y = 70.0f; ev.time_ms = 2016u;
        CHECK(ig_drag_gesture_on_event(&g, &ev) == IG_GESTURE_ACTIVE &&
              g.locked_axis == IG_AXIS_LOCK_Y && feq(g.dx, 0.0f, 0.01f) && feq(g.dy, 20.0f, 0.01f),
              "drag: vertical drag locks Y axis");
        ev.type = IG_EV_POINTER_CANCEL; ev.time_ms = 2032u;
        CHECK(ig_drag_gesture_on_event(&g, &ev) == IG_GESTURE_CANCELLED &&
              feq(g.vx_px_s, 0.0f, 0.01f) && feq(g.vy_px_s, 0.0f, 0.01f),
              "drag: IG_EV_POINTER_CANCEL aborts drag cleanly with 0 fling velocity");

        /* Secondary mouse button POINTER_DOWN ignored while drag is PENDING/ACTIVE */
        ig_drag_gesture_reset(&g);
        ev.type = IG_EV_POINTER_DOWN; ev.button = IG_MOUSE_LEFT;
        ev.x = 10.0f; ev.y = 10.0f; ev.time_ms = 3000u;
        CHECK(ig_drag_gesture_on_event(&g, &ev) == IG_GESTURE_PENDING,
              "drag: left down starts PENDING");
        ev.button = IG_MOUSE_RIGHT; ev.x = 90.0f; ev.y = 90.0f; ev.time_ms = 3010u;
        CHECK(ig_drag_gesture_on_event(&g, &ev) == IG_GESTURE_PENDING &&
              g.button == IG_MOUSE_LEFT && feq(g.start_x, 10.0f, 0.01f),
              "drag: secondary button POINTER_DOWN ignored while PENDING");
        ev.type = IG_EV_POINTER_MOVE; ev.button = IG_MOUSE_LEFT;
        ev.x = 40.0f; ev.y = 10.0f; ev.time_ms = 3020u;
        CHECK(ig_drag_gesture_on_event(&g, &ev) == IG_GESTURE_ACTIVE,
              "drag: original left drag activates cleanly");
        ev.type = IG_EV_POINTER_DOWN; ev.button = IG_MOUSE_RIGHT;
        ev.x = 200.0f; ev.y = 200.0f; ev.time_ms = 3025u;
        CHECK(ig_drag_gesture_on_event(&g, &ev) == IG_GESTURE_ACTIVE &&
              g.button == IG_MOUSE_LEFT && feq(g.total_dx, 30.0f, 0.01f),
              "drag: secondary button POINTER_DOWN ignored while ACTIVE");

        /* dt == 0 & NaN safety */
        const float nan_v = strtof("NAN", NULL);
        ev.type = IG_EV_POINTER_MOVE; ev.x = nan_v; ev.y = nan_v; ev.time_ms = 3025u;
        CHECK(ig_drag_gesture_on_event(&g, &ev) == IG_GESTURE_ACTIVE &&
              isfinite(g.last_x) && isfinite(g.total_dx),
              "drag: NaN POINTER_MOVE ignored without corrupting state");
        ig_drag_gesture_reset(&g);
        ev.type = IG_EV_POINTER_DOWN; ev.button = IG_MOUSE_LEFT;
        ev.x = nan_v; ev.y = 10.0f; ev.time_ms = 4000u;
        CHECK(ig_drag_gesture_on_event(&g, &ev) == IG_GESTURE_IDLE,
              "drag: NaN POINTER_DOWN ignored");
        ev.x = 20.0f; ev.y = 20.0f; ev.time_ms = 4000u;
        (void)ig_drag_gesture_on_event(&g, &ev);
        ev.type = IG_EV_POINTER_MOVE; ev.x = 60.0f; ev.y = 20.0f; ev.time_ms = 4000u;
        (void)ig_drag_gesture_on_event(&g, &ev);
        ev.type = IG_EV_POINTER_UP; ev.x = 80.0f; ev.y = 20.0f; ev.time_ms = 4000u;
        CHECK(ig_drag_gesture_on_event(&g, &ev) == IG_GESTURE_ENDED &&
              isfinite(g.vx_px_s) && isfinite(g.vy_px_s) &&
              feq(g.vx_px_s, 0.0f, 0.01f) && feq(g.vy_px_s, 0.0f, 0.01f),
              "drag: dt == 0 release ends cleanly with finite 0 fling velocity");
    }

    /* B. ig_long_press_t: 450 ms fire vs slop cancel vs pointer cancel */
    {
        ig_long_press_t lp;
        ig_long_press_init(&lp, 450u, 8.0f);

        ig_ev_t ev;
        memset(&ev, 0, sizeof(ev));
        ev.type = IG_EV_POINTER_DOWN; ev.button = IG_MOUSE_LEFT;
        ev.x = 120.0f; ev.y = 80.0f; ev.time_ms = 1000u;
        CHECK(!ig_long_press_on_event(&lp, &ev) && lp.state == IG_GESTURE_PENDING,
              "long_press: arms on POINTER_DOWN");
        CHECK(!ig_long_press_tick(&lp, 1400u) && !lp.fired,
              "long_press: does not fire before 450ms");
        CHECK(ig_long_press_tick(&lp, 1450u) && lp.fired && lp.state == IG_GESTURE_ACTIVE,
              "long_press: fires cleanly at 450ms");
        CHECK(!ig_long_press_tick(&lp, 1600u),
              "long_press: fires only once per hold");

        /* Movement beyond slop cancels before hold_ms */
        ig_long_press_reset(&lp);
        ev.type = IG_EV_POINTER_DOWN; ev.x = 120.0f; ev.y = 80.0f; ev.time_ms = 2000u;
        (void)ig_long_press_on_event(&lp, &ev);
        ev.type = IG_EV_POINTER_MOVE; ev.x = 135.0f; ev.y = 80.0f; ev.time_ms = 2100u;
        (void)ig_long_press_on_event(&lp, &ev);
        CHECK(lp.state == IG_GESTURE_CANCELLED && !ig_long_press_tick(&lp, 2600u) && !lp.fired,
              "long_press: moving beyond slop cancels hold");

        /* POINTER_CANCEL aborts pending long-press */
        ig_long_press_reset(&lp);
        ev.type = IG_EV_POINTER_DOWN; ev.x = 120.0f; ev.y = 80.0f; ev.time_ms = 3000u;
        (void)ig_long_press_on_event(&lp, &ev);
        ev.type = IG_EV_POINTER_CANCEL; ev.time_ms = 3200u;
        (void)ig_long_press_on_event(&lp, &ev);
        CHECK(lp.state == IG_GESTURE_CANCELLED && !ig_long_press_tick(&lp, 3600u),
              "long_press: POINTER_CANCEL aborts armed hold");

        /* Multi-touch: 2nd finger down cancels single-finger long-press rather than re-arming */
        ig_long_press_reset(&lp);
        CHECK(!ig_long_press_touch_down(&lp, 10, 100.0f, 100.0f, 4000u) && lp.state == IG_GESTURE_PENDING,
              "long_press: 1st touch finger arms PENDING");
        CHECK(!ig_long_press_touch_down(&lp, 11, 140.0f, 100.0f, 4100u) &&
              lp.state == IG_GESTURE_CANCELLED && !lp.fired,
              "long_press: 2nd touch finger cancels PENDING long-press instead of re-arming");
        CHECK(!ig_long_press_tick(&lp, 5000u) && !lp.fired,
              "long_press: cancelled 2-finger hold never fires on tick");
        ig_long_press_touch_up(&lp, 10);
        CHECK(lp.state == IG_GESTURE_IDLE, "long_press: releasing original finger resets to IDLE");
    }

    /* C. ig_pinch_gesture_t: 2-finger centroid, pan delta & scale factor with ig_viewport_2d_t */
    {
        ig_pinch_gesture_t pinch;
        ig_pinch_gesture_init(&pinch);

        CHECK(!ig_pinch_gesture_touch_down(&pinch, 1, 100.0f, 100.0f) && pinch.state == IG_GESTURE_PENDING,
              "pinch: 1st finger enters PENDING");
        CHECK(ig_pinch_gesture_touch_down(&pinch, 2, 200.0f, 100.0f) && pinch.state == IG_GESTURE_ACTIVE &&
              feq(pinch.cx, 150.0f, 0.01f) && feq(pinch.cy, 100.0f, 0.01f) &&
              feq(pinch.dist, 100.0f, 0.01f),
              "pinch: 2nd finger activates with exact centroid (150,100) and dist 100");

        /* Spread finger 2 from 200 -> 300 (dist 100 -> 200, centroid 150 -> 200, scale 2.0x) */
        CHECK(ig_pinch_gesture_touch_move(&pinch, 2, 300.0f, 100.0f) &&
              feq(pinch.cx, 200.0f, 0.01f) && feq(pinch.cy, 100.0f, 0.01f) &&
              feq(pinch.pan_dx, 50.0f, 0.01f) && feq(pinch.pan_dy, 0.0f, 0.01f) &&
              feq(pinch.scale_factor, 2.0f, 0.01f) && feq(pinch.total_scale, 2.0f, 0.01f),
              "pinch: finger spread reports exact centroid, pan_dx=50 & scale_factor=2.0");

        ig_viewport_2d_t vp;
        ig_viewport_2d_init(&vp, 0.25f, 8.0f);
        CHECK(ig_viewport_zoom_at(&vp, pinch.cx, pinch.cy, pinch.scale_factor) &&
              feq(vp.zoom, 2.0f, 0.01f),
              "pinch: feeds ig_viewport_zoom_at cleanly to 2.0x zoom");

        ig_pinch_gesture_touch_up(&pinch, 2);
        CHECK(pinch.state == IG_GESTURE_PENDING, "pinch: lifting 1 finger returns to PENDING");
        ig_pinch_gesture_touch_up(&pinch, 1);
        CHECK(pinch.state == IG_GESTURE_ENDED, "pinch: lifting final finger after active pinch transitions to ENDED");

        /* Single-finger down -> up (never pinched) returns to IDLE, not ENDED */
        ig_pinch_gesture_reset(&pinch);
        (void)ig_pinch_gesture_touch_down(&pinch, 5, 50.0f, 50.0f);
        ig_pinch_gesture_touch_up(&pinch, 5);
        CHECK(pinch.state == IG_GESTURE_IDLE, "pinch: single-finger tap returns to IDLE");

        /* Degenerate dist == 0 & >2 fingers safety */
        ig_pinch_gesture_reset(&pinch);
        (void)ig_pinch_gesture_touch_down(&pinch, 1, 100.0f, 100.0f);
        CHECK(ig_pinch_gesture_touch_down(&pinch, 2, 100.0f, 100.0f) &&
              pinch.state == IG_GESTURE_ACTIVE && feq(pinch.dist, 0.0f, 0.001f),
              "pinch: dist == 0 activates safely without NaN");
        CHECK(!ig_pinch_gesture_touch_down(&pinch, 3, 250.0f, 250.0f) &&
              pinch.state == IG_GESTURE_ACTIVE && pinch.pts[0].id == 1 && pinch.pts[1].id == 2,
              "pinch: 3rd finger ignored without disturbing active 2-finger pair");
        CHECK(ig_pinch_gesture_touch_move(&pinch, 2, 200.0f, 100.0f) &&
              isfinite(pinch.scale_factor) && feq(pinch.scale_factor, 1.0f, 0.001f) &&
              feq(pinch.dist, 100.0f, 0.01f),
              "pinch: expanding from dist == 0 produces finite 1.0x scale then tracks new dist");
        CHECK(ig_pinch_gesture_touch_move(&pinch, 2, 300.0f, 100.0f) &&
              feq(pinch.scale_factor, 2.0f, 0.01f),
              "pinch: subsequent move after dist == 0 yields exact 2.0x scale");
        ig_pinch_gesture_cancel(&pinch);
        CHECK(pinch.state == IG_GESTURE_CANCELLED, "pinch: cancel resets active gesture");
    }
}

/* ==================== 3. Key Character & Punctuation Keymap Parity ==================== */

typedef struct {
    uint32_t last_key;
    uint32_t last_mods;
    char     last_text[32];
    int      key_downs;
    int      cmd_hits[8];
} key_probe_t;

static void on_key_probe(ig_ev_t *ev, void *ud) {
    key_probe_t *p = (key_probe_t *)ud;
    p->key_downs++;
    p->last_key  = ev->key;
    p->last_mods = ev->mods;
    memcpy(p->last_text, ev->text, sizeof(p->last_text));
}

static void on_km_cmd(ig_ctx_t *ctx, uint32_t cmd_id, void *ud) {
    (void)ctx;
    key_probe_t *p = (key_probe_t *)ud;
    if (cmd_id >= 1u && cmd_id <= 8u) p->cmd_hits[cmd_id - 1u]++;
}

static void test_key_char_and_punctuation_keymap(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "KeyCharParity", 400.0f, 300.0f, 1.0f);

    key_probe_t kp;
    memset(&kp, 0, sizeof(kp));
    ig_node_on(ctx, ig_win_root(ctx, win), IG_EV_KEY_DOWN, true, on_key_probe, &kp);

    /* Register punctuation & chord shortcuts */
    ig_keymap_t *km = ig_win_keymap(ctx, win);
    CHECK(km != NULL, "keymap: ig_win_keymap succeeds");
    CHECK(ig_keymap_add(km, &(ig_cmd_spec_t){ .id = 1u, .label = "Quick Find",    .chord = "/",      .on_exec = on_km_cmd, .ud = &kp }), "keymap: add '/'");
    CHECK(ig_keymap_add(km, &(ig_cmd_spec_t){ .id = 2u, .label = "Help Overlay",  .chord = "?",      .on_exec = on_km_cmd, .ud = &kp }), "keymap: add '?'");
    CHECK(ig_keymap_add(km, &(ig_cmd_spec_t){ .id = 3u, .label = "Toggle Comment",.chord = "Ctrl+/", .on_exec = on_km_cmd, .ud = &kp }), "keymap: add 'Ctrl+/'");
    CHECK(ig_keymap_add(km, &(ig_cmd_spec_t){ .id = 4u, .label = "Prev Pane",     .chord = "[",      .on_exec = on_km_cmd, .ud = &kp }), "keymap: add '['");
    CHECK(ig_keymap_add(km, &(ig_cmd_spec_t){ .id = 5u, .label = "Next Pane",     .chord = "]",      .on_exec = on_km_cmd, .ud = &kp }), "keymap: add ']'");
    CHECK(ig_keymap_add(km, &(ig_cmd_spec_t){ .id = 6u, .label = "Zoom In",       .chord = "+",      .on_exec = on_km_cmd, .ud = &kp }), "keymap: add '+'");
    CHECK(ig_keymap_add(km, &(ig_cmd_spec_t){ .id = 7u, .label = "Zoom Out",      .chord = "-",      .on_exec = on_km_cmd, .ud = &kp }), "keymap: add '-'");
    CHECK(ig_keymap_add(km, &(ig_cmd_spec_t){ .id = 8u, .label = "Settings",      .chord = "Ctrl+,", .on_exec = on_km_cmd, .ud = &kp }), "keymap: add 'Ctrl+,'");

    /* Verify ev->key + ev->text + keymap match across punctuation & shifted chars */
    ig_input_key(ctx, win, IG_KEY_CHAR + (uint32_t)'/', 0u, true, 100u);
    CHECK(kp.last_key == IG_KEY_CHAR + (uint32_t)'/' && strcmp(kp.last_text, "/") == 0 && kp.cmd_hits[0] == 1,
          "key: '/' populates ev->text=\"/\" and triggers '/' keymap");

    ig_input_key(ctx, win, IG_KEY_CHAR + (uint32_t)'?', IG_MOD_SHIFT, true, 110u);
    CHECK(strcmp(kp.last_text, "?") == 0 && kp.cmd_hits[1] == 1,
          "key: Shift+'?' populates ev->text=\"?\" and matches '?' keymap");

    ig_input_key(ctx, win, IG_KEY_CHAR + (uint32_t)'/', IG_MOD_CTRL, true, 120u);
    CHECK(strcmp(kp.last_text, "/") == 0 && kp.cmd_hits[2] == 1,
          "key: Ctrl+'/' populates ev->text=\"/\" and matches 'Ctrl+/' keymap");

    ig_input_key(ctx, win, IG_KEY_CHAR + (uint32_t)'[', 0u, true, 130u);
    ig_input_key(ctx, win, IG_KEY_CHAR + (uint32_t)']', 0u, true, 140u);
    CHECK(kp.cmd_hits[3] == 1 && kp.cmd_hits[4] == 1 && strcmp(kp.last_text, "]") == 0,
          "key: '[' and ']' populate ev->text and trigger keymap");

    ig_input_key(ctx, win, IG_KEY_PLUS, 0u, true, 150u);
    CHECK(strcmp(kp.last_text, "+") == 0 && kp.cmd_hits[5] == 1,
          "key: IG_KEY_PLUS populates ev->text=\"+\" and triggers '+' keymap");

    ig_input_key(ctx, win, IG_KEY_MINUS, 0u, true, 160u);
    CHECK(strcmp(kp.last_text, "-") == 0 && kp.cmd_hits[6] == 1,
          "key: IG_KEY_MINUS populates ev->text=\"-\" and triggers '-' keymap");

    ig_input_key_ex(ctx, win, IG_KEY_NONE, IG_MOD_CTRL, true, ",", 170u);
    CHECK(kp.last_key == IG_KEY_CHAR + (uint32_t)',' && strcmp(kp.last_text, ",") == 0 && kp.cmd_hits[7] == 1,
          "key: ig_input_key_ex normalizes UTF-8 ',' with IG_KEY_NONE into IG_KEY_CHAR+','");

    ig_input_key_ex(ctx, win, IG_KEY_NONE, 0u, true, " ", 180u);
    CHECK(kp.last_key == IG_KEY_SPACE && strcmp(kp.last_text, " ") == 0,
          "key: ig_input_key_ex normalizes single space \" \" into IG_KEY_SPACE");

    ig_ctx_destroy(ctx);
}

/* ==================== 4. Universal Multi-Click & .on_double_click ==================== */

typedef struct {
    int     downs;
    int     clicks;
    int     dbls;
    int     triples;
    int     decl_dbls;
    uint8_t down_counts[8];
    uint8_t click_counts[8];
} click_probe_t;

static void on_mc_down(ig_ev_t *ev, void *ud) {
    click_probe_t *p = (click_probe_t *)ud;
    if (p->downs < 8) p->down_counts[p->downs] = ev->click_count;
    p->downs++;
}
static void on_mc_click(ig_ev_t *ev, void *ud) {
    click_probe_t *p = (click_probe_t *)ud;
    if (p->clicks < 8) p->click_counts[p->clicks] = ev->click_count;
    p->clicks++;
}
static void on_mc_dbl(ig_ev_t *ev, void *ud) {
    (void)ev;
    ((click_probe_t *)ud)->dbls++;
}
static void on_mc_triple(ig_ev_t *ev, void *ud) {
    (void)ev;
    ((click_probe_t *)ud)->triples++;
}
static void on_mc_decl_dbl(ig_ev_t *ev, void *ud) {
    (void)ev;
    ((click_probe_t *)ud)->decl_dbls++;
}

static void test_universal_multiclick(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "MultiClick", 400.0f, 300.0f, 1.0f);

    click_probe_t cp;
    memset(&cp, 0, sizeof(cp));

    ig_node_t card = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        card = ig_build_box(ctx, &(ig_box_t){
            .layout          = { .w = ig_rem(14.0f), .h = ig_rem(5.5f) },
            .interactive     = true,
            .on_double_click = on_mc_decl_dbl,
            .ud              = &cp,
        });
    }
    ig_node_on(ctx, card, IG_EV_POINTER_DOWN, false, on_mc_down,   &cp);
    ig_node_on(ctx, card, IG_EV_CLICK,        false, on_mc_click,  &cp);
    ig_node_on(ctx, card, IG_EV_DOUBLE_CLICK, false, on_mc_dbl,    &cp);
    ig_node_on(ctx, card, IG_EV_TRIPLECLICK,  false, on_mc_triple, &cp);
    ig_layout_solve(ctx, win);

    ig_rect_t r = ig_node_rect(ctx, card);
    float cx = r.x + r.w * 0.5f, cy = r.y + r.h * 0.5f;

    /* 3 rapid clicks within 400ms & <= 6px -> click_count 1, 2, 3 */
    ig_input_pointer_down(ctx, win, cx, cy, IG_MOUSE_LEFT, 100u);
    ig_input_pointer_up(ctx, win, cx, cy, IG_MOUSE_LEFT, 120u);
    ig_input_pointer_down(ctx, win, cx + 2.0f, cy + 2.0f, IG_MOUSE_LEFT, 220u);
    ig_input_pointer_up(ctx, win, cx + 2.0f, cy + 2.0f, IG_MOUSE_LEFT, 240u);
    ig_input_pointer_down(ctx, win, cx + 1.0f, cy + 1.0f, IG_MOUSE_LEFT, 360u);
    ig_input_pointer_up(ctx, win, cx + 1.0f, cy + 1.0f, IG_MOUSE_LEFT, 380u);

    CHECK(cp.clicks == 3 && cp.dbls == 1 && cp.decl_dbls == 1 && cp.triples == 1,
          "multiclick: 3 rapid clicks dispatch 3 CLICKs, 1 DBLCLICK + .on_double_click, 1 TRIPLECLICK");
    CHECK(cp.down_counts[0] == 1u && cp.down_counts[1] == 2u && cp.down_counts[2] == 3u,
          "multiclick: POINTER_DOWN carries click_count 1, 2, 3");
    CHECK(cp.click_counts[0] == 1u && cp.click_counts[1] == 2u && cp.click_counts[2] == 3u,
          "multiclick: CLICK carries click_count 1, 2, 3");

    /* Exceeding 400ms resets streak to 1 */
    ig_input_pointer_down(ctx, win, cx, cy, IG_MOUSE_LEFT, 900u);
    ig_input_pointer_up(ctx, win, cx, cy, IG_MOUSE_LEFT, 920u);
    CHECK(cp.click_counts[3] == 1u && cp.dbls == 1,
          "multiclick: >400ms gap resets click_count to 1");

    /* Moving > 6px slop resets streak to 1 even within 400ms */
    ig_input_pointer_down(ctx, win, cx + 20.0f, cy, IG_MOUSE_LEFT, 1000u);
    ig_input_pointer_up(ctx, win, cx + 20.0f, cy, IG_MOUSE_LEFT, 1020u);
    CHECK(cp.click_counts[4] == 1u && cp.dbls == 1,
          "multiclick: >6px move resets click_count to 1");

    /* Left -> Right -> Left within 400ms & 0px must reset click_streak (no false DBLCLICK!) */
    ig_input_pointer_down(ctx, win, cx, cy, IG_MOUSE_LEFT, 1500u);
    ig_input_pointer_up(ctx, win, cx, cy, IG_MOUSE_LEFT, 1510u);
    ig_input_pointer_down(ctx, win, cx, cy, IG_MOUSE_RIGHT, 1550u);
    ig_input_pointer_up(ctx, win, cx, cy, IG_MOUSE_RIGHT, 1560u);
    ig_input_pointer_down(ctx, win, cx, cy, IG_MOUSE_LEFT, 1600u);
    ig_input_pointer_up(ctx, win, cx, cy, IG_MOUSE_LEFT, 1610u);
    CHECK(cp.click_counts[5] == 1u && cp.click_counts[6] == 1u &&
          cp.dbls == 1 && cp.decl_dbls == 1,
          "multiclick: Left -> Right -> Left resets click_streak so click_count == 1 & no DBLCLICK");

    ig_ctx_destroy(ctx);
}

/* ==================== 5. IG_EV_POINTER_CANCEL Across Widgets ==================== */

typedef struct {
    int   slider_inputs;
    int   slider_commits;
    int   btn_clicks;
    int   dnd_reorders;
    int   cancel_events;
} cancel_probe_t;

static void on_sl_input(ig_ctx_t *ctx, float v, void *ud)  { (void)ctx; (void)v; ((cancel_probe_t *)ud)->slider_inputs++; }
static void on_sl_commit(ig_ctx_t *ctx, float v, void *ud) { (void)ctx; (void)v; ((cancel_probe_t *)ud)->slider_commits++; }
static void on_btn_click(ig_ev_t *ev, void *ud)            { (void)ev; ((cancel_probe_t *)ud)->btn_clicks++; }
static void on_dnd_reor(ig_ctx_t *ctx, uint32_t f, uint32_t t, void *ud) {
    (void)ctx; (void)f; (void)t; ((cancel_probe_t *)ud)->dnd_reorders++;
}
static void on_cancel_spy(ig_ev_t *ev, void *ud) {
    (void)ev; ((cancel_probe_t *)ud)->cancel_events++;
}

static void test_pointer_cancel_widgets(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "PointerCancel", 500.0f, 600.0f, 1.0f);

    cancel_probe_t cp;
    memset(&cp, 0, sizeof(cp));

    ig_sig_f32_t sl_val = ig_tsig_f32(ctx, 0.25f);
    ig_sig_f32_t sp_rat = ig_tsig_f32(ctx, 0.5f);
    ig_viewport_2d_t vp;
    ig_viewport_2d_init(&vp, 0.25f, 4.0f);
    static const char *dnd_items[3] = { "Alpha", "Beta", "Gamma" };
    dnd_items[0] = "Alpha"; dnd_items[1] = "Beta"; dnd_items[2] = "Gamma";

    ig_node_t sl = IG_NODE_NULL, btn = IG_NODE_NULL, dnd = IG_NODE_NULL, cv = IG_NODE_NULL;
    ig_split_nodes_t sp = { IG_NODE_NULL, IG_NODE_NULL, IG_NODE_NULL, IG_NODE_NULL };

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.75f), .pad = ig_pad_rem(0.75f), .w = ig_pct(100.0f) }) {
            sl = IG_SLIDER(&(ig_slider_t){
                .a11y_label = "Gain",
                .value      = sl_val.sig,
                .min_val    = 0.0f,
                .max_val    = 1.0f,
                .on_input   = on_sl_input,
                .on_commit  = on_sl_commit,
                .ud         = &cp,
            });
            btn = IG_BUTTON(&(ig_btn_t){
                .label    = "Commit",
                .on_click = on_btn_click,
                .ud       = &cp,
            });
            dnd = IG_DND_LIST(&(ig_dnd_list_t){
                .items      = dnd_items,
                .count      = 3u,
                .on_reorder = on_dnd_reor,
                .ud         = &cp,
            });
            sp = IG_SPLIT_PANE(&(ig_split_pane_t){
                .ratio = sp_rat.sig,
                .h     = ig_rem(4.25f),
            });
            cv = IG_CANVAS_2D(&(ig_canvas_2d_t){
                .w          = ig_pct(100.0f),
                .h          = ig_rem(5.5f),
                .viewport   = &vp,
                .a11y_label = "PanCanvas",
            });
        }
    }
    ig_node_on(ctx, ig_win_root(ctx, win), IG_EV_POINTER_CANCEL, true, on_cancel_spy, &cp);
    ig_layout_solve(ctx, win);

    /* 1. Slider scrub aborted by IG_EV_POINTER_CANCEL -> capture released & on_commit NOT fired! */
    ig_rect_t sr = ig_node_rect(ctx, sl);
    ig_input_pointer_down(ctx, win, sr.x + sr.w * 0.25f, sr.y + sr.h * 0.5f, IG_MOUSE_LEFT, 100u);
    ig_input_pointer_move(ctx, win, sr.x + sr.w * 0.70f, sr.y + sr.h * 0.5f, 116u);
    CHECK(ig_node_eq(ig_pointer_captured_node(ctx), sl) && cp.slider_inputs >= 2 && cp.slider_commits == 0,
          "cancel(slider): slider holds capture during scrub before cancel");

    float val_at_cancel = ig_get(ctx, sl_val);
    ig_input_pointer_cancel(ctx, win);
    CHECK(ig_node_is_null(ig_pointer_captured_node(ctx)) && cp.slider_commits == 0 && cp.cancel_events == 1,
          "cancel(slider): pointer_cancel releases capture & dispatches IG_EV_POINTER_CANCEL without on_commit");

    /* Subsequent move & up must NOT scrub or commit! */
    ig_input_pointer_move(ctx, win, sr.x + sr.w * 0.95f, sr.y + sr.h * 0.5f, 132u);
    ig_input_pointer_up(ctx, win, sr.x + sr.w * 0.95f, sr.y + sr.h * 0.5f, IG_MOUSE_LEFT, 148u);
    CHECK(cp.slider_commits == 0 && feq(ig_get(ctx, sl_val), val_at_cancel, 1e-4f),
          "cancel(slider): stray move/up after cancel neither scrubs nor fires on_commit");

    /* 2. Button press aborted by IG_EV_POINTER_CANCEL -> on_click NOT fired on subsequent UP! */
    ig_rect_t br = ig_node_rect(ctx, btn);
    ig_input_pointer_down(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, IG_MOUSE_LEFT, 200u);
    ig_input_pointer_cancel(ctx, win);
    ig_input_pointer_up(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, IG_MOUSE_LEFT, 220u);
    CHECK(cp.btn_clicks == 0 && cp.cancel_events == 2,
          "cancel(button): pointer_cancel aborts in-flight press so release never fires on_click");

    /* 3. IG_DND_LIST drag aborted by IG_EV_POINTER_CANCEL -> ghost hidden & order preserved! */
    ig_node_t row0 = ig_node_first_child(ctx, dnd);
    ig_node_t row2 = ig_node_next_sibling(ctx, ig_node_next_sibling(ctx, row0));
    ig_rect_t r0 = ig_node_rect(ctx, row0);
    ig_rect_t r2 = ig_node_rect(ctx, row2);
    ig_input_pointer_down(ctx, win, r0.x + r0.w * 0.5f, r0.y + r0.h * 0.5f, IG_MOUSE_LEFT, 300u);
    ig_input_pointer_move(ctx, win, r0.x + r0.w * 0.5f, r0.y + r0.h * 0.5f + 12.0f, 316u);
    ig_input_pointer_move(ctx, win, r2.x + r2.w * 0.5f, r2.y + r2.h * 0.5f, 332u);
    CHECK(ig_is_dragging(ctx), "cancel(dnd): drag is active before pointer_cancel");

    ig_input_pointer_cancel(ctx, win);
    ig_input_pointer_up(ctx, win, r2.x + r2.w * 0.5f, r2.y + r2.h * 0.5f, IG_MOUSE_LEFT, 348u);
    CHECK(!ig_is_dragging(ctx) && ig_node_is_null(ig_pointer_captured_node(ctx)) &&
          cp.dnd_reorders == 0 &&
          strcmp(dnd_items[0], "Alpha") == 0 &&
          strcmp(dnd_items[1], "Beta") == 0 &&
          strcmp(dnd_items[2], "Gamma") == 0,
          "cancel(dnd): pointer_cancel aborts drag, clears capture, and preserves original item order");

    /* Verify DnD ghost is hidden (opacity 0 & HIDDEN state) after cancel */
    bool any_visible_ghost = false;
    ig_node_t wr = ig_win_root(ctx, win);
    for (ig_node_t c = ig_node_first_child(ctx, wr); !ig_node_is_null(c); c = ig_node_next_sibling(ctx, c)) {
        uint32_t cidx = 0u;
        if (ig_node_resolve(ctx, c, &cidx) && ctx->nodes.style_hot[cidx].z_index >= 900) {
            if (ctx->nodes.style_hot[cidx].opacity > 0.01f) any_visible_ghost = true;
        }
    }
    CHECK(!any_visible_ghost, "cancel(dnd): drag ghost is dismissed (opacity == 0)");

    /* 4. Split pane sash drag aborted cleanly */
    ig_rect_t hr = ig_node_rect(ctx, sp.handle);
    ig_input_pointer_down(ctx, win, hr.x + hr.w * 0.5f, hr.y + hr.h * 0.5f, IG_MOUSE_LEFT, 400u);
    CHECK(ig_node_eq(ig_pointer_captured_node(ctx), sp.handle), "cancel(split): sash holds capture");
    float rat_before = ig_get(ctx, sp_rat);
    ig_input_pointer_cancel(ctx, win);
    ig_input_pointer_move(ctx, win, hr.x + 120.0f, hr.y + hr.h * 0.5f, 416u);
    CHECK(ig_node_is_null(ig_pointer_captured_node(ctx)) && feq(ig_get(ctx, sp_rat), rat_before, 1e-4f),
          "cancel(split): pointer_cancel releases sash capture cleanly");

    /* 5. IG_CANVAS_2D pan aborted cleanly */
    ig_rect_t cr = ig_node_rect(ctx, cv);
    ig_input_pointer_down(ctx, win, cr.x + 40.0f, cr.y + 40.0f, IG_MOUSE_LEFT, 500u);
    ig_input_pointer_move(ctx, win, cr.x + 70.0f, cr.y + 40.0f, 516u);
    CHECK(ig_node_eq(ig_pointer_captured_node(ctx), cv) && feq(vp.pan_x, 30.0f, 0.1f),
          "cancel(canvas): pan active before pointer_cancel");
    ig_input_pointer_cancel(ctx, win);
    ig_input_pointer_move(ctx, win, cr.x + 140.0f, cr.y + 40.0f, 532u);
    CHECK(ig_node_is_null(ig_pointer_captured_node(ctx)) && feq(vp.pan_x, 30.0f, 0.1f),
          "cancel(canvas): pointer_cancel ends pan and ignores further moves");

    ig_ctx_destroy(ctx);
}

/* ==================== 6. Multi-Window Scoped Cancel & Single Ancestor Dispatch ==================== */

typedef struct {
    int      parent_root_cancels;
    int      parent_box_cancels;
    int      popup_root_cancels;
    int      parent_clicks;
    ig_win_t last_ev_win;
} multi_cancel_probe_t;

static void on_parent_root_cancel(ig_ev_t *ev, void *ud) {
    multi_cancel_probe_t *p = (multi_cancel_probe_t *)ud;
    p->parent_root_cancels++;
    p->last_ev_win = ev->win;
}
static void on_parent_box_cancel(ig_ev_t *ev, void *ud) {
    (void)ev;
    ((multi_cancel_probe_t *)ud)->parent_box_cancels++;
}
static void on_popup_root_cancel(ig_ev_t *ev, void *ud) {
    multi_cancel_probe_t *p = (multi_cancel_probe_t *)ud;
    p->popup_root_cancels++;
    p->last_ev_win = ev->win;
}
static void on_parent_btn_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    ((multi_cancel_probe_t *)ud)->parent_clicks++;
}

static void test_multi_window_scoped_cancel(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t parent_win = ig_win_create(ctx, "ParentWin", 400.0f, 300.0f, 1.0f);
    ig_win_t popup_win  = ig_win_create_popup(ctx, parent_win,
                                              (ig_rect_t){ 20.0f, 20.0f, 80.0f, 30.0f },
                                              200.0f, 120.0f);

    multi_cancel_probe_t mp;
    memset(&mp, 0, sizeof(mp));

    ig_node_t parent_box = IG_NODE_NULL, parent_child = IG_NODE_NULL, popup_box = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, parent_win)) {
        parent_box = ig_build_box(ctx, &(ig_box_t){
            .layout = { .w = ig_rem(14.0f), .h = ig_rem(6.0f), .pad = ig_pad_rem(0.5f) },
            .interactive = true,
            .on_click    = on_parent_btn_click,
            .ud          = &mp,
        });
    }
    IG_MOUNT(ctx, parent_box) {
        parent_child = ig_build_box(ctx, &(ig_box_t){
            .layout = { .w = ig_rem(8.0f), .h = ig_rem(3.0f) },
        });
    }
    IG_MOUNT(ctx, ig_win_root(ctx, popup_win)) {
        popup_box = ig_build_box(ctx, &(ig_box_t){
            .layout = { .w = ig_rem(10.0f), .h = ig_rem(4.0f) },
        });
    }
    (void)popup_box;
    ig_node_on(ctx, ig_win_root(ctx, parent_win), IG_EV_POINTER_CANCEL, true,  on_parent_root_cancel, &mp);
    ig_node_on(ctx, parent_box,                   IG_EV_POINTER_CANCEL, false, on_parent_box_cancel,  &mp);
    ig_node_on(ctx, ig_win_root(ctx, popup_win),  IG_EV_POINTER_CANCEL, true,  on_popup_root_cancel,  &mp);
    ig_layout_solve(ctx, parent_win);
    ig_layout_solve(ctx, popup_win);

    /* Press on parent_child and capture on parent_box (same ancestor chain!) */
    ig_rect_t cr = ig_node_rect(ctx, parent_child);
    float px = cr.x + cr.w * 0.5f, py = cr.y + cr.h * 0.5f;
    ig_input_pointer_down(ctx, parent_win, px, py, IG_MOUSE_LEFT, 100u);
    ig_pointer_capture(ctx, parent_box);

    /* Cancelling popup_win must NOT touch parent_win's press or capture! */
    ig_input_pointer_cancel(ctx, popup_win);
    CHECK(ig_node_eq(ig_pointer_captured_node(ctx), parent_box) &&
          ig_node_eq(ctx->press_target, parent_child) &&
          mp.parent_root_cancels == 0 && mp.popup_root_cancels == 0,
          "scoped_cancel: cancelling popup_win preserves parent_win capture & press");

    /* Cancelling parent_win fires ancestor listeners ONCE (not twice for parent_box + parent_child!) */
    ig_input_pointer_cancel(ctx, parent_win);
    CHECK(ig_node_is_null(ig_pointer_captured_node(ctx)) &&
          ig_node_is_null(ctx->press_target) &&
          mp.parent_root_cancels == 1 && mp.parent_box_cancels == 1 &&
          ig_win_eq(mp.last_ev_win, parent_win),
          "scoped_cancel: ancestor capture & child press fire single cancel chain with exact ev.win");

    /* Releasing after parent cancel does NOT fire click */
    ig_input_pointer_up(ctx, parent_win, px, py, IG_MOUSE_LEFT, 120u);
    CHECK(mp.parent_clicks == 0, "scoped_cancel: release after parent cancel emits no click");

    /* Re-press on parent_win, cancel popup_win, then release -> parent click STILL succeeds! */
    ig_input_pointer_down(ctx, parent_win, px, py, IG_MOUSE_LEFT, 200u);
    ig_input_pointer_cancel(ctx, popup_win);
    ig_input_pointer_up(ctx, parent_win, px, py, IG_MOUSE_LEFT, 220u);
    CHECK(mp.parent_clicks == 1, "scoped_cancel: popup_win cancel does not abort parent_win click");

    ig_ctx_destroy(ctx);
}

int main(void) {
    test_wheel_v120_and_stepper();
    test_core_gesture_recognizers();
    test_key_char_and_punctuation_keymap();
    test_universal_multiclick();
    test_pointer_cancel_widgets();
    test_multi_window_scoped_cancel();

    printf("test_v5_m3_input: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
