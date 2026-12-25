# Igni (`libigni`) — Standalone Cross-Platform C11 UI Framework

> **Docs Map:** Read [docs/architecture-v1.md](docs/architecture-v1.md) for the DOD Retained + Solid-style Signals architecture, [ROADMAP.md](ROADMAP.md) for active milestones, [ISSUES.md](ISSUES.md) for tracked issues, [DESIGN-SYSTEM.md](DESIGN-SYSTEM.md) for semantic tokens & responsive specs, [BACKEND-GUIDE.md](BACKEND-GUIDE.md) for platform/GPU backends, and [skills/igni-craft/SKILL.md](skills/igni-craft/SKILL.md) before any UI work. Chronological history lives in `git log`.

**Igni** is a lean, hardware-first, **OS- & compositor-agnostic** pure ISO C11 Data-Oriented Retained UI Framework with SolidJS-inspired fine-grained reactivity and 4× MSAA linear-light SDF + Post-FX & 2D Vector GPU rendering under **Stonebreak Labs** — shipping static `musl` unity builds (`0` external runtime VMs) and freestanding WebAssembly builds. (`legacy-clay-v0.3.0` git tag preserves the archived pre-rewrite Clay snapshot for legacy Ogreland consumers.)

## Golden 3-Command Agent Loop (`igni`-First)

Every AI agent and developer MUST default to Igni's pure-C11 3-command loop (`igni index -> igni build -> igni check`) instead of ad-hoc `grep`/`sed`/`make`/screenshot scripts:

1. **Orient (`< 15 ms`, ~700–3k tokens) — NEVER blind-grep or `sed`-paginate C files first:**
   ```bash
   ./bin/igni index <subdir> --json                 # Scoped project map, routes, shaders & oversize files
   ./bin/igni index outline <file.c> --json         # File TOC: structs, functions, widgets & exact line spans
   ./bin/igni index find <sym-or-ui-label> --json   # Symbol, route, shader & visible UI-label lookup
   ```
2. **Build & Hot-Reload (`< 1 s` `-O0` unity) — HARD BOUNDARY on `make` vs `igni`:**
   ```bash
   ./bin/igni build <app>             # Fast -O0 native dev build (< 1 s, .d depfiles, auto shaders/*.frag)
   ./bin/igni build <app> --mod       # Hot-reloadable Workbench .so module (~0.8 s)
   ./bin/igni build <app> --wasm      # Incremental WASM + auto chunks/*.c + import-driven exports (~0.22 s)
   ./bin/igni workbench <app> --live  # Zero-config live studio (< 2 ms .so reload, Inspector, pins, A/B)
   ```
   **HARD BOUNDARY:** `make` is strictly for building the Igni SDK (`libigni`, `bin/igni`, `bin/musl/igni`) and core unit tests (`make check`). **EVERY app build, hot-reload, WASM bundle, lint, and check goes through `igni`!** Stay on `-O0` dev builds during inner loops; reserve `--release` and multi-browser `--wasm` parity for final sign-off.
3. **Verify in 1 Shot + 1 Image Read — NEVER write ad-hoc bash/`ctl` screenshot scripts or read 15 separate PNGs:**
   ```bash
   ./bin/igni check <app> --stress-text --screenshots-dir /tmp/chk --json
   ```
   Chains `igni build` + `igni lint --strict-hygiene` (file `<= 1,000` lines, `mount_*` `<= 220` lines, `DYNAMIC_TEXT_UNBOUNDED`) + `igni verify --stress-text` (hostile dynamic text + uncapped floating overlays) + `igni audit --explore` (capturing every route, all opened overlays, and semantic defect `"path"` diagnostics) and writes **ONE labeled `contact_sheet.png`** — inspect that single image directly via `read_file`!

For interactive layout, visual polish, and live user steering, run `./bin/igni workbench <app> --live` (or `--module build/flagship_site_mod.so --live`) with `< 2 ms` route-preserving `.so` hot-reloads, live Breakpoint (`Full`/`XS`/`SM`/`MD`/`LG`), Zoom (`100%`/`125%`/`150%`), Dark/Light switches, Element Inspector (`Ctrl+Shift+I`), Figma-style Inline Review Comments (`Ctrl+Shift+C`, `igni ctl comments --open`, `comment-resolve`), and native A/B Review (`Ctrl+Shift+A`, `igni ctl ab`, `ab-select`, `ab-pick`).

## Product Surfaces & Definition of Done (4-Part Single Source of Truth)

Igni is a unified product—**never** build throwaway standalone `examples/*_showcase` demo apps to test or review framework work (`examples/m2_showcase*` and `m3_showcase*` are frozen legacy CI regression targets only). Every user-facing Igni component, shader capability, or ergonomic primitive ships across **four locked surfaces**:

