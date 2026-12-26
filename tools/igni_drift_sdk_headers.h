#ifndef IGNI_DRIFT_SDK_HEADERS_H
#define IGNI_DRIFT_SDK_HEADERS_H

/*
 * tools/igni_drift_sdk_headers.h — Out-of-Tree Pure-C11 Public SDK Header & Studio SDK Gate
 *
 * 1. Compiles isolated external pure-C11 consumer translation units (<igni/igni.h>
 *    alone and <igni/igni.h> + <igni/short.h>) across gcc, clang, and musl-gcc
 *    under strict -std=c11 -Wpedantic -Wshadow -Wstrict-prototypes -Werror so
 *    public SDK headers never regress for external C11 consumers.
 * 2. Verifies site/studio/sdk_headers.json matches fresh bin/studio-pack-sdk output
 *    byte-for-byte so public header changes never silently desync #/studio (STUDIO_SDK_DRIFT).
 * 3. Parses all `static inline` and `IG_ALWAYS_INLINE_` function definitions in
 *    `include/igni/core/` headers and verifies every external `ig_*` callee appears as
 *    `--export-if-defined=<sym>` in `examples/flagship_site/wasm_exports.rsp`
 *    (STUDIO_WASM_EXPORT_DRIFT) so cc.wasm and stripped igni-site guest linking never break.
 */

static bool drift_has_tool_in_path_(const char *bin) {
    const char *path = getenv("PATH");
    if (!path || !bin || !bin[0]) return false;
    char cand[512];
    const char *p = path;
    while (*p) {
        const char *col = strchr(p, ':');
        size_t dlen = col ? (size_t)(col - p) : strlen(p);
        if (dlen > 0u && dlen + strlen(bin) + 2u < sizeof(cand)) {
            memcpy(cand, p, dlen);
            cand[dlen] = '/';
            strcpy(cand + dlen + 1u, bin);
            if (access(cand, X_OK) == 0) return true;
        }
        if (!col) break;
        p = col + 1;
    }
    return false;
}

static int drift_cmp_cstr_ptr_(const void *a, const void *b) {
    const char *const *sa = (const char *const *)a;
    const char *const *sb = (const char *const *)b;
    return strcmp(*sa, *sb);
}

static size_t drift_collect_sorted_headers_(const char *dir_path, char **out, size_t cap) {
    DIR *d = opendir(dir_path);
    if (!d) return 0u;
    size_t n = 0u;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && n < cap) {
        size_t nl = strlen(ent->d_name);
        if (nl < 3u || strcmp(ent->d_name + nl - 2u, ".h") != 0) continue;
        char *cp = (char *)malloc(nl + 1u);
        if (!cp) break;
        memcpy(cp, ent->d_name, nl + 1u);
        out[n++] = cp;
    }
    closedir(d);
    if (n > 1u) qsort(out, n, sizeof(char *), drift_cmp_cstr_ptr_);
    return n;
}

