#ifndef IGNI_ASSET_SVG_INTERNAL_H
#define IGNI_ASSET_SVG_INTERNAL_H

#include "igni/backends/ig_asset_load.h"

#define IG_SVG_PI            3.14159265358979323846f
#define IG_SVG_PI_D          3.14159265358979323846
#define IG_SVG_MAX_DEPTH     32u
#define IG_SVG_MAX_ELEMENTS  4096u
#define IG_SVG_MAX_POINTS    65536u
#define IG_SVG_MAX_EDGES     131072u
#define IG_SVG_MAX_SUBPATHS  8192u

typedef enum {
    IG_SVG_CAP_BUTT   = 0,
    IG_SVG_CAP_ROUND  = 1,
    IG_SVG_CAP_SQUARE = 2
} ig_svg_cap_t;

typedef enum {
    IG_SVG_JOIN_MITER = 0,
    IG_SVG_JOIN_ROUND = 1,
    IG_SVG_JOIN_BEVEL = 2
} ig_svg_join_t;

typedef struct {
    const char *p;
    const char *end;
} ig_svg_slice_t;

/* 2D affine matrix: x' = a*x + c*y + e; y' = b*x + d*y + f */
typedef struct {
    float a, b, c, d, e, f;
} ig_svg_mat_t;

typedef struct {
    float x, y;
} ig_svg_pt_t;

typedef struct {
    uint32_t start;
    uint32_t count;
    bool     closed;
} ig_svg_subpath_t;

typedef struct {
    ig_svg_pt_t      *pts;
    uint32_t          pt_count;
    uint32_t          pt_cap;
    ig_svg_subpath_t *subs;
    uint32_t          sub_count;
    uint32_t          sub_cap;
    bool              overflowed;
} ig_svg_poly_t;

typedef struct {
    float x0, y0, x1, y1;
    int   dir; /* +1 downward, -1 upward */
} ig_svg_edge_t;

typedef struct {
    uint32_t       w;
    uint32_t       h;
    float         *fb;       /* premultiplied RGBA float [w * h * 4] */
    float         *row_cov;  /* scratch row coverage [w] */
    ig_svg_edge_t *edges;
    uint32_t       edge_cap;
    ig_svg_poly_t  poly;
    ig_svg_poly_t  stroke_poly;
} ig_svg_canvas_t;

typedef struct {
    ig_rgba_t     fill;
    bool          has_fill;
    bool          fill_current;
    ig_rgba_t     stroke;
    bool          has_stroke;
    bool          stroke_current;
    ig_rgba_t     color;
    bool          has_color;
    float         stroke_width;
    ig_svg_cap_t  linecap;
    ig_svg_join_t linejoin;
    bool          evenodd;
    float         opacity;
    float         fill_opacity;
    float         stroke_opacity;
    bool          hidden;
    ig_svg_mat_t  mat;
} ig_svg_style_t;

/* Matrix & geometry helpers (ig_asset_svg_geom.c) */
ig_svg_mat_t ig_svg_mat_ident(void);
ig_svg_mat_t ig_svg_mat_mul(ig_svg_mat_t m1, ig_svg_mat_t m2);
ig_svg_pt_t  ig_svg_mat_pt(ig_svg_mat_t m, float x, float y);
float        ig_svg_mat_scale_est(ig_svg_mat_t m);

void ig_svg_poly_clear(ig_svg_poly_t *p);
void ig_svg_poly_free(ig_svg_poly_t *p);
bool ig_svg_poly_move(ig_svg_poly_t *p, float x, float y);
bool ig_svg_poly_line(ig_svg_poly_t *p, float x, float y);
void ig_svg_poly_close(ig_svg_poly_t *p);
void ig_svg_poly_quad(ig_svg_poly_t *p, ig_svg_mat_t m,
                      float sx, float sy, float cx, float cy, float ex, float ey);
void ig_svg_poly_cubic(ig_svg_poly_t *p, ig_svg_mat_t m,
                       float sx, float sy, float c1x, float c1y,
                       float c2x, float c2y, float ex, float ey);
void ig_svg_poly_arc(ig_svg_poly_t *p, ig_svg_mat_t m,
                     float sx, float sy, float rx, float ry, float rot_deg,
                     bool large_arc, bool sweep, float ex, float ey);
void ig_svg_expand_stroke_poly(ig_svg_poly_t *dst, const ig_svg_poly_t *src,
                               float hw, ig_svg_cap_t cap, ig_svg_join_t join);

/* Parsing & shape builders (ig_asset_svg_parse.c) */
bool           ig_svg_slice_ieq(ig_svg_slice_t s, const char *lit);
ig_svg_slice_t ig_svg_slice_trim(ig_svg_slice_t s);
bool           ig_svg_parse_num(const char **pp, const char *end, float *out);
int            ig_svg_parse_color(ig_svg_slice_t raw, ig_rgba_t *out);
ig_svg_mat_t   ig_svg_parse_transform(ig_svg_slice_t raw);
void           ig_svg_build_path_d(ig_svg_poly_t *poly, ig_svg_mat_t m, ig_svg_slice_t d);
void           ig_svg_build_ellipse(ig_svg_poly_t *poly, ig_svg_mat_t m,
                                    float cx, float cy, float rx, float ry);
void           ig_svg_build_rect(ig_svg_poly_t *poly, ig_svg_mat_t m,
                                 float x, float y, float w, float h, float rx, float ry);
void           ig_svg_build_points(ig_svg_poly_t *poly, ig_svg_mat_t m,
                                   ig_svg_slice_t pts_s, bool close);

/* Rasterizer & color-mode adaptation (ig_asset_svg_raster.c) */
bool ig_svg_canvas_init(ig_svg_canvas_t *c, uint32_t w, uint32_t h);
void ig_svg_canvas_free(ig_svg_canvas_t *c);
void ig_svg_canvas_fill_poly(ig_svg_canvas_t *c, const ig_svg_poly_t *poly,
                             ig_rgba_t color, bool evenodd);
void ig_svg_canvas_stroke_poly(ig_svg_canvas_t *c, const ig_svg_poly_t *poly,
                               ig_rgba_t color, float stroke_w,
                               ig_svg_cap_t cap, ig_svg_join_t join);
void ig_svg_canvas_finish_rgba8(const ig_svg_canvas_t *c,
                                ig_svg_color_mode_t mode, ig_rgba_t tint,
                                bool is_dark_surface, uint8_t *out_rgba8);

#endif /* IGNI_ASSET_SVG_INTERNAL_H */
