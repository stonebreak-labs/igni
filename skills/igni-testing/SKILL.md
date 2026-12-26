---
name: igni-testing
description: >-
  Complete zero-browser, zero-Python pure-C11 developer & agent testing playbook for
  Igni v0.5.0. Enforces the single-production ig_channel_t trace/chaos replay law (zero
  demo_mode branches), mandatory --ref visual diffing when refs/ exists, deep call-graph
  anti-slop igni lint & SH011 checks, and one-command igni check (--stress-text, 1152 ms
  live-tick click gate, async chaos / menu-toggle / double-click idempotency / reopen
  toast-replay / 30 Hz shader temporal-jitter gates, rendered-pixel contrast audit,
  automatic opened-overlay capture & single Contact-Sheet PNG), backed by igni index,
  sub-second -O0 igni build, igni workbench --live/--detach, igni verify, igni audit,
  Playwright-grade igni ctl, igni learn, and igni doctor --wasm.
---

# Igni Testing Playbook

Every indexing, build, hot-reload, shader, and verification tool in Igni ships inside **one compiled pure-C11 binary (`bin/igni`, plus `642 KB` static `bin/musl/igni` for CI)** with machine-readable `--json` output — **zero browser, zero Node, and zero Python**.

> **Hard Boundary (`igni` vs. `make`):** `make` is strictly for building the Igni SDK (`libigni`, `bin/igni`, `bin/musl/igni`) and core unit tests (`make check`). **Every app build, `.so` hot-reload, WASM bundle, lint, and verification pass goes through `igni` (`igni index` -> `igni build` / `igni workbench <app> --live` -> `igni check`).**
>
> **Native-First / Zero Throwaway Browser Scripts:** Never write ad-hoc `.mjs` / Node / Playwright / Puppeteer / Python headless browser-automation scripts. Keep all interactive, state, and visual verification native-first (`igni check`, `igni workbench --live`, `igni ctl`, and pure-C11 sanitizer tests) and use `igni verify --wasm` for browser parity. If a feature can only be tested by driving a browser from JS, move the logic into pure C11 behind a pluggable transport rather than spawning a throwaway browser script.
>
> **Single Production Codepath (Zero `if (demo_mode)` Branches):** Never write in-app `if (demo_mode)` branches that mutate state in `0 ms`, synthesize 360 Hz sine waves, or skip real wire framing. Connect Workbench to the live backend when reachable (`ig_channel_posix_connect_or_replay`), and feed headless tests over the **exact same `ig_channel_t` boundary** using recorded real-world traces (`ig_channel_attach_replay_mem`) with realistic async latency (`150–600 ms` via `ig_chaos_cfg_t`) and real `30 Hz` stream cadence.
>
> **Mandatory `--ref` Parity When `refs/` Exists:** Whenever porting or refining a view that has incumbent Dark & Light captures under `refs/<target>/`, pass `--ref refs/<target>` to `igni check` and inspect the 3-column `[Reference | Current | Diff Heatmap]` contact sheet plus 1:1 close-up crops.

---

## 1. Primary Verification Gate: One-Shot `igni check` + Single Contact-Sheet PNG

Never write ad-hoc bash/`ctl` screenshot scripts or inspect 15 separate PNGs. Run **`igni check`** to execute the entire mechanical verification pipeline in one shot and produce **ONE labeled `contact_sheet.png`**:

```bash
# Primary verification command for any Igni app directory, .c file, or binary:
./bin/igni check <app> --stress-text --screenshots-dir /tmp/chk --json
# -> Inspect ONE image: read_file("/tmp/chk/contact_sheet.png")

# Optional: restrict routes, pass multi-mode binary args & popout size, stitch --ref diff, or check WASM parity
./bin/igni check examples/my-app --routes "/,#/components,#/docs" \
  --stress-text --screenshots-dir /tmp/chk --json
./bin/igni check ./bin/my-app --app-arg --library --size 420x560 --screenshots-dir /tmp/pop --json
./bin/igni check examples/my-app --ref ./refs/baseline.png --screenshots-dir /tmp/diff --json
./bin/igni check examples/my-app --wasm ./site --stress-text --screenshots-dir /tmp/chk --json
```

