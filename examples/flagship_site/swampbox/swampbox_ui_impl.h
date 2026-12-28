#include "swampbox_ui.h"
#include "swampbox_drawers.h"
#include "swampbox_library.h"
#include "swampbox_menus.h"
#include "swampbox_viz_shader.h"

#include <igni/short.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    sb_client_t     *c;
    ig_win_t         win;
    sb_ui_cb_t       cb;
    sb_ui_hover_cb_t hover_cb;
    void            *cb_ud;
    ig_node_t        amb_cv, viz_cv, cover_box, spin_disc;
    ig_sig_i32_t     stage_or_cmp;
    ig_sig_f32_t     cover_scale;
    float            spin_rad;
    ig_palette_t    *palette;
    ig_hints_t      *hints;
    int32_t          palette_queue_ver;
    int32_t          palette_offline_ver;
    int32_t          palette_req_seq;
} sb_ui_ctx_t;

typedef struct { sb_client_t *c; int slot; } sb_disc_ud_t;

/* ==================== Custom 24x24 Vector Icons (Pin #29 Filled Active Silhouettes!) ==================== */

static void sb_vec_wave(ig_path_t *f, ig_path_t *s, float *sw, ig_rgba_t fg, void *ud) {
    (void)f; (void)fg; (void)ud; *sw = 1.85f;
    ig_path_move_to(s, 4.0f, 12.0f); ig_path_line_to(s, 7.5f, 12.0f); ig_path_line_to(s, 7.5f, 6.0f);
    ig_path_line_to(s, 12.0f, 6.0f); ig_path_line_to(s, 12.0f, 18.0f); ig_path_line_to(s, 16.5f, 18.0f);
    ig_path_line_to(s, 16.5f, 12.0f); ig_path_line_to(s, 20.0f, 12.0f);
}
static void sb_vec_disc(ig_path_t *f, ig_path_t *s, float *sw, ig_rgba_t fg, void *ud) {
    (void)fg; (void)ud; *sw = 1.85f;
    ig_path_circle(s, 12.0f, 12.0f, 7.5f); ig_path_circle(f, 12.0f, 12.0f, 2.4f);
}

static void sb_pulse_cover(ig_ctx_t *ctx, sb_ui_ctx_t *u) {
    if (!ctx || !u || ig_node_is_null(u->cover_box) || ig_theme_reduced_motion(ctx)) return;
    ig_set(ctx, u->cover_scale, 0.94f);
    ig_spring_cfg_t sp = ig_spring_snappy();
    ig_spring_node(ctx, u->cover_box, IG_ANIM_PROP_SX, 1.0f, sp);
    ig_spring_node(ctx, u->cover_box, IG_ANIM_PROP_SY, 1.0f, sp);
}

/* ==================== Event Callbacks ==================== */

static void sb_on_pill_click(ig_ev_t *ev, void *ud)  { (void)ev; sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud; if (u && u->cb) u->cb(u->cb_ud); }
static void sb_on_pill_rclick(ig_ev_t *ev, void *ud) { (void)ev; sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud; if (u && u->c) sb_client_transport(u->c, "next"); }
static void sb_on_pill_down(ig_ev_t *ev, void *ud)   { sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud; if (u && u->c && ev && ev->button == IG_MOUSE_MIDDLE) { sb_client_toggle_play(u->c); ev->stop_propagation = true; } }
static void sb_on_bar_enter(ig_ev_t *ev, void *ud)   { (void)ev; sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud; if (u && u->hover_cb) u->hover_cb(true, u->cb_ud); }
static void sb_on_bar_leave(ig_ev_t *ev, void *ud)   { (void)ev; sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud; if (u && u->hover_cb) u->hover_cb(false, u->cb_ud); }
static void sb_on_bar_step(ig_ctx_t *ctx, int32_t step, uint32_t mods, void *ud) {
    (void)ctx; sb_client_t *c = (sb_client_t *)ud; if (!c || !step) return;
    if ((mods & IG_MOD_SHIFT) != 0u) sb_client_seek_delta(c, (double)step * 10.0); else sb_client_step_volume(c, step * 5);
}

#define SB_EV_CB(fn, call) static void fn(ig_ev_t *e, void *u) { (void)e; call; }
SB_EV_CB(sb_on_prev,    sb_client_transport((sb_client_t *)u, "previous"))
SB_EV_CB(sb_on_next,    sb_client_transport((sb_client_t *)u, "next"))
SB_EV_CB(sb_on_play,    sb_client_toggle_play((sb_client_t *)u))
SB_EV_CB(sb_on_vizm,    sb_client_cycle_viz_mode((sb_client_t *)u, true))
SB_EV_CB(sb_on_vizst,   sb_client_cycle_viz_mode((sb_client_t *)u, false))
SB_EV_CB(sb_on_style,   sb_client_cycle_showcase((sb_client_t *)u))
SB_EV_CB(sb_on_cmp,     sb_client_toggle_compact((sb_client_t *)u))
SB_EV_CB(sb_on_dr_eq,   sb_client_toggle_drawer((sb_client_t *)u, SB_DRAWER_EQ))
SB_EV_CB(sb_on_dr_slp,  sb_client_toggle_drawer((sb_client_t *)u, SB_DRAWER_SLEEP))
SB_EV_CB(sb_on_dr_out,  sb_client_toggle_drawer((sb_client_t *)u, SB_DRAWER_OUTPUT))
SB_EV_CB(sb_on_dr_q,    sb_client_toggle_drawer((sb_client_t *)u, SB_DRAWER_QUEUE))
SB_EV_CB(sb_on_dr_lyr,  sb_client_toggle_drawer((sb_client_t *)u, SB_DRAWER_LYRICS))
SB_EV_CB(sb_on_studio,  sb_client_open_studio((sb_client_t *)u, SB_TAB_LIBRARY))
SB_EV_CB(sb_on_search,  sb_client_open_studio((sb_client_t *)u, SB_TAB_SEARCH))
SB_EV_CB(sb_on_sett,    sb_client_open_studio((sb_client_t *)u, SB_TAB_SETTINGS))
SB_EV_CB(sb_on_close,   { sb_ui_ctx_t *x = (sb_ui_ctx_t *)u; if (x && x->cb) x->cb(x->cb_ud); })
static void sb_on_seek_in(ig_ctx_t *x, float v, void *u) { (void)x; sb_client_seek_ratio((sb_client_t *)u, v, false); }
static void sb_on_seek_cm(ig_ctx_t *x, float v, void *u) { (void)x; sb_client_seek_ratio((sb_client_t *)u, v, true); }
static void sb_on_vol_in(ig_ctx_t *x, float v, void *u)  { (void)x; sb_client_set_volume((sb_client_t *)u, (int)(v + 0.5f), false); }
static void sb_on_vol_cm(ig_ctx_t *x, float v, void *u)  { (void)x; sb_client_set_volume((sb_client_t *)u, (int)(v + 0.5f), true); }

