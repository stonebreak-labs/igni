#include <igni/igni.h>
#include <igni/short.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, msg); g_fail++; } \
} while (0)

static ig_node_t nth_child(const ig_ctx_t *ctx, ig_node_t parent, uint32_t idx) {
    ig_node_t c = ig_node_first_child(ctx, parent);
    for (uint32_t i = 0u; i < idx && !ig_node_is_null(c); i++) {
        c = ig_node_next_sibling(ctx, c);
    }
    return c;
}

static void sim_click(ig_ctx_t *ctx, ig_win_t win, float x, float y, uint32_t mods, uint64_t t_ms) {
    ig_input_set_mods(ctx, mods);
    ig_input_pointer_move(ctx, win, x, y, t_ms);
    ig_input_pointer_down(ctx, win, x, y, IG_MOUSE_LEFT, t_ms + 5u);
    ig_input_pointer_up(ctx, win, x, y, IG_MOUSE_LEFT, t_ms + 15u);
    ig_input_set_mods(ctx, 0u);
}

static void sim_dblclick(ig_ctx_t *ctx, ig_win_t win, float x, float y, uint64_t t_ms) {
    sim_click(ctx, win, x, y, 0u, t_ms);
    sim_click(ctx, win, x, y, 0u, t_ms + 40u);
}

/* ── 1. Narrow 260px Sidebar: Hostile 300-Char Title/Subtitle Ellipsis + Visible Trailing ── */

typedef struct {
    int       row_clicks;
    int       trail_clicks;
    ig_node_t trail_btn;
} narrow_cb_t;

static void on_narrow_row_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    narrow_cb_t *st = (narrow_cb_t *)ud;
    st->row_clicks++;
}

static void on_narrow_trail_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    narrow_cb_t *st = (narrow_cb_t *)ud;
    st->trail_clicks++;
}

static void mount_narrow_trailing(ig_ctx_t *ctx, void *ud) {
    narrow_cb_t *st = (narrow_cb_t *)ud;
    MOUNT(ctx, ig_builder_parent(ctx)) {
        st->trail_btn = ICON_BUTTON(
            .icon       = IG_ICON_CLOSE,
            .a11y_label = "Remove track",
            .variant    = IG_BTN_GHOST,
            .on_click   = on_narrow_trail_click,
            .ud         = st
        );
    }
}

static void mount_custom_leading_dot(ig_ctx_t *ctx, void *ud) {
    (void)ud;
    MOUNT(ctx, ig_builder_parent(ctx)) {
        BOX(.layout = { .w = rem(0.6f), .h = rem(0.6f), .no_shrink = true },
            .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.3f }) {}
    }
}

static void test_list_item_narrow_ellipsis_and_slots(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "Narrow Sidebar", 320.0f, 480.0f, 1.0f);

    char hostile_title[310];
    char hostile_sub[310];
    for (int i = 0; i < 300; i++) {
        hostile_title[i] = (i % 19 == 0) ? ' ' : (char)('A' + (i % 26));
        hostile_sub[i]   = (i % 23 == 0) ? '_' : (char)('a' + (i % 26));
    }
    hostile_title[300] = '\0';
    hostile_sub[300]   = '\0';

    narrow_cb_t cb = { 0, 0, IG_NODE_NULL };
    ig_node_t sidebar = IG_NODE_NULL;
    ig_node_t row1    = IG_NODE_NULL;
    ig_node_t row2    = IG_NODE_NULL;

    ig_sig_str_t dyn_title = ig_tsig_str(ctx, hostile_title);
    ig_sig_str_t dyn_meta  = ig_tsig_str(ctx, "03:42");
    ig_sig_i32_t dyn_icon  = ig_tsig_i32(ctx, (int32_t)IG_ICON_PLAY);

    uint8_t px4[16];
    memset(px4, 0xCC, sizeof(px4));
    ig_image_t thumb = ig_image_create_rgba8(ctx, px4, 2u, 2u, IG_IMAGE_NONE);

    MOUNT(ctx, ig_win_root(ctx, win)) {
        BOX(.layout = { .dir = IG_DIR_COL, .w = px(260.0f), /* ig-lint-ok: 260px narrow sidebar test */ .pad = pad_rem(0.5f), .gap = rem(0.35f) }) {
            sidebar = ig_builder_parent(ctx);
            row1 = LIST_ITEM(
                .leading_icon   = IG_ICON_PLAY,
                .title          = hostile_title,
                .subtitle       = hostile_sub,
                .meta           = "3:42",
                .mount_trailing = mount_narrow_trailing,
                .on_click       = on_narrow_row_click,
                .ud             = &cb
            );
            row2 = LIST_ITEM(
                .leading_image  = thumb,
                .title_sig      = dyn_title.sig,
                .wrap_title     = true,
                .max_lines      = 2u,
                .meta_sig       = dyn_meta.sig,
                .compact        = true
            );
            (void)LIST_ITEM(
                .leading_icon_sig = dyn_icon.sig,
                .mount_leading    = mount_custom_leading_dot,
                .title            = "Custom Leading Slot",
                .subtitle         = "Custom dot indicator"
            );
        }
    }

    ig_layout_solve(ctx, win);

    ig_rect_t sb_r    = ig_node_rect(ctx, sidebar);
    ig_rect_t r1_r    = ig_node_rect(ctx, row1);
    ig_rect_t meta_r  = ig_node_rect(ctx, nth_child(ctx, row1, 2u));
    ig_rect_t btn_r   = ig_node_rect(ctx, cb.trail_btn);

    CHECK(fabsf(sb_r.w - 260.0f) < 1.0f, "sidebar solved at exact 260px width");
    CHECK(r1_r.x + r1_r.w <= sb_r.x + sb_r.w + 0.5f, "list item stays within 260px sidebar");
    CHECK(meta_r.w > 10.0f && meta_r.x + meta_r.w <= r1_r.x + r1_r.w + 0.5f,
          "meta label remains 100% visible inside narrow sidebar");
    CHECK(btn_r.w >= 24.0f && btn_r.h >= 24.0f &&
          btn_r.x >= r1_r.x && btn_r.x + btn_r.w <= r1_r.x + r1_r.w + 0.5f,
          "trailing icon button stays >=24px and 100% inside narrow sidebar bounds");

    /* Clicking trailing icon button fires trailing action WITHOUT falsely triggering row click */
    sim_click(ctx, win, btn_r.x + btn_r.w * 0.5f, btn_r.y + btn_r.h * 0.5f, 0u, 10u);
    CHECK(cb.trail_clicks == 1 && cb.row_clicks == 0,
          "clicking trailing button fires trailing callback without firing row on_click");

    /* Clicking body of row1 fires row on_click cleanly */
    ig_rect_t body_r = ig_node_rect(ctx, nth_child(ctx, row1, 1u));
    sim_click(ctx, win, body_r.x + 12.0f, body_r.y + body_r.h * 0.5f, 0u, 500u);
    CHECK(cb.row_clicks == 1 && cb.trail_clicks == 1,
          "clicking list item body fires row on_click");

    /* Full WCAG / CHILD_OVERFLOW_X audit on hostile 300-char rows inside 260px sidebar */
    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    bool ok = ig_audit_window(ctx, win, &rep);
    if (!ok || rep.count > 0u) {
        for (uint32_t i = 0u; i < rep.count; i++) {
            fprintf(stderr, "  narrow audit[%u]: %s — %s\n",
                    i, ig_audit_code_name(rep.issues[i].code), rep.issues[i].detail);
        }
    }
    CHECK(ok && rep.count == 0u, "hostile 300-char IG_LIST_ITEM in 260px sidebar passes audit with 0 issues");
    ig_audit_report_free(&rep);

    (void)row2;
    ig_image_destroy(ctx, thumb);
    ig_ctx_destroy(ctx);
}

