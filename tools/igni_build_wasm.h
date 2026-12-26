/*
 * tools/igni_build_wasm.h — Freestanding WASM Build, Auto-Chunks, Exports & HTTP Server
 *
 * Included by tools/igni_build.c after tools/igni_build_deps.h.
 */
#ifndef IGNI_BUILD_WASM_H
#define IGNI_BUILD_WASM_H

/* ==================== Symbol List & WASM Import Section Parser ==================== */

typedef struct {
    char **items;
    size_t count;
    size_t cap;
} bld_symlist_t;

static void bld_symlist_free(bld_symlist_t *sl) {
    for (size_t i = 0u; i < sl->count; i++) free(sl->items[i]);
    free(sl->items);
    sl->items = NULL;
    sl->count = sl->cap = 0u;
}

static bool bld_symlist_add(bld_symlist_t *sl, const char *s, size_t n) {
    if (!s || n == 0u) return true;
    for (size_t i = 0u; i < sl->count; i++) {
        if (strlen(sl->items[i]) == n && memcmp(sl->items[i], s, n) == 0) return true;
    }
    if (sl->count >= sl->cap) {
        size_t nc = sl->cap ? sl->cap * 2u : 64u;
        char **ni = (char **)realloc(sl->items, nc * sizeof(char *));
        if (!ni) return false;
        sl->items = ni;
        sl->cap   = nc;
    }
    char *cp = (char *)malloc(n + 1u);
    if (!cp) return false;
    memcpy(cp, s, n);
    cp[n] = '\0';
    sl->items[sl->count++] = cp;
    return true;
}

static int bld_cmp_cstr_ptr(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static bool bld_wasm_uleb(const uint8_t *b, size_t len, size_t *pos, uint32_t *out) {
    uint32_t v = 0u;
    unsigned sh = 0u;
    while (*pos < len && sh < 35u) {
        uint8_t x = b[(*pos)++];
        if (sh == 28u && (x & 0xF0u) != 0u) return false;
        v |= (uint32_t)(x & 0x7fu) << sh;
        if ((x & 0x80u) == 0u) { *out = v; return true; }
        sh += 7u;
    }
    return false;
}

static bool bld_wasm_skip_limits(const uint8_t *b, size_t len, size_t *pos) {
    if (*pos >= len) return false;
    uint8_t fl = b[(*pos)++];
    uint32_t d = 0u;
    if (!bld_wasm_uleb(b, len, pos, &d)) return false;
    return ((fl & 1u) == 0u) || bld_wasm_uleb(b, len, pos, &d);
}

static bool bld_is_js_host_sym(const char *s, size_t n) {
    if (n >= 11u && memcmp(s, "ig_wasm_js_", 11u) == 0) return true;
    if (n >= 10u && memcmp(s, "ig_studio_", 10u) == 0)  return true;
    static const char *const k_skip[] = {
        "memory", "__indirect_function_table", "__stack_pointer",
        "__memory_base", "__table_base",
        "ig_wasm_sinf", "ig_wasm_cosf", "ig_wasm_atan2f", "ig_wasm_expf", "ig_wasm_powf"
    };
    for (size_t i = 0u; i < sizeof(k_skip) / sizeof(k_skip[0]); i++) {
        if (strlen(k_skip[i]) == n && memcmp(s, k_skip[i], n) == 0) return true;
    }
    return false;
}

static bool bld_wasm_parse_imports(const char *wasm_path, bld_symlist_t *syms) {
    size_t len = 0u;
    uint8_t *buf = bld_read_file_all(wasm_path, 32u * 1024u * 1024u, &len);
    if (!buf || len < 8u || memcmp(buf, "\0asm\1\0\0\0", 8u) != 0) {
        free(buf);
        return false;
    }
    size_t pos = 8u;
    bool ok = true;
    while (pos < len && ok) {
        uint8_t sec_id = buf[pos++];
        uint32_t sec_sz = 0u;
        if (!bld_wasm_uleb(buf, len, &pos, &sec_sz) || sec_sz > len - pos) { ok = false; break; }
        size_t sec_end = pos + (size_t)sec_sz;
        if (sec_id == 2u) {
            uint32_t cnt = 0u;
            if (!bld_wasm_uleb(buf, sec_end, &pos, &cnt)) { ok = false; break; }
            for (uint32_t i = 0u; i < cnt && ok; i++) {
                uint32_t ml = 0u, nl = 0u, idx = 0u;
                if (!bld_wasm_uleb(buf, sec_end, &pos, &ml) || ml > sec_end - pos) { ok = false; break; }
                const char *mp = (const char *)(buf + pos); pos += ml;
                if (!bld_wasm_uleb(buf, sec_end, &pos, &nl) || nl > sec_end - pos) { ok = false; break; }
                const char *np = (const char *)(buf + pos); pos += nl;
                if (pos >= sec_end) { ok = false; break; }
                uint8_t kind = buf[pos++];
                if (kind == 0u)      ok = bld_wasm_uleb(buf, sec_end, &pos, &idx);
                else if (kind == 1u) ok = (pos < sec_end) && (++pos, bld_wasm_skip_limits(buf, sec_end, &pos));
                else if (kind == 2u) ok = bld_wasm_skip_limits(buf, sec_end, &pos);
                else if (kind == 3u) { ok = (pos + 2u <= sec_end); pos += 2u; }
                else if (kind == 4u) ok = (pos < sec_end) && (++pos, bld_wasm_uleb(buf, sec_end, &pos, &idx));
                else ok = false;
                if (!ok) break;
                bool is_env = (ml == 3u && memcmp(mp, "env", 3u) == 0 && (kind == 0u || kind == 3u));
                bool is_got = (ml == 8u && memcmp(mp, "GOT.func", 8u) == 0) ||
                              (ml == 7u && memcmp(mp, "GOT.mem", 7u) == 0);
                if ((is_env || is_got) && !bld_is_js_host_sym(np, nl)) {
                    if (!bld_symlist_add(syms, np, nl)) ok = false;
                }
            }
            break;
        }
        pos = sec_end;
    }
    free(buf);
    return ok;
}

static void bld_symlist_load_file(const char *path, bld_symlist_t *syms) {
    size_t len = 0u;
    uint8_t *buf = bld_read_file_all(path, 512u * 1024u, &len);
    if (!buf) return;
    const char *p = (const char *)buf;
    const char *end = p + len;
    while (p < end) {
        while (p < end && isspace((unsigned char)*p)) p++;
        if (p < end && *p == '#') { while (p < end && *p != '\n') p++; continue; }
        const char *s = p;
        while (p < end && !isspace((unsigned char)*p)) p++;
        size_t n = (size_t)(p - s);
        if (n > 20u && memcmp(s, "--export-if-defined=", 20u) == 0) { s += 20u; n -= 20u; }
        else if (n > 9u && memcmp(s, "--export=", 9u) == 0)         { s += 9u;  n -= 9u;  }
        if (n > 0u) (void)bld_symlist_add(syms, s, n);
    }
    free(buf);
}

/* ==================== WASM Cache, Chunk Pruning & Asset Staging ==================== */

static void bld_compute_cache_dir(const bld_sdk_t *sdk, const char *proj_dir,
                                  const char *app_stem, const char *cfg,
                                  char *out, size_t cap) {
    char rp[PATH_MAX], rs[PATH_MAX];
    bool in_sdk = false;
    if (sdk->build_inc[0] && realpath(proj_dir, rp) && realpath(sdk->root, rs)) {
        size_t sl = strlen(rs);
        if (strncmp(rp, rs, sl) == 0 && (rp[sl] == '/' || rp[sl] == '\0')) in_sdk = true;
    }
    if (in_sdk) {
        snprintf(out, cap, "%.700s/igni_cache/%.120s/%.32s", sdk->build_inc, app_stem, cfg);
    } else {
        snprintf(out, cap, "%.700s/build/igni_cache/%.120s/%.32s", proj_dir, app_stem, cfg);
    }
}

static void bld_chunk_name_from_src(const char *csrc, char *out, size_t cap) {
    const char *cb = strrchr(csrc, '/');
    cb = cb ? cb + 1 : csrc;
    char cstem[128];
    snprintf(cstem, sizeof(cstem), "%s", cb);
    char *dot = strrchr(cstem, '.');
    if (dot) *dot = '\0';
    const char *cname = (strncmp(cstem, "chunk_", 6u) == 0 && cstem[6]) ? (cstem + 6) : cstem;
    snprintf(out, cap, "%s", cname);
}

static bool bld_chunk_name_active(const bld_paths_t *chunk_srcs, const char *name, size_t nlen) {
    if (!chunk_srcs || nlen == 0u) return false;
    for (size_t i = 0u; i < chunk_srcs->count; i++) {
        char cname[128];
        bld_chunk_name_from_src(chunk_srcs->items[i], cname, sizeof(cname));
        if (strlen(cname) == nlen && memcmp(cname, name, nlen) == 0) return true;
    }
    return false;
}

static void bld_prune_orphan_chunks_in_dir(const char *dir, const bld_paths_t *chunk_srcs) {
    DIR *dp = opendir(dir);
    if (!dp) return;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        const char *fn = de->d_name;
        if (strncmp(fn, "chunk_", 6u) != 0) continue;
        size_t flen = strlen(fn);
        if (flen <= 8u) continue;
        if (strcmp(fn + flen - 2u, ".o") != 0 && strcmp(fn + flen - 2u, ".d") != 0) continue;
        if (!bld_chunk_name_active(chunk_srcs, fn + 6, flen - 8u)) {
            char full[BLD_PATH_CAP];
            snprintf(full, sizeof(full), "%.900s/%.110s", dir, fn);
            (void)unlink(full);
        }
    }
    closedir(dp);
}

