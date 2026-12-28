/*
 * tools/check_sdk_drift.c — Internal Igni SDK Maintainer Drift & Footprint Gate
 *
 * Built strictly inside the igni repository (`make check-drift` -> `bin/check_sdk_drift`,
 * NEVER installed to consumers). Enforces:
 *   - Retired Clay / legacy separate-CLI / core-isolation scans
 *   - Release version, live benchmark metric, component/icon/skill count & schema parity
 *   - API docs coverage (`gen_api_docs --check` + `site_api_data.h`), handbook links & CLI doc blobs
 *   - IgShaderUbo 512-byte field/order/dual-sampler parity across header, transpiler, CLI & skill
 *   - Roadmap/AGENTS modularity (`<= 24,000 B`), version sync & required SDK pipeline documentation
 *   - Zero consumer skill/catalog/handbook leakage of internal SDK checks
 *   - Web-Shell hygiene, Thin-Host JS app-symbol isolation (`WEB_HOST_APP_LEAK`) & `llms.txt`/ARD
 *   - WASM/native binary caps, `site/igni_hello.wasm` opt-in leak tripwires & lazy chunk ABI
 *
 * Usage:
 *   ./bin/check_sdk_drift [--json] [--root <dir>] [--check-wasm-chunks]
 */
#define _POSIX_C_SOURCE 200809L

#include "igni_cmds.h"
#include "igni_cli_catalog.h"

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
#include "igni_drift_sdk_headers.h"
#include "igni_drift_native.h"

/* ==================== Repo-Only Helper Primitives ==================== */

static const char *find_substr_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return NULL;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0u;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) return p;
    }
    return NULL;
}

static int strncasecmp_ascii(const char *a, const char *b, size_t n) {
    for (size_t i = 0u; i < n; i++) {
        int ca = tolower((unsigned char)a[i]);
        int cb = tolower((unsigned char)b[i]);
        if (ca != cb || ca == 0) return ca - cb;
    }
    return 0;
}

static void scan_file_for_retired_clay(const char *path, bool is_core_header) {
    FILE *fp = fopen(path, "r");
    if (!fp) {
        add_drift(path, 0, "MISSING_FILE", "Expected repository file does not exist");
        return;
    }

    static const char *const k_retired[] = {
        "CLAY(", "CLAY_ID(", "CLAY_TEXT(", "CLAY_SIZING_", "CLAY_BORDER_ALL",
        "Clay_Layout", "Clay_GetScrollOffset", "Clay_RenderCommand", "clay.h",
        "iui_draw.h", "iui_w_button", "iui_w_slider", "iui_w_tabs",
        "iui_w_textfield", "iui_w_chip_flow", "iui_w_artwork", "iui_w_badge"
    };
    static const char *const k_banned_inc[] = {
        "<unistd.h>", "<fcntl.h>", "<pthread.h>", "<dlfcn.h>", "<poll.h>",
        "<sys/", "<linux/", "<wayland", "<vulkan", "<freetype", "<hb.h>", "<png.h>"
    };
    static const char *const k_retired_cli[] = {
        "ignite-ui-init", "ignite-ui-lint", "ignite-ui-verify", "ignite-ui-audit",
        "ignite-ui-ctl", "ignite-ui-workbench", "ignite-ui-doc", "ignite-ui-schema",
        "ignite-ui-doctor", "ignite-ui-learn"
    };

    char line[4096];
    int lno = 0;
    while (fgets(line, (int)sizeof(line), fp)) {
        lno++;
        for (size_t i = 0u; i < sizeof(k_retired) / sizeof(k_retired[0]); i++) {
            if (line_has_symbol(line, k_retired[i])) {
                char msg[256];
                snprintf(msg, sizeof(msg), "Retired legacy Clay/v0.3 symbol '%s' found", k_retired[i]);
                add_drift(path, lno, "STALE_CLAY_REF", msg);
            }
        }
        if (!is_core_header) {
            for (size_t i = 0u; i < sizeof(k_retired_cli) / sizeof(k_retired_cli[0]); i++) {
                if (strstr(line, k_retired_cli[i]) != NULL) {
                    char msg[256];
                    snprintf(msg, sizeof(msg), "Retired legacy CLI '%s' found (use `igni <subcmd>`)", k_retired_cli[i]);
                    add_drift(path, lno, "STALE_CLI_REF", msg);
                }
            }
        }
        if (is_core_header && strstr(line, "#include") != NULL) {
            for (size_t i = 0u; i < sizeof(k_banned_inc) / sizeof(k_banned_inc[0]); i++) {
                if (strstr(line, k_banned_inc[i]) != NULL) {
                    char msg[256];
                    snprintf(msg, sizeof(msg), "Forbidden OS/GPU header '%s' in core header", k_banned_inc[i]);
                    add_drift(path, lno, "CORE_ISOLATION", msg);
                }
            }
        }
    }
    fclose(fp);
}

