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

static const ig_render_cmd_t *find_cmd_for_node(const ig_render_plan_t *plan,
                                                ig_node_t node, ig_cmd_kind_t kind) {
    for (uint32_t i = 0u; i < plan->cmd_count; i++) {
        if (plan->cmds[i].kind == kind && ig_node_eq(plan->cmds[i].node, node)) {
            return &plan->cmds[i];
        }
    }
    return NULL;
}

static bool find_visible_tooltip(const ig_ctx_t *ctx, ig_win_t win, char *out, size_t cap) {
    ig_node_t root = ig_win_root(ctx, win);
    ig_node_t stack[128];
    uint32_t sp = 0u;
    stack[sp++] = root;
    while (sp > 0u) {
        ig_node_t cur = stack[--sp];
        ig_a11y_info_t info;
        if (ig_a11y_get_info(ctx, cur, &info) && info.role == IG_A11Y_ROLE_TOOLTIP &&
            ig_node_is_visible(ctx, cur)) {
            ig_node_t tc = ig_node_first_child(ctx, cur);
            const char *txt = !ig_node_is_null(tc) ? ig_node_get_text(ctx, tc) : NULL;
            if (txt && txt[0]) {
                if (out && cap > 0u) {
                    snprintf(out, cap, "%s", txt);
                }
                return true;
            }
        }
        for (ig_node_t ch = ig_node_first_child(ctx, cur); !ig_node_is_null(ch);
             ch = ig_node_next_sibling(ctx, ch)) {
            if (sp < 128u) stack[sp++] = ch;
        }
    }
    return false;
}

/* ── 1. Expanded 65 Built-In Icons: ABI Stability & Non-Empty Finite Tessellation ── */
static void test_all_icons_tessellate(void) {
    CHECK((int)IG_ICON_NONE == 0, "IG_ICON_NONE == 0 preserved");
    CHECK((int)IG_ICON_PLUS == 1, "IG_ICON_PLUS == 1 preserved");
    CHECK((int)IG_ICON_PLAY == 10, "IG_ICON_PLAY == 10 preserved");
    CHECK((int)IG_ICON_PAUSE == 11, "IG_ICON_PAUSE == 11 preserved");
    CHECK((int)IG_ICON_MESSAGE == 33, "IG_ICON_MESSAGE == 33 preserved");
    CHECK((int)IG_ICON_USER_BASE == 1000, "IG_ICON_USER_BASE == 1000 preserved");
    CHECK((int)IG_ICON_COUNT >= 64, "expanded icon set has >= 64 enum slots");
    CHECK(sizeof(ig_icon_id_t) == sizeof(ig_icon_t), "ig_icon_id_t aliases ig_icon_t");

    static const float k_sizes[3] = { 12.0f, 16.0f, 32.0f };
    ig_alloc_t alloc = ig_alloc_default();
    ig_path_t fp, sp;
    ig_vec_mesh_t mesh;
    ig_path_init(&fp, alloc);
    ig_path_init(&sp, alloc);
    ig_vec_mesh_init(&mesh, alloc);

    ig_rgba_t col = ig_rgba(0.92f, 0.94f, 0.98f, 1.0f); /* ig-lint-ok: direct tessellation unit test color */
    uint32_t valid_icons = 0u;
    for (uint32_t id = 1u; id < (uint32_t)IG_ICON_COUNT; id++) {
        ig_icon_id_t icon = (ig_icon_id_t)id;
        float sw = 0.0f;
        bool built = ig_icon_build_path(icon, &fp, &sp, &sw);
        CHECK(built && (fp.count > 0u || sp.count > 0u), "icon builds non-empty path");
        CHECK(sw >= 1.5f && sw <= 2.5f, "icon viewBox stroke width in optical [1.5..2.5]");

        bool sizes_ok = true;
        for (uint32_t si = 0u; si < 3u; si++) {
            float sz = k_sizes[si];
            ig_rect_t r = { 10.0f, 20.0f, sz, sz };
            ig_vec_mesh_clear(&mesh);
            bool tok = ig_icon_tessellate(icon, r, col, 0.85f, &mesh);
            uint32_t tri_count = mesh.idx_count / 3u;
            if (!tok || tri_count == 0u || (mesh.idx_count % 3u) != 0u) {
                sizes_ok = false;
                break;
            }
            for (uint32_t vi = 0u; vi < mesh.vtx_count; vi++) {
                const ig_vec_vtx_t *v = &mesh.verts[vi];
                if (!isfinite(v->x) || !isfinite(v->y) || !isfinite(v->r) ||
                    !isfinite(v->g) || !isfinite(v->b) || !isfinite(v->a)) {
                    sizes_ok = false;
                    break;
                }
                if (v->x < r.x - 6.0f || v->x > r.x + r.w + 6.0f ||
                    v->y < r.y - 6.0f || v->y > r.y + r.h + 6.0f) {
                    sizes_ok = false;
                    break;
                }
            }
            for (uint32_t ii = 0u; ii < mesh.idx_count; ii++) {
                if (mesh.indices[ii] >= mesh.vtx_count) {
                    sizes_ok = false;
                    break;
                }
            }
            if (!sizes_ok) break;
        }
        CHECK(sizes_ok, "icon tessellates cleanly with finite in-bounds triangles at 12/16/32px");
        if (built && sizes_ok) valid_icons++;
    }
    CHECK(valid_icons == (uint32_t)IG_ICON_COUNT - 1u, "all built-in icons pass tessellation");

    /* Invalid / IG_ICON_NONE guard */
    ig_vec_mesh_clear(&mesh);
    CHECK(!ig_icon_tessellate(IG_ICON_NONE, (ig_rect_t){ 0, 0, 16, 16 }, col, 0.85f, &mesh),
          "IG_ICON_NONE returns false cleanly");
    CHECK(!ig_icon_build_path((ig_icon_t)IG_ICON_COUNT, &fp, &sp, NULL),
          "out-of-range icon id returns false cleanly");

    ig_vec_mesh_free(&mesh);
    ig_path_free(&fp);
    ig_path_free(&sp);
}

