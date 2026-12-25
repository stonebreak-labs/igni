/*
 * igni doctor — Pure-C11 Consumer Toolchain & WASM Web-Shell Diagnostics
 *
 * Checks local C11 / Wayland / Vulkan / optional WebAssembly toolchain readiness
 * and (--wasm <site_dir>) verifies any Igni application's web shell (100dvh,
 * overscroll-behavior: none, visualViewport, Thin-Host JS hygiene, valid .wasm
 * binaries, and shared-memory route-chunk `.wasm` import/export contracts).
 *
 * Zero Python, zero system()/popen(), zero hardcoded Igni-repo paths.
 *
 * Usage:
 *   igni doctor [--wasm <site_dir>] [--skip-native-deps] [--json]
 */
#define _POSIX_C_SOURCE 200809L

#include "igni_cmds.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "igni_doctor_common.h"
#include "igni_doctor_web.h"
#include "igni_doctor_wasm.h"

#define MAX_CHECKS 64

typedef struct {
    char name[64];
    bool ok;
    bool required;
    char detail[256];
} doc_check_t;

static doc_check_t g_checks[MAX_CHECKS];
static int         g_check_count = 0;

static void add_check(const char *name, bool ok, bool required, const char *detail) {
    if (g_check_count >= MAX_CHECKS) return;
    doc_check_t *c = &g_checks[g_check_count++];
    snprintf(c->name, sizeof(c->name), "%s", name);
    c->ok = ok;
    c->required = required;
    snprintf(c->detail, sizeof(c->detail), "%s", detail ? detail : "");
}

static bool find_in_path(const char *exe, char *out_path, size_t cap) {
    if (!exe || !exe[0]) return false;
    if (strchr(exe, '/')) {
        if (access(exe, X_OK) == 0) {
            snprintf(out_path, cap, "%s", exe);
            return true;
        }
        return false;
    }
    const char *path = getenv("PATH");
    if (!path) path = "/usr/local/bin:/usr/bin:/bin";
    const char *p = path;
    while (*p) {
        const char *colon = strchr(p, ':');
        size_t dlen = colon ? (size_t)(colon - p) : strlen(p);
        char cand[512];
        if (dlen == 0u) {
            snprintf(cand, sizeof(cand), "./%s", exe);
        } else {
            if (dlen > 400u) dlen = 400u;
            snprintf(cand, sizeof(cand), "%.*s/%s", (int)dlen, p, exe);
        }
        if (access(cand, X_OK) == 0) {
            snprintf(out_path, cap, "%.*s", (int)(cap > 0u ? cap - 1u : 0u), cand);
            return true;
        }
        if (!colon) break;
        p = colon + 1;
    }
    return false;
}

static bool has_vulkan_icd(char *detail, size_t cap) {
    const char *env = getenv("VK_DRIVER_FILES");
    if (!env || !env[0]) env = getenv("VK_ICD_FILENAMES");
    if (env && env[0]) {
        snprintf(detail, cap, "env: %.200s", env);
        return true;
    }
    static const char *const k_dirs[] = {
        "/usr/share/vulkan/icd.d",
        "/etc/vulkan/icd.d",
        "/usr/local/share/vulkan/icd.d"
    };
    int count = 0;
    for (size_t i = 0u; i < sizeof(k_dirs) / sizeof(k_dirs[0]); i++) {
        DIR *d = opendir(k_dirs[i]);
        if (!d) continue;
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            size_t nl = strlen(ent->d_name);
            if (nl > 5u && strcmp(ent->d_name + nl - 5u, ".json") == 0) count++;
        }
        closedir(d);
    }
    if (count > 0) {
        snprintf(detail, cap, "%d ICD JSON manifest(s) detected", count);
        return true;
    }
    snprintf(detail, cap, "no Vulkan ICD JSON manifests found");
    return false;
}

static bool find_rust_lld(char *out, size_t cap) {
    char rustc_path[256];
    if (!find_in_path("rustc", rustc_path, sizeof(rustc_path))) return false;
    char *argv[] = { "rustc", "--print", "sysroot", NULL };
    char buf[384];
    if (run_exec_capture(argv, buf, sizeof(buf)) != 0) return false;
    size_t len = strlen(buf);
    while (len > 0u && (buf[len - 1u] == '\n' || buf[len - 1u] == '\r')) buf[--len] = '\0';
    char cand[512];
    snprintf(cand, sizeof(cand), "%.380s/lib/rustlib/x86_64-unknown-linux-gnu/bin/rust-lld", buf);
    if (access(cand, X_OK) == 0) {
        snprintf(out, cap, "%.*s", (int)(cap > 0u ? cap - 1u : 0u), cand);
        return true;
    }
    return false;
}

