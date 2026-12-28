#version 450

/*
 * Igni v1.0 — First-Principles Linear-Light SDF & Post-FX Fragment Shader
 * Renders directly into RGBA16F linear light; final OETF + blue-noise dither
 * happens once in ui_blur.frag (Mode 2: Present).
 *
 * kind (params.x):
 *   0 = Analytical 4-corner SDF rounded rect (solid / linear / radial multi-stop gradient + border)
 *   1 = Gamma-correct linear-light FreeType2/HarfBuzz R8 glyph with subtle dark-mode stem darkening
 *   2 = Analytical single-quad Gaussian/erf rounded-box drop shadow
 *   3 = Multi-pass Kawase frosted backdrop blur clipped cleanly to 4-corner sdRoundBox
 *   4 = Rounded-rect clipped image
 *   5 = Full-color RGBA8 emoji glyph (premultiplied sRGB in u_image color atlas, linear-light composited)
 *   6 = Linear-light 3x horizontal LCD subpixel glyph (dual-source blend, 4-phase X)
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
layout(set = 1, binding = 0) uniform sampler2D u_image;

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
layout(location = 5) in vec2      v_world_px;

#ifndef IG_NO_DUAL_SRC
layout(location = 0, index = 0) out vec4 o_color;
layout(location = 0, index = 1) out vec4 o_blend;

void emitPremul(vec4 pm) {
    o_color = pm;
    o_blend = vec4(pm.a);
}
#else
layout(location = 0) out vec4 o_color;

void emitPremul(vec4 pm) {
    o_color = pm;
}
#endif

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

/* Exact per-pixel analytical outward unit gradient of sdRoundBox4 (zero 2x2 quad blockiness) */
vec2 sdRoundBox4Grad(vec2 p, vec2 b, vec4 radii) {
    vec2 r2 = (p.x > 0.0) ? vec2(radii.y, radii.z) : vec2(radii.x, radii.w);
    float r = clamp((p.y > 0.0) ? r2.y : r2.x, 0.0, min(b.x, b.y));
    vec2 s = vec2(p.x >= 0.0 ? 1.0 : -1.0, p.y >= 0.0 ? 1.0 : -1.0);
    vec2 q = abs(p) - b + vec2(r);
    if (q.x > 0.0 || q.y > 0.0) {
        vec2 g = max(q, vec2(0.0));
        return s * (g / max(length(g), 1e-5));
    }
    return (q.x > q.y) ? vec2(s.x, 0.0) : vec2(0.0, s.y);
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

/* Closed-form analytical Gaussian rounded-box shadow (2-point truncated-Gaussian quadrature) */
float roundedBoxShadow(vec2 half_sz, vec2 pt, float sigma, float corner) {
    if (abs(pt.x) - half_sz.x > 2.35 * sigma || abs(pt.y) - half_sz.y > 2.35 * sigma) {
        return 0.0;
    }
    float low = pt.y - half_sz.y;
    float high = pt.y + half_sz.y;
    float start = clamp(-3.0 * sigma, low, high);
    float end = clamp(3.0 * sigma, low, high);
    if (end <= start + 1e-4) return 0.0;

    float inv_sigma = 1.0 / sigma;
    vec2 ab = vec2(start, end) * inv_sigma;
    vec2 erf_ab = erfVec2(ab * 0.70710678118);
    float total_w = 0.5 * (erf_ab.y - erf_ab.x);
    if (total_w <= 1e-5) return 0.0;

    float flat_y = half_sz.y - corner;
    if (abs(pt.y - start) <= flat_y && abs(pt.y - end) <= flat_y) {
        return clamp(total_w * roundedBoxShadowX(pt.x, 0.0, sigma, corner, half_sz), 0.0, 1.0);
    }

    vec2 phi_ab = 0.3989422804014327 * exp(-0.5 * ab * ab);
    float mu = (phi_ab.x - phi_ab.y) / total_w;
    float var = max(0.0, 1.0 + (ab.x * phi_ab.x - ab.y * phi_ab.y) / total_w - mu * mu);
    float sd = sqrt(var);
    float y0 = clamp((mu - sd) * sigma, start, end);
    float y1 = clamp((mu + sd) * sigma, start, end);
    float s0 = roundedBoxShadowX(pt.x, pt.y - y0, sigma, corner, half_sz);
    float s1 = roundedBoxShadowX(pt.x, pt.y - y1, sigma, corner, half_sz);
    return clamp(0.5 * total_w * (s0 + s1), 0.0, 1.0);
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
    bool oriented_clip = (q.extra0.x < -0.5);
    vec2 clip_pt  = oriented_clip ? v_world_px : v_frag_px;
    vec4 clip_rad = oriented_clip ? max(-q.extra0 - vec4(1.0), vec4(0.0)) : q.extra0;
    float det_c   = abs(q.xform_mat.x * q.xform_mat.w - q.xform_mat.y * q.xform_mat.z);
    float clip_aa = oriented_clip ? inversesqrt(max(det_c, 1e-4)) : 1.0;

    if (clip_pt.x < q.clip_rect.x - clip_aa || clip_pt.y < q.clip_rect.y - clip_aa ||
        clip_pt.x > q.clip_rect.z + clip_aa || clip_pt.y > q.clip_rect.w + clip_aa) {
        discard;
    }

    float clip_mask = 1.0;
    float max_cr = max(max(clip_rad.x, clip_rad.y), max(clip_rad.z, clip_rad.w));
    if (max_cr > 0.5 || oriented_clip) {
        vec2 c_half = max((q.clip_rect.zw - q.clip_rect.xy) * 0.5, vec2(0.5));
        vec2 c_pt   = clip_pt - (q.clip_rect.xy + c_half);
        float d_clip = sdRoundBox4(c_pt, c_half, clip_rad);
        clip_mask = clamp(0.5 - d_clip / max(clip_aa, 1e-4), 0.0, 1.0);
        if (clip_mask <= 0.001) discard;
    } else if (clip_pt.x < q.clip_rect.x || clip_pt.y < q.clip_rect.y ||
               clip_pt.x > q.clip_rect.z || clip_pt.y > q.clip_rect.w) {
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
        float sharp = clamp(q.params.y, 0.0, 1.0);
        float exp_dark  = mix(1.95, 2.18, sharp);
        float exp_light = mix(1.48, 1.16, sharp);
        float cov_dark  = 1.0 - pow(max(1.0 - cov, 0.0), exp_dark);
        float cov_light = pow(cov, exp_light);
        cov = mix(cov_dark, cov_light, fg_p);
        float a = cov * q.fill_rgba.a * opacity;
        if (a <= 0.001) discard;
        emitPremul(vec4(lin * a, a));
        return;
    }

#ifndef IG_NO_DUAL_SRC
    if (kind == 6) {
        /* Linear-light 3x horizontal LCD subpixel glyph (dual-source blend, 4-phase X) */
        ivec2 lp = ivec2(floor(v_local));
        if (lp.x < 0 || lp.y < 0 || lp.x >= int(v_size.x + 0.5) || lp.y >= int(v_size.y + 0.5)) {
            discard;
        }
        int ax = int(q.uv.x + 0.5) + lp.x * 3;
        int ay = int(q.uv.y + 0.5) + lp.y;
        vec3 cov_raw = vec3(
            texelFetch(u_atlas, ivec2(ax,     ay), 0).r,
            texelFetch(u_atlas, ivec2(ax + 1, ay), 0).r,
            texelFetch(u_atlas, ivec2(ax + 2, ay), 0).r
        );
        if (q.uv.z > 0.5) {
            cov_raw = cov_raw.bgr;
        }
        if (max(cov_raw.r, max(cov_raw.g, cov_raw.b)) <= 0.002) discard;
        vec3 lin = srgbToLin(q.fill_rgba.rgb);
        float fg_luma = dot(lin, vec3(0.2126, 0.7152, 0.0722));
        float fg_p = pow(clamp(fg_luma, 0.0, 1.0), 1.0 / 3.0);
        float sharp = clamp(q.params.y, 0.0, 1.0);
        float exp_dark  = mix(1.95, 2.18, sharp);
        float exp_light = mix(1.48, 1.16, sharp);
        vec3 cov_dark  = vec3(1.0) - pow(max(vec3(1.0) - cov_raw, vec3(0.0)), vec3(exp_dark));
        vec3 cov_light = pow(cov_raw, vec3(exp_light));
        vec3 cov = mix(cov_dark, cov_light, fg_p);
        vec3 a_rgb = cov * (q.fill_rgba.a * opacity);
        float a_luma = dot(a_rgb, vec3(0.2126, 0.7152, 0.0722));
        if (max(a_rgb.r, max(a_rgb.g, a_rgb.b)) <= 0.001) discard;
        o_color = vec4(lin * a_rgb, a_luma);
        o_blend = vec4(a_rgb, a_luma);
        return;
    }
#endif

    if (kind == 5) {
        /* Full-color RGBA8 emoji glyph (premultiplied sRGB in lazily bound color emoji atlas).
         * Never tinted by foreground ink and never run through monochrome CIE L* coverage curve;
         * modulated strictly by node opacity & clip mask. */
        vec4 tex_c = texture(u_image, v_uv);
        float ca = clamp(tex_c.a, 0.0, 1.0);
        if (ca <= 0.002) discard;
        vec3 rgb_srgb = clamp(tex_c.rgb / max(ca, 1e-4), vec3(0.0), vec3(1.0));
        vec3 lin = srgbToLin(rgb_srgb);
        float a = ca * opacity;
        if (a <= 0.001) discard;
        emitPremul(vec4(lin * a, a));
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
        emitPremul(vec4(lin * a, a));
        return;
    }

    float d = sdRoundBox4(p, half_sz, q.radii);
    float det = abs(q.xform_mat.x * q.xform_mat.w - q.xform_mat.y * q.xform_mat.z);
    float px_local = inversesqrt(max(det, 1e-4));
    vec2 g_out = sdRoundBox4Grad(p, half_sz, q.radii);
    vec2 g_scr_d = vec2(q.xform_mat.w * g_out.x - q.xform_mat.z * g_out.y,
                       -q.xform_mat.y * g_out.x + q.xform_mat.x * g_out.y);
    float aa = max(length(g_scr_d) / max(det, 1e-4), 1e-4);
    float outer_cov = clamp(0.5 - d / aa, 0.0, 1.0);
    if (outer_cov <= 0.001) discard;

    if (kind == 3) {
        /* Multi-pass Kawase frosted backdrop blur (already in linear RGBA16F)
         * params.z < 0.5  : flat frosted backdrop blur (100% legacy parity)
         * params.z >= 0.5 : Carved Thick-Crystal Glass (inward Snell refraction,
         *                   RGB chromatic dispersion, Beer-Lambert depth tint,
         *                   energy-conserving Fresnel rim + crisp optical lip) */
        vec2 vp = max(pc.viewport, vec2(1.0));
        float a = outer_cov * opacity;
        if (a <= 0.001) discard;

        if (q.params.z < 0.5) {
            vec2 uv_screen = clamp(v_frag_px / vp, vec2(0.0), vec2(1.0));
            vec4 blur_lin = texture(u_blur, uv_screen);
            emitPremul(vec4(blur_lin.rgb * a, a));
            return;
        }

        float dist_in = max(-d, 0.0);
        float min_half = max(min(half_sz.x, half_sz.y), 1.0);
        float rad_face = min(max(max(q.radii.x, q.radii.y), max(q.radii.z, q.radii.w)), min_half);
        float bevel_w = min(q.params.y, max(rad_face * 0.92, 5.0));
        bevel_w = min(bevel_w, min_half * 0.45);
        float bevel_t = clamp(1.0 - dist_in / max(bevel_w, 1.0), 0.0, 1.0);
        float bevel_curve = bevel_t * bevel_t * (3.0 - 2.0 * bevel_t);

        vec2 g_edge = sdRoundBox4Grad(p, half_sz, q.radii);
        vec2 g_scr = normalize(vec2(
            q.xform_mat.x * g_edge.x + q.xform_mat.y * g_edge.y,
            q.xform_mat.z * g_edge.x + q.xform_mat.w * g_edge.y
        ) + vec2(1e-5));

        /* Inward Snell refraction + subtle R/G/B chromatic dispersion (strictly inward -> 0 outside bleed) */
        float refr_px = bevel_w * 1.45 * bevel_curve;
        float disp_px = bevel_w * 0.42 * bevel_curve;
        vec2 uv_r = clamp((v_frag_px - g_scr * (refr_px - disp_px)) / vp, vec2(0.0), vec2(1.0));
        vec2 uv_g = clamp((v_frag_px - g_scr * refr_px) / vp, vec2(0.0), vec2(1.0));
        vec2 uv_b = clamp((v_frag_px - g_scr * (refr_px + disp_px)) / vp, vec2(0.0), vec2(1.0));
        vec3 refr_rgb = vec3(texture(u_blur, uv_r).r, texture(u_blur, uv_g).g, texture(u_blur, uv_b).b);

        bool is_dark = (q.params.w > 0.5);
        vec3 tint_lin = srgbToLin(q.fill_rgba.rgb);
        float raw_a = q.fill_rgba.a;
        float core_a = (raw_a <= 0.001) ? (is_dark ? 0.58 : 0.72)
                     : ((raw_a >= 0.995) ? (is_dark ? 0.66 : 0.78) : raw_a);
        float absorb = 0.55 + 0.85 * bevel_curve;

        vec3 c;
        if (is_dark) {
            /* Grounded smoked-crystal Beer-Lambert absorption + interior ND legibility floor */
            c = refr_rgb * exp(-absorb * vec3(0.16, 0.11, 0.07));
            float l_in = dot(c, vec3(0.2126, 0.7152, 0.0722));
            float nd_ceil = mix(0.11, 0.42, bevel_curve);
            float nd_r = l_in / max(nd_ceil, 1e-4);
            float nd_scale = 1.0 / sqrt(1.0 + nd_r * nd_r);
            c *= mix(1.0, nd_scale, 1.0 - bevel_curve * 0.72);
            c = mix(c, tint_lin, mix(core_a, core_a * 0.28, bevel_curve));
        } else {
            /* Airy Frosted Alabaster crystal */
            c = refr_rgb * exp(-absorb * vec3(0.05, 0.04, 0.03));
            c = mix(c, tint_lin, mix(core_a, core_a * 0.34, bevel_curve));
        }

        /* Energy-conserving Fresnel rim + crisp optical outer lip (ZERO fake gray floor!) */
        float env_luma = dot(refr_rgb, vec3(0.2126, 0.7152, 0.0722));
        vec3 env_chroma = refr_rgb / max(env_luma, 0.03);
        vec3 spec_tint = mix(clamp(env_chroma, vec3(0.0), vec3(2.2)), vec3(0.92, 0.96, 1.0), 0.35);
        float lip_dir = 0.55 + 0.45 * clamp(dot(-g_edge, normalize(vec2(-0.35, -0.94))), -0.4, 1.0);
        float F = 0.04 + 0.96 * pow(bevel_t, 3.2);
        c *= mix(1.0, 0.78 + 0.34 * lip_dir, bevel_curve * (is_dark ? 0.55 : 0.22));
        float fres_gain = is_dark ? (0.010 + 0.32 * env_luma) : (0.008 + 0.18 * env_luma);
        c += spec_tint * (F * bevel_curve * lip_dir * fres_gain);

        float crisp_lip = exp(-dist_in / 1.1);
        float lip_gain = is_dark ? (0.012 + 0.34 * env_luma) : (0.010 + 0.20 * env_luma);
        vec3 lip_tint = (q.border_rgba.a > 0.5)
                      ? mix(spec_tint, srgbToLin(q.border_rgba.rgb), 0.22) : spec_tint;
        c += lip_tint * (crisp_lip * lip_dir * lip_gain);

        emitPremul(vec4(max(c, vec3(0.0)) * a, a));
        return;
    }

    if (kind == 4) {
        /* Direct-to-Metal GPU Image: sharp/mipmapped sampling + optional blurred/tinted backdrop */
        float blur_px = q.params.y;
        float sat     = q.params.z;
        int   img_flg = int(q.params.w + 0.5);
        bool  tex_lin = (img_flg & 1) != 0;
        bool  is_pm   = (img_flg & 2) != 0;
        bool  dimmed  = (img_flg & 8) != 0;

        vec4 tex_c;
        if (blur_px > 0.5) {
            vec2 uv_lo = q.border_rgba.xy;
            vec2 uv_hi = q.border_rgba.zw;
            vec2 uv_span = max(uv_hi - uv_lo, vec2(1e-4));
            vec2 r_uv = (blur_px / max(v_size, vec2(1.0))) * uv_span;
            float max_lod = max(q.xform_t.w, 0.0);
            vec2 tex_sz = vec2(textureSize(u_image, 0));
            vec2 tex_per_px = (tex_sz * uv_span) / max(v_size, vec2(1.0));
            float lod = clamp(log2(max(blur_px * max(tex_per_px.x, tex_per_px.y) * 0.5, 1.0)), 0.0, max_lod);
            vec2 c_uv = clamp(v_uv, uv_lo, uv_hi);

            vec4 acc = textureLod(u_image, c_uv, lod) * 0.20;
            const vec2 k_r1[4] = vec2[4](
                vec2(-0.35355339, -0.35355339), vec2( 0.35355339, -0.35355339),
                vec2(-0.35355339,  0.35355339), vec2( 0.35355339,  0.35355339)
            );
            for (int i = 0; i < 4; i++) {
                acc += textureLod(u_image, clamp(c_uv + r_uv * k_r1[i], uv_lo, uv_hi), lod) * 0.10;
            }
            const vec2 k_r2[8] = vec2[8](
                vec2(-1.0,  0.0), vec2( 1.0,  0.0), vec2( 0.0, -1.0), vec2( 0.0,  1.0),
                vec2(-0.70710678, -0.70710678), vec2( 0.70710678, -0.70710678),
                vec2(-0.70710678,  0.70710678), vec2( 0.70710678,  0.70710678)
            );
            for (int i = 0; i < 8; i++) {
                acc += textureLod(u_image, clamp(c_uv + r_uv * k_r2[i], uv_lo, uv_hi), lod) * 0.05;
            }
            tex_c = acc;
        } else {
            tex_c = texture(u_image, v_uv);
        }

        float img_a = clamp(tex_c.a, 0.0, 1.0);
        vec3 rgb = tex_c.rgb;
        if (is_pm && img_a > 1e-4) {
            rgb = rgb / img_a;
        }
        vec3 rgb_lin = tex_lin ? max(rgb, vec3(0.0)) : srgbToLin(clamp(rgb, vec3(0.0), vec3(1.0)));

        if (abs(sat - 1.0) > 0.001) {
            float luma = dot(rgb_lin, vec3(0.2126, 0.7152, 0.0722));
            rgb_lin = max(mix(vec3(luma), rgb_lin, sat), vec3(0.0));
        }

        rgb_lin *= srgbToLin(clamp(q.fill_rgba.rgb, vec3(0.0), vec3(1.0)));
        if (dimmed) {
            rgb_lin *= 0.78;
        }
        float out_a = img_a * clamp(q.fill_rgba.a, 0.0, 1.0) * outer_cov * opacity;
        if (out_a <= 0.001) discard;
        emitPremul(vec4(rgb_lin * out_a, out_a));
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
    } else if (bg_kind == 4) {
        /* World-space synchronized diagonal specular shimmer wave for skeletons */
        fill_srgb = q.fill_rgba;
        if (q.params.w >= -0.001) {
            float sc = max(q.extra1.z, 1.0);
            float diag = (v_world_px.x * 0.927 + v_world_px.y * 0.375) / (520.0 * sc);
            float wave = fract(diag - q.params.w);
            float band = smoothstep(0.28, 0.0, abs(wave - 0.5));
            band = band * band * (3.0 - 2.0 * band);
            float base_luma = dot(fill_srgb.rgb, vec3(0.2126, 0.7152, 0.0722));
            float amp = (base_luma < 0.45) ? 0.14 : 0.48;
            fill_srgb.rgb = mix(fill_srgb.rgb, vec3(1.0), band * amp);
        }
    }

    float rim_srgb_in  = q.extra1.x;
    float sheen_amt    = q.extra1.y;
    float light_perim  = q.extra1.w;
    if (fill_srgb.a > 0.001 && abs(sheen_amt) > 0.0001) {
        float vy = clamp(v_local.y / max(v_size.y, 1.0), 0.0, 1.0);
        float sheen_v = (0.5 - vy) * 2.0;
        fill_srgb.rgb = clamp(fill_srgb.rgb + vec3(sheen_v * sheen_amt), vec3(0.0), vec3(1.0));
    }

    vec3 fill_lin = srgbToLin(fill_srgb.rgb);
    float fill_a  = fill_srgb.a;
    vec3 comb_pm  = fill_lin * fill_a;
    float comb_a  = fill_a;

    if ((rim_srgb_in > 0.001 || light_perim > 0.001) && (fill_a > 0.001 || bg_kind == 0)) {
        float rim_w = max(q.extra1.z, 1.0);
        vec3 rim_ref_srgb = (fill_a > 0.001) ? fill_srgb.rgb : q.fill_rgba.rgb;
        float base_luma = dot(rim_ref_srgb, vec3(0.2126, 0.7152, 0.0722));
        if (light_perim > 0.001 && base_luma > 0.45) {
            /* Light-mode bright surface: whisper-thin dark perimeter hairline + inner white top gloss 1px inside */
            float perim_band = smoothstep(-(rim_w + 0.55 * aa), -0.35 * aa, d);
            if (perim_band > 0.001) {
                float pa = light_perim * perim_band;
                vec3 p_lin = srgbToLin(vec3(0.059, 0.090, 0.165));
                comb_pm = p_lin * pa + comb_pm * (1.0 - pa);
                comb_a  = pa + comb_a * (1.0 - pa);
            }
            if (rim_srgb_in > 0.001) {
                float d_in = d + rim_w;
                float gloss_band = smoothstep(-(rim_w + 0.65 * aa), -0.35 * aa, d_in)
                                 * smoothstep(0.45 * aa, -0.35 * aa, d_in);
                if (gloss_band > 0.001) {
                    vec2 n_out = sdRoundBox4Grad(p, half_sz, q.radii);
                    float top_dir = pow(clamp(-n_out.y, 0.0, 1.0), 1.5);
                    float gm = gloss_band * top_dir;
                    if (gm > 0.001) {
                        float ga = clamp(rim_srgb_in * 4.8, 0.0, 0.85) * gm;
                        comb_pm = vec3(1.0) * ga + comb_pm * (1.0 - ga);
                        comb_a  = ga + comb_a * (1.0 - ga);
                    }
                }
            }
        } else if (rim_srgb_in > 0.001) {
            /* Dark surface or Light-mode dark Primary: single smooth inner band (0 corner stair-stepping!) */
            float rim_band = smoothstep(-(rim_w + 0.65 * aa), -0.35 * aa, d);
            if (rim_band > 0.001) {
                vec2 n_out = sdRoundBox4Grad(p, half_sz, q.radii);
                float top_dir = pow(clamp(-n_out.y, 0.0, 1.0), 1.5);
                float rim_mask = rim_band * top_dir;
                if (rim_mask > 0.001) {
                    float light_boost = smoothstep(0.45, 0.85, base_luma);
                    float rim_srgb_a = mix(rim_srgb_in, clamp(rim_srgb_in * 4.5, 0.0, 0.55), light_boost);
                    vec3 rim_target_srgb = mix(rim_ref_srgb, vec3(1.0), rim_srgb_a);
                    vec3 rim_lin = srgbToLin(rim_target_srgb);
                    if (fill_a <= 0.001) {
                        vec3 dst_lin = srgbToLin(rim_ref_srgb);
                        float dst_y  = dot(dst_lin, vec3(0.2126, 0.7152, 0.0722));
                        float rim_y  = dot(rim_lin, vec3(0.2126, 0.7152, 0.0722));
                        float ra_lin = clamp((rim_y - dst_y) / max(1.0 - dst_y, 1e-4), 0.0, 1.0);
                        float ra     = clamp(rim_mask * ra_lin, 0.0, 1.0);
                        comb_pm = vec3(1.0) * ra + comb_pm * (1.0 - ra);
                        comb_a  = ra + comb_a * (1.0 - ra);
                    } else {
                        float alpha_lift = (1.0 - fill_a) * (rim_mask * rim_srgb_a);
                        vec3 rim_add_pm = max(rim_lin - fill_lin, vec3(0.0)) * rim_mask;
                        comb_a  = min(1.0, fill_a + alpha_lift);
                        comb_pm = min(fill_lin * fill_a + rim_add_pm + rim_lin * alpha_lift, vec3(comb_a));
                    }
                }
            }
        }
    }

    float bw = q.params.y;
    if (bw > 0.01 && q.border_rgba.a > 0.001) {
        /* Composite straight border over straight fill BEFORE outer silhouette mask -> 0 corner halo! */
        float inner_cov = smoothstep(0.5 * px_local, -0.5 * px_local, d + bw);
        float border_t  = clamp(1.0 - inner_cov, 0.0, 1.0);
        float b_a       = q.border_rgba.a * border_t;
        vec3  b_pm      = srgbToLin(q.border_rgba.rgb) * b_a;
        comb_pm = b_pm + comb_pm * (1.0 - b_a);
        comb_a  = b_a  + comb_a  * (1.0 - b_a);
    }

    float mask = outer_cov * opacity;
    float out_a = comb_a * mask;
    if (out_a <= 0.001) discard;
    emitPremul(vec4(comb_pm * mask, out_a));
}
