// Ignite UI v1.0 — WebGPU WGSL Full Post-FX SDF Shader (100% Parity with Vulkan GLSL 450)

struct Uniforms {
    viewport : vec2<f32>,
    scale    : f32,
    time_sec : f32,
};

struct UiQuad {
    rect        : vec4<f32>, // 0: x, y, w, h (physical px)
    uv          : vec4<f32>, // 1: u0, v0, u1, v1 (or shadow ox, oy, blur, spread)
    fill_rgba   : vec4<f32>, // 2: straight sRGB RGBA
    border_rgba : vec4<f32>, // 3: border straight sRGB RGBA
    clip_rect   : vec4<f32>, // 4: cx0, cy0, cx1, cy1 (physical px)
    radii       : vec4<f32>, // 5: tl, tr, br, bl (physical px)
    params      : vec4<f32>, // 6: kind, border_w, bg_kind, grad_angle_rad
    xform_mat   : vec4<f32>, // 7: a, b, c, d
    xform_t     : vec4<f32>, // 8: tx, ty, opacity, extra
    grad_s0     : vec4<f32>, // 9
    grad_s1     : vec4<f32>, // 10
    grad_s2     : vec4<f32>, // 11
    grad_s3     : vec4<f32>, // 12
    grad_pos    : vec4<f32>, // 13
    extra0      : vec4<f32>, // 14
    extra1      : vec4<f32>, // 15
};

@group(0) @binding(0) var<uniform> u_pc : Uniforms;
@group(0) @binding(1) var<storage, read> quads : array<UiQuad>;
@group(0) @binding(2) var u_atlas : texture_2d<f32>;
@group(0) @binding(3) var u_blur  : texture_2d<f32>;
@group(0) @binding(4) var u_samp  : sampler;

struct VsOut {
    @builtin(position) clip_pos : vec4<f32>,
    @location(0) v_local        : vec2<f32>,
    @location(1) v_size         : vec2<f32>,
    @location(2) v_uv           : vec2<f32>,
    @location(3) v_frag_px      : vec2<f32>,
    @location(4) @interpolate(flat) v_idx : u32,
};

@vertex
fn vs_main(@builtin(vertex_index) vid : u32, @builtin(instance_index) iid : u32) -> VsOut {
    let q = quads[iid];
    var corners = array<vec2<f32>, 6>(
        vec2<f32>(0.0, 0.0), vec2<f32>(1.0, 0.0), vec2<f32>(0.0, 1.0),
        vec2<f32>(0.0, 1.0), vec2<f32>(1.0, 0.0), vec2<f32>(1.0, 1.0)
    );
    let c = corners[vid];
    let kind = i32(q.params.x + 0.5);

    var base_xy = q.rect.xy;
    let base_wh = q.rect.zw;
    let col0 = vec2<f32>(q.xform_mat.x, q.xform_mat.z);
    let col1 = vec2<f32>(q.xform_mat.y, q.xform_mat.w);
    let min_sc = max(min(length(col0), length(col1)), 0.25);
    let is_xformed = abs(q.xform_mat.y) > 1e-4 || abs(q.xform_mat.z) > 1e-4 ||
                     abs(q.xform_mat.x - 1.0) > 1e-4 || abs(q.xform_mat.w - 1.0) > 1e-4;
    var pad = clamp(2.5 / min_sc, 2.0, 6.0);
    if (kind == 1) {
        pad = select(0.0, 1.0, is_xformed);
    } else if (kind == 2) {
        let sigma = max(q.uv.z * 0.5, 0.5);
        let spread = max(q.uv.w, 0.0);
        pad = ceil(sigma * 3.0) + spread + 2.0;
        base_xy = base_xy + q.uv.xy;
    }

    let local_pos = -vec2<f32>(pad, pad) + c * (base_wh + vec2<f32>(2.0 * pad, 2.0 * pad));
    let world_unx = base_xy + local_pos;
    let screen_px = vec2<f32>(
        q.xform_mat.x * world_unx.x + q.xform_mat.y * world_unx.y + q.xform_t.x,
        q.xform_mat.z * world_unx.x + q.xform_mat.w * world_unx.y + q.xform_t.y
    );

    let vp = max(u_pc.viewport, vec2<f32>(1.0, 1.0));
    let ndc = vec2<f32>((screen_px.x / vp.x) * 2.0 - 1.0, 1.0 - (screen_px.y / vp.y) * 2.0);

    var out : VsOut;
    out.clip_pos  = vec4<f32>(ndc, 0.0, 1.0);
    out.v_local   = local_pos;
    out.v_size    = base_wh;
    let uv_t      = select(c, local_pos / max(base_wh, vec2<f32>(1.0, 1.0)), kind == 1 && is_xformed);
    out.v_uv      = mix(q.uv.xy, q.uv.zw, uv_t);
    out.v_frag_px = screen_px;
    out.v_idx     = iid;
    return out;
}

