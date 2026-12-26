#include "ig_w4_internal.h"

/* ==================== 4. IG_DATE_PICKER (Powered by ig_temporal.h) ==================== */

typedef struct w4_dp_rt w4_dp_rt_t;

typedef struct {
    ig_alloc_t  alloc;
    w4_dp_rt_t *rt;
    uint8_t     cell_idx;
} w4_dp_cell_ud_t;

struct w4_dp_rt {
    ig_alloc_t      alloc;
    ig_ctx_t       *ctx;
    ig_node_t       trigger;
    ig_node_t       val_txt;
    ig_node_t       pop;
    ig_node_t       month_lbl;
    ig_node_t       nav_btns[4];
    ig_node_t       cells[42];
    ig_node_t       cell_txts[42];
    ig_plain_date_t cell_dates[42];
    bool            cell_valid[42];
    ig_node_t       hour_txt;
    ig_node_t       min_txt;
    ig_node_t       win_root;
    ig_sig_t        date_sig;
    ig_sig_t        end_date_sig;
    ig_sig_t        iso_sig;
    ig_sig_t        open_sig;
    ig_plain_date_t sel_date;
    ig_plain_date_t end_date;
    ig_plain_date_t cursor_date;
    ig_plain_date_t today;
    ig_plain_date_t min_date;
    ig_plain_date_t max_date;
    ig_plain_time_t cur_time;
    int32_t         view_year;
    uint8_t         view_month;
    uint8_t         first_dow;
    bool            has_today_override;
    bool            range_mode;
    bool            picking_end;
    bool            show_time;
    uint32_t        outside_lid;
    uint32_t        key_cap_lid;
    bool            ovl_counted;
    void          (*on_change)(ig_ctx_t *ctx, ig_plain_date_t date, void *ud);
    void          (*on_range_change)(ig_ctx_t *ctx, ig_date_range_t range, void *ud);
    void          (*on_datetime_change)(ig_ctx_t *ctx, ig_plain_datetime_t dt, void *ud);
    void           *ud;
};

static const char *const k_w4_months[12] = {
    "January", "February", "March", "April", "May", "June",
    "July", "August", "September", "October", "November", "December"
};

static const char *const k_w4_wdays_sun[7] = { "Su", "Mo", "Tu", "We", "Th", "Fr", "Sa" };
static const char *const k_w4_wdays_mon[7] = { "Mo", "Tu", "We", "Th", "Fr", "Sa", "Su" };

static void w4_dp_cell_free(void *ud) {
    w4_dp_cell_ud_t *c = (w4_dp_cell_ud_t *)ud;
    if (!c) return;
    ig_alloc_t a = c->alloc;
    ig_mem_free(&a, c);
}

static void w4_dp_cleanup(void *ud) {
    w4_dp_rt_t *rt = (w4_dp_rt_t *)ud;
    if (!rt) return;
    if (rt->ctx) {
        w4_ovl_set(rt->ctx, IG_OVL_POPOVER, &rt->ovl_counted, false);
        if (rt->outside_lid && ig_node_is_alive(rt->ctx, rt->win_root)) {
            ig_node_off(rt->ctx, rt->win_root, rt->outside_lid);
        }
        if (rt->key_cap_lid && ig_node_is_alive(rt->ctx, rt->win_root)) {
            ig_node_off(rt->ctx, rt->win_root, rt->key_cap_lid);
        }
        if (ig_node_is_alive(rt->ctx, rt->pop)) {
            ig_node_destroy(rt->ctx, rt->pop);
        }
    }
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt);
}

static bool w4_dp_date_in_bounds(const w4_dp_rt_t *rt, ig_plain_date_t d) {
    if (!ig_date_is_valid(d)) return false;
    if (ig_date_is_valid(rt->min_date) && ig_date_compare(d, rt->min_date) < 0) return false;
    if (ig_date_is_valid(rt->max_date) && ig_date_compare(d, rt->max_date) > 0) return false;
    return true;
}

static void w4_dp_format_display(const w4_dp_rt_t *rt, char *out, size_t cap) {
    char d1[16];
    if (!ig_date_format_iso(rt->sel_date, d1, sizeof(d1))) {
        snprintf(out, cap, "YYYY-MM-DD");
        return;
    }
    if (rt->range_mode && ig_date_is_valid(rt->end_date)) {
        char d2[16];
        if (ig_date_format_iso(rt->end_date, d2, sizeof(d2))) {
            snprintf(out, cap, "%s .. %s", d1, d2);
            return;
        }
    }
    if (rt->show_time) {
        snprintf(out, cap, "%s %02u:%02u", d1, (unsigned)rt->cur_time.hour, (unsigned)rt->cur_time.minute);
        return;
    }
    snprintf(out, cap, "%s", d1);
}

