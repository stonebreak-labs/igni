/*
 * tools/igni_build.c — Unified Pure-C11 `igni build` & `igni run` Commands
 *
 * Pure ISO C11 + POSIX (`fork`/`execvp` only — zero `system()`, zero `popen()`,
 * zero Python, zero shell delegation). Compiles cleanly into both dynamic `bin/igni`
 * and static zero-dependency `bin/musl/igni`.
 *
 * Modular layout (every file < 1,000 lines):
 *   - tools/igni_build_common.h   : shared types, path/file helpers, fork/execvp runners
 *   - tools/igni_build_mod_wrap.h : native `ig_app_run()` -> Workbench `.so` linker wrap shim
 *   - tools/igni_build_deps.h     : SDK auto-detection, source/shader discovery, .d depfiles
 *   - tools/igni_build_wasm.h     : WASM chunks, import parser, exports, link & HTTP server
 *   - tools/igni_build.c          : native/mod build orchestration & CLI entrypoints
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE   700
#endif

#include "igni_cmds.h"
#include "igni_toon.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "igni_build_common.h"
#include "igni_build_diag.h"
#include "igni_build_deps.h"
#include "igni_build_wasm.h"

/* ==================== Native / Release / Workbench Module (.so) Build ==================== */

static bool bld_probe_cc_link_flag(const char *cc, bool use_lld, const char *flag, bool run_output) {
    static const char k_src[] = "int main(void){return 0;}\n";
    char out_path[128] = "/dev/null";
    if (run_output) {
        snprintf(out_path, sizeof(out_path), "/tmp/igni_probe_%d", (int)getpid());
        (void)unlink(out_path);
    }

    int in_pfd[2] = { -1, -1 };
    if (pipe(in_pfd) != 0) return false;
    pid_t pid = fork();
    if (pid < 0) {
        close(in_pfd[0]);
        close(in_pfd[1]);
        return false;
    }
    if (pid == 0) {
        close(in_pfd[1]);
        dup2(in_pfd[0], STDIN_FILENO);
        close(in_pfd[0]);
        int dn = open("/dev/null", O_WRONLY);
        if (dn >= 0) {
            dup2(dn, STDOUT_FILENO);
            dup2(dn, STDERR_FILENO);
            close(dn);
        }
        char *av[12];
        int k = 0;
        av[k++] = (char *)cc;
        if (use_lld) av[k++] = (char *)"-fuse-ld=lld";
        if (flag && flag[0]) av[k++] = (char *)flag;
        av[k++] = (char *)"-x";
        av[k++] = (char *)"c";
        av[k++] = (char *)"-";
        av[k++] = (char *)"-o";
        av[k++] = out_path;
        av[k] = NULL;
        execvp(av[0], av);
        _exit(127);
    }
    close(in_pfd[0]);
    {
        ssize_t nw = write(in_pfd[1], k_src, sizeof(k_src) - 1u);
        (void)nw;
    }
    close(in_pfd[1]);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    bool ok = WIFEXITED(st) && WEXITSTATUS(st) == 0;
    if (ok && run_output) {
        char *rav[2] = { out_path, NULL };
        ok = (bld_exec_tool(rav, true, NULL, 0u) == 0);
    }
    if (run_output) (void)unlink(out_path);
    return ok;
}

static const char *bld_selected_native_lib(const bld_opts_t *opts, const bld_sdk_t *sdk,
                                           bool uses_wb) {
    if (opts->release && !uses_wb && sdk->rel_lib_file[0]) return sdk->rel_lib_file;
    return sdk->lib_file[0] ? sdk->lib_file : NULL;
}

