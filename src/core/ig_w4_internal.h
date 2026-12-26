#ifndef IG_W4_INTERNAL_H
#define IG_W4_INTERNAL_H

#include "ig_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== Shared Pure-C11 Helpers (Zero Globals) ==================== */

static inline ig_node_t w4_find_win_root(const ig_ctx_t *ctx, ig_node_t node) {
    ig_node_t cur = node;
    uint32_t guard = 0u;
    while (!ig_node_is_null(cur) && guard++ < 256u) {
        ig_node_t p = ig_node_parent(ctx, cur);
        if (ig_node_is_null(p)) return cur;
        cur = p;
    }
    return IG_NODE_NULL;
}

static inline ig_node_t w4_find_portal_root(const ig_ctx_t *ctx, ig_node_t node) {
    ig_node_t cur = node;
    uint32_t guard = 0u;
    while (!ig_node_is_null(cur) && guard++ < 256u) {
        if (ig_node_is_portal_root(ctx, cur)) return cur;
        cur = ig_node_parent(ctx, cur);
    }
    return w4_find_win_root(ctx, node);
}

static inline bool w4_node_is_desc(const ig_ctx_t *ctx, ig_node_t node, ig_node_t anc) {
    ig_node_t cur = node;
    uint32_t guard = 0u;
    while (!ig_node_is_null(cur) && guard++ < 256u) {
        if (ig_node_eq(cur, anc)) return true;
        cur = ig_node_parent(ctx, cur);
    }
    return false;
}

static inline void w4_ovl_set(ig_ctx_t *ctx, ig_overlay_layer_t layer, bool *counted, bool open) {
    if (!ctx || !counted || (uint32_t)layer >= (uint32_t)IG_OVL_COUNT) return;
    if (open && !*counted) {
        ctx->overlay_open[layer]++;
        *counted = true;
    } else if (!open && *counted) {
        if (ctx->overlay_open[layer] > 0u) ctx->overlay_open[layer]--;
        *counted = false;
    }
}

static inline bool w4_ovl_higher_open(const ig_ctx_t *ctx, ig_overlay_layer_t my_layer) {
    if (!ctx) return false;
    for (uint32_t i = 0u; i < (uint32_t)my_layer; i++) {
        if (ctx->overlay_open[i] > 0u) return true;
    }
    return false;
}

static inline bool w4_str_contains_ci(const char *hay, const char *needle) {
    if (!needle || !needle[0]) return true;
    if (!hay || !hay[0]) return false;
    size_t nlen = strlen(needle);
    for (const char *h = hay; *h; h++) {
        size_t i = 0u;
        while (i < nlen && h[i]) {
            unsigned char ca = (unsigned char)h[i];
            unsigned char cb = (unsigned char)needle[i];
            if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
            if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
            if (ca != cb) break;
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

static inline void w4_utf8_pop_last(char *buf, size_t *io_len) {
    if (!buf || !io_len || *io_len == 0u) return;
    size_t n = *io_len;
    n--;
    while (n > 0u && (((unsigned char)buf[n]) & 0xC0u) == 0x80u) n--;
    buf[n] = '\0';
    *io_len = n;
}

/* Freestanding-safe float parser (zero strtof/strtod dependency for wasm32 -nostdlib) */
static inline bool w4_parse_f32(const char *s, float *out) {
    if (!s || !out) return false;
    while (*s == ' ' || *s == '\t') s++;
    bool neg = false;
    if (*s == '-') { neg = true; s++; }
    else if (*s == '+') { s++; }
    double val = 0.0;
    bool any = false;
    while (*s >= '0' && *s <= '9') {
        val = val * 10.0 + (double)(*s - '0');
        any = true;
        s++;
    }
    if (*s == '.') {
        s++;
        double frac = 0.1;
        while (*s >= '0' && *s <= '9') {
            val += (double)(*s - '0') * frac;
            frac *= 0.1;
            any = true;
            s++;
        }
    }
    if (!any) return false;
    *out = (float)(neg ? -val : val);
    return true;
}

static inline ig_rgba_t w4_tone_solid_bg(const ig_tokens_t *tok, ig_tone_t tone) {
    if (!tok) return ig_rgba(0.0f, 0.5f, 0.75f, 1.0f);
    switch (tone) {
        case IG_TONE_SUCCESS: return tok->success_fg;
        case IG_TONE_WARNING: return tok->warning_bg;
        case IG_TONE_DANGER:  return tok->danger_bg;
        case IG_TONE_MUTED:   return tok->surface_elevated;
        case IG_TONE_DEFAULT:
        case IG_TONE_ACCENT:
        default:              return tok->accent;
    }
}

static inline bool w4_is_form_control_role(ig_a11y_role_t r) {
    return r == IG_A11Y_ROLE_TEXTBOX ||
           r == IG_A11Y_ROLE_COMBOBOX ||
           r == IG_A11Y_ROLE_SLIDER ||
           r == IG_A11Y_ROLE_CHECKBOX ||
           r == IG_A11Y_ROLE_SWITCH ||
           r == IG_A11Y_ROLE_RADIO;
}


#endif /* IG_W4_INTERNAL_H */
