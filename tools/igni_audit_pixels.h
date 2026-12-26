/*
 * tools/igni_audit_pixels.h — Rendered-Pixel Shader/Image Contrast & Blank Vector/Canvas Audit
 *
 * Included by tools/igni_audit.c and executed directly against the already-captured Dark &
 * Light route framebuffer PNGs (zero extra process spawns) paired with per-theme `tree` JSON:
 *   1. SHADER_BACKDROP_CONTRAST: Uses the text node's exact resolved foreground sRGB color
 *      and effective alpha ("fg") from the theme-matched `tree` JSON, measures the actual
 *      unobstructed rendered backdrop pixel color underneath the text box (capturing any
 *      IG_SHADER_CANVAS, IG_IMAGE, and translucent cards), composites fg over bg, verifies
 *      glyph ink variance is actually present, and enforces WCAG 2.x contrast (>= 3.0:1
 *      large text >= 24px / 18.5px bold, >= 4.0:1 normal text).
 *   2. BLANK_VECTOR_CANVAS: Samples interior pixels (inset independently by sx/sy and
 *      excluding rounded corner squares) of visible non-decorative IG_NODE_VECTOR (>= 16x16)
 *      and IG_CANVAS_2D (>= 24x24) nodes across Dark & Light captures, flagging 0-variance
 *      blank drawings (max - min <= 1 LSB).
 */
#ifndef IGNI_AUDIT_PIXELS_H
#define IGNI_AUDIT_PIXELS_H

#define PX_MAX_TREE_NODES 131072

enum {
    PX_KIND_BOX = 0,
    PX_KIND_TEXT,
    PX_KIND_ICON,
    PX_KIND_IMAGE,
    PX_KIND_VECTOR,
    PX_KIND_CANVAS,
    PX_KIND_SHADER
};

typedef struct {
    uint32_t id;
    uint8_t  kind;
    bool     in_vp;
    bool     hidden;
    bool     disabled;
    bool     opaque;
    bool     occludes;
    bool     has_fg;
    bool     bold;
    uint8_t  fg_r, fg_g, fg_b;
    float    fg_a;
    float    font_px;
    float    rx, ry, rw, rh;
    float    vx, vy, vw, vh;
    int      z;
    int      depth;
    int      parent_idx;
    char     label[64];
} px_node_t;

typedef struct {
    px_node_t *items;
    int        count;
    int        cap;
} px_tree_t;

static float g_px_srgb_lut[256];
static bool  g_px_srgb_ready = false;

static void px_init_srgb_lut(void) {
    if (g_px_srgb_ready) return;
    for (int i = 0; i < 256; i++) {
        double c = (double)i / 255.0;
        if (c <= 0.04045) {
            g_px_srgb_lut[i] = (float)(c / 12.92);
        } else {
            /* Exact x^2.4 = x^2 * (x^2)^(1/5) via 10 Newton steps (0 libm pow_data.lo bloat) */
            double x  = (c + 0.055) / 1.055;
            double x2 = x * x;
            double y  = x > 0.01 ? x : 0.1;
            for (int it = 0; it < 10; it++) {
                double y2 = y * y;
                double y4 = y2 * y2;
                y = 0.2 * (4.0 * y + x2 / y4);
            }
            g_px_srgb_lut[i] = (float)(x2 * y);
        }
    }
    g_px_srgb_ready = true;
}

static inline float px_srgb_u8f_to_lin(float v255) {
    if (v255 <= 0.0f) return 0.0f;
    if (v255 >= 255.0f) return 1.0f;
    int lo = (int)v255;
    int hi = lo < 255 ? lo + 1 : 255;
    float t = v255 - (float)lo;
    return g_px_srgb_lut[lo] * (1.0f - t) + g_px_srgb_lut[hi] * t;
}

static inline float px_rgb_luma(const uint8_t *p) {
    return 0.2126f * g_px_srgb_lut[p[0]] +
           0.7152f * g_px_srgb_lut[p[1]] +
           0.0722f * g_px_srgb_lut[p[2]];
}

static inline float px_rgb_f_luma(float r, float g, float b) {
    return 0.2126f * px_srgb_u8f_to_lin(r) +
           0.7152f * px_srgb_u8f_to_lin(g) +
           0.0722f * px_srgb_u8f_to_lin(b);
}

