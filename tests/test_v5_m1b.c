/*
 * Pure-C11 Igni v0.5.0-M1B Verification Suite:
 * - Zero hot_slab growth: sizeof(ig_layout_hot_t) == 64 B, sizeof(ig_style_hot_t) == 40 B
 * - Declarative IG_POS_ABSOLUTE + 4-sided .inset stretching, .aspect_ratio, .pointer_events, .heading_level
 * - True IG_POS_STICKY scroll clamping, classic sibling sticky push-up, scrolled hit-testing, 0 scroll layout passes
 * - Declarative interactive BOX/ROW/CARD (.on_click, Enter/Space, .on_double_click, .menu_items via
 *   right-click & Shift+F10, .active_sig, 120ms tonal transitions, 0.0000% theme roundtrip snap)
 * - Group-hover & focus-within reveal (.show_on_parent_hover: 0 layout shift, skipped by pointer while hidden,
 *   reachable by Tab, reveals on hover and focus-within)
 * - First-class FLIP layout transitions on keyed IG_FOR reorder (0 layout passes during glide, 0 ms calm_motion snap)
 * - Built-in entrance/selection motion on MODAL, DRAWER, POPOVER, TOAST, TABS, SEGMENTED (frame-0 deterministic)
 */

#include <igni/igni.h>
#include "../src/core/ig_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(sizeof(ig_layout_hot_t) == 64u, "ig_layout_hot_t must remain 64 B");
_Static_assert(sizeof(ig_style_hot_t)  == 40u, "ig_style_hot_t must remain 40 B");

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) \
    do { \
        if (cond) { \
            g_pass++; \
        } else { \
            g_fail++; \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
        } \
    } while (0)

static bool nearf(float a, float b, float eps) {
    return fabsf(a - b) <= eps;
}

static void tick_to_rest(ig_ctx_t *ctx) {
    for (int i = 0; i < 40; i++) {
        if (!ig_anim_tick(ctx, 0.016f)) break;
    }
}

/* ==================== 1. Hot Slab & Declarative Positioning / Aspect / Heading ==================== */

static void test_declarative_positioning_and_hot_slab(void) {
    CHECK(sizeof(ig_layout_hot_t) == 64u, "hot_slab: ig_layout_hot_t == 64 B");
    CHECK(sizeof(ig_style_hot_t)  == 40u, "hot_slab: ig_style_hot_t == 40 B");

    ig_box_style_spec_t zero_st = { 0 };
    CHECK(zero_st.pointer_events == IG_PE_AUTO, "zero-init pointer_events defaults to IG_PE_AUTO");

    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "PosTest", 400.0f, 300.0f, 1.0f);

    ig_node_t full_bleed = IG_NODE_NULL;
    ig_node_t stretched  = IG_NODE_NULL;
    ig_node_t br_box     = IG_NODE_NULL;
    ig_node_t pe_none    = IG_NODE_NULL;
    ig_node_t under_box  = IG_NODE_NULL;
    ig_node_t ar_w_box   = IG_NODE_NULL;
    ig_node_t ar_h_box   = IG_NODE_NULL;
    ig_node_t h1_box     = IG_NODE_NULL;
    ig_node_t h2_txt     = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_pct(100.0f), .dir = IG_DIR_COL },
        }) {
            under_box = ig_builder_parent(ctx);

            IG_BOX(&(ig_box_t){
                .layout = { .pos = IG_POS_ABSOLUTE, .inset = ig_pad_px(0.0f) },
                .style  = { .pointer_events = IG_PE_NONE },
            }) { full_bleed = ig_builder_parent(ctx); }

            IG_BOX(&(ig_box_t){
                .layout = {
                    .pos   = IG_POS_ABSOLUTE,
                    .inset = { .top = ig_px(10.0f), .right = ig_px(20.0f), /* ig-lint-ok: exact px geometry assertion */
                               .bottom = ig_px(30.0f), .left = ig_px(40.0f) }, /* ig-lint-ok: exact px geometry assertion */
                },
                .style  = { .pointer_events = IG_PE_NONE },
            }) { stretched = ig_builder_parent(ctx); }

            IG_BOX(&(ig_box_t){
                .layout = {
                    .pos   = IG_POS_ABSOLUTE,
                    .inset = { .right = ig_px(12.0f), .bottom = ig_px(16.0f) }, /* ig-lint-ok: exact px geometry assertion */
                    .w     = ig_px(80.0f), /* ig-lint-ok: exact px geometry assertion */
                    .h     = ig_px(40.0f), /* ig-lint-ok: exact px geometry assertion */
                },
                .style  = { .pointer_events = IG_PE_NONE, .z_index = 5 },
            }) {
                br_box  = ig_builder_parent(ctx);
                pe_none = br_box;
            }

            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_px(320.0f), .aspect_ratio = 16.0f / 9.0f }, /* ig-lint-ok: exact 16:9 px assertion */
            }) { ar_w_box = ig_builder_parent(ctx); }

            IG_BOX(&(ig_box_t){
                .layout = { .h = ig_px(50.0f), .aspect_ratio = 2.0f }, /* ig-lint-ok: exact 2:1 px assertion */
            }) { ar_h_box = ig_builder_parent(ctx); }

            IG_BOX(&(ig_box_t){
                .heading_level = 1u,
                .a11y_label    = "Main Title",
            }) { h1_box = ig_builder_parent(ctx); }

            h2_txt = IG_TEXT("Section Heading", &(ig_text_t){
                .role          = IG_TYPE_H2,
                .heading_level = 2u,
            });
        }
    }

    ig_layout_solve(ctx, win);

    ig_rect_t rf = ig_node_rect(ctx, full_bleed);
    CHECK(nearf(rf.x, 0.0f, 0.5f) && nearf(rf.y, 0.0f, 0.5f) &&
          nearf(rf.w, 400.0f, 0.5f) && nearf(rf.h, 300.0f, 0.5f),
          "absolute full-bleed inset(0) fills 400x300 parent");

    ig_rect_t rs = ig_node_rect(ctx, stretched);
    CHECK(nearf(rs.x, 40.0f, 0.5f) && nearf(rs.y, 10.0f, 0.5f) &&
          nearf(rs.w, 340.0f, 0.5f) && nearf(rs.h, 260.0f, 0.5f),
          "absolute opposite insets stretch width & height cleanly");

    ig_rect_t rb = ig_node_rect(ctx, br_box);
    CHECK(nearf(rb.x, 308.0f, 0.5f) && nearf(rb.y, 244.0f, 0.5f) &&
          nearf(rb.w, 80.0f, 0.5f) && nearf(rb.h, 40.0f, 0.5f),
          "absolute right/bottom inset anchors box cleanly");

    ig_node_t hit = ig_hit_test(ctx, win, 330.0f, 260.0f, NULL);
    CHECK(!ig_node_eq(hit, pe_none) && ig_node_eq(hit, under_box),
          "IG_PE_NONE overlay lets pointer pass through to under_box");

    ig_rect_t raw = ig_node_rect(ctx, ar_w_box);
    CHECK(nearf(raw.w, 320.0f, 0.5f) && nearf(raw.h, 180.0f, 0.5f),
          "aspect_ratio derives height from width (16:9 -> 320x180)");

    ig_rect_t rah = ig_node_rect(ctx, ar_h_box);
    CHECK(nearf(rah.w, 100.0f, 0.5f) && nearf(rah.h, 50.0f, 0.5f),
          "aspect_ratio derives width from height (2:1 -> 100x50)");

    uint32_t h1_idx = 0u, h2_idx = 0u;
    CHECK(ig_node_resolve(ctx, h1_box, &h1_idx) &&
          ig_node_a11y_role(ctx, h1_idx) == IG_A11Y_ROLE_HEADING &&
          ig_node_a11y_ro(ctx, h1_idx)->heading_level == 1u,
          "box heading_level=1 auto-sets ROLE_HEADING + level 1");
    CHECK(ig_node_resolve(ctx, h2_txt, &h2_idx) &&
          ig_node_a11y_role(ctx, h2_idx) == IG_A11Y_ROLE_HEADING &&
          ig_node_a11y_ro(ctx, h2_idx)->heading_level == 2u,
          "text heading_level=2 auto-sets ROLE_HEADING + level 2");

    ig_ctx_destroy(ctx);
}

