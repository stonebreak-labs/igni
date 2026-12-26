# Igni Backend Authoring Guide

Igni's core (`include/igni/core/` + `src/core/`, compiled into `libigni_core.a`) is **100% pure ISO C11** (`-std=c11 -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes`) with zero OS, windowing, GPU, font, image, or networking dependencies. It builds identically with `gcc`, `clang`, static `musl-gcc` single-TU unity builds (`src/core/ig_core_unity.c`), and freestanding `clang --target=wasm32 -nostdlib`.

Porting Igni to any new platform (SDL3, macOS Metal+Cocoa, Windows D3D12/Vulkan+Win32, Android, or embedded framebuffers) requires implementing ONE clean vtable (`ig_backend_vtable_t`), consuming flat `ig_render_plan_t` command streams, and forwarding OS events into `ig_input_*`.

---

## 1. Implement `ig_backend_vtable_t` (`include/igni/core/ig_backend.h`)

Register your platform implementation onto a context with `ig_ctx_set_backend(ctx, &vtable)`:

```c
typedef struct ig_backend_vtable {
    const char *name;
    void       *ud;

    /* Monotonic clock & async worker wake */
    uint64_t (*now_ms)(void *ud);
    double   (*now_ms_f64)(void *ud);
    void     (*wake)(void *ud);

    /* Multi-window & escaping native popup lifecycle */
    bool (*win_create)(void *ud, ig_win_t win, const char *title, float w, float h, float dpi);
    bool (*popup_create)(void *ud, ig_win_t win, ig_win_t parent_win, ig_rect_t anchor, float w, float h);
    void (*win_destroy)(void *ud, ig_win_t win);
    void (*win_set_title)(void *ud, ig_win_t win, const char *title);
    void (*win_set_size)(void *ud, ig_win_t win, float w, float h);
    void (*win_set_route)(void *ud, ig_win_t win, const char *hash, const char *title);

    /* Exact-weight text measurement (logical px; weights 0=400, 1=500, 2=600, 3=700) */
    ig_measure_text_fn   measure_text;
    ig_measure_text_w_fn measure_text_w;

    /* GPU render plan submission & presentation */
    bool (*submit_render_plan)(void *ud, ig_win_t win, const ig_render_plan_t *plan);
    void (*present)(void *ud, ig_win_t win);

    /* System clipboard, desktop font/theme discovery & incremental OS a11y mirror */
    bool (*clipboard_get)(void *ud, ig_str_buf_t *out);
    bool (*clipboard_set)(void *ud, const char *utf8, size_t len);
    ig_theme_loader_fn load_system_theme;
    void (*sync_a11y_changes)(void *ud, const ig_a11y_change_t *changes, uint32_t count);

    /* Optional router URL sync (Hash or History mode) & lazy WASM route chunk loader */
    void (*router_sync_url)(void *ud, ig_win_t win, const char *url_path,
                            const char *title, uint8_t mode, bool replace);
    void (*chunk_prefetch)(void *ud, const char *chunk, const char *entry);
    bool (*chunk_request)(void *ud, const char *chunk, const char *entry, ig_mount_fn *out_fn);
} ig_backend_vtable_t;
```

- **Exact-Weight & Editorial Measurement:** Implement `measure_text_w`, `ig_layout_set_measurer_ex()` (OpenType `tnum` tabular numerals + `letter_spacing_em`), and `ig_layout_set_font_metrics()` (ascent/descent ratios for `IG_ALIGN_BASELINE`) so layout wrapping, `IG_ARC_TEXT`, caret hit-testing, and `ig_audit_window()` text-overflow checks match rendered glyph widths identically across regular, medium, semibold, and bold weights.
- **Unified Entry Point (`include/igni/core/ig_app.h`):** Export `int ig_app_run(const ig_app_desc_t *desc, int argc, char **argv);` from your backend archive so user applications compile unmodified across every platform with zero `#ifdef` guards.

---

## 2. Consume `ig_render_plan_t` (`include/igni/core/ig_render_plan.h`)