static uint8_t px_parse_kind(const char *s) {
    if (strcmp(s, "text") == 0)   return PX_KIND_TEXT;
    if (strcmp(s, "icon") == 0)   return PX_KIND_ICON;
    if (strcmp(s, "image") == 0)  return PX_KIND_IMAGE;
    if (strcmp(s, "vector") == 0) return PX_KIND_VECTOR;
    if (strcmp(s, "canvas") == 0) return PX_KIND_CANVAS;
    if (strcmp(s, "shader") == 0) return PX_KIND_SHADER;
    return PX_KIND_BOX;
}

static bool px_has_non_ws(const char *s) {
    if (!s) return false;
    for (; *s; s++) {
        if (!isspace((unsigned char)*s)) return true;
    }
    return false;
}

static int px_tree_push(px_tree_t *out, const px_node_t *nd) {
    if (out->count >= PX_MAX_TREE_NODES) return -1;
    if (out->count >= out->cap) {
        int ncap = out->cap > 0 ? out->cap * 2 : 256;
        if (ncap > PX_MAX_TREE_NODES) ncap = PX_MAX_TREE_NODES;
        px_node_t *ni = (px_node_t *)realloc(out->items, (size_t)ncap * sizeof(px_node_t));
        if (!ni) return -1;
        out->items = ni;
        out->cap   = ncap;
    }
    int idx = out->count++;
    out->items[idx] = *nd;
    return idx;
}

static uint8_t px_clamp_u8(float v) {
    if (v <= 0.0f) return 0u;
    if (v >= 255.0f) return 255u;
    return (uint8_t)(v + 0.5f);
}

static const char *px_parse_tree_rec(const char *p, const char *end, int parent_idx, px_tree_t *out) {
    while (p < end && isspace((unsigned char)*p)) p++;
    if (p >= end || *p != '{') return p;

    const char *obj_s = p + 1;
    const char *q = obj_s;
    int brace = 1;
    while (q < end && brace > 0) {
        if (*q == '"') { q = json_skip_string(q); continue; }
        if (*q == '{') brace++;
        else if (*q == '}') brace--;
        q++;
    }
    const char *obj_e = (brace == 0) ? (q - 1) : q;

    px_node_t nd;
    memset(&nd, 0, sizeof(nd));
    nd.id = extract_span_u32(obj_s, obj_e, "id", 0u);
    char kstr[24] = "";
    (void)extract_span_str(obj_s, obj_e, "kind", kstr, sizeof(kstr));
    nd.kind     = px_parse_kind(kstr);
    nd.in_vp    = extract_span_bool(obj_s, obj_e, "in_viewport", false);
    nd.hidden   = extract_span_bool(obj_s, obj_e, "hidden", false);
    nd.disabled = extract_span_bool(obj_s, obj_e, "disabled", false);
    nd.opaque   = extract_span_bool(obj_s, obj_e, "opaque", false);
    nd.occludes = nd.opaque || extract_span_bool(obj_s, obj_e, "occludes", false);
    nd.z        = extract_span_int(obj_s, obj_e, "z", 0);
    nd.depth    = (parent_idx >= 0 && parent_idx < out->count) ? (out->items[parent_idx].depth + 1) : 0;
    (void)extract_span_rect4(obj_s, obj_e, "rect", &nd.rx, &nd.ry, &nd.rw, &nd.rh);
    if (!extract_span_rect4(obj_s, obj_e, "vis", &nd.vx, &nd.vy, &nd.vw, &nd.vh)) {
        nd.vx = nd.rx; nd.vy = nd.ry; nd.vw = nd.rw; nd.vh = nd.rh;
    }
    float fr = 0.0f, fg_g = 0.0f, fb = 0.0f, fa = 1.0f;
    if (extract_span_rect4(obj_s, obj_e, "fg", &fr, &fg_g, &fb, &fa)) {
        nd.has_fg = true;
        nd.fg_r   = px_clamp_u8(fr);
        nd.fg_g   = px_clamp_u8(fg_g);
        nd.fg_b   = px_clamp_u8(fb);
        nd.fg_a   = fa < 0.0f ? 0.0f : (fa > 1.0f ? 1.0f : fa);
    }
    double fpx_d = 14.0;
    if (extract_span_double(obj_s, obj_e, "font_px", &fpx_d) && fpx_d > 1.0) {
        nd.font_px = (float)fpx_d;
    } else {
        nd.font_px = 14.0f;
    }
    nd.bold = extract_span_bool(obj_s, obj_e, "bold", false);

    char raw_lbl[80] = "";
    (void)extract_span_str(obj_s, obj_e, "label", raw_lbl, sizeof(raw_lbl));
    clean_label_segment(raw_lbl, nd.label, sizeof(nd.label));
    nd.parent_idx = parent_idx;
    int my_idx = px_tree_push(out, &nd);

    const char *ch = json_find_key_in_span(obj_s, obj_e, "children");
    if (ch && *ch == '[') {
        const char *cp = ch + 1;
        while (cp < obj_e) {
            while (cp < obj_e && (isspace((unsigned char)*cp) || *cp == ',')) cp++;
            if (cp >= obj_e || *cp == ']') break;
            if (*cp != '{') break;
            const char *next = px_parse_tree_rec(cp, obj_e, my_idx >= 0 ? my_idx : parent_idx, out);
            if (next <= cp) break;
            cp = next;
        }
    }
    return q;
}