static void paint_simple_ring_vec(ig_path_t *fill, ig_path_t *stroke,
                                  float *io_sw, ig_rgba_t fg, void *ud);

/* ── 2. Circular IG_ICON_BUTTON, Custom Size, WCAG 10px Hit Target & Tooltip ── */
static void test_circular_icon_buttons_and_wcag_10px(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_theme_set_base_font(ctx, 10.0f);
    ig_theme_commit_pending(ctx);
    ig_win_t  win  = ig_win_create(ctx, "Circular Icons", 640.0f, 320.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);
    (void)ig_timers_tick(ctx, 1000u);

    ig_node_t play_btn    = IG_NODE_NULL;
    ig_node_t tiny_btn    = IG_NODE_NULL;
    ig_node_t tiny_vec    = IG_NODE_NULL;
    ig_node_t def_btn     = IG_NODE_NULL;
    ig_node_t col_circle  = IG_NODE_NULL;
    ig_node_t custom_ic   = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.75f), .pad = ig_pad_rem(1.0f),
                        .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            /* Default-sized circle button directly inside IG_COL (must NOT stretch to wide pill!) */
            col_circle = IG_ICON_BUTTON(&(ig_icon_btn_t){
                .icon       = IG_ICON_RADIO,
                .variant    = IG_BTN_SURFACE,
                .shape      = IG_BTN_CIRCLE,
                .a11y_label = "Radio",
            });
            ROW(.gap = rem(0.75f), .align_y = IG_CENTER, .w = pct(100.0f)) {
                play_btn = IG_ICON_BUTTON(&(ig_icon_btn_t){
                    .icon       = IG_ICON_PLAY,
                    .variant    = IG_BTN_SOLID,
                    .shape      = IG_BTN_CIRCLE,
                    .size_rem   = 2.75f,
                    .a11y_label = "Play",
                    .tooltip    = "Play / Pause (Space)",
                });
                tiny_btn = IG_ICON_BUTTON(&(ig_icon_btn_t){
                    .icon       = IG_ICON_SKIP_NEXT,
                    .variant    = IG_BTN_SURFACE,
                    .shape      = IG_BTN_CIRCLE,
                    .size_rem   = 1.5f,
                    .a11y_label = "Next track",
                });
                tiny_vec = IG_ICON_BUTTON(&(ig_icon_btn_t){
                    .variant      = IG_BTN_SURFACE,
                    .shape        = IG_BTN_CIRCLE,
                    .size_rem     = 1.5f,
                    .on_paint_vec = paint_simple_ring_vec,
                    .a11y_label   = "Tiny custom vec",
                });
                def_btn = IG_ICON_BUTTON(&(ig_icon_btn_t){
                    .icon       = IG_ICON_SHUFFLE,
                    .variant    = IG_BTN_GHOST,
                    .a11y_label = "Shuffle",
                });
                custom_ic = IG_ICON_BUTTON(&(ig_icon_btn_t){
                    .icon       = IG_ICON_HEART,
                    .variant    = IG_BTN_TINTED,
                    .shape      = IG_BTN_CIRCLE,
                    .size_rem   = 3.0f,
                    .icon_rem   = 1.8f,
                    .a11y_label = "Favorite",
                });
            }
        }
    }

    ig_layout_solve(ctx, win);

    ig_rect_t pr = ig_node_rect(ctx, play_btn);
    ig_rect_t tr = ig_node_rect(ctx, tiny_btn);
    ig_rect_t ti = ig_node_rect(ctx, ig_node_first_child(ctx, tiny_btn));
    ig_rect_t tv = ig_node_rect(ctx, ig_node_first_child(ctx, tiny_vec));
    ig_rect_t dr = ig_node_rect(ctx, def_btn);
    ig_rect_t cc = ig_node_rect(ctx, col_circle);
    ig_rect_t cr = ig_node_rect(ctx, custom_ic);
    ig_rect_t pi = ig_node_rect(ctx, ig_node_first_child(ctx, play_btn));
    ig_rect_t ci = ig_node_rect(ctx, ig_node_first_child(ctx, custom_ic));

    CHECK(fabsf(cc.w - cc.h) < 0.1f && cc.w >= 24.0f && cc.w < 30.0f,
          "default-sized IG_BTN_CIRCLE inside IG_COL stays true square circle (no IG_STRETCH pill)");
    CHECK(fabsf(pr.w - 27.5f) < 0.2f && fabsf(pr.h - 27.5f) < 0.2f,
          "size_rem=2.75 at 10px base font solves to exact 27.5x27.5 px");
    CHECK(fabsf(pi.w - 27.5f * 0.52f) < 0.4f,
          "default icon_rem scales optically to ~52% of size_rem");
    CHECK(tr.w >= 24.0f && tr.h >= 24.0f,
          "tiny size_rem=1.5 at 10px font clamps to WCAG >= 24x24 px");
    CHECK(ti.w >= 12.49f && ti.h >= 12.49f,
          "tiny size_rem=1.5 at 10px font enforces >= 12.5px optical icon floor");
    CHECK(tv.w >= 12.49f && tv.h >= 12.49f,
          "tiny custom-vec size_rem=1.5 at 10px font enforces >= 12.5px optical icon floor");
    CHECK(dr.w >= 24.0f && dr.h >= 24.0f,
          "default IG_ICON_BUTTON at 10px font meets WCAG >= 24x24 px");
    CHECK(fabsf(cr.w - 30.0f) < 0.2f && fabsf(ci.w - 18.0f) < 0.2f,
          "explicit icon_rem=1.8 overrides optical default cleanly");

    /* Render plan verifies circular pill SDF radius >= 100.0f */
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    ig_render_plan_compile(ctx, win, &plan, true);
    const ig_render_cmd_t *prc = find_cmd_for_node(&plan, play_btn, IG_CMD_RECT);
    CHECK(prc != NULL && prc->radius.tl >= 100.0f && prc->radius.tr >= 100.0f,
          "IG_BTN_CIRCLE emits circular pill SDF radius >= 100px");
    ig_render_plan_free(&plan);

    /* Full WCAG / layout audit at 10px base font must pass with 0 issues */
    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    bool audit_ok = ig_audit_window(ctx, win, &rep);
    if (!audit_ok || rep.count > 0u) {
        for (uint32_t i = 0u; i < rep.count; i++) {
            fprintf(stderr, "  audit[%u]: %s - %s\n",
                    i, ig_audit_code_name(rep.issues[i].code), rep.issues[i].detail);
        }
    }
    CHECK(audit_ok && rep.count == 0u, "circular icon buttons pass ig_audit_window at 10px base font");
    ig_audit_report_free(&rep);

    /* Delayed hover tooltip works for explicit .tooltip AND falls back to .a11y_label */
    char tip[128];
    ig_input_pointer_move(ctx, win, pr.x + pr.w * 0.5f, pr.y + pr.h * 0.5f, 1000u);
    CHECK(!find_visible_tooltip(ctx, win, tip, sizeof(tip)), "tooltip waits for hover delay");
    (void)ig_timers_tick(ctx, 1500u);
    CHECK(find_visible_tooltip(ctx, win, tip, sizeof(tip)) &&
          strcmp(tip, "Play / Pause (Space)") == 0,
          "circular IG_ICON_BUTTON shows delayed tooltip");
    ig_input_pointer_move(ctx, win, 600.0f, 300.0f, 1600u);
    CHECK(!find_visible_tooltip(ctx, win, tip, sizeof(tip)), "tooltip dismisses on leave");

    ig_input_pointer_move(ctx, win, cc.x + cc.w * 0.5f, cc.y + cc.h * 0.5f, 1700u);
    (void)ig_timers_tick(ctx, 2200u);
    CHECK(find_visible_tooltip(ctx, win, tip, sizeof(tip)) &&
          strcmp(tip, "Radio") == 0,
          "IG_ICON_BUTTON without .tooltip automatically surfaces .a11y_label after hover delay");
    ig_input_pointer_move(ctx, win, 600.0f, 300.0f, 2300u);

    ig_ctx_destroy(ctx);

    /* Unlabeled IG_ICON_BUTTON MUST be caught by ig_audit_window() as IG_AUDIT_A11Y_LABEL_EMPTY */
    ig_ctx_t *uctx = ig_ctx_create();
    ig_win_t  uwin = ig_win_create(uctx, "Unlabeled IconBtn", 320.0f, 160.0f, 1.0f);
    IG_MOUNT(uctx, ig_win_root(uctx, uwin)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .pad = ig_pad_rem(1.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            IG_ICON_BUTTON(&(ig_icon_btn_t){ .icon = IG_ICON_SETTINGS }); /* ig-lint-ok: intentional unlabeled audit test */
        }
    }
    ig_layout_solve(uctx, uwin);
    ig_audit_report_t urep;
    ig_audit_report_init(&urep, ig_alloc_default());
    (void)ig_audit_window(uctx, uwin, &urep);
    bool found_empty_a11y = false;
    for (uint32_t i = 0u; i < urep.count; i++) {
        if (urep.issues[i].code == IG_AUDIT_A11Y_LABEL_EMPTY) {
            found_empty_a11y = true;
            break;
        }
    }
    CHECK(found_empty_a11y, "unlabeled IG_ICON_BUTTON is mechanically flagged IG_AUDIT_A11Y_LABEL_EMPTY");
    ig_audit_report_free(&urep);
    ig_ctx_destroy(uctx);
}

