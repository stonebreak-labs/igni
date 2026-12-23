/*
 * Igni — Full-Bleed Fourth-Wall Celestial Scale & `node_modules` Black Hole Shader
 * (WebGPU WGSL, RGBA16F Linear Light)
 * Mathematically identical to scale_blackhole.frag (Vulkan SPIR-V).
 */

fn srgb_to_lin_1(c_in: f32) -> f32 {
  let c = clamp(c_in, 0.0, 1.0);
  if (c <= 0.04045) { return c / 12.92; }
  return pow((c + 0.055) / 1.055, 2.4);
}

fn srgb_to_lin(c: vec3<f32>) -> vec3<f32> {
  return vec3<f32>(srgb_to_lin_1(c.r), srgb_to_lin_1(c.g), srgb_to_lin_1(c.b));
}

fn agx_tonemap(col_in: vec3<f32>) -> vec3<f32> {
  let col = max(col_in, vec3<f32>(0.0));
  let inset = mat3x3<f32>(
    vec3<f32>(0.842479, 0.042328, 0.042376),
    vec3<f32>(0.078434, 0.878469, 0.078434),
    vec3<f32>(0.079224, 0.079166, 0.879143)
  );
  let outset = mat3x3<f32>(
    vec3<f32>( 1.196879, -0.052897, -0.052972),
    vec3<f32>(-0.098021,  1.151903, -0.098043),
    vec3<f32>(-0.099030, -0.098961,  1.151074)
  );
  let v = inset * col;
  let a = v * (v * 2.51 + vec3<f32>(0.03));
  let b = v * (v * 2.43 + vec3<f32>(0.59)) + vec3<f32>(0.14);
  let mapped = clamp(a / max(b, vec3<f32>(1e-5)), vec3<f32>(0.0), vec3<f32>(1.0));
  return clamp(outset * mapped, vec3<f32>(0.0), vec3<f32>(1.0));
}

fn relativistic_plasma(heat: f32, cyan_shift: f32) -> vec3<f32> {
  let h = clamp(heat, 0.0, 1.4);
  let c_ember = vec3<f32>(0.28, 0.012, 0.001);
  let c_red   = vec3<f32>(1.35, 0.14,  0.006);
  let c_amber = vec3<f32>(3.40, 0.92,  0.055);
  let c_gold  = vec3<f32>(6.00, 3.10,  0.65);
  let c_white = vec3<f32>(8.40, 7.60,  6.40);

  var warm: vec3<f32>;
  if (h < 0.28) {
    warm = mix(c_ember, c_red, smoothstep(0.0, 0.28, h));
  } else if (h < 0.56) {
    warm = mix(c_red, c_amber, smoothstep(0.28, 0.56, h));
  } else if (h < 0.86) {
    warm = mix(c_amber, c_gold, smoothstep(0.56, 0.86, h));
  } else {
    warm = mix(c_gold, c_white, smoothstep(0.86, 1.32, h));
  }

  let c_cdeep  = vec3<f32>(0.01, 0.12, 0.34);
  let c_cyan   = vec3<f32>(0.10, 1.35, 3.40);
  let c_ice    = vec3<f32>(0.72, 3.60, 6.20);
  let c_bwhite = vec3<f32>(5.80, 7.80, 9.40);

  var cool: vec3<f32>;
  if (h < 0.35) {
    cool = mix(c_cdeep, c_cyan, smoothstep(0.0, 0.35, h));
  } else if (h < 0.78) {
    cool = mix(c_cyan, c_ice, smoothstep(0.35, 0.78, h));
  } else {
    cool = mix(c_ice, c_bwhite, smoothstep(0.78, 1.30, h));
  }

  let cs = smoothstep(0.0, 1.0, cyan_shift);
  let mid_bridge = mix(warm, c_gold * 0.92 + c_ice * 0.22, smoothstep(0.0, 0.55, cs));
  return mix(mid_bridge, cool, smoothstep(0.32, 0.95, cs)) * smoothstep(0.02, 0.14, h);
}

