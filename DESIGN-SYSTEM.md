# Ignite UI (`libigniteui`) Design System Specification

> **Standalone-ready specification** shipped directly inside `libigniteui` (`src/ui/DESIGN-SYSTEM.md`) alongside its self-contained AI craft skill (`src/ui/skills/ignite-ui-craft/SKILL.md`).

**Ignite UI** is a cross-platform, OS- & compositor-agnostic, pure-C11 + `Clay` + SDF UI toolkit and batteries-included Design System (Linux/Wayland/Vulkan first, architected with an OS-/GPU-agnostic `core/` for future WebAssembly/WebGPU, Windows, and macOS backends). It targets flagship visual craft, strict **Responsive Design 101**, **WCAG 2.2 AA+** accessibility, and **agent-native mechanical enforcement** with a tiny footprint (`~350–450 KiB` standalone binaries, `0` Rust crates, `0` JS/QML VM, `0 MiB` dGPU VRAM on hybrid laptops, `0%` idle CPU).

---

## 1. Design Principles

1. **Right Granularity — Design System First, Not Ad-Hoc App Code:** Applications compose semantic tokens (`iui_tokens_t`) and accessible primitives (`iui_w_*`) rather than hand-coding contrast math, font-scale formulas, focus rings, tooltips, or border hacks in every view.
2. **Responsive by Construction (5 Viewport Regimes):** Every screen adapts cleanly across Narrow tiles (`300–340 px`), Snug font-scaled popouts, Tall half-screen tiles (vertical balance), Wide/Maximized windows (centered `max-width` readable columns over full-bleed backdrops), and Short constrained windows (sticky header + vertical scroll + `>= 12 px` scrollbar gutter + auto-scroll-into-view).
3. **WCAG 2.2 AA+ Built Into Every Primitive:** Linearized IEC 61966-2-1 contrast (`>= 4.5:1` text / `>= 3:1` UI controls), dynamic system font scaling (`10–28 px` / `200%`), full keyboard operability (`Tab`/`Shift+Tab` reading order, crisp `2 px` focus rings, `Enter`/`Space`/Arrow activation, modal focus traps, `Esc` hierarchy), zero mystery truncation, `>= 24×24 px` targets, and `calm_motion`.
4. **Honest Optical Surfaces & Zero Per-Frame Churn:** All geometry, rounded borders, rings, polylines, mipmapped 4× RGSS artwork, blurred backdrops, and glyph quads batch into a single iGPU Vulkan pass with fixed-capacity SoA/arena pools (`0` per-frame heap allocations).

---

## 2. Design Token Architecture (`iui_tokens_t`)

Computed once per frame (or on theme reload) from `iui_theme_t` + optional dynamic accent (e.g., extracted `AlbumColor`) via `iui_tokens_build(&tok, &theme, accent_or_null)`:

### 2.1 Semantic Color Tokens (WCAG 2.2 AA+ Enforced)
| Token | Derivation / Guarantee | Intended Use |
| :--- | :--- | :--- |
| `fg_primary` | `th->fg_bright` (`1.00` alpha) | Headings, active titles, primary values |
| `fg_secondary` | `alpha(th->fg_bright, 0.84)` | Subtitles, metadata, timestamps, default icons (**never dim ANSI `color8`**) |
| `fg_tertiary` | `alpha(th->fg_bright, 0.70)` | Secondary hints, axis labels, muted list metadata |
| `surface_base` | `th->bg` at theme `popup_alpha` | Outer card/window base frosted surface |
| `surface_card` | `bg_dark @ 0.74` (dark) / `bg_card @ 0.84` (light) | Interactive pills, inputs, resting controls over artwork/visualizers |
| `surface_elevated` | `bg_dark @ 0.78` (dark) / `bg_card @ 0.86` (light) | Inline drawers, cards, list panels |
| `surface_popover` | `bg_dark @ 0.94` (dark) / `bg_card @ 0.96` (light) | Floating tooltips, Command Palette, modals |
| `surface_hover` | `alpha(fg_bright, 0.15 dark / 0.10 light)` | Pointer hover lift on ghost/row controls |
| `surface_tinted` | `mix(surface_card, accent, 0.16) @ 0.82` | Active tinted pills, status badges (`Opus 256k`, `OFFLINE`) |
| `border_subtle` | `alpha(fg_bright, 0.16)` | Card/pill/drawer `CLAY_BORDER_OUTSIDE(1)` outlines |
| `border_strong` | `alpha(accent_fg, 0.55)` | Active/selected outlines |
| `accent` | Theme accent or WCAG-lifted `AlbumColor.vivid` | Solid primary fills, progress arcs, visualizer base |
| `accent_fg` | `iui_wcag_adapt_fg(accent, ref_bg, th, 5.2f)` | Accent text & icons (`>= 5.2:1` guaranteed on dark & light glass) |
| `accent_on` | `iui_wcag_on_color(accent)` | Optimal dark (`#0e1015`) vs. light (`#fafcff`) ink on solid `accent` fills (exact linear crossover `L ≈ 0.19`) |
| `success_fg` / `warning_fg` / `danger_fg` | `iui_wcag_adapt_fg(green/amber/crimson, ...)` | Semantic status badges, destructive/active states |
| `focus_ring` | `accent_fg` (`2 px` outline + `1 px` dark contrast halo) | Keyboard focus indicator (WCAG 2.4.7 / 2.4.11) |

