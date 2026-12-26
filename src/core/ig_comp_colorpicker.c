#include "ig_w4_internal.h"

/* ==================== 6. IG_COLOR_PICKER ==================== */

void ig_color_rgb_to_hsv(ig_rgba_t rgb, float *out_h, float *out_s, float *out_v) {
    float r = ig_clampf(rgb.r, 0.0f, 1.0f);
    float g = ig_clampf(rgb.g, 0.0f, 1.0f);
    float b = ig_clampf(rgb.b, 0.0f, 1.0f);
    float mx = fmaxf(r, fmaxf(g, b));
    float mn = fminf(r, fminf(g, b));
    float d  = mx - mn;
    float h  = 0.0f;
    if (d > 1e-5f) {
        if (mx == r)      h = 60.0f * fmodf(((g - b) / d) + 6.0f, 6.0f);
        else if (mx == g) h = 60.0f * (((b - r) / d) + 2.0f);
        else              h = 60.0f * (((r - g) / d) + 4.0f);
    }
    float s = mx > 1e-5f ? (d / mx) : 0.0f;
    if (out_h) *out_h = h;
    if (out_s) *out_s = s;
    if (out_v) *out_v = mx;
}

ig_rgba_t ig_color_hsv_to_rgb(float h, float s, float v, float a) {
    h = fmodf(h, 360.0f);
    if (h < 0.0f) h += 360.0f;
    s = ig_clampf(s, 0.0f, 1.0f);
    v = ig_clampf(v, 0.0f, 1.0f);
    float c = v * s;
    float hp = h / 60.0f;
    float x = c * (1.0f - fabsf(fmodf(hp, 2.0f) - 1.0f));
    float r = 0.0f, g = 0.0f, b = 0.0f;
    if (hp < 1.0f)      { r = c; g = x; }
    else if (hp < 2.0f) { r = x; g = c; }
    else if (hp < 3.0f) { g = c; b = x; }
    else if (hp < 4.0f) { g = x; b = c; }
    else if (hp < 5.0f) { r = x; b = c; }
    else                { r = c; b = x; }
    float m = v - c;
    return ig_rgba(r + m, g + m, b + m, ig_clampf(a, 0.0f, 1.0f));
}

void ig_color_format_hex(ig_rgba_t c, bool include_alpha, char *out, size_t cap) {
    if (!out || cap < 8u) return;
    unsigned r = (unsigned)(ig_clampf(c.r, 0.0f, 1.0f) * 255.0f + 0.5f);
    unsigned g = (unsigned)(ig_clampf(c.g, 0.0f, 1.0f) * 255.0f + 0.5f);
    unsigned b = (unsigned)(ig_clampf(c.b, 0.0f, 1.0f) * 255.0f + 0.5f);
    if (include_alpha && cap >= 10u) {
        unsigned a = (unsigned)(ig_clampf(c.a, 0.0f, 1.0f) * 255.0f + 0.5f);
        snprintf(out, cap, "#%02X%02X%02X%02X", r, g, b, a);
    } else {
        snprintf(out, cap, "#%02X%02X%02X", r, g, b);
    }
}

static int w4_hex_nib(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

bool ig_color_parse_hex(const char *hex, ig_rgba_t *out) {
    if (!hex || !out) return false;
    while (*hex == ' ' || *hex == '\t') hex++;
    if (*hex == '#') hex++;
    size_t n = 0u;
    while (w4_hex_nib(hex[n]) >= 0) n++;
    if (n != 6u && n != 8u) return false;
    int r = (w4_hex_nib(hex[0]) << 4) | w4_hex_nib(hex[1]);
    int g = (w4_hex_nib(hex[2]) << 4) | w4_hex_nib(hex[3]);
    int b = (w4_hex_nib(hex[4]) << 4) | w4_hex_nib(hex[5]);
    int a = (n == 8u) ? ((w4_hex_nib(hex[6]) << 4) | w4_hex_nib(hex[7])) : 255;
    *out = ig_rgba((float)r / 255.0f, (float)g / 255.0f, (float)b / 255.0f, (float)a / 255.0f);
    return true;
}

typedef struct w4_cp_rt w4_cp_rt_t;

typedef struct {
    ig_alloc_t  alloc;
    w4_cp_rt_t *rt;
    ig_rgba_t   col;
} w4_cp_sw_ud_t;

struct w4_cp_rt {
    ig_alloc_t alloc;
    ig_node_t  root;
    ig_node_t  sv_box;
    ig_node_t  sv_thumb;
    ig_node_t  sv_thumb_inner;
    ig_node_t  hue_bar;
    ig_node_t  hue_thumb;
    ig_node_t  hue_thumb_inner;
    ig_node_t  alpha_bar;
    ig_node_t  alpha_grad;
    ig_node_t  alpha_thumb;
    ig_node_t  alpha_thumb_inner;
    ig_node_t  preview;
    ig_node_t  hex_box;
    ig_node_t  hex_txt;
    ig_sig_t   color_sig;
    float      hue;
    float      sat;
    float      val;
    float      alpha;
    bool       show_alpha;
    bool       editing_hex;
    char       hex_buf[16];
    size_t     hex_len;
    bool       in_write;
    void     (*on_change)(ig_ctx_t *ctx, ig_rgba_t color, void *ud);
    void      *ud;
};

static void w4_cp_sw_free(void *ud) {
    w4_cp_sw_ud_t *u = (w4_cp_sw_ud_t *)ud;
    if (!u) return;
    ig_alloc_t a = u->alloc;
    ig_mem_free(&a, u);
}

static void w4_cp_free(void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt);
}

