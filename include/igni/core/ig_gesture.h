#ifndef IGNI_GESTURE_H
#define IGNI_GESTURE_H

/*
 * include/igni/core/ig_gesture.h — Pure ISO C11 Core Wheel Stepper & Gesture Recognizers
 *
 * Zero OS/GPU headers, zero heap allocations, isolated compilation unit
 * (dead-code-strips to 0 B when unused). Obeys the Thin-Host / Core-First Law.
 */

#include "ig_event.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== 1. Discrete vs. Smooth Wheel Stepper ==================== */

#define IG_WHEEL_STEPPER_DEFAULT_PX    48.0f
#define IG_WHEEL_STEPPER_PAUSE_MS      250u

typedef struct {
    float    threshold_px;    /* Smooth pixel threshold per step (default 48.0f if <= 0) */
    uint64_t reset_pause_ms;  /* Idle pause resetting accumulator (default 250 ms if 0) */
    float    accum_px;        /* Smooth touchpad pixel accumulator */
    int32_t  accum_v120;      /* High-res mouse sub-notch v120 accumulator */
    int8_t   last_dir;        /* -1, 0, +1 for instant sign-reversal reset */
    uint64_t last_ms;         /* Timestamp of previous wheel event */
} ig_wheel_stepper_t;

void    ig_wheel_stepper_init(ig_wheel_stepper_t *st, float threshold_px);
void    ig_wheel_stepper_reset(ig_wheel_stepper_t *st);

/* Returns discrete steps immediately on mouse detents (±1, 0 lag), or accumulates smooth
 * touchpad pixels up to threshold_px with instant reset on sign reversal or >250ms pause. */
int32_t ig_wheel_stepper_feed(ig_wheel_stepper_t *st, const ig_ev_t *ev);
int32_t ig_wheel_stepper_feed_axis(ig_wheel_stepper_t *st, const ig_ev_t *ev, bool horizontal);

/* ==================== 2. Drag, Axis-Lock & Rolling-Window Fling Recognizer ==================== */

#define IG_DRAG_SLOP_MOUSE_PX  4.0f
#define IG_DRAG_SLOP_TOUCH_PX  8.0f
#define IG_DRAG_SLOP_PX        IG_DRAG_SLOP_MOUSE_PX
#define IG_GESTURE_MAX_SAMPLES 12u

typedef enum {
    IG_AXIS_FREE   = 0,
    IG_AXIS_LOCK_X = 1,
    IG_AXIS_LOCK_Y = 2,
    IG_AXIS_AUTO   = 3 /* Auto-locks to dominant axis once drag slop is crossed */
} ig_axis_lock_t;

typedef enum {
    IG_GESTURE_IDLE      = 0,
    IG_GESTURE_PENDING   = 1, /* Pointer/touch down, still within slop */
    IG_GESTURE_ACTIVE    = 2, /* Slop crossed / gesture recognized */
    IG_GESTURE_ENDED     = 3, /* Completed cleanly (fling vx_px_s / vy_px_s valid) */
    IG_GESTURE_CANCELLED = 4  /* Aborted via IG_EV_POINTER_CANCEL / touch cancel / reset */
} ig_gesture_state_t;

typedef struct {
    float    x;
    float    y;
    uint64_t time_ms;
} ig_gesture_sample_t;

typedef struct {
    float               slop_px;          /* <= 0 uses mouse (4px) or touch (8px) default */
    ig_axis_lock_t      axis_mode;        /* FREE | LOCK_X | LOCK_Y | AUTO */
    ig_axis_lock_t      locked_axis;      /* Resolved lock after slop is crossed */
    ig_gesture_state_t  state;
    uint8_t             button;           /* Mouse button index (0xFF for touch) */
    bool                is_touch;
    int32_t             touch_id;
    float               start_x;
    float               start_y;
    float               last_x;
    float               last_y;
    float               dx;               /* Per-move axis-locked delta */
    float               dy;               /* Per-move axis-locked delta */
    float               total_dx;         /* Cumulative axis-locked delta from start */
    float               total_dy;         /* Cumulative axis-locked delta from start */
    float               vx_px_s;          /* Rolling-window fling X velocity on release (px/s) */
    float               vy_px_s;          /* Rolling-window fling Y velocity on release (px/s) */
    uint64_t            start_ms;
    uint64_t            last_ms;
    ig_gesture_sample_t samples[IG_GESTURE_MAX_SAMPLES];
    uint8_t             sample_head;
    uint8_t             sample_count;
} ig_drag_gesture_t;

