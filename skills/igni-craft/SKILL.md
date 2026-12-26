---
name: igni-craft
description: >-
  REQUIRED before designing, editing, or reviewing any Igni pure-C11 interface.
  Enforces the Golden 3-Command Agent Loop (igni index -> igni build / workbench ->
  igni check --stress-text + 1 contact_sheet.png), Clean-Code Hygiene (--strict-hygiene),
  Data-Oriented Retained Scene Graph + fine-grained signals (IG_MOUNT, IG_BOX, IG_GRID,
  ig_scope_alloc, _Generic typed signals, IG_REACTIVE_SLOT, ig_app_run), Responsive Design
  101 in CSS rem, core overflow-wrap: break-word + .max_lines auto-tooltip + IG_ICON_BUTTON
  tooltips, Universal Portal-Root Containment, WCAG 2.2 AA+ contrast & keyboard nav, and
  spacing-locked 4-phase CIE L* typography (auto per-monitor LCD RGB/BGR subpixel & OLED
  0-LSB grayscale) + inline code chips (IG_PROSE).
---

# Igni Craft Skill

Every Igni application MUST feel like a flagship native desktop app across **every window size (`310px` narrow tiles to `1920px+` ultrawide), every system font size (`10–28 px` / `200%` WCAG zoom), every theme preset (Dark & Light with `0.0000%` roundtrip drift), and every keyboard-only workflow** — while compiling cleanly from a single pure `.c` file to native Linux Wayland+Vulkan and freestanding WebAssembly (`WebGPU` + `WebGL2`).

This skill is a **mandatory pre-flight design & review gate**, not an after-the-fact checklist.

---

## 0. The Golden 3-Command Agent Loop (Default Workflow)

Always run Igni's 3-command pure-C11 loop instead of blind `grep`/`sed`, ad-hoc `make` targets, or multi-PNG bash scripts:

```bash
# 1. ORIENT (< 15 ms, ~700–3k tokens) — NEVER blind-grep or sed-paginate C files first!
./bin/igni index <subdir> --json                 # Project map, routes, shaders & oversize files
./bin/igni index outline <file.c> --json         # Exact line spans for structs, functions & widgets
./bin/igni index find <sym-or-ui-label> --json   # Symbol, route, shader & visible UI-label lookup

# 2. BUILD & HOT-RELOAD (< 1 s -O0 unity) — HARD BOUNDARY: use `igni` for ALL app builds!
./bin/igni build <app>                           # Fast -O0 native dev build (< 1 s, .d depfiles)
./bin/igni build <app> --mod                     # Hot-reloadable Workbench .so (~0.8 s)
./bin/igni build <app> --wasm                    # Incremental WASM + auto chunks/*.c + auto-exports (~0.22 s)
./bin/igni workbench <app> --live                # Zero-config live studio (< 2 ms .so hot-reload)
./bin/igni workbench <app> --detach --json       # Non-blocking detached live studio (ready ctl sock + pid)

# 3. VERIFY IN 1 SHOT + 1 IMAGE READ — NEVER write ad-hoc screenshot scripts or read 15 PNGs!
./bin/igni check <app> --stress-text --screenshots-dir /tmp/chk --json
# -> Chains build + lint (--strict-hygiene & anti-off-road) + verify (--stress-text)
#    + 1152ms dynamic live-tick remount/click-cancelled gate + rendered-pixel shader/vector audit
#    + audit --explore (all overlays) + optional `--ref <png-or-dir>` 3-column visual diff
# -> Writes ONE labeled `/tmp/chk/contact_sheet.png`: inspect that single image via `read_file`!
```

**HARD BOUNDARY (`make` vs. `igni`):** `make` is strictly for building the Igni SDK (`libigni`, `bin/igni`, `bin/musl/igni`) and core unit tests (`make check`). **Every app build, `.so` hot-reload, WASM bundle, lint, and verification pass goes through `igni`.**

---

## 1. Pure-C11 DOD Retained & Fine-Grained Signal Craft

Igni is **mount-once, never an immediate-mode render loop**. Components construct retained Struct-of-Arrays (SoA) nodes addressed by 32-bit generational handles (`ig_node_t`, `ig_scope_t`, `ig_sig_t`, `ig_effect_t`, `ig_win_t`, `ig_doc_t`):

