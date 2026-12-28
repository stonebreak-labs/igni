#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "igni_cmds.h"
#include "igni_toon.h"
#include <ctype.h>
#include <errno.h>
#include <math.h>
#ifdef IG_MINIPNG
#include "ig_minipng.h"
#else
#include <png.h>
#endif
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/*
 * igni ctl — Playwright-Grade Pure-C11 Live Driver, Runner, Assertions & Pixel-Diff CLI
 *
 * Zero Python, zero /bin/sh — direct POSIX fork/execvp + PR_SET_PDEATHSIG(SIGKILL) + libpng.
 */

typedef struct {
    uint32_t w, h;
    uint8_t *rgba;
} img_rgba_t;

static uint32_t g_tmp_seq = 0u;

static void sleep_ms_ctl(int ms) { ig_tool_sleep_ms(ms); }
static void ctl_print_connect_error(const char *sock);

static int64_t now_ms_ctl(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);
}

static bool is_uint_str_ctl(const char *s, size_t len) {
    if (!s || len == 0u) return false;
    for (size_t i = 0u; i < len; i++) {
        if (!isdigit((unsigned char)s[i])) return false;
    }
    return true;
}

static void json_print_escaped(const char *s) { ig_tool_json_str(s); }

static void json_fprint_escaped(FILE *fp, const char *s) {
    fputc('"', fp);
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            unsigned char c = *p;
            if      (c == '"')  fputs("\\\"", fp);
            else if (c == '\\') fputs("\\\\", fp);
            else if (c == '\n') fputs("\\n", fp);
            else if (c == '\r') fputs("\\r", fp);
            else if (c == '\t') fputs("\\t", fp);
            else if (c < 0x20u) fprintf(fp, "\\u%04x", (unsigned)c);
            else                fputc((int)c, fp);
        }
    }
    fputc('"', fp);
}

/* ==================== PNG Load / Save / Diff / Filmstrip ==================== */

static bool png_load(const char *path, img_rgba_t *out) {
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

    out->rgba = (uint8_t *)malloc((size_t)out->w * out->h * 4u);
    png_bytep *rows = (png_bytep *)malloc((size_t)out->h * sizeof(png_bytep));
    if (!out->rgba || !rows) {
        free(rows);
        free(out->rgba);
        out->rgba = NULL;
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return false;
    }
    for (uint32_t y = 0; y < out->h; y++) rows[y] = out->rgba + (size_t)y * out->w * 4u;
    png_read_image(png, rows);
    free(rows);
    png_destroy_read_struct(&png, &info, NULL);
    fclose(fp);
    return true;
#endif
}

static bool png_save(const char *path, const img_rgba_t *im) {
#ifdef IG_MINIPNG
    return ig_minipng_write_rgba(path, im->rgba, im->w, im->h);
#else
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
#endif
}

static bool png_compute_diff(const char *pa, const char *pb, double *out_pct,
                             uint64_t *out_diff_pixels, int *out_max_delta) {
    img_rgba_t a, b;
    if (!png_load(pa, &a) || !png_load(pb, &b)) {
        free(a.rgba); free(b.rgba);
        return false;
    }
    if (a.w != b.w || a.h != b.h || a.w == 0u || a.h == 0u) {
        free(a.rgba); free(b.rgba);
        return false;
    }
    uint64_t total = (uint64_t)a.w * a.h;
    uint64_t diff_px = 0u;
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
        if (m != 0) diff_px++;
    }
    free(a.rgba);
    free(b.rgba);
    if (out_pct)         *out_pct         = ((double)diff_px * 100.0) / (double)total;
    if (out_diff_pixels) *out_diff_pixels = diff_px;
    if (out_max_delta)   *out_max_delta   = max_delta;
    return true;
}

static int cmd_diff(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: igni ctl diff <a.png> <b.png> [--min-pct F] [--max-pct F] [--tol N] [--out diff.png]\n");
        return 2;
    }
    const char *pa = argv[0];
    const char *pb = argv[1];
    double min_pct = -1.0, max_pct = 101.0;
    int tol = 0; /* exact 0-LSB default: never silently mask 1..3 LSB drift */
    const char *out_path = NULL;
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--min-pct") == 0 && i + 1 < argc) min_pct = ig_tool_strtod(argv[++i], NULL);
        else if (strcmp(argv[i], "--max-pct") == 0 && i + 1 < argc) max_pct = ig_tool_strtod(argv[++i], NULL);
        else if (strcmp(argv[i], "--tol") == 0 && i + 1 < argc) { tol = atoi(argv[++i]); if (tol < 0) tol = 0; }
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
    int max_delta = 0;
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
            int m = dr;
            if (dg > m) m = dg;
            if (db > m) m = db;
            if (da > m) m = da;
            if (m > max_delta) max_delta = m;
            bool ch = (m > tol);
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
    printf("{\"ok\":%s,\"changed_pixels\":%llu,\"diff_pixels\":%llu,\"max_channel_delta\":%d,\"total_pixels\":%llu,\"diff_pct\":%.4f,\"bbox\":[%u,%u,%u,%u]}\n",
           pass ? "true" : "false",
           (unsigned long long)diff_px, (unsigned long long)diff_px, max_delta,
           (unsigned long long)total, pct,
           diff_px ? min_x : 0u, diff_px ? min_y : 0u,
           diff_px ? (max_x - min_x + 1u) : 0u, diff_px ? (max_y - min_y + 1u) : 0u);
    return pass ? 0 : 1;
}

static int cmd_filmstrip(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: igni ctl filmstrip <out.png> <f1.png> [f2.png ...]\n");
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

/* ==================== Socket & Lightweight JSON Extractors ==================== */

static bool sock_send_line(const char *sock, const char *cmd_line, char **out_resp) {
    if (out_resp) *out_resp = NULL;
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return false;
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", sock);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(fd);
        return false;
    }

    size_t clen = strlen(cmd_line);
    char *wire = (char *)malloc(clen + 2u);
    if (!wire) { close(fd); return false; }
    memcpy(wire, cmd_line, clen);
    wire[clen] = '\n';
    wire[clen + 1u] = '\0';
    ssize_t wr = write(fd, wire, clen + 1u);
    free(wire);
    if (wr != (ssize_t)(clen + 1u)) {
        close(fd);
        return false;
    }

    size_t cap = 4096u, len = 0u;
    char *buf = (char *)malloc(cap);
    if (!buf) { close(fd); return false; }
    for (;;) {
        if (len + 4096u > cap) {
            cap *= 2u;
            char *nb = (char *)realloc(buf, cap);
            if (!nb) { free(buf); close(fd); return false; }
            buf = nb;
        }
        ssize_t n = read(fd, buf + len, 4096u);
        if (n <= 0) break;
        len += (size_t)n;
    }
    buf[len] = '\0';
    close(fd);
    if (out_resp) *out_resp = buf;
    else free(buf);
    return len > 0u;
}

static bool parse_json_string_at(const char *p, char *out, size_t cap, const char **out_end) {
    if (!p || *p != '"') return false;
    p++;
    size_t oi = 0u;
    while (*p && *p != '"') {
        char ch = *p++;
        if (ch == '\\' && *p) {
            char e = *p++;
            if (e == 'n') ch = '\n';
            else if (e == 'r') ch = '\r';
            else if (e == 't') ch = '\t';
            else ch = e;
        }
        if (oi + 1u < cap) out[oi++] = ch;
    }
    if (*p != '"') return false;
    out[oi] = '\0';
    if (out_end) *out_end = p + 1;
    return true;
}

static bool ctl_extract_json_str(const char *json, const char *key, char *out, size_t cap) {
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\":\"", key);
    const char *p = strstr(json, pat);
    if (!p) return false;
    p += strlen(pat) - 1u;
    return parse_json_string_at(p, out, cap, NULL);
}

static bool extract_json_u64(const char *json, const char *key, uint64_t *out) {
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\":", key);
    const char *p = strstr(json, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p && isspace((unsigned char)*p)) p++;
    if (!isdigit((unsigned char)*p)) return false;
    *out = strtoull(p, NULL, 10);
    return true;
}

static bool extract_json_f64(const char *json, const char *key, double *out) {
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\":", key);
    const char *p = strstr(json, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p && isspace((unsigned char)*p)) p++;
    char *ep = NULL;
    double v = ig_tool_strtod(p, &ep);
    if (ep == p) return false;
    *out = v;
    return true;
}