static void w4_dp_sync(ig_ctx_t *ctx, void *ud) {
    w4_dp_rt_t *rt = (w4_dp_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->trigger)) return;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    bool open = ig_sig_get_bool(ctx, rt->open_sig);

    /* Guarantee >= 24x24px WCAG 2.5.8 target size across 12..20px fonts while fitting 310px viewports */
    float rem_px = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    float target_rem = fmaxf(1.55f, 24.8f / rem_px);
    for (uint8_t ni = 0u; ni < 4u; ni++) {
        uint32_t nidx = 0u;
        if (ig_node_resolve(ctx, rt->nav_btns[ni], &nidx)) {
            ig_layout_ext_t *nlx = ig_node_layout_ext_ensure(ctx, nidx);
            if (nlx && (ig_len_unit(nlx->min_w) != IG_LEN_REM || fabsf(ig_len_val(nlx->min_w) - target_rem) > 0.01f)) {
                nlx->min_w = ig_rem(target_rem);
                nlx->min_h = ig_rem(target_rem);
                ig_node_mark_dirty(ctx, rt->nav_btns[ni], IG_DIRTY_LAYOUT);
            }
        }
    }
    for (uint8_t ci = 0u; ci < 42u; ci++) {
        uint32_t cidx = 0u;
        if (ig_node_resolve(ctx, rt->cells[ci], &cidx)) {
            ig_layout_ext_t *clx = ig_node_layout_ext_ensure(ctx, cidx);
            if (clx && (ig_len_unit(clx->min_w) != IG_LEN_REM || fabsf(ig_len_val(clx->min_w) - target_rem) > 0.01f)) {
                clx->min_w = ig_rem(target_rem);
                clx->min_h = ig_rem(target_rem);
                ig_node_mark_dirty(ctx, rt->cells[ci], IG_DIRTY_LAYOUT);
            }
        }
    }

    if (!ig_sig_is_null(rt->date_sig)) {
        ig_plain_date_t sd = ig_date_unpack(ig_sig_get_i32(ctx, rt->date_sig));
        if (ig_date_is_valid(sd)) rt->sel_date = sd;
    }
    if (rt->range_mode && !ig_sig_is_null(rt->end_date_sig)) {
        ig_plain_date_t ed = ig_date_unpack(ig_sig_get_i32(ctx, rt->end_date_sig));
        if (ig_date_is_valid(ed)) rt->end_date = ed;
    }
    if (!rt->has_today_override) {
        rt->today = ig_temporal_today(ctx);
    }

    char disp[48];
    w4_dp_format_display(rt, disp, sizeof(disp));
    if (ig_node_is_alive(ctx, rt->val_txt)) {
        ig_node_set_text(ctx, rt->val_txt, disp);
    }
    ig_a11y_set_value_str(ctx, rt->trigger, disp);
    ig_a11y_set_states(ctx, rt->trigger, IG_A11Y_STATE_EXPANDED, open);
    ig_node_set_display(ctx, rt->pop, open ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    w4_ovl_set(ctx, IG_OVL_POPOVER, &rt->ovl_counted, open);

    if (ig_node_is_alive(ctx, rt->month_lbl) && rt->view_month >= 1u && rt->view_month <= 12u) {
        char mbuf[32];
        snprintf(mbuf, sizeof(mbuf), "%s %d", k_w4_months[rt->view_month - 1u], (int)rt->view_year);
        ig_node_set_text(ctx, rt->month_lbl, mbuf);
    }

    if (rt->show_time) {
        if (ig_node_is_alive(ctx, rt->hour_txt)) {
            char hb[8];
            snprintf(hb, sizeof(hb), "%02u", (unsigned)rt->cur_time.hour);
            ig_node_set_text(ctx, rt->hour_txt, hb);
        }
        if (ig_node_is_alive(ctx, rt->min_txt)) {
            char mnb[8];
            snprintf(mnb, sizeof(mnb), "%02u", (unsigned)rt->cur_time.minute);
            ig_node_set_text(ctx, rt->min_txt, mnb);
        }
    }

    ig_plain_date_t first = ig_plain_date(rt->view_year, rt->view_month, 1u);
    uint8_t dow = ig_date_day_of_week(first);
    uint8_t lead = (uint8_t)((dow + 7u - (rt->first_dow % 7u)) % 7u);
    uint8_t dim  = ig_date_days_in_month(rt->view_year, rt->view_month);

    for (uint8_t i = 0u; i < 42u; i++) {
        ig_node_t cn = rt->cells[i];
        ig_node_t tn = rt->cell_txts[i];
        if (!ig_node_is_alive(ctx, cn)) continue;
        if (i >= lead && i < (uint8_t)(lead + dim)) {
            uint8_t day = (uint8_t)(i - lead + 1u);
            ig_plain_date_t d = ig_plain_date(rt->view_year, rt->view_month, day);
            bool in_b = w4_dp_date_in_bounds(rt, d);
            rt->cell_dates[i] = d;
            rt->cell_valid[i] = in_b;

            bool is_sel = (ig_date_compare(d, rt->sel_date) == 0) ||
                          (rt->range_mode && ig_date_is_valid(rt->end_date) && ig_date_compare(d, rt->end_date) == 0);
            bool in_rng = rt->range_mode && ig_date_is_valid(rt->end_date) &&
                          ig_date_compare(d, rt->sel_date) > 0 && ig_date_compare(d, rt->end_date) < 0;
            bool is_cur = (ig_date_compare(d, rt->cursor_date) == 0);
            bool is_tod = (ig_date_compare(d, rt->today) == 0);

            ig_style_t st = *ig_node_get_style(ctx, cn);
            ig_rgba_t rng_bg = ig_rgba_a(
                ig_rgba_mix(tok->surface_popover, tok->accent, tok->is_dark ? 0.24f : 0.17f), 1.0f);
            if (is_sel) {
                st.bg_kind    = IG_BG_SOLID;
                st.bg_tok     = IG_TOK_ACCENT;
                st.bg_color   = ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
                st.border_w   = 2.0f;
                st.border_tok = IG_TOK_FG_PRIMARY;
                st.elev       = IG_ELEV_1;
            } else if (in_rng || is_cur) {
                st.bg_kind    = IG_BG_SOLID;
                st.bg_tok     = IG_TOK_NONE;
                st.bg_color   = rng_bg;
                st.border_w   = (is_cur || is_tod) ? 2.0f : 1.0f;
                st.border_tok = IG_TOK_ACCENT_FG;
                st.elev       = IG_ELEV_0;
            } else {
                st.bg_kind    = IG_BG_NONE;
                st.bg_tok     = IG_TOK_NONE;
                st.bg_color   = ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
                st.border_w   = is_tod ? 2.0f : 0.0f;
                st.border_tok = is_tod ? IG_TOK_ACCENT_FG : IG_TOK_NONE;
                st.elev       = IG_ELEV_0;
            }
            st.opacity = in_b ? 1.0f : 0.40f;
            st.cursor  = in_b ? IG_CURSOR_POINTER : IG_CURSOR_NOT_ALLOWED;
            ig_node_set_style(ctx, cn, &st);

            char db[8], al[24];
            snprintf(db, sizeof(db), "%u", (unsigned)day);
            ig_date_format_iso(d, al, sizeof(al));
            ig_color_tok_t day_fg = IG_TOK_FG_PRIMARY;
            if (is_sel) {
                day_fg = IG_TOK_ACCENT_ON;
            } else if (is_tod) {
                if ((in_rng || is_cur) && ig_wcag_contrast(tok->accent_fg, rng_bg) < 4.6f) {
                    day_fg = IG_TOK_FG_PRIMARY;
                } else {
                    day_fg = IG_TOK_ACCENT_FG;
                }
            }
            ig_node_set_text_style(ctx, tn, IG_TYPE_SMALL, day_fg, ig_rgba(0, 0, 0, 0), false);
            ig_node_set_text(ctx, tn, db);
            if (is_sel || is_tod || is_cur) {
                ig_text_span_t sp;
                memset(&sp, 0, sizeof(sp));
                sp.start     = 0u;
                sp.len       = (uint32_t)strlen(db);
                sp.fg_tok    = day_fg;
                sp.bold      = true;
                sp.underline = is_tod;
                ig_node_set_text_spans(ctx, tn, &sp, 1u);
            } else {
                ig_node_set_text_spans(ctx, tn, NULL, 0u);
            }
            ig_a11y_set_role(ctx, cn, IG_A11Y_ROLE_BUTTON);
            ig_a11y_set_label(ctx, cn, al);
            ig_a11y_set_description(ctx, cn, is_tod ? "Today" : NULL);
            ig_a11y_set_states(ctx, cn, IG_A11Y_STATE_DISABLED, !in_b);
            ig_a11y_set_states(ctx, cn, IG_A11Y_STATE_FOCUSABLE, false);
            ig_a11y_set_states(ctx, cn, IG_A11Y_STATE_SELECTED, is_sel);
            ig_a11y_set_states(ctx, cn, IG_A11Y_STATE_HIDDEN, false);
        } else {
            rt->cell_valid[i] = false;
            ig_style_t st = *ig_node_get_style(ctx, cn);
            st.bg_kind  = IG_BG_NONE;
            st.bg_tok   = IG_TOK_NONE;
            st.border_w = 0.0f;
            st.elev     = IG_ELEV_0;
            st.cursor   = IG_CURSOR_DEFAULT;
            st.opacity  = 1.0f;
            ig_node_set_style(ctx, cn, &st);
            ig_node_set_text_spans(ctx, tn, NULL, 0u);
            ig_node_set_text(ctx, tn, "");
            ig_a11y_set_role(ctx, cn, IG_A11Y_ROLE_NONE);
            ig_a11y_set_description(ctx, cn, NULL);
            ig_a11y_set_states(ctx, cn, IG_A11Y_STATE_FOCUSABLE, false);
            ig_a11y_set_states(ctx, cn, IG_A11Y_STATE_HIDDEN, true);
        }
    }
}

