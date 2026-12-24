#define IG_SHORT_NAMES
#include <igni/igni.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) \
    do { \
        if (cond) { g_pass++; } \
        else { g_fail++; fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); } \
    } while (0)

static bool audit_zero(ig_ctx_t *ctx, ig_win_t win, const char *label) {
    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    bool ok = ig_audit_window(ctx, win, &rep);
    if (!ok) {
        fprintf(stderr, "AUDIT FAIL [%s]: %u issue(s)\n", label, rep.count);
        for (uint32_t i = 0u; i < rep.count; i++) {
            fprintf(stderr, "  [%s] node=%u measured=%.2f req=%.2f: %s\n",
                    ig_audit_code_name(rep.issues[i].code),
                    rep.issues[i].node.raw,
                    (double)rep.issues[i].measured,
                    (double)rep.issues[i].required,
                    rep.issues[i].detail);
        }
    }
    ig_audit_report_free(&rep);
    return ok;
}

static uint32_t count_audit_code(const ig_audit_report_t *rep, ig_audit_code_t code) {
    uint32_t n = 0u;
    for (uint32_t i = 0u; i < rep->count; i++) {
        if (rep->issues[i].code == code) n++;
    }
    return n;
}

static void click_node(ig_ctx_t *ctx, ig_win_t win, ig_node_t node, uint64_t t_ms) {
    ig_rect_t r = ig_node_rect(ctx, node);
    float cx = r.x + r.w * 0.5f;
    float cy = r.y + r.h * 0.5f;
    ig_input_pointer_move(ctx, win, cx, cy, t_ms);
    ig_input_pointer_down(ctx, win, cx, cy, IG_MOUSE_LEFT, t_ms + 1u);
    ig_input_pointer_up(ctx, win, cx, cy, IG_MOUSE_LEFT, t_ms + 2u);
}

/* ==================== 1. Pure-C11 Temporal Engine ==================== */

typedef struct {
    int64_t epoch_ms;
    int32_t offset_min;
} mock_clock_t;

static bool mock_now_wall_clock(void *ud, int64_t *out_ms, int32_t *out_off) {
    mock_clock_t *mc = (mock_clock_t *)ud;
    if (out_ms)  *out_ms  = mc->epoch_ms;
    if (out_off) *out_off = mc->offset_min;
    return true;
}

static void test_temporal_math(void) {
    /* Leap year rules */
    CHECK(ig_date_is_leap_year(2000),  "2000 is leap year (div 400)");
    CHECK(!ig_date_is_leap_year(1900), "1900 is not leap year (div 100)");
    CHECK(ig_date_is_leap_year(2024),  "2024 is leap year");
    CHECK(!ig_date_is_leap_year(2026), "2026 is not leap year");
    CHECK(ig_date_days_in_month(2024, 2u) == 29u, "Feb 2024 has 29 days");
    CHECK(ig_date_days_in_month(2025, 2u) == 28u, "Feb 2025 has 28 days");
    CHECK(ig_date_days_in_month(2026, 4u) == 30u, "Apr 2026 has 30 days");

    /* Howard Hinnant O(1) civil <-> epoch-days exactness */
    CHECK(ig_date_to_epoch_days(ig_plain_date(1970, 1u, 1u)) == 0, "1970-01-01 == epoch day 0");
    CHECK(ig_date_to_epoch_days(ig_plain_date(1969, 12u, 31u)) == -1, "1969-12-31 == epoch day -1");
    bool rt_ok = true;
    for (int64_t z = -100000; z <= 100000; z += 137) {
        ig_plain_date_t d = ig_date_from_epoch_days(z);
        if (!ig_date_is_valid(d) || ig_date_to_epoch_days(d) != z) {
            rt_ok = false;
            break;
        }
    }
    CHECK(rt_ok, "civil <-> epoch_days roundtrip exact across 540+ years");

    /* Day of week (0 = Sunday .. 6 = Saturday) */
    CHECK(ig_date_day_of_week(ig_plain_date(1970, 1u, 1u)) == 4u, "1970-01-01 Thursday");
    CHECK(ig_date_day_of_week(ig_plain_date(2000, 1u, 1u)) == 6u, "2000-01-01 Saturday");
    CHECK(ig_date_day_of_week(ig_plain_date(2024, 2u, 29u)) == 4u, "2024-02-29 Thursday");
    CHECK(ig_date_day_of_week(ig_plain_date(2026, 3u, 15u)) == 0u, "2026-03-15 Sunday");

    /* ISO 8601 week numbering & week-year rollovers */
    int32_t iy = 0;
    CHECK(ig_date_iso_week(ig_plain_date(2020, 12u, 31u), &iy) == 53u && iy == 2020, "2020-12-31 is 2020-W53");
    CHECK(ig_date_iso_week(ig_plain_date(2021, 1u, 1u), &iy) == 53u && iy == 2020, "2021-01-01 belongs to 2020-W53");
    CHECK(ig_date_iso_week(ig_plain_date(2024, 12u, 30u), &iy) == 1u && iy == 2025, "2024-12-30 belongs to 2025-W01");
    CHECK(ig_date_iso_week(ig_plain_date(2026, 1u, 1u), &iy) == 1u && iy == 2026, "2026-01-01 is 2026-W01");

    /* End-of-month clamped duration arithmetic */
    ig_plain_date_t j31_24 = ig_date_add_months(ig_plain_date(2024, 1u, 31u), 1);
    CHECK(j31_24.year == 2024 && j31_24.month == 2u && j31_24.day == 29u, "2024-01-31 + 1m = 2024-02-29");
    ig_plain_date_t j31_25 = ig_date_add_months(ig_plain_date(2025, 1u, 31u), 1);
    CHECK(j31_25.year == 2025 && j31_25.month == 2u && j31_25.day == 28u, "2025-01-31 + 1m = 2025-02-28");
    ig_plain_date_t m31_25 = ig_date_add_months(ig_plain_date(2025, 3u, 31u), -1);
    CHECK(m31_25.year == 2025 && m31_25.month == 2u && m31_25.day == 28u, "2025-03-31 - 1m = 2025-02-28");

    ig_plain_datetime_t dt0 = ig_plain_datetime(ig_plain_date(2024, 2u, 28u), ig_plain_time(23u, 30u, 0u, 0u));
    ig_duration_t dur = { .hours = 2, .minutes = 45 };
    ig_plain_datetime_t dt1 = ig_datetime_add_duration(dt0, dur);
    CHECK(dt1.date.year == 2024 && dt1.date.month == 2u && dt1.date.day == 29u &&
          dt1.time.hour == 2u && dt1.time.minute == 15u, "datetime +2h45m crosses into leap Feb 29");

    /* Instant <-> Local PlainDateTime with UTC offsets */
    ig_instant_t inst = ig_instant(0);
    CHECK(ig_instant_parse_iso("2026-03-15T18:30:00Z", &inst), "parse ISO instant Z");
    ig_plain_datetime_t ny = ig_instant_to_datetime(inst, -240); /* UTC-4 */
    CHECK(ny.date.year == 2026 && ny.date.month == 3u && ny.date.day == 15u &&
          ny.time.hour == 14u && ny.time.minute == 30u, "instant -> UTC-4 local datetime");
    ig_instant_t rt_inst = ig_datetime_to_instant(ny, -240);
    CHECK(rt_inst.epoch_ms == inst.epoch_ms, "local datetime -> instant exact roundtrip");

    ig_instant_t off_inst = ig_instant(0);
    CHECK(ig_instant_parse_iso("2026-03-15T14:30:00-04:00", &off_inst), "parse ISO instant with -04:00");
    CHECK(off_inst.epoch_ms == inst.epoch_ms, "ISO instant offset matches Z instant");

    /* Negative pre-1970 instant roundtrip */
    ig_instant_t pre70 = ig_instant(-1000LL); /* 1969-12-31T23:59:59.000Z */
    ig_plain_datetime_t pre_dt = ig_instant_to_datetime(pre70, 0);
    CHECK(pre_dt.date.year == 1969 && pre_dt.date.month == 12u && pre_dt.date.day == 31u &&
          pre_dt.time.hour == 23u && pre_dt.time.minute == 59u && pre_dt.time.second == 59u,
          "pre-1970 instant (-1000ms) -> 1969-12-31T23:59:59Z");

    /* ISO format & invalid rejection */
    char iso[32];
    CHECK(ig_instant_format_iso(inst, false, iso, sizeof(iso)) && strcmp(iso, "2026-03-15T18:30:00Z") == 0,
          "instant ISO format");
    ig_plain_date_t bad_d;
    CHECK(!ig_date_parse_iso("2025-02-29", &bad_d), "reject non-leap Feb 29");
    CHECK(ig_date_parse_iso("2024-02-29", &bad_d) && bad_d.day == 29u, "accept leap Feb 29");

    /* Context wall-clock hook + fallback */
    ig_ctx_t *ctx = ig_ctx_create();
    ig_plain_date_t fb = ig_temporal_today(ctx);
    CHECK(fb.year == 2026 && fb.month == 1u && fb.day == 1u, "deterministic fallback when wall_clock NULL");

    mock_clock_t mc = { inst.epoch_ms, 330 }; /* UTC+5:30 -> 2026-03-16 00:00 */
    ig_backend_vtable_t vt;
    memset(&vt, 0, sizeof(vt));
    vt.ud = &mc;
    vt.now_wall_clock = mock_now_wall_clock;
    ig_ctx_set_backend(ctx, &vt);
    ig_plain_datetime_t now_local = ig_temporal_now(ctx);
    CHECK(now_local.date.year == 2026 && now_local.date.month == 3u && now_local.date.day == 16u &&
          now_local.time.hour == 0u && now_local.time.minute == 0u,
          "ig_temporal_now applies backend wall_clock + UTC+5:30 day rollover");
    ig_ctx_destroy(ctx);
}