static char *concat_core_headers(const char *root) {
    char dir_path[512];
    snprintf(dir_path, sizeof(dir_path), "%s/include/igni/core", root);
    DIR *d = opendir(dir_path);
    if (!d) {
        add_drift(dir_path, 0, "MISSING_CORE_DIR", "Cannot open include/igni/core");
        return NULL;
    }

    size_t cap = 65536u;
    size_t len = 0u;
    char *all = (char *)malloc(cap);
    if (!all) { closedir(d); return NULL; }
    all[0] = '\0';

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        size_t nl = strlen(ent->d_name);
        if (nl < 3u || strcmp(ent->d_name + nl - 2u, ".h") != 0) continue;
        char fpath[768];
        snprintf(fpath, sizeof(fpath), "%.450s/%.200s", dir_path, ent->d_name);
        scan_file_for_retired_clay(fpath, true);

        char *txt = read_file_text(fpath);
        if (!txt) continue;
        size_t tlen = strlen(txt);
        if (len + tlen + 2u > cap) {
            while (len + tlen + 2u > cap) cap *= 2u;
            char *nb = (char *)realloc(all, cap);
            if (!nb) { free(txt); break; }
            all = nb;
        }
        memcpy(all + len, txt, tlen);
        len += tlen;
        all[len++] = '\n';
        all[len] = '\0';
        free(txt);
    }
    closedir(d);
    return all;
}

static bool doc_parse_define_str(const char *buf, const char *macro, char *out, size_t cap) {
    char pat[128];
    snprintf(pat, sizeof(pat), "#define %s", macro);
    const char *p = strstr(buf, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t') p++;
    if (*p != '"') return false;
    p++;
    size_t pos = 0u;
    while (*p && *p != '"' && *p != '\n' && *p != '\r') {
        if (*p == '\\' && p[1]) p++;
        if (pos + 1u < cap) out[pos++] = *p;
        p++;
    }
    if (cap > 0u) out[pos] = '\0';
    return (*p == '"' && pos > 0u);
}

static bool doc_parse_define_u32(const char *buf, const char *macro, uint32_t *out) {
    char pat[128];
    snprintf(pat, sizeof(pat), "#define %s", macro);
    const char *p = strstr(buf, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t') p++;
    if (!isdigit((unsigned char)*p)) return false;
    *out = (uint32_t)strtoul(p, NULL, 10);
    return true;
}

static uint32_t doc_count_icons(const char *root) {
    char fpath[512];
    snprintf(fpath, sizeof(fpath), "%s/include/igni/core/ig_types.h", root);
    FILE *fp = fopen(fpath, "r");
    if (!fp) return 0u;
    char line[512];
    bool in_enum = false;
    uint32_t count = 0u;
    while (fgets(line, (int)sizeof(line), fp)) {
        if (!in_enum) {
            if (strstr(line, "IG_ICON_NONE") != NULL) in_enum = true;
            continue;
        }
        if (strstr(line, "IG_ICON_USER_BASE") != NULL) break;
        if (strstr(line, "IG_ICON_") != NULL) count++;
    }
    fclose(fp);
    return count;
}

static uint32_t doc_count_skills(const char *root) {
    char dpath[512];
    snprintf(dpath, sizeof(dpath), "%s/skills", root);
    DIR *d = opendir(dpath);
    if (!d) return 0u;
    uint32_t count = 0u;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        char p[768];
        snprintf(p, sizeof(p), "%.460s/%.200s/SKILL.md", dpath, ent->d_name);
        struct stat st;
        if (stat(p, &st) == 0 && S_ISREG(st.st_mode)) count++;
    }
    closedir(d);
    return count;
}

static void scan_file_for_stale_claims(const char *spath, const char *const *claims, size_t n_claims) {
    FILE *sfp = fopen(spath, "r");
    if (!sfp) return;
    char sline[4096];
    int slno = 0;
    while (fgets(sline, (int)sizeof(sline), sfp)) {
        slno++;
        for (size_t ci = 0u; ci < n_claims; ci++) {
            const char *cl = claims[ci];
            bool num_lead = isdigit((unsigned char)cl[0]);
            const char *p = strstr(sline, cl);
            while (p != NULL) {
                if (!num_lead || p == sline || (!isdigit((unsigned char)p[-1]) && p[-1] != '.')) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "Stale hardcoded stat/claim '%s' (wire to site_benchmarks_data.h or live value)",
                             cl);
                    add_drift(spath, slno, "STALE_SITE_STAT", msg);
                    break;
                }
                p = strstr(p + 1, cl);
            }
        }
    }
    fclose(sfp);
}

/* ==================== Modular SDK Drift Headers ==================== */

#include "igni_doctor_drift.h"
#include "igni_doctor_docs.h"
#include "igni_doctor_ubo.h"

/* ==================== Repo-Specific Web Isolation, WASM Caps & Modularity ==================== */

static bool has_md_http_link(const char *s) {
    const char *p = s;
    while ((p = strstr(p, "](http")) != NULL) {
        const char *lb = p;
        while (lb > s && *lb != '\n' && *lb != '[') lb--;
        if (*lb == '[' && lb + 1 < p) return true;
        p += 6;
    }
    return false;
}

