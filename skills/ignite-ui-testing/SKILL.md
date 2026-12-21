---
name: ignite-ui-testing
description: >-
  Complete zero-Python pure-C11 agent testing & verification playbook for Ignite UI v0.1.0.
  Covers ignite-ui-lint, ignite-ui-verify, ignite-ui-audit, ignite-ui-ctl (batch,
  check-flicker, roundtrip-theme, assert-audit, assert-zero-layout, trace),
  ignite-ui-learn, ignite-ui-workbench, headless Vulkan PNG checks, and Chromium WASM checks.
---

# Ignite UI Testing Playbook (`v0.1.0`)

Every test tool in Ignite UI is a fast, compiled **pure-C11 binary** in `bin/` with machine-readable `--json` output and zero Python dependencies.

---

## 1. Static Design-System & Core-Isolation Lint (`ignite-ui-lint`)

Token-aware multi-line C11 lexer checking `CORE_ISOLATION`, `NO_LEGACY_CLAY`, `RAW_PIXEL_BP`, `RAW_FIXED_PX`, `RAW_COLOR_LIT`, `DIM_FG_MUTED`, `PIPE_CARET`, `SNPRINTF_SELF`, and `ICON_BTN_NO_A11Y`:

```bash
./bin/ignite-ui-lint --json src/core/*.c examples/hello_app/main.c
```

- Ignores comments and string literals automatically (zero false positives).
- Catches multi-line constructs such as `iui_px(\n 48.0f)` and `IUI_ICON_BUTTON` missing `.a11y_label`.
- Documented optical escape hatch (only for hardware/optical constants): `/* iui-lint-ok: <reason> */` on the relevant line.

---

## 2. Parallel Multi-Viewport × Font × Theme Audit (`ignite-ui-verify`)

Fans out headless `--audit-json` executions across all CPU cores via POSIX `fork`/`exec`/`poll` with `PR_SET_PDEATHSIG` cleanup:

```bash
./bin/ignite-ui-verify --json \
  --bin ./bin/ignite-ui-site \
  --view "home:--route /" \
  --view "manifesto:--route /manifesto" \
  --viewports 310x620,450x540,760x620,1040x700,1280x760 \
  --fonts 12,16,20 --themes dark,light \
  --out-dir /tmp/verify_pngs
```

Enforces all **10 runtime audit rules**: `OVERFLOW_X`, `CHILD_OVERFLOW_X`, `CHILD_OVERFLOW_Y`, `TEXT_OVERFLOW`, `SIBLING_OVERLAP`, `CONTRAST_LOW`, `HIT_TARGET_SMALL`, `A11Y_LABEL_EMPTY`, `ARTWORK_DIMMED`, and `FOCUS_OUT_OF_VIEW`.

---

## 3. One-Command Audit + Theme Roundtrip + Anti-Flicker (`ignite-ui-audit`)

Boots any Ignite UI binary headlessly on a temporary `--ctl-sock` and runs:
1. Full geometric + WCAG audit across requested `--routes`
2. Atomic `Dark -> Light -> Dark` roundtrip pixel-diff (must equal `0.0000%` drift!)
3. Consecutive steady-cursor frame-hash anti-flicker check (must equal `0` flicker!)
4. Optional `--screenshots-dir <dir>` PNG export for visual inspection

```bash
./bin/ignite-ui-audit --bin ./bin/ignite-ui-hello --size 1280x760 --json \
  --screenshots-dir /tmp/hello_audit
```

---

## 4. Playwright-Style Live Socket Driver & Pixel Diffs (`ignite-ui-ctl`)

Launch any app with `--headless --ctl-sock /tmp/app.sock --size 1280x760`, then drive real interactions:

```bash
# Single semantic commands
./bin/ignite-ui-ctl --sock /tmp/app.sock state
./bin/ignite-ui-ctl --sock /tmp/app.sock tree
./bin/ignite-ui-ctl --sock /tmp/app.sock click-label "Increment"
./bin/ignite-ui-ctl --sock /tmp/app.sock key Ctrl+K
./bin/ignite-ui-ctl --sock /tmp/app.sock screenshot /tmp/after.png

# High-level assertions & causal tracing
./bin/ignite-ui-ctl --sock /tmp/app.sock assert-audit
./bin/ignite-ui-ctl --sock /tmp/app.sock check-flicker 5
./bin/ignite-ui-ctl --sock /tmp/app.sock roundtrip-theme
./bin/ignite-ui-ctl --sock /tmp/app.sock assert-zero-layout theme toggle
./bin/ignite-ui-ctl --sock /tmp/app.sock trace

# Batch journey scripts (file or stdin '-')
./bin/ignite-ui-ctl --sock /tmp/app.sock batch journey.ctl

# Offline pixel-diff & filmstrip generation
./bin/ignite-ui-ctl diff /tmp/a.png /tmp/b.png --max-pct 0.0001 --out /tmp/diff.png
./bin/ignite-ui-ctl filmstrip /tmp/strip.png /tmp/f1.png /tmp/f2.png /tmp/f3.png
```

### Causal Signal/Layout Tracing (`--trace-json` & `ctl trace`)
Inspect exact `signal_write -> node_dirty -> layout_solve -> render_compile` causality with zero runtime overhead when disabled:
```bash
./bin/ignite-ui-hello --trace-json --size 800x600
```

---

## 5. Failure-to-Guardrail Ledger (`ignite-ui-learn`)

Feed JSON failures from `ignite-ui-lint`, `ignite-ui-verify`, or `ignite-ui-audit` into a deduplicated JSONL ledger and generate concrete `SKILL.md` rule & regression test proposals:

```bash
./bin/ignite-ui-lint --json bad_view.c | ./bin/ignite-ui-learn ingest - --ledger /tmp/iui_learn.jsonl
./bin/ignite-ui-learn propose --ledger /tmp/iui_learn.jsonl --json
```

---

## 6. Sub-Second Hot-Reload & Breakpoint Workbench (`ignite-ui-workbench`)

Develop widgets interactively with Linux `inotify` auto-recompile, inline compiler-error banner, `XS`/`SM`/`MD`/`LG` breakpoint buttons, `1x`/`1.25x` DPI toggles, and `Ctrl+Shift+I` Element Inspector:

```bash
./bin/ignite-ui-workbench --module build/demo_mod.so \
  --watch examples/workbench_demo/demo_mod.c \
  --build-cmd "make build/demo_mod.so"
```

---

## 7. Headless Vulkan, WASM Chromium & Drift Gates

1. **Toolchain & zero-drift check:** `./bin/ignite-ui-doctor --check-drift --json`
2. **Full C11 CI (`gcc`, `clang`, `musl-gcc -static`, `wasm32`, `ASan+UBSan+LSan`):** `make check`
3. **Browser WASM verification:** Build `make wasm`, serve `site/`, and verify `0` console/JS/WGSL/GLSL errors across Chromium WebGPU and WebGL2 fallbacks.
4. **Visual inspection:** Always inspect generated PNGs / filmstrips directly via image viewer or `read_file` before final sign-off.
