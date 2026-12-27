/*
 * tests/test_v5_m1a.c — Pure ISO C11 Test Suite for Igni v0.5.0-M1A
 *
 * Verifies Items 3a, 11, 12, 13, 14 plus all adversarial UAF, pointer-stability,
 * O(1) 100k scaling, shrink/widen scroll-clamp, and chord edge-case regressions.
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

static bool is_asan_build(void) {
#if defined(__SANITIZE_ADDRESS__)
    return true;
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
    return true;
#else
    return false;
#endif
#else
    return false;
#endif
}

/* ==================== 1. Formatted Signals (Item 11) ==================== */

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

    /* Equality short-circuit: identical output -> 0 wakeups & 0 dirty flags */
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

    bool c4 = call_vfmt_helper(ctx, w.sig.sig, "HEAD:%s:%d:TAIL", chunk, 42);
    CHECK(!c4, "fmt: >256 B identical vfmt returns false");
    CHECK(w.hits == 3, "fmt: >256 B identical vfmt triggers 0 observer wakeups");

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

static void test_keymap_parsing_and_dispatch(void) {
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
    CHECK(ig_keymap_parse_chord("Ctrl+?", &k, &m) && k == IG_KEY_CHAR + '?' && m == IG_MOD_CTRL,
          "km: parse Ctrl+?");
    CHECK(ig_keymap_parse_chord("Ctrl+Plus", &k, &m) && k == IG_KEY_PLUS && m == IG_MOD_CTRL,
          "km: parse Ctrl+Plus");
    CHECK(ig_keymap_parse_chord("Ctrl++", &k, &m) && k == IG_KEY_PLUS && m == IG_MOD_CTRL,
          "km: parse Ctrl++");
    CHECK(ig_keymap_parse_chord("Ctrl+=", &k, &m) && k == IG_KEY_PLUS && m == IG_MOD_CTRL,
          "km: parse Ctrl+=");
    CHECK(ig_keymap_parse_chord("=", &k, &m) && k == IG_KEY_PLUS && m == 0u, "km: parse =");
    CHECK(!ig_keymap_parse_chord("", &k, &m), "km: empty chord rejected");

    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "Keymap", 800.0f, 600.0f, 1.0f);

    ig_node_t tf = IG_NODE_NULL;
    ig_sig_str_t tf_val = ig_tsig_str(ctx, "");
    MOUNT_WIN(ctx, win) {
        tf = TEXTFIELD(.value_sig = tf_val.sig, .a11y_label = "Search");
    }
    ig_layout_solve(ctx, win);

    ig_keymap_t *wkm = ig_win_keymap(ctx, win);
    CHECK(wkm != NULL && ig_win_keymap(ctx, win) == wkm, "km: ig_win_keymap singleton");

    km_log_t log = { 0, 0u };
    ig_sig_bool_t save_disabled = ig_tsig_bool(ctx, false);
    ig_keymap_t *km = ig_keymap_create(ctx, win);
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
        .id = 6u, .category = "Help", .label = "Context Help", .chord = "Ctrl+?",
        .on_exec = km_on_exec, .ud = &log,
    }), "km: add Ctrl+?");
    CHECK(ig_keymap_add(km, &(ig_cmd_spec_t){
        .id = 7u, .category = "View", .label = "Reset Scale", .chord = "=",
        .on_exec = km_on_exec, .ud = &log,
    }), "km: add =");
    CHECK(ig_keymap_add(km, &(ig_cmd_spec_t){
        .id = 8u, .category = "View", .label = "Zoom In", .chord = "Ctrl+=",
        .on_exec = km_on_exec, .ud = &log,
    }), "km: add Ctrl+=");

    ig_focus_clear(ctx);
    ig_input_key(ctx, win, IG_KEY_CHAR + 's', IG_MOD_CTRL, true, 10u);
    CHECK(log.calls == 1 && log.last_id == 1u, "km: Ctrl+S fires");
    ig_input_key(ctx, win, IG_KEY_CHAR + 'w', 0u, true, 20u);
    CHECK(log.calls == 2 && log.last_id == 2u, "km: bare W fires unfocused");
    ig_input_key(ctx, win, IG_KEY_CHAR + '?', IG_MOD_SHIFT, true, 30u);
    CHECK(log.calls == 3 && log.last_id == 3u, "km: Shift+? fires unfocused");
    /* Ctrl+? with physical Shift held (Ctrl+Shift+/) */
    ig_input_key(ctx, win, IG_KEY_CHAR + '?', IG_MOD_CTRL | IG_MOD_SHIFT, true, 32u);
    CHECK(log.calls == 4 && log.last_id == 6u, "km: Ctrl+? fires with IG_MOD_CTRL|IG_MOD_SHIFT");
    /* Bare = fires unshifted, does NOT fire with Shift */
    ig_input_key(ctx, win, IG_KEY_PLUS, 0u, true, 34u);
    CHECK(log.calls == 5 && log.last_id == 7u, "km: bare = fires on IG_KEY_PLUS");
    ig_input_key(ctx, win, IG_KEY_PLUS, IG_MOD_SHIFT, true, 36u);
    CHECK(log.calls == 5, "km: bare = does not fire on Shift+Plus");
    /* Ctrl+= matches both IG_KEY_PLUS and IG_KEY_CHAR+'=' */
    ig_input_key(ctx, win, IG_KEY_PLUS, IG_MOD_CTRL, true, 38u);
    CHECK(log.calls == 6 && log.last_id == 8u, "km: Ctrl+= fires on IG_KEY_PLUS");
    ig_input_key(ctx, win, IG_KEY_CHAR + '=', IG_MOD_CTRL, true, 39u);
    CHECK(log.calls == 7 && log.last_id == 8u, "km: Ctrl+= fires on IG_KEY_CHAR+'='");

    /* Text-input suppression */
    ig_focus_set(ctx, tf);
    CHECK(ig_focus_is_text_input(ctx), "km: textfield is focused text input");
    ig_input_key(ctx, win, IG_KEY_CHAR + 'w', 0u, true, 40u);
    ig_input_key(ctx, win, IG_KEY_CHAR + '?', IG_MOD_SHIFT, true, 50u);
    ig_input_key(ctx, win, IG_KEY_PLUS, 0u, true, 55u);
    CHECK(log.calls == 7, "km: bare W, ?, = suppressed in textfield");
    ig_input_key(ctx, win, IG_KEY_CHAR + 's', IG_MOD_CTRL, true, 60u);
    CHECK(log.calls == 8 && log.last_id == 1u, "km: Ctrl+S fires in textfield");
    ig_input_key(ctx, win, IG_KEY_F2, 0u, true, 70u);
    CHECK(log.calls == 9 && log.last_id == 4u, "km: F2 fires in textfield");

    ig_set(ctx, save_disabled, true);
    ig_input_key(ctx, win, IG_KEY_CHAR + 's', IG_MOD_CTRL, true, 80u);
    CHECK(log.calls == 9, "km: disabled_sig blocks Ctrl+S");

    ig_ctx_destroy(ctx);
}

