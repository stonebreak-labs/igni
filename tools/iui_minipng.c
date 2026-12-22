/*
 * tools/iui_minipng.c — Pure ISO C11 RFC 1950/1951 Inflate & PNG RGBA8 Reader/Writer
 *
 * Single compiled translation unit shared by igni verify, igni audit, igni ctl,
 * igni doc (compressed offline docs blob), and test_m10_tools.
 * Supports full RFC 1950/1951 DEFLATE inflate (stored, fixed & dynamic Huffman),
 * all 5 PNG scanline filters, 8/16-bit Gray/GrayA/RGB/RGBA/Palette+tRNS.
 */
#include "iui_minipng.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const uint8_t *data;
    size_t         size;
    size_t         pos;
    uint32_t       bitbuf;
    int            bitcnt;
} mp_bits_t;

static uint32_t mp_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}

static void mp_put_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)(v & 0xFFu);
}

static bool mp_read_bits(mp_bits_t *b, int n, uint32_t *out) {
    while (b->bitcnt < n) {
        if (b->pos >= b->size) return false;
        b->bitbuf |= (uint32_t)b->data[b->pos++] << b->bitcnt;
        b->bitcnt += 8;
    }
    *out = b->bitbuf & ((1u << n) - 1u);
    b->bitbuf >>= n;
    b->bitcnt -= n;
    return true;
}

#define MP_FAST_BITS 9
#define MP_FAST_SIZE (1 << MP_FAST_BITS)
#define MP_FAST_MASK (MP_FAST_SIZE - 1u)

typedef struct {
    int      count[16];
    uint16_t syms[288];
    uint16_t fast[MP_FAST_SIZE]; /* (len << 10) | sym for len <= 9, else 0 */
} mp_huff_t;

static uint16_t mp_bitrev(uint16_t v, int n) {
    uint16_t r = 0u;
    for (int i = 0; i < n; i++) {
        r = (uint16_t)((r << 1) | (v & 1u));
        v >>= 1;
    }
    return r;
}

static bool mp_huff_build(mp_huff_t *h, const uint8_t *lens, int nsyms) {
    memset(h->count, 0, sizeof(h->count));
    memset(h->fast,  0, sizeof(h->fast));
    for (int i = 0; i < nsyms; i++) {
        if (lens[i] > 15u) return false;
        h->count[lens[i]]++;
    }
    if (h->count[0] == nsyms) return true;
    int left = 1;
    for (int len = 1; len <= 15; len++) {
        left <<= 1;
        left -= h->count[len];
        if (left < 0) return false;
    }
    int offs[16];
    uint16_t next_code[16];
    offs[1] = 0;
    for (int len = 1; len < 15; len++) offs[len + 1] = offs[len] + h->count[len];
    uint16_t code = 0u;
    for (int len = 1; len <= 15; len++) {
        code = (uint16_t)((code + h->count[len - 1]) << 1);
        next_code[len] = code;
    }
    for (int sym = 0; sym < nsyms; sym++) {
        int len = lens[sym];
        if (len != 0) {
            h->syms[offs[len]++] = (uint16_t)sym;
            uint16_t c = next_code[len]++;
            if (len <= MP_FAST_BITS) {
                uint16_t rev = mp_bitrev(c, len);
                uint16_t entry = (uint16_t)(((uint32_t)len << 10) | (uint32_t)sym);
                uint32_t step = 1u << len;
                for (uint32_t idx = rev; idx < MP_FAST_SIZE; idx += step) {
                    h->fast[idx] = entry;
                }
            }
        }
    }
    return true;
}

