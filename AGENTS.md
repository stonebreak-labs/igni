# Igni (`libigni`) — Pure-C11 UI Framework & SDK Maintainer Manual

> **Docs Map:** Read [ROADMAP.md](ROADMAP.md) for active `[x]`/`[ ]` milestone status & priorities, [docs/architecture-v1.md](docs/architecture-v1.md) for the DOD Retained + Solid-style Signals engine spec, [docs/studio-compiler.md](docs/studio-compiler.md) for the in-browser `cc.wasm` Studio compiler & `xcc` linker patch, [DESIGN-SYSTEM.md](DESIGN-SYSTEM.md) for semantic tokens & responsive/WCAG laws, [BACKEND-GUIDE.md](BACKEND-GUIDE.md) for `ig_backend_vtable_t` & platform backends, and [ISSUES.md](ISSUES.md) for archived regression history. Read [skills/igni-craft/SKILL.md](skills/igni-craft/SKILL.md) + [skills/igni-components/SKILL.md](skills/igni-components/SKILL.md) before any UI work. Chronological history lives in `git log` and release tags.

**Igni** is a standalone, OS- & compositor-agnostic **pure ISO C11 Data-Oriented Retained UI Framework** under **Stonebreak Labs** (`igni.stonebreak.dev`) — pairing SolidJS-style fine-grained signals, an owned Flexbox/Wrap/CSS Grid + sticky solver, spacing-locked 4-phase CIE $L^*$ typography (auto per-monitor Wayland 3× LCD RGB/BGR subpixel & OLED `0 LSB` grayscale), 65 retained components, 65 built-in vector icons, immediate-inside-retained `IG_CANVAS_2D`, single-source GLSL 450 custom shaders (`IG_SHADER_CANVAS`), and 4× MSAA linear-light `RGBA16F` rendering across Native Linux (Wayland+Vulkan) and Freestanding WebAssembly (`WebGPU` + `WebGL2`, `0` runtime VMs).

*(Pre-rewrite Clay history is archived at tag `legacy-clay-v0.3.0`.)*

---

## 1. Public C11 SDK Design Law & Full 6-Tier Architecture

**Igni (`libigni`) is a public, general-purpose C11 SDK and consumable library** — not an internal-only UI layer for `examples/flagship_site`. External application developers, downstream apps (`ogreland`, `stonebreak.dev`, third-party desktop/web apps), and third-party C11 component libraries consume `libigni` directly. Every engineering decision must respect Igni's **6 architectural tiers**:

| Tier | Layer & Paths | Boundary & Ownership Contract |
| :--- | :--- | :--- |
| **Tier 1: Freestanding Pure-C11 Engine Core** | `include/igni/core/` + `src/core/` → `libigni_core.a`, `build/igni_core.wasm` | `100%` freestanding ISO C11 (`0` OS, POSIX, GPU, font, or image headers). Owns 32-bit generational handles (`ig_node_t`, `ig_sig_t`, `ig_scope_t`, `ig_win_t`, `ig_doc_t`), Hot/Cold SoA pools (`ig_layout_hot_t == 64 B`, `ig_style_hot_t == 40 B`, lazy cold `*_ext_pool`s), Solid-style glitch-free signals/memos/scopes (`IG_SHOW`, `IG_SWITCH`, `IG_FOR`), Flexbox/Wrap/CSS-Grid + sticky solver (`rem`-first), `ig_doc_t` gap buffer, 2D vector tessellator, GLSL 450 shader transpiler, persistent WCAG 2.2 AA+ a11y tree, transport-agnostic `ig_channel_t` / `ig_action_t` / `ig_smooth.h`, and the platform-agnostic `ig_render_plan_t` compiler. |
| **Tier 2: Retained Standard Component & Canvas Library** | `src/core/ig_comp_*.c`, `ig_canvas2d.c`, `ig_agent_ui.c` | `65` retained design-system widgets, `65` vector icons, `IG_CANVAS_2D` (`ig_painter_t`), `IG_ARC_TEXT`, `IG_SHADER_CANVAS` (`512 B` `IgShaderUbo`), and lazy per-window services (Command Palette, Hint Mode, Find, Context Menu, Toast queue, Element Inspector) — isolated per `.c` unit so unused features dead-code-strip to `0 B` in consumer builds (`site/igni_hello.wasm`). |
| **Tier 3: Public Consumable C11 SDK Surfaces** | `include/igni/igni.h` + opt-in `include/igni/short.h`, `igni.pc` | Dual first-class pure-C11 consumption modes for external apps and third-party widget libraries:<br>• **Explicit C11 Library ABI (`<igni/igni.h>`):** Collision-free `ig_*` / `IG_*` functions and zero-bitfield structs (`ig_build_*(ctx, &spec) -> ig_node_t`, `ig_node_*(ctx, node, ...)`), `-std=c11 -Wpedantic` clean across `gcc`, `clang`, and `musl-gcc`.<br>• **Opt-In Declarative View & Component Layer (`<igni/short.h>`):** Restrained ISO C11 designated-initializer macros (`BOX`, `ROW`, `COL`, `TEXT`, `BUTTON`, ...) plus custom component/container helpers so consumer-written widgets compose identically to built-in widgets. |
| **Tier 4: Thin Platform & GPU Backends** | `include/igni/backends/` + `src/backends/{wayland,vulkan,wasm}/` + `shaders/` + `protocols/` | Implements `ig_backend_vtable_t` under the **Thin-Host Law** (only forwards raw OS events/vblank/DMA-BUF feedback and executes `ig_render_plan_t` in linear `RGBA16F` 4× MSAA with spacing-locked 4-phase CIE $L^*$ LCD-subpixel/OLED typography and Dual Kawase glass): Native Linux (`wayland` + live `linux-dmabuf-v1` `VkDevice` hot-swap + `vulkan` + opt-in `ig_channel_posix.h` / `ig_asset_load.h`) and Freestanding `wasm32` (`wasm_libc.c` + lazy `site/igni_{host,webgpu,webgl2,web_os}.js`). |
| **Tier 5: Shipped Consumer CLI, Workbench Studio & 5 Skills** | `bin/igni`, `bin/musl/igni`, `src/workbench/`, `skills/igni-*` | Installed via `make install` / `igni-sdk-*.tar.gz` / `.igni-pinned`: 15-subcommand 0-dep static `igni` CLI, shared pure-C11 Workbench Studio UI (native `< 2 ms` `.so` reload + in-browser `#/studio` `cc.wasm`), and 5 self-contained consumer skills (`igni-{craft,components,shaders,testing,backends}`). Must stay `100%` generic (`0` internal repo paths). |
| **Tier 6: Internal Igni SDK Maintainer Pipelines & Dogfooded Apps** | `Makefile`, `tools/check_sdk_drift.c`, `tools/gen_*.c`, `tests/`, `examples/*`, `.github/workflows/*` | Strictly inside this repository (**never** installed to consumers): 5-toolchain CI gates, `make check-drift`, API/doc/Studio/benchmark codegen (`gen_api_docs`, `studio_pack_sdk`, `gen_doc_blob`, `gen_site_data_blob`, `gen_benchmarks`, `bench_tools`), and dogfooded apps (`examples/{hello_app,notes,sysmon,workbench_demo,flagship_site}`). |

### Non-Negotiable Public SDK Design Laws
1. **Never Overfit Public APIs to Internal `examples/` Counts:** Do not strip or evict intuitive widget/container struct fields into imperative multi-line ceremony just because internal demo apps rarely touch them. Keep public spec structs coherent across widgets, discoverable via `clangd` `.field` autocomplete, and 100% usable from plain C (`ig_build_*(ctx, &spec)` returning `ig_node_t`) without hidden global cursor state.
2. **First-Class Custom Components & Widget Libraries:** User-authored components and slotted containers must work as true peers of built-in Igni widgets — zero private `_ig_ctx` variable leaks into consumer helper functions, clean `ig_node_t` return handles, non-NULL zero-default specs, and explicit `ig_node_*(ctx, node, ...)` decorator functions so component authors never have to duplicate or forward cross-cutting props unless they want them inline.
3. **Strict Consumer C11 Cleanliness (`make check-drift` Enforced):** Every installed public header (`include/igni/**`) must compile cleanly out-of-tree under `-std=c11 -Wall -Wextra -Werror -Wpedantic -Wshadow -Wstrict-prototypes`, with deterministic zero-bitfield ABI parity across `gcc`, `clang`, `musl-gcc`, and `#/studio` `cc.wasm`.
4. **Zero Internal-Repo Leakage:** Shipped `bin/igni`, `igni --help` (`tools/igni_cli_catalog.h`), `igni doc`, `igni schema`, Ch. 14 (`#/docs/igni-cli`), and `skills/igni-*` MUST never hardcode `examples/flagship_site`, `ROADMAP.md`, or maintainer-only `make` targets.

