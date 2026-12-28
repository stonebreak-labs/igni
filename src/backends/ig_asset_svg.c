#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "ig_asset_svg_internal.h"
#include "igni/core/ig_theme.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    ig_svg_slice_t name;
    ig_svg_slice_t val;
} svg_attr_t;

static void apply_style_prop(ig_svg_style_t *st, ig_svg_slice_t k, ig_svg_slice_t v) {
    ig_rgba_t col = ig_rgba(0.0f, 0.0f, 0.0f, 1.0f);
    float num = 0.0f;
    const char *vp = v.p;
    if (ig_svg_slice_ieq(k, "fill")) {
        int r = ig_svg_parse_color(v, &col);
        if (r == 1)      { st->fill = col; st->has_fill = true; st->fill_current = false; }
        else if (r == 2) { st->has_fill = false; st->fill_current = false; }
        else if (r == 3) { st->has_fill = true; st->fill_current = true; }
    } else if (ig_svg_slice_ieq(k, "stroke")) {
        int r = ig_svg_parse_color(v, &col);
        if (r == 1)      { st->stroke = col; st->has_stroke = true; st->stroke_current = false; }
        else if (r == 2) { st->has_stroke = false; st->stroke_current = false; }
        else if (r == 3) { st->has_stroke = true; st->stroke_current = true; }
    } else if (ig_svg_slice_ieq(k, "color")) {
        if (ig_svg_parse_color(v, &col) == 1) { st->color = col; st->has_color = true; }
    } else if (ig_svg_slice_ieq(k, "stroke-width")) {
        if (ig_svg_parse_num(&vp, v.end, &num) && num >= 0.0f) st->stroke_width = num;
    } else if (ig_svg_slice_ieq(k, "stroke-linecap")) {
        ig_svg_slice_t tv = ig_svg_slice_trim(v);
        if (ig_svg_slice_ieq(tv, "round"))       st->linecap = IG_SVG_CAP_ROUND;
        else if (ig_svg_slice_ieq(tv, "square")) st->linecap = IG_SVG_CAP_SQUARE;
        else if (ig_svg_slice_ieq(tv, "butt"))   st->linecap = IG_SVG_CAP_BUTT;
    } else if (ig_svg_slice_ieq(k, "stroke-linejoin")) {
        ig_svg_slice_t tv = ig_svg_slice_trim(v);
        if (ig_svg_slice_ieq(tv, "round"))      st->linejoin = IG_SVG_JOIN_ROUND;
        else if (ig_svg_slice_ieq(tv, "bevel")) st->linejoin = IG_SVG_JOIN_BEVEL;
        else if (ig_svg_slice_ieq(tv, "miter")) st->linejoin = IG_SVG_JOIN_MITER;
    } else if (ig_svg_slice_ieq(k, "fill-rule")) {
        ig_svg_slice_t tv = ig_svg_slice_trim(v);
        if (ig_svg_slice_ieq(tv, "evenodd"))      st->evenodd = true;
        else if (ig_svg_slice_ieq(tv, "nonzero")) st->evenodd = false;
    } else if (ig_svg_slice_ieq(k, "opacity")) {
        if (ig_svg_parse_num(&vp, v.end, &num)) st->opacity *= ig_clampf(num, 0.0f, 1.0f);
    } else if (ig_svg_slice_ieq(k, "fill-opacity")) {
        if (ig_svg_parse_num(&vp, v.end, &num)) st->fill_opacity = ig_clampf(num, 0.0f, 1.0f);
    } else if (ig_svg_slice_ieq(k, "stroke-opacity")) {
        if (ig_svg_parse_num(&vp, v.end, &num)) st->stroke_opacity = ig_clampf(num, 0.0f, 1.0f);
    } else if (ig_svg_slice_ieq(k, "transform")) {
        st->mat = ig_svg_mat_mul(st->mat, ig_svg_parse_transform(v));
    } else if (ig_svg_slice_ieq(k, "display") && ig_svg_slice_ieq(ig_svg_slice_trim(v), "none")) {
        st->hidden = true;
    } else if (ig_svg_slice_ieq(k, "visibility") && ig_svg_slice_ieq(ig_svg_slice_trim(v), "hidden")) {
        st->hidden = true;
    }
}

