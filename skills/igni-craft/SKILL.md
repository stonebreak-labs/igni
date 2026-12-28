---
name: igni-craft
description: Core Igni pure-C11 workflow (igni index -> build/workbench -> check), retained signals, <igni/short.h> patterns, responsive rem layout, and WCAG 2.2 AA+.
---

# Igni Craft — Pure-C11 Quick Reference

## 1. 3-Command Agent Loop (TOON Default across All 15 Commands; `--json` Opt-In)
```bash
# 1. Orient (real pure-C11 static analysis + < 3 ms batched C11 struct/enum/callback docs)
igni index <subdir>                              # project map, routes & shaders
igni index outline <file.c>                      # file TOC (types, fns, widgets)
igni index refs <sym|.field> [dir]               # semantic cross-refs (def/proto/call/callback/field_read/field_write)
igni index callers <fn> [dir] [--depth N]        # direct & callback call graph (also `callees`)
igni index signals [query] [dir]                 # reactive signal creates/reads/writes/binds
igni index includes <file|dir> [--depth N]       # transitive #include graph
igni doc short                                   # auto-generated <igni/short.h> macro & field cheat-sheet
igni doc show state-management ig_box_t ig_list_store_t ig_action_t
igni schema --compact

# 2. Build & Hot-Reload (< 1 s -O0; auto #include "..." multi-TU across -I dirs & structured TOON diagnostics)
igni build <app-or-entry.c> [--mod | --wasm | --release] [--strict] [-I <inc_dir>] [-l <lib>] [-o <out>]
igni workbench <app-or-entry.c> [-I <inc_dir>] --detach   # live hot-reload; troubleshoot via `igni ctl --cmd "..."`

# 3. Verify in 1 Shot (dir, bin, or .so; auto-discovers refs/<app>, writes contact_sheet.png + --strict-hygiene)
igni check <app-or-mod.so> --stress-text [--journey refs/<app>/journey.ctl] [--backdrop <png>] [--no-ref]
```

## 2. Canonical Retained `<igni/short.h>` Module (Mount-Once, Zero Tick Remounts)
```c
#include <igni/short.h>
#include <igni/backends/ig_channel_posix.h>

typedef struct {
    ig_sig_str_t  title;
    ig_sig_f32_t  pos;
    ig_sig_bool_t playing, pop_open;
    ig_sig_rgba_t accent;
    ig_action_t  *act_toggle;
    ig_channel_t *chan;
} player_t;

typedef struct { const char *label; ig_sig_t val_sig; } stat_chip_t;
COMPONENT(build_stat_chip, stat_chip_t, ctx, s) {
    BOX(.dir = IG_DIR_ROW, .gap = rem(0.4f), .align_y = IG_CENTER, .wrap = true) {
        TEXT(s->label ? s->label : "Stat", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
        BADGE(.label_sig = s->val_sig, .tone = IG_TONE_ACCENT);
    }
}
#define STAT_CHIP(...) CALL_COMPONENT(build_stat_chip, stat_chip_t, __VA_ARGS__)

static void mount_toolbar(ig_ctx_t *ctx, player_t *p) {
    VIEW(ctx) {
        BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .gap = rem(0.5f), .align_y = IG_CENTER,
            .pad = pad_xy_rem(0.75f, 0.5f), .accent_sig = p->accent.sig,
            .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.75f, .inner_rim = 0.145f, .elev = IG_ELEV_1) {
            ICON_BUTTON(.icon = IG_ICON_PLAY, .a11y_label = "Play or pause",
                        .variant = IG_BTN_SOLID, .shape = IG_BTN_CIRCLE, .action = p->act_toggle);
            BOX(.w = grow(1.0f), .min_w = px(0.0f)) {
                TEXT_BIND(p->title.sig, .role = IG_TYPE_BODY, .weight = IG_WEIGHT_MEDIUM,
                          .overflow = IG_TEXT_ELLIPSIS);
            }
            SLIDER(.value = p->pos.sig, .variant = IG_SLIDER_SLIM, .w = rem(8.0f),
                   .a11y_label = "Track position");
        }
    }
}

static void on_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {
    (void)ud;
    player_t *p = STATE(ctx, player_t); /* ig_scope_calloc: auto-freed with scope */
    p->title    = ig_tsig_str(ctx, "Stonebreak Session");
    p->pos      = ig_tsig_f32(ctx, 0.35f);
    p->playing  = ig_tsig_bool(ctx, false);
    p->pop_open = ig_tsig_bool(ctx, false);
    p->accent   = ig_tsig_rgba(ctx, (ig_rgba_t){0});
    MOUNT_WIN(ctx, win) {
        COL(.fill = true, .pad = pad_rem(1.0f), .gap = rem(0.75f), .bg_tok = IG_TOK_SURFACE_BASE) {
            mount_toolbar(ctx, p);
        }
    }
}
```

