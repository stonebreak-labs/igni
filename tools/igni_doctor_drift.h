/*
 * tools/igni_doctor_drift.h — Live metrics, docs, rebrand & component-registry drift checks
 * Included only by tools/igni_doctor.c (single-TU unity compilation).
 */
#ifndef IGNI_DOCTOR_DRIFT_H
#define IGNI_DOCTOR_DRIFT_H

static bool has_digit_arrow_delta(const char *line) {
    for (const char *p = line; *p; p++) {
        if (!isdigit((unsigned char)*p)) continue;
        const char *q = p;
        while (isdigit((unsigned char)*q)) q++;
        while (*q == ' ' || *q == '\t') q++;
        if ((q[0] == '-' && q[1] == '>') ||
            (memcmp(q, "\xE2\x86\x92", 3u) == 0)) {
            return true;
        }
    }
    return false;
}

static bool is_historical_doc_line(const char *line) {
    return strstr(line, "v0.4.") != NULL ||
           strstr(line, "v0.3.") != NULL ||
           strstr(line, "v0.2.") != NULL ||
           strstr(line, "v0.1.") != NULL ||
           strstr(line, "Previously in") != NULL ||
           has_digit_arrow_delta(line);
}

static void check_live_doc_counts(const char *root, uint32_t bench_comps, uint32_t live_icons) {
    static const char *const k_comp_docs[] = {
        "AGENTS.md",
        "README.md",
        "DESIGN-SYSTEM.md",
        "skills/igni-components/SKILL.md"
    };
    static const char *const k_icon_docs[] = {
        "AGENTS.md",
        "README.md",
        "DESIGN-SYSTEM.md",
        "skills/igni-craft/SKILL.md",
        "skills/igni-testing/SKILL.md",
        "skills/igni-components/SKILL.md",
        "skills/igni-shaders/SKILL.md",
        "skills/igni-backends/SKILL.md"
    };

    if (bench_comps > 0u) {
        for (size_t di = 0u; di < sizeof(k_comp_docs) / sizeof(k_comp_docs[0]); di++) {
            char fpath[512];
            snprintf(fpath, sizeof(fpath), "%s/%s", root, k_comp_docs[di]);
            FILE *fp = fopen(fpath, "r");
            if (!fp) continue;
            bool saw_live = false;
            char line[8192];
            int lno = 0;
            while (fgets(line, (int)sizeof(line), fp)) {
                lno++;
                if (is_historical_doc_line(line)) continue;
                for (const char *p = line; *p; p++) {
                    if (!isdigit((unsigned char)*p) || (p > line && (isalnum((unsigned char)p[-1]) || p[-1] == '~'))) {
                        continue;
                    }
                    char *endp = NULL;
                    unsigned long val = strtoul(p, &endp, 10);
                    if (!endp || endp == p) continue;
                    const char *q = endp;
                    while (*q == ' ' || *q == '\t') q++;
                    bool is_comp_phrase = false;
                    if (strncasecmp_ascii(q, "retained", 8u) == 0) {
                        const char *r = q + 8;
                        while (*r == ' ' || *r == '\t') r++;
                        if (strncasecmp_ascii(r, "component", 9u) == 0 ||
                            strncasecmp_ascii(r, "widget", 6u) == 0 ||
                            strncasecmp_ascii(r, "pure-c11", 8u) == 0 ||
                            strncasecmp_ascii(r, "igni", 4u) == 0) {
                            is_comp_phrase = true;
                        }
                    } else if (*endp == '-' && strncasecmp_ascii(endp + 1, "Component", 9u) == 0) {
                        is_comp_phrase = true;
                    } else if ((strncasecmp_ascii(q, "widgets", 7u) == 0 ||
                                strncasecmp_ascii(q, "components", 10u) == 0) &&
                               (p - line >= 4 && strncasecmp_ascii(p - 4, "all ", 4u) == 0)) {
                        is_comp_phrase = true;
                    }
                    if (is_comp_phrase && val >= 20ul && val <= 500ul) {
                        if ((uint32_t)val == bench_comps) {
                            saw_live = true;
                        } else {
                            char msg[256];
                            snprintf(msg, sizeof(msg),
                                     "Stale component count %lu in %s (expected live IG_BENCH_COMPONENT_COUNT=%u)",
                                     val, k_comp_docs[di], bench_comps);
                            add_drift(k_comp_docs[di], lno, "LIVE_COUNT_DRIFT", msg);
                        }
                    }
                    p = endp - 1;
                }
            }
            fclose(fp);
            if (!saw_live) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "%s does not mention live component count (%u retained components/widgets)",
                         k_comp_docs[di], bench_comps);
                add_drift(k_comp_docs[di], 0, "LIVE_COUNT_DRIFT", msg);
            }
        }
    }

    if (live_icons > 0u) {
        for (size_t di = 0u; di < sizeof(k_icon_docs) / sizeof(k_icon_docs[0]); di++) {
            char fpath[512];
            snprintf(fpath, sizeof(fpath), "%s/%s", root, k_icon_docs[di]);
            FILE *fp = fopen(fpath, "r");
            if (!fp) continue;
            char line[8192];
            int lno = 0;
            while (fgets(line, (int)sizeof(line), fp)) {
                lno++;
                if (is_historical_doc_line(line)) continue;
                if (find_substr_ci(line, "icon") == NULL) continue;
                for (const char *p = line; *p; p++) {
                    if (!isdigit((unsigned char)*p) || (p > line && (isalnum((unsigned char)p[-1]) || p[-1] == '~'))) {
                        continue;
                    }
                    char *endp = NULL;
                    unsigned long val = strtoul(p, &endp, 10);
                    if (!endp || endp == p) continue;
                    const char *q = endp;
                    while (*q == ' ' || *q == '\t') q++;
                    if (strncasecmp_ascii(q, "built-in", 8u) == 0 && val >= 16ul && val <= 512ul) {
                        if ((uint32_t)val != live_icons) {
                            char msg[256];
                            snprintf(msg, sizeof(msg),
                                     "Stale built-in icon count %lu in %s (expected live ig_types.h count %u)",
                                     val, k_icon_docs[di], live_icons);
                            add_drift(k_icon_docs[di], lno, "LIVE_COUNT_DRIFT", msg);
                        }
                    }
                    p = endp - 1;
                }
            }
            fclose(fp);
        }
    }
}

