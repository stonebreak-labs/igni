#ifndef OGRE_SWAMPBOX_DRAWERS_H
#define OGRE_SWAMPBOX_DRAWERS_H

#include "swampbox_client.h"
#include "swampbox_menus.h"
#include <igni/short.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

typedef struct { sb_client_t *c; int val; } sb_idx_ud_t;

static const char *const k_sb_eq_labels[SB_EQ_BANDS] = { "32", "64", "125", "250", "500", "1k", "2k", "4k", "8k", "16k" };
static const char *const k_sb_preset_labels[SB_EQ_PRESETS] = { "Flat", "Bass", "Treble", "Vocal", "Loudness" };
static const char *const k_sb_sleep_labels[SB_SLEEP_OPTS] = { "Off", "15m", "30m", "45m", "60m", "End of track" };
static const int k_sb_sleep_vals[SB_SLEEP_OPTS] = { 0, 15, 30, 45, 60, -1 };

/* ==================== Custom Hardware Output Vector Icons ==================== */

static void sb_vec_headset(ig_path_t *f, ig_path_t *s, float *sw, ig_rgba_t fg, void *ud) {
    (void)f; (void)fg; (void)ud; *sw = 1.8f;
    ig_path_arc(s, 12.0f, 12.5f, 7.2f, 3.14159f, 6.28318f, true);
    ig_path_rounded_rect(s, 3.5f, 12.5f, 3.4f, 6.2f, 1.4f);
    ig_path_rounded_rect(s, 17.1f, 12.5f, 3.4f, 6.2f, 1.4f);
}
static void sb_vec_bluetooth(ig_path_t *f, ig_path_t *s, float *sw, ig_rgba_t fg, void *ud) {
    (void)f; (void)fg; (void)ud; *sw = 1.8f;
    ig_path_move_to(s, 7.0f, 7.5f); ig_path_line_to(s, 16.5f, 16.0f); ig_path_line_to(s, 12.0f, 20.0f);
    ig_path_line_to(s, 12.0f, 4.0f); ig_path_line_to(s, 16.5f, 8.0f); ig_path_line_to(s, 7.0f, 16.5f);
}
static void sb_vec_hdmi(ig_path_t *f, ig_path_t *s, float *sw, ig_rgba_t fg, void *ud) {
    (void)f; (void)fg; (void)ud; *sw = 1.8f;
    ig_path_rounded_rect(s, 3.5f, 5.0f, 17.0f, 11.5f, 1.6f);
    ig_path_move_to(s, 8.5f, 19.5f); ig_path_line_to(s, 15.5f, 19.5f);
    ig_path_move_to(s, 12.0f, 16.5f); ig_path_line_to(s, 12.0f, 19.5f);
}
static void sb_vec_speaker(ig_path_t *f, ig_path_t *s, float *sw, ig_rgba_t fg, void *ud) {
    (void)fg; (void)ud; *sw = 1.8f;
    ig_path_rounded_rect(s, 5.5f, 3.5f, 13.0f, 17.0f, 2.0f);
    ig_path_circle(f, 12.0f, 8.0f, 1.4f);
    ig_path_circle(s, 12.0f, 14.5f, 3.2f);
}

/* ==================== Interactive Catmull-Rom 10-Band EQ Curve ==================== */

