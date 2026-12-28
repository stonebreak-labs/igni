/*
 * tools/build_targets.h — Core Libraries, Backends, Shaders, Tools, WASM, Release & Install
 *
 * Every heavy step runs in parallel via be_pool_t and tracks exact header dependencies
 * via compiler -MMD -MF depfiles.
 */
#ifndef IG_BUILD_TARGETS_H
#define IG_BUILD_TARGETS_H

#include "build_cfg.h"

/* ==================== Target Memoization Flags ==================== */

typedef struct {
    bool protocols;
    bool shaders;
    bool site_shaders;
    bool doc_blob;
    bool site_data;
    bool core_dev;
    bool core_gcc;
    bool core_clang;
    bool core_musl;
    bool core_asan;
    bool native_lib;
    bool asan_native;
    bool rel_lib;
    bool pkgconfig;
    bool tools;
    bool musl_tools;
    bool studio_sdk;
    bool wasm_sdk;
    bool wasm_lto;
    bool core_wasm;
    bool examples;
    bool release_bins;
} ig_bdone_t;

static ig_bdone_t g_done = {0};

static void bt_ar_rcs(const char *archive, const char *const *objs, size_t n_objs) {
    if (!be_needs_rebuild(archive, objs, n_objs, NULL)) return;
    be_mkdir_parent(archive);
    unlink(archive);
    be_vec_t v = {0};
    be_vec_push(&v, "ar");
    be_vec_push(&v, "rcs");
    be_vec_push(&v, archive);
    for (size_t i = 0u; i < n_objs; i++) be_vec_push(&v, objs[i]);
    be_must_run_vec(&v);
    be_vec_free(&v);
}

static void bt_queue_compile(be_pool_t *pool, const char *cc, const be_vec_t *flags,
                             const char *src, const char *obj, const char *const *extra_deps,
                             size_t n_extra, const char *label) {
    char dep[BE_PATH_MAX];
    snprintf(dep, sizeof(dep), "%s.d", obj);
    const char *ins[16];
    size_t ni = 0u;
    ins[ni++] = src;
    for (size_t i = 0u; i < n_extra && ni < 16u; i++) ins[ni++] = extra_deps[i];
    if (!be_needs_rebuild(obj, ins, ni, dep)) return;
    be_mkdir_parent(obj);
    be_vec_t v = {0};
    be_vec_push(&v, cc);
    be_vec_extend(&v, flags);
    be_vec_push(&v, "-MMD");
    be_vec_push(&v, "-MF");
    be_vec_push(&v, dep);
    be_vec_push(&v, "-c");
    be_vec_push(&v, src);
    be_vec_push(&v, "-o");
    be_vec_push(&v, obj);
    be_pool_add(pool, &v, label);
    be_vec_free(&v);
}

/* ==================== 1. Wayland Protocols ==================== */

static void bt_build_protocols(const ig_bcfg_t *c) {
    if (g_done.protocols) return;
    g_done.protocols = true;
    be_mkdir_p("build/protocols");

    static const struct { const char *name; const char *rel; bool local; } k_protos[10] = {
        { "xdg-shell",                 "stable/xdg-shell/xdg-shell.xml",                           false },
        { "viewporter",                "stable/viewporter/viewporter.xml",                         false },
        { "fractional-scale-v1",       "staging/fractional-scale/fractional-scale-v1.xml",         false },
        { "cursor-shape-v1",           "staging/cursor-shape/cursor-shape-v1.xml",                 false },
        { "tablet-unstable-v2",        "unstable/tablet/tablet-unstable-v2.xml",                   false },
        { "text-input-unstable-v3",    "unstable/text-input/text-input-unstable-v3.xml",           false },
        { "xdg-decoration-unstable-v1","protocols/xdg-decoration-unstable-v1.xml",                 true  },
        { "wlr-layer-shell-unstable-v1","protocols/wlr-layer-shell-unstable-v1.xml",               true  },
        { "ext-session-lock-v1",       "protocols/ext-session-lock-v1.xml",                        true  },
        { "linux-dmabuf-v1",           "protocols/linux-dmabuf-v1.xml",                            true  },
    };

    be_pool_t pool = {0};
    for (size_t i = 0u; i < 10u; i++) {
        char xml[BE_PATH_MAX], hdr[BE_PATH_MAX], src[BE_PATH_MAX];
        if (k_protos[i].local) snprintf(xml, sizeof(xml), "%s", k_protos[i].rel);
        else snprintf(xml, sizeof(xml), "%s/%s", c->wl_proto_dir, k_protos[i].rel);
        snprintf(hdr, sizeof(hdr), "build/protocols/%s-client-protocol.h", k_protos[i].name);
        snprintf(src, sizeof(src), "build/protocols/%s-protocol.c", k_protos[i].name);
        const char *ins[1] = { xml };
        if (be_needs_rebuild(hdr, ins, 1u, NULL)) {
            be_vec_t v = {0};
            be_vec_push(&v, c->wl_scanner);
            be_vec_push(&v, "client-header");
            be_vec_push(&v, xml);
            be_vec_push(&v, hdr);
            be_pool_add(&pool, &v, NULL);
            be_vec_free(&v);
        }
        if (be_needs_rebuild(src, ins, 1u, NULL)) {
            be_vec_t v = {0};
            be_vec_push(&v, c->wl_scanner);
            be_vec_push(&v, "private-code");
            be_vec_push(&v, xml);
            be_vec_push(&v, src);
            be_pool_add(&pool, &v, NULL);
            be_vec_free(&v);
        }
    }
    be_pool_run(&pool);
}

/* ==================== 2. Core SPIR-V Shaders ==================== */

static void bt_build_pack_spv(const ig_bcfg_t *c) {
    const char *ins[4] = { "tools/pack_spv.c", "tools/ig_deflate.c", "tools/ig_minipng.c", "src/backends/vulkan/ig_vk_spv_delta.h" };
    if (!be_needs_rebuild("bin/pack_spv", ins, 4u, "build/pack_spv.d")) return;
    be_mkdir_p("bin");
    be_vec_t v = {0};
    be_vec_push(&v, c->cc);
    cfg_push_strict_c11(&v);
    be_vec_push(&v, "-O2");
    if (c->dev_ld_flag[0]) be_vec_push(&v, c->dev_ld_flag);
    be_vec_push(&v, "-MMD");
    be_vec_push(&v, "-MF");
    be_vec_push(&v, "build/pack_spv.d");
    be_vec_push(&v, "tools/ig_deflate.c");
    be_vec_push(&v, "tools/ig_minipng.c");
    be_vec_push(&v, "tools/pack_spv.c");
    be_vec_push(&v, "-o");
    be_vec_push(&v, "bin/pack_spv");
    be_must_run_vec(&v);
    be_vec_free(&v);
}

static void bt_build_shaders(const ig_bcfg_t *c) {
    if (g_done.shaders) return;
    g_done.shaders = true;
    be_mkdir_p("build/shaders");
    bt_build_pack_spv(c);

    static const struct { const char *file; const char *sym; } k_spv[7] = {
        { "ui_sdf.vert",    "k_ui_sdf_vert_spv"    },
        { "ui_sdf.frag",    "k_ui_sdf_frag_spv"    },
        { "ui_vector.vert", "k_ui_vector_vert_spv" },
        { "ui_vector.frag", "k_ui_vector_frag_spv" },
        { "ui_blur.vert",   "k_ui_blur_vert_spv"   },
        { "ui_blur.frag",   "k_ui_blur_frag_spv"   },
        { "ui_shader.vert", "k_ui_shader_vert_spv" },
    };

    be_pool_t pool = {0};
    for (size_t i = 0u; i < 7u; i++) {
        char src[BE_PATH_MAX], spv[BE_PATH_MAX], hdr[BE_PATH_MAX];
        snprintf(src, sizeof(src), "shaders/%s", k_spv[i].file);
        snprintf(spv, sizeof(spv), "build/shaders/%s.spv", k_spv[i].file);
        snprintf(hdr, sizeof(hdr), "build/shaders/%s.spv.h", k_spv[i].file);
        const char *ins[2] = { src, "bin/pack_spv" };
        if (be_needs_rebuild(hdr, ins, 2u, NULL)) {
            char cmd[2048];
            if (c->spirv_opt[0]) {
                snprintf(cmd, sizeof(cmd), "%s -Os %s -o %s && %s --strip-debug --compact-ids %s -o %s && ./bin/pack_spv %s %s %s",
                         c->glslc, src, spv, c->spirv_opt, spv, spv, spv, hdr, k_spv[i].sym);
            } else {
                snprintf(cmd, sizeof(cmd), "%s -Os %s -o %s && ./bin/pack_spv %s %s %s",
                         c->glslc, src, spv, spv, hdr, k_spv[i].sym);
            }
            be_vec_t v = {0};
            be_vec_push(&v, "sh");
            be_vec_push(&v, "-c");
            be_vec_push(&v, cmd);
            be_pool_add(&pool, &v, NULL);
            be_vec_free(&v);
        }
    }
    be_pool_run(&pool);

    /* Delta-encoded non-dual-source fallback shader */
    const char *nd_ins[3] = { "shaders/ui_sdf.frag", "build/shaders/ui_sdf.frag.spv.h", "bin/pack_spv" };
    if (be_needs_rebuild("build/shaders/ui_sdf_nodual.frag.spv.h", nd_ins, 3u, NULL)) {
        char cmd[2048];
        if (c->spirv_opt[0]) {
            snprintf(cmd, sizeof(cmd),
                     "%s -Os -DIG_NO_DUAL_SRC -fshader-stage=frag shaders/ui_sdf.frag -o build/shaders/ui_sdf_nodual.frag.spv && "
                     "%s --strip-debug --compact-ids build/shaders/ui_sdf_nodual.frag.spv -o build/shaders/ui_sdf_nodual.frag.spv && "
                     "./bin/pack_spv --delta build/shaders/ui_sdf.frag.spv build/shaders/ui_sdf_nodual.frag.spv build/shaders/ui_sdf_nodual.frag.spv.h k_ui_sdf_nodual_frag_spv",
                     c->glslc, c->spirv_opt);
        } else {
            snprintf(cmd, sizeof(cmd),
                     "%s -Os -DIG_NO_DUAL_SRC -fshader-stage=frag shaders/ui_sdf.frag -o build/shaders/ui_sdf_nodual.frag.spv && "
                     "./bin/pack_spv --delta build/shaders/ui_sdf.frag.spv build/shaders/ui_sdf_nodual.frag.spv build/shaders/ui_sdf_nodual.frag.spv.h k_ui_sdf_nodual_frag_spv",
                     c->glslc);
        }
        be_must_run_sh(cmd);
    }
}

