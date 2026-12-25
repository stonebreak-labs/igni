#include "ig_internal.h"

#include <math.h>
#include <string.h>

/* ==================== Context Lifecycle ==================== */

uint32_t g_ig_shader_hooks_registered = 0u;

bool ig_ctx_has_shaders(const ig_ctx_t *ctx) {
    return g_ig_shader_hooks_registered != 0u && ctx != NULL && ctx->shaders.alive_count > 0u;
}

void ig_shader_init_ctx(ig_ctx_t *ctx) {
    if (!ctx) return;
    memset(&ctx->shaders, 0, sizeof(ctx->shaders));
    memset(&ctx->frame_subs, 0, sizeof(ctx->frame_subs));
    ctx->shader_render_scale = 1.0f;
    ctx->drs_enabled         = false;
    ctx->drs_target_ms       = 1000.0f / 60.0f;
    ctx->drs_min_scale       = 0.50f;
    ctx->drs_ema_ms          = 0.0f;
    ctx->drs_slow_streak     = 0u;
    ctx->drs_fast_streak     = 0u;
}

static void ig_shader_rec_free_payload(const ig_alloc_t *a, ig_shader_rec_t *r) {
    if (!r) return;
    ig_mem_free(a, r->name);
    ig_mem_free(a, r->spirv_words);
    ig_mem_free(a, r->wgsl_src);
    ig_mem_free(a, r->glsl_es300_src);
    ig_mem_free(a, r->glsl450_src);
    r->name             = NULL;
    r->spirv_words      = NULL;
    r->spirv_word_count = 0u;
    r->wgsl_src         = NULL;
    r->glsl_es300_src   = NULL;
    r->glsl450_src      = NULL;
    r->spv_z_hash       = 0u;
    r->spv_z_size       = 0u;
    r->wgsl_z_hash      = 0u;
    r->wgsl_z_size      = 0u;
    r->webgl2_z_hash    = 0u;
    r->webgl2_z_size    = 0u;
    memset(&r->desc, 0, sizeof(r->desc));
}

/* ==================== Pure ISO C11 RFC 1951 Raw DEFLATE Inflater ==================== */

#define IG_SH_INF_FAST_BITS 8
#define IG_SH_INF_FAST_SIZE (1 << IG_SH_INF_FAST_BITS)
#define IG_SH_INF_FAST_MASK (IG_SH_INF_FAST_SIZE - 1u)
#define IG_SH_MAX_RAW_BYTES (8u * 1024u * 1024u)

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

static uint64_t ig_sh_fnv1a(const uint8_t *data, size_t len) {
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0u; i < len; i++) {
        h ^= (uint64_t)data[i];
        h *= 1099511628211ULL;
    }
    return h;
}

void ig_shader_shutdown_ctx(ig_ctx_t *ctx) {
    if (!ctx) return;
    const ig_alloc_t *a = &ctx->alloc;
    for (uint32_t i = 0u; i < ctx->shaders.count; i++) {
        ig_shader_rec_free_payload(a, &ctx->shaders.items[i]);
    }
    ig_mem_free(a, ctx->shaders.items);
    ig_mem_free(a, ctx->shaders.free_stack);
    memset(&ctx->shaders, 0, sizeof(ctx->shaders));

    ig_mem_free(a, ctx->frame_subs.items);
    ig_mem_free(a, ctx->frame_subs.free_stack);
    memset(&ctx->frame_subs, 0, sizeof(ctx->frame_subs));
}

/* ==================== Shader Registry ==================== */

static bool ig_shader_resolve(const ig_ctx_t *ctx, ig_shader_t sh, uint32_t *out_idx) {
    if (!ctx || sh.raw == 0u) return false;
    uint32_t idx = ig_handle_idx(sh.raw);
    if (idx >= ctx->shaders.count) return false;
    const ig_shader_rec_t *r = &ctx->shaders.items[idx];
    if (!r->alive || r->generation != ig_handle_gen(sh.raw)) return false;
    if (out_idx) *out_idx = idx;
    return true;
}

