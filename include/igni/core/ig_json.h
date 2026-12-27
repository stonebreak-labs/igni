#ifndef IGNI_JSON_H
#define IGNI_JSON_H

/*
 * include/igni/core/ig_json.h — Freestanding Zero-Allocation ISO C11 JSON Slice Reader
 *
 * Zero heap allocations, zero OS/POSIX/stdio headers, 0 B binary cost when unused.
 * Designed for NDJSON / JSON-RPC wire protocols over `ig_channel_t`.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    IG_JSON_INVALID = 0,
    IG_JSON_NULL    = 1,
    IG_JSON_BOOL    = 2,
    IG_JSON_NUMBER  = 3,
    IG_JSON_STRING  = 4,
    IG_JSON_ARRAY   = 5,
    IG_JSON_OBJECT  = 6
} ig_jtype_t;

typedef struct {
    const char *ptr;
    size_t      len;
    ig_jtype_t  type;
} ig_jval_t;

static inline bool ig_json_is_ws_(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static inline int ig_json_hex_(char c) {
    if (c >= '0' && c <= '9') return (int)(c - '0');
    if (c >= 'a' && c <= 'f') return 10 + (int)(c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (int)(c - 'A');
    return -1;
}

static inline size_t ig_json_scan_str_(const char *s, size_t len, size_t pos, bool *ok) {
    if (pos >= len || s[pos] != '"') { *ok = false; return len; }
    pos++;
    while (pos < len) {
        char c = s[pos++];
        if (c == '\\') {
            if (pos >= len) { *ok = false; return len; }
            pos++;
        } else if (c == '"') {
            *ok = true;
            return pos;
        }
    }
    *ok = false;
    return len;
}

static inline ig_jval_t ig_json_scan_tok_(const char *s, size_t len, size_t *io_pos) {
    ig_jval_t bad = { NULL, 0u, IG_JSON_INVALID };
    size_t p = *io_pos;
    while (p < len && ig_json_is_ws_(s[p])) p++;
    if (p >= len) { *io_pos = p; return bad; }
    char c = s[p];
    if (c == '"') {
        bool ok = false;
        size_t e = ig_json_scan_str_(s, len, p, &ok);
        *io_pos = e;
        if (!ok) return bad;
        ig_jval_t r = { s + p, e - p, IG_JSON_STRING };
        return r;
    }
    if (c == '{' || c == '[') {
        char close_c = (c == '{') ? '}' : ']';
        size_t q = p + 1u;
        int depth = 1;
        while (q < len) {
            char k = s[q];
            if (k == '"') {
                bool ok = false;
                q = ig_json_scan_str_(s, len, q, &ok);
                if (!ok) { *io_pos = len; return bad; }
                continue;
            }
            if (k == '{' || k == '[') depth++;
            else if (k == '}' || k == ']') {
                depth--;
                if (depth == 0) {
                    if (k != close_c) { *io_pos = len; return bad; }
                    q++;
                    *io_pos = q;
                    ig_jval_t r = { s + p, q - p, (c == '{') ? IG_JSON_OBJECT : IG_JSON_ARRAY };
                    return r;
                }
            }
            q++;
        }
        *io_pos = len;
        return bad;
    }
    size_t q = p;
    while (q < len && !ig_json_is_ws_(s[q]) && s[q] != ',' && s[q] != '}' && s[q] != ']') q++;
    size_t n = q - p;
    *io_pos = q;
    if (n == 4u && s[p] == 'n' && s[p + 1u] == 'u' && s[p + 2u] == 'l' && s[p + 3u] == 'l') {
        ig_jval_t r = { s + p, 4u, IG_JSON_NULL };
        return r;
    }
    if (n == 4u && s[p] == 't' && s[p + 1u] == 'r' && s[p + 2u] == 'u' && s[p + 3u] == 'e') {
        ig_jval_t r = { s + p, 4u, IG_JSON_BOOL };
        return r;
    }
    if (n == 5u && s[p] == 'f' && s[p + 1u] == 'a' && s[p + 2u] == 'l' && s[p + 3u] == 's' && s[p + 4u] == 'e') {
        ig_jval_t r = { s + p, 5u, IG_JSON_BOOL };
        return r;
    }
    if (n > 0u && ((c >= '0' && c <= '9') || c == '-')) {
        ig_jval_t r = { s + p, n, IG_JSON_NUMBER };
        return r;
    }
    return bad;
}

/* Parse a root JSON value slice from `src[0..len-1]` (0 heap allocations). */
static inline ig_jval_t ig_json_parse(const char *src, size_t len) {
    ig_jval_t bad = { NULL, 0u, IG_JSON_INVALID };
    if (!src || len == 0u) return bad;
    size_t pos = 0u;
    return ig_json_scan_tok_(src, len, &pos);
}