static void bld_push_native_release_ldflags(bld_argv_t *cmd, const char *cc, bool use_lld) {
    bld_argv_push(cmd, "-Wl,--gc-sections");
    bld_argv_push(cmd, "-Wl,--as-needed");
    bld_argv_push(cmd, "-Wl,--build-id=none");
    if (use_lld) {
        if (bld_probe_cc_link_flag(cc, true, "-Wl,--fat-lto-objects", false)) {
            bld_argv_push(cmd, "-Wl,--fat-lto-objects");
        }
        bld_argv_push(cmd, "-Wl,--lto-O3");
        if (bld_probe_cc_link_flag(cc, true, "-Wl,--icf=all", false)) {
            bld_argv_push(cmd, "-Wl,--icf=all");
        } else {
            bld_argv_push(cmd, "-Wl,--icf=safe");
        }
        if (bld_probe_cc_link_flag(cc, true, "-Wl,-z,pack-relative-relocs", true)) {
            bld_argv_push(cmd, "-Wl,-z,pack-relative-relocs");
        }
    }
#if defined(__linux__)
    bld_argv_push(cmd, "-Wl,-z,norelro");
#if defined(__x86_64__) || defined(_M_X64)
    bld_argv_push(cmd, "-Wl,-z,noseparate-code");
#endif
#endif
    bld_argv_push(cmd, "-s");
}

static bool bld_native_is_uptodate(const bld_opts_t *opts, const bld_sdk_t *sdk,
                                   const char *proj_dir, const char *sh_inc,
                                   const bld_paths_t *srcs, bool uses_wb,
                                   int64_t max_in_m, const char *out_path) {
    for (size_t i = 0u; i < srcs->count; i++) {
        int64_t m = bld_mtime_ns(srcs->items[i]);
        if (m > max_in_m) max_in_m = m;
    }
    int64_t mh = bld_max_hdr_mtime(proj_dir);
    if (mh > max_in_m) max_in_m = mh;
    if (sh_inc && sh_inc[0] && bld_dir_exists(sh_inc)) {
        int64_t sm = bld_max_hdr_mtime(sh_inc);
        if (sm > max_in_m) max_in_m = sm;
    }
    if (sdk->inc_dir[0]) {
        int64_t sh = bld_max_hdr_mtime(sdk->inc_dir);
        if (sh > max_in_m) max_in_m = sh;
    }
    if (sdk->build_inc[0] && bld_dir_exists(sdk->build_inc)) {
        int64_t bm = bld_max_tree_mtime(sdk->build_inc, ".h", "clang", "gcc", 0);
        if (bm > max_in_m) max_in_m = bm;
    }
    for (size_t i = 0u; i < opts->extra_inc_count; i++) {
        int64_t em = bld_max_hdr_mtime(opts->extra_incs[i]);
        if (em > max_in_m) max_in_m = em;
    }
    if (opts->target == BLD_TARGET_NATIVE) {
        const char *sel_lib = bld_selected_native_lib(opts, sdk, uses_wb);
        if (sel_lib) {
            int64_t ml = bld_mtime_ns(sel_lib);
            if (ml > max_in_m) max_in_m = ml;
        } else if (sdk->core_lib[0] && sdk->native_lib[0]) {
            int64_t mc = bld_mtime_ns(sdk->core_lib);
            int64_t mn = bld_mtime_ns(sdk->native_lib);
            if (mc > max_in_m) max_in_m = mc;
            if (mn > max_in_m) max_in_m = mn;
        }
    }
    if (uses_wb && sdk->wb_ui_obj[0]) {
        int64_t mw = bld_mtime_ns(sdk->wb_ui_obj);
        if (mw > max_in_m) max_in_m = mw;
    }
    int64_t out_m = bld_mtime_ns(out_path);
    return (!opts->force && out_m > 0 && max_in_m > 0 && out_m >= max_in_m);
}

