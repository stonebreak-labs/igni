/*
 * tools/igni_tool_util.c — Shared Pure-C11 Utilities & Zero-Alloc TOON/JSON Emitter
 *
 * Linked once into `bin/igni`, static `bin/musl/igni`, and `bin/check_sdk_drift`
 * to eliminate duplicated JSON escaping, file I/O, PATH lookup, timing, CSV splitting,
 * and TOON formatting across all 15 CLI subcommands.
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "igni_cmds.h"
#include "igni_toon.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* ==================== RFC 8259 JSON String Escaping & Scanning ==================== */

void ig_tool_json_fstr(FILE *fp, const char *s) {
    fputc('"', fp);
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; ) {
            unsigned char c = *p;
            if (c == '"' || c == '\\') { fputc('\\', fp); fputc((int)c, fp); p++; }
            else if (c == '\n')        { fputs("\\n", fp); p++; }
            else if (c == '\r')        { fputs("\\r", fp); p++; }
            else if (c == '\t')        { fputs("\\t", fp); p++; }
            else if (c == '\b')        { fputs("\\b", fp); p++; }
            else if (c == '\f')        { fputs("\\f", fp); p++; }
            else if (c < 0x20u)        { fprintf(fp, "\\u%04x", (unsigned)c); p++; }
            else if (c < 0x80u)        { fputc((int)c, fp); p++; }
            else {
                size_t seq = 0u;
                if ((c & 0xE0u) == 0xC0u && c >= 0xC2u && (p[1] & 0xC0u) == 0x80u) seq = 2u;
                else if ((c & 0xF0u) == 0xE0u && (p[1] & 0xC0u) == 0x80u &&
                         (p[2] & 0xC0u) == 0x80u) seq = 3u;
                else if ((c & 0xF8u) == 0xF0u && c <= 0xF4u &&
                         (p[1] & 0xC0u) == 0x80u && (p[2] & 0xC0u) == 0x80u &&
                         (p[3] & 0xC0u) == 0x80u) seq = 4u;
                if (seq > 0u) { fwrite(p, 1u, seq, fp); p += seq; }
                else          { fprintf(fp, "\\u%04x", (unsigned)c); p++; }
            }
        }
    }
    fputc('"', fp);
}

void ig_tool_json_str(const char *s) {
    ig_tool_json_fstr(stdout, s);
}

const char *ig_tool_json_skip_str(const char *p) {
    if (!p || *p != '"') return p;
    p++;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) p += 2;
        else p++;
    }
    return (*p == '"') ? (p + 1) : p;
}

int ig_tool_json_parse_str(const char *p, char *out, unsigned long cap) {
    if (out && cap > 0ul) out[0] = '\0';
    if (!p || *p != '"') return 0;
    p++;
    size_t pos = 0u;
    size_t lim = (size_t)cap;
    while (*p && *p != '"') {
        char ch = *p++;
        if (ch == '\\' && *p) {
            char e = *p++;
            if (e == 'n') ch = '\n';
            else if (e == 'r') ch = '\r';
            else if (e == 't') ch = '\t';
            else ch = e;
        }
        if (out && pos + 1u < lim) out[pos++] = ch;
    }
    if (out && lim > 0u) out[pos] = '\0';
    return 1;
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

/* ==================== Timing, File I/O, PATH & String Helpers ==================== */

double ig_tool_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

void ig_tool_sleep_ms(int ms) {
    if (ms <= 0) return;
    struct timespec ts;
    ts.tv_sec  = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    (void)nanosleep(&ts, NULL);
}

uint8_t *ig_tool_read_file(const char *path, size_t max_bytes, size_t *out_len) {
    if (out_len) *out_len = 0u;
    if (!path || !path[0]) return NULL;
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 0L || (max_bytes > 0u && (size_t)sz > max_bytes)) { fclose(fp); return NULL; }
    rewind(fp);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return NULL; }
    size_t rd = (sz > 0L) ? fread(buf, 1u, (size_t)sz, fp) : 0u;
    fclose(fp);
    buf[rd] = '\0';
    if (out_len) *out_len = rd;
    return buf;
}