static void apply_inline_css_style(ig_svg_style_t *st, ig_svg_slice_t raw) {
    const char *p = raw.p, *end = raw.end;
    while (p < end) {
        while (p < end && (isspace((unsigned char)*p) || *p == ';')) p++;
        const char *ks = p;
        while (p < end && *p != ':' && *p != ';') p++;
        if (p >= end || *p != ':') {
            while (p < end && *p != ';') p++;
            continue;
        }
        ig_svg_slice_t k = ig_svg_slice_trim((ig_svg_slice_t){ ks, p });
        p++;
        const char *vs = p;
        while (p < end && *p != ';') p++;
        ig_svg_slice_t v = ig_svg_slice_trim((ig_svg_slice_t){ vs, p });
        apply_style_prop(st, k, v);
    }
}

static uint32_t parse_tag_attrs(const char *p, const char *end, svg_attr_t *out, uint32_t cap) {
    uint32_t count = 0u;
    while (p < end && count < cap) {
        while (p < end && (isspace((unsigned char)*p) || *p == '/')) p++;
        if (p >= end) break;
        const char *ks = p;
        while (p < end && !isspace((unsigned char)*p) && *p != '=' && *p != '/') p++;
        ig_svg_slice_t k = { ks, p };
        while (p < end && isspace((unsigned char)*p)) p++;
        if (p >= end || *p != '=') continue;
        p++;
        while (p < end && isspace((unsigned char)*p)) p++;
        if (p >= end) break;
        char q = *p;
        ig_svg_slice_t v;
        if (q == '"' || q == '\'') {
            p++;
            const char *vs = p;
            while (p < end && *p != q) p++;
            v.p = vs; v.end = p;
            if (p < end) p++;
        } else {
            const char *vs = p;
            while (p < end && !isspace((unsigned char)*p) && *p != '/') p++;
            v.p = vs; v.end = p;
        }
        out[count].name = k;
        out[count].val  = v;
        count++;
    }
    return count;
}

static bool attr_num(const svg_attr_t *attrs, uint32_t n, const char *name, float *out) {
    for (uint32_t i = 0u; i < n; i++) {
        if (ig_svg_slice_ieq(attrs[i].name, name)) {
            const char *p = attrs[i].val.p;
            return ig_svg_parse_num(&p, attrs[i].val.end, out);
        }
    }
    return false;
}

static bool attr_slice(const svg_attr_t *attrs, uint32_t n, const char *name, ig_svg_slice_t *out) {
    for (uint32_t i = 0u; i < n; i++) {
        if (ig_svg_slice_ieq(attrs[i].name, name)) {
            *out = attrs[i].val;
            return true;
        }
    }
    return false;
}

static bool is_skipped_container(ig_svg_slice_t tag) {
    return ig_svg_slice_ieq(tag, "defs") || ig_svg_slice_ieq(tag, "clipPath") ||
           ig_svg_slice_ieq(tag, "mask") || ig_svg_slice_ieq(tag, "title") ||
           ig_svg_slice_ieq(tag, "desc") || ig_svg_slice_ieq(tag, "metadata") ||
           ig_svg_slice_ieq(tag, "style") || ig_svg_slice_ieq(tag, "linearGradient") ||
           ig_svg_slice_ieq(tag, "radialGradient") || ig_svg_slice_ieq(tag, "symbol");
}