## 3. SolidJS State Management Laws (Consult `igni doc show state-management` Before Coding)
Never invent custom state adapters, shadow caches, or hand-rolled vector icon painters when Igni ships them natively:
- **Signals ARE the state (`0` mirror structs):** Store reactive values directly in `SIG_BOOL`/`SIG_I32`/`SIG_F32`/`SIG_STR`/`SIG_RGBA` and write incoming JSON straight into them inside `BATCH(ctx)` via `ig_sig_sync_{str,bool,i32,f32}(ctx, sig, &json, "key", action_lease)`. Never build a monolithic `sync_signals()` mirror adapter (`igni lint` flags `SYNC_ADAPTER_MONOLITH`).
- **1-line derived memos & 70 built-in icons:** Express active icons, row highlights, and booleans with `MEMO_SELECT_I32`, `MEMO_EQ_SIG_STR`, `MEMO_NOT`, `MEMO_AND`, `MEMO_OR` + paired built-in icons (`IG_ICON_HEART`/`HEART_FILL`, `IG_ICON_PIN`/`PIN_FILL`, `IG_ICON_THUMB_UP`/`UP_FILL`, `IG_ICON_THUMB_DOWN`/`DOWN_FILL`, `IG_ICON_STAR`/`STAR_FILL`; `igni lint` flags `CUSTOM_VEC_FOR_BUILTIN_ICON`). Pass `IG_SIG(s)` wherever an untyped `ig_sig_t` is needed.
- **Keyed collections (`ig_list_store_t` + `FOR_STORE`) & declarative async `IMAGE`:** Reconcile daemon/API arrays directly via `ig_list_store_reconcile` / `ig_list_store_reconcile_json` and bind fields lazily with `ig_store_row_{str,bool,i32,f32}` (`0` row remounts on edit/reorder). Bind remote/local thumbnails declaratively via `IMAGE(0u, .url_sig = ..., .placeholder_skeleton = true, .fallback_icon = ..., .accent_out_sig = ...)` instead of hand-rolling `art_cache[]` or calling `ig_image_load_url_async` inside transient scopes (`ASYNC_LOAD_IN_TRANSIENT_SCOPE`).
- **Lease-guarded optimistic actions:** Use `ig_action_t` with `.reconcile` / `.timeout_ms` + `ig_action_clear_lease()` on entity switches; action toasts automatically resolve to the triggering node's nearest `.portal_root`. Share stores via `PROVIDE` / `USE_CTX`.

