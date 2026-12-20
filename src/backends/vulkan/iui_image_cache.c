#define _POSIX_C_SOURCE 200809L
#include "iui_image_cache.h"
#include <igniteui/core/iui_color.h>

#include <fcntl.h>
#include <png.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <jpeglib.h>
#include <webp/decode.h>

static uint8_t *read_local_file(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz <= 0 || sz > (16L * 1024L * 1024L)) { fclose(f); return NULL; }
    rewind(f);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return NULL; }
    size_t n = fread(buf, 1u, (size_t)sz, f);
    fclose(f);
    if (n == 0) { free(buf); return NULL; }
    *out_len = n;
    return buf;
}

static uint8_t *load_source_bytes(iui_image_cache_t *c, const char *source, size_t *out_len) {
    if (!source || !source[0]) return NULL;
    if (strncmp(source, "file://", 7) == 0) {
        return read_local_file(source + 7, out_len);
    }
    if (strstr(source, "://") != NULL) {
        pthread_mutex_lock(&c->mu);
        iui_asset_loader_fn fn = c->loader_fn;
        void *ud = c->loader_ud;
        pthread_mutex_unlock(&c->mu);
        return fn ? fn(source, out_len, ud) : NULL;
    }
    return read_local_file(source, out_len);
}

/* ==================== PNG / JPEG / WebP Decoders -> Straight RGBA8 ==================== */

typedef struct {
    const uint8_t *data;
    size_t         len;
    size_t         pos;
} png_mem_reader_t;

static void png_mem_read_cb(png_structp png, png_bytep out, png_size_t count) {
    png_mem_reader_t *r = (png_mem_reader_t *)png_get_io_ptr(png);
    if (!r || r->pos + count > r->len) {
        png_error(png, "truncated png");
        return;
    }
    memcpy(out, r->data + r->pos, count);
    r->pos += count;
}

static uint8_t *decode_png_mem(const uint8_t *data, size_t len, uint32_t *out_w, uint32_t *out_h) {
    if (len < 8 || png_sig_cmp(data, 0, 8) != 0) return NULL;
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (!png) return NULL;
    png_infop info = png_create_info_struct(png);
    if (!info) { png_destroy_read_struct(&png, NULL, NULL); return NULL; }

    uint8_t *rgba = NULL;
    png_bytep *rows = NULL;
    if (setjmp(png_jmpbuf(png))) {
        free(rows);
        free(rgba);
        png_destroy_read_struct(&png, &info, NULL);
        return NULL;
    }

    png_mem_reader_t rdr = { .data = data, .len = len, .pos = 0 };
    png_set_read_fn(png, &rdr, png_mem_read_cb);
    png_read_info(png, info);

    png_uint_32 w = png_get_image_width(png, info);
    png_uint_32 h = png_get_image_height(png, info);
    if (w == 0 || h == 0 || w > 4096 || h > 4096) {
        png_destroy_read_struct(&png, &info, NULL);
        return NULL;
    }
    int ct = png_get_color_type(png, info);
    int bd = png_get_bit_depth(png, info);
    if (bd == 16) png_set_strip_16(png);
    if (ct == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (ct == PNG_COLOR_TYPE_GRAY && bd < 8) png_set_expand_gray_1_2_4_to_8(png);
    if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
    if (ct == PNG_COLOR_TYPE_RGB || ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_PALETTE) {
        png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
    }
    if (ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_GRAY_ALPHA) {
        png_set_gray_to_rgb(png);
    }
    png_read_update_info(png, info);

    rgba = (uint8_t *)malloc((size_t)w * (size_t)h * 4u);
    rows = (png_bytep *)malloc((size_t)h * sizeof(png_bytep));
    if (!rgba || !rows) {
        free(rows);
        free(rgba);
        png_destroy_read_struct(&png, &info, NULL);
        return NULL;
    }
    for (png_uint_32 y = 0; y < h; y++) rows[y] = rgba + (size_t)y * (size_t)w * 4u;
    png_read_image(png, rows);
    free(rows);
    png_destroy_read_struct(&png, &info, NULL);
    *out_w = (uint32_t)w;
    *out_h = (uint32_t)h;
    return rgba;
}

typedef struct {
    struct jpeg_error_mgr pub;
    jmp_buf               jb;
} jpeg_err_ctx_t;

static void jpeg_err_exit(j_common_ptr cinfo) {
    jpeg_err_ctx_t *ec = (jpeg_err_ctx_t *)cinfo->err;
    longjmp(ec->jb, 1);
}

static uint8_t *decode_jpeg_mem(const uint8_t *data, size_t len, uint32_t *out_w, uint32_t *out_h) {
    if (len < 3 || data[0] != 0xFF || data[1] != 0xD8) return NULL;

    struct jpeg_decompress_struct cinfo;
    jpeg_err_ctx_t jerr;
    uint8_t *rgba = NULL;
    uint8_t *row_rgb = NULL;

    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = jpeg_err_exit;
    if (setjmp(jerr.jb)) {
        free(row_rgb);
        free(rgba);
        jpeg_destroy_decompress(&cinfo);
        return NULL;
    }

    jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, data, (unsigned long)len);
    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK) {
        jpeg_destroy_decompress(&cinfo);
        return NULL;
    }
    cinfo.out_color_space = JCS_RGB;
    jpeg_start_decompress(&cinfo);

    uint32_t w = cinfo.output_width;
    uint32_t h = cinfo.output_height;
    if (w == 0 || h == 0 || w > 4096 || h > 4096) {
        jpeg_destroy_decompress(&cinfo);
        return NULL;
    }
    rgba = (uint8_t *)malloc((size_t)w * (size_t)h * 4u);
    row_rgb = (uint8_t *)malloc((size_t)w * 3u);
    if (!rgba || !row_rgb) {
        free(row_rgb);
        free(rgba);
        jpeg_destroy_decompress(&cinfo);
        return NULL;
    }

    while (cinfo.output_scanline < h) {
        JSAMPROW ptrs[1] = { row_rgb };
        uint32_t y = cinfo.output_scanline;
        jpeg_read_scanlines(&cinfo, ptrs, 1);
        uint8_t *dst = rgba + (size_t)y * (size_t)w * 4u;
        for (uint32_t x = 0; x < w; x++) {
            dst[x * 4u + 0u] = row_rgb[x * 3u + 0u];
            dst[x * 4u + 1u] = row_rgb[x * 3u + 1u];
            dst[x * 4u + 2u] = row_rgb[x * 3u + 2u];
            dst[x * 4u + 3u] = 255u;
        }
    }
    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    free(row_rgb);
    *out_w = w;
    *out_h = h;
    return rgba;
}

