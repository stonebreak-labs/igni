#ifndef IGNI_SMOOTH_H
#define IGNI_SMOOTH_H

/*
 * include/igni/core/ig_smooth.h — Pure ISO C11 Frame-Rate-Invariant Stream & Audio Smoother
 *
 * Continuous-time asymmetric attack/release envelopes (1 - expf(-dt / tau)),
 * inter-packet target slewing (eliminating 10–60 Hz staircase steps at 144–360 Hz),
 * exact O(dt) kinematic peak-hold gravity, optional 3-tap spatial neighbor smoothing,
 * and wrap-safe monotonic phase integration.
 *
 * Zero OS/GPU headers, zero heap allocations, isolated compilation unit
 * (dead-code-strips to 0 B in minimal apps like igni_hello.wasm when unused).
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IG_SMOOTH_BANK_MAX        64u
#define IG_SMOOTH_MAX_DT_SEC      0.10f
#define IG_SMOOTH_DEFAULT_ATTACK  0.065f
#define IG_SMOOTH_DEFAULT_RELEASE 0.180f
#define IG_SMOOTH_DEFAULT_DEADBAND 0.002f
#define IG_PEAK_DEFAULT_HANG      0.080f
#define IG_PEAK_DEFAULT_GRAVITY   1.800f
#define IG_PEAK_DEFAULT_DEADBAND  0.003f
#define IG_SMOOTH_TWO_PI          6.28318530717958647692f

/* ==================== 1. Continuous-Time Asymmetric Envelope ==================== */

typedef struct {
    float attack_tau_sec;      /* Rising time constant in seconds (<= 1e-5f snaps immediately) */
    float release_tau_sec;     /* Falling time constant in seconds (<= 1e-5f snaps immediately) */
    float deadband;            /* Snap-to-target settle threshold (0 = exact, default 0.002f) */
    float packet_interval_sec; /* Optional inter-packet slew period > 0 (e.g. 1.0f / 30.0f) */
} ig_smooth_cfg_t;

typedef struct {
    float value;       /* Current smoothed output */
    float prev_target; /* Start target for inter-packet slewing */
    float next_target; /* Latest packet target */
    float cur_target;  /* Current slewed target inside packet interval */
    float interp_t;    /* Elapsed seconds since last packet arrival */
    bool  inited;      /* True after initial seed/feed/step */
} ig_smooth_val_t;

typedef struct {
    ig_smooth_cfg_t cfg;
    ig_smooth_val_t vals[IG_SMOOTH_BANK_MAX];
    uint32_t        count;
} ig_smooth_bank_t;

ig_smooth_cfg_t ig_smooth_cfg_default(void);

void  ig_smooth_val_init(ig_smooth_val_t *s, float initial_value);
void  ig_smooth_val_reset(ig_smooth_val_t *s, float value);
void  ig_smooth_feed_packet(ig_smooth_val_t *s, float target);

/* Steps a single asymmetric envelope by dt_sec toward target (slewing across
 * cfg->packet_interval_sec when > 0). Safe against NaN, Inf, and dt <= 0. */
float ig_smooth_step(ig_smooth_val_t *s, float target, float dt_sec, const ig_smooth_cfg_t *cfg);
float ig_smooth_step_packet(ig_smooth_val_t *s, float dt_sec, const ig_smooth_cfg_t *cfg);

void  ig_smooth_bank_init(ig_smooth_bank_t *bank, uint32_t count, const ig_smooth_cfg_t *cfg);
void  ig_smooth_bank_reset(ig_smooth_bank_t *bank, float initial_value);
void  ig_smooth_bank_feed(ig_smooth_bank_t *bank, const float *targets, uint32_t count);
void  ig_smooth_bank_step(ig_smooth_bank_t *bank, float dt_sec, float *out_vals);
void  ig_smooth_bank_step_targets(ig_smooth_bank_t *bank, const float *targets, uint32_t count,
                                  float dt_sec, float *out_vals);

/* Optional 3-tap spatial neighbor smoother (in-place safe when in == out).
 * center_weight is clamped to [0.0f, 1.0f]; side taps share (1 - center_weight) / 2. */
void  ig_smooth_spatial_3tap(const float *in, float *out, uint32_t count, float center_weight);

/* ==================== 2. Exact O(dt) Kinematic Peak-Hold ==================== */

typedef struct {
    float hang_sec;         /* Peak hang duration before gravity engages (default 0.08s) */
    float gravity_per_sec2; /* Downward acceleration in units/s^2 (default 1.8) */
    float deadband;         /* Snap peak to val when within deadband (default 0.003) */
} ig_peak_hold_cfg_t;

typedef struct {
    float peak;     /* Current held peak level */
    float vel;      /* Current downward speed (units/s, >= 0) */
    float hang_rem; /* Remaining hang duration (seconds) */
} ig_peak_hold_t;

ig_peak_hold_cfg_t ig_peak_hold_cfg_default(void);

void  ig_peak_hold_init(ig_peak_hold_t *p, float initial_peak);
float ig_peak_hold_step(ig_peak_hold_t *p, float val, float dt_sec, const ig_peak_hold_cfg_t *cfg);
void  ig_peak_hold_bank_step(ig_peak_hold_t *peaks, const float *vals, uint32_t count,
                             float dt_sec, const ig_peak_hold_cfg_t *cfg, float *out_peaks);

/* ==================== 3. Wrap-Safe Monotonic Phase Integrator ==================== */

typedef struct {
    float phase;           /* Current phase in [0, wrap_period_rad) */
    float base_rate_rad_s; /* Minimum forward phase speed (rad/s, >= 0) */
    float mod_rate_rad_s;  /* Modulation gain (rad/s per unit mod_val, >= 0) */
    float wrap_period_rad; /* Wrap modulus (<= 0 defaults to 2*pi) */
} ig_phase_accum_t;

void  ig_phase_accum_init(ig_phase_accum_t *acc, float base_rate_rad_s,
                          float mod_rate_rad_s, float wrap_period_rad);
float ig_phase_accum_step(ig_phase_accum_t *acc, float dt_sec, float mod_val);

/* Integrates *phase_io forward at rate max(0, base_rate + max(0, mod_val) * mod_rate)
 * modulo wrap_period_rad (<= 0 defaults to IG_SMOOTH_TWO_PI) so phase never reverses
 * or jumps backward when mod_val drops, and never produces NaN on overflow. */
float ig_phase_step(float *phase_io, float dt_sec, float base_rate_rad_s,
                    float mod_val, float mod_rate_rad_s, float wrap_period_rad);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_SMOOTH_H */
