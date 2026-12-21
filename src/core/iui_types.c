#include "iui_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ==================== Pluggable Default Allocator ==================== */

static void *iui_std_realloc(void *ptr, size_t new_size, void *ud) {
    (void)ud;
    if (new_size == 0u) {
        free(ptr);
        return NULL;
    }
    return realloc(ptr, new_size);
}

static void iui_std_free(void *ptr, void *ud) {
    (void)ud;
    free(ptr);
}

iui_alloc_t iui_alloc_default(void) {
    iui_alloc_t a = { iui_std_realloc, iui_std_free, NULL };
    return a;
}

void *iui_mem_realloc(const iui_alloc_t *a, void *ptr, size_t new_size) {
    if (a && a->realloc_fn) return a->realloc_fn(ptr, new_size, a->ud);
    return iui_std_realloc(ptr, new_size, NULL);
}

void *iui_mem_calloc(const iui_alloc_t *a, size_t count, size_t elem_size) {
    size_t tot = count * elem_size;
    if (tot == 0u) tot = 1u;
    void *p = iui_mem_realloc(a, NULL, tot);
    if (p) memset(p, 0, tot);
    return p;
}

void iui_mem_free(const iui_alloc_t *a, void *ptr) {
    if (!ptr) return;
    if (a && a->free_fn) {
        a->free_fn(ptr, a->ud);
    } else if (a && a->realloc_fn) {
        (void)a->realloc_fn(ptr, 0u, a->ud);
    } else {
        free(ptr);
    }
}

/* ==================== 2D Affine Transform Math ==================== */

iui_vec2_t iui_affine_apply_rect(iui_affine2d_t tf, iui_rect_t rect, iui_vec2_t local_pt) {
    float px = rect.x + rect.w * tf.ox;
    float py = rect.y + rect.h * tf.oy;
    float sx = tf.sx == 0.0f ? 1.0f : tf.sx;
    float sy = tf.sy == 0.0f ? 1.0f : tf.sy;
    float dx = (local_pt.x - px) * sx;
    float dy = (local_pt.y - py) * sy;
    float c = cosf(tf.rot_rad);
    float s = sinf(tf.rot_rad);
    iui_vec2_t out;
    out.x = px + (dx * c - dy * s) + tf.tx;
    out.y = py + (dx * s + dy * c) + tf.ty;
    return out;
}

bool iui_affine_invert_rect(iui_affine2d_t tf, iui_rect_t rect, iui_vec2_t world_pt, iui_vec2_t *out_local) {
    float sx = tf.sx == 0.0f ? 1.0f : tf.sx;
    float sy = tf.sy == 0.0f ? 1.0f : tf.sy;
    if (fabsf(sx) < 1e-6f || fabsf(sy) < 1e-6f) return false;
    float px = rect.x + rect.w * tf.ox;
    float py = rect.y + rect.h * tf.oy;
    float dx = world_pt.x - tf.tx - px;
    float dy = world_pt.y - tf.ty - py;
    float c = cosf(-tf.rot_rad);
    float s = sinf(-tf.rot_rad);
    float rx = dx * c - dy * s;
    float ry = dx * s + dy * c;
    if (out_local) {
        out_local->x = px + rx / sx;
        out_local->y = py + ry / sy;
    }
    return true;
}

/* ==================== Hex Color Parser ==================== */

static int iui_hex_nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

iui_rgba_t iui_rgba_hex(const char *hex, float alpha) {
    iui_rgba_t fallback = { 0.0f, 0.0f, 0.0f, iui_clampf(alpha, 0.0f, 1.0f) };
    if (!hex) return fallback;
    if (*hex == '#') hex++;
    size_t len = strlen(hex);
    if (len == 3u) {
        int r = iui_hex_nibble(hex[0]);
        int g = iui_hex_nibble(hex[1]);
        int b = iui_hex_nibble(hex[2]);
        if (r < 0 || g < 0 || b < 0) return fallback;
        return iui_rgba((float)(r * 17) / 255.0f, (float)(g * 17) / 255.0f,
                        (float)(b * 17) / 255.0f, iui_clampf(alpha, 0.0f, 1.0f));
    }
    if (len == 6u || len == 8u) {
        int r0 = iui_hex_nibble(hex[0]), r1 = iui_hex_nibble(hex[1]);
        int g0 = iui_hex_nibble(hex[2]), g1 = iui_hex_nibble(hex[3]);
        int b0 = iui_hex_nibble(hex[4]), b1 = iui_hex_nibble(hex[5]);
        if (r0 < 0 || r1 < 0 || g0 < 0 || g1 < 0 || b0 < 0 || b1 < 0) return fallback;
        float a = iui_clampf(alpha, 0.0f, 1.0f);
        if (len == 8u) {
            int a0 = iui_hex_nibble(hex[6]), a1 = iui_hex_nibble(hex[7]);
            if (a0 >= 0 && a1 >= 0) a = ((float)((a0 << 4) | a1) / 255.0f) * a;
        }
        return iui_rgba((float)((r0 << 4) | r1) / 255.0f,
                        (float)((g0 << 4) | g1) / 255.0f,
                        (float)((b0 << 4) | b1) / 255.0f, a);
    }
    return fallback;
}

/* ==================== Growable String Buffer ==================== */

void iui_str_buf_init(iui_str_buf_t *b, iui_alloc_t alloc) {
    if (!b) return;
    b->data  = NULL;
    b->len   = 0u;
    b->cap   = 0u;
    b->alloc = alloc.realloc_fn ? alloc : iui_alloc_default();
}

