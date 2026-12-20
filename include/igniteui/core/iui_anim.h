#ifndef IGNITE_UI_ANIM_H
#define IGNITE_UI_ANIM_H

#include "iui_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Frame-rate-independent animation clock, critically damped springs,
 * easing curves, and perceptual HSL hue-shift helpers for libigniteui.
 */

typedef struct {
    double last_ms;
    float  dt;       /* Clamped frame delta in seconds [0 .. 0.05] */
    double elapsed;  /* Total monotonic seconds since start */
    bool   active;   /* True if any consumer requested another animated frame */
} iui_anim_clock_t;

typedef struct {
    float value;
    float velocity;
    float target;
} iui_spring_t;

void  iui_anim_clock_init(iui_anim_clock_t *clk, double now_ms);
float iui_anim_clock_step(iui_anim_clock_t *clk, double now_ms);

/* Frame-rate-independent exponential smoothing (half-life / rate lambda in 1/s) */
float iui_damp(float current, float target, float lambda, float dt);

/* Smooth spring step (stiffness k, damping c); returns true while still settling */
bool  iui_spring_step(iui_spring_t *s, float stiffness, float damping, float dt, float eps);

/* Classic cubic ease-out [0..1] -> [0..1] */
float iui_ease_out_cubic(float t);

/* Harmonious HSL hue-shifted color derived from an album/theme accent */
iui_rgba_t iui_rgba_shift_hue(iui_rgba_t base, float deg_delta, float light_delta, float alpha);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_ANIM_H */