/* Parse a NUL-terminated JSON string (0 heap allocations). */
static inline ig_jval_t ig_json_parse_cstr(const char *cstr) {
    if (!cstr) { ig_jval_t bad = { NULL, 0u, IG_JSON_INVALID }; return bad; }
    size_t n = 0u;
    while (cstr[n]) n++;
    return ig_json_parse(cstr, n);
}

static inline bool ig_json_is_valid(ig_jval_t v) { return v.type != IG_JSON_INVALID; }
static inline bool ig_json_is_null(ig_jval_t v)  { return v.type == IG_JSON_NULL; }

static inline size_t ig_json_emit_utf8_(uint32_t cp, char *out, size_t pos, size_t lim) {
    if (cp <= 0x7Fu) {
        if (pos < lim) out[pos] = (char)cp;
        return pos + 1u;
    }
    if (cp <= 0x7FFu) {
        if (pos + 1u < lim) {
            out[pos]      = (char)(0xC0u | (cp >> 6));
            out[pos + 1u] = (char)(0x80u | (cp & 0x3Fu));
            return pos + 2u;
        }
        return lim;
    }
    if (cp <= 0xFFFFu) {
        if (pos + 2u < lim) {
            out[pos]      = (char)(0xE0u | (cp >> 12));
            out[pos + 1u] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
            out[pos + 2u] = (char)(0x80u | (cp & 0x3Fu));
            return pos + 3u;
        }
        return lim;
    }
    if (cp <= 0x10FFFFu && pos + 3u < lim) {
        out[pos]      = (char)(0xF0u | (cp >> 18));
        out[pos + 1u] = (char)(0x80u | ((cp >> 12) & 0x3Fu));
        out[pos + 2u] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        out[pos + 3u] = (char)(0x80u | (cp & 0x3Fu));
        return pos + 4u;
    }
    return lim;
}

/* Decode & unescape a JSON string token into `out[0..cap-1]`. Leaves `out` untouched if not a string. */
static inline bool ig_json_str(ig_jval_t v, char *out, size_t cap) {
    if (v.type != IG_JSON_STRING || !v.ptr || v.len < 2u || !out || cap == 0u) return false;
    size_t lim = cap - 1u;
    size_t w = 0u;
    size_t i = 1u;
    size_t end = v.len - 1u;
    while (i < end && w < lim) {
        unsigned char c = (unsigned char)v.ptr[i++];
        if (c != '\\') {
            out[w++] = (char)c;
            continue;
        }
        if (i >= end) break;
        char e = v.ptr[i++];
        switch (e) {
            case '"':  out[w++] = '"';  break;
            case '\\': out[w++] = '\\'; break;
            case '/':  out[w++] = '/';  break;
            case 'b':  out[w++] = '\b'; break;
            case 'f':  out[w++] = '\f'; break;
            case 'n':  out[w++] = '\n'; break;
            case 'r':  out[w++] = '\r'; break;
            case 't':  out[w++] = '\t'; break;
            case 'u': {
                if (i + 4u <= end) {
                    int h0 = ig_json_hex_(v.ptr[i]),     h1 = ig_json_hex_(v.ptr[i + 1u]);
                    int h2 = ig_json_hex_(v.ptr[i + 2u]), h3 = ig_json_hex_(v.ptr[i + 3u]);
                    if (h0 >= 0 && h1 >= 0 && h2 >= 0 && h3 >= 0) {
                        uint32_t cp = (uint32_t)((h0 << 12) | (h1 << 8) | (h2 << 4) | h3);
                        i += 4u;
                        if (cp >= 0xD800u && cp <= 0xDBFFu && i + 6u <= end &&
                            v.ptr[i] == '\\' && v.ptr[i + 1u] == 'u') {
                            int l0 = ig_json_hex_(v.ptr[i + 2u]), l1 = ig_json_hex_(v.ptr[i + 3u]);
                            int l2 = ig_json_hex_(v.ptr[i + 4u]), l3 = ig_json_hex_(v.ptr[i + 5u]);
                            if (l0 >= 0 && l1 >= 0 && l2 >= 0 && l3 >= 0) {
                                uint32_t lo = (uint32_t)((l0 << 12) | (l1 << 8) | (l2 << 4) | l3);
                                if (lo >= 0xDC00u && lo <= 0xDFFFu) {
                                    cp = 0x10000u + (((cp - 0xD800u) << 10) | (lo - 0xDC00u));
                                    i += 6u;
                                }
                            }
                        }
                        w = ig_json_emit_utf8_(cp, out, w, lim);
                    }
                }
                break;
            }
            default: out[w++] = e; break;
        }
    }
    out[w] = '\0';
    return true;
}

