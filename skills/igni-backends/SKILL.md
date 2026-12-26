---
name: igni-backends
description: >-
  Systems engineering guide for Igni platform & GPU backends: Thin-Host / Core-First
  Law, ig_backend_vtable_t, ig_render_plan_t, linear RGBA16F compositing, 4x MSAA,
  Physical-Pixel Text Parity & spacing-locked 4-phase CIE L* LCD/OLED subpixel shaders,
  custom IG_CMD_SHADER pipelines, runtime GPU tiering, live mid-session Wayland
  dmabuf main_device VkDevice hot-swapping, opt-in POSIX ig_channel_posix.h, native
  route history, Wayland+Vulkan, Freestanding WASM (WebGPU/WebGL2 + Mobile Web Shell
  contract), and porting to macOS (Metal) or Windows (D3D12/Vulkan).
---

# Igni Backend Authoring Skill

`include/igni/core/` and `src/core/` (`libigni_core.a`) are **100% pure ISO C11** with zero OS, POSIX, windowing, GPU, font, image, or networking headers. Every platform and GPU backend plugs into `ig_ctx_t` through ONE clean vtable (`ig_backend_vtable_t` in `include/igni/core/ig_backend.h`) and consumes flat `ig_render_plan_t` command streams.

---

## 1. Core Isolation & Thin-Host / Core-First Law (Mechanically Enforced)

- `src/core/` compiles with `-std=c11 -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes` under:
  1. `gcc` & `clang`
  2. Static `musl-gcc` single-TU unity build (`src/core/ig_core_unity.c`)
  3. Freestanding `clang --target=wasm32 -nostdlib -ffreestanding`
- **Thin-Host Law:** Platform hosts (`wayland`, `wasm`, `site/igni_host.js`) ONLY forward raw OS events (`ig_input_pointer_*`, `ig_input_pointer_cancel`, `ig_input_touch_down/move/up/cancel`, `ig_input_wheel_v120`, `ig_input_key_ex`, `ig_input_text`, `ig_input_ime_preedit`, `ig_input_ime_delete_surrounding`, `ig_win_resize`) and execute pre-computed draw commands. **NEVER duplicate interaction physics** (touch drag slop, rolling-window fling velocity, inertial momentum, axis locking, discrete/smooth wheel stepping in `ig_gesture.h`) **or font-size rounding** in JavaScript or platform glue — keep that behavior once in core C11 so `igni` verifies it 100% natively with zero browser, zero Node, and zero Python.
- Never leak OS/GPU types into `include/igni/core/`. All platform capabilities flow through `ig_backend_vtable_t`:
  - **Clock & Wake:** `now_ms`, `now_ms_f64`, `wake` (wakes sleeping event loop from worker threads via `eventfd`/microtask).
  - **Window & Escaping Popups:** `win_create`, `popup_create`, `win_destroy`, `win_set_title`, `win_set_size`, `win_set_route`.
  - **Exact-Weight & Editorial Typography:** `measure_text`, `measure_text_w` (weights `0=400`, `1=500`, `2=600`, `3=700`), `ig_layout_set_measurer_ex()` (OpenType `tnum` tabular numerals + `letter_spacing_em`), and `ig_layout_set_font_metrics()` (ascent/descent ratios for `IG_ALIGN_BASELINE`) so word-wrap, `IG_ARC_TEXT`, and audit geometry match rendered glyphs identically.
  - **Render Plan Submission:** `submit_render_plan(ud, win, plan)` + `present(ud, win)`.
  - **System Integration:** `clipboard_get`, `clipboard_set`, `open_url`, `load_system_theme`, `sync_a11y_changes` (AT-SPI2 / ARIA incremental mirror).
  - **Routing & Lazy WASM Chunks:** `router_sync_url` (Hash/History URL & title sync), `chunk_prefetch` (hover-prefetch side `.wasm` modules), `chunk_request` (resolve/load lazy route chunk entry point), and optional `compile_glsl_spv` (native GLSL 450 → SPIR-V live playground hook).

