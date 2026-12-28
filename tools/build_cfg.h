/*
 * tools/build_cfg.h — Toolchain, Architecture & pkg-config Auto-Discovery
 *
 * Probed once at startup and cached in ig_bcfg_t (zero repeated subshell forks).
 */
#ifndef IG_BUILD_CFG_H
#define IG_BUILD_CFG_H

#include "build_engine.h"

#define IG_CORE_SHARD_COUNT 8

static const char *const k_core_shards[IG_CORE_SHARD_COUNT] = {
    "src/core/ig_core_u0.c", "src/core/ig_core_u1.c",
    "src/core/ig_core_u2.c", "src/core/ig_core_u3.c",
    "src/core/ig_core_u4.c", "src/core/ig_core_u5.c",
    "src/core/ig_core_u6.c", "src/core/ig_core_u7.c"
};

typedef struct {
    char cc[128];
    char cc_tag[64];
    char clang[128];
    char gcc[128];
    char musl_cc[128];
    char opt[128];
    char cflags[256];
    char prefix[256];
    char destdir[256];
    char wasm_ld[256];
    char wasm_opt[256];
    char glslc[128];
    char spirv_opt[128];
    char wl_scanner[128];
    char wl_proto_dir[256];
    char igni_cli_bin[256];
    char version[64];
    char arch[64];
    bool is_arm64;
    bool is_x86_64;
    bool has_clang;
    bool has_lld;
    bool has_clang_fatlto;
    bool has_rel_lld;
    bool has_rel_icf;
    bool has_rel_outline;
    bool has_rel_relr;
    bool rel_probed;
    bool has_glslc;
    bool has_musl;
    bool musl_has_oz;
    bool musl_probed;
    bool cc_is_clang;
    bool cc_explicit;

    /* Cached pkg-config flags */
    char wl_cflags[1024];
    char wl_libs[1024];
    char wl_nopng_cflags[1024];
    char wl_nopng_libs[1024];
    char wl_server_cflags[512];
    char wl_server_libs[512];
    char fc_cflags[512];
    char fc_libs[512];
    char png_cflags[512];
    char png_libs[512];
    char img_opt_cflags[512];
    char img_opt_libs[512];
    char dev_ld_flag[64];
} ig_bcfg_t;

static const char *cfg_basename(const char *path) {
    const char *sl = strrchr(path, '/');
    return sl ? sl + 1 : path;
}

static bool cfg_cc_probe(const char *cc, const char *extra_flags, const char *code) {
    be_vec_t v = {0};
    be_vec_push(&v, cc);
    be_vec_push(&v, "-x");
    be_vec_push(&v, "c");
    be_vec_push(&v, "-");
    be_vec_push_words(&v, extra_flags);
    be_vec_push(&v, "-o");
    be_vec_push(&v, "/dev/null");

    int in_p[2];
    if (pipe(in_p) != 0) { be_vec_free(&v); return false; }
    pid_t pid = fork();
    if (pid < 0) { close(in_p[0]); close(in_p[1]); be_vec_free(&v); return false; }
    if (pid == 0) {
        close(in_p[1]);
        dup2(in_p[0], STDIN_FILENO);
        close(in_p[0]);
        int dn = open("/dev/null", O_WRONLY);
        if (dn >= 0) { dup2(dn, STDOUT_FILENO); dup2(dn, STDERR_FILENO); close(dn); }
        execvp(v.items[0], v.items);
        _exit(127);
    }
    close(in_p[0]);
    ssize_t wr = write(in_p[1], code, strlen(code));
    (void)wr;
    close(in_p[1]);
    int st = 0;
    waitpid(pid, &st, 0);
    be_vec_free(&v);
    return WIFEXITED(st) && WEXITSTATUS(st) == 0;
}

static void cfg_pkg_flag(const char *flag, const char *pkgs, char *out, size_t cap) {
    out[0] = '\0';
    be_vec_t v = {0};
    be_vec_push(&v, "pkg-config");
    be_vec_push(&v, flag);
    be_vec_push_words(&v, pkgs);
    be_capture_argv(v.items, out, cap);
    be_vec_free(&v);
}

static bool cfg_pkg_exists(const char *pkg) {
    char *av[4] = { (char *)"pkg-config", (char *)"--exists", (char *)pkg, NULL };
    return be_capture_argv(av, NULL, 0u) == 0;
}