static void sb_on_vol_step(ig_ctx_t *ctx, int32_t step, uint32_t mods, void *ud) {
    (void)ctx; (void)mods; sb_client_t *c = (sb_client_t *)ud; if (c && step) sb_client_step_volume(c, step * 5);
}

static void sb_on_disc_click(ig_ev_t *ev, void *ud) { (void)ev; sb_disc_ud_t *d = (sb_disc_ud_t *)ud; if (d && d->c) { int t = d->c->queue_index + (d->slot - 2); if (t != d->c->queue_index) sb_client_jump_queue(d->c, t); } }
static void sb_on_disc_hover(ig_ev_t *ev, void *ud) {
    sb_disc_ud_t *d = (sb_disc_ud_t *)ud;
    if (!ev || !ev->ctx || !d || !d->c) return;
    bool enter = (ev->type == IG_EV_POINTER_ENTER);
    float base_op = (d->slot == 2) ? 1.0f : ((d->slot == 1 || d->slot == 3) ? 0.78f : 0.42f);
    if (d->slot != 2) {
        (void)ig_transition_node(ev->ctx, ev->current_target, IG_ANIM_PROP_OPACITY,
                                 enter ? 0.98f : base_op, 0.11f, IG_EASE_OUT_CUBIC);
    }
}
static void sb_spin_unmount(void *ud) { sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud; if (u) u->spin_disc = IG_NODE_NULL; }
static void sb_on_spin_frame(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)now_ms;
    sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud;
    if (!u || !u->c || ig_theme_reduced_motion(ctx) || !ig_node_is_alive(ctx, u->spin_disc)) return;
    u->spin_rad += (float)dt_sec * 0.4488f;
    if (u->spin_rad > 6.2831853f) u->spin_rad -= 6.2831853f;
    ig_affine2d_t tf = ig_affine_identity();
    tf.rot_rad = u->spin_rad;
    ig_node_set_transform(ctx, u->spin_disc, tf);
}
static void sb_on_amb_frame(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) { (void)now_ms; sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud; if (!u || !u->c || !ig_node_is_alive(ctx, u->amb_cv)) return; float p[96]; sb_client_step_viz(u->c, (float)dt_sec, true, p); ig_shader_canvas_set_params(ctx, u->amb_cv, p, 96u); }
static void sb_on_viz_frame(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) { (void)now_ms; sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud; if (!u || !u->c || !ig_node_is_alive(ctx, u->viz_cv)) return; float p[96]; sb_client_step_viz(u->c, (float)dt_sec, false, p); ig_shader_canvas_set_params(ctx, u->viz_cv, p, 96u); }
static void sb_viz_sync_fx(ig_ctx_t *ctx, void *ud) {
    sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud; if (!u || !u->c) return;
    (void)ig_get(ctx, u->c->sig_viz_mode); (void)ig_get(ctx, u->c->sig_showcase); (void)ig_get(ctx, u->c->sig_compact);
    float p[96];
    if (ig_node_is_alive(ctx, u->amb_cv)) { sb_client_step_viz(u->c, 0.0f, true, p);  ig_shader_canvas_set_params(ctx, u->amb_cv, p, 96u); }
    if (ig_node_is_alive(ctx, u->viz_cv)) { sb_client_step_viz(u->c, 0.0f, false, p); ig_shader_canvas_set_params(ctx, u->viz_cv, p, 96u); }
}
static void sb_viz_unmount(void *ud) { sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud; if (u) u->viz_cv = IG_NODE_NULL; }
static void sb_on_track_fx(ig_ctx_t *ctx, void *ud) { sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud; if (u && u->c) { (void)ig_get(ctx, u->c->sig_art_img); sb_pulse_cover(ctx, u); } }

#include "swampbox_palette.h"

static void sb_request_palette(ig_ctx_t *ctx, void *ud) {
    sb_ui_ctx_t *u = ud;
    int32_t seq = ig_get(ctx, u->c->sig_palette_seq);
    if (seq == u->palette_req_seq) return;
    u->palette_req_seq = seq;
    if (ig_palette_is_open(u->palette)) ig_palette_close(u->palette);
    else {
        ig_hints_close(u->hints);
        sb_prepare_palette(u);
        ig_palette_open(u->palette);
    }
}

/* Scope-owned LIFO Escape unwind (runs before parent shell Popover closes!) */
static bool sb_on_escape_unwind(ig_ctx_t *ctx, void *ud) {
    sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud;
    if (!u || !u->c) return false;
    if (ig_palette_is_open(u->palette) || ig_hints_is_open(u->hints)) return false;
    ig_context_menu_t *cm = ig_win_menu(ctx, u->win);
    if (cm && ig_context_menu_is_open(cm)) return false;
    sb_client_t *c = u->c;
    if (ig_get(c->ctx, c->sig_drawer) != SB_DRAWER_NONE) { sb_client_close_drawer(c); return true; }
    if (c->browse_depth > 0) { (void)sb_client_browse_pop(c); return true; }
    if (c->studio_open) { sb_client_close_studio(c); return true; }
    if (u->cb) { u->cb(u->cb_ud); return true; }
    return false;
}

/* Snapshot the queue right before Igni opens the command palette */
static void sb_before_command(ig_ev_t *ev, void *ud) {
    sb_ui_ctx_t *u = ud;
    if (!u || !u->c || ev->prevent_default || ev->stop_propagation || ig_palette_is_open(u->palette)) return;
    uint32_t ch = ig_ev_key_char(ev);
    if (((ev->mods & (IG_MOD_CTRL | IG_MOD_SUPER)) && (ch == 'k' || ch == 'K')) ||
        (ch == ':' && !ig_focus_is_text_input(ev->ctx))) {
        ig_hints_close(u->hints);
        sb_prepare_palette(u);
    }
}

