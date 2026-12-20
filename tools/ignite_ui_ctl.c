#define _GNU_SOURCE
#include <errno.h>
#include <png.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

/*
 * bin/ignite-ui-ctl — Playwright-Style Pure-C11 Live Driver, Pixel-Diff & Filmstrip CLI
 *
 * Live socket commands:
 *   ignite-ui-ctl --sock /tmp/app.sock ping|state|tree|audit|inspect|hover|click|
 *                 rclick|dblclick|click-label|drag|scroll|key|type|resize|theme|font|
 *                 screenshot|quit [args...]
 *
 * Offline image verification commands (zero Python):
 *   ignite-ui-ctl diff <a.png> <b.png> [--min-pct 0.1] [--max-pct 100.0] [--out diff.png]
 *   ignite-ui-ctl filmstrip <out.png> <frame1.png> <frame2.png> [...]
 */

typedef struct {
    uint32_t w, h;
    uint8_t *rgba;
} img_rgba_t;

static bool png_load(const char *path, img_rgba_t *out) {
    memset(out, 0, sizeof(*out));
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

    out->rgba = (uint8_t *)malloc((size_t)out->w * out->h * 4u);
    png_bytep *rows = (png_bytep *)malloc((size_t)out->h * sizeof(png_bytep));
    for (uint32_t y = 0; y < out->h; y++) rows[y] = out->rgba + (size_t)y * out->w * 4u;
    png_read_image(png, rows);
    free(rows);
    png_destroy_read_struct(&png, &info, NULL);
    fclose(fp);
    return true;
}

static bool png_save(const char *path, const img_rgba_t *im) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return false;
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png ? png_create_info_struct(png) : NULL;
    if (!png || !info || setjmp(png_jmpbuf(png))) {
        if (png) png_destroy_write_struct(&png, &info);
        fclose(fp);
        return false;
    }
    png_init_io(png, fp);
    png_set_IHDR(png, info, im->w, im->h, 8, PNG_COLOR_TYPE_RGBA,
                 PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_write_info(png, info);
    for (uint32_t y = 0; y < im->h; y++) {
        png_write_row(png, im->rgba + (size_t)y * im->w * 4u);
    }
    png_write_end(png, NULL);
    png_destroy_write_struct(&png, &info);
    fclose(fp);
    return true;
}

static int cmd_diff(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: ignite-ui-ctl diff <a.png> <b.png> [--min-pct F] [--max-pct F] [--out diff.png]\n");
        return 2;
    }
    const char *pa = argv[0];
    const char *pb = argv[1];
    double min_pct = -1.0, max_pct = 101.0;
    const char *out_path = NULL;
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--min-pct") == 0 && i + 1 < argc) min_pct = atof(argv[++i]);
        else if (strcmp(argv[i], "--max-pct") == 0 && i + 1 < argc) max_pct = atof(argv[++i]);
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_path = argv[++i];
    }

    img_rgba_t a, b;
    if (!png_load(pa, &a) || !png_load(pb, &b)) {
        fprintf(stderr, "{\"ok\":false,\"error\":\"failed to load pngs\"}\n");
        free(a.rgba); free(b.rgba);
        return 2;
    }
    if (a.w != b.w || a.h != b.h) {
        fprintf(stderr, "{\"ok\":false,\"error\":\"dimension mismatch\",\"a\":[%u,%u],\"b\":[%u,%u]}\n",
                a.w, a.h, b.w, b.h);
        free(a.rgba); free(b.rgba);
        return 1;
    }

    uint64_t total = (uint64_t)a.w * a.h;
    uint64_t diff_px = 0;
    uint32_t min_x = a.w, min_y = a.h, max_x = 0, max_y = 0;
    img_rgba_t diff_img = { a.w, a.h, NULL };
    if (out_path) diff_img.rgba = (uint8_t *)malloc((size_t)total * 4u);

    for (uint32_t y = 0; y < a.h; y++) {
        for (uint32_t x = 0; x < a.w; x++) {
            size_t o = ((size_t)y * a.w + x) * 4u;
            int dr = abs((int)a.rgba[o + 0] - (int)b.rgba[o + 0]);
            int dg = abs((int)a.rgba[o + 1] - (int)b.rgba[o + 1]);
            int db = abs((int)a.rgba[o + 2] - (int)b.rgba[o + 2]);
            int da = abs((int)a.rgba[o + 3] - (int)b.rgba[o + 3]);
            bool ch = (dr > 3 || dg > 3 || db > 3 || da > 3);
            if (ch) {
                diff_px++;
                if (x < min_x) min_x = x;
                if (y < min_y) min_y = y;
                if (x > max_x) max_x = x;
                if (y > max_y) max_y = y;
            }
            if (diff_img.rgba) {
                if (ch) {
                    diff_img.rgba[o + 0] = 255;
                    diff_img.rgba[o + 1] = 48;
                    diff_img.rgba[o + 2] = 96;
                    diff_img.rgba[o + 3] = 255;
                } else {
                    diff_img.rgba[o + 0] = (uint8_t)(b.rgba[o + 0] / 3);
                    diff_img.rgba[o + 1] = (uint8_t)(b.rgba[o + 1] / 3);
                    diff_img.rgba[o + 2] = (uint8_t)(b.rgba[o + 2] / 3);
                    diff_img.rgba[o + 3] = 255;
                }
            }
        }
    }
    if (out_path && diff_img.rgba) png_save(out_path, &diff_img);
    free(diff_img.rgba);
    free(a.rgba);
    free(b.rgba);

    double pct = total > 0 ? ((double)diff_px * 100.0 / (double)total) : 0.0;
    bool pass = (pct >= min_pct) && (pct <= max_pct);
    printf("{\"ok\":%s,\"changed_pixels\":%llu,\"total_pixels\":%llu,\"diff_pct\":%.4f,\"bbox\":[%u,%u,%u,%u]}\n",
           pass ? "true" : "false",
           (unsigned long long)diff_px, (unsigned long long)total, pct,
           diff_px ? min_x : 0u, diff_px ? min_y : 0u,
           diff_px ? (max_x - min_x + 1u) : 0u, diff_px ? (max_y - min_y + 1u) : 0u);
    return pass ? 0 : 1;
}

