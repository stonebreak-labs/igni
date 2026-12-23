#version 450

/*
 * Igni — Full-Bleed Fourth-Wall Celestial Scale & `node_modules` Black Hole Shader
 * (Vulkan GLSL 450, RGBA16F Linear Light)
 *
 * Designed for a genuine surprise transition on `#/benchmarks`:
 *   Beat 1..2 (t = 0.00..0.55): 100% seamless Stonebreak page (`u_theme_bg` Obsidian / Alabaster)
 *                               with whisper-subtle 1px architectural drafting grid. Zero stars,
 *                               zero neon, zero hint of a shader.
 *   Beat 3    (t = 0.55..0.78): Uncanny subtle gravitational sag — straight 1px architectural
 *                               grid lines dip & curve inward around Electron's mass, with a
 *                               quiet recessed depression shadow on the page surface.
 *   Beat 4    (t = 0.78..1.00): The normal page surface tears open into a Gargantua-class
 *                               Planckian-locus Schwarzschild Black Hole: pitch-black event
 *                               horizon, razor-sharp photon ring, asymmetric upper/lower lensed
 *                               arches, silky 4-octave Keplerian FBM foreground accretion disk
 *                               (molten Stonebreak amber receding -> white-gold core -> electric
 *                               glacial cyan approaching, zero magenta crossover), and warped
 *                               architectural grid lines + outer page frame bending deeply inward!
 *
 * Aspect-ratio aware from 310x620 tall mobile tiles to 1920px+ ultrawide displays:
 *   Coordinates normalize by min(u_rect_px.z, u_rect_px.w) and diagonal disk tilt increases
 *   smoothly on portrait viewports so the accretion disk never clips horizontally.
 *
 * UBO parameters:
 *   u_params[0] = (progress_t, swirl_time, dark_mode, reduced_motion)
 *   u_params[1] = (bh_uv_x, bh_uv_y, elec_uv_x, elec_uv_y)
 *   u_params[2] = (accent_r, accent_g, accent_b, amber_r)
 *   u_params[3] = (amber_g, amber_b, 0.0, 0.0)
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

vec3 agx_tonemap(vec3 col) {
    col = max(col, vec3(0.0));
    const mat3 inset = mat3(
        0.842479, 0.042328, 0.042376,
        0.078434, 0.878469, 0.078434,
        0.079224, 0.079166, 0.879143
    );
    const mat3 outset = mat3(
        1.196879, -0.052897, -0.052972,
       -0.098021,  1.151903, -0.098043,
       -0.099030, -0.098961,  1.151074
    );
    vec3 v = inset * col;
    vec3 a = v * (v * 2.51 + 0.03);
    vec3 b = v * (v * 2.43 + 0.59) + 0.14;
    vec3 mapped = clamp(a / max(b, vec3(1e-5)), 0.0, 1.0);
    return clamp(outset * mapped, 0.0, 1.0);
}

/* Continuous Planckian-locus plasma: molten amber -> white-gold -> electric glacial cyan (zero pink!) */
vec3 relativistic_plasma(float heat, float cyan_shift) {
    float h = clamp(heat, 0.0, 1.4);
    vec3 c_ember  = vec3(0.28, 0.012, 0.001);
    vec3 c_red    = vec3(1.35, 0.14,  0.006);
    vec3 c_amber  = vec3(3.40, 0.92,  0.055);
    vec3 c_gold   = vec3(6.00, 3.10,  0.65);
    vec3 c_white  = vec3(8.40, 7.60,  6.40);

    vec3 warm;
    if (h < 0.28) {
        warm = mix(c_ember, c_red, smoothstep(0.0, 0.28, h));
    } else if (h < 0.56) {
        warm = mix(c_red, c_amber, smoothstep(0.28, 0.56, h));
    } else if (h < 0.86) {
        warm = mix(c_amber, c_gold, smoothstep(0.56, 0.86, h));
    } else {
        warm = mix(c_gold, c_white, smoothstep(0.86, 1.32, h));
    }

    vec3 c_cdeep  = vec3(0.01, 0.12, 0.34);
    vec3 c_cyan   = vec3(0.10, 1.35, 3.40);
    vec3 c_ice    = vec3(0.72, 3.60, 6.20);
    vec3 c_bwhite = vec3(5.80, 7.80, 9.40);

    vec3 cool;
    if (h < 0.35) {
        cool = mix(c_cdeep, c_cyan, smoothstep(0.0, 0.35, h));
    } else if (h < 0.78) {
        cool = mix(c_cyan, c_ice, smoothstep(0.35, 0.78, h));
    } else {
        cool = mix(c_ice, c_bwhite, smoothstep(0.78, 1.30, h));
    }

    float cs = smoothstep(0.0, 1.0, cyan_shift);
    vec3 mid_bridge = mix(warm, c_gold * 0.92 + c_ice * 0.22, smoothstep(0.0, 0.55, cs));
    return mix(mid_bridge, cool, smoothstep(0.32, 0.95, cs)) * smoothstep(0.02, 0.14, h);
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

vec2 hash22(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.xx + p3.yz) * p3.zy);
}