static void run_toolchain_checks(bool skip_native_deps) {
    bool native_req = !skip_native_deps;
    char p[256] = "";
    bool ok;
    ok = find_in_path("gcc", p, sizeof(p));
    add_check("gcc", ok, true, ok ? p : "not found");
    p[0] = '\0';
    ok = find_in_path("clang", p, sizeof(p));
    add_check("clang", ok, false, ok ? p : "not found (optional for freestanding wasm32 & ASan)");
    p[0] = '\0';
    ok = find_in_path("musl-gcc", p, sizeof(p));
    add_check("musl-gcc", ok, false, ok ? p : "not found (optional static unity build)");
    p[0] = '\0';
    ok = find_in_path("glslc", p, sizeof(p));
    add_check("glslc", ok, native_req, ok ? p : (native_req ? "not found" : "not found (skipped in CI/headless mode)"));
    p[0] = '\0';
    ok = find_in_path("wayland-scanner", p, sizeof(p));
    add_check("wayland-scanner", ok, native_req, ok ? p : (native_req ? "not found" : "not found (skipped in CI/headless mode)"));

    p[0] = '\0';
    bool has_wasm_ld = find_in_path("wasm-ld", p, sizeof(p)) || find_rust_lld(p, sizeof(p));
    add_check("wasm-ld", has_wasm_ld, false, has_wasm_ld ? p : "not found (optional freestanding wasm32)");
    p[0] = '\0';
    ok = find_in_path("wasm-opt", p, sizeof(p));
    add_check("wasm-opt", ok, false, ok ? p : "not found (optional wasm size optimizer)");

    static const char *const k_pkgs[] = {
        "wayland-client", "wayland-protocols", "xkbcommon",
        "vulkan", "freetype2", "harfbuzz", "fontconfig", "libpng"
    };
    for (size_t i = 0u; i < sizeof(k_pkgs) / sizeof(k_pkgs[0]); i++) {
        char ver[128] = "";
        char *argv[] = { "pkg-config", "--modversion", (char *)k_pkgs[i], NULL };
        int rc = run_exec_capture(argv, ver, sizeof(ver));
        size_t vl = strlen(ver);
        while (vl > 0u && (ver[vl - 1u] == '\n' || ver[vl - 1u] == '\r')) ver[--vl] = '\0';
        char cname[64];
        snprintf(cname, sizeof(cname), "pkg:%s", k_pkgs[i]);
        add_check(cname, rc == 0, native_req,
                  rc == 0 ? ver : (native_req ? "missing pkg-config package" : "missing (skipped in CI/headless mode)"));
    }

    const char *wl_dpy = getenv("WAYLAND_DISPLAY");
    add_check("wayland-session", wl_dpy && wl_dpy[0], false,
              (wl_dpy && wl_dpy[0]) ? wl_dpy : "headless (WAYLAND_DISPLAY unset)");

    char vk_det[256] = "";
    bool vk_ok = has_vulkan_icd(vk_det, sizeof(vk_det));
    add_check("vulkan-icd", vk_ok, native_req, vk_det);

    p[0] = '\0';
    bool has_chr = find_in_path("/usr/lib/chromium/chromium", p, sizeof(p)) ||
                   find_in_path("chromium", p, sizeof(p)) ||
                   find_in_path("google-chrome", p, sizeof(p)) ||
                   find_in_path("chromium-browser", p, sizeof(p));
    add_check("chromium", has_chr, false, has_chr ? p : "not found (optional for `igni verify --wasm`)");

    p[0] = '\0';
    bool has_zen = find_in_path("zen-browser", p, sizeof(p)) ||
                   find_in_path("firefox", p, sizeof(p));
    add_check("zen-browser", has_zen, false, has_zen ? p : "not found (optional BiDi target for `igni verify --wasm`)");
}

typedef struct {
    char            stem[128];
    char            path[512];
    wasm_sym_list_t exports;
    bool            has_chunk_abi;
} main_wasm_mod_t;