static float sb_eq_catmull(float p0, float p1, float p2, float p3, float t) {
    float t2 = t * t, t3 = t2 * t;
    return 0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                   (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
}

static void sb_eq_paint(ig_ctx_t *ctx, ig_painter_t *p, ig_rect_t r, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    if (!ctx || !p || !c || r.w < 20.0f || r.h < 20.0f) return;
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    ig_rgba_t acc = ig_get(ctx, c->sig_accent);
    if (!c->eq_enabled) acc = tok->fg_tertiary;

    float pad_x = 12.0f, pad_y = 10.0f;
    float gw = r.w - pad_x * 2.0f, gh = r.h - pad_y * 2.0f;
    float mid_y = pad_y + gh * 0.5f;

    /* Horizontal dB gridlines (+12, +6, 0, -6, -12) */
    ig_rgba_t grid_c = tok->border_subtle;
    grid_c.a *= 0.65f;
    for (int g = -2; g <= 2; g++) {
        float gy = mid_y - ((float)g * 0.25f) * gh;
        if (g == 0) {
            ig_rgba_t zc = tok->fg_tertiary; zc.a = 0.45f;
            ig_paint_line_dashed(p, (ig_vec2_t){ pad_x, gy }, (ig_vec2_t){ r.w - pad_x, gy }, 1.0f, zc, 4.0f, 3.0f, 0.0f);
        } else {
            ig_paint_line(p, (ig_vec2_t){ pad_x, gy }, (ig_vec2_t){ r.w - pad_x, gy }, 1.0f, grid_c);
        }
    }

    /* Compute 10 band control points */
    ig_vec2_t ctrl[SB_EQ_BANDS];
    for (int i = 0; i < SB_EQ_BANDS; i++) {
        float fx = (float)i / (float)(SB_EQ_BANDS - 1);
        float db = (float)c->eq_bands[i] + (float)c->eq_preamp * 0.25f;
        if (db < -12.0f) db = -12.0f; else if (db > 12.0f) db = 12.0f;
        ctrl[i].x = pad_x + fx * gw;
        ctrl[i].y = mid_y - (db / 12.0f) * (gh * 0.46f);
    }

    /* Sample smooth Catmull-Rom curve (55 points) */
    enum { SB_CURVE_SUB = 6, SB_CURVE_PTS = (SB_EQ_BANDS - 1) * SB_CURVE_SUB + 1 };
    ig_vec2_t pts[SB_CURVE_PTS];
    ig_vec2_t poly[SB_CURVE_PTS + 2];
    int n = 0;
    for (int i = 0; i < SB_EQ_BANDS - 1; i++) {
        int i0 = i > 0 ? i - 1 : 0;
        int i3 = (i + 2 < SB_EQ_BANDS) ? i + 2 : SB_EQ_BANDS - 1;
        for (int s = 0; s < SB_CURVE_SUB; s++) {
            float t = (float)s / (float)SB_CURVE_SUB;
            float cx = ctrl[i].x + (ctrl[i + 1].x - ctrl[i].x) * t;
            float cy = sb_eq_catmull(ctrl[i0].y, ctrl[i].y, ctrl[i + 1].y, ctrl[i3].y, t);
            if (cy < pad_y + 2.0f) cy = pad_y + 2.0f;
            if (cy > r.h - pad_y - 2.0f) cy = r.h - pad_y - 2.0f;
            pts[n] = (ig_vec2_t){ cx, cy };
            poly[n] = pts[n];
            n++;
        }
    }
    pts[n] = ctrl[SB_EQ_BANDS - 1];
    poly[n] = pts[n];
    n++;

    /* Translucent fill between spline and 0 dB center line */
    poly[n]     = (ig_vec2_t){ ctrl[SB_EQ_BANDS - 1].x, mid_y };
    poly[n + 1] = (ig_vec2_t){ ctrl[0].x, mid_y };
    ig_rgba_t fill_c = acc; fill_c.a = c->eq_enabled ? 0.19f : 0.08f;
    ig_paint_polygon(p, poly, (uint32_t)(n + 2), fill_c, 0.0f, (ig_rgba_t){ 0, 0, 0, 0 });

    /* Glow underlay + crisp 4x MSAA primary spline stroke */
    if (c->eq_enabled) {
        ig_rgba_t glow = acc; glow.a = 0.28f;
        ig_paint_polyline(p, pts, (uint32_t)n, 5.0f, glow, false);
    }
    ig_paint_polyline(p, pts, (uint32_t)n, 2.0f, acc, false);

    /* Register base pointer cursor + per-band NS-resize hit circles with live dB tooltips */
    ig_paint_hit_rect(p, 1u, (ig_rect_t){ 0.0f, 0.0f, r.w, r.h }, IG_CURSOR_POINTER, NULL);

    /* Band control nodes (with hover/drag guide & active halo) */
    ig_rgba_t ring = tok->surface_base;
    for (int i = 0; i < SB_EQ_BANDS; i++) {
        bool hot = (i == c->eq_hover_band);
        if (hot) {
            ig_rgba_t guide = acc; guide.a = 0.25f;
            ig_paint_line_dashed(p, (ig_vec2_t){ ctrl[i].x, pad_y }, (ig_vec2_t){ ctrl[i].x, r.h - pad_y }, 1.0f, guide, 3.0f, 3.0f, 0.0f);
            ig_rgba_t hhalo = acc; hhalo.a = 0.38f;
            ig_paint_circle(p, ctrl[i].x, ctrl[i].y, 7.5f, hhalo, 0.0f, hhalo);
        } else if (c->eq_enabled && c->eq_bands[i] != 0) {
            ig_rgba_t halo = acc; halo.a = 0.26f;
            ig_paint_circle(p, ctrl[i].x, ctrl[i].y, 5.5f, halo, 0.0f, halo);
        }
        ig_paint_circle(p, ctrl[i].x, ctrl[i].y, hot ? 4.0f : 3.0f, acc, 1.25f, ring);
        char btip[48];
        snprintf(btip, sizeof(btip), "%s Hz: %+d dB (drag)", k_sb_eq_labels[i], c->eq_bands[i]);
        ig_paint_hit_circle(p, (uint64_t)(10 + i), ctrl[i].x, ctrl[i].y, 12.0f, IG_CURSOR_NS_RESIZE, btip);
    }
}

static void sb_eq_canvas_ptr(ig_ev_t *ev, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    if (!c || !ev || !ev->ctx) return;
    if (ev->type == IG_EV_POINTER_LEAVE) {
        c->eq_drag = false;
        if (c->eq_hover_band != -1) {
            c->eq_hover_band = -1;
            ig_set(ev->ctx, c->sig_eq_ver, ig_get(ev->ctx, c->sig_eq_ver) + 1);
        }
        return;
    }
    ig_rect_t r = ig_node_rect(ev->ctx, ev->target);
    if (r.w < 24.0f || r.h < 24.0f) return;
    float pad_x = 12.0f, pad_y = 10.0f;
    float nx = (ev->local_x - pad_x) / (r.w - pad_x * 2.0f);
    float ny = (ev->local_y - pad_y) / (r.h - pad_y * 2.0f);
    if (nx < 0.0f) nx = 0.0f; else if (nx > 1.0f) nx = 1.0f;
    if (ny < 0.0f) ny = 0.0f; else if (ny > 1.0f) ny = 1.0f;
    int band = (int)lroundf(nx * (float)(SB_EQ_BANDS - 1));
    bool down = (ev->type == IG_EV_POINTER_DOWN && ev->button == IG_MOUSE_LEFT);
    bool up   = (ev->type == IG_EV_POINTER_UP && ev->button == IG_MOUSE_LEFT);
    if (down) c->eq_drag = true;
    bool drag = (ev->type == IG_EV_POINTER_MOVE && c->eq_drag);
    if (up) c->eq_drag = false;
    if (ev->type == IG_EV_POINTER_MOVE && !drag) {
        if (c->eq_hover_band != band) {
            c->eq_hover_band = band;
            ig_set(ev->ctx, c->sig_eq_ver, ig_get(ev->ctx, c->sig_eq_ver) + 1);
        }
        return;
    }
    if (!down && !drag && !up) return;
    c->eq_hover_band = band;
    int db = (int)lroundf((0.5f - ny) * 26.0f);
    sb_client_eq_set_band(c, band, db, up || down);
    ev->stop_propagation = true;
}

/* ==================== Drawer Callbacks ==================== */

static void sb_dr_eq_toggle_cb(ig_ctx_t *ctx, bool checked, void *ud) { (void)ctx; sb_client_t *c = (sb_client_t *)ud; if (c && c->eq_enabled != checked) sb_client_eq_toggle(c); }
static void sb_dr_eq_reset_cb(ig_ev_t *ev, void *ud)  { (void)ev; sb_client_eq_reset((sb_client_t *)ud); }
static void sb_dr_eq_preset_cb(ig_ev_t *ev, void *ud) { (void)ev; sb_idx_ud_t *x = (sb_idx_ud_t *)ud; if (x && x->c) sb_client_eq_preset(x->c, x->val); }
static void sb_dr_eq_loud_cb(ig_ev_t *ev, void *ud)   { (void)ev; sb_client_eq_toggle_loudness((sb_client_t *)ud); }
static void sb_dr_band_in(ig_ctx_t *x, float v, void *u)   { (void)x; sb_idx_ud_t *b = (sb_idx_ud_t *)u; if (b && b->c) sb_client_eq_set_band(b->c, b->val, (int)lroundf(v), false); }
static void sb_dr_band_cm(ig_ctx_t *x, float v, void *u)   { (void)x; sb_idx_ud_t *b = (sb_idx_ud_t *)u; if (b && b->c) sb_client_eq_set_band(b->c, b->val, (int)lroundf(v), true); }
static void sb_dr_preamp_in(ig_ctx_t *x, float v, void *u) { (void)x; sb_client_eq_set_preamp((sb_client_t *)u, (int)lroundf(v), false); }
static void sb_dr_preamp_cm(ig_ctx_t *x, float v, void *u) { (void)x; sb_client_eq_set_preamp((sb_client_t *)u, (int)lroundf(v), true); }
static void sb_dr_sleep_cb(ig_ev_t *ev, void *ud)     { (void)ev; sb_idx_ud_t *x = (sb_idx_ud_t *)ud; if (x && x->c) sb_client_sleep_set(x->c, x->val); }
static void sb_dr_sleep_add5(ig_ev_t *ev, void *ud)   { (void)ev; sb_client_sleep_add5((sb_client_t *)ud); }
static void sb_dr_sleep_off(ig_ev_t *ev, void *ud)    { (void)ev; sb_client_sleep_set((sb_client_t *)ud, 0); }
static void sb_dr_sink_cb(ig_ev_t *ev, void *ud)      { (void)ev; sb_idx_ud_t *x = (sb_idx_ud_t *)ud; if (x && x->c) sb_client_select_sink(x->c, x->val); }
static void sb_dr_sink_ref_cb(ig_ev_t *ev, void *ud)  { (void)ev; sb_client_refresh_sinks((sb_client_t *)ud); }
static void sb_dr_q_jump_cb(ig_ev_t *ev, void *ud) {
    (void)ev; sb_idx_ud_t *x = (sb_idx_ud_t *)ud;
    if (x && x->c && x->val >= 0 && x->val < SB_UPNEXT_MAX && x->c->upnext_qidx[x->val] >= 0) sb_client_jump_queue(x->c, x->c->upnext_qidx[x->val]);
}
static void sb_dr_q_up_cb(ig_ev_t *ev, void *ud) {
    (void)ev;
    sb_idx_ud_t *x = (sb_idx_ud_t *)ud;
    if (x && x->c && x->val > 0 && x->val < SB_UPNEXT_MAX && x->c->upnext_qidx[x->val] > 0)
        sb_client_move_queue(x->c, x->c->upnext_qidx[x->val], x->c->upnext_qidx[x->val] - 1);
}
static void sb_dr_q_rem_cb(ig_ev_t *ev, void *ud) {
    (void)ev;
    sb_idx_ud_t *x = (sb_idx_ud_t *)ud;
    if (x && x->c && x->val >= 0 && x->val < SB_UPNEXT_MAX && x->c->upnext_qidx[x->val] >= 0) sb_client_remove_queue(x->c, x->c->upnext_qidx[x->val]);
}
static void sb_dr_q_rad_cb(ig_ev_t *ev, void *ud) {
    (void)ev;
    sb_idx_ud_t *x = (sb_idx_ud_t *)ud;
    if (!x || !x->c || x->val < 0 || x->val >= SB_UPNEXT_MAX) return;
    int qi = x->c->upnext_qidx[x->val];
    if (qi >= 0 && qi < x->c->queue_count && x->c->queue[qi].video_id[0])
        sb_client_radio_video(x->c, x->c->queue[qi].video_id, x->c->queue[qi].title);
}
static void sb_dr_q_pin_cb(ig_ev_t *ev, void *ud) {
    (void)ev;
    sb_idx_ud_t *x = (sb_idx_ud_t *)ud;
    if (!x || !x->c || x->val < 0 || x->val >= SB_UPNEXT_MAX) return;
    int qi = x->c->upnext_qidx[x->val];
    if (qi < 0 || qi >= x->c->queue_count || !x->c->queue[qi].video_id[0]) return;
    const sb_queue_item_t *it = &x->c->queue[qi];
    if (sb_client_is_track_pinned(x->c, it->video_id)) sb_client_unpin_track(x->c, it->video_id, it->title);
    else sb_client_pin_track(x->c, it->video_id, it->title);
}

typedef struct { sb_client_t *c; double sec; } sb_seek_ud_t;
static void sb_dr_lyric_seek_cb(ig_ev_t *ev, void *ud) { (void)ev; sb_seek_ud_t *s = (sb_seek_ud_t *)ud; if (s && s->c) sb_client_seek_abs(s->c, s->sec); }
static void sb_dr_lyric_ref_cb(ig_ev_t *ev, void *ud)  { (void)ev; sb_client_t *c = (sb_client_t *)ud; if (c && c->ctx && c->res_lyrics) ig_resource_refetch(c->ctx, c->res_lyrics); }

/* ==================== 1. Studio 10-Band Equalizer Drawer ==================== */

static void sb_mount_drawer_eq(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        COL(.w = pct(100.0f), .gap = rem(0.5f)) {
            ROW(.w = pct(100.0f), .gap = rem(0.5f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER) {
                BOX(.w = grow(1.0f)) {
                    TOGGLE(.label = "Equalizer", .checked = c->sig_eq_enabled.sig, .on_change = sb_dr_eq_toggle_cb, .ud = c);
                }
                BOX(.no_shrink = true) {
                    BUTTON("Reset", .size_rem = 1.65f, .variant = IG_BTN_GHOST, .on_click = sb_dr_eq_reset_cb, .ud = c);
                }
            }
            CANVAS_2D(.w = pct(100.0f), .h = rem(4.5f), .radius_rem = 0.5f,
                      .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                      .watch_sig = c->sig_eq_ver.sig, .on_paint = sb_eq_paint,
                      .on_pointer = sb_eq_canvas_ptr, .a11y_label = "Equalizer curve", .ud = c);
            ROW(.w = pct(100.0f), .wrap = true, .gap = rem(0.28f)) {
                for (int i = 0; i < SB_EQ_PRESETS; i++) {
                    sb_idx_ud_t *pu = (sb_idx_ud_t *)ig_scope_alloc(ctx, sizeof(*pu));
                    pu->c = c; pu->val = i;
                    BUTTON(k_sb_preset_labels[i], .size_rem = 1.72f, .variant = IG_BTN_OUTLINE,
                           .active_sig = c->sig_eq_preset_on[i].sig, .on_click = sb_dr_eq_preset_cb, .ud = pu);
                }
            }
            ROW(.w = pct(100.0f), .gap = rem(0.08f), .align_y = IG_CENTER) {
                for (int i = 0; i < SB_EQ_BANDS; i++) {
                    sb_idx_ud_t *bu = (sb_idx_ud_t *)ig_scope_alloc(ctx, sizeof(*bu));
                    bu->c = c; bu->val = i;
                    COL(.w = grow(1.0f), .align_x = IG_CENTER, .gap = rem(0.14f)) {
                        TEXT_BIND(c->sig_eq_band_str[i].sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .tabular_nums = true, .overflow = IG_TEXT_ELLIPSIS);
                        SLIDER_V(.value = c->sig_eq_band[i].sig, .min_val = -12.0f, .max_val = 12.0f, .step = 1.0f,
                                 .h = rem(4.2f), .variant = IG_SLIDER_SLIM, .a11y_label = k_sb_eq_labels[i],
                                 .on_input = sb_dr_band_in, .on_commit = sb_dr_band_cm, .ud = bu);
                        TEXT(k_sb_eq_labels[i], .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .overflow = IG_TEXT_ELLIPSIS);
                    }
                }
            }
            ROW(.w = pct(100.0f), .gap = rem(0.45f), .align_y = IG_CENTER) {
                TEXT_BIND(c->sig_eq_preamp_str.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .tabular_nums = true, .overflow = IG_TEXT_ELLIPSIS);
                SLIDER(.value = c->sig_eq_preamp.sig, .min_val = -12.0f, .max_val = 12.0f, .step = 1.0f, .w = grow(1.0f),
                       .variant = IG_SLIDER_SLIM, .a11y_label = "EQ preamp", .on_input = sb_dr_preamp_in, .on_commit = sb_dr_preamp_cm, .ud = c);
                BUTTON("Loudness", .size_rem = 1.72f, .variant = IG_BTN_OUTLINE,
                       .active_sig = c->sig_eq_loudness.sig, .on_click = sb_dr_eq_loud_cb, .ud = c);
            }
        }
    }
}

/* ==================== 2. Circular Countdown Sleep Timer Drawer ==================== */

static void sb_mount_sleep_add5_btn(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) { BUTTON("+5m", .size_rem = 1.65f, .variant = IG_BTN_TINTED, .tone = IG_TONE_ACCENT, .on_click = sb_dr_sleep_add5, .ud = c); }
}
static void sb_mount_sleep_cancel_btn(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) { BUTTON("Cancel", .size_rem = 1.65f, .variant = IG_BTN_GHOST, .tone = IG_TONE_DANGER, .on_click = sb_dr_sleep_off, .ud = c); }
}

