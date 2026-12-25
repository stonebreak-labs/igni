/*
 * igni audit — 1-Command Headless Audit + Theme Roundtrip + Anti-Flicker
 *              + Automated Zero-Script Stateful UI Explorer (--explore)
 *
 * Boots an Igni binary headlessly on a unique PID-scoped temporary --ctl-sock
 * across one or more routes, verifying:
 *   1. Runtime geometric overflow + mechanical WCAG 2.2 AA audit (0 issues)
 *   2. Atomic Dark -> Light -> Dark roundtrip pixel-diff (0.0000% drift)
 *   3. Steady-cursor consecutive frame-hash anti-flicker (0 flicker frames)
 *   4. (--explore) Parallel zero-script stateful UI exploration:
 *        - Full Tab & Shift+Tab keyboard walk (no silent stalls, no traps, live audit)
 *        - Context-aware Tab resumption after clicking non-focusable content
 *        - Exhaustive click-every-control live-state audit
 *        - Mouse-open -> keyboard handoff on every modal/drawer/popover/select/menu
 *          (visible focus-ring / movement check, modal vs non-modal Tab cycling,
 *           Shift+Tab, Escape dismissal & focus restoration)
 *        - Structured JSON defect report + automatic PNG failure screenshots
 *
 * Usage:
 *   igni audit --bin ./bin/<app> [--routes /,#/manifesto,...]
 *              [--size 1280x760] [--font-size N] [--reduced-motion]
 *              [--explore] [--capture-overlays] [--contact-sheet <path.png>]
 *              [--jobs N] [--json]
 *              [--screenshots-dir <dir>] [--explore-screenshots <dir>]
 */
#define _POSIX_C_SOURCE 200809L

#include "igni_cmds.h"
#include "ig_minipng.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#ifndef IG_MINIPNG
#include <png.h>
#endif
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define MAX_ROUTES          32
#define MAX_DEFECTS         128
#define MAX_REPRO_STEPS     8
#define MAX_WORKERS         32
#define MAX_EXTRA_ARGS      16
#define MAX_ROUTE_OVERLAYS  12
#define MAX_GLOBAL_OVERLAYS 12

typedef struct {
    uint32_t w, h;
    uint8_t *rgba;
} audit_img_t;

typedef struct {
    uint32_t id;
    char     role[32];
    char     label[128];
    char     text[128];
    char     cursor[24];
    float    x, y, w, h;
    bool     in_viewport;
    bool     interactive;
    bool     disabled;
    bool     focused;
    bool     hovered;
    bool     checked;
    int      ordinal;
} locator_t;

typedef struct {
    locator_t *items;
    int        count;
    int        cap;
    float      vp_w;
    float      vp_h;
} locator_list_t;

typedef struct {
    bool     ok;
    uint32_t id;
    char     role[32];
    char     label[128];
    float    x, y, w, h;
    bool     keyboard_mode;
    uint32_t focus_trap_root;
    bool     is_modal;
} focus_snap_t;

typedef struct {
    bool     ok;
    int      issue_count;
    char     first_code[64];
    uint32_t first_node;
    bool     has_metrics;
    double   first_measured;
    double   first_required;
    char     first_detail[200];
} audit_snap_t;

typedef struct {
    char   route[128];
    char   wcag_sc[32];
    char   rule[64];
    char   control[128];
    char   path[256];
    bool   has_metrics;
    double measured;
    double required;
    char   repro_steps[MAX_REPRO_STEPS][128];
    int    repro_count;
    char   message[256];
    char   screenshot[320];
} explore_defect_t;

typedef struct {
    char route[128];
    char label[96];
    char path[320];
    bool ok;
} overlay_capture_t;

typedef struct {
    char              route[128];
    bool              ok;
    bool              audit_ok;
    int               issue_count;
    bool              roundtrip_ok;
    double            roundtrip_pct;
    uint64_t          roundtrip_diff_pixels;
    int               roundtrip_max_delta;
    double            dark_light_pct;
    bool              flicker_ok;
    int               flicker_frames;
    bool              dyn_checked;
    bool              dyn_click_cancelled;
    bool              dyn_resize_ok;
    int               dyn_remounts;
    int               dyn_tick_layout_passes;
    int               pixel_audit_fails;
    bool              explore_mode;
    int               tab_visited;
    int               controls_tested;
    int               overlays_tested;
    int               defect_count;
    explore_defect_t  defects[MAX_DEFECTS];
    char              dark_screenshot[320];
    char              light_screenshot[320];
    int               overlay_capture_count;
    overlay_capture_t overlays[MAX_ROUTE_OVERLAYS];
    char              error[256];
    char              audit_snippet[512];
} route_result_t;

/* ==================== JSON & Utility Helpers ==================== */

void ig_tool_json_str(const char *s) {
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

static void json_str(const char *s) { ig_tool_json_str(s); }

static void sleep_ms(int ms) {
    struct timespec ts;
    ts.tv_sec  = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    (void)nanosleep(&ts, NULL);
}

static bool str_icontains(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nl = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0u;
        while (i < nl && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nl) return true;
    }
    return false;
}

static const char *audit_code_to_wcag_sc(const char *code) {
    if (!code || !code[0]) return "1.4.10";
    if (strcmp(code, "CONTRAST_LOW") == 0)        return "1.4.3";
    if (strcmp(code, "NON_TEXT_CONTRAST") == 0)   return "1.4.11";
    if (strcmp(code, "FOCUS_RING_CONTRAST") == 0) return "2.4.13";
    if (strcmp(code, "FOCUS_OBSCURED") == 0)      return "2.4.11";
    if (strcmp(code, "FOCUS_OUT_OF_VIEW") == 0)   return "2.4.11";
    if (strcmp(code, "HIT_TARGET_SMALL") == 0)    return "2.5.8";
    if (strcmp(code, "A11Y_LABEL_EMPTY") == 0)    return "4.1.2";
    if (strcmp(code, "HEADING_ORDER") == 0)       return "1.3.1";
    if (strcmp(code, "DUPLICATE_LABEL") == 0)     return "2.4.6";
    if (strcmp(code, "OVERFLOW_X") == 0)          return "1.4.10";
    if (strcmp(code, "CHILD_OVERFLOW_X") == 0)    return "1.4.10";
    if (strcmp(code, "CHILD_OVERFLOW_Y") == 0)    return "1.4.10";
    if (strcmp(code, "TEXT_OVERFLOW") == 0)       return "1.4.4";
    if (strcmp(code, "SIBLING_OVERLAP") == 0)     return "1.4.10";
    return "2.1.1";
}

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

/* ==================== Control Socket Client (with AF_UNIX Backlog Hold) ==================== */

static int  g_hold_fd = -1;
static char g_hold_sock[256] = "";

static int ctl_connect_only(const char *sock) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct timeval tv;
    tv.tv_sec  = 8;
    tv.tv_usec = 0;
    (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    (void)setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", sock);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

static void ctl_hold_end(void) {
    if (g_hold_fd >= 0) {
        close(g_hold_fd);
        g_hold_fd = -1;
    }
    g_hold_sock[0] = '\0';
}

static void ctl_hold_begin(const char *sock) {
    ctl_hold_end();
    if (!sock || !sock[0]) return;
    g_hold_fd = ctl_connect_only(sock);
    if (g_hold_fd >= 0) {
        snprintf(g_hold_sock, sizeof(g_hold_sock), "%s", sock);
    }
}

static int ctl_open_write(const char *sock, const char *cmd) {
    int fd = -1;
    bool using_hold = (g_hold_fd >= 0 && sock && strcmp(g_hold_sock, sock) == 0);
    if (using_hold) {
        fd = g_hold_fd;
        g_hold_fd = -1;
    } else {
        fd = ctl_connect_only(sock);
    }
    if (fd < 0) return -1;

    char line[1024];
    int n = snprintf(line, sizeof(line), "%s\n", cmd);
    if (n <= 0 || write(fd, line, (size_t)n) != (ssize_t)n) {
        close(fd);
        if (using_hold) g_hold_sock[0] = '\0';
        return -1;
    }
    if (using_hold) {
        /* Queue next connection in listen backlog BEFORE server closes `fd`,
         * keeping server inside its ctl_fd accept() loop with 0 wasted GPU frames! */
        g_hold_fd = ctl_connect_only(sock);
        if (g_hold_fd < 0) g_hold_sock[0] = '\0';
    }
    return fd;
}

static char *ctl_read_dyn_close(int fd, size_t *out_len) {
    if (out_len) *out_len = 0u;
    if (fd < 0) return NULL;
    size_t cap = 4096u;
    size_t len = 0u;
    char *buf = (char *)malloc(cap);
    if (!buf) { close(fd); return NULL; }
    buf[0] = '\0';

    for (;;) {
        if (len + 2048u >= cap) {
            cap *= 2u;
            char *nb = (char *)realloc(buf, cap);
            if (!nb) break;
            buf = nb;
        }
        ssize_t r = read(fd, buf + len, cap - 1u - len);
        if (r <= 0) {
            if (r < 0 && errno == EINTR) continue;
            break;
        }
        len += (size_t)r;
        buf[len] = '\0';
    }
    close(fd);
    if (len == 0u) { free(buf); return NULL; }
    if (out_len) *out_len = len;
    return buf;
}

static char *ctl_send_dyn(const char *sock, const char *cmd, size_t *out_len) {
    int fd = ctl_open_write(sock, cmd);
    if (fd < 0) {
        if (out_len) *out_len = 0u;
        return NULL;
    }
    return ctl_read_dyn_close(fd, out_len);
}

static bool ctl_send(const char *sock, const char *cmd, char *resp, size_t resp_cap) {
    if (resp && resp_cap > 0u) resp[0] = '\0';
    size_t len = 0u;
    char *buf = ctl_send_dyn(sock, cmd, &len);
    if (!buf) return false;
    if (resp && resp_cap > 1u) {
        size_t cp = len < resp_cap - 1u ? len : resp_cap - 1u;
        memcpy(resp, buf, cp);
        resp[cp] = '\0';
    }
    free(buf);
    return true;
}

/* ==================== Lightweight JSON Extractors ==================== */

const char *ig_tool_json_skip_str(const char *p) {
    if (!p || *p != '"') return p;
    p++;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) p += 2;
        else p++;
    }
    return (*p == '"') ? (p + 1) : p;
}

static const char *json_skip_string(const char *p) { return ig_tool_json_skip_str(p); }

static bool json_parse_string(const char *p, char *out, size_t cap, const char **end_out) {
    if (out && cap > 0u) out[0] = '\0';
    if (!p || *p != '"') return false;
    p++;
    size_t pos = 0u;
    while (*p && *p != '"') {
        char ch = *p++;
        if (ch == '\\' && *p) {
            char e = *p++;
            if (e == 'n') ch = '\n';
            else if (e == 'r') ch = '\r';
            else if (e == 't') ch = '\t';
            else ch = e;
        }
        if (out && pos + 1u < cap) out[pos++] = ch;
    }
    if (out && cap > 0u) out[pos] = '\0';
    if (*p == '"') p++;
    if (end_out) *end_out = p;
    return true;
}

int ig_tool_json_parse_str(const char *p, char *out, unsigned long cap) {
    return json_parse_string(p, out, (size_t)cap, NULL) ? 1 : 0;
}

const char *ig_tool_json_find_key(const char *start, const char *end, const char *key) {
    size_t klen = strlen(key);
    int depth = 0;
    const char *p = start;
    while (p < end && *p) {
        if (*p == '"') {
            if (depth == 0) {
                const char *ks = p + 1;
                const char *ke = ig_tool_json_skip_str(p);
                if ((size_t)(ke - p) == klen + 2u && strncmp(ks, key, klen) == 0) {
                    const char *q = ke;
                    while (q < end && isspace((unsigned char)*q)) q++;
                    if (q < end && *q == ':') {
                        q++;
                        while (q < end && isspace((unsigned char)*q)) q++;
                        return q;
                    }
                }
                p = ke;
                continue;
            }
            p = ig_tool_json_skip_str(p);
            continue;
        }
        if (*p == '{' || *p == '[') depth++;
        else if (*p == '}' || *p == ']') {
            if (depth == 0) break;
            depth--;
        }
        p++;
    }
    return NULL;
}

static const char *json_find_key_in_span(const char *start, const char *end, const char *key) {
    return ig_tool_json_find_key(start, end, key);
}

static bool extract_span_str(const char *start, const char *end, const char *key, char *out, size_t cap) {
    const char *v = json_find_key_in_span(start, end, key);
    if (!v || *v != '"') return false;
    return json_parse_string(v, out, cap, NULL);
}

static bool extract_span_bool(const char *start, const char *end, const char *key, bool fallback) {
    const char *v = json_find_key_in_span(start, end, key);
    if (!v) return fallback;
    if (strncmp(v, "true", 4) == 0) return true;
    if (strncmp(v, "false", 5) == 0) return false;
    return fallback;
}

static uint32_t extract_span_u32(const char *start, const char *end, const char *key, uint32_t fallback) {
    const char *v = json_find_key_in_span(start, end, key);
    if (!v) return fallback;
    return (uint32_t)strtoul(v, NULL, 10);
}

