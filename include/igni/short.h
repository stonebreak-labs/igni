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
#define IG_SH_EXPAND_(x) x

#define IG_SH_ARG64_( \
    _1,_2,_3,_4,_5,_6,_7,_8,_9,_10,_11,_12,_13,_14,_15,_16, \
    _17,_18,_19,_20,_21,_22,_23,_24,_25,_26,_27,_28,_29,_30,_31,_32, \
    _33,_34,_35,_36,_37,_38,_39,_40,_41,_42,_43,_44,_45,_46,_47,_48, \
    _49,_50,_51,_52,_53,_54,_55,_56,_57,_58,_59,_60,_61,_62,_63,_64, N, ...) N

#define IG_SH_HAS_COMMA_(...) IG_SH_EXPAND_(IG_SH_ARG64_( \
    __VA_ARGS__, \
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1, \
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1, \
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1, \
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1, 0, 0))

#define IG_SH_TRIGGER_PAREN_(...) ,
#define IG_SH_PASTE5_(_0, _1, _2, _3, _4) _0 ## _1 ## _2 ## _3 ## _4
#define IG_SH_IS_EMPTY_CASE_0001 ,
#define IG_SH_IS_EMPTY_2_(_0, _1, _2, _3) \
    IG_SH_HAS_COMMA_(IG_SH_PASTE5_(IG_SH_IS_EMPTY_CASE_, _0, _1, _2, _3))
#define IG_SH_IS_EMPTY_(...) \
    IG_SH_IS_EMPTY_2_( \
        IG_SH_HAS_COMMA_(__VA_ARGS__), \
        IG_SH_HAS_COMMA_(IG_SH_TRIGGER_PAREN_ __VA_ARGS__), \
        IG_SH_HAS_COMMA_(__VA_ARGS__ ()), \
        IG_SH_HAS_COMMA_(IG_SH_TRIGGER_PAREN_ __VA_ARGS__ ()) \
    )

#define IG_SH_SPEC_0(T, ...)       (&(T){ __VA_ARGS__ })
#define IG_SH_SPEC_1(T, ...)       (&(T){ 0 })
#define IG_SH_SPEC_E2_(T, e, ...)  IG_SH_EXPAND_(IG_SH_SPEC_ ## e(T, __VA_ARGS__))
#define IG_SH_SPEC_E_(T, e, ...)   IG_SH_SPEC_E2_(T, e, __VA_ARGS__)
#define IG_SH_SPEC(T, ...)         IG_SH_SPEC_E_(T, IG_SH_IS_EMPTY_(__VA_ARGS__), __VA_ARGS__)

#define IG_SH_2ARG_0(fn, T, first)      fn((first), &(T){ 0 })
#define IG_SH_2ARG_1(fn, T, first, ...) fn((first), IG_SH_SPEC(T, __VA_ARGS__))
#define IG_SH_2ARG_E2_(fn, T, h, ...)   IG_SH_EXPAND_(IG_SH_2ARG_ ## h(fn, T, __VA_ARGS__))
#define IG_SH_2ARG_E_(fn, T, h, ...)    IG_SH_2ARG_E2_(fn, T, h, __VA_ARGS__)
#define IG_SH_2ARG(fn, T, ...)          IG_SH_2ARG_E_(fn, T, IG_SH_HAS_COMMA_(__VA_ARGS__), __VA_ARGS__)

/* ==================== Ergonomic App, State & Mount Helpers ==================== */
#define STATE(ctx, T)       ((T *)ig_scope_calloc((ctx), 1u, sizeof(T)))
#define MOUNT(ctx, root)    IG_MOUNT((ctx), (root))
#define MOUNT_WIN(ctx, win) IG_MOUNT((ctx), ig_win_root((ctx), (win)))
#define INTO(node)          IG_INTO((node))
#define APP_MAIN(...) \
    int main(int argc, char **argv) { \
        ig_app_desc_t _ig_app_d = { __VA_ARGS__ }; \
        return ig_app_run(&_ig_app_d, argc, argv); \
    }