static void sb_on_key(ig_ev_t *ev, void *ud) {
    sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud;
    if (!u || !u->c || !ev || ev->prevent_default || ev->stop_propagation ||
        ig_palette_is_open(u->palette) || ig_hints_is_open(u->hints)) return;
    sb_client_t *c = u->c;
    uint32_t cp = ig_ev_key_char(ev);
    if ((ev->mods & IG_MOD_CTRL) != 0u && (cp == 'f' || cp == 'F')) {
        sb_client_open_studio(c, SB_TAB_SEARCH); ev->prevent_default = true; return;
    }
    if (ig_focus_is_text_input(c->ctx)) return;
    if (ev->key == IG_KEY_BACKSPACE && c->studio_open && c->browse_depth > 0) {
        (void)sb_client_browse_pop(c); ev->prevent_default = true; return;
    }
    if (ev->key == IG_KEY_SPACE || cp == ' ') sb_client_toggle_play(c);
    else if (ev->key == IG_KEY_LEFT)  sb_client_seek_delta(c, -5.0);
    else if (ev->key == IG_KEY_RIGHT) sb_client_seek_delta(c, 5.0);
    else if (ev->key == IG_KEY_UP)    sb_client_step_volume(c, 5);
    else if (ev->key == IG_KEY_DOWN)  sb_client_step_volume(c, -5);
    else if (cp >= 32u && cp < 127u && (ev->mods & (IG_MOD_CTRL | IG_MOD_ALT | IG_MOD_SUPER)) == 0u) {
        char ch = (char)cp;
        if (ch == '/') sb_client_open_studio(c, SB_TAB_SEARCH);
        else if (ch == 'm' || ch == 'M') sb_client_toggle_mute(c);
        else if (ch == 's' || ch == 'S') sb_client_toggle_shuffle(c);
        else if (ch == 'R' || ((ev->mods & IG_MOD_SHIFT) != 0u && ch == 'r')) sb_client_radio(c);
        else if (ch == 'r') sb_client_cycle_repeat(c);
        else if (ch == 'l' || ch == 'L') sb_client_toggle_like(c);
        else if (ch == 'n' || ch == 'N') sb_client_transport(c, "next");
        else if (ch == 'p' || ch == 'P') sb_client_transport(c, "previous");
        else if (ch == 'v' || ch == 'V') sb_client_cycle_showcase(c);
        else if (ch == 'c' || ch == 'C') sb_client_cycle_viz_mode(c, true);
        else if (ch == 'e' || ch == 'E') sb_client_toggle_drawer(c, SB_DRAWER_EQ);
        else if (ch == 't' || ch == 'T') sb_client_toggle_drawer(c, SB_DRAWER_SLEEP);
        else if (ch == 'o' || ch == 'O') sb_client_toggle_drawer(c, SB_DRAWER_OUTPUT);
        else if (ch == 'q' || ch == 'Q') sb_client_toggle_drawer(c, SB_DRAWER_QUEUE);
        else if (ch == 'y' || ch == 'Y') sb_client_toggle_drawer(c, SB_DRAWER_LYRICS);
        else if (c->studio_open && ch >= '1' && ch <= '7') sb_client_set_studio_tab(c, ch - '1');
        else if (!c->studio_open && ch == '1' && ig_get(c->ctx, c->sig_compact))  sb_client_toggle_compact(c);
        else if (!c->studio_open && ch == '2' && !ig_get(c->ctx, c->sig_compact)) sb_client_toggle_compact(c);
        else return;
    } else return;
    ev->prevent_default = true;
}

static void sb_mount_fallback_sm(ig_ctx_t *ctx, ig_node_t parent, void *ud) { (void)ud; MOUNT(ctx, parent) { ICON(IG_ICON_RADIO, .size_rem = 0.85f, .fg_tok = IG_TOK_ACCENT_FG); } }
static void sb_mount_fallback_lg(ig_ctx_t *ctx, ig_node_t parent, void *ud) { (void)ud; MOUNT(ctx, parent) { ICON(IG_ICON_RADIO, .size_rem = 2.4f, .fg_tok = IG_TOK_ACCENT_FG); } }

#define SB_INSET0 { .top = px(0.0f), .right = px(0.0f), .bottom = px(0.0f), .left = px(0.0f) }

/* ==================== Bar Pill & Hover Preview Card ==================== */

void sb_ui_mount_bar(ig_ctx_t *ctx, ig_win_t win, ig_node_t parent, sb_client_t *c, sb_ui_cb_t on_toggle, sb_ui_hover_cb_t on_hover, void *on_ud) {
    if (!ctx || !c || ig_node_is_null(parent)) return;
    sb_client_set_win(c, win);
    sb_ui_ctx_t *u = STATE(ctx, sb_ui_ctx_t); u->c = c; u->cb = on_toggle; u->hover_cb = on_hover; u->cb_ud = on_ud;
    MOUNT(ctx, parent) {
        BOX(.user_id = ig_hash_str("BarSwampboxPill"), .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = rem(0.2f),
            .accent_sig = c->sig_accent.sig, .on_wheel_step = sb_on_bar_step, .ud = c) {
            ig_node_t pill = ig_builder_parent(ctx);
            ig_node_on(ctx, pill, IG_EV_POINTER_ENTER, false, sb_on_bar_enter, u);
            ig_node_on(ctx, pill, IG_EV_POINTER_LEAVE, false, sb_on_bar_leave, u);
            BOX(.user_id = ig_hash_str("BarSwampboxCover"), .w = rem(1.625f), .h = rem(1.625f), .radius_rem = 0.85f, .align_x = IG_CENTER, .align_y = IG_CENTER,
                .interactive = true, .role = IG_A11Y_ROLE_BUTTON, .cursor = IG_CURSOR_POINTER, .a11y_label = "Toggle Swampbox player",
                .on_click = sb_on_pill_click, .on_right_click = sb_on_pill_rclick, .ud = u) {
                ig_node_t bcov = ig_builder_parent(ctx);
                ig_node_on(ctx, bcov, IG_EV_POINTER_DOWN, false, sb_on_pill_down, u);
                BOX(.pos = IG_POS_ABSOLUTE, .inset = SB_INSET0, .align_x = IG_CENTER, .align_y = IG_CENTER, .pointer_events = IG_PE_NONE) { PROGRESS_RING(.value = c->sig_progress.sig, .size_rem = 1.625f, .stroke_px = 2.0f, .tone = IG_TONE_ACCENT); }
                BOX(.w = rem(1.24f), .h = rem(1.24f), .radius_rem = 0.62f, .opacity_sig = c->sig_bar_art_op.sig, .align_x = IG_CENTER, .align_y = IG_CENTER, .pointer_events = IG_PE_NONE) {
                    IG_SHOW(c->sig_no_art.sig, sb_mount_fallback_sm, NULL, c);
                    IMAGE(0u, .image_sig = c->sig_art_img.sig, .w = rem(1.24f), .h = rem(1.24f), .radius_rem = 0.62f, .fit = IG_FIT_COVER, .decorative = true, .pointer_events = IG_PE_NONE);
                }
            }
            BOX(.user_id = ig_hash_str("BarSwampboxPrev")) { ICON_BUTTON(.icon = IG_ICON_SKIP_PREV, .variant = IG_BTN_GHOST, .shape = IG_BTN_CIRCLE, .size_rem = 1.5f, .icon_rem = 0.8f, .a11y_label = "Previous track", .on_click = sb_on_prev, .ud = c); }
            BOX(.user_id = ig_hash_str("BarSwampboxPlay")) { ICON_BUTTON(.icon = IG_ICON_PLAY, .icon_sig = c->sig_play_icon.sig, .variant = IG_BTN_GHOST, .shape = IG_BTN_CIRCLE, .size_rem = 1.5f, .icon_rem = 0.85f, .a11y_label = "Play or pause", .action = c->act_play); }
            BOX(.user_id = ig_hash_str("BarSwampboxNext")) { ICON_BUTTON(.icon = IG_ICON_SKIP_NEXT, .variant = IG_BTN_GHOST, .shape = IG_BTN_CIRCLE, .size_rem = 1.5f, .icon_rem = 0.8f, .a11y_label = "Next track", .on_click = sb_on_next, .ud = c); }
        }
    }
}