static uint8_t *decode_webp_mem(const uint8_t *data, size_t len, uint32_t *out_w, uint32_t *out_h) {
    if (len < 12 || memcmp(data, "RIFF", 4) != 0 || memcmp(data + 8, "WEBP", 4) != 0) {
        return NULL;
    }
    int w = 0, h = 0;
    if (!WebPGetInfo(data, len, &w, &h) || w <= 0 || h <= 0 || w > 4096 || h > 4096) {
        return NULL;
    }
    uint8_t *rgba = (uint8_t *)malloc((size_t)w * (size_t)h * 4u);
    if (!rgba) return NULL;
    if (!WebPDecodeRGBAInto(data, len, rgba, (size_t)w * (size_t)h * 4u, w * 4)) {
        free(rgba);
        return NULL;
    }
    *out_w = (uint32_t)w;
    *out_h = (uint32_t)h;
    return rgba;
}

static uint8_t *decode_any_image(const uint8_t *data, size_t len, uint32_t *out_w, uint32_t *out_h) {
    uint8_t *px = decode_jpeg_mem(data, len, out_w, out_h);
    if (px) return px;
    px = decode_webp_mem(data, len, out_w, out_h);
    if (px) return px;
    return decode_png_mem(data, len, out_w, out_h);
}

static void resample_to_tile_premul(const uint8_t *src, uint32_t sw, uint32_t sh, uint8_t *dst_tile) {
    uint32_t side = sw < sh ? sw : sh;
    uint32_t ox = (sw - side) / 2u;
    uint32_t oy = (sh - side) / 2u;
    const uint32_t inner = IUI_IMG_TILE_INNER;
    const uint32_t stride = IUI_IMG_TILE_SIZE;

    for (uint32_t y = 0; y < inner; y++) {
        float sy_f = ((float)y + 0.5f) * (float)side / (float)inner - 0.5f;
        if (sy_f < 0.0f) sy_f = 0.0f;
        uint32_t y0 = (uint32_t)sy_f;
        uint32_t y1 = y0 + 1u < side ? y0 + 1u : side - 1u;
        float fy = sy_f - (float)y0;
        y0 += oy;
        y1 += oy;

        for (uint32_t x = 0; x < inner; x++) {
            float sx_f = ((float)x + 0.5f) * (float)side / (float)inner - 0.5f;
            if (sx_f < 0.0f) sx_f = 0.0f;
            uint32_t x0 = (uint32_t)sx_f;
            uint32_t x1 = x0 + 1u < side ? x0 + 1u : side - 1u;
            float fx = sx_f - (float)x0;
            x0 += ox;
            x1 += ox;

            const uint8_t *p00 = src + ((size_t)y0 * sw + x0) * 4u;
            const uint8_t *p10 = src + ((size_t)y0 * sw + x1) * 4u;
            const uint8_t *p01 = src + ((size_t)y1 * sw + x0) * 4u;
            const uint8_t *p11 = src + ((size_t)y1 * sw + x1) * 4u;

            float w00 = (1.0f - fx) * (1.0f - fy);
            float w10 = fx * (1.0f - fy);
            float w01 = (1.0f - fx) * fy;
            float w11 = fx * fy;

            float r = p00[0] * w00 + p10[0] * w10 + p01[0] * w01 + p11[0] * w11;
            float g = p00[1] * w00 + p10[1] * w10 + p01[1] * w01 + p11[1] * w11;
            float b = p00[2] * w00 + p10[2] * w10 + p01[2] * w01 + p11[2] * w11;
            float a = p00[3] * w00 + p10[3] * w10 + p01[3] * w01 + p11[3] * w11;
            float af = a / 255.0f;

            uint8_t *d = dst_tile + ((size_t)(y + 1u) * stride + (x + 1u)) * 4u;
            d[0] = (uint8_t)(r * af + 0.5f);
            d[1] = (uint8_t)(g * af + 0.5f);
            d[2] = (uint8_t)(b * af + 0.5f);
            d[3] = (uint8_t)(a + 0.5f);
        }
        memcpy(dst_tile + ((size_t)(y + 1u) * stride + 0u) * 4u,
               dst_tile + ((size_t)(y + 1u) * stride + 1u) * 4u, 4u);
        memcpy(dst_tile + ((size_t)(y + 1u) * stride + (stride - 1u)) * 4u,
               dst_tile + ((size_t)(y + 1u) * stride + (stride - 2u)) * 4u, 4u);
    }
    memcpy(dst_tile, dst_tile + (size_t)stride * 4u, (size_t)stride * 4u);
    memcpy(dst_tile + (size_t)(stride - 1u) * stride * 4u,
           dst_tile + (size_t)(stride - 2u) * stride * 4u, (size_t)stride * 4u);
}