static void bld_prune_orphan_chunks(const char *cache_parent, const char *chunks_out_dir,
                                    const char *app_stem, const bld_paths_t *chunk_srcs) {
    DIR *dp = opendir(cache_parent);
    if (dp) {
        struct dirent *de;
        while ((de = readdir(dp)) != NULL) {
            if (strncmp(de->d_name, "wasm_", 5u) != 0) continue;
            char sub[BLD_PATH_CAP];
            snprintf(sub, sizeof(sub), "%.900s/%.110s", cache_parent, de->d_name);
            if (bld_dir_exists(sub)) bld_prune_orphan_chunks_in_dir(sub, chunk_srcs);
        }
        closedir(dp);
    }

    if (chunks_out_dir && chunks_out_dir[0] && app_stem && app_stem[0] && bld_dir_exists(chunks_out_dir)) {
        char pfx[160];
        snprintf(pfx, sizeof(pfx), "%.140s_", app_stem);
        size_t plen = strlen(pfx);
        DIR *odp = opendir(chunks_out_dir);
        if (odp) {
            struct dirent *de;
            while ((de = readdir(odp)) != NULL) {
                const char *fn = de->d_name;
                if (strncmp(fn, pfx, plen) != 0) continue;
                size_t flen = strlen(fn);
                if (flen <= plen + 5u || strcmp(fn + flen - 5u, ".wasm") != 0) continue;
                if (!bld_chunk_name_active(chunk_srcs, fn + plen, flen - plen - 5u)) {
                    char full[BLD_PATH_CAP];
                    snprintf(full, sizeof(full), "%.900s/%.110s", chunks_out_dir, fn);
                    (void)unlink(full);
                }
            }
            closedir(odp);
        }
    }
}