static bool extract_json_bool(const char *json, const char *key, bool *out) {
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\":", key);
    const char *p = strstr(json, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p && isspace((unsigned char)*p)) p++;
    if (strncmp(p, "true", 4) == 0)  { *out = true; return true; }
    if (strncmp(p, "false", 5) == 0) { *out = false; return true; }
    return false;
}

static bool str_contains_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nlen = strlen(needle);
    for (const char *h = hay; *h; h++) {
        size_t i = 0u;
        while (i < nlen && h[i]) {
            if (tolower((unsigned char)h[i]) != tolower((unsigned char)needle[i])) break;
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

static bool next_token_cli(const char **pp, char *out, size_t cap) {
    const char *p = *pp;
    while (*p && isspace((unsigned char)*p)) p++;
    if (!*p) { *pp = p; out[0] = '\0'; return false; }
    size_t oi = 0u;
    if (*p == '"' || *p == '\'') {
        char q = *p++;
        while (*p && *p != q) {
            if (*p == '\\' && p[1] && (p[1] == q || p[1] == '\\')) p++;
            if (oi + 1u < cap) out[oi++] = *p;
            p++;
        }
        if (*p == q) p++;
    } else {
        while (*p && !isspace((unsigned char)*p)) {
            if (oi + 1u < cap) out[oi++] = *p;
            p++;
        }
    }
    out[oi] = '\0';
    *pp = p;
    return true;
}

static void unquote_trim(const char *src, char *out, size_t cap) {
    out[0] = '\0';
    if (!src) return;
    while (*src && isspace((unsigned char)*src)) src++;
    size_t len = strlen(src);
    while (len > 0u && isspace((unsigned char)src[len - 1u])) len--;
    if (len >= 2u && ((src[0] == '"' && src[len - 1u] == '"') ||
                      (src[0] == '\'' && src[len - 1u] == '\''))) {
        src++;
        len -= 2u;
    }
    if (len >= cap) len = cap - 1u;
    memcpy(out, src, len);
    out[len] = '\0';
}

/* ==================== High-Level Playwright-Style Assertions ==================== */

static int run_check_flicker(const char *sock, int frames) {
    if (frames < 2) frames = 2;
    if (frames > 60) frames = 60;
    char base_hash[64] = "";
    int flicker = 0;
    for (int i = 0; i < frames; i++) {
        char *resp = NULL;
        if (!sock_send_line(sock, "frame-hash", &resp)) {
            printf("{\"ok\":false,\"error\":\"frame-hash failed\",\"frame\":%d}\n", i);
            free(resp);
            return 1;
        }
        char h[64] = "";
        bool got = ctl_extract_json_str(resp, "hash", h, sizeof(h));
        free(resp);
        if (!got) {
            printf("{\"ok\":false,\"error\":\"missing hash in response\",\"frame\":%d}\n", i);
            return 1;
        }
        if (i == 0) snprintf(base_hash, sizeof(base_hash), "%s", h);
        else if (strcmp(base_hash, h) != 0) flicker++;
    }
    bool ok = (flicker == 0);
    printf("{\"ok\":%s,\"frames\":%d,\"flicker_frames\":%d,\"hash\":\"%s\"}\n",
           ok ? "true" : "false", frames, flicker, base_hash);
    return ok ? 0 : 1;
}

static int run_roundtrip_theme(const char *sock) {
    char p_d1[128], p_lt[128], p_d2[128];
    uint32_t seq = ++g_tmp_seq;
    snprintf(p_d1, sizeof(p_d1), "/tmp/ig_ctl_rt_%d_%u_d1.png", (int)getpid(), seq);
    snprintf(p_lt, sizeof(p_lt), "/tmp/ig_ctl_rt_%d_%u_lt.png", (int)getpid(), seq);
    snprintf(p_d2, sizeof(p_d2), "/tmp/ig_ctl_rt_%d_%u_d2.png", (int)getpid(), seq);

    char cmd[256];
    char *resp = NULL;
    bool ok = true;

    ok = ok && sock_send_line(sock, "theme dark", &resp) && strstr(resp, "\"ok\":true");
    free(resp); resp = NULL;
    snprintf(cmd, sizeof(cmd), "screenshot %s", p_d1);
    ok = ok && sock_send_line(sock, cmd, &resp) && strstr(resp, "\"ok\":true");
    free(resp); resp = NULL;

    ok = ok && sock_send_line(sock, "theme light", &resp) && strstr(resp, "\"ok\":true");
    free(resp); resp = NULL;
    snprintf(cmd, sizeof(cmd), "screenshot %s", p_lt);
    ok = ok && sock_send_line(sock, cmd, &resp) && strstr(resp, "\"ok\":true");
    free(resp); resp = NULL;

    ok = ok && sock_send_line(sock, "theme dark", &resp) && strstr(resp, "\"ok\":true");
    free(resp); resp = NULL;
    snprintf(cmd, sizeof(cmd), "screenshot %s", p_d2);
    ok = ok && sock_send_line(sock, cmd, &resp) && strstr(resp, "\"ok\":true");
    free(resp); resp = NULL;

    double rt_pct = 100.0, dl_pct = 0.0;
    uint64_t rt_diff_px = 0u;
    int rt_max_delta = 0;
    if (ok &&
        png_compute_diff(p_d1, p_d2, &rt_pct, &rt_diff_px, &rt_max_delta) &&
        png_compute_diff(p_d1, p_lt, &dl_pct, NULL, NULL)) {
        ok = (rt_diff_px == 0u && rt_max_delta == 0) && (dl_pct >= 5.0);
    } else {
        ok = false;
    }

    unlink(p_d1);
    unlink(p_lt);
    unlink(p_d2);

    printf("{\"ok\":%s,\"roundtrip_pct\":%.4f,\"diff_pixels\":%llu,\"max_channel_delta\":%d,\"dark_light_pct\":%.4f}\n",
           ok ? "true" : "false", rt_pct, (unsigned long long)rt_diff_px, rt_max_delta, dl_pct);
    return ok ? 0 : 1;
}

static int run_assert_audit(const char *sock) {
    char *resp = NULL;
    if (!sock_send_line(sock, "audit", &resp)) {
        printf("{\"ok\":false,\"error\":\"audit socket call failed\"}\n");
        free(resp);
        return 1;
    }
    bool ok = (strstr(resp, "\"ok\":true") != NULL || strstr(resp, "\"ok\": true") != NULL);
    fputs(resp, stdout);
    free(resp);
    return ok ? 0 : 1;
}

static int run_assert_zero_layout(const char *sock, const char *subcmd) {
    char *r1 = NULL, *rcmd = NULL, *r2 = NULL;
    uint64_t before = 0u, after = 0u;
    if (!sock_send_line(sock, "state", &r1) || !extract_json_u64(r1, "layout_passes", &before)) {
        printf("{\"ok\":false,\"error\":\"failed to read initial state\"}\n");
        free(r1);
        return 1;
    }
    free(r1);

    bool cmd_ok = sock_send_line(sock, subcmd, &rcmd) && strstr(rcmd, "\"ok\":false") == NULL;
    free(rcmd);

    if (!sock_send_line(sock, "state", &r2) || !extract_json_u64(r2, "layout_passes", &after)) {
        printf("{\"ok\":false,\"error\":\"failed to read final state\"}\n");
        free(r2);
        return 1;
    }
    free(r2);

    uint64_t delta = (after >= before) ? (after - before) : 0u;
    bool ok = cmd_ok && (delta == 0u);
    printf("{\"ok\":%s,\"cmd\":", ok ? "true" : "false");
    json_print_escaped(subcmd);
    printf(",\"before\":%llu,\"after\":%llu,\"delta\":%llu}\n",
           (unsigned long long)before, (unsigned long long)after, (unsigned long long)delta);
    return ok ? 0 : 1;
}

static void strip_exact_flag_cli(const char *args, char *clean_out, size_t clean_cap, bool *out_exact) {
    *out_exact = false;
    clean_out[0] = '\0';
    if (!args) return;
    while (*args && isspace((unsigned char)*args)) args++;
    if (strncmp(args, "--exact", 7) == 0 && (args[7] == '\0' || isspace((unsigned char)args[7]))) {
        *out_exact = true;
        args += 7;
        while (*args && isspace((unsigned char)*args)) args++;
    }
    size_t len = strlen(args);
    while (len > 0u && isspace((unsigned char)args[len - 1u])) len--;
    if (!*out_exact && len >= 8u &&
        isspace((unsigned char)args[len - 8u]) &&
        memcmp(args + len - 7u, "--exact", 7u) == 0) {
        *out_exact = true;
        len -= 8u;
        while (len > 0u && isspace((unsigned char)args[len - 1u])) len--;
    }
    if (len >= clean_cap) len = clean_cap - 1u;
    memcpy(clean_out, args, len);
    clean_out[len] = '\0';
}

/* Scan "locators":[{...}, ...] to check if `needle` is present and in_viewport */
static int ctl_query_visible_locator(const char *sock, const char *needle, bool exact,
                                     bool *out_found, uint64_t *out_id) {
    *out_found = false;
    *out_id = 0u;
    char *resp = NULL;
    if (!sock_send_line(sock, "locators", &resp)) {
        free(resp);
        return -1;
    }

    const char *arr = strstr(resp, "\"locators\":[");
    if (arr) {
        const char *p = arr + strlen("\"locators\":[");
        while (*p && *p != ']') {
            while (*p && *p != '{' && *p != ']') p++;
            if (*p != '{') break;
            const char *obj_start = p;
            int depth = 0;
            bool in_str = false;
            while (*p) {
                if (in_str) {
                    if (*p == '\\' && p[1]) p += 2;
                    else if (*p == '"') { in_str = false; p++; }
                    else p++;
                } else {
                    if (*p == '"') { in_str = true; p++; }
                    else if (*p == '{') { depth++; p++; }
                    else if (*p == '}') {
                        depth--;
                        p++;
                        if (depth == 0) break;
                    } else p++;
                }
            }
            size_t olen = (size_t)(p - obj_start);
            char *obj = (char *)malloc(olen + 1u);
            if (obj) {
                memcpy(obj, obj_start, olen);
                obj[olen] = '\0';
                char lbl[256] = "", txt[256] = "";
                bool in_vp = false;
                uint64_t id = 0u;
                (void)ctl_extract_json_str(obj, "label", lbl, sizeof(lbl));
                (void)ctl_extract_json_str(obj, "text", txt, sizeof(txt));
                (void)extract_json_bool(obj, "in_viewport", &in_vp);
                (void)extract_json_u64(obj, "id", &id);
                bool matched = exact
                             ? ((lbl[0] && strcmp(lbl, needle) == 0) || (txt[0] && strcmp(txt, needle) == 0))
                             : (str_contains_ci(lbl, needle) || str_contains_ci(txt, needle));
                if (in_vp && matched) {
                    *out_found = true;
                    *out_id    = id;
                    free(obj);
                    break;
                }
                free(obj);
            }
        }
    }
    free(resp);
    return 0;
}

static int run_assert_visibility(const char *sock, const char *raw_label, bool want_visible) {
    char clean[512], needle[256];
    bool exact = false;
    strip_exact_flag_cli(raw_label, clean, sizeof(clean), &exact);
    unquote_trim(clean, needle, sizeof(needle));
    if (!needle[0]) {
        printf("{\"ok\":false,\"error\":\"missing label\"}\n");
        return 1;
    }
    bool found_in_vp = false;
    uint64_t matched_id = 0u;
    if (ctl_query_visible_locator(sock, needle, exact, &found_in_vp, &matched_id) != 0) {
        printf("{\"ok\":false,\"error\":\"locators query failed\"}\n");
        return 1;
    }

    bool ok = want_visible ? found_in_vp : !found_in_vp;
    printf("{\"ok\":%s,\"assert\":\"%s\",\"label\":",
           ok ? "true" : "false", want_visible ? "visible" : "not-visible");
    json_print_escaped(needle);
    printf(",\"matched_id\":%llu,\"in_viewport\":%s}\n",
           (unsigned long long)matched_id, found_in_vp ? "true" : "false");
    return ok ? 0 : 1;
}

static int run_wait_visibility(const char *sock, const char *raw_args, bool want_visible) {
    const char *cmd_name = want_visible ? "wait-visible" : "wait-hidden";
    char clean[512], needle[256] = "";
    bool exact = false;
    int timeout_ms = 10000;

    strip_exact_flag_cli(raw_args, clean, sizeof(clean), &exact);
    const char *p = clean;
    while (*p && isspace((unsigned char)*p)) p++;

    if (*p == '"' || *p == '\'') {
        if (!next_token_cli(&p, needle, sizeof(needle))) needle[0] = '\0';
        char tok[64];
        while (next_token_cli(&p, tok, sizeof(tok))) {
            if (strcmp(tok, "--exact") == 0) {
                exact = true;
            } else if (is_uint_str_ctl(tok, strlen(tok))) {
                long v = strtol(tok, NULL, 10);
                if (v < 0L) v = 0L;
                if (v > 180000L) v = 180000L;
                timeout_ms = (int)v;
            }
        }
    } else if (*p) {
        const char *end = p + strlen(p);
        while (end > p && isspace((unsigned char)end[-1])) end--;
        const char *sp = end;
        while (sp > p && !isspace((unsigned char)sp[-1])) sp--;
        if (sp > p && is_uint_str_ctl(sp, (size_t)(end - sp))) {
            char num[32];
            size_t nlen = (size_t)(end - sp);
            if (nlen >= sizeof(num)) nlen = sizeof(num) - 1u;
            memcpy(num, sp, nlen);
            num[nlen] = '\0';
            long v = strtol(num, NULL, 10);
            if (v < 0L) v = 0L;
            if (v > 180000L) v = 180000L;
            timeout_ms = (int)v;
            end = sp;
            while (end > p && isspace((unsigned char)end[-1])) end--;
        }
        char rem[512];
        size_t rlen = (size_t)(end - p);
        if (rlen >= sizeof(rem)) rlen = sizeof(rem) - 1u;
        memcpy(rem, p, rlen);
        rem[rlen] = '\0';
        bool extra_exact = false;
        char clean2[512];
        strip_exact_flag_cli(rem, clean2, sizeof(clean2), &extra_exact);
        if (extra_exact) exact = true;
        unquote_trim(clean2, needle, sizeof(needle));
    }

    if (!needle[0]) {
        printf("{\"ok\":false,\"cmd\":\"%s\",\"error\":\"missing label\",\"waited_ms\":0}\n", cmd_name);
        return 1;
    }

    int64_t t0 = now_ms_ctl();
    for (;;) {
        bool found_in_vp = false;
        uint64_t matched_id = 0u;
        int qrc = ctl_query_visible_locator(sock, needle, exact, &found_in_vp, &matched_id);
        int64_t waited = now_ms_ctl() - t0;
        if (waited < 0) waited = 0;
        if (qrc != 0) {
            printf("{\"ok\":false,\"cmd\":\"%s\",\"error\":\"locators query failed\",\"waited_ms\":%lld}\n",
                   cmd_name, (long long)waited);
            return 1;
        }
        bool matched = want_visible ? found_in_vp : !found_in_vp;
        if (matched) {
            printf("{\"ok\":true,\"cmd\":\"%s\",\"label\":", cmd_name);
            json_print_escaped(needle);
            if (want_visible) {
                printf(",\"waited_ms\":%lld,\"node\":%llu}\n",
                       (long long)waited, (unsigned long long)matched_id);
            } else {
                printf(",\"waited_ms\":%lld}\n", (long long)waited);
            }
            return 0;
        }
        if (waited >= (int64_t)timeout_ms) {
            char err_msg[320];
            snprintf(err_msg, sizeof(err_msg), "timeout waiting for %s '%s'",
                     want_visible ? "visible" : "hidden", needle);
            printf("{\"ok\":false,\"cmd\":\"%s\",\"error\":", cmd_name);
            json_print_escaped(err_msg);
            printf(",\"waited_ms\":%lld}\n", (long long)waited);
            return 1;
        }
        int64_t rem = (int64_t)timeout_ms - waited;
        int step_ms = (rem < 50) ? (int)rem : 50;
        if (step_ms < 1) step_ms = 1;
        sleep_ms_ctl(step_ms);
        /* Pump headless/live timers & ig_async_drain cleanly between locator polls */
        char wcmd[32];
        snprintf(wcmd, sizeof(wcmd), "wait %d", step_ms);
        char *wresp = NULL;
        (void)sock_send_line(sock, wcmd, &wresp);
        free(wresp);
    }
}

static int run_assert_cursor(const char *sock, const char *args) {
    char clean[512];
    bool exact = false;
    strip_exact_flag_cli(args, clean, sizeof(clean), &exact);
    const char *p = clean;
    char label[256] = "", expected[64] = "";
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p == '"' || *p == '\'') {
        if (!next_token_cli(&p, label, sizeof(label)) ||
            !next_token_cli(&p, expected, sizeof(expected))) {
            printf("{\"ok\":false,\"error\":\"Usage: assert-cursor [--exact] <label> <expected>\"}\n");
            return 1;
        }
    } else {
        /* Last whitespace token is expected cursor name, everything before is label */
        const char *end = p + strlen(p);
        while (end > p && isspace((unsigned char)end[-1])) end--;
        const char *sp = end;
        while (sp > p && !isspace((unsigned char)sp[-1])) sp--;
        if (sp == p || sp == end) {
            printf("{\"ok\":false,\"error\":\"Usage: assert-cursor [--exact] <label> <expected>\"}\n");
            return 1;
        }
        size_t elen = (size_t)(end - sp);
        if (elen >= sizeof(expected)) elen = sizeof(expected) - 1u;
        memcpy(expected, sp, elen);
        expected[elen] = '\0';
        const char *lend = sp;
        while (lend > p && isspace((unsigned char)lend[-1])) lend--;
        size_t llen = (size_t)(lend - p);
        if (llen >= sizeof(label)) llen = sizeof(label) - 1u;
        memcpy(label, p, llen);
        label[llen] = '\0';
    }

    char cmd[360];
    snprintf(cmd, sizeof(cmd), exact ? "hover-label --exact \"%s\"" : "hover-label \"%s\"", label);
    char *resp = NULL;
    if (!sock_send_line(sock, cmd, &resp)) {
        printf("{\"ok\":false,\"error\":\"hover-label failed\"}\n");
        free(resp);
        return 1;
    }
    bool h_ok = false;
    (void)extract_json_bool(resp, "ok", &h_ok);
    char actual[64] = "";
    (void)ctl_extract_json_str(resp, "cursor", actual, sizeof(actual));
    free(resp);

    bool ok = h_ok && (strcmp(actual, expected) == 0);
    printf("{\"ok\":%s,\"assert\":\"cursor\",\"label\":", ok ? "true" : "false");
    json_print_escaped(label);
    printf(",\"expected\":"); json_print_escaped(expected);
    printf(",\"actual\":"); json_print_escaped(actual);
    printf("}\n");
    return ok ? 0 : 1;
}

static int run_assert_tooltip(const char *sock, bool want_visible, const char *raw_substr) {
    char substr[256] = "";
    if (raw_substr && raw_substr[0]) unquote_trim(raw_substr, substr, sizeof(substr));
    char *resp = NULL;
    if (!sock_send_line(sock, "tooltip", &resp)) {
        printf("{\"ok\":false,\"error\":\"tooltip query failed\"}\n");
        free(resp);
        return 1;
    }
    bool vis = false;
    char txt[512] = "";
    (void)extract_json_bool(resp, "visible", &vis);
    (void)ctl_extract_json_str(resp, "text", txt, sizeof(txt));
    free(resp);

    bool ok = (vis == want_visible);
    if (ok && want_visible && substr[0]) {
        ok = (strstr(txt, substr) != NULL);
    }
    printf("{\"ok\":%s,\"assert\":\"%s\",\"visible\":%s,\"text\":",
           ok ? "true" : "false",
           want_visible ? "tooltip-visible" : "tooltip-hidden",
           vis ? "true" : "false");
    json_print_escaped(txt);
    if (substr[0]) {
        printf(",\"expected_substr\":");
        json_print_escaped(substr);
    }
    printf("}\n");
    return ok ? 0 : 1;
}

static int run_assert_pixel_changed(const char *args) {
    const char *p = args;
    char pa[512] = "", pb[512] = "", tok[64] = "";
    double min_pct = 0.05;
    if (!next_token_cli(&p, pa, sizeof(pa)) || !next_token_cli(&p, pb, sizeof(pb))) {
        printf("{\"ok\":false,\"error\":\"Usage: assert-pixel-changed <a.png> <b.png> [--min-pct F]\"}\n");
        return 1;
    }
    while (next_token_cli(&p, tok, sizeof(tok))) {
        if (strcmp(tok, "--min-pct") == 0 && next_token_cli(&p, tok, sizeof(tok))) {
            min_pct = ig_tool_strtod(tok, NULL);
        }
    }
    double pct = 0.0;
    uint64_t diff_px = 0u;
    int max_delta = 0;
    if (!png_compute_diff(pa, pb, &pct, &diff_px, &max_delta)) {
        printf("{\"ok\":false,\"assert\":\"pixel-changed\",\"error\":\"failed to load/compare pngs\"}\n");
        return 1;
    }
    bool ok = (pct >= min_pct);
    printf("{\"ok\":%s,\"assert\":\"pixel-changed\",\"diff_pct\":%.4f,\"diff_pixels\":%llu,\"max_channel_delta\":%d,\"min_pct\":%.4f}\n",
           ok ? "true" : "false", pct, (unsigned long long)diff_px, max_delta, min_pct);
    return ok ? 0 : 1;
}

static int run_diff_line(const char *args) {
    const char *p = args;
    char toks[16][512];
    char *argv_buf[16];
    int argc = 0;
    while (argc < 16 && next_token_cli(&p, toks[argc], sizeof(toks[argc]))) {
        argv_buf[argc] = toks[argc];
        argc++;
    }
    return cmd_diff(argc, argv_buf);
}

#include "igni_ctl_motion.h"

static int run_screenshot_full(const char *sock, const char *args) {
    const char *p = args;
    char out_path[512] = "", tok[256] = "", scroll_lbl[256] = "";
    bool keep_folds = false;
    int max_folds = 12;
    if (!next_token_cli(&p, out_path, sizeof(out_path))) {
        printf("{\"ok\":false,\"error\":\"Usage: screenshot-full <out.png> [--scroll-label L] [--keep-folds] [--max-folds N]\"}\n");
        return 1;
    }
    while (next_token_cli(&p, tok, sizeof(tok))) {
        if (strcmp(tok, "--keep-folds") == 0) keep_folds = true;
        else if (strcmp(tok, "--max-folds") == 0 && next_token_cli(&p, tok, sizeof(tok))) {
            max_folds = atoi(tok);
        } else if (strcmp(tok, "--scroll-label") == 0 && next_token_cli(&p, tok, sizeof(tok))) {
            snprintf(scroll_lbl, sizeof(scroll_lbl), "%s", tok);
        }
    }
    if (max_folds < 1) max_folds = 1;
    if (max_folds > 32) max_folds = 32;

    char prefix[256];
    snprintf(prefix, sizeof(prefix), "/tmp/ig_ctl_full_%d_%u", (int)getpid(), ++g_tmp_seq);
    char cmd[640];
    if (scroll_lbl[0]) {
        snprintf(cmd, sizeof(cmd), "screenshot-page %s %d --scroll-label \"%s\"", prefix, max_folds, scroll_lbl);
    } else {
        snprintf(cmd, sizeof(cmd), "screenshot-page %s %d", prefix, max_folds);
    }
    char *resp = NULL;
    if (!sock_send_line(sock, cmd, &resp)) {
        printf("{\"ok\":false,\"error\":\"screenshot-page socket failed\"}\n");
        free(resp);
        return 1;
    }

    bool pg_ok = false;
    (void)extract_json_bool(resp, "ok", &pg_ok);
    double dpi = 1.0;
    (void)extract_json_f64(resp, "dpi_scale", &dpi);
    if (dpi < 0.25) dpi = 1.0;
    double sb_gutter = 0.0;
    (void)extract_json_f64(resp, "sb_gutter_px", &sb_gutter);

    double sr_x = 0.0, sr_y = 0.0, sr_w = 0.0, sr_h = 0.0;
    const char *srp = strstr(resp, "\"scroll_rect\":[");
    if (srp) {
        const char *qp = srp + strlen("\"scroll_rect\":[");
        double vals[4] = { 0.0, 0.0, 0.0, 0.0 };
        bool ok4 = true;
        for (int k = 0; k < 4; k++) {
            while (*qp && (isspace((unsigned char)*qp) || (k > 0 && *qp == ','))) qp++;
            char *ep = NULL;
            vals[k] = ig_tool_strtod(qp, &ep);
            if (!ep || ep == qp) { ok4 = false; break; }
            qp = ep;
        }
        if (ok4) { sr_x = vals[0]; sr_y = vals[1]; sr_w = vals[2]; sr_h = vals[3]; }
    }

    char fold_paths[32][512];
    double fold_sy[32];
    int n_folds = 0;
    const char *fp = strstr(resp, "\"folds\":[");
    if (fp) {
        const char *q = fp + strlen("\"folds\":[");
        while (*q && *q != ']' && n_folds < 32) {
            const char *obj = strchr(q, '{');
            if (!obj) break;
            const char *end = strchr(obj, '}');
            if (!end) break;
            size_t len = (size_t)(end - obj + 1);
            char slice[768];
            if (len >= sizeof(slice)) len = sizeof(slice) - 1u;
            memcpy(slice, obj, len);
            slice[len] = '\0';
            fold_paths[n_folds][0] = '\0';
            fold_sy[n_folds] = 0.0;
            if (ctl_extract_json_str(slice, "path", fold_paths[n_folds], sizeof(fold_paths[n_folds]))) {
                (void)extract_json_f64(slice, "scroll_y", &fold_sy[n_folds]);
                n_folds++;
            }
            q = end + 1;
        }
    }
    free(resp);

    if (!pg_ok || n_folds == 0) {
        printf("{\"ok\":false,\"error\":\"screenshot-page produced 0 folds\"}\n");
        return 1;
    }

    img_rgba_t imgs[32];
    memset(imgs, 0, sizeof(imgs));
    bool load_ok = true;
    for (int i = 0; i < n_folds; i++) {
        if (!png_load(fold_paths[i], &imgs[i])) { load_ok = false; break; }
    }

    uint32_t out_w = 0u, out_h = 0u;
    bool saved = false;
    if (load_ok && imgs[0].w > 0u && imgs[0].h > 0u) {
        out_w = imgs[0].w;
        uint32_t vp_h = imgs[0].h;
        uint32_t left_px  = (sr_x > 0.5) ? (uint32_t)lround(sr_x * dpi) : 0u;
        uint32_t right_px = (sr_w > 1.0) ? (uint32_t)lround((sr_x + sr_w) * dpi) : out_w;
        uint32_t top_px   = (sr_y > 0.5) ? (uint32_t)lround(sr_y * dpi) : 0u;
        uint32_t bot_px   = (sr_h > 1.0) ? (uint32_t)lround((sr_y + sr_h) * dpi) : vp_h;
        if (left_px >= out_w) left_px = 0u;
        if (right_px > out_w || right_px <= left_px) right_px = out_w;
        if (top_px > vp_h) top_px = 0u;
        if (bot_px > vp_h || bot_px <= top_px) bot_px = vp_h;
        uint32_t scroll_band_h = bot_px - top_px;
        uint32_t footer_h = vp_h - bot_px;

        /* Mask scrollbar gutter strip on multi-fold stitches so scrollbar thumbs never repeat */
        uint32_t sb_px = (n_folds > 1 && sb_gutter > 0.5) ? (uint32_t)lround(sb_gutter * dpi) : 0u;
        uint32_t copy_r_px = (right_px > left_px + sb_px + 4u) ? (right_px - sb_px) : right_px;

        uint32_t deltas[32];
        memset(deltas, 0, sizeof(deltas));
        uint32_t total_h = bot_px;
        for (int i = 1; i < n_folds; i++) {
            double d_log = fold_sy[i] - fold_sy[i - 1];
            uint32_t d_px = (d_log > 0.0) ? (uint32_t)lround(d_log * dpi) : 0u;
            if (d_px > scroll_band_h) d_px = scroll_band_h;
            deltas[i] = d_px;
            total_h += d_px;
        }
        total_h += footer_h;

        img_rgba_t full = { out_w, total_h, (uint8_t *)calloc((size_t)out_w * total_h * 4u, 1u) };
        if (full.rgba) {
            uint32_t dst_y = 0u;
            /* Copy fold 0 header + fixed sidebar + first viewport band strictly ONCE */
            memcpy(full.rgba, imgs[0].rgba, (size_t)out_w * bot_px * 4u);
            /* Clean fold 0's right-edge scrollbar strip when stitching multiple folds */
            if (sb_px > 0u && copy_r_px > left_px && copy_r_px < right_px) {
                for (uint32_t y = top_px; y < bot_px; y++) {
                    const uint8_t *bg = full.rgba + ((size_t)y * out_w + (copy_r_px - 1u)) * 4u;
                    for (uint32_t x = copy_r_px; x < right_px; x++) {
                        memcpy(full.rgba + ((size_t)y * out_w + x) * 4u, bg, 4u);
                    }
                }
            }
            dst_y = bot_px;

            /* Sample clean background pixels for fixed sidebar / margin continuation below fold 0 */
            uint32_t ref_y = (bot_px > 6u) ? (bot_px - 6u) : 0u;
            uint32_t l_bg_x = (left_px > 8u) ? 4u : 0u;
            uint8_t left_bg[4]     = { 0, 0, 0, 255 };
            uint8_t left_border[4] = { 0, 0, 0, 255 };
            uint8_t right_bg[4]    = { 0, 0, 0, 255 };
            memcpy(left_bg, imgs[0].rgba + ((size_t)ref_y * out_w + l_bg_x) * 4u, 4u);
            if (left_px > 0u) {
                memcpy(left_border, imgs[0].rgba + ((size_t)ref_y * out_w + (left_px - 1u)) * 4u, 4u);
            }
            if (right_px < out_w) {
                uint32_t r_bg_x = (right_px + 4u < out_w) ? (right_px + 4u) : right_px;
                memcpy(right_bg, imgs[0].rgba + ((size_t)ref_y * out_w + r_bg_x) * 4u, 4u);
            }

            /* Append ONLY the scrolled region [left_px .. copy_r_px] from subsequent folds */
            for (int i = 1; i < n_folds; i++) {
                uint32_t d_px = deltas[i];
                if (d_px == 0u || imgs[i].w != out_w || imgs[i].h < bot_px) continue;
                uint32_t src_y0 = bot_px - d_px;
                for (uint32_t r = 0u; r < d_px; r++) {
                    uint8_t *drow = full.rgba + (size_t)(dst_y + r) * out_w * 4u;
                    const uint8_t *srow = imgs[i].rgba + (size_t)(src_y0 + r) * out_w * 4u;
                    /* Fill fixed sidebar zone cleanly with sidebar background + 1px divider hairline */
                    for (uint32_t x = 0u; x < left_px; x++) {
                        memcpy(drow + (size_t)x * 4u,
                               (x + 1u == left_px) ? left_border : left_bg, 4u);
                    }
                    /* Copy scrolled content strip excluding scrollbar gutter */
                    if (copy_r_px > left_px) {
                        memcpy(drow + (size_t)left_px * 4u,
                               srow + (size_t)left_px * 4u,
                               (size_t)(copy_r_px - left_px) * 4u);
                    }
                    /* Fill masked scrollbar gutter strip with adjacent content background */
                    if (copy_r_px > left_px && copy_r_px < right_px) {
                        const uint8_t *sbg = drow + (size_t)(copy_r_px - 1u) * 4u;
                        for (uint32_t x = copy_r_px; x < right_px; x++) {
                            memcpy(drow + (size_t)x * 4u, sbg, 4u);
                        }
                    }
                    /* Fill any fixed right-margin zone cleanly */
                    for (uint32_t x = right_px; x < out_w; x++) {
                        memcpy(drow + (size_t)x * 4u, right_bg, 4u);
                    }
                }
                dst_y += d_px;
            }
            /* Append any footer below scroll region from last fold */
            if (footer_h > 0u && imgs[n_folds - 1].w == out_w && imgs[n_folds - 1].h >= vp_h) {
                memcpy(full.rgba + (size_t)dst_y * out_w * 4u,
                       imgs[n_folds - 1].rgba + (size_t)bot_px * out_w * 4u,
                       (size_t)out_w * footer_h * 4u);
            }
            out_h = total_h;
            saved = png_save(out_path, &full);
            free(full.rgba);
        }
    }

    for (int i = 0; i < n_folds; i++) {
        free(imgs[i].rgba);
        if (!keep_folds) unlink(fold_paths[i]);
    }

    printf("{\"ok\":%s,\"path\":", saved ? "true" : "false");
    json_print_escaped(out_path);
    printf(",\"width\":%u,\"height\":%u,\"folds\":%d}\n", out_w, out_h, n_folds);
    return saved ? 0 : 1;
}

static int run_wait_text(const char *sock, const char *args) {
    char needle[256] = "";
    char to_tok[64] = "";
    const char *p = args;
    if (!next_token_cli(&p, needle, sizeof(needle)) || !needle[0]) {
        printf("{\"ok\":false,\"error\":\"wait-text requires substring\"}\n");
        return 1;
    }
    int timeout_ms = 30000;
    if (next_token_cli(&p, to_tok, sizeof(to_tok)) && to_tok[0]) {
        int v = atoi(to_tok);
        if (v > 0 && v <= 120000) timeout_ms = v;
    }
    int elapsed = 0;
    while (elapsed <= timeout_ms) {
        char *resp = NULL;
        if (sock_send_line(sock, "tree", &resp) && resp && str_contains_ci(resp, needle)) {
            free(resp);
            printf("{\"ok\":true,\"matched\":");
            json_print_escaped(needle);
            printf(",\"elapsed_ms\":%d}\n", elapsed);
            return 0;
        }
        free(resp);
        sleep_ms_ctl(150);
        elapsed += 150;
    }
    printf("{\"ok\":false,\"error\":\"wait-text timeout\",\"needle\":");
    json_print_escaped(needle);
    printf(",\"timeout_ms\":%d}\n", timeout_ms);
    return 1;
}

/* ==================== Structured Crash/Exit Telemetry & Command Dispatch ==================== */

typedef struct {
    bool have_status;
    char status[64];
    char reason[64];
    char detail[256];
    char logp[256];
    int  code;
    long pid;
} ctl_status_info_t;

static bool ctl_read_status_file(const char *sock, ctl_status_info_t *out) {
    memset(out, 0, sizeof(*out));
    if (!sock || !sock[0]) return false;
    char st_path[560];
    snprintf(st_path, sizeof(st_path), "%s.status", sock);
    FILE *sf = fopen(st_path, "rb");
    if (!sf) return false;
    out->have_status = true;
    char ln[384];
    while (fgets(ln, (int)sizeof(ln), sf)) {
        size_t ll = strlen(ln);
        while (ll > 0u && (ln[ll - 1u] == '\n' || ln[ll - 1u] == '\r')) ln[--ll] = '\0';
        if (strncmp(ln, "status=", 7) == 0)      snprintf(out->status, sizeof(out->status), "%.63s", ln + 7);
        else if (strncmp(ln, "reason=", 7) == 0) snprintf(out->reason, sizeof(out->reason), "%.63s", ln + 7);
        else if (strncmp(ln, "detail=", 7) == 0) snprintf(out->detail, sizeof(out->detail), "%.255s", ln + 7);
        else if (strncmp(ln, "log=", 4) == 0)    snprintf(out->logp, sizeof(out->logp), "%.255s", ln + 4);
        else if (strncmp(ln, "code=", 5) == 0)   out->code = atoi(ln + 5);
        else if (strncmp(ln, "pid=", 4) == 0)    out->pid = atol(ln + 4);
    }
    fclose(sf);
    return true;
}

static bool ctl_status_is_clean_user_close(const ctl_status_info_t *st) {
    return st && st->have_status &&
           strcmp(st->status, "exited") == 0 &&
           strcmp(st->reason, "user_close") == 0 &&
           st->code == 0;
}

static bool ctl_confirm_clean_quit(const char *sock) {
    ctl_status_info_t st;
    for (int attempt = 0; attempt < 16; attempt++) {
        if (ctl_read_status_file(sock, &st)) {
            if (ctl_status_is_clean_user_close(&st)) {
                printf("{\"ok\":true,\"status\":\"exited\",\"reason\":\"user_close\",\"code\":0}\n");
                return true;
            }
            if (st.status[0] && strcmp(st.status, "running") != 0) return false;
        }
        sleep_ms_ctl(10);
    }
    return false;
}

static bool ctl_args_are_quit_only(int argc, char **argv, int argi) {
    int i = argi;
    while (i < argc && (strcmp(argv[i], "--keep-going") == 0 ||
                        strcmp(argv[i], "-k") == 0 ||
                        strcmp(argv[i], "--audit-each") == 0)) {
        i++;
    }
    if (i >= argc) return false;
    if (strcmp(argv[i], "quit") == 0 && i + 1 == argc) return true;
    if (strcmp(argv[i], "--cmd") == 0 && i + 2 == argc) {
        const char *p = argv[i + 1];
        while (*p && (isspace((unsigned char)*p) || *p == ';')) p++;
        if (strncmp(p, "quit", 4) != 0) return false;
        p += 4;
        while (*p && (isspace((unsigned char)*p) || *p == ';')) p++;
        return *p == '\0';
    }
    return false;
}

static void ctl_print_connect_error(const char *sock) {
    ctl_status_info_t st;
    (void)ctl_read_status_file(sock, &st);
    fprintf(stderr, "{\"ok\":false,\"error\":\"%s\",\"sock\":",
            st.have_status ? "workbench exited/crashed" : "connect/send failed");
    json_fprint_escaped(stderr, sock ? sock : "");
    if (st.have_status) {
        fprintf(stderr, ",\"status\":"); json_fprint_escaped(stderr, st.status);
        fprintf(stderr, ",\"reason\":"); json_fprint_escaped(stderr, st.reason);
        fprintf(stderr, ",\"code\":%d,\"pid\":%ld,\"detail\":", st.code, st.pid);
        json_fprint_escaped(stderr, st.detail);
        if (st.logp[0]) { fprintf(stderr, ",\"log\":"); json_fprint_escaped(stderr, st.logp); }
    }
    fprintf(stderr, "}\n");
}

static bool ctl_step_mutates_ui(const char *line) {
    return strncmp(line, "click", 5) == 0 ||
           strncmp(line, "key", 3) == 0 ||
           strncmp(line, "type ", 5) == 0 ||
           strncmp(line, "route ", 6) == 0 ||
           strncmp(line, "theme ", 6) == 0 ||
           strncmp(line, "drag", 4) == 0 ||
           strncmp(line, "scroll", 6) == 0 ||
           strncmp(line, "size ", 5) == 0 ||
           strncmp(line, "resize ", 7) == 0;
}

static int exec_single_ctl_line(const char *sock, const char *line) {
    while (*line && isspace((unsigned char)*line)) line++;
    if (!*line || *line == '#') return 0;

    if (strcmp(line, "audit") == 0) {
        /* Non-fatal inspect-only audit: prints JSON report without aborting batch/run */
        char *resp = NULL;
        if (!sock_send_line(sock, "audit", &resp)) {
            ctl_print_connect_error(sock);
            free(resp);
            return 1;
        }
        fputs(resp, stdout);
        free(resp);
        return 0;
    }
    if (strcmp(line, "assert-audit") == 0) {
        return run_assert_audit(sock);
    }
    if (strcmp(line, "roundtrip-theme") == 0) {
        return run_roundtrip_theme(sock);
    }
    if (strcmp(line, "check-flicker") == 0) {
        return run_check_flicker(sock, 4);
    }
    if (strncmp(line, "check-flicker ", 14) == 0) {
        return run_check_flicker(sock, atoi(line + 14));
    }
    if (strncmp(line, "assert-zero-layout ", 19) == 0) {
        return run_assert_zero_layout(sock, line + 19);
    }
    if (strncmp(line, "assert-visible ", 15) == 0) {
        return run_assert_visibility(sock, line + 15, true);
    }
    if (strncmp(line, "assert-not-visible ", 19) == 0) {
        return run_assert_visibility(sock, line + 19, false);
    }
    if (strcmp(line, "wait-visible") == 0 || strcmp(line, "wait-for") == 0) {
        return run_wait_visibility(sock, "", true);
    }
    if (strncmp(line, "wait-visible ", 13) == 0) {
        return run_wait_visibility(sock, line + 13, true);
    }
    if (strncmp(line, "wait-for ", 9) == 0) {
        return run_wait_visibility(sock, line + 9, true);
    }
    if (strcmp(line, "wait-hidden") == 0 || strcmp(line, "wait-gone") == 0) {
        return run_wait_visibility(sock, "", false);
    }
    if (strncmp(line, "wait-hidden ", 12) == 0) {
        return run_wait_visibility(sock, line + 12, false);
    }
    if (strncmp(line, "wait-gone ", 10) == 0) {
        return run_wait_visibility(sock, line + 10, false);
    }
    if (strncmp(line, "wait-text ", 10) == 0) {
        return run_wait_text(sock, line + 10);
    }
    if (strncmp(line, "assert-cursor ", 14) == 0) {
        return run_assert_cursor(sock, line + 14);
    }
    if (strcmp(line, "assert-tooltip-hidden") == 0) {
        return run_assert_tooltip(sock, false, NULL);
    }
    if (strcmp(line, "assert-tooltip-visible") == 0) {
        return run_assert_tooltip(sock, true, NULL);
    }
    if (strncmp(line, "assert-tooltip-visible ", 23) == 0) {
        return run_assert_tooltip(sock, true, line + 23);
    }
    if (strncmp(line, "assert-pixel-changed ", 21) == 0) {
        return run_assert_pixel_changed(line + 21);
    }
    if (strncmp(line, "diff ", 5) == 0) {
        return run_diff_line(line + 5);
    }
    if (strncmp(line, "screenshot-full ", 16) == 0) {
        return run_screenshot_full(sock, line + 16);
    }
    if (strncmp(line, "capture-filmstrip ", 18) == 0) {
        return run_capture_filmstrip(sock, line + 18);
    }
    if (strncmp(line, "motion-strip ", 13) == 0) {
        return run_capture_filmstrip(sock, line + 13);
    }

    char *resp = NULL;
    if (!sock_send_line(sock, line, &resp)) {
        free(resp);
        if (strcmp(line, "quit") == 0 && ctl_confirm_clean_quit(sock)) {
            return 0;
        }
        ctl_print_connect_error(sock);
        return 1;
    }
    fputs(resp, stdout);
    /* Check only top-level {"ok":false...} so inspect commands like `diagnose`
     * with nested {"audit":{"ok":false}} never falsely abort --cmd/batch chains. */
    const char *p = resp;
    while (*p && isspace((unsigned char)*p)) p++;
    bool fail = (strncmp(p, "{\"ok\":false", 11u) == 0);
    free(resp);
    return fail ? 1 : 0;
}

static int run_batch_lines(const char *sock, const char *script_path, int *out_steps, int *out_failures) {
    FILE *fp = (strcmp(script_path, "-") == 0) ? stdin : fopen(script_path, "r");
    if (!fp) {
        fprintf(stderr, "{\"ok\":false,\"error\":\"unable to open batch file\",\"path\":\"%s\"}\n", script_path);
        return 2;
    }
    char line[2048];
    int steps = 0, failures = 0;
    while (fgets(line, (int)sizeof(line), fp)) {
        size_t len = strlen(line);
        while (len > 0u && (line[len - 1u] == '\n' || line[len - 1u] == '\r')) line[--len] = '\0';
        const char *p = line;
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p || *p == '#') continue;
        steps++;
        if (exec_single_ctl_line(sock, p) != 0) {
            failures++;
            break;
        }
    }
    if (fp != stdin) fclose(fp);
    if (out_steps) *out_steps += steps;
    if (out_failures) *out_failures += failures;
    return failures == 0 ? 0 : 1;
}

