# Ignite UI Backend Authoring Guide

Ignite UI's core (`include/igniteui/core/` + `src/core/`, compiled into `libigniteui_core.a`) is **100% pure ISO C11** (`-std=c11 -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes`) with zero OS, windowing, GPU, font, image, or networking dependencies. It builds identically with `gcc`, `clang`, static `musl-gcc` single-TU unity builds (`src/core/iui_core_unity.c`), and freestanding `clang --target=wasm32 -nostdlib`.

Porting Ignite UI to any new platform (SDL3, macOS Metal+Cocoa, Windows D3D12/Vulkan+Win32, Android, or embedded framebuffers) requires implementing ONE clean vtable (`iui_backend_vtable_t`), consuming flat `iui_render_plan_t` command streams, and forwarding OS events into `iui_input_*`.

---

## 1. Implement `iui_backend_vtable_t` (`include/igniteui/core/iui_backend.h`)

Register your platform implementation onto a context with `iui_ctx_set_backend(ctx, &vtable)`:

```c
typedef struct iui_backend_vtable {
    const char *name;
    void       *ud;

    /* Monotonic clock & async worker wake */
    uint64_t (*now_ms)(void *ud);
    double   (*now_ms_f64)(void *ud);
    void     (*wake)(void *ud);

    /* Multi-window & escaping native popup lifecycle */
    bool (*win_create)(void *ud, iui_win_t win, const char *title, float w, float h, float dpi);
    bool (*popup_create)(void *ud, iui_win_t win, iui_win_t parent_win, iui_rect_t anchor, float w, float h);
    void (*win_destroy)(void *ud, iui_win_t win);
    void (*win_set_title)(void *ud, iui_win_t win, const char *title);
    void (*win_set_size)(void *ud, iui_win_t win, float w, float h);
    void (*win_set_route)(void *ud, iui_win_t win, const char *hash, const char *title);

    /* Exact-weight text measurement (logical px; weights 0=400, 1=500, 2=600, 3=700) */
    iui_measure_text_fn   measure_text;
    iui_measure_text_w_fn measure_text_w;

    /* GPU render plan submission & presentation */
    bool (*submit_render_plan)(void *ud, iui_win_t win, const iui_render_plan_t *plan);
    void (*present)(void *ud, iui_win_t win);

    /* System clipboard, desktop font/theme discovery & incremental OS a11y mirror */
    bool (*clipboard_get)(void *ud, iui_str_buf_t *out);
    bool (*clipboard_set)(void *ud, const char *utf8, size_t len);
    iui_theme_loader_fn load_system_theme;
    void (*sync_a11y_changes)(void *ud, const iui_a11y_change_t *changes, uint32_t count);
} iui_backend_vtable_t;
```

- **Exact-Weight Measurement:** Implement `measure_text_w` so layout wrapping, caret hit-testing, and `iui_audit_window()` text-overflow checks match rendered glyph widths identically across regular, medium, semibold, and bold weights.
- **Unified Entry Point (`include/igniteui/core/iui_app.h`):** Export `int iui_app_run(const iui_app_desc_t *desc, int argc, char **argv);` from your backend archive so user applications compile unmodified across every platform with zero `#ifdef` guards.

---

## 2. Consume `iui_render_plan_t` (`include/igniteui/core/iui_render_plan.h`)

On each dirty frame, call:
```c
iui_frame_begin(ctx);
iui_layout_solve(ctx, win);
bool compiled = iui_render_plan_compile(ctx, win, &plan, force);
iui_frame_end(ctx);
```
If `compiled == false`, nothing in `win` is paint- or layout-dirty — skip GPU submission completely (`0%` idle GPU).

