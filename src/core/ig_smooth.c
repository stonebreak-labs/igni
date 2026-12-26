/*
 * src/core/ig_smooth.c — Pure ISO C11 Frame-Rate-Invariant Stream & Audio Smoother
 *
 * Isolated compilation unit (0 OS/GPU headers, 0 heap allocations, dead-code-strips
 * to 0 B in minimal apps like igni_hello.wasm when unused).
 */
#include "ig_smooth.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

static inline float smooth_clamp_dt(float dt_sec) {
    if (!isfinite(dt_sec) || dt_sec <= 0.0f) return 0.0f;
    return (dt_sec > IG_SMOOTH_MAX_DT_SEC) ? IG_SMOOTH_MAX_DT_SEC : dt_sec;
}

static inline float smooth_finite_or_zero(float v) {
    return isfinite(v) ? v : 0.0f;
}

static inline float smooth_clamp01(float v) {
    if (!isfinite(v) || v <= 0.0f) return 0.0f;
    return (v >= 1.0f) ? 1.0f : v;
}

/* ==================== 1. Continuous-Time Asymmetric Envelope ==================== */

ig_smooth_cfg_t ig_smooth_cfg_default(void) {
    ig_smooth_cfg_t cfg;
    cfg.attack_tau_sec      = IG_SMOOTH_DEFAULT_ATTACK;
    cfg.release_tau_sec     = IG_SMOOTH_DEFAULT_RELEASE;
    cfg.deadband            = IG_SMOOTH_DEFAULT_DEADBAND;
    cfg.packet_interval_sec = 0.0f;
    return cfg;
}

void ig_smooth_val_init(ig_smooth_val_t *s, float initial_value) {
    if (!s) return;
    float v = smooth_finite_or_zero(initial_value);
    s->value       = v;
    s->prev_target = v;
    s->next_target = v;
    s->cur_target  = v;
    s->interp_t    = 0.0f;
    s->inited      = true;
}

void ig_smooth_val_reset(ig_smooth_val_t *s, float value) {
    ig_smooth_val_init(s, value);
}

void ig_smooth_feed_packet(ig_smooth_val_t *s, float target) {
    if (!s || !isfinite(target)) return;
    float start = s->inited ? smooth_finite_or_zero(s->cur_target)
                            : smooth_finite_or_zero(s->value);
    s->value       = smooth_finite_or_zero(s->value);
    s->prev_target = start;
    s->next_target = target;
    s->cur_target  = start;
    s->interp_t    = 0.0f;
    s->inited      = true;
}

static float smooth_apply_envelope(ig_smooth_val_t *s, float target, float dt,
                                   const ig_smooth_cfg_t *cfg) {
    float attack_tau  = (isfinite(cfg->attack_tau_sec) && cfg->attack_tau_sec > 0.0f)
                      ? cfg->attack_tau_sec : 0.0f;
    float release_tau = (isfinite(cfg->release_tau_sec) && cfg->release_tau_sec > 0.0f)
                      ? cfg->release_tau_sec : 0.0f;
    float deadband    = (isfinite(cfg->deadband) && cfg->deadband > 0.0f)
                      ? cfg->deadband : 0.0f;

    float cur = smooth_finite_or_zero(s->value);
    float tau = (target >= cur) ? attack_tau : release_tau;
    float out;
    if (tau <= 1e-5f) {
        out = target;
    } else {
        float alpha = 1.0f - expf(-dt / tau);
        out = cur + (target - cur) * alpha;
    }
    if (deadband > 0.0f && fabsf(target - out) <= deadband) {
        out = target;
    }
    s->value = out;
    return out;
}