static void render_shape_tag(ig_svg_canvas_t *cv, ig_svg_slice_t tag,
                             const svg_attr_t *attrs, uint32_t nattrs,
                             const ig_svg_style_t *st, ig_rgba_t cur_col) {
    if (st->hidden) return;
    ig_svg_poly_clear(&cv->poly);
    bool fillable = true;

    if (ig_svg_slice_ieq(tag, "path")) {
        ig_svg_slice_t d;
        if (!attr_slice(attrs, nattrs, "d", &d)) return;
        ig_svg_build_path_d(&cv->poly, st->mat, d);
    } else if (ig_svg_slice_ieq(tag, "rect")) {
        float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f, rx = 0.0f, ry = 0.0f;
        (void)attr_num(attrs, nattrs, "x", &x);
        (void)attr_num(attrs, nattrs, "y", &y);
        (void)attr_num(attrs, nattrs, "width", &w);
        (void)attr_num(attrs, nattrs, "height", &h);
        bool has_rx = attr_num(attrs, nattrs, "rx", &rx);
        bool has_ry = attr_num(attrs, nattrs, "ry", &ry);
        if (has_rx && !has_ry) ry = rx;
        if (has_ry && !has_rx) rx = ry;
        ig_svg_build_rect(&cv->poly, st->mat, x, y, w, h, rx, ry);
    } else if (ig_svg_slice_ieq(tag, "circle")) {
        float cx = 0.0f, cy = 0.0f, r = 0.0f;
        (void)attr_num(attrs, nattrs, "cx", &cx);
        (void)attr_num(attrs, nattrs, "cy", &cy);
        (void)attr_num(attrs, nattrs, "r", &r);
        ig_svg_build_ellipse(&cv->poly, st->mat, cx, cy, r, r);
    } else if (ig_svg_slice_ieq(tag, "ellipse")) {
        float cx = 0.0f, cy = 0.0f, rx = 0.0f, ry = 0.0f;
        (void)attr_num(attrs, nattrs, "cx", &cx);
        (void)attr_num(attrs, nattrs, "cy", &cy);
        (void)attr_num(attrs, nattrs, "rx", &rx);
        (void)attr_num(attrs, nattrs, "ry", &ry);
        ig_svg_build_ellipse(&cv->poly, st->mat, cx, cy, rx, ry);
    } else if (ig_svg_slice_ieq(tag, "line")) {
        float lx1 = 0.0f, ly1 = 0.0f, lx2 = 0.0f, ly2 = 0.0f;
        (void)attr_num(attrs, nattrs, "x1", &lx1);
        (void)attr_num(attrs, nattrs, "y1", &ly1);
        (void)attr_num(attrs, nattrs, "x2", &lx2);
        (void)attr_num(attrs, nattrs, "y2", &ly2);
        ig_svg_pt_t a = ig_svg_mat_pt(st->mat, lx1, ly1);
        ig_svg_pt_t b = ig_svg_mat_pt(st->mat, lx2, ly2);
        (void)ig_svg_poly_move(&cv->poly, a.x, a.y);
        (void)ig_svg_poly_line(&cv->poly, b.x, b.y);
        fillable = false;
    } else if (ig_svg_slice_ieq(tag, "polyline") || ig_svg_slice_ieq(tag, "polygon")) {
        ig_svg_slice_t pts;
        if (!attr_slice(attrs, nattrs, "points", &pts)) return;
        ig_svg_build_points(&cv->poly, st->mat, pts, ig_svg_slice_ieq(tag, "polygon"));
    } else {
        return;
    }

    if (cv->poly.sub_count == 0u) return;
    ig_rgba_t resolved_cur = st->has_color ? st->color : cur_col;
    if (fillable && st->has_fill) {
        ig_rgba_t fc = st->fill_current ? resolved_cur : st->fill;
        fc.a *= st->opacity * st->fill_opacity;
        ig_svg_canvas_fill_poly(cv, &cv->poly, fc, st->evenodd);
    }
    if (st->has_stroke && st->stroke_width > 0.0f) {
        ig_rgba_t sc = st->stroke_current ? resolved_cur : st->stroke;
        sc.a *= st->opacity * st->stroke_opacity;
        float sw = st->stroke_width * ig_svg_mat_scale_est(st->mat);
        ig_svg_canvas_stroke_poly(cv, &cv->poly, sc, sw, st->linecap, st->linejoin);
    }
}

static ig_svg_mat_t compute_viewbox_mat(const svg_attr_t *attrs, uint32_t nattrs,
                                        uint32_t target_w, uint32_t target_h) {
    float vx = 0.0f, vy = 0.0f, vw = 24.0f, vh = 24.0f;
    ig_svg_slice_t vb;
    bool got_vb = false;
    if (attr_slice(attrs, nattrs, "viewBox", &vb)) {
        const char *p = vb.p;
        float a = 0.0f, b = 0.0f, c = 0.0f, d = 0.0f;
        if (ig_svg_parse_num(&p, vb.end, &a) && ig_svg_parse_num(&p, vb.end, &b) &&
            ig_svg_parse_num(&p, vb.end, &c) && ig_svg_parse_num(&p, vb.end, &d) &&
            c > 0.0f && d > 0.0f) {
            vx = a; vy = b; vw = c; vh = d;
            got_vb = true;
        }
    }
    if (!got_vb) {
        float w = 0.0f, h = 0.0f;
        if (attr_num(attrs, nattrs, "width", &w) && w > 0.0f) vw = w;
        if (attr_num(attrs, nattrs, "height", &h) && h > 0.0f) vh = h;
    }
    float sx = (float)target_w / vw, sy = (float)target_h / vh;
    float s = sx < sy ? sx : sy;
    float ox = ((float)target_w - vw * s) * 0.5f - vx * s;
    float oy = ((float)target_h - vh * s) * 0.5f - vy * s;
    ig_svg_mat_t m = { s, 0.0f, 0.0f, s, ox, oy };
    return m;
}