static void sb_mount_drawer_sleep(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        COL(.w = pct(100.0f), .gap = rem(0.55f)) {
            BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .pad = pad_xy_rem(0.6f, 0.5f), .gap = rem(0.75f),
                .align_y = IG_CENTER, .radius_rem = 0.55f, .bg_tok = IG_TOK_SURFACE_BASE,
                .border_w = 1.0f, .border_tok = IG_TOK_BORDER_SUBTLE) {
                BOX(.w = rem(3.25f), .h = rem(3.25f), .align_x = IG_CENTER, .align_y = IG_CENTER, .no_shrink = true) {
                    PROGRESS_RING(.value = c->sig_sleep_ratio.sig, .size_rem = 3.25f, .stroke_px = 3.0f, .tone = IG_TONE_ACCENT);
                    BOX(.pos = IG_POS_ABSOLUTE, .inset = { .top = px(0), .right = px(0), .bottom = px(0), .left = px(0) },
                        .align_x = IG_CENTER, .align_y = IG_CENTER, .pointer_events = IG_PE_NONE) {
                        ICON(IG_ICON_MOON, .size_rem = 1.05f, .fg_tok = IG_TOK_ACCENT_FG);
                    }
                }
                COL(.w = grow(1.0f), .gap = rem(0.14f)) {
                    TEXT_BIND(c->sig_sleep_big.sig, .role = IG_TYPE_H3, .weight = IG_WEIGHT_BOLD, .tabular_nums = true, .overflow = IG_TEXT_ELLIPSIS);
                    TEXT_BIND(c->sig_sleep_sub.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                }
                COL(.gap = rem(0.25f), .align_x = IG_END) {
                    IG_SHOW(c->sig_sleep_can_add5.sig, sb_mount_sleep_add5_btn, NULL, c);
                    IG_SHOW(c->sig_sleep_active.sig,   sb_mount_sleep_cancel_btn, NULL, c);
                }
            }
            ROW(.w = pct(100.0f), .wrap = true, .gap = rem(0.32f)) {
                for (int i = 0; i < SB_SLEEP_OPTS; i++) {
                    sb_idx_ud_t *su = (sb_idx_ud_t *)ig_scope_alloc(ctx, sizeof(*su));
                    su->c = c; su->val = k_sb_sleep_vals[i];
                    BUTTON(k_sb_sleep_labels[i], .size_rem = 1.75f, .variant = IG_BTN_OUTLINE,
                           .active_sig = c->sig_sleep_opt_on[i].sig, .on_click = sb_dr_sleep_cb, .ud = su);
                }
            }
        }
    }
}