static void sb_mount_hover_album(ig_ctx_t *ctx, ig_node_t parent, void *ud) { MOUNT(ctx, parent) { TEXT_BIND(((sb_client_t *)ud)->sig_album.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .overflow = IG_TEXT_ELLIPSIS); } }

void sb_ui_mount_hover(ig_ctx_t *ctx, ig_win_t win, ig_node_t parent, sb_client_t *c) {
    (void)win; if (!ctx || !c || ig_node_is_null(parent)) return;
    MOUNT(ctx, parent) {
        BOX(.dir = IG_DIR_COL, .w = rem(18.5f), .pad = pad_xy_rem(0.8f, 0.68f), .gap = rem(0.52f),
            .bg_tok = IG_TOK_SURFACE_POPOVER, .radius_rem = 0.8f, .inner_rim = 0.145f,
            .elev = IG_ELEV_2, .clip_overflow = true, .accent_sig = c->sig_accent.sig) {
            IMAGE(0u, .image_sig = c->sig_art_img.sig, .pos = IG_POS_ABSOLUTE, .inset = SB_INSET0, .w = pct(100.0f), .h = pct(100.0f),
                  .radius_rem = 0.8f, .fit = IG_FIT_COVER, .blur_px = 30.0f, .saturation = 1.55f, .has_saturation = true,
                  .tint = { 1.0f, 1.0f, 1.0f, 0.09f }, .decorative = true, .pointer_events = IG_PE_NONE);
            ROW(.w = pct(100.0f), .gap = rem(0.68f), .align_y = IG_CENTER, .z_index = 2) {
                BOX(.w = rem(3.2f), .h = rem(3.2f), .radius_rem = 0.52f, .bg_tok = IG_TOK_SURFACE_ELEVATED,
                    .elev = IG_ELEV_1, .align_x = IG_CENTER, .align_y = IG_CENTER, .no_shrink = true) {
                    IG_SHOW(c->sig_no_art.sig, sb_mount_fallback_sm, NULL, c);
                    IMAGE(0u, .image_sig = c->sig_art_img.sig, .w = rem(3.2f), .h = rem(3.2f), .radius_rem = 0.52f, .fit = IG_FIT_COVER, .decorative = true);
                }
                COL(.w = grow(1.0f), .gap = rem(0.12f)) {
                    ROW(.w = pct(100.0f), .gap = rem(0.35f), .align_y = IG_CENTER) {
                        BOX(.w = rem(0.4f), .h = rem(0.4f), .radius_rem = 0.2f, .bg_sig = c->sig_status_bg.sig, .no_shrink = true) {}
                        TEXT_BIND(c->sig_title.sig, .role = IG_TYPE_BODY, .weight = IG_WEIGHT_SEMIBOLD, .overflow = IG_TEXT_ELLIPSIS);
                    }
                    TEXT_BIND(c->sig_artist.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .overflow = IG_TEXT_ELLIPSIS);
                    IG_SHOW(c->sig_has_album.sig, sb_mount_hover_album, NULL, c);
                }
            }
            ROW(.w = pct(100.0f), .gap = rem(0.48f), .align_y = IG_CENTER, .z_index = 2) {
                TEXT_BIND(c->sig_pos.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .tabular_nums = true, .overflow = IG_TEXT_ELLIPSIS);
                PROGRESS_BAR(.value = c->sig_progress.sig, .w = grow(1.0f), .tone = IG_TONE_ACCENT);
                TEXT_BIND(c->sig_dur.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .tabular_nums = true, .overflow = IG_TEXT_ELLIPSIS);
            }
        }
    }
}

/* ==================== Mini-Player Stages ==================== */

static void sb_mount_disc_wheel(ig_ctx_t *_ig_ctx, sb_client_t *c, sb_ui_ctx_t *u) {
    static const float k_sz[SB_DISC_SLOTS] = { 2.0f, 2.45f, 3.1f, 2.45f, 2.0f };
    static const float k_op[SB_DISC_SLOTS] = { 0.42f, 0.78f, 1.00f, 0.78f, 0.42f };
    static const char *const k_al[SB_DISC_SLOTS] = { "Jump two tracks back", "Previous track disc", "Current track disc", "Next track disc", "Jump two tracks ahead" };
    ROW(.gap = rem(0.45f), .align_x = IG_CENTER, .align_y = IG_CENTER) {
        for (int i = 0; i < SB_DISC_SLOTS; i++) {
            sb_disc_ud_t *du = (sb_disc_ud_t *)ig_scope_alloc(_ig_ctx, sizeof(*du)); du->c = c; du->slot = i;
            bool ctr = (i == 2); float s = k_sz[i];
            BOX(.w = rem(s), .h = rem(s), .no_shrink = true, .show_from_bp = (i == 0 || i == 4) ? IG_FROM_BP(IG_BP_SM) : 0u,
                .pad = pad_rem(ctr ? 0.17f : 0.04f), .radius_rem = s * 0.5f, .bg_tok = IG_TOK_NONE, .border_w = ctr ? 0.0f : 1.0f, .border_tok = IG_TOK_BORDER_SUBTLE,
                .opacity = k_op[i], .align_x = IG_CENTER, .align_y = IG_CENTER, .interactive = true, .role = IG_A11Y_ROLE_GROUP, .cursor = IG_CURSOR_POINTER,
                .a11y_label = k_al[i], .on_click = ctr ? sb_on_play : sb_on_disc_click, .ud = ctr ? (void *)c : (void *)du) {
                ig_node_t dn = ig_builder_parent(_ig_ctx);
                ig_node_on(_ig_ctx, dn, IG_EV_POINTER_ENTER, false, sb_on_disc_hover, du);
                ig_node_on(_ig_ctx, dn, IG_EV_POINTER_LEAVE, false, sb_on_disc_hover, du);
                if (ctr) {
                    BOX(.pos = IG_POS_ABSOLUTE, .inset = SB_INSET0, .align_x = IG_CENTER, .align_y = IG_CENTER, .pointer_events = IG_PE_NONE) { PROGRESS_RING(.value = c->sig_progress.sig, .size_rem = s, .stroke_px = 2.0f, .tone = IG_TONE_ACCENT); }
                }
                BOX(.w = pct(100.0f), .h = pct(100.0f), .radius_rem = s * 0.5f, .align_x = IG_CENTER, .align_y = IG_CENTER, .pointer_events = IG_PE_NONE) {
                    if (ctr) {
                        u->spin_disc = ig_builder_parent(_ig_ctx);
                        ig_affine2d_t tf = ig_affine_identity(); tf.rot_rad = u->spin_rad;
                        ig_node_set_transform(_ig_ctx, u->spin_disc, tf);
                        ig_on_cleanup(_ig_ctx, sb_spin_unmount, u);
                    }
                    IMAGE(0u, .image_sig = c->sig_disc_img[i].sig, .w = pct(100.0f), .h = pct(100.0f), .radius_rem = s * 0.5f, .fit = IG_FIT_COVER, .decorative = true, .pointer_events = IG_PE_NONE);
                    BOX(.pos = IG_POS_ABSOLUTE, .inset = SB_INSET0, .align_x = IG_CENTER, .align_y = IG_CENTER, .pointer_events = IG_PE_NONE) {
                        BOX(.w = rem(ctr ? 0.58f : 0.44f), .h = rem(ctr ? 0.58f : 0.44f), .radius_rem = 0.5f, .bg_tok = IG_TOK_SURFACE_BASE, .border_w = 1.0f, .border_tok = IG_TOK_BORDER_SUBTLE, .pointer_events = IG_PE_NONE) {}
                    }
                }
                if (ctr) (void)ig_on_frame(_ig_ctx, c->sig_playing.sig, sb_on_spin_frame, u);
            }
        }
    }
}

