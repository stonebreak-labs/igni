/*
 * tools/igni_audit_pixels.h — Rendered-Pixel Shader/Image Contrast & Blank Vector/Canvas Audit
 *
 * Included by tools/igni_audit.c and executed directly against the already-captured Dark &
 * Light route framebuffer PNGs (zero extra process spawns) paired with the live `tree` JSON:
 *   1. SHADER_BACKDROP_CONTRAST: Samples actual rendered linear sRGB luminance (WCAG 2.x)
 *      underneath foreground IG_NODE_TEXT nodes overlapping a live IG_SHADER_CANVAS or
 *      IG_IMAGE backdrop (not shielded by an intermediate opaque box) and flags unreadable
 *      text (measured local contrast < 3.0:1).
 *   2. BLANK_VECTOR_CANVAS: Samples interior pixels (inset past 1px borders/corners) of
 *      visible non-decorative IG_NODE_VECTOR (>= 16x16) and IG_CANVAS_2D (>= 24x24) nodes
 *      across Dark & Light captures, flagging 0-variance blank drawings (max - min <= 1 LSB).
 */
#ifndef IGNI_AUDIT_PIXELS_H
#define IGNI_AUDIT_PIXELS_H

#define PX_MAX_NODES 2048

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
    float    rx, ry, rw, rh;
    float    vx, vy, vw, vh;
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
            /* Exact x^2.4 = x^2 * (x^2)^(1/5) via 8 Newton steps (0 libm pow_data.lo bloat) */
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

