---
name: igni-components
description: >-
  Composition playbook for all 64 retained Igni pure-C11 components (including
  IG_ARC_TEXT, IG_LIST_ITEM, IG_INLINE_EDIT, IG_VGRID, IG_CANVAS_2D, IG_DATA_GRID,
  IG_SKELETON, IG_SPINNER, IG_ALERT, IG_EMPTY_STATE, IG_FORM_FIELD, IG_COMBOBOX,
  IG_NUMBER_INPUT, IG_DATE_PICKER, IG_MENU_BAR, IG_COLOR_PICKER, IG_IMAGE, IG_AVATAR,
  IG_CHART, IG_PROSE, IG_TEXTAREA, IG_ROUTER, IG_SHADER_PLAYGROUND, IG_CHAT_THREAD,
  IG_TOOL_STEP, IG_CHAT_COMPOSER, and ig_agent_t), 65 built-in vector icons,
  editorial typography (IG_ALIGN_BASELINE, .tabular_nums, .letter_spacing_em, .weight),
  IG_FOR_SLICE, ig_selection_t, ig_keymap_t, ig_gesture.h, signal bindings, .max_lines
  auto-tooltips, IG_ICON_BUTTON tooltips, scope ownership safety, universal portal-root
  containment, auto WASM chunks, and WCAG/keyboard contracts. Backed directly by igni index, igni doc, igni schema & igni check.
---

# Igni Component Composition Skill

Igni ships **64 retained pure-C11 components** and **65 built-in 24×24 vector icons** backed by contiguous SoA pools and 32-bit generational handles. Default application code uses `#include <igni/short.h>` for crisp struct-free pure-ISO-C11 composition (`STATE(ctx, T)`, `MOUNT_WIN(ctx, win)`, `BOX`, `ROW`, `COL()`, `DIVIDER()`, `BUTTON(.label = "Go", .on_click = on_go)`, `APP_MAIN(...)`, automatically wrapping each `&(ig_*_t){ ... }` compound literal in pure ISO C11), while `#include <igni/igni.h>` (`IG_MOUNT(ctx, root)` + `IG_*` canonical macros) remains the collision-free library/header ABI. Every component mounts once and updates reactively through typed signals with zero parent re-execution.

Orient, inspect runnable blueprints, look up exact contracts, build, and verify directly via `igni`:
```bash
./bin/igni index <subdir> --json                 # Map components, routes & UI labels in < 15 ms
./bin/igni doc list --json && ./bin/igni doc show buttons
./bin/igni doc show blueprint/<ide-inspector|media-shader|utility-popout|data-saas|ai-workstation>
./bin/igni init my-app --blueprint <ide-inspector|media-shader|utility-popout|data-saas|ai-workstation>
./bin/igni schema --component buttons
./bin/igni build <app> --mod                     # Fast -O0 .so module (~0.8 s)
./bin/igni check <app> --stress-text --screenshots-dir /tmp/chk --json
```

---

## 1. Component Map (64 Retained Components across 12 Categories)

