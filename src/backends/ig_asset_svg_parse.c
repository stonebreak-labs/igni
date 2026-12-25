#include "ig_asset_svg_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define IG_SVG_KAPPA 0.5522847498f

bool ig_svg_slice_ieq(ig_svg_slice_t s, const char *lit) {
    size_t n = (size_t)(s.end - s.p);
    size_t ln = strlen(lit);
    if (n != ln) return false;
    for (size_t i = 0u; i < n; i++) {
        if (tolower((unsigned char)s.p[i]) != tolower((unsigned char)lit[i])) return false;
    }
    return true;
}

ig_svg_slice_t ig_svg_slice_trim(ig_svg_slice_t s) {
    while (s.p < s.end && isspace((unsigned char)*s.p)) s.p++;
    while (s.end > s.p && isspace((unsigned char)s.end[-1])) s.end--;
    return s;
}

static void skip_ws_comma(const char **p, const char *end) {
    while (*p < end && (isspace((unsigned char)**p) || **p == ',')) (*p)++;
}

bool ig_svg_parse_num(const char **pp, const char *end, float *out) {
    const char *p = *pp;
    skip_ws_comma(&p, end);
    if (p >= end) return false;

    const char *start = p;
    if (*p == '+' || *p == '-') p++;
    bool has_digit = false;
    while (p < end && isdigit((unsigned char)*p)) { has_digit = true; p++; }
    if (p < end && *p == '.') {
        p++;
        while (p < end && isdigit((unsigned char)*p)) { has_digit = true; p++; }
    }
    if (!has_digit) return false;

    if (p < end && (*p == 'e' || *p == 'E')) {
        const char *ep = p + 1;
        if (ep < end && (*ep == '+' || *ep == '-')) ep++;
        const char *ed = ep;
        while (ep < end && isdigit((unsigned char)*ep)) ep++;
        if (ep > ed) p = ep;
    }

    char buf[64];
    size_t len = (size_t)(p - start);
    if (len >= sizeof(buf)) len = sizeof(buf) - 1u;
    memcpy(buf, start, len);
    buf[len] = '\0';
    char *tail = NULL;
    double val = strtod(buf, &tail);
    if (!tail || tail == buf || !isfinite(val) || fabs(val) > 1e30) return false;
    *out = (float)val;
    *pp = p;
    return true;
}

static bool parse_svg_flag(const char **pp, const char *end, bool *out) {
    const char *p = *pp;
    skip_ws_comma(&p, end);
    if (p >= end || (*p != '0' && *p != '1')) return false;
    *out = (*p == '1');
    *pp = p + 1;
    return true;
}

/* ==================== CSS Color & Transform Parsers ==================== */