/* ==================== 3. Async PipeWire Audio Output Drawer (ig_resource_t) ==================== */

static void sb_mount_sinks_ready(ig_ctx_t *ctx, void *data, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    const sb_sink_list_t *list = (const sb_sink_list_t *)data;
    if (!c || !list) return;
    VIEW(ctx) {
        COL(.w = pct(100.0f), .gap = rem(0.32f)) {
            for (int i = 0; i < list->count && i < SB_MAX_SINKS; i++) {
                const sb_sink_t *sk = &list->items[i];
                sb_idx_ud_t *ku = (sb_idx_ud_t *)ig_scope_alloc(ctx, sizeof(*ku));
                ku->c = c; ku->val = i;
                ig_vec_paint_fn vfn = (sk->kind == SB_SINK_BLUETOOTH) ? sb_vec_bluetooth
                                    : (sk->kind == SB_SINK_HDMI ? sb_vec_hdmi
                                    : (sk->kind == SB_SINK_HEADSET ? sb_vec_headset : sb_vec_speaker));
                BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .pad = pad_xy_rem(0.55f, 0.44f), .gap = rem(0.55f),
                    .align_y = IG_CENTER, .radius_rem = 0.55f,
                    .bg_tok = sk->chosen ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE,
                    .hover_bg_tok = IG_TOK_SURFACE_HOVER,
                    .inner_rim = sk->chosen ? 0.14f : 0.0f,
                    .elev = sk->chosen ? IG_ELEV_1 : IG_ELEV_0,
                    .interactive = true, .role = IG_A11Y_ROLE_BUTTON, .cursor = IG_CURSOR_POINTER,
                    .a11y_label = sk->label, .on_click = sb_dr_sink_cb, .ud = ku) {
                    ICON_BUTTON(.on_paint_vec = vfn, .variant = sk->chosen ? IG_BTN_TINTED : IG_BTN_GHOST,
                                .tone = sk->chosen ? IG_TONE_ACCENT : IG_TONE_DEFAULT, .shape = IG_BTN_CIRCLE,
                                .size_rem = 1.9f, .icon_rem = 0.95f, .a11y_label = sk->sublabel);
                    COL(.w = grow(1.0f), .gap = rem(0.06f), .pointer_events = IG_PE_NONE) {
                        TEXT(sk->label, .role = IG_TYPE_SMALL, .weight = IG_WEIGHT_SEMIBOLD, .overflow = IG_TEXT_ELLIPSIS);
                        TEXT(sk->sublabel, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .overflow = IG_TEXT_ELLIPSIS);
                    }
                    if (sk->chosen) BADGE("ACTIVE", .tone = IG_TONE_ACCENT);
                }
            }
        }
    }
}

