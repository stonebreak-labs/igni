#ifndef IGNI_CLI_CATALOG_H
#define IGNI_CLI_CATALOG_H

/*
 * Single-source-of-truth Igni CLI subcommand catalog (Pure ISO C11, zero OS headers).
 *
 * Ordered by everyday developer workflow first, specialized tools second:
 *   1. Everyday Loop     (init, workbench, lint, verify, audit, ctl)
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
    X(init, \
      "init <hello|dashboard|editor> <dir>", \
      "Scaffold a pure-C11 Igni project (hello, dashboard, or editor)", \
      "Scaffold a hello, dashboard, or editor project") \
    X(build, \
      "build [path] [--release|--mod|--wasm] [--out <path>] [--sdk <dir>] [--verbose] [--json]", \
      "Build pure-C11 native, release, workbench .so, or freestanding wasm32 projects (auto-compiles shaders/*.frag)", \
      "Build native, release, .so module, or freestanding WASM") \
    X(run, \
      "run [path] [--release|--wasm] [--port <N>] [-- app_args...]", \
      "Incrementally build and run a native app directly (or serve --wasm locally)", \
      "Incrementally build and launch native or WASM app") \
    X(workbench, \
      "workbench (--module <mod.so> | --shader <file.frag>) [--watch <dir>]", \
      "Sub-second .so & live GLSL 450 shader hot-reload studio with Inspector, pins & A/B review", \
      "Live .so & GLSL shader hot-reload studio with Inspector & pins") \
    X(lint, \
      "lint [--json] <files...>", \
      "Token-aware static design-system & core-isolation C11 linter", \
      "Catch raw pixels, hardcoded colors, and OS leaks") \
    X(verify, \
      "verify --bin <app> [--view \"name:args\" ...] [--dpi S,...] [--wasm <site_dir> [--routes r1,r2]]", \
      "Parallel warm-worker WCAG/overflow matrix (--dpi) & multi-route Native-vs-Browser WASM parity (--wasm --routes)", \
      "Test viewports, DPI, fonts, themes & WASM parity") \
    X(audit, \
      "audit --bin <app> [--explore] [--routes ...]", \
      "Multi-route headless audit, Dark<->Light roundtrip, flicker & --explore", \
      "Crawl routes for WCAG, flicker, and theme roundtrip") \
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
      "doctor [--check-drift] [--json] [--root <dir>]", \
      "Local toolchain diagnostics & zero-drift header/doc/skill/schema/WASM check", \
      "Verify your toolchain and catch doc or WASM chunk drift") \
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