/* ==================== Builder & Container Scopes ==================== */
#define BOX(...)            IG_BOX(IG_SH_SPEC(ig_box_t, __VA_ARGS__))
#define ROW(...)            IG_ROW(IG_SH_SPEC(ig_row_t, __VA_ARGS__))
#define COL(...)            IG_COL(IG_SH_SPEC(ig_col_t, __VA_ARGS__))
#define GRID(...)           IG_GRID(IG_SH_SPEC(ig_grid_t, __VA_ARGS__))
#define SCROLL(...)         IG_SCROLL(IG_SH_SPEC(ig_scroll_t, __VA_ARGS__))
#define CARD(...)           IG_CARD(IG_SH_SPEC(ig_card_t, __VA_ARGS__))
#define ACCORDION(...)      IG_ACCORDION(IG_SH_SPEC(ig_accordion_t, __VA_ARGS__))
#define MODAL(...)          IG_MODAL(IG_SH_SPEC(ig_modal_t, __VA_ARGS__))
#define DRAWER(...)         IG_DRAWER(IG_SH_SPEC(ig_drawer_t, __VA_ARGS__))
#define POPOVER(...)        IG_POPOVER(IG_SH_SPEC(ig_popover_t, __VA_ARGS__))
#define FORM_FIELD(...)     IG_FORM_FIELD(IG_SH_SPEC(ig_form_field_t, __VA_ARGS__))

/* ==================== Core Leaf & Component Builders ==================== */
#define TEXT(...)           IG_SH_2ARG(IG_TEXT, ig_text_t, __VA_ARGS__)
#define TEXT_BIND(...)      IG_SH_2ARG(IG_TEXT_BIND, ig_text_t, __VA_ARGS__)
#define TEXT_SIG(...)       IG_SH_2ARG(IG_TEXT_SIG, ig_text_t, __VA_ARGS__)
#define ICON(...)           IG_SH_2ARG(IG_ICON, ig_icon_spec_t, __VA_ARGS__)
#define IMAGE(...)          IG_SH_2ARG(IG_IMAGE, ig_image_spec_t, __VA_ARGS__)
#define SPACER()            IG_SPACER()
#define DIVIDER()           ig_build_box(_ig_ctx, &(ig_box_t){ \
                                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) }, \
                                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE, .opacity = 0.70f }, \
                            })