static int extract_span_int(const char *start, const char *end, const char *key, int fallback) {
    const char *v = json_find_key_in_span(start, end, key);
    if (!v) return fallback;
    return atoi(v);
}

static bool extract_span_double(const char *start, const char *end, const char *key, double *out) {
    const char *v = json_find_key_in_span(start, end, key);
    if (!v) return false;
    char *ep = NULL;
    double val = strtod(v, &ep);
    if (ep == v) return false;
    if (out) *out = val;
    return true;
}

static bool extract_span_rect4(const char *start, const char *end, const char *key,
                               float *x, float *y, float *w, float *h) {
    const char *v = json_find_key_in_span(start, end, key);
    if (!v || *v != '[') return false;
    float a = 0, b = 0, c = 0, d = 0;
    if (sscanf(v + 1, "%f , %f , %f , %f", &a, &b, &c, &d) == 4) {
        if (x) *x = a;
        if (y) *y = b;
        if (w) *w = c;
        if (h) *h = d;
        return true;
    }
    return false;
}

static bool extract_json_str(const char *json, const char *key, char *out, size_t cap) {
    const char *s = strchr(json, '{');
    if (!s) return false;
    return extract_span_str(s + 1, json + strlen(json), key, out, cap);
}

static void parse_focus_json(const char *js, focus_snap_t *out) {
    memset(out, 0, sizeof(*out));
    if (!js) return;
    const char *s = strchr(js, '{');
    if (!s) return;
    const char *e = js + strlen(js);
    out->ok              = extract_span_bool(s + 1, e, "ok", false);
    out->id              = extract_span_u32(s + 1, e, "id", 0u);
    (void)extract_span_str(s + 1, e, "role", out->role, sizeof(out->role));
    (void)extract_span_str(s + 1, e, "label", out->label, sizeof(out->label));
    (void)extract_span_rect4(s + 1, e, "rect", &out->x, &out->y, &out->w, &out->h);
    out->keyboard_mode   = extract_span_bool(s + 1, e, "keyboard_mode", false);
    out->focus_trap_root = extract_span_u32(s + 1, e, "focus_trap_root", 0u);
    out->is_modal        = extract_span_bool(s + 1, e, "is_modal", false);
}

static void parse_audit_json(const char *js, audit_snap_t *out) {
    memset(out, 0, sizeof(*out));
    if (!js) return;
    const char *s = strchr(js, '{');
    if (!s) return;
    const char *e = js + strlen(js);
    out->ok          = extract_span_bool(s + 1, e, "ok", false);
    out->issue_count = extract_span_int(s + 1, e, "issue_count", out->ok ? 0 : 1);
    const char *arr  = json_find_key_in_span(s + 1, e, "issues");
    if (arr && *arr == '[') {
        const char *obj = strchr(arr, '{');
        if (obj && obj < e) {
            const char *oe = obj + 1;
            int depth = 1;
            while (oe < e && depth > 0) {
                if (*oe == '"') { oe = json_skip_string(oe); continue; }
                if (*oe == '{') depth++;
                else if (*oe == '}') depth--;
                oe++;
            }
            (void)extract_span_str(obj + 1, oe, "code", out->first_code, sizeof(out->first_code));
            out->first_node = extract_span_u32(obj + 1, oe, "node", 0u);
            bool hm = extract_span_double(obj + 1, oe, "measured", &out->first_measured);
            bool hr = extract_span_double(obj + 1, oe, "required", &out->first_required);
            out->has_metrics = (hm || hr);
            (void)extract_span_str(obj + 1, oe, "detail", out->first_detail, sizeof(out->first_detail));
        }
    }
}

static void locator_list_free(locator_list_t *l) {
    free(l->items);
    l->items = NULL;
    l->count = 0;
    l->cap   = 0;
}

static bool locator_list_push(locator_list_t *l, const locator_t *it) {
    if (l->count >= l->cap) {
        int ncap = l->cap ? l->cap * 2 : 64;
        locator_t *ni = (locator_t *)realloc(l->items, (size_t)ncap * sizeof(locator_t));
        if (!ni) return false;
        l->items = ni;
        l->cap   = ncap;
    }
    l->items[l->count++] = *it;
    return true;
}

static void parse_locators_json(const char *js, locator_list_t *out) {
    memset(out, 0, sizeof(*out));
    if (!js) return;
    const char *s = strchr(js, '{');
    if (!s) return;
    const char *e = js + strlen(js);

    const char *vp = json_find_key_in_span(s + 1, e, "viewport");
    if (vp && *vp == '[') {
        (void)sscanf(vp + 1, "%f , %f", &out->vp_w, &out->vp_h);
    }

    const char *arr = json_find_key_in_span(s + 1, e, "locators");
    if (!arr || *arr != '[') return;
    const char *p = arr + 1;
    while (p < e && *p) {
        while (p < e && (isspace((unsigned char)*p) || *p == ',')) p++;
        if (p >= e || *p == ']') break;
        if (*p != '{') break;
        const char *obj_s = p + 1;
        const char *q = obj_s;
        int depth = 1;
        while (q < e && depth > 0) {
            if (*q == '"') { q = json_skip_string(q); continue; }
            if (*q == '{') depth++;
            else if (*q == '}') depth--;
            q++;
        }
        const char *obj_e = (depth == 0) ? (q - 1) : q;

        locator_t loc;
        memset(&loc, 0, sizeof(loc));
        loc.id          = extract_span_u32(obj_s, obj_e, "id", 0u);
        (void)extract_span_str(obj_s, obj_e, "role", loc.role, sizeof(loc.role));
        (void)extract_span_str(obj_s, obj_e, "label", loc.label, sizeof(loc.label));
        (void)extract_span_str(obj_s, obj_e, "text", loc.text, sizeof(loc.text));
        (void)extract_span_str(obj_s, obj_e, "cursor", loc.cursor, sizeof(loc.cursor));
        (void)extract_span_rect4(obj_s, obj_e, "rect", &loc.x, &loc.y, &loc.w, &loc.h);
        loc.in_viewport = extract_span_bool(obj_s, obj_e, "in_viewport", false);
        loc.interactive = extract_span_bool(obj_s, obj_e, "interactive", false);
        loc.disabled    = extract_span_bool(obj_s, obj_e, "disabled", false);
        loc.focused     = extract_span_bool(obj_s, obj_e, "focused", false);
        loc.hovered     = extract_span_bool(obj_s, obj_e, "hovered", false);
        loc.checked     = extract_span_bool(obj_s, obj_e, "checked", false);

        int ord = 0;
        for (int i = 0; i < out->count; i++) {
            if (strcmp(out->items[i].role, loc.role) == 0 &&
                strcmp(out->items[i].label, loc.label) == 0) {
                ord++;
            }
        }
        loc.ordinal = ord;
        (void)locator_list_push(out, &loc);
        p = q;
    }
}

static bool locator_list_has_id(const locator_list_t *l, uint32_t id) {
    if (id == 0u) return false;
    for (int i = 0; i < l->count; i++) {
        if (l->items[i].id == id) return true;
    }
    return false;
}

static uint32_t locator_find_matching_id(const locator_list_t *cur, const locator_t *orig) {
    if (locator_list_has_id(cur, orig->id)) return orig->id;
    int seen = 0;
    for (int i = 0; i < cur->count; i++) {
        if (cur->items[i].disabled) continue;
        if (strcmp(cur->items[i].role, orig->role) == 0 &&
            strcmp(cur->items[i].label, orig->label) == 0) {
            if (seen == orig->ordinal) return cur->items[i].id;
            seen++;
        }
    }
    return 0u;
}

static bool query_focus(const char *sock, focus_snap_t *out) {
    char *buf = ctl_send_dyn(sock, "focus", NULL);
    if (!buf) { memset(out, 0, sizeof(*out)); return false; }
    parse_focus_json(buf, out);
    free(buf);
    return out->ok;
}

static bool query_locators(const char *sock, const char *filter, locator_list_t *out) {
    char cmd[96];
    if (filter && filter[0]) snprintf(cmd, sizeof(cmd), "locators %s", filter);
    else snprintf(cmd, sizeof(cmd), "locators");
    char *buf = ctl_send_dyn(sock, cmd, NULL);
    if (!buf) { memset(out, 0, sizeof(*out)); return false; }
    parse_locators_json(buf, out);
    free(buf);
    return true;
}

static bool query_frame_hash(const char *sock, char *out, size_t cap) {
    if (out && cap > 0u) out[0] = '\0';
    char resp[512];
    if (!ctl_send(sock, "frame-hash", resp, sizeof(resp))) return false;
    return extract_json_str(resp, "hash", out, cap);
}

static bool query_route(const char *sock, char *out, size_t cap) {
    if (out && cap > 0u) out[0] = '\0';
    char resp[512];
    if (!ctl_send(sock, "route", resp, sizeof(resp))) return false;
    return extract_json_str(resp, "route", out, cap);
}

static bool query_state_dark(const char *sock, bool *out_dark) {
    char resp[2048];
    if (!ctl_send(sock, "state", resp, sizeof(resp))) return false;
    const char *s = strchr(resp, '{');
    if (!s) return false;
    *out_dark = extract_span_bool(s + 1, resp + strlen(resp), "dark", true);
    return true;
}

/* ==================== Semantic Ancestor Path from `tree` JSON ==================== */

typedef struct {
    uint32_t id;
    char     role[24];
    char     label[48];
} tree_anc_t;

static void clean_label_segment(const char *src, char *dst, size_t cap) {
    size_t pos = 0u;
    bool prev_sp = false;
    for (const char *p = src ? src : ""; *p && pos + 1u < cap; p++) {
        unsigned char c = (unsigned char)*p;
        if (c == '\n' || c == '\r' || c == '\t' || c == ' ') {
            if (pos > 0u && !prev_sp) { dst[pos++] = ' '; prev_sp = true; }
        } else if (c >= 0x20u) {
            dst[pos++] = (char)c;
            prev_sp = false;
        }
    }
    while (pos > 0u && dst[pos - 1u] == ' ') pos--;
    dst[pos] = '\0';
}

static bool tree_find_path_rec(const char *p, const char *end, uint32_t target_id,
                               tree_anc_t *stack, int depth, int *out_depth,
                               const char **next_out) {
    while (p < end && isspace((unsigned char)*p)) p++;
    if (p >= end || *p != '{') { if (next_out) *next_out = p; return false; }

    /* Find matching '}' of this node object */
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
    if (next_out) *next_out = q;

    tree_anc_t cur;
    memset(&cur, 0, sizeof(cur));
    cur.id = extract_span_u32(obj_s, obj_e, "id", 0u);
    (void)extract_span_str(obj_s, obj_e, "role", cur.role, sizeof(cur.role));
    char raw_lbl[64] = "";
    (void)extract_span_str(obj_s, obj_e, "label", raw_lbl, sizeof(raw_lbl));
    clean_label_segment(raw_lbl, cur.label, sizeof(cur.label));

    if (depth < 64) stack[depth] = cur;
    int ndepth = (depth < 64) ? (depth + 1) : 64;

    if (cur.id == target_id) {
        *out_depth = ndepth;
        return true;
    }

    const char *ch = json_find_key_in_span(obj_s, obj_e, "children");
    if (ch && *ch == '[') {
        const char *cp = ch + 1;
        while (cp < obj_e) {
            while (cp < obj_e && (isspace((unsigned char)*cp) || *cp == ',')) cp++;
            if (cp >= obj_e || *cp == ']') break;
            if (*cp != '{') break;
            const char *after = cp;
            if (tree_find_path_rec(cp, obj_e, target_id, stack, ndepth, out_depth, &after)) {
                return true;
            }
            if (after <= cp) break;
            cp = after;
        }
    }
    return false;
}

static bool query_node_semantic_path(const char *sock, uint32_t target_id,
                                     char *out, size_t cap) {
    if (out && cap > 0u) out[0] = '\0';
    if (!sock || !sock[0] || target_id == 0u || !out || cap < 8u) return false;
    char *tree = ctl_send_dyn(sock, "tree", NULL);
    if (!tree) return false;

    tree_anc_t stack[64];
    int depth = 0;
    bool found = tree_find_path_rec(tree, tree + strlen(tree), target_id, stack, 0, &depth, NULL);
    free(tree);
    if (!found || depth <= 0) return false;

    /* Filter to meaningful semantic ancestors + always include target leaf */
    int kept[64];
    int nkept = 0;
    for (int i = 0; i < depth; i++) {
        bool is_leaf = (i == depth - 1);
        const char *r = stack[i].role;
        bool noisy = (!r[0] || strcmp(r, "none") == 0 || strcmp(r, "generic") == 0 ||
                      strcmp(r, "window") == 0 || strcmp(r, "document") == 0);
        if (is_leaf || !noisy || stack[i].label[0]) {
            kept[nkept++] = i;
        }
    }
    int start = (nkept > 5) ? (nkept - 5) : 0;
    size_t pos = 0u;
    for (int k = start; k < nkept; k++) {
        const tree_anc_t *a = &stack[kept[k]];
        char role_cap[28];
        const char *r = a->role[0] ? a->role : "Node";
        snprintf(role_cap, sizeof(role_cap), "%s", r);
        role_cap[0] = (char)toupper((unsigned char)role_cap[0]);

        char seg[80];
        if (a->label[0]) {
            snprintf(seg, sizeof(seg), "%.24s(%.36s)", role_cap, a->label);
        } else if (kept[k] == depth - 1) {
            snprintf(seg, sizeof(seg), "%.24s(#%u)", role_cap, a->id);
        } else {
            snprintf(seg, sizeof(seg), "%.24s", role_cap);
        }
        int w = snprintf(out + pos, cap - pos, "%s%s", (pos > 0u) ? " > " : "", seg);
        if (w <= 0 || pos + (size_t)w >= cap) break;
        pos += (size_t)w;
    }
    return pos > 0u;
}