static bool ig_shader_store_desc(const ig_alloc_t *a, ig_shader_rec_t *r,
                                  const ig_shader_desc_t *desc) {
    char *nname = desc->name ? ig_strdup_alloc(a, desc->name) : NULL;
    if (desc->name && !nname) return false;

    uint32_t *nspv = NULL;
    uint32_t  nspv_words = 0u;
    uint64_t  spv_zh = 0u;
    uint32_t  spv_zs = 0u;

    if (desc->spirv_words && desc->spirv_word_count > 0u) {
        size_t bytes = (size_t)desc->spirv_word_count * sizeof(uint32_t);
        nspv = (uint32_t *)ig_mem_realloc(a, NULL, bytes);
        if (!nspv) {
            ig_mem_free(a, nname);
            return false;
        }
        memcpy(nspv, desc->spirv_words, bytes);
        nspv_words = desc->spirv_word_count;
    } else if (desc->spv_deflate && desc->spv_deflate_size > 0u &&
               desc->spv_raw_size > 0u && (desc->spv_raw_size & 3u) == 0u &&
               desc->spv_raw_size <= IG_SH_MAX_RAW_BYTES) {
        uint8_t *tmp = (uint8_t *)ig_mem_realloc(a, NULL, (size_t)desc->spv_raw_size);
        if (!tmp) {
            ig_mem_free(a, nname);
            return false;
        }
        size_t inf_len = 0u;
        bool ok = ig_inflate_raw(desc->spv_deflate, desc->spv_deflate_size,
                                 tmp, desc->spv_raw_size, &inf_len) &&
                  inf_len == (size_t)desc->spv_raw_size;
        if (!ok) {
            ig_mem_free(a, tmp);
            ig_mem_free(a, nname);
            return false;
        }
        nspv_words = desc->spv_raw_size / 4u;
        nspv = (uint32_t *)ig_mem_realloc(a, NULL, (size_t)desc->spv_raw_size);
        if (!nspv) {
            ig_mem_free(a, tmp);
            ig_mem_free(a, nname);
            return false;
        }
        for (uint32_t wi = 0u; wi < nspv_words; wi++) {
            const uint8_t *p = tmp + (size_t)wi * 4u;
            nspv[wi] = (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
                       ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
        }
        ig_mem_free(a, tmp);
        spv_zh = ig_sh_fnv1a(desc->spv_deflate, desc->spv_deflate_size);
        spv_zs = desc->spv_deflate_size;
    }

    char    *nwgsl   = NULL;
    uint64_t wgsl_zh = 0u;
    uint32_t wgsl_zs = 0u;
    if (desc->wgsl_src) {
        nwgsl = ig_strdup_alloc(a, desc->wgsl_src);
        if (!nwgsl) {
            ig_mem_free(a, nname);
            ig_mem_free(a, nspv);
            return false;
        }
    } else if (desc->wgsl_deflate && desc->wgsl_deflate_size > 0u &&
               desc->wgsl_raw_size > 0u && desc->wgsl_raw_size <= IG_SH_MAX_RAW_BYTES) {
        nwgsl = (char *)ig_mem_realloc(a, NULL, (size_t)desc->wgsl_raw_size + 1u);
        if (!nwgsl) {
            ig_mem_free(a, nname);
            ig_mem_free(a, nspv);
            return false;
        }
        size_t inf_len = 0u;
        bool ok = ig_inflate_raw(desc->wgsl_deflate, desc->wgsl_deflate_size,
                                 (uint8_t *)nwgsl, desc->wgsl_raw_size, &inf_len) &&
                  inf_len == (size_t)desc->wgsl_raw_size;
        if (!ok) {
            ig_mem_free(a, nwgsl);
            ig_mem_free(a, nname);
            ig_mem_free(a, nspv);
            return false;
        }
        nwgsl[desc->wgsl_raw_size] = '\0';
        wgsl_zh = ig_sh_fnv1a(desc->wgsl_deflate, desc->wgsl_deflate_size);
        wgsl_zs = desc->wgsl_deflate_size;
    }

    char    *nglsl     = NULL;
    uint64_t webgl2_zh = 0u;
    uint32_t webgl2_zs = 0u;
    if (desc->glsl_es300_src) {
        nglsl = ig_strdup_alloc(a, desc->glsl_es300_src);
        if (!nglsl) {
            ig_mem_free(a, nname);
            ig_mem_free(a, nspv);
            ig_mem_free(a, nwgsl);
            return false;
        }
    } else if (desc->webgl2_deflate && desc->webgl2_deflate_size > 0u &&
               desc->webgl2_raw_size > 0u && desc->webgl2_raw_size <= IG_SH_MAX_RAW_BYTES) {
        nglsl = (char *)ig_mem_realloc(a, NULL, (size_t)desc->webgl2_raw_size + 1u);
        if (!nglsl) {
            ig_mem_free(a, nname);
            ig_mem_free(a, nspv);
            ig_mem_free(a, nwgsl);
            return false;
        }
        size_t inf_len = 0u;
        bool ok = ig_inflate_raw(desc->webgl2_deflate, desc->webgl2_deflate_size,
                                 (uint8_t *)nglsl, desc->webgl2_raw_size, &inf_len) &&
                  inf_len == (size_t)desc->webgl2_raw_size;
        if (!ok) {
            ig_mem_free(a, nglsl);
            ig_mem_free(a, nname);
            ig_mem_free(a, nspv);
            ig_mem_free(a, nwgsl);
            return false;
        }
        nglsl[desc->webgl2_raw_size] = '\0';
        webgl2_zh = ig_sh_fnv1a(desc->webgl2_deflate, desc->webgl2_deflate_size);
        webgl2_zs = desc->webgl2_deflate_size;
    }

    char *nglsl450 = NULL;
    if (desc->glsl450_src) {
        nglsl450 = ig_strdup_alloc(a, desc->glsl450_src);
        if (!nglsl450) {
            ig_mem_free(a, nname);
            ig_mem_free(a, nspv);
            ig_mem_free(a, nwgsl);
            ig_mem_free(a, nglsl);
            return false;
        }
    }

    ig_shader_rec_free_payload(a, r);
    r->name                  = nname;
    r->spirv_words           = nspv;
    r->spirv_word_count      = nspv ? nspv_words : 0u;
    r->wgsl_src              = nwgsl;
    r->glsl_es300_src        = nglsl;
    r->glsl450_src           = nglsl450;
    r->spv_z_hash            = spv_zh;
    r->spv_z_size            = spv_zs;
    r->wgsl_z_hash           = wgsl_zh;
    r->wgsl_z_size           = wgsl_zs;
    r->webgl2_z_hash         = webgl2_zh;
    r->webgl2_z_size         = webgl2_zs;
    r->desc.name             = r->name;
    r->desc.spirv_words      = r->spirv_words;
    r->desc.spirv_word_count = r->spirv_word_count;
    r->desc.wgsl_src         = r->wgsl_src;
    r->desc.glsl_es300_src   = r->glsl_es300_src;
    r->desc.glsl450_src      = r->glsl450_src;
    return true;
}

static bool ig_shader_desc_eq(const ig_shader_rec_t *r, const ig_shader_desc_t *desc) {
    if (desc->spirv_words && desc->spirv_word_count > 0u) {
        if (r->spirv_word_count != desc->spirv_word_count) return false;
        if (memcmp(r->spirv_words, desc->spirv_words, (size_t)r->spirv_word_count * sizeof(uint32_t)) != 0) {
            return false;
        }
    } else if (desc->spv_deflate && desc->spv_deflate_size > 0u) {
        if (r->spv_z_size != desc->spv_deflate_size ||
            r->spirv_word_count * 4u != desc->spv_raw_size ||
            r->spv_z_hash != ig_sh_fnv1a(desc->spv_deflate, desc->spv_deflate_size)) {
            return false;
        }
    } else {
        if (r->spirv_word_count != 0u) return false;
    }

    if (desc->wgsl_src) {
        const char *w0 = r->wgsl_src ? r->wgsl_src : "";
        if (strcmp(w0, desc->wgsl_src) != 0) return false;
    } else if (desc->wgsl_deflate && desc->wgsl_deflate_size > 0u) {
        if (r->wgsl_z_size != desc->wgsl_deflate_size ||
            !r->wgsl_src || strlen(r->wgsl_src) != desc->wgsl_raw_size ||
            r->wgsl_z_hash != ig_sh_fnv1a(desc->wgsl_deflate, desc->wgsl_deflate_size)) {
            return false;
        }
    } else {
        if (r->wgsl_src && r->wgsl_src[0] != '\0') return false;
    }

    if (desc->glsl_es300_src) {
        const char *g0 = r->glsl_es300_src ? r->glsl_es300_src : "";
        if (strcmp(g0, desc->glsl_es300_src) != 0) return false;
    } else if (desc->webgl2_deflate && desc->webgl2_deflate_size > 0u) {
        if (r->webgl2_z_size != desc->webgl2_deflate_size ||
            !r->glsl_es300_src || strlen(r->glsl_es300_src) != desc->webgl2_raw_size ||
            r->webgl2_z_hash != ig_sh_fnv1a(desc->webgl2_deflate, desc->webgl2_deflate_size)) {
            return false;
        }
    } else {
        if (r->glsl_es300_src && r->glsl_es300_src[0] != '\0') return false;
    }

    if (desc->glsl450_src) {
        const char *s0 = r->glsl450_src ? r->glsl450_src : "";
        if (strcmp(s0, desc->glsl450_src) != 0) return false;
    } else {
        if (r->glsl450_src && r->glsl450_src[0] != '\0') return false;
    }

    return true;
}

ig_shader_t ig_shader_register(ig_ctx_t *ctx, const ig_shader_desc_t *desc) {
    if (!ctx || !desc) return IG_SHADER_NULL;

    /* Deduplicate by name so hot-reload / route remounts never leak pipelines. */
    if (desc->name && desc->name[0] != '\0') {
        for (uint32_t i = 0u; i < ctx->shaders.count; i++) {
            ig_shader_rec_t *r = &ctx->shaders.items[i];
            if (!r->alive || !r->name) continue;
            if (strcmp(r->name, desc->name) == 0) {
                if (!ig_shader_desc_eq(r, desc)) {
                    if (ig_shader_store_desc(&ctx->alloc, r, desc)) {
                        r->version++;
                    }
                }
                ig_shader_t h = { ig_handle_make(i, r->generation) };
                return h;
            }
        }
    }

    ig_shaders_pool_t *p = &ctx->shaders;
    uint32_t idx = 0u;
    if (p->free_count > 0u) {
        idx = p->free_stack[--p->free_count];
    } else {
        if (p->count >= p->cap) {
            uint32_t ncap = p->cap ? (p->cap * 2u) : 16u;
            if (ncap > IG_HANDLE_MAX_SLOTS) return IG_SHADER_NULL;
            ig_shader_rec_t *ni = (ig_shader_rec_t *)ig_mem_realloc(
                &ctx->alloc, p->items, (size_t)ncap * sizeof(ig_shader_rec_t));
            if (!ni) return IG_SHADER_NULL;
            memset(ni + p->cap, 0, (size_t)(ncap - p->cap) * sizeof(ig_shader_rec_t));
            for (uint32_t k = p->cap; k < ncap; k++) ni[k].generation = 1u;
            p->items = ni;
            p->cap   = ncap;
        }
        idx = p->count++;
    }

    ig_shader_rec_t *r = &p->items[idx];
    uint16_t gen = r->generation ? r->generation : 1u;
    uint32_t ver = r->version + 1u;
    memset(r, 0, sizeof(*r));
    r->generation = gen;
    r->version    = ver ? ver : 1u;
    if (!ig_shader_store_desc(&ctx->alloc, r, desc)) {
        r->alive      = false;
        r->generation = ig_gen_next(r->generation);
        if (p->free_count >= p->free_cap) {
            uint32_t ncap = p->free_cap ? (p->free_cap * 2u) : 16u;
            uint32_t *nf = (uint32_t *)ig_mem_realloc(
                &ctx->alloc, p->free_stack, (size_t)ncap * sizeof(uint32_t));
            if (nf) { p->free_stack = nf; p->free_cap = ncap; }
        }
        if (p->free_count < p->free_cap) p->free_stack[p->free_count++] = idx;
        return IG_SHADER_NULL;
    }
    r->alive      = true;
    r->compile_ok = true;
    p->alive_count++;
    g_ig_shader_hooks_registered = 1u;

    ig_shader_t h = { ig_handle_make(idx, r->generation) };
    return h;
}

void ig_shader_unregister(ig_ctx_t *ctx, ig_shader_t sh) {
    uint32_t idx = 0u;
    if (!ig_shader_resolve(ctx, sh, &idx)) return;
    ig_shaders_pool_t *p = &ctx->shaders;
    ig_shader_rec_t *r = &p->items[idx];
    ig_shader_rec_free_payload(&ctx->alloc, r);
    r->alive      = false;
    r->generation = ig_gen_next(r->generation);
    if (p->alive_count > 0u) p->alive_count--;

    if (p->free_count >= p->free_cap) {
        uint32_t ncap = p->free_cap ? (p->free_cap * 2u) : 16u;
        uint32_t *nf = (uint32_t *)ig_mem_realloc(
            &ctx->alloc, p->free_stack, (size_t)ncap * sizeof(uint32_t));
        if (nf) { p->free_stack = nf; p->free_cap = ncap; }
    }
    if (p->free_count < p->free_cap) p->free_stack[p->free_count++] = idx;
}

bool ig_shader_is_alive(const ig_ctx_t *ctx, ig_shader_t sh) {
    return ig_shader_resolve(ctx, sh, NULL);
}

ig_shader_t ig_shader_find(const ig_ctx_t *ctx, const char *name) {
    if (!ctx || !name || name[0] == '\0') return IG_SHADER_NULL;
    for (uint32_t i = 0u; i < ctx->shaders.count; i++) {
        const ig_shader_rec_t *r = &ctx->shaders.items[i];
        if (r->alive && r->name && strcmp(r->name, name) == 0) {
            ig_shader_t h = { ig_handle_make(i, r->generation) };
            return h;
        }
    }
    return IG_SHADER_NULL;
}

const ig_shader_desc_t *ig_shader_get_desc(const ig_ctx_t *ctx, ig_shader_t sh) {
    uint32_t idx = 0u;
    if (!ig_shader_resolve(ctx, sh, &idx)) return NULL;
    return &ctx->shaders.items[idx].desc;
}

uint32_t ig_shader_get_version(const ig_ctx_t *ctx, ig_shader_t sh) {
    uint32_t idx = 0u;
    if (!ig_shader_resolve(ctx, sh, &idx)) return 0u;
    return ctx->shaders.items[idx].version;
}

uint32_t ig_shader_count(const ig_ctx_t *ctx) {
    if (!ctx) return 0u;
    return ctx->shaders.alive_count;
}

bool ig_shader_get_info(const ig_ctx_t *ctx, uint32_t alive_idx, ig_shader_info_t *out) {
    if (!ctx || !out) return false;
    memset(out, 0, sizeof(*out));
    uint32_t seen = 0u;
    uint32_t slot = IG_INVALID_IDX;
    for (uint32_t i = 0u; i < ctx->shaders.count; i++) {
        if (!ctx->shaders.items[i].alive) continue;
        if (seen == alive_idx) {
            slot = i;
            break;
        }
        seen++;
    }
    if (slot == IG_INVALID_IDX) return false;

    const ig_shader_rec_t *r = &ctx->shaders.items[slot];
    ig_shader_t h = { ig_handle_make(slot, r->generation) };
    out->handle        = h;
    out->id            = h.raw;
    out->version       = r->version;
    out->name          = r->name ? r->name : "";
    out->source_path   = r->source_path;
    out->glsl450_src   = r->glsl450_src;
    out->has_spirv     = (r->spirv_words != NULL && r->spirv_word_count > 0u);
    out->has_wgsl      = (r->wgsl_src != NULL && r->wgsl_src[0] != '\0');
    out->has_webgl2    = (r->glsl_es300_src != NULL && r->glsl_es300_src[0] != '\0');
    out->compile_ok    = r->compile_ok;
    out->last_error    = r->last_error;
    out->primary_node  = IG_NODE_NULL;
    out->drs_scale     = ig_shader_render_scale(ctx);
    out->drs_enabled   = ctx->drs_enabled;
    out->frame_time_us = r->frame_time_us;
    if (out->frame_time_us == 0u && ctx->drs_ema_ms > 0.0f) {
        out->frame_time_us = (uint32_t)(ctx->drs_ema_ms * 1000.0f + 0.5f);
    }

    for (uint32_t ni = 0u; ni < ctx->nodes.count; ni++) {
        if (!ctx->nodes.alive[ni] || ctx->nodes.kind[ni] != (uint8_t)IG_NODE_SHADER) continue;
        const ig_node_content_t *cn = ig_node_content_ro(ctx, ni);
        if (!cn || cn->shader.raw != h.raw) continue;
        out->node_count++;
        if (ig_node_is_null(out->primary_node)) {
            out->primary_node = ig_node_from_idx(ctx, ni);
            if (cn->shader_params && cn->shader_param_count > 0u) {
                uint32_t pc = cn->shader_param_count;
                if (pc > IG_SHADER_MAX_PARAMS) pc = IG_SHADER_MAX_PARAMS;
                out->param_count = pc;
                memcpy(out->params, cn->shader_params, (size_t)pc * sizeof(float));
            }
        }
    }
    return true;
}

void ig_shader_set_source_path(ig_ctx_t *ctx, ig_shader_t sh, const char *path) {
    uint32_t idx = 0u;
    if (!ig_shader_resolve(ctx, sh, &idx)) return;
    ig_shader_rec_t *r = &ctx->shaders.items[idx];
    if (!path || !path[0]) {
        r->source_path[0] = '\0';
        return;
    }
    size_t len = strlen(path);
    if (len >= sizeof(r->source_path)) len = sizeof(r->source_path) - 1u;
    memcpy(r->source_path, path, len);
    r->source_path[len] = '\0';
}

void ig_shader_set_status(ig_ctx_t *ctx, ig_shader_t sh, bool ok, const char *err_msg) {
    uint32_t idx = 0u;
    if (!ig_shader_resolve(ctx, sh, &idx)) return;
    ig_shader_rec_t *r = &ctx->shaders.items[idx];
    r->compile_ok = ok;
    if (ok || !err_msg || !err_msg[0]) {
        r->last_error[0] = '\0';
        return;
    }
    size_t len = strlen(err_msg);
    if (len >= sizeof(r->last_error)) len = sizeof(r->last_error) - 1u;
    memcpy(r->last_error, err_msg, len);
    r->last_error[len] = '\0';
}

void ig_shader_set_frame_time_us(ig_ctx_t *ctx, ig_shader_t sh, uint32_t frame_time_us) {
    uint32_t idx = 0u;
    if (!ig_shader_resolve(ctx, sh, &idx)) return;
    ctx->shaders.items[idx].frame_time_us = frame_time_us;
}

/* ==================== Per-Node Paint-Only Shader Binding ==================== */

void ig_shader_canvas_set_shader(ig_ctx_t *ctx, ig_node_t node, ig_shader_t shader) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    c->shader = shader;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

void ig_shader_canvas_set_image_b(ig_ctx_t *ctx, ig_node_t node, ig_image_t img) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    if (c->image_b_id == img) return;
    c->image_b_id = img;
    /* Paint-only dirty flag: layout_passes_delta == 0! */
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

typedef struct {
    ig_node_t node;
    ig_sig_t  sig;
    bool      is_b;
} ig_shader_img_bind_t;

static void ig_shader_img_bind_eff(ig_ctx_t *ctx, void *ud) {
    ig_shader_img_bind_t *b = (ig_shader_img_bind_t *)ud;
    if (!ctx || !b || !ig_node_is_alive(ctx, b->node)) return;
    ig_image_t img = (ig_image_t)(uint32_t)ig_sig_get_i32(ctx, b->sig);
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, b->node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    if (b->is_b) {
        if (c->image_b_id == img) return;
        c->image_b_id = img;
    } else {
        if (c->image_id == img) return;
        c->image_id = img;
    }
    ig_node_mark_dirty(ctx, b->node, IG_DIRTY_PAINT);
}

void ig_shader_canvas_bind_image(ig_ctx_t *ctx, ig_node_t node, ig_sig_t image_sig) {
    if (!ctx || ig_node_is_null(node) || ig_sig_is_null(image_sig)) return;
    ig_shader_img_bind_t *b = (ig_shader_img_bind_t *)ig_scope_alloc(ctx, sizeof(ig_shader_img_bind_t));
    if (!b) return;
    b->node = node;
    b->sig  = image_sig;
    b->is_b = false;
    (void)ig_effect_create(ctx, ig_shader_img_bind_eff, b);
}

void ig_shader_canvas_bind_image_b(ig_ctx_t *ctx, ig_node_t node, ig_sig_t image_b_sig) {
    if (!ctx || ig_node_is_null(node) || ig_sig_is_null(image_b_sig)) return;
    ig_shader_img_bind_t *b = (ig_shader_img_bind_t *)ig_scope_alloc(ctx, sizeof(ig_shader_img_bind_t));
    if (!b) return;
    b->node = node;
    b->sig  = image_b_sig;
    b->is_b = true;
    (void)ig_effect_create(ctx, ig_shader_img_bind_eff, b);
}

void ig_shader_canvas_set_params(ig_ctx_t *ctx, ig_node_t node,
                                  const float *params, uint32_t float_count) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;

    if (float_count > IG_SHADER_MAX_PARAMS) float_count = IG_SHADER_MAX_PARAMS;
    if (!params || float_count == 0u) {
        if (c->shader_param_count == 0u) return;
        c->shader_param_count = 0u;
        ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
        return;
    }

    if (!c->shader_params) {
        c->shader_params = (float *)ig_mem_calloc(&ctx->alloc, IG_SHADER_MAX_PARAMS, sizeof(float));
        if (!c->shader_params) return;
    }

    bool changed = (c->shader_param_count != float_count) ||
                   (memcmp(c->shader_params, params, (size_t)float_count * sizeof(float)) != 0);
    if (!changed) return;

    memcpy(c->shader_params, params, (size_t)float_count * sizeof(float));
    if (float_count < IG_SHADER_MAX_PARAMS) {
        memset(c->shader_params + float_count, 0,
               (size_t)(IG_SHADER_MAX_PARAMS - float_count) * sizeof(float));
    }
    c->shader_param_count = float_count;
    /* Paint-only dirty flag: layout_passes_delta == 0! */
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

void ig_shader_canvas_set_time(ig_ctx_t *ctx, ig_node_t node, float time_sec, float dt_sec) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    bool changed = (!c->shader_has_time ||
                    c->shader_time_sec != time_sec ||
                    c->shader_dt_sec   != dt_sec);
    c->shader_has_time = true;
    c->shader_time_sec = time_sec;
    c->shader_dt_sec   = dt_sec;
    /* Only dirty visible canvases so hidden responsive duplicates never waste GPU frames. */
    if (changed && ig_node_is_effectively_visible(ctx, node)) {
        ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
    }
}

