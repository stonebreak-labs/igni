#include "ig_asset_svg_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define IG_SVG_FLAT_TOL        0.15f
#define IG_SVG_MAX_CURVE_DEPTH 10
#define IG_SVG_MITER_LIMIT     4.0f

/* ==================== 2D Affine Matrix ==================== */

ig_svg_mat_t ig_svg_mat_ident(void) {
    ig_svg_mat_t m = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
    return m;
}

ig_svg_mat_t ig_svg_mat_mul(ig_svg_mat_t m1, ig_svg_mat_t m2) {
    ig_svg_mat_t r;
    r.a = m1.a * m2.a + m1.c * m2.b;
    r.b = m1.b * m2.a + m1.d * m2.b;
    r.c = m1.a * m2.c + m1.c * m2.d;
    r.d = m1.b * m2.c + m1.d * m2.d;
    r.e = m1.a * m2.e + m1.c * m2.f + m1.e;
    r.f = m1.b * m2.e + m1.d * m2.f + m1.f;
    return r;
}

ig_svg_pt_t ig_svg_mat_pt(ig_svg_mat_t m, float x, float y) {
    ig_svg_pt_t p;
    p.x = m.a * x + m.c * y + m.e;
    p.y = m.b * x + m.d * y + m.f;
    return p;
}

float ig_svg_mat_scale_est(ig_svg_mat_t m) {
    float det = fabsf(m.a * m.d - m.b * m.c);
    if (!isfinite(det) || det <= 1e-12f) return 1.0f;
    return sqrtf(det);
}

/* ==================== Polyline Storage ==================== */

void ig_svg_poly_clear(ig_svg_poly_t *p) {
    if (!p) return;
    p->pt_count   = 0u;
    p->sub_count  = 0u;
    p->overflowed = false;
}

void ig_svg_poly_free(ig_svg_poly_t *p) {
    if (!p) return;
    free(p->pts);
    free(p->subs);
    memset(p, 0, sizeof(*p));
}

static bool poly_push_pt(ig_svg_poly_t *p, float x, float y) {
    if (!p || p->overflowed || !isfinite(x) || !isfinite(y) ||
        fabsf(x) > 1e6f || fabsf(y) > 1e6f) {
        return false;
    }
    if (p->pt_count >= IG_SVG_MAX_POINTS) {
        p->overflowed = true;
        return false;
    }
    if (p->pt_count >= p->pt_cap) {
        uint32_t ncap = p->pt_cap ? p->pt_cap * 2u : 256u;
        if (ncap > IG_SVG_MAX_POINTS) ncap = IG_SVG_MAX_POINTS;
        ig_svg_pt_t *np = (ig_svg_pt_t *)realloc(p->pts, (size_t)ncap * sizeof(ig_svg_pt_t));
        if (!np) {
            p->overflowed = true;
            return false;
        }
        p->pts    = np;
        p->pt_cap = ncap;
    }
    p->pts[p->pt_count].x = x;
    p->pts[p->pt_count].y = y;
    p->pt_count++;
    return true;
}

bool ig_svg_poly_move(ig_svg_poly_t *p, float x, float y) {
    if (!p || p->overflowed || !isfinite(x) || !isfinite(y)) return false;
    if (p->sub_count >= IG_SVG_MAX_SUBPATHS) {
        p->overflowed = true;
        return false;
    }
    if (p->sub_count >= p->sub_cap) {
        uint32_t ncap = p->sub_cap ? p->sub_cap * 2u : 32u;
        if (ncap > IG_SVG_MAX_SUBPATHS) ncap = IG_SVG_MAX_SUBPATHS;
        ig_svg_subpath_t *ns = (ig_svg_subpath_t *)realloc(
            p->subs, (size_t)ncap * sizeof(ig_svg_subpath_t));
        if (!ns) {
            p->overflowed = true;
            return false;
        }
        p->subs    = ns;
        p->sub_cap = ncap;
    }
    uint32_t start = p->pt_count;
    if (!poly_push_pt(p, x, y)) return false;
    p->subs[p->sub_count].start  = start;
    p->subs[p->sub_count].count  = 1u;
    p->subs[p->sub_count].closed = false;
    p->sub_count++;
    return true;
}

