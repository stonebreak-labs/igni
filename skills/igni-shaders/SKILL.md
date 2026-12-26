---
name: igni-shaders
description: >-
  Focused engineering playbook for authoring single-source cross-backend Igni GPU
  fragment shaders (IG_SHADER_CANVAS) with igni shader init/check/compile. Enforces
  the portable GLSL 450 fragment subset (512-byte IgShaderUbo, premultiplied linear
  out_color, uniform-only derivatives, SH001..SH011 including anti-phase-jump checks),
  ig_smooth.h frame-rate-invariant smoothing & monotonic CPU phase integration,
  linear-light optical craft (Porter-Duff compositing, blue-noise dithering, early-outs),
  0% idle CPU & prefers-reduced-motion gating, Dynamic Resolution Scaling (DRS), GPU
  capability tiering, and live Workbench + Vulkan/WebGPU/WebGL2 cross-backend verification.
---

# Igni Custom GPU Shaders Skill

Every custom fragment shader in Igni (`IG_SHADER_CANVAS` / `<igni/short.h>` `SHADER_CANVAS`) is authored **once** in portable Vulkan GLSL 450 (`.frag`) and compiled by **`igni shader`** into DEFLATE-packed Vulkan SPIR-V for native builds plus plain minified WebGPU WGSL and WebGL2 GLSL ES 3.00 for WASM (so HTTP Brotli cross-compresses both web targets to the smallest real wire transfer without browser inflate; pass `--deflate-wasm` if optimizing raw uncompressed `.wasm` disk bytes instead) into one target-guarded C11 header.

**Never hand-write or maintain duplicate `.wgsl` or `_webgl2.frag` files.**

---

## 1. Single-Source Authoring Loop (`igni shader` + `igni build`)

`igni build <app>` (native, `--mod`, and `--wasm`) **automatically compiles `shaders/*.frag`** into target-guarded C11 headers on every incremental build — or run `igni shader` directly for standalone scaffolding and linting:

```bash
# 0. Orient: list all shaders and where they are mounted in < 15 ms
./bin/igni index <app> --json

# 1. Scaffold a portable starter fragment shader with the locked 512-byte ABI
./bin/igni shader init <app>/shaders/my_fx.frag

# 2. Lint portability, types, and uniform-flow derivatives (exact line:col fix hints)
./bin/igni shader check --json <app>/shaders/my_fx.frag

# 3. Build app (auto-compiles shaders/*.frag -> SPIR-V / WGSL / WebGL2 C11 headers)
./bin/igni build <app> --mod      # Fast -O0 .so for Workbench (~0.8 s)
./bin/igni build <app> --wasm     # Freestanding WASM + auto chunks (~0.22 s incremental)

# 3b. Manual header emission (when customizing --prefix, --deflate-wasm, or --wasm-from-glsl):
#     For apps already shipping `IG_SHADER_PLAYGROUND`, pass `--wasm-from-glsl` (implies `--embed-source`)
#     to embed ONLY canonical `glsl450_src` on WASM and register via `ig_shader_register_glsl(...)`.
./bin/igni shader compile shaders/my_fx.frag --out build/shaders/my_fx.h --prefix my_fx
```

Then include the generated header, register once, and mount `SHADER_CANVAS`:

```c
#include <igni/short.h>
#include "shaders/my_fx.h"

/* Register once (transparently inflates DEFLATE payload for the active GPU backend) */
ig_shader_desc_t desc = ig_shader_desc_my_fx("app.my_fx");
ig_shader_t sh = ig_shader_register(ctx, &desc);

/* Mount in exact retained scene Z-order alongside glass, cards, and text */
ig_node_t cv = SHADER_CANVAS(
    .shader      = sh,
    .w           = pct(100.0f),
    .h           = rem(12.0f),
    .radius_rem  = 0.65f,
    .animate_sig = state->playing.sig,
    .on_frame    = on_my_fx_frame,
    .on_frame_ud = state,
    .a11y_label  = "Live shader visualization",
);
```

