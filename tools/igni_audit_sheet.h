/*
 * tools/igni_audit_sheet.h — Contact-sheet rasterizer, tile composition & report emission
 * Included only by tools/igni_audit.c (single-TU unity compilation).
 */
#ifndef IGNI_AUDIT_SHEET_H
#define IGNI_AUDIT_SHEET_H

/* ==================== PNG Loading & Pixel-Diff ==================== */

static bool png_load_rgba(const char *path, audit_img_t *out) {
    memset(out, 0, sizeof(*out));
#ifdef IG_MINIPNG
    return ig_minipng_read_rgba(path, &out->w, &out->h, &out->rgba);
#else
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png ? png_create_info_struct(png) : NULL;
    if (!png || !info || setjmp(png_jmpbuf(png))) {
        if (png) png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        free(out->rgba);
        out->rgba = NULL;
        return false;
    }
    png_init_io(png, fp);
    png_read_info(png, info);
    out->w = png_get_image_width(png, info);
    out->h = png_get_image_height(png, info);
    int ct = png_get_color_type(png, info);
    int bd = png_get_bit_depth(png, info);
    if (bd == 16) png_set_strip_16(png);
    if (ct == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (ct == PNG_COLOR_TYPE_GRAY && bd < 8) png_set_expand_gray_1_2_4_to_8(png);
    if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
    if (ct == PNG_COLOR_TYPE_RGB || ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_PALETTE) {
        png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
    }
    if (ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_GRAY_ALPHA) png_set_gray_to_rgb(png);
    png_read_update_info(png, info);

    out->rgba = (uint8_t *)malloc((size_t)out->w * (size_t)out->h * 4u);
    png_bytep *rows = (png_bytep *)malloc((size_t)out->h * sizeof(png_bytep));
    if (!out->rgba || !rows) {
        free(rows);
        free(out->rgba);
        out->rgba = NULL;
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return false;
    }
    for (uint32_t y = 0u; y < out->h; y++) rows[y] = out->rgba + (size_t)y * (size_t)out->w * 4u;
    png_read_image(png, rows);
    free(rows);
    png_destroy_read_struct(&png, &info, NULL);
    fclose(fp);
    return true;
#endif
}

static bool png_diff_exact(const char *pa, const char *pb, double *out_pct,
                           uint64_t *out_diff_pixels, int *out_max_delta) {
    audit_img_t a, b;
    if (!png_load_rgba(pa, &a) || !png_load_rgba(pb, &b)) {
        free(a.rgba); free(b.rgba);
        return false;
    }
    if (a.w != b.w || a.h != b.h || a.w == 0u || a.h == 0u) {
        free(a.rgba); free(b.rgba);
        return false;
    }
    uint64_t total = (uint64_t)a.w * (uint64_t)a.h;
    uint64_t diff = 0u;
    int max_delta = 0;
    for (uint64_t i = 0u; i < total; i++) {
        size_t o = (size_t)i * 4u;
        int dr = abs((int)a.rgba[o + 0] - (int)b.rgba[o + 0]);
        int dg = abs((int)a.rgba[o + 1] - (int)b.rgba[o + 1]);
        int db = abs((int)a.rgba[o + 2] - (int)b.rgba[o + 2]);
        int da = abs((int)a.rgba[o + 3] - (int)b.rgba[o + 3]);
        int m = dr;
        if (dg > m) m = dg;
        if (db > m) m = db;
        if (da > m) m = da;
        if (m > max_delta) max_delta = m;
        if (m != 0) diff++;
    }
    free(a.rgba);
    free(b.rgba);
    if (out_pct)         *out_pct         = ((double)diff * 100.0) / (double)total;
    if (out_diff_pixels) *out_diff_pixels = diff;
    if (out_max_delta)   *out_max_delta   = max_delta;
    return true;
}

/* Classic 5x7 column-major printable ASCII bitmap font (0x20..0x7E, 475 B). */
static const uint8_t k_font5x7[95][5] = {
    {0x00,0x00,0x00,0x00,0x00}, /* ' ' */ {0x00,0x00,0x5F,0x00,0x00}, /* '!' */
    {0x00,0x07,0x00,0x07,0x00}, /* '"' */ {0x14,0x7F,0x14,0x7F,0x14}, /* '#' */
    {0x24,0x2A,0x7F,0x2A,0x12}, /* '$' */ {0x23,0x13,0x08,0x64,0x62}, /* '%' */
    {0x36,0x49,0x55,0x22,0x50}, /* '&' */ {0x00,0x05,0x03,0x00,0x00}, /* ''' */
    {0x00,0x1C,0x22,0x41,0x00}, /* '(' */ {0x00,0x41,0x22,0x1C,0x00}, /* ')' */
    {0x14,0x08,0x3E,0x08,0x14}, /* '*' */ {0x08,0x08,0x3E,0x08,0x08}, /* '+' */
    {0x00,0x50,0x30,0x00,0x00}, /* ',' */ {0x08,0x08,0x08,0x08,0x08}, /* '-' */
    {0x00,0x60,0x60,0x00,0x00}, /* '.' */ {0x20,0x10,0x08,0x04,0x02}, /* '/' */
    {0x3E,0x51,0x49,0x45,0x3E}, /* '0' */ {0x00,0x42,0x7F,0x40,0x00}, /* '1' */
    {0x42,0x61,0x51,0x49,0x46}, /* '2' */ {0x21,0x41,0x45,0x4B,0x31}, /* '3' */
    {0x18,0x14,0x12,0x7F,0x10}, /* '4' */ {0x27,0x45,0x45,0x45,0x39}, /* '5' */
    {0x3C,0x4A,0x49,0x49,0x30}, /* '6' */ {0x01,0x71,0x09,0x05,0x03}, /* '7' */
    {0x36,0x49,0x49,0x49,0x36}, /* '8' */ {0x06,0x49,0x49,0x29,0x1E}, /* '9' */
    {0x00,0x36,0x36,0x00,0x00}, /* ':' */ {0x00,0x56,0x36,0x00,0x00}, /* ';' */
    {0x08,0x14,0x22,0x41,0x00}, /* '<' */ {0x14,0x14,0x14,0x14,0x14}, /* '=' */
    {0x00,0x41,0x22,0x14,0x08}, /* '>' */ {0x02,0x01,0x51,0x09,0x06}, /* '?' */
    {0x32,0x49,0x79,0x41,0x3E}, /* '@' */ {0x7C,0x12,0x11,0x12,0x7C}, /* 'A' */
    {0x7F,0x49,0x49,0x49,0x36}, /* 'B' */ {0x3E,0x41,0x41,0x41,0x22}, /* 'C' */
    {0x7F,0x41,0x41,0x22,0x1C}, /* 'D' */ {0x7F,0x49,0x49,0x49,0x41}, /* 'E' */
    {0x7F,0x09,0x09,0x09,0x01}, /* 'F' */ {0x3E,0x41,0x49,0x49,0x7A}, /* 'G' */
    {0x7F,0x08,0x08,0x08,0x7F}, /* 'H' */ {0x00,0x41,0x7F,0x41,0x00}, /* 'I' */
    {0x20,0x40,0x41,0x3F,0x01}, /* 'J' */ {0x7F,0x08,0x14,0x22,0x41}, /* 'K' */
    {0x7F,0x40,0x40,0x40,0x40}, /* 'L' */ {0x7F,0x02,0x0C,0x02,0x7F}, /* 'M' */
    {0x7F,0x04,0x08,0x10,0x7F}, /* 'N' */ {0x3E,0x41,0x41,0x41,0x3E}, /* 'O' */
    {0x7F,0x09,0x09,0x09,0x06}, /* 'P' */ {0x3E,0x41,0x51,0x21,0x5E}, /* 'Q' */
    {0x7F,0x09,0x19,0x29,0x46}, /* 'R' */ {0x46,0x49,0x49,0x49,0x31}, /* 'S' */
    {0x01,0x01,0x7F,0x01,0x01}, /* 'T' */ {0x3F,0x40,0x40,0x40,0x3F}, /* 'U' */
    {0x1F,0x20,0x40,0x20,0x1F}, /* 'V' */ {0x3F,0x40,0x38,0x40,0x3F}, /* 'W' */
    {0x63,0x14,0x08,0x14,0x63}, /* 'X' */ {0x07,0x08,0x70,0x08,0x07}, /* 'Y' */
    {0x61,0x51,0x49,0x45,0x43}, /* 'Z' */ {0x00,0x7F,0x41,0x41,0x00}, /* '[' */
    {0x02,0x04,0x08,0x10,0x20}, /* '\' */ {0x00,0x41,0x41,0x7F,0x00}, /* ']' */
    {0x04,0x02,0x01,0x02,0x04}, /* '^' */ {0x40,0x40,0x40,0x40,0x40}, /* '_' */
    {0x00,0x01,0x02,0x04,0x00}, /* '`' */ {0x20,0x54,0x54,0x54,0x78}, /* 'a' */
    {0x7F,0x48,0x44,0x44,0x38}, /* 'b' */ {0x38,0x44,0x44,0x44,0x20}, /* 'c' */
    {0x38,0x44,0x44,0x48,0x7F}, /* 'd' */ {0x38,0x54,0x54,0x54,0x18}, /* 'e' */
    {0x08,0x7E,0x09,0x01,0x02}, /* 'f' */ {0x0C,0x52,0x52,0x52,0x3E}, /* 'g' */
    {0x7F,0x08,0x04,0x04,0x78}, /* 'h' */ {0x00,0x44,0x7D,0x40,0x00}, /* 'i' */
    {0x20,0x40,0x44,0x3D,0x00}, /* 'j' */ {0x7F,0x10,0x28,0x44,0x00}, /* 'k' */
    {0x00,0x41,0x7F,0x40,0x00}, /* 'l' */ {0x7C,0x04,0x18,0x04,0x78}, /* 'm' */
    {0x7C,0x08,0x04,0x04,0x78}, /* 'n' */ {0x38,0x44,0x44,0x44,0x38}, /* 'o' */
    {0x7C,0x14,0x14,0x14,0x08}, /* 'p' */ {0x08,0x14,0x14,0x18,0x7C}, /* 'q' */
    {0x7C,0x08,0x04,0x04,0x08}, /* 'r' */ {0x48,0x54,0x54,0x54,0x20}, /* 's' */
    {0x04,0x3F,0x44,0x40,0x20}, /* 't' */ {0x3C,0x40,0x40,0x20,0x7C}, /* 'u' */
    {0x1C,0x20,0x40,0x20,0x1C}, /* 'v' */ {0x3C,0x40,0x30,0x40,0x3C}, /* 'w' */
    {0x44,0x28,0x10,0x28,0x44}, /* 'x' */ {0x0C,0x50,0x50,0x50,0x3C}, /* 'y' */
    {0x44,0x64,0x54,0x4C,0x44}, /* 'z' */ {0x00,0x08,0x36,0x41,0x00}, /* '{' */
    {0x00,0x00,0x7F,0x00,0x00}, /* '|' */ {0x00,0x41,0x36,0x08,0x00}, /* '}' */
    {0x08,0x04,0x08,0x10,0x08}  /* '~' */
};

typedef struct {
    char title[128];
    char path[320];
    bool ok;
} cs_tile_t;

static void cs_blend_px(uint8_t *dst, uint32_t w, uint32_t h, int x, int y,
                        uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (x < 0 || y < 0 || (uint32_t)x >= w || (uint32_t)y >= h) return;
    size_t o = ((size_t)y * (size_t)w + (size_t)x) * 4u;
    if (a == 255u) {
        dst[o + 0] = r; dst[o + 1] = g; dst[o + 2] = b; dst[o + 3] = 255u;
    } else if (a > 0u) {
        uint32_t ia = 255u - (uint32_t)a;
        dst[o + 0] = (uint8_t)(((uint32_t)r * a + (uint32_t)dst[o + 0] * ia + 127u) / 255u);
        dst[o + 1] = (uint8_t)(((uint32_t)g * a + (uint32_t)dst[o + 1] * ia + 127u) / 255u);
        dst[o + 2] = (uint8_t)(((uint32_t)b * a + (uint32_t)dst[o + 2] * ia + 127u) / 255u);
        dst[o + 3] = 255u;
    }
}

void ig_cs_fill_rect(uint8_t *dst, uint32_t w, uint32_t h,
                     int rx, int ry, int rw, int rh,
                     uint8_t r, uint8_t g, uint8_t b) {
    if (rw <= 0 || rh <= 0) return;
    int x0 = rx < 0 ? 0 : rx;
    int y0 = ry < 0 ? 0 : ry;
    int x1 = rx + rw > (int)w ? (int)w : rx + rw;
    int y1 = ry + rh > (int)h ? (int)h : ry + rh;
    for (int y = y0; y < y1; y++) {
        uint8_t *row = dst + ((size_t)y * (size_t)w + (size_t)x0) * 4u;
        for (int x = x0; x < x1; x++) {
            row[0] = r; row[1] = g; row[2] = b; row[3] = 255u;
            row += 4;
        }
    }
}

void ig_cs_draw_dot(uint8_t *dst, uint32_t w, uint32_t h,
                    int cx, int cy, int rad,
                    uint8_t r, uint8_t g, uint8_t b) {
    float fr = (float)rad;
    for (int dy = -rad - 1; dy <= rad + 1; dy++) {
        for (int dx = -rad - 1; dx <= rad + 1; dx++) {
            float d2 = (float)(dx * dx + dy * dy);
            float dist = 0.0f;
            if (d2 > 0.0f) {
                /* Fast Newton sqrt (avoids -lm dependency edge cases) */
                float g0 = fr > 1.0f ? fr : 1.0f;
                for (int it = 0; it < 5; it++) g0 = 0.5f * (g0 + d2 / g0);
                dist = g0;
            }
            float cov = fr + 0.5f - dist;
            if (cov <= 0.0f) continue;
            if (cov > 1.0f) cov = 1.0f;
            cs_blend_px(dst, w, h, cx + dx, cy + dy, r, g, b, (uint8_t)(cov * 255.0f + 0.5f));
        }
    }
}

void ig_cs_draw_text(uint8_t *dst, uint32_t w, uint32_t h,
                     int x, int y, int scale, int max_px,
                     const char *text, uint8_t r, uint8_t g, uint8_t b) {
    if (!text) return;
    int adv = 6 * scale;
    int max_chars = (max_px > 0) ? (max_px / adv) : 256;
    if (max_chars < 1) return;
    int len = (int)strlen(text);
    bool trunc = (len > max_chars && max_chars >= 3);
    int draw_n = trunc ? (max_chars - 2) : (len < max_chars ? len : max_chars);

    int cx = x;
    for (int i = 0; i < draw_n + (trunc ? 2 : 0); i++) {
        unsigned char ch = (i < draw_n) ? (unsigned char)text[i] : (unsigned char)'.';
        if (ch < 0x20u || ch > 0x7Eu) ch = '?';
        const uint8_t *glyph = k_font5x7[ch - 0x20u];
        for (int col = 0; col < 5; col++) {
            uint8_t bits = glyph[col];
            for (int row = 0; row < 7; row++) {
                if (bits & (1u << row)) {
                    ig_cs_fill_rect(dst, w, h, cx + col * scale, y + row * scale,
                                    scale, scale, r, g, b);
                }
            }
        }
        cx += adv;
    }
}

/* Exact 2D area-box downscaler (equals 2x2 box filter at 2:1, zero aliasing at any ratio). */
void ig_cs_blit_downscale(uint8_t *dst, uint32_t dw, uint32_t dh,
                          int dx0, int dy0, uint32_t tw, uint32_t th,
                          const uint8_t *src, uint32_t sw, uint32_t sh) {
    if (!src || sw == 0u || sh == 0u || tw == 0u || th == 0u) return;
    double sx = (double)sw / (double)tw;
    double sy = (double)sh / (double)th;
    for (uint32_t ty = 0u; ty < th; ty++) {
        int py = dy0 + (int)ty;
        if (py < 0 || (uint32_t)py >= dh) continue;
        double y0 = (double)ty * sy;
        double y1 = (double)(ty + 1u) * sy;
        uint32_t iy0 = (uint32_t)y0;
        uint32_t iy1 = (uint32_t)y1;
        if (iy1 >= sh) iy1 = sh - 1u;
        for (uint32_t tx = 0u; tx < tw; tx++) {
            int px = dx0 + (int)tx;
            if (px < 0 || (uint32_t)px >= dw) continue;
            double x0 = (double)tx * sx;
            double x1 = (double)(tx + 1u) * sx;
            uint32_t ix0 = (uint32_t)x0;
            uint32_t ix1 = (uint32_t)x1;
            if (ix1 >= sw) ix1 = sw - 1u;

            double acc_r = 0.0, acc_g = 0.0, acc_b = 0.0, acc_w = 0.0;
            for (uint32_t iy = iy0; iy <= iy1; iy++) {
                double wy0 = (double)iy < y0 ? y0 : (double)iy;
                double wy1 = (double)(iy + 1u) > y1 ? y1 : (double)(iy + 1u);
                double wy  = wy1 - wy0;
                if (wy <= 0.0) continue;
                const uint8_t *srow = src + (size_t)iy * (size_t)sw * 4u;
                for (uint32_t ix = ix0; ix <= ix1; ix++) {
                    double wx0 = (double)ix < x0 ? x0 : (double)ix;
                    double wx1 = (double)(ix + 1u) > x1 ? x1 : (double)(ix + 1u);
                    double ww  = (wx1 - wx0) * wy;
                    if (ww <= 0.0) continue;
                    const uint8_t *sp = srow + (size_t)ix * 4u;
                    acc_r += (double)sp[0] * ww;
                    acc_g += (double)sp[1] * ww;
                    acc_b += (double)sp[2] * ww;
                    acc_w += ww;
                }
            }
            size_t o = ((size_t)py * (size_t)dw + (size_t)px) * 4u;
            if (acc_w > 0.0) {
                dst[o + 0] = (uint8_t)(acc_r / acc_w + 0.5);
                dst[o + 1] = (uint8_t)(acc_g / acc_w + 0.5);
                dst[o + 2] = (uint8_t)(acc_b / acc_w + 0.5);
            }
            dst[o + 3] = 255u;
        }
    }
}

static void ensure_parent_dir(const char *path) {
    if (!path || !path[0]) return;
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", path);
    char *sl = strrchr(tmp, '/');
    if (!sl || sl == tmp) return;
    *sl = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            (void)mkdir(tmp, 0755);
            *p = '/';
        }
    }
    (void)mkdir(tmp, 0755);
}

