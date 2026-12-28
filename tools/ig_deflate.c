/*
 * tools/ig_deflate.c — Shared Pure ISO C11 RFC 1951 Raw DEFLATE Encoder
 *
 * Self-contained LZ77 (32 KB sliding window, Pareto-frontier hash chains,
 * 3-pass Zopfli-style backward Dynamic Programming optimal parsing, and
 * adaptive multi-block Dynamic Huffman splitting) producing 100% standard
 * RFC 1951 streams verified by `ig_minipng_inflate_raw()` and `ig_sh_inflate_raw()`.
 * Zero external deps, zero runtime decompressor changes.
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

#ifndef IGNI_COMPACT_DEFLATE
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
#endif /* !IGNI_COMPACT_DEFLATE */

static const uint16_t df_len_base[29] = {
    3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,
    35,43,51,59,67,83,99,115,131,163,195,227,258
};
static const uint8_t df_len_extra[29] = {
    0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0
};
static const uint16_t df_dist_base[30] = {
    1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,
    257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
};
static const uint8_t df_dist_extra[30] = {
    0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13
};
#ifndef IGNI_COMPACT_DEFLATE
static const uint8_t df_cl_order[19] = {
    16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15
};
#endif

static uint8_t s_len_to_idx[259];
static bool    s_lut_ready = false;

static void ensure_deflate_luts(void) {
    if (s_lut_ready) return;
    for (uint32_t m = 3u; m <= 258u; m++) {
        for (int i = 28; i >= 0; i--) {
            if (m >= df_len_base[i]) { s_len_to_idx[m] = (uint8_t)i; break; }
        }
    }
    s_lut_ready = true;
}

static int encode_len_sym(uint32_t mlen, uint32_t *extra_bits, uint32_t *extra_val) {
    int i = (mlen >= 3u && mlen <= 258u) ? (int)s_len_to_idx[mlen] : 0;
    *extra_bits = df_len_extra[i];
    *extra_val  = mlen - df_len_base[i];
    return 257 + i;
}

static int dist_to_sym(uint32_t dist) {
    int lo = 0, hi = 29;
    while (lo < hi) {
        int mid = (lo + hi + 1) >> 1;
        if (dist >= df_dist_base[mid]) lo = mid;
        else hi = mid - 1;
    }
    return lo;
}

static int encode_dist_sym(uint32_t dist, uint32_t *extra_bits, uint32_t *extra_val) {
    int i = dist_to_sym(dist);
    *extra_bits = df_dist_extra[i];
    *extra_val  = dist - df_dist_base[i];
    return i;
}

#define IG_LZ_HASH_BITS  16
#define IG_LZ_HASH_SIZE  (1u << IG_LZ_HASH_BITS)
#define IG_LZ_WIN_SIZE   32768u
#define IG_LZ_WIN_MASK   (IG_LZ_WIN_SIZE - 1u)
#define IG_LZ_MAX_CANDS  24u
#define IG_DP_DEF_BLK    16384u

typedef struct {
    uint16_t lo_len;
    uint16_t hi_len;
    uint16_t dist;
    uint8_t  dsym;
} ig_lz_span_t;

static uint32_t lz_hash3(const uint8_t *p) {
    uint32_t v = ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | (uint32_t)p[2];
    return ((v * 2654435761u) >> (32 - IG_LZ_HASH_BITS)) & (IG_LZ_HASH_SIZE - 1u);
}