static void w4_dp_commit_date(ig_ctx_t *ctx, w4_dp_rt_t *rt, ig_plain_date_t d, bool close_pop) {
    if (!w4_dp_date_in_bounds(rt, d)) return;
    ig_node_t trig = rt->trigger;
    ig_sig_t dsig  = rt->date_sig;
    ig_sig_t edsig = rt->end_date_sig;
    ig_sig_t isig  = rt->iso_sig;
    ig_sig_t osig  = rt->open_sig;
    bool show_t    = rt->show_time;
    ig_plain_time_t cur_t = rt->cur_time;
    void (*on_chg)(ig_ctx_t *, ig_plain_date_t, void *) = rt->on_change;
    void (*on_rng)(ig_ctx_t *, ig_date_range_t, void *) = rt->on_range_change;
    void (*on_dt)(ig_ctx_t *, ig_plain_datetime_t, void *) = rt->on_datetime_change;
    void *cud = rt->ud;

    rt->cursor_date = d;
    rt->view_year   = d.year;
    rt->view_month  = d.month;

    if (rt->range_mode) {
        if (!rt->picking_end) {
            rt->sel_date    = d;
            rt->end_date    = d;
            rt->picking_end = true;
            close_pop       = false;
        } else {
            if (ig_date_compare(d, rt->sel_date) < 0) {
                rt->end_date = rt->sel_date;
                rt->sel_date = d;
            } else {
                rt->end_date = d;
            }
            rt->picking_end = false;
        }
        ig_date_range_t rng = { rt->sel_date, rt->end_date };
        char disp[48];
        w4_dp_format_display(rt, disp, sizeof(disp));
        if (!ig_sig_is_null(dsig)) ig_sig_set_i32(ctx, dsig, ig_date_pack(rng.start));
        if (ig_node_is_alive(ctx, trig) && !ig_sig_is_null(edsig)) ig_sig_set_i32(ctx, edsig, ig_date_pack(rng.end));
        if (ig_node_is_alive(ctx, trig) && !ig_sig_is_null(isig)) ig_sig_set_str(ctx, isig, disp);
        if (!ig_node_is_alive(ctx, trig)) return;
        if (close_pop) {
            ig_sig_set_bool(ctx, osig, false);
            if (ig_node_is_alive(ctx, trig)) ig_focus_set(ctx, trig);
        } else {
            w4_dp_sync(ctx, rt);
        }
        if (on_rng && ig_node_is_alive(ctx, trig)) {
            on_rng(ctx, rng, cud);
        }
        return;
    }

    rt->sel_date = d;
    char iso[32];
    if (show_t) {
        ig_datetime_format_iso(ig_plain_datetime(d, cur_t), false, iso, sizeof(iso));
    } else {
        ig_date_format_iso(d, iso, sizeof(iso));
    }
    if (!ig_sig_is_null(dsig)) ig_sig_set_i32(ctx, dsig, ig_date_pack(d));
    if (ig_node_is_alive(ctx, trig) && !ig_sig_is_null(isig)) ig_sig_set_str(ctx, isig, iso);
    if (!ig_node_is_alive(ctx, trig)) return;
    if (close_pop) {
        ig_sig_set_bool(ctx, osig, false);
        if (ig_node_is_alive(ctx, trig)) ig_focus_set(ctx, trig);
    } else {
        w4_dp_sync(ctx, rt);
    }
    if (on_chg && ig_node_is_alive(ctx, trig)) {
        on_chg(ctx, d, cud);
    }
    if (show_t && on_dt && ig_node_is_alive(ctx, trig)) {
        on_dt(ctx, ig_plain_datetime(d, cur_t), cud);
    }
}