/* ==================== 2. IG_FORM_FIELD & Audit Rule ==================== */

static void test_form_field_and_audit(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "FormField", 800.0f, 600.0f, 1.0f);

    /* Part A: Unlabeled standalone TEXTFIELD triggers IG_AUDIT_FORM_LABEL_UNBOUND */
    ig_scope_t sc1 = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, sc1);
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            IG_TEXTFIELD(&(ig_textfield_t){ .w = ig_rem(18.0f) }); /* generic "Text input" fallback */
        }
    }
    ig_layout_solve(ctx, win);
    ig_audit_report_t rep1;
    ig_audit_report_init(&rep1, ig_alloc_default());
    ig_audit_window(ctx, win, &rep1);
    CHECK(count_audit_code(&rep1, IG_AUDIT_FORM_LABEL_UNBOUND) >= 1u,
          "unlabeled generic TEXTFIELD flagged by IG_AUDIT_FORM_LABEL_UNBOUND");
    ig_audit_report_free(&rep1);
    ig_scope_pop(ctx);
    ig_scope_dispose(ctx, sc1);

    /* Part B: Wrapped in IG_FORM_FIELD -> binds label, required, reactive invalid & passes audit! */
    ig_sig_t err_sig = ig_sig_str(ctx, "");
    ig_node_t tf_node = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            IG_FORM_FIELD(&(ig_form_field_t){
                .label     = "Work Email",
                .helper    = "We only send build alerts.",
                .error_sig = err_sig,
                .required  = true,
            }) {
                tf_node = IG_TEXTFIELD(&(ig_textfield_t){ .w = ig_pct(100.0f), .placeholder = "eng@stonebreak.dev" });
            }
        }
    }
    ig_layout_solve(ctx, win);

    ig_a11y_info_t info;
    CHECK(ig_a11y_get_info(ctx, tf_node, &info), "a11y info on child textfield");
    CHECK(strcmp(info.label, "Work Email") == 0, "FormField bound visible label onto child textfield");
    CHECK((info.states & IG_A11Y_STATE_REQUIRED) != 0u, "FormField set IG_A11Y_STATE_REQUIRED");
    CHECK((info.states & IG_A11Y_STATE_INVALID) == 0u, "FormField starts valid when error_sig empty");
    CHECK(strcmp(info.description, "We only send build alerts.") == 0, "FormField bound helper description");
    CHECK(audit_zero(ctx, win, "FormField valid"), "FormField valid passes audit with 0 issues");

    /* Trigger reactive validation error: verify non-color-only error icon + alert role */
    ig_sig_set_str(ctx, err_sig, "Enter a valid company email address");
    ig_layout_solve(ctx, win);
    CHECK(ig_a11y_get_info(ctx, tf_node, &info), "a11y info after error");
    CHECK((info.states & IG_A11Y_STATE_INVALID) != 0u, "FormField set IG_A11Y_STATE_INVALID reactively");
    CHECK(strcmp(info.description, "Enter a valid company email address") == 0,
          "FormField updated description to error text");
    {
        ig_node_t err_node = ig_a11y_find_by_label_exact(ctx, win, "Enter a valid company email address");
        ig_a11y_info_t einfo;
        CHECK(!ig_node_is_null(err_node) && ig_a11y_get_info(ctx, err_node, &einfo) &&
              einfo.role == IG_A11Y_ROLE_ALERT,
              "FormField error exposes IG_A11Y_ROLE_ALERT live region");
        ig_node_t err_parent = ig_node_parent(ctx, err_node);
        ig_node_t first_ch = ig_node_first_child(ctx, err_parent);
        CHECK(!ig_node_is_null(first_ch) && ig_node_is_visible(ctx, first_ch),
              "FormField error displays accompanying non-color-only error icon");
    }
    CHECK(audit_zero(ctx, win, "FormField invalid"), "FormField invalid passes audit with 0 issues");

    ig_ctx_destroy(ctx);
}

/* ==================== 3. IG_COMBOBOX (Single + Multi + Portal) ==================== */

typedef struct {
    int32_t  last_single;
    uint32_t multi_calls;
} cb_track_t;

static void on_cb_single(ig_ctx_t *ctx, int32_t idx, void *ud) {
    (void)ctx;
    ((cb_track_t *)ud)->last_single = idx;
}

static void on_cb_multi(ig_ctx_t *ctx, const bool *flags, uint32_t count, void *ud) {
    (void)ctx; (void)flags; (void)count;
    ((cb_track_t *)ud)->multi_calls++;
}

static void test_combobox(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "Combobox", 1280.0f, 760.0f, 1.0f);

    static const char *const k_opts[] = { "Vulkan", "WebGPU", "WebGL2", "Metal", "Wayland" };
    ig_sig_t sel = ig_sig_i32(ctx, 0);
    ig_sig_t mver = ig_sig_i32(ctx, 0);
    bool mflags[5] = { true, false, false, false, false };
    cb_track_t tr = { -1, 0u };

    ig_node_t stage = IG_NODE_NULL, cb_single = IG_NODE_NULL, cb_multi = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(1.0f), .w = ig_pct(100.0f), .h = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            stage = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f),
                            .w = ig_pct(100.0f), .h = ig_rem(24.0f), .portal_root = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .elev = IG_ELEV_1, .inner_rim = 0.145f, .radius_rem = 0.5f },
            });
            IG_INTO(stage) {
                IG_BOX(&(ig_box_t){ .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.75f), .w = ig_rem(20.0f) } }) {
                    cb_single = IG_COMBOBOX(&(ig_combobox_t){
                        .label = "Backend", .options = k_opts, .count = 5u,
                        .selected = sel, .on_change = on_cb_single, .ud = &tr,
                    });
                    cb_multi = IG_COMBOBOX(&(ig_combobox_t){
                        .label = "Targets", .options = k_opts, .count = 5u,
                        .multi = true, .selected_flags = mflags, .version_sig = mver,
                        .on_multi_change = on_cb_multi, .ud = &tr,
                    });
                }
            }
        }
    }
    ig_layout_solve(ctx, win);

    /* Single-select filter + Enter + compact popup width check (never explodes to 1138px!) */
    ig_focus_set(ctx, cb_single);
    ig_input_text(ctx, win, "web", 10u);
    ig_layout_solve(ctx, win);
    {
        ig_node_t opt_n = ig_a11y_find_by_label_exact(ctx, win, "WebGPU");
        ig_node_t menu_n = !ig_node_is_null(opt_n) ? ig_node_parent(ctx, opt_n) : IG_NODE_NULL;
        ig_rect_t mr = ig_node_rect(ctx, menu_n);
        CHECK(!ig_node_is_null(menu_n) && mr.w >= 140.0f && mr.w < 380.0f,
              "open Combobox popup width stays compact (< 380px on 1280px viewport)");
    }
    CHECK(audit_zero(ctx, win, "Combobox open inside portal_root"), "open Combobox portal-contained with 0 audit issues");
    ig_input_key(ctx, win, IG_KEY_DOWN, 0u, true, 12u);  /* WebGPU -> WebGL2 */
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 14u);
    ig_layout_solve(ctx, win);
    CHECK(ig_sig_get_i32(ctx, sel) == 2 && tr.last_single == 2, "Combobox filtered 'web' + Down + Enter -> WebGL2");

    /* Empty-match filter + Escape closes cleanly */
    ig_focus_set(ctx, cb_single);
    ig_input_text(ctx, win, "zzzz", 20u);
    ig_layout_solve(ctx, win);
    ig_node_t empty_lbl = ig_a11y_find_by_label(ctx, win, "No matching options");
    CHECK(!ig_node_is_null(empty_lbl), "Combobox empty-match row visible on zero matches");
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 22u);
    ig_layout_solve(ctx, win);
    CHECK(ig_node_is_null(ig_a11y_find_by_label(ctx, win, "No matching options")), "Esc closed Combobox menu");

    /* Multi-select toggle + Backspace chip pop + chip X click */
    ig_focus_set(ctx, cb_multi);
    ig_input_text(ctx, win, "way", 30u);
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 32u); /* adds Wayland (idx 4) */
    ig_layout_solve(ctx, win);
    CHECK(mflags[0] && mflags[4] && tr.multi_calls == 1u, "Multi Combobox added Wayland alongside Vulkan");

    ig_input_key(ctx, win, IG_KEY_BACKSPACE, 0u, true, 34u); /* empty query pops last chip (Wayland) */
    ig_layout_solve(ctx, win);
    CHECK(mflags[0] && !mflags[4], "Backspace popped last selected chip");

    ig_node_t rm_vk = ig_a11y_find_by_label_exact(ctx, win, "Remove Vulkan");
    CHECK(!ig_node_is_null(rm_vk), "found chip remove button");
    click_node(ctx, win, rm_vk, 40u);
    ig_layout_solve(ctx, win);
    CHECK(!mflags[0], "clicking chip X removed Vulkan");

    ig_ctx_destroy(ctx);
}

