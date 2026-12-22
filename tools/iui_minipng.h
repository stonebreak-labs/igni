/*
 * tools/iui_minipng.h — Self-contained Pure ISO C11 RFC 1950/1951 Inflate & PNG RGBA8 Codec
 *
 * Compiled once into tools/iui_minipng.c and linked into bin/igni, static bin/musl/igni,
 * and test harnesses so there is zero duplicated inflate/PNG code across commands.
 */
#ifndef IUI_MINIPNG_H
#define IUI_MINIPNG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Raw RFC 1951 DEFLATE inflate (stored, fixed Huffman, dynamic Huffman). */
bool iui_minipng_inflate_raw(const uint8_t *src, size_t src_len,
                             uint8_t *dst, size_t dst_cap, size_t *out_len);

/* RFC 1950 zlib-wrapped DEFLATE inflate. */
bool iui_minipng_inflate_zlib(const uint8_t *src, size_t src_len,
                              uint8_t *dst, size_t dst_cap, size_t *out_len);

/* Decode a PNG buffer in RAM to tightly-packed RGBA8 (caller frees *out_rgba). */
bool iui_minipng_read_rgba_mem(const uint8_t *buf, size_t len,
                               uint32_t *out_w, uint32_t *out_h,
                               uint8_t **out_rgba);

/* Decode a PNG file from disk to tightly-packed RGBA8 (caller frees *out_rgba). */
bool iui_minipng_read_rgba(const char *path,
                           uint32_t *out_w, uint32_t *out_h,
                           uint8_t **out_rgba);

/* Write tightly-packed RGBA8 pixels to a valid PNG file on disk. */
bool iui_minipng_write_rgba(const char *path,
                            const uint8_t *rgba, uint32_t w, uint32_t h);

#endif /* IUI_MINIPNG_H */
