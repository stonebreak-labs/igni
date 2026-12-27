/*
 * tests/test_build_and_transforms.c — Phase 2B Comprehensive Verification Suite
 *
 * Covers:
 *   1. Pure-C11 shader enumeration & metadata API (ig_shader_count / ig_shader_get_info / status / frame_time_us)
 *   2. Unified CLI `igni build` (default, incremental skip, --release, --mod, --wasm, auto .frag shaders)
 *      & `igni run` (native headless execution + static bin/musl/igni parity)
 *   3. Workbench Module Mode Shaders tab + `igni ctl shaders` / `shader-isolate` / `shader-param` / `shader-drs`
 *   4. Native Headless Vulkan 2D affine transform parity (translate + rotate + scale) through BOTH
 *      `IG_CMD_SHADER` (exact v_uv & v_local_px in shader-local coords) AND `IG_CMD_CLIP_PUSH`
 *      (exact translated/scaled AND 45-deg rotated oriented clipping on SDF rects & custom shaders).
 */
#define _POSIX_C_SOURCE 200809L

#include <igni/igni.h>
#include <igni/core/ig_shader_transpile.h>
#include <igni/backends/vulkan/ig_vk.h>
#include <igni/backends/vulkan/ig_text_atlas.h>

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { \
        g_fail++; \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
    } \
} while (0)

/* ==================== Direct fork/exec Helper (Zero /bin/sh) ==================== */