/* ==================== 3. Host Codegen Tools & Data Blobs ==================== */

static void bt_build_ig_shader_tool(const ig_bcfg_t *c) {
    const char *ins[5] = { "tools/igni_tool_util.c", "src/core/ig_shader_transpile.c", "tools/ig_deflate.c", "tools/ig_minipng.c", "tools/igni_shader.c" };
    if (!be_needs_rebuild("bin/ig-shader", ins, 5u, "build/ig_shader.d")) return;
    be_mkdir_p("bin");
    be_vec_t v = {0};
    be_vec_push(&v, c->cc);
    cfg_push_strict_c11(&v);
    be_vec_push(&v, "-O2");
    if (c->dev_ld_flag[0]) be_vec_push(&v, c->dev_ld_flag);
    be_vec_push(&v, "-DIGNI_SHADER_STANDALONE");
    be_vec_push(&v, "-Iinclude");
    be_vec_push(&v, "-Iinclude/igni/core");
    be_vec_push(&v, "-MMD");
    be_vec_push(&v, "-MF");
    be_vec_push(&v, "build/ig_shader.d");
    for (size_t i = 0u; i < 5u; i++) be_vec_push(&v, ins[i]);
    be_vec_push(&v, "-o");
    be_vec_push(&v, "bin/ig-shader");
    be_must_run_vec(&v);
    be_vec_free(&v);
}

static void bt_build_site_shaders(const ig_bcfg_t *c) {
    if (g_done.site_shaders) return;
    g_done.site_shaders = true;
    be_mkdir_p("build/shaders");
    bt_build_ig_shader_tool(c);

    static const struct { const char *name; bool wasm_from_glsl; } k_site_sh[7] = {
        { "music_viz",        false },
        { "nocturne_hero",    false },
        { "stonebreak_bg",    false },
        { "stage_dots",       false },
        { "scale_blackhole",  false },
        { "dual_crossfade",   false },
        { "playground_waves", true  },
    };

    be_pool_t pool = {0};
    for (size_t i = 0u; i < 7u; i++) {
        char src[BE_PATH_MAX], hdr[BE_PATH_MAX];
        snprintf(src, sizeof(src), "examples/flagship_site/shaders/%s.frag", k_site_sh[i].name);
        snprintf(hdr, sizeof(hdr), "build/shaders/%s.h", k_site_sh[i].name);
        const char *ins[2] = { src, "bin/ig-shader" };
        if (!be_needs_rebuild(hdr, ins, 2u, NULL)) continue;
        be_vec_t v = {0};
        be_vec_push(&v, "./bin/ig-shader");
        be_vec_push(&v, "compile");
        be_vec_push(&v, src);
        be_vec_push(&v, "--out");
        be_vec_push(&v, hdr);
        be_vec_push(&v, "--prefix");
        be_vec_push(&v, k_site_sh[i].name);
        if (k_site_sh[i].wasm_from_glsl) be_vec_push(&v, "--wasm-from-glsl");
        if (!c->has_glslc) be_vec_push(&v, "--no-spv");
        be_pool_add(&pool, &v, NULL);
        be_vec_free(&v);
    }
    be_pool_run(&pool);
}

static void bt_build_doc_blob(const ig_bcfg_t *c) {
    if (g_done.doc_blob) return;
    g_done.doc_blob = true;
    be_mkdir_p("bin");
    be_mkdir_p("build");
    const char *ins[3] = { "tools/ig_deflate.c", "tools/ig_minipng.c", "tools/gen_doc_blob.c" };
    if (be_needs_rebuild("bin/gen_doc_blob", ins, 3u, "build/gen_doc_blob.d")) {
        be_vec_t v = {0};
        be_vec_push(&v, c->cc);
        cfg_push_strict_c11(&v);
        be_vec_push(&v, "-O2");
        if (c->dev_ld_flag[0]) be_vec_push(&v, c->dev_ld_flag);
        be_vec_push(&v, "-Iinclude");
        be_vec_push(&v, "-Iinclude/igni/core");
        be_vec_push(&v, "-MMD");
        be_vec_push(&v, "-MF");
        be_vec_push(&v, "build/gen_doc_blob.d");
        for (size_t i = 0u; i < 3u; i++) be_vec_push(&v, ins[i]);
        be_vec_push(&v, "-o");
        be_vec_push(&v, "bin/gen_doc_blob");
        be_must_run_vec(&v);
        be_vec_free(&v);
    }
    const char *hdr_ins[2] = { "bin/gen_doc_blob", "include/igni/short.h" };
    if (be_needs_rebuild("build/igni_doc_blob_z.h", hdr_ins, 2u, NULL)) {
        char *av[3] = { (char *)"./bin/gen_doc_blob", (char *)"build/igni_doc_blob_z.h", NULL };
        be_must_run(av);
    }
}

static void bt_build_site_data(const ig_bcfg_t *c) {
    if (g_done.site_data) return;
    g_done.site_data = true;
    be_mkdir_p("bin");
    be_mkdir_p("build/site_data");
    const char *ins[3] = { "tools/ig_deflate.c", "tools/ig_minipng.c", "tools/gen_site_data_blob.c" };
    if (be_needs_rebuild("bin/gen_site_data_blob", ins, 3u, "build/gen_site_data_blob.d")) {
        be_vec_t v = {0};
        be_vec_push(&v, c->cc);
        cfg_push_strict_c11(&v);
        be_vec_push(&v, "-O2");
        if (c->dev_ld_flag[0]) be_vec_push(&v, c->dev_ld_flag);
        be_vec_push(&v, "-Iinclude");
        be_vec_push(&v, "-Iinclude/igni/core");
        be_vec_push(&v, "-MMD");
        be_vec_push(&v, "-MF");
        be_vec_push(&v, "build/gen_site_data_blob.d");
        for (size_t i = 0u; i < 3u; i++) be_vec_push(&v, ins[i]);
        be_vec_push(&v, "-o");
        be_vec_push(&v, "bin/gen_site_data_blob");
        be_must_run_vec(&v);
        be_vec_free(&v);
    }
    const char *s_ins[1] = { "bin/gen_site_data_blob" };
    if (be_needs_rebuild("build/site_data/site_native_master_blob_z.h", s_ins, 1u, NULL)) {
        char *av[3] = { (char *)"./bin/gen_site_data_blob", (char *)"build/site_data", NULL };
        be_must_run(av);
    }
}

static void bt_build_simple_tool(const ig_bcfg_t *c, const char *out, const char *const *srcs,
                                 size_t n_srcs, const char *opt_flag, bool link_m) {
    char dep[BE_PATH_MAX];
    snprintf(dep, sizeof(dep), "build/%s.d", cfg_basename(out));
    if (!be_needs_rebuild(out, srcs, n_srcs, dep)) return;
    be_mkdir_parent(out);
    be_vec_t v = {0};
    be_vec_push(&v, c->cc);
    cfg_push_strict_c11(&v);
    be_vec_push_words(&v, opt_flag ? opt_flag : c->opt);
    if (c->dev_ld_flag[0]) be_vec_push(&v, c->dev_ld_flag);
    be_vec_push(&v, "-MMD");
    be_vec_push(&v, "-MF");
    be_vec_push(&v, dep);
    for (size_t i = 0u; i < n_srcs; i++) be_vec_push(&v, srcs[i]);
    be_vec_push(&v, "-o");
    be_vec_push(&v, out);
    if (link_m) be_vec_push(&v, "-lm");
    be_must_run_vec(&v);
    be_vec_free(&v);
}

static void bt_build_studio_sdk(const ig_bcfg_t *c) {
    if (g_done.studio_sdk) return;
    g_done.studio_sdk = true;
    const char *src[1] = { "tools/studio_pack_sdk.c" };
    bt_build_simple_tool(c, "bin/studio-pack-sdk", src, 1u, "-O2", false);

    be_vec_t hdrs = {0};
    be_vec_push(&hdrs, "bin/studio-pack-sdk");
    be_vec_push(&hdrs, "include/igni/igni.h");
    be_vec_push(&hdrs, "include/igni/short.h");
    be_glob_dir("include/igni/core", ".h", &hdrs);
    be_glob_dir("src/backends/wasm/studio_inc", ".h", &hdrs);
    be_vec_push(&hdrs, "src/backends/wasm/studio_inc/sys/types.h");

    if (be_needs_rebuild("site/studio/sdk_headers.json", (const char *const *)hdrs.items, hdrs.count, NULL)) {
        be_mkdir_p("site/studio");
        be_vec_t cmd = {0};
        be_vec_push(&cmd, "./bin/studio-pack-sdk");
        be_vec_push(&cmd, "site/studio/sdk_headers.json");
        be_vec_push(&cmd, "usr/include/igni/igni.h=include/igni/igni.h");
        be_vec_push(&cmd, "usr/include/igni/short.h=include/igni/short.h");
        be_vec_t core_h = {0}, inc_h = {0};
        be_glob_dir("include/igni/core", ".h", &core_h);
        be_glob_dir("src/backends/wasm/studio_inc", ".h", &inc_h);
        char arg[BE_PATH_MAX];
        for (size_t i = 0u; i < core_h.count; i++) {
            snprintf(arg, sizeof(arg), "usr/include/igni/core/%s=%s", cfg_basename(core_h.items[i]), core_h.items[i]);
            be_vec_push(&cmd, arg);
        }
        for (size_t i = 0u; i < inc_h.count; i++) {
            snprintf(arg, sizeof(arg), "usr/include/%s=%s", cfg_basename(inc_h.items[i]), inc_h.items[i]);
            be_vec_push(&cmd, arg);
        }
        be_vec_push(&cmd, "usr/include/sys/types.h=src/backends/wasm/studio_inc/sys/types.h");
        be_must_run_vec(&cmd);
        be_vec_free(&cmd);
        be_vec_free(&core_h);
        be_vec_free(&inc_h);
    }
    be_vec_free(&hdrs);
}

