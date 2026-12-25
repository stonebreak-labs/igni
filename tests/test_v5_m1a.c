/*
 * tests/test_v5_m1a.c — Pure ISO C11 Test Suite for Igni v0.5.0-M1A
 *
 * Verifies:
 *   1. Item 11: ig_sig_fmt / ig_sig_vfmt / ig_tsig_fmt (<256 B stack, >256 B heap, 0-wakeup short-circuit)
 *   2. Item 3a: ig_keymap_t & ig_win_keymap (chord parsing, modifier matching, text-input bare-key
 *               suppression, sync_palette, format_tooltip, build_menu, scope auto-cleanup)
 *   3. Item 12: ig_selection_t (single, Ctrl-toggle, Shift-range fwd/bwd, Ctrl+A, Esc, Up/Down/Shift+Down)
 *               & IG_FOR_SLICE / FOR_SLICE (0 sibling scope disposal on insert/remove/reorder)
 *   4. Item 13: IG_VGRID / VGRID (100,000 items, <= 80 mounted scopes, 320px->1280px responsive columns,
 *               2D arrow/Home/End/Page navigation + scroll-into-view, < 25 us/frame scroll budget)
 *   5. Item 14: ig_psig_bool/i32/f32/str (0 mount flushes, 0 unchanged flushes, roundtrip across
 *               two ig_prefs_open lifecycles, 0 leaks under ASan+LSan)
 */
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define IG_SHORT_NAMES
#include <igni/igni.h>

static int g_checks = 0;
static int g_fails  = 0;

#define CHECK(cond, msg) do { \
    g_checks++; \
    if (!(cond)) { \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
        g_fails++; \
    } \
} while (0)

static double now_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e6 + (double)ts.tv_nsec * 1e-3;
}

/* ==================== 1. Formatted Signals (Item 11) ==================== */

static void fmt_obs_effect(ig_ctx_t *ctx, void *ud) {
    int *hits = (int *)ud;
    (void)ctx;
    (*hits)++;
}

typedef struct {
    ig_sig_str_t sig;
    int          hits;
} fmt_watch_t;

static void fmt_watch_effect(ig_ctx_t *ctx, void *ud) {
    fmt_watch_t *w = (fmt_watch_t *)ud;
    (void)ig_get(ctx, w->sig);
    w->hits++;
}

static bool call_vfmt_helper(ig_ctx_t *ctx, ig_sig_t sig, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    bool changed = ig_sig_vfmt(ctx, sig, fmt, ap);
    va_end(ap);
    return changed;
}

static void test_formatted_signals(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "Fmt", 640.0f, 480.0f, 1.0f);
    CHECK(ctx != NULL && !ig_win_is_null(win), "fmt: ctx & win created");

    fmt_watch_t w = { ig_tsig_str(ctx, "init"), 0 };
    ig_effect_create(ctx, fmt_watch_effect, &w);
    CHECK(w.hits == 1, "fmt: initial observer run == 1");

    ig_node_t lbl = IG_NODE_NULL;
    MOUNT_WIN(ctx, win) {
        lbl = TEXT_BIND(w.sig.sig, .overflow = IG_TEXT_ELLIPSIS);
    }
    ig_layout_solve(ctx, win);
    CHECK(!ig_node_is_null(lbl), "fmt: bound text node mounted");

    /* Stack path (< 256 B) */
    bool c1 = ig_tsig_fmt(ctx, w.sig, "FPS %d (%.1f ms)", 144, 6.9);
    CHECK(c1, "fmt: stack format reports changed");
    CHECK(strcmp(ig_get(ctx, w.sig), "FPS 144 (6.9 ms)") == 0, "fmt: stack formatted value");
    CHECK(w.hits == 2, "fmt: observer fired once on change");

    /* Equality short-circuit: identical formatted output -> 0 wakeups & 0 dirty flags */
    ig_layout_solve(ctx, win);
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    ig_render_plan_compile(ctx, win, &plan, true);
    uint8_t mask_before = ig_node_dirty_mask(ctx, lbl);
    CHECK((mask_before & (IG_DIRTY_LAYOUT | IG_DIRTY_PAINT)) == 0u,
          "fmt: layout/paint clean before unchanged format");
    uint32_t dirty_before = ig_layout_pass_count(ctx);
    bool c2 = ig_tsig_fmt(ctx, w.sig, "FPS %d (%.1f ms)", 144, 6.9);
    CHECK(!c2, "fmt: identical format returns false");
    CHECK(w.hits == 2, "fmt: identical format triggers 0 observer wakeups");
    CHECK(ig_node_dirty_mask(ctx, lbl) == mask_before &&
          (ig_node_dirty_mask(ctx, lbl) & (IG_DIRTY_LAYOUT | IG_DIRTY_PAINT)) == 0u,
          "fmt: identical format leaves 0 node dirty flags");
    CHECK(!ig_render_plan_compile(ctx, win, &plan, false),
          "fmt: identical format triggers 0 window redraw");
    CHECK(ig_layout_pass_count(ctx) == dirty_before, "fmt: 0 layout passes");
    ig_render_plan_free(&plan);

    /* Large heap fallback path (> 256 B) */
    char chunk[320];
    memset(chunk, 'A', sizeof(chunk) - 1u);
    chunk[sizeof(chunk) - 1u] = '\0';
    bool c3 = ig_sig_fmt(ctx, w.sig.sig, "HEAD:%s:%d:TAIL", chunk, 42);
    CHECK(c3, "fmt: >256 B format reports changed");
    const char *got = ig_get(ctx, w.sig);
    CHECK(strlen(got) == 5u + 319u + 8u, "fmt: >256 B full untruncated length");
    CHECK(strncmp(got, "HEAD:AAAA", 9u) == 0, "fmt: >256 B prefix intact");
    CHECK(strcmp(got + strlen(got) - 7u, "42:TAIL") == 0, "fmt: >256 B suffix intact");
    CHECK(w.hits == 3, "fmt: observer fired once on large change");

    /* Large heap path equality short-circuit */
    bool c4 = call_vfmt_helper(ctx, w.sig.sig, "HEAD:%s:%d:TAIL", chunk, 42);
    CHECK(!c4, "fmt: >256 B identical vfmt returns false");
    CHECK(w.hits == 3, "fmt: >256 B identical vfmt triggers 0 observer wakeups");

    (void)fmt_obs_effect;
    ig_ctx_destroy(ctx);
}

