/*
 * tools/igni_build_deps.h — SDK Auto-Detection, Source/Shader Discovery & .d Depfiles
 *
 * Included by tools/igni_build.c after tools/igni_build_common.h.
 */
#ifndef IGNI_BUILD_DEPS_H
#define IGNI_BUILD_DEPS_H

/* ==================== SDK Auto-Detection ==================== */

static bool bld_try_sdk_dir(const char *dir, bld_sdk_t *sdk) {
    if (!dir || !dir[0]) return false;
    char hdr[BLD_PATH_CAP];
    snprintf(hdr, sizeof(hdr), "%.900s/include/igni/igni.h", dir);
    if (!bld_file_exists(hdr)) return false;

    memset(sdk, 0, sizeof(*sdk));
    snprintf(sdk->root, sizeof(sdk->root), "%s", dir);
    snprintf(sdk->inc_dir, sizeof(sdk->inc_dir), "%.900s/include", dir);

    char cand[BLD_PATH_CAP];
    snprintf(cand, sizeof(cand), "%.900s/build", dir);
    if (bld_dir_exists(cand)) snprintf(sdk->build_inc, sizeof(sdk->build_inc), "%s", cand);

    snprintf(cand, sizeof(cand), "%.900s/build/libigni.a", dir);
    if (bld_file_exists(cand)) {
        snprintf(sdk->lib_file, sizeof(sdk->lib_file), "%s", cand);
    } else {
        snprintf(cand, sizeof(cand), "%.900s/lib/libigni.a", dir);
        if (bld_file_exists(cand)) {
            snprintf(sdk->lib_file, sizeof(sdk->lib_file), "%s", cand);
        } else {
            char c_lib[BLD_PATH_CAP], n_lib[BLD_PATH_CAP];
            snprintf(c_lib, sizeof(c_lib), "%.900s/build/libigni_core.a", dir);
            snprintf(n_lib, sizeof(n_lib), "%.900s/build/libigni_native.a", dir);
            if (bld_file_exists(c_lib) && bld_file_exists(n_lib)) {
                snprintf(sdk->core_lib, sizeof(sdk->core_lib), "%s", c_lib);
                snprintf(sdk->native_lib, sizeof(sdk->native_lib), "%s", n_lib);
            }
        }
    }

    snprintf(cand, sizeof(cand), "%.900s/build/libigni_release.a", dir);
    if (bld_file_exists(cand)) {
        snprintf(sdk->rel_lib_file, sizeof(sdk->rel_lib_file), "%s", cand);
    } else {
        snprintf(cand, sizeof(cand), "%.900s/lib/libigni_release.a", dir);
        if (bld_file_exists(cand)) {
            snprintf(sdk->rel_lib_file, sizeof(sdk->rel_lib_file), "%s", cand);
        }
    }

    static const char *const k_wb_objs[4] = {
        "build/ig_workbench_ui.o",
        "build/clang/tools/ig_workbench_ui.o",
        "build/gcc/tools/ig_workbench_ui.o",
        "lib/ig_workbench_ui.o"
    };
    for (int i = 0; i < 4; i++) {
        snprintf(cand, sizeof(cand), "%.850s/%s", dir, k_wb_objs[i]);
        if (bld_file_exists(cand)) { snprintf(sdk->wb_ui_obj, sizeof(sdk->wb_ui_obj), "%s", cand); break; }
    }
    snprintf(cand, sizeof(cand), "%.850s/src/workbench/ig_workbench_ui.c", dir);
    if (bld_file_exists(cand)) snprintf(sdk->wb_ui_src, sizeof(sdk->wb_ui_src), "%s", cand);

    /* Locate non-LTO WASM SDK objects & LTO WASM objects + optional PIC archives */
    static const char *const k_dev_dirs[2] = { "build/wasm/sdk", "share/igni/wasm" };
    for (int i = 0; i < 2; i++) {
        snprintf(cand, sizeof(cand), "%.800s/%s/wasm_core_unity.o", dir, k_dev_dirs[i]);
        if (bld_file_exists(cand)) {
            snprintf(sdk->wasm_dev_dir, sizeof(sdk->wasm_dev_dir), "%.800s/%s", dir, k_dev_dirs[i]);
            snprintf(cand, sizeof(cand), "%.850s/libigni_wasm_pic.a", sdk->wasm_dev_dir);
            if (bld_file_exists(cand)) snprintf(sdk->wasm_dev_pic, sizeof(sdk->wasm_dev_pic), "%s", cand);
            break;
        }
    }
    snprintf(cand, sizeof(cand), "%.800s/build/wasm/wasm_core_unity.o", dir);
    if (bld_file_exists(cand)) {
        snprintf(sdk->wasm_lto_dir, sizeof(sdk->wasm_lto_dir), "%.800s/build/wasm", dir);
        snprintf(cand, sizeof(cand), "%.850s/libigni_wasm_pic.a", sdk->wasm_lto_dir);
        if (bld_file_exists(cand)) snprintf(sdk->wasm_lto_pic, sizeof(sdk->wasm_lto_pic), "%s", cand);
    }

    snprintf(cand, sizeof(cand), "%.850s/src/backends/wasm/wasm_libc/stdint.h", dir);
    if (bld_file_exists(cand)) {
        snprintf(sdk->wasm_libc_inc, sizeof(sdk->wasm_libc_inc), "%.850s/src/backends/wasm/wasm_libc", dir);
    } else {
        snprintf(cand, sizeof(cand), "%.850s/share/igni/wasm/wasm_libc/stdint.h", dir);
        if (bld_file_exists(cand)) {
            snprintf(sdk->wasm_libc_inc, sizeof(sdk->wasm_libc_inc), "%.850s/share/igni/wasm/wasm_libc", dir);
        }
    }
    snprintf(cand, sizeof(cand), "%.850s/site/igni_host.js", dir);
    if (bld_file_exists(cand)) {
        snprintf(sdk->wasm_host_js, sizeof(sdk->wasm_host_js), "%s", cand);
    } else {
        snprintf(cand, sizeof(cand), "%.850s/share/igni/wasm/igni_host.js", dir);
        if (bld_file_exists(cand)) snprintf(sdk->wasm_host_js, sizeof(sdk->wasm_host_js), "%s", cand);
    }
    snprintf(cand, sizeof(cand), "%.850s/shaders/webgpu", dir);
    if (bld_dir_exists(cand)) {
        snprintf(sdk->wasm_shaders_dir, sizeof(sdk->wasm_shaders_dir), "%.850s/shaders", dir);
    } else {
        snprintf(cand, sizeof(cand), "%.850s/share/igni/wasm/shaders/webgpu", dir);
        if (bld_dir_exists(cand)) snprintf(sdk->wasm_shaders_dir, sizeof(sdk->wasm_shaders_dir), "%.850s/share/igni/wasm/shaders", dir);
    }
    return true;
}