static bool px_rect_overlap(const px_node_t *a, const px_node_t *b, float min_frac_a) {
    float x0 = a->vx > b->vx ? a->vx : b->vx;
    float y0 = a->vy > b->vy ? a->vy : b->vy;
    float x1 = (a->vx + a->vw) < (b->vx + b->vw) ? (a->vx + a->vw) : (b->vx + b->vw);
    float y1 = (a->vy + a->vh) < (b->vy + b->vh) ? (a->vy + a->vh) : (b->vy + b->vh);
    float iw = x1 - x0;
    float ih = y1 - y0;
    if (iw < 4.0f || ih < 4.0f) return false;
    float area_a = a->vw * a->vh;
    return area_a > 1.0f && (iw * ih) >= area_a * min_frac_a;
}

/* Exact paint-order comparator matching ig_render_plan.c (z_index*2 + sticky, DOM tie-break).
 * Returns true iff node o_idx paints strictly AFTER (above) node n_idx and is not an ancestor of n_idx. */
static bool px_paints_after(const px_tree_t *t, int o_idx, int n_idx) {
    if (o_idx == n_idx || o_idx < 0 || n_idx < 0) return false;
    int a = o_idx;
    int b = n_idx;
    int da = t->items[a].depth;
    int db = t->items[b].depth;
    while (da > db && a >= 0) { a = t->items[a].parent_idx; da--; }
    while (db > da && b >= 0) { b = t->items[b].parent_idx; db--; }
    if (a == b) {
        return t->items[o_idx].depth > t->items[n_idx].depth;
    }
    while (a >= 0 && b >= 0 && t->items[a].parent_idx != t->items[b].parent_idx) {
        a = t->items[a].parent_idx;
        b = t->items[b].parent_idx;
    }
    if (a < 0 || b < 0) return false;
    if (t->items[a].z != t->items[b].z) {
        return t->items[a].z > t->items[b].z;
    }
    return a > b;
}

static bool px_is_covered_after(const px_tree_t *t, int idx) {
    const px_node_t *nd = &t->items[idx];
    float cx = nd->vx + nd->vw * 0.5f;
    float cy = nd->vy + nd->vh * 0.5f;
    for (int j = 0; j < t->count; j++) {
        if (j == idx) continue;
        const px_node_t *o = &t->items[j];
        if (!o->in_vp || !o->occludes) continue;
        /* Cheap AABB rejection before tree-ancestor paint-order walk */
        if (o->vx + o->vw <= nd->vx || o->vx >= nd->vx + nd->vw ||
            o->vy + o->vh <= nd->vy || o->vy >= nd->vy + nd->vh) {
            continue;
        }
        bool center_hit = (cx >= o->vx && cx <= o->vx + o->vw &&
                           cy >= o->vy && cy <= o->vy + o->vh);
        if (!center_hit && !px_rect_overlap(nd, o, 0.20f)) continue;
        if (px_paints_after(t, j, idx)) {
            return true;
        }
    }
    return false;
}