What `igni check` automates in one call:
1. **Incremental `-O0` Build (`igni build`):** Compiles changed sources (`.d` depfiles, auto `shaders/*.frag`, `< 1 s`) unless you pass an already-built binary. Pass `--release` only for final sign-off.
2. **Strict Hygiene, Call-Graph Anti-Off-Road & Anti-Demo-Bypass Lint (`igni lint --strict-hygiene`):** Enforces token/rem discipline, core isolation, 2+ call-hop helper analysis for reactive-slot widget remounts, anti-off-road primitives (first-party sliders, scaled vector strokes, declarative hover states), anti-demo-bypass and un-debounced `on_change` RPC checks, shader `SH011` anti-phase-jump checks, file size (`<= 1,000` lines), function size (`<= 220` lines), and bounded dynamic text.
3. **Hostile Dynamic-Text, Input/Placeholder & Overlay Stress (`igni verify --stress-text`):** Injects hostile unbroken strings (long paths, hashes, CJK/wide glyphs, multi-sentence labels) across viewports/fonts/themes to verify core `overflow-wrap: break-word`, `.max_lines` clamping, and uncapped floating overlay containment — while preserving author placeholders and fixed-format picker values (text fields, textareas, comboboxes, inline editors, disabled inputs, and numeric, date, and hex pickers) so any clipped placeholder or value fails deterministically as `TEXT_OVERFLOW`.
4. **Dynamic Live-Tick, Async Chaos, Menu-Toggle, Reopen & Shader-Jitter Gates:** Pumps `on_tick`, active timers, `on_frame`, and viewport resizes across `1152 ms` while holding hover and in-flight clicks (hard-failing tick remounts, cancelled clicks, or layout thrash); exercises context menu trigger re-click toggling and anchor survival under `350 ms` latency + `30 Hz` stream updates; verifies rapid double-click idempotency with single-toast assertions; tests root unmount/remount toast-replay suppression; and checks 8-frame `30 Hz` step shader temporal-jitter bounds.
5. **Stateful Exploration, Rendered-Pixel Shader/Vector Audit & Opened Overlays (`igni audit --explore`):** Crawls every route, clicks every interactive control and overlay trigger (modals, drawers, popovers, selects, menus), samples rendered framebuffer pixels over live `IG_SHADER_CANVAS`/`IG_IMAGE` backdrops and vector nodes across Dark & Light presets, asserts `0.0000%` Dark↔Light roundtrip and `0` steady-cursor flicker, captures screenshots of **all opened overlays**, and reports semantic defect **`"path"`** diagnostics.
6. **Single Labeled Contact Sheet & `--ref` 3-Column Visual Diff (`contact_sheet.png`):** Composites all route + overlay captures (or `[Reference | Current | Diff Heatmap]` with perceptual diff metrics when `--ref <png-or-dir>` is passed — mandatory whenever `refs/` holds baseline captures) into one labeled PNG so an AI agent or reviewer inspects everything in **1 image read**.

---

## 2. Live Hot-Reload Co-Development (`igni workbench <app> --live`)

For interactive layout, visual polish, and live user steering, run zero-config Workbench directly on your app directory:

```bash
# 1. Zero-config live studio: auto-builds fast -O0 .so (~0.8s) via `igni build --mod`
#    and hot-reloads in < 2 ms on save, preserving route and state (--live -> /tmp/igni-workbench.sock)
./bin/igni workbench <app> --live

# 1b. Non-blocking detached live studio for AI agents (implies --live, builds synchronously
#     so compile errors return non-zero immediately, waits for ctl readiness, prints JSON pid/sock/log)
./bin/igni workbench <app> --detach --json
#     Stop cleanly and unlink socket when finished:
./bin/igni ctl --sock /tmp/igni-workbench.sock quit

# 2. Collaborate live over --ctl-sock (Breakpoint Full/XS/SM/MD/LG, Zoom 100%/125%/150%,
#    Dark/Light, Element Inspector Ctrl+Shift+I, Review Pins Ctrl+Shift+C, A/B Review Ctrl+Shift+A):
./bin/igni ctl --sock /tmp/igni-workbench.sock workbench-status
./bin/igni ctl --sock /tmp/igni-workbench.sock comments --open
./bin/igni ctl --sock /tmp/igni-workbench.sock ab
./bin/igni ctl --sock /tmp/igni-workbench.sock route "#/studio"
./bin/igni ctl --sock /tmp/igni-workbench.sock reload
./bin/igni ctl --sock /tmp/igni-workbench.sock assert-audit
./bin/igni ctl --sock /tmp/igni-workbench.sock comment-resolve 1 "Fixed & verified via igni check."
```

Headless workbench verification works identically through `igni ctl run`:
```bash
./bin/igni build my-app --mod
./bin/igni ctl run --bin ./bin/igni --subcmd workbench --size 1280x760 \
  --cmd 'workbench-status; route "#/studio"; reload; workbench-status; assert-audit' \
  -- --module my-app/build/my_app_mod.so
```