typedef struct {
    ig_node_t node;
    double    local_time_sec;
} ig_shader_local_clock_t;

static void ig_shader_local_clock_cb(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)now_ms;
    ig_shader_local_clock_t *lc = (ig_shader_local_clock_t *)ud;
    if (!ctx || !lc || !ig_node_is_alive(ctx, lc->node)) return;
    double dt = dt_sec;
    if (dt < 0.0)  dt = 0.0;
    if (dt > 0.05) dt = 0.05;
    lc->local_time_sec += dt;
    ig_shader_canvas_set_time(ctx, lc->node, (float)lc->local_time_sec, (float)dt);
}

void ig_shader_canvas_attach_local_clock(ig_ctx_t *ctx, ig_node_t node, ig_sig_t animate_sig) {
    if (!ctx || ig_node_is_null(node)) return;
    /* Lock per-node time immediately so pausing this canvas freezes u_time_dpi.x
     * independently of any other animated shader canvas on the page. */
    ig_shader_canvas_set_time(ctx, node, 0.0f, 0.0f);
    ig_shader_local_clock_t *lc = (ig_shader_local_clock_t *)ig_scope_calloc(
        ctx, 1u, sizeof(ig_shader_local_clock_t));
    if (!lc) return;
    lc->node           = node;
    lc->local_time_sec = 0.0;
    (void)ig_on_frame(ctx, animate_sig, ig_shader_local_clock_cb, lc);
}

