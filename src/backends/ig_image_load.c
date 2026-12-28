#ifndef __wasm__
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#endif

#include "igni/backends/ig_image_load.h"
#include "igni/core/ig_async.h"
#include "igni/core/ig_backend.h"
#include "igni/core/ig_builder.h"
#include "igni/core/ig_resource.h"
#include "igni/core/ig_signal.h"

#include <string.h>

/* ==================== Cross-Platform WCAG-Calibrated Album/Image Accent Extractor ==================== */

typedef struct {
    ig_image_t img;
    ig_rgba_t  accent;
} ig_img_accent_entry_t;

static ig_img_accent_entry_t g_accent_ring[64];
static uint32_t              g_accent_ring_pos = 0u;

static void ig_img_record_accent_(ig_image_t img, ig_rgba_t accent) {
    if (ig_image_is_null(img)) return;
    for (uint32_t i = 0u; i < 64u; i++) {
        if (g_accent_ring[i].img == img) {
            g_accent_ring[i].accent = accent;
            return;
        }
    }
    uint32_t slot = g_accent_ring_pos & 63u;
    g_accent_ring_pos++;
    g_accent_ring[slot].img    = img;
    g_accent_ring[slot].accent = accent;
}

ig_rgba_t ig_image_last_accent(ig_image_t img) {
    ig_rgba_t zero = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (ig_image_is_null(img)) return zero;
    for (uint32_t i = 0u; i < 64u; i++) {
        if (g_accent_ring[i].img == img) return g_accent_ring[i].accent;
    }
    return zero;
}

static float ig_srgb_chan_lin_(float c) {
    if (c <= 0.0f) return 0.0f;
    if (c >= 1.0f) return 1.0f;
    if (c <= 0.04045f) return c * (1.0f / 12.92f);
    /* Accurate rational/polynomial sRGB EOTF (~0.0004 max err, 0 libm powf calls for wasm32 -nostdlib) */
    float x = (c + 0.055f) * (1.0f / 1.055f);
    float x2 = x * x;
    return x2 * (0.7152f + 0.2848f * x);
}

static float ig_rel_luma_(float r, float g, float b) {
    return 0.2126f * ig_srgb_chan_lin_(r) +
           0.7152f * ig_srgb_chan_lin_(g) +
           0.0722f * ig_srgb_chan_lin_(b);
}

static void ig_rgb_to_hsv_(float r, float g, float b, float *h, float *s, float *v) {
    float mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
    float mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    float d  = mx - mn;
    *v = mx;
    *s = (mx > 1e-5f) ? (d / mx) : 0.0f;
    if (d <= 1e-5f) { *h = 0.0f; return; }
    float hue = 0.0f;
    if (mx == r)      hue = (g - b) / d + (g < b ? 6.0f : 0.0f);
    else if (mx == g) hue = (b - r) / d + 2.0f;
    else              hue = (r - g) / d + 4.0f;
    *h = hue * (1.0f / 6.0f);
}

static void ig_hsv_to_rgb_(float h, float s, float v, float *r, float *g, float *b) {
    if (s <= 1e-5f) { *r = v; *g = v; *b = v; return; }
    float hh = (h - (float)(int)h) * 6.0f;
    if (hh < 0.0f) hh += 6.0f;
    int sector = (int)hh;
    float f = hh - (float)sector;
    float p = v * (1.0f - s);
    float q = v * (1.0f - s * f);
    float t = v * (1.0f - s * (1.0f - f));
    switch (sector % 6) {
        case 0:  *r = v; *g = t; *b = p; break;
        case 1:  *r = q; *g = v; *b = p; break;
        case 2:  *r = p; *g = v; *b = t; break;
        case 3:  *r = p; *g = q; *b = v; break;
        case 4:  *r = t; *g = p; *b = v; break;
        default: *r = v; *g = p; *b = q; break;
    }
}

ig_rgba_t ig_image_extract_accent(const uint8_t *rgba, uint32_t w, uint32_t h) {
    ig_rgba_t fallback = { 0.36f, 0.52f, 0.78f, 1.0f };
    if (!rgba || w == 0u || h == 0u) return fallback;

    float bin_w[12] = {0};
    float bin_r[12] = {0};
    float bin_g[12] = {0};
    float bin_b[12] = {0};
    float gray_w = 0.0f;

    uint32_t x0 = w > 8u ? (w / 10u) : 0u;
    uint32_t y0 = h > 8u ? (h / 10u) : 0u;
    uint32_t x1 = w > 8u ? (w - w / 10u) : w;
    uint32_t y1 = h > 8u ? (h - h / 10u) : h;
    uint32_t span_x = (x1 > x0) ? (x1 - x0) : w;
    uint32_t span_y = (y1 > y0) ? (y1 - y0) : h;
    uint32_t gx = span_x < 24u ? span_x : 24u;
    uint32_t gy = span_y < 24u ? span_y : 24u;
    if (gx == 0u) gx = 1u;
    if (gy == 0u) gy = 1u;

    for (uint32_t iy = 0u; iy < gy; iy++) {
        uint32_t py = y0 + (iy * span_y) / gy;
        if (py >= h) py = h - 1u;
        for (uint32_t ix = 0u; ix < gx; ix++) {
            uint32_t px = x0 + (ix * span_x) / gx;
            if (px >= w) px = w - 1u;
            const uint8_t *p = rgba + ((size_t)py * (size_t)w + (size_t)px) * 4u;
            if (p[3] < 128u) continue;
            float r = (float)p[0] * (1.0f / 255.0f);
            float g = (float)p[1] * (1.0f / 255.0f);
            float b = (float)p[2] * (1.0f / 255.0f);
            float hue = 0.0f, sat = 0.0f, val = 0.0f;
            ig_rgb_to_hsv_(r, g, b, &hue, &sat, &val);
            if (val < 0.08f || val > 0.97f) continue;
            if (sat >= 0.16f) {
                int bidx = (int)(hue * 12.0f);
                if (bidx < 0) bidx = 0;
                if (bidx > 11) bidx = 11;
                float wt = sat * (0.35f + 0.65f * val);
                bin_w[bidx] += wt;
                bin_r[bidx] += r * wt;
                bin_g[bidx] += g * wt;
                bin_b[bidx] += b * wt;
            } else {
                gray_w += 1.0f;
            }
        }
    }

    int best = -1;
    float best_w = 0.0f;
    for (int i = 0; i < 12; i++) {
        if (bin_w[i] > best_w) { best_w = bin_w[i]; best = i; }
    }

    float r = fallback.r, g = fallback.g, b = fallback.b;
    if (best >= 0 && best_w > 0.01f) {
        r = bin_r[best] / best_w;
        g = bin_g[best] / best_w;
        b = bin_b[best] / best_w;
    } else if (gray_w > 0.0f) {
        /* Monochrome cover: subtle cool slate tint */
        r = 0.42f; g = 0.50f; b = 0.66f;
    }

    /* Calibrate chroma & CIE relative luminance Y into [0.18, 0.25] (>= 3.1:1 on Dark AND Light) */
    float hue = 0.0f, sat = 0.0f, val = 0.0f;
    ig_rgb_to_hsv_(r, g, b, &hue, &sat, &val);
    if (best >= 0) {
        if (sat < 0.42f) sat = 0.42f;
        if (sat > 0.82f) sat = 0.82f;
    } else {
        if (sat > 0.36f) sat = 0.36f;
    }

    float lo = 0.15f, hi = 1.0f;
    for (int it = 0; it < 14; it++) {
        float mid = 0.5f * (lo + hi);
        ig_hsv_to_rgb_(hue, sat, mid, &r, &g, &b);
        float lum = ig_rel_luma_(r, g, b);
        if (lum < 0.19f)      lo = mid;
        else if (lum > 0.24f) hi = mid;
        else break;
    }
    ig_hsv_to_rgb_(hue, sat, 0.5f * (lo + hi), &r, &g, &b);
    ig_rgba_t out = { r, g, b, 1.0f };
    return out;
}

#ifdef __wasm__

/* ==================== WebAssembly Zero-Decoder Async Image Loader ==================== */

extern void ig_wasm_js_image_load_url(uint32_t req_id, const char *url_ptr,
                                      uint32_t url_len, uint32_t flags);
extern void ig_wasm_js_image_load_mem(uint32_t req_id, const uint8_t *bytes_ptr,
                                      uint32_t bytes_len, uint32_t flags);

#define IG_WASM_MAX_IMG_REQS 64u

typedef struct {
    bool                    active;
    bool                    cancelled;
    uint32_t                req_id;
    ig_ctx_t               *ctx;
    uint32_t                flags;
    ig_image_load_cb_t      cb;
    ig_image_load_cancel_fn on_cancel;
    void                   *ud;
} ig_wasm_img_req_t;

static ig_wasm_img_req_t g_img_reqs[IG_WASM_MAX_IMG_REQS];
static uint32_t          g_next_img_req_id = 1u;

static void wasm_img_scope_cleanup_(void *ud) {
    uint32_t rid = (uint32_t)(uintptr_t)ud;
    for (uint32_t i = 0u; i < IG_WASM_MAX_IMG_REQS; i++) {
        if (g_img_reqs[i].active && g_img_reqs[i].req_id == rid) {
            ig_ctx_t *ctx = g_img_reqs[i].ctx;
            ig_image_load_cancel_fn on_cancel = g_img_reqs[i].on_cancel;
            void *cb_ud = g_img_reqs[i].ud;
            g_img_reqs[i].cancelled = true;
            g_img_reqs[i].cb        = NULL;
            g_img_reqs[i].on_cancel = NULL;
            g_img_reqs[i].ctx       = NULL;
            if (on_cancel) on_cancel(ctx, cb_ud);
            return;
        }
    }
}

static uint32_t wasm_alloc_img_req(ig_ctx_t *ctx, uint32_t flags,
                                   ig_image_load_cb_t cb, ig_image_load_cancel_fn on_cancel,
                                   void *ud) {
    for (uint32_t i = 0u; i < IG_WASM_MAX_IMG_REQS; i++) {
        if (!g_img_reqs[i].active) {
            uint32_t id = g_next_img_req_id++;
            if (id == 0u) id = g_next_img_req_id++;
            g_img_reqs[i].active    = true;
            g_img_reqs[i].cancelled = false;
            g_img_reqs[i].req_id    = id;
            g_img_reqs[i].ctx       = ctx;
            g_img_reqs[i].flags     = flags;
            g_img_reqs[i].cb        = cb;
            g_img_reqs[i].on_cancel = on_cancel;
            g_img_reqs[i].ud        = ud;
            return id;
        }
    }
    return 0u;
}

