/*
 * tools/build_tests.h — Data-Driven Test Suite Registry & Verification Runners
 *
 * Replaces ~900 lines of copy-pasted GNU Make test rules with one clean C11 table
 * supporting GCC, Clang, static musl, ASan+UBSan+LSan, Vulkan, and Wayland suites.
 */
#ifndef IG_BUILD_TESTS_H
#define IG_BUILD_TESTS_H

#include "build_targets.h"

typedef enum {
    IG_TC_DEV = 0,
    IG_TC_GCC,
    IG_TC_CLANG,
    IG_TC_MUSL,
    IG_TC_ASAN
} ig_tc_t;

typedef struct {
    const char *target;      /* e.g. "test-find" */
    const char *bin_base;    /* e.g. "test_find" -> bin/test_find{,_clang,_musl,_asan} */
    const char *src;         /* e.g. "tests/test_find.c" */
    const char *extra_src;   /* optional 2nd .c (e.g. src/workbench/ig_workbench_ui.c) */
    const char *extra_flags; /* optional -D... -I... */
    bool        stack_uar;   /* detect_stack_use_after_return=1 in ASan */
    bool        in_fast;     /* included in check-fast */
    bool        needs_tools; /* requires bin/igni before running */
    bool        standalone;  /* no libigni_core.a (e.g. test_wasm_alloc, test_v5_m4_lint) */
    bool        no_musl;     /* skip musl build (e.g. test_igni_index, test_v5_m4_lint) */
} ig_core_suite_t;

static const ig_core_suite_t k_core_suites[] = {
    { "test-m1",                 "test_m1_core",             "tests/test_m1_core.c",             NULL, NULL,                                  false, true,  false, false, false },
    { "test-wasm-alloc",         "test_wasm_alloc",          "tests/test_wasm_alloc.c",          NULL, NULL,                                  false, true,  false, true,  true  },
    { "test-m3-unit",            "test_m3_components",       "tests/test_m3_components.c",       NULL, NULL,                                  false, true,  false, false, false },
    { "test-find",               "test_find",                "tests/test_find.c",                NULL, NULL,                                  false, true,  false, false, false },
    { "test-os-plumbing-core",   "test_os_plumbing",         "tests/test_os_plumbing.c",         NULL, NULL,                                  false, true,  false, false, false },
    { "test-images-core",        "test_images",              "tests/test_images.c",              NULL, NULL,                                  false, true,  false, false, false },
    { "test-browser-polish",     "test_browser_polish",      "tests/test_browser_polish.c",      NULL, NULL,                                  false, true,  false, false, false },
    { "test-datagrid-async",     "test_datagrid_async",      "tests/test_datagrid_async.c",      NULL, NULL,                                  false, true,  false, false, false },
    { "test-widgets-v4",         "test_widgets_v4",          "tests/test_widgets_v4.c",          NULL, NULL,                                  false, true,  false, false, false },
    { "test-agent",              "test_agent",               "tests/test_agent.c",               NULL, NULL,                                  false, true,  false, false, false },
    { "test-v5-m1a",             "test_v5_m1a",              "tests/test_v5_m1a.c",              NULL, "-D_POSIX_C_SOURCE=200809L",           false, true,  false, false, false },
    { "test-v5-m1b",             "test_v5_m1b",              "tests/test_v5_m1b.c",              NULL, NULL,                                  true,  true,  false, false, false },
    { "test-v5-m2-slider",       "test_v5_m2_slider",        "tests/test_v5_m2_slider.c",        NULL, NULL,                                  true,  true,  false, false, false },
    { "test-v5-m2-dual-tex-core","test_v5_m2_dual_tex",      "tests/test_v5_m2_dual_tex.c",      NULL, NULL,                                  true,  true,  false, false, false },
    { "test-v5-m2-canvas",       "test_v5_m2_canvas",        "tests/test_v5_m2_canvas.c",        NULL, NULL,                                  true,  true,  false, false, false },
    { "test-v5-m2-listitem",     "test_v5_m2_listitem",      "tests/test_v5_m2_listitem.c",      NULL, NULL,                                  true,  true,  false, false, false },
    { "test-v5-m2-icons",        "test_v5_m2_icons",         "tests/test_v5_m2_icons.c",         NULL, NULL,                                  true,  true,  false, false, false },
    { "test-v5-m2-dnd",          "test_v5_m2_dnd",           "tests/test_v5_m2_dnd.c",           NULL, NULL,                                  true,  true,  false, false, false },
    { "test-v5-m3-arctext",      "test_v5_m3_arctext",       "tests/test_v5_m3_arctext.c",       NULL, NULL,                                  true,  true,  false, false, false },
    { "test-v5-m3-typography-c", "test_v5_m3_typography",    "tests/test_v5_m3_typography.c",    NULL, NULL,                                  true,  true,  false, false, false },
    { "test-v5-m3-input",        "test_v5_m3_input",         "tests/test_v5_m3_input.c",         NULL, NULL,                                  true,  true,  false, false, false },
    { "test-v5-m4-lint",         "test_v5_m4_lint",          "tests/test_v5_m4_lint.c",          NULL, NULL,                                  false, false, true,  true,  true  },
    { "test-v5-m5-smooth-menus", "test_v5_m5_smooth_menus",  "tests/test_v5_m5_smooth_menus.c",  NULL, NULL,                                  true,  true,  false, false, false },
    { "test-v5-m5-channel",      "test_v5_m5_channel",       "tests/test_v5_m5_channel.c",       NULL, "-D_POSIX_C_SOURCE=200809L -Isrc/core",true,  true,  false, false, false },
    { "test-v5-m5-async-ui",     "test_v5_m5_async_ui",      "tests/test_v5_m5_async_ui.c",      NULL, NULL,                                  true,  true,  false, false, false },
    { "test-v5-state-store",     "test_v5_state_store",      "tests/test_v5_state_store.c",      NULL, NULL,                                  true,  true,  false, false, false },
    { "test-v5-m5-antislop",     "test_v5_m5_antislop",      "tests/test_v5_m5_antislop.c",      NULL, NULL,                                  false, true,  true,  true,  true  },
    { "test-workbench-shared",   "test_workbench_shared",    "tests/test_workbench_shared.c",    "src/workbench/ig_workbench_ui.c", NULL,     false, false, false, false, false },
    { "test-text-stress",        "test_text_stress_and_lint","tests/test_text_stress_and_lint.c",NULL, NULL,                                  false, false, true,  false, false },
    { "test-input-overflow",     "test_input_overflow_audit","tests/test_input_overflow_audit.c",NULL, NULL,                                  false, true,  false, false, false },
};
#define IG_CORE_SUITE_COUNT (sizeof(k_core_suites) / sizeof(k_core_suites[0]))

