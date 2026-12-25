/*
 * tools/gen_site_data_blob.c — Pure ISO C11 Build-Time DEFLATE Packer for Flagship Site Tables
 *
 * Compiles directly against the human-readable / auto-generated source-of-truth headers:
 *   - examples/flagship_site/site_docs_data.h       (~105 KB)
 *   - examples/flagship_site/site_api_data.h        (~200 KB)
 *   - examples/flagship_site/site_components_data.h (~40 KB)
 *
 * Emits 3 SEPARATE RFC 1951 DEFLATE headers into <out_dir>:
 *   - <out_dir>/site_docs_blob_z.h        (used ONLY by Docs view / chunk_docs.wasm)
 *   - <out_dir>/site_api_blob_z.h         (used ONLY by Docs view / chunk_docs.wasm)
 *   - <out_dir>/site_components_blob_z.h  (used ONLY by Components view / chunk_components.wasm)
 *
 * Zero cross-chunk data leakage, zero .data.rel.ro / .rela.dyn / __wasm_apply_data_relocs
 * pointer relocation bloat, zero heap allocations (static aligned .bss cache inflated
 * lazily once via shared ig_inflate_raw()), and 100% build-time roundtrip verified.
 *
 * Usage:
 *   ./bin/gen_site_data_blob <out_dir>
 */
#include "ig_deflate.h"
#include "ig_minipng.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Minimal data-only definitions matching site_state.h so site_*_data.h compile standalone */
#include <igni/core/ig_types.h>
#include <igni/core/ig_vector.h>
#include <igni/core/ig_version.h>

#define IGNI_FLAGSHIP_SITE_STATE_H
#include "../examples/flagship_site/site_nav_meta.h"

typedef struct {
    const char *name;
    const char *type;
    const char *def_val;
    const char *desc;
} site_comp_prop_t;

typedef struct {
    const char *name;
    const char *category;
    uint32_t    page_idx;
    const char *badge;
    const char *summary;
    ig_icon_t  icon;
} site_comp_catalog_item_t;

typedef struct {
    const char             *slug;
    const char             *category;
    const char             *title;
    const char             *short_label;
    const char             *subtitle;
    const char             *badge;
    const char             *overview;
    const char             *code_title;
    const char             *code_snippet;
    const char             *kb_contract;
    const char             *wcag_contract;
    const site_comp_prop_t *props;
    uint32_t                prop_count;
} site_comp_page_t;

typedef struct {
    const char *slug;
    const char *section;
    const char *title;
    const char *subtitle;
    const char *badge;
    const char *lead;
    const char *body_a;
    const char *heading_b;
    const char *body_b;
    const char *code_title;
    const char *code_snippet;
    const char *demo_title;
    const char *demo_caption;
} site_doc_page_t;

typedef struct {
    uint32_t    id;
    const char *name;
    const char *path;
    const char *badge;
    const char *source;
} site_studio_file_t;

#include "../examples/flagship_site/site_docs_data.h"
#include "../examples/flagship_site/site_api_data.h"
#include "../examples/flagship_site/site_components_data.h"
#include "../examples/flagship_site/site_studio_templates.h"
#include "../examples/flagship_site/site_studio_demos.h"

/* ==================== Deduplicated String Pool ==================== */

#define STR_NULL 0xFFFFFFFFu

typedef struct {
    char     *data;
    uint32_t  size;
    uint32_t  cap;
    uint32_t *offs;
    uint32_t  count;
    uint32_t  ocap;
} strpool_t;

static void *xmalloc(size_t n) {
    void *p = malloc(n ? n : 1u);
    if (!p) {
        fprintf(stderr, "ERROR: gen_site_data_blob out of memory (%zu B)\n", n);
        exit(1);
    }
    return p;
}

static void *xcalloc(size_t cnt, size_t sz) {
    void *p = calloc(cnt ? cnt : 1u, sz ? sz : 1u);
    if (!p) {
        fprintf(stderr, "ERROR: gen_site_data_blob out of memory (%zu x %zu B)\n", cnt, sz);
        exit(1);
    }
    return p;
}

static void *xrealloc(void *ptr, size_t n) {
    void *p = realloc(ptr, n ? n : 1u);
    if (!p) {
        fprintf(stderr, "ERROR: gen_site_data_blob realloc out of memory (%zu B)\n", n);
        exit(1);
    }
    return p;
}

static void sp_init(strpool_t *sp) {
    sp->cap     = 16384u;
    sp->data    = (char *)xmalloc(sp->cap);
    sp->size    = 1u;
    sp->data[0] = '\0'; /* offset 0 = "" */
    sp->ocap    = 1024u;
    sp->offs    = (uint32_t *)xmalloc(sp->ocap * sizeof(uint32_t));
    sp->offs[0] = 0u;
    sp->count   = 1u;
}

static uint32_t sp_intern(strpool_t *sp, const char *s) {
    if (!s) return STR_NULL;
    if (s[0] == '\0') return 0u;
    for (uint32_t i = 0u; i < sp->count; i++) {
        if (strcmp(sp->data + sp->offs[i], s) == 0) return sp->offs[i];
    }
    uint32_t slen = (uint32_t)strlen(s) + 1u;
    if (sp->size + slen > sp->cap) {
        while (sp->size + slen > sp->cap) sp->cap *= 2u;
        sp->data = (char *)xrealloc(sp->data, sp->cap);
    }
    uint32_t off = sp->size;
    memcpy(sp->data + off, s, slen);
    sp->size += slen;
    if (sp->count >= sp->ocap) {
        sp->ocap *= 2u;
        sp->offs = (uint32_t *)xrealloc(sp->offs, sp->ocap * sizeof(uint32_t));
    }
    sp->offs[sp->count++] = off;
    return off;
}

static void sp_free(strpool_t *sp) {
    free(sp->data);
    free(sp->offs);
}

static uint32_t align4(uint32_t v) { return (v + 3u) & ~3u; }

static bool compress_and_verify(const uint8_t *raw, uint32_t raw_size, uint32_t split_off,
                                uint8_t **out_z, size_t *out_zlen, const char *label) {
    size_t zlen = 0u;
    uint8_t *zbuf = ig_deflate_raw_split(raw, raw_size, split_off, &zlen);
    if (!zbuf || zlen == 0u) {
        fprintf(stderr, "ERROR: gen_site_data_blob deflate failed for %s\n", label);
        free(zbuf);
        return false;
    }
    uint8_t *check = (uint8_t *)malloc(raw_size);
    if (!check) {
        free(zbuf);
        return false;
    }
    size_t check_len = 0u;
    bool ok = ig_minipng_inflate_raw(zbuf, zlen, check, raw_size, &check_len) &&
              check_len == raw_size && memcmp(raw, check, raw_size) == 0;
    free(check);
    if (!ok) {
        fprintf(stderr, "ERROR: gen_site_data_blob roundtrip verify FAILED for %s\n", label);
        free(zbuf);
        return false;
    }
    *out_z    = zbuf;
    *out_zlen = zlen;
    return true;
}

static void emit_hex_array(FILE *fp, const char *arr_name, const uint8_t *zbuf, size_t zlen) {
    fprintf(fp, "static const uint8_t %s[%zuu] = {\n", arr_name, zlen);
    for (size_t i = 0u; i < zlen; i++) {
        if ((i % 16u) == 0u) fputs("    ", fp);
        fprintf(fp, "0x%02x", zbuf[i]);
        if (i + 1u < zlen) fputc(',', fp);
        if ((i % 16u) == 15u || i + 1u == zlen) fputc('\n', fp);
    }
    fputs("};\n\n", fp);
}

/* ==================== 1. Docs Handbook + Editorial Guides Blob ==================== */

typedef struct {
    uint32_t docs_off;
    uint32_t guides_off;
    uint32_t steps_off;
    uint32_t strtab_off;
    uint32_t step_count;
} docs_blob_hdr_t;

typedef struct {
    uint32_t slug;
    uint32_t section;
    uint32_t title;
    uint32_t subtitle;
    uint32_t badge;
    uint32_t lead;
    uint32_t body_a;
    uint32_t heading_b;
    uint32_t body_b;
    uint32_t code_title;
    uint32_t code_snippet;
    uint32_t demo_title;
    uint32_t demo_caption;
} docs_page_rec_t;

typedef struct {
    uint32_t num;
    uint32_t title;
    uint32_t body;
    uint32_t shell_cmd;
    uint32_t code_title;
    uint32_t code;
} docs_step_rec_t;

typedef struct {
    uint32_t chapter_num;
    uint32_t sidebar_label;
    uint32_t shell_cmd;
    uint32_t shell_desc;
    uint32_t steps_heading;
    uint32_t step_start;
    uint32_t step_count;
    uint32_t gotcha_title;
    uint32_t gotcha_body;
} docs_guide_rec_t;