Inside `on_my_fx_frame`, push up to **96 floats** (`u_params[0..23]`) with **`0` layout passes**:
```c
static void on_my_fx_frame(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)dt_sec;
    my_state_t *s = (my_state_t *)ud;
    float p[4] = { (float)(now_ms * 0.001), s->gain, s->intensity, 1.0f };
    ig_shader_canvas_set_params(ctx, s->cv, p, 4u);
}
```

---

## 2. Portable GLSL 450 Fragment Subset Contract

All Igni custom shaders share one locked **512-byte (`std140`) uniform block** and stage I/O:

- **Uniform Block (`IgShaderUbo`, `set = 0, binding = 0` — exact 512 B layout from `include/igni/core/ig_shader.h`):**
  - `vec4 u_rect_px` — `(x, y, w, h)` canvas bounds in **physical pixels**
  - `vec4 u_clip_rect` — `(x0, y0, x1, y1)` active ancestor clip bounds in **physical pixels**
  - `vec4 u_clip_radii` — `(tl, tr, br, bl)` clip rounded corner radii in **physical pixels**
  - `vec4 u_radii` — `(tl, tr, br, bl)` canvas rounded corner radii in **physical pixels**
  - `vec4 u_time_dpi` — `(time_sec, dt_sec, dpi_scale, is_dark)` (`u_time_dpi.w > 0.5` = Dark theme)
  - `vec4 u_flags` — `(opacity, reduced_motion, pointer_local_x, pointer_local_y)` (`u_flags.x` = node opacity, `u_flags.y > 0.5` = reduced motion)
  - `vec4 u_theme_bg` — theme `surface_base` **sRGB** RGBA (convert via `srgb_to_lin(u_theme_bg.rgb)`)
  - `vec4 u_theme_accent` — theme `accent` **sRGB** RGBA (convert via `srgb_to_lin(u_theme_accent.rgb)`)
  - `vec4 u_params[24]` — 96 user-defined floats written via `ig_shader_canvas_set_params()`
- **Optional Bound GPU Textures (`set = 0, binding = 1` & `binding = 2`):**
  - `layout(set = 0, binding = 1) uniform sampler2D u_image;` — primary `ig_image_t` bound via `.image`, `.image_sig`, or `ig_shader_canvas_set_image()` (automatically bound to a `1×1` white fallback when unset; transpiled cleanly to WGSL `@group(0) @binding(2)/(3)` and WebGL2 `uniform sampler2D u_image` on unit `0`).
  - `layout(set = 0, binding = 2) uniform sampler2D u_image_b;` — optional secondary `ig_image_t` bound via `.image_b`, `.image_b_sig`, or `ig_shader_canvas_set_image_b()` for artwork/wallpaper crossfades, displacement maps, and LUT grading (automatically bound to a `1×1` white fallback when unset; transpiled cleanly to WGSL `@group(0) @binding(4)/(5)` and WebGL2 `uniform sampler2D u_image_b` on unit `1`). Both samplers support `texture()`, `textureLod()`, and `textureSize()`.
- **Inputs & Output:**
  - `layout(location = 0) in vec2 v_uv;` — normalized `[0..1]` canvas coordinates
  - `layout(location = 1) in vec2 v_local_px;` — **physical pixel** coordinates relative to canvas top-left (`0..u_rect_px.zw`)
  - `layout(location = 2) in vec2 v_screen_px;` — window **physical pixel** coordinates (matches `u_clip_rect.xy..zw`)
  - `layout(location = 0) out vec4 out_color;` — **premultiplied linear-light RGBA** (`vec4(rgb * a, a)`)