static bool mp_huff_decode(mp_bits_t *b, const mp_huff_t *h, uint32_t *out_sym) {
    while (b->bitcnt < MP_FAST_BITS && b->pos < b->size) {
        b->bitbuf |= (uint32_t)b->data[b->pos++] << b->bitcnt;
        b->bitcnt += 8;
    }
    uint16_t e = h->fast[b->bitbuf & MP_FAST_MASK];
    int flen = (int)(e >> 10);
    if (flen > 0 && flen <= b->bitcnt) {
        b->bitbuf >>= flen;
        b->bitcnt -= flen;
        *out_sym = (uint32_t)(e & 0x3FFu);
        return true;
    }
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= 15; len++) {
        if (b->bitcnt == 0) {
            if (b->pos >= b->size) return false;
            b->bitbuf = (uint32_t)b->data[b->pos++];
            b->bitcnt = 8;
        }
        code |= (int)(b->bitbuf & 1u);
        b->bitbuf >>= 1;
        b->bitcnt -= 1;
        int cnt = h->count[len];
        if (code - cnt < first) {
            *out_sym = h->syms[index + (code - first)];
            return true;
        }
        index += cnt;
        first = (first + cnt) << 1;
        code <<= 1;
    }
    return false;
}

bool iui_minipng_inflate_raw(const uint8_t *src, size_t src_len,
                             uint8_t *dst, size_t dst_cap, size_t *out_len) {
    if (!src || src_len == 0u || (!dst && dst_cap > 0u)) return false;

    mp_bits_t b = { src, src_len, 0u, 0u, 0 };
    size_t op = 0u;

    static const uint16_t k_len_base[29] = {
        3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,
        35,43,51,59,67,83,99,115,131,163,195,227,258
    };
    static const uint8_t k_len_extra[29] = {
        0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0
    };
    static const uint16_t k_dist_base[30] = {
        1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,
        257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
    };
    static const uint8_t k_dist_extra[30] = {
        0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13
    };
    static const uint8_t k_cl_order[19] = {
        16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15
    };

    for (;;) {
        uint32_t bfinal = 0u, btype = 0u;
        if (!mp_read_bits(&b, 1, &bfinal) || !mp_read_bits(&b, 2, &btype)) return false;

        if (btype == 0u) {
            /* Rewind any whole prefetched bytes and align to byte boundary */
            b.pos   -= (size_t)(b.bitcnt >> 3);
            b.bitbuf = 0u;
            b.bitcnt = 0;
            if (b.pos + 4u > b.size) return false;
            uint16_t len  = (uint16_t)((uint16_t)b.data[b.pos] | ((uint16_t)b.data[b.pos + 1u] << 8));
            uint16_t nlen = (uint16_t)((uint16_t)b.data[b.pos + 2u] | ((uint16_t)b.data[b.pos + 3u] << 8));
            b.pos += 4u;
            if ((uint16_t)(len ^ 0xFFFFu) != nlen) return false;
            if (b.pos + len > b.size || op + len > dst_cap) return false;
            if (len > 0u) memcpy(dst + op, b.data + b.pos, len);
            b.pos += len;
            op    += len;
        } else if (btype == 1u || btype == 2u) {
            mp_huff_t hl, hd;
            uint8_t lens[320];
            if (btype == 1u) {
                int i = 0;
                for (; i < 144; i++) lens[i] = 8u;
                for (; i < 256; i++) lens[i] = 9u;
                for (; i < 280; i++) lens[i] = 7u;
                for (; i < 288; i++) lens[i] = 8u;
                if (!mp_huff_build(&hl, lens, 288)) return false;
                for (i = 0; i < 32; i++) lens[i] = 5u;
                if (!mp_huff_build(&hd, lens, 32)) return false;
            } else {
                uint32_t hlit = 0u, hdist = 0u, hclen = 0u;
                if (!mp_read_bits(&b, 5, &hlit) ||
                    !mp_read_bits(&b, 5, &hdist) ||
                    !mp_read_bits(&b, 4, &hclen)) return false;
                int nlit  = (int)hlit + 257;
                int ndist = (int)hdist + 1;
                int ncl   = (int)hclen + 4;
                if (nlit > 286 || ndist > 30) return false;

                uint8_t clens[19];
                memset(clens, 0, sizeof(clens));
                for (int i = 0; i < ncl; i++) {
                    uint32_t v = 0u;
                    if (!mp_read_bits(&b, 3, &v)) return false;
                    clens[k_cl_order[i]] = (uint8_t)v;
                }
                mp_huff_t hcl;
                if (!mp_huff_build(&hcl, clens, 19)) return false;

                int total = nlit + ndist;
                int idx = 0;
                while (idx < total) {
                    uint32_t sym = 0u;
                    if (!mp_huff_decode(&b, &hcl, &sym)) return false;
                    if (sym < 16u) {
                        lens[idx++] = (uint8_t)sym;
                    } else {
                        uint8_t val = 0u;
                        uint32_t rep = 0u, ex = 0u;
                        if (sym == 16u) {
                            if (idx == 0 || !mp_read_bits(&b, 2, &ex)) return false;
                            val = lens[idx - 1];
                            rep = 3u + ex;
                        } else if (sym == 17u) {
                            if (!mp_read_bits(&b, 3, &ex)) return false;
                            rep = 3u + ex;
                        } else if (sym == 18u) {
                            if (!mp_read_bits(&b, 7, &ex)) return false;
                            rep = 11u + ex;
                        } else {
                            return false;
                        }
                        if (idx + (int)rep > total) return false;
                        while (rep--) lens[idx++] = val;
                    }
                }
                if (!mp_huff_build(&hl, lens, nlit) ||
                    !mp_huff_build(&hd, lens + nlit, ndist)) return false;
            }

            for (;;) {
                uint32_t sym = 0u;
                if (!mp_huff_decode(&b, &hl, &sym)) return false;
                if (sym < 256u) {
                    if (op >= dst_cap) return false;
                    dst[op++] = (uint8_t)sym;
                } else if (sym == 256u) {
                    break;
                } else if (sym <= 285u) {
                    uint32_t li = sym - 257u;
                    uint32_t lex = 0u;
                    if (k_len_extra[li] && !mp_read_bits(&b, k_len_extra[li], &lex)) return false;
                    size_t mlen = (size_t)k_len_base[li] + (size_t)lex;

                    uint32_t dsym = 0u;
                    if (!mp_huff_decode(&b, &hd, &dsym) || dsym >= 30u) return false;
                    uint32_t dex = 0u;
                    if (k_dist_extra[dsym] && !mp_read_bits(&b, k_dist_extra[dsym], &dex)) return false;
                    size_t dist = (size_t)k_dist_base[dsym] + (size_t)dex;

                    if (dist == 0u || dist > op || op + mlen > dst_cap) return false;
                    for (size_t k = 0u; k < mlen; k++) {
                        dst[op] = dst[op - dist];
                        op++;
                    }
                } else {
                    return false;
                }
            }
        } else {
            return false;
        }
        if (bfinal) break;
    }

    if (out_len) *out_len = op;
    return true;
}

