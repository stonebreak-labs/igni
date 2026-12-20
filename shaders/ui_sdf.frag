#version 450

/*
 * Ignite UI v1.0 — First-Principles Linear-Light SDF & Post-FX Fragment Shader
 * Renders directly into RGBA16F linear light; final OETF + blue-noise dither
 * happens once in ui_blur.frag (Mode 2: Present).
 *
 * kind (params.x):
 *   0 = Analytical 4-corner SDF rounded rect (solid / linear / radial multi-stop gradient + border)
 *   1 = Gamma-correct linear-light FreeType2/HarfBuzz R8 glyph with subtle dark-mode stem darkening
 *   2 = Analytical single-quad Gaussian/erf rounded-box drop shadow
 *   3 = Multi-pass Kawase frosted backdrop blur clipped cleanly to 4-corner sdRoundBox
 *   4 = Rounded-rect clipped image
 */

struct UiQuad {
    vec4 rect;
    vec4 uv;
    vec4 fill_rgba;
    vec4 border_rgba;
    vec4 clip_rect;
    vec4 radii;
    vec4 params;
    vec4 xform_mat;
    vec4 xform_t;
    vec4 grad_s0;
    vec4 grad_s1;
    vec4 grad_s2;
    vec4 grad_s3;
    vec4 grad_pos;
    vec4 extra0;
    vec4 extra1;
};

layout(std430, set = 0, binding = 0) readonly buffer QuadBuf {
    UiQuad quads[];
};
layout(set = 0, binding = 1) uniform sampler2D u_atlas;
layout(set = 0, binding = 2) uniform sampler2D u_blur;

layout(push_constant) uniform PC {
    vec2  viewport;
    float scale;
    float time_sec;
} pc;

layout(location = 0) in vec2      v_local;
layout(location = 1) in vec2      v_size;
layout(location = 2) in vec2      v_uv;
layout(location = 3) in vec2      v_frag_px;
layout(location = 4) flat in uint v_idx;

layout(location = 0) out vec4 o_color;

vec3 srgbToLin(vec3 c) {
    vec3 lo = c / 12.92;
    vec3 hi = pow(max((c + 0.055) / 1.055, vec3(0.0)), vec3(2.4));
    return mix(hi, lo, lessThanEqual(c, vec3(0.04045)));
}