#define PROSE(...)          IG_PROSE(IG_SH_SPEC(ig_prose_t, __VA_ARGS__))
#define ARC_TEXT(...)       IG_ARC_TEXT(IG_SH_SPEC(ig_arc_text_t, __VA_ARGS__))
#define BUTTON(...)         IG_BUTTON(IG_SH_SPEC(ig_btn_t, __VA_ARGS__))
#define ICON_BUTTON(...)    IG_ICON_BUTTON(IG_SH_SPEC(ig_icon_btn_t, __VA_ARGS__))
#define BADGE(...)          IG_BADGE(IG_SH_SPEC(ig_badge_t, __VA_ARGS__))
#define CHIP_FLOW(...)      IG_CHIP_FLOW(IG_SH_SPEC(ig_chip_flow_t, __VA_ARGS__))
#define CHECKBOX(...)       IG_CHECKBOX(IG_SH_SPEC(ig_checkbox_t, __VA_ARGS__))
#define TOGGLE_SWITCH(...)  IG_TOGGLE_SWITCH(IG_SH_SPEC(ig_switch_t, __VA_ARGS__))
#define TOGGLE(...)         IG_TOGGLE_SWITCH(IG_SH_SPEC(ig_switch_t, __VA_ARGS__))
#define RADIO_GROUP(...)    IG_RADIO_GROUP(IG_SH_SPEC(ig_radio_group_t, __VA_ARGS__))
#define SLIDER(...)         IG_SLIDER(IG_SH_SPEC(ig_slider_t, __VA_ARGS__))
#define SLIDER_V(...)       IG_SLIDER_V(IG_SH_SPEC(ig_slider_v_t, __VA_ARGS__))
#define TABS(...)           IG_TABS(IG_SH_SPEC(ig_tabs_t, __VA_ARGS__))
#define SEGMENTED(...)      IG_SEGMENTED(IG_SH_SPEC(ig_segmented_t, __VA_ARGS__))
#define SELECT(...)         IG_SELECT(IG_SH_SPEC(ig_select_t, __VA_ARGS__))
#define PROGRESS_BAR(...)   IG_PROGRESS_BAR(IG_SH_SPEC(ig_progress_t, __VA_ARGS__))
#define PROGRESS_RING(...)  IG_PROGRESS_RING(IG_SH_SPEC(ig_progress_ring_t, __VA_ARGS__))
#define BREADCRUMBS(...)    IG_BREADCRUMBS(IG_SH_SPEC(ig_breadcrumbs_t, __VA_ARGS__))
#define NAV_MENU(...)       IG_NAV_MENU(IG_SH_SPEC(ig_nav_menu_spec_t, __VA_ARGS__))
#define TEXTFIELD(...)      IG_TEXTFIELD(IG_SH_SPEC(ig_textfield_t, __VA_ARGS__))
#define TEXTAREA(...)       IG_TEXTAREA(IG_SH_SPEC(ig_textarea_t, __VA_ARGS__))
#define CODE_EDITOR(...)    IG_CODE_EDITOR(IG_SH_SPEC(ig_editor_t, __VA_ARGS__))
#define CODE_BLOCK(...)     IG_CODE_BLOCK(IG_SH_SPEC(ig_code_block_t, __VA_ARGS__))
#define SHELL_CMD(...)      IG_SHELL_CMD(IG_SH_SPEC(ig_shell_cmd_t, __VA_ARGS__))
#define SPLIT_PANE(...)     IG_SPLIT_PANE(IG_SH_SPEC(ig_split_pane_t, __VA_ARGS__))
#define KV_ROW(...)         IG_KV_ROW(IG_SH_SPEC(ig_kv_row_t, __VA_ARGS__))
#define TABLE(...)          IG_TABLE(IG_SH_SPEC(ig_table_t, __VA_ARGS__))
#define DATA_GRID(...)      IG_DATA_GRID(IG_SH_SPEC(ig_data_grid_spec_t, __VA_ARGS__))
#define SKELETON(...)       IG_SKELETON(IG_SH_SPEC(ig_skeleton_t, __VA_ARGS__))
#define SPINNER(...)        IG_SPINNER(IG_SH_SPEC(ig_spinner_t, __VA_ARGS__))
#define ALERT(...)          IG_ALERT(IG_SH_SPEC(ig_alert_t, __VA_ARGS__))
#define EMPTY_STATE(...)    IG_EMPTY_STATE(IG_SH_SPEC(ig_empty_state_t, __VA_ARGS__))
#define RESOURCE_VIEW(...)  IG_RESOURCE_VIEW(IG_SH_SPEC(ig_resource_view_t, __VA_ARGS__))
#define SPARKLINE(...)      IG_SPARKLINE(IG_SH_SPEC(ig_sparkline_t, __VA_ARGS__))
#define CANVAS_2D(...)      IG_CANVAS_2D(IG_SH_SPEC(ig_canvas_2d_t, __VA_ARGS__))
#define SHADER_CANVAS(...)  IG_SHADER_CANVAS(IG_SH_SPEC(ig_shader_canvas_spec_t, __VA_ARGS__))
#define SHADER_CANVAS_IN(ctx, parent, ...) \
    IG_SHADER_CANVAS_IN((ctx), (parent), IG_SH_SPEC(ig_shader_canvas_spec_t, __VA_ARGS__))
#define SHADER_PLAYGROUND(...)        IG_SHADER_PLAYGROUND(IG_SH_SPEC(ig_shader_playground_t, __VA_ARGS__))
#define SHADER_PLAYGROUND_IN(ctx, parent, ...) \
    IG_SHADER_PLAYGROUND_IN((ctx), (parent), IG_SH_SPEC(ig_shader_playground_t, __VA_ARGS__))
