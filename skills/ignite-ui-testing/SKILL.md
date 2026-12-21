---
name: ignite-ui-testing
description: >-
  Complete zero-Python pure-C11 agent testing & verification playbook for Ignite UI v0.1.0.
  Covers igni lint, igni verify, igni audit, Playwright-grade igni ctl
  (run, locators, hover-label, move-sweep, drag-label, wait, screenshot-node, screenshot-full,
  comments, assertions, batch, trace), igni learn, live hot-reload igni workbench collaboration
  with Figma-style inline review comments, headless Vulkan 0-LSB roundtrip PNG checks, and
  Chromium WASM checks.
---

# Ignite UI Testing Playbook (`v0.1.0`)

Every test tool in Ignite UI ships inside **one compiled pure-C11 binary (`bin/igni`, plus `278 KB` static `bin/musl/igni` for CI)** with machine-readable `--json` output and zero Python dependencies.

---

## 1. Static Design-System & Core-Isolation Lint (`igni lint`)

Token-aware multi-line C11 lexer checking `CORE_ISOLATION`, `NO_LEGACY_CLAY`, `RAW_PIXEL_BP`, `RAW_FIXED_PX`, `RAW_COLOR_LIT`, `DIM_FG_MUTED`, `PIPE_CARET`, `SNPRINTF_SELF`, and `ICON_BTN_NO_A11Y`:

```bash
./bin/igni lint --json src/core/*.c examples/hello_app/main.c
```

- Ignores comments and string literals automatically (zero false positives).
- Catches multi-line constructs such as `iui_px(\n 48.0f)` and `IUI_ICON_BUTTON` missing `.a11y_label`.
- Documented optical escape hatch (only for hardware/optical constants): `/* iui-lint-ok: <reason> */` on the relevant line.

---

## 2. Parallel Multi-Viewport × Font × Theme Audit (`igni verify`)

Fans out headless `--audit-json` executions across all CPU cores via POSIX `fork`/`exec`/`poll` with `PR_SET_PDEATHSIG` cleanup:

```bash
./bin/igni verify --json \
  --bin ./bin/ignite-ui-site \
  --view "home:--route /" \
  --view "manifesto:--route /manifesto" \
  --viewports 310x620,450x540,760x620,1040x700,1280x760 \
  --fonts 12,16,20 --themes dark,light \
  --out-dir /tmp/verify_pngs
```

Enforces all **15 runtime audit rules**: `OVERFLOW_X`, `CHILD_OVERFLOW_X`, `CHILD_OVERFLOW_Y`, `TEXT_OVERFLOW`, `SIBLING_OVERLAP`, `CONTRAST_LOW`, `HIT_TARGET_SMALL`, `A11Y_LABEL_EMPTY`, `ARTWORK_DIMMED`, `FOCUS_OUT_OF_VIEW`, `NON_TEXT_CONTRAST`, `FOCUS_RING_CONTRAST`, `FOCUS_OBSCURED`, `HEADING_ORDER`, and `DUPLICATE_LABEL`.

---

## 3. One-Command Audit + Theme Roundtrip + Anti-Flicker (`igni audit`)

Boots any Ignite UI binary headlessly on a temporary `--ctl-sock` and runs:
1. Full geometric + WCAG audit across requested `--routes`
2. Atomic `Dark -> Light -> Dark` roundtrip pixel-diff (exact **0-LSB / `0.0000%` drift** across every pixel!)
3. Consecutive steady-cursor frame-hash anti-flicker check (must equal `0` flicker!)
4. Optional `--explore` stateful interactive walk and `--screenshots-dir <dir>` PNG export for visual inspection

```bash
./bin/igni audit --bin ./bin/ignite-ui-hello --size 1280x760 --json \
  --screenshots-dir /tmp/hello_audit
```

---

## 4. Playwright-Grade Live Driver & One-Command Runner (`igni ctl`)

`igni ctl` gives coding agents and humans **100% parity with real desktop interaction** — both headlessly in one command (`igni ctl run`) and against any running Wayland window (`--sock /tmp/app.sock`).

### 4.1 One-Command Headless Runner (`igni ctl run`)
Automatically spawns the app with `--headless --ctl-sock <tmp>`, waits until `ping` succeeds, runs every command/assertion in order, sends `quit`, and reaps the child with kernel-guaranteed `PR_SET_PDEATHSIG(SIGKILL)` cleanup (zero leaked sockets or zombie processes):