---

## 2. Consumer App Loop (`igni`-Only for All Apps, Including `examples/*`)

When orienting on C trees or building, hot-reloading, and verifying **any Igni application** (including `examples/flagship_site`, `examples/hello_app`, `examples/notes`, `examples/sysmon`, and `examples/workbench_demo`), **always use `./bin/igni` — never `grep -r`/`sed -n`, ad-hoc `make` app targets, or bash/`ctl`/Playwright screenshot scripts:**

```bash
# 1. ORIENT (< 15 ms) — never blind-grep or sed-paginate C files first
./bin/igni index <subdir> --json                 # Scoped file map, routes, shaders & oversize files
./bin/igni index outline <file.c> --json         # Structs, functions, widgets & exact line spans
./bin/igni index find <sym-or-ui-label> --json   # Symbol, route, shader & visible UI-label lookup

# 2. BUILD & LIVE CO-DESIGN (< 1 s -O0 unity; auto-compiles shaders/*.frag & WASM chunks/*.c)
./bin/igni build <app> [--mod | --wasm | --release]
./bin/igni workbench <app> --live                # Interactive studio (< 2 ms .so reload, A/B, pins)
./bin/igni workbench <app> --detach --json       # Non-blocking live window returning ready ctl sock + pid

# 3. ONE-SHOT VERIFY + 1 IMAGE READ (build + strict/off-road lint + stress-text + 1152ms live-tick click gate
#    + rendered-pixel shader/vector contrast + audit --explore all overlays + optional --ref 3-col diff)
./bin/igni check <app> --stress-text --screenshots-dir /tmp/chk --json
# -> Inspect ONE image via read_file("/tmp/chk/contact_sheet.png")
```

---

## 3. Product Surfaces & 4-Part Definition of Done

Never create throwaway `examples/*_showcase` demo apps (`examples/m2_showcase*` and `m3_showcase*` are frozen legacy CI regression targets only). Every user-facing feature, component, CLI flag, or shader capability ships across **all four surfaces in the same slice**:

1. **Pure-C11 SDK (`include/igni/` + `src/`):** Freestanding ISO C11 core (`0` OS/GPU headers, `0 B` `hot_slab` growth, `0 B` dead-code strip in `site/igni_hello.wasm`), `<igni/short.h>` aliases, and thin Wayland+Vulkan + Freestanding WASM (`WebGPU`/`WebGL2`) backends.
2. **Unified `igni` CLI, Catalog & Offline Docs (`tools/` → `bin/igni` & `bin/musl/igni`):** Sync `tools/igni_cli_catalog.h`, `tools/gen_doc_blob.c` (`igni doc` & `igni schema`), `tools/igni_init_templates.h` / `igni_bp_*.h` (`igni init`), `tools/gen_api_docs.c` (`make update-api-docs`), `igni lint`, and internal `tools/check_sdk_drift.c` (`make check-drift`).
3. **Dogfooded Flagship Website (`examples/flagship_site/` → `site/` / `igni.stonebreak.dev`):** Wire into Component Wiki (`#/components/...`), Docs Handbook (`#/docs/...`), Live Studio (`#/studio`, refreshing `make studio-sdk`), Benchmarks (`#/benchmarks`), and Examples (`#/examples/...`) in modular `<= 1,000`-line files (`<= 220`-line `mount_*` fns, `0` `--strict-hygiene` or `igni check --stress-text` defects, verified in Chromium WebGPU/WebGL2 + Zen via `igni verify --wasm`).
4. **5 Consumer Engineering Skills (`skills/igni-*/SKILL.md`):** Keep `igni-craft`, `igni-components`, `igni-shaders`, `igni-testing`, and `igni-backends` synced in plain engineering English.

---

## 4. Igni SDK Maintainer Pipelines, Codegen & Dynamic Benchmarking (`make`)