static void sb_mount_sinks_loading(ig_ctx_t *ctx, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    ig_sig_t lsig = c && c->res_sinks ? ig_resource_loading_sig(c->res_sinks) : IG_SIG_NULL;
    VIEW(ctx) {
        COL(.w = pct(100.0f), .gap = rem(0.35f)) {
            for (int i = 0; i < 3; i++) {
                BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .pad = pad_xy_rem(0.55f, 0.44f), .gap = rem(0.55f),
                    .align_y = IG_CENTER, .radius_rem = 0.55f, .bg_tok = IG_TOK_SURFACE_BASE) {
                    SKELETON(.kind = IG_SKELETON_CIRCLE, .w = rem(1.9f), .h = rem(1.9f), .active_sig = lsig, .decorative = true);
                    COL(.w = grow(1.0f), .gap = rem(0.22f)) {
                        SKELETON(.kind = IG_SKELETON_RECT, .w = pct(i == 1 ? 65.0f : 80.0f), .h = rem(0.75f), .radius_rem = 0.25f, .active_sig = lsig, .decorative = true);
                        SKELETON(.kind = IG_SKELETON_RECT, .w = pct(48.0f), .h = rem(0.6f), .radius_rem = 0.25f, .active_sig = lsig, .decorative = true);
                    }
                }
            }
        }
    }
}

