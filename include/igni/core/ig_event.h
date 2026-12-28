#ifndef IGNI_EVENT_H
#define IGNI_EVENT_H

#include "ig_types.h"
#include "ig_scene.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    IG_EV_NONE = 0,
    IG_EV_POINTER_MOVE,
    IG_EV_POINTER_DOWN,
    IG_EV_POINTER_UP,
    IG_EV_CLICK,
    IG_EV_DBLCLICK,
    IG_EV_TRIPLECLICK,
    IG_EV_POINTER_ENTER,
    IG_EV_POINTER_LEAVE,
    IG_EV_WHEEL,
    IG_EV_KEY_DOWN,
    IG_EV_KEY_UP,
    IG_EV_TEXT_INPUT,
    IG_EV_IME_PREEDIT,
    IG_EV_FOCUS,
    IG_EV_BLUR,
    IG_EV_DRAG_START,
    IG_EV_DRAG_MOVE,
    IG_EV_DRAG_OVER,
    IG_EV_DROP,
    IG_EV_DRAG_END,
    IG_EV_SCROLL,
    IG_EV_NAV_BACK,
    IG_EV_NAV_FORWARD,
    IG_EV_CONTEXT_MENU,
    IG_EV_FILE_DROP,
    IG_EV_POINTER_CANCEL,
    IG_EV_IME_DELETE_SURROUNDING
} ig_ev_type_t;

#define IG_EV_DOUBLE_CLICK IG_EV_DBLCLICK

typedef enum {
    IG_WHEEL_MOUSE = 0,
    IG_WHEEL_TOUCHPAD,
    IG_WHEEL_CONTINUOUS
} ig_wheel_source_t;

typedef enum {
    IG_PHASE_NONE = 0,
    IG_PHASE_CAPTURE,
    IG_PHASE_TARGET,
    IG_PHASE_BUBBLE
} ig_ev_phase_t;

/* Portable virtual key codes (pure C11, zero XKB/OS dependency) */
typedef enum {
    IG_KEY_NONE = 0,
    IG_KEY_TAB,
    IG_KEY_ENTER,
    IG_KEY_ESCAPE,
    IG_KEY_SPACE,
    IG_KEY_BACKSPACE,
    IG_KEY_DELETE,
    IG_KEY_LEFT,
    IG_KEY_RIGHT,
    IG_KEY_UP,
    IG_KEY_DOWN,
    IG_KEY_HOME,
    IG_KEY_END,
    IG_KEY_PAGE_UP,
    IG_KEY_PAGE_DOWN,
    IG_KEY_PLUS,
    IG_KEY_MINUS,
    IG_KEY_0,
    IG_KEY_F3,
    IG_KEY_F2,
    IG_KEY_F10,
    IG_KEY_CHAR = 0x100
} ig_key_t;

static inline uint32_t ig_key_to_char(uint32_t key) {
    if (key >= IG_KEY_CHAR)  return key - IG_KEY_CHAR;
    if (key == IG_KEY_SPACE) return ' ';
    if (key == IG_KEY_PLUS)  return '+';
    if (key == IG_KEY_MINUS) return '-';
    if (key == IG_KEY_0)     return '0';
    return 0u;
}

#define IG_MOD_SHIFT (1u << 0)
#define IG_MOD_CTRL  (1u << 1)
#define IG_MOD_ALT   (1u << 2)
#define IG_MOD_SUPER (1u << 3)

/* Portable mouse button indices */
#define IG_MOUSE_LEFT    0u
#define IG_MOUSE_MIDDLE  1u
#define IG_MOUSE_RIGHT   2u
#define IG_MOUSE_BACK    3u
#define IG_MOUSE_FORWARD 4u

/* External OS file drag-and-drop payload (valid for duration of IG_EV_FILE_DROP dispatch) */
typedef struct ig_file_drop {
    float              x;     /* Window-local logical drop X */
    float              y;     /* Window-local logical drop Y */
    const char *const *paths; /* UTF-8 file paths (or filenames on WebAssembly) */
    uint32_t           count;
} ig_file_drop_t;