### Flat Render Command Stream (`iui_cmd_kind_t`)
| Command | GPU Responsibilities |
| :--- | :--- |
| `IUI_CMD_RECT` | Analytical SDF rounded rectangle + optional crisp border + analytical curved top inner specular rim (`inner_rim`) + solid / linear / radial gradient with 2D Laplacian blue-noise dithering. |
| `IUI_CMD_SHADOW` | Single-quad analytical `erf` Gaussian rounded-box drop shadow (`shadow_ox`, `shadow_oy`, `shadow_blur`, `shadow_spread`). |
| `IUI_CMD_TEXT` | Multi-span rich text (`plan->text_arena`, `plan->spans`) with OLED-safe 4-phase horizontal fractional grayscale glyphs (`0.00..0.75 px`). |
| `IUI_CMD_ICON` / `IUI_CMD_IMAGE` | Crisp vector/atlas icon or image quad (`image_fit`). |
| `IUI_CMD_VECTOR_PATH` | Pre-tessellated 2D vector triangles from `plan->vec_mesh` (`<= 0.12 px` flatness tolerance), rendered with 4× MSAA. |
| `IUI_CMD_BACKDROP_BLUR` | Pooled half/quarter-res Dual Kawase frosted backdrop blur pass clipped to rounded rect, with optional **Carved Thick-Crystal Glass** (`.glass_crystal`, `.glass_bevel_px`: inward curved-bevel refraction, RGB dispersion, Beer-Lambert depth absorption, and energy-conserving Fresnel lip). |
| `IUI_CMD_SHADER` | Custom fragment shader quad (`iui_shader_get_desc`) bound with a locked 512-byte (`32 x vec4`) `std140` UBO (`u_rect_px`, `u_clip_rect`, `u_clip_radii`, `u_radii`, `u_time_dpi`, `u_flags`, `u_theme_bg`, `u_theme_accent`, `u_params[24]`), rendered in 4× MSAA linear `RGBA16F` premultiplied `SRC_OVER` in exact Z-order. |
| `IUI_CMD_CLIP_PUSH` / `IUI_CMD_CLIP_POP` | Hardware scissor + anti-aliased rounded-rect clip stack. |
| `IUI_CMD_LAYER_PUSH` / `IUI_CMD_LAYER_POP` | Subtree 2D affine transform (`iui_affine2d_t`) + group opacity compositing. |

### Optical & Color-Space Parity Requirements
1. **Linear-Light `RGBA16F` Offscreen + 4× MSAA:** Composite premultiplied alpha (`ONE, ONE_MINUS_SRC_ALPHA`) in linear light (`VK_FORMAT_R16G16B16A16_SFLOAT` + `VK_SAMPLE_COUNT_4_BIT` resolve on Vulkan) before final sRGB swapchain resolve.
2. **Physical-Pixel Text Parity Law:** Every backend (Vulkan `iui_text_atlas.c` and WASM `GlyphAtlas`) MUST measure and rasterize text at the exact same rounded physical pixel size (`phys_px = max(8, round(logical_px * scale))`) with dynamic overhang padding so fractional DPI scales (`1.0×`, `1.25×`, `1.5×`, `2.0×`) produce identical wrapping, caret hit-testing, and glyph bounds with zero right-edge clipping. Inline monospace spans in `IUI_PROSE` MUST share `iui_span_font_px()` (`88%` optical scale) and `iui_span_pill_insets()` across layout, hit-testing, Vulkan, and WASM.
3. **OLED 4-Phase CIE $L^*$ Typography:** Rasterize grayscale coverage with `FT_LOAD_TARGET_LIGHT` + stem darkening across 4 horizontal phases, snap glyph quads to integer physical pixels, and apply the continuous CIE $L^*$ foreground-luminance curve (`mix(1 - (1 - cov)^1.95, cov^1.48, Y^(1/3))`) across all shader targets.
4. **Reference Shaders:**
   - **Vulkan SPIR-V (GLSL 450):** `shaders/ui_sdf.{vert,frag}`, `shaders/ui_vector.{vert,frag}`, `shaders/ui_blur.{vert,frag}`, `shaders/ui_shader.vert` (shared custom-shader VS)
   - **WebGPU (WGSL):** `shaders/webgpu/ui_sdf.wgsl`, `ui_vector.wgsl`, `ui_blur.wgsl` (plus host `WGSL_SHADER_VS` prefix in `site/ignite_host.js`)
   - **WebGL2 (GLSL ES 3.00):** `shaders/webgl2/ui_sdf.{vert,frag}`, `ui_vector.{vert,frag}`, `ui_blur.{vert,frag}` (plus host `GLSL_SHADER_VS` prefix in `site/ignite_host.js`)