/* ==================== 4. 8-Shard Parallel Core Libraries ==================== */

static void bt_build_core_shards(const ig_bcfg_t *c, const char *cc, const char *dir,
                                 const char *opt_flags, const char *extra_flags,
                                 const char *archive_out) {
    be_mkdir_p(dir);
    be_vec_t fl = {0};
    cfg_push_strict_c11(&fl);
    be_vec_push_words(&fl, opt_flags);
    be_vec_push_words(&fl, extra_flags);
    be_vec_push(&fl, "-fPIC");
    be_vec_push(&fl, "-ffunction-sections");
    be_vec_push(&fl, "-fdata-sections");
    be_vec_push(&fl, "-Iinclude");
    be_vec_push(&fl, "-Iinclude/igni/core");

    char objs_buf[IG_CORE_SHARD_COUNT + 1][BE_PATH_MAX];
    const char *objs[IG_CORE_SHARD_COUNT + 1];
    be_pool_t pool = {0};
    for (int i = 0; i < IG_CORE_SHARD_COUNT; i++) {
        snprintf(objs_buf[i], sizeof(objs_buf[i]), "%s/ig_core_u%d.o", dir, i);
        objs[i] = objs_buf[i];
        bt_queue_compile(&pool, cc, &fl, k_core_shards[i], objs[i], NULL, 0u, NULL);
    }
    snprintf(objs_buf[IG_CORE_SHARD_COUNT], sizeof(objs_buf[IG_CORE_SHARD_COUNT]), "%s/ig_image_url_stub.o", dir);
    objs[IG_CORE_SHARD_COUNT] = objs_buf[IG_CORE_SHARD_COUNT];
    bt_queue_compile(&pool, cc, &fl, "src/core/ig_image_url_stub.c", objs[IG_CORE_SHARD_COUNT], NULL, 0u, NULL);
    be_pool_run(&pool);
    be_vec_free(&fl);
    if (archive_out) bt_ar_rcs(archive_out, objs, IG_CORE_SHARD_COUNT + 1);
    (void)c;
}

static void bt_build_core_dev(const ig_bcfg_t *c) {
    if (g_done.core_dev) return;
    g_done.core_dev = true;
    char dir[BE_PATH_MAX], ar[BE_PATH_MAX];
    snprintf(dir, sizeof(dir), "build/%s", c->cc_tag);
    snprintf(ar, sizeof(ar), "%s/libigni_core.a", dir);
    bt_build_core_shards(c, c->cc, dir, c->opt, c->cflags, ar);
    if (strcmp(c->cc_tag, "gcc") == 0) g_done.core_gcc = true;
    if (strcmp(c->cc_tag, "clang") == 0) g_done.core_clang = true;
    const char *in[1] = { ar };
    if (be_needs_rebuild("build/libigni_core.a", in, 1u, NULL)) {
        be_copy_file(ar, "build/libigni_core.a", 0644);
    }
}

static void bt_build_core_gcc(const ig_bcfg_t *c) {
    if (g_done.core_gcc) return;
    g_done.core_gcc = true;
    bt_build_core_shards(c, c->gcc, "build/gcc", c->opt, c->cflags, "build/gcc/libigni_core.a");
}

static void bt_build_core_clang(const ig_bcfg_t *c) {
    if (g_done.core_clang) return;
    g_done.core_clang = true;
    bt_build_core_shards(c, c->clang, "build/clang", c->opt, c->cflags, "build/clang/libigni_core.a");
}

static void bt_build_core_musl(const ig_bcfg_t *c) {
    if (g_done.core_musl) return;
    g_done.core_musl = true;
    bt_build_core_shards(c, c->musl_cc, "build/musl", "-O2", "", "build/musl/libigni_core.a");
}

static void bt_build_core_asan(const ig_bcfg_t *c) {
    if (g_done.core_asan) return;
    g_done.core_asan = true;
    bt_build_core_shards(c, c->clang, "build/asan", "-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer", "", "build/asan/libigni_core.a");
}

/* ==================== 5. Native, ASan-Native & Release Archives ==================== */

static void bt_build_native_lib(const ig_bcfg_t *c) {
    if (g_done.native_lib) return;
    g_done.native_lib = true;
    bt_build_protocols(c);
    bt_build_shaders(c);
    bt_build_core_dev(c);

    char nat_o[BE_PATH_MAX], ast_o[BE_PATH_MAX], img_o[BE_PATH_MAX];
    snprintf(nat_o, sizeof(nat_o), "build/%s/ig_native_unity.o", c->cc_tag);
    snprintf(ast_o, sizeof(ast_o), "build/%s/ig_asset_unity.o", c->cc_tag);
    snprintf(img_o, sizeof(img_o), "build/%s/ig_image_load.o", c->cc_tag);

    be_vec_t fl = {0}, img_fl = {0};
    cfg_push_strict_c11(&fl);
    be_vec_push_words(&fl, c->opt);
    be_vec_push(&fl, "-fPIC");
    be_vec_push(&fl, "-ffunction-sections");
    be_vec_push(&fl, "-fdata-sections");
    cfg_push_native_inc(c, &fl, false);
    be_vec_push_words(&fl, c->cflags);

    be_vec_extend(&img_fl, &fl);
    be_vec_push_words(&img_fl, c->img_opt_cflags);

    const char *nat_extra[2] = { "build/shaders/ui_sdf_nodual.frag.spv.h", "build/protocols/xdg-shell-protocol.c" };
    be_pool_t pool = {0};
    bt_queue_compile(&pool, c->cc, &fl,     "src/backends/ig_native_unity.c", nat_o, nat_extra, 2u, NULL);
    bt_queue_compile(&pool, c->cc, &fl,     "src/backends/ig_asset_unity.c",  ast_o, NULL, 0u, NULL);
    bt_queue_compile(&pool, c->cc, &img_fl, "src/backends/ig_image_load.c",   img_o, NULL, 0u, NULL);
    be_pool_run(&pool);
    be_vec_free(&fl);
    be_vec_free(&img_fl);

    const char *nat_members[3] = { nat_o, ast_o, img_o };
    bt_ar_rcs("build/libigni_native.a", nat_members, 3u);

    char core_objs[IG_CORE_SHARD_COUNT][BE_PATH_MAX];
    const char *full_members[3 + IG_CORE_SHARD_COUNT];
    const char *full_deps[4 + IG_CORE_SHARD_COUNT];
    full_members[0] = nat_o;
    full_members[1] = ast_o;
    full_members[2] = img_o;
    full_deps[0] = nat_o;
    full_deps[1] = ast_o;
    full_deps[2] = img_o;
    for (int i = 0; i < IG_CORE_SHARD_COUNT; i++) {
        snprintf(core_objs[i], sizeof(core_objs[i]), "build/%s/ig_core_u%d.o", c->cc_tag, i);
        full_members[3 + i] = core_objs[i];
        full_deps[3 + i]    = core_objs[i];
    }
    full_deps[3 + IG_CORE_SHARD_COUNT] = "build/libigni_core.a";
    if (be_needs_rebuild("build/libigni.a", full_deps, 4u + IG_CORE_SHARD_COUNT, NULL)) {
        unlink("build/libigni.a");
        bt_ar_rcs("build/libigni.a", full_members, 3u + IG_CORE_SHARD_COUNT);
    }
}

static void bt_build_asan_native(const ig_bcfg_t *c) {
    if (g_done.asan_native) return;
    g_done.asan_native = true;
    bt_build_protocols(c);
    bt_build_shaders(c);
    be_vec_t fl = {0};
    cfg_push_strict_c11(&fl);
    be_vec_push_words(&fl, "-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fPIC");
    cfg_push_native_inc(c, &fl, false);
    const char *extra[2] = { "build/shaders/ui_sdf_nodual.frag.spv.h", "build/protocols/xdg-shell-protocol.c" };
    be_pool_t pool = {0};
    bt_queue_compile(&pool, c->clang, &fl, "src/backends/ig_native_unity.c", "build/asan/asan_native_unity.o", extra, 2u, NULL);
    be_pool_run(&pool);
    be_vec_free(&fl);
}

