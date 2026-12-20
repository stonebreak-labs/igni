#include <igniteui/igniteui.h>
#include <igniteui/backends/wasm/iui_wasm.h>

#include <stdio.h>
#include <string.h>

/* Imported JS host functions (implemented in site/ignite_host.js) */
extern void iui_wasm_js_measure_text(uint32_t font_id, float logical_px, float scale,
                                     const char *ptr, int32_t len,
                                     float *out_w, float *out_h);

extern void iui_wasm_js_emit_text(float scale, float lx, float ly, float lw, float lh,
                                  uint32_t font_id, float logical_px,
                                  float r, float g, float b, float a,
                                  float c0, float c1, float c2, float c3,
                                  const char *ptr, int32_t len);

extern void iui_wasm_file_bind(FILE *fp, char *buf, size_t cap);
extern size_t iui_wasm_file_len(const FILE *fp);

/* Flat std430-identical GPU quad buffer (bg + fg + top merged in exact draw order) */
#define WASM_MAX_QUADS 8192u

static iui_quad_t g_bg_quads[2048];
static iui_quad_t g_fg_quads[4096];
static iui_quad_t g_top_quads[2048];
static iui_quad_t g_merged_quads[WASM_MAX_QUADS];
static uint32_t   g_bg_count = 0u;
static uint32_t   g_fg_count = 0u;
static uint32_t   g_top_count = 0u;
static uint32_t   g_merged_count = 0u;
static bool       g_in_top_layer = false;

static float      g_clear_rgba[4] = { 0.06f, 0.07f, 0.09f, 1.0f };
static char       g_scratch[16384];
static iui_app_t  g_app;
static iui_text_measurer_t g_measurer;
static void (*g_make_desc_fn)(iui_app_desc_t *out) = NULL;

void iui_wasm_register_app(void (*make_desc_fn)(iui_app_desc_t *out)) {
    g_make_desc_fn = make_desc_fn;
}

static void wasm_measure_cb(void *ud, uint16_t font_id, float logical_px, float scale,
                            const char *text, int32_t len, float *out_w, float *out_h) {
    (void)ud;
    iui_wasm_js_measure_text((uint32_t)font_id, logical_px, scale, text, len, out_w, out_h);
}

static void wasm_begin_top_layer(void *ud) {
    (void)ud;
    g_in_top_layer = true;
}

static void wasm_push_quad(void *ud, bool fg, const iui_quad_t *q) {
    (void)ud;
    if (!q) return;
    if (g_in_top_layer) {
        if (g_top_count < 2048u) g_top_quads[g_top_count++] = *q;
    } else if (fg) {
        if (g_fg_count < 4096u) g_fg_quads[g_fg_count++] = *q;
    } else {
        if (g_bg_count < 2048u) g_bg_quads[g_bg_count++] = *q;
    }
}

static void wasm_push_curve(void *ud, bool fg, const iui_flow_curve_t *c) {
    (void)ud; (void)fg; (void)c;
}

static void wasm_emit_text(void *ud, float scale,
                           float lx, float ly, float lw, float lh,
                           uint16_t font_id, float logical_px, iui_rgba_t col,
                           const float clip[4], const char *txt, int32_t len) {
    (void)ud;
    if (!txt || len <= 0) return;
    iui_wasm_js_emit_text(scale, lx, ly, lw, lh, (uint32_t)font_id, logical_px,
                          col.r, col.g, col.b, col.a,
                          clip[0], clip[1], clip[2], clip[3], txt, len);
}

/* JS calls back into this export to push each rasterized glyph quad into the active layer */
__attribute__((export_name("iui_wasm_push_glyph_quad")))
void iui_wasm_push_glyph_quad(float x, float y, float w, float h,
                              float u0, float v0, float u1, float v1,
                              float r, float g, float b, float a,
                              float c0, float c1, float c2, float c3) {
    iui_quad_t q;
    memset(&q, 0, sizeof(q));
    q.rect[0] = x; q.rect[1] = y; q.rect[2] = w; q.rect[3] = h;
    q.uv[0] = u0; q.uv[1] = v0; q.uv[2] = u1; q.uv[3] = v1;
    q.fill_rgba[0] = r; q.fill_rgba[1] = g; q.fill_rgba[2] = b; q.fill_rgba[3] = a;
    q.clip_rect[0] = c0; q.clip_rect[1] = c1; q.clip_rect[2] = c2; q.clip_rect[3] = c3;
    q.params[2] = 1.0f; /* kind == 1.0: R8/Alpha glyph atlas quad */
    wasm_push_quad(NULL, true, &q);
}

/* External app hook compiled alongside iui_wasm.c (e.g. gallery_wasm_entry.c) */
extern void iui_wasm_app_entry(void);

__attribute__((export_name("iui_wasm_init")))
int iui_wasm_init(float w, float h, float scale) {
    iui_wasm_app_entry();
    if (!g_make_desc_fn) return 0;
    iui_app_desc_t desc;
    g_make_desc_fn(&desc);
    g_measurer.ud = NULL;
    g_measurer.measure = wasm_measure_cb;
    return iui_app_core_init(&g_app, &desc, &g_measurer, w, h, scale) ? 1 : 0;
}

__attribute__((export_name("iui_wasm_resize")))
void iui_wasm_resize(float w, float h, float scale) {
    iui_app_on_resize(&g_app, w, h, scale);
}

