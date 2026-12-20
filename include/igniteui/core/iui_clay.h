#ifndef IGNITE_UI_CLAY_H
#define IGNITE_UI_CLAY_H

#include "iui_draw.h"
#include "iui_theme.h"
#include "iui_types.h"

#include <stdarg.h>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wstrict-prototypes"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#include "clay.h"
#pragma GCC diagnostic pop

#ifdef __cplusplus
extern "C" {
#endif

#define IUI_STR_ARENA_CAP 65536u

typedef struct {
    char   buf[IUI_STR_ARENA_CAP];
    size_t used;
} iui_str_arena_t;

typedef struct {
    const iui_text_measurer_t *measurer;
    float                      scale;
} iui_measure_ctx_t;

/* Per-surface Clay_Context owner (every concurrent Wayland/UI surface MUST own
 * its own iui_clay_surface_t so interleaved frames never clobber hit-test boxes). */
typedef struct {
    void         *mem;
    Clay_Context *ctx;
} iui_clay_surface_t;

bool iui_clay_surface_init(iui_clay_surface_t *s, float init_w, float init_h,
                           iui_measure_ctx_t *mctx);
void iui_clay_surface_use(const iui_clay_surface_t *s);
void iui_clay_surface_destroy(iui_clay_surface_t *s);

#define IUI_DRAW_MAGIC    0x49554944u /* "IUID" */
#define IUI_DRAW_POOL_CAP 256u

typedef enum {
    IUI_DRAW_ARTWORK = 1,
    IUI_DRAW_SLIDER_H,
    IUI_DRAW_SLIDER_V,
    IUI_DRAW_SPARKLINE,
    IUI_DRAW_PROGRESS_RING,
    IUI_DRAW_CHECKBOX,
    IUI_DRAW_RADIO,
    IUI_DRAW_SWITCH,
} iui_draw_kind_t;

typedef struct {
    uint32_t                magic; /* Always IUI_DRAW_MAGIC */
    iui_draw_kind_t         kind;
    const iui_image_slot_t *art;
    const float            *samples;
    uint32_t                sample_count;
    float                   sample_min;
    float                   sample_max;
    float                   radius;
    float                   border_w;
    float                   value;
    bool                    active;
    bool                    dimmed; /* Explicit opt-in for intentionally dimmed artwork */
    iui_rgba_t              tint;
    iui_rgba_t              border_col;
    iui_rgba_t              aux_col;
} iui_draw_cmd_t;

typedef struct {
    iui_draw_cmd_t cmds[IUI_DRAW_POOL_CAP];
    uint32_t       count;
} iui_draw_pool_t;

static inline void iui_draw_pool_reset(iui_draw_pool_t *p) {
    if (p) p->count = 0u;
}

static inline iui_draw_cmd_t *iui_draw_pool_alloc(iui_draw_pool_t *p, iui_draw_kind_t kind) {
    if (!p || p->count >= IUI_DRAW_POOL_CAP) return NULL;
    iui_draw_cmd_t *c = &p->cmds[p->count++];
    memset(c, 0, sizeof(*c));
    c->magic = IUI_DRAW_MAGIC;
    c->kind  = kind;
    return c;
}

static inline const iui_draw_cmd_t *iui_draw_pool_lookup(const iui_draw_pool_t *p,
                                                         const void *ptr) {
    if (!p || !ptr || p->count == 0u) return NULL;
    uintptr_t a  = (uintptr_t)ptr;
    uintptr_t lo = (uintptr_t)&p->cmds[0];
    uintptr_t hi = (uintptr_t)&p->cmds[p->count];
    if (a < lo || a >= hi) return NULL;
    if (((a - lo) % sizeof(iui_draw_cmd_t)) != 0u) return NULL;
    const iui_draw_cmd_t *dc = (const iui_draw_cmd_t *)ptr;
    return (dc->magic == IUI_DRAW_MAGIC) ? dc : NULL;
}

typedef void (*iui_custom_cmd_fn)(const iui_renderer_t *r, const Clay_RenderCommand *rc,
                                  const float clip[4], float scale, void *user_data);

static inline Clay_Color iui_clay_color(iui_rgba_t c) {
    return (Clay_Color){ c.r * 255.0f, c.g * 255.0f, c.b * 255.0f, c.a * 255.0f };
}

/* Single-line text config (always sets CLAY_TEXT_WRAP_NONE to prevent accidental mid-pill wrapping) */
#define IUI_TEXT_LINE(font_id, font_sz, rgba_col) \
    CLAY_TEXT_CONFIG({ .fontId = (font_id), .fontSize = (font_sz), \
                       .textColor = iui_clay_color(rgba_col), \
                       .wrapMode = CLAY_TEXT_WRAP_NONE })

static inline void iui_str_arena_reset(iui_str_arena_t *a) {
    if (a) a->used = 0u;
}

Clay_String iui_fmt(iui_str_arena_t *a, const char *fmt, ...);
Clay_String iui_vfmt(iui_str_arena_t *a, const char *fmt, va_list ap);
Clay_String iui_dup(iui_str_arena_t *a, const char *s);
Clay_String iui_str(const char *s);

Clay_Dimensions iui_clay_measure_cb(Clay_StringSlice text, Clay_TextElementConfig *cfg,
                                    void *user_data);

void iui_measure_text_px(const iui_text_measurer_t *m, uint16_t font_id,
                         uint16_t px_size, float scale, const char *str,
                         float *out_w, float *out_h);

void iui_ellipsize_px(char *dst, size_t cap, const char *src,
                      const iui_text_measurer_t *m, uint16_t font_id,
                      uint16_t px_size, float scale, float max_w);

void iui_emit_text_quads(const iui_renderer_t *r, float scale,
                         float lx, float ly, float lw, float lh,
                         uint16_t font_id, float logical_px, iui_rgba_t col,
                         const float clip[4], const char *txt, int32_t len);

void iui_emit_cubic_curve(const iui_renderer_t *r, bool fg, float scale,
                          float x0, float y0, float x1, float y1,
                          iui_rgba_t col, float stroke_w, float dash_px,
                          float glow_w, float dot_r, const float clip[4]);

void iui_emit_scrollbar(const iui_renderer_t *r, const iui_theme_t *th, float scale,
                        Clay_ElementId scroll_id);

void iui_emit_rounded_rect(const iui_renderer_t *r, bool fg, float scale,
                           float lx, float ly, float lw, float lh,
                           float radius, float border_w,
                           iui_rgba_t fill, iui_rgba_t border,
                           const float clip[4]);

void iui_emit_artwork_quad(const iui_renderer_t *r, bool fg, float scale,
                           float lx, float ly, float lw, float lh,
                           const iui_image_slot_t *slot,
                           float radius, float border_w, iui_rgba_t border_col,
                           iui_rgba_t tint, float rotation_rad, const float clip[4]);

void iui_emit_blurred_artwork(const iui_renderer_t *r, bool fg, float scale,
                              float lx, float ly, float lw, float lh,
                              const iui_image_slot_t *slot,
                              float radius, float blur_lod, float sat_boost,
                              float opacity, iui_rgba_t scrim_col,
                              const float clip[4]);

void iui_emit_color_bloom(const iui_renderer_t *r, bool fg, float scale,
                          float lx, float ly, float lw, float lh,
                          float radius, float focal_x, float focal_y,
                          float rad_x, float rad_y,
                          iui_rgba_t primary, iui_rgba_t secondary,
                          const float clip[4]);

void iui_emit_line_slider(const iui_renderer_t *r, float scale,
                          float lx, float ly, float lw, float lh,
                          float t, bool active,
                          iui_rgba_t track_col, iui_rgba_t fill_col,
                          iui_rgba_t thumb_col, const float clip[4]);

void iui_emit_vbar_slider(const iui_renderer_t *r, float scale,
                          float lx, float ly, float lw, float lh,
                          float norm_signed, bool active,
                          iui_rgba_t track_col, iui_rgba_t fill_col,
                          iui_rgba_t thumb_col, const float clip[4]);

void iui_emit_progress_ring(const iui_renderer_t *r, bool fg, float scale,
                            float lx, float ly, float size,
                            float thickness, float progress, float start_angle_rad,
                            iui_rgba_t arc_col, iui_rgba_t track_col,
                            const float clip[4]);

void iui_emit_capsule(const iui_renderer_t *r, bool fg, float scale,
                      float ax, float ay, float bx, float by,
                      float radius, float glow_px, iui_rgba_t col,
                      const float clip[4]);

void iui_emit_polyline_seg(const iui_renderer_t *r, bool fg, float scale,
                           float ax, float ay, float bx, float by,
                           float radius, float glow_px, bool clip_start,
                           iui_rgba_t col, const float clip[4]);

typedef struct {
    bool                   first_rect_is_bg;
    bool                   auto_scrollbars;
    const iui_theme_t     *theme;
    const iui_draw_pool_t *draw_pool;
    iui_custom_cmd_fn      custom_fn;
    void                  *custom_ud;
} iui_compile_opts_t;

void iui_compile_clay_ex(const iui_renderer_t *r, float scale,
                         Clay_RenderCommandArray cmds,
                         const iui_compile_opts_t *opts);

void iui_compile_clay(const iui_renderer_t *r, float scale,
                      Clay_RenderCommandArray cmds,
                      iui_custom_cmd_fn custom_fn, void *custom_ud);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_CLAY_H */