/* ==================== 2. True IG_POS_STICKY Scroll Clamping, Push-Up & Hit-Testing ==================== */

typedef struct {
    int hdr1_clicks;
    int row_clicks;
} sticky_cb_state_t;

static void on_sticky_hdr_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    ((sticky_cb_state_t *)ud)->hdr1_clicks++;
}

static void on_sticky_row_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    ((sticky_cb_state_t *)ud)->row_clicks++;
}

static void test_sticky_scroll_headers(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "StickyTest", 400.0f, 240.0f, 1.0f);
    sticky_cb_state_t cb = { 0, 0 };

    ig_node_t sc   = IG_NODE_NULL;
    ig_node_t hdr1 = IG_NODE_NULL;
    ig_node_t hdr2 = IG_NODE_NULL;
    ig_node_t row2 = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_SCROLL(&(ig_scroll_t){ .w = ig_pct(100.0f), .h = ig_pct(100.0f), .no_auto_gutter = true }) {
            sc = ig_builder_parent(ctx);

            IG_BOX(&(ig_box_t){
                .layout   = { .pos = IG_POS_STICKY, .inset = { .top = ig_px(0.0f) },
                              .w = ig_pct(100.0f), .h = ig_px(40.0f) }, /* ig-lint-ok: exact sticky row px */
                .style    = { .bg_tok = IG_TOK_SURFACE_ELEVATED },
                .on_click = on_sticky_hdr_click,
                .ud       = &cb,
            }) {
                hdr1 = ig_builder_parent(ctx);
                IG_TEXT("Section A", &(ig_text_t){ .role = IG_TYPE_H3 });
            }

            for (int i = 0; i < 5; i++) {
                IG_BOX(&(ig_box_t){
                    .layout   = { .w = ig_pct(100.0f), .h = ig_px(40.0f) }, /* ig-lint-ok: exact sticky row px */
                    .style    = { .bg_tok = IG_TOK_SURFACE_CARD },
                    .on_click = on_sticky_row_click,
                    .ud       = &cb,
                }) {
                    if (i == 2) row2 = ig_builder_parent(ctx);
                    IG_TEXT("Row item", &(ig_text_t){ .role = IG_TYPE_BODY });
                }
            }

            IG_BOX(&(ig_box_t){
                .layout = { .pos = IG_POS_STICKY, .inset = { .top = ig_px(0.0f) },
                            .w = ig_pct(100.0f), .h = ig_px(40.0f) }, /* ig-lint-ok: exact sticky row px */
                .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED },
            }) {
                hdr2 = ig_builder_parent(ctx);
                IG_TEXT("Section B", &(ig_text_t){ .role = IG_TYPE_H3 });
            }

            for (int i = 0; i < 8; i++) {
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_pct(100.0f), .h = ig_px(40.0f) }, /* ig-lint-ok: exact sticky row px */
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD },
                }) {
                    IG_TEXT("Section B item", &(ig_text_t){ .role = IG_TYPE_BODY });
                }
            }
        }
    }

    ig_layout_solve(ctx, win);
    uint32_t lp0 = ig_layout_pass_count(ctx);

    CHECK(nearf(ig_node_rect(ctx, hdr1).y, 0.0f, 0.5f), "sticky hdr1 natural y=0 at scroll 0");
    CHECK(nearf(ig_node_rect(ctx, hdr2).y, 240.0f, 0.5f), "sticky hdr2 natural y=240 at scroll 0");

    /* Scroll down 120px: hdr1 pins at y=0, row2 scrolled under it, 0 layout passes! */
    ig_scroll_by(ctx, sc, 0.0f, 120.0f);
    CHECK(ig_layout_pass_count(ctx) == lp0, "sticky scroll performs 0 layout passes");
    CHECK(nearf(ig_node_rect(ctx, hdr1).y, 0.0f, 0.5f), "sticky hdr1 stays pinned at y=0 at scroll=120");
    CHECK(nearf(ig_node_rect(ctx, hdr2).y, 120.0f, 0.5f), "sticky hdr2 moves naturally to y=120");

    /* Render plan paints hdr1 at y=0 and ABOVE non-sticky row2! */
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    ig_render_plan_compile(ctx, win, &plan, true);
    int hdr1_cmd_idx = -1, row2_cmd_idx = -1;
    float hdr1_paint_y = -999.0f;
    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        if (plan.cmds[i].kind == IG_CMD_RECT) {
            if (ig_node_eq(plan.cmds[i].node, hdr1)) {
                hdr1_cmd_idx = (int)i;
                hdr1_paint_y = plan.cmds[i].rect.y;
            }
            if (ig_node_eq(plan.cmds[i].node, row2)) {
                row2_cmd_idx = (int)i;
            }
        }
    }
    CHECK(hdr1_cmd_idx >= 0 && nearf(hdr1_paint_y, 0.0f, 0.5f), "render plan paints sticky hdr1 at y=0");
    CHECK(row2_cmd_idx >= 0 && hdr1_cmd_idx > row2_cmd_idx, "sticky hdr1 paints above scrolled non-sticky sibling");

    /* Hit-test & click at (60, 20) hits stuck hdr1 instead of row2 underneath */
    ig_node_t hit_top = ig_hit_test(ctx, win, 60.0f, 20.0f, NULL);
    CHECK(ig_node_eq(hit_top, hdr1) || ig_node_eq(ig_node_parent(ctx, hit_top), hdr1),
          "hit-test at stuck coordinate hits sticky hdr1");
    ig_input_pointer_down(ctx, win, 60.0f, 20.0f, IG_MOUSE_LEFT, 10u);
    ig_input_pointer_up(ctx, win, 60.0f, 20.0f, IG_MOUSE_LEFT, 20u);
    CHECK(cb.hdr1_clicks == 1 && cb.row_clicks == 0,
          "clicking stuck sticky header fires header click, not covered row");

    /* Scroll to y=220 (push-up zone: hdr2 at y=20 pushes hdr1 up to y=-20!) */
    ig_scroll_by(ctx, sc, 0.0f, 100.0f);
    CHECK(ig_layout_pass_count(ctx) == lp0, "sticky push-up performs 0 layout passes");
    CHECK(nearf(ig_node_rect(ctx, hdr1).y, -20.0f, 0.5f), "sticky hdr1 pushed up to y=-20 by hdr2");
    CHECK(nearf(ig_node_rect(ctx, hdr2).y, 20.0f, 0.5f), "sticky hdr2 sits cleanly at y=20 without overlap");

    /* Scroll to y=300: hdr2 pins at y=0 and hdr1 is offscreen above */
    ig_scroll_by(ctx, sc, 0.0f, 80.0f);
    CHECK(ig_layout_pass_count(ctx) == lp0, "sticky handoff performs 0 layout passes");
    CHECK(nearf(ig_node_rect(ctx, hdr2).y, 0.0f, 0.5f), "sticky hdr2 takes over pinned at y=0");
    CHECK(ig_node_rect(ctx, hdr1).y <= -40.0f + 0.5f, "sticky hdr1 cleanly pushed off top");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

/* ==================== 3. Interactive Containers, Context Menus & Group-Hover Reveal ==================== */

typedef struct {
    int clicks;
    int dblclicks;
    int rclicks;
    int menu_clicks;
    int action_clicks;
} inter_state_t;

static void inter_on_click(ig_ev_t *ev, void *ud)  { (void)ev; ((inter_state_t *)ud)->clicks++; }
static void inter_on_dbl(ig_ev_t *ev, void *ud)    { (void)ev; ((inter_state_t *)ud)->dblclicks++; }
static void inter_on_rclick(ig_ev_t *ev, void *ud) { (void)ev; ((inter_state_t *)ud)->rclicks++; }
static void inter_on_menu(ig_ctx_t *ctx, void *ud) { (void)ctx; ((inter_state_t *)ud)->menu_clicks++; }
static void inter_on_act(ig_ev_t *ev, void *ud)    { (void)ev; ((inter_state_t *)ud)->action_clicks++; }