1. **Default Struct-Free `<igni/short.h>`, Flattened `BOX`, Custom Components & 5 Blueprints:** Default to `#include <igni/short.h>` in `.c` views for struct-free pure-ISO-C11 authoring, keeping `<igni/igni.h>` as the collision-free public header ABI. Use flattened `BOX` containers with direct layout and style fields, wrap sub-view helpers in `VIEW(ctx)` to avoid leaking private context variables, and author custom widgets and slotted wrappers with `COMPONENT` and `CONTAINER`. Attach tooltips, click handlers, context menus, or subtree accents to any returned `ig_node_t` using explicit `ig_node_*` decorators, and use `IG_*_CONST` brace initializers for file-scope `.rodata` spec tables under strict `-Wpedantic`. Scaffold production starting points with `igni init <dir> --blueprint <name>`, or read `igni doc show custom-components` for full syntax.
2. **Scope-Owned State (`ig_scope_alloc` / `ig_scope_calloc`):** Allocate per-window or per-view state inside `on_mount()` with `ig_scope_alloc(ctx, sizeof(app_state_t))` (never stack variables inside `main()`, which go out of scope when WASM returns to the browser event loop). When a scope disposes, all child nodes, signals, memos, effects, timers, scope-owned event listeners, and `ig_scope_alloc` blocks are reclaimed automatically in $O(k)$ with zero leaks under ASan+LSan.
3. **Compile-Time Type-Safe, Formatted & Persistent Signals (`ig_tsig_*`, `ig_sig_fmt`, `ig_psig_*`):**
   - Prefer `ig_tsig_bool`, `ig_tsig_i32`, `ig_tsig_f32`, `ig_tsig_str`, `ig_tsig_rgba` and `ig_tmemo_*` with C11 `_Generic` `ig_get(ctx, s)` / `ig_set(ctx, s, val)`.
   - Use stack-first `ig_tsig_fmt(ctx, str_sig, fmt, ...)` (or `ig_sig_fmt`) for live readouts instead of `char buf[]; snprintf(); ig_set()` (0 dirty propagation if output matches).
   - Use 1-line `ig_psig_bool/i32/f32/str(ctx, prefs, "key", default_val)` for settings backed by `ig_prefs_t` (`$XDG_CONFIG_HOME` on native, `localStorage` on WASM).
   - Pass `.sig` to widget specs (`.value = s->gain.sig`, `.label_sig = s->txt.sig`, `.tone_sig = s->tone.sig`, `.bg_sig`, `.fg_sig`, `.opacity_sig`, `.visible_sig`, `.disabled_sig`).
   - Scope dynamic per-panel or album-art accent colors to a subtree without mutating global `ctx->tokens` via `BOX(.accent_sig = s->accent.sig)` (or `.accent_color = col, .has_accent = true`, `ig_node_set_accent()`, `ig_bind_accent()`, `ig_node_tokens()`): themes all descendant sliders, buttons, custom `.on_paint_vec` icons, progress bars/rings, badges, tabs, and WCAG focus rings with `0 B` `hot_slab` growth and `0` layout passes (clearing alpha to `0` restores global tokens).
   - Coalesce multi-signal writes inside `IG_BATCH(ctx) { ... }` so downstream memos flush once with zero diamond glitches.
4. **Zero-Layout Paint-Only Updates, Declarative Interactivity & Keymaps:**
   - Updating colors, opacity, transforms, progress fills, hover/press states, scroll offsets, or toggling themes sets ONLY `IG_DIRTY_PAINT` (`layout_passes_delta == 0`). Never tear down and remount subtrees just to change a label, badge tone, or color.
   - Use declarative `.interactive = true`, `.on_click`, `.on_double_click`, `.on_right_click`, `.tooltip`, `.active_sig`, `.hover_bg_tok`, `.press_bg_tok`, `.menu_items`, and `.show_on_parent_hover = true` (zero-layout-shift hover/focus-within reveal) on `BOX`/`ROW`/`COL`/`CARD` instead of hand-rolling 4-callback hover structs.
   - Declare portable keyboard chords (`"Ctrl+S"`, `"Alt+Up"`, `"F2"`) once in a scope-owned `ig_keymap_t` (`ig_win_keymap(ctx, win)`) to auto-populate hotkeys, `ig_keymap_format_tooltip()`, `ig_keymap_build_menu()`, and the `Ctrl+K` Command Palette (`ig_keymap_sync_palette()`).
