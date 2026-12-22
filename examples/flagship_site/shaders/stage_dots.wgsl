/*
 * Ignite UI — Architectural Dot-Grid Stage Backdrop (WebGPU WGSL, RGBA16F Linear Light)
 * Mathematically identical to stage_dots.frag (Vulkan SPIR-V).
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

@fragment fn fs_main(in: IuiShaderOut) -> @location(0) vec4<f32> {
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

  let dpi = max(ubo.u_time_dpi.z, 1.0);
  let pitch = 20.0 * dpi;
  let radius = 1.05 * dpi;
  let aa: f32 = 0.65;

  let pitch_v = vec2<f32>(pitch);
  let cell = v_local_px - pitch_v * floor(v_local_px / pitch_v) - vec2<f32>(0.5 * pitch);
  let cov = 1.0 - smoothstep(radius - aa, radius + aa, length(cell));
  if (cov <= 0.001) { discard; }

  let edge_fade = smoothstep(0.0, 14.0 * dpi, max(-d_own, 0.0));
  let is_dark = ubo.u_time_dpi.w > 0.5;
  let a = mask * cov * edge_fade * select(0.13, 0.14, is_dark);
  if (a <= 0.0005) { discard; }

  let dot_lin = select(
    srgb_to_lin(vec3<f32>(0.08, 0.12, 0.20)),
    srgb_to_lin(vec3<f32>(0.76, 0.84, 0.94)),
    is_dark
  );
  return vec4<f32>(dot_lin * a, a);
}