static void w4_cp_sync_visuals(ig_ctx_t *ctx, w4_cp_rt_t *rt) {
    ig_rgba_t c = ig_color_hsv_to_rgb(rt->hue, rt->sat, rt->val, rt->show_alpha ? rt->alpha : 1.0f);
    ig_rgba_t pure_hue = ig_color_hsv_to_rgb(rt->hue, 1.0f, 1.0f, 1.0f);

    if (ig_node_is_alive(ctx, rt->sv_box)) {
        ig_node_set_bg_color(ctx, rt->sv_box, pure_hue);
    }
    ig_rgba_t ring_dark  = ig_color_hsv_to_rgb(0.0f, 0.0f, 0.06f, 1.0f);
    ig_rgba_t ring_light = ig_color_hsv_to_rgb(0.0f, 0.0f, 0.98f, 1.0f);
    if (ig_node_is_alive(ctx, rt->sv_thumb)) {
        ig_style_t st = *ig_node_get_style(ctx, rt->sv_thumb);
        st.use_paint_slide = true;
        st.paint_slide_x   = rt->sat;
        st.paint_slide_y   = rt->val;
        st.bg_kind         = IG_BG_SOLID;
        st.bg_tok          = IG_TOK_NONE;
        st.bg_color        = ring_light;
        st.border_w        = 2.0f;
        st.border_tok      = IG_TOK_NONE;
        st.border_color    = ring_dark;
        ig_node_set_style(ctx, rt->sv_thumb, &st);
    }
    if (ig_node_is_alive(ctx, rt->sv_thumb_inner)) {
        ig_style_t ist = *ig_node_get_style(ctx, rt->sv_thumb_inner);
        ist.bg_kind      = IG_BG_SOLID;
        ist.bg_tok       = IG_TOK_NONE;
        ist.bg_color     = ig_rgba_a(c, 1.0f);
        ist.border_w     = 2.0f;
        ist.border_tok   = IG_TOK_NONE;
        ist.border_color = ring_light;
        ig_node_set_style(ctx, rt->sv_thumb_inner, &ist);
    }
    if (ig_node_is_alive(ctx, rt->hue_thumb)) {
        ig_style_t st = *ig_node_get_style(ctx, rt->hue_thumb);
        st.use_paint_slide = true;
        st.paint_slide_x   = ig_clampf(rt->hue / 360.0f, 0.0f, 1.0f);
        st.paint_slide_y   = 0.0f;
        st.bg_kind         = IG_BG_SOLID;
        st.bg_tok          = IG_TOK_NONE;
        st.bg_color        = ring_light;
        st.border_w        = 2.0f;
        st.border_tok      = IG_TOK_NONE;
        st.border_color    = ring_dark;
        ig_node_set_style(ctx, rt->hue_thumb, &st);
    }
    if (ig_node_is_alive(ctx, rt->hue_thumb_inner)) {
        ig_style_t ist = *ig_node_get_style(ctx, rt->hue_thumb_inner);
        ist.bg_kind      = IG_BG_SOLID;
        ist.bg_tok       = IG_TOK_NONE;
        ist.bg_color     = pure_hue;
        ist.border_w     = 2.0f;
        ist.border_tok   = IG_TOK_NONE;
        ist.border_color = ring_light;
        ig_node_set_style(ctx, rt->hue_thumb_inner, &ist);
    }
    if (rt->show_alpha && ig_node_is_alive(ctx, rt->alpha_grad)) {
        ig_style_t st = *ig_node_get_style(ctx, rt->alpha_grad);
        st.bg_kind            = IG_BG_LINEAR_GRAD;
        st.bg_tok             = IG_TOK_NONE;
        st.grad_angle_deg     = 0.0f;
        st.grad_stop_count    = 2u;
        st.grad_stops[0].pos   = 0.0f;
        st.grad_stops[0].color = ig_rgba_a(c, 0.0f);
        st.grad_stops[1].pos   = 1.0f;
        st.grad_stops[1].color = ig_rgba_a(c, 1.0f);
        ig_node_set_style(ctx, rt->alpha_grad, &st);
    }
    if (rt->show_alpha && ig_node_is_alive(ctx, rt->alpha_thumb)) {
        ig_style_t st = *ig_node_get_style(ctx, rt->alpha_thumb);
        st.use_paint_slide = true;
        st.paint_slide_x   = rt->alpha;
        st.paint_slide_y   = 0.0f;
        st.bg_kind         = IG_BG_SOLID;
        st.bg_tok          = IG_TOK_NONE;
        st.bg_color        = ring_light;
        st.border_w        = 2.0f;
        st.border_tok      = IG_TOK_NONE;
        st.border_color    = ring_dark;
        ig_node_set_style(ctx, rt->alpha_thumb, &st);
    }
    if (rt->show_alpha && ig_node_is_alive(ctx, rt->alpha_thumb_inner)) {
        ig_style_t ist = *ig_node_get_style(ctx, rt->alpha_thumb_inner);
        ist.bg_kind      = IG_BG_SOLID;
        ist.bg_tok       = IG_TOK_NONE;
        ist.bg_color     = ig_rgba_a(c, 1.0f);
        ist.border_w     = 2.0f;
        ist.border_tok   = IG_TOK_NONE;
        ist.border_color = ring_light;
        ig_node_set_style(ctx, rt->alpha_thumb_inner, &ist);
    }
    if (ig_node_is_alive(ctx, rt->preview)) {
        ig_node_set_bg_color(ctx, rt->preview, c);
    }
    char hbuf[16];
    if (rt->editing_hex) {
        snprintf(hbuf, sizeof(hbuf), "%s", rt->hex_buf);
    } else {
        ig_color_format_hex(c, rt->show_alpha, hbuf, sizeof(hbuf));
    }
    if (ig_node_is_alive(ctx, rt->hex_txt)) {
        ig_node_set_text_paint_only(ctx, rt->hex_txt, hbuf);
    }
    if (ig_node_is_alive(ctx, rt->hex_box)) {
        ig_a11y_set_value_str(ctx, rt->hex_box, hbuf);
    }
}

