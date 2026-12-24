#version 450
/* @igni: wasm-from-glsl */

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

float sd_rbox(vec2 p, vec2 b, vec4 r) {
    float rad = (p.x > 0.0) ? ((p.y > 0.0) ? r.z : r.y)
                            : ((p.y > 0.0) ? r.w : r.x);
    rad = min(rad, min(b.x, b.y));
    vec2 q = abs(p) - b + vec2(rad);
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - rad;
}

void main() {
    vec2 clip_c = 0.5 * (u_clip_rect.xy + u_clip_rect.zw);
    vec2 clip_h = max(0.5 * (u_clip_rect.zw - u_clip_rect.xy), vec2(0.0));
    float m_clip = 1.0 - smoothstep(-0.6, 0.6, sd_rbox(v_screen_px - clip_c, clip_h, u_clip_radii));
    vec2 sz = max(u_rect_px.zw, vec2(1.0));
    float m_own = 1.0 - smoothstep(-0.6, 0.6, sd_rbox(v_local_px - 0.5 * sz, 0.5 * sz, u_radii));
    float mask = m_clip * m_own * clamp(u_flags.x, 0.0, 1.0);
    if (mask <= 0.001) discard;

    float speed = max(u_params[0].x, 0.2);
    float freq  = max(u_params[0].y, 1.0);
    float glow  = clamp(u_params[0].z, 0.2, 2.0);
    float t     = u_time_dpi.x * speed;
    float dark  = u_time_dpi.w;

    /* Pointer focus (u_flags.zw in [0..1] when hovered, smooth orbit at rest) */
    vec2 focus = vec2(0.5 + 0.16 * sin(t * 0.7 + 0.6), 0.5 + 0.12 * cos(t * 0.5));
    if (u_flags.z >= 0.0 && u_flags.z <= 1.0 && u_flags.w >= 0.0 && u_flags.w <= 1.0) {
        focus = u_flags.zw;
    }

    vec2 aspect = vec2(sz.x / max(sz.y, 1.0), 1.0);
    vec2 p = (v_uv - focus) * aspect;
    float r = length(p);
    float wave = 0.5 + 0.5 * sin(r * (8.0 * freq) - t * 2.6 + sin(v_uv.x * (3.5 * freq) + t));
    float ribbon = exp(-abs(v_uv.y - 0.5 - 0.16 * sin(v_uv.x * (4.0 * freq) + t * 1.4)) * 11.0);
    float core = exp(-dot(p, p) * 7.5);

    vec3 cyan  = vec3(0.03, 0.62, 0.88);
    vec3 amber = vec3(0.92, 0.38, 0.05);
    vec3 base  = mix(vec3(0.84, 0.88, 0.92), u_theme_bg.rgb * 0.65, dark);
    vec3 field = mix(cyan, amber, clamp(ribbon * 0.85 + 0.25 * wave, 0.0, 1.0));
    float energy = clamp((core * 0.9 + ribbon * 0.65 + wave * 0.22) * glow, 0.0, 1.0);
    vec3 col = mix(base, field, energy * mix(0.65, 0.92, dark));
    float dither = (fract(sin(dot(v_screen_px, vec2(12.9898, 78.233))) * 43758.5453) - 0.5) / 255.0;
    col = max(col + vec3(dither), vec3(0.0));
    out_color = vec4(col * mask, mask);
}