static void check_sdk_web_hygiene(const char *root) {
    char site_dir[512];
    snprintf(site_dir, sizeof(site_dir), "%s/site", root);
    check_web_dir_hygiene(site_dir, false);

    static const char *const k_host_js_modules[4] = {
        "site/igni_host.js",
        "site/igni_webgpu.js",
        "site/igni_webgl2.js",
        "site/igni_web_os.js"
    };
    static const char *const k_banned_host_tokens[] = {
        "ig_studio_", "cc_worker", "studio_worker", "cc.wasm",
        "STUDIO_AI_", "ollama", "llama.cpp", "studio_guest",
        "sdk_headers", "igni_site.wasm", "studioWorker", "studioAi"
    };
    for (size_t m = 0u; m < sizeof(k_host_js_modules) / sizeof(k_host_js_modules[0]); m++) {
        char mod_path[512];
        snprintf(mod_path, sizeof(mod_path), "%s/%s", root, k_host_js_modules[m]);
        char *mod_js = read_file_text(mod_path);
        if (!mod_js) continue;
        for (size_t i = 0u; i < sizeof(k_banned_host_tokens) / sizeof(k_banned_host_tokens[0]); i++) {
            const char *hit = find_substr_ci(mod_js, k_banned_host_tokens[i]);
            if (hit) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "App-specific / flagship-site symbol '%s' found in generic %s "
                         "(move behind mountIgni opts.extraImports)",
                         k_banned_host_tokens[i], k_host_js_modules[m]);
                add_drift(mod_path, line_number_at(mod_js, hit), "WEB_HOST_APP_LEAK", msg);
            }
        }
        free(mod_js);
    }

    char llms_path[512];
    snprintf(llms_path, sizeof(llms_path), "%s/site/llms.txt", root);
    char *llms = read_file_text(llms_path);
    if (!llms) {
        add_drift(llms_path, 0, "WEB_LLMS_MISSING", "Missing site/llms.txt");
    } else {
        bool has_h1 = (strncmp(llms, "# ", 2u) == 0) || (strstr(llms, "\n# ") != NULL);
        if (strlen(llms) <= 50u || !has_h1 || !has_md_http_link(llms)) {
            add_drift(llms_path, 0, "WEB_LLMS_INVALID",
                      "site/llms.txt must be >50 bytes with '# ' H1 and a Markdown [text](http...) link");
        }
        free(llms);
    }

    char ard_path[512];
    snprintf(ard_path, sizeof(ard_path), "%s/site/.well-known/ard.json", root);
    char *ard = read_file_text(ard_path);
    if (!ard) {
        add_drift(ard_path, 0, "WEB_ARD_MISSING", "Missing site/.well-known/ard.json");
    } else {
        if (!strstr(ard, "\"specVersion\"") || !strstr(ard, "\"urn:air:igni.stonebreak.dev:skill:")) {
            add_drift(ard_path, 0, "WEB_ARD_INVALID",
                      "site/.well-known/ard.json missing \"specVersion\" or \"urn:air:igni.stonebreak.dev:skill:\"");
        }
        char sk_dir[512];
        snprintf(sk_dir, sizeof(sk_dir), "%s/skills", root);
        DIR *sd = opendir(sk_dir);
        if (sd) {
            struct dirent *ent;
            while ((ent = readdir(sd)) != NULL) {
                if (strncmp(ent->d_name, "igni-", 5u) != 0) continue;
                char sp[768];
                snprintf(sp, sizeof(sp), "%.460s/%.200s", sk_dir, ent->d_name);
                struct stat st;
                if (stat(sp, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
                char urn[160];
                snprintf(urn, sizeof(urn), "\"urn:air:igni.stonebreak.dev:skill:%.100s\"", ent->d_name);
                if (!strstr(ard, urn)) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "site/.well-known/ard.json missing entry for skills/%.64s",
                             ent->d_name);
                    add_drift(ard_path, 0, "WEB_ARD_SKILL_DRIFT", msg);
                }
            }
            closedir(sd);
        }
        free(ard);
    }
}

static void check_file_size_cap(const char *root, const char *rel, size_t max_bytes, const char *code) {
    char p[512];
    snprintf(p, sizeof(p), "%s/%s", root, rel);
    struct stat st;
    if (stat(p, &st) == 0 && S_ISREG(st.st_mode)) {
        if ((size_t)st.st_size > max_bytes) {
            char msg[512];
            snprintf(msg, sizeof(msg), "%s is %zu B (exceeds hard cap %zu B)",
                     rel, (size_t)st.st_size, max_bytes);
            add_drift(rel, 0, code, msg);
        }
    }
}

static void check_hello_wasm_leak_tripwire(const char *root) {
    char p[512];
    snprintf(p, sizeof(p), "%s/site/igni_hello.wasm", root);
    size_t len = 0u;
    uint8_t *bytes = read_file_bytes(p, &len);
    if (!bytes) return;

    wasm_sym_list_t imports = {0};
    wasm_sym_list_t exports = {0};
    if (wasm_parse_sections(bytes, len, &imports, &exports)) {
        static const char *const k_banned_hello_imports[] = {
            "ig_wasm_js_file_open",
            "ig_wasm_js_file_save",
            "ig_wasm_js_notify",
            "ig_wasm_js_prefs_load",
            "ig_wasm_js_prefs_save",
            "ig_wasm_js_wall_clock_ms",
            "ig_wasm_js_image_load_url",
            "ig_wasm_js_image_load_mem"
        };
        static const char *const k_banned_hello_exports[] = {
            "ig_wasm_os_alloc",
            "ig_wasm_on_file_dialog",
            "ig_wasm_file_drop"
        };
        for (size_t i = 0u; i < imports.count; i++) {
            for (size_t b = 0u; b < sizeof(k_banned_hello_imports) / sizeof(k_banned_hello_imports[0]); b++) {
                if (strcmp(imports.items[i].name, k_banned_hello_imports[b]) == 0) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "site/igni_hello.wasm unexpectedly imports opt-in OS/media symbol '%s' "
                             "(check libigni_wasm_os.a stripping)",
                             imports.items[i].name);
                    add_drift("site/igni_hello.wasm", 0, "WASM_HELLO_OPT_IN_LEAK", msg);
                }
            }
        }
        for (size_t i = 0u; i < exports.count; i++) {
            for (size_t b = 0u; b < sizeof(k_banned_hello_exports) / sizeof(k_banned_hello_exports[0]); b++) {
                if (strcmp(exports.items[i].name, k_banned_hello_exports[b]) == 0) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "site/igni_hello.wasm unexpectedly exports opt-in OS symbol '%s' "
                             "(check libigni_wasm_os.a stripping)",
                             exports.items[i].name);
                    add_drift("site/igni_hello.wasm", 0, "WASM_HELLO_OPT_IN_LEAK", msg);
                }
            }
        }
    }
    wasm_sym_list_free(&imports);
    wasm_sym_list_free(&exports);
    free(bytes);
}