static void check_studio_sdk_drift_(const char *root, const char *tmp_dir) {
    char pack_bin[512], sdk_json[512];
    snprintf(pack_bin, sizeof(pack_bin), "%s/bin/studio-pack-sdk", root);
    snprintf(sdk_json, sizeof(sdk_json), "%s/site/studio/sdk_headers.json", root);
    if (access(pack_bin, X_OK) != 0) return;
    if (access(sdk_json, R_OK) != 0) {
        add_drift("site/studio/sdk_headers.json", 0, "STUDIO_SDK_DRIFT",
                  "Missing site/studio/sdk_headers.json (run `make studio-sdk`)");
        return;
    }

    char core_dir[512], st_dir[512], tmp_json[512];
    snprintf(core_dir, sizeof(core_dir), "%s/include/igni/core", root);
    snprintf(st_dir,   sizeof(st_dir),   "%s/src/backends/wasm/studio_inc", root);
    snprintf(tmp_json, sizeof(tmp_json), "%s/sdk_headers_check.json", tmp_dir);

    char *core_names[128];
    char *st_names[64];
    size_t n_core = drift_collect_sorted_headers_(core_dir, core_names, 128u);
    size_t n_st   = drift_collect_sorted_headers_(st_dir,   st_names,   64u);

    char *argv[220];
    char *owned[210];
    size_t n_owned = 0u;
    int argc = 0;
    argv[argc++] = pack_bin;
    argv[argc++] = tmp_json;

    char m_igni[640], m_short[640], m_sys[640];
    snprintf(m_igni,  sizeof(m_igni),  "usr/include/igni/igni.h=%s/include/igni/igni.h", root);
    snprintf(m_short, sizeof(m_short), "usr/include/igni/short.h=%s/include/igni/short.h", root);
    snprintf(m_sys,   sizeof(m_sys),   "usr/include/sys/types.h=%s/src/backends/wasm/studio_inc/sys/types.h", root);
    argv[argc++] = m_igni;
    argv[argc++] = m_short;

    for (size_t i = 0u; i < n_core && argc < 216 && n_owned < 208u; i++) {
        char *m = (char *)malloc(768u);
        if (!m) break;
        snprintf(m, 768u, "usr/include/igni/core/%.160s=%.400s/include/igni/core/%.160s",
                 core_names[i], root, core_names[i]);
        owned[n_owned++] = m;
        argv[argc++] = m;
    }
    for (size_t i = 0u; i < n_st && argc < 216 && n_owned < 208u; i++) {
        char *m = (char *)malloc(768u);
        if (!m) break;
        snprintf(m, 768u, "usr/include/%.160s=%.400s/src/backends/wasm/studio_inc/%.160s",
                 st_names[i], root, st_names[i]);
        owned[n_owned++] = m;
        argv[argc++] = m;
    }
    argv[argc++] = m_sys;
    argv[argc]   = NULL;

    char obuf[512] = "";
    if (run_exec_capture(argv, obuf, sizeof(obuf)) != 0) {
        char msg[512];
        snprintf(msg, sizeof(msg), "bin/studio-pack-sdk failed during STUDIO_SDK_DRIFT check: %.320s", obuf);
        add_drift("site/studio/sdk_headers.json", 0, "STUDIO_SDK_DRIFT", msg);
    } else {
        size_t cur_len = 0u, fresh_len = 0u;
        uint8_t *cur_b   = read_file_bytes(sdk_json, &cur_len);
        uint8_t *fresh_b = read_file_bytes(tmp_json, &fresh_len);
        if (!cur_b || !fresh_b || cur_len != fresh_len || memcmp(cur_b, fresh_b, cur_len) != 0) {
            add_drift("site/studio/sdk_headers.json", 0, "STUDIO_SDK_DRIFT",
                      "site/studio/sdk_headers.json is out of date with public headers (run `make studio-sdk`)");
        } else {
            /* Guard against xcc O(N^2) include-guard regression (~2.0s -> ~115ms) */
            if (cur_len > 290000u) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "site/studio/sdk_headers.json (%zu B > 290000 B cap) grew past pre-flattened Studio budget",
                         cur_len);
                add_drift("site/studio/sdk_headers.json", 0, "STUDIO_SDK_BLOAT", msg);
            }
            char *as_txt = (char *)malloc(cur_len + 1u);
            if (as_txt) {
                memcpy(as_txt, cur_b, cur_len);
                as_txt[cur_len] = '\0';
                if (strstr(as_txt, "#include \\\"core/ig_") != NULL) {
                    add_drift("site/studio/sdk_headers.json", 0, "STUDIO_SDK_UNFLATTENED",
                              "usr/include/igni/igni.h in sdk_headers.json still contains unflattened #include \"core/ig_*.h\" directives");
                }
                free(as_txt);
            }
        }
        free(cur_b);
        free(fresh_b);
    }

    unlink(tmp_json);
    for (size_t i = 0u; i < n_owned; i++) free(owned[i]);
    for (size_t i = 0u; i < n_core;  i++) free(core_names[i]);
    for (size_t i = 0u; i < n_st;    i++) free(st_names[i]);
}

typedef struct {
    char **items;
    size_t count;
    size_t cap;
} drift_sym_set_t;

