/*
 * Swampbox 3-Mode GPU Audio Visualizer — WebGPU WGSL (RGBA16F Linear Light)
 * Mathematically identical to music_viz.frag (Vulkan SPIR-V).
 */

const PI:  f32 = 3.14159265359;
const TAU: f32 = 6.28318530718;

fn srgb_to_lin_1(c_in: f32) -> f32 {
  let c = clamp(c_in, 0.0, 1.0);
  if (c <= 0.04045) { return c / 12.92; }
  return pow((c + 0.055) / 1.055, 2.4);
}
fn srgb_to_lin(c: vec3<f32>) -> vec3<f32> {
  return vec3<f32>(srgb_to_lin_1(c.r), srgb_to_lin_1(c.g), srgb_to_lin_1(c.b));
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

fn ign_dither(p: vec2<f32>) -> f32 {
  return fract(52.9829189 * fract(dot(p, vec2<f32>(0.06711056, 0.00583715)))) - 0.5;
}

fn rgb_to_hsl(c: vec3<f32>) -> vec3<f32> {
  let mx = max(c.r, max(c.g, c.b));
  let mn = min(c.r, min(c.g, c.b));
  let d = mx - mn;
  let l = 0.5 * (mx + mn);
  let s = select(d / max(1.0 - abs(2.0 * l - 1.0), 1e-5), 0.0, d < 1e-5);
  var h: f32 = 0.0;
  if (d >= 1e-5) {
    if (mx == c.r) {
      h = ((c.g - c.b) / d + 6.0) % 6.0;
    } else if (mx == c.g) {
      h = (c.b - c.r) / d + 2.0;
    } else {
      h = (c.r - c.g) / d + 4.0;
    }
    h = h / 6.0;
  }
  return vec3<f32>(h, clamp(s, 0.0, 1.0), clamp(l, 0.0, 1.0));
}

fn hue2rgb(p: f32, q: f32, t_in: f32) -> f32 {
  let t = fract(t_in);
  if (t < 1.0 / 6.0) { return p + (q - p) * 6.0 * t; }
  if (t < 0.5)       { return q; }
  if (t < 2.0 / 3.0) { return p + (q - p) * (2.0 / 3.0 - t) * 6.0; }
  return p;
}

fn hsl_to_rgb(hsl: vec3<f32>) -> vec3<f32> {
  let h = hsl.x; let s = hsl.y; let l = hsl.z;
  if (s < 1e-4) { return vec3<f32>(l); }
  let q = select(l + s - l * s, l * (1.0 + s), l < 0.5);
  let p = 2.0 * l - q;
  return vec3<f32>(hue2rgb(p, q, h + 1.0 / 3.0), hue2rgb(p, q, h), hue2rgb(p, q, h - 1.0 / 3.0));
}

fn shift_hue_srgb(rgb: vec3<f32>, deg: f32, sat_boost: f32, light_shift: f32) -> vec3<f32> {
  var hsl = rgb_to_hsl(clamp(rgb, vec3<f32>(0.0), vec3<f32>(1.0)));
  hsl.x = fract(hsl.x + deg / 360.0);
  hsl.y = clamp(hsl.y * sat_boost, 0.25, 0.96);
  hsl.z = clamp(hsl.z + light_shift, 0.20, 0.80);
  return hsl_to_rgb(hsl);
}

fn get_bar(idx: i32) -> f32 {
  let i = clamp(idx, 0, 23);
  let v = ubo.u_params[u32(i >> 2)];
  let c = i & 3;
  if (c == 0) { return v.x; }
  if (c == 1) { return v.y; }
  if (c == 2) { return v.z; }
  return v.w;
}

fn get_peak(idx: i32) -> f32 {
  let i = clamp(idx, 0, 23);
  let v = ubo.u_params[6u + u32(i >> 2)];
  let c = i & 3;
  if (c == 0) { return v.x; }
  if (c == 1) { return v.y; }
  if (c == 2) { return v.z; }
  return v.w;
}

fn get_wave(idx: i32) -> f32 {
  let i = clamp(idx, 0, 31);
  let v = ubo.u_params[12u + u32(i >> 2)];
  let c = i & 3;
  if (c == 0) { return v.x; }
  if (c == 1) { return v.y; }
  if (c == 2) { return v.z; }
  return v.w;
}

fn sample_wave_cr(u: f32) -> f32 {
  let f = clamp(u, 0.0, 1.0) * 31.0;
  let i1 = i32(floor(f));
  let t = fract(f);
  let y0 = get_wave(i1 - 1);
  let y1 = get_wave(i1);
  let y2 = get_wave(i1 + 1);
  let y3 = get_wave(i1 + 2);
  let t2 = t * t;
  let t3 = t2 * t;
  return 0.5 * ((2.0 * y1) + (-y0 + y2) * t +
                (2.0 * y0 - 5.0 * y1 + 4.0 * y2 - y3) * t2 +
                (-y0 + 3.0 * y1 - 3.0 * y2 + y3) * t3);
}

fn sample_bar_lin(f: f32) -> f32 {
  let x = clamp(f, 0.0, 23.0);
  let i0 = i32(floor(x));
  return mix(get_bar(i0), get_bar(min(i0 + 1, 23)), fract(x));
}

fn sample_peak_lin(f: f32) -> f32 {
  let x = clamp(f, 0.0, 23.0);
  let i0 = i32(floor(x));
  return mix(get_peak(i0), get_peak(min(i0 + 1, 23)), fract(x));
}

@fragment fn fs_main(in: IuiShaderOut) -> @location(0) vec4<f32> {
  let v_uv = in.v_uv;
  let v_local_px = in.v_local_px;
  let v_screen_px = in.v_screen_px;
  let size_px = max(ubo.u_rect_px.zw, vec2<f32>(1.0));
  let dpi = max(ubo.u_time_dpi.z, 1.0);
  let is_dark = ubo.u_time_dpi.w > 0.5;

  let d_self = sd_rbox(v_local_px - 0.5 * size_px, 0.5 * size_px, ubo.u_radii);
  let m_self = smoothstep(0.65, -0.65, d_self);
  let clip_c = 0.5 * (ubo.u_clip_rect.xy + ubo.u_clip_rect.zw);
  let clip_h = max(0.5 * (ubo.u_clip_rect.zw - ubo.u_clip_rect.xy), vec2<f32>(0.0));
  let d_clip = sd_rbox(v_screen_px - clip_c, clip_h, ubo.u_clip_radii);
  let m_clip = smoothstep(0.65, -0.65, d_clip);
  let mask = m_self * m_clip * clamp(ubo.u_flags.x, 0.0, 1.0);
  if (mask <= 0.0005) { return vec4<f32>(0.0); }

  let bass        = clamp(ubo.u_params[20].x, 0.0, 1.2);
  let energy      = clamp(ubo.u_params[20].y, 0.0, 1.2);
  let phase       = ubo.u_params[20].z;
  let rad_angle   = ubo.u_params[20].w;
  let mode        = i32(floor(ubo.u_params[21].x + 0.5));
  let is_showcase = ubo.u_params[21].y > 0.5;
  let rad_cy_norm = select(select(0.44, 0.50, is_showcase), ubo.u_params[21].z, ubo.u_params[21].z > 0.05);
  let intensity   = select(1.0, clamp(ubo.u_params[21].w, 0.1, 1.5), ubo.u_params[21].w > 0.01);

  let base_ac_srgb = select(ubo.u_theme_accent.rgb, ubo.u_params[22].rgb, ubo.u_params[22].w > 0.5);
  let def_alpha    = select(select(0.24, 0.34, is_dark), 0.96, is_showcase);
  let alpha_scale  = select(def_alpha, ubo.u_params[23].x, ubo.u_params[23].x > 0.001);
  let rad_inner_n  = select(select(0.20, 0.23, is_showcase), ubo.u_params[23].y, ubo.u_params[23].y > 0.01);

  var ac_hsl = rgb_to_hsl(base_ac_srgb);
  if (is_dark) {
    ac_hsl.y = clamp(max(ac_hsl.y, 0.62), 0.55, 0.95);
    ac_hsl.z = clamp(ac_hsl.z, 0.52, 0.68);
  } else {
    ac_hsl.y = clamp(max(ac_hsl.y, 0.60), 0.55, 0.90);
    ac_hsl.z = clamp(ac_hsl.z, 0.36, 0.48);
  }
  let ac_srgb   = hsl_to_rgb(ac_hsl);
  let cool_srgb = shift_hue_srgb(ac_srgb, -36.0, 1.05, select(-0.02, -0.04, is_dark));
  let warm_srgb = shift_hue_srgb(ac_srgb,  44.0, 1.08, select( 0.02,  0.06, is_dark));
  let hot_srgb  = select(mix(warm_srgb, vec3<f32>(0.95, 0.35, 0.12), 0.22),
                         mix(warm_srgb, vec3<f32>(1.0, 0.97, 0.92), 0.58), is_dark);

  let c_cool = srgb_to_lin(cool_srgb);
  let c_main = srgb_to_lin(ac_srgb);
  let c_warm = srgb_to_lin(warm_srgb);
  let c_hot  = srgb_to_lin(hot_srgb);

  var acc_lin = vec3<f32>(0.0);
  var acc_a: f32 = 0.0;

  if (is_showcase) {
    let stage_bg = srgb_to_lin(ubo.u_theme_bg.rgb);
    let vig = 1.0 - 0.35 * length((v_uv - vec2<f32>(0.5)) * vec2<f32>(1.15, 1.25));
    let base_tint = select(
      mix(stage_bg * 0.96, c_main * 0.08 + stage_bg * 0.92, clamp(0.22 + bass * 0.25, 0.0, 0.6)),
      mix(stage_bg * 0.72, c_cool * 0.06 + c_main * 0.04, clamp(0.35 + bass * 0.35, 0.0, 0.85)),
      is_dark
    );
    acc_lin = base_tint * clamp(vig, 0.65, 1.0);
    acc_a   = select(0.82, 0.88, is_dark);
  }

  if (mode == 0) {
    let margin = select(0.025, 0.035, is_showcase);
    let base_y = select(0.96, 0.78, is_showcase);
    let max_h  = select(0.56, 0.66, is_showcase);
    let span_x = 1.0 - 2.0 * margin;
    let slot_w = span_x / 24.0;
    let bar_w  = slot_w * select(0.58, 0.62, is_showcase);
    let px_w   = bar_w * size_px.x;
    let px_rad = clamp(px_w * 0.38, 2.0 * dpi, 5.5 * dpi);

    let aura_p = vec2<f32>((v_uv.x - 0.5) * 1.35, (v_uv.y - base_y) * 2.7);
    let aura = exp(-dot(aura_p, aura_p) * 3.8) * (0.16 + bass * 0.42) * intensity;
    let aura_col = mix(c_cool, c_main, 0.55 + 0.3 * sin(phase * 0.35));
    acc_lin += aura_col * aura * select(0.28, 0.55, is_dark);
    acc_a = max(acc_a, aura * select(0.26, 0.45, is_dark));

    let f_idx = (v_uv.x - margin) / slot_w - 0.5;
    let center_i = clamp(i32(floor(f_idx + 0.5)), 0, 23);

    for (var off: i32 = -2; off <= 2; off++) {
      let bi = center_i + off;
      if (bi < 0 || bi >= 24) { continue; }
      let bv = clamp(get_bar(bi) * intensity, 0.015, 1.0);
      let pv = clamp(get_peak(bi) * intensity, bv, 1.02);
      let cx_px = (margin + (f32(bi) + 0.5) * slot_w) * size_px.x;
      let base_px = base_y * size_px.y;
      let bh_px = max(3.0 * dpi, bv * max_h * size_px.y);
      let top_px = base_px - bh_px;

      let d_bar = sd_rbox(v_local_px - vec2<f32>(cx_px, 0.5 * (top_px + base_px)),
                          vec2<f32>(0.5 * px_w, 0.5 * bh_px),
                          vec4<f32>(px_rad, px_rad, 1.5 * dpi, 1.5 * dpi));

      let t_h = clamp((base_px - v_local_px.y) / max(max_h * size_px.y, 1.0), 0.0, 1.0);
      let t_local = clamp((base_px - v_local_px.y) / max(bh_px, 1.0), 0.0, 1.0);
      var b_col = select(mix(c_main, c_warm, (t_h - 0.5) * 2.0), mix(c_cool, c_main, t_h * 2.0), t_h < 0.5);
      b_col = mix(b_col, c_hot, smoothstep(0.76, 1.0, t_local) * (0.35 + 0.5 * bv));

      let bloom_sig = select(15.0, 11.0, is_showcase) * dpi;
      let dm = max(d_bar, 0.0);
      let bloom = exp(-dm * dm / (2.0 * bloom_sig * bloom_sig));
      let bloom_amp = select(0.16, 0.24, is_showcase) * (0.25 + bv * 0.95);
      acc_lin += b_col * bloom * bloom_amp * select(0.42, 1.0, is_dark);
      acc_a = max(acc_a, bloom * bloom_amp * select(0.30, 0.55, is_dark));

      if (off == 0) {
        let cov = smoothstep(0.75, -0.75, d_bar);
        let body_a = cov * select(0.58 + 0.34 * bv, 0.86 + 0.14 * bv, is_showcase);
        if (body_a > 0.001) {
          acc_lin = mix(acc_lin, b_col * select(0.95, 1.05 + 0.32 * bv, is_dark), body_a);
          acc_a = max(acc_a, body_a);
        }

        if (pv > 0.035) {
          let py_px = base_px - pv * max_h * size_px.y - 3.0 * dpi;
          let cap_h = select(2.0, 2.4, is_showcase) * dpi;
          let d_cap = sd_rbox(v_local_px - vec2<f32>(cx_px, py_px),
                              vec2<f32>(0.5 * px_w, 0.5 * cap_h),
                              vec4<f32>(cap_h * 0.5));
          let cap_cov = smoothstep(0.7, -0.7, d_cap);
          let cap_glow = exp(-max(d_cap, 0.0) / (4.5 * dpi)) * 0.35 * pv;
          let cap_col = mix(c_warm, c_hot, 0.45 + 0.45 * pv);
          acc_lin += cap_col * cap_glow * select(0.45, 1.0, is_dark);
          acc_lin = mix(acc_lin, cap_col * select(0.95, 1.25, is_dark), cap_cov * 0.95);
          acc_a = max(acc_a, max(cap_cov * 0.95, cap_glow * 0.5));
        }

        if (is_showcase && v_local_px.y > base_px) {
          let ref_dy = v_local_px.y - base_px;
          let ref_h = min(bh_px * 0.46, (1.0 - base_y) * size_px.y * 0.92);
          if (ref_dy < ref_h + 6.0 * dpi) {
            let d_ref = sd_rbox(v_local_px - vec2<f32>(cx_px, base_px + 0.5 * ref_h),
                                vec2<f32>(0.5 * px_w * 1.04, 0.5 * ref_h),
                                vec4<f32>(1.5 * dpi, 1.5 * dpi, px_rad, px_rad));
            let r_cov = smoothstep(1.8 * dpi, -0.6 * dpi, d_ref);
            let decay = exp(-ref_dy / max(0.32 * (1.0 - base_y) * size_px.y, 10.0 * dpi));
            let r_a = r_cov * decay * select(0.22, 0.34, is_dark);
            acc_lin += mix(c_cool, c_main, 0.35) * r_a;
            acc_a = max(acc_a, r_a);
          }
        }
      }
    }

    if (is_showcase) {
      let dy_line = abs(v_local_px.y - base_y * size_px.y);
      let h_fade = smoothstep(0.0, 0.08, v_uv.x) * smoothstep(1.0, 0.92, v_uv.x);
      let line_c = exp(-dy_line / (1.1 * dpi)) * h_fade * select(0.28, 0.45, is_dark);
      acc_lin += mix(c_main, c_hot, 0.35) * line_c;
      acc_a = max(acc_a, line_c);
    }

  } else if (mode == 1) {
    let cy_uv = select(0.56, 0.50, is_showcase);
    let cy_px = cy_uv * size_px.y;
    let amp_px = size_px.y * select(0.24, 0.31, is_showcase) * intensity;

    let neb_p = vec2<f32>((v_uv.x - 0.5) * 1.45, (v_uv.y - cy_uv) * 2.5);
    let neb = exp(-dot(neb_p, neb_p) * 3.4) * (0.18 + bass * 0.45) * intensity;
    acc_lin += mix(c_cool, c_main, 0.5) * neb * select(0.25, 0.52, is_dark);
    acc_a = max(acc_a, neb * select(0.22, 0.42, is_dark));

    let env = pow(sin(clamp(v_uv.x, 0.0, 1.0) * PI), 0.72);
    let w_base = sample_wave_cr(v_uv.x);

    for (var r: i32 = 0; r < 3; r++) {
      let rf = f32(r);
      let u_off = select(select(0.0, -0.025, r == 2), 0.035, r == 0);
      let u_shift = fract(v_uv.x + u_off);
      let w_s = select(sample_wave_cr(u_shift), w_base, r == 1);
      var harm: f32 = 0.0;
      if (r == 0) {
        harm = 0.20 * sin(v_uv.x * TAU * 1.8 - phase * 0.65) + 0.10 * cos(v_uv.x * TAU * 3.1 + phase * 0.4);
      } else if (r == 1) {
        harm = 0.14 * sin(v_uv.x * TAU * 2.4 + phase * 1.05);
      } else {
        harm = 0.16 * sin(v_uv.x * TAU * 3.2 - phase * 1.38 + 1.1) + 0.08 * sin(v_uv.x * TAU * 5.0 + phase * 0.9);
      }

      let y_off = (w_s * (0.78 + 0.14 * rf) + harm * (0.45 + 0.55 * energy)) * amp_px * env;
      let curve_y = cy_px - y_off;
      let d_curve = abs(v_local_px.y - curve_y);

      let eps = 0.008;
      let w_n = sample_wave_cr(clamp(v_uv.x + eps, 0.0, 1.0));
      let dy_dx = (w_n - w_s) * amp_px * env / max(eps * size_px.x, 1.0);
      let perp_d = d_curve / sqrt(1.0 + dy_dx * dy_dx);

      var r_col = c_warm;
      if (r == 0) { r_col = c_cool; } else if (r == 1) { r_col = c_main; }
      let r_crest = select(mix(r_col, c_hot, 0.42), c_hot, r == 2);

      var veil: f32 = 0.0;
      if (v_local_px.y >= min(curve_y, cy_px) && v_local_px.y <= max(curve_y, cy_px)) {
        let frac_c = 1.0 - clamp(d_curve / max(abs(y_off), 1.0), 0.0, 1.0);
        veil = pow(frac_c, 1.55) * select(0.15, 0.24, r == 1) * (0.45 + 0.55 * energy) * env;
      }

      let glow_sig = select(8.0, 10.5, r == 1) * dpi;
      let glow = exp(-(perp_d * perp_d) / (2.0 * glow_sig * glow_sig)) * select(0.24, 0.36, r == 1) * env;
      let core_w = select(1.35, 1.8, r == 1) * dpi;
      let core = exp(-perp_d / core_w) * select(0.72, 0.95, r == 1) * env;

      acc_lin += r_col * (veil + glow) * select(0.72, 1.0, is_dark) + r_crest * core * select(0.90, 1.18, is_dark);
      acc_a = max(acc_a, clamp(veil * 0.8 + glow * 0.7 + core, 0.0, 0.98));

      if (is_showcase && r == 1) {
        let mir_y = cy_px + y_off * 0.48;
        let d_mir = abs(v_local_px.y - mir_y) / sqrt(1.0 + 0.25 * dy_dx * dy_dx);
        let mir_c = exp(-d_mir / (1.8 * dpi)) * 0.32 * env;
        acc_lin += c_cool * mir_c * select(0.55, 0.95, is_dark);
        acc_a = max(acc_a, mir_c * 0.65);
      }
    }

    if (is_showcase) {
      let cl = exp(-abs(v_local_px.y - cy_px) / (1.0 * dpi)) * env * select(0.12, 0.16, is_dark);
      acc_lin += c_main * cl;
      acc_a = max(acc_a, cl);
    }

  } else {
    let min_dim = max(min(size_px.x, size_px.y), 1.0);
    let center_px = vec2<f32>(0.5 * size_px.x, rad_cy_norm * size_px.y);
    let p = (v_local_px - center_px) / min_dim;
    let dist = length(p);
    let theta = atan2(p.y, p.x);
    let ang01 = fract(theta / TAU);

    let r_in  = rad_inner_n;
    let r_max = select(0.24, 0.22, is_showcase);

    let neb_d = (dist - r_in * 1.12) / (0.24 + 0.08 * bass);
    let neb = exp(-neb_d * neb_d * 2.2) * (0.22 + bass * 0.45) * intensity;
    acc_lin += mix(c_cool, c_main, 0.5 + 0.4 * sin(theta * 2.0 + rad_angle)) * neb * select(0.28, 0.62, is_dark);
    acc_a = max(acc_a, neb * select(0.25, 0.50, is_dark));

    for (var cw: i32 = 0; cw < 2; cw++) {
      let dir = select(-1.0, 1.0, cw == 0);
      let a_rot = fract((theta + dir * rad_angle * select(0.85, 1.2, cw == 0)) / TAU);
      let bin_f = abs(a_rot * 2.0 - 1.0) * 23.0;
      let bv = sample_bar_lin(bin_f) * intensity;
      let wave_r = r_in + (0.025 + bv * r_max * select(0.56, 0.72, cw == 0))
                 + 0.012 * sin(theta * select(4.0, 6.0, cw == 0) + dir * phase * 0.9);
      let dr = abs(dist - wave_r) * min_dim;
      let glow = exp(-(dr * dr) / (2.0 * (7.5 * dpi) * (7.5 * dpi))) * 0.28;
      let crest = exp(-dr / (1.5 * dpi)) * 0.75;
      let fill = select(0.0, smoothstep(r_in, wave_r, dist) * 0.14 * (0.4 + 0.6 * bv), dist > r_in && dist < wave_r);
      let w_col = select(c_warm, c_cool, cw == 0);
      acc_lin += w_col * (fill + glow) * select(0.55, 1.0, is_dark)
               + mix(w_col, c_hot, 0.35) * crest * select(0.65, 0.95, is_dark);
      acc_a = max(acc_a, clamp(fill + glow * 0.7 + crest * 0.85, 0.0, 0.95));
    }

    let ray_f = ang01 * 48.0;
    let ray_i = i32(floor(ray_f + 0.5)) % 48;
    let ray_theta = (f32(ray_i) / 48.0) * TAU;
    let d_ang = abs(atan2(sin(theta - ray_theta), cos(theta - ray_theta)));
    let arc_px = d_ang * max(dist, r_in) * min_dim;

    let sym_bin = select(f32(47 - ray_i), f32(ray_i), ray_i < 24);
    let rbv = clamp(sample_bar_lin(sym_bin) * intensity, 0.03, 1.0);
    let rpv = clamp(sample_peak_lin(sym_bin) * intensity, rbv, 1.04);
    let r_end = r_in + (0.02 + rbv * r_max);
    let r_peak = r_in + (0.028 + rpv * r_max);

    let r_clamped = clamp(dist, r_in, r_end);
    let seg_d_px = length(vec2<f32>(arc_px, (dist - r_clamped) * min_dim));
    let ray_hw = clamp(select(1.5, 1.75, is_showcase) * dpi, 1.2, 3.2);
    let ray_cov = smoothstep(ray_hw + 0.7, ray_hw - 0.7, seg_d_px);
    let ray_glow = exp(-(seg_d_px * seg_d_px) / (2.0 * (5.5 * dpi) * (5.5 * dpi))) * (0.22 + 0.40 * rbv);

    let t_rad = clamp((dist - r_in) / max(r_max, 0.01), 0.0, 1.0);
    var ray_col = select(mix(c_main, c_warm, (t_rad - 0.5) * 2.0), mix(c_cool, c_main, t_rad * 2.0), t_rad < 0.5);
    ray_col = mix(ray_col, c_hot, smoothstep(0.65, 1.0, t_rad) * (0.3 + 0.55 * rbv));

    acc_lin += ray_col * ray_glow * select(0.45, 1.0, is_dark);
    acc_lin = mix(acc_lin, ray_col * select(0.92, 1.1 + 0.3 * rbv, is_dark), ray_cov * 0.92);
    acc_a = max(acc_a, max(ray_cov * 0.92, ray_glow * 0.65));

    if (rpv > 0.05) {
      let pearl_d_px = length(vec2<f32>(arc_px, (dist - r_peak) * min_dim));
      let p_rad = select(1.7, 2.1, is_showcase) * dpi;
      let p_cov = smoothstep(p_rad + 0.7, p_rad - 0.7, pearl_d_px);
      let p_glw = exp(-pearl_d_px / (4.0 * dpi)) * 0.42 * rpv;
      let p_col = mix(c_warm, c_hot, 0.55 + 0.4 * rpv);
      acc_lin += p_col * p_glw * select(0.45, 1.0, is_dark);
      acc_lin = mix(acc_lin, p_col * select(0.95, 1.3, is_dark), p_cov * 0.96);
      acc_a = max(acc_a, max(p_cov * 0.96, p_glw * 0.5));
    }

    let ring_d_px = abs(dist - r_in) * min_dim;
    let ring_core = exp(-ring_d_px / (1.4 * dpi)) * (0.65 + 0.35 * bass);
    let ring_glow = exp(-(ring_d_px * ring_d_px) / (2.0 * (6.0 * dpi) * (6.0 * dpi))) * (0.28 + 0.25 * bass);
    let ring_col = mix(c_main, c_hot, 0.38 + 0.25 * bass);
    acc_lin += ring_col * (ring_glow + ring_core) * select(0.62, 1.0, is_dark);
    acc_a = max(acc_a, clamp(ring_core * 0.88 + ring_glow * 0.5, 0.0, 0.95));
  }

  if (!is_showcase) {
    let top_calm = smoothstep(0.0, 0.34, v_uv.y);
    let scale_amb = mix(0.28, 1.0, top_calm);
    acc_lin *= scale_amb;
    acc_a *= scale_amb;
  }

  let final_a = clamp(acc_a * alpha_scale, 0.0, 1.0) * mask;
  var final_lin = max(acc_lin * alpha_scale * mask, vec3<f32>(0.0));
  let dither = ign_dither(v_screen_px) * (1.0 / 510.0) * final_a;
  final_lin = max(final_lin + vec3<f32>(dither), vec3<f32>(0.0));
  return vec4<f32>(final_lin, final_a);
}
