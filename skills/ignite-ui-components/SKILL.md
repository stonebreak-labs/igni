---
name: ignite-ui-components
description: >-
  Composition playbook for all 40 retained Ignite UI pure-C11 components (including
  IUI_PROSE and IUI_TEXTAREA), signal bindings, scope ownership safety, universal
  portal-root containment, custom GPU shaders, and WCAG/keyboard contracts.
  Backed directly by igni doc and igni schema.
---

# Ignite UI Component Composition Skill

Ignite UI ships **40 retained pure-C11 components** backed by contiguous SoA pools and 32-bit generational handles. Every component mounts once inside `IUI_MOUNT(ctx, root)` and updates reactively through typed signals with zero parent re-execution.

Query live options, snippets, and contracts anytime from the terminal:
```bash
./bin/igni doc list --json
./bin/igni doc show buttons
./bin/igni schema --component buttons
```

---

## 1. Component Map (40 Retained Components across 9 Categories)

| Category | Macros / Builders | Signal / Binding Contract |
| :--- | :--- | :--- |
| **Containers & Layout** | `IUI_BOX`, `IUI_ROW`, `IUI_COL`, `IUI_GRID`, `IUI_SCROLL`, `IUI_CARD`, `IUI_ACCORDION`, `IUI_SPLIT_PANE` | Direct `.bg_sig`, `.opacity_sig`, `.visible_sig` (paint-only on color/opacity); `.inner_rim` analytical curved top specular rim; declarative `.show_from_bp` / `.show_until_bp` / `.stack_below_bp`; `IUI_GRID` accepts CSS tracks (`"16rem 1fr"`, `"repeat(auto-fit, minmax(14rem, 1fr))"`). |
| **Buttons & Badges** | `IUI_BUTTON`, `IUI_ICON_BUTTON`, `IUI_BADGE` | `IUI_BUTTON` supports `.label_sig`, `.tone_sig`, `.disabled_sig`, 6 variants (`SOLID`, `TINTED`, `SURFACE`, `OUTLINE`, `GHOST`, `DANGER`). `IUI_ICON_BUTTON` **requires** `.a11y_label`. |
| **Selection Controls** | `IUI_CHECKBOX`, `IUI_TOGGLE_SWITCH`, `IUI_RADIO_GROUP`, `IUI_SEGMENTED`, `IUI_SELECT` | Bind `.checked` (`bool` sig) or `.selected` / `.active` (`i32` sig). All support `Space`/`Enter` + Arrow navigation and WCAG focus rings. |
| **Sliders & Progress** | `IUI_SLIDER`, `IUI_SLIDER_V`, `IUI_PROGRESS_BAR`, `IUI_PROGRESS_RING` | Bind `.value` (`f32` sig). Pointer-captured drag + Arrow/`Home`/`End` stepping. `IUI_PROGRESS_RING` renders a 4× MSAA 2D vector arc. |
| **Text & Code** | `IUI_TEXT`, `IUI_TEXT_BIND`, `IUI_PROSE`, `IUI_TEXTFIELD`, `IUI_TEXTAREA`, `IUI_CODE_EDITOR`, `IUI_CODE_BLOCK`, `IUI_SHELL_CMD` | `IUI_PROSE` renders rich prose with clickable inline monospace code chips (`88%` optical scale via `iui_span_font_px`, pill padding + outer gap via `iui_span_pill_insets`, per-span WCAG AA contrast audit). `IUI_TEXTAREA` provides proportional multi-line soft-wrapping editing. `IUI_CODE_EDITOR` supports `.wrap = true` (soft line wrapping to editor width with line numbers on the first visual row and blank continuation gutters, zero horizontal scrollbar, and accurate syntax/caret/selection/pointer hit-testing across wrapped rows), `.compact = true` (compact IDE density using `IUI_TYPE_CODE_SM` at `0.785rem`/min `10px`, `1.38×` line height, and slim 2-digit gutter), and `.flush = true` (zero-radius transparent edge-to-edge card embedding). Use `IUI_TYPE_CODE_SM` for compact monospace code surfaces. Editors use dynamic growable UTF-8 Gap Buffer `iui_doc_t`, IME preedit, clipboard, coalesced Undo/Redo, and pluggable `iui_syntax_register_lang()` (`IUI_LANG_C11`, `IUI_LANG_JSON`, `IUI_LANG_SH`). |
| **Navigation & Chips** | `IUI_NAV_MENU`, `IUI_TABS`, `IUI_BREADCRUMBS`, `IUI_CHIP_FLOW` | `IUI_NAV_MENU` renders borderless inline tabs on wide viewports and collapses automatically to an accessible Hamburger button + frosted menu below `collapse_rem`. `IUI_TABS` drives `IUI_SWITCH`/`IUI_MATCH` cleanly. `IUI_CHIP_FLOW` flex-wraps with zero horizontal overflow. |
| **Data & Virtualization** | `IUI_KV_ROW`, `IUI_TABLE`, `IUI_SPARKLINE`, `IUI_VLIST`, `IUI_TREE`, `IUI_DND_LIST` | `IUI_VLIST` mounts only $O(\text{visible})$ row scopes (100k rows at `4.45 µs/frame`). `IUI_SPARKLINE` updates via `.version_sig` in normalized viewBox vectors. |
| **Overlays & Services** | `IUI_MODAL`, `IUI_DRAWER`, `IUI_POPOVER`, `iui_win_menu`, `iui_win_tooltips`, `iui_win_toasts`, `iui_win_palette`, `iui_win_hints`, `iui_win_inspector` | Kawase frosted backdrop blur, analytical `erf` SDF shadows, universal containment & flip-clamping inside the nearest `iui_node_is_portal_root()` ancestor (enforced by `iui_audit_window()`), modal `Tab` traps, and `Esc` dismissal hierarchy. |
| **Custom GPU Shaders** | `IUI_SHADER_CANVAS`, `iui_shader_register`, `iui_shader_canvas_set_params`, `iui_on_frame` | 4× MSAA linear `RGBA16F` custom fragment shader across Vulkan SPIR-V, WebGPU WGSL & WebGL2 (`512 B` `std140` UBO, 96 custom floats). Paint-only param updates (`0` layout passes), scope-owned display-rate pacing gated by `.animate_sig` & `prefers-reduced-motion`, sleeping at `0%` idle CPU when paused. |

