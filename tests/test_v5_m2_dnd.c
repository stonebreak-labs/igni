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
    for (uint32_t i = 0u; i < idx && !ig_node_is_null(c); i++) c = ig_node_next_sibling(ctx, c);
    return c;
}

static bool rect_inside(ig_rect_t inner, ig_rect_t outer) {
    return inner.x >= outer.x - 0.5f && inner.y >= outer.y - 0.5f &&
           inner.x + inner.w <= outer.x + outer.w + 0.5f &&
           inner.y + inner.h <= outer.y + outer.h + 0.5f;
}

static void tick_ms(ig_ctx_t *ctx, float ms) {
    float rem = ms * 0.001f;
    while (rem > 1e-4f) {
        float step = rem > 0.04f ? 0.04f : rem;
        (void)ig_anim_tick(ctx, step);
        rem -= step;
    }
}

static ig_node_t find_ghost_in_portal(const ig_ctx_t *ctx, ig_node_t portal_root) {
    for (ig_node_t c = ig_node_first_child(ctx, portal_root);
         !ig_node_is_null(c); c = ig_node_next_sibling(ctx, c)) {
        const ig_style_t *st = ig_node_get_style(ctx, c);
        if (st && st->z_index == 900 && st->pointer_events == IG_PE_NONE) return c;
    }
    return IG_NODE_NULL;
}

static uint32_t count_render_cmds_in_subtree(const ig_ctx_t *ctx, const ig_render_plan_t *plan,
                                             ig_node_t root) {
    uint32_t hits = 0u;
    if (!ctx || !plan || ig_node_is_null(root)) return 0u;
    for (uint32_t i = 0u; i < plan->cmd_count; i++) {
        ig_node_t cur = plan->cmds[i].node;
        while (!ig_node_is_null(cur)) {
            if (ig_node_eq(cur, root)) { hits++; break; }
            cur = ig_node_parent(ctx, cur);
        }
    }
    return hits;
}

static bool audit_zero(ig_ctx_t *ctx, ig_win_t win, const char *tag) {
    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    bool ok = ig_audit_window(ctx, win, &rep);
    if (!ok || rep.count > 0u) {
        for (uint32_t i = 0u; i < rep.count; i++) {
            fprintf(stderr, "  [%s] audit[%u]: %s — %s\n",
                    tag, i, ig_audit_code_name(rep.issues[i].code), rep.issues[i].detail);
        }
    }
    bool clean = ok && rep.count == 0u;
    ig_audit_report_free(&rep);
    return clean;
}

/* ── 1. Legacy String-Array IG_DND_LIST Backward Compatibility & Zero-Layout Drag ── */

typedef struct {
    int      calls;
    uint32_t last_from;
    uint32_t last_to;
} legacy_cb_t;

static void on_legacy_reorder(ig_ctx_t *ctx, uint32_t from_idx, uint32_t to_idx, void *ud) {
    (void)ctx;
    legacy_cb_t *c = (legacy_cb_t *)ud;
    c->calls++;
    c->last_from = from_idx;
    c->last_to   = to_idx;
}

static void test_legacy_string_dnd_compat(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "Legacy DnD", 640.0f, 420.0f, 1.0f);
    const char *items[4] = { "Alpha", "Beta", "Gamma", "Delta" };
    ig_sig_i32_t order_sig = ig_tsig_i32(ctx, 0);
    legacy_cb_t  cb = { 0, 99u, 99u };
    ig_node_t    dnd = IG_NODE_NULL;

    MOUNT(ctx, ig_win_root(ctx, win)) {
        COL(.pad = pad_rem(1.0f), .w = pct(100.0f)) {
            dnd = IG_DND_LIST(&(ig_dnd_list_t){
                .items      = items,
                .count      = 4u,
                .order_sig  = order_sig.sig,
                .on_reorder = on_legacy_reorder,
                .a11y_label = "Legacy Queue",
                .ud         = &cb,
            });
        }
    }

    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    ig_layout_solve(ctx, win);
    ig_render_plan_compile(ctx, win, &plan, true);
    CHECK(audit_zero(ctx, win, "legacy_idle"), "legacy IG_DND_LIST passes audit at rest");
    {
        ig_node_t lg = find_ghost_in_portal(ctx, ig_win_root(ctx, win));
        const ig_style_t *lgst = ig_node_get_style(ctx, lg);
        CHECK(!ig_node_is_null(lg) && lgst && lgst->opacity == 0.0f &&
              lgst->pointer_events == IG_PE_NONE &&
              count_render_cmds_in_subtree(ctx, &plan, lg) == 0u,
              "legacy IG_DND_LIST ghost has opacity == 0.0f, IG_PE_NONE, and 0 rendered commands on mount");
    }

    uint64_t lp0 = ig_layout_pass_count(ctx);
    ig_node_t r0 = nth_child(ctx, dnd, 0u);
    ig_node_t r2 = nth_child(ctx, dnd, 2u);
    ig_rect_t b0 = ig_node_rect(ctx, r0);
    ig_rect_t b2 = ig_node_rect(ctx, r2);

    ig_input_pointer_down(ctx, win, b0.x + 24.0f, b0.y + b0.h * 0.5f, IG_MOUSE_LEFT, 10u);
    ig_input_pointer_move(ctx, win, b0.x + 24.0f, b0.y + b0.h * 0.5f + 10.0f, 20u);
    ig_layout_solve(ctx, win);
    ig_input_pointer_move(ctx, win, b2.x + 24.0f, b2.y + b2.h * 0.5f, 30u);
    ig_layout_solve(ctx, win);
    ig_render_plan_compile(ctx, win, &plan, false);
    CHECK(ig_layout_pass_count(ctx) == lp0, "legacy IG_DND_LIST drag executes with layout_passes_delta == 0");

    ig_input_pointer_up(ctx, win, b2.x + 24.0f, b2.y + b2.h * 0.5f, IG_MOUSE_LEFT, 40u);
    CHECK(cb.calls == 1 && cb.last_from == 0u && cb.last_to == 2u &&
          ig_sig_get_i32(ctx, order_sig.sig) == 1 &&
          strcmp(items[0], "Beta") == 0 && strcmp(items[2], "Alpha") == 0,
          "legacy IG_DND_LIST pointer drag reorders in-place, bumps order_sig, fires on_reorder");

    /* Alt+Up on slot 2 moves Alpha back to slot 1 and preserves focus on slot 1 */
    ig_focus_set(ctx, r2);
    ig_input_key(ctx, win, IG_KEY_UP, IG_MOD_ALT, true, 50u);
    CHECK(cb.calls == 2 && cb.last_from == 2u && cb.last_to == 1u &&
          strcmp(items[1], "Alpha") == 0 &&
          ig_node_eq(ig_focus_get(ctx), nth_child(ctx, dnd, 1u)),
          "legacy IG_DND_LIST Alt+Up moves item up and preserves focus");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