static void bld_stage_wasm_assets(const bld_sdk_t *sdk, const char *out_dir, const char *app_name, const char *out_path) {
    char dst[BLD_PATH_CAP];
    const char *wasm_file = (out_path && out_path[0]) ? strrchr(out_path, '/') : NULL;
    wasm_file = wasm_file ? wasm_file + 1 : ((out_path && out_path[0]) ? out_path : NULL);
    char wasm_fallback[144];
    if (!wasm_file || !wasm_file[0]) {
        snprintf(wasm_fallback, sizeof(wasm_fallback), "%.128s.wasm", app_name);
        wasm_file = wasm_fallback;
    }
    if (sdk->wasm_host_js[0]) {
        static const char *const k_host_js_mods[4] = {
            "igni_host.js", "igni_webgpu.js", "igni_webgl2.js", "igni_web_os.js"
        };
        char host_dir[BLD_PATH_CAP];
        bld_dirname(sdk->wasm_host_js, host_dir, sizeof(host_dir));
        for (int i = 0; i < 4; i++) {
            char src[BLD_PATH_CAP];
            snprintf(src, sizeof(src), "%.850s/%s", host_dir, k_host_js_mods[i]);
            snprintf(dst, sizeof(dst), "%.850s/%s", out_dir, k_host_js_mods[i]);
            if (bld_file_exists(src)) (void)bld_copy_file(src, dst);
        }
    }
    if (sdk->wasm_shaders_dir[0]) {
        static const char *const k_wgsl[3] = { "ui_sdf.wgsl", "ui_vector.wgsl", "ui_blur.wgsl" };
        static const char *const k_gl2[6]  = { "ui_sdf.vert", "ui_sdf.frag", "ui_vector.vert",
                                               "ui_vector.frag", "ui_blur.vert", "ui_blur.frag" };
        char d_wg[BLD_PATH_CAP], d_gl[BLD_PATH_CAP];
        snprintf(d_wg, sizeof(d_wg), "%.900s/shaders/webgpu", out_dir);
        snprintf(d_gl, sizeof(d_gl), "%.900s/shaders/webgl2", out_dir);
        if (bld_mkdir_p(d_wg)) {
            for (int i = 0; i < 3; i++) {
                char s[BLD_PATH_CAP], d[BLD_PATH_CAP];
                snprintf(s, sizeof(s), "%.850s/webgpu/%s", sdk->wasm_shaders_dir, k_wgsl[i]);
                snprintf(d, sizeof(d), "%.850s/%s", d_wg, k_wgsl[i]);
                (void)bld_copy_file(s, d);
            }
        }
        if (bld_mkdir_p(d_gl)) {
            for (int i = 0; i < 6; i++) {
                char s[BLD_PATH_CAP], d[BLD_PATH_CAP];
                snprintf(s, sizeof(s), "%.850s/webgl2/%s", sdk->wasm_shaders_dir, k_gl2[i]);
                snprintf(d, sizeof(d), "%.850s/%s", d_gl, k_gl2[i]);
                (void)bld_copy_file(s, d);
            }
        }
    }
    snprintf(dst, sizeof(dst), "%.900s/index.html", out_dir);
    if (!bld_file_exists(dst)) {
        FILE *fp = fopen(dst, "wb");
        if (fp) {
            fprintf(fp,
                "<!DOCTYPE html><html lang=\"en\"><head><meta charset=\"utf-8\"/>"
                "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1,viewport-fit=cover\"/>"
                "<title>%s — Igni</title>"
                "<style>*{box-sizing:border-box;margin:0;padding:0}"
                "html,body{width:100%%;height:100dvh;overflow:hidden;overscroll-behavior:none;background:#0b0e13}"
                "#igni-canvas{display:block;width:100%%;height:100%%;outline:none;touch-action:none}"
                ".ig-a11y-overlay{position:fixed;inset:0;pointer-events:none;overflow:hidden}</style></head>"
                "<body><canvas id=\"igni-canvas\" tabindex=\"0\" aria-owns=\"ig-a11y-root\"></canvas>"
                "<div id=\"ig-a11y-root\" class=\"ig-a11y-overlay\"></div>"
                "<script type=\"module\">import{mountIgni}from\"./igni_host.js\";"
                "mountIgni(document.getElementById(\"igni-canvas\"),{wasmUrl:\"./%s\",shadersUrl:\"./shaders\"});"
                "</script></body></html>\n", app_name, wasm_file);
            fclose(fp);
        }
    }
}

/* ==================== WASM Toolchain Discovery & Compile/Link Steps ==================== */

static bool bld_find_wasm_ld(char *prog_out, size_t cap, bool *need_flavor_wasm) {
    *need_flavor_wasm = false;
    const char *env = getenv("WASM_LD");
    if (env && env[0] && bld_find_in_path(env, prog_out, cap)) return true;
    if (bld_find_in_path("wasm-ld", prog_out, cap)) return true;

    char sysroot[BLD_PATH_CAP];
    char *av[4] = { (char *)"rustc", (char *)"--print", (char *)"sysroot", NULL };
    if (bld_exec_capture(av, sysroot, sizeof(sysroot)) == 0) {
        size_t len = strlen(sysroot);
        while (len > 0u && isspace((unsigned char)sysroot[len - 1u])) sysroot[--len] = '\0';
        char cand[BLD_PATH_CAP];
        snprintf(cand, sizeof(cand), "%.850s/lib/rustlib/x86_64-unknown-linux-gnu/bin/rust-lld", sysroot);
        if (access(cand, X_OK) == 0) {
            snprintf(prog_out, cap, "%s", cand);
            *need_flavor_wasm = true;
            return true;
        }
    }
    return false;
}

