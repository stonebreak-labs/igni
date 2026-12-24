---
name: igni-components
description: >-
  Composition playbook for all 56 retained Igni pure-C11 components (including
  IG_DATA_GRID, IG_SKELETON, IG_SPINNER, IG_ALERT, IG_EMPTY_STATE, IG_FORM_FIELD,
  IG_COMBOBOX, IG_NUMBER_INPUT, IG_DATE_PICKER, IG_MENU_BAR, IG_COLOR_PICKER,
  IG_IMAGE, IG_AVATAR, IG_CHART, IG_PROSE, IG_TEXTAREA, IG_ROUTER, and
  IG_SHADER_PLAYGROUND), signal bindings, scope ownership safety, universal
  portal-root containment, custom GPU shaders, and WCAG/keyboard contracts.
  Backed directly by igni doc and igni schema.
---

# Igni Component Composition Skill

Igni ships **56 retained pure-C11 components** backed by contiguous SoA pools and 32-bit generational handles. Every component mounts once inside `IG_MOUNT(ctx, root)` (or struct-free `STATE(ctx, T)`, `MOUNT_WIN(ctx, win)`, `BOX`, `ROW`, `COL()`, `DIVIDER()`, `BUTTON(.label = "Go", .on_click = on_go)`, `APP_MAIN(...)` syntax via opt-in `#include <igni/short.h>` / `#define IG_SHORT_NAMES` in view `.c` files, automatically wrapping each `&(ig_*_t){ ... }` compound literal in pure ISO C11) and updates reactively through typed signals with zero parent re-execution.

Query live options, snippets, and contracts anytime from the terminal:
```bash
./bin/igni doc list --json
./bin/igni doc show buttons
./bin/igni schema --component buttons
```

---

## 1. Component Map (56 Retained Components across 11 Categories)

