---
name: igni-testing
description: >-
  Complete zero-browser, zero-Python pure-C11 developer & agent testing playbook for
  Igni. Centers on the live hot-reload igni workbench co-development workflow
  (breakpoints, zoom, Element Inspector, Figma-style inline review comments, native A/B Review)
  backed by igni lint, igni shader check, multi-DPI igni verify (--dpi 1.0,1.25,1.5 & opt-in
  pre-release --wasm <site_dir>), igni audit, Playwright-grade igni ctl (run, locators,
  hover-label, move-sweep, drag-label, touch-swipe, touch-tap, dpi, wait, screenshot-node,
  screenshot-full, comments, ab, assertions, trace), igni learn, and igni doctor --check-drift
  (including the zero-browser WASM binary chunk contract checker).
---

# Igni Testing Playbook

Every test, hot-reload, shader, and verification tool in Igni ships inside **one compiled pure-C11 binary (`bin/igni`, plus `478 KB` static `bin/musl/igni` for CI)** with machine-readable `--json` output — **zero browser, zero Node, and zero Python**.

Start UI work inside **`igni workbench`** so humans and agents share one live visual canvas, then let `igni lint`, `igni verify`, `igni audit`, `igni ctl`, and `igni doctor --check-drift` act as the automated mechanical safety net around the studio.

> **App Workflow vs. Igni Repository:** App developers stay directly inside the `igni` CLI (`igni workbench`, `igni shader`, `igni lint`, `igni verify`, `igni audit`, `igni ctl`, `igni doctor`) paired with plain `cc`, `pkg-config`, CMake, or their own `Makefile`. Targets like `make check` and `make flagship-mod` apply only inside Igni's own repository.

---

## 1. Primary Workflow: Live Hot-Reload Workbench (`igni workbench`)

All UI design, layout, component, and polish work starts inside the live hot-reloading Workbench window (including the entire Flagship Website via `build/flagship_site_mod.so`):

```bash
# 1. Build a hot-reloadable .so module (demo or full Flagship Website)
make build/demo_mod.so flagship-mod

# 2. Launch the live hot-reloading Workbench (--live exposes /tmp/igni-workbench.sock)
./bin/igni workbench \
  --module build/flagship_site_mod.so \
  --watch examples/flagship_site/site_view_home.h \
  --build-cmd "make flagship-mod" \
  --live --size 1440x900

# 3. Iterate live with < 2 ms route-preserving .so hot-reloads, Breakpoint
#    (Full/XS/SM/MD/LG), Zoom (100%/125%/150%), Dark/Light, Element Inspector
#    (Ctrl+Shift+I), Figma-style Inline Review Comments (Ctrl+Shift+C), and
#    Native A/B Review (Ctrl+Shift+A):
./bin/igni ctl --sock /tmp/igni-workbench.sock workbench-status
./bin/igni ctl --sock /tmp/igni-workbench.sock comments --open
./bin/igni ctl --sock /tmp/igni-workbench.sock ab
./bin/igni ctl --sock /tmp/igni-workbench.sock route "#/studio"
./bin/igni ctl --sock /tmp/igni-workbench.sock locators interactive
./bin/igni ctl --sock /tmp/igni-workbench.sock reload        # Rebuilds & swaps .so in < 2 ms, keeping route/state!
./bin/igni ctl --sock /tmp/igni-workbench.sock assert-audit
./bin/igni ctl --sock /tmp/igni-workbench.sock comment-resolve 1 "Fixed layout & verified 0 audit issues."
./bin/igni ctl --sock /tmp/igni-workbench.sock screenshot-full /tmp/live_full.png
```

Headless workbench verification works identically through `igni ctl run`:
```bash
./bin/igni ctl run --bin ./bin/igni --subcmd workbench --size 1280x760 \
  --cmd 'workbench-status; route "#/studio"; reload; workbench-status; assert-audit' \
  -- --module build/flagship_site_mod.so
```

