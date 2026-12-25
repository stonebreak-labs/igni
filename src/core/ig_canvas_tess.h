#ifndef IGNI_CANVAS_TESS_H
#define IGNI_CANVAS_TESS_H

/* ==================== Zero-Alloc Canvas Vector Tessellator & Primitives ====================
 * Included strictly by src/core/ig_canvas.c. Pure ISO C11, zero per-frame heap allocations
 * in steady state (grows scratch buffers geometrically once, reuses across frames).
 */

static bool canvas_pts_reserve(ig_canvas_rt_t *rt, uint32_t need) {
    if (need <= rt->scratch_pts_cap) return true;
    uint32_t ncap = rt->scratch_pts_cap ? rt->scratch_pts_cap * 2u : 64u;
    while (ncap < need) ncap *= 2u;
    ig_vec2_t *np = (ig_vec2_t *)ig_mem_realloc(&rt->alloc, rt->scratch_pts,
                                                (size_t)ncap * sizeof(ig_vec2_t));
    if (!np) return false;
    rt->scratch_pts     = np;
    rt->scratch_pts_cap = ncap;
    return true;
}

static bool canvas_dash_reserve(ig_canvas_rt_t *rt, uint32_t need) {
    if (need <= rt->scratch_dash_cap) return true;
    uint32_t ncap = rt->scratch_dash_cap ? rt->scratch_dash_cap * 2u : 64u;
    while (ncap < need) ncap *= 2u;
    ig_vec2_t *np = (ig_vec2_t *)ig_mem_realloc(&rt->alloc, rt->scratch_dash_pts,
                                                (size_t)ncap * sizeof(ig_vec2_t));
    if (!np) return false;
    rt->scratch_dash_pts = np;
    rt->scratch_dash_cap = ncap;
    return true;
}

static bool canvas_ring_reserve(ig_canvas_rt_t *rt, uint32_t need) {
    if (need <= rt->scratch_ring_cap) return true;
    uint32_t ncap = rt->scratch_ring_cap ? rt->scratch_ring_cap * 2u : 64u;
    while (ncap < need) ncap *= 2u;
    uint32_t *nr = (uint32_t *)ig_mem_realloc(&rt->alloc, rt->scratch_ring,
                                              (size_t)ncap * sizeof(uint32_t));
    if (!nr) return false;
    rt->scratch_ring     = nr;
    rt->scratch_ring_cap = ncap;
    return true;
}

static uint32_t canvas_mesh_vtx(ig_vec_mesh_t *m, float x, float y, ig_rgba_t c) {
    if (m->vtx_count >= m->vtx_cap) {
        uint32_t ncap = m->vtx_cap ? m->vtx_cap * 2u : 256u;
        ig_vec_vtx_t *nv = (ig_vec_vtx_t *)ig_mem_realloc(
            &m->alloc, m->verts, (size_t)ncap * sizeof(ig_vec_vtx_t));
        if (!nv) return UINT32_MAX;
        m->verts   = nv;
        m->vtx_cap = ncap;
    }
    uint32_t i = m->vtx_count++;
    m->verts[i].x = x; m->verts[i].y = y;
    m->verts[i].r = c.r; m->verts[i].g = c.g; m->verts[i].b = c.b; m->verts[i].a = c.a;
    return i;
}

