#include "ig_internal.h"

#include <string.h>

/* ==================== Pure ISO C11 RFC 1951 Raw DEFLATE Inflater ==================== */

#define IG_SH_INF_FAST_BITS 8
#define IG_SH_INF_FAST_SIZE (1 << IG_SH_INF_FAST_BITS)
#define IG_SH_INF_FAST_MASK (IG_SH_INF_FAST_SIZE - 1u)

typedef struct {
    const uint8_t *data;
    size_t         size;
    size_t         pos;
    uint32_t       bitbuf;
    int            bitcnt;
} ig_sh_bits_t;

typedef struct {
    int      count[16];
    uint16_t syms[288];
    uint16_t fast[IG_SH_INF_FAST_SIZE]; /* (len << 10) | sym for len <= 8 */
} ig_sh_huff_t;

static bool ig_sh_read_bits(ig_sh_bits_t *b, int n, uint32_t *out) {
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

static uint16_t ig_sh_bitrev(uint16_t v, int n) {
    uint16_t r = 0u;
    for (int i = 0; i < n; i++) {
        r = (uint16_t)((r << 1) | (v & 1u));
        v >>= 1;
    }
    return r;
}

static bool ig_sh_huff_build(ig_sh_huff_t *h, const uint8_t *lens, int nsyms) {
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
    h->count[0] = 0;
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
            if (len <= IG_SH_INF_FAST_BITS) {
                uint16_t rev   = ig_sh_bitrev(c, len);
                uint16_t entry = (uint16_t)(((uint32_t)len << 10) | (uint32_t)sym);
                uint32_t step  = 1u << len;
                for (uint32_t idx = rev; idx < IG_SH_INF_FAST_SIZE; idx += step) {
                    h->fast[idx] = entry;
                }
            }
        }
    }
    return true;
}

static bool ig_sh_huff_decode(ig_sh_bits_t *b, const ig_sh_huff_t *h, uint32_t *out_sym) {
    while (b->bitcnt < IG_SH_INF_FAST_BITS && b->pos < b->size) {
        b->bitbuf |= (uint32_t)b->data[b->pos++] << b->bitcnt;
        b->bitcnt += 8;
    }
    uint16_t e = h->fast[b->bitbuf & IG_SH_INF_FAST_MASK];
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

bool ig_inflate_raw(const uint8_t *src, size_t src_len,
                    uint8_t *dst, size_t dst_cap, size_t *out_len) {
    if (!src || src_len == 0u || (!dst && dst_cap > 0u)) return false;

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

    ig_sh_bits_t b = { src, src_len, 0u, 0u, 0 };
    size_t op = 0u;

    for (;;) {
        uint32_t bfinal = 0u, btype = 0u;
        if (!ig_sh_read_bits(&b, 1, &bfinal) || !ig_sh_read_bits(&b, 2, &btype)) return false;

        if (btype == 0u) {
            b.pos   -= (size_t)(b.bitcnt >> 3);
            b.bitbuf = 0u;
            b.bitcnt = 0;
            if (4u > b.size - b.pos) return false;
            uint16_t len  = (uint16_t)((uint16_t)b.data[b.pos] | ((uint16_t)b.data[b.pos + 1u] << 8));
            uint16_t nlen = (uint16_t)((uint16_t)b.data[b.pos + 2u] | ((uint16_t)b.data[b.pos + 3u] << 8));
            b.pos += 4u;
            if ((uint16_t)(len ^ 0xFFFFu) != nlen) return false;
            if ((size_t)len > b.size - b.pos || (size_t)len > dst_cap - op) return false;
            if (len > 0u) memcpy(dst + op, b.data + b.pos, len);
            b.pos += len;
            op    += len;
        } else if (btype == 1u || btype == 2u) {
            ig_sh_huff_t hl, hd;
            uint8_t lens[320];
            if (btype == 1u) {
                int i = 0;
                for (; i < 144; i++) lens[i] = 8u;
                for (; i < 256; i++) lens[i] = 9u;
                for (; i < 280; i++) lens[i] = 7u;
                for (; i < 288; i++) lens[i] = 8u;
                if (!ig_sh_huff_build(&hl, lens, 288)) return false;
                for (i = 0; i < 32; i++) lens[i] = 5u;
                if (!ig_sh_huff_build(&hd, lens, 32)) return false;
            } else {
                uint32_t hlit = 0u, hdist = 0u, hclen = 0u;
                if (!ig_sh_read_bits(&b, 5, &hlit) ||
                    !ig_sh_read_bits(&b, 5, &hdist) ||
                    !ig_sh_read_bits(&b, 4, &hclen)) return false;
                int nlit  = (int)hlit + 257;
                int ndist = (int)hdist + 1;
                int ncl   = (int)hclen + 4;
                if (nlit > 286 || ndist > 30) return false;

                uint8_t clens[19];
                memset(clens, 0, sizeof(clens));
                for (int i = 0; i < ncl; i++) {
                    uint32_t v = 0u;
                    if (!ig_sh_read_bits(&b, 3, &v)) return false;
                    clens[k_cl_order[i]] = (uint8_t)v;
                }
                ig_sh_huff_t hcl;
                if (!ig_sh_huff_build(&hcl, clens, 19)) return false;

                int total = nlit + ndist;
                int idx = 0;
                while (idx < total) {
                    uint32_t sym = 0u;
                    if (!ig_sh_huff_decode(&b, &hcl, &sym)) return false;
                    if (sym < 16u) {
                        lens[idx++] = (uint8_t)sym;
                    } else {
                        uint8_t val = 0u;
                        uint32_t rep = 0u, ex = 0u;
                        if (sym == 16u) {
                            if (idx == 0 || !ig_sh_read_bits(&b, 2, &ex)) return false;
                            val = lens[idx - 1];
                            rep = 3u + ex;
                        } else if (sym == 17u) {
                            if (!ig_sh_read_bits(&b, 3, &ex)) return false;
                            rep = 3u + ex;
                        } else if (sym == 18u) {
                            if (!ig_sh_read_bits(&b, 7, &ex)) return false;
                            rep = 11u + ex;
                        } else {
                            return false;
                        }
                        if ((int)rep > total - idx) return false;
                        while (rep--) lens[idx++] = val;
                    }
                }
                if (!ig_sh_huff_build(&hl, lens, nlit) ||
                    !ig_sh_huff_build(&hd, lens + nlit, ndist)) return false;
            }

            for (;;) {
                uint32_t sym = 0u;
                if (!ig_sh_huff_decode(&b, &hl, &sym)) return false;
                if (sym < 256u) {
                    if (op >= dst_cap) return false;
                    dst[op++] = (uint8_t)sym;
                } else if (sym == 256u) {
                    break;
                } else if (sym <= 285u) {
                    uint32_t li = sym - 257u;
                    uint32_t lex = 0u;
                    if (k_len_extra[li] && !ig_sh_read_bits(&b, k_len_extra[li], &lex)) return false;
                    size_t mlen = (size_t)k_len_base[li] + (size_t)lex;

                    uint32_t dsym = 0u;
                    if (!ig_sh_huff_decode(&b, &hd, &dsym) || dsym >= 30u) return false;
                    uint32_t dex = 0u;
                    if (k_dist_extra[dsym] && !ig_sh_read_bits(&b, k_dist_extra[dsym], &dex)) return false;
                    size_t dist = (size_t)k_dist_base[dsym] + (size_t)dex;

                    if (dist == 0u || dist > op || mlen > dst_cap - op) return false;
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

void ig_shader_enable_wasm_deflate_(void) {
    g_ig_shader_inflate_fn = ig_inflate_raw;
}
