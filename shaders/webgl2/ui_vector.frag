#version 300 es
precision highp float;

uniform vec4 u_clip_rect;
uniform int  u_linear_rt;

in vec4 v_color;
in vec2 v_frag_px;

out vec4 o_color;

vec3 srgbToLin(vec3 c) {
    vec3 lo = c / 12.92;
    vec3 hi = pow(max((c + 0.055) / 1.055, vec3(0.0)), vec3(2.4));
    return mix(hi, lo, lessThanEqual(c, vec3(0.04045)));
}

void main() {
    if (v_frag_px.x < u_clip_rect.x || v_frag_px.y < u_clip_rect.y ||
        v_frag_px.x > u_clip_rect.z || v_frag_px.y > u_clip_rect.w) {
        discard;
    }
    float a = clamp(v_color.a, 0.0, 1.0);
    if (a <= 0.001) discard;
    vec3 col = (u_linear_rt != 0) ? srgbToLin(v_color.rgb) : v_color.rgb;
    o_color = vec4(col * a, a);
}
