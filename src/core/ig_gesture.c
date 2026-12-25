/*
 * src/core/ig_gesture.c — Pure ISO C11 Core Wheel Stepper & Gesture Recognizers
 *
 * Isolated compilation unit (0 OS/GPU headers, 0 heap allocations, dead-code-strips
 * to 0 B in minimal apps like igni_hello.wasm when unused).
 */
#include "ig_gesture.h"

#include <math.h>
#include <string.h>

#define IG_GEST_FLING_WINDOW_MS   100u
#define IG_GEST_STALE_RELEASE_MS  80u
#define IG_GEST_MIN_FLING_DT_MS   8u
#define IG_GEST_FLING_MAX_SPEED   4500.0f
#define IG_GEST_PINCH_MIN_DIST_PX 4.0f

static inline float gest_hypot(float x, float y) {
    return sqrtf(x * x + y * y);
}

/* ==================== 1. Discrete vs. Smooth Wheel Stepper ==================== */

void ig_wheel_stepper_init(ig_wheel_stepper_t *st, float threshold_px) {
    if (!st) return;
    memset(st, 0, sizeof(*st));
    st->threshold_px   = (isfinite(threshold_px) && threshold_px > 0.0f)
                       ? threshold_px : IG_WHEEL_STEPPER_DEFAULT_PX;
    st->reset_pause_ms = IG_WHEEL_STEPPER_PAUSE_MS;
}

void ig_wheel_stepper_reset(ig_wheel_stepper_t *st) {
    if (!st) return;
    st->accum_px   = 0.0f;
    st->accum_v120 = 0;
    st->last_dir   = 0;
    st->last_ms    = 0u;
}

static int32_t wheel_stepper_step(ig_wheel_stepper_t *st, int32_t steps, int32_t v120,
                                  float px, uint64_t time_ms) {
    if (!st) return 0;
    float thresh = (isfinite(st->threshold_px) && st->threshold_px > 0.0f)
                 ? st->threshold_px : IG_WHEEL_STEPPER_DEFAULT_PX;
    uint64_t pause_ms = st->reset_pause_ms > 0u ? st->reset_pause_ms : IG_WHEEL_STEPPER_PAUSE_MS;

    if (st->last_ms != 0u && time_ms > st->last_ms && (time_ms - st->last_ms) > pause_ms) {
        st->accum_px   = 0.0f;
        st->accum_v120 = 0;
        st->last_dir   = 0;
    }
    if (time_ms != 0u) {
        st->last_ms = time_ms;
    }

    /* High-resolution or standard mouse detent via v120 (±120 = 1 notch, 0 lag + remainder preserved) */
    if (v120 != 0) {
        int8_t dir = (v120 > 0) ? 1 : -1;
        if (st->last_dir != 0 && dir != st->last_dir) {
            st->accum_v120 = 0;
            st->accum_px   = 0.0f;
        }
        st->accum_px    = 0.0f;
        st->last_dir    = dir;
        st->accum_v120 += v120;
        int32_t out = st->accum_v120 / 120;
        st->accum_v120 %= 120;
        return out;
    }

    /* Fallback discrete mouse detent when caller only populated wheel_steps */
    if (steps != 0) {
        st->accum_px   = 0.0f;
        st->accum_v120 = 0;
        st->last_dir   = (steps > 0) ? 1 : -1;
        return steps;
    }

    /* Smooth touchpad / continuous pixel stream */
    if (!isfinite(px) || fabsf(px) < 1e-5f) return 0;
    int8_t dir = (px > 0.0f) ? 1 : -1;
    if (st->last_dir != 0 && dir != st->last_dir) {
        st->accum_px   = 0.0f;
        st->accum_v120 = 0;
    }
    st->last_dir  = dir;
    st->accum_px += px;

    int32_t out = 0;
    if (st->accum_px >= thresh) {
        out = (int32_t)floorf(st->accum_px / thresh);
        st->accum_px -= (float)out * thresh;
    } else if (st->accum_px <= -thresh) {
        out = -(int32_t)floorf((-st->accum_px) / thresh);
        st->accum_px -= (float)out * thresh;
    }
    return out;
}