On each dirty frame, call:
```c
ig_frame_begin(ctx);
ig_layout_solve(ctx, win);
bool compiled = ig_render_plan_compile(ctx, win, &plan, force);
ig_frame_end(ctx);
```
If `compiled == false`, nothing in `win` is paint- or layout-dirty — skip GPU submission completely (`0%` idle GPU).

### Flat Render Command Stream (`ig_cmd_kind_t`)
| Command | GPU Responsibilities |
| :--- | :--- |
| `IG_CMD_RECT` | Analytical SDF rounded rectangle + optional crisp border + analytical curved top inner specular rim (`inner_rim`) + solid / linear / radial gradient with 2D Laplacian blue-noise dithering. |
| `IG_CMD_SHADOW` | Single-quad analytical `erf` Gaussian rounded-box drop shadow (`shadow_ox`, `shadow_oy`, `shadow_blur`, `shadow_spread`). |
| `IG_CMD_TEXT` | Multi-span rich text (`plan->text_arena`, `plan->spans`) with spacing-locked 4-phase (`0.00..0.75 px`) vertical-hinted glyphs, automatic per-monitor 3× linear-light RGB/BGR LCD subpixel AA (`dualSrcBlend`), and `0 LSB` OLED/HiDPI/translucent grayscale (`plan->subpixel_policy`). |
| `IG_CMD_ICON` / `IG_CMD_IMAGE` | Crisp vector/atlas icon or image quad (`image_fit`). |
| `IG_CMD_VECTOR_PATH` | Pre-tessellated 2D vector triangles from `plan->vec_mesh` (`<= 0.12 px` flatness tolerance), rendered with 4× MSAA. |
| `IG_CMD_BACKDROP_BLUR` | Pooled half/quarter-res Dual Kawase frosted backdrop blur pass clipped to rounded rect, with optional **Carved Thick-Crystal Glass** (`.glass_crystal`, `.glass_bevel_px`: inward curved-bevel refraction, RGB dispersion, Beer-Lambert depth absorption, and energy-conserving Fresnel lip). |
| `IG_CMD_SHADER` | Custom fragment shader quad (`ig_shader_get_desc`) bound with a locked 512-byte (`32 x vec4`) `std140` UBO (`u_rect_px`, `u_clip_rect`, `u_clip_radii`, `u_radii`, `u_time_dpi`, `u_flags`, `u_theme_bg`, `u_theme_accent`, `u_params[24]`), rendered in 4× MSAA linear `RGBA16F` premultiplied `SRC_OVER` in exact Z-order. |
| `IG_CMD_CLIP_PUSH` / `IG_CMD_CLIP_POP` | Hardware scissor + anti-aliased rounded-rect clip stack. |
| `IG_CMD_LAYER_PUSH` / `IG_CMD_LAYER_POP` | Subtree 2D affine transform (`ig_affine2d_t`) + group opacity compositing. |