5. **Declarative Layout Positioning, Sticky Headers & Control Flow:**
   - Set `.pos` (`IG_POS_RELATIVE`, `IG_POS_ABSOLUTE`, `IG_POS_STICKY`), `.inset`, `.aspect_ratio`, `.pointer_events`, `.role`, and `.heading_level` directly on container/media specs (`IG_POS_STICKY` pins scroll section headers in render-plan compilation with `0` extra layout passes).
   - `IG_SHOW(cond_sig, mount_then, mount_else, ud)` for boolean branches; `IG_SWITCH(key_sig) { IG_MATCH(val, fn, ud); ... }` for routed views/tabs; `IG_REACTIVE_SLOT(dep_sig, mount_fn, ud)` only for compact remounting slices.
   - Keyed `IG_FOR(...)` / `IG_FOR_SLICE(...)` (with `IG_SLICE_AT` and automatic GPU FLIP reorder glides), `O(visible)` `IG_VLIST(...)` & 2D responsive `IG_VGRID(...)`, and `ig_selection_t` for multi-selection (`Ctrl+Click`, `Shift+Click`, `Ctrl+A`).
6. **Lazy Per-Window Services, Async Mutations & Single Wire Boundary:**
   - Obtain built-in overlays on demand via `ig_win_keymap`, `ig_win_toasts`, `ig_win_tooltips`, `ig_win_palette`, `ig_win_menu`, `ig_win_hints`, `ig_win_inspector`, and `ig_win_find` — zero manual lifecycle teardown.
   - Deduplicate daemon notifications across transient popout remounts with `ig_toast_push_keyed()`. Context menus (`ig_context_menu_open_at_node`) track their active anchor so re-clicking an open trigger closes cleanly without press-close/click-reopen flicker and survives live row updates.
   - Model async mutations with scope-owned `ACTION` (`ig_action_t`) bound via `.action` on buttons, icon buttons, and menu items (single-flight drop or supersede, optimistic updates + rollback lease via `ig_action_is_leased()`, single-owner per-token toasts). Render async data with one-macro `RESOURCE_VIEW` (`ig_build_resource_view`) and debounce search inputs with `.debounce_ms`.
   - **Single Production Codepath (Zero `demo_mode` Bypasses):** Route both live sockets/APIs and headless/Workbench runs through one `ig_channel_t` wire boundary (`ig_channel_posix_connect_or_replay` on native Linux or `ig_channel_attach_replay_mem` + `ig_chaos_cfg_t` for recorded traces and realistic latency/30 Hz streams).
   - Smooth low-rate (`10–60 Hz`) telemetry and audio streams into `144–360 Hz` displays with `ig_smooth.h` (`ig_smooth_bank_t`, `ig_peak_hold_t`, `ig_phase_accum_t`).

---

## 2. Clean-Code Hygiene & Anti-Off-Road Law (`igni lint --strict-hygiene`)

Giant monolithic view files, 500-line `mount_*` functions, and hand-rolled raw-box controls wreck human review, agent context windows, and runtime UX. `igni lint --strict-hygiene` (run automatically inside `igni check`) enforces both structural hygiene and anti-off-road craft laws:

1. **Feature-Preserving Modular Split Law (`FILE_TOO_LARGE` `<= 1,000` lines, `FUNCTION_TOO_LARGE` `<= 220` lines):** **NEVER delete features, tabs, or controls to shrink line count!** Split logical sections into focused `#include`d `<app>_<section>.h` sub-headers (or `chunks/<route>.c` lazy route modules) and extract sub-panels into `VIEW(ctx)` helpers (`static void mount_<section>(ig_ctx_t *ctx, ...)` with zero `_ig_ctx` leaks), reusable `COMPONENT` widgets, and slotted `CONTAINER` wrappers while keeping the fast `-O0` single-TU unity build (`< 1 s`) intact.
2. **Bounded Dynamic Text (`DYNAMIC_TEXT_UNBOUNDED`):** Every dynamic text binding (`IG_TEXT_BIND`, reactive `.text_sig` / `.label_sig`) MUST explicitly declare its overflow contract: `.wrap = true` (paired with `.max_lines` when clamping card/list previews) OR `.overflow = IG_TEXT_ELLIPSIS` (single-line ellipsis + automatic tooltip). Never mount unbounded dynamic strings inside flex rows, pills, or cards.
3. **Anti-Off-Road Component Rules (Always Prefer First-Party Primitives):**
   - **`RAW_BOX_SLIDER`:** Never hand-roll raw `IG_BOX`/`IG_ROW`/`IG_COL` pointer-drag scrubbers (`IG_EV_POINTER_DOWN` + `IG_EV_POINTER_MOVE`) or manual `(ev->x - rect.x) / rect.w` / `paint_w_frac` track math — use `IG_SLIDER` / `SLIDER(.variant = IG_SLIDER_SLIM, .a11y_label = ..., .on_input = ..., .on_commit = ...)`. (Legitimate `IG_CANVAS_2D` `.on_hit`/`.on_pointer`/`.on_paint` handlers are automatically exempt.)
   - **`VECTOR_RAW_PX_STROKE`:** Never use unscaled `IG_STROKE_RAW_PX` / `IG_STROKE_LOCAL_PX` in app code or `> 2.5f` stroke widths in `<= 24×24` viewBoxes without `IG_STROKE_VIEWBOX` — use `IG_STROKE_VIEWBOX` (`~1.05 px` optical hairline floor) or `.on_paint_vec` on `IG_ICON_BUTTON` / `ICON_BUTTON`.
   - **`MANUAL_HOVER_BOILERPLATE`:** Never attach 3+ imperative `ig_node_on()` pointer-state listeners (`ENTER` + `LEAVE` + `DOWN`/`UP`) to fake hover/press states — use declarative `.interactive = true`, `.on_click`, `.hover_bg_tok`, `.press_bg_tok`, `.active_sig`, and `.show_on_parent_hover = true` on `IG_BOX`/`IG_ROW`/`IG_COL`/`IG_CARD`.
   - **`COARSE_REACTIVE_SLOT` (2+ Call-Hop Graph):** Never wrap whole views, helper-wrapped widget loops, or heavy panels (`> 60` lines, `>= 8` interactive controls, or heavy scroll, router, virtualized list/grid, 2D canvas, or custom shader containers) inside `IG_REACTIVE_SLOT`. Remounting cancels in-flight clicks and closes open menus on live ticks — mount once and drive updates via fine-grained signals (`.label_sig`, `.bg_sig`, `.visible_sig`, `IG_SHOW`, or `IG_FOR_SLICE`).
   - **Anti-Demo-Bypass & Debounced Input Discipline:** Never branch around real wire framing with `if (demo_mode)` or fire un-debounced RPCs straight out of `TEXTFIELD` `on_change` — use `ig_channel_t` replay/chaos and `.debounce_ms`.

---

## 3. Responsive Design 101 (True CSS `rem` & 5 Viewport Regimes)

Express **every** layout size, gap, padding, and column cap in CSS `rem` (`ig_rem(n)`, `ig_pad_rem(n)`, `ig_pad_xy_rem(x, y)`), percentages (`ig_pct(100.0f)`), or flex/grid tracks (`ig_grow(1.0f)`, `IG_GRID` with `"repeat(auto-fit, minmax(15rem, 1fr))"`):

| Regime | Breakpoint (`ig_breakpoint(tok, avail_w)`) | Required Layout Behavior |
| :--- | :--- | :--- |
| **Narrow / Compact Tile** | `IG_BP_XS` (`< 24rem`, e.g. `310×620`) | Stack multi-column grids to 1 column, wrap button rows (`.wrap = true`), wrap primary titles (`.wrap = true`), zero horizontal overflow. |
| **Compact / Popout** | `IG_BP_SM` (`24..34rem`, e.g. `450×540`) | Wrap body in vertical scroll (`.scroll_y = true, .auto_gutter = true`), keep action bars wrapping cleanly. |
| **Half-Screen / Tablet** | `IG_BP_MD` (`34..48rem`, e.g. `760×620`) | Balance vertical whitespace cleanly; switch sidebars or split panes cleanly using `IG_GRID` or `IG_SPLIT_PANE`. |
| **Desktop Window** | `IG_BP_LG` (`48..64rem`, e.g. `1040×700`) | Multi-column grids (`16rem 1fr`, `repeat(auto-fit, minmax(14rem, 1fr))`) with clear visual hierarchy. |
| **Wide / Maximized** | `IG_BP_XL` (`>= 64rem`, e.g. `1280×760+`) | Cap readable prose/cards via `.max_w = ig_rem(32..68)` centered inside full-bleed base surfaces — never stretch forms or paragraphs across 1800px. |

