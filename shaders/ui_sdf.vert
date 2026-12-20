#version 450

/*
 * Instanced UI primitive + glyph quad vertex shader.
 * Each instance draws a screen-space quad in physical pixels.
 */

struct UiQuad {
    vec4 rect;        /* x, y, w, h (physical px) */
    vec4 uv;          /* u0, v0, u1, v1 (glyph atlas) */
    vec4 fill_rgba;   /* straight sRGB RGBA */
    vec4 border_rgba; /* straight sRGB RGBA */
    vec4 clip_rect;   /* cx0, cy0, cx1, cy1 (physical px) */
    vec4 params;      /* x=radius, y=border_w, z=kind (0=rect, 1=glyph, 2=icon, 3=artwork, 4=color_bloom), w=extra */
};

layout(std430, set = 0, binding = 0) readonly buffer QuadBuf {
    UiQuad quads[];
};

layout(push_constant) uniform PC {
    vec2 viewport;    /* physical width, height */
    float scale;
    float time_sec;
} pc;

layout(location = 0) out vec2 v_local;
layout(location = 1) out vec2 v_size;
layout(location = 2) out vec2 v_uv;
layout(location = 3) out vec4 v_fill;
layout(location = 4) out vec4 v_border;
layout(location = 5) out vec4 v_clip;
layout(location = 6) out vec4 v_params;
layout(location = 7) out vec2 v_frag_px;
layout(location = 8) flat out vec4 v_uv_rect;

void main() {
    UiQuad q = quads[gl_InstanceIndex];
    /* Triangle strip / 6-vertex quad: 0,1,2, 2,1,3 */
    const vec2 corners[6] = vec2[6](
        vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(0.0, 1.0),
        vec2(0.0, 1.0), vec2(1.0, 0.0), vec2(1.0, 1.0)
    );
    vec2 c = corners[gl_VertexIndex];
    /* Pad SDF quads (rect/artwork/bloom) by 1px for crisp analytical AA without edge clipping */
    float pad = (q.params.z < 0.5 || q.params.z > 2.5) ? 1.0 : 0.0;
    vec2 pos = q.rect.xy - vec2(pad) + c * (q.rect.zw + vec2(2.0 * pad));
    vec2 ndc = (pos / pc.viewport) * 2.0 - 1.0;
    gl_Position = vec4(ndc, 0.0, 1.0);

    v_local   = pos - q.rect.xy;
    v_size    = q.rect.zw;
    v_uv      = mix(q.uv.xy, q.uv.zw, c);
    v_fill    = q.fill_rgba;
    v_border  = q.border_rgba;
    v_clip    = q.clip_rect;
    v_params  = q.params;
    v_frag_px = pos;
    v_uv_rect = q.uv;
}
