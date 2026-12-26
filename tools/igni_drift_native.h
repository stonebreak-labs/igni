#ifndef IGNI_DRIFT_NATIVE_H
#define IGNI_DRIFT_NATIVE_H

/*
 * tools/igni_drift_native.h — Native Release Dead-Code & SPIR-V Dedup Tripwire
 *
 * Mirrors WASM_HELLO_OPT_IN_LEAK for native Linux release binaries:
 *   1. Verifies k_ui_sdf_nodual_frag_spv_z is gone (replaced by < 1 KB delta patch).
 *   2. Links an unstripped release probe of examples/hello_app/main.c against
 *      build/libigni_release.a and enforces NATIVE_HELLO_OPT_IN_LEAK across all
 *      unused heavy opt-in subsystems and optional Wayland protocols.
 *   3. Links a minimal 10-line BOX+TEXT+BUTTON probe and enforces 0 B leak of
 *      lazy overlay services (context menu, palette, inspector, hints, find).
 */

static bool drift_probe_has_symbol_(const char *nm_out, const char *prefix) {
    if (!nm_out || !prefix || !prefix[0]) return false;
    size_t plen = strlen(prefix);
    const char *p = nm_out;
    while (*p) {
        const char *eol = strchr(p, '\n');
        const char *line_end = eol ? eol : (p + strlen(p));
        /* nm format: "<addr> <type> <symname>" -> find last space before symname */
        const char *sym = line_end;
        while (sym > p && sym[-1] != ' ' && sym[-1] != '\t') sym--;
        size_t slen = (size_t)(line_end - sym);
        if (slen >= plen && memcmp(sym, prefix, plen) == 0) {
            return true;
        }
        if (!eol) break;
        p = eol + 1;
    }
    return false;
}

static bool drift_link_unstripped_probe_(const char *cc, bool use_clang_lld,
                                         const char *inc_flag, const char *src_path,
                                         const char *rel_lib, const char *out_bin,
                                         char *pkg_libs_buf, char *err_buf, size_t err_cap) {
    char *argv[96];
    int argc = 0;
    argv[argc++] = (char *)cc;
    argv[argc++] = "-std=c11";
    argv[argc++] = use_clang_lld ? "-Oz" : "-Os";
    if (use_clang_lld) {
        argv[argc++] = "-flto";
        argv[argc++] = "-fuse-ld=lld";
        argv[argc++] = "-Wl,--fat-lto-objects";
        argv[argc++] = "-Wl,--lto-O3";
        argv[argc++] = "-Wl,--icf=all";
        argv[argc++] = "-Wl,-z,pack-relative-relocs";
    }
    argv[argc++] = "-ffunction-sections";
    argv[argc++] = "-fdata-sections";
    argv[argc++] = "-fno-unwind-tables";
    argv[argc++] = "-fno-asynchronous-unwind-tables";
    argv[argc++] = "-fno-stack-protector";
    argv[argc++] = "-fno-plt";
    argv[argc++] = "-fno-math-errno";
    argv[argc++] = "-fno-trapping-math";
    argv[argc++] = "-fmerge-all-constants";
    argv[argc++] = "-fomit-frame-pointer";
    argv[argc++] = "-Wl,--gc-sections";
    argv[argc++] = "-Wl,--as-needed";
    argv[argc++] = "-Wl,--build-id=none";
    argv[argc++] = "-Wl,-z,norelro";
#if defined(__x86_64__) || defined(_M_X64)
    argv[argc++] = "-Wl,-z,noseparate-code";
#endif
    argv[argc++] = (char *)inc_flag;
    argv[argc++] = (char *)src_path;
    argv[argc++] = (char *)rel_lib;
    argv[argc++] = "-o";
    argv[argc++] = (char *)out_bin;

    /* Split pkg-config --libs tokens */
    char *p = pkg_libs_buf;
    while (p && *p && argc < 90) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        argv[argc++] = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        if (*p) *p++ = '\0';
    }
    argv[argc++] = "-lm";
    argv[argc++] = "-ldl";
    argv[argc]   = NULL;

    return run_exec_capture(argv, err_buf, err_cap) == 0;
}