static bool bld_append_native_link_args(bld_argv_t *cmd, const bld_opts_t *opts,
                                        const bld_sdk_t *sdk, bool uses_wb, bool mod_wrapped,
                                        const char *cc, bool use_lld, const char *out_path,
                                        char *err_buf, size_t err_cap) {
    if (opts->target == BLD_TARGET_MOD) {
        if (mod_wrapped) {
            bld_argv_push(cmd, "-Wl,-Bsymbolic-functions");
            bld_argv_push(cmd, "-Wl,--wrap=ig_app_run");
            bld_argv_push(cmd, "-Wl,--wrap=ig_win_root");
        }
        bld_argv_push(cmd, "-o");
        bld_argv_push(cmd, out_path);
        for (size_t i = 0u; i < opts->extra_lib_count; i++) {
            bld_argv_push_fmt(cmd, "-l", opts->extra_libs[i]);
        }
        bld_argv_push(cmd, "-pthread");
        bld_argv_push(cmd, "-lm");
        bld_argv_push(cmd, "-ldl");
        return true;
    }
    if (uses_wb) bld_argv_push(cmd, "-rdynamic");

    const char *sel_lib = bld_selected_native_lib(opts, sdk, uses_wb);
    if (sel_lib || (sdk->native_lib[0] && sdk->core_lib[0])) {
        if (sel_lib) {
            if (uses_wb) bld_argv_push(cmd, "-Wl,--whole-archive");
            bld_argv_push(cmd, sel_lib);
            if (uses_wb) bld_argv_push(cmd, "-Wl,--no-whole-archive");
        } else {
            if (uses_wb) bld_argv_push(cmd, "-Wl,--whole-archive");
            bld_argv_push(cmd, sdk->native_lib);
            bld_argv_push(cmd, sdk->core_lib);
            if (uses_wb) bld_argv_push(cmd, "-Wl,--no-whole-archive");
        }
        static const char *const k_wl_pkgs[7] = {
            "wayland-client", "xkbcommon", "vulkan",
            "freetype2", "harfbuzz", "fontconfig", "libpng"
        };
        (void)bld_pkg_config_append(cmd, "--cflags", k_wl_pkgs, 7u);
        if (opts->release) {
            bld_push_native_release_ldflags(cmd, cc, use_lld);
        } else {
            bld_argv_push(cmd, "-Wl,--gc-sections");
        }
        bld_argv_push(cmd, "-o");
        bld_argv_push(cmd, out_path);
        if (!bld_pkg_config_append(cmd, "--libs", k_wl_pkgs, 7u)) {
            static const char *const k_fb[] = {
                "-lwayland-client", "-lxkbcommon", "-lvulkan",
                "-lharfbuzz", "-lfontconfig", "-lfreetype", "-lpng16"
            };
            for (size_t i = 0u; i < sizeof(k_fb) / sizeof(k_fb[0]); i++) bld_argv_push(cmd, k_fb[i]);
        }
        if (bld_pkg_exists("libjpeg")) {
            const char *p = "libjpeg";
            (void)bld_pkg_config_append(cmd, "--libs", &p, 1u);
        }
        if (bld_pkg_exists("libwebp")) {
            const char *p = "libwebp";
            (void)bld_pkg_config_append(cmd, "--libs", &p, 1u);
        }
        for (size_t i = 0u; i < opts->extra_lib_count; i++) {
            bld_argv_push_fmt(cmd, "-l", opts->extra_libs[i]);
        }
        bld_argv_push(cmd, "-pthread");
        bld_argv_push(cmd, "-lm");
        bld_argv_push(cmd, "-ldl");
        return true;
    }
    if (sdk->from_pkg_config) {
        const char *p = "igni";
        (void)bld_pkg_config_append(cmd, "--cflags", &p, 1u);
        if (opts->release) {
            bld_push_native_release_ldflags(cmd, cc, use_lld);
        } else {
            bld_argv_push(cmd, "-Wl,--gc-sections");
        }
        bld_argv_push(cmd, "-o");
        bld_argv_push(cmd, out_path);
        (void)bld_pkg_config_append(cmd, "--libs", &p, 1u);
        return true;
    }
    snprintf(err_buf, err_cap,
             "libigni.a not found under '%.350s' (run `make` in Igni repo first)", sdk->root);
    return false;
}