Compiler artifacts are isolated per toolchain (`build/{gcc,clang,musl,asan,wasm,release-*}/`) so parallel builds never clobber `.o` caches. Know and run the exact SDK pipeline for what you touched:

### 4.1 Core SDK Build, Drift & Multi-Toolchain Test Gates
- `make -j$(nproc) all tools musl-tools wasm-sdk-objs`: Builds `libigni_{core,native}.a`, `libigni.a`, `bin/igni`, 0-dep static `bin/musl/igni` (`64 KB` page-aligned on `arm64`), `bin/gen_api_docs`, and both ABI-stable non-LTO (`build/wasm/sdk/`) + LTO (`build/wasm/`) WASM SDK archives (`libigni_wasm_{os,pic}.a`).
- `make check-drift` (`./bin/check_sdk_drift`, built from `tools/check_sdk_drift.c`): **Mandatory internal SDK repo gate** verifying zero `AGENTS.md`/`ROADMAP.md` staleness or `> 24 KB` bloat, zero consumer skill/doc leakage of internal SDK checks, 100% public symbol coverage in API docs, component/icon/skill count sync, `IgShaderUbo` comment parity, Web-Shell Thin-Host JS hygiene, and WASM chunk/leak tripwires.
- `make -j$(nproc) check-fast` (`< 10 s` warm): Fast inner-loop SDK gate (GCC core/Wayland/Vulkan/`v0.5` unit suites + `make bench-m1` + `igni lint` + `make check-drift` + 20-case headless site matrix).
- `make -j$(nproc) check`: Full pre-commit/release gate across **all 5 toolchains** (`gcc`, `clang`, static `musl-gcc -static`, Clang ASan+UBSan+LSan, freestanding `wasm32`), all unit/journey/mock-compositor/CLI suites (`test_m1..m10`, `test_v5_*`, `test_workbench_shared`), stateful `--explore` across all 4 apps, `make check-drift`, and `make wasm`.
- `make release` & `make install PREFIX=/tmp/igni-sdk-smoke`: Builds stripped `-Oz -flto` native binaries (`bin/release/igni-{hello,site,notes,sysmon}`) and stages the distributable C11 + WASM + `igni.pc` + Skills SDK tree.

### 4.2 Public Header, API Reference, Compressed Doc Blobs & Studio `cc.wasm` Sync
Whenever **any** public header (`include/igni/{igni,short}.h`, `include/igni/core/*.h`), widget spec, or CLI/handbook text changes, run this sequence in order:
1. **`make update-api-docs` (`tools/gen_api_docs.c` → `examples/flagship_site/site_api_data.h`):** Curate any new public functions, `typedef`s, or macros in `tools/gen_api_docs.c` and regenerate `site_api_data.h` (`./bin/gen_api_docs --check` verifies zero header drift).
2. **`make studio-sdk` (`tools/studio_pack_sdk.c` → `site/studio/sdk_headers.json`):** Repacks all public headers + `src/backends/wasm/studio_inc/**` into the virtual WASI filesystem mounted by `#/studio`'s off-main-thread in-browser C11 compiler (`site/studio/{cc.wasm,studio_worker.js,studio_bridge.js}` — see [docs/studio-compiler.md](docs/studio-compiler.md) if rebuilding `cc.wasm` from `tyfkda/xcc`).
3. **`make site-data` (`tools/gen_site_data_blob.c` → `build/site_data/*_blob_z.h`) & `make tools musl-tools` (`tools/gen_doc_blob.c` → `build/igni_doc_blob_z.h`):** Rebuilds RFC 1951 DEFLATE payloads for the Flagship Site and static `bin/musl/igni` offline `igni doc` / `igni init` blueprints.

