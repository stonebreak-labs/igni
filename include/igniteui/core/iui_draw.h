#ifndef IGNITE_UI_DRAW_H
#define IGNITE_UI_DRAW_H

#include "iui_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * OS- and GPU-agnostic drawing, text-measurement, icon, and image descriptor
 * seam for libigniteui core.
 *
 * Concrete rendering backends (Vulkan, WebGPU, Metal, D3D12, or headless
 * software mocks) implement iui_renderer_t and iui_text_measurer_t without
 * leaking any platform or GPU headers into core/.
 */

/* Font slot IDs shared across core and text backends */
enum {
    IUI_FONT_REGULAR  = 0,
    IUI_FONT_SEMIBOLD = 1,
    IUI_FONT_BOLD     = 2,
    IUI_FONT_ICON     = 3,
};

/*
 * GPU-compatible SDF / textured quad primitive (std430 96-byte layout):
 *   params.z (kind):
 *     0.0 = rounded rect / border
 *     1.0 = glyph (R8 text atlas)
 *     2.0 = icon (premultiplied RGBA8 icon atlas)
 *     3.0 = mipmapped artwork (premultiplied RGBA8, optional rotation in params.w)
 *     4.0 = radial ColorBloom backdrop
 *     5.0 = analytical progress ring arc
 *     6.0 = seamless SDF polyline/capsule segment
 *     7.0 = blurred artwork backdrop + vertical scrim
 */
typedef struct {
    float rect[4];        /* x, y, w, h in physical px */
    float uv[4];          /* u0, v0, u1, v1 (or primitive params) */
    float fill_rgba[4];   /* premultiplied/straight fill/tint color */
    float border_rgba[4]; /* border / secondary / scrim color */
    float clip_rect[4];   /* x0, y0, x1, y1 physical scissor */
    float params[4];      /* x=radius/thick, y=border/lod/glow, z=kind, w=aux */
} iui_quad_t;

/* Cubic Bezier flow curve primitive (std430 80-byte layout) */
typedef struct {
    float p0_p1[4];  /* p0.xy, p1.xy */
    float p2_p3[4];  /* p2.xy, p3.xy */
    float color[4];  /* rgba */
    float params[4]; /* x=stroke_w, y=dash_px, z=glow_w, w=dot_r */
    float clip[4];   /* x0, y0, x1, y1 physical scissor */
} iui_flow_curve_t;

/* Atlas UV descriptor for a loaded icon (PNG / rasterized SVG) */
typedef struct iui_icon_slot {
    char     key[96];
    uint16_t w;
    uint16_t h;
    float    u0, v0, u1, v1;
    bool     valid;
} iui_icon_slot_t;

typedef enum {
    IUI_IMG_EMPTY = 0,
    IUI_IMG_LOADING,
    IUI_IMG_READY,
    IUI_IMG_FAILED,
} iui_image_state_t;

/* Atlas UV + dominant color descriptor for an async-loaded image/artwork tile */
typedef struct iui_image_slot {
    char              key[512];
    iui_image_state_t state;
    uint32_t          tile_idx;
    uint64_t          last_used;
    float             u0, v0, u1, v1;
    uint16_t          src_w, src_h;
    bool              has_color;
    iui_rgba_t        dominant;
    iui_rgba_t        vivid;
    bool              gpu_dirty;
    uint8_t          *tile_pixels; /* Backend-owned premul RGBA8 tile bytes */
} iui_image_slot_t;

/* Pluggable text measurement interface (implemented by FreeType/HarfBuzz, Web, etc.) */
typedef struct iui_text_measurer {
    void *ud;
    void (*measure)(void *ud, uint16_t font_id, float logical_px, float scale,
                    const char *text, int32_t len, float *out_w, float *out_h);
} iui_text_measurer_t;

/* Pluggable GPU-agnostic renderer draw-list sink */
typedef struct iui_renderer {
    void    *ud;
    uint32_t width;
    uint32_t height;
    void (*begin_top_layer)(void *ud);
    void (*push_quad)(void *ud, bool fg, const iui_quad_t *q);
    void (*push_curve)(void *ud, bool fg, const iui_flow_curve_t *c);
    void (*emit_text)(void *ud, float scale,
                      float lx, float ly, float lw, float lh,
                      uint16_t font_id, float logical_px, iui_rgba_t col,
                      const float clip[4], const char *txt, int32_t len);
} iui_renderer_t;

static inline void iui_renderer_begin_top_layer(const iui_renderer_t *r) {
    if (r && r->begin_top_layer) r->begin_top_layer(r->ud);
}

static inline void iui_renderer_push_quad(const iui_renderer_t *r, bool fg, const iui_quad_t *q) {
    if (r && r->push_quad && q) r->push_quad(r->ud, fg, q);
}

static inline void iui_renderer_push_curve(const iui_renderer_t *r, bool fg, const iui_flow_curve_t *c) {
    if (r && r->push_curve && c) r->push_curve(r->ud, fg, c);
}

static inline void iui_renderer_emit_text(const iui_renderer_t *r, float scale,
                                          float lx, float ly, float lw, float lh,
                                          uint16_t font_id, float logical_px, iui_rgba_t col,
                                          const float clip[4], const char *txt, int32_t len) {
    if (r && r->emit_text && txt && len > 0) {
        r->emit_text(r->ud, scale, lx, ly, lw, lh, font_id, logical_px, col, clip, txt, len);
    }
}

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_DRAW_H */