static bool bld_detect_sdk(const char *override, bld_sdk_t *sdk) {
    if (override && override[0]) {
        return bld_try_sdk_dir(override, sdk);
    }
    /* 1. Walk up from /proc/self/exe (bin/igni or bin/musl/igni) */
    char exe[BLD_PATH_CAP];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1u);
    if (n > 0) {
        exe[n] = '\0';
        for (int up = 0; up < 4; up++) {
            char *sl = strrchr(exe, '/');
            if (!sl || sl == exe) break;
            *sl = '\0';
            if (bld_try_sdk_dir(exe, sdk)) return true;
        }
    }
    /* 2. Walk up from current working directory */
    char cwd[BLD_PATH_CAP];
    if (getcwd(cwd, sizeof(cwd)) != NULL) {
        char probe[BLD_PATH_CAP];
        snprintf(probe, sizeof(probe), "%s", cwd);
        for (int up = 0; up < 5; up++) {
            if (bld_try_sdk_dir(probe, sdk)) return true;
            char *sl = strrchr(probe, '/');
            if (!sl || sl == probe) break;
            *sl = '\0';
        }
    }
    /* 3. Fallback to pkg-config igni */
    if (bld_pkg_exists("igni")) {
        char pfx[BLD_PATH_CAP];
        char *av[4] = { (char *)"pkg-config", (char *)"--variable=prefix", (char *)"igni", NULL };
        if (bld_exec_capture(av, pfx, sizeof(pfx)) == 0) {
            size_t len = strlen(pfx);
            while (len > 0u && isspace((unsigned char)pfx[len - 1u])) pfx[--len] = '\0';
            if (bld_try_sdk_dir(pfx, sdk)) {
                sdk->from_pkg_config = true;
                return true;
            }
        }
        memset(sdk, 0, sizeof(*sdk));
        sdk->from_pkg_config = true;
        return true;
    }
    return false;
}

/* ==================== Project Source, Mtime & SDK Freshness ==================== */

static int bld_cmp_path(const void *a, const void *b) {
    return strcmp((const char *)a, (const char *)b);
}

static void bld_scan_ext(const char *dir, const char *ext, bool skip_tests, bld_paths_t *out) {
    DIR *dp = opendir(dir);
    if (!dp) return;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (de->d_name[0] == '.') continue;
        if (!bld_has_ext(de->d_name, ext)) continue;
        if (skip_tests && strstr(de->d_name, "_test.c") != NULL) continue;
        if (out->count >= BLD_MAX_SRCS) break;
        int n = snprintf(out->items[out->count], BLD_PATH_CAP, "%s/%s", dir, de->d_name);
        if (n > 0 && (size_t)n < BLD_PATH_CAP && bld_file_exists(out->items[out->count])) {
            out->count++;
        }
    }
    closedir(dp);
    if (out->count > 1u) {
        qsort(out->items, out->count, BLD_PATH_CAP, bld_cmp_path);
    }
}