static int run_batch(const char *sock, const char *script_path) {
    int steps = 0, failures = 0;
    int rc = run_batch_lines(sock, script_path, &steps, &failures);
    if (rc == 2) return 2;
    printf("{\"ok\":%s,\"batch_steps\":%d,\"failures\":%d}\n",
           failures == 0 ? "true" : "false", steps, failures);
    return failures == 0 ? 0 : 1;
}

static int run_cmd_string_ex(const char *sock, const char *cmd_str, bool keep_going, bool audit_each,
                             int *out_steps, int *out_failures) {
    const char *p = cmd_str;
    while (*p) {
        while (*p && (isspace((unsigned char)*p) || *p == ';')) p++;
        if (!*p) break;
        char single[2048];
        size_t len = 0u;
        char quote = '\0';
        while (*p) {
            if (quote) {
                if (*p == '\\' && p[1]) {
                    if (len + 2u < sizeof(single)) { single[len++] = *p; single[len++] = p[1]; }
                    p += 2;
                    continue;
                }
                if (*p == quote) quote = '\0';
                if (len + 1u < sizeof(single)) single[len++] = *p;
                p++;
            } else {
                if (*p == '"' || *p == '\'') quote = *p;
                else if (*p == ';') { p++; break; }
                if (len + 1u < sizeof(single)) single[len++] = *p;
                p++;
            }
        }
        while (len > 0u && isspace((unsigned char)single[len - 1u])) len--;
        single[len] = '\0';
        if (single[0] && single[0] != '#') {
            (*out_steps)++;
            int rc = exec_single_ctl_line(sock, single);
            if (rc != 0) {
                (*out_failures)++;
                if (!keep_going) return 1;
            } else if (audit_each && ctl_step_mutates_ui(single)) {
                char *aresp = NULL;
                if (!sock_send_line(sock, "audit", &aresp)) {
                    ctl_print_connect_error(sock);
                    free(aresp);
                    (*out_failures)++;
                    if (!keep_going) return 1;
                } else {
                    if (strstr(aresp, "\"issue_count\":0") == NULL) {
                        fprintf(stderr, "{\"ok\":false,\"error\":\"audit-each failed after step\",\"step\":");
                        json_print_escaped(single);
                        fprintf(stderr, ",\"audit\":%s}\n", aresp);
                        (*out_failures)++;
                        free(aresp);
                        if (!keep_going) return 1;
                    } else {
                        free(aresp);
                    }
                }
            }
        }
    }
    return (*out_failures == 0) ? 0 : 1;
}

