---
name: igni-craft
description: >-
  REQUIRED before designing, editing, or reviewing any Igni pure-C11 interface.
  Enforces igni workbench-first live hot-reload co-development, Data-Oriented Retained
  Scene Graph + fine-grained signals (IG_MOUNT, IG_BOX, IG_GRID, ig_scope_alloc,
  _Generic typed signals, IG_REACTIVE_SLOT, ig_app_run), Responsive Design 101 in
  CSS rem, Universal Portal-Root Containment, WCAG 2.2 AA+ contrast & keyboard nav,
  OLED 4-phase CIE L* physical-pixel text parity & inline code chips (IG_PROSE),
  and the zero-browser pure-C11 CLI loop (workbench -> lint -> verify --dpi -> audit -> PNG).
---

# Igni Craft Skill

Every Igni application MUST feel like a flagship native desktop app across **every window size (`310px` narrow tiles to `1920px+` ultrawide), every system font size (`10–28 px` / `200%` WCAG zoom), every theme preset (Dark & Light with `0.0000%` roundtrip drift), and every keyboard-only workflow** — while compiling cleanly from a single pure `.c` file to native Linux Wayland+Vulkan and freestanding WebAssembly (`WebGPU` + `WebGL2`).

This skill is a **mandatory pre-flight design & review gate**, not an after-the-fact checklist.

---

## 1. Pure-C11 DOD Retained & Fine-Grained Signal Craft

Igni is **mount-once, never an immediate-mode render loop**. Components construct retained Struct-of-Arrays (SoA) nodes addressed by 32-bit generational handles (`ig_node_t`, `ig_scope_t`, `ig_sig_t`, `ig_effect_t`, `ig_win_t`, `ig_doc_t`):

1. **Unified Entry Point (`ig_app_run`) & Optional Struct-Free Short Names (`<igni/short.h>`):** Write ONE `main()` with `#include <igni/igni.h>` (collision-free `IG_*`/`ig_*` canonical ABI) and `ig_app_run(&desc, argc, argv)` — zero `#ifdef __wasm__` boilerplate, zero backend headers in app code. View `.c` files may optionally include `<igni/short.h>` (or `#define IG_SHORT_NAMES` before `<igni/igni.h>`) for crisp struct-free declarative syntax (`STATE(ctx, T)`, `MOUNT_WIN(ctx, win)`, `BOX(.layout = ..., .style = ...)`, `ROW(.gap = rem(0.5f))`, `COL()`, `TEXT("Hi")`, `DIVIDER()`, `BUTTON(.label = "Go", .on_click = on_go)`, `SLIDER(...)`, `APP_MAIN(...)`, `rem()`, `pad_rem()`).
2. **Scope-Owned State (`ig_scope_alloc` / `ig_scope_calloc`):** Allocate per-window or per-view state inside `on_mount()` with `ig_scope_alloc(ctx, sizeof(app_state_t))` (never stack variables inside `main()`, which go out of scope when WASM returns to the browser event loop). When a scope disposes, all child nodes, signals, memos, effects, timers, scope-owned event listeners, and `ig_scope_alloc` blocks are reclaimed automatically in $O(k)$ with zero leaks under ASan+LSan.
3. **Compile-Time Type-Safe Signals (`ig_tsig_*` + `ig_get` / `ig_set`):**
   - Prefer `ig_tsig_bool`, `ig_tsig_i32`, `ig_tsig_f32`, `ig_tsig_str`, `ig_tsig_rgba` and `ig_tmemo_*` with C11 `_Generic` `ig_get(ctx, s)` / `ig_set(ctx, s, val)`.
   - Pass `.sig` to widget specs (`.value = s->gain.sig`, `.label_sig = s->txt.sig`, `.tone_sig = s->tone.sig`, `.bg_sig`, `.fg_sig`, `.opacity_sig`, `.visible_sig`, `.disabled_sig`).
   - Coalesce multi-signal writes inside `IG_BATCH(ctx) { ... }` so downstream memos flush once with zero diamond glitches.