static void test_interactive_and_hover_reveal(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "InterTest", 640.0f, 400.0f, 1.0f);
    inter_state_t st = { 0, 0, 0, 0, 0 };
    ig_sig_bool_t active = ig_tsig_bool(ctx, false);

    ig_menu_item_t menu_items[2] = {
        { .label = "Open",   .on_select = inter_on_menu, .ud = &st },
        { .label = "Delete", .on_select = inter_on_menu, .ud = &st },
    };

    ig_node_t ibox      = IG_NODE_NULL;
    ig_node_t irow      = IG_NODE_NULL;
    ig_node_t reveal_bn = IG_NODE_NULL;
    ig_node_t icard     = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
            IG_BOX(&(ig_box_t){
                .layout          = { .w = ig_rem(16.0f), .h = ig_rem(3.0f), .pad = ig_pad_rem(0.5f) },
                .style           = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.4f },
                .a11y_label      = "Interactive box",
                .on_click        = inter_on_click,
                .on_double_click = inter_on_dbl,
                .menu_items      = menu_items,
                .menu_count      = 2u,
                .active_sig      = active.sig,
                .tooltip         = "Inspect item",
                .ud              = &st,
            }) {
                ibox = ig_builder_parent(ctx);
                IG_TEXT("Click or right-click me", &(ig_text_t){ .role = IG_TYPE_BODY });
            }

            IG_ROW(&(ig_row_t){
                .w           = ig_rem(22.0f),
                .h           = ig_rem(3.0f),
                .pad         = ig_pad_xy_rem(0.75f, 0.25f),
                .align_x     = IG_SPACE_BETWEEN,
                .interactive = true,
                .a11y_label  = "Track row",
            }) {
                irow = ig_builder_parent(ctx);
                IG_TEXT("Track 01", &(ig_text_t){ .role = IG_TYPE_BODY });
                reveal_bn = IG_ICON_BUTTON(&(ig_icon_btn_t){
                    .icon                 = IG_ICON_PLAY,
                    .a11y_label           = "Play track",
                    .show_on_parent_hover = true,
                    .on_click             = inter_on_act,
                    .ud                   = &st,
                });
            }

            IG_CARD(&(ig_card_t){
                .title          = "Interactive Card",
                .on_right_click = inter_on_rclick,
                .ud             = &st,
            }) {
                icard = ig_builder_parent(ctx);
                IG_TEXT("Right-clickable card body", &(ig_text_t){ .role = IG_TYPE_SMALL });
            }
        }
    }

    ig_layout_solve(ctx, win);
    uint32_t lp0 = ig_layout_pass_count(ctx);

    /* Verify automatic cursor, role, and focusable state */
    uint32_t bidx = 0u;
    CHECK(ig_node_resolve(ctx, ibox, &bidx), "ibox resolves");
    CHECK(ctx->nodes.style_hot[bidx].cursor == (uint8_t)IG_CURSOR_POINTER, "interactive box sets pointer cursor");
    CHECK((ig_node_a11y_states(ctx, bidx) & IG_A11Y_STATE_FOCUSABLE) != 0u, "interactive box is focusable");
    CHECK(ig_node_a11y_role(ctx, bidx) == IG_A11Y_ROLE_BUTTON, "on_click box defaults to ROLE_BUTTON");

    /* Hover tonal transition: 0 layout passes, animates over 120ms */
    ig_rect_t rb = ig_node_rect(ctx, ibox);
    ig_input_pointer_move(ctx, win, rb.x + 12.0f, rb.y + 12.0f, 100u);
    CHECK(ig_anim_active_count(ctx) > 0u, "hover starts 120ms tonal bg transition");
    tick_to_rest(ctx);
    CHECK(ig_layout_pass_count(ctx) == lp0, "hover tonal transition causes 0 layout passes");
    ig_rgba_t want_hov = ig_ctx_tokens(ctx)->surface_hover;
    CHECK(ig_rgba_eq(ctx->nodes.style_hot[bidx].bg_color, want_hov), "hover bg settles to SURFACE_HOVER");

    /* Click + double-click */
    ig_input_pointer_down(ctx, win, rb.x + 12.0f, rb.y + 12.0f, IG_MOUSE_LEFT, 200u);
    ig_input_pointer_up(ctx, win, rb.x + 12.0f, rb.y + 12.0f, IG_MOUSE_LEFT, 210u);
    ig_input_pointer_down(ctx, win, rb.x + 12.0f, rb.y + 12.0f, IG_MOUSE_LEFT, 250u);
    ig_input_pointer_up(ctx, win, rb.x + 12.0f, rb.y + 12.0f, IG_MOUSE_LEFT, 260u);
    CHECK(st.clicks == 2 && st.dblclicks == 1, "declarative on_click and on_double_click fire cleanly");

    /* Keyboard Enter & Space activation (single-fire each, never double!) */
    ig_focus_set(ctx, ibox);
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 300u);
    ig_input_key(ctx, win, IG_KEY_SPACE, 0u, true, 320u);
    CHECK(st.clicks == 4, "Enter and Space activate interactive box once each");

    /* Right-click context menu & Shift+F10 keyboard context menu */
    bool cm_ok = ig_input_context_menu(ctx, win, rb.x + 20.0f, rb.y + 20.0f, 0u, 350u);
    CHECK(cm_ok && ig_context_menu_is_open(ig_win_menu(ctx, win)),
          "right-click opens declarative menu_items via ig_win_menu");
    ig_context_menu_close(ig_win_menu(ctx, win));
    CHECK(!ig_context_menu_is_open(ig_win_menu(ctx, win)), "context menu closes cleanly");

    ig_focus_set(ctx, ibox);
    ig_input_key(ctx, win, IG_KEY_F10, IG_MOD_SHIFT, true, 380u);
    CHECK(ig_context_menu_is_open(ig_win_menu(ctx, win)),
          "Shift+F10 opens declarative menu_items on focused node");
    ig_context_menu_close(ig_win_menu(ctx, win));

    /* Interactive card on_right_click */
    ig_rect_t rc = ig_node_rect(ctx, icard);
    ig_input_context_menu(ctx, win, rc.x + 16.0f, rc.y + 16.0f, 0u, 400u);
    CHECK(st.rclicks == 1, "declarative on_right_click fires on IG_CARD");

    /* active_sig paint-only update + Dark<->Light instant snap (0 layout passes!) */
    ig_input_pointer_move(ctx, win, 5.0f, 5.0f, 420u);
    tick_to_rest(ctx);
    uint32_t lp_before_act = ig_layout_pass_count(ctx);
    ig_set(ctx, active, true);
    tick_to_rest(ctx);
    CHECK(ig_layout_pass_count(ctx) == lp_before_act, "active_sig update performs 0 layout passes");
    CHECK((ig_node_a11y_states(ctx, bidx) & IG_A11Y_STATE_SELECTED) != 0u, "active_sig syncs SELECTED state");

    ig_theme_toggle(ctx);
    ig_theme_toggle(ctx);
    CHECK(ig_layout_pass_count(ctx) == lp_before_act, "Dark<->Light roundtrip causes 0 layout passes");
    CHECK(ctx->nodes.style_hot[bidx].bg_tok == (uint8_t)IG_TOK_SURFACE_TINTED,
          "theme toggle snaps interactive bg_tok cleanly for 0.0000% roundtrip");

    /* Group-Hover & Focus-Within Reveal (.show_on_parent_hover = true) */
    uint32_t ridx = 0u;
    CHECK(ig_node_resolve(ctx, reveal_bn, &ridx), "reveal button resolves");
    ig_rect_t rbtn0 = ig_node_rect(ctx, reveal_bn);
    CHECK(rbtn0.w > 20.0f && rbtn0.h > 20.0f, "show_on_parent_hover child stays in layout (0 layout shift)");
    CHECK(nearf(ctx->nodes.style_hot[ridx].opacity, 0.0f, 0.001f), "show_on_parent_hover starts at opacity 0.0");

    /* Hidden child skipped by pointer hit-test */
    ig_node_t h_hidden = ig_hit_test(ctx, win, rbtn0.x + rbtn0.w * 0.5f, rbtn0.y + rbtn0.h * 0.5f, NULL);
    CHECK(!ig_node_eq(h_hidden, reveal_bn), "pointer hit-test skips show_on_parent_hover child while opacity < 0.05");

    /* Hovering parent row reveals child smoothly with 0 layout passes and 0 layout shift */
    uint32_t lp_rev = ig_layout_pass_count(ctx);
    ig_rect_t rr = ig_node_rect(ctx, irow);
    ig_input_pointer_move(ctx, win, rr.x + 12.0f, rr.y + 12.0f, 500u);
    tick_to_rest(ctx);
    CHECK(ig_layout_pass_count(ctx) == lp_rev, "group-hover reveal causes 0 layout passes");
    CHECK(nearf(ctx->nodes.style_hot[ridx].opacity, 1.0f, 0.01f), "group-hover reveals child to opacity 1.0");
    ig_rect_t rbtn1 = ig_node_rect(ctx, reveal_bn);
    CHECK(nearf(rbtn0.x, rbtn1.x, 0.1f) && nearf(rbtn0.w, rbtn1.w, 0.1f), "group-hover reveal has 0 layout shift");

    /* Revealed child is now hit-testable and clickable */
    ig_node_t h_shown = ig_hit_test(ctx, win, rbtn1.x + rbtn1.w * 0.5f, rbtn1.y + rbtn1.h * 0.5f, NULL);
    CHECK(ig_node_eq(h_shown, reveal_bn) || ig_node_eq(ig_node_parent(ctx, h_shown), reveal_bn),
          "revealed child is hit-testable after parent hover");
    ig_input_pointer_down(ctx, win, rbtn1.x + rbtn1.w * 0.5f, rbtn1.y + rbtn1.h * 0.5f, IG_MOUSE_LEFT, 520u);
    ig_input_pointer_up(ctx, win, rbtn1.x + rbtn1.w * 0.5f, rbtn1.y + rbtn1.h * 0.5f, IG_MOUSE_LEFT, 530u);
    CHECK(st.action_clicks == 1, "revealed action button clicks cleanly");

    /* Move pointer away -> hides back to 0.0 */
    ig_focus_clear(ctx);
    ig_input_pointer_move(ctx, win, 2.0f, 2.0f, 560u);
    tick_to_rest(ctx);
    CHECK(nearf(ctx->nodes.style_hot[ridx].opacity, 0.0f, 0.01f), "leaving parent hides child back to opacity 0.0");

    /* Keyboard Tab reaches hidden show_on_parent_hover child and reveals via focus-within! */
    ig_focus_set(ctx, irow);
    tick_to_rest(ctx);
    CHECK(nearf(ctx->nodes.style_hot[ridx].opacity, 1.0f, 0.01f), "focus on parent row reveals child (focus-within)");
    ig_focus_clear(ctx);
    tick_to_rest(ctx);
    CHECK(nearf(ctx->nodes.style_hot[ridx].opacity, 0.0f, 0.01f), "blur hides child again");

    ig_focus_set(ctx, irow);
    ig_node_t next_foc = ig_focus_next(ctx, win);
    CHECK(ig_node_eq(next_foc, reveal_bn), "Tab reaches show_on_parent_hover child button");
    tick_to_rest(ctx);
    CHECK(nearf(ctx->nodes.style_hot[ridx].opacity, 1.0f, 0.01f),
          "focus on show_on_parent_hover child keeps it visible (focus-within)");

    ig_ctx_destroy(ctx);
}

