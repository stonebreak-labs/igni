/*
 * Ignite UI — Stonebreak Atmospheric Ambient Backdrop (WebGPU WGSL, RGBA16F Linear Light)
 * Mathematically identical to stonebreak_bg.frag (Vulkan SPIR-V).
 */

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

fn hash12(p: vec2<f32>) -> f32 {
  var p3 = fract(vec3<f32>(p.x, p.y, p.x) * 0.1031);
  p3 = p3 + vec3<f32>(dot(p3, vec3<f32>(p3.y, p3.z, p3.x) + vec3<f32>(33.33)));
  return fract((p3.x + p3.y) * p3.z);
}

fn hash22(p: vec2<f32>) -> vec2<f32> {
  var p3 = fract(vec3<f32>(p.x, p.y, p.x) * vec3<f32>(0.1031, 0.1030, 0.0973));
  p3 = p3 + vec3<f32>(dot(p3, vec3<f32>(p3.y, p3.z, p3.x) + vec3<f32>(33.33)));
  return fract((vec2<f32>(p3.x, p3.x) + vec2<f32>(p3.y, p3.z)) * vec2<f32>(p3.z, p3.y)) * 2.0 - vec2<f32>(1.0);
}

fn gnoise(p: vec2<f32>) -> f32 {
  let i = floor(p);
  let f = p - i;
  let u = f * f * f * (f * (f * 6.0 - vec2<f32>(15.0)) + vec2<f32>(10.0));
  let n00 = dot(hash22(i + vec2<f32>(0.0, 0.0)), f - vec2<f32>(0.0, 0.0));
  let n10 = dot(hash22(i + vec2<f32>(1.0, 0.0)), f - vec2<f32>(1.0, 0.0));
  let n01 = dot(hash22(i + vec2<f32>(0.0, 1.0)), f - vec2<f32>(0.0, 1.0));
  let n11 = dot(hash22(i + vec2<f32>(1.0, 1.0)), f - vec2<f32>(1.0, 1.0));
  return mix(mix(n00, n10, u.x), mix(n01, n11, u.x), u.y);
}

