#ifndef IGNI_BUILD_MOD_WRAP_H
#define IGNI_BUILD_MOD_WRAP_H

/*
 * tools/igni_build_mod_wrap.h — Auto-Wrap Standard ig_app_run() Apps for `igni build --mod`
 *
 * Included by tools/igni_build.c.
 * Keeps proj_dir untouched so project .frag shaders, -I<proj_dir>/build/shaders, and
 * sibling C translation units compile and link normally, while a tiny temporary
 * shim links with `-Wl,-Bsymbolic-functions -Wl,--wrap=ig_app_run -Wl,--wrap=ig_win_root`
 * to expose `ig_workbench_entry()` without macro-redefining `main` or `#include`-ing
 * user `.c` files.
 */

static void bld_c_skip_ws_comments(const char *s, size_t len, size_t *pos) {
    size_t i = *pos;
    while (i < len) {
        if (isspace((unsigned char)s[i])) {
            i++;
        } else if (i + 1u < len && s[i] == '/' && s[i + 1u] == '/') {
            i += 2u;
            while (i < len && s[i] != '\n') i++;
        } else if (i + 1u < len && s[i] == '/' && s[i + 1u] == '*') {
            i += 2u;
            while (i + 1u < len && !(s[i] == '*' && s[i + 1u] == '/')) i++;
            i = (i + 1u < len) ? (i + 2u) : len;
        } else {
            break;
        }
    }
    *pos = i;
}

static void bld_c_skip_quoted(const char *s, size_t len, size_t *pos) {
    size_t i = *pos;
    char q = s[i++];
    while (i < len) {
        if (s[i] == '\\' && i + 1u < len) {
            i += 2u;
        } else if (s[i] == q) {
            i++;
            break;
        } else {
            i++;
        }
    }
    *pos = i;
}

static bool bld_c_is_ident_start(char c) {
    return c == '_' || isalpha((unsigned char)c);
}

static bool bld_c_is_ident_cont(char c) {
    return c == '_' || isalnum((unsigned char)c);
}

static bool bld_src_has_ident(const char *path, const char *ident) {
    size_t len = 0u;
    uint8_t *raw = bld_read_file_all(path, 4u * 1024u * 1024u, &len);
    if (!raw) return false;
    const char *s = (const char *)raw;
    size_t ilen = strlen(ident);
    size_t i = 0u;
    bool found = false;
    while (i < len) {
        bld_c_skip_ws_comments(s, len, &i);
        if (i >= len) break;
        if (s[i] == '"' || s[i] == '\'') {
            bld_c_skip_quoted(s, len, &i);
        } else if (bld_c_is_ident_start(s[i])) {
            size_t start = i++;
            while (i < len && bld_c_is_ident_cont(s[i])) i++;
            if (i - start == ilen && memcmp(s + start, ident, ilen) == 0) {
                found = true;
                break;
            }
        } else {
            i++;
        }
    }
    free(raw);
    return found;
}

static bool bld_parse_main_params(const char *s, size_t len, size_t *pos, bool *takes_args_out) {
    size_t i = *pos;
    if (i >= len || s[i] != '(') return false;
    i++; /* consume '(' */
    int paren = 1;
    uint32_t tok_count = 0u;
    bool only_void = true;

    while (i < len && paren > 0) {
        bld_c_skip_ws_comments(s, len, &i);
        if (i >= len) return false;
        if (s[i] == '"' || s[i] == '\'') {
            bld_c_skip_quoted(s, len, &i);
            tok_count++;
            only_void = false;
        } else if (s[i] == '(') {
            paren++;
            i++;
            tok_count++;
            only_void = false;
        } else if (s[i] == ')') {
            paren--;
            i++;
        } else if (bld_c_is_ident_start(s[i])) {
            size_t start = i++;
            while (i < len && bld_c_is_ident_cont(s[i])) i++;
            size_t tlen = i - start;
            tok_count++;
            if (tok_count != 1u || tlen != 4u || memcmp(s + start, "void", 4u) != 0) {
                only_void = false;
            }
        } else {
            tok_count++;
            only_void = false;
            i++;
        }
    }
    if (paren != 0) return false;

    bld_c_skip_ws_comments(s, len, &i);
    if (i >= len || s[i] != '{') return false;
    *pos = i;
    *takes_args_out = !(tok_count == 0u || (tok_count == 1u && only_void));
    return true;
}