void iui_str_buf_free(iui_str_buf_t *b) {
    if (!b) return;
    if (b->data) iui_mem_free(&b->alloc, b->data);
    b->data = NULL;
    b->len  = 0u;
    b->cap  = 0u;
}

void iui_str_buf_clear(iui_str_buf_t *b) {
    if (!b) return;
    b->len = 0u;
    if (b->data && b->cap > 0u) b->data[0] = '\0';
}

bool iui_str_buf_reserve(iui_str_buf_t *b, size_t need) {
    if (!b) return false;
    size_t req = need + 1u;
    if (req <= b->cap) return true;
    size_t ncap = b->cap ? b->cap : 32u;
    while (ncap < req) ncap *= 2u;
    char *nd = (char *)iui_mem_realloc(&b->alloc, b->data, ncap);
    if (!nd) return false;
    b->data = nd;
    b->cap  = ncap;
    return true;
}

bool iui_str_buf_set(iui_str_buf_t *b, const char *s, size_t len) {
    if (!b) return false;
    if (!s) {
        iui_str_buf_clear(b);
        return true;
    }
    if (!iui_str_buf_reserve(b, len)) return false;
    if (len > 0u) memcpy(b->data, s, len);
    b->data[len] = '\0';
    b->len = len;
    return true;
}

bool iui_str_buf_set_cstr(iui_str_buf_t *b, const char *s) {
    return iui_str_buf_set(b, s, s ? strlen(s) : 0u);
}

bool iui_str_buf_append(iui_str_buf_t *b, const char *s, size_t len) {
    if (!b || !s || len == 0u) return b != NULL;
    if (!iui_str_buf_reserve(b, b->len + len)) return false;
    memcpy(b->data + b->len, s, len);
    b->len += len;
    b->data[b->len] = '\0';
    return true;
}

bool iui_str_buf_append_cstr(iui_str_buf_t *b, const char *s) {
    return s ? iui_str_buf_append(b, s, strlen(s)) : (b != NULL);
}

bool iui_str_vfmt(iui_str_buf_t *b, const char *fmt, va_list ap) {
    if (!b || !fmt) return false;
    va_list ap2;
    va_copy(ap2, ap);
    int need = vsnprintf(NULL, 0u, fmt, ap);
    if (need < 0) {
        va_end(ap2);
        return false;
    }
    if (!iui_str_buf_reserve(b, (size_t)need)) {
        va_end(ap2);
        return false;
    }
    vsnprintf(b->data, b->cap, fmt, ap2);
    va_end(ap2);
    b->len = (size_t)need;
    return true;
}

bool iui_str_fmt(iui_str_buf_t *b, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    bool ok = iui_str_vfmt(b, fmt, ap);
    va_end(ap);
    return ok;
}

const char *iui_str_buf_cstr(const iui_str_buf_t *b) {
    return (b && b->data) ? b->data : "";
}

const char *iui_cursor_name(iui_cursor_t cursor) {
    switch (cursor) {
        case IUI_CURSOR_POINTER:     return "pointer";
        case IUI_CURSOR_TEXT:        return "text";
        case IUI_CURSOR_MOVE:        return "move";
        case IUI_CURSOR_EW_RESIZE:   return "ew-resize";
        case IUI_CURSOR_NS_RESIZE:   return "ns-resize";
        case IUI_CURSOR_GRAB:        return "grab";
        case IUI_CURSOR_GRABBING:    return "grabbing";
        case IUI_CURSOR_NOT_ALLOWED: return "not-allowed";
        case IUI_CURSOR_CROSSHAIR:   return "crosshair";
        case IUI_CURSOR_INHERIT:
        case IUI_CURSOR_DEFAULT:
        default:                     return "default";
    }
}

/* ==================== FNV-1a 64-bit Hash & Internal Helpers ==================== */

uint64_t iui_hash_bytes(const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < len; i++) {
        h ^= (uint64_t)p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

uint64_t iui_hash_str(const char *s) {
    return s ? iui_hash_bytes(s, strlen(s)) : 0ULL;
}

char *iui_strndup_alloc(const iui_alloc_t *a, const char *s, size_t len) {
    if (!s) return NULL;
    char *out = (char *)iui_mem_realloc(a, NULL, len + 1u);
    if (!out) return NULL;
    if (len > 0u) memcpy(out, s, len);
    out[len] = '\0';
    return out;
}

char *iui_strdup_alloc(const iui_alloc_t *a, const char *s) {
    return s ? iui_strndup_alloc(a, s, strlen(s)) : NULL;
}

bool iui_u32_vec_push(const iui_alloc_t *a, iui_u32_vec_t *v, uint32_t val) {
    if (!v) return false;
    for (uint32_t i = 0; i < v->count; i++) {
        if (v->data[i] == val) return true;
    }
    if (v->count >= v->cap) {
        uint32_t ncap = v->cap ? v->cap * 2u : 4u;
        uint32_t *nd = (uint32_t *)iui_mem_realloc(a, v->data, (size_t)ncap * sizeof(uint32_t));
        if (!nd) return false;
        v->data = nd;
        v->cap  = ncap;
    }
    v->data[v->count++] = val;
    return true;
}

void iui_u32_vec_remove_swap(iui_u32_vec_t *v, uint32_t val) {
    if (!v) return;
    for (uint32_t i = 0; i < v->count; i++) {
        if (v->data[i] == val) {
            v->data[i] = v->data[v->count - 1u];
            v->count--;
            return;
        }
    }
}
