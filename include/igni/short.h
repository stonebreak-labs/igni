#ifndef IGNI_SHORT_H
#define IGNI_SHORT_H

/*
 * include/igni/short.h — Opt-In Struct-Free Short Declarative Syntax for Igni
 *
 * Include directly (`#include <igni/short.h>`) or enable via:
 *   #define IG_SHORT_NAMES
 *   #include <igni/igni.h>
 *
 * Keeps the default `<igni/igni.h>` namespace 100% collision-free (`IG_*` / `ig_*`)
 * while letting UI view `.c` files omit every `&(ig_*_t){ ... }` compound literal:
 *
 *   MOUNT_WIN(ctx, win) {
 *       COL(.gap = rem(0.75f)) {
 *           TEXT("Hello Igni", .role = IG_TYPE_H2);
 *           DIVIDER();
 *           BUTTON(.label = "Click me", .variant = IG_BTN_SOLID, .on_click = on_go);
 *       }
 *   }
 *
 * 100% pure ISO C11 (zero GNU extensions, zero `-Woverride-init` warnings).
 */

#ifndef IGNI_H
#include "igni.h"
#endif

/* ==================== Pure ISO C11 Optional-Spec Dispatch ==================== */
#define IG_SH_EXPAND_(x)                IG_PP_EXPAND_(x)
#define IG_SH_HAS_COMMA_(...)           IG_PP_HAS_COMMA_(__VA_ARGS__)
#define IG_SH_IS_EMPTY_(...)            IG_PP_IS_EMPTY_(__VA_ARGS__)

#define IG_SH_SPEC_0(T, ...)            (&(const T){ __VA_ARGS__ })
#define IG_SH_SPEC_1(T, ...)            ((const T *)NULL)
#define IG_SH_SPEC_E2_(T, e, ...)       IG_PP_EXPAND_(IG_SH_SPEC_ ## e(T, __VA_ARGS__))
#define IG_SH_SPEC_E_(T, e, ...)        IG_SH_SPEC_E2_(T, e, __VA_ARGS__)
#define IG_SH_SPEC(T, ...)              IG_SH_SPEC_E_(T, IG_PP_IS_EMPTY_(__VA_ARGS__), __VA_ARGS__)

#define IG_SH_CALL(M, T, ...)           M(IG_SH_SPEC(T, __VA_ARGS__))
#define IG_SH_IN(M, c, p, T, ...)       M((c), (p), IG_SH_SPEC(T, __VA_ARGS__))
#define IG_SH_2ARG_0(fn, T, first)      fn((first), ((const T *)NULL))
#define IG_SH_2ARG_1(fn, T, first, ...) fn((first), IG_SH_SPEC(T, __VA_ARGS__))
#define IG_SH_TEXT_0_(str)              ig_build_text_str(_ig_ctx, (str))
#define IG_SH_TEXT_1_(str, ...)         IG_TEXT((str), IG_SH_SPEC(ig_text_t, __VA_ARGS__))
#define IG_SH_PUSH(fn, T, ...)          IG_CONTAINER_SCOPE_PUSH_(fn, IG_SH_SPEC(T, __VA_ARGS__))
#define IG_SH_SCOPE(fn, T, ...)         IG_CONTAINER_SCOPE_(fn, IG_SH_SPEC(T, __VA_ARGS__))
#define IG_SH_FORM_FIELD(...)           IG_FORM_FIELD(IG_SH_SPEC(ig_form_field_t, __VA_ARGS__))
#define IG_SH_2ARG_E2_(fn, T, h, ...)   IG_PP_EXPAND_(IG_SH_2ARG_ ## h(fn, T, __VA_ARGS__))
#define IG_SH_2ARG_E_(fn, T, h, ...)    IG_SH_2ARG_E2_(fn, T, h, __VA_ARGS__)
#define IG_SH_2ARG(fn, T, ...)          IG_SH_2ARG_E_(fn, T, IG_PP_HAS_COMMA_(__VA_ARGS__), __VA_ARGS__)

#define IG_SH_TEXT_E2_(h, ...)          IG_PP_EXPAND_(IG_SH_TEXT_ ## h ## _(__VA_ARGS__))
#define IG_SH_TEXT_E_(h, ...)           IG_SH_TEXT_E2_(h, __VA_ARGS__)