static void bt_build_release_lib(const ig_bcfg_t *c) {
    if (g_done.rel_lib) return;
    g_done.rel_lib = true;
    cfg_ensure_release_probes((ig_bcfg_t *)c);
    bt_build_protocols(c);
    bt_build_shaders(c);
    be_mkdir_p("build/release-lib");

    const char *rcc = c->has_clang_fatlto ? c->clang : c->cc;
    const char *ropt = c->has_clang_fatlto ? "-Oz -flto -ffat-lto-objects" : "-Os";

    be_vec_t core_fl = {0}, nat_fl = {0}, img_fl = {0}, os_fl = {0};
    cfg_push_strict_c11(&core_fl);
    be_vec_push_words(&core_fl, ropt);
    be_vec_push_words(&core_fl, "-fPIC -ffunction-sections -fdata-sections -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-stack-protector -fno-plt -fmerge-all-constants -fno-math-errno -fno-trapping-math -fvisibility=hidden -fomit-frame-pointer -DIG_NO_CTL -DIG_NO_OS_IN_CORE -Iinclude -Iinclude/igni/core");

    cfg_push_strict_c11(&nat_fl);
    be_vec_push_words(&nat_fl, ropt);
    be_vec_push_words(&nat_fl, "-fPIC -ffunction-sections -fdata-sections -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-stack-protector -fno-plt -fmerge-all-constants -fno-math-errno -fno-trapping-math -fvisibility=hidden -fomit-frame-pointer -DIG_NO_CTL -DIG_OPTIN_LINUX_OS");
    cfg_push_native_inc(c, &nat_fl, false);

    be_vec_extend(&img_fl, &nat_fl);
    be_vec_push_words(&img_fl, c->img_opt_cflags);

    be_vec_extend(&os_fl, &nat_fl);
    be_vec_push(&os_fl, "-Isrc/core");

    be_vec_t nat_no_os = {0};
    be_vec_extend(&nat_no_os, &nat_fl);
    be_vec_push(&nat_no_os, "-DIG_NATIVE_NO_OS");

    char cobjs[IG_CORE_SHARD_COUNT][BE_PATH_MAX];
    const char *members[4 + IG_CORE_SHARD_COUNT];
    be_pool_t pool = {0};
    for (int i = 0; i < IG_CORE_SHARD_COUNT; i++) {
        snprintf(cobjs[i], sizeof(cobjs[i]), "build/release-lib/ig_core_u%d.o", i);
        members[i] = cobjs[i];
        bt_queue_compile(&pool, rcc, &core_fl, k_core_shards[i], cobjs[i], NULL, 0u, NULL);
    }
    const char *nat_extra[2] = { "build/shaders/ui_sdf_nodual.frag.spv.h", "build/protocols/xdg-shell-protocol.c" };
    bt_queue_compile(&pool, rcc, &nat_no_os, "src/backends/ig_native_unity.c", "build/release-lib/ig_native_unity.o", nat_extra, 2u, NULL);
    bt_queue_compile(&pool, rcc, &nat_fl,    "src/backends/ig_asset_unity.c",  "build/release-lib/ig_asset_unity.o",  NULL, 0u, NULL);
    bt_queue_compile(&pool, rcc, &img_fl,    "src/backends/ig_image_load.c",   "build/release-lib/ig_image_load.o",   NULL, 0u, NULL);
    bt_queue_compile(&pool, rcc, &os_fl,     "src/backends/wayland/ig_linux_os_rel.c", "build/release-lib/ig_linux_os_rel.o", NULL, 0u, NULL);
    be_pool_run(&pool);

    members[IG_CORE_SHARD_COUNT + 0] = "build/release-lib/ig_native_unity.o";
    members[IG_CORE_SHARD_COUNT + 1] = "build/release-lib/ig_asset_unity.o";
    members[IG_CORE_SHARD_COUNT + 2] = "build/release-lib/ig_image_load.o";
    members[IG_CORE_SHARD_COUNT + 3] = "build/release-lib/ig_linux_os_rel.o";
    const char *rel_deps[5 + IG_CORE_SHARD_COUNT];
    for (int i = 0; i < 4 + IG_CORE_SHARD_COUNT; i++) rel_deps[i] = members[i];
    rel_deps[4 + IG_CORE_SHARD_COUNT] = "build/libigni_core.a";
    if (be_needs_rebuild("build/libigni_release.a", rel_deps, 5u + IG_CORE_SHARD_COUNT, NULL)) {
        unlink("build/libigni_release.a");
        bt_ar_rcs("build/libigni_release.a", members, 4u + IG_CORE_SHARD_COUNT);
    }

    be_vec_free(&core_fl); be_vec_free(&nat_fl); be_vec_free(&img_fl); be_vec_free(&os_fl); be_vec_free(&nat_no_os);
}

/* ==================== 6. pkg-config Files ==================== */

static void bt_build_pkgconfig(const ig_bcfg_t *c) {
    if (g_done.pkgconfig) return;
    g_done.pkgconfig = true;
    be_mkdir_p("build");
    char pc[2048];
    const char *wl_pkgs = "wayland-client xkbcommon vulkan freetype2 harfbuzz fontconfig libpng";
    snprintf(pc, sizeof(pc),
             "prefix=%s\nexec_prefix=${prefix}\nlibdir=${exec_prefix}/lib\nincludedir=${prefix}/include\n\n"
             "Name: igni\nDescription: Pure ISO C11 Data-Oriented Retained UI Framework (Stonebreak Labs)\n"
             "Version: %s\nRequires: %s\nLibs: -Wl,--gc-sections -L${libdir} -ligni -lm -ldl %s\nCflags: -I${includedir}\n",
             c->prefix, c->version, wl_pkgs, c->img_opt_libs);
    be_write_file("build/igni.pc", pc, 0644);

    snprintf(pc, sizeof(pc),
             "prefix=${pcfiledir}/..\nexec_prefix=${prefix}\nlibdir=${pcfiledir}\nincludedir=${pcfiledir}/../include\n\n"
             "Name: igni\nDescription: Pure ISO C11 Data-Oriented Retained UI Framework (Stonebreak Labs, uninstalled)\n"
             "Version: %s\nRequires: %s\nLibs: -Wl,--gc-sections -L${libdir} -ligni -lm -ldl %s\nCflags: -I${includedir}\n",
             c->version, wl_pkgs, c->img_opt_libs);
    be_write_file("build/igni-uninstalled.pc", pc, 0644);
}

/* ==================== 7. Unified CLI (bin/igni & bin/musl/igni) & Dev Tools ==================== */

static void bt_build_wb_ui_obj(const ig_bcfg_t *c) {
    be_vec_t fl = {0};
    cfg_push_strict_c11(&fl);
    be_vec_push_words(&fl, c->opt);
    be_vec_push(&fl, "-fPIC");
    be_vec_push(&fl, "-ffunction-sections");
    be_vec_push(&fl, "-fdata-sections");
    be_vec_push(&fl, "-Iinclude");
    be_vec_push(&fl, "-Iinclude/igni/core");
    be_vec_push_words(&fl, c->cflags);
    be_pool_t pool = {0};
    bt_queue_compile(&pool, c->cc, &fl, "src/workbench/ig_workbench_ui.c", "build/ig_workbench_ui.o", NULL, 0u, NULL);
    be_pool_run(&pool);
    be_vec_free(&fl);
}

static void bt_build_tools(const ig_bcfg_t *c) {
    if (g_done.tools) return;
    g_done.tools = true;
    /* Wave 1: compile host codegen binaries + workbench_ui + protocols + 8 core shards in parallel */
    be_mkdir_p("bin");
    be_mkdir_p("build");
    be_mkdir_p("build/site_data");
    bt_build_protocols(c);

    be_pool_t gen_pool = {0};
    {
        const char *ins[3] = { "tools/ig_deflate.c", "tools/ig_minipng.c", "tools/gen_doc_blob.c" };
        if (be_needs_rebuild("bin/gen_doc_blob", ins, 3u, "build/gen_doc_blob.d")) {
            be_vec_t v = {0};
            be_vec_push(&v, c->cc); cfg_push_strict_c11(&v); be_vec_push(&v, "-O1");
            if (c->dev_ld_flag[0]) be_vec_push(&v, c->dev_ld_flag);
            be_vec_push_words(&v, "-Iinclude -Iinclude/igni/core -MMD -MF build/gen_doc_blob.d");
            for (size_t i = 0u; i < 3u; i++) be_vec_push(&v, ins[i]);
            be_vec_push(&v, "-o"); be_vec_push(&v, "bin/gen_doc_blob");
            be_pool_add(&gen_pool, &v, NULL); be_vec_free(&v);
        }
    }
    {
        const char *ins[3] = { "tools/ig_deflate.c", "tools/ig_minipng.c", "tools/gen_site_data_blob.c" };
        if (be_needs_rebuild("bin/gen_site_data_blob", ins, 3u, "build/gen_site_data_blob.d")) {
            be_vec_t v = {0};
            be_vec_push(&v, c->cc); cfg_push_strict_c11(&v); be_vec_push(&v, "-O1");
            if (c->dev_ld_flag[0]) be_vec_push(&v, c->dev_ld_flag);
            be_vec_push_words(&v, "-Iinclude -Iinclude/igni/core -MMD -MF build/gen_site_data_blob.d");
            for (size_t i = 0u; i < 3u; i++) be_vec_push(&v, ins[i]);
            be_vec_push(&v, "-o"); be_vec_push(&v, "bin/gen_site_data_blob");
            be_pool_add(&gen_pool, &v, NULL); be_vec_free(&v);
        }
    }
    {
        const char *ins[4] = { "tools/pack_spv.c", "tools/ig_deflate.c", "tools/ig_minipng.c", "src/backends/vulkan/ig_vk_spv_delta.h" };
        if (be_needs_rebuild("bin/pack_spv", ins, 4u, "build/pack_spv.d")) {
            be_vec_t v = {0};
            be_vec_push(&v, c->cc); cfg_push_strict_c11(&v); be_vec_push(&v, "-O1");
            if (c->dev_ld_flag[0]) be_vec_push(&v, c->dev_ld_flag);
            be_vec_push_words(&v, "-MMD -MF build/pack_spv.d tools/ig_deflate.c tools/ig_minipng.c tools/pack_spv.c -o bin/pack_spv");
            be_pool_add(&gen_pool, &v, NULL); be_vec_free(&v);
        }
    }
    {
        const char *ins[1] = { "tools/gen_api_docs.c" };
        if (be_needs_rebuild("bin/gen_api_docs", ins, 1u, "build/gen_api_docs.d")) {
            be_vec_t v = {0};
            be_vec_push(&v, c->cc); cfg_push_strict_c11(&v); be_vec_push(&v, "-O1");
            if (c->dev_ld_flag[0]) be_vec_push(&v, c->dev_ld_flag);
            be_vec_push_words(&v, "-MMD -MF build/gen_api_docs.d tools/gen_api_docs.c -o bin/gen_api_docs");
            be_pool_add(&gen_pool, &v, NULL); be_vec_free(&v);
        }
    }
    be_pool_run(&gen_pool);

    /* Wave 2: run gen_doc_blob & gen_site_data_blob in parallel */
    be_pool_t blob_pool = {0};
    {
        const char *in[2] = { "bin/gen_doc_blob", "include/igni/short.h" };
        if (be_needs_rebuild("build/igni_doc_blob_z.h", in, 2u, NULL)) {
            be_vec_t v = {0}; be_vec_push(&v, "./bin/gen_doc_blob"); be_vec_push(&v, "build/igni_doc_blob_z.h");
            be_pool_add(&blob_pool, &v, NULL); be_vec_free(&v);
        }
    }
    {
        const char *in[1] = { "bin/gen_site_data_blob" };
        if (be_needs_rebuild("build/site_data/site_native_master_blob_z.h", in, 1u, NULL)) {
            be_vec_t v = {0}; be_vec_push(&v, "./bin/gen_site_data_blob"); be_vec_push(&v, "build/site_data");
            be_pool_add(&blob_pool, &v, NULL); be_vec_free(&v);
        }
    }
    be_pool_run(&blob_pool);
    g_done.doc_blob  = true;
    g_done.site_data = true;

    bt_build_native_lib(c);

    char cli_p1[BE_PATH_MAX], cli_p2[BE_PATH_MAX];
    snprintf(cli_p1, sizeof(cli_p1), "build/%s/tools/igni_cli_p1.o", c->cc_tag);
    snprintf(cli_p2, sizeof(cli_p2), "build/%s/tools/igni_cli_p2.o", c->cc_tag);
    be_vec_t fl1 = {0}, fl2 = {0}, wb_fl = {0};
    cfg_push_strict_c11(&fl1);
    be_vec_push_words(&fl1, "-O1 -g -DIGNI_CLI_PART=1 -fPIC -ffunction-sections -fdata-sections");
    cfg_push_native_inc(c, &fl1, false);
    be_vec_push(&fl1, "-pthread");
    be_vec_push_words(&fl1, c->cflags);

    cfg_push_strict_c11(&fl2);
    be_vec_push_words(&fl2, c->opt);
    be_vec_push_words(&fl2, "-DIGNI_CLI_PART=2 -fPIC -ffunction-sections -fdata-sections");
    cfg_push_native_inc(c, &fl2, false);
    be_vec_push(&fl2, "-pthread");
    be_vec_push_words(&fl2, c->cflags);

    cfg_push_strict_c11(&wb_fl);
    be_vec_push_words(&wb_fl, c->opt);
    be_vec_push_words(&wb_fl, "-fPIC -ffunction-sections -fdata-sections -Iinclude -Iinclude/igni/core");
    be_vec_push_words(&wb_fl, c->cflags);

    const char *cli_extra[1] = { "build/igni_doc_blob_z.h" };
    be_pool_t pool = {0};
    bt_queue_compile(&pool, c->cc, &fl1,   "tools/igni_cli_unity.c",          cli_p1,                  cli_extra, 1u, NULL);
    bt_queue_compile(&pool, c->cc, &fl2,   "tools/igni_cli_unity.c",          cli_p2,                  cli_extra, 1u, NULL);
    bt_queue_compile(&pool, c->cc, &wb_fl, "src/workbench/ig_workbench_ui.c", "build/ig_workbench_ui.o", NULL, 0u, NULL);
    be_pool_run(&pool);
    be_vec_free(&fl1);
    be_vec_free(&fl2);
    be_vec_free(&wb_fl);

    const char *link_ins[5] = { cli_p1, cli_p2, "build/ig_workbench_ui.o", "build/libigni_core.a", "build/libigni_native.a" };
    if (be_needs_rebuild("bin/igni", link_ins, 5u, NULL)) {
        be_mkdir_p("bin");
        be_vec_t v = {0};
        be_vec_push(&v, c->cc);
        if (c->dev_ld_flag[0]) be_vec_push(&v, c->dev_ld_flag);
        be_vec_push(&v, "-pthread");
        be_vec_push(&v, "-rdynamic");
        be_vec_push(&v, cli_p1);
        be_vec_push(&v, cli_p2);
        be_vec_push(&v, "build/ig_workbench_ui.o");
        be_vec_push(&v, "-Wl,--whole-archive");
        be_vec_push(&v, "build/libigni_core.a");
        be_vec_push(&v, "build/libigni_native.a");
        be_vec_push(&v, "-Wl,--no-whole-archive");
        be_vec_push(&v, "-o");
        be_vec_push(&v, "bin/igni");
        cfg_push_wl_libs(c, &v, false);
        be_must_run_vec(&v);
        be_vec_free(&v);
    }

    const char *api_src[1] = { "tools/gen_api_docs.c" };
    bt_build_simple_tool(c, "bin/gen_api_docs", api_src, 1u, "-O2", false);
}