| Category | Macros / Builders | Signal / Binding Contract |
| :--- | :--- | :--- |
| **Containers & Layout** | `IG_BOX`, `IG_ROW`, `IG_COL`, `IG_GRID`, `IG_SCROLL`, `IG_CARD`, `IG_ACCORDION`, `IG_SPLIT_PANE` | Direct `.bg_sig`, `.opacity_sig`, `.visible_sig`, `.active_sig`, and scoped subtree accent (`.accent_sig`, `.accent_color` + `.has_accent`, `ig_node_set_accent`, `ig_node_tokens` — paint-only, `0` layout passes); declarative `.pos` (`IG_POS_RELATIVE`/`ABSOLUTE`/`STICKY`) + `.inset` + `.aspect_ratio` + `.pointer_events` + `.heading_level`; cross-axis `IG_ALIGN_BASELINE` (`IG_BASELINE`) on flex rows; declarative `.interactive` / `.on_click` / `.on_double_click` / `.menu_items` / `.show_on_parent_hover`; `.inner_rim` analytical curved top specular rim; declarative `.show_from_bp` / `.show_until_bp` / `.stack_below_bp`; `IG_GRID` accepts CSS tracks (`"16rem 1fr"`, `"repeat(auto-fit, minmax(14rem, 1fr))"`). |
| **Buttons & Badges** | `IG_BUTTON`, `IG_ICON_BUTTON`, `IG_BADGE` | `IG_BUTTON` & `IG_ICON_BUTTON` support `.shape = IG_BTN_CIRCLE`, `.size_rem`, `.icon_rem`, `.active_sig`, `.show_on_parent_hover`, **65 built-in 24×24 vector icons** (`IG_STROKE_VIEWBOX` optical hairline floor), and custom `.on_paint_vec` callbacks. `IG_BUTTON` supports `.label_sig`, `.icon_sig`, `.tone_sig`, `.disabled_sig`, 6 variants (`SOLID`, `TINTED`, `SURFACE`, `OUTLINE`, `GHOST`, `DANGER`). `IG_ICON_BUTTON` **requires** `.a11y_label` and automatically surfaces a delayed hover/focus visual tooltip (override or add shortcut hint via `.tooltip = "..."`). |
| **Selection Controls** | `IG_CHECKBOX`, `IG_TOGGLE_SWITCH`, `IG_RADIO_GROUP`, `IG_SEGMENTED`, `IG_SELECT` | Bind `.checked` (`bool` sig) or `.selected` / `.active` (`i32` sig). All support `Space`/`Enter` + Arrow navigation, smooth indicator glides, and WCAG focus rings. |
| **Sliders & Progress** | `IG_SLIDER`, `IG_SLIDER_V`, `IG_PROGRESS_BAR`, `IG_PROGRESS_RING` | Bind `.value` (`f32` sig) + optional `.buffered_sig` secondary fill. Supports `.variant = IG_SLIDER_SLIM` (media line-slider), decoupled `.a11y_label`, `.w`, and user-only `.on_input` (live scrub) / `.on_commit` (release/key step) callbacks (zero seek feedback loops). `IG_PROGRESS_RING` renders a 4× MSAA 2D vector arc. |
| **Text & Code** | `IG_TEXT`, `IG_TEXT_BIND`, `IG_PROSE`, `IG_ARC_TEXT`, `IG_TEXTFIELD`, `IG_TEXTAREA`, `IG_INLINE_EDIT`, `IG_CODE_EDITOR`, `IG_CODE_BLOCK`, `IG_SHELL_CMD` | `IG_TEXT` / `IG_TEXT_BIND` support editorial typography (`IG_ALIGN_BASELINE`, OpenType `.tabular_nums`, `.letter_spacing_em`, `.weight` `REGULAR`/`MEDIUM`/`SEMIBOLD`/`BOLD`, multi-font script fallback & RGBA8 Color Emoji), core `overflow-wrap: break-word` when `.wrap = true`, multi-line `.max_lines = N` clamping with final-line ellipsis + automatic full-text hover/focus tooltip, and single-line `.overflow = IG_TEXT_ELLIPSIS` + automatic tooltip. `IG_ARC_TEXT` (`ARC_TEXT`) places shaped UTF-8 glyphs along a circular arc (`.rise_rem` / `.rise_rem_sig`, `.letter_spacing_em`, `.heading_level`) with exact rotated bounds and WCAG contrast auditing (`0 B` when unused). `IG_INLINE_EDIT` switches in place to an inline editor on double-click/`Enter`/`F2` (commits on `Enter`/blur; `Esc` reverts & restores focus without dismissing modals). `IG_PROSE` renders rich prose with clickable inline monospace code chips (`88%` optical scale via `ig_span_font_px`, pill padding + outer gap via `ig_span_pill_insets`, per-span WCAG AA contrast audit). `IG_TEXTAREA` provides proportional multi-line soft-wrapping editing. `IG_CODE_EDITOR` supports `.wrap = true`, `.compact = true` (`IG_TYPE_CODE_SM`), and `.flush = true`. Editors use dynamic growable UTF-8 Gap Buffer `ig_doc_t` (`ig_doc_create_in_scope()`), Wayland `zwp_text_input_v3` IME (`ig_win_focused_ime_rect()`, `ig_doc_delete_surrounding()`), clipboard, coalesced Undo/Redo, and pluggable `ig_syntax_register_lang()` (`IG_LANG_C11`, `IG_LANG_JSON`, `IG_LANG_SH`). |
| **Navigation & Chips** | `IG_ROUTER`, `IG_NAV_MENU`, `IG_TABS`, `IG_BREADCRUMBS`, `IG_CHIP_FLOW`, `IG_MENU_BAR` | `IG_ROUTER` (`ROUTER(...)`) matches `:param` paths and `#anchor` targets, syncs URLs + `document.title`, manages unified Back/Forward history with per-entry scroll restoration, and lazy-loads side `.wasm` chunks built automatically by `igni build <app> --wasm`. `IG_NAV_MENU` collapses below `collapse_rem` and prefetches chunks on hover/focus. `IG_MENU_BAR` renders desktop horizontal menus (`File \| Edit \| View`) with hover-switch, checkables, shortcuts, and `Esc`/`Arrow` navigation. |
| **Data, Lists, Grids & Async Status** | `IG_KV_ROW`, `IG_TABLE`, `IG_DATA_GRID`, `IG_SPARKLINE`, `IG_VLIST`, `IG_VGRID`, `IG_LIST_ITEM`, `IG_TREE`, `IG_DND_LIST`, `IG_SKELETON`, `IG_SPINNER`, `IG_ALERT`, `IG_EMPTY_STATE` | `IG_LIST_ITEM` packages leading icon/image/custom slot, auto-ellipsized title/subtitle, hover-reveal trailing actions, `ig_selection_t`, and context menu. `IG_VGRID` virtualizes 100k+ responsive 2D cards (`min_col_rem`, `row_height_rem`, 2D arrow navigation). `IG_DND_LIST` accepts 64-bit keyed custom `.mount_row` callbacks with GPU-transform neighbor shifting, bounded portal drag preview, and `Alt+Up`/`Alt+Down` keyboard reorder. Pair `IG_FOR_SLICE` (`IG_SLICE_AT`), `IG_VLIST`, `IG_VGRID`, and `IG_DATA_GRID` with `ig_selection_t` (`Ctrl+Click`, `Shift+Click`, `Ctrl+A`). `IG_DATA_GRID` virtualizes 100k+ rows with sortable/resizable columns and `ig_data_grid_cell_bind_sig()`. `IG_TABLE` supports `ig_table_set_cell_sig()`. `IG_SKELETON`, `IG_SPINNER`, `IG_ALERT`, and `IG_EMPTY_STATE` pair cleanly with `ig_resource_t` (`IDLE -> LOADING -> READY -> REFRESHING -> ERROR`). |
| **Forms & Pickers** | `IG_FORM_FIELD`, `IG_COMBOBOX`, `IG_NUMBER_INPUT`, `IG_DATE_PICKER`, `IG_COLOR_PICKER` | `IG_FORM_FIELD` pairs bound label, required indicator, helper copy, and reactive inline `error_sig` (`IG_A11Y_ROLE_ALERT`). `IG_COMBOBOX` provides live substring filtering + single/multi removable chips. `IG_NUMBER_INPUT` offers unit suffix, `+/-` steppers, `Shift` 10× step, and horizontal drag-to-scrub. `IG_DATE_PICKER` uses pure-C11 Temporal math (`ig_plain_date_t`) for single/range dates, `Today` jump, and `HH:MM` time. `IG_COLOR_PICKER` renders an interactive 2D HSV plane, Hue/Alpha sliders, `#RRGGBB` hex editor, and swatches. |
| **Media, Canvas & Charts** | `IG_IMAGE`, `IG_AVATAR`, `IG_CANVAS_2D`, `IG_CHART` | `IG_IMAGE` renders direct-to-metal `ig_image_t` GPU textures with `CONTAIN`/`COVER`/`FILL` fit, SDF rounded clipping, mipmaps, and 0-layout blurred/tinted backdrops (`ig_node_set_image_fx()`). `IG_AVATAR` displays GPU image or WCAG-contrasted initials/icon fallback with optional status dot. `IG_CANVAS_2D` streams immediate `ig_painter_t` lines, Beziers, arcs, gradients, text, images, and hit regions (`ig_paint_hit_rect`/`circle`) into `ig_render_plan_t` (0 steady-state heap allocs) with optional `ig_viewport_2d_t` pan/zoom camera. `IG_CHART` draws multi-series 4× MSAA line, area, and bar vector plots with gridlines, toggleable legend, and hover crosshair. |
| **Overlays & Services** | `IG_MODAL`, `IG_DRAWER`, `IG_POPOVER`, `ig_win_keymap`, `ig_win_menu`, `ig_win_tooltips`, `ig_win_toasts`, `ig_win_palette`, `ig_win_hints`, `ig_win_inspector`, `ig_win_find` | Kawase frosted backdrop blur, analytical `erf` SDF shadows, built-in enter/exit springs (0 ms snap under reduced motion), scope-owned `ig_keymap_t` command registry projecting chords into hotkeys/tooltips/menus/palette, universal containment & flip-clamping inside the nearest `ig_node_is_portal_root()` ancestor (enforced by `ig_audit_window()`), modal `Tab` traps, and `Esc` dismissal hierarchy. |
| **Custom GPU Shaders** | `IG_SHADER_CANVAS`, `IG_SHADER_PLAYGROUND`, `IG_SHADER_PLAYGROUND_EDITOR`, `ig_shader_register`, `ig_shader_transpile_glsl`, `ig_shader_canvas_set_params`, `ig_shader_canvas_set_image`, `ig_shader_canvas_set_image_b`, `ig_on_frame` | Single-source GLSL 450 workflow auto-compiled by `igni build` (or manually via `igni shader init` -> `check` -> `compile`), plus live `IG_SHADER_PLAYGROUND` / `IG_SHADER_PLAYGROUND_EDITOR` and Workbench **Shaders** tab. 512 B `std140` UBO (96 custom floats) + dual `u_image` / `u_image_b` GPU texture sampling, 0-layout param updates, scope-owned `.animate_sig` pacing (`0%` idle CPU when paused). |
| **AI & Agent** | `IG_CHAT_THREAD`, `IG_TOOL_STEP`, `IG_CHAT_COMPOSER`, `ig_agent_t` (`ig_agent_create`, `ig_agent_send`, `ig_agent_feed_sse`, `ig_agent_tool_finish`) | Pure-C11 transport-agnostic OpenAI SSE/NDJSON/JSON streaming + native & inline tool-call loop (`ig_agent_t` is scope-owned and dead-code strips to `0 B` when unused). `IG_CHAT_THREAD` pins to bottom post-layout with zero scroll lag and renders empty-state quick-prompt chips + chronological tool timelines; `IG_TOOL_STEP` shows `ACTIVE`/`DONE`/`WARN`/`ERROR` status icons, right-aligned metrics, and live-streaming or syntax-highlighted code drawers; `IG_CHAT_COMPOSER` keeps a fixed-height `Send`/`Stop` footer with paint-only `tok/s` readouts and optional `.mount_banner_slot` / `.mount_left_slot` accessories. |