static bool compose_contact_sheet(const char *out_path, const cs_tile_t *tiles, int ntiles,
                                  const char *banner, bool overall_ok) {
    if (!out_path || !out_path[0] || !tiles || ntiles <= 0) return false;

    audit_img_t *imgs = (audit_img_t *)calloc((size_t)ntiles, sizeof(audit_img_t));
    int *valid_idx = (int *)calloc((size_t)ntiles, sizeof(int));
    if (!imgs || !valid_idx) { free(imgs); free(valid_idx); return false; }

    int nvalid = 0;
    uint32_t tile_w = 520u;
    uint32_t max_tile_h = 200u;
    for (int i = 0; i < ntiles; i++) {
        if (!tiles[i].path[0]) continue;
        if (ig_minipng_read_rgba(tiles[i].path, &imgs[nvalid].w, &imgs[nvalid].h, &imgs[nvalid].rgba) &&
            imgs[nvalid].w > 0u && imgs[nvalid].h > 0u && imgs[nvalid].rgba) {
            uint32_t tw = imgs[nvalid].w > 540u ? 520u : imgs[nvalid].w;
            if (nvalid == 0) tile_w = tw;
            uint32_t th = (uint32_t)(((uint64_t)imgs[nvalid].h * tile_w + imgs[nvalid].w / 2u) / imgs[nvalid].w);
            if (th > max_tile_h) max_tile_h = th;
            valid_idx[nvalid] = i;
            nvalid++;
        }
    }
    if (nvalid == 0) {
        free(imgs);
        free(valid_idx);
        return false;
    }

    int cols = (nvalid <= 1) ? 1 : (nvalid <= 4 ? 2 : 3);
    int rows = (nvalid + cols - 1) / cols;
    const uint32_t pad      = 16u;
    const uint32_t gap      = 14u;
    const uint32_t banner_h = 38u;
    const uint32_t hdr_h    = 28u;
    const uint32_t card_w   = tile_w + 2u;
    const uint32_t card_h   = hdr_h + max_tile_h + 3u;
    const uint32_t out_w    = pad * 2u + (uint32_t)cols * card_w + (uint32_t)(cols - 1) * gap;
    const uint32_t out_h    = banner_h + pad * 2u + (uint32_t)rows * card_h + (uint32_t)(rows - 1) * gap;

    uint8_t *canvas = (uint8_t *)malloc((size_t)out_w * (size_t)out_h * 4u);
    if (!canvas) {
        for (int i = 0; i < nvalid; i++) free(imgs[i].rgba);
        free(imgs);
        free(valid_idx);
        return false;
    }

    /* Deep slate canvas background (#0d1117) */
    ig_cs_fill_rect(canvas, out_w, out_h, 0, 0, (int)out_w, (int)out_h, 13, 17, 23);

    /* Top summary banner (#161b22 + 1px bottom hairline #30363d) */
    ig_cs_fill_rect(canvas, out_w, out_h, 0, 0, (int)out_w, (int)banner_h - 1, 22, 27, 34);
    ig_cs_fill_rect(canvas, out_w, out_h, 0, (int)banner_h - 1, (int)out_w, 1, 48, 54, 61);
    if (overall_ok) ig_cs_draw_dot(canvas, out_w, out_h, 22, (int)banner_h / 2, 6, 63, 185, 80);
    else            ig_cs_draw_dot(canvas, out_w, out_h, 22, (int)banner_h / 2, 6, 248, 81, 73);
    ig_cs_draw_text(canvas, out_w, out_h, 38, 12, 2, (int)out_w - 120,
                    banner ? banner : "IGNI CONTACT SHEET", 230, 237, 243);
    ig_cs_draw_text(canvas, out_w, out_h, (int)out_w - 64, 12, 2, 56,
                    overall_ok ? "PASS" : "FAIL",
                    overall_ok ? 63 : 248, overall_ok ? 185 : 81, overall_ok ? 80 : 73);

    for (int k = 0; k < nvalid; k++) {
        const cs_tile_t *t = &tiles[valid_idx[k]];
        int col = k % cols;
        int row = k / cols;
        int cx = (int)(pad + (uint32_t)col * (card_w + gap));
        int cy = (int)(banner_h + pad + (uint32_t)row * (card_h + gap));

        /* Subtle 1px outer card border (#30363d for PASS, #f85149 for FAIL) */
        if (t->ok) ig_cs_fill_rect(canvas, out_w, out_h, cx, cy, (int)card_w, (int)card_h, 48, 54, 61);
        else       ig_cs_fill_rect(canvas, out_w, out_h, cx, cy, (int)card_w, (int)card_h, 248, 81, 73);

        /* Inner tile dark background + header bar (#161b22) + 1px divider (#21262d) */
        ig_cs_fill_rect(canvas, out_w, out_h, cx + 1, cy + 1, (int)tile_w, (int)hdr_h, 22, 27, 34);
        ig_cs_fill_rect(canvas, out_w, out_h, cx + 1, cy + 1 + (int)hdr_h, (int)tile_w, 1, 33, 38, 45);
        ig_cs_fill_rect(canvas, out_w, out_h, cx + 1, cy + 2 + (int)hdr_h, (int)tile_w, (int)max_tile_h, 13, 17, 23);

        /* Header status dot (green PASS / red FAIL) + crisp 2x 5x7 bitmap label */
        if (t->ok) ig_cs_draw_dot(canvas, out_w, out_h, cx + 14, cy + 1 + (int)hdr_h / 2, 5, 63, 185, 80);
        else       ig_cs_draw_dot(canvas, out_w, out_h, cx + 14, cy + 1 + (int)hdr_h / 2, 5, 248, 81, 73);

        ig_cs_draw_text(canvas, out_w, out_h, cx + 26, cy + 8, 2, (int)tile_w - 86,
                        t->title, 230, 237, 243);
        ig_cs_draw_text(canvas, out_w, out_h, cx + (int)tile_w - 52, cy + 8, 2, 52,
                        t->ok ? "PASS" : "FAIL",
                        t->ok ? 63 : 248, t->ok ? 185 : 81, t->ok ? 80 : 73);

        /* Box-filtered screenshot */
        uint32_t sh_scaled = (uint32_t)(((uint64_t)imgs[k].h * tile_w + imgs[k].w / 2u) / imgs[k].w);
        if (sh_scaled > max_tile_h) sh_scaled = max_tile_h;
        ig_cs_blit_downscale(canvas, out_w, out_h, cx + 1, cy + 2 + (int)hdr_h,
                             tile_w, sh_scaled, imgs[k].rgba, imgs[k].w, imgs[k].h);
    }

    ensure_parent_dir(out_path);
    bool wrote = ig_minipng_write_rgba(out_path, canvas, out_w, out_h);

    free(canvas);
    for (int i = 0; i < nvalid; i++) free(imgs[i].rgba);
    free(imgs);
    free(valid_idx);
    return wrote;
}