/* ==================== 2. Scoped Keymap Registry (Item 3a) ==================== */

typedef struct {
    int      calls;
    uint32_t last_id;
} km_log_t;

static void km_on_exec(ig_ctx_t *ctx, uint32_t id, void *ud) {
    (void)ctx;
    km_log_t *log = (km_log_t *)ud;
    log->calls++;
    log->last_id = id;
}

static void test_keymap_registry(void) {
    /* Pure chord parsing checks */
    uint32_t k = 0u, m = 0u;
    CHECK(ig_keymap_parse_chord("Ctrl+S", &k, &m) && k == IG_KEY_CHAR + 's' && m == IG_MOD_CTRL,
          "km: parse Ctrl+S");
    CHECK(ig_keymap_parse_chord("Ctrl+Shift+P", &k, &m) && k == IG_KEY_CHAR + 'p' &&
          m == (IG_MOD_CTRL | IG_MOD_SHIFT), "km: parse Ctrl+Shift+P");
    CHECK(ig_keymap_parse_chord("Alt+Up", &k, &m) && k == IG_KEY_UP && m == IG_MOD_ALT,
          "km: parse Alt+Up");
    CHECK(ig_keymap_parse_chord("Cmd+Delete", &k, &m) && k == IG_KEY_DELETE && m == IG_MOD_SUPER,
          "km: parse Cmd+Delete");
    CHECK(ig_keymap_parse_chord("F2", &k, &m) && k == IG_KEY_F2 && m == 0u, "km: parse F2");
    CHECK(ig_keymap_parse_chord("F3", &k, &m) && k == IG_KEY_F3 && m == 0u, "km: parse F3");
    CHECK(ig_keymap_parse_chord("W", &k, &m) && k == IG_KEY_CHAR + 'w' && m == 0u, "km: parse W");
    CHECK(ig_keymap_parse_chord("?", &k, &m) && k == IG_KEY_CHAR + '?' && m == 0u, "km: parse ?");
    CHECK(ig_keymap_parse_chord("Ctrl+Plus", &k, &m) && k == IG_KEY_PLUS && m == IG_MOD_CTRL,
          "km: parse Ctrl+Plus");
    CHECK(ig_keymap_parse_chord("Ctrl++", &k, &m) && k == IG_KEY_PLUS && m == IG_MOD_CTRL,
          "km: parse Ctrl++");
    CHECK(!ig_keymap_parse_chord("", &k, &m), "km: empty chord rejected");

    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "Keymap", 800.0f, 600.0f, 1.0f);

    ig_node_t tf = IG_NODE_NULL;
    ig_sig_str_t tf_val = ig_tsig_str(ctx, "");
    MOUNT_WIN(ctx, win) {
        tf = TEXTFIELD(.value_sig = tf_val.sig, .a11y_label = "Search");
    }
    ig_layout_solve(ctx, win);

    /* Lazy window service singleton */
    ig_keymap_t *wkm = ig_win_keymap(ctx, win);
    CHECK(wkm != NULL && ig_win_keymap(ctx, win) == wkm, "km: ig_win_keymap singleton");

    /* Scope-owned keymap lifecycle */
    km_log_t log = { 0, 0u };
    ig_sig_bool_t save_disabled = ig_tsig_bool(ctx, false);
    ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, sc);
    ig_keymap_t *km = ig_keymap_create(ctx, win);
    CHECK(km != NULL, "km: scope-owned create");

    CHECK(ig_keymap_add(km, &(ig_cmd_spec_t){
        .id = 1u, .category = "File", .label = "Save", .chord = "Ctrl+S",
        .icon = IG_ICON_CHECK, .disabled_sig = save_disabled.sig,
        .on_exec = km_on_exec, .ud = &log,
    }), "km: add Ctrl+S");
    CHECK(ig_keymap_add(km, &(ig_cmd_spec_t){
        .id = 2u, .category = "View", .label = "Wireframe", .chord = "W",
        .icon = IG_ICON_EYE, .on_exec = km_on_exec, .ud = &log,
    }), "km: add W");
    CHECK(ig_keymap_add(km, &(ig_cmd_spec_t){
        .id = 3u, .category = "Help", .label = "Shortcuts", .chord = "?",
        .on_exec = km_on_exec, .ud = &log,
    }), "km: add ?");
    CHECK(ig_keymap_add(km, &(ig_cmd_spec_t){
        .id = 4u, .category = "Edit", .label = "Rename", .chord = "F2",
        .on_exec = km_on_exec, .ud = &log,
    }), "km: add F2");
    CHECK(ig_keymap_add(km, &(ig_cmd_spec_t){
        .id = 5u, .category = "Edit", .label = "Plain Action",
        .on_exec = km_on_exec, .ud = &log,
    }), "km: add chordless cmd");
    ig_scope_pop(ctx);
    CHECK(ig_keymap_count(km) == 5u, "km: count == 5");

    /* Dispatch chords without text focus */
    ig_focus_clear(ctx);
    ig_input_key(ctx, win, IG_KEY_CHAR + 's', IG_MOD_CTRL, true, 10u);
    CHECK(log.calls == 1 && log.last_id == 1u, "km: Ctrl+S fires");

    ig_input_key(ctx, win, IG_KEY_CHAR + 'w', 0u, true, 20u);
    CHECK(log.calls == 2 && log.last_id == 2u, "km: bare W fires unfocused");

    ig_input_key(ctx, win, IG_KEY_CHAR + '?', IG_MOD_SHIFT, true, 30u);
    CHECK(log.calls == 3 && log.last_id == 3u, "km: Shift+? fires unfocused");

    /* Focus IG_TEXTFIELD: bare char mnemonics MUST be suppressed, Ctrl+S and F2 MUST still fire */
    ig_focus_set(ctx, tf);
    CHECK(ig_focus_is_text_input(ctx), "km: textfield is focused text input");

    ig_input_key(ctx, win, IG_KEY_CHAR + 'w', 0u, true, 40u);
    CHECK(log.calls == 3, "km: bare W suppressed in textfield");

    ig_input_key(ctx, win, IG_KEY_CHAR + '?', IG_MOD_SHIFT, true, 50u);
    CHECK(log.calls == 3, "km: bare ? suppressed in textfield");

    ig_input_key(ctx, win, IG_KEY_CHAR + 's', IG_MOD_CTRL, true, 60u);
    CHECK(log.calls == 4 && log.last_id == 1u, "km: Ctrl+S still fires in textfield");

    ig_input_key(ctx, win, IG_KEY_F2, 0u, true, 70u);
    CHECK(log.calls == 5 && log.last_id == 4u, "km: F2 still fires in textfield");

    /* Disabled signal blocks hotkey & omits from palette */
    ig_set(ctx, save_disabled, true);
    ig_input_key(ctx, win, IG_KEY_CHAR + 's', IG_MOD_CTRL, true, 80u);
    CHECK(log.calls == 5, "km: disabled_sig blocks Ctrl+S");

    /* Palette projection */
    ig_keymap_sync_palette(km);
    ig_palette_t *pal = ig_win_palette(ctx, win);
    CHECK(pal != NULL, "km: palette created");
    ig_palette_open(pal);
    CHECK(ig_palette_match_count(pal) == 4u,
          "km: sync_palette populates 4 enabled commands (skips disabled Save)");
    ig_set(ctx, save_disabled, false);
    ig_keymap_sync_palette(km);
    CHECK(ig_palette_match_count(pal) == 5u, "km: sync_palette populates all 5 when re-enabled");
    ig_palette_set_query(pal, "Save");
    CHECK(ig_palette_match_count(pal) == 1u, "km: palette fuzzy query matches Save");
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 85u);
    CHECK(log.calls == 6 && log.last_id == 1u, "km: palette Enter executes Save command");
    ig_palette_close(pal);

    /* Tooltip formatting */
    char tip[64];
    CHECK(strcmp(ig_keymap_format_tooltip(km, 1u, tip, sizeof(tip)), "Save (Ctrl+S)") == 0,
          "km: format_tooltip with chord");
    CHECK(strcmp(ig_keymap_format_tooltip(km, 5u, tip, sizeof(tip)), "Plain Action") == 0,
          "km: format_tooltip without chord");

    /* Menu building + separator + thunk execution */
    ig_set(ctx, save_disabled, true);
    const uint32_t ids[] = { 1u, 0u, 2u, 4u };
    ig_menu_item_t items[8];
    uint32_t built = ig_keymap_build_menu(km, ids, 4u, items, 8u);
    CHECK(built == 4u, "km: build_menu built 4 entries");
    CHECK(strcmp(items[0].label, "Save") == 0 && strcmp(items[0].shortcut, "Ctrl+S") == 0 &&
          items[0].icon == IG_ICON_CHECK && items[0].disabled, "km: menu item 0 metadata");
    CHECK(items[1].separator, "km: menu item 1 is separator");
    CHECK(strcmp(items[2].label, "Wireframe") == 0 && !items[2].disabled && items[2].on_select,
          "km: menu item 2 metadata");
    items[2].on_select(ctx, items[2].ud);
    CHECK(log.calls == 7 && log.last_id == 2u, "km: menu thunk executes command");

    /* Scope disposal auto-unregisters keymap listener cleanly */
    ig_scope_dispose(ctx, sc);
    ig_focus_clear(ctx);
    ig_input_key(ctx, win, IG_KEY_F2, 0u, true, 90u);
    CHECK(log.calls == 7, "km: disposed scope keymap no longer fires");

    ig_ctx_destroy(ctx);
}