static void bld_run_wasm_opt(const char *wasm_path) {
    if (!bld_find_in_path("wasm-opt", NULL, 0u)) return;
    char opt_tmp[BLD_PATH_CAP];
    snprintf(opt_tmp, sizeof(opt_tmp), "%.950s.opt", wasm_path);
    char *oav[] = {
        (char *)"wasm-opt", (char *)"-Oz", (char *)"--converge", (char *)"--low-memory-unused",
        (char *)"--enable-bulk-memory", (char *)"--enable-sign-ext",
        (char *)"--enable-nontrapping-float-to-int", (char *)"--enable-mutable-globals",
        (char *)"--enable-multivalue", (char *)"--enable-reference-types",
        (char *)"--enable-simd",
        (char *)wasm_path, (char *)"-o", opt_tmp, NULL
    };
    if (bld_exec_tool(oav, true, NULL, 0u) == 0) (void)rename(opt_tmp, wasm_path);
    else (void)unlink(opt_tmp);
}

static int bld_wasm_compile_tu(const char *clang, const char *src, const char *obj, const char *dep,
                               bool is_chunk, bool release, bool use_lto,
                               const bld_sdk_t *sdk, const bld_opts_t *opts,
                               bool has_sh_dir, const char *build_inc, const char *sh_inc,
                               char *err_buf, size_t err_cap) {
    bld_argv_t cc;
    memset(&cc, 0, sizeof(cc));
    static const char *const k_wcc[] = {
        "--target=wasm32", "-std=c11",
        "-mbulk-memory", "-msign-ext", "-mnontrapping-fptoint",
        "-mmutable-globals", "-msimd128",
        "-ffunction-sections", "-fdata-sections", "-fmerge-all-constants",
        "-nostdlib", "-fno-builtin-powf", "-fno-builtin-exp2f", "-fno-builtin-bcmp"
    };
    bld_argv_push(&cc, clang);
    bld_argv_push_many(&cc, k_wcc, sizeof(k_wcc) / sizeof(k_wcc[0]));
    bld_argv_push(&cc, release ? "-Oz" : "-O1");
    if (use_lto) bld_argv_push(&cc, "-flto");
    if (is_chunk) { bld_argv_push(&cc, "-fPIC"); bld_argv_push(&cc, "-fvisibility=hidden"); }
    bld_argv_push_fmt(&cc, "-I", sdk->wasm_libc_inc);
    bld_push_common_incs(&cc, sdk, opts, has_sh_dir, build_inc, sh_inc);
    bld_argv_push(&cc, "-MMD");
    bld_argv_push(&cc, "-MF");
    bld_argv_push(&cc, dep);
    bld_argv_push(&cc, "-c");
    bld_argv_push(&cc, src);
    bld_argv_push(&cc, "-o");
    bld_argv_push(&cc, obj);
    if (opts->verbose) bld_argv_print(&cc, stderr);
    char cerr[512];
    int rc = bld_exec_tool(cc.items, opts->json, cerr, sizeof(cerr));
    bld_argv_free(&cc);
    if (rc != 0) {
        snprintf(err_buf, err_cap, "wasm compile failed for %.200s%s%.240s",
                 src, cerr[0] ? ": " : "", cerr);
    }
    return rc;
}

typedef struct {
    const bld_opts_t *opts;
    const bld_sdk_t  *sdk;
    const char       *proj_dir;
    const char       *build_inc;
    const char       *sh_inc;
    const char       *wasm_obj_dir;
    const char       *pic_lib;
    const char       *clang;
    const char       *wasm_ld;
    const char       *cache_dir;
    const char       *app_stem;
    bool              has_sh_dir;
    bool              use_lto;
    bool              need_flavor;
    bool              prof_switched;
    int64_t           max_in_m;
} bld_wasm_ctx_t;

static int bld_wasm_build_chunks(const bld_wasm_ctx_t *wc, const bld_paths_t *chunk_srcs,
                                 const char *chunks_out_dir, bld_paths_t *chunk_wasms,
                                 bld_result_t *res) {
    chunk_wasms->count = 0u;
    if (chunk_srcs->count == 0u) return 0;
    if (!bld_mkdir_p(chunks_out_dir)) {
        snprintf(res->error, sizeof(res->error), "failed to create %.400s", chunks_out_dir);
        return 1;
    }
    int64_t pic_m = (wc->pic_lib && wc->pic_lib[0]) ? bld_mtime_ns(wc->pic_lib) : -1;
    bool chunk_lto = wc->opts->release && wc->use_lto;

    for (size_t i = 0u; i < chunk_srcs->count; i++) {
        const char *csrc = chunk_srcs->items[i];
        char cname[128];
        bld_chunk_name_from_src(csrc, cname, sizeof(cname));

        char c_obj[BLD_PATH_CAP], c_dep[BLD_PATH_CAP], c_wasm[BLD_PATH_CAP];
        snprintf(c_obj, sizeof(c_obj), "%.850s/chunk_%.120s.o", wc->cache_dir, cname);
        snprintf(c_dep, sizeof(c_dep), "%.850s/chunk_%.120s.d", wc->cache_dir, cname);
        snprintf(c_wasm, sizeof(c_wasm), "%.780s/%.100s_%.100s.wasm", chunks_out_dir, wc->app_stem, cname);
        snprintf(chunk_wasms->items[chunk_wasms->count++], BLD_PATH_CAP, "%s", c_wasm);

        bool obj_rebuilt = false;
        if (wc->opts->force || (wc->max_in_m > 0 && bld_mtime_ns(c_obj) < wc->max_in_m) ||
            !bld_depfile_uptodate(c_dep, c_obj)) {
            int rc = bld_wasm_compile_tu(wc->clang, csrc, c_obj, c_dep, true, wc->opts->release, chunk_lto,
                                         wc->sdk, wc->opts, wc->has_sh_dir, wc->build_inc, wc->sh_inc,
                                         res->error, sizeof(res->error));
            if (rc != 0) return rc;
            obj_rebuilt = true;
        }
        int64_t cm = bld_mtime_ns(c_wasm);
        int64_t om = bld_mtime_ns(c_obj);
        if (!wc->opts->force && !wc->prof_switched && !obj_rebuilt && cm > 0 && cm >= om && (pic_m <= 0 || cm >= pic_m)) {
            res->chunks_skipped++;
            continue;
        }

        bld_argv_t cld;
        memset(&cld, 0, sizeof(cld));
        static const char *const k_cld[] = {
            "--experimental-pic", "--shared", "--no-entry", "--allow-undefined",
            "--gc-sections", "--strip-all"
        };
        bld_argv_push(&cld, wc->wasm_ld);
        if (wc->need_flavor) { bld_argv_push(&cld, "-flavor"); bld_argv_push(&cld, "wasm"); }
        bld_argv_push_many(&cld, k_cld, sizeof(k_cld) / sizeof(k_cld[0]));
        if (wc->opts->release) {
            bld_argv_push(&cld, "--compress-relocations");
            bld_argv_push(&cld, "--merge-data-segments");
            bld_argv_push(&cld, "-O2");
            if (chunk_lto) bld_argv_push(&cld, "--lto-O3");
        } else {
            bld_argv_push(&cld, "-O0");
        }
        bld_argv_push(&cld, c_obj);
        if (wc->pic_lib && wc->pic_lib[0]) bld_argv_push(&cld, wc->pic_lib);
        bld_argv_push(&cld, "-o");
        bld_argv_push(&cld, c_wasm);

        if (wc->opts->verbose) bld_argv_print(&cld, stderr);
        char lerr[512];
        int rc = bld_exec_tool(cld.items, wc->opts->json, lerr, sizeof(lerr));
        bld_argv_free(&cld);
        if (rc != 0) {
            snprintf(res->error, sizeof(res->error), "wasm chunk link failed for %.180s%s%.240s",
                     c_wasm, lerr[0] ? ": " : "", lerr);
            return rc;
        }
        if (wc->opts->release) bld_run_wasm_opt(c_wasm);
        res->chunks_built++;
    }
    return 0;
}