/* ==================== Defect Recording & Failure Filmstrips ==================== */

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
    while (pos > 1u && out[pos - 1u] == '_') pos--;
    if (pos == 0u) snprintf(out, cap, "route");
    else out[pos] = '\0';
}

static void record_defect_ex(route_result_t *res, const char *sock, const char *sdir,
                             const char *slug, const char *wcag_sc, const char *rule,
                             const char *control, uint32_t target_node_id,
                             bool has_metrics, double measured, double required,
                             const char *const *steps, int nsteps,
                             const char *message) {
    if (!res || res->defect_count >= MAX_DEFECTS) return;
    /* Deduplicate exact (rule, control, message) on same route */
    for (int i = 0; i < res->defect_count; i++) {
        if (strcmp(res->defects[i].rule, rule ? rule : "") == 0 &&
            strcmp(res->defects[i].control, control ? control : "") == 0 &&
            strcmp(res->defects[i].message, message ? message : "") == 0) {
            return;
        }
    }
    explore_defect_t *d = &res->defects[res->defect_count++];
    memset(d, 0, sizeof(*d));
    memcpy(d->route, res->route, sizeof(d->route));
    d->route[sizeof(d->route) - 1u] = '\0';
    snprintf(d->wcag_sc, sizeof(d->wcag_sc), "%.31s", wcag_sc ? wcag_sc : "2.1.1");
    snprintf(d->rule, sizeof(d->rule), "%.63s", rule ? rule : "EXPLORE_FAIL");
    snprintf(d->control, sizeof(d->control), "%.127s", control ? control : "<route>");
    d->has_metrics = has_metrics;
    d->measured    = measured;
    d->required    = required;
    snprintf(d->message, sizeof(d->message), "%.255s", message ? message : "");
    if (!query_node_semantic_path(sock, target_node_id, d->path, sizeof(d->path))) {
        char ptmp[256];
        snprintf(ptmp, sizeof(ptmp), "Route(%.80s) > %.120s",
                 d->route, d->control);
        memcpy(d->path, ptmp, sizeof(d->path));
    }
    d->repro_count = 0;
    for (int i = 0; i < nsteps && i < MAX_REPRO_STEPS; i++) {
        if (steps[i] && steps[i][0]) {
            snprintf(d->repro_steps[d->repro_count++], 128u, "%.127s", steps[i]);
        }
    }
    if (sdir && sdir[0] && sock && sock[0]) {
        (void)mkdir(sdir, 0755);
        char rslug[32];
        sanitize_slug(rule, rslug, sizeof(rslug));
        snprintf(d->screenshot, sizeof(d->screenshot), "%.200s/%.40s_d%02d_%.24s.png",
                 sdir, slug, res->defect_count, rslug);
        char cmd[512], resp[512];
        snprintf(cmd, sizeof(cmd), "screenshot %s", d->screenshot);
        if (!ctl_send(sock, cmd, resp, sizeof(resp)) || !strstr(resp, "\"ok\":true")) {
            d->screenshot[0] = '\0';
        }
    }
}

static void record_defect(route_result_t *res, const char *sock, const char *sdir,
                          const char *slug, const char *wcag_sc, const char *rule,
                          const char *control, const char *const *steps, int nsteps,
                          const char *message) {
    record_defect_ex(res, sock, sdir, slug, wcag_sc, rule, control, 0u,
                     false, 0.0, 0.0, steps, nsteps, message);
}

/* ==================== Stateful UI Explorer Phases ==================== */

static bool control_should_skip(const locator_t *loc) {
    if (loc->disabled) return true;
    /* Skip destructive app-exit buttons only */
    if (loc->label[0]) {
        if (strcmp(loc->label, "Quit") == 0 || strcmp(loc->label, "Exit") == 0 ||
            strcmp(loc->label, "Close Window") == 0) {
            return true;
        }
    }
    return false;
}

static bool label_hints_overlay(const char *lbl) {
    if (!lbl || !lbl[0]) return false;
    return str_icontains(lbl, "modal") || str_icontains(lbl, "drawer") ||
           str_icontains(lbl, "popover") || str_icontains(lbl, "menu") ||
           str_icontains(lbl, "palette") || str_icontains(lbl, "hints") ||
           str_icontains(lbl, "inspector") || str_icontains(lbl, "themes") ||
           str_icontains(lbl, "theme") || str_icontains(lbl, "dialog") ||
           str_icontains(lbl, "preset");
}

static void restore_clean_route(const char *sock, const char *init_route, bool init_dark, bool has_routing) {
    char resp[512];
    for (int e = 0; e < 3; e++) {
        focus_snap_t f;
        if (!query_focus(sock, &f) || f.focus_trap_root == 0u) break;
        (void)ctl_send(sock, "key Escape", resp, sizeof(resp));
    }
    /* Dismiss active Element Inspector (global pointer-intercept mode with no focus_trap_root) */
    if (ctl_send(sock, "inspect", resp, sizeof(resp)) && strstr(resp, "\"enabled\":true") != NULL) {
        (void)ctl_send(sock, "key Escape", resp, sizeof(resp));
    }
    if (has_routing && init_route && init_route[0]) {
        char cur_r[256] = "";
        if (query_route(sock, cur_r, sizeof(cur_r)) && strcmp(cur_r, init_route) != 0) {
            char cmd[320];
            snprintf(cmd, sizeof(cmd), "route \"%s\"", init_route);
            (void)ctl_send(sock, cmd, resp, sizeof(resp));
        }
    }
    bool cur_dark = init_dark;
    if (query_state_dark(sock, &cur_dark) && cur_dark != init_dark) {
        (void)ctl_send(sock, init_dark ? "theme dark" : "theme light", resp, sizeof(resp));
    }
    (void)ctl_send(sock, "scroll-top", resp, sizeof(resp));
}

#include "igni_check_dynamic.h"
#include "igni_audit_pixels.h"