static int bld_run_native_build(const bld_opts_t *opts, const bld_sdk_t *sdk,
                                const char *proj_dir, const bld_paths_t *srcs,
                                bool has_sh_dir, const char *build_inc, const char *sh_inc,
                                int64_t max_in_m, double t0, bld_result_t *res) {
    bool uses_wb = bld_project_uses_workbench(proj_dir, srcs);
    if (!bld_check_inrepo_native_sdk_fresh(sdk, opts->target == BLD_TARGET_NATIVE,
                                           opts->release, uses_wb,
                                           res->error, sizeof(res->error))) {
        res->elapsed_ms = bld_now_ms() - t0;
        return 1;
    }
    if (bld_native_is_uptodate(opts, sdk, proj_dir, sh_inc, srcs, uses_wb, max_in_m, res->out_path)) {
        res->ok         = true;
        res->skipped    = true;
        res->elapsed_ms = bld_now_ms() - t0;
        return 0;
    }

    const char *cc = getenv("CC");
    if (!cc || !cc[0]) {
        if (bld_find_in_path("clang", NULL, 0u))    cc = "clang";
        else if (bld_find_in_path("gcc", NULL, 0u)) cc = "gcc";
        else                                        cc = "cc";
    }
    if (!bld_find_in_path(cc, NULL, 0u)) {
        snprintf(res->error, sizeof(res->error), "C compiler '%s' not found on PATH", cc);
        res->elapsed_ms = bld_now_ms() - t0;
        return 1;
    }

    bool is_clang = (strstr(cc, "clang") != NULL);
    bool use_lld  = is_clang && bld_find_in_path("ld.lld", NULL, 0u);

    bld_argv_t cmd;
    memset(&cmd, 0, sizeof(cmd));
    bld_argv_push(&cmd, cc);
    bld_argv_push(&cmd, "-std=c11");
    bld_argv_push(&cmd, "-Wall");
    bld_argv_push(&cmd, "-Wextra");
    if (opts->strict) {
        bld_argv_push(&cmd, "-Werror");
        bld_argv_push(&cmd, "-Wshadow");
        bld_argv_push(&cmd, "-Wstrict-prototypes");
    }
    if (use_lld) bld_argv_push(&cmd, "-fuse-ld=lld");
    if (opts->release) {
        bld_argv_push(&cmd, is_clang ? "-Oz" : "-Os");
        if (is_clang) {
            if (use_lld) bld_argv_push(&cmd, "-flto");
        } else {
            bld_argv_push(&cmd, "-flto=auto");
        }
        bld_argv_push(&cmd, "-ffunction-sections");
        bld_argv_push(&cmd, "-fdata-sections");
        bld_argv_push(&cmd, "-fno-unwind-tables");
        bld_argv_push(&cmd, "-fno-asynchronous-unwind-tables");
        bld_argv_push(&cmd, "-fno-stack-protector");
        bld_argv_push(&cmd, "-fno-plt");
        bld_argv_push(&cmd, "-fno-math-errno");
        bld_argv_push(&cmd, "-fno-trapping-math");
        bld_argv_push(&cmd, "-fmerge-all-constants");
        bld_argv_push(&cmd, "-fomit-frame-pointer");
    } else {
        bld_argv_push(&cmd, "-O0");
        bld_argv_push(&cmd, "-g");
    }
    if (opts->target == BLD_TARGET_MOD) {
        bld_argv_push(&cmd, "-fPIC");
        bld_argv_push(&cmd, "-shared");
        if (opts->depfile && opts->depfile[0]) {
            bld_argv_push(&cmd, "-MMD");
            bld_argv_push(&cmd, "-MF");
            bld_argv_push(&cmd, opts->depfile);
            bld_argv_push(&cmd, "-MT");
            bld_argv_push(&cmd, res->out_path);
        }
#ifdef IGNI_WB_SANITIZED
        bld_argv_push(&cmd, "-O1");
        bld_argv_push(&cmd, "-fsanitize=address,undefined");
        bld_argv_push(&cmd, "-fno-omit-frame-pointer");
#endif
    }

    bld_push_common_incs(&cmd, sdk, opts, proj_dir, has_sh_dir, build_inc, sh_inc);

    char mod_shim_dir[256]  = "";
    char mod_shim_file[320] = "";
    bool mod_wrapped = false;
    if (opts->target == BLD_TARGET_MOD) {
        mod_wrapped = bld_maybe_emit_mod_wrap_shim(srcs, mod_shim_dir, sizeof(mod_shim_dir),
                                                   mod_shim_file, sizeof(mod_shim_file));
    }

    for (size_t i = 0u; i < srcs->count; i++) bld_argv_push(&cmd, srcs->items[i]);
    if (mod_wrapped) {
        bld_argv_push(&cmd, mod_shim_file);
    }
    if (uses_wb) {
        if (sdk->wb_ui_obj[0])      bld_argv_push(&cmd, sdk->wb_ui_obj);
        else if (sdk->wb_ui_src[0]) bld_argv_push(&cmd, sdk->wb_ui_src);
    }

    /* Link into a same-directory temp file and atomically rename() on success so any live
     * Workbench/shell process with res->out_path mmap()'d via dlopen() never SIGSEGVs/SIGBUSes. */
    char tmp_out[BLD_PATH_CAP];
    snprintf(tmp_out, sizeof(tmp_out), "%.980s.tmp.%ld", res->out_path, (long)getpid());
    if (!bld_append_native_link_args(&cmd, opts, sdk, uses_wb, mod_wrapped, cc, use_lld,
                                     tmp_out, res->error, sizeof(res->error))) {
        if (mod_wrapped) bld_cleanup_mod_wrap_shim(mod_shim_dir, mod_shim_file);
        bld_argv_free(&cmd);
        res->elapsed_ms = bld_now_ms() - t0;
        return 1;
    }

    if (opts->verbose) bld_argv_print(&cmd, stderr);
    char *raw_err = (char *)calloc(1u, 65536u);
    int rc = bld_exec_tool(cmd.items, true, raw_err, raw_err ? 65536u : 0u);
    if (mod_wrapped) bld_cleanup_mod_wrap_shim(mod_shim_dir, mod_shim_file);
    res->last_cmd   = cmd;
    res->elapsed_ms = bld_now_ms() - t0;
    if (raw_err && raw_err[0]) {
        bld_parse_compiler_diags(raw_err, res);
        if (opts->verbose) fputs(raw_err, stderr);
    }
    if (rc != 0) {
        unlink(tmp_out);
        if (res->diag_count > 0u) {
            snprintf(res->error, sizeof(res->error), "compile failed (%u diagnostic%s)",
                     res->diag_count, res->diag_count == 1u ? "" : "s");
        } else {
            snprintf(res->error, sizeof(res->error), "compiler exited with status %d%s%.440s",
                     rc, (raw_err && raw_err[0]) ? ": " : "", raw_err ? raw_err : "");
        }
        free(raw_err);
        return rc;
    }
    if (rename(tmp_out, res->out_path) != 0) {
        unlink(tmp_out);
        snprintf(res->error, sizeof(res->error), "atomic rename into '%.450s' failed", res->out_path);
        free(raw_err);
        return 1;
    }
    free(raw_err);
    res->ok = true;
    return 0;
}