- **Portability & Diagnostic Codes (`SH001..SH011`):**
  - `SH001`: Missing `#version 450` header or invalid shader version directive.
  - `SH002`: Disallowed non-portable construct (arbitrary sampler bindings outside `set = 0, binding = 1` `u_image` / `binding = 2` `u_image_b`, SSBOs, `double`, `#define` macros, recursion, `discard` inside incompatible scopes, `inout` aliasing).
  - `SH003`: Invalid or mismatched `IgShaderUbo`, input (`v_uv`/`v_local_px`/`v_screen_px`), or `out_color` ABI declaration.
  - `SH004`: Lexer or parser syntax error.
  - `SH005`: Undefined identifier or function.
  - `SH006`: Type mismatch or implicit int-to-float conversion — **always write explicit float literals (`1.0`, `0.5`, `float(i)`), never bare `1` in float math** (strict WGSL parity).
  - `SH007`: Non-uniform control flow around screen-space derivatives (`fwidth`, `dFdx`, `dFdy`) — compute derivatives outside data-dependent branches so WGSL uniformity analysis succeeds cleanly.
  - `SH008`: Built-in intrinsic arity or argument-type mismatch (`sin`, `cos`, `atan`, `exp`, `pow`, `mix`, `clamp`, `smoothstep`, `mod`, `dot`, `length`, `cross`, `reflect`, `refract`, `transpose`, `determinant`, etc.).
  - `SH009`: Out-of-bounds vector swizzle or constant array index (`u_params[0..23]`).
  - `SH010`: Missing or malformed `void main()` entry point.
  - `SH011` *(Anti-Phase-Jump Law)*: Raw `u_time_dpi.x * <uniform>` (multiplying wall-clock time by a changing audio/speed uniform causes violent waveform reversals and phase jumps whenever energy drops). Always integrate wrapped phase monotonically on the CPU via `ig_phase_accum_t` / `ig_phase_step()` (`ig_smooth.h`) and pass the wrapped radian phase via `u_params`.

---

## 3. Optical Craft & Linear-Light Compositing Discipline

Igni composites into linear-light **`RGBA16F`** with **4× MSAA** across Vulkan, WebGPU, and WebGL2:

1. **Premultiplied Linear Alpha (No Dark Halos):** Always convert sRGB theme colors (`u_theme_bg.rgb`, `u_theme_accent.rgb`) via `srgb_to_lin()`, compute radiance in linear light, and output `out_color = vec4(color_lin * alpha, alpha);`. Never emit unpremultiplied RGB or sRGB-encoded colors directly into `out_color`.
2. **Respect Canvas & Clip Rounded Corners:** Always evaluate the SDF rounded-rect mask against `u_radii` and `u_clip_rect`/`u_clip_radii` (preserved from `igni shader init`) and multiply final `alpha` by `clamp(u_flags.x, 0.0, 1.0)` (node opacity) so rounded clips and fade transitions stay seamless.
3. **Eliminate 8-Bit Gradient Banding:** Add subtle screen-space blue-noise / triangular-PDF dithering (`±0.5 / 255.0` around final linear-to-output transitions) on smooth dark gradients and subtle glows so 8-bit swapchains never band.
4. **WCAG Contrast Under Foreground Text:** When authoring decorative ambient backdrops (`.decorative = true`), keep luminance contrast behind any overlaid `IG_TOK_FG_PRIMARY` / `IG_TOK_FG_SECONDARY` text `>= 4.5:1` across all 4 built-in themes (Dark & Light) by adapting intensity via `u_time_dpi.w > 0.5` (`is_dark`).

---

## 4. Performance, `0%` Idle CPU & Adaptive GPU Scaling

