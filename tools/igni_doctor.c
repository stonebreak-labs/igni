/*
 * igni doctor — Pure-C11 Toolchain Diagnostics & Zero-Drift Auditor
 *
 * Checks local C11/Wayland/Vulkan/WASM toolchain availability AND (--check-drift)
 * verifies ZERO retired Clay symbols, ZERO legacy separate-CLI references,
 * ZERO header/doc/skill/schema drift across include/igni/core headers,
 * skills SKILL.md files, DESIGN-SYSTEM.md, BACKEND-GUIDE.md, `igni schema`,
 * and pure-C11 Web-Shell structural hygiene on site/index.html + site/igni_host.js.
 * Zero Python, zero system()/popen().
 *
 * Modular layout (every file < 1,000 lines):
 *   - tools/igni_doctor_common.h : shared state, toolchain checks, file/text helpers
 *   - tools/igni_doctor_web.h    : mobile web shell, thin-host JS & discovery hygiene
 *   - tools/igni_doctor_drift.h  : live metrics, docs, rebrand & component-registry drift
 *   - tools/igni_doctor_wasm.h   : WASM/binary footprint caps, leak tripwires & chunk contract
 *   - tools/igni_doctor_docs.h   : docs & API drift checks
 *   - tools/igni_doctor_ubo.h    : IgShaderUbo field-comment drift checks
 *   - tools/igni_doctor.c        : top-level drift runner & `igni_cmd_doctor()` CLI entrypoint
 *
 * Usage:
 *   igni doctor [--check-drift] [--json] [--root <dir>]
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
#include "igni_doctor_drift.h"
#include "igni_doctor_wasm.h"
#include "igni_doctor_docs.h"
#include "igni_doctor_ubo.h"

static void run_drift_checks(const char *root) {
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

    /* Verify release-facing surfaces match IGNI_VERSION_TAG */
    check_file_contains_version(root, "README.md", IGNI_VERSION_TAG);
    check_file_contains_version(root, "ROADMAP.md", IGNI_VERSION_TAG);

    /* Verify key core APIs documented in skills/docs actually exist in core headers */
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

    /* Verify `igni schema` consistency against IGNI_VERSION & core headers */
    char igni_path[512];
    snprintf(igni_path, sizeof(igni_path), "%s/bin/igni", root);
    char *schema_txt = NULL;
    bool schema_from_src = false;
    if (access(igni_path, X_OK) != 0) {
        ssize_t n = readlink("/proc/self/exe", igni_path, sizeof(igni_path) - 1u);
        if (n > 0) igni_path[n] = '\0';
        else igni_path[0] = '\0';
    }
    if (igni_path[0] && access(igni_path, X_OK) == 0) {
        char *buf = (char *)malloc(262144u);
        if (buf) {
            char *argv[] = { igni_path, "schema", NULL };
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
        const size_t k_cli_cmd_count = sizeof(k_cli_cmds) / sizeof(k_cli_cmds[0]);
        for (size_t i = 0u; i < k_cli_cmd_count; i++) {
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
        /* Ensure the Home CLI showcase card generates subcommands directly from tools/igni_cli_catalog.h */
        char home_path[512];
        snprintf(home_path, sizeof(home_path), "%s/examples/flagship_site/site_view_home.h", root);
        char *home_txt = read_file_text(home_path);
        if (home_txt) {
            if (strstr(home_txt, "igni_cli_catalog.h") == NULL ||
                strstr(home_txt, "IG_CLI_COMMANDS(") == NULL) {
                add_drift("examples/flagship_site/site_view_home.h", 0, "HOME_CLI_DRIFT",
                          "Home CLI showcase must include tools/igni_cli_catalog.h and expand IG_CLI_COMMANDS(...)");
            }
            free(home_txt);
        }
    }

    /* Scan all flagship site views, tools, benchmarks header & docs for metric drift */
    check_live_metrics_and_docs(root, schema_comp_count, schema_tsv_rows);

    /* Verify auto-generated API docs (site_api_data.h) match core headers when bin/gen_api_docs is built */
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

    check_web_shell_hygiene(root);
    check_rebrand_drift(root);
    check_component_registry_drift(root, schema_from_src ? NULL : schema_txt);
    check_docs_and_api_drift(root);
    check_shader_ubo_drift(root);
    check_wasm_chunk_contract(root, false);

    free(schema_txt);
    free(core_hdrs);
}

int igni_cmd_doctor(int argc, char **argv) {
    g_check_count = 0;
    g_drift_count = 0;
    bool check_drift = false;
    bool check_wasm_chunks = false;
    bool skip_native_deps = false;
    bool json = false;
    const char *root = ".";

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--check-drift") == 0) {
            check_drift = true;
        } else if (strcmp(argv[i], "--check-wasm-chunks") == 0) {
            check_wasm_chunks = true;
        } else if (strcmp(argv[i], "--skip-native-deps") == 0 ||
                   strcmp(argv[i], "--ci-skip-gpu") == 0) {
            skip_native_deps = true;
        } else if (strcmp(argv[i], "--json") == 0) {
            json = true;
        } else if (strcmp(argv[i], "--root") == 0 && i + 1 < argc) {
            root = argv[++i];
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: igni doctor [--check-drift] [--check-wasm-chunks] [--skip-native-deps|--ci-skip-gpu] [--json] [--root <dir>]\n");
            return 0;
        }
    }

    if (check_wasm_chunks && !check_drift) {
        check_wasm_chunk_contract(root, true);
        bool ok = (g_drift_count == 0);
        if (json) {
            printf("{\"ok\":%s,\"drift_count\":%d,\"drift\":[", ok ? "true" : "false", g_drift_count);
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
            printf("WASM Chunk Contract: %s (%d issue%s)\n",
                   ok ? "PASS" : "FAIL", g_drift_count, g_drift_count == 1 ? "" : "s");
            for (int i = 0; i < g_drift_count; i++) {
                printf("  %s [%s] %s\n", g_drift[i].file, g_drift[i].kind, g_drift[i].detail);
            }
        }
        return ok ? 0 : 1;
    }

    run_toolchain_checks(skip_native_deps);
    if (check_drift) run_drift_checks(root);

    bool req_ok = true;
    for (int i = 0; i < g_check_count; i++) {
        if (g_checks[i].required && !g_checks[i].ok) req_ok = false;
    }
    bool overall_ok = req_ok && (!check_drift || g_drift_count == 0);

    if (json) {
        printf("{\"ok\":%s,\"version\":\"" IGNI_VERSION "\",\"toolchain_ok\":%s,\"drift_checked\":%s,\"drift_count\":%d,\"checks\":[",
               overall_ok ? "true" : "false",
               req_ok ? "true" : "false",
               check_drift ? "true" : "false",
               g_drift_count);
        for (int i = 0; i < g_check_count; i++) {
            if (i > 0) putchar(',');
            printf("{\"name\":"); json_str(g_checks[i].name);
            printf(",\"ok\":%s,\"required\":%s,\"detail\":",
                   g_checks[i].ok ? "true" : "false",
                   g_checks[i].required ? "true" : "false");
            json_str(g_checks[i].detail);
            putchar('}');
        }
        printf("],\"drift\":[");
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
        if (check_drift) {
            printf("\nDrift Check: %s (%d issue%s)\n",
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