static int run_cmd_capture(char *const argv[], char *out, size_t out_cap) {
    if (out && out_cap > 0u) out[0] = '\0';
    int pfd[2] = { -1, -1 };
    if (pipe(pfd) != 0) return -1;
    pid_t pid = fork();
    if (pid < 0) { close(pfd[0]); close(pfd[1]); return -1; }
    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        dup2(pfd[1], STDERR_FILENO);
        close(pfd[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(pfd[1]);
    size_t len = 0u;
    char buf[512];
    ssize_t rd;
    while ((rd = read(pfd[0], buf, sizeof(buf))) > 0) {
        if (out && len + 1u < out_cap) {
            size_t take = (size_t)rd;
            if (len + take >= out_cap) take = out_cap - 1u - len;
            memcpy(out + len, buf, take);
            len += take;
            out[len] = '\0';
        }
    }
    close(pfd[0]);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128;
}

static bool file_exists(const char *p) {
    struct stat st;
    return stat(p, &st) == 0 && S_ISREG(st.st_mode);
}

static long long file_size(const char *p) {
    struct stat st;
    return (stat(p, &st) == 0) ? (long long)st.st_size : -1LL;
}

static void rm_rf_tmp(const char *dir) {
    char *av[4] = { (char *)"rm", (char *)"-rf", (char *)dir, NULL };
    (void)run_cmd_capture(av, NULL, 0u);
}

/* ==================== 1. Pure-C11 Shader Enumeration API ==================== */

static void test_shader_enum_api(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    CHECK(ctx != NULL, "ctx create");
    CHECK(ig_shader_count(ctx) == 0u, "initial shader count == 0");

    ig_win_t win = ig_win_create(ctx, "sh-enum", 400.0f, 300.0f, 1.0f);
    static const uint32_t k_dummy_spv[4] = { 0x07230203u, 0x00010000u, 0u, 0u };
    ig_shader_t s0 = ig_shader_register(ctx, &(ig_shader_desc_t){
        .name = "test.alpha",
        .spirv_words = k_dummy_spv, .spirv_word_count = 4u,
        .wgsl_src = "// wgsl", .glsl_es300_src = "// gl2", .glsl450_src = "#version 450\n",
    });
    ig_shader_t s1 = ig_shader_register(ctx, &(ig_shader_desc_t){
        .name = "test.beta",
        .spirv_words = k_dummy_spv, .spirv_word_count = 4u,
    });
    CHECK(!ig_shader_is_null(s0) && !ig_shader_is_null(s1), "registered 2 shaders");
    CHECK(ig_shader_count(ctx) == 2u, "shader_count == 2");

    ig_shader_set_source_path(ctx, s0, "shaders/alpha.frag");
    ig_shader_set_frame_time_us(ctx, s0, 420u);
    ig_shader_set_status(ctx, s1, false, "SH004 syntax error");

    const float p0[4] = { 0.25f, 0.50f, 0.75f, 1.0f };
    ig_node_t canvas = ig_build_shader_canvas(ctx, ig_win_root(ctx, win), &(ig_shader_canvas_spec_t){
        .shader = s0, .initial_params = p0, .initial_param_count = 4u,
        .w = ig_px(100.0f), .h = ig_px(100.0f),
    });
    CHECK(!ig_node_is_null(canvas), "shader canvas created");

    ig_shader_info_t i0, i1, i2;
    CHECK(ig_shader_get_info(ctx, 0u, &i0), "get_info(0) succeeds");
    CHECK(ig_shader_get_info(ctx, 1u, &i1), "get_info(1) succeeds");
    CHECK(!ig_shader_get_info(ctx, 2u, &i2), "get_info(2) returns false");

    CHECK(strcmp(i0.name, "test.alpha") == 0, "i0 name");
    CHECK(strcmp(i0.source_path, "shaders/alpha.frag") == 0, "i0 source_path");
    CHECK(i0.has_spirv && i0.has_wgsl && i0.has_webgl2, "i0 payload flags");
    CHECK(i0.compile_ok && i0.last_error[0] == '\0', "i0 compile_ok");
    CHECK(i0.node_count == 1u && ig_node_eq(i0.primary_node, canvas), "i0 bound node");
    CHECK(i0.param_count == 4u && fabsf(i0.params[2] - 0.75f) < 1e-4f, "i0 params match");
    CHECK(i0.frame_time_us == 420u, "i0 frame_time_us == 420");

    CHECK(strcmp(i1.name, "test.beta") == 0, "i1 name");
    CHECK(!i1.compile_ok && strstr(i1.last_error, "SH004") != NULL, "i1 error status");
    CHECK(i1.node_count == 0u, "i1 unbound node_count == 0");

    ig_shader_unregister(ctx, s0);
    CHECK(ig_shader_count(ctx) == 1u, "after unregister shader_count == 1");
    CHECK(ig_shader_get_info(ctx, 0u, &i0) && strcmp(i0.name, "test.beta") == 0,
          "alive_idx 0 shifts to test.beta");

    ig_ctx_destroy(ctx);
}

/* ==================== 2. Unified CLI `igni build` & `igni run` ==================== */

static void test_cli_build_and_run(void) {
    char tmpdir[] = "/tmp/igni-p2b-XXXXXX";
    CHECK(mkdtemp(tmpdir) != NULL, "mkdtemp for igni build test");
    if (!tmpdir[0]) return;

    char app_dir[256];
    snprintf(app_dir, sizeof(app_dir), "%s/myapp", tmpdir);

    char out[8192];
    /* 1. Scaffold via `igni init` */
    {
        char *av[] = { (char *)"./bin/igni", (char *)"init", (char *)"hello", app_dir, NULL };
        int rc = run_cmd_capture(av, out, sizeof(out));
        CHECK(rc == 0, "igni init hello exits 0");
    }

    /* 2. Add a custom shader in shaders/ to verify auto-compile by `igni build` */
    char sh_dir[300], sh_file[340], sh_hdr[340];
    snprintf(sh_dir, sizeof(sh_dir), "%s/shaders", app_dir);
    mkdir(sh_dir, 0755);
    snprintf(sh_file, sizeof(sh_file), "%s/pulse_fx.frag", sh_dir);
    snprintf(sh_hdr, sizeof(sh_hdr), "%s/build/shaders/pulse_fx.h", app_dir);
    {
        char *av[] = { (char *)"./bin/igni", (char *)"shader", (char *)"init", sh_file, NULL };
        int rc = run_cmd_capture(av, out, sizeof(out));
        CHECK(rc == 0 && file_exists(sh_file), "igni shader init creates shaders/pulse_fx.frag");
    }

    /* 3. Build default native target (auto-compiles shader!) */
    char bin_path[300], rel_path[300], wasm_path[300], mod_path[300];
    snprintf(bin_path,  sizeof(bin_path),  "%s/myapp", app_dir);
    snprintf(rel_path,  sizeof(rel_path),  "%s/myapp-release", app_dir);
    snprintf(wasm_path, sizeof(wasm_path), "%s/myapp.wasm", app_dir);
    snprintf(mod_path,  sizeof(mod_path),  "%s/demo_mod.so", tmpdir);
    {
        char *av[] = { (char *)"./bin/igni", (char *)"build", app_dir, (char *)"--verbose", (char *)"--json", NULL };
        int rc = run_cmd_capture(av, out, sizeof(out));
        CHECK(rc == 0, "igni build default exits 0");
        CHECK(strstr(out, "\"ok\":true") != NULL, "igni build default json ok:true");
        CHECK(strstr(out, "\"shaders_compiled\":1") != NULL, "igni build auto-compiled 1 shader");
        CHECK(file_exists(sh_hdr), "igni build emitted build/shaders/pulse_fx.h");
        CHECK(file_exists(bin_path), "igni build created native binary");
    }

    /* 4. Incremental rebuild skips cleanly */
    {
        char *av[] = { (char *)"./bin/igni", (char *)"build", app_dir, (char *)"--json", NULL };
        int rc = run_cmd_capture(av, out, sizeof(out));
        CHECK(rc == 0 && strstr(out, "\"skipped\":true") != NULL, "igni build skips up-to-date binary");
    }

    /* 5. Build --release */
    {
        char *av[] = { (char *)"./bin/igni", (char *)"build", app_dir, (char *)"--release", (char *)"--json", NULL };
        int rc = run_cmd_capture(av, out, sizeof(out));
        CHECK(rc == 0 && file_exists(rel_path), "igni build --release exits 0 and creates binary");
        CHECK(file_size(rel_path) > 0 && file_size(rel_path) < file_size(bin_path),
              "igni build --release binary is smaller than debug binary");
    }

    /* 6. Build --mod (.so for igni workbench) */
    {
        char *av[] = {
            (char *)"./bin/igni", (char *)"build", (char *)"examples/workbench_demo/demo_mod.c",
            (char *)"--mod", (char *)"--out", mod_path, (char *)"--json", NULL
        };
        int rc = run_cmd_capture(av, out, sizeof(out));
        CHECK(rc == 0 && file_exists(mod_path), "igni build --mod compiles workbench .so");
    }

    /* 7. Build --wasm */
    {
        char *av[] = { (char *)"./bin/igni", (char *)"build", app_dir, (char *)"--wasm", (char *)"--json", NULL };
        int rc = run_cmd_capture(av, out, sizeof(out));
        char host_js[320], wgpu_js[320], wgl2_js[320], wos_js[320], wgsl_f[340];
        snprintf(host_js, sizeof(host_js), "%s/igni_host.js", app_dir);
        snprintf(wgpu_js, sizeof(wgpu_js), "%s/igni_webgpu.js", app_dir);
        snprintf(wgl2_js, sizeof(wgl2_js), "%s/igni_webgl2.js", app_dir);
        snprintf(wos_js,  sizeof(wos_js),  "%s/igni_web_os.js", app_dir);
        snprintf(wgsl_f,  sizeof(wgsl_f),  "%s/shaders/webgpu/ui_sdf.wgsl", app_dir);
        CHECK(rc == 0 && file_exists(wasm_path), "igni build --wasm exits 0 and creates .wasm");
        CHECK(file_exists(host_js) && file_exists(wgpu_js) && file_exists(wgl2_js) &&
              file_exists(wos_js) && file_exists(wgsl_f),
              "igni build --wasm stages all 4 host JS modules & shaders");
    }

    /* 8. Execute via `igni run` (native headless audit) */
    {
        char *av[] = {
            (char *)"./bin/igni", (char *)"run", app_dir, (char *)"--",
            (char *)"--headless", (char *)"--audit-json", NULL
        };
        int rc = run_cmd_capture(av, out, sizeof(out));
        CHECK(rc == 0 && strstr(out, "\"ok\":true") != NULL && strstr(out, "\"issue_count\":0") != NULL,
              "igni run executes built native app cleanly with 0 audit issues");
    }

    /* 9. Verify static bin/musl/igni build works identically */
    if (access("./bin/musl/igni", X_OK) == 0) {
        char musl_out[300];
        snprintf(musl_out, sizeof(musl_out), "%s/myapp-musl-cli", app_dir);
        char *av[] = {
            (char *)"./bin/musl/igni", (char *)"build", app_dir,
            (char *)"--out", musl_out, (char *)"--force", (char *)"--json", NULL
        };
        int rc = run_cmd_capture(av, out, sizeof(out));
        CHECK(rc == 0 && file_exists(musl_out), "static bin/musl/igni build succeeds");
    }

    rm_rf_tmp(tmpdir);
}

/* ==================== 3. Workbench Shaders Tab & `igni ctl shaders` ==================== */

static void test_workbench_shaders_tab(void) {
    if (!file_exists("build/flagship_site_mod.so")) {
        fprintf(stderr, "NOTE: build/flagship_site_mod.so missing, skipping workbench shader test\n");
        return;
    }

    char sock[128];
    snprintf(sock, sizeof(sock), "/tmp/igni-wb-sh-%d.sock", (int)getpid());
    unlink(sock);

    pid_t wb_pid = fork();
    CHECK(wb_pid >= 0, "fork igni workbench");
    if (wb_pid == 0) {
        int dn = open("/dev/null", O_WRONLY);
        if (dn >= 0) { dup2(dn, STDOUT_FILENO); dup2(dn, STDERR_FILENO); close(dn); }
        char *av[] = {
            (char *)"./bin/igni", (char *)"workbench",
            (char *)"--module", (char *)"build/flagship_site_mod.so",
            (char *)"--headless", (char *)"--size", (char *)"1280x760",
            (char *)"--ctl-sock", sock, NULL
        };
        execv("./bin/igni", av);
        _exit(127);
    }

    /* Wait up to 4s for workbench ctl socket */
    bool ready = false;
    char out[16384];
    for (int i = 0; i < 80; i++) {
        if (access(sock, F_OK) == 0) {
            char *pav[] = { (char *)"./bin/igni", (char *)"ctl", (char *)"--json", (char *)"--sock", sock, (char *)"ping", NULL };
            if (run_cmd_capture(pav, out, sizeof(out)) == 0 && strstr(out, "\"ok\":true") != NULL) {
                ready = true;
                break;
            }
        }
        struct timespec ts = { 0, 50000000L };
        nanosleep(&ts, NULL);
    }
    CHECK(ready, "workbench headless ctl socket ready");

    if (ready) {
        /* 1. List registered shaders */
        char *av_list[] = { (char *)"./bin/igni", (char *)"ctl", (char *)"--json", (char *)"--sock", sock, (char *)"shaders", NULL };
        int rc = run_cmd_capture(av_list, out, sizeof(out));
        CHECK(rc == 0 && strstr(out, "\"ok\":true") != NULL, "ctl shaders returns ok:true");
        CHECK(strstr(out, "\"count\":0") == NULL && strstr(out, "\"shaders\":[{") != NULL,
              "ctl shaders discovers flagship custom shaders");
        CHECK(strstr(out, "\"isolated\":false") != NULL, "initial isolated == false");

        /* 2. Isolate shader 0 (opens Shaders tab + Isolated Stage) */
        char *av_iso[] = { (char *)"./bin/igni", (char *)"ctl", (char *)"--json", (char *)"--sock", sock, (char *)"shader-isolate", (char *)"0", NULL };
        rc = run_cmd_capture(av_iso, out, sizeof(out));
        CHECK(rc == 0 && strstr(out, "\"ok\":true") != NULL && strstr(out, "\"isolated\":true") != NULL,
              "ctl shader-isolate 0 switches to Isolated Stage");

        /* 3. Verify `shaders` now reports isolated:true */
        rc = run_cmd_capture(av_list, out, sizeof(out));
        CHECK(rc == 0 && strstr(out, "\"isolated\":true") != NULL, "ctl shaders reflects isolated:true");

        /* 4. Live uniform parameter update */
        char *av_param[] = { (char *)"./bin/igni", (char *)"ctl", (char *)"--json", (char *)"--sock", sock,
                             (char *)"shader-param", (char *)"0", (char *)"0", (char *)"0.75", NULL };
        rc = run_cmd_capture(av_param, out, sizeof(out));
        CHECK(rc == 0 && strstr(out, "\"ok\":true") != NULL && strstr(out, "0.75") != NULL,
              "ctl shader-param updates uniform live");

        /* 5. DRS scale adjustment & reset */
        char *av_drs1[] = { (char *)"./bin/igni", (char *)"ctl", (char *)"--json", (char *)"--sock", sock,
                            (char *)"shader-drs", (char *)"0.50", NULL };
        rc = run_cmd_capture(av_drs1, out, sizeof(out));
        CHECK(rc == 0 && strstr(out, "\"drs_scale\":0.50") != NULL, "ctl shader-drs 0.50 updates scale");

        char *av_drs0[] = { (char *)"./bin/igni", (char *)"ctl", (char *)"--json", (char *)"--sock", sock,
                            (char *)"shader-drs", (char *)"off", NULL };
        rc = run_cmd_capture(av_drs0, out, sizeof(out));
        CHECK(rc == 0 && strstr(out, "\"drs_scale\":1.00") != NULL, "ctl shader-drs off restores 1.00");

        /* 6. Adversarial: malformed GLSL in Workbench Shader Studio + rapid isolate toggle + out-of-range args */
        char *av_ed[] = { (char *)"./bin/igni", (char *)"ctl", (char *)"--json", (char *)"--sock", sock,
                          (char *)"click-label", (char *)"Live GLSL 450 shader source editor", NULL };
        (void)run_cmd_capture(av_ed, out, sizeof(out));
        char *av_ty[] = { (char *)"./bin/igni", (char *)"ctl", (char *)"--json", (char *)"--sock", sock,
                          (char *)"type", (char *)"BROKEN_GLSL_TOKEN !!!\n", NULL };
        (void)run_cmd_capture(av_ty, out, sizeof(out));
        char *av_ap[] = { (char *)"./bin/igni", (char *)"ctl", (char *)"--json", (char *)"--sock", sock,
                          (char *)"click-label", (char *)"Compile and hot-apply edited GLSL shader", NULL };
        rc = run_cmd_capture(av_ap, out, sizeof(out));
        CHECK(rc == 0 && strstr(out, "\"ok\":true") != NULL,
              "Workbench Shader Studio survives malformed GLSL Apply Live without crashing");

        char *av_bad_iso[] = { (char *)"./bin/igni", (char *)"ctl", (char *)"--json", (char *)"--sock", sock,
                               (char *)"shader-isolate", (char *)"9999", NULL };
        rc = run_cmd_capture(av_bad_iso, out, sizeof(out));
        CHECK(strstr(out, "\"ok\":false") != NULL, "ctl shader-isolate 9999 returns clean error");

        char *av_bad_par[] = { (char *)"./bin/igni", (char *)"ctl", (char *)"--json", (char *)"--sock", sock,
                               (char *)"shader-param", (char *)"0", (char *)"99", (char *)"1.0", NULL };
        rc = run_cmd_capture(av_bad_par, out, sizeof(out));
        CHECK(strstr(out, "\"ok\":false") != NULL, "ctl shader-param out-of-range index returns clean error");

        /* Rapid isolate toggle stress (5 cycles) */
        bool rapid_ok = true;
        for (int cyc = 0; cyc < 5; cyc++) {
            char *av_off_r[] = { (char *)"./bin/igni", (char *)"ctl", (char *)"--json", (char *)"--sock", sock,
                                 (char *)"shader-isolate", (char *)"off", NULL };
            if (run_cmd_capture(av_off_r, out, sizeof(out)) != 0 || !strstr(out, "\"isolated\":false")) rapid_ok = false;
            if (run_cmd_capture(av_iso, out, sizeof(out)) != 0 || !strstr(out, "\"isolated\":true")) rapid_ok = false;
        }
        CHECK(rapid_ok, "Workbench rapid shader-isolate toggle (5 cycles) stays responsive");

        /* 7. Return to In-Context */
        char *av_off[] = { (char *)"./bin/igni", (char *)"ctl", (char *)"--json", (char *)"--sock", sock,
                           (char *)"shader-isolate", (char *)"off", NULL };
        rc = run_cmd_capture(av_off, out, sizeof(out));
        CHECK(rc == 0 && strstr(out, "\"isolated\":false") != NULL, "ctl shader-isolate off restores In-Context");

        char *av_q[] = { (char *)"./bin/igni", (char *)"ctl", (char *)"--json", (char *)"--sock", sock, (char *)"quit", NULL };
        (void)run_cmd_capture(av_q, out, sizeof(out));
    }

    int st = 0;
    for (int i = 0; i < 40; i++) {
        if (waitpid(wb_pid, &st, WNOHANG) == wb_pid) break;
        struct timespec ts = { 0, 25000000L };
        nanosleep(&ts, NULL);
    }
    kill(wb_pid, SIGTERM);
    while (waitpid(wb_pid, &st, 0) < 0 && errno == EINTR) {}
    unlink(sock);
}

/* ==================== 4. Headless Vulkan 2D Affine Transform Parity ==================== */

static bool compile_frag_spv_glslc(const char *glsl_src, uint32_t **out_words, uint32_t *out_count) {
    *out_words = NULL;
    *out_count = 0u;
    char in_f[]  = "/tmp/igni-tf-sh-XXXXXX";
    char spv_f[] = "/tmp/igni-tf-spv-XXXXXX";
    int fd1 = mkstemp(in_f);
    int fd2 = mkstemp(spv_f);
    if (fd1 < 0 || fd2 < 0) {
        if (fd1 >= 0) { close(fd1); unlink(in_f); }
        if (fd2 >= 0) { close(fd2); unlink(spv_f); }
        return false;
    }
    size_t len = strlen(glsl_src);
    bool wok = (write(fd1, glsl_src, len) == (ssize_t)len);
    close(fd1);
    close(fd2);
    if (!wok) { unlink(in_f); unlink(spv_f); return false; }

    char *av[] = { (char *)"glslc", (char *)"-Os", (char *)"-fshader-stage=frag", in_f, (char *)"-o", spv_f, NULL };
    char err[512];
    int rc = run_cmd_capture(av, err, sizeof(err));
    unlink(in_f);
    if (rc != 0) {
        fprintf(stderr, "glslc failed: %s\n", err);
        unlink(spv_f);
        return false;
    }
    FILE *fp = fopen(spv_f, "rb");
    unlink(spv_f);
    if (!fp) return false;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    rewind(fp);
    if (sz <= 0 || (sz & 3L) != 0) { fclose(fp); return false; }
    uint32_t *w = (uint32_t *)malloc((size_t)sz);
    if (!w) { fclose(fp); return false; }
    bool rok = (fread(w, 1u, (size_t)sz, fp) == (size_t)sz);
    fclose(fp);
    if (!rok) { free(w); return false; }
    *out_words = w;
    *out_count = (uint32_t)((size_t)sz / 4u);
    return true;
}

static void px_at(const uint8_t *rgba, uint32_t w, uint32_t x, uint32_t y, uint8_t out[4]) {
    const uint8_t *p = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4u;
    out[0] = p[0]; out[1] = p[1]; out[2] = p[2]; out[3] = p[3];
}

static bool is_bg_px(const uint8_t px[4]) {
    /* Dark Stonebreak base (#0b0e13 -> R<=25, G<=28, B<=35) */
    return px[0] < 35 && px[1] < 38 && px[2] < 45;
}

static void test_vulkan_affine_shader_and_clip(void) {
    /* Portable GLSL 450 shader encoding v_uv in RG and exact v_local_px parity check in B! */
    static const char *const k_diag_frag =
        "#version 450\n"
        "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
        "    vec4 u_rect_px;\n"
        "    vec4 u_clip_rect;\n"
        "    vec4 u_clip_radii;\n"
        "    vec4 u_radii;\n"
        "    vec4 u_time_dpi;\n"
        "    vec4 u_flags;\n"
        "    vec4 u_theme_bg;\n"
        "    vec4 u_theme_accent;\n"
        "    vec4 u_params[24];\n"
        "};\n"
        "layout(location = 0) in vec2 v_uv;\n"
        "layout(location = 1) in vec2 v_local_px;\n"
        "layout(location = 2) in vec2 v_screen_px;\n"
        "layout(location = 0) out vec4 out_color;\n"
        "vec3 srgb_to_lin(vec3 c) {\n"
        "    vec3 lo = c / 12.92;\n"
        "    vec3 hi = pow(max((c + 0.055) / 1.055, vec3(0.0)), vec3(2.4));\n"
        "    return mix(lo, hi, step(vec3(0.04045), c));\n"
        "}\n"
        "void main() {\n"
        "    if (v_screen_px.x < u_clip_rect.x || v_screen_px.y < u_clip_rect.y ||\n"
        "        v_screen_px.x > u_clip_rect.z || v_screen_px.y > u_clip_rect.w) {\n"
        "        discard;\n"
        "    }\n"
        "    vec2 expect_local = v_uv * u_rect_px.zw;\n"
        "    float local_ok = (length(v_local_px - expect_local) < 1.0) ? 1.0 : 0.0;\n"
        "    vec3 srgb = vec3(clamp(v_uv.x, 0.0, 1.0), clamp(v_uv.y, 0.0, 1.0), local_ok);\n"
        "    out_color = vec4(srgb_to_lin(srgb), 1.0);\n"
        "}\n";

    /* Also validate the diagnostic shader passes the portable transpiler for WebGPU & WebGL2! */
    ig_shader_transpile_result_t tres;
    bool trans_ok = ig_shader_transpile_glsl(k_diag_frag, strlen(k_diag_frag), "diag.frag", true, &tres);
    CHECK(trans_ok && tres.error_count == 0u && tres.wgsl != NULL && tres.webgl2 != NULL,
          "diagnostic shader transpiles cleanly to WGSL & WebGL2");
    ig_shader_transpile_result_free(&tres);

    uint32_t *spv_words = NULL;
    uint32_t  spv_count = 0u;
    CHECK(compile_frag_spv_glslc(k_diag_frag, &spv_words, &spv_count), "compile diagnostic SPIR-V");
    if (!spv_words) return;

    ig_vk_t vk;
    memset(&vk, 0, sizeof(vk));
    CHECK(ig_vk_init_device(&vk, false, "test_p2b"), "ig_vk_init_device headless");
    ig_text_atlas_t atlas;
    memset(&atlas, 0, sizeof(atlas));
    CHECK(ig_text_atlas_init(&atlas), "ig_text_atlas_init");
    ig_vk_set_text_atlas(&vk, &atlas);

    const uint32_t W = 480u, H = 360u;
    ig_vk_surf_t surf;
    memset(&surf, 0, sizeof(surf));
    CHECK(ig_vk_surf_init_headless(&vk, &surf, W, H), "offscreen 480x360 surface");

    uint8_t *rgba = (uint8_t *)malloc((size_t)W * (size_t)H * 4u);
    CHECK(rgba != NULL, "alloc rgba readback");

    /* ── 4A: IG_CMD_SHADER with translate(+160, +80) + rotate(45 deg) + scale(1.5) ── */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "tf-sh", (float)W, (float)H, 1.0f);
        ig_shader_t sh = ig_shader_register(ctx, &(ig_shader_desc_t){
            .name = "diag.tf", .spirv_words = spv_words, .spirv_word_count = spv_count,
        });

        ig_node_t root = ig_win_root(ctx, win);
        ig_style_t rst = *ig_node_get_style(ctx, root);
        rst.bg_tok = IG_TOK_SURFACE_BASE;
        ig_node_set_style(ctx, root, &rst);

        ig_node_t canvas = ig_build_shader_canvas(ctx, root, &(ig_shader_canvas_spec_t){
            .shader = sh, .position = IG_POS_ABSOLUTE,
            .inset_left = ig_px(60.0f), .inset_top = ig_px(60.0f),
            .w = ig_px(120.0f), .h = ig_px(80.0f),
        });
        /* Center before transform = (120, 100). After translate(160,80) = (280, 180).
         * Scaled size = 180x120 rotated +45 deg around center! */
        ig_affine2d_t tf = ig_affine_identity();
        tf.tx = 160.0f; tf.ty = 80.0f;
        tf.sx = 1.5f;   tf.sy = 1.5f;
        tf.rot_rad = 3.1415926535f * 0.25f;
        tf.ox = 0.5f;   tf.oy = 0.5f;
        ig_node_set_transform(ctx, canvas, tf);

        ig_frame_begin(ctx);
        ig_layout_solve(ctx, win);
        ig_render_plan_t plan;
        ig_render_plan_init(&plan, ig_alloc_default());
        ig_render_plan_compile(ctx, win, &plan, true);
        ig_frame_end(ctx);

        const ig_tokens_t *tok = ig_ctx_tokens(ctx);
        const float clr[4] = { tok->surface_base.r, tok->surface_base.g, tok->surface_base.b, 1.0f };
        CHECK(ig_vk_render_plan(&vk, &surf, &plan, 1.0f, true, 0.0f, clr, NULL, rgba),
              "render & readback 4A rotated+scaled shader");

        uint8_t p_old[4], p_ctr[4], p_pos_x[4], p_neg_x[4], p_out[4];
        px_at(rgba, W, 120u, 100u, p_old);
        px_at(rgba, W, 280u, 180u, p_ctr);
        px_at(rgba, W, 319u, 219u, p_pos_x); /* along rotated +X (u ~ 0.80, v ~ 0.50) */
        px_at(rgba, W, 241u, 141u, p_neg_x); /* along rotated -X (u ~ 0.20, v ~ 0.50) */
        px_at(rgba, W, 345u, 115u, p_out);   /* outside rotated rect along -Y */

        printf("[4A Shader Affine] old=(%u,%u,%u) ctr=(%u,%u,%u) +X=(%u,%u,%u) -X=(%u,%u,%u) out=(%u,%u,%u)\n",
               p_old[0], p_old[1], p_old[2], p_ctr[0], p_ctr[1], p_ctr[2],
               p_pos_x[0], p_pos_x[1], p_pos_x[2], p_neg_x[0], p_neg_x[1], p_neg_x[2],
               p_out[0], p_out[1], p_out[2]);

        CHECK(is_bg_px(p_old), "4A: untransformed origin (120,100) is pure background");
        CHECK(p_ctr[0] >= 110 && p_ctr[0] <= 145 && p_ctr[1] >= 110 && p_ctr[1] <= 145 && p_ctr[2] >= 240,
              "4A: transformed center (280,180) has v_uv=(0.5,0.5) & exact v_local_px (B>=240)");
        CHECK(p_pos_x[0] >= 180 && p_pos_x[2] >= 240,
              "4A: rotated+scaled +X tip has high v_uv.x & exact v_local_px");
        CHECK(p_neg_x[0] <= 75 && p_neg_x[2] >= 240,
              "4A: rotated+scaled -X tip has low v_uv.x & exact v_local_px");
        CHECK(is_bg_px(p_out), "4A: point outside rotated shader quad is pure background");

        ig_render_plan_free(&plan);
        ig_ctx_destroy(ctx);
    }

    /* ── 4B: IG_CMD_CLIP_PUSH with translate(+180,+60) + scale(1.5) clipping child rect ── */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "tf-clip-ts", (float)W, (float)H, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_style_t rst = *ig_node_get_style(ctx, root);
        rst.bg_tok = IG_TOK_SURFACE_BASE;
        ig_node_set_style(ctx, root, &rst);

        /* Container: 100x100 at (20,20), center (70,70).
         * Transform: translate(180,60), scale(1.5) around center -> screen rect [175..325, 55..205]. */
        ig_node_t clip_box = ig_node_create(ctx, IG_NODE_BOX);
        ig_node_append(ctx, root, clip_box);
        ig_layout_in_t li = ig_layout_in_default();
        li.pos = IG_POS_ABSOLUTE;
        li.inset_x = ig_px(20.0f); li.inset_y = ig_px(20.0f);
        li.width = ig_px(100.0f);  li.height = ig_px(100.0f);
        li.clip_overflow = true;
        ig_node_set_layout(ctx, clip_box, &li);
        ig_affine2d_t tf = ig_affine_identity();
        tf.tx = 180.0f; tf.ty = 60.0f; tf.sx = 1.5f; tf.sy = 1.5f;
        tf.ox = 0.5f;   tf.oy = 0.5f;
        ig_node_set_transform(ctx, clip_box, tf);

        /* Huge green child overflowing in all directions */
        ig_node_t child = ig_node_create(ctx, IG_NODE_BOX);
        ig_node_append(ctx, clip_box, child);
        ig_layout_in_t cli = ig_layout_in_default();
        cli.pos = IG_POS_ABSOLUTE;
        cli.inset_x = ig_px(-60.0f); cli.inset_y = ig_px(-60.0f);
        cli.width = ig_px(220.0f);   cli.height = ig_px(220.0f);
        ig_node_set_layout(ctx, child, &cli);
        ig_style_t cst = ig_style_default();
        cst.bg_kind  = IG_BG_SOLID;
        cst.bg_color = ig_rgba(0.10f, 0.90f, 0.25f, 1.0f);
        ig_node_set_style(ctx, child, &cst);

        ig_frame_begin(ctx);
        ig_layout_solve(ctx, win);
        ig_render_plan_t plan;
        ig_render_plan_init(&plan, ig_alloc_default());
        ig_render_plan_compile(ctx, win, &plan, true);
        ig_frame_end(ctx);

        const ig_tokens_t *tok = ig_ctx_tokens(ctx);
        const float clr[4] = { tok->surface_base.r, tok->surface_base.g, tok->surface_base.b, 1.0f };
        CHECK(ig_vk_render_plan(&vk, &surf, &plan, 1.0f, true, 0.0f, clr, NULL, rgba),
              "render & readback 4B translated+scaled clip");

        uint8_t p_old[4], p_in[4], p_edge_in[4], p_edge_out[4];
        px_at(rgba, W, 70u, 70u, p_old);       /* untransformed center */
        px_at(rgba, W, 250u, 130u, p_in);      /* transformed center */
        px_at(rgba, W, 315u, 195u, p_edge_in); /* inside scaled clip [175..325, 55..205] */
        px_at(rgba, W, 335u, 130u, p_edge_out);/* just outside right edge of scaled clip */

        printf("[4B Clip Translate+Scale] old=(%u,%u,%u) in=(%u,%u,%u) ein=(%u,%u,%u) eout=(%u,%u,%u)\n",
               p_old[0], p_old[1], p_old[2], p_in[0], p_in[1], p_in[2],
               p_edge_in[0], p_edge_in[1], p_edge_in[2], p_edge_out[0], p_edge_out[1], p_edge_out[2]);

        CHECK(is_bg_px(p_old), "4B: untransformed rect (70,70) is background");
        CHECK(p_in[1] > 200 && p_in[0] < 60, "4B: transformed center (250,130) is green");
        CHECK(p_edge_in[1] > 200, "4B: inside scaled clip (315,195) is green");
        CHECK(is_bg_px(p_edge_out), "4B: overflowing child outside scaled clip (335,130) is clipped");

        ig_render_plan_free(&plan);
        ig_ctx_destroy(ctx);
    }

    /* ── 4C: 45-deg Rotated IG_CMD_CLIP_PUSH clipping BOTH overflowing SDF Rect & IG_CMD_SHADER ── */
    for (int use_shader = 0; use_shader < 2; use_shader++) {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "tf-clip-rot", (float)W, (float)H, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_style_t rst = *ig_node_get_style(ctx, root);
        rst.bg_tok = IG_TOK_SURFACE_BASE;
        ig_node_set_style(ctx, root, &rst);

        /* Container: 120x120 at (180, 120) -> center (240, 180), rotated +45 deg, clip_overflow = true.
         * Diamond tips at (240, 180 +- 84.85) and (240 +- 84.85, 180).
         * AABB corners like (305, 245) are INSIDE screen AABB [155..325, 95..265] but OUTSIDE rotated box! */
        ig_node_t clip_box = ig_node_create(ctx, IG_NODE_BOX);
        ig_node_append(ctx, root, clip_box);
        ig_layout_in_t li = ig_layout_in_default();
        li.pos = IG_POS_ABSOLUTE;
        li.inset_x = ig_px(180.0f); li.inset_y = ig_px(120.0f);
        li.width = ig_px(120.0f);   li.height = ig_px(120.0f);
        li.clip_overflow = true;
        ig_node_set_layout(ctx, clip_box, &li);
        ig_affine2d_t tf = ig_affine_identity();
        tf.rot_rad = 3.1415926535f * 0.25f;
        tf.ox = 0.5f; tf.oy = 0.5f;
        ig_node_set_transform(ctx, clip_box, tf);

        if (!use_shader) {
            ig_node_t child = ig_node_create(ctx, IG_NODE_BOX);
            ig_node_append(ctx, clip_box, child);
            ig_layout_in_t cli = ig_layout_in_default();
            cli.pos = IG_POS_ABSOLUTE;
            cli.inset_x = ig_px(-80.0f); cli.inset_y = ig_px(-80.0f);
            cli.width = ig_px(280.0f);   cli.height = ig_px(280.0f);
            ig_node_set_layout(ctx, child, &cli);
            ig_style_t cst = ig_style_default();
            cst.bg_kind  = IG_BG_SOLID;
            cst.bg_color = ig_rgba(0.05f, 0.85f, 0.95f, 1.0f);
            ig_node_set_style(ctx, child, &cst);
        } else {
            ig_shader_t sh = ig_shader_register(ctx, &(ig_shader_desc_t){
                .name = "diag.rotclip", .spirv_words = spv_words, .spirv_word_count = spv_count,
            });
            (void)ig_build_shader_canvas(ctx, clip_box, &(ig_shader_canvas_spec_t){
                .shader = sh, .position = IG_POS_ABSOLUTE,
                .inset_left = ig_px(-80.0f), .inset_top = ig_px(-80.0f),
                .w = ig_px(280.0f), .h = ig_px(280.0f),
            });
        }

        ig_frame_begin(ctx);
        ig_layout_solve(ctx, win);
        ig_render_plan_t plan;
        ig_render_plan_init(&plan, ig_alloc_default());
        ig_render_plan_compile(ctx, win, &plan, true);
        ig_frame_end(ctx);

        const ig_tokens_t *tok = ig_ctx_tokens(ctx);
        const float clr[4] = { tok->surface_base.r, tok->surface_base.g, tok->surface_base.b, 1.0f };
        CHECK(ig_vk_render_plan(&vk, &surf, &plan, 1.0f, true, 0.0f, clr, NULL, rgba),
              use_shader ? "render & readback 4C rotated clip + shader" : "render & readback 4C rotated clip + rect");

        uint8_t p_ctr[4], p_tip[4], p_aabb_corner[4];
        px_at(rgba, W, 240u, 180u, p_ctr);         /* center */
        px_at(rgba, W, 240u, 108u, p_tip);         /* inside top rotated tip (outside upright box [120..240]!) */
        px_at(rgba, W, 305u, 245u, p_aabb_corner); /* inside screen AABB, OUTSIDE rotated clip! */

        printf("[4C Rotated Clip %s] ctr=(%u,%u,%u) tip=(%u,%u,%u) aabb_corner=(%u,%u,%u)\n",
               use_shader ? "SHADER" : "RECT",
               p_ctr[0], p_ctr[1], p_ctr[2], p_tip[0], p_tip[1], p_tip[2],
               p_aabb_corner[0], p_aabb_corner[1], p_aabb_corner[2]);

        CHECK(!is_bg_px(p_ctr) && p_ctr[2] > 200, "4C: center is visible");
        CHECK(!is_bg_px(p_tip) && p_tip[2] > 200, "4C: rotated diamond tip (240,108) is visible");
        CHECK(is_bg_px(p_aabb_corner), "4C: AABB corner (305,245) outside 45-deg rotated box is CLIPPED!");

        ig_render_plan_free(&plan);
        ig_ctx_destroy(ctx);
    }

    free(rgba);
    free(spv_words);
    ig_vk_surf_destroy(&vk, &surf);
    ig_text_atlas_destroy(&atlas);
    ig_vk_destroy(&vk);
}