/* ── 2. Custom 64-Bit Keyed Variable-Height Cards, Child Button, Zero-Layout & Portal Containment ── */

typedef struct {
    uint64_t    key;
    float       height_rem; /* 3.0rem = 48px, 5.25rem = 84px at 16px base font */
    const char *label;
} custom_card_t;

typedef struct {
    custom_card_t items[4];
    uint32_t      count;
    ig_sig_i32_t  ver_sig;
    int           mount_count;
    int           action_clicks;
    uint64_t      last_action_key;
    int           move_calls;
    uint32_t      last_from;
    uint32_t      last_to;
    ig_node_t     action_btns[4];
    ig_node_t     handles[4];
    ig_sig_t      idx_sigs[4];
    bool          attach_handle;
    ig_scope_t    dispose_on_move_scope;
} custom_dnd_app_t;

static uint32_t custom_count_fn(void *ud) {
    return ((custom_dnd_app_t *)ud)->count;
}

static uint64_t custom_key_fn(uint32_t idx, void *ud) {
    custom_dnd_app_t *app = (custom_dnd_app_t *)ud;
    return idx < app->count ? app->items[idx].key : 0u;
}

static const char *custom_label_fn(uint32_t idx, void *ud) {
    custom_dnd_app_t *app = (custom_dnd_app_t *)ud;
    return idx < app->count ? app->items[idx].label : "Item";
}

typedef struct {
    custom_dnd_app_t *app;
    uint64_t          key;
} card_btn_ud_t;

static void on_card_action_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    card_btn_ud_t *bu = (card_btn_ud_t *)ud;
    bu->app->action_clicks++;
    bu->app->last_action_key = bu->key;
}

static void mount_custom_card(ig_ctx_t *ctx, uint64_t key, ig_sig_t index_sig,
                              ig_node_t drag_handle, void *ud) {
    custom_dnd_app_t *app = (custom_dnd_app_t *)ud;
    app->mount_count++;
    uint32_t slot = (uint32_t)ig_sig_get_i32(ctx, index_sig);
    float h_rem = (slot < app->count) ? app->items[slot].height_rem : 3.0f;
    const char *lbl = (slot < app->count) ? app->items[slot].label : "Card";
    uint32_t kslot = (uint32_t)(key - 1001u);

    ig_node_t card = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.4f),
                    .pad = ig_pad_xy_rem(0.5f, 0.35f), .w = ig_pct(100.0f), .h = ig_rem(h_rem) },
        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.50f, .inner_rim = 0.14f },
    });
    IG_MOUNT(ctx, card) {
        if (app->attach_handle) {
            ig_node_append(ctx, card, drag_handle);
            if (kslot < 4u) app->handles[kslot] = drag_handle;
        }
        IG_BOX(&(ig_box_t){ .layout = { .w = ig_grow(1.0f), .min_w = ig_px(0.0f) } }) {
            IG_TEXT(lbl, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
            });
        }
        char albl[48];
        snprintf(albl, sizeof(albl), "Pin card %llu", (unsigned long long)key);
        card_btn_ud_t *bu = (card_btn_ud_t *)ig_scope_alloc(ctx, sizeof(card_btn_ud_t));
        if (bu) { bu->app = app; bu->key = key; }
        ig_node_t act = IG_ICON_BUTTON(&(ig_icon_btn_t){
            .icon       = IG_ICON_PLUS,
            .variant    = IG_BTN_GHOST,
            .a11y_label = albl,
            .on_click   = on_card_action_click,
            .ud         = bu,
        });
        if (kslot < 4u) {
            app->action_btns[kslot] = act;
            app->idx_sigs[kslot]    = index_sig;
        }
    }
}

static void on_custom_move_item(ig_ctx_t *ctx, uint32_t from_idx, uint32_t to_idx, void *ud) {
    custom_dnd_app_t *app = (custom_dnd_app_t *)ud;
    app->move_calls++;
    app->last_from = from_idx;
    app->last_to   = to_idx;
    if (!ig_scope_is_null(app->dispose_on_move_scope)) {
        ig_scope_t sc = app->dispose_on_move_scope;
        app->dispose_on_move_scope = IG_SCOPE_NULL;
        ig_scope_dispose(ctx, sc);
        return;
    }
    if (from_idx < app->count && to_idx < app->count && from_idx != to_idx) {
        custom_card_t moved = app->items[from_idx];
        if (from_idx < to_idx) {
            memmove(&app->items[from_idx], &app->items[from_idx + 1u],
                    (size_t)(to_idx - from_idx) * sizeof(custom_card_t));
        } else {
            memmove(&app->items[to_idx + 1u], &app->items[to_idx],
                    (size_t)(from_idx - to_idx) * sizeof(custom_card_t));
        }
        app->items[to_idx] = moved;
        ig_set(ctx, app->ver_sig, ig_get(ctx, app->ver_sig) + 1);
    }
}