void               ig_drag_gesture_init(ig_drag_gesture_t *g, float slop_px, ig_axis_lock_t axis_mode);
void               ig_drag_gesture_reset(ig_drag_gesture_t *g);
ig_gesture_state_t ig_drag_gesture_on_event(ig_drag_gesture_t *g, const ig_ev_t *ev);
ig_gesture_state_t ig_drag_gesture_touch_down(ig_drag_gesture_t *g, int32_t touch_id,
                                              float x, float y, uint64_t time_ms);
ig_gesture_state_t ig_drag_gesture_touch_move(ig_drag_gesture_t *g, int32_t touch_id,
                                              float x, float y, uint64_t time_ms);
ig_gesture_state_t ig_drag_gesture_touch_up(ig_drag_gesture_t *g, int32_t touch_id,
                                            float x, float y, uint64_t time_ms);
ig_gesture_state_t ig_drag_gesture_cancel(ig_drag_gesture_t *g);

/* ==================== 3. Long-Press Recognizer ==================== */

#define IG_LONG_PRESS_DEFAULT_MS 450u

typedef struct {
    uint64_t           hold_ms;   /* Hold duration before firing (default 450 ms if 0) */
    float              slop_px;   /* Movement cancel threshold (default 8 px if <= 0) */
    ig_gesture_state_t state;     /* IDLE | PENDING | ACTIVE (fired) | CANCELLED */
    bool               fired;
    bool               is_touch;
    uint8_t            button;
    int32_t            touch_id;
    float              start_x;
    float              start_y;
    uint64_t           start_ms;
} ig_long_press_t;

void ig_long_press_init(ig_long_press_t *lp, uint64_t hold_ms, float slop_px);
void ig_long_press_reset(ig_long_press_t *lp);
bool ig_long_press_on_event(ig_long_press_t *lp, const ig_ev_t *ev);
bool ig_long_press_touch_down(ig_long_press_t *lp, int32_t touch_id, float x, float y, uint64_t time_ms);
bool ig_long_press_touch_move(ig_long_press_t *lp, int32_t touch_id, float x, float y, uint64_t time_ms);
void ig_long_press_touch_up(ig_long_press_t *lp, int32_t touch_id);
void ig_long_press_cancel(ig_long_press_t *lp);
/* Returns true ONCE when hold_ms has elapsed while armed and within drag slop. */
bool ig_long_press_tick(ig_long_press_t *lp, uint64_t now_ms);

/* ==================== 4. Two-Finger Pinch-Zoom & Pan Recognizer ==================== */

typedef struct {
    bool    active;
    int32_t id;
    float   x;
    float   y;
} ig_pinch_pt_t;

typedef struct {
    ig_gesture_state_t state;
    ig_pinch_pt_t      pts[2];
    float              cx;           /* Live 2-finger centroid X */
    float              cy;           /* Live 2-finger centroid Y */
    float              pan_dx;       /* Centroid pan delta X on last move */
    float              pan_dy;       /* Centroid pan delta Y on last move */
    float              dist;         /* Current inter-finger distance */
    float              prev_dist;    /* Previous inter-finger distance */
    float              scale_factor; /* Instantaneous dist / prev_dist (1.0f if degenerate) */
    float              total_scale;  /* Cumulative pinch scale since gesture start */
    bool               had_active;   /* Preserved across 2->1->0 finger liftoff for IG_GESTURE_ENDED */
} ig_pinch_gesture_t;

void ig_pinch_gesture_init(ig_pinch_gesture_t *p);
void ig_pinch_gesture_reset(ig_pinch_gesture_t *p);
bool ig_pinch_gesture_touch_down(ig_pinch_gesture_t *p, int32_t touch_id, float x, float y);
bool ig_pinch_gesture_touch_move(ig_pinch_gesture_t *p, int32_t touch_id, float x, float y);
void ig_pinch_gesture_touch_up(ig_pinch_gesture_t *p, int32_t touch_id);
void ig_pinch_gesture_cancel(ig_pinch_gesture_t *p);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_GESTURE_H */