static void drift_run_native_probe_(const char *cc, bool use_clang_lld, const char *inc_flag,
                                    const char *src_path, const char *rel_lib, const char *out_bin,
                                    const char *pkg_raw, const char *drift_file, const char *probe_label,
                                    const char *const *banned_syms, size_t n_banned,
                                    char *nm_buf, size_t nm_cap) {
    char pkg_copy[1024];
    char err_buf[512] = "";
    snprintf(pkg_copy, sizeof(pkg_copy), "%s", pkg_raw);
    if (!drift_link_unstripped_probe_(cc, use_clang_lld, inc_flag, src_path, rel_lib, out_bin,
                                      pkg_copy, err_buf, sizeof(err_buf))) {
        char msg[512];
        snprintf(msg, sizeof(msg),
                 "Failed to link unstripped native release %s probe: %.320s",
                 probe_label, err_buf[0] ? err_buf : "(no compiler output)");
        add_drift(drift_file, 0, "NATIVE_HELLO_OPT_IN_LEAK", msg);
        return;
    }
    char *nm_argv[] = { "nm", "--defined-only", (char *)out_bin, NULL };
    if (run_exec_capture(nm_argv, nm_buf, nm_cap) != 0) {
        char msg[512];
        snprintf(msg, sizeof(msg),
                 "Failed to inspect symbols via `nm --defined-only` on %s probe: %.320s",
                 probe_label, nm_buf[0] ? nm_buf : "(no nm output)");
        add_drift(drift_file, 0, "NATIVE_HELLO_OPT_IN_LEAK", msg);
        return;
    }
    for (size_t i = 0u; i < n_banned; i++) {
        if (drift_probe_has_symbol_(nm_buf, banned_syms[i])) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "Native release %s unexpectedly links opt-in symbol prefix '%s' "
                     "(check dead-code isolation in libigni_release.a)",
                     probe_label, banned_syms[i]);
            add_drift(drift_file, 0, "NATIVE_HELLO_OPT_IN_LEAK", msg);
        }
    }
}