### 2.1 Tight Collaborative Loops, A/B Review & Interactive Coverage Rules
- **Present copy & layout choices in A/B Review (`Ctrl+Shift+A`):** Register focused options with `ig_ab_register()` (0 = Original), inspect live scene-tree diff highlights and word diffs (`Alt+1..Alt+6`, `Hold to Peek Original`), read picks via `igni ctl ab`, bake winners in, and strip temporary hooks before sign-off.
- **Automated stateful exploration & mouse↔keyboard handoffs (zero Frame-0 blind spots):** Exercise every live interactive control, every opened overlay state (clamped inside its enclosing `ig_node_is_portal_root()` stage), and every mouse↔keyboard transition — asserting visible focus rings on keyboard-mode entry, zero silent `Tab`/`Shift+Tab` stalls, and zero WCAG/layout/portal violations in every reached state.
- **Exercise every host wrapper control:** When testing host shells like `igni workbench`, exercise *every* host toolbar button (`Full`/`XS`/`SM`/`MD`/`LG`, zoom presets, `Reload`, `Inspector`, `Comment`, `Pins`, `Theme`) in addition to the hosted app.
- **Zoom-crop text carets & inline code chips via `screenshot-node`:** Whenever modifying text inputs, `IG_TEXTAREA`, code editors, or `IG_PROSE` inline code chips, inspect a close-up `screenshot-node` crop to verify caret placement and pill punctuation clearance.

---

## 3. Static Design-System, Anti-Off-Road, Hygiene & Core-Isolation Lint (`igni lint`)

Token-aware multi-line C11 lexer checking `CORE_ISOLATION`, `NO_LEGACY_CLAY`, `RAW_PIXEL_BP`, `RAW_FIXED_PX`, `RAW_COLOR_LIT`, `DIM_FG_MUTED`, `CARD_RAW_BORDER`, `PIPE_CARET`, `SNPRINTF_SELF`, `ICON_BTN_NO_A11Y`, anti-off-road rules (`RAW_BOX_SLIDER`, `VECTOR_RAW_PX_STROKE`, `MANUAL_HOVER_BOILERPLATE`), plus **`--strict-hygiene`** rules (`DYNAMIC_TEXT_UNBOUNDED`, `COARSE_REACTIVE_SLOT`, `FILE_TOO_LARGE`, `FUNCTION_TOO_LARGE`):

```bash
./bin/igni lint --strict-hygiene --json examples/my-app/*.c examples/my-app/*.h
# Custom thresholds (defaults: --max-file-lines 1000 --max-fn-lines 220)
./bin/igni lint --strict-hygiene --max-file-lines 1000 --max-fn-lines 220 --json src/app/*.c
```

- Ignores comments and string literals automatically (zero false positives) and auto-detects `<igni/short.h>` across modular `<app>_<section>.h` sub-headers.
- Flags `RAW_BOX_SLIDER` (raw `IG_BOX`/`IG_ROW`/`IG_COL` pointer-drag scrubbers or manual `(ev->x - rect.x) / rect.w` / `paint_w_frac` math; exempts legitimate `IG_CANVAS_2D` `.on_hit`/`.on_pointer`/`.on_paint` handlers), `VECTOR_RAW_PX_STROKE` (`IG_STROKE_RAW_PX` / `IG_STROKE_LOCAL_PX` or `> 2.5f` stroke width in `<= 24×24` viewBox without `IG_STROKE_VIEWBOX`), and `MANUAL_HOVER_BOILERPLATE` (3+ imperative `ig_node_on()` pointer-state listeners instead of declarative `.interactive`).
- Flags `COARSE_REACTIVE_SLOT` (warning by default, error under `--strict-hygiene`) across 2+ helper call hops when a reactive-slot callback or its callees exceed `60` lines, mount widget loops or `>= 8` interactive controls, or remount heavy scroll, router, virtualized list/grid, 2D canvas, or custom shader views.
- Flags dual-codepath `if (demo_mode)` branches bypassing `ig_channel_t` and un-debounced `on_change` RPC calls on `IG_TEXTFIELD` (missing `.debounce_ms`), alongside `igni shader check` rule `SH011` catching raw `u_time_dpi.x * <uniform>` phase jumps.
- Flags `DYNAMIC_TEXT_UNBOUNDED` when reactive text (`IG_TEXT_BIND` / `.text_sig` / `.label_sig`) lacks `.wrap = true` (with optional `.max_lines`) or `.overflow = IG_TEXT_ELLIPSIS`.
- Flags `FILE_TOO_LARGE` (`> 1,000` lines) and `FUNCTION_TOO_LARGE` (`> 220` lines) with **feature-preserving modular split guidance**: NEVER delete features or controls to shrink line count — split logical sections into `#include`d `<app>_<section>.h` sub-headers, `chunks/<route>.c` route modules, or `static void mount_<section>(...)` helpers inside the fast single-TU unity build.
- Documented optical escape hatch (hardware/optical constants only): `/* ig-lint-ok: <reason> */`.

