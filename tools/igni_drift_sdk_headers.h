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
        }
        free(cur_b);
        free(fresh_b);
    }

    unlink(tmp_json);
    for (size_t i = 0u; i < n_owned; i++) free(owned[i]);
    for (size_t i = 0u; i < n_core;  i++) free(core_names[i]);
    for (size_t i = 0u; i < n_st;    i++) free(st_names[i]);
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
            "    .layout = { .w = IG_PCT_CONST(100.0f), .h = IG_GROW_CONST(1.0f), .pad = IG_PAD_REM_CONST(0.5f) },\n"
            "    .style  = { .bg_tok = IG_TOK_SURFACE_CARD }\n"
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

    unlink(explicit_c_path);
    unlink(short_c_path);
    rmdir(tmp_dir);
}

#endif /* IGNI_DRIFT_SDK_HEADERS_H */