bool ig_svg_poly_line(ig_svg_poly_t *p, float x, float y) {
    if (!p || p->overflowed || !isfinite(x) || !isfinite(y)) return false;
    if (p->sub_count == 0u) return ig_svg_poly_move(p, x, y);
    if (!poly_push_pt(p, x, y)) return false;
    p->subs[p->sub_count - 1u].count++;
    return true;
}

void ig_svg_poly_close(ig_svg_poly_t *p) {
    if (!p || p->sub_count == 0u) return;
    p->subs[p->sub_count - 1u].closed = true;
}

/* ==================== Bezier & Elliptical Arc Flattening ==================== */

static void flatten_quad_px(ig_svg_poly_t *p, float ax, float ay,
                            float cx, float cy, float bx, float by, int depth) {
    float mx = 0.5f * (ax + bx), my = 0.5f * (ay + by);
    float dx = cx - mx, dy = cy - my;
    if (depth >= IG_SVG_MAX_CURVE_DEPTH || (dx * dx + dy * dy) <= IG_SVG_FLAT_TOL * IG_SVG_FLAT_TOL) {
        (void)ig_svg_poly_line(p, bx, by);
        return;
    }
    float q0x = 0.5f * (ax + cx), q0y = 0.5f * (ay + cy);
    float q1x = 0.5f * (cx + bx), q1y = 0.5f * (cy + by);
    float hx  = 0.5f * (q0x + q1x), hy = 0.5f * (q0y + q1y);
    flatten_quad_px(p, ax, ay, q0x, q0y, hx, hy, depth + 1);
    flatten_quad_px(p, hx, hy, q1x, q1y, bx, by, depth + 1);
}

static void flatten_cubic_px(ig_svg_poly_t *p, float ax, float ay,
                             float c1x, float c1y, float c2x, float c2y,
                             float bx, float by, int depth) {
    float dx = bx - ax, dy = by - ay;
    float d2 = fabsf((c1x - bx) * dy - (c1y - by) * dx);
    float d3 = fabsf((c2x - bx) * dy - (c2y - by) * dx);
    float dsum = d2 + d3;
    float len2 = dx * dx + dy * dy;
    bool flat = (len2 > 1e-6f)
                    ? (dsum * dsum <= IG_SVG_FLAT_TOL * IG_SVG_FLAT_TOL * len2 * 4.0f)
                    : (fabsf(c1x - ax) + fabsf(c1y - ay) + fabsf(c2x - ax) + fabsf(c2y - ay) <= IG_SVG_FLAT_TOL);
    if (depth >= IG_SVG_MAX_CURVE_DEPTH || flat) {
        (void)ig_svg_poly_line(p, bx, by);
        return;
    }
    float p01x = 0.5f * (ax + c1x), p01y = 0.5f * (ay + c1y);
    float p12x = 0.5f * (c1x + c2x), p12y = 0.5f * (c1y + c2y);
    float p23x = 0.5f * (c2x + bx), p23y = 0.5f * (c2y + by);
    float p012x = 0.5f * (p01x + p12x), p012y = 0.5f * (p01y + p12y);
    float p123x = 0.5f * (p12x + p23x), p123y = 0.5f * (p12y + p23y);
    float midx = 0.5f * (p012x + p123x), midy = 0.5f * (p012y + p123y);
    flatten_cubic_px(p, ax, ay, p01x, p01y, p012x, p012y, midx, midy, depth + 1);
    flatten_cubic_px(p, midx, midy, p123x, p123y, p23x, p23y, bx, by, depth + 1);
}

void ig_svg_poly_quad(ig_svg_poly_t *p, ig_svg_mat_t m,
                      float sx, float sy, float cx, float cy, float ex, float ey) {
    ig_svg_pt_t a = ig_svg_mat_pt(m, sx, sy);
    ig_svg_pt_t c = ig_svg_mat_pt(m, cx, cy);
    ig_svg_pt_t b = ig_svg_mat_pt(m, ex, ey);
    if (!isfinite(a.x) || !isfinite(a.y) || !isfinite(c.x) || !isfinite(c.y) ||
        !isfinite(b.x) || !isfinite(b.y) ||
        fabsf(a.x) > 1e6f || fabsf(a.y) > 1e6f || fabsf(c.x) > 1e6f ||
        fabsf(c.y) > 1e6f || fabsf(b.x) > 1e6f || fabsf(b.y) > 1e6f) {
        return;
    }
    flatten_quad_px(p, a.x, a.y, c.x, c.y, b.x, b.y, 0);
}