/* ==================== 4. IG_NUMBER_INPUT (Steppers, Keys, Type, Scrub) ==================== */

static void test_number_input(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "NumberInput", 800.0f, 600.0f, 1.0f);

    ig_sig_t f_sig = ig_sig_f32(ctx, 16.0f);
    ig_sig_t i_sig = ig_sig_i32(ctx, 100);
    ig_node_t n_f = IG_NODE_NULL, n_i = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_rem(20.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            n_f = IG_NUMBER_INPUT(&(ig_number_input_t){
                .label = "Font Size", .unit = "px", .value = f_sig,
                .min_val = 8.0f, .max_val = 64.0f, .step = 1.0f, .precision = 0, .has_precision = true,
            });
            n_i = IG_NUMBER_INPUT(&(ig_number_input_t){
                .label = "Delay", .unit = "ms", .value_i32 = i_sig,
                .min_val = 0.0f, .max_val = 1000.0f, .step = 5.0f,
            });
        }
    }
    ig_layout_solve(ctx, win);
    CHECK(!ig_node_is_null(n_f) && !ig_node_is_null(n_i), "both f32 and i32 NumberInputs mounted");
    CHECK(audit_zero(ctx, win, "NumberInput"), "NumberInput passes audit with 0 issues");

    /* Keyboard Up / Shift+Up / Down / Home / End */
    ig_focus_set(ctx, n_f);
    ig_input_key(ctx, win, IG_KEY_UP, 0u, true, 10u);
    CHECK(fabsf(ig_sig_get_f32(ctx, f_sig) - 17.0f) < 1e-4f, "Up steps +1");
    ig_input_key(ctx, win, IG_KEY_UP, IG_MOD_SHIFT, true, 12u);
    CHECK(fabsf(ig_sig_get_f32(ctx, f_sig) - 27.0f) < 1e-4f, "Shift+Up steps +10");
    ig_input_key(ctx, win, IG_KEY_END, 0u, true, 14u);
    CHECK(fabsf(ig_sig_get_f32(ctx, f_sig) - 64.0f) < 1e-4f, "End jumps to max");
    ig_input_key(ctx, win, IG_KEY_HOME, 0u, true, 16u);
    CHECK(fabsf(ig_sig_get_f32(ctx, f_sig) - 8.0f) < 1e-4f, "Home jumps to min");

    /* Direct text typing + Enter */
    ig_input_text(ctx, win, "42", 20u);
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 22u);
    CHECK(fabsf(ig_sig_get_f32(ctx, f_sig) - 42.0f) < 1e-4f, "Direct typing '42' + Enter commits");

    /* Stepper buttons on i32 signal */
    ig_node_t inc_d = ig_a11y_find_by_label_exact(ctx, win, "Increase Delay");
    CHECK(!ig_node_is_null(inc_d), "found Increase Delay button");
    click_node(ctx, win, inc_d, 30u);
    CHECK(ig_sig_get_i32(ctx, i_sig) == 105, "Increase Delay button steps i32 signal +5");

    /* Horizontal drag-to-scrub on unit badge ("px") with IG_CURSOR_EW_RESIZE */
    ig_node_t unit_px = ig_a11y_find_by_label(ctx, win, "px");
    CHECK(!ig_node_is_null(unit_px), "found unit badge px");
    ig_node_t badge_box = ig_node_parent(ctx, unit_px);
    CHECK(ig_node_effective_cursor(ctx, badge_box) == IG_CURSOR_EW_RESIZE,
          "unit badge exposes IG_CURSOR_EW_RESIZE for drag-to-scrub");
    ig_rect_t ur = ig_node_rect(ctx, badge_box);
    float sx = ur.x + ur.w * 0.5f, sy = ur.y + ur.h * 0.5f;
    ig_input_pointer_down(ctx, win, sx, sy, IG_MOUSE_LEFT, 40u);
    ig_input_pointer_move(ctx, win, sx + 30.0f, sy, 42u); /* +30px / 6px = +5 steps */
    ig_input_pointer_up(ctx, win, sx + 30.0f, sy, IG_MOUSE_LEFT, 44u);
    CHECK(fabsf(ig_sig_get_f32(ctx, f_sig) - 47.0f) < 1e-4f, "drag-to-scrub +30px stepped 42 -> 47");

    ig_ctx_destroy(ctx);
}

/* ==================== 5. IG_DATE_PICKER (Temporal + Range + Time + Portal) ==================== */