static void check_sdk_wasm_caps_and_chunks(const char *root, bool explicit_mode) {
    check_file_size_cap(root, "build/igni_core.wasm", 81920u, "WASM_SIZE_CAP");
    check_file_size_cap(root, "site/igni_hello.wasm", 210u * 1024u, "WASM_SIZE_CAP");
    check_hello_wasm_leak_tripwire(root);
    if (!explicit_mode) {
#if defined(__aarch64__) || defined(__arm64__)
        const size_t k_elf_page_pad = 196608u;
#else
        const size_t k_elf_page_pad = 0u;
#endif
        check_file_size_cap(root, "bin/release/igni-hello",  355u * 1024u + k_elf_page_pad, "BINARY_SIZE_CAP");
        check_file_size_cap(root, "bin/release/igni-sysmon", 416u * 1024u + k_elf_page_pad, "BINARY_SIZE_CAP");
        check_file_size_cap(root, "bin/release/igni-notes",  436u * 1024u + k_elf_page_pad, "BINARY_SIZE_CAP");
        check_file_size_cap(root, "bin/release/igni-site",   1638u * 1024u + k_elf_page_pad, "BINARY_SIZE_CAP");
        check_file_size_cap(root, "bin/musl/igni",           700u * 1024u + k_elf_page_pad, "BINARY_SIZE_CAP");
    }

    char site_wasm_p[512];
    snprintf(site_wasm_p, sizeof(site_wasm_p), "%s/site/igni_site.wasm", root);
    char chunks_dir_p[512];
    snprintf(chunks_dir_p, sizeof(chunks_dir_p), "%s/site/chunks", root);

    size_t site_len = 0u;
    uint8_t *site_bytes = read_file_bytes(site_wasm_p, &site_len);
    if (!site_bytes) {
        if (explicit_mode) {
            add_drift("site/igni_site.wasm", 0, "WASM_CHUNK_IMPORT_DRIFT",
                      "Missing site/igni_site.wasm (run `./bin/igni build examples/flagship_site --wasm --release --out site/igni_site.wasm`)");
        }
        return;
    }

    const size_t k_site_cap = 532u * 1024u;
    if (site_len > k_site_cap) {
        char msg[512];
        snprintf(msg, sizeof(msg),
                 "site/igni_site.wasm initial Home shell is %zu B (exceeds cap %zu B)",
                 site_len, k_site_cap);
        add_drift("site/igni_site.wasm", 0, "WASM_SIZE_CAP", msg);
    }

    wasm_sym_list_t main_exports = {0};
    if (!wasm_parse_sections(site_bytes, site_len, NULL, &main_exports)) {
        add_drift("site/igni_site.wasm", 0, "WASM_CHUNK_IMPORT_DRIFT",
                  "Failed to parse WebAssembly binary header/sections in site/igni_site.wasm");
        free(site_bytes);
        wasm_sym_list_free(&main_exports);
        return;
    }
    free(site_bytes);

    if (!wasm_exports_has(&main_exports, "memory", 2)) {
        add_drift("site/igni_site.wasm", 0, "WASM_CHUNK_IMPORT_DRIFT",
                  "site/igni_site.wasm missing required memory export 'memory'");
    }
    if (!wasm_exports_has(&main_exports, "__indirect_function_table", 1)) {
        add_drift("site/igni_site.wasm", 0, "WASM_CHUNK_IMPORT_DRIFT",
                  "site/igni_site.wasm missing required table export '__indirect_function_table'");
    }
    if (!wasm_exports_has(&main_exports, "__stack_pointer", 3)) {
        add_drift("site/igni_site.wasm", 0, "WASM_CHUNK_IMPORT_DRIFT",
                  "site/igni_site.wasm missing required global export '__stack_pointer'");
    }
    if (!wasm_exports_has(&main_exports, "malloc", 0)) {
        add_drift("site/igni_site.wasm", 0, "WASM_CHUNK_IMPORT_DRIFT",
                  "site/igni_site.wasm missing required function export 'malloc'");
    }

    DIR *cd = opendir(chunks_dir_p);
    if (!cd) {
        if (explicit_mode) {
            add_drift("site/chunks", 0, "WASM_CHUNK_IMPORT_DRIFT",
                      "Missing site/chunks directory (run `./bin/igni build examples/flagship_site --wasm --release --out site/igni_site.wasm`)");
        }
        wasm_sym_list_free(&main_exports);
        return;
    }

    int chunk_count = 0;
    const size_t k_chunk_cap = 256u * 1024u;
    struct dirent *ent;
    while ((ent = readdir(cd)) != NULL) {
        size_t nl = strlen(ent->d_name);
        if (nl < 16u || strncmp(ent->d_name, "igni_site_", 10u) != 0 ||
            strcmp(ent->d_name + nl - 5u, ".wasm") != 0) {
            continue;
        }
        chunk_count++;
        char rel[256], full[768];
        snprintf(rel, sizeof(rel), "site/chunks/%.200s", ent->d_name);
        snprintf(full, sizeof(full), "%.450s/%.200s", chunks_dir_p, ent->d_name);
        wasm_verify_chunk_against_main(rel, full, "site/igni_site.wasm", &main_exports, k_chunk_cap);
    }
    closedir(cd);

    if (explicit_mode && chunk_count == 0) {
        add_drift("site/chunks", 0, "WASM_CHUNK_IMPORT_DRIFT",
                  "No site/chunks/igni_site_*.wasm modules found");
    }
    wasm_sym_list_free(&main_exports);
}