void ig_svg_poly_cubic(ig_svg_poly_t *p, ig_svg_mat_t m,
                       float sx, float sy, float c1x, float c1y,
                       float c2x, float c2y, float ex, float ey) {
    ig_svg_pt_t a  = ig_svg_mat_pt(m, sx, sy);
    ig_svg_pt_t c1 = ig_svg_mat_pt(m, c1x, c1y);
    ig_svg_pt_t c2 = ig_svg_mat_pt(m, c2x, c2y);
    ig_svg_pt_t b  = ig_svg_mat_pt(m, ex, ey);
    if (!isfinite(a.x) || !isfinite(a.y) || !isfinite(c1.x) || !isfinite(c1.y) ||
        !isfinite(c2.x) || !isfinite(c2.y) || !isfinite(b.x) || !isfinite(b.y) ||
        fabsf(a.x) > 1e6f || fabsf(a.y) > 1e6f || fabsf(c1.x) > 1e6f ||
        fabsf(c1.y) > 1e6f || fabsf(c2.x) > 1e6f || fabsf(c2.y) > 1e6f ||
        fabsf(b.x) > 1e6f || fabsf(b.y) > 1e6f) {
        return;
    }
    flatten_cubic_px(p, a.x, a.y, c1.x, c1y, c2.x, c2.y, b.x, b.y, 0);
}

static double vec_angle_2d(double ux, double uy, double vx, double vy) {
    return atan2(ux * vy - uy * vx, ux * vx + uy * vy);
}