static void check_stale_code_claims(const char *root) {
    /* 1. Scan all flagship_site headers (except generated data headers) + tools/igni.c + tools/igni_schema.c */
    static const char *const k_stale_code_claims[] = {
        "41,776",
        "~41.8k",
        "304 KB native Linux",
        "10 C11 CLIs",
        "10 compiled command-line tools",
        "readable in an afternoon",
        "read and audit in an afternoon",
        "\"Layout passes: 0\"",
        "2.72 us",
        "35.5 ns",
        "0.035 us",
        "80.0 us",
        "69 KB",
        "756x Overflow",
        "Overview (38)",
        "38 retained",
        "38 Retained",
        "All 38 components",
        "Filter all 38",
        "Filter 38",
        "COMPONENTS (38)",
        "Component Wiki (38)",
        "32 resolution-independent",
        "38 widgets"
    };
    const size_t n_code_claims = sizeof(k_stale_code_claims) / sizeof(k_stale_code_claims[0]);

    char site_dir[512];
    snprintf(site_dir, sizeof(site_dir), "%s/examples/flagship_site", root);
    DIR *sd = opendir(site_dir);
    if (sd) {
        struct dirent *ent;
        while ((ent = readdir(sd)) != NULL) {
            size_t nl = strlen(ent->d_name);
            if (nl < 3u || strcmp(ent->d_name + nl - 2u, ".h") != 0) continue;
            if (strcmp(ent->d_name, "site_benchmarks_data.h") == 0 ||
                strcmp(ent->d_name, "site_api_data.h") == 0) continue;
            char fpath[768];
            snprintf(fpath, sizeof(fpath), "%.450s/%.200s", site_dir, ent->d_name);
            scan_file_for_stale_claims(fpath, k_stale_code_claims, n_code_claims);
        }
        closedir(sd);
    }

    static const char *const k_tool_files[] = {
        "tools/igni.c",
        "tools/igni_schema.c",
        "tools/igni_init_templates.h"
    };
    for (size_t i = 0u; i < sizeof(k_tool_files) / sizeof(k_tool_files[0]); i++) {
        char fpath[512];
        snprintf(fpath, sizeof(fpath), "%s/%s", root, k_tool_files[i]);
        scan_file_for_stale_claims(fpath, k_stale_code_claims, n_code_claims);
    }
}