/* ==================== Ergonomic App, State, View & Component Helpers ==================== */
#define STATE(ctx, T)                       ((T *)ig_scope_calloc((ctx), 1u, sizeof(T)))
#define MOUNT(ctx, root)                    IG_MOUNT((ctx), (root))
#define MOUNT_WIN(ctx, win)                 IG_MOUNT((ctx), ig_win_root((ctx), (win)))
#define VIEW(ctx)                           IG_VIEW((ctx))
#define INTO(node)                          IG_INTO((node))
#define COMPONENT(fn_name, spec_t, ctx_var, spec_var)   IG_COMPONENT(fn_name, spec_t, ctx_var, spec_var)
#define CALL_COMPONENT(fn_name, ...)                    IG_CALL_COMPONENT(fn_name, __VA_ARGS__)
#define CONTAINER(fn_name, spec_t, ctx_var, spec_var)   IG_CONTAINER(fn_name, spec_t, ctx_var, spec_var)
#define CALL_CONTAINER(fn_name, ...)                    IG_CALL_CONTAINER(fn_name, __VA_ARGS__)
#define APP_MAIN(...) \
    int main(int argc, char **argv) { \
        ig_app_desc_t _ig_app_d = { __VA_ARGS__ }; \
        return ig_app_run(&_ig_app_d, argc, argv); \
    }

/* ==================== Builder & Container Scopes ==================== */
#define BOX(...)            IG_SH_CALL(IG_BOX, ig_box_t, __VA_ARGS__)
#define ROW(...)            IG_SH_CALL(IG_ROW, ig_row_t, __VA_ARGS__)
#define COL(...)            IG_SH_CALL(IG_COL, ig_col_t, __VA_ARGS__)
#define GRID(...)           IG_SH_CALL(IG_GRID, ig_grid_t, __VA_ARGS__)
#define SCROLL(...)         IG_SH_CALL(IG_SCROLL, ig_scroll_t, __VA_ARGS__)
#define CARD(...)           IG_SH_CALL(IG_CARD, ig_card_t, __VA_ARGS__)
#define ACCORDION(...)      IG_SH_CALL(IG_ACCORDION, ig_accordion_t, __VA_ARGS__)
#define MODAL(...)          IG_SH_CALL(IG_MODAL, ig_modal_t, __VA_ARGS__)
#define DRAWER(...)         IG_SH_CALL(IG_DRAWER, ig_drawer_t, __VA_ARGS__)
#define POPOVER(...)        IG_SH_CALL(IG_POPOVER, ig_popover_t, __VA_ARGS__)
#define HOVER_CARD(...)     IG_SH_CALL(IG_HOVER_CARD, ig_hover_card_t, __VA_ARGS__)
#define FORM_FIELD(...)     IG_SH_FORM_FIELD(__VA_ARGS__)

/* ==================== Core Leaf & Component Builders ==================== */
#define TEXT(...)           IG_SH_TEXT_E_(IG_PP_HAS_COMMA_(__VA_ARGS__), __VA_ARGS__)
#define TEXT_BIND(...)      IG_SH_2ARG(IG_TEXT_BIND, ig_text_t, __VA_ARGS__)
#define TEXT_SIG(...)       IG_SH_2ARG(IG_TEXT_SIG, ig_text_t, __VA_ARGS__)
#define ICON(...)           IG_SH_2ARG(IG_ICON, ig_icon_spec_t, __VA_ARGS__)
#define IMAGE(...)          IG_SH_2ARG(IG_IMAGE, ig_image_spec_t, __VA_ARGS__)
#define SPACER()            IG_SPACER()
#define DIVIDER()           IG_DIVIDER()