### 1.1 Tight Collaborative Feedback Loops & Native A/B Review (`Ctrl+Shift+A`)
- **Work in small, visible increments:** Reload live changes continuously into `igni workbench --live` rather than editing blind for a giant reveal.
- **Present copy & layout choices in A/B Review:** Register focused options with `ig_ab_register()` (0 = Original), inspect live scene-tree diff highlights and word-level diffs in the Workbench Review tab (`Alt+1..Alt+6`, `Hold to Peek Original`), read picks via `igni ctl ab`, bake winners into production code, and strip temporary A/B hooks before sign-off.
- **Shader portability check:** Whenever editing custom `.frag` shaders, run `./bin/igni shader check --json <file.frag>` (see `skills/igni-shaders/SKILL.md`) before hot-reloading.

### 1.2 Mandatory Interactive Coverage Rules (Host Chrome, Carets & Stateful Exploration)
- **Automated stateful exploration & mouse↔keyboard handoffs (zero Frame-0 blind spots):** Before any UI sign-off, exercise every live interactive control, every opened overlay state (popovers, modals, drawers, selects, context menus — all clamped inside their enclosing `ig_node_is_portal_root()` stage), and every mouse↔keyboard transition — asserting visible focus-ring transitions on keyboard-mode entry, zero silent `Tab`/`Shift+Tab` stalls or keyboard traps, context-aware `Tab` resumption after clicking non-focusable content, and zero WCAG/layout/portal-containment violations inside every reached state. Never treat Frame-0 static matrices or keyboard-only happy paths as sufficient.
- **Exercise every host wrapper control:** When testing host shells like `igni workbench`, click and visually verify *every* host toolbar button (`Full`/`XS`/`SM`/`MD`/`LG`, zoom presets `100%`/`125%`/`150%`, `Reload`, `Inspector`, `Comment`, `Pins`, `Theme`) in addition to the hosted app — never leave host chrome untested.
- **Zoom-crop text carets & inline code chips via `screenshot-node`:** Whenever testing or modifying text inputs, `IG_TEXTAREA`, code editors, or `IG_PROSE` inline code chips, capture a close-up `screenshot-node` crop and visually verify the caret sits cleanly between characters without overlapping glyph stems and inline pill chips never collide with surrounding `(`, `)`, or `,` punctuation.

---

## 2. Static Design-System & Core-Isolation Lint (`igni lint`)

Token-aware multi-line C11 lexer checking `CORE_ISOLATION`, `NO_LEGACY_CLAY`, `RAW_PIXEL_BP`, `RAW_FIXED_PX`, `RAW_COLOR_LIT`, `DIM_FG_MUTED`, `CARD_RAW_BORDER`, `PIPE_CARET`, `SNPRINTF_SELF`, and `ICON_BTN_NO_A11Y`:

```bash
./bin/igni lint --json src/core/*.c examples/hello_app/main.c
```

- Ignores comments and string literals automatically (zero false positives).
- Catches multi-line constructs such as `ig_px(\n 48.0f)` and `IG_ICON_BUTTON` missing `.a11y_label`.
- Documented optical escape hatch (only for hardware/optical constants): `/* ig-lint-ok: <reason> */` on the relevant line.

---

## 3. Parallel Multi-Viewport × Fractional-DPI × Font × Theme Audit (`igni verify`)

Fans out headless `--audit-json` executions across all CPU cores via POSIX `fork`/`exec`/`poll` with `PR_SET_PDEATHSIG` cleanup — including **fractional-DPI sweeps (`--dpi 1.0,1.25,1.5`)** so physical-pixel text wrapping, overhang padding, and layout geometry stay tight across desktop and HiDPI scales:

```bash
./bin/igni verify --json \
  --bin ./bin/igni-site \
  --view "home:--route /" \
  --view "manifesto:--route /manifesto" \
  --viewports 310x620,450x540,760x620,1040x700,1280x760 \
  --dpi 1.0,1.25,1.5 \
  --fonts 12,16,20 --themes dark,light \
  --out-dir /tmp/verify_pngs
```

