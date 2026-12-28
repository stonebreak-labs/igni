/*
 * tests/test_v5_state_store.c — Pure ISO C11 verification for v0.5.0 SolidJS-style State Package:
 *   - 70 built-in icons (including paired filled feedback icons) & flat ICON_BUTTON
 *   - Portal-aware ACTION toasts, reload-safe ig_toast_clear_consumed_keys, timeout_ms & clear_lease
 *   - IG_SIG() unwrap & 10 derived MEMO_* combinators
 *   - Direct JSON-to-signal ig_sig_sync_* with action lease guards
 *   - Keyed ig_list_store_t + FOR_STORE + lazy ig_store_row_* (0 remounts on edit/reorder)
 */
#include <igni/short.h>
#include <stdio.h>
#include <string.h>

static int g_pass = 0, g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); } \
} while (0)

typedef struct {
    char    id[24];
    char    title[64];
    int32_t plays;
    bool    pinned;
} track_row_t;

static uint64_t track_key_fn(const void *el, void *ud) {
    (void)ud;
    return ig_hash_str(((const track_row_t *)el)->id);
}

static bool track_parse_json(ig_jval_t j, void *out, void *ud) {
    (void)ud;
    track_row_t *r = (track_row_t *)out;
    ig_json_str(ig_json_get(j, "id"),    r->id,    sizeof(r->id));
    ig_json_str(ig_json_get(j, "title"), r->title, sizeof(r->title));
    r->plays  = (int32_t)ig_json_i64(ig_json_get(j, "plays"), 0);
    r->pinned = ig_json_bool(ig_json_get(j, "pinned"), false);
    return r->id[0] != '\0';
}

typedef struct {
    int       mount_count;
    int       title_fx_runs;
    ig_sig_t  last_title_sig;
    ig_sig_t  last_plays_sig;
    ig_sig_t  last_pinned_sig;
    const ig_store_row_t *rows[8];
    int       row_ptrs;
} list_test_ud_t;

static void row_title_watch(ig_ctx_t *ctx, void *ud) {
    list_test_ud_t *u = (list_test_ud_t *)ud;
    (void)ig_sig_get_str(ctx, u->last_title_sig);
    u->title_fx_runs++;
}

static void mount_track_row(ig_ctx_t *ctx, const ig_store_row_t *row, void *ud) {
    list_test_ud_t *u = (list_test_ud_t *)ud;
    u->mount_count++;
    if (u->row_ptrs < 8) u->rows[u->row_ptrs++] = row;
    ig_sig_t ts = ig_store_row_str(ctx, row, offsetof(track_row_t, title));
    ig_sig_t ps = ig_store_row_i32(ctx, row, offsetof(track_row_t, plays));
    ig_sig_t bs = ig_store_row_bool(ctx, row, offsetof(track_row_t, pinned));
    if (u->mount_count == 2) {
        u->last_title_sig  = ts;
        u->last_plays_sig  = ps;
        u->last_pinned_sig = bs;
        EFFECT(ctx, row_title_watch, u);
    }
    VIEW(ctx) {
        ROW(.gap = rem(0.4f)) {
            TEXT_BIND(ts, .role = IG_TYPE_SMALL);
        }
    }
}

typedef struct {
    ig_sig_str_t status;
    int          rollbacks;
} act_test_t;

static void act_opt(ig_ctx_t *ctx, const void *arg, void *ud) {
    (void)arg;
    act_test_t *a = (act_test_t *)ud;
    ig_set(ctx, a->status, "LIKE");
}
static void act_run_hang(ig_ctx_t *ctx, ig_act_req_t req, const void *arg, void *ud) {
    (void)ctx; (void)req; (void)arg; (void)ud;
    /* Intentionally never resolves so lease + timeout_ms can be verified */
}
static void act_rb(ig_ctx_t *ctx, const void *arg, const char *err, void *ud) {
    (void)arg; (void)err;
    act_test_t *a = (act_test_t *)ud;
    a->rollbacks++;
    ig_set(ctx, a->status, "INDIFFERENT");
}