int32_t ig_wheel_stepper_feed_axis(ig_wheel_stepper_t *st, const ig_ev_t *ev, bool horizontal) {
    if (!st || !ev) return 0;
    int32_t steps = horizontal ? ev->wheel_steps_x : ev->wheel_steps_y;
    int32_t v120  = horizontal ? ev->wheel_v120_x  : ev->wheel_v120_y;
    float   px    = horizontal ? ev->wheel_x       : ev->wheel_y;
    if (steps == 0 && !horizontal && ev->wheel_steps != 0 &&
        ev->wheel_steps_x == 0 && ev->wheel_steps_y == 0) {
        steps = ev->wheel_steps;
    }
    return wheel_stepper_step(st, steps, v120, px, ev->time_ms);
}

int32_t ig_wheel_stepper_feed(ig_wheel_stepper_t *st, const ig_ev_t *ev) {
    if (!st || !ev) return 0;
    bool use_y = (ev->wheel_steps_y != 0) || (ev->wheel_v120_y != 0) ||
                 (ev->wheel_steps_x == 0 && ev->wheel_v120_x == 0 &&
                  fabsf(ev->wheel_y) >= fabsf(ev->wheel_x));
    int32_t steps = use_y ? ev->wheel_steps_y : ev->wheel_steps_x;
    int32_t v120  = use_y ? ev->wheel_v120_y  : ev->wheel_v120_x;
    float   px    = use_y ? ev->wheel_y       : ev->wheel_x;
    if (steps == 0 && ev->wheel_steps != 0 &&
        ev->wheel_steps_x == 0 && ev->wheel_steps_y == 0) {
        steps = ev->wheel_steps;
    }
    return wheel_stepper_step(st, steps, v120, px, ev->time_ms);
}

/* ==================== 2. Drag, Axis-Lock & Rolling-Window Fling Recognizer ==================== */

static void drag_push_sample(ig_drag_gesture_t *g, float x, float y, uint64_t time_ms) {
    g->samples[g->sample_head].x       = x;
    g->samples[g->sample_head].y       = y;
    g->samples[g->sample_head].time_ms = time_ms;
    g->sample_head = (uint8_t)((g->sample_head + 1u) % IG_GESTURE_MAX_SAMPLES);
    if (g->sample_count < IG_GESTURE_MAX_SAMPLES) {
        g->sample_count++;
    }
}

void ig_drag_gesture_init(ig_drag_gesture_t *g, float slop_px, ig_axis_lock_t axis_mode) {
    if (!g) return;
    memset(g, 0, sizeof(*g));
    g->slop_px   = (isfinite(slop_px) && slop_px > 0.0f) ? slop_px : 0.0f;
    g->axis_mode = axis_mode;
    g->button    = 0xFFu;
}

void ig_drag_gesture_reset(ig_drag_gesture_t *g) {
    if (!g) return;
    float slop = g->slop_px;
    ig_axis_lock_t mode = g->axis_mode;
    memset(g, 0, sizeof(*g));
    g->slop_px   = slop;
    g->axis_mode = mode;
    g->button    = 0xFFu;
}

static void drag_begin_common(ig_drag_gesture_t *g, bool is_touch, uint8_t button,
                              int32_t touch_id, float x, float y, uint64_t time_ms) {
    g->state        = IG_GESTURE_PENDING;
    g->locked_axis  = IG_AXIS_FREE;
    g->is_touch     = is_touch;
    g->button       = button;
    g->touch_id     = touch_id;
    g->start_x      = x;
    g->start_y      = y;
    g->last_x       = x;
    g->last_y       = y;
    g->dx           = 0.0f;
    g->dy           = 0.0f;
    g->total_dx     = 0.0f;
    g->total_dy     = 0.0f;
    g->vx_px_s      = 0.0f;
    g->vy_px_s      = 0.0f;
    g->start_ms     = time_ms;
    g->last_ms      = time_ms;
    g->sample_head  = 0u;
    g->sample_count = 0u;
    drag_push_sample(g, x, y, time_ms);
}