bool ig_tool_find_in_path(const char *exe, char *out, size_t cap) {
    if (!exe || !exe[0]) return false;
    if (strchr(exe, '/') != NULL) {
        if (access(exe, X_OK) == 0) {
            if (out && cap > 0u) snprintf(out, cap, "%s", exe);
            return true;
        }
        return false;
    }
    const char *path = getenv("PATH");
    if (!path || !path[0]) path = "/usr/local/bin:/usr/bin:/bin";
    size_t elen = strlen(exe);
    const char *p = path;
    while (*p) {
        const char *col = strchr(p, ':');
        size_t dlen = col ? (size_t)(col - p) : strlen(p);
        char cand[1024];
        if (dlen == 0u) {
            snprintf(cand, sizeof(cand), "./%s", exe);
        } else if (dlen + elen + 2u < sizeof(cand)) {
            memcpy(cand, p, dlen);
            cand[dlen] = '/';
            memcpy(cand + dlen + 1u, exe, elen + 1u);
        } else {
            cand[0] = '\0';
        }
        if (cand[0] && access(cand, X_OK) == 0) {
            if (out && cap > 0u) snprintf(out, cap, "%s", cand);
            return true;
        }
        if (!col) break;
        p = col + 1;
    }
    return false;
}

bool ig_tool_str_icontains(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0u;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

int ig_tool_split_csv(const char *csv, char out[][128], int max_n) {
    int n = 0;
    const char *p = csv;
    while (p && *p && n < max_n) {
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

void ig_tool_sv_free(ig_tool_strvec_t *v) {
    for (size_t i = 0u; i < v->count; i++) free(v->items[i]);
    free(v->items);
    v->items = NULL;
    v->count = 0u;
    v->cap   = 0u;
}

bool ig_tool_sv_push(ig_tool_strvec_t *v, const char *s) {
    if (v->count >= v->cap) {
        size_t nc = v->cap ? v->cap * 2u : 32u;
        char **ni = (char **)realloc(v->items, nc * sizeof(char *));
        if (!ni) return false;
        v->items = ni;
        v->cap   = nc;
    }
    size_t n = strlen(s);
    char *cp = (char *)malloc(n + 1u);
    if (!cp) return false;
    memcpy(cp, s, n + 1u);
    v->items[v->count++] = cp;
    return true;
}

static bool util_ends_with(const char *s, const char *suf) {
    size_t sl = strlen(s), fl = strlen(suf);
    return sl >= fl && strcmp(s + sl - fl, suf) == 0;
}

static int util_cmp_strptr(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

void ig_tool_collect_c_sources(const char *dir, ig_tool_strvec_t *out, int depth) {
    if (depth > 8 || out->count >= 2048u) return;
    size_t start_n = out->count;
    DIR *dp = opendir(dir);
    if (!dp) return;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        const char *nm = de->d_name;
        if (nm[0] == '.') continue;
        char path[512];
        int n = snprintf(path, sizeof(path), "%s/%s", dir, nm);
        if (n <= 0 || (size_t)n >= sizeof(path)) continue;
        struct stat st;
        if (stat(path, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (strcmp(nm, "build") == 0 || strcmp(nm, "bin") == 0 ||
                strcmp(nm, "dist") == 0 || strcmp(nm, "node_modules") == 0 ||
                strcmp(nm, "chunks") == 0 || strcmp(nm, "shaders") == 0) continue;
            ig_tool_collect_c_sources(path, out, depth + 1);
        } else if (S_ISREG(st.st_mode)) {
            if (util_ends_with(nm, ".spv.h") || util_ends_with(nm, "_z.h")) continue;
            if (util_ends_with(nm, ".c") || util_ends_with(nm, ".h")) {
                (void)ig_tool_sv_push(out, path);
            }
        }
    }
    closedir(dp);
    if (depth == 0 && out->count > start_n + 1u) {
        qsort(out->items + start_n, out->count - start_n, sizeof(char *), util_cmp_strptr);
    }
}

/* ==================== Zero-Alloc TOON (text/toon) Emitter ==================== */

static void toon_indent(FILE *fp, int indent) {
    for (int i = 0; i < indent; i++) fputc(' ', fp);
}

static bool toon_needs_quote(const char *s) {
    if (!s || !s[0]) return true;
    size_t len = strlen(s);
    if (s[0] == ' ' || s[0] == '\t' || s[len - 1u] == ' ' || s[len - 1u] == '\t') return true;
    if (s[0] == '-' && (len == 1u || s[1] == ' ')) return true;
    if (strcmp(s, "true") == 0 || strcmp(s, "false") == 0 || strcmp(s, "null") == 0) return true;
    for (size_t i = 0u; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x20u || c == 0x7Fu ||
            c == ',' || c == ':' || c == '"' || c == '\\' ||
            c == '[' || c == ']' || c == '{' || c == '}') {
            return true;
        }
    }
    return false;
}

void ig_toon_fstr(FILE *fp, const char *s) {
    if (!s || !s[0]) {
        fputs("\"\"", fp);
        return;
    }
    if (toon_needs_quote(s)) {
        ig_tool_json_fstr(fp, s);
    } else {
        fputs(s, fp);
    }
}


/* ==================== Lossless JSON -> TOON Converter ==================== */

static const char *j2t_ws(const char *p) {
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    return p;
}

static const char *j2t_skip_val(const char *p, int depth) {
    p = j2t_ws(p);
    if (!*p || depth > 32) return p;
    if (*p == '"') return ig_tool_json_skip_str(p);
    if (*p == '{' || *p == '[') {
        char close = (*p == '{') ? '}' : ']';
        p = j2t_ws(p + 1);
        while (*p && *p != close) {
            if (*p == '"') p = ig_tool_json_skip_str(p);
            else if (*p == '{' || *p == '[') p = j2t_skip_val(p, depth + 1);
            else p++;
        }
        return (*p == close) ? (p + 1) : p;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']' &&
           *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') p++;
    return p;
}

static bool j2t_is_prim(const char *p) {
    p = j2t_ws(p);
    return *p && *p != '{' && *p != '[';
}

static bool j2t_is_short_prim_arr(const char *p) {
    p = j2t_ws(p);
    if (*p != '[') return false;
    const char *q = j2t_ws(p + 1);
    int cnt = 0;
    while (*q && *q != ']') {
        if (!j2t_is_prim(q) || ++cnt > 8) return false;
        q = j2t_ws(j2t_skip_val(q, 0));
        if (*q == ',') q = j2t_ws(q + 1);
    }
    return *q == ']';
}

static const char *j2t_emit_prim(FILE *fp, const char *p) {
    p = j2t_ws(p);
    if (*p == '[') {
        const char *q = j2t_ws(p + 1);
        fputc('[', fp);
        int idx = 0;
        while (*q && *q != ']') {
            if (idx++ > 0) fputc(' ', fp);
            q = j2t_ws(j2t_emit_prim(fp, q));
            if (*q == ',') q = j2t_ws(q + 1);
        }
        fputc(']', fp);
        return (*q == ']') ? (q + 1) : q;
    }
    if (*p == '"') {
        const char *end = ig_tool_json_skip_str(p);
        size_t raw_len = (size_t)(end - p);
        char stack_buf[512];
        char *buf = (raw_len < sizeof(stack_buf)) ? stack_buf : (char *)malloc(raw_len + 1u);
        if (!buf) { fwrite(p, 1u, raw_len, fp); return end; }
        (void)ig_tool_json_parse_str(p, buf, (unsigned long)(raw_len + 1u));
        ig_toon_fstr(fp, buf);
        if (buf != stack_buf) free(buf);
        return end;
    }
    const char *end = j2t_skip_val(p, 0);
    fwrite(p, 1u, (size_t)(end - p), fp);
    return end;
}

#define J2T_MAX_COLS 24

static bool j2t_check_uniform_table(const char *arr_start, size_t *out_count,
                                    char cols[J2T_MAX_COLS][48], int *out_ncols) {
    *out_count = 0u;
    *out_ncols = 0;
    const char *p = j2t_ws(arr_start + 1);
    if (*p == ']') return false;
    size_t count = 0u;
    int ncols = 0;
    while (*p && *p != ']') {
        p = j2t_ws(p);
        if (*p != '{') return false;
        p = j2t_ws(p + 1);
        int ci = 0;
        while (*p && *p != '}') {
            p = j2t_ws(p);
            if (*p != '"') return false;
            char kbuf[48];
            if (!ig_tool_json_parse_str(p, kbuf, sizeof(kbuf))) return false;
            p = j2t_ws(ig_tool_json_skip_str(p));
            if (*p != ':') return false;
            p = j2t_ws(p + 1);
            if (!j2t_is_prim(p) && !j2t_is_short_prim_arr(p)) return false;
            p = j2t_ws(j2t_skip_val(p, 0));
            if (count == 0u) {
                if (ci >= J2T_MAX_COLS) return false;
                snprintf(cols[ci], sizeof(cols[0]), "%s", kbuf);
            } else {
                if (ci >= ncols || strcmp(cols[ci], kbuf) != 0) return false;
            }
            ci++;
            if (*p == ',') p++;
        }
        if (*p != '}') return false;
        if (count == 0u) {
            if (ci == 0) return false;
            ncols = ci;
        } else if (ci != ncols) {
            return false;
        }
        count++;
        p = j2t_ws(p + 1);
        if (*p == ',') p++;
    }
    if (*p != ']' || count == 0u) return false;
    *out_count = count;
    *out_ncols = ncols;
    return true;
}

static bool j2t_check_prim_array(const char *arr_start, size_t *out_count) {
    *out_count = 0u;
    const char *p = j2t_ws(arr_start + 1);
    size_t count = 0u;
    while (*p && *p != ']') {
        if (!j2t_is_prim(p)) return false;
        p = j2t_ws(j2t_skip_val(p, 0));
        count++;
        if (*p == ',') p = j2t_ws(p + 1);
    }
    if (*p != ']') return false;
    *out_count = count;
    return true;
}

static size_t j2t_count_array(const char *arr_start) {
    const char *p = j2t_ws(arr_start + 1);
    size_t count = 0u;
    while (*p && *p != ']') {
        p = j2t_ws(j2t_skip_val(p, 0));
        count++;
        if (*p == ',') p = j2t_ws(p + 1);
    }
    return count;
}

static const char *j2t_emit_obj(FILE *fp, const char *p, int indent, int depth);

static const char *j2t_emit_arr(FILE *fp, const char *key, const char *p, int indent, int depth) {
    if (depth > 24) return j2t_skip_val(p, depth);
    size_t cnt = 0u;
    char cols[J2T_MAX_COLS][48];
    int ncols = 0;

    if (j2t_check_uniform_table(p, &cnt, cols, &ncols)) {
        toon_indent(fp, indent);
        if (key) fputs(key, fp);
        fprintf(fp, "[%zu]{", cnt);
        for (int i = 0; i < ncols; i++) {
            if (i > 0) fputc(',', fp);
            fputs(cols[i], fp);
        }
        fputs("}:\n", fp);
        const char *q = j2t_ws(p + 1);
        while (*q && *q != ']') {
            q = j2t_ws(q);
            if (*q == '{') {
                q = j2t_ws(q + 1);
                toon_indent(fp, indent + 2);
                int ci = 0;
                while (*q && *q != '}') {
                    q = j2t_ws(ig_tool_json_skip_str(q));
                    if (*q == ':') q = j2t_ws(q + 1);
                    if (ci > 0) fputc(',', fp);
                    q = j2t_ws(j2t_emit_prim(fp, q));
                    ci++;
                    if (*q == ',') q = j2t_ws(q + 1);
                }
                fputc('\n', fp);
                if (*q == '}') q = j2t_ws(q + 1);
            }
            if (*q == ',') q = j2t_ws(q + 1);
        }
        return (*q == ']') ? (q + 1) : q;
    }

    if (j2t_check_prim_array(p, &cnt)) {
        toon_indent(fp, indent);
        if (key) fputs(key, fp);
        if (cnt == 0u) {
            fputs("[0]:\n", fp);
            return j2t_skip_val(p, depth);
        }
        fprintf(fp, "[%zu]: ", cnt);
        const char *q = j2t_ws(p + 1);
        size_t idx = 0u;
        while (*q && *q != ']') {
            if (idx++ > 0u) fputc(',', fp);
            q = j2t_ws(j2t_emit_prim(fp, q));
            if (*q == ',') q = j2t_ws(q + 1);
        }
        fputc('\n', fp);
        return (*q == ']') ? (q + 1) : q;
    }

    cnt = j2t_count_array(p);
    toon_indent(fp, indent);
    if (key) fputs(key, fp);
    fprintf(fp, "[%zu]:\n", cnt);
    const char *q = j2t_ws(p + 1);
    while (*q && *q != ']') {
        q = j2t_ws(q);
        if (*q == '{') {
            const char *op = j2t_ws(q + 1);
            if (*op == '}') {
                toon_indent(fp, indent + 2);
                fputs("- {}\n", fp);
                q = op + 1;
            } else {
                toon_indent(fp, indent + 2);
                fputs("- ", fp);
                bool first_f = true;
                while (*op && *op != '}') {
                    op = j2t_ws(op);
                    if (*op != '"') break;
                    char kbuf[64];
                    (void)ig_tool_json_parse_str(op, kbuf, sizeof(kbuf));
                    op = j2t_ws(ig_tool_json_skip_str(op));
                    if (*op == ':') op = j2t_ws(op + 1);
                    if (!first_f) toon_indent(fp, indent + 4);
                    first_f = false;
                    if (*op == '{') {
                        fprintf(fp, "%s:\n", kbuf);
                        op = j2t_emit_obj(fp, op, indent + 6, depth + 1);
                    } else if (*op == '[') {
                        if (j2t_ws(op + 1)[0] == ']') {
                            fprintf(fp, "%s[0]:\n", kbuf);
                            op = j2t_skip_val(op, depth + 1);
                        } else {
                            /* key already unindented on first line */
                            fprintf(fp, "%s:\n", kbuf);
                            op = j2t_emit_arr(fp, NULL, op, indent + 6, depth + 1);
                        }
                    } else {
                        fprintf(fp, "%s: ", kbuf);
                        op = j2t_emit_prim(fp, op);
                        fputc('\n', fp);
                    }
                    op = j2t_ws(op);
                    if (*op == ',') op++;
                }
                q = (*op == '}') ? (op + 1) : op;
            }
        } else if (*q == '[') {
            q = j2t_emit_arr(fp, "-", q, indent + 2, depth + 1);
        } else {
            toon_indent(fp, indent + 2);
            fputs("- ", fp);
            q = j2t_emit_prim(fp, q);
            fputc('\n', fp);
        }
        q = j2t_ws(q);
        if (*q == ',') q++;
    }
    return (*q == ']') ? (q + 1) : q;
}

static const char *j2t_emit_obj(FILE *fp, const char *p, int indent, int depth) {
    if (depth > 24 || *p != '{') return j2t_skip_val(p, depth);
    p = j2t_ws(p + 1);
    while (*p && *p != '}') {
        if (*p != '"') break;
        char kbuf[96];
        (void)ig_tool_json_parse_str(p, kbuf, sizeof(kbuf));
        p = j2t_ws(ig_tool_json_skip_str(p));
        if (*p != ':') break;
        p = j2t_ws(p + 1);
        if (*p == '{') {
            toon_indent(fp, indent);
            fprintf(fp, "%s:\n", kbuf);
            p = j2t_emit_obj(fp, p, indent + 2, depth + 1);
        } else if (*p == '[') {
            p = j2t_emit_arr(fp, kbuf, p, indent, depth + 1);
        } else if (*p == '"') {
            const char *end = ig_tool_json_skip_str(p);
            size_t raw_len = (size_t)(end - p);
            char stack_buf[512];
            char *sbuf = (raw_len < sizeof(stack_buf)) ? stack_buf : (char *)malloc(raw_len + 1u);
            if (sbuf && ig_tool_json_parse_str(p, sbuf, (unsigned long)(raw_len + 1u)) &&
                strchr(sbuf, '\n') != NULL) {
                toon_indent(fp, indent);
                fprintf(fp, "%s: |\n", kbuf);
                const char *ls = sbuf;
                while (*ls) {
                    const char *nl = strchr(ls, '\n');
                    toon_indent(fp, indent + 2);
                    if (nl) {
                        fwrite(ls, 1u, (size_t)(nl - ls), fp);
                        fputc('\n', fp);
                        ls = nl + 1;
                    } else {
                        fputs(ls, fp);
                        fputc('\n', fp);
                        break;
                    }
                }
            } else {
                toon_indent(fp, indent);
                fprintf(fp, "%s: ", kbuf);
                if (sbuf) ig_toon_fstr(fp, sbuf);
                else      fwrite(p, 1u, raw_len, fp);
                fputc('\n', fp);
            }
            if (sbuf && sbuf != stack_buf) free(sbuf);
            p = end;
        } else {
            toon_indent(fp, indent);
            fprintf(fp, "%s: ", kbuf);
            p = j2t_emit_prim(fp, p);
            fputc('\n', fp);
        }
        p = j2t_ws(p);
        if (*p == ',') p = j2t_ws(p + 1);
    }
    return (*p == '}') ? (p + 1) : p;
}

bool ig_toon_from_json(FILE *fp, const char *json) {
    if (!fp || !json) return false;
    const char *p = j2t_ws(json);
    if (*p == '{') {
        (void)j2t_emit_obj(fp, p, 0, 0);
        return true;
    }
    if (*p == '[') {
        (void)j2t_emit_arr(fp, "items", p, 0, 0);
        return true;
    }
    return false;
}

static void toon_emit_lines(FILE *fp, const char *buf) {
    if (!buf || !buf[0]) return;
    /* Try whole buffer as one JSON document first (handles pretty-printed JSON like igni schema) */
    const char *first = j2t_ws(buf);
    if (*first == '{' || *first == '[') {
        const char *after = j2t_ws(j2t_skip_val(first, 0));
        if (*after == '\0') {
            (void)ig_toon_from_json(fp, first);
            return;
        }
    }
    /* Otherwise handle NDJSON (one JSON object per line, e.g. igni ctl batch/run) */
    int blocks = 0;
    const char *p = buf;
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (!*p) break;
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        while (len > 0u && p[len - 1u] == '\r') len--;
        if (len > 0u) {
            if (blocks++ > 0) fputs("---\n", fp);
            char *line = (char *)malloc(len + 1u);
            if (line) {
                memcpy(line, p, len);
                line[len] = '\0';
                if (!ig_toon_from_json(fp, line)) {
                    fputs(line, fp);
                    fputc('\n', fp);
                }
                free(line);
            }
        }
        if (!nl) break;
        p = nl + 1;
    }
}

void ig_toon_cap_begin(ig_toon_cap_t *c, bool want_toon) {
    c->fp = NULL;
    c->saved_fd = -1;
    c->active = false;
    if (!want_toon) return;
    fflush(stdout);
    int sfd = dup(STDOUT_FILENO);
    if (sfd < 0) return;
    FILE *tf = tmpfile();
    if (!tf) { close(sfd); return; }
    if (dup2(fileno(tf), STDOUT_FILENO) < 0) {
        fclose(tf);
        close(sfd);
        return;
    }
    c->fp = tf;
    c->saved_fd = sfd;
    c->active = true;
}

void ig_toon_cap_end(ig_toon_cap_t *c) {
    if (!c || !c->active) return;
    fflush(stdout);
    (void)dup2(c->saved_fd, STDOUT_FILENO);
    close(c->saved_fd);
    c->saved_fd = -1;
    c->active = false;

    FILE *tf = c->fp;
    c->fp = NULL;
    if (!tf) return;
    if (fseek(tf, 0, SEEK_END) == 0) {
        long sz = ftell(tf);
        if (sz > 0L) {
            rewind(tf);
            char *buf = (char *)malloc((size_t)sz + 1u);
            if (buf) {
                size_t rd = fread(buf, 1u, (size_t)sz, tf);
                buf[rd] = '\0';
                toon_emit_lines(stdout, buf);
                free(buf);
            }
        }
    }
    fclose(tf);
    fflush(stdout);
}