/* ==================== 3. Multi-Selection & FOR_SLICE (Item 12) ==================== */

typedef struct {
    uint64_t id;
    char     name[32];
} slice_item_t;

typedef struct {
    slice_item_t items[16];
    uint32_t     count;
    int          mounts;
    int          cleanups;
} slice_state_t;

static uint64_t sel_key_at(uint32_t idx, void *ud) {
    const uint64_t *keys = (const uint64_t *)ud;
    return keys[idx];
}

static const void *slice_get_items(void *ud, uint32_t *out_count) {
    slice_state_t *st = (slice_state_t *)ud;
    *out_count = st->count;
    return st->items;
}

static void slice_row_cleanup(void *ud) {
    slice_state_t *st = (slice_state_t *)ud;
    st->cleanups++;
}

static void slice_mount_item(ig_ctx_t *ctx, uint32_t index, const void *item,
                             ig_scope_t row_scope, void *ud) {
    (void)index;
    (void)row_scope;
    slice_state_t *st = (slice_state_t *)ud;
    const slice_item_t *it = (const slice_item_t *)item;
    st->mounts++;
    ig_on_cleanup(ctx, slice_row_cleanup, st);
    ig_build_text(ctx, it ? it->name : "", NULL);
}

static void test_selection_and_for_slice(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "Collections", 800.0f, 600.0f, 1.0f);

    /* Multi-selection controller */
    static const uint64_t k_keys[6] = { 100u, 200u, 300u, 400u, 500u, 600u };
    ig_selection_t *sel = ig_selection_create(ctx, IG_SEL_MULTI);
    CHECK(sel != NULL && ig_selection_count(sel) == 0u, "sel: empty initially");

    /* Plain click selects single */
    ig_selection_handle_click(sel, 1u, k_keys[1], 6u, sel_key_at, (void *)k_keys, 0u);
    CHECK(ig_selection_count(sel) == 1u && ig_selection_contains(sel, 200u) &&
          ig_selection_primary_key(sel) == 200u &&
          ig_sig_get_i32(ctx, ig_selection_count_sig(sel)) == 1, "sel: plain click");

    /* Ctrl+Click toggles additional item */
    ig_selection_handle_click(sel, 4u, k_keys[4], 6u, sel_key_at, (void *)k_keys, IG_MOD_CTRL);
    CHECK(ig_selection_count(sel) == 2u && ig_selection_contains(sel, 200u) &&
          ig_selection_contains(sel, 500u), "sel: Ctrl+Click add");
    ig_selection_handle_click(sel, 1u, k_keys[1], 6u, sel_key_at, (void *)k_keys, IG_MOD_CTRL);
    CHECK(ig_selection_count(sel) == 1u && !ig_selection_contains(sel, 200u) &&
          ig_selection_contains(sel, 500u), "sel: Ctrl+Click remove");

    /* Shift+Click forward range [1..4] */
    ig_selection_handle_click(sel, 1u, k_keys[1], 6u, sel_key_at, (void *)k_keys, 0u);
    ig_selection_handle_click(sel, 4u, k_keys[4], 6u, sel_key_at, (void *)k_keys, IG_MOD_SHIFT);
    CHECK(ig_selection_count(sel) == 4u && ig_selection_contains(sel, 200u) &&
          ig_selection_contains(sel, 300u) && ig_selection_contains(sel, 400u) &&
          ig_selection_contains(sel, 500u), "sel: Shift+Click forward range");

    /* Shift+Click backward range [3..0] from anchor 3 */
    ig_selection_handle_click(sel, 3u, k_keys[3], 6u, sel_key_at, (void *)k_keys, 0u);
    ig_selection_handle_click(sel, 0u, k_keys[0], 6u, sel_key_at, (void *)k_keys, IG_MOD_SHIFT);
    CHECK(ig_selection_count(sel) == 4u && ig_selection_contains(sel, 100u) &&
          ig_selection_contains(sel, 200u) && ig_selection_contains(sel, 300u) &&
          ig_selection_contains(sel, 400u), "sel: Shift+Click backward range");

    /* Keyboard: Ctrl+A, Esc, Down, Shift+Down, Up */
    CHECK(ig_selection_handle_key(sel, IG_KEY_CHAR + 'a', IG_MOD_CTRL, 6u, sel_key_at, (void *)k_keys),
          "sel: Ctrl+A consumed");
    CHECK(ig_selection_count(sel) == 6u, "sel: Ctrl+A selected all 6");
    CHECK(ig_selection_handle_key(sel, IG_KEY_ESCAPE, 0u, 6u, sel_key_at, (void *)k_keys),
          "sel: Escape clears");
    CHECK(ig_selection_count(sel) == 0u, "sel: empty after Escape");
    CHECK(!ig_selection_handle_key(sel, IG_KEY_ESCAPE, 0u, 6u, sel_key_at, (void *)k_keys),
          "sel: Escape when empty returns false");

    CHECK(ig_selection_handle_key(sel, IG_KEY_DOWN, 0u, 6u, sel_key_at, (void *)k_keys),
          "sel: Down from empty -> idx 0");
    CHECK(ig_selection_focus_index(sel) == 0 && ig_selection_contains(sel, 100u), "sel: idx 0 focused");
    CHECK(ig_selection_handle_key(sel, IG_KEY_DOWN, IG_MOD_SHIFT, 6u, sel_key_at, (void *)k_keys),
          "sel: Shift+Down -> [0..1]");
    CHECK(ig_selection_handle_key(sel, IG_KEY_DOWN, IG_MOD_SHIFT, 6u, sel_key_at, (void *)k_keys),
          "sel: Shift+Down -> [0..2]");
    CHECK(ig_selection_count(sel) == 3u && ig_selection_contains(sel, 300u), "sel: Shift+Down 3 selected");
    CHECK(ig_selection_handle_key(sel, IG_KEY_UP, 0u, 6u, sel_key_at, (void *)k_keys),
          "sel: plain Up collapses to idx 1");
    CHECK(ig_selection_count(sel) == 1u && ig_selection_focus_index(sel) == 1, "sel: single idx 1");

    /* Single-selection mode ignores Ctrl/Shift multi-extension */
    ig_selection_t *single = ig_selection_create(ctx, IG_SEL_SINGLE);
    ig_selection_handle_click(single, 0u, 100u, 6u, sel_key_at, (void *)k_keys, 0u);
    ig_selection_handle_click(single, 2u, 300u, 6u, sel_key_at, (void *)k_keys, IG_MOD_CTRL);
    CHECK(ig_selection_count(single) == 1u && ig_selection_contains(single, 300u),
          "sel: single mode stays size 1");

    /* IG_FOR_SLICE / FOR_SLICE keyed reconciliation with 0 sibling teardown */
    slice_state_t st;
    memset(&st, 0, sizeof(st));
    st.count = 3u;
    st.items[0] = (slice_item_t){ 10u, "Alpha" };
    st.items[1] = (slice_item_t){ 20u, "Beta" };
    st.items[2] = (slice_item_t){ 30u, "Gamma" };

    ig_sig_i32_t ver = ig_tsig_i32(ctx, 1);
    MOUNT_WIN(ctx, win) {
        FOR_SLICE(
            .list_sig    = ver.sig,
            .items_fn    = slice_get_items,
            .elem_stride = sizeof(slice_item_t),
            .key_offset  = (uint32_t)offsetof(slice_item_t, id),
            .mount_item  = slice_mount_item,
            .ud          = &st,
        );
    }
    CHECK(st.mounts == 3 && st.cleanups == 0, "for_slice: initial 3 mounts, 0 cleanups");

    /* Insert at front: 0 sibling cleanups, only 1 new mount */
    memmove(&st.items[1], &st.items[0], 3u * sizeof(slice_item_t));
    st.items[0] = (slice_item_t){ 5u, "Zero" };
    st.count = 4u;
    ig_set(ctx, ver, 2);
    CHECK(st.mounts == 4 && st.cleanups == 0, "for_slice: insert mounts 1, disposes 0 siblings");

    /* Reorder (reverse): 0 new mounts, 0 cleanups */
    slice_item_t tmp = st.items[0]; st.items[0] = st.items[3]; st.items[3] = tmp;
    tmp = st.items[1]; st.items[1] = st.items[2]; st.items[2] = tmp;
    ig_set(ctx, ver, 3);
    CHECK(st.mounts == 4 && st.cleanups == 0, "for_slice: reorder mounts 0, disposes 0");

    /* Remove 1 item: only that 1 scope disposed */
    st.count = 3u;
    ig_set(ctx, ver, 4);
    CHECK(st.mounts == 4 && st.cleanups == 1, "for_slice: remove disposes only removed scope");

    ig_ctx_destroy(ctx);
}