/* ==================== 4. FLIP on IG_FOR & Built-In Component Motion ==================== */

typedef struct {
    uint64_t keys[3];
    uint32_t count;
    ig_node_t row_nodes[3];
} flip_list_t;

static uint32_t flip_count_fn(const void *ptr, void *ud) {
    (void)ud;
    const flip_list_t *fl = (const flip_list_t *)ptr;
    return fl ? fl->count : 0u;
}

static uint64_t flip_key_fn(const void *ptr, uint32_t i, void *ud) {
    (void)ud;
    const flip_list_t *fl = (const flip_list_t *)ptr;
    return fl->keys[i];
}

static void flip_mount_row(ig_ctx_t *ctx, ig_node_t row_wrap, uint64_t key, ig_sig_t idx_sig, void *ud) {
    (void)idx_sig;
    flip_list_t *fl = (flip_list_t *)ud;
    if (key >= 1u && key <= 3u) fl->row_nodes[key - 1u] = row_wrap;
    IG_MOUNT(ctx, row_wrap) {
        IG_BOX(&(ig_box_t){
            .layout = { .w = ig_rem(14.0f), .h = ig_rem(2.75f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD },
        }) {
            IG_TEXT("Keyed row", &(ig_text_t){ .role = IG_TYPE_BODY });
        }
    }
}

static void test_flip_and_component_motion(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "MotionTest", 640.0f, 480.0f, 1.0f);

    flip_list_t fl = { .keys = { 1u, 2u, 3u }, .count = 3u };
    ig_sig_t list_sig   = ig_sig_ptr(ctx, &fl);
    ig_sig_t modal_open = ig_sig_bool(ctx, true);  /* already open on frame 0 -> must mount at rest! */
    ig_sig_t draw_open  = ig_sig_bool(ctx, false);
    ig_sig_t pop_open   = ig_sig_bool(ctx, false);
    ig_sig_t tab_sig    = ig_sig_i32(ctx, 0);
    ig_sig_t seg_sig    = ig_sig_i32(ctx, 0);

    static const char *const k_tabs[3] = { "One", "Two", "Three" };
    ig_node_t anchor_btn = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.5f) }) {
            IG_FOR(list_sig, flip_count_fn, flip_key_fn, flip_mount_row, &fl);
            IG_TABS(&(ig_tabs_t){ .labels = k_tabs, .count = 3u, .active = tab_sig });
            IG_SEGMENTED(&(ig_segmented_t){ .labels = k_tabs, .count = 3u, .active = seg_sig });
            anchor_btn = IG_BUTTON(&(ig_btn_t){ .label = "Anchor" });
        }
        IG_MODAL(&(ig_modal_t){ .title = "Frame0 Modal", .open = modal_open }) {
            IG_BUTTON(&(ig_btn_t){ .label = "Inside Modal" });
        }
        IG_DRAWER(&(ig_drawer_t){ .title = "Side Drawer", .open = draw_open, .from_left = true }) {
            IG_BUTTON(&(ig_btn_t){ .label = "Inside Drawer" });
        }
        IG_POPOVER(&(ig_popover_t){ .anchor = anchor_btn, .open = pop_open }) {
            IG_BUTTON(&(ig_btn_t){ .label = "Inside Popover" });
        }
    }

    ig_layout_solve(ctx, win);
    CHECK(ig_anim_active_count(ctx) == 0u, "frame-0 mount & already-open modal start at rest (0 active anims)");

    /* Close initial modal */
    ig_sig_set_bool(ctx, modal_open, false);
    ig_layout_solve(ctx, win);

    /* Keyed IG_FOR reorder: [1, 2, 3] -> [3, 2, 1] triggers FLIP inverse ty! */
    float y1_before = ig_node_rect(ctx, fl.row_nodes[0]).y;
    float y3_before = ig_node_rect(ctx, fl.row_nodes[2]).y;
    CHECK(y3_before > y1_before + 60.0f, "initial IG_FOR rows laid out vertically");

    fl.keys[0] = 3u; fl.keys[1] = 2u; fl.keys[2] = 1u;
    ig_sig_notify(ctx, list_sig);
    ig_layout_solve(ctx, win);

    uint32_t r1_idx = 0u, r3_idx = 0u;
    CHECK(ig_node_resolve(ctx, fl.row_nodes[0], &r1_idx) &&
          ig_node_resolve(ctx, fl.row_nodes[2], &r3_idx), "reordered IG_FOR rows kept same handles");
    const ig_style_ext_t *e1 = ig_node_style_ext_ro(ctx, r1_idx);
    const ig_style_ext_t *e3 = ig_node_style_ext_ro(ctx, r3_idx);
    CHECK(e1 && e1->has_transform && e1->transform.ty < -60.0f,
          "FLIP applies negative inverse ty to downward-moved row 1");
    CHECK(e3 && e3->has_transform && e3->transform.ty > 60.0f,
          "FLIP applies positive inverse ty to upward-moved row 3");
    CHECK(ig_anim_active_count(ctx) >= 2u, "FLIP starts transitions for moved rows");

    /* Glide to rest with 0 layout passes! */
    uint32_t lp_flip = ig_layout_pass_count(ctx);
    tick_to_rest(ctx);
    CHECK(ig_layout_pass_count(ctx) == lp_flip, "FLIP glide performs 0 layout passes");
    CHECK(ig_anim_active_count(ctx) == 0u, "FLIP transitions settle cleanly");
    e1 = ig_node_style_ext_ro(ctx, r1_idx);
    CHECK(!e1 || !e1->has_transform, "settled FLIP clears identity transform layer");

    /* Calm motion snaps FLIP in 0 ms with 0 active animations */
    ig_set_calm_motion(ctx, true);
    fl.keys[0] = 1u; fl.keys[1] = 2u; fl.keys[2] = 3u;
    ig_sig_notify(ctx, list_sig);
    ig_layout_solve(ctx, win);
    CHECK(ig_anim_active_count(ctx) == 0u, "calm_motion snaps IG_FOR FLIP in 0 ms (0 anims)");
    e1 = ig_node_style_ext_ro(ctx, r1_idx);
    CHECK(!e1 || !e1->has_transform, "calm_motion leaves no residual transform");

    /* Re-enable motion and verify MODAL, DRAWER, POPOVER, TOAST, TABS, SEGMENTED */
    ig_set_calm_motion(ctx, false);
    ig_sig_set_bool(ctx, draw_open, true);
    CHECK(ig_anim_active_count(ctx) > 0u, "opening DRAWER after frame 0 starts entrance motion");
    CHECK(!ig_node_is_null(ig_focus_get(ctx)), "focus trap succeeds immediately on opening DRAWER");
    tick_to_rest(ctx);
    ig_sig_set_bool(ctx, draw_open, false);

    ig_sig_set_bool(ctx, pop_open, true);
    CHECK(ig_anim_active_count(ctx) > 0u, "opening POPOVER after frame 0 starts entrance motion");
    tick_to_rest(ctx);
    ig_sig_set_bool(ctx, pop_open, false);

    ig_toast_push(ig_win_toasts(ctx, win), "Saved changes", IG_TONE_SUCCESS, 2000u);
    CHECK(ig_anim_active_count(ctx) > 0u, "pushing TOAST after frame 0 starts entrance motion");
    tick_to_rest(ctx);

    uint32_t lp_tabs = ig_layout_pass_count(ctx);
    ig_sig_set_i32(ctx, tab_sig, 2);
    CHECK(ig_anim_active_count(ctx) > 0u, "switching IG_TABS glides underline indicator");
    tick_to_rest(ctx);
    ig_sig_set_i32(ctx, seg_sig, 1);
    CHECK(ig_anim_active_count(ctx) > 0u, "switching IG_SEGMENTED animates pill transition");
    tick_to_rest(ctx);
    CHECK(ig_layout_pass_count(ctx) == lp_tabs, "TABS and SEGMENTED motion performs 0 layout passes");

    /* Dark<->Light theme toggle snaps cleanly with 0 layout passes */
    ig_theme_toggle(ctx);
    ig_theme_toggle(ctx);
    CHECK(ig_layout_pass_count(ctx) == lp_tabs, "theme roundtrip after component motion performs 0 layout passes");

    ig_ctx_destroy(ctx);
}