4. **Zero-Layout Paint-Only Updates:** Updating colors, opacity, transforms, progress fills, hover/press states, scroll offsets, or toggling themes sets ONLY `IG_DIRTY_PAINT` (`layout_passes_delta == 0`). Never tear down and remount subtrees just to change a label, badge tone, or color.
5. **Declarative Control Flow:**
   - `IG_SHOW(cond_sig, mount_then, mount_else, ud)` for boolean branches.
   - `IG_SWITCH(key_sig) { IG_MATCH(val, fn, ud); ... }` for routed views/tabs.
   - `IG_REACTIVE_SLOT(dep_sig, mount_fn, ud)` when a compact subtree genuinely depends on a signal recomposition.
   - `IG_FOR(list_sig, count_fn, key_fn, mount_row, ud)` for 64-bit keyed reconciliation and `IG_VLIST(...)` for `O(visible)` 100k-row lists.
6. **Lazy Per-Window Services:** Obtain built-in overlays on demand via `ig_win_toasts(ctx, win)`, `ig_win_tooltips(ctx, win)`, `ig_win_palette(ctx, win)`, `ig_win_menu(ctx, win)`, `ig_win_hints(ctx, win)`, and `ig_win_inspector(ctx, win)` — zero manual lifecycle teardown.

---

## 2. Responsive Design 101 (True CSS `rem` & 5 Viewport Regimes)

Express **every** layout size, gap, padding, and column cap in CSS `rem` (`ig_rem(n)`, `ig_pad_rem(n)`, `ig_pad_xy_rem(x, y)`), percentages (`ig_pct(100.0f)`), or flex/grid tracks (`ig_grow(1.0f)`, `IG_GRID` with `"repeat(auto-fit, minmax(15rem, 1fr))"`):

| Regime | Breakpoint (`ig_breakpoint(tok, avail_w)`) | Required Layout Behavior |
| :--- | :--- | :--- |
| **Narrow / Compact Tile** | `IG_BP_XS` (`< 24rem`, e.g. `310×620`) | Stack multi-column grids to 1 column, wrap button rows (`.wrap = true`), wrap primary titles (`.wrap = true`), zero horizontal overflow. |
| **Compact / Popout** | `IG_BP_SM` (`24..34rem`, e.g. `450×540`) | Wrap body in vertical scroll (`.scroll_y = true, .auto_gutter = true`), keep action bars wrapping cleanly. |
| **Half-Screen / Tablet** | `IG_BP_MD` (`34..48rem`, e.g. `760×620`) | Balance vertical whitespace cleanly; switch sidebars or split panes cleanly using `IG_GRID` or `IG_SPLIT_PANE`. |
| **Desktop Window** | `IG_BP_LG` (`48..64rem`, e.g. `1040×700`) | Multi-column grids (`16rem 1fr`, `repeat(auto-fit, minmax(14rem, 1fr))`) with clear visual hierarchy. |
| **Wide / Maximized** | `IG_BP_XL` (`>= 64rem`, e.g. `1280×760+`) | Cap readable prose/cards via `.max_w = ig_rem(32..68)` centered inside full-bleed base surfaces — never stretch forms or paragraphs across 1800px. |

### Mechanical Layout Rules (Enforced by `igni lint` & `ig_audit_window`)
- **The Design System Is Law (Never a Guideline):** Every surface, card, control, radius, spacing, and typographic role MUST strictly obey `DESIGN-SYSTEM.md` and Igni's built-in components (`IG_CARD`, `IG_BUTTON`, `IG_BADGE`, etc.). Never hand-style a raw `IG_BOX` with boxy 4-sided card borders (`border_tok = IG_TOK_BORDER_SUBTLE` on elevated/card surfaces) or ad-hoc overrides that deviate from Stonebreak Core's stepped tonal elevation (`SURFACE_BASE -> CARD -> ELEVATED -> POPOVER`) + analytical 1px top specular rim (`inner_rim = 0.145f`) + SDF shadow standard.
- **Declarative Breakpoint Visibility & Responsive Nav:** Use `.show_from_bp = IG_FROM_BP(bp)`, `.show_until_bp = IG_UNTIL_BP(bp)`, `.stack_below_bp = IG_BELOW_BP(bp)`, and `IG_NAV_MENU` so headers stay single-row from `310px` narrow tiles to ultrawide displays without duplicating trees.
- **Zero raw-pixel breakpoints:** Never write `avail_w < 540.0f` — use `ig_breakpoint(tok, avail_w)` or `avail_w < ig_rem_px(tok, 42.0f)`.
- **Zero unscaled fixed layout dimensions:** Never pass `ig_px(N > 6)` for layout sizes (only `<= 6px` hairlines/rings, or add `/* ig-lint-ok: <reason> */` for hardware optical constants).
- **Zero raw color literals in views:** Always use semantic tokens (`IG_TOK_SURFACE_BASE`, `IG_TOK_SURFACE_CARD`, `IG_TOK_FG_PRIMARY`, `IG_TOK_FG_SECONDARY`, `IG_TOK_BORDER_SUBTLE`, `IG_TOK_ACCENT`) or `ig_tone_t` so all 4 theme presets switch atomically.
- **Automatic scrollbar gutters:** Set `.scroll_y = true, .auto_gutter = true` on `IG_BOX` or use `IG_SCROLL` (auto-gutter enabled by default) so pill scrollbars never collide with child text or buttons.
- **Zero mystery truncation:**
  - Wrap primary titles, descriptions, and card copy with `.wrap = true`.
  - For constrained single-line labels/cells, use `.overflow = IG_TEXT_ELLIPSIS` (automatically wires hover/focus tooltip showing the full un-truncated string when truncated!).
