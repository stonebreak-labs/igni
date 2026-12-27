---
name: igni-craft
description: Core Igni pure-C11 workflow (igni index -> build/workbench -> check), retained signals, <igni/short.h> patterns, responsive rem layout, and WCAG 2.2 AA+.
---

# Igni Craft — Pure-C11 Quick Reference

## 1. 3-Command Agent Loop (TOON Default across All 15 Commands; `--json` Opt-In)
```bash
# 1. Orient (< 15 ms index with .h prototypes; < 3 ms batched C11 struct/enum/callback docs)
./bin/igni index <subdir>                        # + outline <file.c> / find <query>
./bin/igni doc show ig_box_t ig_popover_t ig_align_t ig_ev_fn
./bin/igni schema --compact

# 2. Build & Hot-Reload (< 1 s -O0; auto #include "..." multi-TU & recursive .h mtime)
./bin/igni build <app> [--mod | --wasm | --release]
./bin/igni workbench <app> --live                # or --detach (on_unmount/on_destroy safe)

# 3. Verify in 1 Shot (dir, bin, or .so; always writes contact_sheet.png + --strict-hygiene)
./bin/igni check <app-or-mod.so> --stress-text [--backdrop <png>] [--ref refs/<dir>]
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

## 3. Hard Hygiene & Craft Invariants (`igni lint --strict-hygiene` & `ig_audit_window`)
- **Modular split:** `<= 1,000` lines/file, `<= 220` lines/function (split via `#include "<app>_<sec>.h"` and `VIEW(ctx)` helpers; never delete features to shrink LOC).
- **Zero tick remounts:** Never wrap interactive lists, menus, canvases, or shaders in `REACTIVE_SLOT`; drive updates via signals (`IG_DIRTY_PAINT`, `0` layout passes), `SHOW`, `SWITCH`, `FOR_SLICE`, `VLIST`, or `VGRID`.
- **Single wire codepath:** Use `ig_channel_posix_connect_or_replay` / `ig_channel_attach_replay_mem` (`0` `if (demo_mode)` branches) + zero-alloc `ig_json.h` (`ig_json_parse`/`ig_json_get`/`ig_json_str`/`ig_json_arr_next`), `ACTION` (`ig_action_t`) for async mutations, `RESOURCE_VIEW` for async views, `.debounce_ms` on search `TEXTFIELD`s, and `ig_smooth.h` for `10–60 Hz` telemetry/audio streams.
- **Responsive `rem` & WCAG 2.2 AA+:** Size in `rem`/`pct`/`grow` (`ig_px(N)` only for `<= 6 px` hairlines/rings); bound every dynamic text (`.wrap = true` + optional `.max_lines = N`, or `.overflow = IG_TEXT_ELLIPSIS`); give every `ICON_BUTTON` `.a11y_label` (`>= 24x24 px` targets); use semantic tokens (`SURFACE_BASE -> CARD -> ELEVATED -> POPOVER` + `.inner_rim`, `FG_PRIMARY`/`SECONDARY`/`TERTIARY`, never `fg_muted` for text and never 4-sided `BORDER_SUBTLE` on elevated cards).