#define PROSE(...)          IG_SH_CALL(IG_PROSE, ig_prose_t, __VA_ARGS__)
#define ARC_TEXT(...)       IG_SH_CALL(IG_ARC_TEXT, ig_arc_text_t, __VA_ARGS__)
#define BUTTON(...)         IG_SH_CALL(IG_BUTTON, ig_btn_t, __VA_ARGS__)
#define ICON_BUTTON(...)    IG_SH_CALL(IG_ICON_BUTTON, ig_icon_btn_t, __VA_ARGS__)
#define BADGE(...)          IG_SH_CALL(IG_BADGE, ig_badge_t, __VA_ARGS__)
#define CHIP_FLOW(...)      IG_SH_CALL(IG_CHIP_FLOW, ig_chip_flow_t, __VA_ARGS__)
#define CHECKBOX(...)       IG_SH_CALL(IG_CHECKBOX, ig_checkbox_t, __VA_ARGS__)
#define TOGGLE_SWITCH(...)  IG_SH_CALL(IG_TOGGLE_SWITCH, ig_switch_t, __VA_ARGS__)
#define TOGGLE(...)         IG_SH_CALL(IG_TOGGLE_SWITCH, ig_switch_t, __VA_ARGS__)
#define RADIO_GROUP(...)    IG_SH_CALL(IG_RADIO_GROUP, ig_radio_group_t, __VA_ARGS__)
#define SLIDER(...)         IG_SH_CALL(IG_SLIDER, ig_slider_t, __VA_ARGS__)
#define SLIDER_V(...)       IG_SH_CALL(IG_SLIDER_V, ig_slider_v_t, __VA_ARGS__)
#define TABS(...)           IG_SH_CALL(IG_TABS, ig_tabs_t, __VA_ARGS__)
#define SEGMENTED(...)      IG_SH_CALL(IG_SEGMENTED, ig_segmented_t, __VA_ARGS__)
#define SELECT(...)         IG_SH_CALL(IG_SELECT, ig_select_t, __VA_ARGS__)
#define PROGRESS_BAR(...)   IG_SH_CALL(IG_PROGRESS_BAR, ig_progress_t, __VA_ARGS__)
#define PROGRESS_RING(...)  IG_SH_CALL(IG_PROGRESS_RING, ig_progress_ring_t, __VA_ARGS__)
#define BREADCRUMBS(...)    IG_SH_CALL(IG_BREADCRUMBS, ig_breadcrumbs_t, __VA_ARGS__)
#define NAV_MENU(...)       IG_SH_CALL(IG_NAV_MENU, ig_nav_menu_spec_t, __VA_ARGS__)
#define TEXTFIELD(...)      IG_SH_CALL(IG_TEXTFIELD, ig_textfield_t, __VA_ARGS__)
#define TEXTAREA(...)       IG_SH_CALL(IG_TEXTAREA, ig_textarea_t, __VA_ARGS__)
#define CODE_EDITOR(...)    IG_SH_CALL(IG_CODE_EDITOR, ig_editor_t, __VA_ARGS__)
#define CODE_BLOCK(...)     IG_SH_CALL(IG_CODE_BLOCK, ig_code_block_t, __VA_ARGS__)
#define SHELL_CMD(...)      IG_SH_CALL(IG_SHELL_CMD, ig_shell_cmd_t, __VA_ARGS__)
#define SPLIT_PANE(...)     IG_SH_CALL(IG_SPLIT_PANE, ig_split_pane_t, __VA_ARGS__)
#define KV_ROW(...)         IG_SH_CALL(IG_KV_ROW, ig_kv_row_t, __VA_ARGS__)
#define TABLE(...)          IG_SH_CALL(IG_TABLE, ig_table_t, __VA_ARGS__)
#define DATA_GRID(...)      IG_SH_CALL(IG_DATA_GRID, ig_data_grid_spec_t, __VA_ARGS__)
#define SKELETON(...)       IG_SH_CALL(IG_SKELETON, ig_skeleton_t, __VA_ARGS__)
#define SPINNER(...)        IG_SH_CALL(IG_SPINNER, ig_spinner_t, __VA_ARGS__)
#define ALERT(...)          IG_SH_CALL(IG_ALERT, ig_alert_t, __VA_ARGS__)
#define EMPTY_STATE(...)    IG_SH_CALL(IG_EMPTY_STATE, ig_empty_state_t, __VA_ARGS__)
#define RESOURCE_VIEW(...)  IG_SH_CALL(IG_RESOURCE_VIEW, ig_resource_view_t, __VA_ARGS__)
#define SPARKLINE(...)      IG_SH_CALL(IG_SPARKLINE, ig_sparkline_t, __VA_ARGS__)
#define CANVAS_2D(...)      IG_SH_CALL(IG_CANVAS_2D, ig_canvas_2d_t, __VA_ARGS__)
#define SHADER_CANVAS(...)  IG_SH_CALL(IG_SHADER_CANVAS, ig_shader_canvas_spec_t, __VA_ARGS__)
#define SHADER_CANVAS_IN(ctx, parent, ...) \
    IG_SH_IN(IG_SHADER_CANVAS_IN, (ctx), (parent), ig_shader_canvas_spec_t, __VA_ARGS__)