static int bld_wasm_emit_auto_exports(const bld_wasm_ctx_t *wc, const bld_paths_t *chunk_wasms,
                                      char *rsp_path, size_t rsp_cap, bool *exports_changed,
                                      bld_result_t *res) {
    rsp_path[0]      = '\0';
    *exports_changed = false;
    bool has_chunks  = (chunk_wasms->count > 0u);

    char proj_wasm_rsp[BLD_PATH_CAP];
    snprintf(proj_wasm_rsp, sizeof(proj_wasm_rsp), "%.900s/wasm_exports.rsp", wc->proj_dir);
    bool has_proj_wasm_rsp   = bld_file_exists(proj_wasm_rsp);
    bool has_explicit_export = (wc->opts->exports_file && wc->opts->exports_file[0] != '\0');
    if (has_explicit_export && !bld_file_exists(wc->opts->exports_file)) {
        snprintf(res->error, sizeof(res->error), "exports file not found: %.400s", wc->opts->exports_file);
        return 1;
    }

    char auto_rsp_cand[BLD_PATH_CAP];
    snprintf(auto_rsp_cand, sizeof(auto_rsp_cand), "%.900s/auto_exports.rsp", wc->cache_dir);

    if (!has_chunks && !has_proj_wasm_rsp && !has_explicit_export) {
        if (bld_file_exists(auto_rsp_cand)) {
            (void)unlink(auto_rsp_cand);
            *exports_changed = true;
        }
        return 0;
    }

    bld_symlist_t syms;
    memset(&syms, 0, sizeof(syms));
    if (has_chunks) {
        (void)bld_symlist_add(&syms, "malloc", 6u);
        for (size_t i = 0u; i < chunk_wasms->count; i++) {
            if (!bld_wasm_parse_imports(chunk_wasms->items[i], &syms)) {
                bld_symlist_free(&syms);
                snprintf(res->error, sizeof(res->error),
                         "failed to parse WASM imports from %.300s", chunk_wasms->items[i]);
                return 1;
            }
        }
        char proj_exp[BLD_PATH_CAP];
        snprintf(proj_exp, sizeof(proj_exp), "%.900s/chunks/exports.txt", wc->proj_dir);
        if (bld_file_exists(proj_exp)) bld_symlist_load_file(proj_exp, &syms);
    }
    if (has_proj_wasm_rsp)   bld_symlist_load_file(proj_wasm_rsp, &syms);
    if (has_explicit_export) bld_symlist_load_file(wc->opts->exports_file, &syms);

    if (syms.count > 1u) qsort(syms.items, syms.count, sizeof(char *), bld_cmp_cstr_ptr);

    size_t total_len = 0u;
    for (size_t i = 0u; i < syms.count; i++) total_len += strlen(syms.items[i]) + 22u;
    char *rsp_buf = (char *)malloc(total_len + 1u);
    if (!rsp_buf) { bld_symlist_free(&syms); return 1; }
    size_t wp = 0u;
    for (size_t i = 0u; i < syms.count; i++) {
        int n = snprintf(rsp_buf + wp, total_len + 1u - wp, "--export-if-defined=%s\n", syms.items[i]);
        if (n > 0) wp += (size_t)n;
    }
    rsp_buf[wp] = '\0';
    bool any_syms = (syms.count > 0u);
    bld_symlist_free(&syms);

    if (any_syms) {
        snprintf(rsp_path, rsp_cap, "%s", auto_rsp_cand);
        size_t old_len = 0u;
        uint8_t *old_rsp = bld_read_file_all(rsp_path, 2u * 1024u * 1024u, &old_len);
        if (!old_rsp || old_len != wp || memcmp(old_rsp, rsp_buf, wp) != 0) {
            *exports_changed = true;
            FILE *fp = fopen(rsp_path, "wb");
            if (!fp || fwrite(rsp_buf, 1u, wp, fp) != wp || fclose(fp) != 0) {
                free(old_rsp); free(rsp_buf);
                snprintf(res->error, sizeof(res->error), "failed to write %.400s", rsp_path);
                return 1;
            }
        }
        free(old_rsp);
    } else if (bld_file_exists(auto_rsp_cand)) {
        (void)unlink(auto_rsp_cand);
        *exports_changed = true;
    }
    free(rsp_buf);
    return 0;
}