static int bld_run_build(const bld_opts_t *opts, bld_result_t *res) {
    memset(res, 0, sizeof(*res));
    double t0 = bld_now_ms();

    char proj_dir[BLD_PATH_CAP];
    bld_paths_t srcs;
    if (!bld_discover_sources(opts->input_path, opts->target,
                              opts->extra_incs, opts->extra_inc_count,
                              proj_dir, sizeof(proj_dir),
                              res->app_name, sizeof(res->app_name), &srcs)) {
        snprintf(res->error, sizeof(res->error),
                 "no C source files found in '%s' (expected main.c, *_mod.c, src/*.c, or a .c file)",
                 opts->input_path ? opts->input_path : ".");
        res->elapsed_ms = bld_now_ms() - t0;
        return 1;
    }

    bld_sdk_t sdk;
    if (!bld_detect_sdk(opts->sdk_override, &sdk)) {
        snprintf(res->error, sizeof(res->error),
                 "could not locate Igni SDK (pass --sdk <dir> or install igni.pc)");
        res->elapsed_ms = bld_now_ms() - t0;
        return 1;
    }

    if (opts->out_path && opts->out_path[0]) {
        snprintf(res->out_path, sizeof(res->out_path), "%s", opts->out_path);
    } else if (opts->target == BLD_TARGET_MOD) {
        snprintf(res->out_path, sizeof(res->out_path), "%.850s/%.120s.so", proj_dir, res->app_name);
    } else if (opts->target == BLD_TARGET_WASM) {
        snprintf(res->out_path, sizeof(res->out_path), "%.850s/%.120s.wasm", proj_dir, res->app_name);
    } else if (opts->release) {
        snprintf(res->out_path, sizeof(res->out_path), "%.850s/%.120s-release", proj_dir, res->app_name);
    } else {
        snprintf(res->out_path, sizeof(res->out_path), "%.850s/%.120s", proj_dir, res->app_name);
    }
    bld_dirname(res->out_path, res->out_dir, sizeof(res->out_dir));
    (void)bld_mkdir_p(res->out_dir);

    bool has_sh_dir = false;
    int64_t max_in_m = -1;
    if (!bld_compile_project_shaders(proj_dir, &sdk, opts, &has_sh_dir, &max_in_m,
                                     &res->shaders_compiled, res->error, sizeof(res->error))) {
        res->elapsed_ms = bld_now_ms() - t0;
        return 1;
    }

    char build_inc[BLD_PATH_CAP], sh_inc[BLD_PATH_CAP];
    snprintf(build_inc, sizeof(build_inc), "%.900s/build", proj_dir);
    snprintf(sh_inc, sizeof(sh_inc), "%.900s/build/shaders", proj_dir);
    if (!has_sh_dir && bld_dir_exists(sh_inc)) has_sh_dir = true;

    if (opts->target == BLD_TARGET_WASM) {
        return bld_run_wasm_build(opts, &sdk, proj_dir, &srcs, has_sh_dir,
                                  build_inc, sh_inc, max_in_m, t0, res);
    }
    return bld_run_native_build(opts, &sdk, proj_dir, &srcs, has_sh_dir,
                                build_inc, sh_inc, max_in_m, t0, res);
}