static bool walk_svg_document(ig_svg_canvas_t *cv, const char *svg, size_t len,
                              ig_rgba_t cur_col) {
    ig_svg_style_t stack[IG_SVG_MAX_DEPTH + 1u];
    memset(&stack[0], 0, sizeof(stack[0]));
    stack[0].fill           = ig_rgba(0.0f, 0.0f, 0.0f, 1.0f);
    stack[0].has_fill       = true;
    stack[0].stroke_width   = 1.0f;
    stack[0].opacity        = 1.0f;
    stack[0].fill_opacity   = 1.0f;
    stack[0].stroke_opacity = 1.0f;
    stack[0].mat            = ig_svg_mat_ident();

    uint32_t depth = 0u, overflow_depth = 0u, elem_count = 0u;
    bool found_svg = false;
    const char *p = svg, *end = svg + len;

    while (p < end && elem_count < IG_SVG_MAX_ELEMENTS) {
        while (p < end && *p != '<') p++;
        if (p >= end) break;
        p++;
        if (p >= end) break;

        if (*p == '!') {
            if (p + 2 < end && p[1] == '-' && p[2] == '-') {
                p += 3;
                while (p + 2 < end && !(p[0] == '-' && p[1] == '-' && p[2] == '>')) p++;
                p = (p + 2 < end) ? (p + 3) : end;
            } else {
                while (p < end && *p != '>') p++;
                if (p < end) p++;
            }
            continue;
        }
        if (*p == '?') {
            while (p + 1 < end && !(p[0] == '?' && p[1] == '>')) p++;
            p = (p + 1 < end) ? (p + 2) : end;
            continue;
        }

        bool is_close = (*p == '/');
        if (is_close) p++;
        while (p < end && isspace((unsigned char)*p)) p++;

        const char *ts = p;
        while (p < end && !isspace((unsigned char)*p) && *p != '>' && *p != '/') p++;
        ig_svg_slice_t tag = { ts, p };

        const char *attr_start = p;
        bool in_sq = false, in_dq = false;
        while (p < end) {
            char ch = *p;
            if (in_dq)      { if (ch == '"') in_dq = false; }
            else if (in_sq) { if (ch == '\'') in_sq = false; }
            else {
                if (ch == '"')       in_dq = true;
                else if (ch == '\'') in_sq = true;
                else if (ch == '>')  break;
            }
            p++;
        }
        if (p >= end) break;
        const char *tag_end = p;
        p++;

        if (is_close) {
            if (overflow_depth > 0u) overflow_depth--;
            else if (depth > 0u)     depth--;
            continue;
        }

        const char *ae = tag_end;
        while (ae > attr_start && isspace((unsigned char)ae[-1])) ae--;
        bool self_close = (ae > attr_start && ae[-1] == '/');
        if (self_close) ae--;

        elem_count++;
        svg_attr_t attrs[32];
        uint32_t nattrs = parse_tag_attrs(attr_start, ae, attrs, 32u);

        ig_svg_style_t st = stack[depth];
        if (ig_svg_slice_ieq(tag, "svg") && !found_svg) {
            found_svg = true;
            st.mat = compute_viewbox_mat(attrs, nattrs, cv->w, cv->h);
        }
        if (is_skipped_container(tag)) st.hidden = true;

        for (uint32_t i = 0u; i < nattrs; i++) {
            if (!ig_svg_slice_ieq(attrs[i].name, "style")) apply_style_prop(&st, attrs[i].name, attrs[i].val);
        }
        for (uint32_t i = 0u; i < nattrs; i++) {
            if (ig_svg_slice_ieq(attrs[i].name, "style")) apply_inline_css_style(&st, attrs[i].val);
        }
        if (found_svg && overflow_depth == 0u) render_shape_tag(cv, tag, attrs, nattrs, &st, cur_col);

        if (!self_close) {
            if (depth < IG_SVG_MAX_DEPTH) { depth++; stack[depth] = st; }
            else overflow_depth++;
        }
    }
    return found_svg;
}