static void sb_mount_stage_cd(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud; sb_client_t *c = u->c;
    MOUNT(ctx, parent) {
        COL(.w = pct(100.0f), .align_x = IG_CENTER, .gap = rem(0.68f)) {
            BOX(.w = rem(8.25f), .h = rem(8.25f), .radius_rem = 0.82f, .bg_tok = IG_TOK_SURFACE_ELEVATED,
                .inner_rim = 0.16f, .tactile_sheen = true, .elev = IG_ELEV_3, .clip_overflow = true,
                .align_x = IG_CENTER, .align_y = IG_CENTER,
                .interactive = true, .role = IG_A11Y_ROLE_GROUP, .cursor = IG_CURSOR_POINTER, .a11y_label = "Toggle play", .on_click = sb_on_play, .ud = c) {
                u->cover_box = ig_builder_parent(ctx);
                sb_attach_player_menu(ctx, u->cover_box, c);
                ig_bind_scale(ctx, u->cover_box, u->cover_scale.sig);
                IG_SHOW(c->sig_no_art.sig, sb_mount_fallback_lg, NULL, c);
                IMAGE(0u, .image_sig = c->sig_art_img.sig, .w = rem(8.25f), .h = rem(8.25f), .radius_rem = 0.82f, .fit = IG_FIT_COVER, .decorative = true, .pointer_events = IG_PE_NONE);
                BOX(.pos = IG_POS_ABSOLUTE, .inset = SB_INSET0, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .bg_color = { 0.0f, 0.0f, 0.0f, 0.28f }, .show_on_parent_hover = true, .pointer_events = IG_PE_NONE) {
                    BOX(.w = rem(2.65f), .h = rem(2.65f), .radius_rem = 1.325f,
                        .bg_color = { 0.05f, 0.06f, 0.09f, 0.88f }, .border_w = 1.5f, .border_tok = IG_TOK_ACCENT,
                        .elev = IG_ELEV_2, .align_x = IG_CENTER, .align_y = IG_CENTER, .pointer_events = IG_PE_NONE) {
                        ig_node_t ic = ICON(IG_ICON_PLAY, .size_rem = 1.15f, .fg_color = { 0.98f, 0.98f, 0.99f, 1.0f });
                        ig_bind_icon(ctx, ic, c->sig_play_icon.sig);
                    }
                }
            }
            sb_mount_disc_wheel(ctx, c, u);
        }
    }
}

static void sb_mount_stage_flow(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud; sb_client_t *c = u->c;
    static const float k_sz[3] = { 4.8f, 7.8f, 4.8f }, k_op[3] = { 0.54f, 1.0f, 0.54f };
    static const char *const k_al[3] = { "Previous album cover", "Current album cover", "Next album cover" };
    MOUNT(ctx, parent) {
        BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .h = rem(11.6f), .align_x = IG_CENTER, .align_y = IG_CENTER, .gap = rem(0.55f), .clip_overflow = true) {
            for (int i = 0; i < 3; i++) {
                sb_disc_ud_t *du = (sb_disc_ud_t *)ig_scope_alloc(ctx, sizeof(*du)); du->c = c; du->slot = i + 1;
                bool ctr = (i == 1);
                BOX(.w = rem(k_sz[i]), .h = rem(k_sz[i]), .radius_rem = ctr ? 0.8f : 0.6f, .bg_tok = IG_TOK_SURFACE_ELEVATED,
                    .inner_rim = ctr ? 0.16f : 0.08f, .tactile_sheen = ctr, .elev = ctr ? IG_ELEV_3 : IG_ELEV_1,
                    .opacity = k_op[i], .clip_overflow = true, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .interactive = true, .role = IG_A11Y_ROLE_GROUP, .cursor = IG_CURSOR_POINTER,
                    .a11y_label = k_al[i], .on_click = ctr ? sb_on_play : sb_on_disc_click, .ud = ctr ? (void *)c : (void *)du) {
                    ig_node_t fn = ig_builder_parent(ctx);
                    if (ctr) sb_attach_player_menu(ctx, fn, c);
                    ig_node_on(ctx, fn, IG_EV_POINTER_ENTER, false, sb_on_disc_hover, du);
                    ig_node_on(ctx, fn, IG_EV_POINTER_LEAVE, false, sb_on_disc_hover, du);
                    IMAGE(0u, .image_sig = c->sig_disc_img[i + 1].sig, .w = rem(k_sz[i]), .h = rem(k_sz[i]), .radius_rem = ctr ? 0.8f : 0.6f, .fit = IG_FIT_COVER, .decorative = true, .pointer_events = IG_PE_NONE);
                }
            }
        }
    }
}

static void sb_mount_radial_center(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud; sb_client_t *c = u->c;
    MOUNT(ctx, parent) {
        BOX(.pos = IG_POS_ABSOLUTE, .inset = SB_INSET0, .align_x = IG_CENTER, .align_y = IG_CENTER, .pointer_events = IG_PE_NONE) {
            BOX(.w = rem(5.0f), .h = rem(5.0f), .radius_rem = 2.5f, .elev = IG_ELEV_2, .align_x = IG_CENTER, .align_y = IG_CENTER, .pointer_events = IG_PE_NONE) {
                u->spin_disc = ig_builder_parent(ctx);
                ig_affine2d_t tf = ig_affine_identity(); tf.rot_rad = u->spin_rad;
                ig_node_set_transform(ctx, u->spin_disc, tf);
                ig_on_cleanup(ctx, sb_spin_unmount, u);
                IMAGE(0u, .image_sig = c->sig_art_img.sig, .w = rem(5.0f), .h = rem(5.0f), .radius_rem = 2.5f, .fit = IG_FIT_COVER, .decorative = true, .pointer_events = IG_PE_NONE);
            }
            (void)ig_on_frame(ctx, c->sig_playing.sig, sb_on_spin_frame, u);
        }
    }
}