static bool px_overlaps_live_backdrop(const px_tree_t *t, int tidx, int *out_bidx) {
    const px_node_t *tn = &t->items[tidx];
    int last_b = -1;
    for (int i = 0; i < t->count; i++) {
        if (i == tidx) continue;
        const px_node_t *b = &t->items[i];
        if (!b->in_vp) continue;
        if (b->kind != PX_KIND_SHADER && b->kind != PX_KIND_IMAGE) continue;
        if (!px_rect_overlap(tn, b, 0.25f)) continue;
        if (!px_paints_after(t, tidx, i)) continue;
        if (last_b < 0 || px_paints_after(t, i, last_b)) last_b = i;
    }
    if (last_b < 0) return false;
    /* If an opaque ancestor painted AFTER the backdrop covers this text, static audit covers it */
    for (int a = tn->parent_idx; a >= 0; a = t->items[a].parent_idx) {
        if (t->items[a].opaque && !t->items[a].hidden &&
            px_paints_after(t, a, last_b) &&
            px_rect_overlap(tn, &t->items[a], 0.85f)) {
            return false;
        }
    }
    if (out_bidx) *out_bidx = last_b;
    return true;
}

typedef struct {
    uint32_t cnt[256];
    uint64_t sum_r[256];
    uint64_t sum_g[256];
    uint64_t sum_b[256];
    double   sum_l[256];
    uint32_t total;
    int      min_r, max_r, min_g, max_g, min_b, max_b;
} px_hist_t;

static void px_hist_pct(const px_hist_t *h, uint32_t num, uint32_t den,
                        float *out_r, float *out_g, float *out_b, float *out_l) {
    if (h->total == 0u) {
        *out_r = *out_g = *out_b = *out_l = 0.0f;
        return;
    }
    uint32_t target = (uint32_t)(((uint64_t)(h->total - 1u) * (uint64_t)num) / (uint64_t)den);
    uint32_t acc = 0u;
    for (int b = 0; b < 256; b++) {
        uint32_t c = h->cnt[b];
        if (c == 0u) continue;
        acc += c;
        if (acc > target) {
            *out_r = (float)h->sum_r[b] / (float)c;
            *out_g = (float)h->sum_g[b] / (float)c;
            *out_b = (float)h->sum_b[b] / (float)c;
            *out_l = (float)(h->sum_l[b] / (double)c);
            return;
        }
    }
    *out_r = *out_g = *out_b = *out_l = 0.0f;
}

/*
 * First-principles optical contrast of a rendered text node over a live shader/image backdrop:
 *  - Measures the actual unobstructed backdrop RGB & linear luminance rendered inside the
 *    text rect (via brightness histogram percentiles away from glyph strokes).
 *  - Composites the text node's exact resolved foreground ink (fg_r, fg_g, fg_b, fg_a) over
 *    the measured rendered backdrop and computes exact WCAG 2.x luminance contrast.
 *  - Verifies the rendered text rect actually contains glyph ink variance against the backdrop
 *    so clipped/buried/invisible text cannot pass on nominal tokens alone.
 */