fn sd_rbox(p: vec2<f32>, b: vec2<f32>, r: vec4<f32>) -> f32 {
  var rad = r.x;
  if (p.x > 0.0) {
    rad = select(r.y, r.z, p.y > 0.0);
  } else {
    rad = select(r.x, r.w, p.y > 0.0);
  }
  rad = min(rad, min(b.x, b.y));
  let q = abs(p) - b + vec2<f32>(rad);
  return min(max(q.x, q.y), 0.0) + length(max(q, vec2<f32>(0.0))) - rad;
}

fn hash12(p: vec2<f32>) -> f32 {
  var p3 = fract(vec3<f32>(p.x, p.y, p.x) * 0.1031);
  p3 = p3 + vec3<f32>(dot(p3, vec3<f32>(p3.y, p3.z, p3.x) + vec3<f32>(33.33)));
  return fract((p3.x + p3.y) * p3.z);
}

fn hash22(p: vec2<f32>) -> vec2<f32> {
  var p3 = fract(vec3<f32>(p.x, p.y, p.x) * vec3<f32>(0.1031, 0.1030, 0.0973));
  p3 = p3 + vec3<f32>(dot(p3, vec3<f32>(p3.y, p3.z, p3.x) + vec3<f32>(33.33)));
  return fract((vec2<f32>(p3.x, p3.x) + vec2<f32>(p3.y, p3.z)) * vec2<f32>(p3.z, p3.y));
}

fn blue_dither(p: vec2<f32>) -> f32 {
  let c = hash12(p);
  let n = 0.25 * (hash12(p + vec2<f32>(1.0, 0.0)) + hash12(p - vec2<f32>(1.0, 0.0)) +
                  hash12(p + vec2<f32>(0.0, 1.0)) + hash12(p - vec2<f32>(0.0, 1.0)));
  return clamp((c - n) * 1.15, -0.5, 0.5);
}

fn gnoise(p: vec2<f32>) -> f32 {
  let i = floor(p);
  let f = fract(p);
  let u = f * f * f * (f * (f * 6.0 - vec2<f32>(15.0)) + vec2<f32>(10.0));

  let g00 = hash22(i + vec2<f32>(0.0, 0.0)) * 2.0 - vec2<f32>(1.0);
  let g10 = hash22(i + vec2<f32>(1.0, 0.0)) * 2.0 - vec2<f32>(1.0);
  let g01 = hash22(i + vec2<f32>(0.0, 1.0)) * 2.0 - vec2<f32>(1.0);
  let g11 = hash22(i + vec2<f32>(1.0, 1.0)) * 2.0 - vec2<f32>(1.0);

  let n00 = dot(g00, f - vec2<f32>(0.0, 0.0));
  let n10 = dot(g10, f - vec2<f32>(1.0, 0.0));
  let n01 = dot(g01, f - vec2<f32>(0.0, 1.0));
  let n11 = dot(g11, f - vec2<f32>(1.0, 1.0));

  return clamp(mix(mix(n00, n10, u.x), mix(n01, n11, u.x), u.y) * 0.65 + 0.5, 0.0, 1.0);
}

fn plasma_fbm2(p_in: vec2<f32>) -> f32 {
  let m = mat2x2<f32>(vec2<f32>(0.80, -0.60), vec2<f32>(0.60, 0.80));
  var p = p_in;
  var v = 0.64 * gnoise(p);
  p = m * p * 2.04 + vec2<f32>(1.7, 3.1);
  v = v + 0.36 * gnoise(p);
  return v;
}

fn plasma_fbm3(p_in: vec2<f32>) -> f32 {
  let m = mat2x2<f32>(vec2<f32>(0.80, -0.60), vec2<f32>(0.60, 0.80));
  var p = p_in;
  var v = 0.56 * gnoise(p);
  p = m * p * 2.04 + vec2<f32>(1.7, 3.1);
  v = v + 0.29 * gnoise(p);
  p = m * p * 2.04 + vec2<f32>(1.7, 3.1);
  v = v + 0.15 * gnoise(p);
  return v;
}