static const char *make_stress_label_300(char *buf, size_t cap) {
    const char *p = "Tokyo-Shibuya-Hyperlong-Unbroken-Stress-Token-300-Chars-";
    size_t pos = 0u, plen = strlen(p);
    while (pos + 1u < cap && pos < 305u) {
        size_t chunk = cap - 1u - pos;
        if (chunk > plen) chunk = plen;
        memcpy(buf + pos, p, chunk);
        pos += chunk;
    }
    buf[pos] = '\0';
    return buf;
}

static void test_custom_variable_height_portal_and_cancel(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_theme_set_base_font(ctx, 16.0f); /* 1rem == 16px: 3rem == 48px, 5.25rem == 84px, 0.5rem == 8px */
    ig_theme_commit_pending(ctx);
    ig_win_t win = ig_win_create(ctx, "Custom DnD", 800.0f, 600.0f, 1.0f);

    char stress_lbl[320];
    make_stress_label_300(stress_lbl, sizeof(stress_lbl));

    custom_dnd_app_t app;
    memset(&app, 0, sizeof(app));
    app.count = 4u;
    app.items[0] = (custom_card_t){ 1001u, 3.00f, stress_lbl };       /* 48px */
    app.items[1] = (custom_card_t){ 1002u, 5.25f, "London GMT+0" };   /* 84px */
    app.items[2] = (custom_card_t){ 1003u, 3.00f, "New York EST" };   /* 48px */
    app.items[3] = (custom_card_t){ 1004u, 5.25f, "Sydney AEDT" };    /* 84px */
    app.ver_sig       = ig_tsig_i32(ctx, 0);
    app.attach_handle = false;

    ig_node_t stage = IG_NODE_NULL;
    ig_node_t dnd   = IG_NODE_NULL;

    MOUNT(ctx, ig_win_root(ctx, win)) {
        BOX(.layout = { .dir = IG_DIR_COL, .pad = ig_pad_trbl_rem(3.0f, 0.0f, 0.0f, 6.0f),
                        .w = pct(100.0f), .h = pct(100.0f) }) {
            /* Enclosing 320x400 (20rem x 25rem @ 16px) portal_root stage */
            stage = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(0.5f),
                            .w = ig_rem(20.0f), .h = ig_rem(25.0f),
                            .clip_overflow = true, .portal_root = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
                .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Portal Stage",
            });
            IG_INTO(stage) {
                dnd = IG_DND_LIST(&(ig_dnd_list_t){
                    .list_sig     = app.ver_sig.sig,
                    .gap          = ig_rem(0.5f), /* 8px */
                    .count_fn     = custom_count_fn,
                    .key_fn       = custom_key_fn,
                    .label_fn     = custom_label_fn,
                    .mount_row    = mount_custom_card,
                    .on_move_item = on_custom_move_item,
                    .a11y_label   = "World Clocks",
                    .ud           = &app,
                });
            }
        }
    }

    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    ig_layout_solve(ctx, win);
    ig_render_plan_compile(ctx, win, &plan, true);

    ig_rect_t sr = ig_node_rect(ctx, stage);
    CHECK(fabsf(sr.w - 320.0f) < 0.5f && fabsf(sr.h - 400.0f) < 0.5f && ig_node_is_portal_root(ctx, stage),
          "enclosing 320x400 portal_root stage solved cleanly");
    CHECK(app.mount_count == 4 && audit_zero(ctx, win, "custom_idle"),
          "4 variable-height custom cards mounted and pass audit at rest");

    ig_node_t ghost = find_ghost_in_portal(ctx, stage);
    {
        const ig_style_t *gst0 = ig_node_get_style(ctx, ghost);
        CHECK(!ig_node_is_null(ghost) && gst0 && gst0->opacity == 0.0f &&
              gst0->pointer_events == IG_PE_NONE &&
              count_render_cmds_in_subtree(ctx, &plan, ghost) == 0u,
              "custom IG_DND_LIST ghost has opacity == 0.0f, IG_PE_NONE, and 0 rendered quads/text on mount");
    }

    ig_node_t row0 = nth_child(ctx, dnd, 0u);
    ig_node_t row1 = nth_child(ctx, dnd, 1u);
    ig_node_t row2 = nth_child(ctx, dnd, 2u);
    ig_node_t row3 = nth_child(ctx, dnd, 3u);
    ig_rect_t r0 = ig_node_rect(ctx, row0);
    ig_rect_t r1 = ig_node_rect(ctx, row1);
    ig_rect_t r2 = ig_node_rect(ctx, row2);
    ig_rect_t r3 = ig_node_rect(ctx, row3);
    CHECK(fabsf(r0.h - 48.0f) < 0.5f && fabsf(r1.h - 84.0f) < 0.5f &&
          fabsf(r2.h - 48.0f) < 0.5f && fabsf(r3.h - 84.0f) < 0.5f,
          "custom rows preserve exact 48px and 84px variable card heights");

    /* 2a. Clicking child IG_ICON_BUTTON fires child button WITHOUT starting a drag */
    ig_rect_t br = ig_node_rect(ctx, app.action_btns[0]);
    ig_input_pointer_down(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, IG_MOUSE_LEFT, 10u);
    ig_input_pointer_move(ctx, win, br.x + br.w * 0.5f + 5.0f, br.y + br.h * 0.5f, 15u);
    CHECK(!ig_is_dragging(ctx), "dragging slightly on child IG_ICON_BUTTON never initiates row drag");
    ig_input_pointer_up(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, IG_MOUSE_LEFT, 20u);
    CHECK(app.action_clicks == 1 && app.last_action_key == 1001u && app.move_calls == 0,
          "child IG_ICON_BUTTON click fires child callback with 0 DnD reorder calls");

    /* 2b. Drag row 0 (48px + 8px gap = 56px pitch) across rows 1..3 and extreme corner (-50, 999) */
    CHECK(!ig_node_is_null(ghost), "floating drag-preview pill is mounted inside enclosing portal_root");

    float grab_x = r0.x + 20.0f;
    float grab_y = r0.y + r0.h * 0.5f;
    /* Move cursor onto row 0 first (settles lazy tooltip service), then measure zero-layout drag */
    ig_input_pointer_move(ctx, win, grab_x, grab_y, 25u);
    ig_layout_solve(ctx, win);
    uint64_t lp0 = ig_layout_pass_count(ctx);
    ig_input_pointer_down(ctx, win, grab_x, grab_y, IG_MOUSE_LEFT, 30u);
    ig_input_pointer_move(ctx, win, grab_x, r1.y + r1.h * 0.5f, 40u);
    ig_layout_solve(ctx, win);
    ig_input_pointer_move(ctx, win, grab_x, r3.y + r3.h * 0.5f, 50u);
    ig_layout_solve(ctx, win);
    ig_input_pointer_move(ctx, win, -50.0f, 999.0f, 60u);
    ig_layout_solve(ctx, win);
    tick_ms(ctx, 160.0f);
    ig_layout_solve(ctx, win);
    ig_render_plan_compile(ctx, win, &plan, false);

    CHECK(ig_is_dragging(ctx), "dragging row 0 activates drag state");
    CHECK(ig_layout_pass_count(ctx) == lp0, "dragging across variable-height cards + corner has layout_passes_delta == 0");

    const ig_style_t *s0 = ig_node_get_style(ctx, row0);
    const ig_style_t *s1 = ig_node_get_style(ctx, row1);
    const ig_style_t *s2 = ig_node_get_style(ctx, row2);
    const ig_style_t *s3 = ig_node_get_style(ctx, row3);
    CHECK(s0 && s0->opacity < 0.45f, "source row 0 dims subtly during active drag");
    CHECK(s1 && s1->has_transform && fabsf(s1->transform.ty - (-56.0f)) < 0.5f &&
          s2 && s2->has_transform && fabsf(s2->transform.ty - (-56.0f)) < 0.5f &&
          s3 && s3->has_transform && fabsf(s3->transform.ty - (-56.0f)) < 0.5f,
          "rows 1..3 shift upward by exact dragged card pitch (-56px = -(48+8)) via GPU transforms");

    /* Verify bounded 300-char drag-preview pill stays strictly inside 320x400 portal_root at (-50, 999) */
    const ig_style_t *gst = ig_node_get_style(ctx, ghost);
    ig_rect_t grect = ig_node_rect(ctx, ghost);
    ig_rect_t gvis = {
        grect.x + (gst && gst->has_transform ? gst->transform.tx : 0.0f),
        grect.y + (gst && gst->has_transform ? gst->transform.ty : 0.0f),
        grect.w, grect.h,
    };
    CHECK(gst && gst->opacity > 0.8f && gst->bg_tok == IG_TOK_SURFACE_POPOVER && gst->elev == IG_ELEV_2 &&
          count_render_cmds_in_subtree(ctx, &plan, ghost) > 0u &&
          grect.w <= 18.0f * 16.0f + 0.5f && grect.w <= sr.w - 15.5f && rect_inside(gvis, sr),
          "300-char drag-preview pill is visible, bounded (<=18rem, <=portal_w-16), and clamped strictly inside 320x400 portal_root at (-50, 999)");
    CHECK(audit_zero(ctx, win, "custom_drag_extreme_corner"),
          "ig_audit_window reports 0 issues mid-drag at extreme corner (-50, 999) with 300-char label");

    /* Move back to row 2 and release -> commits from=0, to=2 without remounting row scopes */
    ig_input_pointer_move(ctx, win, grab_x, r2.y + r2.h * 0.5f, 70u);
    tick_ms(ctx, 160.0f);
    CHECK(ig_layout_pass_count(ctx) == lp0, "moving hover back to row 2 keeps layout_passes_delta == 0");
    ig_input_pointer_up(ctx, win, grab_x, r2.y + r2.h * 0.5f, IG_MOUSE_LEFT, 80u);

    CHECK(app.move_calls == 1 && app.last_from == 0u && app.last_to == 2u &&
          app.items[0].key == 1002u && app.items[1].key == 1003u &&
          app.items[2].key == 1001u && app.items[3].key == 1004u,
          "releasing over row 2 commits from=0, to=2 cleanly");
    CHECK(app.mount_count == 4, "64-bit keyed reconciliation reorders existing row scopes with 0 remounts");
    CHECK(ig_sig_get_i32(ctx, app.idx_sigs[0]) == 2 && ig_sig_get_i32(ctx, app.idx_sigs[1]) == 0,
          "index_sig updates reactively on reordered keyed rows");
    s0 = ig_node_get_style(ctx, row0);
    gst = ig_node_get_style(ctx, ghost);
    ig_layout_solve(ctx, win);
    ig_render_plan_compile(ctx, win, &plan, false);
    CHECK(s0 && s0->opacity > 0.99f && !s0->has_transform &&
          gst && gst->opacity == 0.0f && gst->pointer_events == IG_PE_NONE &&
          count_render_cmds_in_subtree(ctx, &plan, ghost) == 0u,
          "drop clears source dim, temporary transforms, and hides drag preview with 0 rendered commands");

    /* 2c. Drag tall 84px card (index 3, pitch = 92px) upward to index 0, then cancel with Escape */
    ig_layout_solve(ctx, win);
    ig_node_t tall_row = nth_child(ctx, dnd, 3u);
    ig_node_t top_row  = nth_child(ctx, dnd, 0u);
    ig_rect_t tr = ig_node_rect(ctx, tall_row);
    ig_rect_t top_r = ig_node_rect(ctx, top_row);
    uint64_t lp1 = ig_layout_pass_count(ctx);

    ig_input_pointer_down(ctx, win, tr.x + 20.0f, tr.y + tr.h * 0.5f, IG_MOUSE_LEFT, 90u);
    ig_input_pointer_move(ctx, win, tr.x + 20.0f, top_r.y + top_r.h * 0.5f, 100u);
    tick_ms(ctx, 160.0f);
    const ig_style_t *st_top = ig_node_get_style(ctx, top_row);
    CHECK(st_top && st_top->has_transform && fabsf(st_top->transform.ty - 92.0f) < 0.5f,
          "dragging 84px card upward shifts top neighbor down by exact +92px (84+8)");
    CHECK(ig_layout_pass_count(ctx) == lp1, "upward variable-height drag keeps layout_passes_delta == 0");

    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 110u);
    tick_ms(ctx, 160.0f);
    ig_input_pointer_up(ctx, win, tr.x + 20.0f, top_r.y + top_r.h * 0.5f, IG_MOUSE_LEFT, 120u);
    st_top = ig_node_get_style(ctx, top_row);
    gst = ig_node_get_style(ctx, ghost);
    ig_render_plan_compile(ctx, win, &plan, false);
    CHECK(!ig_is_dragging(ctx) && app.move_calls == 1 &&
          st_top && (!st_top->has_transform || fabsf(st_top->transform.ty) < 0.01f) &&
          gst && gst->opacity == 0.0f && gst->pointer_events == IG_PE_NONE &&
          count_render_cmds_in_subtree(ctx, &plan, ghost) == 0u,
          "Escape mid-drag cancels with 0 callbacks, resets neighbor transforms, and hides ghost with 0 rendered commands");

    /* 2d. External capture loss & calm_motion 0ms snap */
    ig_set_calm_motion(ctx, true);
    ig_input_pointer_down(ctx, win, tr.x + 20.0f, tr.y + tr.h * 0.5f, IG_MOUSE_LEFT, 130u);
    ig_input_pointer_move(ctx, win, tr.x + 20.0f, top_r.y + top_r.h * 0.5f, 140u);
    st_top = ig_node_get_style(ctx, top_row);
    CHECK(st_top && st_top->has_transform && fabsf(st_top->transform.ty - 92.0f) < 0.5f &&
          ig_anim_active_count(ctx) == 0u,
          "calm_motion snaps neighbor shift in 0ms with 0 active animations");
    ig_pointer_release(ctx); /* external capture loss */
    ig_input_pointer_move(ctx, win, tr.x + 20.0f, top_r.y + top_r.h * 0.5f + 2.0f, 150u);
    st_top = ig_node_get_style(ctx, top_row);
    CHECK(!ig_is_dragging(ctx) && app.move_calls == 1 &&
          st_top && (!st_top->has_transform || fabsf(st_top->transform.ty) < 0.01f),
          "external capture loss mid-drag cancels cleanly with 0 callbacks and resets transforms");

    /* 2e. Focus BLUR mid-drag cancels cleanly */
    ig_input_pointer_down(ctx, win, tr.x + 20.0f, tr.y + tr.h * 0.5f, IG_MOUSE_LEFT, 160u);
    ig_input_pointer_move(ctx, win, tr.x + 20.0f, top_r.y + top_r.h * 0.5f, 170u);
    CHECK(ig_is_dragging(ctx), "drag active before external blur");
    ig_focus_clear(ctx);
    st_top = ig_node_get_style(ctx, top_row);
    CHECK(!ig_is_dragging(ctx) && app.move_calls == 1 &&
          st_top && (!st_top->has_transform || fabsf(st_top->transform.ty) < 0.01f),
          "external BLUR mid-drag cancels cleanly with 0 callbacks and resets transforms");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