static void check_roadmap_modularity_and_status(const char *root) {
    const size_t k_max_bytes = 24000u;

    char roadmap_p[512];
    snprintf(roadmap_p, sizeof(roadmap_p), "%s/ROADMAP.md", root);
    struct stat st;
    if (stat(roadmap_p, &st) != 0 || !S_ISREG(st.st_mode)) {
        add_drift("ROADMAP.md", 0, "ROADMAP_MODULARITY_AND_STATUS", "Missing ROADMAP.md");
    } else {
        if ((size_t)st.st_size > k_max_bytes) {
            char msg[256];
            snprintf(msg, sizeof(msg), "ROADMAP.md is %zu B (exceeds modular cap %zu B)",
                     (size_t)st.st_size, k_max_bytes);
            add_drift("ROADMAP.md", 0, "ROADMAP_MODULARITY_AND_STATUS", msg);
        }
        char *txt = read_file_text(roadmap_p);
        if (txt) {
            if (strstr(txt, IGNI_VERSION) == NULL) {
                add_drift("ROADMAP.md", 0, "ROADMAP_MODULARITY_AND_STATUS",
                          "ROADMAP.md missing current IGNI_VERSION (" IGNI_VERSION ")");
            }
            free(txt);
        }
    }

    char agents_p[512];
    snprintf(agents_p, sizeof(agents_p), "%s/AGENTS.md", root);
    if (stat(agents_p, &st) != 0 || !S_ISREG(st.st_mode)) {
        add_drift("AGENTS.md", 0, "ROADMAP_MODULARITY_AND_STATUS", "Missing AGENTS.md");
    } else {
        if ((size_t)st.st_size > k_max_bytes) {
            char msg[256];
            snprintf(msg, sizeof(msg), "AGENTS.md is %zu B (exceeds modular cap %zu B)",
                     (size_t)st.st_size, k_max_bytes);
            add_drift("AGENTS.md", 0, "ROADMAP_MODULARITY_AND_STATUS", msg);
        }
        char *txt = read_file_text(agents_p);
        if (txt) {
            static const char *const k_req_agents_refs[] = {
                "make check-drift",
                "make update-benchmarks",
                "make bench-tools",
                "make update-api-docs",
                "make studio-sdk",
                "make site-data",
                "docs/studio-compiler.md"
            };
            for (size_t i = 0u; i < sizeof(k_req_agents_refs) / sizeof(k_req_agents_refs[0]); i++) {
                if (strstr(txt, k_req_agents_refs[i]) == NULL) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "AGENTS.md missing required SDK maintainer reference '%s'",
                             k_req_agents_refs[i]);
                    add_drift("AGENTS.md", 0, "ROADMAP_MODULARITY_AND_STATUS", msg);
                }
            }
            free(txt);
        }
    }
}

static void check_consumer_skill_no_sdk_drift(const char *root) {
    static const char *const k_consumer_files[] = {
        "skills/igni-craft/SKILL.md",
        "skills/igni-components/SKILL.md",
        "skills/igni-shaders/SKILL.md",
        "skills/igni-testing/SKILL.md",
        "skills/igni-backends/SKILL.md",
        "tools/igni_cli_catalog.h",
        "tools/igni_init_templates.h",
        "tools/gen_doc_blob.c",
        "examples/flagship_site/site_docs_data.h"
    };
    static const char *const k_banned_sdk_flags[] = {
        "igni doctor --check-drift",
        "doctor --check-wasm-chunks"
    };

    for (size_t fi = 0u; fi < sizeof(k_consumer_files) / sizeof(k_consumer_files[0]); fi++) {
        char fpath[512];
        snprintf(fpath, sizeof(fpath), "%s/%s", root, k_consumer_files[fi]);
        FILE *fp = fopen(fpath, "r");
        if (!fp) continue;
        char line[4096];
        int lno = 0;
        while (fgets(line, (int)sizeof(line), fp)) {
            lno++;
            for (size_t bi = 0u; bi < sizeof(k_banned_sdk_flags) / sizeof(k_banned_sdk_flags[0]); bi++) {
                if (strstr(line, k_banned_sdk_flags[bi]) != NULL) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "Consumer doc/skill leaks internal SDK flag '%s' (use `igni doctor --wasm <site_dir>` for consumer apps or `make check-drift` internally)",
                             k_banned_sdk_flags[bi]);
                    add_drift(k_consumer_files[fi], lno, "CONSUMER_SKILL_NO_SDK_DRIFT", msg);
                }
            }
        }
        fclose(fp);
    }
}