## 4. Hard Hygiene & Craft Invariants (`igni lint --strict-hygiene` & `ig_audit_window`)
- **Modular split:** `<= 1,000` lines/file, `<= 220` lines/function (split via `#include "<app>_<sec>.h"` and `VIEW(ctx)` helpers; never delete features to shrink LOC).
- **Zero tick remounts & zero perf smells:** Never wrap interactive lists, menus, canvases, or shaders in `REACTIVE_SLOT`; drive updates via signals (`IG_DIRTY_PAINT`, `0` layout passes), `SHOW`, `SWITCH`, `FOR_STORE`, `FOR_SLICE`, `VLIST`, or `VGRID`. `igni lint` statically flags `SIGNAL_EFFECT_CYCLE`, `TICK_OR_FRAME_REMOUNT`, `ALLOC_IN_HOT_CALLBACK`, `OPAQUE_HOVER_ALPHA_MISMATCH`, `SYNC_ADAPTER_MONOLITH`, `ASYNC_LOAD_IN_TRANSIENT_SCOPE`, and `CUSTOM_VEC_FOR_BUILTIN_ICON`; `igni check` / `igni audit --dynamic-gate` catches `INFINITE_EFFECT_LOOP`, `IDLE_WAKEUP_STORM`, `HOVER_THRASH`, `HOVER_FLASH_DEFECT`, `SCROLL_LAYOUT_THRASH`, and `TAB_SWITCH_THRASH` automatically.
- **Single wire codepath & non-blocking UI thread:** Use `ig_channel_posix_connect_or_replay` / `ig_channel_attach_replay_mem` (`0` `if (demo_mode)` branches) + zero-alloc `ig_json.h`, `ACTION` (`ig_action_t`) for async mutations, `RESOURCE_VIEW` for async views, `.debounce_ms` on search `TEXTFIELD`s, `ig_smooth.h` for `10–60 Hz` streams, and `ig_ev_key_char(ev)` / `ig_ev_wheel_delta(ev)` for portable input. Never call synchronous `popen()`/`system()` on the UI thread (`SYNC_IO_UI_THREAD`), and always load blurred `IMAGE`s (`blur_px > 0`) with `IG_IMAGE_MIPMAP` (`IMAGE_BLUR_NO_MIPMAP`).
- **Responsive `rem` & WCAG 2.2 AA+:** Size in `rem`/`pct`/`grow` (`ig_px(N)` only for `<= 6 px` hairlines/rings); bound every dynamic text (`.wrap = true`, `.overflow = IG_TEXT_ELLIPSIS`, or `.tabular_nums = true` for fixed counters); give every `ICON_BUTTON` `.a11y_label` (`>= 24x24 px` targets); use semantic tokens (`SURFACE_BASE -> CARD -> ELEVATED -> POPOVER` + `.inner_rim`, `FG_PRIMARY`/`SECONDARY`/`TERTIARY`, never `fg_muted` for text and never 4-sided `BORDER_SUBTLE` on elevated cards).

## 5. Tactile Native UX Craft (What Separates Great Native Apps from Flat Prototypes)
Design every interactive surface deliberately — use Igni's declarative 1-field primitives instead of rolling brittle callbacks:
- **Zero-flicker opaque cards & micro-motion:** Pair opaque cards (`.bg_tok = IG_TOK_SURFACE_CARD`) with `.hover_bg_tok = IG_TOK_SURFACE_CARD_HOVER` (never translucent `IG_TOK_SURFACE_HOVER`), plus subtle GPU `.hover_lift_px = 1.5f..2.0f` and `.press_scale = 0.985f` (`0` layout passes, premultiplied alpha interpolation).
- **Alive async states & instant tab switches:** Use `IG_SKELETON` (world-space GPU diagonal `IG_BG_SHIMMER`, calm-motion safe) + `RESOURCE_VIEW(.transition = IG_TRANS_FADE_UP)` (built-in 2px hairline refresh bar during `REFRESHING`) + keyed SWR `ig_resource_desc_t.cache_cap` so revisiting tabs swaps in `0 ms` while uncached keys immediately show shimmer skeletons instead of freezing on stale UI. Thumbnails loaded via `ig_image_load_url_async` hit the built-in decoded RGBA LRU automatically.
- **Declarative transitions & layer unwinding:** Add `.enter_trans = IG_TRANS_FADE_UP` (or `FADE` / `SCALE_FADE`) on drawers, cards, and modals; register `ig_on_escape(ctx, win, fn, ud)` (scope-owned LIFO unwind that runs before `POPOVER`/`MODAL` closes and auto-cleans on unmount); use `.stop_click_propagation = true` on row buttons and `.on_wheel_step` for notched/touchpad volume/scrub controls.
- **Quiet button hierarchy & wide-screen progressive disclosure:** Reserve solid accent buttons (`IG_BTN_SOLID`) for the primary CTA (e.g. Play/Pause, Submit). Keep secondary toggles (Like, Pin, Radio, More) flat ghost icon buttons (`IG_BTN_GHOST`, `.flat = true`) that show a crisp active color/filled silhouette when toggled on. On compact viewports, keep rows clean with right-click menus and a `⋯` affordance; on wide desktop layouts (`>= 44rem`), promote high-frequency row actions inline so desktop users never have to hunt in context menus.