__attribute__((export_name("ig_wasm_on_image_loaded")))
void ig_wasm_on_image_loaded(uint32_t req_id, uint32_t web_handle_id,
                             uint32_t w, uint32_t h, uint32_t ok) {
    for (uint32_t i = 0u; i < IG_WASM_MAX_IMG_REQS; i++) {
        if (g_img_reqs[i].active && g_img_reqs[i].req_id == req_id) {
            ig_wasm_img_req_t r = g_img_reqs[i];
            memset(&g_img_reqs[i], 0, sizeof(g_img_reqs[i]));
            if (r.cancelled || !r.ctx) return;
            ig_image_t img = IG_IMAGE_NULL;
            bool success = false;
            if (ok != 0u && web_handle_id != 0u && w > 0u && h > 0u && r.ctx) {
                ig_external_image_desc_t desc;
                memset(&desc, 0, sizeof(desc));
                desc.kind          = IG_EXT_IMAGE_WEB_HANDLE;
                desc.width         = w;
                desc.height        = h;
                desc.flags         = r.flags;
                desc.web_handle_id = web_handle_id;
                img = ig_image_create_external(r.ctx, &desc);
                success = !ig_image_is_null(img);
                if (success) {
                    ig_rgba_t def_acc = { 0.36f, 0.52f, 0.78f, 1.0f };
                    ig_img_record_accent_(img, def_acc);
                }
            }
            if (r.cb) {
                r.cb(r.ctx, img, success ? w : 0u, success ? h : 0u, success, r.ud);
            }
            return;
        }
    }
}

ig_image_t ig_image_load_file(ig_ctx_t *ctx, const char *path, uint32_t flags) {
    (void)ctx; (void)path; (void)flags;
    return IG_IMAGE_NULL;
}

ig_image_t ig_image_load_mem(ig_ctx_t *ctx, const uint8_t *bytes, size_t len, uint32_t flags) {
    (void)ctx; (void)bytes; (void)len; (void)flags;
    return IG_IMAGE_NULL;
}

bool ig_image_load_url_async_ex(ig_ctx_t *ctx, const char *url, uint32_t flags,
                                 const ig_image_load_url_opts_t *opts,
                                 ig_image_load_cb_t cb, void *ud) {
    if (!ctx || !url || !url[0]) return false;
    uint32_t rid = wasm_alloc_img_req(ctx, flags, cb, opts ? opts->on_cancel : NULL, ud);
    if (rid == 0u) return false;
    bool pushed = (opts && !ig_scope_is_null(opts->owner_scope) && ig_scope_is_alive(ctx, opts->owner_scope));
    if (pushed) ig_scope_push(ctx, opts->owner_scope);
    ig_on_cleanup(ctx, wasm_img_scope_cleanup_, (void *)(uintptr_t)rid);
    if (pushed) ig_scope_pop(ctx);
    ig_wasm_js_image_load_url(rid, url, (uint32_t)strlen(url), flags);
    return true;
}

bool ig_image_load_url_async(ig_ctx_t *ctx, const char *url, uint32_t flags,
                              ig_image_load_cb_t cb, void *ud) {
    return ig_image_load_url_async_ex(ctx, url, flags, NULL, cb, ud);
}

bool ig_image_load_mem_async(ig_ctx_t *ctx, const uint8_t *bytes, size_t len, uint32_t flags,
                              ig_image_load_cb_t cb, void *ud) {
    if (!ctx || !bytes || len == 0u || len > (size_t)UINT32_MAX) return false;
    uint32_t rid = wasm_alloc_img_req(ctx, flags, cb, NULL, ud);
    if (rid == 0u) return false;
    ig_wasm_js_image_load_mem(rid, bytes, (uint32_t)len, flags);
    return true;
}

uint32_t ig_image_load_active_count(void) {
    uint32_t cnt = 0u;
    for (uint32_t i = 0u; i < IG_WASM_MAX_IMG_REQS; i++) {
        if (g_img_reqs[i].active && !g_img_reqs[i].cancelled) cnt++;
    }
    return cnt;
}

#elif defined(IG_IMAGE_URL_ALIAS_ONLY)

ig_image_t ig_image_load_file(ig_ctx_t *ctx, const char *path, uint32_t flags) {
    (void)ctx; (void)path; (void)flags; return IG_IMAGE_NULL;
}
ig_image_t ig_image_load_mem(ig_ctx_t *ctx, const uint8_t *bytes, size_t len, uint32_t flags) {
    (void)ctx; (void)bytes; (void)len; (void)flags; return IG_IMAGE_NULL;
}
bool ig_image_load_url_async_ex(ig_ctx_t *ctx, const char *url, uint32_t flags,
                                 const ig_image_load_url_opts_t *opts,
                                 ig_image_load_cb_t cb, void *ud) {
    (void)ctx; (void)url; (void)flags; (void)opts; (void)cb; (void)ud; return false;
}
bool ig_image_load_url_async(ig_ctx_t *ctx, const char *url, uint32_t flags,
                              ig_image_load_cb_t cb, void *ud) {
    (void)ctx; (void)url; (void)flags; (void)cb; (void)ud; return false;
}
bool ig_image_load_mem_async(ig_ctx_t *ctx, const uint8_t *bytes, size_t len, uint32_t flags,
                              ig_image_load_cb_t cb, void *ud) {
    (void)ctx; (void)bytes; (void)len; (void)flags; (void)cb; (void)ud; return false;
}
uint32_t ig_image_load_active_count(void) { return 0u; }

#else /* Native Linux Host Loader (libpng16 + optional libjpeg/libwebp + async HTTP/HTTPS disk cache) */

#include <ctype.h>
#include <dlfcn.h>
#include <errno.h>
#include <netdb.h>
#include <png.h>
#include <pthread.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>

#ifdef IG_IMAGE_HAS_JPEG
#include <jpeglib.h>
#endif

#ifdef IG_IMAGE_HAS_WEBP
#include <webp/decode.h>
#endif

#define IG_IMG_LOAD_MAX_FILE_BYTES (64u * 1024u * 1024u)
#define IG_IMG_NET_MAX_BYTES       (16u * 1024u * 1024u)

/* ==================== Self-Contained SHA-256 for $XDG_CACHE_HOME Keys ==================== */

static inline uint32_t ig_rotr32_(uint32_t x, uint32_t n) {
    return (x >> n) | (x << (32u - n));
}

static void ig_sha256_block_(uint32_t st[8], const uint8_t blk[64]) {
    static const uint32_t k[64] = {
        0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
        0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
        0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
        0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
        0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
        0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
        0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
        0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffa,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
    };
    uint32_t w[64];
    for (int i = 0; i < 16; i++) {
        w[i] = ((uint32_t)blk[i * 4] << 24) | ((uint32_t)blk[i * 4 + 1] << 16) |
               ((uint32_t)blk[i * 4 + 2] << 8) | (uint32_t)blk[i * 4 + 3];
    }
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ig_rotr32_(w[i - 15], 7u) ^ ig_rotr32_(w[i - 15], 18u) ^ (w[i - 15] >> 3);
        uint32_t s1 = ig_rotr32_(w[i - 2], 17u) ^ ig_rotr32_(w[i - 2], 19u) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = st[0], b = st[1], c = st[2], d = st[3], e = st[4], f = st[5], g = st[6], h = st[7];
    for (int i = 0; i < 64; i++) {
        uint32_t S1 = ig_rotr32_(e, 6u) ^ ig_rotr32_(e, 11u) ^ ig_rotr32_(e, 25u);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + k[i] + w[i];
        uint32_t S0 = ig_rotr32_(a, 2u) ^ ig_rotr32_(a, 13u) ^ ig_rotr32_(a, 22u);
        uint32_t mj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + mj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    st[0] += a; st[1] += b; st[2] += c; st[3] += d;
    st[4] += e; st[5] += f; st[6] += g; st[7] += h;
}

static void ig_sha256_hex_(const char *data, size_t len, char out_hex[65]) {
    uint32_t st[8] = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
    };
    size_t off = 0u;
    while (len - off >= 64u) {
        ig_sha256_block_(st, (const uint8_t *)(data + off));
        off += 64u;
    }
    uint8_t tail[128];
    memset(tail, 0, sizeof(tail));
    size_t rem = len - off;
    if (rem > 0u) memcpy(tail, data + off, rem);
    tail[rem] = 0x80u;
    size_t pad_blocks = (rem >= 56u) ? 2u : 1u;
    uint64_t bits = (uint64_t)len * 8u;
    size_t end_off = pad_blocks * 64u - 8u;
    for (int i = 0; i < 8; i++) {
        tail[end_off + (size_t)i] = (uint8_t)(bits >> (56 - i * 8));
    }
    ig_sha256_block_(st, tail);
    if (pad_blocks == 2u) ig_sha256_block_(st, tail + 64u);
    static const char hx[] = "0123456789abcdef";
    for (int i = 0; i < 8; i++) {
        uint32_t v = st[i];
        out_hex[i * 8 + 0] = hx[(v >> 28) & 15u];
        out_hex[i * 8 + 1] = hx[(v >> 24) & 15u];
        out_hex[i * 8 + 2] = hx[(v >> 20) & 15u];
        out_hex[i * 8 + 3] = hx[(v >> 16) & 15u];
        out_hex[i * 8 + 4] = hx[(v >> 12) & 15u];
        out_hex[i * 8 + 5] = hx[(v >>  8) & 15u];
        out_hex[i * 8 + 6] = hx[(v >>  4) & 15u];
        out_hex[i * 8 + 7] = hx[(v >>  0) & 15u];
    }
    out_hex[64] = '\0';
}

/* ==================== PNG / JPEG / WebP Memory Decoders ==================== */

typedef struct {
    const uint8_t *data;
    size_t         len;
    size_t         pos;
} ig_png_mem_reader_t;

static void ig_png_mem_read_cb(png_structp png_ptr, png_bytep out, png_size_t count) {
    ig_png_mem_reader_t *r = (ig_png_mem_reader_t *)png_get_io_ptr(png_ptr);
    if (!r || r->pos > r->len || count > r->len - r->pos) {
        png_error(png_ptr, "truncated PNG stream");
        return;
    }
    memcpy(out, r->data + r->pos, count);
    r->pos += count;
}

