#ifndef IGNI_DOCTOR_DOCS_H
#define IGNI_DOCTOR_DOCS_H

/*
 * tools/igni_doctor_docs.h — Structural API, Handbook & Compiled CLI Doc-Blob Drift Checks
 *
 * Included by tools/igni_doctor.c to mechanically forbid:
 *   1. API_DOCS_COVERAGE_DRIFT: any public header under include/igni/core/ (outside ig_version.h),
 *      public IG_*() builder/control-flow macro, or include/igni/short.h alias missing from
 *      examples/flagship_site/site_api_data.h.
 *   2. HANDBOOK_LINK_DRIFT: chapter count mismatches between site_nav_meta.h and site_docs_data.h
 *      or broken .chapter_slug Quick-Doc links in site_api_data.h.
 *   3. CLI_DOC_BLOB_DRIFT: stale compiled bin/igni or bin/musl/igni offline doc blobs whose
 *      handbook slugs, component counts, or api_symbol_count disagree with source headers.
 */

static bool doc_drift_skip_core_header(const char *hdr_name) {
    /* Pure version-macro header (no runtime API symbols) */
    return strcmp(hdr_name, "ig_version.h") == 0;
}

static bool doc_drift_skip_ig_macro(const char *macro) {
    static const char *const k_skip[] = {
        "IG_PP_CAT",
        "IG_GROW_CONST",
        "IG_VER_STR",
        "IG_CONTEXT_KEY",
        "IG_FROM_BP",
        "IG_UNTIL_BP",
        "IG_BELOW_BP"
    };
    for (size_t i = 0u; i < sizeof(k_skip) / sizeof(k_skip[0]); i++) {
        if (strcmp(macro, k_skip[i]) == 0) return true;
    }
    return false;
}

static bool api_data_has_sym_name(const char *api_txt, const char *name) {
    if (!api_txt || !name || !name[0]) return false;
    char pat[128];
    snprintf(pat, sizeof(pat), ".name = \"%s\"", name);
    return strstr(api_txt, pat) != NULL;
}

static void check_api_docs_coverage_drift(const char *root, const char *api_txt) {
    if (!api_txt) return;

    char core_dir[512];
    snprintf(core_dir, sizeof(core_dir), "%s/include/igni/core", root);
    DIR *cd = opendir(core_dir);
    if (cd) {
        struct dirent *ent;
        while ((ent = readdir(cd)) != NULL) {
            size_t nl = strlen(ent->d_name);
            if (nl < 3u || strcmp(ent->d_name + nl - 2u, ".h") != 0) continue;

            if (!doc_drift_skip_core_header(ent->d_name)) {
                char hpat[160];
                snprintf(hpat, sizeof(hpat), ".header = \"<igni/core/%.120s>\"", ent->d_name);
                if (strstr(api_txt, hpat) == NULL) {
                    char msg[512];
                    snprintf(msg, sizeof(msg),
                             "Public header include/igni/core/%.120s has 0 symbols in site_api_data.h "
                             "(add curated symbols in tools/gen_api_docs.c and run `make update-api-docs`)",
                             ent->d_name);
                    add_drift("examples/flagship_site/site_api_data.h", 0, "API_DOCS_COVERAGE_DRIFT", msg);
                }
            }

            char hpath[768];
            snprintf(hpath, sizeof(hpath), "%.460s/%.200s", core_dir, ent->d_name);
            FILE *fp = fopen(hpath, "r");
            if (!fp) continue;
            char line[1024];
            int lno = 0;
            while (fgets(line, (int)sizeof(line), fp)) {
                lno++;
                const char *p = line;
                while (*p == ' ' || *p == '\t') p++;
                if (strncmp(p, "#define", 7u) != 0) continue;
                p += 7;
                if (*p != ' ' && *p != '\t') continue;
                while (*p == ' ' || *p == '\t') p++;
                if (strncmp(p, "IG_", 3u) != 0) continue;
                const char *start = p;
                while (*p && (isupper((unsigned char)*p) || isdigit((unsigned char)*p) || *p == '_')) p++;
                if (*p != '(') continue;
                size_t mlen = (size_t)(p - start);
                if (mlen <= 3u || mlen >= 64u) continue;
                if (start[mlen - 1u] == '_') continue;
                char macro[64];
                memcpy(macro, start, mlen);
                macro[mlen] = '\0';
                if (doc_drift_skip_ig_macro(macro)) continue;
                if (!api_data_has_sym_name(api_txt, macro)) {
                    char msg[512];
                    snprintf(msg, sizeof(msg),
                             "Public macro '%s' from include/igni/core/%.120s:%d missing from site_api_data.h "
                             "(register in tools/gen_api_docs.c and run `make update-api-docs`)",
                             macro, ent->d_name, lno);
                    add_drift("examples/flagship_site/site_api_data.h", 0, "API_DOCS_COVERAGE_DRIFT", msg);
                }
            }
            fclose(fp);
        }
        closedir(cd);
    }

    char short_path[512];
    snprintf(short_path, sizeof(short_path), "%s/include/igni/short.h", root);
    FILE *sfp = fopen(short_path, "r");
    if (sfp) {
        char line[1024];
        int lno = 0;
        while (fgets(line, (int)sizeof(line), sfp)) {
            lno++;
            const char *p = line;
            while (*p == ' ' || *p == '\t') p++;
            if (strncmp(p, "#define", 7u) != 0) continue;
            p += 7;
            if (*p != ' ' && *p != '\t') continue;
            while (*p == ' ' || *p == '\t') p++;
            const char *start = p;
            while (*p && (isalnum((unsigned char)*p) || *p == '_')) p++;
            if (*p != '(') continue;
            size_t mlen = (size_t)(p - start);
            if (mlen == 0u || mlen >= 64u) continue;
            if (start[mlen - 1u] == '_') continue;
            char alias[64];
            memcpy(alias, start, mlen);
            alias[mlen] = '\0';
            if (strncmp(alias, "IG_SH_", 6u) == 0) continue;
            if (!api_data_has_sym_name(api_txt, alias)) {
                char msg[512];
                snprintf(msg, sizeof(msg),
                         "Short alias '%s' from include/igni/short.h:%d missing from site_api_data.h "
                         "(register in tools/gen_api_docs.c and run `make update-api-docs`)",
                         alias, lno);
                add_drift("examples/flagship_site/site_api_data.h", 0, "API_DOCS_COVERAGE_DRIFT", msg);
            }
        }
        fclose(sfp);
    }
}

