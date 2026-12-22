#version 450

/*
 * Ignite UI v1.0 — Dual Kawase Blur & Single Linear->sRGB OETF Present Pass
 * mode:
 *   0 = Dual Kawase 5-tap Downsample (full -> half -> quarter in linear RGBA16F)
 *   1 = Dual Kawase 8-tap Tent Upsample (quarter -> half in linear RGBA16F)
 *   2 = Final Present: Linear RGBA16F -> exact IEC 61966-2-1 sRGB + 2D Laplacian Blue-Noise Dither
 *   3 = DRS Linear-Light Bilinear Upsample (pc.texel_size = valid UV sub-rect scale)
 */

layout(set = 0, binding = 0) uniform sampler2D u_src;

layout(push_constant) uniform BlurPC {
    vec2  texel_size; /* 1.0 / src_size */
    float offset;     /* Kawase sample radius multiplier */
    int   mode;       /* 0=downsample, 1=upsample, 2=present */
} pc;

layout(location = 0) in  vec2 v_uv;
layout(location = 0) out vec4 o_color;

vec3 linToSrgb(vec3 c) {
    vec3 cl = clamp(c, vec3(0.0), vec3(1.0));
    vec3 lo = cl * 12.92;
    vec3 hi = 1.055 * pow(max(cl, vec3(0.0)), vec3(1.0 / 2.4)) - 0.055;
    return mix(hi, lo, lessThanEqual(cl, vec3(0.0031308)));
}

/* 2D Laplacian high-pass blue-noise dither (~0.45 LSB) to eliminate 8-bit banding */
float hash21(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float blueNoiseDither(vec2 px) {
    vec2 ip = floor(px);
    float c = hash21(ip);
    float n = hash21(ip + vec2( 0.0,  1.0));
    float s = hash21(ip + vec2( 0.0, -1.0));
    float e = hash21(ip + vec2( 1.0,  0.0));
    float w = hash21(ip + vec2(-1.0,  0.0));
    float hp = c - 0.25 * (n + s + e + w);
    return hp * (0.45 / 255.0);
}

void main() {
    if (pc.mode == 0) {
        /* 5-tap Dual Kawase Downsample */
        vec2 hp = pc.texel_size * pc.offset;
        vec4 sum = texture(u_src, v_uv) * 4.0;
        sum += texture(u_src, clamp(v_uv + vec2(-hp.x, -hp.y), vec2(0.0), vec2(1.0)));
        sum += texture(u_src, clamp(v_uv + vec2( hp.x, -hp.y), vec2(0.0), vec2(1.0)));
        sum += texture(u_src, clamp(v_uv + vec2(-hp.x,  hp.y), vec2(0.0), vec2(1.0)));
        sum += texture(u_src, clamp(v_uv + vec2( hp.x,  hp.y), vec2(0.0), vec2(1.0)));
        o_color = sum * 0.125;
        return;
    }

    if (pc.mode == 1) {
        /* 8-tap Dual Kawase Tent Upsample */
        vec2 hp = pc.texel_size * pc.offset;
        vec4 sum = vec4(0.0);
        sum += texture(u_src, clamp(v_uv + vec2(-hp.x * 2.0, 0.0), vec2(0.0), vec2(1.0)));
        sum += texture(u_src, clamp(v_uv + vec2( hp.x * 2.0, 0.0), vec2(0.0), vec2(1.0)));
        sum += texture(u_src, clamp(v_uv + vec2(0.0, -hp.y * 2.0), vec2(0.0), vec2(1.0)));
        sum += texture(u_src, clamp(v_uv + vec2(0.0,  hp.y * 2.0), vec2(0.0), vec2(1.0)));
        sum += texture(u_src, clamp(v_uv + vec2(-hp.x, -hp.y), vec2(0.0), vec2(1.0))) * 2.0;
        sum += texture(u_src, clamp(v_uv + vec2( hp.x, -hp.y), vec2(0.0), vec2(1.0))) * 2.0;
        sum += texture(u_src, clamp(v_uv + vec2(-hp.x,  hp.y), vec2(0.0), vec2(1.0))) * 2.0;
        sum += texture(u_src, clamp(v_uv + vec2( hp.x,  hp.y), vec2(0.0), vec2(1.0))) * 2.0;
        o_color = sum / 12.0;
        return;
    }

    if (pc.mode == 3) {
        /* DRS Linear-Light Bilinear Upsample from top-left [0..pc.texel_size] sub-rect */
        vec2 half_px = 0.5 / max(vec2(textureSize(u_src, 0)), vec2(1.0));
        vec2 uv_max  = max(half_px, pc.texel_size - half_px);
        vec2 uv      = clamp(v_uv * pc.texel_size, half_px, uv_max);
        o_color = texture(u_src, uv);
        return;
    }

    /* Mode 2: Final Present — Linear RGBA16F -> exact sRGB + 2D Laplacian Blue-Noise Dither */
    vec4 lin = texture(u_src, v_uv);
    float a = clamp(lin.a, 0.0, 1.0);
    if (a <= 1e-5) {
        o_color = vec4(0.0);
        return;
    }
    vec3 straight_lin = lin.rgb / a;
    vec3 srgb = linToSrgb(straight_lin);
    float dither = blueNoiseDither(gl_FragCoord.xy);
    srgb = clamp(srgb + vec3(dither), vec3(0.0), vec3(1.0));
    o_color = vec4(srgb * a, a);
}