bool iui_minipng_inflate_zlib(const uint8_t *src, size_t src_len,
                              uint8_t *dst, size_t dst_cap, size_t *out_len) {
    if (!src || src_len < 6u) return false;
    uint8_t cmf = src[0], flg = src[1];
    if ((cmf & 0x0Fu) != 8u || ((((uint32_t)cmf << 8) | flg) % 31u) != 0u) return false;
    size_t hdr = 2u + ((flg & 0x20u) ? 4u : 0u);
    if (hdr >= src_len) return false;
    return iui_minipng_inflate_raw(src + hdr, src_len - hdr, dst, dst_cap, out_len);
}

static uint8_t mp_paeth(int a, int b, int c) {
    int p = a + b - c;
    int pa = p >= a ? p - a : a - p;
    int pb = p >= b ? p - b : b - p;
    int pc = p >= c ? p - c : c - p;
    if (pa <= pb && pa <= pc) return (uint8_t)a;
    if (pb <= pc) return (uint8_t)b;
    return (uint8_t)c;
}

bool iui_minipng_read_rgba_mem(const uint8_t *buf, size_t len,
                               uint32_t *out_w, uint32_t *out_h,
                               uint8_t **out_rgba) {
    if (!out_w || !out_h || !out_rgba) return false;
    *out_w = 0u;
    *out_h = 0u;
    *out_rgba = NULL;
    if (!buf || len < 33u || len > 128u * 1024u * 1024u) return false;

    static const uint8_t k_sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    if (memcmp(buf, k_sig, 8u) != 0) return false;

    uint32_t w = 0u, h = 0u;
    uint8_t bit_depth = 0u, color_type = 0u;
    bool got_ihdr = false;
    uint8_t plte[768];
    uint32_t plte_n = 0u;
    uint8_t trns[256];
    uint32_t trns_n = 0u;
    memset(trns, 255, sizeof(trns));

    uint8_t *idat = NULL;
    size_t idat_len = 0u, idat_cap = 0u;

    size_t off = 8u;
    while (off + 12u <= len) {
        uint32_t clen = mp_be32(buf + off);
        const uint8_t *ctype = buf + off + 4u;
        const uint8_t *cdata = buf + off + 8u;
        if ((size_t)clen > len - off - 12u) { free(idat); return false; }

        if (memcmp(ctype, "IHDR", 4u) == 0 && clen == 13u) {
            w          = mp_be32(cdata + 0u);
            h          = mp_be32(cdata + 4u);
            bit_depth  = cdata[8];
            color_type = cdata[9];
            uint8_t comp = cdata[10], filt = cdata[11], interl = cdata[12];
            if (w == 0u || h == 0u || w > 16384u || h > 16384u ||
                (uint64_t)w * (uint64_t)h > 16777216ull ||
                comp != 0u || filt != 0u || interl != 0u ||
                (bit_depth != 8u && bit_depth != 16u) ||
                (color_type == 3u && bit_depth != 8u)) {
                free(idat); return false;
            }
            got_ihdr = true;
        } else if (memcmp(ctype, "PLTE", 4u) == 0 && clen <= 768u) {
            if (clen > 0u) memcpy(plte, cdata, clen);
            plte_n = clen / 3u;
        } else if (memcmp(ctype, "tRNS", 4u) == 0 && clen <= 256u) {
            if (clen > 0u) memcpy(trns, cdata, clen);
            trns_n = clen;
        } else if (memcmp(ctype, "IDAT", 4u) == 0) {
            if (clen > 0u) {
                if ((size_t)clen > SIZE_MAX - idat_len) { free(idat); return false; }
                size_t need_idat = idat_len + (size_t)clen;
                if (need_idat > 64u * 1024u * 1024u) { free(idat); return false; }
                if (need_idat > idat_cap) {
                    size_t nc = idat_cap ? idat_cap : 65536u;
                    while (nc < need_idat) {
                        if (nc > SIZE_MAX / 2u) { nc = need_idat; break; }
                        nc *= 2u;
                    }
                    uint8_t *ni = (uint8_t *)realloc(idat, nc);
                    if (!ni) { free(idat); return false; }
                    idat = ni;
                    idat_cap = nc;
                }
                memcpy(idat + idat_len, cdata, clen);
                idat_len = need_idat;
            }
        } else if (memcmp(ctype, "IEND", 4u) == 0) {
            break;
        }
        off += 12u + (size_t)clen;
    }

    if (!got_ihdr || !idat || idat_len == 0u) { free(idat); return false; }

    uint32_t ch = 0u;
    if (color_type == 0u)      ch = 1u;
    else if (color_type == 2u) ch = 3u;
    else if (color_type == 3u) ch = 1u;
    else if (color_type == 4u) ch = 2u;
    else if (color_type == 6u) ch = 4u;
    else { free(idat); return false; }

    size_t bpp    = (size_t)ch * (size_t)(bit_depth / 8u);
    size_t stride = (size_t)w * bpp;
    size_t raw_sz = (size_t)h * (stride + 1u);
    uint8_t *raw  = (uint8_t *)malloc(raw_sz);
    if (!raw) { free(idat); return false; }

    size_t inf_len = 0u;
    bool inf_ok = iui_minipng_inflate_zlib(idat, idat_len, raw, raw_sz, &inf_len) && inf_len == raw_sz;
    free(idat);
    if (!inf_ok) { free(raw); return false; }

    /* Unfilter scanlines into tightly packed rows */
    uint8_t *unfilt = (uint8_t *)malloc((size_t)h * stride);
    if (!unfilt) { free(raw); return false; }
    for (uint32_t y = 0u; y < h; y++) {
        const uint8_t *srow = raw + (size_t)y * (stride + 1u);
        uint8_t ftype = srow[0];
        const uint8_t *src = srow + 1u;
        uint8_t *dst = unfilt + (size_t)y * stride;
        const uint8_t *prev = (y > 0u) ? (unfilt + (size_t)(y - 1u) * stride) : NULL;

        for (size_t i = 0u; i < stride; i++) {
            uint8_t a = (i >= bpp) ? dst[i - bpp] : 0u;
            uint8_t b = prev ? prev[i] : 0u;
            uint8_t c = (prev && i >= bpp) ? prev[i - bpp] : 0u;
            uint8_t v = src[i];
            if (ftype == 0u)      dst[i] = v;
            else if (ftype == 1u) dst[i] = (uint8_t)(v + a);
            else if (ftype == 2u) dst[i] = (uint8_t)(v + b);
            else if (ftype == 3u) dst[i] = (uint8_t)(v + (uint8_t)(((int)a + (int)b) >> 1));
            else if (ftype == 4u) dst[i] = (uint8_t)(v + mp_paeth((int)a, (int)b, (int)c));
            else { free(unfilt); free(raw); return false; }
        }
    }
    free(raw);

    uint8_t *rgba = (uint8_t *)malloc((size_t)w * (size_t)h * 4u);
    if (!rgba) { free(unfilt); return false; }

    size_t step = (bit_depth == 16u) ? 2u : 1u;
    size_t total = (size_t)w * (size_t)h;
    for (size_t i = 0u; i < total; i++) {
        const uint8_t *p = unfilt + i * bpp;
        uint8_t *o = rgba + i * 4u;
        if (color_type == 6u) {
            o[0] = p[0]; o[1] = p[step]; o[2] = p[2u * step]; o[3] = p[3u * step];
        } else if (color_type == 2u) {
            o[0] = p[0]; o[1] = p[step]; o[2] = p[2u * step]; o[3] = 255u;
        } else if (color_type == 0u) {
            o[0] = o[1] = o[2] = p[0]; o[3] = 255u;
        } else if (color_type == 4u) {
            o[0] = o[1] = o[2] = p[0]; o[3] = p[step];
        } else if (color_type == 3u) {
            uint8_t idx = p[0];
            if (idx < plte_n) {
                o[0] = plte[idx * 3u + 0u];
                o[1] = plte[idx * 3u + 1u];
                o[2] = plte[idx * 3u + 2u];
                o[3] = (idx < trns_n) ? trns[idx] : 255u;
            } else {
                o[0] = o[1] = o[2] = 0u; o[3] = 255u;
            }
        }
    }
    free(unfilt);

    *out_w    = w;
    *out_h    = h;
    *out_rgba = rgba;
    return true;
}