static void sb_mount_stage_viz(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud; sb_client_t *c = u->c;
    float p[96]; sb_client_step_viz(c, 0.0f, false, p);
    ig_shader_desc_t sd = ig_shader_desc_swampbox_viz("swampbox_viz");
    MOUNT(ctx, parent) {
        BOX(.w = pct(100.0f), .h = rem(11.6f), .radius_rem = 0.65f, .clip_overflow = true,
            .interactive = true, .role = IG_A11Y_ROLE_GROUP, .cursor = IG_CURSOR_POINTER,
            .a11y_label = "Cycle visualizer style", .on_click = sb_on_vizst, .ud = c) {
            u->viz_cv = SHADER_CANVAS(.shader = ig_shader_register(ctx, &sd), .w = pct(100.0f), .h = pct(100.0f),
                                      .initial_params = p, .initial_param_count = 96u,
                                      .animate_sig = ig_memo_and(ctx, c->sig_stage_viz_active.sig, c->sig_playing.sig),
                                      .on_frame = sb_on_viz_frame, .on_frame_ud = u, .decorative = true);
            ig_on_cleanup(ctx, sb_viz_unmount, u);
            IG_SHOW(c->sig_viz_radial.sig, sb_mount_radial_center, NULL, u);
            BOX(.pos = IG_POS_ABSOLUTE, .inset = { .top = rem(0.3f), .right = rem(0.3f) }, .pointer_events = IG_PE_NONE) {
                BADGE("", .label_sig = c->sig_viz_label.sig, .tone = IG_TONE_ACCENT);
            }
        }
    }
}

static void sb_mount_compact_row(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud; sb_client_t *c = u->c;
    MOUNT(ctx, parent) {
        ROW(.w = pct(100.0f), .gap = rem(0.68f), .align_y = IG_CENTER) {
            BOX(.w = rem(3.25f), .h = rem(3.25f), .radius_rem = 0.55f, .bg_tok = IG_TOK_SURFACE_ELEVATED,
                .elev = IG_ELEV_1, .align_x = IG_CENTER, .align_y = IG_CENTER, .no_shrink = true) {
                IG_SHOW(c->sig_no_art.sig, sb_mount_fallback_sm, NULL, c);
                IMAGE(0u, .image_sig = c->sig_art_img.sig, .w = rem(3.25f), .h = rem(3.25f), .radius_rem = 0.55f, .fit = IG_FIT_COVER, .decorative = true);
            }
            BOX(.dir = IG_DIR_COL, .w = grow(1.0f), .min_w = px(0.0f), .gap = rem(0.12f)) {
                TEXT_BIND(c->sig_title.sig,    .role = IG_TYPE_BODY, .weight = IG_WEIGHT_SEMIBOLD, .overflow = IG_TEXT_ELLIPSIS);
                TEXT_BIND(c->sig_subtitle.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .overflow = IG_TEXT_ELLIPSIS);
            }
        }
    }
}

static void sb_mount_title_block(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        COL(.w = pct(100.0f), .align_x = IG_CENTER, .gap = rem(0.16f)) {
            TEXT_BIND(c->sig_title.sig,    .role = IG_TYPE_H3, .weight = IG_WEIGHT_BOLD, .align = IG_TEXT_CENTER, .max_lines = 2u, .wrap = true);
            TEXT_BIND(c->sig_subtitle.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .align = IG_TEXT_CENTER, .overflow = IG_TEXT_ELLIPSIS);
        }
    }
}
static void sb_mount_offline_badge(ig_ctx_t *ctx, ig_node_t parent, void *ud) { (void)ud; MOUNT(ctx, parent) { BADGE("OFFLINE", .tone = IG_TONE_SUCCESS); } }
static void sb_mount_reconn_spin(ig_ctx_t *ctx, ig_node_t parent, void *ud)   { sb_client_t *c = (sb_client_t *)ud; MOUNT(ctx, parent) { SPINNER(.size_rem = 0.78f, .stroke_px = 1.6f, .active_sig = c->sig_reconnecting.sig, .a11y_label = "Reconnecting"); } }
static void sb_stage_switch_fx(ig_ctx_t *ctx, void *ud) { sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud; ig_set(ctx, u->stage_or_cmp, ig_get(ctx, u->c->sig_compact) ? 3 : ig_get(ctx, u->c->sig_showcase)); }

/* ==================== Mini-Player Header & Controls ==================== */

static void sb_mount_header(ig_ctx_t *_ig_ctx, sb_client_t *c, sb_ui_ctx_t *u) {
    ROW(.w = pct(100.0f), .gap = rem(0.1f), .align_y = IG_CENTER) {
        ig_node_set_user_id(_ig_ctx, ig_builder_parent(_ig_ctx), ig_hash_str("SbMiniHeader"));
        BOX(.dir = IG_DIR_ROW, .w = grow(1.0f), .min_w = px(0.0f), .gap = rem(0.38f), .align_y = IG_CENTER) {
            BOX(.w = rem(0.48f), .h = rem(0.48f), .radius_rem = 0.24f, .bg_sig = c->sig_status_bg.sig, .no_shrink = true) {}
            TEXT("SWAMPBOX", .role = IG_TYPE_SMALL, .weight = IG_WEIGHT_SEMIBOLD, .fg_tok = IG_TOK_FG_PRIMARY, .letter_spacing_em = 0.06f, .overflow = IG_TEXT_ELLIPSIS);
            IG_SHOW(c->sig_reconnecting.sig, sb_mount_reconn_spin, NULL, c);
        }
        ICON_BUTTON(.on_paint_vec = sb_vec_wave, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.72f, .icon_rem = 0.88f,
                    .tone_sig = c->sig_viz_tone.sig, .active_sig = c->sig_viz_on.sig, .a11y_label = "Cycle audio visualizer", .tooltip = "Visualizer (C)", .on_click = sb_on_vizm, .ud = c);
        ICON_BUTTON(.on_paint_vec = sb_vec_disc, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.72f, .icon_rem = 0.88f,
                    .tone_sig = c->sig_style_tone.sig, .active_sig = c->sig_style_active.sig, .a11y_label = "Cycle player view", .tooltip = "Switch Stage (V)", .on_click = sb_on_style, .ud = c);
        ig_node_t sz_btn = ICON_BUTTON(.icon = IG_ICON_CHEVRON_DOWN, .icon_sig = c->sig_size_icon.sig, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.72f, .icon_rem = 0.85f, .a11y_label = "Toggle compact mode", .tooltip = "Compact Mode", .on_click = sb_on_cmp, .ud = c);
        ig_node_set_user_id(_ig_ctx, sz_btn, ig_hash_str("SbSizeBtn"));
        ICON_BUTTON(.icon = IG_ICON_SEARCH,   .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.72f, .icon_rem = 0.85f, .a11y_label = "Search music", .tooltip = "Search (/)", .on_click = sb_on_search, .ud = c);
        ICON_BUTTON(.icon = IG_ICON_SETTINGS, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.72f, .icon_rem = 0.85f, .a11y_label = "Player settings", .tooltip = "Settings", .on_click = sb_on_sett, .ud = c);
        if (u->cb) ICON_BUTTON(.icon = IG_ICON_CLOSE, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.72f, .icon_rem = 0.85f, .a11y_label = "Close Swampbox", .on_click = sb_on_close, .ud = u);
    }
}