#ifndef IGNI_COMPACT_DEFLATE
static void deflate_emit_huff_tokens(ig_bitw_t *bw, const uint8_t *src, size_t blk_start,
                                     size_t blk_len, const uint16_t *dp_len, const uint16_t *dp_dist,
                                     const uint8_t lit_lens[286], const uint8_t dist_lens[30],
                                     bool is_final) {
    uint16_t lit_codes[286], dist_codes[30];
    huff_make_codes(lit_lens,  286, lit_codes);
    huff_make_codes(dist_lens,  30, dist_codes);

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
    while (ncl > 4 && cl_lens[df_cl_order[ncl - 1]] == 0u) ncl--;

    bw_put(bw, is_final ? 1u : 0u, 1);
    bw_put(bw, 2u, 2);
    bw_put(bw, (uint32_t)(nlit - 257), 5);
    bw_put(bw, (uint32_t)(ndist - 1),  5);
    bw_put(bw, (uint32_t)(ncl - 4),    4);
    for (int i = 0; i < ncl; i++) bw_put(bw, cl_lens[df_cl_order[i]], 3);
    for (int i = 0; i < nrle; i++) {
        uint8_t s = rle_sym[i];
        bw_put(bw, cl_codes[s], cl_lens[s]);
        if (s == 16u)      bw_put(bw, rle_ex[i], 2);
        else if (s == 17u) bw_put(bw, rle_ex[i], 3);
        else if (s == 18u) bw_put(bw, rle_ex[i], 7);
    }
    for (size_t i = 0u; i < blk_len; ) {
        uint16_t ml = dp_len[i];
        if (ml == 1u) {
            uint8_t lit = src[blk_start + i];
            bw_put(bw, lit_codes[lit], lit_lens[lit]);
            i++;
        } else {
            uint32_t leb = 0u, lev = 0u, deb = 0u, dev = 0u;
            int lsym = encode_len_sym(ml, &leb, &lev);
            int dsym = encode_dist_sym(dp_dist[i], &deb, &dev);
            bw_put(bw, lit_codes[lsym], lit_lens[lsym]);
            if (leb > 0u) bw_put(bw, lev, (int)leb);
            bw_put(bw, dist_codes[dsym], dist_lens[dsym]);
            if (deb > 0u) bw_put(bw, dev, (int)deb);
            i += ml;
        }
    }
    bw_put(bw, lit_codes[256], lit_lens[256]);
}
#endif /* !IGNI_COMPACT_DEFLATE */

#ifdef IGNI_COMPACT_DEFLATE

static void bw_put_fixed_lit(ig_bitw_t *bw, int sym) {
    if (sym <= 143)      bw_put(bw, bit_rev((uint16_t)(0x30 + sym), 8), 8);
    else if (sym <= 255) bw_put(bw, bit_rev((uint16_t)(0x190 + (sym - 144)), 9), 9);
    else if (sym <= 279) bw_put(bw, bit_rev((uint16_t)(sym - 256), 7), 7);
    else                 bw_put(bw, bit_rev((uint16_t)(0xC0 + (sym - 280)), 8), 8);
}

static void deflate_emit_block_fast(ig_bitw_t *bw, const uint8_t *src, size_t blk_start,
                                    size_t blk_end, size_t total_len, bool is_final,
                                    int32_t *head, int32_t *prev) {
    ensure_deflate_luts();
    size_t blk_len = blk_end - blk_start;
    bw_put(bw, is_final ? 1u : 0u, 1);
    bw_put(bw, 1u, 2); /* RFC 1951 Fixed Huffman (BTYPE = 01) */
    for (size_t i = 0u; i < blk_len; ) {
        size_t pos = blk_start + i;
        uint32_t best_l = 1u, best_d = 0u;
        if (pos + 3u <= blk_end) {
            uint32_t max_l = (uint32_t)((blk_end - pos < 258u) ? (blk_end - pos) : 258u);
            int32_t cur = head[lz_hash3(src + pos)];
            int chain = 0;
            while (cur >= 0 && chain++ < 128) {
                size_t cpos = (size_t)cur;
                if (pos <= cpos || pos - cpos > IG_LZ_WIN_SIZE) break;
                if (src[cpos + best_l] == src[pos + best_l] &&
                    memcmp(src + cpos, src + pos, 3u) == 0) {
                    uint32_t ml = 3u;
                    while (ml < max_l && src[cpos + ml] == src[pos + ml]) ml++;
                    if (ml > best_l) {
                        best_l = ml;
                        best_d = (uint32_t)(pos - cpos);
                        if (ml == max_l) break;
                    }
                }
                cur = prev[cpos & IG_LZ_WIN_MASK];
            }
        }
        if (best_l == 1u) {
            bw_put_fixed_lit(bw, (int)src[pos]);
        } else {
            uint32_t leb = 0u, lev = 0u, deb = 0u, dev = 0u;
            int lsym = encode_len_sym(best_l, &leb, &lev);
            int dsym = encode_dist_sym(best_d, &deb, &dev);
            bw_put_fixed_lit(bw, lsym);
            if (leb > 0u) bw_put(bw, lev, (int)leb);
            bw_put(bw, bit_rev((uint16_t)dsym, 5), 5);
            if (deb > 0u) bw_put(bw, dev, (int)deb);
        }
        for (uint32_t k = 0u; k < best_l; k++) {
            size_t p = pos + k;
            if (p + 3u <= total_len) {
                uint32_t h = lz_hash3(src + p);
                prev[p & IG_LZ_WIN_MASK] = head[h];
                head[h] = (int32_t)p;
            }
        }
        i += best_l;
    }
    bw_put_fixed_lit(bw, 256);
}

