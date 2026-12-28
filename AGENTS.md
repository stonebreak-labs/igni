# Igni (`libigni`) — Pure-C11 UI Framework & SDK Maintainer Manual

> **Docs Map:** Read [ROADMAP.md](ROADMAP.md) for active `[x]`/`[ ]` milestone status, [docs/architecture-v1.md](docs/architecture-v1.md) for the DOD Retained + Signals engine spec, [docs/studio-compiler.md](docs/studio-compiler.md) for the `#/studio` `cc.wasm` compiler & `xcc` linker patch, [DESIGN-SYSTEM.md](DESIGN-SYSTEM.md) for semantic tokens & WCAG laws, [BACKEND-GUIDE.md](BACKEND-GUIDE.md) for `ig_backend_vtable_t` & platform hosts, and [ISSUES.md](ISSUES.md) for regression history. Read [skills/igni-craft/SKILL.md](skills/igni-craft/SKILL.md) before UI work.

**Igni** (`igni.stonebreak.dev`) is a standalone pure ISO C11 Data-Oriented Retained UI Framework pairing Solid-style fine-grained signals, Flexbox/Wrap/CSS-Grid + sticky layout, spacing-locked 4-phase CIE $L^*$ typography (per-monitor 3× LCD RGB/BGR subpixel & OLED `0 LSB` grayscale), 66 retained components, 65 vector icons, `IG_CANVAS_2D`, single-source GLSL 450 `IG_SHADER_CANVAS`, and 4× MSAA linear `RGBA16F` rendering across Native Linux (Wayland+Vulkan) and Freestanding WebAssembly (`WebGPU` + `WebGL2`, `0` VMs).

---

## 1. Public C11 SDK Law & 6-Tier Architecture

**Igni (`libigni`) is a public, general-purpose C11 SDK and consumable library** consumed by external developers, downstream apps (`ogreland`, `stonebreak.dev`), and third-party C11 widget libraries:

| Tier | Paths | Ownership Contract |
| :--- | :--- | :--- |
| **1. Freestanding Core** | `include/igni/core/`, `src/core/` → `libigni_core.a` | `100%` freestanding ISO C11 (`0` OS/POSIX/GPU/font/image headers). 32-bit generational handles, Hot/Cold SoA pools (`ig_layout_hot_t == 64 B`, `ig_style_hot_t == 40 B`), signals/memos/scopes, layout solver, gap buffer, vector tessellator, GLSL 450 transpiler, WCAG 2.2 AA+ a11y/auditor, `ig_channel_t`/`ig_action_t`/`ig_smooth.h`, and `ig_render_plan_t`. |
| **2. Standard Components** | `src/core/ig_comp_*.c`, `ig_canvas2d.c`, `ig_agent_ui.c` | `66` widgets, `65` icons, `IG_CANVAS_2D`, `IG_ARC_TEXT`, `IG_SHADER_CANVAS` (`512 B` `IgShaderUbo`), and lazy window services — isolated per `.c` unit so unused features strip to `0 B` in `site/igni_hello.wasm`. |
| **3. Public C11 Surfaces** | `include/igni/{igni,short}.h`, `igni.pc` | Explicit collision-free `<igni/igni.h>` (`ig_build_*`, `ig_node_*`, zero bitfields, `-std=c11 -Wpedantic` clean) + opt-in `<igni/short.h>` (`BOX`, `ROW`, `COL`, `COMPONENT`, `CONTAINER`). |
| **4. Thin Backends** | `include/igni/backends/`, `src/backends/{wayland,vulkan,wasm}/`, `shaders/`, `protocols/` | Thin `ig_backend_vtable_t` hosts forwarding OS events/DMA-BUF feedback and executing `ig_render_plan_t` in linear `RGBA16F` 4× MSAA: Native Wayland+Vulkan (live `VkDevice` hot-swap + `ig_channel_posix.h`) and Freestanding `wasm32` (`site/igni_{host,webgpu,webgl2,web_os}.js`). |
| **5. Shipped CLI & Skills** | `bin/igni`, `bin/musl/igni`, `src/workbench/`, `skills/igni-*` | 15-subcommand 0-dep static `igni` CLI, shared C11 Workbench Studio UI (`< 2 ms` `.so` hot-reload + `#/studio`), and 5 generic consumer skills (`0` internal repo paths). |
|**6. Internal SDK Pipelines**|`build.c`, `tools/build_*.h`, `Makefile` (shim), `tools/{check_sdk_drift,gen_*}.c`, `tests/`, `examples/*`, `.github/workflows/*`|Zero-dep pure-C11 parallel build driver (8-shard dev core + single-TU release/WASM/CLI, `-MMD` depfiles), 5-toolchain CI gates, `make check-drift`, API/doc/Studio/benchmark codegen, and dogfooded apps (`examples/{hello_app,notes,sysmon,workbench_demo,flagship_site}`).|

