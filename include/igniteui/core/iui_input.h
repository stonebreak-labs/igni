#ifndef IGNITE_UI_INPUT_H
#define IGNITE_UI_INPUT_H

#include "iui_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * OS- and compositor-agnostic keyboard event model, portable key enum,
 * clipboard interface, and zero-allocation UTF-8 TextField editing engine
 * for libigniteui core.
 */

enum {
    IUI_MOD_SHIFT = 1u << 0,
    IUI_MOD_CTRL  = 1u << 1,
    IUI_MOD_ALT   = 1u << 2,
    IUI_MOD_SUPER = 1u << 3,
};

typedef enum {
    IUI_KEY_UNKNOWN = 0,
    IUI_KEY_ESC,
    IUI_KEY_TAB,
    IUI_KEY_ENTER,
    IUI_KEY_SPACE,
    IUI_KEY_BACKSPACE,
    IUI_KEY_DELETE,
    IUI_KEY_INSERT,
    IUI_KEY_LEFT,
    IUI_KEY_RIGHT,
    IUI_KEY_UP,
    IUI_KEY_DOWN,
    IUI_KEY_HOME,
    IUI_KEY_END,
    IUI_KEY_PAGE_UP,
    IUI_KEY_PAGE_DOWN,

    IUI_KEY_0,
    IUI_KEY_1,
    IUI_KEY_2,
    IUI_KEY_3,
    IUI_KEY_4,
    IUI_KEY_5,
    IUI_KEY_6,
    IUI_KEY_7,
    IUI_KEY_8,
    IUI_KEY_9,

    IUI_KEY_A,
    IUI_KEY_B,
    IUI_KEY_C,
    IUI_KEY_D,
    IUI_KEY_E,
    IUI_KEY_F,
    IUI_KEY_G,
    IUI_KEY_H,
    IUI_KEY_I,
    IUI_KEY_J,
    IUI_KEY_K,
    IUI_KEY_L,
    IUI_KEY_M,
    IUI_KEY_N,
    IUI_KEY_O,
    IUI_KEY_P,
    IUI_KEY_Q,
    IUI_KEY_R,
    IUI_KEY_S,
    IUI_KEY_T,
    IUI_KEY_U,
    IUI_KEY_V,
    IUI_KEY_W,
    IUI_KEY_X,
    IUI_KEY_Y,
    IUI_KEY_Z,

    IUI_KEY_MINUS,
    IUI_KEY_EQUAL,
    IUI_KEY_LEFT_BRACKET,
    IUI_KEY_RIGHT_BRACKET,
    IUI_KEY_BACKSLASH,
    IUI_KEY_SEMICOLON,
    IUI_KEY_APOSTROPHE,
    IUI_KEY_GRAVE,
    IUI_KEY_COMMA,
    IUI_KEY_PERIOD,
    IUI_KEY_SLASH,

    IUI_KEY_F1,
    IUI_KEY_F2,
    IUI_KEY_F3,
    IUI_KEY_F4,
    IUI_KEY_F5,
    IUI_KEY_F6,
    IUI_KEY_F7,
    IUI_KEY_F8,
    IUI_KEY_F9,
    IUI_KEY_F10,
    IUI_KEY_F11,
    IUI_KEY_F12,
} iui_key_t;

typedef struct {
    iui_key_t key;       /* Portable key enum */
    uint32_t  raw_code;  /* Optional backend-native scancode */
    uint32_t  mods;      /* IUI_MOD_* bitmask */
    bool      pressed;   /* true on press or key repeat, false on release */
    bool      is_repeat; /* true for auto-repeated keystrokes */
    char      text[32];  /* UTF-8 composed text (empty for control chords) */
    int       text_len;
} iui_key_event_t;

typedef struct {
    void *ud;
    void (*set_text)(void *ud, const char *utf8);
    int  (*get_text)(void *ud, char *out, size_t cap);
} iui_clipboard_ops_t;

#define IUI_TEXTFIELD_CAP     512u
#define IUI_TEXTFIELD_PRE_CAP 128u

typedef struct {
    char   buf[IUI_TEXTFIELD_CAP];
    int    len;
    int    cursor;        /* Byte offset in [0..len] */
    int    sel_anchor;    /* Byte offset or -1 when no active selection */

    char   preedit[IUI_TEXTFIELD_PRE_CAP];
    int    preedit_len;
    int    preedit_cursor;

    char   placeholder[128];
    bool   focused;
    bool   changed;       /* True if buffer mutated on last handle_key/commit */
    bool   submitted;     /* True if Enter pressed */
    bool   cancelled;     /* True if Escape pressed */
    double last_edit_ms;
} iui_textfield_t;

/* UTF-8 codepoint stepping helpers (safe on any valid/invalid UTF-8 buffer) */
int iui_utf8_prev_cp(const char *s, int byte_pos);
int iui_utf8_next_cp(const char *s, int len, int byte_pos);

void iui_textfield_init(iui_textfield_t *tf, const char *placeholder);
void iui_textfield_set_text(iui_textfield_t *tf, const char *utf8);
void iui_textfield_clear(iui_textfield_t *tf);
void iui_textfield_select_all(iui_textfield_t *tf);
bool iui_textfield_has_selection(const iui_textfield_t *tf);
void iui_textfield_selection_range(const iui_textfield_t *tf, int *out_start, int *out_end);
int  iui_textfield_copy_selection(const iui_textfield_t *tf, char *out, size_t cap);
bool iui_textfield_delete_selection(iui_textfield_t *tf);
bool iui_textfield_insert_utf8(iui_textfield_t *tf, const char *utf8, int nbytes);

void iui_textfield_set_preedit(iui_textfield_t *tf, const char *utf8, int cursor_byte);
bool iui_textfield_commit_ime(iui_textfield_t *tf, const char *utf8, double now_ms);

/*
 * Process a key event on a focused text field.
 * Supports arrows, Home/End, Ctrl+arrows word jump, Shift selection,
 * Backspace/Delete (+ Ctrl word delete), Ctrl+A/C/X/V/U/W, Enter, Escape,
 * and UTF-8 character input. Returns true if consumed.
 */
bool iui_textfield_handle_key(iui_textfield_t *tf, const iui_key_event_t *ev,
                              const iui_clipboard_ops_t *clip_or_null, double now_ms);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_INPUT_H */
