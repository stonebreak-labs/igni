/*
 * tools/ig_deflate.c — Shared Pure ISO C11 RFC 1951 Raw DEFLATE Encoder
 *
 * Self-contained LZ77 (32 KB window, hash chains, lazy matching) + length-limited
 * canonical Dynamic Huffman encoder producing RFC 1951 streams verified by
 * `ig_minipng_inflate_raw()` and `ig_sh_inflate_raw()`. Zero external deps.
 */
#include "ig_deflate.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint8_t *buf;
    size_t   len;
    size_t   cap;
    uint32_t bitbuf;
    int      bitcnt;
    bool     oom;
} ig_bitw_t;

static void bw_init(ig_bitw_t *w, size_t cap) {
    if (cap < 256u) cap = 256u;
    w->buf    = (uint8_t *)malloc(cap);
    w->len    = 0u;
    w->cap    = w->buf ? cap : 0u;
    w->bitbuf = 0u;
    w->bitcnt = 0;
    w->oom    = (w->buf == NULL);
}

static void bw_put(ig_bitw_t *w, uint32_t bits, int nbits) {
    if (w->oom) return;
    w->bitbuf |= (bits & ((1u << nbits) - 1u)) << w->bitcnt;
    w->bitcnt += nbits;
    while (w->bitcnt >= 8) {
        if (w->len >= w->cap) {
            size_t ncap = w->cap * 2u;
            uint8_t *nb = (uint8_t *)realloc(w->buf, ncap);
            if (!nb) { w->oom = true; return; }
            w->buf = nb;
            w->cap = ncap;
        }
        w->buf[w->len++] = (uint8_t)(w->bitbuf & 0xFFu);
        w->bitbuf >>= 8;
        w->bitcnt -= 8;
    }
}

static void bw_flush(ig_bitw_t *w) {
    if (w->oom) return;
    if (w->bitcnt > 0) {
        if (w->len >= w->cap) {
            size_t ncap = w->cap * 2u;
            uint8_t *nb = (uint8_t *)realloc(w->buf, ncap);
            if (!nb) { w->oom = true; return; }
            w->buf = nb;
            w->cap = ncap;
        }
        w->buf[w->len++] = (uint8_t)(w->bitbuf & 0xFFu);
        w->bitbuf = 0u;
        w->bitcnt = 0;
    }
}

static uint16_t bit_rev(uint16_t v, int nbits) {
    uint16_t r = 0u;
    for (int i = 0; i < nbits; i++) {
        r = (uint16_t)((r << 1) | (v & 1u));
        v >>= 1;
    }
    return r;
}

static void huff_make_lens(const uint32_t *freq, int nsyms, int max_bits, uint8_t *lens_out) {
    memset(lens_out, 0, (size_t)nsyms);
    int active = 0;
    int last_sym = 0;
    for (int i = 0; i < nsyms; i++) {
        if (freq[i] > 0u) { active++; last_sym = i; }
    }
    if (active == 0) {
        lens_out[0] = 1u;
        return;
    }
    if (active == 1) {
        lens_out[last_sym] = 1u;
        return;
    }

    typedef struct {
        uint64_t weight;
        int      left;
        int      right;
        int      parent;
    } hnode_t;
    hnode_t nodes[600];
    int n_nodes = nsyms;
    int pool[300];
    int npool = 0;

    for (int i = 0; i < nsyms; i++) {
        nodes[i].weight = freq[i];
        nodes[i].left   = -1;
        nodes[i].right  = -1;
        nodes[i].parent = -1;
        if (freq[i] > 0u) pool[npool++] = i;
    }

    while (npool > 1) {
        int m1 = 0, m2 = 1;
        if (nodes[pool[m2]].weight < nodes[pool[m1]].weight) { int t = m1; m1 = m2; m2 = t; }
        for (int i = 2; i < npool; i++) {
            if (nodes[pool[i]].weight < nodes[pool[m1]].weight) {
                m2 = m1; m1 = i;
            } else if (nodes[pool[i]].weight < nodes[pool[m2]].weight) {
                m2 = i;
            }
        }
        int a = pool[m1], b = pool[m2];
        int p = n_nodes++;
        nodes[p].weight = nodes[a].weight + nodes[b].weight;
        nodes[p].left   = a;
        nodes[p].right  = b;
        nodes[p].parent = -1;
        nodes[a].parent = p;
        nodes[b].parent = p;
        if (m1 > m2) { int t = m1; m1 = m2; m2 = t; }
        pool[m1] = p;
        pool[m2] = pool[npool - 1];
        npool--;
    }

    int overflow = 0;
    for (int i = 0; i < nsyms; i++) {
        if (freq[i] == 0u) continue;
        int d = 0;
        for (int cur = i; nodes[cur].parent >= 0; cur = nodes[cur].parent) d++;
        if (d > max_bits) { d = max_bits; overflow++; }
        lens_out[i] = (uint8_t)d;
    }

    if (overflow > 0) {
        uint32_t limit = 1u << max_bits;
        uint32_t kraft = 0u;
        for (int i = 0; i < nsyms; i++) {
            if (lens_out[i] > 0u) kraft += 1u << (max_bits - lens_out[i]);
        }
        while (kraft > limit) {
            int best = -1;
            for (int i = 0; i < nsyms; i++) {
                if (lens_out[i] > 0u && lens_out[i] < (uint8_t)max_bits) {
                    if (best < 0 || lens_out[i] > lens_out[best] ||
                        (lens_out[i] == lens_out[best] && freq[i] < freq[best])) {
                        best = i;
                    }
                }
            }
            if (best < 0) break;
            kraft -= 1u << (max_bits - lens_out[best] - 1);
            lens_out[best]++;
        }
        while (kraft < limit) {
            uint32_t slack = limit - kraft;
            int best = -1;
            for (int i = 0; i < nsyms; i++) {
                if (lens_out[i] > 1u) {
                    uint32_t cost = 1u << (max_bits - lens_out[i]);
                    if (cost <= slack) {
                        if (best < 0 || freq[i] > freq[best]) best = i;
                    }
                }
            }
            if (best < 0) break;
            kraft += 1u << (max_bits - lens_out[best]);
            lens_out[best]--;
        }
    }
}