static void explore_run_phases(const char *sock, const char *sdir, const char *slug,
                               int route_idx, bool capture_overlays,
                               bool baseline_dark, bool has_routing, const char *init_route,
                               route_result_t *res) {
    char resp[1024];
    char rstep0[128];
    snprintf(rstep0, sizeof(rstep0), "route %.115s", res->route);

    /* ── Phase 2: Automated Full Keyboard Walk (Tab & Shift+Tab, Pipelined) ── */
    restore_clean_route(sock, init_route, baseline_dark, has_routing);
    locator_list_t inter0;
    (void)query_locators(sock, "interactive", &inter0);
    int n_enabled = 0;
    for (int i = 0; i < inter0.count; i++) {
        if (!inter0.items[i].disabled) n_enabled++;
    }

    focus_snap_t prev_f;
    (void)query_focus(sock, &prev_f);
    int max_steps = n_enabled + 8;
    if (max_steps < 64) max_steps = 64;
    if (max_steps > 256) max_steps = 256;

    uint32_t visited[512];
    int vcount = 0;
    bool cycle_closed = false;
    bool tab_stalled  = false;

    /* Overlap [key Tab, focus, audit] with next step before draining audit so server
     * stays inside its ctl_fd accept() loop with 0 intermediate Vulkan renders! */
    int p_tab = -1, p_foc = -1, p_aud = -1;
    if (max_steps > 0) {
        p_tab = ctl_open_write(sock, "key Tab");
        p_foc = ctl_open_write(sock, "focus");
        p_aud = ctl_open_write(sock, "audit");
    }

    for (int step = 0; step < max_steps; step++) {
        char *b_tab = ctl_read_dyn_close(p_tab, NULL);
        free(b_tab);
        char *b_foc = ctl_read_dyn_close(p_foc, NULL);
        p_tab = -1; p_foc = -1;
        if (!b_foc) {
            free(ctl_read_dyn_close(p_aud, NULL));
            p_aud = -1;
            break;
        }
        focus_snap_t cur_f;
        parse_focus_json(b_foc, &cur_f);
        free(b_foc);

        char ctrl[128];
        snprintf(ctrl, sizeof(ctrl), "%.80s (%.24s#%u)",
                 cur_f.label[0] ? cur_f.label : "<none>",
                 cur_f.role[0] ? cur_f.role : "none", cur_f.id);

        bool will_stop = false;
        bool stall_none = false;
        bool stall_same = false;
        bool is_close   = false;
        bool is_subloop = false;

        if (n_enabled > 0) {
            if (cur_f.id == 0u) {
                stall_none = true;
                will_stop = true;
            } else {
                bool kbd_entered = (!prev_f.keyboard_mode && cur_f.keyboard_mode);
                if (n_enabled > 1 && cur_f.id == prev_f.id && !kbd_entered) {
                    stall_same = true;
                    will_stop = true;
                }
            }
        }
        if (!will_stop) {
            if (vcount > 0 && cur_f.id == visited[0]) {
                is_close = true;
                will_stop = true;
            } else {
                int seen_at = -1;
                for (int j = 0; j < vcount; j++) {
                    if (visited[j] == cur_f.id) { seen_at = j; break; }
                }
                if (seen_at > 0 && !cur_f.is_modal) {
                    is_subloop = true;
                    will_stop = true;
                }
            }
        }

        /* Pre-queue next step BEFORE reading p_aud so server keeps draining backlog! */
        int n_tab = -1, n_foc = -1, n_aud = -1;
        if (!will_stop && step + 1 < max_steps) {
            n_tab = ctl_open_write(sock, "key Tab");
            n_foc = ctl_open_write(sock, "focus");
            n_aud = ctl_open_write(sock, "audit");
        }

        char *b_aud = ctl_read_dyn_close(p_aud, NULL);
        p_aud = -1;
        audit_snap_t aud;
        memset(&aud, 0, sizeof(aud));
        bool got_aud = (b_aud != NULL);
        if (b_aud) {
            parse_audit_json(b_aud, &aud);
            free(b_aud);
        }

        if (stall_none) {
            char s1[128], msg[256];
            snprintf(s1, sizeof(s1), "key Tab (step %d)", step + 1);
            snprintf(msg, sizeof(msg),
                     "Tab step %d produced no focused node (id=0) despite %d interactive controls",
                     step + 1, n_enabled);
            const char *st[] = { rstep0, s1 };
            record_defect(res, sock, sdir, slug, "2.1.1", "TAB_SILENT_STALL", ctrl, st, 2, msg);
            tab_stalled = true;
            break;
        }
        if (stall_same) {
            char s1[128], msg[256];
            snprintf(s1, sizeof(s1), "key Tab (step %d)", step + 1);
            snprintf(msg, sizeof(msg),
                     "Tab step %d silently stalled on '%s' (id=%u unchanged, keyboard_mode=%s)",
                     step + 1, cur_f.label, cur_f.id, cur_f.keyboard_mode ? "true" : "false");
            const char *st[] = { rstep0, s1 };
            record_defect(res, sock, sdir, slug, "2.1.1", "TAB_SILENT_STALL", ctrl, st, 2, msg);
            tab_stalled = true;
            break;
        }

        /* Live audit while focused/scrolled (catches FOCUS_OBSCURED, FOCUS_OUT_OF_VIEW, overflow) */
        if (got_aud && !aud.ok) {
            /* If we pre-queued next Tab and need an exact screenshot, step back once first */
            if (n_tab >= 0 && sdir && sdir[0]) {
                free(ctl_read_dyn_close(n_tab, NULL));
                free(ctl_read_dyn_close(n_foc, NULL));
                free(ctl_read_dyn_close(n_aud, NULL));
                n_tab = n_foc = n_aud = -1;
                (void)ctl_send(sock, "key Shift+Tab", resp, sizeof(resp));
            }
            char s1[128], msg[256];
            snprintf(s1, sizeof(s1), "key Tab (x%d -> %.80s)", step + 1, cur_f.label);
            snprintf(msg, sizeof(msg), "Audit failed on focused '%.48s': %.32s (%.120s)",
                     cur_f.label, aud.first_code, aud.first_detail);
            const char *st[] = { rstep0, s1 };
            record_defect_ex(res, sock, sdir, slug, audit_code_to_wcag_sc(aud.first_code),
                             aud.first_code[0] ? aud.first_code : "LIVE_STATE_AUDIT",
                             ctrl, aud.first_node ? aud.first_node : cur_f.id,
                             aud.has_metrics, aud.first_measured, aud.first_required,
                             st, 2, msg);
            if (!will_stop && step + 1 < max_steps && n_tab < 0) {
                n_tab = ctl_open_write(sock, "key Tab");
                n_foc = ctl_open_write(sock, "focus");
                n_aud = ctl_open_write(sock, "audit");
            }
        }

        if (is_close) {
            cycle_closed = true;
            if (vcount <= 2 && n_enabled >= 4 && !cur_f.is_modal) {
                char s1[128], msg[256];
                snprintf(s1, sizeof(s1), "key Tab (x%d)", step + 1);
                snprintf(msg, sizeof(msg),
                         "Keyboard trap: Tab cycled over only %d node(s) while %d visible focusables exist outside a modal",
                         vcount, n_enabled);
                const char *st[] = { rstep0, s1 };
                record_defect(res, sock, sdir, slug, "2.1.2", "KEYBOARD_TRAP", ctrl, st, 2, msg);
            }
            break;
        }
        if (is_subloop) {
            char s1[128], msg[256];
            snprintf(s1, sizeof(s1), "key Tab (x%d)", step + 1);
            snprintf(msg, sizeof(msg),
                     "Keyboard trap: Tab entered a sub-loop at '%s' (visited %d of %d) without closing full cycle",
                     cur_f.label, vcount, n_enabled);
            const char *st[] = { rstep0, s1 };
            record_defect(res, sock, sdir, slug, "2.1.2", "KEYBOARD_TRAP", ctrl, st, 2, msg);
            tab_stalled = true;
            break;
        }

        if (vcount < 512) visited[vcount++] = cur_f.id;
        prev_f = cur_f;
        p_tab = n_tab; p_foc = n_foc; p_aud = n_aud;
    }
    if (p_tab >= 0) free(ctl_read_dyn_close(p_tab, NULL));
    if (p_foc >= 0) free(ctl_read_dyn_close(p_foc, NULL));
    if (p_aud >= 0) free(ctl_read_dyn_close(p_aud, NULL));

    bool hit_large_page_cap = (n_enabled > max_steps && vcount >= max_steps);
    if (n_enabled > 1 && !cycle_closed && !tab_stalled && !hit_large_page_cap) {
        char s1[128], msg[256];
        snprintf(s1, sizeof(s1), "key Tab (x%d)", max_steps);
        snprintf(msg, sizeof(msg),
                 "Tab walk did not close cycle within %d steps (visited=%d, interactive=%d)",
                 max_steps, vcount, n_enabled);
        const char *st[] = { rstep0, s1 };
        record_defect(res, sock, sdir, slug, "2.1.2", "KEYBOARD_TRAP", "<route>", st, 2, msg);
    }
    res->tab_visited = vcount;

    /* Reverse Shift+Tab check (pipelined sliding window of 3 pairs) */
    if (vcount >= 2 && !tab_stalled) {
        focus_snap_t rp;
        (void)query_focus(sock, &rp);
        int rev_n = vcount < 8 ? vcount : 8;
        int st_fds[16];
        int sent_r = 0, recvd_r = 0;
        bool rev_failed = false;
        while (recvd_r < rev_n) {
            while (!rev_failed && sent_r < rev_n && (sent_r - recvd_r) < 3) {
                st_fds[sent_r * 2 + 0] = ctl_open_write(sock, "key Shift+Tab");
                st_fds[sent_r * 2 + 1] = ctl_open_write(sock, "focus");
                sent_r++;
            }
            if (recvd_r >= sent_r) break;
            free(ctl_read_dyn_close(st_fds[recvd_r * 2 + 0], NULL));
            char *bf = ctl_read_dyn_close(st_fds[recvd_r * 2 + 1], NULL);
            if (!bf) { recvd_r++; break; }
            focus_snap_t rc;
            parse_focus_json(bf, &rc);
            free(bf);
            if (!rev_failed && (rc.id == 0u || rc.id == rp.id)) {
                char ctrl[128], s1[128], msg[256];
                snprintf(ctrl, sizeof(ctrl), "%.80s (%.24s#%u)", rc.label, rc.role, rc.id);
                snprintf(s1, sizeof(s1), "key Shift+Tab (step %d)", recvd_r + 1);
                snprintf(msg, sizeof(msg), "Shift+Tab stalled on '%s' (id=%u)", rc.label, rc.id);
                const char *st[] = { rstep0, s1 };
                record_defect(res, sock, sdir, slug, "2.4.3", "SHIFT_TAB_STALL", ctrl, st, 2, msg);
                rev_failed = true;
            }
            rp = rc;
            recvd_r++;
        }
        for (int i = recvd_r; i < sent_r; i++) {
            free(ctl_read_dyn_close(st_fds[i * 2 + 0], NULL));
            free(ctl_read_dyn_close(st_fds[i * 2 + 1], NULL));
        }
    }

    /* ── Phase 3: Context-Aware Focus Anchor Check (WCAG 2.4.3) ─────────────── */
    restore_clean_route(sock, init_route, baseline_dark, has_routing);
    locator_list_t all_locs;
    (void)query_locators(sock, "all", &all_locs);
    uint32_t first_foc_id = (vcount > 0) ? visited[0] : (inter0.count > 0 ? inter0.items[0].id : 0u);

    if (first_foc_id != 0u && all_locs.vp_h > 100.0f) {
        for (int i = 0; i < all_locs.count; i++) {
            const locator_t *a = &all_locs.items[i];
            if (a->interactive || !a->in_viewport) continue;
            if (a->w < 40.0f || a->h < 12.0f) continue;
            if (a->y < all_locs.vp_h * 0.28f || a->y + a->h > all_locs.vp_h - 12.0f) continue;
            if (strcmp(a->role, "text") != 0 && strcmp(a->role, "heading") != 0) continue;

            float cx = a->x + a->w * 0.5f;
            float cy = a->y + a->h * 0.5f;

            /* Ensure click point does not land inside any interactive node or transient tooltip/status overlay */
            bool hits_inter = false;
            for (int j = 0; j < inter0.count; j++) {
                const locator_t *it = &inter0.items[j];
                if (cx >= it->x - 2.0f && cx <= it->x + it->w + 2.0f &&
                    cy >= it->y - 2.0f && cy <= it->y + it->h + 2.0f) {
                    hits_inter = true;
                    break;
                }
            }
            if (!hits_inter) {
                for (int j = 0; j < all_locs.count; j++) {
                    const locator_t *ov = &all_locs.items[j];
                    if (strcmp(ov->role, "tooltip") != 0 && strcmp(ov->role, "status") != 0) continue;
                    if (cx >= ov->x - 2.0f && cx <= ov->x + ov->w + 2.0f &&
                        cy >= ov->y - 2.0f && cy <= ov->y + ov->h + 2.0f) {
                        hits_inter = true;
                        break;
                    }
                }
            }
            if (hits_inter) continue;

            /* Ensure there is at least one visible enabled focusable AFTER this anchor */
            bool has_after = false;
            for (int j = 0; j < inter0.count; j++) {
                const locator_t *it = &inter0.items[j];
                if (!it->disabled && it->id != first_foc_id && it->y >= a->y - 4.0f) {
                    has_after = true;
                    break;
                }
            }
            if (!has_after) continue;

            char ccmd[96];
            snprintf(ccmd, sizeof(ccmd), "click %.1f %.1f", (double)cx, (double)cy);
            (void)ctl_send(sock, ccmd, resp, sizeof(resp));
            focus_snap_t f_clk;
            (void)query_focus(sock, &f_clk);
            if (f_clk.id != 0u) continue; /* accidentally hit a focusable ancestor */

            (void)ctl_send(sock, "key Tab", resp, sizeof(resp));
            focus_snap_t f_tab;
            (void)query_focus(sock, &f_tab);
            if (f_tab.id == 0u) {
                char s1[128], msg[256];
                snprintf(s1, sizeof(s1), "click %.0f %.0f ('%.48s'); key Tab", (double)cx, (double)cy, a->label);
                snprintf(msg, sizeof(msg), "Tab after clicking non-focusable '%s' failed to focus any control", a->label);
                const char *st[] = { rstep0, s1 };
                record_defect(res, sock, sdir, slug, "2.1.1", "TAB_SILENT_STALL", a->label, st, 2, msg);
            } else if (f_tab.id == first_foc_id && f_tab.y + 80.0f < a->y) {
                char s1[128], s2[128], msg[256];
                snprintf(s1, sizeof(s1), "click %.0f %.0f ('%.48s')", (double)cx, (double)cy, a->label);
                snprintf(s2, sizeof(s2), "key Tab -> focused '%.48s' at y=%.0f", f_tab.label, (double)f_tab.y);
                snprintf(msg, sizeof(msg),
                         "Clicking non-focusable '%.48s' (y=%.0f) then Tab unconditionally snapped back to top element #0 '%.48s' (y=%.0f)",
                         a->label, (double)a->y, f_tab.label, (double)f_tab.y);
                const char *st[] = { rstep0, s1, s2 };
                record_defect(res, sock, sdir, slug, "2.4.3", "CONTEXT_FOCUS_RESET", a->label, st, 3, msg);
            }
            break; /* tested one clean lower/mid non-focusable anchor */
        }
    }

    /* ── Phase 3B: Mechanical Readable Text Selection Check ─────────────────── */
    {
        restore_clean_route(sock, init_route, baseline_dark, has_routing);
        int checked_sel = 0;
        uint32_t tested_ids[2] = { 0u, 0u };
        for (int pass = 0; pass < 2 && checked_sel < 2; pass++) {
            /* Pass 0 prefers nodes below sticky header (y >= 64); pass 1 allows y >= 8 */
            float min_y = (pass == 0) ? 64.0f : 8.0f;
            for (int i = 0; i < all_locs.count && checked_sel < 2; i++) {
                const locator_t *t = &all_locs.items[i];
                if (t->interactive || !t->in_viewport) continue;
                if (t->id == tested_ids[0] || t->id == tested_ids[1]) continue;
                if (strcmp(t->role, "text") != 0 && strcmp(t->role, "heading") != 0) continue;
                if (strcmp(t->cursor, "text") != 0) continue; /* skip non-selectable badges/chips */
                const char *src_txt = t->text[0] ? t->text : t->label;
                if (strlen(src_txt) < 8u) continue;
                if (t->w < 32.0f || t->h < 10.0f) continue;

                float cx = t->x + t->w * 0.5f;
                float cy = t->y + t->h * 0.5f;
                if (t->y < min_y || cx < 8.0f || cx > all_locs.vp_w - 8.0f ||
                    cy < min_y || cy > all_locs.vp_h - 8.0f) {
                    continue;
                }

                /* Ensure double-click center does not overlap any interactive node */
                bool hits_inter = false;
                for (int j = 0; j < inter0.count; j++) {
                    const locator_t *it = &inter0.items[j];
                    if (cx >= it->x - 2.0f && cx <= it->x + it->w + 2.0f &&
                        cy >= it->y - 2.0f && cy <= it->y + it->h + 2.0f) {
                        hits_inter = true;
                        break;
                    }
                }
                if (hits_inter) continue;

                tested_ids[checked_sel++] = t->id;
                char dcmd[96];
                snprintf(dcmd, sizeof(dcmd), "dblclick %.1f %.1f", (double)cx, (double)cy);
                int f_cs = ctl_open_write(sock, "clipboard-set \"\"");
                int f_dc = ctl_open_write(sock, dcmd);
                int f_cc = ctl_open_write(sock, "key Ctrl+C");
                int f_cb = ctl_open_write(sock, "clipboard");
                free(ctl_read_dyn_close(f_cs, NULL));
                free(ctl_read_dyn_close(f_dc, NULL));
                free(ctl_read_dyn_close(f_cc, NULL));
                char *clip_dyn = ctl_read_dyn_close(f_cb, NULL);
                char copied[512] = "";
                if (!clip_dyn ||
                    !extract_json_str(clip_dyn, "text", copied, sizeof(copied)) ||
                    copied[0] == '\0') {
                    char ctrl[128], s1[128], msg[256];
                    snprintf(ctrl, sizeof(ctrl), "%.80s (%.24s#%u)", src_txt, t->role, t->id);
                    snprintf(s1, sizeof(s1), "dblclick %.1f %.1f; key Ctrl+C", (double)cx, (double)cy);
                    snprintf(msg, sizeof(msg),
                             "Readable text node '%.64s' failed to highlight/copy on double-click + Ctrl+C (clipboard empty)",
                             src_txt);
                    const char *st[] = { rstep0, "clipboard-set \"\"", s1, "clipboard" };
                    record_defect_ex(res, sock, sdir, slug, "1.4.4", "TEXT_SELECT_BROKEN",
                                     ctrl, t->id, false, 0.0, 0.0, st, 4, msg);
                }
                free(clip_dyn);
            }
        }
    }
    locator_list_free(&all_locs);

    /* ── Phase 4: Exhaustive Click-Every-Control & Mouse->Keyboard Handoffs ── */
    restore_clean_route(sock, init_route, baseline_dark, has_routing);
    locator_list_t targets;
    (void)query_locators(sock, "interactive", &targets);

    locator_list_t cached_locs;
    memset(&cached_locs, 0, sizeof(cached_locs));
    bool have_cached_locs = false;
    bool need_restore = false;

    for (int k = 0; k < targets.count; k++) {
        const locator_t *L = &targets.items[k];
        if (control_should_skip(L)) continue;

        if (need_restore) {
            restore_clean_route(sock, init_route, baseline_dark, has_routing);
            have_cached_locs = false;
            need_restore = false;
        }

        locator_list_t before_locs;
        if (have_cached_locs) {
            before_locs = cached_locs;
            memset(&cached_locs, 0, sizeof(cached_locs));
            have_cached_locs = false;
        } else {
            (void)query_locators(sock, "interactive", &before_locs);
        }
        uint32_t live_id = locator_find_matching_id(&before_locs, L);
        if (live_id == 0u) {
            locator_list_free(&before_locs);
            continue;
        }

        char ctrl_name[128];
        snprintf(ctrl_name, sizeof(ctrl_name), "%.80s (%.24s#%u)",
                 L->label[0] ? L->label : "<unlabeled>", L->role, live_id);
        char click_step[128];
        snprintf(click_step, sizeof(click_step), "click-id %u ('%.60s')", live_id, L->label);

        char ccmd[96];
        snprintf(ccmd, sizeof(ccmd), "click-id %u", live_id);

        /* Pipeline [click-id, audit, route, focus, locators interactive] in 1 burst! */
        int f_clk = ctl_open_write(sock, ccmd);
        int f_aud = ctl_open_write(sock, "audit");
        int f_rte = ctl_open_write(sock, "route");
        int f_foc = ctl_open_write(sock, "focus");
        int f_loc = ctl_open_write(sock, "locators interactive");

        char *b_clk = ctl_read_dyn_close(f_clk, NULL);
        char *b_aud = ctl_read_dyn_close(f_aud, NULL);
        char *b_rte = ctl_read_dyn_close(f_rte, NULL);
        char *b_foc = ctl_read_dyn_close(f_foc, NULL);
        char *b_loc = ctl_read_dyn_close(f_loc, NULL);

        bool clk_ok = (b_clk != NULL && strstr(b_clk, "\"ok\":true") != NULL);
        free(b_clk);
        if (!clk_ok) {
            free(b_aud); free(b_rte); free(b_foc); free(b_loc);
            locator_list_free(&before_locs);
            need_restore = true;
            continue;
        }
        res->controls_tested++;

        /* Live-state audit right after clicking control */
        if (b_aud) {
            audit_snap_t aud_live;
            parse_audit_json(b_aud, &aud_live);
            if (!aud_live.ok) {
                char msg[256];
                snprintf(msg, sizeof(msg), "Live-state audit failed after clicking '%.48s': %.32s (%.110s)",
                         L->label, aud_live.first_code, aud_live.first_detail);
                const char *st[] = { rstep0, click_step, "audit" };
                record_defect_ex(res, sock, sdir, slug, audit_code_to_wcag_sc(aud_live.first_code),
                                 aud_live.first_code[0] ? aud_live.first_code : "LIVE_STATE_AUDIT",
                                 ctrl_name, aud_live.first_node ? aud_live.first_node : live_id,
                                 aud_live.has_metrics, aud_live.first_measured, aud_live.first_required,
                                 st, 3, msg);
            }
            free(b_aud);
        }

        char after_r[256] = "";
        if (b_rte) {
            (void)extract_json_str(b_rte, "route", after_r, sizeof(after_r));
            free(b_rte);
        }
        bool same_route = (!has_routing || strcmp(init_route, after_r) == 0);

        focus_snap_t f0;
        memset(&f0, 0, sizeof(f0));
        if (b_foc) { parse_focus_json(b_foc, &f0); free(b_foc); }

        locator_list_t after_locs;
        memset(&after_locs, 0, sizeof(after_locs));
        if (b_loc) { parse_locators_json(b_loc, &after_locs); free(b_loc); }

        /* Collect newly-appeared interactive controls */
        uint32_t new_ids[256];
        int new_count = 0;
        bool has_new_overlay_role = false;
        for (int i = 0; i < after_locs.count; i++) {
            const locator_t *al = &after_locs.items[i];
            if (al->disabled) continue;
            if (!locator_list_has_id(&before_locs, al->id)) {
                if (new_count < 256) new_ids[new_count++] = al->id;
                if (strcmp(al->role, "dialog") == 0 || strcmp(al->role, "menu") == 0 ||
                    strcmp(al->role, "menuitem") == 0) {
                    has_new_overlay_role = true;
                }
            }
        }

        bool is_overlay = (f0.focus_trap_root != 0u) ||
                          (same_route && (has_new_overlay_role ||
                                          (strcmp(L->role, "combobox") == 0 && new_count > 0) ||
                                          (strcmp(L->role, "tab") != 0 &&
                                           label_hints_overlay(L->label) && new_count > 0)));

        if (is_overlay) {
            res->overlays_tested++;
            bool is_true_modal = f0.is_modal;

            /* 0. Automatic Opened-Overlay PNG Capture (right while freshly opened!) */
            int captured_ov_idx = -1;
            int defects_before_ov = res->defect_count;
            if (capture_overlays && sdir && sdir[0] &&
                res->overlay_capture_count < MAX_ROUTE_OVERLAYS) {
                const char *ov_lbl = L->label[0] ? L->label : L->role;
                bool dup_lbl = false;
                for (int oi = 0; oi < res->overlay_capture_count; oi++) {
                    if (strcmp(res->overlays[oi].label, ov_lbl) == 0) {
                        dup_lbl = true;
                        break;
                    }
                }
                if (!dup_lbl) {
                    (void)mkdir(sdir, 0755);
                    char lslug[48];
                    sanitize_slug(ov_lbl, lslug, sizeof(lslug));
                    overlay_capture_t *ov = &res->overlays[res->overlay_capture_count];
                    memset(ov, 0, sizeof(*ov));
                    memcpy(ov->route, res->route, sizeof(ov->route));
                    ov->route[sizeof(ov->route) - 1u] = '\0';
                    snprintf(ov->label, sizeof(ov->label), "%.95s", ov_lbl);
                    snprintf(ov->path, sizeof(ov->path), "%.200s/_ov_r%02d_%02d_%.40s.png",
                             sdir, route_idx, res->overlay_capture_count + 1, lslug);
                    char scmd[512], sresp[512];
                    snprintf(scmd, sizeof(scmd), "screenshot %s", ov->path);
                    if (ctl_send(sock, scmd, sresp, sizeof(sresp)) && strstr(sresp, "\"ok\":true")) {
                        ov->ok = true;
                        captured_ov_idx = res->overlay_capture_count++;
                    } else {
                        ov->path[0] = '\0';
                    }
                }
            }

            /* 1. Immediate Mouse-Open -> Tab Handoff Check (lazy frame-hash only if !keyboard_mode) */
            char h0[64] = "", h1[64] = "";
            if (!f0.keyboard_mode) (void)query_frame_hash(sock, h0, sizeof(h0));
            int ft1 = ctl_open_write(sock, "key Tab");
            int ff1 = ctl_open_write(sock, "focus");
            free(ctl_read_dyn_close(ft1, NULL));
            char *bf1 = ctl_read_dyn_close(ff1, NULL);
            focus_snap_t f1;
            memset(&f1, 0, sizeof(f1));
            if (bf1) { parse_focus_json(bf1, &f1); free(bf1); }

            bool moved = (f1.id != 0u && f1.id != f0.id);
            bool visible_kbd_entry = false;
            if (!moved && !f0.keyboard_mode && f1.keyboard_mode) {
                (void)query_frame_hash(sock, h1, sizeof(h1));
                visible_kbd_entry = (h0[0] && h1[0] && strcmp(h0, h1) != 0);
            }
            if (!moved && !visible_kbd_entry) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "Mouse-open -> Tab handoff stalled on overlay opened by '%.48s': "
                         "focus stayed on id=%u ('%.40s'), kbd %s->%s, frame_changed=%s",
                         L->label, f1.id, f1.label,
                         f0.keyboard_mode ? "true" : "false",
                         f1.keyboard_mode ? "true" : "false",
                         (h0[0] && h1[0] && strcmp(h0, h1) != 0) ? "true" : "false");
                const char *st[] = { rstep0, click_step, "key Tab" };
                record_defect(res, sock, sdir, slug, "2.1.1", "OVERLAY_TAB_STALL",
                              ctrl_name, st, 3, msg);
            }

            /* 2. Repeated Tab cycling inside overlay (pipelined + zero wasted frame-hashes!) */
            int max_ov_tabs = (new_count > 0 ? new_count : 4) + 3;
            if (max_ov_tabs > 24) max_ov_tabs = 24;
            focus_snap_t fp = f1;
            bool escaped_to_bg = false;
            bool ov_stalled    = false;
            bool visual_nav_ok = false;

            /* Check if initial Tab already exited a non-modal overlay (e.g. Select) */
            if (f1.focus_trap_root == 0u && locator_list_has_id(&before_locs, f1.id)) {
                bool in_new = false;
                for (int ni = 0; ni < new_count; ni++) {
                    if (new_ids[ni] == f1.id) { in_new = true; break; }
                }
                if (!in_new) escaped_to_bg = true;
            }

            for (int t = 0; t < max_ov_tabs; t++) {
                /* Check if overlay is still open (only need locators query if focus_trap_root == 0) */
                if (fp.focus_trap_root == 0u) {
                    locator_list_t cur_locs;
                    (void)query_locators(sock, "interactive", &cur_locs);
                    bool any_new_alive = false;
                    for (int ni = 0; ni < new_count; ni++) {
                        if (locator_list_has_id(&cur_locs, new_ids[ni])) { any_new_alive = true; break; }
                    }
                    locator_list_free(&cur_locs);
                    if (!any_new_alive) break;
                }

                int f_ot = ctl_open_write(sock, "key Tab");
                int f_of = ctl_open_write(sock, "focus");
                int f_oa = ctl_open_write(sock, "audit");
                free(ctl_read_dyn_close(f_ot, NULL));
                char *b_of = ctl_read_dyn_close(f_of, NULL);
                char *b_oa = ctl_read_dyn_close(f_oa, NULL);

                focus_snap_t fc;
                memset(&fc, 0, sizeof(fc));
                if (b_of) { parse_focus_json(b_of, &fc); free(b_of); }

                if (b_oa) {
                    audit_snap_t aud_ov;
                    parse_audit_json(b_oa, &aud_ov);
                    free(b_oa);
                    if (!aud_ov.ok) {
                        char tstep[64], msg[256];
                        snprintf(tstep, sizeof(tstep), "key Tab (x%d)", t + 2);
                        snprintf(msg, sizeof(msg),
                                 "Audit failed while Tabbing inside overlay '%.36s' on '%.32s': %.32s (%.96s)",
                                 L->label, fc.label, aud_ov.first_code, aud_ov.first_detail);
                        const char *st[] = { rstep0, click_step, tstep, "audit" };
                        record_defect_ex(res, sock, sdir, slug, audit_code_to_wcag_sc(aud_ov.first_code),
                                         aud_ov.first_code[0] ? aud_ov.first_code : "LIVE_STATE_AUDIT",
                                         ctrl_name, aud_ov.first_node ? aud_ov.first_node : fc.id,
                                         aud_ov.has_metrics, aud_ov.first_measured, aud_ov.first_required,
                                         st, 4, msg);
                    }
                }

                bool kbd_flip = (!fp.keyboard_mode && fc.keyboard_mode);
                if (new_count > 1 && (fc.id == 0u || (fc.id == fp.id && !kbd_flip))) {
                    bool visual_moved = visual_nav_ok && (fc.id != 0u && fc.id == fp.id);
                    if (!visual_moved && fc.id != 0u && fc.id == fp.id) {
                        /* Some overlays (Command Palette, Context Menu) keep focus on a single
                         * host node while moving active item highlight visually on Tab! */
                        char hb[64] = "", ha[64] = "";
                        int fh1 = ctl_open_write(sock, "frame-hash");
                        int fkt = ctl_open_write(sock, "key Tab");
                        int fh2 = ctl_open_write(sock, "frame-hash");
                        char *bh1 = ctl_read_dyn_close(fh1, NULL);
                        free(ctl_read_dyn_close(fkt, NULL));
                        char *bh2 = ctl_read_dyn_close(fh2, NULL);
                        if (bh1) { (void)extract_json_str(bh1, "hash", hb, sizeof(hb)); free(bh1); }
                        if (bh2) { (void)extract_json_str(bh2, "hash", ha, sizeof(ha)); free(bh2); }
                        if (hb[0] && ha[0] && strcmp(hb, ha) != 0) {
                            visual_moved = true;
                            visual_nav_ok = true;
                        }
                    }
                    if (!visual_moved) {
                        char tstep[64], msg[256];
                        snprintf(tstep, sizeof(tstep), "key Tab (x%d)", t + 2);
                        snprintf(msg, sizeof(msg),
                                 "Overlay opened by '%.48s' stalled on repeated Tab at '%.40s' (id=%u)",
                                 L->label, fc.label, fc.id);
                        const char *st[] = { rstep0, click_step, tstep };
                        record_defect(res, sock, sdir, slug, "2.1.2", "OVERLAY_TAB_STALL",
                                      ctrl_name, st, 3, msg);
                        ov_stalled = true;
                        break;
                    }
                }

                bool in_new = false;
                for (int ni = 0; ni < new_count; ni++) {
                    if (new_ids[ni] == fc.id) { in_new = true; break; }
                }
                if (!in_new && locator_list_has_id(&before_locs, fc.id)) {
                    if (is_true_modal) {
                        char tstep[64], msg[256];
                        snprintf(tstep, sizeof(tstep), "key Tab (x%d)", t + 2);
                        snprintf(msg, sizeof(msg),
                                 "True modal opened by '%.48s' leaked Tab focus to background control '%.48s'",
                                 L->label, fc.label);
                        const char *st[] = { rstep0, click_step, tstep };
                        record_defect(res, sock, sdir, slug, "2.4.3", "MODAL_TRAP_LEAK",
                                      ctrl_name, st, 3, msg);
                        break;
                    } else {
                        escaped_to_bg = true;
                    }
                }
                fp = fc;
            }

            /* Check if non-modal overlay permanently trapped Tab */
            bool still_open_post_tab = (fp.focus_trap_root != 0u);
            if (!still_open_post_tab) {
                locator_list_t post_tab_locs;
                (void)query_locators(sock, "interactive", &post_tab_locs);
                for (int ni = 0; ni < new_count && !still_open_post_tab; ni++) {
                    if (locator_list_has_id(&post_tab_locs, new_ids[ni])) still_open_post_tab = true;
                }
                locator_list_free(&post_tab_locs);
            }

            if (!is_true_modal && still_open_post_tab && !escaped_to_bg && !ov_stalled) {
                char tstep[64], msg[256];
                snprintf(tstep, sizeof(tstep), "key Tab (x%d)", max_ov_tabs + 1);
                snprintf(msg, sizeof(msg),
                         "Non-modal overlay opened by '%.48s' permanently traps Tab across %d presses (trap_root=%u)",
                         L->label, max_ov_tabs + 1, fp.focus_trap_root);
                const char *st[] = { rstep0, click_step, tstep };
                record_defect(res, sock, sdir, slug, "2.1.2", "OVERLAY_NONMODAL_TRAP",
                              ctrl_name, st, 3, msg);
            }

            /* 3. Shift+Tab reverse navigation inside overlay (if still open) */
            if (still_open_post_tab && !ov_stalled) {
                focus_snap_t sb = fp;
                int f_st = ctl_open_write(sock, "key Shift+Tab");
                int f_sf = ctl_open_write(sock, "focus");
                free(ctl_read_dyn_close(f_st, NULL));
                char *b_sf = ctl_read_dyn_close(f_sf, NULL);
                focus_snap_t sa;
                memset(&sa, 0, sizeof(sa));
                if (b_sf) { parse_focus_json(b_sf, &sa); free(b_sf); }
                bool kbd_flip = (!sb.keyboard_mode && sa.keyboard_mode);
                if (new_count > 1 && (sa.id == 0u || (sa.id == sb.id && !kbd_flip))) {
                    bool visual_moved = false;
                    if (sa.id != 0u && sa.id == sb.id) {
                        char hb[64] = "", ha[64] = "";
                        int fh1 = ctl_open_write(sock, "frame-hash");
                        int fkt = ctl_open_write(sock, "key Shift+Tab");
                        int fh2 = ctl_open_write(sock, "frame-hash");
                        char *bh1 = ctl_read_dyn_close(fh1, NULL);
                        free(ctl_read_dyn_close(fkt, NULL));
                        char *bh2 = ctl_read_dyn_close(fh2, NULL);
                        if (bh1) { (void)extract_json_str(bh1, "hash", hb, sizeof(hb)); free(bh1); }
                        if (bh2) { (void)extract_json_str(bh2, "hash", ha, sizeof(ha)); free(bh2); }
                        if (hb[0] && ha[0] && strcmp(hb, ha) != 0) visual_moved = true;
                    }
                    if (!visual_moved) {
                        char msg[256];
                        snprintf(msg, sizeof(msg),
                                 "Shift+Tab stalled inside overlay opened by '%.48s' on '%.40s'",
                                 L->label, sa.label);
                        const char *st[] = { rstep0, click_step, "key Shift+Tab" };
                        record_defect(res, sock, sdir, slug, "2.4.3", "OVERLAY_SHIFT_TAB_STALL",
                                      ctrl_name, st, 3, msg);
                    }
                }
            }

            /* 4. Escape dismissal & focus restoration */
            if (still_open_post_tab) {
                int f_es = ctl_open_write(sock, "key Escape");
                int f_ef = ctl_open_write(sock, "focus");
                int f_el = ctl_open_write(sock, "locators interactive");
                free(ctl_read_dyn_close(f_es, NULL));
                char *b_ef = ctl_read_dyn_close(f_ef, NULL);
                char *b_el = ctl_read_dyn_close(f_el, NULL);

                focus_snap_t f_esc;
                memset(&f_esc, 0, sizeof(f_esc));
                if (b_ef) { parse_focus_json(b_ef, &f_esc); free(b_ef); }
                locator_list_t esc_locs;
                memset(&esc_locs, 0, sizeof(esc_locs));
                if (b_el) { parse_locators_json(b_el, &esc_locs); free(b_el); }

                bool still_open_esc = (f_esc.focus_trap_root != 0u);
                for (int ni = 0; ni < new_count && !still_open_esc; ni++) {
                    if (locator_list_has_id(&esc_locs, new_ids[ni])) still_open_esc = true;
                }
                locator_list_free(&esc_locs);

                if (still_open_esc) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "Pressing Escape failed to close overlay opened by '%.48s' (trap_root=%u)",
                             L->label, f_esc.focus_trap_root);
                    const char *st[] = { rstep0, click_step, "key Escape" };
                    record_defect(res, sock, sdir, slug, "2.1.2", "OVERLAY_ESCAPE_FAIL",
                                  ctrl_name, st, 3, msg);
                } else if (f_esc.id == 0u) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "Closing overlay '%.48s' with Escape lost focus (focus_id=0) instead of restoring to a live control",
                             L->label);
                    const char *st[] = { rstep0, click_step, "key Escape" };
                    record_defect(res, sock, sdir, slug, "2.4.3", "OVERLAY_FOCUS_LOST",
                                  ctrl_name, st, 3, msg);
                }
            }
            if (captured_ov_idx >= 0) {
                res->overlays[captured_ov_idx].ok = (res->defect_count == defects_before_ov);
            }
            need_restore = true;
            locator_list_free(&after_locs);
        } else {
            bool theme_btn = str_icontains(L->label, "theme") ||
                             str_icontains(L->label, "dark") ||
                             str_icontains(L->label, "light") ||
                             str_icontains(L->label, "preset");
            bool mode_overlay = str_icontains(L->label, "inspector") ||
                                str_icontains(L->label, "hints");
            if (mode_overlay) {
                /* Dismiss global pointer/key-intercepting mode overlays (Inspector / Vimium Hints)
                 * after their live-state audit completed so subsequent controls aren't intercepted. */
                char eresp[256];
                (void)ctl_send(sock, "key Escape", eresp, sizeof(eresp));
            }
            if (!same_route || theme_btn || mode_overlay || f0.focus_trap_root != 0u) {
                need_restore = true;
                locator_list_free(&after_locs);
            } else {
                /* Reuse after_locs directly as next control's before_locs (saves a roundtrip!) */
                cached_locs = after_locs;
                have_cached_locs = true;
            }
        }

        locator_list_free(&before_locs);
    }

    if (have_cached_locs) locator_list_free(&cached_locs);
    locator_list_free(&targets);
    locator_list_free(&inter0);
}