/* ==================== Overlay Finalization, Sheet Builder & Report Emission ==================== */

typedef struct {
    bool   all_ok;
    int    total_issues;
    int    total_flicker;
    int    total_defects;
    int    total_controls;
    int    total_overlays;
    double max_rt_pct;
    int    max_rt_delta;
} audit_summary_t;

static int audit_finalize_overlays(const route_result_t *results, int nroutes,
                                   const char *work_sdir, overlay_capture_t *global_ovs) {
    int global_ov_count = 0;
    bool selected[MAX_ROUTES][MAX_ROUTE_OVERLAYS];
    memset(selected, 0, sizeof(selected));

    /* Deduplicate identical global/navbar overlay labels across routes so every tile is unique */
    for (int i = 0; i < nroutes && global_ov_count < MAX_GLOBAL_OVERLAYS; i++) {
        for (int j = 0; j < results[i].overlay_capture_count && global_ov_count < MAX_GLOBAL_OVERLAYS; j++) {
            const overlay_capture_t *ov = &results[i].overlays[j];
            if (!ov->path[0]) continue;
            bool seen_lbl = false;
            for (int g = 0; g < global_ov_count; g++) {
                if (strcmp(global_ovs[g].label, ov->label) == 0) { seen_lbl = true; break; }
            }
            if (!seen_lbl) {
                selected[i][j] = true;
                global_ovs[global_ov_count++] = *ov;
            }
        }
    }
    /* Clean up any unselected duplicate/excess temp overlay PNGs */
    for (int i = 0; i < nroutes; i++) {
        for (int j = 0; j < results[i].overlay_capture_count; j++) {
            if (!selected[i][j] && results[i].overlays[j].path[0]) {
                unlink(results[i].overlays[j].path);
            }
        }
    }
    /* Rename selected overlays to canonical <dir>/overlay_NN_<slug>.png */
    for (int g = 0; g < global_ov_count; g++) {
        char lslug[48];
        sanitize_slug(global_ovs[g].label, lslug, sizeof(lslug));
        char final_path[320];
        snprintf(final_path, sizeof(final_path), "%.200s/overlay_%02d_%.48s.png",
                 work_sdir, g + 1, lslug);
        if (rename(global_ovs[g].path, final_path) == 0) {
            snprintf(global_ovs[g].path, sizeof(global_ovs[g].path), "%s", final_path);
        }
    }
    return global_ov_count;
}

