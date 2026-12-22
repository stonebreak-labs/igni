#ifndef IGNITE_UI_EVENT_H
#define IGNITE_UI_EVENT_H

#include "iui_types.h"
#include "iui_scene.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    IUI_EV_NONE = 0,
    IUI_EV_POINTER_MOVE,
    IUI_EV_POINTER_DOWN,
    IUI_EV_POINTER_UP,
    IUI_EV_CLICK,
    IUI_EV_DBLCLICK,
    IUI_EV_TRIPLECLICK,
    IUI_EV_POINTER_ENTER,
    IUI_EV_POINTER_LEAVE,
    IUI_EV_WHEEL,
    IUI_EV_KEY_DOWN,
    IUI_EV_KEY_UP,
    IUI_EV_TEXT_INPUT,
    IUI_EV_IME_PREEDIT,
    IUI_EV_FOCUS,
    IUI_EV_BLUR,
    IUI_EV_DRAG_START,
    IUI_EV_DRAG_MOVE,
    IUI_EV_DRAG_OVER,
    IUI_EV_DROP,
    IUI_EV_DRAG_END,
    IUI_EV_SCROLL,
    IUI_EV_NAV_BACK,
    IUI_EV_NAV_FORWARD
} iui_ev_type_t;

typedef enum {
    IUI_PHASE_NONE = 0,
    IUI_PHASE_CAPTURE,
    IUI_PHASE_TARGET,
    IUI_PHASE_BUBBLE
} iui_ev_phase_t;

/* Portable virtual key codes (pure C11, zero XKB/OS dependency) */
typedef enum {
    IUI_KEY_NONE = 0,
    IUI_KEY_TAB,
    IUI_KEY_ENTER,
    IUI_KEY_ESCAPE,
    IUI_KEY_SPACE,
    IUI_KEY_BACKSPACE,
    IUI_KEY_DELETE,
    IUI_KEY_LEFT,
    IUI_KEY_RIGHT,
    IUI_KEY_UP,
    IUI_KEY_DOWN,
    IUI_KEY_HOME,
    IUI_KEY_END,
    IUI_KEY_PAGE_UP,
    IUI_KEY_PAGE_DOWN,
    IUI_KEY_PLUS,
    IUI_KEY_MINUS,
    IUI_KEY_0,
    IUI_KEY_CHAR = 0x100
} iui_key_t;

#define IUI_MOD_SHIFT (1u << 0)
#define IUI_MOD_CTRL  (1u << 1)
#define IUI_MOD_ALT   (1u << 2)
#define IUI_MOD_SUPER (1u << 3)

/* Portable mouse button indices */
#define IUI_MOUSE_LEFT    0u
#define IUI_MOUSE_MIDDLE  1u
#define IUI_MOUSE_RIGHT   2u
#define IUI_MOUSE_BACK    3u
#define IUI_MOUSE_FORWARD 4u

typedef struct {
    iui_ctx_t     *ctx;
    iui_win_t      win;
    iui_ev_type_t  type;
    iui_ev_phase_t phase;
    iui_node_t     target;
    iui_node_t     current_target;

    float          x;
    float          y;
    float          local_x;
    float          local_y;
    float          dx;
    float          dy;
    float          wheel_x;
    float          wheel_y;
    uint8_t        button;       /* 0 = left, 1 = middle, 2 = right */
    uint8_t        click_count;  /* 1, 2, 3 */
    uint64_t       time_ms;

    uint32_t       key;
    uint32_t       mods;
    char           text[32];
    char           ime_preedit[128];
    uint32_t       ime_cursor;

    bool           stop_propagation;
    bool           prevent_default;

    /* Drag-and-drop fields */
    iui_node_t     drag_source;
    uint64_t       drag_type;
    void          *drag_payload;
    bool           drop_accepted;
} iui_ev_t;

typedef void (*iui_ev_fn)(iui_ev_t *ev, void *ud);

/* Register event listener on a node (auto-cleaned on node destroy) */
uint32_t iui_node_on(iui_ctx_t *ctx, iui_node_t node, iui_ev_type_t type,
                     bool capture, iui_ev_fn fn, void *ud);
void     iui_node_off(iui_ctx_t *ctx, iui_node_t node, uint32_t listener_id);

/* Exact live-geometry hit-test (respects z-index, scroll clips, pointer_events, inverse 2D affine) */
iui_node_t iui_hit_test(const iui_ctx_t *ctx, iui_win_t win, float x, float y,
                        iui_vec2_t *out_local_pt);