`ig_audit_window()` enforces all **18 runtime audit rules**: `OVERFLOW_X`, `CHILD_OVERFLOW_X`, `CHILD_OVERFLOW_Y`, `TEXT_OVERFLOW`, `SIBLING_OVERLAP`, `CONTRAST_LOW`, `HIT_TARGET_SMALL`, `A11Y_LABEL_EMPTY`, `ARTWORK_DIMMED`, `FOCUS_OUT_OF_VIEW`, `NON_TEXT_CONTRAST`, `FOCUS_RING_CONTRAST`, `FOCUS_OBSCURED`, `HEADING_ORDER`, `DUPLICATE_LABEL`, `SURFACE_UNSEPARATED`, `CARD_CRAFT`, and `THEME_LADDER` — including **Universal Portal-Root Containment** (flagging any overlay or anchored child that escapes its nearest `ig_node_is_portal_root()` ancestor), **per-span WCAG AA contrast** for `IG_PROSE` inline code chips against their pill background, and **Stonebreak Core surface/card/theme-ladder craft**.

### 3.1 Native-vs-Browser WASM Mechanical Parity Gate (`igni verify --wasm <site_dir>`)

When shipping a freestanding WebAssembly bundle (`site/`), run the built-in pure-C11 parity gate inside the same `igni` binary (including zero-dependency static `bin/musl/igni` — zero Node, zero Python, zero external libraries):

```bash
# Generic parity gate on any Igni app (1280x720@1x, 2048x1152@1.25x, 390x844@2x + zoom-out)
./bin/igni verify --bin ./bin/igni-site --wasm ./site --json

# Multi-route lazy WASM chunk verification across Chromium (WebGL2 + WebGPU) & Zen in one warm session
./bin/igni verify --bin ./bin/igni-site --wasm ./site \
  --routes "/,#/manifesto,#/components/shader-canvas,#/components/shader-playground,#/docs/igni-cli,#/benchmarks,#/examples,#/studio" \
  --json

# Custom viewports, DPIs, deterministic settled hash, and strict browser flags
./bin/igni verify --bin ./bin/my-app --wasm ./site \
  --viewports 1280x720,2048x1152,390x844 --dpi 1.0,1.25,2.0 \
  --settled-hash "#settled" --max-rect-delta 4.0 --max-mae 9.0 \
  --browser auto
```

`igni verify --wasm` serves `<site_dir>` from an ephemeral `127.0.0.1:0` loopback HTTP/1.1 thread and drives one warm Chromium instance over pure-C11 RFC 6455 WebSocket CDP (plus optional WebGPU and Zen/Firefox BiDi) concurrently with native Vulkan `--dump-tree` / `--render-png` workers, mechanically enforcing:
1. **Geometry Lockstep:** Matches all visible-in-viewport named/role-bearing nodes between native `--dump-tree` (`--reduced-motion`) and `#ig-a11y-root` by `(role, label, occurrence)` (`max_rect_delta <= 4.0px`, `0` missing interactive/landmark nodes).
2. **Zoom-Out DPR Guard:** Verifies `5800x3200 @ 0.375x` keeps canvas backing dimensions within `ceil(w*dpr)+4 x ceil(h*dpr)+4` (disable only with `--no-zoom-out`).
3. **Visual Pixel Parity:** Decodes both native and browser PNG screenshots purely in RAM (`ig_minipng_read_rgba_mem`), checking full-frame RGB MAE (`<= 9.0`) and largest content region/card RGB MAE (`<= 7.0`).
4. **Zero-Error Runtime:** Fails on any console error, uncaught exception, WebGL/WGSL/Gecko warning, or `gpuBusyDeferrals` ratio `>= 10%`.
5. **Multi-Route Lazy-Chunk Sweep (`--routes`):** Reuses the same warm browser sessions across every listed route, mechanically proving via the loopback HTTP/1.1 request log that `/` fetches `0` eager `/chunks/*.wasm` modules, every lazy chunk loads on demand with HTTP `200` (`0` HTTP 4xx/5xx), every route compiles/renders with `0` JS/WebGL2/WGSL errors, and every route maintains native-vs-browser geometry lockstep.

