---
name: igni-testing
description: Zero-browser pure-C11 verification with igni check (--stress-text, --ref), detached Workbench hot-reload, single-call igni ctl diagnose, and WASM parity.
---

# Igni Testing — Pure-C11 Verification (`674 KB` Static `bin/musl/igni`)

Never write throwaway Python, Node, Playwright, or multi-PNG bash loops. Use `igni` natively:

## 1. One-Shot Mechanical + Visual Gate (`igni check` — TOON Default, `--json` Opt-In)
```bash
# Works on project dirs, .c files, binaries, OR hot-reload .so modules (--bare stage):
# Chains build + lint --strict-hygiene (incl. SIGNAL_EFFECT_CYCLE, TICK_OR_FRAME_REMOUNT, ALLOC_IN_HOT_CALLBACK, OPAQUE_HOVER_ALPHA_MISMATCH, SYNC_ADAPTER_MONOLITH, ASYNC_LOAD_IN_TRANSIENT_SCOPE, CUSTOM_VEC_FOR_BUILTIN_ICON)
# + verify --stress-text + igni audit --explore --dynamic-gate (incl. INFINITE_EFFECT_LOOP, IDLE_WAKEUP_STORM, HOVER_THRASH, HOVER_FLASH_DEFECT, SCROLL_LAYOUT_THRASH, TAB_SWITCH_THRASH)
# + auto-discovered refs/<app> 3-column [Reference | Current | Diff] parity (--no-ref to opt out)
# + always-on contact_sheet.png (and optional --backdrop <png> frosted-overlay compositing):
igni check <app-dir|bin|mod.so> --stress-text [--backdrop bg.png] [--screenshots-dir /tmp/chk]
# Inspect the emitted contact_sheet.png (and ref_diff_sheet.png when refs exist) visually!
```

## 2. Live Co-Design (`igni workbench`) & Single-Call Socket Journeys (`igni ctl`)
```bash
# Detached live studio (auto-builds via `igni build --mod` with `-I`/`-l` forwarding + recursive inotify hot-reload)
igni workbench <app-or-entry.c> [-I <dir>] --detach   # add --bare for chrome-free guest .so hosting

# 1-call live troubleshooting journey (auto-connects to /tmp/igni-workbench.sock; --audit-each audits every mutating step)
igni ctl --audit-each --cmd "hover-label 'Trigger'; wait 450; screenshot /tmp/h.png; click-label 'Trigger'; wait 120; screenshot /tmp/p.png; state; perf; diagnose"
# `state` / `perf` / `diagnose` expose live alive_signals, alive_effects, active_list_stores, active_actions_pending, slot_remounts_recent, signal_writes, effect_runs, effect_cycle_trips, nodes_created, scopes_disposed & layout_passes.
# Add --keep-going (-k) to run all steps; if Workbench exits/crashes, <sock>.status reports exact exit reason/signal.

# Review pins, hot-reload, A/B picks & clean shutdown (`ctl --cmd quit` exits 0 on clean user_close)
igni ctl reload
igni ctl comments --open
igni ctl comment-resolve <id> "Fixed & verified."
igni ctl ab
igni ctl quit
```

## 3. Interactive State-Effect Journeys & Pre-Release Browser Parity
```bash
# Declarative interaction + motion verification (clicks every control & stitches multi-frame filmstrips)
igni check ./bin/my-app --size 364x446 --journey refs/my-app/journey.ctl --screenshots-dir /tmp/chk

# Live or headless 1-command motion filmstrip + pixel-change assertion (catches static/frozen animations & idle leaks)
igni ctl --cmd "capture-filmstrip /tmp/spin.png 6 180 --min-pct 0.05; capture-filmstrip /tmp/idle.png 4 150 --max-pct 0.0"

# Final sign-off only: Native Vulkan vs Chromium (WebGPU + WebGL2) & Firefox/Zen WASM parity
igni build <app> --wasm --release
igni verify --bin ./bin/<app> --wasm ./site --routes "/,#/docs" --browser all --require-webgpu
igni doctor --wasm ./site
```