fn srgbToLin(c : vec3<f32>) -> vec3<f32> {
    let lo = c / 12.92;
    let hi = pow(max((c + vec3<f32>(0.055)) / 1.055, vec3<f32>(0.0)), vec3<f32>(2.4));
    return select(hi, lo, c <= vec3<f32>(0.04045));
}

fn sdRoundBox4(p : vec2<f32>, b : vec2<f32>, radii : vec4<f32>) -> f32 {
    let r2 = select(vec2<f32>(radii.x, radii.w), vec2<f32>(radii.y, radii.z), p.x > 0.0);
    let r = clamp(select(r2.x, r2.y, p.y > 0.0), 0.0, min(b.x, b.y));
    let q = abs(p) - b + vec2<f32>(r, r);
    return min(max(q.x, q.y), 0.0) + length(max(q, vec2<f32>(0.0, 0.0))) - r;
}

fn erfVec2(x : vec2<f32>) -> vec2<f32> {
    let s = sign(x);
    let a = abs(x);
    let t = 1.0 / (1.0 + 0.3275911 * a);
    let y = 1.0 - (((((1.061405429 * t - 1.453152027) * t) + 1.421413741) * t - 0.284496736) * t + 0.254829592) * t * exp(-a * a);
    return s * y;
}

fn roundedBoxShadowX(x : f32, y : f32, sigma : f32, corner : f32, half_sz : vec2<f32>) -> f32 {
    let delta = min(half_sz.y - corner - abs(y), 0.0);
    let curved = half_sz.x - corner + sqrt(max(0.0, corner * corner - delta * delta));
    let integral = 0.5 + 0.5 * erfVec2((vec2<f32>(x, x) + vec2<f32>(-curved, curved)) * (0.70710678118 / sigma));
    return integral.y - integral.x;
}

fn roundedBoxShadow(half_sz : vec2<f32>, pt : vec2<f32>, sigma : f32, corner : f32) -> f32 {
    let low = pt.y - half_sz.y;
    let high = pt.y + half_sz.y;
    let start = clamp(-3.0 * sigma, low, high);
    let end = clamp(3.0 * sigma, low, high);
    if (end <= start + 1e-4) { return 0.0; }
    let step_y = (end - start) / 4.0;
    var y = start + step_y * 0.5;
    var acc = 0.0;
    let inv_sqrt2pi = 0.3989422804014327;
    for (var i = 0; i < 4; i = i + 1) {
        let w = (inv_sqrt2pi / sigma) * exp(-0.5 * (y * y) / (sigma * sigma)) * step_y;
        acc = acc + roundedBoxShadowX(pt.x, pt.y - y, sigma, corner, half_sz) * w;
        y = y + step_y;
    }
    return clamp(acc, 0.0, 1.0);
}

fn evalGradient(q : UiQuad, t : f32) -> vec4<f32> {
    let n = clamp(i32(q.xform_t.w + 0.5), 2, 4);
    let p0 = q.grad_pos.x;
    let p1 = q.grad_pos.y;
    let p2 = q.grad_pos.z;
    let p3 = q.grad_pos.w;
    if (t <= p0) { return q.grad_s0; }
    if (n == 2 || t <= p1) {
        return mix(q.grad_s0, q.grad_s1, clamp((t - p0) / max(p1 - p0, 1e-4), 0.0, 1.0));
    }
    if (n == 3 || t <= p2) {
        return mix(q.grad_s1, q.grad_s2, clamp((t - p1) / max(p2 - p1, 1e-4), 0.0, 1.0));
    }
    return mix(q.grad_s2, q.grad_s3, clamp((t - p2) / max(p3 - p2, 1e-4), 0.0, 1.0));
}

