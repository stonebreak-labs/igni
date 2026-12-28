/*
 * tools/igni_blueprints.h — Metadata & Registry for Igni v0.5.0 Production App Blueprints
 *
 * Included by tools/gen_doc_blob.c so all 5 blueprints are compressed ONCE into
 * build/igni_doc_blob_z.h (RFC 1951 DEFLATE) and shared by both:
 *   - `igni doc list` / `igni doc show blueprint/<name>`
 *   - `igni init <dir> --blueprint <name>`
 */
#ifndef IGNI_BLUEPRINTS_H
#define IGNI_BLUEPRINTS_H

#include "igni_bp_ide.h"
#include "igni_bp_media.h"
#include "igni_bp_popout.h"
#include "igni_bp_saas.h"
#include "igni_bp_ai.h"

typedef struct {
    const char *slug;           /* "blueprint/<name>" */
    const char *name;           /* "<name>" */
    const char *default_app;    /* clean C identifier when expanding @APP@ in `igni doc show` */
    const char *title;
    const char *subtitle;
    const char *badge;
    const char *architecture;
    const char *responsive;
    const char *idioms;
    const char *main_src;
    const char *extra_path;     /* optional companion file path, e.g. "shaders/backdrop.frag" */
    const char *extra_src;      /* optional companion file contents */
} igni_blueprint_def_t;

#define IGNI_BLUEPRINT_COUNT 5u