static int64_t bld_max_ext_mtime(const char *dir, const char *ext) {
    int64_t best = -1;
    DIR *dp = opendir(dir);
    if (!dp) return best;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (de->d_name[0] == '.' || !bld_has_ext(de->d_name, ext)) continue;
        char full[BLD_PATH_CAP];
        int n = snprintf(full, sizeof(full), "%s/%s", dir, de->d_name);
        if (n > 0 && (size_t)n < sizeof(full)) {
            int64_t m = bld_mtime_ns(full);
            if (m > best) best = m;
        }
    }
    closedir(dp);
    return best;
}

static int64_t bld_max_tree_mtime(const char *dir, const char *ext,
                                  const char *skip1, const char *skip2, int depth) {
    if (!dir || !dir[0] || depth > 8) return -1;
    int64_t best = -1;
    DIR *dp = opendir(dir);
    if (!dp) return best;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (de->d_name[0] == '.') continue;
        char full[BLD_PATH_CAP];
        int n = snprintf(full, sizeof(full), "%s/%s", dir, de->d_name);
        if (n <= 0 || (size_t)n >= sizeof(full)) continue;
        struct stat st;
        if (stat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if ((skip1 && strcmp(de->d_name, skip1) == 0) ||
                (skip2 && strcmp(de->d_name, skip2) == 0)) continue;
            int64_t sub = bld_max_tree_mtime(full, ext, skip1, skip2, depth + 1);
            if (sub > best) best = sub;
        } else if (S_ISREG(st.st_mode) && bld_has_ext(de->d_name, ext)) {
            int64_t m = (int64_t)st.st_mtim.tv_sec * 1000000000LL + (int64_t)st.st_mtim.tv_nsec;
            if (m > best) best = m;
        }
    }
    closedir(dp);
    return best;
}

static int64_t bld_max_hdr_mtime(const char *dir) {
    return bld_max_tree_mtime(dir, ".h", "build", "bin", 0);
}

static bool bld_check_inrepo_native_sdk_fresh(const bld_sdk_t *sdk, bool is_native,
                                              bool is_release, bool uses_wb,
                                              char *err_buf, size_t err_cap) {
    if (!sdk || !sdk->root[0]) return true;
    char core_src_dir[BLD_PATH_CAP], be_src_dir[BLD_PATH_CAP], inc_igni_dir[BLD_PATH_CAP];
    snprintf(core_src_dir, sizeof(core_src_dir), "%.900s/src/core", sdk->root);
    snprintf(be_src_dir,   sizeof(be_src_dir),   "%.900s/src/backends", sdk->root);
    snprintf(inc_igni_dir, sizeof(inc_igni_dir), "%.900s/include/igni", sdk->root);
    if (!bld_dir_exists(core_src_dir) || !bld_dir_exists(be_src_dir)) return true;

    int64_t core_hdr_newest = bld_max_tree_mtime(inc_igni_dir, ".h", "backends", "workbench", 0);
    int64_t all_hdr_newest  = bld_max_tree_mtime(inc_igni_dir, ".h", "wasm", "workbench", 0);

    if (is_native) {
        int64_t core_newest = core_hdr_newest;
        int64_t m = bld_max_ext_mtime(core_src_dir, ".c");
        if (m > core_newest) core_newest = m;
        m = bld_max_ext_mtime(core_src_dir, ".h");
        if (m > core_newest) core_newest = m;

        int64_t be_newest = all_hdr_newest;
        m = bld_max_tree_mtime(be_src_dir, ".c", "wasm", NULL, 0);
        if (m > be_newest) be_newest = m;
        m = bld_max_tree_mtime(be_src_dir, ".h", "wasm", NULL, 0);
        if (m > be_newest) be_newest = m;

        int64_t all_newest = core_newest > be_newest ? core_newest : be_newest;
        if (is_release && !uses_wb && sdk->rel_lib_file[0]) {
            int64_t lib_m = bld_mtime_ns(sdk->rel_lib_file);
            if (all_newest > 0 && lib_m < all_newest) {
                snprintf(err_buf, err_cap,
                         "in-repo build/libigni_release.a is stale — run 'make build/libigni_release.a' first");
                return false;
            }
        } else if (sdk->lib_file[0]) {
            int64_t lib_m = bld_mtime_ns(sdk->lib_file);
            if (all_newest > 0 && lib_m < all_newest) {
                snprintf(err_buf, err_cap,
                         "in-repo build/libigni.a is stale — run 'make build/libigni.a' first");
                return false;
            }
        } else if (sdk->core_lib[0] && sdk->native_lib[0]) {
            int64_t cm = bld_mtime_ns(sdk->core_lib);
            int64_t nm = bld_mtime_ns(sdk->native_lib);
            if ((core_newest > 0 && cm < core_newest) || (be_newest > 0 && nm < be_newest)) {
                snprintf(err_buf, err_cap,
                         "in-repo build/libigni.a is stale — run 'make build/libigni.a' first");
                return false;
            }
        }
    }

    if (uses_wb && sdk->wb_ui_obj[0]) {
        char wb_src_dir[BLD_PATH_CAP], wb_inc_dir[BLD_PATH_CAP];
        snprintf(wb_src_dir, sizeof(wb_src_dir), "%.900s/src/workbench", sdk->root);
        snprintf(wb_inc_dir, sizeof(wb_inc_dir), "%.900s/include/igni/workbench", sdk->root);
        int64_t wb_newest = core_hdr_newest;
        int64_t m = bld_max_ext_mtime(wb_inc_dir, ".h");
        if (m > wb_newest) wb_newest = m;
        m = bld_max_ext_mtime(wb_src_dir, ".c");
        if (m > wb_newest) wb_newest = m;
        m = bld_max_ext_mtime(wb_src_dir, ".h");
        if (m > wb_newest) wb_newest = m;
        int64_t wb_m = bld_mtime_ns(sdk->wb_ui_obj);
        if (wb_newest > 0 && wb_m < wb_newest) {
            snprintf(err_buf, err_cap,
                     "in-repo ig_workbench_ui.o is stale — run 'make bin/igni' first");
            return false;
        }
    }
    return true;
}

