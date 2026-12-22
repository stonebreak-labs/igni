#include "ig_internal.h"

#include <math.h>
#include <string.h>

#define IG_VEC_PI  3.14159265358979323846f
#define IG_VEC_TAU 6.28318530717958647692f

/* ==================== Growable Path Builder ==================== */

void ig_path_init(ig_path_t *p, ig_alloc_t alloc) {
    if (!p) return;
    memset(p, 0, sizeof(*p));
    p->alloc = alloc.realloc_fn ? alloc : ig_alloc_default();
}

void ig_path_free(ig_path_t *p) {
    if (!p) return;
    ig_mem_free(&p->alloc, p->cmds);
    p->cmds  = NULL;
    p->count = p->cap = 0u;
}

void ig_path_clear(ig_path_t *p) {
    if (p) p->count = 0u;
}

static bool ig_path_push(ig_path_t *p, ig_path_cmd_t cmd) {
    if (!p) return false;
    if (p->count >= p->cap) {
        uint32_t ncap = p->cap ? p->cap * 2u : 32u;
        ig_path_cmd_t *nc = (ig_path_cmd_t *)ig_mem_realloc(
            &p->alloc, p->cmds, (size_t)ncap * sizeof(ig_path_cmd_t));
        if (!nc) return false;
        p->cmds = nc;
        p->cap  = ncap;
    }
    p->cmds[p->count++] = cmd;
    return true;
}

bool ig_path_move_to(ig_path_t *p, float x, float y) {
    ig_path_cmd_t c = { IG_PATH_MOVE_TO, x, y, 0.0f, 0.0f, 0.0f, 0.0f };
    return ig_path_push(p, c);
}

bool ig_path_line_to(ig_path_t *p, float x, float y) {
    ig_path_cmd_t c = { IG_PATH_LINE_TO, x, y, 0.0f, 0.0f, 0.0f, 0.0f };
    return ig_path_push(p, c);
}

bool ig_path_quad_to(ig_path_t *p, float cx, float cy, float x, float y) {
    ig_path_cmd_t c = { IG_PATH_QUAD_TO, cx, cy, x, y, 0.0f, 0.0f };
    return ig_path_push(p, c);
}

bool ig_path_cubic_to(ig_path_t *p, float c1x, float c1y, float c2x, float c2y, float x, float y) {
    ig_path_cmd_t c = { IG_PATH_CUBIC_TO, c1x, c1y, c2x, c2y, x, y };
    return ig_path_push(p, c);
}