/* ==================== 5. Adversarial M1B Regression Tests (Defects #1..#8) ==================== */

static void on_sticky_btn_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    (*(int *)ud)++;
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static ig_node_t mount_stack_menu_and_tip_row(ig_ctx_t *ctx, ig_node_t parent, int *rc_hits) {
    char tip_buf[48];
    snprintf(tip_buf, sizeof(tip_buf), "Ephemeral stack tooltip");
    char lbl_sub[24];
    snprintf(lbl_sub, sizeof(lbl_sub), "Nested Action");
    ig_menu_item_t sub[1] = {
        { .label = lbl_sub, .shortcut = "Ctrl+E", .on_select = NULL, .ud = NULL },
    };
    ig_menu_item_t items[2] = {
        { .label = "Stack Item 1", .shortcut = "Ctrl+1", .children = sub, .child_count = 1u },
        { .label = "Stack Item 2", .shortcut = "Ctrl+2" },
    };
    ig_node_t row = IG_NODE_NULL;
    IG_MOUNT(ctx, parent) {
        IG_ROW(&(ig_row_t){
            .w = ig_pct(100.0f), .h = ig_rem(2.5f),
            .tooltip = tip_buf,
            .menu_items = items, .menu_count = 2u,
            .on_right_click = on_sticky_btn_click, .ud = rc_hits,
        }) {
            row = ig_builder_parent(ctx);
            IG_TEXT("Stack Menu Row", &(ig_text_t){ .role = IG_TYPE_BODY });
        }
    }
    /* Poison stack buffers before returning so any uncloned pointer fails immediately */
    memset(tip_buf, 0x5A, sizeof(tip_buf));
    memset(lbl_sub, 0x5A, sizeof(lbl_sub));
    memset(sub,     0x5A, sizeof(sub));
    memset(items,   0x5A, sizeof(items));
    return row;
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static void clobber_stack_frame(void) {
    volatile uint8_t junk[512];
    for (size_t i = 0u; i < sizeof(junk); i++) junk[i] = (uint8_t)(i ^ 0xA5u);
}

static void test_m1b_regressions_menu_sticky_aspect(void) {
    /* 1. Defect #1 & #5: Deep-cloned stack compound-literal menu + single .on_right_click */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "reg-menu", 640.0f, 480.0f, 1.0f);
        int rc_hits = 0;
        ig_node_t row = mount_stack_menu_and_tip_row(ctx, ig_win_root(ctx, win), &rc_hits);
        clobber_stack_frame();
        ig_layout_solve(ctx, win);

        ig_rect_t rr = ig_node_rect(ctx, row);
        float rx = rr.x + rr.w * 0.5f, ry = rr.y + rr.h * 0.5f;
        /* Full realistic right-click sequence: down -> context_menu -> up must fire once */
        ig_input_pointer_down(ctx, win, rx, ry, IG_MOUSE_RIGHT, 100u);
        (void)ig_input_context_menu(ctx, win, rx, ry, 0u, 105u);
        ig_input_pointer_up(ctx, win, rx, ry, IG_MOUSE_RIGHT, 110u);
        CHECK(rc_hits == 1, "reg#5: pointer_down(RIGHT) -> context_menu -> pointer_up(RIGHT) fires once");
        CHECK(ig_context_menu_is_open(ig_win_menu(ctx, win)),
              "reg#1: stack compound-literal menu_items deep-cloned and opens cleanly");

        /* Close & reopen via Shift+F10 keyboard trigger */
        ig_context_menu_close(ig_win_menu(ctx, win));
        ig_focus_set(ctx, row);
        ig_input_key(ctx, win, IG_KEY_F10, IG_MOD_SHIFT, true, 120u);
        CHECK(ig_context_menu_is_open(ig_win_menu(ctx, win)),
              "reg#1: Shift+F10 opens deep-cloned stack menu cleanly");
        ig_ctx_destroy(ctx);
    }

    /* 2. Defect #3: Fresh ig_ctx_t sticky on IG_ROW, IG_COL, and IG_IMAGE (0 sticky IG_BOX) */
    for (int kind = 0; kind < 3; kind++) {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "reg-sticky-kind", 400.0f, 300.0f, 1.0f);
        ig_node_t sc = IG_NODE_NULL, st = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_SCROLL(&(ig_scroll_t){ .w = ig_pct(100.0f), .h = ig_px(200.0f), .scroll_y = true }) { /* ig-lint-ok: test viewport */
                sc = ig_builder_parent(ctx);
                if (kind == 0) {
                    IG_ROW(&(ig_row_t){ .pos = IG_POS_STICKY, .inset = { .top = ig_px(0.0f) },
                                        .w = ig_pct(100.0f), .h = ig_px(32.0f) }) { /* ig-lint-ok: sticky height */
                        st = ig_builder_parent(ctx);
                    }
                } else if (kind == 1) {
                    IG_COL(&(ig_col_t){ .pos = IG_POS_STICKY, .inset = { .top = ig_px(0.0f) },
                                        .w = ig_pct(100.0f), .h = ig_px(32.0f) }) { /* ig-lint-ok: sticky height */
                        st = ig_builder_parent(ctx);
                    }
                } else {
                    st = IG_IMAGE(1u, &(ig_image_spec_t){
                        .pos = IG_POS_STICKY, .inset = { .top = ig_px(0.0f) },
                        .w = ig_px(64.0f), .h = ig_px(32.0f), .decorative = true, /* ig-lint-ok: test image */
                    });
                }
                IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .h = ig_px(600.0f) } }) {} /* ig-lint-ok: scroll body */
            }
        }
        ig_layout_solve(ctx, win);
        ig_node_set_scroll(ctx, sc, 0.0f, 120.0f);
        ig_rect_t sr = ig_node_rect(ctx, st);
        CHECK(nearf(sr.y, 0.0f, 0.5f),
              kind == 0 ? "reg#3: IG_ROW sticky works in fresh ctx"
                        : (kind == 1 ? "reg#3: IG_COL sticky works in fresh ctx"
                                     : "reg#3: IG_IMAGE sticky works in fresh ctx"));
        ig_ctx_destroy(ctx);
    }

    /* 3. Defect #4: Clipped sticky header + IG_BUTTON + ellipsized text scrolled 120px */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "reg-clipped-sticky", 480.0f, 320.0f, 1.0f);
        ig_node_t sc = IG_NODE_NULL, hdr = IG_NODE_NULL, btn = IG_NODE_NULL, txt = IG_NODE_NULL;
        int btn_hits = 0;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_SCROLL(&(ig_scroll_t){ .w = ig_pct(100.0f), .h = ig_px(200.0f), .scroll_y = true }) { /* ig-lint-ok: test viewport */
                sc = ig_builder_parent(ctx);
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.5f),
                                .pos = IG_POS_STICKY, .inset = { .top = ig_px(0.0f) },
                                .w = ig_pct(100.0f), .h = ig_px(56.0f), .clip_overflow = true }, /* ig-lint-ok: header height */
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD },
                }) {
                    hdr = ig_builder_parent(ctx);
                    btn = IG_BUTTON(&(ig_btn_t){
                        .label = "Pin", .on_click = on_sticky_btn_click, .ud = &btn_hits,
                    });
                    IG_BOX(&(ig_box_t){ .layout = { .w = ig_grow(1.0f), .min_w = ig_px(0.0f) } }) {
                        txt = IG_TEXT("Very long sticky section header title that should ellipsize cleanly", &(ig_text_t){
                            .role = IG_TYPE_BODY, .overflow = IG_TEXT_ELLIPSIS,
                        });
                    }
                }
                IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .h = ig_px(600.0f) } }) {} /* ig-lint-ok: scroll body */
            }
        }
        ig_layout_solve(ctx, win);
        ig_node_set_scroll(ctx, sc, 0.0f, 120.0f);

        ig_render_plan_t plan;
        ig_render_plan_init(&plan, ig_alloc_default());
        (void)ig_render_plan_compile(ctx, win, &plan, true);
        bool saw_hdr = false, saw_btn = false, saw_txt = false;
        for (uint32_t i = 0u; i < plan.cmd_count; i++) {
            if (ig_node_eq(plan.cmds[i].node, hdr) && plan.cmds[i].kind == IG_CMD_RECT) saw_hdr = true;
            if (ig_node_eq(plan.cmds[i].node, btn) && plan.cmds[i].kind == IG_CMD_RECT) saw_btn = true;
            if (ig_node_eq(plan.cmds[i].node, txt) && plan.cmds[i].kind == IG_CMD_TEXT) saw_txt = true;
        }
        CHECK(saw_hdr && saw_btn && saw_txt,
              "reg#4: clipped sticky header, child button, and ellipsized text all emit render cmds at scroll=120");
        ig_render_plan_free(&plan);

        ig_rect_t br = ig_node_rect(ctx, btn);
        CHECK(br.y >= 0.0f && br.y + br.h <= 57.0f, "reg#4: sticky child button rect stays pinned inside [0..56]");
        float bx = br.x + br.w * 0.5f, by = br.y + br.h * 0.5f;
        ig_input_pointer_down(ctx, win, bx, by, IG_MOUSE_LEFT, 200u);
        ig_input_pointer_up(ctx, win, bx, by, IG_MOUSE_LEFT, 210u);
        CHECK(btn_hits == 1, "reg#4: clicking button inside clipped sticky header at scroll=120 registers click");

        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        bool audit_ok = ig_audit_window(ctx, win, &rep);
        CHECK(audit_ok, "reg#4: scrolled clipped sticky header passes ig_audit_window cleanly");
        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }

    /* 4. Defect #8: Non-finite aspect_ratio (INFINITY / NAN) guarded safely */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "reg-ar-nan", 400.0f, 300.0f, 1.0f);
        ig_node_t b_inf = IG_NODE_NULL, b_nan = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_px(100.0f), .h = ig_px(40.0f), .aspect_ratio = (float)INFINITY }, /* ig-lint-ok: test size */
            }) { b_inf = ig_builder_parent(ctx); }
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_px(100.0f), .h = ig_px(40.0f), .aspect_ratio = (float)NAN }, /* ig-lint-ok: test size */
            }) { b_nan = ig_builder_parent(ctx); }
        }
        ig_layout_solve(ctx, win);
        ig_rect_t ri = ig_node_rect(ctx, b_inf);
        ig_rect_t rn = ig_node_rect(ctx, b_nan);
        CHECK(isfinite(ri.w) && isfinite(ri.h) && ri.w > 0.0f && ri.h > 0.0f,
              "reg#8: aspect_ratio=INFINITY produces finite valid rect");
        CHECK(isfinite(rn.w) && isfinite(rn.h) && rn.w > 0.0f && rn.h > 0.0f,
              "reg#8: aspect_ratio=NAN produces finite valid rect");
        ig_ctx_destroy(ctx);
    }
}