static bool bld_check_inrepo_wasm_sdk_fresh(const bld_sdk_t *sdk, const char *wasm_obj_dir,
                                            char *err_buf, size_t err_cap) {
    if (!sdk || !sdk->root[0] || !wasm_obj_dir || !wasm_obj_dir[0]) return true;
    char core_src_dir[BLD_PATH_CAP], wasm_src_dir[BLD_PATH_CAP];
    snprintf(core_src_dir, sizeof(core_src_dir), "%.900s/src/core", sdk->root);
    snprintf(wasm_src_dir, sizeof(wasm_src_dir), "%.900s/src/backends/wasm", sdk->root);
    if (!bld_dir_exists(core_src_dir) || !bld_dir_exists(wasm_src_dir)) return true;

    char core_inc_dir[BLD_PATH_CAP], wasm_inc_dir[BLD_PATH_CAP];
    snprintf(core_inc_dir, sizeof(core_inc_dir), "%.900s/include/igni/core", sdk->root);
    snprintf(wasm_inc_dir, sizeof(wasm_inc_dir), "%.900s/include/igni/backends/wasm", sdk->root);

    int64_t hdr_newest = bld_max_ext_mtime(core_inc_dir, ".h");
    int64_t core_newest = hdr_newest;
    int64_t m = bld_max_ext_mtime(core_src_dir, ".c");
    if (m > core_newest) core_newest = m;
    char core_base_c[BLD_PATH_CAP], ig_wasm_c[BLD_PATH_CAP];
    snprintf(core_base_c, sizeof(core_base_c), "%.900s/wasm_core_base.c", wasm_src_dir);
    snprintf(ig_wasm_c,   sizeof(ig_wasm_c),   "%.900s/ig_wasm.c",        wasm_src_dir);
    m = bld_mtime_ns(core_base_c);
    if (m > core_newest) core_newest = m;

    int64_t be_newest = hdr_newest;
    m = bld_max_ext_mtime(wasm_inc_dir, ".h");
    if (m > be_newest) be_newest = m;
    m = bld_mtime_ns(ig_wasm_c);
    if (m > be_newest) be_newest = m;
    m = bld_max_ext_mtime(wasm_src_dir, ".h");
    if (m > be_newest) be_newest = m;

    char core_obj[BLD_PATH_CAP], opt_obj[BLD_PATH_CAP], be_obj[BLD_PATH_CAP];
    snprintf(core_obj, sizeof(core_obj), "%.900s/wasm_core_unity.o", wasm_obj_dir);
    snprintf(opt_obj,  sizeof(opt_obj),  "%.900s/wasm_opt_unity.o",  wasm_obj_dir);
    snprintf(be_obj,   sizeof(be_obj),   "%.900s/wasm_backend.o",    wasm_obj_dir);
    int64_t core_m = bld_mtime_ns(core_obj);
    int64_t opt_m  = bld_mtime_ns(opt_obj);
    int64_t be_m   = bld_mtime_ns(be_obj);
    int64_t latest_core = (opt_m > core_m) ? opt_m : core_m;
    if (core_m <= 0 || opt_m <= 0 || be_m <= 0 ||
        (core_newest > 0 && latest_core < core_newest) ||
        (be_newest > 0 && be_m < be_newest)) {
        snprintf(err_buf, err_cap,
                 "in-repo WASM SDK objects are stale — run 'make wasm-sdk-objs' first");
        return false;
    }
    return true;
}

static bool bld_dir_headers_contain(const char *dir, const char *needle) {
    DIR *dp = opendir(dir);
    if (!dp) return false;
    struct dirent *de;
    bool hit = false;
    while (!hit && (de = readdir(dp)) != NULL) {
        if (de->d_name[0] == '.' || !bld_has_ext(de->d_name, ".h")) continue;
        char full[BLD_PATH_CAP];
        int n = snprintf(full, sizeof(full), "%s/%s", dir, de->d_name);
        if (n > 0 && (size_t)n < sizeof(full) && bld_file_contains(full, needle)) hit = true;
    }
    closedir(dp);
    return hit;
}