uint8_t *ig_deflate_raw_split(const uint8_t *src, size_t src_len,
                              size_t split_off, size_t *out_len) {
    if (out_len) *out_len = 0u;
    if (!src && src_len > 0u) return NULL;
    int32_t *head = (int32_t *)malloc(IG_LZ_HASH_SIZE * sizeof(int32_t));
    int32_t *prev = (int32_t *)malloc(IG_LZ_WIN_SIZE * sizeof(int32_t));
    if (!head || !prev) { free(head); free(prev); return NULL; }
    memset(head, 0xFF, IG_LZ_HASH_SIZE * sizeof(int32_t));
    memset(prev, 0xFF, IG_LZ_WIN_SIZE * sizeof(int32_t));
    ig_bitw_t bw;
    bw_init(&bw, src_len / 2u + 512u);
    if (!bw.oom) {
        if (split_off > 0u && split_off < src_len) {
            deflate_emit_block_fast(&bw, src, 0u, split_off, src_len, false, head, prev);
            deflate_emit_block_fast(&bw, src, split_off, src_len, src_len, true, head, prev);
        } else {
            deflate_emit_block_fast(&bw, src, 0u, src_len, src_len, true, head, prev);
        }
        bw_flush(&bw);
    }
    free(head);
    free(prev);
    if (bw.oom) { free(bw.buf); return NULL; }
    if (out_len) *out_len = bw.len;
    return bw.buf;
}

#else /* !IGNI_COMPACT_DEFLATE */

/* Collects the Pareto-optimal `(lo_len..hi_len, min_dist)` frontier at `pos` */
static uint32_t lz_collect_pareto(const uint8_t *src, size_t limit, size_t pos,
                                  const int32_t *head, const int32_t *prev,
                                  ig_lz_span_t out[IG_LZ_MAX_CANDS]) {
    if (pos + 3u > limit) return 0u;
    uint32_t max_len = (uint32_t)((limit - pos < 258u) ? (limit - pos) : 258u);
    int32_t cur = head[lz_hash3(src + pos)];
    uint32_t best_len = 2u;
    uint32_t n_out = 0u;
    int chain = 0;
    const uint8_t p0 = src[pos], p1 = src[pos + 1u], p2 = src[pos + 2u];

    while (cur >= 0 && chain++ < 2048) {
        size_t cpos = (size_t)cur;
        if (pos <= cpos || pos - cpos > IG_LZ_WIN_SIZE) break;
        if (src[cpos + best_len] == src[pos + best_len] &&
            src[cpos] == p0 && src[cpos + 1u] == p1 && src[cpos + 2u] == p2) {
            uint32_t ml = 3u;
            while (ml < max_len && src[cpos + ml] == src[pos + ml]) ml++;
            if (ml > best_len) {
                uint32_t d = (uint32_t)(pos - cpos);
                if (n_out < IG_LZ_MAX_CANDS) {
                    out[n_out].lo_len = (uint16_t)(best_len + 1u);
                    out[n_out].hi_len = (uint16_t)ml;
                    out[n_out].dist   = (uint16_t)d;
                    out[n_out].dsym   = (uint8_t)dist_to_sym(d);
                    n_out++;
                } else {
                    out[n_out - 1u].hi_len = (uint16_t)ml;
                    out[n_out - 1u].dist   = (uint16_t)d;
                    out[n_out - 1u].dsym   = (uint8_t)dist_to_sym(d);
                }
                best_len = ml;
                if (ml == max_len) break;
            }
        }
        cur = prev[cpos & IG_LZ_WIN_MASK];
    }
    return n_out;
}

