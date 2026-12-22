/*
 * bin/igni — Unified Pure-C11 Ignite UI CLI Toolchain (Stonebreak Labs)
 *
 * Single native executable (plus static zero-dependency `bin/musl/igni`)
 * dispatching all 10 developer, verification & agent-native commands directly
 * in-process — zero wrapper shims, zero Python, zero shell delegation.
 */
#define _POSIX_C_SOURCE 200809L

#include "igni_cmds.h"
#include "../examples/flagship_site/site_benchmarks_data.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef int (*igni_cmd_fn)(int argc, char **argv);

typedef struct {
    const char *name;
    const char *usage;
    const char *summary;
    igni_cmd_fn fn;
} igni_cmd_entry_t;

#ifdef IGNI_HEADLESS_ONLY
int igni_cmd_workbench(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: igni workbench --module <path.so> [--watch <file_or_dir> ... --build-cmd \"<cmd>\"]\n"
                   "       [--ctl-sock PATH | --live] [--headless] [--size WxH] [--font-size N] [--dark|--light]\n\n"
                   "Note: `igni workbench` requires the native Wayland+Vulkan build (bin/igni).\n"
                   "      Build it with `make tools`.\n");
            return 0;
        }
    }
    fprintf(stderr,
            "igni workbench: requires the native Wayland+Vulkan build (bin/igni).\n"
            "This static musl binary (bin/musl/igni) ships all 9 headless CLI commands.\n"
            "Build the native binary with: make tools\n");
    return 1;
}
#endif

static const igni_cmd_entry_t k_cmds[] = {
    { "init",      "init <hello|dashboard|editor> <dir>",
      "Scaffold a pure-C11 Ignite UI project (hello, dashboard, or editor)",
      igni_cmd_init },
    { "lint",      "lint [--json] <files...>",
      "Token-aware static design-system & core-isolation C11 linter",
      igni_cmd_lint },
    { "verify",    "verify --bin <app> [--view \"name:args\" ...] [--dpi S,...] [--wasm <site_dir>]",
      "Parallel warm-worker WCAG/overflow matrix (--dpi) & Native-vs-Browser WASM parity (--wasm)",
      igni_cmd_verify },
    { "audit",     "audit --bin <app> [--explore] [--routes ...]",
      "Multi-route headless audit, Dark<->Light roundtrip, flicker & --explore",
      igni_cmd_audit },
    { "ctl",       "ctl [run --bin <app> | --sock <path> <cmd...>]",
      "Playwright-grade live socket driver, assertions & PNG diff/filmstrip",
      igni_cmd_ctl },
    { "workbench", "workbench --module <mod.so> [--watch <dir>]",
      "Sub-second .so hot-reload host with inotify rebuild & live Inspector",
      igni_cmd_workbench },
    { "doc",       "doc [list|show|search|skills] [query]",
      "Offline <2ms terminal reference for API docs, " IUI_BENCH_COMPONENT_COUNT_STR " widgets & " IUI_BENCH_SKILL_COUNT_STR " skills",
      igni_cmd_doc },
    { "schema",    "schema [--compact|--json] [--component|--tokens|--cli]",
      "Queryable RFC 8259 JSON catalog of widgets, tokens, flags & audit rules",
      igni_cmd_schema },
    { "doctor",    "doctor [--check-drift] [--json] [--root <dir>]",
      "Local toolchain diagnostics & zero-drift header/doc/skill/schema check",
      igni_cmd_doctor },
    { "learn",     "learn <ingest|propose> [--ledger <path>] [--json]",
      "Failure-to-guardrail JSONL ledger generating SKILL.md & test proposals",
      igni_cmd_learn },
};

static const size_t k_cmd_count = sizeof(k_cmds) / sizeof(k_cmds[0]);

static const igni_cmd_entry_t *find_cmd(const char *name) {
    if (!name || !name[0]) return NULL;
    for (size_t i = 0u; i < k_cmd_count; i++) {
        if (strcmp(k_cmds[i].name, name) == 0) return &k_cmds[i];
    }
    return NULL;
}

static void print_version(void) {
    printf("igni %s (Ignite UI pure-C11 toolchain — Stonebreak Labs)\n", IGNI_VERSION);
}

static void print_help(void) {
    printf("igni %s — Unified Pure-C11 Toolchain for Ignite UI (Stonebreak Labs)\n\n"
           "Usage:\n"
           "  igni <command> [args...]\n"
           "  igni help [command]\n"
           "  igni --version | -V\n\n"
           "Commands:\n",
           IGNI_VERSION);
    for (size_t i = 0u; i < k_cmd_count; i++) {
        printf("  %-11s %s\n", k_cmds[i].name, k_cmds[i].summary);
    }
    printf("\nRun `igni help <command>` or `igni <command> --help` for detailed flags.\n");
}

int main(int argc, char **argv) {
    (void)signal(SIGPIPE, SIG_IGN);
    if (argc < 2) {
        print_help();
        return 0;
    }

    const char *cmd = argv[1];
    if (strcmp(cmd, "-h") == 0 || strcmp(cmd, "--help") == 0) {
        print_help();
        return 0;
    }
    if (strcmp(cmd, "-V") == 0 || strcmp(cmd, "--version") == 0) {
        print_version();
        return 0;
    }
    if (strcmp(cmd, "help") == 0) {
        if (argc < 3) {
            print_help();
            return 0;
        }
        const igni_cmd_entry_t *target = find_cmd(argv[2]);
        if (!target) {
            fprintf(stderr, "igni: unknown command '%s' (run `igni --help` for usage)\n", argv[2]);
            return 2;
        }
        char help_flag[] = "--help";
        char *sub_argv[3] = { argv[0], help_flag, NULL };
        return target->fn(2, sub_argv);
    }

    const igni_cmd_entry_t *entry = find_cmd(cmd);
    if (!entry) {
        fprintf(stderr, "igni: unknown command '%s' (run `igni --help` for usage)\n", cmd);
        return 2;
    }

    int sub_argc = argc - 1;
    char **sub_argv = (char **)malloc((size_t)(sub_argc + 1) * sizeof(char *));
    if (!sub_argv) {
        fprintf(stderr, "igni: out of memory\n");
        return 1;
    }
    sub_argv[0] = argv[0];
    for (int i = 1; i < sub_argc; i++) {
        sub_argv[i] = argv[i + 1];
    }
    sub_argv[sub_argc] = NULL;

    int rc = entry->fn(sub_argc, sub_argv);
    free(sub_argv);
    return rc;
}
