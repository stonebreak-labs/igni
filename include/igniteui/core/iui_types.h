#ifndef IGNITE_UI_TYPES_H
#define IGNITE_UI_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IGNITE_UI_ABI_VERSION 1u

typedef struct {
    float r;
    float g;
    float b;
    float a;
} iui_rgba_t;

typedef enum {
    IUI_CURSOR_NONE = 0,
    IUI_CURSOR_DEFAULT,
    IUI_CURSOR_POINTER,
    IUI_CURSOR_EW_RESIZE,
    IUI_CURSOR_NS_RESIZE,
    IUI_CURSOR_GRAB,
    IUI_CURSOR_GRABBING,
    IUI_CURSOR_TEXT,
    IUI_CURSOR_CROSSHAIR,
} iui_cursor_t;

typedef struct {
    float        ptr_x;
    float        ptr_y;
    bool         ptr_down;
    bool         ptr_pressed;
    bool         ptr_released;
    float        scroll_dx;
    float        scroll_dy;
    float        scale;
    float        width;
    float        height;
    iui_cursor_t want_cursor;
    bool         need_redraw;
    /* Extended pointer edges (context menus & double-click) */
    bool         ptr_right_down;
    bool         ptr_right_pressed;
    bool         ptr_right_released;
    bool         ptr_double_clicked;
    double       last_click_ms;
    float        last_click_x;
    float        last_click_y;
} iui_input_state_t;

#if defined(__wasm__)
extern double iui_wasm_now_ms(void);
static inline double iui_now_ms(void) {
    return iui_wasm_now_ms();
}
#else
static inline double iui_now_ms(void) {
    struct timespec ts;
#if defined(CLOCK_MONOTONIC)
    clock_gettime(CLOCK_MONOTONIC, &ts);
#else
    timespec_get(&ts, TIME_UTC);
#endif
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}
#endif

static inline iui_rgba_t iui_rgba_hex(const char *s, float a) {
    if (!s) {
        return (iui_rgba_t){ 0.5f, 0.5f, 0.5f, a };
    }
    if (s[0] == '#') {
        s++;
    }
    if (strlen(s) < 6) {
        return (iui_rgba_t){ 0.5f, 0.5f, 0.5f, a };
    }
    char *end = NULL;
    unsigned long v = strtoul(s, &end, 16);
    if (!end || end == s) {
        return (iui_rgba_t){ 0.5f, 0.5f, 0.5f, a };
    }
    return (iui_rgba_t){
        (float)((v >> 16) & 0xFFu) / 255.0f,
        (float)((v >> 8) & 0xFFu) / 255.0f,
        (float)(v & 0xFFu) / 255.0f,
        a,
    };
}

static inline iui_rgba_t iui_rgba_a(iui_rgba_t c, float a) {
    c.a = a;
    return c;
}

static inline float iui_clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline iui_rgba_t iui_rgba_mix(iui_rgba_t a, iui_rgba_t b, float t) {
    t = iui_clampf(t, 0.0f, 1.0f);
    return (iui_rgba_t){
        a.r + (b.r - a.r) * t,
        a.g + (b.g - a.g) * t,
        a.b + (b.b - a.b) * t,
        a.a + (b.a - a.a) * t,
    };
}

static inline size_t iui_utf8_char_len(const unsigned char *p) {
    if (!p || !*p) return 0;
    if ((*p & 0x80u) == 0u) return 1;
    if ((*p & 0xE0u) == 0xC0u) return 2;
    if ((*p & 0xF0u) == 0xE0u) return 3;
    if ((*p & 0xF8u) == 0xF0u) return 4;
    return 1;
}

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_TYPES_H */