/* Instrument the executable that dlopens the guest, not just its test driver. */
static void bt_build_workbench_asan(const ig_bcfg_t *c) {
    bt_build_tools(c);
    bt_build_core_asan(c);
    bt_build_asan_native(c);
    const char *flags = "-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -pthread";
    const char *objects[] = { "build/asan/wb_cli.o", "build/asan/wb_ui.o",
                              "build/asan/libigni_core.a", "build/asan/asan_native_unity.o",
                              "build/asan/wb_assets.o", "build/asan/wb_images.o" };
    const size_t count = sizeof(objects) / sizeof(objects[0]);
    be_vec_t fl = {0};
    cfg_push_strict_c11(&fl);
    cfg_push_native_inc(c, &fl, false);
    be_vec_push_words(&fl, flags);
    be_vec_push(&fl, "-DIGNI_WB_SANITIZED");
    be_pool_t pool = {0};
    bt_queue_compile(&pool, c->clang, &fl, "tools/igni_cli_unity.c", objects[0], NULL, 0u, NULL);
    bt_queue_compile(&pool, c->clang, &fl, "src/workbench/ig_workbench_ui.c", objects[1], NULL, 0u, NULL);
    bt_queue_compile(&pool, c->clang, &fl, "src/backends/ig_asset_unity.c", objects[4], NULL, 0u, NULL);
    be_vec_push_words(&fl, c->img_opt_cflags);
    bt_queue_compile(&pool, c->clang, &fl, "src/backends/ig_image_load.c", objects[5], NULL, 0u, NULL);
    be_pool_run(&pool);
    be_vec_free(&fl);
    if (!be_needs_rebuild("bin/igni-asan", objects, count, NULL)) return;
    be_vec_t v = {0};
    be_vec_push(&v, c->clang);
    be_vec_push_words(&v, flags);
    be_vec_push_words(&v, "-rdynamic -Wl,--whole-archive");
    for (size_t i = 0; i < count; ++i) be_vec_push(&v, objects[i]);
    be_vec_push_words(&v, "-Wl,--no-whole-archive -o bin/igni-asan");
    cfg_push_wl_libs(c, &v, false);
    be_must_run_vec(&v);
    be_vec_free(&v);
}

static void bt_build_check_sdk_drift(const ig_bcfg_t *c) {
    const char *src[2] = { "tools/igni_tool_util.c", "tools/check_sdk_drift.c" };
    bt_build_simple_tool(c, "bin/check_sdk_drift", src, 2u, "-O2", false);
}

static void bt_build_musl_tools(const ig_bcfg_t *c) {
    if (g_done.musl_tools) return;
    g_done.musl_tools = true;
    cfg_ensure_musl_probes((ig_bcfg_t *)c);
    bt_build_doc_blob(c);
    bt_build_site_data(c);
    be_mkdir_p("build/musl");
    be_mkdir_p("bin/musl");

    /* Generate eh_frame-stripping static linker script once */
    if (!be_file_exists("build/musl/musl_strip_eh.lds")) {
        char cmd[1024];
        const char *pg = c->is_arm64 ? "-Wl,-z,max-page-size=65536" : (c->is_x86_64 ? "-Wl,-z,noseparate-code" : "");
        snprintf(cmd, sizeof(cmd),
                 "%s -static -Wl,-z,norelro %s -Wl,--verbose 2>/dev/null | "
                 "awk '/^========/{f=!f; next} !f{next} "
                 "/^[[:space:]]*\\.(eh_frame|eh_frame_hdr|sframe|comment|note\\.gnu\\.property)([[:space:]]+0)?[[:space:]]*:.*\\}[[:space:]]*$/{next} "
                 "/^[[:space:]]*\\/DISCARD\\/[[:space:]]*:/{sub(/\\{/, \"{ *(.eh_frame*) *(.sframe*) *(.note.gnu.property) *(.comment) \")} "
                 "{print}' > build/musl/musl_strip_eh.lds.tmp && "
                 "test -s build/musl/musl_strip_eh.lds.tmp && mv build/musl/musl_strip_eh.lds.tmp build/musl/musl_strip_eh.lds || "
                 "{ rm -f build/musl/musl_strip_eh.lds.tmp; touch build/musl/musl_strip_eh.lds; }",
                 c->musl_cc, pg);
        be_must_run_sh(cmd);
    }

    const char *ins[3] = { "tools/igni_cli_unity.c", "build/igni_doc_blob_z.h", "build/musl/musl_strip_eh.lds" };
    if (be_needs_rebuild("bin/musl/igni", ins, 3u, "build/musl/igni_cli.d")) {
        be_vec_t v = {0};
        be_vec_push(&v, c->musl_cc);
        cfg_push_strict_c11(&v);
        be_vec_push(&v, c->musl_has_oz ? "-Oz" : "-Os");
        be_vec_push_words(&v, "-fwhole-program -ffunction-sections -fdata-sections -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-stack-protector -fno-plt -fno-math-errno -fno-trapping-math -fmerge-all-constants -fomit-frame-pointer -fno-ident -fno-ipa-cp-clone -fno-ipa-sra -falign-functions=1 -falign-jumps=1 -falign-loops=1 -DIGNI_HEADLESS_ONLY -DIGNI_COMPACT_SHADER -DIGNI_COMPACT_DEFLATE -DIG_MINIPNG -Iinclude -Iinclude/igni/core -Ibuild");
        be_vec_push(&v, "-MMD");
        be_vec_push(&v, "-MF");
        be_vec_push(&v, "build/musl/igni_cli.d");
        be_vec_push(&v, "tools/igni_cli_unity.c");
        be_vec_push_words(&v, "-static -pthread -Wl,--gc-sections -Wl,--build-id=none -Wl,-z,norelro -s");
        cfg_push_page_ldflag(c, &v);
        if (be_file_size("build/musl/musl_strip_eh.lds") > 0) {
            be_vec_push(&v, "-Wl,-T,build/musl/musl_strip_eh.lds");
        }
        be_vec_push(&v, "-o");
        be_vec_push(&v, "bin/musl/igni");
        be_vec_push(&v, "-lm");
        be_must_run_vec(&v);
        be_vec_free(&v);
    }

    int64_t sz = be_file_size("bin/musl/igni");
    int64_t cap = c->is_arm64 ? 757760LL : 716800LL;
    printf("musl-igni size: %lld bytes (budget <= %lld bytes)\n", (long long)sz, (long long)cap);
    if (sz <= 0 || sz > cap) {
        fprintf(stderr, "FAIL: bin/musl/igni exceeds budget (%lld > %lld)\n", (long long)sz, (long long)cap);
        exit(1);
    }
}

