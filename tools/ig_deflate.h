/*
 * tools/ig_deflate.h — Shared Pure ISO C11 RFC 1951 Raw DEFLATE Encoder
 *
 * Self-contained LZ77 + length-limited Dynamic Huffman RFC 1951 encoder
 * (zero zlib/external deps). Used by `gen_doc_blob` and `igni shader compile`.
 */
#ifndef IG_DEFLATE_H
#define IG_DEFLATE_H

#include <stddef.h>
#include <stdint.h>

/* Compress `src[0..src_len]` into a malloc'd raw RFC 1951 DEFLATE stream.
 * Caller frees the returned buffer. Returns NULL on failure. */
uint8_t *ig_deflate_raw(const uint8_t *src, size_t src_len, size_t *out_len);

/* Same as ig_deflate_raw(), optionally splitting into two dynamic Huffman blocks
 * at `split_off` (useful for heterogeneous binary tables + UTF-8 string pools). */
uint8_t *ig_deflate_raw_split(const uint8_t *src, size_t src_len,
                              size_t split_off, size_t *out_len);

#endif /* IG_DEFLATE_H */