static void test_cli_build_adversarial(void) {
    /* 1. Project path WITH SPACES + shader path WITH SPACES */
    char dir[256];
    snprintf(dir, sizeof(dir), "/tmp/igni qa spaces %d", (int)getpid());
    char sh_dir[300], main_c[320], frag_p[384], out_bin[320];
    snprintf(sh_dir, sizeof(sh_dir), "%s/shaders", dir);
    snprintf(main_c, sizeof(main_c), "%s/main.c", dir);
    snprintf(frag_p, sizeof(frag_p), "%s/my fx.frag", sh_dir);
    snprintf(out_bin, sizeof(out_bin), "%s/my app", dir);
    (void)mkdir(dir, 0755);
    (void)mkdir(sh_dir, 0755);

    FILE *fp = fopen(frag_p, "wb");
    if (fp) {
        fputs("#version 450\n"
              "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
              "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
              "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent; vec4 u_params[24];\n"
              "};\n"
              "layout(location = 0) in vec2 v_uv;\n"
              "layout(location = 1) in vec2 v_local_px;\n"
              "layout(location = 2) in vec2 v_screen_px;\n"
              "layout(location = 0) out vec4 out_color;\n"
              "void main() { out_color = vec4(v_uv.x, v_uv.y, 0.5, 1.0); }\n", fp);
        fclose(fp);
    }
    fp = fopen(main_c, "wb");
    if (fp) {
        fputs("#include <igni/igni.h>\n"
              "#include \"my fx.h\"\n"
              "static void mount_fn(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
              "    (void)ud;\n"
              "    ig_shader_desc_t d = ig_shader_desc_my_fx(\"my fx\");\n"
              "    ig_shader_t sh = ig_shader_register(ctx, &d);\n"
              "    IG_MOUNT(ctx, ig_win_root(ctx, win)) { IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){ .shader = sh, .w = ig_rem(8.0f), .h = ig_rem(6.0f) }); }\n"
              "}\n"
              "int main(int argc, char **argv) {\n"
              "    ig_app_desc_t a = { .title = \"SpaceApp\", .default_w = 400.0f, .default_h = 300.0f, .on_mount = mount_fn };\n"
              "    return ig_app_run(&a, argc, argv);\n"
              "}\n", fp);
        fclose(fp);
    }

    char out[4096];
    char *av_sp[] = { "./bin/igni", "build", dir, "--out", out_bin, "--json", NULL };
    int rc_sp = run_cmd_capture(av_sp, out, sizeof(out));
    CHECK(rc_sp == 0 && strstr(out, "\"ok\":true") && strstr(out, "\"shaders_compiled\":1"),
          "igni build handles spaces in project dir, shader filename, and --out path");

    /* 2. Malformed GLSL shader returns clean non-zero error JSON */
    fp = fopen(frag_p, "wb");
    if (fp) {
        fputs("#version 450\nvoid main() { BROKEN_GLSL_TOKEN !!! }\n", fp);
        fclose(fp);
    }
    char *av_bad_sh[] = { "./bin/igni", "build", dir, "--out", out_bin, "--force", "--json", NULL };
    int rc_bad_sh = run_cmd_capture(av_bad_sh, out, sizeof(out));
    CHECK(rc_bad_sh != 0 && strstr(out, "\"ok\":false") && strstr(out, "shader check/compile failed"),
          "igni build reports clean JSON error on malformed GLSL shader");

    /* 3. Missing compiler via CC=/no/such/cc returns clean error */
    const char *old_cc = getenv("CC");
    char saved_cc[256] = "";
    if (old_cc) snprintf(saved_cc, sizeof(saved_cc), "%s", old_cc);
    setenv("CC", "/nonexistent/ig_missing_cc", 1);
    (void)unlink(frag_p); /* remove bad shader so we hit CC check */
    fp = fopen(main_c, "wb");
    if (fp) { fputs("int main(void){return 0;}\n", fp); fclose(fp); }
    char *av_nocc[] = { "./bin/igni", "build", dir, "--out", out_bin, "--force", "--json", NULL };
    int rc_nocc = run_cmd_capture(av_nocc, out, sizeof(out));
    if (saved_cc[0]) setenv("CC", saved_cc, 1);
    else unsetenv("CC");
    CHECK(rc_nocc != 0 && strstr(out, "\"ok\":false") && strstr(out, "not found on PATH"),
          "igni build reports clean error when CC is missing");

    /* 4. In-repo stale WASM SDK objects fail cleanly with actionable error */
    {
        char sdir[] = "/tmp/igni-stale-sdk-XXXXXX";
        if (mkdtemp(sdir) != NULL) {
            char p[384];
            snprintf(p, sizeof(p), "%s/include", sdir); (void)mkdir(p, 0755);
            snprintf(p, sizeof(p), "%s/include/igni", sdir); (void)mkdir(p, 0755);
            snprintf(p, sizeof(p), "%s/include/igni/core", sdir); (void)mkdir(p, 0755);
            snprintf(p, sizeof(p), "%s/src", sdir); (void)mkdir(p, 0755);
            snprintf(p, sizeof(p), "%s/src/core", sdir); (void)mkdir(p, 0755);
            snprintf(p, sizeof(p), "%s/src/backends", sdir); (void)mkdir(p, 0755);
            snprintf(p, sizeof(p), "%s/src/backends/wasm", sdir); (void)mkdir(p, 0755);
            snprintf(p, sizeof(p), "%s/src/backends/wasm/wasm_libc", sdir); (void)mkdir(p, 0755);
            snprintf(p, sizeof(p), "%s/build", sdir); (void)mkdir(p, 0755);
            snprintf(p, sizeof(p), "%s/build/wasm", sdir); (void)mkdir(p, 0755);
            snprintf(p, sizeof(p), "%s/build/wasm/sdk", sdir); (void)mkdir(p, 0755);

            const char *touch_files[] = {
                "include/igni/igni.h",
                "include/igni/core/ig_types.h",
                "src/core/ig_types.c",
                "src/backends/wasm/ig_wasm.c",
                "src/backends/wasm/wasm_libc/stdint.h",
                "build/wasm/sdk/wasm_core_unity.o",
                "build/wasm/sdk/wasm_backend.o",
            };
            for (size_t i = 0u; i < sizeof(touch_files) / sizeof(touch_files[0]); i++) {
                snprintf(p, sizeof(p), "%s/%s", sdir, touch_files[i]);
                FILE *tf = fopen(p, "wb");
                if (tf) { fputs("/* stub */\n", tf); fclose(tf); }
            }
            /* Make core header newer than SDK objects */
            struct timespec ts_old[2], ts_new[2];
            clock_gettime(CLOCK_REALTIME, &ts_old[0]);
            ts_old[0].tv_sec -= 60;
            ts_old[1] = ts_old[0];
            clock_gettime(CLOCK_REALTIME, &ts_new[0]);
            ts_new[0].tv_sec += 10;
            ts_new[1] = ts_new[0];
            snprintf(p, sizeof(p), "%s/build/wasm/sdk/wasm_core_unity.o", sdir);
            (void)utimensat(AT_FDCWD, p, ts_old, 0);
            snprintf(p, sizeof(p), "%s/build/wasm/sdk/wasm_backend.o", sdir);
            (void)utimensat(AT_FDCWD, p, ts_old, 0);
            snprintf(p, sizeof(p), "%s/include/igni/core/ig_types.h", sdir);
            (void)utimensat(AT_FDCWD, p, ts_new, 0);

            char *av_stale[] = { "./bin/igni", "build", dir, "--wasm", "--sdk", sdir, "--json", NULL };
            int rc_stale = run_cmd_capture(av_stale, out, sizeof(out));
            CHECK(rc_stale != 0 && strstr(out, "\"ok\":false") != NULL &&
                  strstr(out, "in-repo WASM SDK objects are stale") != NULL,
                  "igni build --wasm rejects stale in-repo WASM SDK objects with actionable error");
            rm_rf_tmp(sdir);
        }
    }

    /* Cleanup temp dir */
    char *av_rm[] = { "rm", "-rf", dir, NULL };
    (void)run_cmd_capture(av_rm, NULL, 0u);
}