static void w4_cp_emit(ig_ctx_t *ctx, w4_cp_rt_t *rt) {
    ig_node_t root = rt->root;
    void (*cb)(ig_ctx_t *, ig_rgba_t, void *) = rt->on_change;
    void *cud = rt->ud;
    ig_rgba_t c = ig_color_hsv_to_rgb(rt->hue, rt->sat, rt->val, rt->show_alpha ? rt->alpha : 1.0f);
    rt->in_write = true;
    if (!ig_sig_is_null(rt->color_sig)) ig_sig_set_rgba(ctx, rt->color_sig, c);
    if (!ig_node_is_alive(ctx, root)) return;
    rt->in_write = false;
    w4_cp_sync_visuals(ctx, rt);
    if (cb && ig_node_is_alive(ctx, root)) {
        cb(ctx, c, cud);
    }
}

static void w4_cp_sync_effect(ig_ctx_t *ctx, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    if (!rt || ig_sig_is_null(rt->color_sig)) return;
    ig_rgba_t c = ig_sig_get_rgba(ctx, rt->color_sig);
    if (!rt->in_write) {
        float h = 0.0f, s = 0.0f, v = 0.0f;
        ig_color_rgb_to_hsv(c, &h, &s, &v);
        if (s > 1e-3f && v > 1e-3f) rt->hue = h;
        rt->sat   = s;
        rt->val   = v;
        rt->alpha = c.a;
    }
    w4_cp_sync_visuals(ctx, rt);
}

static void w4_cp_sv_apply(ig_ev_t *ev, w4_cp_rt_t *rt) {
    ig_rect_t r = ig_node_rect(ev->ctx, rt->sv_box);
    if (r.w <= 1.0f || r.h <= 1.0f) return;
    rt->sat = ig_clampf((ev->x - r.x) / r.w, 0.0f, 1.0f);
    rt->val = ig_clampf(1.0f - (ev->y - r.y) / r.h, 0.0f, 1.0f);
    rt->editing_hex = false;
    w4_cp_emit(ev->ctx, rt);
}

static void w4_cp_sv_down(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    ig_pointer_capture(ev->ctx, rt->sv_box);
    ig_focus_set(ev->ctx, rt->sv_box);
    w4_cp_sv_apply(ev, rt);
}
static void w4_cp_sv_move(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->sv_box)) w4_cp_sv_apply(ev, rt);
}
static void w4_cp_sv_up(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->sv_box)) ig_pointer_release(ev->ctx);
}
static void w4_cp_sv_key(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    float d = (ev->mods & IG_MOD_SHIFT) ? 0.10f : 0.02f;
    if (ev->key == IG_KEY_LEFT)       rt->sat = ig_clampf(rt->sat - d, 0.0f, 1.0f);
    else if (ev->key == IG_KEY_RIGHT) rt->sat = ig_clampf(rt->sat + d, 0.0f, 1.0f);
    else if (ev->key == IG_KEY_UP)    rt->val = ig_clampf(rt->val + d, 0.0f, 1.0f);
    else if (ev->key == IG_KEY_DOWN)  rt->val = ig_clampf(rt->val - d, 0.0f, 1.0f);
    else return;
    w4_cp_emit(ev->ctx, rt);
    ev->prevent_default = true;
}

static void w4_cp_hue_apply(ig_ev_t *ev, w4_cp_rt_t *rt) {
    ig_rect_t r = ig_node_rect(ev->ctx, rt->hue_bar);
    if (r.w <= 1.0f) return;
    rt->hue = ig_clampf((ev->x - r.x) / r.w, 0.0f, 1.0f) * 359.9f;
    rt->editing_hex = false;
    w4_cp_emit(ev->ctx, rt);
}
static void w4_cp_hue_down(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    ig_pointer_capture(ev->ctx, rt->hue_bar);
    ig_focus_set(ev->ctx, rt->hue_bar);
    w4_cp_hue_apply(ev, rt);
}
static void w4_cp_hue_move(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->hue_bar)) w4_cp_hue_apply(ev, rt);
}
static void w4_cp_hue_up(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->hue_bar)) ig_pointer_release(ev->ctx);
}
static void w4_cp_hue_key(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    float d = (ev->mods & IG_MOD_SHIFT) ? 30.0f : 5.0f;
    if (ev->key == IG_KEY_LEFT || ev->key == IG_KEY_DOWN)       rt->hue = fmodf(rt->hue - d + 360.0f, 360.0f);
    else if (ev->key == IG_KEY_RIGHT || ev->key == IG_KEY_UP)   rt->hue = fmodf(rt->hue + d, 360.0f);
    else return;
    w4_cp_emit(ev->ctx, rt);
    ev->prevent_default = true;
}