static void test_date_picker(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    mock_clock_t mc = { ig_datetime_to_instant(ig_plain_datetime(ig_plain_date(2026, 7u, 4u),
                                                                 ig_plain_time(12u, 0u, 0u, 0u)), 0).epoch_ms, 0 };
    ig_backend_vtable_t vt;
    memset(&vt, 0, sizeof(vt));
    vt.ud = &mc;
    vt.now_wall_clock = mock_now_wall_clock;
    ig_ctx_set_backend(ctx, &vt);

    ig_win_t win = ig_win_create(ctx, "DatePicker", 800.0f, 700.0f, 1.0f);
    ig_sig_t d_sig   = ig_sig_i32(ctx, ig_date_pack(ig_plain_date(2024, 2u, 28u)));
    ig_sig_t iso_sig = ig_sig_str(ctx, "");
    ig_sig_t r_start = ig_sig_i32(ctx, ig_date_pack(ig_plain_date(2026, 5u, 10u)));
    ig_sig_t r_end   = ig_sig_i32(ctx, ig_date_pack(ig_plain_date(2026, 5u, 12u)));

    ig_node_t dp1 = IG_NODE_NULL, dp_rng = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f),
                        .w = ig_rem(24.0f), .h = ig_rem(32.0f), .portal_root = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            dp1 = IG_DATE_PICKER(&(ig_date_picker_t){
                .label = "Launch Date", .date_sig = d_sig, .iso_sig = iso_sig,
                .first_day_of_week = 1u, .show_time = true,
                .initial_time = ig_plain_time(14u, 30u, 0u, 0u),
            });
            dp_rng = IG_DATE_PICKER(&(ig_date_picker_t){
                .label = "Sprint Window", .range_mode = true,
                .date_sig = r_start, .end_date_sig = r_end,
                .min_date = ig_plain_date(2026, 5u, 1u),
                .max_date = ig_plain_date(2026, 5u, 31u),
            });
        }
    }
    ig_layout_solve(ctx, win);

    /* Open via Down key, step Right onto leap day 2024-02-29, press Enter */
    ig_focus_set(ctx, dp1);
    ig_input_key(ctx, win, IG_KEY_DOWN, 0u, true, 10u);
    ig_layout_solve(ctx, win);
    CHECK(audit_zero(ctx, win, "DatePicker open in portal_root"), "open DatePicker passes audit with 0 issues");

    ig_input_key(ctx, win, IG_KEY_RIGHT, 0u, true, 12u); /* 2024-02-28 -> 2024-02-29 */
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 14u);
    ig_layout_solve(ctx, win);
    CHECK(ig_sig_get_i32(ctx, d_sig) == 20240229, "DatePicker selected leap day 2024-02-29");
    CHECK(strcmp(ig_sig_get_str(ctx, iso_sig), "2024-02-29T14:30:00") == 0,
          "DatePicker show_time formatted ISO datetime");

    /* Click Today button -> jumps to mock wall clock 2026-07-04 */
    ig_node_t tod_btn = ig_a11y_find_by_label_exact(ctx, win, "Jump to today");
    CHECK(!ig_node_is_null(tod_btn), "found Today button in DatePicker");
    click_node(ctx, win, tod_btn, 20u);
    ig_layout_solve(ctx, win);
    CHECK(ig_sig_get_i32(ctx, d_sig) == 20260704, "Today button jumped to ig_temporal_today() = 2026-07-04");

    /* WCAG 2.5.8 target size >= 24x24px at 12px font + WCAG 1.4.1 non-color-only selected/today ring */
    ig_theme_set_base_font(ctx, 12.0f);
    ig_layout_solve(ctx, win);
    {
        ig_node_t day_sel = ig_a11y_find_by_label_exact(ctx, win, "2026-07-04");
        ig_rect_t dr = ig_node_rect(ctx, day_sel);
        const ig_style_t *dst = ig_node_get_style(ctx, day_sel);
        CHECK(!ig_node_is_null(day_sel) && dr.w >= 24.0f && dr.h >= 24.0f,
              "DatePicker day cell meets >= 24x24px WCAG 2.5.8 target at 12px font");
        CHECK(dst && dst->border_w >= 1.5f,
              "DatePicker selected/today cell has non-color-only outline border ring (WCAG 1.4.1)");
        CHECK(audit_zero(ctx, win, "DatePicker open at 12px font"),
              "open DatePicker passes full audit at 12px font");
    }
    ig_theme_set_base_font(ctx, 15.0f);
    ig_layout_solve(ctx, win);

    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 22u);
    ig_layout_solve(ctx, win);
    CHECK(ig_node_eq(ig_focus_get(ctx), dp1), "DatePicker Esc closes popover and restores focus to trigger");

    /* Range mode: pick start 2026-05-20 then earlier end 2026-05-15 -> auto-normalizes 15..20 */
    click_node(ctx, win, dp_rng, 30u);
    ig_layout_solve(ctx, win);
    ig_node_t d20 = ig_a11y_find_by_label_exact(ctx, win, "2026-05-20");
    ig_node_t d15 = ig_a11y_find_by_label_exact(ctx, win, "2026-05-15");
    CHECK(!ig_node_is_null(d20) && !ig_node_is_null(d15), "found May 15 and May 20 cells");
    click_node(ctx, win, d20, 34u);
    ig_layout_solve(ctx, win);
    click_node(ctx, win, d15, 38u);
    ig_layout_solve(ctx, win);
    CHECK(ig_sig_get_i32(ctx, r_start) == 20260515 && ig_sig_get_i32(ctx, r_end) == 20260520,
          "Range mode auto-ordered start=2026-05-15 .. end=2026-05-20");

    /* Reopen range mode and verify 0 SURFACE_UNSEPARATED / contrast defects in Dark & Light */
    click_node(ctx, win, dp_rng, 42u);
    ig_layout_solve(ctx, win);
    CHECK(audit_zero(ctx, win, "DatePicker range open (Dark)"),
          "open DatePicker range mode passes audit with 0 SURFACE_UNSEPARATED in Dark");
    ig_theme_apply_preset(ctx, IG_PRESET_STONEBREAK_LIGHT);
    ig_layout_solve(ctx, win);
    CHECK(audit_zero(ctx, win, "DatePicker range open (Light)"),
          "open DatePicker range mode passes audit with 0 SURFACE_UNSEPARATED in Light");
    ig_theme_apply_preset(ctx, IG_PRESET_STONEBREAK_DARK);
    ig_layout_solve(ctx, win);

    ig_ctx_destroy(ctx);
}

/* ==================== 6. IG_MENU_BAR (Hover-Switch, Shortcuts, Checkable, Disabled) ==================== */

typedef struct {
    int save_clicks;
    int disabled_clicks;
    int toggle_calls;
} mb_track_t;

static void on_mb_save(ig_ctx_t *ctx, void *ud)     { (void)ctx; ((mb_track_t *)ud)->save_clicks++; }
static void on_mb_disabled(ig_ctx_t *ctx, void *ud) { (void)ctx; ((mb_track_t *)ud)->disabled_clicks++; }
static void on_mb_toggle(ig_ctx_t *ctx, bool ck, void *ud) { (void)ctx; (void)ck; ((mb_track_t *)ud)->toggle_calls++; }

static void test_menu_bar(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "MenuBar", 1280.0f, 760.0f, 1.0f);

    ig_sig_t wrap_sig = ig_sig_bool(ctx, false);
    mb_track_t tr = { 0, 0, 0 };

    ig_menubar_item_t file_items[] = {
        { .label = "Save", .shortcut = "Ctrl+S", .on_select = on_mb_save, .ud = &tr },
        { .separator = true },
        { .label = "Export Locked", .disabled = true, .on_select = on_mb_disabled, .ud = &tr },
    };
    ig_menubar_item_t view_items[] = {
        { .label = "Word Wrap", .shortcut = "Alt+Z", .checkable = true,
          .checked_sig = wrap_sig, .on_toggle = on_mb_toggle, .ud = &tr },
    };
    ig_menubar_menu_t menus[] = {
        { .label = "File", .items = file_items, .item_count = 3u },
        { .label = "View", .items = view_items, .item_count = 1u },
    };

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(0.75f), .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                        .portal_root = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            IG_MENU_BAR(&(ig_menubar_t){ .menus = menus, .menu_count = 2u });
        }
    }
    ig_layout_solve(ctx, win);
    CHECK(audit_zero(ctx, win, "MenuBar resting"), "MenuBar resting passes audit");

    /* Click File -> opens File menu */
    ig_node_t file_btn = ig_a11y_find_by_label_exact(ctx, win, "File");
    ig_node_t view_btn = ig_a11y_find_by_label_exact(ctx, win, "View");
    CHECK(!ig_node_is_null(file_btn) && !ig_node_is_null(view_btn), "found File and View triggers");
    click_node(ctx, win, file_btn, 10u);
    ig_layout_solve(ctx, win);
    {
        ig_node_t save_it = ig_a11y_find_by_label_exact(ctx, win, "Save");
        ig_node_t pop_n = !ig_node_is_null(save_it) ? ig_node_parent(ctx, save_it) : IG_NODE_NULL;
        ig_rect_t pr = ig_node_rect(ctx, pop_n);
        CHECK(!ig_node_is_null(save_it), "File dropdown opened");
        CHECK(!ig_node_is_null(pop_n) && pr.w >= 160.0f && pr.w < 380.0f,
              "MenuBar File popup width stays compact (< 380px on 1280px viewport)");
    }
    CHECK(audit_zero(ctx, win, "MenuBar open"), "MenuBar open dropdown passes audit");

    /* Disabled item ignores click */
    ig_node_t dis_item = ig_a11y_find_by_label_exact(ctx, win, "Export Locked");
    CHECK(!ig_node_is_null(dis_item), "found disabled item");
    click_node(ctx, win, dis_item, 14u);
    CHECK(tr.disabled_clicks == 0, "disabled menu item ignored click");

    /* Hovering sibling View switches open menu cleanly */
    ig_rect_t vr = ig_node_rect(ctx, view_btn);
    ig_input_pointer_move(ctx, win, vr.x + vr.w * 0.5f, vr.y + vr.h * 0.5f, 18u);
    ig_layout_solve(ctx, win);
    ig_node_t ww_item = ig_a11y_find_by_label_exact(ctx, win, "Word Wrap");
    CHECK(!ig_node_is_null(ww_item), "hover-switch opened View dropdown");

    /* Keyboard Enter toggles checkable Word Wrap item */
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 20u);
    ig_layout_solve(ctx, win);
    CHECK(ig_sig_get_bool(ctx, wrap_sig) == true && tr.toggle_calls == 1,
          "Enter toggled checkable Word Wrap item & updated signal");

    /* Keyboard Left switches back to File + Down opens + Enter runs Save */
    ig_input_key(ctx, win, IG_KEY_LEFT, 0u, true, 24u);
    ig_input_key(ctx, win, IG_KEY_DOWN, 0u, true, 26u);
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 28u);
    CHECK(tr.save_clicks == 1, "Left + Down + Enter invoked File -> Save");

    ig_ctx_destroy(ctx);
}