---

## 4. One-Command Audit + Theme Roundtrip + Anti-Flicker (`igni audit`)

Boots any Igni binary headlessly on a temporary `--ctl-sock` and runs:
1. Full geometric, portal-containment, and WCAG audit across requested `--routes`
2. Atomic `Dark -> Light -> Dark` roundtrip pixel-diff (exact **0-LSB / `0.0000%` drift** across every pixel!)
3. Consecutive steady-cursor frame-hash anti-flicker check (must equal `0` flicker!)
4. Optional `--explore` stateful interactive walk and `--screenshots-dir <dir>` PNG export for visual inspection

```bash
./bin/igni audit --bin ./bin/igni-hello --size 1280x760 --json \
  --screenshots-dir /tmp/hello_audit
```

---

## 5. Playwright-Grade Live Driver & One-Command Runner (`igni ctl`)

`igni ctl` gives coding agents and humans **100% parity with real desktop and touch interaction** — both headlessly in one command (`igni ctl run`) and against any running Wayland window (`--sock /tmp/app.sock`).

### 5.1 One-Command Headless Runner (`igni ctl run`)
Automatically spawns the app with `--headless --ctl-sock <tmp>`, waits until `ping` succeeds, runs every command/assertion in order, sends `quit`, and reaps the child with kernel-guaranteed `PR_SET_PDEATHSIG(SIGKILL)` cleanup (zero leaked sockets or zombie processes):

```bash
./bin/igni ctl run --bin ./bin/igni-site --size 1280x760 --dpi 1.25 --cmd '
  assert-audit;
  assert-visible "Igni";
  assert-cursor "Themes" pointer;
  wait 100;
  assert-tooltip-hidden;
  wait 400;
  assert-tooltip-visible "palettes";
  scroll-to-label "Corner Radius";
  screenshot /tmp/before.png;
  drag-label "Corner Radius" 0.2 0.85 12;
  screenshot /tmp/after.png;
  assert-pixel-changed /tmp/before.png /tmp/after.png --min-pct 0.05;
  screenshot-node "Corner Radius" /tmp/slider_crop.png 16;
  screenshot-full /tmp/home_full.png;
  route "#/studio";
  assert-audit
'
```

### 5.2 Complete Command Reference

- **Semantic Discovery & Live Perception (Zero Flying Blind):**
  - `locators [role|interactive|all]` — structured RFC 8259 JSON of all visible nodes (`id`, `role`, `label`, `text`, `rect`, `in_viewport`, `interactive`, `disabled`, `focused`, `hovered`, `checked`, `value`, `min`, `max`, `cursor`, `truncated`) plus top-level `tooltip`, `viewport`, and `layout_passes`.
  - `tooltip` — active tooltip `{visible, text, rect, target_id}`.
  - `focus` — focused node `{id, role, label, rect, keyboard_mode}`.
  - `scroll-info` — all scrollable containers (`id`, `label`, `rect`, `scroll_x`, `scroll_y`, `max_x`, `max_y`).
  - `clipboard` / `clipboard-set <text>` — inspect or populate the runtime clipboard buffer for Copy/Paste testing.
  - `route [hash]` — read current route or navigate (`#/manifesto`, `#/studio`, `#/components/sliders`, etc.).
  - `state`, `tree`, `audit`, `inspect`, `trace [on|off|clear]`.