void ig_svg_poly_arc(ig_svg_poly_t *p, ig_svg_mat_t m,
                     float sx_f, float sy_f, float rx_f, float ry_f, float rot_deg_f,
                     bool large_arc, bool sweep, float ex_f, float ey_f) {
    if (!isfinite(sx_f) || !isfinite(sy_f) || !isfinite(rx_f) || !isfinite(ry_f) ||
        !isfinite(rot_deg_f) || !isfinite(ex_f) || !isfinite(ey_f)) {
        return;
    }
    double sx = (double)sx_f, sy = (double)sy_f;
    double ex = (double)ex_f, ey = (double)ey_f;
    if (fabs(sx - ex) < 1e-9 && fabs(sy - ey) < 1e-9) return;
    double rx = fabs((double)rx_f), ry = fabs((double)ry_f);
    if (rx < 1e-9 || ry < 1e-9) {
        ig_svg_pt_t ep = ig_svg_mat_pt(m, ex_f, ey_f);
        (void)ig_svg_poly_line(p, ep.x, ep.y);
        return;
    }

    double phi = (double)rot_deg_f * (IG_SVG_PI_D / 180.0);
    double cphi = cos(phi), sphi = sin(phi);
    double dx2 = 0.5 * (sx - ex), dy2 = 0.5 * (sy - ey);
    double x1p =  cphi * dx2 + sphi * dy2;
    double y1p = -sphi * dx2 + cphi * dy2;

    double rx2 = rx * rx, ry2 = ry * ry;
    double x1p2 = x1p * x1p, y1p2 = y1p * y1p;
    double lam = x1p2 / rx2 + y1p2 / ry2;
    if (lam > 1.0) {
        double s = sqrt(lam);
        rx *= s; ry *= s;
        rx2 = rx * rx; ry2 = ry * ry;
    }

    double num = rx2 * ry2 - rx2 * y1p2 - ry2 * x1p2;
    double den = rx2 * y1p2 + ry2 * x1p2;
    double factor = (den > 1e-18 && num > 0.0) ? sqrt(num / den) : 0.0;
    if (large_arc == sweep) factor = -factor;
    double cxp =  factor * (rx * y1p / ry);
    double cyp = -factor * (ry * x1p / rx);

    double cx = cphi * cxp - sphi * cyp + 0.5 * (sx + ex);
    double cy = sphi * cxp + cphi * cyp + 0.5 * (sy + ey);
    if (!isfinite(cx) || !isfinite(cy) || !isfinite(rx) || !isfinite(ry) ||
        fabs(cx) > 1e30 || fabs(cy) > 1e30 || rx > 1e30 || ry > 1e30) {
        ig_svg_pt_t ep = ig_svg_mat_pt(m, ex_f, ey_f);
        (void)ig_svg_poly_line(p, ep.x, ep.y);
        return;
    }

    double ux = (x1p - cxp) / rx, uy = (y1p - cyp) / ry;
    double vx = (-x1p - cxp) / rx, vy = (-y1p - cyp) / ry;
    double theta1 = vec_angle_2d(1.0, 0.0, ux, uy);
    double dtheta = vec_angle_2d(ux, uy, vx, vy);
    if (!sweep && (dtheta > 0.0 || (dtheta == 0.0 && large_arc))) dtheta -= 2.0 * IG_SVG_PI_D;
    if (sweep  && (dtheta < 0.0 || (dtheta == 0.0 && large_arc))) dtheta += 2.0 * IG_SVG_PI_D;

    int segs = (int)ceil(fabs(dtheta) / (IG_SVG_PI_D * 0.5));
    if (segs < 1) segs = 1;
    if (segs > 8) segs = 8;
    double dt = dtheta / (double)segs;
    double alpha = (4.0 / 3.0) * tan(dt * 0.25);

    double cur_x = sx, cur_y = sy;
    for (int i = 0; i < segs; i++) {
        double a0 = theta1 + dt * (double)i;
        double a1 = a0 + dt;
        double ca0 = cos(a0), sa0 = sin(a0);
        double ca1 = cos(a1), sa1 = sin(a1);

        double q1x = ca0 - alpha * sa0, q1y = sa0 + alpha * ca0;
        double q2x = ca1 + alpha * sa1, q2y = sa1 - alpha * ca1;

        double c1x = cx + cphi * rx * q1x - sphi * ry * q1y;
        double c1y = cy + sphi * rx * q1x + cphi * ry * q1y;
        double c2x = cx + cphi * rx * q2x - sphi * ry * q2y;
        double c2y = cy + sphi * rx * q2x + cphi * ry * q2y;
        double nx  = (i + 1 == segs) ? ex : (cx + cphi * rx * ca1 - sphi * ry * sa1);
        double ny  = (i + 1 == segs) ? ey : (cy + sphi * rx * ca1 + cphi * ry * sa1);
        if (!isfinite(cur_x) || !isfinite(cur_y) || !isfinite(c1x) || !isfinite(c1y) ||
            !isfinite(c2x) || !isfinite(c2y) || !isfinite(nx) || !isfinite(ny) ||
            fabs(cur_x) > 1e30 || fabs(cur_y) > 1e30 || fabs(c1x) > 1e30 || fabs(c1y) > 1e30 ||
            fabs(c2x) > 1e30 || fabs(c2y) > 1e30 || fabs(nx) > 1e30 || fabs(ny) > 1e30) {
            return;
        }
        ig_svg_poly_cubic(p, m, (float)cur_x, (float)cur_y,
                          (float)c1x, (float)c1y, (float)c2x, (float)c2y,
                          (float)nx, (float)ny);
        cur_x = nx;
        cur_y = ny;
    }
}

/* ==================== Stroke Expansion ==================== */

static void emit_round_arc_pts(ig_svg_poly_t *dst, float cx, float cy, float r,
                               float a0, float da, bool is_move) {
    int steps = (int)ceilf(fabsf(da) / (IG_SVG_PI / 6.0f));
    if (steps < 2) steps = 2;
    if (steps > 16) steps = 16;
    for (int i = 0; i <= steps; i++) {
        float ang = a0 + da * ((float)i / (float)steps);
        float px = cx + cosf(ang) * r;
        float py = cy + sinf(ang) * r;
        if (i == 0 && is_move) (void)ig_svg_poly_move(dst, px, py);
        else (void)ig_svg_poly_line(dst, px, py);
    }
}