static void test_keymap_projections_and_uaf_safety(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "KeymapUAF", 800.0f, 600.0f, 1.0f);
    km_log_t  log = { 0, 0u };
    ig_sig_bool_t save_disabled = ig_tsig_bool(ctx, true);

    /* Create child-scope keymap that will be disposed while window & palette stay alive */
    ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, sc);
    ig_keymap_t *km = ig_keymap_create(ctx, win);
    CHECK(ig_keymap_add(km, &(ig_cmd_spec_t){
        .id = 1u, .category = "File", .label = "Save", .chord = "Ctrl+S",
        .icon = IG_ICON_CHECK, .disabled_sig = save_disabled.sig,
        .on_exec = km_on_exec, .ud = &log,
    }), "km-uaf: add Save");
    CHECK(ig_keymap_add(km, &(ig_cmd_spec_t){
        .id = 2u, .category = "View", .label = "Wireframe", .chord = "W",
        .icon = IG_ICON_EYE, .on_exec = km_on_exec, .ud = &log,
    }), "km-uaf: add Wireframe");
    CHECK(ig_keymap_add(km, &(ig_cmd_spec_t){
        .id = 5u, .category = "Edit", .label = "Plain Action",
        .on_exec = km_on_exec, .ud = &log,
    }), "km-uaf: add Plain Action");
    ig_scope_pop(ctx);

    /* Tooltip formatting */
    char tip[64];
    CHECK(strcmp(ig_keymap_format_tooltip(km, 1u, tip, sizeof(tip)), "Save (Ctrl+S)") == 0,
          "km: format_tooltip with chord");
    CHECK(strcmp(ig_keymap_format_tooltip(km, 5u, tip, sizeof(tip)), "Plain Action") == 0,
          "km: format_tooltip without chord");

    /* Palette sync + live refresh + Enter execution */
    ig_keymap_sync_palette(km);
    ig_palette_t *pal = ig_win_palette(ctx, win);
    ig_palette_open(pal);
    CHECK(ig_palette_match_count(pal) == 2u, "km: palette skips disabled Save");
    ig_set(ctx, save_disabled, false);
    ig_keymap_sync_palette(km);
    CHECK(ig_palette_match_count(pal) == 3u, "km: palette refreshes live when Save re-enabled");
    ig_palette_set_query(pal, "Save");
    CHECK(ig_palette_match_count(pal) == 1u, "km: palette fuzzy query matches Save");
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 10u);
    CHECK(log.calls == 1 && log.last_id == 1u, "km: palette Enter executes Save");

    /* Build menu items, then test slot-reuse hijack prevention (remove id=1, add id=99) */
    const uint32_t ids[] = { 1u, 0u, 2u };
    ig_menu_item_t items[4];
    uint32_t built = ig_keymap_build_menu(km, ids, 3u, items, 4u);
    CHECK(built == 3u && items[1].separator && strcmp(items[0].shortcut, "Ctrl+S") == 0,
          "km: build_menu populates items & separator");
    items[2].on_select(ctx, items[2].ud);
    CHECK(log.calls == 2 && log.last_id == 2u, "km: menu thunk executes Wireframe");

    CHECK(ig_keymap_remove(km, 1u), "km: remove id=1");
    CHECK(ig_keymap_add(km, &(ig_cmd_spec_t){
        .id = 99u, .label = "Dangerous Hijack", .on_exec = km_on_exec, .ud = &log,
    }), "km: add id=99 reusing freed slab slot");
    items[0].on_select(ctx, items[0].ud);
    CHECK(log.calls == 2 && log.last_id == 2u,
          "km: stale menu item does NOT hijack reused slab slot id=99");

    /* Dispose child scope while window & palette stay alive -> 0 ASan UAF! */
    ig_palette_open(pal);
    CHECK(ig_palette_match_count(pal) > 0u, "km: palette has entries before scope dispose");
    ig_scope_dispose(ctx, sc);
    CHECK(ig_palette_match_count(pal) == 0u,
          "km: scope disposal prunes dying keymap commands from window palette");
    /* Calling stale menu thunk after keymap scope disposal -> safe no-op, 0 UAF */
    items[2].on_select(ctx, items[2].ud);
    CHECK(log.calls == 2, "km: stale menu thunk after scope disposal is a safe no-op");
    ig_input_key(ctx, win, IG_KEY_CHAR + 'w', 0u, true, 20u);
    CHECK(log.calls == 2, "km: disposed scope keymap no longer fires on key");

    ig_ctx_destroy(ctx);
}