/* ==================== Public SVG Asset APIs ==================== */

bool ig_svg_rasterize_rgba8(const char *svg_utf8, size_t svg_len,
                            uint32_t target_w, uint32_t target_h,
                            ig_svg_color_mode_t mode, ig_rgba_t tint,
                            bool is_dark_surface, uint8_t **out_rgba8) {
    if (out_rgba8) *out_rgba8 = NULL;
    if (!svg_utf8 || svg_len == 0u || !out_rgba8 || svg_len > IG_SVG_MAX_FILE_BYTES) return false;
    if (target_w == 0u || target_h == 0u ||
        target_w > IG_SVG_MAX_DIM || target_h > IG_SVG_MAX_DIM) return false;

    ig_svg_canvas_t cv;
    if (!ig_svg_canvas_init(&cv, target_w, target_h)) return false;

    ig_rgba_t cur_col = (tint.a > 0.0f)
                            ? tint
                            : (is_dark_surface ? ig_rgba(1.0f, 1.0f, 1.0f, 1.0f)
                                               : ig_rgba(0.08f, 0.09f, 0.11f, 1.0f));
    if (!walk_svg_document(&cv, svg_utf8, svg_len, cur_col)) {
        ig_svg_canvas_free(&cv);
        return false;
    }

    uint8_t *rgba = (uint8_t *)malloc((size_t)target_w * (size_t)target_h * 4u);
    if (!rgba) {
        ig_svg_canvas_free(&cv);
        return false;
    }
    ig_svg_canvas_finish_rgba8(&cv, mode, tint, is_dark_surface, rgba);
    ig_svg_canvas_free(&cv);
    *out_rgba8 = rgba;
    return true;
}

void ig_svg_free_rgba8(uint8_t *rgba8) {
    free(rgba8);
}

ig_image_t ig_svg_load_mem(ig_ctx_t *ctx, const char *svg_utf8, size_t svg_len,
                           uint32_t target_w, uint32_t target_h,
                           ig_svg_color_mode_t mode, ig_rgba_t tint) {
    if (!ctx || !svg_utf8 || svg_len == 0u) return IG_IMAGE_NULL;
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    bool is_dark = tok ? tok->is_dark : true;
    ig_rgba_t eff_tint = tint;
    if (eff_tint.a <= 0.0f && tok &&
        (mode == IG_SVG_COLOR_THEME_ADAPT || mode == IG_SVG_COLOR_PRESERVE ||
         mode == IG_SVG_COLOR_MONOCHROME)) {
        eff_tint = tok->fg_primary;
    }

    uint8_t *rgba = NULL;
    if (!ig_svg_rasterize_rgba8(svg_utf8, svg_len, target_w, target_h,
                                mode, eff_tint, is_dark, &rgba) || !rgba) {
        return IG_IMAGE_NULL;
    }
    ig_image_t img = ig_image_create_rgba8(
        ctx, rgba, target_w, target_h, IG_IMAGE_LINEAR | IG_IMAGE_CLAMP | IG_IMAGE_SRGB);
    ig_svg_free_rgba8(rgba);
    return img;
}

ig_image_t ig_svg_load_file(ig_ctx_t *ctx, const char *path,
                            uint32_t target_w, uint32_t target_h,
                            ig_svg_color_mode_t mode, ig_rgba_t tint) {
    if (!ctx || !path || !path[0]) return IG_IMAGE_NULL;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return IG_IMAGE_NULL;

    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) ||
        st.st_size <= 0 || (uint64_t)st.st_size > (uint64_t)IG_SVG_MAX_FILE_BYTES) {
        close(fd);
        return IG_IMAGE_NULL;
    }

    size_t sz = (size_t)st.st_size;
    char *buf = (char *)malloc(sz);
    if (!buf) {
        close(fd);
        return IG_IMAGE_NULL;
    }
    size_t got = 0u;
    while (got < sz) {
        ssize_t n = read(fd, buf + got, sz - got);
        if (n < 0) {
            if (errno == EINTR) continue;
            free(buf); close(fd); return IG_IMAGE_NULL;
        }
        if (n == 0) { free(buf); close(fd); return IG_IMAGE_NULL; }
        got += (size_t)n;
    }
    close(fd);

    ig_image_t img = ig_svg_load_mem(ctx, buf, got, target_w, target_h, mode, tint);
    free(buf);
    return img;
}