static void cfg_read_version(char *out, size_t cap) {
    snprintf(out, cap, "0.5.0");
    FILE *fp = fopen("include/igni/core/ig_version.h", "rb");
    if (!fp) return;
    int maj = 0, min = 5, pat = 0;
    char line[256];
    while (fgets(line, sizeof(line), fp)) {
        int val = 0;
        if (sscanf(line, " #define IGNI_VERSION_MAJOR %d", &val) == 1) maj = val;
        else if (sscanf(line, " #define IGNI_VERSION_MINOR %d", &val) == 1) min = val;
        else if (sscanf(line, " #define IGNI_VERSION_PATCH %d", &val) == 1) pat = val;
    }
    fclose(fp);
    snprintf(out, cap, "%d.%d.%d", maj, min, pat);
}

static void cfg_init(ig_bcfg_t *c) {
    memset(c, 0, sizeof(*c));
    cfg_read_version(c->version, sizeof(c->version));

    char *uname_av[3] = { (char *)"uname", (char *)"-m", NULL };
    if (be_capture_argv(uname_av, c->arch, sizeof(c->arch)) != 0) snprintf(c->arch, sizeof(c->arch), "x86_64");
    c->is_arm64  = (strcmp(c->arch, "aarch64") == 0 || strcmp(c->arch, "arm64") == 0);
    c->is_x86_64 = (strcmp(c->arch, "x86_64") == 0  || strcmp(c->arch, "amd64") == 0);

    const char *e_clang = getenv("CLANG");
    snprintf(c->clang, sizeof(c->clang), "%s", (e_clang && e_clang[0]) ? e_clang : "clang");
    snprintf(c->gcc, sizeof(c->gcc), "gcc");
    const char *e_musl = getenv("MUSL_CC");
    snprintf(c->musl_cc, sizeof(c->musl_cc), "%s", (e_musl && e_musl[0]) ? e_musl : "musl-gcc");
    const char *e_glslc = getenv("GLSLC");
    snprintf(c->glslc, sizeof(c->glslc), "%s", (e_glslc && e_glslc[0]) ? e_glslc : "glslc");
    const char *e_wls = getenv("WAYLAND_SCANNER");
    snprintf(c->wl_scanner, sizeof(c->wl_scanner), "%s", (e_wls && e_wls[0]) ? e_wls : "wayland-scanner");
    const char *e_pfx = getenv("PREFIX");
    snprintf(c->prefix, sizeof(c->prefix), "%s", (e_pfx && e_pfx[0]) ? e_pfx : "/usr/local");
    const char *e_dst = getenv("DESTDIR");
    if (e_dst && e_dst[0]) snprintf(c->destdir, sizeof(c->destdir), "%s", e_dst);
    const char *e_cf = getenv("CFLAGS");
    if (e_cf && e_cf[0]) snprintf(c->cflags, sizeof(c->cflags), "%s", e_cf);
    const char *e_cli = getenv("IGNI_CLI_BIN");
    if (e_cli && e_cli[0]) snprintf(c->igni_cli_bin, sizeof(c->igni_cli_bin), "%s", e_cli);

    c->has_clang = be_has_cmd(c->clang);
    c->has_glslc = be_has_cmd(c->glslc);
    c->has_musl  = be_has_cmd(c->musl_cc);
    if (be_has_cmd("spirv-opt")) snprintf(c->spirv_opt, sizeof(c->spirv_opt), "spirv-opt");

    /* Default dev CC: Clang (fast C11 + LLD) with automatic GCC fallback */
    const char *e_cc = getenv("CC");
    if (e_cc && e_cc[0]) {
        c->cc_explicit = true;
        snprintf(c->cc, sizeof(c->cc), "%s", e_cc);
    } else if (c->has_clang) {
        snprintf(c->cc, sizeof(c->cc), "%s", c->clang);
    } else {
        snprintf(c->cc, sizeof(c->cc), "gcc");
    }
    snprintf(c->cc_tag, sizeof(c->cc_tag), "%s", cfg_basename(c->cc));
    c->cc_is_clang = (strstr(c->cc_tag, "clang") != NULL);

    /* Default dev OPT: -O0 -g for sub-2s cold / ~0.3s incremental dev loops */
    const char *e_opt = getenv("OPT");
    snprintf(c->opt, sizeof(c->opt), "%s", (e_opt && e_opt[0]) ? e_opt : "-O0 -g");

    /* Fast linker: clang + ld.lld on Linux needs zero probe fork */
    if (c->cc_is_clang && be_has_cmd("ld.lld")) {
        c->has_lld = true;
        snprintf(c->dev_ld_flag, sizeof(c->dev_ld_flag), "-fuse-ld=lld");
    }

    /* wasm-ld & wasm-opt discovery */
    const char *e_wld = getenv("WASM_LD");
    if (e_wld && e_wld[0]) {
        snprintf(c->wasm_ld, sizeof(c->wasm_ld), "%s", e_wld);
    } else if (be_has_cmd("wasm-ld")) {
        snprintf(c->wasm_ld, sizeof(c->wasm_ld), "wasm-ld");
    } else if (be_has_cmd("rustc")) {
        char sysroot[512];
        char *av[4] = { (char *)"rustc", (char *)"--print", (char *)"sysroot", NULL };
        if (be_capture_argv(av, sysroot, sizeof(sysroot)) == 0) {
            char rlld[768];
            snprintf(rlld, sizeof(rlld), "%s/lib/rustlib/x86_64-unknown-linux-gnu/bin/rust-lld", sysroot);
            if (be_file_exists(rlld)) snprintf(c->wasm_ld, sizeof(c->wasm_ld), "%s -flavor wasm", rlld);
        }
    }
    if (be_has_cmd("wasm-opt")) {
        snprintf(c->wasm_opt, sizeof(c->wasm_opt), "wasm-opt");
    } else {
        const char *home = getenv("HOME");
        if (home) {
            char cand[512];
            snprintf(cand, sizeof(cand), "%s/.local/bin/wasm-opt", home);
            if (be_file_exists(cand)) snprintf(c->wasm_opt, sizeof(c->wasm_opt), "%s", cand);
        }
    }

    /* Wayland protocol dir & pkg-config flags (cached once) */
    char *wp_av[4] = { (char *)"pkg-config", (char *)"--variable=pkgdatadir", (char *)"wayland-protocols", NULL };
    if (be_capture_argv(wp_av, c->wl_proto_dir, sizeof(c->wl_proto_dir)) != 0 || !c->wl_proto_dir[0]) {
        snprintf(c->wl_proto_dir, sizeof(c->wl_proto_dir), "/usr/share/wayland-protocols");
    }

    const char *wl_pkgs = "wayland-client xkbcommon vulkan freetype2 harfbuzz fontconfig libpng";
    const char *wl_nopng = "wayland-client xkbcommon vulkan freetype2 harfbuzz fontconfig";
    cfg_pkg_flag("--cflags", wl_pkgs,  c->wl_cflags,       sizeof(c->wl_cflags));
    cfg_pkg_flag("--libs",   wl_pkgs,  c->wl_libs,         sizeof(c->wl_libs));
    cfg_pkg_flag("--cflags", wl_nopng, c->wl_nopng_cflags, sizeof(c->wl_nopng_cflags));
    cfg_pkg_flag("--libs",   wl_nopng, c->wl_nopng_libs,   sizeof(c->wl_nopng_libs));
    cfg_pkg_flag("--cflags", "wayland-server", c->wl_server_cflags, sizeof(c->wl_server_cflags));
    cfg_pkg_flag("--libs",   "wayland-server", c->wl_server_libs,   sizeof(c->wl_server_libs));
    cfg_pkg_flag("--cflags", "fontconfig",     c->fc_cflags,        sizeof(c->fc_cflags));
    cfg_pkg_flag("--libs",   "fontconfig",     c->fc_libs,          sizeof(c->fc_libs));
    cfg_pkg_flag("--cflags", "libpng",         c->png_cflags,       sizeof(c->png_cflags));
    cfg_pkg_flag("--libs",   "libpng",         c->png_libs,         sizeof(c->png_libs));

    /* Optional JPEG / WebP decoders */
    if (cfg_pkg_exists("libjpeg")) {
        char cf[256], lf[256];
        cfg_pkg_flag("--cflags", "libjpeg", cf, sizeof(cf));
        cfg_pkg_flag("--libs",   "libjpeg", lf, sizeof(lf));
        strncat(c->img_opt_cflags, " -DIG_IMAGE_HAS_JPEG ", sizeof(c->img_opt_cflags) - strlen(c->img_opt_cflags) - 1u);
        strncat(c->img_opt_cflags, cf, sizeof(c->img_opt_cflags) - strlen(c->img_opt_cflags) - 1u);
        strncat(c->img_opt_libs, " ", sizeof(c->img_opt_libs) - strlen(c->img_opt_libs) - 1u);
        strncat(c->img_opt_libs, lf, sizeof(c->img_opt_libs) - strlen(c->img_opt_libs) - 1u);
    }
    if (cfg_pkg_exists("libwebp")) {
        char cf[256], lf[256];
        cfg_pkg_flag("--cflags", "libwebp", cf, sizeof(cf));
        cfg_pkg_flag("--libs",   "libwebp", lf, sizeof(lf));
        strncat(c->img_opt_cflags, " -DIG_IMAGE_HAS_WEBP ", sizeof(c->img_opt_cflags) - strlen(c->img_opt_cflags) - 1u);
        strncat(c->img_opt_cflags, cf, sizeof(c->img_opt_cflags) - strlen(c->img_opt_cflags) - 1u);
        strncat(c->img_opt_libs, " ", sizeof(c->img_opt_libs) - strlen(c->img_opt_libs) - 1u);
        strncat(c->img_opt_libs, lf, sizeof(c->img_opt_libs) - strlen(c->img_opt_libs) - 1u);
    }
}