static bool wasm_has_export(const char *wasm_path, const char *sym) {
    FILE *fp = fopen(wasm_path, "rb");
    if (!fp) return false;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return false; }
    long sz = ftell(fp);
    if (sz < 8L || sz > 32L * 1024L * 1024L) { fclose(fp); return false; }
    rewind(fp);
    uint8_t *b = (uint8_t *)malloc((size_t)sz);
    if (!b) { fclose(fp); return false; }
    bool rok = (fread(b, 1u, (size_t)sz, fp) == (size_t)sz);
    fclose(fp);
    if (!rok || memcmp(b, "\0asm\1\0\0\0", 8u) != 0) { free(b); return false; }

    size_t len = (size_t)sz, pos = 8u, symlen = strlen(sym);
    bool found = false;
    while (pos < len && !found) {
        uint8_t sid = b[pos++];
        uint32_t ssz = 0u; unsigned sh = 0u;
        while (pos < len && sh < 35u) {
            uint8_t x = b[pos++];
            ssz |= (uint32_t)(x & 0x7fu) << sh;
            if ((x & 0x80u) == 0u) break;
            sh += 7u;
        }
        if (ssz > len - pos) break;
        size_t send = pos + (size_t)ssz;
        if (sid == 7u) {
            uint32_t cnt = 0u; sh = 0u;
            while (pos < send && sh < 35u) {
                uint8_t x = b[pos++];
                cnt |= (uint32_t)(x & 0x7fu) << sh;
                if ((x & 0x80u) == 0u) break;
                sh += 7u;
            }
            for (uint32_t i = 0u; i < cnt && pos < send; i++) {
                uint32_t nlen = 0u; sh = 0u;
                while (pos < send && sh < 35u) {
                    uint8_t x = b[pos++];
                    nlen |= (uint32_t)(x & 0x7fu) << sh;
                    if ((x & 0x80u) == 0u) break;
                    sh += 7u;
                }
                if (nlen > send - pos) break;
                if (nlen == symlen && memcmp(b + pos, sym, symlen) == 0) { found = true; break; }
                pos += nlen;
                if (pos >= send) break;
                pos++; /* kind */
                while (pos < send && (b[pos++] & 0x80u) != 0u) {} /* index */
            }
            break;
        }
        pos = send;
    }
    free(b);
    return found;
}