/* ── 2. Selection (Plain/Ctrl/Shift), Hover-Reveal, Stack Menu Literal & Mid-Click UAF ── */

static const uint64_t k_sel_keys[5] = { 100u, 101u, 102u, 103u, 104u };

static uint64_t list_key_at(uint32_t idx, void *ud) {
    (void)ud;
    return (idx < 5u) ? k_sel_keys[idx] : 0u;
}

typedef struct {
    int       menu_hits;
    int       row_clicks;
    int       trail_hits;
    ig_node_t trail_btns[5];
} sel_test_ud_t;

static void on_sel_menu_action(ig_ctx_t *ctx, void *ud) {
    (void)ctx;
    sel_test_ud_t *s = (sel_test_ud_t *)ud;
    s->menu_hits++;
}

static void on_sel_trail_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    sel_test_ud_t *s = (sel_test_ud_t *)ud;
    s->trail_hits++;
}

typedef struct {
    sel_test_ud_t *parent;
    uint32_t       idx;
} row_trail_ud_t;

static void mount_hover_trail(ig_ctx_t *ctx, void *ud) {
    row_trail_ud_t *ru = (row_trail_ud_t *)ud;
    char lbl[32];
    snprintf(lbl, sizeof(lbl), "Play item %u", ru->idx);
    MOUNT(ctx, ig_builder_parent(ctx)) {
        ru->parent->trail_btns[ru->idx] = ICON_BUTTON(
            .icon       = IG_ICON_PLAY,
            .a11y_label = lbl,
            .variant    = IG_BTN_GHOST,
            .on_click   = on_sel_trail_click,
            .ud         = ru->parent
        );
    }
}

/* Helper mounting a row with stack-local compound-literal menu_items (ASan UAR tripwire!) */
static ig_node_t mount_row_with_stack_menu(ig_ctx_t *ctx, ig_selection_t *sel, uint32_t idx,
                                           row_trail_ud_t *ru, ig_sig_t disabled_sig) {
    const ig_menu_item_t stack_menu[2] = {
        { .label = "Play Next", .shortcut = "P", .on_select = on_sel_menu_action, .ud = ru->parent },
        { .label = "Remove",    .shortcut = "Del", .on_select = on_sel_menu_action, .ud = ru->parent },
    };
    char title[32];
    snprintf(title, sizeof(title), "Track %u", idx + 1u);
    ig_node_t node = IG_NODE_NULL;
    MOUNT(ctx, ig_builder_parent(ctx)) {
        node = LIST_ITEM(
            .leading_icon      = IG_ICON_PLAY,
            .title             = title,
            .meta              = "4:10",
            .mount_trailing    = mount_hover_trail,
            .trailing_on_hover = true,
            .selection         = sel,
            .item_key          = k_sel_keys[idx],
            .item_index        = idx,
            .total_count       = 5u,
            .key_at            = list_key_at,
            .menu_items        = stack_menu,
            .menu_count        = 2u,
            .disabled_sig      = disabled_sig,
            .ud                = ru
        );
    }
    return node;
}

typedef struct {
    ig_scope_t scope;
    int        clicks;
} li_uaf_ud_t;

static void on_li_dispose_click(ig_ev_t *ev, void *ud) {
    li_uaf_ud_t *u = (li_uaf_ud_t *)ud;
    u->clicks++;
    if (!ig_scope_is_null(u->scope)) {
        ig_scope_t sc = u->scope;
        u->scope = IG_SCOPE_NULL;
        ig_scope_dispose(ev->ctx, sc);
    }
}