static void deflate_emit_block_dp(ig_bitw_t *bw, const uint8_t *src, size_t blk_start,
                                  size_t blk_end, size_t total_len, bool is_final,
                                  int32_t *head, int32_t *prev) {
    ensure_deflate_luts();
    size_t blk_len = blk_end - blk_start;
    if (blk_len == 0u) {
        bw_put(bw, is_final ? 1u : 0u, 1);
        bw_put(bw, 1u, 2);
        bw_put(bw, 0u, 7);
        return;
    }

    uint32_t     *span_offs = (uint32_t *)malloc((blk_len + 1u) * sizeof(uint32_t));
    ig_lz_span_t *spans     = (ig_lz_span_t *)malloc(blk_len * 6u * sizeof(ig_lz_span_t));
    uint32_t     *dp_cost   = (uint32_t *)malloc((blk_len + 1u) * sizeof(uint32_t));
    uint16_t     *dp_len    = (uint16_t *)malloc(blk_len * sizeof(uint16_t));
    uint16_t     *dp_dist   = (uint16_t *)malloc(blk_len * sizeof(uint16_t));
    size_t        span_cap  = blk_len * 6u;
    size_t        span_cnt  = 0u;

    if (!span_offs || !spans || !dp_cost || !dp_len || !dp_dist) {
        free(span_offs); free(spans); free(dp_cost); free(dp_len); free(dp_dist);
        bw->oom = true;
        return;
    }

    /* 1. Build Pareto match frontier for every byte in the block while advancing sliding window */
    for (size_t i = 0u; i < blk_len; i++) {
        size_t pos = blk_start + i;
        ig_lz_span_t tmp[IG_LZ_MAX_CANDS];
        uint32_t nc = lz_collect_pareto(src, blk_end, pos, head, prev, tmp);
        if (pos + 3u <= total_len) {
            uint32_t h = lz_hash3(src + pos);
            prev[pos & IG_LZ_WIN_MASK] = head[h];
            head[h] = (int32_t)pos;
        }
        if (span_cnt + nc > span_cap) {
            size_t ncap = (span_cap * 2u) + nc + 64u;
            ig_lz_span_t *ns = (ig_lz_span_t *)realloc(spans, ncap * sizeof(ig_lz_span_t));
            if (!ns) {
                free(span_offs); free(spans); free(dp_cost); free(dp_len); free(dp_dist);
                bw->oom = true;
                return;
            }
            spans    = ns;
            span_cap = ncap;
        }
        span_offs[i] = (uint32_t)span_cnt;
        if (nc > 0u) {
            memcpy(spans + span_cnt, tmp, nc * sizeof(ig_lz_span_t));
            span_cnt += nc;
        }
    }
    span_offs[blk_len] = (uint32_t)span_cnt;

    /* 2. 3-pass Zopfli-style iterative backward DP + Dynamic Huffman tree refinement */
    uint8_t  lit_lens[286], dist_lens[30];
    uint32_t lit_qcost[286], dist_qcost[30];
    uint32_t len_qcost[259];
    uint32_t lit_freq[286], dist_freq[30];

    for (int i = 0; i < 256; i++) lit_qcost[i] = 8u * 4u;
    lit_qcost[256] = 10u * 4u;
    for (int i = 0; i < 29; i++)  lit_qcost[257 + i] = (uint32_t)(7u + df_len_extra[i]) * 4u;
    for (int i = 0; i < 30; i++)  dist_qcost[i] = (uint32_t)(5u + df_dist_extra[i]) * 4u;

    for (int pass = 0; pass < 5; pass++) {
        for (uint32_t m = 3u; m <= 258u; m++) {
            uint8_t li = s_len_to_idx[m];
            len_qcost[m] = lit_qcost[257u + li];
        }

        dp_cost[blk_len] = 0u;
        for (size_t rem = blk_len; rem > 0u; rem--) {
            size_t i = rem - 1u;
            uint32_t best = lit_qcost[src[blk_start + i]] + dp_cost[i + 1u];
            uint16_t blen = 1u;
            uint16_t bdst = 0u;

            uint32_t s0 = span_offs[i], s1 = span_offs[i + 1u];
            for (uint32_t si = s0; si < s1; si++) {
                const ig_lz_span_t *sp = &spans[si];
                uint32_t dc  = dist_qcost[sp->dsym];
                uint32_t lo  = sp->lo_len;
                uint32_t hi  = sp->hi_len;
                for (uint32_t ml = lo; ml <= hi; ml++) {
                    uint32_t c = len_qcost[ml] + dc + dp_cost[i + ml];
                    if (c < best) {
                        best = c;
                        blen = (uint16_t)ml;
                        bdst = sp->dist;
                    }
                }
            }
            dp_cost[i] = best;
            dp_len[i]  = blen;
            dp_dist[i] = bdst;
        }

        memset(lit_freq,  0, sizeof(lit_freq));
        memset(dist_freq, 0, sizeof(dist_freq));
        lit_freq[256] = 1u;
        for (size_t i = 0u; i < blk_len; ) {
            uint16_t ml = dp_len[i];
            if (ml == 1u) {
                lit_freq[src[blk_start + i]]++;
                i++;
            } else {
                lit_freq[257u + s_len_to_idx[ml]]++;
                dist_freq[dist_to_sym(dp_dist[i])]++;
                i += ml;
            }
        }
        bool any_dist = false;
        for (int i = 0; i < 30; i++) if (dist_freq[i] > 0u) any_dist = true;
        if (!any_dist) dist_freq[0] = 1u;

        huff_make_lens(lit_freq,  286, 15, lit_lens);
        huff_make_lens(dist_freq,  30, 15, dist_lens);

        if (pass < 4) {
            for (int i = 0; i < 257; i++) {
                lit_qcost[i] = (uint32_t)(lit_lens[i] ? lit_lens[i] : 15u) * 4u;
            }
            for (int i = 0; i < 29; i++) {
                uint32_t bl = lit_lens[257 + i] ? lit_lens[257 + i] : 14u;
                lit_qcost[257 + i] = (bl + df_len_extra[i]) * 4u;
            }
            for (int i = 0; i < 30; i++) {
                uint32_t bl = dist_lens[i] ? dist_lens[i] : 13u;
                dist_qcost[i] = (bl + df_dist_extra[i]) * 4u;
            }
        }
    }

    free(span_offs);
    free(spans);
    free(dp_cost);

    deflate_emit_huff_tokens(bw, src, blk_start, blk_len, dp_len, dp_dist, lit_lens, dist_lens, is_final);
    free(dp_len);
    free(dp_dist);
}