float ig_smooth_step_packet(ig_smooth_val_t *s, float dt_sec, const ig_smooth_cfg_t *cfg) {
    if (!s) return 0.0f;
    s->value = smooth_finite_or_zero(s->value);
    float dt = smooth_clamp_dt(dt_sec);
    if (dt <= 0.0f) return s->value;

    ig_smooth_cfg_t def = ig_smooth_cfg_default();
    const ig_smooth_cfg_t *c = cfg ? cfg : &def;

    if (!s->inited) {
        s->prev_target = s->value;
        s->next_target = s->value;
        s->cur_target  = s->value;
        s->interp_t    = 0.0f;
        s->inited      = true;
    }

    float interval = (isfinite(c->packet_interval_sec) && c->packet_interval_sec > 1e-6f)
                   ? c->packet_interval_sec : 0.0f;
    float target = smooth_finite_or_zero(s->next_target);
    if (interval > 0.0f) {
        s->interp_t = smooth_finite_or_zero(s->interp_t) + dt;
        if (s->interp_t > interval) s->interp_t = interval;
        float u = smooth_clamp01(s->interp_t / interval);
        float p0 = smooth_finite_or_zero(s->prev_target);
        target = p0 + (target - p0) * u;
    }
    s->cur_target = target;
    return smooth_apply_envelope(s, target, dt, c);
}

float ig_smooth_step(ig_smooth_val_t *s, float target, float dt_sec, const ig_smooth_cfg_t *cfg) {
    if (!s) return 0.0f;
    s->value = smooth_finite_or_zero(s->value);
    if (!isfinite(target)) return s->value;

    ig_smooth_cfg_t def = ig_smooth_cfg_default();
    const ig_smooth_cfg_t *c = cfg ? cfg : &def;

    float interval = (isfinite(c->packet_interval_sec) && c->packet_interval_sec > 1e-6f)
                   ? c->packet_interval_sec : 0.0f;
    if (interval > 0.0f) {
        if (!s->inited || fabsf(target - s->next_target) > 1e-6f) {
            ig_smooth_feed_packet(s, target);
        }
        return ig_smooth_step_packet(s, dt_sec, c);
    }

    float dt = smooth_clamp_dt(dt_sec);
    s->prev_target = target;
    s->next_target = target;
    s->cur_target  = target;
    s->interp_t    = 0.0f;
    s->inited      = true;
    if (dt <= 0.0f) return s->value;
    return smooth_apply_envelope(s, target, dt, c);
}

void ig_smooth_bank_init(ig_smooth_bank_t *bank, uint32_t count, const ig_smooth_cfg_t *cfg) {
    if (!bank) return;
    memset(bank, 0, sizeof(*bank));
    bank->cfg   = cfg ? *cfg : ig_smooth_cfg_default();
    bank->count = (count > IG_SMOOTH_BANK_MAX) ? IG_SMOOTH_BANK_MAX : count;
    for (uint32_t i = 0u; i < bank->count; i++) {
        ig_smooth_val_init(&bank->vals[i], 0.0f);
    }
}

void ig_smooth_bank_reset(ig_smooth_bank_t *bank, float initial_value) {
    if (!bank) return;
    uint32_t n = (bank->count > IG_SMOOTH_BANK_MAX) ? IG_SMOOTH_BANK_MAX : bank->count;
    for (uint32_t i = 0u; i < n; i++) {
        ig_smooth_val_init(&bank->vals[i], initial_value);
    }
}

void ig_smooth_bank_feed(ig_smooth_bank_t *bank, const float *targets, uint32_t count) {
    if (!bank || !targets) return;
    uint32_t n = bank->count;
    if (n > IG_SMOOTH_BANK_MAX) n = IG_SMOOTH_BANK_MAX;
    if (count < n) n = count;
    for (uint32_t i = 0u; i < n; i++) {
        ig_smooth_feed_packet(&bank->vals[i], targets[i]);
    }
}

void ig_smooth_bank_step(ig_smooth_bank_t *bank, float dt_sec, float *out_vals) {
    if (!bank) return;
    uint32_t n = (bank->count > IG_SMOOTH_BANK_MAX) ? IG_SMOOTH_BANK_MAX : bank->count;
    for (uint32_t i = 0u; i < n; i++) {
        float v = ig_smooth_step_packet(&bank->vals[i], dt_sec, &bank->cfg);
        if (out_vals) out_vals[i] = v;
    }
}