static void btest_suite_bin_path(const ig_core_suite_t *s, ig_tc_t tc, char *out, size_t cap) {
    const char *suf = (tc == IG_TC_CLANG) ? "_clang" : (tc == IG_TC_MUSL) ? "_musl" : (tc == IG_TC_ASAN) ? "_asan" : "";
    snprintf(out, cap, "bin/%s%s", s->bin_base, suf);
}

static void btest_queue_core_suite(const ig_bcfg_t *c, be_pool_t *pool, const ig_core_suite_t *s, ig_tc_t tc) {
    char out[BE_PATH_MAX], dep[BE_PATH_MAX];
    btest_suite_bin_path(s, tc, out, sizeof(out));
    snprintf(dep, sizeof(dep), "build/%s.d", cfg_basename(out));

    const char *cc = c->cc;
    const char *lib = "build/libigni_core.a";
    if (tc == IG_TC_GCC)   { cc = c->gcc;     lib = "build/gcc/libigni_core.a"; }
    if (tc == IG_TC_CLANG) { cc = c->clang;   lib = "build/clang/libigni_core.a"; }
    if (tc == IG_TC_MUSL)  { cc = c->musl_cc; lib = "build/musl/libigni_core.a"; }
    if (tc == IG_TC_ASAN)  { cc = c->clang;   lib = "build/asan/libigni_core.a"; }

    const char *ins[3] = { s->src, s->extra_src, s->standalone ? NULL : lib };
    size_t ni = 0u;
    const char *chk[3];
    for (size_t i = 0u; i < 3u; i++) if (ins[i]) chk[ni++] = ins[i];
    if (!be_needs_rebuild(out, chk, ni, dep)) return;

    be_mkdir_p("bin");
    be_vec_t v = {0};
    be_vec_push(&v, cc);
    cfg_push_strict_c11(&v);
    if (tc == IG_TC_MUSL) {
        be_vec_push(&v, "-O2");
        be_vec_push(&v, "-static");
    } else if (tc == IG_TC_ASAN) {
        be_vec_push_words(&v, "-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer");
    } else {
        be_vec_push_words(&v, c->opt);
        if ((tc == IG_TC_DEV || tc == IG_TC_CLANG) && c->dev_ld_flag[0]) be_vec_push(&v, c->dev_ld_flag);
    }
    if (s->extra_flags) be_vec_push_words(&v, s->extra_flags);
    be_vec_push(&v, "-Iinclude");
    be_vec_push(&v, "-Iinclude/igni/core");
    be_vec_push(&v, "-MMD");
    be_vec_push(&v, "-MF");
    be_vec_push(&v, dep);
    be_vec_push(&v, s->src);
    if (s->extra_src) be_vec_push(&v, s->extra_src);
    if (!s->standalone) {
        be_vec_push(&v, lib);
        be_vec_push(&v, "-Wl,--gc-sections");
    }
    be_vec_push(&v, "-o");
    be_vec_push(&v, out);
    be_vec_push(&v, "-lm");
    be_pool_add(pool, &v, NULL);
    be_vec_free(&v);
}

static void btest_run_bin(const char *bin, bool asan, bool stack_uar, bool no_leaks, const char *arg1) {
    char exe[BE_PATH_MAX];
    snprintf(exe, sizeof(exe), "./%s", bin);
    char *av[3] = { exe, (char *)arg1, NULL };
    int rc;
    if (asan) {
        const char *aopt = no_leaks ? "detect_leaks=0" : (stack_uar ? "detect_leaks=1:detect_stack_use_after_return=1" : "detect_leaks=1");
        rc = be_run_sync_env(av, "ASAN_OPTIONS", aopt, "UBSAN_OPTIONS", "print_stacktrace=1:halt_on_error=1");
    } else {
        rc = be_run_sync_env(av, NULL, NULL, NULL, NULL);
    }
    if (rc != 0) exit(rc);
}

/* ==================== Specialized Benchmark & Native/VK/Wayland Tests ==================== */

