---
name: ignite-ui-craft
description: >-
  REQUIRED before designing, editing, or reviewing any C11 + Clay + Vulkan SDF
  UI using libigniteui (src/ui/*, src/shell/plugins/*, bin/ogre-multicast,
  bin/ogre-shell, bin/ogre-swampbox, or any standalone ignite-ui app/plugin).
  Enforces Responsive Design 101, WCAG 2.2 AA+ accessibility (contrast, full
  keyboard navigation, logical Tab ordering, focus rings, font scaling), Clay
  layout invariants, zero-churn GPU habits, and multi-viewport visual verification.
---

# Ignite UI Craft Skill (Self-Contained `libigniteui` Standard)

> **Lives inside `libigniteui` (`src/ui/skills/ignite-ui-craft/SKILL.md`)** so every app, plugin, and future standalone repository built on `libigniteui` inherits the same non-negotiable engineering bar.

Every `ignite-ui` application or `ogre-shell` plugin MUST feel like a flagship native desktop app across **every window size, every tiling split, every system font size (`10–24 px`), every theme (dark & light), every keyboard-only workflow, and every album/wallpaper backdrop**.

This skill is a **mandatory pre-flight design & review gate**, not an after-the-fact checklist.

---

## 1. Responsive Design 101 (Non-Negotiable Layout Laws)

Before writing a single `CLAY(...)` block, design the layout across **all five viewport regimes**:

| Regime | Example Viewport | Required Behavior |
| :--- | :--- | :--- |
| **Narrow / Compact Tile** | `300–340 px` wide | Collapse secondary button labels to icon-only (`icon_only_tabs`), wrap primary titles cleanly, keep zero horizontal overflow and zero clipped pills. |
| **Snug Popout / Floating** | `364–500 px` (font-scaled) | Compute preferred width from `th->font_scale` (**never hardcode `364 px`**). Auto-measure snug height (`CLAY_SIZING_FIT(0)`) up to monitor height minus margins, then smoothly transition into a scrollable body if exceeded. |
| **Half-Screen / Tall Tile** | `640×900` | Vertically balance content with top/bottom flex spacers (`CLAY_SIZING_GROW(0)`) beneath a sticky header — **never crowd everything at the top leaving half the window dead empty**. Scale showcase stages proportionally (`stage_h = clamp(h * 0.40, 212, 320)`). |
| **Wide / Maximized Tile** | `1280×900`, `1920×1080` | **Always cap readable content columns with a `max_w`** (e.g. `560 px * scale` for single-column players/cards, `1200 px * scale` for multi-column dashboards) centered inside a full-bleed backdrop/visualizer canvas. **Never stretch sliders, pill rows, or prose across 1600 px.** |
| **Short Constrained Window** | `450×540` with open drawer | Wrap the body below a sticky header in a `.clip = { .vertical = true, .childOffset = Clay_GetScrollOffset() }` scroll container with a **dedicated right scrollbar gutter (`padding.right >= 12 px`)**, `.auto_scrollbars = true`, mouse-wheel scroll routing, and auto-scroll-into-view when expanding drawers. |

### Wayland Floating vs. Tiled Sizing Contract
- In `xdg_toplevel.configure(w, h, states)`, inspect `states` for `MAXIMIZED`, `FULLSCREEN`, `RESIZING`, and `TILED_{LEFT,RIGHT,TOP,BOTTOM}`:
  - **Constrained (`wm_sized == true`):** Honor compositor `(w, h)` strictly; pass `in.height = logical_h` so vertical centering + overflow scrolling activate.
  - **Floating (`!wm_sized`) or Layer-Shell Popup:** Pass `in.height = 0` to measure exact snug height (`measured_h`), clamp to `max_snug_h`, and resize via `zwlr_layer_surface_v1_set_size` or `xdg_surface_set_window_geometry` + `wp_viewport_set_destination` whenever drawers expand/collapse or font size changes.
- Always declare `xdg_toplevel_set_min_size` to the minimum usable width/height (`>= 280×240`).
- **Live theme & font hot-reload:** Re-run your host theme loader via `iui_theme_load_with()` whenever the host notifies or updates font size (`10..28 px`) or dark/light palette so colors, font sizes, and responsive dimensions update live without restarting.

---

## 2. True CSS `rem` Relative Units & Dynamic Font Scaling (WCAG 1.4.4 `10–28 px` / `200%`)

- Always initialize & scale theme/typography through `iui_theme_init_defaults()` / `iui_theme_load_with()` + `iui_theme_recompute_scale()` (`10..28 px`) — computing `tok->rem = base_font_px` (uncapped — full `200%` WCAG 1.4.4 scaling) plus `fs_caption`, `fs_small`, `fs_body`, `fs_heading`, `fs_title`.
- **ZERO hardcoded pixel layout dimensions or breakpoints (mechanically enforced by `ignite-ui-lint`):**
  - Express widths, heights, padding, gaps, card sizes, and modal caps via `iui_rem(&tok, n)`, `iui_em(font_px, n)`, `iui_clamp_rem(&tok, min, n, max)`, `iui_pct(avail, frac)`, or `tok->space_*` / `tok->btn_*` / `tok->row_*` / `tok->pill_h` / `tok->input_h` / `tok->rad_*`.
  - Express responsive layout switches strictly via `iui_breakpoint(&tok, avail_w)` (`IUI_BP_XS < 24rem`, `SM < 34rem`, `MD < 48rem`, `LG < 64rem`, `XL >= 64rem`) and responsive card grids/shelves via `iui_grid_layout(&tok, avail_w, min_card_rem, gap, min_cols, max_cols, &cols, &card_w)`.
  - Never compare container width directly against raw pixel numbers (e.g. `avail_w < 540.0f` is a lint error) or hardcode `CLAY_SIZING_FIXED(364)` / raw color literals.
  - Only genuinely optical/hardware-stage constants (e.g. `1 px` hairline dividers, `2 px` focus rings, custom CD Wheel/Visualizer canvases) may use raw pixels — and MUST carry an explicit `/* iui-lint-ok: <reason> */` justification.
- **Typed Design-System Primitives First (Never Hand-Roll):**
  - Wrap frames with **`iui_frame_begin(ctx, dt)` / `iui_frame_end(ctx)`**, attach an instance-owned `iui_ui_state_t` (`ctx->ui`), and use the shared **`iui_tone_t`** enum (`DEFAULT`/`ACCENT`/`SUCCESS`/`WARNING`/`DANGER`/`MUTED`) instead of hand-computing colors.
  - Use scoped container & overlay macros — **`IUI_CARD`**, **`IUI_SCROLL_AREA`**, **`IUI_ACCORDION`**, **`IUI_MODAL`**, **`IUI_DRAWER`** — so Clay's inline `Clay_GetScrollOffset()`, scrollbar gutter, and `.floating`-vs-`.clip` invariants are enforced structurally.
  - Use **`iui_w_slider_h/v`**, **`iui_w_tabs`**, **`iui_w_segmented`**, **`iui_w_select`**, **`iui_w_progress`**, **`iui_w_empty_state`**, **`iui_w_kv_row`**, **`iui_w_table_*`**, and **`iui_w_sparkline`** instead of bespoke Clay/custom_fn code.
  - Use **`iui_w_artwork()`** for all UI artwork/thumbnails (guarantees `{1,1,1,1}` full-opacity rendering unless `dimmed == true`, themed rim border, and fallback glyph via native `iui_draw_pool_t`).
  - Use **`iui_w_chip_flow()`** for any variable-count horizontal strip of chips, filter pills, suggestions, or action buttons (auto-measures widths, wraps cleanly across rows, ellipsizes oversized chips, attaches tooltips ONLY when truncated or explicitly provided).
  - Use **`iui_w_textfield()`** for text inputs (horizontal `.clip` + caret-tracking scroll, crisp `2 px` analytical SDF caret bar — **never** inject literal ASCII `|` into text strings, click-to-place UTF-8 caret, outside-click auto-blur).
- Test explicitly at **`--font-size 12`**, **`--font-size 16`**, and **`--font-size 20`** (`~167%–200%` text scaling) across dark AND light themes with zero clipping, overlap, or loss of content.

---

## 3. WCAG 2.2 AA+ Accessibility (Contrast, Keyboard Nav & Tab Ordering)

### 3.1 Color & Contrast (WCAG 1.4.3 & 1.4.11)
- **Never use ANSI `color8` (`th->fg_muted`) for readable copy, metadata, timestamps, or icons over glass, album art, or visualizers.** Derive readable hierarchy from `th->fg_bright`:
  - Primary: `th->fg_bright` (`1.00`)
  - Secondary: `iui_rgba_a(th->fg_bright, 0.84f)`
  - Tertiary: `iui_rgba_a(th->fg_bright, 0.70f)`
- **Always use `libigniteui`'s linearized IEC 61966-2-1 WCAG primitives (`core/iui_theme.h`):**
  - `iui_wcag_on_color(bg)` — picks optimal high-contrast dark ink vs. light ink on ANY solid button/pill using exact linear luminance crossover (`L ≈ 0.19`, never naive `0.5` sRGB).
  - `iui_wcag_adapt_fg(accent, ref_bg, th, 5.0f)` — adapts extracted album colors or theme accents so text/icons ALWAYS achieve **`>= 4.5:1` (target `>= 5.0:1`)** on both dark and light themes.
- **Protect pills & badges over dynamic visualizers / artwork:**
  - Give status badges, drawer tabs, and drawers a high-opacity frosted backing plate (`bg_dark` / `bg_card` at `0.74–0.84` alpha) so bright visualizer peaks passing behind them never destroy legibility.
  - Pair blurred album-art backdrops with a top-to-bottom legibility scrim (`0.54×..1.0×` of `0.58` black dark / `0.62` white light) so pure-white covers never wash out text.

### 3.2 Full Keyboard Navigation, Logical Tab Order & Focus Rings (WCAG 2.1.1, 2.1.2, 2.4.3, 2.4.7, 2.4.11)
Every interactive control MUST be 100% operable by keyboard alone — **never mouse-only**:
- **Logical `Tab` / `Shift+Tab` Order (WCAG 2.4.3):** Every interactive button, tab, slider, text input, toggle, and list row registers with `libigniteui`'s Focus Manager (`iui_focus_t` in `core/iui_nav.h`) in strict visual reading order (top-to-bottom, left-to-right), wrapping cleanly with zero dead stops.
- **Visible High-Contrast Focus Ring (WCAG 2.4.7 & 2.4.11):** When keyboard navigation is active (`focus.keyboard_mode`), the focused control MUST render a crisp **`2 px` WCAG-verified accent focus ring** (`>= 3:1` contrast against adjacent pixels, never hidden behind overflow clip or tooltips). Clicking with the pointer hides the keyboard focus ring cleanly until the next `Tab`/arrow press.
- **Standard Widget Activation (WCAG 2.1.1):**
  - Buttons / Tabs / Toggles / List rows: `Enter` or `Space` activates.
  - Horizontal sliders (Scrub, Volume, Preamp): `Left`/`Right` steps cleanly (`Home`/`End` jumps to min/max).
  - Vertical sliders (EQ bands): `Up`/`Down` steps cleanly.
  - Lists / Menus / Shelves / Grids: `Up`/`Down` (and `Left`/`Right` in grids) moves focus and auto-scrolls the focused row into view inside scrollable containers!
- **No Keyboard Traps & Modal Focus Containment (WCAG 2.1.2):**
  - `Esc` follows a strict dismissal hierarchy: active overlay (Hint Mode / Command Palette) → modal dialog → inline drawer → clear search / close popup.
  - Modals and Command Palette trap `Tab` inside the modal and restore focus to the triggering element on close.
- **Text-Input Guard:** Single-key mnemonic shortcuts (`Space`, `S`, `R`, `M`, `E`, `Q`, `f`, `:`) MUST be suppressed whenever a `TextField` has focus (only `Esc`, `Enter`, `Tab`, `Ctrl+K`, `Ctrl+J`, and editing chords remain active).

### 3.3 Zero Mystery Truncation & Hit Targets (WCAG 2.5.8 & 2.3.3)
- **Primary / important content** (track titles, artist/album, error banners, descriptions, dialog copy): **DO NOT TRUNCATE.** Wrap cleanly with `CLAY_TEXT_WRAP_WORDS` so 100% of the text is immediately readable at any width or font size.
- **Single-line chrome** (pills, badges, timestamps, compact icon labels): **ALWAYS use `IUI_TEXT_LINE(font_id, font_sz, rgba_col)`**.
- **Secondary fixed-height list rows** (queue rows, device/sink rows, dense tables): Use `iui_ellipsize_px()` + `IUI_TEXT_LINE(...)` **AND ALWAYS attach a floating hover/focus tooltip** revealing the full un-truncated text.
- **Icon-only buttons:** ALWAYS attach a concise tooltip naming the action + keyboard shortcut (e.g. `"Visualizer: Spectrum (C)"`).
- **Tooltip viewport clamping:** Measure width (`iui_measure_text_px`), cap `tip_max_w <= min(win_w - 24, col_w - 16, 260 * fs)`, and clamp `(tx, ty)` strictly inside `[10, win_w - tip_w - 10]` × `[8, win_h - tip_h - 8]`.
- **Target size (WCAG 2.5.8):** Interactive hit targets MUST be `>= 24×24 px` minimum (prefer `26–36 px` scaled for icon buttons and `38–48 px` for primary actions).
- **Reduced motion (WCAG 2.3.3):** Respect `calm_motion` (disable spinning/spring/visualizer jitter when enabled).

---

## 4. Clay & Vulkan SDF Toolkit Invariants (Hard Footguns)

1. **Inline `Clay_GetScrollOffset()` ONLY:** Always evaluate `Clay_GetScrollOffset()` inline inside `CLAY(id, { .clip = { .vertical = true, .childOffset = Clay_GetScrollOffset() } })` — never into a local variable beforehand.
2. **Never combine `.floating` and `.clip` on the same element:** Wrap an inner `.clip` scroll child inside an outer fixed-height `.floating` frame. Keep floating tooltips as siblings of scroll containers directly under the root, NEVER inside a `.clip` parent.
3. **Never use `CLAY_BORDER_ALL(w)` on flex containers with children:** Always use `CLAY_BORDER_OUTSIDE(w)`.
4. **Always pass `enableDragScrolling = false`** to `Clay_UpdateScrollContainers(...)` whenever cards/sliders are draggable.
5. **Single-line text MUST use `IUI_TEXT_LINE(...)`:** Clay defaults `.wrapMode` to `0` (`CLAY_TEXT_WRAP_WORDS`).
6. **Consume one-shot edge clicks immediately after layout:** Always clear `in.ptr_pressed = false; in.ptr_released = false;` on the very next line after `build_layout()`, BEFORE any early `return` on snug popup/window resize — otherwise Frame 2 double-fires clicks and causes infinite drawer/button ping-pong loops.
7. **Rotating / minified artwork MUST use mipmaps + `textureGrad` + RGSS:** Use `libigniteui`'s 5-level per-tile mipmapped `art_img` (`kind == 3`).
8. **Zero per-frame heap/Vulkan churn & `0 MiB` NVIDIA dGPU VRAM:** Use fixed-capacity pools (`iui_str_arena_t`, static command arrays), keep `src/ui/` 100% compositor-independent, and keep UI binaries pinned to the iGPU.
9. **Translucent compositor surfaces & compositor-shader boundary:**
   - **Never edit compositor internal glass shaders** (`shaders/frosted_linear.frag`, `shaders/ignite_linear.frag`, `src/render/ignite.c`) to style or port a `libigniteui` app. Native `ogre-panel-*` popouts already share Ignite's standard popout glass pass; surface shading, blurs, scrims, and borders belong strictly in the app or `libigniteui` primitives (`shaders/ui_sdf.frag`).
   - **Verify over a high-contrast composited backdrop:** Always check translucent surfaces and blur shaders with a real composited screenshot over busy/high-contrast content behind the glass (never only a soft dark wallpaper or offscreen render).
   - **When asked to match an existing QML/visual reference:** Read the reference's exact bottom-to-top layer stack (base fill, blur/bloom, scrim stops, border, corner radius) and prove which runtime branch it actually executes live before editing, then verify with sampled RGB comparisons against the reference instead of guessing alphas.

---

## 5. Mandatory Agent-Native Verification Loop (`ignite-ui-lint` → `ignite-ui-verify` → Interactive Journeys → Visual Inspection)

Every `libigniteui` binary MUST wire `iui_cli_parse()`, `iui_cli_apply_theme()`, `--audit-layout`, `--audit-json`, and `--dump-tree` (`core/iui_audit.h`). Never ask the user to inspect a UI change until you have passed ALL four automated & visual gates (zero Python — all tools are compiled pure C11):

1. **Static Design-System Lint (0 violations, pure C11):**
   ```bash
   ./bin/ignite-ui-lint <touched_ui_sources.c>
   ```
   Hard-fails on raw pixel breakpoints, unscaled fixed sizes, raw color literals, `CLAY_BORDER_ALL`, non-inline `Clay_GetScrollOffset()`, literal `|` pipe caret hacks, self-overlapping `snprintf`, and dim ANSI `fg_muted` text.
2. **Parallel Runtime Layout, Contrast & A11y Audit Matrix (100% PASS across viewports × fonts × dark/light, pure C11):**
   ```bash
   ./bin/ignite-ui-verify --bin ./bin/<app> \
     --view "<name>:<flags>" ... \
     --viewports 310x620,450x540,760x620,1040x700,1280x760 \
     --fonts 12,16,20 --themes dark,light --out-dir /tmp/verify
   ```
   Hard-fails on any `OVERFLOW_X`, `TEXT_OVERFLOW`, `TEXT_COLLISION`, `CONTRAST_LOW` (`< 4.5:1` / `< 3:1`), `HIT_TARGET_SMALL` (`< 24×24 px`), `A11Y_LABEL_EMPTY`, `ARTWORK_DIMMED` (`tint.a < 0.90`), or `SCISSOR_UNBALANCED`.
3. **Live Interactive Pointer/Keyboard Journeys & Anti-Flicker Watchdogs (`./bin/ogre-test ui`):**
   - Never rely on static parked-cursor frames alone. Every interactive widget/app MUST pass live Wayland virtual-pointer/keyboard journeys (smooth interpolated motion across hover zones/gaps, hover delays, left/middle/right clicks, wheel/Shift+wheel, `Tab`/`Esc`, multi-surface popouts) proving **zero surface create/destroy thrashing**, **zero steady-cursor consecutive-frame flicker**, **zero dropped clicks**, and **zero `[ERR]`/`[WRN]` logs**.
   - Every independent Wayland surface MUST own its own `Clay_Context *` — never share one `Clay_Context` across concurrent surfaces (wipes hit-test boxes between frames and causes alternating-frame flicker).
4. **Direct Visual PNG / Filmstrip Inspection & Full CI:** Visually inspect rendered PNGs/filmstrips via `read_file` and run `make check` (`./bin/ogre-test`, `<10s` parallel blast).