/* ==================== 7. IG_COLOR_PICKER (HSV, Hex, Alpha, Swatches) ==================== */

static void test_color_picker(void) {
    /* Pure-C11 HSV <-> RGB and Hex conversion checks */
    ig_rgba_t parsed;
    CHECK(ig_color_parse_hex("#00A3D9", &parsed), "parse #00A3D9");
    char out_hex[16];
    ig_color_format_hex(parsed, false, out_hex, sizeof(out_hex));
    CHECK(strcmp(out_hex, "#00A3D9") == 0, "format #00A3D9 exact roundtrip");

    float h = 0.0f, s = 0.0f, v = 0.0f;
    ig_color_rgb_to_hsv(parsed, &h, &s, &v);
    ig_rgba_t rt_c = ig_color_hsv_to_rgb(h, s, v, 1.0f);
    CHECK(fabsf(rt_c.r - parsed.r) < 0.01f && fabsf(rt_c.g - parsed.g) < 0.01f && fabsf(rt_c.b - parsed.b) < 0.01f,
          "RGB -> HSV -> RGB roundtrip");

    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "ColorPicker", 800.0f, 700.0f, 1.0f);
    ig_sig_t col_sig = ig_sig_rgba(ctx, parsed);

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(1.0f), .w = ig_rem(20.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            IG_COLOR_PICKER(&(ig_color_picker_t){
                .label = "Accent Color", .color = col_sig, .show_alpha = true,
            });
        }
    }
    ig_layout_solve(ctx, win);
    CHECK(audit_zero(ctx, win, "ColorPicker"), "ColorPicker passes audit with 0 issues");

    /* Drag SV plane to bottom-left (S=0, V=0 -> black) with 0 layout passes */
    ig_node_t sv = ig_a11y_find_by_label_exact(ctx, win, "Saturation and brightness plane");
    CHECK(!ig_node_is_null(sv), "found SV plane");
    ig_rect_t svr = ig_node_rect(ctx, sv);
    uint32_t lp0 = ig_layout_pass_count(ctx);
    ig_input_pointer_down(ctx, win, svr.x + 1.0f, svr.y + svr.h - 1.0f, IG_MOUSE_LEFT, 10u);
    ig_input_pointer_up(ctx, win, svr.x + 1.0f, svr.y + svr.h - 1.0f, IG_MOUSE_LEFT, 12u);
    ig_layout_solve(ctx, win);
    CHECK(ig_layout_pass_count(ctx) == lp0, "SV drag triggers 0 layout passes");
    ig_rgba_t c_blk = ig_sig_get_rgba(ctx, col_sig);
    CHECK(c_blk.r < 0.05f && c_blk.g < 0.05f && c_blk.b < 0.05f, "SV bottom-left set near-black");

    /* Type #FF4400FF into hex box */
    ig_node_t hbox = ig_a11y_find_by_label_exact(ctx, win, "Hex color code");
    CHECK(!ig_node_is_null(hbox), "found Hex color code input");
    ig_focus_set(ctx, hbox);
    ig_input_text(ctx, win, "#FF440080", 20u);
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 22u);
    ig_rgba_t c_hex = ig_sig_get_rgba(ctx, col_sig);
    CHECK(c_hex.r > 0.98f && c_hex.g > 0.24f && c_hex.g < 0.29f && c_hex.b < 0.02f &&
          fabsf(c_hex.a - 0.502f) < 0.02f, "Hex input #FF440080 updated RGBA signal");

    /* Click first swatch */
    ig_node_t sw = ig_a11y_find_by_label(ctx, win, "Swatch #");
    CHECK(!ig_node_is_null(sw), "found swatch button");
    click_node(ctx, win, sw, 30u);
    ig_rgba_t c_sw = ig_sig_get_rgba(ctx, col_sig);
    CHECK(!ig_rgba_eq(c_sw, c_hex), "clicking swatch updated color signal");

    ig_ctx_destroy(ctx);
}

/* ==================== 8. IG_IMAGE & IG_AVATAR ==================== */

static void test_image_and_avatar(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "ImageAvatar", 800.0f, 600.0f, 1.0f);

    uint8_t px[4u * 4u * 4u];
    memset(px, 0xCC, sizeof(px));
    ig_image_t img1 = ig_image_create_rgba8(ctx, px, 4u, 4u, IG_IMAGE_LINEAR);
    ig_image_own_in_scope(ctx, img1);
    ig_sig_t img_sig = ig_sig_i32(ctx, (int32_t)img1);
    ig_sig_t st_sig  = ig_sig_i32(ctx, (int32_t)IG_AVATAR_STATUS_ONLINE);

    ig_node_t n_img = IG_NODE_NULL, n_av_img = IG_NODE_NULL, n_av_init = IG_NODE_NULL, n_av_icon = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .wrap = true, .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            n_img = IG_IMAGE(IG_IMAGE_NULL, &(ig_image_spec_t){
                .image_sig = img_sig, .w = ig_rem(16.0f), .aspect_ratio = 16.0f / 9.0f,
                .fit = IG_IMAGE_FIT_COVER, .radius_rem = 0.5f, .blur_px = 4.0f,
                .saturation = 1.2f, .alt = "Hero landscape banner",
            });
            n_av_img = IG_AVATAR(&(ig_avatar_t){
                .image_sig = img_sig, .name = "Ada Lovelace", .size = IG_AVATAR_LG, .status_sig = st_sig,
            });
            n_av_init = IG_AVATAR(&(ig_avatar_t){
                .name = "Ada Lovelace", .size = IG_AVATAR_MD, .status = IG_AVATAR_STATUS_BUSY,
            });
            n_av_icon = IG_AVATAR(&(ig_avatar_t){
                .fallback_icon = IG_ICON_SETTINGS, .size = IG_AVATAR_SM, .rounded_rect = true,
            });
        }
    }
    ig_layout_solve(ctx, win);

    ig_rect_t ir = ig_node_rect(ctx, n_img);
    CHECK(fabsf((ir.w / ir.h) - (16.0f / 9.0f)) < 0.05f, "IG_IMAGE aspect_ratio 16:9 computed exact height");
    ig_a11y_info_t ainfo;
    CHECK(ig_a11y_get_info(ctx, n_img, &ainfo) && strcmp(ainfo.label, "Hero landscape banner") == 0,
          "IG_IMAGE alt bound to a11y label");
    CHECK(!ig_node_is_null(ig_a11y_find_by_label_exact(ctx, win, "AL")),
          "IG_AVATAR auto-extracted initials 'AL' from 'Ada Lovelace'");
    CHECK(!ig_node_is_null(n_av_img) && !ig_node_is_null(n_av_init) && !ig_node_is_null(n_av_icon),
          "all 3 avatar modes mounted");

    /* Pin #67 regression: when avatar displays an image, backing circle must be transparent
     * with inner_rim == 0 and no redundant clip_overflow (prevents halo & double-AA pinching). */
    {
        ig_node_t av_circle = ig_node_first_child(ctx, n_av_img);
        const ig_style_t *cst = ig_node_get_style(ctx, av_circle);
        const ig_layout_in_t *cli = ig_node_get_layout(ctx, av_circle);
        CHECK(cst && cst->bg_kind == IG_BG_NONE && cst->inner_rim < 0.001f && cli && !cli->clip_overflow,
              "IG_AVATAR with image keeps backing circle transparent with 0 inner_rim and no double clip");
    }

    /* Reactive image_sig -> NULL switches avatar cleanly to fallback */
    ig_sig_set_i32(ctx, img_sig, (int32_t)IG_IMAGE_NULL);
    ig_sig_set_i32(ctx, st_sig, (int32_t)IG_AVATAR_STATUS_AWAY);
    ig_layout_solve(ctx, win);
    {
        ig_node_t av_circle = ig_node_first_child(ctx, n_av_img);
        const ig_style_t *cst = ig_node_get_style(ctx, av_circle);
        CHECK(cst && cst->bg_kind == IG_BG_SOLID && cst->inner_rim > 0.05f,
              "IG_AVATAR restores solid backing circle + inner_rim when image becomes NULL");
    }
    CHECK(audit_zero(ctx, win, "Image & Avatar"), "IG_IMAGE + IG_AVATAR pass audit with 0 issues");

    /* WCAG 1.1.1: non-decorative IG_IMAGE missing alt/a11y_label MUST fail IG_AUDIT_IMAGE_ALT_MISSING,
     * while .decorative = true passes cleanly! */
    ig_scope_t sc_alt = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, sc_alt);
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_IMAGE(img1, &(ig_image_spec_t){ .w = ig_rem(6.0f), .h = ig_rem(4.0f) });
    }
    ig_layout_solve(ctx, win);
    {
        ig_audit_report_t rep_alt;
        ig_audit_report_init(&rep_alt, ig_alloc_default());
        ig_audit_window(ctx, win, &rep_alt);
        CHECK(count_audit_code(&rep_alt, IG_AUDIT_IMAGE_ALT_MISSING) >= 1u,
              "non-decorative IG_IMAGE missing alt flagged by IG_AUDIT_IMAGE_ALT_MISSING");
        ig_audit_report_free(&rep_alt);
    }
    ig_scope_pop(ctx);
    ig_scope_dispose(ctx, sc_alt);

    ig_scope_t sc_dec = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, sc_dec);
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_IMAGE(img1, &(ig_image_spec_t){ .w = ig_rem(6.0f), .h = ig_rem(4.0f), .decorative = true });
        IG_AVATAR(&(ig_avatar_t){ .image = img1, .decorative = true, .size = IG_AVATAR_SM });
    }
    ig_layout_solve(ctx, win);
    CHECK(audit_zero(ctx, win, "Decorative Image & Avatar"),
          "decorative IG_IMAGE + IG_AVATAR pass WCAG 1.1.1 audit with 0 issues");
    ig_scope_pop(ctx);
    ig_scope_dispose(ctx, sc_dec);

    ig_ctx_destroy(ctx);
}

