#version 300 es
precision highp float;

/*
 * Ignite UI — Nocturne Calligraphic Silk-Filament Shader (WebGL2 GLSL ES 3.00)
 * Mathematically identical to nocturne_hero.frag (Vulkan SPIR-V) and nocturne_hero.wgsl (WebGPU).
 */

uniform vec4 u_ubo[32];
uniform int  u_linear_rt;

in vec2 v_uv;
in vec2 v_local_px;
in vec2 v_screen_px;

out vec4 out_color;

float srgb_to_lin_1(float c) {
    c = clamp(c, 0.0, 1.0);
    return (c <= 0.04045) ? (c / 12.92) : pow((c + 0.055) / 1.055, 2.4);
}

vec3 srgb_to_lin(vec3 c) {
    return vec3(srgb_to_lin_1(c.r), srgb_to_lin_1(c.g), srgb_to_lin_1(c.b));
}

float lin_to_srgb_1(float c) {
    c = clamp(c, 0.0, 1.0);
    return (c <= 0.0031308) ? (c * 12.92) : (1.055 * pow(c, 1.0 / 2.4) - 0.055);
}

vec3 lin_to_srgb(vec3 c) {
    return vec3(lin_to_srgb_1(c.r), lin_to_srgb_1(c.g), lin_to_srgb_1(c.b));
}

vec3 soft_hdr_cap(vec3 c) {
    return c / (vec3(1.0) + max(c, vec3(0.0)) * 0.22);
}

float sd_rbox(vec2 p, vec2 b, vec4 r) {
    float rad = (p.x > 0.0) ? ((p.y > 0.0) ? r.z : r.y)
                            : ((p.y > 0.0) ? r.w : r.x);
    rad = min(rad, min(b.x, b.y));
    vec2 q = abs(p) - b + vec2(rad);
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - rad;
}

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float blue_dither(vec2 p) {
    float c = hash12(p);
    float n = 0.25 * (hash12(p + vec2(1.0, 0.0)) + hash12(p - vec2(1.0, 0.0)) +
                      hash12(p + vec2(0.0, 1.0)) + hash12(p - vec2(0.0, 1.0)));
    return clamp((c - n) * 1.15, -0.5, 0.5);
}

vec3 apply_light_mode_canvas(vec3 dark_col, vec3 theme_bg_lin, vec3 pri, vec3 acc, float is_light) {
    if (is_light < 0.5) {
        return dark_col;
    }
    vec3 alabaster = max(theme_bg_lin, srgb_to_lin(vec3(0.90, 0.91, 0.94)));
    float energy = clamp(dot(dark_col, vec3(0.2126, 0.7152, 0.0722)) * 1.85, 0.0, 0.64);
    float peak = max(dark_col.r, max(dark_col.g, dark_col.b));
    vec3 silk_dir = (peak > 0.01) ? (dark_col / peak) : mix(pri, acc, 0.5);
    vec3 chroma = mix(mix(pri, acc, 0.45), silk_dir, 0.44);
    return mix(alabaster, mix(alabaster * 0.68, chroma, 0.56), energy);
}