/* Decode JSON string into `out` or copy `fallback` when missing/non-string; returns `out`. */
static inline const char *ig_json_str_or(ig_jval_t v, char *out, size_t cap, const char *fallback) {
    if (!out || cap == 0u) return fallback ? fallback : "";
    if (ig_json_str(v, out, cap)) return out;
    const char *fb = fallback ? fallback : "";
    size_t i = 0u;
    while (fb[i] && i + 1u < cap) { out[i] = fb[i]; i++; }
    out[i] = '\0';
    return out;
}

/* Zero-allocation exact match between a JSON string value and a NUL-terminated C literal. */
static inline bool ig_json_str_eq(ig_jval_t v, const char *lit) {
    if (v.type != IG_JSON_STRING || !v.ptr || v.len < 2u || !lit) return false;
    size_t klen = 0u;
    while (lit[klen]) klen++;
    bool has_esc = false;
    for (size_t i = 1u; i + 1u < v.len; i++) {
        if (v.ptr[i] == '\\') { has_esc = true; break; }
    }
    if (!has_esc) {
        if (v.len - 2u != klen) return false;
        for (size_t i = 0u; i < klen; i++) {
            if (v.ptr[1u + i] != lit[i]) return false;
        }
        return true;
    }
    char tmp[128];
    if (klen + 1u > sizeof(tmp) || !ig_json_str(v, tmp, sizeof(tmp))) return false;
    for (size_t i = 0u; i <= klen; i++) {
        if (tmp[i] != lit[i]) return false;
    }
    return true;
}

/* Iterate key/value pairs of a JSON object (`*cursor` initialized to 0). */
static inline bool ig_json_obj_next(ig_jval_t obj, size_t *cursor,
                                    ig_jval_t *out_key, ig_jval_t *out_val) {
    if (obj.type != IG_JSON_OBJECT || !obj.ptr || obj.len < 2u || !cursor) return false;
    size_t pos = (*cursor == 0u) ? 1u : *cursor;
    size_t end = obj.len - 1u;
    while (pos < end && (ig_json_is_ws_(obj.ptr[pos]) || obj.ptr[pos] == ',')) pos++;
    if (pos >= end || obj.ptr[pos] == '}') { *cursor = obj.len; return false; }
    ig_jval_t k = ig_json_scan_tok_(obj.ptr, end, &pos);
    if (k.type != IG_JSON_STRING) { *cursor = obj.len; return false; }
    while (pos < end && ig_json_is_ws_(obj.ptr[pos])) pos++;
    if (pos >= end || obj.ptr[pos] != ':') { *cursor = obj.len; return false; }
    pos++;
    ig_jval_t val = ig_json_scan_tok_(obj.ptr, end, &pos);
    *cursor = pos;
    if (val.type == IG_JSON_INVALID) return false;
    if (out_key) *out_key = k;
    if (out_val) *out_val = val;
    return true;
}

/* Depth-1 object lookup by key; safe on invalid/null inputs for clean `ig_json_get(ig_json_get(...))` chaining. */
static inline ig_jval_t ig_json_get(ig_jval_t obj, const char *key) {
    ig_jval_t bad = { NULL, 0u, IG_JSON_INVALID };
    if (obj.type != IG_JSON_OBJECT || !key) return bad;
    size_t cur = 0u;
    ig_jval_t k, val;
    while (ig_json_obj_next(obj, &cur, &k, &val)) {
        if (ig_json_str_eq(k, key)) return val;
    }
    return bad;
}

