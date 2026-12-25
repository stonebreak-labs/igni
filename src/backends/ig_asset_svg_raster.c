#include "ig_asset_svg_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define IG_SVG_SUBY 4u

bool ig_svg_canvas_init(ig_svg_canvas_t *c, uint32_t w, uint32_t h) {
    if (!c || w == 0u || h == 0u || w > IG_SVG_MAX_DIM || h > IG_SVG_MAX_DIM) return false;
    memset(c, 0, sizeof(*c));
    size_t px_count = (size_t)w * (size_t)h;
    c->fb = (float *)calloc(px_count * 4u, sizeof(float));
    c->row_cov = (float *)calloc((size_t)w, sizeof(float));
    if (!c->fb || !c->row_cov) {
        ig_svg_canvas_free(c);
        return false;
    }
    c->w = w;
    c->h = h;
    return true;
}

void ig_svg_canvas_free(ig_svg_canvas_t *c) {
    if (!c) return;
    free(c->fb);
    free(c->row_cov);
    free(c->edges);
    ig_svg_poly_free(&c->poly);
    ig_svg_poly_free(&c->stroke_poly);
    memset(c, 0, sizeof(*c));
}

static bool push_edge(ig_svg_canvas_t *c, uint32_t *edge_count, ig_svg_pt_t a, ig_svg_pt_t b) {
    if (fabsf(a.y - b.y) < 1e-6f) return true;
    if (*edge_count >= IG_SVG_MAX_EDGES) return false;
    if (*edge_count >= c->edge_cap) {
        uint32_t ncap = c->edge_cap ? c->edge_cap * 2u : 512u;
        if (ncap > IG_SVG_MAX_EDGES) ncap = IG_SVG_MAX_EDGES;
        ig_svg_edge_t *ne = (ig_svg_edge_t *)realloc(c->edges, (size_t)ncap * sizeof(ig_svg_edge_t));
        if (!ne) return false;
        c->edges    = ne;
        c->edge_cap = ncap;
    }
    ig_svg_edge_t e;
    if (a.y < b.y) {
        e.x0 = a.x; e.y0 = a.y; e.x1 = b.x; e.y1 = b.y; e.dir = 1;
    } else {
        e.x0 = b.x; e.y0 = b.y; e.x1 = a.x; e.y1 = a.y; e.dir = -1;
    }
    c->edges[*edge_count] = e;
    (*edge_count)++;
    return true;
}

typedef struct {
    float x;
    int   dir;
} svg_cross_t;

static void sort_crossings(svg_cross_t *arr, uint32_t n) {
    for (uint32_t i = 1u; i < n; i++) {
        svg_cross_t key = arr[i];
        uint32_t j = i;
        while (j > 0u && arr[j - 1u].x > key.x) {
            arr[j] = arr[j - 1u];
            j--;
        }
        arr[j] = key;
    }
}