/* ── 3. WCAG 2.5.7 Alt+Up / Alt+Down Keyboard Reorder, Handle Focus & FLIP Glide ── */

static void test_keyboard_reorder_and_handle_only(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "Keyboard DnD", 640.0f, 480.0f, 1.0f);

    custom_dnd_app_t app;
    memset(&app, 0, sizeof(app));
    app.count = 3u;
    app.items[0] = (custom_card_t){ 1001u, 3.0f, "First Track" };
    app.items[1] = (custom_card_t){ 1002u, 3.0f, "Second Track" };
    app.items[2] = (custom_card_t){ 1003u, 3.0f, "Third Track" };
    app.ver_sig       = ig_tsig_i32(ctx, 0);
    app.attach_handle = true;

    ig_node_t dnd = IG_NODE_NULL;
    MOUNT(ctx, ig_win_root(ctx, win)) {
        COL(.pad = pad_rem(1.0f), .w = pct(100.0f)) {
            dnd = IG_DND_LIST(&(ig_dnd_list_t){
                .list_sig     = app.ver_sig.sig,
                .count_fn     = custom_count_fn,
                .key_fn       = custom_key_fn,
                .label_fn     = custom_label_fn,
                .mount_row    = mount_custom_card,
                .on_move_item = on_custom_move_item,
                .handle_only  = true,
                .a11y_label   = "Play Queue",
                .ud           = &app,
            });
        }
    }
    ig_layout_solve(ctx, win);

    /* handle_only=true: dragging non-handle area does NOT start drag */
    ig_node_t row0 = nth_child(ctx, dnd, 0u);
    ig_rect_t r0 = ig_node_rect(ctx, row0);
    ig_rect_t h0 = ig_node_rect(ctx, app.handles[0]);
    ig_input_pointer_down(ctx, win, r0.x + r0.w * 0.5f, r0.y + r0.h * 0.5f, IG_MOUSE_LEFT, 10u);
    ig_input_pointer_move(ctx, win, r0.x + r0.w * 0.5f, r0.y + r0.h * 0.5f + 60.0f, 20u);
    CHECK(!ig_is_dragging(ctx), "handle_only=true ignores drag attempts outside drag_handle");
    ig_input_pointer_up(ctx, win, r0.x + r0.w * 0.5f, r0.y + r0.h * 0.5f + 60.0f, IG_MOUSE_LEFT, 30u);

    /* Focusing grip handle: Alt+Down moves key 1001 from 0 -> 1, keeps focus on handle, spawns FLIP */
    ig_focus_set(ctx, app.handles[0]);
    ig_input_key(ctx, win, IG_KEY_DOWN, IG_MOD_ALT, true, 40u);
    ig_layout_solve(ctx, win);
    CHECK(app.move_calls == 1 && app.last_from == 0u && app.last_to == 1u &&
          app.items[1].key == 1001u && ig_node_eq(ig_focus_get(ctx), app.handles[0]),
          "Alt+Down on drag_handle reorders item 0->1 and preserves focus on moved key's handle");
    CHECK(ig_anim_active_count(ctx) > 0u, "Alt+Down keyboard reorder triggers smooth FLIP glide");
    tick_ms(ctx, 200.0f);

    /* Alt+Up moves key 1001 back 1 -> 0 and keeps focus on handle */
    ig_input_key(ctx, win, IG_KEY_UP, IG_MOD_ALT, true, 50u);
    ig_layout_solve(ctx, win);
    CHECK(app.move_calls == 2 && app.last_from == 1u && app.last_to == 0u &&
          app.items[0].key == 1001u && ig_node_eq(ig_focus_get(ctx), app.handles[0]),
          "Alt+Up moves item 1->0 and preserves focus on moved key's handle");
    tick_ms(ctx, 200.0f);

    /* Alt+Up at index 0 clamps cleanly (0 extra calls) */
    ig_input_key(ctx, win, IG_KEY_UP, IG_MOD_ALT, true, 60u);
    CHECK(app.move_calls == 2 && ig_node_eq(ig_focus_get(ctx), app.handles[0]),
          "Alt+Up at index 0 clamps cleanly without invoking on_move_item");

    /* Plain Down moves focus to next handle without reordering */
    ig_input_key(ctx, win, IG_KEY_DOWN, 0u, true, 70u);
    CHECK(app.move_calls == 2 && ig_node_eq(ig_focus_get(ctx), app.handles[1]),
          "plain Down moves focus to next row handle without reordering");

    /* Dragging via explicit drag_handle succeeds under handle_only=true */
    ig_node_t row2 = nth_child(ctx, dnd, 2u);
    ig_rect_t r2 = ig_node_rect(ctx, row2);
    h0 = ig_node_rect(ctx, app.handles[0]);
    ig_input_pointer_down(ctx, win, h0.x + h0.w * 0.5f, h0.y + h0.h * 0.5f, IG_MOUSE_LEFT, 80u);
    ig_input_pointer_move(ctx, win, h0.x + h0.w * 0.5f, r2.y + r2.h * 0.5f, 90u);
    CHECK(ig_is_dragging(ctx), "handle_only=true starts drag when dragging explicit drag_handle");
    ig_input_pointer_up(ctx, win, h0.x + h0.w * 0.5f, r2.y + r2.h * 0.5f, IG_MOUSE_LEFT, 100u);
    CHECK(app.move_calls == 3 && app.last_from == 0u && app.last_to == 2u && app.items[2].key == 1001u,
          "handle_only=true drop commits reorder 0->2");

    ig_ctx_destroy(ctx);
}