static void test_list_item_selection_hover_menu_and_uaf(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "List Selection", 520.0f, 440.0f, 1.0f);

    ig_selection_t *sel = ig_selection_create(ctx, IG_SEL_MULTI);
    sel_test_ud_t   su  = { 0, 0, 0, { IG_NODE_NULL } };
    row_trail_ud_t  rus[5];
    ig_node_t       rows[5];
    ig_sig_bool_t   dis4 = ig_tsig_bool(ctx, false);

    MOUNT(ctx, ig_win_root(ctx, win)) {
        COL(.pad = pad_rem(1.0f), .gap = rem(0.25f), .w = pct(100.0f)) {
            for (uint32_t i = 0u; i < 5u; i++) {
                rus[i].parent = &su;
                rus[i].idx    = i;
                rows[i] = mount_row_with_stack_menu(ctx, sel, i, &rus[i],
                                                    (i == 4u) ? dis4.sig : IG_SIG_NULL);
            }
        }
    }

    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    ig_layout_solve(ctx, win);
    ig_render_plan_compile(ctx, win, &plan, true);
    uint64_t lp0 = ig_layout_pass_count(ctx);

    /* Plain click on row 1 -> selects {101}, 0 layout passes */
    ig_rect_t r1 = ig_node_rect(ctx, rows[1]);
    sim_click(ctx, win, r1.x + 24.0f, r1.y + r1.h * 0.5f, 0u, 100u);
    ig_render_plan_compile(ctx, win, &plan, false);
    CHECK(ig_selection_count(sel) == 1u && ig_selection_contains(sel, 101u),
          "plain click selects row 1 via ig_selection_handle_click");
    ig_a11y_info_t ai1 = {0};
    CHECK(ig_a11y_get_info(ctx, rows[1], &ai1) && (ai1.states & IG_A11Y_STATE_SELECTED) != 0u,
          "selected list item reflects IG_A11Y_STATE_SELECTED");
    CHECK(ig_layout_pass_count(ctx) == lp0, "plain selection click causes 0 layout passes");

    /* Ctrl+Click on row 3 -> toggles {101, 103}, 0 layout passes */
    ig_rect_t r3 = ig_node_rect(ctx, rows[3]);
    sim_click(ctx, win, r3.x + 24.0f, r3.y + r3.h * 0.5f, IG_MOD_CTRL, 600u);
    CHECK(ig_selection_count(sel) == 2u &&
          ig_selection_contains(sel, 101u) && ig_selection_contains(sel, 103u),
          "Ctrl+Click toggles second row into multi-selection");
    CHECK(ig_layout_pass_count(ctx) == lp0, "Ctrl+Click causes 0 layout passes");

    /* Shift+Click on row 4 (from anchor 3) -> selects range {103, 104}; test anchor 1 -> 4 */
    sim_click(ctx, win, r1.x + 24.0f, r1.y + r1.h * 0.5f, 0u, 1100u);
    ig_rect_t r4 = ig_node_rect(ctx, rows[4]);
    sim_click(ctx, win, r4.x + 24.0f, r4.y + r4.h * 0.5f, IG_MOD_SHIFT, 1600u);
    CHECK(ig_selection_count(sel) == 4u &&
          ig_selection_contains(sel, 101u) && ig_selection_contains(sel, 102u) &&
          ig_selection_contains(sel, 103u) && ig_selection_contains(sel, 104u),
          "Shift+Click selects inclusive range [1..4] via key_at");
    CHECK(ig_layout_pass_count(ctx) == lp0, "Shift+Click causes 0 layout passes");

    /* trailing_on_hover: starts opacity 0 -> hover reveals -> leave hides -> Tab focus-within reveals (0 layout!) */
    ig_node_t trail0 = nth_child(ctx, rows[0], 3u);
    ig_rect_t r0     = ig_node_rect(ctx, rows[0]);
    ig_input_pointer_move(ctx, win, 2.0f, 2.0f, 2000u);
    ig_anim_tick(ctx, 0.25f);
    CHECK(ig_node_get_style(ctx, trail0)->opacity < 0.05f,
          "trailing_on_hover starts hidden (opacity 0)");

    ig_input_pointer_move(ctx, win, r0.x + 24.0f, r0.y + r0.h * 0.5f, 2100u);
    ig_anim_tick(ctx, 0.25f);
    CHECK(ig_node_get_style(ctx, trail0)->opacity > 0.95f,
          "trailing_on_hover reveals on row hover");
    CHECK(ig_layout_pass_count(ctx) == lp0, "trailing_on_hover hover reveal causes 0 layout passes");

    ig_input_pointer_move(ctx, win, 2.0f, 2.0f, 2200u);
    ig_anim_tick(ctx, 0.25f);
    CHECK(ig_node_get_style(ctx, trail0)->opacity < 0.05f,
          "trailing_on_hover hides on pointer leave");

    /* Keyboard focus-within (Tab onto trailing button) reveals trailing actions with 0 layout! */
    ig_focus_set(ctx, su.trail_btns[0]);
    ig_anim_tick(ctx, 0.25f);
    CHECK(ig_node_get_style(ctx, trail0)->opacity > 0.95f,
          "trailing_on_hover reveals on keyboard focus-within");
    CHECK(ig_layout_pass_count(ctx) == lp0, "trailing_on_hover focus-within causes 0 layout passes");

    /* Disabled_sig prevents clicks & selection changes with 0 layout passes */
    ig_set(ctx, dis4, true);
    ig_selection_clear(sel);
    sim_click(ctx, win, r4.x + 24.0f, r4.y + r4.h * 0.5f, 0u, 2500u);
    CHECK(ig_selection_count(sel) == 0u, "disabled_sig blocks list item click & selection");
    CHECK(ig_layout_pass_count(ctx) == lp0, "disabled_sig toggle causes 0 layout passes");

    /* Stack compound-literal .menu_items deep-clone test (runs after mount_row_with_stack_menu returned!) */
    bool ctx_opened = ig_input_context_menu(ctx, win, r0.x + 20.0f, r0.y + r0.h * 0.5f, 0u, 2600u);
    ig_context_menu_t *cm = ig_win_menu(ctx, win);
    CHECK(ctx_opened && cm && ig_context_menu_is_open(cm),
          "deep-cloned stack-literal menu_items opens cleanly after stack frame returns (0 ASan UAR)");
    if (cm) ig_context_menu_close(cm);

    ig_render_plan_free(&plan);

    /* Scope disposal inside .on_click (0 ASan UAF) */
    {
        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
        li_uaf_ud_t u = { .scope = sc, .clicks = 0 };
        ig_node_t urow = IG_NODE_NULL;
        ig_scope_push(ctx, sc);
        MOUNT(ctx, ig_win_root(ctx, win)) {
            urow = LIST_ITEM(
                .title    = "Self-disposing item",
                .on_click = on_li_dispose_click,
                .ud       = &u
            );
        }
        ig_scope_pop(ctx);
        ig_layout_solve(ctx, win);
        ig_rect_t ur = ig_node_rect(ctx, urow);
        sim_click(ctx, win, ur.x + 20.0f, ur.y + ur.h * 0.5f, 0u, 3000u);
        CHECK(u.clicks == 1 && !ig_node_is_alive(ctx, urow),
              "scope disposal inside IG_LIST_ITEM .on_click cleanly unmounts with 0 ASan UAF");
    }

    ig_ctx_destroy(ctx);
}

/* ── 3. IG_INLINE_EDIT: DblClick, F2, Enter, Esc inside Modal, Empty Rejection & Blur ── */

typedef struct {
    int  commit_count;
    int  cancel_count;
    char last_commit[128];
} ie_log_t;

static void on_ie_commit(ig_ctx_t *ctx, const char *new_text, void *ud) {
    (void)ctx;
    ie_log_t *log = (ie_log_t *)ud;
    log->commit_count++;
    snprintf(log->last_commit, sizeof(log->last_commit), "%s", new_text ? new_text : "");
}