static ig_gesture_state_t drag_move_common(ig_drag_gesture_t *g, float x, float y, uint64_t time_ms) {
    g->dx = 0.0f;
    g->dy = 0.0f;
    if (!isfinite(x) || !isfinite(y)) return g->state;
    if (g->state != IG_GESTURE_PENDING && g->state != IG_GESTURE_ACTIVE) {
        return g->state;
    }

    if (g->state == IG_GESTURE_PENDING) {
        float slop = (g->slop_px > 0.0f)
                   ? g->slop_px
                   : (g->is_touch ? IG_DRAG_SLOP_TOUCH_PX : IG_DRAG_SLOP_MOUSE_PX);
        float tot_x = x - g->start_x;
        float tot_y = y - g->start_y;
        if (gest_hypot(tot_x, tot_y) < slop) {
            g->last_ms = time_ms;
            drag_push_sample(g, x, y, time_ms);
            return g->state;
        }
        g->state = IG_GESTURE_ACTIVE;
        if (g->axis_mode == IG_AXIS_LOCK_X) {
            g->locked_axis = IG_AXIS_LOCK_X;
        } else if (g->axis_mode == IG_AXIS_LOCK_Y) {
            g->locked_axis = IG_AXIS_LOCK_Y;
        } else if (g->axis_mode == IG_AXIS_AUTO) {
            g->locked_axis = (fabsf(tot_x) >= fabsf(tot_y)) ? IG_AXIS_LOCK_X : IG_AXIS_LOCK_Y;
        } else {
            g->locked_axis = IG_AXIS_FREE;
        }
        g->dx = tot_x;
        g->dy = tot_y;
    } else {
        g->dx = x - g->last_x;
        g->dy = y - g->last_y;
    }

    if (g->locked_axis == IG_AXIS_LOCK_X)      g->dy = 0.0f;
    else if (g->locked_axis == IG_AXIS_LOCK_Y) g->dx = 0.0f;

    g->last_x   = x;
    g->last_y   = y;
    g->total_dx = (g->locked_axis == IG_AXIS_LOCK_Y) ? 0.0f : (x - g->start_x);
    g->total_dy = (g->locked_axis == IG_AXIS_LOCK_X) ? 0.0f : (y - g->start_y);
    g->last_ms  = time_ms;
    drag_push_sample(g, x, y, time_ms);
    return g->state;
}

static ig_gesture_state_t drag_end_common(ig_drag_gesture_t *g, float x, float y, uint64_t time_ms) {
    g->dx = 0.0f;
    g->dy = 0.0f;
    if (g->state == IG_GESTURE_PENDING) {
        g->state   = IG_GESTURE_IDLE;
        g->vx_px_s = 0.0f;
        g->vy_px_s = 0.0f;
        return g->state;
    }
    if (g->state != IG_GESTURE_ACTIVE) return g->state;
    if (!isfinite(x) || !isfinite(y)) {
        x = g->last_x;
        y = g->last_y;
    }

    uint64_t prev_ms = g->last_ms;
    if (fabsf(x - g->last_x) > 1e-4f || fabsf(y - g->last_y) > 1e-4f) {
        drag_push_sample(g, x, y, time_ms);
        g->last_x   = x;
        g->last_y   = y;
        g->total_dx = (g->locked_axis == IG_AXIS_LOCK_Y) ? 0.0f : (x - g->start_x);
        g->total_dy = (g->locked_axis == IG_AXIS_LOCK_X) ? 0.0f : (y - g->start_y);
    }

    g->vx_px_s = 0.0f;
    g->vy_px_s = 0.0f;
    if (g->sample_count >= 2u && time_ms >= prev_ms && (time_ms - prev_ms) <= IG_GEST_STALE_RELEASE_MS) {
        uint32_t latest_idx = (uint32_t)((g->sample_head + IG_GESTURE_MAX_SAMPLES - 1u) % IG_GESTURE_MAX_SAMPLES);
        uint32_t start_idx  = (uint32_t)((g->sample_head + IG_GESTURE_MAX_SAMPLES - g->sample_count) % IG_GESTURE_MAX_SAMPLES);
        const ig_gesture_sample_t *latest = &g->samples[latest_idx];
        const ig_gesture_sample_t *oldest = NULL;
        for (uint8_t i = 0u; i < g->sample_count; i++) {
            uint32_t idx = (start_idx + (uint32_t)i) % IG_GESTURE_MAX_SAMPLES;
            const ig_gesture_sample_t *s = &g->samples[idx];
            if (time_ms >= s->time_ms && (time_ms - s->time_ms) <= IG_GEST_FLING_WINDOW_MS) {
                oldest = s;
                break;
            }
        }
        if (oldest && latest->time_ms >= oldest->time_ms) {
            uint64_t dt_ms = latest->time_ms - oldest->time_ms;
            if (dt_ms >= IG_GEST_MIN_FLING_DT_MS) {
                float vx = ((latest->x - oldest->x) / (float)dt_ms) * 1000.0f;
                float vy = ((latest->y - oldest->y) / (float)dt_ms) * 1000.0f;
                if (g->locked_axis == IG_AXIS_LOCK_X)      vy = 0.0f;
                else if (g->locked_axis == IG_AXIS_LOCK_Y) vx = 0.0f;
                float spd = gest_hypot(vx, vy);
                if (spd > IG_GEST_FLING_MAX_SPEED) {
                    float sc = IG_GEST_FLING_MAX_SPEED / spd;
                    vx *= sc;
                    vy *= sc;
                }
                g->vx_px_s = vx;
                g->vy_px_s = vy;
            }
        }
    }

    g->state = IG_GESTURE_ENDED;
    return g->state;
}