bool iui_minipng_read_rgba(const char *path,
                           uint32_t *out_w, uint32_t *out_h,
                           uint8_t **out_rgba) {
    if (!out_w || !out_h || !out_rgba) return false;
    *out_w = 0u;
    *out_h = 0u;
    *out_rgba = NULL;
    if (!path) return false;

    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return false; }
    long fsz = ftell(fp);
    if (fsz < 33L || fsz > 128L * 1024L * 1024L) { fclose(fp); return false; }
    rewind(fp);
    uint8_t *file = (uint8_t *)malloc((size_t)fsz);
    if (!file) { fclose(fp); return false; }
    size_t rd = fread(file, 1u, (size_t)fsz, fp);
    fclose(fp);
    if (rd != (size_t)fsz) { free(file); return false; }

    bool ok = iui_minipng_read_rgba_mem(file, (size_t)fsz, out_w, out_h, out_rgba);
    free(file);
    return ok;
}

static uint32_t mp_crc32_update(uint32_t crc, const uint8_t *buf, size_t len) {
    crc ^= 0xFFFFFFFFu;
    for (size_t i = 0u; i < len; i++) {
        crc ^= (uint32_t)buf[i];
        for (int k = 0; k < 8; k++) {
            crc = (crc & 1u) ? (0xEDB88320u ^ (crc >> 1)) : (crc >> 1);
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

static bool mp_write_chunk(FILE *fp, const char type[4], const uint8_t *data, uint32_t len) {
    uint8_t hdr[8];
    mp_put_be32(hdr, len);
    memcpy(hdr + 4, type, 4u);
    if (fwrite(hdr, 1u, 8u, fp) != 8u) return false;
    if (len > 0u && fwrite(data, 1u, len, fp) != len) return false;
    uint32_t crc = mp_crc32_update(0u, (const uint8_t *)type, 4u);
    if (len > 0u) crc = mp_crc32_update(crc, data, len);
    uint8_t cbuf[4];
    mp_put_be32(cbuf, crc);
    return fwrite(cbuf, 1u, 4u, fp) == 4u;
}

bool iui_minipng_write_rgba(const char *path,
                            const uint8_t *rgba, uint32_t w, uint32_t h) {
    if (!path || !rgba || w == 0u || h == 0u) return false;
    size_t row_bytes = (size_t)w * 4u + 1u;
    size_t raw_len   = (size_t)h * row_bytes;
    uint8_t *raw = (uint8_t *)malloc(raw_len);
    if (!raw) return false;
    for (uint32_t y = 0u; y < h; y++) {
        raw[(size_t)y * row_bytes] = 0u; /* Filter: None */
        memcpy(raw + (size_t)y * row_bytes + 1u, rgba + (size_t)y * (size_t)w * 4u, (size_t)w * 4u);
    }

    /* Compute Adler-32 over raw scanlines */
    uint32_t s1 = 1u, s2 = 0u;
    for (size_t i = 0u; i < raw_len; i++) {
        s1 = (s1 + raw[i]) % 65521u;
        s2 = (s2 + s1) % 65521u;
    }
    uint32_t adler = (s2 << 16) | s1;

    /* Wrap in valid RFC 1950 zlib stream of stored DEFLATE blocks */
    size_t nblocks = (raw_len + 65534u) / 65535u;
    if (nblocks == 0u) nblocks = 1u;
    size_t zlen = 2u + raw_len + nblocks * 5u + 4u;
    uint8_t *zbuf = (uint8_t *)malloc(zlen);
    if (!zbuf) { free(raw); return false; }

    size_t zp = 0u;
    zbuf[zp++] = 0x78u;
    zbuf[zp++] = 0x01u;
    size_t off = 0u;
    while (off < raw_len || (raw_len == 0u && zp == 2u)) {
        size_t rem = raw_len - off;
        uint16_t blk = (rem > 65535u) ? 65535u : (uint16_t)rem;
        bool last = (off + blk >= raw_len);
        zbuf[zp++] = last ? 0x01u : 0x00u;
        zbuf[zp++] = (uint8_t)(blk & 0xFFu);
        zbuf[zp++] = (uint8_t)(blk >> 8);
        uint16_t nblk = (uint16_t)(blk ^ 0xFFFFu);
        zbuf[zp++] = (uint8_t)(nblk & 0xFFu);
        zbuf[zp++] = (uint8_t)(nblk >> 8);
        if (blk > 0u) {
            memcpy(zbuf + zp, raw + off, blk);
            zp  += blk;
            off += blk;
        }
        if (last) break;
    }
    mp_put_be32(zbuf + zp, adler);
    zp += 4u;
    free(raw);

    FILE *fp = fopen(path, "wb");
    if (!fp) { free(zbuf); return false; }

    static const uint8_t k_sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    uint8_t ihdr[13];
    mp_put_be32(ihdr + 0u, w);
    mp_put_be32(ihdr + 4u, h);
    ihdr[8] = 8u; ihdr[9] = 6u; ihdr[10] = 0u; ihdr[11] = 0u; ihdr[12] = 0u;

    bool ok = (fwrite(k_sig, 1u, 8u, fp) == 8u) &&
              mp_write_chunk(fp, "IHDR", ihdr, 13u) &&
              mp_write_chunk(fp, "IDAT", zbuf, (uint32_t)zp) &&
              mp_write_chunk(fp, "IEND", NULL, 0u);
    fclose(fp);
    free(zbuf);
    return ok;
}