static bool ig_decode_png_mem(const uint8_t *bytes, size_t len,
                               uint8_t **out_rgba, uint32_t *out_w, uint32_t *out_h) {
    if (!bytes || len < 8u || png_sig_cmp(bytes, 0u, 8u) != 0) return false;
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (!png) return false;
    png_infop info = png_create_info_struct(png);
    if (!info) {
        png_destroy_read_struct(&png, NULL, NULL);
        return false;
    }

    uint8_t *volatile rgba_v = NULL;
    png_bytep *volatile rows_v = NULL;
    if (setjmp(png_jmpbuf(png))) {
        free(rows_v);
        free(rgba_v);
        png_destroy_read_struct(&png, &info, NULL);
        return false;
    }

    ig_png_mem_reader_t reader = { bytes, len, 0u };
    png_set_user_limits(png, IG_IMAGE_MAX_DIM, IG_IMAGE_MAX_DIM);
    png_set_read_fn(png, &reader, ig_png_mem_read_cb);
    png_read_info(png, info);

    png_uint_32 w = png_get_image_width(png, info);
    png_uint_32 h = png_get_image_height(png, info);
    int bit_depth = png_get_bit_depth(png, info);
    int color_type = png_get_color_type(png, info);

    if (w == 0u || h == 0u || w > IG_IMAGE_MAX_DIM || h > IG_IMAGE_MAX_DIM) {
        png_destroy_read_struct(&png, &info, NULL);
        return false;
    }
    uint64_t nbytes = (uint64_t)w * (uint64_t)h * 4u;
    if (nbytes == 0u || nbytes > (uint64_t)UINT32_MAX) {
        png_destroy_read_struct(&png, &info, NULL);
        return false;
    }

    if (bit_depth == 16) png_set_strip_16(png);
    if (color_type == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8) png_set_expand_gray_1_2_4_to_8(png);
    if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
    if (color_type == PNG_COLOR_TYPE_RGB ||
        color_type == PNG_COLOR_TYPE_GRAY ||
        color_type == PNG_COLOR_TYPE_PALETTE) {
        png_set_filler(png, 0xFFu, PNG_FILLER_AFTER);
    }
    if (color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_GRAY_ALPHA) {
        png_set_gray_to_rgb(png);
    }
    png_read_update_info(png, info);
    if (png_get_rowbytes(png, info) != (size_t)w * 4u) {
        png_destroy_read_struct(&png, &info, NULL);
        return false;
    }

    uint8_t *rgba = (uint8_t *)malloc((size_t)nbytes);
    png_bytep *rows = (png_bytep *)malloc((size_t)h * sizeof(png_bytep));
    if (!rgba || !rows) {
        free(rows);
        free(rgba);
        png_destroy_read_struct(&png, &info, NULL);
        return false;
    }
    rgba_v = rgba;
    rows_v = rows;
    for (uint32_t y = 0u; y < (uint32_t)h; y++) {
        rows[y] = (png_bytep)(rgba + (size_t)y * (size_t)w * 4u);
    }
    png_read_image(png, rows);
    png_read_end(png, NULL);

    free(rows);
    png_destroy_read_struct(&png, &info, NULL);
    *out_rgba = rgba;
    *out_w    = (uint32_t)w;
    *out_h    = (uint32_t)h;
    return true;
}

#ifdef IG_IMAGE_HAS_JPEG
typedef struct {
    struct jpeg_error_mgr pub;
    jmp_buf               jb;
} ig_jpeg_err_t;

static void ig_jpeg_error_exit(j_common_ptr cinfo) {
    ig_jpeg_err_t *err = (ig_jpeg_err_t *)cinfo->err;
    longjmp(err->jb, 1);
}

static bool ig_decode_jpeg_mem(const uint8_t *bytes, size_t len,
                                uint8_t **out_rgba, uint32_t *out_w, uint32_t *out_h) {
    if (!bytes || len < 3u || bytes[0] != 0xFFu || bytes[1] != 0xD8u || bytes[2] != 0xFFu) {
        return false;
    }
    struct jpeg_decompress_struct cinfo;
    ig_jpeg_err_t jerr;
    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = ig_jpeg_error_exit;

    uint8_t *volatile rgba_v = NULL;
    uint8_t *volatile row_v  = NULL;
    if (setjmp(jerr.jb)) {
        free(row_v);
        free(rgba_v);
        jpeg_destroy_decompress(&cinfo);
        return false;
    }

    jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, bytes, (unsigned long)len);
    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK) {
        jpeg_destroy_decompress(&cinfo);
        return false;
    }
    if (cinfo.image_width == 0u || cinfo.image_height == 0u ||
        cinfo.image_width > IG_IMAGE_MAX_DIM || cinfo.image_height > IG_IMAGE_MAX_DIM) {
        jpeg_destroy_decompress(&cinfo);
        return false;
    }
    cinfo.out_color_space = JCS_RGB;
    jpeg_start_decompress(&cinfo);

    uint32_t w = (uint32_t)cinfo.output_width;
    uint32_t h = (uint32_t)cinfo.output_height;
    if (w == 0u || h == 0u || w > IG_IMAGE_MAX_DIM || h > IG_IMAGE_MAX_DIM) {
        jpeg_destroy_decompress(&cinfo);
        return false;
    }
    uint64_t nbytes = (uint64_t)w * (uint64_t)h * 4u;
    if (nbytes == 0u || nbytes > (uint64_t)UINT32_MAX) {
        jpeg_destroy_decompress(&cinfo);
        return false;
    }
    uint8_t *rgba = (uint8_t *)malloc((size_t)nbytes);
    uint8_t *row  = (uint8_t *)malloc((size_t)w * 3u);
    if (!rgba || !row) {
        free(row);
        free(rgba);
        jpeg_destroy_decompress(&cinfo);
        return false;
    }
    rgba_v = rgba;
    row_v  = row;

    while (cinfo.output_scanline < cinfo.output_height) {
        uint32_t y = (uint32_t)cinfo.output_scanline;
        JSAMPROW ptr = (JSAMPROW)row;
        jpeg_read_scanlines(&cinfo, &ptr, 1u);
        uint8_t *dst = rgba + (size_t)y * (size_t)w * 4u;
        for (uint32_t x = 0u; x < w; x++) {
            dst[x * 4u + 0u] = row[x * 3u + 0u];
            dst[x * 4u + 1u] = row[x * 3u + 1u];
            dst[x * 4u + 2u] = row[x * 3u + 2u];
            dst[x * 4u + 3u] = 255u;
        }
    }
    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    free(row);

    *out_rgba = rgba;
    *out_w    = w;
    *out_h    = h;
    return true;
}
#endif

#ifdef IG_IMAGE_HAS_WEBP
static bool ig_decode_webp_mem(const uint8_t *bytes, size_t len,
                                uint8_t **out_rgba, uint32_t *out_w, uint32_t *out_h) {
    if (!bytes || len < 12u ||
        memcmp(bytes, "RIFF", 4u) != 0 || memcmp(bytes + 8u, "WEBP", 4u) != 0) {
        return false;
    }
    int w = 0, h = 0;
    if (!WebPGetInfo(bytes, len, &w, &h) || w <= 0 || h <= 0 ||
        (uint32_t)w > IG_IMAGE_MAX_DIM || (uint32_t)h > IG_IMAGE_MAX_DIM) {
        return false;
    }
    uint8_t *dec = WebPDecodeRGBA(bytes, len, &w, &h);
    if (!dec) return false;
    if (w <= 0 || h <= 0 || (uint32_t)w > IG_IMAGE_MAX_DIM || (uint32_t)h > IG_IMAGE_MAX_DIM ||
        (uint64_t)(uint32_t)w * (uint64_t)(uint32_t)h * 4u > (uint64_t)UINT32_MAX) {
        WebPFree(dec);
        return false;
    }
    size_t nbytes = (size_t)w * (size_t)h * 4u;
    uint8_t *rgba = (uint8_t *)malloc(nbytes);
    if (!rgba) {
        WebPFree(dec);
        return false;
    }
    memcpy(rgba, dec, nbytes);
    WebPFree(dec);
    *out_rgba = rgba;
    *out_w    = (uint32_t)w;
    *out_h    = (uint32_t)h;
    return true;
}
#endif

static bool ig_decode_any_rgba_(const uint8_t *bytes, size_t len,
                                uint8_t **out_rgba, uint32_t *out_w, uint32_t *out_h) {
    *out_rgba = NULL;
    *out_w    = 0u;
    *out_h    = 0u;
    if (!bytes || len < 8u) return false;
    if (png_sig_cmp(bytes, 0u, 8u) == 0) {
        return ig_decode_png_mem(bytes, len, out_rgba, out_w, out_h);
    }
#ifdef IG_IMAGE_HAS_JPEG
    if (bytes[0] == 0xFFu && bytes[1] == 0xD8u && bytes[2] == 0xFFu) {
        return ig_decode_jpeg_mem(bytes, len, out_rgba, out_w, out_h);
    }
#endif
#ifdef IG_IMAGE_HAS_WEBP
    if (len >= 12u && memcmp(bytes, "RIFF", 4u) == 0 && memcmp(bytes + 8u, "WEBP", 4u) == 0) {
        return ig_decode_webp_mem(bytes, len, out_rgba, out_w, out_h);
    }
#endif
    return false;
}

static bool ig_read_file_bytes_(const char *path, uint8_t **out_buf, size_t *out_len) {
    *out_buf = NULL;
    *out_len = 0u;
    if (!path || !path[0]) return false;
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return false; }
    long fsz = ftell(fp);
    if (fsz <= 0 || (uint64_t)fsz > (uint64_t)IG_IMG_LOAD_MAX_FILE_BYTES) {
        fclose(fp);
        return false;
    }
    if (fseek(fp, 0, SEEK_SET) != 0) { fclose(fp); return false; }
    uint8_t *buf = (uint8_t *)malloc((size_t)fsz);
    if (!buf) { fclose(fp); return false; }
    size_t got = fread(buf, 1u, (size_t)fsz, fp);
    fclose(fp);
    if (got != (size_t)fsz) { free(buf); return false; }
    *out_buf = buf;
    *out_len = got;
    return true;
}