ig_gesture_state_t ig_drag_gesture_cancel(ig_drag_gesture_t *g) {
    if (!g) return IG_GESTURE_IDLE;
    g->dx           = 0.0f;
    g->dy           = 0.0f;
    g->vx_px_s      = 0.0f;
    g->vy_px_s      = 0.0f;
    g->sample_head  = 0u;
    g->sample_count = 0u;
    if (g->state == IG_GESTURE_PENDING || g->state == IG_GESTURE_ACTIVE) {
        g->state = IG_GESTURE_CANCELLED;
    }
    return g->state;
}

ig_gesture_state_t ig_drag_gesture_on_event(ig_drag_gesture_t *g, const ig_ev_t *ev) {
    if (!g || !ev) return IG_GESTURE_IDLE;
    switch (ev->type) {
        case IG_EV_POINTER_DOWN:
            if (!isfinite(ev->x) || !isfinite(ev->y)) return g->state;
            if (g->state == IG_GESTURE_PENDING || g->state == IG_GESTURE_ACTIVE) {
                return g->state;
            }
            drag_begin_common(g, false, ev->button, -1, ev->x, ev->y, ev->time_ms);
            return g->state;
        case IG_EV_POINTER_MOVE:
            if (g->is_touch) return g->state;
            return drag_move_common(g, ev->x, ev->y, ev->time_ms);
        case IG_EV_POINTER_UP:
            if (g->is_touch || ev->button != g->button) return g->state;
            return drag_end_common(g, ev->x, ev->y, ev->time_ms);
        case IG_EV_POINTER_CANCEL:
            return ig_drag_gesture_cancel(g);
        default:
            return g->state;
    }
}

ig_gesture_state_t ig_drag_gesture_touch_down(ig_drag_gesture_t *g, int32_t touch_id,
                                              float x, float y, uint64_t time_ms) {
    if (!g) return IG_GESTURE_IDLE;
    if (!isfinite(x) || !isfinite(y)) return g->state;
    if (g->state == IG_GESTURE_PENDING || g->state == IG_GESTURE_ACTIVE) return g->state;
    drag_begin_common(g, true, 0xFFu, touch_id, x, y, time_ms);
    return g->state;
}

ig_gesture_state_t ig_drag_gesture_touch_move(ig_drag_gesture_t *g, int32_t touch_id,
                                              float x, float y, uint64_t time_ms) {
    if (!g || !g->is_touch || g->touch_id != touch_id) return g ? g->state : IG_GESTURE_IDLE;
    return drag_move_common(g, x, y, time_ms);
}

ig_gesture_state_t ig_drag_gesture_touch_up(ig_drag_gesture_t *g, int32_t touch_id,
                                            float x, float y, uint64_t time_ms) {
    if (!g || !g->is_touch || g->touch_id != touch_id) return g ? g->state : IG_GESTURE_IDLE;
    return drag_end_common(g, x, y, time_ms);
}

/* ==================== 3. Long-Press Recognizer ==================== */

void ig_long_press_init(ig_long_press_t *lp, uint64_t hold_ms, float slop_px) {
    if (!lp) return;
    memset(lp, 0, sizeof(*lp));
    lp->hold_ms = hold_ms > 0u ? hold_ms : IG_LONG_PRESS_DEFAULT_MS;
    lp->slop_px = (isfinite(slop_px) && slop_px > 0.0f) ? slop_px : IG_DRAG_SLOP_TOUCH_PX;
    lp->button  = 0xFFu;
}

void ig_long_press_reset(ig_long_press_t *lp) {
    if (!lp) return;
    uint64_t hold = lp->hold_ms;
    float slop    = lp->slop_px;
    memset(lp, 0, sizeof(*lp));
    lp->hold_ms = hold > 0u ? hold : IG_LONG_PRESS_DEFAULT_MS;
    lp->slop_px = (isfinite(slop) && slop > 0.0f) ? slop : IG_DRAG_SLOP_TOUCH_PX;
    lp->button  = 0xFFu;
}