static void on_ie_cancel(ig_ctx_t *ctx, void *ud) {
    (void)ctx;
    ie_log_t *log = (ie_log_t *)ud;
    log->cancel_count++;
}

static void on_parent_esc_spy(ig_ev_t *ev, void *ud) {
    int *esc_count = (int *)ud;
    if (ev->key == IG_KEY_ESCAPE) (*esc_count)++;
}

typedef struct {
    ig_scope_t scope;
    int        commits;
    int        cancels;
} ie_uaf_ud_t;

static void on_ie_uaf_commit(ig_ctx_t *ctx, const char *txt, void *ud) {
    (void)txt;
    ie_uaf_ud_t *u = (ie_uaf_ud_t *)ud;
    u->commits++;
    if (!ig_scope_is_null(u->scope)) {
        ig_scope_t sc = u->scope;
        u->scope = IG_SCOPE_NULL;
        ig_scope_dispose(ctx, sc);
    }
}

static void on_ie_uaf_cancel(ig_ctx_t *ctx, void *ud) {
    ie_uaf_ud_t *u = (ie_uaf_ud_t *)ud;
    u->cancels++;
    if (!ig_scope_is_null(u->scope)) {
        ig_scope_t sc = u->scope;
        u->scope = IG_SCOPE_NULL;
        ig_scope_dispose(ctx, sc);
    }
}