---

## 2. Linear-Light GPU Pipeline Contract (`ig_render_plan_t`)

`ig_render_plan_compile(ctx, win, plan, force)` emits a flat zero-churn stream of `ig_render_cmd_t` records:
- `IG_CMD_RECT` (solid, linear gradient, radial gradient + blue-noise dither, analytical SDF rounded rect + crisp border + curved top `inner_rim` specular highlight)
- `IG_CMD_SHADOW` (single-quad analytical `erf` rounded-box Gaussian shadow)
- `IG_CMD_TEXT` (multi-span rich text, inline pill-backed spans via `ig_span_font_px` / `ig_span_pill_insets`, 4-phase horizontal subpixel glyphs)
- `IG_CMD_ICON` / `IG_CMD_IMAGE`
- `IG_CMD_VECTOR_PATH` (pre-tessellated triangles in `plan->vec_mesh` at `<= 0.12 px` flatness tolerance, including viewBox-scaled `IG_STROKE_VIEWBOX` icons and immediate `IG_CANVAS_2D` painter geometry)
- `IG_CMD_BACKDROP_BLUR` (pooled half/quarter-res Dual Kawase blur pass + optional Carved Thick-Crystal Glass)
- `IG_CMD_SHADER` (custom fragment shader quad bound with a locked 512-byte `std140` UBO + dual `u_image` / `u_image_b` GPU textures across SPIR-V, WGSL, and GLSL ES 3.00)
- `IG_CMD_CLIP_PUSH` / `IG_CMD_CLIP_POP` (anti-aliased rounded-rect clipping)
- `IG_CMD_LAYER_PUSH` / `IG_CMD_LAYER_POP` (2D affine transform + group opacity layer)

### Non-Negotiable Optical & Color-Space Laws
1. **Linear-Light `RGBA16F` Offscreen + 4× MSAA:** Blend all UI geometry, gradients, shadows, vectors, and glyphs in linear light (`VK_FORMAT_R16G16B16A16_SFLOAT` + `VK_SAMPLE_COUNT_4_BIT` resolve on Vulkan; matching linear conversion in WebGPU WGSL & WebGL2 GLSL ES 3.00) using premultiplied alpha (`ONE, ONE_MINUS_SRC_ALPHA`).
2. **Physical-Pixel Text Parity Law:** Every backend (Vulkan `ig_text_atlas.c` and WASM `GlyphAtlas`) MUST measure and rasterize text at the exact same rounded physical pixel size (`phys_px = max(8, round(logical_px * scale))`) with dynamic overhang padding so fractional DPI scales (`1.25×`, `1.5×`) wrap, hit-test, and rasterize identically with zero glyph clipping. Inline monospace spans inside `IG_PROSE` use `ig_span_font_px()` (`88%` optical scale) and `ig_span_pill_insets()` identically across layout, hit-testing, Vulkan, and WASM.
3. **Spacing-Locked 4-Phase Vertical-Hinted Typography & Auto Per-Monitor Subpixel Engine (`ig_theme_set_subpixel_policy`):**
   - Always rasterize glyphs with vertical-only Y stem hinting (`FT_LOAD_TARGET_LIGHT` / `FT_LOAD_TARGET_LCD`) + FreeType stem darkening + 4-phase (`0.25 px`) subpixel X positioning + screen-pixel texel locking inside translated layers (`0.0000 px` horizontal kerning/layout distortion, `0` layout passes on policy switch).
   - Resolve `plan->subpixel_policy` (`IG_SUBPIXEL_AUTO` default) per monitor via Wayland `wl_output` + `wl_surface` enter/leave: enable 3× horizontal linear-light RGB/BGR subpixel AA (`FT_LCD_FILTER_DEFAULT` + Vulkan `dualSrcBlend`) on opaque standard-DPI (`< 2.0×`, `< 175 PPI`) unrotated stripe LCD monitors, and automatically render pure `0 LSB` 8-bit grayscale on OLEDs (`WL_OUTPUT_SUBPIXEL_NONE` / `"OLED"`), `2×+` HiDPI, rotated displays, rotated/arched text (`IG_ARC_TEXT`), translucent layer-shell surfaces, and Browser WASM (explicit overrides: `IG_SUBPIXEL_GRAYSCALE`, `IG_SUBPIXEL_RGB`, `IG_SUBPIXEL_BGR`).
   - Apply the unified DPI/size-calibrated continuous CIE $L^*$ dual-envelope foreground-luminance curve modulated by `UiQuad.params.y` (`sharp` in `[0..1]`, `exp_dark = mix(1.95, 2.18, sharp)`, `exp_light = mix(1.48, 1.16, sharp)`) identically across GLSL 450 (both grayscale `kind == 1` and 3× LCD `kind == 6`), WGSL, and GLSL ES 3.00 so stroke weight stays crisp and uniform across Dark, Light, and syntax colors.