static int cmd_filmstrip(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: ignite-ui-ctl filmstrip <out.png> <f1.png> [f2.png ...]\n");
        return 2;
    }
    const char *out_path = argv[0];
    int n = argc - 1;
    img_rgba_t *imgs = (img_rgba_t *)calloc((size_t)n, sizeof(img_rgba_t));
    uint32_t total_w = 0, max_h = 0, gap = 6u;
    for (int i = 0; i < n; i++) {
        if (!png_load(argv[i + 1], &imgs[i])) {
            fprintf(stderr, "Failed to load %s\n", argv[i + 1]);
            for (int j = 0; j < i; j++) free(imgs[j].rgba);
            free(imgs);
            return 1;
        }
        total_w += imgs[i].w + (i > 0 ? gap : 0u);
        if (imgs[i].h > max_h) max_h = imgs[i].h;
    }
    img_rgba_t strip = { total_w, max_h, (uint8_t *)calloc((size_t)total_w * max_h * 4u, 1u) };
    for (size_t i = 0; i < (size_t)total_w * max_h; i++) {
        strip.rgba[i * 4 + 0] = 28;
        strip.rgba[i * 4 + 1] = 32;
        strip.rgba[i * 4 + 2] = 42;
        strip.rgba[i * 4 + 3] = 255;
    }
    uint32_t x_off = 0;
    for (int i = 0; i < n; i++) {
        for (uint32_t y = 0; y < imgs[i].h; y++) {
            memcpy(strip.rgba + ((size_t)y * total_w + x_off) * 4u,
                   imgs[i].rgba + (size_t)y * imgs[i].w * 4u,
                   (size_t)imgs[i].w * 4u);
        }
        x_off += imgs[i].w + gap;
        free(imgs[i].rgba);
    }
    free(imgs);
    bool ok = png_save(out_path, &strip);
    free(strip.rgba);
    printf("{\"ok\":%s,\"frames\":%d,\"width\":%u,\"height\":%u,\"path\":\"%s\"}\n",
           ok ? "true" : "false", n, total_w, max_h, out_path);
    return ok ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr,
            "Usage:\n"
            "  ignite-ui-ctl --sock <path> <cmd> [args...]\n"
            "  ignite-ui-ctl diff <a.png> <b.png> [--min-pct F] [--max-pct F] [--out diff.png]\n"
            "  ignite-ui-ctl filmstrip <out.png> <f1.png> [f2.png ...]\n");
        return 2;
    }
    if (strcmp(argv[1], "diff") == 0) return cmd_diff(argc - 2, argv + 2);
    if (strcmp(argv[1], "filmstrip") == 0) return cmd_filmstrip(argc - 2, argv + 2);

    const char *sock = getenv("IGNITE_UI_CTL_SOCK");
    int argi = 1;
    if (strcmp(argv[argi], "--sock") == 0 && argi + 1 < argc) {
        sock = argv[argi + 1];
        argi += 2;
    }
    if (!sock || !sock[0] || argi >= argc) {
        fprintf(stderr, "Missing --sock <path> or command\n");
        return 2;
    }

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return 1;
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", sock);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        fprintf(stderr, "{\"ok\":false,\"error\":\"connect failed\",\"sock\":\"%s\"}\n", sock);
        close(fd);
        return 1;
    }

    char line[1024];
    size_t pos = 0;
    for (int i = argi; i < argc; i++) {
        pos += (size_t)snprintf(line + pos, sizeof(line) - pos, "%s%s",
                                (i > argi) ? " " : "", argv[i]);
        if (pos + 2 >= sizeof(line)) break;
    }
    line[pos++] = '\n';
    if (write(fd, line, pos) != (ssize_t)pos) {
        close(fd);
        return 1;
    }

    char buf[4096];
    ssize_t n;
    bool saw_false = false;
    while ((n = read(fd, buf, sizeof(buf) - 1)) > 0) {
        buf[n] = '\0';
        fputs(buf, stdout);
        if (strstr(buf, "\"ok\":false") != NULL) saw_false = true;
    }
    close(fd);
    return saw_false ? 1 : 0;
}