static bool emit_docs_blob(const char *out_dir) {
    uint32_t total_steps = 0u;
    for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
        total_steps += site_get_doc_guide(i)->step_count;
    }

    strpool_t sp;
    sp_init(&sp);

    docs_page_rec_t  *d_recs = (docs_page_rec_t *)xcalloc(SITE_DOC_COUNT, sizeof(*d_recs));
    docs_guide_rec_t *g_recs = (docs_guide_rec_t *)xcalloc(SITE_DOC_COUNT, sizeof(*g_recs));
    docs_step_rec_t  *s_recs = (docs_step_rec_t *)xcalloc(total_steps ? total_steps : 1u, sizeof(*s_recs));
    uint32_t s_pos = 0u;

    for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
        const site_doc_page_t *p = site_get_doc_page(i);
        d_recs[i].slug         = sp_intern(&sp, p->slug);
        d_recs[i].section      = sp_intern(&sp, p->section);
        d_recs[i].title        = sp_intern(&sp, p->title);
        d_recs[i].subtitle     = sp_intern(&sp, p->subtitle);
        d_recs[i].badge        = sp_intern(&sp, p->badge);
        d_recs[i].lead         = sp_intern(&sp, p->lead);
        d_recs[i].body_a       = sp_intern(&sp, p->body_a);
        d_recs[i].heading_b    = sp_intern(&sp, p->heading_b);
        d_recs[i].body_b       = sp_intern(&sp, p->body_b);
        d_recs[i].code_title   = sp_intern(&sp, p->code_title);
        d_recs[i].code_snippet = sp_intern(&sp, p->code_snippet);
        d_recs[i].demo_title   = sp_intern(&sp, p->demo_title);
        d_recs[i].demo_caption = sp_intern(&sp, p->demo_caption);

        const site_doc_guide_t *g = site_get_doc_guide(i);
        g_recs[i].chapter_num   = sp_intern(&sp, g->chapter_num);
        g_recs[i].sidebar_label = sp_intern(&sp, g->sidebar_label);
        g_recs[i].shell_cmd     = sp_intern(&sp, g->shell_cmd);
        g_recs[i].shell_desc    = sp_intern(&sp, g->shell_desc);
        g_recs[i].steps_heading = sp_intern(&sp, g->steps_heading);
        g_recs[i].step_start    = s_pos;
        g_recs[i].step_count    = g->step_count;
        g_recs[i].gotcha_title  = sp_intern(&sp, g->gotcha_title);
        g_recs[i].gotcha_body   = sp_intern(&sp, g->gotcha_body);
        for (uint32_t j = 0u; j < g->step_count; j++) {
            s_recs[s_pos].num        = sp_intern(&sp, g->steps[j].num);
            s_recs[s_pos].title      = sp_intern(&sp, g->steps[j].title);
            s_recs[s_pos].body       = sp_intern(&sp, g->steps[j].body);
            s_recs[s_pos].shell_cmd  = sp_intern(&sp, g->steps[j].shell_cmd);
            s_recs[s_pos].code_title = sp_intern(&sp, g->steps[j].code_title);
            s_recs[s_pos].code       = sp_intern(&sp, g->steps[j].code);
            s_pos++;
        }
    }

    docs_blob_hdr_t hdr;
    memset(&hdr, 0, sizeof(hdr));
    uint32_t off = align4((uint32_t)sizeof(hdr));
    hdr.docs_off   = off; off += align4(SITE_DOC_COUNT * (uint32_t)sizeof(docs_page_rec_t));
    hdr.guides_off = off; off += align4(SITE_DOC_COUNT * (uint32_t)sizeof(docs_guide_rec_t));
    hdr.steps_off  = off; off += align4(total_steps * (uint32_t)sizeof(docs_step_rec_t));
    hdr.strtab_off = off;
    hdr.step_count = total_steps;
    uint32_t raw_size = off + sp.size;

    uint8_t *raw = (uint8_t *)xcalloc(1u, raw_size);
    memcpy(raw,                  &hdr,   sizeof(hdr));
    memcpy(raw + hdr.docs_off,   d_recs, SITE_DOC_COUNT * sizeof(docs_page_rec_t));
    memcpy(raw + hdr.guides_off, g_recs, SITE_DOC_COUNT * sizeof(docs_guide_rec_t));
    if (total_steps > 0u) memcpy(raw + hdr.steps_off, s_recs, total_steps * sizeof(docs_step_rec_t));
    memcpy(raw + hdr.strtab_off, sp.data, sp.size);
    free(d_recs); free(g_recs); free(s_recs); sp_free(&sp);

    uint8_t *zbuf = NULL;
    size_t zlen = 0u;
    bool ok = compress_and_verify(raw, raw_size, hdr.strtab_off, &zbuf, &zlen, "site_docs");
    if (!ok) { free(raw); return false; }

    char path[512];
    snprintf(path, sizeof(path), "%s/site_docs_blob_z.h", out_dir);
    FILE *fp = fopen(path, "wb");
    if (!fp) { free(raw); free(zbuf); return false; }

    fprintf(fp,
            "/* AUTO-GENERATED by bin/gen_site_data_blob — DO NOT EDIT BY HAND. */\n"
            "#ifndef IGNI_SITE_DOCS_BLOB_Z_H\n"
            "#define IGNI_SITE_DOCS_BLOB_Z_H\n\n"
            "#include <igni/core/ig_shader.h>\n"
            "#include <stdbool.h>\n"
            "#include <stddef.h>\n"
            "#include <stdint.h>\n"
            "#include <string.h>\n\n"
            "#undef SITE_DOC_COUNT\n"
            "#define SITE_DOC_COUNT          %uu\n"
            "#define SITE_DOC_HANDBOOK_COUNT %uu\n"
            "#define SITE_DOC_API_IDX        %uu\n"
            "#define SITE_DOC_MAX_STEPS      %uu\n"
            "#define SITE_DOCS_BLOB_RAW_SIZE %uu\n\n",
            (unsigned)SITE_DOC_COUNT, (unsigned)SITE_DOC_HANDBOOK_COUNT,
            (unsigned)SITE_DOC_API_IDX, (unsigned)SITE_DOC_MAX_STEPS, raw_size);
    fputs(
        "typedef struct {\n"
        "    const char *num;\n"
        "    const char *title;\n"
        "    const char *body;\n"
        "    const char *shell_cmd;\n"
        "    const char *code_title;\n"
        "    const char *code;\n"
        "} site_doc_step_t;\n\n"
        "typedef struct {\n"
        "    const char     *chapter_num;\n"
        "    const char     *sidebar_label;\n"
        "    const char     *shell_cmd;\n"
        "    const char     *shell_desc;\n"
        "    const char     *steps_heading;\n"
        "    uint32_t        step_count;\n"
        "    site_doc_step_t steps[SITE_DOC_MAX_STEPS];\n"
        "    const char     *gotcha_title;\n"
        "    const char     *gotcha_body;\n"
        "} site_doc_guide_t;\n\n", fp);

    fputs("#if defined(__wasm__) && !defined(IG_SITE_BLOB_DEFLATE_WASM)\n", fp);
    emit_hex_array(fp, "k_site_docs_blob_raw", raw, raw_size);
    fputs("#else\n", fp);
    emit_hex_array(fp, "k_site_docs_blob_z", zbuf, zlen);
    fputs("#endif\n\n", fp);

    fputs(
        "typedef struct {\n"
        "    uint32_t docs_off, guides_off, steps_off, strtab_off, step_count;\n"
        "} site_docs_blob_hdr_t;\n\n"
        "typedef struct {\n"
        "    uint32_t slug, section, title, subtitle, badge, lead, body_a;\n"
        "    uint32_t heading_b, body_b, code_title, code_snippet, demo_title, demo_caption;\n"
        "} site_docs_page_rec_t;\n\n"
        "typedef struct {\n"
        "    uint32_t num, title, body, shell_cmd, code_title, code;\n"
        "} site_docs_step_rec_t;\n\n"
        "typedef struct {\n"
        "    uint32_t chapter_num, sidebar_label, shell_cmd, shell_desc;\n"
        "    uint32_t steps_heading, step_start, step_count, gotcha_title, gotcha_body;\n"
        "} site_docs_guide_rec_t;\n\n"
        "#if !defined(__wasm__) || defined(IG_SITE_BLOB_DEFLATE_WASM)\n"
        "_Alignas(4) static unsigned char s_site_docs_raw[SITE_DOCS_BLOB_RAW_SIZE];\n"
        "#endif\n"
        "static site_doc_page_t  s_site_docs_pages[SITE_DOC_COUNT];\n"
        "static site_doc_guide_t s_site_docs_guides[SITE_DOC_COUNT];\n"
        "static bool             s_site_docs_ready;\n\n"
        "static inline const char *site_docs_str_(const char *st, uint32_t st_len, uint32_t off) {\n"
        "    if (off == 0xFFFFFFFFu || off >= st_len) return NULL;\n"
        "    return st + off;\n"
        "}\n\n", fp);
    fputs(
        "static void site_docs_ensure_(void) {\n"
        "    if (s_site_docs_ready) return;\n"
        "#if defined(__wasm__) && !defined(IG_SITE_BLOB_DEFLATE_WASM)\n"
        "    const unsigned char *raw = k_site_docs_blob_raw;\n"
        "#else\n"
        "    unsigned char *raw = s_site_docs_raw;\n"
        "    size_t out_len = 0u;\n"
        "    if (!ig_inflate_raw(k_site_docs_blob_z, sizeof(k_site_docs_blob_z),\n"
        "                        raw, SITE_DOCS_BLOB_RAW_SIZE, &out_len) ||\n"
        "        out_len != SITE_DOCS_BLOB_RAW_SIZE) {\n"
        "        return;\n"
        "    }\n"
        "#endif\n"
        "    if (SITE_DOCS_BLOB_RAW_SIZE < sizeof(site_docs_blob_hdr_t)) return;\n"
        "    site_docs_blob_hdr_t h;\n"
        "    memcpy(&h, raw, sizeof(h));\n"
        "    if (h.strtab_off >= SITE_DOCS_BLOB_RAW_SIZE ||\n"
        "        h.docs_off > SITE_DOCS_BLOB_RAW_SIZE - SITE_DOC_COUNT * sizeof(site_docs_page_rec_t) ||\n"
        "        h.guides_off > SITE_DOCS_BLOB_RAW_SIZE - SITE_DOC_COUNT * sizeof(site_docs_guide_rec_t) ||\n"
        "        (h.step_count > 0u && h.steps_off > SITE_DOCS_BLOB_RAW_SIZE - h.step_count * sizeof(site_docs_step_rec_t))) {\n"
        "        return;\n"
        "    }\n"
        "    const char *st = (const char *)(raw + h.strtab_off);\n"
        "    uint32_t st_len = SITE_DOCS_BLOB_RAW_SIZE - h.strtab_off;\n", fp);
    fputs(
        "    for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {\n"
        "        site_docs_page_rec_t dr;\n"
        "        memcpy(&dr, raw + h.docs_off + i * sizeof(dr), sizeof(dr));\n"
        "        site_doc_page_t *p = &s_site_docs_pages[i];\n"
        "        p->slug         = site_docs_str_(st, st_len, dr.slug);\n"
        "        p->section      = site_docs_str_(st, st_len, dr.section);\n"
        "        p->title        = site_docs_str_(st, st_len, dr.title);\n"
        "        p->subtitle     = site_docs_str_(st, st_len, dr.subtitle);\n"
        "        p->badge        = site_docs_str_(st, st_len, dr.badge);\n"
        "        p->lead         = site_docs_str_(st, st_len, dr.lead);\n"
        "        p->body_a       = site_docs_str_(st, st_len, dr.body_a);\n"
        "        p->heading_b    = site_docs_str_(st, st_len, dr.heading_b);\n"
        "        p->body_b       = site_docs_str_(st, st_len, dr.body_b);\n"
        "        p->code_title   = site_docs_str_(st, st_len, dr.code_title);\n"
        "        p->code_snippet = site_docs_str_(st, st_len, dr.code_snippet);\n"
        "        p->demo_title   = site_docs_str_(st, st_len, dr.demo_title);\n"
        "        p->demo_caption = site_docs_str_(st, st_len, dr.demo_caption);\n"
        "        site_docs_guide_rec_t gr;\n"
        "        memcpy(&gr, raw + h.guides_off + i * sizeof(gr), sizeof(gr));\n"
        "        site_doc_guide_t *g = &s_site_docs_guides[i];\n"
        "        memset(g, 0, sizeof(*g));\n"
        "        g->chapter_num   = site_docs_str_(st, st_len, gr.chapter_num);\n"
        "        g->sidebar_label = site_docs_str_(st, st_len, gr.sidebar_label);\n"
        "        g->shell_cmd     = site_docs_str_(st, st_len, gr.shell_cmd);\n"
        "        g->shell_desc    = site_docs_str_(st, st_len, gr.shell_desc);\n"
        "        g->steps_heading = site_docs_str_(st, st_len, gr.steps_heading);\n"
        "        g->step_count    = gr.step_count;\n"
        "        g->gotcha_title  = site_docs_str_(st, st_len, gr.gotcha_title);\n"
        "        g->gotcha_body   = site_docs_str_(st, st_len, gr.gotcha_body);\n"
        "        for (uint32_t j = 0u; j < g->step_count && j < SITE_DOC_MAX_STEPS; j++) {\n"
        "            if (gr.step_start + j >= h.step_count) break;\n"
        "            site_docs_step_rec_t sr;\n"
        "            memcpy(&sr, raw + h.steps_off + (gr.step_start + j) * sizeof(sr), sizeof(sr));\n"
        "            g->steps[j].num        = site_docs_str_(st, st_len, sr.num);\n"
        "            g->steps[j].title      = site_docs_str_(st, st_len, sr.title);\n"
        "            g->steps[j].body       = site_docs_str_(st, st_len, sr.body);\n"
        "            g->steps[j].shell_cmd  = site_docs_str_(st, st_len, sr.shell_cmd);\n"
        "            g->steps[j].code_title = site_docs_str_(st, st_len, sr.code_title);\n"
        "            g->steps[j].code       = site_docs_str_(st, st_len, sr.code);\n"
        "        }\n"
        "    }\n"
        "    s_site_docs_ready = true;\n"
        "}\n\n"
        "static inline const site_doc_page_t *site_get_doc_page(uint32_t idx) {\n"
        "    site_docs_ensure_();\n"
        "    if (idx >= SITE_DOC_COUNT) idx = 0u;\n"
        "    return &s_site_docs_pages[idx];\n"
        "}\n\n"
        "static inline const site_doc_guide_t *site_get_doc_guide(uint32_t idx) {\n"
        "    site_docs_ensure_();\n"
        "    if (idx >= SITE_DOC_COUNT) idx = 0u;\n"
        "    return &s_site_docs_guides[idx];\n"
        "}\n\n"
        "#endif /* IGNI_SITE_DOCS_BLOB_Z_H */\n", fp);
    fclose(fp);
    printf("gen_site_data_blob: docs  (%u pages, %u steps) -> %u B raw -> %zu B DEFLATE (%.1f%%)\n",
           (unsigned)SITE_DOC_COUNT, total_steps, raw_size, zlen, 100.0 * (double)zlen / (double)raw_size);
    free(raw);
    free(zbuf);
    return true;
}

