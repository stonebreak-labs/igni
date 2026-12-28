#ifndef IGNI_FLAGSHIP_SITE_EX_MUSIC_MOUNT_H
#define IGNI_FLAGSHIP_SITE_EX_MUSIC_MOUNT_H

/* ============================================================================================
 * APP 1: SWAMPBOX — VERBATIM DESKTOP MUSIC PLAYER SHOWCASE (#/examples/music-player)
 * Hosts the exact production Swampbox UI from Ogreland (`examples/flagship_site/swampbox/`)
 * backed by a drop-in pure-C11 in-memory server (`site_swampbox_mock.h`) so both Native
 * Vulkan and browser WebGPU/WebGL2 run the real Mini-Player, 5 drawers, 7-tab Studio,
 * keyed FOR_STORE lists, declarative URL covers, Command Palette, and GPU visualizer.
 * ============================================================================================ */

#include "swampbox/site_swampbox_mock.h"
#include "swampbox/swampbox_ui_impl.h"

static void ex_swamp_cleanup_cb(void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    if (c) sb_client_shutdown(c);
}

static void ex_swamp_toggle_studio_cb(ig_ev_t *ev, void *ud) {
    (void)ev;
    sb_client_t *c = (sb_client_t *)ud;
    if (!c) return;
    if (c->studio_open) sb_client_close_studio(c);
    else sb_client_open_studio(c, SB_TAB_LIBRARY);
}

typedef struct {
    sb_client_t *c;
    ig_node_t    scroll_box;
} ex_swamp_host_t;

static void ex_swamp_open_palette_cb(ig_ev_t *ev, void *ud) {
    ex_swamp_host_t *h = (ex_swamp_host_t *)ud;
    if (!ev || !ev->ctx || !h || !h->c) return;
    if (!ig_node_is_null(h->scroll_box)) ig_node_set_scroll(ev->ctx, h->scroll_box, 0.0f, 0.0f);
    ig_set(ev->ctx, h->c->sig_palette_seq, ig_get(ev->ctx, h->c->sig_palette_seq) + 1);
}

static void ex_mount_swampbox(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ctx || !app || ig_node_is_null(parent)) return;

    sb_client_t *c = (sb_client_t *)ig_scope_calloc(ctx, 1u, sizeof(*c));
    ex_swamp_host_t *h = (ex_swamp_host_t *)ig_scope_calloc(ctx, 1u, sizeof(*h));
    if (!c || !h || !sb_client_init(c, ctx, NULL)) return;
    h->c = c;
    sb_client_set_win(c, app->win);
    sb_client_set_popout_open(c, true);
    ig_on_cleanup(ctx, ex_swamp_cleanup_cb, c);

    ig_sig_t mode_lbl = ig_memo_select_str(ctx, c->sig_studio_open.sig, "Compact Mini-Player", "Expand Full Studio");

    MOUNT(ctx, parent) {
        BOX(.dir = IG_DIR_COL, .fill = true, .w = pct(100.0f), .h = grow(1.0f), .min_h = px(0.0f),
            .bg_tok = IG_TOK_SURFACE_BASE, .clip_overflow = true,
            .accent_sig = c->sig_accent.sig,
            .role = IG_A11Y_ROLE_REGION, .a11y_label = "Swampbox Music Player Showcase") {
            /* Subtle Atmospheric Backdrop behind the floating player card */
            IMAGE(0u, .image_sig = c->sig_art_img.sig, .pos = IG_POS_ABSOLUTE,
                  .inset = { .top = px(0.0f), .right = px(0.0f), .bottom = px(0.0f), .left = px(0.0f) },
                  .w = pct(100.0f), .h = pct(100.0f), .fit = IG_FIT_COVER,
                  .blur_px = 42.0f, .saturation = 1.35f, .has_saturation = true,
                  .tint = { 1.0f, 1.0f, 1.0f, 0.08f }, .decorative = true, .pointer_events = IG_PE_NONE);

            /* Scrollable Stage Viewport (top-anchored so tall Studio never clips above y=0) */
            BOX(.dir = IG_DIR_COL, .w = pct(100.0f), .h = grow(1.0f), .min_h = px(0.0f),
                .align_x = IG_CENTER, .pad = pad_xy_rem(0.75f, 0.75f),
                .scroll_y = true, .clip_overflow = true, .auto_gutter = true, .z_index = 2) {
                h->scroll_box = ig_builder_parent(ctx);
                /* Verbatim Swampbox Mini-Player <-> Full Studio Surface */
                sb_ui_mount_mini(ctx, app->win, ig_builder_parent(ctx), c, NULL, NULL);
            }

            /* Pinned Footer Hint Strip (always reachable, never forces stage scroll) */
            BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .no_shrink = true,
                .align_x = IG_CENTER, .align_y = IG_CENTER, .wrap = true,
                .gap = rem(0.45f), .pad = pad_xy_rem(0.75f, 0.35f),
                .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f,
                .z_index = 3) {
                BUTTON("", .label_sig = mode_lbl, .icon = IG_ICON_LAYERS, .size_rem = 2.0f,
                       .variant = IG_BTN_TINTED, .tone = IG_TONE_ACCENT,
                       .on_click = ex_swamp_toggle_studio_cb, .ud = c);
                BUTTON("Command Palette", .icon = IG_ICON_SEARCH, .size_rem = 2.0f,
                       .variant = IG_BTN_OUTLINE, .a11y_label = "Open Swampbox Command Palette",
                       .on_click = ex_swamp_open_palette_cb, .ud = h);
                ROW(.show_from_bp = IG_FROM_BP(IG_BP_MD), .gap = rem(0.35f), .align_y = IG_CENTER) {
                    TEXT("Space Play · L Like · E EQ · Q Queue · : Commands",
                         .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY);
                }
            }
        }
    }
}

#endif /* IGNI_FLAGSHIP_SITE_EX_MUSIC_MOUNT_H */