static void w4_dp_shift_month(ig_ctx_t *ctx, w4_dp_rt_t *rt, int32_t dm) {
    ig_plain_date_t base = ig_plain_date(rt->view_year, rt->view_month, 1u);
    ig_plain_date_t nxt  = ig_date_add_months(base, dm);
    rt->view_year  = nxt.year;
    rt->view_month = nxt.month;
    rt->cursor_date = ig_date_add_months(rt->cursor_date, dm);
    rt->cursor_date = ig_date_clamp(rt->cursor_date, rt->min_date, rt->max_date);
    w4_dp_sync(ctx, rt);
}

static void w4_dp_prev_yr(ig_ev_t *ev, void *ud)  { w4_dp_shift_month(ev->ctx, (w4_dp_rt_t *)ud, -12); ev->stop_propagation = true; }
static void w4_dp_prev_mo(ig_ev_t *ev, void *ud)  { w4_dp_shift_month(ev->ctx, (w4_dp_rt_t *)ud, -1);  ev->stop_propagation = true; }
static void w4_dp_next_mo(ig_ev_t *ev, void *ud)  { w4_dp_shift_month(ev->ctx, (w4_dp_rt_t *)ud, +1);  ev->stop_propagation = true; }
static void w4_dp_next_yr(ig_ev_t *ev, void *ud)  { w4_dp_shift_month(ev->ctx, (w4_dp_rt_t *)ud, +12); ev->stop_propagation = true; }
static void w4_dp_prev_yr_key(ig_ev_t *ev, void *ud) { if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) { w4_dp_prev_yr(ev, ud); ev->prevent_default = true; } }
static void w4_dp_prev_mo_key(ig_ev_t *ev, void *ud) { if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) { w4_dp_prev_mo(ev, ud); ev->prevent_default = true; } }
static void w4_dp_next_mo_key(ig_ev_t *ev, void *ud) { if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) { w4_dp_next_mo(ev, ud); ev->prevent_default = true; } }
static void w4_dp_next_yr_key(ig_ev_t *ev, void *ud) { if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) { w4_dp_next_yr(ev, ud); ev->prevent_default = true; } }

static void w4_dp_today_click(ig_ev_t *ev, void *ud) {
    w4_dp_rt_t *rt = (w4_dp_rt_t *)ud;
    ig_plain_date_t td = rt->has_today_override ? rt->today : ig_temporal_today(ev->ctx);
    td = ig_date_clamp(td, rt->min_date, rt->max_date);
    rt->picking_end = false;
    w4_dp_commit_date(ev->ctx, rt, td, !rt->range_mode && !rt->show_time);
    ev->stop_propagation = true;
}

static void w4_dp_time_step(ig_ctx_t *ctx, w4_dp_rt_t *rt, int32_t dh, int32_t dm) {
    int32_t h = ((int32_t)rt->cur_time.hour + dh) % 24;
    if (h < 0) h += 24;
    int32_t m = ((int32_t)rt->cur_time.minute + dm) % 60;
    if (m < 0) m += 60;
    rt->cur_time.hour   = (uint8_t)h;
    rt->cur_time.minute = (uint8_t)m;
    w4_dp_commit_date(ctx, rt, rt->sel_date, false);
}

static void w4_dp_hr_dec(ig_ev_t *ev, void *ud)  { w4_dp_time_step(ev->ctx, (w4_dp_rt_t *)ud, -1, 0); ev->stop_propagation = true; }
static void w4_dp_hr_inc(ig_ev_t *ev, void *ud)  { w4_dp_time_step(ev->ctx, (w4_dp_rt_t *)ud, +1, 0); ev->stop_propagation = true; }
static void w4_dp_min_dec(ig_ev_t *ev, void *ud) { w4_dp_time_step(ev->ctx, (w4_dp_rt_t *)ud, 0, -5); ev->stop_propagation = true; }
static void w4_dp_min_inc(ig_ev_t *ev, void *ud) { w4_dp_time_step(ev->ctx, (w4_dp_rt_t *)ud, 0, +5); ev->stop_propagation = true; }

static void w4_dp_cell_click(ig_ev_t *ev, void *ud) {
    w4_dp_cell_ud_t *c = (w4_dp_cell_ud_t *)ud;
    if (!c || !c->rt || !c->rt->cell_valid[c->cell_idx]) return;
    w4_dp_commit_date(ev->ctx, c->rt, c->rt->cell_dates[c->cell_idx], !c->rt->show_time);
    ev->stop_propagation = true;
}

