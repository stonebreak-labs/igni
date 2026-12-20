# Ignite UI Backend Authoring Guide

Ignite UI's core (`include/igniteui/core/` + `src/core/`, compiled into `libigniteui_core.a`) is **100% pure ISO C11** with zero OS, windowing, GPU, font, or networking dependencies. Porting Ignite UI to any new platform (Windows/Win32+D3D12, macOS/Cocoa+Metal, SDL3, Android, or custom embedded displays) requires implementing only **two tiny interfaces** and feeding **six input callbacks**.

---

## 1. Implement `iui_text_measurer_t` (`include/igniteui/core/iui_draw.h`)

Provide pixel-accurate text measurement for Clay layout and `iui_ellipsize_px()`:

```c
typedef struct iui_text_measurer {
    void *ud;
    void (*measure)(void *ud, uint16_t font_id, float logical_px, float scale,
                    const char *text, int32_t len, float *out_w, float *out_h);
} iui_text_measurer_t;
```

- `font_id` is `IUI_FONT_REGULAR` (0), `IUI_FONT_SEMIBOLD` (1), `IUI_FONT_BOLD` (2), or `IUI_FONT_ICON` (3).
- Return **logical pixel** dimensions (`physical_px / scale`).
- See `src/backends/vulkan/iui_text_atlas.c` (FreeType2 + HarfBuzz) or `site/ignite_host.js` (Canvas2D glyph cache) for reference implementations.

---

## 2. Implement `iui_renderer_t` (`include/igniteui/core/iui_draw.h`)

Ignite UI compiles every Clay frame, focus ring, Vimium hint overlay, drag-and-drop ghost, and Element Inspector HUD into a flat stream of **96-byte `std430` `iui_quad_t` instances** (and optional `iui_flow_curve_t` Beziers):

```c
typedef struct iui_renderer {
    void    *ud;
    uint32_t width;   /* Physical framebuffer width */
    uint32_t height;  /* Physical framebuffer height */
    void (*begin_top_layer)(void *ud);
    void (*push_quad)(void *ud, bool fg, const iui_quad_t *q);
    void (*push_curve)(void *ud, bool fg, const iui_flow_curve_t *c);
    void (*emit_text)(void *ud, float scale,
                      float lx, float ly, float lw, float lh,
                      uint16_t font_id, float logical_px, iui_rgba_t col,
                      const float clip[4], const char *txt, int32_t len);
} iui_renderer_t;
```

### Quad Primitive Kinds (`q->params[2]`)
| `kind` | Description | Reference Shaders |
| :--- | :--- | :--- |
| `0` | Analytical SDF rounded rectangle + optional crisp inner border | `shaders/ui_sdf.frag`, `shaders/webgpu/ui_sdf.wgsl`, `shaders/webgl2/ui_sdf.frag` |
| `1` | Alpha/R8 glyph coverage from text atlas (`q->uv`) | Same |
| `2` | Premultiplied RGBA8 UI icon (`q->uv`) | `shaders/ui_sdf.frag` |
| `3` | Mipmapped 4× RGSS rounded/rotated artwork (`params.w = rot_rad`) | `shaders/ui_sdf.frag` |
| `4` | Analytical C∞ radial ColorBloom glow clipped to `sdRoundBox` | `shaders/ui_sdf.frag` |
| `5` | Analytical circular progress ring arc with rounded end-caps | All 3 backends |
| `6` | Seamless oriented SDF polyline / capsule segment (sparklines, checkmarks, visualizers) | All 3 backends |
| `7` | 5×5 Gaussian blurred artwork backdrop + 3-stop legibility scrim | `shaders/ui_sdf.frag` |

All shader outputs use **premultiplied alpha** (`ONE, ONE_MINUS_SRC_ALPHA`).

---

## 3. Drive `iui_app_t` (`include/igniteui/core/iui_app.h`)

Your platform runner simply initializes `iui_app_core_init(&app, desc, &measurer, w, h, scale)` and forwards platform events:

- `iui_app_on_resize(&app, logical_w, logical_h, dpi_scale)`
- `iui_app_on_pointer_motion(&app, logical_x, logical_y)`
- `iui_app_on_pointer_button(&app, btn_idx, pressed, now_ms)` (`0 = left`, `2 = right`)
- `iui_app_on_scroll(&app, dx, dy)`
- `iui_app_on_key(&app, &key_ev, now_ms)`
- `bool animating = iui_app_step_frame(&app, &renderer, now_ms);`

When `animating == false`, sleep completely (0% idle CPU / 0% idle GPU) until the next OS input or resize event.

Reference runners:
- **Linux Wayland + Vulkan:** `src/backends/wayland/iui_app_wayland.c`
- **Browser WASM + WebGPU/WebGL2:** `src/backends/wasm/iui_wasm.c` + `site/ignite_host.js`