```bash
./bin/igni ctl run --bin ./bin/ignite-ui-site --size 1280x760 --cmd '
  assert-audit;
  assert-visible "Ignite UI";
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

### 4.2 Complete Command Reference

- **Semantic Discovery & Live Perception (Zero Flying Blind):**
  - `locators [role|interactive|all]` — structured RFC 8259 JSON of all visible nodes (`id`, `role`, `label`, `text`, `rect`, `in_viewport`, `interactive`, `disabled`, `focused`, `hovered`, `checked`, `value`, `min`, `max`, `cursor`, `truncated`) plus top-level `tooltip`, `viewport`, and `layout_passes`.
  - `tooltip` — active tooltip `{visible, text, rect, target_id}`.
  - `focus` — focused node `{id, role, label, rect, keyboard_mode}`.
  - `scroll-info` — all scrollable containers (`id`, `label`, `rect`, `scroll_x`, `scroll_y`, `max_x`, `max_y`).
  - `clipboard` / `clipboard-set <text>` — inspect or populate the runtime clipboard buffer for Copy/Paste testing.
  - `route [hash]` — read current route or navigate (`#/manifesto`, `#/studio`, `#/components/sliders`, etc.).
  - `state`, `tree`, `audit`, `inspect`, `trace [on|off|clear]`.
- **Workbench Inline Visual Review Comments (Human ↔ Agent Collaboration):**
  - `comments [--open]` — list all (or only unresolved) visual review pins with anchored element metadata (`role`, `label`, `rect`, `route`, `viewport`) as JSON.
  - `comment-add <x> <y> <text...>` — drop a numbered Figma-style review pin at `(x, y)` anchored to the hosted element.
  - `comment-resolve <id> [reply...]` — mark review comment `#id` resolved with an optional agent reply.
  - `comment-reopen <id>` / `comment-delete <id>` / `comment-clear` — reopen, delete, or clear review comments.
- **100% Human Input Parity:**
  - Pointer & Hover: `hover <x> <y>`, `hover-label <label>`, `move-sweep <x0> <y0> <x1> <y1> <steps> <step_ms>` (interpolated trajectory reporting cursor & tooltip transitions).
  - Clicks & Buttons: `click`, `rclick`, `mclick`, `dblclick`, `tripleclick`, `click-label`, `rclick-label`, `dblclick-label`, `tripleclick-label`, `mouse-down`, `mouse-up`.
  - Drags: `drag <x0> <y0> <x1> <y1> [steps]`, `drag-label <label> <from_frac> <to_frac> [steps]` (returns `value_before`, `value_after`, `layout_passes_delta`), `drag-between <src_label> <dst_label> [steps]`.
  - Scroll & Focus: `scroll <x> <y> <dx> <dy>`, `scroll-to-label <label>`, `scroll-label <label> <dx> <dy>`, `scroll-top`, `scroll-bottom`, `focus-label <label>`.
  - Keyboard & Simulation Clock: `key <Ctrl+K|Ctrl+J|Ctrl+Shift+I|Ctrl+C|Ctrl+V|Ctrl+Z|Shift+Tab|...>`, `type <text>`, `ime-preedit <text>`, `wait <ms> [step_ms]` (alias `tick`, deterministically advances timers, 144Hz springs, tooltip hover delays, and smooth scroll).
  - Viewport & Theme: `resize <w> <h>`, `font <px>`, `theme <dark|light|toggle|preset 0..3>`.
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

### 4.3 Hover-Sweep & Tooltip Delay Verification Recipe
Always verify tooltips do not flash during pointer sweeps and only appear after the ~450 ms desktop hover delay:

```bash
./bin/igni ctl run --bin ./bin/ignite-ui-site --size 1280x760 --cmd '
  hover-label "Themes";
  wait 100;
  assert-tooltip-hidden;
  wait 400;
  assert-tooltip-visible "palettes";
  move-sweep 1100 25 200 25 10 20;
  assert-tooltip-hidden
'
```

### 4.4 Causal Signal/Layout Tracing (`--trace-json` & `igni ctl trace`)
Inspect exact `signal_write -> node_dirty -> layout_solve -> render_compile` causality with zero runtime overhead when disabled:
```bash
./bin/ignite-ui-hello --trace-json --size 800x600
```

---

