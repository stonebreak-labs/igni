/*
 * bin/ignite-ui-audit — 1-Command Headless Audit + Theme Roundtrip + Anti-Flicker CLI
 *
 * Boots an Ignite UI binary headlessly on a temporary --ctl-sock across one or
 * more routes, verifying:
 *   1. Runtime geometric overflow + WCAG 2.2 AA+ audit (0 issues)
 *   2. Atomic Dark -> Light -> Dark roundtrip pixel-diff (0.0000% drift)
 *   3. Steady-cursor consecutive frame-hash anti-flicker (0 flicker frames)
 *   4. Optional --screenshots-dir PNG export for visual inspection
 *
 * Usage:
 *   ignite-ui-audit --bin ./bin/<app> [--routes /,/manifesto,...]
 *                   [--size 1280x760] [--font-size N] [--json]
 *                   [--screenshots-dir <dir>]
 */
#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <png.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define MAX_ROUTES 32

typedef struct {
    uint32_t w, h;
    uint8_t *rgba;
} audit_img_t;

typedef struct {
    char   route[128];
    bool   ok;
    bool   audit_ok;
    int    issue_count;
    bool   roundtrip_ok;
    double roundtrip_pct;
    double dark_light_pct;
    bool   flicker_ok;
    int    flicker_frames;
    char   error[256];
    char   audit_snippet[512];
} route_result_t;

static void json_str(const char *s) {
    putchar('"');
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            if (*p == '"' || *p == '\\') { putchar('\\'); putchar((int)*p); }
            else if (*p == '\n')         fputs("\\n", stdout);
            else if (*p == '\r')         fputs("\\r", stdout);
            else if (*p == '\t')         fputs("\\t", stdout);
            else if (*p < 0x20u)         printf("\\u%04x", (unsigned)*p);
            else                         putchar((int)*p);
        }
    }
    putchar('"');
}

static void sleep_ms(int ms) {
    struct timespec ts;
    ts.tv_sec  = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    (void)nanosleep(&ts, NULL);
}

static bool png_load_rgba(const char *path, audit_img_t *out) {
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
}

static bool png_diff_pct(const char *pa, const char *pb, double *out_pct) {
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
    for (uint64_t i = 0u; i < total; i++) {
        size_t o = (size_t)i * 4u;
        int dr = abs((int)a.rgba[o + 0] - (int)b.rgba[o + 0]);
        int dg = abs((int)a.rgba[o + 1] - (int)b.rgba[o + 1]);
        int db = abs((int)a.rgba[o + 2] - (int)b.rgba[o + 2]);
        int da = abs((int)a.rgba[o + 3] - (int)b.rgba[o + 3]);
        if (dr > 3 || dg > 3 || db > 3 || da > 3) diff++;
    }
    free(a.rgba);
    free(b.rgba);
    *out_pct = ((double)diff * 100.0) / (double)total;
    return true;
}

static bool ctl_send(const char *sock, const char *cmd, char *resp, size_t resp_cap) {
    if (resp && resp_cap > 0u) resp[0] = '\0';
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
    char line[1024];
    int n = snprintf(line, sizeof(line), "%s\n", cmd);
    if (n <= 0 || write(fd, line, (size_t)n) != (ssize_t)n) {
        close(fd);
        return false;
    }
    size_t len = 0u;
    for (;;) {
        char tmp[1024];
        ssize_t r = read(fd, tmp, sizeof(tmp));
        if (r <= 0) break;
        if (resp && resp_cap > 1u && len + 1u < resp_cap) {
            size_t cp = (size_t)r;
            if (cp > resp_cap - 1u - len) cp = resp_cap - 1u - len;
            memcpy(resp + len, tmp, cp);
            len += cp;
            resp[len] = '\0';
        }
    }
    close(fd);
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

static int extract_json_int(const char *json, const char *key, int fallback) {
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\":", key);
    const char *p = strstr(json, pat);
    if (!p) return fallback;
    p += strlen(pat);
    while (*p && isspace((unsigned char)*p)) p++;
    return atoi(p);
}

