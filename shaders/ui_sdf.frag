#version 450

/*
 * First-principles pixel-space SDF UI, 1:1 physical-pixel glyph, rounded/rotated
 * artwork, and analytical ColorBloom shader.
 * Outputs premultiplied sRGB RGBA8 for exact IEC sRGB composition over Ignite POPOUT glass.
 * Zero painted specular floors; exact 1px analytical anti-aliasing.
 *
 * kind (v_params.z):
 *   0 = Rounded rectangle + optional analytical border
 *   1 = 1:1 physical-pixel FreeType2/HarfBuzz R8 glyph coverage
 *   2 = Premultiplied RGBA8 UI icon (u_icons)
 *   3 = Rounded/circular/rotated premultiplied RGBA8 artwork (u_artwork) + optional border
 *       (v_params.x = radius_px, v_params.y = border_w, v_params.w = rotation_rad)
 *   4 = Analytical C^2 radial ColorBloom ambient glow clipped to sdRoundBox
 *       (v_uv_rect.xy = primary focal point [0..1], v_uv_rect.zw = radii [0..1],
 *        v_fill = primary color+alpha, v_border = optional secondary lobe color+alpha)
 *   5 = Analytical SDF circular progress ring / arc
 *       (v_params.x = thickness_px, v_params.y = progress [0..1],
 *        v_params.w = start_angle_rad, v_fill = active arc, v_border = track ring)
 *   6 = Analytical SDF oriented capsule / ray with optional soft glow
 *       (v_uv_rect = vec4(ax, ay, bx, by) in local px, v_params.x = radius_px,
 *        v_params.y = glow_px, v_fill = core color+alpha)
 *   7 = Blurred PreserveAspectCrop album art backdrop clipped to sdRoundBox
 *       (v_uv_rect = artwork tile UV rect, v_params.x = radius_px,
 *        v_params.y = blur_lod [2.5..4.0], v_params.w = saturation_boost,
 *        v_fill.a = backdrop opacity, v_border = legibility scrim rgb + top/bot strength)
 */

layout(set = 0, binding = 1) uniform sampler2D u_atlas;
layout(set = 0, binding = 2) uniform sampler2D u_icons;
layout(set = 0, binding = 3) uniform sampler2D u_artwork;

layout(location = 0) in vec2 v_local;
layout(location = 1) in vec2 v_size;
layout(location = 2) in vec2 v_uv;
layout(location = 3) in vec4 v_fill;
layout(location = 4) in vec4 v_border;
layout(location = 5) in vec4 v_clip;
layout(location = 6) in vec4 v_params;
layout(location = 7) in vec2 v_frag_px;
layout(location = 8) flat in vec4 v_uv_rect;

layout(location = 0) out vec4 o_color;