## 5. Live Hot-Reload Human + Agent Collaboration Loop (`igni workbench`)

Humans and coding agents can share **one live hot-reloading Wayland window** (even for the entire Flagship Website via `build/flagship_site_mod.so`!):

```bash
# 1. Build a hot-reloadable .so module (demo or full Flagship Website)
make build/demo_mod.so flagship-mod

# 2. Launch the live window with --ctl-sock (or --live for /tmp/ignite-workbench.sock)
./bin/igni workbench \
  --module build/flagship_site_mod.so \
  --watch examples/flagship_site/site_view_home.h \
  --build-cmd "make flagship-mod" \
  --ctl-sock /tmp/ignite-live.sock --size 1440x900

# 3. In parallel, agents (or scripts) inspect, read human review pins, hot-reload & resolve!
./bin/igni ctl --sock /tmp/ignite-live.sock workbench-status
./bin/igni ctl --sock /tmp/ignite-live.sock comments --open
./bin/igni ctl --sock /tmp/ignite-live.sock route "#/studio"
./bin/igni ctl --sock /tmp/ignite-live.sock locators interactive
./bin/igni ctl --sock /tmp/ignite-live.sock reload        # Rebuilds & swaps .so in ~1 ms, keeping state/route!
./bin/igni ctl --sock /tmp/ignite-live.sock assert-audit
./bin/igni ctl --sock /tmp/ignite-live.sock comment-resolve 1 "Fixed layout & verified 0 audit issues."
./bin/igni ctl --sock /tmp/ignite-live.sock screenshot-full /tmp/live_full.png
```

Headless workbench verification works identically with `igni ctl run`:
```bash
./bin/igni ctl run --bin ./bin/igni --subcmd workbench --size 1280x760 \
  --cmd 'workbench-status; route "#/studio"; reload; workbench-status; assert-audit' \
  -- --module build/flagship_site_mod.so
```

### 5.1 Mandatory Interactive Coverage Rules (Host Chrome, Carets & Stateful Exploration)
- **Automated stateful exploration & mouse↔keyboard handoffs (zero Frame-0 blind spots):** Before any UI sign-off, run automated stateful exploration across every live interactive control, every opened overlay state (popovers, modals, drawers, selects, context menus), and every mouse↔keyboard transition — asserting visible focus-ring transitions on keyboard-mode entry, zero silent `Tab`/`Shift+Tab` stalls or keyboard traps, context-aware `Tab` resumption after clicking non-focusable content, and zero WCAG/layout audit violations inside every reached state. Never treat Frame-0 static matrices or keyboard-only happy paths as sufficient.
- **Exercise every host wrapper control:** When testing host shells like `igni workbench`, click and visually verify *every* host toolbar button (`Full`/`XS`/`SM`/`MD`/`LG`, zoom presets `100%`/`125%`/`150%`, `Reload`, `Inspector`, `Comment`, `Pins`, `Theme`) in addition to the hosted app — never leave host chrome untested.
- **Zoom-crop text carets & selections via `screenshot-node`:** Whenever testing or modifying text inputs or code editors, use `igni ctl` to click/type/arrow-move the caret mid-line, capture a close-up `screenshot-node` crop, and visually verify the caret sits cleanly between characters without overlapping glyph stems.

---

## 6. Failure-to-Guardrail Ledger (`igni learn`)

Feed JSON failures from `igni lint`, `igni verify`, or `igni audit` into a deduplicated JSONL ledger and generate concrete `SKILL.md` rule & regression test proposals:

```bash
./bin/igni lint --json bad_view.c | ./bin/igni learn ingest - --ledger /tmp/iui_learn.jsonl
./bin/igni learn propose --ledger /tmp/iui_learn.jsonl --json
```

---

## 7. Headless Vulkan, WASM Chromium & Drift Gates

1. **Toolchain & zero-drift check:** `./bin/igni doctor --check-drift --json`
2. **Full C11 CI (`gcc`, `clang`, `musl-gcc -static`, `wasm32`, `ASan+UBSan+LSan`):** `make check`
3. **Browser WASM verification:** Build `make wasm`, serve `site/`, and verify `0` console/JS/WGSL/GLSL errors across Chromium WebGPU and WebGL2 fallbacks.
4. **Visual inspection:** Capture both viewport and full-page (`screenshot-full`) + cropped control (`screenshot-node`) PNGs and inspect them directly via `read_file` before final sign-off.