/* Dispatch raw OS/backend inputs through Capture -> Target -> Bubble */
void iui_input_pointer_move(iui_ctx_t *ctx, iui_win_t win, float x, float y, uint64_t time_ms);
void iui_input_pointer_leave(iui_ctx_t *ctx, iui_win_t win, uint64_t time_ms);
void iui_input_pointer_down(iui_ctx_t *ctx, iui_win_t win, float x, float y, uint8_t button, uint64_t time_ms);
void iui_input_pointer_up(iui_ctx_t *ctx, iui_win_t win, float x, float y, uint8_t button, uint64_t time_ms);
void iui_input_wheel(iui_ctx_t *ctx, iui_win_t win, float x, float y, float wx, float wy, uint64_t time_ms);
void iui_input_wheel_ex(iui_ctx_t *ctx, iui_win_t win, float x, float y, float wx, float wy,
                        bool smooth, uint64_t time_ms);
void iui_input_touch_down(iui_ctx_t *ctx, iui_win_t win, int32_t touch_id, float x, float y, uint64_t time_ms);
void iui_input_touch_move(iui_ctx_t *ctx, iui_win_t win, int32_t touch_id, float x, float y, uint64_t time_ms);
void iui_input_touch_up(iui_ctx_t *ctx, iui_win_t win, int32_t touch_id, float x, float y, uint64_t time_ms);
void iui_input_touch_cancel(iui_ctx_t *ctx, iui_win_t win, int32_t touch_id, uint64_t time_ms);
void iui_input_key(iui_ctx_t *ctx, iui_win_t win, uint32_t key, uint32_t mods, bool pressed, uint64_t time_ms);
void iui_input_text(iui_ctx_t *ctx, iui_win_t win, const char *utf8_text, uint64_t time_ms);
void iui_input_ime_preedit(iui_ctx_t *ctx, iui_win_t win, const char *utf8_preedit,
                           uint32_t cursor_byte, uint64_t time_ms);
void iui_input_nav(iui_ctx_t *ctx, iui_win_t win, bool forward, uint64_t time_ms);

/* Portable clipboard access (routes to backend vtable or core fallback buffer) */
void iui_clipboard_set(iui_ctx_t *ctx, const char *utf8, size_t len);
bool iui_clipboard_get(iui_ctx_t *ctx, iui_str_buf_t *out);

/* Direct synthetic event dispatch (Capture -> Target -> Bubble) */
bool iui_event_dispatch(iui_ctx_t *ctx, iui_ev_t *ev);

/* Pointer capture & hover queries */
void       iui_pointer_capture(iui_ctx_t *ctx, iui_node_t node);
void       iui_pointer_release(iui_ctx_t *ctx);
iui_node_t   iui_pointer_captured_node(const iui_ctx_t *ctx);
iui_node_t   iui_hovered_node(const iui_ctx_t *ctx);
iui_cursor_t iui_node_effective_cursor(const iui_ctx_t *ctx, iui_node_t node);
iui_cursor_t iui_effective_cursor(const iui_ctx_t *ctx);

/* Optional host-level pointer intercept hook (e.g. Workbench visual review comment mode).
 * Returning true overrides cursor and suppresses underlying tactile press/drag/focus/click
 * while still dispatching IUI_EV_POINTER_DOWN to capture listeners. */
typedef bool (*iui_pointer_intercept_fn)(const iui_ctx_t *ctx, iui_node_t target,
                                         iui_cursor_t *out_cursor, void *ud);
void iui_ctx_set_pointer_intercept(iui_ctx_t *ctx, iui_pointer_intercept_fn fn, void *ud);

/* Drag-and-drop initiation (usually called inside DRAG_START or POINTER_DOWN handler) */
void       iui_node_set_draggable(iui_ctx_t *ctx, iui_node_t node, bool draggable,
                                  uint64_t drag_type, void *payload);
bool       iui_is_dragging(const iui_ctx_t *ctx);

/* Focus, Keyboard Reading Order & Modal Focus Traps */
void       iui_focus_set(iui_ctx_t *ctx, iui_node_t node);
void       iui_focus_clear(iui_ctx_t *ctx);
iui_node_t iui_focus_get(const iui_ctx_t *ctx);
bool       iui_focus_is_keyboard_mode(const iui_ctx_t *ctx);
bool       iui_focus_is_text_input(const iui_ctx_t *ctx);
iui_node_t iui_focus_next(iui_ctx_t *ctx, iui_win_t win);
iui_node_t iui_focus_prev(iui_ctx_t *ctx, iui_win_t win);
iui_node_t iui_focus_first_in(iui_ctx_t *ctx, iui_node_t root);

void       iui_focus_trap_push(iui_ctx_t *ctx, iui_node_t modal_root, iui_node_t restore_focus);
void       iui_focus_trap_pop(iui_ctx_t *ctx);
iui_node_t iui_focus_trap_current(const iui_ctx_t *ctx);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_EVENT_H */