void main() {
    vec4 u_rect_px      = u_ubo[0];
    vec4 u_clip_rect    = u_ubo[1];
    vec4 u_clip_radii   = u_ubo[2];
    vec4 u_radii        = u_ubo[3];
    vec4 u_time_dpi     = u_ubo[4];
    vec4 u_flags        = u_ubo[5];
    vec4 u_theme_bg     = u_ubo[6];
    vec4 u_theme_accent = u_ubo[7];
    vec4 u_p0           = u_ubo[8];
    vec4 u_p1           = u_ubo[9];

    if (v_screen_px.x < u_clip_rect.x - 1.0 || v_screen_px.y < u_clip_rect.y - 1.0 ||
        v_screen_px.x > u_clip_rect.z + 1.0 || v_screen_px.y > u_clip_rect.w + 1.0) {
        discard;
    }
    float clip_mask = 1.0;
    float max_cr = max(max(u_clip_radii.x, u_clip_radii.y), max(u_clip_radii.z, u_clip_radii.w));
    if (max_cr > 0.5) {
        vec2 ch = max((u_clip_rect.zw - u_clip_rect.xy) * 0.5, vec2(0.5));
        float dc = sd_rbox(v_screen_px - (u_clip_rect.xy + ch), ch, u_clip_radii);
        clip_mask = smoothstep(0.6, -0.6, dc);
        if (clip_mask <= 0.001) discard;
    } else if (v_screen_px.x < u_clip_rect.x || v_screen_px.y < u_clip_rect.y ||
               v_screen_px.x > u_clip_rect.z || v_screen_px.y > u_clip_rect.w) {
        discard;
    }

    vec2 sz = max(u_rect_px.zw, vec2(1.0));
    vec2 half_sz = sz * 0.5;
    float d_own = sd_rbox(v_local_px - half_sz, half_sz, u_radii);
    float own_mask = smoothstep(0.6, -0.6, d_own);
    float opacity = clamp(u_flags.x, 0.0, 1.0);
    float mask = clip_mask * own_mask * opacity;
    if (mask <= 0.001) discard;

    vec2 uv = clamp(v_uv, vec2(0.0), vec2(1.0));
    float aspect = max(sz.x / sz.y, 0.25);
    float tm = u_p0.x;
    float inten = clamp(u_p0.y > 0.001 ? u_p0.y : 1.0, 0.0, 1.5);
    float is_light = (u_time_dpi.w > 0.5) ? 0.0 : 1.0;
    bool topbar_mode = (u_p1.y > 0.5);

    vec3 theme_bg_lin = srgb_to_lin(u_theme_bg.rgb);
    vec3 c_pri = max(srgb_to_lin(u_theme_accent.rgb), srgb_to_lin(vec3(0.32, 0.22, 0.72)));
    vec3 acc2_srgb = vec3(u_p0.z, u_p0.w, u_p1.x);
    float acc2_sum = acc2_srgb.r + acc2_srgb.g + acc2_srgb.b;
    vec3 c_acc = (acc2_sum > 0.05) ? srgb_to_lin(acc2_srgb) : srgb_to_lin(vec3(0.08, 0.78, 0.96));

    vec3 bg_dark_clamped = clamp(theme_bg_lin, vec3(0.0), vec3(0.08));
    vec3 c_abyss  = mix(srgb_to_lin(vec3(0.042, 0.018, 0.072)), bg_dark_clamped * 0.55, 0.45);
    vec3 c_plum   = mix(srgb_to_lin(vec3(0.115, 0.048, 0.185)), bg_dark_clamped * 1.15 + c_pri * 0.08, 0.45);
    vec3 c_nebula = mix(srgb_to_lin(vec3(0.22, 0.11, 0.37)), c_pri * 0.32, 0.44);
    vec3 c_indigo = mix(srgb_to_lin(vec3(0.09, 0.13, 0.35)), c_acc * 0.24, 0.38);

    vec3 col_lin;
    if (topbar_mode) {
        float nw1 = 0.5 + 0.5 * sin(uv.x * 4.8 + tm * 0.14);
        col_lin = mix(c_abyss, c_plum, 0.35 + 0.35 * nw1);

        float ph_a = uv.x * 5.2 - tm * 0.20;
        float ph_b = uv.x * 9.8 + tm * 0.24;
        float y_bar = 0.50 + 0.22 * sin(ph_a) + 0.09 * cos(ph_b);
        float dy_du = 0.22 * 5.2 * cos(ph_a) - 0.09 * 9.8 * sin(ph_b);
        float bar_asp = max(aspect * 0.35, 0.5);
        float rd = (uv.y - y_bar) / sqrt(1.0 + (dy_du / bar_asp) * (dy_du / bar_asp));
        float core = exp(-(rd * 5.5) * (rd * 5.5));
        float halo = exp(-(rd * 1.9) * (rd * 1.9));
        float pulse = 0.72 + 0.28 * sin(uv.x * 3.5 + tm * 0.30);

        vec3 b_col = mix(c_pri, c_acc, 0.5 + 0.5 * sin(uv.x * 3.8 - tm * 0.22));
        col_lin += (b_col * (halo * 0.24 + core * 0.42) + vec3(0.88, 0.96, 1.0) * (core * 0.14)) * pulse;
    } else {
        float pan_x = 0.10 * (0.5 + 0.45 * sin(tm * 0.22));
        float pan_y = 0.08 * (0.5 + 0.45 * cos(tm * 0.18));
        vec2 np = vec2(pan_x, pan_y) + uv * 0.90;
        float nu = np.x;
        float nv = np.y;

        float nw1 = 0.5 + 0.5 * sin(nu * 5.2 + nv * 3.1 + tm * 0.13);
        float nw2 = 0.5 + 0.5 * cos(nu * 3.8 - nv * 4.4 - tm * 0.10);
        float nw3 = 0.5 + 0.5 * sin(nu * 7.4 - nv * 2.6 + tm * 0.08);

        col_lin = mix(c_abyss, c_plum, clamp(0.30 + 0.50 * (1.0 - nv) + 0.24 * nw1, 0.0, 1.0));
        col_lin = mix(col_lin, c_nebula, smoothstep(0.28, 0.94, nw1 * 0.62 + nw3 * 0.38) * 0.52);
        col_lin = mix(col_lin, c_indigo, smoothstep(0.36, 0.96, nw2) * 0.36);

        float ph1a = nu * 6.2831853 + tm * 0.21;
        float ph1b = nu * 10.4719755 - tm * 0.13;
        float y1 = 0.22 + 0.135 * sin(ph1a) + 0.032 * cos(ph1b);
        float dy1_du = 0.135 * 6.2831853 * cos(ph1a) - 0.032 * 10.4719755 * sin(ph1b);
        float rd1 = (nv - y1) / sqrt(1.0 + (dy1_du / aspect) * (dy1_du / aspect));
        float rcore1 = exp(-(rd1 * 30.0) * (rd1 * 30.0));
        float rmid1  = exp(-(rd1 * 12.5) * (rd1 * 12.5));
        float rhalo1 = exp(-(rd1 * 5.0)  * (rd1 * 5.0));
        float pulse1 = 0.78 + 0.22 * sin(nu * 4.2 - tm * 0.35);

        float ph2a = nu * 9.4247780 - tm * 0.18;
        float ph2b = nu * 5.2359878 + tm * 0.14;
        float y2 = 0.68 + 0.135 * cos(ph2a) + 0.030 * sin(ph2b);
        float dy2_du = -0.135 * 9.4247780 * sin(ph2a) + 0.030 * 5.2359878 * cos(ph2b);
        float rd2 = (nv - y2) / sqrt(1.0 + (dy2_du / aspect) * (dy2_du / aspect));
        float rcore2 = exp(-(rd2 * 28.0) * (rd2 * 28.0));
        float rmid2  = exp(-(rd2 * 12.0) * (rd2 * 12.0));
        float rhalo2 = exp(-(rd2 * 4.8)  * (rd2 * 4.8));
        float pulse2 = 0.78 + 0.22 * cos(nu * 3.6 + tm * 0.30);

        float ph3a = uv.x * 5.2 - tm * 0.20;
        float ph3b = uv.x * 9.8 + tm * 0.26;
        float y3 = 0.045 + 0.028 * sin(ph3a) + 0.011 * cos(ph3b);
        float dy3_du = 0.028 * 5.2 * cos(ph3a) - 0.011 * 9.8 * sin(ph3b);
        float rd3 = (uv.y - y3) / sqrt(1.0 + (dy3_du / aspect) * (dy3_du / aspect));
        float rcore3 = exp(-(rd3 * 42.0) * (rd3 * 42.0));
        float rhalo3 = exp(-(rd3 * 9.5)  * (rd3 * 9.5));
        float pulse3 = 0.70 + 0.30 * sin(uv.x * 3.5 + tm * 0.32);

        vec3 r1_halo = mix(srgb_to_lin(vec3(0.46, 0.20, 0.86)), c_pri, 0.58);
        vec3 r1_body = mix(srgb_to_lin(vec3(0.76, 0.44, 1.00)), c_pri, 0.50);
        vec3 r1_core = mix(srgb_to_lin(vec3(0.96, 0.90, 1.00)), mix(c_pri, vec3(1.0), 0.72), 0.40);

        vec3 r2_halo = mix(srgb_to_lin(vec3(0.24, 0.40, 0.96)), c_acc, 0.50);
        vec3 r2_body = mix(srgb_to_lin(vec3(0.06, 0.82, 0.97)), c_acc, 0.62);
        vec3 r2_core = mix(srgb_to_lin(vec3(0.80, 0.97, 1.00)), mix(c_acc, vec3(1.0), 0.72), 0.35);

        vec3 r3_col  = mix(r1_body, r2_body, 0.5 + 0.5 * sin(uv.x * 4.0 - tm * 0.25));

        col_lin += (r1_halo * (rhalo1 * 0.20)
                  + r1_body * (rmid1  * 0.38)
                  + r1_core * (rcore1 * 0.48)) * pulse1;
        col_lin += (r2_halo * (rhalo2 * 0.14)
                  + r2_body * (rmid2  * 0.28)
                  + r2_core * (rcore2 * 0.36)) * pulse2;
        col_lin += (r3_col  * (rhalo3 * 0.13 + rcore3 * 0.38)
                  + vec3(0.88, 0.96, 1.0) * (rcore3 * 0.16)) * pulse3;

        vec2 vc = uv - vec2(0.5);
        col_lin *= clamp(1.0 - dot(vc, vc) * 0.32, 0.74, 1.0);
    }

    col_lin = apply_light_mode_canvas(soft_hdr_cap(col_lin * inten), theme_bg_lin, c_pri, c_acc, is_light);
    float dither = blue_dither(v_screen_px) * (1.0 / 510.0);
    col_lin = max(col_lin + vec3(dither), vec3(0.0));

    if (u_linear_rt != 0) {
        out_color = vec4(col_lin * mask, mask);
    } else {
        out_color = vec4(lin_to_srgb(col_lin) * mask, mask);
    }
}