static int run_cmd_string(const char *sock, const char *cmd_str, int *out_steps, int *out_failures) {
    return run_cmd_string_ex(sock, cmd_str, false, false, out_steps, out_failures);
}

static int cmd_run(int argc, char **argv) {
    const char *bin = NULL;
    const char *subcmd = NULL;
    const char *size_str = NULL;
    const char *dpi_str = NULL;
    const char *route_str = NULL;
    const char *theme_str = NULL;
    const char *font_px = NULL;
    const char *cmds[32];
    int cmd_count = 0;
    const char *batch_path = NULL;
    const char *extra_args[64];
    int extra_count = 0;

    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--bin") == 0 && i + 1 < argc) bin = argv[++i];
        else if (strcmp(argv[i], "--subcmd") == 0 && i + 1 < argc) subcmd = argv[++i];
        else if (strcmp(argv[i], "--size") == 0 && i + 1 < argc) size_str = argv[++i];
        else if (strcmp(argv[i], "--dpi") == 0 && i + 1 < argc) dpi_str = argv[++i];
        else if (strcmp(argv[i], "--route") == 0 && i + 1 < argc) route_str = argv[++i];
        else if (strcmp(argv[i], "--theme") == 0 && i + 1 < argc) theme_str = argv[++i];
        else if ((strcmp(argv[i], "--font-px") == 0 || strcmp(argv[i], "--font-size") == 0) && i + 1 < argc) font_px = argv[++i];
        else if (strcmp(argv[i], "--cmd") == 0 && i + 1 < argc) {
            if (cmd_count < 32) cmds[cmd_count++] = argv[++i];
        } else if (strcmp(argv[i], "--batch") == 0 && i + 1 < argc) {
            batch_path = argv[++i];
        } else if (strcmp(argv[i], "--extra-arg") == 0 && i + 1 < argc) {
            if (extra_count < 64) extra_args[extra_count++] = argv[++i];
        } else if (strcmp(argv[i], "--") == 0) {
            for (int j = i + 1; j < argc && extra_count < 64; j++) extra_args[extra_count++] = argv[j];
            break;
        }
    }

    if (!bin || !bin[0]) {
        fprintf(stderr, "Usage: igni ctl run --bin ./bin/app [--subcmd <cmd>] [--size 1280x760] [--dpi 1.25] [--route '#/home'] "
                        "[--theme dark|light] [--font-px 16] [--cmd \"cmd1; cmd2\"] [--batch script.ctl|-]\n");
        return 2;
    }

    char sock[160];
    snprintf(sock, sizeof(sock), "/tmp/ig_ctl_run_%d_%u.sock", (int)getpid(), ++g_tmp_seq);
    unlink(sock);

    char *cargv[128];
    int ca = 0;
    int extra_start = 0;
    cargv[ca++] = (char *)bin;
    if (subcmd && subcmd[0]) {
        cargv[ca++] = (char *)subcmd;
    } else if (extra_count > 0 && extra_args[0][0] != '-') {
        cargv[ca++] = (char *)extra_args[0];
        extra_start = 1;
    }
    cargv[ca++] = "--headless";
    cargv[ca++] = "--ctl-sock";
    cargv[ca++] = sock;
    if (size_str && size_str[0])  { cargv[ca++] = "--size";      cargv[ca++] = (char *)size_str; }
    if (dpi_str && dpi_str[0])    { cargv[ca++] = "--dpi";       cargv[ca++] = (char *)dpi_str; }
    if (route_str && route_str[0]){ cargv[ca++] = "--route";     cargv[ca++] = (char *)route_str; }
    if (theme_str && theme_str[0]){ cargv[ca++] = "--theme";     cargv[ca++] = (char *)theme_str; }
    if (font_px && font_px[0])    { cargv[ca++] = "--font-size"; cargv[ca++] = (char *)font_px; }
    for (int i = extra_start; i < extra_count && ca < 126; i++) cargv[ca++] = (char *)extra_args[i];
    cargv[ca] = NULL;

    pid_t pid = fork();
    if (pid < 0) {
        fprintf(stderr, "{\"ok\":false,\"error\":\"fork failed\"}\n");
        return 1;
    }
    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGKILL);
        FILE *dn = fopen("/dev/null", "wb");
        if (dn) {
            (void)dup2(fileno(dn), STDOUT_FILENO);
            (void)dup2(fileno(dn), STDERR_FILENO);
            fclose(dn);
        }
        execvp(cargv[0], cargv);
        _exit(127);
    }

    bool ready = false;
    for (int i = 0; i < 800; i++) {
        int st = 0;
        if (waitpid(pid, &st, WNOHANG) == pid) break; /* child exited early */
        char *pr = NULL;
        if (sock_send_line(sock, "ping", &pr)) {
            bool ok = (strstr(pr, "\"ok\":true") != NULL);
            free(pr);
            if (ok) { ready = true; break; }
        } else {
            free(pr);
        }
        sleep_ms_ctl(10);
    }

    int steps = 0, failures = 0;
    if (!ready) {
        failures = 1;
        fprintf(stderr, "{\"ok\":false,\"error\":\"target failed to start ctl socket\",\"bin\":\"%s\"}\n", bin);
    } else {
        for (int i = 0; i < cmd_count && failures == 0; i++) {
            (void)run_cmd_string(sock, cmds[i], &steps, &failures);
        }
        if (failures == 0 && batch_path && batch_path[0]) {
            (void)run_batch_lines(sock, batch_path, &steps, &failures);
        }
        char *qr = NULL;
        (void)sock_send_line(sock, "quit", &qr);
        free(qr);
    }

    /* Cleanly reap child with guaranteed zero orphan/zombie processes */
    bool reaped = false;
    for (int i = 0; i < 100; i++) {
        int st = 0;
        if (waitpid(pid, &st, WNOHANG) == pid) { reaped = true; break; }
        sleep_ms_ctl(10);
    }
    if (!reaped) {
        kill(pid, SIGTERM);
        for (int i = 0; i < 50; i++) {
            int st = 0;
            if (waitpid(pid, &st, WNOHANG) == pid) { reaped = true; break; }
            sleep_ms_ctl(10);
        }
    }
    if (!reaped) {
        kill(pid, SIGKILL);
        (void)waitpid(pid, NULL, 0);
    }
    unlink(sock);

    printf("{\"ok\":%s,\"bin\":", failures == 0 ? "true" : "false");
    json_print_escaped(bin);
    printf(",\"steps\":%d,\"failures\":%d}\n", steps, failures);
    return failures == 0 ? 0 : 1;
}


