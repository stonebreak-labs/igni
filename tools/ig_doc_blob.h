/*
 * tools/ig_doc_blob.h — Flat Offset-Indexed POD Binary Format for Offline `igni doc`
 *
 * Shared between the build-time packer (tools/gen_doc_blob.c) and runtime reader
 * (tools/igni_doc.c). All strings live in one deduplicated NUL-terminated pool
 * addressed by uint32_t byte offsets (0xFFFFFFFFu = NULL), eliminating 58+ KB of
 * .data.rel.ro pointer tables and relocations in static bin/musl/igni.
 */
#ifndef IG_DOC_BLOB_H
#define IG_DOC_BLOB_H

#include <stdint.h>

#define IG_DOC_BLOB_MAGIC   0x49444F43u /* "IDOC" */
#define IG_DOC_BLOB_VERSION 4u
#define IG_DOC_STR_NULL     0xFFFFFFFFu

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t doc_count;
    uint32_t comp_page_count;
    uint32_t comp_prop_count;
    uint32_t comp_cat_count;
    uint32_t api_sym_count;
    uint32_t api_param_count;
    uint32_t init_tmpl_count;
    uint32_t type_count;
    uint32_t docs_off;
    uint32_t comp_pages_off;
    uint32_t comp_props_off;
    uint32_t comp_cat_off;
    uint32_t api_syms_off;
    uint32_t api_params_off;
    uint32_t init_tmpls_off;
    uint32_t types_off;
    uint32_t strtab_off;
    uint32_t strtab_size;
} ig_doc_blob_hdr_t;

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
} ig_doc_rec_t;

typedef struct {
    uint32_t name;
    uint32_t type;
    uint32_t def_val;
    uint32_t desc;
} ig_comp_prop_rec_t;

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
} ig_comp_page_rec_t;

typedef struct {
    uint32_t name;
    uint32_t category;
    uint32_t page_idx;
    uint32_t badge;
    uint32_t summary;
    uint32_t icon;
} ig_comp_cat_rec_t;

typedef struct {
    uint32_t name;
    uint32_t type;
    uint32_t desc;
} ig_api_param_rec_t;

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
} ig_api_sym_rec_t;

typedef struct {
    uint32_t name_kind; /* low 30 bits = name strtab off, top 2 bits = kind (0=struct,1=enum,2=callback) */
    uint32_t payload;   /* "<header>\n<sig_or_members>" packed string */
} ig_type_rec_t;

#endif /* IG_DOC_BLOB_H */