/* ── 4. Scope Disposal Inside on_move_item (Pointer Drop & Keyboard Alt+Down — 0 ASan UAF) ── */

static void test_scope_disposal_inside_on_move_item(void) {
    for (int mode = 0; mode < 2; mode++) {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "DnD Dispose", 640.0f, 480.0f, 1.0f);
        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));

        custom_dnd_app_t app;
        memset(&app, 0, sizeof(app));
        app.count = 3u;
        app.items[0] = (custom_card_t){ 1001u, 3.0f, "Card A" };
        app.items[1] = (custom_card_t){ 1002u, 3.0f, "Card B" };
        app.items[2] = (custom_card_t){ 1003u, 3.0f, "Card C" };
        app.ver_sig               = ig_tsig_i32(ctx, 0);
        app.dispose_on_move_scope = sc;

        ig_node_t dnd = IG_NODE_NULL;
        ig_scope_push(ctx, sc);
        MOUNT(ctx, ig_win_root(ctx, win)) {
            dnd = IG_DND_LIST(&(ig_dnd_list_t){
                .list_sig     = app.ver_sig.sig,
                .count_fn     = custom_count_fn,
                .key_fn       = custom_key_fn,
                .label_fn     = custom_label_fn,
                .mount_row    = mount_custom_card,
                .on_move_item = on_custom_move_item,
                .ud           = &app,
            });
        }
        ig_scope_pop(ctx);
        ig_layout_solve(ctx, win);

        ig_node_t row0 = nth_child(ctx, dnd, 0u);
        ig_node_t row1 = nth_child(ctx, dnd, 1u);
        if (mode == 0) {
            ig_rect_t r0 = ig_node_rect(ctx, row0);
            ig_rect_t r1 = ig_node_rect(ctx, row1);
            ig_input_pointer_down(ctx, win, r0.x + 20.0f, r0.y + r0.h * 0.5f, IG_MOUSE_LEFT, 10u);
            ig_input_pointer_move(ctx, win, r1.x + 20.0f, r1.y + r1.h * 0.5f, 20u);
            ig_input_pointer_up(ctx, win, r1.x + 20.0f, r1.y + r1.h * 0.5f, IG_MOUSE_LEFT, 30u);
        } else {
            ig_focus_set(ctx, row0);
            ig_input_key(ctx, win, IG_KEY_DOWN, IG_MOD_ALT, true, 10u);
        }
        if (app.move_calls != 1 || app.last_from != 0u || app.last_to != 1u || ig_scope_is_alive(ctx, sc)) {
            fprintf(stderr, "  [dispose mode=%d] calls=%d from=%u to=%u alive=%d\n",
                    mode, app.move_calls, app.last_from, app.last_to, (int)ig_scope_is_alive(ctx, sc));
        }
        CHECK(app.move_calls == 1 && app.last_from == 0u && app.last_to == 1u &&
              !ig_scope_is_alive(ctx, sc),
              "scope disposal inside custom on_move_item has 0 UAF/leaks");
        ig_ctx_destroy(ctx);
    }
}