static bool drift_sym_set_has_(const drift_sym_set_t *s, const char *name) {
    for (size_t i = 0u; i < s->count; i++) {
        if (strcmp(s->items[i], name) == 0) return true;
    }
    return false;
}

static void drift_sym_set_add_(drift_sym_set_t *s, const char *name, size_t len) {
    if (!name || len == 0u) return;
    char tmp[128];
    if (len >= sizeof(tmp)) return;
    memcpy(tmp, name, len);
    tmp[len] = '\0';
    if (drift_sym_set_has_(s, tmp)) return;
    if (s->count >= s->cap) {
        size_t ncap = s->cap ? (s->cap * 2u) : 128u;
        char **ni = (char **)realloc(s->items, ncap * sizeof(char *));
        if (!ni) return;
        s->items = ni;
        s->cap   = ncap;
    }
    char *cp = (char *)malloc(len + 1u);
    if (!cp) return;
    memcpy(cp, tmp, len + 1u);
    s->items[s->count++] = cp;
}

static void drift_sym_set_free_(drift_sym_set_t *s) {
    for (size_t i = 0u; i < s->count; i++) free(s->items[i]);
    free(s->items);
    s->items = NULL;
    s->count = 0u;
    s->cap   = 0u;
}

static bool drift_is_ident_char_(unsigned char c) {
    return isalnum(c) || c == '_';
}

/* Strip C comments, string/char literal bodies, and preprocessor directives into spaces
 * (preserving newlines) so inline function parsing is immune to comments, strings & macros. */
static char *drift_sanitize_header_c_(const char *src) {
    if (!src) return NULL;
    size_t len = strlen(src);
    char *out = (char *)malloc(len + 1u);
    if (!out) return NULL;
    size_t i = 0u;
    bool at_line_start = true;
    while (i < len) {
        char c = src[i];
        if (c == '/' && i + 1u < len && src[i + 1u] == '*') {
            out[i++] = ' ';
            out[i++] = ' ';
            while (i < len) {
                if (src[i] == '*' && i + 1u < len && src[i + 1u] == '/') {
                    out[i++] = ' ';
                    out[i++] = ' ';
                    break;
                }
                out[i] = (src[i] == '\n') ? '\n' : ' ';
                i++;
            }
            continue;
        }
        if (c == '/' && i + 1u < len && src[i + 1u] == '/') {
            while (i < len && src[i] != '\n') out[i++] = ' ';
            continue;
        }
        if (at_line_start && c == '#') {
            bool cont = false;
            while (i < len) {
                if (src[i] == '\n') {
                    out[i++] = '\n';
                    if (!cont) break;
                    cont = false;
                    continue;
                }
                if (src[i] == '\\' && i + 1u < len &&
                    (src[i + 1u] == '\n' || (src[i + 1u] == '\r' && i + 2u < len && src[i + 2u] == '\n'))) {
                    cont = true;
                }
                out[i++] = ' ';
            }
            at_line_start = true;
            continue;
        }
        if (c == '"' || c == '\'') {
            char q = c;
            out[i++] = ' ';
            while (i < len) {
                if (src[i] == '\\' && i + 1u < len) {
                    out[i++] = ' ';
                    out[i] = (src[i] == '\n') ? '\n' : ' ';
                    i++;
                    continue;
                }
                if (src[i] == q) {
                    out[i++] = ' ';
                    break;
                }
                out[i] = (src[i] == '\n') ? '\n' : ' ';
                i++;
            }
            at_line_start = false;
            continue;
        }
        out[i++] = c;
        if (c == '\n') {
            at_line_start = true;
        } else if (c != ' ' && c != '\t' && c != '\r') {
            at_line_start = false;
        }
    }
    out[len] = '\0';
    return out;
}

static bool drift_match_kw_(const char *s, size_t pos, const char *kw) {
    size_t klen = strlen(kw);
    if (pos > 0u && drift_is_ident_char_((unsigned char)s[pos - 1u])) return false;
    if (strncmp(s + pos, kw, klen) != 0) return false;
    if (drift_is_ident_char_((unsigned char)s[pos + klen])) return false;
    return true;
}