static void sanitize_slug(const char *route, char *out, size_t cap) {
    if (!route || !route[0] || strcmp(route, "/") == 0) {
        snprintf(out, cap, "default");
        return;
    }
    size_t pos = 0u;
    for (const char *p = route; *p && pos + 1u < cap; p++) {
        if (isalnum((unsigned char)*p)) out[pos++] = *p;
        else if (pos > 0u && out[pos - 1u] != '_') out[pos++] = '_';
    }
    if (pos == 0u) snprintf(out, cap, "route");
    else out[pos] = '\0';
}

static void audit_one_route(const char *bin_path, const char *size_str,
                            const char *font_str, const char *route,
                            const char *screenshots_dir, int idx, route_result_t *res) {
    memset(res, 0, sizeof(*res));
    snprintf(res->route, sizeof(res->route), "%.127s", (route && route[0]) ? route : "/");

    char sock[256];
    snprintf(sock, sizeof(sock), "/tmp/iui_audit_%d_%d.sock", (int)getpid(), idx);
    unlink(sock);

    pid_t pid = fork();
    if (pid < 0) {
        snprintf(res->error, sizeof(res->error), "fork failed: %s", strerror(errno));
        return;
    }
    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGTERM);
        FILE *devnull = fopen("/dev/null", "wb");
        if (devnull) {
            (void)dup2(fileno(devnull), STDOUT_FILENO);
            (void)dup2(fileno(devnull), STDERR_FILENO);
            fclose(devnull);
        }
        char *argv[24];
        int argc = 0;
        argv[argc++] = (char *)bin_path;
        argv[argc++] = "--headless";
        argv[argc++] = "--size";
        argv[argc++] = (char *)size_str;
        argv[argc++] = "--ctl-sock";
        argv[argc++] = sock;
        if (font_str && font_str[0]) {
            argv[argc++] = "--font-size";
            argv[argc++] = (char *)font_str;
        }
        if (route && route[0]) {
            argv[argc++] = "--route";
            argv[argc++] = (char *)route;
        }
        argv[argc] = NULL;
        execvp(argv[0], argv);
        _exit(127);
    }

    char resp[16384];
    bool ready = false;
    for (int attempt = 0; attempt < 250; attempt++) {
        if (ctl_send(sock, "ping", resp, sizeof(resp)) && strstr(resp, "\"ok\":true")) {
            ready = true;
            break;
        }
        int st = 0;
        if (waitpid(pid, &st, WNOHANG) == pid) break;
        sleep_ms(20);
    }

    if (!ready) {
        snprintf(res->error, sizeof(res->error), "app did not respond on --ctl-sock");
        kill(pid, SIGTERM);
        (void)waitpid(pid, NULL, 0);
        unlink(sock);
        return;
    }

    /* 1. Runtime Audit */
    if (ctl_send(sock, "audit", resp, sizeof(resp))) {
        res->audit_ok    = (strstr(resp, "\"ok\":true") != NULL || strstr(resp, "\"ok\": true") != NULL);
        res->issue_count = extract_json_int(resp, "issue_count", res->audit_ok ? 0 : 1);
        if (!res->audit_ok) {
            snprintf(res->audit_snippet, sizeof(res->audit_snippet), "%.500s", resp);
        }
    } else {
        snprintf(res->error, sizeof(res->error), "audit command failed");
    }

    /* 2. Dark -> Light -> Dark Roundtrip Pixel-Diff */
    char slug[64];
    sanitize_slug(route, slug, sizeof(slug));

    char p_d1[512], p_lt[512], p_d2[512];
    if (screenshots_dir && screenshots_dir[0]) {
        (void)mkdir(screenshots_dir, 0755);
        snprintf(p_d1, sizeof(p_d1), "%.360s/%.60s_dark.png", screenshots_dir, slug);
        snprintf(p_lt, sizeof(p_lt), "%.360s/%.60s_light.png", screenshots_dir, slug);
    } else {
        snprintf(p_d1, sizeof(p_d1), "/tmp/iui_audit_%d_%d_d1.png", (int)getpid(), idx);
        snprintf(p_lt, sizeof(p_lt), "/tmp/iui_audit_%d_%d_lt.png", (int)getpid(), idx);
    }
    snprintf(p_d2, sizeof(p_d2), "/tmp/iui_audit_%d_%d_d2.png", (int)getpid(), idx);

    char cmd[640];
    bool rt_cmds = true;
    rt_cmds = rt_cmds && ctl_send(sock, "theme dark", resp, sizeof(resp));
    snprintf(cmd, sizeof(cmd), "screenshot %s", p_d1);
    rt_cmds = rt_cmds && ctl_send(sock, cmd, resp, sizeof(resp)) && strstr(resp, "\"ok\":true");
    rt_cmds = rt_cmds && ctl_send(sock, "theme light", resp, sizeof(resp));
    snprintf(cmd, sizeof(cmd), "screenshot %s", p_lt);
    rt_cmds = rt_cmds && ctl_send(sock, cmd, resp, sizeof(resp)) && strstr(resp, "\"ok\":true");
    rt_cmds = rt_cmds && ctl_send(sock, "theme dark", resp, sizeof(resp));
    snprintf(cmd, sizeof(cmd), "screenshot %s", p_d2);
    rt_cmds = rt_cmds && ctl_send(sock, cmd, resp, sizeof(resp)) && strstr(resp, "\"ok\":true");

    if (rt_cmds &&
        png_diff_pct(p_d1, p_d2, &res->roundtrip_pct) &&
        png_diff_pct(p_d1, p_lt, &res->dark_light_pct)) {
        res->roundtrip_ok = (res->roundtrip_pct <= 0.0001) && (res->dark_light_pct >= 5.0);
    } else {
        res->roundtrip_ok = false;
        if (!res->error[0]) snprintf(res->error, sizeof(res->error), "theme roundtrip screenshot/diff failed");
    }

    unlink(p_d2);
    if (!screenshots_dir || !screenshots_dir[0]) {
        unlink(p_d1);
        unlink(p_lt);
    }

    /* 3. Steady-Cursor Anti-Flicker Check (4 consecutive frame-hashes) */
    (void)ctl_send(sock, "hover 120 80", resp, sizeof(resp));
    char base_hash[64] = "";
    int flicker = 0;
    bool hash_ok = true;
    for (int f = 0; f < 4; f++) {
        char h[64] = "";
        if (!ctl_send(sock, "frame-hash", resp, sizeof(resp)) ||
            !extract_json_str(resp, "hash", h, sizeof(h))) {
            hash_ok = false;
            break;
        }
        if (f == 0) snprintf(base_hash, sizeof(base_hash), "%s", h);
        else if (strcmp(base_hash, h) != 0) flicker++;
    }
    res->flicker_frames = flicker;
    res->flicker_ok     = hash_ok && (flicker == 0);

    (void)ctl_send(sock, "quit", resp, sizeof(resp));
    for (int w = 0; w < 50; w++) {
        int st = 0;
        if (waitpid(pid, &st, WNOHANG) == pid) break;
        sleep_ms(10);
    }
    kill(pid, SIGTERM);
    (void)waitpid(pid, NULL, 0);
    unlink(sock);

    res->ok = res->audit_ok && res->roundtrip_ok && res->flicker_ok && !res->error[0];
}