---

## 4. Deep Matrix, `--stress-text` & Native-vs-Browser Parity (`igni verify`)

When you need targeted multi-DPI sweeps or pre-release browser parity beyond `igni check`, run `igni verify` directly:

```bash
# Fractional-DPI + 200% WCAG zoom + hostile dynamic-text stress matrix
./bin/igni verify --json --bin ./bin/<app> \
  --view "home:--route /" --view "settings:--route #/settings" \
  --viewports 310x620,450x540,760x620,1040x700,1280x760 \
  --dpi 1.0,1.25,1.5 --fonts 12,16,20 --themes dark,light --wcag-200 --stress-text
```

`ig_audit_window()` enforces all runtime audit rules (`OVERFLOW_X`, `CHILD_OVERFLOW_X`, `CHILD_OVERFLOW_Y`, `TEXT_OVERFLOW`, `SIBLING_OVERLAP`, `CONTRAST_LOW`, `HIT_TARGET_SMALL`, `A11Y_LABEL_EMPTY`, `ARTWORK_DIMMED`, `FOCUS_OUT_OF_VIEW`, `NON_TEXT_CONTRAST`, `FOCUS_RING_CONTRAST`, `FOCUS_OBSCURED`, `HEADING_ORDER`, `DUPLICATE_LABEL`, `SURFACE_UNSEPARATED`, `CARD_CRAFT`, `THEME_LADDER`, `FORM_LABEL_UNBOUND`, `IMAGE_ALT_MISSING`) — including **Universal Portal-Root Containment**, **per-span `IG_PROSE` contrast**, and **semantic `"path"` diagnostics** on every finding.

### 4.1 Native-vs-Browser WASM Parity Gate (`igni verify --wasm <site_dir>`)

Save multi-browser parity for final pre-release sign-off (inner loops stay 100% browser-free):

```bash
# Build freestanding WASM + auto chunks/*.c first
./bin/igni build <app> --wasm --release

# Multi-route Native Vulkan vs Chromium (WebGL2 + WebGPU) & Zen/Firefox BiDi parity
./bin/igni verify --bin ./bin/<app> --wasm ./site \
  --routes "/,#/manifesto,#/components/shader-canvas,#/docs/igni-cli,#/benchmarks,#/studio" \
  --browser all --require-webgpu --json
```

Mechanically enforces in pure C11 (zero Node/Playwright/Python):
1. **Geometry Lockstep:** Matches visible named/role-bearing nodes between native `--dump-tree` (`--reduced-motion`) and `#ig-a11y-root` (`max_rect_delta <= 4.0px`, `0` missing interactive/landmark nodes).
2. **Zoom-Out DPR Guard:** Verifies `5800x3200 @ 0.375x` clamps canvas backing size within `ceil(w*dpr)+4 x ceil(h*dpr)+4`.
3. **Visual Pixel Parity:** Decodes native & browser PNGs in RAM (`ig_minipng_read_rgba_mem`), asserting full-frame RGB MAE `<= 9.0` and largest content region RGB MAE `<= 7.0`.
4. **Zero-Error Runtime & Lazy Chunks (`--routes`):** Asserts `0` console/WebGL/WGSL warnings, `0` eager `/chunks/*.wasm` fetches on `/`, and HTTP `200` on every lazy chunk route.

---

## 5. Standalone Audit & Playwright-Grade Socket Driver (`igni audit` / `igni ctl`)

Use `igni audit` directly when inspecting a specific route set, or `igni ctl run` for custom interactive regression tests (drag sliders, touch fling swipes, hover-delay tooltips, keyboard chords, exact 0-LSB PNG diffs):

```bash
# Standalone headless audit + opened-overlay capture + roundtrip + anti-flicker
./bin/igni audit --bin ./bin/<app> --size 1280x760 --explore --json --screenshots-dir /tmp/audit_pngs

# Targeted interactive journey (tooltip hover delay, slider drag, touch swipe, route nav)
./bin/igni ctl run --bin ./bin/<app> --size 1280x760 --dpi 1.25 --cmd '
  assert-audit;
  hover-label "Themes"; wait 100; assert-tooltip-hidden; wait 400; assert-tooltip-visible;
  move-sweep 1100 25 200 25 10 20; assert-tooltip-hidden;
  touch-swipe 640 520 640 160 12 16; wait 250;
  drag-label "Corner Radius" 0.2 0.85 12;
  assert-audit
'
```

