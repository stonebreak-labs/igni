#version 300 es
precision highp float;
precision highp int;

/*
 * Ignite UI v1.0 — WebGL2 GLSL ES 3.00 Full Post-FX SDF Fragment Shader
 * 100% mathematical parity with Vulkan GLSL 450 & WebGPU WGSL.
 */

uniform vec2      u_viewport;
uniform sampler2D u_quad_tex;
uniform sampler2D u_atlas;
uniform sampler2D u_blur;
uniform int       u_linear_rt; /* 1 = RGBA16F linear target, 0 = RGBA8 sRGB fallback */

in vec2 v_local;
in vec2 v_size;
in vec2 v_uv;
in vec2 v_frag_px;
flat in int v_idx;

out vec4 o_color;

vec4 fetchField(int qidx, int field) {
    int tx = (qidx & 63) * 16 + field;
    int ty = qidx >> 6;
    return texelFetch(u_quad_tex, ivec2(tx, ty), 0);
}

vec3 srgbToLin(vec3 c) {
    vec3 lo = c / 12.92;
    vec3 hi = pow(max((c + 0.055) / 1.055, vec3(0.0)), vec3(2.4));
    return mix(hi, lo, lessThanEqual(c, vec3(0.04045)));
}

vec3 encodeOut(vec3 srgb_col) {
    return (u_linear_rt != 0) ? srgbToLin(srgb_col) : srgb_col;
}