static float px_measure_text_contrast(const audit_img_t *img, float sx, float sy, const px_node_t *nd) {
    float fx0 = nd->vx * sx, fy0 = nd->vy * sy;
    float fx1 = (nd->vx + nd->vw) * sx, fy1 = (nd->vy + nd->vh) * sy;
    int x0 = fx0 > 0.0f ? (int)fx0 : 0;
    int y0 = fy0 > 0.0f ? (int)fy0 : 0;
    int x1 = fx1 > 0.0f ? (int)(fx1 + 0.9999f) : 0;
    int y1 = fy1 > 0.0f ? (int)(fy1 + 0.9999f) : 0;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)img->w) x1 = (int)img->w;
    if (y1 > (int)img->h) y1 = (int)img->h;
    int bw = x1 - x0;
    int bh = y1 - y0;
    if (bw < 6 || bh < 6) return 21.0f;

    int step = (bw * bh > 96000) ? 2 : 1;
    px_hist_t h;
    memset(&h, 0, sizeof(h));
    h.min_r = h.min_g = h.min_b = 255;

    for (int py = y0; py < y1; py += step) {
        const uint8_t *row = img->rgba + (size_t)py * (size_t)img->w * 4u;
        for (int px = x0; px < x1; px += step) {
            const uint8_t *p = row + (size_t)px * 4u;
            int r = p[0], g = p[1], b = p[2];
            if (r < h.min_r) h.min_r = r;
            if (r > h.max_r) h.max_r = r;
            if (g < h.min_g) h.min_g = g;
            if (g > h.max_g) h.max_g = g;
            if (b < h.min_b) h.min_b = b;
            if (b > h.max_b) h.max_b = b;
            int yb = (r * 77 + g * 150 + b * 29 + 128) >> 8;
            if (yb < 0) yb = 0;
            if (yb > 255) yb = 255;
            h.cnt[yb]++;
            h.sum_r[yb] += (uint64_t)r;
            h.sum_g[yb] += (uint64_t)g;
            h.sum_b[yb] += (uint64_t)b;
            h.sum_l[yb] += (double)px_rgb_luma(p);
            h.total++;
        }
    }
    if (h.total == 0u) return 21.0f;

    int sr = h.max_r - h.min_r;
    int sg = h.max_g - h.min_g;
    int sb = h.max_b - h.min_b;
    int span = sr > sg ? sr : sg;
    if (sb > span) span = sb;

    if (!nd->has_fg) {
        float r1, g1, b1, l_lo, r2, g2, b2, l_hi;
        px_hist_pct(&h, 10u, 100u, &r1, &g1, &b1, &l_lo);
        px_hist_pct(&h, 90u, 100u, &r2, &g2, &b2, &l_hi);
        return (l_hi + 0.05f) / (l_lo + 0.05f);
    }

    uint8_t fg_rgb[3] = { nd->fg_r, nd->fg_g, nd->fg_b };
    float l_fg_pure = px_rgb_luma(fg_rgb);

    float r50, g50, b50, l50;
    px_hist_pct(&h, 50u, 100u, &r50, &g50, &b50, &l50);

    /* Sample unobstructed rendered backdrop pixels on the side away from glyph strokes */
    float bg_r = r50, bg_g = g50, bg_b = b50, l_bg = l50;
    if (l50 > l_fg_pure + 0.02f) {
        px_hist_pct(&h, 70u, 100u, &bg_r, &bg_g, &bg_b, &l_bg);
    } else if (l50 < l_fg_pure - 0.02f) {
        px_hist_pct(&h, 30u, 100u, &bg_r, &bg_g, &bg_b, &l_bg);
    }

    float a = nd->fg_a;
    float eff_r = (float)nd->fg_r * a + bg_r * (1.0f - a);
    float eff_g = (float)nd->fg_g * a + bg_g * (1.0f - a);
    float eff_b = (float)nd->fg_b * a + bg_b * (1.0f - a);
    float l_fg  = px_rgb_f_luma(eff_r, eff_g, eff_b);

    float hi = l_fg > l_bg ? l_fg : l_bg;
    float lo = l_fg > l_bg ? l_bg : l_fg;
    float cr = (hi + 0.05f) / (lo + 0.05f);

    /* If >= 50% of the text box is visible yet painted 0 glyph variance, fail invisible/clipped text */
    if (nd->vw >= nd->rw * 0.5f && nd->vh >= nd->rh * 0.5f && span <= 2) {
        return 1.0f;
    }
    return cr;
}