/* ==================== Result Printing & CLI Entrypoints ==================== */

static const char *bld_mode_name(const bld_opts_t *opts) {
    if (opts->target == BLD_TARGET_MOD)  return "mod";
    if (opts->target == BLD_TARGET_WASM) return opts->release ? "wasm-release" : "wasm";
    return opts->release ? "release" : "native";
}

static void bld_print_result(const bld_opts_t *opts, const bld_result_t *res) {
    ig_toon_cap_t tcap;
    ig_toon_cap_begin(&tcap, !opts->json);
    fputs("{\"ok\":", stdout);
    fputs(res->ok ? "true" : "false", stdout);
    fputs(",\"mode\":", stdout);
    bld_json_str(stdout, bld_mode_name(opts));
    fputs(",\"out\":", stdout);
    bld_json_str(stdout, res->out_path);
    fprintf(stdout, ",\"skipped\":%s,\"shaders_compiled\":%u,\"chunks_built\":%u,\"chunks_skipped\":%u,\"elapsed_ms\":%.2f",
            res->skipped ? "true" : "false", res->shaders_compiled,
            res->chunks_built, res->chunks_skipped, res->elapsed_ms);
    if (opts->json && res->last_cmd.count > 0u) {
        fputs(",\"cmd\":[", stdout);
        for (size_t i = 0u; i < res->last_cmd.count; i++) {
            if (i > 0u) fputc(',', stdout);
            bld_json_str(stdout, res->last_cmd.items[i]);
        }
        fputc(']', stdout);
    }
    if (!res->ok) {
        fputs(",\"error\":", stdout);
        bld_json_str(stdout, res->error);
    }
    if (res->diag_count > 0u) {
        fputs(",\"diagnostics\":[", stdout);
        for (uint32_t i = 0u; i < res->diag_count; i++) {
            const bld_diag_t *d = &res->diags[i];
            if (i > 0u) fputc(',', stdout);
            fputs("{\"file\":", stdout); bld_json_str(stdout, d->file);
            fprintf(stdout, ",\"line\":%u,\"col\":%u,\"severity\":", d->line, d->col);
            bld_json_str(stdout, d->severity);
            fputs(",\"message\":", stdout); bld_json_str(stdout, d->message);
            fputs(",\"hint\":", stdout); bld_json_str(stdout, d->hint);
            fputc('}', stdout);
        }
        fputc(']', stdout);
    }
    fputs("}\n", stdout);
    ig_toon_cap_end(&tcap);
}