---

## 2. Scope Ownership & Callback Safety Rules

1. **Allocate widget state with `iui_scope_alloc(ctx, sizeof(T))`:** Never pass pointers to stack-local structs into `.ud` callbacks or `on_mount` branches.
2. **Scope-owned event listeners:** Every `iui_node_on()` / `.on_click` callback is linked to the active `iui_scope_t` and auto-cancelled BEFORE `on_cleanup` hooks run during `iui_scope_dispose()` — structurally preventing dangling-pointer UAF on route or tab switches.
3. **Single-line ellipsis + tooltip:** Set `.overflow = IUI_TEXT_ELLIPSIS` on `IUI_TEXT` / `IUI_TEXT_BIND` whenever text sits inside a fixed-width cell or pill; Ignite UI automatically attaches a hover/focus tooltip when text is actually truncated.
4. **Never hand-roll scrollbar padding:** Enable `.scroll_y = true, .auto_gutter = true` on `IUI_BOX` or use `IUI_SCROLL` so scrollbar tracks automatically reserve right/bottom space when content overflows.
5. **Typed signal composition example:**
```c
iui_sig_i32_t tab = iui_tsig_i32(ctx, 0);
static const char *const k_tabs[] = { "Overview", "Metrics", "Logs" };
IUI_TABS(&(iui_tabs_t){ .labels = k_tabs, .count = 3u, .active = tab.sig });
IUI_SWITCH(tab.sig) {
    IUI_MATCH(0, mount_overview, s);
    IUI_MATCH(1, mount_metrics,  s);
    IUI_MATCH(2, mount_logs,     s);
}
```

---

## 3. WCAG & Keyboard Checklist Per Widget Class

- **Buttons / Icon Buttons:** Visible label or `.a11y_label`, `>= 24×24 px`, `Enter`/`Space` activation.
- **Inputs / Editors:** Suppress single-key global mnemonics while focused; keep `Esc`, `Tab`, `Ctrl+K`, and editing chords working cleanly.
- **Tables / Trees / Lists:** Wrap wide tables inside horizontal `IUI_SCROLL` on narrow viewports (`IUI_BP_XS`) so cells never clip or trigger `CHILD_OVERFLOW_X`.
- **Modals / Drawers / Popovers / Portals:** Always bind `.open` to a `bool` signal, allow `Esc` dismissal, mount overlays inside the nearest `iui_node_is_portal_root()` ancestor (never overflowing an enclosing stage such as `igni workbench`), and verify zero `FOCUS_OUT_OF_VIEW` or portal-escape issues via `igni audit`.
- **Shader Canvas (`IUI_SHADER_CANVAS`):** Mark ambient backdrops `.decorative = true` (`IUI_PE_NONE` + hidden from screen readers) and calibrate alpha so foreground text stays `>= 4.5:1` in all Dark & Light presets. Interactive canvases with `.on_click` automatically expose `IUI_A11Y_ROLE_BUTTON`, focus ring, and `Enter`/`Space` activation. Always gate `.on_frame` with `.animate_sig` (`false` when paused -> `0%` idle CPU) and rely on `iui_ctx_has_active_frame_cbs()` for automatic `prefers-reduced-motion` pausing.