static bool canvas_mesh_tri(ig_vec_mesh_t *m, uint32_t a, uint32_t b, uint32_t c) {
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

static void canvas_commit_vec_cmd(ig_painter_t *p, uint32_t v0, uint32_t i0, ig_rect_t bounds) {
    uint32_t added = p->plan->vec_mesh.idx_count - i0;
    if (added == 0u) return;
    if (p->plan->cmd_count > 0u) {
        ig_render_cmd_t *prev = &p->plan->cmds[p->plan->cmd_count - 1u];
        if (prev->kind == IG_CMD_VECTOR_PATH && ig_node_eq(prev->node, p->node) &&
            prev->vec_idx_offset + prev->vec_idx_count == i0) {
            prev->vec_idx_count += added;
            float x0 = prev->rect.x < bounds.x ? prev->rect.x : bounds.x;
            float y0 = prev->rect.y < bounds.y ? prev->rect.y : bounds.y;
            float x1 = (prev->rect.x + prev->rect.w) > (bounds.x + bounds.w)
                     ? (prev->rect.x + prev->rect.w) : (bounds.x + bounds.w);
            float y1 = (prev->rect.y + prev->rect.h) > (bounds.y + bounds.h)
                     ? (prev->rect.y + prev->rect.h) : (bounds.y + bounds.h);
            prev->rect = (ig_rect_t){ x0, y0, x1 - x0, y1 - y0 };
            return;
        }
    }
    ig_render_cmd_t *vc = ig_render_plan_push_cmd(p->plan, IG_CMD_VECTOR_PATH, p->node);
    if (!vc) return;
    vc->rect           = bounds;
    vc->vec_vtx_offset = v0;
    vc->vec_idx_offset = i0;
    vc->vec_idx_count  = added;
}

static ig_rect_t canvas_pts_bounds(const ig_vec2_t *pts, uint32_t n, float pad) {
    if (!pts || n == 0u) return (ig_rect_t){ 0.0f, 0.0f, 0.0f, 0.0f };
    float x0 = pts[0].x, y0 = pts[0].y, x1 = x0, y1 = y0;
    for (uint32_t i = 1u; i < n; i++) {
        if (pts[i].x < x0) x0 = pts[i].x;
        if (pts[i].y < y0) y0 = pts[i].y;
        if (pts[i].x > x1) x1 = pts[i].x;
        if (pts[i].y > y1) y1 = pts[i].y;
    }
    ig_rect_t out = { x0 - pad, y0 - pad, (x1 - x0) + 2.0f * pad, (y1 - y0) + 2.0f * pad };
    return out;
}

static bool canvas_push_pt(ig_canvas_rt_t *rt, uint32_t *cnt, float x, float y) {
    if (*cnt > 0u) {
        float dx = x - rt->scratch_pts[*cnt - 1u].x;
        float dy = y - rt->scratch_pts[*cnt - 1u].y;
        if (dx * dx + dy * dy < 1e-4f) return true;
    }
    if (!canvas_pts_reserve(rt, *cnt + 1u)) return false;
    rt->scratch_pts[*cnt].x = x;
    rt->scratch_pts[*cnt].y = y;
    (*cnt)++;
    return true;
}

static bool canvas_flatten_quad(ig_canvas_rt_t *rt, uint32_t *cnt,
                                float x0, float y0, float cx, float cy,
                                float x1, float y1, int depth) {
    float mx = 0.5f * (x0 + x1) - cx;
    float my = 0.5f * (y0 + y1) - cy;
    if (mx * mx + my * my <= 0.014f || depth >= 8) {
        return canvas_push_pt(rt, cnt, x1, y1);
    }
    float x01 = 0.5f * (x0 + cx), y01 = 0.5f * (y0 + cy);
    float x12 = 0.5f * (cx + x1), y12 = 0.5f * (cy + y1);
    float xm  = 0.5f * (x01 + x12), ym = 0.5f * (y01 + y12);
    return canvas_flatten_quad(rt, cnt, x0, y0, x01, y01, xm, ym, depth + 1) &&
           canvas_flatten_quad(rt, cnt, xm, ym, x12, y12, x1, y1, depth + 1);
}

static bool canvas_flatten_cubic(ig_canvas_rt_t *rt, uint32_t *cnt,
                                 float x0, float y0, float x1, float y1,
                                 float x2, float y2, float x3, float y3, int depth) {
    float dx = x3 - x0, dy = y3 - y0;
    float d2 = fabsf((x1 - x3) * dy - (y1 - y3) * dx);
    float d3 = fabsf((x2 - x3) * dy - (y2 - y3) * dx);
    float flat = (d2 + d3) * (d2 + d3);
    float len2 = dx * dx + dy * dy;
    if ((flat <= 0.014f * (len2 + 1.0f) && depth >= 1) || depth >= 8) {
        return canvas_push_pt(rt, cnt, x3, y3);
    }
    float x01  = 0.5f * (x0 + x1),    y01  = 0.5f * (y0 + y1);
    float x12  = 0.5f * (x1 + x2),    y12  = 0.5f * (y1 + y2);
    float x23  = 0.5f * (x2 + x3),    y23  = 0.5f * (y2 + y3);
    float x012 = 0.5f * (x01 + x12),  y012 = 0.5f * (y01 + y12);
    float x123 = 0.5f * (x12 + x23),  y123 = 0.5f * (y12 + y23);
    float xm   = 0.5f * (x012 + x123), ym  = 0.5f * (y012 + y123);
    return canvas_flatten_cubic(rt, cnt, x0, y0, x01, y01, x012, y012, xm, ym, depth + 1) &&
           canvas_flatten_cubic(rt, cnt, xm, ym, x123, y123, x23, y23, x3, y3, depth + 1);
}

static void canvas_tess_stroke_pts(ig_vec_mesh_t *mesh, const ig_vec2_t *pts, uint32_t n,
                                   bool closed, float stroke_w, ig_rgba_t color) {
    if (closed && n > 1u) {
        float dx = pts[0].x - pts[n - 1u].x;
        float dy = pts[0].y - pts[n - 1u].y;
        if (dx * dx + dy * dy < 1e-4f) n--;
    }
    if (n < 2u || stroke_w <= 1e-4f || color.a <= 1e-4f) return;

    const float aa = 0.9f;
    float alpha = color.a;
    float core_half = 0.5f * stroke_w - 0.5f * aa;
    if (core_half < 0.0f) {
        alpha *= ig_clampf(stroke_w / aa, 0.15f, 1.0f);
        core_half = 0.05f;
    }
    float outer_half = core_half + aa;
    ig_rgba_t c_core = ig_rgba(color.r, color.g, color.b, alpha);
    ig_rgba_t c_fade = ig_rgba(color.r, color.g, color.b, 0.0f);

    uint32_t segs = closed ? n : (n - 1u);
    for (uint32_t s = 0u; s < segs; s++) {
        ig_vec2_t p0 = pts[s];
        ig_vec2_t p1 = pts[(s + 1u) % n];
        float dx = p1.x - p0.x, dy = p1.y - p0.y;
        float len = sqrtf(dx * dx + dy * dy);
        if (len < 1e-5f) continue;
        float nx = -dy / len, ny = dx / len;

        uint32_t v0_ol = canvas_mesh_vtx(mesh, p0.x + nx * outer_half, p0.y + ny * outer_half, c_fade);
        uint32_t v0_cl = canvas_mesh_vtx(mesh, p0.x + nx * core_half,  p0.y + ny * core_half,  c_core);
        uint32_t v0_cr = canvas_mesh_vtx(mesh, p0.x - nx * core_half,  p0.y - ny * core_half,  c_core);
        uint32_t v0_or = canvas_mesh_vtx(mesh, p0.x - nx * outer_half, p0.y - ny * outer_half, c_fade);
        uint32_t v1_ol = canvas_mesh_vtx(mesh, p1.x + nx * outer_half, p1.y + ny * outer_half, c_fade);
        uint32_t v1_cl = canvas_mesh_vtx(mesh, p1.x + nx * core_half,  p1.y + ny * core_half,  c_core);
        uint32_t v1_cr = canvas_mesh_vtx(mesh, p1.x - nx * core_half,  p1.y - ny * core_half,  c_core);
        uint32_t v1_or = canvas_mesh_vtx(mesh, p1.x - nx * outer_half, p1.y - ny * outer_half, c_fade);

        if (!canvas_mesh_tri(mesh, v0_cl, v0_cr, v1_cr) ||
            !canvas_mesh_tri(mesh, v0_cl, v1_cr, v1_cl) ||
            !canvas_mesh_tri(mesh, v0_ol, v0_cl, v1_cl) ||
            !canvas_mesh_tri(mesh, v0_ol, v1_cl, v1_ol) ||
            !canvas_mesh_tri(mesh, v0_cr, v0_or, v1_or) ||
            !canvas_mesh_tri(mesh, v0_cr, v1_or, v1_cr)) return;
    }

    int cap_steps = stroke_w >= 4.0f ? 10 : 6;
    for (uint32_t i = 0u; i < n; i++) {
        ig_vec2_t pc = pts[i];
        uint32_t vc = canvas_mesh_vtx(mesh, pc.x, pc.y, c_core);
        uint32_t prev_in = UINT32_MAX, prev_out = UINT32_MAX;
        uint32_t first_in = UINT32_MAX, first_out = UINT32_MAX;
        for (int k = 0; k < cap_steps; k++) {
            float ang = IG_CANVAS_TAU * ((float)k / (float)cap_steps);
            float ca = cosf(ang), sa = sinf(ang);
            uint32_t vin  = canvas_mesh_vtx(mesh, pc.x + ca * core_half,  pc.y + sa * core_half,  c_core);
            uint32_t vout = canvas_mesh_vtx(mesh, pc.x + ca * outer_half, pc.y + sa * outer_half, c_fade);
            if (k == 0) {
                first_in = vin; first_out = vout;
            } else {
                if (!canvas_mesh_tri(mesh, vc, prev_in, vin) ||
                    !canvas_mesh_tri(mesh, prev_in, prev_out, vout) ||
                    !canvas_mesh_tri(mesh, prev_in, vout, vin)) return;
            }
            prev_in = vin; prev_out = vout;
        }
        if (first_in != UINT32_MAX && prev_in != UINT32_MAX) {
            (void)canvas_mesh_tri(mesh, vc, prev_in, first_in);
            (void)canvas_mesh_tri(mesh, prev_in, prev_out, first_out);
            (void)canvas_mesh_tri(mesh, prev_in, first_out, first_in);
        }
    }
}

static void canvas_tess_dashed_pts(ig_canvas_rt_t *rt, ig_vec_mesh_t *mesh,
                                   const ig_vec2_t *pts, uint32_t n,
                                   float stroke_w, ig_rgba_t color,
                                   float dash_len, float gap_len, float phase_offset) {
    if (n < 2u || !isfinite(stroke_w) || stroke_w <= 1e-4f || color.a <= 1e-4f) return;
    if (!isfinite(dash_len) || !isfinite(gap_len) || dash_len <= 1e-4f || gap_len <= 1e-4f) {
        canvas_tess_stroke_pts(mesh, pts, n, false, stroke_w, color);
        return;
    }
    if (!isfinite(phase_offset)) phase_offset = 0.0f;
    float period = dash_len + gap_len;
    if (!isfinite(period) || period < 1.0f) {
        if (!isfinite(period)) return;
        float sc = 1.0f / period;
        dash_len *= sc;
        gap_len  *= sc;
        period    = dash_len + gap_len;
    }
    float phase = fmodf(phase_offset, period);
    if (!isfinite(phase)) phase = 0.0f;
    if (phase < 0.0f) phase += period;

    uint32_t dcnt = 0u;
    float pos = phase;
    for (uint32_t i = 0u; i + 1u < n; i++) {
        ig_vec2_t a = pts[i];
        ig_vec2_t b = pts[i + 1u];
        float dx = b.x - a.x, dy = b.y - a.y;
        float seg_len = sqrtf(dx * dx + dy * dy);
        if (!isfinite(seg_len) || seg_len < 1e-5f) continue;

        float cursor = 0.0f;
        uint32_t guard = 0u;
        while (cursor < seg_len - 1e-5f && guard++ < 4096u) {
            float rem = seg_len - cursor;
            if (pos < dash_len) {
                float take = dash_len - pos;
                if (take > rem) take = rem;
                float t0 = cursor / seg_len;
                float t1 = (cursor + take) / seg_len;
                if (dcnt == 0u) {
                    if (!canvas_dash_reserve(rt, 2u)) return;
                    rt->scratch_dash_pts[dcnt++] = (ig_vec2_t){ a.x + dx * t0, a.y + dy * t0 };
                }
                if (!canvas_dash_reserve(rt, dcnt + 1u)) return;
                rt->scratch_dash_pts[dcnt++] = (ig_vec2_t){ a.x + dx * t1, a.y + dy * t1 };
                cursor += take;
                pos    += take;
                if (pos >= dash_len - 1e-5f) {
                    canvas_tess_stroke_pts(mesh, rt->scratch_dash_pts, dcnt, false, stroke_w, color);
                    dcnt = 0u;
                }
            } else {
                if (dcnt >= 2u) {
                    canvas_tess_stroke_pts(mesh, rt->scratch_dash_pts, dcnt, false, stroke_w, color);
                }
                dcnt = 0u;
                float skip = period - pos;
                if (skip > rem) skip = rem;
                cursor += skip;
                pos    += skip;
                if (pos >= period - 1e-5f) pos = 0.0f;
            }
        }
    }
    if (dcnt >= 2u) {
        canvas_tess_stroke_pts(mesh, rt->scratch_dash_pts, dcnt, false, stroke_w, color);
    }
}

static inline float canvas_cross2(ig_vec2_t a, ig_vec2_t b, ig_vec2_t c) {
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

static void canvas_tess_poly_fill(ig_canvas_rt_t *rt, ig_vec_mesh_t *mesh,
                                  const ig_vec2_t *pts, uint32_t n, ig_rgba_t color) {
    if (n > 1u) {
        float dx = pts[0].x - pts[n - 1u].x;
        float dy = pts[0].y - pts[n - 1u].y;
        if (dx * dx + dy * dy < 1e-4f) n--;
    }
    if (n < 3u || color.a <= 1e-4f) return;

    float area2 = 0.0f;
    for (uint32_t i = 0u; i < n; i++) {
        ig_vec2_t p0 = pts[i], p1 = pts[(i + 1u) % n];
        area2 += p0.x * p1.y - p1.x * p0.y;
    }
    if (fabsf(area2) < 1e-5f) return;
    float sign = (area2 >= 0.0f) ? 1.0f : -1.0f;

    uint32_t base_vtx = mesh->vtx_count;
    for (uint32_t i = 0u; i < n; i++) {
        if (canvas_mesh_vtx(mesh, pts[i].x, pts[i].y, color) == UINT32_MAX) return;
    }
    if (!canvas_ring_reserve(rt, n)) return;
    uint32_t *ring = rt->scratch_ring;
    for (uint32_t i = 0u; i < n; i++) ring[i] = i;

    uint32_t rem = n, guard = 0u, max_guard = n * n + 16u;
    while (rem > 3u && guard++ < max_guard) {
        bool clipped = false;
        for (uint32_t i = 0u; i < rem; i++) {
            uint32_t ip = (i + rem - 1u) % rem, in = (i + 1u) % rem;
            ig_vec2_t a = pts[ring[ip]], b = pts[ring[i]], c = pts[ring[in]];
            if (canvas_cross2(a, b, c) * sign <= 1e-5f) continue;
            bool inside = false;
            for (uint32_t j = 0u; j < rem; j++) {
                if (j == ip || j == i || j == in) continue;
                ig_vec2_t q = pts[ring[j]];
                if (canvas_cross2(a, b, q) * sign >= -1e-4f &&
                    canvas_cross2(b, c, q) * sign >= -1e-4f &&
                    canvas_cross2(c, a, q) * sign >= -1e-4f) {
                    inside = true;
                    break;
                }
            }
            if (!inside) {
                if (!canvas_mesh_tri(mesh, base_vtx + ring[ip], base_vtx + ring[i], base_vtx + ring[in])) return;
                for (uint32_t k = i; k + 1u < rem; k++) ring[k] = ring[k + 1u];
                rem--;
                clipped = true;
                break;
            }
        }
        if (!clipped) {
            uint32_t best = 0u;
            float best_cr = -1e30f;
            for (uint32_t i = 0u; i < rem; i++) {
                uint32_t ip = (i + rem - 1u) % rem, in = (i + 1u) % rem;
                float cr = canvas_cross2(pts[ring[ip]], pts[ring[i]], pts[ring[in]]) * sign;
                if (cr > best_cr) { best_cr = cr; best = i; }
            }
            uint32_t ip = (best + rem - 1u) % rem, in = (best + 1u) % rem;
            (void)canvas_mesh_tri(mesh, base_vtx + ring[ip], base_vtx + ring[best], base_vtx + ring[in]);
            for (uint32_t k = best; k + 1u < rem; k++) ring[k] = ring[k + 1u];
            rem--;
        }
    }
    if (rem == 3u) {
        (void)canvas_mesh_tri(mesh, base_vtx + ring[0], base_vtx + ring[1], base_vtx + ring[2]);
    }

    const float aa_px = 0.9f;
    ig_rgba_t fade = ig_rgba(color.r, color.g, color.b, 0.0f);
    uint32_t fbase = mesh->vtx_count;
    for (uint32_t i = 0u; i < n; i++) {
        ig_vec2_t pp = pts[(i + n - 1u) % n], pc = pts[i], pn = pts[(i + 1u) % n];
        float e0x = pc.x - pp.x, e0y = pc.y - pp.y, l0 = sqrtf(e0x * e0x + e0y * e0y);
        float e1x = pn.x - pc.x, e1y = pn.y - pc.y, l1 = sqrtf(e1x * e1x + e1y * e1y);
        if (l0 > 1e-5f) { e0x /= l0; e0y /= l0; }
        if (l1 > 1e-5f) { e1x /= l1; e1y /= l1; }
        float n0x = e0y * sign, n0y = -e0x * sign;
        float n1x = e1y * sign, n1y = -e1x * sign;
        float nx = n0x + n1x, ny = n0y + n1y, nl = sqrtf(nx * nx + ny * ny);
        float sc = aa_px;
        if (nl > 1e-4f) {
            nx /= nl; ny /= nl;
            float dot = nx * n0x + ny * n0y;
            if (dot > 0.35f) sc = aa_px / dot;
            if (sc > aa_px * 2.2f) sc = aa_px * 2.2f;
        } else {
            nx = n0x; ny = n0y;
        }
        if (canvas_mesh_vtx(mesh, pc.x + nx * sc, pc.y + ny * sc, fade) == UINT32_MAX) return;
    }
    for (uint32_t i = 0u; i < n; i++) {
        uint32_t j = (i + 1u) % n;
        if (!canvas_mesh_tri(mesh, base_vtx + i, fbase + i, fbase + j) ||
            !canvas_mesh_tri(mesh, base_vtx + i, fbase + j, base_vtx + j)) return;
    }
}

/* ==================== Vector, Curve & Dashed-Stroke Draw Calls ==================== */

void ig_paint_line(ig_painter_t *p, ig_vec2_t a, ig_vec2_t b, float width, ig_rgba_t color) {
    if (!p || !isfinite(width) || width <= 1e-4f) return;
    if (!isfinite(a.x) || !isfinite(a.y) || !isfinite(b.x) || !isfinite(b.y)) return;
    ig_rgba_t col = paint_apply_op(p, color);
    if (col.a <= 1e-4f) return;
    ig_vec2_t pts[2] = { paint_xform_pt(p, a.x, a.y), paint_xform_pt(p, b.x, b.y) };
    float sw = width * paint_avg_scale(p);
    if (!isfinite(sw) || sw <= 1e-4f) return;
    uint32_t v0 = p->plan->vec_mesh.vtx_count;
    uint32_t i0 = p->plan->vec_mesh.idx_count;
    canvas_tess_stroke_pts(&p->plan->vec_mesh, pts, 2u, false, sw, col);
    canvas_commit_vec_cmd(p, v0, i0, canvas_pts_bounds(pts, 2u, sw + 2.0f));
}

void ig_paint_line_dashed(ig_painter_t *p, ig_vec2_t a, ig_vec2_t b,
                          float width, ig_rgba_t color,
                          float dash_len, float gap_len, float phase_offset) {
    if (!p || !isfinite(width) || width <= 1e-4f) return;
    if (!isfinite(a.x) || !isfinite(a.y) || !isfinite(b.x) || !isfinite(b.y)) return;
    ig_rgba_t col = paint_apply_op(p, color);
    if (col.a <= 1e-4f) return;
    ig_vec2_t pts[2] = { paint_xform_pt(p, a.x, a.y), paint_xform_pt(p, b.x, b.y) };
    float s  = paint_avg_scale(p);
    float sw = width * s;
    if (!isfinite(sw) || sw <= 1e-4f) return;
    uint32_t v0 = p->plan->vec_mesh.vtx_count;
    uint32_t i0 = p->plan->vec_mesh.idx_count;
    canvas_tess_dashed_pts(p->rt, &p->plan->vec_mesh, pts, 2u, sw, col,
                           dash_len * s, gap_len * s, phase_offset * s);
    canvas_commit_vec_cmd(p, v0, i0, canvas_pts_bounds(pts, 2u, sw + 2.0f));
}

void ig_paint_quad_bezier(ig_painter_t *p, ig_vec2_t p0, ig_vec2_t c, ig_vec2_t p1,
                          float width, ig_rgba_t color) {
    if (!p || !isfinite(width) || width <= 1e-4f) return;
    if (!isfinite(p0.x) || !isfinite(p0.y) || !isfinite(c.x) || !isfinite(c.y) ||
        !isfinite(p1.x) || !isfinite(p1.y)) return;
    ig_rgba_t col = paint_apply_op(p, color);
    if (col.a <= 1e-4f) return;
    ig_vec2_t s0 = paint_xform_pt(p, p0.x, p0.y);
    ig_vec2_t sc = paint_xform_pt(p, c.x, c.y);
    ig_vec2_t s1 = paint_xform_pt(p, p1.x, p1.y);
    uint32_t cnt = 0u;
    if (!canvas_push_pt(p->rt, &cnt, s0.x, s0.y) ||
        !canvas_flatten_quad(p->rt, &cnt, s0.x, s0.y, sc.x, sc.y, s1.x, s1.y, 0)) return;
    float sw = width * paint_avg_scale(p);
    if (!isfinite(sw) || sw <= 1e-4f) return;
    uint32_t v0 = p->plan->vec_mesh.vtx_count;
    uint32_t i0 = p->plan->vec_mesh.idx_count;
    canvas_tess_stroke_pts(&p->plan->vec_mesh, p->rt->scratch_pts, cnt, false, sw, col);
    canvas_commit_vec_cmd(p, v0, i0, canvas_pts_bounds(p->rt->scratch_pts, cnt, sw + 2.0f));
}

void ig_paint_cubic_bezier(ig_painter_t *p, ig_vec2_t p0, ig_vec2_t c1, ig_vec2_t c2,
                           ig_vec2_t p1, float width, ig_rgba_t color) {
    if (!p || !isfinite(width) || width <= 1e-4f) return;
    if (!isfinite(p0.x) || !isfinite(p0.y) || !isfinite(c1.x) || !isfinite(c1.y) ||
        !isfinite(c2.x) || !isfinite(c2.y) || !isfinite(p1.x) || !isfinite(p1.y)) return;
    ig_rgba_t col = paint_apply_op(p, color);
    if (col.a <= 1e-4f) return;
    ig_vec2_t s0 = paint_xform_pt(p, p0.x, p0.y);
    ig_vec2_t s1 = paint_xform_pt(p, c1.x, c1.y);
    ig_vec2_t s2 = paint_xform_pt(p, c2.x, c2.y);
    ig_vec2_t s3 = paint_xform_pt(p, p1.x, p1.y);
    uint32_t cnt = 0u;
    if (!canvas_push_pt(p->rt, &cnt, s0.x, s0.y) ||
        !canvas_flatten_cubic(p->rt, &cnt, s0.x, s0.y, s1.x, s1.y, s2.x, s2.y, s3.x, s3.y, 0)) return;
    float sw = width * paint_avg_scale(p);
    if (!isfinite(sw) || sw <= 1e-4f) return;
    uint32_t v0 = p->plan->vec_mesh.vtx_count;
    uint32_t i0 = p->plan->vec_mesh.idx_count;
    canvas_tess_stroke_pts(&p->plan->vec_mesh, p->rt->scratch_pts, cnt, false, sw, col);
    canvas_commit_vec_cmd(p, v0, i0, canvas_pts_bounds(p->rt->scratch_pts, cnt, sw + 2.0f));
}

void ig_paint_cubic_bezier_dashed(ig_painter_t *p, ig_vec2_t p0, ig_vec2_t c1, ig_vec2_t c2,
                                  ig_vec2_t p1, float width, ig_rgba_t color,
                                  float dash_len, float gap_len, float phase_offset) {
    if (!p || !isfinite(width) || width <= 1e-4f) return;
    if (!isfinite(p0.x) || !isfinite(p0.y) || !isfinite(c1.x) || !isfinite(c1.y) ||
        !isfinite(c2.x) || !isfinite(c2.y) || !isfinite(p1.x) || !isfinite(p1.y)) return;
    ig_rgba_t col = paint_apply_op(p, color);
    if (col.a <= 1e-4f) return;
    ig_vec2_t s0 = paint_xform_pt(p, p0.x, p0.y);
    ig_vec2_t s1 = paint_xform_pt(p, c1.x, c1.y);
    ig_vec2_t s2 = paint_xform_pt(p, c2.x, c2.y);
    ig_vec2_t s3 = paint_xform_pt(p, p1.x, p1.y);
    uint32_t cnt = 0u;
    if (!canvas_push_pt(p->rt, &cnt, s0.x, s0.y) ||
        !canvas_flatten_cubic(p->rt, &cnt, s0.x, s0.y, s1.x, s1.y, s2.x, s2.y, s3.x, s3.y, 0)) return;
    float s  = paint_avg_scale(p);
    float sw = width * s;
    if (!isfinite(sw) || sw <= 1e-4f) return;
    uint32_t v0 = p->plan->vec_mesh.vtx_count;
    uint32_t i0 = p->plan->vec_mesh.idx_count;
    canvas_tess_dashed_pts(p->rt, &p->plan->vec_mesh, p->rt->scratch_pts, cnt, sw, col,
                           dash_len * s, gap_len * s, phase_offset * s);
    canvas_commit_vec_cmd(p, v0, i0, canvas_pts_bounds(p->rt->scratch_pts, cnt, sw + 2.0f));
}

void ig_paint_arc(ig_painter_t *p, float cx, float cy, float r,
                  float a0_rad, float a1_rad, float width, ig_rgba_t color) {
    if (!p || !isfinite(cx) || !isfinite(cy) || !isfinite(r) ||
        !isfinite(a0_rad) || !isfinite(a1_rad) || !isfinite(width)) return;
    if (r <= 1e-4f || width <= 1e-4f) return;
    ig_rgba_t col = paint_apply_op(p, color);
    if (col.a <= 1e-4f) return;
    float da = a1_rad - a0_rad;
    if (!isfinite(da) || fabsf(da) < 1e-5f) return;

    ig_vec2_t sc = paint_xform_pt(p, cx, cy);
    float rx = r * fabsf(p->cur.sx);
    float ry = r * fabsf(p->cur.sy);
    if (!isfinite(rx) || !isfinite(ry)) return;
    float rmax = rx > ry ? rx : ry;
    float da_c = fabsf(da);
    if (da_c > 64.0f) da_c = 64.0f;
    float r_c  = rmax < 1e6f ? rmax : 1e6f;
    float segs_f = ceilf(da_c * sqrtf(r_c / 0.14f + 1.0f));
    if (!isfinite(segs_f) || segs_f > 128.0f) segs_f = 128.0f;
    if (segs_f < 6.0f) segs_f = 6.0f;
    uint32_t segs = (uint32_t)segs_f;
    if (!canvas_pts_reserve(p->rt, segs + 1u)) return;
    for (uint32_t k = 0u; k <= segs; k++) {
        float ang = a0_rad + da * ((float)k / (float)segs);
        p->rt->scratch_pts[k].x = sc.x + cosf(ang) * rx;
        p->rt->scratch_pts[k].y = sc.y + sinf(ang) * ry;
    }
    float sw = width * paint_avg_scale(p);
    if (!isfinite(sw) || sw <= 1e-4f) return;
    uint32_t v0 = p->plan->vec_mesh.vtx_count;
    uint32_t i0 = p->plan->vec_mesh.idx_count;
    canvas_tess_stroke_pts(&p->plan->vec_mesh, p->rt->scratch_pts, segs + 1u, false, sw, col);
    canvas_commit_vec_cmd(p, v0, i0, canvas_pts_bounds(p->rt->scratch_pts, segs + 1u, sw + 2.0f));
}

void ig_paint_circle(ig_painter_t *p, float cx, float cy, float r,
                     ig_rgba_t fill, float stroke_w, ig_rgba_t stroke_color) {
    if (!p || !isfinite(cx) || !isfinite(cy) || !isfinite(r) || !isfinite(stroke_w)) return;
    if (r <= 1e-4f) return;
    ig_rgba_t fc = paint_apply_op(p, fill);
    ig_rgba_t sc = paint_apply_op(p, stroke_color);
    float sw = stroke_w > 0.0f ? (stroke_w * paint_avg_scale(p)) : 0.0f;
    if (!isfinite(sw)) sw = 0.0f;
    bool has_fill = fc.a > 1e-4f;
    bool has_str  = sw > 1e-4f && sc.a > 1e-4f;
    if (!has_fill && !has_str) return;

    ig_vec2_t ctr = paint_xform_pt(p, cx, cy);
    float rx = r * fabsf(p->cur.sx);
    float ry = r * fabsf(p->cur.sy);
    if (!isfinite(rx) || !isfinite(ry)) return;
    float rmax = rx > ry ? rx : ry;
    float r_c  = rmax < 1e6f ? rmax : 1e6f;
    float segs_f = ceilf(IG_CANVAS_TAU * sqrtf(r_c / 0.14f + 1.0f));
    if (!isfinite(segs_f) || segs_f > 128.0f) segs_f = 128.0f;
    if (segs_f < 16.0f) segs_f = 16.0f;
    uint32_t segs = (uint32_t)segs_f;
    if (!canvas_pts_reserve(p->rt, segs)) return;
    for (uint32_t k = 0u; k < segs; k++) {
        float ang = IG_CANVAS_TAU * ((float)k / (float)segs);
        p->rt->scratch_pts[k].x = ctr.x + cosf(ang) * rx;
        p->rt->scratch_pts[k].y = ctr.y + sinf(ang) * ry;
    }

    uint32_t v0 = p->plan->vec_mesh.vtx_count;
    uint32_t i0 = p->plan->vec_mesh.idx_count;
    if (has_fill) {
        ig_vec_mesh_t *m = &p->plan->vec_mesh;
        const float aa = 0.9f;
        ig_rgba_t fade = ig_rgba(fc.r, fc.g, fc.b, 0.0f);
        uint32_t vc = canvas_mesh_vtx(m, ctr.x, ctr.y, fc);
        bool vtx_ok = (vc != UINT32_MAX);
        uint32_t inner_base = m->vtx_count;
        for (uint32_t k = 0u; k < segs && vtx_ok; k++) {
            if (canvas_mesh_vtx(m, p->rt->scratch_pts[k].x, p->rt->scratch_pts[k].y, fc) == UINT32_MAX) {
                vtx_ok = false;
            }
        }
        uint32_t outer_base = m->vtx_count;
        for (uint32_t k = 0u; k < segs && vtx_ok; k++) {
            float ang = IG_CANVAS_TAU * ((float)k / (float)segs);
            if (canvas_mesh_vtx(m, ctr.x + cosf(ang) * (rx + aa), ctr.y + sinf(ang) * (ry + aa), fade) == UINT32_MAX) {
                vtx_ok = false;
            }
        }
        if (!vtx_ok) {
            m->vtx_count = v0;
            m->idx_count = i0;
            return;
        }
        for (uint32_t k = 0u; k < segs; k++) {
            uint32_t kn = (k + 1u) % segs;
            if (!canvas_mesh_tri(m, vc, inner_base + k, inner_base + kn) ||
                !canvas_mesh_tri(m, inner_base + k, outer_base + k, outer_base + kn) ||
                !canvas_mesh_tri(m, inner_base + k, outer_base + kn, inner_base + kn)) {
                m->vtx_count = v0;
                m->idx_count = i0;
                return;
            }
        }
    }
    if (has_str) {
        canvas_tess_stroke_pts(&p->plan->vec_mesh, p->rt->scratch_pts, segs, true, sw, sc);
    }
    ig_rect_t b = { ctr.x - rx - sw - 2.0f, ctr.y - ry - sw - 2.0f,
                    2.0f * (rx + sw + 2.0f), 2.0f * (ry + sw + 2.0f) };
    canvas_commit_vec_cmd(p, v0, i0, b);
}

void ig_paint_polyline(ig_painter_t *p, const ig_vec2_t *pts, uint32_t count,
                       float width, ig_rgba_t color, bool closed) {
    if (!p || !pts || count < 2u || !isfinite(width) || width <= 1e-4f) return;
    ig_rgba_t col = paint_apply_op(p, color);
    if (col.a <= 1e-4f) return;
    if (!canvas_pts_reserve(p->rt, count)) return;
    for (uint32_t i = 0u; i < count; i++) {
        if (!isfinite(pts[i].x) || !isfinite(pts[i].y)) return;
        p->rt->scratch_pts[i] = paint_xform_pt(p, pts[i].x, pts[i].y);
    }
    float sw = width * paint_avg_scale(p);
    if (!isfinite(sw) || sw <= 1e-4f) return;
    uint32_t v0 = p->plan->vec_mesh.vtx_count;
    uint32_t i0 = p->plan->vec_mesh.idx_count;
    canvas_tess_stroke_pts(&p->plan->vec_mesh, p->rt->scratch_pts, count, closed, sw, col);
    canvas_commit_vec_cmd(p, v0, i0, canvas_pts_bounds(p->rt->scratch_pts, count, sw + 2.0f));
}

void ig_paint_polygon(ig_painter_t *p, const ig_vec2_t *pts, uint32_t count,
                      ig_rgba_t fill, float stroke_w, ig_rgba_t stroke_color) {
    if (!p || !pts || count < 2u || !isfinite(stroke_w)) return;
    ig_rgba_t fc = paint_apply_op(p, fill);
    ig_rgba_t sc = paint_apply_op(p, stroke_color);
    float sw = stroke_w > 0.0f ? (stroke_w * paint_avg_scale(p)) : 0.0f;
    if (!isfinite(sw)) sw = 0.0f;
    bool has_fill = (count >= 3u && fc.a > 1e-4f);
    bool has_str  = (sw > 1e-4f && sc.a > 1e-4f);
    if (!has_fill && !has_str) return;

    if (!canvas_pts_reserve(p->rt, count)) return;
    for (uint32_t i = 0u; i < count; i++) {
        if (!isfinite(pts[i].x) || !isfinite(pts[i].y)) return;
        p->rt->scratch_pts[i] = paint_xform_pt(p, pts[i].x, pts[i].y);
    }
    uint32_t v0 = p->plan->vec_mesh.vtx_count;
    uint32_t i0 = p->plan->vec_mesh.idx_count;
    if (has_fill) {
        canvas_tess_poly_fill(p->rt, &p->plan->vec_mesh, p->rt->scratch_pts, count, fc);
    }
    if (has_str) {
        canvas_tess_stroke_pts(&p->plan->vec_mesh, p->rt->scratch_pts, count, true, sw, sc);
    }
    canvas_commit_vec_cmd(p, v0, i0, canvas_pts_bounds(p->rt->scratch_pts, count, sw + 2.0f));
}

#endif /* IGNI_CANVAS_TESS_H */