/* ==================== 8. Freestanding WASM SDK, LTO & Site ==================== */

static void bt_build_wasm_set(const ig_bcfg_t *c, const char *dir, bool lto) {
    be_mkdir_p(dir);
    be_vec_t fl = {0}, core_fl = {0}, pic_fl = {0};
    cfg_push_wasm_flags(&fl, lto, false);
    be_vec_extend(&core_fl, &fl);
    be_vec_push(&core_fl, "-Isrc/core");
    cfg_push_wasm_flags(&pic_fl, lto, true);
    be_vec_push(&pic_fl, "-Isrc/core");

    char libc_o[BE_PATH_MAX], core_o[BE_PATH_MAX], opt_o[BE_PATH_MAX], os_o[BE_PATH_MAX];
    char img_o[BE_PATH_MAX], back_o[BE_PATH_MAX], pic_o[BE_PATH_MAX];
    snprintf(libc_o, sizeof(libc_o), "%s/wasm_libc.o", dir);
    snprintf(core_o, sizeof(core_o), "%s/wasm_core_unity.o", dir);
    snprintf(opt_o,  sizeof(opt_o),  "%s/wasm_opt_unity.o", dir);
    snprintf(os_o,   sizeof(os_o),   "%s/wasm_os_unity.o", dir);
    snprintf(img_o,  sizeof(img_o),  "%s/wasm_image_load.o", dir);
    snprintf(back_o, sizeof(back_o), "%s/wasm_backend.o", dir);
    snprintf(pic_o,  sizeof(pic_o),  "%s/wasm_pic_unity.o", dir);

    be_pool_t pool = {0};
    bt_queue_compile(&pool, c->clang, &fl,      "src/backends/wasm/wasm_libc.c",      libc_o, NULL, 0u, NULL);
    bt_queue_compile(&pool, c->clang, &core_fl, "src/backends/wasm/wasm_core_base.c", core_o, NULL, 0u, NULL);
    bt_queue_compile(&pool, c->clang, &core_fl, "src/backends/wasm/wasm_opt_unity.c", opt_o,  NULL, 0u, NULL);
    bt_queue_compile(&pool, c->clang, &core_fl, "src/backends/wasm/wasm_os_unity.c",  os_o,   NULL, 0u, NULL);
    bt_queue_compile(&pool, c->clang, &fl,      "src/backends/ig_image_load.c",       img_o,  NULL, 0u, NULL);
    bt_queue_compile(&pool, c->clang, &fl,      "src/backends/wasm/ig_wasm.c",        back_o, NULL, 0u, NULL);
    bt_queue_compile(&pool, c->clang, &pic_fl,  "src/backends/wasm/wasm_pic_unity.c", pic_o,  NULL, 0u, NULL);
    be_pool_run(&pool);

    char os_ar[BE_PATH_MAX], pic_ar[BE_PATH_MAX];
    snprintf(os_ar,  sizeof(os_ar),  "%s/libigni_wasm_os.a", dir);
    snprintf(pic_ar, sizeof(pic_ar), "%s/libigni_wasm_pic.a", dir);
    const char *os_m[3]  = { opt_o, os_o, img_o };
    const char *pic_m[1] = { pic_o };
    bt_ar_rcs(os_ar,  os_m,  3u);
    bt_ar_rcs(pic_ar, pic_m, 1u);

    be_vec_free(&fl); be_vec_free(&core_fl); be_vec_free(&pic_fl);
}

static void bt_build_wasm_sdk_objs(const ig_bcfg_t *c) {
    if (g_done.wasm_sdk && g_done.wasm_lto) return;
    g_done.wasm_sdk = true;
    g_done.wasm_lto = true;
    bt_build_wasm_set(c, "build/wasm/sdk", false);
    bt_build_wasm_set(c, "build/wasm",     true);
}