static void btest_build_bench_m1(const ig_bcfg_t *c) {
    const char *ins[2] = { "tests/bench_m1_core.c", "src/core/ig_core_unity.c" };
    if (!be_needs_rebuild("bin/bench_m1_core", ins, 2u, "build/bench_m1_core.d")) return;
    cfg_ensure_release_probes((ig_bcfg_t *)c);
    be_mkdir_p("bin");
    be_vec_t v = {0};
    be_vec_push(&v, c->has_clang ? c->clang : c->cc);
    cfg_push_strict_c11(&v);
    be_vec_push(&v, "-O3");
    if (c->has_clang) {
        be_vec_push(&v, "-flto");
        if (c->has_rel_lld) be_vec_push_words(&v, "-fuse-ld=lld -Wl,--lto-O3");
    }
    be_vec_push_words(&v, "-fno-math-errno -fno-trapping-math -D_POSIX_C_SOURCE=200809L -Iinclude -Iinclude/igni/core -Isrc/core");
    be_vec_push(&v, "-MMD");
    be_vec_push(&v, "-MF");
    be_vec_push(&v, "build/bench_m1_core.d");
    be_vec_push(&v, "tests/bench_m1_core.c");
    be_vec_push(&v, "src/core/ig_core_unity.c");
    be_vec_push(&v, "-o");
    be_vec_push(&v, "bin/bench_m1_core");
    be_vec_push(&v, "-lm");
    be_must_run_vec(&v);
    be_vec_free(&v);
}

static void btest_queue_native(const ig_bcfg_t *c, be_pool_t *pool, const char *out,
                               const char *src, const char *extra_src, const char *extra_flags,
                               bool wl_server, bool asan) {
    char dep[BE_PATH_MAX];
    snprintf(dep, sizeof(dep), "build/%s.d", cfg_basename(out));
    const char *lib1 = asan ? "build/asan/asan_native_unity.o" : "build/libigni_native.a";
    const char *lib2 = asan ? "build/asan/libigni_core.a"      : "build/libigni_core.a";
    const char *ins[4] = { src, extra_src, lib1, lib2 };
    size_t ni = 0u;
    const char *chk[4];
    for (size_t i = 0u; i < 4u; i++) if (ins[i]) chk[ni++] = ins[i];
    if (!be_needs_rebuild(out, chk, ni, dep)) return;

    be_mkdir_p("bin");
    be_vec_t v = {0};
    be_vec_push(&v, asan ? c->clang : c->cc);
    cfg_push_strict_c11(&v);
    if (asan) be_vec_push_words(&v, "-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer");
    else {
        be_vec_push_words(&v, c->opt);
        if (c->dev_ld_flag[0]) be_vec_push(&v, c->dev_ld_flag);
    }
    be_vec_push(&v, "-fPIC");
    cfg_push_native_inc(c, &v, false);
    if (wl_server) { be_vec_push_words(&v, c->wl_server_cflags); be_vec_push(&v, "-pthread"); }
    if (extra_flags) be_vec_push_words(&v, extra_flags);
    be_vec_push(&v, "-MMD");
    be_vec_push(&v, "-MF");
    be_vec_push(&v, dep);
    if (extra_src) be_vec_push(&v, extra_src);
    be_vec_push(&v, src);
    be_vec_push(&v, lib1);
    be_vec_push(&v, lib2);
    if (!asan) be_vec_push(&v, "-Wl,--gc-sections");
    be_vec_push(&v, "-o");
    be_vec_push(&v, out);
    cfg_push_wl_libs(c, &v, false);
    if (wl_server) be_vec_push_words(&v, c->wl_server_libs);
    be_pool_add(pool, &v, NULL);
    be_vec_free(&v);
}

static void btest_queue_asset_test(const ig_bcfg_t *c, be_pool_t *pool, const char *out, ig_tc_t tc) {
    char dep[BE_PATH_MAX];
    snprintf(dep, sizeof(dep), "build/%s.d", cfg_basename(out));
    const char *core_a = (tc == IG_TC_CLANG) ? "build/clang/libigni_core.a" :
                         (tc == IG_TC_ASAN)  ? "build/asan/libigni_core.a"  : "build/libigni_core.a";
    const char *ins[3] = { "tests/test_v5_m3_asset_load.c",
                           (tc == IG_TC_DEV) ? "build/libigni_native.a" : "src/backends/ig_asset_unity.c",
                           core_a };
    if (!be_needs_rebuild(out, ins, 3u, dep)) return;
    be_mkdir_p("bin");
    be_vec_t v = {0};
    be_vec_push(&v, (tc == IG_TC_DEV) ? c->cc : c->clang);
    cfg_push_strict_c11(&v);
    be_vec_push_words(&v, "-Wpedantic -Wstrict-aliasing=2");
    if (tc == IG_TC_ASAN) be_vec_push_words(&v, "-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer");
    else {
        be_vec_push_words(&v, c->opt);
        if (c->dev_ld_flag[0]) be_vec_push(&v, c->dev_ld_flag);
    }
    be_vec_push_words(&v, "-Iinclude -Iinclude/igni/core");
    be_vec_push_words(&v, c->fc_cflags);
    be_vec_push(&v, "-MMD");
    be_vec_push(&v, "-MF");
    be_vec_push(&v, dep);
    be_vec_push(&v, "tests/test_v5_m3_asset_load.c");
    if (tc == IG_TC_DEV) be_vec_push(&v, "build/libigni_native.a");
    else be_vec_push(&v, "src/backends/ig_asset_unity.c");
    be_vec_push(&v, core_a);
    be_vec_push(&v, "-Wl,--gc-sections");
    be_vec_push(&v, "-o");
    be_vec_push(&v, out);
    be_vec_push_words(&v, c->fc_libs);
    be_vec_push(&v, "-lm");
    be_pool_add(pool, &v, NULL);
    be_vec_free(&v);
}

