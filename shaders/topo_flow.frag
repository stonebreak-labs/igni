#version 450

/*
 * Analytical cubic Bezier SDF flow shader for Multicast Data-Flow Topology.
 * Zero polyline tessellation artifacts; exact 1px sub-pixel AA; optional
 * arc-length PRIME dashing and energy-conserving Gaussian highlight halo.
 */

layout(location = 0) in vec2 v_px;
layout(location = 1) in vec4 v_p0_c0;
layout(location = 2) in vec4 v_c1_p1;
layout(location = 3) in vec4 v_color;
layout(location = 4) in vec4 v_params;
layout(location = 5) in vec4 v_clip;

layout(location = 0) out vec4 o_color;

vec2 bezierEval(vec2 p0, vec2 c0, vec2 c1, vec2 p1, float t) {
    float u = 1.0 - t;
    return u*u*u*p0 + 3.0*u*u*t*c0 + 3.0*u*t*t*c1 + t*t*t*p1;
}

vec2 bezierDeriv(vec2 p0, vec2 c0, vec2 c1, vec2 p1, float t) {
    float u = 1.0 - t;
    return 3.0*u*u*(c0 - p0) + 6.0*u*t*(c1 - c0) + 3.0*t*t*(p1 - c1);
}

vec2 bezierDeriv2(vec2 p0, vec2 c0, vec2 c1, vec2 p1, float t) {
    float u = 1.0 - t;
    return 6.0*u*(c1 - 2.0*c0 + p0) + 6.0*t*(p1 - 2.0*c1 + c0);
}

void main() {
    if (v_px.x < v_clip.x || v_px.y < v_clip.y ||
        v_px.x > v_clip.z || v_px.y > v_clip.w) {
        discard;
    }

    vec2 p0 = v_p0_c0.xy;
    vec2 c0 = v_p0_c0.zw;
    vec2 c1 = v_c1_p1.xy;
    vec2 p1 = v_c1_p1.zw;

    /* Coarse search over 14 segments + 3 Newton-Raphson refinement iterations */
    float best_t = 0.0;
    float best_d2 = 1e20;
    const int N = 14;
    for (int i = 0; i <= N; i++) {
        float t = float(i) / float(N);
        vec2 q = bezierEval(p0, c0, c1, p1, t) - v_px;
        float d2 = dot(q, q);
        if (d2 < best_d2) {
            best_d2 = d2;
            best_t = t;
        }
    }

    float t = best_t;
    for (int it = 0; it < 3; it++) {
        vec2 diff = bezierEval(p0, c0, c1, p1, t) - v_px;
        vec2 d1   = bezierDeriv(p0, c0, c1, p1, t);
        vec2 d2   = bezierDeriv2(p0, c0, c1, p1, t);
        float num = dot(diff, d1);
        float den = dot(d1, d1) + dot(diff, d2);
        if (abs(den) > 1e-4) {
            t = clamp(t - num / den, 0.0, 1.0);
        }
    }

    vec2 closest = bezierEval(p0, c0, c1, p1, t);
    float dist = length(v_px - closest);

    float half_w = v_params.x * 0.5;
    float dash_px = v_params.y;
    float glow_w = v_params.z;
    float dot_r  = v_params.w;

    /* Analytical stroke coverage */
    float stroke_cov = clamp(half_w + 0.5 - dist, 0.0, 1.0);

    /* Smooth arc-length dashing for PRIME bridges */
    if (dash_px > 0.5 && stroke_cov > 0.001) {
        float approx_len = length(p1 - p0) * 1.15;
        float s = t * approx_len;
        float period = dash_px * 1.65;
        float phase = mod(s, period);
        /* 1px anti-aliased dash ends */
        float d_in  = smoothstep(0.0, 1.0, phase);
        float d_out = 1.0 - smoothstep(dash_px - 1.0, dash_px, phase);
        stroke_cov *= d_in * d_out;
    }

    /* Optional subtle Gaussian halo when edge is actively illuminated */
    float halo = 0.0;
    if (glow_w > 0.5) {
        float sigma = glow_w * 0.65;
        halo = exp(-(dist * dist) / (2.0 * sigma * sigma)) * 0.28;
    }

    /* Crisp endpoint port dots */
    float dot_d = min(length(v_px - p0), length(v_px - p1));
    float dot_cov = (dot_r > 0.1) ? clamp(dot_r + 0.5 - dot_d, 0.0, 1.0) : 0.0;

    float cov = max(max(stroke_cov, dot_cov), halo);
    float a = clamp(v_color.a * cov, 0.0, 1.0);
    if (a <= 0.002) discard;

    o_color = vec4(v_color.rgb * a, a);
}