static void sb_mount_drawer_output(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    ig_sig_t lsig = c && c->res_sinks ? ig_resource_loading_sig(c->res_sinks) : IG_SIG_NULL;
    MOUNT(ctx, parent) {
        COL(.w = pct(100.0f), .gap = rem(0.42f)) {
            ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER) {
                ROW(.gap = rem(0.45f), .align_y = IG_CENTER) {
                    TEXT("Audio Output", .role = IG_TYPE_BODY, .weight = IG_WEIGHT_SEMIBOLD);
                    BADGE("", .label_sig = c->sig_sink_count_str.sig, .tone = IG_TONE_MUTED);
                    BOX(.visible_sig = lsig) {
                        SPINNER(.size_rem = 0.8f, .stroke_px = 1.6f, .active_sig = lsig, .a11y_label = "Scanning outputs");
                    }
                }
                ICON_BUTTON(.icon = IG_ICON_REPEAT, .variant = IG_BTN_GHOST, .shape = IG_BTN_CIRCLE,
                            .size_rem = 1.7f, .icon_rem = 0.82f, .a11y_label = "Refresh outputs",
                            .on_click = sb_dr_sink_ref_cb, .ud = c);
            }
            RESOURCE_VIEW(.resource = c->res_sinks, .mount_ready = sb_mount_sinks_ready,
                          .mount_loading = sb_mount_sinks_loading,
                          .empty_title = "No PipeWire outputs", .empty_desc = "Connect an audio device and click refresh.",
                          .error_title = "PipeWire scan failed", .skeleton_lines = 3u,
                          .empty_icon = IG_ICON_VOLUME, .transition = IG_TRANS_FADE_UP, .ud = c);
        }
    }
}

/* ==================== 4. Up Next Queue Drawer (Reorder + Load More) ==================== */

static void sb_dr_q_rclick(ig_ev_t *ev, void *ud) {
    sb_idx_ud_t *x = (sb_idx_ud_t *)ud;
    if (!ev || !ev->ctx || !x || !x->c || x->val < 0 || x->val >= SB_UPNEXT_MAX) return;
    int qi = x->c->upnext_qidx[x->val];
    if (qi < 0 || qi >= x->c->queue_count) return;
    ig_context_menu_t *menu = ig_win_menu(ev->ctx, x->c->win);
    if (!menu) return;
    sb_menu_q_ud_t *qu = (sb_menu_q_ud_t *)ig_scope_alloc(ev->ctx, sizeof(*qu));
    if (!qu) return;
    qu->c = x->c; qu->qidx = qi;
    ig_menu_item_t items[9];
    uint32_t n = sb_build_queue_menu_items(items, qu);
    ig_context_menu_open(menu, ev->x, ev->y, items, n);
    ev->stop_propagation = true;
}