static void cfg_push_strict_c11(be_vec_t *v) {
    be_vec_push(v, "-std=c11");
    be_vec_push(v, "-Wall");
    be_vec_push(v, "-Wextra");
    be_vec_push(v, "-Werror");
    be_vec_push(v, "-Wshadow");
    be_vec_push(v, "-Wstrict-prototypes");
}

static void cfg_push_native_inc(const ig_bcfg_t *c, be_vec_t *v, bool no_png) {
    be_vec_push(v, "-Iinclude");
    be_vec_push(v, "-Iinclude/igni/core");
    be_vec_push(v, "-Iinclude/igni/backends/vulkan");
    be_vec_push(v, "-Iinclude/igni/backends/wayland");
    be_vec_push(v, "-Ibuild");
    be_vec_push(v, "-Ibuild/protocols");
    be_vec_push_words(v, no_png ? c->wl_nopng_cflags : c->wl_cflags);
}

static void cfg_push_wl_libs(const ig_bcfg_t *c, be_vec_t *v, bool no_png) {
    be_vec_push_words(v, no_png ? c->wl_nopng_libs : c->wl_libs);
    if (!no_png) be_vec_push_words(v, c->img_opt_libs);
    be_vec_push(v, "-lm");
    be_vec_push(v, "-ldl");
}