static int bld_wasm_link_shell(const bld_wasm_ctx_t *wc, const bld_paths_t *srcs,
                               bool has_chunks, const char *rsp_path, bool exports_changed,
                               bool *did_link_out, bld_result_t *res) {
    bld_paths_t objs;
    objs.count = 0u;
    bool main_obj_rebuilt = false;
    for (size_t i = 0u; i < srcs->count; i++) {
        char obj_path[BLD_PATH_CAP], dep_path[BLD_PATH_CAP];
        snprintf(obj_path, sizeof(obj_path), "%.900s/u_%zu.o", wc->cache_dir, i);
        snprintf(dep_path, sizeof(dep_path), "%.900s/u_%zu.d", wc->cache_dir, i);
        if (wc->opts->force || (wc->max_in_m > 0 && bld_mtime_ns(obj_path) < wc->max_in_m) ||
            !bld_depfile_uptodate(dep_path, obj_path)) {
            int rc = bld_wasm_compile_tu(wc->clang, srcs->items[i], obj_path, dep_path, false,
                                         wc->opts->release, wc->use_lto, wc->sdk, wc->opts,
                                         wc->has_sh_dir, wc->build_inc, wc->sh_inc,
                                         res->error, sizeof(res->error));
            if (rc != 0) return rc;
            main_obj_rebuilt = true;
        }
        snprintf(objs.items[objs.count++], BLD_PATH_CAP, "%s", obj_path);
    }

    static const char *const k_sdk_objs[3] = {
        "wasm_libc.o", "wasm_core_unity.o", "wasm_backend.o"
    };
    int64_t out_m = bld_mtime_ns(res->out_path);
    bool need_link = wc->opts->force || wc->prof_switched || out_m <= 0 || main_obj_rebuilt || exports_changed;
    for (size_t i = 0u; !need_link && i < objs.count; i++) {
        if (bld_mtime_ns(objs.items[i]) > out_m) need_link = true;
    }
    for (int i = 0; !need_link && i < 3; i++) {
        char p[BLD_PATH_CAP];
        snprintf(p, sizeof(p), "%.900s/%s", wc->wasm_obj_dir, k_sdk_objs[i]);
        if (bld_mtime_ns(p) > out_m) need_link = true;
    }
    {
        char opt_os[BLD_PATH_CAP];
        snprintf(opt_os, sizeof(opt_os), "%.900s/libigni_wasm_os.a", wc->wasm_obj_dir);
        if (!need_link && bld_mtime_ns(opt_os) > out_m) need_link = true;
    }
    *did_link_out = need_link;
    if (!need_link) return 0;

    bld_argv_t ld;
    memset(&ld, 0, sizeof(ld));
    bld_argv_push(&ld, wc->wasm_ld);
    if (wc->need_flavor) { bld_argv_push(&ld, "-flavor"); bld_argv_push(&ld, "wasm"); }
    bld_argv_push(&ld, "--no-entry");
    bld_argv_push(&ld, "--allow-undefined");
    bld_argv_push(&ld, "--gc-sections");
    bld_argv_push(&ld, "--strip-all");
    if (wc->opts->release) {
        bld_argv_push(&ld, "--compress-relocations");
        bld_argv_push(&ld, "--merge-data-segments");
        bld_argv_push(&ld, "-O2");
        if (wc->use_lto) bld_argv_push(&ld, "--lto-O3");
    } else {
        bld_argv_push(&ld, "-O0");
    }
    if (rsp_path[0]) bld_argv_push_fmt(&ld, "@", rsp_path);
    if (has_chunks) {
        bld_argv_push(&ld, "--export=__stack_pointer");
        bld_argv_push(&ld, "--export-table");
        bld_argv_push(&ld, "--growable-table");
    }
    bld_argv_push(&ld, "-z");
    bld_argv_push(&ld, "stack-size=1048576");
    bld_argv_push(&ld, has_chunks ? "--initial-memory=33554432" : "--initial-memory=25165824");
    bld_argv_push(&ld, "--max-memory=67108864");

    for (int i = 0; i < 3; i++) {
        char p[BLD_PATH_CAP];
        snprintf(p, sizeof(p), "%.900s/%s", wc->wasm_obj_dir, k_sdk_objs[i]);
        bld_argv_push(&ld, p);
    }
    for (size_t i = 0u; i < objs.count; i++) bld_argv_push(&ld, objs.items[i]);
    {
        char opt_os[BLD_PATH_CAP];
        snprintf(opt_os, sizeof(opt_os), "%.900s/libigni_wasm_os.a", wc->wasm_obj_dir);
        if (bld_file_exists(opt_os)) {
            bld_argv_push(&ld, opt_os);
        } else {
            char opt_img[BLD_PATH_CAP];
            snprintf(opt_img, sizeof(opt_img), "%.900s/wasm_image_load.o", wc->wasm_obj_dir);
            if (bld_file_exists(opt_img)) bld_argv_push(&ld, opt_img);
        }
    }
    bld_argv_push(&ld, "-o");
    bld_argv_push(&ld, res->out_path);

    if (wc->opts->verbose) bld_argv_print(&ld, stderr);
    char lerr[512];
    int rc = bld_exec_tool(ld.items, wc->opts->json, lerr, sizeof(lerr));
    res->last_cmd = ld; /* transfer ownership for JSON output */
    if (rc != 0) {
        snprintf(res->error, sizeof(res->error), "wasm link failed%s%.450s", lerr[0] ? ": " : "", lerr);
        return rc;
    }
    if (wc->opts->release) bld_run_wasm_opt(res->out_path);
    return 0;
}