### 2.2 True CSS `rem` Relative Unit System, Spacing & Breakpoint Tokens (WCAG 1.4.4 `10–28 px` / `200%`)
All spatial metrics derive strictly from **`1rem = base_font_px`** (`th->base_font_px` initialized via `iui_theme_init_defaults()` / `iui_theme_load_with()`, uncapped across `10–28 px` for full `200%` WCAG 1.4.4 scaling) — **never hardcoded pixel sizes or breakpoints**:

| Helper / Token | Formula (`12px → 16px → 20px`) | Role |
| :--- | :--- | :--- |
| `iui_rem(&tok, n)` | `round(tok->rem * n)` | Primary relative spatial unit (`1rem = base_font_px`) |
| `iui_em(font_px, n)` | `round(font_px * n)` | Local font-proportional spacing/padding |
| `iui_clamp_rem(&tok, min, n, max)` | `clamp(iui_rem(&tok, n), min, max)` | Bounded gutters, radii, margins, card widths |
| `iui_pct(avail, frac)` | `floor(avail * frac)` | Container-proportional splits |
| `iui_breakpoint(&tok, avail_w)` | `IUI_BP_XS (<24rem)`, `SM (<34rem)`, `MD (<48rem)`, `LG (<64rem)`, `XL (>=64rem)` | Container-query breakpoint classes (zero raw-px thresholds) |
| `iui_grid_layout(&tok, avail_w, min_card_rem, gap, min_c, max_c, &cols, &card_w)` | Solves responsive columns & exact card width in `rem` | Responsive grids & horizontal shelves |
| `space_2xs..space_xl` | `0.25 / 0.375 / 0.50 / 0.75 / 1.00 / 1.50 rem` | Semantic padding & gap rhythm |
| `rad_sm / rad_md / rad_lg` | `clamp(0.375/0.55/0.75 rem)` (`4..8`, `6..12`, `9..16 px`) | Consistent corner radii |
| `gutter_sb` | `clamp(0.85 rem, 12, 18)` | Dedicated right scrollbar gutter |
| `btn_sm / btn_md / btn_lg` | `max(24, 1.85rem)` / `max(32, 2.35rem)` / `max(42, 2.95rem)` | WCAG 2.5.8 touch/click targets (`>= 24×24 px` floor) |
| `pill_h / input_h` | `max(26, 2.00rem)` / `max(32, 2.40rem)` | Tabs, drawer pills, search fields |
| `row_sm / row_md` | `max(28, 2.15rem)` / `max(36, 2.75rem)` | Dense lists (sinks, tracks, palette commands) |
| `max_col_w` / `icon_only_w` | `42 rem` / `24 rem` | Readable single-column cap & compact collapse width |
| `surface_scrim` | `rgba(0,0,0,0.58)` (dark) / `rgba(0,0,0,0.42)` (light) | Modal/drawer backdrop scrim token |

---

## 3. Optical Surface & Shader Primitives (`shaders/ui_sdf.frag`)