static void bld_print_build_help(void) { igni_print_blob_tmpl(18); }
static void bld_print_run_help(void)   { igni_print_blob_tmpl(19); }

static void bld_add_inc(bld_opts_t *opts, const char *dir) {
    if (dir && dir[0] && opts->extra_inc_count < 16u) {
        opts->extra_incs[opts->extra_inc_count++] = dir;
    }
}

static void bld_add_lib(bld_opts_t *opts, const char *lib) {
    if (lib && lib[0] && opts->extra_lib_count < 16u) {
        opts->extra_libs[opts->extra_lib_count++] = lib;
    }
}

int igni_cmd_build(int argc, char **argv) {
    bld_opts_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.port = 8080;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            bld_print_build_help();
            return 0;
        } else if (strcmp(argv[i], "--release") == 0) {
            opts.release = true;
        } else if (strcmp(argv[i], "--strict") == 0) {
            opts.strict = true;
        } else if (strcmp(argv[i], "--mod") == 0) {
            opts.target = BLD_TARGET_MOD;
        } else if (strcmp(argv[i], "--wasm") == 0) {
            opts.target = BLD_TARGET_WASM;
        } else if ((strcmp(argv[i], "--out") == 0 || strcmp(argv[i], "-o") == 0) && i + 1 < argc) {
            opts.out_path = argv[++i];
        } else if (strcmp(argv[i], "--sdk") == 0 && i + 1 < argc) {
            opts.sdk_override = argv[++i];
        } else if ((strcmp(argv[i], "--include") == 0 || strcmp(argv[i], "-I") == 0) && i + 1 < argc) {
            bld_add_inc(&opts, argv[++i]);
        } else if (strncmp(argv[i], "-I", 2u) == 0 && argv[i][2]) {
            bld_add_inc(&opts, argv[i] + 2);
        } else if (strcmp(argv[i], "-l") == 0 && i + 1 < argc) {
            bld_add_lib(&opts, argv[++i]);
        } else if (strncmp(argv[i], "-l", 2u) == 0 && argv[i][2]) {
            bld_add_lib(&opts, argv[i] + 2);
        } else if (strcmp(argv[i], "--exports") == 0 && i + 1 < argc) {
            opts.exports_file = argv[++i];
        } else if (strcmp(argv[i], "--depfile") == 0 && i + 1 < argc) {
            opts.depfile = argv[++i];
        } else if (strcmp(argv[i], "--force") == 0 || strcmp(argv[i], "-f") == 0) {
            opts.force = true;
        } else if (strcmp(argv[i], "--verbose") == 0 || strcmp(argv[i], "-v") == 0) {
            opts.verbose = true;
        } else if (strcmp(argv[i], "--json") == 0) {
            opts.json = true;
        } else if (argv[i][0] != '-' && !opts.input_path) {
            opts.input_path = argv[i];
        } else {
            fprintf(stderr, "igni build: unknown option '%s'\n", argv[i]);
            return 2;
        }
    }

    bld_result_t res;
    int rc = bld_run_build(&opts, &res);
    bld_print_result(&opts, &res);
    bld_argv_free(&res.last_cmd);
    return rc;
}