typedef struct {
    ig_ctx_t     *ctx;
    ig_win_t      win;
    ig_ev_type_t  type;
    ig_ev_phase_t phase;
    ig_node_t     target;
    ig_node_t     current_target;

    float          x;
    float          y;
    float          local_x;
    float          local_y;
    float          dx;
    float          dy;
    float             wheel_x;
    float             wheel_y;
    int32_t           wheel_steps;    /* Primary discrete notch count (±1 per 120 v120; 0 on smooth touchpad) */
    int32_t           wheel_steps_x;  /* Horizontal discrete notch count */
    int32_t           wheel_steps_y;  /* Vertical discrete notch count */
    int32_t           wheel_v120_x;   /* Raw high-res v120 horizontal delta (±120 = 1 notch) */
    int32_t           wheel_v120_y;   /* Raw high-res v120 vertical delta (±120 = 1 notch) */
    ig_wheel_source_t wheel_source;   /* IG_WHEEL_MOUSE | IG_WHEEL_TOUCHPAD | IG_WHEEL_CONTINUOUS */
    uint8_t           button;         /* 0 = left, 1 = middle, 2 = right */
    uint8_t           click_count;    /* 1, 2, 3 */
    uint64_t          time_ms;

    uint32_t       key;
    uint32_t       mods;
    char           text[32];
    char           ime_preedit[128];
    uint32_t       ime_cursor;
    uint32_t       ime_del_before;
    uint32_t       ime_del_after;

    bool           stop_propagation;
    bool           prevent_default;

    /* Drag-and-drop fields */
    ig_node_t     drag_source;
    uint64_t       drag_type;
    union {
        void                 *drag_payload;
        const ig_file_drop_t *file_drop;
    };
    bool           drop_accepted;
} ig_ev_t;

/* Extract printable Unicode codepoint from a KEY_DOWN/KEY_UP event even when Ctrl/Alt/Super
 * is held (where ev->text is empty and ev->key encodes IG_KEY_CHAR + codepoint). */
static inline uint32_t ig_ev_key_char(const ig_ev_t *ev) {
    if (!ev) return 0u;
    if (ev->key > IG_KEY_CHAR) return ev->key - IG_KEY_CHAR;
    return (uint32_t)(unsigned char)ev->text[0];
}

/* Return primary scroll wheel delta (falls back to wheel_x when Shift+Scroll swaps axes). */
static inline float ig_ev_wheel_delta(const ig_ev_t *ev) {
    if (!ev) return 0.0f;
    float ay = ev->wheel_y < 0.0f ? -ev->wheel_y : ev->wheel_y;
    return (ay > 0.01f) ? ev->wheel_y : ev->wheel_x;
}

typedef void (*ig_ev_fn)(ig_ev_t *ev, void *ud);
typedef void (*ig_wheel_step_fn)(ig_ctx_t *ctx, int dir, uint32_t mods, void *ud);
typedef bool (*ig_escape_fn)(ig_ctx_t *ctx, void *ud);

/* Register a scope-owned LIFO Escape unwind handler (runs before POPOVER/MODAL/DRAWER close;
 * return true to consume Escape and keep enclosing overlays open; auto-unregisters on scope exit). */
void     ig_on_escape(ig_ctx_t *ctx, ig_win_t win, ig_escape_fn fn, void *ud);

/* Register event listener on a node (auto-cleaned on node destroy) */
uint32_t ig_node_on(ig_ctx_t *ctx, ig_node_t node, ig_ev_type_t type,
                     bool capture, ig_ev_fn fn, void *ud);
void     ig_node_off(ig_ctx_t *ctx, ig_node_t node, uint32_t listener_id);

/* Exact live-geometry hit-test (respects z-index, scroll clips, pointer_events, inverse 2D affine) */
ig_node_t ig_hit_test(const ig_ctx_t *ctx, ig_win_t win, float x, float y,
                        ig_vec2_t *out_local_pt);