void ig_svg_canvas_fill_poly(ig_svg_canvas_t *c, const ig_svg_poly_t *poly,
                             ig_rgba_t color, bool evenodd) {
    if (!c || !poly || poly->sub_count == 0u || color.a <= 1e-4f) return;

    uint32_t ec = 0u;
    float min_yf = (float)c->h, max_yf = 0.0f;
    for (uint32_t s = 0u; s < poly->sub_count; s++) {
        uint32_t st = poly->subs[s].start;
        uint32_t cn = poly->subs[s].count;
        if (cn < 2u) continue;
        for (uint32_t i = 0u; i < cn; i++) {
            ig_svg_pt_t a = poly->pts[st + i];
            ig_svg_pt_t b = poly->pts[st + ((i + 1u) % cn)];
            if (a.y < min_yf) min_yf = a.y;
            if (a.y > max_yf) max_yf = a.y;
            if (!push_edge(c, &ec, a, b)) break;
        }
    }
    if (ec == 0u || max_yf <= 0.0f || min_yf >= (float)c->h) return;

    if (min_yf < 0.0f) min_yf = 0.0f;
    if (max_yf > (float)c->h) max_yf = (float)c->h;
    int py_lo = (int)floorf(min_yf);
    int py_hi = (int)ceilf(max_yf);
    if (py_lo < 0) py_lo = 0;
    if (py_hi > (int)c->h) py_hi = (int)c->h;

    svg_cross_t stack_cr[256];
    svg_cross_t *cr = stack_cr;
    uint32_t cr_cap = 256u;

    const float sub_w = 1.0f / (float)IG_SVG_SUBY;
    for (int py = py_lo; py < py_hi; py++) {
        memset(c->row_cov, 0, (size_t)c->w * sizeof(float));
        bool row_has = false;

        for (uint32_t sy = 0u; sy < IG_SVG_SUBY; sy++) {
            float y = (float)py + ((float)sy + 0.5f) * sub_w;
            uint32_t nc = 0u;
            for (uint32_t i = 0u; i < ec; i++) {
                const ig_svg_edge_t *e = &c->edges[i];
                if (e->y0 <= y && y < e->y1) {
                    if (nc >= cr_cap) {
                        uint32_t ncap = cr_cap * 2u;
                        if (ncap > 8192u) break;
                        svg_cross_t *nb = (cr == stack_cr)
                                              ? (svg_cross_t *)malloc((size_t)ncap * sizeof(svg_cross_t))
                                              : (svg_cross_t *)realloc(cr, (size_t)ncap * sizeof(svg_cross_t));
                        if (!nb) break;
                        if (cr == stack_cr) memcpy(nb, stack_cr, (size_t)nc * sizeof(svg_cross_t));
                        cr     = nb;
                        cr_cap = ncap;
                    }
                    float t = (y - e->y0) / (e->y1 - e->y0);
                    cr[nc].x   = e->x0 + (e->x1 - e->x0) * t;
                    cr[nc].dir = e->dir;
                    nc++;
                }
            }
            if (nc < 2u) continue;
            sort_crossings(cr, nc);

            int winding = 0;
            for (uint32_t i = 0u; i + 1u < nc; i++) {
                winding += cr[i].dir;
                bool inside = evenodd ? ((winding & 1) != 0) : (winding != 0);
                if (!inside) continue;
                float x0 = cr[i].x, x1 = cr[i + 1u].x;
                if (x1 <= 0.0f || x0 >= (float)c->w || x1 <= x0) continue;
                if (x0 < 0.0f) x0 = 0.0f;
                if (x1 > (float)c->w) x1 = (float)c->w;
                int px0 = (int)floorf(x0);
                int px1 = (int)floorf(x1);
                if (px1 >= (int)c->w) px1 = (int)c->w - 1;
                for (int px = px0; px <= px1; px++) {
                    float lo = x0 > (float)px ? x0 : (float)px;
                    float hi = x1 < (float)(px + 1) ? x1 : (float)(px + 1);
                    if (hi > lo) {
                        c->row_cov[px] += (hi - lo) * sub_w;
                        row_has = true;
                    }
                }
            }
        }

        if (!row_has) continue;
        float *row_fb = c->fb + (size_t)py * (size_t)c->w * 4u;
        for (uint32_t px = 0u; px < c->w; px++) {
            float cov = c->row_cov[px];
            if (cov <= 1e-5f) continue;
            if (cov > 1.0f) cov = 1.0f;
            float sa = color.a * cov;
            float inv = 1.0f - sa;
            float *dst = row_fb + (size_t)px * 4u;
            dst[0] = color.r * sa + dst[0] * inv;
            dst[1] = color.g * sa + dst[1] * inv;
            dst[2] = color.b * sa + dst[2] * inv;
            dst[3] = sa + dst[3] * inv;
        }
    }

    if (cr != stack_cr) free(cr);
}

void ig_svg_canvas_stroke_poly(ig_svg_canvas_t *c, const ig_svg_poly_t *poly,
                               ig_rgba_t color, float stroke_w,
                               ig_svg_cap_t cap, ig_svg_join_t join) {
    if (!c || !poly || poly->sub_count == 0u || color.a <= 1e-4f ||
        !isfinite(stroke_w) || stroke_w <= 0.0f) return;
    ig_svg_poly_clear(&c->stroke_poly);
    if (stroke_w > (float)IG_SVG_MAX_DIM) stroke_w = (float)IG_SVG_MAX_DIM;
    float hw = stroke_w * 0.5f;
    if (hw < 0.125f) hw = 0.125f;
    ig_svg_expand_stroke_poly(&c->stroke_poly, poly, hw, cap, join);
    ig_svg_canvas_fill_poly(c, &c->stroke_poly, color, false);
}

static uint8_t f_to_u8(float v) {
    return (uint8_t)(ig_clampf(v, 0.0f, 1.0f) * 255.0f + 0.5f);
}