static uint32_t parse_doc_meta_slugs(const char *meta_txt, char slugs[][48], uint32_t cap) {
    if (!meta_txt || cap == 0u) return 0u;
    const char *p = strstr(meta_txt, "k_site_doc_meta");
    if (!p) return 0u;
    p = strchr(p, '{');
    if (!p) return 0u;
    p++;
    uint32_t n = 0u;
    int depth = 1;
    while (*p && depth > 0 && n < cap) {
        if (*p == '{') {
            depth++;
            if (depth == 2) {
                p++;
                while (*p && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++;
                if (*p == '"') {
                    p++;
                    size_t i = 0u;
                    while (*p && *p != '"' && i + 1u < 48u) slugs[n][i++] = *p++;
                    slugs[n][i] = '\0';
                    if (i > 0u) n++;
                }
                continue;
            }
        } else if (*p == '}') {
            depth--;
        }
        p++;
    }
    return n;
}

static bool doc_slug_in_list(const char *slug, char slugs[][48], uint32_t count) {
    for (uint32_t i = 0u; i < count; i++) {
        if (strcmp(slug, slugs[i]) == 0) return true;
    }
    return false;
}

static void check_handbook_link_drift(const char *root, const char *api_txt,
                                      char slugs_out[][48], uint32_t slugs_cap,
                                      uint32_t *out_slug_count,
                                      uint32_t *out_comp_pages,
                                      uint32_t *out_comp_cat) {
    *out_slug_count = 0u;
    *out_comp_pages = 0u;
    *out_comp_cat   = 0u;

    char meta_p[512], docs_p[512];
    snprintf(meta_p, sizeof(meta_p), "%s/examples/flagship_site/site_nav_meta.h", root);
    snprintf(docs_p, sizeof(docs_p), "%s/examples/flagship_site/site_docs_data.h", root);

    char *meta_txt = read_file_text(meta_p);
    char *docs_txt = read_file_text(docs_p);

    uint32_t meta_doc_cnt = 0u, docs_doc_cnt = 0u, handbook_cnt = 0u, api_idx = 0u;
    if (meta_txt) {
        (void)doc_parse_define_u32(meta_txt, "SITE_DOC_COUNT", &meta_doc_cnt);
        (void)doc_parse_define_u32(meta_txt, "SITE_COMP_COUNT", out_comp_pages);
        (void)doc_parse_define_u32(meta_txt, "SITE_COMP_CATALOG_MAX", out_comp_cat);
        *out_slug_count = parse_doc_meta_slugs(meta_txt, slugs_out, slugs_cap);
        if (meta_doc_cnt > 0u && *out_slug_count != meta_doc_cnt) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "k_site_doc_meta has %u entries but SITE_DOC_COUNT is %u",
                     (unsigned)*out_slug_count, (unsigned)meta_doc_cnt);
            add_drift("examples/flagship_site/site_nav_meta.h", 0, "HANDBOOK_LINK_DRIFT", msg);
        }
    }
    if (docs_txt) {
        bool has_doc = doc_parse_define_u32(docs_txt, "SITE_DOC_COUNT", &docs_doc_cnt);
        bool has_hb  = doc_parse_define_u32(docs_txt, "SITE_DOC_HANDBOOK_COUNT", &handbook_cnt);
        bool has_api = doc_parse_define_u32(docs_txt, "SITE_DOC_API_IDX", &api_idx);
        if (meta_doc_cnt > 0u && has_doc && meta_doc_cnt != docs_doc_cnt) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "SITE_DOC_COUNT mismatch: site_nav_meta.h (%u) != site_docs_data.h (%u)",
                     (unsigned)meta_doc_cnt, (unsigned)docs_doc_cnt);
            add_drift("examples/flagship_site/site_docs_data.h", 0, "HANDBOOK_LINK_DRIFT", msg);
        }
        if (has_doc && has_hb && handbook_cnt + 1u != docs_doc_cnt) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "SITE_DOC_HANDBOOK_COUNT (%u) + 1 != SITE_DOC_COUNT (%u)",
                     (unsigned)handbook_cnt, (unsigned)docs_doc_cnt);
            add_drift("examples/flagship_site/site_docs_data.h", 0, "HANDBOOK_LINK_DRIFT", msg);
        }
        if (has_doc && has_api && api_idx + 1u != docs_doc_cnt) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "SITE_DOC_API_IDX (%u) + 1 != SITE_DOC_COUNT (%u)",
                     (unsigned)api_idx, (unsigned)docs_doc_cnt);
            add_drift("examples/flagship_site/site_docs_data.h", 0, "HANDBOOK_LINK_DRIFT", msg);
        }
    }

    if (api_txt && *out_slug_count > 0u) {
        const char *p = api_txt;
        while ((p = strstr(p, ".chapter_slug = \"")) != NULL) {
            p += strlen(".chapter_slug = \"");
            char slug[64];
            size_t i = 0u;
            while (*p && *p != '"' && i + 1u < sizeof(slug)) slug[i++] = *p++;
            slug[i] = '\0';
            if (slug[0] && !doc_slug_in_list(slug, slugs_out, *out_slug_count)) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "site_api_data.h .chapter_slug = \"%s\" does not match any slug in k_site_doc_meta[]",
                         slug);
                add_drift("examples/flagship_site/site_api_data.h", 0, "HANDBOOK_LINK_DRIFT", msg);
            }
        }
    }

    free(meta_txt);
    free(docs_txt);
}