ig_image_t ig_image_load_mem(ig_ctx_t *ctx, const uint8_t *bytes, size_t len, uint32_t flags) {
    if (!ctx || !bytes || len < 8u) return IG_IMAGE_NULL;
    uint8_t *rgba = NULL;
    uint32_t w = 0u, h = 0u;
    if (!ig_decode_any_rgba_(bytes, len, &rgba, &w, &h) || !rgba) {
        free(rgba);
        return IG_IMAGE_NULL;
    }
    ig_rgba_t acc = ig_image_extract_accent(rgba, w, h);
    ig_image_t img = ig_image_create_rgba8(ctx, rgba, w, h, flags);
    free(rgba);
    if (!ig_image_is_null(img)) ig_img_record_accent_(img, acc);
    return img;
}

ig_image_t ig_image_load_file(ig_ctx_t *ctx, const char *path, uint32_t flags) {
    if (!ctx || !path || !path[0]) return IG_IMAGE_NULL;
    uint8_t *buf = NULL;
    size_t len = 0u;
    if (!ig_read_file_bytes_(path, &buf, &len)) return IG_IMAGE_NULL;
    ig_image_t img = ig_image_load_mem(ctx, buf, len, flags);
    free(buf);
    return img;
}

/* ==================== HTTP / HTTPS Fetch + $XDG_CACHE_HOME Disk Cache ==================== */

typedef struct {
    uint8_t *data;
    size_t   len;
    size_t   cap;
    bool     overflow;
} ig_img_buf_t;

static bool ig_img_buf_append_(ig_img_buf_t *b, const uint8_t *src, size_t n) {
    if (!b || b->overflow) return false;
    if (n == 0u) return true;
    if (b->len + n > IG_IMG_NET_MAX_BYTES) { b->overflow = true; return false; }
    if (b->len + n > b->cap) {
        size_t ncap = b->cap ? b->cap * 2u : 16384u;
        while (ncap < b->len + n) ncap *= 2u;
        if (ncap > IG_IMG_NET_MAX_BYTES) ncap = IG_IMG_NET_MAX_BYTES;
        uint8_t *nb = (uint8_t *)realloc(b->data, ncap);
        if (!nb) { b->overflow = true; return false; }
        b->data = nb;
        b->cap  = ncap;
    }
    memcpy(b->data + b->len, src, n);
    b->len += n;
    return true;
}

static void ig_img_cache_path_(const char *url, char *out, size_t cap) {
    char hex[65];
    ig_sha256_hex_(url, strlen(url), hex);
    char base[512];
    const char *xdg = getenv("XDG_CACHE_HOME");
    const char *home = getenv("HOME");
    if (xdg && xdg[0]) {
        snprintf(base, sizeof(base), "%s/igni", xdg);
    } else if (home && home[0]) {
        char hc[384];
        snprintf(hc, sizeof(hc), "%s/.cache", home);
        (void)mkdir(hc, 0700);
        snprintf(base, sizeof(base), "%.370s/igni", hc);
    } else {
        snprintf(base, sizeof(base), "/tmp/igni-cache-%u", (unsigned)getuid());
    }
    (void)mkdir(base, 0700);
    char img_dir[480];
    snprintf(img_dir, sizeof(img_dir), "%.440s/img", base);
    (void)mkdir(img_dir, 0700);
    snprintf(out, cap, "%.480s/%.64s.img", img_dir, hex);
}

static void ig_img_cache_write_atomic_(const char *cache_path, const uint8_t *bytes, size_t len) {
    if (!cache_path || !cache_path[0] || !bytes || len < 8u) return;
    static uint32_t s_seq = 0u;
    uint32_t seq = __sync_fetch_and_add(&s_seq, 1u);
    char tmp[640];
    snprintf(tmp, sizeof(tmp), "%.580s.tmp.%u.%u", cache_path, (unsigned)getpid(), (unsigned)seq);
    FILE *fp = fopen(tmp, "wb");
    if (!fp) return;
    size_t wr = fwrite(bytes, 1u, len, fp);
    fclose(fp);
    if (wr == len) {
        if (rename(tmp, cache_path) != 0) (void)unlink(tmp);
    } else {
        (void)unlink(tmp);
    }
}

/* Runtime-loaded libcurl.so.4 (0 DT_NEEDED, 0 compile-time curl.h dependency) */
typedef void CURL;
typedef size_t (*ig_curl_write_fn)(char *ptr, size_t size, size_t nmemb, void *userdata);

typedef struct {
    bool             tried;
    void            *dl;
    CURL           *(*easy_init)(void);
    int             (*easy_setopt)(CURL *, int, ...);
    int             (*easy_perform)(CURL *);
    int             (*easy_getinfo)(CURL *, int, ...);
    void            (*easy_cleanup)(CURL *);
} ig_curl_api_t;

static pthread_mutex_t g_img_mu   = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_img_cv   = PTHREAD_COND_INITIALIZER;
static ig_curl_api_t   g_curl_api = {0};

static size_t ig_curl_write_cb_(char *ptr, size_t size, size_t nmemb, void *ud) {
    size_t n = size * nmemb;
    ig_img_buf_t *b = (ig_img_buf_t *)ud;
    return ig_img_buf_append_(b, (const uint8_t *)ptr, n) ? n : 0u;
}

static bool ig_fetch_via_curl_(const char *url, uint8_t **out_bytes, size_t *out_len) {
    pthread_mutex_lock(&g_img_mu);
    if (!g_curl_api.tried) {
        g_curl_api.tried = true;
        void *dl = dlopen("libcurl.so.4", RTLD_LAZY | RTLD_LOCAL);
        if (!dl) dl = dlopen("libcurl.so", RTLD_LAZY | RTLD_LOCAL);
        if (dl) {
            *(void **)(&g_curl_api.easy_init)    = dlsym(dl, "curl_easy_init");
            *(void **)(&g_curl_api.easy_setopt)  = dlsym(dl, "curl_easy_setopt");
            *(void **)(&g_curl_api.easy_perform) = dlsym(dl, "curl_easy_perform");
            *(void **)(&g_curl_api.easy_getinfo) = dlsym(dl, "curl_easy_getinfo");
            *(void **)(&g_curl_api.easy_cleanup) = dlsym(dl, "curl_easy_cleanup");
            if (g_curl_api.easy_init && g_curl_api.easy_setopt &&
                g_curl_api.easy_perform && g_curl_api.easy_getinfo && g_curl_api.easy_cleanup) {
                g_curl_api.dl = dl;
            } else {
                dlclose(dl);
            }
        }
    }
    ig_curl_api_t api = g_curl_api;
    pthread_mutex_unlock(&g_img_mu);
    if (!api.dl) return false;

    CURL *c = api.easy_init();
    if (!c) return false;
    ig_img_buf_t buf = {0};
    /* ABI-locked libcurl option constants (stable since curl 7.10) */
    (void)api.easy_setopt(c, 10002 /* CURLOPT_URL */, url);
    (void)api.easy_setopt(c, 20011 /* CURLOPT_WRITEFUNCTION */, (ig_curl_write_fn)ig_curl_write_cb_);
    (void)api.easy_setopt(c, 10001 /* CURLOPT_WRITEDATA */, &buf);
    (void)api.easy_setopt(c, 52    /* CURLOPT_FOLLOWLOCATION */, 1L);
    (void)api.easy_setopt(c, 68    /* CURLOPT_MAXREDIRS */, 5L);
    (void)api.easy_setopt(c, 99    /* CURLOPT_NOSIGNAL */, 1L);
    (void)api.easy_setopt(c, 78    /* CURLOPT_CONNECTTIMEOUT */, 4L);
    (void)api.easy_setopt(c, 13    /* CURLOPT_TIMEOUT */, 8L);
    (void)api.easy_setopt(c, 10018 /* CURLOPT_USERAGENT */, "Igni/0.5");

    int rc = api.easy_perform(c);
    long code = 0;
    if (rc == 0) (void)api.easy_getinfo(c, 0x200002 /* CURLINFO_RESPONSE_CODE */, &code);
    api.easy_cleanup(c);

    if (rc != 0 || code < 200 || code >= 300 || buf.overflow || buf.len < 8u) {
        free(buf.data);
        return false;
    }
    *out_bytes = buf.data;
    *out_len   = buf.len;
    return true;
}

static bool ig_dechunk_http_(const uint8_t *src, size_t len, uint8_t **out_bytes, size_t *out_len) {
    ig_img_buf_t out = {0};
    size_t p = 0u;
    while (p < len) {
        size_t eol = p;
        while (eol + 1u < len && !(src[eol] == '\r' && src[eol + 1u] == '\n')) eol++;
        if (eol + 1u >= len) break;
        size_t csz = 0u;
        bool any_hex = false;
        for (size_t i = p; i < eol; i++) {
            unsigned char ch = src[i];
            if (ch == ';') break;
            int hv = -1;
            if (ch >= '0' && ch <= '9') hv = (int)(ch - '0');
            else if (ch >= 'a' && ch <= 'f') hv = 10 + (int)(ch - 'a');
            else if (ch >= 'A' && ch <= 'F') hv = 10 + (int)(ch - 'A');
            else if (isspace(ch)) continue;
            else break;
            csz = (csz << 4) | (size_t)hv;
            any_hex = true;
        }
        if (!any_hex) break;
        p = eol + 2u;
        if (csz == 0u) {
            *out_bytes = out.data;
            *out_len   = out.len;
            return out.len >= 8u;
        }
        if (p + csz > len || !ig_img_buf_append_(&out, src + p, csz)) {
            free(out.data);
            return false;
        }
        p += csz;
        if (p + 2u <= len && src[p] == '\r' && src[p + 1u] == '\n') p += 2u;
    }
    free(out.data);
    return false;
}

