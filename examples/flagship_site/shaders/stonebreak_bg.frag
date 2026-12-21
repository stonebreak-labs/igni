#version 450

/*
 * Ignite UI — Stonebreak Atmospheric Ambient Backdrop (Vulkan GLSL 450, RGBA16F Linear Light)
 *
 * Whole-page hardware-accelerated atmospheric lighting behind translucent Kawase surfaces:
 *   - Wide-radius Electric Cyan & Molten Amber radial glows over deep Basalt Obsidian (Dark)
 *   - Whisper-soft Ice Cyan & Warm Peach washes over Cool Alabaster (Light)
 *   - Adapts automatically to all 4 built-in theme presets via u_theme_bg, u_theme_accent, and u_params
 *   - 2D Laplacian blue-noise dithering for zero 8-bit gradient banding
 *   - 0% idle CPU when static (tm stays constant until optional gentle drift is enabled)
 */

layout(std140, set = 0, binding = 0) uniform IuiShaderUbo {
    vec4 u_rect_px;
    vec4 u_clip_rect;
    vec4 u_clip_radii;
    vec4 u_radii;
    vec4 u_time_dpi;
    vec4 u_flags;
    vec4 u_theme_bg;
    vec4 u_theme_accent;
    vec4 u_params[24];
};

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec2 v_local_px;
layout(location = 2) in vec2 v_screen_px;

layout(location = 0) out vec4 out_color;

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

void main() {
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
    float tm = u_params[0].x;
    float inten = clamp(u_params[0].y > 0.001 ? u_params[0].y : 1.0, 0.0, 1.5);
    float is_light = (u_time_dpi.w > 0.5) ? 0.0 : 1.0;

    vec3 bg_lin = srgb_to_lin(u_theme_bg.rgb);
    vec3 pri_srgb = u_theme_accent.rgb;
    vec3 acc_srgb = vec3(u_params[0].z, u_params[0].w, u_params[1].x);
    if (acc_srgb.r + acc_srgb.g + acc_srgb.b < 0.05) {
        acc_srgb = vec3(1.0, 0.427, 0.0);
    }
    vec3 c_pri = srgb_to_lin(pri_srgb);
    vec3 c_acc = srgb_to_lin(acc_srgb);

    /* Four broad, organic Gaussian atmospheric light sources with smooth Lissajous drift & breathing */
    vec2 p_cyan_hi  = vec2(0.66 + 0.11 * sin(tm * 0.42),       0.12 + 0.07 * cos(tm * 0.31));
    vec2 p_amber_hi = vec2(0.16 + 0.09 * cos(tm * 0.36 + 0.4), 0.22 + 0.08 * sin(tm * 0.47));
    vec2 p_cyan_lo  = vec2(0.22 + 0.10 * sin(tm * 0.29 + 1.2), 0.84 + 0.06 * cos(tm * 0.39));
    vec2 p_amber_lo = vec2(0.62 + 0.11 * cos(tm * 0.33 + 0.7), 0.80 + 0.07 * sin(tm * 0.27));

    float r_breath_c = 1.0 + 0.08 * sin(tm * 0.48);
    float r_breath_a = 1.0 + 0.08 * cos(tm * 0.41 + 0.6);

    vec2 d1 = (uv - p_cyan_hi)  / (vec2(0.54, 0.36) * r_breath_c);
    vec2 d2 = (uv - p_amber_hi) / (vec2(0.42, 0.35) * r_breath_a);
    vec2 d3 = (uv - p_cyan_lo)  / (vec2(0.50, 0.36) * r_breath_a);
    vec2 d4 = (uv - p_amber_lo) / (vec2(0.46, 0.34) * r_breath_c);

    float b_cyan  = 0.88 + 0.20 * sin(tm * 0.65);
    float b_amber = 0.88 + 0.20 * cos(tm * 0.54 + 0.9);

    float g_cyan_hi  = exp(-dot(d1, d1) * 1.45) * b_cyan;
    float g_amber_hi = exp(-dot(d2, d2) * 1.55) * b_amber;
    float g_cyan_lo  = exp(-dot(d3, d3) * 1.60) * b_amber;
    float g_amber_lo = exp(-dot(d4, d4) * 1.65) * b_cyan;

    vec3 col_lin;
    if (is_light < 0.5) {
        /* Dark Mode: deep Basalt Obsidian canvas illuminated by wide soft Cyan + Amber glows */
        col_lin = bg_lin
                + c_pri * ((g_cyan_hi * 0.132 + g_cyan_lo * 0.032) * inten)
                + c_acc * ((g_amber_hi * 0.064 + g_amber_lo * 0.036) * inten);
        vec2 vc = uv - vec2(0.5);
        col_lin *= clamp(1.0 - dot(vc, vc) * 0.24, 0.82, 1.0);
        col_lin = col_lin / (vec3(1.0) + max(col_lin, vec3(0.0)) * 0.16);
    } else {
        /* Light Mode: Cool Alabaster canvas with whisper-soft Ice Cyan & Warm Peach washes */
        vec3 pri_wash = mix(bg_lin, mix(c_pri, vec3(0.45, 0.84, 0.98), 0.42), 0.30);
        vec3 acc_wash = mix(bg_lin, mix(c_acc, vec3(0.99, 0.72, 0.50), 0.48), 0.26);
        float w_pri = clamp((g_cyan_hi * 0.90 + g_cyan_lo * 0.30) * inten, 0.0, 0.92);
        float w_acc = clamp((g_amber_hi * 0.84 + g_amber_lo * 0.28) * inten, 0.0, 0.88);
        col_lin = mix(bg_lin, pri_wash, w_pri);
        col_lin = mix(col_lin, acc_wash, w_acc * 0.86);
    }

    float dither = blue_dither(v_screen_px) * (1.0 / 510.0);
    col_lin = max(col_lin + vec3(dither), vec3(0.0));
    out_color = vec4(col_lin * mask, mask);
}