fn blue_dither(p: vec2<f32>) -> f32 {
  let c = hash12(p);
  let n = 0.25 * (hash12(p + vec2<f32>(1.0, 0.0)) + hash12(p - vec2<f32>(1.0, 0.0)) +
                  hash12(p + vec2<f32>(0.0, 1.0)) + hash12(p - vec2<f32>(0.0, 1.0)));
  return clamp((c - n) * 1.15, -0.5, 0.5);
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
  let tm = ubo.u_params[0].x;
  let raw_inten = ubo.u_params[0].y;
  let inten = clamp(select(1.0, raw_inten, raw_inten > 0.001), 0.0, 1.5);
  let is_light = select(1.0, 0.0, ubo.u_time_dpi.w > 0.5);

  let bg_lin = srgb_to_lin(ubo.u_theme_bg.rgb);
  let pri_srgb = ubo.u_theme_accent.rgb;
  let acc_raw = vec3<f32>(ubo.u_params[0].z, ubo.u_params[0].w, ubo.u_params[1].x);
  let acc_srgb = select(vec3<f32>(1.0, 0.427, 0.0), acc_raw, (acc_raw.r + acc_raw.g + acc_raw.b) >= 0.05);
  let c_pri = srgb_to_lin(pri_srgb);
  let c_acc = srgb_to_lin(acc_srgb);

  let p_cyan_hi  = vec2<f32>(0.66 + 0.16 * sin(tm * 0.62),       0.14 + 0.10 * cos(tm * 0.47));
  let p_amber_hi = vec2<f32>(0.18 + 0.14 * cos(tm * 0.54 + 0.5), 0.24 + 0.11 * sin(tm * 0.68));
  let p_cyan_lo  = vec2<f32>(0.24 + 0.15 * sin(tm * 0.44 + 1.3), 0.82 + 0.09 * cos(tm * 0.57));
  let p_amber_lo = vec2<f32>(0.66 + 0.15 * cos(tm * 0.51 + 0.8), 0.78 + 0.10 * sin(tm * 0.43));

  let d1 = (uv - p_cyan_hi)  / vec2<f32>(0.42, 0.28);
  let d2 = (uv - p_amber_hi) / vec2<f32>(0.36, 0.26);
  let d3 = (uv - p_cyan_lo)  / vec2<f32>(0.42, 0.28);
  let d4 = (uv - p_amber_lo) / vec2<f32>(0.40, 0.26);

  let g_cyan_hi  = exp(-dot(d1, d1) * 1.85);
  let g_amber_hi = exp(-dot(d2, d2) * 1.95);
  let g_cyan_lo  = exp(-dot(d3, d3) * 1.95);
  let g_amber_lo = exp(-dot(d4, d4) * 2.00);

  let flow_p = uv * vec2<f32>(2.6, 1.9);
  let w0 = gnoise(flow_p + vec2<f32>(tm * 0.28, -tm * 0.18));
  let w1 = gnoise(flow_p * 1.45 + vec2<f32>(-tm * 0.22 + w0 * 1.15, tm * 0.26));

  let cy_coord = (uv.y - 0.18) * 2.35 - (uv.x - 0.55) * 0.95 + w0 * 0.52 + 0.16 * sin(uv.x * 4.2 - tm * 0.95);
  let cy_ribbon = exp(-cy_coord * cy_coord * 4.8) * (0.68 + 0.32 * sin(uv.x * 5.0 - tm * 1.35 + w1 * 2.2));
  let cy_c2 = (uv.y - 0.76) * 2.6 + (uv.x - 0.32) * 0.85 + w1 * 0.48;
  let cy_ribbon2 = exp(-(cy_c2 * cy_c2) * 5.2) * (0.65 + 0.35 * cos(uv.x * 4.4 + tm * 1.15 - w0 * 2.0));

  let am_coord = (uv.y - 0.34) * 2.40 + (uv.x - 0.25) * 0.85 + w1 * 0.50 + 0.15 * cos(uv.x * 3.8 + tm * 0.85);
  let am_ribbon = exp(-am_coord * am_coord * 5.0) * (0.68 + 0.32 * cos(uv.x * 4.6 - tm * 1.20 + w0 * 2.1));

  var col_lin: vec3<f32>;
  if (is_light < 0.5) {
    let cyan_e  = g_cyan_hi * 0.054 + g_cyan_lo * 0.008 + (cy_ribbon * 0.025 + cy_ribbon2 * 0.009);
    let amber_e = g_amber_hi * 0.034 + g_amber_lo * 0.007 + am_ribbon * 0.020;
    col_lin = bg_lin + c_pri * (cyan_e * inten) + c_acc * (amber_e * inten);
    let vc = uv - vec2<f32>(0.5);
    col_lin = col_lin * clamp(1.0 - dot(vc, vc) * 0.28, 0.80, 1.0);
    col_lin = col_lin / (vec3<f32>(1.0) + max(col_lin, vec3<f32>(0.0)) * 0.18);
  } else {
    let sky_pastel   = srgb_to_lin(vec3<f32>(0.74, 0.92, 0.99));
    let peach_pastel = srgb_to_lin(vec3<f32>(1.00, 0.87, 0.78));
    let pri_wash = mix(bg_lin, sky_pastel,   0.72);
    let acc_wash = mix(bg_lin, peach_pastel, 0.68);
    let w_pri = clamp((g_cyan_hi * 0.72 + g_cyan_lo * 0.14 + cy_ribbon * 0.30 + cy_ribbon2 * 0.12) * inten, 0.0, 0.82);
    let w_acc = clamp((g_amber_hi * 0.70 + g_amber_lo * 0.12 + am_ribbon * 0.28) * inten, 0.0, 0.78);
    col_lin = mix(bg_lin, pri_wash, w_pri);
    col_lin = mix(col_lin, acc_wash, w_acc * 0.82);
  }

  let dither = blue_dither(v_screen_px) * (1.0 / 510.0);
  col_lin = max(col_lin + vec3<f32>(dither), vec3<f32>(0.0));
  return vec4<f32>(col_lin * mask, mask);
}