static void emit_chunked_range(ig_bitw_t *bw, const uint8_t *src, size_t start,
                               size_t end, size_t total_len, bool is_last_range,
                               size_t blk_target, int32_t *head, int32_t *prev) {
    if (blk_target == 0u || (end - start) <= blk_target + 2048u) {
        deflate_emit_block_dp(bw, src, start, end, total_len, is_last_range, head, prev);
        return;
    }
    size_t pos = start;
    while (pos < end) {
        size_t next = pos + blk_target;
        if (next + 2048u >= end) next = end;
        bool fin = is_last_range && (next == end);
        deflate_emit_block_dp(bw, src, pos, next, total_len, fin, head, prev);
        pos = next;
    }
}

static uint8_t *deflate_run_plan(const uint8_t *src, size_t src_len,
                                 size_t split_off, size_t blk_target, size_t *out_len) {
    int32_t *head = (int32_t *)malloc(IG_LZ_HASH_SIZE * sizeof(int32_t));
    int32_t *prev = (int32_t *)malloc(IG_LZ_WIN_SIZE * sizeof(int32_t));
    if (!head || !prev) { free(head); free(prev); return NULL; }
    for (size_t i = 0u; i < IG_LZ_HASH_SIZE; i++) head[i] = -1;
    for (size_t i = 0u; i < IG_LZ_WIN_SIZE; i++)  prev[i] = -1;

    ig_bitw_t bw;
    bw_init(&bw, src_len / 2u + 512u);
    if (!bw.oom) {
        if (split_off > 0u && split_off < src_len) {
            emit_chunked_range(&bw, src, 0u, split_off, src_len, false, blk_target, head, prev);
            emit_chunked_range(&bw, src, split_off, src_len, src_len, true, blk_target, head, prev);
        } else {
            emit_chunked_range(&bw, src, 0u, src_len, src_len, true, blk_target, head, prev);
        }
        bw_flush(&bw);
    }
    free(head);
    free(prev);
    if (bw.oom) { free(bw.buf); return NULL; }
    *out_len = bw.len;
    return bw.buf;
}

uint8_t *ig_deflate_raw_split(const uint8_t *src, size_t src_len,
                              size_t split_off, size_t *out_len) {
    if (out_len) *out_len = 0u;
    if (!src && src_len > 0u) return NULL;

    /* Always evaluate whole-range optimal DP vs 16 KB multi-block optimal DP and keep smaller! */
    size_t   len_single = 0u;
    uint8_t *buf_single = deflate_run_plan(src, src_len, split_off, 0u, &len_single);
    if (!buf_single) return NULL;

    if (src_len > 6144u) {
        static const size_t k_blk_cands[6] = { 8192u, 12288u, 16384u, 24576u, 32768u, 49152u };
        for (int ci = 0; ci < 6; ci++) {
            if (src_len <= k_blk_cands[ci] + 2048u) continue;
            size_t   len_multi = 0u;
            uint8_t *buf_multi = deflate_run_plan(src, src_len, split_off, k_blk_cands[ci], &len_multi);
            if (buf_multi && len_multi < len_single) {
                free(buf_single);
                buf_single = buf_multi;
                len_single = len_multi;
            } else {
                free(buf_multi);
            }
        }
    }
    if (out_len) *out_len = len_single;
    return buf_single;
}

#endif /* IGNI_COMPACT_DEFLATE */

uint8_t *ig_deflate_raw(const uint8_t *src, size_t src_len, size_t *out_len) {
    return ig_deflate_raw_split(src, src_len, 0u, out_len);
}
