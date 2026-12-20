// Ignite UI — WebGPU (WGSL) Analytical SDF UI Shader
// Consumes the exact 96-byte std430 iui_quad_t buffer produced by libigniteui_core (WASM).

struct Uniforms {
    viewport : vec2<f32>,
    _pad     : vec2<f32>,
};

struct Quad {
    rect        : vec4<f32>, // x, y, w, h in physical px
    uv          : vec4<f32>, // u0, v0, u1, v1 (or primitive params)
    fill_rgba   : vec4<f32>,
    border_rgba : vec4<f32>,
    clip_rect   : vec4<f32>, // x0, y0, x1, y1
    params      : vec4<f32>, // x=radius/thick, y=border/glow, z=kind, w=aux
};

@group(0) @binding(0) var<uniform> u_cfg : Uniforms;
@group(0) @binding(1) var<storage, read> u_quads : array<Quad>;
@group(0) @binding(2) var u_atlas_tex : texture_2d<f32>;
@group(0) @binding(3) var u_atlas_smp : sampler;

struct VsOut {
    @builtin(position) pos     : vec4<f32>,
    @location(0) local_px      : vec2<f32>,
    @location(1) size_px       : vec2<f32>,
    @location(2) uv            : vec2<f32>,
    @location(3) fill_rgba     : vec4<f32>,
    @location(4) border_rgba   : vec4<f32>,
    @location(5) clip_rect     : vec4<f32>,
    @location(6) params        : vec4<f32>,
    @location(7) frag_px       : vec2<f32>,
    @location(8) @interpolate(flat) uv_rect : vec4<f32>,
};

@vertex
fn vs_main(@builtin(vertex_index) vid : u32, @builtin(instance_index) iid : u32) -> VsOut {
    var corners = array<vec2<f32>, 6>(
        vec2<f32>(0.0, 0.0), vec2<f32>(1.0, 0.0), vec2<f32>(0.0, 1.0),
        vec2<f32>(1.0, 0.0), vec2<f32>(1.0, 1.0), vec2<f32>(0.0, 1.0)
    );
    let c = corners[vid];
    let q = u_quads[iid];
    let px = q.rect.xy + c * q.rect.zw;
    let ndc = vec2<f32>(
        (px.x / max(u_cfg.viewport.x, 1.0)) * 2.0 - 1.0,
        1.0 - (px.y / max(u_cfg.viewport.y, 1.0)) * 2.0
    );

    var o : VsOut;
    o.pos = vec4<f32>(ndc, 0.0, 1.0);
    o.local_px = c * q.rect.zw;
    o.size_px = q.rect.zw;
    o.uv = mix(q.uv.xy, q.uv.zw, c);
    o.fill_rgba = q.fill_rgba;
    o.border_rgba = q.border_rgba;
    o.clip_rect = q.clip_rect;
    o.params = q.params;
    o.frag_px = px;
    o.uv_rect = q.uv;
    return o;
}

fn sd_round_box(p : vec2<f32>, b : vec2<f32>, r : f32) -> f32 {
    let q = abs(p) - b + vec2<f32>(r);
    return min(max(q.x, q.y), 0.0) + length(max(q, vec2<f32>(0.0))) - r;
}