#define SHADER_PLAYGROUND_EDITOR(...) IG_SHADER_PLAYGROUND_EDITOR(IG_SH_SPEC(ig_shader_playground_t, __VA_ARGS__))
#define SHADER_PLAYGROUND_EDITOR_IN(ctx, parent, ...) \
    IG_SHADER_PLAYGROUND_EDITOR_IN((ctx), (parent), IG_SH_SPEC(ig_shader_playground_t, __VA_ARGS__))
#define VLIST(...)          IG_VLIST(IG_SH_SPEC(ig_vlist_t, __VA_ARGS__))
#define VGRID(...)          IG_VGRID(IG_SH_SPEC(ig_vgrid_t, __VA_ARGS__))
#define TREE(...)           IG_TREE(IG_SH_SPEC(ig_tree_t, __VA_ARGS__))
#define DND_LIST(...)       IG_DND_LIST(IG_SH_SPEC(ig_dnd_list_t, __VA_ARGS__))
#define LIST_ITEM(...)      IG_LIST_ITEM(IG_SH_SPEC(ig_list_item_t, __VA_ARGS__))
#define INLINE_EDIT(...)    IG_INLINE_EDIT(IG_SH_SPEC(ig_inline_edit_t, __VA_ARGS__))
#define ROUTER(...)         IG_ROUTER(IG_SH_SPEC(ig_router_t, __VA_ARGS__))
#define COMBOBOX(...)       IG_COMBOBOX(IG_SH_SPEC(ig_combobox_t, __VA_ARGS__))
#define NUMBER_INPUT(...)   IG_NUMBER_INPUT(IG_SH_SPEC(ig_number_input_t, __VA_ARGS__))
#define DATE_PICKER(...)    IG_DATE_PICKER(IG_SH_SPEC(ig_date_picker_t, __VA_ARGS__))
#define MENU_BAR(...)       IG_MENU_BAR(IG_SH_SPEC(ig_menubar_t, __VA_ARGS__))
#define COLOR_PICKER(...)   IG_COLOR_PICKER(IG_SH_SPEC(ig_color_picker_t, __VA_ARGS__))
#define AVATAR(...)         IG_AVATAR(IG_SH_SPEC(ig_avatar_t, __VA_ARGS__))
#define CHART(...)          IG_CHART(IG_SH_SPEC(ig_chart_t, __VA_ARGS__))
#define TOOL_STEP(...)      IG_TOOL_STEP(IG_SH_SPEC(ig_tool_step_t, __VA_ARGS__))
#define CHAT_THREAD(...)    IG_CHAT_THREAD(IG_SH_SPEC(ig_chat_thread_t, __VA_ARGS__))
#define CHAT_COMPOSER(...)  IG_CHAT_COMPOSER(IG_SH_SPEC(ig_chat_composer_t, __VA_ARGS__))

/* ==================== Reactive Control Flow & Signals ==================== */
#define SHOW(...)           IG_SHOW(__VA_ARGS__)
#define REACTIVE_SLOT(...)  IG_REACTIVE_SLOT(__VA_ARGS__)
#define SWITCH(...)         IG_SWITCH(__VA_ARGS__)
#define MATCH(...)          IG_MATCH(__VA_ARGS__)
#define MATCH_DEFAULT(...)  IG_MATCH_DEFAULT(__VA_ARGS__)
#define FOR(...)            IG_FOR(__VA_ARGS__)
#define FOR_SLICE(...)                  IG_FOR_SLICE(IG_SH_SPEC(ig_for_slice_t, __VA_ARGS__))
#define SLICE_AT(ctx, slice, T, idx_s)  IG_SLICE_AT((ctx), (slice), T, (idx_s))
#define BATCH(...)          IG_BATCH(__VA_ARGS__)
#define UNTRACK(...)        IG_UNTRACK(__VA_ARGS__)
#define ACTION(...)         IG_SH_2ARG(ig_action_create, ig_action_desc_t, __VA_ARGS__)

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