static void sb_mount_no_upnext(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud; MOUNT(ctx, parent) { TEXT("No upcoming tracks in queue", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY); }
}

static void sb_mount_drawer_queue(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        COL(.w = pct(100.0f), .gap = rem(0.35f)) {
            ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER) {
                ROW(.gap = rem(0.4f), .align_y = IG_CENTER) {
                    TEXT("Up Next", .role = IG_TYPE_BODY, .weight = IG_WEIGHT_SEMIBOLD);
                    BADGE("", .label_sig = c->sig_queue_count_str.sig, .tone = IG_TONE_MUTED);
                }
                ROW(.gap = rem(0.22f), .align_y = IG_CENTER) {
                    ig_node_t rbtn = ICON_BUTTON(.icon = IG_ICON_RADIO, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                                                 .size_rem = 1.65f, .icon_rem = 0.82f, .a11y_label = "Start radio from current track",
                                                 .tooltip = "Start Radio (Shift+R)", .action = c->act_radio);
                    ig_node_set_user_id(ctx, rbtn, ig_hash_str("SbRadioBtn"));
                    BUTTON("Load more", .size_rem = 1.7f, .variant = IG_BTN_GHOST, .action = c->act_queue_more);
                }
            }
            for (int i = 0; i < SB_UPNEXT_MAX; i++) {
                sb_idx_ud_t *qu = (sb_idx_ud_t *)ig_scope_alloc(ctx, sizeof(*qu));
                qu->c = c; qu->val = i;
                BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .pad = pad_xy_rem(0.35f, 0.25f), .gap = rem(0.45f),
                    .align_y = IG_CENTER, .radius_rem = 0.45f, .visible_sig = c->sig_upnext_vis[i].sig,
                    .interactive = true, .role = IG_A11Y_ROLE_GROUP, .cursor = IG_CURSOR_POINTER,
                    .hover_bg_tok = IG_TOK_SURFACE_HOVER, .on_click = sb_dr_q_jump_cb,
                    .on_right_click = sb_dr_q_rclick, .ud = qu) {
                    BOX(.w = rem(1.9f), .h = rem(1.9f), .radius_rem = 0.35f, .bg_tok = IG_TOK_NONE, .border_w = 1.0f, .border_tok = IG_TOK_BORDER_SUBTLE, .pointer_events = IG_PE_NONE) {
                        IMAGE(0u, .image_sig = c->sig_upnext_img[i].sig, .w = rem(1.9f), .h = rem(1.9f), .radius_rem = 0.35f, .fit = IG_FIT_COVER, .decorative = true, .pointer_events = IG_PE_NONE);
                    }
                    BOX(.dir = IG_DIR_COL, .w = grow(1.0f), .gap = rem(0.06f), .pointer_events = IG_PE_NONE) {
                        TEXT_BIND(c->sig_upnext_title[i].sig, .role = IG_TYPE_SMALL, .weight = IG_WEIGHT_SEMIBOLD, .overflow = IG_TEXT_ELLIPSIS);
                        TEXT_BIND(c->sig_upnext_sub[i].sig,   .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .overflow = IG_TEXT_ELLIPSIS);
                    }
                    BOX(.dir = IG_DIR_ROW, .gap = rem(0.08f), .align_y = IG_CENTER, .show_on_parent_hover = true) {
                        ICON_BUTTON(.icon = IG_ICON_PIN, .icon_sig = c->sig_upnext_pin_icon[i].sig, .tone_sig = c->sig_upnext_pin_tone[i].sig,
                                    .active_sig = c->sig_upnext_pinned[i].sig, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.6f, .icon_rem = 0.78f,
                                    .a11y_label = "Pin track offline", .tooltip = "Save Offline", .stop_click_propagation = true, .on_click = sb_dr_q_pin_cb, .ud = qu);
                        ICON_BUTTON(.icon = IG_ICON_RADIO, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.6f, .icon_rem = 0.78f,
                                    .a11y_label = "Start radio from track", .tooltip = "Start Radio", .stop_click_propagation = true, .on_click = sb_dr_q_rad_cb, .ud = qu);
                        if (i > 0) {
                            ICON_BUTTON(.icon = IG_ICON_CHEVRON_UP, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.6f, .icon_rem = 0.78f,
                                        .a11y_label = "Move up in queue", .stop_click_propagation = true, .on_click = sb_dr_q_up_cb, .ud = qu);
                        }
                        ICON_BUTTON(.icon = IG_ICON_CLOSE, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.6f, .icon_rem = 0.78f,
                                    .a11y_label = "Remove from queue", .stop_click_propagation = true, .on_click = sb_dr_q_rem_cb, .ud = qu);
                    }
                }
            }
            IG_SHOW(c->sig_has_upnext.sig, NULL, sb_mount_no_upnext, c);
        }
    }
}

/* ==================== 5. Async Synced / Plain Lyrics View (Drawer & Studio) ==================== */