/* ── 3. Custom .on_paint_vec Painter, Reactive Signals & Theme Sync ── */
typedef struct {
    int       paint_calls;
    int       click_calls;
    ig_rgba_t last_fg;
    int       tag;
} vec_cb_state_t;

static void paint_custom_badge_vec(ig_path_t *fill, ig_path_t *stroke,
                                   float *io_sw, ig_rgba_t fg, void *ud) {
    vec_cb_state_t *st = (vec_cb_state_t *)ud;
    if (st) {
        st->paint_calls++;
        st->last_fg = fg;
    }
    if (fill)   ig_path_circle(fill, 12.0f, 12.0f, 3.2f);
    if (stroke) {
        ig_path_circle(stroke, 12.0f, 12.0f, 8.5f);
        ig_path_move_to(stroke, 12.0f, 3.5f);
        ig_path_line_to(stroke, 12.0f, 7.0f);
    }
    if (io_sw) *io_sw = 1.8f;
}

static void on_reactive_btn_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    vec_cb_state_t *st = (vec_cb_state_t *)ud;
    if (st) st->click_calls++;
}

static void test_custom_vec_and_reactive_icon_buttons(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win  = ig_win_create(ctx, "Custom Vec", 640.0f, 320.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    vec_cb_state_t st_vec = { 0, 0, { 0, 0, 0, 0 }, 42 };
    vec_cb_state_t st_btn = { 0, 0, { 0, 0, 0, 0 }, 99 };
    ig_sig_i32_t  ic_sig  = ig_tsig_i32(ctx, (int32_t)IG_ICON_PLAY);
    ig_sig_i32_t  tn_sig  = ig_tsig_i32(ctx, (int32_t)IG_TONE_DEFAULT);
    ig_sig_bool_t dis_sig = ig_tsig_bool(ctx, false);
    ig_sig_bool_t act_sig = ig_tsig_bool(ctx, false);

    ig_node_t vec_ibtn = IG_NODE_NULL;
    ig_node_t sig_ibtn = IG_NODE_NULL;
    ig_node_t vec_lbtn = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .gap = ig_rem(0.75f), .pad = ig_pad_rem(1.0f),
                        .align_y = IG_CENTER, .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            /* vec_ud == NULL falls back to .ud */
            vec_ibtn = IG_ICON_BUTTON(&(ig_icon_btn_t){
                .shape        = IG_BTN_CIRCLE,
                .size_rem     = 2.5f,
                .variant      = IG_BTN_SURFACE,
                .on_paint_vec = paint_custom_badge_vec,
                .on_click     = on_reactive_btn_click,
                .ud           = &st_vec,
                .a11y_label   = "Custom radar",
            });
            sig_ibtn = IG_ICON_BUTTON(&(ig_icon_btn_t){
                .shape        = IG_BTN_CIRCLE,
                .size_rem     = 2.5f,
                .variant      = IG_BTN_GHOST,
                .icon_sig     = ic_sig.sig,
                .tone_sig     = tn_sig.sig,
                .disabled_sig = dis_sig.sig,
                .active_sig   = act_sig.sig,
                .on_click     = on_reactive_btn_click,
                .ud           = &st_btn,
                .a11y_label   = "Play toggle",
            });
            vec_lbtn = IG_BUTTON(&(ig_btn_t){
                .label        = "Radar",
                .variant      = IG_BTN_SURFACE,
                .on_paint_vec = paint_custom_badge_vec,
                .vec_ud       = &st_btn,
                .on_click     = on_reactive_btn_click,
                .ud           = &st_btn,
            });
        }
    }

    ig_layout_solve(ctx, win);
    CHECK(st_vec.paint_calls >= 1, "IG_ICON_BUTTON .on_paint_vec invokes callback using .ud fallback");
    CHECK(st_btn.paint_calls >= 1, "IG_BUTTON .on_paint_vec invokes callback using explicit .vec_ud");

    /* Verify custom vector commands actually tessellate triangles */
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    ig_render_plan_compile(ctx, win, &plan, true);
    uint32_t vec_cmds = 0u;
    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        if (plan.cmds[i].kind == IG_CMD_VECTOR_PATH && plan.cmds[i].vec_idx_count > 0u) {
            vec_cmds++;
        }
    }
    CHECK(vec_cmds >= 4u, "custom .on_paint_vec buttons emit both fill & stroke vector batches");
    ig_render_plan_free(&plan);

    /* Mutating icon_sig, tone_sig, active_sig, disabled_sig must be 0-layout paint-only! */
    uint32_t passes_before = ig_layout_pass_count(ctx);
    uint32_t nodes_before  = ig_node_alive_count(ctx);
    ig_set(ctx, ic_sig, (int32_t)IG_ICON_PAUSE);
    ig_set(ctx, tn_sig, (int32_t)IG_TONE_ACCENT);
    ig_set(ctx, act_sig, true);
    CHECK(!ig_layout_solve(ctx, win) && ig_layout_pass_count(ctx) == passes_before,
          "icon_sig + tone_sig + active_sig updates cause 0 layout passes");
    CHECK(ig_node_alive_count(ctx) == nodes_before, "reactive icon button updates cause 0 node churn");

    ig_a11y_info_t info;
    CHECK(ig_a11y_get_info(ctx, sig_ibtn, &info) && (info.states & IG_A11Y_STATE_PRESSED) != 0u,
          "active_sig=true sets IG_A11Y_STATE_PRESSED");

    /* Clicking enabled button fires callback; disabling blocks click */
    ig_rect_t sr = ig_node_rect(ctx, sig_ibtn);
    ig_input_pointer_move(ctx, win, sr.x + sr.w * 0.5f, sr.y + sr.h * 0.5f, 100u);
    ig_input_pointer_down(ctx, win, sr.x + sr.w * 0.5f, sr.y + sr.h * 0.5f, 0u, 110u);
    ig_input_pointer_up(ctx, win, sr.x + sr.w * 0.5f, sr.y + sr.h * 0.5f, 0u, 120u);
    CHECK(st_btn.click_calls == 1, "enabled reactive IG_ICON_BUTTON fires on_click");

    ig_set(ctx, dis_sig, true);
    ig_input_pointer_down(ctx, win, sr.x + sr.w * 0.5f, sr.y + sr.h * 0.5f, 0u, 130u);
    ig_input_pointer_up(ctx, win, sr.x + sr.w * 0.5f, sr.y + sr.h * 0.5f, 0u, 140u);
    CHECK(st_btn.click_calls == 1, "disabled_sig=true blocks IG_ICON_BUTTON click");

    /* Theme switch re-paints custom vector callback with updated theme color (0 layout) */
    int calls_before_theme = st_vec.paint_calls;
    ig_rgba_t dark_fg = st_vec.last_fg;
    ig_theme_set_dark(ctx, false);
    ig_theme_commit_pending(ctx);
    CHECK(st_vec.paint_calls > calls_before_theme, "theme switch re-runs .on_paint_vec");
    CHECK(!ig_rgba_eq(dark_fg, st_vec.last_fg), "theme switch updates fg ink passed to .on_paint_vec");
    CHECK(!ig_layout_solve(ctx, win) && ig_layout_pass_count(ctx) == passes_before,
          "theme switch on custom vector buttons stays 0-layout");

    (void)vec_ibtn;
    (void)vec_lbtn;
    ig_ctx_destroy(ctx);
}