#define SHADER_PLAYGROUND(...)        IG_SH_CALL(IG_SHADER_PLAYGROUND, ig_shader_playground_t, __VA_ARGS__)
#define SHADER_PLAYGROUND_IN(ctx, parent, ...) \
    IG_SH_IN(IG_SHADER_PLAYGROUND_IN, (ctx), (parent), ig_shader_playground_t, __VA_ARGS__)
#define SHADER_PLAYGROUND_EDITOR(...) IG_SH_CALL(IG_SHADER_PLAYGROUND_EDITOR, ig_shader_playground_t, __VA_ARGS__)
#define SHADER_PLAYGROUND_EDITOR_IN(ctx, parent, ...) \
    IG_SH_IN(IG_SHADER_PLAYGROUND_EDITOR_IN, (ctx), (parent), ig_shader_playground_t, __VA_ARGS__)
#define VLIST(...)          IG_SH_CALL(IG_VLIST, ig_vlist_t, __VA_ARGS__)
#define VGRID(...)          IG_SH_CALL(IG_VGRID, ig_vgrid_t, __VA_ARGS__)
#define TREE(...)           IG_SH_CALL(IG_TREE, ig_tree_t, __VA_ARGS__)
#define DND_LIST(...)       IG_SH_CALL(IG_DND_LIST, ig_dnd_list_t, __VA_ARGS__)
#define LIST_ITEM(...)      IG_SH_CALL(IG_LIST_ITEM, ig_list_item_t, __VA_ARGS__)
#define INLINE_EDIT(...)    IG_SH_CALL(IG_INLINE_EDIT, ig_inline_edit_t, __VA_ARGS__)
#define ROUTER(...)         IG_SH_CALL(IG_ROUTER, ig_router_t, __VA_ARGS__)
#define COMBOBOX(...)       IG_SH_CALL(IG_COMBOBOX, ig_combobox_t, __VA_ARGS__)
#define NUMBER_INPUT(...)   IG_SH_CALL(IG_NUMBER_INPUT, ig_number_input_t, __VA_ARGS__)
#define DATE_PICKER(...)    IG_SH_CALL(IG_DATE_PICKER, ig_date_picker_t, __VA_ARGS__)
#define MENU_BAR(...)       IG_SH_CALL(IG_MENU_BAR, ig_menubar_t, __VA_ARGS__)
#define COLOR_PICKER(...)   IG_SH_CALL(IG_COLOR_PICKER, ig_color_picker_t, __VA_ARGS__)
#define AVATAR(...)         IG_SH_CALL(IG_AVATAR, ig_avatar_t, __VA_ARGS__)
#define CHART(...)          IG_SH_CALL(IG_CHART, ig_chart_t, __VA_ARGS__)
#define TOOL_STEP(...)      IG_SH_CALL(IG_TOOL_STEP, ig_tool_step_t, __VA_ARGS__)
#define CHAT_THREAD(...)    IG_SH_CALL(IG_CHAT_THREAD, ig_chat_thread_t, __VA_ARGS__)
#define CHAT_COMPOSER(...)  IG_SH_CALL(IG_CHAT_COMPOSER, ig_chat_composer_t, __VA_ARGS__)