/* ==================== Warm Headless App Pool & Single-Route Runner ==================== */

typedef struct {
    const char *bin_path;
    const char *size_str;
    const char *font_str;
    bool        explore_mode;
    bool        dynamic_gate;
    bool        capture_overlays;
    bool        reduced_motion;
    const char *extra_args[MAX_EXTRA_ARGS];
    int         extra_argc;
} audit_cfg_t;

typedef struct {
    pid_t pid;
    char  sock[256];
    bool  alive;
    bool  routing_supported;
    int   worker_id;
    char  init_font[16];
} warm_app_t;

static void warm_app_stop(warm_app_t *app) {
    ctl_hold_end();
    if (app->alive && app->pid > 0) {
        char resp[256];
        (void)ctl_send(app->sock, "quit", resp, sizeof(resp));
        bool reaped = false;
        for (int w = 0; w < 100; w++) {
            int st = 0;
            if (waitpid(app->pid, &st, WNOHANG) == app->pid) {
                reaped = true;
                break;
            }
            sleep_ms(2);
        }
        if (!reaped) {
            kill(app->pid, SIGKILL);
            (void)waitpid(app->pid, NULL, 0);
        }
    }
    if (app->sock[0]) unlink(app->sock);
    app->pid   = -1;
    app->alive = false;
}