static void w4_cp_alpha_apply(ig_ev_t *ev, w4_cp_rt_t *rt) {
    ig_rect_t r = ig_node_rect(ev->ctx, rt->alpha_bar);
    if (r.w <= 1.0f) return;
    rt->alpha = ig_clampf((ev->x - r.x) / r.w, 0.0f, 1.0f);
    rt->editing_hex = false;
    w4_cp_emit(ev->ctx, rt);
}
static void w4_cp_alpha_down(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    ig_pointer_capture(ev->ctx, rt->alpha_bar);
    ig_focus_set(ev->ctx, rt->alpha_bar);
    w4_cp_alpha_apply(ev, rt);
}
static void w4_cp_alpha_move(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->alpha_bar)) w4_cp_alpha_apply(ev, rt);
}
static void w4_cp_alpha_up(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->alpha_bar)) ig_pointer_release(ev->ctx);
}
static void w4_cp_alpha_key(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    float d = (ev->mods & IG_MOD_SHIFT) ? 0.10f : 0.02f;
    if (ev->key == IG_KEY_LEFT || ev->key == IG_KEY_DOWN)       rt->alpha = ig_clampf(rt->alpha - d, 0.0f, 1.0f);
    else if (ev->key == IG_KEY_RIGHT || ev->key == IG_KEY_UP)   rt->alpha = ig_clampf(rt->alpha + d, 0.0f, 1.0f);
    else return;
    w4_cp_emit(ev->ctx, rt);
    ev->prevent_default = true;
}

static void w4_cp_hex_commit(ig_ctx_t *ctx, w4_cp_rt_t *rt) {
    if (!rt->editing_hex) return;
    char tmp[16];
    snprintf(tmp, sizeof(tmp), "%s", rt->hex_buf);
    rt->editing_hex = false;
    rt->hex_buf[0]  = '\0';
    rt->hex_len     = 0u;
    ig_rgba_t parsed;
    if (ig_color_parse_hex(tmp, &parsed)) {
        float h = 0.0f, s = 0.0f, v = 0.0f;
        ig_color_rgb_to_hsv(parsed, &h, &s, &v);
        if (s > 1e-3f && v > 1e-3f) rt->hue = h;
        rt->sat = s;
        rt->val = v;
        if (rt->show_alpha) rt->alpha = parsed.a;
        w4_cp_emit(ctx, rt);
    } else {
        w4_cp_sync_visuals(ctx, rt);
    }
}

static void w4_cp_hex_text(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    if (!ev->text[0]) return;
    size_t max_len = rt->show_alpha ? 9u : 7u;
    for (const char *p = ev->text; *p; p++) {
        char c = *p;
        bool ok = (c == '#') || (w4_hex_nib(c) >= 0);
        if (!ok) continue;
        if (!rt->editing_hex) {
            rt->editing_hex = true;
            rt->hex_len = 0u;
            rt->hex_buf[0] = '\0';
        }
        if (rt->hex_len < max_len && rt->hex_len + 1u < sizeof(rt->hex_buf)) {
            rt->hex_buf[rt->hex_len++] = (char)toupper((unsigned char)c);
            rt->hex_buf[rt->hex_len]   = '\0';
        }
    }
    if (rt->editing_hex) {
        w4_cp_sync_visuals(ev->ctx, rt);
        ev->prevent_default = true;
    }
}

static void w4_cp_hex_key(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    if (ev->key == IG_KEY_ENTER) {
        w4_cp_hex_commit(ev->ctx, rt);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_ESCAPE && rt->editing_hex) {
        rt->editing_hex = false;
        rt->hex_buf[0]  = '\0';
        rt->hex_len     = 0u;
        w4_cp_sync_visuals(ev->ctx, rt);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_BACKSPACE) {
        if (!rt->editing_hex) {
            ig_rgba_t c = ig_color_hsv_to_rgb(rt->hue, rt->sat, rt->val, rt->alpha);
            ig_color_format_hex(c, rt->show_alpha, rt->hex_buf, sizeof(rt->hex_buf));
            rt->hex_len = strlen(rt->hex_buf);
            rt->editing_hex = true;
        }
        if (rt->hex_len > 0u) rt->hex_buf[--rt->hex_len] = '\0';
        w4_cp_sync_visuals(ev->ctx, rt);
        ev->prevent_default = true;
    }
}

static void w4_cp_hex_blur(ig_ev_t *ev, void *ud)  { w4_cp_hex_commit(ev->ctx, (w4_cp_rt_t *)ud); }
static void w4_cp_hex_click(ig_ev_t *ev, void *ud) { ig_focus_set(ev->ctx, ((w4_cp_rt_t *)ud)->hex_box); }

static void w4_cp_sw_click(ig_ev_t *ev, void *ud) {
    w4_cp_sw_ud_t *u = (w4_cp_sw_ud_t *)ud;
    if (!u || !u->rt) return;
    w4_cp_rt_t *rt = u->rt;
    float h = 0.0f, s = 0.0f, v = 0.0f;
    ig_color_rgb_to_hsv(u->col, &h, &s, &v);
    if (s > 1e-3f && v > 1e-3f) rt->hue = h;
    rt->sat = s;
    rt->val = v;
    if (rt->show_alpha) rt->alpha = u->col.a;
    rt->editing_hex = false;
    w4_cp_emit(ev->ctx, rt);
    ev->stop_propagation = true;
}

static void w4_cp_sw_key(ig_ev_t *ev, void *ud) {
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        w4_cp_sw_click(ev, ud);
        ev->prevent_default = true;
    }
}