fn disk_plasma_filaments(ang: f32, rd_n: f32, swirl_tm: f32, fast_arch: bool) -> f32 {
  let log_r = log(max(rd_n, 0.25));
  let ph1 = ang + 5.6 * log_r - swirl_tm * 0.60;
  let uv1 = vec2<f32>(cos(ph1), sin(ph1)) * (1.25 + 0.45 * rd_n) + vec2<f32>(log_r * 2.4, -swirl_tm * 0.14);
  let n1  = select(plasma_fbm3(uv1), plasma_fbm2(uv1), fast_arch);
  var n2: f32 = 0.0;
  if (fast_arch) {
    n2 = gnoise(uv1 * 2.1 + vec2<f32>(n1 * 1.4, -swirl_tm * 0.18));
  } else {
    let ph2 = ang * 2.0 + 9.2 * log_r - swirl_tm * 0.92;
    let uv2 = vec2<f32>(cos(ph2), sin(ph2)) * (1.95 + 0.35 * rd_n) + vec2<f32>(-log_r * 3.1, swirl_tm * 0.18);
    n2 = gnoise(uv2 * 1.65 + vec2<f32>(n1 * 1.8));
  }
  let ridge = 1.0 - abs(n1 * 2.0 - 1.0);
  let wisp  = smoothstep(0.18, 0.88, ridge * 0.65 + n2 * 0.48);
  return clamp(0.28 + 1.10 * wisp * (0.65 + 0.35 * n1), 0.0, 1.58);
}

fn aa_grid_fw(coord: vec2<f32>, fw: vec2<f32>, spacing: f32, line_w_px: f32) -> f32 {
  let g = abs(fract(coord / spacing - vec2<f32>(0.5)) - vec2<f32>(0.5)) * spacing;
  let d = g / fw;
  let lx = 1.0 - smoothstep(line_w_px * 0.5 - 0.35, line_w_px * 0.5 + 0.55, d.x);
  let ly = 1.0 - smoothstep(line_w_px * 0.5 - 0.35, line_w_px * 0.5 + 0.55, d.y);
  return max(lx, ly);
}