4. **True `0%` Idle CPU, `0 MiB` Idle dGPU VRAM & Runtime GPU Tiering:** Sleep indefinitely in `poll()` / browser RAF when `ig_anim_tick()`, timers, `ig_ctx_has_active_frame_cbs()`, and `on_tick` return `false`. Classify the active adapter via `ig_ctx_set_gpu_tier(ctx, IG_GPU_TIER_SOFTWARE | LOW_POWER | FULL)` (with a sustained frame-time watchdog) so software and low-power GPUs automatically scale optical passes cleanly without blur thrash.

---

## 3. Reference Backends, Mobile Web Shell & Porting Checklist

- **Native Linux (`src/backends/wayland/` + `src/backends/vulkan/` + `include/igni/backends/ig_{asset_load,channel_posix}.h`):**
  - Wayland (`xdg_toplevel`, escaping `xdg_popup` + `xdg_positioner`, `wlr-layer-shell-unstable-v1` & `ext-session-lock-v1`, `fit_content_h`/`fit_content_w` auto-sizing via `ig_layout_measure_win_content()`, vblank-locked `wl_surface.frame` pacing coalescing external `watch_fd` bursts, `wl_pointer.axis_value120` via `ig_input_wheel_v120()`, `wp_viewporter`, `wp_fractional_scale_v1`, `wp_cursor_shape_v1`, `zwp_text_input_v3` IME anchored live to `ig_win_focused_ime_rect()` with `ig_input_ime_delete_surrounding()`, `wl_data_device` clipboard & file drop, `xkbcommon` `IG_KEY_CHAR` + `ig_input_key_ex()`, `ig_input_pointer_cancel()`, `Alt+Left`/`Alt+Right` + `BTN_SIDE`/`BTN_EXTRA` route history via `ig_ctx_history_*`, `timerfd`/`eventfd` poll loop).
  - **Live Mid-Session Wayland `main_device` GPU Hot-Swapping:** Keeps `zwp_linux_dmabuf_feedback_v1` open across the session; when the compositor broadcasts a new `main_device` DRM node (e.g., docking/undocking hybrid iGPU↔dGPU), the backend safely drains in-flight frames, recreates `VkDevice`, descriptor pools, pipelines, glyph atlases, re-uploads live `ig_image_t` handles from a compact CPU RGBA8 shadow table, and rebuilds all active swapchains (`ig_wl_backend_migrate_to_drm_dev()` / `ig_vk_migrate_to_drm_dev()`, rolling back cleanly on failure) with zero lost UI state.
  - **Opt-In Native Non-Blocking POSIX Wire Adapter (`include/igni/backends/ig_channel_posix.h`):** Zero bytes in `libigni_core.a` or WASM; connects `ig_channel_t` to non-blocking `AF_UNIX` sockets or FDs (`ig_channel_posix_attach_unix`/`attach_fd`, `ig_channel_posix_pump` wired to `ig_wl_backend_add_fd`), loads trace files (`ig_channel_replay_load_file`), and provides `ig_channel_posix_connect_or_replay()` so live desktop apps and offline replays share one identical codepath.
  - Vulkan (`shaders/ui_sdf.{vert,frag}`, `ui_vector.{vert,frag}`, `ui_blur.{vert,frag}`, `ui_shader.vert` + FreeType2/HarfBuzz/Fontconfig `ig_text_atlas.c` with multi-font script fallback & dedicated RGBA8 Color Emoji atlas + opt-in theme-aware SVG & Fontconfig PUA loader in `include/igni/backends/ig_asset_load.h`, `0 B` in `libigni_core`).
  - Standard agent CLI flags (`--size`, `--font-size`, `--theme`, `--dpi`, `--route`, `--headless`, `--audit-json`, `--dump-tree`, `--trace-json`, `--render-png`, `--ctl-sock`).