static void w4_dp_trig_click(ig_ev_t *ev, void *ud) {
    w4_dp_rt_t *rt = (w4_dp_rt_t *)ud;
    bool nxt = !ig_sig_get_bool(ev->ctx, rt->open_sig);
    if (nxt) {
        rt->cursor_date = rt->sel_date;
        rt->view_year   = rt->sel_date.year;
        rt->view_month  = rt->sel_date.month;
        rt->picking_end = false;
    }
    ig_focus_set(ev->ctx, rt->trigger);
    ig_sig_set_bool(ev->ctx, rt->open_sig, nxt);
    ev->stop_propagation = true;
}

static void w4_dp_key(ig_ev_t *ev, void *ud) {
    w4_dp_rt_t *rt = (w4_dp_rt_t *)ud;
    bool open = ig_sig_get_bool(ev->ctx, rt->open_sig);
    if (!open) {
        if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE || ev->key == IG_KEY_DOWN) {
            rt->cursor_date = rt->sel_date;
            rt->view_year   = rt->sel_date.year;
            rt->view_month  = rt->sel_date.month;
            ig_sig_set_bool(ev->ctx, rt->open_sig, true);
            ev->prevent_default = true;
        }
        return;
    }

    ig_plain_date_t nxt = rt->cursor_date;
    bool moved = false;
    if (ev->key == IG_KEY_LEFT)       { nxt = ig_date_add_days(nxt, -1); moved = true; }
    else if (ev->key == IG_KEY_RIGHT) { nxt = ig_date_add_days(nxt, +1); moved = true; }
    else if (ev->key == IG_KEY_UP)    { nxt = ig_date_add_days(nxt, -7); moved = true; }
    else if (ev->key == IG_KEY_DOWN)  { nxt = ig_date_add_days(nxt, +7); moved = true; }
    else if (ev->key == IG_KEY_PAGE_UP) {
        nxt = ig_date_add_months(nxt, (ev->mods & IG_MOD_SHIFT) ? -12 : -1);
        moved = true;
    } else if (ev->key == IG_KEY_PAGE_DOWN) {
        nxt = ig_date_add_months(nxt, (ev->mods & IG_MOD_SHIFT) ? +12 : +1);
        moved = true;
    } else if (ev->key == IG_KEY_HOME) {
        nxt = ig_plain_date(rt->view_year, rt->view_month, 1u);
        moved = true;
    } else if (ev->key == IG_KEY_END) {
        nxt = ig_plain_date(rt->view_year, rt->view_month, ig_date_days_in_month(rt->view_year, rt->view_month));
        moved = true;
    } else if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        w4_dp_commit_date(ev->ctx, rt, rt->cursor_date, !rt->show_time);
        ev->prevent_default = true;
        return;
    } else if (ev->key == IG_KEY_ESCAPE) {
        ig_node_t trig = rt->trigger;
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
        if (ig_node_is_alive(ev->ctx, trig)) ig_focus_set(ev->ctx, trig);
        ev->prevent_default = true;
        ev->stop_propagation = true;
        return;
    }

    if (moved) {
        nxt = ig_date_clamp(nxt, rt->min_date, rt->max_date);
        rt->cursor_date = nxt;
        rt->view_year   = nxt.year;
        rt->view_month  = nxt.month;
        w4_dp_sync(ev->ctx, rt);
        ev->prevent_default = true;
    }
}