static bool warm_app_boot(warm_app_t *app, const audit_cfg_t *cfg, const char *init_route) {
    warm_app_stop(app);
    snprintf(app->sock, sizeof(app->sock), "/tmp/ig_%s_%d_%d.sock",
             cfg->explore_mode ? "explore" : "audit", (int)getpid(), app->worker_id);
    unlink(app->sock);

    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGKILL);
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            (void)dup2(devnull, STDOUT_FILENO);
            (void)dup2(devnull, STDERR_FILENO);
            close(devnull);
        }
        char *argv[48];
        int argc = 0;
        argv[argc++] = (char *)cfg->bin_path;
        argv[argc++] = "--headless";
        argv[argc++] = "--size";
        argv[argc++] = (char *)cfg->size_str;
        argv[argc++] = "--ctl-sock";
        argv[argc++] = app->sock;
        if (cfg->font_str && cfg->font_str[0]) {
            argv[argc++] = "--font-size";
            argv[argc++] = (char *)cfg->font_str;
        }
        if (init_route && init_route[0]) {
            argv[argc++] = "--route";
            argv[argc++] = (char *)init_route;
        }
        if (cfg->reduced_motion) {
            argv[argc++] = "--reduced-motion";
        }
        for (int e = 0; e < cfg->extra_argc && argc < 46; e++) {
            argv[argc++] = (char *)cfg->extra_args[e];
        }
        argv[argc] = NULL;
        execvp(argv[0], argv);
        _exit(127);
    }

    app->pid = pid;
    char resp[512];
    bool ready = false;
    for (int attempt = 0; attempt < 750; attempt++) {
        if (ctl_send(app->sock, "ping", resp, sizeof(resp)) && strstr(resp, "\"ok\":true")) {
            ready = true;
            break;
        }
        int st = 0;
        if (waitpid(pid, &st, WNOHANG) == pid) {
            app->pid = -1;
            unlink(app->sock);
            return false;
        }
        sleep_ms(attempt < 250 ? 2 : 10);
    }

    if (!ready) {
        kill(pid, SIGKILL);
        (void)waitpid(pid, NULL, 0);
        app->pid = -1;
        unlink(app->sock);
        return false;
    }

    app->alive = true;
    app->routing_supported = false;
    snprintf(app->init_font, sizeof(app->init_font), "%s",
             (cfg->font_str && cfg->font_str[0]) ? cfg->font_str : "15");
    if (!cfg->font_str || !cfg->font_str[0]) {
        char sresp[2048];
        if (ctl_send(app->sock, "state", sresp, sizeof(sresp))) {
            const char *fp = strstr(sresp, "\"font_px\":");
            if (fp) {
                float fpx = (float)atof(fp + 10);
                if (fpx >= 10.0f && fpx <= 28.0f) {
                    snprintf(app->init_font, sizeof(app->init_font), "%.1f", (double)fpx);
                }
            }
        }
    }
    return true;
}

static bool warm_app_prepare_route(warm_app_t *app, const audit_cfg_t *cfg, const char *route) {
    if (!app->alive) {
        return warm_app_boot(app, cfg, route);
    }

    /* Reset warm headless worker cleanly for the next route!
     * Dismiss any overlays, reset zoom/preset/font/size, switch route, and
     * advance simulated timers by 6s (6 steps, ~1ms) to expire any prior toasts/springs. */
    int vw = 1280, vh = 760;
    (void)sscanf(cfg->size_str, "%dx%d", &vw, &vh);
    char rcmd[320], scmd[64], fcmd[64];
    snprintf(scmd, sizeof(scmd), "resize %d %d", vw, vh);
    snprintf(fcmd, sizeof(fcmd), "font %s", app->init_font[0] ? app->init_font : "15");
    const char *target_r = (route && route[0]) ? route : "/";
    snprintf(rcmd, sizeof(rcmd), "route \"%s\"", target_r);

    /* Burst 1 (6 cmds <= listen(8) backlog): dismiss overlays + reset zoom/preset/font */
    int f_e1 = ctl_open_write(app->sock, "key Escape");
    int f_e2 = ctl_open_write(app->sock, "key Escape");
    int f_e3 = ctl_open_write(app->sock, "key Escape");
    int f_z0 = ctl_open_write(app->sock, "key Ctrl+0");
    int f_th = ctl_open_write(app->sock, "theme preset 0");
    int f_fn = ctl_open_write(app->sock, fcmd);

    free(ctl_read_dyn_close(f_e1, NULL));
    free(ctl_read_dyn_close(f_e2, NULL));
    free(ctl_read_dyn_close(f_e3, NULL));
    free(ctl_read_dyn_close(f_z0, NULL));
    char *b_th = ctl_read_dyn_close(f_th, NULL);
    char *b_fn = ctl_read_dyn_close(f_fn, NULL);

    /* Burst 2 (5 cmds): resize + route + expire toasts/springs + reset scroll & hover */
    int f_sz = ctl_open_write(app->sock, scmd);
    int f_rt = ctl_open_write(app->sock, rcmd);
    int f_wt = ctl_open_write(app->sock, "wait 6000 1000");
    int f_st = ctl_open_write(app->sock, "scroll-top");
    int f_hv = ctl_open_write(app->sock, "hover 0 0");

    char *b_sz = ctl_read_dyn_close(f_sz, NULL);
    char *b_rt = ctl_read_dyn_close(f_rt, NULL);
    free(ctl_read_dyn_close(f_wt, NULL));
    free(ctl_read_dyn_close(f_st, NULL));
    free(ctl_read_dyn_close(f_hv, NULL));

    bool ok = (b_th != NULL && b_fn != NULL && b_sz != NULL &&
               b_rt != NULL && strstr(b_rt, "\"ok\":true") != NULL);
    free(b_th); free(b_fn); free(b_sz); free(b_rt);

    if (!ok) {
        /* Target binary doesn't support dynamic `route` or child exited: fresh boot */
        return warm_app_boot(app, cfg, route);
    }
    return true;
}

