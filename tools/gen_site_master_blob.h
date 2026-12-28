/*
 * tools/gen_site_master_blob.h — Unified Native (#ifndef __wasm__) Master DEFLATE Packer
 *
 * Packs all 6 Flagship Site static tables (docs, api, components, studio templates,
 * studio guided demos, and static prose/code copy) against ONE shared suffix-deduplicated
 * string pool into ONE RFC 1951 DEFLATE stream for native builds (`bin/igni-site` &
 * `flagship_site_mod.so`), while keeping `#ifdef __wasm__` per-chunk streams 100% isolated.
 */
#ifndef IGNI_GEN_SITE_MASTER_BLOB_H
#define IGNI_GEN_SITE_MASTER_BLOB_H

typedef struct {
    uint32_t docs_off, guides_off, steps_off, step_count;
    uint32_t api_syms_off, api_params_off, api_param_count;
    uint32_t comp_pages_off, comp_props_off, comp_cat_off, comp_prop_count, comp_cat_count;
    uint32_t studio_recs_off;
    uint32_t sd_srcs_off, sd_sess_off;
    uint32_t copy_offs_off;
    uint32_t strtab_off;
} site_master_hdr_t;

static bool emit_native_master_blob(const char *out_dir) {
    uint32_t total_steps = 0u;
    for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
        total_steps += site_get_doc_guide(i)->step_count;
    }
    uint32_t total_params = 0u;
    for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
        total_params += k_site_api_syms[i].param_count;
    }
    uint32_t cat_n = 0u;
    const site_comp_catalog_item_t *cat = site_get_comp_catalog(&cat_n);
    uint32_t total_props = 0u;
    for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {
        total_props += site_get_comp_page(i)->prop_count;
    }

    strpool_t sp;
    sp_init(&sp);

    /* 1. Docs + Guides */
    docs_page_rec_t  *d_recs = (docs_page_rec_t *)xcalloc(SITE_DOC_COUNT, sizeof(*d_recs));
    docs_guide_rec_t *g_recs = (docs_guide_rec_t *)xcalloc(SITE_DOC_COUNT, sizeof(*g_recs));
    docs_step_rec_t  *s_recs = (docs_step_rec_t *)xcalloc(total_steps ? total_steps : 1u, sizeof(*s_recs));
    uint32_t s_pos = 0u;
    for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
        const site_doc_page_t *p = site_get_doc_page(i);
        ig_sp_bind(&sp, &d_recs[i].slug,         p->slug,         IG_SP_DOM_META);
        ig_sp_bind(&sp, &d_recs[i].section,      p->section,      IG_SP_DOM_META);
        ig_sp_bind(&sp, &d_recs[i].title,        p->title,        IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &d_recs[i].subtitle,     p->subtitle,     IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &d_recs[i].badge,        p->badge,        IG_SP_DOM_META);
        ig_sp_bind(&sp, &d_recs[i].lead,         p->lead,         IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &d_recs[i].body_a,       p->body_a,       IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &d_recs[i].heading_b,    p->heading_b,    IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &d_recs[i].body_b,       p->body_b,       IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &d_recs[i].code_title,   p->code_title,   IG_SP_DOM_META);
        ig_sp_bind(&sp, &d_recs[i].code_snippet, p->code_snippet, IG_SP_DOM_CODE);
        ig_sp_bind(&sp, &d_recs[i].demo_title,   p->demo_title,   IG_SP_DOM_META);
        ig_sp_bind(&sp, &d_recs[i].demo_caption, p->demo_caption, IG_SP_DOM_PROSE);

        const site_doc_guide_t *g = site_get_doc_guide(i);
        ig_sp_bind(&sp, &g_recs[i].chapter_num,   g->chapter_num,   IG_SP_DOM_META);
        ig_sp_bind(&sp, &g_recs[i].sidebar_label, g->sidebar_label, IG_SP_DOM_META);
        ig_sp_bind(&sp, &g_recs[i].shell_cmd,     g->shell_cmd,     IG_SP_DOM_CODE);
        ig_sp_bind(&sp, &g_recs[i].shell_desc,    g->shell_desc,    IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &g_recs[i].steps_heading, g->steps_heading, IG_SP_DOM_PROSE);
        g_recs[i].step_start = s_pos;
        g_recs[i].step_count = g->step_count;
        ig_sp_bind(&sp, &g_recs[i].gotcha_title,  g->gotcha_title,  IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &g_recs[i].gotcha_body,   g->gotcha_body,   IG_SP_DOM_PROSE);
        for (uint32_t j = 0u; j < g->step_count; j++) {
            ig_sp_bind(&sp, &s_recs[s_pos].num,        g->steps[j].num,        IG_SP_DOM_META);
            ig_sp_bind(&sp, &s_recs[s_pos].title,      g->steps[j].title,      IG_SP_DOM_PROSE);
            ig_sp_bind(&sp, &s_recs[s_pos].body,       g->steps[j].body,       IG_SP_DOM_PROSE);
            ig_sp_bind(&sp, &s_recs[s_pos].shell_cmd,  g->steps[j].shell_cmd,  IG_SP_DOM_CODE);
            ig_sp_bind(&sp, &s_recs[s_pos].code_title, g->steps[j].code_title, IG_SP_DOM_META);
            ig_sp_bind(&sp, &s_recs[s_pos].code,       g->steps[j].code,       IG_SP_DOM_CODE);
            s_pos++;
        }
    }

    /* 2. API Reference */
    api_sym_rec_t   *api_s = (api_sym_rec_t *)xcalloc(SITE_API_SYM_COUNT, sizeof(*api_s));
    api_param_rec_t *api_p = (api_param_rec_t *)xcalloc(total_params ? total_params : 1u, sizeof(*api_p));
    uint32_t p_pos = 0u;
    for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
        const site_api_sym_t *s = &k_site_api_syms[i];
        ig_sp_bind(&sp, &api_s[i].name,         s->name,         IG_SP_DOM_IDENT);
        ig_sp_bind(&sp, &api_s[i].category,     s->category,     IG_SP_DOM_META);
        ig_sp_bind(&sp, &api_s[i].header,       s->header,       IG_SP_DOM_META);
        ig_sp_bind(&sp, &api_s[i].chapter_slug, s->chapter_slug, IG_SP_DOM_META);
        ig_sp_bind(&sp, &api_s[i].signature,    s->signature,    IG_SP_DOM_SIG);
        ig_sp_bind(&sp, &api_s[i].summary,      s->summary,      IG_SP_DOM_PROSE);
        api_s[i].param_start = p_pos;
        api_s[i].related[0]  = s->related[0];
        api_s[i].related[1]  = s->related[1];
        api_s[i].related[2]  = s->related[2];
        api_s[i].kind        = (uint8_t)s->kind;
        api_s[i].param_count = s->param_count;
        for (uint8_t j = 0u; j < s->param_count; j++) {
            ig_sp_bind(&sp, &api_p[p_pos].name, s->params[j].name, IG_SP_DOM_IDENT);
            ig_sp_bind(&sp, &api_p[p_pos].type, s->params[j].type, IG_SP_DOM_IDENT);
            ig_sp_bind(&sp, &api_p[p_pos].desc, s->params[j].desc, IG_SP_DOM_PROSE);
            p_pos++;
        }
    }

    /* 3. Component Wiki + Catalog */
    comp_page_rec_t *pg_recs  = (comp_page_rec_t *)xcalloc(SITE_COMP_COUNT, sizeof(*pg_recs));
    comp_prop_rec_t *pr_recs  = (comp_prop_rec_t *)xcalloc(total_props ? total_props : 1u, sizeof(*pr_recs));
    comp_cat_rec_t  *cat_recs = (comp_cat_rec_t *)xcalloc(cat_n ? cat_n : 1u, sizeof(*cat_recs));
    uint32_t pr_pos = 0u;
    for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {
        const site_comp_page_t *p = site_get_comp_page(i);
        ig_sp_bind(&sp, &pg_recs[i].slug,          p->slug,          IG_SP_DOM_META);
        ig_sp_bind(&sp, &pg_recs[i].category,      p->category,      IG_SP_DOM_META);
        ig_sp_bind(&sp, &pg_recs[i].title,         p->title,         IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &pg_recs[i].short_label,   p->short_label,   IG_SP_DOM_META);
        ig_sp_bind(&sp, &pg_recs[i].subtitle,      p->subtitle,      IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &pg_recs[i].badge,         p->badge,         IG_SP_DOM_META);
        ig_sp_bind(&sp, &pg_recs[i].overview,      p->overview,      IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &pg_recs[i].code_title,    p->code_title,    IG_SP_DOM_META);
        ig_sp_bind(&sp, &pg_recs[i].code_snippet,  p->code_snippet,  IG_SP_DOM_CODE);
        ig_sp_bind(&sp, &pg_recs[i].kb_contract,   p->kb_contract,   IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &pg_recs[i].wcag_contract, p->wcag_contract, IG_SP_DOM_PROSE);
        pg_recs[i].prop_start = pr_pos;
        pg_recs[i].prop_count = p->prop_count;
        for (uint32_t j = 0u; j < p->prop_count; j++) {
            ig_sp_bind(&sp, &pr_recs[pr_pos].name,    p->props[j].name,    IG_SP_DOM_IDENT);
            ig_sp_bind(&sp, &pr_recs[pr_pos].type,    p->props[j].type,    IG_SP_DOM_IDENT);
            ig_sp_bind(&sp, &pr_recs[pr_pos].def_val, p->props[j].def_val, IG_SP_DOM_IDENT);
            ig_sp_bind(&sp, &pr_recs[pr_pos].desc,    p->props[j].desc,    IG_SP_DOM_PROSE);
            pr_pos++;
        }
    }
    for (uint32_t i = 0u; i < cat_n; i++) {
        ig_sp_bind(&sp, &cat_recs[i].name,     cat[i].name,     IG_SP_DOM_IDENT);
        ig_sp_bind(&sp, &cat_recs[i].category, cat[i].category, IG_SP_DOM_META);
        cat_recs[i].page_idx = cat[i].page_idx;
        ig_sp_bind(&sp, &cat_recs[i].badge,    cat[i].badge,    IG_SP_DOM_META);
        ig_sp_bind(&sp, &cat_recs[i].summary,  cat[i].summary,  IG_SP_DOM_PROSE);
        cat_recs[i].icon     = (uint32_t)cat[i].icon;
    }

    /* 4. Studio Templates */
    studio_tmpl_rec_t *st_recs = (studio_tmpl_rec_t *)xcalloc(SITE_STUDIO_TEMPLATE_COUNT, sizeof(*st_recs));
    for (uint32_t i = 0u; i < SITE_STUDIO_TEMPLATE_COUNT; i++) {
        const site_studio_template_t *t = site_get_studio_template(i);
        ig_sp_bind(&sp, &st_recs[i].id,         t->id,         IG_SP_DOM_META);
        ig_sp_bind(&sp, &st_recs[i].name,       t->name,       IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &st_recs[i].short_name, t->short_name, IG_SP_DOM_META);
        ig_sp_bind(&sp, &st_recs[i].tagline,    t->tagline,    IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &st_recs[i].source,     t->source,     IG_SP_DOM_CODE);
    }

    /* 5. Studio Guided Demos */
    const char *const sd_srcs[8] = {
        k_studio_build_buggy, k_studio_build_clean, k_studio_ab_live,
        k_studio_ab_baked_orig, k_studio_ab_baked_a, k_studio_ab_baked_b,
        k_studio_pins_before, k_studio_pins_after,
    };
    uint32_t sd_src_offs[8];
    for (uint32_t i = 0u; i < 8u; i++) ig_sp_bind(&sp, &sd_src_offs[i], sd_srcs[i], IG_SP_DOM_CODE);

    sd_sess_rec_t sd_srs[STUDIO_SESSION_COUNT];
    memset(sd_srs, 0, sizeof(sd_srs));
    for (uint32_t i = 0u; i < STUDIO_SESSION_COUNT; i++) {
        const studio_session_spec_t *ss = studio_get_session(i);
        sd_srs[i].id = (uint32_t)ss->id;
        ig_sp_bind(&sp, &sd_srs[i].label,       ss->label,       IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &sd_srs[i].user_prompt, ss->user_prompt, IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &sd_srs[i].summary,     ss->summary,     IG_SP_DOM_PROSE);
        sd_srs[i].step_count = ss->step_count;
        for (uint32_t k = 0u; k < STUDIO_MAX_STEPS; k++) {
            ig_sp_bind(&sp, &sd_srs[i].steps[k].prompt_or_reply, ss->steps[k].prompt_or_reply, IG_SP_DOM_PROSE);
            ig_sp_bind(&sp, &sd_srs[i].steps[k].tool_label,      ss->steps[k].tool_label,      IG_SP_DOM_META);
            ig_sp_bind(&sp, &sd_srs[i].steps[k].code_title,      ss->steps[k].code_title,      IG_SP_DOM_META);
            ig_sp_bind(&sp, &sd_srs[i].steps[k].code_src,        ss->steps[k].code_src,        IG_SP_DOM_CODE);
            sd_srs[i].steps[k].action = (uint32_t)ss->steps[k].action;
        }
    }

    /* 6. Static Prose / Code Copy */
    uint32_t copy_offs[SC_TOTAL_STRS];
    memset(copy_offs, 0, sizeof(copy_offs));
    sc_bind_all_copy_(&sp, copy_offs);

    sp_finalize(&sp);

    site_master_hdr_t hdr;
    memset(&hdr, 0, sizeof(hdr));
    uint32_t off = align4((uint32_t)sizeof(hdr));
    hdr.docs_off        = off; off += align4(SITE_DOC_COUNT * (uint32_t)sizeof(docs_page_rec_t));
    hdr.guides_off      = off; off += align4(SITE_DOC_COUNT * (uint32_t)sizeof(docs_guide_rec_t));
    hdr.steps_off       = off; off += align4(total_steps * (uint32_t)sizeof(docs_step_rec_t));
    hdr.step_count      = total_steps;
    hdr.api_syms_off    = off; off += align4(SITE_API_SYM_COUNT * (uint32_t)sizeof(api_sym_rec_t));
    hdr.api_params_off  = off; off += align4(total_params * (uint32_t)sizeof(api_param_rec_t));
    hdr.api_param_count = total_params;
    hdr.comp_pages_off  = off; off += align4(SITE_COMP_COUNT * (uint32_t)sizeof(comp_page_rec_t));
    hdr.comp_props_off  = off; off += align4(total_props * (uint32_t)sizeof(comp_prop_rec_t));
    hdr.comp_cat_off    = off; off += align4(cat_n * (uint32_t)sizeof(comp_cat_rec_t));
    hdr.comp_prop_count = total_props;
    hdr.comp_cat_count  = cat_n;
    hdr.studio_recs_off = off; off += align4(SITE_STUDIO_TEMPLATE_COUNT * (uint32_t)sizeof(studio_tmpl_rec_t));
    hdr.sd_srcs_off     = off; off += align4((uint32_t)sizeof(sd_src_offs));
    hdr.sd_sess_off     = off; off += align4((uint32_t)sizeof(sd_srs));
    hdr.copy_offs_off   = off; off += align4((uint32_t)sizeof(copy_offs));
    hdr.strtab_off      = off;
    uint32_t raw_size   = off + sp.size;

    uint8_t *raw = (uint8_t *)xcalloc(1u, raw_size);
    memcpy(raw,                       &hdr,        sizeof(hdr));
    memcpy(raw + hdr.docs_off,        d_recs,      SITE_DOC_COUNT * sizeof(docs_page_rec_t));
    memcpy(raw + hdr.guides_off,      g_recs,      SITE_DOC_COUNT * sizeof(docs_guide_rec_t));
    if (total_steps > 0u)  memcpy(raw + hdr.steps_off,      s_recs,   total_steps * sizeof(docs_step_rec_t));
    memcpy(raw + hdr.api_syms_off,    api_s,       SITE_API_SYM_COUNT * sizeof(api_sym_rec_t));
    if (total_params > 0u) memcpy(raw + hdr.api_params_off, api_p,    total_params * sizeof(api_param_rec_t));
    memcpy(raw + hdr.comp_pages_off,  pg_recs,     SITE_COMP_COUNT * sizeof(comp_page_rec_t));
    if (total_props > 0u)  memcpy(raw + hdr.comp_props_off, pr_recs,  total_props * sizeof(comp_prop_rec_t));
    if (cat_n > 0u)        memcpy(raw + hdr.comp_cat_off,   cat_recs, cat_n * sizeof(comp_cat_rec_t));
    memcpy(raw + hdr.studio_recs_off, st_recs,     SITE_STUDIO_TEMPLATE_COUNT * sizeof(studio_tmpl_rec_t));
    memcpy(raw + hdr.sd_srcs_off,     sd_src_offs, sizeof(sd_src_offs));
    memcpy(raw + hdr.sd_sess_off,     sd_srs,      sizeof(sd_srs));
    memcpy(raw + hdr.copy_offs_off,   copy_offs,   sizeof(copy_offs));
    memcpy(raw + hdr.strtab_off,      sp.data,     sp.size);

    free(d_recs); free(g_recs); free(s_recs);
    free(api_s); free(api_p);
    free(pg_recs); free(pr_recs); free(cat_recs);
    free(st_recs);
    sp_free(&sp);

    uint8_t *zbuf = NULL;
    size_t zlen = 0u;
    bool ok = compress_and_verify_shuffled(raw, raw_size, (uint32_t)sizeof(hdr), hdr.strtab_off,
                                           &zbuf, &zlen, "site_native_master");
    if (!ok) { free(raw); return false; }

    char path[512], tmp[528];
    snprintf(path, sizeof(path), "%s/site_native_master_blob_z.h", out_dir);
    FILE *fp = blob_open_tmp(path, tmp, sizeof(tmp));
    if (!fp) { free(raw); free(zbuf); return false; }

    fprintf(fp,
        "/* AUTO-GENERATED by bin/gen_site_data_blob — DO NOT EDIT BY HAND. */\n"
        "#ifndef IGNI_SITE_NATIVE_MASTER_BLOB_Z_H\n"
        "#define IGNI_SITE_NATIVE_MASTER_BLOB_Z_H\n\n"
        "#ifndef __wasm__\n\n"
        "#include <igni/core/ig_shader.h>\n"
        "#include <stdbool.h>\n"
        "#include <stddef.h>\n"
        "#include <stdint.h>\n"
        "#include <string.h>\n\n"
        "#ifndef IGNI_SITE_DOCS_TYPES_DEFINED\n"
        "#define IGNI_SITE_DOCS_TYPES_DEFINED\n"
        "#undef SITE_DOC_COUNT\n"
        "#define SITE_DOC_COUNT          %uu\n"
        "#define SITE_DOC_HANDBOOK_COUNT %uu\n"
        "#define SITE_DOC_API_IDX        %uu\n"
        "#define SITE_DOC_MAX_STEPS      %uu\n"
        "typedef struct { const char *num, *title, *body, *shell_cmd, *code_title, *code; } site_doc_step_t;\n"
        "typedef struct {\n"
        "    const char *chapter_num, *sidebar_label, *shell_cmd, *shell_desc, *steps_heading;\n"
        "    uint32_t step_count;\n"
        "    site_doc_step_t steps[SITE_DOC_MAX_STEPS];\n"
        "    const char *gotcha_title, *gotcha_body;\n"
        "} site_doc_guide_t;\n"
        "#endif\n\n"
        "#ifndef IGNI_SITE_API_TYPES_DEFINED\n"
        "#define IGNI_SITE_API_TYPES_DEFINED\n"
        "#define SITE_API_SYM_COUNT %uu\n"
        "typedef enum { SITE_API_FUNC = 0, SITE_API_MACRO = 1, SITE_API_TYPE = 2 } site_api_kind_t;\n"
        "typedef struct { const char *name, *type, *desc; } site_api_param_t;\n"
        "typedef struct {\n"
        "    const char *name; site_api_kind_t kind;\n"
        "    const char *category, *header, *chapter_slug, *signature, *summary;\n"
        "    uint8_t param_count; site_api_param_t params[6]; int16_t related[3];\n"
        "} site_api_sym_t;\n"
        "#endif\n\n"
        "#ifndef IGNI_SITE_COMP_TYPES_DEFINED\n"
        "#define IGNI_SITE_COMP_TYPES_DEFINED\n"
        "#define SITE_COMP_PROP_TOTAL %uu\n"
        "#endif\n\n"
        "#ifndef IGNI_SITE_STUDIO_TYPES_DEFINED\n"
        "#define IGNI_SITE_STUDIO_TYPES_DEFINED\n"
        "#define SITE_STUDIO_TEMPLATE_COUNT %uu\n"
        "typedef struct { const char *id, *name, *short_name, *tagline, *source; } site_studio_template_t;\n"
        "#endif\n\n"
        "#ifndef IGNI_SITE_SD_TYPES_DEFINED\n"
        "#define IGNI_SITE_SD_TYPES_DEFINED\n"
        "#define STUDIO_SESSION_COUNT 3u\n"
        "#define STUDIO_GUIDED_COUNT  3u\n"
        "#define STUDIO_MAX_STEPS     4u\n"
        "typedef enum { STUDIO_SESS_BUILD_AUDIT = 0, STUDIO_SESS_AB_REVIEW = 1, STUDIO_SESS_REVIEW_PINS = 2 } studio_session_id_t;\n"
        "typedef enum {\n"
        "    STUDIO_ACT_NONE = 0, STUDIO_ACT_COMPILE_AND_AUDIT_XS, STUDIO_ACT_COMPILE_FIX_AT_XS,\n"
        "    STUDIO_ACT_RESTORE_FULL_BP, STUDIO_ACT_COMPILE_AB_OPEN_REVIEW, STUDIO_ACT_AB_SELECT_A,\n"
        "    STUDIO_ACT_AB_SELECT_B, STUDIO_ACT_COMPILE_AND_DROP_PINS, STUDIO_ACT_COMPILE_PINS_FIX_XS,\n"
        "    STUDIO_ACT_COMPILE_CUSTOM_CLEAN, STUDIO_ACT_COMPILE_AUTOFIX_FULL\n"
        "} studio_step_action_t;\n"
        "typedef struct { const char *prompt_or_reply, *tool_label, *code_title, *code_src; studio_step_action_t action; } studio_guided_step_t;\n"
        "typedef struct { studio_session_id_t id; const char *label, *user_prompt, *summary; uint32_t step_count; studio_guided_step_t steps[STUDIO_MAX_STEPS]; } studio_session_spec_t;\n"
        "static const char *const k_studio_thread_labels[STUDIO_SESSION_COUNT] = {\n"
        "    \"Build & Audit (Demo)\", \"A/B Review (Demo)\", \"Review Pins (Demo)\"\n"
        "};\n"
        "#endif\n\n"
        "#ifndef IGNI_SITE_COPY_TYPES_DEFINED\n"
        "#define IGNI_SITE_COPY_TYPES_DEFINED\n"
        "#define HOME_PLAY_PRESET_COUNT 4u\n"
        "#define SITE_PEER_COUNT        8u\n"
        "#define MANIFESTO_REF_COUNT    18u\n"
        "typedef struct { const char *pill, *header, *a11y_label; } site_peer_meta_t;\n"
        "typedef struct { const char *sym, *short_lbl, *title, *note, *url; } manifesto_ref_t;\n"
        "#ifndef MANIFESTO_IGNI_ROW_COUNT\n"
        "#define MANIFESTO_IGNI_ROW_COUNT 7u\n"
        "#endif\n"
        "typedef struct { const char *cmd, *desc, *timing; } site_man_igni_row_t;\n"
        "typedef struct { const char *title, *body; } site_title_body_t;\n"
        "#endif\n\n"
        "#define SITE_MASTER_RAW_SIZE   %uu\n"
        "#define SITE_MASTER_STRTAB_OFF %uu\n\n",
        (unsigned)SITE_DOC_COUNT, (unsigned)SITE_DOC_HANDBOOK_COUNT,
        (unsigned)SITE_DOC_API_IDX, (unsigned)SITE_DOC_MAX_STEPS,
        (unsigned)SITE_API_SYM_COUNT,
        total_props ? total_props : 1u,
        (unsigned)SITE_STUDIO_TEMPLATE_COUNT,
        raw_size, hdr.strtab_off);

    emit_hex_array(fp, "k_site_native_master_z", zbuf, zlen);

    fprintf(fp,
        "typedef struct {\n"
        "    uint32_t docs_off, guides_off, steps_off, step_count;\n"
        "    uint32_t api_syms_off, api_params_off, api_param_count;\n"
        "    uint32_t comp_pages_off, comp_props_off, comp_cat_off, comp_prop_count, comp_cat_count;\n"
        "    uint32_t studio_recs_off, sd_srcs_off, sd_sess_off, copy_offs_off, strtab_off;\n"
        "} site_master_hdr_t;\n"
        "typedef struct { uint32_t slug, section, title, subtitle, badge, lead, body_a, heading_b, body_b, code_title, code_snippet, demo_title, demo_caption; } site_m_doc_rec_t;\n"
        "typedef struct { uint32_t num, title, body, shell_cmd, code_title, code; } site_m_step_rec_t;\n"
        "typedef struct { uint32_t chapter_num, sidebar_label, shell_cmd, shell_desc, steps_heading, step_start, step_count, gotcha_title, gotcha_body; } site_m_guide_rec_t;\n"
        "typedef struct { uint32_t name, category, header, chapter_slug, signature, summary, param_start; int16_t related[3]; uint8_t kind, param_count; } site_m_api_sym_t;\n"
        "typedef struct { uint32_t name, type, desc; } site_m_api_param_t;\n"
        "typedef struct { uint32_t slug, category, title, short_label, subtitle, badge, overview, code_title, code_snippet, kb_contract, wcag_contract, prop_start, prop_count; } site_m_comp_pg_t;\n"
        "typedef struct { uint32_t name, type, def_val, desc; } site_m_comp_pr_t;\n"
        "typedef struct { uint32_t name, category, page_idx, badge, summary, icon; } site_m_comp_cat_t;\n"
        "typedef struct { uint32_t id, name, short_name, tagline, source; } site_m_studio_t;\n"
        "typedef struct { uint32_t prompt_or_reply, tool_label, code_title, code_src, action; } site_m_sd_step_t;\n"
        "typedef struct { uint32_t id, label, user_prompt, summary, step_count; site_m_sd_step_t steps[STUDIO_MAX_STEPS]; } site_m_sd_sess_t;\n\n"
        "_Alignas(4) static unsigned char s_site_master_raw[SITE_MASTER_RAW_SIZE];\n"
        "static unsigned char             s_site_master_sh_tmp[SITE_MASTER_STRTAB_OFF];\n"
        "static bool                      s_site_master_ready;\n\n"
        "static site_doc_page_t           s_site_docs_pages[SITE_DOC_COUNT];\n"
        "static site_doc_guide_t          s_site_docs_guides[SITE_DOC_COUNT];\n"
        "static site_api_sym_t            s_site_api_syms[SITE_API_SYM_COUNT];\n"
        "static site_comp_page_t          s_site_comp_pages[SITE_COMP_COUNT];\n"
        "static site_comp_prop_t          s_site_comp_props[SITE_COMP_PROP_TOTAL];\n"
        "static site_comp_catalog_item_t  s_site_comp_catalog[SITE_COMP_CATALOG_MAX];\n"
        "static uint32_t                  s_site_comp_cat_count;\n"
        "static site_studio_template_t    s_site_studio_tmpls[SITE_STUDIO_TEMPLATE_COUNT];\n"
        "static const char               *s_sd_srcs[8];\n"
        "static studio_session_spec_t     s_sd_sess[STUDIO_SESSION_COUNT];\n\n"
        "static const char         *s_sc_home_play_src[HOME_PLAY_PRESET_COUNT];\n"
        "static site_peer_meta_t    s_sc_peer_meta[SITE_PEER_COUNT];\n"
        "static const char         *s_sc_peer_rows[SITE_PEER_COUNT][21];\n"
        "static manifesto_ref_t     s_sc_manifesto_refs[MANIFESTO_REF_COUNT];\n"
        "static site_man_igni_row_t s_sc_man_igni_rows[MANIFESTO_IGNI_ROW_COUNT];\n"
        "static const char         *s_sc_man_shipped[5];\n"
        "static const char         *s_sc_man_next[4];\n"
        "static const char         *s_sc_man_sc_titles[4];\n"
        "static const char         *s_sc_man_sc_bodies[4];\n"
        "static site_title_body_t   s_sc_man_c11_xp[3];\n"
        "static const char         *s_sc_man_prose[18];\n"
        "static const char         *s_sc_ai_chips[3];\n"
        "static const char         *s_sc_ai_snippets[3];\n"
        "static const char         *s_sc_ai_titles[3];\n"
        "static const char         *s_sc_ai_step0_chunks[3][6];\n"
        "static const char         *s_sc_ai_step1_chunks[5];\n"
        "static site_comp_prop_t    s_sc_ai_thread_props[9];\n"
        "static site_comp_prop_t    s_sc_ai_step_props[8];\n"
        "static site_comp_prop_t    s_sc_ai_composer_props[9];\n"
        "static site_comp_prop_t    s_sc_ai_agent_props[9];\n"
        "static const char         *s_sc_ai_ref_codes[4];\n"
        "static const char         *s_sc_bench_mr[36];\n"
        "static const char         *s_sc_bench_tr[24];\n"
        "static const char         *s_sc_bench_cr[28];\n"
        "static const char         *s_sc_bench_copy[15];\n"
        "static const char         *s_sc_home_cli_cmd[%uu];\n"
        "static const char         *s_sc_home_cli_desc[%uu];\n"
        "static site_title_body_t   s_sc_home_cli_loops[3];\n"
        "static const char         *s_sc_home_copy[36];\n"
        "static const char         *s_sc_docs_cmds[4];\n"
        "static const char         *s_sc_docs_descs[4];\n"
        "static const char         *s_sc_docs_br[16];\n"
        "static const char         *s_sc_docs_srcs[2];\n"
        "static const char         *s_sc_icon_names[65];\n"
        "static const char         *s_sc_swamp_lyrics[5][5];\n"
        "static const char         *s_sc_cw_copy[52];\n\n"
        "static inline const char *site_m_str_(const char *st, uint32_t st_len, uint32_t off) {\n"
        "    return (off == 0xFFFFFFFFu || off >= st_len) ? NULL : (st + off);\n"
        "}\n\n",
        (unsigned)IG_BENCH_TOOL_COUNT, (unsigned)IG_BENCH_TOOL_COUNT);

    emit_unshuffle_helper(fp, "site_master_unshuf_");

    fprintf(fp,
        "static void sc_fill_ptrs_(const char **dst, const uint32_t *offs, uint32_t base, uint32_t cnt,\n"
        "                          const char *st, uint32_t st_len) {\n"
        "    for (uint32_t i = 0u; i < cnt; i++) {\n"
        "        uint32_t o = offs[base + i];\n"
        "        dst[i] = (o < st_len) ? (st + o) : \"\";\n"
        "    }\n"
        "}\n\n"
        "#if defined(__GNUC__) || defined(__clang__)\n"
        "__attribute__((noinline))\n"
        "#endif\n"
        "static void site_native_master_ensure_(void) {\n"
        "    if (s_site_master_ready) return;\n"
        "    unsigned char *raw = s_site_master_raw;\n"
        "    size_t out_len = 0u;\n"
        "    if (!ig_inflate_raw(k_site_native_master_z, sizeof(k_site_native_master_z),\n"
        "                        raw, SITE_MASTER_RAW_SIZE, &out_len) ||\n"
        "        out_len != SITE_MASTER_RAW_SIZE) return;\n"
        "    site_master_hdr_t h;\n"
        "    memcpy(&h, raw, sizeof(h));\n"
        "    if (h.strtab_off != SITE_MASTER_STRTAB_OFF) return;\n"
        "    site_master_unshuf_(raw, (uint32_t)sizeof(h), SITE_MASTER_STRTAB_OFF, s_site_master_sh_tmp);\n"
        "    const char *st = (const char *)(raw + SITE_MASTER_STRTAB_OFF);\n"
        "    uint32_t st_len = SITE_MASTER_RAW_SIZE - SITE_MASTER_STRTAB_OFF;\n"
        "    for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {\n"
        "        site_m_doc_rec_t dr; memcpy(&dr, raw + h.docs_off + i * sizeof(dr), sizeof(dr));\n"
        "        site_doc_page_t *p = &s_site_docs_pages[i];\n"
        "        p->slug = site_m_str_(st, st_len, dr.slug); p->section = site_m_str_(st, st_len, dr.section);\n"
        "        p->title = site_m_str_(st, st_len, dr.title); p->subtitle = site_m_str_(st, st_len, dr.subtitle);\n"
        "        p->badge = site_m_str_(st, st_len, dr.badge); p->lead = site_m_str_(st, st_len, dr.lead);\n"
        "        p->body_a = site_m_str_(st, st_len, dr.body_a); p->heading_b = site_m_str_(st, st_len, dr.heading_b);\n"
        "        p->body_b = site_m_str_(st, st_len, dr.body_b); p->code_title = site_m_str_(st, st_len, dr.code_title);\n"
        "        p->code_snippet = site_m_str_(st, st_len, dr.code_snippet); p->demo_title = site_m_str_(st, st_len, dr.demo_title);\n"
        "        p->demo_caption = site_m_str_(st, st_len, dr.demo_caption);\n"
        "        site_m_guide_rec_t gr; memcpy(&gr, raw + h.guides_off + i * sizeof(gr), sizeof(gr));\n"
        "        site_doc_guide_t *g = &s_site_docs_guides[i]; memset(g, 0, sizeof(*g));\n"
        "        g->chapter_num = site_m_str_(st, st_len, gr.chapter_num); g->sidebar_label = site_m_str_(st, st_len, gr.sidebar_label);\n"
        "        g->shell_cmd = site_m_str_(st, st_len, gr.shell_cmd); g->shell_desc = site_m_str_(st, st_len, gr.shell_desc);\n"
        "        g->steps_heading = site_m_str_(st, st_len, gr.steps_heading); g->step_count = gr.step_count;\n"
        "        g->gotcha_title = site_m_str_(st, st_len, gr.gotcha_title); g->gotcha_body = site_m_str_(st, st_len, gr.gotcha_body);\n"
        "        for (uint32_t j = 0u; j < g->step_count && j < SITE_DOC_MAX_STEPS && gr.step_start + j < h.step_count; j++) {\n"
        "            site_m_step_rec_t sr; memcpy(&sr, raw + h.steps_off + (gr.step_start + j) * sizeof(sr), sizeof(sr));\n"
        "            g->steps[j].num = site_m_str_(st, st_len, sr.num); g->steps[j].title = site_m_str_(st, st_len, sr.title);\n"
        "            g->steps[j].body = site_m_str_(st, st_len, sr.body); g->steps[j].shell_cmd = site_m_str_(st, st_len, sr.shell_cmd);\n"
        "            g->steps[j].code_title = site_m_str_(st, st_len, sr.code_title); g->steps[j].code = site_m_str_(st, st_len, sr.code);\n"
        "        }\n"
        "    }\n"
        "    for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {\n"
        "        site_m_api_sym_t sr; memcpy(&sr, raw + h.api_syms_off + i * sizeof(sr), sizeof(sr));\n"
        "        site_api_sym_t *s = &s_site_api_syms[i]; memset(s, 0, sizeof(*s));\n"
        "        s->name = site_m_str_(st, st_len, sr.name); s->kind = (site_api_kind_t)sr.kind;\n"
        "        s->category = site_m_str_(st, st_len, sr.category); s->header = site_m_str_(st, st_len, sr.header);\n"
        "        s->chapter_slug = site_m_str_(st, st_len, sr.chapter_slug); s->signature = site_m_str_(st, st_len, sr.signature);\n"
        "        s->summary = site_m_str_(st, st_len, sr.summary); s->param_count = sr.param_count;\n"
        "        s->related[0] = sr.related[0]; s->related[1] = sr.related[1]; s->related[2] = sr.related[2];\n"
        "        for (uint8_t j = 0u; j < s->param_count && j < 6u && sr.param_start + j < h.api_param_count; j++) {\n"
        "            site_m_api_param_t pr; memcpy(&pr, raw + h.api_params_off + (sr.param_start + j) * sizeof(pr), sizeof(pr));\n"
        "            s->params[j].name = site_m_str_(st, st_len, pr.name); s->params[j].type = site_m_str_(st, st_len, pr.type);\n"
        "            s->params[j].desc = site_m_str_(st, st_len, pr.desc);\n"
        "        }\n"
        "    }\n"
        "    for (uint32_t i = 0u; i < h.comp_prop_count && i < SITE_COMP_PROP_TOTAL; i++) {\n"
        "        site_m_comp_pr_t pr; memcpy(&pr, raw + h.comp_props_off + i * sizeof(pr), sizeof(pr));\n"
        "        s_site_comp_props[i].name = site_m_str_(st, st_len, pr.name); s_site_comp_props[i].type = site_m_str_(st, st_len, pr.type);\n"
        "        s_site_comp_props[i].def_val = site_m_str_(st, st_len, pr.def_val); s_site_comp_props[i].desc = site_m_str_(st, st_len, pr.desc);\n"
        "    }\n"
        "    for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {\n"
        "        site_m_comp_pg_t pg; memcpy(&pg, raw + h.comp_pages_off + i * sizeof(pg), sizeof(pg));\n"
        "        site_comp_page_t *p = &s_site_comp_pages[i];\n"
        "        p->slug = site_m_str_(st, st_len, pg.slug); p->category = site_m_str_(st, st_len, pg.category);\n"
        "        p->title = site_m_str_(st, st_len, pg.title); p->short_label = site_m_str_(st, st_len, pg.short_label);\n"
        "        p->subtitle = site_m_str_(st, st_len, pg.subtitle); p->badge = site_m_str_(st, st_len, pg.badge);\n"
        "        p->overview = site_m_str_(st, st_len, pg.overview); p->code_title = site_m_str_(st, st_len, pg.code_title);\n"
        "        p->code_snippet = site_m_str_(st, st_len, pg.code_snippet); p->kb_contract = site_m_str_(st, st_len, pg.kb_contract);\n"
        "        p->wcag_contract = site_m_str_(st, st_len, pg.wcag_contract);\n"
        "        uint32_t pcnt = (pg.prop_start < SITE_COMP_PROP_TOTAL) ? pg.prop_count : 0u;\n"
        "        if (pg.prop_start + pcnt > SITE_COMP_PROP_TOTAL) pcnt = SITE_COMP_PROP_TOTAL - pg.prop_start;\n"
        "        p->props = (pcnt > 0u) ? &s_site_comp_props[pg.prop_start] : NULL;\n"
        "        p->prop_count = pcnt;\n"
        "    }\n"
        "    uint32_t cat_n = (h.comp_cat_count <= SITE_COMP_CATALOG_MAX) ? h.comp_cat_count : SITE_COMP_CATALOG_MAX;\n"
        "    for (uint32_t i = 0u; i < cat_n; i++) {\n"
        "        site_m_comp_cat_t ct; memcpy(&ct, raw + h.comp_cat_off + i * sizeof(ct), sizeof(ct));\n"
        "        site_comp_catalog_item_t *c = &s_site_comp_catalog[i];\n"
        "        c->name = site_m_str_(st, st_len, ct.name); c->category = site_m_str_(st, st_len, ct.category);\n"
        "        c->page_idx = ct.page_idx; c->badge = site_m_str_(st, st_len, ct.badge);\n"
        "        c->summary = site_m_str_(st, st_len, ct.summary); c->icon = (ig_icon_t)ct.icon;\n"
        "    }\n"
        "    s_site_comp_cat_count = cat_n;\n"
        "    for (uint32_t i = 0u; i < SITE_STUDIO_TEMPLATE_COUNT; i++) {\n"
        "        site_m_studio_t r; memcpy(&r, raw + h.studio_recs_off + i * sizeof(r), sizeof(r));\n"
        "        s_site_studio_tmpls[i].id = site_m_str_(st, st_len, r.id); s_site_studio_tmpls[i].name = site_m_str_(st, st_len, r.name);\n"
        "        s_site_studio_tmpls[i].short_name = site_m_str_(st, st_len, r.short_name); s_site_studio_tmpls[i].tagline = site_m_str_(st, st_len, r.tagline);\n"
        "        s_site_studio_tmpls[i].source = site_m_str_(st, st_len, r.source);\n"
        "    }\n"
        "    uint32_t so[8]; memcpy(so, raw + h.sd_srcs_off, sizeof(so));\n"
        "    for (uint32_t i = 0u; i < 8u; i++) s_sd_srcs[i] = site_m_str_(st, st_len, so[i]);\n"
        "    for (uint32_t i = 0u; i < STUDIO_SESSION_COUNT; i++) {\n"
        "        site_m_sd_sess_t r; memcpy(&r, raw + h.sd_sess_off + i * sizeof(r), sizeof(r));\n"
        "        s_sd_sess[i].id = (studio_session_id_t)r.id; s_sd_sess[i].label = site_m_str_(st, st_len, r.label);\n"
        "        s_sd_sess[i].user_prompt = site_m_str_(st, st_len, r.user_prompt); s_sd_sess[i].summary = site_m_str_(st, st_len, r.summary);\n"
        "        s_sd_sess[i].step_count = r.step_count;\n"
        "        for (uint32_t k = 0u; k < STUDIO_MAX_STEPS; k++) {\n"
        "            s_sd_sess[i].steps[k].prompt_or_reply = site_m_str_(st, st_len, r.steps[k].prompt_or_reply);\n"
        "            s_sd_sess[i].steps[k].tool_label = site_m_str_(st, st_len, r.steps[k].tool_label);\n"
        "            s_sd_sess[i].steps[k].code_title = site_m_str_(st, st_len, r.steps[k].code_title);\n"
        "            s_sd_sess[i].steps[k].code_src = site_m_str_(st, st_len, r.steps[k].code_src);\n"
        "            s_sd_sess[i].steps[k].action = (studio_step_action_t)r.steps[k].action;\n"
        "        }\n"
        "    }\n"
        "    const uint32_t *offs = (const uint32_t *)(const void *)(raw + h.copy_offs_off);\n"
        "    sc_fill_ptrs_(s_sc_home_play_src,                offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_((const char **)s_sc_peer_meta,     offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(&s_sc_peer_rows[0][0],             offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_((const char **)s_sc_manifesto_refs,offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_((const char **)s_sc_man_igni_rows, offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_man_shipped,                  offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_man_next,                     offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_man_sc_titles,                offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_man_sc_bodies,                offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_((const char **)s_sc_man_c11_xp,    offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_man_prose,                    offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_ai_chips,                     offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_ai_snippets,                  offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_ai_titles,                    offs, %uu, %uu, st, st_len);\n"
        "    for (uint32_t k = 0u; k < 3u; k++) {\n"
        "        sc_fill_ptrs_(s_sc_ai_step0_chunks[k], offs, %uu + k * 5u, 5u, st, st_len);\n"
        "        s_sc_ai_step0_chunks[k][5] = NULL;\n"
        "    }\n"
        "    sc_fill_ptrs_(s_sc_ai_step1_chunks,              offs, %uu, %uu, st, st_len);\n"
        "    s_sc_ai_step1_chunks[4] = NULL;\n"
        "    sc_fill_ptrs_((const char **)s_sc_ai_thread_props,   offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_((const char **)s_sc_ai_step_props,     offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_((const char **)s_sc_ai_composer_props, offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_((const char **)s_sc_ai_agent_props,    offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_ai_ref_codes,                 offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_bench_mr,                     offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_bench_tr,                     offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_bench_cr,                     offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_bench_copy,                   offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_home_cli_cmd,                 offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_home_cli_desc,                offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_((const char **)s_sc_home_cli_loops,offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_home_copy,                    offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_docs_cmds,                    offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_docs_descs,                   offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_docs_br,                      offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_docs_srcs,                    offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_icon_names,                   offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(&s_sc_swamp_lyrics[0][0],          offs, %uu, %uu, st, st_len);\n"
        "    sc_fill_ptrs_(s_sc_cw_copy,                      offs, %uu, %uu, st, st_len);\n"
        "    s_site_master_ready = true;\n"
        "}\n\n"
        "static inline const site_doc_page_t *site_get_doc_page(uint32_t idx) {\n"
        "    if (!s_site_master_ready) site_native_master_ensure_();\n"
        "    return &s_site_docs_pages[idx < SITE_DOC_COUNT ? idx : 0u];\n"
        "}\n"
        "static inline const site_doc_guide_t *site_get_doc_guide(uint32_t idx) {\n"
        "    if (!s_site_master_ready) site_native_master_ensure_();\n"
        "    return &s_site_docs_guides[idx < SITE_DOC_COUNT ? idx : 0u];\n"
        "}\n"
        "static inline const site_api_sym_t *site_get_api_sym(uint32_t idx) {\n"
        "    if (!s_site_master_ready) site_native_master_ensure_();\n"
        "    return &s_site_api_syms[idx < SITE_API_SYM_COUNT ? idx : 0u];\n"
        "}\n"
        "static inline const site_comp_page_t *site_get_comp_page(uint32_t idx) {\n"
        "    if (!s_site_master_ready) site_native_master_ensure_();\n"
        "    return &s_site_comp_pages[idx < SITE_COMP_COUNT ? idx : 0u];\n"
        "}\n"
        "static inline const site_comp_catalog_item_t *site_get_comp_catalog(uint32_t *out_count) {\n"
        "    if (!s_site_master_ready) site_native_master_ensure_();\n"
        "    if (out_count) *out_count = s_site_comp_cat_count;\n"
        "    return s_site_comp_catalog;\n"
        "}\n"
        "static inline const site_studio_template_t *site_get_studio_template(uint32_t idx) {\n"
        "    if (!s_site_master_ready) site_native_master_ensure_();\n"
        "    return &s_site_studio_tmpls[idx < SITE_STUDIO_TEMPLATE_COUNT ? idx : 0u];\n"
        "}\n"
        "static inline const char *site_studio_demo_src_(uint32_t idx) {\n"
        "    if (!s_site_master_ready) site_native_master_ensure_();\n"
        "    return (idx < 8u && s_sd_srcs[idx]) ? s_sd_srcs[idx] : \"\";\n"
        "}\n"
        "#define k_studio_build_buggy   site_studio_demo_src_(0u)\n"
        "#define k_studio_build_clean   site_studio_demo_src_(1u)\n"
        "#define k_studio_ab_live       site_studio_demo_src_(2u)\n"
        "#define k_studio_ab_baked_orig site_studio_demo_src_(3u)\n"
        "#define k_studio_ab_baked_a    site_studio_demo_src_(4u)\n"
        "#define k_studio_ab_baked_b    site_studio_demo_src_(5u)\n"
        "#define k_studio_pins_before   site_studio_demo_src_(6u)\n"
        "#define k_studio_pins_after    site_studio_demo_src_(7u)\n"
        "static inline const studio_session_spec_t *studio_get_session(uint32_t idx) {\n"
        "    if (!s_site_master_ready) site_native_master_ensure_();\n"
        "    return &s_sd_sess[idx < STUDIO_SESSION_COUNT ? idx : 0u];\n"
        "}\n"
        "static inline const char *studio_ab_baked_code(int32_t opt_idx) {\n"
        "    if (opt_idx == 1) return k_studio_ab_baked_a;\n"
        "    if (opt_idx == 2) return k_studio_ab_baked_b;\n"
        "    return k_studio_ab_baked_orig;\n"
        "}\n"
        "#define site_copy_ensure_() site_native_master_ensure_()\n"
        "#define SC_GET_ARR(name)    (s_sc_##name)\n\n"
        "#endif /* !__wasm__ */\n"
        "#endif /* IGNI_SITE_NATIVE_MASTER_BLOB_Z_H */\n",
        (unsigned)SC_IDX_HOME_PLAY,        (unsigned)SC_CNT_HOME_PLAY,
        (unsigned)SC_IDX_PEER_META,        (unsigned)SC_CNT_PEER_META,
        (unsigned)SC_IDX_PEER_ROWS,        (unsigned)SC_CNT_PEER_ROWS,
        (unsigned)SC_IDX_MAN_REFS,         (unsigned)SC_CNT_MAN_REFS,
        (unsigned)SC_IDX_MAN_IGNI_ROWS,    (unsigned)SC_CNT_MAN_IGNI_ROWS,
        (unsigned)SC_IDX_MAN_SHIPPED,      (unsigned)SC_CNT_MAN_SHIPPED,
        (unsigned)SC_IDX_MAN_NEXT,         (unsigned)SC_CNT_MAN_NEXT,
        (unsigned)SC_IDX_MAN_SC_TITLES,    (unsigned)SC_CNT_MAN_SC_TITLES,
        (unsigned)SC_IDX_MAN_SC_BODIES,    (unsigned)SC_CNT_MAN_SC_BODIES,
        (unsigned)SC_IDX_MAN_C11_XP,       (unsigned)SC_CNT_MAN_C11_XP,
        (unsigned)SC_IDX_MAN_PROSE,        (unsigned)SC_CNT_MAN_PROSE,
        (unsigned)SC_IDX_AI_CHIPS,         (unsigned)SC_CNT_AI_CHIPS,
        (unsigned)SC_IDX_AI_SNIPPETS,      (unsigned)SC_CNT_AI_SNIPPETS,
        (unsigned)SC_IDX_AI_TITLES,        (unsigned)SC_CNT_AI_TITLES,
        (unsigned)SC_IDX_AI_STEP0,
        (unsigned)SC_IDX_AI_STEP1,         (unsigned)SC_CNT_AI_STEP1,
        (unsigned)SC_IDX_AI_THREAD_PROPS,  (unsigned)SC_CNT_AI_THREAD_PROPS,
        (unsigned)SC_IDX_AI_STEP_PROPS,    (unsigned)SC_CNT_AI_STEP_PROPS,
        (unsigned)SC_IDX_AI_COMP_PROPS,    (unsigned)SC_CNT_AI_COMP_PROPS,
        (unsigned)SC_IDX_AI_AGENT_PROPS,   (unsigned)SC_CNT_AI_AGENT_PROPS,
        (unsigned)SC_IDX_AI_REF_CODES,     (unsigned)SC_CNT_AI_REF_CODES,
        (unsigned)SC_IDX_BENCH_MR,         (unsigned)SC_CNT_BENCH_MR,
        (unsigned)SC_IDX_BENCH_TR,         (unsigned)SC_CNT_BENCH_TR,
        (unsigned)SC_IDX_BENCH_CR,         (unsigned)SC_CNT_BENCH_CR,
        (unsigned)SC_IDX_BENCH_COPY,       (unsigned)SC_CNT_BENCH_COPY,
        (unsigned)SC_IDX_HOME_CLI_CMD,     (unsigned)SC_CNT_HOME_CLI_CMD,
        (unsigned)SC_IDX_HOME_CLI_DESC,    (unsigned)SC_CNT_HOME_CLI_DESC,
        (unsigned)SC_IDX_HOME_CLI_LOOPS,   (unsigned)SC_CNT_HOME_CLI_LOOPS,
        (unsigned)SC_IDX_HOME_COPY,        (unsigned)SC_CNT_HOME_COPY,
        (unsigned)SC_IDX_DOCS_CMDS,        (unsigned)SC_CNT_DOCS_CMDS,
        (unsigned)SC_IDX_DOCS_DESCS,       (unsigned)SC_CNT_DOCS_DESCS,
        (unsigned)SC_IDX_DOCS_BR,          (unsigned)SC_CNT_DOCS_BR,
        (unsigned)SC_IDX_DOCS_SRCS,        (unsigned)SC_CNT_DOCS_SRCS,
        (unsigned)SC_IDX_ICON_NAMES,       (unsigned)SC_CNT_ICON_NAMES,
        (unsigned)SC_IDX_SWAMP_LYRICS,     (unsigned)SC_CNT_SWAMP_LYRICS,
        (unsigned)SC_IDX_CW_COPY,          (unsigned)SC_CNT_CW_COPY);

    if (!blob_commit_if_changed(fp, tmp, path)) { free(raw); free(zbuf); return false; }
    printf("gen_site_data_blob: native_master -> %u B raw -> %zu B DEFLATE (%.1f%%)\n",
           raw_size, zlen, 100.0 * (double)zlen / (double)raw_size);
    free(raw);
    free(zbuf);
    return true;
}

#endif /* IGNI_GEN_SITE_MASTER_BLOB_H */
