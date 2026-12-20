#version 300 es
precision highp float;

// Ignite UI — WebGL2 (GLSL ES 3.00) Analytical SDF Fragment Shader
// 1:1 optical parity with shaders/ui_sdf.frag (Vulkan) and shaders/webgpu/ui_sdf.wgsl.

uniform sampler2D u_atlas;

in vec2 v_local;
in vec2 v_size;
in vec2 v_uv;
in vec4 v_fill;
in vec4 v_border;
in vec4 v_clip;
in vec4 v_params;
in vec2 v_frag_px;
flat in vec4 v_uv_rect;

out vec4 o_color;

float sdRoundBox(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + vec2(r);
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

void main() {
    if (v_frag_px.x < v_clip.x || v_frag_px.y < v_clip.y ||
        v_frag_px.x > v_clip.z || v_frag_px.y > v_clip.w) {
        discard;
    }

    int kind = int(v_params.z + 0.5);

    if (kind == 1) {
        float cov = texture(u_atlas, v_uv).a;
        float a = cov * v_fill.a;
        if (a <= 0.002) discard;
        o_color = vec4(v_fill.rgb * a, a);
        return;
    }

    vec2 half_sz = v_size * 0.5;
    vec2 p = v_local - half_sz;
    float r = clamp(v_params.x, 0.0, min(half_sz.x, half_sz.y));
    float bw = v_params.y;

    if (kind == 5) {
        float thick = max(v_params.x, 1.0);
        float half_t = thick * 0.5;
        float ring_r = min(half_sz.x, half_sz.y) - half_t - 0.5;
        float dist_ring = abs(length(p) - ring_r) - half_t;
        float track_cov = clamp(0.5 - dist_ring, 0.0, 1.0);
        float prog = clamp(v_params.y, 0.0, 1.0);
        float arc_cov = 0.0;
        if (prog > 0.001) {
            if (prog >= 0.999) {
                arc_cov = track_cov;
            } else {
                const float TWO_PI = 6.28318530718;
                float ang = atan(p.y, p.x) - v_params.w;
                ang = mod(ang, TWO_PI);
                float sweep = prog * TWO_PI;
                if (ang <= sweep) arc_cov = track_cov;
                vec2 cap0 = vec2(cos(v_params.w), sin(v_params.w)) * ring_r;
                vec2 cap1 = vec2(cos(v_params.w + sweep), sin(v_params.w + sweep)) * ring_r;
                float c0 = clamp(0.5 - (length(p - cap0) - half_t), 0.0, 1.0);
                float c1 = clamp(0.5 - (length(p - cap1) - half_t), 0.0, 1.0);
                arc_cov = max(arc_cov, max(c0, c1));
            }
        }
        float tr_a = v_border.a * track_cov;
        vec3 tr_pm = v_border.rgb * tr_a;
        float ar_a = v_fill.a * arc_cov;
        vec3 ar_pm = v_fill.rgb * ar_a;
        vec3 out_pm = ar_pm + tr_pm * (1.0 - ar_a);
        float out_a = ar_a + tr_a * (1.0 - ar_a);
        if (out_a <= 0.002) discard;
        o_color = vec4(out_pm, out_a);
        return;
    }

    if (kind == 6) {
        vec2 pa = v_local - v_uv_rect.xy;
        vec2 ba = v_uv_rect.zw - v_uv_rect.xy;
        if (v_params.w > 0.5 && ba.x > 0.25) {
            if (pa.x < 0.0 || pa.x >= ba.x) discard;
        }
        float denom = max(dot(ba, ba), 1e-5);
        float h = clamp(dot(pa, ba) / denom, 0.0, 1.0);
        float dist = length(pa - ba * h) - max(v_params.x, 0.5);
        float glow = max(v_params.y, 0.0);
        if (dist > glow + 1.5) discard;
        float core_cov = clamp(0.5 - dist, 0.0, 1.0);
        float glow_cov = (glow > 0.25) ? exp(-max(dist, 0.0) / max(glow * 0.42, 0.5)) * 0.36 : 0.0;
        float cov = clamp(max(core_cov, glow_cov), 0.0, 1.0);
        float a = v_fill.a * cov;
        if (a <= 0.002) discard;
        o_color = vec4(v_fill.rgb * a, a);
        return;
    }

    float d = sdRoundBox(p, half_sz, r);
    float outer_cov = clamp(0.5 - d, 0.0, 1.0);
    if (outer_cov <= 0.002) discard;

    if (bw > 0.01 && v_border.a > 0.002) {
        float inner_cov = clamp(0.5 - (d + bw), 0.0, 1.0);
        float stroke_w = clamp(outer_cov - inner_cov, 0.0, 1.0);
        float bdr_a = v_border.a * stroke_w;
        vec3 bdr_pm = v_border.rgb * bdr_a;
        float base_a = v_fill.a * outer_cov;
        vec3 base_pm = v_fill.rgb * base_a;
        vec3 out_pm = bdr_pm + base_pm * (1.0 - bdr_a);
        float out_a = bdr_a + base_a * (1.0 - bdr_a);
        if (out_a <= 0.002) discard;
        o_color = vec4(out_pm, out_a);
        return;
    }

    float a = v_fill.a * outer_cov;
    if (a <= 0.002) discard;
    o_color = vec4(v_fill.rgb * a, a);
}