static void signal_wake(iui_image_cache_t *c) {
    if (c->wake_pipe[1] >= 0) {
        uint8_t b = 1u;
        ssize_t r = write(c->wake_pipe[1], &b, 1u);
        (void)r;
    }
}

static bool decode_into_slot(iui_image_cache_t *c, int slot_idx, const char *source) {
    size_t raw_len = 0;
    uint8_t *raw = load_source_bytes(c, source, &raw_len);
    if (!raw) return false;

    uint32_t w = 0, h = 0;
    uint8_t *rgba = decode_any_image(raw, raw_len, &w, &h);
    free(raw);
    if (!rgba) return false;

    iui_rgba_t dom = { 0 }, vivid = { 0 };
    bool has_col = iui_color_extract_rgba(rgba, w, h, &dom, &vivid);

    uint8_t *tile = (uint8_t *)malloc((size_t)IUI_IMG_TILE_SIZE * IUI_IMG_TILE_SIZE * 4u);
    if (!tile) {
        free(rgba);
        return false;
    }
    resample_to_tile_premul(rgba, w, h, tile);
    free(rgba);

    pthread_mutex_lock(&c->mu);
    iui_image_slot_t *s = &c->slots[slot_idx];
    if (strcmp(s->key, source) == 0 && s->state == IUI_IMG_LOADING) {
        memcpy(s->tile_pixels, tile, (size_t)IUI_IMG_TILE_SIZE * IUI_IMG_TILE_SIZE * 4u);
        s->src_w = (uint16_t)(w > 65535u ? 65535u : w);
        s->src_h = (uint16_t)(h > 65535u ? 65535u : h);
        s->has_color = has_col;
        s->dominant = dom;
        s->vivid = vivid;
        s->gpu_dirty = true;
        s->state = IUI_IMG_READY;
    }
    pthread_mutex_unlock(&c->mu);
    free(tile);
    return true;
}