@fragment fn fs_main(in: IgShaderOut) -> @location(0) vec4<f32> {
  let v_uv = in.v_uv;
  let v_local_px = in.v_local_px;
  let v_screen_px = in.v_screen_px;

  if (v_screen_px.x < ubo.u_clip_rect.x - 1.0 || v_screen_px.y < ubo.u_clip_rect.y - 1.0 ||
      v_screen_px.x > ubo.u_clip_rect.z + 1.0 || v_screen_px.y > ubo.u_clip_rect.w + 1.0) {
    discard;
  }
  var clip_mask: f32 = 1.0;
  let max_cr = max(max(ubo.u_clip_radii.x, ubo.u_clip_radii.y), max(ubo.u_clip_radii.z, ubo.u_clip_radii.w));
  if (max_cr > 0.5) {
    let ch = max((ubo.u_clip_rect.zw - ubo.u_clip_rect.xy) * 0.5, vec2<f32>(0.5));
    let dc = sd_rbox(v_screen_px - (ubo.u_clip_rect.xy + ch), ch, ubo.u_clip_radii);
    clip_mask = smoothstep(0.6, -0.6, dc);
    if (clip_mask <= 0.001) { discard; }
  } else if (v_screen_px.x < ubo.u_clip_rect.x || v_screen_px.y < ubo.u_clip_rect.y ||
             v_screen_px.x > ubo.u_clip_rect.z || v_screen_px.y > ubo.u_clip_rect.w) {
    discard;
  }

  let sz = max(ubo.u_rect_px.zw, vec2<f32>(1.0));
  let half_sz = sz * 0.5;
  let d_own = sd_rbox(v_local_px - half_sz, half_sz, ubo.u_radii);
  let own_mask = smoothstep(0.6, -0.6, d_own);
  let opacity = clamp(ubo.u_flags.x, 0.0, 1.0);
  let mask = clip_mask * own_mask * opacity;
  if (mask <= 0.001) { discard; }

  let t         = clamp(ubo.u_params[0].x, 0.0, 1.0);
  let swirl_tm  = ubo.u_params[0].y;
  let dark_flag = ubo.u_params[0].z;
  let is_dark   = select(0.0, 1.0, dark_flag > 0.5 || (dark_flag < -0.5 && ubo.u_time_dpi.w > 0.5));
  let bh_uv     = select(vec2<f32>(0.56, 0.49), ubo.u_params[1].xy, ubo.u_params[1].x > 0.01);
  let elec_uv   = select(vec2<f32>(0.54, 0.70), ubo.u_params[1].zw, ubo.u_params[1].z > 0.01);

  let uv = clamp(v_uv, vec2<f32>(0.0), vec2<f32>(1.0));
  let aspect  = max(sz.x / sz.y, 0.25);
  let min_dim = max(min(sz.x, sz.y), 1.0);
  let px      = 1.0 / min_dim;
  let dim_n   = sz / min_dim;

  let p      = (uv - vec2<f32>(0.5)) * dim_n;
  let bh_p   = (bh_uv   - vec2<f32>(0.5)) * dim_n;
  let elec_p = (elec_uv - vec2<f32>(0.5)) * dim_n;

  let sag_k = smoothstep(0.57, 0.77, t) * (1.0 - smoothstep(0.79, 0.90, t));
  let bh_k  = smoothstep(0.77, 0.96, t);

  let grav_c = mix(elec_p, bh_p, smoothstep(0.75, 0.88, t));
  let d_g    = p - grav_c;
  let r_g    = max(length(d_g), 1e-4);
  let rad_g  = d_g / r_g;
  let tan_g  = vec2<f32>(-rad_g.y, rad_g.x);

  let bh_scale = mix(0.145, 0.165, smoothstep(0.65, 1.25, aspect));
  let r_core   = bh_scale * smoothstep(0.78, 0.97, t);
  let r_rs     = max(r_core, 0.001);

  let sag_pull = sag_k * 0.022 / (r_g * r_g + 0.068);
  let bh_pull  = bh_k  * 0.064 / (r_g * r_g + 0.024);
  let drag     = bh_k  * 0.28 * exp(-r_g / 0.34);

  let p_grid  = p + rad_g * (sag_pull + bh_pull) + tan_g * (drag * 0.12);
  let fw_grid = max(fwidth(p_grid), vec2<f32>(px));

  let b_exp   = exp(-r_g / 0.78);
  let f_pull  = bh_k * (0.092 * b_exp + 0.014 / (r_g * r_g + 0.095))
              + sag_k * (0.018 / (r_g * r_g + 0.12));
  let p_frame    = p + rad_g * f_pull + tan_g * (drag * 0.03);
  let frame_half = dim_n * 0.5 - vec2<f32>(16.0 * px);
  let d_frame    = sd_rbox(p_frame, frame_half, vec4<f32>(14.0 * px));
  let fw_fr      = max(fwidth(d_frame), px * 1.15);

  let edge_px   = max(ubo.u_params[3].w, 48.0) * max(ubo.u_time_dpi.z, 1.0);
  let edge_fade = smoothstep(0.0, edge_px, v_local_px.y)
                * smoothstep(0.0, edge_px, sz.y - v_local_px.y);
  let sp_grid   = mix(0.14, 0.095, smoothstep(0.55, 1.15, aspect));
  let g_line    = aa_grid_fw(p_grid, fw_grid, sp_grid, 1.0);
  let cell_f    = abs(fract(p_grid / sp_grid - vec2<f32>(0.5)) - vec2<f32>(0.5)) * sp_grid;
  let cross_h   = (1.0 - smoothstep(0.0, fw_grid.y * 1.15, cell_f.y)) * step(cell_f.x, 4.5 * px);
  let cross_v   = (1.0 - smoothstep(0.0, fw_grid.x * 1.15, cell_f.x)) * step(cell_f.y, 4.5 * px);
  let crosses   = max(cross_h, cross_v);

  if (bh_k <= 0.002 && sag_k <= 0.002) {
    let grid_vis = clamp(ubo.u_params[3].z, 0.0, 1.0) * edge_fade;
    let g_col    = select(srgb_to_lin(vec3<f32>(0.14, 0.18, 0.25)), srgb_to_lin(vec3<f32>(0.28, 0.34, 0.44)), is_dark > 0.5);
    let g_op     = select(0.065, 0.085, is_dark > 0.5);
    let ga       = clamp((g_line * g_op + crosses * 0.068) * grid_vis, 0.0, 0.45);
    return vec4<f32>(g_col * (ga * mask), ga * mask);
  }

  let base_lin = srgb_to_lin(ubo.u_theme_bg.rgb);
  var col_lin  = base_lin;
  let sag_dep  = select(0.0, exp(-(r_g * r_g) / 0.14) * sag_k, sag_k > 0.005);

  if (sag_dep > 0.001) {
    if (is_dark > 0.5) {
      col_lin = col_lin * (1.0 - sag_dep * 0.45);
    } else {
      col_lin = col_lin * (1.0 - sag_dep * 0.08);
    }
  }

  let strain    = clamp((sag_pull + bh_pull) * 6.5, 0.0, 1.0);
  let grid_vis  = clamp(max(ubo.u_params[3].z, bh_k), 0.0, 1.0) * edge_fade;
  let col_cyan  = srgb_to_lin(vec3<f32>(0.22, 0.74, 0.97));
  let col_amber = srgb_to_lin(vec3<f32>(0.96, 0.62, 0.06));
  var g_col_out = vec3<f32>(0.0);
  var grid_a    = 0.0;

  if (is_dark > 0.5) {
    let quiet_grid = srgb_to_lin(vec3<f32>(0.28, 0.34, 0.44));
    let hot_grid   = mix(col_cyan, col_amber, clamp(0.5 + d_g.x * 1.4, 0.0, 1.0));
    g_col_out      = mix(quiet_grid, hot_grid, strain * 0.85 * bh_k + strain * 0.25 * sag_k);
    let g_op       = mix(0.085, 0.30, strain * bh_k + strain * 0.32 * sag_k);
    grid_a         = clamp((g_line * g_op + crosses * (0.065 + 0.14 * strain)) * grid_vis, 0.0, 0.55);
    col_lin        = col_lin + g_col_out * grid_a;
  } else {
    let quiet_ink  = srgb_to_lin(vec3<f32>(0.14, 0.18, 0.25));
    let hot_ink    = srgb_to_lin(vec3<f32>(0.60, 0.28, 0.04));
    g_col_out      = mix(quiet_ink, hot_ink, strain * 0.55 * bh_k);
    let g_op       = mix(0.065, 0.28, strain * bh_k + strain * 0.30 * sag_k);
    grid_a         = clamp((g_line * g_op + crosses * 0.075) * grid_vis, 0.0, 0.45);
    col_lin        = mix(col_lin, g_col_out, grid_a);
  }

  var fr_col_out = vec3<f32>(0.0);
  var fr_a       = 0.0;
  if (sag_k > 0.01 || bh_k > 0.01) {
    let seam_soft = smoothstep(0.0, 16.0 * max(ubo.u_time_dpi.z, 1.0), v_local_px.y)
                  * smoothstep(0.0, 16.0 * max(ubo.u_time_dpi.z, 1.0), sz.y - v_local_px.y);
    let out_fr  = smoothstep(-fw_fr, fw_fr * 2.0, d_frame) * seam_soft;
    let fr_line = 1.0 - smoothstep(0.0, fw_fr * 1.45, abs(d_frame));
    if (is_dark > 0.5) {
      col_lin = mix(col_lin, vec3<f32>(0.001, 0.002, 0.004), out_fr * bh_k * 0.85);
      fr_col_out = mix(col_cyan, col_amber, clamp(0.5 + d_g.x * 1.4, 0.0, 1.0));
      fr_a = clamp(fr_line * (0.08 * sag_k + 0.34 * bh_k), 0.0, 0.55);
      col_lin = col_lin + fr_col_out * fr_a;
    } else {
      col_lin = mix(col_lin, base_lin * 0.82, out_fr * bh_k * 0.65);
      fr_col_out = srgb_to_lin(vec3<f32>(0.14, 0.18, 0.25));
      fr_a = clamp(fr_line * (0.12 * sag_k + 0.42 * bh_k), 0.0, 0.55);
      col_lin = mix(col_lin, fr_col_out, fr_a);
    }
  }

  if (bh_k > 0.005) {
    let tilt = mix(-0.46, -0.165, smoothstep(0.55, 1.05, aspect));
    let ct = cos(tilt);
    let st = sin(tilt);
    let q = vec2<f32>(ct * d_g.x - st * d_g.y,
                      st * d_g.x + ct * d_g.y);

    let r   = max(length(q), 1e-4);
    let ang = atan2(q.y, q.x);
    let r_n = r / max(r_rs, 1e-4);

    let approach     = clamp(-q.x / max(r, r_rs * 0.45), -1.0, 1.0);
    let doppler_beam = pow(clamp(1.0 + 0.48 * approach, 0.42, 1.78), 1.85);
    let cyan_shift   = smoothstep(-0.08, 0.86, approach);

    if (is_dark > 0.5) {
      let abyss = exp(-max(r_n - 0.92, 0.0) * 0.95) * bh_k;
      col_lin = col_lin * (1.0 - abyss * 0.86);
    } else {
      let c_rad = exp(-max(r_n - 0.98, 0.0) * 1.12);
      let c_dsk = exp(-length(vec2<f32>(q.x / max(r_rs * 3.40, 0.05), q.y / max(r_rs * 0.78, 0.04))) * 1.05);
      let dark_well = clamp(max(c_rad * 0.98, c_dsk * 0.94) * bh_k, 0.0, 0.985);
      col_lin = mix(col_lin, srgb_to_lin(vec3<f32>(0.012, 0.016, 0.024)), dark_well);
    }

    let shadow_aa  = px * 1.35;
    let shadow_occ = 1.0 - smoothstep(r_rs * 0.985 - shadow_aa, r_rs * 1.015 + shadow_aa, r);
    let exit_dim   = select(1.0, clamp(ubo.u_params[4].x, 0.50, 1.0), ubo.u_params[4].x > 0.01);

    let dust_env = smoothstep(r_rs * 1.35, r_rs * 2.5, r) * smoothstep(0.75, 0.30, r) * bh_k;
    if (dust_env > 0.004 && shadow_occ < 0.99) {
      let sp_ph  = ang * 3.0 + log(max(r_g, 0.02)) * 5.0 - swirl_tm * 0.42;
      let dust_n = plasma_fbm2(vec2<f32>(cos(sp_ph) * 1.6, sin(sp_ph) * 1.6) + vec2<f32>(r_g * 3.5, -swirl_tm * 0.16));
      let dust_m = smoothstep(0.58, 0.88, dust_n) * dust_env;
      if (is_dark > 0.5) {
        col_lin = col_lin + mix(col_amber, col_cyan, cyan_shift) * (dust_m * 0.22);
      } else {
        col_lin = mix(col_lin, srgb_to_lin(vec3<f32>(0.12, 0.16, 0.24)), dust_m * 0.24);
      }
    }

    var bh_back_light = vec3<f32>(0.0);
    if (shadow_occ < 0.99 && r < r_rs * 2.25) {
      let polar_w  = smoothstep(0.10, 0.75, abs(q.y) / max(r, 1e-4));
      let arch_r   = r_rs * mix(1.03, 1.14, polar_w);
      let arch_w   = r_rs * mix(0.11, 0.28, polar_w);
      let arch_env = exp(-pow((r - arch_r) / max(arch_w, 0.008), 2.0))
                   * smoothstep(r_rs * 0.97, r_rs * 1.03, r);
      if (arch_env > 0.004) {
        let arch_fil  = disk_plasma_filaments(ang * 1.15, max(r_n * 1.12, 0.8), swirl_tm * 0.75, true);
        let arch_e    = arch_env * (0.24 + 0.76 * polar_w) * (0.35 + 0.75 * arch_fil);
        let arch_heat = clamp(0.24 + 0.52 * arch_e + 0.22 * (1.0 - smoothstep(1.0, 1.75, r_n)), 0.0, 1.08);
        bh_back_light = relativistic_plasma(arch_heat, cyan_shift) * doppler_beam * (arch_e * 0.36 * bh_k * exit_dim);
      }
    }

    let inc    = mix(0.26, 0.215, smoothstep(0.55, 1.05, aspect));
    let q_disk = vec2<f32>(q.x, q.y / inc);
    let r_disk = max(length(q_disk), 1e-4);
    let rd_n   = r_disk / max(r_rs, 1e-4);

    var disk_back_light  = vec3<f32>(0.0);
    var disk_front_light = vec3<f32>(0.0);
    var front_alpha: f32 = 0.0;
    if (rd_n > 0.94 && rd_n < 4.62) {
      let disk_env = smoothstep(0.95, 1.24, rd_n)
                   * exp(-max(rd_n - 1.24, 0.0) * 0.78)
                   * smoothstep(4.6, 2.6, rd_n);
      if (disk_env > 0.004) {
        let ang_d     = atan2(q_disk.y, q_disk.x);
        let streaks   = disk_plasma_filaments(ang_d, rd_n, swirl_tm, false);
        let disk_dens = disk_env * streaks;
        let disk_heat = clamp(0.18 + 0.64 * exp(-max(rd_n - 1.08, 0.0) * 0.68) + 0.24 * streaks, 0.0, 1.12);
        let disk_col  = relativistic_plasma(disk_heat, cyan_shift) * doppler_beam;

        let front_k      = smoothstep(-r_rs * 0.09, r_rs * 0.13, q.y);
        disk_back_light  = disk_col * (disk_dens * (1.0 - front_k) * 0.42 * bh_k * exit_dim);
        disk_front_light = disk_col * (disk_dens * front_k * 0.54 * bh_k * exit_dim);
        front_alpha      = clamp(disk_dens * front_k * 0.68 * bh_k * exit_dim, 0.0, 0.82);
      }
    }

    col_lin = col_lin + bh_back_light + disk_back_light;
    col_lin = col_lin * (1.0 - shadow_occ * bh_k);

    let pr_d = abs(r - r_rs * 1.015);
    if (pr_d < r_rs * 0.40) {
      let pr_w    = px * 1.85;
      let pr_core = exp(-(pr_d * pr_d) / max(pr_w * pr_w * 0.85, 1e-6));
      let pr_glow = exp(-pr_d / max(r_rs * 0.055, px * 3.5));
      let pr_col  = relativistic_plasma(1.10, cyan_shift * 0.76) * (0.62 + 0.45 * doppler_beam);
      col_lin = col_lin + pr_col * ((pr_core * 0.82 + pr_glow * 0.14) * bh_k * exit_dim);
    }

    col_lin = col_lin * (1.0 - front_alpha * 0.50) + disk_front_light;

    if (is_dark > 0.5 && r_n < 4.5) {
      let halo_out = exp(-max(r_n - 1.0, 0.0) * 1.55) * (1.0 - shadow_occ * 0.96) * bh_k * exit_dim;
      col_lin = col_lin + mix(vec3<f32>(0.38, 0.12, 0.015), vec3<f32>(0.04, 0.28, 0.54), cyan_shift) * (halo_out * 0.18);
    }
  }

  let hdr_peak = max(col_lin.r, max(col_lin.g, col_lin.b));
  let use_agx  = select(smoothstep(0.88, 1.55, hdr_peak), bh_k * smoothstep(0.18, 0.95, hdr_peak), is_dark > 0.5);
  if (use_agx > 0.001) {
    col_lin = mix(clamp(col_lin, vec3<f32>(0.0), vec3<f32>(1.0)), agx_tonemap(col_lin), use_agx);
  } else {
    col_lin = clamp(col_lin, vec3<f32>(0.0), vec3<f32>(1.0));
  }

  let dither = blue_dither(v_screen_px) * (1.0 / 510.0);
  col_lin = max(col_lin + vec3<f32>(dither) * (0.35 + 0.65 * bh_k), vec3<f32>(0.0));

  let core_occ  = 1.0 - smoothstep(r_rs * 0.985 - px * 1.35, r_rs * 1.015 + px * 1.35, r_g);
  let curtain_a = clamp(max(bh_k * 0.97, core_occ * bh_k) + sag_dep * select(0.16, 0.55, is_dark > 0.5), 0.0, 1.0) * edge_fade;
  let fr_vis_a  = fr_a * edge_fade;
  let overlay_a = max(grid_a * (1.0 - core_occ * bh_k), fr_vis_a);
  let ov_col    = select(g_col_out, fr_col_out, fr_vis_a > grid_a);
  let final_rgb = col_lin * curtain_a + ov_col * (overlay_a * (1.0 - curtain_a));
  let final_a   = curtain_a + overlay_a * (1.0 - curtain_a);
  return vec4<f32>(final_rgb * mask, final_a * mask);
}