void ig_smooth_bank_step_targets(ig_smooth_bank_t *bank, const float *targets, uint32_t count,
                                 float dt_sec, float *out_vals) {
    if (!bank || !targets) return;
    uint32_t n = bank->count;
    if (n > IG_SMOOTH_BANK_MAX) n = IG_SMOOTH_BANK_MAX;
    if (count < n) n = count;
    for (uint32_t i = 0u; i < n; i++) {
        float v = ig_smooth_step(&bank->vals[i], targets[i], dt_sec, &bank->cfg);
        if (out_vals) out_vals[i] = v;
    }
}

void ig_smooth_spatial_3tap(const float *in, float *out, uint32_t count, float center_weight) {
    if (!in || !out || count == 0u) return;
    if (count == 1u) {
        out[0] = smooth_finite_or_zero(in[0]);
        return;
    }
    float cw = isfinite(center_weight) ? smooth_clamp01(center_weight) : 0.5f;
    float sw = 0.5f * (1.0f - cw);
    float prev = smooth_finite_or_zero(in[0]);
    for (uint32_t i = 0u; i < count; i++) {
        float cur   = smooth_finite_or_zero(in[i]);
        float left  = (i == 0u) ? cur : prev;
        float right = (i + 1u < count) ? smooth_finite_or_zero(in[i + 1u]) : cur;
        prev = cur;
        out[i] = sw * left + cw * cur + sw * right;
    }
}

/* ==================== 2. Exact O(dt) Kinematic Peak-Hold ==================== */

ig_peak_hold_cfg_t ig_peak_hold_cfg_default(void) {
    ig_peak_hold_cfg_t cfg;
    cfg.hang_sec         = IG_PEAK_DEFAULT_HANG;
    cfg.gravity_per_sec2 = IG_PEAK_DEFAULT_GRAVITY;
    cfg.deadband         = IG_PEAK_DEFAULT_DEADBAND;
    return cfg;
}

void ig_peak_hold_init(ig_peak_hold_t *p, float initial_peak) {
    if (!p) return;
    p->peak     = smooth_finite_or_zero(initial_peak);
    p->vel      = 0.0f;
    p->hang_rem = 0.0f;
}

float ig_peak_hold_step(ig_peak_hold_t *p, float val, float dt_sec, const ig_peak_hold_cfg_t *cfg) {
    if (!p) return 0.0f;
    p->peak     = smooth_finite_or_zero(p->peak);
    p->vel      = (isfinite(p->vel) && p->vel > 0.0f) ? p->vel : 0.0f;
    p->hang_rem = (isfinite(p->hang_rem) && p->hang_rem > 0.0f) ? p->hang_rem : 0.0f;
    if (!isfinite(val)) return p->peak;

    ig_peak_hold_cfg_t def = ig_peak_hold_cfg_default();
    const ig_peak_hold_cfg_t *c = cfg ? cfg : &def;
    float hang_sec = (isfinite(c->hang_sec) && c->hang_sec > 0.0f) ? c->hang_sec : 0.0f;
    float gravity  = (isfinite(c->gravity_per_sec2) && c->gravity_per_sec2 > 0.0f)
                   ? c->gravity_per_sec2 : 0.0f;
    float deadband = (isfinite(c->deadband) && c->deadband > 0.0f) ? c->deadband : 0.0f;

    if (val >= p->peak) {
        p->peak     = val;
        p->vel      = 0.0f;
        p->hang_rem = hang_sec;
        return p->peak;
    }

    float dt = smooth_clamp_dt(dt_sec);
    if (dt <= 0.0f) return p->peak;

    float fall_dt = dt;
    if (p->hang_rem > 0.0f) {
        if (fall_dt <= p->hang_rem) {
            p->hang_rem -= fall_dt;
            return p->peak;
        }
        fall_dt -= p->hang_rem;
        p->hang_rem = 0.0f;
    }

    /* Exact constant-acceleration kinematics over fall_dt (strictly dt-invariant) */
    p->peak -= p->vel * fall_dt + 0.5f * gravity * fall_dt * fall_dt;
    p->vel  += gravity * fall_dt;

    if (p->peak <= val || (deadband > 0.0f && (p->peak - val) <= deadband)) {
        p->peak = val;
        p->vel  = 0.0f;
    }
    return p->peak;
}