@fragment
fn fs_main(in : VsOut) -> @location(0) vec4<f32> {
    let q = quads[in.v_idx];
    let atlas_s = textureSample(u_atlas, u_samp, in.v_uv);
    let blur_uv = clamp(in.v_frag_px / max(u_pc.viewport, vec2<f32>(1.0, 1.0)), vec2<f32>(0.0), vec2<f32>(1.0));
    let blur_s = textureSample(u_blur, u_samp, blur_uv);

    let half_sz = in.v_size * 0.5;
    let p = in.v_local - half_sz;
    let d = sdRoundBox4(p, half_sz, q.radii);
    let det = abs(q.xform_mat.x * q.xform_mat.w - q.xform_mat.y * q.xform_mat.z);
    let px_local = inverseSqrt(max(det, 1e-4));
    let grad_d = vec2<f32>(dpdx(d), dpdy(d));
    let aa = clamp(length(grad_d), 0.85 * px_local, 1.15 * px_local);

    if (in.v_frag_px.x < q.clip_rect.x - 1.0 || in.v_frag_px.y < q.clip_rect.y - 1.0 ||
        in.v_frag_px.x > q.clip_rect.z + 1.0 || in.v_frag_px.y > q.clip_rect.w + 1.0) {
        discard;
    }

    var clip_mask = 1.0;
    let max_cr = max(max(q.extra0.x, q.extra0.y), max(q.extra0.z, q.extra0.w));
    if (max_cr > 0.5) {
        let c_half = max((q.clip_rect.zw - q.clip_rect.xy) * 0.5, vec2<f32>(0.5, 0.5));
        let c_pt   = in.v_frag_px - (q.clip_rect.xy + c_half);
        let d_clip = sdRoundBox4(c_pt, c_half, q.extra0);
        clip_mask = smoothstep(0.5, -0.5, d_clip);
        if (clip_mask <= 0.001) { discard; }
    } else if (in.v_frag_px.x < q.clip_rect.x || in.v_frag_px.y < q.clip_rect.y ||
               in.v_frag_px.x > q.clip_rect.z || in.v_frag_px.y > q.clip_rect.w) {
        discard;
    }

    let kind = i32(q.params.x + 0.5);
    let opacity = clamp(q.xform_t.z, 0.0, 1.0) * clip_mask;

    if (kind == 1) {
        var cov = atlas_s.a;
        if (cov <= 0.002) { discard; }
        let lin = srgbToLin(q.fill_rgba.rgb);
        let fg_luma = dot(lin, vec3<f32>(0.2126, 0.7152, 0.0722));
        let fg_p = pow(clamp(fg_luma, 0.0, 1.0), 1.0 / 3.0);
        let cov_dark  = 1.0 - pow(max(1.0 - cov, 0.0), 1.95);
        let cov_light = pow(cov, 1.48);
        cov = mix(cov_dark, cov_light, fg_p);
        let a = cov * q.fill_rgba.a * opacity;
        if (a <= 0.001) { discard; }
        return vec4<f32>(lin * a, a);
    }

    if (kind == 2) {
        let sigma = max(q.uv.z * 0.5, 0.5);
        let spread = q.uv.w;
        let sh_half = max(half_sz + vec2<f32>(spread, spread), vec2<f32>(0.5, 0.5));
        let avg_r = 0.25 * (q.radii.x + q.radii.y + q.radii.z + q.radii.w);
        let corner = clamp(avg_r + max(spread, 0.0), 0.0, min(sh_half.x, sh_half.y));
        let cov = roundedBoxShadow(sh_half, p, sigma, corner);
        let a = cov * q.fill_rgba.a * opacity;
        if (a <= 0.0005) { discard; }
        let lin = srgbToLin(q.fill_rgba.rgb);
        return vec4<f32>(lin * a, a);
    }

    let outer_cov = smoothstep(0.5 * aa, -0.5 * aa, d);
    if (outer_cov <= 0.001) { discard; }

    if (kind == 3) {
        let a = outer_cov * opacity;
        if (a <= 0.001) { discard; }
        return vec4<f32>(blur_s.rgb * a, a);
    }

    let bg_kind = i32(q.params.z + 0.5);
    var fill_srgb = vec4<f32>(0.0);
    if (bg_kind == 1) {
        fill_srgb = q.fill_rgba;
    } else if (bg_kind == 2) {
        let uv_n = in.v_local / max(in.v_size, vec2<f32>(1.0, 1.0));
        let ang = q.params.w;
        let dir = vec2<f32>(cos(ang), sin(ang));
        let t = clamp(dot(uv_n - vec2<f32>(0.5, 0.5), dir) + 0.5, 0.0, 1.0);
        fill_srgb = evalGradient(q, t);
    } else if (bg_kind == 3) {
        let uv_n = in.v_local / max(in.v_size, vec2<f32>(1.0, 1.0));
        let t = clamp(length((uv_n - vec2<f32>(0.5, 0.5)) * 2.0), 0.0, 1.0);
        fill_srgb = evalGradient(q, t);
    }

    let fill_lin = srgbToLin(fill_srgb.rgb);
    let fill_a   = fill_srgb.a;
    var comb_pm  = fill_lin * fill_a;
    var comb_a   = fill_a;

    let bw = q.params.y;
    if (bw > 0.01 && q.border_rgba.a > 0.001) {
        let inner_cov = smoothstep(0.5 * aa, -0.5 * aa, d + bw);
        let border_t  = clamp(1.0 - inner_cov, 0.0, 1.0);
        let b_a       = q.border_rgba.a * border_t;
        let b_pm      = srgbToLin(q.border_rgba.rgb) * b_a;
        comb_pm = b_pm + comb_pm * (1.0 - b_a);
        comb_a  = b_a  + comb_a  * (1.0 - b_a);
    }

    let mask  = outer_cov * opacity;
    let out_a = comb_a * mask;
    if (out_a <= 0.001) { discard; }
    return vec4<f32>(comb_pm * mask, out_a);
}