/* ==================== Scope-Owned Display-Rate Frame Subscriptions ==================== */

static bool ig_frame_sub_resolve(const ig_ctx_t *ctx, ig_frame_sub_t sub, uint32_t *out_idx) {
    if (!ctx || sub.raw == 0u) return false;
    uint32_t idx = ig_handle_idx(sub.raw);
    if (idx >= ctx->frame_subs.count) return false;
    const ig_frame_sub_rec_t *r = &ctx->frame_subs.items[idx];
    if (!r->alive || r->generation != ig_handle_gen(sub.raw)) return false;
    if (out_idx) *out_idx = idx;
    return true;
}

static void ig_frame_sub_release_idx(ig_ctx_t *ctx, uint32_t idx) {
    ig_frame_subs_pool_t *p = &ctx->frame_subs;
    ig_frame_sub_rec_t *r = &p->items[idx];
    if (!r->alive) return;

    /* Unlink from owner scope singly-linked list if still attached */
    uint32_t sidx = r->owner_scope;
    if (sidx != IG_INVALID_IDX && sidx < ctx->scopes.count) {
        uint32_t *pp = &ctx->scopes.first_frame_sub[sidx];
        while (*pp != IG_INVALID_IDX) {
            if (*pp == idx) {
                *pp = r->scope_next;
                break;
            }
            pp = &p->items[*pp].scope_next;
        }
    }

    r->alive       = false;
    r->generation  = ig_gen_next(r->generation);
    r->owner_scope = IG_INVALID_IDX;
    r->scope_next  = IG_INVALID_IDX;
    r->active_sig  = IG_SIG_NULL;
    r->cb          = NULL;
    r->ud          = NULL;
    if (p->alive_count > 0u) p->alive_count--;

    if (p->free_count >= p->free_cap) {
        uint32_t ncap = p->free_cap ? (p->free_cap * 2u) : 16u;
        uint32_t *nf = (uint32_t *)ig_mem_realloc(
            &ctx->alloc, p->free_stack, (size_t)ncap * sizeof(uint32_t));
        if (nf) { p->free_stack = nf; p->free_cap = ncap; }
    }
    if (p->free_count < p->free_cap) p->free_stack[p->free_count++] = idx;
}