- **Freestanding WASM (`src/backends/wasm/` + `site/igni_host.js` + `site/index.html`):**
  - Compiles with `clang --target=wasm32 -nostdlib` + `wasm-ld`/`rust-lld` — **zero `glslc`, zero Vulkan/Wayland headers, zero Emscripten, zero Node/npm**. Build apps incrementally with `igni build <app> --wasm` (~0.22 s incremental `-O0` dev builds with automatic `chunks/*.c` splitting and import-driven exports; add `--release` for `-Oz -flto` + `wasm-opt`).
  - WebGPU (`shaders/webgpu/*.wgsl`) primary with readback-probed unconditional WebGL2 (`shaders/webgl2/*.{vert,frag}`) fallback.
  - **Mobile Web Shell Contract (mechanically verified by `igni doctor --wasm <site_dir>`):** `site/index.html` uses dynamic `100dvh` (never static `100vh`) and `overscroll-behavior: none`; `site/igni_host.js` tracks `visualViewport` resizes for mobile address bars and virtual keyboards, sets `touch-action: none`, forwards raw touch events directly to C11 core (`ig_input_touch_down/move/up/cancel`) with zero duplicated JS momentum loops, keeps `GlyphAtlas.measureRun` locked to `getRun` physical-pixel rounding, and bridges focused text inputs to an accessible `<textarea>` virtual keyboard + IME proxy alongside the WAI-ARIA DOM mirror.
- **Porting to macOS (Metal+Cocoa) / Windows (D3D12/Vulkan+Win32) / SDL3:**
  1. Orient quickly with `./bin/igni index src/backends --json` and `./bin/igni index outline include/igni/core/ig_backend.h --json`, then implement `ig_backend_vtable_t` and `ig_app_run(const ig_app_desc_t *, int, char **)`.
  2. Forward raw OS events directly to `ig_input_pointer_*`, `ig_input_touch_down/move/up/cancel`, `ig_input_wheel`, `ig_input_key`, `ig_input_text`, `ig_input_ime_preedit`, and `ig_win_resize` (never duplicate touch/scroll physics in platform glue).
  3. Port the 3 tiny shader pairs (`ui_sdf`, `ui_vector`, `ui_blur`) preserving exact CIE $L^*$ glyph math, `erf` shadows, rounded-rect AA clipping, and `phys_px = max(8, round(logical_px * scale))` text parity.
  4. Verify in one shot with `./bin/igni check <app> --stress-text --screenshots-dir /tmp/chk --json` (inspecting `/tmp/chk/contact_sheet.png`, `0.0000%` Dark↔Light roundtrip, `0` steady-cursor flicker), plus fractional-DPI sweeps (`igni verify --dpi 1.0,1.25,1.5`), native touch (`igni ctl touch-swipe`), and `./bin/igni doctor --wasm ./site --json`.
