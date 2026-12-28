/*
 * build.c — Igni Clean-Slate Pure-C11 Parallel Build System
 *
 * Zero external build tools (no CMake, Meson, Ninja, Python). Self-bootstraps
 * via ~35-line Makefile shim or directly:
 *     cc -O0 build.c -o build/igni-build && ./build/igni-build [targets...]
 *
 * Defaults to Clang + LLD at -O0 -g with 8 parallel core unity shards (~1s cold
 * dev build, ~0.3s incremental) while keeping GCC, static musl, ASan+UBSan+LSan,
 * FatLTO release, and freestanding wasm32 100% first-class.
 */
#include "tools/build_tests.h"

static void run_target(const ig_bcfg_t *c, const char *t);

static void run_check_m1(const ig_bcfg_t *c) {
    btest_run_4way(c, &k_core_suites[0]); /* test_m1_core */
    btest_build_bench_m1(c);
    be_pool_t p = {0};
    btest_queue_core_suite(c, &p, &k_core_suites[1], IG_TC_DEV);
    btest_queue_core_suite(c, &p, &k_core_suites[1], IG_TC_ASAN);
    be_pool_run(&p);
    btest_run_bin("bin/test_wasm_alloc", false, false, false, NULL);
    btest_run_bin("bin/test_wasm_alloc_asan", true, false, false, NULL);
    btest_run_bin("bin/bench_m1_core", false, false, false, "--check-budgets");
    bt_build_core_wasm(c);
}

static void run_wayland_pair(const ig_bcfg_t *c, const char *bin, const char *asan_bin,
                             const char *src, const char *extra_src, const char *extra_fl,
                             bool wl_server, bool asan_noleak, bool run_no_vk) {
    bt_build_native_lib(c);
    bt_build_core_asan(c);
    bt_build_asan_native(c);
    be_pool_t p = {0};
    btest_queue_native(c, &p, bin, src, extra_src, extra_fl, wl_server, false);
    if (asan_bin) btest_queue_native(c, &p, asan_bin, src, extra_src, extra_fl, wl_server, true);
    be_pool_run(&p);
    btest_run_bin(bin, false, false, false, NULL);
    if (asan_bin) {
        if (run_no_vk) btest_run_bin(asan_bin, true, false, false, "--no-vulkan");
        btest_run_bin(asan_bin, true, false, asan_noleak, NULL);
    }
}