| Category | Macros / Builders | Signal / Binding Contract |
| :--- | :--- | :--- |
| **Containers & Layout** | `IG_BOX`, `IG_ROW`, `IG_COL`, `IG_GRID`, `IG_SCROLL`, `IG_CARD`, `IG_ACCORDION`, `IG_SPLIT_PANE` | Direct `.bg_sig`, `.opacity_sig`, `.visible_sig` (paint-only on color/opacity); `.inner_rim` analytical curved top specular rim; declarative `.show_from_bp` / `.show_until_bp` / `.stack_below_bp`; `IG_GRID` accepts CSS tracks (`"16rem 1fr"`, `"repeat(auto-fit, minmax(14rem, 1fr))"`). |
| **Buttons & Badges** | `IG_BUTTON`, `IG_ICON_BUTTON`, `IG_BADGE` | `IG_BUTTON` supports `.label_sig`, `.icon_sig`, `.tone_sig`, `.disabled_sig`, 6 variants (`SOLID`, `TINTED`, `SURFACE`, `OUTLINE`, `GHOST`, `DANGER`). `IG_ICON_BUTTON` **requires** `.a11y_label`. |
| **Selection Controls** | `IG_CHECKBOX`, `IG_TOGGLE_SWITCH`, `IG_RADIO_GROUP`, `IG_SEGMENTED`, `IG_SELECT` | Bind `.checked` (`bool` sig) or `.selected` / `.active` (`i32` sig). All support `Space`/`Enter` + Arrow navigation and WCAG focus rings. |
| **Sliders & Progress** | `IG_SLIDER`, `IG_SLIDER_V`, `IG_PROGRESS_BAR`, `IG_PROGRESS_RING` | Bind `.value` (`f32` sig). Pointer-captured drag + Arrow/`Home`/`End` stepping. `IG_PROGRESS_RING` renders a 4× MSAA 2D vector arc. |
| **Text & Code** | `IG_TEXT`, `IG_TEXT_BIND`, `IG_PROSE`, `IG_TEXTFIELD`, `IG_TEXTAREA`, `IG_CODE_EDITOR`, `IG_CODE_BLOCK`, `IG_SHELL_CMD` | `IG_PROSE` renders rich prose with clickable inline monospace code chips (`88%` optical scale via `ig_span_font_px`, pill padding + outer gap via `ig_span_pill_insets`, per-span WCAG AA contrast audit). `IG_TEXTAREA` provides proportional multi-line soft-wrapping editing. `IG_CODE_EDITOR` supports `.wrap = true`, `.compact = true` (`IG_TYPE_CODE_SM`), and `.flush = true`. Editors use dynamic growable UTF-8 Gap Buffer `ig_doc_t` (`ig_doc_create_in_scope()`), IME preedit, clipboard, coalesced Undo/Redo, and pluggable `ig_syntax_register_lang()` (`IG_LANG_C11`, `IG_LANG_JSON`, `IG_LANG_SH`). |
| **Navigation & Chips** | `IG_ROUTER`, `IG_NAV_MENU`, `IG_TABS`, `IG_BREADCRUMBS`, `IG_CHIP_FLOW`, `IG_MENU_BAR` | `IG_ROUTER` (`ROUTER(...)`) matches `:param` paths and `#anchor` targets, syncs URLs + `document.title`, manages unified Back/Forward history with per-entry scroll restoration, and lazy-loads side `.wasm` chunks. `IG_NAV_MENU` collapses below `collapse_rem` and prefetches chunks on hover/focus. `IG_MENU_BAR` renders desktop horizontal menus (`File \| Edit \| View`) with hover-switch, checkables, shortcuts, and `Esc`/`Arrow` navigation. |
| **Data, Grids & Async Status** | `IG_KV_ROW`, `IG_TABLE`, `IG_DATA_GRID`, `IG_SPARKLINE`, `IG_VLIST`, `IG_TREE`, `IG_DND_LIST`, `IG_SKELETON`, `IG_SPINNER`, `IG_ALERT`, `IG_EMPTY_STATE` | `IG_DATA_GRID` virtualizes 100k+ rows with zero-churn pooled row slots, sortable headers, drag-resizable columns, and `ig_data_grid_cell_bind_sig()`. `IG_TABLE` supports per-cell reactive `ig_table_set_cell_sig()`. `IG_VLIST` mounts only $O(\text{visible})$ row scopes. `IG_SKELETON`, `IG_SPINNER`, `IG_ALERT`, and `IG_EMPTY_STATE` pair cleanly with transport-agnostic `ig_resource_t` (`IDLE -> LOADING -> READY -> REFRESHING -> ERROR`) and freeze calmly under `prefers-reduced-motion`. |
| **Forms & Pickers** | `IG_FORM_FIELD`, `IG_COMBOBOX`, `IG_NUMBER_INPUT`, `IG_DATE_PICKER`, `IG_COLOR_PICKER` | `IG_FORM_FIELD` pairs bound label, required indicator, helper copy, and reactive inline `error_sig` (`IG_A11Y_ROLE_ALERT`). `IG_COMBOBOX` provides live substring filtering + single/multi removable chips. `IG_NUMBER_INPUT` offers unit suffix, `+/-` steppers, `Shift` 10× step, and horizontal drag-to-scrub. `IG_DATE_PICKER` uses pure-C11 Temporal math (`ig_plain_date_t`) for single/range dates, `Today` jump, and `HH:MM` time. `IG_COLOR_PICKER` renders an interactive 2D HSV plane, Hue/Alpha sliders, `#RRGGBB` hex editor, and swatches. |
| **Media & Charts** | `IG_IMAGE`, `IG_AVATAR`, `IG_CHART` | `IG_IMAGE` renders direct-to-metal `ig_image_t` GPU textures with `CONTAIN`/`COVER`/`FILL` fit, SDF rounded clipping, mipmaps, and 0-layout blurred/tinted backdrops (`ig_node_set_image_fx()`). `IG_AVATAR` displays GPU image or WCAG-contrasted initials/icon fallback with optional status dot. `IG_CHART` draws multi-series 4× MSAA line, area, and bar vector plots with gridlines, toggleable legend, and hover crosshair. |
| **Overlays & Services** | `IG_MODAL`, `IG_DRAWER`, `IG_POPOVER`, `ig_win_menu`, `ig_win_tooltips`, `ig_win_toasts`, `ig_win_palette`, `ig_win_hints`, `ig_win_inspector` | Kawase frosted backdrop blur, analytical `erf` SDF shadows, universal containment & flip-clamping inside the nearest `ig_node_is_portal_root()` ancestor (enforced by `ig_audit_window()`), modal `Tab` traps, and `Esc` dismissal hierarchy. |
| **Custom GPU Shaders** | `IG_SHADER_CANVAS`, `IG_SHADER_PLAYGROUND`, `IG_SHADER_PLAYGROUND_EDITOR`, `ig_shader_register`, `ig_shader_transpile_glsl`, `ig_shader_canvas_set_params`, `ig_shader_canvas_set_image`, `ig_on_frame` | Single-source GLSL 450 workflow via `igni shader init` -> `igni shader check --json` -> `igni shader compile`, plus live `IG_SHADER_PLAYGROUND` / `IG_SHADER_PLAYGROUND_EDITOR` and Workbench **Shaders** tab (in-context + isolated stage, DRS/uniforms). 512 B `std140` UBO (96 custom floats) + optional `u_image` GPU texture sampling, 0-layout param updates, scope-owned `.animate_sig` pacing (`0%` idle CPU when paused). |