static bool bld_project_uses_workbench(const char *proj_dir, const bld_paths_t *srcs) {
    static const char *const k_inc = "igni/workbench/ig_workbench.h";
    for (size_t i = 0u; i < srcs->count; i++) {
        if (bld_file_contains(srcs->items[i], k_inc)) return true;
    }
    if (bld_dir_headers_contain(proj_dir, k_inc)) return true;
    char sd[BLD_PATH_CAP];
    snprintf(sd, sizeof(sd), "%.900s/src", proj_dir);
    return bld_dir_exists(sd) && bld_dir_headers_contain(sd, k_inc);
}

#include "igni_build_mod_wrap.h"

static bool bld_path_in_tree(const char *path, const char *root) {
    size_t rl = strlen(root);
    if (rl == 0u || strncmp(path, root, rl) != 0) return false;
    return path[rl] == '/' || path[rl] == '\0';
}

static bool bld_seen_has_or_add(char (*seen)[PATH_MAX], size_t *count, size_t cap, const char *rp) {
    for (size_t i = 0u; i < *count; i++) {
        if (strcmp(seen[i], rp) == 0) return true;
    }
    if (*count < cap) {
        snprintf(seen[(*count)++], PATH_MAX, "%s", rp);
    }
    return false;
}

static bool bld_path_in_any_tree(const char *rp, const char *proj_real,
                                 char (*inc_reals)[PATH_MAX], size_t inc_n) {
    if (bld_path_in_tree(rp, proj_real)) return true;
    for (size_t i = 0u; i < inc_n; i++) {
        if (inc_reals[i][0] && bld_path_in_tree(rp, inc_reals[i])) return true;
    }
    return false;
}

static void bld_try_add_tu(const char *cand, const char *proj_real,
                           char (*inc_reals)[PATH_MAX], size_t inc_n,
                           char (*seen_src)[PATH_MAX], size_t *seen_src_n,
                           char (*queue)[PATH_MAX], size_t *qn,
                           char (*seen_q)[PATH_MAX], size_t *seen_q_n,
                           bld_paths_t *srcs) {
    if (!cand || !cand[0] || srcs->count >= BLD_MAX_SRCS) return;
    if (!bld_file_exists(cand) || strstr(cand, "_test.c") != NULL) return;
    char rp[PATH_MAX];
    if (!realpath(cand, rp) || !bld_path_in_any_tree(rp, proj_real, inc_reals, inc_n)) return;
    if (bld_seen_has_or_add(seen_src, seen_src_n, BLD_MAX_SRCS, rp)) return;
    if (bld_has_ext(rp, "_mod.c") || bld_src_has_ident(rp, "ig_workbench_entry")) return;
    bool has_main = false, ta = false;
    bld_detect_main_arity(rp, &has_main, &ta);
    if (has_main) return;
    snprintf(srcs->items[srcs->count++], BLD_PATH_CAP, "%.1023s", rp);
    if (*qn < 256u && !bld_seen_has_or_add(seen_q, seen_q_n, 256u, rp)) {
        snprintf(queue[(*qn)++], PATH_MAX, "%s", rp);
    }
}