/* Dispatch raw OS/backend inputs through Capture -> Target -> Bubble */
void ig_input_pointer_move(ig_ctx_t *ctx, ig_win_t win, float x, float y, uint64_t time_ms);
void ig_input_pointer_leave(ig_ctx_t *ctx, ig_win_t win, uint64_t time_ms);
void ig_input_pointer_cancel(ig_ctx_t *ctx, ig_win_t win);
void ig_input_pointer_down(ig_ctx_t *ctx, ig_win_t win, float x, float y, uint8_t button, uint64_t time_ms);
void ig_input_pointer_up(ig_ctx_t *ctx, ig_win_t win, float x, float y, uint8_t button, uint64_t time_ms);
void ig_input_wheel(ig_ctx_t *ctx, ig_win_t win, float x, float y, float wx, float wy, uint64_t time_ms);
void ig_input_wheel_ex(ig_ctx_t *ctx, ig_win_t win, float x, float y, float wx, float wy,
                        bool smooth, uint64_t time_ms);
void ig_input_wheel_v120(ig_ctx_t *ctx, ig_win_t win, float x, float y, float wx, float wy,
                         int32_t v120_x, int32_t v120_y, ig_wheel_source_t source,
                         bool smooth, uint64_t time_ms);
void ig_input_touch_down(ig_ctx_t *ctx, ig_win_t win, int32_t touch_id, float x, float y, uint64_t time_ms);
void ig_input_touch_move(ig_ctx_t *ctx, ig_win_t win, int32_t touch_id, float x, float y, uint64_t time_ms);
void ig_input_touch_up(ig_ctx_t *ctx, ig_win_t win, int32_t touch_id, float x, float y, uint64_t time_ms);
void ig_input_touch_cancel(ig_ctx_t *ctx, ig_win_t win, int32_t touch_id, uint64_t time_ms);
void ig_input_key(ig_ctx_t *ctx, ig_win_t win, uint32_t key, uint32_t mods, bool pressed, uint64_t time_ms);
void ig_input_key_ex(ig_ctx_t *ctx, ig_win_t win, uint32_t key, uint32_t mods, bool pressed,
                     const char *utf8_text, uint64_t time_ms);
void ig_input_text(ig_ctx_t *ctx, ig_win_t win, const char *utf8_text, uint64_t time_ms);
void ig_input_ime_preedit(ig_ctx_t *ctx, ig_win_t win, const char *utf8_preedit,
                           uint32_t cursor_byte, uint64_t time_ms);
void ig_input_ime_delete_surrounding(ig_ctx_t *ctx, ig_win_t win,
                                     uint32_t before_bytes, uint32_t after_bytes,
                                     uint64_t time_ms);
void ig_input_nav(ig_ctx_t *ctx, ig_win_t win, bool forward, uint64_t time_ms);
void ig_input_set_mods(ig_ctx_t *ctx, uint32_t mods);
bool ig_input_context_menu(ig_ctx_t *ctx, ig_win_t win, float x, float y, uint32_t mods, uint64_t time_ms);
bool ig_input_file_drop(ig_ctx_t *ctx, ig_win_t win, float x, float y,
                        const char *const *paths, uint32_t count, uint64_t time_ms);
bool ig_input_key_consumed(const ig_ctx_t *ctx);

/* Portable clipboard access (routes to backend vtable or core fallback buffer) */
void ig_clipboard_set(ig_ctx_t *ctx, const char *utf8, size_t len);
bool ig_clipboard_get(ig_ctx_t *ctx, ig_str_buf_t *out);

/* Direct synthetic event dispatch (Capture -> Target -> Bubble) */
bool ig_event_dispatch(ig_ctx_t *ctx, ig_ev_t *ev);

/* Pointer capture & hover queries */
void       ig_pointer_capture(ig_ctx_t *ctx, ig_node_t node);
void       ig_pointer_release(ig_ctx_t *ctx);
ig_node_t   ig_pointer_captured_node(const ig_ctx_t *ctx);
ig_node_t   ig_hovered_node(const ig_ctx_t *ctx);
ig_node_t   ig_pressed_node(const ig_ctx_t *ctx);
ig_cursor_t ig_node_effective_cursor(const ig_ctx_t *ctx, ig_node_t node);
ig_cursor_t ig_effective_cursor(const ig_ctx_t *ctx);