static void check_stale_doc_metrics(const char *root, const char *musl_str) {
    /* 3. Verify README.md, DESIGN-SYSTEM.md, and skills/ match live IG_BENCH_IGNI_MUSL_STR and have no stale numbers */
    if (musl_str[0]) {
        static const char *const k_musl_size_docs[] = {
            "README.md",
            "DESIGN-SYSTEM.md",
            "skills/igni-testing/SKILL.md"
        };
        for (size_t i = 0u; i < sizeof(k_musl_size_docs) / sizeof(k_musl_size_docs[0]); i++) {
            char fpath[512];
            snprintf(fpath, sizeof(fpath), "%s/%s", root, k_musl_size_docs[i]);
            char *txt = read_file_text(fpath);
            if (!txt) continue;
            if (strstr(txt, musl_str) == NULL) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "%s does not match live IG_BENCH_IGNI_MUSL_STR ('%s')",
                         k_musl_size_docs[i], musl_str);
                add_drift(k_musl_size_docs[i], 0, "METRIC_DRIFT", msg);
            }
            free(txt);
        }
    }

    static const char *const k_stale_doc_metrics[] = {
        "278 KB",
        "410 KB",
        "348 KB",
        "206 KB",
        "11.9 ms",
        "2.4 ms",
        "4.45",
        "32 built-in",
        "229 auto-generated",
        "38 -> 48+",
        "38 \xE2\x86\x92 48+"
    };
    const size_t n_doc_stale = sizeof(k_stale_doc_metrics) / sizeof(k_stale_doc_metrics[0]);
    static const char *const k_metric_docs[] = {
        "README.md",
        "DESIGN-SYSTEM.md",
        "ROADMAP.md",
        "skills/igni-craft/SKILL.md",
        "skills/igni-testing/SKILL.md",
        "skills/igni-components/SKILL.md",
        "skills/igni-shaders/SKILL.md",
        "skills/igni-backends/SKILL.md"
    };
    for (size_t i = 0u; i < sizeof(k_metric_docs) / sizeof(k_metric_docs[0]); i++) {
        char fpath[512];
        snprintf(fpath, sizeof(fpath), "%s/%s", root, k_metric_docs[i]);
        scan_file_for_stale_claims(fpath, k_stale_doc_metrics, n_doc_stale);
    }

    static const char *const k_stale_v3_counts[] = {
        "42 retained",
        "42 Retained",
        "11 commands",
        " 11 CLI"
    };
    static const char *const k_v4_count_docs[] = {
        "AGENTS.md",
        "README.md",
        "DESIGN-SYSTEM.md",
        "skills/igni-craft/SKILL.md",
        "skills/igni-testing/SKILL.md",
        "skills/igni-components/SKILL.md",
        "skills/igni-shaders/SKILL.md",
        "skills/igni-backends/SKILL.md"
    };
    for (size_t i = 0u; i < sizeof(k_v4_count_docs) / sizeof(k_v4_count_docs[0]); i++) {
        char fpath[512];
        snprintf(fpath, sizeof(fpath), "%s/%s", root, k_v4_count_docs[i]);
        scan_file_for_stale_claims(fpath, k_stale_v3_counts,
                                   sizeof(k_stale_v3_counts) / sizeof(k_stale_v3_counts[0]));
    }
}