void ig_peak_hold_bank_step(ig_peak_hold_t *peaks, const float *vals, uint32_t count,
                            float dt_sec, const ig_peak_hold_cfg_t *cfg, float *out_peaks) {
    if (!peaks || !vals) return;
    for (uint32_t i = 0u; i < count; i++) {
        float pk = ig_peak_hold_step(&peaks[i], vals[i], dt_sec, cfg);
        if (out_peaks) out_peaks[i] = pk;
    }
}

/* ==================== 3. Wrap-Safe Monotonic Phase Integrator ==================== */

void ig_phase_accum_init(ig_phase_accum_t *acc, float base_rate_rad_s,
                         float mod_rate_rad_s, float wrap_period_rad) {
    if (!acc) return;
    acc->phase           = 0.0f;
    acc->base_rate_rad_s = (isfinite(base_rate_rad_s) && base_rate_rad_s > 0.0f)
                         ? base_rate_rad_s : 0.0f;
    acc->mod_rate_rad_s  = (isfinite(mod_rate_rad_s) && mod_rate_rad_s > 0.0f)
                         ? mod_rate_rad_s : 0.0f;
    acc->wrap_period_rad = (isfinite(wrap_period_rad) && wrap_period_rad > 1e-5f)
                         ? wrap_period_rad : IG_SMOOTH_TWO_PI;
}

float ig_phase_step(float *phase_io, float dt_sec, float base_rate_rad_s,
                    float mod_val, float mod_rate_rad_s, float wrap_period_rad) {
    if (!phase_io) return 0.0f;
    float cur = smooth_finite_or_zero(*phase_io);
    if (cur < 0.0f) cur = 0.0f;
    *phase_io = cur;

    float dt = smooth_clamp_dt(dt_sec);
    if (dt <= 0.0f) return cur;

    float base  = (isfinite(base_rate_rad_s) && base_rate_rad_s > 0.0f) ? base_rate_rad_s : 0.0f;
    float mod   = (isfinite(mod_val) && mod_val > 0.0f) ? mod_val : 0.0f;
    float mrate = (isfinite(mod_rate_rad_s) && mod_rate_rad_s > 0.0f) ? mod_rate_rad_s : 0.0f;
    float rate  = base + mod * mrate;
    if (!isfinite(rate) || rate < 0.0f) return cur;

    float wrap = (isfinite(wrap_period_rad) && wrap_period_rad > 1e-5f)
               ? wrap_period_rad : IG_SMOOTH_TWO_PI;
    float next = cur + dt * rate;
    if (!isfinite(next)) return cur;
    next = fmodf(next, wrap);
    if (!isfinite(next)) return cur;
    if (next < 0.0f) next += wrap;
    *phase_io = next;
    return next;
}

float ig_phase_accum_step(ig_phase_accum_t *acc, float dt_sec, float mod_val) {
    if (!acc) return 0.0f;
    float wrap = (isfinite(acc->wrap_period_rad) && acc->wrap_period_rad > 1e-5f)
               ? acc->wrap_period_rad : IG_SMOOTH_TWO_PI;
    return ig_phase_step(&acc->phase, dt_sec, acc->base_rate_rad_s, mod_val,
                         acc->mod_rate_rad_s, wrap);
}
