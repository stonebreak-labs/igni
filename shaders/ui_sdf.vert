#version 450

/*
 * Igni v1.0 — Instanced Full Post-FX SDF Vertex Shader
 * Shared 256-byte (16 x vec4) std430 UiQuad layout across Vulkan, WebGPU & WebGL2.
 * Supports arbitrary 2D affine transforms, per-corner radii, gradients, analytical
 * drop shadows, gamma-correct linear-light glyphs, and frosted Kawase backdrops.
 */

struct UiQuad {
    vec4 rect;        /* 0: x, y, w, h (physical px before affine) */
    vec4 uv;          /* 1: u0, v0, u1, v1 (or shadow ox, oy, blur_px, spread_px) */
    vec4 fill_rgba;   /* 2: fill / tint straight sRGB RGBA */
    vec4 border_rgba; /* 3: border straight sRGB RGBA */
    vec4 clip_rect;   /* 4: cx0, cy0, cx1, cy1 (physical screen px) */
    vec4 radii;       /* 5: tl, tr, br, bl (physical px) */
    vec4 params;      /* 6: x=kind, y=border_w, z=bg_kind, w=grad_angle_rad */
    vec4 xform_mat;   /* 7: 2D affine linear part (a, b, c, d) */
    vec4 xform_t;     /* 8: tx, ty (physical px), opacity, extra (stop_count / stem_dark) */
    vec4 grad_s0;     /* 9: gradient stop 0 RGBA */
    vec4 grad_s1;     /* 10: gradient stop 1 RGBA */
    vec4 grad_s2;     /* 11: gradient stop 2 RGBA */
    vec4 grad_s3;     /* 12: gradient stop 3 RGBA */
    vec4 grad_pos;    /* 13: stop positions p0..p3 */
    vec4 extra0;      /* 14: reserved */
    vec4 extra1;      /* 15: reserved */
};

layout(std430, set = 0, binding = 0) readonly buffer QuadBuf {
    UiQuad quads[];
};

layout(push_constant) uniform PC {
    vec2  viewport;
    float scale;
    float time_sec;
} pc;

layout(location = 0) out vec2      v_local;
layout(location = 1) out vec2      v_size;
layout(location = 2) out vec2      v_uv;
layout(location = 3) out vec2      v_frag_px;
layout(location = 4) flat out uint v_idx;
layout(location = 5) out vec2      v_world_px;

void main() {
    UiQuad q = quads[gl_InstanceIndex];
    const vec2 corners[6] = vec2[6](
        vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(0.0, 1.0),
        vec2(0.0, 1.0), vec2(1.0, 0.0), vec2(1.0, 1.0)
    );
    vec2 c = corners[gl_VertexIndex];
    int kind = int(q.params.x + 0.5);

    vec2 base_xy = q.rect.xy;
    vec2 base_wh = q.rect.zw;
    vec2 col0 = vec2(q.xform_mat.x, q.xform_mat.z);
    vec2 col1 = vec2(q.xform_mat.y, q.xform_mat.w);
    float min_sc = max(min(length(col0), length(col1)), 0.25);
    bool is_xformed = abs(q.xform_mat.y) > 1e-4 || abs(q.xform_mat.z) > 1e-4 ||
                      abs(q.xform_mat.x - 1.0) > 1e-4 || abs(q.xform_mat.w - 1.0) > 1e-4;
    float pad = clamp(2.5 / min_sc, 2.0, 6.0);

    if (kind == 1 || kind == 5 || kind == 6) {
        /* Exact 1:1 when axis-aligned; 1px transparent-gutter apron when rotated/scaled */
        pad = is_xformed ? 1.0 : 0.0;
    } else if (kind == 2) {
        /* Analytical erf shadow: expand quad by 3*sigma + spread */
        float sigma = max(q.uv.z * 0.5, 0.5);
        float spread = max(q.uv.w, 0.0);
        pad = ceil(sigma * 3.0) + spread + 2.0;
        base_xy += q.uv.xy;
    }

    vec2 local_pos = -vec2(pad) + c * (base_wh + vec2(2.0 * pad));
    vec2 world_unx = base_xy + local_pos;

    /* Apply 2D affine transform (linear part around origin + translation) */
    vec2 screen_px = vec2(
        q.xform_mat.x * world_unx.x + q.xform_mat.y * world_unx.y + q.xform_t.x,
        q.xform_mat.z * world_unx.x + q.xform_mat.w * world_unx.y + q.xform_t.y
    );

    vec2 ndc = (screen_px / max(pc.viewport, vec2(1.0))) * 2.0 - 1.0;
    gl_Position = vec4(ndc, 0.0, 1.0);

    v_local   = local_pos;
    v_size    = base_wh;
    vec2 uv_t = (kind == 4 || ((kind == 1 || kind == 5) && is_xformed)) ? (local_pos / max(base_wh, vec2(1.0))) : c;
    v_uv      = mix(q.uv.xy, q.uv.zw, uv_t);
    v_frag_px  = screen_px;
    v_idx      = uint(gl_InstanceIndex);
    v_world_px = world_unx;
}