/* ==================== 5. Multi-Chunk `igni build --wasm` & `.d` Depfile + Import Parser ==================== */

static void test_cli_build_wasm_auto_chunks(void) {
    char tmpdir[] = "/tmp/igni-chunks-XXXXXX";
    CHECK(mkdtemp(tmpdir) != NULL, "mkdtemp for multi-chunk wasm build test");
    if (!tmpdir[0]) return;

    char app_dir[256], chunks_dir[300], out_dir[300];
    snprintf(app_dir,    sizeof(app_dir),    "%s/app", tmpdir);
    snprintf(chunks_dir, sizeof(chunks_dir), "%s/chunks", app_dir);
    snprintf(out_dir,    sizeof(out_dir),    "%s/dist", tmpdir);
    mkdir(app_dir, 0755);
    mkdir(chunks_dir, 0755);
    mkdir(out_dir, 0755);

    char main_c[320], hdr_h[320], ch_demo[340], ch_other[340];
    snprintf(main_c,   sizeof(main_c),   "%s/main.c", app_dir);
    snprintf(hdr_h,    sizeof(hdr_h),    "%s/demo_hdr.h", app_dir);
    snprintf(ch_demo,  sizeof(ch_demo),  "%s/chunk_demo.c", chunks_dir);
    snprintf(ch_other, sizeof(ch_other), "%s/chunk_other.c", chunks_dir);

    FILE *fp = fopen(hdr_h, "wb");
    if (fp) { fputs("#define DEMO_BADGE_TXT \"Chunk v1\"\n", fp); fclose(fp); }

    fp = fopen(main_c, "wb");
    if (fp) {
        fputs("#include <igni/igni.h>\n"
              "#ifdef __wasm__\n"
              "#include <igni/backends/wasm/ig_wasm.h>\n"
              "static void on_m(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
              "    (void)ud;\n"
              "    IG_MOUNT(ctx, ig_win_root(ctx, win)) { IG_TEXT(\"Shell\", NULL); }\n"
              "}\n"
              "void ig_wasm_app_entry(void) {\n"
              "    ig_wasm_app_t a = { .title = \"ChunkTest\", .on_mount = on_m };\n"
              "    ig_wasm_register_v1_app(&a);\n"
              "}\n"
              "#else\n"
              "int main(void) { return 0; }\n"
              "#endif\n", fp);
        fclose(fp);
    }

    /* chunk_demo calls ig_build_badge + ig_theme_toggle (not called by main.c!) and includes demo_hdr.h */
    fp = fopen(ch_demo, "wb");
    if (fp) {
        fputs("#include <igni/igni.h>\n"
              "#include \"../demo_hdr.h\"\n"
              "__attribute__((visibility(\"default\"), export_name(\"ig_chunk_demo_mount\")))\n"
              "void ig_chunk_demo_mount(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
              "    (void)ud;\n"
              "    ig_theme_toggle(ctx);\n"
              "    IG_MOUNT(ctx, parent) { IG_BADGE(&(ig_badge_t){ .text = DEMO_BADGE_TXT }); }\n"
              "}\n", fp);
        fclose(fp);
    }

    /* chunk_other does NOT include demo_hdr.h */
    fp = fopen(ch_other, "wb");
    if (fp) {
        fputs("#include <igni/igni.h>\n"
              "__attribute__((visibility(\"default\"), export_name(\"ig_chunk_other_mount\")))\n"
              "void ig_chunk_other_mount(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
              "    (void)ud;\n"
              "    IG_MOUNT(ctx, parent) { IG_TEXT(\"Other\", NULL); }\n"
              "}\n", fp);
        fclose(fp);
    }

    char out_wasm[340], w_demo[360], w_other[360], rsp_p[380];
    snprintf(out_wasm, sizeof(out_wasm), "%s/demoapp.wasm", out_dir);
    snprintf(w_demo,   sizeof(w_demo),   "%s/chunks/demoapp_demo.wasm", out_dir);
    snprintf(w_other,  sizeof(w_other),  "%s/chunks/demoapp_other.wasm", out_dir);
    snprintf(rsp_p,    sizeof(rsp_p),    "%s/build/igni_cache/demoapp/wasm_dev/auto_exports.rsp", app_dir);

    char out[8192];
    /* 1. Initial dev --wasm build discovers both chunks and generates auto_exports.rsp */
    {
        char *av[] = { "./bin/igni", "build", app_dir, "--wasm", "--out", out_wasm, "--sdk", ".", "--json", NULL };
        int rc = run_cmd_capture(av, out, sizeof(out));
        CHECK(rc == 0 && strstr(out, "\"ok\":true") && strstr(out, "\"chunks_built\":2"),
              "multi-chunk igni build --wasm discovers and builds both chunks");
        CHECK(file_exists(out_wasm) && file_exists(w_demo) && file_exists(w_other),
              "multi-chunk build emits main .wasm and chunks/demoapp_{demo,other}.wasm");
        CHECK(file_exists(rsp_p), "pure-C11 WASM import parser writes auto_exports.rsp");
        if (file_exists(rsp_p)) {
            FILE *rf = fopen(rsp_p, "rb");
            char rbuf[4096] = "";
            if (rf) { size_t n = fread(rbuf, 1u, sizeof(rbuf) - 1u, rf); rbuf[n] = '\0'; fclose(rf); }
            CHECK(strstr(rbuf, "--export-if-defined=ig_build_badge") != NULL &&
                  strstr(rbuf, "--export-if-defined=ig_theme_toggle") != NULL &&
                  strstr(rbuf, "--export-if-defined=malloc") != NULL,
                  "auto_exports.rsp auto-exports chunk imports (ig_build_badge, ig_theme_toggle, malloc)");
        }
    }

    long long dev_wasm_sz = file_size(out_wasm);

    /* 2. Re-run with no edits skips everything */
    {
        char *av[] = { "./bin/igni", "build", app_dir, "--wasm", "--out", out_wasm, "--sdk", ".", "--json", NULL };
        int rc = run_cmd_capture(av, out, sizeof(out));
        CHECK(rc == 0 && strstr(out, "\"skipped\":true") && strstr(out, "\"chunks_built\":0") && strstr(out, "\"chunks_skipped\":2"),
              "unchanged multi-chunk build skips all chunks and main shell via .d depfiles");
    }

    /* 3. Modify demo_hdr.h (future mtime) -> ONLY chunk_demo rebuilds; chunk_other is skipped! */
    {
        struct timespec ts[2];
        clock_gettime(CLOCK_REALTIME, &ts[0]);
        ts[0].tv_sec += 2;
        ts[1] = ts[0];
        fp = fopen(hdr_h, "wb");
        if (fp) { fputs("#define DEMO_BADGE_TXT \"Chunk v2\"\n", fp); fclose(fp); }
        (void)utimensat(AT_FDCWD, hdr_h, ts, 0);

        char *av[] = { "./bin/igni", "build", app_dir, "--wasm", "--out", out_wasm, "--sdk", ".", "--json", NULL };
        int rc = run_cmd_capture(av, out, sizeof(out));
        CHECK(rc == 0 && strstr(out, "\"chunks_built\":1") && strstr(out, "\"chunks_skipped\":1"),
              "editing demo_hdr.h rebuilds ONLY chunk_demo and skips unchanged chunk_other via .d depfile");
    }

    /* 4. --wasm --release runs -Oz and produces a smaller optimized binary */
    {
        char *av[] = { "./bin/igni", "build", app_dir, "--wasm", "--release", "--out", out_wasm, "--sdk", ".", "--verbose", "--json", NULL };
        int rc = run_cmd_capture(av, out, sizeof(out));
        long long rel_wasm_sz = file_size(out_wasm);
        CHECK(rc == 0 && strstr(out, "\"ok\":true") && strstr(out, "\"mode\":\"wasm-release\"") && strstr(out, "\"chunks_built\":2"),
              "igni build --wasm --release builds all chunks and main shell");
        CHECK(strstr(out, "-Oz") != NULL, "igni build --wasm --release compiles with -Oz");
        CHECK(rel_wasm_sz > 0 && rel_wasm_sz < dev_wasm_sz,
              "igni build --wasm --release produces smaller .wasm than -O1 dev build");
    }

    /* 5. Auto-discover <app>/wasm_exports.rsp WITHOUT --exports or --sdk flags (multi-chunk + merge) */
    {
        char rsp_in[320], extra_rsp[320], rel_rsp[380];
        snprintf(rsp_in,    sizeof(rsp_in),    "%s/wasm_exports.rsp", app_dir);
        snprintf(extra_rsp, sizeof(extra_rsp), "%s/extra_exports.rsp", tmpdir);
        snprintf(rel_rsp,   sizeof(rel_rsp),   "%s/build/igni_cache/demoapp/wasm_dev/auto_exports.rsp", app_dir);
        fp = fopen(rsp_in, "wb");
        if (fp) {
            fputs("# Auto-discovered exports\n--export-if-defined=ig_wcag_contrast\n", fp);
            fclose(fp);
        }
        char *av[] = { "./bin/igni", "build", app_dir, "--wasm", "--out", out_wasm, "--json", NULL };
        int rc = run_cmd_capture(av, out, sizeof(out));
        CHECK(rc == 0 && strstr(out, "\"ok\":true") && strstr(out, "\"skipped\":false"),
              "adding <app>/wasm_exports.rsp triggers zero-flag auto-discovery & relink (no --exports, no --sdk)");
        CHECK(wasm_has_export(out_wasm, "ig_wcag_contrast"),
              "auto-discovered wasm_exports.rsp symbol (ig_wcag_contrast) is exported in output .wasm");

        /* Also verify merging explicit --exports alongside auto-discovered wasm_exports.rsp */
        fp = fopen(extra_rsp, "wb");
        if (fp) {
            fputs("ig_sig_i32\n", fp);
            fclose(fp);
        }
        char *av_m[] = { "./bin/igni", "build", app_dir, "--wasm", "--out", out_wasm, "--exports", extra_rsp, "--json", NULL };
        rc = run_cmd_capture(av_m, out, sizeof(out));
        CHECK(rc == 0 && strstr(out, "\"ok\":true"),
              "explicit --exports merges cleanly with auto-discovered wasm_exports.rsp");
        CHECK(wasm_has_export(out_wasm, "ig_wcag_contrast") && wasm_has_export(out_wasm, "ig_sig_i32"),
              "both wasm_exports.rsp and --exports symbols are exported in output .wasm");
        (void)rel_rsp;
    }

    /* 5b. Deleting a chunk source prunes orphaned chunk_*.o / chunk_*.d across wasm_* caches */
    {
        char dev_demo_o[380], dev_demo_d[380], dev_other_o[380], dev_other_d[380];
        char rel_other_o[380], rel_other_d[380];
        snprintf(dev_demo_o,  sizeof(dev_demo_o),  "%s/build/igni_cache/demoapp/wasm_dev/chunk_demo.o",  app_dir);
        snprintf(dev_demo_d,  sizeof(dev_demo_d),  "%s/build/igni_cache/demoapp/wasm_dev/chunk_demo.d",  app_dir);
        snprintf(dev_other_o, sizeof(dev_other_o), "%s/build/igni_cache/demoapp/wasm_dev/chunk_other.o", app_dir);
        snprintf(dev_other_d, sizeof(dev_other_d), "%s/build/igni_cache/demoapp/wasm_dev/chunk_other.d", app_dir);
        snprintf(rel_other_o, sizeof(rel_other_o), "%s/build/igni_cache/demoapp/wasm_rel/chunk_other.o", app_dir);
        snprintf(rel_other_d, sizeof(rel_other_d), "%s/build/igni_cache/demoapp/wasm_rel/chunk_other.d", app_dir);
        CHECK(file_exists(dev_other_o) && file_exists(dev_other_d) &&
              file_exists(rel_other_o) && file_exists(rel_other_d) &&
              file_exists(w_other),
              "chunk_other.{o,d} and chunks/demoapp_other.wasm exist before removal");
        CHECK(unlink(ch_other) == 0, "removed chunks/chunk_other.c");

        char *av_p[] = { "./bin/igni", "build", app_dir, "--wasm", "--out", out_wasm, "--sdk", ".", "--json", NULL };
        int rc = run_cmd_capture(av_p, out, sizeof(out));
        CHECK(rc == 0 && strstr(out, "\"ok\":true"),
              "igni build --wasm succeeds after removing chunks/chunk_other.c");
        CHECK(!file_exists(dev_other_o) && !file_exists(dev_other_d) &&
              !file_exists(rel_other_o) && !file_exists(rel_other_d) &&
              !file_exists(w_other),
              "orphaned chunk_other.{o,d} and chunks/demoapp_other.wasm pruned cleanly");
        CHECK(file_exists(dev_demo_o) && file_exists(dev_demo_d) && file_exists(w_demo),
              "active chunk_demo.{o,d} and chunks/demoapp_demo.wasm preserved");
    }

    /* 6. Single-module app (no chunks/) also auto-discovers <app>/wasm_exports.rsp with zero flags */
    {
        char solo_dir[256], solo_c[320], solo_rsp[320], solo_wasm[320];
        snprintf(solo_dir,  sizeof(solo_dir),  "%s/solo", tmpdir);
        snprintf(solo_c,    sizeof(solo_c),    "%s/main.c", solo_dir);
        snprintf(solo_rsp,  sizeof(solo_rsp),  "%s/wasm_exports.rsp", solo_dir);
        snprintf(solo_wasm, sizeof(solo_wasm), "%s/solo.wasm", solo_dir);
        mkdir(solo_dir, 0755);
        fp = fopen(solo_c, "wb");
        if (fp) {
            fputs("#include <igni/igni.h>\n"
                  "int solo_custom_api(int x) { return x + 7; }\n"
                  "static void on_m(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
                  "    (void)ud; IG_MOUNT(ctx, ig_win_root(ctx, win)) { IG_TEXT(\"Solo\", NULL); }\n"
                  "}\n"
                  "int main(int argc, char **argv) {\n"
                  "    ig_app_desc_t a = { .title = \"Solo\", .default_w = 400.0f, .default_h = 300.0f, .on_mount = on_m };\n"
                  "    return ig_app_run(&a, argc, argv);\n"
                  "}\n", fp);
            fclose(fp);
        }
        fp = fopen(solo_rsp, "wb");
        if (fp) {
            fputs("--export-if-defined=solo_custom_api\n", fp);
            fclose(fp);
        }
        char *av_s[] = { "./bin/igni", "build", solo_dir, "--wasm", "--json", NULL };
        int rc = run_cmd_capture(av_s, out, sizeof(out));
        CHECK(rc == 0 && strstr(out, "\"ok\":true") && file_exists(solo_wasm),
              "single-module igni build --wasm succeeds with zero --exports/--sdk flags");
        CHECK(wasm_has_export(solo_wasm, "solo_custom_api"),
              "single-module app auto-discovers <app>/wasm_exports.rsp and exports solo_custom_api");
    }

    rm_rf_tmp(tmpdir);
}