static void btest_build_igni_index_bin(const ig_bcfg_t *c, be_pool_t *pool, const char *out, ig_tc_t tc) {
    char dep[BE_PATH_MAX];
    snprintf(dep, sizeof(dep), "build/%s.d", cfg_basename(out));
    const char *ins[3] = { "tools/igni_tool_util.c", "tools/igni_index.c", "tests/test_igni_index.c" };
    if (!be_needs_rebuild(out, ins, 3u, dep)) return;
    be_mkdir_p("bin");
    be_vec_t v = {0};
    be_vec_push(&v, (tc == IG_TC_GCC) ? c->gcc : (tc == IG_TC_DEV) ? c->cc : c->clang);
    cfg_push_strict_c11(&v);
    if (tc == IG_TC_ASAN) be_vec_push_words(&v, "-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude -Iinclude/igni/core");
    else {
        be_vec_push(&v, "-O2");
        if (tc != IG_TC_GCC && c->dev_ld_flag[0]) be_vec_push(&v, c->dev_ld_flag);
    }
    be_vec_push(&v, "-MMD");
    be_vec_push(&v, "-MF");
    be_vec_push(&v, dep);
    for (size_t i = 0u; i < 3u; i++) be_vec_push(&v, ins[i]);
    be_vec_push(&v, "-o");
    be_vec_push(&v, out);
    be_pool_add(pool, &v, NULL);
    be_vec_free(&v);
}

static void btest_build_misc_bin(const ig_bcfg_t *c, const char *out, const char *src,
                                 const char *extra_src, bool with_core, bool with_png, bool with_pthread) {
    if (with_core) bt_build_core_dev(c);
    char dep[BE_PATH_MAX];
    snprintf(dep, sizeof(dep), "build/%s.d", cfg_basename(out));
    const char *ins[3] = { src, extra_src, with_core ? "build/libigni_core.a" : NULL };
    size_t ni = 0u;
    const char *chk[3];
    for (size_t i = 0u; i < 3u; i++) if (ins[i]) chk[ni++] = ins[i];
    if (!be_needs_rebuild(out, chk, ni, dep)) return;
    be_mkdir_p("bin");
    be_vec_t v = {0};
    be_vec_push(&v, c->cc);
    cfg_push_strict_c11(&v);
    be_vec_push_words(&v, c->opt);
    if (c->dev_ld_flag[0]) be_vec_push(&v, c->dev_ld_flag);
    if (with_pthread) be_vec_push(&v, "-pthread");
    be_vec_push_words(&v, "-Iinclude -Iinclude/igni/core");
    if (with_png) be_vec_push_words(&v, c->png_cflags);
    be_vec_push(&v, "-MMD");
    be_vec_push(&v, "-MF");
    be_vec_push(&v, dep);
    if (extra_src) be_vec_push(&v, extra_src);
    be_vec_push(&v, src);
    if (with_core) { be_vec_push(&v, "build/libigni_core.a"); be_vec_push(&v, "-Wl,--gc-sections"); }
    be_vec_push(&v, "-o");
    be_vec_push(&v, out);
    if (with_png) be_vec_push_words(&v, c->png_libs);
    if (with_core) be_vec_push(&v, "-lm");
    be_must_run_vec(&v);
    be_vec_free(&v);
}

static void btest_build_site_churn_asan(const ig_bcfg_t *c) {
    bt_build_core_asan(c);
    bt_build_site_shaders(c);
    bt_build_site_data(c);
    be_vec_t wfl = {0}, ifl = {0};
    cfg_push_strict_c11(&wfl);
    be_vec_push_words(&wfl, "-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude -Iinclude/igni/core");
    be_vec_extend(&ifl, &wfl);
    be_vec_push(&ifl, "-DIG_IMAGE_URL_ALIAS_ONLY");
    be_pool_t pool = {0};
    bt_queue_compile(&pool, c->clang, &wfl, "src/workbench/ig_workbench_ui.c", "build/asan/ig_workbench_ui.o", NULL, 0u, NULL);
    bt_queue_compile(&pool, c->clang, &ifl, "src/backends/ig_image_load.c", "build/asan/ig_image_load_alias.o", NULL, 0u, NULL);
    be_pool_run(&pool);
    be_vec_free(&wfl);
    be_vec_free(&ifl);

    const char *ins[4] = { "tests/test_site_churn_asan.c", "build/asan/ig_workbench_ui.o", "build/asan/ig_image_load_alias.o", "build/asan/libigni_core.a" };
    if (!be_needs_rebuild("bin/test_site_churn_asan", ins, 4u, "build/test_site_churn_asan.d")) return;
    be_mkdir_p("bin");
    be_vec_t v = {0};
    be_vec_push(&v, c->clang);
    cfg_push_strict_c11(&v);
    be_vec_push_words(&v, "-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -pthread -Iinclude -Iinclude/igni/core -Ibuild -rdynamic");
    be_vec_push(&v, "-MMD");
    be_vec_push(&v, "-MF");
    be_vec_push(&v, "build/test_site_churn_asan.d");
    be_vec_push(&v, "tests/test_site_churn_asan.c");
    be_vec_push(&v, "build/asan/ig_workbench_ui.o");
    be_vec_push(&v, "build/asan/ig_image_load_alias.o");
    be_vec_push(&v, "build/asan/libigni_core.a");
    be_vec_push(&v, "-o");
    be_vec_push(&v, "bin/test_site_churn_asan");
    be_vec_push(&v, "-lm");
    be_vec_push(&v, "-ldl");
    be_must_run_vec(&v);
    be_vec_free(&v);
}

