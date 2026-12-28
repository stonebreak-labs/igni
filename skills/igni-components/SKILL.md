---
name: igni-components
description: Catalog and C11 call patterns for all 66 retained Igni components, 70 built-in icons, keyed list stores, declarative URL images, custom COMPONENT/CONTAINER builders, and window overlay services.
---

# Igni Components — 66 Retained Pure-C11 Widgets & 70 Built-In Icons

Query exact C11 struct fields, enums & callbacks offline in `< 3 ms` (batched TOON default; `--json` opt-in):
```bash
./bin/igni doc short
./bin/igni doc show ig_box_t ig_popover_t ig_hover_card_t
./bin/igni schema --component <query>
```

## 1. All 66 Retained Components (`<igni/igni.h>` / `<igni/short.h>` Drop `IG_`)

| Category | Macros | Key Bindings & Props |
| :--- | :--- | :--- |
| **Layout** | `IG_BOX`, `IG_ROW`, `IG_COL`, `IG_GRID`, `IG_SCROLL`, `IG_CARD`, `IG_ACCORDION`, `IG_SPLIT_PANE` | Flattened `BOX` (`.dir`, `.pad`, `.gap`, `.w`, `.h`, `.pos`, `.inset`, `.bg_tok`, `.radius_rem`, `.inner_rim`, `.elev`, `.backdrop_blur`, `.accent_sig`, `.interactive`, `.hover_bg_tok` — use `IG_TOK_SURFACE_CARD_HOVER` on opaque cards, `.hover_lift_px`, `.press_scale`, `.enter_trans`, `.active_sig`, `.on_click`, `.on_wheel_step`, `.stop_click_propagation`, `.menu_items`, `.show_on_parent_hover` with `IG_PE_NONE` while hidden, `.portal_root`); `ROW`/`COL` also accept `.z_index` & `.pointer_events`. `GRID(.cols = "repeat(auto-fit, minmax(14rem, 1fr))")`. |
| **Actions** | `IG_BUTTON`, `IG_ICON_BUTTON`, `IG_BADGE`, `IG_ACTION` | `.action` + `.action_arg` (`ig_action_t`), `.shape = IG_BTN_CIRCLE`, `.variant` (`SURFACE`/`SOLID`/`TINTED`/`OUTLINE`/`GHOST`/`DANGER`), `.tone` (`IG_TONE_ACCENT` on `SOLID` for accent fill), `.stop_click_propagation` (clean row action buttons), elevation depth (tactile `IG_ELEV_1` + top rim/sheen by default; `.flat = true` for zero-elevation flat hairline/ghost toggles in dense toolbars/rows), `.a11y_label` (mandatory on `ICON_BUTTON`, auto-tooltip), `.on_paint_vec`. |
| **Selection** | `IG_CHECKBOX`, `IG_TOGGLE_SWITCH`, `IG_RADIO_GROUP`, `IG_SEGMENTED`, `IG_SELECT` | `.checked` (`bool` sig; `TOGGLE` with `NULL` label renders a compact track-only switch) or `.selected` / `.active` (`i32` sig). |
| **Range** | `IG_SLIDER`, `IG_SLIDER_V`, `IG_PROGRESS_BAR`, `IG_PROGRESS_RING` | `.value` (`f32` sig), `.buffered_sig`, `.variant = IG_SLIDER_SLIM`, `.on_input` (scrub) vs `.on_commit` (release). |
| **Text & Code** | `IG_TEXT`, `IG_TEXT_BIND`, `IG_PROSE`, `IG_ARC_TEXT`, `IG_TEXTFIELD`, `IG_TEXTAREA`, `IG_INLINE_EDIT`, `IG_CODE_EDITOR`, `IG_CODE_BLOCK`, `IG_SHELL_CMD` | `.wrap = true`, `.max_lines`, `.overflow = IG_TEXT_ELLIPSIS`, `.tabular_nums`, `.weight`; `TEXTFIELD(.value_sig = ..., .debounce_ms = 220, .on_change = ...)`; `ig_doc_t` gap-buffer editors + Wayland IME. |
| **Navigation** | `IG_ROUTER`, `IG_NAV_MENU`, `IG_TABS`, `IG_BREADCRUMBS`, `IG_CHIP_FLOW`, `IG_MENU_BAR` | `ROUTER` auto-splits lazy `chunks/<name>.c` on `igni build --wasm`; `TABS(.labels, .count, .active)`. |
| **Data & Async** | `IG_KV_ROW`, `IG_TABLE`, `IG_DATA_GRID`, `IG_SPARKLINE`, `IG_FOR_STORE`, `IG_STORE_AT`, `IG_ROW_AT`, `IG_SIG`, `IG_VLIST`, `IG_VGRID`, `IG_LIST_ITEM`, `IG_TREE`, `IG_DND_LIST`, `IG_SKELETON`, `IG_SPINNER`, `IG_ALERT`, `IG_EMPTY_STATE`, `IG_RESOURCE_VIEW` | `FOR_STORE(store, mount_row, ud)` + `ig_list_store_t` (`reconcile_json` + lazy `ig_store_row_*`, `IG_STORE_AT`/`IG_ROW_AT`, `IG_SIG` unwrap, `0` row remounts); `RESOURCE_VIEW(.resource = r, .mount_ready = fn, .transition = IG_TRANS_FADE_UP, .ud = s)` (+ built-in 2px hairline shimmer bar during `REFRESHING`); keyed SWR `ig_resource_desc_t.cache_cap` / `.revalidate_on_hit` (`0 ms` tab switches); `IG_SKELETON` (world-space GPU `IG_BG_SHIMMER` across VK/WGSL/WebGL2); `LIST_ITEM` (leading/title/subtitle/trailing hover actions/selection/context menu); `O(visible)` 100k `VLIST` / `VGRID` / `DATA_GRID`; 64-bit keyed `DND_LIST`. |
| **Forms** | `IG_FORM_FIELD`, `IG_COMBOBOX`, `IG_NUMBER_INPUT`, `IG_DATE_PICKER`, `IG_COLOR_PICKER` | Bound labels + inline `error_sig`, chip combobox, drag-scrub numeric input, pure-C11 date & HSV color pickers. |
| **Media & 2D** | `IG_IMAGE`, `IG_AVATAR`, `IG_CANVAS_2D`, `IG_CHART` | `IMAGE(tex, .fit = IG_FIT_COVER, .radius_rem = ..., .blur_px = ...)` (load with `IG_IMAGE_MIPMAP` whenever `blur_px > 0`), or declarative `IMAGE(0u, .url_sig = ..., .placeholder_skeleton = true, .fallback_icon = ..., .accent_out_sig = ...)` (built-in 128-slot context texture LRU, `0` manual caches), `ig_node_set_image_fx` bloom, immediate `CANVAS_2D` (`ig_painter_t` + `ig_viewport_2d_t`). |
| **Overlays** | `IG_MODAL`, `IG_DRAWER`, `IG_POPOVER`, `IG_HOVER_CARD` | `POPOVER(.anchor = n, .align = IG_CENTER, .w = rem(22.75f), .open = sig, .frosted = true)` (expand-first, scroll-only-at-edge, optional `.frameless = true` or Tier-2 `.frosted = true` crystal glass); `HOVER_CARD(.anchor = n, .align = IG_CENTER, .delay_ms = 420, .frosted = true, .suppress_sig = sig)`; window services: `ig_win_keymap`, `ig_win_menu`, `ig_win_toasts`, `ig_win_palette` (`_peek`), `ig_win_hints` (`_peek`: prefix-free home-row-outward 1-letter primary hints + non-occluding micro-keycaps), `ig_win_inspector`, `ig_win_find` (`_peek`); multi-app/popover-scoped `ig_palette_create`/`ig_hints_create` auto-route `Ctrl+K`/`:`/`Ctrl+J`/`f` to the active visible `.portal_root`. |
| **Shaders** | `IG_SHADER_CANVAS`, `IG_SHADER_PLAYGROUND`, `IG_SHADER_PLAYGROUND_EDITOR` | Single-source GLSL 450 (`512 B` UBO + `u_image`/`u_image_b`), `.animate_sig` (`0%` idle CPU when paused). |
| **AI & Agent** | `IG_CHAT_THREAD`, `IG_TOOL_STEP`, `IG_CHAT_COMPOSER` | Scope-owned `ig_agent_t` streaming SSE/NDJSON + bottom-pinned thread + live tool drawers (`0 B` when unused). |

## 2. Custom Widgets & Slotted Containers (`-std=c11 -Wpedantic` Clean)
```c
typedef struct { const char *title; } section_t;
CONTAINER(build_section, section_t, ctx, s) {
    ig_node_t slot = IG_NODE_NULL;
    CARD(.title = s->title ? s->title : "Section", .elev = IG_ELEV_1) {
        slot = ig_build_col(ctx, &(ig_col_t){ .w = pct(100.0f), .gap = rem(0.5f) });
    }
    return slot;
}
#define SECTION(...) CALL_CONTAINER(build_section, section_t, __VA_ARGS__)
```
Attach cross-cutting behavior to any returned `ig_node_t` via `ig_node_set_tooltip`, `ig_node_set_menu`, `ig_node_on_click`, `ig_node_on_right_click`, `ig_node_set_hover_reveal`, `ig_node_enter`, `ig_on_escape` (scope-owned LIFO Escape unwind before overlays close), and `ig_node_set_accent`.