ig_frame_sub_t ig_on_frame(ig_ctx_t *ctx, ig_sig_t active_sig, ig_frame_cb_t cb, void *ud) {
    if (!ctx || !cb) return IG_FRAME_SUB_NULL;
    uint32_t sidx = IG_INVALID_IDX;
    if (!ig_scope_resolve(ctx, ig_scope_current(ctx), &sidx)) sidx = IG_INVALID_IDX;

    ig_frame_subs_pool_t *p = &ctx->frame_subs;
    uint32_t idx = 0u;
    if (p->free_count > 0u) {
        idx = p->free_stack[--p->free_count];
    } else {
        if (p->count >= p->cap) {
            uint32_t ncap = p->cap ? (p->cap * 2u) : 16u;
            if (ncap > IG_HANDLE_MAX_SLOTS) return IG_FRAME_SUB_NULL;
            ig_frame_sub_rec_t *ni = (ig_frame_sub_rec_t *)ig_mem_realloc(
                &ctx->alloc, p->items, (size_t)ncap * sizeof(ig_frame_sub_rec_t));
            if (!ni) return IG_FRAME_SUB_NULL;
            memset(ni + p->cap, 0, (size_t)(ncap - p->cap) * sizeof(ig_frame_sub_rec_t));
            for (uint32_t k = p->cap; k < ncap; k++) {
                ni[k].generation  = 1u;
                ni[k].owner_scope = IG_INVALID_IDX;
                ni[k].scope_next  = IG_INVALID_IDX;
            }
            p->items = ni;
            p->cap   = ncap;
        }
        idx = p->count++;
    }

    ig_frame_sub_rec_t *r = &p->items[idx];
    uint16_t gen = r->generation ? r->generation : 1u;
    r->alive       = true;
    r->generation  = gen;
    r->owner_scope = sidx;
    r->scope_next  = (sidx != IG_INVALID_IDX) ? ctx->scopes.first_frame_sub[sidx] : IG_INVALID_IDX;
    r->active_sig  = active_sig;
    r->cb          = cb;
    r->ud          = ud;
    if (sidx != IG_INVALID_IDX) ctx->scopes.first_frame_sub[sidx] = idx;
    p->alive_count++;

    ig_frame_sub_t h = { ig_handle_make(idx, gen) };
    return h;
}