static void test_inline_edit_interactions_and_modal_esc(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "Inline Edit", 640.0f, 480.0f, 1.0f);

    ig_sig_str_t  title_sig = ig_tsig_str(ctx, "Ambient Focus");
    ig_sig_str_t  empty_sig = ig_tsig_str(ctx, "Allow Empty");
    ig_sig_str_t  single_s  = ig_tsig_str(ctx, "Single Click");
    ig_sig_bool_t modal_op  = ig_tsig_bool(ctx, false);
    ie_log_t      log       = {0};
    ie_log_t      elog      = {0};
    ie_log_t      mlog      = {0};
    int           parent_esc_hits = 0;

    ig_node_t ie_main   = IG_NODE_NULL;
    ig_node_t ie_empty  = IG_NODE_NULL;
    ig_node_t ie_single = IG_NODE_NULL;
    ig_node_t ie_modal  = IG_NODE_NULL;
    ig_node_t other_btn = IG_NODE_NULL;
    ig_node_t host_box  = IG_NODE_NULL;
    ig_sig_str_t modal_val = ig_tsig_str(ctx, "Modal Card");

    MOUNT(ctx, ig_win_root(ctx, win)) {
        COL(.pad = pad_rem(1.0f), .gap = rem(0.75f), .w = pct(100.0f)) {
            host_box = ig_builder_parent(ctx);
            ie_main = INLINE_EDIT(
                .value_sig   = title_sig.sig,
                .placeholder = "Untitled playlist",
                .a11y_label  = "Playlist title",
                .on_commit   = on_ie_commit,
                .on_cancel   = on_ie_cancel,
                .ud          = &log
            );
            ie_empty = INLINE_EDIT(
                .value_sig   = empty_sig.sig,
                .placeholder = "Optional note",
                .a11y_label  = "Optional note",
                .allow_empty = true,
                .on_commit   = on_ie_commit,
                .ud          = &elog
            );
            ie_single = INLINE_EDIT(
                .value_sig                = single_s.sig,
                .a11y_label               = "Quick rename",
                .activate_on_single_click = true
            );
            other_btn = BUTTON(.label = "Outside Target");
        }
        MODAL(.title = "Rename Dialog", .open = modal_op.sig) {
            ie_modal = INLINE_EDIT(
                .value_sig  = modal_val.sig,
                .a11y_label = "Card title",
                .on_commit  = on_ie_commit,
                .on_cancel  = on_ie_cancel,
                .ud         = &mlog
            );
        }
    }
    ig_node_on(ctx, host_box, IG_EV_KEY_DOWN, false, on_parent_esc_spy, &parent_esc_hits);

    ig_layout_solve(ctx, win);

    ig_node_t disp0  = nth_child(ctx, ie_main, 0u);
    ig_node_t inp0   = nth_child(ctx, ie_main, 1u);
    ig_doc_t  doc0   = ig_node_get_doc(ctx, inp0);
    ig_rect_t dr0    = ig_node_rect(ctx, disp0);

    /* Single click does NOT enter edit mode when activate_on_single_click == false */
    sim_click(ctx, win, dr0.x + 12.0f, dr0.y + dr0.h * 0.5f, 0u, 10u);
    CHECK(ig_node_eq(ig_focus_get(ctx), disp0),
          "single click focuses display node without entering edit mode by default");

    /* Double-click enters edit mode with all text selected */
    sim_dblclick(ctx, win, dr0.x + 12.0f, dr0.y + dr0.h * 0.5f, 500u);
    uint32_t sel_lo = 0u, sel_hi = 0u;
    ig_doc_get_selection(ctx, doc0, &sel_lo, &sel_hi);
    CHECK(ig_node_eq(ig_focus_get(ctx), inp0),
          "double-click switches IG_INLINE_EDIT to edit mode and focuses input");
    CHECK(ig_doc_has_selection(ctx, doc0) && sel_lo == 0u && sel_hi == 13u,
          "select_all_on_edit selects entire pre-edit string on edit enter");

    /* Typing replaces selection + Enter commits into value_sig, fires on_commit once & restores focus */
    ig_input_text(ctx, win, "Deep Work Beats", 600u);
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 620u);
    CHECK(strcmp(ig_get(ctx, title_sig), "Deep Work Beats") == 0,
          "typing + Enter commits new value into .value_sig");
    CHECK(log.commit_count == 1 && strcmp(log.last_commit, "Deep Work Beats") == 0,
          "typing + Enter fires .on_commit once with new string");
    CHECK(ig_node_eq(ig_focus_get(ctx), disp0),
          "Enter commit restores keyboard focus to display node");

    /* F2 while focused enters edit mode with all text selected */
    ig_input_key(ctx, win, IG_KEY_F2, 0u, true, 700u);
    ig_doc_get_selection(ctx, doc0, &sel_lo, &sel_hi);
    CHECK(ig_node_eq(ig_focus_get(ctx), inp0) && sel_lo == 0u && sel_hi == 15u,
          "F2 enters edit mode with all text selected");

    /* Typing + Esc cancels, stops propagation to parent KEY_DOWN spy, reverts & restores focus */
    ig_input_text(ctx, win, "Should Revert", 720u);
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 740u);
    CHECK(strcmp(ig_get(ctx, title_sig), "Deep Work Beats") == 0,
          "Esc cancel leaves .value_sig unchanged");
    CHECK(log.commit_count == 1 && log.cancel_count == 1,
          "Esc cancel fires .on_cancel once and does not fire .on_commit");
    CHECK(parent_esc_hits == 0,
          "Esc during inline edit sets stop_propagation so parent KEY_DOWN never fires");
    CHECK(ig_node_eq(ig_focus_get(ctx), disp0),
          "Esc cancel restores focus to display node");

    /* Empty / whitespace commit rejected when allow_empty == false */
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 800u);
    CHECK(ig_node_eq(ig_focus_get(ctx), inp0), "Enter on focused display node enters edit mode");
    ig_input_text(ctx, win, "   \t  ", 810u);
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 820u);
    CHECK(strcmp(ig_get(ctx, title_sig), "Deep Work Beats") == 0 && log.commit_count == 1,
          "whitespace-only commit rejected and reverted when allow_empty == false");

    /* Clicking outside (BLUR) commits edited text */
    ig_input_key(ctx, win, IG_KEY_F2, 0u, true, 900u);
    ig_input_text(ctx, win, "Night Coding", 910u);
    ig_layout_solve(ctx, win);
    ig_rect_t ob_r = ig_node_rect(ctx, other_btn);
    sim_click(ctx, win, ob_r.x + 12.0f, ob_r.y + ob_r.h * 0.5f, 0u, 930u);
    CHECK(strcmp(ig_get(ctx, title_sig), "Night Coding") == 0 && log.commit_count == 2,
          "clicking outside (BLUR) commits edited value into .value_sig and fires .on_commit");

    /* allow_empty == true accepts empty string */
    ig_node_t disp_e = nth_child(ctx, ie_empty, 0u);
    ig_node_t inp_e  = nth_child(ctx, ie_empty, 1u);
    ig_focus_set(ctx, disp_e);
    ig_input_key(ctx, win, IG_KEY_F2, 0u, true, 1000u);
    CHECK(ig_node_eq(ig_focus_get(ctx), inp_e), "allow_empty inline edit enters edit mode on F2");
    ig_input_key(ctx, win, IG_KEY_BACKSPACE, 0u, true, 1010u);
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 1020u);
    CHECK(strcmp(ig_get(ctx, empty_sig), "") == 0 && elog.commit_count == 1,
          "allow_empty == true commits empty string cleanly");

    /* activate_on_single_click == true enters edit mode on single click */
    ig_rect_t sr = ig_node_rect(ctx, nth_child(ctx, ie_single, 0u));
    sim_click(ctx, win, sr.x + 12.0f, sr.y + sr.h * 0.5f, 0u, 1100u);
    CHECK(ig_node_eq(ig_focus_get(ctx), nth_child(ctx, ie_single, 1u)),
          "activate_on_single_click enters edit mode on single click");
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 1120u);

    /* CRITICAL INVARIANT: Esc while editing inside IG_MODAL cancels edit WITHOUT closing IG_MODAL! */
    ig_set(ctx, modal_op, true);
    ig_layout_solve(ctx, win);
    ig_node_t m_disp = nth_child(ctx, ie_modal, 0u);
    ig_node_t m_inp  = nth_child(ctx, ie_modal, 1u);
    ig_focus_set(ctx, ie_modal); /* also tests root focus redirect! */
    CHECK(ig_node_eq(ig_focus_get(ctx), m_disp), "focusing IG_INLINE_EDIT root redirects to display node");
    ig_input_key(ctx, win, IG_KEY_F2, 0u, true, 1200u);
    CHECK(ig_node_eq(ig_focus_get(ctx), m_inp), "F2 inside IG_MODAL enters inline edit mode");
    ig_input_text(ctx, win, "Discard Me", 1210u);
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 1220u);
    CHECK(ig_get(ctx, modal_op) == true,
          "CRITICAL: Esc during inline edit inside IG_MODAL does NOT close enclosing modal");
    CHECK(strcmp(ig_get(ctx, modal_val), "Modal Card") == 0 && mlog.cancel_count == 1,
          "Esc inside modal reverts inline edit and fires on_cancel");
    CHECK(ig_node_eq(ig_focus_get(ctx), m_disp),
          "Esc inside modal restores focus to inline edit display node");

    /* Second Esc (now NOT editing) closes IG_MODAL cleanly */
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 1250u);
    CHECK(ig_get(ctx, modal_op) == false,
          "second Esc after exiting inline edit dismisses enclosing IG_MODAL cleanly");

    /* Scope disposal inside on_commit and on_cancel (0 ASan UAF) */
    {
        ig_scope_t sc1 = ig_scope_create(ctx, ig_scope_current(ctx));
        ie_uaf_ud_t u1 = { .scope = sc1, .commits = 0, .cancels = 0 };
        ig_node_t n1 = IG_NODE_NULL;
        ig_scope_push(ctx, sc1);
        MOUNT(ctx, ig_win_root(ctx, win)) {
            n1 = INLINE_EDIT(.initial_text = "Alpha", .on_commit = on_ie_uaf_commit, .ud = &u1);
        }
        ig_scope_pop(ctx);
        ig_layout_solve(ctx, win);
        ig_focus_set(ctx, n1);
        ig_input_key(ctx, win, IG_KEY_F2, 0u, true, 1300u);
        ig_input_text(ctx, win, "Beta", 1310u);
        ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 1320u);
        CHECK(u1.commits == 1 && !ig_node_is_alive(ctx, n1),
              "scope disposal inside IG_INLINE_EDIT on_commit cleanly unmounts with 0 ASan UAF");

        ig_scope_t sc2 = ig_scope_create(ctx, ig_scope_current(ctx));
        ie_uaf_ud_t u2 = { .scope = sc2, .commits = 0, .cancels = 0 };
        ig_node_t n2 = IG_NODE_NULL;
        ig_scope_push(ctx, sc2);
        MOUNT(ctx, ig_win_root(ctx, win)) {
            n2 = INLINE_EDIT(.initial_text = "Gamma", .on_cancel = on_ie_uaf_cancel, .ud = &u2);
        }
        ig_scope_pop(ctx);
        ig_layout_solve(ctx, win);
        ig_focus_set(ctx, n2);
        ig_input_key(ctx, win, IG_KEY_F2, 0u, true, 1350u);
        ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 1360u);
        CHECK(u2.cancels == 1 && !ig_node_is_alive(ctx, n2),
              "scope disposal inside IG_INLINE_EDIT on_cancel cleanly unmounts with 0 ASan UAF");
    }

    ig_ctx_destroy(ctx);
}

