#version 300 es
precision highp float;
precision highp int;

/*
 * Igni v1.0 — WebGL2 GLSL ES 3.00 Instanced Full Post-FX SDF Vertex Shader
 * Reads 256-byte (16 x vec4) UiQuad records from RGBA32F data texture (1024 x 128).
 */

uniform vec2 u_viewport;
uniform int  u_base_quad;
uniform sampler2D u_quad_tex;

out vec2 v_local;
out vec2 v_size;
out vec2 v_uv;
out vec2 v_frag_px;
flat out int v_idx;
out vec2 v_world_px;

vec4 fetchField(int qidx, int field) {
    int tx = (qidx & 63) * 16 + field;
    int ty = qidx >> 6;
    return texelFetch(u_quad_tex, ivec2(tx, ty), 0);
}

void main() {
    int qidx = u_base_quad + gl_InstanceID;
    vec4 rect      = fetchField(qidx, 0);
    vec4 uv        = fetchField(qidx, 1);
    vec4 params    = fetchField(qidx, 6);
    vec4 xform_mat = fetchField(qidx, 7);
    vec4 xform_t   = fetchField(qidx, 8);

    const vec2 corners[6] = vec2[6](
        vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(0.0, 1.0),
        vec2(0.0, 1.0), vec2(1.0, 0.0), vec2(1.0, 1.0)
    );
    vec2 c = corners[gl_VertexID];
    int kind = int(params.x + 0.5);

    vec2 base_xy = rect.xy;
    vec2 base_wh = rect.zw;
    vec2 col0 = vec2(xform_mat.x, xform_mat.z);
    vec2 col1 = vec2(xform_mat.y, xform_mat.w);
    float min_sc = max(min(length(col0), length(col1)), 0.25);
    bool is_xformed = abs(xform_mat.y) > 1e-4 || abs(xform_mat.z) > 1e-4 ||
                      abs(xform_mat.x - 1.0) > 1e-4 || abs(xform_mat.w - 1.0) > 1e-4;
    float pad = clamp(2.5 / min_sc, 2.0, 6.0);
    if (kind == 1 || kind == 5) {
        pad = is_xformed ? 1.0 : 0.0;
    } else if (kind == 2) {
        float sigma = max(uv.z * 0.5, 0.5);
        float spread = max(uv.w, 0.0);
        pad = ceil(sigma * 3.0) + spread + 2.0;
        base_xy += uv.xy;
    }

    vec2 local_pos = -vec2(pad) + c * (base_wh + vec2(2.0 * pad));
    vec2 world_unx = base_xy + local_pos;
    vec2 screen_px = vec2(
        xform_mat.x * world_unx.x + xform_mat.y * world_unx.y + xform_t.x,
        xform_mat.z * world_unx.x + xform_mat.w * world_unx.y + xform_t.y
    );

    vec2 vp = max(u_viewport, vec2(1.0));
    vec2 ndc = vec2((screen_px.x / vp.x) * 2.0 - 1.0, 1.0 - (screen_px.y / vp.y) * 2.0);
    gl_Position = vec4(ndc, 0.0, 1.0);

    v_local   = local_pos;
    v_size    = base_wh;
    vec2 uv_t = (kind == 4 || ((kind == 1 || kind == 5) && is_xformed)) ? (local_pos / max(base_wh, vec2(1.0))) : c;
    v_uv      = mix(uv.xy, uv.zw, uv_t);
    v_frag_px  = screen_px;
    v_idx      = qidx;
    v_world_px = world_unx;
}