| `kind` | Primitive | Key Optical Invariants |
| :--- | :--- | :--- |
| `0` | Rounded Rect / Pill / Hairline Border | Exact analytical `sdRoundBox` AA (`0.5 - d`), `CLAY_BORDER_OUTSIDE` only |
| `1` | FreeType/HarfBuzz Text Glyph | 1:1 physical-pixel snap, dirty-band atlas (`backends/vulkan/iui_text_atlas.h`) |
| `2` | Premultiplied RGBA8 Icon (`u_icons`) | Zero dark-edge bilinear halos (`backends/vulkan/iui_icon_atlas.h`) |
| `3` | Rounded / Circular / Rotating Artwork (`u_artwork`) | 5-level per-tile `vkCmdBlitImage` mipmaps + analytical rotation-invariant `textureGrad` + **4× RGSS** (zero minification shimmer on spinning CDs) |
| `4` | Analytical `ColorBloom` | C∞ dual-focal Gaussian glow + 2D Laplacian blue-noise dither (`<= 0.5 LSB`), clipped to card SDF |
| `5` | Analytical `ProgressRing` | Crisp SDF circular track + clockwise/CCW sweep arc + analytical rounded end-caps |
| `6` | Oriented Capsule / Seamless Polyline Ribbon | SDF segment with optional soft exponential glow; `v_params.w > 0.5` uses exact half-open horizontal plane partition `[ax, bx)` for zero joint beads on translucent waveforms |
| `7` | Blurred Artwork Backdrop | `PreserveAspectCrop` 5×5 Nyquist-safe isotropic Gaussian blur on pre-filtered mip (zero ghosting/ringing) + saturation lift + 3-stop top-to-bottom legibility scrim + blue-noise dither, clipped to card SDF |

---

## 4. Responsive Viewport & Wayland Sizing Contract

- **Tiled / Maximized / Resizing (`wm_sized == true`):** Detect `XDG_TOPLEVEL_STATE_{TILED_*,MAXIMIZED,FULLSCREEN,RESIZING}` in `xdg_toplevel.configure`. Honor compositor `(w, h)`, center a `max_col_w`-capped column inside full-bleed backdrops, vertically center tall views via top/bottom flex spacers, and scroll overflowing content inside a `.clip = { .vertical = true, .childOffset = Clay_GetScrollOffset() }` body with a `>= 12 px` right scrollbar gutter + `.auto_scrollbars = true` + wheel scroll.
- **Floating Window / Layer-Shell Popout (`!wm_sized`):** Measure snug height (`CLAY_SIZING_FIT(0)`) up to `max_snug_h`, resize via `zwlr_layer_surface_v1_set_size` or `xdg_surface_set_window_geometry` + `wp_viewport_set_destination`, and re-run layout in the same frame after consuming one-shot edge clicks (`ptr_pressed`/`ptr_released`).
- **Live Reload:** Re-invoke your host theme loader hook (`iui_theme_load_with()`) whenever the host theme or font size changes so switches take effect live without restarting.

---

## 5. Accessibility & Keyboard Navigation Primitives (Implemented in Slice B3a)

- **Input, Clipboard & IME (`core/iui_input.{h,c}` + `backends/wayland/iui_wayland.{h,c}`):**
  - `xkbcommon` keymap + UTF-8 composition + `wl_keyboard.repeat_info` (`timerfd` pollable FD).
  - `wl_data_device` copy/cut/paste (`Ctrl+C/X/V`) and `zwp_text_input_v3` IME (Superwhisper dictation, dead keys, CJK, with cached rect/state change detection).
  - Zero-alloc `iui_textfield_t` (cursor, selection, word jump/delete, placeholder, preedit, focus ring, non-trapping `Tab`).
- **WCAG 2.2 AA+ Focus Manager (`iui_focus_t` in `core/iui_nav.{h,c}`):**
  - Per-frame reading-order registration (`iui_focus_register`) with `Tab`/`Shift+Tab` traversal, modal focus-trap scopes + focus restore, `Enter`/`Space` activation, `Left`/`Right`/`Up`/`Down`/`Home`/`End` composite/slider stepping, auto-scroll-into-view, and double-ring `2 px` WCAG focus indicator (`iui_focus_emit_ring`, hidden on pointer use).