static void huff_make_codes(const uint8_t *lens, int nsyms, uint16_t *codes_out) {
    int bl_count[16];
    uint16_t next_code[16];
    memset(bl_count, 0, sizeof(bl_count));
    memset(next_code, 0, sizeof(next_code));
    memset(codes_out, 0, (size_t)nsyms * sizeof(uint16_t));
    for (int i = 0; i < nsyms; i++) {
        if (lens[i] > 0u) bl_count[lens[i]]++;
    }
    uint16_t code = 0u;
    for (int bits = 1; bits <= 15; bits++) {
        code = (uint16_t)((code + bl_count[bits - 1]) << 1);
        next_code[bits] = code;
    }
    for (int i = 0; i < nsyms; i++) {
        int len = lens[i];
        if (len > 0) codes_out[i] = bit_rev(next_code[len]++, len);
    }
}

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

static int encode_len_sym(uint32_t mlen, uint32_t *extra_bits, uint32_t *extra_val) {
    for (int i = 28; i >= 0; i--) {
        if (mlen >= k_len_base[i]) {
            *extra_bits = k_len_extra[i];
            *extra_val  = mlen - k_len_base[i];
            return 257 + i;
        }
    }
    *extra_bits = 0u; *extra_val = 0u;
    return 257;
}

static int encode_dist_sym(uint32_t dist, uint32_t *extra_bits, uint32_t *extra_val) {
    for (int i = 29; i >= 0; i--) {
        if (dist >= k_dist_base[i]) {
            *extra_bits = k_dist_extra[i];
            *extra_val  = dist - k_dist_base[i];
            return i;
        }
    }
    *extra_bits = 0u; *extra_val = 0u;
    return 0;
}

typedef struct {
    uint16_t lit_or_len;
    uint16_t dist;
} ig_lz_tok_t;

#define IG_LZ_HASH_BITS 15
#define IG_LZ_HASH_SIZE (1u << IG_LZ_HASH_BITS)
#define IG_LZ_WIN_SIZE  32768u
#define IG_LZ_WIN_MASK  (IG_LZ_WIN_SIZE - 1u)

static uint32_t lz_hash3(const uint8_t *p) {
    uint32_t v = ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | (uint32_t)p[2];
    return ((v * 2654435761u) >> (32 - IG_LZ_HASH_BITS)) & (IG_LZ_HASH_SIZE - 1u);
}

static void lz_find_best(const uint8_t *src, size_t len, size_t pos,
                         const int32_t *head, const int32_t *prev,
                         uint32_t *best_len, uint32_t *best_dist) {
    *best_len  = 0u;
    *best_dist = 0u;
    if (pos + 3u > len) return;
    uint32_t max_len = (uint32_t)((len - pos < 258u) ? (len - pos) : 258u);
    int32_t cur = head[lz_hash3(src + pos)];
    int chain = 0;
    while (cur >= 0 && chain++ < 512) {
        size_t cpos = (size_t)cur;
        if (pos <= cpos || pos - cpos > IG_LZ_WIN_SIZE) break;
        if (src[cpos] == src[pos] && src[cpos + 1u] == src[pos + 1u] && src[cpos + 2u] == src[pos + 2u]) {
            if (*best_len < 3u || src[cpos + *best_len] == src[pos + *best_len]) {
                uint32_t ml = 3u;
                while (ml < max_len && src[cpos + ml] == src[pos + ml]) ml++;
                if (ml > *best_len) {
                    *best_len  = ml;
                    *best_dist = (uint32_t)(pos - cpos);
                    if (ml == max_len) break;
                }
            }
        }
        cur = prev[cpos & IG_LZ_WIN_MASK];
    }
}