### Mechanical Layout & Text Overflow Rules (Enforced by `igni lint` & `ig_audit_window`)
- **The Design System Is Law (Never a Guideline):** Every surface, card, control, radius, spacing, and typographic role MUST strictly obey `DESIGN-SYSTEM.md` and Igni's built-in components (`IG_CARD`, `IG_BUTTON`, `IG_BADGE`, etc.). Never hand-style a raw `IG_BOX` with boxy 4-sided card borders (`border_tok = IG_TOK_BORDER_SUBTLE` on elevated/card surfaces) or ad-hoc overrides that deviate from Stonebreak Core's stepped tonal elevation (`SURFACE_BASE -> CARD -> ELEVATED -> POPOVER`) + analytical 1px top specular rim (`inner_rim = 0.145f`) + SDF shadow standard.
- **Declarative Breakpoint Visibility & Responsive Nav:** Use `.show_from_bp = IG_FROM_BP(bp)`, `.show_until_bp = IG_UNTIL_BP(bp)`, `.stack_below_bp = IG_BELOW_BP(bp)`, and `IG_NAV_MENU` so headers stay single-row from `310px` narrow tiles to ultrawide displays without duplicating trees.
- **Zero raw-pixel breakpoints:** Never write `avail_w < 540.0f` — use `ig_breakpoint(tok, avail_w)` or `avail_w < ig_rem_px(tok, 42.0f)`.
- **Zero unscaled fixed layout dimensions:** Never pass `ig_px(N > 6)` for layout sizes (only `<= 6px` hairlines/rings, or add `/* ig-lint-ok: <reason> */` for hardware optical constants).
- **Zero raw color literals in views:** Always use semantic tokens (`IG_TOK_SURFACE_BASE`, `IG_TOK_SURFACE_CARD`, `IG_TOK_FG_PRIMARY`, `IG_TOK_FG_SECONDARY`, `IG_TOK_BORDER_SUBTLE`, `IG_TOK_ACCENT`) or `ig_tone_t` so all 4 theme presets switch atomically.
- **Automatic scrollbar gutters:** Set `.scroll_y = true, .auto_gutter = true` on `IG_BOX` or use `IG_SCROLL` (auto-gutter enabled by default) so pill scrollbars never collide with child text or buttons.
- **Core `overflow-wrap: break-word`, `.max_lines` Clamping & Zero Mystery Truncation:**
  - Igni's core layout engine automatically breaks long unbroken tokens (URLs, SHA hashes, file paths, compound identifiers) at character boundaries when `.wrap = true` (`overflow-wrap: break-word`) — zero horizontal blowouts on hostile text (`--stress-text`)!
  - Set `.wrap = true, .max_lines = N` on multi-line card summaries, subtitles, and list previews to clamp cleanly to `N` lines, ellipsize the final line, and **automatically attach a hover/focus tooltip** revealing the full text whenever truncated!
  - For constrained single-line labels/cells, use `.overflow = IG_TEXT_ELLIPSIS` (also auto-attaches a hover/focus tooltip when truncated).
  - **Concise input placeholders & fixed-value pickers:** Keep `.placeholder` text short enough to fit inside the narrowest viewport (`310px` / `200%` zoom) without clipping — `ig_audit_window()` and `--stress-text` deterministically catch horizontally or vertically clipped placeholders across text fields, textareas, comboboxes, inline editors, and chat composers, as well as disabled non-scrollable inputs and truncated numeric, date, or hex color picker values, while preserving horizontal scrolling for enabled user-typed text fields.