/* ==================== 2. Auto-Generated C11 API Reference Blob ==================== */

typedef struct {
    uint32_t syms_off;
    uint32_t params_off;
    uint32_t strtab_off;
    uint32_t param_count;
} api_blob_hdr_t;

typedef struct {
    uint32_t name;
    uint32_t category;
    uint32_t header;
    uint32_t chapter_slug;
    uint32_t signature;
    uint32_t summary;
    uint32_t param_start;
    int16_t  related[3];
    uint8_t  kind;
    uint8_t  param_count;
} api_sym_rec_t;

typedef struct {
    uint32_t name;
    uint32_t type;
    uint32_t desc;
} api_param_rec_t;

static bool emit_api_blob(const char *out_dir) {
    uint32_t total_params = 0u;
    for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
        total_params += k_site_api_syms[i].param_count;
    }

    strpool_t sp;
    sp_init(&sp);

    api_sym_rec_t   *s_recs = (api_sym_rec_t *)xcalloc(SITE_API_SYM_COUNT, sizeof(*s_recs));
    api_param_rec_t *p_recs = (api_param_rec_t *)xcalloc(total_params ? total_params : 1u, sizeof(*p_recs));
    uint32_t p_pos = 0u;

    for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
        const site_api_sym_t *s = &k_site_api_syms[i];
        s_recs[i].name         = sp_intern(&sp, s->name);
        s_recs[i].category     = sp_intern(&sp, s->category);
        s_recs[i].header       = sp_intern(&sp, s->header);
        s_recs[i].chapter_slug = sp_intern(&sp, s->chapter_slug);
        s_recs[i].signature    = sp_intern(&sp, s->signature);
        s_recs[i].summary      = sp_intern(&sp, s->summary);
        s_recs[i].param_start  = p_pos;
        s_recs[i].related[0]   = s->related[0];
        s_recs[i].related[1]   = s->related[1];
        s_recs[i].related[2]   = s->related[2];
        s_recs[i].kind         = (uint8_t)s->kind;
        s_recs[i].param_count  = s->param_count;
        for (uint8_t j = 0u; j < s->param_count; j++) {
            p_recs[p_pos].name = sp_intern(&sp, s->params[j].name);
            p_recs[p_pos].type = sp_intern(&sp, s->params[j].type);
            p_recs[p_pos].desc = sp_intern(&sp, s->params[j].desc);
            p_pos++;
        }
    }

    api_blob_hdr_t hdr;
    memset(&hdr, 0, sizeof(hdr));
    uint32_t off = align4((uint32_t)sizeof(hdr));
    hdr.syms_off    = off; off += align4(SITE_API_SYM_COUNT * (uint32_t)sizeof(api_sym_rec_t));
    hdr.params_off  = off; off += align4(total_params * (uint32_t)sizeof(api_param_rec_t));
    hdr.strtab_off  = off;
    hdr.param_count = total_params;
    uint32_t raw_size = off + sp.size;

    uint8_t *raw = (uint8_t *)xcalloc(1u, raw_size);
    memcpy(raw,                  &hdr,   sizeof(hdr));
    memcpy(raw + hdr.syms_off,   s_recs, SITE_API_SYM_COUNT * sizeof(api_sym_rec_t));
    if (total_params > 0u) memcpy(raw + hdr.params_off, p_recs, total_params * sizeof(api_param_rec_t));
    memcpy(raw + hdr.strtab_off, sp.data, sp.size);
    free(s_recs); free(p_recs); sp_free(&sp);

    uint8_t *zbuf = NULL;
    size_t zlen = 0u;
    bool ok = compress_and_verify(raw, raw_size, hdr.strtab_off, &zbuf, &zlen, "site_api");
    if (!ok) { free(raw); return false; }

    char path[512];
    snprintf(path, sizeof(path), "%s/site_api_blob_z.h", out_dir);
    FILE *fp = fopen(path, "wb");
    if (!fp) { free(raw); free(zbuf); return false; }

    fprintf(fp,
            "/* AUTO-GENERATED by bin/gen_site_data_blob — DO NOT EDIT BY HAND. */\n"
            "#ifndef IGNI_SITE_API_BLOB_Z_H\n"
            "#define IGNI_SITE_API_BLOB_Z_H\n\n"
            "#include <igni/core/ig_shader.h>\n"
            "#include <stdbool.h>\n"
            "#include <stddef.h>\n"
            "#include <stdint.h>\n"
            "#include <string.h>\n\n"
            "#define SITE_API_SYM_COUNT     %uu\n"
            "#define SITE_API_BLOB_RAW_SIZE %uu\n\n",
            (unsigned)SITE_API_SYM_COUNT, raw_size);
    fputs(
        "typedef enum {\n"
        "    SITE_API_FUNC  = 0,\n"
        "    SITE_API_MACRO = 1,\n"
        "    SITE_API_TYPE  = 2\n"
        "} site_api_kind_t;\n\n"
        "typedef struct {\n"
        "    const char *name;\n"
        "    const char *type;\n"
        "    const char *desc;\n"
        "} site_api_param_t;\n\n"
        "typedef struct {\n"
        "    const char      *name;\n"
        "    site_api_kind_t  kind;\n"
        "    const char      *category;\n"
        "    const char      *header;\n"
        "    const char      *chapter_slug;\n"
        "    const char      *signature;\n"
        "    const char      *summary;\n"
        "    uint8_t          param_count;\n"
        "    site_api_param_t params[6];\n"
        "    int16_t          related[3];\n"
        "} site_api_sym_t;\n\n", fp);

    fputs("#if defined(__wasm__) && !defined(IG_SITE_BLOB_DEFLATE_WASM)\n", fp);
    emit_hex_array(fp, "k_site_api_blob_raw", raw, raw_size);
    fputs("#else\n", fp);
    emit_hex_array(fp, "k_site_api_blob_z", zbuf, zlen);
    fputs("#endif\n\n", fp);

    fputs(
        "typedef struct {\n"
        "    uint32_t syms_off, params_off, strtab_off, param_count;\n"
        "} site_api_blob_hdr_t;\n\n"
        "typedef struct {\n"
        "    uint32_t name, category, header, chapter_slug, signature, summary, param_start;\n"
        "    int16_t  related[3];\n"
        "    uint8_t  kind, param_count;\n"
        "} site_api_sym_rec_t;\n\n"
        "typedef struct {\n"
        "    uint32_t name, type, desc;\n"
        "} site_api_param_rec_t;\n\n"
        "#if !defined(__wasm__) || defined(IG_SITE_BLOB_DEFLATE_WASM)\n"
        "_Alignas(4) static unsigned char s_site_api_raw[SITE_API_BLOB_RAW_SIZE];\n"
        "#endif\n"
        "static site_api_sym_t s_site_api_syms[SITE_API_SYM_COUNT];\n"
        "static bool           s_site_api_ready;\n\n"
        "static inline const char *site_api_str_(const char *st, uint32_t st_len, uint32_t off) {\n"
        "    if (off == 0xFFFFFFFFu || off >= st_len) return NULL;\n"
        "    return st + off;\n"
        "}\n\n", fp);
    fputs(
        "static void site_api_ensure_(void) {\n"
        "    if (s_site_api_ready) return;\n"
        "#if defined(__wasm__) && !defined(IG_SITE_BLOB_DEFLATE_WASM)\n"
        "    const unsigned char *raw = k_site_api_blob_raw;\n"
        "#else\n"
        "    unsigned char *raw = s_site_api_raw;\n"
        "    size_t out_len = 0u;\n"
        "    if (!ig_inflate_raw(k_site_api_blob_z, sizeof(k_site_api_blob_z),\n"
        "                        raw, SITE_API_BLOB_RAW_SIZE, &out_len) ||\n"
        "        out_len != SITE_API_BLOB_RAW_SIZE) {\n"
        "        return;\n"
        "    }\n"
        "#endif\n"
        "    if (SITE_API_BLOB_RAW_SIZE < sizeof(site_api_blob_hdr_t)) return;\n"
        "    site_api_blob_hdr_t h;\n"
        "    memcpy(&h, raw, sizeof(h));\n"
        "    if (h.strtab_off >= SITE_API_BLOB_RAW_SIZE ||\n"
        "        h.syms_off > SITE_API_BLOB_RAW_SIZE - SITE_API_SYM_COUNT * sizeof(site_api_sym_rec_t) ||\n"
        "        (h.param_count > 0u && h.params_off > SITE_API_BLOB_RAW_SIZE - h.param_count * sizeof(site_api_param_rec_t))) {\n"
        "        return;\n"
        "    }\n"
        "    const char *st = (const char *)(raw + h.strtab_off);\n"
        "    uint32_t st_len = SITE_API_BLOB_RAW_SIZE - h.strtab_off;\n", fp);
    fputs(
        "    for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {\n"
        "        site_api_sym_rec_t sr;\n"
        "        memcpy(&sr, raw + h.syms_off + i * sizeof(sr), sizeof(sr));\n"
        "        site_api_sym_t *s = &s_site_api_syms[i];\n"
        "        memset(s, 0, sizeof(*s));\n"
        "        s->name         = site_api_str_(st, st_len, sr.name);\n"
        "        s->kind         = (site_api_kind_t)sr.kind;\n"
        "        s->category     = site_api_str_(st, st_len, sr.category);\n"
        "        s->header       = site_api_str_(st, st_len, sr.header);\n"
        "        s->chapter_slug = site_api_str_(st, st_len, sr.chapter_slug);\n"
        "        s->signature    = site_api_str_(st, st_len, sr.signature);\n"
        "        s->summary      = site_api_str_(st, st_len, sr.summary);\n"
        "        s->param_count  = sr.param_count;\n"
        "        s->related[0]   = sr.related[0];\n"
        "        s->related[1]   = sr.related[1];\n"
        "        s->related[2]   = sr.related[2];\n"
        "        for (uint8_t j = 0u; j < s->param_count && j < 6u; j++) {\n"
        "            if (sr.param_start + j >= h.param_count) break;\n"
        "            site_api_param_rec_t pr;\n"
        "            memcpy(&pr, raw + h.params_off + (sr.param_start + j) * sizeof(pr), sizeof(pr));\n"
        "            s->params[j].name = site_api_str_(st, st_len, pr.name);\n"
        "            s->params[j].type = site_api_str_(st, st_len, pr.type);\n"
        "            s->params[j].desc = site_api_str_(st, st_len, pr.desc);\n"
        "        }\n"
        "    }\n"
        "    s_site_api_ready = true;\n"
        "}\n\n"
        "static inline const site_api_sym_t *site_get_api_sym(uint32_t idx) {\n"
        "    site_api_ensure_();\n"
        "    if (idx >= SITE_API_SYM_COUNT) idx = 0u;\n"
        "    return &s_site_api_syms[idx];\n"
        "}\n\n"
        "#endif /* IGNI_SITE_API_BLOB_Z_H */\n", fp);
    fclose(fp);
    printf("gen_site_data_blob: api   (%u syms, %u params) -> %u B raw -> %zu B DEFLATE (%.1f%%)\n",
           (unsigned)SITE_API_SYM_COUNT, total_params, raw_size, zlen, 100.0 * (double)zlen / (double)raw_size);
    free(raw);
    free(zbuf);
    return true;
}