### Optical & Color-Space Parity Requirements
1. **Linear-Light `RGBA16F` Offscreen + 4× MSAA:** Composite premultiplied alpha (`ONE, ONE_MINUS_SRC_ALPHA`) in linear light (`VK_FORMAT_R16G16B16A16_SFLOAT` + `VK_SAMPLE_COUNT_4_BIT` resolve on Vulkan) before final sRGB swapchain resolve.
2. **Physical-Pixel Text Parity Law:** Every backend (Vulkan `ig_text_atlas.c` and WASM `GlyphAtlas`) MUST measure and rasterize text at the exact same rounded physical pixel size (`phys_px = max(8, round(logical_px * scale))`) with dynamic overhang padding so fractional DPI scales (`1.0×`, `1.25×`, `1.5×`, `2.0×`) produce identical wrapping, caret hit-testing, and glyph bounds with zero right-edge clipping. Inline monospace spans in `IG_PROSE` MUST share `ig_span_font_px()` (`88%` optical scale) and `ig_span_pill_insets()` across layout, hit-testing, Vulkan, and WASM.
3. **Spacing-Locked 4-Phase Vertical-Hinted Typography & Per-Monitor Subpixel Policy (`ig_theme_set_subpixel_policy`):** Always rasterize with vertical-only Y stem hinting (`FT_LOAD_TARGET_LIGHT` / `FT_LOAD_TARGET_LCD`) + 4-phase (`0.25 px`) subpixel X positioning + screen-pixel texel locking inside translated layers (`0.0000 px` horizontal kerning/layout distortion, `0` layout passes on switch) + unified DPI/size-calibrated linear-light CIE $L^*$ dual-envelope coverage (`exp_dark = mix(1.95, 2.18, sharp)`, `exp_light = mix(1.48, 1.16, sharp)`) across Vulkan, WebGPU WGSL, and WebGL2. Under `IG_SUBPIXEL_AUTO` (default), Wayland `wl_output` + `wl_surface` enter/leave automatically selects 3× horizontal linear-light RGB/BGR LCD subpixel AA (`FT_LCD_FILTER_DEFAULT` + Vulkan `dualSrcBlend`) on opaque standard-DPI (`< 2.0×`, `< 175 PPI`) unrotated stripe LCDs, and pure `0 LSB` grayscale on OLEDs (`WL_OUTPUT_SUBPIXEL_NONE` / `"OLED"`), `2×+` HiDPI, rotated displays, rotated/arched text (`IG_ARC_TEXT`), translucent layer-shell surfaces, and Browser WASM (explicit overrides: `IG_SUBPIXEL_GRAYSCALE`, `IG_SUBPIXEL_RGB`, `IG_SUBPIXEL_BGR`).
4. **Reference Shaders:**
   - **Vulkan SPIR-V (GLSL 450):** `shaders/ui_sdf.{vert,frag}`, `shaders/ui_vector.{vert,frag}`, `shaders/ui_blur.{vert,frag}`, `shaders/ui_shader.vert` (shared custom-shader VS)
   - **WebGPU (WGSL):** `shaders/webgpu/ui_sdf.wgsl`, `ui_vector.wgsl`, `ui_blur.wgsl` (plus host `WGSL_SHADER_VS` prefix in `site/igni_webgpu.js`)
   - **WebGL2 (GLSL ES 3.00):** `shaders/webgl2/ui_sdf.{vert,frag}`, `ui_vector.{vert,frag}`, `ui_blur.{vert,frag}` (plus host `GLSL_SHADER_VS` prefix in `site/igni_webgl2.js`)

---

## 3. Thin-Host Law, Event Loop & Input Forwarding (`include/igni/core/ig_event.h`)

**Thin-Host / Core-First Law:** Platform hosts (`wayland`, `wasm`, `site/igni_host.js`) ONLY forward raw OS events and execute pre-computed `ig_render_plan_t` draw commands. **Never duplicate interaction physics** (touch drag slop, rolling-window fling velocity, inertial momentum, axis locking) **or font-size rounding** in JavaScript or platform glue — keep that behavior once in pure C11 core (`src/core/ig_event.c`, `src/core/ig_anim.c`) so `igni` verifies it 100% natively without a browser, Node, or Python.

Forward platform events directly into the retained scene graph (which executes live-geometry Capture → Target → Bubble routing and native touch/fling physics):
- `ig_win_resize(ctx, win, logical_w, logical_h, dpi_scale)`
- `ig_input_pointer_move(ctx, win, lx, ly, now_ms)`
- `ig_input_pointer_down(ctx, win, lx, ly, btn, now_ms)` / `ig_input_pointer_up(...)` (`0` = left, `1` = middle, `2` = right) / `ig_input_pointer_cancel(ctx, win)`
- `ig_input_touch_down(ctx, win, touch_id, lx, ly, now_ms)` / `ig_input_touch_move(...)` / `ig_input_touch_up(...)` / `ig_input_touch_cancel(ctx, win, touch_id, now_ms)`
- `ig_input_wheel(ctx, win, lx, ly, dx, dy, now_ms)` / `ig_input_wheel_v120(...)` (Wayland `axis_value120` discrete notches + smooth touchpad pixels feeding `ev->wheel_steps` & `ig_gesture.h`)
- `ig_input_key(ctx, win, key, mods, pressed, now_ms)` / `ig_input_key_ex(..., utf8_text, now_ms)` (`IG_KEY_CHAR` normalization)
- `ig_input_text(ctx, win, utf8, now_ms)` / `ig_input_ime_preedit(ctx, win, utf8, cursor, now_ms)` / `ig_input_ime_delete_surrounding(ctx, win, before, after, now_ms)` (anchored live to `ig_win_focused_ime_rect()`)