float blue_dither(vec2 p) {
    float c = hash12(p);
    float n = 0.25 * (hash12(p + vec2(1.0, 0.0)) + hash12(p - vec2(1.0, 0.0)) +
                      hash12(p + vec2(0.0, 1.0)) + hash12(p - vec2(0.0, 1.0)));
    return clamp((c - n) * 1.15, -0.5, 0.5);
}

float gnoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);

    vec2 g00 = hash22(i + vec2(0.0, 0.0)) * 2.0 - 1.0;
    vec2 g10 = hash22(i + vec2(1.0, 0.0)) * 2.0 - 1.0;
    vec2 g01 = hash22(i + vec2(0.0, 1.0)) * 2.0 - 1.0;
    vec2 g11 = hash22(i + vec2(1.0, 1.0)) * 2.0 - 1.0;

    float n00 = dot(g00, f - vec2(0.0, 0.0));
    float n10 = dot(g10, f - vec2(1.0, 0.0));
    float n01 = dot(g01, f - vec2(0.0, 1.0));
    float n11 = dot(g11, f - vec2(1.0, 1.0));

    return clamp(mix(mix(n00, n10, u.x), mix(n01, n11, u.x), u.y) * 0.65 + 0.5, 0.0, 1.0);
}

float plasma_fbm2(vec2 p) {
    mat2 m = mat2(0.80, -0.60, 0.60, 0.80);
    float v = 0.64 * gnoise(p);
    p = m * p * 2.04 + vec2(1.7, 3.1);
    v += 0.36 * gnoise(p);
    return v;
}

float plasma_fbm3(vec2 p) {
    mat2 m = mat2(0.80, -0.60, 0.60, 0.80);
    float v = 0.56 * gnoise(p);
    p = m * p * 2.04 + vec2(1.7, 3.1);
    v += 0.29 * gnoise(p);
    p = m * p * 2.04 + vec2(1.7, 3.1);
    v += 0.15 * gnoise(p);
    return v;
}

float disk_plasma_filaments(float ang, float rd_n, float swirl_tm, bool fast_arch) {
    float log_r = log(max(rd_n, 0.25));
    float ph1 = ang + 5.6 * log_r - swirl_tm * 0.60;
    vec2 cs1  = vec2(cos(ph1), sin(ph1));
    vec2 uv1  = cs1 * (1.25 + 0.45 * rd_n) + vec2(log_r * 2.4, -swirl_tm * 0.14);
    float n1  = fast_arch ? plasma_fbm2(uv1) : plasma_fbm3(uv1);
    float n2;
    if (fast_arch) {
        n2 = gnoise(uv1 * 2.1 + vec2(n1 * 1.4, -swirl_tm * 0.18));
    } else {
        float ph2 = ang * 2.0 + 9.2 * log_r - swirl_tm * 0.92;
        vec2 uv2  = vec2(cos(ph2), sin(ph2)) * (1.95 + 0.35 * rd_n) + vec2(-log_r * 3.1, swirl_tm * 0.18);
        n2 = gnoise(uv2 * 1.65 + vec2(n1 * 1.8));
    }
    float ridge = 1.0 - abs(n1 * 2.0 - 1.0);
    float wisp  = smoothstep(0.18, 0.88, ridge * 0.65 + n2 * 0.48);
    return clamp(0.28 + 1.10 * wisp * (0.65 + 0.35 * n1), 0.0, 1.58);
}