void ig_frame_sub_cancel(ig_ctx_t *ctx, ig_frame_sub_t sub) {
    uint32_t idx = 0u;
    if (!ig_frame_sub_resolve(ctx, sub, &idx)) return;
    ig_frame_sub_release_idx(ctx, idx);
}

void ig_shader_cancel_scope_frames(ig_ctx_t *ctx, uint32_t scope_idx) {
    if (!ctx || scope_idx >= ctx->scopes.count) return;
    uint32_t cur = ctx->scopes.first_frame_sub[scope_idx];
    ctx->scopes.first_frame_sub[scope_idx] = IG_INVALID_IDX;
    while (cur != IG_INVALID_IDX) {
        uint32_t next = ctx->frame_subs.items[cur].scope_next;
        ctx->frame_subs.items[cur].owner_scope = IG_INVALID_IDX;
        ctx->frame_subs.items[cur].scope_next  = IG_INVALID_IDX;
        ig_frame_sub_release_idx(ctx, cur);
        cur = next;
    }
}

static bool ig_frame_sub_is_active_ro(const ig_ctx_t *ctx, const ig_frame_sub_rec_t *r) {
    if (!r->alive || !r->cb) return false;
    if (ig_sig_is_null(r->active_sig)) return true;
    uint32_t gidx = 0u;
    if (!ig_sig_resolve(ctx, r->active_sig, &gidx)) return false;
    if (ctx->sigs.is_memo[gidx] && ctx->sigs.state[gidx] != IG_REACT_CLEAN) {
        ig_memo_ensure_fresh((ig_ctx_t *)ctx, gidx);
        if (!ig_sig_resolve(ctx, r->active_sig, &gidx)) return false;
    }
    if (ctx->sigs.kind[gidx] == IG_VAL_BOOL) return ctx->sigs.val_bool[gidx] != 0u;
    if (ctx->sigs.kind[gidx] == IG_VAL_I32)  return ctx->sigs.val_i32[gidx] != 0;
    return true;
}