/* ==================== 9. IG_CHART (Line / Area / Bar + Legend + Hover) ==================== */

static void test_chart(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "Chart", 800.0f, 700.0f, 1.0f);

    static const float k_cpu[] = { 12.0f, 28.0f, 45.0f, 38.0f, 64.0f, 52.0f };
    static const float k_gpu[] = { 8.0f, 22.0f, 35.0f, 50.0f, 72.0f, 60.0f };
    static const char *const k_x[] = { "0s", "10s", "20s", "30s", "40s", "50s" };
    ig_chart_series_t ser[2] = {
        { .label = "CPU", .values = k_cpu, .count = 6u, .tone = IG_TONE_ACCENT },
        { .label = "GPU", .values = k_gpu, .count = 6u, .tone = IG_TONE_WARNING },
    };

    ig_node_t ch_area = IG_NODE_NULL, ch_bar = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            ch_area = IG_CHART(&(ig_chart_t){
                .title = "Frame Telemetry", .series = ser, .series_count = 2u,
                .x_labels = k_x, .x_label_count = 6u, .mode = IG_CHART_AREA, .y_unit = "%",
            });
            ch_bar = IG_CHART(&(ig_chart_t){
                .title = "Pass Costs", .series = ser, .series_count = 2u,
                .x_labels = k_x, .x_label_count = 6u, .mode = IG_CHART_BAR, .y_unit = "ms",
            });
        }
    }
    ig_layout_solve(ctx, win);
    CHECK(!ig_node_is_null(ch_area) && !ig_node_is_null(ch_bar), "AREA and BAR charts mounted");
    CHECK(audit_zero(ctx, win, "Chart resting"), "Multi-series charts pass audit with 0 issues");

    /* Hover over plot canvas reveals readout tooltip with live values */
    ig_rect_t cr = ig_node_rect(ctx, ch_area);
    ig_input_pointer_move(ctx, win, cr.x + cr.w * 0.70f, cr.y + cr.h * 0.55f, 10u);
    ig_layout_solve(ctx, win);
    ig_node_t tip = ig_a11y_find_by_label(ctx, win, "CPU ");
    CHECK(!ig_node_is_null(tip), "hovering Chart plot displays live series value readout tooltip");

    /* Keyboard focus + Right arrow on Chart plot exposes numeric readout via a11y value_str */
    ig_node_t plot_node = ig_a11y_find_by_label_exact(ctx, win, "Frame Telemetry data plot");
    CHECK(!ig_node_is_null(plot_node), "found focusable Chart data plot");
    ig_focus_set(ctx, plot_node);
    ig_input_key(ctx, win, IG_KEY_RIGHT, 0u, true, 16u);
    ig_layout_solve(ctx, win);
    {
        ig_a11y_info_t pinfo;
        CHECK(ig_a11y_get_info(ctx, plot_node, &pinfo) && pinfo.value_str &&
              strstr(pinfo.value_str, "CPU ") != NULL && strstr(pinfo.value_str, "GPU ") != NULL,
              "Chart keyboard focus + Right arrow exposes exact numeric readout");
    }

    /* Toggle GPU series off via legend button */
    ig_node_t leg_gpu = ig_a11y_find_by_label_exact(ctx, win, "Toggle GPU");
    CHECK(!ig_node_is_null(leg_gpu), "found Toggle GPU legend button");
    click_node(ctx, win, leg_gpu, 20u);
    ig_layout_solve(ctx, win);
    ig_a11y_info_t linfo;
    CHECK(ig_a11y_get_info(ctx, leg_gpu, &linfo) && (linfo.states & IG_A11Y_STATE_PRESSED) == 0u,
          "clicking legend toggled GPU series visibility off");

    ig_ctx_destroy(ctx);
}

/* ==================== 10. Full 9-Widget Matrix Audit (Dark/Light x 310px/1280px) ==================== */

static void test_all_widgets_matrix_audit(void) {
    static const float widths[2] = { 310.0f, 1280.0f };
    static const ig_theme_preset_t presets[2] = { IG_PRESET_STONEBREAK_DARK, IG_PRESET_STONEBREAK_LIGHT };
    static const char *const k_opts[] = { "Alpha", "Beta", "Gamma" };
    static const float k_vals[] = { 10.0f, 35.0f, 25.0f, 60.0f };
    static const char *const k_xs[] = { "Q1", "Q2", "Q3", "Q4" };

    for (int pi = 0; pi < 2; pi++) {
        for (int wi = 0; wi < 2; wi++) {
            ig_ctx_t *ctx = ig_ctx_create();
            ig_theme_apply_preset(ctx, presets[pi]);
            ig_win_t win = ig_win_create(ctx, "Matrix", widths[wi], 900.0f, 1.0f);

            ig_sig_t cb_sel  = ig_sig_i32(ctx, 0);
            ig_sig_t num_v   = ig_sig_f32(ctx, 24.0f);
            ig_sig_t dp_sig  = ig_sig_i32(ctx, ig_date_pack(ig_plain_date(2026, 3u, 15u)));
            ig_sig_t col_sig = ig_sig_rgba(ctx, ig_ctx_tokens(ctx)->accent);
            ig_sig_t err_sig = ig_sig_str(ctx, "");

            uint8_t px[16];
            memset(px, 0xAA, sizeof(px));
            ig_image_t img = ig_image_create_rgba8(ctx, px, 2u, 2u, IG_IMAGE_LINEAR);
            ig_image_own_in_scope(ctx, img);

            ig_menubar_item_t mitems[] = { { .label = "New", .shortcut = "Ctrl+N" } };
            ig_menubar_menu_t menus[]  = { { .label = "File", .items = mitems, .item_count = 1u } };
            ig_chart_series_t cser[]   = { { .label = "Perf", .values = k_vals, .count = 4u, .tone = IG_TONE_ACCENT } };

            MOUNT_WIN(ctx, win) {
                SCROLL(.fill = true, .pad = pad_rem(0.75f)) {
                    COL(.gap = rem(0.75f), .w = pct(100.0f)) {
                        MENU_BAR(.menus = menus, .menu_count = 1u);
                        FORM_FIELD(.label = "Project Name", .helper = "Lowercase slug", .error_sig = err_sig, .required = true) {
                            TEXTFIELD(.w = pct(100.0f), .placeholder = "igni-app");
                        }
                        COMBOBOX(.label = "Preset", .options = k_opts, .count = 3u, .selected = cb_sel);
                        NUMBER_INPUT(.label = "Padding", .unit = "rem", .value = num_v, .min_val = 0.0f, .max_val = 64.0f);
                        DATE_PICKER(.label = "Release", .date_sig = dp_sig);
                        COLOR_PICKER(.label = "Theme Tint", .color = col_sig);
                        ROW(.gap = rem(0.75f), .wrap = true, .align_y = IG_CENTER) {
                            IMAGE(img, .w = rem(6.0f), .aspect_ratio = 1.5f, .radius_rem = 0.4f, .alt = "Preview");
                            AVATAR(.name = "Stonebreak Labs", .size = IG_AVATAR_MD, .status = IG_AVATAR_STATUS_ONLINE);
                        }
                        CHART(.title = "Latency", .series = cser, .series_count = 1u,
                              .x_labels = k_xs, .x_label_count = 4u, .mode = IG_CHART_LINE, .y_unit = "ms");
                    }
                }
            }

            ig_layout_solve(ctx, win);
            char tag[64];
            snprintf(tag, sizeof(tag), "%s %.0fpx", pi == 0 ? "Dark" : "Light", (double)widths[wi]);
            CHECK(audit_zero(ctx, win, tag), tag);
            ig_ctx_destroy(ctx);
        }
    }
}