/* Returns max RGB channel range across interior pixels (0..255); <= 1 means completely blank. */
static int px_measure_interior_span(const audit_img_t *img, float sx, float sy, const px_node_t *nd) {
    float fx0 = nd->vx * sx, fy0 = nd->vy * sy;
    float fx1 = (nd->vx + nd->vw) * sx, fy1 = (nd->vy + nd->vh) * sy;
    int x0 = fx0 > 0.0f ? (int)fx0 : 0;
    int y0 = fy0 > 0.0f ? (int)fy0 : 0;
    int x1 = fx1 > 0.0f ? (int)(fx1 + 0.9999f) : 0;
    int y1 = fy1 > 0.0f ? (int)(fy1 + 0.9999f) : 0;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)img->w) x1 = (int)img->w;
    if (y1 > (int)img->h) y1 = (int)img->h;

    int bw = x1 - x0;
    int bh = y1 - y0;
    /* Independent X/Y straight-edge border clearance plus rounded-corner square exclusion */
    int mx = (int)(3.5f * sx + 1.5f);
    int my = (int)(3.5f * sy + 1.5f);
    if (mx < 2) mx = 2;
    if (my < 2) my = 2;
    if (mx > bw / 5) mx = bw / 5;
    if (my > bh / 5) my = bh / 5;
    if (bw <= mx * 2 + 2 || bh <= my * 2 + 2) return 255;

    int min_dim = bw < bh ? bw : bh;
    int cx_in = (int)(28.0f * sx + 2.0f);
    int cy_in = (int)(28.0f * sy + 2.0f);
    int c_frac = (min_dim * 22) / 100;
    if (c_frac > cx_in) cx_in = c_frac;
    if (c_frac > cy_in) cy_in = c_frac;
    if (cx_in > bw / 3) cx_in = bw / 3;
    if (cy_in > bh / 3) cy_in = bh / 3;
    if (cx_in < mx) cx_in = mx;
    if (cy_in < my) cy_in = my;

    int min_r = 255, max_r = 0, min_g = 255, max_g = 0, min_b = 255, max_b = 0;
    int sampled = 0;
    for (int py = y0 + my; py < y1 - my; py++) {
        int dy = (py - y0) < ((y1 - 1) - py) ? (py - y0) : ((y1 - 1) - py);
        const uint8_t *row = img->rgba + (size_t)py * (size_t)img->w * 4u;
        for (int px = x0 + mx; px < x1 - mx; px++) {
            int dx = (px - x0) < ((x1 - 1) - px) ? (px - x0) : ((x1 - 1) - px);
            if (dx < cx_in && dy < cy_in) continue;
            const uint8_t *p = row + (size_t)px * 4u;
            if (p[0] < min_r) min_r = p[0];
            if (p[0] > max_r) max_r = p[0];
            if (p[1] < min_g) min_g = p[1];
            if (p[1] > max_g) max_g = p[1];
            if (p[2] < min_b) min_b = p[2];
            if (p[2] > max_b) max_b = p[2];
            sampled++;
        }
    }
    if (sampled == 0) return 255;
    int sr = max_r - min_r;
    int sg = max_g - min_g;
    int sb = max_b - min_b;
    int span = sr > sg ? sr : sg;
    return sb > span ? sb : span;
}

static void px_audit_image(const char *sock, const char *sdir, const char *slug,
                           const char *theme_tag, const audit_img_t *img,
                           const px_tree_t *tree, float vp_w, float vp_h,
                           route_result_t *res) {
    if (!img->rgba || img->w == 0u || img->h == 0u || vp_w < 1.0f || vp_h < 1.0f) return;
    float sx = (float)img->w / vp_w;
    float sy = (float)img->h / vp_h;
    char rstep[128], thstep[32];
    snprintf(rstep, sizeof(rstep), "route %.115s", res->route);
    snprintf(thstep, sizeof(thstep), "theme %s", theme_tag);

    int contrast_fails = 0, blank_fails = 0;
    for (int i = 0; i < tree->count; i++) {
        const px_node_t *nd = &tree->items[i];
        if (!nd->in_vp || nd->hidden || nd->disabled) continue;

        if (nd->kind == PX_KIND_TEXT && contrast_fails < 4 &&
            nd->vw >= 6.0f && nd->vh >= 8.0f && px_has_non_ws(nd->label)) {
            int bidx = -1;
            if (px_overlaps_live_backdrop(tree, i, &bidx) && !px_is_covered_after(tree, i)) {
                bool is_large = (nd->font_px >= 24.0f) || (nd->bold && nd->font_px >= 18.5f);
                float req_cr  = is_large ? 3.0f : 4.0f;
                float cr = px_measure_text_contrast(img, sx, sy, nd);
                if (cr + 0.02f < req_cr) {
                    contrast_fails++;
                    res->pixel_audit_fails++;
                    const char *bkind = (tree->items[bidx].kind == PX_KIND_SHADER) ? "IG_SHADER_CANVAS" : "IG_IMAGE";
                    char ctrl[128], msg[256];
                    snprintf(ctrl, sizeof(ctrl), "text:%.80s", nd->label);
                    snprintf(msg, sizeof(msg),
                             "[%s] Rendered text '%.48s' over %s has contrast %.2f:1 (< %.1f:1)",
                             theme_tag, nd->label, bkind, (double)cr, (double)req_cr);
                    const char *st[] = { rstep, thstep, "pixel-contrast" };
                    record_defect_ex(res, sock, sdir, slug, "1.4.3", "SHADER_BACKDROP_CONTRAST",
                                     ctrl, nd->id, true, (double)cr, (double)req_cr, st, 3, msg);
                }
            }
        } else if ((nd->kind == PX_KIND_VECTOR || nd->kind == PX_KIND_CANVAS) && blank_fails < 4) {
            float min_sz = (nd->kind == PX_KIND_CANVAS) ? 24.0f : 16.0f;
            if (nd->rw >= min_sz && nd->rh >= min_sz &&
                nd->vw >= min_sz && nd->vh >= min_sz &&
                nd->vw >= nd->rw * 0.5f && nd->vh >= nd->rh * 0.5f &&
                !px_is_covered_after(tree, i)) {
                int span = px_measure_interior_span(img, sx, sy, nd);
                if (span <= 1) {
                    blank_fails++;
                    res->pixel_audit_fails++;
                    const char *kn = (nd->kind == PX_KIND_CANVAS) ? "IG_CANVAS_2D" : "IG_NODE_VECTOR";
                    char ctrl[128], msg[256];
                    snprintf(ctrl, sizeof(ctrl), "%s:%.80s",
                             nd->kind == PX_KIND_CANVAS ? "canvas" : "vector",
                             nd->label[0] ? nd->label : "<unlabeled>");
                    snprintf(msg, sizeof(msg),
                             "[%s] Visible %s '%.48s' (%.0fx%.0f) painted completely blank (interior RGB span=%d <= 1 LSB)",
                             theme_tag, kn, nd->label[0] ? nd->label : "unnamed",
                             (double)nd->rw, (double)nd->rh, span);
                    const char *st[] = { rstep, thstep, "pixel-vector-check" };
                    record_defect_ex(res, sock, sdir, slug, "1.1.1", "BLANK_VECTOR_CANVAS",
                                     ctrl, nd->id, true, (double)span, 2.0, st, 3, msg);
                }
            }
        }
    }
}

