#version 450

/*
 * Swampbox 3-Mode GPU Audio Visualizer — Vulkan GLSL 450 (RGBA16F Linear Light)
 * Modes: 0 = Spectrum (24 bars + bloom + peak caps + Showcase glass reflection)
 *        1 = Waveform (3 phase-drifting Catmull-Rom Liquid Aurora ribbons)
 *        2 = Radial   (Celestial Corona: 2 counter-rotating waves + 48 rays + peak pearls)
 */

layout(std140, set = 0, binding = 0) uniform IgShaderUbo {
    vec4 u_rect_px;       /* 0: x, y, w, h physical px */
    vec4 u_clip_rect;     /* 1: x0, y0, x1, y1 physical px */
    vec4 u_clip_radii;    /* 2: tl, tr, br, bl physical px */
    vec4 u_radii;         /* 3: tl, tr, br, bl own corner radii physical px */
    vec4 u_time_dpi;      /* 4: time_sec, dt_sec, dpi_scale, is_dark */
    vec4 u_flags;         /* 5: opacity, reduced_motion, pointer_local_x, pointer_local_y */
    vec4 u_theme_bg;      /* 6: theme surface_base sRGB RGBA */
    vec4 u_theme_accent;  /* 7: theme accent sRGB RGBA */
    vec4 u_params[24];    /* 0..5: bars[24], 6..11: peaks[24], 12..19: wave[32],
                           * 20: (bass, energy, phase, radial_angle),
                           * 21: (mode, variant, radial_cy_norm, intensity),
                           * 22: (accent_r, accent_g, accent_b, use_custom_accent),
                           * 23: (alpha_scale, radial_inner_r_norm, xfade_t, reserved) */
};

layout(set = 0, binding = 1) uniform sampler2D u_image;
layout(set = 0, binding = 2) uniform sampler2D u_image_b;

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec2 v_local_px;
layout(location = 2) in vec2 v_screen_px;

layout(location = 0) out vec4 out_color;

const float PI  = 3.14159265359;
const float TAU = 6.28318530718;

float srgb_to_lin_1(float c) {
    c = clamp(c, 0.0, 1.0);
    return (c <= 0.04045) ? (c / 12.92) : pow((c + 0.055) / 1.055, 2.4);
}
vec3 srgb_to_lin(vec3 c) {
    return vec3(srgb_to_lin_1(c.r), srgb_to_lin_1(c.g), srgb_to_lin_1(c.b));
}

float sd_rbox(vec2 p, vec2 b, vec4 r) {
    float rad = (p.x > 0.0) ? ((p.y > 0.0) ? r.z : r.y)
                            : ((p.y > 0.0) ? r.w : r.x);
    rad = min(rad, min(b.x, b.y));
    vec2 q = abs(p) - b + vec2(rad);
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - rad;
}

float ign_dither(vec2 p) {
    return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))) - 0.5;
}

/* Exact sRGB <-> HSL hue rotation for Swampbox triad (-36 deg Cool, 0 Accent, +44 deg Warm) */
vec3 rgb_to_hsl(vec3 c) {
    float mx = max(c.r, max(c.g, c.b));
    float mn = min(c.r, min(c.g, c.b));
    float d  = mx - mn;
    float l  = 0.5 * (mx + mn);
    float s  = (d < 1e-5) ? 0.0 : d / max(1.0 - abs(2.0 * l - 1.0), 1e-5);
    float h  = 0.0;
    if (d >= 1e-5) {
        if (mx == c.r)      h = mod((c.g - c.b) / d + 6.0, 6.0);
        else if (mx == c.g) h = (c.b - c.r) / d + 2.0;
        else                h = (c.r - c.g) / d + 4.0;
        h /= 6.0;
    }
    return vec3(h, clamp(s, 0.0, 1.0), clamp(l, 0.0, 1.0));
}

float hue2rgb(float p, float q, float t) {
    t = fract(t);
    if (t < 1.0 / 6.0) return p + (q - p) * 6.0 * t;
    if (t < 0.5)       return q;
    if (t < 2.0 / 3.0) return p + (q - p) * (2.0 / 3.0 - t) * 6.0;
    return p;
}