@fragment
fn fs_main(in : VsOut) -> @location(0) vec4<f32> {
    if (in.frag_px.x < in.clip_rect.x || in.frag_px.y < in.clip_rect.y ||
        in.frag_px.x > in.clip_rect.z || in.frag_px.y > in.clip_rect.w) {
        discard;
    }

    let kind = i32(in.params.z + 0.5);

    if (kind == 1) {
        let cov = textureSample(u_atlas_tex, u_atlas_smp, in.uv).a;
        let a = cov * in.fill_rgba.a;
        if (a <= 0.002) { discard; }
        return vec4<f32>(in.fill_rgba.rgb * a, a);
    }

    let half_sz = in.size_px * 0.5;
    let p = in.local_px - half_sz;
    let r = clamp(in.params.x, 0.0, min(half_sz.x, half_sz.y));
    let bw = in.params.y;

    if (kind == 5) {
        let thick = max(in.params.x, 1.0);
        let half_t = thick * 0.5;
        let ring_r = min(half_sz.x, half_sz.y) - half_t - 0.5;
        let dist_ring = abs(length(p) - ring_r) - half_t;
        let track_cov = clamp(0.5 - dist_ring, 0.0, 1.0);
        let prog = clamp(in.params.y, 0.0, 1.0);
        var arc_cov = 0.0;
        if (prog > 0.001) {
            if (prog >= 0.999) {
                arc_cov = track_cov;
            } else {
                let two_pi = 6.28318530718;
                var ang = atan2(p.y, p.x) - in.params.w;
                ang = ang - two_pi * floor(ang / two_pi);
                let sweep = prog * two_pi;
                if (ang <= sweep) { arc_cov = track_cov; }
                let cap0 = vec2<f32>(cos(in.params.w), sin(in.params.w)) * ring_r;
                let cap1 = vec2<f32>(cos(in.params.w + sweep), sin(in.params.w + sweep)) * ring_r;
                let c0 = clamp(0.5 - (length(p - cap0) - half_t), 0.0, 1.0);
                let c1 = clamp(0.5 - (length(p - cap1) - half_t), 0.0, 1.0);
                arc_cov = max(arc_cov, max(c0, c1));
            }
        }
        let tr_a = in.border_rgba.a * track_cov;
        let tr_pm = in.border_rgba.rgb * tr_a;
        let ar_a = in.fill_rgba.a * arc_cov;
        let ar_pm = in.fill_rgba.rgb * ar_a;
        let out_pm = ar_pm + tr_pm * (1.0 - ar_a);
        let out_a = ar_a + tr_a * (1.0 - ar_a);
        if (out_a <= 0.002) { discard; }
        return vec4<f32>(out_pm, out_a);
    }

    if (kind == 6) {
        let pa = in.local_px - in.uv_rect.xy;
        let ba = in.uv_rect.zw - in.uv_rect.xy;
        if (in.params.w > 0.5 && ba.x > 0.25) {
            if (pa.x < 0.0 || pa.x >= ba.x) { discard; }
        }
        let denom = max(dot(ba, ba), 1e-5);
        let h = clamp(dot(pa, ba) / denom, 0.0, 1.0);
        let dist = length(pa - ba * h) - max(in.params.x, 0.5);
        let glow = max(in.params.y, 0.0);
        if (dist > glow + 1.5) { discard; }
        let core_cov = clamp(0.5 - dist, 0.0, 1.0);
        var glow_cov = 0.0;
        if (glow > 0.25) { glow_cov = exp(-max(dist, 0.0) / max(glow * 0.42, 0.5)) * 0.36; }
        let cov = clamp(max(core_cov, glow_cov), 0.0, 1.0);
        let a = in.fill_rgba.a * cov;
        if (a <= 0.002) { discard; }
        return vec4<f32>(in.fill_rgba.rgb * a, a);
    }

    let d = sd_round_box(p, half_sz, r);
    let outer_cov = clamp(0.5 - d, 0.0, 1.0);
    if (outer_cov <= 0.002) { discard; }

    if (bw > 0.01 && in.border_rgba.a > 0.002) {
        let inner_cov = clamp(0.5 - (d + bw), 0.0, 1.0);
        let stroke_w = clamp(outer_cov - inner_cov, 0.0, 1.0);
        let bdr_a = in.border_rgba.a * stroke_w;
        let bdr_pm = in.border_rgba.rgb * bdr_a;
        let base_a = in.fill_rgba.a * outer_cov;
        let base_pm = in.fill_rgba.rgb * base_a;
        let out_pm = bdr_pm + base_pm * (1.0 - bdr_a);
        let out_a = bdr_a + base_a * (1.0 - bdr_a);
        if (out_a <= 0.002) { discard; }
        return vec4<f32>(out_pm, out_a);
    }

    let a = in.fill_rgba.a * outer_cov;
    if (a <= 0.002) { discard; }
    return vec4<f32>(in.fill_rgba.rgb * a, a);
}
