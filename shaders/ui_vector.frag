#version 450

/*
 * Ignite UI v1.0 — Linear-Light 2D Vector & Icon Fragment Shader
 */

layout(push_constant) uniform VecPC {
    vec4 viewport_scale_op;
    vec4 clip_rect;
    vec4 xform_mat;
    vec4 xform_t;
} pc;

layout(location = 0) in vec4 v_color;
layout(location = 1) in vec2 v_frag_px;

layout(location = 0) out vec4 o_color;

vec3 srgbToLin(vec3 c) {
    vec3 lo = c / 12.92;
    vec3 hi = pow(max((c + 0.055) / 1.055, vec3(0.0)), vec3(2.4));
    return mix(hi, lo, lessThanEqual(c, vec3(0.04045)));
}

void main() {
    if (v_frag_px.x < pc.clip_rect.x || v_frag_px.y < pc.clip_rect.y ||
        v_frag_px.x > pc.clip_rect.z || v_frag_px.y > pc.clip_rect.w) {
        discard;
    }
    float a = clamp(v_color.a, 0.0, 1.0);
    if (a <= 0.001) discard;
    vec3 lin = srgbToLin(v_color.rgb);
    o_color = vec4(lin * a, a);
}
