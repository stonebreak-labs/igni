#version 450

/*
 * Igni v1.0 — Dedicated Minimal-VGPR 2D Vector & Icon Vertex Shader
 * Renders ear-clipped fills + AA stroke fringes with full 2D affine & clip support.
 */

layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec4 a_color;

layout(push_constant) uniform VecPC {
    vec4 viewport_scale_op; /* xy = viewport (phys px), z = dpi_scale, w = opacity */
    vec4 clip_rect;         /* cx0, cy0, cx1, cy1 (phys screen px) */
    vec4 xform_mat;         /* a, b, c, d */
    vec4 xform_t;           /* tx, ty (phys px), 0, 0 */
} pc;

layout(location = 0) out vec4 v_color;
layout(location = 1) out vec2 v_frag_px;

void main() {
    vec2 p = a_pos * pc.viewport_scale_op.z;
    vec2 screen_px = vec2(
        pc.xform_mat.x * p.x + pc.xform_mat.y * p.y + pc.xform_t.x,
        pc.xform_mat.z * p.x + pc.xform_mat.w * p.y + pc.xform_t.y
    );
    vec2 ndc = (screen_px / max(pc.viewport_scale_op.xy, vec2(1.0))) * 2.0 - 1.0;
    gl_Position = vec4(ndc, 0.0, 1.0);
    v_color = vec4(a_color.rgb, a_color.a * pc.viewport_scale_op.w);
    v_frag_px = (pc.xform_t.z > 0.5) ? p : screen_px;
}