static void emit_join_pt(ig_svg_poly_t *dst, ig_svg_pt_t v,
                         ig_svg_pt_t n0, ig_svg_pt_t n1,
                         float hw, ig_svg_join_t join, bool first_pt) {
    float dot = n0.x * n1.x + n0.y * n1.y;
    float cross = n0.x * n1.y - n0.y * n1.x;
    ig_svg_pt_t p0 = { v.x + n0.x * hw, v.y + n0.y * hw };
    ig_svg_pt_t p1 = { v.x + n1.x * hw, v.y + n1.y * hw };
    if (first_pt) (void)ig_svg_poly_move(dst, p0.x, p0.y);
    else (void)ig_svg_poly_line(dst, p0.x, p0.y);

    if (dot > 0.9995f) return;
    if (cross < -1e-4f) {
        if (join == IG_SVG_JOIN_ROUND) {
            float a0 = atan2f(n0.y, n0.x), a1 = atan2f(n1.y, n1.x);
            float da = a1 - a0;
            if (da > 0.0f) da -= 2.0f * IG_SVG_PI;
            if (da < -2.0f * IG_SVG_PI) da += 2.0f * IG_SVG_PI;
            emit_round_arc_pts(dst, v.x, v.y, hw, a0, da, false);
            return;
        }
        if (join == IG_SVG_JOIN_MITER) {
            float denom = 1.0f + dot;
            if (denom > 1e-4f) {
                float mx = (n0.x + n1.x) / denom, my = (n0.y + n1.y) / denom;
                if (sqrtf(mx * mx + my * my) <= IG_SVG_MITER_LIMIT) {
                    (void)ig_svg_poly_line(dst, v.x + mx * hw, v.y + my * hw);
                    return;
                }
            }
        }
    }
    (void)ig_svg_poly_line(dst, p1.x, p1.y);
}

static void emit_cap_pts(ig_svg_poly_t *dst, ig_svg_pt_t endp, ig_svg_pt_t dir,
                         ig_svg_pt_t norm, float hw, ig_svg_cap_t cap) {
    if (cap == IG_SVG_CAP_SQUARE) {
        (void)ig_svg_poly_line(dst, endp.x + (norm.x + dir.x) * hw, endp.y + (norm.y + dir.y) * hw);
        (void)ig_svg_poly_line(dst, endp.x + (-norm.x + dir.x) * hw, endp.y + (-norm.y + dir.y) * hw);
    } else if (cap == IG_SVG_CAP_ROUND) {
        emit_round_arc_pts(dst, endp.x, endp.y, hw, atan2f(norm.y, norm.x), -IG_SVG_PI, false);
    } else {
        (void)ig_svg_poly_line(dst, endp.x + norm.x * hw, endp.y + norm.y * hw);
        (void)ig_svg_poly_line(dst, endp.x - norm.x * hw, endp.y - norm.y * hw);
    }
}

static bool seg_dir_norm(ig_svg_pt_t a, ig_svg_pt_t b, ig_svg_pt_t *dir, ig_svg_pt_t *norm) {
    float dx = b.x - a.x, dy = b.y - a.y;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 1e-4f) return false;
    dir->x  = dx / len; dir->y  = dy / len;
    norm->x = -dir->y;  norm->y =  dir->x;
    return true;
}