/* ── 4. Scope Disposal Inside .on_click (0 UAF under ASan+UBSan+LSan) ── */
typedef struct {
    ig_scope_t scope;
    int        fired;
} dispose_click_ud_t;

static void on_click_dispose_scope(ig_ev_t *ev, void *ud) {
    dispose_click_ud_t *d = (dispose_click_ud_t *)ud;
    d->fired++;
    ig_scope_dispose(ev->ctx, d->scope);
}

static void paint_simple_ring_vec(ig_path_t *fill, ig_path_t *stroke,
                                  float *io_sw, ig_rgba_t fg, void *ud) {
    (void)fill;
    (void)fg;
    (void)ud;
    if (stroke) ig_path_circle(stroke, 12.0f, 12.0f, 8.0f);
    if (io_sw) *io_sw = 1.8f;
}

static void test_click_scope_disposal_asan(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win  = ig_win_create(ctx, "ASan Dispose", 480.0f, 240.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    dispose_click_ud_t d_plain = { IG_SCOPE_NULL, 0 };
    dispose_click_ud_t d_rt    = { IG_SCOPE_NULL, 0 };
    ig_sig_bool_t dis_sig = ig_tsig_bool(ctx, false);
    ig_sig_bool_t act_sig = ig_tsig_bool(ctx, true);

    ig_node_t b_plain = IG_NODE_NULL;
    ig_node_t b_rt    = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .gap = ig_rem(1.0f), .pad = ig_pad_rem(1.0f) },
        }) {
            d_plain.scope = ig_scope_create(ctx, ig_scope_current(ctx));
            ig_scope_push(ctx, d_plain.scope);
            b_plain = IG_ICON_BUTTON(&(ig_icon_btn_t){
                .icon       = IG_ICON_CLOSE,
                .shape      = IG_BTN_CIRCLE,
                .size_rem   = 2.5f,
                .a11y_label = "Dismiss plain",
                .on_click   = on_click_dispose_scope,
                .ud         = &d_plain,
            });
            ig_scope_pop(ctx);

            d_rt.scope = ig_scope_create(ctx, ig_scope_current(ctx));
            ig_scope_push(ctx, d_rt.scope);
            b_rt = IG_ICON_BUTTON(&(ig_icon_btn_t){
                .shape        = IG_BTN_CIRCLE,
                .size_rem     = 2.5f,
                .disabled_sig = dis_sig.sig,
                .active_sig   = act_sig.sig,
                .on_paint_vec = paint_simple_ring_vec,
                .vec_ud       = NULL,
                .a11y_label   = "Dismiss reactive",
                .on_click     = on_click_dispose_scope,
                .ud           = &d_rt,
            });
            ig_scope_pop(ctx);
        }
    }

    ig_layout_solve(ctx, win);
    ig_rect_t r0 = ig_node_rect(ctx, b_plain);
    ig_rect_t r1 = ig_node_rect(ctx, b_rt);

    ig_input_pointer_move(ctx, win, r0.x + r0.w * 0.5f, r0.y + r0.h * 0.5f, 10u);
    ig_input_pointer_down(ctx, win, r0.x + r0.w * 0.5f, r0.y + r0.h * 0.5f, 0u, 20u);
    ig_input_pointer_up(ctx, win, r0.x + r0.w * 0.5f, r0.y + r0.h * 0.5f, 0u, 30u);
    CHECK(d_plain.fired == 1 && !ig_node_is_alive(ctx, b_plain),
          "plain circular IG_ICON_BUTTON survives scope disposal inside on_click");

    ig_input_pointer_move(ctx, win, r1.x + r1.w * 0.5f, r1.y + r1.h * 0.5f, 40u);
    ig_input_pointer_down(ctx, win, r1.x + r1.w * 0.5f, r1.y + r1.h * 0.5f, 0u, 50u);
    ig_input_pointer_up(ctx, win, r1.x + r1.w * 0.5f, r1.y + r1.h * 0.5f, 0u, 60u);
    CHECK(d_rt.fired == 1 && !ig_node_is_alive(ctx, b_rt),
          "reactive+custom-vec IG_ICON_BUTTON survives scope disposal inside on_click (0 UAF)");

    ig_ctx_destroy(ctx);
}