static void check_live_metrics_and_docs(const char *root, uint32_t schema_comp_count, uint32_t schema_tsv_rows) {
    check_stale_code_claims(root);

    /* 2. Parse live IG_BENCH_* macros from site_benchmarks_data.h & cross-check source of truth */
    char bench_path[512];
    snprintf(bench_path, sizeof(bench_path), "%s/examples/flagship_site/site_benchmarks_data.h", root);
    char *bench_txt = read_file_text(bench_path);
    if (!bench_txt) {
        add_drift(bench_path, 0, "BENCH_DATA_MISSING", "Missing site_benchmarks_data.h (run `make update-benchmarks`)");
        return;
    }

    char musl_str[32] = "";
    uint32_t bench_comps = 0u, bench_icons = 0u, bench_skills = 0u, bench_api_syms = 0u, bench_tools = 0u;
    uint32_t bench_doc_chapters = 0u;
    (void)doc_parse_define_str(bench_txt, "IG_BENCH_IGNI_MUSL_STR", musl_str, sizeof(musl_str));
    (void)doc_parse_define_u32(bench_txt, "IG_BENCH_COMPONENT_COUNT", &bench_comps);
    (void)doc_parse_define_u32(bench_txt, "IG_BENCH_ICON_COUNT", &bench_icons);
    (void)doc_parse_define_u32(bench_txt, "IG_BENCH_SKILL_COUNT", &bench_skills);
    (void)doc_parse_define_u32(bench_txt, "IG_BENCH_API_SYM_COUNT", &bench_api_syms);
    (void)doc_parse_define_u32(bench_txt, "IG_BENCH_DOC_CHAPTER_COUNT", &bench_doc_chapters);
    (void)doc_parse_define_u32(bench_txt, "IG_BENCH_TOOL_COUNT", &bench_tools);
    free(bench_txt);

    {
        #define IG_DOC_CNT_CLI_(name, usage, cli_sum, site_sum) 1u +
        const uint32_t live_cli_cmds = IG_CLI_COMMANDS(IG_DOC_CNT_CLI_) 0u;
        #undef IG_DOC_CNT_CLI_
        if (bench_tools > 0u && bench_tools != live_cli_cmds) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "IG_BENCH_TOOL_COUNT (%u) != tools/igni_cli_catalog.h command count (%u)",
                     bench_tools, live_cli_cmds);
            add_drift(bench_path, 0, "METRIC_DRIFT", msg);
        }
    }

    /* Verify SITE_COMP_CATALOG_MAX == bench_comps == schema_comp_count */
    {
        char meta_path[512];
        snprintf(meta_path, sizeof(meta_path), "%s/examples/flagship_site/site_nav_meta.h", root);
        char *st_txt = read_file_text(meta_path);
        const char *used_path = meta_path;
        char state_path[512];
        if (!st_txt) {
            snprintf(state_path, sizeof(state_path), "%s/examples/flagship_site/site_state.h", root);
            st_txt = read_file_text(state_path);
            used_path = state_path;
        }
        if (st_txt) {
            uint32_t cat_max = 0u;
            if (doc_parse_define_u32(st_txt, "SITE_COMP_CATALOG_MAX", &cat_max)) {
                if (bench_comps > 0u && cat_max != bench_comps) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "SITE_COMP_CATALOG_MAX (%u) != IG_BENCH_COMPONENT_COUNT (%u)",
                             cat_max, bench_comps);
                    add_drift(used_path, 0, "METRIC_DRIFT", msg);
                }
                if (schema_comp_count > 0u && schema_comp_count != cat_max) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "igni schema component_count (%u) != SITE_COMP_CATALOG_MAX (%u)",
                             schema_comp_count, cat_max);
                    add_drift(used_path, 0, "METRIC_DRIFT", msg);
                }
                if (schema_tsv_rows > 0u && schema_tsv_rows != cat_max) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "igni schema catalog TSV rows (%u) != SITE_COMP_CATALOG_MAX (%u)",
                             schema_tsv_rows, cat_max);
                    add_drift("tools/igni_init_templates.h", 0, "METRIC_DRIFT", msg);
                }
            }
            uint32_t live_docs = 0u;
            if (doc_parse_define_u32(st_txt, "SITE_DOC_COUNT", &live_docs) &&
                bench_doc_chapters != live_docs) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "IG_BENCH_DOC_CHAPTER_COUNT (%u) != SITE_DOC_COUNT (%u) — run `make update-benchmarks`",
                         bench_doc_chapters, live_docs);
                add_drift(bench_path, 0, "METRIC_DRIFT", msg);
            }
            free(st_txt);
        }
    }

    /* Verify live icon count, skill count, and API symbol count match site_benchmarks_data.h */
    uint32_t live_icons  = doc_count_icons(root);
    uint32_t live_skills = doc_count_skills(root);
    if (live_icons > 0u && bench_icons != live_icons) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "IG_BENCH_ICON_COUNT (%u) != ig_types.h built-in icon count (%u) — run `make update-benchmarks`",
                 bench_icons, live_icons);
        add_drift(bench_path, 0, "METRIC_DRIFT", msg);
    }
    if (live_skills > 0u && bench_skills != live_skills) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "IG_BENCH_SKILL_COUNT (%u) != skills SKILL.md count (%u) — run `make update-benchmarks`",
                 bench_skills, live_skills);
        add_drift(bench_path, 0, "METRIC_DRIFT", msg);
    }
    {
        char api_path[512];
        snprintf(api_path, sizeof(api_path), "%s/examples/flagship_site/site_api_data.h", root);
        char *api_txt = read_file_text(api_path);
        if (api_txt) {
            uint32_t live_syms = 0u;
            if (doc_parse_define_u32(api_txt, "SITE_API_SYM_COUNT", &live_syms) &&
                bench_api_syms != live_syms) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "IG_BENCH_API_SYM_COUNT (%u) != SITE_API_SYM_COUNT (%u) — run `make update-benchmarks`",
                         bench_api_syms, live_syms);
                add_drift(bench_path, 0, "METRIC_DRIFT", msg);
            }
            free(api_txt);
        }
    }

    check_stale_doc_metrics(root, musl_str);
    check_live_doc_counts(root, bench_comps, live_icons);
}