/* ==================== 4. Virtualized 2D Grid IG_VGRID (Item 13) ==================== */

static uint64_t vg_test_key(uint32_t idx, void *ud) {
    (void)ud;
    return (uint64_t)idx + 1000u;
}

static void vg_test_mount_cell(ig_ctx_t *ctx, ig_node_t cell, uint32_t idx, uint64_t key, void *ud) {
    (void)idx;
    (void)key;
    int *mount_ctr = (int *)ud;
    (*mount_ctr)++;
    ig_node_t box = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, cell, box);
}

static void test_vgrid_100k(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "VGrid", 1280.0f, 760.0f, 1.0f);

    ig_sig_i32_t total = ig_tsig_i32(ctx, 100000);
    ig_sig_i32_t sel_i = ig_tsig_i32(ctx, 0);
    ig_selection_t *sel = ig_selection_create(ctx, IG_SEL_MULTI);
    int total_mounts = 0;

    ig_vgrid_nodes_t vg = { IG_NODE_NULL, NULL };
    MOUNT_WIN(ctx, win) {
        vg = VGRID(
            .total_count    = total.sig,
            .selection      = sel,
            .selected_index = sel_i.sig,
            .min_col_rem    = 11.0f,
            .row_height_rem = 9.5f,
            .gap_rem        = 0.65f,
            .overscan_rows  = 2u,
            .fill           = true,
            .a11y_label     = "Asset library",
            .key_fn         = vg_test_key,
            .mount_cell     = vg_test_mount_cell,
            .ud             = &total_mounts,
        );
    }
    ig_layout_solve(ctx, win);

    uint32_t cols_1280 = ig_vgrid_cols(vg.vg);
    uint32_t mounted_1280 = ig_vgrid_mounted_count(vg.vg);
    CHECK(cols_1280 >= 6u, "vgrid: 1280px has >= 6 responsive columns");
    CHECK(mounted_1280 > 0u && mounted_1280 <= 80u, "vgrid: 100k items mounts <= 80 cell scopes");

    /* Responsive column recalculation on resize 1280px -> 320px -> 1280px */
    ig_win_resize(ctx, win, 320.0f, 620.0f, 1.0f);
    ig_layout_solve(ctx, win);
    uint32_t cols_320 = ig_vgrid_cols(vg.vg);
    CHECK(cols_320 >= 1u && cols_320 <= 2u && cols_320 < cols_1280,
          "vgrid: 320px collapses to 1-2 columns");

    ig_win_resize(ctx, win, 1280.0f, 760.0f, 1.0f);
    ig_layout_solve(ctx, win);
    CHECK(ig_vgrid_cols(vg.vg) == cols_1280, "vgrid: 1280px restores column count");

    /* 2D keyboard navigation + scroll-into-view */
    ig_focus_set(ctx, vg.scroll_box);
    ig_selection_select_one(sel, 0u, vg_test_key(0u, NULL));
    ig_input_key(ctx, win, IG_KEY_RIGHT, 0u, true, 10u);
    CHECK(ig_get(ctx, sel_i) == 1 && ig_selection_focus_index(sel) == 1, "vgrid: Right -> +1");

    ig_input_key(ctx, win, IG_KEY_DOWN, 0u, true, 20u);
    CHECK(ig_get(ctx, sel_i) == (int32_t)(1u + cols_1280), "vgrid: Down -> +cols");

    ig_input_key(ctx, win, IG_KEY_LEFT, 0u, true, 30u);
    CHECK(ig_get(ctx, sel_i) == (int32_t)cols_1280, "vgrid: Left -> -1");

    ig_input_key(ctx, win, IG_KEY_UP, 0u, true, 40u);
    CHECK(ig_get(ctx, sel_i) == 0, "vgrid: Up -> -cols");

    ig_input_key(ctx, win, IG_KEY_END, 0u, true, 50u);
    CHECK(ig_get(ctx, sel_i) == 99999, "vgrid: End -> N-1");
    CHECK(ig_vgrid_mounted_count(vg.vg) <= 80u, "vgrid: mounted <= 80 at End");
    CHECK(ig_vgrid_last_visible_row(vg.vg) >= (99999u / cols_1280),
          "vgrid: End auto-scrolls last row into view");

    ig_input_key(ctx, win, IG_KEY_HOME, 0u, true, 60u);
    CHECK(ig_get(ctx, sel_i) == 0 && ig_vgrid_first_visible_row(vg.vg) == 0u,
          "vgrid: Home -> 0 & scrolled to top");

    /* 100k-item scroll performance benchmark (< 25 us/frame on non-sanitizer builds) */
    const int frames = 240;
    double t0 = now_us();
    for (int f = 0; f < frames; f++) {
        float sy = (float)f * 24.0f;
        ig_node_set_scroll(ctx, vg.scroll_box, 0.0f, sy);
        ig_vgrid_sync(ctx, vg.vg);
    }
    double us_per_frame = (now_us() - t0) / (double)frames;
    CHECK(ig_vgrid_mounted_count(vg.vg) <= 80u, "vgrid: mounted <= 80 mid-scroll");