static void sb_mount_lyrics_content(ig_ctx_t *ctx, void *data, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    const sb_lyrics_data_t *ly = (const sb_lyrics_data_t *)data;
    if (!c || !ly) return;
    sb_client_refresh_lyric_colors(c);
    VIEW(ctx) {
        SCROLL(.w = pct(100.0f), .h = c->studio_open ? rem(23.0f) : rem(12.5f), .scroll_y = true) {
            COL(.w = pct(100.0f), .gap = rem(0.28f), .pad = pad_xy_rem(0.25f, 0.25f)) {
                if (ly->synced && ly->line_count > 0) {
                    for (int i = 0; i < ly->line_count && i < SB_MAX_LYRIC_LN; i++) {
                        sb_seek_ud_t *su = (sb_seek_ud_t *)ig_scope_alloc(ctx, sizeof(*su));
                        su->c = c; su->sec = ly->lines[i].time_sec;
                        BOX(.w = pct(100.0f), .pad = pad_xy_rem(0.55f, 0.34f), .radius_rem = 0.48f,
                            .bg_sig = c->sig_lyric_bg[i].sig, .hover_bg_tok = IG_TOK_SURFACE_HOVER,
                            .interactive = true, .role = IG_A11Y_ROLE_BUTTON, .cursor = IG_CURSOR_POINTER,
                            .a11y_label = ly->lines[i].text, .on_click = sb_dr_lyric_seek_cb, .ud = su) {
                            TEXT(ly->lines[i].text, .role = IG_TYPE_BODY, .weight = IG_WEIGHT_MEDIUM,
                                 .fg_sig = c->sig_lyric_fg[i].sig, .wrap = true);
                        }
                    }
                } else if (ly->plain[0]) {
                    TEXT(ly->plain, .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);
                }
                if (ly->source[0]) {
                    BOX(.pad = pad_xy_rem(0.0f, 0.35f)) {
                        TEXT(ly->source, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .overflow = IG_TEXT_ELLIPSIS);
                    }
                }
            }
        }
    }
}

static void sb_mount_lyrics_loading(ig_ctx_t *ctx, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    ig_sig_t lsig = c && c->res_lyrics ? ig_resource_loading_sig(c->res_lyrics) : IG_SIG_NULL;
    static const float k_w[6] = { 72.0f, 88.0f, 64.0f, 82.0f, 54.0f, 76.0f };
    VIEW(ctx) {
        COL(.w = pct(100.0f), .gap = rem(0.55f), .pad = pad_xy_rem(0.35f, 0.45f)) {
            for (int i = 0; i < 6; i++) {
                SKELETON(.kind = IG_SKELETON_RECT, .w = pct(k_w[i]), .h = rem(0.9f),
                         .radius_rem = 0.3f, .active_sig = lsig, .decorative = true);
            }
        }
    }
}

static void sb_mount_drawer_lyrics(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    ig_sig_t lsig = c && c->res_lyrics ? ig_resource_loading_sig(c->res_lyrics) : IG_SIG_NULL;
    MOUNT(ctx, parent) {
        COL(.w = pct(100.0f), .gap = rem(0.4f)) {
            ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER) {
                ROW(.gap = rem(0.42f), .align_y = IG_CENTER) {
                    TEXT("Lyrics", .role = IG_TYPE_BODY, .weight = IG_WEIGHT_SEMIBOLD);
                    BOX(.visible_sig = lsig) {
                        SPINNER(.size_rem = 0.8f, .stroke_px = 1.6f, .active_sig = lsig, .a11y_label = "Loading lyrics");
                    }
                }
                ICON_BUTTON(.icon = IG_ICON_REPEAT, .variant = IG_BTN_GHOST, .shape = IG_BTN_CIRCLE,
                            .size_rem = 1.7f, .icon_rem = 0.82f, .a11y_label = "Reload lyrics",
                            .on_click = sb_dr_lyric_ref_cb, .ud = c);
            }
            RESOURCE_VIEW(.resource = c->res_lyrics, .mount_ready = sb_mount_lyrics_content,
                          .mount_loading = sb_mount_lyrics_loading,
                          .empty_title = "No lyrics available", .empty_desc = "Instrumental or lyrics not found for this track.",
                          .error_title = "Could not load lyrics", .skeleton_lines = 4u,
                          .empty_icon = IG_ICON_LYRICS, .transition = IG_TRANS_FADE_UP, .ud = c);
        }
    }
}

static void sb_mount_drawer_host(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        BOX(.user_id = ig_hash_str("SbDrawerHost"), .dir = IG_DIR_COL, .w = pct(100.0f),
            .pad = pad_rem(0.68f), .radius_rem = 0.7f, .bg_tok = IG_TOK_SURFACE_ELEVATED,
            .inner_rim = 0.12f, .elev = IG_ELEV_1, .enter_trans = IG_TRANS_FADE_UP) {
            IG_SHOW(c->sig_dr_eq.sig,     sb_mount_drawer_eq,     NULL, c);
            IG_SHOW(c->sig_dr_sleep.sig,  sb_mount_drawer_sleep,  NULL, c);
            IG_SHOW(c->sig_dr_output.sig, sb_mount_drawer_output, NULL, c);
            IG_SHOW(c->sig_dr_queue.sig,  sb_mount_drawer_queue,  NULL, c);
            IG_SHOW(c->sig_dr_lyrics.sig, sb_mount_drawer_lyrics, NULL, c);
        }
    }
}

#endif /* OGRE_SWAMPBOX_DRAWERS_H */