- **Vimium Hint Overlay (`iui_hints_t`, `f` / `Ctrl+J`):**
  - Auto-populated from clickable `iui_focus_t` targets (skipping non-clickable sliders, deduplicating within `6 px`, grouping `24 px` vertical-center row bands with primary `IUI_BTN_SOLID` CTA first in its row) with prefix-free home-row-first codes (`asdfjklghqweruio` / `asdfjklghqweruioptyzxcvbnm`), live prefix narrowing, and direct activation — zero per-app wiring.
- **Fuzzy Command Palette (`iui_palette_t`, `Ctrl+K` / `:`):**
  - Reusable fuzzy-scored modal launcher (`iui_fuzzy_score`) with categories, active badges, `Up`/`Down`/`Ctrl+N`/`Ctrl+P`/`Tab`/`Shift+Tab` keyboard selection (guarded against stationary-mouse hover), click-outside dismiss, and modal focus trap.

---

## 6. First-Class Component Catalog (`core/iui_{tokens,widgets,containers,overlays,controls,data}.{h,c}`)

Every component takes an `iui_ctx_t *ctx` (`{ theme, tok, in, focus, measurer, arena, tip, draw, ui, scroll_id, scope }`), uses **named C11 options structs** (`NULL` or `{0}` always yields a valid WCAG-compliant default), and accepts the shared **`iui_tone_t`** enum (`DEFAULT`, `ACCENT`, `SUCCESS`, `WARNING`, `DANGER`, `MUTED`) so apps never compute colors by hand. Wrap each frame with **`iui_frame_begin(ctx, dt)` / `iui_frame_end(ctx)`** and attach an instance-owned `iui_ui_state_t` (`ctx->ui`) for zero-boilerplate drag, single-open popup, and 144Hz micro-animation state. `ctx->draw` (`iui_draw_pool_t`, verified via bounds-checked `iui_draw_pool_lookup()`) is dispatched natively inside `iui_compile_clay_ex()`:

- **Core Leaf Primitives (`core/iui_widgets.h`):** `iui_w_icon_button`, `iui_w_button`, `iui_w_chip_flow`, `iui_w_artwork`, `iui_w_badge`, `iui_w_list_row`, `iui_w_textfield`, `iui_w_toggle_row`, `iui_w_toast_overlay`, `iui_w_tooltip_overlay`, `iui_w_palette_overlay`.
- **Layer 1 Containers & Feedback (`core/iui_containers.h`):**
  - `IUI_CARD(ctx, id, &opts) { ... }` — scoped frosted card (`DEFAULT`/`ELEVATED`/`TINTED`/`INSET`/`OUTLINED`, optional header/subtitle/badge & tone)
  - `IUI_SCROLL_AREA(ctx, id, &opts) { ... }` — enforces inline `Clay_GetScrollOffset()`, dedicated `gutter_sb` padding, and automatic `ctx->scroll_id` scoping
  - `IUI_ACCORDION(ctx, id, &is_open, &opts) { ... }` — collapsible section (`IUI_ROLE_ACCORDION`, Enter/Space/click toggle, count badge)
  - `iui_w_section_header`, `iui_w_divider`, `iui_w_progress` (determinate `[0..1]` animated fill bar), `iui_w_empty_state` (icon + headline + subtitle + CTA)
- **Layer 1 Focus-Trapped Overlays (`core/iui_overlays.h`):**
  - `IUI_MODAL(ctx, id, &is_open, &opts) { ... }` & `IUI_DRAWER(ctx, id, &is_open, &opts) { ... }` — dimmed scrim, `Esc`/scrim-click dismiss, accessible `×` close button, `IUI_FOCUS_SCOPE_MODAL` trap, and Clay's safe outer `.floating` + inner `.clip` scroll structure built in
- **Layer 2 Interactive Controls (`core/iui_controls.h`):**
  - `iui_w_slider_h` & `iui_w_slider_v` — pointer drag + arrow/Home/End stepping, native `IUI_DRAW_SLIDER_H/V`, live accessible values
  - `iui_w_tabs` (Left/Right nav + auto icon-only collapse) & `iui_w_segmented` (compact segmented pill switch)
  - `iui_w_select` + `iui_select_handle_key` — anchored floating popover (`IUI_FOCUS_SCOPE_POPUP`), Up/Down/Enter/Esc + outside-click dismiss