static void run_target(const ig_bcfg_t *c, const char *t) {
    if (btest_try_build_bin_target(c, t)) return;

    if (strcmp(t, "dev") == 0) {
        bt_build_native_lib(c);
        bt_build_tools(c);
        bt_build_pkgconfig(c);
        be_pool_t p = {0};
        bt_link_native_app(c, &p, "examples/hello_app/main.c", "bin/igni-hello", false);
        be_pool_run(&p);
        return;
    }
    if (strcmp(t, "all") == 0) {
        bt_build_native_lib(c);
        bt_build_tools(c);
        bt_build_examples(c, true);
        bt_build_release_lib(c);
        bt_build_pkgconfig(c);
        return;
    }
    if (strcmp(t, "core") == 0)         { bt_build_core_dev(c); return; }
    if (strcmp(t, "core-musl") == 0)    { bt_build_core_musl(c); return; }
    if (strcmp(t, "core-wasm") == 0 || strcmp(t, "wasm-core") == 0) { bt_build_core_wasm(c); return; }
    if (strcmp(t, "shaders") == 0)      { bt_build_shaders(c); return; }
    if (strcmp(t, "site-data") == 0)    { bt_build_site_data(c); return; }
    if (strcmp(t, "studio-sdk") == 0)   { bt_build_studio_sdk(c); return; }
    if (strcmp(t, "pkgconfig") == 0)    { bt_build_pkgconfig(c); return; }
    if (strcmp(t, "tools") == 0)        { bt_build_tools(c); return; }
    if (strcmp(t, "workbench-asan") == 0) { bt_build_workbench_asan(c); return; }
    if (strcmp(t, "musl-tools") == 0 || strcmp(t, "tools-musl") == 0) { bt_build_musl_tools(c); return; }
    if (strcmp(t, "wasm-sdk-objs") == 0){ bt_build_wasm_sdk_objs(c); return; }
    if (strcmp(t, "workbench-wasm-obj") == 0) { bt_build_workbench_wasm_objs(c); return; }
    if (strcmp(t, "examples") == 0)     { bt_build_examples(c, true); return; }
    if (strcmp(t, "flagship-mod") == 0) { bt_build_examples(c, true); return; }
    if (strcmp(t, "release") == 0)      { bt_build_release_bins(c); return; }
    if (strcmp(t, "install") == 0)      { bt_do_install(c); return; }

    if (strcmp(t, "wasm-hello") == 0) { fprintf(stderr, "ERROR: Use `./bin/igni build examples/hello_app --wasm --release --out site/igni_hello.wasm`\n"); exit(2); }
    if (strcmp(t, "wasm-site") == 0)  { fprintf(stderr, "ERROR: Use `./bin/igni build examples/flagship_site --wasm --release --out site/igni_site.wasm`\n"); exit(2); }
    if (strcmp(t, "_wasm-hello-internal") == 0) { bt_build_wasm_hello(c); return; }
    if (strcmp(t, "_wasm-site-internal") == 0)  { bt_build_wasm_site(c); return; }
    if (strcmp(t, "wasm-m2") == 0) { bt_build_wasm_showcase(c, "examples/m2_showcase.c", "build/wasm/wasm_m2_showcase.o", "site/igni_m2.wasm"); return; }
    if (strcmp(t, "wasm-m3") == 0) { bt_build_wasm_showcase(c, "examples/m3_showcase.c", "build/wasm/wasm_m3_showcase.o", "site/igni_m3.wasm"); return; }
    if (strcmp(t, "wasm") == 0) {
        bt_build_core_wasm(c);
        bt_build_wasm_hello(c);
        bt_build_wasm_showcase(c, "examples/m2_showcase.c", "build/wasm/wasm_m2_showcase.o", "site/igni_m2.wasm");
        bt_build_wasm_showcase(c, "examples/m3_showcase.c", "build/wasm/wasm_m3_showcase.o", "site/igni_m3.wasm");
        bt_build_wasm_site(c);
        return;
    }

    if (strcmp(t, "bench-m1") == 0)  { btest_build_bench_m1(c); btest_run_bin("bin/bench_m1_core", false, false, false, "--check-budgets"); return; }
    if (strcmp(t, "check-m1") == 0)  { run_check_m1(c); return; }
    if (strcmp(t, "check-drift") == 0) { bt_build_check_sdk_drift(c); btest_run_bin("bin/check_sdk_drift", false, false, false, NULL); return; }
    if (strcmp(t, "check-fast") == 0)  { btest_run_check_fast(c); return; }
    if (strcmp(t, "ci-gcc-wasm") == 0)        { btest_run_ci_gcc_wasm(c); return; }
    if (strcmp(t, "ci-clang-musl-asan") == 0) { btest_run_ci_clang_musl_asan(c); return; }
    if (strcmp(t, "ci-native") == 0)          { btest_run_ci_native(c); return; }
    if (strcmp(t, "bench-tools") == 0) {
        bt_build_tools(c);
        bt_build_examples(c, false);
        const char *s[1] = { "tools/bench_tools.c" };
        bt_build_simple_tool(c, "bin/bench_tools", s, 1u, "-O2", false);
        btest_run_bin("bin/bench_tools", false, false, false, NULL);
        return;
    }
    if (strcmp(t, "update-api-docs") == 0) {
        const char *s[1] = { "tools/gen_api_docs.c" };
        bt_build_simple_tool(c, "bin/gen_api_docs", s, 1u, "-O2", false);
        btest_run_bin("bin/gen_api_docs", false, false, false, NULL);
        return;
    }
    if (strcmp(t, "update-benchmarks") == 0) {
        const char *s[1] = { "tools/gen_benchmarks.c" };
        bt_build_simple_tool(c, "bin/gen_benchmarks", s, 1u, "-O2", true);
        btest_build_bench_m1(c);
        bt_build_tools(c);
        bt_build_musl_tools(c);
        bt_build_release_lib(c);
        bt_build_core_wasm(c);
        bt_build_wasm_hello(c);
        bt_build_wasm_site(c);
        bt_build_release_bins(c);
        bt_build_examples(c, false);
        btest_run_bin("bin/gen_benchmarks", false, false, false, "--local");
        return;
    }
    if (strcmp(t, "update-benchmarks-ci") == 0) {
        const char *s[1] = { "tools/gen_benchmarks.c" };
        bt_build_simple_tool(c, "bin/gen_benchmarks", s, 1u, "-O2", true);
        btest_build_bench_m1(c);
        bt_build_musl_tools(c);
        ig_bcfg_t ci_cfg = *c;
        snprintf(ci_cfg.igni_cli_bin, sizeof(ci_cfg.igni_cli_bin), "bin/musl/igni");
        bt_build_core_wasm(&ci_cfg);
        bt_build_wasm_hello(&ci_cfg);
        bt_build_wasm_site(&ci_cfg);
        btest_run_bin("bin/gen_benchmarks", false, false, false, "--ci");
        return;
    }

    if (strcmp(t, "check-explore-hello") == 0)  { bt_build_tools(c); bt_build_examples(c, false); be_must_run_sh("./bin/igni audit --bin ./bin/igni-hello --explore --json"); return; }
    if (strcmp(t, "check-explore-notes") == 0)  { bt_build_tools(c); bt_build_examples(c, false); be_must_run_sh("./bin/igni audit --bin ./bin/igni-notes --explore --json"); return; }
    if (strcmp(t, "check-explore-sysmon") == 0) { bt_build_tools(c); bt_build_examples(c, false); be_must_run_sh("./bin/igni audit --bin ./bin/igni-sysmon --paused --explore --json"); return; }
    if (strcmp(t, "check-explore-site") == 0)   { btest_run_explore_site(c); return; }
    if (strcmp(t, "check-explore") == 0) {
        run_target(c, "check-explore-hello");
        run_target(c, "check-explore-notes");
        run_target(c, "check-explore-sysmon");
        run_target(c, "check-explore-site");
        return;
    }

    /* Native/Wayland/Vulkan composite suites */
    if (strcmp(t, "test-m2") == 0) {
        bt_build_native_lib(c); bt_build_site_shaders(c);
        be_pool_t p = {0};
        btest_queue_native(c, &p, "bin/test_m2_render", "tests/test_m2_render.c", NULL, NULL, false, false);
        be_pool_run(&p);
        btest_run_bin("bin/test_m2_render", false, false, false, NULL);
        return;
    }
    if (strcmp(t, "test-wayland-layer") == 0)        { run_wayland_pair(c, "bin/test_wayland_layer",        NULL, "tests/test_wayland_layer.c",        NULL, NULL, true, false, false); return; }
    if (strcmp(t, "test-wayland-session-lock") == 0) { run_wayland_pair(c, "bin/test_wayland_session_lock", NULL, "tests/test_wayland_session_lock.c", NULL, NULL, true, false, false); return; }
    if (strcmp(t, "test-v5-m3-wayland") == 0)        { run_wayland_pair(c, "bin/test_v5_m3_wayland",  "bin/test_v5_m3_wayland_asan",  "tests/test_v5_m3_wayland.c",   NULL, NULL, true, false, false); return; }
    if (strcmp(t, "test-v5-m3-emoji-ime") == 0)      { run_wayland_pair(c, "bin/test_v5_m3_emoji_ime","bin/test_v5_m3_emoji_ime_asan","tests/test_v5_m3_emoji_ime.c", NULL, NULL, true, false, false); return; }
    if (strcmp(t, "test-v5-m3-oled-text") == 0)      { run_wayland_pair(c, "bin/test_v5_m3_oled_text","bin/test_v5_m3_oled_text_asan","tests/test_v5_m3_oled_text.c","tools/ig_minipng.c", NULL, false, true, false); return; }
    if (strcmp(t, "test-os-plumbing") == 0) {
        btest_run_4way(c, &k_core_suites[4]);
        run_wayland_pair(c, "bin/test_os_plumbing_native", "bin/test_os_plumbing_native_asan", "tests/test_os_plumbing.c", NULL, "-DIG_TEST_LINUX_OS", false, true, true);
        return;
    }
    if (strcmp(t, "test-images") == 0) {
        btest_run_4way(c, &k_core_suites[5]);
        bt_build_native_lib(c);
        be_pool_t p = {0};
        btest_queue_native(c, &p, "bin/test_images_vk", "tests/test_images.c", NULL, "-DIG_TEST_IMAGES_VK", false, false);
        be_pool_run(&p);
        btest_run_bin("bin/test_images_vk", false, false, false, NULL);
        return;
    }
    if (strcmp(t, "test-v5-m2-dual-tex") == 0) {
        bt_build_tools(c);
        btest_run_4way(c, &k_core_suites[13]);
        bt_build_native_lib(c);
        be_pool_t p = {0};
        btest_queue_native(c, &p, "bin/test_v5_m2_dual_tex_vk", "tests/test_v5_m2_dual_tex.c", NULL, "-DIG_TEST_DUAL_TEX_VK", false, false);
        be_pool_run(&p);
        btest_run_bin("bin/test_v5_m2_dual_tex_vk", false, false, false, NULL);
        return;
    }
    if (strcmp(t, "test-v5-m3-typography") == 0) {
        btest_run_4way(c, &k_core_suites[19]);
        bt_build_native_lib(c);
        be_pool_t p = {0};
        btest_queue_native(c, &p, "bin/test_v5_m3_typography_vk", "tests/test_v5_m3_typography.c", NULL, "-DIG_TEST_TYPO_VK", false, false);
        be_pool_run(&p);
        btest_run_bin("bin/test_v5_m3_typography_vk", false, false, false, NULL);
        return;
    }
    if (strcmp(t, "test-v5-m3-asset") == 0) {
        bt_build_native_lib(c); bt_build_core_clang(c); bt_build_core_asan(c);
        be_pool_t p = {0};
        btest_queue_asset_test(c, &p, "bin/test_v5_m3_asset_load",       IG_TC_DEV);
        btest_queue_asset_test(c, &p, "bin/test_v5_m3_asset_load_clang", IG_TC_CLANG);
        btest_queue_asset_test(c, &p, "bin/test_v5_m3_asset_load_asan",  IG_TC_ASAN);
        be_pool_run(&p);
        btest_run_bin("bin/test_v5_m3_asset_load",       false, false, false, NULL);
        btest_run_bin("bin/test_v5_m3_asset_load_clang", false, false, false, NULL);
        btest_run_bin("bin/test_v5_m3_asset_load_asan",  true,  true,  false, NULL);
        return;
    }
    if (strcmp(t, "test-m3-journeys") == 0) { bt_build_tools(c); bt_build_examples(c, true); btest_try_build_bin_target(c, "bin/test_m3_journeys"); btest_run_bin("bin/test_m3_journeys", false, false, false, NULL); return; }
    if (strcmp(t, "test-m3") == 0)          { run_target(c, "test-m3-unit"); run_target(c, "test-m3-journeys"); return; }
    if (strcmp(t, "test-m4") == 0)          { bt_build_tools(c); bt_build_examples(c, true); btest_build_site_churn_asan(c); btest_try_build_bin_target(c, "bin/test_m4_site"); btest_run_bin("bin/test_site_churn_asan", true, false, false, NULL); btest_run_bin("bin/test_m4_site", false, false, false, NULL); return; }
    if (strcmp(t, "test-m10") == 0)         { bt_build_tools(c); bt_build_check_sdk_drift(c); bt_build_examples(c, true); bt_build_pkgconfig(c); btest_try_build_bin_target(c, "bin/gen_benchmarks"); btest_try_build_bin_target(c, "bin/test_m10_tools"); btest_run_bin("bin/test_m10_tools", false, false, false, NULL); return; }
    if (strcmp(t, "test-v5-m4-blueprints") == 0) { bt_build_tools(c); bt_build_musl_tools(c); bt_build_native_lib(c); bt_build_wasm_sdk_objs(c); btest_try_build_bin_target(c, "bin/test_v5_m4_blueprints"); btest_run_bin("bin/test_v5_m4_blueprints", false, false, false, NULL); return; }
    if (strcmp(t, "test-build-transforms") == 0) { bt_build_tools(c); bt_build_musl_tools(c); bt_build_native_lib(c); bt_build_release_lib(c); bt_build_examples(c, true); bt_build_wasm_sdk_objs(c); btest_try_build_bin_target(c, "bin/test_build_and_transforms"); btest_run_bin("bin/test_build_and_transforms", false, false, false, NULL); return; }
    if (strcmp(t, "test-igni-check") == 0)  { bt_build_tools(c); bt_build_examples(c, false); btest_try_build_bin_target(c, "bin/test_igni_check"); btest_run_bin("bin/test_igni_check", false, false, false, NULL); return; }
    if (strcmp(t, "test-v5-m4-check") == 0) { bt_build_tools(c); bt_build_musl_tools(c); bt_build_examples(c, false); btest_try_build_bin_target(c, "bin/test_v5_m4_check"); btest_run_bin("bin/test_v5_m4_check", false, false, false, NULL); return; }
    if (strcmp(t, "test-v5-m4-wb") == 0)    { bt_build_tools(c); bt_build_check_sdk_drift(c); bt_build_native_lib(c); btest_try_build_bin_target(c, "bin/test_v5_m4_wb"); btest_run_bin("bin/test_v5_m4_wb", false, false, false, NULL); return; }
    if (strcmp(t, "test-igni-index") == 0) {
        bt_build_tools(c); bt_build_musl_tools(c);
        be_pool_t p = {0};
        btest_build_igni_index_bin(c, &p, "bin/test_igni_index",       IG_TC_GCC);
        btest_build_igni_index_bin(c, &p, "bin/test_igni_index_clang", IG_TC_CLANG);
        btest_build_igni_index_bin(c, &p, "bin/test_igni_index_asan",  IG_TC_ASAN);
        be_pool_run(&p);
        btest_run_bin("bin/test_igni_index",       false, false, false, NULL);
        btest_run_bin("bin/test_igni_index_clang", false, false, false, NULL);
        btest_run_bin("bin/test_igni_index_asan",  true,  false, false, NULL);
        return;
    }

    /* Data-driven 4-way core test suites */
    for (size_t i = 0u; i < IG_CORE_SUITE_COUNT; i++) {
        if (strcmp(t, k_core_suites[i].target) == 0) {
            if (strcmp(t, "test-workbench-shared") == 0) bt_build_workbench_wasm_objs(c);
            btest_run_4way(c, &k_core_suites[i]);
            return;
        }
    }

    if (strcmp(t, "check") == 0) {
        static const char *const k_all_checks[] = {
            "check-m1", "test-m2", "test-v5-m3-wayland", "test-v5-m3-emoji-ime",
            "test-m3", "test-find", "test-os-plumbing", "test-images",
            "test-browser-polish", "test-datagrid-async", "test-widgets-v4",
            "test-agent", "test-v5-m1a", "test-v5-m1b", "test-v5-m2-slider",
            "test-v5-m2-dual-tex", "test-v5-m2-canvas", "test-v5-m2-listitem",
            "test-v5-m2-icons", "test-v5-m2-dnd", "test-v5-m3-asset",
            "test-v5-m3-arctext", "test-v5-m3-typography", "test-v5-m3-oled-text",
            "test-v5-m3-input", "test-v5-m4-lint", "test-v5-m4-wb", "test-v5-m4-check",
            "test-v5-m4-blueprints", "test-v5-m5-smooth-menus", "test-v5-m5-channel",
            "test-v5-m5-async-ui", "test-v5-state-store", "test-v5-m5-antislop",
            "test-input-overflow",
            "test-workbench-shared", "test-m4", "test-m10", "test-igni-index",
            "check-drift", "check-explore", "wasm"
        };
        for (size_t i = 0u; i < sizeof(k_all_checks) / sizeof(k_all_checks[0]); i++) {
            run_target(c, k_all_checks[i]);
        }
        return;
    }

    if (strcmp(t, "clean-core") == 0) {
        be_rm_rf("build/gcc"); be_rm_rf("build/clang"); be_rm_rf("build/musl"); be_rm_rf("build/asan");
        unlink("build/libigni_core.a");
        return;
    }
    if (strcmp(t, "clean") == 0) {
        be_rm_rf("build");
        be_rm_rf("bin");
        return;
    }
    if (strcmp(t, "help") == 0 || strcmp(t, "--help") == 0 || strcmp(t, "-h") == 0) {
        puts("Igni Pure-C11 Build Driver (./build/igni-build | make <target>)\n"
             "  dev          Fast dev loop: core + native + bin/igni + igni-hello + pkgconfig (~1s)\n"
             "  all          Full SDK: core + native + tools + examples + FatLTO libigni_release.a + pkgconfig\n"
             "  tools        Unified bin/igni CLI + bin/gen_api_docs\n"
             "  musl-tools   Static 0-dep bin/musl/igni (<= 619,520 B)\n"
             "  wasm         Core WASM + hello + m2/m3 + Flagship Site + 11 lazy chunks + studio-sdk\n"
             "  release      Stripped -Oz -flto native binaries (bin/release/igni-{hello,notes,sysmon,site})\n"
             "  install      Stage full SDK (PREFIX=/usr/local DESTDIR=...)\n"
             "  check-fast         All dev core/native/v0.5 suites + bench-m1 + lint + check-drift + 40-case site matrix\n"
             "  ci-gcc-wasm        Single-source CI gate: all GCC core suites, budgets & freestanding WASM\n"
             "  ci-clang-musl-asan Single-source CI gate: Clang + static musl + ASan/UBSan/LSan + strict lint + drift\n"
             "  ci-native          Single-source CI gate: Native Linux SDK, consumer --release cap & pkg-config smoke\n"
             "  check              Full 5-toolchain CI gate (gcc, clang, musl, ASan, wasm32) + explore\n"
             "  bench-tools  10 pure-C11 CLI latency budgets\n"
             "  clean        Remove build/ and bin/\n"
             "Options: -v (verbose), -jN (workers), KEY=VALUE (CC, OPT, PREFIX, DESTDIR, WASM_LD)");
        return;
    }

    fprintf(stderr, "build: unknown target '%s' (run './build/igni-build help')\n", t);
    exit(2);
}

