# Igni (`libigni`) Design System Specification

> **Standalone specification** shipped directly inside `libigni` alongside the pure-C11 agent skills suite (`skills/igni-{craft,components,shaders,testing,backends}/SKILL.md`), `igni doc`, and `igni schema`.

**Igni** is a standalone, OS- & compositor-agnostic **pure ISO C11 Data-Oriented Retained UI Framework** with SolidJS-inspired fine-grained signals, owned Flexbox/Wrap/CSS Grid layout, spacing-locked 4-phase CIE $L^*$ typography (with auto per-monitor LCD RGB/BGR subpixel & OLED `0 LSB` grayscale), linear-light `RGBA16F` + 4× MSAA Post-FX & Vector GPU rendering, strict **Responsive Design 101**, **WCAG 2.2 AA+** accessibility, and zero-Python agent-native verification. *(Note: the pre-rewrite snapshot for legacy Ogreland apps is preserved strictly on the archived `legacy-clay-v0.3.0` git tag.)*

---

## 1. Design Principles

1. **Mount-Once Retained Craft, Zero Immediate-Mode Churn:** Applications author views in pure ISO C11 using `<igni/short.h>` by default (while `<igni/igni.h>` remains the collision-free public header ABI). Flattened `BOX` containers eliminate nested layout and style structs, `VIEW(ctx)` keeps sub-view helpers free of private context leaks, and `COMPONENT` / `CONTAINER` macros build custom widgets and slotted wrappers that compose with `ig_node_*` decorators and `IG_*_CONST` static initializers (see Ch. 20 `#/docs/custom-components` and `igni doc show custom-components`). Every widget mounts once into contiguous Struct-of-Arrays (SoA) pools addressed by 32-bit generational handles and updates reactively through typed signals, with paint-only mutations triggering **`0` layout passes**.
2. **Responsive by Construction (5 Viewport Regimes in CSS `rem`):** Every interface adapts seamlessly across `IG_BP_XS` (`< 24rem`), `SM` (`24..34rem`), `MD` (`34..48rem`), `LG` (`48..64rem`), and `XL` (`>= 64rem`), with full `10–28 px` (`200%` WCAG 1.4.4) dynamic scaling and automatic scrollbar gutter reservation (`.auto_gutter = true` / `IG_SCROLL`).
3. **WCAG 2.2 AA+ Built Into Every Primitive:** Linearized IEC 61966-2-1 contrast (`>= 4.5:1` text / `>= 3:1` UI controls), automatic dark/light button ink (`ig_wcag_on_color()`), mandatory `.a11y_label` on icon buttons, `>= 24×24 px` hit targets, reading-order `Tab`/`Shift+Tab` + crisp `2 px` focus rings, modal focus traps, `Esc` dismissal hierarchy, `IG_TEXT_ELLIPSIS` automatic truncation tooltips, and `calm_motion`.
4. **Atomic, 100% Idempotent Themes & Honest Optical Rendering:** All four curated presets switch atomically between frames (`layout_passes_delta == 0`, `0.0000%` roundtrip pixel drift) and render in linear-light `RGBA16F` with 4× MSAA, analytical `erf` SDF drop shadows, pooled Dual Kawase frosted backdrop blur, blue-noise dithered gradients, and spacing-locked 4-phase CIE $L^*$ glyphs (auto per-monitor 3× LCD RGB/BGR subpixel + OLED `0 LSB` grayscale).

---

## 2. Design Token Architecture (`ig_tokens_t` in `core/ig_theme.h`)

Tokens are deterministically computed from scratch via `ig_tokens_build(&tok, &theme, accent_override_or_null)` across **4 built-in presets** (plus optional host callback `ig_theme_load_with()`):