/* ── 5. Overlay Escape Isolation Inside IG_MODAL & IG_DRAWER (Pointer Drag & Space Grab) ── */

static void test_modal_drawer_escape_isolation(void) {
    for (int is_drawer = 0; is_drawer < 2; is_drawer++) {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "DnD Overlay", 640.0f, 520.0f, 1.0f);
        ig_sig_bool_t open_sig = ig_tsig_bool(ctx, true);

        custom_dnd_app_t app;
        memset(&app, 0, sizeof(app));
        app.count = 3u;
        app.items[0] = (custom_card_t){ 2001u, 3.0f, "Alpha" };
        app.items[1] = (custom_card_t){ 2002u, 3.0f, "Beta"  };
        app.items[2] = (custom_card_t){ 2003u, 3.0f, "Gamma" };
        app.ver_sig = ig_tsig_i32(ctx, 0);

        ig_node_t dnd = IG_NODE_NULL;
        MOUNT(ctx, ig_win_root(ctx, win)) {
            if (!is_drawer) {
                IG_MODAL(&(ig_modal_t){ .title = "Reorder Modal", .open = open_sig.sig }) {
                    dnd = IG_DND_LIST(&(ig_dnd_list_t){
                        .list_sig = app.ver_sig.sig, .count_fn = custom_count_fn,
                        .key_fn = custom_key_fn, .label_fn = custom_label_fn,
                        .mount_row = mount_custom_card, .on_move_item = on_custom_move_item, .ud = &app,
                    });
                }
            } else {
                IG_DRAWER(&(ig_drawer_t){ .title = "Reorder Drawer", .open = open_sig.sig }) {
                    dnd = IG_DND_LIST(&(ig_dnd_list_t){
                        .list_sig = app.ver_sig.sig, .count_fn = custom_count_fn,
                        .key_fn = custom_key_fn, .label_fn = custom_label_fn,
                        .mount_row = mount_custom_card, .on_move_item = on_custom_move_item, .ud = &app,
                    });
                }
            }
        }
        ig_layout_solve(ctx, win);

        /* Active pointer drag: 1st Escape cancels drag only; 2nd Escape closes overlay */
        ig_node_t row0 = nth_child(ctx, dnd, 0u);
        ig_node_t row2 = nth_child(ctx, dnd, 2u);
        ig_rect_t r0 = ig_node_rect(ctx, row0);
        ig_rect_t r2 = ig_node_rect(ctx, row2);
        ig_input_pointer_down(ctx, win, r0.x + 20.0f, r0.y + r0.h * 0.5f, IG_MOUSE_LEFT, 10u);
        ig_input_pointer_move(ctx, win, r0.x + 20.0f, r2.y + r2.h * 0.5f, 20u);
        CHECK(ig_is_dragging(ctx) && ig_get(ctx, open_sig), "overlay DnD active pointer drag starts");

        ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 30u);
        CHECK(!ig_is_dragging(ctx) && ig_get(ctx, open_sig) && app.move_calls == 0,
              "1st Escape cancels active pointer drag without closing IG_MODAL/IG_DRAWER");
        ig_input_pointer_up(ctx, win, r0.x + 20.0f, r2.y + r2.h * 0.5f, IG_MOUSE_LEFT, 40u);

        ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 50u);
        CHECK(!ig_get(ctx, open_sig), "2nd Escape closes IG_MODAL/IG_DRAWER after drag cancel");

        /* Re-open overlay and verify Space keyboard-grab Escape isolation */
        ig_set(ctx, open_sig, true);
        ig_layout_solve(ctx, win);
        row0 = nth_child(ctx, dnd, 0u);
        ig_focus_set(ctx, row0);
        ig_input_key(ctx, win, IG_KEY_SPACE, 0u, true, 60u);
        CHECK(ig_get(ctx, open_sig), "overlay stays open after Space keyboard-grab");

        ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 70u);
        CHECK(ig_get(ctx, open_sig) && app.move_calls == 0,
              "1st Escape releases Space keyboard-grab without closing IG_MODAL/IG_DRAWER");

        ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 80u);
        CHECK(!ig_get(ctx, open_sig), "2nd Escape closes IG_MODAL/IG_DRAWER after Space grab release");
        ig_ctx_destroy(ctx);
    }
}