float sdRoundBox4(vec2 p, vec2 b, vec4 radii) {
    vec2 r2 = (p.x > 0.0) ? vec2(radii.y, radii.z) : vec2(radii.x, radii.w);
    float r = (p.y > 0.0) ? r2.y : r2.x;
    r = clamp(r, 0.0, min(b.x, b.y));
    vec2 q = abs(p) - b + vec2(r);
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

vec2 erfVec2(vec2 x) {
    vec2 s = sign(x);
    vec2 a = abs(x);
    vec2 t = 1.0 / (1.0 + 0.3275911 * a);
    vec2 y = 1.0 - (((((1.061405429 * t - 1.453152027) * t) + 1.421413741) * t - 0.284496736) * t + 0.254829592) * t * exp(-a * a);
    return s * y;
}

float roundedBoxShadowX(float x, float y, float sigma, float corner, vec2 half_sz) {
    float delta = min(half_sz.y - corner - abs(y), 0.0);
    float curved = half_sz.x - corner + sqrt(max(0.0, corner * corner - delta * delta));
    vec2 integral = 0.5 + 0.5 * erfVec2((vec2(x) + vec2(-curved, curved)) * (0.70710678118 / sigma));
    return integral.y - integral.x;
}

float roundedBoxShadow(vec2 half_sz, vec2 pt, float sigma, float corner) {
    float low = pt.y - half_sz.y;
    float high = pt.y + half_sz.y;
    float start = clamp(-3.0 * sigma, low, high);
    float end = clamp(3.0 * sigma, low, high);
    if (end <= start + 1e-4) return 0.0;
    float step_y = (end - start) / 4.0;
    float y = start + step_y * 0.5;
    float acc = 0.0;
    const float inv_sqrt2pi = 0.3989422804014327;
    for (int i = 0; i < 4; i++) {
        float w = (inv_sqrt2pi / sigma) * exp(-0.5 * (y * y) / (sigma * sigma)) * step_y;
        acc += roundedBoxShadowX(pt.x, pt.y - y, sigma, corner, half_sz) * w;
        y += step_y;
    }
    return clamp(acc, 0.0, 1.0);
}

vec4 evalGradient(int qidx, float t, float stop_count_f) {
    int n = clamp(int(stop_count_f + 0.5), 2, 4);
    vec4 s0 = fetchField(qidx, 9);
    vec4 s1 = fetchField(qidx, 10);
    vec4 s2 = fetchField(qidx, 11);
    vec4 s3 = fetchField(qidx, 12);
    vec4 gp = fetchField(qidx, 13);
    if (t <= gp.x) return s0;
    if (n == 2 || t <= gp.y) return mix(s0, s1, clamp((t - gp.x) / max(gp.y - gp.x, 1e-4), 0.0, 1.0));
    if (n == 3 || t <= gp.z) return mix(s1, s2, clamp((t - gp.y) / max(gp.z - gp.y, 1e-4), 0.0, 1.0));
    return mix(s2, s3, clamp((t - gp.z) / max(gp.w - gp.z, 1e-4), 0.0, 1.0));
}

void main() {
    vec4 clip_rect = fetchField(v_idx, 4);
    if (v_frag_px.x < clip_rect.x - 1.0 || v_frag_px.y < clip_rect.y - 1.0 ||
        v_frag_px.x > clip_rect.z + 1.0 || v_frag_px.y > clip_rect.w + 1.0) {
        discard;
    }

    vec4 clip_radii = fetchField(v_idx, 14);
    float clip_mask = 1.0;
    float max_cr = max(max(clip_radii.x, clip_radii.y), max(clip_radii.z, clip_radii.w));
    if (max_cr > 0.5) {
        vec2 c_half = max((clip_rect.zw - clip_rect.xy) * 0.5, vec2(0.5));
        vec2 c_pt   = v_frag_px - (clip_rect.xy + c_half);
        float d_clip = sdRoundBox4(c_pt, c_half, clip_radii);
        clip_mask = smoothstep(0.5, -0.5, d_clip);
        if (clip_mask <= 0.001) discard;
    } else if (v_frag_px.x < clip_rect.x || v_frag_px.y < clip_rect.y ||
               v_frag_px.x > clip_rect.z || v_frag_px.y > clip_rect.w) {
        discard;
    }

    vec4 uv_rect     = fetchField(v_idx, 1);
    vec4 fill_rgba   = fetchField(v_idx, 2);
    vec4 border_rgba = fetchField(v_idx, 3);
    vec4 radii       = fetchField(v_idx, 5);
    vec4 params      = fetchField(v_idx, 6);
    vec4 xform_t     = fetchField(v_idx, 8);

    int kind = int(params.x + 0.5);
    float opacity = clamp(xform_t.z, 0.0, 1.0) * clip_mask;

    if (kind == 1) {
        float cov = texture(u_atlas, v_uv).a;
        if (cov <= 0.002) discard;
        vec3 lin = srgbToLin(fill_rgba.rgb);
        if (u_linear_rt != 0) {
            float fg_luma = dot(lin, vec3(0.2126, 0.7152, 0.0722));
            float fg_p = pow(clamp(fg_luma, 0.0, 1.0), 1.0 / 3.0);
            float cov_dark  = 1.0 - pow(max(1.0 - cov, 0.0), 1.95);
            float cov_light = pow(cov, 1.48);
            cov = mix(cov_dark, cov_light, fg_p);
        }
        float a = cov * fill_rgba.a * opacity;
        if (a <= 0.001) discard;
        vec3 col = (u_linear_rt != 0) ? lin : fill_rgba.rgb;
        o_color = vec4(col * a, a);
        return;
    }

    vec2 half_sz = v_size * 0.5;
    vec2 p = v_local - half_sz;

    if (kind == 2) {
        float sigma = max(uv_rect.z * 0.5, 0.5);
        float spread = uv_rect.w;
        vec2 sh_half = max(half_sz + vec2(spread), vec2(0.5));
        float avg_r = 0.25 * (radii.x + radii.y + radii.z + radii.w);
        float corner = clamp(avg_r + max(spread, 0.0), 0.0, min(sh_half.x, sh_half.y));
        float cov = roundedBoxShadow(sh_half, p, sigma, corner);
        float a = cov * fill_rgba.a * opacity;
        if (a <= 0.0005) discard;
        vec3 col = encodeOut(fill_rgba.rgb);
        o_color = vec4(col * a, a);
        return;
    }

    vec4 xform_mat   = fetchField(v_idx, 7);
    float d = sdRoundBox4(p, half_sz, radii);
    float det = abs(xform_mat.x * xform_mat.w - xform_mat.y * xform_mat.z);
    float px_local = inversesqrt(max(det, 1e-4));
    vec2 grad_d = vec2(dFdx(d), dFdy(d));
    float aa = clamp(length(grad_d), 0.85 * px_local, 1.15 * px_local);
    float outer_cov = smoothstep(0.5 * aa, -0.5 * aa, d);
    if (outer_cov <= 0.001) discard;

    if (kind == 3) {
        vec2 vp = max(u_viewport, vec2(1.0));
        vec2 uv_screen = clamp(vec2(v_frag_px.x / vp.x, 1.0 - v_frag_px.y / vp.y), vec2(0.0), vec2(1.0));
        vec4 blur_c = texture(u_blur, uv_screen);
        float a = outer_cov * opacity;
        if (a <= 0.001) discard;
        o_color = vec4(blur_c.rgb * a, a);
        return;
    }

    int bg_kind = int(params.z + 0.5);
    vec4 fill_srgb = vec4(0.0);
    if (bg_kind == 1) {
        fill_srgb = fill_rgba;
    } else if (bg_kind == 2) {
        vec2 uv_n = v_local / max(v_size, vec2(1.0));
        float ang = params.w;
        vec2 dir = vec2(cos(ang), sin(ang));
        float t = clamp(dot(uv_n - vec2(0.5), dir) + 0.5, 0.0, 1.0);
        fill_srgb = evalGradient(v_idx, t, xform_t.w);
    } else if (bg_kind == 3) {
        vec2 uv_n = v_local / max(v_size, vec2(1.0));
        float t = clamp(length((uv_n - vec2(0.5)) * 2.0), 0.0, 1.0);
        fill_srgb = evalGradient(v_idx, t, xform_t.w);
    }

    vec3 fill_c  = encodeOut(fill_srgb.rgb);
    float fill_a = fill_srgb.a;
    vec3 comb_pm = fill_c * fill_a;
    float comb_a = fill_a;

    float bw = params.y;
    if (bw > 0.01 && border_rgba.a > 0.001) {
        float inner_cov = smoothstep(0.5 * aa, -0.5 * aa, d + bw);
        float border_t  = clamp(1.0 - inner_cov, 0.0, 1.0);
        float b_a       = border_rgba.a * border_t;
        vec3  b_pm      = encodeOut(border_rgba.rgb) * b_a;
        comb_pm = b_pm + comb_pm * (1.0 - b_a);
        comb_a  = b_a  + comb_a  * (1.0 - b_a);
    }

    float mask  = outer_cov * opacity;
    float out_a = comb_a * mask;
    if (out_a <= 0.001) discard;
    o_color = vec4(comb_pm * mask, out_a);
}