static void bld_discover_include_tus(const char *proj_dir,
                                     const char *const *extra_incs, size_t extra_inc_count,
                                     bld_paths_t *srcs) {
    if (!proj_dir || !proj_dir[0] || !srcs || srcs->count == 0u) return;
    char proj_real[PATH_MAX];
    if (!realpath(proj_dir, proj_real)) return;

    char (*inc_reals)[PATH_MAX] = (char (*)[PATH_MAX])calloc(16u, PATH_MAX);
    size_t inc_n = 0u;
    if (inc_reals) {
        for (size_t i = 0u; i < extra_inc_count && inc_n < 16u; i++) {
            if (extra_incs[i] && extra_incs[i][0] && realpath(extra_incs[i], inc_reals[inc_n])) {
                inc_n++;
            }
        }
    }

    char (*queue)[PATH_MAX]    = (char (*)[PATH_MAX])calloc(256u, PATH_MAX);
    char (*seen_q)[PATH_MAX]   = (char (*)[PATH_MAX])calloc(256u, PATH_MAX);
    char (*seen_src)[PATH_MAX] = (char (*)[PATH_MAX])calloc(BLD_MAX_SRCS, PATH_MAX);
    if (!queue || !seen_q || !seen_src) {
        free(inc_reals); free(queue); free(seen_q); free(seen_src);
        return;
    }

    size_t qn = 0u, seen_q_n = 0u, seen_src_n = 0u;
    size_t seed_count = srcs->count;
    for (size_t i = 0u; i < srcs->count; i++) {
        char rp[PATH_MAX];
        if (realpath(srcs->items[i], rp)) {
            (void)bld_seen_has_or_add(seen_src, &seen_src_n, BLD_MAX_SRCS, rp);
            if (qn < 256u && !bld_seen_has_or_add(seen_q, &seen_q_n, 256u, rp)) {
                snprintf(queue[qn++], PATH_MAX, "%s", rp);
            }
        }
    }

    char inc_prefix[PATH_MAX];
    snprintf(inc_prefix, sizeof(inc_prefix), "%.4000s/include/", proj_real);
    size_t inc_plen = strlen(inc_prefix);

    for (size_t qi = 0u; qi < qn; qi++) {
        FILE *fp = fopen(queue[qi], "r");
        if (!fp) continue;
        char cur_dir[PATH_MAX];
        bld_dirname(queue[qi], cur_dir, sizeof(cur_dir));
        char line[1024];
        while (fgets(line, sizeof(line), fp)) {
            const char *p = line;
            while (*p == ' ' || *p == '\t') p++;
            if (*p != '#') continue;
            p++;
            while (*p == ' ' || *p == '\t') p++;
            if (strncmp(p, "include", 7u) != 0) continue;
            p += 7;
            while (*p == ' ' || *p == '\t') p++;
            if (*p != '"') continue;
            p++;
            const char *e = strchr(p, '"');
            if (!e || e == p || (size_t)(e - p) >= 256u) continue;
            char rel[256];
            memcpy(rel, p, (size_t)(e - p));
            rel[e - p] = '\0';

            const char *bases[20];
            size_t nb = 0u;
            char b_src[PATH_MAX], b_inc[PATH_MAX];
            snprintf(b_src, sizeof(b_src), "%.4000s/src", proj_real);
            snprintf(b_inc, sizeof(b_inc), "%.4000s/include", proj_real);
            bases[nb++] = cur_dir;
            bases[nb++] = proj_real;
            bases[nb++] = b_src;
            bases[nb++] = b_inc;
            for (size_t ii = 0u; ii < inc_n && nb < 20u; ii++) bases[nb++] = inc_reals[ii];

            char hrp[PATH_MAX] = "";
            for (size_t bi = 0u; bi < nb; bi++) {
                char cand[PATH_MAX];
                int wn = snprintf(cand, sizeof(cand), "%.3800s/%.255s", bases[bi], rel);
                if (wn > 0 && (size_t)wn < sizeof(cand) && bld_file_exists(cand)) {
                    if (realpath(cand, hrp) && bld_path_in_any_tree(hrp, proj_real, inc_reals, inc_n)) break;
                    hrp[0] = '\0';
                }
            }
            if (!hrp[0]) continue;
            if (qn < 256u && !bld_seen_has_or_add(seen_q, &seen_q_n, 256u, hrp)) {
                snprintf(queue[qn++], PATH_MAX, "%s", hrp);
            }
            size_t hl = strlen(hrp);
            if (hl > 2u && strcmp(hrp + hl - 2u, ".h") == 0) {
                char c_cand[PATH_MAX];
                snprintf(c_cand, sizeof(c_cand), "%.*s.c", (int)(hl - 2u), hrp);
                bld_try_add_tu(c_cand, proj_real, inc_reals, inc_n, seen_src, &seen_src_n,
                               queue, &qn, seen_q, &seen_q_n, srcs);
                if (strncmp(hrp, inc_prefix, inc_plen) == 0) {
                    const char *sub = hrp + inc_plen;
                    size_t sl = strlen(sub);
                    if (sl > 2u) {
                        snprintf(c_cand, sizeof(c_cand), "%.3800s/src/%.*s.c",
                                 proj_real, (int)(sl - 2u), sub);
                        bld_try_add_tu(c_cand, proj_real, inc_reals, inc_n, seen_src, &seen_src_n,
                                       queue, &qn, seen_q, &seen_q_n, srcs);
                    }
                }
            }
        }
        fclose(fp);
    }

    if (srcs->count > seed_count + 1u) {
        qsort(srcs->items[seed_count], srcs->count - seed_count, BLD_PATH_CAP, bld_cmp_path);
    }
    free(inc_reals);
    free(queue);
    free(seen_q);
    free(seen_src);
}