static void test_m1b_regressions_flip_and_modal_settle(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "reg-flip-modal", 640.0f, 480.0f, 1.0f);

    flip_list_t fl;
    memset(&fl, 0, sizeof(fl));
    fl.count = 3u;
    fl.keys[0] = 1u; fl.keys[1] = 2u; fl.keys[2] = 3u;
    ig_sig_t list_sig   = ig_sig_ptr(ctx, &fl);
    ig_sig_t modal_open = ig_sig_bool(ctx, false);
    ig_node_t modal_dlg = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){ .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f) } }) {
            ig_for(ctx, ig_builder_parent(ctx), list_sig, flip_count_fn, flip_key_fn, flip_mount_row, &fl);
        }
        IG_MODAL(&(ig_modal_t){ .title = "Settle Test", .open = modal_open }) {
            modal_dlg = ig_node_parent(ctx, ig_builder_parent(ctx));
            IG_BUTTON(&(ig_btn_t){ .label = "Done" });
        }
    }
    ig_layout_solve(ctx, win);

    /* Defect #6: Rapid mid-flight reorder [1,2,3] -> [3,2,1] -> tick 33ms -> [3,1,2] */
    fl.keys[0] = 3u; fl.keys[1] = 2u; fl.keys[2] = 1u;
    ig_sig_notify(ctx, list_sig);
    ig_layout_solve(ctx, win);

    (void)ig_anim_tick(ctx, 0.033f);
    uint32_t r1_idx = 0u, r3_idx = 0u;
    CHECK(ig_node_resolve(ctx, fl.row_nodes[0], &r1_idx) &&
          ig_node_resolve(ctx, fl.row_nodes[2], &r3_idx), "reg#6: row handles valid mid-flight");
    const ig_style_ext_t *e1_pre = ig_node_style_ext_ro(ctx, r1_idx);
    const ig_style_ext_t *e3_pre = ig_node_style_ext_ro(ctx, r3_idx);
    float vis1_before = ctx->nodes.layout_out[r1_idx].rect.y + ((e1_pre && e1_pre->has_transform) ? e1_pre->transform.ty : 0.0f);
    float vis3_before = ctx->nodes.layout_out[r3_idx].rect.y + ((e3_pre && e3_pre->has_transform) ? e3_pre->transform.ty : 0.0f);

    /* Second reorder while still mid-flight */
    fl.keys[0] = 3u; fl.keys[1] = 1u; fl.keys[2] = 2u;
    ig_sig_notify(ctx, list_sig);
    ig_layout_solve(ctx, win);

    const ig_style_ext_t *e1_post = ig_node_style_ext_ro(ctx, r1_idx);
    const ig_style_ext_t *e3_post = ig_node_style_ext_ro(ctx, r3_idx);
    float vis1_after = ctx->nodes.layout_out[r1_idx].rect.y + ((e1_post && e1_post->has_transform) ? e1_post->transform.ty : 0.0f);
    float vis3_after = ctx->nodes.layout_out[r3_idx].rect.y + ((e3_post && e3_post->has_transform) ? e3_post->transform.ty : 0.0f);
    CHECK(fabsf(vis1_after - vis1_before) < 1.0f,
          "reg#6: mid-flight reorder preserves continuous visual y on moved item 1 (0 teleport)");
    CHECK(fabsf(vis3_after - vis3_before) < 1.0f,
          "reg#6: mid-flight reorder preserves continuous visual y on item 3 (0 teleport)");

    /* Also test exact zero-delta return to resting visual slot while ty anim is still active */
    float cur_r1_y = ctx->nodes.layout_out[r1_idx].rect.y;
    float cur_r3_y = ctx->nodes.layout_out[r3_idx].rect.y;
    float exact_step = cur_r1_y - cur_r3_y; /* row 1 is at slot 1, row 3 at slot 0 */
    ig_affine2d_t fake_tf = ig_affine_identity();
    fake_tf.ty = -exact_step;
    ig_node_set_transform(ctx, fl.row_nodes[0], fake_tf);
    (void)ig_transition_node(ctx, fl.row_nodes[0], IG_ANIM_PROP_TY, 0.0f, 0.2f, IG_EASE_OUT_CUBIC);
    /* Re-record with visual y == cur_r3_y, then reorder row 1 to slot 0 -> dy == 0 */
    fl.keys[0] = 1u; fl.keys[1] = 3u; fl.keys[2] = 2u;
    ig_sig_notify(ctx, list_sig);
    ig_layout_solve(ctx, win);
    e1_post = ig_node_style_ext_ro(ctx, r1_idx);
    float ty_zero_delta = (e1_post && e1_post->has_transform) ? e1_post->transform.ty : 0.0f;
    CHECK(fabsf(ty_zero_delta) < 0.5f,
          "reg#6: zero-delta FLIP cancels stale IG_ANIM_PROP_TY and clears residual ty");
    tick_to_rest(ctx);

    /* Defect #7: Opening IG_MODAL after frame 0 drains cleanly to opacity=1.0 & 0 active anims */
    ig_sig_set_bool(ctx, modal_open, true);
    CHECK(ig_anim_active_count(ctx) > 0u, "reg#7: opening IG_MODAL after frame 0 starts entrance anim");
    for (int i = 0; i < 32; i++) {
        bool had = ig_anim_active_count(ctx) > 0u;
        bool more = ig_anim_tick(ctx, 0.016f);
        ig_layout_solve(ctx, win);
        if (i >= 3 && !had && !more) break;
    }
    uint32_t midx = 0u;
    CHECK(ig_node_resolve(ctx, modal_dlg, &midx) && nearf(ctx->nodes.style_hot[midx].opacity, 1.0f, 0.001f),
          "reg#7: 32-step settle drain brings opened IG_MODAL to full opacity=1.0");
    CHECK(ig_anim_active_count(ctx) == 0u, "reg#7: 32-step settle drain leaves 0 active animations");

    ig_ctx_destroy(ctx);
}