1. **Pure-C11 SDK (`include/igni/` + `src/`):** Core (`0` OS/GPU headers, `0 B` `hot_slab` bloat, `0 B` dead-code strip in `site/igni_hello.wasm`), `<igni/short.h>` short macros, and thin Wayland+Vulkan & Freestanding WASM (`WebGPU` + `WebGL2`) backends.
2. **Unified `igni` CLI Catalog & Offline Docs (`tools/` → `bin/igni` & `bin/musl/igni`):** Register new components/APIs/rules in `tools/gen_doc_blob.c` (`igni schema` & `igni doc`), `tools/gen_api_docs.c`, `tools/gen_benchmarks.c`, `igni lint`, and `igni doctor --check-drift`.
3. **Dogfooded Flagship Design System Site (`examples/flagship_site/` → `site/` / `igni.stonebreak.dev`):** Wire new components and idioms directly into the searchable Component Wiki (`#/components/...`), Docs Handbook (`#/docs/...`), Guided Studio (`#/studio`), Benchmarks (`#/benchmarks`), and Production App Examples (`#/examples/...`) in clean modular `<= 1,000`-line headers (`<= 220`-line functions, `0` `--strict-hygiene` warnings, `0` `igni check --stress-text` findings, and verified in real browser WebGPU/WebGL2 + Zen via `igni verify --bin ./bin/igni-site --wasm ./site`). **No milestone or component is proven on synthetic C unit tests alone—never defer CLI/site/WASM integration, and run all live `igni workbench` reviews directly against `examples/flagship_site` (or `examples/{hello_app,notes,sysmon}`).**
4. **5 Self-Contained Engineering Skills (`skills/igni-*/SKILL.md`):** Keep `igni-craft`, `igni-components`, `igni-shaders`, `igni-testing`, and `igni-backends` synced whenever public idioms or contracts evolve.

## Repository Architecture

- **`include/igni/` + `src/core/` (`libigni_core.a`):** 100% pure ISO C11 (`-std=c11`, zero OS/GPU/font/image/POSIX headers). Contains the growable SoA retained scene graph with 32-bit generational handles, SolidJS-inspired fine-grained signals/memos/effects/scopes (`ig_scope_alloc`, `_Generic` `ig_get`/`ig_set`, `ig_sig_fmt`/`ig_tsig_fmt`, persistent `ig_psig_*`, `IG_SHOW`, `IG_SWITCH`, `IG_REACTIVE_SLOT`, keyed `IG_FOR`/`IG_FOR_SLICE`, `ig_selection_t`, `O(visible)` `IG_VLIST` & `IG_VGRID`), owned Flexbox/Flex-Wrap/CSS Grid + `IG_POS_STICKY` + `IG_ALIGN_BASELINE` layout solver, Capture→Target→Bubble event router with declarative `.interactive`/`.show_on_parent_hover`, scoped `ig_keymap_t`, pure-C11 core gestures (`ig_gesture.h`: `ig_wheel_stepper_t`, `ig_drag_gesture_t`, `ig_long_press_t`, `ig_pinch_gesture_t`), `IG_KEY_CHAR`, `ev->click_count`, `IG_EV_POINTER_CANCEL`, and native touch/fling scroll physics, UTF-8 gap-buffer text engine (`ig_doc_t`) with editorial typography (`.tabular_nums`, `.letter_spacing_em`, `.weight`, `IG_ARC_TEXT`), core `overflow-wrap: break-word` and `.max_lines` clamp + automatic truncation tooltips, WCAG 2.2 AA+ theme engine, 65 built-in vector icons (`IG_STROKE_VIEWBOX`), 64 retained components (including `IG_ARC_TEXT`, `IG_ICON_BUTTON` with `IG_BTN_CIRCLE` & `.tooltip`, `IG_SLIDER_SLIM` + `.buffered_sig`, `IG_LIST_ITEM`, `IG_INLINE_EDIT`, `IG_VGRID`, `IG_CANVAS_2D` + `ig_viewport_2d_t`, custom-row `IG_DND_LIST`, `IG_DATA_GRID`, `IG_FORM_FIELD`, `IG_COMBOBOX`, `IG_NUMBER_INPUT`, `IG_DATE_PICKER`, `IG_MENU_BAR`, `IG_COLOR_PICKER`, `IG_IMAGE`, `IG_AVATAR`, `IG_CHART`, `IG_SKELETON`, `IG_SPINNER`, `IG_ALERT`, `IG_EMPTY_STATE`, `IG_PROSE`, `IG_TEXTAREA`, `IG_ROUTER`, and `IG_SHADER_PLAYGROUND`), universal portal-root containment (`ig_node_is_portal_root()`), causal trace ring buffer (`--trace-json`), and runtime geometric/WCAG auditor (`--audit-json`, `--dump-tree`). Compiles cleanly under `gcc`, `clang`, static `musl-gcc`, ASan+UBSan+LSan, and freestanding `clang --target=wasm32 -nostdlib`.
- **`include/igni/backends/` + `src/backends/`:** Thin, pluggable platform & GPU backends behind `ig_backend_vtable_t`:
  - `wayland/` + `vulkan/`: Native Linux Wayland + Vulkan (`144 Hz` vblank-locked `wl_surface.frame` pacing, `fit_content_h`/`fit_content_w` auto-sizing layer-shell/popups, `zwp_text_input_v3` IME caret anchoring, 4× MSAA `RGBA16F`, spacing-locked 4-phase vertical-hinted FreeType/HarfBuzz CIE $L^*$ typography with automatic per-monitor Wayland 3× LCD RGB/BGR subpixel & OLED `0 LSB` grayscale via `ig_theme_set_subpixel_policy()`, multi-font script fallback & RGBA8 Color Emoji atlas, opt-in `ig_asset_load.h` SVG/Fontconfig PUA loader, multi-window `xdg_toplevel` + `xdg_popup`, `0 MiB` idle dGPU VRAM, `0%` idle CPU).
  - `wasm/`: Freestanding `wasm32` (`clang --target=wasm32 -nostdlib` + `wasm-ld`/`rust-lld`) driving WebGPU (WGSL) with automatic WebGL2 (GLSL ES 3.00) fallback via a thin `site/igni_host.js` shell (`100dvh`, `visualViewport`, `overscroll-behavior: none`).