static uint32_t count_json_substr_range(const char *start, const char *end, const char *needle) {
    if (!start || !end || end <= start || !needle || !needle[0]) return 0u;
    uint32_t n = 0u;
    size_t nlen = strlen(needle);
    const char *p = start;
    while (p + nlen <= end) {
        const char *m = strstr(p, needle);
        if (!m || m >= end) break;
        n++;
        p = m + nlen;
    }
    return n;
}

static void check_one_cli_doc_blob(const char *exe_path, const char *rel_label,
                                   char slugs[][48], uint32_t slug_count,
                                   uint32_t expected_api_syms,
                                   uint32_t expected_comp_pages,
                                   uint32_t expected_comp_cat) {
    if (!exe_path || access(exe_path, X_OK) != 0) return;
    char *buf = (char *)malloc(262144u);
    if (!buf) return;
    char *argv[] = { (char *)exe_path, "doc", "list", "--json", NULL };
    int rc = run_exec_capture(argv, buf, 262144u);
    if (rc != 0 || strstr(buf, "\"ok\":true") == NULL) {
        char msg[256];
        snprintf(msg, sizeof(msg), "%s doc list --json failed (rc=%d)", rel_label, rc);
        add_drift(rel_label, 0, "CLI_DOC_BLOB_DRIFT", msg);
        free(buf);
        return;
    }

    const char *docs_s = strstr(buf, "\"docs\":[");
    const char *cp_s   = strstr(buf, "\"component_pages\":[");
    const char *comp_s = strstr(buf, "\"components\":[");
    const char *api_s  = strstr(buf, "\"api_symbol_count\":");

    if (docs_s && cp_s && cp_s > docs_s) {
        for (uint32_t i = 0u; i < slug_count; i++) {
            if (strcmp(slugs[i], "api") == 0) continue;
            char pat[80];
            snprintf(pat, sizeof(pat), "\"slug\":\"%s\"", slugs[i]);
            const char *m = strstr(docs_s, pat);
            if (!m || m >= cp_s) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "%s compiled doc blob missing handbook slug '%s' (rebuild via `make bin/igni bin/musl/igni`)",
                         rel_label, slugs[i]);
                add_drift(rel_label, 0, "CLI_DOC_BLOB_DRIFT", msg);
            }
        }
    }

    if (expected_api_syms > 0u && api_s) {
        uint32_t got_syms = (uint32_t)strtoul(api_s + strlen("\"api_symbol_count\":"), NULL, 10);
        if (got_syms != expected_api_syms) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "%s compiled doc blob api_symbol_count (%u) != site_api_data.h SITE_API_SYM_COUNT (%u)",
                     rel_label, (unsigned)got_syms, (unsigned)expected_api_syms);
            add_drift(rel_label, 0, "CLI_DOC_BLOB_DRIFT", msg);
        }
    }

    if (expected_comp_pages > 0u && cp_s && comp_s && comp_s > cp_s) {
        uint32_t got_pages = count_json_substr_range(cp_s, comp_s, "\"slug\":");
        if (got_pages != expected_comp_pages) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "%s compiled doc blob component_pages (%u) != SITE_COMP_COUNT (%u)",
                     rel_label, (unsigned)got_pages, (unsigned)expected_comp_pages);
            add_drift(rel_label, 0, "CLI_DOC_BLOB_DRIFT", msg);
        }
    }

    if (expected_comp_cat > 0u && comp_s && api_s && api_s > comp_s) {
        uint32_t got_cat = count_json_substr_range(comp_s, api_s, "\"page\":");
        if (got_cat != expected_comp_cat) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "%s compiled doc blob components (%u) != SITE_COMP_CATALOG_MAX (%u)",
                     rel_label, (unsigned)got_cat, (unsigned)expected_comp_cat);
            add_drift(rel_label, 0, "CLI_DOC_BLOB_DRIFT", msg);
        }
    }

    free(buf);
}