/* ── 6. Mid-Drag ig_node_destroy Cleanup (Ghost & IG_OVL_SELECT Release) ── */

static void test_destroy_mid_drag_cleans_ghost_and_ovl(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "DnD Destroy Mid-Drag", 640.0f, 520.0f, 1.0f);
    ig_sig_bool_t open_sig = ig_tsig_bool(ctx, true);

    const char *items[3] = { "One", "Two", "Three" };
    ig_node_t dnd = IG_NODE_NULL;
    MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_MODAL(&(ig_modal_t){ .title = "Destroy Modal", .open = open_sig.sig }) {
            dnd = IG_DND_LIST(&(ig_dnd_list_t){ .items = items, .count = 3u });
        }
    }
    ig_layout_solve(ctx, win);

    ig_node_t row0 = nth_child(ctx, dnd, 0u);
    ig_node_t row2 = nth_child(ctx, dnd, 2u);
    ig_rect_t r0 = ig_node_rect(ctx, row0);
    ig_rect_t r2 = ig_node_rect(ctx, row2);
    ig_input_pointer_down(ctx, win, r0.x + 20.0f, r0.y + r0.h * 0.5f, IG_MOUSE_LEFT, 10u);
    ig_input_pointer_move(ctx, win, r0.x + 20.0f, r2.y + r2.h * 0.5f, 20u);
    ig_node_t ghost = find_ghost_in_portal(ctx, ig_win_root(ctx, win));
    CHECK(ig_is_dragging(ctx) && !ig_node_is_null(ghost) && ig_node_is_alive(ctx, ghost),
          "mid-drag destroy: active drag has live visible ghost in portal_root");

    /* Destroy DnD list directly mid-drag */
    ig_node_destroy(ctx, dnd);
    CHECK(!ig_node_is_alive(ctx, ghost) && !ig_is_dragging(ctx) &&
          ig_node_is_null(ig_pointer_captured_node(ctx)),
          "ig_node_destroy(dnd) mid-drag destroys portal ghost and releases capture");

    /* Next Escape must immediately close IG_MODAL (no leaked IG_OVL_SELECT count) */
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 30u);
    CHECK(!ig_get(ctx, open_sig),
          "ig_node_destroy(dnd) mid-drag clears IG_OVL_SELECT so IG_MODAL closes on next Escape");
    ig_ctx_destroy(ctx);
}