---

## 2. Scope Ownership, Overflow Safety & Auto-Chunk Rules

1. **Allocate widget state with `ig_scope_alloc(ctx, sizeof(T))`:** Never pass pointers to stack-local structs into `.ud` callbacks or `on_mount` branches.
2. **Scope-owned event listeners:** Every `ig_node_on()` / `.on_click` callback is linked to the active `ig_scope_t` and auto-cancelled BEFORE `on_cleanup` hooks run during `ig_scope_dispose()` — structurally preventing dangling-pointer UAF on route or tab switches.
3. **Bounded Dynamic Text (`DYNAMIC_TEXT_UNBOUNDED`, `.max_lines` & `IG_TEXT_ELLIPSIS`):**
   - Always bound reactive text (`IG_TEXT_BIND`, `.text_sig`, `.label_sig`) with `.wrap = true` (core `overflow-wrap: break-word` breaks hostile unbroken tokens cleanly!), `.wrap = true, .max_lines = N` (multi-line clamp + final-line ellipsis + automatic hover/focus tooltip), OR `.overflow = IG_TEXT_ELLIPSIS` (single-line ellipsis + automatic tooltip).
   - Verified mechanically by `igni lint --strict-hygiene` and `igni check <app> --stress-text`.
4. **Never hand-roll scrollbar padding:** Enable `.scroll_y = true, .auto_gutter = true` on `IG_BOX` or use `IG_SCROLL` so scrollbar tracks automatically reserve right/bottom space when content overflows.
5. **Declarative routing & zero-config lazy WASM chunks (`IG_ROUTER` / `igni build --wasm`):**
   - Declare routes once with `:param` matching and optional `.chunk = "<name>"`; place heavy route sources in `chunks/<name>.c` and run `igni build <app> --wasm` — Igni automatically compiles side chunks, resolves import-driven exports, and links native builds directly with zero boilerplate.
   - Set `.prefetch_path` on `IG_NAV_MENU` items or call `ig_router_wire_prefetch(ctx, node, "/path")` so hovering or focusing a link downloads and compiles the chunk before click.
   - Always supply a `.loading` fallback view audited via `igni check <app> --stress-text`.