static void check_docs_and_api_drift(const char *root) {
    char api_p[512];
    snprintf(api_p, sizeof(api_p), "%s/examples/flagship_site/site_api_data.h", root);
    char *api_txt = read_file_text(api_p);

    check_api_docs_coverage_drift(root, api_txt);

    char slugs[64][48];
    uint32_t slug_count = 0u, comp_pages = 0u, comp_cat = 0u;
    check_handbook_link_drift(root, api_txt, slugs, 64u, &slug_count, &comp_pages, &comp_cat);

    uint32_t expected_api_syms = 0u;
    if (api_txt) (void)doc_parse_define_u32(api_txt, "SITE_API_SYM_COUNT", &expected_api_syms);

    if (slug_count > 0u || expected_api_syms > 0u) {
        char bin_p[512], musl_p[512];
        snprintf(bin_p,  sizeof(bin_p),  "%s/bin/igni",      root);
        snprintf(musl_p, sizeof(musl_p), "%s/bin/musl/igni", root);
        check_one_cli_doc_blob(bin_p,  "bin/igni",      slugs, slug_count, expected_api_syms, comp_pages, comp_cat);
        check_one_cli_doc_blob(musl_p, "bin/musl/igni", slugs, slug_count, expected_api_syms, comp_pages, comp_cat);
    }

    free(api_txt);
}

#endif /* IGNI_DOCTOR_DOCS_H */
