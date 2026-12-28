#version 300 es
precision highp float;
precision highp int;

/*
 * Igni v1.0 — WebGL2 GLSL ES 3.00 Full Post-FX SDF Fragment Shader
 * 100% mathematical parity with Vulkan GLSL 450 & WebGPU WGSL.
 */

uniform vec2      u_viewport;
uniform vec2      u_blur_uv_max;
uniform sampler2D u_quad_tex;
uniform sampler2D u_atlas;
uniform sampler2D u_blur;
uniform sampler2D u_image;
uniform int       u_linear_rt; /* 1 = RGBA16F linear target, 0 = RGBA8 sRGB fallback */

in vec2 v_local;
in vec2 v_size;
in vec2 v_uv;
in vec2 v_frag_px;
flat in int v_idx;
in vec2 v_world_px;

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

vec3 linToSrgb(vec3 c) {
    vec3 cl = clamp(c, vec3(0.0), vec3(1.0));
    vec3 lo = cl * 12.92;
    vec3 hi = 1.055 * pow(max(cl, vec3(1e-6)), vec3(1.0 / 2.4)) - 0.055;
    return mix(hi, lo, lessThanEqual(cl, vec3(0.0031308)));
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
    vec4 clip_rect  = fetchField(v_idx, 4);
    vec4 raw_cr     = fetchField(v_idx, 14);
    bool oriented_clip = (raw_cr.x < -0.5);
    vec2 clip_pt    = oriented_clip ? v_world_px : v_frag_px;
    vec4 clip_radii = oriented_clip ? max(-raw_cr - vec4(1.0), vec4(0.0)) : raw_cr;
    float clip_aa   = 1.0;
    if (oriented_clip) {
        vec4 xm = fetchField(v_idx, 7);
        float det_c = abs(xm.x * xm.w - xm.y * xm.z);
        clip_aa = inversesqrt(max(det_c, 1e-4));
    }
    if (clip_pt.x < clip_rect.x - clip_aa || clip_pt.y < clip_rect.y - clip_aa ||
        clip_pt.x > clip_rect.z + clip_aa || clip_pt.y > clip_rect.w + clip_aa) {
        discard;
    }

    float clip_mask = 1.0;
    float max_cr = max(max(clip_radii.x, clip_radii.y), max(clip_radii.z, clip_radii.w));
    if (max_cr > 0.5 || oriented_clip) {
        vec2 c_half = max((clip_rect.zw - clip_rect.xy) * 0.5, vec2(0.5));
        vec2 c_pt   = clip_pt - (clip_rect.xy + c_half);
        float d_clip = sdRoundBox4(c_pt, c_half, clip_radii);
        clip_mask = clamp(0.5 - d_clip / max(clip_aa, 1e-4), 0.0, 1.0);
        if (clip_mask <= 0.001) discard;
    } else if (clip_pt.x < clip_rect.x || clip_pt.y < clip_rect.y ||
               clip_pt.x > clip_rect.z || clip_pt.y > clip_rect.w) {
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
            float sharp = clamp(params.y, 0.0, 1.0);
            float exp_dark  = mix(1.95, 2.18, sharp);
            float exp_light = mix(1.48, 1.16, sharp);
            float cov_dark  = 1.0 - pow(max(1.0 - cov, 0.0), exp_dark);
            float cov_light = pow(cov, exp_light);
            cov = mix(cov_dark, cov_light, fg_p);
        }
        float a = cov * fill_rgba.a * opacity;
        if (a <= 0.001) discard;
        vec3 col = (u_linear_rt != 0) ? lin : fill_rgba.rgb;
        o_color = vec4(col * a, a);
        return;
    }

    if (kind == 5) {
        vec4 tex_c = texture(u_atlas, v_uv);
        float ca = clamp(tex_c.a, 0.0, 1.0);
        if (ca <= 0.002) discard;
        vec3 srgb = clamp(tex_c.rgb / max(ca, 1e-4), vec3(0.0), vec3(1.0));
        vec3 col = (u_linear_rt != 0) ? srgbToLin(srgb) : srgb;
        float a = ca * opacity;
        if (a <= 0.001) discard;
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
    vec2 g_out = sdRoundBox4Grad(p, half_sz, radii);
    vec2 g_scr_d = vec2(xform_mat.w * g_out.x - xform_mat.z * g_out.y,
                       -xform_mat.y * g_out.x + xform_mat.x * g_out.y);
    float aa = max(length(g_scr_d) / max(det, 1e-4), 1e-4);
    float outer_cov = clamp(0.5 - d / aa, 0.0, 1.0);
    if (outer_cov <= 0.001) discard;

    if (kind == 3) {
        vec2 vp = max(u_viewport, vec2(1.0));
        vec2 bmax = max(u_blur_uv_max, vec2(1e-4));
        float a = outer_cov * opacity;
        if (a <= 0.001) discard;

        if (params.z < 0.5) {
            vec2 uv_screen = clamp(vec2(v_frag_px.x / vp.x, 1.0 - v_frag_px.y / vp.y), vec2(0.0), vec2(1.0)) * bmax;
            vec4 blur_c = texture(u_blur, uv_screen);
            o_color = vec4(blur_c.rgb * a, a);
            return;
        }

        float dist_in = max(-d, 0.0);
        float min_half = max(min(half_sz.x, half_sz.y), 1.0);
        float rad_face = min(max(max(radii.x, radii.y), max(radii.z, radii.w)), min_half);
        float bevel_w = min(min(params.y, max(rad_face * 0.92, 5.0)), min_half * 0.45);
        float bevel_t = clamp(1.0 - dist_in / max(bevel_w, 1.0), 0.0, 1.0);
        float bevel_curve = bevel_t * bevel_t * (3.0 - 2.0 * bevel_t);

        vec2 g_edge = sdRoundBox4Grad(p, half_sz, radii);
        vec2 g_scr = normalize(vec2(
            xform_mat.x * g_edge.x + xform_mat.y * g_edge.y,
            xform_mat.z * g_edge.x + xform_mat.w * g_edge.y
        ) + vec2(1e-5));

        float refr_px = bevel_w * 1.45 * bevel_curve;
        float disp_px = bevel_w * 0.42 * bevel_curve;
        vec2 pr_px = v_frag_px - g_scr * (refr_px - disp_px);
        vec2 pg_px = v_frag_px - g_scr * refr_px;
        vec2 pb_px = v_frag_px - g_scr * (refr_px + disp_px);
        vec2 uv_r = clamp(vec2(pr_px.x / vp.x, 1.0 - pr_px.y / vp.y), vec2(0.0), vec2(1.0)) * bmax;
        vec2 uv_g = clamp(vec2(pg_px.x / vp.x, 1.0 - pg_px.y / vp.y), vec2(0.0), vec2(1.0)) * bmax;
        vec2 uv_b = clamp(vec2(pb_px.x / vp.x, 1.0 - pb_px.y / vp.y), vec2(0.0), vec2(1.0)) * bmax;
        vec3 refr_raw = vec3(texture(u_blur, uv_r).r, texture(u_blur, uv_g).g, texture(u_blur, uv_b).b);
        vec3 refr_rgb = (u_linear_rt != 0) ? refr_raw : srgbToLin(refr_raw);

        bool is_dark = (params.w > 0.5);
        vec3 tint_lin = srgbToLin(fill_rgba.rgb);
        float raw_a = fill_rgba.a;
        float core_a = (raw_a <= 0.001) ? (is_dark ? 0.58 : 0.72)
                     : ((raw_a >= 0.995) ? (is_dark ? 0.66 : 0.78) : raw_a);
        float absorb = 0.55 + 0.85 * bevel_curve;

        vec3 c;
        if (is_dark) {
            c = refr_rgb * exp(-absorb * vec3(0.16, 0.11, 0.07));
            float l_in = dot(c, vec3(0.2126, 0.7152, 0.0722));
            float nd_ceil = mix(0.11, 0.42, bevel_curve);
            float nd_r = l_in / max(nd_ceil, 1e-4);
            float nd_scale = 1.0 / sqrt(1.0 + nd_r * nd_r);
            c *= mix(1.0, nd_scale, 1.0 - bevel_curve * 0.72);
            c = mix(c, tint_lin, mix(core_a, core_a * 0.28, bevel_curve));
        } else {
            c = refr_rgb * exp(-absorb * vec3(0.05, 0.04, 0.03));
            c = mix(c, tint_lin, mix(core_a, core_a * 0.34, bevel_curve));
        }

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
        vec3 lip_tint = (border_rgba.a > 0.5)
                      ? mix(spec_tint, srgbToLin(border_rgba.rgb), 0.22) : spec_tint;
        c += lip_tint * (crisp_lip * lip_dir * lip_gain);

        vec3 out_rgb = (u_linear_rt != 0) ? max(c, vec3(0.0)) : linToSrgb(max(c, vec3(0.0)));
        o_color = vec4(out_rgb * a, a);
        return;
    }

    if (kind == 4) {
        float blur_px = params.y;
        float sat     = params.z;
        int   img_flg = int(params.w + 0.5);
        bool  tex_lin = (img_flg & 1) != 0;
        bool  is_pm   = (img_flg & 2) != 0;
        bool  dimmed  = (img_flg & 8) != 0;

        vec4 tex_c;
        if (blur_px > 0.5) {
            vec2 uv_lo = border_rgba.xy;
            vec2 uv_hi = border_rgba.zw;
            vec2 uv_span = max(uv_hi - uv_lo, vec2(1e-4));
            vec2 r_uv = (blur_px / max(v_size, vec2(1.0))) * uv_span;
            float max_lod = max(xform_t.w, 0.0);
            vec2 tex_sz = vec2(textureSize(u_image, 0));
            vec2 tex_per_px = (tex_sz * uv_span) / max(v_size, vec2(1.0));
            float lod = clamp(log2(max(blur_px * max(tex_per_px.x, tex_per_px.y) * 0.5, 1.0)), 0.0, max_lod);
            vec2 c_uv = clamp(v_uv, uv_lo, uv_hi);

            vec4 acc = textureLod(u_image, c_uv, lod) * 0.20;
            vec2 d1 = r_uv * 0.35355339;
            acc += textureLod(u_image, clamp(c_uv + vec2(-d1.x, -d1.y), uv_lo, uv_hi), lod) * 0.10;
            acc += textureLod(u_image, clamp(c_uv + vec2( d1.x, -d1.y), uv_lo, uv_hi), lod) * 0.10;
            acc += textureLod(u_image, clamp(c_uv + vec2(-d1.x,  d1.y), uv_lo, uv_hi), lod) * 0.10;
            acc += textureLod(u_image, clamp(c_uv + vec2( d1.x,  d1.y), uv_lo, uv_hi), lod) * 0.10;

            vec2 d2 = r_uv * 0.70710678;
            acc += textureLod(u_image, clamp(c_uv + vec2(-r_uv.x,  0.0   ), uv_lo, uv_hi), lod) * 0.05;
            acc += textureLod(u_image, clamp(c_uv + vec2( r_uv.x,  0.0   ), uv_lo, uv_hi), lod) * 0.05;
            acc += textureLod(u_image, clamp(c_uv + vec2( 0.0,    -r_uv.y), uv_lo, uv_hi), lod) * 0.05;
            acc += textureLod(u_image, clamp(c_uv + vec2( 0.0,     r_uv.y), uv_lo, uv_hi), lod) * 0.05;
            acc += textureLod(u_image, clamp(c_uv + vec2(-d2.x,   -d2.y  ), uv_lo, uv_hi), lod) * 0.05;
            acc += textureLod(u_image, clamp(c_uv + vec2( d2.x,   -d2.y  ), uv_lo, uv_hi), lod) * 0.05;
            acc += textureLod(u_image, clamp(c_uv + vec2(-d2.x,    d2.y  ), uv_lo, uv_hi), lod) * 0.05;
            acc += textureLod(u_image, clamp(c_uv + vec2( d2.x,    d2.y  ), uv_lo, uv_hi), lod) * 0.05;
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

        rgb_lin *= srgbToLin(clamp(fill_rgba.rgb, vec3(0.0), vec3(1.0)));
        if (dimmed) {
            rgb_lin *= 0.78;
        }
        vec3 out_rgb = (u_linear_rt != 0) ? rgb_lin : linToSrgb(rgb_lin);
        float out_a = img_a * clamp(fill_rgba.a, 0.0, 1.0) * outer_cov * opacity;
        if (out_a <= 0.001) discard;
        o_color = vec4(out_rgb * out_a, out_a);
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
    } else if (bg_kind == 4) {
        fill_srgb = fill_rgba;
        if (params.w >= -0.001) {
            float sc = max(fetchField(v_idx, 15).z, 1.0);
            float diag = (v_world_px.x * 0.927 + v_world_px.y * 0.375) / (520.0 * sc);
            float wave = fract(diag - params.w);
            float band = smoothstep(0.28, 0.0, abs(wave - 0.5));
            band = band * band * (3.0 - 2.0 * band);
            float base_luma = dot(fill_srgb.rgb, vec3(0.2126, 0.7152, 0.0722));
            float amp = (base_luma < 0.45) ? 0.14 : 0.48;
            fill_srgb.rgb = mix(fill_srgb.rgb, vec3(1.0), band * amp);
        }
    }

    vec4 extra1 = fetchField(v_idx, 15);
    float rim_srgb_in = extra1.x;
    float sheen_amt   = extra1.y;
    float light_perim = extra1.w;
    if (fill_srgb.a > 0.001 && abs(sheen_amt) > 0.0001) {
        float vy = clamp(v_local.y / max(v_size.y, 1.0), 0.0, 1.0);
        float sheen_v = (0.5 - vy) * 2.0;
        fill_srgb.rgb = clamp(fill_srgb.rgb + vec3(sheen_v * sheen_amt), vec3(0.0), vec3(1.0));
    }

    vec3 fill_c  = encodeOut(fill_srgb.rgb);
    float fill_a = fill_srgb.a;
    vec3 comb_pm = fill_c * fill_a;
    float comb_a = fill_a;

    if ((rim_srgb_in > 0.001 || light_perim > 0.001) && (fill_a > 0.001 || bg_kind == 0)) {
        float rim_w = max(extra1.z, 1.0);
        vec3 rim_ref_srgb = (fill_a > 0.001) ? fill_srgb.rgb : fill_rgba.rgb;
        float base_luma = dot(rim_ref_srgb, vec3(0.2126, 0.7152, 0.0722));
        if (light_perim > 0.001 && base_luma > 0.45) {
            float perim_band = smoothstep(-(rim_w + 0.55 * aa), -0.35 * aa, d);
            if (perim_band > 0.001) {
                float pa = light_perim * perim_band;
                vec3 p_c = encodeOut(vec3(0.059, 0.090, 0.165));
                comb_pm = p_c * pa + comb_pm * (1.0 - pa);
                comb_a  = pa + comb_a * (1.0 - pa);
            }
            if (rim_srgb_in > 0.001) {
                float d_in = d + rim_w;
                float gloss_band = smoothstep(-(rim_w + 0.65 * aa), -0.35 * aa, d_in)
                                 * smoothstep(0.45 * aa, -0.35 * aa, d_in);
                if (gloss_band > 0.001) {
                    vec2 n_out = sdRoundBox4Grad(p, half_sz, radii);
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
            float rim_band = smoothstep(-(rim_w + 0.65 * aa), -0.35 * aa, d);
            if (rim_band > 0.001) {
                vec2 n_out = sdRoundBox4Grad(p, half_sz, radii);
                float top_dir = pow(clamp(-n_out.y, 0.0, 1.0), 1.5);
                float rim_mask = rim_band * top_dir;
                if (rim_mask > 0.001) {
                    float light_boost = smoothstep(0.45, 0.85, base_luma);
                    float rim_srgb_a = mix(rim_srgb_in, clamp(rim_srgb_in * 4.5, 0.0, 0.55), light_boost);
                    vec3 rim_target_srgb = mix(rim_ref_srgb, vec3(1.0), rim_srgb_a);
                    vec3 rim_c = encodeOut(rim_target_srgb);
                    if (fill_a <= 0.001) {
                        vec3 dst_c = encodeOut(rim_ref_srgb);
                        float dst_y = dot(dst_c, vec3(0.2126, 0.7152, 0.0722));
                        float rim_y = dot(rim_c, vec3(0.2126, 0.7152, 0.0722));
                        float ra_eq = clamp((rim_y - dst_y) / max(1.0 - dst_y, 1e-4), 0.0, 1.0);
                        float ra    = clamp(rim_mask * ra_eq, 0.0, 1.0);
                        comb_pm = vec3(1.0) * ra + comb_pm * (1.0 - ra);
                        comb_a  = ra + comb_a * (1.0 - ra);
                    } else {
                        float alpha_lift = (1.0 - fill_a) * (rim_mask * rim_srgb_a);
                        vec3 rim_add_pm = max(rim_c - fill_c, vec3(0.0)) * rim_mask;
                        comb_a  = min(1.0, fill_a + alpha_lift);
                        comb_pm = min(fill_c * fill_a + rim_add_pm + rim_c * alpha_lift, vec3(comb_a));
                    }
                }
            }
        }
    }

    float bw = params.y;
    if (bw > 0.01 && border_rgba.a > 0.001) {
        float inner_cov = smoothstep(0.5 * px_local, -0.5 * px_local, d + bw);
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