/* ── 5. IG_STROKE_VIEWBOX Default Scaling vs IG_STROKE_RAW_PX & Sparkline/Ring Isolation ── */
static void test_stroke_viewbox_scaling(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win  = ig_win_create(ctx, "Stroke Scaling", 640.0f, 420.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_path_t p;
    ig_path_init(&p, ig_alloc_default());
    ig_path_move_to(&p, 4.0f, 12.0f);
    ig_path_line_to(&p, 20.0f, 12.0f);

    ig_rgba_t none   = ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
    ig_rgba_t stroke = ig_rgba(0.95f, 0.95f, 0.98f, 1.0f); /* ig-lint-ok: direct vector stroke unit test color */

    static const float k_samples[6] = { 0.2f, 0.5f, 0.35f, 0.8f, 0.6f, 0.9f };
    ig_sig_f32_t ring_val = ig_tsig_f32(ctx, 0.65f);

    ig_node_t v14_vb  = IG_NODE_NULL;
    ig_node_t v12_vb  = IG_NODE_NULL;
    ig_node_t v48_vb  = IG_NODE_NULL;
    ig_node_t v14_raw = IG_NODE_NULL;
    ig_node_t v_novb  = IG_NODE_NULL;
    ig_node_t spark_v = IG_NODE_NULL;
    ig_node_t ring_v  = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        COL(.pad = pad_rem(1.0f), .gap = rem(0.75f), .w = pct(100.0f)) {
            ROW(.gap = rem(0.75f), .align_y = IG_CENTER) {
                ig_node_t row_p = ig_builder_parent(ctx);

                v14_vb = ig_node_create(ctx, IG_NODE_VECTOR);
                ig_node_append(ctx, row_p, v14_vb);
                {
                    ig_layout_in_t li = ig_layout_in_default();
                    li.width  = ig_px(14.0f); /* ig-lint-ok: exact 14px stroke scaling unit test */
                    li.height = ig_px(14.0f); /* ig-lint-ok: exact 14px stroke scaling unit test */
                    ig_node_set_layout(ctx, v14_vb, &li);
                }
                ig_node_set_vector(ctx, v14_vb, p.cmds, p.count, none, stroke, 1.8f);
                ig_node_set_vector_viewbox(ctx, v14_vb, 24.0f, 24.0f);

                v12_vb = ig_node_create(ctx, IG_NODE_VECTOR);
                ig_node_append(ctx, row_p, v12_vb);
                {
                    ig_layout_in_t li = ig_layout_in_default();
                    li.width  = ig_px(12.0f); /* ig-lint-ok: exact 12px floor unit test */
                    li.height = ig_px(12.0f); /* ig-lint-ok: exact 12px floor unit test */
                    ig_node_set_layout(ctx, v12_vb, &li);
                }
                ig_node_set_vector(ctx, v12_vb, p.cmds, p.count, none, stroke, 1.8f);
                ig_node_set_vector_viewbox(ctx, v12_vb, 24.0f, 24.0f);

                v48_vb = ig_node_create(ctx, IG_NODE_VECTOR);
                ig_node_append(ctx, row_p, v48_vb);
                {
                    ig_layout_in_t li = ig_layout_in_default();
                    li.width  = ig_px(48.0f); /* ig-lint-ok: exact 48px upscale unit test */
                    li.height = ig_px(48.0f); /* ig-lint-ok: exact 48px upscale unit test */
                    ig_node_set_layout(ctx, v48_vb, &li);
                }
                ig_node_set_vector(ctx, v48_vb, p.cmds, p.count, none, stroke, 1.8f);
                ig_node_set_vector_viewbox(ctx, v48_vb, 24.0f, 24.0f);

                v14_raw = ig_node_create(ctx, IG_NODE_VECTOR);
                ig_node_append(ctx, row_p, v14_raw);
                {
                    ig_layout_in_t li = ig_layout_in_default();
                    li.width  = ig_px(14.0f); /* ig-lint-ok: exact 14px raw-px unit test */
                    li.height = ig_px(14.0f); /* ig-lint-ok: exact 14px raw-px unit test */
                    ig_node_set_layout(ctx, v14_raw, &li);
                }
                ig_node_set_vector(ctx, v14_raw, p.cmds, p.count, none, stroke, 1.8f);
                ig_node_set_vector_viewbox(ctx, v14_raw, 24.0f, 24.0f);
                ig_node_set_vector_stroke_mode(ctx, v14_raw, IG_STROKE_RAW_PX);

                v_novb = ig_node_create(ctx, IG_NODE_VECTOR);
                ig_node_append(ctx, row_p, v_novb);
                {
                    ig_layout_in_t li = ig_layout_in_default();
                    li.width  = ig_px(24.0f); /* ig-lint-ok: exact screen-space vector test */
                    li.height = ig_px(24.0f); /* ig-lint-ok: exact screen-space vector test */
                    ig_node_set_layout(ctx, v_novb, &li);
                }
                ig_node_set_vector(ctx, v_novb, p.cmds, p.count, none, stroke, 2.5f);
            }

            spark_v = IG_SPARKLINE(&(ig_sparkline_t){
                .samples = k_samples,
                .count   = 6u,
                .w       = ig_pct(100.0f),
                .h       = ig_rem(4.0f),
            });
            ring_v = IG_PROGRESS_RING(&(ig_progress_ring_t){
                .label     = "Load",
                .value     = ring_val.sig,
                .size_rem  = 3.5f,
                .stroke_px = 4.0f,
            });
        }
    }

    CHECK(ig_node_get_vector_stroke_mode(ctx, v14_vb) == IG_STROKE_VIEWBOX,
          "IG_NODE_VECTOR defaults to IG_STROKE_VIEWBOX");
    CHECK(ig_node_get_vector_stroke_mode(ctx, v14_raw) == IG_STROKE_RAW_PX,
          "ig_node_set_vector_stroke_mode stores IG_STROKE_RAW_PX");

    ig_layout_solve(ctx, win);

    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    ig_render_plan_compile(ctx, win, &plan, true);

    const ig_render_cmd_t *c14_vb  = find_cmd_for_node(&plan, v14_vb,  IG_CMD_VECTOR_PATH);
    const ig_render_cmd_t *c12_vb  = find_cmd_for_node(&plan, v12_vb,  IG_CMD_VECTOR_PATH);
    const ig_render_cmd_t *c48_vb  = find_cmd_for_node(&plan, v48_vb,  IG_CMD_VECTOR_PATH);
    const ig_render_cmd_t *c14_raw = find_cmd_for_node(&plan, v14_raw, IG_CMD_VECTOR_PATH);
    const ig_render_cmd_t *c_novb  = find_cmd_for_node(&plan, v_novb,  IG_CMD_VECTOR_PATH);
    const ig_render_cmd_t *c_spark = find_cmd_for_node(&plan, spark_v, IG_CMD_VECTOR_PATH);
    const ig_render_cmd_t *c_ring  = find_cmd_for_node(&plan, ring_v,  IG_CMD_VECTOR_PATH);

    CHECK(c14_vb && fabsf(c14_vb->stroke_w - 1.05f) < 0.01f,
          "24x24 viewBox stroke 1.8 in 14x14 box scales to ~1.05px (IG_STROKE_VIEWBOX)");
    CHECK(c12_vb && fabsf(c12_vb->stroke_w - 1.05f) < 0.01f,
          "24x24 viewBox stroke 1.8 in 12x12 box hits 1.05px optical hairline floor");
    CHECK(c48_vb && fabsf(c48_vb->stroke_w - 3.60f) < 0.01f,
          "24x24 viewBox stroke 1.8 in 48x48 box scales proportionally to 3.60px");
    CHECK(c14_raw && fabsf(c14_raw->stroke_w - 1.80f) < 0.01f,
          "IG_STROKE_RAW_PX preserves exact 1.80px screen stroke inside 14x14 box");
    CHECK(c_novb && fabsf(c_novb->stroke_w - 2.50f) < 0.01f,
          "vb_w <= 0 screen-space vector preserves exact 2.50px stroke");
    CHECK(c_spark && fabsf(c_spark->stroke_w - 2.00f) < 0.01f,
          "IG_SPARKLINE preserves exact 2.0px stroke (unaffected by IG_STROKE_VIEWBOX)");
    CHECK(c_ring && fabsf(c_ring->stroke_w - 4.00f) < 0.01f,
          "IG_PROGRESS_RING preserves exact 4.0px stroke (unaffected by IG_STROKE_VIEWBOX)");

    /* Verify actual tessellated Y-span of horizontal line in 14x14 is slimmer under VIEWBOX than RAW_PX */
    float vb_ymin = 1e9f, vb_ymax = -1e9f;
    for (uint32_t i = 0u; i < c14_vb->vec_idx_count; i++) {
        float y = plan.vec_mesh.verts[plan.vec_mesh.indices[c14_vb->vec_idx_offset + i]].y;
        if (y < vb_ymin) vb_ymin = y;
        if (y > vb_ymax) vb_ymax = y;
    }
    float raw_ymin = 1e9f, raw_ymax = -1e9f;
    for (uint32_t i = 0u; i < c14_raw->vec_idx_count; i++) {
        float y = plan.vec_mesh.verts[plan.vec_mesh.indices[c14_raw->vec_idx_offset + i]].y;
        if (y < raw_ymin) raw_ymin = y;
        if (y > raw_ymax) raw_ymax = y;
    }
    CHECK((vb_ymax - vb_ymin) < (raw_ymax - raw_ymin) - 0.5f,
          "tessellated mesh thickness is measurably slimmer under IG_STROKE_VIEWBOX vs IG_STROKE_RAW_PX");

    /* Toggling stroke mode invalidates cache with 0 layout passes */
    uint32_t passes_before = ig_layout_pass_count(ctx);
    ig_node_set_vector_stroke_mode(ctx, v14_vb, IG_STROKE_RAW_PX);
    CHECK(!ig_layout_solve(ctx, win) && ig_layout_pass_count(ctx) == passes_before,
          "ig_node_set_vector_stroke_mode triggers 0 layout passes");
    ig_render_plan_compile(ctx, win, &plan, true);
    c14_vb = find_cmd_for_node(&plan, v14_vb, IG_CMD_VECTOR_PATH);
    CHECK(c14_vb && fabsf(c14_vb->stroke_w - 1.80f) < 0.01f,
          "cache invalidates cleanly when toggling IG_STROKE_VIEWBOX -> IG_STROKE_RAW_PX");

    ig_render_plan_free(&plan);
    ig_path_free(&p);
    ig_ctx_destroy(ctx);
}

int main(void) {
    test_all_icons_tessellate();
    test_circular_icon_buttons_and_wcag_10px();
    test_custom_vec_and_reactive_icon_buttons();
    test_click_scope_disposal_asan();
    test_stroke_viewbox_scaling();

    printf("test_v5_m2_icons: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
