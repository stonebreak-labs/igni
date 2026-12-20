#version 300 es
precision highp float;

// Ignite UI — WebGL2 (GLSL ES 3.00) Instanced SDF Vertex Shader
// Reads the exact 6x vec4 (96-byte) iui_quad_t layout from an RGBA32F data texture.

uniform vec2 u_viewport;
uniform highp sampler2D u_quad_tex;

out vec2 v_local;
out vec2 v_size;
out vec2 v_uv;
out vec4 v_fill;
out vec4 v_border;
out vec4 v_clip;
out vec4 v_params;
out vec2 v_frag_px;
flat out vec4 v_uv_rect;

void main() {
    const vec2 k_corners[6] = vec2[6](
        vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(0.0, 1.0),
        vec2(1.0, 0.0), vec2(1.0, 1.0), vec2(0.0, 1.0)
    );
    vec2 c = k_corners[gl_VertexID];
    int idx = gl_InstanceID;
    int texel = idx * 6;
    int tx = texel & 1023;
    int ty = texel >> 10;

    vec4 q_rect   = texelFetch(u_quad_tex, ivec2((tx + 0) & 1023, ty + ((tx + 0) >> 10)), 0);
    vec4 q_uv     = texelFetch(u_quad_tex, ivec2((tx + 1) & 1023, ty + ((tx + 1) >> 10)), 0);
    vec4 q_fill   = texelFetch(u_quad_tex, ivec2((tx + 2) & 1023, ty + ((tx + 2) >> 10)), 0);
    vec4 q_border = texelFetch(u_quad_tex, ivec2((tx + 3) & 1023, ty + ((tx + 3) >> 10)), 0);
    vec4 q_clip   = texelFetch(u_quad_tex, ivec2((tx + 4) & 1023, ty + ((tx + 4) >> 10)), 0);
    vec4 q_params = texelFetch(u_quad_tex, ivec2((tx + 5) & 1023, ty + ((tx + 5) >> 10)), 0);

    vec2 px = q_rect.xy + c * q_rect.zw;
    vec2 ndc = vec2(
        (px.x / max(u_viewport.x, 1.0)) * 2.0 - 1.0,
        1.0 - (px.y / max(u_viewport.y, 1.0)) * 2.0
    );

    gl_Position = vec4(ndc, 0.0, 1.0);
    v_local = c * q_rect.zw;
    v_size = q_rect.zw;
    v_uv = mix(q_uv.xy, q_uv.zw, c);
    v_fill = q_fill;
    v_border = q_border;
    v_clip = q_clip;
    v_params = q_params;
    v_frag_px = px;
    v_uv_rect = q_uv;
}