static void scan_consumer_file_no_repo_paths(const char *root, const char *rel) {
    static const char *const k_banned_repo_paths[2] = {
        "examples/flagship_site",
        "site/igni_hello.wasm"
    };
    char fpath[512];
    snprintf(fpath, sizeof(fpath), "%s/%s", root, rel);
    FILE *fp = fopen(fpath, "r");
    if (!fp) return;
    char line[4096];
    int lno = 0;
    while (fgets(line, (int)sizeof(line), fp)) {
        lno++;
        const char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        /* Allow compile-time #include of generated data headers and C comments. */
        if (strncmp(p, "#include", 8u) == 0 ||
            strncmp(p, "//", 2u) == 0 ||
            strncmp(p, "/*", 2u) == 0 ||
            *p == '*') {
            continue;
        }
        for (size_t bi = 0u; bi < sizeof(k_banned_repo_paths) / sizeof(k_banned_repo_paths[0]); bi++) {
            if (strstr(p, k_banned_repo_paths[bi]) != NULL) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "Consumer CLI/doc source leaks internal repo path '%s' (resolve dynamically or use generic consumer paths)",
                         k_banned_repo_paths[bi]);
                add_drift(rel, lno, "CONSUMER_CLI_NO_REPO_PATHS", msg);
            }
        }
    }
    fclose(fp);
}

static void check_consumer_cli_no_repo_paths(const char *root) {
    char tools_dir[512];
    snprintf(tools_dir, sizeof(tools_dir), "%s/tools", root);
    DIR *d = opendir(tools_dir);
    if (d) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            const char *name = ent->d_name;
            size_t nl = strlen(name);
            if (nl < 7u || strncmp(name, "igni", 4u) != 0) continue;
            if (strcmp(name + nl - 2u, ".c") != 0 && strcmp(name + nl - 2u, ".h") != 0) continue;
            if (strcmp(name, "igni_doctor_drift.h") == 0 ||
                strcmp(name, "igni_doctor_docs.h") == 0 ||
                strcmp(name, "igni_doctor_ubo.h") == 0 ||
                strncmp(name, "igni_drift_", 11u) == 0) {
                continue;
            }
            char rel[320];
            snprintf(rel, sizeof(rel), "tools/%.250s", name);
            scan_consumer_file_no_repo_paths(root, rel);
        }
        closedir(d);
    }
    scan_consumer_file_no_repo_paths(root, "tools/gen_doc_blob.c");
    scan_consumer_file_no_repo_paths(root, "examples/flagship_site/site_docs_data.h");
}

static void check_no_leftover_workbench_ab(const char *root) {
    char p[512];
    snprintf(p, sizeof(p), "%s/examples/flagship_site/flagship_mod.c", root);
    FILE *fp = fopen(p, "r");
    if (!fp) return;
    char line[1024];
    int lno = 0;
    while (fgets(line, (int)sizeof(line), fp)) {
        lno++;
        if (strstr(line, "ig_ab_register") != NULL) {
            add_drift("examples/flagship_site/flagship_mod.c", lno,
                      "NO_LEFTOVER_WORKBENCH_AB",
                      "Remove temporary ig_ab_register() review hook from flagship_mod.c before release");
        }
    }
    fclose(fp);
}

static void check_ci_workflow_drift(const char *root) {
    static const char *const k_ci_req[] = {
        "ci-gcc-wasm",
        "ci-clang-musl-asan",
        "ci-native",
        "igni-ci:latest",
        "actions/checkout@v7"
    };
    static const char *const k_rel_req[] = {
        "check_sdk_drift --check-wasm-chunks",
        "make check-drift",
        "igni-ci:latest",
        "215040",
        "actions/checkout@v7"
    };
    static const char *const k_df_req[] = {
        "spirv-tools",
        "binaryen",
        "musl-tools"
    };
    static const struct { const char *path; const char *const *req; size_t nreq; } k_wf[3] = {
        { ".github/workflows/ci.yml",      k_ci_req,  sizeof(k_ci_req) / sizeof(k_ci_req[0]) },
        { ".github/workflows/release.yml", k_rel_req, sizeof(k_rel_req) / sizeof(k_rel_req[0]) },
        { ".github/ci.Dockerfile",         k_df_req,  sizeof(k_df_req) / sizeof(k_df_req[0]) }
    };
    static const char *const k_banned[] = {
        "249856",
        "237568",
        "15-Chapter Docs",
        "doctor --check-drift",
        "actions/checkout@v4",
        "upload-pages-artifact@v3"
    };
    for (size_t wi = 0u; wi < 3u; wi++) {
        char p[512];
        snprintf(p, sizeof(p), "%s/%s", root, k_wf[wi].path);
        char *txt = read_file_text(p);
        if (!txt) {
            add_drift(k_wf[wi].path, 0, "CI_WORKFLOW_DRIFT", "Missing GitHub Actions workflow file");
            continue;
        }
        for (size_t ri = 0u; ri < k_wf[wi].nreq; ri++) {
            if (strstr(txt, k_wf[wi].req[ri]) == NULL) {
                char msg[256];
                snprintf(msg, sizeof(msg), "%s missing required token '%s'", k_wf[wi].path, k_wf[wi].req[ri]);
                add_drift(k_wf[wi].path, 0, "CI_WORKFLOW_DRIFT", msg);
            }
        }
        for (size_t bi = 0u; bi < sizeof(k_banned) / sizeof(k_banned[0]); bi++) {
            const char *hit = strstr(txt, k_banned[bi]);
            if (hit != NULL) {
                char msg[256];
                snprintf(msg, sizeof(msg), "%s contains stale token '%s'", k_wf[wi].path, k_banned[bi]);
                add_drift(k_wf[wi].path, line_number_at(txt, hit), "CI_WORKFLOW_DRIFT", msg);
            }
        }
        free(txt);
    }
}

/* ==================== Top-Level SDK Drift Orchestrator ==================== */

