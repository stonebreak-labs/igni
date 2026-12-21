#define _GNU_SOURCE
#include <ctype.h>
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
 * bin/ignite-ui-ctl — Playwright-Style Pure-C11 Live Driver, Assertions, Trace & Pixel-Diff CLI
 *
 * Live socket commands:
 *   ignite-ui-ctl --sock /tmp/app.sock ping|state|tree|audit|inspect|trace|hover|click|
 *                 rclick|dblclick|click-label|drag|scroll|key|type|resize|theme|font|
 *                 screenshot|frame-hash|quit [args...]
 *
 * High-level assertions & batch scripting:
 *   ignite-ui-ctl --sock /tmp/app.sock assert-audit
 *   ignite-ui-ctl --sock /tmp/app.sock check-flicker [frames]
 *   ignite-ui-ctl --sock /tmp/app.sock roundtrip-theme
 *   ignite-ui-ctl --sock /tmp/app.sock assert-zero-layout <cmd...>
 *   ignite-ui-ctl --sock /tmp/app.sock batch <file.ctl|->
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

static bool png_compute_diff(const char *pa, const char *pb, double *out_pct) {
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
    for (uint64_t i = 0u; i < total; i++) {
        size_t o = (size_t)i * 4u;
        int dr = abs((int)a.rgba[o + 0] - (int)b.rgba[o + 0]);
        int dg = abs((int)a.rgba[o + 1] - (int)b.rgba[o + 1]);
        int db = abs((int)a.rgba[o + 2] - (int)b.rgba[o + 2]);
        int da = abs((int)a.rgba[o + 3] - (int)b.rgba[o + 3]);
        if (dr > 3 || dg > 3 || db > 3 || da > 3) diff_px++;
    }
    free(a.rgba);
    free(b.rgba);
    *out_pct = ((double)diff_px * 100.0) / (double)total;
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

/* ==================== Socket Helper & High-Level Commands ==================== */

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
        if (len + 2048u > cap) {
            cap *= 2u;
            char *nb = (char *)realloc(buf, cap);
            if (!nb) { free(buf); close(fd); return false; }
            buf = nb;
        }
        ssize_t n = read(fd, buf + len, 2048u);
        if (n <= 0) break;
        len += (size_t)n;
    }
    buf[len] = '\0';
    close(fd);
    if (out_resp) *out_resp = buf;
    else free(buf);
    return len > 0u;
}

static bool extract_json_str(const char *json, const char *key, char *out, size_t cap) {
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\":\"", key);
    const char *p = strstr(json, pat);
    if (!p) return false;
    p += strlen(pat);
    const char *e = strchr(p, '"');
    if (!e) return false;
    size_t len = (size_t)(e - p);
    if (len >= cap) len = cap - 1u;
    memcpy(out, p, len);
    out[len] = '\0';
    return true;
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
        bool got = extract_json_str(resp, "hash", h, sizeof(h));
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
    snprintf(p_d1, sizeof(p_d1), "/tmp/iui_ctl_rt_%d_d1.png", (int)getpid());
    snprintf(p_lt, sizeof(p_lt), "/tmp/iui_ctl_rt_%d_lt.png", (int)getpid());
    snprintf(p_d2, sizeof(p_d2), "/tmp/iui_ctl_rt_%d_d2.png", (int)getpid());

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
    if (ok && png_compute_diff(p_d1, p_d2, &rt_pct) && png_compute_diff(p_d1, p_lt, &dl_pct)) {
        ok = (rt_pct <= 0.0001) && (dl_pct >= 5.0);
    } else {
        ok = false;
    }

    unlink(p_d1);
    unlink(p_lt);
    unlink(p_d2);

    printf("{\"ok\":%s,\"roundtrip_pct\":%.4f,\"dark_light_pct\":%.4f}\n",
           ok ? "true" : "false", rt_pct, dl_pct);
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
    printf("{\"ok\":%s,\"cmd\":\"%s\",\"before\":%llu,\"after\":%llu,\"delta\":%llu}\n",
           ok ? "true" : "false", subcmd,
           (unsigned long long)before, (unsigned long long)after, (unsigned long long)delta);
    return ok ? 0 : 1;
}

static int exec_single_ctl_line(const char *sock, const char *line) {
    while (*line && isspace((unsigned char)*line)) line++;
    if (!*line || *line == '#') return 0;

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

    char *resp = NULL;
    if (!sock_send_line(sock, line, &resp)) {
        fprintf(stderr, "{\"ok\":false,\"error\":\"connect/send failed\",\"sock\":\"%s\"}\n", sock);
        free(resp);
        return 1;
    }
    fputs(resp, stdout);
    bool fail = (strstr(resp, "\"ok\":false") != NULL);
    free(resp);
    return fail ? 1 : 0;
}

static int run_batch(const char *sock, const char *script_path) {
    FILE *fp = (strcmp(script_path, "-") == 0) ? stdin : fopen(script_path, "r");
    if (!fp) {
        fprintf(stderr, "{\"ok\":false,\"error\":\"unable to open batch file\",\"path\":\"%s\"}\n", script_path);
        return 2;
    }
    char line[1024];
    int steps = 0;
    int failures = 0;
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
    printf("{\"ok\":%s,\"batch_steps\":%d,\"failures\":%d}\n",
           failures == 0 ? "true" : "false", steps, failures);
    return failures == 0 ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr,
            "Usage:\n"
            "  ignite-ui-ctl --sock <path> <cmd> [args...]\n"
            "  ignite-ui-ctl --sock <path> assert-audit | check-flicker [N] | roundtrip-theme\n"
            "  ignite-ui-ctl --sock <path> assert-zero-layout <cmd...> | batch <file.ctl|-> | trace [on|off|clear]\n"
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

    if (strcmp(argv[argi], "batch") == 0) {
        if (argi + 1 >= argc) {
            fprintf(stderr, "ignite-ui-ctl batch: missing <file.ctl|->\n");
            return 2;
        }
        return run_batch(sock, argv[argi + 1]);
    }

    char line[1024];
    size_t pos = 0u;
    for (int i = argi; i < argc; i++) {
        pos += (size_t)snprintf(line + pos, sizeof(line) - pos, "%s%s",
                                (i > argi) ? " " : "", argv[i]);
        if (pos + 2u >= sizeof(line)) break;
    }
    return exec_single_ctl_line(sock, line);
}