- **Layer 2 Data Display & Telemetry (`core/iui_data.h`):**
  - `iui_w_kv_row`, `iui_w_table_header`, `iui_w_table_row` (`IUI_ROLE_TABLE_ROW`, Up/Down/Enter, ellipsized cells), and native draw-pool `iui_w_sparkline` (`IUI_DRAW_SPARKLINE`)

---

## 7. Agent-Native Runtime Verification & Enforcement Tooling (`core/iui_audit.{h,c}`, `src/ui/tools/`)

`libigniteui` enforces its entire Design System mechanically across both **compile/CI static lint** and **runtime rendered-frame auditing** — making regressions impossible for either humans or AI agents to ship silently:

- **Runtime Layout, Contrast & A11y Auditor (`core/iui_audit.{h,c}`):**
  - `iui_audit_frame(cmds, focus, draw_pool, measurer, th, w, h, scale, &rep)` + `iui_audit_check_ui_state(ui, &rep)` inspect real `Clay_RenderCommandArray` frames + `iui_focus_t` trees for `OVERFLOW_X`, `TEXT_OVERFLOW`, `TEXT_COLLISION`, `CONTRAST_LOW` (linearized WCAG 2.2 AA), `HIT_TARGET_SMALL` (`< 24×24 px`), `A11Y_LABEL_EMPTY`, `ARTWORK_DIMMED` (`tint.a < 0.90`), `SCISSOR_UNBALANCED`, `DUPLICATE_ID`, and `SCOPE_UNBALANCED`.
  - Standard CLI contract (`iui_cli_parse()` + `iui_cli_apply_theme()`): every `libigniteui` binary supports `--size WxH` / `--width`/`--height`, `--font-size N`, `--theme dark|light`, `--render-png <path>`, `--audit-layout`, `--audit-json` (structured violation JSON with exact fix hints, exits `1` on any failure), and `--dump-tree` (Playwright-style Accessibility & Focus tree JSON with semantic roles & live control values in Tab reading order).
- **Static Design-System Linter (`src/ui/tools/ignite_ui_lint.c` → `bin/ignite-ui-lint`):**
  - Pure-C11 zero-dependency linter banning `RAW_PX_BREAKPOINT`, `RAW_FIXED_SIZE`, `RAW_COLOR_LITERAL`, `CLAY_BORDER_ALL`, `NON_INLINE_SCROLL_OFFSET`, `PIPE_CARET_HACK`, `SNPRINTF_SELF_OVERLAP`, and `DIM_ANSI_FG_MUTED`, with explicit documented escape hatch `/* iui-lint-ok: <reason> */` and zero allowlist.
- **Multi-Viewport Verification Matrix (`src/ui/tools/ignite_ui_verify.c` → `bin/ignite-ui-verify`):**
  - Parallel pure-C11 runner executing every view × viewport (`310×620`..`1280×760`) × font size (`12/16/20 px`) × theme (`dark`/`light`) across all CPU cores through `--audit-json` (and optional `--out-dir` PNG rendering), failing fast with actionable remediation hints on any violation.

---

## 8. Standalone Repository Layout (Target for Post-B4c Split, Before Phase C)

```text
ignite-ui/
├── AGENTS.md                      # Agent-native rules & architecture guardrails
├── DESIGN-SYSTEM.md               # This specification
├── docs/                          # API guide & backend-authoring guide (WASM/WebGPU, Win32, macOS)
├── skills/
│   └── ignite-ui-craft/SKILL.md   # Self-contained AI craft & a11y skill
├── scripts/
│   ├── ignite-ui-lint             # Static Design-System linter
│   └── ignite-ui-verify           # Multi-viewport × font × theme audit matrix
├── include/igniteui/              # Public C11 headers (igniteui.h, core/, backends/)
├── src/
│   ├── core/                      # 100% OS- & GPU-agnostic C11 (tokens, widgets, nav, audit, clay)
│   └── backends/
│       ├── wayland/               # Linux Wayland/xkbcommon/IME/clipboard platform backend
│       └── vulkan/                # Vulkan SDF renderer, text/icon atlases, generic image cache
├── shaders/                       # ui_sdf.{vert,frag}, topo_flow.{vert,frag}
├── examples/                      # Runnable starter, kitchen-sink component showcase & a11y demos
├── tests/                         # Unit, WCAG contrast, focus-order & audit tests
└── igniteui.pc.in                 # pkg-config SDK descriptor
```