Each wake iteration drains async/timer/animation and display-rate custom-shader work:
```c
(void)ig_async_drain(ctx);
(void)ig_timers_tick(ctx, now_ms);
bool anim_active = ig_anim_tick(ctx, dt_sec);
bool frame_cbs   = ig_ctx_has_active_frame_cbs(ctx);
if (frame_cbs) ig_ctx_tick_frames(ctx, now_ms_f64);
bool tick_wants  = on_tick ? on_tick(ctx, dt_sec, ud) : false;
```
When `frame_cbs` is true on a live window, arm compositor vblank pacing (`wl_surface_frame` on Wayland, `requestAnimationFrame` in Browser WASM). When `!anim_active && !tick_wants && !frame_cbs`, cancel any pending frame callback and sleep indefinitely (`poll(..., -1)`) at **0% idle CPU / 0% idle GPU** until the next OS event, `timerfd` deadline (`ig_timers_next_deadline_ms`), or async worker `wake()` pulse. In headless `--ctl-sock` mode, `ig_ctx_tick_frames()` advances deterministically only on `ctl tick <ms>`.

---

## 4. Runtime GPU Tiering, Native Route History & WebAssembly Mobile Parity

### 4.1 Runtime GPU Capability Tiering (`include/igni/core/ig_types.h`, `ig_theme.h`)
Backends classify the active GPU at initialization and monitor sustained frame times to scale optical passes gracefully across software renderers, low-power iGPUs, and full hardware GPUs:
- **Tiers (`ig_gpu_tier_t`):**
  - `IG_GPU_TIER_SOFTWARE` (`0`) — CPU software adapters (`SwiftShader`, `llvmpipe`, `Lavapipe`, fallback contexts): drops to crisp `1×` MSAA, replaces expensive multi-pass backdrop blur with stepped tonal glass, and pauses ambient shader backdrops at rest (`0%` idle CPU).
  - `IG_GPU_TIER_LOW_POWER` (`1`) — Constrained iGPUs or devices tripping the sustained slow-frame watchdog: trims optional blur/ambient passes while preserving full typography, contrast, and interaction speed.
  - `IG_GPU_TIER_FULL` (`2`) — Full hardware GPU meeting frame budget (4× MSAA `RGBA16F`, Dual Kawase crystal glass, live `IG_SHADER_CANVAS`).
- **Core API:** Call `ig_ctx_set_gpu_tier(ctx, tier)` from the backend on adapter probe or frame-time downgrade; apps and render planning read `ig_ctx_gpu_tier(ctx)`, `ig_gpu_tier_name(tier)`, or subscribe reactively via `ig_gpu_tier_signal(ctx)`.

### 4.2 Declarative Routing, History & Zero-Bundler WASM Code-Splitting (`include/igni/core/ig_router.h`)
Igni ships a pure-C11 declarative router (`IG_ROUTER` / `<igni/short.h>` `ROUTER`) with `:param` matching, `#anchor` section scrolling, per-entry scroll restoration, unified 64-entry Back/Forward history (`Alt+Left`/`Alt+Right`, Wayland mouse side buttons `BTN_SIDE`/`BTN_EXTRA`, browser `popstate`/`hashchange`), and both Hash (`IG_ROUTE_HASH`, `#/docs/layout`) and HTML5 History (`IG_ROUTE_HISTORY`, `/docs/layout`) modes.
- **Zero-Bundler Shared-Memory Route Chunks on WebAssembly:**
  - The main app binary links with `--export=__stack_pointer --export-table --growable-table` and exports the public `ig_*` + freestanding libc ABI.
  - Each lazy route chunk (`chunks/<app>_<name>.wasm`) compiles directly with `clang --target=wasm32 -fPIC -fvisibility=hidden` and links with `wasm-ld --experimental-pic --shared --no-entry --allow-undefined --gc-sections --strip-all`.
  - At runtime, `site/igni_host.js` prefetches and compiles chunks via `WebAssembly.compileStreaming` on hover/focus (`chunk_prefetch`), parses the standard `dylink.0` custom section for `.data`/`.bss` and table sizes, allocates aligned chunk memory from the main WASM heap (`malloc`), instantiates synchronously with shared `env.memory`, `env.__indirect_function_table`, `env.__stack_pointer`, `__memory_base`, `__table_base`, and `GOT.func` trampolines, runs `__wasm_apply_data_relocs()`, inserts the exported `ig_chunk_<name>_mount` entry into `__indirect_function_table`, and invokes `ig_wasm_on_chunk_ready(name, entry_fn_idx)` (`< 1 ms` instantiation; `chunk_request` returns synchronously on repeat visits).
  - Native desktop builds leave `chunk_prefetch` and `chunk_request` `NULL`, linking every route directly with zero overhead.