int main(int argc, char **argv) {
    double t0 = be_now_sec();
    be_vec_t targets = {0};

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "-v") == 0 || strcmp(a, "--verbose") == 0) { g_verbose = true; continue; }
        if (strncmp(a, "-j", 2) == 0) {
            const char *num = a[2] ? a + 2 : (i + 1 < argc ? argv[++i] : "0");
            g_jobs = atoi(num);
            continue;
        }
        const char *eq = strchr(a, '=');
        if (eq && eq > a) {
            char key[128];
            size_t kn = (size_t)(eq - a);
            if (kn >= sizeof(key)) kn = sizeof(key) - 1u;
            memcpy(key, a, kn);
            key[kn] = '\0';
            setenv(key, eq + 1, 1);
            continue;
        }
        be_vec_push(&targets, a);
    }

    if (targets.count == 0u) be_vec_push(&targets, "all");

    ig_bcfg_t cfg;
    cfg_init(&cfg);

    for (size_t i = 0u; i < targets.count; i++) {
        run_target(&cfg, targets.items[i]);
    }

    double dt = be_now_sec() - t0;
    if (g_verbose) printf("build: done in %.2fs (cc=%s opt=\"%s\")\n", dt, cfg.cc, cfg.opt);
    be_vec_free(&targets);
    return 0;
}