static inline float px_rgb_luma(const uint8_t *p) {
    return 0.2126f * g_px_srgb_lut[p[0]] +
           0.7152f * g_px_srgb_lut[p[1]] +
           0.0722f * g_px_srgb_lut[p[2]];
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

    int my_idx = -1;
    if (out->count < out->cap) {
        px_node_t nd;
        memset(&nd, 0, sizeof(nd));
        nd.id = extract_span_u32(obj_s, obj_e, "id", 0u);
        char kstr[24] = "";
        (void)extract_span_str(obj_s, obj_e, "kind", kstr, sizeof(kstr));
        nd.kind = px_parse_kind(kstr);
        nd.in_vp    = extract_span_bool(obj_s, obj_e, "in_viewport", false);
        nd.hidden   = extract_span_bool(obj_s, obj_e, "hidden", false);
        nd.disabled = extract_span_bool(obj_s, obj_e, "disabled", false);
        nd.opaque   = extract_span_bool(obj_s, obj_e, "opaque", false);
        (void)extract_span_rect4(obj_s, obj_e, "rect", &nd.rx, &nd.ry, &nd.rw, &nd.rh);
        if (!extract_span_rect4(obj_s, obj_e, "vis", &nd.vx, &nd.vy, &nd.vw, &nd.vh)) {
            nd.vx = nd.rx; nd.vy = nd.ry; nd.vw = nd.rw; nd.vh = nd.rh;
        }
        char raw_lbl[80] = "";
        (void)extract_span_str(obj_s, obj_e, "label", raw_lbl, sizeof(raw_lbl));
        clean_label_segment(raw_lbl, nd.label, sizeof(nd.label));
        nd.parent_idx = parent_idx;
        my_idx = out->count++;
        out->items[my_idx] = nd;
    }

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

static bool px_is_covered_after(const px_tree_t *t, int idx) {
    const px_node_t *nd = &t->items[idx];
    for (int j = idx + 1; j < t->count; j++) {
        const px_node_t *o = &t->items[j];
        if (!o->in_vp || o->hidden || !o->opaque) continue;
        if (o->vx <= nd->vx + 1.0f && o->vy <= nd->vy + 1.0f &&
            (o->vx + o->vw) >= (nd->vx + nd->vw) - 1.0f &&
            (o->vy + o->vh) >= (nd->vy + nd->vh) - 1.0f) {
            return true;
        }
    }
    return false;
}

static bool px_overlaps_live_backdrop(const px_tree_t *t, int tidx, int *out_bidx) {
    const px_node_t *tn = &t->items[tidx];
    int last_b = -1;
    for (int i = 0; i < tidx; i++) {
        const px_node_t *b = &t->items[i];
        if (!b->in_vp) continue;
        if (b->kind != PX_KIND_SHADER && b->kind != PX_KIND_IMAGE) continue;
        if (px_rect_overlap(tn, b, 0.25f)) last_b = i;
    }
    if (last_b < 0) return false;
    /* If an opaque ancestor painted AFTER the backdrop covers this text, static audit covers it */
    for (int a = tn->parent_idx; a > last_b && a >= 0; a = t->items[a].parent_idx) {
        if (t->items[a].opaque && !t->items[a].hidden && px_rect_overlap(tn, &t->items[a], 0.85f)) {
            return false;
        }
    }
    if (out_bidx) *out_bidx = last_b;
    return true;
}

/* Measure local WCAG 2.x contrast of anti-aliased glyph strokes inside a rendered text box. */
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
    int gw = (bw + step - 1) / step;
    int gh = (bh + step - 1) / step;
    float *luma = (float *)malloc((size_t)gw * (size_t)gh * sizeof(float));
    if (!luma) return 21.0f;

    float sum_luma = 0.0f;
    for (int gy = 0; gy < gh; gy++) {
        int py = y0 + gy * step;
        const uint8_t *row = img->rgba + (size_t)py * (size_t)img->w * 4u;
        for (int gx = 0; gx < gw; gx++) {
            int px = x0 + gx * step;
            float lv = px_rgb_luma(row + (size_t)px * 4u);
            luma[(size_t)gy * (size_t)gw + (size_t)gx] = lv;
            sum_luma += lv;
        }
    }
    float mean_luma = sum_luma / (float)(gw * gh);
    bool thin_dark_on_light = (mean_luma > 0.50f) && (bh <= (int)(26.0f * sy + 0.5f));

    int rad = (int)(3.0f * sx + 0.5f);
    if (rad < 3) rad = 3;
    if (rad > 6) rad = 6;
    if (step > 1) rad = (rad + 1) / 2;

    static const int k_dx[8] = { -1, 1, 0, 0, -1, 1, -1, 1 };
    static const int k_dy[8] = { 0, 0, -1, 1, -1, -1, 1, 1 };

    float top[12];
    for (int k = 0; k < 12; k++) top[k] = 1.0f;

    for (int gy = 0; gy < gh; gy++) {
        for (int gx = 0; gx < gw; gx++) {
            float c = luma[(size_t)gy * (size_t)gw + (size_t)gx];
            float lo = c, hi = c;
            for (int r = 1; r <= rad; r += (r == 1 ? 1 : 2)) {
                for (int d = 0; d < 8; d++) {
                    int nx = gx + k_dx[d] * r;
                    int ny = gy + k_dy[d] * r;
                    if (nx < 0 || ny < 0 || nx >= gw || ny >= gh) continue;
                    float lv = luma[(size_t)ny * (size_t)gw + (size_t)nx];
                    if (lv < lo) lo = lv;
                    if (lv > hi) hi = lv;
                }
            }
            float eff_lo = lo;
            if (thin_dark_on_light && hi > 0.50f && lo < hi) {
                /* Recover true glyph ink luminance from 1x-DPI ~0.78 AA stem coverage on light bg */
                eff_lo = (lo - 0.22f * hi) / 0.78f;
                if (eff_lo < 0.0f) eff_lo = 0.0f;
            }
            float cr = (hi + 0.05f) / (eff_lo + 0.05f);
            if (cr > top[11]) {
                int pos = 11;
                while (pos > 0 && cr > top[pos - 1]) {
                    top[pos] = top[pos - 1];
                    pos--;
                }
                top[pos] = cr;
            }
        }
    }

    free(luma);
    return top[7];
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
    int ix = bw / 8;
    int iy = bh / 8;
    int max_in = (int)(4.0f * sx + 2.0f);
    if (ix < 2) ix = 2;
    if (iy < 2) iy = 2;
    if (ix > max_in) ix = max_in;
    if (iy > max_in) iy = max_in;
    if (bw <= ix * 2 + 2 || bh <= iy * 2 + 2) return 255;

    int min_r = 255, max_r = 0, min_g = 255, max_g = 0, min_b = 255, max_b = 0;
    for (int py = y0 + iy; py < y1 - iy; py++) {
        const uint8_t *row = img->rgba + (size_t)py * (size_t)img->w * 4u;
        for (int px = x0 + ix; px < x1 - ix; px++) {
            const uint8_t *p = row + (size_t)px * 4u;
            if (p[0] < min_r) min_r = p[0];
            if (p[0] > max_r) max_r = p[0];
            if (p[1] < min_g) min_g = p[1];
            if (p[1] > max_g) max_g = p[1];
            if (p[2] < min_b) min_b = p[2];
            if (p[2] > max_b) max_b = p[2];
        }
    }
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
                float cr = px_measure_text_contrast(img, sx, sy, nd);
                if (cr + 0.02f < 3.0f) {
                    contrast_fails++;
                    res->pixel_audit_fails++;
                    const char *bkind = (tree->items[bidx].kind == PX_KIND_SHADER) ? "IG_SHADER_CANVAS" : "IG_IMAGE";
                    char ctrl[128], msg[256];
                    snprintf(ctrl, sizeof(ctrl), "text:%.80s", nd->label);
                    snprintf(msg, sizeof(msg),
                             "[%s] Rendered text '%.48s' over %s has pixel contrast %.2f:1 (< 3.0:1)",
                             theme_tag, nd->label, bkind, (double)cr);
                    const char *st[] = { rstep, thstep, "pixel-contrast" };
                    record_defect_ex(res, sock, sdir, slug, "1.4.3", "SHADER_BACKDROP_CONTRAST",
                                     ctrl, nd->id, true, (double)cr, 3.0, st, 3, msg);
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

static void audit_pixels_run(const char *sock, const char *sdir, const char *slug,
                             const char *dark_png, const char *light_png,
                             const char *tree_json, const char *size_str,
                             route_result_t *res) {
    if (!tree_json || !tree_json[0]) return;
    px_init_srgb_lut();

    px_tree_t tree;
    tree.items = (px_node_t *)calloc(PX_MAX_NODES, sizeof(px_node_t));
    tree.count = 0;
    tree.cap   = PX_MAX_NODES;
    if (!tree.items) return;

    (void)px_parse_tree_rec(tree_json, tree_json + strlen(tree_json), -1, &tree);

    bool need_pixels = false;
    for (int i = 0; i < tree.count; i++) {
        uint8_t k = tree.items[i].kind;
        if (k == PX_KIND_SHADER || k == PX_KIND_IMAGE ||
            k == PX_KIND_VECTOR || k == PX_KIND_CANVAS) {
            need_pixels = true;
            break;
        }
    }
    if (!need_pixels) {
        free(tree.items);
        return;
    }

    int vw = 1280, vh = 760;
    if (size_str && size_str[0]) (void)sscanf(size_str, "%dx%d", &vw, &vh);
    float vp_w = (tree.count > 0 && tree.items[0].rw >= 100.0f) ? tree.items[0].rw : (float)vw;
    float vp_h = (tree.count > 0 && tree.items[0].rh >= 100.0f) ? tree.items[0].rh : (float)vh;

    audit_img_t img_d = { 0u, 0u, NULL };
    if (dark_png && dark_png[0] && png_load_rgba(dark_png, &img_d)) {
        px_audit_image(sock, sdir, slug, "dark", &img_d, &tree, vp_w, vp_h, res);
        free(img_d.rgba);
    }

    audit_img_t img_l = { 0u, 0u, NULL };
    if (light_png && light_png[0] && png_load_rgba(light_png, &img_l)) {
        px_audit_image(sock, sdir, slug, "light", &img_l, &tree, vp_w, vp_h, res);
        free(img_l.rgba);
    }

    free(tree.items);
}

#endif /* IGNI_AUDIT_PIXELS_H */