void ig_svg_canvas_finish_rgba8(const ig_svg_canvas_t *c,
                                ig_svg_color_mode_t mode, ig_rgba_t tint,
                                bool is_dark_surface, uint8_t *out_rgba8) {
    if (!c || !out_rgba8) return;
    size_t n = (size_t)c->w * (size_t)c->h;

    bool adapt_dark = false, adapt_light = false, flat_mono = true;
    float min_luma = 1.0f, max_luma = 0.0f;

    if (mode == IG_SVG_COLOR_THEME_ADAPT) {
        double sum_a = 0.0, sum_luma = 0.0, sum_chroma = 0.0, high_chroma = 0.0;
        for (size_t i = 0u; i < n; i++) {
            float a = c->fb[i * 4u + 3u];
            if (a <= 1e-4f) continue;
            float r = ig_clampf(c->fb[i * 4u + 0u] / a, 0.0f, 1.0f);
            float g = ig_clampf(c->fb[i * 4u + 1u] / a, 0.0f, 1.0f);
            float b = ig_clampf(c->fb[i * 4u + 2u] / a, 0.0f, 1.0f);
            float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
            float cmax = r > g ? (r > b ? r : b) : (g > b ? g : b);
            float cmin = r < g ? (r < b ? r : b) : (g < b ? g : b);
            float chroma = cmax - cmin;
            sum_a += (double)a;
            sum_luma += (double)(luma * a);
            sum_chroma += (double)(chroma * a);
            if (chroma > 0.18f) high_chroma += (double)a;
            if (a >= 0.25f) {
                if (luma < min_luma) min_luma = luma;
                if (luma > max_luma) max_luma = luma;
            }
        }
        if (sum_a > 1e-4) {
            float avg_luma   = (float)(sum_luma / sum_a);
            float avg_chroma = (float)(sum_chroma / sum_a);
            bool chromatic = (avg_chroma > 0.18f) || (high_chroma > sum_a * 0.20);
            if (!chromatic) {
                flat_mono   = (max_luma - min_luma) < 0.15f;
                adapt_dark  = is_dark_surface && (avg_luma < 0.45f);
                adapt_light = (!is_dark_surface) && (avg_luma > 0.55f);
            }
        }
    }

    ig_rgba_t ink = (tint.a > 0.0f)
                        ? tint
                        : (is_dark_surface ? ig_rgba(0.95f, 0.96f, 0.98f, 1.0f)
                                           : ig_rgba(0.08f, 0.09f, 0.11f, 1.0f));

    for (size_t i = 0u; i < n; i++) {
        float a = ig_clampf(c->fb[i * 4u + 3u], 0.0f, 1.0f);
        if (a <= 1e-4f) {
            memset(out_rgba8 + i * 4u, 0, 4u);
            continue;
        }
        float r = ig_clampf(c->fb[i * 4u + 0u] / a, 0.0f, 1.0f);
        float g = ig_clampf(c->fb[i * 4u + 1u] / a, 0.0f, 1.0f);
        float b = ig_clampf(c->fb[i * 4u + 2u] / a, 0.0f, 1.0f);
        float out_a = a;

        if (mode == IG_SVG_COLOR_MONOCHROME) {
            r = tint.r; g = tint.g; b = tint.b;
            out_a = a * ig_clampf(tint.a, 0.0f, 1.0f);
        } else if (adapt_dark) {
            if (flat_mono) {
                r = ink.r; g = ink.g; b = ink.b;
            } else {
                float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
                float denom = (1.0f - min_luma) > 0.2f ? (1.0f - min_luma) : 0.2f;
                float k = 0.35f + 0.65f * ig_clampf((1.0f - luma) / denom, 0.0f, 1.0f);
                r = ink.r * k; g = ink.g * k; b = ink.b * k;
            }
            out_a = a * ig_clampf(ink.a, 0.0f, 1.0f);
        } else if (adapt_light) {
            if (flat_mono) {
                r = ink.r; g = ink.g; b = ink.b;
            } else {
                float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
                float denom = max_luma > 0.2f ? max_luma : 0.2f;
                float lift = 0.50f * (1.0f - ig_clampf(luma / denom, 0.0f, 1.0f));
                r = ink.r + (1.0f - ink.r) * lift;
                g = ink.g + (1.0f - ink.g) * lift;
                b = ink.b + (1.0f - ink.b) * lift;
            }
            out_a = a * ig_clampf(ink.a, 0.0f, 1.0f);
        }

        out_rgba8[i * 4u + 0u] = f_to_u8(r);
        out_rgba8[i * 4u + 1u] = f_to_u8(g);
        out_rgba8[i * 4u + 2u] = f_to_u8(b);
        out_rgba8[i * 4u + 3u] = f_to_u8(out_a);
    }
}