---

## 3. Thin-Host Law, Event Loop & Input Forwarding (`include/igniteui/core/iui_event.h`)

**Thin-Host / Core-First Law:** Platform hosts (`wayland`, `wasm`, `site/ignite_host.js`) ONLY forward raw OS events and execute pre-computed `iui_render_plan_t` draw commands. **Never duplicate interaction physics** (touch drag slop, rolling-window fling velocity, inertial momentum, axis locking) **or font-size rounding** in JavaScript or platform glue — keep that behavior once in pure C11 core (`src/core/iui_event.c`, `src/core/iui_anim.c`) so `igni` verifies it 100% natively without a browser, Node, or Python.

Forward platform events directly into the retained scene graph (which executes live-geometry Capture → Target → Bubble routing and native touch/fling physics):
- `iui_win_resize(ctx, win, logical_w, logical_h, dpi_scale)`
- `iui_input_pointer_move(ctx, win, lx, ly, now_ms)`
- `iui_input_pointer_down(ctx, win, lx, ly, btn, now_ms)` / `iui_input_pointer_up(...)` (`0` = left, `1` = middle, `2` = right)
- `iui_input_touch_down(ctx, win, touch_id, lx, ly, now_ms)` / `iui_input_touch_move(...)` / `iui_input_touch_up(...)` / `iui_input_touch_cancel(ctx, win, touch_id, now_ms)`
- `iui_input_wheel(ctx, win, lx, ly, dx, dy, now_ms)`
- `iui_input_key(ctx, win, key, mods, pressed, now_ms)`
- `iui_input_text(ctx, win, utf8, now_ms)` / `iui_input_ime_preedit(ctx, win, utf8, cursor, now_ms)`

Each wake iteration drains async/timer/animation and display-rate custom-shader work:
```c
(void)iui_async_drain(ctx);
(void)iui_timers_tick(ctx, now_ms);
bool anim_active = iui_anim_tick(ctx, dt_sec);
bool frame_cbs   = iui_ctx_has_active_frame_cbs(ctx);
if (frame_cbs) iui_ctx_tick_frames(ctx, now_ms_f64);
bool tick_wants  = on_tick ? on_tick(ctx, dt_sec, ud) : false;
```
When `frame_cbs` is true on a live window, arm compositor vblank pacing (`wl_surface_frame` on Wayland, `requestAnimationFrame` in Browser WASM). When `!anim_active && !tick_wants && !frame_cbs`, cancel any pending frame callback and sleep indefinitely (`poll(..., -1)`) at **0% idle CPU / 0% idle GPU** until the next OS event, `timerfd` deadline (`iui_timers_next_deadline_ms`), or async worker `wake()` pulse. In headless `--ctl-sock` mode, `iui_ctx_tick_frames()` advances deterministically only on `ctl tick <ms>`.

---

## 4. Runtime GPU Tiering, Native Route History & WebAssembly Mobile Parity

### 4.1 Runtime GPU Capability Tiering (`include/igniteui/core/iui_types.h`, `iui_theme.h`)
Backends classify the active GPU at initialization and monitor sustained frame times to scale optical passes gracefully across software renderers, low-power iGPUs, and full hardware GPUs:
- **Tiers (`iui_gpu_tier_t`):**
  - `IUI_GPU_TIER_SOFTWARE` (`0`) — CPU software adapters (`SwiftShader`, `llvmpipe`, `Lavapipe`, fallback contexts): drops to crisp `1×` MSAA, replaces expensive multi-pass backdrop blur with stepped tonal glass, and pauses ambient shader backdrops at rest (`0%` idle CPU).
  - `IUI_GPU_TIER_LOW_POWER` (`1`) — Constrained iGPUs or devices tripping the sustained slow-frame watchdog: trims optional blur/ambient passes while preserving full typography, contrast, and interaction speed.
  - `IUI_GPU_TIER_FULL` (`2`) — Full hardware GPU meeting frame budget (4× MSAA `RGBA16F`, Dual Kawase crystal glass, live `IUI_SHADER_CANVAS`).