static size_t drift_skip_ws_(const char *s, size_t pos) {
    while (s[pos] && isspace((unsigned char)s[pos])) pos++;
    return pos;
}

static size_t drift_skip_balanced_(const char *s, size_t pos, char open_ch, char close_ch) {
    if (s[pos] != open_ch) return pos;
    int depth = 0;
    while (s[pos]) {
        if (s[pos] == open_ch) depth++;
        else if (s[pos] == close_ch) {
            depth--;
            if (depth == 0) return pos + 1u;
        }
        pos++;
    }
    return pos;
}

/* Parse inline definitions in sanitized header text.
 * If collect_only is true, inserts defined function names into inline_defs.
 * Otherwise scans each inline body for external ig_* calls missing from exported_syms
 * (and missing from site/igni_site.wasm function exports when site_exports is non-NULL). */
static void drift_scan_inline_header_(const char *san, const char *hdr_name,
                                      bool collect_only,
                                      drift_sym_set_t *inline_defs,
                                      const drift_sym_set_t *exported_syms,
                                      const wasm_sym_list_t *site_exports,
                                      drift_sym_set_t *reported_missing) {
    size_t len = strlen(san);
    size_t i = 0u;
    while (i < len) {
        size_t sig_start = 0u;
        if (drift_match_kw_(san, i, "IG_ALWAYS_INLINE_")) {
            sig_start = i + strlen("IG_ALWAYS_INLINE_");
        } else if (drift_match_kw_(san, i, "static")) {
            size_t j = drift_skip_ws_(san, i + 6u);
            if (drift_match_kw_(san, j, "inline")) {
                sig_start = j + 6u;
            }
        }
        if (sig_start == 0u) {
            i++;
            continue;
        }

        /* Scan forward from sig_start to find fn_name(...){...} or prototype ';'.
         * If an #if/#else pair leaves two duplicate headers before '{', restart on the second. */
        size_t p = sig_start;
        char fn_name[128] = "";
        size_t body_open = 0u;
        bool aborted_restart = false;

        while (p < len) {
            p = drift_skip_ws_(san, p);
            if (p >= len) break;
            if (drift_match_kw_(san, p, "IG_ALWAYS_INLINE_") ||
                (drift_match_kw_(san, p, "static") &&
                 drift_match_kw_(san, drift_skip_ws_(san, p + 6u), "inline"))) {
                i = p;
                aborted_restart = true;
                break;
            }
            if (san[p] == ';') {
                p++;
                break;
            }
            if (san[p] == '{') {
                body_open = p;
                break;
            }
            if (drift_match_kw_(san, p, "__attribute__")) {
                p = drift_skip_ws_(san, p + strlen("__attribute__"));
                p = drift_skip_balanced_(san, p, '(', ')');
                continue;
            }
            if (isalpha((unsigned char)san[p]) || san[p] == '_') {
                size_t id_start = p;
                while (p < len && drift_is_ident_char_((unsigned char)san[p])) p++;
                size_t id_len = p - id_start;
                size_t after = drift_skip_ws_(san, p);
                if (after < len && san[after] == '(' && fn_name[0] == '\0') {
                    if (id_len < sizeof(fn_name)) {
                        memcpy(fn_name, san + id_start, id_len);
                        fn_name[id_len] = '\0';
                    }
                    p = drift_skip_balanced_(san, after, '(', ')');
                    continue;
                }
                continue;
            }
            if (san[p] == '(') {
                p = drift_skip_balanced_(san, p, '(', ')');
                continue;
            }
            p++;
        }

        if (aborted_restart) continue;
        if (body_open == 0u || fn_name[0] == '\0') {
            i = (p > i) ? p : (i + 1u);
            continue;
        }

        size_t body_end = drift_skip_balanced_(san, body_open, '{', '}');
        if (collect_only) {
            drift_sym_set_add_(inline_defs, fn_name, strlen(fn_name));
        } else {
            size_t k = body_open + 1u;
            while (k + 3u < body_end) {
                if (san[k] == 'i' && san[k + 1u] == 'g' && san[k + 2u] == '_' &&
                    (k == 0u || !drift_is_ident_char_((unsigned char)san[k - 1u]))) {
                    /* Ignore struct member access (.ig_foo or ->ig_foo) */
                    size_t prev = k;
                    while (prev > body_open && isspace((unsigned char)san[prev - 1u])) prev--;
                    bool is_member = (prev > body_open &&
                                      (san[prev - 1u] == '.' ||
                                       (san[prev - 1u] == '>' && prev >= 2u && san[prev - 2u] == '-')));
                    size_t id_start = k;
                    while (k < body_end && drift_is_ident_char_((unsigned char)san[k])) k++;
                    size_t id_len = k - id_start;
                    size_t after = drift_skip_ws_(san, k);
                    if (!is_member && after < body_end && san[after] == '(' && id_len < 128u) {
                        char callee[128];
                        memcpy(callee, san + id_start, id_len);
                        callee[id_len] = '\0';
                        if (!drift_sym_set_has_(inline_defs, callee) &&
                            !drift_sym_set_has_(reported_missing, callee)) {
                            bool in_rsp  = drift_sym_set_has_(exported_syms, callee);
                            bool in_wasm = (!site_exports) || wasm_exports_has(site_exports, callee, 0);
                            if (!in_rsp) {
                                drift_sym_set_add_(reported_missing, callee, id_len);
                                char msg[512];
                                snprintf(msg, sizeof(msg),
                                         "Inline function '%.64s' in include/igni/core/%.64s calls external '%.64s' "
                                         "missing '--export-if-defined=%.64s' in examples/flagship_site/wasm_exports.rsp",
                                         fn_name, hdr_name, callee, callee);
                                add_drift("examples/flagship_site/wasm_exports.rsp", 0,
                                          "STUDIO_WASM_EXPORT_DRIFT", msg);
                            } else if (!in_wasm) {
                                drift_sym_set_add_(reported_missing, callee, id_len);
                                char msg[512];
                                snprintf(msg, sizeof(msg),
                                         "Inline function '%.64s' in include/igni/core/%.64s calls external '%.64s' "
                                         "which is absent from site/igni_site.wasm exports (was stripped or not linked)",
                                         fn_name, hdr_name, callee);
                                add_drift("site/igni_site.wasm", 0,
                                          "STUDIO_WASM_EXPORT_DRIFT", msg);
                            }
                        }
                    }
                    continue;
                }
                k++;
            }
        }
        i = (body_end > i) ? body_end : (i + 1u);
    }
}