vec3 hsl_to_rgb(vec3 hsl) {
    float h = hsl.x, s = hsl.y, l = hsl.z;
    if (s < 1e-4) return vec3(l);
    float q = (l < 0.5) ? (l * (1.0 + s)) : (l + s - l * s);
    float p = 2.0 * l - q;
    return vec3(hue2rgb(p, q, h + 1.0 / 3.0), hue2rgb(p, q, h), hue2rgb(p, q, h - 1.0 / 3.0));
}

vec3 shift_hue_srgb(vec3 rgb, float deg, float sat_boost, float light_shift) {
    vec3 hsl = rgb_to_hsl(clamp(rgb, 0.0, 1.0));
    hsl.x = fract(hsl.x + deg / 360.0);
    hsl.y = clamp(hsl.y * sat_boost, 0.25, 0.96);
    hsl.z = clamp(hsl.z + light_shift, 0.20, 0.80);
    return hsl_to_rgb(hsl);
}

float get_bar(int idx) {
    int i = clamp(idx, 0, 23);
    vec4 v = u_params[i >> 2];
    int c = i & 3;
    return (c == 0) ? v.x : ((c == 1) ? v.y : ((c == 2) ? v.z : v.w));
}

float get_peak(int idx) {
    int i = clamp(idx, 0, 23);
    vec4 v = u_params[6 + (i >> 2)];
    int c = i & 3;
    return (c == 0) ? v.x : ((c == 1) ? v.y : ((c == 2) ? v.z : v.w));
}

float get_wave(int idx) {
    int i = clamp(idx, 0, 31);
    vec4 v = u_params[12 + (i >> 2)];
    int c = i & 3;
    return (c == 0) ? v.x : ((c == 1) ? v.y : ((c == 2) ? v.z : v.w));
}

float sample_wave_cr(float u) {
    float f = clamp(u, 0.0, 1.0) * 31.0;
    int i1 = int(floor(f));
    float t = fract(f);
    float y0 = get_wave(i1 - 1);
    float y1 = get_wave(i1);
    float y2 = get_wave(i1 + 1);
    float y3 = get_wave(i1 + 2);
    float t2 = t * t;
    float t3 = t2 * t;
    return 0.5 * ((2.0 * y1) + (-y0 + y2) * t +
                  (2.0 * y0 - 5.0 * y1 + 4.0 * y2 - y3) * t2 +
                  (-y0 + 3.0 * y1 - 3.0 * y2 + y3) * t3);
}

float sample_bar_lin(float f) {
    float x = clamp(f, 0.0, 23.0);
    int i0 = int(floor(x));
    return mix(get_bar(i0), get_bar(min(i0 + 1, 23)), fract(x));
}

float sample_peak_lin(float f) {
    float x = clamp(f, 0.0, 23.0);
    int i0 = int(floor(x));
    return mix(get_peak(i0), get_peak(min(i0 + 1, 23)), fract(x));
}