/* ==================== Composite Verification Runners ==================== */

static void btest_run_4way(const ig_bcfg_t *c, const ig_core_suite_t *s) {
    if (s->needs_tools) { bt_build_tools(c); if (!s->no_musl || strcmp(s->target, "test-v5-m4-lint") == 0 || strcmp(s->target, "test-v5-m5-antislop") == 0) bt_build_musl_tools(c); }
    if (!s->standalone) {
        bt_build_core_gcc(c);
        bt_build_core_clang(c);
        if (!s->no_musl) bt_build_core_musl(c);
        bt_build_core_asan(c);
    }
    be_pool_t pool = {0};
    btest_queue_core_suite(c, &pool, s, IG_TC_GCC);
    btest_queue_core_suite(c, &pool, s, IG_TC_CLANG);
    if (!s->no_musl) btest_queue_core_suite(c, &pool, s, IG_TC_MUSL);
    btest_queue_core_suite(c, &pool, s, IG_TC_ASAN);
    be_pool_run(&pool);

    char b[BE_PATH_MAX];
    btest_suite_bin_path(s, IG_TC_GCC,   b, sizeof(b)); btest_run_bin(b, false, false, false, NULL);
    btest_suite_bin_path(s, IG_TC_CLANG, b, sizeof(b)); btest_run_bin(b, false, false, false, NULL);
    if (!s->no_musl) { btest_suite_bin_path(s, IG_TC_MUSL, b, sizeof(b)); btest_run_bin(b, false, false, false, NULL); }
    btest_suite_bin_path(s, IG_TC_ASAN,  b, sizeof(b)); btest_run_bin(b, true, s->stack_uar, false, NULL);
}

static void btest_run_check_fast(const ig_bcfg_t *c) {
    bt_build_native_lib(c);
    bt_build_tools(c);
    bt_build_check_sdk_drift(c);
    bt_build_site_shaders(c);
    bt_build_site_data(c);
    bt_build_wb_ui_obj(c);
    btest_build_bench_m1(c);

    be_pool_t pool = {0};
    bt_link_native_app(c, &pool, "examples/flagship_site/main.c", "bin/igni-site", true);
    for (size_t i = 0u; i < IG_CORE_SUITE_COUNT; i++) {
        if (k_core_suites[i].in_fast) btest_queue_core_suite(c, &pool, &k_core_suites[i], IG_TC_DEV);
    }
    btest_queue_native(c, &pool, "bin/test_os_plumbing_native",  "tests/test_os_plumbing.c",         NULL, "-DIG_TEST_LINUX_OS", false, false);
    btest_queue_native(c, &pool, "bin/test_wayland_session_lock","tests/test_wayland_session_lock.c",NULL, NULL,                 true,  false);
    btest_queue_native(c, &pool, "bin/test_v5_m3_wayland",       "tests/test_v5_m3_wayland.c",       NULL, NULL,                 true,  false);
    btest_queue_native(c, &pool, "bin/test_v5_m2_dual_tex_vk",   "tests/test_v5_m2_dual_tex.c",      NULL, "-DIG_TEST_DUAL_TEX_VK", false, false);
    btest_queue_native(c, &pool, "bin/test_v5_m3_typography_vk", "tests/test_v5_m3_typography.c",    NULL, "-DIG_TEST_TYPO_VK",  false, false);
    btest_queue_native(c, &pool, "bin/test_v5_m3_oled_text",     "tests/test_v5_m3_oled_text.c",     "tools/ig_minipng.c", NULL, false, false);
    btest_queue_asset_test(c, &pool, "bin/test_v5_m3_asset_load", IG_TC_DEV);
    be_pool_run(&pool);

    /* Run all fast suites */
    for (size_t i = 0u; i < IG_CORE_SUITE_COUNT; i++) {
        if (!k_core_suites[i].in_fast) continue;
        char b[BE_PATH_MAX];
        btest_suite_bin_path(&k_core_suites[i], IG_TC_DEV, b, sizeof(b));
        btest_run_bin(b, false, false, false, NULL);
    }
    btest_run_bin("bin/bench_m1_core", false, false, false, "--check-budgets");
    btest_run_bin("bin/test_os_plumbing_native", false, false, false, NULL);
    btest_run_bin("bin/test_wayland_session_lock", false, false, false, NULL);
    btest_run_bin("bin/test_v5_m3_wayland", false, false, false, NULL);
    btest_run_bin("bin/test_v5_m2_dual_tex_vk", false, false, false, NULL);
    btest_run_bin("bin/test_v5_m3_asset_load", false, false, false, NULL);
    btest_run_bin("bin/test_v5_m3_typography_vk", false, false, false, NULL);
    btest_run_bin("bin/test_v5_m3_oled_text", false, false, false, NULL);

    /* Lint core headers/sources + example apps + flagship site */
    be_vec_t lint = {0};
    be_vec_push(&lint, "./bin/igni");
    be_vec_push(&lint, "lint");
    be_vec_push(&lint, "include/igni/igni.h");
    be_vec_push(&lint, "include/igni/short.h");
    be_glob_dir("include/igni/core", ".h", &lint);
    be_glob_dir("src/core", ".c", &lint);
    be_vec_push(&lint, "examples/hello_app/main.c");
    be_vec_push(&lint, "examples/sysmon/main.c");
    be_vec_push(&lint, "examples/notes/main.c");
    be_vec_push(&lint, "examples/flagship_site/main.c");
    be_glob_dir("examples/flagship_site", ".h", &lint);
    be_must_run_vec(&lint);
    be_vec_free(&lint);

    btest_run_bin("bin/check_sdk_drift", false, false, false, NULL);

    /* 40-case viewport/DPI/theme site matrix */
    be_vec_t vf = {0};
    be_vec_push_words(&vf, "./bin/igni verify --bin ./bin/igni-site --view home: --view");
    be_vec_push(&vf, "components:--route #/components");
    be_vec_push(&vf, "--view");
    be_vec_push(&vf, "examples:--route #/examples");
    be_vec_push(&vf, "--view");
    be_vec_push(&vf, "docs:--route #/docs");
    be_vec_push(&vf, "--view");
    be_vec_push(&vf, "studio:--route #/studio");
    be_vec_push_words(&vf, "--viewports 310x620,1280x760 --dpi 1.0,1.25 --fonts 14 --themes dark,light");
    be_must_run_vec(&vf);
    be_vec_free(&vf);
}