static void sb_mount_controls(ig_ctx_t *_ig_ctx, sb_client_t *c) {
    /* Precision Scrubber + Quality Strip */
    COL(.w = pct(100.0f), .gap = rem(0.28f)) {
        SLIDER(.value = c->sig_progress.sig, .min_val = 0.0f, .max_val = 1.0f, .step = 0.002f, .w = pct(100.0f), .variant = IG_SLIDER_SLIM, .a11y_label = "Playback position", .on_input = sb_on_seek_in, .on_commit = sb_on_seek_cm, .ud = c);
        ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .gap = rem(0.24f)) {
            TEXT_BIND(c->sig_pos.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .tabular_nums = true, .overflow = IG_TEXT_ELLIPSIS);
            ROW(.gap = rem(0.32f), .align_x = IG_CENTER, .align_y = IG_CENTER, .wrap = true) {
                BOX(.min_h = rem(2.0f), .align_y = IG_CENTER, .interactive = true, .role = IG_A11Y_ROLE_BUTTON, .cursor = IG_CURSOR_POINTER,
                    .a11y_label = "Audio quality and equalizer", .tooltip = "Open Equalizer (E)", .on_click = sb_on_dr_eq, .ud = c) {
                    BADGE("", .label_sig = c->sig_codec.sig, .tone = IG_TONE_ACCENT);
                }
                BOX(.no_shrink = true) {
                    IG_SHOW(c->sig_offline.sig, sb_mount_offline_badge, NULL, c);
                }
            }
            TEXT_BIND(c->sig_dur.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .tabular_nums = true, .overflow = IG_TEXT_ELLIPSIS);
        }
    }
    /* Hero Transport Bar */
    ROW(.w = pct(100.0f), .gap = rem(0.45f), .wrap = true, .align_x = IG_CENTER, .align_y = IG_CENTER) {
        ICON_BUTTON(.icon = IG_ICON_SHUFFLE,   .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.9f, .icon_rem = 0.92f,
                    .tone_sig = c->sig_shuffle_tone.sig, .active_sig = c->sig_shuffle.sig, .a11y_label = "Shuffle", .tooltip = "Shuffle (S)", .action = c->act_shuffle);
        ICON_BUTTON(.icon = IG_ICON_SKIP_PREV, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 2.05f, .icon_rem = 1.02f, .a11y_label = "Previous track", .on_click = sb_on_prev, .ud = c);
        ig_node_t pbtn = ICON_BUTTON(.icon = IG_ICON_PLAY, .icon_sig = c->sig_play_icon.sig, .variant = IG_BTN_SOLID, .tone = IG_TONE_ACCENT, .shape = IG_BTN_CIRCLE, .size_rem = 2.9f, .icon_rem = 1.25f, .a11y_label = "Play or pause", .action = c->act_play);
        ig_node_set_user_id(_ig_ctx, pbtn, ig_hash_str("SbBtnPlay"));
        ICON_BUTTON(.icon = IG_ICON_SKIP_NEXT, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 2.05f, .icon_rem = 1.02f, .a11y_label = "Next track", .on_click = sb_on_next, .ud = c);
        ICON_BUTTON(.icon = IG_ICON_REPEAT,    .icon_sig = c->sig_repeat_icon.sig, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.9f, .icon_rem = 0.92f,
                    .tone_sig = c->sig_repeat_tone.sig, .active_sig = c->sig_repeat_on.sig, .a11y_label = "Cycle repeat", .tooltip = "Repeat (R)", .action = c->act_repeat);
    }
    /* Volume + Like / Dislike Row (matches QML TransportControls) */
    BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .gap = rem(0.42f), .align_y = IG_CENTER, .on_wheel_step = sb_on_vol_step, .ud = c) {
        ICON_BUTTON(.icon = IG_ICON_VOLUME, .icon_sig = c->sig_vol_icon.sig, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.7f, .icon_rem = 0.86f,
                    .active_sig = c->sig_muted.sig, .a11y_label = "Mute", .tooltip = "Mute (M)", .action = c->act_mute);
        SLIDER(.value = c->sig_vol.sig, .min_val = 0.0f, .max_val = 100.0f, .step = 1.0f, .w = grow(1.0f), .variant = IG_SLIDER_SLIM, .a11y_label = "Volume", .on_input = sb_on_vol_in, .on_commit = sb_on_vol_cm, .ud = c);
        BOX(.dir = IG_DIR_ROW, .gap = rem(0.18f), .align_y = IG_CENTER, .no_shrink = true) {
            ICON_BUTTON(.icon = IG_ICON_HEART, .icon_sig = c->sig_like_icon.sig, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.78f, .icon_rem = 0.9f,
                        .tone_sig = c->sig_like_tone.sig, .active_sig = c->sig_liked.sig, .a11y_label = "Like", .tooltip = "Like (L)", .action = c->act_like);
            ICON_BUTTON(.icon = IG_ICON_THUMB_DOWN, .icon_sig = c->sig_dislike_icon.sig, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.78f, .icon_rem = 0.86f,
                        .tone_sig = c->sig_dislike_tone.sig, .active_sig = c->sig_disliked.sig, .a11y_label = "Dislike", .tooltip = "Dislike", .action = c->act_dislike);
        }
    }
    /* Footer Quick-Action Strip (tightly centered, matching QML MiniPlayer) */
    ROW(.w = pct(100.0f), .gap = rem(0.38f), .wrap = true, .align_x = IG_CENTER, .align_y = IG_CENTER) {
        ig_node_set_user_id(_ig_ctx, ig_builder_parent(_ig_ctx), ig_hash_str("SbMiniDock"));
        ICON_BUTTON(.icon = IG_ICON_MENU,      .variant = IG_BTN_TINTED, .tone = IG_TONE_ACCENT, .shape = IG_BTN_CIRCLE, .size_rem = 1.85f, .icon_rem = 0.9f,
                    .active_sig = c->sig_pill_library.sig, .a11y_label = "Library", .tooltip = "Studio Library",   .on_click = sb_on_studio, .ud = c);
        ig_node_t qbtn = ICON_BUTTON(.icon = IG_ICON_QUEUE, .variant = IG_BTN_GHOST, .shape = IG_BTN_CIRCLE, .size_rem = 1.85f, .icon_rem = 0.9f,
                                     .active_sig = c->sig_pill_queue.sig, .a11y_label = "Queue", .tooltip = "Up Next Queue (Q)", .on_click = sb_on_dr_q, .ud = c);
        ig_node_set_user_id(_ig_ctx, qbtn, ig_hash_str("SbQueueBtn"));
        ICON_BUTTON(.icon = IG_ICON_LYRICS,    .variant = IG_BTN_GHOST,  .shape = IG_BTN_CIRCLE, .size_rem = 1.85f, .icon_rem = 0.9f,
                    .active_sig = c->sig_pill_lyrics.sig,  .a11y_label = "Lyrics",  .tooltip = "Lyrics (Y)",       .on_click = sb_on_dr_lyr, .ud = c);
        ICON_BUTTON(.icon = IG_ICON_EQUALIZER, .variant = IG_BTN_GHOST,  .shape = IG_BTN_CIRCLE, .size_rem = 1.85f, .icon_rem = 0.9f,
                    .active_sig = c->sig_pill_eq.sig,      .a11y_label = "EQ",      .tooltip = "Equalizer (E)",    .on_click = sb_on_dr_eq,  .ud = c);
        ICON_BUTTON(.icon = IG_ICON_MOON,      .variant = IG_BTN_GHOST,  .shape = IG_BTN_CIRCLE, .size_rem = 1.85f, .icon_rem = 0.9f,
                    .active_sig = c->sig_pill_sleep.sig,   .a11y_label = "Sleep",   .tooltip = "Sleep Timer (T)",  .on_click = sb_on_dr_slp, .ud = c);
        ICON_BUTTON(.icon = IG_ICON_VOLUME,    .variant = IG_BTN_GHOST,  .shape = IG_BTN_CIRCLE, .size_rem = 1.85f, .icon_rem = 0.9f,
                    .active_sig = c->sig_pill_output.sig,  .a11y_label = "Output",  .tooltip = "Audio Output (O)", .on_click = sb_on_dr_out, .ud = c);
    }
}

