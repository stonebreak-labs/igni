# Ignite UI (`libigniteui`) Design System Specification

> **Standalone specification** shipped directly inside `libigniteui` alongside the pure-C11 agent skills suite (`skills/ignite-ui-{craft,testing,components,backends}/SKILL.md`), `igni doc`, and `igni schema`.

**Ignite UI** is a standalone, OS- & compositor-agnostic **pure ISO C11 Data-Oriented Retained UI Framework** with SolidJS-inspired fine-grained signals, owned Flexbox/Wrap/CSS Grid layout, OLED-ideal 4-phase CIE $L^*$ typography, linear-light `RGBA16F` + 4× MSAA Post-FX & Vector GPU rendering, strict **Responsive Design 101**, **WCAG 2.2 AA+** accessibility, and zero-Python agent-native verification. *(Note: the pre-rewrite snapshot for legacy Ogreland apps is preserved strictly on the archived `v0.3.0` git tag.)*

---

## 1. Design Principles

1. **Mount-Once Retained Craft, Zero Immediate-Mode Churn:** Applications construct contiguous Struct-of-Arrays (SoA) nodes once inside `IUI_MOUNT(ctx, root)` using 32-bit generational handles (`iui_node_t`, `iui_scope_t`, `iui_sig_t`, `iui_win_t`, `iui_doc_t`) and update leaf values reactively through typed signals (`iui_tsig_*` + `iui_get`/`iui_set`). Paint-only mutations trigger **`0` layout passes**.
2. **Responsive by Construction (5 Viewport Regimes in CSS `rem`):** Every interface adapts seamlessly across `IUI_BP_XS` (`< 24rem`), `SM` (`24..34rem`), `MD` (`34..48rem`), `LG` (`48..64rem`), and `XL` (`>= 64rem`), with full `10–28 px` (`200%` WCAG 1.4.4) dynamic scaling and automatic scrollbar gutter reservation (`.auto_gutter = true` / `IUI_SCROLL`).
3. **WCAG 2.2 AA+ Built Into Every Primitive:** Linearized IEC 61966-2-1 contrast (`>= 4.5:1` text / `>= 3:1` UI controls), automatic dark/light button ink (`iui_wcag_on_color()`), mandatory `.a11y_label` on icon buttons, `>= 24×24 px` hit targets, reading-order `Tab`/`Shift+Tab` + crisp `2 px` focus rings, modal focus traps, `Esc` dismissal hierarchy, `IUI_TEXT_ELLIPSIS` automatic truncation tooltips, and `calm_motion`.
4. **Atomic, 100% Idempotent Themes & Honest Optical Rendering:** All four curated presets switch atomically between frames (`layout_passes_delta == 0`, `0.0000%` roundtrip pixel drift) and render in linear-light `RGBA16F` with 4× MSAA, analytical `erf` SDF drop shadows, pooled Dual Kawase frosted backdrop blur, blue-noise dithered gradients, and 4-phase OLED grayscale CIE $L^*$ glyphs.

---

## 2. Design Token Architecture (`iui_tokens_t` in `core/iui_theme.h`)

Tokens are deterministically computed from scratch via `iui_tokens_build(&tok, &theme, accent_override_or_null)` across **4 built-in presets** (plus optional host callback `iui_theme_load_with()`):

| Preset Enum | Display Name | Mode | Base | Card | Elevated | Electric Cyan | Molten Amber |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `IUI_PRESET_STONEBREAK_DARK` *(alias `IUI_PRESET_IGNITE_CARBON`)* | Stonebreak Dark *(Basalt Obsidian)* | Dark | `#0b0e13` | `#191c21` | `#272a2f` | `#00a3d9` | `#f2a879` |
| `IUI_PRESET_STUDIO_INDIGO` | Studio Indigo | Dark | `#0b0c10` | `#13151d` | `#1b1e29` | `#818cf8` | `#fbbf24` |
| `IUI_PRESET_STONEBREAK_LIGHT` *(alias `IUI_PRESET_ALABASTER_LIGHT`)* | Stonebreak Light *(Cool Alabaster)* | Light | `#f8f9ff` | `#ffffff` | `#e6e8ef` | `#006689` | `#b45309` |
| `IUI_PRESET_WARM_PAPER` | Warm Paper | Light | `#f5f2eb` | `#fffdf9` | `#ede8de` | `#b43e14` | `#a15207` |