static bool bld_discover_sources(const char *input, bld_target_t target,
                                 const char *const *extra_incs, size_t extra_inc_count,
                                 char *proj_dir, size_t proj_cap,
                                 char *app_name, size_t name_cap, bld_paths_t *srcs) {
    srcs->count = 0u;
    const char *in = (input && input[0]) ? input : ".";
    if (bld_file_exists(in) && bld_has_ext(in, ".c")) {
        bld_dirname(in, proj_dir, proj_cap);
        bld_derive_name(in, app_name, name_cap);
        snprintf(srcs->items[srcs->count++], BLD_PATH_CAP, "%s", in);
        bld_discover_include_tus(proj_dir, extra_incs, extra_inc_count, srcs);
        return true;
    }
    if (!bld_dir_exists(in)) return false;
    snprintf(proj_dir, proj_cap, "%s", in);
    size_t pl = strlen(proj_dir);
    while (pl > 1u && proj_dir[pl - 1u] == '/') proj_dir[--pl] = '\0';
    bld_derive_name(proj_dir, app_name, name_cap);

    bool found_mod_entry = false;
    if (target == BLD_TARGET_MOD) {
        bld_paths_t all_c;
        all_c.count = 0u;
        bld_scan_ext(proj_dir, ".c", true, &all_c);
        for (size_t i = 0u; i < all_c.count && srcs->count == 0u; i++) {
            if (bld_has_ext(all_c.items[i], "_mod.c")) {
                memcpy(srcs->items[srcs->count++], all_c.items[i], BLD_PATH_CAP);
                found_mod_entry = true;
            }
        }
        for (size_t i = 0u; i < all_c.count && srcs->count == 0u; i++) {
            if (bld_file_contains(all_c.items[i], "ig_workbench_entry")) {
                memcpy(srcs->items[srcs->count++], all_c.items[i], BLD_PATH_CAP);
                found_mod_entry = true;
            }
        }
    }
    if (srcs->count == 0u) {
        char main_c[BLD_PATH_CAP];
        snprintf(main_c, sizeof(main_c), "%.1000s/main.c", proj_dir);
        if (bld_file_exists(main_c)) {
            snprintf(srcs->items[srcs->count++], BLD_PATH_CAP, "%s", main_c);
            if (target == BLD_TARGET_MOD && !found_mod_entry) {
                bld_paths_t sibs;
                sibs.count = 0u;
                bld_scan_ext(proj_dir, ".c", true, &sibs);
                for (size_t i = 0u; i < sibs.count && srcs->count < BLD_MAX_SRCS; i++) {
                    if (strcmp(sibs.items[i], main_c) == 0) continue;
                    if (bld_has_ext(sibs.items[i], "_mod.c")) continue;
                    if (bld_src_has_ident(sibs.items[i], "ig_workbench_entry")) continue;
                    bool has_main = false, ta = false;
                    bld_detect_main_arity(sibs.items[i], &has_main, &ta);
                    if (has_main) continue;
                    memcpy(srcs->items[srcs->count++], sibs.items[i], BLD_PATH_CAP);
                }
            }
        }
    }
    char src_dir[BLD_PATH_CAP];
    snprintf(src_dir, sizeof(src_dir), "%.1000s/src", proj_dir);
    if (bld_dir_exists(src_dir)) {
        bld_scan_ext(src_dir, ".c", true, srcs);
    }
    if (srcs->count == 0u) {
        bld_scan_ext(proj_dir, ".c", true, srcs);
    }
    if (srcs->count > 0u) {
        bld_discover_include_tus(proj_dir, extra_incs, extra_inc_count, srcs);
    }
    return srcs->count > 0u;
}

/* ==================== Built-In Single-Source Shader Auto-Compile ==================== */

