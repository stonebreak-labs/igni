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

#if defined(IG_BENCH_COMPONENT_COUNT_STR) && defined(IG_BENCH_SKILL_COUNT_STR) && defined(IG_BENCH_DOC_MS_STR)
#define IG_CLI_DOC_SUMMARY_ \
    "Offline " IG_BENCH_DOC_MS_STR " batched TOON/JSON reference for C11 structs, enums, callbacks, " IG_BENCH_COMPONENT_COUNT_STR " widgets & " IG_BENCH_SKILL_COUNT_STR " skills"
#define IG_CLI_DOC_SITE_SUMMARY_ \
    "Read offline C11 types, API docs, widgets & skills in " IG_BENCH_DOC_MS_STR
#else
#define IG_CLI_DOC_SUMMARY_ \
    "Offline batched TOON/JSON reference for C11 structs, enums, callbacks, widgets & skills"
#define IG_CLI_DOC_SITE_SUMMARY_ \
    "Read offline C11 types, API docs, widgets & skills fast"
#endif

#define IG_CLI_COMMANDS(X) \
    /* Everyday Loop (TOON-first default; --json for lossless RFC 8259 JSON) */ \
    X(index, \
      "index [outline <file>|find|refs|callers|callees|signals|includes] [args] [--json]", \
      "Pure-C11 static analysis: map, outlines, semantic refs, call graph, signal dataflow & #include graph", \
      "Static C11 map, refs, call graph, signal flow & includes") \
    X(init, \
      "init <dir> [--template hello|dashboard|editor] [--blueprint <name>] [--canonical]", \
      "Scaffold a pure-C11 Igni project + standalone Makefile (<igni/short.h> default, 5 blueprints)", \
      "Scaffold a starter app or 1 of 5 production blueprints") \
    X(build, \
      "build [path] [--release|--mod|--wasm] [--strict] [-I <dir>] [-l <lib>] [--out <path>] [--json]", \
      "Zero-config multi-TU (#include discovery across -I) -O0 native, --release, --mod .so & --wasm builder", \
      "Build multi-TU native, release, .so module, or chunked WASM") \
    X(run, \
      "run [path] [--release|--wasm] [--port <N>] [-- app_args...]", \
      "Incrementally build and run a native app directly (or serve --wasm locally)", \
      "Incrementally build and launch native or WASM app") \
    X(workbench, \
      "workbench (<app_dir|entry.c> | --module <mod.so> | --shader <file.frag>) [-I <dir>] [-l <lib>] [--bare] [--live|--detach]", \
      "Live .so & GLSL 450 hot-reload studio with Inspector, review pins & live PERF cycle badge", \
      "Live .so & GLSL hot-reload studio with Inspector & PERF badge") \
    X(check, \
      "check <app-dir|bin|mod.so> [--routes <list>] [--size <WxH>] [--journey <file.ctl>] [--backdrop <png>] [--ref <png>] [--wasm <dir>] [--stress-text] [--json]", \
      "One-command gate for dirs/bins/.so: build + strict lint + verify + dynamic perf-smell audit + contact_sheet.png", \
      "Build, lint, verify, perf-smell audit & stitch contact_sheet.png") \
    X(lint, \
      "lint [--json] [--strict-hygiene] [--max-file-lines N] [--max-fn-lines N] <files-or-dirs...>", \
      "Recursive token-aware design-system, build-time perf-smell (effect cycles, hot allocs, hover alpha) & isolation C11 linter", \
      "Catch effect cycles, hover-alpha flashes, UI-thread IO & leaks") \
    X(verify, \
      "verify --bin <app> [--view \"name:args\" ...] [--dpi S,...] [--stress-text] [--wasm <site_dir> [--routes r1,r2]]", \
      "Parallel warm-worker WCAG/overflow/--stress-text matrix & multi-route Native-vs-Browser WASM parity", \
      "Test viewports, DPI, stress-text, themes & WASM parity") \
    X(audit, \
      "audit --bin <app> [--explore] [--dynamic-gate] [--routes ...] [--backdrop <png>] [--screenshots-dir <dir>]", \
      "Multi-route headless audit: WCAG, Dark<->Light roundtrip, flicker, hover flash, idle wakeups & thrash gates", \
      "Crawl routes & overlays for WCAG, flicker & render-loop smells") \
    X(ctl, \
      "ctl [run --bin <app> | [--sock <path>] [--audit-each] [--keep-going] --cmd \"...\" | <cmd...>]", \
      "Playwright-grade live socket driver (auto-connects to Workbench), assertions, perf telemetry & filmstrips", \
      "Drive live windows, perf telemetry, assertions & filmstrips") \
    /* Reference & Health */ \
    X(doc, \
      "doc [short|list|api|show <t1> <t2>...|search|skills] [query]", \
      IG_CLI_DOC_SUMMARY_, \
      IG_CLI_DOC_SITE_SUMMARY_) \
    X(doctor, \
      "doctor [--wasm <site_dir>] [--skip-native-deps] [--json]", \
      "Local C11/Wayland/Vulkan/WASM toolchain diagnostics & app web-shell/chunk health check", \
      "Verify your local toolchain and WASM web-shell health") \
    X(schema, \
      "schema [--compact|--json] [--component|--tokens|--cli]", \
      "Queryable TOON/JSON catalog of widgets, tokens, flags & audit rules", \
      "Export a TOON/JSON catalog of widgets, tokens, and rules") \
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
