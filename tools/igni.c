/*
 * bin/igni — Unified Pure-C11 Igni CLI Toolchain (Stonebreak Labs)
 *
 * Single native executable (plus static zero-dependency `bin/musl/igni`)
 * dispatching all 11 developer, shader, verification & agent-native commands directly
 * in-process — zero wrapper shims, zero Python, zero shell delegation.
 */
#define _POSIX_C_SOURCE 200809L

#include "igni_cmds.h"
#include "../examples/flagship_site/site_benchmarks_data.h"
#include "igni_cli_catalog.h"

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
            printf("Usage: igni workbench (--module <path.so> | --shader <path.frag>) [--watch <file_or_dir> ... --build-cmd \"<cmd>\"]\n"
                   "       [--ctl-sock PATH | --live] [--headless] [--size WxH] [--font-size N] [--dark|--light]\n\n"
                   "Note: `igni workbench` requires the native Wayland+Vulkan build (bin/igni).\n"
                   "      Build it with `make tools`.\n");
            return 0;
        }
    }
    fprintf(stderr,
            "igni workbench: requires the native Wayland+Vulkan build (bin/igni).\n"
            "This static musl binary (bin/musl/igni) ships all 10 headless CLI commands.\n"
            "Build the native binary with: make tools\n");
    return 1;
}
#endif

#define IGNI_CLI_ENTRY_(name, usage, cli_sum, site_sum) \
    { #name, (usage), (cli_sum), igni_cmd_##name },

static const igni_cmd_entry_t k_cmds[] = {
    IG_CLI_COMMANDS(IGNI_CLI_ENTRY_)
};
#undef IGNI_CLI_ENTRY_

_Static_assert(sizeof(k_cmds) / sizeof(k_cmds[0]) == IG_BENCH_TOOL_COUNT,
               "k_cmds must stay in sync with IG_BENCH_TOOL_COUNT");

static const size_t k_cmd_count = sizeof(k_cmds) / sizeof(k_cmds[0]);

int igni_cmd_check(int argc, char **argv);
static const igni_cmd_entry_t k_check_cmd = {
    "check",
    "check <app-dir-or-bin> [--routes <list>] [--wasm <site-dir>] [--stress-text] [--screenshots-dir <dir>] [--contact-sheet <path.png>] [--release] [--sdk <dir>] [--json]",
    "One-command gate: build + lint + verify + audit --explore + contact sheet",
    igni_cmd_check
};

extern int igni_cmd_index(int argc, char **argv);
static const igni_cmd_entry_t k_index_cmd = {
    "index",
    "index [outline <file>|find <query>] [dir] [--json]",
    "Sub-15ms pure-C11 codebase map, outline, route, shader & UI-label lookup",
    igni_cmd_index
};

static const igni_cmd_entry_t *find_cmd(const char *name) {
    if (!name || !name[0]) return NULL;
    if (strcmp(name, k_check_cmd.name) == 0) return &k_check_cmd;
    if (strcmp(name, k_index_cmd.name) == 0) return &k_index_cmd;
    for (size_t i = 0u; i < k_cmd_count; i++) {
        if (strcmp(k_cmds[i].name, name) == 0) return &k_cmds[i];
    }
    return NULL;
}

static void print_version(void) {
    printf("igni %s (Igni pure-C11 toolchain — Stonebreak Labs)\n", IGNI_VERSION);
}

static void print_help(void) {
    printf("igni %s — Unified Pure-C11 Toolchain for Igni (Stonebreak Labs)\n\n"
           "Usage:\n"
           "  igni <command> [args...]\n"
           "  igni help [command]\n"
           "  igni --version | -V\n\n"
           "Commands:\n",
           IGNI_VERSION);
    for (size_t i = 0u; i < k_cmd_count; i++) {
        printf("  %-11s %s\n", k_cmds[i].name, k_cmds[i].summary);
    }
    printf("  %-11s %s\n", k_check_cmd.name, k_check_cmd.summary);
    printf("  %-11s %s\n", k_index_cmd.name, k_index_cmd.summary);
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