static void check_consumer_wasm_site(const char *site_dir) {
    struct stat st;
    if (stat(site_dir, &st) != 0 || !S_ISDIR(st.st_mode)) {
        add_drift(site_dir, 0, "WASM_SITE_MISSING", "Web output directory does not exist");
        return;
    }

    /* 1. Mobile web shell & Thin-Host JS hygiene on <site_dir>/index.html + igni_host.js */
    check_web_dir_hygiene(site_dir, true);

    /* 2. Discover & parse all top-level *.wasm modules in <site_dir> */
    main_wasm_mod_t mods[16];
    memset(mods, 0, sizeof(mods));
    size_t mod_count = 0u;
    int valid_wasm_count = 0;

    DIR *sd = opendir(site_dir);
    if (sd) {
        struct dirent *ent;
        while ((ent = readdir(sd)) != NULL) {
            size_t nl = strlen(ent->d_name);
            if (nl <= 5u || strcmp(ent->d_name + nl - 5u, ".wasm") != 0) continue;
            char full[768];
            snprintf(full, sizeof(full), "%.460s/%.200s", site_dir, ent->d_name);
            size_t blen = 0u;
            uint8_t *bytes = read_file_bytes(full, &blen);
            if (!bytes) {
                add_drift(full, 0, "WASM_READ_FAILED", "Unable to read .wasm module");
                continue;
            }
            wasm_sym_list_t exps = {0};
            if (!wasm_parse_sections(bytes, blen, NULL, &exps)) {
                add_drift(full, 0, "WASM_INVALID_BINARY", "Invalid WebAssembly binary header or sections");
                free(bytes);
                wasm_sym_list_free(&exps);
                continue;
            }
            free(bytes);
            valid_wasm_count++;

            if (mod_count < 16u) {
                main_wasm_mod_t *m = &mods[mod_count++];
                size_t slen = nl - 5u;
                if (slen >= sizeof(m->stem)) slen = sizeof(m->stem) - 1u;
                memcpy(m->stem, ent->d_name, slen);
                m->stem[slen] = '\0';
                snprintf(m->path, sizeof(m->path), "%.*s", (int)(sizeof(m->path) - 1u), full);
                m->exports = exps;
                m->has_chunk_abi =
                    wasm_exports_has(&m->exports, "memory", 2) &&
                    wasm_exports_has(&m->exports, "__indirect_function_table", 1) &&
                    wasm_exports_has(&m->exports, "__stack_pointer", 3) &&
                    wasm_exports_has(&m->exports, "malloc", 0);
            } else {
                wasm_sym_list_free(&exps);
            }
        }
        closedir(sd);
    }

    if (valid_wasm_count == 0) {
        add_drift(site_dir, 0, "WASM_MISSING",
                  "No valid .wasm module found in web output directory (run `igni build <app> --wasm`)");
    }

    /* 3. If <site_dir>/chunks exists, validate every chunk against its matching main .wasm */
    char chunks_dir[512];
    snprintf(chunks_dir, sizeof(chunks_dir), "%s/chunks", site_dir);
    DIR *cd = opendir(chunks_dir);
    if (cd) {
        struct dirent *ent;
        while ((ent = readdir(cd)) != NULL) {
            size_t nl = strlen(ent->d_name);
            if (nl <= 5u || strcmp(ent->d_name + nl - 5u, ".wasm") != 0) continue;

            /* Match <stem>_<chunk>.wasm to <site_dir>/<stem>.wasm, or fall back to chunk-ABI host */
            const main_wasm_mod_t *host = NULL;
            for (size_t i = 0u; i < mod_count; i++) {
                size_t sl = strlen(mods[i].stem);
                if (nl > sl + 6u &&
                    strncmp(ent->d_name, mods[i].stem, sl) == 0 &&
                    ent->d_name[sl] == '_') {
                    host = &mods[i];
                    break;
                }
            }
            if (!host) {
                for (size_t i = 0u; i < mod_count; i++) {
                    if (mods[i].has_chunk_abi) { host = &mods[i]; break; }
                }
            }
            if (!host && mod_count > 0u) host = &mods[0];

            char cpath[768], clabel[512];
            snprintf(cpath, sizeof(cpath), "%.460s/%.200s", chunks_dir, ent->d_name);
            snprintf(clabel, sizeof(clabel), "chunks/%.200s", ent->d_name);
            if (!host) {
                add_drift(clabel, 0, "WASM_CHUNK_IMPORT_DRIFT",
                          "Found route chunk without a main .wasm host module in parent directory");
                continue;
            }
            if (!host->has_chunk_abi) {
                add_drift(host->path, 0, "WASM_CHUNK_IMPORT_DRIFT",
                          "Main .wasm module missing required chunk ABI exports (memory, __indirect_function_table, __stack_pointer, malloc)");
            }
            wasm_verify_chunk_against_main(clabel, cpath, host->path, &host->exports, 0u);
        }
        closedir(cd);
    }

    for (size_t i = 0u; i < mod_count; i++) {
        wasm_sym_list_free(&mods[i].exports);
    }
}