bool ig_ctx_has_active_frame_cbs(const ig_ctx_t *ctx) {
    if (!ctx || ctx->calm_motion) return false;
    if (ctx->frame_subs.alive_count == 0u) return false;
    for (uint32_t i = 0u; i < ctx->frame_subs.count; i++) {
        if (ig_frame_sub_is_active_ro(ctx, &ctx->frame_subs.items[i])) return true;
    }
    return false;
}

void ig_ctx_tick_frames(ig_ctx_t *ctx, double now_ms) {
    if (!ctx || ctx->calm_motion || ctx->frame_subs.alive_count == 0u) return;

    ig_frame_subs_pool_t *p = &ctx->frame_subs;
    if (!ig_ctx_has_active_frame_cbs(ctx)) {
        p->clock_inited = false;
        p->dt_sec       = 0.0;
        return;
    }

    double dt_sec = 1.0 / 60.0;
    if (p->clock_inited) {
        double delta_ms = now_ms - p->last_ms;
        if (delta_ms < 0.0) delta_ms = 0.0;
        dt_sec = delta_ms * 0.001;
        if (dt_sec > 0.05) dt_sec = 0.05;
    }
    p->last_ms      = now_ms;
    p->clock_inited = true;
    p->dt_sec       = dt_sec;
    p->time_sec    += dt_sec;

    /* Snapshot live active handles so callbacks may safely mutate/dispose scopes */
    ig_frame_sub_t stack_subs[32];
    ig_frame_sub_t *list = stack_subs;
    uint32_t cnt = 0u, cap = 32u;
    for (uint32_t i = 0u; i < p->count; i++) {
        const ig_frame_sub_rec_t *r = &p->items[i];
        if (!ig_frame_sub_is_active_ro(ctx, r)) continue;
        if (cnt >= cap) {
            uint32_t ncap = cap * 2u;
            ig_frame_sub_t *nl = (ig_frame_sub_t *)ig_mem_realloc(
                &ctx->alloc, list == stack_subs ? NULL : list,
                (size_t)ncap * sizeof(ig_frame_sub_t));
            if (!nl) break;
            if (list == stack_subs) memcpy(nl, stack_subs, sizeof(stack_subs));
            list = nl;
            cap  = ncap;
        }
        list[cnt++].raw = ig_handle_make(i, r->generation);
    }

    for (uint32_t i = 0u; i < cnt; i++) {
        uint32_t idx = 0u;
        if (!ig_frame_sub_resolve(ctx, list[i], &idx)) continue;
        ig_frame_sub_rec_t *r = &p->items[idx];
        if (!ig_frame_sub_is_active_ro(ctx, r)) continue;
        ig_frame_cb_t cb = r->cb;
        void *ud = r->ud;
        cb(ctx, now_ms, dt_sec, ud);
    }

    if (list != stack_subs) ig_mem_free(&ctx->alloc, list);
}

/* ==================== Dynamic Resolution Scaling (DRS) ==================== */

static void ig_drs_mark_windows_paint_dirty(ig_ctx_t *ctx) {
    for (uint32_t i = 0u; i < ctx->wins.count; i++) {
        if (!ctx->wins.alive[i]) continue;
        ig_node_mark_dirty(ctx, ctx->wins.root[i], (uint8_t)IG_DIRTY_PAINT);
    }
}

static float ig_drs_clamp_scale(float s, float min_s) {
    if (!(s == s) || s <= 0.0f) return 1.0f;
    if (s < min_s) return min_s;
    if (s > 1.0f)  return 1.0f;
    return s;
}