| Preset Enum | Display Name | Mode | Base | Card | Elevated | Electric Cyan | Molten Amber |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `IG_PRESET_STONEBREAK_DARK` | Stonebreak Dark *(Basalt Obsidian)* | Dark | `#101418` | `#191c21` | `#272a2f` | `#00a3d9` | `#f2a879` |
| `IG_PRESET_STUDIO_INDIGO` | Studio Indigo | Dark | `#0f1119` | `#161924` | `#1f2331` | `#818cf8` | `#fbbf24` |
| `IG_PRESET_STONEBREAK_LIGHT` *(alias `IG_PRESET_ALABASTER_LIGHT`)* | Stonebreak Light *(Cool Alabaster)* | Light | `#f8f9ff` | `#ffffff` | `#e6e8ef` | `#006689` | `#b45309` |
| `IG_PRESET_WARM_PAPER` | Warm Paper | Light | `#f5f2eb` | `#fffdf9` | `#ede8de` | `#b43e14` | `#a15207` |

**Stonebreak Core Surface Language:**
- **Stepped Tonal Tiers Over Boxy Borders:** Separate regions by stepping `SURFACE_BASE` -> `SURFACE_CARD` -> `SURFACE_ELEVATED` -> `SURFACE_HIGHEST` -> `SURFACE_POPOVER` instead of wrapping every card in 4-sided strokes.
- **Analytical Curved Top Specular Rims (`.inner_rim`):** Cards and recessed panels catch light with a smooth 1 px analytical curved inner top specular rim (`inner_rim = 0.145f` default on `IG_CARD`; `< 0` disables) shaded directly in `ui_sdf`.
- **Crisp Geometry & Frosted Overlays:** `4–8 px` radii on interactive controls, `9999 px` liquid-glass pill tracks on `IG_SEGMENTED`, Electric Cyan 2 px hairline underlines on `IG_TABS`/`IG_NAV_MENU`, and frosted Dual Kawase crystal overlays on modals, drawers, popovers, context menus, and Command Palette.

### 2.1 Semantic Color Tokens (`ig_color_tok_t`)
| Token | Role & WCAG Guarantee |
| :--- | :--- |
| `IG_TOK_FG_PRIMARY` | `th->fg_bright` (`1.00` alpha) — primary headings, body text, active values |
| `IG_TOK_FG_SECONDARY` | `alpha(fg_bright, 0.84)` — subtitles, metadata, labels (**never dim `fg_muted`**) |
| `IG_TOK_FG_TERTIARY` | `alpha(fg_bright, 0.70)` — hints, axis ticks, secondary captions |
| `IG_TOK_SURFACE_BASE` | Window/page base surface |
| `IG_TOK_SURFACE_CARD` | Resting cards, inputs, panels |
| `IG_TOK_SURFACE_ELEVATED` | Raised headers, drawers, split panes |
| `IG_TOK_SURFACE_HIGHEST` | Highest opaque tonal surface above `SURFACE_ELEVATED` for active tracks and nested highlights |
| `IG_TOK_SURFACE_POPOVER` | Floating popovers, context menus, Command Palette, modals |
| `IG_TOK_SURFACE_HOVER` | Translucent pointer hover tint for transparent/ghost items (paint-only, `0` layout work) |
| `IG_TOK_SURFACE_CARD_HOVER` | Opaque stepped card hover surface (premultiplied over `SURFACE_CARD` — zero alpha-drop or grey flash) |
| `IG_TOK_SURFACE_TINTED` | Accent-tinted active pills and semantic badges |
| `IG_TOK_SURFACE_SCRIM` | Modal/drawer backdrop dimming scrim |
| `IG_TOK_SURFACE_CODE` | Recessed borderless tonal well (`#06080c` Dark / `#dbdde4` Light) for `IG_PROSE` inline code chips (`>= 12:1` AAA ink contrast) |
| `IG_TOK_BORDER_SUBTLE` / `IG_TOK_BORDER_STRONG` | Hairline container boundaries and active/selected outlines |
| `IG_TOK_ACCENT` / `IG_TOK_ACCENT_FG` / `IG_TOK_ACCENT_ON` | Primary fill, WCAG `>= 4.5:1` foreground, and exact linear-crossover ink (`L ≈ 0.19`) |
| `IG_TOK_SUCCESS_FG` / `IG_TOK_WARNING_FG` / `IG_TOK_DANGER_FG` | Semantic tone foregrounds (`ig_tone_t`) adapted via `ig_wcag_adapt_fg()` |
| `IG_TOK_FOCUS_RING` | Crisp `2 px` keyboard focus indicator (WCAG 2.4.7 / 2.4.11) |