### 4.3 Mobile Web Shell Contract & Zero-`glslc` WebAssembly Builds
- **Mobile Web Shell Contract (mechanically verified by `igni doctor --wasm <site_dir>`):**
  - `site/index.html` sizes the root stage with dynamic `100dvh` (never static `100vh`, which clips mobile bottoms behind OS toolbars) and locks `overscroll-behavior: none` to prevent browser pull-to-refresh bounce.
  - `site/igni_host.js` tracks `window.visualViewport` resize events for mobile address bars and virtual keyboards, sets `touch-action: none` on the canvas, forwards raw touch events directly into C11 core (`ig_input_touch_down/move/up/cancel`) with zero duplicated JS momentum physics, matches `GlyphAtlas.measureRun` to `getRun` physical-pixel rounding (`phys_px = max(8, round(logical_px * scale))`), and bridges focused text inputs to an accessible off-screen `<textarea>` virtual keyboard + IME proxy alongside the WAI-ARIA DOM mirror.
- **Zero-`glslc` WebAssembly Builds (`make wasm-site` / `make wasm`):** Embedded SPIR-V payloads are backend-guarded so `make wasm-site` and `make wasm` require **only `clang` + `wasm-ld`/`rust-lld`** (zero `glslc`, zero Vulkan SDK, zero Wayland headers, zero Emscripten, zero Node/npm), copying pure-text `shaders/webgpu/*.wgsl` and `shaders/webgl2/*.{vert,frag}` directly into `site/shaders/`.

---

## 5. Linux Wayland Shell & Session-Lock Surface Roles (`include/igni/backends/wayland/ig_wayland.h`)

Beyond standard `xdg_toplevel` windows and `xdg_popup` menus, the native Linux Wayland backend exposes two optional compositor-protocol surface roles (zero core/WASM footprint, zero desktop/PAM coupling):