static bool ig_fetch_http_posix_(const char *url, int depth, uint8_t **out_bytes, size_t *out_len) {
    if (depth > 4) return false;
    if (strncmp(url, "https://", 8u) == 0) return ig_fetch_via_curl_(url, out_bytes, out_len);
    if (strncmp(url, "http://", 7u) != 0) return false;

    const char *hp = url + 7u;
    const char *slash = strchr(hp, '/');
    size_t hlen = slash ? (size_t)(slash - hp) : strlen(hp);
    const char *path = slash ? slash : "/";
    if (hlen == 0u || hlen >= 256u) return false;

    char host[256], port[16] = "80";
    if (hp[0] == '[') {
        const char *rb = memchr(hp, ']', hlen);
        if (!rb) return false;
        size_t iplen = (size_t)(rb - (hp + 1));
        memcpy(host, hp + 1, iplen);
        host[iplen] = '\0';
        if ((size_t)(rb - hp) + 1u < hlen && rb[1] == ':') {
            size_t plen = hlen - ((size_t)(rb - hp) + 2u);
            if (plen > 0u && plen < sizeof(port)) { memcpy(port, rb + 2, plen); port[plen] = '\0'; }
        }
    } else {
        const char *colon = memchr(hp, ':', hlen);
        if (colon) {
            size_t nlen = (size_t)(colon - hp);
            size_t plen = hlen - nlen - 1u;
            memcpy(host, hp, nlen);
            host[nlen] = '\0';
            if (plen > 0u && plen < sizeof(port)) { memcpy(port, colon + 1, plen); port[plen] = '\0'; }
        } else {
            memcpy(host, hp, hlen);
            host[hlen] = '\0';
        }
    }

    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, port, &hints, &res) != 0 || !res) return false;

    int fd = -1;
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) continue;
        struct timeval tv = { 5, 0 };
        (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        (void)setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        if (connect(fd, ai->ai_addr, ai->ai_addrlen) == 0) break;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    if (fd < 0) return false;

    char req[1280];
    int req_len = snprintf(req, sizeof(req),
                           "GET %s HTTP/1.1\r\nHost: %.*s\r\nUser-Agent: Igni/0.5\r\n"
                           "Accept: image/*,*/*\r\nConnection: close\r\n\r\n",
                           path, (int)hlen, hp);
    if (req_len <= 0 || (size_t)req_len >= sizeof(req)) { close(fd); return false; }

    size_t sent = 0u;
    while (sent < (size_t)req_len) {
        ssize_t n = send(fd, req + sent, (size_t)req_len - sent, 0);
        if (n <= 0) { if (errno == EINTR) continue; close(fd); return false; }
        sent += (size_t)n;
    }

    ig_img_buf_t raw = {0};
    uint8_t chunk[8192];
    for (;;) {
        ssize_t n = recv(fd, chunk, sizeof(chunk), 0);
        if (n < 0) { if (errno == EINTR) continue; break; }
        if (n == 0) break;
        if (!ig_img_buf_append_(&raw, chunk, (size_t)n)) break;
    }
    close(fd);

    if (raw.overflow || raw.len < 16u) { free(raw.data); return false; }
    size_t hdr_end = 0u;
    for (size_t i = 0u; i + 3u < raw.len; i++) {
        if (raw.data[i] == '\r' && raw.data[i + 1u] == '\n' &&
            raw.data[i + 2u] == '\r' && raw.data[i + 3u] == '\n') {
            hdr_end = i + 4u;
            break;
        }
    }
    if (hdr_end == 0u) { free(raw.data); return false; }

    int status = 0;
    const char *sp = memchr(raw.data, ' ', hdr_end);
    if (sp) status = atoi(sp + 1);

    if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
        char loc[1024] = "";
        for (size_t i = 0u; i + 10u < hdr_end; i++) {
            if ((raw.data[i] == '\n') &&
                (tolower(raw.data[i + 1u]) == 'l') &&
                (tolower(raw.data[i + 2u]) == 'o') &&
                (tolower(raw.data[i + 3u]) == 'c') &&
                (tolower(raw.data[i + 4u]) == 'a') &&
                (tolower(raw.data[i + 5u]) == 't') &&
                (tolower(raw.data[i + 6u]) == 'i') &&
                (tolower(raw.data[i + 7u]) == 'o') &&
                (tolower(raw.data[i + 8u]) == 'n') &&
                (raw.data[i + 9u] == ':')) {
                size_t ls = i + 10u;
                while (ls < hdr_end && (raw.data[ls] == ' ' || raw.data[ls] == '\t')) ls++;
                size_t le = ls;
                while (le < hdr_end && raw.data[le] != '\r' && raw.data[le] != '\n') le++;
                size_t llen = le - ls;
                if (llen > 0u && llen < sizeof(loc)) {
                    memcpy(loc, raw.data + ls, llen);
                    loc[llen] = '\0';
                }
                break;
            }
        }
        free(raw.data);
        if (!loc[0]) return false;
        return ig_fetch_http_posix_(loc, depth + 1, out_bytes, out_len);
    }

    if (status < 200 || status >= 300 || raw.len <= hdr_end) {
        free(raw.data);
        return false;
    }

    bool chunked = false;
    for (size_t i = 0u; i + 7u < hdr_end; i++) {
        if (tolower(raw.data[i]) == 'c' && tolower(raw.data[i + 1u]) == 'h' &&
            tolower(raw.data[i + 2u]) == 'u' && tolower(raw.data[i + 3u]) == 'n' &&
            tolower(raw.data[i + 4u]) == 'k' && tolower(raw.data[i + 5u]) == 'e' &&
            tolower(raw.data[i + 6u]) == 'd') {
            chunked = true;
            break;
        }
    }

    size_t body_len = raw.len - hdr_end;
    if (chunked) {
        bool ok = ig_dechunk_http_(raw.data + hdr_end, body_len, out_bytes, out_len);
        free(raw.data);
        return ok;
    }
    memmove(raw.data, raw.data + hdr_end, body_len);
    *out_bytes = raw.data;
    *out_len   = body_len;
    return body_len >= 8u;
}

/* ==================== Scope-Safe Non-Blocking 64-Slot Generational Worker Pool ==================== */

#define IG_IMG_JOB_SLOTS 128u

typedef struct {
    bool               active;
    bool               queued;
    bool               in_worker;
    bool               cancelled;
    bool               ok;
    uint16_t           gen;
    ig_ctx_t          *ctx;
    char              *url;
    char               cache_path[600];
    uint32_t                flags;
    ig_image_load_cb_t      cb;
    ig_image_load_cancel_fn on_cancel;
    void                   *ud;
    uint8_t                *rgba;
    uint32_t           w;
    uint32_t           h;
    ig_rgba_t          accent;
} ig_img_job_t;

static ig_img_job_t g_img_jobs[IG_IMG_JOB_SLOTS];
static uint32_t     g_job_q[IG_IMG_JOB_SLOTS];
static uint32_t     g_job_q_head = 0u;
static uint32_t     g_job_q_cnt  = 0u;
static uint32_t     g_workers_up = 0u;

static inline uint32_t ig_img_job_make_id_(uint32_t slot, uint16_t gen) {
    return ((uint32_t)gen << 8) | (slot & 0xFFu);
}

static ig_img_job_t *ig_img_job_resolve_locked_(uint32_t id) {
    if (id == 0u) return NULL;
    uint32_t slot = id & 0xFFu;
    uint16_t gen  = (uint16_t)(id >> 8);
    if (slot >= IG_IMG_JOB_SLOTS) return NULL;
    ig_img_job_t *j = &g_img_jobs[slot];
    if (!j->active || j->gen != gen) return NULL;
    return j;
}

static void ig_img_job_release_locked_(ig_img_job_t *j) {
    if (!j) return;
    free(j->url);  j->url  = NULL;
    free(j->rgba); j->rgba = NULL;
    j->ctx       = NULL;
    j->active    = false;
    j->queued    = false;
    j->in_worker = false;
    j->cancelled = false;
    j->gen       = (uint16_t)(j->gen + 1u);
    if (j->gen == 0u) j->gen = 1u;
}

static void ig_img_scope_cleanup_cb_(void *ud) {
    uint32_t id = (uint32_t)(uintptr_t)ud;
    ig_ctx_t *ctx = NULL;
    ig_image_load_cancel_fn on_cancel = NULL;
    void *cb_ud = NULL;
    pthread_mutex_lock(&g_img_mu);
    ig_img_job_t *j = ig_img_job_resolve_locked_(id);
    if (j) {
        ctx         = j->ctx;
        on_cancel   = j->on_cancel;
        cb_ud       = j->ud;
        j->cancelled = true;
        j->ctx       = NULL;
        j->on_cancel = NULL;
        if (!j->queued && !j->in_worker) {
            ig_img_job_release_locked_(j);
        }
    }
    pthread_mutex_unlock(&g_img_mu);
    if (on_cancel) on_cancel(ctx, cb_ud);
}

/* ==================== In-Memory Decoded RGBA LRU Cache (0ms Tab Revisits) ==================== */

#define IG_IMG_MEM_LRU_CAP   64u
#define IG_IMG_MEM_MAX_ENTRY (2u * 1024u * 1024u)
#define IG_IMG_MEM_MAX_TOTAL (24u * 1024u * 1024u)

typedef struct {
    char      url[512];
    uint8_t  *rgba;
    uint32_t  w, h;
    size_t    bytes;
    ig_rgba_t accent;
    uint32_t  lru;
    bool      used;
} ig_img_mem_slot_t;

static ig_img_mem_slot_t g_img_mem_lru[IG_IMG_MEM_LRU_CAP];
static size_t            g_img_mem_bytes = 0u;
static uint32_t          g_img_mem_clock = 0u;

static bool ig_img_mem_lookup_locked_(const char *url, uint8_t **out_rgba, uint32_t *out_w,
                                      uint32_t *out_h, ig_rgba_t *out_acc) {
    if (!url || !url[0] || strlen(url) >= sizeof(g_img_mem_lru[0].url)) return false;
    for (uint32_t i = 0u; i < IG_IMG_MEM_LRU_CAP; i++) {
        if (g_img_mem_lru[i].used && strcmp(g_img_mem_lru[i].url, url) == 0 && g_img_mem_lru[i].rgba) {
            g_img_mem_lru[i].lru = ++g_img_mem_clock;
            uint8_t *copy = (uint8_t *)malloc(g_img_mem_lru[i].bytes);
            if (!copy) return false;
            memcpy(copy, g_img_mem_lru[i].rgba, g_img_mem_lru[i].bytes);
            *out_rgba = copy;
            *out_w    = g_img_mem_lru[i].w;
            *out_h    = g_img_mem_lru[i].h;
            *out_acc  = g_img_mem_lru[i].accent;
            return true;
        }
    }
    return false;
}