static void deflate_emit_block(ig_bitw_t *bw, const uint8_t *src, size_t blk_start,
                               size_t blk_end, size_t total_len, bool is_final,
                               int32_t *head, int32_t *prev) {
    size_t blk_len = blk_end - blk_start;
    ig_lz_tok_t *toks = (ig_lz_tok_t *)malloc((blk_len + 16u) * sizeof(ig_lz_tok_t));
    if (!toks) { bw->oom = true; return; }
    size_t ntok = 0u;

    uint32_t lit_freq[286];
    uint32_t dist_freq[30];
    memset(lit_freq,  0, sizeof(lit_freq));
    memset(dist_freq, 0, sizeof(dist_freq));
    lit_freq[256] = 1u;

    size_t pos = blk_start;
    while (pos < blk_end) {
        uint32_t mlen = 0u, mdist = 0u;
        lz_find_best(src, blk_end, pos, head, prev, &mlen, &mdist);

        if (pos + 3u <= total_len) {
            uint32_t h = lz_hash3(src + pos);
            prev[pos & IG_LZ_WIN_MASK] = head[h];
            head[h] = (int32_t)pos;
        }

        if (mlen >= 3u && mlen < 128u && pos + 4u <= blk_end) {
            uint32_t nlen = 0u, ndist = 0u;
            lz_find_best(src, blk_end, pos + 1u, head, prev, &nlen, &ndist);
            if (nlen > mlen + 1u) {
                toks[ntok].lit_or_len = src[pos];
                toks[ntok].dist       = 0u;
                ntok++;
                lit_freq[src[pos]]++;
                pos++;
                continue;
            }
        }

        if (mlen >= 3u) {
            uint32_t eb = 0u, ev = 0u;
            int lsym = encode_len_sym(mlen, &eb, &ev);
            int dsym = encode_dist_sym(mdist, &eb, &ev);
            lit_freq[lsym]++;
            dist_freq[dsym]++;
            toks[ntok].lit_or_len = (uint16_t)(mlen + 254u);
            toks[ntok].dist       = (uint16_t)mdist;
            ntok++;
            for (uint32_t k = 1u; k < mlen; k++) {
                size_t np = pos + k;
                if (np + 3u <= total_len) {
                    uint32_t h = lz_hash3(src + np);
                    prev[np & IG_LZ_WIN_MASK] = head[h];
                    head[h] = (int32_t)np;
                }
            }
            pos += mlen;
        } else {
            toks[ntok].lit_or_len = src[pos];
            toks[ntok].dist       = 0u;
            ntok++;
            lit_freq[src[pos]]++;
            pos++;
        }
    }

    bool any_dist = false;
    for (int i = 0; i < 30; i++) if (dist_freq[i] > 0u) any_dist = true;
    if (!any_dist) dist_freq[0] = 1u;

    uint8_t lit_lens[286], dist_lens[30];
    uint16_t lit_codes[286], dist_codes[30];
    huff_make_lens(lit_freq, 286, 15, lit_lens);
    huff_make_lens(dist_freq, 30, 15, dist_lens);
    huff_make_codes(lit_lens, 286, lit_codes);
    huff_make_codes(dist_lens, 30, dist_codes);

    int nlit = 286;
    while (nlit > 257 && lit_lens[nlit - 1] == 0u) nlit--;
    int ndist = 30;
    while (ndist > 1 && dist_lens[ndist - 1] == 0u) ndist--;

    uint8_t all_lens[320];
    memcpy(all_lens, lit_lens, (size_t)nlit);
    memcpy(all_lens + nlit, dist_lens, (size_t)ndist);
    int total_lens = nlit + ndist;

    uint8_t rle_sym[320];
    uint8_t rle_ex[320];
    int nrle = 0;
    uint32_t cl_freq[19];
    memset(cl_freq, 0, sizeof(cl_freq));

    for (int i = 0; i < total_lens; ) {
        uint8_t v = all_lens[i];
        int run = 1;
        while (i + run < total_lens && all_lens[i + run] == v) run++;
        if (v == 0u) {
            while (run >= 11) {
                int take = (run > 138) ? 138 : run;
                rle_sym[nrle] = 18u;
                rle_ex[nrle]  = (uint8_t)(take - 11);
                nrle++;
                cl_freq[18]++;
                run -= take;
                i   += take;
            }
            if (run >= 3) {
                rle_sym[nrle] = 17u;
                rle_ex[nrle]  = (uint8_t)(run - 3);
                nrle++;
                cl_freq[17]++;
                i += run;
            } else {
                while (run-- > 0) {
                    rle_sym[nrle] = 0u;
                    rle_ex[nrle]  = 0u;
                    nrle++;
                    cl_freq[0]++;
                    i++;
                }
            }
        } else {
            rle_sym[nrle] = v;
            rle_ex[nrle]  = 0u;
            nrle++;
            cl_freq[v]++;
            i++;
            run--;
            while (run >= 3) {
                int take = (run > 6) ? 6 : run;
                rle_sym[nrle] = 16u;
                rle_ex[nrle]  = (uint8_t)(take - 3);
                nrle++;
                cl_freq[16]++;
                run -= take;
                i   += take;
            }
            while (run-- > 0) {
                rle_sym[nrle] = v;
                rle_ex[nrle]  = 0u;
                nrle++;
                cl_freq[v]++;
                i++;
            }
        }
    }

    uint8_t cl_lens[19];
    uint16_t cl_codes[19];
    huff_make_lens(cl_freq, 19, 7, cl_lens);
    huff_make_codes(cl_lens, 19, cl_codes);

    int ncl = 19;
    while (ncl > 4 && cl_lens[k_cl_order[ncl - 1]] == 0u) ncl--;

    bw_put(bw, is_final ? 1u : 0u, 1);
    bw_put(bw, 2u, 2);
    bw_put(bw, (uint32_t)(nlit - 257), 5);
    bw_put(bw, (uint32_t)(ndist - 1),  5);
    bw_put(bw, (uint32_t)(ncl - 4),    4);
    for (int i = 0; i < ncl; i++) bw_put(bw, cl_lens[k_cl_order[i]], 3);
    for (int i = 0; i < nrle; i++) {
        uint8_t s = rle_sym[i];
        bw_put(bw, cl_codes[s], cl_lens[s]);
        if (s == 16u)      bw_put(bw, rle_ex[i], 2);
        else if (s == 17u) bw_put(bw, rle_ex[i], 3);
        else if (s == 18u) bw_put(bw, rle_ex[i], 7);
    }
    for (size_t i = 0u; i < ntok; i++) {
        if (toks[i].dist == 0u) {
            uint16_t lit = toks[i].lit_or_len;
            bw_put(bw, lit_codes[lit], lit_lens[lit]);
        } else {
            uint32_t mlen  = (uint32_t)toks[i].lit_or_len - 254u;
            uint32_t mdist = (uint32_t)toks[i].dist;
            uint32_t leb = 0u, lev = 0u, deb = 0u, dev = 0u;
            int lsym = encode_len_sym(mlen, &leb, &lev);
            int dsym = encode_dist_sym(mdist, &deb, &dev);
            bw_put(bw, lit_codes[lsym], lit_lens[lsym]);
            if (leb > 0u) bw_put(bw, lev, (int)leb);
            bw_put(bw, dist_codes[dsym], dist_lens[dsym]);
            if (deb > 0u) bw_put(bw, dev, (int)deb);
        }
    }
    bw_put(bw, lit_codes[256], lit_lens[256]);
    free(toks);
}