6. **Typed signal composition example (`<igni/short.h>` default):**
```c
ig_sig_i32_t tab = ig_tsig_i32(ctx, 0);
static const char *const k_tabs[] = { "Overview", "Metrics", "Logs" };
TABS(.labels = k_tabs, .count = 3u, .active = tab.sig);
SWITCH(tab.sig) {
    MATCH(0, mount_overview, s);
    MATCH(1, mount_metrics,  s);
    MATCH(2, mount_logs,     s);
}
```

---

## 3. WCAG & Keyboard Checklist Per Widget Class

- **Buttons / Icon Buttons:** Visible label or `.a11y_label`, `>= 24×24 px`, `Enter`/`Space` activation. `IG_ICON_BUTTON` shows a delayed hover/focus visual tooltip automatically (set `.tooltip` to add shortcut hints or extra context).
- **Inputs / Editors:** Suppress single-key global mnemonics while focused; keep `Esc`, `Tab`, `Ctrl+K`, and editing chords working cleanly.
- **Tables / Trees / Lists:** Wrap wide tables inside horizontal `IG_SCROLL` on narrow viewports (`IG_BP_XS`) so cells never clip or trigger `CHILD_OVERFLOW_X`.
- **Modals / Drawers / Popovers / Portals:** Always bind `.open` to a `bool` signal, allow `Esc` dismissal, mount overlays inside the nearest `ig_node_is_portal_root()` ancestor (never overflowing an enclosing stage such as `igni workbench`), and verify every opened overlay automatically via `igni check <app> --stress-text --screenshots-dir /tmp/chk` (inspecting `/tmp/chk/contact_sheet.png`).
- **Shader Canvas (`IG_SHADER_CANVAS`):** Read `skills/igni-shaders/SKILL.md` for the full single-source `igni shader` contract, linear-light compositing, DRS, and GPU tiering rules. Mark ambient backdrops `.decorative = true` (`IG_PE_NONE` + hidden from screen readers) and calibrate alpha so foreground text stays `>= 4.5:1` in all Dark & Light presets. Interactive canvases with `.on_click` automatically expose `IG_A11Y_ROLE_BUTTON`, focus ring, and `Enter`/`Space` activation. Always gate `.on_frame` with `.animate_sig` (`false` when paused -> `0%` idle CPU) and rely on `ig_ctx_has_active_frame_cbs()` for automatic `prefers-reduced-motion` pausing.
- **AI & Agent (`IG_CHAT_THREAD`, `IG_TOOL_STEP`, `IG_CHAT_COMPOSER`, `ig_agent_t`):** Create `ig_agent_t` inside the owning view scope (`ig_agent_create()`) so in-flight requests auto-cancel via `cancel_request` on unmount. Feed host transport chunks with the monotonic `req_token` (`ig_agent_feed_sse` / `ig_agent_feed_eof` / `ig_agent_feed_error`) so late callbacks after `Stop` or route switches are ignored. `IG_CHAT_COMPOSER` submits on `Enter` (`Shift+Enter` inserts a newline), keeps `Send`/`Stop` height fixed (`0 px` layout jitter), and binds `tok/s` as `.fixed_box = true`. Expandable `IG_TOOL_STEP` rows expose focusable `IG_A11Y_ROLE_BUTTON` (`Enter`/`Space` toggle) while passive rows expose `IG_A11Y_ROLE_STATUS`.