static void btest_run_explore_site(const ig_bcfg_t *c) {
    bt_build_tools(c);
    bt_build_examples(c, false);
    be_vec_t v = {0};
    be_vec_push_words(&v, "./bin/igni audit --bin ./bin/igni-site --explore --routes");
    be_vec_push(&v, "/,#/manifesto,#/components,#/components/buttons,#/components/selection,#/components/sliders,#/components/text-inputs,#/components/prose,#/components/textarea,#/components/layout-nav,#/components/data-views,#/components/overlays-nav,#/components/shader-canvas,#/components/shader-playground,#/components/lists-collections,#/components/canvas-2d,#/examples,#/examples/topology,#/examples/music-player,#/docs,#/docs/short-syntax,#/docs/state-management,#/docs/native-ux-craft,#/docs/custom-components,#/benchmarks,#/studio");
    be_vec_push(&v, "--json");
    be_must_run_vec(&v);
    be_vec_free(&v);
}

/* ==================== Single-Source CI Targets (Run Identically Locally & in GitHub Actions) ==================== */

static bool btest_suite_is_headless_ci(const ig_core_suite_t *s) {
    /* Pure-C11 core suites + musl-driven lint suite (no Wayland/Vulkan libs required) */
    if (!s->needs_tools) return true;
    return strcmp(s->target, "test-v5-m4-lint") == 0;
}

static void btest_run_ci_gcc_wasm(const ig_bcfg_t *c) {
    bt_build_core_gcc(c);
    bt_build_musl_tools(c);
    bt_build_core_wasm(c);
    bt_build_wasm_sdk_objs(c);
    bt_build_studio_sdk(c);
    bt_build_check_sdk_drift(c);
    btest_build_bench_m1(c);

    be_pool_t p = {0};
    for (size_t i = 0u; i < IG_CORE_SUITE_COUNT; i++) {
        if (!btest_suite_is_headless_ci(&k_core_suites[i])) continue;
        btest_queue_core_suite(c, &p, &k_core_suites[i], IG_TC_GCC);
    }
    btest_build_igni_index_bin(c, &p, "bin/test_igni_index", IG_TC_GCC);
    be_pool_run(&p);

    for (size_t i = 0u; i < IG_CORE_SUITE_COUNT; i++) {
        if (!btest_suite_is_headless_ci(&k_core_suites[i])) continue;
        char b[BE_PATH_MAX];
        btest_suite_bin_path(&k_core_suites[i], IG_TC_GCC, b, sizeof(b));
        btest_run_bin(b, false, false, false, NULL);
    }
    btest_run_bin("bin/test_igni_index", false, false, false, NULL);
    btest_run_bin("bin/bench_m1_core", false, false, false, "--check-budgets");

    ig_bcfg_t ci_cfg = *c;
    snprintf(ci_cfg.igni_cli_bin, sizeof(ci_cfg.igni_cli_bin), "bin/musl/igni");
    bt_build_wasm_hello(&ci_cfg);
    bt_build_wasm_site(&ci_cfg);
    btest_run_bin("bin/check_sdk_drift", false, false, false, "--check-wasm-chunks");
    be_must_run_sh("./bin/musl/igni doctor --wasm site --skip-native-deps --json >/dev/null");
    be_must_run_sh("./bin/musl/igni shader check examples/flagship_site/shaders/*.frag");
}