static void ig_img_mem_store_locked_(const char *url, const uint8_t *rgba, uint32_t w, uint32_t h,
                                     ig_rgba_t acc) {
    if (!url || !url[0] || !rgba || w == 0u || h == 0u) return;
    if (strlen(url) >= sizeof(g_img_mem_lru[0].url)) return;
    size_t bytes = (size_t)w * (size_t)h * 4u;
    if (bytes == 0u || bytes > IG_IMG_MEM_MAX_ENTRY) return;
    int slot = -1;
    for (uint32_t i = 0u; i < IG_IMG_MEM_LRU_CAP; i++) {
        if (g_img_mem_lru[i].used && strcmp(g_img_mem_lru[i].url, url) == 0) { slot = (int)i; break; }
        if (!g_img_mem_lru[i].used && slot < 0) slot = (int)i;
    }
    while (g_img_mem_bytes + bytes > IG_IMG_MEM_MAX_TOTAL || slot < 0) {
        uint32_t oldest = UINT32_MAX;
        int victim = -1;
        for (uint32_t i = 0u; i < IG_IMG_MEM_LRU_CAP; i++) {
            if (g_img_mem_lru[i].used && g_img_mem_lru[i].lru < oldest) {
                oldest = g_img_mem_lru[i].lru;
                victim = (int)i;
            }
        }
        if (victim < 0) break;
        free(g_img_mem_lru[victim].rgba);
        g_img_mem_bytes -= g_img_mem_lru[victim].bytes;
        memset(&g_img_mem_lru[victim], 0, sizeof(g_img_mem_lru[victim]));
        if (slot < 0) slot = victim;
    }
    if (slot < 0) return;
    uint8_t *copy = (uint8_t *)malloc(bytes);
    if (!copy) return;
    memcpy(copy, rgba, bytes);
    if (g_img_mem_lru[slot].used) {
        free(g_img_mem_lru[slot].rgba);
        g_img_mem_bytes -= g_img_mem_lru[slot].bytes;
    }
    snprintf(g_img_mem_lru[slot].url, sizeof(g_img_mem_lru[slot].url), "%s", url);
    g_img_mem_lru[slot].rgba   = copy;
    g_img_mem_lru[slot].w      = w;
    g_img_mem_lru[slot].h      = h;
    g_img_mem_lru[slot].bytes  = bytes;
    g_img_mem_lru[slot].accent = acc;
    g_img_mem_lru[slot].lru    = ++g_img_mem_clock;
    g_img_mem_lru[slot].used   = true;
    g_img_mem_bytes += bytes;
}

static void ig_img_deliver_ui_cb_(ig_ctx_t *ctx, void *payload, void *ud) {
    (void)ud;
    uint32_t id = (uint32_t)(uintptr_t)payload;
    pthread_mutex_lock(&g_img_mu);
    ig_img_job_t *j = ig_img_job_resolve_locked_(id);
    if (!j) {
        pthread_mutex_unlock(&g_img_mu);
        return;
    }
    bool cancelled      = j->cancelled;
    uint8_t *rgba       = j->rgba; j->rgba = NULL;
    uint32_t w          = j->w, h = j->h, flags = j->flags;
    ig_rgba_t acc       = j->accent;
    bool ok             = j->ok && !cancelled && rgba != NULL;
    ig_image_load_cb_t cb = j->cb;
    void *cb_ud         = j->ud;
    ig_img_job_release_locked_(j);
    pthread_mutex_unlock(&g_img_mu);

    if (!cancelled && ctx) {
        ig_image_t img = IG_IMAGE_NULL;
        if (ok) {
            img = ig_image_create_rgba8(ctx, rgba, w, h, flags);
            ok  = !ig_image_is_null(img);
            if (ok) ig_img_record_accent_(img, acc);
        }
        free(rgba);
        if (cb) cb(ctx, img, ok ? w : 0u, ok ? h : 0u, ok, cb_ud);
    } else {
        free(rgba);
    }
}

static void *ig_img_worker_main_(void *arg) {
    (void)arg;
    for (;;) {
        pthread_mutex_lock(&g_img_mu);
        while (g_job_q_cnt == 0u) {
            pthread_cond_wait(&g_img_cv, &g_img_mu);
        }
        uint32_t id = g_job_q[g_job_q_head];
        g_job_q_head = (g_job_q_head + 1u) % IG_IMG_JOB_SLOTS;
        g_job_q_cnt--;

        ig_img_job_t *j = ig_img_job_resolve_locked_(id);
        if (!j) {
            pthread_mutex_unlock(&g_img_mu);
            continue;
        }
        j->queued = false;
        if (j->cancelled) {
            ig_img_job_release_locked_(j);
            pthread_mutex_unlock(&g_img_mu);
            continue;
        }
        j->in_worker = true;
        char url_copy[1024];
        char cache_copy[600];
        snprintf(url_copy,   sizeof(url_copy),   "%s", j->url ? j->url : "");
        snprintf(cache_copy, sizeof(cache_copy), "%s", j->cache_path);
        pthread_mutex_unlock(&g_img_mu);

        uint8_t *raw = NULL;
        size_t raw_len = 0u;
        bool is_remote  = (strncmp(url_copy, "http://", 7u) == 0 || strncmp(url_copy, "https://", 8u) == 0);
        bool from_cache = ig_read_file_bytes_(cache_copy, &raw, &raw_len);
        if (!from_cache && is_remote) {
            if (!ig_fetch_http_posix_(url_copy, 0, &raw, &raw_len) &&
                strncmp(url_copy, "http://", 7u) == 0) {
                (void)ig_fetch_via_curl_(url_copy, &raw, &raw_len);
            }
        }
        uint8_t *rgba = NULL;
        uint32_t w = 0u, h = 0u;
        bool dec_ok = (raw != NULL) && ig_decode_any_rgba_(raw, raw_len, &rgba, &w, &h);
        if (dec_ok && !from_cache) {
            ig_img_cache_write_atomic_(cache_copy, raw, raw_len);
        }
        free(raw);
        ig_rgba_t acc = dec_ok ? ig_image_extract_accent(rgba, w, h) : (ig_rgba_t){0};

        pthread_mutex_lock(&g_img_mu);
        if (dec_ok && rgba && url_copy[0]) {
            ig_img_mem_store_locked_(url_copy, rgba, w, h, acc);
        }
        j = ig_img_job_resolve_locked_(id);
        if (!j) {
            free(rgba);
            pthread_mutex_unlock(&g_img_mu);
            continue;
        }
        j->in_worker = false;
        if (j->cancelled || !j->ctx) {
            free(rgba);
            ig_img_job_release_locked_(j);
            pthread_mutex_unlock(&g_img_mu);
            continue;
        }
        j->rgba   = rgba;
        j->w      = w;
        j->h      = h;
        j->accent = acc;
        j->ok     = dec_ok;
        if (!ig_async_post(j->ctx, ig_img_deliver_ui_cb_, (void *)(uintptr_t)id, NULL)) {
            ig_img_job_release_locked_(j);
        }
        pthread_mutex_unlock(&g_img_mu);
    }
    return NULL;
}

static void ig_img_ensure_workers_locked_(void) {
    while (g_workers_up < 2u) {
        pthread_t th;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        if (pthread_create(&th, &attr, ig_img_worker_main_, NULL) != 0) {
            pthread_attr_destroy(&attr);
            break;
        }
        pthread_attr_destroy(&attr);
        g_workers_up++;
    }
}

bool ig_image_load_url_async_ex(ig_ctx_t *ctx, const char *url, uint32_t flags,
                                 const ig_image_load_url_opts_t *opts,
                                 ig_image_load_cb_t cb, void *ud) {
    if (!ctx || !url || !url[0]) return false;

    /* 0. Fast-path in-memory decoded RGBA LRU hit (0ms synchronous delivery, zero disk/network/decode!) */
    {
        uint8_t *cached_rgba = NULL;
        uint32_t cw = 0u, ch = 0u;
        ig_rgba_t cacc = { 0 };
        pthread_mutex_lock(&g_img_mu);
        bool hit = ig_img_mem_lookup_locked_(url, &cached_rgba, &cw, &ch, &cacc);
        pthread_mutex_unlock(&g_img_mu);
        if (hit && cached_rgba) {
            ig_image_t img = ig_image_create_rgba8(ctx, cached_rgba, cw, ch, flags);
            free(cached_rgba);
            if (!ig_image_is_null(img)) {
                ig_img_record_accent_(img, cacc);
                if (cb) cb(ctx, img, cw, ch, true, ud);
                return true;
            }
        }
    }

    const ig_backend_vtable_t *vt = ig_ctx_backend(ctx);
    bool is_live  = (vt && vt->wake != NULL);
    bool is_http  = (strncmp(url, "http://", 7u) == 0);
    bool is_https = (strncmp(url, "https://", 8u) == 0);
    char cache_path[600];

    if (!is_http && !is_https) {
        const char *path = url;
        if (strncmp(url, "file://", 7u) == 0) {
            path = url + 7u;
        } else if (strstr(url, "://") != NULL) {
            if (cb) cb(ctx, IG_IMAGE_NULL, 0u, 0u, false, ud);
            return false;
        }
        if (!is_live) {
            ig_image_t img = ig_image_load_file(ctx, path, flags);
            uint32_t w = 0u, h = 0u;
            bool ok = !ig_image_is_null(img) && ig_image_info(ctx, img, &w, &h);
            if (cb) cb(ctx, img, w, h, ok, ud);
            return ok;
        }
        snprintf(cache_path, sizeof(cache_path), "%s", path);
    } else {
        ig_img_cache_path_(url, cache_path, sizeof(cache_path));
        /* Headless unit-test context without event-loop wake hook -> sync cache hit or fetch */
        if (!is_live) {
            struct stat cst;
            if (stat(cache_path, &cst) == 0 && S_ISREG(cst.st_mode) && cst.st_size >= 8) {
                ig_image_t img = ig_image_load_file(ctx, cache_path, flags);
                uint32_t w = 0u, h = 0u;
                if (!ig_image_is_null(img) && ig_image_info(ctx, img, &w, &h)) {
                    if (cb) cb(ctx, img, w, h, true, ud);
                    return true;
                }
            }
            uint8_t *raw = NULL;
            size_t raw_len = 0u;
            bool fetched = ig_fetch_http_posix_(url, 0, &raw, &raw_len);
            if (!fetched && is_http) fetched = ig_fetch_via_curl_(url, &raw, &raw_len);
            ig_image_t img = fetched ? ig_image_load_mem(ctx, raw, raw_len, flags) : IG_IMAGE_NULL;
            if (!ig_image_is_null(img)) ig_img_cache_write_atomic_(cache_path, raw, raw_len);
            free(raw);
            uint32_t w = 0u, h = 0u;
            bool ok = !ig_image_is_null(img) && ig_image_info(ctx, img, &w, &h);
            if (cb) cb(ctx, img, w, h, ok, ud);
            return ok;
        }
    }

    /* 3. Live UI context -> allocate generational slot & queue non-blocking worker job */
    size_t ulen = strlen(url);
    char *url_dup = (char *)malloc(ulen + 1u);
    if (!url_dup) return false;
    memcpy(url_dup, url, ulen + 1u);

    pthread_mutex_lock(&g_img_mu);
    ig_img_ensure_workers_locked_();
    int found = -1;
    if (g_workers_up > 0u && g_job_q_cnt < IG_IMG_JOB_SLOTS) {
        for (uint32_t i = 0u; i < IG_IMG_JOB_SLOTS; i++) {
            if (!g_img_jobs[i].active) { found = (int)i; break; }
        }
    }
    if (found < 0) {
        pthread_mutex_unlock(&g_img_mu);
        free(url_dup);
        return false;
    }
    ig_img_job_t *j = &g_img_jobs[found];
    if (j->gen == 0u) j->gen = 1u;
    uint32_t id   = ig_img_job_make_id_((uint32_t)found, j->gen);
    j->active     = true;
    j->queued     = true;
    j->in_worker  = false;
    j->cancelled  = false;
    j->ok         = false;
    j->ctx        = ctx;
    j->url        = url_dup;
    snprintf(j->cache_path, sizeof(j->cache_path), "%s", cache_path);
    j->flags      = flags;
    j->cb         = cb;
    j->on_cancel  = opts ? opts->on_cancel : NULL;
    j->ud         = ud;
    j->rgba       = NULL;
    j->w          = 0u;
    j->h          = 0u;
    uint32_t tail = (g_job_q_head + g_job_q_cnt) % IG_IMG_JOB_SLOTS;
    g_job_q[tail] = id;
    g_job_q_cnt++;
    pthread_cond_signal(&g_img_cv);
    pthread_mutex_unlock(&g_img_mu);

    bool pushed = (opts && !ig_scope_is_null(opts->owner_scope) && ig_scope_is_alive(ctx, opts->owner_scope));
    if (pushed) ig_scope_push(ctx, opts->owner_scope);
    ig_on_cleanup(ctx, ig_img_scope_cleanup_cb_, (void *)(uintptr_t)id);
    if (pushed) ig_scope_pop(ctx);
    return true;
}