/* ==================== 3. Multi-Selection & FOR_SLICE (Item 12) ==================== */

typedef struct {
    uint64_t id;
    char     name[32];
} slice_item_t;

typedef struct {
    slice_item_t *items;
    uint32_t      count;
    int           mounts;
    int           cleanups;
    ig_sig_t      row_label_sigs[16];
    uint64_t      row_keys[16];
    int           row_sig_count;
} slice_state_t;

static uint64_t sel_key_at(uint32_t idx, void *ud) {
    const uint64_t *keys = (const uint64_t *)ud;
    return keys[idx];
}

static uint64_t sel_big_key_at(uint32_t idx, void *ud) {
    (void)ud;
    return (uint64_t)idx + 1000u;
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

typedef struct {
    const ig_for_slice_ctx_t *slice;
    ig_sig_t                  index_sig;
} slice_row_memo_ud_t;

static void slice_row_label_memo(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    slice_row_memo_ud_t *ru = (slice_row_memo_ud_t *)ud;
    const slice_item_t *it = SLICE_AT(ctx, ru->slice, slice_item_t, ru->index_sig);
    ig_str_buf_set_cstr(out, it ? it->name : "<gone>");
}

static void slice_mount_item(ig_ctx_t *ctx, uint64_t key, ig_sig_t index_sig,
                             const ig_for_slice_ctx_t *slice,
                             ig_scope_t row_scope, void *ud) {
    (void)row_scope;
    slice_state_t *st = (slice_state_t *)ud;
    st->mounts++;
    ig_on_cleanup(ctx, slice_row_cleanup, st);

    slice_row_memo_ud_t *ru = (slice_row_memo_ud_t *)ig_scope_alloc(ctx, sizeof(slice_row_memo_ud_t));
    ru->slice     = slice;
    ru->index_sig = index_sig;
    ig_sig_t lbl_sig = ig_memo_str(ctx, slice_row_label_memo, ru);
    if (st->row_sig_count < 16) {
        st->row_keys[st->row_sig_count]       = key;
        st->row_label_sigs[st->row_sig_count] = lbl_sig;
        st->row_sig_count++;
    }
    ig_build_text_bind(ctx, lbl_sig, &(ig_text_t){ .overflow = IG_TEXT_ELLIPSIS });
}

static void test_selection_and_for_slice(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "Collections", 800.0f, 600.0f, 1.0f);

    /* Multi-selection controller */
    static const uint64_t k_keys[6] = { 100u, 200u, 300u, 400u, 500u, 600u };
    ig_selection_t *sel = ig_selection_create(ctx, IG_SEL_MULTI);
    CHECK(sel != NULL && ig_selection_count(sel) == 0u, "sel: empty initially");

    ig_selection_handle_click(sel, 1u, k_keys[1], 6u, sel_key_at, (void *)k_keys, 0u);
    CHECK(ig_selection_count(sel) == 1u && ig_selection_contains(sel, 200u) &&
          ig_selection_primary_key(sel) == 200u &&
          ig_sig_get_i32(ctx, ig_selection_count_sig(sel)) == 1, "sel: plain click");

    ig_selection_handle_click(sel, 4u, k_keys[4], 6u, sel_key_at, (void *)k_keys, IG_MOD_CTRL);
    CHECK(ig_selection_count(sel) == 2u && ig_selection_contains(sel, 200u) &&
          ig_selection_contains(sel, 500u), "sel: Ctrl+Click add");
    ig_selection_handle_click(sel, 1u, k_keys[1], 6u, sel_key_at, (void *)k_keys, IG_MOD_CTRL);
    CHECK(ig_selection_count(sel) == 1u && !ig_selection_contains(sel, 200u) &&
          ig_selection_contains(sel, 500u), "sel: Ctrl+Click swap-remove");

    ig_selection_handle_click(sel, 1u, k_keys[1], 6u, sel_key_at, (void *)k_keys, 0u);
    ig_selection_handle_click(sel, 4u, k_keys[4], 6u, sel_key_at, (void *)k_keys, IG_MOD_SHIFT);
    CHECK(ig_selection_count(sel) == 4u && ig_selection_contains(sel, 200u) &&
          ig_selection_contains(sel, 500u), "sel: Shift+Click forward range");

    ig_selection_handle_click(sel, 3u, k_keys[3], 6u, sel_key_at, (void *)k_keys, 0u);
    ig_selection_handle_click(sel, 0u, k_keys[0], 6u, sel_key_at, (void *)k_keys, IG_MOD_SHIFT);
    CHECK(ig_selection_count(sel) == 4u && ig_selection_contains(sel, 100u) &&
          ig_selection_contains(sel, 400u), "sel: Shift+Click backward range");

    /* Ctrl+Shift+A MUST NOT be captured by Select All (preserves Workbench A/B) */
    ig_selection_clear(sel);
    CHECK(!ig_selection_handle_key(sel, IG_KEY_CHAR + 'a', IG_MOD_CTRL | IG_MOD_SHIFT,
                                   6u, sel_key_at, (void *)k_keys),
          "sel: Ctrl+Shift+A is NOT captured by Select All");
    CHECK(ig_selection_count(sel) == 0u, "sel: count still 0 after Ctrl+Shift+A");

    CHECK(ig_selection_handle_key(sel, IG_KEY_CHAR + 'a', IG_MOD_CTRL, 6u, sel_key_at, (void *)k_keys),
          "sel: Ctrl+A consumed");
    CHECK(ig_selection_count(sel) == 6u, "sel: Ctrl+A selected all 6");
    CHECK(ig_selection_handle_key(sel, IG_KEY_ESCAPE, 0u, 6u, sel_key_at, (void *)k_keys),
          "sel: Escape clears");
    CHECK(ig_selection_count(sel) == 0u, "sel: empty after Escape");
    CHECK(!ig_selection_handle_key(sel, IG_KEY_ESCAPE, 0u, 6u, sel_key_at, (void *)k_keys),
          "sel: Escape when empty returns false");

    CHECK(ig_selection_handle_key(sel, IG_KEY_DOWN, 0u, 6u, sel_key_at, (void *)k_keys),
          "sel: Down -> idx 0");
    CHECK(ig_selection_handle_key(sel, IG_KEY_DOWN, IG_MOD_SHIFT, 6u, sel_key_at, (void *)k_keys),
          "sel: Shift+Down -> [0..1]");
    CHECK(ig_selection_handle_key(sel, IG_KEY_DOWN, IG_MOD_SHIFT, 6u, sel_key_at, (void *)k_keys),
          "sel: Shift+Down -> [0..2]");
    CHECK(ig_selection_count(sel) == 3u && ig_selection_contains(sel, 300u), "sel: Shift+Down 3");
    CHECK(ig_selection_handle_key(sel, IG_KEY_UP, 0u, 6u, sel_key_at, (void *)k_keys),
          "sel: Up collapses to idx 1");
    CHECK(ig_selection_count(sel) == 1u && ig_selection_focus_index(sel) == 1, "sel: single idx 1");

    /* O(1) 100k Shift+Click range select benchmark (< 15 ms on normal build) */
    ig_selection_handle_click(sel, 0u, sel_big_key_at(0u, NULL), 100000u, sel_big_key_at, NULL, 0u);
    double t_rng = now_us();
    ig_selection_handle_click(sel, 99999u, sel_big_key_at(99999u, NULL), 100000u,
                              sel_big_key_at, NULL, IG_MOD_SHIFT);
    double rng_ms = (now_us() - t_rng) * 1e-3;
    CHECK(ig_selection_count(sel) == 100000u && ig_selection_contains(sel, 1000u + 54321u),
          "sel: 100k Shift+Click contains all 100k keys");
    CHECK(rng_ms < (is_asan_build() ? 150.0 : 15.0), "sel: 100k Shift+Click O(N) fast");
    printf("  [selection 100k] shift-range=%.2f ms\n", rng_ms);

    /* IG_FOR_SLICE with heap relocation (free+malloc), front-insert & reorder */
    slice_state_t st;
    memset(&st, 0, sizeof(st));
    st.count = 3u;
    st.items = (slice_item_t *)calloc(3u, sizeof(slice_item_t));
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
    CHECK(strcmp(ig_sig_get_str(ctx, st.row_label_sigs[0]), "Alpha") == 0,
          "for_slice: initial key 10 memo == Alpha");

    /* Relocate backing buffer (free old + allocate new) + front-insert + mutate key 10's name! */
    slice_item_t *reloc = (slice_item_t *)calloc(4u, sizeof(slice_item_t));
    reloc[0] = (slice_item_t){ 5u,  "Zero" };
    reloc[1] = (slice_item_t){ 10u, "Alpha-Reloc" };
    reloc[2] = (slice_item_t){ 20u, "Beta" };
    reloc[3] = (slice_item_t){ 30u, "Gamma" };
    free(st.items);
    st.items = reloc;
    st.count = 4u;
    ig_set(ctx, ver, 2);
    CHECK(st.mounts == 4 && st.cleanups == 0,
          "for_slice: realloc+front-insert mounts 1, disposes 0 siblings");
    CHECK(strcmp(ig_sig_get_str(ctx, st.row_label_sigs[0]), "Alpha-Reloc") == 0,
          "for_slice: key 10 memo resolves live relocated & shifted struct without UAF");

    /* Reorder (reverse) -> 0 new mounts, 0 cleanups, live memos still resolve exact items */
    slice_item_t tmp = st.items[0]; st.items[0] = st.items[3]; st.items[3] = tmp;
    tmp = st.items[1]; st.items[1] = st.items[2]; st.items[2] = tmp;
    ig_set(ctx, ver, 3);
    CHECK(st.mounts == 4 && st.cleanups == 0, "for_slice: reorder mounts 0, disposes 0");
    CHECK(strcmp(ig_sig_get_str(ctx, st.row_label_sigs[0]), "Alpha-Reloc") == 0 &&
          strcmp(ig_sig_get_str(ctx, st.row_label_sigs[2]), "Gamma") == 0,
          "for_slice: memos track shifted indices accurately after reorder");

    /* Remove 1 item */
    st.count = 3u;
    ig_set(ctx, ver, 4);
    CHECK(st.mounts == 4 && st.cleanups == 1, "for_slice: remove disposes only removed scope");

    free(st.items);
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

static void test_vgrid_100k_and_scroll_clamp(void) {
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
    CHECK(cols_1280 >= 6u, "vgrid: 1280px has >= 6 responsive columns");
    CHECK(ig_vgrid_mounted_count(vg.vg) > 0u && ig_vgrid_mounted_count(vg.vg) <= 80u,
          "vgrid: 100k items mounts <= 80 cell scopes");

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
    CHECK(ig_get(ctx, sel_i) == 99999 && ig_vgrid_mounted_count(vg.vg) <= 80u,
          "vgrid: End -> N-1 & mounted <= 80");
    ig_input_key(ctx, win, IG_KEY_HOME, 0u, true, 60u);
    CHECK(ig_get(ctx, sel_i) == 0 && ig_vgrid_first_visible_row(vg.vg) == 0u,
          "vgrid: Home -> 0 & scrolled to top");

    /* Adversarial 100k Ctrl+A + deep bottom scroll (< 25 us/frame with O(1) hash selection!) */
    ig_input_key(ctx, win, IG_KEY_CHAR + 'a', IG_MOD_CTRL, true, 70u);
    CHECK(ig_selection_count(sel) == 100000u, "vgrid: Ctrl+A selects all 100,000 items");
    float base_sy = 14000.0f * (9.5f + 0.65f) * 14.0f;
    const int frames = 240;
    double t0 = now_us();
    for (int f = 0; f < frames; f++) {
        ig_node_set_scroll(ctx, vg.scroll_box, 0.0f, base_sy + (float)f * 24.0f);
        ig_vgrid_sync(ctx, vg.vg);
    }
    double us_per_frame = (now_us() - t0) / (double)frames;
    double budget_us = is_asan_build() ? 250.0 : 25.0;
    CHECK(ig_vgrid_mounted_count(vg.vg) <= 80u, "vgrid: mounted <= 80 after 100k Ctrl+A scroll");
    CHECK(us_per_frame < budget_us, "vgrid: 100k Ctrl+A bottom-scroll < 25 us/frame");
    printf("  [vgrid 100k + Ctrl+A] cols=%u mounted=%u scroll=%.2f us/frame (budget < %.1f us)\n",
           cols_1280, ig_vgrid_mounted_count(vg.vg), us_per_frame, budget_us);

    /* Shrink regression: 10,000 -> 140 while scrolled to 50,000 px -> NO blank top rows! */
    ig_set(ctx, total, 10000);
    ig_layout_solve(ctx, win);
    ig_node_set_scroll(ctx, vg.scroll_box, 0.0f, 50000.0f);
    ig_vgrid_sync(ctx, vg.vg);
    ig_set(ctx, total, 140);
    ig_layout_solve(ctx, win);
    const ig_layout_out_t *lo = ig_node_get_rect_out(ctx, vg.scroll_box);
    float pitch = (9.5f + 0.65f) * 14.0f;
    uint32_t expected_top = lo ? (uint32_t)floorf(lo->scroll_y / pitch) : 0u;
    CHECK(lo != NULL && lo->scroll_y < 5000.0f, "vgrid: shrink clamped scroll_y cleanly");
    CHECK(ig_vgrid_first_visible_row(vg.vg) <= expected_top && ig_vgrid_mounted_count(vg.vg) >= 20u,
          "vgrid: shrink 10000->140 leaves 0 blank top rows");

    /* Widen regression: 320px scrolled deep -> 1280px -> NO blank top rows! */
    ig_set(ctx, total, 1000);
    ig_win_resize(ctx, win, 320.0f, 620.0f, 1.0f);
    ig_layout_solve(ctx, win);
    uint32_t cols_320 = ig_vgrid_cols(vg.vg);
    CHECK(cols_320 >= 1u && cols_320 <= 2u && cols_320 < cols_1280, "vgrid: 320px collapses cols");
    ig_node_set_scroll(ctx, vg.scroll_box, 0.0f, 80000.0f);
    ig_vgrid_sync(ctx, vg.vg);
    ig_win_resize(ctx, win, 1280.0f, 760.0f, 1.0f);
    ig_layout_solve(ctx, win);
    lo = ig_node_get_rect_out(ctx, vg.scroll_box);
    expected_top = lo ? (uint32_t)floorf(lo->scroll_y / pitch) : 0u;
    CHECK(ig_vgrid_cols(vg.vg) == cols_1280, "vgrid: 1280px restores column count");
    CHECK(ig_vgrid_first_visible_row(vg.vg) <= expected_top && ig_vgrid_mounted_count(vg.vg) >= 30u,
          "vgrid: widen 320->1280 while scrolled deep leaves 0 blank top rows");

    /* Ragged last row Down & PageDown clamping */
    ig_set(ctx, total, (int32_t)(cols_1280 + 3u)); /* row 0 full, row 1 has only 3 items */
    ig_layout_solve(ctx, win);
    ig_selection_select_one(sel, cols_1280 - 1u, vg_test_key(cols_1280 - 1u, NULL));
    ig_input_key(ctx, win, IG_KEY_DOWN, 0u, true, 100u);
    CHECK(ig_get(ctx, sel_i) == (int32_t)(cols_1280 + 2u),
          "vgrid: Down onto ragged last row clamps to N-1");
    ig_input_key(ctx, win, IG_KEY_PAGE_DOWN, 0u, true, 110u);
    CHECK(ig_get(ctx, sel_i) == (int32_t)(cols_1280 + 2u),
          "vgrid: PageDown on ragged last row clamps to N-1");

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
    ig_sig_f32_t  s_huge  = ig_psig_f32(ctx1, p1, "huge_val", 1.0e8f);
    ig_sig_str_t  s_name  = ig_psig_str(ctx1, p1, "profile", "default");

    CHECK(ig_get(ctx1, s_dark) == true && ig_get(ctx1, s_tab) == 2, "psig: defaults bool/i32");
    CHECK(fabsf(ig_get(ctx1, s_split) - 0.35f) < 1e-5f, "psig: default f32");
    CHECK(strcmp(ig_get(ctx1, s_name), "default") == 0, "psig: default str");
    CHECK(store.save_calls == 0, "psig: 0 flushes on initial mount");

    /* Mutate all 5 signals -> each flushes once */
    ig_set(ctx1, s_dark, false);
    ig_set(ctx1, s_tab, 7);
    ig_set(ctx1, s_split, 0.625f);
    ig_set(ctx1, s_huge, 2.0e8f);
    ig_set(ctx1, s_name, "studio-pro");
    CHECK(store.save_calls == 5, "psig: 5 distinct mutations -> 5 flushes");

    /* Identical writes -> 0 extra flushes (including large float 2e8f!) */
    ig_set(ctx1, s_dark, false);
    ig_set(ctx1, s_tab, 7);
    ig_set(ctx1, s_split, 0.625f);
    ig_set(ctx1, s_huge, 2.0e8f);
    ig_set(ctx1, s_name, "studio-pro");
    CHECK(store.save_calls == 5, "psig: identical writes trigger 0 extra flushes");

    /* Child scope disposing BEFORE ig_prefs_close(p1) -> unlinks cleanly, 0 UAF */
    ig_scope_t child_sc = ig_scope_create(ctx1, ig_scope_current(ctx1));
    ig_scope_push(ctx1, child_sc);
    ig_sig_i32_t s_child = ig_psig_i32(ctx1, p1, "child_key", 11);
    ig_set(ctx1, s_child, 22);
    ig_scope_pop(ctx1);
    ig_scope_dispose(ctx1, child_sc);
    CHECK(store.save_calls == 6, "psig: child scope flushed then unlinked");

    /* Regression: ig_prefs_close(p1) BEFORE ctx1 / scope disposal & subsequent ig_set() -> 0 UAF! */
    ig_prefs_close(p1);
    int saves_after_close = store.save_calls;
    ig_set(ctx1, s_dark, true);
    ig_set(ctx1, s_tab, 999);
    ig_set(ctx1, s_split, 0.9f);
    ig_set(ctx1, s_name, "post-close");
    CHECK(store.save_calls == saves_after_close,
          "psig: ig_set after ig_prefs_close is UAF-safe no-op with 0 saves");

    ig_ctx_destroy(ctx1);

    /* Lifecycle 2: reload from persisted store -> pre-close values restored, 0 mount flushes */
    ig_ctx_t *ctx2 = ig_ctx_create();
    ig_ctx_set_backend(ctx2, &vt);
    ig_prefs_t *p2 = ig_prefs_open(ctx2, "com.stonebreak.v5m1a");
    CHECK(p2 != NULL && store.load_calls == 2, "psig: lifecycle 2 opened");

    int saves_before = store.save_calls;
    ig_sig_bool_t r_dark  = ig_psig_bool(ctx2, p2, "dark_mode", true);
    ig_sig_i32_t  r_tab   = ig_psig_i32(ctx2, p2, "active_tab", 2);
    ig_sig_f32_t  r_split = ig_psig_f32(ctx2, p2, "split_ratio", 0.35f);
    ig_sig_f32_t  r_huge  = ig_psig_f32(ctx2, p2, "huge_val", 1.0e8f);
    ig_sig_str_t  r_name  = ig_psig_str(ctx2, p2, "profile", "default");

    CHECK(ig_get(ctx2, r_dark) == false, "psig: roundtrip bool restored");
    CHECK(ig_get(ctx2, r_tab) == 7, "psig: roundtrip i32 restored");
    CHECK(fabsf(ig_get(ctx2, r_split) - 0.625f) < 1e-5f, "psig: roundtrip f32 restored");
    CHECK(fabsf(ig_get(ctx2, r_huge) - 2.0e8f) < 100.0f, "psig: roundtrip large f32 restored");
    CHECK(strcmp(ig_get(ctx2, r_name), "studio-pro") == 0, "psig: roundtrip str restored");
    CHECK(store.save_calls == saves_before, "psig: 0 redundant flushes on reload mount");

    ig_prefs_close(p2);
    ig_ctx_destroy(ctx2);
}

static bool has_audit_code_v5(const ig_audit_report_t *rep, ig_audit_code_t code) {
    for (uint32_t i = 0u; i < rep->count; i++) {
        if (rep->issues[i].code == code) return true;
    }
    return false;
}

static void test_audit_zero_size_popout_scroll_and_diagnose(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "diag-test", 800.0f, 600.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    IG_MOUNT(ctx, root) {
        BOX(.fill = true, .bg_tok = IG_TOK_SURFACE_BASE) {
            /* 1. Collapsed auto outer + pct(100) inner box wrapping sized flow content -> ZERO_SIZE_CONTENT */
            BOX(.pos = IG_POS_ABSOLUTE, .inset = { .left = px(20.0f), .top = px(48.0f) }, .w = px(320.0f),
                .h = ig_auto(), .a11y_label = "WeatherOuter") {
                BOX(.w = pct(100.0f), .h = pct(100.0f), .scroll_y = true,
                    .a11y_label = "WeatherInner") {
                    BOX(.w = px(300.0f), .h = px(44.0f), .bg_tok = IG_TOK_SURFACE_CARD,
                        .inner_rim = 0.15f);
                }
            }
            /* 2. Intentional px(0) collapsed disclosure -> MUST NOT false-positive */
            BOX(.w = px(200.0f), .h = px(0.0f), .clip_overflow = true, .a11y_label = "IntentionalZero") {
                BOX(.w = px(180.0f), .h = px(40.0f));
            }
            /* 3. Floating popout scrolling by 28px despite >400px room below -> FIT_POPOUT_SCROLL */
            BOX(.pos = IG_POS_ABSOLUTE, .inset = { .left = px(380.0f), .top = px(48.0f) },
                .w = px(320.0f), .h = px(120.0f),
                .scroll_y = true, .z_index = 580, .bg_tok = IG_TOK_SURFACE_POPOVER,
                .elev = IG_ELEV_3, .inner_rim = 0.15f,
                .role = IG_A11Y_ROLE_DIALOG, .a11y_label = "ElsewhenPop") {
                BOX(.w = px(280.0f), .h = px(148.0f));
            }
            /* 4. Floating menu with scroll -> MUST NOT false-positive FIT_POPOUT_SCROLL */
            BOX(.pos = IG_POS_ABSOLUTE, .inset = { .left = px(380.0f), .top = px(200.0f) },
                .w = px(220.0f), .h = px(100.0f),
                .scroll_y = true, .z_index = 600, .bg_tok = IG_TOK_SURFACE_POPOVER,
                .elev = IG_ELEV_3, .inner_rim = 0.15f,
                .role = IG_A11Y_ROLE_MENU, .a11y_label = "IntentionalMenu") {
                BOX(.w = px(200.0f), .h = px(128.0f));
            }
        }
    }
    ig_layout_solve(ctx, win);

    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    (void)ig_audit_window(ctx, win, &rep);
    CHECK(has_audit_code_v5(&rep, IG_AUDIT_ZERO_SIZE_CONTENT),
          "diagnose: collapsed auto+scroll_y box triggers ZERO_SIZE_CONTENT");
    CHECK(has_audit_code_v5(&rep, IG_AUDIT_FIT_POPOUT_SCROLL),
          "diagnose: under-sized scrolling popout triggers FIT_POPOUT_SCROLL");
    uint32_t zero_cnt = 0u, pop_cnt = 0u;
    for (uint32_t i = 0u; i < rep.count; i++) {
        if (rep.issues[i].code == IG_AUDIT_ZERO_SIZE_CONTENT) zero_cnt++;
        if (rep.issues[i].code == IG_AUDIT_FIT_POPOUT_SCROLL) pop_cnt++;
    }
    CHECK(zero_cnt == 1u, "diagnose: explicit px(0) disclosure does not false-positive ZERO_SIZE_CONTENT");
    CHECK(pop_cnt == 1u,  "diagnose: IG_A11Y_ROLE_MENU does not false-positive FIT_POPOUT_SCROLL");
    ig_audit_report_free(&rep);

    ig_str_buf_t diag;
    ig_str_buf_init(&diag, ig_alloc_default());
    bool dok = ig_a11y_dump_diagnose_json(ctx, win, "#/bar", 3u, &diag);
    const char *js = ig_str_buf_cstr(&diag);
    CHECK(dok && js != NULL, "diagnose: ig_a11y_dump_diagnose_json succeeds");
    CHECK(strstr(js, "\"route\":\"#/bar\"") != NULL &&
          strstr(js, "\"ElsewhenPop\"") != NULL &&
          strstr(js, "\"ZERO_SIZE_CONTENT\"") != NULL &&
          strstr(js, "\"FIT_POPOUT_SCROLL\"") != NULL,
          "diagnose: 1-call JSON embeds route, overlays, scroll, zero_size, and audit");
    ig_str_buf_free(&diag);
    ig_ctx_destroy(ctx);
}

static void test_popover_hover_card_and_json(void) {
    /* 1. Zero-alloc ig_json.h reader */
    const char *wire =
        "{\"type\":\"state\",\"playing\":true,\"pos\":42.75,\"idx\":-7,"
        "\"track\":{\"title\":\"Night\\nDrive \\u266B\",\"artist\":\"Ogre\\u0020Labs\"},"
        "\"queue\":[{\"id\":101},{\"id\":202},{\"id\":303}]}";
    ig_jval_t root = ig_json_parse_cstr(wire);
    CHECK(ig_json_is_valid(root) && root.type == IG_JSON_OBJECT, "ig_json: parses root object");
    CHECK(ig_json_str_eq(ig_json_get(root, "type"), "state"), "ig_json: zero-copy str_eq match");
    CHECK(ig_json_bool(ig_json_get(root, "playing"), false) == true, "ig_json: bool true");
    CHECK(fabs(ig_json_f64(ig_json_get(root, "pos"), 0.0) - 42.75) < 1e-6, "ig_json: f64 parse");
    CHECK(ig_json_i64(ig_json_get(root, "idx"), 0) == -7, "ig_json: signed i64 parse");

    char tbuf[64] = "", abuf[64] = "";
    ig_jval_t tr = ig_json_get(root, "track");
    CHECK(ig_json_str(ig_json_get(tr, "title"), tbuf, sizeof(tbuf)) &&
          strstr(tbuf, "Night\nDrive ") != NULL && (unsigned char)tbuf[strlen(tbuf) - 1] == 0xABu,
          "ig_json: unescapes newline + \\u266B UTF-8");
    CHECK(strcmp(ig_json_str_or(ig_json_get(tr, "artist"), abuf, sizeof(abuf), "?"), "Ogre Labs") == 0,
          "ig_json: unescapes \\u0020");
    CHECK(!ig_json_str(ig_json_get(tr, "missing"), abuf, sizeof(abuf)) && strcmp(abuf, "Ogre Labs") == 0,
          "ig_json: missing field leaves destination buffer untouched");

    ig_jval_t q = ig_json_get(root, "queue");
    size_t cur = 0u;
    ig_jval_t el;
    int64_t sum = 0;
    uint32_t cnt = 0u;
    while (ig_json_arr_next(q, &cur, &el)) {
        sum += ig_json_i64(ig_json_get(el, "id"), 0);
        cnt++;
    }
    CHECK(cnt == 3u && sum == 606, "ig_json: arr_next iterates all 3 items");

    /* 2. POPOVER expand-first + edge-only auto-scroll + IG_CENTER + HOVER_CARD 420ms delay */
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "PopTest", 800.0f, 500.0f, 1.0f);
    ig_sig_bool_t pop_open = ig_tsig_bool(ctx, false);
    ig_sig_bool_t hov_open = ig_tsig_bool(ctx, false);
    ig_node_t pill = IG_NODE_NULL, pop = IG_NODE_NULL, hc = IG_NODE_NULL;

    MOUNT_WIN(ctx, win) {
        COL(.fill = true, .align_x = IG_CENTER, .pad = pad_rem(0.5f)) {
            BOX(.w = px(120.0f), .h = px(32.0f), .interactive = true,
                .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 1.0f,
                .a11y_label = "Media pill") {
                pill = ig_builder_parent(ctx);
                TEXT("Now Playing");
            }
            HOVER_CARD(.anchor = pill, .align = IG_CENTER, .delay_ms = 420u,
                       .suppress_sig = pop_open.sig, .open_sig = hov_open.sig) {
                hc = ig_builder_parent(ctx);
                TEXT("Hover Track Preview");
            }
            POPOVER(.anchor = pill, .align = IG_CENTER, .w = px(300.0f),
                    .open = pop_open.sig, .frameless = true, .auto_toggle = true) {
                pop = ig_builder_parent(ctx);
                BOX(.dir = IG_DIR_COL, .w = pct(100.0f), .h = px(260.0f),
                    .bg_tok = IG_TOK_SURFACE_POPOVER, .radius_rem = 0.85f, .elev = IG_ELEV_3) {
                    TEXT("Mini Player Body");
                }
            }
        }
    }
    ig_layout_solve(ctx, win);
    (void)ig_timers_tick(ctx, 10u);

    /* Hover pill -> before 420ms hidden; at 440ms visible & centered! */
    ig_rect_t pr = ig_node_rect(ctx, pill);
    float px_mid = pr.x + pr.w * 0.5f;
    float py_mid = pr.y + pr.h * 0.5f;
    ig_input_pointer_move(ctx, win, px_mid, py_mid, 10u);
    (void)ig_timers_tick(ctx, 200u);
    CHECK(!ig_get(ctx, hov_open), "HOVER_CARD stays hidden at 190ms (< 420ms)");
    (void)ig_timers_tick(ctx, 440u);
    ig_layout_solve(ctx, win);
    CHECK(ig_get(ctx, hov_open), "HOVER_CARD opens after 420ms hover delay");
    ig_rect_t hcr = ig_node_rect(ctx, hc);
    CHECK(fabsf((hcr.x + hcr.w * 0.5f) - px_mid) < 1.5f,
          "HOVER_CARD centers horizontally under pill");

    /* Click pill -> auto_toggle opens POPOVER and suppress_sig immediately hides HOVER_CARD */
    ig_input_pointer_down(ctx, win, px_mid, py_mid, IG_MOUSE_LEFT, 450u);
    ig_input_pointer_up(ctx, win, px_mid, py_mid, IG_MOUSE_LEFT, 460u);
    ig_layout_solve(ctx, win);
    CHECK(ig_get(ctx, pop_open) && !ig_get(ctx, hov_open),
          "Clicking pill opens POPOVER and immediately suppresses HOVER_CARD");

    const ig_layout_out_t *popo = ig_node_get_rect_out(ctx, pop);
    CHECK(popo != NULL && fabsf(popo->rect.w - 300.0f) < 1.0f && fabsf(popo->rect.h - 260.0f) < 1.0f,
          "Expand-first POPOVER sizes to exact 300x260 natural content");
    CHECK(fabsf((popo->rect.x + popo->rect.w * 0.5f) - px_mid) < 1.5f,
          "POPOVER(.align = IG_CENTER) centers horizontally under pill");
    CHECK(!ig_node_get_layout(ctx, pop)->scroll_y && (popo->content_h - popo->rect.h) <= 0.5f,
          "Expand-first POPOVER has 0 scrollbar when natural height fits viewport");

    /* Shrink viewport height to 220px -> POPOVER clamps at portal edge & auto-enables vertical scroll! */
    ig_win_resize(ctx, win, 800.0f, 220.0f, 1.0f);
    ig_layout_solve(ctx, win);
    popo = ig_node_get_rect_out(ctx, pop);
    CHECK(popo->rect.h < 220.0f && ig_node_get_layout(ctx, pop)->scroll_y &&
          (popo->content_h - popo->rect.h) > 40.0f,
          "POPOVER clamps at viewport edge and auto-enables vertical scroll");

    /* Expand viewport back to 500px -> scrollbar disappears again! */
    ig_win_resize(ctx, win, 800.0f, 500.0f, 1.0f);
    ig_layout_solve(ctx, win);
    popo = ig_node_get_rect_out(ctx, pop);
    CHECK(fabsf(popo->rect.h - 260.0f) < 1.0f && !ig_node_get_layout(ctx, pop)->scroll_y,
          "POPOVER restores unconstrained natural height with 0 scroll on viewport expand");

    ig_ctx_destroy(ctx);
}

int main(void) {
    printf("=== Igni v0.5.0-M1A Core & Regression Suite ===\n");
    test_formatted_signals();
    test_keymap_parsing_and_dispatch();
    test_keymap_projections_and_uaf_safety();
    test_selection_and_for_slice();
    test_vgrid_100k_and_scroll_clamp();
    test_persistent_signals();
    test_audit_zero_size_popout_scroll_and_diagnose();
    test_popover_hover_card_and_json();
    printf("=== Results: %d/%d passed (%d failed) ===\n",
           g_checks - g_fails, g_checks, g_fails);
    return g_fails == 0 ? 0 : 1;
}
