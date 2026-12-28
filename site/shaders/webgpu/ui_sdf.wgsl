// Igni v1.0 — WebGPU WGSL Full Post-FX SDF Shader (100% Parity with Vulkan GLSL 450)

struct Uniforms {
    viewport    : vec2<f32>,
    blur_uv_max : vec2<f32>,
    scale       : f32,
    time_sec    : f32,
    _pad        : vec2<f32>,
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
@group(1) @binding(0) var u_image    : texture_2d<f32>;
@group(1) @binding(1) var u_img_samp : sampler;

struct VsOut {
    @builtin(position) clip_pos : vec4<f32>,
    @location(0) v_local        : vec2<f32>,
    @location(1) v_size         : vec2<f32>,
    @location(2) v_uv           : vec2<f32>,
    @location(3) v_frag_px      : vec2<f32>,
    @location(4) @interpolate(flat) v_idx : u32,
    @location(5) v_world_px     : vec2<f32>,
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
    if (kind == 1 || kind == 5) {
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
    let uv_t      = select(c, local_pos / max(base_wh, vec2<f32>(1.0, 1.0)), kind == 4 || ((kind == 1 || kind == 5) && is_xformed));
    out.v_uv      = mix(q.uv.xy, q.uv.zw, uv_t);
    out.v_frag_px  = screen_px;
    out.v_idx      = iid;
    out.v_world_px = world_unx;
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

fn sdRoundBox4Grad(p : vec2<f32>, b : vec2<f32>, radii : vec4<f32>) -> vec2<f32> {
    let r2 = select(vec2<f32>(radii.x, radii.w), vec2<f32>(radii.y, radii.z), p.x > 0.0);
    let r = clamp(select(r2.x, r2.y, p.y > 0.0), 0.0, min(b.x, b.y));
    let s = vec2<f32>(select(-1.0, 1.0, p.x >= 0.0), select(-1.0, 1.0, p.y >= 0.0));
    let q = abs(p) - b + vec2<f32>(r, r);
    if (q.x > 0.0 || q.y > 0.0) {
        let g = max(q, vec2<f32>(0.0, 0.0));
        return s * (g / max(length(g), 1e-5));
    }
    return select(vec2<f32>(0.0, s.y), vec2<f32>(s.x, 0.0), q.x > q.y);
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
    if (abs(pt.x) - half_sz.x > 2.35 * sigma || abs(pt.y) - half_sz.y > 2.35 * sigma) {
        return 0.0;
    }
    let low = pt.y - half_sz.y;
    let high = pt.y + half_sz.y;
    let start = clamp(-3.0 * sigma, low, high);
    let end = clamp(3.0 * sigma, low, high);
    if (end <= start + 1e-4) { return 0.0; }

    let inv_sigma = 1.0 / sigma;
    let ab = vec2<f32>(start, end) * inv_sigma;
    let erf_ab = erfVec2(ab * 0.70710678118);
    let total_w = 0.5 * (erf_ab.y - erf_ab.x);
    if (total_w <= 1e-5) { return 0.0; }

    let flat_y = half_sz.y - corner;
    if (abs(pt.y - start) <= flat_y && abs(pt.y - end) <= flat_y) {
        return clamp(total_w * roundedBoxShadowX(pt.x, 0.0, sigma, corner, half_sz), 0.0, 1.0);
    }

    let phi_ab = 0.3989422804014327 * exp(-0.5 * ab * ab);
    let mu = (phi_ab.x - phi_ab.y) / total_w;
    let v = max(0.0, 1.0 + (ab.x * phi_ab.x - ab.y * phi_ab.y) / total_w - mu * mu);
    let sd = sqrt(v);
    let y0 = clamp((mu - sd) * sigma, start, end);
    let y1 = clamp((mu + sd) * sigma, start, end);
    let s0 = roundedBoxShadowX(pt.x, pt.y - y0, sigma, corner, half_sz);
    let s1 = roundedBoxShadowX(pt.x, pt.y - y1, sigma, corner, half_sz);
    return clamp(0.5 * total_w * (s0 + s1), 0.0, 1.0);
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
    let img_sharp = textureSample(u_image, u_img_samp, in.v_uv);
    let bmax = max(u_pc.blur_uv_max, vec2<f32>(1e-4, 1e-4));
    let blur_uv = clamp(in.v_frag_px / max(u_pc.viewport, vec2<f32>(1.0, 1.0)), vec2<f32>(0.0), vec2<f32>(1.0)) * bmax;
    let blur_s = textureSample(u_blur, u_samp, blur_uv);

    let half_sz = in.v_size * 0.5;
    let p = in.v_local - half_sz;
    let d = sdRoundBox4(p, half_sz, q.radii);
    let det = abs(q.xform_mat.x * q.xform_mat.w - q.xform_mat.y * q.xform_mat.z);
    let px_local = inverseSqrt(max(det, 1e-4));
    let g_out = sdRoundBox4Grad(p, half_sz, q.radii);
    let g_scr_d = vec2<f32>(q.xform_mat.w * g_out.x - q.xform_mat.z * g_out.y,
                           -q.xform_mat.y * g_out.x + q.xform_mat.x * g_out.y);
    let aa = max(length(g_scr_d) / max(det, 1e-4), 1e-4);

    let oriented_clip = (q.extra0.x < -0.5);
    let clip_pt  = select(in.v_frag_px, in.v_world_px, oriented_clip);
    let clip_rad = select(q.extra0, max(-q.extra0 - vec4<f32>(1.0), vec4<f32>(0.0)), oriented_clip);
    let clip_aa  = select(1.0, px_local, oriented_clip);

    if (clip_pt.x < q.clip_rect.x - clip_aa || clip_pt.y < q.clip_rect.y - clip_aa ||
        clip_pt.x > q.clip_rect.z + clip_aa || clip_pt.y > q.clip_rect.w + clip_aa) {
        discard;
    }

    var clip_mask = 1.0;
    let max_cr = max(max(clip_rad.x, clip_rad.y), max(clip_rad.z, clip_rad.w));
    if (max_cr > 0.5 || oriented_clip) {
        let c_half = max((q.clip_rect.zw - q.clip_rect.xy) * 0.5, vec2<f32>(0.5, 0.5));
        let c_pt   = clip_pt - (q.clip_rect.xy + c_half);
        let d_clip = sdRoundBox4(c_pt, c_half, clip_rad);
        clip_mask = clamp(0.5 - d_clip / max(clip_aa, 1e-4), 0.0, 1.0);
        if (clip_mask <= 0.001) { discard; }
    } else if (clip_pt.x < q.clip_rect.x || clip_pt.y < q.clip_rect.y ||
               clip_pt.x > q.clip_rect.z || clip_pt.y > q.clip_rect.w) {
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
        let sharp = clamp(q.params.y, 0.0, 1.0);
        let exp_dark  = mix(1.95, 2.18, sharp);
        let exp_light = mix(1.48, 1.16, sharp);
        let cov_dark  = 1.0 - pow(max(1.0 - cov, 0.0), exp_dark);
        let cov_light = pow(cov, exp_light);
        cov = mix(cov_dark, cov_light, fg_p);
        let a = cov * q.fill_rgba.a * opacity;
        if (a <= 0.001) { discard; }
        return vec4<f32>(lin * a, a);
    }

    if (kind == 5) {
        let ca = clamp(atlas_s.a, 0.0, 1.0);
        if (ca <= 0.002) { discard; }
        let srgb = clamp(atlas_s.rgb / max(ca, 1e-4), vec3<f32>(0.0), vec3<f32>(1.0));
        let lin = srgbToLin(srgb);
        let a = ca * opacity;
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

    let outer_cov = clamp(0.5 - d / aa, 0.0, 1.0);
    if (outer_cov <= 0.001) { discard; }

    if (kind == 3) {
        let a = outer_cov * opacity;
        if (a <= 0.001) { discard; }
        if (q.params.z < 0.5) {
            return vec4<f32>(blur_s.rgb * a, a);
        }

        let vp = max(u_pc.viewport, vec2<f32>(1.0, 1.0));
        let dist_in = max(-d, 0.0);
        let min_half = max(min(half_sz.x, half_sz.y), 1.0);
        let rad_face = min(max(max(q.radii.x, q.radii.y), max(q.radii.z, q.radii.w)), min_half);
        let bevel_w = min(min(q.params.y, max(rad_face * 0.92, 5.0)), min_half * 0.45);
        let bevel_t = clamp(1.0 - dist_in / max(bevel_w, 1.0), 0.0, 1.0);
        let bevel_curve = bevel_t * bevel_t * (3.0 - 2.0 * bevel_t);

        let g_edge = sdRoundBox4Grad(p, half_sz, q.radii);
        let g_scr = normalize(vec2<f32>(
            q.xform_mat.x * g_edge.x + q.xform_mat.y * g_edge.y,
            q.xform_mat.z * g_edge.x + q.xform_mat.w * g_edge.y
        ) + vec2<f32>(1e-5, 1e-5));

        let refr_px = bevel_w * 1.45 * bevel_curve;
        let disp_px = bevel_w * 0.42 * bevel_curve;
        let uv_r = clamp((in.v_frag_px - g_scr * (refr_px - disp_px)) / vp, vec2<f32>(0.0), vec2<f32>(1.0)) * bmax;
        let uv_g = clamp((in.v_frag_px - g_scr * refr_px) / vp, vec2<f32>(0.0), vec2<f32>(1.0)) * bmax;
        let uv_b = clamp((in.v_frag_px - g_scr * (refr_px + disp_px)) / vp, vec2<f32>(0.0), vec2<f32>(1.0)) * bmax;
        let refr_rgb = vec3<f32>(
            textureSampleLevel(u_blur, u_samp, uv_r, 0.0).r,
            textureSampleLevel(u_blur, u_samp, uv_g, 0.0).g,
            textureSampleLevel(u_blur, u_samp, uv_b, 0.0).b
        );

        let is_dark = q.params.w > 0.5;
        let tint_lin = srgbToLin(q.fill_rgba.rgb);
        let raw_a = q.fill_rgba.a;
        var core_a = raw_a;
        if (raw_a <= 0.001) {
            core_a = select(0.72, 0.58, is_dark);
        } else if (raw_a >= 0.995) {
            core_a = select(0.78, 0.66, is_dark);
        }
        let absorb = 0.55 + 0.85 * bevel_curve;

        var c : vec3<f32>;
        if (is_dark) {
            c = refr_rgb * exp(-absorb * vec3<f32>(0.16, 0.11, 0.07));
            let l_in = dot(c, vec3<f32>(0.2126, 0.7152, 0.0722));
            let nd_ceil = mix(0.11, 0.42, bevel_curve);
            let nd_r = l_in / max(nd_ceil, 1e-4);
            let nd_scale = 1.0 / sqrt(1.0 + nd_r * nd_r);
            c = c * mix(1.0, nd_scale, 1.0 - bevel_curve * 0.72);
            c = mix(c, tint_lin, mix(core_a, core_a * 0.28, bevel_curve));
        } else {
            c = refr_rgb * exp(-absorb * vec3<f32>(0.05, 0.04, 0.03));
            c = mix(c, tint_lin, mix(core_a, core_a * 0.34, bevel_curve));
        }

        let env_luma = dot(refr_rgb, vec3<f32>(0.2126, 0.7152, 0.0722));
        let env_chroma = refr_rgb / max(env_luma, 0.03);
        let spec_tint = mix(clamp(env_chroma, vec3<f32>(0.0), vec3<f32>(2.2)), vec3<f32>(0.92, 0.96, 1.0), 0.35);
        let lip_dir = 0.55 + 0.45 * clamp(dot(-g_edge, normalize(vec2<f32>(-0.35, -0.94))), -0.4, 1.0);
        let F = 0.04 + 0.96 * pow(bevel_t, 3.2);
        c = c * mix(1.0, 0.78 + 0.34 * lip_dir, bevel_curve * select(0.22, 0.55, is_dark));
        let fres_gain = select(0.008 + 0.18 * env_luma, 0.010 + 0.32 * env_luma, is_dark);
        c = c + spec_tint * (F * bevel_curve * lip_dir * fres_gain);

        let crisp_lip = exp(-dist_in / 1.1);
        let lip_gain = select(0.010 + 0.20 * env_luma, 0.012 + 0.34 * env_luma, is_dark);
        var lip_tint = spec_tint;
        if (q.border_rgba.a > 0.5) {
            lip_tint = mix(spec_tint, srgbToLin(q.border_rgba.rgb), 0.22);
        }
        c = c + lip_tint * (crisp_lip * lip_dir * lip_gain);

        return vec4<f32>(max(c, vec3<f32>(0.0)) * a, a);
    }

    if (kind == 4) {
        let blur_px = q.params.y;
        let sat     = q.params.z;
        let img_flg = i32(q.params.w + 0.5);
        let tex_lin = (img_flg & 1) != 0;
        let is_pm   = (img_flg & 2) != 0;
        let dimmed  = (img_flg & 8) != 0;

        var tex_c = img_sharp;
        if (blur_px > 0.5) {
            let uv_lo = q.border_rgba.xy;
            let uv_hi = q.border_rgba.zw;
            let uv_span = max(uv_hi - uv_lo, vec2<f32>(1e-4, 1e-4));
            let r_uv = (blur_px / max(in.v_size, vec2<f32>(1.0, 1.0))) * uv_span;
            let max_lod = max(q.xform_t.w, 0.0);
            let tex_sz = vec2<f32>(textureDimensions(u_image, 0));
            let tex_per_px = (tex_sz * uv_span) / max(in.v_size, vec2<f32>(1.0, 1.0));
            let lod = clamp(log2(max(blur_px * max(tex_per_px.x, tex_per_px.y) * 0.5, 1.0)), 0.0, max_lod);
            let c_uv = clamp(in.v_uv, uv_lo, uv_hi);

            var acc = textureSampleLevel(u_image, u_img_samp, c_uv, lod) * 0.20;
            let d1 = r_uv * 0.35355339;
            acc = acc + textureSampleLevel(u_image, u_img_samp, clamp(c_uv + vec2<f32>(-d1.x, -d1.y), uv_lo, uv_hi), lod) * 0.10;
            acc = acc + textureSampleLevel(u_image, u_img_samp, clamp(c_uv + vec2<f32>( d1.x, -d1.y), uv_lo, uv_hi), lod) * 0.10;
            acc = acc + textureSampleLevel(u_image, u_img_samp, clamp(c_uv + vec2<f32>(-d1.x,  d1.y), uv_lo, uv_hi), lod) * 0.10;
            acc = acc + textureSampleLevel(u_image, u_img_samp, clamp(c_uv + vec2<f32>( d1.x,  d1.y), uv_lo, uv_hi), lod) * 0.10;

            let d2 = r_uv * 0.70710678;
            acc = acc + textureSampleLevel(u_image, u_img_samp, clamp(c_uv + vec2<f32>(-r_uv.x,  0.0   ), uv_lo, uv_hi), lod) * 0.05;
            acc = acc + textureSampleLevel(u_image, u_img_samp, clamp(c_uv + vec2<f32>( r_uv.x,  0.0   ), uv_lo, uv_hi), lod) * 0.05;
            acc = acc + textureSampleLevel(u_image, u_img_samp, clamp(c_uv + vec2<f32>( 0.0,    -r_uv.y), uv_lo, uv_hi), lod) * 0.05;
            acc = acc + textureSampleLevel(u_image, u_img_samp, clamp(c_uv + vec2<f32>( 0.0,     r_uv.y), uv_lo, uv_hi), lod) * 0.05;
            acc = acc + textureSampleLevel(u_image, u_img_samp, clamp(c_uv + vec2<f32>(-d2.x,   -d2.y  ), uv_lo, uv_hi), lod) * 0.05;
            acc = acc + textureSampleLevel(u_image, u_img_samp, clamp(c_uv + vec2<f32>( d2.x,   -d2.y  ), uv_lo, uv_hi), lod) * 0.05;
            acc = acc + textureSampleLevel(u_image, u_img_samp, clamp(c_uv + vec2<f32>(-d2.x,    d2.y  ), uv_lo, uv_hi), lod) * 0.05;
            acc = acc + textureSampleLevel(u_image, u_img_samp, clamp(c_uv + vec2<f32>( d2.x,    d2.y  ), uv_lo, uv_hi), lod) * 0.05;
            tex_c = acc;
        }

        let img_a = clamp(tex_c.a, 0.0, 1.0);
        var rgb = tex_c.rgb;
        if (is_pm && img_a > 1e-4) {
            rgb = rgb / img_a;
        }
        /* WebGPU sRGB images use rgba8unorm-srgb (hardware-decoded to linear); DATA_LINEAR uses rgba8unorm */
        var rgb_lin = max(rgb, vec3<f32>(0.0));
        _ = tex_lin;

        if (abs(sat - 1.0) > 0.001) {
            let luma = dot(rgb_lin, vec3<f32>(0.2126, 0.7152, 0.0722));
            rgb_lin = max(mix(vec3<f32>(luma), rgb_lin, sat), vec3<f32>(0.0));
        }

        rgb_lin = rgb_lin * srgbToLin(clamp(q.fill_rgba.rgb, vec3<f32>(0.0), vec3<f32>(1.0)));
        if (dimmed) {
            rgb_lin = rgb_lin * 0.78;
        }
        let out_a = img_a * clamp(q.fill_rgba.a, 0.0, 1.0) * outer_cov * opacity;
        if (out_a <= 0.001) { discard; }
        return vec4<f32>(rgb_lin * out_a, out_a);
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
    } else if (bg_kind == 4) {
        fill_srgb = q.fill_rgba;
        if (q.params.w >= -0.001) {
            let sc = max(q.extra1.z, 1.0);
            let diag = (in.v_world_px.x * 0.927 + in.v_world_px.y * 0.375) / (520.0 * sc);
            let wave = fract(diag - q.params.w);
            var band = smoothstep(0.28, 0.0, abs(wave - 0.5));
            band = band * band * (3.0 - 2.0 * band);
            let base_luma = dot(fill_srgb.rgb, vec3<f32>(0.2126, 0.7152, 0.0722));
            let amp = select(0.48, 0.14, base_luma < 0.45);
            fill_srgb = vec4<f32>(mix(fill_srgb.rgb, vec3<f32>(1.0), band * amp), fill_srgb.a);
        }
    }

    let rim_srgb_in = q.extra1.x;
    let sheen_amt   = q.extra1.y;
    let light_perim = q.extra1.w;
    if (fill_srgb.a > 0.001 && abs(sheen_amt) > 0.0001) {
        let vy = clamp(in.v_local.y / max(in.v_size.y, 1.0), 0.0, 1.0);
        let sheen_v = (0.5 - vy) * 2.0;
        fill_srgb = vec4<f32>(
            clamp(fill_srgb.rgb + vec3<f32>(sheen_v * sheen_amt), vec3<f32>(0.0), vec3<f32>(1.0)),
            fill_srgb.a
        );
    }

    let fill_lin = srgbToLin(fill_srgb.rgb);
    let fill_a   = fill_srgb.a;
    var comb_pm  = fill_lin * fill_a;
    var comb_a   = fill_a;

    if ((rim_srgb_in > 0.001 || light_perim > 0.001) && (fill_a > 0.001 || bg_kind == 0)) {
        let rim_w = max(q.extra1.z, 1.0);
        let rim_ref_srgb = select(q.fill_rgba.rgb, fill_srgb.rgb, fill_a > 0.001);
        let base_luma = dot(rim_ref_srgb, vec3<f32>(0.2126, 0.7152, 0.0722));
        if (light_perim > 0.001 && base_luma > 0.45) {
            let perim_band = smoothstep(-(rim_w + 0.55 * aa), -0.35 * aa, d);
            if (perim_band > 0.001) {
                let pa = light_perim * perim_band;
                let p_lin = srgbToLin(vec3<f32>(0.059, 0.090, 0.165));
                comb_pm = p_lin * pa + comb_pm * (1.0 - pa);
                comb_a  = pa + comb_a * (1.0 - pa);
            }
            if (rim_srgb_in > 0.001) {
                let d_in = d + rim_w;
                let gloss_band = smoothstep(-(rim_w + 0.65 * aa), -0.35 * aa, d_in)
                               * smoothstep(0.45 * aa, -0.35 * aa, d_in);
                if (gloss_band > 0.001) {
                    let n_out = sdRoundBox4Grad(p, half_sz, q.radii);
                    let top_dir = pow(clamp(-n_out.y, 0.0, 1.0), 1.5);
                    let gm = gloss_band * top_dir;
                    if (gm > 0.001) {
                        let ga = clamp(rim_srgb_in * 4.8, 0.0, 0.85) * gm;
                        comb_pm = vec3<f32>(1.0) * ga + comb_pm * (1.0 - ga);
                        comb_a  = ga + comb_a * (1.0 - ga);
                    }
                }
            }
        } else if (rim_srgb_in > 0.001) {
            let rim_band = smoothstep(-(rim_w + 0.65 * aa), -0.35 * aa, d);
            if (rim_band > 0.001) {
                let n_out = sdRoundBox4Grad(p, half_sz, q.radii);
                let top_dir = pow(clamp(-n_out.y, 0.0, 1.0), 1.5);
                let rim_mask = rim_band * top_dir;
                if (rim_mask > 0.001) {
                    let light_boost = smoothstep(0.45, 0.85, base_luma);
                    let rim_srgb_a = mix(rim_srgb_in, clamp(rim_srgb_in * 4.5, 0.0, 0.55), light_boost);
                    let rim_target_srgb = mix(rim_ref_srgb, vec3<f32>(1.0), rim_srgb_a);
                    let rim_lin = srgbToLin(rim_target_srgb);
                    if (fill_a <= 0.001) {
                        let dst_lin = srgbToLin(rim_ref_srgb);
                        let dst_y   = dot(dst_lin, vec3<f32>(0.2126, 0.7152, 0.0722));
                        let rim_y   = dot(rim_lin, vec3<f32>(0.2126, 0.7152, 0.0722));
                        let ra_lin  = clamp((rim_y - dst_y) / max(1.0 - dst_y, 1e-4), 0.0, 1.0);
                        let ra      = clamp(rim_mask * ra_lin, 0.0, 1.0);
                        comb_pm = vec3<f32>(1.0) * ra + comb_pm * (1.0 - ra);
                        comb_a  = ra + comb_a * (1.0 - ra);
                    } else {
                        let alpha_lift = (1.0 - fill_a) * (rim_mask * rim_srgb_a);
                        let rim_add_pm = max(rim_lin - fill_lin, vec3<f32>(0.0)) * rim_mask;
                        comb_a  = min(1.0, fill_a + alpha_lift);
                        comb_pm = min(fill_lin * fill_a + rim_add_pm + rim_lin * alpha_lift, vec3<f32>(comb_a));
                    }
                }
            }
        }
    }

    let bw = q.params.y;
    if (bw > 0.01 && q.border_rgba.a > 0.001) {
        let inner_cov = smoothstep(0.5 * px_local, -0.5 * px_local, d + bw);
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