/* ── 4. 10 px Base Font WCAG Audit (Dark & Light) for IG_LIST_ITEM & IG_INLINE_EDIT ── */

static void noop_click(ig_ev_t *ev, void *ud) { (void)ev; (void)ud; }

static void test_small_font_10px_wcag_audit(void) {
    for (uint32_t ti = 0u; ti < 2u; ti++) {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_theme_set_dark(ctx, ti == 0u);
        ig_theme_set_base_font(ctx, 10.0f);
        ig_theme_commit_pending(ctx);
        ig_win_t win = ig_win_create(ctx, "10px WCAG", 480.0f, 360.0f, 1.0f);

        ig_sig_str_t s = ig_tsig_str(ctx, "Sprint Board");
        ig_node_t li_norm = IG_NODE_NULL;
        ig_node_t li_comp = IG_NODE_NULL;
        ig_node_t ie_node = IG_NODE_NULL;

        MOUNT(ctx, ig_win_root(ctx, win)) {
            COL(.pad = pad_rem(1.0f), .gap = rem(0.5f), .w = pct(100.0f)) {
                li_norm = LIST_ITEM(.leading_icon = IG_ICON_PLAY, .title = "Standard List Item",
                                    .subtitle = "Secondary line", .meta = "12:00", .on_click = noop_click);
                li_comp = LIST_ITEM(.leading_icon = IG_ICON_CHECK, .title = "Compact List Item",
                                    .meta = "Now", .compact = true, .on_click = noop_click);
                ie_node = INLINE_EDIT(.value_sig = s.sig, .a11y_label = "Board name");
            }
        }

        /* Audit display mode at 10px font */
        ig_layout_solve(ctx, win);
        CHECK(ig_node_rect(ctx, li_norm).h >= 24.0f, "10px standard IG_LIST_ITEM height >= 24px");
        CHECK(ig_node_rect(ctx, li_comp).h >= 24.0f, "10px compact IG_LIST_ITEM height >= 24px");
        CHECK(ig_node_rect(ctx, nth_child(ctx, ie_node, 0u)).h >= 24.0f,
              "10px IG_INLINE_EDIT display target height >= 24px");

        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        bool ok = ig_audit_window(ctx, win, &rep);
        if (!ok || rep.count > 0u) {
            for (uint32_t i = 0u; i < rep.count; i++) {
                fprintf(stderr, "  10px display audit[t=%u,%u]: %s — %s\n",
                        ti, i, ig_audit_code_name(rep.issues[i].code), rep.issues[i].detail);
            }
        }
        CHECK(ok && rep.count == 0u, "10px font display-mode audit passes with 0 issues");
        ig_audit_report_free(&rep);

        /* Also audit edit mode at 10px font! */
        ig_focus_set(ctx, ie_node);
        ig_input_key(ctx, win, IG_KEY_F2, 0u, true, 10u);
        ig_layout_solve(ctx, win);
        CHECK(ig_node_rect(ctx, nth_child(ctx, ie_node, 1u)).h >= 24.0f,
              "10px IG_INLINE_EDIT edit-mode input height >= 24px");

        ig_audit_report_init(&rep, ig_alloc_default());
        ok = ig_audit_window(ctx, win, &rep);
        if (!ok || rep.count > 0u) {
            for (uint32_t i = 0u; i < rep.count; i++) {
                fprintf(stderr, "  10px edit audit[t=%u,%u]: %s — %s\n",
                        ti, i, ig_audit_code_name(rep.issues[i].code), rep.issues[i].detail);
            }
        }
        CHECK(ok && rep.count == 0u, "10px font edit-mode audit passes with 0 issues");
        ig_audit_report_free(&rep);

        ig_ctx_destroy(ctx);
    }
}

/* ── 5. Adversarial Regressions (All 5 Reviewer Findings) ── */

typedef struct {
    int       rc_hits;
    ig_node_t trail_btn;
} rc_guard_ud_t;

static void on_rc_guard_cb(ig_ev_t *ev, void *ud) {
    (void)ev;
    rc_guard_ud_t *r = (rc_guard_ud_t *)ud;
    r->rc_hits++;
}

static void mount_rc_trail(ig_ctx_t *ctx, void *ud) {
    rc_guard_ud_t *r = (rc_guard_ud_t *)ud;
    MOUNT(ctx, ig_builder_parent(ctx)) {
        r->trail_btn = ICON_BUTTON(
            .icon       = IG_ICON_CLOSE,
            .a11y_label = "Delete item",
            .variant    = IG_BTN_GHOST,
            .on_click   = noop_click
        );
    }
}