float aa_grid_fw(vec2 coord, vec2 fw, float spacing, float line_w_px) {
    vec2 g = abs(fract(coord / spacing - 0.5) - 0.5) * spacing;
    vec2 d = g / fw;
    float lx = 1.0 - smoothstep(line_w_px * 0.5 - 0.35, line_w_px * 0.5 + 0.55, d.x);
    float ly = 1.0 - smoothstep(line_w_px * 0.5 - 0.35, line_w_px * 0.5 + 0.55, d.y);
    return max(lx, ly);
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

    float t        = clamp(u_params[0].x, 0.0, 1.0);
    float swirl_tm = u_params[0].y;
    float is_dark  = (u_params[0].z > 0.5 || (u_params[0].z < -0.5 && u_time_dpi.w > 0.5)) ? 1.0 : 0.0;
    vec2  bh_uv    = (u_params[1].x > 0.01) ? u_params[1].xy : vec2(0.56, 0.49);
    vec2  elec_uv  = (u_params[1].z > 0.01) ? u_params[1].zw : vec2(0.54, 0.70);

    vec2 uv = clamp(v_uv, vec2(0.0), vec2(1.0));
    float aspect  = max(sz.x / sz.y, 0.25);
    float min_dim = max(min(sz.x, sz.y), 1.0);
    float px      = 1.0 / min_dim;
    vec2  dim_n   = sz / min_dim;

    /* Aspect-ratio-invariant coordinates normalized by min(width, height) */
    vec2 p      = (uv - vec2(0.5)) * dim_n;
    vec2 bh_p   = (bh_uv   - vec2(0.5)) * dim_n;
    vec2 elec_p = (elec_uv - vec2(0.5)) * dim_n;

    float sag_k = smoothstep(0.57, 0.77, t) * (1.0 - smoothstep(0.79, 0.90, t));
    float bh_k  = smoothstep(0.77, 0.96, t);

    vec2  grav_c = mix(elec_p, bh_p, smoothstep(0.75, 0.88, t));
    vec2  d_g    = p - grav_c;
    float r_g    = max(length(d_g), 1e-4);
    vec2  rad_g  = d_g / r_g;
    vec2  tan_g  = vec2(-rad_g.y, rad_g.x);

    /* Event horizon radius sized cleanly from min(width, height) so mobile & ultrawide both frame perfectly */
    float bh_scale = mix(0.145, 0.165, smoothstep(0.65, 1.25, aspect));
    float r_core   = bh_scale * smoothstep(0.78, 0.97, t);
    float r_rs     = max(r_core, 0.001);

    /* Unconditional derivative prep (strict WebGPU WGSL uniformity!) */
    float sag_pull = sag_k * 0.022 / (r_g * r_g + 0.068);
    float bh_pull  = bh_k  * 0.064 / (r_g * r_g + 0.024);
    float drag     = bh_k  * 0.28 * exp(-r_g / 0.34);

    vec2 p_grid  = p + rad_g * (sag_pull + bh_pull) + tan_g * (drag * 0.12);
    vec2 fw_grid = max(fwidth(p_grid), vec2(px));

    /* Fast path for Beats 1..2 (Igni & Native): skip ALL lensing, frame SDF, AgX, dither & Black Hole ALU! */
    float edge_px   = max(u_params[3].w, 48.0) * max(u_time_dpi.z, 1.0);
    float edge_fade = smoothstep(0.0, edge_px, v_local_px.y)
                    * smoothstep(0.0, edge_px, sz.y - v_local_px.y);
    float sp_grid   = mix(0.14, 0.095, smoothstep(0.55, 1.15, aspect));
    float g_line    = aa_grid_fw(p_grid, fw_grid, sp_grid, 1.0);
    vec2  cell_f    = abs(fract(p_grid / sp_grid - 0.5) - 0.5) * sp_grid;
    float cross_h   = (1.0 - smoothstep(0.0, fw_grid.y * 1.15, cell_f.y)) * step(cell_f.x, 4.5 * px);
    float cross_v   = (1.0 - smoothstep(0.0, fw_grid.x * 1.15, cell_f.x)) * step(cell_f.y, 4.5 * px);
    float crosses   = max(cross_h, cross_v);

    if (bh_k <= 0.002 && sag_k <= 0.002) {
        float grid_vis = clamp(u_params[3].z, 0.0, 1.0) * edge_fade;
        vec3  g_col    = (is_dark > 0.5) ? srgb_to_lin(vec3(0.28, 0.34, 0.44))
                                         : srgb_to_lin(vec3(0.14, 0.18, 0.25));
        float g_op     = (is_dark > 0.5) ? 0.085 : 0.065;
        float ga       = clamp((g_line * g_op + crosses * 0.068) * grid_vis, 0.0, 0.45);
        out_color      = vec4(g_col * (ga * mask), ga * mask);
        return;
    }

    float b_exp   = exp(-r_g / 0.78);
    float f_pull  = bh_k * (0.092 * b_exp + 0.014 / (r_g * r_g + 0.095))
                  + sag_k * (0.018 / (r_g * r_g + 0.12));
    vec2  p_frame    = p + rad_g * f_pull + tan_g * (drag * 0.03);
    vec2  frame_half = dim_n * 0.5 - vec2(16.0 * px);
    float d_frame    = sd_rbox(p_frame, frame_half, vec4(14.0 * px));
    float fw_fr      = max(fwidth(d_frame), px * 1.15);

    /* 1. Seamless Stonebreak Page Surface */
    vec3  base_lin = srgb_to_lin(u_theme_bg.rgb);
    vec3  col_lin  = base_lin;
    float sag_dep  = (sag_k > 0.005) ? (exp(-(r_g * r_g) / 0.14) * sag_k) : 0.0;

    if (sag_dep > 0.001) {
        if (is_dark > 0.5) {
            col_lin *= (1.0 - sag_dep * 0.45);
        } else {
            col_lin *= (1.0 - sag_dep * 0.08);
        }
    }

    /* 2. Sober 1px Architectural Page Grid (curves smoothly into Electron & Black Hole) */
    float strain    = clamp((sag_pull + bh_pull) * 6.5, 0.0, 1.0);
    float grid_vis  = clamp(max(u_params[3].z, bh_k), 0.0, 1.0) * edge_fade;
    vec3 col_cyan   = srgb_to_lin(vec3(0.22, 0.74, 0.97));
    vec3 col_amber  = srgb_to_lin(vec3(0.96, 0.62, 0.06));
    vec3 g_col_out  = vec3(0.0);
    float grid_a    = 0.0;

    if (is_dark > 0.5) {
        vec3 quiet_grid = srgb_to_lin(vec3(0.28, 0.34, 0.44));
        vec3 hot_grid   = mix(col_cyan, col_amber, clamp(0.5 + d_g.x * 1.4, 0.0, 1.0));
        g_col_out       = mix(quiet_grid, hot_grid, strain * 0.85 * bh_k + strain * 0.25 * sag_k);
        float g_op      = mix(0.085, 0.30, strain * bh_k + strain * 0.32 * sag_k);
        grid_a          = clamp((g_line * g_op + crosses * (0.065 + 0.14 * strain)) * grid_vis, 0.0, 0.55);
        col_lin        += g_col_out * grid_a;
    } else {
        vec3 quiet_ink  = srgb_to_lin(vec3(0.14, 0.18, 0.25));
        vec3 hot_ink    = srgb_to_lin(vec3(0.60, 0.28, 0.04));
        g_col_out       = mix(quiet_ink, hot_ink, strain * 0.55 * bh_k);
        float g_op      = mix(0.065, 0.28, strain * bh_k + strain * 0.30 * sag_k);
        grid_a          = clamp((g_line * g_op + crosses * 0.075) * grid_vis, 0.0, 0.45);
        col_lin         = mix(col_lin, g_col_out, grid_a);
    }

    /* Outer page margin hairline bowing inward during Beat 3..4 */
    vec3  fr_col_out = vec3(0.0);
    float fr_a       = 0.0;
    if (sag_k > 0.01 || bh_k > 0.01) {
        float seam_soft = smoothstep(0.0, 16.0 * max(u_time_dpi.z, 1.0), v_local_px.y)
                        * smoothstep(0.0, 16.0 * max(u_time_dpi.z, 1.0), sz.y - v_local_px.y);
        float out_fr  = smoothstep(-fw_fr, fw_fr * 2.0, d_frame) * seam_soft;
        float fr_line = 1.0 - smoothstep(0.0, fw_fr * 1.45, abs(d_frame));
        if (is_dark > 0.5) {
            col_lin = mix(col_lin, vec3(0.001, 0.002, 0.004), out_fr * bh_k * 0.85);
            fr_col_out = mix(col_cyan, col_amber, clamp(0.5 + d_g.x * 1.4, 0.0, 1.0));
            fr_a = clamp(fr_line * (0.08 * sag_k + 0.34 * bh_k), 0.0, 0.55);
            col_lin += fr_col_out * fr_a;
        } else {
            col_lin = mix(col_lin, base_lin * 0.82, out_fr * bh_k * 0.65);
            fr_col_out = srgb_to_lin(vec3(0.14, 0.18, 0.25));
            fr_a = clamp(fr_line * (0.12 * sag_k + 0.42 * bh_k), 0.0, 0.55);
            col_lin = mix(col_lin, fr_col_out, fr_a);
        }
    }

    /* 3. Beat 4: Gargantua-Class Relativistic Singularity Tearing Open the Page */
    if (bh_k > 0.005) {
        /* Steeper cinematic diagonal tilt on tall portrait phones so disk spans cleanly inside viewport */
        float tilt = mix(-0.46, -0.165, smoothstep(0.55, 1.05, aspect));
        float ct = cos(tilt);
        float st = sin(tilt);
        vec2 q = vec2(ct * d_g.x - st * d_g.y,
                      st * d_g.x + ct * d_g.y);

        float r   = max(length(q), 1e-4);
        float ang = atan(q.y, q.x);
        float r_n = r / max(r_rs, 1e-4);

        float approach     = clamp(-q.x / max(r, r_rs * 0.45), -1.0, 1.0);
        float doppler_beam = pow(clamp(1.0 + 0.48 * approach, 0.42, 1.78), 1.85);
        float cyan_shift   = smoothstep(-0.08, 0.86, approach);

        if (is_dark > 0.5) {
            float abyss = exp(-max(r_n - 0.92, 0.0) * 0.95) * bh_k;
            col_lin *= (1.0 - abyss * 0.86);
        } else {
            float c_rad = exp(-max(r_n - 0.98, 0.0) * 1.12);
            float c_dsk = exp(-length(vec2(q.x / max(r_rs * 3.40, 0.05), q.y / max(r_rs * 0.78, 0.04))) * 1.05);
            float dark_well = clamp(max(c_rad * 0.98, c_dsk * 0.94) * bh_k, 0.0, 0.985);
            col_lin = mix(col_lin, srgb_to_lin(vec3(0.012, 0.016, 0.024)), dark_well);
        }

        float shadow_aa  = px * 1.35;
        float shadow_occ = 1.0 - smoothstep(r_rs * 0.985 - shadow_aa, r_rs * 1.015 + shadow_aa, r);
        float exit_dim   = (u_params[4].x > 0.01) ? clamp(u_params[4].x, 0.50, 1.0) : 1.0;

        /* Bounding-radius gated outer dust wisps (skip 75% of screen pixels!) */
        float dust_env = smoothstep(r_rs * 1.35, r_rs * 2.5, r) * (1.0 - smoothstep(0.30, 0.75, r)) * bh_k;
        if (dust_env > 0.004 && shadow_occ < 0.99) {
            float sp_ph  = ang * 3.0 + log(max(r_g, 0.02)) * 5.0 - swirl_tm * 0.42;
            float dust_n = plasma_fbm2(vec2(cos(sp_ph) * 1.6, sin(sp_ph) * 1.6) + vec2(r_g * 3.5, -swirl_tm * 0.16));
            float dust_m = smoothstep(0.58, 0.88, dust_n) * dust_env;
            if (is_dark > 0.5) {
                col_lin += mix(col_amber, col_cyan, cyan_shift) * dust_m * 0.22;
            } else {
                col_lin = mix(col_lin, srgb_to_lin(vec3(0.12, 0.16, 0.24)), dust_m * 0.24);
            }
        }

        /* Bounding-radius gated upper & lower lensed Gargantua arches (skip 85% of screen pixels!) */
        vec3 bh_back_light = vec3(0.0);
        if (shadow_occ < 0.99 && r < r_rs * 2.25) {
            float polar_w  = smoothstep(0.10, 0.75, abs(q.y) / max(r, 1e-4));
            float arch_r   = r_rs * mix(1.03, 1.14, polar_w);
            float arch_w   = r_rs * mix(0.11, 0.28, polar_w);
            float arch_env = exp(-pow((r - arch_r) / max(arch_w, 0.008), 2.0))
                           * smoothstep(r_rs * 0.97, r_rs * 1.03, r);
            if (arch_env > 0.004) {
                float arch_fil  = disk_plasma_filaments(ang * 1.15, max(r_n * 1.12, 0.8), swirl_tm * 0.75, true);
                float arch_e    = arch_env * (0.24 + 0.76 * polar_w) * (0.35 + 0.75 * arch_fil);
                float arch_heat = clamp(0.24 + 0.52 * arch_e + 0.22 * (1.0 - smoothstep(1.0, 1.75, r_n)), 0.0, 1.08);
                bh_back_light   = relativistic_plasma(arch_heat, cyan_shift) * doppler_beam * (arch_e * 0.36 * bh_k * exit_dim);
            }
        }

        /* Bounding-radius gated tilted equatorial accretion disk (skip ~72% of screen pixels!) */
        float inc    = mix(0.26, 0.215, smoothstep(0.55, 1.05, aspect));
        vec2  q_disk = vec2(q.x, q.y / inc);
        float r_disk = max(length(q_disk), 1e-4);
        float rd_n   = r_disk / max(r_rs, 1e-4);

        vec3  disk_back_light  = vec3(0.0);
        vec3  disk_front_light = vec3(0.0);
        float front_alpha      = 0.0;
        if (rd_n > 0.94 && rd_n < 4.62) {
            float disk_env = smoothstep(0.95, 1.24, rd_n)
                           * exp(-max(rd_n - 1.24, 0.0) * 0.78)
                           * (1.0 - smoothstep(2.6, 4.6, rd_n));
            if (disk_env > 0.004) {
                float ang_d     = atan(q_disk.y, q_disk.x);
                float streaks   = disk_plasma_filaments(ang_d, rd_n, swirl_tm, false);
                float disk_dens = disk_env * streaks;
                float disk_heat = clamp(0.18 + 0.64 * exp(-max(rd_n - 1.08, 0.0) * 0.68) + 0.24 * streaks, 0.0, 1.12);
                vec3  disk_col  = relativistic_plasma(disk_heat, cyan_shift) * doppler_beam;

                float front_k    = smoothstep(-r_rs * 0.09, r_rs * 0.13, q.y);
                disk_back_light  = disk_col * (disk_dens * (1.0 - front_k) * 0.42 * bh_k * exit_dim);
                disk_front_light = disk_col * (disk_dens * front_k * 0.54 * bh_k * exit_dim);
                front_alpha      = clamp(disk_dens * front_k * 0.68 * bh_k * exit_dim, 0.0, 0.82);
            }
        }

        col_lin += bh_back_light + disk_back_light;

        /* Event Horizon Shadow Core */
        col_lin *= (1.0 - shadow_occ * bh_k);

        /* Razor-Sharp Analytical Photon Ring */
        float pr_d = abs(r - r_rs * 1.015);
        if (pr_d < r_rs * 0.40) {
            float pr_w    = px * 1.85;
            float pr_core = exp(-(pr_d * pr_d) / max(pr_w * pr_w * 0.85, 1e-6));
            float pr_glow = exp(-pr_d / max(r_rs * 0.055, px * 3.5));
            vec3  pr_col  = relativistic_plasma(1.10, cyan_shift * 0.76) * (0.62 + 0.45 * doppler_beam);
            col_lin += pr_col * ((pr_core * 0.82 + pr_glow * 0.14) * bh_k * exit_dim);
        }

        /* Foreground Equatorial Plasma Ribbon */
        col_lin = col_lin * (1.0 - front_alpha * 0.50) + disk_front_light;

        if (is_dark > 0.5 && r_n < 4.5) {
            float halo_out = exp(-max(r_n - 1.0, 0.0) * 1.55) * (1.0 - shadow_occ * 0.96) * bh_k * exit_dim;
            col_lin += mix(vec3(0.38, 0.12, 0.015), vec3(0.04, 0.28, 0.54), cyan_shift) * (halo_out * 0.18);
        }
    }

    float hdr_peak = max(col_lin.r, max(col_lin.g, col_lin.b));
    float use_agx  = (is_dark > 0.5) ? (bh_k * smoothstep(0.18, 0.95, hdr_peak))
                                     : smoothstep(0.88, 1.55, hdr_peak);
    if (use_agx > 0.001) {
        col_lin = mix(clamp(col_lin, 0.0, 1.0), agx_tonemap(col_lin), use_agx);
    } else {
        col_lin = clamp(col_lin, 0.0, 1.0);
    }

    float dither = blue_dither(v_screen_px) * (1.0 / 510.0);
    col_lin = max(col_lin + vec3(dither) * (0.35 + 0.65 * bh_k), vec3(0.0));

    /* Seamless Porter-Duff backdrop curtain: transparent over page Nocturne backdrop on Beats 1..2,
     * deepens on Beat 3..4, pitch-black 1.0 inside the event horizon, and melts softly at top/bottom ~3rem edges! */
    float core_occ  = 1.0 - smoothstep(r_rs * 0.985 - px * 1.35, r_rs * 1.015 + px * 1.35, r_g);
    float curtain_a = clamp(max(bh_k * 0.97, core_occ * bh_k) + sag_dep * (is_dark > 0.5 ? 0.55 : 0.16), 0.0, 1.0) * edge_fade;
    float fr_vis_a  = fr_a * edge_fade;
    float overlay_a = max(grid_a * (1.0 - core_occ * bh_k), fr_vis_a);
    vec3  ov_col    = (fr_vis_a > grid_a) ? fr_col_out : g_col_out;
    vec3  final_rgb = col_lin * curtain_a + ov_col * (overlay_a * (1.0 - curtain_a));
    float final_a   = curtain_a + overlay_a * (1.0 - curtain_a);
    out_color = vec4(final_rgb * mask, final_a * mask);
}
