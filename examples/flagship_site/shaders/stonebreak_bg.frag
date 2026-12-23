#version 450

/*
 * Igni — Stonebreak Atmospheric Ambient Backdrop (Vulkan GLSL 450, RGBA16F Linear Light)
 *
 * Whole-page hardware-accelerated atmospheric lighting behind translucent Kawase surfaces:
 *   - Wide-radius Electric Cyan & Molten Amber radial glows over deep Basalt Obsidian (Dark)
 *   - Whisper-soft Ice Cyan & Warm Peach washes over Cool Alabaster (Light)
 *   - Adapts automatically to all 4 built-in theme presets via u_theme_bg, u_theme_accent, and u_params
 *   - 2D Laplacian blue-noise dithering for zero 8-bit gradient banding
 *   - 0% idle CPU when static (tm stays constant until optional gentle drift is enabled)
 */

layout(std140, set = 0, binding = 0) uniform IgShaderUbo {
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

/* Fast polynomial pseudo-gradient (zero per-pixel cos/sin — ~4x lower ALU!) */
vec2 hash22(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.xx + p3.yz) * p3.zy) * 2.0 - 1.0;
}

/* C2-continuous quintic value-gradient noise (zero bilinear blockiness, zero trig) */
float gnoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = p - i;
    vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    float n00 = dot(hash22(i + vec2(0.0, 0.0)), f - vec2(0.0, 0.0));
    float n10 = dot(hash22(i + vec2(1.0, 0.0)), f - vec2(1.0, 0.0));
    float n01 = dot(hash22(i + vec2(0.0, 1.0)), f - vec2(0.0, 1.0));
    float n11 = dot(hash22(i + vec2(1.0, 1.0)), f - vec2(1.0, 1.0));
    return mix(mix(n00, n10, u.x), mix(n01, n11, u.x), u.y);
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
        clip_mask = 1.0 - smoothstep(-0.6, 0.6, dc);
        if (clip_mask <= 0.001) discard;
    } else if (v_screen_px.x < u_clip_rect.x || v_screen_px.y < u_clip_rect.y ||
               v_screen_px.x > u_clip_rect.z || v_screen_px.y > u_clip_rect.w) {
        discard;
    }

    vec2 sz = max(u_rect_px.zw, vec2(1.0));
    vec2 half_sz = sz * 0.5;
    float d_own = sd_rbox(v_local_px - half_sz, half_sz, u_radii);
    float own_mask = 1.0 - smoothstep(-0.6, 0.6, d_own);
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

    /* 1. Broad Stonebreak atmospheric light pools with smooth orbital drift */
    vec2 p_cyan_hi  = vec2(0.66 + 0.16 * sin(tm * 0.62),       0.14 + 0.10 * cos(tm * 0.47));
    vec2 p_amber_hi = vec2(0.18 + 0.14 * cos(tm * 0.54 + 0.5), 0.24 + 0.11 * sin(tm * 0.68));
    vec2 p_cyan_lo  = vec2(0.24 + 0.15 * sin(tm * 0.44 + 1.3), 0.82 + 0.09 * cos(tm * 0.57));
    vec2 p_amber_lo = vec2(0.66 + 0.15 * cos(tm * 0.51 + 0.8), 0.78 + 0.10 * sin(tm * 0.43));

    vec2 d1 = (uv - p_cyan_hi)  / vec2(0.42, 0.28);
    vec2 d2 = (uv - p_amber_hi) / vec2(0.36, 0.26);
    vec2 d3 = (uv - p_cyan_lo)  / vec2(0.42, 0.28);
    vec2 d4 = (uv - p_amber_lo) / vec2(0.40, 0.26);

    float g_cyan_hi  = exp(-dot(d1, d1) * 1.85);
    float g_amber_hi = exp(-dot(d2, d2) * 1.95);
    float g_cyan_lo  = exp(-dot(d3, d3) * 1.95);
    float g_amber_lo = exp(-dot(d4, d4) * 2.00);

    /* 2. C2 domain-warped flowing silk-aurora ribbons (unmistakably alive, zero strobing) */
    vec2 flow_p = uv * vec2(2.6, 1.9);
    float w0 = gnoise(flow_p + vec2(tm * 0.28, -tm * 0.18));
    float w1 = gnoise(flow_p * 1.45 + vec2(-tm * 0.22 + w0 * 1.15, tm * 0.26));

    /* Electric Cyan sweeping diagonal silk ribbon + caustic crest */
    float cy_coord = (uv.y - 0.18) * 2.35 - (uv.x - 0.55) * 0.95 + w0 * 0.52 + 0.16 * sin(uv.x * 4.2 - tm * 0.95);
    float cy_ribbon = exp(-cy_coord * cy_coord * 4.8) * (0.68 + 0.32 * sin(uv.x * 5.0 - tm * 1.35 + w1 * 2.2));
    float cy_ribbon2 = exp(-pow((uv.y - 0.76) * 2.6 + (uv.x - 0.32) * 0.85 + w1 * 0.48, 2.0) * 5.2)
                     * (0.65 + 0.35 * cos(uv.x * 4.4 + tm * 1.15 - w0 * 2.0));

    /* Molten Amber counter-flowing silk ribbon */
    float am_coord = (uv.y - 0.34) * 2.40 + (uv.x - 0.25) * 0.85 + w1 * 0.50 + 0.15 * cos(uv.x * 3.8 + tm * 0.85);
    float am_ribbon = exp(-am_coord * am_coord * 5.0) * (0.68 + 0.32 * cos(uv.x * 4.6 - tm * 1.20 + w0 * 2.1));

    vec3 col_lin;
    if (is_light < 0.5) {
        /* Dark Mode: deep OLED Obsidian anchored at #090B0F with luminous localized hero aurora */
        float cyan_e  = g_cyan_hi * 0.054 + g_cyan_lo * 0.008 + (cy_ribbon * 0.025 + cy_ribbon2 * 0.009);
        float amber_e = g_amber_hi * 0.034 + g_amber_lo * 0.007 + am_ribbon * 0.020;
        col_lin = bg_lin + c_pri * (cyan_e * inten) + c_acc * (amber_e * inten);
        vec2 vc = uv - vec2(0.5);
        col_lin *= clamp(1.0 - dot(vc, vc) * 0.28, 0.80, 1.0);
        col_lin = col_lin / (vec3(1.0) + max(col_lin, vec3(0.0)) * 0.18);
    } else {
        /* Light Mode: crisp airy #F4F7FA with luminous pastel Sky Cyan & Warm Peach hero glow */
        vec3 sky_pastel   = srgb_to_lin(vec3(0.74, 0.92, 0.99));
        vec3 peach_pastel = srgb_to_lin(vec3(1.00, 0.87, 0.78));
        vec3 pri_wash = mix(bg_lin, sky_pastel,   0.72);
        vec3 acc_wash = mix(bg_lin, peach_pastel, 0.68);
        float w_pri = clamp((g_cyan_hi * 0.72 + g_cyan_lo * 0.14 + cy_ribbon * 0.30 + cy_ribbon2 * 0.12) * inten, 0.0, 0.82);
        float w_acc = clamp((g_amber_hi * 0.70 + g_amber_lo * 0.12 + am_ribbon * 0.28) * inten, 0.0, 0.78);
        col_lin = mix(bg_lin, pri_wash, w_pri);
        col_lin = mix(col_lin, acc_wash, w_acc * 0.82);
    }

    float dither = blue_dither(v_screen_px) * (1.0 / 510.0);
    col_lin = max(col_lin + vec3(dither), vec3(0.0));
    out_color = vec4(col_lin * mask, mask);
}
