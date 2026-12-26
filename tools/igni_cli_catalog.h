#ifndef IGNI_CLI_CATALOG_H
#define IGNI_CLI_CATALOG_H

/*
 * Single-source-of-truth Igni CLI subcommand catalog (Pure ISO C11, zero OS headers).
 *
 * Ordered by everyday developer & agent workflow first, specialized tools second:
 *   1. Everyday Loop     (index, init, build, run, workbench, check, lint, verify, audit, ctl)
 *   2. Reference & Health (doc, doctor, schema)
 *   3. Specialized Tools  (shader, learn)
 *
 * X(name, usage, cli_summary, site_summary)
 *   - name:         unquoted subcommand identifier (e.g. init -> "init", igni_cmd_init)
 *   - usage:        CLI usage pattern for `igni --help`
 *   - cli_summary:  detailed terminal summary for `igni --help`
 *   - site_summary: crisp 1-line summary for the Home CLI showcase card
 */

#if defined(IG_BENCH_COMPONENT_COUNT_STR) && defined(IG_BENCH_SKILL_COUNT_STR)
#define IG_CLI_DOC_SUMMARY_ \
    "Offline <2ms terminal reference for API docs, " IG_BENCH_COMPONENT_COUNT_STR " widgets & " IG_BENCH_SKILL_COUNT_STR " skills"
#else
#define IG_CLI_DOC_SUMMARY_ \
    "Offline <2ms terminal reference for API docs, widgets & skills"
#endif

#define IG_CLI_COMMANDS(X) \
    /* Everyday Loop */ \
    X(index, \
      "index [outline <file>|find <query>] [dir] [--json]", \
      "Sub-15ms pure-C11 codebase map, outline, route, shader & UI-label lookup", \
      "Map files, outlines, routes, shaders & UI labels in <15ms") \
    X(init, \
      "init <dir> [--template hello|dashboard|editor] [--blueprint <name>] [--canonical]", \
      "Scaffold a pure-C11 Igni project (<igni/short.h> default, 3 templates & 5 blueprints)", \
      "Scaffold a starter app or 1 of 5 production blueprints") \
    X(build, \
      "build [path] [--release|--mod|--wasm] [--out <path>] [--sdk <dir>] [--verbose] [--json]", \
      "Sub-second -O0 native, --release, --mod .so, or --wasm builder (auto shaders/*.frag & chunks/*.c)", \
      "Build native, release, .so module, or auto-chunked WASM") \
    X(run, \
      "run [path] [--release|--wasm] [--port <N>] [-- app_args...]", \
      "Incrementally build and run a native app directly (or serve --wasm locally)", \
      "Incrementally build and launch native or WASM app") \
    X(workbench, \
      "workbench (<app_dir> | --module <mod.so> | --shader <file.frag>) [--live]", \
      "Zero-config sub-second .so & live GLSL 450 hot-reload studio with Inspector, pins & A/B review", \
      "Live .so & GLSL shader hot-reload studio with Inspector & pins") \
    X(check, \
      "check <app-dir-or-bin> [--routes <list>] [--size <WxH>] [--app-arg <arg>] [--ref <png-or-dir>] [--wasm <site-dir>] [--stress-text] [--screenshots-dir <dir>] [--json]", \
      "One-command gate: build + lint + verify + chaos/menu/reopen/jitter + explore + Contact-Sheet PNG", \
      "Build, lint, stress-verify, chaos-check & stitch 1 contact sheet") \
    X(lint, \
      "lint [--json] [--strict-hygiene] [--max-file-lines N] [--max-fn-lines N] <files...>", \
      "Token-aware static design-system, call-graph anti-slop, hygiene & core-isolation C11 linter", \
      "Catch raw pixels, demo bypasses, oversize views & OS leaks") \
    X(verify, \
      "verify --bin <app> [--view \"name:args\" ...] [--dpi S,...] [--stress-text] [--wasm <site_dir> [--routes r1,r2]]", \
      "Parallel warm-worker WCAG/overflow/--stress-text matrix & multi-route Native-vs-Browser WASM parity", \
      "Test viewports, DPI, stress-text, themes & WASM parity") \
    X(audit, \
      "audit --bin <app> [--explore] [--routes ...] [--screenshots-dir <dir>]", \
      "Multi-route headless audit, Dark<->Light roundtrip, flicker & --explore (with overlay capture)", \
      "Crawl routes & overlays for WCAG, flicker & theme roundtrip") \
    X(ctl, \
      "ctl [run --bin <app> | --sock <path> <cmd...>]", \
      "Playwright-grade live socket driver, assertions & PNG diff/filmstrip", \
      "Drive live windows, touch swipes, assertions & PNG diffs") \
    /* Reference & Health */ \
    X(doc, \
      "doc [list|api|show|search|skills] [query]", \
      IG_CLI_DOC_SUMMARY_, \
      "Read offline API docs, widgets, and skills in <2 ms") \
    X(doctor, \
      "doctor [--wasm <site_dir>] [--skip-native-deps] [--json]", \
      "Local C11/Wayland/Vulkan/WASM toolchain diagnostics & app web-shell/chunk health check", \
      "Verify your local toolchain and WASM web-shell health") \
    X(schema, \
      "schema [--compact|--json] [--component|--tokens|--cli]", \
      "Queryable RFC 8259 JSON catalog of widgets, tokens, flags & audit rules", \
      "Export a JSON catalog of widgets, tokens, and rules") \
    /* Specialized Tools */ \
    X(shader, \
      "shader <init|check|compile> [args...]", \
      "Single-source GLSL 450 linter, WGSL/WebGL2/SPIR-V transpiler & DEFLATE packer", \
      "Compile one GLSL 450 shader for Vulkan, WebGPU & WebGL2") \
    X(learn, \
      "learn <ingest|propose> [--ledger <path>] [--json]", \
      "Failure-to-guardrail JSONL ledger generating SKILL.md & test proposals", \
      "Turn failed audits into reusable lint guardrails")

#endif /* IGNI_CLI_CATALOG_H */