static void scan_file_for_stale_brand(const char *fpath) {
    FILE *fp = fopen(fpath, "r");
    if (!fp) return;
    static const char *const k_stale_brand[] = {
        "Ignite UI",
        "ignite-ui.dev",
        "libigniteui",
        "IUI_"
    };
    char line[4096];
    int lno = 0;
    while (fgets(line, (int)sizeof(line), fp)) {
        lno++;
        if (strstr(line, "legacy-clay-v0.3.0") != NULL) continue;
        for (size_t i = 0u; i < sizeof(k_stale_brand) / sizeof(k_stale_brand[0]); i++) {
            if (strstr(line, k_stale_brand[i]) != NULL) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "Stale pre-rebrand token '%s' found (use Igni / igni.stonebreak.dev / libigni / IG_)",
                         k_stale_brand[i]);
                add_drift(fpath, lno, "STALE_BRAND_REF", msg);
            }
        }
    }
    fclose(fp);
}

static void scan_dir_for_stale_brand(const char *dir_path, const char *skip_basename) {
    DIR *d = opendir(dir_path);
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        if (skip_basename && strcmp(ent->d_name, skip_basename) == 0) continue;
        char full[768];
        snprintf(full, sizeof(full), "%.460s/%.200s", dir_path, ent->d_name);
        struct stat st;
        if (stat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            scan_dir_for_stale_brand(full, skip_basename);
        } else if (S_ISREG(st.st_mode)) {
            size_t nl = strlen(ent->d_name);
            if ((nl > 2u && (strcmp(ent->d_name + nl - 2u, ".h") == 0 ||
                             strcmp(ent->d_name + nl - 2u, ".c") == 0)) ||
                (nl > 3u && strcmp(ent->d_name + nl - 3u, ".md") == 0)) {
                scan_file_for_stale_brand(full);
            }
        }
    }
    closedir(d);
}