static void btest_run_ci_clang_musl_asan(const ig_bcfg_t *c) {
    bt_build_core_clang(c);
    bt_build_core_musl(c);
    bt_build_core_asan(c);
    bt_build_musl_tools(c);
    bt_build_check_sdk_drift(c);
    {
        const char *s[1] = { "tools/gen_api_docs.c" };
        bt_build_simple_tool(c, "bin/gen_api_docs", s, 1u, "-O2", false);
    }

    be_pool_t p = {0};
    for (size_t i = 0u; i < IG_CORE_SUITE_COUNT; i++) {
        if (!btest_suite_is_headless_ci(&k_core_suites[i])) continue;
        btest_queue_core_suite(c, &p, &k_core_suites[i], IG_TC_CLANG);
        if (!k_core_suites[i].no_musl) btest_queue_core_suite(c, &p, &k_core_suites[i], IG_TC_MUSL);
        btest_queue_core_suite(c, &p, &k_core_suites[i], IG_TC_ASAN);
    }
    btest_build_igni_index_bin(c, &p, "bin/test_igni_index_clang", IG_TC_CLANG);
    btest_build_igni_index_bin(c, &p, "bin/test_igni_index_asan",  IG_TC_ASAN);
    be_pool_run(&p);

    for (size_t i = 0u; i < IG_CORE_SUITE_COUNT; i++) {
        if (!btest_suite_is_headless_ci(&k_core_suites[i])) continue;
        char b[BE_PATH_MAX];
        btest_suite_bin_path(&k_core_suites[i], IG_TC_CLANG, b, sizeof(b));
        btest_run_bin(b, false, false, false, NULL);
        if (!k_core_suites[i].no_musl) {
            btest_suite_bin_path(&k_core_suites[i], IG_TC_MUSL, b, sizeof(b));
            btest_run_bin(b, false, false, false, NULL);
        }
        btest_suite_bin_path(&k_core_suites[i], IG_TC_ASAN, b, sizeof(b));
        btest_run_bin(b, true, k_core_suites[i].stack_uar, false, NULL);
    }
    btest_run_bin("bin/test_igni_index_clang", false, false, false, NULL);
    btest_run_bin("bin/test_igni_index_asan",  true,  false, false, NULL);

    be_must_run_sh("./bin/musl/igni lint src/core/*.c include/igni/core/*.h");
    be_must_run_sh("./bin/musl/igni lint --strict-hygiene "
                   "examples/flagship_site/*.h examples/flagship_site/main.c "
                   "examples/flagship_site/chunks/*.c examples/flagship_site/swampbox/swampbox_*.h "
                   "examples/hello_app/main.c examples/sysmon/main.c examples/notes/main.c");
    btest_run_bin("bin/gen_api_docs", false, false, false, "--check");
    btest_run_bin("bin/check_sdk_drift", false, false, false, NULL);
}

static void btest_run_ci_native(const ig_bcfg_t *c) {
    bt_build_native_lib(c);
    bt_build_tools(c);
    bt_build_examples(c, true);
    bt_build_release_lib(c);
    bt_build_pkgconfig(c);

    if (c->is_arm64) {
        bt_build_musl_tools(c);
        be_pool_t p = {0};
        static const char *const k_arm_suites[] = {
            "test-m1", "test-m3-unit", "test-agent", "test-v5-state-store"
        };
        for (size_t k = 0u; k < sizeof(k_arm_suites) / sizeof(k_arm_suites[0]); k++) {
            for (size_t i = 0u; i < IG_CORE_SUITE_COUNT; i++) {
                if (strcmp(k_core_suites[i].target, k_arm_suites[k]) == 0) {
                    btest_queue_core_suite(c, &p, &k_core_suites[i], IG_TC_DEV);
                }
            }
        }
        be_pool_run(&p);
        for (size_t k = 0u; k < sizeof(k_arm_suites) / sizeof(k_arm_suites[0]); k++) {
            for (size_t i = 0u; i < IG_CORE_SUITE_COUNT; i++) {
                if (strcmp(k_core_suites[i].target, k_arm_suites[k]) == 0) {
                    char b[BE_PATH_MAX];
                    btest_suite_bin_path(&k_core_suites[i], IG_TC_DEV, b, sizeof(b));
                    btest_run_bin(b, false, false, false, NULL);
                }
            }
        }
        be_must_run_sh("./bin/musl/igni doc list >/dev/null");
        be_must_run_sh("readelf -lW bin/musl/igni | awk '$1==\"LOAD\"{n++; if($NF!=\"0x10000\"){bad=1; exit 1}} END{if(bad || n==0) exit 1}'");
    }

    /* Smoke-test consumer igni build (dev + --release budget) & staged SDK pkg-config compile */
    be_must_run_sh("./bin/igni build examples/hello_app --out build/ci_hello_igni --force && test -x build/ci_hello_igni");
    be_must_run_sh("./bin/igni build examples/hello_app --release --out build/ci_hello_igni_rel --force && test -x build/ci_hello_igni_rel");
    int64_t csz  = be_file_size("build/ci_hello_igni_rel");
    int64_t ccap = IG_REL_HELLO_CAP(c);
    printf("consumer release hello size: %lld B (budget <= %lld B)\n", (long long)csz, (long long)ccap);
    if (csz <= 0 || csz > ccap) {
        fprintf(stderr, "FAIL: consumer release hello (%lld B) > %lld B\n", (long long)csz, (long long)ccap);
        exit(1);
    }

    ig_bcfg_t ic = *c;
    snprintf(ic.prefix, sizeof(ic.prefix), "%s/build/ci-sdk", getenv("PWD") ? getenv("PWD") : ".");
    ic.destdir[0] = '\0';
    g_done.pkgconfig = false;
    bt_do_install(&ic);
    be_must_run_sh("PKG_CONFIG_PATH=\"$PWD/build/ci-sdk/lib/pkgconfig\" "
                   "cc -std=c11 -Wall -Wextra -Werror examples/hello_app/main.c "
                   "$(PKG_CONFIG_PATH=\"$PWD/build/ci-sdk/lib/pkgconfig\" pkg-config --static --cflags --libs igni) "
                   "-o build/ci_hello_sdk && test -x build/ci_hello_sdk");
}