- **Workbench Inline Visual Review Comments & Native A/B Review (Human ↔ Agent Collaboration):**
  - `comments [--open]` — list all (or only unresolved) visual review pins with anchored element metadata (`role`, `label`, `rect`, `route`, `viewport`) as JSON.
  - `comment-add <x> <y> <text...>` — drop a numbered Figma-style review pin at `(x, y)` anchored to the hosted element.
  - `comment-resolve <id> [reply...]` — mark review comment `#id` resolved with an optional agent reply.
  - `comment-reopen <id>` / `comment-delete <id>` / `comment-clear` — reopen, delete, or clear review comments.
  - `ab` / `ab-select <idx>` / `ab-pick <idx>` — inspect registered Workbench A/B review decks, switch options live (`< 0.1 ms`), and read founder picks.
- **100% Human Input Parity (Pointer, Touch & Keyboard):**
  - Pointer & Hover: `hover <x> <y>`, `hover-label <label>`, `move-sweep <x0> <y0> <x1> <y1> <steps> <step_ms>` (interpolated trajectory reporting cursor & tooltip transitions).
  - Clicks & Buttons: `click`, `rclick`, `mclick`, `dblclick`, `tripleclick`, `click-label`, `rclick-label`, `dblclick-label`, `tripleclick-label`, `mouse-down`, `mouse-up`.
  - Drags: `drag <x0> <y0> <x1> <y1> [steps]`, `drag-label <label> <from_frac> <to_frac> [steps]` (returns `value_before`, `value_after`, `layout_passes_delta`), `drag-between <src_label> <dst_label> [steps]`.
  - Native Touch (drives C11 core touch drag slop, axis locking, rolling-window fling velocity & inertial momentum directly): `touch-down <id> <x> <y>`, `touch-move <id> <x> <y>`, `touch-up <id> <x> <y>`, `touch-cancel <id>`, `touch-tap <x> <y>`, `touch-swipe <x0> <y0> <x1> <y1> [steps] [step_ms]`.
  - Scroll & Focus: `scroll <x> <y> <dx> <dy>`, `scroll-to-label <label>`, `scroll-label <label> <dx> <dy>`, `scroll-top`, `scroll-bottom`, `focus-label <label>`.
  - Keyboard & Simulation Clock: `key <Ctrl+K|Ctrl+J|Ctrl+Shift+I|Ctrl+C|Ctrl+V|Ctrl+Z|Shift+Tab|...>`, `type <text>`, `ime-preedit <text>`, `wait <ms> [step_ms]` (alias `tick`, deterministically advances timers, 144Hz springs, inertial touch flings, tooltip hover delays, and smooth scroll).
  - Viewport, Fractional DPI & Theme: `resize <w> <h>`, `dpi <scale>` (live DPI scale switching, e.g. `dpi 1.25` / `dpi 1.5`), `font <px>`, `theme <dark|light|toggle|preset 0..3>`.
- **Full-Page & Element Visual Capture (Zero Blind Spots Below the Fold):**
  - `screenshot <out.png>` — full viewport PNG.
  - `screenshot-node <label> <out.png> [pad_px]` — auto-scrolls `<label>` into view and writes a crisp cropped PNG around its bounds.
  - `screenshot-page <out_prefix> [max_folds]` — scrolls top-to-bottom saving `<prefix>_fold0.png`, ... and restores scroll.
  - `screenshot-full <out.png> [--keep-folds] [--max-folds N]` — captures every scroll fold and stitches the non-overlapping scrolled content into one seamless full-page PNG (zero duplicated sticky headers!).
  - `diff <a.png> <b.png> [--min-pct F] [--max-pct F] [--out diff.png]` (use `--max-pct 0.0` to assert exact **0-LSB** roundtrip pixel identity!) and `filmstrip <out.png> <f1.png> ...`.
- **Playwright-Style Assertions (Standalone, `batch`, and `run`):**
  - `assert-visible <label>` / `assert-not-visible <label>`
  - `assert-cursor <label> <default|pointer|text|ew-resize|ns-resize|grab|grabbing|not-allowed>`
  - `assert-tooltip-hidden` / `assert-tooltip-visible [substring]`
  - `assert-pixel-changed <a.png> <b.png> [--min-pct 0.05]`
  - `assert-audit`, `check-flicker [N]`, `roundtrip-theme`, `assert-zero-layout <cmd...>`.