bool ig_image_load_url_async(ig_ctx_t *ctx, const char *url, uint32_t flags,
                              ig_image_load_cb_t cb, void *ud) {
    return ig_image_load_url_async_ex(ctx, url, flags, NULL, cb, ud);
}

uint32_t ig_image_load_active_count(void) {
    uint32_t cnt = 0u;
    pthread_mutex_lock(&g_img_mu);
    for (uint32_t i = 0u; i < IG_IMG_JOB_SLOTS; i++) {
        if (g_img_jobs[i].active && !g_img_jobs[i].cancelled) cnt++;
    }
    pthread_mutex_unlock(&g_img_mu);
    return cnt;
}

bool ig_image_load_mem_async(ig_ctx_t *ctx, const uint8_t *bytes, size_t len, uint32_t flags,
                              ig_image_load_cb_t cb, void *ud) {
    if (!ctx || !bytes || len == 0u) return false;
    ig_image_t img = ig_image_load_mem(ctx, bytes, len, flags);
    uint32_t w = 0u, h = 0u;
    bool ok = !ig_image_is_null(img) && ig_image_info(ctx, img, &w, &h);
    if (cb) cb(ctx, img, w, h, ok, ud);
    return ok;
}

#endif /* __wasm__ */

/* ==================== Declarative Context-Owned URL Image Builder (IMAGE .url / .url_sig) ==================== */

#define IG_URL_IMG_CACHE_CAP 128u
#define IG_URL_IMG_MAX_LEN   512u

typedef struct {
    char       url[IG_URL_IMG_MAX_LEN];
    ig_image_t img;
    ig_rgba_t  accent;
    ig_sig_t   sig_img;     /* i32: ig_image_t */
    ig_sig_t   sig_loading; /* bool */
    ig_sig_t   sig_empty;   /* bool */
    uint32_t   lru;
    uint32_t   gen;
    bool       loading;
    bool       used;
    bool       owned;
    bool       pinned;
} ig_url_img_slot_t;

typedef struct {
    ig_ctx_t          *ctx;
    ig_scope_t         owner_scope;
    uint32_t           lru_clock;
    ig_url_img_slot_t  slots[IG_URL_IMG_CACHE_CAP];
} ig_url_img_cache_t;

typedef struct {
    ig_url_img_cache_t *cache;
    uint32_t            slot_idx;
    uint32_t            gen;
} ig_url_img_cb_t;

static void ig_url_img_cache_cleanup_(void *ud) {
    ig_url_img_cache_t *cache = (ig_url_img_cache_t *)ud;
    if (!cache || !cache->ctx) return;
    for (uint32_t i = 0u; i < IG_URL_IMG_CACHE_CAP; i++) {
        if (cache->slots[i].owned && !ig_image_is_null(cache->slots[i].img)) {
            ig_image_destroy(cache->ctx, cache->slots[i].img);
        }
        cache->slots[i].img     = IG_IMAGE_NULL;
        cache->slots[i].used    = false;
        cache->slots[i].loading = false;
        cache->slots[i].owned   = false;
        cache->slots[i].pinned  = false;
    }
    cache->ctx = NULL;
}

static ig_url_img_cache_t *ig_url_img_cache_get_(ig_ctx_t *ctx) {
    if (!ctx) return NULL;
    ig_ctx_key_t key = IG_CONTEXT_KEY("ig_url_img_cache_v1");
    ig_scope_t root = ig_scope_root(ctx);
    if (ig_scope_is_null(root)) return NULL;
    ig_scope_push(ctx, root);
    ig_url_img_cache_t *cache = (ig_url_img_cache_t *)ig_use_context(ctx, key);
    if (!cache) {
        cache = (ig_url_img_cache_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_url_img_cache_t));
        if (cache) {
            cache->ctx         = ctx;
            cache->owner_scope = root;
            for (uint32_t i = 0u; i < IG_URL_IMG_CACHE_CAP; i++) {
                cache->slots[i].sig_img     = ig_sig_i32(ctx, 0);
                cache->slots[i].sig_loading = ig_sig_bool(ctx, false);
                cache->slots[i].sig_empty   = ig_sig_bool(ctx, true);
            }
            ig_provide(ctx, key, cache);
            ig_on_cleanup(ctx, ig_url_img_cache_cleanup_, cache);
        }
    }
    ig_scope_pop(ctx);
    return cache;
}

static void ig_url_img_on_cancel_(ig_ctx_t *ctx, void *ud) {
    ig_url_img_cb_t *cb = (ig_url_img_cb_t *)ud;
    if (!cb || !cb->cache || cb->slot_idx >= IG_URL_IMG_CACHE_CAP) return;
    ig_url_img_slot_t *s = &cb->cache->slots[cb->slot_idx];
    if (s->gen == cb->gen) {
        s->loading = false;
        if (ctx && ig_sig_is_alive(ctx, s->sig_loading)) {
            IG_BATCH(ctx) {
                ig_sig_set_bool(ctx, s->sig_loading, false);
                ig_sig_set_bool(ctx, s->sig_empty, ig_image_is_null(s->img));
            }
        }
    }
}

static void ig_url_img_on_loaded_(ig_ctx_t *ctx, ig_image_t img,
                                  uint32_t w, uint32_t h, bool ok, void *ud) {
    (void)w; (void)h;
    ig_url_img_cb_t *cb = (ig_url_img_cb_t *)ud;
    if (!cb || !cb->cache || !cb->cache->ctx || cb->cache->ctx != ctx ||
        cb->slot_idx >= IG_URL_IMG_CACHE_CAP) {
        if (ok && !ig_image_is_null(img) && ctx) ig_image_destroy(ctx, img);
        return;
    }
    ig_url_img_slot_t *s = &cb->cache->slots[cb->slot_idx];
    if (s->gen != cb->gen) {
        if (ok && !ig_image_is_null(img)) ig_image_destroy(ctx, img);
        return;
    }
    s->loading = false;
    if (ok && !ig_image_is_null(img)) {
        if (s->owned && !ig_image_is_null(s->img)) ig_image_destroy(ctx, s->img);
        s->img    = img;
        s->owned  = true;
        s->accent = ig_image_last_accent(img);
        IG_BATCH(ctx) {
            ig_sig_set_i32(ctx, s->sig_img, (int32_t)img);
            ig_sig_set_bool(ctx, s->sig_loading, false);
            ig_sig_set_bool(ctx, s->sig_empty, false);
        }
    } else {
        if (!ig_image_is_null(img)) ig_image_destroy(ctx, img);
        IG_BATCH(ctx) {
            ig_sig_set_bool(ctx, s->sig_loading, false);
            ig_sig_set_bool(ctx, s->sig_empty, ig_image_is_null(s->img));
        }
    }
}