static uint32_t count_audit_code(ig_ctx_t *ctx, ig_win_t win, ig_audit_code_t code) {
    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    (void)ig_audit_window(ctx, win, &rep);
    uint32_t hits = 0u;
    for (uint32_t i = 0u; i < rep.count; i++) {
        if (rep.issues[i].code == code) hits++;
    }
    ig_audit_report_free(&rep);
    return hits;
}

static void noop_inter_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    (void)ud;
}

static void test_bg_transition_token_audit_regression(void) {
    static const char *const k_seg_labels[3] = { "Alpha", "Beta", "Gamma" };
    for (int theme_pass = 0; theme_pass < 2; theme_pass++) {
        ig_ctx_t *ctx = ig_ctx_create();
        if (theme_pass == 1) ig_theme_toggle(ctx);
        ig_win_t win = ig_win_create(ctx, "BgTokAudit", 640.0f, 480.0f, 1.0f);

        ig_sig_i32_t seg_sig = ig_tsig_i32(ctx, 0);
        ig_node_t seg_bar   = IG_NODE_NULL;
        ig_node_t card_row  = IG_NODE_NULL;
        ig_node_t clear_row = IG_NODE_NULL;

        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
                seg_bar = IG_SEGMENTED(&(ig_segmented_t){
                    .labels = k_seg_labels, .count = 3u, .active = seg_sig.sig, .a11y_label = "Mode",
                });
                IG_BOX(&(ig_box_t){
                    .layout      = { .w = ig_rem(18.0f), .h = ig_rem(3.0f), .pad = ig_pad_rem(0.5f) },
                    .style       = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.4f },
                    .interactive = true,
                    .on_click    = noop_inter_click,
                    .a11y_label  = "Card action row",
                }) {
                    card_row = ig_builder_parent(ctx);
                    IG_TEXT("Neutral card row", &(ig_text_t){ .role = IG_TYPE_BODY });
                }
                IG_ROW(&(ig_row_t){
                    .w           = ig_rem(18.0f),
                    .h           = ig_rem(3.0f),
                    .pad         = ig_pad_xy_rem(0.75f, 0.25f),
                    .interactive = true,
                    .on_click    = noop_inter_click,
                    .a11y_label  = "Transparent action row",
                }) {
                    clear_row = ig_builder_parent(ctx);
                    IG_TEXT("Transparent neutral row", &(ig_text_t){ .role = IG_TYPE_BODY });
                }
            }
        }
        ig_layout_solve(ctx, win);

        uint32_t bar_idx = 0u, card_idx = 0u, clear_idx = 0u;
        CHECK(ig_node_resolve(ctx, seg_bar, &bar_idx) &&
              ig_node_resolve(ctx, card_row, &card_idx) &&
              ig_node_resolve(ctx, clear_row, &clear_idx), "bg-tok: nodes resolve");
        uint32_t tab0_idx = ctx->nodes.first_child[bar_idx];
        uint32_t tab1_idx = (tab0_idx != IG_INVALID_IDX) ? ctx->nodes.next_sib[tab0_idx] : IG_INVALID_IDX;
        CHECK(tab0_idx != IG_INVALID_IDX && tab1_idx != IG_INVALID_IDX, "bg-tok: seg tab children exist");
        ig_node_t tab1 = ig_node_from_idx(ctx, tab1_idx);
        ig_color_tok_t want_seg_tok = (theme_pass == 0) ? IG_TOK_SURFACE_HIGHEST : IG_TOK_SURFACE_CARD;

        CHECK(count_audit_code(ctx, win, IG_AUDIT_NON_TEXT_CONTRAST) == 0u,
              "bg-tok: initial state has 0 NON_TEXT_CONTRAST");

        /* 1. Click IG_SEGMENTED tab 1 -> mid-transition (0.02s, 0.05s) + settled (0.20s) */
        ig_rect_t r_tab1 = ig_node_rect(ctx, tab1);
        ig_input_pointer_down(ctx, win, r_tab1.x + r_tab1.w * 0.5f, r_tab1.y + r_tab1.h * 0.5f, IG_MOUSE_LEFT, 10u);
        ig_input_pointer_up(ctx, win, r_tab1.x + r_tab1.w * 0.5f, r_tab1.y + r_tab1.h * 0.5f, IG_MOUSE_LEFT, 20u);
        CHECK(ig_get(ctx, seg_sig) == 1 && ig_anim_active_count(ctx) >= 2u,
              "bg-tok: clicking seg tab 1 activates pill transitions");
        CHECK(count_audit_code(ctx, win, IG_AUDIT_NON_TEXT_CONTRAST) == 0u,
              "bg-tok: seg tab click t=0 has 0 NON_TEXT_CONTRAST");

        (void)ig_anim_tick(ctx, 0.02f);
        CHECK(count_audit_code(ctx, win, IG_AUDIT_NON_TEXT_CONTRAST) == 0u,
              "bg-tok: seg tab mid-transition (dt=0.02s) has 0 NON_TEXT_CONTRAST");

        (void)ig_anim_tick(ctx, 0.03f); /* cumulative 0.05s */
        CHECK(count_audit_code(ctx, win, IG_AUDIT_NON_TEXT_CONTRAST) == 0u,
              "bg-tok: seg tab mid-transition (dt=0.05s) has 0 NON_TEXT_CONTRAST");

        (void)ig_anim_tick(ctx, 0.10f);
        (void)ig_anim_tick(ctx, 0.10f); /* cumulative 0.25s >= 0.20s */
        CHECK(ig_anim_active_count(ctx) == 0u, "bg-tok: seg tab transitions settle");
        CHECK(count_audit_code(ctx, win, IG_AUDIT_NON_TEXT_CONTRAST) == 0u,
              "bg-tok: seg tab settled (dt=0.20s+) has 0 NON_TEXT_CONTRAST");
        CHECK(ctx->nodes.style_hot[tab1_idx].bg_kind == (uint8_t)IG_BG_SOLID &&
              ctx->nodes.style_hot[tab1_idx].bg_tok == (uint8_t)want_seg_tok,
              "bg-tok: active seg tab restores exact semantic bg_tok");
        CHECK(ctx->nodes.style_hot[tab0_idx].bg_kind == (uint8_t)IG_BG_NONE &&
              ctx->nodes.style_hot[tab0_idx].bg_tok == (uint8_t)IG_TOK_NONE,
              "bg-tok: deselected seg tab settles cleanly to IG_BG_NONE + IG_TOK_NONE");

        /* 2. Hover + Press + Leave neutral card_row */
        ig_rect_t r_card = ig_node_rect(ctx, card_row);
        ig_input_pointer_move(ctx, win, r_card.x + 12.0f, r_card.y + 12.0f, 100u);
        (void)ig_anim_tick(ctx, 0.05f);
        CHECK(count_audit_code(ctx, win, IG_AUDIT_NON_TEXT_CONTRAST) == 0u,
              "bg-tok: interactive card hover mid-transition (dt=0.05s) has 0 NON_TEXT_CONTRAST");
        (void)ig_anim_tick(ctx, 0.10f);
        (void)ig_anim_tick(ctx, 0.10f);
        CHECK(ctx->nodes.style_hot[card_idx].bg_kind == (uint8_t)IG_BG_SOLID &&
              ctx->nodes.style_hot[card_idx].bg_tok == (uint8_t)IG_TOK_SURFACE_HOVER,
              "bg-tok: interactive card hover settles to IG_TOK_SURFACE_HOVER");
        CHECK(count_audit_code(ctx, win, IG_AUDIT_NON_TEXT_CONTRAST) == 0u,
              "bg-tok: interactive card hover settled has 0 NON_TEXT_CONTRAST");

        ig_input_pointer_down(ctx, win, r_card.x + 12.0f, r_card.y + 12.0f, IG_MOUSE_LEFT, 120u);
        (void)ig_anim_tick(ctx, 0.05f);
        CHECK(count_audit_code(ctx, win, IG_AUDIT_NON_TEXT_CONTRAST) == 0u,
              "bg-tok: interactive card press mid-transition (dt=0.05s) has 0 NON_TEXT_CONTRAST");
        (void)ig_anim_tick(ctx, 0.10f);
        (void)ig_anim_tick(ctx, 0.10f);
        CHECK(ctx->nodes.style_hot[card_idx].bg_tok == (uint8_t)IG_TOK_SURFACE_HIGHEST,
              "bg-tok: interactive card press settles to IG_TOK_SURFACE_HIGHEST");
        CHECK(count_audit_code(ctx, win, IG_AUDIT_NON_TEXT_CONTRAST) == 0u,
              "bg-tok: interactive card press settled has 0 NON_TEXT_CONTRAST");
        ig_input_pointer_up(ctx, win, r_card.x + 12.0f, r_card.y + 12.0f, IG_MOUSE_LEFT, 140u);
        ig_input_pointer_move(ctx, win, 2.0f, 2.0f, 160u);
        (void)ig_anim_tick(ctx, 0.05f);
        CHECK(count_audit_code(ctx, win, IG_AUDIT_NON_TEXT_CONTRAST) == 0u,
              "bg-tok: interactive card leave mid-transition has 0 NON_TEXT_CONTRAST");
        (void)ig_anim_tick(ctx, 0.10f);
        (void)ig_anim_tick(ctx, 0.10f);
        CHECK(ctx->nodes.style_hot[card_idx].bg_kind == (uint8_t)IG_BG_SOLID &&
              ctx->nodes.style_hot[card_idx].bg_tok == (uint8_t)IG_TOK_SURFACE_CARD,
              "bg-tok: interactive card leave restores IG_TOK_SURFACE_CARD");

        /* 3. Hover + rapid mid-flight leave + settled leave on transparent clear_row */
        ig_rect_t r_clear = ig_node_rect(ctx, clear_row);
        ig_input_pointer_move(ctx, win, r_clear.x + 12.0f, r_clear.y + 12.0f, 200u);
        (void)ig_anim_tick(ctx, 0.05f);
        CHECK(count_audit_code(ctx, win, IG_AUDIT_NON_TEXT_CONTRAST) == 0u,
              "bg-tok: transparent row hover mid-transition (dt=0.05s) has 0 NON_TEXT_CONTRAST");
        /* Leave mid-flight to exercise reused-anim start_bg_tok inheritance */
        ig_input_pointer_move(ctx, win, 2.0f, 2.0f, 220u);
        (void)ig_anim_tick(ctx, 0.02f);
        CHECK(count_audit_code(ctx, win, IG_AUDIT_NON_TEXT_CONTRAST) == 0u,
              "bg-tok: transparent row mid-flight leave fade-out has 0 NON_TEXT_CONTRAST");
        (void)ig_anim_tick(ctx, 0.10f);
        (void)ig_anim_tick(ctx, 0.10f);
        CHECK(ctx->nodes.style_hot[clear_idx].bg_kind == (uint8_t)IG_BG_NONE &&
              ctx->nodes.style_hot[clear_idx].bg_tok == (uint8_t)IG_TOK_NONE,
              "bg-tok: transparent row settles cleanly back to IG_BG_NONE + IG_TOK_NONE");
        CHECK(count_audit_code(ctx, win, IG_AUDIT_NON_TEXT_CONTRAST) == 0u,
              "bg-tok: transparent row settled leave has 0 NON_TEXT_CONTRAST");

        ig_ctx_destroy(ctx);
    }

    /* 4. Negative control: custom low-contrast raw-color solid button STILL triggers NON_TEXT_CONTRAST */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "BgTokNegCtrl", 400.0f, 200.0f, 1.0f);
        ig_rgba_t low_cr = ig_rgba_mix(ig_ctx_tokens(ctx)->surface_base, ig_rgba(1.0f, 1.0f, 1.0f, 1.0f), 0.12f);
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){
                .layout     = { .w = ig_rem(10.0f), .h = ig_rem(2.5f), .pad = ig_pad_rem(0.4f) },
                .style      = { .bg_color = low_cr, .radius_rem = 0.4f },
                .role       = IG_A11Y_ROLE_BUTTON,
                .a11y_label = "Low contrast custom fill",
            }) {
                IG_TEXT("Custom", &(ig_text_t){ .role = IG_TYPE_BODY });
            }
        }
        ig_layout_solve(ctx, win);
        CHECK(count_audit_code(ctx, win, IG_AUDIT_NON_TEXT_CONTRAST) >= 1u,
              "bg-tok: custom low-contrast raw solid button still caught by NON_TEXT_CONTRAST");
        ig_ctx_destroy(ctx);
    }
}

int main(void) {
    test_declarative_positioning_and_hot_slab();
    test_sticky_scroll_headers();
    test_interactive_and_hover_reveal();
    test_flip_and_component_motion();
    test_m1b_regressions_menu_sticky_aspect();
    test_m1b_regressions_flip_and_modal_settle();
    test_bg_transition_token_audit_regression();

    printf("test_v5_m1b: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