static bool lp_check_slop_and_time(ig_long_press_t *lp, float x, float y, uint64_t time_ms) {
    if (lp->state != IG_GESTURE_PENDING) return false;
    if (!isfinite(x) || !isfinite(y)) return false;
    float slop = (isfinite(lp->slop_px) && lp->slop_px > 0.0f) ? lp->slop_px : IG_DRAG_SLOP_TOUCH_PX;
    if (gest_hypot(x - lp->start_x, y - lp->start_y) > slop) {
        lp->state = IG_GESTURE_CANCELLED;
        lp->fired = false;
        return false;
    }
    return ig_long_press_tick(lp, time_ms);
}

bool ig_long_press_tick(ig_long_press_t *lp, uint64_t now_ms) {
    if (!lp || lp->state != IG_GESTURE_PENDING) return false;
    uint64_t hold = lp->hold_ms > 0u ? lp->hold_ms : IG_LONG_PRESS_DEFAULT_MS;
    if (now_ms >= lp->start_ms && (now_ms - lp->start_ms) >= hold) {
        lp->state = IG_GESTURE_ACTIVE;
        lp->fired = true;
        return true;
    }
    return false;
}

void ig_long_press_cancel(ig_long_press_t *lp) {
    if (!lp) return;
    if (lp->state == IG_GESTURE_PENDING || lp->state == IG_GESTURE_ACTIVE) {
        lp->state = IG_GESTURE_CANCELLED;
    }
    lp->fired = false;
}

bool ig_long_press_on_event(ig_long_press_t *lp, const ig_ev_t *ev) {
    if (!lp || !ev) return false;
    switch (ev->type) {
        case IG_EV_POINTER_DOWN:
            if (ev->button != IG_MOUSE_LEFT || !isfinite(ev->x) || !isfinite(ev->y)) return false;
            lp->state    = IG_GESTURE_PENDING;
            lp->fired    = false;
            lp->is_touch = false;
            lp->button   = ev->button;
            lp->touch_id = -1;
            lp->start_x  = ev->x;
            lp->start_y  = ev->y;
            lp->start_ms = ev->time_ms;
            return false;
        case IG_EV_POINTER_MOVE:
            if (lp->is_touch) return false;
            return lp_check_slop_and_time(lp, ev->x, ev->y, ev->time_ms);
        case IG_EV_POINTER_UP:
            if (!lp->is_touch && ev->button == lp->button) {
                lp->state = IG_GESTURE_IDLE;
            }
            return false;
        case IG_EV_POINTER_CANCEL:
            ig_long_press_cancel(lp);
            return false;
        default:
            return false;
    }
}

bool ig_long_press_touch_down(ig_long_press_t *lp, int32_t touch_id, float x, float y, uint64_t time_ms) {
    if (!lp || !isfinite(x) || !isfinite(y)) return false;
    if (lp->is_touch &&
        (lp->state == IG_GESTURE_PENDING || lp->state == IG_GESTURE_ACTIVE) &&
        lp->touch_id != touch_id) {
        ig_long_press_cancel(lp);
        return false;
    }
    lp->state    = IG_GESTURE_PENDING;
    lp->fired    = false;
    lp->is_touch = true;
    lp->button   = 0xFFu;
    lp->touch_id = touch_id;
    lp->start_x  = x;
    lp->start_y  = y;
    lp->start_ms = time_ms;
    return false;
}

bool ig_long_press_touch_move(ig_long_press_t *lp, int32_t touch_id, float x, float y, uint64_t time_ms) {
    if (!lp || !lp->is_touch || lp->touch_id != touch_id) return false;
    return lp_check_slop_and_time(lp, x, y, time_ms);
}

void ig_long_press_touch_up(ig_long_press_t *lp, int32_t touch_id) {
    if (!lp || !lp->is_touch || lp->touch_id != touch_id) return;
    lp->state = IG_GESTURE_IDLE;
}

/* ==================== 4. Two-Finger Pinch-Zoom & Pan Recognizer ==================== */

void ig_pinch_gesture_init(ig_pinch_gesture_t *p) {
    if (!p) return;
    memset(p, 0, sizeof(*p));
    p->scale_factor = 1.0f;
    p->total_scale  = 1.0f;
}

void ig_pinch_gesture_reset(ig_pinch_gesture_t *p) {
    ig_pinch_gesture_init(p);
}