static void ctl_print_help(void) { igni_print_blob_tmpl(15); }

static bool cmd_needs_arg_quoting(const char *cmd) {
    return strcmp(cmd, "drag-label") == 0 ||
           strcmp(cmd, "drag-between") == 0 ||
           strcmp(cmd, "scroll-label") == 0 ||
           strcmp(cmd, "screenshot-node") == 0 ||
           strcmp(cmd, "assert-cursor") == 0 ||
           strcmp(cmd, "assert-pixel-changed") == 0 ||
           strcmp(cmd, "wait-visible") == 0 ||
           strcmp(cmd, "wait-for") == 0 ||
           strcmp(cmd, "wait-hidden") == 0 ||
           strcmp(cmd, "wait-gone") == 0;
}

static int ctl_dispatch_inner(int argc, char **argv) {
    if (argc < 2) {
        ctl_print_help();
        return 2;
    }
    if (strcmp(argv[1], "diff") == 0)      return cmd_diff(argc - 2, argv + 2);
    if (strcmp(argv[1], "filmstrip") == 0) return cmd_filmstrip(argc - 2, argv + 2);
    if (strcmp(argv[1], "run") == 0)       return cmd_run(argc - 2, argv + 2);

    const char *sock = getenv("IGNI_CTL_SOCK");
    int argi = 1;
    if (strcmp(argv[argi], "--sock") == 0 && argi + 1 < argc) {
        sock = argv[argi + 1];
        argi += 2;
    }
    if ((!sock || !sock[0]) && access("/tmp/igni-workbench.sock", F_OK) == 0) {
        sock = "/tmp/igni-workbench.sock";
    }
    if (argi < argc && strcmp(argv[argi], "assert-pixel-changed") == 0) {
        char line[2048];
        size_t pos = 0u;
        for (int i = argi + 1; i < argc; i++) {
            pos += (size_t)snprintf(line + pos, sizeof(line) - pos, "%s%s",
                                    (i > argi + 1) ? " " : "", argv[i]);
            if (pos + 2u >= sizeof(line)) break;
        }
        return run_assert_pixel_changed(line);
    }

    if ((!sock || !sock[0]) && access("/tmp/igni-workbench.sock.status", F_OK) == 0 && argi < argc) {
        if (ctl_args_are_quit_only(argc, argv, argi) && ctl_confirm_clean_quit("/tmp/igni-workbench.sock")) {
            return 0;
        }
        ctl_print_connect_error("/tmp/igni-workbench.sock");
        return 1;
    }
    if (!sock || !sock[0] || argi >= argc) {
        fprintf(stderr, "Missing --sock <path> or command (run `igni ctl --help`)\n");
        return 2;
    }

    bool keep_going = false;
    bool audit_each = false;
    while (argi < argc && (strcmp(argv[argi], "--keep-going") == 0 ||
                           strcmp(argv[argi], "-k") == 0 ||
                           strcmp(argv[argi], "--audit-each") == 0)) {
        if (strcmp(argv[argi], "--audit-each") == 0) audit_each = true;
        else keep_going = true;
        argi++;
    }
    if (argi < argc && strcmp(argv[argi], "--cmd") == 0) {
        int steps = 0, failures = 0;
        for (int i = argi; i < argc && (keep_going || failures == 0); i++) {
            if (strcmp(argv[i], "--keep-going") == 0 || strcmp(argv[i], "-k") == 0) {
                keep_going = true;
            } else if (strcmp(argv[i], "--audit-each") == 0) {
                audit_each = true;
            } else if (strcmp(argv[i], "--cmd") == 0 && i + 1 < argc) {
                (void)run_cmd_string_ex(sock, argv[++i], keep_going, audit_each, &steps, &failures);
            }
        }
        if (steps == 0) {
            fprintf(stderr, "igni ctl --cmd: missing command string\n");
            return 2;
        }
        printf("{\"ok\":%s,\"steps\":%d,\"failures\":%d}\n",
               failures == 0 ? "true" : "false", steps, failures);
        return failures == 0 ? 0 : 1;
    }

    if (strcmp(argv[argi], "batch") == 0) {
        if (argi + 1 >= argc) {
            fprintf(stderr, "igni ctl batch: missing <file.ctl|->\n");
            return 2;
        }
        return run_batch(sock, argv[argi + 1]);
    }

    bool quote_ws = cmd_needs_arg_quoting(argv[argi]);
    char line[2048];
    size_t pos = 0u;
    for (int i = argi; i < argc; i++) {
        bool has_ws = (strchr(argv[i], ' ') != NULL || strchr(argv[i], '\t') != NULL);
        if (quote_ws && i > argi && has_ws) {
            pos += (size_t)snprintf(line + pos, sizeof(line) - pos, " \"%s\"", argv[i]);
        } else {
            pos += (size_t)snprintf(line + pos, sizeof(line) - pos, "%s%s",
                                    (i > argi) ? " " : "", argv[i]);
        }
        if (pos + 2u >= sizeof(line)) break;
    }
    return exec_single_ctl_line(sock, line);
}

int igni_cmd_ctl(int argc, char **argv) {
    if (argc < 2 || strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
        ctl_print_help();
        return (argc < 2) ? 2 : 0;
    }
    bool json_mode = false;
    char *av[256];
    int ac = 0;
    av[ac++] = argv[0];
    bool past_sep = false;
    for (int i = 1; i < argc && ac < 255; i++) {
        if (strcmp(argv[i], "--") == 0) {
            past_sep = true;
            av[ac++] = argv[i];
            continue;
        }
        if (!past_sep && strcmp(argv[i], "--json") == 0) {
            json_mode = true;
            continue;
        }
        av[ac++] = argv[i];
    }
    av[ac] = NULL;

    ig_toon_cap_t tcap;
    ig_toon_cap_begin(&tcap, !json_mode);
    int rc = ctl_dispatch_inner(ac, av);
    ig_toon_cap_end(&tcap);
    return rc;
}