static float ig_drs_quantize(float s) {
    float q = floorf(s * 20.0f + 0.5f) * 0.05f;
    if (q >= 0.96f) q = 1.0f;
    return q;
}

void ig_shader_set_render_scale(ig_ctx_t *ctx, float scale) {
    if (!ctx) return;
    float clamped = ig_drs_clamp_scale(scale, 0.25f);
    if (fabsf(ctx->shader_render_scale - clamped) < 0.0005f) return;
    ctx->shader_render_scale = clamped;
    ig_drs_mark_windows_paint_dirty(ctx);
}

float ig_shader_render_scale(const ig_ctx_t *ctx) {
    if (!ctx) return 1.0f;
    return (ctx->shader_render_scale >= 0.25f && ctx->shader_render_scale <= 1.0f)
               ? ctx->shader_render_scale : 1.0f;
}

void ig_shader_set_dynamic_scale(ig_ctx_t *ctx, bool enabled,
                                  float target_fps, float min_scale) {
    if (!ctx) return;
    ctx->drs_enabled     = enabled;
    ctx->drs_ema_ms      = 0.0f;
    ctx->drs_slow_streak = 0u;
    ctx->drs_fast_streak = 0u;

    if (!enabled) {
        if (fabsf(ctx->shader_render_scale - 1.0f) > 0.0005f) {
            ctx->shader_render_scale = 1.0f;
            ig_drs_mark_windows_paint_dirty(ctx);
        }
        return;
    }

    if (!(target_fps == target_fps) || target_fps <= 0.0f) target_fps = 60.0f;
    if (target_fps < 15.0f)  target_fps = 15.0f;
    if (target_fps > 240.0f) target_fps = 240.0f;
    ctx->drs_target_ms = 1000.0f / target_fps;

    if (!(min_scale == min_scale) || min_scale <= 0.0f) min_scale = 0.50f;
    if (min_scale < 0.25f) min_scale = 0.25f;
    if (min_scale > 1.0f)  min_scale = 1.0f;
    ctx->drs_min_scale = min_scale;

    if (ctx->shader_render_scale < ctx->drs_min_scale) {
        ctx->shader_render_scale = ctx->drs_min_scale;
        ig_drs_mark_windows_paint_dirty(ctx);
    }
}

bool ig_shader_dynamic_scale_can_step_down(const ig_ctx_t *ctx) {
    if (!ctx || !ctx->drs_enabled) return false;
    return ctx->shader_render_scale > ctx->drs_min_scale + 0.005f;
}

void ig_ctx_report_frame_ms(ig_ctx_t *ctx, float frame_ms) {
    if (!ctx || !ctx->drs_enabled) return;
    /* Ignore invalid readings and true suspend/background stalls (> 1000ms). */
    if (!(frame_ms == frame_ms) || frame_ms <= 0.0f || frame_ms > 1000.0f) return;
    /* Clamp genuine slow frames (250..1000ms) so EMA remains bounded and responsive. */
    if (frame_ms > 250.0f) frame_ms = 250.0f;

    if (ctx->drs_ema_ms <= 0.0f) {
        ctx->drs_ema_ms = frame_ms;
    } else {
        ctx->drs_ema_ms = ctx->drs_ema_ms * 0.80f + frame_ms * 0.20f;
    }

    float target_ms = (ctx->drs_target_ms > 1.0f) ? ctx->drs_target_ms : (1000.0f / 60.0f);
    float cur       = ig_shader_render_scale(ctx);
    float min_s     = ctx->drs_min_scale;

    if (ctx->drs_ema_ms > target_ms * 1.12f) {
        bool severe          = (ctx->drs_ema_ms > target_ms * 1.8f);
        uint32_t need_streak = severe ? 3u : 6u;
        float max_drop       = severe ? 0.30f : 0.20f;
        ctx->drs_fast_streak = 0u;
        if (ctx->drs_slow_streak < 60000u) ctx->drs_slow_streak++;
        if (ctx->drs_slow_streak >= need_streak) {
            ctx->drs_slow_streak = 0u;
            if (cur > min_s + 0.005f) {
                /* Pixel cost scales quadratically with linear render scale. */
                float ratio = target_ms / ctx->drs_ema_ms;
                float est   = cur * sqrtf(ratio > 0.05f ? ratio : 0.05f);
                if (est > cur - 0.05f) est = cur - 0.05f;
                if (est < cur - max_drop) est = cur - max_drop;
                float next = ig_drs_clamp_scale(ig_drs_quantize(est), min_s);
                if (next < cur - 0.005f) {
                    ctx->shader_render_scale = next;
                    ctx->drs_ema_ms          = 0.0f;
                    ig_drs_mark_windows_paint_dirty(ctx);
                }
            }
        }
    } else if (cur < 0.995f && ctx->drs_ema_ms < target_ms * 0.72f) {
        ctx->drs_slow_streak = 0u;
        if (ctx->drs_fast_streak < 60000u) ctx->drs_fast_streak++;
        if (ctx->drs_fast_streak >= 45u) {
            ctx->drs_fast_streak = 0u;
            float next = ig_drs_clamp_scale(ig_drs_quantize(cur + 0.05f), min_s);
            if (next > cur + 0.005f) {
                ctx->shader_render_scale = next;
                ctx->drs_ema_ms          = 0.0f;
                ig_drs_mark_windows_paint_dirty(ctx);
            }
        }
    } else {
        /* Inside deadband [0.72 * target .. 1.12 * target]: hold scale rock-steady. */
        ctx->drs_slow_streak = 0u;
        ctx->drs_fast_streak = 0u;
    }
}
