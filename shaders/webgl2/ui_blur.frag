#version 300 es
precision highp float;
precision highp int;

uniform sampler2D u_src;
uniform vec2      u_texel_size;
uniform vec2      u_uv_max;
uniform float     u_offset;
uniform int       u_mode;      /* 0=downsample, 1=upsample, 2=present, 3=drs_upsample */
uniform int       u_linear_rt; /* 1=apply linear->sRGB OETF, 0=pass-through + dither */

in  vec2 v_uv;
out vec4 o_color;

vec3 linToSrgb(vec3 c) {
    vec3 cl = clamp(c, vec3(0.0), vec3(1.0));
    vec3 lo = cl * 12.92;
    vec3 hi = 1.055 * pow(max(cl, vec3(0.0)), vec3(1.0 / 2.4)) - 0.055;
    return mix(hi, lo, lessThanEqual(cl, vec3(0.0031308)));
}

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
    return (c - 0.25 * (n + s + e + w)) * (0.45 / 255.0);
}

void main() {
    vec2 uv_hi = max(u_uv_max, vec2(1e-4));
    vec2 uv = v_uv * uv_hi;
    vec2 uv_lo = min(u_texel_size * 0.5, uv_hi * 0.5);
    vec2 uv_cl_hi = max(uv_lo, uv_hi - u_texel_size * 0.5);
    vec2 hp = u_texel_size * u_offset;
    if (u_mode == 0) {
        vec4 sum = texture(u_src, clamp(uv, uv_lo, uv_cl_hi)) * 4.0;
        sum += texture(u_src, clamp(uv + vec2(-hp.x, -hp.y), uv_lo, uv_cl_hi));
        sum += texture(u_src, clamp(uv + vec2( hp.x, -hp.y), uv_lo, uv_cl_hi));
        sum += texture(u_src, clamp(uv + vec2(-hp.x,  hp.y), uv_lo, uv_cl_hi));
        sum += texture(u_src, clamp(uv + vec2( hp.x,  hp.y), uv_lo, uv_cl_hi));
        o_color = sum * 0.125;
        return;
    }

    if (u_mode == 1) {
        vec4 sum = vec4(0.0);
        sum += texture(u_src, clamp(uv + vec2(-hp.x * 2.0, 0.0), uv_lo, uv_cl_hi));
        sum += texture(u_src, clamp(uv + vec2( hp.x * 2.0, 0.0), uv_lo, uv_cl_hi));
        sum += texture(u_src, clamp(uv + vec2(0.0, -hp.y * 2.0), uv_lo, uv_cl_hi));
        sum += texture(u_src, clamp(uv + vec2(0.0,  hp.y * 2.0), uv_lo, uv_cl_hi));
        sum += texture(u_src, clamp(uv + vec2(-hp.x, -hp.y), uv_lo, uv_cl_hi)) * 2.0;
        sum += texture(u_src, clamp(uv + vec2( hp.x, -hp.y), uv_lo, uv_cl_hi)) * 2.0;
        sum += texture(u_src, clamp(uv + vec2(-hp.x,  hp.y), uv_lo, uv_cl_hi)) * 2.0;
        sum += texture(u_src, clamp(uv + vec2( hp.x,  hp.y), uv_lo, uv_cl_hi)) * 2.0;
        o_color = sum / 12.0;
        return;
    }

    if (u_mode == 3) {
        o_color = texture(u_src, clamp(uv, uv_lo, uv_cl_hi));
        return;
    }

    vec4 src = texture(u_src, clamp(uv, uv_lo, uv_cl_hi));
    float a = clamp(src.a, 0.0, 1.0);
    if (a <= 1e-5) { o_color = vec4(0.0); return; }
    vec3 straight = src.rgb / a;
    vec3 srgb = (u_linear_rt != 0) ? linToSrgb(straight) : straight;
    float dither = blueNoiseDither(gl_FragCoord.xy);
    srgb = clamp(srgb + vec3(dither), vec3(0.0), vec3(1.0));
    o_color = vec4(srgb * a, a);
}
