#include "iui_anim.h"

#include <math.h>

void iui_anim_clock_init(iui_anim_clock_t *clk, double now_ms) {
    if (!clk) return;
    clk->last_ms = now_ms;
    clk->dt = 0.0f;
    clk->elapsed = 0.0;
    clk->active = false;
}

float iui_anim_clock_step(iui_anim_clock_t *clk, double now_ms) {
    if (!clk) return 0.0f;
    if (clk->last_ms <= 0.0) {
        clk->last_ms = now_ms;
        clk->dt = 1.0f / 60.0f;
        return clk->dt;
    }
    double raw_dt = (now_ms - clk->last_ms) / 1000.0;
    clk->last_ms = now_ms;
    if (raw_dt < 0.0) raw_dt = 0.0;
    if (raw_dt > 0.05) raw_dt = 0.05;
    clk->dt = (float)raw_dt;
    clk->elapsed += raw_dt;
    clk->active = false;
    return clk->dt;
}

float iui_damp(float current, float target, float lambda, float dt) {
    if (dt <= 0.0f || lambda <= 0.0f) return current;
    float alpha = 1.0f - expf(-lambda * dt);
    return current + (target - current) * alpha;
}

bool iui_spring_step(iui_spring_t *s, float stiffness, float damping, float dt, float eps) {
    if (!s || dt <= 0.0f) return false;
    float force = (s->target - s->value) * stiffness;
    float accel = force - s->velocity * damping;
    s->velocity += accel * dt;
    s->value += s->velocity * dt;
    if (fabsf(s->target - s->value) <= eps && fabsf(s->velocity) <= eps) {
        s->value = s->target;
        s->velocity = 0.0f;
        return false;
    }
    return true;
}

float iui_ease_out_cubic(float t) {
    t = iui_clampf(t, 0.0f, 1.0f);
    float inv = 1.0f - t;
    return 1.0f - inv * inv * inv;
}

static float anim_hue2rgb(float p, float q, float t) {
    if (t < 0.0f) t += 1.0f;
    if (t > 1.0f) t -= 1.0f;
    if (t < 1.0f / 6.0f) return p + (q - p) * 6.0f * t;
    if (t < 0.5f)        return q;
    if (t < 2.0f / 3.0f) return p + (q - p) * (2.0f / 3.0f - t) * 6.0f;
    return p;
}

iui_rgba_t iui_rgba_shift_hue(iui_rgba_t base, float deg_delta, float light_delta, float alpha) {
    float mx = fmaxf(base.r, fmaxf(base.g, base.b));
    float mn = fminf(base.r, fminf(base.g, base.b));
    float l = (mx + mn) * 0.5f;
    float d = mx - mn;
    float h = 0.0f, s = 0.0f;
    if (d > 1e-5f) {
        s = (l > 0.5f) ? (d / (2.0f - mx - mn)) : (d / (mx + mn));
        if (mx == base.r)      h = (base.g - base.b) / d + (base.g < base.b ? 6.0f : 0.0f);
        else if (mx == base.g) h = (base.b - base.r) / d + 2.0f;
        else                   h = (base.r - base.g) / d + 4.0f;
        h /= 6.0f;
    }
    h = fmodf(h + deg_delta / 360.0f, 1.0f);
    if (h < 0.0f) h += 1.0f;
    s = iui_clampf(s * 1.10f, 0.35f, 0.96f);
    l = iui_clampf(l + light_delta, 0.34f, 0.84f);

    float q = (l < 0.5f) ? (l * (1.0f + s)) : (l + s - l * s);
    float p = 2.0f * l - q;
    return (iui_rgba_t){
        anim_hue2rgb(p, q, h + 1.0f / 3.0f),
        anim_hue2rgb(p, q, h),
        anim_hue2rgb(p, q, h - 1.0f / 3.0f),
        alpha,
    };
}