uint8_t *ig_deflate_raw_split(const uint8_t *src, size_t src_len,
                              size_t split_off, size_t *out_len) {
    if (out_len) *out_len = 0u;
    if (!src && src_len > 0u) return NULL;
    int32_t *head = (int32_t *)malloc(IG_LZ_HASH_SIZE * sizeof(int32_t));
    int32_t *prev = (int32_t *)malloc(IG_LZ_WIN_SIZE * sizeof(int32_t));
    if (!head || !prev) { free(head); free(prev); return NULL; }
    for (size_t i = 0u; i < IG_LZ_HASH_SIZE; i++) head[i] = -1;
    for (size_t i = 0u; i < IG_LZ_WIN_SIZE; i++)  prev[i] = -1;

    ig_bitw_t bw;
    bw_init(&bw, src_len / 2u + 1024u);
    if (!bw.oom) {
        if (split_off > 0u && split_off < src_len) {
            deflate_emit_block(&bw, src, 0u, split_off, src_len, false, head, prev);
            deflate_emit_block(&bw, src, split_off, src_len, src_len, true, head, prev);
        } else {
            deflate_emit_block(&bw, src, 0u, src_len, src_len, true, head, prev);
        }
        bw_flush(&bw);
    }
    free(head);
    free(prev);

    if (bw.oom) { free(bw.buf); return NULL; }
    if (out_len) *out_len = bw.len;
    return bw.buf;
}

uint8_t *ig_deflate_raw(const uint8_t *src, size_t src_len, size_t *out_len) {
    return ig_deflate_raw_split(src, src_len, 0u, out_len);
}