- **Core API:** Call `iui_ctx_set_gpu_tier(ctx, tier)` from the backend on adapter probe or frame-time downgrade; apps and render planning read `iui_ctx_gpu_tier(ctx)`, `iui_gpu_tier_name(tier)`, or subscribe reactively via `iui_gpu_tier_signal(ctx)`.

### 4.2 Native Route History Navigation (`include/igniteui/core/iui_app.h`)
Ignite UI provides a built-in pure-C11 64-entry route history stack (`iui_history_t`) with reactive `iui_ctx_history_can_back_sig(ctx)` and `iui_ctx_history_can_forward_sig(ctx)` signals:
- **Core Helpers:** `iui_ctx_history_push()`, `iui_ctx_history_back()`, `iui_ctx_history_forward()`, `iui_ctx_history_current()`.
- **Platform Input Parity:** Native Linux Wayland wires `Alt+Left`/`Alt+Right` keyboard shortcuts and mouse side buttons (`BTN_SIDE` / `BTN_EXTRA`) directly into route back/forward; WebAssembly unifies seamlessly with browser `window.history` and URL hash routing via `win_set_route()`.

### 4.3 Mobile Web Shell Contract & Zero-`glslc` WebAssembly Builds
- **Mobile Web Shell Contract (mechanically enforced by `igni doctor --check-drift`):**
  - `site/index.html` sizes the root stage with dynamic `100dvh` (never static `100vh`, which clips mobile bottoms behind OS toolbars) and locks `overscroll-behavior: none` to prevent browser pull-to-refresh bounce.
  - `site/ignite_host.js` tracks `window.visualViewport` resize events for mobile address bars and virtual keyboards, sets `touch-action: none` on the canvas, forwards raw touch events directly into C11 core (`iui_input_touch_down/move/up/cancel`) with zero duplicated JS momentum physics, matches `GlyphAtlas.measureRun` to `getRun` physical-pixel rounding (`phys_px = max(8, round(logical_px * scale))`), and bridges focused text inputs to an accessible off-screen `<textarea>` virtual keyboard + IME proxy alongside the WAI-ARIA DOM mirror.
- **Zero-`glslc` WebAssembly Builds (`make wasm-site` / `make wasm`):** Embedded SPIR-V payloads are backend-guarded so `make wasm-site` and `make wasm` require **only `clang` + `wasm-ld`/`rust-lld`** (zero `glslc`, zero Vulkan SDK, zero Wayland headers, zero Emscripten, zero Node/npm), copying pure-text `shaders/webgpu/*.wgsl` and `shaders/webgl2/*.{vert,frag}` directly into `site/shaders/`.

---

## 5. Reference Implementations & Zero-Browser Agent CLI Contract

Every desktop backend should wire the standard agent-native CLI flags (`--size WxH`, `--font-size N`, `--theme dark|light`, `--dpi S`, `--route HASH`, `--headless`, `--audit-json`, `--dump-tree`, `--trace-json`, `--render-png PATH`, `--ctl-sock PATH`) so `igni verify` (including `--dpi 1.0,1.25,1.5` and `--wasm <site_dir>` for pure-C11 Native-vs-Browser geometry/DPR/MAE/runtime parity), `igni audit`, and `igni ctl` (including `dpi <scale>`, `touch-tap`, and `touch-swipe`) validate every app in pure C11 with zero Node or Python.

- **Native Linux Wayland + Vulkan:** `src/backends/wayland/iui_wayland.c`, `src/backends/vulkan/iui_vk.c`, `src/backends/vulkan/iui_text_atlas.c`
- **Freestanding WASM + WebGPU/WebGL2:** `src/backends/wasm/iui_wasm.c`, `src/backends/wasm/wasm_libc.c`, `site/ignite_host.js`, `site/index.html`
