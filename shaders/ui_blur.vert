#version 450

/* Fullscreen 3-vertex triangle for Dual Kawase Blur & Linear->sRGB Present pass */

layout(location = 0) out vec2 v_uv;

void main() {
    const vec2 pos[3] = vec2[3](
        vec2(-1.0, -1.0),
        vec2( 3.0, -1.0),
        vec2(-1.0,  3.0)
    );
    vec2 p = pos[gl_VertexIndex];
    gl_Position = vec4(p, 0.0, 1.0);
    v_uv = p * 0.5 + vec2(0.5);
}