static int hex_nib(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

typedef struct {
    const char *name;
    uint32_t    rgb;
} svg_named_color_t;

static const svg_named_color_t k_svg_named_colors[] = {
    { "black", 0x000000u }, { "white", 0xFFFFFFu }, { "red", 0xFF0000u },
    { "green", 0x008000u }, { "blue", 0x0000FFu }, { "yellow", 0xFFFF00u },
    { "cyan", 0x00FFFFu }, { "aqua", 0x00FFFFu }, { "magenta", 0xFF00FFu },
    { "fuchsia", 0xFF00FFu }, { "gray", 0x808080u }, { "grey", 0x808080u },
    { "silver", 0xC0C0C0u }, { "maroon", 0x800000u }, { "olive", 0x808000u },
    { "lime", 0x00FF00u }, { "teal", 0x008080u }, { "navy", 0x000080u },
    { "purple", 0x800080u }, { "orange", 0xFFA500u }, { "pink", 0xFFC0CBu },
    { "gold", 0xFFD700u }, { "indigo", 0x4B0082u }, { "violet", 0xEE82EEu },
    { "coral", 0xFF7F50u }, { "crimson", 0xDC143Cu }, { "tomato", 0xFF6347u },
    { "darkgray", 0xA9A9A9u }, { "darkgrey", 0xA9A9A9u },
    { "lightgray", 0xD3D3D3u }, { "lightgrey", 0xD3D3D3u },
    { "dimgray", 0x696969u }, { "dimgrey", 0x696969u },
    { "slategray", 0x708090u }, { "slategrey", 0x708090u },
    { "rebeccapurple", 0x663399u }, { "royalblue", 0x4169E1u },
    { "steelblue", 0x4682B4u }, { "dodgerblue", 0x1E90FFu },
    { "deepskyblue", 0x00BFFFu }, { "limegreen", 0x32CD32u },
    { "forestgreen", 0x228B22u }, { "seagreen", 0x2E8B57u },
    { "goldenrod", 0xDAA520u }, { "chocolate", 0xD2691Eu },
    { "brown", 0xA52A2Au }, { "beige", 0xF5F5DCu }, { "ivory", 0xFFFFF0u },
    { "snow", 0xFFFAFAu }, { "whitesmoke", 0xF5F5F5u }
};

int ig_svg_parse_color(ig_svg_slice_t raw, ig_rgba_t *out) {
    ig_svg_slice_t s = ig_svg_slice_trim(raw);
    size_t n = (size_t)(s.end - s.p);
    if (n == 0u) return 0;
    if (ig_svg_slice_ieq(s, "none")) return 2;
    if (ig_svg_slice_ieq(s, "transparent")) {
        *out = ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
        return 1;
    }
    if (ig_svg_slice_ieq(s, "currentColor")) return 3;

    if (s.p[0] == '#') {
        size_t hn = n - 1u;
        const char *h = s.p + 1;
        if (hn == 3u || hn == 4u) {
            int r = hex_nib(h[0]), g = hex_nib(h[1]), b = hex_nib(h[2]);
            int a = (hn == 4u) ? hex_nib(h[3]) : 15;
            if (r < 0 || g < 0 || b < 0 || a < 0) return 0;
            *out = ig_rgba((float)(r * 17) / 255.0f, (float)(g * 17) / 255.0f,
                           (float)(b * 17) / 255.0f, (float)(a * 17) / 255.0f);
            return 1;
        }
        if (hn == 6u || hn == 8u) {
            int nibs[8];
            for (size_t i = 0u; i < hn; i++) {
                nibs[i] = hex_nib(h[i]);
                if (nibs[i] < 0) return 0;
            }
            float r = (float)(nibs[0] * 16 + nibs[1]) / 255.0f;
            float g = (float)(nibs[2] * 16 + nibs[3]) / 255.0f;
            float b = (float)(nibs[4] * 16 + nibs[5]) / 255.0f;
            float a = (hn == 8u) ? ((float)(nibs[6] * 16 + nibs[7]) / 255.0f) : 1.0f;
            *out = ig_rgba(r, g, b, a);
            return 1;
        }
        return 0;
    }

    if (n >= 5u && tolower((unsigned char)s.p[0]) == 'r' &&
        tolower((unsigned char)s.p[1]) == 'g' && tolower((unsigned char)s.p[2]) == 'b') {
        const char *p = s.p + 3;
        if (p < s.end && tolower((unsigned char)*p) == 'a') p++;
        while (p < s.end && isspace((unsigned char)*p)) p++;
        if (p >= s.end || *p != '(') return 0;
        p++;
        float ch[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        for (int i = 0; i < 3; i++) {
            if (!ig_svg_parse_num(&p, s.end, &ch[i])) return 0;
            if (p < s.end && *p == '%') { ch[i] = ig_clampf(ch[i] / 100.0f, 0.0f, 1.0f); p++; }
            else                        { ch[i] = ig_clampf(ch[i] / 255.0f, 0.0f, 1.0f); }
        }
        while (p < s.end && (isspace((unsigned char)*p) || *p == ',' || *p == '/')) p++;
        if (p < s.end && *p != ')') {
            float av = 1.0f;
            if (ig_svg_parse_num(&p, s.end, &av)) {
                if (p < s.end && *p == '%') { av /= 100.0f; p++; }
                ch[3] = ig_clampf(av, 0.0f, 1.0f);
            }
        }
        *out = ig_rgba(ch[0], ch[1], ch[2], ch[3]);
        return 1;
    }

    for (size_t i = 0u; i < sizeof(k_svg_named_colors) / sizeof(k_svg_named_colors[0]); i++) {
        if (ig_svg_slice_ieq(s, k_svg_named_colors[i].name)) {
            uint32_t c = k_svg_named_colors[i].rgb;
            *out = ig_rgba((float)((c >> 16) & 0xFFu) / 255.0f,
                           (float)((c >> 8) & 0xFFu) / 255.0f,
                           (float)(c & 0xFFu) / 255.0f, 1.0f);
            return 1;
        }
    }
    return 0;
}

ig_svg_mat_t ig_svg_parse_transform(ig_svg_slice_t raw) {
    ig_svg_mat_t acc = ig_svg_mat_ident();
    const char *p = raw.p, *end = raw.end;
    while (p < end) {
        while (p < end && (isspace((unsigned char)*p) || *p == ',')) p++;
        const char *ns = p;
        while (p < end && isalpha((unsigned char)*p)) p++;
        ig_svg_slice_t name = { ns, p };
        while (p < end && isspace((unsigned char)*p)) p++;
        if (p >= end || *p != '(') break;
        p++;
        const char *args_start = p;
        while (p < end && *p != ')') p++;
        const char *args_end = p;
        if (p < end && *p == ')') p++;

        float v[6] = { 0.0f };
        int nv = 0;
        const char *ap = args_start;
        while (nv < 6 && ig_svg_parse_num(&ap, args_end, &v[nv])) nv++;

        ig_svg_mat_t t = ig_svg_mat_ident();
        if (ig_svg_slice_ieq(name, "translate") && nv >= 1) {
            t.e = v[0];
            t.f = (nv >= 2) ? v[1] : 0.0f;
        } else if (ig_svg_slice_ieq(name, "scale") && nv >= 1) {
            t.a = v[0];
            t.d = (nv >= 2) ? v[1] : v[0];
        } else if (ig_svg_slice_ieq(name, "rotate") && nv >= 1) {
            float rad = v[0] * (IG_SVG_PI / 180.0f);
            float cs = cosf(rad), sn = sinf(rad);
            ig_svg_mat_t rot = { cs, sn, -sn, cs, 0.0f, 0.0f };
            if (nv >= 3) {
                ig_svg_mat_t t1 = { 1.0f, 0.0f, 0.0f, 1.0f, v[1], v[2] };
                ig_svg_mat_t t2 = { 1.0f, 0.0f, 0.0f, 1.0f, -v[1], -v[2] };
                t = ig_svg_mat_mul(ig_svg_mat_mul(t1, rot), t2);
            } else {
                t = rot;
            }
        } else if (ig_svg_slice_ieq(name, "matrix") && nv == 6) {
            t.a = v[0]; t.b = v[1]; t.c = v[2]; t.d = v[3]; t.e = v[4]; t.f = v[5];
        } else if (ig_svg_slice_ieq(name, "skewX") && nv >= 1) {
            t.c = tanf(v[0] * (IG_SVG_PI / 180.0f));
        } else if (ig_svg_slice_ieq(name, "skewY") && nv >= 1) {
            t.b = tanf(v[0] * (IG_SVG_PI / 180.0f));
        }
        acc = ig_svg_mat_mul(acc, t);
    }
    return acc;
}

/* ==================== SVG Path `d` & Shape Builders ==================== */

void ig_svg_build_path_d(ig_svg_poly_t *poly, ig_svg_mat_t m, ig_svg_slice_t d) {
    const char *p = d.p, *end = d.end;
    float cx = 0.0f, cy = 0.0f, sx = 0.0f, sy = 0.0f;
    float last_c2x = 0.0f, last_c2y = 0.0f, last_qx = 0.0f, last_qy = 0.0f;
    char cmd = 0, prev_cmd = 0;

    while (p < end && !poly->overflowed) {
        skip_ws_comma(&p, end);
        if (p >= end) break;
        if (isalpha((unsigned char)*p)) {
            cmd = *p++;
        } else if (cmd == 0) {
            break;
        } else if (cmd == 'M') {
            cmd = 'L';
        } else if (cmd == 'm') {
            cmd = 'l';
        }

        bool rel = (cmd >= 'a' && cmd <= 'z');
        char u = (char)toupper((unsigned char)cmd);
        float a = 0.0f, b = 0.0f, c = 0.0f, dv = 0.0f, e = 0.0f, f = 0.0f;
        bool f1 = false, f2 = false;

        if (u == 'Z') {
            ig_svg_poly_close(poly);
            cx = sx; cy = sy;
            prev_cmd = cmd;
            cmd = 0;
            continue;
        }
        if (u != 'M' && poly->sub_count > 0u && poly->subs[poly->sub_count - 1u].closed) {
            ig_svg_pt_t sp = ig_svg_mat_pt(m, cx, cy);
            (void)ig_svg_poly_move(poly, sp.x, sp.y);
        }
        if (u == 'M' || u == 'L' || u == 'T') {
            if (!ig_svg_parse_num(&p, end, &a) || !ig_svg_parse_num(&p, end, &b)) break;
            float nx = rel ? cx + a : a, ny = rel ? cy + b : b;
            if (u == 'M') {
                ig_svg_pt_t pt = ig_svg_mat_pt(m, nx, ny);
                (void)ig_svg_poly_move(poly, pt.x, pt.y);
                sx = nx; sy = ny;
            } else if (u == 'L') {
                ig_svg_pt_t pt = ig_svg_mat_pt(m, nx, ny);
                (void)ig_svg_poly_line(poly, pt.x, pt.y);
            } else {
                float qx = (prev_cmd == 'Q' || prev_cmd == 'q' || prev_cmd == 'T' || prev_cmd == 't')
                               ? (2.0f * cx - last_qx) : cx;
                float qy = (prev_cmd == 'Q' || prev_cmd == 'q' || prev_cmd == 'T' || prev_cmd == 't')
                               ? (2.0f * cy - last_qy) : cy;
                ig_svg_poly_quad(poly, m, cx, cy, qx, qy, nx, ny);
                last_qx = qx; last_qy = qy;
            }
            cx = nx; cy = ny;
        } else if (u == 'H' || u == 'V') {
            if (!ig_svg_parse_num(&p, end, &a)) break;
            if (u == 'H') cx = rel ? cx + a : a;
            else          cy = rel ? cy + a : a;
            ig_svg_pt_t pt = ig_svg_mat_pt(m, cx, cy);
            (void)ig_svg_poly_line(poly, pt.x, pt.y);
        } else if (u == 'C') {
            if (!ig_svg_parse_num(&p, end, &a) || !ig_svg_parse_num(&p, end, &b) ||
                !ig_svg_parse_num(&p, end, &c) || !ig_svg_parse_num(&p, end, &dv) ||
                !ig_svg_parse_num(&p, end, &e) || !ig_svg_parse_num(&p, end, &f)) break;
            float c1x = rel ? cx + a : a, c1y = rel ? cy + b : b;
            float c2x = rel ? cx + c : c, c2y = rel ? cy + dv : dv;
            float nx  = rel ? cx + e : e, ny  = rel ? cy + f : f;
            ig_svg_poly_cubic(poly, m, cx, cy, c1x, c1y, c2x, c2y, nx, ny);
            last_c2x = c2x; last_c2y = c2y;
            cx = nx; cy = ny;
        } else if (u == 'S') {
            if (!ig_svg_parse_num(&p, end, &c) || !ig_svg_parse_num(&p, end, &dv) ||
                !ig_svg_parse_num(&p, end, &e) || !ig_svg_parse_num(&p, end, &f)) break;
            float c1x = (prev_cmd == 'C' || prev_cmd == 'c' || prev_cmd == 'S' || prev_cmd == 's')
                            ? (2.0f * cx - last_c2x) : cx;
            float c1y = (prev_cmd == 'C' || prev_cmd == 'c' || prev_cmd == 'S' || prev_cmd == 's')
                            ? (2.0f * cy - last_c2y) : cy;
            float c2x = rel ? cx + c : c, c2y = rel ? cy + dv : dv;
            float nx  = rel ? cx + e : e, ny  = rel ? cy + f : f;
            ig_svg_poly_cubic(poly, m, cx, cy, c1x, c1y, c2x, c2y, nx, ny);
            last_c2x = c2x; last_c2y = c2y;
            cx = nx; cy = ny;
        } else if (u == 'Q') {
            if (!ig_svg_parse_num(&p, end, &a) || !ig_svg_parse_num(&p, end, &b) ||
                !ig_svg_parse_num(&p, end, &c) || !ig_svg_parse_num(&p, end, &dv)) break;
            float qx = rel ? cx + a : a, qy = rel ? cy + b : b;
            float nx = rel ? cx + c : c, ny = rel ? cy + dv : dv;
            ig_svg_poly_quad(poly, m, cx, cy, qx, qy, nx, ny);
            last_qx = qx; last_qy = qy;
            cx = nx; cy = ny;
        } else if (u == 'A') {
            if (!ig_svg_parse_num(&p, end, &a) || !ig_svg_parse_num(&p, end, &b) ||
                !ig_svg_parse_num(&p, end, &c) || !parse_svg_flag(&p, end, &f1) ||
                !parse_svg_flag(&p, end, &f2) || !ig_svg_parse_num(&p, end, &e) ||
                !ig_svg_parse_num(&p, end, &f)) break;
            float nx = rel ? cx + e : e, ny = rel ? cy + f : f;
            ig_svg_poly_arc(poly, m, cx, cy, a, b, c, f1, f2, nx, ny);
            cx = nx; cy = ny;
        } else {
            break;
        }
        prev_cmd = cmd;
    }
}

void ig_svg_build_ellipse(ig_svg_poly_t *poly, ig_svg_mat_t m,
                          float cx, float cy, float rx, float ry) {
    if (rx <= 0.0f || ry <= 0.0f) return;
    float kx = rx * IG_SVG_KAPPA, ky = ry * IG_SVG_KAPPA;
    ig_svg_pt_t p0 = ig_svg_mat_pt(m, cx + rx, cy);
    (void)ig_svg_poly_move(poly, p0.x, p0.y);
    ig_svg_poly_cubic(poly, m, cx + rx, cy, cx + rx, cy + ky, cx + kx, cy + ry, cx, cy + ry);
    ig_svg_poly_cubic(poly, m, cx, cy + ry, cx - kx, cy + ry, cx - rx, cy + ky, cx - rx, cy);
    ig_svg_poly_cubic(poly, m, cx - rx, cy, cx - rx, cy - ky, cx - kx, cy - ry, cx, cy - ry);
    ig_svg_poly_cubic(poly, m, cx, cy - ry, cx + kx, cy - ry, cx + rx, cy - ky, cx + rx, cy);
    ig_svg_poly_close(poly);
}

void ig_svg_build_rect(ig_svg_poly_t *poly, ig_svg_mat_t m,
                       float x, float y, float w, float h, float rx, float ry) {
    if (w <= 0.0f || h <= 0.0f) return;
    if (rx < 0.0f) rx = 0.0f;
    if (ry < 0.0f) ry = 0.0f;
    if (rx > w * 0.5f) rx = w * 0.5f;
    if (ry > h * 0.5f) ry = h * 0.5f;

    if (rx <= 1e-4f || ry <= 1e-4f) {
        ig_svg_pt_t a = ig_svg_mat_pt(m, x, y);
        ig_svg_pt_t b = ig_svg_mat_pt(m, x + w, y);
        ig_svg_pt_t c = ig_svg_mat_pt(m, x + w, y + h);
        ig_svg_pt_t d = ig_svg_mat_pt(m, x, y + h);
        (void)ig_svg_poly_move(poly, a.x, a.y);
        (void)ig_svg_poly_line(poly, b.x, b.y);
        (void)ig_svg_poly_line(poly, c.x, c.y);
        (void)ig_svg_poly_line(poly, d.x, d.y);
        ig_svg_poly_close(poly);
        return;
    }

    float kx = rx * IG_SVG_KAPPA, ky = ry * IG_SVG_KAPPA;
    ig_svg_pt_t st = ig_svg_mat_pt(m, x + rx, y);
    (void)ig_svg_poly_move(poly, st.x, st.y);
    ig_svg_pt_t p1 = ig_svg_mat_pt(m, x + w - rx, y);
    (void)ig_svg_poly_line(poly, p1.x, p1.y);
    ig_svg_poly_cubic(poly, m, x + w - rx, y, x + w - rx + kx, y, x + w, y + ry - ky, x + w, y + ry);
    ig_svg_pt_t p2 = ig_svg_mat_pt(m, x + w, y + h - ry);
    (void)ig_svg_poly_line(poly, p2.x, p2.y);
    ig_svg_poly_cubic(poly, m, x + w, y + h - ry, x + w, y + h - ry + ky, x + w - rx + kx, y + h, x + w - rx, y + h);
    ig_svg_pt_t p3 = ig_svg_mat_pt(m, x + rx, y + h);
    (void)ig_svg_poly_line(poly, p3.x, p3.y);
    ig_svg_poly_cubic(poly, m, x + rx, y + h, x + rx - kx, y + h, x, y + h - ry + ky, x, y + h - ry);
    ig_svg_pt_t p4 = ig_svg_mat_pt(m, x, y + ry);
    (void)ig_svg_poly_line(poly, p4.x, p4.y);
    ig_svg_poly_cubic(poly, m, x, y + ry, x, y + ry - ky, x + rx - kx, y, x + rx, y);
    ig_svg_poly_close(poly);
}

void ig_svg_build_points(ig_svg_poly_t *poly, ig_svg_mat_t m, ig_svg_slice_t pts_s, bool close) {
    const char *p = pts_s.p, *end = pts_s.end;
    float x = 0.0f, y = 0.0f;
    bool first = true;
    while (ig_svg_parse_num(&p, end, &x) && ig_svg_parse_num(&p, end, &y)) {
        ig_svg_pt_t pt = ig_svg_mat_pt(m, x, y);
        if (first) { (void)ig_svg_poly_move(poly, pt.x, pt.y); first = false; }
        else       { (void)ig_svg_poly_line(poly, pt.x, pt.y); }
    }
    if (close && !first) ig_svg_poly_close(poly);
}