static void *image_worker_main(void *arg) {
    iui_image_cache_t *c = (iui_image_cache_t *)arg;
    for (;;) {
        pthread_mutex_lock(&c->mu);
        while (!c->stopping && c->q_count == 0u) {
            pthread_cond_wait(&c->cv, &c->mu);
        }
        if (c->stopping) {
            pthread_mutex_unlock(&c->mu);
            break;
        }
        iui_image_job_t job = c->queue[c->q_head];
        c->q_head = (c->q_head + 1u) % IUI_IMG_QUEUE_CAP;
        c->q_count--;
        pthread_mutex_unlock(&c->mu);

        bool ok = decode_into_slot(c, job.slot_idx, job.source);
        if (!ok) {
            pthread_mutex_lock(&c->mu);
            iui_image_slot_t *s = &c->slots[job.slot_idx];
            if (strcmp(s->key, job.source) == 0 && s->state == IUI_IMG_LOADING) {
                s->state = IUI_IMG_FAILED;
            }
            pthread_mutex_unlock(&c->mu);
        }
        signal_wake(c);
    }
    return NULL;
}

bool iui_image_cache_init(iui_image_cache_t *c) {
    if (!c) return false;
    memset(c, 0, sizeof(*c));
    c->wake_pipe[0] = -1;
    c->wake_pipe[1] = -1;

    if (pipe(c->wake_pipe) == 0) {
        for (int i = 0; i < 2; i++) {
            int fl = fcntl(c->wake_pipe[i], F_GETFL, 0);
            if (fl >= 0) (void)fcntl(c->wake_pipe[i], F_SETFL, fl | O_NONBLOCK);
            (void)fcntl(c->wake_pipe[i], F_SETFD, FD_CLOEXEC);
        }
    }

    size_t tile_bytes = (size_t)IUI_IMG_TILE_SIZE * IUI_IMG_TILE_SIZE * 4u;
    for (uint32_t i = 0; i < IUI_IMG_MAX_SLOTS; i++) {
        iui_image_slot_t *s = &c->slots[i];
        s->tile_idx = i;
        s->tile_pixels = (uint8_t *)calloc(tile_bytes, 1u);
        if (!s->tile_pixels) {
            iui_image_cache_destroy(c);
            return false;
        }
        uint32_t cx = (i % IUI_IMG_COLS) * IUI_IMG_TILE_SIZE;
        uint32_t cy = (i / IUI_IMG_COLS) * IUI_IMG_TILE_SIZE;
        s->u0 = (float)(cx + 1u) / (float)IUI_IMG_ATLAS_W;
        s->v0 = (float)(cy + 1u) / (float)IUI_IMG_ATLAS_H;
        s->u1 = (float)(cx + 1u + IUI_IMG_TILE_INNER) / (float)IUI_IMG_ATLAS_W;
        s->v1 = (float)(cy + 1u + IUI_IMG_TILE_INNER) / (float)IUI_IMG_ATLAS_H;
    }

    pthread_mutex_init(&c->mu, NULL);
    pthread_cond_init(&c->cv, NULL);
    if (pthread_create(&c->worker, NULL, image_worker_main, c) == 0) {
        c->worker_started = true;
    }
    return true;
}

void iui_image_cache_destroy(iui_image_cache_t *c) {
    if (!c) return;
    if (c->worker_started) {
        pthread_mutex_lock(&c->mu);
        c->stopping = true;
        pthread_cond_broadcast(&c->cv);
        pthread_mutex_unlock(&c->mu);
        pthread_join(c->worker, NULL);
        c->worker_started = false;
    }
    pthread_cond_destroy(&c->cv);
    pthread_mutex_destroy(&c->mu);
    for (uint32_t i = 0; i < IUI_IMG_MAX_SLOTS; i++) {
        free(c->slots[i].tile_pixels);
        c->slots[i].tile_pixels = NULL;
    }
    if (c->wake_pipe[0] >= 0) close(c->wake_pipe[0]);
    if (c->wake_pipe[1] >= 0) close(c->wake_pipe[1]);
    c->wake_pipe[0] = -1;
    c->wake_pipe[1] = -1;
}