static bool px_tree_needs_pixels(const px_tree_t *tree) {
    for (int i = 0; i < tree->count; i++) {
        uint8_t k = tree->items[i].kind;
        if (k == PX_KIND_SHADER || k == PX_KIND_IMAGE ||
            k == PX_KIND_VECTOR || k == PX_KIND_CANVAS) {
            return true;
        }
    }
    return false;
}

static void px_audit_theme_pass(const char *sock, const char *sdir, const char *slug,
                                const char *theme_tag, const char *png_path,
                                const char *tree_json, const char *size_str,
                                route_result_t *res) {
    if (!png_path || !png_path[0] || !tree_json || !tree_json[0]) return;
    px_tree_t tree = { NULL, 0, 0 };
    (void)px_parse_tree_rec(tree_json, tree_json + strlen(tree_json), -1, &tree);
    if (!px_tree_needs_pixels(&tree)) {
        free(tree.items);
        return;
    }
    int vw = 1280, vh = 760;
    if (size_str && size_str[0]) {
        char *ep = NULL;
        long pw = strtol(size_str, &ep, 10);
        if (ep && (*ep == 'x' || *ep == 'X')) {
            long ph = strtol(ep + 1, &ep, 10);
            if (pw > 0 && ph > 0) { vw = (int)pw; vh = (int)ph; }
        }
    }
    float vp_w = (tree.count > 0 && tree.items[0].rw >= 100.0f) ? tree.items[0].rw : (float)vw;
    float vp_h = (tree.count > 0 && tree.items[0].rh >= 100.0f) ? tree.items[0].rh : (float)vh;

    audit_img_t img = { 0u, 0u, NULL };
    if (png_load_rgba(png_path, &img)) {
        px_audit_image(sock, sdir, slug, theme_tag, &img, &tree, vp_w, vp_h, res);
        free(img.rgba);
    }
    free(tree.items);
}

static void audit_pixels_run(const char *sock, const char *sdir, const char *slug,
                             const char *dark_png, const char *light_png,
                             const char *dark_tree_json, const char *light_tree_json,
                             const char *size_str, route_result_t *res) {
    px_init_srgb_lut();
    px_audit_theme_pass(sock, sdir, slug, "dark",  dark_png,  dark_tree_json,  size_str, res);
    px_audit_theme_pass(sock, sdir, slug, "light", light_png,
                        (light_tree_json && light_tree_json[0]) ? light_tree_json : dark_tree_json,
                        size_str, res);
}

#endif /* IGNI_AUDIT_PIXELS_H */