#if defined(__SANITIZE_ADDRESS__)
    double budget_us = 250.0;
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
    double budget_us = 250.0;
#else
    double budget_us = 25.0;
#endif
#else
    double budget_us = 25.0;
#endif
    CHECK(us_per_frame < budget_us, "vgrid: 100k scroll < 25 us/frame");
    printf("  [vgrid 100k] cols=%u mounted=%u scroll=%.2f us/frame (budget < %.1f us)\n",
           cols_1280, ig_vgrid_mounted_count(vg.vg), us_per_frame, budget_us);

    ig_ctx_destroy(ctx);
}

/* ==================== 5. Persistent Preference Signals (Item 14) ==================== */

typedef struct {
    char store[4096];
    int  load_calls;
    int  save_calls;
} mock_prefs_store_t;

static bool mock_prefs_load(void *ud, const char *app_id, ig_str_buf_t *out) {
    (void)app_id;
    mock_prefs_store_t *ms = (mock_prefs_store_t *)ud;
    ms->load_calls++;
    if (!ms->store[0]) return false;
    return ig_str_buf_set_cstr(out, ms->store);
}

static bool mock_prefs_save(void *ud, const char *app_id, const char *data, size_t len) {
    (void)app_id;
    mock_prefs_store_t *ms = (mock_prefs_store_t *)ud;
    ms->save_calls++;
    if (len >= sizeof(ms->store)) return false;
    if (len > 0u) memcpy(ms->store, data, len);
    ms->store[len] = '\0';
    return true;
}