---

## 2. Scope Ownership & Callback Safety Rules

1. **Allocate widget state with `ig_scope_alloc(ctx, sizeof(T))`:** Never pass pointers to stack-local structs into `.ud` callbacks or `on_mount` branches.
2. **Scope-owned event listeners:** Every `ig_node_on()` / `.on_click` callback is linked to the active `ig_scope_t` and auto-cancelled BEFORE `on_cleanup` hooks run during `ig_scope_dispose()` — structurally preventing dangling-pointer UAF on route or tab switches.
3. **Single-line ellipsis + tooltip:** Set `.overflow = IG_TEXT_ELLIPSIS` on `IG_TEXT` / `IG_TEXT_BIND` whenever text sits inside a fixed-width cell or pill; Igni automatically attaches a hover/focus tooltip when text is actually truncated.
4. **Never hand-roll scrollbar padding:** Enable `.scroll_y = true, .auto_gutter = true` on `IG_BOX` or use `IG_SCROLL` so scrollbar tracks automatically reserve right/bottom space when content overflows.
5. **Declarative routing & lazy WASM chunks (`IG_ROUTER` / `ROUTER`):**
   - Declare routes once with `:param` matching and optional `.chunk = "<name>"` for zero-bundler shared-memory side `.wasm` modules on web (native desktop links directly with zero overhead).
   - Set `.prefetch_path` on `IG_NAV_MENU` items or call `ig_router_wire_prefetch(ctx, node, "/path")` so hovering or focusing a link downloads and compiles the chunk before click.
   - Always supply a `.loading` fallback view audited with `ig_audit_window()` for cold direct URL visits, and keep heavy route data/shaders inside each `chunk_*.c` so the initial shell stays small.
6. **Typed signal composition example:**
```c
ig_sig_i32_t tab = ig_tsig_i32(ctx, 0);
static const char *const k_tabs[] = { "Overview", "Metrics", "Logs" };
IG_TABS(&(ig_tabs_t){ .labels = k_tabs, .count = 3u, .active = tab.sig });
IG_SWITCH(tab.sig) {
    IG_MATCH(0, mount_overview, s);
    IG_MATCH(1, mount_metrics,  s);
    IG_MATCH(2, mount_logs,     s);
}
```

---

## 3. WCAG & Keyboard Checklist Per Widget Class

- **Buttons / Icon Buttons:** Visible label or `.a11y_label`, `>= 24×24 px`, `Enter`/`Space` activation.
- **Inputs / Editors:** Suppress single-key global mnemonics while focused; keep `Esc`, `Tab`, `Ctrl+K`, and editing chords working cleanly.
- **Tables / Trees / Lists:** Wrap wide tables inside horizontal `IG_SCROLL` on narrow viewports (`IG_BP_XS`) so cells never clip or trigger `CHILD_OVERFLOW_X`.
- **Modals / Drawers / Popovers / Portals:** Always bind `.open` to a `bool` signal, allow `Esc` dismissal, mount overlays inside the nearest `ig_node_is_portal_root()` ancestor (never overflowing an enclosing stage such as `igni workbench`), and verify zero `FOCUS_OUT_OF_VIEW` or portal-escape issues via `igni audit`.
- **Shader Canvas (`IG_SHADER_CANVAS`):** Read `skills/igni-shaders/SKILL.md` for the full single-source `igni shader` contract, linear-light compositing, DRS, and GPU tiering rules. Mark ambient backdrops `.decorative = true` (`IG_PE_NONE` + hidden from screen readers) and calibrate alpha so foreground text stays `>= 4.5:1` in all Dark & Light presets. Interactive canvases with `.on_click` automatically expose `IG_A11Y_ROLE_BUTTON`, focus ring, and `Enter`/`Space` activation. Always gate `.on_frame` with `.animate_sig` (`false` when paused -> `0%` idle CPU) and rely on `ig_ctx_has_active_frame_cbs()` for automatic `prefers-reduced-motion` pausing.
