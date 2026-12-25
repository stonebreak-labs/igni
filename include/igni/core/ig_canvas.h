#ifndef IGNI_CANVAS_H
#define IGNI_CANVAS_H

#include "ig_types.h"
#include "ig_scene.h"
#include "ig_signal.h"
#include "ig_event.h"
#include "ig_image.h"
#include "ig_builder.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Immediate-Inside-Retained 2D Canvas & Pan/Zoom Viewport ====================
 * 100% pure ISO C11 (zero OS, POSIX, Wayland, Vulkan, WebGPU, or WebGL headers).
 * Mounts once as a retained layout node (IG_NODE_CUSTOM) and streams immediate 2D draw calls
 * directly into ig_render_plan_t during ig_render_plan_compile() with 0 per-frame heap allocations
 * in steady state and 0 bytes linked when unused (--gc-sections / wasm-opt).
 */

#ifndef IG_ALIGN_START
#define IG_ALIGN_START  IG_START
#define IG_ALIGN_CENTER IG_CENTER
#define IG_ALIGN_END    IG_END
#endif

#define IG_FONT_WEIGHT_REGULAR  0u
#define IG_FONT_WEIGHT_MEDIUM   1u
#define IG_FONT_WEIGHT_SEMIBOLD 2u
#define IG_FONT_WEIGHT_BOLD     3u
#define IG_FONT_WEIGHT_AUTO     0xFFu

/* ==================== Infinite Pan/Zoom 2D Camera Controller ==================== */

typedef struct ig_viewport_2d {
    float    pan_x;        /* canvas-local screen X offset: sx = wx * zoom + pan_x */
    float    pan_y;        /* canvas-local screen Y offset: sy = wy * zoom + pan_y */
    float    zoom;         /* uniform scale factor in [min_zoom..max_zoom], default 1.0f */
    float    min_zoom;     /* minimum zoom clamp (default 0.1f) */
    float    max_zoom;     /* maximum zoom clamp (default 16.0f) */
    ig_sig_t change_sig;   /* optional reactive i32 version signal (paint-only, 0 layout passes) */
    bool     pan_enabled;  /* true = middle-drag, background left-drag & two-finger touch pan */
    bool     zoom_enabled; /* true = cursor-anchored wheel zoom & two-finger pinch zoom */
} ig_viewport_2d_t;

void      ig_viewport_2d_init(ig_viewport_2d_t *vp, float min_zoom, float max_zoom);
void      ig_viewport_2d_set_change_sig(ig_viewport_2d_t *vp, ig_sig_t change_sig);
void      ig_viewport_2d_notify(ig_ctx_t *ctx, ig_viewport_2d_t *vp);

void      ig_viewport_pan_by(ig_viewport_2d_t *vp, float dx, float dy);
void      ig_viewport_pan_by_ctx(ig_ctx_t *ctx, ig_viewport_2d_t *vp, float dx, float dy);

/* Cursor-anchored zoom keeping screen_to_world(local_x, local_y) stationary. */
bool      ig_viewport_zoom_at(ig_viewport_2d_t *vp, float local_x, float local_y, float factor);
bool      ig_viewport_zoom_at_ctx(ig_ctx_t *ctx, ig_viewport_2d_t *vp,
                                  float local_x, float local_y, float factor);

ig_vec2_t ig_viewport_world_to_screen(const ig_viewport_2d_t *vp, ig_vec2_t world_pt);
ig_vec2_t ig_viewport_screen_to_world(const ig_viewport_2d_t *vp, ig_vec2_t local_pt);

void      ig_viewport_fit_rect(ig_viewport_2d_t *vp, ig_rect_t world_bounds,
                               ig_rect_t canvas_size, float pad_px);
void      ig_viewport_fit_rect_ctx(ig_ctx_t *ctx, ig_viewport_2d_t *vp,
                                   ig_rect_t world_bounds, ig_rect_t canvas_size, float pad_px);

/* ==================== Immediate 2D Painter (Render-Plan Backed) ==================== */

typedef struct ig_painter ig_painter_t;

/* Transform, Opacity & Scissor State Stack (depth 16) */
void ig_paint_save(ig_painter_t *p);
void ig_paint_restore(ig_painter_t *p);
void ig_paint_translate(ig_painter_t *p, float dx, float dy);
void ig_paint_scale(ig_painter_t *p, float sx, float sy);
void ig_paint_apply_viewport(ig_painter_t *p, const ig_viewport_2d_t *vp);
void ig_paint_set_opacity(ig_painter_t *p, float alpha);
void ig_paint_mul_opacity(ig_painter_t *p, float alpha);
void ig_paint_push_clip(ig_painter_t *p, ig_rect_t local_rect, ig_radii_t radius);
void ig_paint_pop_clip(ig_painter_t *p);

/* Rectangles, Gradients & Analytical SDF Shadows */
void ig_paint_rect(ig_painter_t *p, ig_rect_t rect, ig_rgba_t fill);
void ig_paint_round_rect(ig_painter_t *p, ig_rect_t rect, ig_radii_t radius,
                         ig_rgba_t fill, float border_w, ig_rgba_t border_color,
                         float inner_rim);