static void test_reg_uaf_ovl_and_rightclick(void) {
    /* Reg 1: ASan Heap-UAF in ig_ie_disabled_effect when on_cancel disposes scope mid-edit */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "Reg1 UAF", 480.0f, 320.0f, 1.0f);
        ig_sig_bool_t dis = ig_tsig_bool(ctx, false);
        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
        ie_uaf_ud_t u = { .scope = sc, .commits = 0, .cancels = 0 };
        ig_node_t ie  = IG_NODE_NULL;

        ig_scope_push(ctx, sc);
        MOUNT(ctx, ig_win_root(ctx, win)) {
            ie = INLINE_EDIT(.initial_text = "Live Item", .disabled_sig = dis.sig,
                             .on_cancel = on_ie_uaf_cancel, .ud = &u);
        }
        ig_scope_pop(ctx);
        ig_layout_solve(ctx, win);
        ig_focus_set(ctx, ie);
        ig_input_key(ctx, win, IG_KEY_F2, 0u, true, 10u);
        ig_set(ctx, dis, true); /* cancels edit -> on_cancel disposes sc -> 0 Heap-UAF! */
        CHECK(u.cancels == 1 && !ig_node_is_alive(ctx, ie),
              "Reg1: disabled_sig mid-edit with scope-disposing on_cancel completes with 0 Heap-UAF");
        ig_ctx_destroy(ctx);
    }

    /* Reg 2: ig_node_destroy & ig_win_destroy mid-edit MUST NOT leak IG_OVL_SELECT */
    {
        ig_ctx_t *ctx  = ig_ctx_create();
        ig_win_t  win1 = ig_win_create(ctx, "Win1", 560.0f, 400.0f, 1.0f);
        ig_win_t  win2 = ig_win_create(ctx, "Win2", 400.0f, 300.0f, 1.0f);
        ig_sig_bool_t mop = ig_tsig_bool(ctx, false);
        ig_node_t ie1 = IG_NODE_NULL;
        ig_node_t ie2 = IG_NODE_NULL;

        MOUNT(ctx, ig_win_root(ctx, win1)) {
            COL(.pad = pad_rem(1.0f), .gap = rem(0.5f), .w = pct(100.0f)) {
                ie1 = INLINE_EDIT(.initial_text = "Destroy Me", .a11y_label = "Win1 item");
            }
            MODAL(.title = "Modal Check", .open = mop.sig) {
                BUTTON(.label = "Inside Modal");
            }
        }
        MOUNT(ctx, ig_win_root(ctx, win2)) {
            COL(.pad = pad_rem(1.0f), .w = pct(100.0f)) {
                ie2 = INLINE_EDIT(.initial_text = "Win2 Item", .a11y_label = "Win2 item");
            }
        }
        ig_layout_solve(ctx, win1);
        ig_layout_solve(ctx, win2);

        /* 2a: ig_node_destroy(ctx, ie1) mid-edit */
        ig_focus_set(ctx, ie1);
        ig_input_key(ctx, win1, IG_KEY_F2, 0u, true, 10u);
        ig_node_destroy(ctx, ie1);
        ig_set(ctx, mop, true);
        ig_layout_solve(ctx, win1);
        ig_input_key(ctx, win1, IG_KEY_ESCAPE, 0u, true, 20u);
        CHECK(ig_get(ctx, mop) == false,
              "Reg2a: ig_node_destroy mid-edit releases IG_OVL_SELECT so Modal Esc still works");

        /* 2b: ig_win_destroy(ctx, win2) mid-edit */
        ig_focus_set(ctx, ie2);
        ig_input_key(ctx, win2, IG_KEY_F2, 0u, true, 30u);
        ig_win_destroy(ctx, win2);
        ig_set(ctx, mop, true);
        ig_layout_solve(ctx, win1);
        ig_input_key(ctx, win1, IG_KEY_ESCAPE, 0u, true, 40u);
        CHECK(ig_get(ctx, mop) == false,
              "Reg2b: ig_win_destroy mid-edit releases IG_OVL_SELECT so Modal Esc on win1 still works");
        ig_ctx_destroy(ctx);
    }

    /* Reg 3: Right-click nested child isolation & disabled .menu_items guard */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "Reg3 RightClick", 480.0f, 320.0f, 1.0f);
        ig_sig_bool_t dis_rc = ig_tsig_bool(ctx, false);
        ig_sig_bool_t dis_m  = ig_tsig_bool(ctx, false);
        rc_guard_ud_t rc1 = { 0, IG_NODE_NULL };
        rc_guard_ud_t rc2 = { 0, IG_NODE_NULL };
        ig_node_t row_rc = IG_NODE_NULL;
        ig_node_t row_m  = IG_NODE_NULL;
        static const ig_menu_item_t k_m[1] = { { .label = "Action" } };

        MOUNT(ctx, ig_win_root(ctx, win)) {
            COL(.pad = pad_rem(1.0f), .gap = rem(0.5f), .w = pct(100.0f)) {
                row_rc = LIST_ITEM(.title = "Right Click Callback Row", .mount_trailing = mount_rc_trail,
                                   .on_right_click = on_rc_guard_cb, .disabled_sig = dis_rc.sig, .ud = &rc1);
                row_m = LIST_ITEM(.title = "Menu Items Row", .mount_trailing = mount_rc_trail,
                                  .menu_items = k_m, .menu_count = 1u, .disabled_sig = dis_m.sig, .ud = &rc2);
            }
        }
        ig_layout_solve(ctx, win);

        /* Right-clicking nested trailing button must NOT trigger row on_right_click or row menu_items */
        ig_rect_t tb1 = ig_node_rect(ctx, rc1.trail_btn);
        ig_rect_t tb2 = ig_node_rect(ctx, rc2.trail_btn);
        (void)ig_input_context_menu(ctx, win, tb1.x + tb1.w * 0.5f, tb1.y + tb1.h * 0.5f, 0u, 10u);
        CHECK(rc1.rc_hits == 0, "Reg3a: right-clicking trailing button does not fire row on_right_click");
        (void)ig_input_context_menu(ctx, win, tb2.x + tb2.w * 0.5f, tb2.y + tb2.h * 0.5f, 0u, 20u);
        ig_context_menu_t *cm = ig_win_menu(ctx, win);
        CHECK(!cm || !ig_context_menu_is_open(cm),
              "Reg3b: right-clicking trailing button does not open row menu_items");

        /* Disabled row must NOT open menu_items or fire on_right_click */
        ig_set(ctx, dis_rc, true);
        ig_set(ctx, dis_m,  true);
        ig_rect_t r_rc = ig_node_rect(ctx, row_rc);
        ig_rect_t r_m  = ig_node_rect(ctx, row_m);
        (void)ig_input_context_menu(ctx, win, r_rc.x + 20.0f, r_rc.y + r_rc.h * 0.5f, 0u, 30u);
        CHECK(rc1.rc_hits == 0, "Reg3c: disabled row blocks on_right_click");
        (void)ig_input_context_menu(ctx, win, r_m.x + 20.0f, r_m.y + r_m.h * 0.5f, 0u, 40u);
        CHECK(!cm || !ig_context_menu_is_open(cm),
              "Reg3d: disabled row blocks menu_items context menu");

        /* Re-enabling restores normal right-click behavior */
        ig_set(ctx, dis_rc, false);
        ig_set(ctx, dis_m,  false);
        (void)ig_input_context_menu(ctx, win, r_rc.x + 20.0f, r_rc.y + r_rc.h * 0.5f, 0u, 50u);
        CHECK(rc1.rc_hits == 1, "Reg3e: re-enabled row fires on_right_click cleanly");
        (void)ig_input_context_menu(ctx, win, r_m.x + 20.0f, r_m.y + r_m.h * 0.5f, 0u, 60u);
        CHECK(cm && ig_context_menu_is_open(cm), "Reg3f: re-enabled row opens menu_items cleanly");
        if (cm) ig_context_menu_close(cm);

        ig_ctx_destroy(ctx);
    }
}