/* ==================== Popout Entrypoint (Snug Mini <-> Wide Studio + Palette) ==================== */

static void sb_mount_mini_surface(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud; sb_client_t *c = u->c;
    MOUNT(ctx, parent) {
        BOX(.dir = IG_DIR_COL, .w = rem(23.5f), .max_w = pct(100.0f), .pad = pad_xy_rem(0.75f, 0.75f),
            .gap = rem(0.58f), .z_index = 2, .enter_trans = IG_TRANS_FADE_UP) {
            sb_mount_header(ctx, c, u);
            IG_SHOW(c->sig_disconnected.sig, sb_mount_offline_banner, NULL, c);
            IG_SWITCH(u->stage_or_cmp.sig) {
                IG_MATCH(0, sb_mount_stage_cd, u);
                IG_MATCH(1, sb_mount_stage_flow, u);
                IG_MATCH(2, sb_mount_stage_viz, u);
                IG_MATCH(3, sb_mount_compact_row, u);
            }
            IG_SHOW(c->sig_compact.sig, NULL, sb_mount_title_block, c);
            sb_mount_controls(ctx, c);
            IG_SHOW(c->sig_drawer_open.sig, sb_mount_drawer_host, NULL, c);
        }
    }
}

static void sb_mount_studio_surface(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud; sb_client_t *c = u->c;
    MOUNT(ctx, parent) {
        BOX(.dir = IG_DIR_COL, .w = rem(46.0f), .max_w = pct(100.0f), .pad = pad_xy_rem(0.85f, 0.78f), .z_index = 2) {
            sb_mount_studio_panel(ctx, ig_builder_parent(ctx), c);
        }
    }
}

static void sb_toast_unmount(void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    if (c) c->toasts = NULL;
}

void sb_ui_mount_mini(ig_ctx_t *ctx, ig_win_t win, ig_node_t parent, sb_client_t *c, sb_ui_cb_t on_close, void *on_ud) {
    if (!ctx || !c || ig_node_is_null(parent)) return;
    sb_client_set_win(c, win);
    sb_ui_ctx_t *u = STATE(ctx, sb_ui_ctx_t);
    u->c = c; u->win = win; u->cb = on_close; u->cb_ud = on_ud;
    u->stage_or_cmp = ig_tsig_i32(ctx, 0); u->cover_scale = ig_tsig_f32(ctx, 1.0f);
    ig_effect_create(ctx, sb_stage_switch_fx, u); ig_effect_create(ctx, sb_on_track_fx, u);
    float amb_p[96]; sb_client_step_viz(c, 0.0f, true, amb_p);
    ig_shader_desc_t sd = ig_shader_desc_swampbox_viz("swampbox_viz");

    MOUNT(ctx, parent) {
        BOX(.dir = IG_DIR_COL, .max_w = pct(100.0f), .bg_tok = IG_TOK_SURFACE_POPOVER, .radius_rem = 0.9f,
            .inner_rim = 0.145f, .elev = IG_ELEV_2, .clip_overflow = true, .portal_root = true, .accent_sig = c->sig_accent.sig) {
            IMAGE(0u, .image_sig = c->sig_art_img.sig, .pos = IG_POS_ABSOLUTE, .inset = SB_INSET0, .w = pct(100.0f), .h = pct(100.0f),
                  .radius_rem = 0.9f, .fit = IG_FIT_COVER, .blur_px = 46.0f, .saturation = 1.7f, .has_saturation = true,
                  .tint = { 1.0f, 1.0f, 1.0f, 0.13f }, .decorative = true, .pointer_events = IG_PE_NONE);
            BOX(.pos = IG_POS_ABSOLUTE, .inset = SB_INSET0, .visible_sig = c->sig_ambient_active.sig, .pointer_events = IG_PE_NONE) {
                u->amb_cv = SHADER_CANVAS(.shader = ig_shader_register(ctx, &sd), .w = pct(100.0f), .h = pct(100.0f), .radius_rem = 0.9f,
                                          .initial_params = amb_p, .initial_param_count = 96u,
                                          .animate_sig = ig_memo_and(ctx, c->sig_ambient_active.sig, c->sig_playing.sig),
                                          .on_frame = sb_on_amb_frame, .on_frame_ud = u, .decorative = true);
            }
            IG_SHOW(c->sig_studio_open.sig, sb_mount_studio_surface, sb_mount_mini_surface, u);
            u->palette_queue_ver = -1;
            u->palette_offline_ver = -1;
            ig_on_escape(ctx, win, sb_on_escape_unwind, u);
            ig_node_on(ctx, ig_win_root(ctx, win), IG_EV_KEY_DOWN, true, sb_before_command, u);
            u->palette = ig_palette_create(ctx, win);
            u->hints = ig_hints_create(ctx, win);
            c->toasts = ig_toast_mgr_create(ctx, win);
            ig_on_cleanup(ctx, sb_toast_unmount, c);
            ig_effect_create(ctx, sb_request_palette, u);
            ig_effect_create(ctx, sb_viz_sync_fx, u);
        }
    }
    ig_node_t wroot = ig_win_root(ctx, win);
    if (!ig_node_is_null(wroot)) ig_node_on(ctx, wroot, IG_EV_KEY_DOWN, false, sb_on_key, u);
}