float sdRoundBox(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + vec2(r);
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

/* 2D Laplacian high-pass blue-noise dither (~0.45 LSB) to eliminate 8-bit gradient banding */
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
    if (v_frag_px.x < v_clip.x || v_frag_px.y < v_clip.y ||
        v_frag_px.x > v_clip.z || v_frag_px.y > v_clip.w) {
        discard;
    }

    int kind = int(v_params.z + 0.5);

    if (kind == 1) {
        /* 1:1 physical-pixel FreeType2/HarfBuzz R8 glyph coverage */
        float cov = texture(u_atlas, v_uv).r;
        float a = cov * v_fill.a;
        if (a <= 0.002) discard;
        o_color = vec4(v_fill.rgb * a, a);
        return;
    }

    if (kind == 2) {
        /* Premultiplied RGBA8 UI icon (exact bilinear filtering without dark edge halos) */
        vec4 tex = texture(u_icons, v_uv);
        float a = tex.a * v_fill.a;
        if (a <= 0.002) discard;
        o_color = vec4(tex.rgb * v_fill.rgb * v_fill.a, a);
        return;
    }

    vec2 half_sz = v_size * 0.5;
    vec2 p = v_local - half_sz;
    float r = clamp(v_params.x, 0.0, min(half_sz.x, half_sz.y));
    float bw = v_params.y;

    if (kind == 5) {
        /* Analytical SDF circular progress ring (exact 1px AA + rounded arc end-caps) */
        float thick = max(v_params.x, 1.0);
        float half_t = thick * 0.5;
        float ring_r = min(half_sz.x, half_sz.y) - half_t - 0.5;
        float dist_ring = abs(length(p) - ring_r) - half_t;
        float track_cov = clamp(0.5 - dist_ring, 0.0, 1.0);

        float prog = clamp(v_params.y, 0.0, 1.0);
        float arc_cov = 0.0;
        if (prog > 0.001) {
            if (prog >= 0.999) {
                arc_cov = track_cov;
            } else {
                const float TWO_PI = 6.28318530718;
                float ang = atan(p.y, p.x) - v_params.w;
                ang = mod(ang, TWO_PI);
                float sweep = prog * TWO_PI;
                if (ang <= sweep) {
                    arc_cov = track_cov;
                }
                /* Analytical rounded end-caps at start (0) and end (sweep) */
                vec2 cap0 = vec2(cos(v_params.w), sin(v_params.w)) * ring_r;
                vec2 cap1 = vec2(cos(v_params.w + sweep), sin(v_params.w + sweep)) * ring_r;
                float c0 = clamp(0.5 - (length(p - cap0) - half_t), 0.0, 1.0);
                float c1 = clamp(0.5 - (length(p - cap1) - half_t), 0.0, 1.0);
                arc_cov = max(arc_cov, max(c0, c1));
            }
        }

        float tr_a = v_border.a * track_cov;
        vec3 tr_pm = v_border.rgb * tr_a;
        float ar_a = v_fill.a * arc_cov;
        vec3 ar_pm = v_fill.rgb * ar_a;
        vec3 out_pm = ar_pm + tr_pm * (1.0 - ar_a);
        float out_a = ar_a + tr_a * (1.0 - ar_a);
        if (out_a <= 0.002) discard;
        o_color = vec4(out_pm, out_a);
        return;
    }

    if (kind == 6) {
        /* Analytical SDF oriented capsule / ray with optional soft exponential glow.
         * v_params.w > 0.5 enables continuous left-to-right polyline mode using an exact
         * half-open horizontal partition [ax, bx) so translucent ribbons have zero overlap/gaps. */
        vec2 pa = v_local - v_uv_rect.xy;
        vec2 ba = v_uv_rect.zw - v_uv_rect.xy;
        if (v_params.w > 0.5 && ba.x > 0.25) {
            if (pa.x < 0.0 || pa.x >= ba.x) discard;
        }
        float denom = max(dot(ba, ba), 1e-5);
        float h = clamp(dot(pa, ba) / denom, 0.0, 1.0);
        float dist = length(pa - ba * h) - max(v_params.x, 0.5);
        float glow = max(v_params.y, 0.0);
        if (dist > glow + 1.5) discard;
        float core_cov = clamp(0.5 - dist, 0.0, 1.0);
        float glow_cov = (glow > 0.25) ? exp(-max(dist, 0.0) / max(glow * 0.42, 0.5)) * 0.36 : 0.0;
        float cov = clamp(max(core_cov, glow_cov), 0.0, 1.0);
        float a = v_fill.a * cov;
        if (a <= 0.002) discard;
        o_color = vec4(v_fill.rgb * a, a);
        return;
    }

    float d = sdRoundBox(p, half_sz, r);
    float outer_cov = clamp(0.5 - d, 0.0, 1.0);
    if (outer_cov <= 0.002) discard;

    if (kind == 3) {
        /* Rounded / circular / rotated premultiplied RGBA8 album artwork
         * Uses exact analytical Jacobian + hardware trilinear mipmaps + 4x RGSS
         * so small rotating CDs stay silky-smooth with zero minification shimmer. */
        vec2 inv_sz = 1.0 / max(v_size, vec2(1.0));
        vec2 uv_span = v_uv_rect.zw - v_uv_rect.xy;
        float angle = v_params.w;
        float ca = cos(-angle);
        float sa = sin(-angle);

        /* Analytical screen-space UV derivatives (rotation-invariant mip selection) */
        vec2 dUVdx = vec2(ca * inv_sz.x,  sa * inv_sz.x) * uv_span;
        vec2 dUVdy = vec2(-sa * inv_sz.y, ca * inv_sz.y) * uv_span;

        /* 4x Rotated Grid Super-Sampling (RGSS) */
        const vec2 k_rgss[4] = vec2[4](
            vec2(-0.375, -0.125),
            vec2( 0.125, -0.375),
            vec2( 0.375,  0.125),
            vec2(-0.125,  0.375)
        );
        vec4 tex = vec4(0.0);
        for (int s = 0; s < 4; s++) {
            vec2 sp = (p + k_rgss[s]) * inv_sz;
            vec2 rp = (abs(angle) > 0.0001)
                ? vec2(sp.x * ca - sp.y * sa, sp.x * sa + sp.y * ca)
                : sp;
            vec2 luv = clamp(rp + vec2(0.5), vec2(0.0), vec2(1.0));
            vec2 suv = mix(v_uv_rect.xy, v_uv_rect.zw, luv);
            tex += textureGrad(u_artwork, suv, dUVdx, dUVdy);
        }
        tex *= 0.25;

        float base_a = tex.a * v_fill.a * outer_cov;
        vec3 base_pm = tex.rgb * v_fill.rgb * (v_fill.a * outer_cov);

        if (bw > 0.01 && v_border.a > 0.002) {
            float inner_cov = clamp(0.5 - (d + bw), 0.0, 1.0);
            float stroke_w = clamp(outer_cov - inner_cov, 0.0, 1.0);
            float bdr_a = v_border.a * stroke_w;
            vec3 bdr_pm = v_border.rgb * bdr_a;
            vec3 out_pm = bdr_pm + base_pm * (1.0 - bdr_a);
            float out_a = bdr_a + base_a * (1.0 - bdr_a);
            if (out_a <= 0.002) discard;
            o_color = vec4(out_pm, out_a);
            return;
        }
        if (base_a <= 0.002) discard;
        o_color = vec4(base_pm, base_a);
        return;
    }

    if (kind == 7) {
        /* Blurred PreserveAspectCrop album art backdrop (matches Swampbox ColorBloomBackdrop.qml) */
        vec2 uv_n = v_local / max(v_size, vec2(1.0));
        /* PreserveAspectCrop for 1:1 square artwork inside arbitrary card aspect ratio */
        float aspect = v_size.x / max(v_size.y, 1.0);
        vec2 crop_uv = uv_n;
        if (aspect < 1.0) {
            crop_uv.x = (uv_n.x - 0.5) * aspect + 0.5;
        } else {
            crop_uv.y = (uv_n.y - 0.5) / aspect + 0.5;
        }

        /* True 5x5 Nyquist-safe isotropic Gaussian blur on pre-filtered mip (zero 8-tap ghosting/ringing,
         * matching Qt MultiEffect { blur: 0.85, blurMax: 48 } in Swampbox ColorBloomBackdrop.qml). */
        vec2 uv_span = v_uv_rect.zw - v_uv_rect.xy;
        float lod = clamp(v_params.y, 1.5, 4.0);
        vec2 texel_uv = uv_span * (exp2(lod) / 256.0);
        vec2 pad_uv = max(texel_uv * 0.6, uv_span * 0.015);
        vec2 lo = v_uv_rect.xy + pad_uv;
        vec2 hi = v_uv_rect.zw - pad_uv;
        vec2 center_uv = clamp(mix(v_uv_rect.xy, v_uv_rect.zw, crop_uv), lo, hi);

        const float k_w[5] = float[5](0.1065, 0.2442, 0.2986, 0.2442, 0.1065);
        vec3 rgb = vec3(0.0);
        for (int iy = -2; iy <= 2; iy++) {
            float wy = k_w[iy + 2];
            for (int ix = -2; ix <= 2; ix++) {
                float w = wy * k_w[ix + 2];
                vec2 suv = clamp(center_uv + vec2(float(ix), float(iy)) * texel_uv, lo, hi);
                rgb += textureLod(u_artwork, suv, lod).rgb * w;
            }
        }

        /* Gentle saturation boost (+28%, matching ColorBloomBackdrop.qml saturation: 0.28) */
        float luma = dot(rgb, vec3(0.2126, 0.7152, 0.0722));
        float sat_boost = 1.0 + v_params.w;
        rgb = clamp(mix(vec3(luma), rgb, sat_boost), 0.0, 1.0);

        /* Exact 3-stop top-to-bottom legibility scrim composited OVER blurred art
         * (matching ColorBloomBackdrop.qml: 0.10 -> 0.22 -> 0.36 dark / 0.22 -> 0.34 -> 0.48 light). */
        float y_n = clamp(uv_n.y, 0.0, 1.0);
        float s_top = v_border.a * 0.28;
        float s_mid = v_border.a * 0.62;
        float s_bot = v_border.a;
        float scrim_a = (y_n < 0.55)
            ? mix(s_top, s_mid, y_n / 0.55)
            : mix(s_mid, s_bot, (y_n - 0.55) / 0.45);

        float art_a = clamp(v_fill.a, 0.0, 1.0);
        vec3 art_pm = rgb * art_a;
        vec3 out_pm = v_border.rgb * scrim_a + art_pm * (1.0 - scrim_a);
        float out_a = clamp(scrim_a + art_a * (1.0 - scrim_a), 0.0, 1.0);

        out_pm *= outer_cov;
        out_a  *= outer_cov;
        if (out_a <= 0.002) discard;
        float dith = blueNoiseDither(v_frag_px);
        o_color = vec4(clamp(out_pm + vec3(dith) * out_a, 0.0, 1.0), out_a);
        return;
    }

    if (kind == 4) {
        /* Analytical C^infinity radial ColorBloom ambient glow clipped cleanly to card SDF */
        vec2 uv_n = v_local / max(v_size, vec2(1.0));
        vec2 f0 = v_uv_rect.xy;
        vec2 rad0 = max(v_uv_rect.zw, vec2(0.08));
        vec2 rel0 = (uv_n - f0) / rad0;
        float g0 = exp(-1.85 * dot(rel0, rel0));
        float a0 = clamp(g0 * v_fill.a, 0.0, 1.0);
        vec3 pm = v_fill.rgb * a0;
        float total_a = a0;

        if (v_border.a > 0.002) {
            vec2 f1 = vec2(1.0 - f0.x * 0.85, min(0.90, f0.y + 0.48));
            vec2 rel1 = (uv_n - f1) / (rad0 * 1.15);
            float g1 = exp(-1.95 * dot(rel1, rel1));
            float a1 = clamp(g1 * v_border.a, 0.0, 1.0);
            pm = pm + v_border.rgb * a1 * (1.0 - total_a);
            total_a = total_a + a1 * (1.0 - total_a);
        }

        total_a *= outer_cov;
        pm *= outer_cov;
        if (total_a <= 0.002) discard;
        float dith = blueNoiseDither(v_frag_px);
        o_color = vec4(clamp(pm + vec3(dith) * total_a, 0.0, 1.0), clamp(total_a, 0.0, 1.0));
        return;
    }

    vec4 col = v_fill;
    if (bw > 0.01 && v_border.a > 0.002) {
        float inner_cov = clamp(0.5 - (d + bw), 0.0, 1.0);
        float stroke_w = clamp(outer_cov - inner_cov, 0.0, 1.0);

        vec3 bdr_pm  = v_border.rgb * (v_border.a * stroke_w);
        float bdr_a  = v_border.a * stroke_w;
        vec3 base_pm = v_fill.rgb * (v_fill.a * outer_cov);
        float base_a = v_fill.a * outer_cov;
        vec3 out_pm  = bdr_pm + base_pm * (1.0 - bdr_a);
        float out_a  = bdr_a + base_a * (1.0 - bdr_a);
        if (out_a <= 0.002) discard;
        o_color = vec4(out_pm, out_a);
        return;
    }

    float a = col.a * outer_cov;
    if (a <= 0.002) discard;
    o_color = vec4(col.rgb * a, a);
}