bool ig_path_close(ig_path_t *p) {
    ig_path_cmd_t c = { IG_PATH_CLOSE, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    return ig_path_push(p, c);
}

bool ig_path_arc(ig_path_t *p, float cx, float cy, float r, float a0, float a1, bool move_start) {
    if (!p || r <= 0.0f) return false;
    float da = a1 - a0;
    if (fabsf(da) < 1e-5f) return true;
    int segs = (int)ceilf(fabsf(da) / (IG_VEC_PI * 0.25f));
    if (segs < 1) segs = 1;
    if (segs > 32) segs = 32;

    float step = da / (float)segs;
    float half = step * 0.5f;
    float sin_h = sinf(half);
    float cos_h = cosf(half);
    float tan_q = (fabsf(cos_h) > 1e-5f) ? (sinf(step * 0.25f) / cosf(step * 0.25f)) : 0.0f;
    (void)sin_h;
    float k = (4.0f / 3.0f) * tan_q;

    float sx = cx + r * cosf(a0);
    float sy = cy + r * sinf(a0);
    if (move_start) {
        if (!ig_path_move_to(p, sx, sy)) return false;
    } else {
        if (!ig_path_line_to(p, sx, sy)) return false;
    }

    for (int i = 0; i < segs; i++) {
        float t0 = a0 + step * (float)i;
        float t1 = t0 + step;
        float c0 = cosf(t0), s0 = sinf(t0);
        float c1 = cosf(t1), s1 = sinf(t1);
        float x0 = cx + r * c0, y0 = cy + r * s0;
        float x3 = cx + r * c1, y3 = cy + r * s1;
        float x1 = x0 - k * r * s0;
        float y1 = y0 + k * r * c0;
        float x2 = x3 + k * r * s1;
        float y2 = y3 - k * r * c1;
        if (!ig_path_cubic_to(p, x1, y1, x2, y2, x3, y3)) return false;
    }
    return true;
}

bool ig_path_rect(ig_path_t *p, float x, float y, float w, float h) {
    return ig_path_move_to(p, x, y) &&
           ig_path_line_to(p, x + w, y) &&
           ig_path_line_to(p, x + w, y + h) &&
           ig_path_line_to(p, x, y + h) &&
           ig_path_close(p);
}

bool ig_path_rounded_rect(ig_path_t *p, float x, float y, float w, float h, float r) {
    if (!p || w <= 0.0f || h <= 0.0f) return false;
    float max_r = 0.5f * (w < h ? w : h);
    if (r < 0.0f) r = 0.0f;
    if (r > max_r) r = max_r;
    if (r <= 1e-3f) return ig_path_rect(p, x, y, w, h);

    const float k = 0.5522847498f * r;
    return ig_path_move_to(p, x + r, y) &&
           ig_path_line_to(p, x + w - r, y) &&
           ig_path_cubic_to(p, x + w - r + k, y, x + w, y + r - k, x + w, y + r) &&
           ig_path_line_to(p, x + w, y + h - r) &&
           ig_path_cubic_to(p, x + w, y + h - r + k, x + w - r + k, y + h, x + w - r, y + h) &&
           ig_path_line_to(p, x + r, y + h) &&
           ig_path_cubic_to(p, x + r - k, y + h, x, y + h - r + k, x, y + h - r) &&
           ig_path_line_to(p, x, y + r) &&
           ig_path_cubic_to(p, x, y + r - k, x + r - k, y, x + r, y) &&
           ig_path_close(p);
}

bool ig_path_circle(ig_path_t *p, float cx, float cy, float r) {
    return ig_path_arc(p, cx, cy, r, 0.0f, IG_VEC_TAU, true) && ig_path_close(p);
}

/* ==================== Tessellated Mesh Helpers ==================== */

void ig_vec_mesh_init(ig_vec_mesh_t *m, ig_alloc_t alloc) {
    if (!m) return;
    memset(m, 0, sizeof(*m));
    m->alloc = alloc.realloc_fn ? alloc : ig_alloc_default();
}

void ig_vec_mesh_free(ig_vec_mesh_t *m) {
    if (!m) return;
    ig_mem_free(&m->alloc, m->verts);
    ig_mem_free(&m->alloc, m->indices);
    m->verts     = NULL;
    m->indices   = NULL;
    m->vtx_count = m->vtx_cap = 0u;
    m->idx_count = m->idx_cap = 0u;
}

void ig_vec_mesh_clear(ig_vec_mesh_t *m) {
    if (!m) return;
    m->vtx_count = 0u;
    m->idx_count = 0u;
}

static uint32_t ig_mesh_add_vtx(ig_vec_mesh_t *m, float x, float y, ig_rgba_t c) {
    if (m->vtx_count >= m->vtx_cap) {
        uint32_t ncap = m->vtx_cap ? m->vtx_cap * 2u : 256u;
        ig_vec_vtx_t *nv = (ig_vec_vtx_t *)ig_mem_realloc(
            &m->alloc, m->verts, (size_t)ncap * sizeof(ig_vec_vtx_t));
        if (!nv) return UINT32_MAX;
        m->verts   = nv;
        m->vtx_cap = ncap;
    }
    uint32_t idx = m->vtx_count++;
    m->verts[idx].x = x;
    m->verts[idx].y = y;
    m->verts[idx].r = c.r;
    m->verts[idx].g = c.g;
    m->verts[idx].b = c.b;
    m->verts[idx].a = c.a;
    return idx;
}

static bool ig_mesh_add_tri(ig_vec_mesh_t *m, uint32_t a, uint32_t b, uint32_t c) {
    if (a == UINT32_MAX || b == UINT32_MAX || c == UINT32_MAX) return false;
    if (m->idx_count + 3u > m->idx_cap) {
        uint32_t ncap = m->idx_cap ? m->idx_cap * 2u : 512u;
        while (ncap < m->idx_count + 3u) ncap *= 2u;
        uint32_t *ni = (uint32_t *)ig_mem_realloc(
            &m->alloc, m->indices, (size_t)ncap * sizeof(uint32_t));
        if (!ni) return false;
        m->indices = ni;
        m->idx_cap = ncap;
    }
    m->indices[m->idx_count++] = a;
    m->indices[m->idx_count++] = b;
    m->indices[m->idx_count++] = c;
    return true;
}

/* ==================== Polyline Flattening ==================== */

typedef struct {
    ig_vec2_t *pts;
    uint32_t    count;
    uint32_t    cap;
    bool        closed;
    ig_alloc_t alloc;
} ig_poly_t;

static void ig_poly_free(ig_poly_t *pl) {
    ig_mem_free(&pl->alloc, pl->pts);
    pl->pts   = NULL;
    pl->count = pl->cap = 0u;
    pl->closed = false;
}

static bool ig_poly_push(ig_poly_t *pl, float x, float y) {
    if (pl->count > 0u) {
        float dx = x - pl->pts[pl->count - 1u].x;
        float dy = y - pl->pts[pl->count - 1u].y;
        if (dx * dx + dy * dy < 1e-4f) return true;
    }
    if (pl->count >= pl->cap) {
        uint32_t ncap = pl->cap ? pl->cap * 2u : 64u;
        ig_vec2_t *np = (ig_vec2_t *)ig_mem_realloc(
            &pl->alloc, pl->pts, (size_t)ncap * sizeof(ig_vec2_t));
        if (!np) return false;
        pl->pts = np;
        pl->cap = ncap;
    }
    pl->pts[pl->count].x = x;
    pl->pts[pl->count].y = y;
    pl->count++;
    return true;
}

static bool ig_flatten_quad(ig_poly_t *pl, float x0, float y0,
                             float cx, float cy, float x1, float y1, int depth) {
    float mx = 0.5f * (x0 + x1) - cx;
    float my = 0.5f * (y0 + y1) - cy;
    float d2 = mx * mx + my * my;
    if (d2 <= 0.014f || depth >= 8) {
        return ig_poly_push(pl, x1, y1);
    }
    float x01 = 0.5f * (x0 + cx), y01 = 0.5f * (y0 + cy);
    float x12 = 0.5f * (cx + x1), y12 = 0.5f * (cy + y1);
    float xm  = 0.5f * (x01 + x12), ym = 0.5f * (y01 + y12);
    return ig_flatten_quad(pl, x0, y0, x01, y01, xm, ym, depth + 1) &&
           ig_flatten_quad(pl, xm, ym, x12, y12, x1, y1, depth + 1);
}

static bool ig_flatten_cubic(ig_poly_t *pl, float x0, float y0,
                              float x1, float y1, float x2, float y2,
                              float x3, float y3, int depth) {
    float dx = x3 - x0, dy = y3 - y0;
    float d2 = fabsf((x1 - x3) * dy - (y1 - y3) * dx);
    float d3 = fabsf((x2 - x3) * dy - (y2 - y3) * dx);
    float flat = (d2 + d3) * (d2 + d3);
    float len2 = dx * dx + dy * dy;
    if ((flat <= 0.014f * (len2 + 1.0f) && depth >= 1) || depth >= 8) {
        return ig_poly_push(pl, x3, y3);
    }
    float x01  = 0.5f * (x0 + x1),   y01  = 0.5f * (y0 + y1);
    float x12  = 0.5f * (x1 + x2),   y12  = 0.5f * (y1 + y2);
    float x23  = 0.5f * (x2 + x3),   y23  = 0.5f * (y2 + y3);
    float x012 = 0.5f * (x01 + x12), y012 = 0.5f * (y01 + y12);
    float x123 = 0.5f * (x12 + x23), y123 = 0.5f * (y12 + y23);
    float xm   = 0.5f * (x012 + x123), ym = 0.5f * (y012 + y123);
    return ig_flatten_cubic(pl, x0, y0, x01, y01, x012, y012, xm, ym, depth + 1) &&
           ig_flatten_cubic(pl, xm, ym, x123, y123, x23, y23, x3, y3, depth + 1);
}

/* ==================== Ear-Clipping Polygon Fill + AA Fringe ==================== */

static float ig_cross2(ig_vec2_t a, ig_vec2_t b, ig_vec2_t c) {
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

static bool ig_pt_in_tri(ig_vec2_t p, ig_vec2_t a, ig_vec2_t b, ig_vec2_t c, float sign) {
    float c1 = ig_cross2(a, b, p) * sign;
    float c2 = ig_cross2(b, c, p) * sign;
    float c3 = ig_cross2(c, a, p) * sign;
    return c1 >= -1e-4f && c2 >= -1e-4f && c3 >= -1e-4f;
}

static bool ig_tessellate_poly_fill(const ig_poly_t *pl, ig_rgba_t color,
                                     float aa_px, ig_vec_mesh_t *mesh) {
    uint32_t n = pl->count;
    if (n > 1u) {
        float dx = pl->pts[0].x - pl->pts[n - 1u].x;
        float dy = pl->pts[0].y - pl->pts[n - 1u].y;
        if (dx * dx + dy * dy < 1e-4f) n--;
    }
    if (n < 3u || color.a <= 1e-4f) return true;

    /* Compute signed area to orient CCW/CW */
    float area2 = 0.0f;
    for (uint32_t i = 0u; i < n; i++) {
        ig_vec2_t p0 = pl->pts[i];
        ig_vec2_t p1 = pl->pts[(i + 1u) % n];
        area2 += p0.x * p1.y - p1.x * p0.y;
    }
    if (fabsf(area2) < 1e-5f) return true;
    float sign = (area2 >= 0.0f) ? 1.0f : -1.0f;

    /* Emit interior vertices */
    uint32_t base_vtx = mesh->vtx_count;
    for (uint32_t i = 0u; i < n; i++) {
        if (ig_mesh_add_vtx(mesh, pl->pts[i].x, pl->pts[i].y, color) == UINT32_MAX) {
            return false;
        }
    }

    /* Ear-clipping index ring */
    uint32_t stack_ring[128];
    uint32_t *ring = stack_ring;
    if (n > 128u) {
        ring = (uint32_t *)ig_mem_realloc(&mesh->alloc, NULL, (size_t)n * sizeof(uint32_t));
        if (!ring) return false;
    }
    for (uint32_t i = 0u; i < n; i++) ring[i] = i;

    uint32_t rem = n;
    uint32_t guard = 0u;
    uint32_t max_guard = n * n + 16u;
    while (rem > 3u && guard < max_guard) {
        guard++;
        bool clipped = false;
        for (uint32_t i = 0u; i < rem; i++) {
            uint32_t ip = (i + rem - 1u) % rem;
            uint32_t in = (i + 1u) % rem;
            uint32_t vi_p = ring[ip], vi_c = ring[i], vi_n = ring[in];
            ig_vec2_t a = pl->pts[vi_p];
            ig_vec2_t b = pl->pts[vi_c];
            ig_vec2_t c = pl->pts[vi_n];
            if (ig_cross2(a, b, c) * sign <= 1e-5f) continue;

            bool has_inside = false;
            for (uint32_t j = 0u; j < rem; j++) {
                if (j == ip || j == i || j == in) continue;
                uint32_t vj = ring[j];
                if (ig_pt_in_tri(pl->pts[vj], a, b, c, sign)) {
                    has_inside = true;
                    break;
                }
            }
            if (!has_inside) {
                if (!ig_mesh_add_tri(mesh, base_vtx + vi_p, base_vtx + vi_c, base_vtx + vi_n)) {
                    if (ring != stack_ring) ig_mem_free(&mesh->alloc, ring);
                    return false;
                }
                for (uint32_t k = i; k + 1u < rem; k++) ring[k] = ring[k + 1u];
                rem--;
                clipped = true;
                break;
            }
        }
        if (!clipped) {
            /* Degenerate/collinear fallback: clip best-angle vertex safely */
            uint32_t best = 0u;
            float best_cross = -1e30f;
            for (uint32_t i = 0u; i < rem; i++) {
                uint32_t ip = (i + rem - 1u) % rem;
                uint32_t in = (i + 1u) % rem;
                float cr = ig_cross2(pl->pts[ring[ip]], pl->pts[ring[i]], pl->pts[ring[in]]) * sign;
                if (cr > best_cross) { best_cross = cr; best = i; }
            }
            uint32_t ip = (best + rem - 1u) % rem;
            uint32_t in = (best + 1u) % rem;
            (void)ig_mesh_add_tri(mesh, base_vtx + ring[ip], base_vtx + ring[best], base_vtx + ring[in]);
            for (uint32_t k = best; k + 1u < rem; k++) ring[k] = ring[k + 1u];
            rem--;
        }
    }
    if (rem == 3u) {
        (void)ig_mesh_add_tri(mesh, base_vtx + ring[0], base_vtx + ring[1], base_vtx + ring[2]);
    }
    if (ring != stack_ring) ig_mem_free(&mesh->alloc, ring);

    /* Analytical 1px outward AA fringe strip along perimeter */
    if (aa_px > 0.05f) {
        ig_rgba_t fade = ig_rgba(color.r, color.g, color.b, 0.0f);
        uint32_t fringe_base = mesh->vtx_count;
        for (uint32_t i = 0u; i < n; i++) {
            ig_vec2_t pp = pl->pts[(i + n - 1u) % n];
            ig_vec2_t pc = pl->pts[i];
            ig_vec2_t pn = pl->pts[(i + 1u) % n];

            float e0x = pc.x - pp.x, e0y = pc.y - pp.y;
            float l0 = sqrtf(e0x * e0x + e0y * e0y);
            float e1x = pn.x - pc.x, e1y = pn.y - pc.y;
            float l1 = sqrtf(e1x * e1x + e1y * e1y);
            if (l0 > 1e-5f) { e0x /= l0; e0y /= l0; }
            if (l1 > 1e-5f) { e1x /= l1; e1y /= l1; }

            /* Outward normals (for sign > 0 CCW in screen coords Y-down, outward is (ey, -ex)) */
            float n0x =  e0y * sign, n0y = -e0x * sign;
            float n1x =  e1y * sign, n1y = -e1x * sign;
            float nx = n0x + n1x, ny = n0y + n1y;
            float nl = sqrtf(nx * nx + ny * ny);
            float scale = aa_px;
            if (nl > 1e-4f) {
                nx /= nl; ny /= nl;
                float dot = nx * n0x + ny * n0y;
                if (dot > 0.35f) scale = aa_px / dot;
                if (scale > aa_px * 2.2f) scale = aa_px * 2.2f;
            } else {
                nx = n0x; ny = n0y;
            }
            if (ig_mesh_add_vtx(mesh, pc.x + nx * scale, pc.y + ny * scale, fade) == UINT32_MAX) {
                return false;
            }
        }
        for (uint32_t i = 0u; i < n; i++) {
            uint32_t j = (i + 1u) % n;
            uint32_t i0 = base_vtx + i, i1 = base_vtx + j;
            uint32_t o0 = fringe_base + i, o1 = fringe_base + j;
            if (!ig_mesh_add_tri(mesh, i0, o0, o1) || !ig_mesh_add_tri(mesh, i0, o1, i1)) {
                return false;
            }
        }
    }
    return true;
}

/* ==================== AA Stroke Expansion ==================== */

static bool ig_tessellate_poly_stroke(const ig_poly_t *pl, float stroke_w,
                                       ig_rgba_t color, float aa_px, ig_vec_mesh_t *mesh) {
    uint32_t n = pl->count;
    bool closed = pl->closed;
    if (closed && n > 1u) {
        float dx = pl->pts[0].x - pl->pts[n - 1u].x;
        float dy = pl->pts[0].y - pl->pts[n - 1u].y;
        if (dx * dx + dy * dy < 1e-4f) n--;
    }
    if (n < 2u || stroke_w <= 1e-4f || color.a <= 1e-4f) return true;

    float aa = aa_px > 0.05f ? aa_px : 0.0f;
    float alpha = color.a;
    float core_half = 0.5f * stroke_w - 0.5f * aa;
    if (core_half < 0.0f) {
        /* Subpixel thin line: preserve optical energy by attenuating peak alpha */
        alpha *= ig_clampf(stroke_w / (aa > 1e-4f ? aa : 1.0f), 0.15f, 1.0f);
        core_half = 0.05f;
    }
    float outer_half = core_half + aa;
    ig_rgba_t c_core = ig_rgba(color.r, color.g, color.b, alpha);
    ig_rgba_t c_fade = ig_rgba(color.r, color.g, color.b, 0.0f);

    uint32_t segs = closed ? n : (n - 1u);
    /* Emit each segment cleanly with beveled/round joins and round caps on open ends */
    for (uint32_t s = 0u; s < segs; s++) {
        ig_vec2_t p0 = pl->pts[s];
        ig_vec2_t p1 = pl->pts[(s + 1u) % n];
        float dx = p1.x - p0.x, dy = p1.y - p0.y;
        float len = sqrtf(dx * dx + dy * dy);
        if (len < 1e-5f) continue;
        float tx = dx / len, ty = dy / len;
        float nx = -ty, ny = tx;

        /* 4 vertices per endpoint: outer_L, core_L, core_R, outer_R */
        uint32_t v0_ol = ig_mesh_add_vtx(mesh, p0.x + nx * outer_half, p0.y + ny * outer_half, c_fade);
        uint32_t v0_cl = ig_mesh_add_vtx(mesh, p0.x + nx * core_half,  p0.y + ny * core_half,  c_core);
        uint32_t v0_cr = ig_mesh_add_vtx(mesh, p0.x - nx * core_half,  p0.y - ny * core_half,  c_core);
        uint32_t v0_or = ig_mesh_add_vtx(mesh, p0.x - nx * outer_half, p0.y - ny * outer_half, c_fade);

        uint32_t v1_ol = ig_mesh_add_vtx(mesh, p1.x + nx * outer_half, p1.y + ny * outer_half, c_fade);
        uint32_t v1_cl = ig_mesh_add_vtx(mesh, p1.x + nx * core_half,  p1.y + ny * core_half,  c_core);
        uint32_t v1_cr = ig_mesh_add_vtx(mesh, p1.x - nx * core_half,  p1.y - ny * core_half,  c_core);
        uint32_t v1_or = ig_mesh_add_vtx(mesh, p1.x - nx * outer_half, p1.y - ny * outer_half, c_fade);

        /* Core quad */
        if (!ig_mesh_add_tri(mesh, v0_cl, v0_cr, v1_cr) ||
            !ig_mesh_add_tri(mesh, v0_cl, v1_cr, v1_cl)) return false;

        /* AA fringes */
        if (aa > 0.05f) {
            if (!ig_mesh_add_tri(mesh, v0_ol, v0_cl, v1_cl) ||
                !ig_mesh_add_tri(mesh, v0_ol, v1_cl, v1_ol) ||
                !ig_mesh_add_tri(mesh, v0_cr, v0_or, v1_or) ||
                !ig_mesh_add_tri(mesh, v0_cr, v1_or, v1_cr)) return false;
        }
    }

    /* Round joints / caps at every vertex so polyline bends & endpoints are seamless */
    int cap_steps = stroke_w >= 4.0f ? 10 : 6;
    for (uint32_t i = 0u; i < n; i++) {
        ig_vec2_t pc = pl->pts[i];
        uint32_t vc = ig_mesh_add_vtx(mesh, pc.x, pc.y, c_core);
        uint32_t prev_in = UINT32_MAX, prev_out = UINT32_MAX;
        uint32_t first_in = UINT32_MAX, first_out = UINT32_MAX;
        for (int k = 0; k < cap_steps; k++) {
            float ang = IG_VEC_TAU * ((float)k / (float)cap_steps);
            float ca = cosf(ang), sa = sinf(ang);
            uint32_t vin  = ig_mesh_add_vtx(mesh, pc.x + ca * core_half,  pc.y + sa * core_half,  c_core);
            uint32_t vout = (aa > 0.05f)
                          ? ig_mesh_add_vtx(mesh, pc.x + ca * outer_half, pc.y + sa * outer_half, c_fade)
                          : vin;
            if (k == 0) {
                first_in = vin; first_out = vout;
            } else {
                if (!ig_mesh_add_tri(mesh, vc, prev_in, vin)) return false;
                if (aa > 0.05f) {
                    if (!ig_mesh_add_tri(mesh, prev_in, prev_out, vout) ||
                        !ig_mesh_add_tri(mesh, prev_in, vout, vin)) return false;
                }
            }
            prev_in = vin; prev_out = vout;
        }
        if (first_in != UINT32_MAX && prev_in != UINT32_MAX) {
            if (!ig_mesh_add_tri(mesh, vc, prev_in, first_in)) return false;
            if (aa > 0.05f) {
                if (!ig_mesh_add_tri(mesh, prev_in, prev_out, first_out) ||
                    !ig_mesh_add_tri(mesh, prev_in, first_out, first_in)) return false;
            }
        }
    }
    return true;
}

/* ==================== Path Command Driver ==================== */

static bool ig_run_path_tessellation(const ig_path_cmd_t *cmds, uint32_t count,
                                      float ox, float oy, float sx, float sy,
                                      bool is_stroke, float stroke_w,
                                      ig_rgba_t color, float aa_px, ig_vec_mesh_t *mesh) {
    if (!cmds || count == 0u || !mesh || color.a <= 1e-4f) return true;

    ig_poly_t pl;
    memset(&pl, 0, sizeof(pl));
    pl.alloc = mesh->alloc;

    float cur_x = ox, cur_y = oy;
    float start_x = ox, start_y = oy;
    bool ok = true;

    for (uint32_t i = 0u; i < count && ok; i++) {
        const ig_path_cmd_t *c = &cmds[i];
        switch (c->op) {
            case IG_PATH_MOVE_TO:
                if (pl.count >= 2u) {
                    if (is_stroke) {
                        ok = ig_tessellate_poly_stroke(&pl, stroke_w, color, aa_px, mesh);
                    } else if (pl.closed) {
                        ok = ig_tessellate_poly_fill(&pl, color, aa_px, mesh);
                    }
                }
                pl.count = 0u;
                pl.closed = false;
                cur_x = start_x = ox + c->x0 * sx;
                cur_y = start_y = oy + c->y0 * sy;
                ok = ok && ig_poly_push(&pl, cur_x, cur_y);
                break;

            case IG_PATH_LINE_TO: {
                float x = ox + c->x0 * sx;
                float y = oy + c->y0 * sy;
                ok = ig_poly_push(&pl, x, y);
                cur_x = x; cur_y = y;
                break;
            }

            case IG_PATH_QUAD_TO: {
                float cx = ox + c->x0 * sx, cy = oy + c->y0 * sy;
                float x1 = ox + c->x1 * sx, y1 = oy + c->y1 * sy;
                ok = ig_flatten_quad(&pl, cur_x, cur_y, cx, cy, x1, y1, 0);
                cur_x = x1; cur_y = y1;
                break;
            }

            case IG_PATH_CUBIC_TO: {
                float x1 = ox + c->x0 * sx, y1 = oy + c->y0 * sy;
                float x2 = ox + c->x1 * sx, y2 = oy + c->y1 * sy;
                float x3 = ox + c->x2 * sx, y3 = oy + c->y2 * sy;
                ok = ig_flatten_cubic(&pl, cur_x, cur_y, x1, y1, x2, y2, x3, y3, 0);
                cur_x = x3; cur_y = y3;
                break;
            }

            case IG_PATH_CLOSE:
                pl.closed = true;
                cur_x = start_x; cur_y = start_y;
                if (pl.count >= 2u) {
                    ok = is_stroke
                       ? ig_tessellate_poly_stroke(&pl, stroke_w, color, aa_px, mesh)
                       : ig_tessellate_poly_fill(&pl, color, aa_px, mesh);
                }
                pl.count = 0u;
                pl.closed = false;
                break;
        }
    }

    if (ok && pl.count >= 2u) {
        if (is_stroke) {
            ok = ig_tessellate_poly_stroke(&pl, stroke_w, color, aa_px, mesh);
        } else if (pl.closed) {
            ok = ig_tessellate_poly_fill(&pl, color, aa_px, mesh);
        }
    }
    ig_poly_free(&pl);
    return ok;
}

bool ig_vec_tessellate_fill(const ig_path_cmd_t *cmds, uint32_t count,
                             float ox, float oy, float sx, float sy,
                             ig_rgba_t color, float aa_px, ig_vec_mesh_t *mesh) {
    return ig_run_path_tessellation(cmds, count, ox, oy, sx, sy, false, 0.0f, color, aa_px, mesh);
}

bool ig_vec_tessellate_stroke(const ig_path_cmd_t *cmds, uint32_t count,
                               float ox, float oy, float sx, float sy,
                               float stroke_w, ig_rgba_t color, float aa_px,
                               ig_vec_mesh_t *mesh) {
    return ig_run_path_tessellation(cmds, count, ox, oy, sx, sy, true, stroke_w, color, aa_px, mesh);
}

/* ==================== Curated Built-in 24x24 Crisp Vector Icon Library ==================== */

bool ig_icon_build_path(ig_icon_t icon, ig_path_t *f, ig_path_t *s, float *out_stroke_w) {
    if (f) ig_path_clear(f);
    if (s) ig_path_clear(s);
    if (out_stroke_w) *out_stroke_w = 2.0f;

    switch (icon) {
        case IG_ICON_PLUS:
            if (s) {
                ig_path_move_to(s, 12.0f, 5.0f); ig_path_line_to(s, 12.0f, 19.0f);
                ig_path_move_to(s, 5.0f, 12.0f); ig_path_line_to(s, 19.0f, 12.0f);
            }
            return true;

        case IG_ICON_MINUS:
            if (s) {
                ig_path_move_to(s, 5.0f, 12.0f); ig_path_line_to(s, 19.0f, 12.0f);
            }
            return true;

        case IG_ICON_CLOSE:
            if (s) {
                ig_path_move_to(s, 6.0f, 6.0f);  ig_path_line_to(s, 18.0f, 18.0f);
                ig_path_move_to(s, 18.0f, 6.0f); ig_path_line_to(s, 6.0f, 18.0f);
            }
            return true;

        case IG_ICON_CHECK:
            if (s) {
                ig_path_move_to(s, 4.5f, 12.5f);
                ig_path_line_to(s, 9.5f, 17.5f);
                ig_path_line_to(s, 19.5f, 6.5f);
            }
            return true;

        case IG_ICON_CHEVRON_RIGHT:
            if (s) {
                ig_path_move_to(s, 9.0f, 6.0f);
                ig_path_line_to(s, 15.0f, 12.0f);
                ig_path_line_to(s, 9.0f, 18.0f);
            }
            return true;

        case IG_ICON_CHEVRON_DOWN:
            if (s) {
                ig_path_move_to(s, 6.0f, 9.0f);
                ig_path_line_to(s, 12.0f, 15.0f);
                ig_path_line_to(s, 18.0f, 9.0f);
            }
            return true;

        case IG_ICON_CHEVRON_UP:
            if (s) {
                ig_path_move_to(s, 6.0f, 15.0f);
                ig_path_line_to(s, 12.0f, 9.0f);
                ig_path_line_to(s, 18.0f, 15.0f);
            }
            return true;

        case IG_ICON_CHEVRON_LEFT:
            if (s) {
                ig_path_move_to(s, 15.0f, 6.0f);
                ig_path_line_to(s, 9.0f, 12.0f);
                ig_path_line_to(s, 15.0f, 18.0f);
            }
            return true;

        case IG_ICON_ARROW_RIGHT:
            if (s) {
                ig_path_move_to(s, 5.0f, 12.0f); ig_path_line_to(s, 19.0f, 12.0f);
                ig_path_move_to(s, 13.0f, 6.0f); ig_path_line_to(s, 19.0f, 12.0f);
                ig_path_line_to(s, 13.0f, 18.0f);
            }
            return true;

        case IG_ICON_SEARCH:
            if (s) {
                ig_path_circle(s, 10.5f, 10.5f, 6.5f);
                ig_path_move_to(s, 15.5f, 15.5f);
                ig_path_line_to(s, 20.5f, 20.5f);
            }
            return true;

        case IG_ICON_SUN:
            if (s) {
                ig_path_circle(s, 12.0f, 12.0f, 4.2f);
                for (int i = 0; i < 8; i++) {
                    float a = (float)i * (IG_VEC_TAU / 8.0f);
                    float ca = cosf(a), sa = sinf(a);
                    ig_path_move_to(s, 12.0f + ca * 7.2f, 12.0f + sa * 7.2f);
                    ig_path_line_to(s, 12.0f + ca * 9.8f, 12.0f + sa * 9.8f);
                }
            }
            return true;

        case IG_ICON_MOON:
            if (s) {
                ig_path_arc(s, 12.5f, 12.0f, 7.5f, 0.35f, 4.45f, true);
                ig_path_arc(s, 16.0f, 9.2f, 5.8f, 3.85f, 1.35f, false);
                ig_path_close(s);
            }
            return true;

        case IG_ICON_SUN_MOON:
            if (s) {
                ig_path_circle(s, 12.0f, 12.0f, 5.2f);
                for (int i = 0; i < 8; i++) {
                    float a = (float)i * (IG_VEC_TAU / 8.0f);
                    float ca = cosf(a), sa = sinf(a);
                    ig_path_move_to(s, 12.0f + ca * 8.0f, 12.0f + sa * 8.0f);
                    ig_path_line_to(s, 12.0f + ca * 10.0f, 12.0f + sa * 10.0f);
                }
            }
            if (f) {
                ig_path_arc(f, 12.0f, 12.0f, 5.0f, -IG_VEC_PI * 0.5f, IG_VEC_PI * 0.5f, true);
                ig_path_close(f);
            }
            return true;

        case IG_ICON_SETTINGS:
            if (s) {
                ig_path_circle(s, 12.0f, 12.0f, 3.2f);
                ig_path_circle(s, 12.0f, 12.0f, 7.0f);
                for (int i = 0; i < 6; i++) {
                    float a = (float)i * (IG_VEC_TAU / 6.0f);
                    float ca = cosf(a), sa = sinf(a);
                    ig_path_move_to(s, 12.0f + ca * 7.2f, 12.0f + sa * 7.2f);
                    ig_path_line_to(s, 12.0f + ca * 10.2f, 12.0f + sa * 10.2f);
                }
            }
            return true;

        case IG_ICON_PLAY:
            if (f) {
                ig_path_move_to(f, 7.0f, 5.0f);
                ig_path_line_to(f, 19.5f, 12.0f);
                ig_path_line_to(f, 7.0f, 19.0f);
                ig_path_close(f);
            }
            return true;

        case IG_ICON_PAUSE:
            if (f) {
                ig_path_rounded_rect(f, 6.0f, 5.0f, 4.2f, 14.0f, 1.0f);
                ig_path_rounded_rect(f, 13.8f, 5.0f, 4.2f, 14.0f, 1.0f);
            }
            return true;

        case IG_ICON_FOLDER:
            if (s) {
                ig_path_move_to(s, 3.5f, 6.5f);
                ig_path_line_to(s, 9.5f, 6.5f);
                ig_path_line_to(s, 11.5f, 9.0f);
                ig_path_line_to(s, 20.5f, 9.0f);
                ig_path_line_to(s, 20.5f, 18.5f);
                ig_path_line_to(s, 3.5f, 18.5f);
                ig_path_close(s);
            }
            return true;

        case IG_ICON_FILE:
            if (s) {
                ig_path_move_to(s, 6.0f, 3.5f);
                ig_path_line_to(s, 14.0f, 3.5f);
                ig_path_line_to(s, 18.5f, 8.0f);
                ig_path_line_to(s, 18.5f, 20.5f);
                ig_path_line_to(s, 6.0f, 20.5f);
                ig_path_close(s);
                ig_path_move_to(s, 13.5f, 3.5f);
                ig_path_line_to(s, 13.5f, 8.5f);
                ig_path_line_to(s, 18.5f, 8.5f);
            }
            return true;

        case IG_ICON_CODE:
            if (s) {
                ig_path_move_to(s, 8.0f, 7.5f);  ig_path_line_to(s, 3.5f, 12.0f); ig_path_line_to(s, 8.0f, 16.5f);
                ig_path_move_to(s, 16.0f, 7.5f); ig_path_line_to(s, 20.5f, 12.0f); ig_path_line_to(s, 16.0f, 16.5f);
                ig_path_move_to(s, 13.8f, 5.5f); ig_path_line_to(s, 10.2f, 18.5f);
            }
            return true;

        case IG_ICON_TERMINAL:
            if (s) {
                ig_path_rounded_rect(s, 3.0f, 4.5f, 18.0f, 15.0f, 2.5f);
                ig_path_move_to(s, 7.0f, 9.5f);  ig_path_line_to(s, 10.5f, 12.5f); ig_path_line_to(s, 7.0f, 15.5f);
                ig_path_move_to(s, 12.5f, 15.5f); ig_path_line_to(s, 17.0f, 15.5f);
            }
            return true;

        case IG_ICON_SLIDERS:
            if (s) {
                ig_path_move_to(s, 4.0f, 7.0f);  ig_path_line_to(s, 20.0f, 7.0f);
                ig_path_move_to(s, 4.0f, 12.0f); ig_path_line_to(s, 20.0f, 12.0f);
                ig_path_move_to(s, 4.0f, 17.0f); ig_path_line_to(s, 20.0f, 17.0f);
            }
            if (f) {
                ig_path_circle(f, 9.0f, 7.0f, 2.2f);
                ig_path_circle(f, 15.5f, 12.0f, 2.2f);
                ig_path_circle(f, 10.5f, 17.0f, 2.2f);
            }
            return true;

        case IG_ICON_LAYERS:
            if (s) {
                ig_path_move_to(s, 12.0f, 4.0f);
                ig_path_line_to(s, 20.5f, 8.5f);
                ig_path_line_to(s, 12.0f, 13.0f);
                ig_path_line_to(s, 3.5f, 8.5f);
                ig_path_close(s);
                ig_path_move_to(s, 3.5f, 12.5f);
                ig_path_line_to(s, 12.0f, 17.0f);
                ig_path_line_to(s, 20.5f, 12.5f);
                ig_path_move_to(s, 3.5f, 16.5f);
                ig_path_line_to(s, 12.0f, 21.0f);
                ig_path_line_to(s, 20.5f, 16.5f);
            }
            return true;

        case IG_ICON_SPARKLES:
            if (f) {
                /* 4-point crisp geometric star */
                ig_path_move_to(f, 12.0f, 3.0f);
                ig_path_quad_to(f, 12.5f, 11.5f, 21.0f, 12.0f);
                ig_path_quad_to(f, 12.5f, 12.5f, 12.0f, 21.0f);
                ig_path_quad_to(f, 11.5f, 12.5f, 3.0f, 12.0f);
                ig_path_quad_to(f, 11.5f, 11.5f, 12.0f, 3.0f);
                ig_path_close(f);
            }
            if (s) {
                ig_path_move_to(s, 18.5f, 4.0f); ig_path_line_to(s, 18.5f, 7.5f);
                ig_path_move_to(s, 16.75f, 5.75f); ig_path_line_to(s, 20.25f, 5.75f);
            }
            if (out_stroke_w) *out_stroke_w = 1.6f;
            return true;

        case IG_ICON_COPY:
            if (s) {
                ig_path_rounded_rect(s, 9.0f, 9.0f, 11.0f, 11.0f, 2.0f);
                ig_path_move_to(s, 15.0f, 9.0f);
                ig_path_line_to(s, 15.0f, 5.5f);
                ig_path_line_to(s, 5.0f, 5.5f);
                ig_path_line_to(s, 5.0f, 15.5f);
                ig_path_line_to(s, 9.0f, 15.5f);
            }
            return true;

        case IG_ICON_WINDOW:
            if (s) {
                ig_path_rounded_rect(s, 3.5f, 4.5f, 17.0f, 15.0f, 2.2f);
                ig_path_move_to(s, 3.5f, 9.2f);
                ig_path_line_to(s, 20.5f, 9.2f);
            }
            if (f) {
                ig_path_circle(f, 6.8f, 6.9f, 0.95f);
                ig_path_circle(f, 9.8f, 6.9f, 0.95f);
            }
            return true;

        case IG_ICON_MENU:
            if (s) {
                ig_path_move_to(s, 4.0f, 6.5f);  ig_path_line_to(s, 20.0f, 6.5f);
                ig_path_move_to(s, 4.0f, 12.0f); ig_path_line_to(s, 20.0f, 12.0f);
                ig_path_move_to(s, 4.0f, 17.5f); ig_path_line_to(s, 20.0f, 17.5f);
            }
            return true;

        case IG_ICON_EXTERNAL_LINK:
            if (s) {
                ig_path_move_to(s, 14.0f, 4.5f); ig_path_line_to(s, 19.5f, 4.5f); ig_path_line_to(s, 19.5f, 10.0f);
                ig_path_move_to(s, 10.5f, 13.5f); ig_path_line_to(s, 19.5f, 4.5f);
                ig_path_move_to(s, 18.0f, 13.5f); ig_path_line_to(s, 18.0f, 19.5f);
                ig_path_line_to(s, 4.5f, 19.5f); ig_path_line_to(s, 4.5f, 6.0f);
                ig_path_line_to(s, 10.5f, 6.0f);
            }
            return true;

        case IG_ICON_EYE:
            if (s) {
                ig_path_move_to(s, 2.5f, 12.0f);
                ig_path_quad_to(s, 12.0f, 3.5f, 21.5f, 12.0f);
                ig_path_quad_to(s, 12.0f, 20.5f, 2.5f, 12.0f);
                ig_path_close(s);
            }
            if (f) {
                ig_path_circle(f, 12.0f, 12.0f, 3.0f);
            }
            return true;

        case IG_ICON_ZAP:
            if (f) {
                ig_path_move_to(f, 13.5f, 2.5f);
                ig_path_line_to(f, 4.5f, 13.5f);
                ig_path_line_to(f, 11.5f, 13.5f);
                ig_path_line_to(f, 10.5f, 21.5f);
                ig_path_line_to(f, 19.5f, 10.5f);
                ig_path_line_to(f, 12.5f, 10.5f);
                ig_path_close(f);
            }
            return true;

        case IG_ICON_MESSAGE:
            if (s) {
                /* Crisp 24x24 rounded speech bubble with bottom-left pin tail */
                ig_path_move_to(s, 20.5f, 14.5f);
                ig_path_quad_to(s, 20.5f, 16.8f, 18.2f, 16.8f);
                ig_path_line_to(s, 8.2f, 16.8f);
                ig_path_line_to(s, 3.8f, 20.5f);
                ig_path_line_to(s, 3.8f, 6.2f);
                ig_path_quad_to(s, 3.8f, 3.8f, 6.2f, 3.8f);
                ig_path_line_to(s, 18.2f, 3.8f);
                ig_path_quad_to(s, 20.5f, 3.8f, 20.5f, 6.2f);
                ig_path_close(s);
            }
            return true;

        case IG_ICON_INFO:
            if (s) {
                ig_path_circle(s, 12.0f, 12.0f, 8.8f);
                ig_path_move_to(s, 12.0f, 11.2f); ig_path_line_to(s, 12.0f, 16.5f);
            }
            if (f) {
                ig_path_circle(f, 12.0f, 7.8f, 1.15f);
            }
            return true;

        case IG_ICON_WARNING:
            if (s) {
                ig_path_move_to(s, 12.0f, 3.5f);
                ig_path_line_to(s, 21.0f, 19.5f);
                ig_path_line_to(s, 3.0f, 19.5f);
                ig_path_close(s);
                ig_path_move_to(s, 12.0f, 9.2f); ig_path_line_to(s, 12.0f, 14.0f);
            }
            if (f) {
                ig_path_circle(f, 12.0f, 16.9f, 1.1f);
            }
            return true;

        case IG_ICON_ERROR:
            if (s) {
                ig_path_circle(s, 12.0f, 12.0f, 8.8f);
                ig_path_move_to(s, 8.8f, 8.8f);  ig_path_line_to(s, 15.2f, 15.2f);
                ig_path_move_to(s, 15.2f, 8.8f); ig_path_line_to(s, 8.8f, 15.2f);
            }
            return true;

        case IG_ICON_NONE:
        default:
            return false;
    }
}

bool ig_icon_tessellate(ig_icon_t icon, ig_rect_t rect, ig_rgba_t color,
                         float aa_px, ig_vec_mesh_t *mesh) {
    if (!mesh || icon == IG_ICON_NONE || rect.w <= 0.0f || rect.h <= 0.0f || color.a <= 1e-4f) {
        return false;
    }
    ig_path_t fill_p, stroke_p;
    ig_path_init(&fill_p, mesh->alloc);
    ig_path_init(&stroke_p, mesh->alloc);
    float sw = 2.0f;

    bool ok = ig_icon_build_path(icon, &fill_p, &stroke_p, &sw);
    if (ok) {
        float sz = rect.w < rect.h ? rect.w : rect.h;
        float ox = rect.x + 0.5f * (rect.w - sz);
        float oy = rect.y + 0.5f * (rect.h - sz);
        float sc = sz / 24.0f;
        if (fill_p.count > 0u) {
            ok = ig_vec_tessellate_fill(fill_p.cmds, fill_p.count, ox, oy, sc, sc, color, aa_px, mesh);
        }
        if (ok && stroke_p.count > 0u) {
            float scaled_sw = sw * sc;
            if (scaled_sw < 1.15f) scaled_sw = 1.15f;
            ok = ig_vec_tessellate_stroke(stroke_p.cmds, stroke_p.count, ox, oy, sc, sc,
                                           scaled_sw, color, aa_px, mesh);
        }
    }

    ig_path_free(&fill_p);
    ig_path_free(&stroke_p);
    return ok;
}