void main() {
    vec2 size_px = max(u_rect_px.zw, vec2(1.0));
    float dpi = max(u_time_dpi.z, 1.0);
    bool is_dark = u_time_dpi.w > 0.5;

    /* Own rounded-rect SDF mask + ancestor rounded-rect clip mask */
    float d_self = sd_rbox(v_local_px - 0.5 * size_px, 0.5 * size_px, u_radii);
    float m_self = 1.0 - smoothstep(-0.65, 0.65, d_self);
    vec2 clip_c  = 0.5 * (u_clip_rect.xy + u_clip_rect.zw);
    vec2 clip_h  = max(0.5 * (u_clip_rect.zw - u_clip_rect.xy), vec2(0.0));
    float d_clip = sd_rbox(v_screen_px - clip_c, clip_h, u_clip_radii);
    float m_clip = 1.0 - smoothstep(-0.65, 0.65, d_clip);
    float mask   = m_self * m_clip * clamp(u_flags.x, 0.0, 1.0);
    if (mask <= 0.0005) {
        out_color = vec4(0.0);
        return;
    }

    float bass        = clamp(u_params[20].x, 0.0, 1.2);
    float energy      = clamp(u_params[20].y, 0.0, 1.2);
    float phase       = u_params[20].z;
    float rad_angle   = u_params[20].w;
    int   mode        = int(floor(u_params[21].x + 0.5));
    if (mode == 3) {
        /* ==================== MODE 3: DUAL-TEXTURE ALBUM ART CROSSFADE ==================== */
        float xfade = clamp(u_params[23].z, 0.0, 1.0);
        float blend = smoothstep(0.0, 1.0, xfade);
        vec2 uv_a = clamp((v_uv - vec2(0.5)) * (1.0 - 0.04 * blend) + vec2(0.5), vec2(0.0), vec2(1.0));
        vec2 uv_b = clamp((v_uv - vec2(0.5)) * (1.0 + 0.04 * (1.0 - blend)) + vec2(0.5), vec2(0.0), vec2(1.0));
        vec4 art_a = textureLod(u_image, uv_a, 0.0);
        vec4 art_b = textureLod(u_image_b, uv_b, 0.0);
        vec3 art_lin = mix(art_a.rgb, art_b.rgb, blend);
        float dither_art = ign_dither(v_screen_px) * (1.0 / 510.0) * mask;
        out_color = vec4(max(art_lin * mask + vec3(dither_art), vec3(0.0)), mask);
        return;
    }
    bool  is_showcase = u_params[21].y > 0.5;
    float rad_cy_norm = (u_params[21].z > 0.05) ? u_params[21].z : (is_showcase ? 0.50 : 0.44);
    float intensity   = (u_params[21].w > 0.01) ? clamp(u_params[21].w, 0.1, 1.5) : 1.0;

    vec3 base_ac_srgb = (u_params[22].w > 0.5) ? u_params[22].rgb : u_theme_accent.rgb;
    float alpha_scale = (u_params[23].x > 0.001) ? u_params[23].x : (is_showcase ? 0.96 : (is_dark ? 0.34 : 0.24));
    float rad_inner_n = (u_params[23].y > 0.01) ? u_params[23].y : (is_showcase ? 0.23 : 0.20);

    /* Calibrate sRGB lightness for Dark vs Light mode so contrast stays crisp & WCAG safe */
    vec3 ac_hsl = rgb_to_hsl(base_ac_srgb);
    if (is_dark) {
        ac_hsl.y = clamp(max(ac_hsl.y, 0.62), 0.55, 0.95);
        ac_hsl.z = clamp(ac_hsl.z, 0.52, 0.68);
    } else {
        ac_hsl.y = clamp(max(ac_hsl.y, 0.65), 0.60, 0.92);
        ac_hsl.z = clamp(ac_hsl.z, 0.30, 0.42);
    }
    vec3 ac_srgb   = hsl_to_rgb(ac_hsl);
    vec3 cool_srgb = shift_hue_srgb(ac_srgb, -36.0, 1.05, is_dark ? -0.04 : -0.02);
    vec3 warm_srgb = shift_hue_srgb(ac_srgb, +44.0, 1.08, is_dark ? +0.06 : +0.02);
    vec3 hot_srgb  = is_dark ? mix(warm_srgb, vec3(1.0, 0.97, 0.92), 0.58)
                             : mix(warm_srgb, vec3(0.95, 0.35, 0.12), 0.22);

    vec3 c_cool = srgb_to_lin(cool_srgb);
    vec3 c_main = srgb_to_lin(ac_srgb);
    vec3 c_warm = srgb_to_lin(warm_srgb);
    vec3 c_hot  = srgb_to_lin(hot_srgb);

    vec3  acc_lin = vec3(0.0);
    float acc_a   = 0.0;

    /* Subtle dark/light backdrop gradient in Showcase stage so reflections pop */
    if (is_showcase) {
        vec3 stage_bg = srgb_to_lin(u_theme_bg.rgb);
        float vig = 1.0 - 0.35 * length((v_uv - vec2(0.5)) * vec2(1.15, 1.25));
        vec3 base_tint = is_dark
            ? mix(stage_bg * 0.72, c_cool * 0.06 + c_main * 0.04, clamp(0.35 + bass * 0.35, 0.0, 0.85))
            : mix(stage_bg * 0.96, c_main * 0.08 + stage_bg * 0.92, clamp(0.22 + bass * 0.25, 0.0, 0.6));
        acc_lin = base_tint * clamp(vig, 0.65, 1.0);
        acc_a   = is_dark ? 0.88 : 0.82;
    }

    if (mode == 0) {
        /* ==================== MODE 0: SPECTRUM ==================== */
        float margin = is_showcase ? 0.035 : 0.025;
        float base_y = is_showcase ? 0.78 : 0.96;
        float max_h  = is_showcase ? 0.66 : 0.56;
        float span_x = 1.0 - 2.0 * margin;
        float slot_w = span_x / 24.0;
        float bar_w  = slot_w * (is_showcase ? 0.62 : 0.58);
        float px_w   = bar_w * size_px.x;
        float px_rad = clamp(px_w * 0.38, 2.0 * dpi, 5.5 * dpi);

        /* Bass-reactive elliptical floor aura */
        vec2 aura_p = vec2((v_uv.x - 0.5) * 1.35, (v_uv.y - base_y) * 2.7);
        float aura = exp(-dot(aura_p, aura_p) * 3.8) * (0.16 + bass * 0.42) * intensity;
        vec3 aura_col = mix(c_cool, c_main, 0.55 + 0.3 * sin(phase * 0.35));
        acc_lin += aura_col * aura * (is_dark ? 0.55 : 0.28);
        acc_a    = max(acc_a, aura * (is_dark ? 0.45 : 0.26));

        /* Evaluate closest bars (center + 2 neighbors each side for true optical bloom) */
        float f_idx = (v_uv.x - margin) / slot_w - 0.5;
        int center_i = clamp(int(floor(f_idx + 0.5)), 0, 23);

        for (int off = -2; off <= 2; off++) {
            int bi = center_i + off;
            if (bi < 0 || bi >= 24) continue;
            float bv = clamp(get_bar(bi) * intensity, 0.015, 1.0);
            float pv = clamp(get_peak(bi) * intensity, bv, 1.02);
            float cx_px = (margin + (float(bi) + 0.5) * slot_w) * size_px.x;
            float base_px = base_y * size_px.y;
            float bh_px = max(3.0 * dpi, bv * max_h * size_px.y);
            float top_px = base_px - bh_px;

            vec2 bar_center = vec2(cx_px, 0.5 * (top_px + base_px));
            vec2 bar_half   = vec2(0.5 * px_w, 0.5 * bh_px);
            float d_bar = sd_rbox(v_local_px - bar_center, bar_half,
                                  vec4(px_rad, px_rad, 1.5 * dpi, 1.5 * dpi));

            /* Vertical gradient parameter 0 at floor -> 1 at bar tip */
            float t_h = clamp((base_px - v_local_px.y) / max(max_h * size_px.y, 1.0), 0.0, 1.0);
            float t_local = clamp((base_px - v_local_px.y) / max(bh_px, 1.0), 0.0, 1.0);
            vec3 b_col = (t_h < 0.5)
                       ? mix(c_cool, c_main, t_h * 2.0)
                       : mix(c_main, c_warm, (t_h - 0.5) * 2.0);
            b_col = mix(b_col, c_hot, smoothstep(0.76, 1.0, t_local) * (0.35 + 0.5 * bv));

            /* Soft per-pixel optical bloom around energetic bars */
            float bloom_sig = (is_showcase ? 11.0 : 15.0) * dpi;
            float bloom = exp(-max(d_bar, 0.0) * max(d_bar, 0.0) / (2.0 * bloom_sig * bloom_sig));
            float bloom_amp = (is_showcase ? 0.24 : 0.16) * (0.25 + bv * 0.95);
            acc_lin += b_col * bloom * bloom_amp * (is_dark ? 1.0 : 0.42);
            acc_a    = max(acc_a, bloom * bloom_amp * (is_dark ? 0.55 : 0.30));

            if (off == 0) {
                /* Crisp solid bar body */
                float cov = 1.0 - smoothstep(-0.75, 0.75, d_bar);
                float body_a = cov * (is_showcase ? (0.86 + 0.14 * bv)
                                                  : (is_dark ? (0.58 + 0.34 * bv) : (0.72 + 0.24 * bv)));
                if (body_a > 0.001) {
                    acc_lin = mix(acc_lin, b_col * (is_dark ? (1.05 + 0.32 * bv) : 0.95), body_a);
                    acc_a   = max(acc_a, body_a);
                }

                /* Floating gravity-accelerated peak-hold cap */
                if (pv > 0.035) {
                    float py_px = base_px - pv * max_h * size_px.y - 3.0 * dpi;
                    float cap_h = (is_showcase ? 2.4 : 2.0) * dpi;
                    float d_cap = sd_rbox(v_local_px - vec2(cx_px, py_px),
                                          vec2(0.5 * px_w, 0.5 * cap_h),
                                          vec4(cap_h * 0.5));
                    float cap_cov = 1.0 - smoothstep(-0.7, 0.7, d_cap);
                    float cap_glow = exp(-max(d_cap, 0.0) / (4.5 * dpi)) * 0.35 * pv;
                    vec3 cap_col = mix(c_warm, c_hot, 0.45 + 0.45 * pv);
                    acc_lin += cap_col * cap_glow * (is_dark ? 1.0 : 0.45);
                    acc_lin  = mix(acc_lin, cap_col * (is_dark ? 1.25 : 0.95), cap_cov * 0.95);
                    acc_a    = max(acc_a, max(cap_cov * 0.95, cap_glow * 0.5));
                }

                /* Showcase mirrored glass floor reflection */
                if (is_showcase && v_local_px.y > base_px) {
                    float ref_dy = v_local_px.y - base_px;
                    float ref_h  = min(bh_px * 0.46, (1.0 - base_y) * size_px.y * 0.92);
                    if (ref_dy < ref_h + 6.0 * dpi) {
                        vec2 r_center = vec2(cx_px, base_px + 0.5 * ref_h);
                        float d_ref = sd_rbox(v_local_px - r_center,
                                              vec2(0.5 * px_w * 1.04, 0.5 * ref_h),
                                              vec4(1.5 * dpi, 1.5 * dpi, px_rad, px_rad));
                        float r_cov = 1.0 - smoothstep(-0.6 * dpi, 1.8 * dpi, d_ref);
                        float decay = exp(-ref_dy / max(0.32 * (1.0 - base_y) * size_px.y, 10.0 * dpi));
                        float r_a = r_cov * decay * (is_dark ? 0.34 : 0.22);
                        acc_lin += mix(c_cool, c_main, 0.35) * r_a;
                        acc_a    = max(acc_a, r_a);
                    }
                }
            }
        }

        /* Showcase luminous baseline hairline */
        if (is_showcase) {
            float dy_line = abs(v_local_px.y - base_y * size_px.y);
            float h_fade  = smoothstep(0.0, 0.08, v_uv.x) * (1.0 - smoothstep(0.92, 1.0, v_uv.x));
            float line_c  = exp(-dy_line / (1.1 * dpi)) * h_fade * (is_dark ? 0.45 : 0.28);
            acc_lin += mix(c_main, c_hot, 0.35) * line_c;
            acc_a    = max(acc_a, line_c);
        }

    } else if (mode == 1) {
        /* ==================== MODE 1: WAVEFORM (LIQUID AURORA) ==================== */
        float cy_uv = is_showcase ? 0.50 : 0.56;
        float cy_px = cy_uv * size_px.y;
        float amp_px = size_px.y * (is_showcase ? 0.31 : 0.24) * intensity;

        /* Elliptical bass-reactive nebula aura */
        vec2 neb_p = vec2((v_uv.x - 0.5) * 1.45, (v_uv.y - cy_uv) * 2.5);
        float neb = exp(-dot(neb_p, neb_p) * 3.4) * (0.18 + bass * 0.45) * intensity;
        acc_lin += mix(c_cool, c_main, 0.5) * neb * (is_dark ? 0.52 : 0.25);
        acc_a    = max(acc_a, neb * (is_dark ? 0.42 : 0.22));

        /* Hann edge envelope so aurora tapers smoothly at left/right boundaries */
        float env = pow(sin(clamp(v_uv.x, 0.0, 1.0) * PI), 0.72);
        float w_base = sample_wave_cr(v_uv.x);

        /* 3 phase-drifting harmonic ribbons: Back (Cool), Main (Accent), Front (Warm hot-core) */
        for (int r = 0; r < 3; r++) {
            float rf = float(r);
            float u_shift = fract(v_uv.x + (r == 0 ? 0.035 : (r == 2 ? -0.025 : 0.0)));
            float w_s = (r == 1) ? w_base : sample_wave_cr(u_shift);
            float harm = (r == 0)
                ? (0.20 * sin(v_uv.x * TAU * 1.8 - phase * 0.65) + 0.10 * cos(v_uv.x * TAU * 3.1 + phase * 0.4))
                : ((r == 1)
                    ? (0.14 * sin(v_uv.x * TAU * 2.4 + phase * 1.05))
                    : (0.16 * sin(v_uv.x * TAU * 3.2 - phase * 1.38 + 1.1) + 0.08 * sin(v_uv.x * TAU * 5.0 + phase * 0.9)));

            float y_off = (w_s * (0.78 + 0.14 * rf) + harm * (0.45 + 0.55 * energy)) * amp_px * env;
            float curve_y = cy_px - y_off;
            float d_curve = abs(v_local_px.y - curve_y);

            /* Estimate local slope for Euclidean perpendicular curve distance (no thin spikes!) */
            float eps = 0.008;
            float w_n = sample_wave_cr(clamp(v_uv.x + eps, 0.0, 1.0));
            float dy_dx = (w_n - w_s) * amp_px * env / max(eps * size_px.x, 1.0);
            float perp_d = d_curve / sqrt(1.0 + dy_dx * dy_dx);

            vec3 r_col = (r == 0) ? c_cool : ((r == 1) ? c_main : c_warm);
            vec3 r_crest = (r == 2) ? c_hot : mix(r_col, c_hot, 0.42);

            /* Translucent aurora veil between curve and centerline */
            bool between = (v_local_px.y >= min(curve_y, cy_px)) && (v_local_px.y <= max(curve_y, cy_px));
            float veil = 0.0;
            if (between) {
                float frac_c = 1.0 - clamp(d_curve / max(abs(y_off), 1.0), 0.0, 1.0);
                veil = pow(frac_c, 1.55) * (r == 1 ? 0.24 : 0.15) * (0.45 + 0.55 * energy) * env;
            }

            /* Analytical outer optical glow + crisp filament crest */
            float glow_sig = ((r == 1) ? 10.5 : 8.0) * dpi;
            float glow = exp(-(perp_d * perp_d) / (2.0 * glow_sig * glow_sig)) * (r == 1 ? 0.36 : 0.24) * env;
            float core_w = ((r == 1) ? 1.8 : 1.35) * dpi;
            float core = exp(-perp_d / core_w) * (r == 1 ? 0.95 : 0.72) * env;

            float scale_l = is_dark ? 1.0 : 0.72;
            acc_lin += r_col * (veil + glow) * scale_l + r_crest * core * (is_dark ? 1.18 : 0.90);
            acc_a    = max(acc_a, clamp(veil * 0.8 + glow * 0.7 + core, 0.0, 0.98));

            /* Subtle lower harmonic mirror crest in Showcase */
            if (is_showcase && r == 1) {
                float mir_y = cy_px + y_off * 0.48;
                float d_mir = abs(v_local_px.y - mir_y) / sqrt(1.0 + 0.25 * dy_dx * dy_dx);
                float mir_c = exp(-d_mir / (1.8 * dpi)) * 0.32 * env;
                acc_lin += c_cool * mir_c * (is_dark ? 0.95 : 0.55);
                acc_a    = max(acc_a, mir_c * 0.65);
            }
        }

        /* Subtle centerline reference in Showcase */
        if (is_showcase) {
            float cl = exp(-abs(v_local_px.y - cy_px) / (1.0 * dpi)) * env * (is_dark ? 0.16 : 0.12);
            acc_lin += c_main * cl;
            acc_a    = max(acc_a, cl);
        }

    } else {
        /* ==================== MODE 2: RADIAL (CELESTIAL CORONA) ==================== */
        float min_dim = max(min(size_px.x, size_px.y), 1.0);
        vec2 center_px = vec2(0.5 * size_px.x, rad_cy_norm * size_px.y);
        vec2 p = (v_local_px - center_px) / min_dim;
        float dist = length(p);
        float theta = atan(p.y, p.x); /* -PI..PI */
        float ang01 = fract(theta / TAU);

        float r_in  = rad_inner_n;
        float r_max = is_showcase ? 0.22 : 0.24;

        /* Bass-pulsing radial nebula bloom */
        float neb_d = (dist - r_in * 1.12) / (0.24 + 0.08 * bass);
        float neb = exp(-neb_d * neb_d * 2.2) * (0.22 + bass * 0.45) * intensity;
        acc_lin += mix(c_cool, c_main, 0.5 + 0.4 * sin(theta * 2.0 + rad_angle)) * neb * (is_dark ? 0.62 : 0.28);
        acc_a    = max(acc_a, neb * (is_dark ? 0.50 : 0.25));

        /* Two counter-rotating smooth polar liquid corona waves */
        for (int cw = 0; cw < 2; cw++) {
            float dir = (cw == 0) ? 1.0 : -1.0;
            float a_rot = fract((theta + dir * rad_angle * (cw == 0 ? 1.2 : 0.85)) / TAU);
            /* Mirror spectrum symmetrically around circle for seamless wrap */
            float bin_f = abs(a_rot * 2.0 - 1.0) * 23.0;
            float bv = sample_bar_lin(bin_f) * intensity;
            float wave_r = r_in + (0.025 + bv * r_max * (cw == 0 ? 0.72 : 0.56))
                         + 0.012 * sin(theta * (cw == 0 ? 6.0 : 4.0) + dir * phase * 0.9);
            float dr = abs(dist - wave_r) * min_dim;
            float glow = exp(-(dr * dr) / (2.0 * (7.5 * dpi) * (7.5 * dpi))) * 0.28;
            float crest = exp(-dr / (1.5 * dpi)) * 0.75;
            float fill = (dist > r_in && dist < wave_r)
                       ? (smoothstep(r_in, wave_r, dist) * 0.14 * (0.4 + 0.6 * bv)) : 0.0;
            vec3 w_col = (cw == 0) ? c_cool : c_warm;
            acc_lin += w_col * (fill + glow) * (is_dark ? 1.0 : 0.55)
                     + mix(w_col, c_hot, 0.35) * crest * (is_dark ? 0.95 : 0.65);
            acc_a    = max(acc_a, clamp(fill + glow * 0.7 + crest * 0.85, 0.0, 0.95));
        }

        /* 48 glowing spectral rays + orbiting peak pearls */
        float ray_f = ang01 * 48.0;
        int ray_i = int(floor(ray_f + 0.5)) % 48;
        float ray_theta = (float(ray_i) / 48.0) * TAU;
        float d_ang = abs(atan(sin(theta - ray_theta), cos(theta - ray_theta)));
        /* Arc distance in physical pixels from ray axis */
        float arc_px = d_ang * max(dist, r_in) * min_dim;

        /* Fold 48 rays symmetrically onto 24 FFT bins */
        float sym_bin = (ray_i < 24) ? float(ray_i) : float(47 - ray_i);
        float rbv = clamp(sample_bar_lin(sym_bin) * intensity, 0.03, 1.0);
        float rpv = clamp(sample_peak_lin(sym_bin) * intensity, rbv, 1.04);
        float r_end = r_in + (0.02 + rbv * r_max);
        float r_peak = r_in + (0.028 + rpv * r_max);

        /* Capsule SDF along radial segment [r_in, r_end] */
        float r_clamped = clamp(dist, r_in, r_end);
        float seg_d_px = length(vec2(arc_px, (dist - r_clamped) * min_dim));
        float ray_hw = clamp((is_showcase ? 1.75 : 1.5) * dpi, 1.2, 3.2);
        float ray_cov = 1.0 - smoothstep(ray_hw - 0.7, ray_hw + 0.7, seg_d_px);
        float ray_glow = exp(-(seg_d_px * seg_d_px) / (2.0 * (5.5 * dpi) * (5.5 * dpi))) * (0.22 + 0.40 * rbv);

        float t_rad = clamp((dist - r_in) / max(r_max, 0.01), 0.0, 1.0);
        vec3 ray_col = (t_rad < 0.5)
                     ? mix(c_cool, c_main, t_rad * 2.0)
                     : mix(c_main, c_warm, (t_rad - 0.5) * 2.0);
        ray_col = mix(ray_col, c_hot, smoothstep(0.65, 1.0, t_rad) * (0.3 + 0.55 * rbv));

        acc_lin += ray_col * ray_glow * (is_dark ? 1.0 : 0.45);
        acc_lin  = mix(acc_lin, ray_col * (is_dark ? (1.1 + 0.3 * rbv) : 0.92), ray_cov * 0.92);
        acc_a    = max(acc_a, max(ray_cov * 0.92, ray_glow * 0.65));

        /* Orbiting luminous peak pearls */
        if (rpv > 0.05) {
            float pearl_d_px = length(vec2(arc_px, (dist - r_peak) * min_dim));
            float p_rad = (is_showcase ? 2.1 : 1.7) * dpi;
            float p_cov = 1.0 - smoothstep(p_rad - 0.7, p_rad + 0.7, pearl_d_px);
            float p_glw = exp(-pearl_d_px / (4.0 * dpi)) * 0.42 * rpv;
            vec3 p_col = mix(c_warm, c_hot, 0.55 + 0.4 * rpv);
            acc_lin += p_col * p_glw * (is_dark ? 1.0 : 0.45);
            acc_lin  = mix(acc_lin, p_col * (is_dark ? 1.3 : 0.95), p_cov * 0.96);
            acc_a    = max(acc_a, max(p_cov * 0.96, p_glw * 0.5));
        }

        /* Crisp inner luminous halo ring */
        float ring_d_px = abs(dist - r_in) * min_dim;
        float ring_core = exp(-ring_d_px / (1.4 * dpi)) * (0.65 + 0.35 * bass);
        float ring_glow = exp(-(ring_d_px * ring_d_px) / (2.0 * (6.0 * dpi) * (6.0 * dpi))) * (0.28 + 0.25 * bass);
        vec3 ring_col = mix(c_main, c_hot, 0.38 + 0.25 * bass);
        acc_lin += ring_col * (ring_glow + ring_core) * (is_dark ? 1.0 : 0.62);
        acc_a    = max(acc_a, clamp(ring_core * 0.88 + ring_glow * 0.5, 0.0, 0.95));
    }

    /* Ambient vertical fade near top so header typography always sits on calm, high-contrast glass */
    if (!is_showcase) {
        float top_calm = smoothstep(0.0, 0.34, v_uv.y);
        float scale_amb = mix(0.28, 1.0, top_calm);
        acc_lin *= scale_amb;
        acc_a   *= scale_amb;
    }

    /* Final alpha calibration + anti-banding blue-noise dither (~1 LSB in linear) */
    float final_a = clamp(acc_a * alpha_scale, 0.0, 1.0) * mask;
    vec3 final_lin = max(acc_lin * alpha_scale * mask, vec3(0.0));
    float dither = ign_dither(v_screen_px) * (1.0 / 510.0) * final_a;
    final_lin = max(final_lin + vec3(dither), vec3(0.0));

    /* Output premultiplied linear RGBA16F (exact SRC_OVER contract) */
    out_color = vec4(final_lin, final_a);
}
