#version 450

/*
 * Instanced analytical cubic Bezier flow-curve vertex shader.
 * Computes tight screen-space bounding quad + glow pad per curve.
 */

struct FlowCurve {
    vec4 p0_p1;   /* p0.x, p0.y, c0.x, c0.y (physical px) */
    vec4 p2_p3;   /* c1.x, c1.y, p1.x, p1.y (physical px) */
    vec4 color;   /* straight sRGB RGBA */
    vec4 params;  /* x=stroke_w, y=dash_px (0=solid), z=glow_w, w=dot_r */
    vec4 clip;    /* cx0, cy0, cx1, cy1 */
};

layout(std430, set = 0, binding = 0) readonly buffer CurveBuf {
    FlowCurve curves[];
};

layout(push_constant) uniform PC {
    vec2 viewport;
    float scale;
    float time_sec;
} pc;

layout(location = 0) out vec2 v_px;
layout(location = 1) out vec4 v_p0_c0;
layout(location = 2) out vec4 v_c1_p1;
layout(location = 3) out vec4 v_color;
layout(location = 4) out vec4 v_params;
layout(location = 5) out vec4 v_clip;

void main() {
    FlowCurve c = curves[gl_InstanceIndex];
    vec2 p0 = c.p0_p1.xy;
    vec2 c0 = c.p0_p1.zw;
    vec2 c1 = c.p2_p3.xy;
    vec2 p1 = c.p2_p3.zw;

    vec2 bmin = min(min(p0, p1), min(c0, c1));
    vec2 bmax = max(max(p0, p1), max(c0, c1));
    float pad = c.params.x * 0.5 + c.params.z * 2.5 + c.params.w + 4.0;
    bmin -= vec2(pad);
    bmax += vec2(pad);

    const vec2 corners[6] = vec2[6](
        vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(0.0, 1.0),
        vec2(0.0, 1.0), vec2(1.0, 0.0), vec2(1.0, 1.0)
    );
    vec2 pos = mix(bmin, bmax, corners[gl_VertexIndex]);
    vec2 ndc = (pos / pc.viewport) * 2.0 - 1.0;
    gl_Position = vec4(ndc, 0.0, 1.0);

    v_px     = pos;
    v_p0_c0  = c.p0_p1;
    v_c1_p1  = c.p2_p3;
    v_color  = c.color;
    v_params = c.params;
    v_clip   = c.clip;
}
