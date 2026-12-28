---
name: igni-testing
description: Zero-browser pure-C11 verification with igni check (--stress-text, --ref), detached Workbench hot-reload, single-call igni ctl diagnose, and WASM parity.
---

# Igni Testing — Pure-C11 Verification (`625 KB` Static `bin/musl/igni`)

Never write throwaway Python, Node, Playwright, or multi-PNG bash loops. Use `igni` natively:

## 1. One-Shot Mechanical + Visual Gate (`igni check` — TOON Default, `--json` Opt-In)
```bash
# Works on project dirs, .c files, binaries, OR hot-reload .so modules (--bare stage):
# Chains build + lint --strict-hygiene + verify --stress-text + igni audit --explore --dynamic-gate
# + always-on contact_sheet.png (and optional --backdrop <png> frosted-overlay compositing):
./bin/igni check <app-dir|bin|mod.so> --stress-text [--backdrop bg.png] [--screenshots-dir /tmp/chk]

# Mandatory 3-column [Reference | Current | Diff] parity whenever refs/<dir> exists:
./bin/igni check ./bin/my-app --size 364x446 --stress-text --ref refs/my-app \
  --screenshots-dir /tmp/chk
# Inspect the emitted contact_sheet.png (and ref_diff_sheet.png) visually!
```

## 2. Live Co-Design (`igni workbench`) & Single-Call Socket Journeys (`igni ctl`)
```bash
# Detached live studio (auto-builds via `igni build --mod` with `-I`/`-l` forwarding + recursive inotify hot-reload)
./bin/igni workbench <app-or-entry.c> [-I <dir>] --detach   # add --bare for chrome-free guest .so hosting

# 1-call live troubleshooting journey (auto-connects to /tmp/igni-workbench.sock; --audit-each audits every mutating step)
./bin/igni ctl --audit-each --cmd "hover-label 'Trigger'; wait 450; screenshot /tmp/h.png; click-label 'Trigger'; wait 120; screenshot /tmp/p.png; diagnose"
# Add --keep-going (-k) to run all steps; if Workbench exits/crashes, <sock>.status reports exact exit reason/signal.

# Review pins, hot-reload, A/B picks & clean shutdown
./bin/igni ctl reload
./bin/igni ctl comments --open
./bin/igni ctl comment-resolve <id> "Fixed & verified."
./bin/igni ctl ab
./bin/igni ctl quit
```

## 3. Interactive State-Effect Journeys & Pre-Release Browser Parity
```bash
# Declarative interaction + motion verification (clicks every control & stitches multi-frame filmstrips)
./bin/igni check ./bin/my-app --size 364x446 --journey refs/my-app/journey.ctl --screenshots-dir /tmp/chk

# Live or headless 1-command motion filmstrip + pixel-change assertion (catches static/frozen animations & idle leaks)
./bin/igni ctl --cmd "capture-filmstrip /tmp/spin.png 6 180 --min-pct 0.05; capture-filmstrip /tmp/idle.png 4 150 --max-pct 0.0"

# Final sign-off only: Native Vulkan vs Chromium (WebGPU + WebGL2) & Firefox/Zen WASM parity
./bin/igni build <app> --wasm --release
./bin/igni verify --bin ./bin/<app> --wasm ./site --routes "/,#/docs" --browser all --require-webgpu
./bin/igni doctor --wasm ./site
```