static void bld_detect_main_arity(const char *path, bool *found_out, bool *takes_args_out) {
    size_t len = 0u;
    uint8_t *raw = bld_read_file_all(path, 4u * 1024u * 1024u, &len);
    if (!raw) return;
    const char *s = (const char *)raw;
    int brace_depth = 0;
    size_t i = 0u;

    while (i < len) {
        bld_c_skip_ws_comments(s, len, &i);
        if (i >= len) break;
        if (s[i] == '"' || s[i] == '\'') {
            bld_c_skip_quoted(s, len, &i);
        } else if (s[i] == '{') {
            brace_depth++;
            i++;
        } else if (s[i] == '}') {
            if (brace_depth > 0) brace_depth--;
            i++;
        } else if (bld_c_is_ident_start(s[i])) {
            size_t start = i++;
            while (i < len && bld_c_is_ident_cont(s[i])) i++;
            size_t tlen = i - start;
            if (brace_depth == 0) {
                size_t look = i;
                bld_c_skip_ws_comments(s, len, &look);
                if (tlen == 8u && memcmp(s + start, "APP_MAIN", 8u) == 0 &&
                    look < len && s[look] == '(') {
                    *found_out      = true;
                    *takes_args_out = true;
                    break;
                }
                if (tlen == 4u && memcmp(s + start, "main", 4u) == 0 &&
                    look < len && s[look] == '(') {
                    bool ta = true;
                    if (bld_parse_main_params(s, len, &look, &ta)) {
                        *found_out      = true;
                        *takes_args_out = ta;
                        break;
                    }
                }
            }
        } else {
            i++;
        }
    }
    free(raw);
}

static void bld_cleanup_mod_wrap_shim(char *shim_dir, char *shim_file) {
    if (shim_file && shim_file[0]) {
        (void)unlink(shim_file);
        shim_file[0] = '\0';
    }
    if (shim_dir && shim_dir[0]) {
        (void)rmdir(shim_dir);
        shim_dir[0] = '\0';
    }
}