static void audit_route_on_warm(warm_app_t *app, const audit_cfg_t *cfg,
                                const char *route, const char *screenshots_dir,
                                int idx, route_result_t *res) {
    memset(res, 0, sizeof(*res));
    res->explore_mode = cfg->explore_mode;
    snprintf(res->route, sizeof(res->route), "%.127s", (route && route[0]) ? route : "/");

    if (!warm_app_prepare_route(app, cfg, route)) {
        snprintf(res->error, sizeof(res->error), "app did not respond on --ctl-sock");
        return;
    }

    const char *sock = app->sock;
    ctl_hold_begin(sock);
    char resp[16384];
    char slug[64];
    sanitize_slug(route, slug, sizeof(slug));

    /* Capture initial route & baseline audit in 1 pipelined burst */
    char init_route[256] = "";
    int f_r0 = ctl_open_write(sock, "route");
    int f_a0 = ctl_open_write(sock, "audit");
    char *b_r0 = ctl_read_dyn_close(f_r0, NULL);
    char *b_a0 = ctl_read_dyn_close(f_a0, NULL);

    bool has_routing = (b_r0 != NULL && extract_json_str(b_r0, "route", init_route, sizeof(init_route)) &&
                        init_route[0] != '\0');
    free(b_r0);
    if (!has_routing && route && route[0]) {
        snprintf(init_route, sizeof(init_route), "%s", route);
    }

    /* 1. Static Baseline Audit */
    if (b_a0) {
        audit_snap_t base_aud;
        parse_audit_json(b_a0, &base_aud);
        free(b_a0);
        res->audit_ok    = base_aud.ok;
        res->issue_count = base_aud.issue_count;
        if (!base_aud.ok) {
            snprintf(res->audit_snippet, sizeof(res->audit_snippet), "%s: %s",
                     base_aud.first_code, base_aud.first_detail);
            char rstep[128];
            snprintf(rstep, sizeof(rstep), "route %.115s", res->route);
            const char *st[] = { rstep, "audit" };
            record_defect_ex(res, sock, screenshots_dir, slug,
                             audit_code_to_wcag_sc(base_aud.first_code),
                             base_aud.first_code[0] ? base_aud.first_code : "BASELINE_AUDIT",
                             "<route>", base_aud.first_node,
                             base_aud.has_metrics, base_aud.first_measured, base_aud.first_required,
                             st, 2, base_aud.first_detail);
        }
    } else {
        snprintf(res->error, sizeof(res->error), "audit command failed");
    }

    /* 2. Dark -> Light -> Dark Roundtrip Pixel-Diff (pipelined 6-cmd burst!) */
    char p_d1[512], p_lt[512], p_d2[512];
    if (screenshots_dir && screenshots_dir[0]) {
        (void)mkdir(screenshots_dir, 0755);
        snprintf(p_d1, sizeof(p_d1), "%.360s/%.60s_dark.png", screenshots_dir, slug);
        snprintf(p_lt, sizeof(p_lt), "%.360s/%.60s_light.png", screenshots_dir, slug);
    } else {
        snprintf(p_d1, sizeof(p_d1), "/tmp/ig_audit_%d_%d_d1.png", (int)getpid(), idx);
        snprintf(p_lt, sizeof(p_lt), "/tmp/ig_audit_%d_%d_lt.png", (int)getpid(), idx);
    }
    snprintf(p_d2, sizeof(p_d2), "/tmp/ig_audit_%d_%d_d2.png", (int)getpid(), idx);

    char cmd_d1[640], cmd_lt[640], cmd_d2[640];
    snprintf(cmd_d1, sizeof(cmd_d1), "screenshot %s", p_d1);
    snprintf(cmd_lt, sizeof(cmd_lt), "screenshot %s", p_lt);
    snprintf(cmd_d2, sizeof(cmd_d2), "screenshot %s", p_d2);

    int f_t1  = ctl_open_write(sock, "theme dark");
    int f_s1  = ctl_open_write(sock, cmd_d1);
    int f_trd = ctl_open_write(sock, "tree");
    int f_t2  = ctl_open_write(sock, "theme light");
    int f_s2  = ctl_open_write(sock, cmd_lt);
    int f_trl = ctl_open_write(sock, "tree");
    int f_t3  = ctl_open_write(sock, "theme dark");
    int f_s3  = ctl_open_write(sock, cmd_d2);

    char *b_t1  = ctl_read_dyn_close(f_t1, NULL);
    char *b_s1  = ctl_read_dyn_close(f_s1, NULL);
    char *b_trd = ctl_read_dyn_close(f_trd, NULL);
    char *b_t2  = ctl_read_dyn_close(f_t2, NULL);
    char *b_s2  = ctl_read_dyn_close(f_s2, NULL);
    char *b_trl = ctl_read_dyn_close(f_trl, NULL);
    char *b_t3  = ctl_read_dyn_close(f_t3, NULL);
    char *b_s3  = ctl_read_dyn_close(f_s3, NULL);

    bool rt_cmds = (b_t1 != NULL) && (b_t2 != NULL) && (b_t3 != NULL) &&
                   (b_s1 != NULL && strstr(b_s1, "\"ok\":true") != NULL) &&
                   (b_s2 != NULL && strstr(b_s2, "\"ok\":true") != NULL) &&
                   (b_s3 != NULL && strstr(b_s3, "\"ok\":true") != NULL);
    free(b_t1); free(b_s1); free(b_t2); free(b_s2); free(b_t3); free(b_s3);

    if (rt_cmds &&
        png_diff_exact(p_d1, p_d2, &res->roundtrip_pct, &res->roundtrip_diff_pixels, &res->roundtrip_max_delta) &&
        png_diff_exact(p_d1, p_lt, &res->dark_light_pct, NULL, NULL)) {
        res->roundtrip_ok = (res->roundtrip_diff_pixels == 0u && res->roundtrip_max_delta == 0) &&
                            (res->dark_light_pct >= 5.0);
    } else {
        res->roundtrip_ok = false;
        if (!res->error[0]) snprintf(res->error, sizeof(res->error), "theme roundtrip screenshot/diff failed");
    }

    if (rt_cmds && (b_trd || b_trl)) {
        audit_pixels_run(sock, screenshots_dir, slug, p_d1, p_lt, b_trd, b_trl, cfg->size_str, res);
    }
    free(b_trd);
    free(b_trl);

    unlink(p_d2);
    if (screenshots_dir && screenshots_dir[0] && rt_cmds) {
        snprintf(res->dark_screenshot, sizeof(res->dark_screenshot), "%.319s", p_d1);
        snprintf(res->light_screenshot, sizeof(res->light_screenshot), "%.319s", p_lt);
    }
    if (!screenshots_dir || !screenshots_dir[0]) {
        unlink(p_d1);
        unlink(p_lt);
    }

    /* 3. Steady-Cursor Anti-Flicker Check (pipelined hover + 4 consecutive frame-hashes) */
    int f_hv = ctl_open_write(sock, "hover 120 80");
    int f_fh[4];
    for (int f = 0; f < 4; f++) f_fh[f] = ctl_open_write(sock, "frame-hash");
    free(ctl_read_dyn_close(f_hv, NULL));

    char base_hash[64] = "";
    int flicker = 0;
    bool hash_ok = true;
    for (int f = 0; f < 4; f++) {
        char *bh = ctl_read_dyn_close(f_fh[f], NULL);
        char h[64] = "";
        if (!bh || !extract_json_str(bh, "hash", h, sizeof(h))) {
            hash_ok = false;
        } else if (f == 0) {
            snprintf(base_hash, sizeof(base_hash), "%s", h);
        } else if (strcmp(base_hash, h) != 0) {
            flicker++;
        }
        free(bh);
    }
    res->flicker_frames = flicker;
    res->flicker_ok     = hash_ok && (flicker == 0);

    /* 3.5. (--dynamic-gate) Live-Tick Remount, Dropped-Click, Layout-Thrash & Resize Recovery */
    if ((cfg->dynamic_gate || cfg->explore_mode) && !res->error[0]) {
        bool routing_supported = app->routing_supported;
        if (!routing_supported && has_routing && init_route[0]) {
            char rcmd[320];
            snprintf(rcmd, sizeof(rcmd), "route \"%s\"", init_route);
            if (ctl_send(sock, rcmd, resp, sizeof(resp)) && strstr(resp, "\"ok\":true")) {
                routing_supported = true;
                app->routing_supported = true;
            }
        }
        if (cfg->dynamic_gate) {
            dyn_run_streaming_gate(sock, screenshots_dir, slug, cfg->size_str,
                                   routing_supported, init_route, res);
        }
        /* 4. (--explore) Full Stateful UI Exploration */
        if (cfg->explore_mode) {
            explore_run_phases(sock, screenshots_dir, slug, idx, cfg->capture_overlays,
                               true, routing_supported, init_route, res);
        }
    }

    res->ok = res->audit_ok && res->roundtrip_ok && res->flicker_ok &&
              (res->defect_count == 0) && !res->error[0];
    ctl_hold_end();
}

/* ==================== Parallel Warm Worker Pool ==================== */

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static bool write_all_fd(int fd, const void *src, size_t n) {
    const uint8_t *p = (const uint8_t *)src;
    size_t sent = 0u;
    while (sent < n) {
        ssize_t w = write(fd, p + sent, n - sent);
        if (w <= 0) {
            if (w < 0 && errno == EINTR) continue;
            return false;
        }
        sent += (size_t)w;
    }
    return true;
}

typedef struct {
    int            route_idx;
    route_result_t res;
} route_msg_t;

typedef struct {
    bool        active;
    pid_t       pid;
    int         pfd;
    size_t      bytes_read;
    route_msg_t cur_msg;
    double      last_activity_sec;
} pool_worker_t;

static void drain_pool_worker(pool_worker_t *w, route_result_t *results, bool *done_flags, int nroutes) {
    if (w->pfd < 0) return;
    uint8_t *buf = (uint8_t *)&w->cur_msg;
    size_t total = sizeof(route_msg_t);
    for (;;) {
        ssize_t r = read(w->pfd, buf + w->bytes_read, total - w->bytes_read);
        if (r > 0) {
            w->bytes_read += (size_t)r;
            if (w->bytes_read >= total) {
                int ri = w->cur_msg.route_idx;
                if (ri >= 0 && ri < nroutes) {
                    results[ri] = w->cur_msg.res;
                    done_flags[ri] = true;
                }
                w->bytes_read = 0u;
                w->last_activity_sec = now_sec();
            }
        } else if (r == 0) {
            close(w->pfd);
            w->pfd = -1;
            return;
        } else {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) return;
            close(w->pfd);
            w->pfd = -1;
            return;
        }
    }
}

