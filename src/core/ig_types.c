#include "ig_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ==================== Pluggable Default Allocator ==================== */

static void *ig_std_realloc(void *ptr, size_t new_size, void *ud) {
    (void)ud;
    if (new_size == 0u) {
        free(ptr);
        return NULL;
    }
    return realloc(ptr, new_size);
}

static void ig_std_free(void *ptr, void *ud) {
    (void)ud;
    free(ptr);
}

ig_alloc_t ig_alloc_default(void) {
    ig_alloc_t a = { ig_std_realloc, ig_std_free, NULL };
    return a;
}

void *ig_mem_realloc(const ig_alloc_t *a, void *ptr, size_t new_size) {
    if (a && a->realloc_fn) return a->realloc_fn(ptr, new_size, a->ud);
    return ig_std_realloc(ptr, new_size, NULL);
}

void *ig_mem_calloc(const ig_alloc_t *a, size_t count, size_t elem_size) {
    size_t tot = count * elem_size;
    if (tot == 0u) tot = 1u;
    void *p = ig_mem_realloc(a, NULL, tot);
    if (p) memset(p, 0, tot);
    return p;
}

void ig_mem_free(const ig_alloc_t *a, void *ptr) {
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

ig_vec2_t ig_affine_apply_rect(ig_affine2d_t tf, ig_rect_t rect, ig_vec2_t local_pt) {
    float px = rect.x + rect.w * tf.ox;
    float py = rect.y + rect.h * tf.oy;
    float sx = tf.sx == 0.0f ? 1.0f : tf.sx;
    float sy = tf.sy == 0.0f ? 1.0f : tf.sy;
    float dx = (local_pt.x - px) * sx;
    float dy = (local_pt.y - py) * sy;
    float c = cosf(tf.rot_rad);
    float s = sinf(tf.rot_rad);
    ig_vec2_t out;
    out.x = px + (dx * c - dy * s) + tf.tx;
    out.y = py + (dx * s + dy * c) + tf.ty;
    return out;
}

bool ig_affine_invert_rect(ig_affine2d_t tf, ig_rect_t rect, ig_vec2_t world_pt, ig_vec2_t *out_local) {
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

static int ig_hex_nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

ig_rgba_t ig_rgba_hex(const char *hex, float alpha) {
    ig_rgba_t fallback = { 0.0f, 0.0f, 0.0f, ig_clampf(alpha, 0.0f, 1.0f) };
    if (!hex) return fallback;
    if (*hex == '#') hex++;
    size_t len = strlen(hex);
    if (len == 3u) {
        int r = ig_hex_nibble(hex[0]);
        int g = ig_hex_nibble(hex[1]);
        int b = ig_hex_nibble(hex[2]);
        if (r < 0 || g < 0 || b < 0) return fallback;
        return ig_rgba((float)(r * 17) / 255.0f, (float)(g * 17) / 255.0f,
                        (float)(b * 17) / 255.0f, ig_clampf(alpha, 0.0f, 1.0f));
    }
    if (len == 6u || len == 8u) {
        int r0 = ig_hex_nibble(hex[0]), r1 = ig_hex_nibble(hex[1]);
        int g0 = ig_hex_nibble(hex[2]), g1 = ig_hex_nibble(hex[3]);
        int b0 = ig_hex_nibble(hex[4]), b1 = ig_hex_nibble(hex[5]);
        if (r0 < 0 || r1 < 0 || g0 < 0 || g1 < 0 || b0 < 0 || b1 < 0) return fallback;
        float a = ig_clampf(alpha, 0.0f, 1.0f);
        if (len == 8u) {
            int a0 = ig_hex_nibble(hex[6]), a1 = ig_hex_nibble(hex[7]);
            if (a0 >= 0 && a1 >= 0) a = ((float)((a0 << 4) | a1) / 255.0f) * a;
        }
        return ig_rgba((float)((r0 << 4) | r1) / 255.0f,
                        (float)((g0 << 4) | g1) / 255.0f,
                        (float)((b0 << 4) | b1) / 255.0f, a);
    }
    return fallback;
}

/* ==================== Growable String Buffer ==================== */

void ig_str_buf_init(ig_str_buf_t *b, ig_alloc_t alloc) {
    if (!b) return;
    b->data  = NULL;
    b->len   = 0u;
    b->cap   = 0u;
    b->alloc = alloc.realloc_fn ? alloc : ig_alloc_default();
}

void ig_str_buf_free(ig_str_buf_t *b) {
    if (!b) return;
    if (b->data) ig_mem_free(&b->alloc, b->data);
    b->data = NULL;
    b->len  = 0u;
    b->cap  = 0u;
}

void ig_str_buf_clear(ig_str_buf_t *b) {
    if (!b) return;
    b->len = 0u;
    if (b->data && b->cap > 0u) b->data[0] = '\0';
}

bool ig_str_buf_reserve(ig_str_buf_t *b, size_t need) {
    if (!b) return false;
    size_t req = need + 1u;
    if (req <= b->cap) return true;
    size_t ncap = b->cap ? b->cap : 32u;
    while (ncap < req) ncap *= 2u;
    char *nd = (char *)ig_mem_realloc(&b->alloc, b->data, ncap);
    if (!nd) return false;
    b->data = nd;
    b->cap  = ncap;
    return true;
}

bool ig_str_buf_set(ig_str_buf_t *b, const char *s, size_t len) {
    if (!b) return false;
    if (!s) {
        ig_str_buf_clear(b);
        return true;
    }
    if (!ig_str_buf_reserve(b, len)) return false;
    if (len > 0u) memcpy(b->data, s, len);
    b->data[len] = '\0';
    b->len = len;
    return true;
}

bool ig_str_buf_set_cstr(ig_str_buf_t *b, const char *s) {
    return ig_str_buf_set(b, s, s ? strlen(s) : 0u);
}

bool ig_str_buf_append(ig_str_buf_t *b, const char *s, size_t len) {
    if (!b || !s || len == 0u) return b != NULL;
    if (!ig_str_buf_reserve(b, b->len + len)) return false;
    memcpy(b->data + b->len, s, len);
    b->len += len;
    b->data[b->len] = '\0';
    return true;
}

bool ig_str_buf_append_cstr(ig_str_buf_t *b, const char *s) {
    return s ? ig_str_buf_append(b, s, strlen(s)) : (b != NULL);
}

bool ig_str_vfmt(ig_str_buf_t *b, const char *fmt, va_list ap) {
    if (!b || !fmt) return false;
    va_list ap2;
    va_copy(ap2, ap);
    int need = vsnprintf(NULL, 0u, fmt, ap);
    if (need < 0) {
        va_end(ap2);
        return false;
    }
    if (!ig_str_buf_reserve(b, (size_t)need)) {
        va_end(ap2);
        return false;
    }
    vsnprintf(b->data, b->cap, fmt, ap2);
    va_end(ap2);
    b->len = (size_t)need;
    return true;
}

bool ig_str_fmt(ig_str_buf_t *b, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    bool ok = ig_str_vfmt(b, fmt, ap);
    va_end(ap);
    return ok;
}

const char *ig_str_buf_cstr(const ig_str_buf_t *b) {
    return (b && b->data) ? b->data : "";
}

const char *ig_cursor_name(ig_cursor_t cursor) {
    switch (cursor) {
        case IG_CURSOR_POINTER:     return "pointer";
        case IG_CURSOR_TEXT:        return "text";
        case IG_CURSOR_MOVE:        return "move";
        case IG_CURSOR_EW_RESIZE:   return "ew-resize";
        case IG_CURSOR_NS_RESIZE:   return "ns-resize";
        case IG_CURSOR_GRAB:        return "grab";
        case IG_CURSOR_GRABBING:    return "grabbing";
        case IG_CURSOR_NOT_ALLOWED: return "not-allowed";
        case IG_CURSOR_CROSSHAIR:   return "crosshair";
        case IG_CURSOR_INHERIT:
        case IG_CURSOR_DEFAULT:
        default:                     return "default";
    }
}

/* ==================== FNV-1a 64-bit Hash & Internal Helpers ==================== */

uint64_t ig_hash_bytes(const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < len; i++) {
        h ^= (uint64_t)p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

uint64_t ig_hash_str(const char *s) {
    return s ? ig_hash_bytes(s, strlen(s)) : 0ULL;
}

char *ig_strndup_alloc(const ig_alloc_t *a, const char *s, size_t len) {
    if (!s) return NULL;
    char *out = (char *)ig_mem_realloc(a, NULL, len + 1u);
    if (!out) return NULL;
    if (len > 0u) memcpy(out, s, len);
    out[len] = '\0';
    return out;
}

char *ig_strdup_alloc(const ig_alloc_t *a, const char *s) {
    return s ? ig_strndup_alloc(a, s, strlen(s)) : NULL;
}

bool ig_u32_vec_push(const ig_alloc_t *a, ig_u32_vec_t *v, uint32_t val) {
    if (!v) return false;
    for (uint32_t i = 0; i < v->count; i++) {
        if (v->data[i] == val) return true;
    }
    if (v->count >= v->cap) {
        uint32_t ncap = v->cap ? v->cap * 2u : 4u;
        uint32_t *nd = (uint32_t *)ig_mem_realloc(a, v->data, (size_t)ncap * sizeof(uint32_t));
        if (!nd) return false;
        v->data = nd;
        v->cap  = ncap;
    }
    v->data[v->count++] = val;
    return true;
}

void ig_u32_vec_remove_swap(ig_u32_vec_t *v, uint32_t val) {
    if (!v) return;
    for (uint32_t i = 0; i < v->count; i++) {
        if (v->data[i] == val) {
            v->data[i] = v->data[v->count - 1u];
            v->count--;
            return;
        }
    }
}
