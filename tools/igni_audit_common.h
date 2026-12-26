/*
 * tools/igni_audit_common.h — Shared types, PNG diff, AF_UNIX ctl client, JSON extractors & defect recording
 * Included only by tools/igni_audit.c (single-TU unity compilation).
 */
#ifndef IGNI_AUDIT_COMMON_H
#define IGNI_AUDIT_COMMON_H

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
    double val = ig_tool_strtod(v, &ep);
    if (ep == v) return false;
    if (out) *out = val;
    return true;
}

static bool parse_json_floats_(const char *p, float *vals, int count) {
    for (int i = 0; i < count; i++) {
        while (*p && (isspace((unsigned char)*p) || (i > 0 && *p == ','))) p++;
        char *ep = NULL;
        vals[i] = (float)ig_tool_strtod(p, &ep);
        if (!ep || ep == p) return false;
        p = ep;
    }
    return true;
}

static bool extract_span_rect4(const char *start, const char *end, const char *key,
                               float *x, float *y, float *w, float *h) {
    const char *v = json_find_key_in_span(start, end, key);
    if (!v || *v != '[') return false;
    float f[4] = { 0, 0, 0, 0 };
    if (parse_json_floats_(v + 1, f, 4)) {
        if (x) *x = f[0];
        if (y) *y = f[1];
        if (w) *w = f[2];
        if (h) *h = f[3];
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
        float vf[2] = { out->vp_w, out->vp_h };
        if (parse_json_floats_(vp + 1, vf, 2)) { out->vp_w = vf[0]; out->vp_h = vf[1]; }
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

#endif /* IGNI_AUDIT_COMMON_H */