### 4.3 Dynamic Benchmarking & Hard Performance/Footprint Budgets (Never Hand-Edit Numbers!)
All published numbers across Home, Manifesto, Docs, `#/benchmarks`, `igni --help`, and `igni schema` come from **`IG_BENCH_*` macros in `examples/flagship_site/site_benchmarks_data.h`**, generated programmatically in pure C11 by **`tools/gen_benchmarks.c` (`0` Python, `0` `system()`):**
- **Full Local Hardware + Footprint Refresh (`make update-benchmarks`):** Builds `make release`, `bin/musl/igni`, `build/igni_core.wasm`, `site/igni_hello.wasm`, and `site/igni_site.wasm` + `site/chunks/*.wasm`; runs `make bench-m1` (`./bin/bench_m1_core`, median of 3 across 100k-node mount, layout, dirty-subtree, paint-only `ns/op`, diamond signals, teardown, 100k virtual scroll, and render-plan compile); measures cold `musl` CLI compile time and live `igni` speeds (`lint`, `doc`, `schema`, `doctor`, `verify`, `audit --explore`); counts exact pure-C11 LOC and live catalog counts; and atomically writes `site_benchmarks_data.h`. **After `make update-benchmarks`, run `make site-data && ./bin/igni build examples/flagship_site --wasm --release --out site/igni_site.wasm` so `site/` embeds the updated numbers.**
- **Headless CI Refresh & Fast LOC Drift Check (`make update-benchmarks-ci` & `./bin/gen_benchmarks --check-loc`):** Used in `.github/workflows/release.yml` to measure live CI artifacts while preserving hardware-verified Wayland+Vulkan GPU stamps; `--check-loc` enforces `<= 5%` LOC drift inside release checks.
- **Hard Latency & Footprint Gates (`make bench-tools` & `make bench-m1`):**
  - `make bench-tools` (`tools/bench_tools.c`): Enforces 10 wall-clock CLI budgets (`lint/schema/doc/ctl <= 50 ms`, `doctor <= 200 ms`, `verify`, `audit --explore`, `verify --wasm <= 4500 ms`).
  - `make bench-m1` (`./bin/bench_m1_core --check-budgets`): Enforces `< 25 ms` 100k mount, `< 120 ns` paint-only update (`0` layout passes), `<= 8` dirty-subtree visits, `< 25 µs/frame` 100k virtual scroll, and untouched cache-line hot slabs (`ig_layout_hot_t == 64 B`, `ig_style_hot_t == 40 B`; optional fields go in cold `*_ext_pool`s).
  - **Binary Caps & `0 B` Dead-Code Strip:** Optional subsystems compile in isolated `.c` / `libigni_wasm_{os,pic}.a` units so unused features strip to `0 B` in `site/igni_hello.wasm` (verified by `WASM_HELLO_OPT_IN_LEAK` and `NATIVE_HELLO_OPT_IN_LEAK` tripwires). Never code-golf, push boilerplate onto app consumers, or unilaterally raise any `*_MAX_BYTES`/perf cap to satisfy a build—audit dead-code stripping first, and **halt and escalate to the user for explicit approval** before raising any budget cap across `Makefile`, `tools/check_sdk_drift.c`, or `.github/workflows/*.yml`.

---

## 5. Complete Repository Map & Release / CI Architecture