static void expand_subpath(ig_svg_poly_t *dst, const ig_svg_pt_t *src,
                           uint32_t n, bool closed, float hw,
                           ig_svg_cap_t cap, ig_svg_join_t join) {
    if (n == 0u) return;
    ig_svg_pt_t stack_pts[128];
    ig_svg_pt_t *pts = (n <= 128u) ? stack_pts : (ig_svg_pt_t *)malloc((size_t)n * sizeof(ig_svg_pt_t));
    if (!pts) return;
    uint32_t m = 0u;
    for (uint32_t i = 0u; i < n; i++) {
        if (m == 0u || fabsf(src[i].x - pts[m - 1u].x) + fabsf(src[i].y - pts[m - 1u].y) >= 1e-3f) {
            pts[m++] = src[i];
        }
    }
    if (closed && m > 1u &&
        fabsf(pts[0].x - pts[m - 1u].x) + fabsf(pts[0].y - pts[m - 1u].y) < 1e-3f) {
        m--;
    }

    if (m == 1u) {
        if (cap == IG_SVG_CAP_ROUND) {
            emit_round_arc_pts(dst, pts[0].x, pts[0].y, hw, 0.0f, 2.0f * IG_SVG_PI, true);
            ig_svg_poly_close(dst);
        } else if (cap == IG_SVG_CAP_SQUARE) {
            (void)ig_svg_poly_move(dst, pts[0].x - hw, pts[0].y - hw);
            (void)ig_svg_poly_line(dst, pts[0].x + hw, pts[0].y - hw);
            (void)ig_svg_poly_line(dst, pts[0].x + hw, pts[0].y + hw);
            (void)ig_svg_poly_line(dst, pts[0].x - hw, pts[0].y + hw);
            ig_svg_poly_close(dst);
        }
        if (pts != stack_pts) free(pts);
        return;
    }

    if (closed && m == 2u) {
        ig_svg_cap_t fold_cap = (join == IG_SVG_JOIN_ROUND) ? IG_SVG_CAP_ROUND : IG_SVG_CAP_BUTT;
        ig_svg_pt_t d_ab, n_ab;
        if (seg_dir_norm(pts[0], pts[1], &d_ab, &n_ab)) {
            (void)ig_svg_poly_move(dst, pts[0].x + n_ab.x * hw, pts[0].y + n_ab.y * hw);
            emit_cap_pts(dst, pts[1], d_ab, n_ab, hw, fold_cap);
            ig_svg_pt_t d_ba = { -d_ab.x, -d_ab.y };
            ig_svg_pt_t n_ba = { -n_ab.x, -n_ab.y };
            emit_cap_pts(dst, pts[0], d_ba, n_ba, hw, fold_cap);
            ig_svg_poly_close(dst);
        }
        if (pts != stack_pts) free(pts);
        return;
    }

    if (closed) {
        for (uint32_t i = 0u; i < m; i++) {
            ig_svg_pt_t d0, n0, d1, n1;
            if (seg_dir_norm(pts[(i + m - 1u) % m], pts[i], &d0, &n0) &&
                seg_dir_norm(pts[i], pts[(i + 1u) % m], &d1, &n1)) {
                emit_join_pt(dst, pts[i], n0, n1, hw, join, i == 0u);
            }
        }
        ig_svg_poly_close(dst);
        for (uint32_t k = 0u; k < m; k++) {
            uint32_t i = (m - k) % m;
            ig_svg_pt_t d0, n0, d1, n1;
            if (seg_dir_norm(pts[(i + 1u) % m], pts[i], &d0, &n0) &&
                seg_dir_norm(pts[i], pts[(i + m - 1u) % m], &d1, &n1)) {
                emit_join_pt(dst, pts[i], n0, n1, hw, join, k == 0u);
            }
        }
        ig_svg_poly_close(dst);
    } else {
        ig_svg_pt_t d_first, n_first, d_last, n_last;
        if (seg_dir_norm(pts[0], pts[1], &d_first, &n_first) &&
            seg_dir_norm(pts[m - 2u], pts[m - 1u], &d_last, &n_last)) {
            (void)ig_svg_poly_move(dst, pts[0].x + n_first.x * hw, pts[0].y + n_first.y * hw);
            for (uint32_t i = 1u; i + 1u < m; i++) {
                ig_svg_pt_t d0, n0, d1, n1;
                if (seg_dir_norm(pts[i - 1u], pts[i], &d0, &n0) &&
                    seg_dir_norm(pts[i], pts[i + 1u], &d1, &n1)) {
                    emit_join_pt(dst, pts[i], n0, n1, hw, join, false);
                }
            }
            emit_cap_pts(dst, pts[m - 1u], d_last, n_last, hw, cap);
            for (uint32_t i = m - 2u; i > 0u; i--) {
                ig_svg_pt_t d0, n0, d1, n1;
                if (seg_dir_norm(pts[i + 1u], pts[i], &d0, &n0) &&
                    seg_dir_norm(pts[i], pts[i - 1u], &d1, &n1)) {
                    emit_join_pt(dst, pts[i], n0, n1, hw, join, false);
                }
            }
            ig_svg_pt_t d_rev = { -d_first.x, -d_first.y };
            ig_svg_pt_t n_rev = { -n_first.x, -n_first.y };
            emit_cap_pts(dst, pts[0], d_rev, n_rev, hw, cap);
            ig_svg_poly_close(dst);
        }
    }
    if (pts != stack_pts) free(pts);
}

void ig_svg_expand_stroke_poly(ig_svg_poly_t *dst, const ig_svg_poly_t *src,
                               float hw, ig_svg_cap_t cap, ig_svg_join_t join) {
    if (!dst || !src) return;
    for (uint32_t s = 0u; s < src->sub_count; s++) {
        expand_subpath(dst, src->pts + src->subs[s].start, src->subs[s].count,
                       src->subs[s].closed, hw, cap, join);
    }
}