static void w4_dp_key_cap(ig_ev_t *ev, void *ud) {
    w4_dp_rt_t *rt = (w4_dp_rt_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    if (!ig_sig_get_bool(ev->ctx, rt->open_sig)) return;
    if (w4_ovl_higher_open(ev->ctx, IG_OVL_POPOVER)) return;
    if (!ig_node_is_effectively_visible(ev->ctx, rt->pop)) return;
    if (ev->key == IG_KEY_ESCAPE) {
        ig_node_t trig = rt->trigger;
        ig_focus_enter_keyboard_mode(ev->ctx);
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
        if (ig_node_is_alive(ev->ctx, trig)) ig_focus_set(ev->ctx, trig);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }
    if (ev->key == IG_KEY_TAB) {
        uint32_t pidx = 0u;
        if (!ig_node_resolve(ev->ctx, rt->pop, &pidx)) return;
        ig_node_t *list = NULL;
        uint32_t count = 0u, cap = 0u;
        ig_event_collect_focusables(ev->ctx, pidx, true, &list, &count, &cap);
        int dir = (ev->mods & IG_MOD_SHIFT) ? -1 : +1;
        ig_node_t cur = ig_focus_get(ev->ctx);
        int cur_pos = -1;
        for (uint32_t i = 0u; i < count; i++) {
            if (ig_node_eq(list[i], cur)) { cur_pos = (int)i; break; }
        }
        if (count > 0u && cur_pos >= 0 &&
            ((dir > 0 && cur_pos + 1 < (int)count) || (dir < 0 && cur_pos > 0))) {
            uint32_t nxt = (uint32_t)(cur_pos + dir);
            ig_focus_enter_keyboard_mode(ev->ctx);
            ig_focus_set(ev->ctx, list[nxt]);
            ig_mem_free(&ev->ctx->alloc, list);
            ev->stop_propagation = true;
            ev->prevent_default  = true;
            return;
        }
        if (count > 0u && cur_pos < 0 && dir > 0 && ig_node_eq(cur, rt->trigger)) {
            ig_focus_enter_keyboard_mode(ev->ctx);
            ig_focus_set(ev->ctx, list[0]);
            ig_mem_free(&ev->ctx->alloc, list);
            ev->stop_propagation = true;
            ev->prevent_default  = true;
            return;
        }
        ig_mem_free(&ev->ctx->alloc, list);

        /* Non-modal Tab-out: dismiss DatePicker popover, anchor at trigger, and continue sequential focus! */
        ig_node_t trig = ig_node_is_alive(ev->ctx, rt->trigger) ? rt->trigger : IG_NODE_NULL;
        ig_node_set_display(ev->ctx, rt->pop, IG_DISPLAY_NONE);
        w4_ovl_set(ev->ctx, IG_OVL_POPOVER, &rt->ovl_counted, false);
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
        if (!ig_node_is_null(trig)) ig_focus_set(ev->ctx, trig);
        else                        ig_focus_clear(ev->ctx);
        if (dir >= 0) (void)ig_focus_next(ev->ctx, ev->win);
        else          (void)ig_focus_prev(ev->ctx, ev->win);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void w4_dp_outside_down(ig_ev_t *ev, void *ud) {
    w4_dp_rt_t *rt = (w4_dp_rt_t *)ud;
    if (!ig_sig_get_bool(ev->ctx, rt->open_sig)) return;
    if (!w4_node_is_desc(ev->ctx, ev->target, rt->trigger) &&
        !w4_node_is_desc(ev->ctx, ev->target, rt->pop)) {
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
    }
}

ig_node_t ig_build_date_picker(ig_ctx_t *ctx, const ig_date_picker_t *spec) {
    ig_node_t col = ig_build_col(ctx, &(const ig_col_t){
        .gap = ig_rem(0.30f),
        .w   = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
    });
    if (!spec || ig_node_is_null(col)) return col;

    const char *albl = (spec->a11y_label && spec->a11y_label[0])
                     ? spec->a11y_label
                     : ((spec->label && spec->label[0]) ? spec->label : "Date");

    ig_builder_push(ctx, col);
    if (spec->label && spec->label[0]) {
        ig_build_text(ctx, spec->label, &(const ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
        });
    }

    ig_node_t trig = ig_build_box(ctx, &(const ig_box_t){
                    .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
            .gap = ig_rem(0.50f), .pad = ig_pad_xy_rem(0.75f, 0.40f),
            .w = ig_pct(100.0f), .min_h = ig_rem(2.35f),
            .cursor = IG_CURSOR_POINTER,
                    .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
            .border_w = 1.0f, .radius_rem = 0.35f,
        .role       = IG_A11Y_ROLE_COMBOBOX,
        .a11y_label = albl,
    });
    ig_a11y_set_states(ctx, trig, IG_A11Y_STATE_FOCUSABLE, true);
    ig_builder_push(ctx, trig);
    ig_node_t vtxt = ig_build_text(ctx, spec->placeholder ? spec->placeholder : "YYYY-MM-DD", &(const ig_text_t){
        .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true,
        .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
    });
    ig_node_set_text_dyn_flag(ctx, vtxt, IG_TEXT_DYN_INPUT_FIXED, true);
    {
        uint32_t vidx = 0u;
        if (ig_node_resolve(ctx, vtxt, &vidx)) {
            ctx->nodes.layout_hot[vidx].flex_grow   = 1.0f;
            ctx->nodes.layout_hot[vidx].flex_shrink = 1.0f;
            ig_layout_ext_t *vlx = ig_node_layout_ext_ensure(ctx, vidx);
            if (vlx) vlx->min_w = ig_px(0.0f);
        }
    }
    ig_build_icon(ctx, IG_ICON_CHEVRON_DOWN, &(const ig_icon_spec_t){
        .size_rem = 0.90f, .fg_tok = IG_TOK_FG_SECONDARY,
    });
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    ig_node_t wroot = w4_find_win_root(ctx, trig);
    if (ig_node_is_null(wroot)) wroot = col;
    ig_node_t proot = w4_find_portal_root(ctx, trig);
    if (ig_node_is_null(proot)) proot = wroot;

    w4_dp_rt_t *rt = (w4_dp_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_dp_rt_t));
    if (!rt) return trig;

    ig_plain_date_t init_d = spec->initial;
    if (!ig_sig_is_null(spec->date_sig)) {
        ig_plain_date_t sd = ig_date_unpack(ig_sig_get_i32(ctx, spec->date_sig));
        if (ig_date_is_valid(sd)) init_d = sd;
    }
    if (!ig_date_is_valid(init_d)) init_d = ig_temporal_today(ctx);
    init_d = ig_date_clamp(init_d, spec->min_date, spec->max_date);

    rt->alloc              = ctx->alloc;
    rt->ctx                = ctx;
    rt->trigger            = trig;
    rt->val_txt            = vtxt;
    rt->win_root           = wroot;
    rt->date_sig           = spec->date_sig;
    rt->end_date_sig       = spec->end_date_sig;
    rt->iso_sig            = spec->iso_sig;
    rt->open_sig           = ig_sig_bool(ctx, false);
    rt->sel_date           = init_d;
    rt->end_date           = ig_date_is_valid(spec->initial_end) ? spec->initial_end : init_d;
    rt->cursor_date        = init_d;
    rt->has_today_override = ig_date_is_valid(spec->today);
    rt->today              = rt->has_today_override ? spec->today : ig_temporal_today(ctx);
    rt->min_date           = spec->min_date;
    rt->max_date           = spec->max_date;
    rt->cur_time           = ig_time_is_valid(spec->initial_time) ? spec->initial_time : ig_plain_time(9u, 0u, 0u, 0u);
    rt->view_year          = init_d.year;
    rt->view_month         = init_d.month;
    rt->first_dow          = spec->first_day_of_week % 7u;
    rt->range_mode         = spec->range_mode;
    rt->show_time          = spec->show_time;
    rt->on_change          = spec->on_change;
    rt->on_range_change    = spec->on_range_change;
    rt->on_datetime_change = spec->on_datetime_change;
    rt->ud                 = spec->ud;

    /* Portal-root-contained calendar popover (fits cleanly inside 310px narrow viewports too!) */
    rt->pop = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, proot, rt->pop);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display          = IG_DISPLAY_NONE;
        li.pos              = IG_POS_ANCHORED;
        li.anchor           = trig;
        li.anchor_side      = IG_SIDE_BOTTOM;
        li.anchor_offset_px = 5.0f;
        li.flip_clamp       = true;
        li.dir              = IG_DIR_COL;
        li.pad              = ig_pad_rem(0.60f);
        li.gap_y            = ig_rem(0.40f);
        li.width            = ig_rem(16.6f);
        li.max_w            = ig_pct(96.0f);
        ig_node_set_layout(ctx, rt->pop, &li);

        ig_style_t st = ig_style_default();
        st.bg_kind          = IG_BG_SOLID;
        st.bg_tok           = IG_TOK_SURFACE_POPOVER;
        st.border_w         = 1.0f;
        st.border_tok       = IG_TOK_BORDER_SUBTLE;
        st.radius           = ig_radii_all(ctx->tokens.rad_md);
        st.elev             = IG_ELEV_3;
        st.inner_rim        = 0.15f;
        st.backdrop_blur_px = 18.0f;
        st.z_index          = 565;
        ig_node_set_style(ctx, rt->pop, &st);
        ig_a11y_set_role(ctx, rt->pop, IG_A11Y_ROLE_DIALOG);
        ig_a11y_set_label(ctx, rt->pop, albl);
    }

    ig_builder_push(ctx, rt->pop);

    /* Month / Year navigation header */
    ig_node_t hdr = ig_build_row(ctx, &(const ig_row_t){
        .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
        .gap = ig_rem(0.15f), .w = ig_pct(100.0f),
    });
    ig_builder_push(ctx, hdr);
    ig_node_t b_py = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .min_w = ig_rem(1.9f), .min_h = ig_rem(1.9f), .no_shrink = true,
                    .cursor = IG_CURSOR_POINTER,
        .bg_tok = IG_TOK_SURFACE_HIGHEST, .border_tok = IG_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.30f,
        .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Previous year",
    });
    ig_builder_push(ctx, b_py);
    ig_build_text(ctx, "<<", &(const ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true });
    ig_builder_pop(ctx);

    ig_node_t b_pm = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .min_w = ig_rem(1.9f), .min_h = ig_rem(1.9f), .no_shrink = true,
                    .cursor = IG_CURSOR_POINTER,
        .bg_tok = IG_TOK_SURFACE_HIGHEST, .border_tok = IG_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.30f,
        .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Previous month",
    });
    ig_builder_push(ctx, b_pm);
    ig_build_icon(ctx, IG_ICON_CHEVRON_LEFT, &(const ig_icon_spec_t){ .size_rem = 0.85f, .fg_tok = IG_TOK_FG_PRIMARY });
    ig_builder_pop(ctx);

    rt->month_lbl = ig_build_text(ctx, "January 2026", &(const ig_text_t){
        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .align = IG_TEXT_CENTER,
        .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
    });
    {
        uint32_t midx = 0u;
        if (ig_node_resolve(ctx, rt->month_lbl, &midx)) ctx->nodes.layout_hot[midx].flex_grow = 1.0f;
    }

    ig_node_t b_nm = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .min_w = ig_rem(1.9f), .min_h = ig_rem(1.9f), .no_shrink = true,
                    .cursor = IG_CURSOR_POINTER,
        .bg_tok = IG_TOK_SURFACE_HIGHEST, .border_tok = IG_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.30f,
        .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Next month",
    });
    ig_builder_push(ctx, b_nm);
    ig_build_icon(ctx, IG_ICON_CHEVRON_RIGHT, &(const ig_icon_spec_t){ .size_rem = 0.85f, .fg_tok = IG_TOK_FG_PRIMARY });
    ig_builder_pop(ctx);

    ig_node_t b_ny = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .min_w = ig_rem(1.9f), .min_h = ig_rem(1.9f), .no_shrink = true,
                    .cursor = IG_CURSOR_POINTER,
        .bg_tok = IG_TOK_SURFACE_HIGHEST, .border_tok = IG_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.30f,
        .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Next year",
    });
    ig_builder_push(ctx, b_ny);
    ig_build_text(ctx, ">>", &(const ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true });
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    rt->nav_btns[0] = b_py;
    rt->nav_btns[1] = b_pm;
    rt->nav_btns[2] = b_nm;
    rt->nav_btns[3] = b_ny;
    ig_a11y_set_states(ctx, b_py, IG_A11Y_STATE_FOCUSABLE, true);
    ig_a11y_set_states(ctx, b_pm, IG_A11Y_STATE_FOCUSABLE, true);
    ig_a11y_set_states(ctx, b_nm, IG_A11Y_STATE_FOCUSABLE, true);
    ig_a11y_set_states(ctx, b_ny, IG_A11Y_STATE_FOCUSABLE, true);
    ig_node_on(ctx, b_py, IG_EV_CLICK,    false, w4_dp_prev_yr,     rt);
    ig_node_on(ctx, b_py, IG_EV_KEY_DOWN, false, w4_dp_prev_yr_key, rt);
    ig_node_on(ctx, b_pm, IG_EV_CLICK,    false, w4_dp_prev_mo,     rt);
    ig_node_on(ctx, b_pm, IG_EV_KEY_DOWN, false, w4_dp_prev_mo_key, rt);
    ig_node_on(ctx, b_nm, IG_EV_CLICK,    false, w4_dp_next_mo,     rt);
    ig_node_on(ctx, b_nm, IG_EV_KEY_DOWN, false, w4_dp_next_mo_key, rt);
    ig_node_on(ctx, b_ny, IG_EV_CLICK,    false, w4_dp_next_yr,     rt);
    ig_node_on(ctx, b_ny, IG_EV_KEY_DOWN, false, w4_dp_next_yr_key, rt);

    /* 7-column weekday header */
    ig_node_t wgrid = ig_build_grid(ctx, &(const ig_grid_t){
        .cols = "1fr 1fr 1fr 1fr 1fr 1fr 1fr", .gap = ig_rem(0.12f),
    });
    {
        uint32_t wgidx = 0u;
        if (ig_node_resolve(ctx, wgrid, &wgidx)) ig_lh_set_w(&ctx->nodes.layout_hot[wgidx], ig_pct(100.0f));
    }
    ig_builder_push(ctx, wgrid);
    const char *const *wdays = (rt->first_dow == 1u) ? k_w4_wdays_mon : k_w4_wdays_sun;
    for (uint8_t wd = 0u; wd < 7u; wd++) {
        ig_build_text(ctx, wdays[wd], &(const ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .align = IG_TEXT_CENTER,
            .non_selectable = true,
        });
    }
    ig_builder_pop(ctx);

    /* 6x7 retained day grid (zero node churn when switching months!) */
    ig_node_t dgrid = ig_build_grid(ctx, &(const ig_grid_t){
        .cols = "1fr 1fr 1fr 1fr 1fr 1fr 1fr", .gap = ig_rem(0.12f),
    });
    {
        uint32_t dgidx = 0u;
        if (ig_node_resolve(ctx, dgrid, &dgidx)) ig_lh_set_w(&ctx->nodes.layout_hot[dgidx], ig_pct(100.0f));
    }
    ig_builder_push(ctx, dgrid);
    for (uint8_t ci = 0u; ci < 42u; ci++) {
        ig_node_t cell = ig_build_box(ctx, &(const ig_box_t){
                            .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                .min_w = ig_rem(1.9f), .min_h = ig_rem(1.9f),
            .radius_rem = 0.30f,
        });
        ig_builder_push(ctx, cell);
        ig_node_t ct = ig_build_text(ctx, "", &(const ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .align = IG_TEXT_CENTER,
            .non_selectable = true,
        });
        ig_builder_pop(ctx);
        rt->cells[ci]     = cell;
        rt->cell_txts[ci] = ct;

        w4_dp_cell_ud_t *cu = (w4_dp_cell_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_dp_cell_ud_t));
        if (cu) {
            cu->alloc    = ctx->alloc;
            cu->rt       = rt;
            cu->cell_idx = ci;
            ig_on_cleanup(ctx, w4_dp_cell_free, cu);
            ig_node_on(ctx, cell, IG_EV_CLICK, false, w4_dp_cell_click, cu);
        }
    }
    ig_builder_pop(ctx);

    /* Optional time selector row (HH:MM) */
    if (rt->show_time) {
        ig_node_t trow = ig_build_row(ctx, &(const ig_row_t){
            .align_x = IG_CENTER, .align_y = IG_CENTER,
            .gap = ig_rem(0.25f), .w = ig_pct(100.0f),
        });
        ig_builder_push(ctx, trow);
        ig_node_t bh_d = ig_build_button(ctx, &(const ig_btn_t){
            .label = "-", .a11y_label = "Decrease hour", .variant = IG_BTN_SURFACE,
            .on_click = w4_dp_hr_dec, .ud = rt,
        });
        (void)bh_d;
        rt->hour_txt = ig_build_text(ctx, "09", &(const ig_text_t){
            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true, .non_selectable = true,
        });
        ig_node_t bh_i = ig_build_button(ctx, &(const ig_btn_t){
            .label = "+", .a11y_label = "Increase hour", .variant = IG_BTN_SURFACE,
            .on_click = w4_dp_hr_inc, .ud = rt,
        });
        (void)bh_i;
        ig_build_text(ctx, ":", &(const ig_text_t){
            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .non_selectable = true,
        });
        ig_node_t bm_d = ig_build_button(ctx, &(const ig_btn_t){
            .label = "-", .a11y_label = "Decrease minute", .variant = IG_BTN_SURFACE,
            .on_click = w4_dp_min_dec, .ud = rt,
        });
        (void)bm_d;
        rt->min_txt = ig_build_text(ctx, "00", &(const ig_text_t){
            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true, .non_selectable = true,
        });
        ig_node_t bm_i = ig_build_button(ctx, &(const ig_btn_t){
            .label = "+", .a11y_label = "Increase minute", .variant = IG_BTN_SURFACE,
            .on_click = w4_dp_min_inc, .ud = rt,
        });
        (void)bm_i;
        ig_builder_pop(ctx);
    }

    /* Footer row with Today shortcut */
    ig_node_t ftr = ig_build_row(ctx, &(const ig_row_t){
        .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .w = ig_pct(100.0f),
    });
    ig_builder_push(ctx, ftr);
    ig_build_button(ctx, &(const ig_btn_t){
        .label = "Today", .a11y_label = "Jump to today", .variant = IG_BTN_TINTED,
        .on_click = w4_dp_today_click, .ud = rt,
    });
    ig_builder_pop(ctx);

    ig_builder_pop(ctx);

    rt->outside_lid = ig_node_on(ctx, wroot, IG_EV_POINTER_DOWN, true, w4_dp_outside_down, rt);
    rt->key_cap_lid = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN,     true, w4_dp_key_cap,      rt);
    ig_node_on(ctx, trig, IG_EV_CLICK,    false, w4_dp_trig_click, rt);
    ig_node_on(ctx, trig, IG_EV_KEY_DOWN, false, w4_dp_key,        rt);
    ig_on_cleanup(ctx, w4_dp_cleanup, rt);
    ig_effect_create(ctx, w4_dp_sync, rt);

    ctx->build_last = trig;
    return trig;
}