ig_node_t ig_build_color_picker(ig_ctx_t *ctx, const ig_color_picker_t *spec) {
    ig_node_t root = ig_build_box(ctx, &(const ig_box_t){
                    .dir = IG_DIR_COL, .gap = ig_rem(0.55f), .pad = ig_pad_rem(0.85f),
            .w = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
                    .bg_tok = IG_TOK_SURFACE_CARD, .border_w = 0.0f,
            .radius_rem = 0.55f, .elev = IG_ELEV_1, .inner_rim = 0.145f,
        .role       = IG_A11Y_ROLE_GROUP,
        .a11y_label = (spec && spec->a11y_label && spec->a11y_label[0])
                    ? spec->a11y_label
                    : ((spec && spec->label && spec->label[0]) ? spec->label : "Color picker"),
    });
    if (!spec || ig_node_is_null(root)) return root;

    ig_rgba_t init_c = !ig_sig_is_null(spec->color)
                     ? ig_sig_get_rgba(ctx, spec->color)
                     : ctx->tokens.accent;
    float ih = 0.0f, is = 0.0f, iv = 0.0f;
    ig_color_rgb_to_hsv(init_c, &ih, &is, &iv);

    ig_builder_push(ctx, root);
    if (spec->label && spec->label[0]) {
        ig_build_text(ctx, spec->label, &(const ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
        });
    }

    /* 1. 2D Analytical HSV Saturation/Value Plane (layered linear gradients -> 0 shader hitch!) */
    ig_node_t sv_box = ig_build_box(ctx, &(const ig_box_t){
                    .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_rem(9.0f),
            .min_h = ig_rem(6.0f), .clip_overflow = true, .cursor = IG_CURSOR_CROSSHAIR,
                    .bg_color   = ig_color_hsv_to_rgb(ih, 1.0f, 1.0f, 1.0f),
            .border_tok = IG_TOK_FG_SECONDARY, .border_w = 1.0f, .radius_rem = 0.40f,
        .role       = IG_A11Y_ROLE_SLIDER,
        .a11y_label = "Saturation and brightness plane",
    });
    ig_a11y_set_states(ctx, sv_box, IG_A11Y_STATE_FOCUSABLE, true);
    ig_builder_push(ctx, sv_box);

    /* Horizontal white -> transparent saturation gradient (angle = 0 deg) */
    ig_node_t sat_grad = ig_build_box(ctx, &(const ig_box_t){
        .w = ig_pct(100.0f), .h = ig_pct(100.0f),
    });
    {
        uint32_t sidx = 0u;
        if (ig_node_resolve(ctx, sat_grad, &sidx)) {
            ctx->nodes.layout_hot[sidx].pos = (uint8_t)IG_POS_ABSOLUTE;
            ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, sidx);
            if (lx) { lx->inset_x = ig_px(0.0f); lx->inset_y = ig_px(0.0f); }
        }
        ig_style_t st = ig_style_default();
        st.bg_kind            = IG_BG_LINEAR_GRAD;
        st.grad_angle_deg     = 0.0f;
        st.grad_stop_count    = 2u;
        st.grad_stops[0].pos   = 0.0f;
        st.grad_stops[0].color = ig_color_hsv_to_rgb(0.0f, 0.0f, 1.0f, 1.0f);
        st.grad_stops[1].pos   = 1.0f;
        st.grad_stops[1].color = ig_color_hsv_to_rgb(0.0f, 0.0f, 1.0f, 0.0f);
        ig_node_set_style(ctx, sat_grad, &st);
        ig_node_set_pointer_events(ctx, sat_grad, IG_PE_NONE);
        ig_a11y_set_states(ctx, sat_grad, IG_A11Y_STATE_HIDDEN, true);
    }

    /* Vertical transparent -> black value gradient (angle = 90 deg) */
    ig_node_t val_grad = ig_build_box(ctx, &(const ig_box_t){
        .w = ig_pct(100.0f), .h = ig_pct(100.0f),
        .z_index = 1,
    });
    {
        uint32_t vidx = 0u;
        if (ig_node_resolve(ctx, val_grad, &vidx)) {
            ctx->nodes.layout_hot[vidx].pos = (uint8_t)IG_POS_ABSOLUTE;
            ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, vidx);
            if (lx) { lx->inset_x = ig_px(0.0f); lx->inset_y = ig_px(0.0f); }
        }
        ig_style_t st = ig_style_default();
        st.bg_kind            = IG_BG_LINEAR_GRAD;
        st.grad_angle_deg     = 90.0f;
        st.grad_stop_count    = 2u;
        st.grad_stops[0].pos   = 0.0f;
        st.grad_stops[0].color = ig_color_hsv_to_rgb(0.0f, 0.0f, 0.0f, 0.0f);
        st.grad_stops[1].pos   = 1.0f;
        st.grad_stops[1].color = ig_color_hsv_to_rgb(0.0f, 0.0f, 0.0f, 1.0f);
        st.z_index            = 1;
        ig_node_set_style(ctx, val_grad, &st);
        ig_node_set_pointer_events(ctx, val_grad, IG_PE_NONE);
        ig_a11y_set_states(ctx, val_grad, IG_A11Y_STATE_HIDDEN, true);
    }

    /* SV reticle positioned paint-only via paint_slide_x / paint_slide_y */
    ig_node_t sv_lane = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                    .align_x = IG_START, .align_y = IG_END,
        .z_index = 2,
    });
    {
        uint32_t lidx = 0u;
        if (ig_node_resolve(ctx, sv_lane, &lidx)) {
            ctx->nodes.layout_hot[lidx].pos = (uint8_t)IG_POS_ABSOLUTE;
            ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, lidx);
            if (lx) { lx->inset_x = ig_px(0.0f); lx->inset_y = ig_px(0.0f); }
        }
        ig_node_set_pointer_events(ctx, sv_lane, IG_PE_NONE);
        ig_a11y_set_states(ctx, sv_lane, IG_A11Y_STATE_HIDDEN, true);
    }
    ig_builder_push(ctx, sv_lane);
    ig_node_t sv_thumb = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .w = ig_rem(1.10f), .h = ig_rem(1.10f), .pad = ig_pad_px(2.0f),
                    .no_shrink = true,
        .radius_rem = 0.55f, .elev = IG_ELEV_1,
    });
    ig_node_set_pointer_events(ctx, sv_thumb, IG_PE_NONE);
    ig_a11y_set_states(ctx, sv_thumb, IG_A11Y_STATE_HIDDEN, true);
    ig_builder_push(ctx, sv_thumb);
    ig_node_t sv_thumb_inner = ig_build_box(ctx, &(const ig_box_t){
        .w = ig_pct(100.0f), .h = ig_pct(100.0f),
        .radius_rem = 0.45f,
    });
    ig_node_set_pointer_events(ctx, sv_thumb_inner, IG_PE_NONE);
    ig_a11y_set_states(ctx, sv_thumb_inner, IG_A11Y_STATE_HIDDEN, true);
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    /* 2. Hue Rainbow Slider (two 4-stop gradients covering 0..180 and 180..360 deg) */
    ig_node_t hue_bar = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                    .w = ig_pct(100.0f), .h = ig_rem(2.05f), .min_h = ig_rem(2.05f),
                    .cursor = IG_CURSOR_POINTER,
        .role       = IG_A11Y_ROLE_SLIDER,
        .a11y_label = "Hue",
    });
    ig_a11y_set_states(ctx, hue_bar, IG_A11Y_STATE_FOCUSABLE, true);
    ig_builder_push(ctx, hue_bar);

    ig_node_t hrail = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .h = ig_rem(0.70f),
                    .clip_overflow = true,
        .border_tok = IG_TOK_FG_SECONDARY, .border_w = 1.0f, .radius_rem = 0.35f,
    });
    ig_node_set_pointer_events(ctx, hrail, IG_PE_NONE);
    ig_builder_push(ctx, hrail);
    for (int half = 0; half < 2; half++) {
        ig_node_t seg = ig_build_box(ctx, &(const ig_box_t){
            .w = ig_pct(50.0f), .h = ig_pct(100.0f),
        });
        ig_style_t st = ig_style_default();
        st.bg_kind         = IG_BG_LINEAR_GRAD;
        st.grad_angle_deg  = 0.0f;
        st.grad_stop_count = 4u;
        float base_h = half == 0 ? 0.0f : 180.0f;
        for (int k = 0; k < 4; k++) {
            st.grad_stops[k].pos   = (float)k / 3.0f;
            st.grad_stops[k].color = ig_color_hsv_to_rgb(base_h + (float)k * 60.0f, 1.0f, 1.0f, 1.0f);
        }
        ig_node_set_style(ctx, seg, &st);
        ig_node_set_pointer_events(ctx, seg, IG_PE_NONE);
        ig_a11y_set_states(ctx, seg, IG_A11Y_STATE_HIDDEN, true);
    }
    ig_builder_pop(ctx);

    ig_node_t hlane = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                    .align_x = IG_START, .align_y = IG_CENTER,
        .z_index = 2,
    });
    {
        uint32_t lidx = 0u;
        if (ig_node_resolve(ctx, hlane, &lidx)) {
            ctx->nodes.layout_hot[lidx].pos = (uint8_t)IG_POS_ABSOLUTE;
            ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, lidx);
            if (lx) { lx->inset_x = ig_px(0.0f); lx->inset_y = ig_px(0.0f); }
        }
        ig_node_set_pointer_events(ctx, hlane, IG_PE_NONE);
        ig_a11y_set_states(ctx, hlane, IG_A11Y_STATE_HIDDEN, true);
    }
    ig_builder_push(ctx, hlane);
    ig_node_t hue_thumb = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .w = ig_rem(1.10f), .h = ig_rem(1.10f), .pad = ig_pad_px(2.0f),
                    .no_shrink = true,
        .radius_rem = 0.55f, .elev = IG_ELEV_1,
    });
    ig_node_set_pointer_events(ctx, hue_thumb, IG_PE_NONE);
    ig_a11y_set_states(ctx, hue_thumb, IG_A11Y_STATE_HIDDEN, true);
    ig_builder_push(ctx, hue_thumb);
    ig_node_t hue_thumb_inner = ig_build_box(ctx, &(const ig_box_t){
        .w = ig_pct(100.0f), .h = ig_pct(100.0f),
        .radius_rem = 0.45f,
    });
    ig_node_set_pointer_events(ctx, hue_thumb_inner, IG_PE_NONE);
    ig_a11y_set_states(ctx, hue_thumb_inner, IG_A11Y_STATE_HIDDEN, true);
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    /* 3. Optional Alpha Slider */
    ig_node_t alpha_bar = IG_NODE_NULL, alpha_grad = IG_NODE_NULL;
    ig_node_t alpha_thumb = IG_NODE_NULL, alpha_thumb_inner = IG_NODE_NULL;
    if (spec->show_alpha) {
        alpha_bar = ig_build_box(ctx, &(const ig_box_t){
            .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                        .w = ig_pct(100.0f), .h = ig_rem(2.05f), .min_h = ig_rem(2.05f),
                        .cursor = IG_CURSOR_POINTER,
            .role       = IG_A11Y_ROLE_SLIDER,
            .a11y_label = "Alpha opacity",
        });
        ig_a11y_set_states(ctx, alpha_bar, IG_A11Y_STATE_FOCUSABLE, true);
        ig_builder_push(ctx, alpha_bar);
        alpha_grad = ig_build_box(ctx, &(const ig_box_t){
            .w = ig_pct(100.0f), .h = ig_rem(0.70f), .clip_overflow = true,
            .border_tok = IG_TOK_FG_SECONDARY, .border_w = 1.0f, .radius_rem = 0.35f,
        });
        ig_node_set_pointer_events(ctx, alpha_grad, IG_PE_NONE);

        ig_node_t alane = ig_build_box(ctx, &(const ig_box_t){
            .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                        .align_x = IG_START, .align_y = IG_CENTER,
            .z_index = 2,
        });
        {
            uint32_t lidx = 0u;
            if (ig_node_resolve(ctx, alane, &lidx)) {
                ctx->nodes.layout_hot[lidx].pos = (uint8_t)IG_POS_ABSOLUTE;
                ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, lidx);
                if (lx) { lx->inset_x = ig_px(0.0f); lx->inset_y = ig_px(0.0f); }
            }
            ig_node_set_pointer_events(ctx, alane, IG_PE_NONE);
            ig_a11y_set_states(ctx, alane, IG_A11Y_STATE_HIDDEN, true);
        }
        ig_builder_push(ctx, alane);
        alpha_thumb = ig_build_box(ctx, &(const ig_box_t){
            .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .w = ig_rem(1.10f), .h = ig_rem(1.10f), .pad = ig_pad_px(2.0f),
                        .no_shrink = true,
            .radius_rem = 0.55f, .elev = IG_ELEV_1,
        });
        ig_node_set_pointer_events(ctx, alpha_thumb, IG_PE_NONE);
        ig_a11y_set_states(ctx, alpha_thumb, IG_A11Y_STATE_HIDDEN, true);
        ig_builder_push(ctx, alpha_thumb);
        alpha_thumb_inner = ig_build_box(ctx, &(const ig_box_t){
            .w = ig_pct(100.0f), .h = ig_pct(100.0f),
            .radius_rem = 0.45f,
        });
        ig_node_set_pointer_events(ctx, alpha_thumb_inner, IG_PE_NONE);
        ig_a11y_set_states(ctx, alpha_thumb_inner, IG_A11Y_STATE_HIDDEN, true);
        ig_builder_pop(ctx);
        ig_builder_pop(ctx);
        ig_builder_pop(ctx);
    }

    /* 4. Live Preview + Editable #RRGGBB Hex Field */
    ig_node_t hrow = ig_build_row(ctx, &(const ig_row_t){
        .gap = ig_rem(0.50f), .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f),
        .stack_below_bp = IG_BELOW_BP(IG_BP_SM),
    });
    ig_builder_push(ctx, hrow);
    ig_node_t preview = ig_build_box(ctx, &(const ig_box_t){
        .w = ig_rem(2.35f), .h = ig_rem(2.35f), .no_shrink = true,
        .bg_color = init_c, .border_tok = IG_TOK_FG_SECONDARY,
                    .border_w = 1.0f, .radius_rem = 0.35f,
    });
    ig_node_t hex_box = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                    .pad = ig_pad_xy_rem(0.55f, 0.35f),
                    .w = ig_grow(1.0f), .min_w = ig_rem(6.2f), .min_h = ig_rem(2.35f),
                    .cursor = IG_CURSOR_TEXT,
        .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.35f,
        .role       = IG_A11Y_ROLE_TEXTBOX,
        .a11y_label = "Hex color code",
    });
    ig_a11y_set_states(ctx, hex_box, IG_A11Y_STATE_FOCUSABLE, true);
    ig_builder_push(ctx, hex_box);
    ig_node_t hex_txt = ig_build_text(ctx, "#00A3D9FF", &(const ig_text_t){
        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_PRIMARY,
        .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true, .fixed_box = true,
    });
    ig_node_set_text_dyn_flag(ctx, hex_txt, IG_TEXT_DYN_INPUT_FIXED, true);
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    w4_cp_rt_t *rt = (w4_cp_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_cp_rt_t));
    if (rt) {
        rt->alloc             = ctx->alloc;
        rt->root              = root;
        rt->sv_box            = sv_box;
        rt->sv_thumb          = sv_thumb;
        rt->sv_thumb_inner    = sv_thumb_inner;
        rt->hue_bar           = hue_bar;
        rt->hue_thumb         = hue_thumb;
        rt->hue_thumb_inner   = hue_thumb_inner;
        rt->alpha_bar         = alpha_bar;
        rt->alpha_grad        = alpha_grad;
        rt->alpha_thumb       = alpha_thumb;
        rt->alpha_thumb_inner = alpha_thumb_inner;
        rt->preview           = preview;
        rt->hex_box     = hex_box;
        rt->hex_txt     = hex_txt;
        rt->color_sig   = spec->color;
        rt->hue         = ih;
        rt->sat         = is;
        rt->val         = iv;
        rt->alpha       = init_c.a;
        rt->show_alpha  = spec->show_alpha;
        rt->on_change   = spec->on_change;
        rt->ud          = spec->ud;
    }

    /* 5. Swatch Palette Row (wrapping cleanly at 310px!) */
    ig_rgba_t def_sw[8];
    const ig_rgba_t *sws = spec->swatches;
    uint32_t sw_cnt = spec->swatch_count;
    if (!sws || sw_cnt == 0u) {
        static const float k_def_hues[8] = { 195.0f, 225.0f, 265.0f, 330.0f, 10.0f, 35.0f, 145.0f, 175.0f };
        for (uint32_t k = 0u; k < 8u; k++) {
            def_sw[k] = ig_color_hsv_to_rgb(k_def_hues[k], 0.80f, 0.85f, 1.0f);
        }
        sws    = def_sw;
        sw_cnt = 8u;
    }

    ig_node_t sw_row = ig_build_row(ctx, &(const ig_row_t){
        .gap = ig_rem(0.32f), .wrap = true, .w = ig_pct(100.0f),
    });
    ig_builder_push(ctx, sw_row);
    bool split_halves = (sw_cnt >= 6u && (sw_cnt % 2u) == 0u);
    uint32_t half_cnt = split_halves ? (sw_cnt / 2u) : sw_cnt;
    uint32_t grp_cnt  = split_halves ? 2u : 1u;
    for (uint32_t g = 0u; g < grp_cnt; g++) {
        uint32_t s_start = g * half_cnt;
        uint32_t s_end   = s_start + half_cnt;
        if (split_halves) {
            ig_node_t grp = ig_build_row(ctx, &(const ig_row_t){
                .gap = ig_rem(0.32f), .wrap = true,
            });
            ig_builder_push(ctx, grp);
        }
        for (uint32_t s = s_start; s < s_end; s++) {
            char shx[16], slbl[40];
            ig_color_format_hex(sws[s], false, shx, sizeof(shx));
            snprintf(slbl, sizeof(slbl), "Swatch %s", shx);
            ig_node_t sw = ig_build_box(ctx, &(const ig_box_t){
                .w = ig_rem(2.05f), .h = ig_rem(2.05f),
                            .min_w = ig_rem(2.05f), .min_h = ig_rem(2.05f), .no_shrink = true,
                            .cursor = IG_CURSOR_POINTER,
                .bg_color = sws[s], .border_tok = IG_TOK_FG_SECONDARY,
                            .border_w = 1.0f, .radius_rem = 0.30f,
                .role       = IG_A11Y_ROLE_BUTTON,
                .a11y_label = slbl,
            });
            ig_a11y_set_states(ctx, sw, IG_A11Y_STATE_FOCUSABLE, true);
            if (rt) {
                w4_cp_sw_ud_t *su = (w4_cp_sw_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_cp_sw_ud_t));
                if (su) {
                    su->alloc = ctx->alloc;
                    su->rt    = rt;
                    su->col   = sws[s];
                    ig_on_cleanup(ctx, w4_cp_sw_free, su);
                    ig_node_on(ctx, sw, IG_EV_CLICK,    false, w4_cp_sw_click, su);
                    ig_node_on(ctx, sw, IG_EV_KEY_DOWN, false, w4_cp_sw_key,   su);
                }
            }
        }
        if (split_halves) {
            ig_builder_pop(ctx);
        }
    }
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    if (rt) {
        ig_on_cleanup(ctx, w4_cp_free, rt);
        ig_node_on(ctx, sv_box, IG_EV_POINTER_DOWN,   false, w4_cp_sv_down, rt);
        ig_node_on(ctx, sv_box, IG_EV_POINTER_MOVE,   false, w4_cp_sv_move, rt);
        ig_node_on(ctx, sv_box, IG_EV_POINTER_UP,     false, w4_cp_sv_up,   rt);
        ig_node_on(ctx, sv_box, IG_EV_POINTER_CANCEL, false, w4_cp_sv_up,   rt);
        ig_node_on(ctx, sv_box, IG_EV_KEY_DOWN,       false, w4_cp_sv_key,  rt);

        ig_node_on(ctx, hue_bar, IG_EV_POINTER_DOWN,   false, w4_cp_hue_down, rt);
        ig_node_on(ctx, hue_bar, IG_EV_POINTER_MOVE,   false, w4_cp_hue_move, rt);
        ig_node_on(ctx, hue_bar, IG_EV_POINTER_UP,     false, w4_cp_hue_up,   rt);
        ig_node_on(ctx, hue_bar, IG_EV_POINTER_CANCEL, false, w4_cp_hue_up,   rt);
        ig_node_on(ctx, hue_bar, IG_EV_KEY_DOWN,       false, w4_cp_hue_key,  rt);

        if (spec->show_alpha && !ig_node_is_null(alpha_bar)) {
            ig_node_on(ctx, alpha_bar, IG_EV_POINTER_DOWN,   false, w4_cp_alpha_down, rt);
            ig_node_on(ctx, alpha_bar, IG_EV_POINTER_MOVE,   false, w4_cp_alpha_move, rt);
            ig_node_on(ctx, alpha_bar, IG_EV_POINTER_UP,     false, w4_cp_alpha_up,   rt);
            ig_node_on(ctx, alpha_bar, IG_EV_POINTER_CANCEL, false, w4_cp_alpha_up,   rt);
            ig_node_on(ctx, alpha_bar, IG_EV_KEY_DOWN,       false, w4_cp_alpha_key,  rt);
        }

        ig_node_on(ctx, hex_box, IG_EV_CLICK,      false, w4_cp_hex_click, rt);
        ig_node_on(ctx, hex_box, IG_EV_TEXT_INPUT, false, w4_cp_hex_text,  rt);
        ig_node_on(ctx, hex_box, IG_EV_KEY_DOWN,   false, w4_cp_hex_key,   rt);
        ig_node_on(ctx, hex_box, IG_EV_BLUR,       false, w4_cp_hex_blur,  rt);

        if (!ig_sig_is_null(spec->color)) {
            ig_effect_create(ctx, w4_cp_sync_effect, rt);
        } else {
            w4_cp_sync_visuals(ctx, rt);
        }
    }

    ctx->build_last = root;
    return root;
}