static int split_routes(const char *csv, char out[][128], int max_n) {
    int n = 0;
    const char *p = csv;
    while (*p && n < max_n) {
        while (*p && (*p == ',' || isspace((unsigned char)*p))) p++;
        if (!*p) break;
        const char *q = p;
        while (*q && *q != ',') q++;
        size_t len = (size_t)(q - p);
        while (len > 0u && isspace((unsigned char)p[len - 1u])) len--;
        if (len > 0u && len < 128u) {
            memcpy(out[n], p, len);
            out[n][len] = '\0';
            n++;
        }
        p = *q ? q + 1 : q;
    }
    return n;
}

int main(int argc, char **argv) {
    const char *bin_path        = NULL;
    const char *routes_csv      = NULL;
    const char *size_str        = "1280x760";
    const char *font_str        = NULL;
    const char *screenshots_dir = NULL;
    bool        json            = false;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--bin") == 0 && i + 1 < argc) {
            bin_path = argv[++i];
        } else if (strcmp(argv[i], "--routes") == 0 && i + 1 < argc) {
            routes_csv = argv[++i];
        } else if (strcmp(argv[i], "--size") == 0 && i + 1 < argc) {
            size_str = argv[++i];
        } else if (strcmp(argv[i], "--font-size") == 0 && i + 1 < argc) {
            font_str = argv[++i];
        } else if (strcmp(argv[i], "--screenshots-dir") == 0 && i + 1 < argc) {
            screenshots_dir = argv[++i];
        } else if (strcmp(argv[i], "--json") == 0) {
            json = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: ignite-ui-audit --bin ./bin/<app> [--routes /,/manifesto,...] "
                   "[--size 1280x760] [--font-size N] [--json] [--screenshots-dir <dir>]\n");
            return 0;
        }
    }

    if (!bin_path || !bin_path[0]) {
        fprintf(stderr, "ignite-ui-audit: --bin ./bin/<app> is required\n");
        return 2;
    }

    char routes[MAX_ROUTES][128];
    int nroutes = 0;
    if (routes_csv && routes_csv[0]) {
        nroutes = split_routes(routes_csv, routes, MAX_ROUTES);
    }
    if (nroutes == 0) {
        routes[0][0] = '\0';
        nroutes = 1;
    }

    route_result_t results[MAX_ROUTES];
    bool   all_ok        = true;
    int    total_issues  = 0;
    int    total_flicker = 0;
    double max_rt_pct    = 0.0;

    for (int i = 0; i < nroutes; i++) {
        audit_one_route(bin_path, size_str, font_str, routes[i], screenshots_dir, i, &results[i]);
        if (!results[i].ok) all_ok = false;
        total_issues  += results[i].issue_count;
        total_flicker += results[i].flicker_frames;
        if (results[i].roundtrip_pct > max_rt_pct) max_rt_pct = results[i].roundtrip_pct;
    }

    if (json) {
        printf("{\"ok\":%s,\"bin\":", all_ok ? "true" : "false");
        json_str(bin_path);
        printf(",\"size\":"); json_str(size_str);
        printf(",\"routes_checked\":%d,\"total_issues\":%d,\"max_roundtrip_pct\":%.4f,\"flicker_frames\":%d,\"routes\":[",
               nroutes, total_issues, max_rt_pct, total_flicker);
        for (int i = 0; i < nroutes; i++) {
            if (i > 0) putchar(',');
            printf("{\"route\":"); json_str(results[i].route);
            printf(",\"ok\":%s,\"audit_ok\":%s,\"issues\":%d,\"roundtrip_ok\":%s,"
                   "\"roundtrip_pct\":%.4f,\"dark_light_pct\":%.2f,\"flicker_ok\":%s,\"flicker_frames\":%d",
                   results[i].ok ? "true" : "false",
                   results[i].audit_ok ? "true" : "false",
                   results[i].issue_count,
                   results[i].roundtrip_ok ? "true" : "false",
                   results[i].roundtrip_pct,
                   results[i].dark_light_pct,
                   results[i].flicker_ok ? "true" : "false",
                   results[i].flicker_frames);
            if (results[i].error[0]) {
                printf(",\"error\":"); json_str(results[i].error);
            }
            putchar('}');
        }
        printf("]}\n");
    } else {
        for (int i = 0; i < nroutes; i++) {
            printf("  [%s] route=%-18s issues=%d roundtrip=%.4f%% (D<->L=%.1f%%) flicker=%d%s%s\n",
                   results[i].ok ? "PASS" : "FAIL",
                   results[i].route, results[i].issue_count,
                   results[i].roundtrip_pct, results[i].dark_light_pct,
                   results[i].flicker_frames,
                   results[i].error[0] ? " err=" : "",
                   results[i].error);
        }
        printf("ignite-ui-audit: %s (%d route%s, issues=%d, max_roundtrip=%.4f%%, flicker=%d)\n",
               all_ok ? "PASS" : "FAIL", nroutes, nroutes == 1 ? "" : "s",
               total_issues, max_rt_pct, total_flicker);
    }

    return all_ok ? 0 : 1;
}