**Public SDK Rules:** Never overfit public struct fields to internal `examples/` counts; keep `COMPONENT`/`CONTAINER` custom widgets first-class peers (`0` private `_ig_ctx` leaks); maintain `-std=c11 -Wall -Wextra -Werror -Wpedantic -Wshadow -Wstrict-prototypes` header cleanliness; and never leak `examples/flagship_site`, `ROADMAP.md`, or internal `make` targets into shipped CLI/docs/skills.

---

## 2. Consumer App Loop & 4-Part Definition of Done

Use `./bin/igni` for all apps (TOON-first compact default across all 15 commands; pass `--json` when lossless JSON is needed):
```bash
./bin/igni index <subdir>                                     # + outline <file.c> / find <query> (incl. .h prototypes)
./bin/igni doc <type_or_sym> [...]                            # batched < 3 ms C11 struct/enum/callback & widget docs
./bin/igni build <app> [--mod | --wasm | --release]           # auto-discovers #include "..." companion TUs
./bin/igni workbench <app> --live [--bare]                    # or --detach + igni ctl diagnose
./bin/igni check <app> --stress-text [--backdrop <png>]       # .so-native + always-on contact_sheet.png
```

Every user-facing SDK/CLI/shader feature ships across **all 4 surfaces in the same slice** (never invent throwaway `*_showcase` demos):
1. **Pure-C11 SDK (`include/igni/` + `src/`):** Freestanding core (`0 B` `hot_slab` growth, `0 B` dead-code leak in `site/igni_hello.wasm`), `<igni/short.h>`, and Wayland+Vulkan + WASM parity.
2. **CLI & Offline Docs (`tools/` → `bin/igni`, `bin/musl/igni`):** Sync `igni_cli_catalog.h`, `gen_doc_blob.c`, `igni_init_templates.h`, `gen_api_docs.c`, `igni lint`, and `check_sdk_drift.c`.
3. **Flagship Website (`examples/flagship_site/` → `site/`):** Component Wiki, Docs, `#/studio` (`make studio-sdk`), Benchmarks, and Examples (`<= 1,000` lines/file, `<= 220` lines/fn, verified via `igni verify --wasm`).
4. **5 Consumer Skills (`skills/igni-*/SKILL.md`):** Keep `igni-{craft,components,shaders,testing,backends}` synced as concise C11 reference cards.

---

## 3. SDK Maintainer Pipelines, Codegen & Budgets (`make`)

Build orchestration lives in pure C11 (`build.c` + `tools/build_*.h`, invoked via the 62-line `Makefile` shim with automatic `nproc` worker-pool parallelism and `-MMD` header depfiles); artifacts isolate under `build/{clang,gcc,musl,asan,wasm,release-*}/`:
- **Build & Test Gates:**
  - `make dev` (`~0.6 s` incremental, `~28 ms` warm no-op): Clang+LLD `-O0 -g` 8-shard core (`src/core/ig_core_u0..u7.c`), native backend, `bin/igni`, `bin/igni-hello`, and `igni.pc`.
  - `make all tools musl-tools wasm-sdk-objs`: Full SDK (incl. FatLTO `libigni_release.a` + examples), `bin/igni`, single-TU static `bin/musl/igni`, and non-LTO + LTO WASM SDK archives.
  - `make check-drift` (`./bin/check_sdk_drift`): Enforces `<= 24 KB` docs, zero consumer skill leakage, 100% public API doc coverage, catalog counts, `IgShaderUbo` parity, Thin-Host JS hygiene, and dead-code leak tripwires.
  - `make check-fast`: Dev core/Wayland/Vulkan/`v0.5` suites + `make bench-m1` + `igni lint` + `make check-drift` + 40-case site matrix.
  - `make check`: Full 5-toolchain gate (`gcc`, `clang`, `musl-gcc -static`, Clang ASan+UBSan+LSan, `wasm32`) + `--explore` across all apps + `make wasm`.
  - `make release` & `make install PREFIX=/tmp/igni-sdk-smoke`: Stripped single-TU `-Oz -flto` binaries and SDK staging smoke test.
- **Header / Doc / Studio Sync (run in order after public header, spec, or skill edits):**
  `make update-api-docs && make studio-sdk && make all tools musl-tools wasm-sdk-objs site-data`
- **Dynamic Benchmarks & Hard Caps (never hand-edit numbers or raise caps unilaterally):**
  - `make update-benchmarks` (`tools/gen_benchmarks.c` → `site_benchmarks_data.h`), followed by `make site-data && ./bin/igni build examples/flagship_site --wasm --release --out site/igni_site.wasm` (`make update-benchmarks-ci` in CI).
  - `make bench-tools` (10 CLI latency budgets) & `make bench-m1` (`< 25 ms` 100k mount, `< 120 ns` paint-only update, `<= 8` dirty-subtree visits, `< 25 µs/frame` 100k vscroll, `64 B`/`40 B` hot slabs). Halt and escalate to the user before raising any `*_MAX_BYTES`/perf cap.
- **Core Shaders & Release:** Internal optical passes (`ui_sdf`, `ui_vector`, `ui_blur`, `ui_shader.vert`) stay synced across Vulkan (`make shaders`), `shaders/webgpu/*.wgsl`, and `shaders/webgl2/*`. Never `git push` or tag without explicit user approval.