static bool audit_build_contact_sheet(const char *contact_sheet, const route_result_t *results,
                                      int nroutes, const overlay_capture_t *global_ovs,
                                      int global_ov_count, const audit_summary_t *sum) {
    cs_tile_t tiles[MAX_ROUTES * 2 + MAX_GLOBAL_OVERLAYS + 8];
    int ntiles = 0;
    const int max_tiles = (int)(sizeof(tiles) / sizeof(tiles[0]));
    bool include_light = (nroutes <= 2);

    for (int i = 0; i < nroutes && ntiles < max_tiles; i++) {
        if (results[i].dark_screenshot[0]) {
            cs_tile_t *t = &tiles[ntiles++];
            snprintf(t->title, sizeof(t->title), "DARK %.80s", results[i].route);
            snprintf(t->path, sizeof(t->path), "%.319s", results[i].dark_screenshot);
            t->ok = results[i].ok;
        }
        if (include_light && results[i].light_screenshot[0] && ntiles < max_tiles) {
            cs_tile_t *t = &tiles[ntiles++];
            snprintf(t->title, sizeof(t->title), "LIGHT %.80s", results[i].route);
            snprintf(t->path, sizeof(t->path), "%.319s", results[i].light_screenshot);
            t->ok = results[i].ok;
        }
    }
    for (int g = 0; g < global_ov_count && ntiles < max_tiles; g++) {
        cs_tile_t *t = &tiles[ntiles++];
        snprintf(t->title, sizeof(t->title), "OVL %02d: %.80s", g + 1, global_ovs[g].label);
        snprintf(t->path, sizeof(t->path), "%.319s", global_ovs[g].path);
        t->ok = global_ovs[g].ok;
    }
    int def_tiles = 0;
    for (int i = 0; i < nroutes && def_tiles < 6 && ntiles < max_tiles; i++) {
        for (int j = 0; j < results[i].defect_count && def_tiles < 6 && ntiles < max_tiles; j++) {
            if (!results[i].defects[j].screenshot[0]) continue;
            cs_tile_t *t = &tiles[ntiles++];
            snprintf(t->title, sizeof(t->title), "FAIL: %.48s (%.36s)",
                     results[i].defects[j].rule, results[i].route);
            snprintf(t->path, sizeof(t->path), "%.319s", results[i].defects[j].screenshot);
            t->ok = false;
            def_tiles++;
        }
    }
    char banner[160];
    snprintf(banner, sizeof(banner), "IGNI CONTACT SHEET | %d ROUTE%s | %d OVERLAY%s | %d DEFECT%s",
             nroutes, nroutes == 1 ? "" : "S",
             global_ov_count, global_ov_count == 1 ? "" : "S",
             sum->total_defects, sum->total_defects == 1 ? "" : "S");
    return compose_contact_sheet(contact_sheet, tiles, ntiles, banner, sum->all_ok);
}