static void test_reg_narrow_stress_and_mid_edit_sig(void) {
    /* Reg 4: Narrow 240px --stress-text meta_sig & 22px font INLINE_EDIT zero CHILD_OVERFLOW_X */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_theme_set_base_font(ctx, 22.0f);
        ig_theme_commit_pending(ctx);
        ig_win_t win = ig_win_create(ctx, "Reg4 Narrow22px", 320.0f, 400.0f, 1.0f);

        char long_meta[96];
        for (int i = 0; i < 80; i++) long_meta[i] = (char)('0' + (i % 10));
        long_meta[80] = '\0';
        ig_sig_str_t meta_s = ig_tsig_str(ctx, long_meta);
        ig_sig_str_t ie_s   = ig_tsig_str(ctx, "Editable Title Inside Narrow Row");
        rc_guard_ud_t ru = { 0, IG_NODE_NULL };
        ig_node_t box240 = IG_NODE_NULL;
        ig_node_t ie22   = IG_NODE_NULL;

        MOUNT(ctx, ig_win_root(ctx, win)) {
            BOX(.layout = { .dir = IG_DIR_COL, .w = px(240.0f), /* ig-lint-ok: 240px stress test */
                            .pad = pad_rem(0.35f), .gap = rem(0.4f) }) {
                box240 = ig_builder_parent(ctx);
                (void)LIST_ITEM(
                    .leading_icon   = IG_ICON_PLAY,
                    .title          = "Track With Hostile Meta",
                    .meta_sig       = meta_s.sig,
                    .mount_trailing = mount_rc_trail,
                    .ud             = &ru
                );
                ROW(.gap = rem(0.35f), .align_y = IG_CENTER, .w = pct(100.0f)) {
                    ICON(IG_ICON_FILE, .size_rem = 1.0f, .fg_tok = IG_TOK_FG_SECONDARY);
                    ie22 = INLINE_EDIT(
                        .value_sig  = ie_s.sig,
                        .a11y_label = "Narrow 22px rename",
                        .w          = grow(1.0f)
                    );
                    ICON_BUTTON(.icon = IG_ICON_CHECK, .a11y_label = "Apply", .variant = IG_BTN_GHOST);
                }
            }
        }
        ig_layout_solve(ctx, win);
        ig_focus_set(ctx, ie22);
        ig_input_key(ctx, win, IG_KEY_F2, 0u, true, 10u);
        ig_layout_solve(ctx, win);

        ig_rect_t b240 = ig_node_rect(ctx, box240);
        ig_rect_t tb   = ig_node_rect(ctx, ru.trail_btn);
        CHECK(tb.x + tb.w <= b240.x + b240.w + 0.5f,
              "Reg4a: 80-char meta_sig ellipsizes and keeps trailing button inside 240px container");

        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep);
        uint32_t overflow_x = 0u;
        for (uint32_t i = 0u; i < rep.count; i++) {
            if (rep.issues[i].code == IG_AUDIT_CHILD_OVERFLOW_X) {
                overflow_x++;
                fprintf(stderr, "  Reg4 overflow_x: %s\n", rep.issues[i].detail);
            }
        }
        CHECK(overflow_x == 0u,
              "Reg4b: 240px narrow 22px [ICON | INLINE_EDIT(edit) | BTN] + 80-char meta_sig has 0 CHILD_OVERFLOW_X");
        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }

    /* Reg 5: External .value_sig mutations during edit mode preserved on cancel / unchanged / empty reject */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "Reg5 MidEditSig", 480.0f, 320.0f, 1.0f);
        ig_sig_str_t vs = ig_tsig_str(ctx, "Initial");
        ie_log_t log = {0};
        ig_node_t ie = IG_NODE_NULL;

        MOUNT(ctx, ig_win_root(ctx, win)) {
            COL(.pad = pad_rem(1.0f), .w = pct(100.0f)) {
                ie = INLINE_EDIT(.value_sig = vs.sig, .a11y_label = "Synced Name",
                                 .on_commit = on_ie_commit, .on_cancel = on_ie_cancel, .ud = &log);
            }
        }
        ig_layout_solve(ctx, win);
        ig_node_t disp_txt = nth_child(ctx, nth_child(ctx, ie, 0u), 0u);

        /* 5a: Esc cancel preserves external update */
        ig_focus_set(ctx, ie);
        ig_input_key(ctx, win, IG_KEY_F2, 0u, true, 10u);
        ig_set(ctx, vs, "Server Synced");
        ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 20u);
        CHECK(strcmp(ig_get(ctx, vs), "Server Synced") == 0 &&
              strcmp(ig_node_get_text(ctx, disp_txt), "Server Synced") == 0,
              "Reg5a: Esc cancel preserves mid-edit external value_sig update");

        /* 5b: Unchanged Enter commit preserves external update without clobbering or firing on_commit */
        ig_input_key(ctx, win, IG_KEY_F2, 0u, true, 30u);
        ig_set(ctx, vs, "Live Update 2");
        ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 40u);
        CHECK(strcmp(ig_get(ctx, vs), "Live Update 2") == 0 &&
              strcmp(ig_node_get_text(ctx, disp_txt), "Live Update 2") == 0 &&
              log.commit_count == 0,
              "Reg5b: unchanged Enter commit preserves external value_sig update with 0 clobber");

        /* 5c: Rejected empty commit preserves external update */
        ig_input_key(ctx, win, IG_KEY_F2, 0u, true, 50u);
        ig_set(ctx, vs, "Live Update 3");
        ig_input_text(ctx, win, "   ", 55u);
        ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 60u);
        CHECK(strcmp(ig_get(ctx, vs), "Live Update 3") == 0 &&
              strcmp(ig_node_get_text(ctx, disp_txt), "Live Update 3") == 0 &&
              log.commit_count == 0,
              "Reg5c: rejected empty commit preserves external value_sig update");

        ig_ctx_destroy(ctx);
    }
}

int main(void) {
    test_list_item_narrow_ellipsis_and_slots();
    test_list_item_selection_hover_menu_and_uaf();
    test_inline_edit_interactions_and_modal_esc();
    test_small_font_10px_wcag_audit();
    test_reg_uaf_ovl_and_rightclick();
    test_reg_narrow_stress_and_mid_edit_sig();

    printf("test_v5_m2_listitem: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
