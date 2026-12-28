---
name: igni-shaders
description: Single-source GLSL 450 fragment shaders (IG_SHADER_CANVAS), locked 512-byte IgShaderUbo ABI, dual u_image samplers, SH001..SH011, and ig_smooth.h phase integration.
---

# Igni Custom GPU Shaders (`IG_SHADER_CANVAS`)

Author **one** GLSL 450 `.frag` file (`shaders/*.frag` or project-local `*.frag`); `igni build` (or `igni shader`) compiles it to Vulkan SPIR-V, WebGPU WGSL, and WebGL2 GLSL ES 3.00. Never hand-edit generated `*_shader.h` headers or duplicate `.wgsl` files.

## 1. CLI & C11 Wiring
```bash
./bin/igni shader init <app>/shaders/fx.frag
./bin/igni shader check <app>/shaders/fx.frag
./bin/igni shader compile <app>/shaders/fx.frag --out <app>/fx_shader.h --prefix fx
```
```c
#include <igni/short.h>
#include <igni/core/ig_smooth.h>
#include "fx_shader.h"

static void on_fx_frame(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)now_ms;
    app_t *s = (app_t *)ud;
    float phase = ig_phase_step(&s->phase, (float)dt_sec, 0.65f + s->energy * 1.4f);
    float p[4]  = { phase, s->energy, s->bass, 1.0f };
    ig_shader_canvas_set_params(ctx, s->cv, p, 4u); /* paint-only: 0 layout passes */
}

/* Mount once; .animate_sig gates RAF/vblank so paused shaders burn 0% idle CPU */
ig_shader_desc_t d = ig_shader_desc_fx("app.fx");
s->cv = SHADER_CANVAS(.shader = ig_shader_register(ctx, &d), .w = pct(100.0f), .h = rem(10.0f),
                      .radius_rem = 0.65f, .animate_sig = s->playing.sig,
                      .on_frame = on_fx_frame, .on_frame_ud = s, .decorative = true);
```

## 2. Locked 512-byte `IgShaderUbo` (`std140`, `set = 0, binding = 0`) & Stage ABI
- **Uniform Block (`IgShaderUbo`, 512-byte `std140`):**
  - `vec4 u_rect_px` — `(x, y, w, h)` canvas physical pixels
  - `vec4 u_clip_rect` — `(x0, y0, x1, y1)` clip physical pixels
  - `vec4 u_clip_radii` — `(tl, tr, br, bl)` clip corner radii in physical pixels
  - `vec4 u_radii` — `(tl, tr, br, bl)` canvas corner radii in physical pixels
  - `vec4 u_time_dpi` — `(time_sec, dt_sec, dpi_scale, is_dark)`
  - `vec4 u_flags` — `(opacity, reduced_motion, pointer_local_x, pointer_local_y)`
  - `vec4 u_theme_bg` — theme `surface_base` sRGB RGBA
  - `vec4 u_theme_accent` — theme `accent` sRGB RGBA
  - `vec4 u_params[24]` — 96 user floats (`ig_shader_canvas_set_params`)
- **Optional Bound GPU Textures:**
  - `layout(set = 0, binding = 1) uniform sampler2D u_image;` — bound via `.image`, `.image_sig`, or `ig_shader_canvas_set_image(ctx, cv, img)` (`1x1` white fallback when unset).
  - `layout(set = 0, binding = 2) uniform sampler2D u_image_b;` — bound via `.image_b`, `.image_b_sig`, or `ig_shader_canvas_set_image_b(ctx, cv, img)`.
- **Stage I/O & Portability Rules (`SH001..SH011`):**
  - Inputs: `v_uv` (`0..1`), `v_local_px` (`0..u_rect_px.zw`), `v_screen_px`.
  - Output: `out_color = vec4(linear_rgb * a, a);` (**premultiplied linear-light RGBA**; convert sRGB tokens via `pow(c, vec3(2.2))` or IEC sRGB transfer, and respect `u_flags.x` opacity + `u_flags.y > 0.5` reduced motion).
  - Explicit float literals only (`1.0`, `float(i)` — `SH006`); derivatives (`fwidth`/`dFdx`/`dFdy`) outside non-uniform branches (`SH007`); **never** multiply `u_time_dpi.x * <changing_uniform>` (`SH011` phase-jump ban — integrate phase on CPU with `ig_phase_step`).
