#version 300 es
precision highp float;

layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec4 a_color;

uniform vec4 u_vp_scale_op;
uniform vec4 u_xform_mat;
uniform vec4 u_xform_t;

out vec4 v_color;
out vec2 v_frag_px;

void main() {
    vec2 p = a_pos * u_vp_scale_op.z;
    vec2 screen_px = vec2(
        u_xform_mat.x * p.x + u_xform_mat.y * p.y + u_xform_t.x,
        u_xform_mat.z * p.x + u_xform_mat.w * p.y + u_xform_t.y
    );
    vec2 vp = max(u_vp_scale_op.xy, vec2(1.0));
    vec2 ndc = vec2((screen_px.x / vp.x) * 2.0 - 1.0, 1.0 - (screen_px.y / vp.y) * 2.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
    v_color = vec4(a_color.rgb, a_color.a * u_vp_scale_op.w);
    v_frag_px = (u_xform_t.z > 0.5) ? p : screen_px;
}