/* Iterate elements of a JSON array (`*cursor` initialized to 0). */
static inline bool ig_json_arr_next(ig_jval_t arr, size_t *cursor, ig_jval_t *out_elem) {
    if (arr.type != IG_JSON_ARRAY || !arr.ptr || arr.len < 2u || !cursor) return false;
    size_t pos = (*cursor == 0u) ? 1u : *cursor;
    size_t end = arr.len - 1u;
    while (pos < end && (ig_json_is_ws_(arr.ptr[pos]) || arr.ptr[pos] == ',')) pos++;
    if (pos >= end || arr.ptr[pos] == ']') { *cursor = arr.len; return false; }
    ig_jval_t el = ig_json_scan_tok_(arr.ptr, end, &pos);
    *cursor = pos;
    if (el.type == IG_JSON_INVALID) return false;
    if (out_elem) *out_elem = el;
    return true;
}

/* Locale-independent freestanding f64 number extraction. */
static inline double ig_json_f64(ig_jval_t v, double fallback) {
    if (v.type != IG_JSON_NUMBER || !v.ptr || v.len == 0u) return fallback;
    size_t i = 0u;
    bool neg = false;
    if (v.ptr[i] == '-') { neg = true; i++; }
    else if (v.ptr[i] == '+') { i++; }
    if (i >= v.len) return fallback;
    double res = 0.0;
    bool any = false;
    while (i < v.len && v.ptr[i] >= '0' && v.ptr[i] <= '9') {
        res = res * 10.0 + (double)(v.ptr[i++] - '0');
        any = true;
    }
    if (i < v.len && v.ptr[i] == '.') {
        i++;
        double scale = 0.1;
        while (i < v.len && v.ptr[i] >= '0' && v.ptr[i] <= '9') {
            res += (double)(v.ptr[i++] - '0') * scale;
            scale *= 0.1;
            any = true;
        }
    }
    if (!any) return fallback;
    if (i < v.len && (v.ptr[i] == 'e' || v.ptr[i] == 'E')) {
        i++;
        bool eneg = false;
        if (i < v.len && v.ptr[i] == '-') { eneg = true; i++; }
        else if (i < v.len && v.ptr[i] == '+') { i++; }
        int ep = 0;
        while (i < v.len && v.ptr[i] >= '0' && v.ptr[i] <= '9') {
            if (ep < 1000) ep = ep * 10 + (int)(v.ptr[i] - '0');
            i++;
        }
        double p10 = 1.0, base = 10.0;
        while (ep > 0) {
            if (ep & 1) p10 *= base;
            base *= base;
            ep >>= 1;
        }
        res = eneg ? (res / p10) : (res * p10);
    }
    return neg ? -res : res;
}

/* Signed 64-bit integer extraction (supports exact 64-bit ints and integral floats). */
static inline int64_t ig_json_i64(ig_jval_t v, int64_t fallback) {
    if (v.type != IG_JSON_NUMBER || !v.ptr || v.len == 0u) return fallback;
    size_t i = 0u;
    bool neg = false;
    if (v.ptr[i] == '-') { neg = true; i++; }
    else if (v.ptr[i] == '+') { i++; }
    if (i >= v.len || v.ptr[i] < '0' || v.ptr[i] > '9') return fallback;
    uint64_t acc = 0u;
    while (i < v.len && v.ptr[i] >= '0' && v.ptr[i] <= '9') {
        acc = acc * 10u + (uint64_t)(v.ptr[i++] - '0');
    }
    if (i < v.len && (v.ptr[i] == '.' || v.ptr[i] == 'e' || v.ptr[i] == 'E')) {
        return (int64_t)ig_json_f64(v, (double)fallback);
    }
    if (neg) {
        if (acc >= 9223372036854775808ULL) return (int64_t)(-9223372036854775807LL - 1LL);
        return -(int64_t)acc;
    }
    return (acc > 9223372036854775807ULL) ? 9223372036854775807LL : (int64_t)acc;
}

/* Boolean extraction (accepts JSON `true`/`false` or numeric `1`/`0`). */
static inline bool ig_json_bool(ig_jval_t v, bool fallback) {
    if (v.type == IG_JSON_BOOL && v.ptr && v.len > 0u) return v.ptr[0] == 't';
    if (v.type == IG_JSON_NUMBER) return ig_json_i64(v, fallback ? 1 : 0) != 0;
    return fallback;
}

#ifdef __cplusplus
}
#endif

#endif /* IGNI_JSON_H */
