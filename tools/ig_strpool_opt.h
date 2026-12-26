/*
 * tools/ig_strpool_opt.h — Domain-Grouped, Suffix-Deduplicated String Pool & 4-Way POD Shuffle
 *
 * Shared build-time optimizer for `tools/gen_doc_blob.c` and `tools/gen_site_data_blob.c`:
 *   1. Deduplicates identical strings and exact NUL-terminated suffixes in O(M log M)
 *      via reversed-lexicographical parent chaining (e.g. "label\0" inside "a11y_label\0").
 *   2. Groups root strings by lexical domain — sorting C identifiers & signatures
 *      alphabetically while preserving chapter/symbol locality for code & prose.
 *   3. Transposes 4-byte `uint32_t` POD record tables into 4 byte planes before DEFLATE
 *      so zero high bytes and monotonic upper offset bytes compress to near-zero.
 */
#ifndef IG_STRPOOL_OPT_H
#define IG_STRPOOL_OPT_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define IG_SP_NULL 0xFFFFFFFFu

enum {
    IG_SP_DOM_META  = 0, /* slugs, categories, headers, badges, filenames */
    IG_SP_DOM_IDENT = 1, /* C identifiers, field/param names, C types, defaults */
    IG_SP_DOM_SIG   = 2, /* C11 function/macro/type signatures */
    IG_SP_DOM_CODE  = 3, /* C11 & shell code snippets */
    IG_SP_DOM_PROSE = 4  /* English titles, summaries, descriptions, guides */
};

typedef struct {
    uint32_t   *dst;
    const char *str;
    uint32_t    seq;
    uint8_t     dom;
} ig_sp_bind_t;

typedef struct {
    char         *data;
    uint32_t      size;
    ig_sp_bind_t *binds;
    uint32_t      bcount;
    uint32_t      bcap;
} ig_opt_strpool_t;

static inline void ig_sp_init(ig_opt_strpool_t *sp) {
    memset(sp, 0, sizeof(*sp));
}

static inline void ig_sp_bind(ig_opt_strpool_t *sp, uint32_t *dst, const char *s, uint8_t dom) {
    if (!dst) return;
    if (!s) { *dst = IG_SP_NULL; return; }
    if (s[0] == '\0') { *dst = 0u; return; }
    if (sp->bcount >= sp->bcap) {
        uint32_t ncap = sp->bcap ? sp->bcap * 2u : 2048u;
        ig_sp_bind_t *nb = (ig_sp_bind_t *)realloc(sp->binds, (size_t)ncap * sizeof(*nb));
        if (!nb) { fprintf(stderr, "ERROR: ig_opt_strpool OOM\n"); exit(1); }
        sp->binds = nb;
        sp->bcap  = ncap;
    }
    sp->binds[sp->bcount].dst = dst;
    sp->binds[sp->bcount].str = s;
    sp->binds[sp->bcount].seq = sp->bcount;
    sp->binds[sp->bcount].dom = dom;
    sp->bcount++;
}

typedef struct {
    const char *str;
    uint32_t    len;
    uint32_t    off;
    uint32_t    first_seq;
    int32_t     parent;
    uint8_t     dom;
} ig_sp_uniq_t;

static int ig_sp_cmp_bind_str(const void *a, const void *b) {
    const ig_sp_bind_t *x = (const ig_sp_bind_t *)a;
    const ig_sp_bind_t *y = (const ig_sp_bind_t *)b;
    int c = strcmp(x->str, y->str);
    if (c != 0) return c;
    if (x->dom != y->dom) return (int)x->dom - (int)y->dom;
    return (x->seq < y->seq) ? -1 : ((x->seq > y->seq) ? 1 : 0);
}

static const ig_sp_uniq_t *g_ig_sp_u_ = NULL;

static int ig_sp_cmp_rev_idx(const void *a, const void *b) {
    const ig_sp_uniq_t *x = &g_ig_sp_u_[*(const uint32_t *)a];
    const ig_sp_uniq_t *y = &g_ig_sp_u_[*(const uint32_t *)b];
    uint32_t ix = x->len, iy = y->len;
    while (ix > 0u && iy > 0u) {
        unsigned char cx = (unsigned char)x->str[--ix];
        unsigned char cy = (unsigned char)y->str[--iy];
        if (cx != cy) return (cx < cy) ? -1 : 1;
    }
    return (x->len < y->len) ? -1 : ((x->len > y->len) ? 1 : 0);
}

static int ig_sp_cmp_emit_idx(const void *a, const void *b) {
    const ig_sp_uniq_t *x = &g_ig_sp_u_[*(const uint32_t *)a];
    const ig_sp_uniq_t *y = &g_ig_sp_u_[*(const uint32_t *)b];
    if (x->dom != y->dom) return (int)x->dom - (int)y->dom;
    if (x->dom == IG_SP_DOM_IDENT || x->dom == IG_SP_DOM_SIG) {
        return strcmp(x->str, y->str);
    }
    return (x->first_seq < y->first_seq) ? -1 : ((x->first_seq > y->first_seq) ? 1 : 0);
}

