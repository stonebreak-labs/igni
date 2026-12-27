---
name: igni-testing
description: Zero-browser pure-C11 verification with igni check (--stress-text, --ref), detached Workbench hot-reload, single-call igni ctl diagnose, and WASM parity.
---

# Igni Testing — Pure-C11 Verification (`605 KB` Static `bin/musl/igni`)

Never write throwaway Python, Node, Playwright, or multi-PNG bash loops. Use `igni` natively:

## 1. One-Shot Mechanical + Visual Gate (`igni check`)
```bash
# Build + strict/anti-off-road lint + --stress-text + 1152ms live-tick click/chaos/jitter gates
# + rendered-pixel contrast + opened-overlay crawl -> ONE /tmp/chk/contact_sheet.png
./bin/igni check <app-or-bin> --stress-text --screenshots-dir /tmp/chk --json

# Mandatory 3-column [Reference | Current | Diff] parity whenever refs/<dir> exists:
./bin/igni check ./bin/my-app --size 364x446 --stress-text --ref refs/my-app \
  --screenshots-dir /tmp/chk --json
# Inspect /tmp/chk/contact_sheet.png (and ref_diff_sheet.png) via read_file!
```

## 2. Live Co-Design (`igni workbench`) & Single-Call Socket Diagnostics (`igni ctl`)
```bash
# Detached live studio (recursive inotify --watch + < 2 ms .so hot-reload)
./bin/igni workbench <app> --detach --json

# 1-call layout/popout/scroll/audit summary (< 400 tokens; replaces multi-turn tree dumps)
./bin/igni ctl --sock /tmp/igni-workbench.sock diagnose

# Review pins, A/B picks & clean shutdown
./bin/igni ctl --sock /tmp/igni-workbench.sock comments --open
./bin/igni ctl --sock /tmp/igni-workbench.sock comment-resolve <id> "Fixed & verified."
./bin/igni ctl --sock /tmp/igni-workbench.sock ab
./bin/igni ctl --sock /tmp/igni-workbench.sock quit
```

## 3. Interactive State-Effect Journeys & Pre-Release Browser Parity
```bash
# Headless interactive journey (assert real state transitions, tooltip delay & 0 audit defects)
./bin/igni ctl run --bin ./bin/my-app --size 1280x760 --cmd '
  assert-audit; click 240 42; wait 120; diagnose; roundtrip-theme; check-flicker; assert-audit
'

# Final sign-off only: Native Vulkan vs Chromium (WebGPU + WebGL2) & Firefox/Zen WASM parity
./bin/igni build <app> --wasm --release
./bin/igni verify --bin ./bin/<app> --wasm ./site --routes "/,#/docs" --browser all --require-webgpu --json
./bin/igni doctor --wasm ./site --json
```