- **`shaders/`:** Embedded SPIR-V Vulkan shaders plus browser WGSL (`shaders/webgpu/`) and GLSL ES 3.00 (`shaders/webgl2/`) counterparts.
- **`tools/`:** One unified zero-Python, pure-C11 developer & agent CLI **`bin/igni`** (plus static zero-dependency **`bin/musl/igni`** for CI) consolidating all **15** commands: `igni index`, `igni init`, `igni build`, `igni run`, `igni workbench`, `igni check`, `igni lint`, `igni verify`, `igni audit`, `igni ctl`, `igni doc`, `igni doctor`, `igni schema`, `igni shader`, and `igni learn`.
- **`skills/`:** 5 self-contained engineering skills (`igni-craft`, `igni-components`, `igni-shaders`, `igni-testing`, `igni-backends`).

## Non-Negotiable Rules

1. **Zero Host/Compositor Coupling:** Never import compositor internals, distro/shell paths, or HTTP/networking libraries into `igni`. Use pluggable callbacks (`ig_theme_load_with()`, `ig_backend_vtable_t`).
2. **Thin-Host / Core-First Law:** Platform hosts (`wayland`, `wasm`, `site/igni_host.js`) MUST stay 100% generic for every Igni app — ONLY forwarding raw OS events (`ig_input_pointer_*`, `ig_input_touch_down/move/up/cancel`, `ig_input_wheel`, `ig_input_key`, `ig_input_text`) and executing pre-computed draw commands. Never duplicate interaction physics, font-size rounding, or app-specific features (such as flagship-site Studio compilers, AI prompts, or tool parsers) inside `site/igni_host.js` — keep reusable logic in pure C11 core and isolate app-specific browser shims behind a generic app extension hook (enforced by `igni doctor --check-drift`).
3. **Pure ISO C11 Core Isolation & Static `musl` Unity Build:** `include/igni/core/` and `src/core/` MUST NEVER include OS, Wayland, Vulkan, POSIX, font, or image headers — enforced by `make check`, static `musl-gcc` single-TU unity builds, `igni doctor --check-drift`, and freestanding `clang --target=wasm32 -nostdlib`.
4. **100% Pure `.c` Authoring (Zero Templating / DSL / Codegen):** Never introduce a custom templating syntax, UI DSL, or external code generator outside the C compiler. Restrained ISO C11 macros and designated initializers only.
5. **Mandatory Craft & Hygiene Gate:** Read and follow [skills/igni-craft/SKILL.md](skills/igni-craft/SKILL.md) before designing, editing, or reviewing any component, example, or showcase UI. Keep files `<= 1,000` lines and `mount_*` functions `<= 220` lines (`igni lint --strict-hygiene`), bound dynamic text with `.wrap = true`, `.max_lines`, or `.overflow = IG_TEXT_ELLIPSIS`, and wire visual `.tooltip` + `.a11y_label` on icon buttons.
6. **Mechanical Enforcement (Zero Browser, Zero Python, Zero Allowlist):** Express layout dimensions/breakpoints in `rem`, wire runtime WCAG/layout/portal-containment auditing, and pass `igni check <app> --stress-text --screenshots-dir /tmp/chk --json` (inspecting the single `contact_sheet.png`), `igni verify --dpi 1.0,1.25,1.5`, `igni doctor --check-drift`, benchmarks, and live interactive journeys before signing off.
7. **Never `git push` without explicit user approval.**