**Stonebreak Core Surface Language:**
- **Stepped Tonal Tiers Over Boxy Borders:** Separate regions by stepping `SURFACE_BASE` -> `SURFACE_CARD` -> `SURFACE_ELEVATED` -> `SURFACE_POPOVER` instead of wrapping every card in 4-sided strokes.
- **Analytical Curved Top Specular Rims (`.inner_rim`):** Cards and recessed panels catch light with a smooth 1 px analytical curved inner top specular rim (`inner_rim = 0.075f` default on `IUI_CARD`; `< 0` disables) shaded directly in `ui_sdf`.
- **Crisp Geometry & Frosted Overlays:** `4–8 px` radii on interactive controls, `9999 px` liquid-glass pill tracks on `IUI_SEGMENTED`, Electric Cyan 2 px hairline underlines on `IUI_TABS`/`IUI_NAV_MENU`, and frosted Dual Kawase crystal overlays on modals, drawers, popovers, context menus, and Command Palette.

### 2.1 Semantic Color Tokens (`iui_color_tok_t`)
| Token | Role & WCAG Guarantee |
| :--- | :--- |
| `IUI_TOK_FG_PRIMARY` | `th->fg_bright` (`1.00` alpha) — primary headings, body text, active values |
| `IUI_TOK_FG_SECONDARY` | `alpha(fg_bright, 0.84)` — subtitles, metadata, labels (**never dim `fg_muted`**) |
| `IUI_TOK_FG_TERTIARY` | `alpha(fg_bright, 0.70)` — hints, axis ticks, secondary captions |
| `IUI_TOK_SURFACE_BASE` | Window/page base surface |
| `IUI_TOK_SURFACE_CARD` | Resting cards, inputs, panels |
| `IUI_TOK_SURFACE_ELEVATED` | Raised headers, drawers, split panes |
| `IUI_TOK_SURFACE_POPOVER` | Floating popovers, context menus, Command Palette, modals |
| `IUI_TOK_SURFACE_HOVER` | Tactile pointer hover lift (paint-only, `0` layout work) |
| `IUI_TOK_SURFACE_TINTED` | Accent-tinted active pills and semantic badges |
| `IUI_TOK_SURFACE_SCRIM` | Modal/drawer backdrop dimming scrim |
| `IUI_TOK_BORDER_SUBTLE` / `IUI_TOK_BORDER_STRONG` | Hairline container boundaries and active/selected outlines |
| `IUI_TOK_ACCENT` / `IUI_TOK_ACCENT_FG` / `IUI_TOK_ACCENT_ON` | Primary fill, WCAG `>= 4.5:1` foreground, and exact linear-crossover ink (`L ≈ 0.19`) |
| `IUI_TOK_SUCCESS_FG` / `IUI_TOK_WARNING_FG` / `IUI_TOK_DANGER_FG` | Semantic tone foregrounds (`iui_tone_t`) adapted via `iui_wcag_adapt_fg()` |
| `IUI_TOK_FOCUS_RING` | Crisp `2 px` keyboard focus indicator (WCAG 2.4.7 / 2.4.11) |

### 2.2 True CSS `rem` Scale, 8-Step Typography & Breakpoints
All spatial dimensions derive strictly from **`1rem = base_font_px * zoom`** (`10–28 px` base, `0.5–2.5×` zoom):

- **8-Step Typographic Scale (`iui_type_role_t`):** Paired proportional UI sans + monospace code stack discovered from desktop settings:

| Type Role | Scale (`rem`) | Floor | Family & Usage |
| :--- | :--- | :--- | :--- |
| `IUI_TYPE_DISPLAY` | `2.78rem` | — | Proportional hero / display headlines |
| `IUI_TYPE_H1` | `1.85rem` | — | Proportional page titles |
| `IUI_TYPE_H2` | `1.375rem` | — | Proportional section headings |
| `IUI_TYPE_H3` | `1.125rem` | — | Proportional card / subsection titles |
| `IUI_TYPE_BODY` | `1.00rem` | — | Proportional body copy and control labels |
| `IUI_TYPE_SMALL` | `0.875rem` | `10 px` | Proportional metadata, badges, secondary captions |
| `IUI_TYPE_CODE` | `0.9375rem` | `10 px` | Monospace code blocks, shell strips, standard code editors |
| `IUI_TYPE_CODE_SM` | `0.785rem` | `10 px` | Compact monospace IDE density (`.compact` `IUI_CODE_EDITOR` & dense code panels) |
- **Layout Length Constructors (`core/iui_types.h`):** `iui_rem(n)`, `iui_pct(p)`, `iui_grow(w)`, `iui_fit()`, `iui_fr(w)`, `iui_minmax(min, max)`, `iui_px(n)` (hairlines `<= 6 px` only), `iui_pad_rem(n)`, `iui_pad_xy_rem(x, y)`.
- **Container Breakpoints (`iui_breakpoint(tok, avail_w)`):** `IUI_BP_XS` (`< 24rem`), `IUI_BP_SM` (`< 34rem`), `IUI_BP_MD` (`< 48rem`), `IUI_BP_LG` (`< 64rem`), `IUI_BP_XL` (`>= 64rem`).
- **Declarative Breakpoint Rules (`core/iui_types.h`, `core/iui_scene.h`):** Set `.show_from_bp = IUI_FROM_BP(bp)`, `.show_until_bp = IUI_UNTIL_BP(bp)`, or `.stack_below_bp = IUI_BELOW_BP(bp)` directly on `iui_layout_in_t` / `IUI_BOX` / `IUI_ROW` / `IUI_COL` / `IUI_BUTTON` / `IUI_ICON_BUTTON` / `IUI_BADGE` / `IUI_TEXT`. Breakpoint-hidden nodes are skipped identically to `IUI_DISPLAY_NONE` by layout, painting, hit-testing, `Tab` focus traversal, ARIA, and WCAG auditing. Subscribe reactively via `iui_win_bp_signal(ctx, win)` / `iui_win_width_rem(ctx, win)`, or scope preview frames via `iui_node_set_bp_scope_width(ctx, node, width_px)`.
- **Universal Portal-Root Containment Law (`core/iui_scene.h`):** Every overlay (`IUI_MODAL`, `IUI_DRAWER`, `IUI_POPOVER`, `IUI_SELECT`, `IUI_NAV_MENU`, `iui_win_menu`, `iui_win_tooltips`, `iui_win_toasts`, `iui_win_palette`, custom portals, and drag ghosts) MUST mount inside and clamp to the nearest `iui_node_is_portal_root()` ancestor (marked via `iui_node_set_portal_root()`, such as `igni workbench`'s page stage), mechanically enforced by `iui_audit_window()`.
- **Spacing & Target Rhythm:** `space_2xs..space_xl` (`0.25..1.50 rem`), `rad_sm/md/lg`, `gutter_sb`, `btn_sm/md/lg` (`>= 24 px` floor), `pill_h`, `input_h`, `row_sm/md`, `max_col_w`, `icon_only_w`.

---

## 3. Optical Pipeline & OLED Typography (`shaders/`)

Both native Vulkan (`shaders/*.{vert,frag}`) and browser WebGPU (`shaders/webgpu/*.wgsl`) / WebGL2 (`shaders/webgl2/*.{vert,frag}`) execute the exact same `iui_render_plan_t` command stream:
- **Linear-Light `RGBA16F` + 4× MSAA:** Hardware multisampling eliminates stair-stepping on rotated quads, rounded borders, and vector curves.
- **OLED 4-Phase Grayscale Glyphs:** `FT_LOAD_TARGET_LIGHT` vertical hinting + native FreeType stem darkening + 4 fractional horizontal phases (`0.00, 0.25, 0.50, 0.75 px`), shaded with the continuous CIE $L^*$ dual-envelope luminance curve (`<= 2 LSB` zero RGB fringing on OLED subpixels).
- **Physical-Pixel Text Parity Law:** Every backend (Vulkan and WASM `GlyphAtlas`) MUST measure and rasterize text at the exact same rounded physical pixel size (`phys_px = max(8, round(logical_px * scale))`) with dynamic overhang padding so fractional DPI scales (`1.0×`, `1.25×`, `1.5×`, `2.0×`) wrap, hit-test, and render identically with zero right-edge glyph clipping.
- **Inline Code-Chip Craft (`IUI_PROSE`):** Inline monospace spans inside proportional prose render optically at `88%` of base body font size (`iui_span_font_px`), reserve clean inner pill padding plus an outer breathing gap (`iui_span_pill_insets`) so surrounding `(`, `)`, and `,` punctuation never collides, and are mechanically checked for WCAG AA contrast against their pill background by `iui_audit_window()`.
- **Post-FX Primitives:** Analytical single-quad `erf` SDF drop shadows (`.elev = IUI_ELEV_1..3`), pooled Dual Kawase frosted backdrop blur (`.backdrop_blur`), **Carved Thick-Crystal Glass** (`.glass_crystal = true`, `.glass_bevel_px = 7..10` — inward Snell refraction, subtle RGB chromatic dispersion, Beer-Lambert smoked-crystal/alabaster depth tint, and energy-conserving Fresnel rim with zero gray specular floor), anti-aliased rounded-rect clipping, linear/radial gradients with 2D Laplacian blue-noise dithering, `<= 0.12 px` 2D vector path tessellation + 33 built-in crisp vector icons, and first-class **Custom GPU Shaders (`IUI_SHADER_CANVAS`)** using a locked 512-byte (`32 x vec4`) `std140` uniform block across Vulkan SPIR-V, WebGPU WGSL, and WebGL2 GLSL ES 3.00.

---

## 4. Retained 40-Component Catalog (`core/iui_{builder,doc,shader,components}.h`)

Every component mounts once inside `IUI_MOUNT(ctx, root)` using C11 designated initializers (`{0}` always produces valid WCAG defaults) and supports direct reactive signal bindings:

- **Layout & Containers (8):** `IUI_BOX`, `IUI_ROW`, `IUI_COL`, `IUI_GRID`, `IUI_SCROLL`, `IUI_CARD`, `IUI_ACCORDION`, `IUI_SPLIT_PANE`
- **Buttons & Feedback (3):** `IUI_BUTTON`, `IUI_ICON_BUTTON`, `IUI_BADGE`
- **Selection Controls (5):** `IUI_CHECKBOX`, `IUI_TOGGLE_SWITCH`, `IUI_RADIO_GROUP`, `IUI_SEGMENTED`, `IUI_SELECT`
- **Range & Progress (4):** `IUI_SLIDER`, `IUI_SLIDER_V`, `IUI_PROGRESS_BAR`, `IUI_PROGRESS_RING`
- **Text & Code Engine (6):** `IUI_PROSE` (rich prose with clickable `88%`-scaled inline monospace code chips and pill insets), `IUI_TEXTFIELD`, `IUI_TEXTAREA` (proportional multi-line soft-wrapping editor), `IUI_CODE_EDITOR` (`.wrap = true` soft line wrapping to editor width with line numbers on the first visual row and blank continuation gutters, zero horizontal scrollbar, and accurate syntax/caret/selection/pointer hit-testing across wrapped rows; `.compact = true` IDE density using `IUI_TYPE_CODE_SM`, `1.38×` line height, and a slim 2-digit gutter; `.flush = true` zero-radius transparent edge-to-edge card embedding), `IUI_CODE_BLOCK`, `IUI_SHELL_CMD` (unlimited UTF-8 gap buffer `iui_doc_t`, IME preedit, clipboard, coalesced undo/redo, pluggable `iui_syntax_register_lang()`)
- **Navigation & Chips (4):** `IUI_NAV_MENU` (inline tabs on wide screens, automatic accessible Hamburger button + frosted menu below `collapse_rem` / `collapse_below`), `IUI_TABS`, `IUI_BREADCRUMBS`, `IUI_CHIP_FLOW`
- **Data Views & Virtualization (6):** `IUI_KV_ROW`, `IUI_TABLE`, `IUI_SPARKLINE`, `IUI_VLIST` (100k rows), `IUI_TREE`, `IUI_DND_LIST`
- **Overlays & Per-Window Services (9):** `IUI_MODAL`, `IUI_DRAWER`, `IUI_POPOVER`, plus lazy `iui_win_menu`, `iui_win_tooltips`, `iui_win_toasts`, `iui_win_palette` (`Ctrl+K`), `iui_win_hints` (`Ctrl+J`), `iui_win_inspector` (`Ctrl+Shift+I`) — all contained within the nearest `iui_node_is_portal_root()` ancestor
- **Custom GPU Shaders (1):** `IUI_SHADER_CANVAS` (`iui_shader_register`, `iui_shader_canvas_set_params` with `layout_passes_delta == 0`, scope-owned `iui_on_frame` display-rate pacing gated by `animate_sig` & `prefers-reduced-motion`, sleeping at `0%` idle CPU when paused)

---

## 5. Mechanical Verification (15 Audit Rules & Unified `bin/igni`)

Every rendered window can be audited at runtime via `iui_audit_window()` against **15 mechanical geometric & WCAG 2.2 AA rules**:
- **Geometry, Portal Containment & Typography (5):** `OVERFLOW_X`, `CHILD_OVERFLOW_X`, `CHILD_OVERFLOW_Y` (including escapes beyond an enclosing `iui_node_is_portal_root()` stage), `TEXT_OVERFLOW`, `SIBLING_OVERLAP`
- **WCAG 2.2 AA & Visual Hygiene (10):** `CONTRAST_LOW` (including per-span contrast for `IUI_PROSE` inline code chips against their pill background), `HIT_TARGET_SMALL`, `A11Y_LABEL_EMPTY`, `ARTWORK_DIMMED`, `FOCUS_OUT_OF_VIEW`, `NON_TEXT_CONTRAST`, `FOCUS_RING_CONTRAST`, `FOCUS_OBSCURED`, `HEADING_ORDER`, `DUPLICATE_LABEL`

Zero browser, zero Python, zero allowlists — every design-system law is developed interactively inside `igni workbench` and mechanically verified by **one compiled pure-C11 binary (`bin/igni`, plus `354 KB` static `bin/musl/igni` for CI)** with 10 subcommands:
1. **`igni workbench` *(Primary Co-Development Studio)*:** `< 2 ms` route-preserving `.so` hot-reload host with Linux `inotify` auto-rebuild, inline compiler error banner, Breakpoint (`Full`/`XS`/`SM`/`MD`/`LG`) & Zoom (`100%`/`125%`/`150%`) toggles, Dark/Light switch, DevTools crosshair Element Inspector (`Ctrl+Shift+I`), and Figma-style inline visual review comments (`Ctrl+Shift+C`, `Comment` / `Pins`).
2. **`igni lint`:** Multi-line C11 token scanner enforcing `CORE_ISOLATION`, `NO_LEGACY_CLAY`, `RAW_PIXEL_BP`, `RAW_FIXED_PX`, `RAW_COLOR_LIT`, `DIM_FG_MUTED`, `PIPE_CARET`, `SNPRINTF_SELF`, and `ICON_BTN_NO_A11Y` (`--json`).
3. **`igni verify`:** Parallel multi-core matrix auditor across views × viewports × fractional DPI (`--dpi 1.0,1.25,1.5`) × font sizes × themes (`--json`).
4. **`igni audit`:** One-command headless multi-route audit + `Dark↔Light` roundtrip pixel-diff (`0.0000%`, 0-LSB drift) + steady-cursor anti-flicker + `--explore` stateful WCAG explorer (`--json`).
5. **`igni ctl`:** Live Unix socket driver (`locators`, `click-label`, `drag-label`, `touch-tap`, `touch-swipe`, `touch-down/move/up/cancel`, `dpi <scale>`, `key`, `type`, `batch`, `comments`, `comment-add`, `comment-resolve`, `check-flicker`, `roundtrip-theme`, `assert-audit`, `assert-zero-layout`, `trace`) plus offline PNG `diff` and `filmstrip`.
6. **`igni schema`:** Queryable RFC 8259 JSON catalog (`--component`, `--tokens`, `--cli`, `--audit-rules`, `--compact`) covering the retained component catalog, **4** presets, and **15** audit rules.
7. **`igni doc`:** `< 3 ms` terminal reference for guides, all 40 retained components, 237 API symbols, and all 4 agent skills (`list`, `api`, `show`, `search`, `skills`).
8. **`igni doctor`:** Local toolchain diagnostics + `--check-drift` verifying zero retired symbols, zero doc/header/schema drift, and Mobile Web Shell hygiene (`100dvh` + `visualViewport`, `overscroll-behavior: none`, `GlyphAtlas` physical-pixel text parity, zero duplicated JS touch physics).
9. **`igni init`:** Pure-`.c` project scaffolder (`<hello|dashboard|editor> <dir>`).
10. **`igni learn`:** JSONL failure-to-guardrail ledger (`ingest`, `propose`).