- **`include/igni/core/ig_version.h`:** Single integer source of truth (`IGNI_VERSION_MAJOR/MINOR/PATCH`) driving `Makefile`, `libigni`, `igni`, `igni schema`, examples, and release tags.
- **`include/igni/` + `src/core/` (`libigni_core.a`):** Pure freestanding ISO C11 (`-std=c11 -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes`, `0` OS/GPU/POSIX/font/image headers, `ig_core_unity.c`).
- **`include/igni/backends/` + `src/backends/{wayland,vulkan,wasm}/` + `protocols/`:** Thin platform/GPU backends behind `ig_backend_vtable_t` (`wayland` + vendored `protocols/{wlr-layer-shell-unstable-v1,ext-session-lock-v1,xdg-decoration-unstable-v1,linux-dmabuf-v1}.xml`; `vulkan` 4× MSAA `RGBA16F` + `dualSrcBlend` LCD/OLED FreeType/HarfBuzz/Color-Emoji atlas + opt-in `ig_asset_load.h`; `wasm` freestanding `wasm32` `wasm_libc.c` + WebGPU/WebGL2).
- **`src/workbench/` + `include/igni/workbench/ig_workbench.h`:** Shared pure-C11 Workbench Studio UI compiled into **both** native `bin/igni workbench` and browser-embedded `#/studio` (`make test-workbench-shared`).
- **`shaders/` (Internal Core Optical Passes — 3 Targets):** Core `ui_sdf` (plus `-DIG_NO_DUAL_SRC` `ui_sdf_nodual` fallback), `ui_vector`, `ui_blur`, and `ui_shader.vert` maintained across Vulkan GLSL 450 (`make shaders` via `tools/pack_spv.c`), WebGPU WGSL (`shaders/webgpu/*.wgsl`), and WebGL2 GLSL ES 3.00 (`shaders/webgl2/*.{vert,frag}`). *(App-level `IG_SHADER_CANVAS` shaders in `examples/*/shaders/*.frag` are single-source GLSL 450 transpiled automatically by `igni shader` / `igni build`.)*
- **`site/` (Zero-Bundler Web Shell, Lazy Chunks & AI/SEO Discovery):** Split lazy browser runtime (`site/igni_host.js` + on-demand `igni_webgpu.js`, `igni_webgl2.js`, `igni_web_os.js`), `site/index.html` (`100dvh`, `visualViewport`, `overscroll-behavior: none`, `@media print`), `site/chunks/igni_site_*.wasm` (9 shared-memory lazy route chunks), `site/studio/` (`cc.wasm` + `sdk_headers.json`), and discovery files (`site/llms.txt`, `site/.well-known/ard.json`, `site/sitemap.xml`, `site/robots.txt`, `site/CNAME`, `site/og-image.png`).
- **`.github/workflows/{ci.yml,release.yml}`:** `ci.yml` runs on push/PR across GCC+WASM, Clang+`musl`+ASan/UBSan+`check-drift`, and native `linux-x86_64` + `linux-arm64` (`64 KB` ELF page-aligned static CLI + `make install` `pkg-config` smoke test). `release.yml` runs on `v*` tags: executes `make update-benchmarks-ci`, deploys `site/` to GitHub Pages (`https://igni.stonebreak.dev/`), packages `igni-<tag>-linux-{x86_64,arm64}`, `igni-sdk-*.tar.gz`, and `igni-demos-*.tar.gz` with `SHA256SUMS.txt`, and publishes the GitHub Release.
- **Pre-Release Sign-Off Sequence (Never `git push` or push tags without explicit user approval):**
  1. Strip temporary `ig_ab_register()` hooks; sync `ig_version.h`, `ROADMAP.md` (`<= 24 KB`, `[x]` statuses + 1-row Shipped Releases table), `README.md`, `DESIGN-SYSTEM.md`, `BACKEND-GUIDE.md`, `docs/architecture-v1.md`, `site/{llms.txt,.well-known/ard.json,sitemap.xml}`, and `.github/workflows/{ci,release}.yml`.
  2. Run `make update-api-docs && make studio-sdk && make -j$(nproc) all tools musl-tools wasm-sdk-objs && make site-data`.
  3. Run `make update-benchmarks && make site-data && ./bin/igni build examples/flagship_site --wasm --release --out site/igni_site.wasm`.
  4. Verify `make check-drift`, `make bench-tools`, `make -j$(nproc) check`, `./bin/igni check examples/flagship_site --stress-text --screenshots-dir /tmp/chk --json` (inspecting `/tmp/chk/contact_sheet.png`), and `./bin/igni verify --bin ./bin/igni-site --wasm ./site --browser all --require-webgpu --json`.

---

## 6. Non-Negotiable Rules

1. **Zero Host/Compositor Coupling & Thin-Host Law:** Never import distro/compositor internals or HTTP libraries into `igni`. Platform hosts (`wayland`, `wasm`, `site/igni_*.js`) ONLY forward raw OS events and execute `ig_render_plan_t` commands—never duplicate touch/scroll physics, font rounding, or flagship-site features inside generic host JS.
2. **Pure ISO C11 Core & `100%` Pure `.c` Authoring:** `include/igni/core/` and `src/core/` include zero OS/GPU/POSIX/font/image headers (`0` custom DSLs or templating outside ISO C11).
3. **Strict Hygiene, Modular Docs & Craft (`<= 24 KB` `AGENTS.md`/`ROADMAP.md`, `0` Diary Files):** Keep C files `<= 1,000` lines and `mount_*` functions `<= 220` lines (`igni lint --strict-hygiene`), bound all dynamic text, write plain engineering prose (zero `ALL_CAPS` enum laundry lists), keep `ROADMAP.md` synced within `< 5` commits (`[x]`/`[ ]` statuses + 1-row shipped delta table, deep specs in `docs/<topic>.md`), and **never `git push` without explicit user approval**.