Key `igni ctl` commands:
- **Discovery:** `locators [role|interactive|all]`, `tooltip`, `focus`, `scroll-info`, `clipboard`, `route [hash]`, `state`, `tree`, `audit`, `inspect`, `trace [on|off|clear]`.
- **Workbench Collab:** `workbench-status`, `reload`, `comments [--open]`, `comment-add`, `comment-resolve`, `ab`, `ab-select`, `ab-pick`, `ab-clear`.
- **Human Input:** `hover`/`hover-label`, `move-sweep`, `click`/`rclick`/`mclick`/`dblclick`, `drag`/`drag-label`/`drag-between`, native C11 core touch (`touch-down/move/up/cancel`, `touch-tap`, `touch-swipe`), `scroll`/`scroll-to-label`, `key`, `type`, `ime-preedit`, `wait <ms> [step_ms]`, `resize`, `dpi <scale>`, `font <px>`, `theme`.
- **Visual & Assertions:** `screenshot`, `screenshot-node <label> <out.png> [pad]`, `screenshot-full <out.png>`, `diff <a.png> <b.png>`, `filmstrip`, `assert-visible`, `assert-cursor`, `assert-tooltip-hidden`/`visible`, `assert-pixel-changed`, `assert-audit`, `check-flicker`, `roundtrip-theme`, `assert-zero-layout`.
- **Async Waits:** `wait-visible [--exact] <label> [timeout_ms]` (`wait-for`) and `wait-hidden [--exact] <label> [timeout_ms]` (`wait-gone`) poll visible locators every `50 ms` while pumping headless timers and `ig_async_drain` (default `10000 ms`, crisp JSON result/timeout).
- **Causal Tracing:** Run `./bin/<app> --trace-json --size 800x600` to inspect exact `signal_write -> node_dirty -> layout_solve -> render_compile` causality.

---

## 6. Failure-to-Guardrail Ledger & Toolchain / Web-Shell Diagnostics (`igni learn` / `igni doctor`)

```bash
# Ingest JSON failures into reusable guardrail & regression test proposals
./bin/igni lint --strict-hygiene --json bad_view.c | ./bin/igni learn ingest - --ledger /tmp/ig_learn.jsonl
./bin/igni learn propose --ledger /tmp/ig_learn.jsonl --json

# Local C11/Wayland/Vulkan/WASM toolchain readiness + app web-shell & lazy chunk checks
./bin/igni doctor --json
./bin/igni doctor --wasm ./site --json
```

---

## 7. Agent Harness Pro Tips & Pitfalls

- **Scope `igni index` to `<subdir>` or use `find`/`outline` first:** `igni index examples/my-app --json` is ~3k tokens (`find`/`outline` ~700–2k tokens) in `< 15 ms`. Never run `igni index .` on a huge monorepo root when you already know the target directory!
- **Never mix `make` and `igni` for apps:** `make` builds the Igni SDK (`libigni`, `bin/igni`) and SDK unit tests; `igni build` / `igni workbench` / `igni check` build and verify apps.
- **Never write ad-hoc screenshot loops or read 15 PNGs:** Pass `--screenshots-dir /tmp/chk` to `igni check` and inspect the single labeled `/tmp/chk/contact_sheet.png`!
- **Stay on `-O0` dev builds (`< 1 s`) during iteration:** Reserve `--release` and multi-browser `--wasm --browser all` parity for final sign-off.
- **Mechanical `PreToolUse` Harness Hook Recipe (Claude Code / Antigravity / Codex):**
```bash
#!/usr/bin/env bash
# PreToolUse hook (reads tool JSON on stdin; exit 2 blocks with stderr guidance)
cmd=$(jq -r '.tool_input.command // empty')
case "$cmd" in
  *"grep -r"*|*"rg "*|*"sed -n"*)
    echo "Use \`igni index <subdir> --json\`, \`outline\`, or \`find\` (<15ms) first." >&2; exit 2 ;;
  *"make "*app*|*"make wasm-site"*|*"ctl run"*"screenshot"*)
    echo "Use \`igni build <app> [--mod|--wasm]\` and \`igni check <app> --stress-text --screenshots-dir /tmp/chk\`." >&2; exit 2 ;;
esac
```
