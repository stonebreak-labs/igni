# Igni — Historical Live-Review Issue Ledger

> **Active `v0.5.0` Plan:** All foundation `v0.1`–`v0.4` issues below (`ISS-001`–`ISS-003`) are **resolved and regression-gated** in `make check`. Active **`v0.5.0`** framework ergonomics, motion, 2D canvas, typography, pacing, and agent-tooling deliverables are tracked directly in [ROADMAP.md](ROADMAP.md).

---

## `ISS-001` — Native Apps Should Use the System Font by Default (Font Family, Style & Size)

- **Status:** Resolved in `v1.0` Milestone 2 (independently verified: proportional `Adwaita Sans` + `Adwaita Mono` + desktop default size + variable-font `wght` + HarfBuzz OT shaping + `1x`/`1.25x` HiDPI + runtime zoom)
- **Area:** Native Wayland + Vulkan backend (`bin/ignite-ui-gallery`, `bin/ignite-ui-workbench`, text atlas / system font discovery)
- **Reported:**
  - *"Something is wrong with the font in the local ignite gallery."*
  - After scaling the live Workbench from `12 px` to `18 px`: *"Looks better, it should just use the system font by default."*
- **Required Outcomes:**
  - Respect the user's configured **system font family** (proportional UI sans-serif / desktop default) and **system font size** out of the box instead of hardcoding a small `12 px` monospace fallback.
  - Ensure crisp rendering across both `1x` (`HDMI-A-1`) and fractional HiDPI (`eDP-1` `1.25x`) monitors, with clean visual parity against the browser build.
  - Still provide quick runtime zoom controls (`Ctrl++` / `Ctrl+-` / `Ctrl+0`) when desired.

---

## `ISS-002` — Website & Docs Experience Is Too Basic (Needs Flagship Pitch, Manifesto & Structured Wiki)

- **Status:** Resolved in `v1.0` Milestone 4 (100% dogfooded pure-C11 flagship site `examples/flagship_site/` compiling to both native `bin/igni-site` and freestanding `site/igni_site.wasm` with bidirectional URL hash routing, editorial Landing + live reactivity proof + comparison matrix, Architectural Manifesto + 2D vector pipeline diagram, 9-page searchable Docs Wiki with copyable C11 snippets & 9 embedded live demos, Live Stress Benchmarks, and Flagship Studio Mini-IDE with 100k virtual logs; verified with 150/150 WCAG matrix, 0 lint findings, and native Vulkan + Chromium WASM checks)
- **Area:** Web showcase & documentation (`site/`, docs structure, WASM examples)
- **Reported:** *"The website is pretty underwhelming, seems like a few basic toy examples, not a site that pitches it as a framework that could go toe to toe with the titans. There's not even any documentation, a manifesto, or anything, just some random out of context examples, they aren't even organized in a wiki, it's just way more basic than what I was hoping for."*
- **Required Outcomes:**
  - **Flagship Landing Page & Manifesto:** A real front page that sells Igni as a peer to GPUI, Qt, and React — clear value proposition, architectural manifesto, real numbers (binary size, memory, 144Hz GPU SDF rendering, zero-VM portability, agent-native verification), and why C11 + Clay + analytical SDFs wins.
  - **Structured Documentation Wiki:** Full, organized navigation with real guides and reference docs (Quick Start, Manifesto & Philosophy, Core Architecture, Layout & Responsive `rem` System, State/Hooks & 144Hz Springs, Styling & Optical SDFs, Accessibility & Keyboard Nav, Backends & Portability, Agent DevTools/Workbench, and per-component API reference).
  - **Contextual Live Interactive Examples:** Replace isolated, out-of-context toy tabs with purposeful, rich interactive examples embedded directly alongside documentation, usage explanations, and readable C11 code snippets.

---

## `ISS-003` — Theme Switching Glitches, Lag & Non-Idempotent Color Drift

- **Status:** Resolved in `v1.0` Milestone 2 (independently verified: atomic between-frame reactive theme signal, `layout_passes_delta = 0`, `0.0000%` / `0/912,000 px` Dark↔Light→Dark roundtrip drift on Vulkan & WebGPU/WebGL2)
- **Area:** Runtime theme toggling (`ig_theme` / `ig_tokens` / `ig_app` / Vulkan backend — observed live in `bin/igni-hello`, check all `ig_app` apps)
- **Reported:** *"Lots of weird issues when switching the theme, small lag, colors changing from what they were before, etc."*
- **Symptoms to root-cause & verify:**
  - Noticeable **lag / frame hitch** when toggling themes at runtime.
  - **Color drift / non-idempotent colors:** Toggling theme and switching back yields different colors than before the toggle (audit theme init/derivation/mutation and token caching).
  - Any secondary visual glitches, stale surfaces, or flicker during theme transitions.
  - **Acceptance check:** Switching Dark ↔ Light repeatedly must be instantaneous (zero hitch), 100% deterministic/idempotent (returning to Dark or Light produces pixel-identical colors every time), and verified with an automated toggle-back-and-forth pixel-diff regression test.