static bool bld_compile_project_shaders(const char *proj_dir, const bld_sdk_t *sdk,
                                        const bld_opts_t *opts,
                                        bool *has_shader_dir, int64_t *max_hdr_m,
                                        uint32_t *compiled_out, char *err_buf, size_t err_cap) {
    *has_shader_dir = false;
    *compiled_out   = 0u;
    bld_paths_t frags;
    frags.count = 0u;
    char sh_dir[BLD_PATH_CAP];
    snprintf(sh_dir, sizeof(sh_dir), "%.1000s/shaders", proj_dir);
    if (bld_dir_exists(sh_dir)) bld_scan_ext(sh_dir, ".frag", false, &frags);
    size_t sh_dir_count = frags.count;
    bld_scan_ext(proj_dir, ".frag", false, &frags);
    if (frags.count == 0u) return true;

    char out_dir[BLD_PATH_CAP];
    snprintf(out_dir, sizeof(out_dir), "%.1000s/build/shaders", proj_dir);
    bool have_glslc = (opts->target != BLD_TARGET_WASM) && bld_find_in_path("glslc", NULL, 0u);
    bool in_sdk = false;
    if (sdk->build_inc[0]) {
        char rp[PATH_MAX], rs[PATH_MAX];
        if (realpath(proj_dir, rp) && realpath(sdk->root, rs)) {
            size_t sl = strlen(rs);
            if (strncmp(rp, rs, sl) == 0 && (rp[sl] == '/' || rp[sl] == '\0')) in_sdk = true;
        }
    }

    for (size_t i = 0u; i < frags.count; i++) {
        const char *frag = frags.items[i];
        const char *base = strrchr(frag, '/');
        base = base ? base + 1 : frag;
        char stem[128];
        snprintf(stem, sizeof(stem), "%s", base);
        char *dot = strrchr(stem, '.');
        if (dot) *dot = '\0';

        char out_h[BLD_PATH_CAP];
        bool is_local_frag = (i >= sh_dir_count);
        if (is_local_frag) {
            char sib_h[BLD_PATH_CAP];
            snprintf(sib_h, sizeof(sib_h), "%.880s/%.110s_shader.h", proj_dir, stem);
            if (bld_file_exists(sib_h)) snprintf(out_h, sizeof(out_h), "%s", sib_h);
            else snprintf(out_h, sizeof(out_h), "%.880s/%.120s.h", out_dir, stem);
        } else {
            snprintf(out_h, sizeof(out_h), "%.880s/%.120s.h", out_dir, stem);
        }

        int64_t mf = bld_mtime_ns(frag);
        int64_t mh = bld_mtime_ns(out_h);
        if (in_sdk && !opts->force && mh <= 0 && sdk->build_inc[0]) {
            char sdk_h[BLD_PATH_CAP];
            snprintf(sdk_h, sizeof(sdk_h), "%.880s/shaders/%.120s.h", sdk->build_inc, stem);
            int64_t msh = bld_mtime_ns(sdk_h);
            bool sdk_need_spv = have_glslc && msh > 0 && bld_file_contains(sdk_h, "Vulkan SPIR-V skipped");
            if (!sdk_need_spv && msh >= mf && msh > 0) {
                if (msh > *max_hdr_m) *max_hdr_m = msh;
                continue;
            }
        }

        if (!*has_shader_dir) {
            if (!bld_mkdir_p(out_dir)) {
                snprintf(err_buf, err_cap, "failed to create shader output dir: %.400s", out_dir);
                return false;
            }
            *has_shader_dir = true;
        }

        char pfx[128];
        bld_sanitize_ident(stem, pfx, sizeof(pfx));

        bool need_spv_upgrade = have_glslc && mh > 0 && bld_file_contains(out_h, "Vulkan SPIR-V skipped");
        if (!opts->force && !need_spv_upgrade && mh >= mf && mh > 0) {
            if (mh > *max_hdr_m) *max_hdr_m = mh;
            continue;
        }

        bool wasm_from_glsl = bld_file_contains(frag, "@igni: wasm-from-glsl");
        if (opts->verbose) {
            fprintf(stderr, "[igni build] shader compile %s -> %s (prefix=%s%s%s)\n",
                    frag, out_h, pfx,
                    wasm_from_glsl ? ", --wasm-from-glsl" : "",
                    have_glslc ? "" : ", --no-spv");
        }

        char *av[12];
        int ac = 0;
        av[ac++] = (char *)"igni";
        av[ac++] = (char *)"compile";
        av[ac++] = (char *)frag;
        av[ac++] = (char *)"--out";
        av[ac++] = out_h;
        av[ac++] = (char *)"--prefix";
        av[ac++] = pfx;
        if (wasm_from_glsl) av[ac++] = (char *)"--wasm-from-glsl";
        if (!have_glslc)    av[ac++] = (char *)"--no-spv";
        av[ac] = NULL;

        int saved_out = -1;
        if (opts->json) {
            fflush(stdout);
            saved_out = dup(STDOUT_FILENO);
            int dn = open("/dev/null", O_WRONLY);
            if (dn >= 0) { dup2(dn, STDOUT_FILENO); close(dn); }
        }
        int rc = igni_cmd_shader(ac, av);
        if (saved_out >= 0) {
            fflush(stdout);
            dup2(saved_out, STDOUT_FILENO);
            close(saved_out);
        }
        if (rc != 0) {
            snprintf(err_buf, err_cap, "shader check/compile failed for %s", frag);
            return false;
        }
        (*compiled_out)++;
        int64_t nh = bld_mtime_ns(out_h);
        if (nh > *max_hdr_m) *max_hdr_m = nh;
    }
    return true;
}

/* ==================== Incremental .d Depfile Parser ==================== */

static bool bld_depfile_uptodate(const char *dep_path, const char *obj_path) {
    int64_t om = bld_mtime_ns(obj_path);
    if (om <= 0) return false;
    size_t len = 0u;
    uint8_t *raw = bld_read_file_all(dep_path, 2u * 1024u * 1024u, &len);
    if (!raw) return false;

    const char *p = (const char *)raw;
    const char *end = p + len;
    while (p < end) {
        if (*p == '\\' && p + 1 < end) { p += 2; continue; }
        if (*p == ':') { p++; break; }
        p++;
    }
    if (p >= end) { free(raw); return false; }

    bool ok = true;
    char tok[BLD_PATH_CAP];
    while (p < end && ok) {
        while (p < end) {
            if (*p == '\\' && p + 1 < end && (p[1] == '\n' || (p[1] == '\r' && p + 2 < end && p[2] == '\n'))) {
                p += (p[1] == '\r') ? 3 : 2;
            } else if (isspace((unsigned char)*p)) {
                p++;
            } else {
                break;
            }
        }
        if (p >= end) break;
        size_t n = 0u;
        while (p < end && !isspace((unsigned char)*p)) {
            if (*p == '\\' && p + 1 < end && (p[1] == '\n' || p[1] == '\r')) break;
            if (*p == '\\' && p + 1 < end && (p[1] == ' ' || p[1] == '#' || p[1] == '\\')) p++;
            else if (*p == '$' && p + 1 < end && p[1] == '$') p++;
            if (n + 1u < sizeof(tok)) tok[n++] = *p;
            p++;
        }
        tok[n] = '\0';
        if (n > 0u) {
            int64_t dm = bld_mtime_ns(tok);
            if (dm < 0 || dm > om) ok = false;
        }
    }
    free(raw);
    return ok;
}

#endif /* IGNI_BUILD_DEPS_H */
