#ifndef IGNI_DRIFT_SDK_HEADERS_H
#define IGNI_DRIFT_SDK_HEADERS_H

/*
 * tools/igni_drift_sdk_headers.h — Out-of-Tree Pure-C11 Public SDK Header Gate
 *
 * Compiles isolated external pure-C11 consumer translation units (<igni/igni.h>
 * alone and <igni/igni.h> + <igni/short.h>) across gcc, clang, and musl-gcc
 * under strict -std=c11 -Wpedantic -Wshadow -Wstrict-prototypes -Werror so
 * public SDK headers never regress for external C11 consumers.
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
            "static void explicit_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
            "    (void)ud;\n"
            "    ig_node_t r = ig_win_root(ctx, win);\n"
            "    ig_builder_mount_begin(ctx, r);\n"
            "    ig_edges_t p = ig_pad_rem(0.5f);\n"
            "    (void)p;\n"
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
            "static void short_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
            "    (void)ud;\n"
            "    MOUNT_WIN(ctx, win) {\n"
            "        COL(.gap = rem(0.5f), .pad = pad_rem(0.75f)) {\n"
            "            TEXT(\"Hello Short SDK\");\n"
            "            ROW() { BUTTON(.label = \"OK\"); }\n"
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

    unlink(explicit_c_path);
    unlink(short_c_path);
    rmdir(tmp_dir);
}

#endif /* IGNI_DRIFT_SDK_HEADERS_H */