1. **Zero Idle CPU, Vblank Pacing, `ig_smooth.h` Stream Smoothing & `prefers-reduced-motion`:** Always gate `.on_frame` with `.animate_sig`. On native Wayland, `on_frame` (`u_time_dpi.x`) and `ig_anim_tick()` step strictly once per compositor `wl_surface.frame` vblank timestamp (coalescing external `watch_fd` bursts with zero shader phase jitter). When feeding `10–60 Hz` audio FFT bands or live daemon telemetry into a `144–360 Hz` shader, smooth targets on the CPU with `ig_smooth.h` (`ig_smooth_bank_t` with `packet_interval_sec` inter-packet slewing, exact `O(dt)` `ig_peak_hold_t` gravity, optional `ig_smooth_spatial_3tap`, and wrap-safe monotonic `ig_phase_accum_t` / `ig_phase_step`) — never pass raw integer bursts or write `u_time_dpi.x * speed` (`SH011`). When `.animate_sig` is `false` or `ig_theme_reduced_motion(ctx)` is active (`u_flags.y > 0.5`), `ig_on_frame()` stops firing and the event loop sleeps at **`0%` idle CPU**. Initialize a crisp deterministic rest pose on mount so static frames and `0.0000%` theme roundtrips stay identical.
2. **Bounding Early-Outs, Cheap ALU & Eager Ternary Warning:** Reject pixels outside an effect's influence radius before running trig/exponential loops, keep loop bounds small and compile-time constant, and hoist per-frame invariants to CPU `u_params` instead of recomputing per fragment. Note that GLSL ternary `cond ? a : b` lowers to WGSL `select(b, a, cond)`, which evaluates **both** branches eagerly — use an `if / else` statement whenever guarding expensive math (noise loops, `pow`/`exp`) or avoiding division by zero.
3. **Dynamic Resolution Scaling (DRS):** For expensive full-viewport fragment shaders, enable `ig_shader_set_dynamic_scale(ctx, true, target_fps, min_scale)` or set an explicit multiplier via `ig_shader_set_render_scale(ctx, scale)` (`[0.25..1.0]`). Custom shader passes step down smoothly on integrated/mobile GPUs while UI text and vector chrome remain razor-sharp at native physical DPI.
4. **Runtime GPU Capability Tiering (`ig_gpu_tier_t`):** Read `ig_ctx_gpu_tier(ctx)` on the CPU (`0 = SOFTWARE`, `1 = LOW_POWER`, `2 = FULL`) and pass tier flags via `u_params` or gate `.animate_sig` to reduce sample counts or pause ambient motion gracefully on software/low-power GPUs.

---

## 5. Workbench Live Review (`igni workbench --shader`) & One-Shot Verification

1. **Standalone live shader hot-reload (`igni workbench --shader <path.frag>`):** Launch any `.frag` file directly inside Workbench's native GLSL 450 shader studio without compiling a host app:
   ```bash
   ./bin/igni workbench --shader shaders/my_fx.frag --live
   ```
   Edit GLSL live inside the studio (press `Ctrl+Enter` to compile & run on the spot) or save externally to hot-reload automatically, toggling Dark/Light themes, breakpoints, `100%/125%/150%` zoom, Element Inspector (`Ctrl+Shift+I`), and `--ctl-sock` automation live.
2. **In-app playground or zero-config `.so` hot-reload:** Embed `SHADER_PLAYGROUND` (`IG_SHADER_PLAYGROUND`) for live in-app GLSL 450 editing & compilation across native Vulkan (SPIR-V) and freestanding WASM (WebGPU WGSL + WebGL2 via `ig_shader_transpile_glsl()`), or run `./bin/igni workbench <app> --live` (auto-compiles `shaders/*.frag` and reloads `.so` in `< 2 ms`, preserving route & state).
3. **One-shot portability, temporal-jitter & rendered-pixel contrast gate (zero browser):** Run `./bin/igni shader check --json shaders/*.frag` (0 errors across `SH001..SH011`) and `./bin/igni check <app> --stress-text --screenshots-dir /tmp/chk --json` (verifying 8-frame `30 Hz` step shader temporal-jitter bounds, rendered-pixel foreground contrast over live `IG_SHADER_CANVAS` backdrops in Dark & Light, `0.0000%` roundtrip, `0` steady-cursor flicker, and inspecting the single `/tmp/chk/contact_sheet.png`).
4. **Cross-backend Vulkan / WebGPU / WebGL2 parity (pre-release sign-off):** Build `--wasm --release` via `./bin/igni build <app> --wasm --release` and verify real browser GPU engines with `./bin/igni verify --bin ./bin/<app> --wasm ./site --browser all --require-webgpu` (zero WGSL/GLSL compile warnings, zero console errors, visual parity across Chromium WebGPU, Chromium WebGL2, and Zen Browser).