static int bld_run_wasm_build(const bld_opts_t *opts, const bld_sdk_t *sdk,
                              const char *proj_dir, const bld_paths_t *srcs,
                              bool has_sh_dir, const char *build_inc, const char *sh_inc,
                              int64_t max_in_m, double t0, bld_result_t *res) {
    const char *wasm_obj_dir = NULL;
    const char *pic_lib      = NULL;
    bool use_lto = false;
    if (opts->release) {
        if (sdk->wasm_lto_dir[0]) {
            wasm_obj_dir = sdk->wasm_lto_dir;
            use_lto      = true;
            pic_lib      = sdk->wasm_lto_pic[0] ? sdk->wasm_lto_pic : sdk->wasm_dev_pic;
        } else if (sdk->wasm_dev_dir[0]) {
            wasm_obj_dir = sdk->wasm_dev_dir;
            pic_lib      = sdk->wasm_dev_pic;
        }
    } else {
        if (sdk->wasm_dev_dir[0]) {
            wasm_obj_dir = sdk->wasm_dev_dir;
            pic_lib      = sdk->wasm_dev_pic[0] ? sdk->wasm_dev_pic : sdk->wasm_lto_pic;
        } else if (sdk->wasm_lto_dir[0]) {
            wasm_obj_dir = sdk->wasm_lto_dir;
            use_lto      = true;
            pic_lib      = sdk->wasm_lto_pic;
        }
    }
    if (!wasm_obj_dir || !sdk->wasm_libc_inc[0]) {
        snprintf(res->error, sizeof(res->error),
                 "WASM SDK objects not found under '%.350s' (run `make wasm-sdk-objs` in Igni)",
                 sdk->root);
        res->elapsed_ms = bld_now_ms() - t0;
        return 1;
    }
    if (!bld_check_inrepo_wasm_sdk_fresh(sdk, wasm_obj_dir, res->error, sizeof(res->error))) {
        res->elapsed_ms = bld_now_ms() - t0;
        return 1;
    }
    char wasm_ld[BLD_PATH_CAP];
    bool need_flavor = false;
    if (!bld_find_wasm_ld(wasm_ld, sizeof(wasm_ld), &need_flavor)) {
        snprintf(res->error, sizeof(res->error), "wasm-ld / rust-lld not found on PATH");
        res->elapsed_ms = bld_now_ms() - t0;
        return 1;
    }
    const char *clang = getenv("CLANG");
    if (!clang || !clang[0]) clang = "clang";
    if (!bld_find_in_path(clang, NULL, 0u)) {
        snprintf(res->error, sizeof(res->error), "clang not found on PATH (required for --wasm)");
        res->elapsed_ms = bld_now_ms() - t0;
        return 1;
    }

    char app_stem[128];
    const char *b = strrchr(res->out_path, '/');
    b = b ? b + 1 : res->out_path;
    snprintf(app_stem, sizeof(app_stem), "%.127s", b);
    size_t sl = strlen(app_stem);
    if (sl > 5u && strcmp(app_stem + sl - 5u, ".wasm") == 0) app_stem[sl - 5u] = '\0';

    const char *wasm_cfg = opts->release ? "wasm_rel" : "wasm_dev";
    char cache_dir[BLD_PATH_CAP];
    bld_compute_cache_dir(sdk, proj_dir, app_stem, wasm_cfg, cache_dir, sizeof(cache_dir));
    if (!bld_mkdir_p(cache_dir)) {
        snprintf(res->error, sizeof(res->error), "failed to create %.400s", cache_dir);
        res->elapsed_ms = bld_now_ms() - t0;
        return 1;
    }

    char cache_parent[BLD_PATH_CAP], prof_file[BLD_PATH_CAP], prof_tag[BLD_PATH_CAP + 48u];
    bld_dirname(cache_dir, cache_parent, sizeof(cache_parent));
    snprintf(prof_file, sizeof(prof_file), "%.900s/last_profile.txt", cache_parent);
    snprintf(prof_tag, sizeof(prof_tag), "%s|%s", wasm_cfg, res->out_path);
    bool prof_switched = false;
    {
        size_t plen = 0u;
        uint8_t *oldp = bld_read_file_all(prof_file, 2048u, &plen);
        if (!oldp || plen != strlen(prof_tag) || memcmp(oldp, prof_tag, plen) != 0) prof_switched = true;
        free(oldp);
    }

    bld_paths_t chunk_srcs;
    chunk_srcs.count = 0u;
    {
        char chunks_src_dir[BLD_PATH_CAP];
        snprintf(chunks_src_dir, sizeof(chunks_src_dir), "%.900s/chunks", proj_dir);
        if (bld_dir_exists(chunks_src_dir)) bld_scan_ext(chunks_src_dir, ".c", true, &chunk_srcs);
    }
    char chunks_out_dir[BLD_PATH_CAP];
    snprintf(chunks_out_dir, sizeof(chunks_out_dir), "%.900s/chunks", res->out_dir);
    bld_prune_orphan_chunks(cache_parent, chunks_out_dir, app_stem, &chunk_srcs);

    bld_wasm_ctx_t wc = {
        .opts          = opts,
        .sdk           = sdk,
        .proj_dir      = proj_dir,
        .build_inc     = build_inc,
        .sh_inc        = sh_inc,
        .wasm_obj_dir  = wasm_obj_dir,
        .pic_lib       = pic_lib,
        .clang         = clang,
        .wasm_ld       = wasm_ld,
        .cache_dir     = cache_dir,
        .app_stem      = app_stem,
        .has_sh_dir    = has_sh_dir,
        .use_lto       = use_lto,
        .need_flavor   = need_flavor,
        .prof_switched = prof_switched,
        .max_in_m      = max_in_m,
    };

    bld_paths_t chunk_wasms;
    int rc = bld_wasm_build_chunks(&wc, &chunk_srcs, chunks_out_dir, &chunk_wasms, res);
    if (rc != 0) { res->elapsed_ms = bld_now_ms() - t0; return rc; }

    char rsp_path[BLD_PATH_CAP];
    bool exports_changed = false;
    rc = bld_wasm_emit_auto_exports(&wc, &chunk_wasms, rsp_path, sizeof(rsp_path), &exports_changed, res);
    if (rc != 0) { res->elapsed_ms = bld_now_ms() - t0; return rc; }

    bool did_link = false;
    rc = bld_wasm_link_shell(&wc, srcs, chunk_srcs.count > 0u, rsp_path, exports_changed, &did_link, res);
    if (rc != 0) { res->elapsed_ms = bld_now_ms() - t0; return rc; }

    if (prof_switched) {
        FILE *pf = fopen(prof_file, "wb");
        if (pf) { (void)fwrite(prof_tag, 1u, strlen(prof_tag), pf); fclose(pf); }
    }
    bld_stage_wasm_assets(sdk, res->out_dir, res->app_name, res->out_path);
    res->ok         = true;
    res->skipped    = (!did_link && res->chunks_built == 0u && res->shaders_compiled == 0u);
    res->elapsed_ms = bld_now_ms() - t0;
    return 0;
}