static void check_studio_wasm_export_drift_(const char *root) {
    char rsp_path[512];
    snprintf(rsp_path, sizeof(rsp_path), "%s/examples/flagship_site/wasm_exports.rsp", root);
    char *rsp_txt = read_file_text(rsp_path);
    if (!rsp_txt) {
        add_drift("examples/flagship_site/wasm_exports.rsp", 0, "STUDIO_WASM_EXPORT_DRIFT",
                  "Missing examples/flagship_site/wasm_exports.rsp");
        return;
    }

    drift_sym_set_t exported = {0};
    const char *prefix = "--export-if-defined=";
    size_t plen = strlen(prefix);
    const char *p = rsp_txt;
    while (*p) {
        const char *eol = strchr(p, '\n');
        const char *end = eol ? eol : (p + strlen(p));
        while (p < end && (*p == ' ' || *p == '\t')) p++;
        if ((size_t)(end - p) > plen && strncmp(p, prefix, plen) == 0) {
            const char *s = p + plen;
            const char *se = s;
            while (se < end && drift_is_ident_char_((unsigned char)*se)) se++;
            if (se > s) drift_sym_set_add_(&exported, s, (size_t)(se - s));
        }
        if (!eol) break;
        p = eol + 1;
    }
    free(rsp_txt);

    wasm_sym_list_t site_exports = {0};
    bool has_site_exports = false;
    {
        char site_wasm_p[512];
        snprintf(site_wasm_p, sizeof(site_wasm_p), "%s/site/igni_site.wasm", root);
        size_t slen = 0u;
        uint8_t *sbytes = read_file_bytes(site_wasm_p, &slen);
        if (sbytes) {
            has_site_exports = wasm_parse_sections(sbytes, slen, NULL, &site_exports);
            free(sbytes);
        }
    }

    char core_dir[512];
    snprintf(core_dir, sizeof(core_dir), "%s/include/igni/core", root);
    char *core_names[128];
    char *sanitized[128];
    size_t n_core = drift_collect_sorted_headers_(core_dir, core_names, 128u);

    drift_sym_set_t inline_defs = {0};
    drift_sym_set_t reported    = {0};

    for (size_t i = 0u; i < n_core; i++) {
        char fpath[768];
        snprintf(fpath, sizeof(fpath), "%.450s/%.200s", core_dir, core_names[i]);
        char *raw = read_file_text(fpath);
        sanitized[i] = raw ? drift_sanitize_header_c_(raw) : NULL;
        free(raw);
        if (sanitized[i]) {
            drift_scan_inline_header_(sanitized[i], core_names[i], true,
                                      &inline_defs, &exported, NULL, &reported);
        }
    }
    for (size_t i = 0u; i < n_core; i++) {
        if (sanitized[i]) {
            drift_scan_inline_header_(sanitized[i], core_names[i], false,
                                      &inline_defs, &exported,
                                      has_site_exports ? &site_exports : NULL, &reported);
            free(sanitized[i]);
        }
        free(core_names[i]);
    }

    wasm_sym_list_free(&site_exports);
    drift_sym_set_free_(&exported);
    drift_sym_set_free_(&inline_defs);
    drift_sym_set_free_(&reported);
}