static ig_url_img_slot_t *ig_url_img_acquire_(ig_ctx_t *ctx, const char *url) {
    if (!ctx || !url || !url[0]) return NULL;
    size_t ulen = strlen(url);
    if (ulen >= IG_URL_IMG_MAX_LEN) return NULL;
    ig_url_img_cache_t *cache = ig_url_img_cache_get_(ctx);
    if (!cache) return NULL;

    int empty = -1, victim = -1;
    uint32_t oldest = 0xFFFFFFFFu;
    for (uint32_t i = 0u; i < IG_URL_IMG_CACHE_CAP; i++) {
        ig_url_img_slot_t *s = &cache->slots[i];
        if (s->used && strcmp(s->url, url) == 0) {
            s->lru = ++cache->lru_clock;
            return s;
        }
        if (!s->used && empty < 0) empty = (int)i;
        if (s->used && !s->loading && !s->pinned && s->lru < oldest) {
            oldest = s->lru;
            victim = (int)i;
        }
    }
    int idx = (empty >= 0) ? empty : (victim >= 0 ? victim : 0);
    ig_url_img_slot_t *s = &cache->slots[idx];
    if (s->owned && !ig_image_is_null(s->img)) {
        ig_image_destroy(ctx, s->img);
    }
    s->img    = IG_IMAGE_NULL;
    s->owned  = true;
    s->pinned = false;
    memcpy(s->url, url, ulen + 1u);
    s->used    = true;
    s->loading = true;
    s->lru     = ++cache->lru_clock;
    s->gen++;
    s->accent  = ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
    IG_BATCH(ctx) {
        ig_sig_set_i32(ctx, s->sig_img, 0);
        ig_sig_set_bool(ctx, s->sig_loading, true);
        ig_sig_set_bool(ctx, s->sig_empty, false);
    }

    ig_scope_push(ctx, cache->owner_scope);
    ig_url_img_cb_t *cb = (ig_url_img_cb_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_url_img_cb_t));
    ig_scope_pop(ctx);
    if (!cb) {
        s->loading = false;
        IG_BATCH(ctx) {
            ig_sig_set_bool(ctx, s->sig_loading, false);
            ig_sig_set_bool(ctx, s->sig_empty, true);
        }
        return s;
    }
    cb->cache    = cache;
    cb->slot_idx = (uint32_t)idx;
    cb->gen      = s->gen;

    ig_image_load_url_opts_t opts;
    opts.owner_scope = cache->owner_scope;
    opts.on_cancel   = ig_url_img_on_cancel_;
    if (!ig_image_load_url_async_ex(ctx, url, IG_IMAGE_MIPMAP, &opts, ig_url_img_on_loaded_, cb)) {
        s->loading = false;
        IG_BATCH(ctx) {
            ig_sig_set_bool(ctx, s->sig_loading, false);
            ig_sig_set_bool(ctx, s->sig_empty, true);
        }
    }
    return s;
}

bool ig_image_register_url_alias(ig_ctx_t *ctx, const char *uri,
                                 ig_image_t img, ig_rgba_t accent, bool take_ownership) {
    if (!ctx || !uri || !uri[0]) return false;
    size_t ulen = strlen(uri);
    if (ulen >= IG_URL_IMG_MAX_LEN) return false;
    ig_url_img_cache_t *cache = ig_url_img_cache_get_(ctx);
    if (!cache) return false;

    int found = -1, empty = -1, victim = -1;
    uint32_t oldest = 0xFFFFFFFFu;
    for (uint32_t i = 0u; i < IG_URL_IMG_CACHE_CAP; i++) {
        ig_url_img_slot_t *s = &cache->slots[i];
        if (s->used && strcmp(s->url, uri) == 0) { found = (int)i; break; }
        if (!s->used && empty < 0) empty = (int)i;
        if (s->used && !s->loading && !s->pinned && s->lru < oldest) {
            oldest = s->lru;
            victim = (int)i;
        }
    }
    int idx = (found >= 0) ? found : ((empty >= 0) ? empty : victim);
    if (idx < 0) return false;
    ig_url_img_slot_t *s = &cache->slots[idx];
    if (s->owned && !ig_image_is_null(s->img) && s->img != img) {
        ig_image_destroy(ctx, s->img);
    }
    memcpy(s->url, uri, ulen + 1u);
    s->img     = img;
    s->accent  = accent;
    s->used    = true;
    s->loading = false;
    s->owned   = take_ownership;
    s->pinned  = true;
    s->lru     = ++cache->lru_clock;
    s->gen++;
    if (accent.a > 0.5f && !ig_image_is_null(img)) {
        ig_img_record_accent_(img, accent);
    }
    IG_BATCH(ctx) {
        ig_sig_set_i32(ctx, s->sig_img, (int32_t)img);
        ig_sig_set_bool(ctx, s->sig_loading, false);
        ig_sig_set_bool(ctx, s->sig_empty, ig_image_is_null(img));
    }
    return true;
}

typedef struct {
    ig_sig_t           url_sig;
    const char        *static_url;
    ig_sig_t           img_sig;
    ig_sig_t           loading_sig;
    ig_sig_t           empty_sig;
    ig_sig_t           accent_out_sig;
    ig_url_img_slot_t *cur_slot;
} ig_url_img_view_rt_t;

static void ig_url_img_view_fx_(ig_ctx_t *ctx, void *ud) {
    ig_url_img_view_rt_t *rt = (ig_url_img_view_rt_t *)ud;
    if (!rt) return;
    const char *url = !ig_sig_is_null(rt->url_sig)
                    ? ig_sig_get_str(ctx, rt->url_sig)
                    : rt->static_url;
    ig_url_img_slot_t *s = NULL;
    if (url && url[0]) {
        IG_UNTRACK(ctx) { s = ig_url_img_acquire_(ctx, url); }
    }
    rt->cur_slot = s;
    if (!s) {
        IG_BATCH(ctx) {
            ig_sig_set_i32(ctx, rt->img_sig, 0);
            ig_sig_set_bool(ctx, rt->loading_sig, false);
            ig_sig_set_bool(ctx, rt->empty_sig, true);
        }
        return;
    }
    int32_t img_id = ig_sig_get_i32(ctx, s->sig_img);
    bool    ld     = ig_sig_get_bool(ctx, s->sig_loading);
    bool    em     = ig_sig_get_bool(ctx, s->sig_empty);
    IG_BATCH(ctx) {
        ig_sig_set_i32(ctx, rt->img_sig, img_id);
        ig_sig_set_bool(ctx, rt->loading_sig, ld);
        ig_sig_set_bool(ctx, rt->empty_sig, em);
        if (!ig_sig_is_null(rt->accent_out_sig) && img_id != 0 && s->accent.a > 0.5f) {
            ig_sig_set_rgba(ctx, rt->accent_out_sig, s->accent);
        }
    }
}

ig_node_t ig_build_image_url_(ig_ctx_t *ctx, const ig_image_spec_t *spec) {
    if (!ctx || !spec) return IG_NODE_NULL;
    ig_sig_t img_sig     = ig_sig_i32(ctx, 0);
    ig_sig_t loading_sig = ig_sig_bool(ctx, false);
    ig_sig_t empty_sig   = ig_sig_bool(ctx, true);

    ig_url_img_view_rt_t *rt = (ig_url_img_view_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_url_img_view_rt_t));
    if (rt) {
        rt->url_sig        = spec->url_sig;
        rt->static_url     = spec->url;
        rt->img_sig        = img_sig;
        rt->loading_sig    = loading_sig;
        rt->empty_sig      = empty_sig;
        rt->accent_out_sig = spec->accent_out_sig;
        ig_effect_create(ctx, ig_url_img_view_fx_, rt);
    }

    bool need_wrap = spec->placeholder_skeleton || (spec->fallback_icon != IG_ICON_NONE);
    if (!need_wrap) {
        ig_image_spec_t inner = *spec;
        inner.url       = NULL;
        inner.url_sig   = IG_SIG_NULL;
        inner.image_sig = img_sig;
        return ig_build_image_plain_(ctx, 0u, &inner);
    }

    ig_box_t wb;
    memset(&wb, 0, sizeof(wb));
    wb.w              = spec->w;
    wb.h              = spec->h;
    wb.pos            = spec->pos;
    wb.inset          = spec->inset;
    wb.aspect_ratio   = spec->aspect_ratio;
    wb.radius_rem     = spec->radius_rem;
    wb.z_index        = spec->z_index;
    wb.pointer_events = spec->pointer_events;
    wb.bg_tok         = IG_TOK_SURFACE_ELEVATED;
    wb.clip_overflow  = true;
    wb.align_x        = IG_CENTER;
    wb.align_y        = IG_CENTER;
    ig_node_t wrap = ig_build_box_push_(ctx, &wb);
    if (ig_node_is_null(wrap)) return wrap;

    ig_edges_t inset0 = { ig_px(0.0f), ig_px(0.0f), ig_px(0.0f), ig_px(0.0f) };
    if (spec->placeholder_skeleton) {
        ig_box_t sb;
        memset(&sb, 0, sizeof(sb));
        sb.pos            = IG_POS_ABSOLUTE;
        sb.inset          = inset0;
        sb.w              = ig_pct(100.0f);
        sb.h              = ig_pct(100.0f);
        sb.visible_sig    = loading_sig;
        sb.pointer_events = IG_PE_NONE;
        if (!ig_node_is_null(ig_build_box_rich_(ctx, &sb, true))) {
            ig_skeleton_t sk;
            memset(&sk, 0, sizeof(sk));
            sk.kind       = IG_SKELETON_RECT;
            sk.w          = ig_pct(100.0f);
            sk.h          = ig_pct(100.0f);
            sk.radius_rem = spec->radius_rem;
            sk.active_sig = loading_sig;
            sk.decorative = true;
            ig_build_skeleton(ctx, &sk);
            ig_builder_pop(ctx);
        }
    }

    if (spec->fallback_icon != IG_ICON_NONE) {
        ig_box_t fb;
        memset(&fb, 0, sizeof(fb));
        fb.pos            = IG_POS_ABSOLUTE;
        fb.inset          = inset0;
        fb.w              = ig_pct(100.0f);
        fb.h              = ig_pct(100.0f);
        fb.align_x        = IG_CENTER;
        fb.align_y        = IG_CENTER;
        fb.visible_sig    = empty_sig;
        fb.pointer_events = IG_PE_NONE;
        if (!ig_node_is_null(ig_build_box_rich_(ctx, &fb, true))) {
            ig_icon_spec_t ic;
            memset(&ic, 0, sizeof(ic));
            ic.size_rem = 1.35f;
            ic.fg_tok   = IG_TOK_FG_TERTIARY;
            ig_build_icon(ctx, spec->fallback_icon, &ic);
            ig_builder_pop(ctx);
        }
    }

    ig_image_spec_t inner = *spec;
    inner.url                  = NULL;
    inner.url_sig              = IG_SIG_NULL;
    inner.image_sig            = img_sig;
    inner.pos                  = IG_POS_ABSOLUTE;
    inner.inset                = inset0;
    inner.w                    = ig_pct(100.0f);
    inner.h                    = ig_pct(100.0f);
    inner.aspect_ratio         = 0.0f;
    inner.z_index              = 0;
    inner.placeholder_skeleton = false;
    inner.fallback_icon        = IG_ICON_NONE;
    ig_build_image_plain_(ctx, 0u, &inner);

    ig_builder_pop(ctx);
    return wrap;
}