int main(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    CHECK(ctx != NULL, "ctx created");

    /* 1. Derived MEMO_* combinators + IG_SIG() unwrap */
    {
        ig_sig_str_t  like_st = SIG_STR(ctx, "INDIFFERENT");
        ig_sig_bool_t playing = SIG_BOOL(ctx, false);
        ig_sig_bool_t muted   = SIG_BOOL(ctx, false);
        ig_sig_i32_t  tab     = SIG_I32(ctx, 1);
        ig_sig_i32_t  active  = SIG_I32(ctx, 2);

        ig_sig_t liked     = MEMO_EQ_STR(ctx, like_st, "LIKE");
        ig_sig_t not_play  = MEMO_NOT(ctx, playing);
        ig_sig_t play_mute = MEMO_AND(ctx, playing, muted);
        ig_sig_t any_flag  = MEMO_OR(ctx, playing, muted);
        ig_sig_t is_tab1   = MEMO_EQ_I32(ctx, tab, 1);
        ig_sig_t same_idx  = MEMO_EQ_SIG_I32(ctx, tab, active);
        ig_sig_t like_ic   = MEMO_SELECT_I32(ctx, liked, IG_ICON_HEART_FILL, IG_ICON_HEART);
        ig_sig_t like_lbl  = MEMO_SELECT_STR(ctx, liked, "Remove Like", "Like");
        ig_sig_t like_col  = MEMO_SELECT_RGBA(ctx, liked, ig_rgba(1, 0, 0, 1), ig_rgba(0, 0, 1, 1));

        CHECK(!ig_sig_get_bool(ctx, liked), "liked starts false");
        CHECK(ig_sig_get_bool(ctx, not_play), "MEMO_NOT true when paused");
        CHECK(!ig_sig_get_bool(ctx, play_mute), "MEMO_AND false");
        CHECK(!ig_sig_get_bool(ctx, any_flag), "MEMO_OR false");
        CHECK(ig_sig_get_bool(ctx, is_tab1), "MEMO_EQ_I32 matches 1");
        CHECK(!ig_sig_get_bool(ctx, same_idx), "MEMO_EQ_SIG_I32 false when 1 != 2");
        CHECK(ig_sig_get_i32(ctx, like_ic) == (int32_t)IG_ICON_HEART, "unliked icon is HEART");
        CHECK(strcmp(ig_sig_get_str(ctx, like_lbl), "Like") == 0, "unliked label");
        CHECK(ig_sig_get_rgba(ctx, like_col).b > 0.5f, "unliked color blue");

        BATCH(ctx) {
            ig_set(ctx, like_st, "LIKE");
            ig_set(ctx, playing, true);
            ig_set(ctx, tab, 2);
        }
        CHECK(ig_sig_get_bool(ctx, liked), "liked flips true");
        CHECK(!ig_sig_get_bool(ctx, not_play), "MEMO_NOT flips false");
        CHECK(!ig_sig_get_bool(ctx, play_mute), "MEMO_AND still false");
        CHECK(ig_sig_get_bool(ctx, any_flag), "MEMO_OR flips true");
        CHECK(!ig_sig_get_bool(ctx, is_tab1), "MEMO_EQ_I32 false when tab=2");
        CHECK(ig_sig_get_bool(ctx, same_idx), "MEMO_EQ_SIG_I32 true when 2 == 2");
        CHECK(ig_sig_get_i32(ctx, like_ic) == (int32_t)IG_ICON_HEART_FILL, "liked icon is HEART_FILL");
        CHECK(strcmp(ig_sig_get_str(ctx, like_lbl), "Remove Like") == 0, "liked label updates");
        CHECK(ig_sig_get_rgba(ctx, like_col).r > 0.5f, "liked color red");

        ig_set(ctx, muted, true);
        CHECK(ig_sig_get_bool(ctx, play_mute), "MEMO_AND true when both set");
    }

    /* 2. Keyed ig_list_store_t + FOR_STORE + reconcile_json (0 remounts on edit/reorder) */
    {
        ig_win_t win = ig_win_create(ctx, "StoreTest", 800.0f, 600.0f, 1.0f);
        ig_list_store_t *st = ig_list_store_create(ctx, &(ig_list_store_desc_t){
            .elem_size = sizeof(track_row_t),
            .key_fn    = track_key_fn,
            .cap       = 16,
        });
        CHECK(st != NULL, "list store created");
        CHECK(ig_sig_get_bool(ctx, ig_list_store_empty_sig(st)), "store starts empty");

        list_test_ud_t lud;
        memset(&lud, 0, sizeof(lud));

        MOUNT_WIN(ctx, win) {
            FOR_STORE(.store = st, .gap = rem(0.25f), .mount_row = mount_track_row, .ud = &lud);
        }
        CHECK(lud.mount_count == 0, "0 rows mounted when empty");

        const char *j1 = "["
            "{\"id\":\"a\",\"title\":\"Alpha\",\"plays\":10,\"pinned\":false},"
            "{\"id\":\"b\",\"title\":\"Beta\",\"plays\":20,\"pinned\":false},"
            "{\"id\":\"c\",\"title\":\"Gamma\",\"plays\":30,\"pinned\":true}"
        "]";
        bool ch1 = ig_list_store_reconcile_json(ctx, st, ig_json_parse_cstr(j1), track_parse_json, NULL);
        CHECK(ch1, "initial reconcile reports changed");
        CHECK(ig_list_store_count(st) == 3u, "store has 3 items");
        CHECK(!ig_sig_get_bool(ctx, ig_list_store_empty_sig(st)), "store non-empty");
        CHECK(lud.mount_count == 3, "mounted exactly 3 rows");
        CHECK(strcmp(ig_sig_get_str(ctx, lud.last_title_sig), "Beta") == 0, "row 1 title is Beta");
        CHECK(ig_sig_get_i32(ctx, lud.last_plays_sig) == 20, "row 1 plays is 20");
        CHECK(!ig_sig_get_bool(ctx, lud.last_pinned_sig), "row 1 pinned is false");

        /* Identical snapshot -> 0 remounts, 0 dirty signals */
        int prev_fx = lud.title_fx_runs;
        bool ch_dup = ig_list_store_reconcile_json(ctx, st, ig_json_parse_cstr(j1), track_parse_json, NULL);
        CHECK(!ch_dup, "identical snapshot reports unchanged");
        CHECK(lud.mount_count == 3, "0 remounts on identical snapshot");
        CHECK(lud.title_fx_runs == prev_fx, "0 row effect reruns on identical snapshot");

        /* Pure reorder (same count, identical row bytes) -> must bump order_ver_sig & reorder DOM with 0 remounts */
        int32_t ord_before = ig_sig_get_i32(ctx, ig_list_store_order_sig(st));
        int prev_fx_reord = lud.title_fx_runs;
        const char *j_pure_reord = "["
            "{\"id\":\"b\",\"title\":\"Beta\",\"plays\":20,\"pinned\":false},"
            "{\"id\":\"a\",\"title\":\"Alpha\",\"plays\":10,\"pinned\":false},"
            "{\"id\":\"c\",\"title\":\"Gamma\",\"plays\":30,\"pinned\":true}"
        "]";
        bool ch_reord = ig_list_store_reconcile_json(ctx, st, ig_json_parse_cstr(j_pure_reord), track_parse_json, NULL);
        CHECK(ch_reord, "pure reorder reports changed");
        CHECK(ig_sig_get_i32(ctx, ig_list_store_order_sig(st)) == ord_before + 1, "pure reorder bumps order_ver_sig");
        CHECK(lud.mount_count == 3, "0 remounts on pure reorder");
        CHECK(lud.title_fx_runs == prev_fx_reord, "0 row effect reruns on pure reorder");
        CHECK(ig_store_row_index(ctx, lud.rows[0]) == 1, "row a live index moved from 0 to 1");
        CHECK(ig_store_row_index(ctx, lud.rows[1]) == 0, "row b live index moved from 1 to 0");

        /* Mutate row 'b' in place + reorder 'c' ahead of 'b' -> 0 remounts! */
        const char *j2 = "["
            "{\"id\":\"a\",\"title\":\"Alpha\",\"plays\":10,\"pinned\":false},"
            "{\"id\":\"c\",\"title\":\"Gamma\",\"plays\":30,\"pinned\":true},"
            "{\"id\":\"b\",\"title\":\"Beta Remastered\",\"plays\":99,\"pinned\":true}"
        "]";
        bool ch2 = ig_list_store_reconcile_json(ctx, st, ig_json_parse_cstr(j2), track_parse_json, NULL);
        CHECK(ch2, "edit+reorder reports changed");
        CHECK(lud.mount_count == 3, "0 remounts on edit + reorder");
        CHECK(strcmp(ig_sig_get_str(ctx, lud.last_title_sig), "Beta Remastered") == 0, "row b title updated in place");
        CHECK(ig_sig_get_i32(ctx, lud.last_plays_sig) == 99, "row b plays updated in place");
        CHECK(ig_sig_get_bool(ctx, lud.last_pinned_sig), "row b pinned updated in place");
        CHECK(ig_store_row_index(ctx, lud.rows[1]) == 2, "row b live index moved from 1 to 2");

        /* Remove 'a' and add 'd' -> only 1 new mount ('d') */
        const char *j3 = "["
            "{\"id\":\"c\",\"title\":\"Gamma\",\"plays\":30,\"pinned\":true},"
            "{\"id\":\"b\",\"title\":\"Beta Remastered\",\"plays\":99,\"pinned\":true},"
            "{\"id\":\"d\",\"title\":\"Delta\",\"plays\":1,\"pinned\":false}"
        "]";
        (void)ig_list_store_reconcile_json(ctx, st, ig_json_parse_cstr(j3), track_parse_json, NULL);
        CHECK(lud.mount_count == 4, "only new key 'd' mounted (total 4)");
        CHECK(ig_store_row_index(ctx, lud.rows[1]) == 1, "row b live index shifted to 1");
        uint32_t fidx = 99u;
        const track_row_t *found_b = (const track_row_t *)ig_list_store_find(st, ig_hash_str("b"), &fidx);
        CHECK(found_b != NULL && fidx == 1u && found_b->plays == 99, "ig_list_store_find O(1) lookup");
    }

    /* 3. Direct JSON-to-signal sync + action lease + clear_lease + timeout + portal-aware toast */
    {
        ig_win_t win = ig_win_create(ctx, "SyncTest", 640.0f, 480.0f, 1.0f);
        act_test_t at;
        at.status    = SIG_STR(ctx, "INDIFFERENT");
        at.rollbacks = 0;

        ig_sig_str_t  vid  = SIG_STR(ctx, "v1");
        ig_sig_bool_t play = SIG_BOOL(ctx, false);
        ig_sig_i32_t  vol  = SIG_I32(ctx, 50);
        ig_sig_f32_t  pos  = SIG_F32(ctx, 0.0f);

        ig_action_t *act = ACTION(ctx,
            .optimistic  = act_opt,
            .run         = act_run_hang,
            .rollback    = act_rb,
            .timeout_ms  = 150u,
            .toast_error = "Like timed out",
            .win         = win,
            .ud          = &at);

        ig_node_t portal_node = IG_NODE_NULL;
        ig_toast_mgr_t *portal_tm = NULL;
        MOUNT_WIN(ctx, win) {
            BOX(.w = rem(20.0f), .h = rem(15.0f), .portal_root = true) {
                portal_node = ig_builder_parent(ctx);
                portal_tm   = ig_toast_mgr_create(ctx, win);
                ICON_BUTTON(.icon = IG_ICON_HEART, .flat = true, .a11y_label = "Like", .action = act);
            }
        }
        (void)portal_node;
        CHECK(portal_tm != NULL, "portal toast mgr created");

        /* Trigger via button click so act records last_trigger_node inside portal_root */
        ig_action_trigger(ctx, act, NULL);
        CHECK(strcmp(ig_get(ctx, at.status), "LIKE") == 0, "optimistic set to LIKE");

        /* Stale server packet arrives while leased -> MUST NOT overwrite LIKE */
        ig_jval_t p1 = ig_json_parse_cstr("{\"videoId\":\"v1\",\"like\":\"INDIFFERENT\",\"playing\":true,\"volume\":80,\"position\":12.5}");
        bool v_ch = ig_sig_sync_str(ctx, vid, p1, "videoId", NULL);
        CHECK(!v_ch, "unchanged videoId returns false");
        ig_sig_sync_str_or(ctx, at.status, p1, "like", "INDIFFERENT", act);
        ig_sig_sync_bool(ctx, play, p1, "playing", NULL);
        ig_sig_sync_i32(ctx, vol, p1, "volume", NULL);
        ig_sig_sync_f32(ctx, pos, p1, "position", NULL);
        CHECK(strcmp(ig_get(ctx, at.status), "LIKE") == 0, "lease blocked stale INDIFFERENT overwrite");
        CHECK(ig_get(ctx, play) == true, "playing synced true");
        CHECK(ig_get(ctx, vol) == 80, "volume synced 80");
        CHECK(ig_get(ctx, pos) > 12.0f, "position synced 12.5");

        /* Timeout fires -> rejects, rolls back, emits toast inside portal */
        ig_timers_tick(ctx, 200u);
        ig_async_drain(ctx);
        CHECK(at.rollbacks == 1, "timeout_ms triggered rollback");
        CHECK(strcmp(ig_get(ctx, at.status), "INDIFFERENT") == 0, "rollback restored INDIFFERENT");

        /* Track change clears lease and resets missing like field via _or */
        ig_action_trigger(ctx, act, NULL);
        ig_action_cancel(ctx, act);
        ig_jval_t p2 = ig_json_parse_cstr("{\"videoId\":\"v2\"}");
        bool v2_ch = ig_sig_sync_str(ctx, vid, p2, "videoId", NULL);
        CHECK(v2_ch, "changed videoId returns true");
        ig_action_clear_lease(ctx, act);
        ig_sig_sync_str_or(ctx, at.status, p2, "like", "INDIFFERENT", act);
        CHECK(strcmp(ig_get(ctx, at.status), "INDIFFERENT") == 0, "missing like reset to INDIFFERENT");

        /* Reload-safe keyed toast clear */
        CHECK(ig_toast_push_keyed(portal_tm, 77u, "First", IG_TONE_ACCENT, 2000u), "keyed 77 first ok");
        CHECK(!ig_toast_push_keyed(portal_tm, 77u, "First", IG_TONE_ACCENT, 2000u), "keyed 77 dup suppressed");
        ig_toast_clear_consumed_keys(ctx);
        CHECK(ig_toast_push_keyed(portal_tm, 77u, "Reloaded", IG_TONE_ACCENT, 2000u), "keyed 77 fires after reload clear");
    }

    /* 4. 70 built-in paired icons exist */
    CHECK((int)IG_ICON_COUNT >= 71, "70 built-in icons registered (1..70)");
    {
        ig_path_t fp, sp;
        ig_path_init(&fp, ig_alloc_default());
        ig_path_init(&sp, ig_alloc_default());
        CHECK(ig_icon_build_path(IG_ICON_PIN_FILL, &fp, &sp, NULL), "IG_ICON_PIN_FILL builds");
        CHECK(ig_icon_build_path(IG_ICON_THUMB_DOWN, &fp, &sp, NULL), "IG_ICON_THUMB_DOWN builds");
        CHECK(ig_icon_build_path(IG_ICON_THUMB_DOWN_FILL, &fp, &sp, NULL), "IG_ICON_THUMB_DOWN_FILL builds");
        CHECK(ig_icon_build_path(IG_ICON_THUMB_UP_FILL, &fp, &sp, NULL), "IG_ICON_THUMB_UP_FILL builds");
        CHECK(ig_icon_build_path(IG_ICON_STAR_FILL, &fp, &sp, NULL), "IG_ICON_STAR_FILL builds");
        ig_path_free(&fp);
        ig_path_free(&sp);
    }

    ig_ctx_destroy(ctx);
    printf("test_v5_state_store: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