static void check_native_hello_opt_in_leak(const char *root) {
    /* 1. Verify ui_sdf_nodual header uses delta patch and drops k_ui_sdf_nodual_frag_spv_z */
    {
        char spv_h[512];
        snprintf(spv_h, sizeof(spv_h), "%s/build/shaders/ui_sdf_nodual.frag.spv.h", root);
        char *txt = read_file_text(spv_h);
        if (txt) {
            if (strstr(txt, "k_ui_sdf_nodual_frag_spv_z") != NULL) {
                add_drift("build/shaders/ui_sdf_nodual.frag.spv.h", 0, "NATIVE_HELLO_OPT_IN_LEAK",
                          "Full duplicate k_ui_sdf_nodual_frag_spv_z still present (must use --delta patch)");
            }
            if (strstr(txt, "k_ui_sdf_nodual_frag_spv_delta_z") == NULL) {
                add_drift("build/shaders/ui_sdf_nodual.frag.spv.h", 0, "NATIVE_HELLO_OPT_IN_LEAK",
                          "Missing k_ui_sdf_nodual_frag_spv_delta_z in ui_sdf_nodual.frag.spv.h");
            }
            free(txt);
        }
    }

    char rel_lib[512], hello_src[512];
    snprintf(rel_lib,   sizeof(rel_lib),   "%s/build/libigni_release.a", root);
    snprintf(hello_src, sizeof(hello_src), "%s/examples/hello_app/main.c", root);
    if (access(rel_lib, R_OK) != 0 || access(hello_src, R_OK) != 0) return;
    if (!drift_has_tool_in_path_("nm") || !drift_has_tool_in_path_("pkg-config")) return;

    bool use_clang_lld = drift_has_tool_in_path_("clang") && drift_has_tool_in_path_("ld.lld");
    const char *cc = use_clang_lld ? "clang" : (drift_has_tool_in_path_("gcc") ? "gcc" : NULL);
    if (!cc) return;

    char pkg_raw[1024] = "";
    char *pkg_argv[] = {
        "pkg-config", "--libs",
        "wayland-client", "xkbcommon", "vulkan", "freetype2", "harfbuzz", "fontconfig",
        NULL
    };
    if (run_exec_capture(pkg_argv, pkg_raw, sizeof(pkg_raw)) != 0) return;

    char tmp_dir[] = "/tmp/igni_nat_leak_XXXXXX";
    if (!mkdtemp(tmp_dir)) return;

    char inc_flag[512], hello_bin[512], min_src[512], min_bin[512];
    snprintf(inc_flag,  sizeof(inc_flag),  "-I%s/include", root);
    snprintf(hello_bin, sizeof(hello_bin), "%s/hello_probe", tmp_dir);
    snprintf(min_src,   sizeof(min_src),   "%s/min_probe.c", tmp_dir);
    snprintf(min_bin,   sizeof(min_bin),   "%s/min_probe", tmp_dir);

    const size_t k_nm_cap = 524288u;
    char *nm_buf = (char *)malloc(k_nm_cap);
    if (!nm_buf) {
        add_drift("build/libigni_release.a", 0, "NATIVE_HELLO_OPT_IN_LEAK",
                  "Out of memory allocating symbol buffer for native leak probe");
        rmdir(tmp_dir);
        return;
    }

    /* 2. Probe examples/hello_app/main.c against build/libigni_release.a */
    static const char *const k_banned_hello_syms[] = {
        "k_ui_sdf_nodual_frag_spv_z",
        "ig_audit_window",
        "ig_layout_fit_content",
        "ig_layout_grid",
        "ig_layout_sticky",
        "ig_layout_baseline",
        "ig_build_code_editor",
        "ig_ed_",
        "ig_ta_",
        "ig_syntax_",
        "ig_shader_transpile",
        "sht_wgsl_",
        "ig_svg_rasterize",
        "ig_agent_",
        "ig_channel_",
        "ig_action_",
        "ig_resource_",
        "ig_vgrid_",
        "ig_data_grid_",
        "ig_build_chart",
        "ig_build_color_picker",
        "ig_build_date_picker",
        "ig_build_form_field",
        "ig_build_combobox",
        "ig_build_number_input",
        "ig_build_menu_bar",
        "ig_build_avatar",
        "ig_build_tree",
        "ig_build_router",
        "ig_canvas_2d",
        "ig_arc_text",
        "ig_win_inspector",
        "ig_win_find",
        "ig_win_hints",
        "ig_ab_register",
        "ext_session_lock_v1_interface",
        "ig_wl_session_lock_acquire"
    };
    drift_run_native_probe_(cc, use_clang_lld, inc_flag, hello_src, rel_lib, hello_bin,
                            pkg_raw, "examples/hello_app/main.c", "hello_app",
                            k_banned_hello_syms,
                            sizeof(k_banned_hello_syms) / sizeof(k_banned_hello_syms[0]),
                            nm_buf, k_nm_cap);

    /* Enforce consumer `igni build --release` stripped size cap via libigni_release.a */
    if (access(hello_bin, R_OK) == 0 && drift_has_tool_in_path_("strip")) {
        char strip_err[256] = "";
        char *strip_argv[] = { "strip", "--strip-all", hello_bin, NULL };
        if (run_exec_capture(strip_argv, strip_err, sizeof(strip_err)) == 0) {
            struct stat hst;
            if (stat(hello_bin, &hst) == 0 && S_ISREG(hst.st_mode)) {
#if defined(__aarch64__) || defined(__arm64__)
                const size_t k_consumer_hello_cap = (use_clang_lld ? 355u : 380u) * 1024u + 196608u;
#else
                const size_t k_consumer_hello_cap = (use_clang_lld ? 355u : 380u) * 1024u;
#endif
                if ((size_t)hst.st_size > k_consumer_hello_cap) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "Consumer release hello_app is %zu B (exceeds hard cap %zu B)",
                             (size_t)hst.st_size, k_consumer_hello_cap);
                    add_drift("build/libigni_release.a", 0, "BINARY_SIZE_CAP", msg);
                }
            }
        }
    }

    /* 3. Probe minimal BOX+TEXT+BUTTON app to verify 0 B leak of lazy overlays (cmenu/palette/inspector) */
    FILE *fm = fopen(min_src, "w");
    if (!fm) {
        add_drift("build/libigni_release.a", 0, "NATIVE_HELLO_OPT_IN_LEAK",
                  "Unable to write temporary minimal probe source file");
    } else {
        fputs(
            "#include <igni/short.h>\n"
            "static void min_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
            "    (void)ud;\n"
            "    MOUNT_WIN(ctx, win) {\n"
            "        COL(.gap = rem(0.5f), .pad = pad_rem(1.0f)) {\n"
            "            TEXT(\"Minimal Native Probe\");\n"
            "            BUTTON(.label = \"OK\");\n"
            "        }\n"
            "    }\n"
            "}\n"
            "APP_MAIN(.title = \"MinProbe\", .on_mount = min_mount)\n",
            fm);
        fclose(fm);
        static const char *const k_banned_min_syms[] = {
            "ig_audit_window",
            "ig_layout_fit_content",
            "ig_doc_",
            "ig_textfield",
            "ig_def_cmenu_",
            "cmenu_open_",
            "ig_win_menu",
            "ig_win_palette",
            "ig_win_inspector",
            "ig_win_hints",
            "ig_win_find",
            "ext_session_lock_v1_interface"
        };
        drift_run_native_probe_(cc, use_clang_lld, inc_flag, min_src, rel_lib, min_bin,
                                pkg_raw, "build/libigni_release.a", "minimal BOX+TEXT+BUTTON app",
                                k_banned_min_syms,
                                sizeof(k_banned_min_syms) / sizeof(k_banned_min_syms[0]),
                                nm_buf, k_nm_cap);
        if (access(min_bin, R_OK) == 0 && drift_has_tool_in_path_("strip")) {
            char strip_err[256] = "";
            char *strip_argv[] = { "strip", "--strip-all", min_bin, NULL };
            if (run_exec_capture(strip_argv, strip_err, sizeof(strip_err)) == 0) {
                struct stat mst;
                if (stat(min_bin, &mst) == 0 && S_ISREG(mst.st_mode)) {
#if defined(__aarch64__) || defined(__arm64__)
                    const size_t k_consumer_min_cap = (use_clang_lld ? 315u : 340u) * 1024u + 196608u;
#else
                    const size_t k_consumer_min_cap = (use_clang_lld ? 315u : 340u) * 1024u;
#endif
                    if ((size_t)mst.st_size > k_consumer_min_cap) {
                        char msg[256];
                        snprintf(msg, sizeof(msg),
                                 "Consumer release minimal app is %zu B (exceeds hard cap %zu B)",
                                 (size_t)mst.st_size, k_consumer_min_cap);
                        add_drift("build/libigni_release.a", 0, "BINARY_SIZE_CAP", msg);
                    }
                }
            }
        }
    }

    free(nm_buf);
    unlink(hello_bin);
    unlink(min_src);
    unlink(min_bin);
    rmdir(tmp_dir);
}

#endif /* IGNI_DRIFT_NATIVE_H */