static void audit_emit_json_report(const char *bin_path, const char *size_str,
                                   bool explore_mode, bool dynamic_gate,
                                   const route_result_t *results, int nroutes,
                                   const overlay_capture_t *global_ovs, int global_ov_count,
                                   const char *contact_sheet, bool contact_sheet_written,
                                   const audit_summary_t *sum) {
    printf("{\"ok\":%s,\"bin\":", sum->all_ok ? "true" : "false");
    json_str(bin_path);
    printf(",\"size\":"); json_str(size_str);
    printf(",\"explore\":%s,\"routes_checked\":%d,\"total_issues\":%d,"
           "\"max_roundtrip_pct\":%.4f,\"max_channel_delta\":%d,\"flicker_frames\":%d",
           explore_mode ? "true" : "false",
           nroutes, sum->total_issues, sum->max_rt_pct, sum->max_rt_delta, sum->total_flicker);
    if (explore_mode || dynamic_gate || sum->total_defects > 0) {
        printf(",\"controls_tested\":%d,\"overlays_tested\":%d,\"defect_count\":%d",
               sum->total_controls, sum->total_overlays, sum->total_defects);
    }
    if (contact_sheet_written) {
        printf(",\"contact_sheet\":");
        json_str(contact_sheet);
    }
    printf(",\"overlays_captured\":[");
    for (int g = 0; g < global_ov_count; g++) {
        if (g > 0) putchar(',');
        printf("{\"route\":"); json_str(global_ovs[g].route);
        printf(",\"label\":"); json_str(global_ovs[g].label);
        printf(",\"ok\":%s,\"path\":", global_ovs[g].ok ? "true" : "false");
        json_str(global_ovs[g].path);
        putchar('}');
    }
    printf("],\"routes\":[");
    for (int i = 0; i < nroutes; i++) {
        if (i > 0) putchar(',');
        printf("{\"route\":"); json_str(results[i].route);
        printf(",\"ok\":%s,\"audit_ok\":%s,\"issues\":%d,\"roundtrip_ok\":%s,"
               "\"roundtrip_pct\":%.4f,\"diff_pixels\":%llu,\"max_channel_delta\":%d,"
               "\"dark_light_pct\":%.2f,\"flicker_ok\":%s,\"flicker_frames\":%d",
               results[i].ok ? "true" : "false",
               results[i].audit_ok ? "true" : "false",
               results[i].issue_count,
               results[i].roundtrip_ok ? "true" : "false",
               results[i].roundtrip_pct,
               (unsigned long long)results[i].roundtrip_diff_pixels,
               results[i].roundtrip_max_delta,
               results[i].dark_light_pct,
               results[i].flicker_ok ? "true" : "false",
               results[i].flicker_frames);
        if (explore_mode) {
            printf(",\"tab_visited\":%d,\"controls_tested\":%d,\"overlays_tested\":%d,\"defect_count\":%d",
                   results[i].tab_visited, results[i].controls_tested,
                   results[i].overlays_tested, results[i].defect_count);
        }
        if (results[i].dyn_checked) {
            printf(",\"dynamic_gate\":{\"remounts\":%d,\"click_cancelled\":%s,\"tick_layout_passes\":%d,\"resize_ok\":%s}",
                   results[i].dyn_remounts,
                   results[i].dyn_click_cancelled ? "true" : "false",
                   results[i].dyn_tick_layout_passes,
                   results[i].dyn_resize_ok ? "true" : "false");
        }
        if (results[i].pixel_audit_fails > 0) {
            printf(",\"pixel_audit_fails\":%d", results[i].pixel_audit_fails);
        }
        if (results[i].error[0]) {
            printf(",\"error\":"); json_str(results[i].error);
        }
        putchar('}');
    }
    printf("]");
    if (explore_mode || sum->total_defects > 0) {
        printf(",\"defects\":[");
        bool first_d = true;
        for (int i = 0; i < nroutes; i++) {
            for (int j = 0; j < results[i].defect_count; j++) {
                const explore_defect_t *d = &results[i].defects[j];
                if (!first_d) putchar(',');
                first_d = false;
                printf("{\"route\":"); json_str(d->route);
                printf(",\"wcag_sc\":"); json_str(d->wcag_sc);
                printf(",\"rule\":"); json_str(d->rule);
                printf(",\"control\":"); json_str(d->control);
                printf(",\"path\":"); json_str(d->path);
                if (d->has_metrics) {
                    printf(",\"measured\":%.2f,\"required\":%.2f", d->measured, d->required);
                } else {
                    printf(",\"measured\":null,\"required\":null");
                }
                printf(",\"repro_steps\":[");
                for (int s = 0; s < d->repro_count; s++) {
                    if (s > 0) putchar(',');
                    json_str(d->repro_steps[s]);
                }
                printf("],\"message\":"); json_str(d->message);
                printf(",\"screenshot\":"); json_str(d->screenshot);
                putchar('}');
            }
        }
        printf("]");
    }
    printf("}\n");
}