static void cfg_push_wasm_flags(be_vec_t *v, bool lto, bool pic) {
    be_vec_push(v, "--target=wasm32");
    cfg_push_strict_c11(v);
    be_vec_push(v, "-Oz");
    be_vec_push(v, "-mbulk-memory");
    be_vec_push(v, "-msign-ext");
    be_vec_push(v, "-mnontrapping-fptoint");
    be_vec_push(v, "-mmutable-globals");
    be_vec_push(v, "-msimd128");
    be_vec_push(v, "-ffunction-sections");
    be_vec_push(v, "-fdata-sections");
    be_vec_push(v, "-fmerge-all-constants");
    be_vec_push(v, "-nostdlib");
    be_vec_push(v, "-fno-builtin-powf");
    be_vec_push(v, "-fno-builtin-exp2f");
    be_vec_push(v, "-fno-builtin-bcmp");
    be_vec_push(v, "-Isrc/backends/wasm/wasm_libc");
    be_vec_push(v, "-Iinclude");
    be_vec_push(v, "-Iinclude/igni/core");
    if (lto) be_vec_push(v, "-flto");
    if (pic) {
        be_vec_push(v, "-fPIC");
        be_vec_push(v, "-fvisibility=hidden");
        be_vec_push(v, "-Ibuild");
    }
}

static void cfg_ensure_release_probes(ig_bcfg_t *c) {
    if (c->rel_probed) return;
    c->rel_probed = true;
    if (!c->has_clang) return;
    c->has_clang_fatlto = cfg_cc_probe(c->clang, "-Oz -flto -ffat-lto-objects -c", "int f(void){return 0;}\n");
    c->has_rel_lld      = cfg_cc_probe(c->clang, "-flto -fuse-ld=lld", "int main(void){return 0;}\n");
    if (c->has_rel_lld) {
        c->has_rel_icf     = cfg_cc_probe(c->clang, "-flto -fuse-ld=lld -Wl,--icf=safe", "int main(void){return 0;}\n");
        c->has_rel_outline = cfg_cc_probe(c->clang, "-Oz -flto -fuse-ld=lld -mllvm -enable-machine-outliner -Wl,-mllvm,-enable-machine-outliner", "int main(void){return 0;}\n");
    }
    c->has_rel_relr = cfg_cc_probe(c->clang, c->has_rel_lld ? "-fuse-ld=lld -Wl,-z,pack-relative-relocs" : "-Wl,-z,pack-relative-relocs", "int main(void){return 0;}\n");
}

static void cfg_ensure_musl_probes(ig_bcfg_t *c) {
    if (c->musl_probed) return;
    c->musl_probed = true;
    if (c->has_musl) c->musl_has_oz = cfg_cc_probe(c->musl_cc, "-Oz", "int main(void){return 0;}\n");
}

static void cfg_push_page_ldflag(const ig_bcfg_t *c, be_vec_t *v) {
    if (c->is_arm64) be_vec_push(v, "-Wl,-z,max-page-size=65536");
    else if (c->is_x86_64) be_vec_push(v, "-Wl,-z,noseparate-code");
}

#endif /* IG_BUILD_CFG_H */
