// Igni v1.0 — WebGPU WGSL 2D Vector & Icon Shader

struct VecPC {
    viewport_scale_op : vec4<f32>, // xy = viewport, z = dpi_scale, w = opacity
    clip_rect         : vec4<f32>, // cx0, cy0, cx1, cy1
    xform_mat         : vec4<f32>, // a, b, c, d
    xform_t           : vec4<f32>, // tx, ty, 0, 0
};

@group(0) @binding(0) var<uniform> pc : VecPC;

struct VsOut {
    @builtin(position) clip_pos : vec4<f32>,
    @location(0) v_color        : vec4<f32>,
    @location(1) v_frag_px      : vec2<f32>,
};

@vertex
fn vs_main(@location(0) a_pos : vec2<f32>, @location(1) a_color : vec4<f32>) -> VsOut {
    let p = a_pos * pc.viewport_scale_op.z;
    let screen_px = vec2<f32>(
        pc.xform_mat.x * p.x + pc.xform_mat.y * p.y + pc.xform_t.x,
        pc.xform_mat.z * p.x + pc.xform_mat.w * p.y + pc.xform_t.y
    );
    let vp = max(pc.viewport_scale_op.xy, vec2<f32>(1.0, 1.0));
    let ndc = vec2<f32>((screen_px.x / vp.x) * 2.0 - 1.0, 1.0 - (screen_px.y / vp.y) * 2.0);
    var out : VsOut;
    out.clip_pos  = vec4<f32>(ndc, 0.0, 1.0);
    out.v_color   = vec4<f32>(a_color.rgb, a_color.a * pc.viewport_scale_op.w);
    out.v_frag_px = select(screen_px, p, pc.xform_t.z > 0.5);
    return out;
}

fn srgbToLin(c : vec3<f32>) -> vec3<f32> {
    let lo = c / 12.92;
    let hi = pow(max((c + vec3<f32>(0.055)) / 1.055, vec3<f32>(0.0)), vec3<f32>(2.4));
    return select(hi, lo, c <= vec3<f32>(0.04045));
}

@fragment
fn fs_main(in : VsOut) -> @location(0) vec4<f32> {
    if (in.v_frag_px.x < pc.clip_rect.x || in.v_frag_px.y < pc.clip_rect.y ||
        in.v_frag_px.x > pc.clip_rect.z || in.v_frag_px.y > pc.clip_rect.w) {
        discard;
    }
    let a = clamp(in.v_color.a, 0.0, 1.0);
    if (a <= 0.001) { discard; }
    let lin = srgbToLin(in.v_color.rgb);
    return vec4<f32>(lin * a, a);
}