/* ==================== 3. Component Wiki Pages + Props + Catalog Blob ==================== */

typedef struct {
    uint32_t pages_off;
    uint32_t props_off;
    uint32_t cat_off;
    uint32_t strtab_off;
    uint32_t prop_count;
    uint32_t cat_count;
} comp_blob_hdr_t;

typedef struct {
    uint32_t slug;
    uint32_t category;
    uint32_t title;
    uint32_t short_label;
    uint32_t subtitle;
    uint32_t badge;
    uint32_t overview;
    uint32_t code_title;
    uint32_t code_snippet;
    uint32_t kb_contract;
    uint32_t wcag_contract;
    uint32_t prop_start;
    uint32_t prop_count;
} comp_page_rec_t;

typedef struct {
    uint32_t name;
    uint32_t type;
    uint32_t def_val;
    uint32_t desc;
} comp_prop_rec_t;

typedef struct {
    uint32_t name;
    uint32_t category;
    uint32_t page_idx;
    uint32_t badge;
    uint32_t summary;
    uint32_t icon;
} comp_cat_rec_t;

static bool emit_components_blob(const char *out_dir) {
    uint32_t cat_n = 0u;
    const site_comp_catalog_item_t *cat = site_get_comp_catalog(&cat_n);

    uint32_t total_props = 0u;
    for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {
        total_props += site_get_comp_page(i)->prop_count;
    }

    strpool_t sp;
    sp_init(&sp);

    comp_page_rec_t *pg_recs  = (comp_page_rec_t *)xcalloc(SITE_COMP_COUNT, sizeof(*pg_recs));
    comp_prop_rec_t *pr_recs  = (comp_prop_rec_t *)xcalloc(total_props ? total_props : 1u, sizeof(*pr_recs));
    comp_cat_rec_t  *cat_recs = (comp_cat_rec_t *)xcalloc(cat_n ? cat_n : 1u, sizeof(*cat_recs));
    uint32_t pr_pos = 0u;

    for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {
        const site_comp_page_t *p = site_get_comp_page(i);
        pg_recs[i].slug          = sp_intern(&sp, p->slug);
        pg_recs[i].category      = sp_intern(&sp, p->category);
        pg_recs[i].title         = sp_intern(&sp, p->title);
        pg_recs[i].short_label   = sp_intern(&sp, p->short_label);
        pg_recs[i].subtitle      = sp_intern(&sp, p->subtitle);
        pg_recs[i].badge         = sp_intern(&sp, p->badge);
        pg_recs[i].overview      = sp_intern(&sp, p->overview);
        pg_recs[i].code_title    = sp_intern(&sp, p->code_title);
        pg_recs[i].code_snippet  = sp_intern(&sp, p->code_snippet);
        pg_recs[i].kb_contract   = sp_intern(&sp, p->kb_contract);
        pg_recs[i].wcag_contract = sp_intern(&sp, p->wcag_contract);
        pg_recs[i].prop_start    = pr_pos;
        pg_recs[i].prop_count    = p->prop_count;
        for (uint32_t j = 0u; j < p->prop_count; j++) {
            pr_recs[pr_pos].name    = sp_intern(&sp, p->props[j].name);
            pr_recs[pr_pos].type    = sp_intern(&sp, p->props[j].type);
            pr_recs[pr_pos].def_val = sp_intern(&sp, p->props[j].def_val);
            pr_recs[pr_pos].desc    = sp_intern(&sp, p->props[j].desc);
            pr_pos++;
        }
    }

    for (uint32_t i = 0u; i < cat_n; i++) {
        cat_recs[i].name     = sp_intern(&sp, cat[i].name);
        cat_recs[i].category = sp_intern(&sp, cat[i].category);
        cat_recs[i].page_idx = cat[i].page_idx;
        cat_recs[i].badge    = sp_intern(&sp, cat[i].badge);
        cat_recs[i].summary  = sp_intern(&sp, cat[i].summary);
        cat_recs[i].icon     = (uint32_t)cat[i].icon;
    }

    comp_blob_hdr_t hdr;
    memset(&hdr, 0, sizeof(hdr));
    uint32_t off = align4((uint32_t)sizeof(hdr));
    hdr.pages_off  = off; off += align4(SITE_COMP_COUNT * (uint32_t)sizeof(comp_page_rec_t));
    hdr.props_off  = off; off += align4(total_props * (uint32_t)sizeof(comp_prop_rec_t));
    hdr.cat_off    = off; off += align4(cat_n * (uint32_t)sizeof(comp_cat_rec_t));
    hdr.strtab_off = off;
    hdr.prop_count = total_props;
    hdr.cat_count  = cat_n;
    uint32_t raw_size = off + sp.size;

    uint8_t *raw = (uint8_t *)xcalloc(1u, raw_size);
    memcpy(raw,                  &hdr,     sizeof(hdr));
    memcpy(raw + hdr.pages_off,  pg_recs,  SITE_COMP_COUNT * sizeof(comp_page_rec_t));
    if (total_props > 0u) memcpy(raw + hdr.props_off, pr_recs, total_props * sizeof(comp_prop_rec_t));
    if (cat_n > 0u) memcpy(raw + hdr.cat_off, cat_recs, cat_n * sizeof(comp_cat_rec_t));
    memcpy(raw + hdr.strtab_off, sp.data,  sp.size);
    free(pg_recs); free(pr_recs); free(cat_recs); sp_free(&sp);

    uint8_t *zbuf = NULL;
    size_t zlen = 0u;
    bool ok = compress_and_verify(raw, raw_size, hdr.strtab_off, &zbuf, &zlen, "site_components");
    if (!ok) { free(raw); return false; }

    char path[512];
    snprintf(path, sizeof(path), "%s/site_components_blob_z.h", out_dir);
    FILE *fp = fopen(path, "wb");
    if (!fp) { free(raw); free(zbuf); return false; }

    fprintf(fp,
            "/* AUTO-GENERATED by bin/gen_site_data_blob — DO NOT EDIT BY HAND. */\n"
            "#ifndef IGNI_SITE_COMPONENTS_BLOB_Z_H\n"
            "#define IGNI_SITE_COMPONENTS_BLOB_Z_H\n\n"
            "#include <igni/core/ig_shader.h>\n"
            "#include <stdbool.h>\n"
            "#include <stddef.h>\n"
            "#include <stdint.h>\n"
            "#include <string.h>\n\n"
            "#define SITE_COMP_PROP_TOTAL    %uu\n"
            "#define SITE_COMP_BLOB_RAW_SIZE %uu\n\n",
            total_props ? total_props : 1u, raw_size);

    fputs("#if defined(__wasm__) && !defined(IG_SITE_BLOB_DEFLATE_WASM)\n", fp);
    emit_hex_array(fp, "k_site_comp_blob_raw", raw, raw_size);
    fputs("#else\n", fp);
    emit_hex_array(fp, "k_site_comp_blob_z", zbuf, zlen);
    fputs("#endif\n\n", fp);

    fputs(
        "typedef struct {\n"
        "    uint32_t pages_off, props_off, cat_off, strtab_off, prop_count, cat_count;\n"
        "} site_comp_blob_hdr_t;\n\n"
        "typedef struct {\n"
        "    uint32_t slug, category, title, short_label, subtitle, badge, overview;\n"
        "    uint32_t code_title, code_snippet, kb_contract, wcag_contract, prop_start, prop_count;\n"
        "} site_comp_page_rec_t;\n\n"
        "typedef struct {\n"
        "    uint32_t name, type, def_val, desc;\n"
        "} site_comp_prop_rec_t;\n\n"
        "typedef struct {\n"
        "    uint32_t name, category, page_idx, badge, summary, icon;\n"
        "} site_comp_cat_rec_t;\n\n"
        "#if !defined(__wasm__) || defined(IG_SITE_BLOB_DEFLATE_WASM)\n"
        "_Alignas(4) static unsigned char s_site_comp_raw[SITE_COMP_BLOB_RAW_SIZE];\n"
        "#endif\n"
        "static site_comp_page_t         s_site_comp_pages[SITE_COMP_COUNT];\n"
        "static site_comp_prop_t         s_site_comp_props[SITE_COMP_PROP_TOTAL];\n"
        "static site_comp_catalog_item_t s_site_comp_catalog[SITE_COMP_CATALOG_MAX];\n"
        "static uint32_t                 s_site_comp_cat_count;\n"
        "static bool                     s_site_comp_ready;\n\n"
        "static inline const char *site_comp_str_(const char *st, uint32_t st_len, uint32_t off) {\n"
        "    if (off == 0xFFFFFFFFu || off >= st_len) return NULL;\n"
        "    return st + off;\n"
        "}\n\n", fp);
    fputs(
        "static void site_comp_ensure_(void) {\n"
        "    if (s_site_comp_ready) return;\n"
        "#if defined(__wasm__) && !defined(IG_SITE_BLOB_DEFLATE_WASM)\n"
        "    const unsigned char *raw = k_site_comp_blob_raw;\n"
        "#else\n"
        "    unsigned char *raw = s_site_comp_raw;\n"
        "    size_t out_len = 0u;\n"
        "    if (!ig_inflate_raw(k_site_comp_blob_z, sizeof(k_site_comp_blob_z),\n"
        "                        raw, SITE_COMP_BLOB_RAW_SIZE, &out_len) ||\n"
        "        out_len != SITE_COMP_BLOB_RAW_SIZE) {\n"
        "        return;\n"
        "    }\n"
        "#endif\n"
        "    if (SITE_COMP_BLOB_RAW_SIZE < sizeof(site_comp_blob_hdr_t)) return;\n"
        "    site_comp_blob_hdr_t h;\n"
        "    memcpy(&h, raw, sizeof(h));\n"
        "    if (h.strtab_off >= SITE_COMP_BLOB_RAW_SIZE ||\n"
        "        h.pages_off > SITE_COMP_BLOB_RAW_SIZE - SITE_COMP_COUNT * sizeof(site_comp_page_rec_t) ||\n"
        "        (h.prop_count > 0u && h.props_off > SITE_COMP_BLOB_RAW_SIZE - h.prop_count * sizeof(site_comp_prop_rec_t)) ||\n"
        "        (h.cat_count > 0u && h.cat_off > SITE_COMP_BLOB_RAW_SIZE - h.cat_count * sizeof(site_comp_cat_rec_t))) {\n"
        "        return;\n"
        "    }\n"
        "    const char *st = (const char *)(raw + h.strtab_off);\n"
        "    uint32_t st_len = SITE_COMP_BLOB_RAW_SIZE - h.strtab_off;\n", fp);
    fputs(
        "    for (uint32_t i = 0u; i < h.prop_count && i < SITE_COMP_PROP_TOTAL; i++) {\n"
        "        site_comp_prop_rec_t pr;\n"
        "        memcpy(&pr, raw + h.props_off + i * sizeof(pr), sizeof(pr));\n"
        "        s_site_comp_props[i].name    = site_comp_str_(st, st_len, pr.name);\n"
        "        s_site_comp_props[i].type    = site_comp_str_(st, st_len, pr.type);\n"
        "        s_site_comp_props[i].def_val = site_comp_str_(st, st_len, pr.def_val);\n"
        "        s_site_comp_props[i].desc    = site_comp_str_(st, st_len, pr.desc);\n"
        "    }\n"
        "    for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {\n"
        "        site_comp_page_rec_t pg;\n"
        "        memcpy(&pg, raw + h.pages_off + i * sizeof(pg), sizeof(pg));\n"
        "        site_comp_page_t *p = &s_site_comp_pages[i];\n"
        "        p->slug          = site_comp_str_(st, st_len, pg.slug);\n"
        "        p->category      = site_comp_str_(st, st_len, pg.category);\n"
        "        p->title         = site_comp_str_(st, st_len, pg.title);\n"
        "        p->short_label   = site_comp_str_(st, st_len, pg.short_label);\n"
        "        p->subtitle      = site_comp_str_(st, st_len, pg.subtitle);\n"
        "        p->badge         = site_comp_str_(st, st_len, pg.badge);\n"
        "        p->overview      = site_comp_str_(st, st_len, pg.overview);\n"
        "        p->code_title    = site_comp_str_(st, st_len, pg.code_title);\n"
        "        p->code_snippet  = site_comp_str_(st, st_len, pg.code_snippet);\n"
        "        p->kb_contract   = site_comp_str_(st, st_len, pg.kb_contract);\n"
        "        p->wcag_contract = site_comp_str_(st, st_len, pg.wcag_contract);\n"
        "        uint32_t pcnt    = (pg.prop_start < SITE_COMP_PROP_TOTAL) ? pg.prop_count : 0u;\n"
        "        if (pg.prop_start + pcnt > SITE_COMP_PROP_TOTAL) pcnt = SITE_COMP_PROP_TOTAL - pg.prop_start;\n"
        "        p->props         = (pcnt > 0u) ? &s_site_comp_props[pg.prop_start] : NULL;\n"
        "        p->prop_count    = pcnt;\n"
        "    }\n"
        "    uint32_t cat_n = (h.cat_count <= SITE_COMP_CATALOG_MAX) ? h.cat_count : SITE_COMP_CATALOG_MAX;\n"
        "    for (uint32_t i = 0u; i < cat_n; i++) {\n"
        "        site_comp_cat_rec_t ct;\n"
        "        memcpy(&ct, raw + h.cat_off + i * sizeof(ct), sizeof(ct));\n"
        "        site_comp_catalog_item_t *c = &s_site_comp_catalog[i];\n"
        "        c->name     = site_comp_str_(st, st_len, ct.name);\n"
        "        c->category = site_comp_str_(st, st_len, ct.category);\n"
        "        c->page_idx = ct.page_idx;\n"
        "        c->badge    = site_comp_str_(st, st_len, ct.badge);\n"
        "        c->summary  = site_comp_str_(st, st_len, ct.summary);\n"
        "        c->icon     = (ig_icon_t)ct.icon;\n"
        "    }\n"
        "    s_site_comp_cat_count = cat_n;\n"
        "    s_site_comp_ready = true;\n"
        "}\n\n"
        "static inline const site_comp_page_t *site_get_comp_page(uint32_t idx) {\n"
        "    site_comp_ensure_();\n"
        "    if (idx >= SITE_COMP_COUNT) idx = 0u;\n"
        "    return &s_site_comp_pages[idx];\n"
        "}\n\n"
        "static inline const site_comp_catalog_item_t *site_get_comp_catalog(uint32_t *out_count) {\n"
        "    site_comp_ensure_();\n"
        "    if (out_count) *out_count = s_site_comp_cat_count;\n"
        "    return s_site_comp_catalog;\n"
        "}\n\n"
        "#endif /* IGNI_SITE_COMPONENTS_BLOB_Z_H */\n", fp);
    fclose(fp);
    printf("gen_site_data_blob: comps (%u pages, %u props, %u catalog) -> %u B raw -> %zu B DEFLATE (%.1f%%)\n",
           (unsigned)SITE_COMP_COUNT, total_props, cat_n, raw_size, zlen, 100.0 * (double)zlen / (double)raw_size);
    free(raw);
    free(zbuf);
    return true;
}