static inline void ig_sp_finalize(ig_opt_strpool_t *sp) {
    if (sp->bcount == 0u) {
        sp->data = (char *)calloc(1u, 1u);
        sp->size = 1u;
        return;
    }

    qsort(sp->binds, sp->bcount, sizeof(ig_sp_bind_t), ig_sp_cmp_bind_str);

    ig_sp_uniq_t *uniq = (ig_sp_uniq_t *)malloc((size_t)sp->bcount * sizeof(*uniq));
    uint32_t     *b2u  = (uint32_t *)malloc((size_t)sp->bcount * sizeof(uint32_t));
    if (!uniq || !b2u) { fprintf(stderr, "ERROR: ig_opt_strpool OOM\n"); exit(1); }

    uint32_t ucnt = 0u;
    for (uint32_t i = 0u; i < sp->bcount; i++) {
        if (ucnt == 0u || strcmp(uniq[ucnt - 1u].str, sp->binds[i].str) != 0) {
            uniq[ucnt].str       = sp->binds[i].str;
            uniq[ucnt].len       = (uint32_t)strlen(sp->binds[i].str);
            uniq[ucnt].off       = 0u;
            uniq[ucnt].first_seq = sp->binds[i].seq;
            uniq[ucnt].parent    = -1;
            uniq[ucnt].dom       = sp->binds[i].dom;
            ucnt++;
        } else if (sp->binds[i].seq < uniq[ucnt - 1u].first_seq) {
            uniq[ucnt - 1u].first_seq = sp->binds[i].seq;
        }
        b2u[i] = ucnt - 1u;
    }

    uint32_t *ridx = (uint32_t *)malloc((size_t)ucnt * sizeof(uint32_t));
    if (!ridx) { fprintf(stderr, "ERROR: ig_opt_strpool OOM\n"); exit(1); }
    for (uint32_t i = 0u; i < ucnt; i++) ridx[i] = i;
    g_ig_sp_u_ = uniq;
    qsort(ridx, ucnt, sizeof(uint32_t), ig_sp_cmp_rev_idx);

    uint32_t root_cnt = 0u;
    for (uint32_t i = 0u; i < ucnt; i++) {
        uint32_t u = ridx[i];
        if (i + 1u < ucnt) {
            uint32_t v = ridx[i + 1u];
            if (uniq[u].len < uniq[v].len &&
                memcmp(uniq[v].str + (uniq[v].len - uniq[u].len), uniq[u].str, uniq[u].len) == 0) {
                uniq[u].parent = (int32_t)v;
                continue;
            }
        }
        ridx[root_cnt++] = u;
    }

    qsort(ridx, root_cnt, sizeof(uint32_t), ig_sp_cmp_emit_idx);
    g_ig_sp_u_ = NULL;

    size_t total_bytes = 1u;
    for (uint32_t i = 0u; i < root_cnt; i++) {
        total_bytes += (size_t)uniq[ridx[i]].len + 1u;
    }

    sp->data = (char *)malloc(total_bytes);
    if (!sp->data) { fprintf(stderr, "ERROR: ig_opt_strpool OOM\n"); exit(1); }
    sp->data[0] = '\0';
    uint32_t off = 1u;
    for (uint32_t i = 0u; i < root_cnt; i++) {
        uint32_t u = ridx[i];
        uniq[u].off = off;
        memcpy(sp->data + off, uniq[u].str, (size_t)uniq[u].len + 1u);
        off += uniq[u].len + 1u;
    }
    sp->size = off;

    for (uint32_t i = 0u; i < ucnt; i++) {
        if (uniq[i].parent >= 0) {
            uint32_t r = (uint32_t)uniq[i].parent;
            while (uniq[r].parent >= 0) r = (uint32_t)uniq[r].parent;
            uniq[i].off = uniq[r].off + (uniq[r].len - uniq[i].len);
        }
    }
    for (uint32_t i = 0u; i < sp->bcount; i++) {
        *sp->binds[i].dst = uniq[b2u[i]].off;
    }

    free(ridx);
    free(b2u);
    free(uniq);
}

static inline void ig_sp_free(ig_opt_strpool_t *sp) {
    free(sp->data);
    free(sp->binds);
    memset(sp, 0, sizeof(*sp));
}

static inline void ig_pod_byte_shuffle4(uint8_t *buf, uint32_t off0, uint32_t off1) {
    if (off1 <= off0 + 4u) return;
    uint32_t n4 = (off1 - off0) / 4u;
    uint8_t *tmp = (uint8_t *)malloc((size_t)n4 * 4u);
    if (!tmp) { fprintf(stderr, "ERROR: ig_pod_byte_shuffle4 OOM\n"); exit(1); }
    const uint8_t *src = buf + off0;
    for (uint32_t k = 0u; k < n4; k++) {
        tmp[0u * n4 + k] = src[k * 4u + 0u];
        tmp[1u * n4 + k] = src[k * 4u + 1u];
        tmp[2u * n4 + k] = src[k * 4u + 2u];
        tmp[3u * n4 + k] = src[k * 4u + 3u];
    }
    memcpy(buf + off0, tmp, (size_t)n4 * 4u);
    free(tmp);
}

#endif /* IG_STRPOOL_OPT_H */
