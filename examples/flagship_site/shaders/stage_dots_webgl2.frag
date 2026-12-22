#version 300 es
precision highp float;

/*
 * Ignite UI — Architectural Dot-Grid Stage Backdrop (WebGL2 GLSL ES 3.00)
 * Mathematically identical to stage_dots.frag (Vulkan SPIR-V) and stage_dots.wgsl (WebGPU).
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

float sd_rbox(vec2 p, vec2 b, vec4 r) {
    float rad = (p.x > 0.0) ? ((p.y > 0.0) ? r.z : r.y)
                            : ((p.y > 0.0) ? r.w : r.x);
    rad = min(rad, min(b.x, b.y));
    vec2 q = abs(p) - b + vec2(rad);
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - rad;
}

void main() {
    vec4 u_rect_px    = u_ubo[0];
    vec4 u_clip_rect  = u_ubo[1];
    vec4 u_clip_radii = u_ubo[2];
    vec4 u_radii      = u_ubo[3];
    vec4 u_time_dpi   = u_ubo[4];
    vec4 u_flags      = u_ubo[5];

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
    if (u_linear_rt != 0) {
        out_color = vec4(dot_lin * a, a);
    } else {
        out_color = vec4(lin_to_srgb(dot_lin) * a, a);
    }
}