- **`wlr-layer-shell-unstable-v1` (bars, panels, overlays, dismiss backdrops) & `fit_content_h`/`fit_content_w`:** Query `ig_wl_backend_has_layer_shell(be)`, create multi-monitor anchored layer windows via `ig_wl_layer_create(be, &desc)` (`IG_WL_LAYER_BACKGROUND..OVERLAY`, `IG_WL_ANCHOR_*`, `IG_WL_KB_*`, opt-in `.transparent = true`, and `.fit_content_w`/`.fit_content_h` deriving snug sizes via `ig_layout_measure_win_content()` before presenting), update geometry live (`ig_wl_layer_set_size/anchor/margin/exclusive_zone/keyboard_interactivity`), or allocate 0-VRAM click-outside dismiss backdrops (`ig_wl_dismiss_backdrop_create`).
- **Live Mid-Session Wayland `main_device` GPU Hot-Swapping (`zwp_linux_dmabuf_feedback_v1`):** The Wayland backend keeps the default `zwp_linux_dmabuf_feedback_v1` subscription active across the session instead of destroying it after startup. Whenever the compositor broadcasts a new preferred DRM `main_device` (for example, docking or undocking a hybrid iGPU/dGPU laptop), the backend drains in-flight frames, recreates `VkDevice`, descriptor pools, pipelines, and glyph atlases on the target physical device, re-uploads live `ig_image_t` handles from a compact CPU RGBA8 shadow table, and rebuilds active swapchains (`ig_wl_backend_migrate_to_drm_dev()` / `ig_vk_migrate_to_drm_dev()`, rolling back cleanly on failure) with zero lost UI state.
- **Opt-In Non-Blocking POSIX Wire Channel (`include/igni/backends/ig_channel_posix.h`):** Outside `libigni_core` (`0 B` in core and WASM), binds core `ig_channel_t` framing to non-blocking `AF_UNIX` sockets or FDs (`ig_channel_posix_attach_unix`, `ig_channel_posix_pump` wired into `ig_wl_backend_add_fd`) and provides `ig_channel_posix_connect_or_replay()` so live desktop daemons and offline trace replays execute one identical codepath.
- **Opt-In Native Asset & Font Probing (`include/igni/backends/ig_asset_load.h`):** Outside `libigni_core` (`0 B` when unused), provides theme-aware SVG rasterization (`ig_svg_load_file`/`mem` with `IG_SVG_COLOR_THEME_ADAPT`) and Fontconfig PUA glyph-coverage probing (`ig_font_pick_covering_family`).
- **`ext-session-lock-v1` (multi-monitor secure session lock):**
  - Query support via `ig_wl_backend_has_session_lock(be)`.
  - Acquire a lock with `ig_wl_session_lock_acquire(be, &desc)` (`on_locked`, `on_finished`, `on_surface_created`, `on_surface_destroyed`). The backend immediately binds one opaque `ext_session_lock_surface_v1` + `ig_win_t` (with `wp_viewport` + `wp_fractional_scale_v1`) per active `wl_output`, defers buffer presentation until after the first `configure` + `ack_configure` (never violating `commit_before_first_ack` or `null_buffer`), and drives all lock windows cleanly from `ig_wl_backend_run(be, IG_WIN_NULL)` at `0%` idle CPU.
  - Hotplugging `wl_output` monitors while locked automatically creates/destroys per-output lock surfaces (`ig_wl_session_lock_win_for_output`) and fires `on_surface_created` / `on_surface_destroyed` without duplicating on repeat `wl_output.done` updates.
  - Query state via `ig_wl_session_lock_is_active(be)` / `ig_wl_session_lock_is_locked(be)`. Call `ig_wl_session_lock_unlock_and_destroy(be)` after consumer authentication succeeds (sends `unlock_and_destroy` when `locked`, or `destroy` if cancelled before `locked`, and syncs cleanly on disconnect). If the compositor rejects or ends the lock with `finished`, all lock surfaces are torn down and `destroy` (never `unlock_and_destroy` on rejection) is sent before invoking `on_finished`.

---

## 6. Reference Implementations & Zero-Browser Agent CLI Contract

Every desktop backend should wire the standard agent-native CLI flags (`--size WxH`, `--font-size N`, `--theme dark|light`, `--dpi S`, `--route HASH`, `--headless`, `--audit-json`, `--dump-tree`, `--trace-json`, `--render-png PATH`, `--ctl-sock PATH`) so `igni verify` (including `--dpi 1.0,1.25,1.5` and `--wasm <site_dir>` for pure-C11 Native-vs-Browser geometry/DPR/MAE/runtime parity), `igni audit`, and `igni ctl` (including `dpi <scale>`, `touch-tap`, and `touch-swipe`) validate every app in pure C11 with zero Node or Python.

- **Native Linux Wayland + Vulkan:** `src/backends/wayland/ig_wayland.c`, `src/backends/vulkan/ig_vk.c`, `src/backends/vulkan/ig_text_atlas.c`
- **Freestanding WASM + WebGPU/WebGL2:** `src/backends/wasm/ig_wasm.c`, `src/backends/wasm/wasm_libc.c`, `site/igni_host.js`, `site/igni_webgpu.js`, `site/igni_webgl2.js`, `site/igni_web_os.js`, `site/index.html`