/* ==================== 4. Studio C11 Templates Blob ==================== */

typedef struct {
    uint32_t recs_off;
    uint32_t strtab_off;
    uint32_t count;
} studio_blob_hdr_t;

typedef struct {
    uint32_t id;
    uint32_t name;
    uint32_t short_name;
    uint32_t tagline;
    uint32_t source;
} studio_tmpl_rec_t;

static bool emit_studio_blob(const char *out_dir) {
    strpool_t sp;
    sp_init(&sp);

    studio_tmpl_rec_t *recs = (studio_tmpl_rec_t *)xcalloc(SITE_STUDIO_TEMPLATE_COUNT, sizeof(*recs));
    for (uint32_t i = 0u; i < SITE_STUDIO_TEMPLATE_COUNT; i++) {
        const site_studio_template_t *t = site_get_studio_template(i);
        recs[i].id         = sp_intern(&sp, t->id);
        recs[i].name       = sp_intern(&sp, t->name);
        recs[i].short_name = sp_intern(&sp, t->short_name);
        recs[i].tagline    = sp_intern(&sp, t->tagline);
        recs[i].source     = sp_intern(&sp, t->source);
    }

    studio_blob_hdr_t hdr;
    memset(&hdr, 0, sizeof(hdr));
    uint32_t off = align4((uint32_t)sizeof(hdr));
    hdr.recs_off   = off; off += align4(SITE_STUDIO_TEMPLATE_COUNT * (uint32_t)sizeof(studio_tmpl_rec_t));
    hdr.strtab_off = off;
    hdr.count      = SITE_STUDIO_TEMPLATE_COUNT;
    uint32_t raw_size = off + sp.size;

    uint8_t *raw = (uint8_t *)xcalloc(1u, raw_size);
    memcpy(raw,                  &hdr,   sizeof(hdr));
    memcpy(raw + hdr.recs_off,   recs,   SITE_STUDIO_TEMPLATE_COUNT * sizeof(studio_tmpl_rec_t));
    memcpy(raw + hdr.strtab_off, sp.data, sp.size);
    free(recs); sp_free(&sp);

    uint8_t *zbuf = NULL;
    size_t zlen = 0u;
    bool ok = compress_and_verify(raw, raw_size, hdr.strtab_off, &zbuf, &zlen, "site_studio");
    if (!ok) { free(raw); return false; }

    char path[512];
    snprintf(path, sizeof(path), "%s/site_studio_blob_z.h", out_dir);
    FILE *fp = fopen(path, "wb");
    if (!fp) { free(raw); free(zbuf); return false; }

    fprintf(fp,
            "/* AUTO-GENERATED by bin/gen_site_data_blob — DO NOT EDIT BY HAND. */\n"
            "#ifndef IGNI_SITE_STUDIO_BLOB_Z_H\n"
            "#define IGNI_SITE_STUDIO_BLOB_Z_H\n\n"
            "#include <igni/core/ig_shader.h>\n"
            "#include <stdbool.h>\n"
            "#include <stddef.h>\n"
            "#include <stdint.h>\n"
            "#include <string.h>\n\n"
            "#define SITE_STUDIO_TEMPLATE_COUNT %uu\n"
            "#define SITE_STUDIO_BLOB_RAW_SIZE  %uu\n\n"
            "typedef struct {\n"
            "    const char *id;\n"
            "    const char *name;\n"
            "    const char *short_name;\n"
            "    const char *tagline;\n"
            "    const char *source;\n"
            "} site_studio_template_t;\n\n",
            (unsigned)SITE_STUDIO_TEMPLATE_COUNT, raw_size);

    fputs("#if defined(__wasm__) && !defined(IG_SITE_BLOB_DEFLATE_WASM)\n", fp);
    emit_hex_array(fp, "k_site_studio_blob_raw", raw, raw_size);
    fputs("#else\n", fp);
    emit_hex_array(fp, "k_site_studio_blob_z", zbuf, zlen);
    fputs("#endif\n\n", fp);

    fputs(
        "typedef struct {\n"
        "    uint32_t recs_off, strtab_off, count;\n"
        "} site_studio_blob_hdr_t;\n\n"
        "typedef struct {\n"
        "    uint32_t id, name, short_name, tagline, source;\n"
        "} site_studio_tmpl_rec_t;\n\n"
        "#if !defined(__wasm__) || defined(IG_SITE_BLOB_DEFLATE_WASM)\n"
        "_Alignas(4) static unsigned char s_site_studio_raw[SITE_STUDIO_BLOB_RAW_SIZE];\n"
        "#endif\n"
        "static site_studio_template_t s_site_studio_tmpls[SITE_STUDIO_TEMPLATE_COUNT];\n"
        "static bool                   s_site_studio_ready;\n\n"
        "static inline const char *site_studio_str_(const char *st, uint32_t st_len, uint32_t off) {\n"
        "    if (off == 0xFFFFFFFFu || off >= st_len) return NULL;\n"
        "    return st + off;\n"
        "}\n\n"
        "static void site_studio_ensure_(void) {\n"
        "    if (s_site_studio_ready) return;\n"
        "#if defined(__wasm__) && !defined(IG_SITE_BLOB_DEFLATE_WASM)\n"
        "    const unsigned char *raw = k_site_studio_blob_raw;\n"
        "#else\n"
        "    unsigned char *raw = s_site_studio_raw;\n"
        "    size_t out_len = 0u;\n"
        "    if (!ig_inflate_raw(k_site_studio_blob_z, sizeof(k_site_studio_blob_z),\n"
        "                        raw, SITE_STUDIO_BLOB_RAW_SIZE, &out_len) ||\n"
        "        out_len != SITE_STUDIO_BLOB_RAW_SIZE) {\n"
        "        return;\n"
        "    }\n"
        "#endif\n"
        "    if (SITE_STUDIO_BLOB_RAW_SIZE < sizeof(site_studio_blob_hdr_t)) return;\n"
        "    site_studio_blob_hdr_t h;\n"
        "    memcpy(&h, raw, sizeof(h));\n"
        "    if (h.strtab_off >= SITE_STUDIO_BLOB_RAW_SIZE ||\n"
        "        h.recs_off > SITE_STUDIO_BLOB_RAW_SIZE - SITE_STUDIO_TEMPLATE_COUNT * sizeof(site_studio_tmpl_rec_t)) {\n"
        "        return;\n"
        "    }\n"
        "    const char *st = (const char *)(raw + h.strtab_off);\n"
        "    uint32_t st_len = SITE_STUDIO_BLOB_RAW_SIZE - h.strtab_off;\n"
        "    for (uint32_t i = 0u; i < SITE_STUDIO_TEMPLATE_COUNT; i++) {\n"
        "        site_studio_tmpl_rec_t r;\n"
        "        memcpy(&r, raw + h.recs_off + i * sizeof(r), sizeof(r));\n"
        "        s_site_studio_tmpls[i].id         = site_studio_str_(st, st_len, r.id);\n"
        "        s_site_studio_tmpls[i].name       = site_studio_str_(st, st_len, r.name);\n"
        "        s_site_studio_tmpls[i].short_name = site_studio_str_(st, st_len, r.short_name);\n"
        "        s_site_studio_tmpls[i].tagline    = site_studio_str_(st, st_len, r.tagline);\n"
        "        s_site_studio_tmpls[i].source     = site_studio_str_(st, st_len, r.source);\n"
        "    }\n"
        "    s_site_studio_ready = true;\n"
        "}\n\n"
        "static inline const site_studio_template_t *site_get_studio_template(uint32_t idx) {\n"
        "    site_studio_ensure_();\n"
        "    if (idx >= SITE_STUDIO_TEMPLATE_COUNT) idx = 0u;\n"
        "    return &s_site_studio_tmpls[idx];\n"
        "}\n\n"
        "#endif /* IGNI_SITE_STUDIO_BLOB_Z_H */\n", fp);
    fclose(fp);
    printf("gen_site_data_blob: studio (%u templates) -> %u B raw -> %zu B DEFLATE (%.1f%%)\n",
           (unsigned)SITE_STUDIO_TEMPLATE_COUNT, raw_size, zlen, 100.0 * (double)zlen / (double)raw_size);
    free(raw);
    free(zbuf);
    return true;
}