void iui_image_cache_set_loader(iui_image_cache_t *c, iui_asset_loader_fn fn, void *ud) {
    if (!c) return;
    pthread_mutex_lock(&c->mu);
    c->loader_fn = fn;
    c->loader_ud = ud;
    pthread_mutex_unlock(&c->mu);
}

int iui_image_cache_wake_fd(const iui_image_cache_t *c) {
    return c ? c->wake_pipe[0] : -1;
}

void iui_image_cache_drain_wake(iui_image_cache_t *c) {
    if (!c || c->wake_pipe[0] < 0) return;
    uint8_t buf[64];
    while (read(c->wake_pipe[0], buf, sizeof(buf)) > 0) {}
}

static int alloc_lru_slot_locked(iui_image_cache_t *c) {
    int victim = -1;
    uint64_t oldest = UINT64_MAX;
    for (int i = 0; i < (int)IUI_IMG_MAX_SLOTS; i++) {
        if (c->slots[i].state == IUI_IMG_EMPTY) return i;
    }
    for (int i = 0; i < (int)IUI_IMG_MAX_SLOTS; i++) {
        if (c->slots[i].state == IUI_IMG_LOADING) continue;
        if (c->slots[i].last_used < oldest) {
            oldest = c->slots[i].last_used;
            victim = i;
        }
    }
    return victim >= 0 ? victim : 0;
}

const iui_image_slot_t *iui_image_cache_get(iui_image_cache_t *c, const char *source) {
    if (!c || !source || !source[0]) return NULL;
    pthread_mutex_lock(&c->mu);
    c->lru_clock++;

    for (int i = 0; i < (int)IUI_IMG_MAX_SLOTS; i++) {
        iui_image_slot_t *s = &c->slots[i];
        if (s->state != IUI_IMG_EMPTY && strcmp(s->key, source) == 0) {
            s->last_used = c->lru_clock;
            const iui_image_slot_t *res = (s->state == IUI_IMG_READY) ? s : NULL;
            pthread_mutex_unlock(&c->mu);
            return res;
        }
    }

    int idx = alloc_lru_slot_locked(c);
    iui_image_slot_t *s = &c->slots[idx];
    snprintf(s->key, sizeof(s->key), "%s", source);
    s->state = IUI_IMG_LOADING;
    s->last_used = c->lru_clock;
    s->has_color = false;
    s->gpu_dirty = false;

    if (c->q_count < IUI_IMG_QUEUE_CAP) {
        c->queue[c->q_tail].slot_idx = idx;
        snprintf(c->queue[c->q_tail].source, sizeof(c->queue[c->q_tail].source), "%s", source);
        c->q_tail = (c->q_tail + 1u) % IUI_IMG_QUEUE_CAP;
        c->q_count++;
        pthread_cond_signal(&c->cv);
    } else {
        s->state = IUI_IMG_EMPTY;
        s->key[0] = '\0';
    }
    pthread_mutex_unlock(&c->mu);
    return NULL;
}

const iui_image_slot_t *iui_image_cache_load_sync(iui_image_cache_t *c, const char *source) {
    if (!c || !source || !source[0]) return NULL;
    pthread_mutex_lock(&c->mu);
    c->lru_clock++;
    for (int i = 0; i < (int)IUI_IMG_MAX_SLOTS; i++) {
        if (c->slots[i].state == IUI_IMG_READY && strcmp(c->slots[i].key, source) == 0) {
            c->slots[i].last_used = c->lru_clock;
            const iui_image_slot_t *res = &c->slots[i];
            pthread_mutex_unlock(&c->mu);
            return res;
        }
    }
    int idx = alloc_lru_slot_locked(c);
    iui_image_slot_t *s = &c->slots[idx];
    snprintf(s->key, sizeof(s->key), "%s", source);
    s->state = IUI_IMG_LOADING;
    s->last_used = c->lru_clock;
    s->has_color = false;
    s->gpu_dirty = false;
    pthread_mutex_unlock(&c->mu);

    if (!decode_into_slot(c, idx, source)) {
        pthread_mutex_lock(&c->mu);
        s->state = IUI_IMG_FAILED;
        pthread_mutex_unlock(&c->mu);
        return NULL;
    }
    return s;
}