static void run_sdk_drift_checks(const char *root) {
    char *core_hdrs = concat_core_headers(root);

    static const char *const k_docs[] = {
        "skills/igni-craft/SKILL.md",
        "skills/igni-testing/SKILL.md",
        "skills/igni-components/SKILL.md",
        "skills/igni-shaders/SKILL.md",
        "skills/igni-backends/SKILL.md",
        "DESIGN-SYSTEM.md",
        "BACKEND-GUIDE.md"
    };
    for (size_t i = 0u; i < sizeof(k_docs) / sizeof(k_docs[0]); i++) {
        char fpath[512];
        snprintf(fpath, sizeof(fpath), "%s/%s", root, k_docs[i]);
        scan_file_for_retired_clay(fpath, false);
    }

    check_file_contains_version(root, "README.md", IGNI_VERSION_TAG);
    check_file_contains_version(root, "ROADMAP.md", IGNI_VERSION_TAG);
    check_roadmap_modularity_and_status(root);
    check_consumer_skill_no_sdk_drift(root);
    check_consumer_cli_no_repo_paths(root);
    check_no_leftover_workbench_ab(root);
    check_ci_workflow_drift(root);

    static const char *const k_required_core_syms[] = {
        "IG_MOUNT", "IG_BOX", "IG_GRID", "IG_CARD", "IG_BUTTON", "IG_ICON_BUTTON",
        "IG_CODE_BLOCK", "IG_SHELL_CMD", "IG_SPLIT_PANE", "IG_VLIST", "IG_REACTIVE_SLOT",
        "ig_scope_alloc", "ig_tsig_i32", "ig_get", "ig_set", "ig_app_run",
        "ig_win_toasts", "ig_win_palette", "ig_win_inspector",
        "IG_TEXT_ELLIPSIS", "auto_gutter", "ig_syntax_register_lang",
        "ig_trace_set_enabled", "ig_trace_write_json", "ig_backend_vtable_t",
        "ig_render_plan_compile", "ig_audit_window",
        "ig_a11y_check_focus_obscured", "ig_theme_set_reduced_motion",
        "IG_AUDIT_NON_TEXT_CONTRAST", "IG_AUDIT_FOCUS_OBSCURED",
        "IG_SHADER_CANVAS", "ig_shader_register", "ig_on_frame",
        "IG_ROUTER", "ig_router_go"
    };
    if (core_hdrs) {
        for (size_t i = 0u; i < sizeof(k_required_core_syms) / sizeof(k_required_core_syms[0]); i++) {
            if (strstr(core_hdrs, k_required_core_syms[i]) == NULL) {
                char msg[256];
                snprintf(msg, sizeof(msg), "Documented " IGNI_VERSION_TAG " core API '%s' missing from include/igni/core/*.h",
                         k_required_core_syms[i]);
                add_drift("include/igni/core", 0, "HEADER_DRIFT", msg);
            }
        }
    }

    char igni_path[512];
    snprintf(igni_path, sizeof(igni_path), "%s/bin/igni", root);
    if (access(igni_path, X_OK) != 0) {
        snprintf(igni_path, sizeof(igni_path), "%s/bin/musl/igni", root);
    }
    char *schema_txt = NULL;
    bool schema_from_src = false;
    if (access(igni_path, X_OK) == 0) {
        char *buf = (char *)malloc(262144u);
        if (buf) {
            char *argv[] = { igni_path, "schema", "--json", NULL };
            if (run_exec_capture(argv, buf, 262144u) == 0) schema_txt = buf;
            else free(buf);
        }
    }
    if (!schema_txt) {
        char src_p[512];
        snprintf(src_p, sizeof(src_p), "%s/tools/igni_schema.c", root);
        schema_txt = read_file_text(src_p);
        schema_from_src = true;
    }

    uint32_t schema_comp_count = 0u;
    uint32_t schema_tsv_rows = 0u;
    if (!schema_txt) {
        add_drift("tools/igni_schema.c", 0, "SCHEMA_MISSING", "Unable to inspect igni schema");
    } else {
        const char *cc_p = strstr(schema_txt, "\"component_count\"");
        if (cc_p) {
            const char *colon = strchr(cc_p, ':');
            if (colon) {
                colon++;
                while (*colon == ' ' || *colon == '\t') colon++;
                if (isdigit((unsigned char)*colon)) {
                    schema_comp_count = (uint32_t)strtoul(colon, NULL, 10);
                }
            }
        }
        if (!schema_from_src) {
            const char *ws_p = schema_txt;
            while ((ws_p = strstr(ws_p, "\"wiki_slug\"")) != NULL) {
                schema_tsv_rows++;
                ws_p += 11;
            }
        }
        bool has_ver = schema_from_src
            ? (strstr(schema_txt, "IGNI_VERSION") != NULL || strstr(schema_txt, IGNI_VERSION) != NULL)
            : (strstr(schema_txt, "\"version\": \"" IGNI_VERSION "\"") != NULL ||
               strstr(schema_txt, IGNI_VERSION) != NULL);
        if (!has_ver) {
            add_drift("igni schema", 0, "VERSION_DRIFT",
                      "igni schema version is not " IGNI_VERSION);
        }
        #define IG_DOC_CLI_NAME_(name, usage, cli_sum, site_sum) "igni " #name,
        static const char *const k_cli_cmds[] = {
            IG_CLI_COMMANDS(IG_DOC_CLI_NAME_)
        };
        #undef IG_DOC_CLI_NAME_
        for (size_t i = 0u; i < sizeof(k_cli_cmds) / sizeof(k_cli_cmds[0]); i++) {
            if (strstr(schema_txt, k_cli_cmds[i]) == NULL) {
                char msg[256];
                snprintf(msg, sizeof(msg), "igni schema missing CLI subcommand '%s' from tools/igni_cli_catalog.h",
                         k_cli_cmds[i]);
                add_drift("igni schema", 0, "SCHEMA_DRIFT", msg);
            }
        }
        static const char *const k_schema_must_have[] = {
            "ig_scope_alloc", "IG_REACTIVE_SLOT", "ig_app_run",
            "IG_CODE_BLOCK", "IG_SHELL_CMD", "IG_SPLIT_PANE", "IG_VLIST",
            "IG_SHADER_CANVAS", "ig_shader_register", "ig_on_frame",
            "IG_TEXT_ELLIPSIS", "ig_syntax_register_lang",
            "--trace-json",
            "NON_TEXT_CONTRAST", "FOCUS_OBSCURED", "--reduced-motion"
        };
        for (size_t i = 0u; i < sizeof(k_schema_must_have) / sizeof(k_schema_must_have[0]); i++) {
            if (strstr(schema_txt, k_schema_must_have[i]) == NULL) {
                char msg[256];
                snprintf(msg, sizeof(msg), "igni schema missing " IGNI_VERSION_TAG " item '%s'", k_schema_must_have[i]);
                add_drift("igni schema", 0, "SCHEMA_DRIFT", msg);
            }
        }
        char home_path[512], copy_path[512];
        snprintf(home_path, sizeof(home_path), "%s/examples/flagship_site/site_view_home.h", root);
        snprintf(copy_path, sizeof(copy_path), "%s/examples/flagship_site/site_copy_data.h", root);
        char *home_txt = read_file_text(home_path);
        char *copy_txt = read_file_text(copy_path);
        if (home_txt || copy_txt) {
            bool home_ok = home_txt && strstr(home_txt, "igni_cli_catalog.h") != NULL &&
                           strstr(home_txt, "IG_CLI_COMMANDS(") != NULL;
            bool copy_ok = copy_txt && strstr(copy_txt, "igni_cli_catalog.h") != NULL &&
                           strstr(copy_txt, "IG_CLI_COMMANDS(") != NULL &&
                           home_txt && strstr(home_txt, "home_cli_cmd") != NULL;
            if (!home_ok && !copy_ok) {
                add_drift("examples/flagship_site/site_view_home.h", 0, "HOME_CLI_DRIFT",
                          "Home CLI showcase must include tools/igni_cli_catalog.h and expand IG_CLI_COMMANDS(...)");
            }
            free(home_txt);
            free(copy_txt);
        }
    }

    check_live_metrics_and_docs(root, schema_comp_count, schema_tsv_rows);

    {
        char gen_path[512], api_hdr[512];
        snprintf(gen_path, sizeof(gen_path), "%s/bin/gen_api_docs", root);
        snprintf(api_hdr, sizeof(api_hdr), "%s/examples/flagship_site/site_api_data.h", root);
        if (access(api_hdr, R_OK) != 0) {
            add_drift(api_hdr, 0, "API_DOCS_MISSING", "Missing auto-generated site_api_data.h (run `make update-api-docs`)");
        } else if (access(gen_path, X_OK) == 0) {
            char *argv[] = { gen_path, "--root", (char *)root, "--out", api_hdr, "--check", NULL };
            char obuf[256] = "";
            if (run_exec_capture(argv, obuf, sizeof(obuf)) != 0) {
                add_drift(api_hdr, 0, "API_DOCS_DRIFT",
                          "site_api_data.h is out of date with core headers (run `make update-api-docs`)");
            }
        }
    }

    check_sdk_web_hygiene(root);
    check_rebrand_drift(root);
    check_component_registry_drift(root, schema_from_src ? NULL : schema_txt);
    check_docs_and_api_drift(root);
    check_shader_ubo_drift(root);
    check_public_sdk_consumer_headers(root);
    check_native_hello_opt_in_leak(root);
    check_sdk_wasm_caps_and_chunks(root, false);

    free(schema_txt);
    free(core_hdrs);
}

