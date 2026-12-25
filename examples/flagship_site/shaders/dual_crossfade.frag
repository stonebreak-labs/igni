#version 450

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

layout(set = 0, binding = 1) uniform sampler2D u_image;
layout(set = 0, binding = 2) uniform sampler2D u_image_b;

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec2 v_local_px;
layout(location = 2) in vec2 v_screen_px;
layout(location = 0) out vec4 out_color;

float rrect_sdf(vec2 p, vec2 hs, vec4 r) {
    vec2 rr = (p.x > 0.0) ? r.yz : r.xw;
    float rad = (p.y > 0.0) ? rr.y : rr.x;
    vec2 q = abs(p) - hs + vec2(rad, rad);
    return min(max(q.x, q.y), 0.0) + length(max(q, vec2(0.0, 0.0))) - rad;
}

void main() {
    vec2 hs = 0.5 * u_rect_px.zw;
    float d_own = rrect_sdf(v_local_px - hs, hs, u_radii);
    float mask = 1.0 - smoothstep(-0.75, 0.75, d_own);
    vec2 chs = 0.5 * (u_clip_rect.zw - u_clip_rect.xy);
    vec2 cc  = 0.5 * (u_clip_rect.xy + u_clip_rect.zw);
    float d_clip = rrect_sdf(v_screen_px - cc, chs, u_clip_radii);
    mask *= 1.0 - smoothstep(-0.75, 0.75, d_clip);

    vec4 a = texture(u_image, v_uv);
    vec4 b = texture(u_image_b, v_uv);
    float mix_t = clamp(u_params[0].x, 0.0, 1.0);
    float sweep = smoothstep(mix_t - 0.18, mix_t + 0.18, 1.0 - v_uv.x);
    float w = clamp(mix(mix_t, sweep, 0.45), 0.0, 1.0);
    vec3 rgb = mix(a.rgb, b.rgb, w);
    float alpha = clamp(u_flags.x, 0.0, 1.0) * mask;
    out_color = vec4(rgb * alpha, alpha);
}