/* Direct bin/<name> target resolver (keeps .github/workflows/ci.yml 100% compatible) */
static bool btest_try_build_bin_target(const ig_bcfg_t *c, const char *t) {
    if (strncmp(t, "bin/", 4) != 0) return false;
    const char *name = t + 4;

    if (strcmp(name, "igni") == 0)              { bt_build_tools(c); return true; }
    if (strcmp(name, "musl/igni") == 0)         { bt_build_musl_tools(c); return true; }
    if (strcmp(name, "check_sdk_drift") == 0)   { bt_build_check_sdk_drift(c); return true; }
    if (strcmp(name, "gen_api_docs") == 0)      { const char *s[1] = { "tools/gen_api_docs.c" }; bt_build_simple_tool(c, t, s, 1u, "-O2", false); return true; }
    if (strcmp(name, "gen_benchmarks") == 0)    { const char *s[1] = { "tools/gen_benchmarks.c" }; bt_build_simple_tool(c, t, s, 1u, "-O2", true); return true; }
    if (strcmp(name, "bench_tools") == 0)       { const char *s[1] = { "tools/bench_tools.c" }; bt_build_simple_tool(c, t, s, 1u, "-O2", false); return true; }
    if (strcmp(name, "bench_m1_core") == 0)     { btest_build_bench_m1(c); return true; }
    if (strcmp(name, "igni-hello") == 0 || strcmp(name, "igni-sysmon") == 0 ||
        strcmp(name, "igni-notes") == 0 || strcmp(name, "igni-site") == 0 ||
        strcmp(name, "igni-m2-showcase") == 0 || strcmp(name, "igni-m3-showcase") == 0) {
        bt_build_examples(c, false);
        return true;
    }

    /* test_igni_index{,_clang,_asan} */
    if (strcmp(name, "test_igni_index") == 0 || strcmp(name, "test_igni_index_clang") == 0 || strcmp(name, "test_igni_index_asan") == 0) {
        ig_tc_t tc = strstr(name, "_asan") ? IG_TC_ASAN : strstr(name, "_clang") ? IG_TC_CLANG : IG_TC_DEV;
        be_pool_t p = {0};
        btest_build_igni_index_bin(c, &p, t, tc);
        be_pool_run(&p);
        return true;
    }

    /* Core suites: bin/<base>{,_clang,_musl,_asan} */
    for (size_t i = 0u; i < IG_CORE_SUITE_COUNT; i++) {
        char b0[BE_PATH_MAX], bc[BE_PATH_MAX], bm[BE_PATH_MAX], ba[BE_PATH_MAX];
        btest_suite_bin_path(&k_core_suites[i], IG_TC_DEV,   b0, sizeof(b0));
        btest_suite_bin_path(&k_core_suites[i], IG_TC_CLANG, bc, sizeof(bc));
        btest_suite_bin_path(&k_core_suites[i], IG_TC_MUSL,  bm, sizeof(bm));
        btest_suite_bin_path(&k_core_suites[i], IG_TC_ASAN,  ba, sizeof(ba));
        ig_tc_t tc = IG_TC_DEV;
        bool hit = false;
        if (strcmp(t, b0) == 0)      { tc = IG_TC_DEV;   hit = true; }
        else if (strcmp(t, bc) == 0) { tc = IG_TC_CLANG; hit = true; }
        else if (strcmp(t, bm) == 0) { tc = IG_TC_MUSL;  hit = true; }
        else if (strcmp(t, ba) == 0) { tc = IG_TC_ASAN;  hit = true; }
        if (hit) {
            if (!k_core_suites[i].standalone) {
                if (tc == IG_TC_DEV)        bt_build_core_dev(c);
                else if (tc == IG_TC_CLANG) bt_build_core_clang(c);
                else if (tc == IG_TC_MUSL)  bt_build_core_musl(c);
                else if (tc == IG_TC_ASAN)  bt_build_core_asan(c);
            }
            be_pool_t p = {0};
            btest_queue_core_suite(c, &p, &k_core_suites[i], tc);
            be_pool_run(&p);
            return true;
        }
    }

    /* Native/VK/Misc test binaries */
    if (strcmp(name, "test_m10_tools") == 0) { btest_build_misc_bin(c, t, "tests/test_m10_tools.c", "tools/ig_minipng.c", true, false, true); return true; }
    if (strcmp(name, "test_v5_m4_blueprints") == 0) { btest_build_misc_bin(c, t, "tests/test_v5_m4_blueprints.c", NULL, false, false, false); return true; }
    if (strcmp(name, "test_build_and_transforms") == 0) { bt_build_native_lib(c); be_pool_t p = {0}; btest_queue_native(c, &p, t, "tests/test_build_and_transforms.c", NULL, NULL, false, false); be_pool_run(&p); return true; }
    if (strcmp(name, "test_igni_check") == 0) { btest_build_misc_bin(c, t, "tests/test_igni_check.c", "tools/ig_minipng.c", false, false, false); return true; }
    if (strcmp(name, "test_v5_m4_check") == 0) { btest_build_misc_bin(c, t, "tests/test_v5_m4_check.c", "tools/ig_minipng.c", false, false, false); return true; }
    if (strcmp(name, "test_v5_m4_wb") == 0) { btest_build_misc_bin(c, t, "tests/test_v5_m4_wb.c", NULL, false, false, false); return true; }
    if (strcmp(name, "test_m4_site") == 0) { btest_build_misc_bin(c, t, "tests/test_m4_site.c", NULL, true, true, false); return true; }
    if (strcmp(name, "test_site_churn_asan") == 0) { btest_build_site_churn_asan(c); return true; }
    if (strcmp(name, "test_m3_journeys") == 0) { btest_build_misc_bin(c, t, "tests/test_m3_journeys.c", NULL, false, true, false); return true; }
    return false;
}

#endif /* IG_BUILD_TESTS_H */