static bool bld_maybe_emit_mod_wrap_shim(const bld_paths_t *srcs,
                                         char *shim_dir, size_t dir_cap,
                                         char *shim_file, size_t file_cap) {
    shim_dir[0]  = '\0';
    shim_file[0] = '\0';
    if (!srcs || srcs->count == 0u) return false;

    bool has_app_run = false;
    bool found_main  = false;
    bool main_args   = true;
    for (size_t i = 0u; i < srcs->count; i++) {
        if (bld_src_has_ident(srcs->items[i], "ig_workbench_entry")) return false;
        if (!has_app_run &&
            (bld_src_has_ident(srcs->items[i], "ig_app_run") ||
             bld_src_has_ident(srcs->items[i], "APP_MAIN"))) {
            has_app_run = true;
        }
        if (!found_main) {
            bld_detect_main_arity(srcs->items[i], &found_main, &main_args);
        }
    }
    if (!has_app_run) return false;

    char tmpl[256];
    snprintf(tmpl, sizeof(tmpl), "/tmp/igni-modwrap-XXXXXX");
    if (!mkdtemp(tmpl)) return false;
    (void)chmod(tmpl, 0700);
    snprintf(shim_dir, dir_cap, "%s", tmpl);
    int wn = snprintf(shim_file, file_cap, "%s/wb_app_shim.c", shim_dir);
    if (wn <= 0 || (size_t)wn >= file_cap) {
        bld_cleanup_mod_wrap_shim(shim_dir, shim_file);
        return false;
    }

    FILE *fp = fopen(shim_file, "wb");
    if (!fp) {
        bld_cleanup_mod_wrap_shim(shim_dir, shim_file);
        return false;
    }
    fprintf(fp,
            "#include <igni/igni.h>\n"
            "#include <igni/core/ig_workbench.h>\n"
            "extern ig_node_t __real_ig_win_root(const ig_ctx_t *ctx, ig_win_t win);\n"
            "%s\n"
            "static ig_app_desc_t s_ig_wb_app_desc;\n"
            "static bool s_ig_wb_app_captured = false;\n"
            "static ig_node_t s_ig_wb_stage_root = { 0u };\n"
            "IG_WORKBENCH_EXPORT int __wrap_ig_app_run(const ig_app_desc_t *d, int ac, char **av) {\n"
            "    (void)ac; (void)av;\n"
            "    if (d) { s_ig_wb_app_desc = *d; s_ig_wb_app_captured = true; }\n"
            "    return 0;\n"
            "}\n"
            "IG_WORKBENCH_EXPORT ig_node_t __wrap_ig_win_root(const ig_ctx_t *c, ig_win_t w) {\n"
            "    if (!ig_node_is_null(s_ig_wb_stage_root)) return s_ig_wb_stage_root;\n"
            "    return __real_ig_win_root(c, w);\n"
            "}\n"
            "static void ig_wb_wrap_mount(ig_ctx_t *c, ig_node_t root, void *st) {\n"
            "    (void)st;\n"
            "    if (!s_ig_wb_app_captured || !s_ig_wb_app_desc.on_mount) return;\n"
            "    s_ig_wb_stage_root = root;\n"
            "    s_ig_wb_app_desc.on_mount(c, ig_node_window(c, root), s_ig_wb_app_desc.ud);\n"
            "    s_ig_wb_stage_root = IG_NODE_NULL;\n"
            "}\n"
            "static bool ig_wb_wrap_tick(ig_ctx_t *c, float dt, void *st) {\n"
            "    (void)st;\n"
            "    if (!s_ig_wb_app_captured || !s_ig_wb_app_desc.on_tick) return false;\n"
            "    return s_ig_wb_app_desc.on_tick(c, dt, s_ig_wb_app_desc.ud);\n"
            "}\n"
            "static void ig_wb_wrap_route(ig_ctx_t *c, const char *h, void *st) {\n"
            "    (void)st;\n"
            "    if (!s_ig_wb_app_captured || !s_ig_wb_app_desc.on_route) return;\n"
            "    s_ig_wb_app_desc.on_route(c, h, s_ig_wb_app_desc.ud);\n"
            "}\n"
            "static ig_workbench_module_t s_ig_wb_wrap_mod = {\n"
            "    .abi_version = IGNI_WORKBENCH_ABI_VERSION,\n"
            "    .state_size  = 0u,\n"
            "    .title       = \"Igni App\",\n"
            "    .on_mount    = ig_wb_wrap_mount,\n"
            "    .on_tick     = ig_wb_wrap_tick,\n"
            "    .on_route    = ig_wb_wrap_route,\n"
            "};\n"
            "IG_WORKBENCH_EXPORT const ig_workbench_module_t *ig_workbench_entry(void) {\n"
            "    if (!s_ig_wb_app_captured) {\n"
            "%s"
            "        if (s_ig_wb_app_captured && s_ig_wb_app_desc.title) {\n"
            "            s_ig_wb_wrap_mod.title = s_ig_wb_app_desc.title;\n"
            "        }\n"
            "    }\n"
            "    return &s_ig_wb_wrap_mod;\n"
            "}\n",
            main_args ? "extern int main(int argc, char **argv);" : "extern int main(void);",
            main_args
                ? "        char *av[2] = { (char *)\"igni-workbench\", NULL };\n        (void)main(1, av);\n"
                : "        (void)main();\n");
    if (fclose(fp) != 0) {
        bld_cleanup_mod_wrap_shim(shim_dir, shim_file);
        return false;
    }
    return true;
}

#endif /* IGNI_BUILD_MOD_WRAP_H */