static bool str_has_word_ci(const char *hay, size_t hay_len, const char *needle, size_t nlen) {
    if (!hay || !needle || nlen == 0u || nlen > hay_len) return false;
    for (size_t i = 0u; i + nlen <= hay_len; i++) {
        size_t j = 0u;
        while (j < nlen && tolower((unsigned char)hay[i + j]) == tolower((unsigned char)needle[j])) j++;
        if (j == nlen) {
            bool lb = (i == 0u) || !is_ident_c(hay[i - 1u]);
            bool rb = (i + nlen == hay_len) || !is_ident_c(hay[i + nlen]);
            if (lb && rb) return true;
        }
    }
    return false;
}

static bool comp_data_has_macro(const char *comp_txt, const char *macro) {
    if (!comp_txt || !macro || strncmp(macro, "IG_", 3u) != 0) return false;
    size_t clen = strlen(comp_txt);
    size_t mlen = strlen(macro);
    if (str_has_word_ci(comp_txt, clen, macro, mlen)) return true;

    const char *short_name = macro + 3;
    size_t slen = strlen(short_name);
    if (str_has_word_ci(comp_txt, clen, short_name, slen)) return true;

    char spaced[64];
    char collapsed[64];
    if (slen < sizeof(spaced)) {
        size_t ci = 0u;
        for (size_t i = 0u; i < slen; i++) {
            spaced[i] = (short_name[i] == '_') ? ' ' : short_name[i];
            if (short_name[i] != '_') collapsed[ci++] = short_name[i];
        }
        spaced[slen] = '\0';
        collapsed[ci] = '\0';
        if (str_has_word_ci(comp_txt, clen, spaced, slen)) return true;
        if (ci > 0u && str_has_word_ci(comp_txt, clen, collapsed, ci)) return true;
    }

    /* Multi-word match on a single line (e.g. IG_DND_LIST -> "Tree & DnD List") */
    const char *parts[8];
    size_t plens[8];
    size_t nparts = 0u;
    const char *q = short_name;
    while (*q && nparts < 8u) {
        const char *us = strchr(q, '_');
        size_t len = us ? (size_t)(us - q) : strlen(q);
        if (len > 0u) {
            parts[nparts] = q;
            plens[nparts] = len;
            nparts++;
        }
        if (!us) break;
        q = us + 1;
    }
    if (nparts < 2u) return false;

    const char *line = comp_txt;
    while (line && *line) {
        const char *nl = strchr(line, '\n');
        size_t llen = nl ? (size_t)(nl - line) : strlen(line);
        bool all_ok = true;
        for (size_t pi = 0u; pi < nparts; pi++) {
            if (!str_has_word_ci(line, llen, parts[pi], plens[pi])) {
                all_ok = false;
                break;
            }
        }
        if (all_ok) return true;
        if (!nl) break;
        line = nl + 1;
    }
    return false;
}

static bool is_non_widget_ig_macro(const char *macro) {
    static const char *const k_skip[] = {
        "IG_MOUNT", "IG_INTO", "IG_VIEW",
        "IG_COMPONENT", "IG_CALL_COMPONENT",
        "IG_CONTAINER", "IG_CALL_CONTAINER",
        "IG_SHOW", "IG_REACTIVE_SLOT",
        "IG_SWITCH", "IG_MATCH", "IG_MATCH_DEFAULT",
        "IG_FOR", "IG_FOR_SLICE", "IG_SLICE_AT",
        "IG_CONTEXT_KEY", "IG_PP_CAT", "IG_BATCH", "IG_UNTRACK",
        "IG_AUTO_CONST", "IG_FIT_CONST", "IG_PX_CONST", "IG_REM_CONST",
        "IG_PCT_CONST", "IG_FR_CONST", "IG_GROW_CONST",
        "IG_PAD_REM_CONST", "IG_PAD_XY_REM_CONST", "IG_PAD_TRBL_REM_CONST",
        "IG_PAD_PX_CONST", "IG_FROM_BP", "IG_UNTIL_BP", "IG_BELOW_BP",
        "IG_VER_STR"
    };
    for (size_t i = 0u; i < sizeof(k_skip) / sizeof(k_skip[0]); i++) {
        if (strcmp(macro, k_skip[i]) == 0) return true;
    }
    return false;
}

