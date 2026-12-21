/*
 * Ignite UI — Nocturne Calligraphic Silk-Filament Shader (WebGPU WGSL, RGBA16F Linear Light)
 * Mathematically identical to nocturne_hero.frag (Vulkan SPIR-V).
 */

fn srgb_to_lin_1(c_in: f32) -> f32 {
  let c = clamp(c_in, 0.0, 1.0);
  if (c <= 0.04045) { return c / 12.92; }
  return pow((c + 0.055) / 1.055, 2.4);
}

fn srgb_to_lin(c: vec3<f32>) -> vec3<f32> {
  return vec3<f32>(srgb_to_lin_1(c.r), srgb_to_lin_1(c.g), srgb_to_lin_1(c.b));
}

fn soft_hdr_cap(c: vec3<f32>) -> vec3<f32> {
  return c / (vec3<f32>(1.0) + max(c, vec3<f32>(0.0)) * 0.22);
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

fn blue_dither(p: vec2<f32>) -> f32 {
  let c = hash12(p);
  let n = 0.25 * (hash12(p + vec2<f32>(1.0, 0.0)) + hash12(p - vec2<f32>(1.0, 0.0)) +
                  hash12(p + vec2<f32>(0.0, 1.0)) + hash12(p - vec2<f32>(0.0, 1.0)));
  return clamp((c - n) * 1.15, -0.5, 0.5);
}

fn apply_light_mode_canvas(dark_col: vec3<f32>, theme_bg_lin: vec3<f32>, pri: vec3<f32>, acc: vec3<f32>, is_light: f32) -> vec3<f32> {
  if (is_light < 0.5) {
    return dark_col;
  }
  let alabaster = max(theme_bg_lin, srgb_to_lin(vec3<f32>(0.90, 0.91, 0.94)));
  let energy = clamp(dot(dark_col, vec3<f32>(0.2126, 0.7152, 0.0722)) * 1.85, 0.0, 0.64);
  let peak = max(dark_col.r, max(dark_col.g, dark_col.b));
  let silk_dir = select(mix(pri, acc, 0.5), dark_col / max(peak, 1e-4), peak > 0.01);
  let chroma = mix(mix(pri, acc, 0.45), silk_dir, 0.44);
  return mix(alabaster, mix(alabaster * 0.68, chroma, 0.56), energy);
}

@fragment fn fs_main(in: IuiShaderOut) -> @location(0) vec4<f32> {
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

  let uv = clamp(v_uv, vec2<f32>(0.0), vec2<f32>(1.0));
  let aspect = max(sz.x / sz.y, 0.25);
  let tm = ubo.u_params[0].x;
  let raw_inten = ubo.u_params[0].y;
  let inten = clamp(select(1.0, raw_inten, raw_inten > 0.001), 0.0, 1.5);
  let is_light = select(1.0, 0.0, ubo.u_time_dpi.w > 0.5);
  let topbar_mode = ubo.u_params[1].y > 0.5;

  let theme_bg_lin = srgb_to_lin(ubo.u_theme_bg.rgb);
  let c_pri = max(srgb_to_lin(ubo.u_theme_accent.rgb), srgb_to_lin(vec3<f32>(0.32, 0.22, 0.72)));
  let acc2_srgb = vec3<f32>(ubo.u_params[0].z, ubo.u_params[0].w, ubo.u_params[1].x);
  let acc2_sum = acc2_srgb.r + acc2_srgb.g + acc2_srgb.b;
  let c_acc = select(srgb_to_lin(vec3<f32>(0.08, 0.78, 0.96)), srgb_to_lin(acc2_srgb), acc2_sum > 0.05);

  let bg_dark_clamped = clamp(theme_bg_lin, vec3<f32>(0.0), vec3<f32>(0.08));
  let c_abyss  = mix(srgb_to_lin(vec3<f32>(0.042, 0.018, 0.072)), bg_dark_clamped * 0.55, 0.45);
  let c_plum   = mix(srgb_to_lin(vec3<f32>(0.115, 0.048, 0.185)), bg_dark_clamped * 1.15 + c_pri * 0.08, 0.45);
  let c_nebula = mix(srgb_to_lin(vec3<f32>(0.22, 0.11, 0.37)), c_pri * 0.32, 0.44);
  let c_indigo = mix(srgb_to_lin(vec3<f32>(0.09, 0.13, 0.35)), c_acc * 0.24, 0.38);

  var col_lin: vec3<f32>;
  if (topbar_mode) {
    let nw1 = 0.5 + 0.5 * sin(uv.x * 4.8 + tm * 0.14);
    col_lin = mix(c_abyss, c_plum, 0.35 + 0.35 * nw1);

    let ph_a = uv.x * 5.2 - tm * 0.20;
    let ph_b = uv.x * 9.8 + tm * 0.24;
    let y_bar = 0.50 + 0.22 * sin(ph_a) + 0.09 * cos(ph_b);
    let dy_du = 0.22 * 5.2 * cos(ph_a) - 0.09 * 9.8 * sin(ph_b);
    let bar_asp = max(aspect * 0.35, 0.5);
    let rd = (uv.y - y_bar) / sqrt(1.0 + (dy_du / bar_asp) * (dy_du / bar_asp));
    let core = exp(-(rd * 5.5) * (rd * 5.5));
    let halo = exp(-(rd * 1.9) * (rd * 1.9));
    let pulse = 0.72 + 0.28 * sin(uv.x * 3.5 + tm * 0.30);

    let b_col = mix(c_pri, c_acc, 0.5 + 0.5 * sin(uv.x * 3.8 - tm * 0.22));
    col_lin = col_lin + (b_col * (halo * 0.24 + core * 0.42) + vec3<f32>(0.88, 0.96, 1.0) * (core * 0.14)) * pulse;
  } else {
    let pan_x = 0.10 * (0.5 + 0.45 * sin(tm * 0.22));
    let pan_y = 0.08 * (0.5 + 0.45 * cos(tm * 0.18));
    let np = vec2<f32>(pan_x, pan_y) + uv * 0.90;
    let nu = np.x;
    let nv = np.y;

    let nw1 = 0.5 + 0.5 * sin(nu * 5.2 + nv * 3.1 + tm * 0.13);
    let nw2 = 0.5 + 0.5 * cos(nu * 3.8 - nv * 4.4 - tm * 0.10);
    let nw3 = 0.5 + 0.5 * sin(nu * 7.4 - nv * 2.6 + tm * 0.08);

    col_lin = mix(c_abyss, c_plum, clamp(0.30 + 0.50 * (1.0 - nv) + 0.24 * nw1, 0.0, 1.0));
    col_lin = mix(col_lin, c_nebula, smoothstep(0.28, 0.94, nw1 * 0.62 + nw3 * 0.38) * 0.52);
    col_lin = mix(col_lin, c_indigo, smoothstep(0.36, 0.96, nw2) * 0.36);

    let ph1a = nu * 6.2831853 + tm * 0.21;
    let ph1b = nu * 10.4719755 - tm * 0.13;
    let y1 = 0.22 + 0.135 * sin(ph1a) + 0.032 * cos(ph1b);
    let dy1_du = 0.135 * 6.2831853 * cos(ph1a) - 0.032 * 10.4719755 * sin(ph1b);
    let rd1 = (nv - y1) / sqrt(1.0 + (dy1_du / aspect) * (dy1_du / aspect));
    let rcore1 = exp(-(rd1 * 30.0) * (rd1 * 30.0));
    let rmid1  = exp(-(rd1 * 12.5) * (rd1 * 12.5));
    let rhalo1 = exp(-(rd1 * 5.0)  * (rd1 * 5.0));
    let pulse1 = 0.78 + 0.22 * sin(nu * 4.2 - tm * 0.35);

    let ph2a = nu * 9.4247780 - tm * 0.18;
    let ph2b = nu * 5.2359878 + tm * 0.14;
    let y2 = 0.68 + 0.135 * cos(ph2a) + 0.030 * sin(ph2b);
    let dy2_du = -0.135 * 9.4247780 * sin(ph2a) + 0.030 * 5.2359878 * cos(ph2b);
    let rd2 = (nv - y2) / sqrt(1.0 + (dy2_du / aspect) * (dy2_du / aspect));
    let rcore2 = exp(-(rd2 * 28.0) * (rd2 * 28.0));
    let rmid2  = exp(-(rd2 * 12.0) * (rd2 * 12.0));
    let rhalo2 = exp(-(rd2 * 4.8)  * (rd2 * 4.8));
    let pulse2 = 0.78 + 0.22 * cos(nu * 3.6 + tm * 0.30);

    let ph3a = uv.x * 5.2 - tm * 0.20;
    let ph3b = uv.x * 9.8 + tm * 0.26;
    let y3 = 0.045 + 0.028 * sin(ph3a) + 0.011 * cos(ph3b);
    let dy3_du = 0.028 * 5.2 * cos(ph3a) - 0.011 * 9.8 * sin(ph3b);
    let rd3 = (uv.y - y3) / sqrt(1.0 + (dy3_du / aspect) * (dy3_du / aspect));
    let rcore3 = exp(-(rd3 * 42.0) * (rd3 * 42.0));
    let rhalo3 = exp(-(rd3 * 9.5)  * (rd3 * 9.5));
    let pulse3 = 0.70 + 0.30 * sin(uv.x * 3.5 + tm * 0.32);

    let r1_halo = mix(srgb_to_lin(vec3<f32>(0.46, 0.20, 0.86)), c_pri, 0.58);
    let r1_body = mix(srgb_to_lin(vec3<f32>(0.76, 0.44, 1.00)), c_pri, 0.50);
    let r1_core = mix(srgb_to_lin(vec3<f32>(0.96, 0.90, 1.00)), mix(c_pri, vec3<f32>(1.0), 0.72), 0.40);

    let r2_halo = mix(srgb_to_lin(vec3<f32>(0.24, 0.40, 0.96)), c_acc, 0.50);
    let r2_body = mix(srgb_to_lin(vec3<f32>(0.06, 0.82, 0.97)), c_acc, 0.62);
    let r2_core = mix(srgb_to_lin(vec3<f32>(0.80, 0.97, 1.00)), mix(c_acc, vec3<f32>(1.0), 0.72), 0.35);

    let r3_col = mix(r1_body, r2_body, 0.5 + 0.5 * sin(uv.x * 4.0 - tm * 0.25));

    col_lin = col_lin + (r1_halo * (rhalo1 * 0.20)
                       + r1_body * (rmid1  * 0.38)
                       + r1_core * (rcore1 * 0.48)) * pulse1;
    col_lin = col_lin + (r2_halo * (rhalo2 * 0.14)
                       + r2_body * (rmid2  * 0.28)
                       + r2_core * (rcore2 * 0.36)) * pulse2;
    col_lin = col_lin + (r3_col  * (rhalo3 * 0.13 + rcore3 * 0.38)
                       + vec3<f32>(0.88, 0.96, 1.0) * (rcore3 * 0.16)) * pulse3;

    let vc = uv - vec2<f32>(0.5);
    col_lin = col_lin * clamp(1.0 - dot(vc, vc) * 0.32, 0.74, 1.0);
  }

  col_lin = apply_light_mode_canvas(soft_hdr_cap(col_lin * inten), theme_bg_lin, c_pri, c_acc, is_light);
  let dither = blue_dither(v_screen_px) * (1.0 / 510.0);
  col_lin = max(col_lin + vec3<f32>(dither), vec3<f32>(0.0));
  return vec4<f32>(col_lin * mask, mask);
}