static void check_public_sdk_consumer_headers(const char *root) {
    char inc_flag[512];
    snprintf(inc_flag, sizeof(inc_flag), "-I%s/include", root);

    char tmp_dir[] = "/tmp/igni_sdk_hdr_XXXXXX";
    if (!mkdtemp(tmp_dir)) return;

    char explicit_c_path[512], short_c_path[512];
    snprintf(explicit_c_path, sizeof(explicit_c_path), "%s/consumer_explicit.c", tmp_dir);
    snprintf(short_c_path, sizeof(short_c_path), "%s/consumer_short.c", tmp_dir);

    FILE *fe = fopen(explicit_c_path, "w");
    if (fe) {
        fputs(
            "#include <igni/igni.h>\n"
            "static const ig_len_t   k_sdk_len   = IG_PX_CONST(-12.5f);\n"
            "static const ig_len_t   k_sdk_clamp = IG_REM_CONST(1e6f);\n"
            "static const ig_len_t   k_sdk_auto  = IG_AUTO_CONST;\n"
            "static const ig_len_t   k_sdk_fit   = IG_FIT_CONST;\n"
            "static const ig_edges_t k_sdk_pad   = IG_PAD_XY_REM_CONST(0.75f, 0.25f);\n"
            "static const ig_box_t   k_sdk_box   = {\n"
            "    .w = IG_PCT_CONST(100.0f), .h = IG_GROW_CONST(1.0f), .pad = IG_PAD_REM_CONST(0.5f),\n"
            "    .bg_tok = IG_TOK_SURFACE_CARD\n"
            "};\n"
            "static void explicit_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
            "    (void)ud; (void)k_sdk_len; (void)k_sdk_clamp; (void)k_sdk_auto;\n"
            "    (void)k_sdk_fit; (void)k_sdk_pad; (void)k_sdk_box;\n"
            "    ig_node_t r = ig_win_root(ctx, win);\n"
            "    ig_builder_mount_begin(ctx, r);\n"
            "    float vals[2] = { 1.0f, 2.0f };\n"
            "    int idx = 0;\n"
            "    ig_len_t   l1 = ig_px(vals[idx++]);\n"
            "    ig_edges_t p  = ig_pad_rem(vals[idx++]);\n"
            "    (void)l1; (void)p;\n"
            "    ig_text_t ts = { .role = IG_TYPE_H2 };\n"
            "    ig_build_text(ctx, \"Hello Pure-C11 SDK\", &ts);\n"
            "    ig_builder_mount_end(ctx);\n"
            "}\n"
            "int explicit_entry(int argc, char **argv);\n"
            "int explicit_entry(int argc, char **argv) {\n"
            "    ig_app_desc_t d = { .title = \"SDK\", .on_mount = explicit_mount };\n"
            "    return ig_app_run(&d, argc, argv);\n"
            "}\n",
            fe);
        fclose(fe);
    }

    FILE *fs = fopen(short_c_path, "w");
    if (fs) {
        fputs(
            "#include <igni/igni.h>\n"
            "#include <igni/short.h>\n"
            "typedef struct { const char *title; ig_len_t gap; } sdk_row_t;\n"
            "COMPONENT(sdk_my_row, sdk_row_t, ctx, s) {\n"
            "    ROW(.gap = ig_len_unit(s->gap) != IG_LEN_AUTO ? s->gap : rem(0.5f)) {\n"
            "        TEXT(s->title ? s->title : \"Default\");\n"
            "    }\n"
            "}\n"
            "#define MY_ROW(...) CALL_COMPONENT(sdk_my_row, sdk_row_t, __VA_ARGS__)\n"
            "typedef struct { const char *title; } sdk_sec_t;\n"
            "CONTAINER(sdk_my_sec, sdk_sec_t, ctx, s) {\n"
            "    ig_node_t slot = IG_NODE_NULL;\n"
            "    CARD(.title = s->title) {\n"
            "        slot = ig_build_col(ctx, NULL);\n"
            "    }\n"
            "    return slot;\n"
            "}\n"
            "#define MY_SEC(...) CALL_CONTAINER(sdk_my_sec, sdk_sec_t, __VA_ARGS__)\n"
            "static void sdk_helper_view(ig_ctx_t *ctx) {\n"
            "    VIEW(ctx) {\n"
            "        DIVIDER();\n"
            "        MY_ROW();\n"
            "        MY_ROW(.title = \"Named\", .gap = rem(0.25f));\n"
            "    }\n"
            "}\n"
            "static void short_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
            "    (void)ud;\n"
            "    MOUNT_WIN(ctx, win) {\n"
            "        COL(.gap = rem(0.5f), .pad = pad_rem(0.75f)) {\n"
            "            TEXT(\"Hello Short SDK\");\n"
            "            ROW() { BUTTON(.label = \"OK\"); }\n"
            "            MY_SEC(.title = \"Section\") { sdk_helper_view(ctx); }\n"
            "            MY_SEC() { TEXT(\"Empty spec container\"); }\n"
            "        }\n"
            "    }\n"
            "}\n"
            "int short_entry(int argc, char **argv);\n"
            "int short_entry(int argc, char **argv) {\n"
            "    ig_app_desc_t d = { .title = \"SDK\", .on_mount = short_mount };\n"
            "    return ig_app_run(&d, argc, argv);\n"
            "}\n",
            fs);
        fclose(fs);
    }

    const char *c_compilers[] = { "gcc", "clang", "musl-gcc" };
    const char *sources[] = { explicit_c_path, short_c_path };
    for (size_t i = 0u; i < 3u; i++) {
        if (!drift_has_tool_in_path_(c_compilers[i])) continue;
        for (size_t s = 0u; s < 2u; s++) {
            char *argv[] = {
                (char *)c_compilers[i], "-std=c11", "-Wall", "-Wextra", "-Werror",
                "-Wpedantic", "-Wshadow", "-Wstrict-prototypes",
                inc_flag, "-fsyntax-only", (char *)sources[s], NULL
            };
            char obuf[1024] = "";
            if (run_exec_capture(argv, obuf, sizeof(obuf)) != 0) {
                char msg[512];
                snprintf(msg, sizeof(msg),
                         "Public C11 SDK headers failed external %s -std=c11 -Wpedantic check: %.360s",
                         c_compilers[i], obuf);
                add_drift("include/igni", 0, "SDK_CONSUMER_HEADER_DRIFT", msg);
            }
        }
    }

    check_studio_sdk_drift_(root, tmp_dir);
    check_studio_wasm_export_drift_(root);

    unlink(explicit_c_path);
    unlink(short_c_path);
    rmdir(tmp_dir);
}

#endif /* IGNI_DRIFT_SDK_HEADERS_H */