- **Universal Portal-Root Containment Law:** Every overlay (`IG_MODAL`, `IG_DRAWER`, `IG_POPOVER`, `IG_SELECT`, `IG_NAV_MENU`, `ig_win_menu`, `ig_win_tooltips`, `ig_win_toasts`, `ig_win_palette`, custom portals, and drag ghosts) MUST mount inside and clamp to the nearest `ig_node_is_portal_root()` ancestor (such as `igni workbench`'s preview stage). `ig_audit_window()` mechanically flags any overlay or anchored child that escapes its enclosing portal root.
- **Mobile Web Shell Contract:** Browser hosts (`site/index.html` + `site/igni_host.js`) MUST size with dynamic `100dvh` (never static `100vh`), track `visualViewport` resizes for mobile OS toolbars and virtual keyboards, and lock `overscroll-behavior: none` — mechanically verified by `igni doctor --wasm <site_dir>`.

---

## 4. WCAG 2.2 AA+ Accessibility & Keyboard Operability

1. **Linearized Contrast (WCAG 1.4.3 / 1.4.11):**
   - Never use `fg_muted` for readable text. Use `IG_TOK_FG_PRIMARY` (`1.00`), `IG_TOK_FG_SECONDARY` (`0.84`), and `IG_TOK_FG_TERTIARY` (`0.70`) — guaranteed `>= 4.5:1` across all 4 built-in presets (`Stonebreak Dark`, `Studio Indigo`, `Stonebreak Light`, `Warm Paper`).
   - Solid primary controls automatically compute dark/light ink via `ig_wcag_on_color()` (exact linear luminance crossover `L ≈ 0.19`).
2. **Mandatory Accessible Names, Icon-Button Tooltips & Hit Targets (WCAG 2.5.8 / 4.1.2):**
   - Every `IG_ICON_BUTTON` MUST specify `.a11y_label = "..."` (enforced by both `igni lint` and `IG_AUDIT_A11Y_LABEL_EMPTY`) and automatically surfaces a delayed hover/focus visual tooltip (override or add shortcut hint via `.tooltip = "Toggle theme (Ctrl+D)"`).
   - Every focusable interactive element MUST meet `>= 24×24 px` (`IG_AUDIT_HIT_TARGET_SMALL`).
3. **Full Keyboard Navigation (WCAG 2.1.1 / 2.1.2 / 2.4.3 / 2.4.7):**
   - Logical `Tab`/`Shift+Tab` order follows visual reading order with crisp `2 px` WCAG focus rings (`IG_TOK_FOCUS_RING`) shown in keyboard mode and hidden on pointer interaction.
   - `Enter`/`Space` activates buttons, checkboxes, switches, accordions; `Left`/`Right`/`Up`/`Down`/`Home`/`End` steps sliders, tabs, radios, trees, and virtual lists.
   - `Esc` follows strict dismissal hierarchy: Hints/Palette -> Context Menu -> Modal -> Drawer -> Popover. Modals trap `Tab` and restore focus on close.
   - Built-in universal chords: `Ctrl+K` Command Palette, `Ctrl+J` Vimium Hints, `Ctrl+Shift+I` Element Inspector, and `Alt+Left`/`Alt+Right` (plus Wayland mouse side buttons) native route history.

---

## 5. Spacing-Locked 4-Phase CIE $L^*$ Typography, Auto LCD/OLED Subpixel & Optical Surfaces

Igni renders across native Vulkan, WebGPU WGSL, and WebGL2 GLSL ES 3.00 in **linear-light `RGBA16F`** with **4× hardware MSAA**:
- **Spacing-Locked 4-Phase Vertical-Hinted Typography (`ig_theme_set_subpixel_policy`):** Always uses vertical-only Y stem hinting (`FT_LOAD_TARGET_LIGHT` / `FT_LOAD_TARGET_LCD`) + 4-phase (`0.25 px`) subpixel X positioning + screen-pixel texel locking inside translated layers (`0.0000 px` horizontal kerning/layout distortion, `0` layout passes on switch) + unified DPI/size-calibrated linear-light CIE $L^*$ coverage curve across Vulkan, WebGPU WGSL, and WebGL2 GLSL ES 3.00. Defaults to `IG_SUBPIXEL_AUTO` via Wayland `wl_output` + `wl_surface` enter/leave: uses 3× horizontal linear-light RGB/BGR subpixel AA (`FT_LCD_FILTER_DEFAULT` + Vulkan `dualSrcBlend`) on opaque standard-DPI (`< 2.0×`, `< 175 PPI`) unrotated stripe LCD monitors, and automatically renders pure `0 LSB` grayscale on OLEDs (`WL_OUTPUT_SUBPIXEL_NONE` / `"OLED"`), `2×+` HiDPI, rotated displays, rotated/arched text (`IG_ARC_TEXT`), translucent layer-shell surfaces, and Browser WASM. Explicit runtime overrides: `IG_SUBPIXEL_GRAYSCALE`, `IG_SUBPIXEL_RGB`, `IG_SUBPIXEL_BGR` (`ig_theme_subpixel_policy()`).
- **Physical-Pixel Text Parity Law:** Every backend (Vulkan and WASM `GlyphAtlas`) MUST measure and rasterize text at the exact same rounded physical pixel size (`phys_px = max(8, round(logical_px * scale))`) with dynamic overhang padding so fractional DPI scales (`1.25×`, `1.5×`) wrap, hit-test, and render identically with zero right-edge clipping.
- **Inline Code-Chip Craft (`IG_PROSE`):** Inline monospace spans inside proportional prose render optically at `88%` of the base body font size (`ig_span_font_px`), reserve clean inner pill padding plus an outer breathing gap (`ig_span_pill_insets`) so adjacent `(`, `)`, and `,` punctuation never collides with pill edges, and are mechanically checked for WCAG AA contrast against their pill background by `ig_audit_window()`.
- **Luminance-Calibrated Coverage:** Continuous CIE $L^*$ dual-envelope coverage curve preserves uniform perceived stroke weight across white, `#100f0f`, muted gray, and saturated syntax/accent hues in both Dark and Light themes.
- **Editorial Typography, Multi-Script Fallback, Color Emoji & Wayland IME (`v0.5.0`):** Use `IG_ALIGN_BASELINE` (`IG_BASELINE`) on mixed-scale `ROW` headers, OpenType `.tabular_nums = true` for jitter-free proportional counters/clocks, `.letter_spacing_em` for tracked small-caps headers, `.weight` (`IG_WEIGHT_REGULAR`/`MEDIUM`/`SEMIBOLD`/`BOLD`), opt-in `ARC_TEXT` (`IG_ARC_TEXT`) for arched headlines (`rise_rem`), HarfBuzz multi-font script fallback & RGBA8 Color Emoji compositing, and native Wayland `zwp_text_input_v3` IME with live caret-rect anchoring (`ig_win_focused_ime_rect()`).
- **Cross-Backend Input & Core Gestures (`ig_gesture.h`):** Use discrete mouse-notch vs. smooth touchpad stepping (`ev->wheel_steps` + `ig_wheel_stepper_t`), core drag/fling/long-press/pinch recognizers (`ig_drag_gesture_t`, `ig_long_press_t`, `ig_pinch_gesture_t`), normalized `IG_KEY_CHAR`, `ev->click_count`, and `IG_EV_POINTER_CANCEL` for identical desktop, touch, and `igni ctl` behavior.
- **Full Post-FX & Stonebreak Core Surfaces:** Stepped tonal elevation (`SURFACE_BASE` -> `CARD` -> `ELEVATED` -> `POPOVER`), analytical curved 1 px inner top specular rims (`.inner_rim`), analytical single-quad `erf` SDF drop shadows (`.elev = IG_ELEV_1..3`), pooled Dual Kawase frosted crystal glass (`.backdrop_blur`, `.glass_crystal`), blue-noise dithered linear/radial gradients, `<= 0.12 px` adaptive Bezier 2D vectors, and custom GPU fragment shaders (`IG_SHADER_CANVAS`).
- **Single-Source Custom Shaders (`igni shader`, Never Hand-Port WGSL/WebGL2):** Author ONE Vulkan GLSL 450 `.frag` file using the portable Igni ABI (`IgShaderUbo`, `v_uv`, `v_local_px`, `v_screen_px`, `out_color`). Always run the `igni shader` loop (or let `igni build` auto-compile `shaders/*.frag`!) — never hand-write or maintain duplicate `.wgsl` or `_webgl2.frag` files.

---

## 6. Visual Affordance & Meaningful Human Writing Gate

Passing layout and contrast math is necessary, never sufficient. Every UI must earn trust from a real human reader:
- **Tooltips add new information after a real hover delay:** Never attach a tooltip that repeats an already-visible label (icon-only buttons are the exception — they SHOULD show their concise action + shortcut). Pointer tooltips must wait behind a desktop hover delay (~450 ms) and dismiss on click/leave; only show truncation tooltips when text is actually ellipsized.
- **Unmistakable interactive affordances:** Every control must look like what it does — sliders need a slim rail, tactile circular thumb, hover/drag state, and clear numeric value (never a flat progress bar); tables need hairline row dividers, generous cell padding, and pointer cursors only on genuinely interactive rows; custom graphics/diagrams must be visually audited for blank shapes, detached labels, or unintended open-path fills.
- **Substantive writing, never acronym soup:** Real prose is welcome when it says something concrete — explain *why* a design choice matters, *what* problem it solves, and *what* trade-offs it makes in plain engineering English. Cut vapid buzzwords, stacked acronyms, repetitive hype recaps, and synthetic demo labels.
- **Authentic real-app showcases:** When showcasing or porting an existing real app, audit and preserve its signature interactions (drag-and-drop, per-node inspector controls, hover highlighting), not just its layout.

---

## 7. Collaborative Workbench-First Co-Development & Verification Loop

Treat **`igni workbench`** as a live shared studio with the user, not a final demo stage. Work in **tight, visible feedback loops**:

- **Show work early, reload continuously:** Launch `./bin/igni workbench <app> --live` (auto-builds `-O0` `.so` on save via `igni build --mod` with `< 2 ms` route-preserving reload) so the user can steer early instead of reacting to finished surprises.
- **A/B test choices side by side:** Present focused batches of options inside Workbench's native **A/B Review** tab (`ig_ab_register()`, live scene-tree diff highlights, red/green word diffs, `Hold to Peek Original`), read picks via `igni ctl ab`, bake winners in, and strip temporary hooks.
- **Close the pin loop fast:** Read open Figma-style review pins (`Ctrl+Shift+C` → `igni ctl comments --open`), apply targeted fixes, hot-reload immediately, and resolve pins with a clear note.

Then lock every approved result with **one command + one image read**:

```bash
# 1. One-command gate: build + lint (--strict-hygiene) + verify (--stress-text)
#    + audit --explore (all routes & opened overlays) + 1 Contact-Sheet PNG
./bin/igni check <app> --stress-text --screenshots-dir /tmp/chk --json
# -> Inspect `/tmp/chk/contact_sheet.png` directly via `read_file`!

# 2. Pre-release sign-off only: optimized build, multi-DPI, browser parity & web-shell health
./bin/igni build <app> --release
./bin/igni verify --bin <bin> --wasm ./site --routes "/,#/docs" --json
./bin/igni doctor --wasm ./site --json
```

---

## 8. Agent Harness Pro Tips & Pitfalls

- **Scope `igni index` to `<subdir>` or start with `find`/`outline`:** Running `igni index examples/my-app --json` costs ~3k tokens (`find` / `outline` cost ~700–2k tokens) and finishes in `< 15 ms`. Never dump a 200-file monorepo root into context when you only need one feature!
- **Never mix `make` and `igni` for apps:** `make` builds the Igni SDK (`libigni`, `bin/igni`) and core unit tests; `igni build` / `igni workbench` / `igni check` build and verify every app. Mixing them produces stale `.o` artifacts and wasted 10-second full rebuilds.
- **Never write throwaway `.mjs` / Node / Playwright / Puppeteer / Python browser-automation scripts:** Keep all interactive, state, and visual verification native-first (`igni check`, `igni workbench --live`, `igni ctl`, and C11 sanitizer tests), and use `igni verify --wasm` for browser parity. If a feature can only be tested by driving a headless browser from JS, treat that as a sign the logic belongs in pure C11 behind a pluggable transport—not an excuse to spawn an ad-hoc browser script.
- **Never write ad-hoc bash/`ctl` screenshot scripts:** `igni check --screenshots-dir /tmp/chk` captures every route AND every opened overlay automatically and stitches ONE labeled `contact_sheet.png`. Read that single image instead of burning 15 separate image reads!
- **Stay on `-O0` dev builds (`< 1 s`) during inner loops:** `igni build` defaults to fast `-O0` incremental builds (`~0.8 s` `--mod`, `~0.22 s` incremental `--wasm` with auto-chunks & import-driven exports). Save `--release` (`-Os -flto` / `wasm-opt`) and multi-browser `--wasm` parity for final sign-off!
- **Mechanical `PreToolUse` Harness Hook Recipe (Claude Code / Antigravity / Codex):** Enforce the loop automatically so agents never slip back into raw `grep`/`make`/browser-script loops:
```bash
#!/usr/bin/env bash
# PreToolUse hook (reads tool JSON on stdin; exit 2 blocks with stderr guidance)
cmd=$(jq -r '.tool_input.command // empty')
case "$cmd" in
  *"grep -r"*|*"rg "*|*"sed -n"*)
    echo "Use \`igni index <subdir> --json\`, \`outline\`, or \`find\` (<15ms) first." >&2; exit 2 ;;
  *"make "*app*|*"make wasm-site"*|*"ctl run"*"screenshot"*)
    echo "Use \`igni build <app> [--mod|--wasm]\` and \`igni check <app> --stress-text --screenshots-dir /tmp/chk\`." >&2; exit 2 ;;
  *playwright*|*puppeteer*|*"node "*".mjs"*)
    echo "Stay native-first: use \`igni check\`, \`igni workbench --live\`, \`igni ctl\`, C11 tests, or \`igni verify --wasm\` — never throwaway browser scripts." >&2; exit 2 ;;
esac
```

Consult `./bin/igni doc list`, `./bin/igni doc show <topic>`, `./bin/igni doc show blueprint/<ide-inspector|media-shader|utility-popout|data-saas|ai-workstation>`, and `./bin/igni schema --compact` from the terminal whenever you need authoritative API signatures, props, or runnable `<igni/short.h>` blueprints.