static const igni_blueprint_def_t k_igni_blueprints[IGNI_BLUEPRINT_COUNT] = {
    {
        .slug         = "blueprint/ide-inspector",
        .name         = "ide-inspector",
        .default_app  = "ide_inspector",
        .title        = "IDE & DevTools Inspector Blueprint",
        .subtitle     = "Multi-pane workspace with MENU_BAR, SPLIT_PANE, LIST_ITEM + INLINE_EDIT sidebar, CODE_EDITOR / CANVAS_2D stage, and unified ig_keymap_t.",
        .badge        = "Blueprint",
        .architecture = "Mounts a retained multi-pane workspace once inside MOUNT_WIN(ctx, win) with zero per-tick tree rebuilds. A single scope-owned ig_keymap_t declares Ctrl+B, Ctrl+N, Ctrl+D, and Ctrl+K once and projects them into hotkeys, icon-button tooltips (ig_keymap_format_tooltip), and the Ctrl+K Command Palette (ig_keymap_sync_palette).",
        .responsive   = "Uses FROM_BP(IG_BP_MD) for a resizable SPLIT_PANE on desktop/tablet viewports and UNTIL_BP(IG_BP_SM) for a scrollable stacked workspace on narrow 310px XS tiles. Dynamic status and filenames are bounded with IG_TEXT_ELLIPSIS and ig_tsig_fmt.",
        .idioms       = "<igni/short.h>, STATE/MOUNT_WIN/APP_MAIN, MENU_BAR, SPLIT_PANE, LIST_ITEM, INLINE_EDIT, CODE_EDITOR, CANVAS_2D + ig_viewport_2d_t, ig_keymap_t, ig_tsig_fmt, stepped SURFACE_BASE -> CARD -> ELEVATED + .inner_rim.",
        .main_src     = k_bp_ide_src,
        .extra_path   = "",
        .extra_src    = "",
    },
    {
        .slug         = "blueprint/media-shader",
        .name         = "media-shader",
        .default_app  = "media_shader",
        .title        = "Media Player & GLSL 450 Shader Backdrop Blueprint",
        .subtitle     = "Single-source GLSL 450 SHADER_CANVAS smoothed by ig_smooth.h (monotonic phase & energy), optimistic ACTION favorites, circular transport controls, IG_SLIDER_SLIM seek/volume, and DRAWER queue.",
        .badge        = "Blueprint",
        .architecture = "Pairs a single-source shaders/backdrop.frag (auto-compiled by `igni build` to SPIR-V, WGSL, and WebGL2) with a Stonebreak Core player card. Playback energy and wave phase run through `ig_smooth_val_t` and `ig_phase_accum_t` (`ig_smooth.h`), while icons/tones derive via 1-line `MEMO_SELECT_I32` combinators and the queue reconciles in place via `ig_list_store_t` + `FOR_STORE` (zero remounts or manual selection arrays). Favorite toggles bind a scope-owned `ACTION` (`ig_action_t`) with optimistic state, rollback, and portal-aware toast.",
        .responsive   = "Centered rem(34.0f) elevated card inside a scrollable SURFACE_BASE stage wraps transport and volume controls cleanly down to 310px XS viewports. The slide-over DRAWER play queue uses FOR_STORE + LIST_ITEM with .trailing_on_hover = true and distinct per-track a11y labels.",
        .idioms       = "<igni/short.h>, SHADER_CANVAS + shaders/backdrop.frag, ig_smooth.h, MEMO_SELECT_I32 / MEMO_EQ_SIG_I32, ig_list_store_t + FOR_STORE, ACTION (.action optimistic mutation), .animate_sig 0%-idle gating, IG_BTN_CIRCLE ICON_BUTTON (.flat + IG_ICON_HEART_FILL), IG_SLIDER_SLIM + .buffered_sig, DRAWER + LIST_ITEM, ig_psig_f32.",
        .main_src     = k_bp_media_src,
        .extra_path   = "shaders/backdrop.frag",
        .extra_src    = k_bp_media_frag,
    },
    {
        .slug         = "blueprint/utility-popout",
        .name         = "utility-popout",
        .default_app  = "utility_popout",
        .title        = "Compact Desktop Bar Popout & Control Panel Blueprint",
        .subtitle     = "320-420px responsive XS/SM control panel wired to one ig_channel_t recorded-trace RPC channel, optimistic ACTION presets, deduplicated ig_toast_push_keyed, ig_psig_* toggles, POPOVER, and Ctrl+K palette.",
        .badge        = "Blueprint",
        .architecture = "Engineered for snug desktop bar popouts and fit_content_h layer-shell surfaces. Connects through one production `ig_channel_t` (`ig_channel_attach_replay_mem`, zero `demo_mode` branches) so preset mutations run via `ACTION` + `ig_channel_request` and daemon notifications deduplicate cleanly via `ig_toast_push_keyed` across popout remounts. User preferences bind to 1-line `ig_psig_*` signals.",
        .responsive   = "Fits 310px-420px compact popouts without horizontal overflow and caps gracefully at max_w = rem(25.0f) on wide desktop displays with auto_gutter vertical scrolling.",
        .idioms       = "<igni/short.h>, ig_channel_t + ig_channel_attach_replay_mem, ACTION (.action RPC), ig_toast_push_keyed, ig_psig_bool/ig_psig_f32, SEGMENTED + SWITCH/MATCH, TOGGLE_SWITCH, IG_SLIDER_SLIM, LIST_ITEM, POPOVER, ig_keymap_t.",
        .main_src     = k_bp_popout_src,
        .extra_path   = "",
        .extra_src    = "",
    },
    {
        .slug         = "blueprint/data-saas",
        .name         = "data-saas",
        .default_app  = "data_saas",
        .title        = "Reactive Operations & Data Grid Dashboard Blueprint",
        .subtitle     = "KPI metric cards with SPARKLINE & CHART, debounced TEXTFIELD (.debounce_ms) + COMBOBOX filtering, declarative RESOURCE_VIEW over virtualized DATA_GRID, single-flight ACTION refresh, and detail DRAWER.",
        .badge        = "Blueprint",
        .architecture = "Combines transport-agnostic `ig_resource_t` + `RESOURCE_VIEW` (handling skeletons, empty states, retryable error alerts, and flicker-free Ready swaps automatically) with an O(visible) virtualized `DATA_GRID`, `ig_selection_t`, debounced search `TEXTFIELD` (`.debounce_ms`), and a single-flight `ACTION` refresh button.",
        .responsive   = "Auto-fit CSS Grid (repeat(auto-fit, minmax(13rem, 1fr))) stacks KPI cards cleanly on XS/SM tiles while wrapping filter controls and presenting row details inside an accessible slide-over DRAWER.",
        .idioms       = "<igni/short.h>, RESOURCE_VIEW + ig_resource_t, ACTION (.action), TEXTFIELD (.debounce_ms) + COMBOBOX, DATA_GRID + ig_selection_t, GRID auto-fit, KV_ROW, SPARKLINE, CHART, ALERT, DRAWER, ig_tsig_fmt.",
        .main_src     = k_bp_saas_src,
        .extra_path   = "",
        .extra_src    = "",
    },
    {
        .slug         = "blueprint/ai-workstation",
        .name         = "ai-workstation",
        .default_app  = "ai_workstation",
        .title        = "Streaming AI Agent & Tool-Call Workstation Blueprint",
        .subtitle     = "Scope-owned ig_agent_t with offline simulated SSE + tool execution, CHAT_THREAD with quick-prompt chips, expandable TOOL_STEP C11 code drawers, and fixed-height CHAT_COMPOSER.",
        .badge        = "Blueprint",
        .architecture = "Runs a complete transport-agnostic ig_agent_t streaming loop out of the box using scope-owned ig_timer_every feeding deterministic OpenAI SSE chunks into ig_agent_feed_sse and dispatching a pure-C11 emit_c11 tool via ig_agent_tool_finish. Cancelling or unmounting disposes the timer cleanly with 0% idle CPU and zero leaks.",
        .responsive   = "Fills any viewport from 310px narrow tiles to wide desktop screens with a stepped SURFACE_CARD chat viewport, fixed-height Send/Stop CHAT_COMPOSER footer (0px vertical jitter + live tok/s readout), and an inspectable TOOL_STEP drawer.",
        .idioms       = "<igni/short.h>, ig_agent_t + ig_agent_feed_sse + ig_agent_tool_finish, CHAT_THREAD with quick-prompt chips, expandable TOOL_STEP C11 code drawers, CHAT_COMPOSER, scope-owned ig_timer_every + ig_on_cleanup.",
        .main_src     = k_bp_ai_src,
        .extra_path   = "",
        .extra_src    = "",
    },
};

#endif /* IGNI_BLUEPRINTS_H */