### 5.3 Hover-Sweep & Tooltip Delay Verification Recipe
Always verify tooltips do not flash during pointer sweeps and only appear after the ~450 ms desktop hover delay:

```bash
./bin/igni ctl run --bin ./bin/igni-site --size 1280x760 --cmd '
  hover-label "Themes";
  wait 100;
  assert-tooltip-hidden;
  wait 400;
  assert-tooltip-visible "palettes";
  move-sweep 1100 25 200 25 10 20;
  assert-tooltip-hidden
'
```

### 5.4 Causal Signal/Layout Tracing (`--trace-json` & `igni ctl trace`)
Inspect exact `signal_write -> node_dirty -> layout_solve -> render_compile` causality with zero runtime overhead when disabled:
```bash
./bin/igni-hello --trace-json --size 800x600
```

---

## 6. Failure-to-Guardrail Ledger (`igni learn`)

Feed JSON failures from `igni lint`, `igni verify`, or `igni audit` into a deduplicated JSONL ledger and generate concrete `SKILL.md` rule & regression test proposals:

```bash
./bin/igni lint --json bad_view.c | ./bin/igni learn ingest - --ledger /tmp/ig_learn.jsonl
./bin/igni learn propose --ledger /tmp/ig_learn.jsonl --json
```

---

## 7. Zero-Browser Pure-C11 Verification Principle & Drift Gates

**Zero-Node / Zero-Python Pure-C11 Verification Principle:** Core layout, touch physics, fractional-DPI wrapping, and WCAG rules MUST validate **100% natively in pure C11 without a browser, Node, or Python** (`igni verify --dpi`, `igni ctl touch-swipe`, `igni audit --explore`, `igni doctor --check-drift`). Under the **Thin-Host Law**, platform glue (`wayland`, `wasm`, `site/igni_host.js`) only forwards raw OS events and executes pre-computed draw commands. When verifying shipped WebAssembly builds end-to-end against real browser engines (Chromium WebGL2/WebGPU and Zen/Firefox BiDi), use the built-in pure-C11 `igni verify --wasm <site_dir>` parity gate — never Node, Playwright, or Python scripts.

1. **Toolchain, API, Web-Shell & WASM Chunk Contract zero-drift check:** `./bin/igni doctor --check-drift --json` (or standalone `./bin/igni doctor --check-wasm-chunks --json`)
   - Verifies zero retired Clay or legacy CLI references, header/schema/API-doc sync, Mobile Web-Shell hygiene (`100dvh`, `visualViewport`, `overscroll-behavior: none`, `GlyphAtlas` physical-pixel parity, zero duplicated JS touch physics), AND runs the **pure-C11 WASM binary chunk contract checker** directly over `site/igni_site.wasm` + `site/chunks/igni_site_*.wasm` (0 unresolved imports `WASM_CHUNK_IMPORT_DRIFT`, 0 core duplication `WASM_CHUNK_CORE_DUP`, and hard byte caps `WASM_SIZE_CAP` — 100% browser-free!).
2. **Full native C11 CI (`gcc`, `clang`, `musl-gcc -static`, `wasm32`, `ASan+UBSan+LSan`, 100% browser-free):** `make check`
3. **Opt-in pre-release browser parity spot-check:** `./bin/igni verify --bin ./bin/<app> --wasm ./site --browser all --require-webgpu` (verifies Chromium WebGPU, Chromium WebGL2, and Zen Browser before publishing releases).
4. **Fractional-DPI & native touch verification:** Run `igni verify --dpi 1.0,1.25,1.5` and `igni ctl` `dpi <scale>` / `touch-swipe` / `touch-tap` journeys directly against headless Vulkan binaries.
5. **Visual PNG inspection:** Capture viewport, full-page (`screenshot-full`), and cropped control (`screenshot-node`) PNGs and inspect them directly via `read_file` before final sign-off.