/* ── 7. WCAG 2.5.8 10px Font Floor & Zero-Based 64-Bit Key Focus Restoration ── */

static void mount_zero_key_card(ig_ctx_t *ctx, uint64_t key, ig_sig_t index_sig,
                                ig_node_t drag_handle, void *ud) {
    (void)index_sig;
    custom_dnd_app_t *app = (custom_dnd_app_t *)ud;
    const char *lbl = (key < app->count) ? app->items[key].label : "Row";
    ig_node_t card = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.4f),
                    .pad = ig_pad_xy_rem(0.5f, 0.35f), .w = ig_pct(100.0f) },
        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.50f, .inner_rim = 0.14f },
    });
    IG_MOUNT(ctx, card) {
        ig_node_append(ctx, card, drag_handle);
        if (key < 4u) app->handles[key] = drag_handle;
        IG_TEXT(lbl, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .overflow = IG_TEXT_ELLIPSIS });
    }
}

static void test_wcag_10px_and_zero_key_focus(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_theme_set_base_font(ctx, 10.0f);
    ig_win_t  win = ig_win_create(ctx, "DnD 10px & Key 0", 480.0f, 520.0f, 1.0f);

    const char *leg_items[2] = { "Short A", "Short B" };
    custom_dnd_app_t app;
    memset(&app, 0, sizeof(app));
    app.count = 3u;
    app.items[0] = (custom_card_t){ 0u, 3.0f, "Zero Key Row" };
    app.items[1] = (custom_card_t){ 1u, 3.0f, "One Key Row"  };
    app.items[2] = (custom_card_t){ 2u, 3.0f, "Two Key Row"  };
    app.ver_sig = ig_tsig_i32(ctx, 0);

    ig_node_t leg_dnd = IG_NODE_NULL, cust_dnd = IG_NODE_NULL;
    MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.75f), .pad = ig_pad_rem(0.75f), .w = ig_pct(100.0f) },
        }) {
            leg_dnd  = IG_DND_LIST(&(ig_dnd_list_t){ .items = leg_items, .count = 2u });
            cust_dnd = IG_DND_LIST(&(ig_dnd_list_t){
                .list_sig = app.ver_sig.sig, .count_fn = custom_count_fn,
                .key_fn = custom_key_fn, .label_fn = custom_label_fn,
                .mount_row = mount_zero_key_card, .on_move_item = on_custom_move_item,
                .handle_only = true, .ud = &app,
            });
        }
    }
    ig_layout_solve(ctx, win);

    ig_rect_t lr0 = ig_node_rect(ctx, nth_child(ctx, leg_dnd, 0u));
    ig_rect_t h0  = ig_node_rect(ctx, app.handles[0]);
    CHECK(lr0.h >= 24.0f && h0.w >= 24.0f && h0.h >= 24.0f,
          "10px base font enforces >= 24px WCAG 2.5.8 floor on legacy rows and drag_handle");
    CHECK(audit_zero(ctx, win, "wcag_10px"),
          "10px base font passes ig_audit_window() with 0 HIT_TARGET_SMALL issues");

    /* Focus row 0 (key == 0) and verify Alt+Down & Alt+Up preserve focus on key 0 */
    ig_node_t row_k0 = nth_child(ctx, cust_dnd, 0u);
    ig_focus_set(ctx, row_k0);
    ig_input_key(ctx, win, IG_KEY_DOWN, IG_MOD_ALT, true, 10u);
    CHECK(app.items[0].key == 1u && app.items[1].key == 0u &&
          ig_node_eq(ig_focus_get(ctx), nth_child(ctx, cust_dnd, 1u)),
          "key == 0 preserves keyboard focus after Alt+Down");

    ig_input_key(ctx, win, IG_KEY_UP, IG_MOD_ALT, true, 20u);
    CHECK(app.items[0].key == 0u && app.items[1].key == 1u &&
          ig_node_eq(ig_focus_get(ctx), nth_child(ctx, cust_dnd, 0u)),
          "key == 0 preserves keyboard focus after Alt+Up");

    ig_ctx_destroy(ctx);
}

int main(void) {
    test_legacy_string_dnd_compat();
    test_custom_variable_height_portal_and_cancel();
    test_keyboard_reorder_and_handle_only();
    test_scope_disposal_inside_on_move_item();
    test_modal_drawer_escape_isolation();
    test_destroy_mid_drag_cleans_ghost_and_ovl();
    test_wcag_10px_and_zero_key_focus();

    printf("test_v5_m2_dnd: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