static void run_routes_parallel(const audit_cfg_t *cfg, char routes[][128], int nroutes,
                                const char *screenshots_dir, int max_jobs, double timeout_sec,
                                route_result_t *results) {
    if (nroutes <= 1 || max_jobs <= 1) {
        warm_app_t app;
        memset(&app, 0, sizeof(app));
        app.pid = -1;
        app.worker_id = 0;
        for (int i = 0; i < nroutes; i++) {
            audit_route_on_warm(&app, cfg, routes[i], screenshots_dir, i, &results[i]);
        }
        warm_app_stop(&app);
        return;
    }

    if (max_jobs > MAX_WORKERS) max_jobs = MAX_WORKERS;
    if (max_jobs > nroutes) max_jobs = nroutes;

    /* Shared atomic 1-byte work-stealing queue across persistent warm workers */
    int work_pipe[2];
    if (pipe(work_pipe) != 0) {
        warm_app_t app;
        memset(&app, 0, sizeof(app));
        app.pid = -1;
        for (int i = 0; i < nroutes; i++) {
            audit_route_on_warm(&app, cfg, routes[i], screenshots_dir, i, &results[i]);
        }
        warm_app_stop(&app);
        return;
    }
    (void)fcntl(work_pipe[0], F_SETFD, FD_CLOEXEC);
    (void)fcntl(work_pipe[1], F_SETFD, FD_CLOEXEC);
    for (int i = 0; i < nroutes; i++) {
        uint8_t idx_b = (uint8_t)i;
        (void)write_all_fd(work_pipe[1], &idx_b, 1u);
    }
    close(work_pipe[1]);

    pool_worker_t *workers = (pool_worker_t *)calloc((size_t)max_jobs, sizeof(pool_worker_t));
    bool done_flags[MAX_ROUTES];
    memset(done_flags, 0, sizeof(done_flags));
    if (!workers) {
        close(work_pipe[0]);
        return;
    }

    int running = 0;
    for (int slot = 0; slot < max_jobs; slot++) {
        workers[slot].pfd = -1;
        int pfd[2];
        if (pipe(pfd) != 0) continue;
        (void)fcntl(pfd[0], F_SETFD, FD_CLOEXEC);
        (void)fcntl(pfd[1], F_SETFD, FD_CLOEXEC);
        (void)fcntl(pfd[0], F_SETFL, O_NONBLOCK);

        pid_t pid = fork();
        if (pid < 0) {
            close(pfd[0]);
            close(pfd[1]);
            continue;
        }
        if (pid == 0) {
            (void)prctl(PR_SET_PDEATHSIG, SIGKILL);
            close(pfd[0]);
            warm_app_t app;
            memset(&app, 0, sizeof(app));
            app.pid = -1;
            app.worker_id = slot;

            route_msg_t *msg = (route_msg_t *)calloc(1u, sizeof(route_msg_t));
            if (msg) {
                for (;;) {
                    uint8_t idx_b = 0u;
                    ssize_t rd = read(work_pipe[0], &idx_b, 1u);
                    if (rd <= 0) {
                        if (rd < 0 && errno == EINTR) continue;
                        break;
                    }
                    int ri = (int)idx_b;
                    if (ri < 0 || ri >= nroutes) continue;
                    msg->route_idx = ri;
                    audit_route_on_warm(&app, cfg, routes[ri], screenshots_dir, ri, &msg->res);
                    (void)write_all_fd(pfd[1], msg, sizeof(*msg));
                }
                free(msg);
            }
            warm_app_stop(&app);
            close(work_pipe[0]);
            close(pfd[1]);
            _exit(0);
        }

        close(pfd[1]);
        workers[slot].active            = true;
        workers[slot].pid               = pid;
        workers[slot].pfd               = pfd[0];
        workers[slot].bytes_read        = 0u;
        workers[slot].last_activity_sec = now_sec();
        running++;
    }
    close(work_pipe[0]);

    while (running > 0) {
        struct pollfd pfds[MAX_WORKERS];
        int pmap[MAX_WORKERS];
        int np = 0;
        for (int i = 0; i < max_jobs; i++) {
            if (workers[i].active && workers[i].pfd >= 0) {
                pfds[np].fd      = workers[i].pfd;
                pfds[np].events  = POLLIN | POLLHUP | POLLERR;
                pfds[np].revents = 0;
                pmap[np] = i;
                np++;
            }
        }
        if (np > 0) {
            (void)poll(pfds, (nfds_t)np, 25);
            for (int pi = 0; pi < np; pi++) {
                if (pfds[pi].revents != 0) {
                    drain_pool_worker(&workers[pmap[pi]], results, done_flags, nroutes);
                }
            }
        } else {
            sleep_ms(5);
        }

        double cur_t = now_sec();
        for (int i = 0; i < max_jobs; i++) {
            pool_worker_t *w = &workers[i];
            if (!w->active) continue;
            if (w->pfd >= 0) drain_pool_worker(w, results, done_flags, nroutes);

            int st = 0;
            pid_t wp = waitpid(w->pid, &st, WNOHANG);
            if (wp == w->pid) {
                if (w->pfd >= 0) {
                    drain_pool_worker(w, results, done_flags, nroutes);
                    if (w->pfd >= 0) { close(w->pfd); w->pfd = -1; }
                }
                w->active = false;
                running--;
            } else if (timeout_sec > 0.0 && (cur_t - w->last_activity_sec) > timeout_sec) {
                kill(w->pid, SIGKILL);
                (void)waitpid(w->pid, NULL, 0);
                if (w->pfd >= 0) { close(w->pfd); w->pfd = -1; }
                w->active = false;
                running--;
            }
        }
    }

    for (int i = 0; i < nroutes; i++) {
        if (!done_flags[i]) {
            memset(&results[i], 0, sizeof(route_result_t));
            snprintf(results[i].route, sizeof(results[i].route), "%.127s",
                     routes[i][0] ? routes[i] : "/");
            snprintf(results[i].error, sizeof(results[i].error),
                     "route worker timed out or exited before completing route");
        }
    }
    free(workers);
}

/* ==================== Pure-C11 Contact-Sheet PNG Compositor ==================== */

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

/* ==================== CLI Entrypoint ==================== */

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

int igni_cmd_audit(int argc, char **argv) {
    audit_cfg_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.size_str = "1280x760";

    const char *routes_csv      = NULL;
    const char *screenshots_dir = NULL;
    const char *contact_sheet   = NULL;
    bool        want_overlays   = false;
    bool        json            = false;
    long        ncpu            = sysconf(_SC_NPROCESSORS_ONLN);
    int         max_jobs        = (ncpu > 0 && ncpu <= 16) ? (int)ncpu : 16;
    double      timeout_sec     = 45.0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--bin") == 0 && i + 1 < argc) {
            cfg.bin_path = argv[++i];
        } else if (strcmp(argv[i], "--routes") == 0 && i + 1 < argc) {
            routes_csv = argv[++i];
        } else if (strcmp(argv[i], "--size") == 0 && i + 1 < argc) {
            cfg.size_str = argv[++i];
        } else if (strcmp(argv[i], "--font-size") == 0 && i + 1 < argc) {
            cfg.font_str = argv[++i];
        } else if ((strcmp(argv[i], "--screenshots-dir") == 0 ||
                    strcmp(argv[i], "--explore-screenshots") == 0) && i + 1 < argc) {
            screenshots_dir = argv[++i];
        } else if (strcmp(argv[i], "--contact-sheet") == 0 && i + 1 < argc) {
            contact_sheet = argv[++i];
        } else if (strcmp(argv[i], "--capture-overlays") == 0) {
            want_overlays = true;
        } else if (strcmp(argv[i], "--explore") == 0) {
            cfg.explore_mode = true;
        } else if (strcmp(argv[i], "--dynamic-gate") == 0) {
            cfg.dynamic_gate = true;
        } else if (strcmp(argv[i], "--no-dynamic-gate") == 0) {
            cfg.dynamic_gate = false;
        } else if (strcmp(argv[i], "--reduced-motion") == 0) {
            cfg.reduced_motion = true;
        } else if (strcmp(argv[i], "--paused") == 0) {
            if (cfg.extra_argc < MAX_EXTRA_ARGS) cfg.extra_args[cfg.extra_argc++] = "--paused";
        } else if (strcmp(argv[i], "--app-arg") == 0 && i + 1 < argc) {
            if (cfg.extra_argc < MAX_EXTRA_ARGS) cfg.extra_args[cfg.extra_argc++] = argv[++i];
        } else if (strcmp(argv[i], "--jobs") == 0 && i + 1 < argc) {
            max_jobs = atoi(argv[++i]);
            if (max_jobs < 1) max_jobs = 1;
            if (max_jobs > MAX_WORKERS) max_jobs = MAX_WORKERS;
        } else if (strcmp(argv[i], "--timeout") == 0 && i + 1 < argc) {
            timeout_sec = atof(argv[++i]);
            if (timeout_sec < 5.0) timeout_sec = 5.0;
        } else if (strcmp(argv[i], "--json") == 0) {
            json = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: igni audit --bin ./bin/<app> [--routes /,#/manifesto,...]\n"
                   "                  [--size 1280x760] [--font-size N] [--reduced-motion]\n"
                   "                  [--paused] [--app-arg ARG] [--explore] [--dynamic-gate]\n"
                   "                  [--capture-overlays] [--screenshots-dir <dir>]\n"
                   "                  [--contact-sheet <path.png>] [--jobs N] [--json]\n");
            return 0;
        }
    }

    if (!cfg.bin_path || !cfg.bin_path[0]) {
        fprintf(stderr, "igni audit: --bin ./bin/<app> is required\n");
        return 2;
    }

    char temp_sdir[256] = "";
    bool owns_temp_sdir = false;
    const char *work_sdir = screenshots_dir;
    if ((!work_sdir || !work_sdir[0]) && (contact_sheet || want_overlays)) {
        snprintf(temp_sdir, sizeof(temp_sdir), "/tmp/ig_audit_cap_%d", (int)getpid());
        (void)mkdir(temp_sdir, 0755);
        work_sdir = temp_sdir;
        owns_temp_sdir = (!want_overlays);
    }
    cfg.capture_overlays = cfg.explore_mode && (work_sdir != NULL && work_sdir[0] != '\0');

    const char *bin_path     = cfg.bin_path;
    const char *size_str     = cfg.size_str;
    bool        explore_mode = cfg.explore_mode;

    char routes[MAX_ROUTES][128];
    int nroutes = 0;
    if (routes_csv && routes_csv[0]) {
        nroutes = split_routes(routes_csv, routes, MAX_ROUTES);
    }
    if (nroutes == 0) {
        routes[0][0] = '\0';
        nroutes = 1;
    }

    route_result_t *results = (route_result_t *)calloc((size_t)nroutes, sizeof(route_result_t));
    if (!results) return 2;

    run_routes_parallel(&cfg, routes, nroutes, work_sdir, max_jobs, timeout_sec, results);

    bool   all_ok         = true;
    int    total_issues   = 0;
    int    total_flicker  = 0;
    int    total_defects  = 0;
    int    total_controls = 0;
    int    total_overlays = 0;
    double max_rt_pct     = 0.0;
    int    max_rt_delta   = 0;

    for (int i = 0; i < nroutes; i++) {
        if (!results[i].ok) all_ok = false;
        total_issues   += results[i].issue_count;
        total_flicker  += results[i].flicker_frames;
        total_defects  += results[i].defect_count;
        total_controls += results[i].controls_tested;
        total_overlays += results[i].overlays_tested;
        if (results[i].roundtrip_pct > max_rt_pct) max_rt_pct = results[i].roundtrip_pct;
        if (results[i].roundtrip_max_delta > max_rt_delta) max_rt_delta = results[i].roundtrip_max_delta;
    }

    /* Finalize opened-overlay PNGs: select up to 12 unique-label overlays, rename to overlay_NN_slug.png */
    overlay_capture_t global_ovs[MAX_GLOBAL_OVERLAYS];
    int global_ov_count = 0;
    if (cfg.capture_overlays && work_sdir && work_sdir[0]) {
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
    }

    /* Optional Pure-C11 Contact-Sheet PNG Compositor */
    bool contact_sheet_written = false;
    if (contact_sheet && contact_sheet[0]) {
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
                 total_defects, total_defects == 1 ? "" : "S");
        contact_sheet_written = compose_contact_sheet(contact_sheet, tiles, ntiles, banner, all_ok);
    }

    if (owns_temp_sdir && temp_sdir[0]) {
        for (int i = 0; i < nroutes; i++) {
            if (results[i].dark_screenshot[0]) unlink(results[i].dark_screenshot);
            if (results[i].light_screenshot[0]) unlink(results[i].light_screenshot);
            for (int j = 0; j < results[i].defect_count; j++) {
                if (results[i].defects[j].screenshot[0]) unlink(results[i].defects[j].screenshot);
            }
        }
        for (int g = 0; g < global_ov_count; g++) {
            if (global_ovs[g].path[0]) unlink(global_ovs[g].path);
        }
        (void)rmdir(temp_sdir);
    }

    if (json) {
        printf("{\"ok\":%s,\"bin\":", all_ok ? "true" : "false");
        json_str(bin_path);
        printf(",\"size\":"); json_str(size_str);
        printf(",\"explore\":%s,\"routes_checked\":%d,\"total_issues\":%d,"
               "\"max_roundtrip_pct\":%.4f,\"max_channel_delta\":%d,\"flicker_frames\":%d",
               explore_mode ? "true" : "false",
               nroutes, total_issues, max_rt_pct, max_rt_delta, total_flicker);
        if (explore_mode || cfg.dynamic_gate || total_defects > 0) {
            printf(",\"controls_tested\":%d,\"overlays_tested\":%d,\"defect_count\":%d",
                   total_controls, total_overlays, total_defects);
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
        if (explore_mode || total_defects > 0) {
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
    } else {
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
                   all_ok ? "PASS" : "FAIL", nroutes, nroutes == 1 ? "" : "s",
                   total_controls, total_overlays, total_defects, max_rt_pct, max_rt_delta, total_flicker);
        } else {
            printf("igni audit: %s (%d route%s, issues=%d, max_roundtrip=%.4f%%, max_delta=%d, flicker=%d)\n",
                   all_ok ? "PASS" : "FAIL", nroutes, nroutes == 1 ? "" : "s",
                   total_issues, max_rt_pct, max_rt_delta, total_flicker);
        }
    }

    free(results);
    return all_ok ? 0 : 1;
}