static bool is_base_builder_ig_macro(const char *macro) {
    static const char *const k_base[] = {
        "IG_BOX", "IG_ROW", "IG_COL", "IG_GRID", "IG_CARD",
        "IG_TEXT", "IG_TEXT_BIND", "IG_TEXT_SIG", "IG_ICON",
        "IG_SPACER", "IG_DIVIDER"
    };
    for (size_t i = 0u; i < sizeof(k_base) / sizeof(k_base[0]); i++) {
        if (strcmp(macro, k_base[i]) == 0) return true;
    }
    return false;
}

static void check_component_registry_drift(const char *root, const char *live_schema_txt) {
    char p_short[512], p_schema[512], p_skill[512], p_comp[512], core_dir[512];
    snprintf(p_short,  sizeof(p_short),  "%s/include/igni/short.h", root);
    snprintf(p_schema, sizeof(p_schema), "%s/tools/igni_init_templates.h", root);
    snprintf(p_skill,  sizeof(p_skill),  "%s/skills/igni-components/SKILL.md", root);
    snprintf(p_comp,   sizeof(p_comp),   "%s/examples/flagship_site/site_components_data.h", root);
    snprintf(core_dir, sizeof(core_dir), "%s/include/igni/core", root);

    char *short_txt  = read_file_text(p_short);
    char *schema_txt = read_file_text(p_schema);
    char *skill_txt  = read_file_text(p_skill);
    char *comp_txt   = read_file_text(p_comp);

    DIR *cd = opendir(core_dir);
    if (!cd) {
        add_drift("include/igni/core", 0, "MISSING_CORE_DIR", "Cannot open include/igni/core");
    } else {
        struct dirent *ent;
        while ((ent = readdir(cd)) != NULL) {
            size_t nl = strlen(ent->d_name);
            if (nl < 3u || strcmp(ent->d_name + nl - 2u, ".h") != 0) continue;
            char rel_hdr[256], hpath[768];
            snprintf(rel_hdr, sizeof(rel_hdr), "include/igni/core/%.200s", ent->d_name);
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
                if (mlen >= 6u && memcmp(start + mlen - 3u, "_IN", 3u) == 0) continue;

                char macro[64];
                memcpy(macro, start, mlen);
                macro[mlen] = '\0';

                if (is_non_widget_ig_macro(macro)) continue;

                if (short_txt && !line_has_symbol(short_txt, macro)) {
                    char msg[512];
                    snprintf(msg, sizeof(msg), "Component macro '%s' from %s:%d missing from include/igni/short.h",
                             macro, rel_hdr, lno);
                    add_drift("include/igni/short.h", 0, "COMPONENT_CATALOG_DRIFT", msg);
                }

                if (is_base_builder_ig_macro(macro)) {
                    /* Leaf helpers IG_TEXT_SIG, IG_ICON, IG_SPACER, IG_DIVIDER are short.h aliases; container/text builders must be in schema + skill */
                    if (strcmp(macro, "IG_TEXT_SIG") != 0 &&
                        strcmp(macro, "IG_ICON") != 0 &&
                        strcmp(macro, "IG_SPACER") != 0 &&
                        strcmp(macro, "IG_DIVIDER") != 0) {
                        if (schema_txt && !line_has_symbol(schema_txt, macro)) {
                            char msg[512];
                            snprintf(msg, sizeof(msg), "Core builder '%s' from %s:%d missing from tools/igni_init_templates.h (igni schema)",
                                     macro, rel_hdr, lno);
                            add_drift("tools/igni_init_templates.h", 0, "COMPONENT_CATALOG_DRIFT", msg);
                        }
                        if (skill_txt && !line_has_symbol(skill_txt, macro)) {
                            char msg[512];
                            snprintf(msg, sizeof(msg), "Core builder '%s' from %s:%d missing from skills/igni-components/SKILL.md",
                                     macro, rel_hdr, lno);
                            add_drift("skills/igni-components/SKILL.md", 0, "COMPONENT_CATALOG_DRIFT", msg);
                        }
                    }
                    continue;
                }

                if (schema_txt && !line_has_symbol(schema_txt, macro)) {
                    char msg[512];
                    snprintf(msg, sizeof(msg), "Component macro '%s' from %s:%d missing from tools/igni_init_templates.h (igni schema)",
                             macro, rel_hdr, lno);
                    add_drift("tools/igni_init_templates.h", 0, "COMPONENT_CATALOG_DRIFT", msg);
                } else if (live_schema_txt && !line_has_symbol(live_schema_txt, macro)) {
                    char msg[512];
                    snprintf(msg, sizeof(msg), "Component macro '%s' from %s:%d missing from compiled `igni schema` output (rebuild bin/igni)",
                             macro, rel_hdr, lno);
                    add_drift("igni schema", 0, "COMPONENT_CATALOG_DRIFT", msg);
                }
                if (skill_txt && !line_has_symbol(skill_txt, macro)) {
                    char msg[512];
                    snprintf(msg, sizeof(msg), "Component macro '%s' from %s:%d missing from skills/igni-components/SKILL.md",
                             macro, rel_hdr, lno);
                    add_drift("skills/igni-components/SKILL.md", 0, "COMPONENT_CATALOG_DRIFT", msg);
                }
                if (comp_txt && !comp_data_has_macro(comp_txt, macro)) {
                    char msg[512];
                    snprintf(msg, sizeof(msg), "Component macro '%s' from %s:%d missing from examples/flagship_site/site_components_data.h",
                             macro, rel_hdr, lno);
                    add_drift("examples/flagship_site/site_components_data.h", 0, "COMPONENT_CATALOG_DRIFT", msg);
                }
            }
            fclose(fp);
        }
        closedir(cd);
    }

    free(short_txt);
    free(schema_txt);
    free(skill_txt);
    free(comp_txt);
}