/* ==================== Minimal Loopback HTTP/1.1 Server (for `igni run --wasm`) ==================== */

static volatile sig_atomic_t g_srv_stop = 0;

static void bld_on_sig(int sig) {
    (void)sig;
    g_srv_stop = 1;
}

static const char *bld_mime_for(const char *path) {
    if (bld_has_ext(path, ".html")) return "text/html; charset=utf-8";
    if (bld_has_ext(path, ".js"))   return "application/javascript; charset=utf-8";
    if (bld_has_ext(path, ".wasm")) return "application/wasm";
    if (bld_has_ext(path, ".json")) return "application/json; charset=utf-8";
    if (bld_has_ext(path, ".css"))  return "text/css; charset=utf-8";
    if (bld_has_ext(path, ".png"))  return "image/png";
    return "text/plain; charset=utf-8";
}

static int bld_serve_wasm(const char *root_dir, int port, bool serve_once) {
    int lfd = socket(AF_INET, SOCK_STREAM, 0);
    if (lfd < 0) { fprintf(stderr, "igni run --wasm: socket() failed\n"); return 1; }
    int one = 1;
    setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port        = htons((uint16_t)(port >= 0 ? port : 8080));
    if (bind(lfd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        addr.sin_port = 0;
        if (bind(lfd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
            close(lfd);
            fprintf(stderr, "igni run --wasm: bind() failed\n");
            return 1;
        }
    }
    if (listen(lfd, 16) != 0) { close(lfd); return 1; }
    socklen_t alen = sizeof(addr);
    if (getsockname(lfd, (struct sockaddr *)&addr, &alen) != 0) { close(lfd); return 1; }
    int bound_port = (int)ntohs(addr.sin_port);

    printf("Serving %s at http://127.0.0.1:%d/\n", root_dir, bound_port);
    fflush(stdout);

    g_srv_stop = 0;
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = bld_on_sig;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    while (!g_srv_stop) {
        int cfd = accept(lfd, NULL, NULL);
        if (cfd < 0) {
            if (errno == EINTR) continue;
            break;
        }
        char req[2048];
        ssize_t n = read(cfd, req, sizeof(req) - 1u);
        if (n > 0) {
            req[n] = '\0';
            char url[512] = "/";
            if (strncmp(req, "GET ", 4) == 0 || strncmp(req, "HEAD ", 5) == 0) {
                const char *sp = strchr(req, ' ');
                if (sp) {
                    sp++;
                    size_t ui = 0u;
                    while (*sp && *sp != ' ' && *sp != '?' && *sp != '\r' && ui + 1u < sizeof(url)) {
                        url[ui++] = *sp++;
                    }
                    url[ui] = '\0';
                }
            }
            if (strcmp(url, "/") == 0) snprintf(url, sizeof(url), "/index.html");
            bool safe = (url[0] == '/' && strstr(url, "..") == NULL &&
                         strstr(url, "\\") == NULL && strstr(url, "%2e") == NULL &&
                         strstr(url, "%2E") == NULL && strstr(url, "%00") == NULL);
            char full[BLD_PATH_CAP];
            FILE *fp = NULL;
            if (safe) {
                snprintf(full, sizeof(full), "%.700s%.250s", root_dir, url);
                if (bld_file_exists(full)) fp = fopen(full, "rb");
            }
            if (!fp) {
                const char *r404 = "HTTP/1.1 404 Not Found\r\nContent-Length: 9\r\nConnection: close\r\n\r\nNot Found";
                if (write(cfd, r404, strlen(r404)) < 0) {}
            } else {
                fseek(fp, 0, SEEK_END);
                long sz = ftell(fp);
                rewind(fp);
                char hdr[512];
                int hlen = snprintf(hdr, sizeof(hdr),
                    "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %ld\r\n"
                    "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
                    bld_mime_for(full), sz > 0 ? sz : 0L);
                if (hlen > 0 && write(cfd, hdr, (size_t)hlen) > 0 && strncmp(req, "HEAD ", 5) != 0) {
                    uint8_t buf[8192];
                    size_t rd;
                    while ((rd = fread(buf, 1u, sizeof(buf), fp)) > 0u) {
                        if (write(cfd, buf, rd) < 0) break;
                    }
                }
                fclose(fp);
            }
        }
        close(cfd);
        if (serve_once) break;
    }
    close(lfd);
    return 0;
}

#endif /* IGNI_BUILD_WASM_H */