static void audit_emit_text_report(bool explore_mode, const route_result_t *results, int nroutes,
                                   const char *contact_sheet, bool contact_sheet_written,
                                   int global_ov_count, const audit_summary_t *sum) {
    for (int i = 0; i < nroutes; i++) {
        if (explore_mode) {
            printf("  [%s] route=%-24s issues=%d roundtrip=%.4f%% (max_delta=%d) flicker=%d tab=%d ctrls=%d ovl=%d defects=%d%s%s\n",
                   results[i].ok ? "PASS" : "FAIL",
                   results[i].route, results[i].issue_count,
                   results[i].roundtrip_pct, results[i].roundtrip_max_delta,
                   results[i].flicker_frames,
                   results[i].tab_visited, results[i].controls_tested,
                   results[i].overlays_tested, results[i].defect_count,
                   results[i].error[0] ? " err=" : "",
                   results[i].error);
            for (int j = 0; j < results[i].defect_count; j++) {
                const explore_defect_t *d = &results[i].defects[j];
                printf("      * [WCAG %s | %s] %s (%s): %s%s%s\n",
                       d->wcag_sc, d->rule, d->control, d->path, d->message,
                       d->screenshot[0] ? " -> " : "", d->screenshot);
            }
        } else {
            printf("  [%s] route=%-18s issues=%d roundtrip=%.4f%% (max_delta=%d, D<->L=%.1f%%) flicker=%d%s%s\n",
                   results[i].ok ? "PASS" : "FAIL",
                   results[i].route, results[i].issue_count,
                   results[i].roundtrip_pct, results[i].roundtrip_max_delta,
                   results[i].dark_light_pct,
                   results[i].flicker_frames,
                   results[i].error[0] ? " err=" : "",
                   results[i].error);
        }
    }
    if (contact_sheet_written) {
        printf("  contact_sheet: %s (%d overlay%s captured)\n",
               contact_sheet, global_ov_count, global_ov_count == 1 ? "" : "s");
    }
    if (explore_mode) {
        printf("igni audit --explore: %s (%d route%s, controls=%d, overlays=%d, defects=%d, max_roundtrip=%.4f%%, max_delta=%d, flicker=%d)\n",
               sum->all_ok ? "PASS" : "FAIL", nroutes, nroutes == 1 ? "" : "s",
               sum->total_controls, sum->total_overlays, sum->total_defects,
               sum->max_rt_pct, sum->max_rt_delta, sum->total_flicker);
    } else {
        printf("igni audit: %s (%d route%s, issues=%d, max_roundtrip=%.4f%%, max_delta=%d, flicker=%d)\n",
               sum->all_ok ? "PASS" : "FAIL", nroutes, nroutes == 1 ? "" : "s",
               sum->total_issues, sum->max_rt_pct, sum->max_rt_delta, sum->total_flicker);
    }
}

#endif /* IGNI_AUDIT_SHEET_H */