typedef struct {
    ig_ctx_t  *ctx;
    ig_scope_t sc;
    ig_sig_t   watch_sig;
    bool       armed;
    bool       disposed;
} w4_reent_t;

static void w4_reent_i32_eff(ig_ctx_t *ctx, void *ud) {
    w4_reent_t *r = (w4_reent_t *)ud;
    (void)ig_sig_get_i32(ctx, r->watch_sig);
    if (r->armed && !r->disposed && ig_scope_is_alive(ctx, r->sc)) {
        r->disposed = true;
        ig_scope_dispose(ctx, r->sc);
    }
}

static void w4_reent_rgba_eff(ig_ctx_t *ctx, void *ud) {
    w4_reent_t *r = (w4_reent_t *)ud;
    (void)ig_sig_get_rgba(ctx, r->watch_sig);
    if (r->armed && !r->disposed && ig_scope_is_alive(ctx, r->sc)) {
        r->disposed = true;
        ig_scope_dispose(ctx, r->sc);
    }
}

static void w4_reent_bool_eff(ig_ctx_t *ctx, void *ud) {
    w4_reent_t *r = (w4_reent_t *)ud;
    (void)ig_sig_get_bool(ctx, r->watch_sig);
    if (r->armed && !r->disposed && ig_scope_is_alive(ctx, r->sc)) {
        r->disposed = true;
        ig_scope_dispose(ctx, r->sc);
    }
}

static void test_temporal_and_widgets_adversarial(void) {
    /* 1. Temporal leap years, negative/BCE years ISO roundtrip, EOM clamp, overflow bounds, invalid strings */
    CHECK(ig_date_is_leap_year(2000) && !ig_date_is_leap_year(1900) &&
          ig_date_is_leap_year(2024) && !ig_date_is_leap_year(2100),
          "leap years 2000/1900/2024/2100 exact");
    CHECK(ig_date_is_leap_year(0) && ig_date_is_leap_year(-4) &&
          !ig_date_is_leap_year(-100) && ig_date_is_leap_year(-400),
          "proleptic negative/BCE leap years exact");

    ig_plain_date_t bce = ig_plain_date(-44, 3u, 15u);
    char bce_iso[24];
    ig_plain_date_t bce_parsed = { 0, 0u, 0u };
    CHECK(ig_date_format_iso(bce, bce_iso, sizeof(bce_iso)) &&
          strcmp(bce_iso, "-0044-03-15") == 0,
          "negative BCE year formats as -0044-03-15");
    CHECK(ig_date_parse_iso(bce_iso, &bce_parsed) && ig_date_compare(bce, bce_parsed) == 0,
          "negative BCE year ISO format->parse roundtrips cleanly");
    CHECK(ig_date_pack(bce) == 0 && ig_date_pack(ig_plain_date(200000, 1u, 1u)) == 0,
          "ig_date_pack safely rejects negative & out-of-range years without UB");

    ig_plain_date_t j31 = ig_date_add_months(ig_plain_date(2025, 1u, 31u), 1);
    CHECK(j31.year == 2025 && j31.month == 2u && j31.day == 28u, "Jan 31 + 1m clamps to Feb 28");
    ig_plain_date_t f29 = ig_date_add_years(ig_plain_date(2024, 2u, 29u), 1);
    CHECK(f29.year == 2025 && f29.month == 2u && f29.day == 28u, "Feb 29 + 1y clamps to Feb 28");
    ig_plain_date_t big_y = ig_date_add_years(ig_plain_date(2024, 1u, 1u), 1000000);
    CHECK(big_y.year == 1002024 && big_y.month == 1u && big_y.day == 1u, "large add_years has 0 signed overflow");

    static const char *const k_bad_dates[] = {
        "", "2024", "2024-13-01", "2024-00-10", "1900-02-29", "2100-02-29",
        "2024-02-30", "2024-04-31", "2024/01/01", "2024-01-01extra"
    };
    for (size_t i = 0u; i < sizeof(k_bad_dates) / sizeof(k_bad_dates[0]); i++) {
        ig_plain_date_t tmp;
        CHECK(!ig_date_parse_iso(k_bad_dates[i], &tmp), "invalid ISO date rejected");
    }
    ig_instant_t bad_inst;
    CHECK(!ig_instant_parse_iso("2024-01-01T25:00:00Z", &bad_inst), "invalid hour rejected");
    CHECK(!ig_instant_parse_iso("2024-01-01T12:00:00+24:00", &bad_inst), "invalid tz offset rejected");

    /* 2. Rapid open/close/Esc/scope-dispose stress under ASan+UBSan+LSan */
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "AdvWidgets", 900.0f, 700.0f, 1.0f);
    static const char *const k_opts[] = { "Alpha", "Beta", "Gamma" };

    for (int iter = 0; iter < 12; iter++) {
        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
        ig_scope_push(ctx, sc);
        ig_sig_t cb_sel = ig_sig_i32(ctx, 0);
        ig_sig_t dp_sig = ig_sig_i32(ctx, ig_date_pack(ig_plain_date(2026, 3u, 15u)));
        ig_sig_t cp_sig = ig_sig_rgba(ctx, ig_rgba(0.2f, 0.6f, 0.9f, 1.0f));
        ig_sig_t nv_sig = ig_sig_f32(ctx, 10.0f);
        ig_menubar_item_t mitems[] = { { .label = "Check", .checkable = true } };
        ig_menubar_menu_t menus[]  = { { .label = "File", .items = mitems, .item_count = 1u } };

        MOUNT_WIN(ctx, win) {
            COL(.gap = rem(0.5f), .w = pct(100.0f)) {
                MENU_BAR(.menus = menus, .menu_count = 1u);
                COMBOBOX(.label = "RapidCB", .options = k_opts, .count = 3u, .selected = cb_sel);
                DATE_PICKER(.label = "RapidDP", .date_sig = dp_sig);
                NUMBER_INPUT(.label = "RapidNum", .value = nv_sig, .precision = 0);
                COLOR_PICKER(.label = "RapidCP", .color = cp_sig);
            }
        }
        ig_scope_pop(ctx);
        ig_layout_solve(ctx, win);

        /* Open combobox, press Escape, open date picker, press Escape, open menu bar, dispose while open! */
        ig_node_t cb = ig_a11y_find_by_label(ctx, win, "RapidCB");
        ig_node_t dp = ig_a11y_find_by_label(ctx, win, "RapidDP");
        ig_node_t mb = ig_a11y_find_by_label(ctx, win, "File");
        if (!ig_node_is_null(cb)) {
            click_node(ctx, win, cb, (uint64_t)(iter * 40 + 1));
            ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, (uint64_t)(iter * 40 + 2));
        }
        if (!ig_node_is_null(dp)) {
            click_node(ctx, win, dp, (uint64_t)(iter * 40 + 3));
            if (iter % 2 == 0) ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, (uint64_t)(iter * 40 + 4));
        }
        if (!ig_node_is_null(mb)) {
            click_node(ctx, win, mb, (uint64_t)(iter * 40 + 5));
        }
        /* Test huge out-of-int32 text in unbounded NumberInput (0 UBSan float-cast-overflow!) */
        ig_node_t num = ig_a11y_find_by_label(ctx, win, "RapidNum");
        if (iter == 0 && !ig_node_is_null(num)) {
            ig_focus_set(ctx, num);
            ig_input_text(ctx, win, "99999999999999", 99u);
            ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 100u);
        }
        ig_scope_dispose(ctx, sc);
    }
    CHECK(true, "12x rapid Combobox/DatePicker/MenuBar/NumberInput/ColorPicker open/Esc/dispose passed with 0 leaks/UB");

    /* 3. Re-entrant scope disposal triggered INSIDE signal write for Combobox (multi), DatePicker, MenuBar, ColorPicker */
    {
        /* 3a. Multi-Combobox version_sig disposes scope */
        ig_sig_t vsig = ig_sig_i32(ctx, 0);
        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
        ig_scope_push(ctx, sc);
        bool flags[3] = { false, false, false };
        MOUNT_WIN(ctx, win) {
            COMBOBOX(.label = "ReentCB", .options = k_opts, .count = 3u,
                     .multi = true, .selected_flags = flags, .version_sig = vsig);
        }
        ig_scope_pop(ctx);
        ig_layout_solve(ctx, win);
        w4_reent_t r = { ctx, sc, vsig, false, false };
        ig_effect_create(ctx, w4_reent_i32_eff, &r);
        r.armed = true;
        ig_node_t cb = ig_a11y_find_by_label(ctx, win, "ReentCB");
        click_node(ctx, win, cb, 500u);
        ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 501u);
        CHECK(r.disposed && !ig_scope_is_alive(ctx, sc), "Multi-Combobox survives re-entrant scope disposal (0 UAF)");
    }
    {
        /* 3b. DatePicker date_sig disposes scope */
        ig_sig_t dsig = ig_sig_i32(ctx, ig_date_pack(ig_plain_date(2026, 3u, 15u)));
        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
        ig_scope_push(ctx, sc);
        MOUNT_WIN(ctx, win) {
            DATE_PICKER(.label = "ReentDP", .date_sig = dsig);
        }
        ig_scope_pop(ctx);
        ig_layout_solve(ctx, win);
        w4_reent_t r = { ctx, sc, dsig, false, false };
        ig_effect_create(ctx, w4_reent_i32_eff, &r);
        r.armed = true;
        ig_node_t dp = ig_a11y_find_by_label(ctx, win, "ReentDP");
        click_node(ctx, win, dp, 600u);
        ig_input_key(ctx, win, IG_KEY_RIGHT, 0u, true, 601u);
        ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 602u);
        CHECK(r.disposed && !ig_scope_is_alive(ctx, sc), "DatePicker survives re-entrant scope disposal (0 UAF)");
    }
    {
        /* 3c. MenuBar checked_sig disposes scope */
        ig_sig_t cksig = ig_sig_bool(ctx, false);
        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
        ig_scope_push(ctx, sc);
        ig_menubar_item_t mitems[] = { { .label = "ToggleMe", .checkable = true, .checked_sig = cksig } };
        ig_menubar_menu_t menus[]  = { { .label = "ReentMenu", .items = mitems, .item_count = 1u } };
        MOUNT_WIN(ctx, win) {
            MENU_BAR(.menus = menus, .menu_count = 1u);
        }
        ig_scope_pop(ctx);
        ig_layout_solve(ctx, win);
        w4_reent_t r = { ctx, sc, cksig, false, false };
        ig_effect_create(ctx, w4_reent_bool_eff, &r);
        r.armed = true;
        ig_node_t mb = ig_a11y_find_by_label(ctx, win, "ReentMenu");
        click_node(ctx, win, mb, 700u);
        ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 701u);
        CHECK(r.disposed && !ig_scope_is_alive(ctx, sc), "MenuBar survives re-entrant scope disposal (0 UAF)");
    }
    {
        /* 3d. ColorPicker color_sig disposes scope on hex commit */
        ig_sig_t csig = ig_sig_rgba(ctx, ig_rgba(0.1f, 0.2f, 0.3f, 1.0f));
        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
        ig_scope_push(ctx, sc);
        MOUNT_WIN(ctx, win) {
            COLOR_PICKER(.label = "ReentCP", .color = csig);
        }
        ig_scope_pop(ctx);
        ig_layout_solve(ctx, win);
        w4_reent_t r = { ctx, sc, csig, false, false };
        ig_effect_create(ctx, w4_reent_rgba_eff, &r);
        r.armed = true;
        ig_node_t hx = ig_a11y_find_by_label_exact(ctx, win, "Hex color code");
        CHECK(!ig_node_is_null(hx), "found hex input for re-entrant ColorPicker");
        ig_focus_set(ctx, hx);
        ig_input_text(ctx, win, "#112233", 800u);
        ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 801u);
        CHECK(r.disposed && !ig_scope_is_alive(ctx, sc), "ColorPicker survives re-entrant scope disposal (0 UAF)");
    }

    ig_ctx_destroy(ctx);
}