static void check_rebrand_drift(const char *root) {
    char p[512];
    snprintf(p, sizeof(p), "%s/include/igni", root);
    scan_dir_for_stale_brand(p, NULL);
    snprintf(p, sizeof(p), "%s/examples/flagship_site", root);
    scan_dir_for_stale_brand(p, NULL);
    snprintf(p, sizeof(p), "%s/tools", root);
    scan_dir_for_stale_brand(p, "igni_doctor_drift.h");
    snprintf(p, sizeof(p), "%s/skills", root);
    scan_dir_for_stale_brand(p, NULL);

    /* Verify opt-in short-names header exists and exposes core declarative aliases */
    snprintf(p, sizeof(p), "%s/include/igni/short.h", root);
    char *sh = read_file_text(p);
    if (!sh) {
        add_drift("include/igni/short.h", 0, "MISSING_FILE", "Missing opt-in short-names header include/igni/short.h");
    } else {
        if (!strstr(sh, "IG_MOUNT") || !strstr(sh, "IG_BOX") || !strstr(sh, "IG_BUTTON")) {
            add_drift("include/igni/short.h", 0, "HEADER_DRIFT", "include/igni/short.h missing core IG_* short aliases");
        }
        free(sh);
    }
}

static void check_file_contains_version(const char *root, const char *relpath, const char *needle) {
    char fpath[512];
    snprintf(fpath, sizeof(fpath), "%s/%s", root, relpath);
    char *txt = read_file_text(fpath);
    if (!txt) {
        add_drift(relpath, 0, "MISSING_FILE", "Expected release file does not exist");
        return;
    }
    if (strstr(txt, needle) == NULL) {
        char msg[256];
        snprintf(msg, sizeof(msg), "%s missing current release tag '%s'", relpath, needle);
        add_drift(relpath, 0, "VERSION_DRIFT", msg);
    }
    free(txt);
}

#endif /* IGNI_DOCTOR_DRIFT_H */