/* Optional host-level pointer intercept hook (e.g. Workbench visual review comment mode).
 * Returning true overrides cursor and suppresses underlying tactile press/drag/focus/click
 * while still dispatching IG_EV_POINTER_DOWN to capture listeners. */
typedef bool (*ig_pointer_intercept_fn)(const ig_ctx_t *ctx, ig_node_t target,
                                         ig_cursor_t *out_cursor, void *ud);
void ig_ctx_set_pointer_intercept(ig_ctx_t *ctx, ig_pointer_intercept_fn fn, void *ud);

/* Drag-and-drop initiation (usually called inside DRAG_START or POINTER_DOWN handler) */
void       ig_node_set_draggable(ig_ctx_t *ctx, ig_node_t node, bool draggable,
                                  uint64_t drag_type, void *payload);
bool       ig_is_dragging(const ig_ctx_t *ctx);

/* Focus, Keyboard Reading Order & Modal Focus Traps */
void       ig_focus_set(ig_ctx_t *ctx, ig_node_t node);
void       ig_focus_clear(ig_ctx_t *ctx);
ig_node_t ig_focus_get(const ig_ctx_t *ctx);
bool       ig_focus_is_keyboard_mode(const ig_ctx_t *ctx);
bool       ig_focus_is_text_input(const ig_ctx_t *ctx);
bool       ig_focus_caret_rect(const ig_ctx_t *ctx, ig_rect_t *out_rect);
bool       ig_win_focused_ime_rect(const ig_ctx_t *ctx, ig_win_t win, ig_rect_t *out_rect);
bool       ig_win_focused_ime_is_multiline(const ig_ctx_t *ctx, ig_win_t win);
ig_node_t ig_focus_next(ig_ctx_t *ctx, ig_win_t win);
ig_node_t ig_focus_prev(ig_ctx_t *ctx, ig_win_t win);
ig_node_t ig_focus_step_ex(ig_ctx_t *ctx, ig_win_t win, int dir,
                           bool yield_at_boundary, bool *out_consumed);
ig_node_t ig_focus_first_in(ig_ctx_t *ctx, ig_node_t root);
bool      ig_focus_skip_to_main(ig_ctx_t *ctx, ig_win_t win);

/* Host input policy flags (0 = Native Desktop defaults; browser WASM sets web-safe defaults) */
#define IG_SHORTCUT_NATIVE_DEFAULTS     0u
#define IG_SHORTCUT_INSPECTOR_ALT_SHIFT (1u << 0) /* Alt+Shift+I instead of Ctrl+Shift+I */
#define IG_SHORTCUT_DISABLE_CTRL_J      (1u << 1) /* Do not hijack browser Ctrl+J Downloads */
#define IG_SHORTCUT_DISABLE_BARE_KEYS   (1u << 2) /* Disable bare 'f' / ':' (WCAG 2.1.4) */
#define IG_SHORTCUT_WEB_DEFAULTS \
    (IG_SHORTCUT_INSPECTOR_ALT_SHIFT | IG_SHORTCUT_DISABLE_CTRL_J | IG_SHORTCUT_DISABLE_BARE_KEYS)

void     ig_ctx_set_tab_yield_at_boundary(ig_ctx_t *ctx, bool enable);
bool     ig_ctx_tab_yield_at_boundary(const ig_ctx_t *ctx);
void     ig_ctx_set_host_owns_nav_shortcuts(ig_ctx_t *ctx, bool enable);
bool     ig_ctx_host_owns_nav_shortcuts(const ig_ctx_t *ctx);
void     ig_ctx_set_shortcut_flags(ig_ctx_t *ctx, uint32_t flags);
uint32_t ig_ctx_shortcut_flags(const ig_ctx_t *ctx);

void       ig_focus_trap_push(ig_ctx_t *ctx, ig_node_t modal_root, ig_node_t restore_focus);
void       ig_focus_trap_pop(ig_ctx_t *ctx);
ig_node_t ig_focus_trap_current(const ig_ctx_t *ctx);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_EVENT_H */