int igni_cmd_run(int argc, char **argv) {
    bld_opts_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.port = 8080;

    int app_start = argc;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--") == 0) {
            app_start = i + 1;
            break;
        }
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            bld_print_run_help();
            return 0;
        } else if (strcmp(argv[i], "--release") == 0) {
            opts.release = true;
        } else if (strcmp(argv[i], "--wasm") == 0) {
            opts.target = BLD_TARGET_WASM;
        } else if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            opts.port = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--serve-once") == 0) {
            opts.serve_once = true;
        } else if ((strcmp(argv[i], "--out") == 0 || strcmp(argv[i], "-o") == 0) && i + 1 < argc) {
            opts.out_path = argv[++i];
        } else if (strcmp(argv[i], "--sdk") == 0 && i + 1 < argc) {
            opts.sdk_override = argv[++i];
        } else if ((strcmp(argv[i], "--include") == 0 || strcmp(argv[i], "-I") == 0) && i + 1 < argc) {
            bld_add_inc(&opts, argv[++i]);
        } else if (strncmp(argv[i], "-I", 2u) == 0 && argv[i][2]) {
            bld_add_inc(&opts, argv[i] + 2);
        } else if (strcmp(argv[i], "--force") == 0 || strcmp(argv[i], "-f") == 0) {
            opts.force = true;
        } else if (strcmp(argv[i], "--verbose") == 0 || strcmp(argv[i], "-v") == 0) {
            opts.verbose = true;
        } else if (argv[i][0] != '-' && !opts.input_path) {
            opts.input_path = argv[i];
        } else {
            fprintf(stderr, "igni run: unknown option '%s' (pass app arguments after `--`)\n", argv[i]);
            return 2;
        }
    }

    bld_result_t res;
    int rc = bld_run_build(&opts, &res);
    if (rc != 0 || !res.ok) {
        fprintf(stderr, "igni run: %s\n", res.error);
        bld_argv_free(&res.last_cmd);
        return rc != 0 ? rc : 1;
    }
    if (opts.verbose && !res.skipped) {
        fprintf(stderr, "[igni run] built %s in %.1f ms\n", res.out_path, res.elapsed_ms);
    }
    bld_argv_free(&res.last_cmd);

    if (opts.target == BLD_TARGET_WASM) {
        return bld_serve_wasm(res.out_dir, opts.port, opts.serve_once);
    }

    int n_app = (app_start < argc) ? (argc - app_start) : 0;
    char **run_av = (char **)malloc((size_t)(n_app + 2) * sizeof(char *));
    if (!run_av) return 1;
    run_av[0] = res.out_path;
    for (int i = 0; i < n_app; i++) run_av[1 + i] = argv[app_start + i];
    run_av[1 + n_app] = NULL;

    pid_t pid = fork();
    if (pid < 0) {
        free(run_av);
        fprintf(stderr, "igni run: fork() failed\n");
        return 1;
    }
    if (pid == 0) {
        execv(res.out_path, run_av);
        fprintf(stderr, "igni run: failed to exec '%s': %s\n", res.out_path, strerror(errno));
        _exit(127);
    }
    free(run_av);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    if (WIFEXITED(st)) return WEXITSTATUS(st);
    if (WIFSIGNALED(st)) return 128 + WTERMSIG(st);
    return 1;
}
