// Ignite UI v1.0 — WebGPU WGSL Dual Kawase Blur & Single Linear->sRGB Present Pass

struct BlurPC {
    texel_size : vec2<f32>,
    offset     : f32,
    mode       : f32, // 0=downsample, 1=upsample, 2=present, 3=drs_upsample
    uv_max     : vec2<f32>,
    _pad       : vec2<f32>,
};

@group(0) @binding(0) var<uniform> pc : BlurPC;
@group(0) @binding(1) var u_src  : texture_2d<f32>;
@group(0) @binding(2) var u_samp : sampler;

struct VsOut {
    @builtin(position) clip_pos : vec4<f32>,
    @location(0) v_uv           : vec2<f32>,
};

@vertex
fn vs_main(@builtin(vertex_index) vid : u32) -> VsOut {
    var pos = array<vec2<f32>, 3>(
        vec2<f32>(-1.0, -1.0),
        vec2<f32>( 3.0, -1.0),
        vec2<f32>(-1.0,  3.0)
    );
    let p = pos[vid];
    var out : VsOut;
    out.clip_pos = vec4<f32>(p, 0.0, 1.0);
    out.v_uv     = vec2<f32>(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);
    return out;
}

fn linToSrgb(c : vec3<f32>) -> vec3<f32> {
    let cl = clamp(c, vec3<f32>(0.0), vec3<f32>(1.0));
    let lo = cl * 12.92;
    let hi = 1.055 * pow(max(cl, vec3<f32>(0.0)), vec3<f32>(1.0 / 2.4)) - vec3<f32>(0.055);
    return select(hi, lo, cl <= vec3<f32>(0.0031308));
}

fn hash21(p : vec2<f32>) -> f32 {
    var p3 = fract(vec3<f32>(p.x, p.y, p.x) * 0.1031);
    p3 = p3 + vec3<f32>(dot(p3, p3.yzx + vec3<f32>(33.33)));
    return fract((p3.x + p3.y) * p3.z);
}

fn blueNoiseDither(px : vec2<f32>) -> f32 {
    let ip = floor(px);
    let c = hash21(ip);
    let n = hash21(ip + vec2<f32>( 0.0,  1.0));
    let s = hash21(ip + vec2<f32>( 0.0, -1.0));
    let e = hash21(ip + vec2<f32>( 1.0,  0.0));
    let w = hash21(ip + vec2<f32>(-1.0,  0.0));
    let hp = c - 0.25 * (n + s + e + w);
    return hp * (0.45 / 255.0);
}

@fragment
fn fs_main(in : VsOut) -> @location(0) vec4<f32> {
    let m = i32(pc.mode + 0.5);
    let uv_hi = max(pc.uv_max, vec2<f32>(1e-4, 1e-4));
    let uv = in.v_uv * uv_hi;
    let uv_lo = min(pc.texel_size * 0.5, uv_hi * 0.5);
    let uv_cl_hi = max(uv_lo, uv_hi - pc.texel_size * 0.5);
    let hp = pc.texel_size * pc.offset;

    if (m == 0) {
        var sum = textureSample(u_src, u_samp, clamp(uv, uv_lo, uv_cl_hi)) * 4.0;
        sum = sum + textureSample(u_src, u_samp, clamp(uv + vec2<f32>(-hp.x, -hp.y), uv_lo, uv_cl_hi));
        sum = sum + textureSample(u_src, u_samp, clamp(uv + vec2<f32>( hp.x, -hp.y), uv_lo, uv_cl_hi));
        sum = sum + textureSample(u_src, u_samp, clamp(uv + vec2<f32>(-hp.x,  hp.y), uv_lo, uv_cl_hi));
        sum = sum + textureSample(u_src, u_samp, clamp(uv + vec2<f32>( hp.x,  hp.y), uv_lo, uv_cl_hi));
        return sum * 0.125;
    }

    if (m == 1) {
        var sum = vec4<f32>(0.0);
        sum = sum + textureSample(u_src, u_samp, clamp(uv + vec2<f32>(-hp.x * 2.0, 0.0), uv_lo, uv_cl_hi));
        sum = sum + textureSample(u_src, u_samp, clamp(uv + vec2<f32>( hp.x * 2.0, 0.0), uv_lo, uv_cl_hi));
        sum = sum + textureSample(u_src, u_samp, clamp(uv + vec2<f32>(0.0, -hp.y * 2.0), uv_lo, uv_cl_hi));
        sum = sum + textureSample(u_src, u_samp, clamp(uv + vec2<f32>(0.0,  hp.y * 2.0), uv_lo, uv_cl_hi));
        sum = sum + textureSample(u_src, u_samp, clamp(uv + vec2<f32>(-hp.x, -hp.y), uv_lo, uv_cl_hi)) * 2.0;
        sum = sum + textureSample(u_src, u_samp, clamp(uv + vec2<f32>( hp.x, -hp.y), uv_lo, uv_cl_hi)) * 2.0;
        sum = sum + textureSample(u_src, u_samp, clamp(uv + vec2<f32>(-hp.x,  hp.y), uv_lo, uv_cl_hi)) * 2.0;
        sum = sum + textureSample(u_src, u_samp, clamp(uv + vec2<f32>( hp.x,  hp.y), uv_lo, uv_cl_hi)) * 2.0;
        return sum / 12.0;
    }

    if (m == 3) {
        return textureSample(u_src, u_samp, clamp(uv, uv_lo, uv_cl_hi));
    }

    let lin = textureSample(u_src, u_samp, clamp(uv, uv_lo, uv_cl_hi));
    let a = clamp(lin.a, 0.0, 1.0);
    if (a <= 1e-5) { return vec4<f32>(0.0); }
    let straight_lin = lin.rgb / a;
    var srgb = linToSrgb(straight_lin);
    let dither = blueNoiseDither(in.clip_pos.xy);
    srgb = clamp(srgb + vec3<f32>(dither), vec3<f32>(0.0), vec3<f32>(1.0));
    return vec4<f32>(srgb * a, a);
}