/* ==================== Reactive Control Flow, Signals, Memos & Stores ==================== */
#define SIG_BOOL(ctx, v)                ig_tsig_bool((ctx), (v))
#define SIG_I32(ctx, v)                 ig_tsig_i32((ctx), (v))
#define SIG_F32(ctx, v)                 ig_tsig_f32((ctx), (v))
#define SIG_STR(ctx, v)                 ig_tsig_str((ctx), (v))
#define SIG_RGBA(ctx, v)                ig_tsig_rgba((ctx), (v))
#define MEMO_NOT(ctx, s)                ig_memo_not((ctx), IG_SIG(s))
#define MEMO_AND(ctx, a, b)             ig_memo_and((ctx), IG_SIG(a), IG_SIG(b))
#define MEMO_OR(ctx, a, b)              ig_memo_or((ctx), IG_SIG(a), IG_SIG(b))
#define MEMO_EQ_I32(ctx, s, v)          ig_memo_eq_i32((ctx), IG_SIG(s), (v))
#define MEMO_EQ_SIG_I32(ctx, a, b)      ig_memo_eq_sig_i32((ctx), IG_SIG(a), IG_SIG(b))
#define MEMO_EQ_STR(ctx, s, lit)        ig_memo_eq_str((ctx), IG_SIG(s), (lit))
#define MEMO_EQ_SIG_STR(ctx, a, b)      ig_memo_eq_sig_str((ctx), IG_SIG(a), IG_SIG(b))
#define MEMO_SELECT_I32(ctx, c, t, f)   ig_memo_select_i32((ctx), IG_SIG(c), (t), (f))
#define MEMO_SELECT_STR(ctx, c, t, f)   ig_memo_select_str((ctx), IG_SIG(c), (t), (f))
#define MEMO_SELECT_RGBA(ctx, c, t, f)  ig_memo_select_rgba((ctx), IG_SIG(c), (t), (f))
#define EFFECT(ctx, fn, ud)             ig_effect_create((ctx), (fn), (ud))
#define PROVIDE(ctx, key, val)          ig_provide((ctx), (key), (val))
#define USE_CTX(ctx, key)               ig_use_context((ctx), (key))
#define SHOW(...)           IG_SHOW(__VA_ARGS__)
#define REACTIVE_SLOT(...)  IG_REACTIVE_SLOT(__VA_ARGS__)
#define SWITCH(...)         IG_SWITCH(__VA_ARGS__)
#define MATCH(...)          IG_MATCH(__VA_ARGS__)
#define MATCH_DEFAULT(...)  IG_MATCH_DEFAULT(__VA_ARGS__)
#define FOR(...)            IG_FOR(__VA_ARGS__)
#define FOR_SLICE(...)                  IG_SH_CALL(IG_FOR_SLICE, ig_for_slice_t, __VA_ARGS__)
#define SLICE_AT(ctx, slice, T, idx_s)  IG_SLICE_AT((ctx), (slice), T, (idx_s))
#define FOR_STORE(...)                  IG_SH_CALL(IG_FOR_STORE, ig_for_store_t, __VA_ARGS__)
#define STORE_AT(store, T, idx)         IG_STORE_AT((store), T, (idx))
#define ROW_AT(ctx, row, T)             IG_ROW_AT((ctx), (row), T)
#define BATCH(...)          IG_BATCH(__VA_ARGS__)
#define UNTRACK(...)        IG_UNTRACK(__VA_ARGS__)
#define ACTION(...)         IG_SH_2ARG(IG_ACTION, ig_action_desc_t, __VA_ARGS__)

/* ==================== Responsive Breakpoint Rules ==================== */
#define FROM_BP(bp)         IG_FROM_BP(bp)
#define UNTIL_BP(bp)        IG_UNTIL_BP(bp)
#define BELOW_BP(bp)        IG_BELOW_BP(bp)

/* ==================== CSS Lengths & Padding (Function-Like Macros) ====================
 * Defined as function-like macros so identifiers like `rem`, `px`, or `.grow`
 * never collide with local variables or struct fields.
 */
#define rem(v)                   ig_rem(v)
#define px(v)                    ig_px(v)
#define pct(v)                   ig_pct(v)
#define fr(v)                    ig_fr(v)
#define grow(w)                  ig_grow(w)
#define fit()                    ig_fit()
#define pad_rem(all)             ig_pad_rem(all)
#define pad_xy_rem(x, y)         ig_pad_xy_rem((x), (y))
#define pad_trbl_rem(t, r, b, l) ig_pad_trbl_rem((t), (r), (b), (l))

#endif /* IGNI_SHORT_H */