- **Universal Portal-Root Containment Law:** Every overlay (`IG_MODAL`, `IG_DRAWER`, `IG_POPOVER`, `IG_SELECT`, `IG_NAV_MENU`, `ig_win_menu`, `ig_win_tooltips`, `ig_win_toasts`, `ig_win_palette`, custom portals, and drag ghosts) MUST mount inside and clamp to the nearest `ig_node_is_portal_root()` ancestor (such as `igni workbench`'s preview stage). `ig_audit_window()` mechanically flags any overlay or anchored child that escapes its enclosing portal root.
- **Mobile Web Shell Contract:** Browser hosts (`site/index.html` + `site/igni_host.js`) MUST size with dynamic `100dvh` (never static `100vh`), track `visualViewport` resizes for mobile OS toolbars and virtual keyboards, and lock `overscroll-behavior: none` — mechanically enforced by `igni doctor --check-drift`.

---

## 3. WCAG 2.2 AA+ Accessibility & Keyboard Operability

1. **Linearized Contrast (WCAG 1.4.3 / 1.4.11):**
   - Never use `fg_muted` for readable text. Use `IG_TOK_FG_PRIMARY` (`1.00`), `IG_TOK_FG_SECONDARY` (`0.84`), and `IG_TOK_FG_TERTIARY` (`0.70`) — guaranteed `>= 4.5:1` across all 4 built-in presets (`Stonebreak Dark`, `Studio Indigo`, `Stonebreak Light`, `Warm Paper`).
   - Solid primary controls automatically compute dark/light ink via `ig_wcag_on_color()` (exact linear luminance crossover `L ≈ 0.19`).
2. **Mandatory Accessible Names & Hit Targets (WCAG 2.5.8 / 4.1.2):**
   - Every `IG_ICON_BUTTON` MUST specify `.a11y_label = "..."` (enforced by both `igni lint` and `IG_AUDIT_A11Y_LABEL_EMPTY`).
   - Every focusable interactive element MUST meet `>= 24×24 px` (`IG_AUDIT_HIT_TARGET_SMALL`).
3. **Full Keyboard Navigation (WCAG 2.1.1 / 2.1.2 / 2.4.3 / 2.4.7):**
   - Logical `Tab`/`Shift+Tab` order follows visual reading order with crisp `2 px` WCAG focus rings (`IG_TOK_FOCUS_RING`) shown in keyboard mode and hidden on pointer interaction.
   - `Enter`/`Space` activates buttons, checkboxes, switches, accordions; `Left`/`Right`/`Up`/`Down`/`Home`/`End` steps sliders, tabs, radios, trees, and virtual lists.
   - `Esc` follows strict dismissal hierarchy: Hints/Palette -> Context Menu -> Modal -> Drawer -> Popover. Modals trap `Tab` and restore focus on close.
   - Built-in universal chords: `Ctrl+K` Command Palette, `Ctrl+J` Vimium Hints, `Ctrl+Shift+I` Element Inspector, and `Alt+Left`/`Alt+Right` (plus Wayland mouse side buttons) native route history.

---

## 4. OLED-Ideal 4-Phase CIE $L^*$ Typography & Optical Surfaces

Igni renders across native Vulkan, WebGPU WGSL, and WebGL2 GLSL ES 3.00 in **linear-light `RGBA16F`** with **4× hardware MSAA**:
- **OLED-Safe Grayscale Text:** `FT_LOAD_TARGET_LIGHT` vertical-only auto-hinting + FreeType stem darkening + **4-phase fractional horizontal positioning (`0.00, 0.25, 0.50, 0.75 px`)** — zero RGB subpixel fringing on QD-OLED / WOLED panels (`<= 2 LSB`).
- **Physical-Pixel Text Parity Law:** Every backend (Vulkan and WASM `GlyphAtlas`) MUST measure and rasterize text at the exact same rounded physical pixel size (`phys_px = max(8, round(logical_px * scale))`) with dynamic overhang padding so fractional DPI scales (`1.25×`, `1.5×`) wrap, hit-test, and render identically with zero right-edge clipping.
- **Inline Code-Chip Craft (`IG_PROSE`):** Inline monospace spans inside proportional prose render optically at `88%` of the base body font size (`ig_span_font_px`), reserve clean inner pill padding plus an outer breathing gap (`ig_span_pill_insets`) so adjacent `(`, `)`, and `,` punctuation never collides with pill edges, and are mechanically checked for WCAG AA contrast against their pill background by `ig_audit_window()`.
- **Luminance-Calibrated Coverage:** Continuous CIE $L^*$ dual-envelope coverage curve preserves uniform perceived stroke weight across white, `#100f0f`, muted gray, and saturated syntax/accent hues in both Dark and Light themes.
- **Full Post-FX & Stonebreak Core Surfaces:** Stepped tonal elevation (`SURFACE_BASE` -> `CARD` -> `ELEVATED` -> `POPOVER`), analytical curved 1 px inner top specular rims (`.inner_rim`), analytical single-quad `erf` SDF drop shadows (`.elev = IG_ELEV_1..3`), pooled Dual Kawase frosted crystal glass (`.backdrop_blur`, `.glass_crystal`), blue-noise dithered linear/radial gradients, `<= 0.12 px` adaptive Bezier 2D vectors, and custom GPU fragment shaders (`IG_SHADER_CANVAS`).
- **Single-Source Custom Shaders (`igni shader`, Never Hand-Port WGSL/WebGL2):** Author ONE Vulkan GLSL 450 `.frag` file using the portable Igni ABI (`IgShaderUbo`, `v_uv`, `v_local_px`, `v_screen_px`, `out_color`). Always run the `igni shader` loop — `igni shader init <file.frag>` -> `igni shader check --json <file.frag>` -> `igni shader compile <file.frag> --out <out.h> --prefix <NAME>` — which transpiles, minifies, DEFLATE-packs, and emits one target-guarded C11 header (`ig_shader_desc_<NAME>()`). Never hand-write or maintain duplicate `.wgsl` or `_webgl2.frag` files.

---

## 5. Visual Affordance & Meaningful Human Writing Gate

Passing layout and contrast math is necessary, never sufficient. Every UI must earn trust from a real human reader:
- **Tooltips add new information after a real hover delay:** Never attach a tooltip that repeats an already-visible label. Pointer tooltips must wait behind a desktop hover delay (~450 ms) and dismiss on click/leave; only show truncation tooltips when text is actually ellipsized. Verify pointer hover sweeps visually.
- **Unmistakable interactive affordances:** Every control must look like what it does — sliders need a slim rail, tactile circular thumb, hover/drag state, and clear numeric value (never a flat progress bar); tables need hairline row dividers, generous cell padding, and pointer cursors only on genuinely interactive rows; custom graphics/diagrams must be visually audited for blank shapes, detached labels, or unintended open-path fills.
- **Substantive writing, never acronym soup:** Real prose is welcome when it says something concrete — explain *why* a design choice matters, *what* problem it solves, and *what* trade-offs it makes in plain engineering English. Cut vapid buzzwords, stacked acronyms (`DOD SoA 4x MSAA RGBA16F CIE L* WCAG 2.2 AA+`), repetitive hype recaps, and synthetic demo labels (`Reactive Gain`, `Signal Energy`). Prefer focused, scannable interactive comparisons over dense multi-column walls.
- **Authentic real-app showcases:** When showcasing or porting an existing real app, audit and preserve its signature interactions (drag-and-drop, per-node inspector controls, hover highlighting), not just its layout.

---

## 6. Collaborative Workbench-First Co-Development & Verification Loop

Treat **`igni workbench`** as a live shared studio with the user, not a final demo stage. Work in **tight, visible feedback loops** rather than editing blind and saving up a big reveal at the end:

- **Show work early, reload continuously:** Launch `igni workbench --live` at the start of any UI, layout, copy, or visual task and push working increments into the live window (`< 2 ms` route-preserving `.so` hot-reloads) so the user can steer early instead of reacting to finished surprises.
- **A/B test choices side by side:** Never silently rewrite large swathes of copy or redesign a layout in the dark. Present focused, small batches of real options inside Workbench's native **A/B Review** tab (`ig_ab_register()`, live scene-tree diff highlights, red/green word diffs, `Hold to Peek Original`), let the user pick or pin feedback directly on any option, then bake the winners in and strip temporary hooks.
- **Close the pin loop fast:** Read open Figma-style review pins (`Ctrl+Shift+C` → `igni ctl comments --open`) and A/B picks (`igni ctl ab`), apply targeted fixes, hot-reload immediately, resolve pins with a clear note, and iterate until signed off.

Then lock every approved result with the automated pure-C11 gates around the studio (zero browser, zero Node, zero Python):

```bash
# 0. Primary Co-Development Loop — live hot-reloading Workbench studio
#    < 2 ms route-preserving .so reloads, live Breakpoint (Full/XS/SM/MD/LG),
#    Zoom (100%/125%/150%), Dark/Light, Element Inspector (Ctrl+Shift+I),
#    Figma-style Inline Review Comments (Ctrl+Shift+C), and Native A/B Review (Ctrl+Shift+A).
./bin/igni workbench --module build/flagship_site_mod.so --live
./bin/igni ctl --sock /tmp/igni-workbench.sock comments --open
./bin/igni ctl --sock /tmp/igni-workbench.sock ab
./bin/igni ctl --sock /tmp/igni-workbench.sock reload
./bin/igni ctl --sock /tmp/igni-workbench.sock comment-resolve 1 "Fixed & verified."

# 0b. Native Workbench A/B Review Workflow (zero-cost in shipping native & WASM builds)
#     Register ephemeral A/B options in on_mount() via `ig_ab_register()` (option 0 = Original)
#     and read them with `ig_ab_get()` / `ig_ab_signal()` (optionally `ig_ab_mark_node()` for spotlight).
#     Inside Workbench, the right sidebar opens the Review tab with < 0.1 ms option switching
#     (Alt+1..Alt+6, Alt+[/]), automatic retained scene-graph diff outlines (Cyan modified /
#     Green added / Amber moved), red/green word-level text diffs, hold-to-compare Peek Original,
#     and option-tagged Ctrl+Shift+C pins persisted to `.igni-ab.json` + `.igni-comments.json`.
#     Handoff: read decisions via `igni ctl ab`, bake winning variants into production views,
#     and strip temporary `ig_ab_register()` / `ig_ab_get()` hooks once approved.

# 1. Static token-aware design-system & core-isolation lint (0 findings)
./bin/igni lint --json <touched_sources.c>

# 2. Parallel ruthless overflow + portal containment + WCAG matrix
#    (viewports x fractional DPI x fonts x dark/light)
./bin/igni verify --json --bin ./bin/<app> --view "default:" \
  --viewports 310x620,450x540,760x620,1040x700,1280x760 \
  --dpi 1.0,1.25,1.5 --fonts 12,16,20 --themes dark,light

# 2b. Optional Native-vs-Browser WASM parity gate (pure C11 CDP/BiDi, zero Node/Python)
./bin/igni verify --bin ./bin/<app> --wasm ./site --json

# 3. 1-command headless audit + Dark<->Light roundtrip (0.0000%) + anti-flicker + stateful crawl
./bin/igni audit --bin ./bin/<app> --size 1280x760 --explore --json --screenshots-dir /tmp/audit_pngs

# 4. Inspect rendered PNGs directly & verify zero drift / full native suite
# When aligning UI to a Stitch/external reference, render and inspect the reference PNGs directly alongside our rendered PNGs before and after building — never work from class-name summaries.
./bin/igni doctor --check-drift --json
make check
```

Consult `./bin/igni doc list`, `./bin/igni doc show <topic>`, and `./bin/igni schema --compact` from the terminal whenever you need authoritative API signatures, props, or examples.