static void test_persistent_signals(void) {
    mock_prefs_store_t store;
    memset(&store, 0, sizeof(store));

    ig_backend_vtable_t vt;
    memset(&vt, 0, sizeof(vt));
    vt.ud         = &store;
    vt.prefs_load = mock_prefs_load;
    vt.prefs_save = mock_prefs_save;

    /* Lifecycle 1: fresh prefs -> defaults used, 0 flushes on mount */
    ig_ctx_t *ctx1 = ig_ctx_create();
    ig_ctx_set_backend(ctx1, &vt);
    ig_prefs_t *p1 = ig_prefs_open(ctx1, "com.stonebreak.v5m1a");
    CHECK(p1 != NULL && store.load_calls == 1, "psig: lifecycle 1 opened");

    ig_sig_bool_t s_dark  = ig_psig_bool(ctx1, p1, "dark_mode", true);
    ig_sig_i32_t  s_tab   = ig_psig_i32(ctx1, p1, "active_tab", 2);
    ig_sig_f32_t  s_split = ig_psig_f32(ctx1, p1, "split_ratio", 0.35f);
    ig_sig_str_t  s_name  = ig_psig_str(ctx1, p1, "profile", "default");

    CHECK(ig_get(ctx1, s_dark) == true, "psig: default bool");
    CHECK(ig_get(ctx1, s_tab) == 2, "psig: default i32");
    CHECK(fabsf(ig_get(ctx1, s_split) - 0.35f) < 1e-4f, "psig: default f32");
    CHECK(strcmp(ig_get(ctx1, s_name), "default") == 0, "psig: default str");
    CHECK(store.save_calls == 0, "psig: 0 flushes on initial mount");

    /* Mutate all 4 signals -> each flushes once */
    ig_set(ctx1, s_dark, false);
    ig_set(ctx1, s_tab, 7);
    ig_set(ctx1, s_split, 0.625f);
    ig_set(ctx1, s_name, "studio-pro");
    CHECK(store.save_calls == 4, "psig: 4 distinct mutations -> 4 flushes");

    /* Writing identical values again -> 0 extra flushes */
    ig_set(ctx1, s_dark, false);
    ig_set(ctx1, s_tab, 7);
    ig_set(ctx1, s_split, 0.625f);
    ig_set(ctx1, s_name, "studio-pro");
    CHECK(store.save_calls == 4, "psig: identical writes trigger 0 extra flushes");

    /* NULL prefs fallback never crashes */
    ig_sig_i32_t s_null = ig_psig_i32(ctx1, NULL, "orphan", 99);
    CHECK(ig_get(ctx1, s_null) == 99, "psig: NULL prefs uses default safely");
    ig_set(ctx1, s_null, 100);
    CHECK(ig_get(ctx1, s_null) == 100, "psig: NULL prefs signal still reactive");

    ig_prefs_close(p1);
    ig_ctx_destroy(ctx1);

    /* Lifecycle 2: reload from persisted store -> values restored, 0 mount flushes */
    ig_ctx_t *ctx2 = ig_ctx_create();
    ig_ctx_set_backend(ctx2, &vt);
    ig_prefs_t *p2 = ig_prefs_open(ctx2, "com.stonebreak.v5m1a");
    CHECK(p2 != NULL && store.load_calls == 2, "psig: lifecycle 2 opened");

    int saves_before = store.save_calls;
    ig_sig_bool_t r_dark  = ig_psig_bool(ctx2, p2, "dark_mode", true);
    ig_sig_i32_t  r_tab   = ig_psig_i32(ctx2, p2, "active_tab", 2);
    ig_sig_f32_t  r_split = ig_psig_f32(ctx2, p2, "split_ratio", 0.35f);
    ig_sig_str_t  r_name  = ig_psig_str(ctx2, p2, "profile", "default");

    CHECK(ig_get(ctx2, r_dark) == false, "psig: roundtrip bool restored");
    CHECK(ig_get(ctx2, r_tab) == 7, "psig: roundtrip i32 restored");
    CHECK(fabsf(ig_get(ctx2, r_split) - 0.625f) < 1e-4f, "psig: roundtrip f32 restored");
    CHECK(strcmp(ig_get(ctx2, r_name), "studio-pro") == 0, "psig: roundtrip str restored");
    CHECK(store.save_calls == saves_before, "psig: 0 redundant flushes on reload mount");

    ig_prefs_close(p2);
    ig_ctx_destroy(ctx2);
}

int main(void) {
    printf("=== Igni v0.5.0-M1A Core Suite ===\n");
    test_formatted_signals();
    test_keymap_registry();
    test_selection_and_for_slice();
    test_vgrid_100k();
    test_persistent_signals();
    printf("=== Results: %d/%d passed (%d failed) ===\n",
           g_checks - g_fails, g_checks, g_fails);
    return g_fails == 0 ? 0 : 1;
}
