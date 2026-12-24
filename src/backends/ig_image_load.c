#include "igni/backends/ig_image_load.h"

#include <string.h>

#ifdef __wasm__

/* ==================== WebAssembly Zero-Decoder Async Image Loader ====================
 * Delegates PNG / JPEG / WebP / AVIF decoding to the browser's native createImageBitmap()
 * worker thread and imports the resulting GPU texture via IG_EXT_IMAGE_WEB_HANDLE.
 * Adds 0 bytes of codec code to .wasm binaries!
 */

extern void ig_wasm_js_image_load_url(uint32_t req_id, const char *url_ptr,
                                      uint32_t url_len, uint32_t flags);
extern void ig_wasm_js_image_load_mem(uint32_t req_id, const uint8_t *bytes_ptr,
                                      uint32_t bytes_len, uint32_t flags);

#define IG_WASM_MAX_IMG_REQS 64u

typedef struct {
    bool               active;
    uint32_t           req_id;
    ig_ctx_t          *ctx;
    uint32_t           flags;
    ig_image_load_cb_t cb;
    void              *ud;
} ig_wasm_img_req_t;

static ig_wasm_img_req_t g_img_reqs[IG_WASM_MAX_IMG_REQS];
static uint32_t          g_next_img_req_id = 1u;

static uint32_t wasm_alloc_img_req(ig_ctx_t *ctx, uint32_t flags, ig_image_load_cb_t cb, void *ud) {
    for (uint32_t i = 0u; i < IG_WASM_MAX_IMG_REQS; i++) {
        if (!g_img_reqs[i].active) {
            uint32_t id = g_next_img_req_id++;
            if (id == 0u) id = g_next_img_req_id++;
            g_img_reqs[i].active = true;
            g_img_reqs[i].req_id = id;
            g_img_reqs[i].ctx    = ctx;
            g_img_reqs[i].flags  = flags;
            g_img_reqs[i].cb     = cb;
            g_img_reqs[i].ud     = ud;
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

bool ig_image_load_url_async(ig_ctx_t *ctx, const char *url, uint32_t flags,
                              ig_image_load_cb_t cb, void *ud) {
    if (!ctx || !url || !url[0]) return false;
    uint32_t rid = wasm_alloc_img_req(ctx, flags, cb, ud);
    if (rid == 0u) return false;
    ig_wasm_js_image_load_url(rid, url, (uint32_t)strlen(url), flags);
    return true;
}

bool ig_image_load_mem_async(ig_ctx_t *ctx, const uint8_t *bytes, size_t len, uint32_t flags,
                              ig_image_load_cb_t cb, void *ud) {
    if (!ctx || !bytes || len == 0u || len > (size_t)UINT32_MAX) return false;
    uint32_t rid = wasm_alloc_img_req(ctx, flags, cb, ud);
    if (rid == 0u) return false;
    ig_wasm_js_image_load_mem(rid, bytes, (uint32_t)len, flags);
    return true;
}

#else /* Native Linux Host Loader (libpng16 + optional libjpeg / libwebp) */

#include <png.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef IG_IMAGE_HAS_JPEG
#include <jpeglib.h>
#endif

#ifdef IG_IMAGE_HAS_WEBP
#include <webp/decode.h>
#endif

#define IG_IMG_LOAD_MAX_FILE_BYTES (64u * 1024u * 1024u)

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

ig_image_t ig_image_load_mem(ig_ctx_t *ctx, const uint8_t *bytes, size_t len, uint32_t flags) {
    if (!ctx || !bytes || len < 8u) return IG_IMAGE_NULL;

    uint8_t *rgba = NULL;
    uint32_t w = 0u, h = 0u;
    bool ok = false;

    if (len >= 8u && png_sig_cmp(bytes, 0u, 8u) == 0) {
        ok = ig_decode_png_mem(bytes, len, &rgba, &w, &h);
    }
#ifdef IG_IMAGE_HAS_JPEG
    else if (len >= 3u && bytes[0] == 0xFFu && bytes[1] == 0xD8u && bytes[2] == 0xFFu) {
        ok = ig_decode_jpeg_mem(bytes, len, &rgba, &w, &h);
    }
#endif
#ifdef IG_IMAGE_HAS_WEBP
    else if (len >= 12u && memcmp(bytes, "RIFF", 4u) == 0 && memcmp(bytes + 8u, "WEBP", 4u) == 0) {
        ok = ig_decode_webp_mem(bytes, len, &rgba, &w, &h);
    }
#endif

    if (!ok || !rgba) {
        free(rgba);
        return IG_IMAGE_NULL;
    }
    ig_image_t img = ig_image_create_rgba8(ctx, rgba, w, h, flags);
    free(rgba);
    return img;
}

ig_image_t ig_image_load_file(ig_ctx_t *ctx, const char *path, uint32_t flags) {
    if (!ctx || !path || !path[0]) return IG_IMAGE_NULL;
    FILE *fp = fopen(path, "rb");
    if (!fp) return IG_IMAGE_NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return IG_IMAGE_NULL; }
    long fsz = ftell(fp);
    if (fsz <= 0 || (uint64_t)fsz > (uint64_t)IG_IMG_LOAD_MAX_FILE_BYTES) {
        fclose(fp);
        return IG_IMAGE_NULL;
    }
    if (fseek(fp, 0, SEEK_SET) != 0) { fclose(fp); return IG_IMAGE_NULL; }
    uint8_t *buf = (uint8_t *)malloc((size_t)fsz);
    if (!buf) { fclose(fp); return IG_IMAGE_NULL; }
    size_t got = fread(buf, 1u, (size_t)fsz, fp);
    fclose(fp);
    if (got != (size_t)fsz) {
        free(buf);
        return IG_IMAGE_NULL;
    }
    ig_image_t img = ig_image_load_mem(ctx, buf, got, flags);
    free(buf);
    return img;
}

bool ig_image_load_url_async(ig_ctx_t *ctx, const char *url, uint32_t flags,
                              ig_image_load_cb_t cb, void *ud) {
    if (!ctx || !url || !url[0]) return false;
    const char *path = url;
    if (strncmp(url, "file://", 7u) == 0) {
        path = url + 7u;
    } else if (strstr(url, "://") != NULL) {
        /* Network HTTP/HTTPS fetching stays outside libigni (zero networking deps). */
        if (cb) cb(ctx, IG_IMAGE_NULL, 0u, 0u, false, ud);
        return false;
    }
    ig_image_t img = ig_image_load_file(ctx, path, flags);
    uint32_t w = 0u, h = 0u;
    bool ok = !ig_image_is_null(img) && ig_image_info(ctx, img, &w, &h);
    if (cb) cb(ctx, img, w, h, ok, ud);
    return ok;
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