### 2.2 True CSS `rem` Scale, 8-Step Typography & Breakpoints
All spatial dimensions derive strictly from **`1rem = base_font_px * zoom`** (`10–28 px` base, `0.5–2.5×` zoom):

- **8-Step Typographic Scale (`ig_type_role_t`):** Paired proportional UI sans + monospace code stack discovered from desktop settings:

| Type Role | Scale (`rem`) | Floor | Family & Usage |
| :--- | :--- | :--- | :--- |
| `IG_TYPE_DISPLAY` | `2.78rem` | — | Proportional hero / display headlines |
| `IG_TYPE_H1` | `1.85rem` | — | Proportional page titles |
| `IG_TYPE_H2` | `1.375rem` | — | Proportional section headings |
| `IG_TYPE_H3` | `1.125rem` | — | Proportional card / subsection titles |
| `IG_TYPE_BODY` | `1.00rem` | — | Proportional body copy and control labels |
| `IG_TYPE_SMALL` | `0.875rem` | `10 px` | Proportional metadata, badges, secondary captions |
| `IG_TYPE_CODE` | `0.9375rem` | `10 px` | Monospace code blocks, shell strips, standard code editors |
| `IG_TYPE_CODE_SM` | `0.785rem` | `10 px` | Compact monospace IDE density (`.compact` `IG_CODE_EDITOR` & dense code panels) |
- **Layout Length Constructors (`core/ig_types.h`):** `ig_rem(n)`, `ig_pct(p)`, `ig_grow(w)`, `ig_fit()`, `ig_fr(w)`, `ig_minmax(min, max)`, `ig_px(n)` (hairlines `<= 6 px` only), `ig_pad_rem(n)`, `ig_pad_xy_rem(x, y)`.
- **Container Breakpoints (`ig_breakpoint(tok, avail_w)`):** `IG_BP_XS` (`< 24rem`), `IG_BP_SM` (`< 34rem`), `IG_BP_MD` (`< 48rem`), `IG_BP_LG` (`< 64rem`), `IG_BP_XL` (`>= 64rem`).
- **Declarative Breakpoint Rules (`core/ig_types.h`, `core/ig_scene.h`):** Set `.show_from_bp = IG_FROM_BP(bp)`, `.show_until_bp = IG_UNTIL_BP(bp)`, or `.stack_below_bp = IG_BELOW_BP(bp)` directly on `ig_layout_in_t` / `IG_BOX` / `IG_ROW` / `IG_COL` / `IG_BUTTON` / `IG_ICON_BUTTON` / `IG_BADGE` / `IG_TEXT`. Breakpoint-hidden nodes are skipped identically to `IG_DISPLAY_NONE` by layout, painting, hit-testing, `Tab` focus traversal, ARIA, and WCAG auditing. Subscribe reactively via `ig_win_bp_signal(ctx, win)` / `ig_win_width_rem(ctx, win)`, or scope preview frames via `ig_node_set_bp_scope_width(ctx, node, width_px)`.
- **Universal Portal-Root Containment Law (`core/ig_scene.h`):** Every overlay (`IG_MODAL`, `IG_DRAWER`, `IG_POPOVER`, `IG_SELECT`, `IG_NAV_MENU`, `ig_win_menu`, `ig_win_tooltips`, `ig_win_toasts`, `ig_win_palette`, custom portals, and drag ghosts) MUST mount inside and clamp to the nearest `ig_node_is_portal_root()` ancestor (marked via `ig_node_set_portal_root()`, such as `igni workbench`'s page stage), mechanically enforced by `ig_audit_window()`.
- **Spacing & Target Rhythm:** `space_2xs..space_xl` (`0.25..1.50 rem`), `rad_sm/md/lg`, `gutter_sb`, `btn_sm/md/lg` (`>= 24 px` floor), `pill_h`, `input_h`, `row_sm/md`, `max_col_w`, `icon_only_w`.

---

## 3. Optical Pipeline & Spacing-Locked Typography (`shaders/`)

Both native Vulkan (`shaders/*.{vert,frag}`) and browser WebGPU (`shaders/webgpu/*.wgsl`) / WebGL2 (`shaders/webgl2/*.{vert,frag}`) execute the exact same `ig_render_plan_t` command stream:
- **Linear-Light `RGBA16F` + 4× MSAA:** Hardware multisampling eliminates stair-stepping on rotated quads, rounded borders, and vector curves.
- **Spacing-Locked 4-Phase Vertical-Hinted Typography (`ig_theme_set_subpixel_policy`):** Always uses vertical-only Y stem hinting (`FT_LOAD_TARGET_LIGHT` / `FT_LOAD_TARGET_LCD`) + native FreeType stem darkening + 4 fractional horizontal phases (`0.00, 0.25, 0.50, 0.75 px`) + screen-pixel texel locking inside translated layers (`0.0000 px` horizontal kerning/layout distortion, `0` layout passes on switch), shaded with the unified DPI/size-calibrated linear-light CIE $L^*$ dual-envelope coverage curve across Vulkan, WebGPU WGSL, and WebGL2. Defaults to `IG_SUBPIXEL_AUTO` via Wayland `wl_output` + `wl_surface` enter/leave: uses 3× horizontal linear-light RGB/BGR subpixel AA (`FT_LCD_FILTER_DEFAULT` + Vulkan `dualSrcBlend`) on opaque standard-DPI (`< 2.0×`, `< 175 PPI`) unrotated stripe LCDs, and pure `0 LSB` grayscale on OLEDs (`WL_OUTPUT_SUBPIXEL_NONE` / `"OLED"`), `2×+` HiDPI, rotated displays, rotated/arched text (`IG_ARC_TEXT`), translucent layer-shell surfaces, and Browser WASM (explicit overrides: `IG_SUBPIXEL_GRAYSCALE`, `IG_SUBPIXEL_RGB`, `IG_SUBPIXEL_BGR`).
- **Physical-Pixel Text Parity Law:** Every backend (Vulkan and WASM `GlyphAtlas`) MUST measure and rasterize text at the exact same rounded physical pixel size (`phys_px = max(8, round(logical_px * scale))`) with dynamic overhang padding so fractional DPI scales (`1.0×`, `1.25×`, `1.5×`, `2.0×`) wrap, hit-test, and render identically with zero right-edge glyph clipping.
- **Inline Code-Chip Craft (`IG_PROSE`):** Inline monospace spans inside proportional prose render optically at `88%` of base body font size (`ig_span_font_px`), reserve clean inner pill padding plus an outer breathing gap (`ig_span_pill_insets`) so surrounding `(`, `)`, and `,` punctuation never collides, and are mechanically checked for WCAG AA contrast against their pill background by `ig_audit_window()`.
- **Editorial Typography, Multi-Script Fallback & Color Emoji:** Supports `IG_ALIGN_BASELINE` (`IG_BASELINE`) cross-axis baseline alignment, OpenType `.tabular_nums`, `.letter_spacing_em` tracking, explicit `.weight` (`REGULAR`/`MEDIUM`/`SEMIBOLD`/`BOLD`), opt-in `IG_ARC_TEXT` (`ARC_TEXT`) curved text, HarfBuzz multi-font script fallback & dedicated RGBA8 Color Emoji atlas, and native Wayland `zwp_text_input_v3` IME caret anchoring.
- **Post-FX Primitives:** Analytical single-quad `erf` SDF drop shadows (`.elev = IG_ELEV_1..3`), pooled Dual Kawase frosted backdrop blur (`.backdrop_blur`), **Carved Thick-Crystal Glass** (`.glass_crystal = true`, `.glass_bevel_px = 7..10` — inward Snell refraction, subtle RGB chromatic dispersion, Beer-Lambert smoked-crystal/alabaster depth tint, and energy-conserving Fresnel rim with zero gray specular floor), world-space synchronized GPU diagonal shimmer (`IG_BG_SHIMMER` used automatically by `IG_SKELETON` and `IG_RESOURCE_VIEW` refresh bars across Vulkan, WebGPU WGSL, and WebGL2, falling back to calm static glass under reduced motion), anti-aliased rounded-rect clipping, linear/radial gradients with 2D Laplacian blue-noise dithering, `<= 0.12 px` 2D vector path tessellation + **70 built-in crisp 24×24 vector icons** (`IG_STROKE_VIEWBOX` optical hairline floor + custom `.on_paint_vec`), immediate-inside-retained `IG_CANVAS_2D` (`ig_painter_t` + `ig_viewport_2d_t`), and first-class **Custom GPU Shaders (`IG_SHADER_CANVAS`)** using a locked 512-byte (`32 x vec4`) `std140` uniform block + dual textures (`u_image`, `u_image_b`) across Vulkan SPIR-V, WebGPU WGSL, and WebGL2 GLSL ES 3.00.

---

## 4. Retained 66-Component Catalog (`core/ig_{builder,doc,arctext,shader,components,collections,listitem,canvas,keymap,datagrid,resource,action,channel,json,smooth,router,agent}.h`)

Every component mounts once using `<igni/short.h>` by default (or canonical `#include <igni/igni.h>` `IG_*` for collision-free libraries/headers) with C11 designated initializers (`{0}` always produces valid WCAG defaults). Components support direct reactive signal bindings, declarative positioning and hover/menu states, scope-owned `ig_keymap_t` commands, `ig_action_t` optimistic mutations (`.action`), `ig_channel_t` single-codepath wire channels with chaos replay, `ig_smooth.h` stream smoothing, `ig_gesture.h` recognizers, and 144 Hz spring/FLIP motion:

- **Layout & Containers (8):** `IG_BOX`, `IG_ROW` (`IG_ALIGN_BASELINE`), `IG_COL`, `IG_GRID`, `IG_SCROLL` (with `IG_POS_STICKY` pinned headers), `IG_CARD`, `IG_ACCORDION` (smooth spring expand), `IG_SPLIT_PANE`
- **Buttons & Feedback (3):** `IG_BUTTON`, `IG_ICON_BUTTON` (square or `IG_BTN_CIRCLE`, `.size_rem`, `.icon_rem`, 70 built-in icons, `.on_paint_vec`, automatic delayed visual `.tooltip`), `IG_BADGE` — tactile elevation (`IG_ELEV_1`, top specular rim, gloss sheen) by default, or `.flat = true` for zero-elevation flat hairline surfaces in dense toolbars/HUDs
- **Selection Controls (5):** `IG_CHECKBOX`, `IG_TOGGLE_SWITCH`, `IG_RADIO_GROUP`, `IG_SEGMENTED` (gliding active pill), `IG_SELECT`
- **Range & Progress (4):** `IG_SLIDER` (`IG_SLIDER_SLIM` media rail, `.buffered_sig`, decoupled `.a11y_label`, user-only `.on_input`/`.on_commit`), `IG_SLIDER_V`, `IG_PROGRESS_BAR`, `IG_PROGRESS_RING`
- **Text & Code Engine (10):** `IG_TEXT`, `IG_TEXT_BIND` (editorial `.tabular_nums`, `.letter_spacing_em`, `.weight`, `overflow-wrap: break-word`, `.max_lines` clamp + auto-tooltip, `IG_TEXT_ELLIPSIS` + auto-tooltip), `IG_PROSE` (rich prose with clickable `88%`-scaled inline monospace code chips and pill insets), `IG_ARC_TEXT` (`ARC_TEXT`: opt-in curved/arched UTF-8 text placing shaped glyphs along a circular arc via `.rise_rem` / `.rise_rem_sig` with exact rotated bounds & WCAG audit), `IG_TEXTFIELD`, `IG_TEXTAREA` (proportional multi-line soft-wrapping editor), `IG_INLINE_EDIT` (click/double-click/`F2`/`Enter` in-place rename with `Esc` revert & focus restore), `IG_CODE_EDITOR` (`.wrap = true` soft line wrapping, `.compact = true` IDE density, `.flush = true` edge-to-edge embedding), `IG_CODE_BLOCK`, `IG_SHELL_CMD` (unlimited UTF-8 gap buffer `ig_doc_t`, Wayland `zwp_text_input_v3` IME, clipboard, coalesced undo/redo, pluggable `ig_syntax_register_lang()`)
- **Navigation & Chips (6):** `IG_ROUTER` (Hash/History `:param` & `#anchor` router + lazy shared-memory WASM chunks), `IG_NAV_MENU` (inline tabs on wide screens, accessible Hamburger menu below `collapse_rem` / `collapse_below`), `IG_MENU_BAR` (desktop horizontal cascading menus), `IG_TABS` (gliding active indicator), `IG_BREADCRUMBS`, `IG_CHIP_FLOW`
- **Data Views, Collections, Virtualization & Async Status (14):** Key-value rows, reactive tables, 100k-row virtualized data grids, sparklines, 100k-row virtual lists, 2D virtualized card grids, multi-slot list items, trees, 64-bit keyed custom-row drag-and-drop lists, skeletons, spinners, alerts, empty states, and one-macro `IG_RESOURCE_VIEW` (`RESOURCE_VIEW`) wired cleanly to `ig_resource_t`, debounced inputs, `ig_action_t`, and `ig_channel_t`.
- **Forms & Pickers (5):** `IG_FORM_FIELD` (bound label + helper + inline `error_sig` alert), `IG_COMBOBOX`, `IG_NUMBER_INPUT` (`+/-` steppers + drag-to-scrub), `IG_DATE_PICKER` (pure-C11 Temporal math), `IG_COLOR_PICKER` (GPU-shaded 2D HSV + Hue/Alpha + `#RRGGBB` + swatches)
- **Media, Canvas & Charts (4):** `IG_IMAGE` (direct-to-metal RGBA8/external GPU textures, mipmaps, `CONTAIN`/`COVER`/`FILL`, SDF rounded clip, blurred/tinted backdrops), `IG_AVATAR`, `IG_CANVAS_2D` (immediate-inside-retained `ig_painter_t` lines/Beziers/arcs/gradients/text/images/hit-regions + `ig_viewport_2d_t` pan/zoom camera), `IG_CHART` (multi-series 4× MSAA line/area/bar vector plots with hover crosshair)
- **Overlays & Per-Window Services (4 + Lazy Services):** `IG_MODAL`, `IG_DRAWER`, `IG_POPOVER` (expand-first, edge-only auto-scroll, `IG_CENTER` align & frameless mode), `IG_HOVER_CARD` (420 ms delayed hover preview with `suppress_sig`), plus lazy `ig_win_keymap`, `ig_win_menu` (with trigger-toggle and live anchor-bounds survival), `ig_win_tooltips`, `ig_win_toasts` (with `ig_toast_push_keyed` cross-remount deduplication), `ig_win_palette` (`Ctrl+K`), `ig_win_hints` (`Ctrl+J`), `ig_win_inspector` (`Ctrl+Shift+I`), and `ig_win_find` (`Ctrl+F`) — all contained within the nearest `ig_node_is_portal_root()` ancestor
- **Custom GPU Shaders (2):** `IG_SHADER_CANVAS` (`ig_shader_register`, `ig_shader_canvas_set_params` with `layout_passes_delta == 0`, dual `u_image` / `u_image_b` GPU texture sampling via `ig_shader_canvas_set_image()` / `ig_shader_canvas_set_image_b()`, scope-owned `ig_on_frame` display-rate pacing gated by `animate_sig` & `prefers-reduced-motion`, sleeping at `0%` idle CPU when paused), `IG_SHADER_PLAYGROUND` / `IG_SHADER_PLAYGROUND_EDITOR` (live GLSL 450 fragment shader playground & drawer editor with in-memory WGSL/WebGL2 transpilation, native SPIR-V compilation, and inline diagnostics)
- **AI & Agent Components (3 + Engine, `core/ig_agent.h`):**
  - `ig_agent_t`: Transport-agnostic, scope-owned OpenAI-compatible streaming agent engine (byte-granular SSE / NDJSON / JSON parser, mid-stream `<tool_call>` / ```` ```json ```` / bare-JSON envelope suppression across chunk boundaries, native `delta.tool_calls` + universal inline tool-call extraction with loose newline recovery, re-entrant sync/async `ig_agent_tool_finish()`, error rollback, and programmatic turn/step timeline APIs shared by deterministic demos and live LLMs).
  - `IG_CHAT_THREAD` (`CHAT_THREAD`): Zero-flicker post-layout pin-to-bottom conversation stream (unpins smoothly on upward user scroll, re-pins near bottom or on new user send), right-aligned tinted user bubbles (`max_w: 88%`), left-aligned assistant turns with direct signal streaming prose (`0` subtree teardown per token), chronological `IG_TOOL_STEP` timelines, and optional empty state with quick-prompt chips.
  - `IG_TOOL_STEP` (`TOOL_STEP`): Stonebreak Core stepped tonal execution row (`SURFACE_ELEVATED`, `0` boxy 4-sided borders, `>= 24×24 px` toggle target), semantic status icon (`ACTIVE`/`DONE`/`WARN`/`ERROR`), `.overflow = IG_TEXT_ELLIPSIS` label with auto-tooltip, right-aligned monospace metric, and optional collapsible code drawer supporting both live streaming text and syntax-highlighted `IG_CODE_BLOCK`.
  - `IG_CHAT_COMPOSER` (`CHAT_COMPOSER`): Elevated prompt card with fixed-height non-wrapping footer (`2.35rem`, `0` vertical jitter on Send/Stop transitions), `IG_TEXTAREA` (`Enter` sends, `Shift+Enter` newline), reactive Send/Stop button, paint-only `fixed_box` live `tok/s` readout, and optional banner + left accessory slots.

---

## 5. Mechanical Verification (21 Audit Rules & Unified 15-Command `bin/igni`)

Every rendered window can be audited at runtime via `ig_audit_window()` against **21 mechanical geometric, WCAG 2.2 AA & Stonebreak design-system rules**:
- **Geometry, Portal Containment & Typography (5):** `OVERFLOW_X`, `CHILD_OVERFLOW_X`, `CHILD_OVERFLOW_Y` (including escapes beyond an enclosing `ig_node_is_portal_root()` stage), `TEXT_OVERFLOW`, `SIBLING_OVERLAP`
- **WCAG 2.2 AA & Visual Hygiene (12):** `CONTRAST_LOW` (including per-span contrast for `IG_PROSE` inline code chips against their pill background), `HIT_TARGET_SMALL`, `A11Y_LABEL_EMPTY`, `ARTWORK_DIMMED`, `FOCUS_OUT_OF_VIEW`, `NON_TEXT_CONTRAST`, `FOCUS_RING_CONTRAST`, `FOCUS_OBSCURED`, `HEADING_ORDER`, `DUPLICATE_LABEL`, `FORM_LABEL_UNBOUND`, `IMAGE_ALT_MISSING`
- **Stonebreak Core Design-System Craft (3):** `SURFACE_UNSEPARATED` (distinct surface containers and inline `IG_PROSE` pills must separate from resolved parent background via CIE `|ΔL*| >= 3.0`, elevation shadow, visible border, or Light-mode `light_perim`), `CARD_CRAFT` (resting `SURFACE_CARD` containers forbid boxy 4-sided `BORDER_SUBTLE`, require top specular `inner_rim`, and enforce sibling radius/rim parity), `THEME_LADDER` (monotonic CIE `L*` surface steps, popover/card separation, and strictly darker recessed `bg_dark`)

Zero browser, zero Python, zero allowlists — every design-system law is developed interactively inside `igni workbench` and mechanically verified by **one compiled pure-C11 binary (`bin/igni`, plus `674 KB` static `bin/musl/igni` for CI)** with **15** subcommands (compact TOON default across all 15 commands; `--json` lossless opt-in):
1. **`igni index`:** Pure-C11 static analysis: codebase map, file `outline`, symbol/prototype/route/shader/UI-label `find`, semantic cross-references (`refs`), direct + callback `callers`/`callees`, reactive `signals` dataflow, and transitive `#include` graphs (`includes`).
2. **`igni build`:** Fast `-O0` incremental native, `--release`, `--mod` Workbench `.so`, and auto-chunked freestanding `--wasm` builder (auto-discovering `#include "..."` companion TUs and compiling `shaders/*.frag`).
3. **`igni run`:** Incrementally build and run native apps or serve `--wasm` on localhost.
4. **`igni workbench` *(Primary Co-Development Studio)*:** `< 2 ms` route-preserving `.so` & live GLSL 450 hot-reload host (`--live`, `--detach`, `--bare`, lifecycle `on_unmount`/`on_destroy`) with Linux `inotify` auto-rebuild, Shaders tab, Breakpoint (`Full`/`XS`/`SM`/`MD`/`LG`) & Zoom (`100%`/`125%`/`150%`) toggles, Dark/Light switch, Element Inspector (`Ctrl+Shift+I`), inline review pins (`Ctrl+Shift+C`), and A/B Review (`Ctrl+Shift+A`).
5. **`igni check`:** One-command `.so`-native gate chaining `build` + anti-off-road `lint --strict-hygiene` + `verify --stress-text` + `1152 ms` dynamic live-tick remount/click-cancelled gate + rendered-pixel shader/vector contrast audit (optional `--backdrop <png>`) + `audit --explore` (opened-overlay capture & semantic defect paths) + optional `--ref` 3-column visual diff into an always-on labeled `contact_sheet.png`.
6. **`igni lint`:** Multi-line C11 token scanner enforcing `CORE_ISOLATION`, `NO_LEGACY_CLAY`, `RAW_PIXEL_BP`, `RAW_FIXED_PX`, `RAW_COLOR_LIT`, `DIM_FG_MUTED`, `CARD_RAW_BORDER`, `PIPE_CARET`, `SNPRINTF_SELF`, `ICON_BTN_NO_A11Y`, anti-off-road rules (`RAW_BOX_SLIDER`, `VECTOR_RAW_PX_STROKE`, `MANUAL_HOVER_BOILERPLATE`, `COARSE_REACTIVE_SLOT`), `DYNAMIC_TEXT_UNBOUNDED`, `FILE_TOO_LARGE`, and `FUNCTION_TOO_LARGE`.
7. **`igni verify`:** Parallel multi-core matrix auditor across views × viewports × fractional DPI (`--dpi 1.0,1.25,1.5`) × font sizes × themes × `--stress-text` + pure-C11 `--wasm` Native-vs-Browser parity.
8. **`igni audit`:** Headless multi-route audit + `Dark↔Light` roundtrip pixel-diff (`0.0000%`, 0-LSB drift) + steady-cursor anti-flicker + `--explore` stateful WCAG explorer.
9. **`igni ctl`:** Live Unix socket driver (`locators`, `click-label`, `drag-label`, `touch-tap`, `touch-swipe`, `dpi <scale>`, `key`, `type`, `batch`, `comments`, `ab`, `check-flicker`, `roundtrip-theme`, `assert-audit`, `assert-zero-layout`, `trace`) plus offline PNG `diff` and `filmstrip`.
10. **`igni schema`:** Queryable RFC 8259 JSON catalog (`--component`, `--tokens`, `--cli`, `--audit-rules`, `--compact`) covering all 66 retained components, 4 presets, and 21 audit rules.
11. **`igni doc`:** `< 3 ms` offline terminal reference for guides, all 66 retained components, 5 production `<igni/short.h>` app blueprints (`igni doc show blueprint/<ide-inspector|media-shader|utility-popout|data-saas|ai-workstation>`), auto-generated C11 API symbols, and all 5 agent skills (`list`, `api`, `show`, `search`, `skills`).
12. **`igni doctor`:** Local C11, Wayland, Vulkan, and WebAssembly toolchain diagnostics plus `--wasm <site_dir>` checks verifying Mobile Web Shell hygiene (`100dvh`, `visualViewport`, `overscroll-behavior: none`, `GlyphAtlas` physical-pixel text parity, zero duplicated JS touch physics) and zero-browser WASM lazy chunk contracts.
13. **`igni init`:** Pure-`.c` project scaffolder defaulting to `<igni/short.h>` (`--canonical` for `<igni/igni.h>` on `hello`, `--force` to overwrite) with 3 starter templates (`hello|dashboard|editor`) and 5 production blueprints (`--blueprint <ide-inspector|media-shader|utility-popout|data-saas|ai-workstation>`).
14. **`igni shader`:** Single-source GLSL 450 fragment shader linter, WGSL/WebGL2/SPIR-V transpiler, minifier, and DEFLATE header packer (`init`, `check`, `compile`).
15. **`igni learn`:** JSONL failure-to-guardrail ledger (`ingest`, `propose`).