void ig_paint_gradient_linear(ig_painter_t *p, ig_rect_t rect, ig_radii_t radius,
                              float angle_deg, const ig_grad_stop_t *stops, uint8_t stop_count);
void ig_paint_gradient_radial(ig_painter_t *p, ig_rect_t rect, ig_radii_t radius,
                              const ig_grad_stop_t *stops, uint8_t stop_count);
void ig_paint_shadow(ig_painter_t *p, ig_rect_t rect, ig_radii_t radius,
                     float ox, float oy, float blur, float spread, ig_rgba_t color);

/* 4x MSAA Vector Paths, Curves & Dashed Strokes (0 steady-state heap allocs) */
void ig_paint_line(ig_painter_t *p, ig_vec2_t a, ig_vec2_t b, float width, ig_rgba_t color);
void ig_paint_line_dashed(ig_painter_t *p, ig_vec2_t a, ig_vec2_t b,
                          float width, ig_rgba_t color,
                          float dash_len, float gap_len, float phase_offset);
void ig_paint_quad_bezier(ig_painter_t *p, ig_vec2_t p0, ig_vec2_t c, ig_vec2_t p1,
                          float width, ig_rgba_t color);
void ig_paint_cubic_bezier(ig_painter_t *p, ig_vec2_t p0, ig_vec2_t c1, ig_vec2_t c2,
                           ig_vec2_t p1, float width, ig_rgba_t color);
void ig_paint_cubic_bezier_dashed(ig_painter_t *p, ig_vec2_t p0, ig_vec2_t c1, ig_vec2_t c2,
                                  ig_vec2_t p1, float width, ig_rgba_t color,
                                  float dash_len, float gap_len, float phase_offset);
void ig_paint_arc(ig_painter_t *p, float cx, float cy, float r,
                  float a0_rad, float a1_rad, float width, ig_rgba_t color);
void ig_paint_circle(ig_painter_t *p, float cx, float cy, float r,
                     ig_rgba_t fill, float stroke_w, ig_rgba_t stroke_color);
void ig_paint_polyline(ig_painter_t *p, const ig_vec2_t *pts, uint32_t count,
                       float width, ig_rgba_t color, bool closed);
void ig_paint_polygon(ig_painter_t *p, const ig_vec2_t *pts, uint32_t count,
                      ig_rgba_t fill, float stroke_w, ig_rgba_t stroke_color);

/* Shaped Typography & GPU Images */
void ig_paint_text(ig_painter_t *p, const char *text, ig_vec2_t pos,
                   ig_align_t align, ig_type_role_t role, uint8_t weight, ig_rgba_t color);
void ig_paint_image(ig_painter_t *p, ig_image_t image, ig_rect_t rect,
                    ig_image_fit_t fit, ig_radii_t radius, ig_rgba_t tint, float opacity);

/* Retained-Free Immediate Hit Regions (top-most z-order wins; tooltip copied safely) */
void ig_paint_hit_rect(ig_painter_t *p, uint64_t hit_id, ig_rect_t local_rect,
                       ig_cursor_t cursor, const char *tooltip);
void ig_paint_hit_circle(ig_painter_t *p, uint64_t hit_id, float cx, float cy, float r,
                         ig_cursor_t cursor, const char *tooltip);

/* ==================== Retained IG_CANVAS_2D Builder ==================== */

typedef void (*ig_canvas_paint_fn)(ig_ctx_t *ctx, ig_painter_t *p, ig_rect_t rect, void *ud);
typedef void (*ig_canvas_hit_fn)(ig_ctx_t *ctx, uint64_t hit_id, ig_ev_t *ev, void *ud);

typedef struct {
    ig_len_t           w;
    ig_len_t           h;
    ig_len_t           min_w;
    ig_len_t           min_h;
    ig_color_tok_t     bg_tok;
    ig_color_tok_t     border_tok;
    float              radius;        /* corner radius in px (0 = sharp) */
    float              radius_rem;    /* optional corner radius in rem */
    bool               clip_overflow; /* clips by default; set no_clip=true to disable */
    bool               no_clip;       /* set true to allow painting outside canvas bounds */
    const char        *a11y_label;
    bool               decorative;    /* true = hidden from a11y + IG_PE_NONE unless interactive */
    ig_sig_t           watch_sig;     /* optional reactive signal triggering paint-only repaint */
    ig_sig_t           animate_sig;   /* optional bool signal driving display-rate repaint */
    ig_viewport_2d_t  *viewport;      /* optional pan/zoom camera controller */
    ig_canvas_paint_fn on_paint;
    ig_canvas_hit_fn   on_hit;
    ig_ev_fn           on_pointer;
    void              *ud;
} ig_canvas_2d_t;

ig_node_t ig_build_canvas_2d(ig_ctx_t *ctx, const ig_canvas_2d_t *spec);
void      ig_canvas_invalidate(ig_ctx_t *ctx, ig_node_t canvas_node);
uint64_t  ig_canvas_hovered_hit(const ig_ctx_t *ctx, ig_node_t canvas_node);

#define IG_CANVAS_2D(...) ig_build_canvas_2d(_ig_ctx, (__VA_ARGS__))

#ifdef __cplusplus
}
#endif

#endif /* IGNI_CANVAS_H */