bool ig_pinch_gesture_touch_down(ig_pinch_gesture_t *p, int32_t touch_id, float x, float y) {
    if (!p || !isfinite(x) || !isfinite(y)) return false;
    p->pan_dx       = 0.0f;
    p->pan_dy       = 0.0f;
    p->scale_factor = 1.0f;

    if (p->pts[0].active && p->pts[0].id == touch_id) {
        p->pts[0].x = x; p->pts[0].y = y;
        return p->state == IG_GESTURE_ACTIVE;
    }
    if (p->pts[1].active && p->pts[1].id == touch_id) {
        p->pts[1].x = x; p->pts[1].y = y;
        return p->state == IG_GESTURE_ACTIVE;
    }
    if (!p->pts[0].active) {
        p->pts[0].active = true;
        p->pts[0].id     = touch_id;
        p->pts[0].x      = x;
        p->pts[0].y      = y;
        p->had_active    = false;
        p->state         = IG_GESTURE_PENDING;
        return false;
    }
    if (!p->pts[1].active) {
        p->pts[1].active = true;
        p->pts[1].id     = touch_id;
        p->pts[1].x      = x;
        p->pts[1].y      = y;
        p->cx            = 0.5f * (p->pts[0].x + p->pts[1].x);
        p->cy            = 0.5f * (p->pts[0].y + p->pts[1].y);
        p->dist          = gest_hypot(p->pts[1].x - p->pts[0].x, p->pts[1].y - p->pts[0].y);
        p->prev_dist     = p->dist;
        p->scale_factor  = 1.0f;
        p->total_scale   = 1.0f;
        p->had_active    = true;
        p->state         = IG_GESTURE_ACTIVE;
        return true;
    }
    return false;
}

bool ig_pinch_gesture_touch_move(ig_pinch_gesture_t *p, int32_t touch_id, float x, float y) {
    if (!p || !isfinite(x) || !isfinite(y)) return false;
    p->pan_dx       = 0.0f;
    p->pan_dy       = 0.0f;
    p->scale_factor = 1.0f;

    if (p->pts[0].active && p->pts[0].id == touch_id) {
        p->pts[0].x = x;
        p->pts[0].y = y;
    } else if (p->pts[1].active && p->pts[1].id == touch_id) {
        p->pts[1].x = x;
        p->pts[1].y = y;
    } else {
        return false;
    }

    if (p->state != IG_GESTURE_ACTIVE || !p->pts[0].active || !p->pts[1].active) {
        return false;
    }

    float ncx   = 0.5f * (p->pts[0].x + p->pts[1].x);
    float ncy   = 0.5f * (p->pts[0].y + p->pts[1].y);
    float ndist = gest_hypot(p->pts[1].x - p->pts[0].x, p->pts[1].y - p->pts[0].y);

    p->pan_dx = ncx - p->cx;
    p->pan_dy = ncy - p->cy;
    p->cx     = ncx;
    p->cy     = ncy;

    p->prev_dist = p->dist;
    p->dist      = ndist;
    if (p->prev_dist > IG_GEST_PINCH_MIN_DIST_PX && ndist > IG_GEST_PINCH_MIN_DIST_PX) {
        p->scale_factor = ndist / p->prev_dist;
        p->total_scale *= p->scale_factor;
    } else {
        p->scale_factor = 1.0f;
    }
    return true;
}

void ig_pinch_gesture_touch_up(ig_pinch_gesture_t *p, int32_t touch_id) {
    if (!p) return;
    p->pan_dx       = 0.0f;
    p->pan_dy       = 0.0f;
    p->scale_factor = 1.0f;
    bool was_active = (p->state == IG_GESTURE_ACTIVE);
    if (p->pts[0].active && p->pts[0].id == touch_id) {
        p->pts[0] = p->pts[1];
        p->pts[1].active = false;
    } else if (p->pts[1].active && p->pts[1].id == touch_id) {
        p->pts[1].active = false;
    } else {
        return;
    }
    if (p->pts[0].active) {
        if (was_active) p->had_active = true;
        p->state = IG_GESTURE_PENDING;
    } else {
        p->state = (was_active || p->had_active) ? IG_GESTURE_ENDED : IG_GESTURE_IDLE;
        p->had_active = false;
    }
}

void ig_pinch_gesture_cancel(ig_pinch_gesture_t *p) {
    if (!p) return;
    p->pts[0].active = false;
    p->pts[1].active = false;
    p->pan_dx        = 0.0f;
    p->pan_dy        = 0.0f;
    p->scale_factor  = 1.0f;
    p->had_active    = false;
    if (p->state == IG_GESTURE_PENDING || p->state == IG_GESTURE_ACTIVE) {
        p->state = IG_GESTURE_CANCELLED;
    }
}