__attribute__((export_name("iui_wasm_pointer_move")))
void iui_wasm_pointer_move(float x, float y) {
    iui_app_on_pointer_motion(&g_app, x, y);
}

__attribute__((export_name("iui_wasm_pointer_button")))
void iui_wasm_pointer_button(uint32_t btn, int pressed, double now_ms) {
    iui_app_on_pointer_button(&g_app, btn, pressed != 0, now_ms);
}

__attribute__((export_name("iui_wasm_scroll")))
void iui_wasm_scroll(float dx, float dy) {
    iui_app_on_scroll(&g_app, dx, dy);
}

__attribute__((export_name("iui_wasm_key")))
int iui_wasm_key(uint32_t key_id, uint32_t mods, int pressed, int is_repeat,
                 const char *text_ptr, int text_len, double now_ms) {
    iui_key_event_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.key = (iui_key_t)key_id;
    ev.mods = mods;
    ev.pressed = pressed != 0;
    ev.is_repeat = is_repeat != 0;
    if (text_ptr && text_len > 0) {
        if (text_len > 31) text_len = 31;
        memcpy(ev.text, text_ptr, (size_t)text_len);
        ev.text_len = text_len;
    }
    return iui_app_on_key(&g_app, &ev, now_ms) ? 1 : 0;
}

__attribute__((export_name("iui_wasm_step_frame")))
int iui_wasm_step_frame(double now_ms) {
    g_bg_count = 0u;
    g_fg_count = 0u;
    g_top_count = 0u;
    g_in_top_layer = false;

    uint32_t pw = (uint32_t)(g_app.in.width * g_app.in.scale + 0.5f);
    uint32_t ph = (uint32_t)(g_app.in.height * g_app.in.scale + 0.5f);
    iui_renderer_t r = {
        .ud              = NULL,
        .width           = pw > 0u ? pw : 1u,
        .height          = ph > 0u ? ph : 1u,
        .begin_top_layer = wasm_begin_top_layer,
        .push_quad       = wasm_push_quad,
        .push_curve      = wasm_push_curve,
        .emit_text       = wasm_emit_text,
    };

    bool anim = iui_app_step_frame(&g_app, &r, now_ms);

    /* Merge bg -> fg -> top into one contiguous std430 buffer for single instanced GPU draw */
    uint32_t out_n = 0u;
    for (uint32_t i = 0; i < g_bg_count && out_n < WASM_MAX_QUADS; i++) g_merged_quads[out_n++] = g_bg_quads[i];
    for (uint32_t i = 0; i < g_fg_count && out_n < WASM_MAX_QUADS; i++) g_merged_quads[out_n++] = g_fg_quads[i];
    for (uint32_t i = 0; i < g_top_count && out_n < WASM_MAX_QUADS; i++) g_merged_quads[out_n++] = g_top_quads[i];
    g_merged_count = out_n;
    g_app.last_quad_count = out_n;

    g_clear_rgba[0] = g_app.theme.bg_dark.r;
    g_clear_rgba[1] = g_app.theme.bg_dark.g;
    g_clear_rgba[2] = g_app.theme.bg_dark.b;
    g_clear_rgba[3] = 1.0f;
    return anim ? 1 : 0;
}

__attribute__((export_name("iui_wasm_quads_ptr")))
const iui_quad_t *iui_wasm_quads_ptr(void) { return g_merged_quads; }

__attribute__((export_name("iui_wasm_quads_count")))
uint32_t iui_wasm_quads_count(void) { return g_merged_count; }

__attribute__((export_name("iui_wasm_clear_rgba_ptr")))
const float *iui_wasm_clear_rgba_ptr(void) { return g_clear_rgba; }

__attribute__((export_name("iui_wasm_cursor")))
uint32_t iui_wasm_cursor(void) { return (uint32_t)g_app.in.want_cursor; }

__attribute__((export_name("iui_wasm_scratch_ptr")))
char *iui_wasm_scratch_ptr(void) { return g_scratch; }

__attribute__((export_name("iui_wasm_set_dark")))
void iui_wasm_set_dark(int is_dark) { iui_app_set_dark(&g_app, is_dark != 0); }

__attribute__((export_name("iui_wasm_set_font")))
void iui_wasm_set_font(uint32_t px) { iui_app_set_font_size(&g_app, (uint16_t)px); }

__attribute__((export_name("iui_wasm_inspector_json")))
int iui_wasm_inspector_json(void) {
    return iui_app_inspector_json(&g_app, g_scratch, sizeof(g_scratch));
}

__attribute__((export_name("iui_wasm_audit_json")))
int iui_wasm_audit_json(void) {
    iui_audit_report_t rep;
    iui_app_audit_last_frame(&g_app, &rep);
    iui_wasm_file_bind(stdout, g_scratch, sizeof(g_scratch));
    iui_audit_print_json(&rep, g_app.in.width, g_app.in.height,
                         g_app.theme.base_font_px, g_app.theme.is_dark, stdout);
    return (int)iui_wasm_file_len(stdout);
}

__attribute__((export_name("iui_wasm_tree_json")))
int iui_wasm_tree_json(void) {
    iui_wasm_file_bind(stdout, g_scratch, sizeof(g_scratch));
    iui_audit_dump_tree_json(&g_app.focus, g_app.in.width, g_app.in.height, stdout);
    return (int)iui_wasm_file_len(stdout);
}