int main(int argc, char **argv) {
    g_drift_count = 0;
    bool json = false;
    bool check_wasm_chunks = false;
    const char *root = ".";

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0) {
            json = true;
        } else if (strcmp(argv[i], "--check-wasm-chunks") == 0) {
            check_wasm_chunks = true;
        } else if (strcmp(argv[i], "--skip-native-deps") == 0) {
            /* accepted no-op for CI convenience */
        } else if (strcmp(argv[i], "--root") == 0 && i + 1 < argc) {
            root = argv[++i];
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: check_sdk_drift [--json] [--root <dir>] [--check-wasm-chunks]\n");
            return 0;
        } else {
            fprintf(stderr, "check_sdk_drift: unknown option '%s'\n", argv[i]);
            return 1;
        }
    }

    if (check_wasm_chunks) {
        check_sdk_wasm_caps_and_chunks(root, true);
    } else {
        run_sdk_drift_checks(root);
    }

    bool ok = (g_drift_count == 0);
    if (json) {
        printf("{\"ok\":%s,\"version\":\"" IGNI_VERSION "\",\"drift_count\":%d,\"drift\":[",
               ok ? "true" : "false", g_drift_count);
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
        printf("Igni " IGNI_VERSION_TAG " SDK Drift Check: %s (%d issue%s)\n",
               ok ? "PASS" : "FAIL", g_drift_count, g_drift_count == 1 ? "" : "s");
        for (int i = 0; i < g_drift_count; i++) {
            printf("  %s:%d [%s] %s\n",
                   g_drift[i].file, g_drift[i].line, g_drift[i].kind, g_drift[i].detail);
        }
    }
    return ok ? 0 : 1;
}
