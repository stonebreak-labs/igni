#version 450

/*
 * Igni — Architectural Dot-Grid Stage Backdrop (Vulkan GLSL 450, RGBA16F Linear Light)
 *
 * Lightweight, 0%-idle-CPU (animate = false) analytical SDF dot-grid overlay for the
 * Home Playground Live Preview stage:
 *   - 20.0 logical px cell pitch, 1.05 logical px dot radius, 0.65 physical px AA
 *   - Smooth 14.0 logical px edge fade so no half-clipped dots sit on dividers/borders
 *   - Theme-aware premultiplied linear-light output (works over all 4 SURFACE_BASE presets)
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

    float dpi = max(u_time_dpi.z, 1.0);
    float pitch = 20.0 * dpi;
    float radius = 1.05 * dpi;
    float aa = 0.65;

    vec2 cell = v_local_px - pitch * floor(v_local_px / pitch) - vec2(0.5 * pitch);
    float cov = 1.0 - smoothstep(radius - aa, radius + aa, length(cell));
    if (cov <= 0.001) discard;

    float edge_fade = smoothstep(0.0, 14.0 * dpi, max(-d_own, 0.0));
    bool is_dark = (u_time_dpi.w > 0.5);
    float a = mask * cov * edge_fade * (is_dark ? 0.14 : 0.13);
    if (a <= 0.0005) discard;

    vec3 dot_lin = is_dark ? srgb_to_lin(vec3(0.76, 0.84, 0.94))
                           : srgb_to_lin(vec3(0.08, 0.12, 0.20));
    out_color = vec4(dot_lin * a, a);
}