/* Exact 4-corner analytical SDF rounded box (radii = tl, tr, br, bl; screen Y-down) */
float sdRoundBox4(vec2 p, vec2 b, vec4 radii) {
    vec2 r2 = (p.x > 0.0) ? vec2(radii.y, radii.z) : vec2(radii.x, radii.w);
    float r = (p.y > 0.0) ? r2.y : r2.x;
    r = clamp(r, 0.0, min(b.x, b.y));
    vec2 q = abs(p) - b + vec2(r);
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

/* Abramowitz & Stegun 7.1.26 erf(x), max error < 1.5e-7 */
vec2 erfVec2(vec2 x) {
    vec2 s = sign(x);
    vec2 a = abs(x);
    vec2 t = 1.0 / (1.0 + 0.3275911 * a);
    vec2 y = 1.0 - (((((1.061405429 * t - 1.453152027) * t) + 1.421413741) * t - 0.284496736) * t + 0.254829592) * t * exp(-a * a);
    return s * y;
}

float erfScalar(float x) {
    float s = sign(x);
    float a = abs(x);
    float t = 1.0 / (1.0 + 0.3275911 * a);
    float y = 1.0 - (((((1.061405429 * t - 1.453152027) * t) + 1.421413741) * t - 0.284496736) * t + 0.254829592) * t * exp(-a * a);
    return s * y;
}

/* Horizontal rounded-box slice integral along X at vertical offset y */
float roundedBoxShadowX(float x, float y, float sigma, float corner, vec2 half_sz) {
    float delta = min(half_sz.y - corner - abs(y), 0.0);
    float curved = half_sz.x - corner + sqrt(max(0.0, corner * corner - delta * delta));
    vec2 integral = 0.5 + 0.5 * erfVec2((vec2(x) + vec2(-curved, curved)) * (0.70710678118 / sigma));
    return integral.y - integral.x;
}

/* Closed-form analytical Gaussian rounded-box shadow (Evan Wallace integral) */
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

vec4 evalGradient(UiQuad q, float t) {
    int n = clamp(int(q.xform_t.w + 0.5), 2, 4);
    float p0 = q.grad_pos.x;
    float p1 = q.grad_pos.y;
    float p2 = q.grad_pos.z;
    float p3 = q.grad_pos.w;

    if (t <= p0) return q.grad_s0;
    if (n == 2 || t <= p1) {
        float f = clamp((t - p0) / max(p1 - p0, 1e-4), 0.0, 1.0);
        return mix(q.grad_s0, q.grad_s1, f);
    }
    if (n == 3 || t <= p2) {
        float f = clamp((t - p1) / max(p2 - p1, 1e-4), 0.0, 1.0);
        return mix(q.grad_s1, q.grad_s2, f);
    }
    float f = clamp((t - p2) / max(p3 - p2, 1e-4), 0.0, 1.0);
    return mix(q.grad_s2, q.grad_s3, f);
}

void main() {
    UiQuad q = quads[v_idx];
    if (v_frag_px.x < q.clip_rect.x - 1.0 || v_frag_px.y < q.clip_rect.y - 1.0 ||
        v_frag_px.x > q.clip_rect.z + 1.0 || v_frag_px.y > q.clip_rect.w + 1.0) {
        discard;
    }

    float clip_mask = 1.0;
    float max_cr = max(max(q.extra0.x, q.extra0.y), max(q.extra0.z, q.extra0.w));
    if (max_cr > 0.5) {
        vec2 c_half = max((q.clip_rect.zw - q.clip_rect.xy) * 0.5, vec2(0.5));
        vec2 c_pt   = v_frag_px - (q.clip_rect.xy + c_half);
        float d_clip = sdRoundBox4(c_pt, c_half, q.extra0);
        clip_mask = smoothstep(0.5, -0.5, d_clip);
        if (clip_mask <= 0.001) discard;
    } else if (v_frag_px.x < q.clip_rect.x || v_frag_px.y < q.clip_rect.y ||
               v_frag_px.x > q.clip_rect.z || v_frag_px.y > q.clip_rect.w) {
        discard;
    }

    int kind = int(q.params.x + 0.5);
    float opacity = clamp(q.xform_t.z, 0.0, 1.0) * clip_mask;

    if (kind == 1) {
        /* OLED-ideal grayscale linear-light glyph coverage:
         * Smooth analytical dual-envelope CIE L* foreground-luminance calibration paired
         * with FreeType native stem darkening:
         *   - Dark ink on light (fg_p -> 0): cov_dark = 1 - (1 - cov)^1.95
         *     (compensates RGBA16F linear->sRGB stem washout with finite slope at cov=0 -> zero halo)
         *   - Light ink on dark (fg_p -> 1): cov_light = cov^1.48
         *     (neutralizes linear->sRGB OLED irradiation bloat without roping curves)
         *   - Continuous CIE L* blend (fg_p = Y^(1/3)) keeps perceived stroke weight
         *     uniform across white, muted gray, saturated accents, and dark ink.
         */
        float cov = texture(u_atlas, v_uv).r;
        if (cov <= 0.002) discard;
        vec3 lin = srgbToLin(q.fill_rgba.rgb);
        float fg_luma = dot(lin, vec3(0.2126, 0.7152, 0.0722));
        float fg_p = pow(clamp(fg_luma, 0.0, 1.0), 1.0 / 3.0);
        float cov_dark  = 1.0 - pow(max(1.0 - cov, 0.0), 1.95);
        float cov_light = pow(cov, 1.48);
        cov = mix(cov_dark, cov_light, fg_p);
        float a = cov * q.fill_rgba.a * opacity;
        if (a <= 0.001) discard;
        o_color = vec4(lin * a, a);
        return;
    }

    vec2 half_sz = v_size * 0.5;
    vec2 p = v_local - half_sz;

    if (kind == 2) {
        /* Analytical single-quad Gaussian/erf rounded-box drop shadow */
        float sigma = max(q.uv.z * 0.5, 0.5);
        float spread = q.uv.w;
        vec2 sh_half = max(half_sz + vec2(spread), vec2(0.5));
        float avg_r = 0.25 * (q.radii.x + q.radii.y + q.radii.z + q.radii.w);
        float corner = clamp(avg_r + max(spread, 0.0), 0.0, min(sh_half.x, sh_half.y));
        float cov = roundedBoxShadow(sh_half, p, sigma, corner);
        float a = cov * q.fill_rgba.a * opacity;
        if (a <= 0.0005) discard;
        vec3 lin = srgbToLin(q.fill_rgba.rgb);
        o_color = vec4(lin * a, a);
        return;
    }

    float d = sdRoundBox4(p, half_sz, q.radii);
    float det = abs(q.xform_mat.x * q.xform_mat.w - q.xform_mat.y * q.xform_mat.z);
    float px_local = inversesqrt(max(det, 1e-4));
    vec2 grad_d = vec2(dFdxFine(d), dFdyFine(d));
    float aa = clamp(length(grad_d), 0.85 * px_local, 1.15 * px_local);
    float outer_cov = smoothstep(0.5 * aa, -0.5 * aa, d);
    if (outer_cov <= 0.001) discard;

    if (kind == 3) {
        /* Multi-pass Kawase frosted backdrop blur (already in linear RGBA16F) */
        vec2 uv_screen = clamp(v_frag_px / max(pc.viewport, vec2(1.0)), vec2(0.0), vec2(1.0));
        vec4 blur_lin = texture(u_blur, uv_screen);
        float a = outer_cov * opacity;
        if (a <= 0.001) discard;
        o_color = vec4(blur_lin.rgb * a, a);
        return;
    }

    /* kind == 0: Rounded Rect (solid, linear gradient, or radial gradient) + zero-halo border */
    int bg_kind = int(q.params.z + 0.5);
    vec4 fill_srgb = vec4(0.0);
    if (bg_kind == 1) {
        fill_srgb = q.fill_rgba;
    } else if (bg_kind == 2) {
        vec2 uv_n = v_local / max(v_size, vec2(1.0));
        float ang = q.params.w;
        vec2 dir = vec2(cos(ang), sin(ang));
        float t = clamp(dot(uv_n - vec2(0.5), dir) + 0.5, 0.0, 1.0);
        fill_srgb = evalGradient(q, t);
    } else if (bg_kind == 3) {
        vec2 uv_n = v_local / max(v_size, vec2(1.0));
        float t = clamp(length((uv_n - vec2(0.5)) * 2.0), 0.0, 1.0);
        fill_srgb = evalGradient(q, t);
    }

    vec3 fill_lin = srgbToLin(fill_srgb.rgb);
    float fill_a  = fill_srgb.a;
    vec3 comb_pm  = fill_lin * fill_a;
    float comb_a  = fill_a;

    float bw = q.params.y;
    if (bw > 0.01 && q.border_rgba.a > 0.001) {
        /* Composite straight border over straight fill BEFORE outer silhouette mask -> 0 corner halo! */
        float inner_cov = smoothstep(0.5 * aa, -0.5 * aa, d + bw);
        float border_t  = clamp(1.0 - inner_cov, 0.0, 1.0);
        float b_a       = q.border_rgba.a * border_t;
        vec3  b_pm      = srgbToLin(q.border_rgba.rgb) * b_a;
        comb_pm = b_pm + comb_pm * (1.0 - b_a);
        comb_a  = b_a  + comb_a  * (1.0 - b_a);
    }

    float mask = outer_cov * opacity;
    float out_a = comb_a * mask;
    if (out_a <= 0.001) discard;
    o_color = vec4(comb_pm * mask, out_a);
}