/* ==================== 6. `igni workbench <app_dir>` Zero-Config Auto-Build ==================== */

static void test_workbench_app_dir_auto_build(void) {
    char out[16384];

    /* 1. Positional <app_dir> with zero --module / --build-cmd passes headless WCAG audit */
    {
        char *av[] = {
            (char *)"./bin/igni", (char *)"workbench", (char *)"examples/workbench_demo",
            (char *)"--size", (char *)"1040x700", (char *)"--audit-json", NULL
        };
        int rc = run_cmd_capture(av, out, sizeof(out));
        CHECK(rc == 0 && strstr(out, "\"ok\":true") != NULL && strstr(out, "\"issue_count\":0") != NULL,
              "igni workbench <app_dir> auto-builds -O0 .so and passes headless WCAG audit");
    }

    /* 2. --watch <app_dir> without --module or --build-cmd also auto-builds cleanly */
    {
        char *av[] = {
            (char *)"./bin/igni", (char *)"workbench", (char *)"--watch", (char *)"examples/workbench_demo",
            (char *)"--size", (char *)"1040x700", (char *)"--audit-json", NULL
        };
        int rc = run_cmd_capture(av, out, sizeof(out));
        CHECK(rc == 0 && strstr(out, "\"ok\":true") != NULL && strstr(out, "\"issue_count\":0") != NULL,
              "igni workbench --watch <app_dir> auto-builds without --build-cmd");
    }

    /* 3. Live ctl reload over `igni workbench <app_dir> --headless --ctl-sock ...` */
    char sock[128];
    snprintf(sock, sizeof(sock), "/tmp/igni-wb-auto-%d.sock", (int)getpid());
    unlink(sock);

    pid_t wb_pid = fork();
    CHECK(wb_pid >= 0, "fork igni workbench <app_dir>");
    if (wb_pid == 0) {
        int dn = open("/dev/null", O_WRONLY);
        if (dn >= 0) { dup2(dn, STDOUT_FILENO); dup2(dn, STDERR_FILENO); close(dn); }
        char *av[] = {
            (char *)"./bin/igni", (char *)"workbench", (char *)"examples/workbench_demo",
            (char *)"--headless", (char *)"--size", (char *)"1040x700",
            (char *)"--ctl-sock", sock, NULL
        };
        execv("./bin/igni", av);
        _exit(127);
    }

    bool ready = false;
    for (int i = 0; i < 100; i++) {
        if (access(sock, F_OK) == 0) {
            char *pav[] = { (char *)"./bin/igni", (char *)"ctl", (char *)"--json", (char *)"--sock", sock, (char *)"ping", NULL };
            if (run_cmd_capture(pav, out, sizeof(out)) == 0 && strstr(out, "\"ok\":true") != NULL) {
                ready = true;
                break;
            }
        }
        struct timespec ts = { 0, 50000000L };
        nanosleep(&ts, NULL);
    }
    CHECK(ready, "igni workbench <app_dir> ctl socket ready");

    if (ready) {
        char *av_st[] = { (char *)"./bin/igni", (char *)"ctl", (char *)"--json", (char *)"--sock", sock, (char *)"workbench-status", NULL };
        int rc = run_cmd_capture(av_st, out, sizeof(out));
        CHECK(rc == 0 && strstr(out, "\"reload_gen\":1") != NULL && strstr(out, "\"has_error\":false") != NULL &&
              strstr(out, "Hot-Reload Demo") != NULL,
              "igni workbench <app_dir> initially auto-builds and loads module (reload_gen:1)");

        char *av_rl[] = { (char *)"./bin/igni", (char *)"ctl", (char *)"--json", (char *)"--sock", sock, (char *)"reload", NULL };
        rc = run_cmd_capture(av_rl, out, sizeof(out));
        CHECK(rc == 0 && strstr(out, "\"ok\":true") != NULL && strstr(out, "\"reload_gen\":2") != NULL,
              "igni ctl reload triggers auto-build and hot-reloads to reload_gen:2");

        char *av_q[] = { (char *)"./bin/igni", (char *)"ctl", (char *)"--json", (char *)"--sock", sock, (char *)"quit", NULL };
        (void)run_cmd_capture(av_q, out, sizeof(out));
    }

    int st = 0;
    for (int i = 0; i < 40; i++) {
        if (waitpid(wb_pid, &st, WNOHANG) == wb_pid) break;
        struct timespec ts = { 0, 25000000L };
        nanosleep(&ts, NULL);
    }
    kill(wb_pid, SIGTERM);
    while (waitpid(wb_pid, &st, 0) < 0 && errno == EINTR) {}
    unlink(sock);
}

int main(void) {
    (void)signal(SIGPIPE, SIG_IGN);
    test_shader_enum_api();
    test_cli_build_and_run();
    test_cli_build_adversarial();
    test_cli_build_wasm_auto_chunks();
    test_workbench_app_dir_auto_build();
    test_workbench_shaders_tab();
    test_vulkan_affine_shader_and_clip();
    printf("test_build_and_transforms: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