int igni_cmd_doctor(int argc, char **argv) {
    g_check_count = 0;
    g_drift_count = 0;
    bool skip_native_deps = false;
    bool json = false;
    const char *wasm_dir = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--check-drift") == 0) {
            fprintf(stderr,
                    "igni doctor: '--check-drift' is an internal Igni SDK maintainer check; "
                    "run 'make check-drift' inside the igni repository, or 'igni doctor [--wasm <site_dir>]' "
                    "for consumer app diagnostics.\n");
            return 1;
        } else if (strcmp(argv[i], "--check-wasm-chunks") == 0) {
            fprintf(stderr,
                    "igni doctor: '--check-wasm-chunks' is an internal Igni SDK maintainer check; "
                    "run 'make check-drift' inside the igni repository, or 'igni doctor --wasm <site_dir>' "
                    "for consumer app diagnostics.\n");
            return 1;
        } else if (strcmp(argv[i], "--skip-native-deps") == 0 ||
                   strcmp(argv[i], "--ci-skip-gpu") == 0) {
            skip_native_deps = true;
        } else if (strcmp(argv[i], "--json") == 0) {
            json = true;
        } else if (strcmp(argv[i], "--wasm") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "igni doctor: --wasm requires a <site_dir> directory path\n");
                return 1;
            }
            wasm_dir = argv[++i];
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: igni doctor [--wasm <site_dir>] [--skip-native-deps] [--json]\n");
            return 0;
        } else {
            fprintf(stderr, "igni doctor: unknown option '%s' (run `igni doctor --help`)\n", argv[i]);
            return 1;
        }
    }

    run_toolchain_checks(skip_native_deps);
    if (wasm_dir) check_consumer_wasm_site(wasm_dir);

    bool req_ok = true;
    for (int i = 0; i < g_check_count; i++) {
        if (g_checks[i].required && !g_checks[i].ok) req_ok = false;
    }
    bool overall_ok = req_ok && (!wasm_dir || g_drift_count == 0);

    if (json) {
        printf("{\"ok\":%s,\"version\":\"" IGNI_VERSION "\",\"toolchain_ok\":%s,\"wasm_checked\":%s,",
               overall_ok ? "true" : "false",
               req_ok ? "true" : "false",
               wasm_dir ? "true" : "false");
        if (wasm_dir) {
            printf("\"wasm_dir\":");
            json_str(wasm_dir);
            putchar(',');
        }
        printf("\"issue_count\":%d,\"checks\":[", g_drift_count);
        for (int i = 0; i < g_check_count; i++) {
            if (i > 0) putchar(',');
            printf("{\"name\":"); json_str(g_checks[i].name);
            printf(",\"ok\":%s,\"required\":%s,\"detail\":",
                   g_checks[i].ok ? "true" : "false",
                   g_checks[i].required ? "true" : "false");
            json_str(g_checks[i].detail);
            putchar('}');
        }
        printf("],\"issues\":[");
        for (int i = 0; i < g_drift_count; i++) {
            if (i > 0) putchar(',');
            printf("{\"file\":"); json_str(g_drift[i].file);
            printf(",\"line\":%d,\"kind\":", g_drift[i].line);
            json_str(g_drift[i].kind);
            printf(",\"detail\":"); json_str(g_drift[i].detail);
            putchar('}');
        }
        printf("]}\n");
    } else {
        printf("Igni " IGNI_VERSION_TAG " Doctor\n\nToolchain:\n");
        for (int i = 0; i < g_check_count; i++) {
            printf("  [%-4s] %-22s %s\n",
                   g_checks[i].ok ? "OK" : (g_checks[i].required ? "FAIL" : "WARN"),
                   g_checks[i].name, g_checks[i].detail);
        }
        if (wasm_dir) {
            printf("\nWebAssembly & Web-Shell Health (%s): %s (%d issue%s)\n",
                   wasm_dir,
                   g_drift_count == 0 ? "PASS" : "FAIL",
                   g_drift_count, g_drift_count == 1 ? "" : "s");
            for (int i = 0; i < g_drift_count; i++) {
                printf("  %s:%d [%s] %s\n",
                       g_drift[i].file, g_drift[i].line, g_drift[i].kind, g_drift[i].detail);
            }
        }
    }

    return overall_ok ? 0 : 1;
}