static void bt_wasm_opt_inplace(const ig_bcfg_t *c, const char *wasm_path) {
    if (!c->wasm_opt[0]) return;
    char tmp[BE_PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s.opt", wasm_path);
    be_vec_t v = {0};
    be_vec_push(&v, c->wasm_opt);
    be_vec_push_words(&v, "-Oz --converge --low-memory-unused --enable-bulk-memory --enable-sign-ext --enable-nontrapping-float-to-int --enable-mutable-globals --enable-multivalue --enable-reference-types --enable-simd");
    be_vec_push(&v, wasm_path);
    be_vec_push(&v, "-o");
    be_vec_push(&v, tmp);
    be_must_run_vec(&v);
    be_vec_free(&v);
    if (rename(tmp, wasm_path) != 0) be_die("rename wasm-opt output failed");
}

static void bt_build_core_wasm(const ig_bcfg_t *c) {
    if (g_done.core_wasm) return;
    g_done.core_wasm = true;
    if (!c->wasm_ld[0]) be_die("wasm-ld / rust-lld not found");
    bt_build_wasm_sdk_objs(c);

    be_vec_t fl = {0};
    cfg_push_wasm_flags(&fl, true, false);
    be_pool_t pool = {0};
    bt_queue_compile(&pool, c->clang, &fl, "src/core/ig_core_unity.c", "build/wasm/wasm_core_full.o", NULL, 0u, NULL);
    bt_queue_compile(&pool, c->clang, &fl, "tests/wasm_core_smoke.c",  "build/wasm/wasm_core_smoke.o", NULL, 0u, NULL);
    be_pool_run(&pool);
    be_vec_free(&fl);

    const char *ins[3] = { "build/wasm/wasm_libc.o", "build/wasm/wasm_core_full.o", "build/wasm/wasm_core_smoke.o" };
    if (be_needs_rebuild("build/igni_core.wasm", ins, 3u, NULL)) {
        be_vec_t v = {0};
        be_vec_push_words(&v, c->wasm_ld);
        be_vec_push_words(&v, "--no-entry --allow-undefined --gc-sections --strip-all --compress-relocations --merge-data-segments -O2 --lto-O3 -z stack-size=1048576 --initial-memory=16777216 --max-memory=33554432");
        for (size_t i = 0u; i < 3u; i++) be_vec_push(&v, ins[i]);
        be_vec_push(&v, "-o");
        be_vec_push(&v, "build/igni_core.wasm");
        be_must_run_vec(&v);
        be_vec_free(&v);
        bt_wasm_opt_inplace(c, "build/igni_core.wasm");
    }
    int64_t sz = be_file_size("build/igni_core.wasm");
    printf("core-wasm size: %lld bytes (budget <= 81920 bytes)\n", (long long)sz);
    if (sz <= 0 || sz > 81920LL) {
        fprintf(stderr, "FAIL: build/igni_core.wasm exceeds 81920 B budget (%lld)\n", (long long)sz);
        exit(1);
    }
}

static const char *bt_get_igni_cli(const ig_bcfg_t *c) {
    if (c->igni_cli_bin[0]) return c->igni_cli_bin;
    if (be_file_exists("bin/igni")) return "bin/igni";
    if (be_file_exists("bin/musl/igni")) return "bin/musl/igni";
    bt_build_tools(c);
    return "bin/igni";
}

static void bt_copy_wasm_shaders_to_site(void) {
    be_mkdir_p("site/shaders/webgpu");
    be_mkdir_p("site/shaders/webgl2");
    be_vec_t wgsl = {0}, glv = {0}, glf = {0};
    be_glob_dir("shaders/webgpu", ".wgsl", &wgsl);
    be_glob_dir("shaders/webgl2", ".vert", &glv);
    be_glob_dir("shaders/webgl2", ".frag", &glf);
    char dst[BE_PATH_MAX];
    for (size_t i = 0u; i < wgsl.count; i++) {
        snprintf(dst, sizeof(dst), "site/shaders/webgpu/%s", cfg_basename(wgsl.items[i]));
        be_copy_file(wgsl.items[i], dst, 0644);
    }
    for (size_t i = 0u; i < glv.count; i++) {
        snprintf(dst, sizeof(dst), "site/shaders/webgl2/%s", cfg_basename(glv.items[i]));
        be_copy_file(glv.items[i], dst, 0644);
    }
    for (size_t i = 0u; i < glf.count; i++) {
        snprintf(dst, sizeof(dst), "site/shaders/webgl2/%s", cfg_basename(glf.items[i]));
        be_copy_file(glf.items[i], dst, 0644);
    }
    be_vec_free(&wgsl); be_vec_free(&glv); be_vec_free(&glf);
}

static void bt_build_wasm_hello(const ig_bcfg_t *c) {
    bt_build_wasm_sdk_objs(c);
    const char *cli = bt_get_igni_cli(c);
    char exe[BE_PATH_MAX];
    snprintf(exe, sizeof(exe), "./%s", cli);
    char *av[8] = { exe, (char *)"build", (char *)"examples/hello_app", (char *)"--wasm", (char *)"--release", (char *)"--out", (char *)"site/igni_hello.wasm", NULL };
    be_must_run(av);
    int64_t sz = be_file_size("site/igni_hello.wasm");
    printf("hello-wasm size: %lld bytes (budget <= 215040 bytes)\n", (long long)sz);
    if (sz <= 0 || sz > 215040LL) {
        fprintf(stderr, "FAIL: site/igni_hello.wasm exceeds 215040 B budget (%lld)\n", (long long)sz);
        exit(1);
    }
}

static void bt_build_wasm_showcase(const ig_bcfg_t *c, const char *src, const char *obj, const char *out_wasm) {
    if (!c->wasm_ld[0]) be_die("wasm-ld / rust-lld not found");
    bt_build_wasm_sdk_objs(c);
    be_vec_t fl = {0};
    cfg_push_wasm_flags(&fl, true, false);
    be_pool_t pool = {0};
    bt_queue_compile(&pool, c->clang, &fl, src, obj, NULL, 0u, NULL);
    be_pool_run(&pool);
    be_vec_free(&fl);

    const char *ins[5] = { "build/wasm/wasm_libc.o", "build/wasm/wasm_core_unity.o", "build/wasm/wasm_backend.o", obj, "build/wasm/libigni_wasm_os.a" };
    if (be_needs_rebuild(out_wasm, ins, 5u, NULL)) {
        be_vec_t v = {0};
        be_vec_push_words(&v, c->wasm_ld);
        be_vec_push_words(&v, "--no-entry --allow-undefined --gc-sections --strip-all --compress-relocations --merge-data-segments -O2 --lto-O3 -z stack-size=1048576 --initial-memory=25165824 --max-memory=67108864");
        for (size_t i = 0u; i < 5u; i++) be_vec_push(&v, ins[i]);
        be_vec_push(&v, "-o");
        be_vec_push(&v, out_wasm);
        be_must_run_vec(&v);
        be_vec_free(&v);
        bt_wasm_opt_inplace(c, out_wasm);
    }
    bt_copy_wasm_shaders_to_site();
}

static void bt_build_wasm_site(const ig_bcfg_t *c) {
    bt_build_wasm_sdk_objs(c);
    bt_build_site_shaders(c);
    bt_build_site_data(c);
    bt_build_studio_sdk(c);
    bt_build_check_sdk_drift(c);
    const char *cli = bt_get_igni_cli(c);
    char exe[BE_PATH_MAX];
    snprintf(exe, sizeof(exe), "./%s", cli);
    char *av[8] = { exe, (char *)"build", (char *)"examples/flagship_site", (char *)"--wasm", (char *)"--release", (char *)"--out", (char *)"site/igni_site.wasm", NULL };
    be_must_run(av);
    bt_copy_wasm_shaders_to_site();
    char *dr[3] = { (char *)"./bin/check_sdk_drift", (char *)"--check-wasm-chunks", NULL };
    be_must_run(dr);
}

static void bt_build_workbench_wasm_objs(const ig_bcfg_t *c) {
    be_mkdir_p("build/wasm");
    be_vec_t fl = {0}, pic_fl = {0};
    cfg_push_wasm_flags(&fl, true, false);
    cfg_push_wasm_flags(&pic_fl, true, true);
    be_pool_t pool = {0};
    bt_queue_compile(&pool, c->clang, &fl,     "src/workbench/ig_workbench_ui.c", "build/wasm/ig_workbench_ui.o", NULL, 0u, NULL);
    bt_queue_compile(&pool, c->clang, &pic_fl, "src/workbench/ig_workbench_ui.c", "build/wasm/chunk_workbench_ui.o", NULL, 0u, NULL);
    be_pool_run(&pool);
    be_vec_free(&fl); be_vec_free(&pic_fl);
}

/* ==================== 9. Native Examples & Release Binaries ==================== */

static void bt_link_native_app(const ig_bcfg_t *c, be_pool_t *pool, const char *src, const char *out,
                               bool site_mode) {
    char dep[BE_PATH_MAX];
    snprintf(dep, sizeof(dep), "build/%s.d", cfg_basename(out));
    const char *ins[4] = { src, "build/libigni_native.a", "build/libigni_core.a", site_mode ? "build/ig_workbench_ui.o" : NULL };
    if (!be_needs_rebuild(out, ins, site_mode ? 4u : 3u, dep)) return;
    be_mkdir_parent(out);
    be_vec_t v = {0};
    be_vec_push(&v, c->cc);
    cfg_push_strict_c11(&v);
    be_vec_push_words(&v, c->opt);
    be_vec_push(&v, "-fPIC");
    cfg_push_native_inc(c, &v, false);
    be_vec_push_words(&v, c->cflags);
    if (c->dev_ld_flag[0]) be_vec_push(&v, c->dev_ld_flag);
    be_vec_push(&v, "-MMD");
    be_vec_push(&v, "-MF");
    be_vec_push(&v, dep);
    if (site_mode) be_vec_push(&v, "-rdynamic");
    be_vec_push(&v, src);
    if (site_mode) {
        be_vec_push(&v, "build/ig_workbench_ui.o");
        be_vec_push(&v, "-Wl,--whole-archive");
        be_vec_push(&v, "build/libigni_core.a");
        be_vec_push(&v, "-Wl,--no-whole-archive");
        be_vec_push(&v, "build/libigni_native.a");
    } else {
        be_vec_push(&v, "build/libigni_native.a");
        be_vec_push(&v, "build/libigni_core.a");
        be_vec_push(&v, "-Wl,--gc-sections");
    }
    be_vec_push(&v, "-o");
    be_vec_push(&v, out);
    cfg_push_wl_libs(c, &v, false);
    be_pool_add(pool, &v, NULL);
    be_vec_free(&v);
}

static void bt_build_examples(const ig_bcfg_t *c, bool include_mods) {
    bt_build_native_lib(c);
    bt_build_site_shaders(c);
    bt_build_site_data(c);
    bt_build_wb_ui_obj(c);

    be_pool_t pool = {0};
    bt_link_native_app(c, &pool, "examples/hello_app/main.c",     "bin/igni-hello",       false);
    bt_link_native_app(c, &pool, "examples/sysmon/main.c",        "bin/igni-sysmon",      false);
    bt_link_native_app(c, &pool, "examples/notes/main.c",         "bin/igni-notes",       false);
    bt_link_native_app(c, &pool, "examples/m2_showcase.c",        "bin/igni-m2-showcase", false);
    bt_link_native_app(c, &pool, "examples/m3_showcase.c",        "bin/igni-m3-showcase", false);
    bt_link_native_app(c, &pool, "examples/flagship_site/main.c", "bin/igni-site",        true);
    be_pool_run(&pool);

    if (include_mods) {
        bt_build_tools(c);
        char *m1[7] = { (char *)"./bin/igni", (char *)"build", (char *)"examples/workbench_demo", (char *)"--mod", (char *)"--out", (char *)"build/demo_mod.so", NULL };
        char *m2[7] = { (char *)"./bin/igni", (char *)"build", (char *)"examples/flagship_site",  (char *)"--mod", (char *)"--out", (char *)"build/flagship_site_mod.so", NULL };
        be_must_run(m1);
        be_must_run(m2);
    }
    g_done.examples = true;
}

static void bt_build_release_bins(const ig_bcfg_t *c) {
    if (g_done.release_bins) return;
    g_done.release_bins = true;
    cfg_ensure_release_probes((ig_bcfg_t *)c);
    bt_build_protocols(c);
    bt_build_shaders(c);
    bt_build_site_shaders(c);
    bt_build_site_data(c);

    const char *rcc = c->has_clang ? c->clang : c->cc;
    const char *rdir = c->has_clang ? "build/release-clang" : "build/release";
    be_mkdir_p(rdir);
    be_mkdir_p("bin/release");

    be_vec_t common = {0}, core_fl = {0}, site_fl = {0}, nat_fl = {0}, os_fl = {0}, ldflags = {0};
    cfg_push_strict_c11(&common);
    be_vec_push(&common, c->has_clang ? "-Oz" : "-Os");
    be_vec_push(&common, c->has_clang ? "-flto" : "-flto=auto");
    be_vec_push_words(&common, "-ffunction-sections -fdata-sections -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-stack-protector -fno-plt -fno-math-errno -fno-trapping-math -fmerge-all-constants -fomit-frame-pointer -fno-ident -DIG_NO_CTL");

    be_vec_extend(&core_fl, &common);
    be_vec_push_words(&core_fl, "-fvisibility=hidden -Iinclude -Iinclude/igni/core -Isrc/core");

    be_vec_extend(&site_fl, &common);
    be_vec_push_words(&site_fl, "-Iinclude -Iinclude/igni/core -Isrc/core");

    be_vec_extend(&nat_fl, &common);
    be_vec_push_words(&nat_fl, "-fvisibility=hidden -DIG_OPTIN_LINUX_OS");
    cfg_push_native_inc(c, &nat_fl, true);

    be_vec_extend(&os_fl, &nat_fl);
    be_vec_push(&os_fl, "-Isrc/core");

    be_vec_t nat_no_os = {0};
    be_vec_extend(&nat_no_os, &nat_fl);
    be_vec_push(&nat_no_os, "-DIG_NATIVE_NO_OS");

    be_vec_push(&ldflags, c->has_clang ? "-Oz" : "-Os");
    be_vec_push(&ldflags, c->has_clang ? "-flto" : "-flto=auto");
    if (c->has_rel_lld) be_vec_push_words(&ldflags, "-fuse-ld=lld -Wl,-O2 -Wl,--lto-O3 -Wl,--icf=all");
    be_vec_push_words(&ldflags, "-Wl,--gc-sections -Wl,--as-needed -Wl,--build-id=none -Wl,--no-eh-frame-hdr -Wl,-z,norelro -s");
    if (c->has_rel_relr) be_vec_push(&ldflags, "-Wl,-z,pack-relative-relocs");
    cfg_push_page_ldflag(c, &ldflags);

    char core_o[BE_PATH_MAX], site_o[BE_PATH_MAX];
    char nat_o[BE_PATH_MAX], os_o[BE_PATH_MAX], os_a[BE_PATH_MAX], wb_o[BE_PATH_MAX], img_o[BE_PATH_MAX], dynsym[BE_PATH_MAX];
    snprintf(core_o, sizeof(core_o), "%s/ig_core_unity.o", rdir);
    snprintf(site_o, sizeof(site_o), "%s/ig_core_site_unity.o", rdir);
    snprintf(nat_o,  sizeof(nat_o),  "%s/ig_native_unity.o", rdir);
    snprintf(os_o,   sizeof(os_o),   "%s/ig_rel_os.o", rdir);
    snprintf(os_a,   sizeof(os_a),   "%s/libigni_rel_os.a", rdir);
    snprintf(wb_o,   sizeof(wb_o),   "%s/ig_workbench_ui.o", rdir);
    snprintf(img_o,  sizeof(img_o),  "%s/ig_image_load.o", rdir);
    snprintf(dynsym, sizeof(dynsym), "%s/site_dynsym.list", rdir);

    be_vec_t img_fl = {0};
    be_vec_extend(&img_fl, &nat_fl);
    be_vec_push(&img_fl, "-DIG_IMAGE_URL_ALIAS_ONLY");

    /* Compile single-TU release core/site + native + os + workbench + image-loader in parallel */
    const char *nat_extra[2] = { "build/shaders/ui_sdf_nodual.frag.spv.h", "build/protocols/xdg-shell-protocol.c" };
    be_pool_t pool = {0};
    bt_queue_compile(&pool, rcc, &core_fl,   "src/backends/wasm/wasm_core_base.c",    core_o, NULL, 0u, NULL);
    bt_queue_compile(&pool, rcc, &site_fl,   "src/backends/wasm/wasm_core_base.c",    site_o, NULL, 0u, NULL);
    bt_queue_compile(&pool, rcc, &nat_no_os, "src/backends/ig_native_unity.c",        nat_o,  nat_extra, 2u, NULL);
    bt_queue_compile(&pool, rcc, &os_fl,     "src/backends/wayland/ig_linux_os_rel.c", os_o,  NULL, 0u, NULL);
    bt_queue_compile(&pool, rcc, &core_fl,   "src/workbench/ig_workbench_ui.c",       wb_o,   NULL, 0u, NULL);
    bt_queue_compile(&pool, rcc, &img_fl,    "src/backends/ig_image_load.c",          img_o,  NULL, 0u, NULL);
    be_pool_run(&pool);
    be_vec_free(&img_fl);

    const char *os_m[1] = { os_o };
    bt_ar_rcs(os_a, os_m, 1u);

    /* Generate dynamic-list for site plugin exports */
    const char *rsp[1] = { "examples/flagship_site/wasm_exports.rsp" };
    if (be_needs_rebuild(dynsym, rsp, 1u, NULL)) {
        char cmd[512];
        snprintf(cmd, sizeof(cmd),
                 "sed -n 's/^--export-if-defined=\\(ig_[a-zA-Z0-9_]*\\)$/  \\1;/p' examples/flagship_site/wasm_exports.rsp > %s.syms && "
                 "test -s %s.syms && { echo '{'; cat %s.syms; echo '};'; } > %s && rm -f %s.syms",
                 dynsym, dynsym, dynsym, dynsym, dynsym);
        be_must_run_sh(cmd);
    }

    /* Link all 4 stripped release binaries in parallel */
    static const struct { const char *src; const char *out; bool site; } k_rel[4] = {
        { "examples/hello_app/main.c",     "bin/release/igni-hello",  false },
        { "examples/notes/main.c",         "bin/release/igni-notes",  false },
        { "examples/sysmon/main.c",        "bin/release/igni-sysmon", false },
        { "examples/flagship_site/main.c", "bin/release/igni-site",   true  },
    };
    be_pool_t lpool = {0};
    for (size_t k = 0u; k < 4u; k++) {
        be_vec_t v = {0};
        be_vec_push(&v, rcc);
        be_vec_extend(&v, &nat_fl);
        be_vec_push(&v, k_rel[k].src);
        if (k_rel[k].site) { be_vec_push(&v, wb_o); be_vec_push(&v, img_o); }
        be_vec_push(&v, nat_o);
        be_vec_push(&v, k_rel[k].site ? site_o : core_o);
        be_vec_push(&v, os_a);
        be_vec_extend(&v, &ldflags);
        if (k_rel[k].site) {
            if (c->has_rel_lld) {
                be_vec_push_words(&v, "-Wl,-mllvm,-enable-machine-outliner -Wl,-mllvm,-inline-threshold=-25 -Wl,-mllvm,-inlinehint-threshold=0 -Wl,-mllvm,-min-jump-table-entries=32");
            }
            char dl[BE_PATH_MAX];
            snprintf(dl, sizeof(dl), "-Wl,--dynamic-list=%s", dynsym);
            be_vec_push(&v, dl);
        }
        be_vec_push(&v, "-o");
        be_vec_push(&v, k_rel[k].out);
        cfg_push_wl_libs(c, &v, true);
        be_pool_add(&lpool, &v, NULL);
        be_vec_free(&v);
    }
    be_pool_run(&lpool);

#define IG_REL_HELLO_CAP(c) ((c)->is_arm64 ? 560128LL : 373760LL)
#define IG_REL_SITE_CAP(c)  ((c)->is_arm64 ? 1685504LL : 1677722LL)

    int64_t hsz = be_file_size("bin/release/igni-hello");
    int64_t ssz = be_file_size("bin/release/igni-site");
    int64_t hcap = IG_REL_HELLO_CAP(c);
    int64_t scap = IG_REL_SITE_CAP(c);
    printf("release sizes: igni-hello=%lld B (<= %lld), igni-site=%lld B (<= %lld)\n",
           (long long)hsz, (long long)hcap, (long long)ssz, (long long)scap);
    if (hsz <= 0 || hsz > hcap || ssz <= 0 || ssz > scap) {
        fprintf(stderr, "FAIL: release binary exceeds budget\n");
        exit(1);
    }

    be_vec_free(&common); be_vec_free(&core_fl); be_vec_free(&site_fl);
    be_vec_free(&nat_fl); be_vec_free(&os_fl); be_vec_free(&nat_no_os); be_vec_free(&ldflags);
}

/* ==================== 10. SDK Installation (make install) ==================== */

static void bt_install_glob(const char *src_dir, const char *suffix, const char *dst_dir, mode_t mode) {
    be_mkdir_p(dst_dir);
    be_vec_t files = {0};
    be_glob_dir(src_dir, suffix, &files);
    char dst[BE_PATH_MAX];
    for (size_t i = 0u; i < files.count; i++) {
        snprintf(dst, sizeof(dst), "%s/%s", dst_dir, cfg_basename(files.items[i]));
        be_copy_file(files.items[i], dst, mode);
    }
    be_vec_free(&files);
}

static void bt_do_install(const ig_bcfg_t *c) {
    bt_build_native_lib(c);
    bt_build_release_lib(c);
    bt_build_pkgconfig(c);
    bt_build_tools(c);

    char root[BE_PATH_MAX], dst[BE_PATH_MAX];
    snprintf(root, sizeof(root), "%s%s", c->destdir, c->prefix);

    /* Public headers */
    snprintf(dst, sizeof(dst), "%s/include/igni/igni.h", root);   be_copy_file("include/igni/igni.h", dst, 0644);
    snprintf(dst, sizeof(dst), "%s/include/igni/short.h", root);  be_copy_file("include/igni/short.h", dst, 0644);
    snprintf(dst, sizeof(dst), "%s/include/igni/core", root);             bt_install_glob("include/igni/core", ".h", dst, 0644);
    snprintf(dst, sizeof(dst), "%s/include/igni/backends", root);         bt_install_glob("include/igni/backends", ".h", dst, 0644);
    snprintf(dst, sizeof(dst), "%s/include/igni/backends/vulkan", root);  bt_install_glob("include/igni/backends/vulkan", ".h", dst, 0644);
    snprintf(dst, sizeof(dst), "%s/include/igni/backends/wayland", root); bt_install_glob("include/igni/backends/wayland", ".h", dst, 0644);
    snprintf(dst, sizeof(dst), "%s/include/igni/backends/wasm", root);    bt_install_glob("include/igni/backends/wasm", ".h", dst, 0644);

    /* Static libraries, pkg-config, CLI */
    snprintf(dst, sizeof(dst), "%s/lib/libigni_core.a", root);    be_copy_file("build/libigni_core.a", dst, 0644);
    snprintf(dst, sizeof(dst), "%s/lib/libigni_native.a", root);  be_copy_file("build/libigni_native.a", dst, 0644);
    snprintf(dst, sizeof(dst), "%s/lib/libigni.a", root);         be_copy_file("build/libigni.a", dst, 0644);
    snprintf(dst, sizeof(dst), "%s/lib/libigni_release.a", root); be_copy_file("build/libigni_release.a", dst, 0644);
    snprintf(dst, sizeof(dst), "%s/lib/pkgconfig/igni.pc", root); be_copy_file("build/igni.pc", dst, 0644);
    snprintf(dst, sizeof(dst), "%s/bin/igni", root);              be_copy_file("bin/igni", dst, 0755);

    /* 5 Consumer skills */
    static const char *const k_skills[5] = { "igni-craft", "igni-testing", "igni-components", "igni-shaders", "igni-backends" };
    for (size_t i = 0u; i < 5u; i++) {
        char src[BE_PATH_MAX];
        snprintf(src, sizeof(src), "skills/%s/SKILL.md", k_skills[i]);
        snprintf(dst, sizeof(dst), "%s/share/igni/skills/%s/SKILL.md", root, k_skills[i]);
        be_copy_file(src, dst, 0644);
    }

    /* WASM SDK objects, thin JS hosts & shaders */
    snprintf(dst, sizeof(dst), "%s/share/igni/wasm/wasm_libc", root);       bt_install_glob("src/backends/wasm/wasm_libc", ".h", dst, 0644);
    snprintf(dst, sizeof(dst), "%s/share/igni/wasm/shaders/webgpu", root);  bt_install_glob("shaders/webgpu", ".wgsl", dst, 0644);
    snprintf(dst, sizeof(dst), "%s/share/igni/wasm/shaders/webgl2", root);  bt_install_glob("shaders/webgl2", ".vert", dst, 0644);
    snprintf(dst, sizeof(dst), "%s/share/igni/wasm/shaders/webgl2", root);  bt_install_glob("shaders/webgl2", ".frag", dst, 0644);
    static const char *const k_js[4] = { "igni_host.js", "igni_webgpu.js", "igni_webgl2.js", "igni_web_os.js" };
    for (size_t i = 0u; i < 4u; i++) {
        char src[BE_PATH_MAX];
        snprintf(src, sizeof(src), "site/%s", k_js[i]);
        snprintf(dst, sizeof(dst), "%s/share/igni/wasm/%s", root, k_js[i]);
        be_copy_file(src, dst, 0644);
    }
    static const char *const k_wobjs[6] = { "wasm_libc.o", "wasm_core_unity.o", "wasm_backend.o", "libigni_wasm_os.a", "libigni_wasm_pic.a", "wasm_image_load.o" };
    for (size_t i = 0u; i < 6u; i++) {
        char src[BE_PATH_MAX];
        snprintf(src, sizeof(src), "build/wasm/sdk/%s", k_wobjs[i]);
        if (be_file_exists(src)) {
            snprintf(dst, sizeof(dst), "%s/share/igni/wasm/%s", root, k_wobjs[i]);
            be_copy_file(src, dst, 0644);
        }
    }
    printf("Installed Igni %s SDK to %s\n", c->version, root);
}

#endif /* IG_BUILD_TARGETS_H */
