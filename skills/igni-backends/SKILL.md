---
name: igni-backends
description: Core isolation law, ig_backend_vtable_t, linear RGBA16F 4x MSAA + 4-phase LCD/OLED text parity, Wayland+Vulkan hot-swap, WASM shell, and opt-in native adapters.
---

# Igni Platform & GPU Backends

## 1. Core Isolation & Thin-Host Law
- `include/igni/core/` and `src/core/` (`libigni_core.a`) are **100% freestanding ISO C11** (`0` OS, POSIX, GPU, font, or image headers; compiles under `gcc`, `clang`, `musl-gcc`, and `clang --target=wasm32 -nostdlib`).
- **Thin-Host Law:** Backends implement `ig_backend_vtable_t` (`include/igni/core/ig_backend.h`), forward raw OS input (`ig_input_pointer_*`, `ig_input_touch_*`, `ig_input_wheel_v120`, `ig_input_key_ex`, `ig_input_text`, `ig_input_ime_*`, `ig_win_resize`), and execute flat `ig_render_plan_t` command streams. Never duplicate scroll/touch physics (`ig_gesture.h`) or glyph size rounding (`phys_px = max(8, round(logical_px * scale))`) in host glue.

## 2. Optical & Pacing Contract (`ig_render_plan_t`)
- **Linear `RGBA16F` + 4× MSAA:** Premultiplied linear-light blending (`ONE, ONE_MINUS_SRC_ALPHA`) for SDF rects/rims, analytical `erf` shadows, `<= 0.12 px` 2D vectors, Dual Kawase frosted glass, and `512 B`-UBO custom shaders.
- **Spacing-Locked 4-Phase CIE $L^*$ Typography:** Vertical-only stem hinting + `0.25 px` X phases (`0.0000 px` kerning drift). `IG_SUBPIXEL_AUTO` enables 3× RGB/BGR `dualSrcBlend` on opaque `< 2x` `< 175 PPI` unrotated stripe LCDs and `0 LSB` grayscale on OLEDs, HiDPI, translucent layer-shell surfaces, rotated/`ARC_TEXT`, and WASM.
- **`0%` Idle CPU & Live Wayland GPU Hot-Swap:** Sleep indefinitely in `poll()` / RAF when animations, timers, and `on_frame` are idle. Wayland keeps `zwp_linux_dmabuf_feedback_v1` open and migrates `VkDevice`, pipelines, glyph atlases, and `ig_image_t` RGBA8 shadows live on mid-session `main_device` changes (`fit_content_h`/`fit_content_w` auto-sizes layer-shell popouts via `ig_layout_measure_win_content`).

## 3. Opt-In Native Headers (`0 B` in `libigni_core` / WASM) & Web Shell
- `<igni/backends/ig_channel_posix.h>`: Non-blocking `AF_UNIX`/FD transport + `ig_channel_posix_connect_or_replay()` single-codepath trace fallback.
- `<igni/backends/ig_image_load.h>`: Sync/async PNG/JPEG/WebP loaders (`ig_image_load_url_async` offloads both local file paths and HTTP/HTTPS URLs to a non-blocking worker pool + `$XDG_CACHE_HOME` SHA-256 cache on Linux; `createImageBitmap` on WASM; pass `IG_IMAGE_MIPMAP` for blurred backdrops) + `ig_image_extract_accent` / `ig_image_last_accent`.
- `<igni/backends/ig_asset_load.h>`: Pure-C11 theme-adapting SVG rasterizer (`ig_svg_load_*`) + Fontconfig glyph coverage probes.
- **Workbench module lifecycle:** Only `on_init` owns persistent callbacks. Its image lives with state across same-size reloads. `on_reload`, `on_mount`, `on_tick` and `on_route` own mount-scoped work. Stop and join producers in `on_unmount`; do not retain their pointers in state. `on_destroy` runs on state-size change or shutdown.
- **Mobile Web Shell (`igni doctor --wasm <site_dir>`):** `100dvh` (never `100vh`), `visualViewport` tracking, `overscroll-behavior: none`, `touch-action: none`, and lazy `igni_{webgpu,webgl2,web_os}.js`.