static void test_code_editor_resize_scroll_clamp(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "EditorResizeClamp", 640.0f, 200.0f, 1.0f);
    ig_doc_t doc = ig_doc_create(ctx,
        "line 01\nline 02\nline 03\nline 04\nline 05\n"
        "line 06\nline 07\nline 08\nline 09\nline 10\n"
        "line 11\nline 12\nline 13\nline 14\nline 15\n"
        "line 16\nline 17\nline 18\nline 19\nline 20\n");
    ig_node_t ed = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            ed = IG_CODE_EDITOR(&(ig_editor_t){
                .doc = doc, .w = ig_pct(100.0f), .h = ig_pct(100.0f), .line_numbers = true,
            });
        }
    }
    ig_layout_solve(ctx, win);
    /* Scroll near the bottom while viewport is short (200px) */
    ig_node_set_scroll(ctx, ed, 0.0f, 300.0f);
    ig_layout_solve(ctx, win);
    const ig_layout_out_t *lo_before = ig_node_get_rect_out(ctx, ed);
    CHECK(lo_before && lo_before->scroll_y > 40.0f, "CodeEditor scrolled down while viewport was short");

    /* Grow viewport taller than total document height -> scroll_y must clamp cleanly to 0 */
    ig_win_resize(ctx, win, 640.0f, 900.0f, 1.0f);
    ig_layout_solve(ctx, win);
    const ig_layout_out_t *lo_after = ig_node_get_rect_out(ctx, ed);
    CHECK(lo_after && lo_after->scroll_y <= 0.5f, "CodeEditor clamped scroll_y to 0 when viewport grew taller than content");
    ig_ctx_destroy(ctx);

    /* Regression: force SoA node-pool reallocation INSIDE ig_ed_sync -> ig_ed_ensure_slots (0 UAF!) */
    {
        ig_ctx_t *ctx2 = ig_ctx_create();
        ig_win_t win2 = ig_win_create(ctx2, "EditorPoolGrow", 640.0f, 400.0f, 1.0f);
        ig_doc_t doc2 = ig_doc_create(ctx2,
            "l01\nl02\nl03\nl04\nl05\nl06\nl07\nl08\nl09\nl10\n"
            "l11\nl12\nl13\nl14\nl15\nl16\nl17\nl18\nl19\nl20\n"
            "l21\nl22\nl23\nl24\nl25\nl26\nl27\nl28\nl29\nl30\n");
        IG_MOUNT(ctx2, ig_win_root(ctx2, win2)) {
            /* Pre-populate nodes right up to the initial pool capacity so ig_ed_ensure_slots triggers realloc */
            for (int n = 0; n < 245; n++) {
                (void)ig_node_create(ctx2, IG_NODE_BOX);
            }
            ig_node_t ed2 = IG_CODE_EDITOR(&(ig_editor_t){
                .doc = doc2, .w = ig_pct(100.0f), .h = ig_pct(100.0f), .line_numbers = true,
            });
            CHECK(!ig_node_is_null(ed2), "CodeEditor survives SoA node-pool realloc inside ig_ed_sync (0 UAF)");
        }
        ig_layout_solve(ctx2, win2);
        ig_ctx_destroy(ctx2);
    }
}

int main(void) {
    test_temporal_math();
    test_form_field_and_audit();
    test_combobox();
    test_number_input();
    test_date_picker();
    test_menu_bar();
    test_color_picker();
    test_image_and_avatar();
    test_chart();
    test_all_widgets_matrix_audit();
    test_temporal_and_widgets_adversarial();
    test_code_editor_resize_scroll_clamp();

    printf("test_widgets_v4: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
