#version 450

/*
 * Igni v1.0 — Shared Custom GPU Shader Vertex Shader
 * Fixed 512-byte (32 x vec4, std140) cross-backend uniform contract:
 *   0: u_rect_px      (x, y, w, h physical px)
 *   1: u_clip_rect    (x0, y0, x1, y1 physical px)
 *   2: u_clip_radii   (tl, tr, br, bl physical px)
 *   3: u_radii        (tl, tr, br, bl own corner radii physical px)
 *   4: u_time_dpi     (time_sec, dt_sec, dpi_scale, is_dark)
 *   5: u_flags        (opacity, reduced_motion, pointer_local_x, pointer_local_y)
 *   6: u_theme_bg     (theme surface_base sRGB RGBA)
 *   7: u_theme_accent (theme accent sRGB RGBA)
 *   8..31: u_params[24] (96 custom floats)
 */

layout(std140, set = 0, binding = 0) uniform IgShaderUbo {
    vec4 u_rect_px;
    vec4 u_clip_rect;
    vec4 u_clip_radii;
    vec4 u_radii;
    vec4 u_time_dpi;
    vec4 u_flags;
    vec4 u_theme_bg;
    vec4 u_theme_accent;
    vec4 u_params[24];
};

layout(push_constant) uniform IgShaderPC {
    vec4 viewport_extra;
    vec4 xform_mat;
    vec4 xform_t;
} pc;

layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec2 v_local_px;
layout(location = 2) out vec2 v_screen_px;

void main() {
    const vec2 corners[6] = vec2[6](
        vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(0.0, 1.0),
        vec2(0.0, 1.0), vec2(1.0, 0.0), vec2(1.0, 1.0)
    );
    vec2 c = corners[gl_VertexIndex];
    vec2 local_px = c * u_rect_px.zw;
    vec2 world_px = u_rect_px.xy + local_px;
    vec2 screen_px = vec2(
        pc.xform_mat.x * world_px.x + pc.xform_mat.y * world_px.y + pc.xform_t.x,
        pc.xform_mat.z * world_px.x + pc.xform_mat.w * world_px.y + pc.xform_t.y
    );

    vec2 ndc = (screen_px / max(pc.viewport_extra.xy, vec2(1.0))) * 2.0 - 1.0;
    gl_Position = vec4(ndc, 0.0, 1.0);
    v_uv        = c;
    v_local_px  = local_px;
    v_screen_px = (pc.xform_t.w > 0.5) ? world_px : screen_px;
}