typedef struct {
    uint32_t prompt_or_reply;
    uint32_t tool_label;
    uint32_t code_title;
    uint32_t code_src;
    uint32_t action;
} sd_step_rec_t;

typedef struct {
    uint32_t      id;
    uint32_t      label;
    uint32_t      user_prompt;
    uint32_t      summary;
    uint32_t      step_count;
    sd_step_rec_t steps[STUDIO_MAX_STEPS];
} sd_sess_rec_t;

typedef struct {
    uint32_t srcs_off;
    uint32_t sess_off;
    uint32_t strtab_off;
} sd_blob_hdr_t;

static bool emit_studio_demos_blob(const char *out_dir) {
    strpool_t sp;
    sp_init(&sp);

    const char *const srcs[8] = {
        k_studio_build_buggy,
        k_studio_build_clean,
        k_studio_ab_live,
        k_studio_ab_baked_orig,
        k_studio_ab_baked_a,
        k_studio_ab_baked_b,
        k_studio_pins_before,
        k_studio_pins_after,
    };
    uint32_t src_offs[8];
    for (uint32_t i = 0u; i < 8u; i++) src_offs[i] = sp_intern(&sp, srcs[i]);

    sd_sess_rec_t srs[STUDIO_SESSION_COUNT];
    memset(srs, 0, sizeof(srs));
    for (uint32_t i = 0u; i < STUDIO_SESSION_COUNT; i++) {
        const studio_session_spec_t *ss = studio_get_session(i);
        srs[i].id          = (uint32_t)ss->id;
        srs[i].label       = sp_intern(&sp, ss->label);
        srs[i].user_prompt = sp_intern(&sp, ss->user_prompt);
        srs[i].summary     = sp_intern(&sp, ss->summary);
        srs[i].step_count  = ss->step_count;
        for (uint32_t k = 0u; k < STUDIO_MAX_STEPS; k++) {
            srs[i].steps[k].prompt_or_reply = sp_intern(&sp, ss->steps[k].prompt_or_reply);
            srs[i].steps[k].tool_label      = sp_intern(&sp, ss->steps[k].tool_label);
            srs[i].steps[k].code_title      = sp_intern(&sp, ss->steps[k].code_title);
            srs[i].steps[k].code_src        = sp_intern(&sp, ss->steps[k].code_src);
            srs[i].steps[k].action          = (uint32_t)ss->steps[k].action;
        }
    }

    sd_blob_hdr_t hdr;
    uint32_t off = align4((uint32_t)sizeof(hdr));
    hdr.srcs_off   = off; off += align4((uint32_t)sizeof(src_offs));
    hdr.sess_off   = off; off += align4((uint32_t)sizeof(srs));
    hdr.strtab_off = off;
    uint32_t raw_size = off + sp.size;

    uint8_t *raw = (uint8_t *)xcalloc(1u, raw_size);
    memcpy(raw,                  &hdr,     sizeof(hdr));
    memcpy(raw + hdr.srcs_off,   src_offs, sizeof(src_offs));
    memcpy(raw + hdr.sess_off,   srs,      sizeof(srs));
    memcpy(raw + hdr.strtab_off, sp.data,  sp.size);
    sp_free(&sp);

    uint8_t *zbuf = NULL;
    size_t zlen = 0u;
    bool ok = compress_and_verify(raw, raw_size, hdr.strtab_off, &zbuf, &zlen, "site_studio_demos");
    if (!ok) { free(raw); return false; }

    char path[512];
    snprintf(path, sizeof(path), "%s/site_studio_demos_blob_z.h", out_dir);
    FILE *fp = fopen(path, "wb");
    if (!fp) { free(raw); free(zbuf); return false; }

    fprintf(fp,
            "/* AUTO-GENERATED by bin/gen_site_data_blob — DO NOT EDIT BY HAND. */\n"
            "#ifndef IGNI_SITE_STUDIO_DEMOS_BLOB_Z_H\n"
            "#define IGNI_SITE_STUDIO_DEMOS_BLOB_Z_H\n\n"
            "#include <igni/core/ig_shader.h>\n"
            "#include <stdbool.h>\n"
            "#include <stddef.h>\n"
            "#include <stdint.h>\n"
            "#include <string.h>\n\n"
            "#define STUDIO_SESSION_COUNT 3u\n"
            "#define STUDIO_GUIDED_COUNT  3u\n"
            "#define STUDIO_MAX_STEPS     4u\n"
            "#define SITE_STUDIO_DEMOS_RAW_SIZE %uu\n\n"
            "typedef enum {\n"
            "    STUDIO_SESS_BUILD_AUDIT = 0, STUDIO_SESS_AB_REVIEW = 1,\n"
            "    STUDIO_SESS_REVIEW_PINS = 2\n"
            "} studio_session_id_t;\n\n"
            "typedef enum {\n"
            "    STUDIO_ACT_NONE = 0, STUDIO_ACT_COMPILE_AND_AUDIT_XS,\n"
            "    STUDIO_ACT_COMPILE_FIX_AT_XS, STUDIO_ACT_RESTORE_FULL_BP,\n"
            "    STUDIO_ACT_COMPILE_AB_OPEN_REVIEW, STUDIO_ACT_AB_SELECT_A,\n"
            "    STUDIO_ACT_AB_SELECT_B, STUDIO_ACT_COMPILE_AND_DROP_PINS,\n"
            "    STUDIO_ACT_COMPILE_PINS_FIX_XS, STUDIO_ACT_COMPILE_CUSTOM_CLEAN,\n"
            "    STUDIO_ACT_COMPILE_AUTOFIX_FULL\n"
            "} studio_step_action_t;\n\n"
            "typedef struct {\n"
            "    const char *prompt_or_reply, *tool_label, *code_title, *code_src;\n"
            "    studio_step_action_t action;\n"
            "} studio_guided_step_t;\n\n"
            "typedef struct {\n"
            "    studio_session_id_t id;\n"
            "    const char *label, *user_prompt, *summary;\n"
            "    uint32_t step_count;\n"
            "    studio_guided_step_t steps[STUDIO_MAX_STEPS];\n"
            "} studio_session_spec_t;\n\n"
            "static const char *const k_studio_thread_labels[STUDIO_SESSION_COUNT] = {\n"
            "    \"Build & Audit (Demo)\", \"A/B Review (Demo)\", \"Review Pins (Demo)\"\n"
            "};\n\n", raw_size);

    fputs("#if defined(__wasm__) && !defined(IG_SITE_BLOB_DEFLATE_WASM)\n", fp);
    emit_hex_array(fp, "k_site_sd_blob_raw", raw, raw_size);
    fputs("#else\n", fp);
    emit_hex_array(fp, "k_site_sd_blob_z", zbuf, zlen);
    fputs("#endif\n\n", fp);

    fputs(
        "typedef struct { uint32_t prompt_or_reply, tool_label, code_title, code_src, action; } sd_step_rec_t;\n"
        "typedef struct { uint32_t id, label, user_prompt, summary, step_count; sd_step_rec_t steps[STUDIO_MAX_STEPS]; } sd_sess_rec_t;\n"
        "typedef struct { uint32_t srcs_off, sess_off, strtab_off; } sd_blob_hdr_t;\n\n"
        "#if !defined(__wasm__) || defined(IG_SITE_BLOB_DEFLATE_WASM)\n"
        "_Alignas(4) static unsigned char s_sd_raw[SITE_STUDIO_DEMOS_RAW_SIZE];\n"
        "#endif\n"
        "static const char           *s_sd_srcs[8];\n"
        "static studio_session_spec_t s_sd_sess[STUDIO_SESSION_COUNT];\n"
        "static bool                  s_sd_ready;\n\n"
        "static inline const char *sd_str_(const char *st, uint32_t st_len, uint32_t off) {\n"
        "    return (off == 0xFFFFFFFFu || off >= st_len) ? NULL : (st + off);\n"
        "}\n\n"
        "static void sd_ensure_(void) {\n"
        "    if (s_sd_ready) return;\n"
        "#if defined(__wasm__) && !defined(IG_SITE_BLOB_DEFLATE_WASM)\n"
        "    const unsigned char *raw = k_site_sd_blob_raw;\n"
        "#else\n"
        "    unsigned char *raw = s_sd_raw;\n"
        "    size_t out_len = 0u;\n"
        "    if (!ig_inflate_raw(k_site_sd_blob_z, sizeof(k_site_sd_blob_z),\n"
        "                        raw, SITE_STUDIO_DEMOS_RAW_SIZE, &out_len) ||\n"
        "        out_len != SITE_STUDIO_DEMOS_RAW_SIZE) return;\n"
        "#endif\n"
        "    sd_blob_hdr_t h;\n"
        "    memcpy(&h, raw, sizeof(h));\n"
        "    const char *st = (const char *)(raw + h.strtab_off);\n"
        "    uint32_t st_len = SITE_STUDIO_DEMOS_RAW_SIZE - h.strtab_off;\n"
        "    uint32_t so[8];\n"
        "    memcpy(so, raw + h.srcs_off, sizeof(so));\n"
        "    for (uint32_t i = 0u; i < 8u; i++) s_sd_srcs[i] = sd_str_(st, st_len, so[i]);\n"
        "    for (uint32_t i = 0u; i < STUDIO_SESSION_COUNT; i++) {\n"
        "        sd_sess_rec_t r;\n"
        "        memcpy(&r, raw + h.sess_off + i * sizeof(r), sizeof(r));\n"
        "        s_sd_sess[i].id          = (studio_session_id_t)r.id;\n"
        "        s_sd_sess[i].label       = sd_str_(st, st_len, r.label);\n"
        "        s_sd_sess[i].user_prompt = sd_str_(st, st_len, r.user_prompt);\n"
        "        s_sd_sess[i].summary     = sd_str_(st, st_len, r.summary);\n"
        "        s_sd_sess[i].step_count  = r.step_count;\n"
        "        for (uint32_t k = 0u; k < STUDIO_MAX_STEPS; k++) {\n"
        "            s_sd_sess[i].steps[k].prompt_or_reply = sd_str_(st, st_len, r.steps[k].prompt_or_reply);\n"
        "            s_sd_sess[i].steps[k].tool_label      = sd_str_(st, st_len, r.steps[k].tool_label);\n"
        "            s_sd_sess[i].steps[k].code_title      = sd_str_(st, st_len, r.steps[k].code_title);\n"
        "            s_sd_sess[i].steps[k].code_src        = sd_str_(st, st_len, r.steps[k].code_src);\n"
        "            s_sd_sess[i].steps[k].action          = (studio_step_action_t)r.steps[k].action;\n"
        "        }\n"
        "    }\n"
        "    s_sd_ready = true;\n"
        "}\n\n"
        "static inline const char *site_studio_demo_src_(uint32_t idx) {\n"
        "    sd_ensure_(); return (idx < 8u && s_sd_srcs[idx]) ? s_sd_srcs[idx] : \"\";\n"
        "}\n"
        "#define k_studio_build_buggy    site_studio_demo_src_(0u)\n"
        "#define k_studio_build_clean    site_studio_demo_src_(1u)\n"
        "#define k_studio_ab_live        site_studio_demo_src_(2u)\n"
        "#define k_studio_ab_baked_orig  site_studio_demo_src_(3u)\n"
        "#define k_studio_ab_baked_a     site_studio_demo_src_(4u)\n"
        "#define k_studio_ab_baked_b     site_studio_demo_src_(5u)\n"
        "#define k_studio_pins_before    site_studio_demo_src_(6u)\n"
        "#define k_studio_pins_after     site_studio_demo_src_(7u)\n\n"
        "static inline const studio_session_spec_t *studio_get_session(uint32_t idx) {\n"
        "    sd_ensure_(); return &s_sd_sess[idx < STUDIO_SESSION_COUNT ? idx : 0u];\n"
        "}\n"
        "static inline const char *studio_ab_baked_code(int32_t opt_idx) {\n"
        "    if (opt_idx == 1) return k_studio_ab_baked_a;\n"
        "    if (opt_idx == 2) return k_studio_ab_baked_b;\n"
        "    return k_studio_ab_baked_orig;\n"
        "}\n\n"
        "#endif /* IGNI_SITE_STUDIO_DEMOS_BLOB_Z_H */\n", fp);
    fclose(fp);
    printf("gen_site_data_blob: studio_demos (3 sessions, 8 C11 sources) -> %u B raw -> %zu B DEFLATE (%.1f%%)\n",
           raw_size, zlen, 100.0 * (double)zlen / (double)raw_size);
    free(raw);
    free(zbuf);
    return true;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <out_dir>\n", argv[0]);
        return 2;
    }
    const char *out_dir = argv[1];
    (void)k_site_ex_meta;
    for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
        if (strcmp(k_site_doc_meta[i].slug, site_get_doc_page(i)->slug) != 0) {
            fprintf(stderr, "ERROR: gen_site_data_blob doc slug mismatch at %u: meta='%s' data='%s'\n",
                    (unsigned)i, k_site_doc_meta[i].slug, site_get_doc_page(i)->slug);
            return 1;
        }
    }
    for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {
        if (strcmp(k_site_comp_meta[i].slug, site_get_comp_page(i)->slug) != 0) {
            fprintf(stderr, "ERROR: gen_site_data_blob comp slug mismatch at %u: meta='%s' data='%s'\n",
                    (unsigned)i, k_site_comp_meta[i].slug, site_get_comp_page(i)->slug);
            return 1;
        }
    }
    if (!emit_docs_blob(out_dir))         return 1;
    if (!emit_api_blob(out_dir))          return 1;
    if (!emit_components_blob(out_dir))   return 1;
    if (!emit_studio_blob(out_dir))       return 1;
    if (!emit_studio_demos_blob(out_dir)) return 1;
    return 0;
}
