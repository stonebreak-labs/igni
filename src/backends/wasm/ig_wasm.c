#include <igni/igni.h>
#include <igni/core/ig_version.h>
#include <igni/backends/wasm/ig_wasm.h>

#include <math.h>
#include <stdlib.h>
#include <string.h>

extern uint32_t g_ig_typo_ext_registered;

/* ==================== Imported JS Host Functions (site/igni_host.js) ==================== */

extern float ig_wasm_js_measure_run(uint32_t font_slot, float logical_px, float scale,
                                     float letter_spacing_em, const char *ptr, uint32_t len);

extern void  ig_wasm_js_emit_run(uint32_t font_slot, float logical_px, float scale,
                                  float letter_spacing_em, float x_phys, float y_phys,
                                  float r, float g, float b, float a, float stem_dark,
                                  const char *ptr, uint32_t len);

extern void  ig_wasm_js_a11y_begin(uint32_t focused_raw, uint32_t kb_mode);
extern void  ig_wasm_js_a11y_node(uint32_t node_raw, uint32_t parent_raw,
                                   uint32_t role, uint32_t states, uint32_t heading_level,
                                   float val_now, float val_min, float val_max,
                                   const char *label, uint32_t label_len,
                                   const char *val_str, uint32_t val_str_len,
                                   const char *href, uint32_t href_len,
                                   float x, float y, float w, float h);
extern void  ig_wasm_js_a11y_end(void);
extern void  ig_wasm_js_a11y_focus(uint32_t focused_raw, uint32_t kb_mode);
extern void  ig_wasm_js_on_theme_change(uint32_t preset, uint32_t is_dark);
extern void  ig_wasm_js_on_zoom_change(float zoom);

extern double   ig_wasm_js_now_ms(void);
extern void     ig_wasm_js_clipboard_set(const char *ptr, uint32_t len);
extern void     ig_wasm_js_set_hash(const char *ptr, uint32_t len);
extern void     ig_wasm_js_set_title(const char *ptr, uint32_t len);
extern uint32_t ig_wasm_js_open_url(const char *ptr, uint32_t len);
extern uint32_t ig_wasm_js_resolve_url(const char *url_ptr, uint32_t url_len,
                                       char *out_ptr, uint32_t out_cap);
extern void     ig_wasm_js_router_sync(const char *url_ptr, uint32_t url_len,
                                       const char *title_ptr, uint32_t title_len,
                                       uint32_t mode, uint32_t replace);
extern void     ig_wasm_js_chunk_prefetch(const char *chunk_ptr, uint32_t chunk_len,
                                          const char *entry_ptr, uint32_t entry_len);
extern uint32_t ig_wasm_js_chunk_request(const char *chunk_ptr, uint32_t chunk_len,
                                         const char *entry_ptr, uint32_t entry_len);
extern void     ig_studio_compile_run(const char *src_ptr, uint32_t src_len);

extern void     ig_wasm_js_image_create(uint32_t img_id, const uint8_t *pixels,
                                        uint32_t w, uint32_t h, uint32_t flags);
extern void     ig_wasm_js_image_update(uint32_t img_id, const uint8_t *pixels,
                                        uint32_t w, uint32_t h);
extern void     ig_wasm_js_image_external(uint32_t img_id, uint32_t web_handle_id,
                                          uint32_t w, uint32_t h, uint32_t flags);
extern void     ig_wasm_js_image_destroy(uint32_t img_id);

/* ==================== Shared 256-Byte GPU Quad & Draw Op Stream ==================== */

#define WASM_MAX_QUADS       16384u
#define WASM_MAX_VEC_VERTS   65536u
#define WASM_MAX_VEC_INDICES 196608u
#define WASM_MAX_OPS          4096u
#define WASM_MAX_SHADER_DRAWS 128u
#define WASM_MAX_WINS         16u

typedef struct {
    float rect[4];
    float uv[4];
    float fill_rgba[4];
    float border_rgba[4];
    float clip_rect[4];
    float radii[4];
    float params[4];
    float xform_mat[4];
    float xform_t[4];
    float grad_s0[4];
    float grad_s1[4];
    float grad_s2[4];
    float grad_s3[4];
    float grad_pos[4];
    float extra0[4];
    float extra1[4];
} wasm_gpu_quad_t;

typedef struct {
    uint32_t kind;        /* 0 = QUADS, 1 = VECTOR, 2 = BLUR */
    uint32_t first;
    uint32_t count;
    float    blur_px;
    float    vp_scale_op[4];
    float    clip_rect[4];
    float    xform_mat[4];
    float    xform_t[4];
} wasm_draw_op_t;

_Static_assert(sizeof(wasm_gpu_quad_t) == 256u, "wasm_gpu_quad_t must match QUAD_BYTES=256 in site/igni_host.js");
_Static_assert(sizeof(wasm_draw_op_t) == 80u, "wasm_draw_op_t must match OP_BYTES=80 in site/igni_host.js");

typedef struct {
    bool              active;
    bool              is_popup;
    ig_win_t         handle;
    ig_win_t         parent_win;
    ig_rect_t        anchor;
    float             offset_x;
    float             offset_y;
    float             w;
    float             h;
    ig_render_plan_t plan;
} wasm_win_slot_t;

static wasm_gpu_quad_t g_quads[WASM_MAX_QUADS];
static uint32_t        g_quad_count = 0u;

static ig_vec_vtx_t   g_vec_verts[WASM_MAX_VEC_VERTS];
static uint32_t        g_vec_vtx_count = 0u;
static uint32_t        g_vec_indices[WASM_MAX_VEC_INDICES];
static uint32_t        g_vec_idx_count = 0u;

static wasm_draw_op_t  g_ops[WASM_MAX_OPS];
static uint32_t        g_op_count = 0u;

static float           g_shader_ubos[WASM_MAX_SHADER_DRAWS * 128u];
static uint32_t        g_shader_ubo_count = 0u;

static float           g_clear_rgba[4] = { 0.05f, 0.06f, 0.08f, 1.0f };
static char            g_scratch[4096];

/* 128 KB 16-byte-aligned linear memory sandbox for in-browser Studio guest snippets (.bss = 0 bytes on disk) */
#define IG_WASM_STUDIO_SANDBOX_SIZE (128u * 1024u)
static uint8_t                 g_studio_sandbox_mem[IG_WASM_STUDIO_SANDBOX_SIZE] __attribute__((aligned(16)));
static ig_wasm_studio_info_t  g_studio_info;
static ig_wasm_studio_hooks_t g_studio_hooks;
static bool                    g_studio_hooks_set = false;
static char                    g_studio_diag_buf[4096];

static ig_wasm_app_t  g_app_desc;
static bool            g_app_registered = false;
static ig_ctx_t      *g_ctx = NULL;
static ig_win_t       g_primary_win = { 0u };
static ig_win_t       g_focused_win = { 0u };
static bool            g_touch_win_active = false;
static int32_t         g_touch_active_id  = 0;
static ig_win_t       g_touch_win        = { 0u };
static wasm_win_slot_t g_wins[WASM_MAX_WINS];
static bool            g_force_redraw = true;
static bool            g_frame_dirty  = true;
static float           g_vp_w = 1280.0f;
static float           g_vp_h = 800.0f;
static float           g_dpi  = 1.0f;
static double          g_last_ms = 0.0;
#define WASM_CLIPBOARD_MAX_BYTES (4u * 1024u * 1024u)

static char            g_current_hash[256] = "#/";
static char           *g_clipboard_buf = NULL;
static size_t          g_clipboard_len = 0u;
static size_t          g_clipboard_cap = 0u;
static bool            g_a11y_synced_once   = false;
static uint32_t        g_a11y_last_focus    = 0u;
static uint32_t        g_a11y_last_kb       = 0u;
static uint32_t        g_a11y_last_wins     = 0u;
static bool            g_a11y_urgent_dirty  = false;
static bool            g_a11y_scroll_dirty  = false;
static bool            g_a11y_force_sync    = false;
static bool            g_a11y_print_mode    = false;
static double          g_a11y_last_sync_ms  = 0.0;
static bool            g_prev_nonscroll_anim = false;
static bool            g_prev_scroll_anim   = false;
static double          g_last_resize_ms     = 0.0;
static double          g_last_scroll_ms     = 0.0;
#define WASM_A11Y_SCROLL_SETTLE_MS 180.0

/* Compact fixed-size direct-mapped text width cache in .bss (0 B on disk, 0 heap allocs).
 * 64 B per entry with 44-byte inline key guarantees zero hash collisions for all runs <= 44 B. */
#define WASM_WCACHE_SIZE       1024u
#define WASM_WCACHE_MASK       (WASM_WCACHE_SIZE - 1u)
#define WASM_WCACHE_INLINE_KEY 44u

typedef struct {
    uint64_t hash;
    uint32_t gen;
    float    width;
    uint16_t phys_px;
    uint8_t  slot;
    uint8_t  len;
    char     key[WASM_WCACHE_INLINE_KEY];
} wasm_wcache_entry_t;

_Static_assert(sizeof(wasm_wcache_entry_t) == 64u, "wasm_wcache_entry_t must stay compact 64B");

static wasm_wcache_entry_t g_wcache[WASM_WCACHE_SIZE];
static uint32_t            g_wcache_gen    = 1u;
static float               g_wcache_scale  = 0.0f;
static uint32_t            g_wcache_hits   = 0u;
static uint32_t            g_wcache_misses = 0u;
static int             g_pending_gpu_tier       = -1;
static int             g_pending_reduced_motion = -1;
static int             g_pending_high_contrast  = -1;
static int             g_pending_color_scheme   = -1; /* -1 = unset, 0 = light, 1 = dark */
static int             g_pending_preset         = -1; /* -1 = unset, 0..3 = saved user preset */
static float           g_pending_zoom           = 0.0f;
static int             g_last_synced_preset     = -1;
static float           g_caret_rect[4]          = { 0.0f, 0.0f, 2.0f, 18.0f };

extern size_t   ig_wasm_heap_used_bytes(void);
extern size_t   ig_wasm_heap_high_water_bytes(void);
extern size_t   ig_wasm_heap_cap_bytes(void);
extern uint32_t ig_wasm_heap_oom_count_raw(void);

/* Active transform/clip state during JS glyph callback */
static float g_cur_clip[4]       = { 0.0f, 0.0f, 4096.0f, 4096.0f };
static float g_cur_clip_radii[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
static float g_cur_mat[4]        = { 1.0f, 0.0f, 0.0f, 1.0f };
static float g_cur_tx[3]         = { 0.0f, 0.0f, 1.0f };

void ig_wasm_register_v1_app(const ig_wasm_app_t *app) {
    if (!app) return;
    g_app_desc = *app;
    g_app_registered = true;
}

void ig_wasm_set_hash(const char *hash) {
    if (!hash || !hash[0]) hash = "#/";
    size_t len = strlen(hash);
    if (len >= sizeof(g_current_hash)) len = sizeof(g_current_hash) - 1u;
    memcpy(g_current_hash, hash, len);
    g_current_hash[len] = '\0';
    ig_wasm_js_set_hash(g_current_hash, (uint32_t)len);
}

void ig_wasm_set_title(const char *title) {
    if (!title) return;
    ig_wasm_js_set_title(title, (uint32_t)strlen(title));
}

const char *ig_wasm_initial_hash(void) {
    return g_current_hash;
}

double ig_wasm_now_ms_f64(void) {
    return ig_wasm_js_now_ms();
}

void ig_wasm_studio_register(const ig_wasm_studio_hooks_t *hooks) {
    if (!hooks) {
        memset(&g_studio_hooks, 0, sizeof(g_studio_hooks));
        g_studio_hooks_set = false;
        return;
    }
    g_studio_hooks = *hooks;
    g_studio_hooks_set = true;
}

void ig_wasm_studio_compile_run(const char *src, uint32_t len) {
    if (!src || len == 0u) return;
    ig_studio_compile_run(src, len);
}

__attribute__((export_name("ig_wasm_studio_sandbox_info")))
const ig_wasm_studio_info_t *ig_wasm_studio_sandbox_info(void) {
    g_studio_info.sandbox_ptr      = (uint32_t)(uintptr_t)g_studio_sandbox_mem;
    g_studio_info.sandbox_size     = IG_WASM_STUDIO_SANDBOX_SIZE;
    g_studio_info.ctx_ptr          = (uint32_t)(uintptr_t)g_ctx;
    g_studio_info.preview_root_raw = (g_studio_hooks_set && g_studio_hooks.get_preview_root_raw)
                                   ? g_studio_hooks.get_preview_root_raw(g_studio_hooks.ud)
                                   : 0u;
    g_studio_info.win_raw          = g_primary_win.raw;
    return &g_studio_info;
}

__attribute__((export_name("ig_wasm_studio_prepare_remount")))
uint32_t ig_wasm_studio_prepare_remount(void) {
    if (!g_studio_hooks_set || !g_studio_hooks.on_prepare_remount) return 0u;
    /* Dispose old preview scope first (while old guest static data is intact),
     * then zero sandbox memory cleanly for the fresh guest instance! */
    uint32_t root_raw = g_studio_hooks.on_prepare_remount(g_studio_hooks.ud);
    if (root_raw != 0u) {
        memset(g_studio_sandbox_mem, 0, sizeof(g_studio_sandbox_mem));
    }
    return root_raw;
}

__attribute__((export_name("ig_wasm_studio_finish_remount")))
void ig_wasm_studio_finish_remount(int ok, float compile_ms, uint32_t wasm_bytes,
                                    const char *diag_ptr, uint32_t diag_len) {
    if (!g_studio_hooks_set || !g_studio_hooks.on_finish_remount) return;
    uint32_t n = diag_len < (uint32_t)(sizeof(g_studio_diag_buf) - 1u)
               ? diag_len : (uint32_t)(sizeof(g_studio_diag_buf) - 1u);
    if (diag_ptr && n > 0u) {
        memcpy(g_studio_diag_buf, diag_ptr, n);
        g_studio_diag_buf[n] = '\0';
    } else {
        g_studio_diag_buf[0] = '\0';
    }
    g_studio_hooks.on_finish_remount(ok, compile_ms, wasm_bytes, g_studio_diag_buf, g_studio_hooks.ud);
}

/* ==================== 2D Affine Helpers ==================== */

typedef struct { float a, b, c, d, tx, ty; } wasm_mat2d_t;

static wasm_mat2d_t wmat_id(float tx, float ty) {
    wasm_mat2d_t m = { 1.0f, 0.0f, 0.0f, 1.0f, tx, ty };
    return m;
}

static wasm_mat2d_t wmat_mul(wasm_mat2d_t p, wasm_mat2d_t q) {
    wasm_mat2d_t r;
    r.a  = p.a * q.a + p.b * q.c;
    r.b  = p.a * q.b + p.b * q.d;
    r.c  = p.c * q.a + p.d * q.c;
    r.d  = p.c * q.b + p.d * q.d;
    r.tx = p.a * q.tx + p.b * q.ty + p.tx;
    r.ty = p.c * q.tx + p.d * q.ty + p.ty;
    return r;
}

static __attribute__((noinline)) bool wmat_approx_eq(const wasm_mat2d_t *p, const wasm_mat2d_t *q) {
    return fabsf(p->a - q->a) < 1e-4f && fabsf(p->b - q->b) < 1e-4f &&
           fabsf(p->c - q->c) < 1e-4f && fabsf(p->d - q->d) < 1e-4f &&
           fabsf(p->tx - q->tx) < 0.05f && fabsf(p->ty - q->ty) < 0.05f;
}

static bool wmat_inv_pt(wasm_mat2d_t m, float sx, float sy, float *ox, float *oy) {
    float det = m.a * m.d - m.b * m.c;
    if (fabsf(det) < 1e-6f) return false;
    float dx = sx - m.tx;
    float dy = sy - m.ty;
    float inv = 1.0f / det;
    *ox = ( m.d * dx - m.b * dy) * inv;
    *oy = (-m.c * dx + m.a * dy) * inv;
    return true;
}

typedef struct {
    float        screen_rect[4];
    float        screen_radii[4];
    bool         has_oriented;
    float        local_rect[4];
    float        local_radii[4];
    wasm_mat2d_t clip_mat;
} wasm_clip_entry_t;

static wasm_mat2d_t wmat_from_layer(ig_affine2d_t tf, ig_rect_t rect, float scale) {
    float cx = (rect.x + rect.w * tf.ox) * scale;
    float cy = (rect.y + rect.h * tf.oy) * scale;
    float sx = (fabsf(tf.sx) > 1e-5f) ? tf.sx : 1.0f;
    float sy = (fabsf(tf.sy) > 1e-5f) ? tf.sy : 1.0f;
    float co = cosf(tf.rot_rad);
    float si = sinf(tf.rot_rad);
    wasm_mat2d_t m;
    m.a  =  co * sx; m.b = -si * sy;
    m.c  =  si * sx; m.d =  co * sy;
    m.tx = (cx + tf.tx * scale) - (m.a * cx + m.b * cy);
    m.ty = (cy + tf.ty * scale) - (m.c * cx + m.d * cy);
    return m;
}

static __attribute__((noinline)) void wasm_init_quad_base(
        wasm_gpu_quad_t *q, float kind, const float clip[4], wasm_mat2d_t mat, float op) {
    memset(q, 0, sizeof(*q));
    memcpy(q->clip_rect, clip, sizeof(q->clip_rect));
    q->params[0]    = kind;
    q->xform_mat[0] = mat.a; q->xform_mat[1] = mat.b;
    q->xform_mat[2] = mat.c; q->xform_mat[3] = mat.d;
    q->xform_t[0]   = mat.tx; q->xform_t[1] = mat.ty; q->xform_t[2] = op;
}

static void wasm_set_quad_rgba(float dst[4], ig_rgba_t c) {
    dst[0] = c.r; dst[1] = c.g; dst[2] = c.b; dst[3] = c.a;
}

static void wasm_set_quad_radii(float dst[4], ig_radii_t r, float scale) {
    dst[0] = r.tl * scale; dst[1] = r.tr * scale; dst[2] = r.br * scale; dst[3] = r.bl * scale;
}

static void wasm_push_quad(const wasm_gpu_quad_t *q) {
    if (g_quad_count >= WASM_MAX_QUADS) return;
    uint32_t qi = g_quad_count++;
    g_quads[qi] = *q;
    memcpy(g_quads[qi].extra0, g_cur_clip_radii, sizeof(g_cur_clip_radii));
    if (g_op_count > 0u && g_ops[g_op_count - 1u].kind == 0u &&
        g_ops[g_op_count - 1u].first + g_ops[g_op_count - 1u].count == qi) {
        g_ops[g_op_count - 1u].count++;
    } else if (g_op_count < WASM_MAX_OPS) {
        wasm_draw_op_t *op = &g_ops[g_op_count++];
        memset(op, 0, sizeof(*op));
        op->kind  = 0u;
        op->first = qi;
        op->count = 1u;
    }
}

static void wasm_push_image_quad(const wasm_gpu_quad_t *q, uint32_t img_id) {
    if (g_quad_count >= WASM_MAX_QUADS || g_op_count >= WASM_MAX_OPS) return;
    uint32_t qi = g_quad_count++;
    g_quads[qi] = *q;
    memcpy(g_quads[qi].extra0, g_cur_clip_radii, sizeof(g_cur_clip_radii));
    wasm_draw_op_t *op = &g_ops[g_op_count++];
    memset(op, 0, sizeof(*op));
    op->kind  = 4u; /* IMAGE */
    op->first = qi;
    op->count = img_id;
}

static void wasm_sync_image_cb(const ig_image_sync_rec_t *rec, void *ud) {
    (void)ud;
    if (!rec) return;
    switch (rec->op) {
        case IG_IMAGE_SYNC_CREATE_RGBA8:
            if (rec->pixels) {
                ig_wasm_js_image_create(rec->img, rec->pixels, rec->w, rec->h, rec->flags);
            }
            break;
        case IG_IMAGE_SYNC_UPDATE_RGBA8:
            if (rec->pixels) {
                ig_wasm_js_image_update(rec->img, rec->pixels, rec->w, rec->h);
            }
            break;
        case IG_IMAGE_SYNC_CREATE_EXT:
            if (rec->ext.kind == IG_EXT_IMAGE_WEB_HANDLE && rec->ext.web_handle_id != 0u) {
                ig_wasm_js_image_external(rec->img, rec->ext.web_handle_id, rec->w, rec->h, rec->flags);
            }
            break;
        case IG_IMAGE_SYNC_DESTROY:
            ig_wasm_js_image_destroy(rec->img);
            break;
        default:
            break;
    }
}

/* JS calls back into this export to push each rasterized Canvas2D glyph run quad */
__attribute__((export_name("ig_wasm_push_glyph_quad")))
void ig_wasm_push_glyph_quad(float x, float y, float w, float h,
                              float u0, float v0, float u1, float v1,
                              float r, float g, float b, float a, float stem_dark) {
    wasm_gpu_quad_t q;
    memset(&q, 0, sizeof(q));
    q.rect[0] = x; q.rect[1] = y; q.rect[2] = w; q.rect[3] = h;
    q.uv[0] = u0; q.uv[1] = v0; q.uv[2] = u1; q.uv[3] = v1;
    q.fill_rgba[0] = r; q.fill_rgba[1] = g; q.fill_rgba[2] = b; q.fill_rgba[3] = a;
    memcpy(q.clip_rect, g_cur_clip, sizeof(q.clip_rect));
    q.params[0] = (stem_dark > 1.5f) ? 5.0f : 1.0f; /* 5 = full-color RGBA8 emoji, 1 = monochrome glyph */
    memcpy(q.xform_mat, g_cur_mat, sizeof(q.xform_mat));
    q.xform_t[0] = g_cur_tx[0]; q.xform_t[1] = g_cur_tx[1]; q.xform_t[2] = g_cur_tx[2];
    q.xform_t[3] = (stem_dark > 1.5f) ? 0.0f : stem_dark;
    wasm_push_quad(&q);
}

/* ==================== Backend Vtable Implementation ==================== */

static __attribute__((noinline)) wasm_win_slot_t *find_wasm_win(ig_win_t h) {
    for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
        if (g_wins[i].active && ig_win_eq(g_wins[i].handle, h)) return &g_wins[i];
    }
    return NULL;
}

static ig_win_t wasm_active_input_win(void) {
    if (!ig_win_is_null(g_focused_win) && find_wasm_win(g_focused_win) != NULL) {
        return g_focused_win;
    }
    return g_primary_win;
}

static uint32_t wasm_count_active_wins(void) {
    uint32_t n = 0u;
    for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
        if (g_wins[i].active) n++;
    }
    return n;
}

static uint64_t wasm_now_ms(void *ud) {
    (void)ud;
    return (uint64_t)ig_wasm_js_now_ms();
}

static double wasm_now_ms_f64(void *ud) {
    (void)ud;
    return ig_wasm_js_now_ms();
}

static bool wasm_win_create(void *ud, ig_win_t win, const char *title, float w, float h, float dpi) {
    (void)ud; (void)title; (void)dpi;
    for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
        if (!g_wins[i].active) {
            memset(&g_wins[i], 0, sizeof(g_wins[i]));
            g_wins[i].active   = true;
            g_wins[i].is_popup = false;
            g_wins[i].handle   = win;
            g_wins[i].w        = w;
            g_wins[i].h        = h;
            if (!ig_win_is_null(g_primary_win)) {
                /* Secondary window opens as a floating viewport portal */
                g_wins[i].offset_x = floorf((g_vp_w - w) * 0.5f);
                g_wins[i].offset_y = floorf((g_vp_h - h) * 0.5f);
                if (g_wins[i].offset_x < 16.0f) g_wins[i].offset_x = 16.0f;
                if (g_wins[i].offset_y < 16.0f) g_wins[i].offset_y = 16.0f;
            }
            ig_render_plan_init(&g_wins[i].plan, ig_alloc_default());
            g_focused_win = win;
            g_force_redraw = true;
            return true;
        }
    }
    return false;
}

static bool wasm_popup_create(void *ud, ig_win_t win, ig_win_t parent_win,
                              ig_rect_t anchor, float w, float h) {
    (void)ud;
    for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
        if (!g_wins[i].active) {
            memset(&g_wins[i], 0, sizeof(g_wins[i]));
            g_wins[i].active     = true;
            g_wins[i].is_popup   = true;
            g_wins[i].handle     = win;
            g_wins[i].parent_win = parent_win;
            g_wins[i].anchor     = anchor;
            g_wins[i].w          = w;
            g_wins[i].h          = h;

            /* Viewport-clamped flip/slide popup portal positioning */
            wasm_win_slot_t *par = find_wasm_win(parent_win);
            float px = (par ? par->offset_x : 0.0f) + anchor.x;
            float py = (par ? par->offset_y : 0.0f) + anchor.y + anchor.h + 6.0f;
            if (py + h > g_vp_h - 8.0f) {
                py = (par ? par->offset_y : 0.0f) + anchor.y - h - 6.0f;
            }
            if (px + w > g_vp_w - 8.0f) px = g_vp_w - w - 8.0f;
            if (px < 8.0f) px = 8.0f;
            if (py < 8.0f) py = 8.0f;
            g_wins[i].offset_x = floorf(px);
            g_wins[i].offset_y = floorf(py);
            ig_render_plan_init(&g_wins[i].plan, ig_alloc_default());
            g_focused_win = win;
            g_force_redraw = true;
            return true;
        }
    }
    return false;
}

static void wasm_win_destroy(void *ud, ig_win_t win) {
    (void)ud;
    wasm_win_slot_t *s = find_wasm_win(win);
    if (!s) return;
    ig_render_plan_free(&s->plan);
    memset(s, 0, sizeof(*s));
    g_force_redraw = true;
    if (g_touch_win_active && ig_win_eq(g_touch_win, win)) {
        g_touch_win_active = false;
        g_touch_win = IG_WIN_NULL;
    }
    if (ig_win_eq(g_focused_win, win)) {
        g_focused_win = g_primary_win;
        for (int i = (int)WASM_MAX_WINS - 1; i >= 0; i--) {
            if (g_wins[i].active && !ig_win_eq(g_wins[i].handle, g_primary_win)) {
                g_focused_win = g_wins[i].handle;
                break;
            }
        }
    }
}

static void wasm_win_set_title(void *ud, ig_win_t win, const char *title) {
    (void)ud; (void)win;
    if (title) ig_wasm_set_title(title);
}

static void wasm_win_set_route(void *ud, ig_win_t win, const char *hash, const char *title) {
    (void)ud; (void)win;
    if (hash && hash[0]) ig_wasm_set_hash(hash);
    if (title && title[0]) ig_wasm_set_title(title);
}

static void wasm_router_sync_url(void *ud, ig_win_t win, const char *url_path,
                                 const char *title, uint8_t mode, bool replace) {
    (void)ud; (void)win;
    const char *u = (url_path && url_path[0]) ? url_path : ((mode == 0u) ? "#/" : "/");
    const char *t = title ? title : "";
    size_t ulen = strlen(u);
    if (ulen >= sizeof(g_current_hash)) ulen = sizeof(g_current_hash) - 1u;
    memcpy(g_current_hash, u, ulen);
    g_current_hash[ulen] = '\0';
    ig_wasm_js_router_sync(g_current_hash, (uint32_t)ulen, t, (uint32_t)strlen(t),
                           (uint32_t)mode, replace ? 1u : 0u);
}

static void wasm_chunk_prefetch(void *ud, const char *chunk, const char *entry) {
    (void)ud;
    if (!chunk || !chunk[0]) return;
    const char *e = entry ? entry : "";
    ig_wasm_js_chunk_prefetch(chunk, (uint32_t)strlen(chunk), e, (uint32_t)strlen(e));
}

static bool wasm_chunk_request(void *ud, const char *chunk, const char *entry, ig_mount_fn *out_fn) {
    (void)ud;
    if (!chunk || !chunk[0]) return false;
    const char *e = entry ? entry : "";
    uint32_t fn_idx = ig_wasm_js_chunk_request(chunk, (uint32_t)strlen(chunk), e, (uint32_t)strlen(e));
    if (fn_idx != 0u) {
        if (out_fn) *out_fn = (ig_mount_fn)(uintptr_t)fn_idx;
        return true;
    }
    return false;
}

static bool wasm_clipboard_ensure(size_t need_bytes) {
    if (need_bytes > (size_t)WASM_CLIPBOARD_MAX_BYTES + 1u) {
        need_bytes = (size_t)WASM_CLIPBOARD_MAX_BYTES + 1u;
    }
    if (need_bytes <= g_clipboard_cap && g_clipboard_buf) return true;
    size_t ncap = g_clipboard_cap ? g_clipboard_cap : 4096u;
    while (ncap < need_bytes) {
        if (ncap >= ((size_t)WASM_CLIPBOARD_MAX_BYTES + 1u) / 2u) {
            ncap = (size_t)WASM_CLIPBOARD_MAX_BYTES + 1u;
            break;
        }
        ncap *= 2u;
    }
    char *nb = (char *)realloc(g_clipboard_buf, ncap);
    if (!nb) return false;
    g_clipboard_buf = nb;
    g_clipboard_cap = ncap;
    return true;
}

static bool wasm_clipboard_set(void *ud, const char *utf8, size_t len) {
    (void)ud;
    if (!utf8) len = 0u;
    size_t n = len > (size_t)WASM_CLIPBOARD_MAX_BYTES ? (size_t)WASM_CLIPBOARD_MAX_BYTES : len;
    if (!wasm_clipboard_ensure(n + 1u)) return false;
    if (n > 0u) memcpy(g_clipboard_buf, utf8, n);
    g_clipboard_buf[n] = '\0';
    g_clipboard_len = n;
    ig_wasm_js_clipboard_set(g_clipboard_buf, (uint32_t)n);
    return true;
}

static bool wasm_clipboard_get(void *ud, ig_str_buf_t *out) {
    (void)ud;
    if (!out) return false;
    if (!g_clipboard_buf || g_clipboard_len == 0u) return false;
    return ig_str_buf_set(out, g_clipboard_buf, g_clipboard_len);
}

__attribute__((export_name("ig_wasm_clipboard_alloc")))
char *ig_wasm_clipboard_alloc(uint32_t len) {
    if (len > (uint32_t)WASM_CLIPBOARD_MAX_BYTES) return NULL;
    if (!wasm_clipboard_ensure((size_t)len + 1u)) return NULL;
    return g_clipboard_buf;
}

__attribute__((export_name("ig_wasm_clipboard_set_incoming")))
void ig_wasm_clipboard_set_incoming(const char *ptr, uint32_t len) {
    size_t n = len > WASM_CLIPBOARD_MAX_BYTES ? (size_t)WASM_CLIPBOARD_MAX_BYTES : (size_t)len;
    if (!ptr || n == 0u) {
        g_clipboard_len = 0u;
        if (g_clipboard_buf) g_clipboard_buf[0] = '\0';
        return;
    }
    if (ptr == g_clipboard_buf) {
        if (n < g_clipboard_cap) {
            g_clipboard_buf[n] = '\0';
            g_clipboard_len = n;
        }
        return;
    }
    if (!wasm_clipboard_ensure(n + 1u)) return;
    memcpy(g_clipboard_buf, ptr, n);
    g_clipboard_buf[n] = '\0';
    g_clipboard_len = n;
}

__attribute__((export_name("ig_wasm_clipboard_read_ptr")))
const char *ig_wasm_clipboard_read_ptr(void) {
    return g_clipboard_buf ? g_clipboard_buf : "";
}

__attribute__((export_name("ig_wasm_clipboard_read_len")))
uint32_t ig_wasm_clipboard_read_len(void) {
    return (uint32_t)g_clipboard_len;
}

static bool wasm_open_url(void *ud, const char *url) {
    (void)ud;
    if (!ig_url_is_safe_href(url)) return false;
    return ig_wasm_js_open_url(url, (uint32_t)strlen(url)) != 0u;
}

static bool wasm_resolve_url(void *ud, const char *url, char *out_buf, uint32_t out_cap) {
    (void)ud;
    if (!url || !url[0] || !out_buf || out_cap < 2u) return false;
    if (!ig_url_is_safe_href(url)) return false;
    uint32_t n = ig_wasm_js_resolve_url(url, (uint32_t)strlen(url), out_buf, out_cap - 1u);
    if (n == 0u || n >= out_cap) return false;
    out_buf[n] = '\0';
    return true;
}

static uint32_t wasm_font_slot(bool monospace, uint8_t weight, bool tabular_nums) {
    uint32_t w = weight > 3u ? 3u : (uint32_t)weight;
    return ((monospace ? 4u : 0u) + w) | ((g_ig_typo_ext_registered && tabular_nums) ? 8u : 0u);
}

static inline float wasm_clamp_ls_em(float em) {
    if (!g_ig_typo_ext_registered || !isfinite(em) || fabsf(em) < 1e-5f) return 0.0f;
    if (em < -0.25f) return -0.25f;
    if (em >  1.0f)  return  1.0f;
    return em;
}

static inline float wasm_ls_phys(float fpx, float scale, float ls_em) {
    if (!g_ig_typo_ext_registered || ls_em == 0.0f) return 0.0f;
    float ppx = floorf(fpx * scale + 0.5f);
    if (ppx < 8.0f) ppx = 8.0f;
    return ls_em * ppx;
}

static void wasm_wcache_invalidate(void) {
    g_wcache_gen++;
    if (g_wcache_gen == 0u) {
        memset(g_wcache, 0, sizeof(g_wcache));
        g_wcache_gen = 1u;
    }
}

static uint64_t wasm_wcache_hash(uint32_t slot, uint16_t phys_px, const char *ptr, uint32_t len) {
    uint64_t h = 14695981039346656037ULL;
    h ^= (uint64_t)slot;    h *= 1099511628211ULL;
    h ^= (uint64_t)phys_px; h *= 1099511628211ULL;
    h ^= (uint64_t)len;     h *= 1099511628211ULL;
    for (uint32_t i = 0u; i < len; i++) {
        h ^= (uint8_t)ptr[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static __attribute__((noinline)) float wasm_measure_run_cached(uint32_t slot, float logical_px, float scale,
                                     float ls_em, const char *ptr, uint32_t len) {
    if (!ptr || len == 0u) return 0.0f;
    float sc = (scale >= 0.25f) ? scale : 1.0f;
    if (g_ig_typo_ext_registered && ls_em != 0.0f) {
        return ig_wasm_js_measure_run(slot, logical_px, sc, ls_em, ptr, len);
    }
    if (fabsf(sc - g_wcache_scale) > 1e-4f) {
        wasm_wcache_invalidate();
        g_wcache_scale = sc;
    }
    if (len > WASM_WCACHE_INLINE_KEY) {
        g_wcache_misses++;
        return ig_wasm_js_measure_run(slot, logical_px, sc, 0.0f, ptr, len);
    }
    /* Match JS Math.max(8, Math.round(logicalPx * sc)) identically for positive values */
    float ppx_f = floorf(logical_px * sc + 0.5f);
    if (ppx_f < 8.0f) ppx_f = 8.0f;
    if (ppx_f > 65535.0f) ppx_f = 65535.0f;
    uint16_t phys_px = (uint16_t)ppx_f;

    uint64_t h = wasm_wcache_hash(slot, phys_px, ptr, len);
    uint32_t idx = (uint32_t)((h ^ (h >> 32)) & WASM_WCACHE_MASK);
    wasm_wcache_entry_t *e = &g_wcache[idx];
    if (e->gen == g_wcache_gen && e->hash == h && e->phys_px == phys_px &&
        e->slot == (uint8_t)slot && e->len == (uint8_t)len &&
        memcmp(e->key, ptr, len) == 0) {
        g_wcache_hits++;
        return e->width;
    }
    g_wcache_misses++;
    float w = ig_wasm_js_measure_run(slot, logical_px, sc, 0.0f, ptr, len);
    e->hash    = h;
    e->gen     = g_wcache_gen;
    e->width   = w;
    e->phys_px = phys_px;
    e->slot    = (uint8_t)slot;
    e->len     = (uint8_t)len;
    memcpy(e->key, ptr, len);
    return w;
}

/* Measure a single-line run by space-separated words so layout width, caret advance,
 * and word-level GlyphAtlas emission agree to 0.00px while maximizing C-side cache hits. */
/* Unified single/multi-line space-and-word text measurer shared by layout,
 * caret advance, and spanned rich-text emission (0.00px parity, zero duplication). */
static __attribute__((noinline)) float wasm_measure_lines(uint32_t slot, float fpx, float scale,
                                                          float ls_em, const char *text, size_t len,
                                                          bool wrap, float max_w, uint32_t *out_lines) {
    if (out_lines) *out_lines = 1u;
    if (!text || len == 0u) return 0.0f;
    float sc = (scale >= 0.25f) ? scale : 1.0f;
    ls_em = wasm_clamp_ls_em(ls_em);
    bool can_wrap = wrap && (max_w > fpx * 1.5f);
    float ls_log = (ls_em != 0.0f) ? (wasm_ls_phys(fpx, sc, ls_em) / sc) : 0.0f;
    float space_w = -1.0f;
    float max_line_w = 0.0f, cur_w = 0.0f;
    uint32_t pending_spaces = 0u;
    uint32_t lines = 1u;
    size_t i = 0u;
    while (i < len) {
        if (text[i] == '\n') {
            if (!can_wrap && pending_spaces > 0u) {
                cur_w += (float)pending_spaces * space_w;
            }
            if (cur_w > max_line_w) max_line_w = cur_w;
            cur_w = 0.0f; pending_spaces = 0u; lines++; i++;
            continue;
        }
        if (!can_wrap && ls_em != 0.0f) {
            size_t ls = i;
            while (i < len && text[i] != '\n') i++;
            cur_w += wasm_measure_run_cached(slot, fpx, sc, ls_em, text + ls, (uint32_t)(i - ls));
            continue;
        }
        if (text[i] == ' ') {
            if (!can_wrap || cur_w > 0.0f) {
                if (space_w < 0.0f) space_w = wasm_measure_run_cached(slot, fpx, sc, 0.0f, " ", 1u);
                pending_spaces++;
            }
            i++;
            continue;
        }
        size_t ws = i;
        while (i < len && text[i] != ' ' && text[i] != '\n') i++;
        size_t wl = i - ws;
        float ww = wl > 0u ? wasm_measure_run_cached(slot, fpx, sc, ls_em, text + ws, (uint32_t)wl) : 0.0f;
        float sp_track = (ls_log != 0.0f && cur_w > 0.0f && pending_spaces > 0u)
                       ? ((float)(pending_spaces + 1u) * ls_log) : 0.0f;
        float need = cur_w + (pending_spaces > 0u ? ((float)pending_spaces * space_w) : 0.0f) + sp_track + ww;
        if (ls_em < 0.0f && need < 0.0f) need = 0.0f;
        if (can_wrap && cur_w > 0.0f && need > max_w + 0.25f) {
            if (cur_w > max_line_w) max_line_w = cur_w;
            cur_w = ww; lines++;
        } else {
            cur_w = need;
        }
        pending_spaces = 0u;
    }
    if (!can_wrap && pending_spaces > 0u) {
        cur_w += (float)pending_spaces * space_w;
    }
    if (cur_w > max_line_w) max_line_w = cur_w;
    if (out_lines) *out_lines = lines;
    return max_line_w;
}

static ig_vec2_t wasm_measure_text_w(const char *text, size_t len, float font_px,
                                      bool monospace, uint8_t weight, bool wrap,
                                      float max_w, void *ud) {
    (void)ud;
    float fpx = font_px > 1.0f ? font_px : 14.0f;
    uint32_t lines = 1u;
    float max_line_w = wasm_measure_lines(wasm_font_slot(monospace, weight, false), fpx, g_dpi, 0.0f,
                                          text, len, wrap, max_w, &lines);
    float out_w = (len > 0u && text) ? (wrap ? ceilf(max_line_w) : ceilf(max_line_w + 1.0f)) : 0.0f;
    ig_vec2_t out = { out_w, (float)lines * ceilf(fpx * 1.38f) };
    return out;
}

static ig_vec2_t wasm_measure_text_ex(const char *text, size_t len, float font_px,
                                      const ig_text_meas_opts_t *opts,
                                      float max_w, void *ud) {
    bool mono = opts ? opts->monospace : false;
    uint8_t wt = opts ? opts->weight : 0u;
    bool wrap = opts ? opts->wrap : false;
    if (!g_ig_typo_ext_registered) {
        return wasm_measure_text_w(text, len, font_px, mono, wt, wrap, max_w, ud);
    }
    uint8_t flags  = opts ? opts->flags : 0u;
    bool tabular   = (flags & IG_TEXT_MEAS_TABULAR_NUMS) != 0u;
    bool exact_adv = (flags & IG_TEXT_MEAS_EXACT_ADVANCE) != 0u;
    float ls_em    = opts ? opts->letter_spacing_em : 0.0f;
    float fpx      = font_px > 1.0f ? font_px : 14.0f;
    uint32_t lines = 1u;
    float max_line_w = wasm_measure_lines(wasm_font_slot(mono, wt, tabular), fpx, g_dpi, ls_em,
                                          text, len, wrap, max_w, &lines);
    float out_w = (len > 0u && text)
                ? (exact_adv ? max_line_w : (wrap ? ceilf(max_line_w) : ceilf(max_line_w + 1.0f)))
                : 0.0f;
    ig_vec2_t out = { out_w, (float)lines * ceilf(fpx * 1.38f) };
    return out;
}

static float wasm_measure_advance(const char *text, size_t len, float font_px,
                                  bool monospace, void *ud) {
    (void)ud;
    if (!text || len == 0u) return 0.0f;
    float fpx = font_px > 1.0f ? font_px : 14.0f;
    return wasm_measure_lines(wasm_font_slot(monospace, 0u, false), fpx, g_dpi, 0.0f,
                              text, len, false, 1e30f, NULL);
}

static void wasm_load_system_theme(ig_theme_t *theme, void *ud) {
    (void)ud;
    if (theme) theme->base_font_px = 15.0f; /* matches modern 15px desktop sans baseline */
}

static bool wasm_a11y_skips_child_text(ig_a11y_role_t role) {
    switch (role) {
        case IG_A11Y_ROLE_HEADING:
        case IG_A11Y_ROLE_BUTTON:
        case IG_A11Y_ROLE_CHECKBOX:
        case IG_A11Y_ROLE_SWITCH:
        case IG_A11Y_ROLE_RADIO:
        case IG_A11Y_ROLE_SLIDER:
        case IG_A11Y_ROLE_TEXTBOX:
        case IG_A11Y_ROLE_TAB:
        case IG_A11Y_ROLE_MENUITEM:
        case IG_A11Y_ROLE_PROGRESSBAR:
        case IG_A11Y_ROLE_IMAGE:
        case IG_A11Y_ROLE_LINK:
        case IG_A11Y_ROLE_COMBOBOX:
        case IG_A11Y_ROLE_SEPARATOR:
        case IG_A11Y_ROLE_CELL:
        case IG_A11Y_ROLE_TOOLTIP:
        case IG_A11Y_ROLE_ALERT:
        case IG_A11Y_ROLE_STATUS:
            return true;
        default:
            return false;
    }
}

static bool wasm_str_has_non_ws(const char *s) {
    if (!s) return false;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') return true;
    }
    return false;
}

static void wasm_walk_a11y_node(ig_node_t node, uint32_t sem_parent_raw,
                                bool skip_text, uint32_t depth, float ox, float oy,
                                uint32_t focused_raw, ig_str_buf_t *lbl_buf) {
    if (!g_ctx || ig_node_is_null(node) || depth >= 64u) return;

    if (!ig_node_is_visible(g_ctx, node)) return;

    ig_a11y_info_t info;
    if (!ig_a11y_get_info(g_ctx, node, &info)) return;
    if ((info.states & IG_A11Y_STATE_HIDDEN) != 0u) return;

    const ig_layout_out_t *lo = ig_node_get_rect_out(g_ctx, node);
    if (!lo) return;
    ig_rect_t rc = lo->rect;
    ig_rect_t vis = rc;
    bool clipped_out = false;
    if (depth > 0u) {
        if (rc.w <= 0.5f || rc.h <= 0.5f) return;
        if (!g_a11y_print_mode) {
            ig_rect_t vp_local = { -ox, -oy, g_vp_w, g_vp_h };
            vis = ig_rect_intersect(ig_rect_intersect(rc, lo->clip_rect), vp_local);
            if (vis.w <= 0.5f || vis.h <= 0.5f) {
                clipped_out = true;
                const ig_layout_in_t *li = ig_node_get_layout(g_ctx, node);
                bool clips_kids = li && (li->scroll_x || li->scroll_y || li->clip_overflow);
                if (clips_kids && node.raw != focused_raw) {
                    /* Keep focused descendant reachable if inside this clipped subtree?
                     * Focused node is scrolled into view on focus; cull off-screen clipped subtrees cleanly. */
                    return;
                }
            }
        }
    }

    uint32_t next_parent_raw = sem_parent_raw;
    bool next_skip_text = skip_text;
    bool emit_self = (!clipped_out || node.raw == focused_raw);
    ig_rect_t emit_rc = rc;

    if (info.role == IG_A11Y_ROLE_TEXT) {
        if (emit_self && !skip_text && wasm_str_has_non_ws(info.label)) {
            uint32_t llen = (uint32_t)strlen(info.label);
            ig_wasm_js_a11y_node(node.raw, sem_parent_raw, (uint32_t)info.role,
                                  info.states, 0u, 0.0f, 0.0f, 0.0f,
                                  info.label, llen, "", 0u, "", 0u,
                                  emit_rc.x + ox, emit_rc.y + oy, emit_rc.w, emit_rc.h);
        }
        return;
    }

    if (emit_self && info.role != IG_A11Y_ROLE_NONE && info.role != IG_A11Y_ROLE_WINDOW) {
        const char *lbl = "";
        uint32_t llen = 0u;
        if (wasm_str_has_non_ws(info.label)) {
            lbl  = info.label;
            llen = (uint32_t)strlen(lbl);
        } else if (ig_a11y_effective_label(g_ctx, node, lbl_buf) && lbl_buf->data && lbl_buf->len > 0u) {
            lbl  = lbl_buf->data;
            llen = (uint32_t)lbl_buf->len;
        }

        const char *vstr = (info.value_str && info.value_str[0]) ? info.value_str : "";
        uint32_t vlen = vstr[0] ? (uint32_t)strlen(vstr) : 0u;
        const char *href = (info.href && info.href[0]) ? info.href : "";
        uint32_t hlen = href[0] ? (uint32_t)strlen(href) : 0u;

        ig_wasm_js_a11y_node(node.raw, sem_parent_raw, (uint32_t)info.role,
                              info.states, (uint32_t)info.heading_level,
                              info.value_num, info.value_min, info.value_max,
                              lbl, llen, vstr, vlen, href, hlen,
                              emit_rc.x + ox, emit_rc.y + oy, emit_rc.w, emit_rc.h);

        next_parent_raw = node.raw;
        if (wasm_a11y_skips_child_text(info.role)) {
            next_skip_text = true;
        }
    }

    for (ig_node_t c = ig_node_first_child(g_ctx, node);
         !ig_node_is_null(c);
         c = ig_node_next_sibling(g_ctx, c)) {
        wasm_walk_a11y_node(c, next_parent_raw, next_skip_text, depth + 1u, ox, oy, focused_raw, lbl_buf);
    }
}

static void wasm_sync_a11y_tree(uint32_t focused_raw) {
    if (!g_ctx) return;
    ig_str_buf_t lbl_buf;
    ig_str_buf_init(&lbl_buf, ig_alloc_default());
    uint32_t kb = ig_focus_is_keyboard_mode(g_ctx) ? 1u : 0u;
    ig_wasm_js_a11y_begin(focused_raw, kb);

    wasm_win_slot_t *prim = find_wasm_win(g_primary_win);
    if (prim) {
        wasm_walk_a11y_node(ig_win_root(g_ctx, prim->handle), 0u, false, 0u,
                            prim->offset_x, prim->offset_y, focused_raw, &lbl_buf);
    }
    for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
        if (g_wins[i].active && !ig_win_eq(g_wins[i].handle, g_primary_win) && !g_wins[i].is_popup) {
            wasm_walk_a11y_node(ig_win_root(g_ctx, g_wins[i].handle), 0u, false, 0u,
                                g_wins[i].offset_x, g_wins[i].offset_y, focused_raw, &lbl_buf);
        }
    }
    for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
        if (g_wins[i].active && g_wins[i].is_popup) {
            wasm_walk_a11y_node(ig_win_root(g_ctx, g_wins[i].handle), 0u, false, 0u,
                                g_wins[i].offset_x, g_wins[i].offset_y, focused_raw, &lbl_buf);
        }
    }

    ig_wasm_js_a11y_end();
    ig_str_buf_free(&lbl_buf);
}

__attribute__((export_name("ig_wasm_a11y_activate")))
uint32_t ig_wasm_a11y_activate(uint32_t node_raw) {
    if (!g_ctx || node_raw == 0u) return 0u;
    ig_node_t n = { node_raw };
    bool ok = ig_a11y_perform_action(g_ctx, n, IG_A11Y_ACTION_ACTIVATE);
    if (ok) {
        g_force_redraw = true;
        g_a11y_force_sync = true;
    }
    return ok ? 1u : 0u;
}

__attribute__((export_name("ig_wasm_a11y_focus")))
uint32_t ig_wasm_a11y_focus(uint32_t node_raw) {
    if (!g_ctx || node_raw == 0u) return 0u;
    ig_node_t n = { node_raw };
    bool ok = ig_a11y_perform_action(g_ctx, n, IG_A11Y_ACTION_FOCUS);
    if (ok) {
        g_force_redraw = true;
        g_a11y_last_focus = ig_focus_get(g_ctx).raw;
        g_a11y_last_kb    = ig_focus_is_keyboard_mode(g_ctx) ? 1u : 0u;
    }
    return ok ? 1u : 0u;
}

__attribute__((export_name("ig_wasm_skip_to_main")))
uint32_t ig_wasm_skip_to_main(void) {
    if (!g_ctx || ig_win_is_null(g_primary_win)) return 0u;
    bool ok = ig_focus_skip_to_main(g_ctx, g_primary_win);
    if (ok) {
        g_force_redraw = true;
        g_a11y_force_sync = true;
    }
    return ok ? 1u : 0u;
}

static void wasm_sync_a11y(void *ud, const ig_a11y_change_t *changes, uint32_t count) {
    (void)ud; (void)changes; (void)count;
    if (g_ctx) wasm_sync_a11y_tree(ig_focus_get(g_ctx).raw);
}

/* ==================== Render Plan Flattener ==================== */

typedef struct {
    ig_rgba_t bg;
    float      radius_px;
    float      pad_l_phys;
    float      pad_r_phys;
} wasm_span_pill_t;

static void wasm_emit_span_pill_bg(float text_x, float adv_phys, float base_x_phys,
                                   float pen_y, float fpx, float line_h_phys, float scale,
                                   const wasm_span_pill_t *pill,
                                   const float clip[4], wasm_mat2d_t mat, float op) {
    if (!pill || pill->bg.a <= 0.001f || adv_phys <= 0.5f) return;
    float pill_h = fpx * 1.24f * scale + 3.0f * scale;
    float max_h  = line_h_phys - 1.0f * scale;
    if (pill_h > max_h) pill_h = max_h;
    if (pill_h < 2.0f) return;
    float py0 = pen_y + fmaxf(0.5f * scale, (line_h_phys - pill_h) * 0.5f);
    float px0 = text_x - pill->pad_l_phys;
    if (px0 < base_x_phys) px0 = base_x_phys;
    float pw  = (text_x + adv_phys + pill->pad_r_phys) - px0;
    float rad = (pill->radius_px > 0.0f ? pill->radius_px : 4.0f) * scale;
    float max_r = 0.5f * (pw < pill_h ? pw : pill_h);
    if (rad > max_r) rad = max_r;

    wasm_gpu_quad_t pq;
    wasm_init_quad_base(&pq, 0.0f, clip, mat, op);
    pq.rect[0] = px0; pq.rect[1] = py0; pq.rect[2] = pw; pq.rect[3] = pill_h;
    pq.radii[0] = pq.radii[1] = pq.radii[2] = pq.radii[3] = rad;
    wasm_set_quad_rgba(pq.fill_rgba, pill->bg);
    pq.params[2] = 1.0f;
    wasm_push_quad(&pq);
}

static const ig_text_span_t *wasm_span_at(const ig_text_span_t *spans, uint32_t span_count,
                                           uint32_t pos, uint32_t limit, uint32_t *out_end) {
    uint32_t next_start = limit;
    for (uint32_t si = 0u; si < span_count; si++) {
        uint32_t s0 = spans[si].start;
        uint32_t s1 = s0 + spans[si].len;
        if (s1 <= s0) continue;
        if (pos >= s0 && pos < s1) {
            *out_end = (s1 < limit) ? s1 : limit;
            return &spans[si];
        }
        if (s0 > pos && s0 < next_start) next_start = s0;
    }
    *out_end = next_start;
    return NULL;
}

static __attribute__((noinline)) float wasm_emit_word_runs(uint32_t slot, float fpx, float scale,
                                 float pen_x, float pen_y,
                                 ig_rgba_t col, float stem_dark,
                                 const char *txt, uint32_t len,
                                 float space_w_phys, bool measure_advance_out) {
    if (!txt || len == 0u) return 0.0f;
    uint32_t p = 0u;
    while (p < len && txt[p] != ' ') p++;
    if (p == len) {
        ig_wasm_js_emit_run(slot, fpx, scale, 0.0f, pen_x, pen_y,
                            col.r, col.g, col.b, col.a, stem_dark, txt, len);
        return measure_advance_out
             ? (wasm_measure_run_cached(slot, fpx, scale, 0.0f, txt, len) * scale)
             : 0.0f;
    }
    if (space_w_phys <= 0.0f) {
        space_w_phys = wasm_measure_run_cached(slot, fpx, scale, 0.0f, " ", 1u) * scale;
    }
    float cur_x = pen_x;
    p = 0u;
    while (p < len) {
        if (txt[p] == ' ') {
            uint32_t sp0 = p;
            while (p < len && txt[p] == ' ') p++;
            cur_x += (float)(p - sp0) * space_w_phys;
            continue;
        }
        uint32_t ws = p;
        while (p < len && txt[p] != ' ') p++;
        uint32_t wl = p - ws;
        ig_wasm_js_emit_run(slot, fpx, scale, 0.0f, cur_x, pen_y,
                            col.r, col.g, col.b, col.a, stem_dark, txt + ws, wl);
        if (p < len || measure_advance_out) {
            cur_x += wasm_measure_run_cached(slot, fpx, scale, 0.0f, txt + ws, wl) * scale;
        }
    }
    return cur_x - pen_x;
}

static float wasm_measure_spanned_range(const ig_render_cmd_t *cmd,
                                        const ig_text_span_t *spans, uint32_t span_count,
                                        uint32_t base_slot, float fpx, float scale,
                                        float ls_em, const char *txt, uint32_t r0, uint32_t r1) {
    float base_ls_phys = wasm_ls_phys(fpx, scale, ls_em);
    float total = 0.0f;
    uint32_t p = r0;
    bool prev_non_empty = false;
    while (p < r1) {
        uint32_t run_end = r1;
        const ig_text_span_t *sp = wasm_span_at(spans, span_count, p, r1, &run_end);
        uint32_t rslot = base_slot;
        if (sp) {
            uint8_t wt = sp->bold ? 3u : cmd->font_weight;
            rslot = wasm_font_slot(sp->monospace || cmd->monospace, wt, cmd->tabular_nums);
        }
        float rfpx = ig_span_font_px(sp, fpx, cmd->monospace);
        ig_span_pill_insets_t ins = ig_span_pill_insets(sp, p, run_end, rfpx);
        bool keep_whole = (sp && ig_span_has_pill(sp) && sp->bg_color.a > 0.001f);
        float run_w = keep_whole
                    ? wasm_measure_run_cached(rslot, rfpx, scale, ls_em, txt + p, run_end - p)
                    : wasm_measure_lines(rslot, rfpx, scale, ls_em, txt + p, run_end - p, false, 1e30f, NULL);
        if (prev_non_empty && base_ls_phys != 0.0f) total += base_ls_phys;
        total += (ins.left_outer + ins.left_inner) * scale
               + run_w * scale
               + (ins.right_inner + ins.right_outer) * scale;
        prev_non_empty = true;
        p = run_end;
    }
    return (ls_em < 0.0f && total < 0.0f) ? 0.0f : total;
}

static void wasm_emit_text(const ig_render_plan_t *plan, const ig_render_cmd_t *cmd,
                           float scale, bool is_dark, const float clip[4], wasm_mat2d_t mat, float op) {
    if (!plan->text_arena || cmd->text_len == 0u) return;
    const char *txt = plan->text_arena + cmd->text_offset;
    uint32_t len = cmd->text_len;
    float fpx = cmd->font_px > 1.0f ? cmd->font_px : 14.0f;
    float ls_em = wasm_clamp_ls_em(cmd->letter_spacing_em);
    float ls_phys = wasm_ls_phys(fpx, scale, ls_em);
    float line_h_phys = roundf(ceilf(fpx * 1.38f) * scale);
    bool is_axis_aligned = (fabsf(mat.b) < 1e-4f && fabsf(mat.c) < 1e-4f &&
                            fabsf(mat.a - 1.0f) < 1e-4f && fabsf(mat.d - 1.0f) < 1e-4f);
    float base_x_phys = cmd->rect.x * scale;
    float base_y_phys = is_axis_aligned ? roundf(cmd->rect.y * scale) : (cmd->rect.y * scale);
    float stem_dark_base = (is_dark && (cmd->color.r * 0.2126f + cmd->color.g * 0.7152f + cmd->color.b * 0.0722f > 0.35f)) ? 1.0f : 0.0f;

    memcpy(g_cur_clip, clip, sizeof(g_cur_clip));
    g_cur_mat[0] = mat.a; g_cur_mat[1] = mat.b; g_cur_mat[2] = mat.c; g_cur_mat[3] = mat.d;
    g_cur_tx[0] = mat.tx; g_cur_tx[1] = mat.ty; g_cur_tx[2] = op;

    const ig_text_span_t *spans = (cmd->span_count > 0u && plan->spans) ? (plan->spans + cmd->span_offset) : NULL;
    uint32_t span_count = spans ? cmd->span_count : 0u;
    uint32_t base_slot = wasm_font_slot(cmd->monospace, cmd->font_weight, cmd->tabular_nums);
    float max_w_phys = cmd->rect.w > 1.0f ? (cmd->rect.w * scale) : 1e6f;
    float space_w_phys = (span_count == 0u) ? (wasm_measure_run_cached(base_slot, fpx, scale, 0.0f, " ", 1u) * scale) : 0.0f;
    bool can_cull_y = is_axis_aligned && (clip[3] > clip[1]);
    float pen_y = base_y_phys;
    uint32_t pos = 0u;
    while (pos < len) {
        if (txt[pos] == '\n') { pen_y += line_h_phys; pos++; continue; }
        uint32_t ls = pos;
        uint32_t le = pos;
        float line_w_phys = 0.0f;
        if (!cmd->wrap) {
            while (pos < len && txt[pos] != '\n') pos++;
            le = pos;
            if (le > ls && txt[le - 1u] == '\r') le--;
            if (span_count > 0u || cmd->text_align != 0u) {
                line_w_phys = wasm_measure_spanned_range(cmd, spans, span_count,
                                                         base_slot, fpx, scale, ls_em, txt, ls, le);
            }
        } else {
            while (pos < len && txt[pos] == ' ') pos++;
            ls = pos;
            le = pos;
            float pending_sp_w = 0.0f;
            uint32_t pending_sp_cnt = 0u;
            bool has_pending_sp = false;
            while (pos < len && txt[pos] != '\n') {
                if (txt[pos] == ' ') {
                    uint32_t sp0 = pos;
                    while (pos < len && txt[pos] == ' ') pos++;
                    if (line_w_phys > 0.0f) {
                        if (span_count == 0u) {
                            pending_sp_w += (float)(pos - sp0) * space_w_phys;
                            pending_sp_cnt += (pos - sp0);
                        } else {
                            pending_sp_w += wasm_measure_spanned_range(cmd, spans, span_count,
                                                                       base_slot, fpx, scale, ls_em,
                                                                       txt, sp0, pos);
                        }
                        has_pending_sp = true;
                    }
                    continue;
                }
                uint32_t ws = pos;
                while (pos < len && txt[pos] != ' ' && txt[pos] != '\n') pos++;
                float ww = (span_count == 0u)
                         ? (wasm_measure_run_cached(base_slot, fpx, scale, ls_em, txt + ws, pos - ws) * scale)
                         : wasm_measure_spanned_range(cmd, spans, span_count, base_slot, fpx, scale, ls_em, txt, ws, pos);
                float sp_track = 0.0f;
                if (ls_phys != 0.0f && line_w_phys > 0.0f && has_pending_sp) {
                    sp_track = (span_count == 0u) ? ((float)(pending_sp_cnt + 1u) * ls_phys)
                                                  : (2.0f * ls_phys);
                }
                float need = line_w_phys + pending_sp_w + sp_track + ww;
                if (ls_phys < 0.0f && need < 0.0f) need = 0.0f;
                if (line_w_phys > 0.0f && max_w_phys > fpx * scale * 1.5f &&
                    need > max_w_phys + 0.5f * scale) {
                    pos = ws;
                    break;
                }
                line_w_phys = need;
                le = pos;
                pending_sp_w = 0.0f;
                pending_sp_cnt = 0u;
                has_pending_sp = false;
            }
        }
        bool line_visible = !can_cull_y ||
                            ((pen_y + mat.ty + line_h_phys >= clip[1] - 4.0f) &&
                             (pen_y + mat.ty <= clip[3] + 4.0f));
        if (le > ls && line_visible) {
            float dx_phys = 0.0f;
            if (cmd->text_align == (uint8_t)IG_TEXT_CENTER) {
                dx_phys = fmaxf(0.0f, (cmd->rect.w * scale - line_w_phys) * 0.5f);
            } else if (cmd->text_align == (uint8_t)IG_TEXT_RIGHT) {
                dx_phys = fmaxf(0.0f, cmd->rect.w * scale - line_w_phys);
            }
            float pen_x = base_x_phys + dx_phys;
            if (span_count == 0u) {
                if (ls_em != 0.0f) {
                    ig_wasm_js_emit_run(base_slot, fpx, scale, ls_em, pen_x, pen_y,
                                        cmd->color.r, cmd->color.g, cmd->color.b, cmd->color.a,
                                        stem_dark_base, txt + ls, le - ls);
                } else {
                    (void)wasm_emit_word_runs(base_slot, fpx, scale, pen_x, pen_y,
                                              cmd->color, stem_dark_base,
                                              txt + ls, le - ls, space_w_phys, false);
                }
            } else {
                uint32_t p = ls;
                bool prev_run = false;
                while (p < le) {
                    uint32_t run_end = le;
                    const ig_text_span_t *sp = wasm_span_at(spans, span_count, p, le, &run_end);
                    uint32_t rslot = base_slot;
                    ig_rgba_t rcol = cmd->color;
                    float rsd = stem_dark_base;
                    bool rul = false;
                    if (sp) {
                        uint8_t wt = sp->bold ? 3u : cmd->font_weight;
                        rslot = wasm_font_slot(sp->monospace || cmd->monospace, wt, cmd->tabular_nums);
                        if (sp->fg_color.a > 1e-4f) rcol = sp->fg_color;
                        rsd = (is_dark && (rcol.r * 0.2126f + rcol.g * 0.7152f + rcol.b * 0.0722f > 0.35f)) ? 1.0f : 0.0f;
                        rul = sp->underline;
                    }
                    if (prev_run && ls_phys != 0.0f) pen_x += ls_phys;
                    float rfpx = ig_span_font_px(sp, fpx, cmd->monospace);
                    ig_span_pill_insets_t ins = ig_span_pill_insets(sp, p, run_end, rfpx);
                    float text_x = pen_x + (ins.left_outer + ins.left_inner) * scale;
                    bool has_pill = (sp && ig_span_has_pill(sp) && sp->bg_color.a > 0.001f);
                    float run_y = (rfpx < fpx) ? (pen_y + roundf((fpx - rfpx) * 0.50f * scale)) : pen_y;
                    float adv = 0.0f;
                    if (has_pill) {
                        adv = wasm_measure_run_cached(rslot, rfpx, scale, ls_em, txt + p, run_end - p) * scale;
                        float pad_l = (ins.left_inner  > 0.0f) ? (ins.left_inner  * scale) : (2.0f * scale);
                        float pad_r = (ins.right_inner > 0.0f) ? (ins.right_inner * scale) : (2.0f * scale);
                        wasm_span_pill_t pill = {
                            .bg         = sp->bg_color,
                            .radius_px  = sp->bg_radius_px,
                            .pad_l_phys = pad_l,
                            .pad_r_phys = pad_r,
                        };
                        wasm_emit_span_pill_bg(text_x, adv, base_x_phys, pen_y, fpx,
                                               line_h_phys, scale, &pill, clip, mat, op);
                        ig_wasm_js_emit_run(rslot, rfpx, scale, ls_em, text_x, run_y,
                                            rcol.r, rcol.g, rcol.b, rcol.a, rsd, txt + p, run_end - p);
                    } else if (ls_em != 0.0f) {
                        ig_wasm_js_emit_run(rslot, rfpx, scale, ls_em, text_x, run_y,
                                            rcol.r, rcol.g, rcol.b, rcol.a, rsd, txt + p, run_end - p);
                        adv = wasm_measure_run_cached(rslot, rfpx, scale, ls_em, txt + p, run_end - p) * scale;
                    } else {
                        adv = wasm_emit_word_runs(rslot, rfpx, scale, text_x, run_y,
                                                  rcol, rsd, txt + p, run_end - p, 0.0f, true);
                    }
                    if (rul && adv > 1.0f) {
                        wasm_gpu_quad_t uq;
                        wasm_init_quad_base(&uq, 0.0f, clip, mat, op);
                        uq.rect[0] = text_x; uq.rect[1] = run_y + rfpx * 1.12f * scale;
                        uq.rect[2] = adv;    uq.rect[3] = fmaxf(1.0f, roundf(1.25f * scale));
                        wasm_set_quad_rgba(uq.fill_rgba, rcol);
                        uq.params[2] = 1.0f;
                        wasm_push_quad(&uq);
                    }
                    pen_x = text_x + adv + (ins.right_inner + ins.right_outer) * scale;
                    prev_run = true;
                    p = run_end;
                }
            }
        }
        pen_y += line_h_phys;
        if (pos < len && txt[pos] == '\n') pos++;
    }
}

typedef struct {
    float    x0, y0, x1, y1;
    uint32_t shadow_node_raw;
} wasm_dirty_rect_t;

typedef struct {
    bool              has_blur;
    uint32_t          last_blur_q;
    uint32_t          last_blur_op_idx;
    wasm_dirty_rect_t rects[64];
    uint32_t          count;
    bool              overflow;
} wasm_blur_dirty_t;

static void wasm_blur_dirty_reset(wasm_blur_dirty_t *bd, uint32_t blur_q, uint32_t op_idx) {
    bd->has_blur         = true;
    bd->last_blur_q      = blur_q;
    bd->last_blur_op_idx = op_idx;
    bd->count            = 0u;
    bd->overflow         = false;
}

static __attribute__((noinline)) void wasm_blur_dirty_add(wasm_blur_dirty_t *bd, float x0, float y0, float x1, float y1,
                                uint32_t shadow_node_raw) {
    if (!bd->has_blur || bd->overflow) return;
    if (x1 <= x0 || y1 <= y0) return;
    if (bd->count < 64u) {
        wasm_dirty_rect_t *r = &bd->rects[bd->count++];
        r->x0 = x0; r->y0 = y0; r->x1 = x1; r->y1 = y1;
        r->shadow_node_raw = shadow_node_raw;
    } else {
        bd->overflow = true;
    }
}

static bool wasm_blur_dirty_overlaps(const wasm_blur_dirty_t *bd, float x0, float y0,
                                     float x1, float y1, uint32_t node_raw) {
    if (!bd->has_blur || bd->overflow) return true;
    for (uint32_t i = 0u; i < bd->count; i++) {
        const wasm_dirty_rect_t *r = &bd->rects[i];
        if (node_raw != 0u && r->shadow_node_raw == node_raw) continue;
        if (x0 < r->x1 && x1 > r->x0 && y0 < r->y1 && y1 > r->y0) return true;
    }
    return false;
}

static __attribute__((noinline)) void wasm_clip_intersect_rounded(const float prev_r[4], const float prev_rad[4],
                                        float x0, float y0, float x1, float y1,
                                        const float nr[4],
                                        float out_r[4], float out_rad[4]) {
    float ix0 = fmaxf(prev_r[0], x0);
    float iy0 = fmaxf(prev_r[1], y0);
    float ix1 = fminf(prev_r[2], x1);
    float iy1 = fminf(prev_r[3], y1);
    out_r[0] = ix0; out_r[1] = iy0; out_r[2] = ix1; out_r[3] = iy1;
    float r_tl = (ix0 > x0 + 0.5f || iy0 > y0 + 0.5f) ? 0.0f : nr[0];
    float r_tr = (ix1 < x1 - 0.5f || iy0 > y0 + 0.5f) ? 0.0f : nr[1];
    float r_br = (ix1 < x1 - 0.5f || iy1 < y1 - 0.5f) ? 0.0f : nr[2];
    float r_bl = (ix0 > x0 + 0.5f || iy1 < y1 - 0.5f) ? 0.0f : nr[3];
    if (ix0 <= prev_r[0] + 1.0f && iy0 <= prev_r[1] + 1.0f) r_tl = fmaxf(r_tl, prev_rad[0]);
    if (ix1 >= prev_r[2] - 1.0f && iy0 <= prev_r[1] + 1.0f) r_tr = fmaxf(r_tr, prev_rad[1]);
    if (ix1 >= prev_r[2] - 1.0f && iy1 >= prev_r[3] - 1.0f) r_br = fmaxf(r_br, prev_rad[2]);
    if (ix0 <= prev_r[0] + 1.0f && iy1 >= prev_r[3] - 1.0f) r_bl = fmaxf(r_bl, prev_rad[3]);
    out_rad[0] = r_tl; out_rad[1] = r_tr; out_rad[2] = r_br; out_rad[3] = r_bl;
}

static __attribute__((noinline)) void wasm_mat2d_bounds(wasm_mat2d_t m, float x, float y, float w, float h,
                              float *ox0, float *oy0, float *ox1, float *oy1) {
    float xs[4] = { x, x + w, x, x + w };
    float ys[4] = { y, y, y + h, y + h };
    float minx = 1e30f, miny = 1e30f, maxx = -1e30f, maxy = -1e30f;
    for (int k = 0; k < 4; k++) {
        float px = m.a * xs[k] + m.b * ys[k] + m.tx;
        float py = m.c * xs[k] + m.d * ys[k] + m.ty;
        if (px < minx) minx = px;
        if (py < miny) miny = py;
        if (px > maxx) maxx = px;
        if (py > maxy) maxy = py;
    }
    *ox0 = minx; *oy0 = miny; *ox1 = maxx; *oy1 = maxy;
}

static __attribute__((noinline)) void wasm_blur_dirty_add_xform(wasm_blur_dirty_t *bd, wasm_mat2d_t mat,
                                      const float clip[4], float x, float y, float w, float h) {
    if (!bd || !bd->has_blur || bd->overflow) return;
    float x0, y0, x1, y1;
    wasm_mat2d_bounds(mat, x, y, w, h, &x0, &y0, &x1, &y1);
    wasm_blur_dirty_add(bd, fmaxf(clip[0], x0), fmaxf(clip[1], y0),
                        fminf(clip[2], x1), fminf(clip[3], y1), 0u);
}

static void wasm_flatten_win(const wasm_win_slot_t *ws, float phys_w, float phys_h,
                             float scale, bool is_dark, wasm_blur_dirty_t *bd) {
    const ig_render_plan_t *plan = &ws->plan;
    float ox_phys = ws->offset_x * scale;
    float oy_phys = ws->offset_y * scale;

    /* Copy window's tessellated vectors into shared WASM vector buffer with vertex base offset */
    uint32_t vtx_base = g_vec_vtx_count;
    uint32_t idx_base = g_vec_idx_count;
    if (plan->vec_mesh.vtx_count > 0u && plan->vec_mesh.idx_count > 0u &&
        vtx_base + plan->vec_mesh.vtx_count <= WASM_MAX_VEC_VERTS &&
        idx_base + plan->vec_mesh.idx_count <= WASM_MAX_VEC_INDICES) {
        memcpy(g_vec_verts + vtx_base, plan->vec_mesh.verts,
               (size_t)plan->vec_mesh.vtx_count * sizeof(ig_vec_vtx_t));
        for (uint32_t k = 0u; k < plan->vec_mesh.idx_count; k++) {
            g_vec_indices[idx_base + k] = plan->vec_mesh.indices[k] + vtx_base;
        }
        g_vec_vtx_count += plan->vec_mesh.vtx_count;
        g_vec_idx_count += plan->vec_mesh.idx_count;
    }

    /* Portal drop shadow for popups & secondary windows */
    if (!ig_win_eq(ws->handle, g_primary_win)) {
        wasm_gpu_quad_t sh;
        memset(&sh, 0, sizeof(sh));
        sh.rect[0] = 0.0f; sh.rect[1] = 0.0f;
        sh.rect[2] = ws->w * scale; sh.rect[3] = ws->h * scale;
        sh.uv[0] = 0.0f; sh.uv[1] = 10.0f * scale; sh.uv[2] = 28.0f * scale; sh.uv[3] = 2.0f * scale;
        sh.fill_rgba[3] = is_dark ? 0.55f : 0.24f;
        sh.clip_rect[2] = phys_w; sh.clip_rect[3] = phys_h;
        sh.radii[0] = sh.radii[1] = sh.radii[2] = sh.radii[3] = 12.0f * scale;
        sh.params[0] = 2.0f;
        sh.xform_mat[0] = 1.0f; sh.xform_mat[3] = 1.0f;
        sh.xform_t[0] = ox_phys; sh.xform_t[1] = oy_phys; sh.xform_t[2] = 1.0f;
        wasm_push_quad(&sh);
        if (bd) wasm_blur_dirty_add(bd, 0.0f, 0.0f, phys_w, phys_h, 0u);
    }

    wasm_clip_entry_t clip_stack[32];
    int               clip_sp = 0;
    memset(&clip_stack[0], 0, sizeof(clip_stack[0]));
    clip_stack[0].screen_rect[0] = 0.0f;
    clip_stack[0].screen_rect[1] = 0.0f;
    clip_stack[0].screen_rect[2] = phys_w;
    clip_stack[0].screen_rect[3] = phys_h;
    memset(g_cur_clip_radii, 0, sizeof(g_cur_clip_radii));

    wasm_mat2d_t mat_stack[32];
    float        op_stack[32];
    int          lay_sp = 0;
    mat_stack[0] = wmat_id(ox_phys, oy_phys);
    op_stack[0]  = 1.0f;

    for (uint32_t i = 0u; i < plan->cmd_count; i++) {
        const ig_render_cmd_t   *c = &plan->cmds[i];
        wasm_mat2d_t             mat = mat_stack[lay_sp];
        float                    op  = op_stack[lay_sp];
        const wasm_clip_entry_t *ce  = &clip_stack[clip_sp];
        bool                     use_oriented = ce->has_oriented && wmat_approx_eq(&mat, &ce->clip_mat);
        const float             *screen_clip  = ce->screen_rect;
        const float             *clip         = use_oriented ? ce->local_rect : ce->screen_rect;
        if (use_oriented) {
            for (int rk = 0; rk < 4; rk++) g_cur_clip_radii[rk] = -(ce->local_radii[rk] + 1.0f);
        } else {
            memcpy(g_cur_clip_radii, ce->screen_radii, sizeof(g_cur_clip_radii));
        }

        switch (c->kind) {
            case IG_CMD_CLIP_PUSH:
                if (clip_sp + 1 < 32) {
                    float nx0, ny0, nx1, ny1;
                    float nr[4];
                    const float cr[4] = { c->radius.tl, c->radius.tr, c->radius.br, c->radius.bl };
                    if (c->border_w > 0.01f && c->rect.w > 0.0f && c->rect.h > 0.0f) {
                        float bw = c->border_w;
                        float bw_phys = fmaxf(1.0f, roundf(bw * scale));
                        nx0 = roundf((c->rect.x - bw) * scale) + bw_phys;
                        ny0 = roundf((c->rect.y - bw) * scale) + bw_phys;
                        nx1 = roundf((c->rect.x + c->rect.w + bw) * scale) - bw_phys;
                        ny1 = roundf((c->rect.y + c->rect.h + bw) * scale) - bw_phys;
                        if (nx1 < nx0) nx1 = nx0;
                        if (ny1 < ny0) ny1 = ny0;
                        for (int k = 0; k < 4; k++) {
                            nr[k] = (cr[k] > 0.001f) ? fmaxf(0.0f, (cr[k] + bw) * scale - bw_phys) : 0.0f;
                        }
                    } else {
                        nx0 = roundf(c->rect.x * scale);
                        ny0 = roundf(c->rect.y * scale);
                        nx1 = roundf((c->rect.x + c->rect.w) * scale);
                        ny1 = roundf((c->rect.y + c->rect.h) * scale);
                        nr[0] = c->radius.tl * scale;
                        nr[1] = c->radius.tr * scale;
                        nr[2] = c->radius.br * scale;
                        nr[3] = c->radius.bl * scale;
                    }
                    wasm_clip_entry_t *ne = &clip_stack[clip_sp + 1];
                    memset(ne, 0, sizeof(*ne));
                    bool mat_axis = (fabsf(mat.b) < 1e-4f && fabsf(mat.c) < 1e-4f);
                    if (mat_axis) {
                        float tx0 = mat.a * nx0 + mat.tx;
                        float tx1 = mat.a * nx1 + mat.tx;
                        if (tx0 > tx1) { float t = tx0; tx0 = tx1; tx1 = t; }
                        float ty0 = mat.d * ny0 + mat.ty;
                        float ty1 = mat.d * ny1 + mat.ty;
                        if (ty0 > ty1) { float t = ty0; ty0 = ty1; ty1 = t; }
                        float rsc = fminf(fabsf(mat.a), fabsf(mat.d));
                        for (int rk = 0; rk < 4; rk++) nr[rk] *= rsc;

                        wasm_clip_intersect_rounded(screen_clip, ce->screen_radii,
                                                    tx0, ty0, tx1, ty1, nr,
                                                    ne->screen_rect, ne->screen_radii);
                        ne->has_oriented = false;
                    } else {
                        float ax0, ay0, ax1, ay1;
                        wasm_mat2d_bounds(mat, nx0, ny0, nx1 - nx0, ny1 - ny0, &ax0, &ay0, &ax1, &ay1);
                        ne->screen_rect[0] = fmaxf(screen_clip[0], ax0);
                        ne->screen_rect[1] = fmaxf(screen_clip[1], ay0);
                        ne->screen_rect[2] = fminf(screen_clip[2], ax1);
                        ne->screen_rect[3] = fminf(screen_clip[3], ay1);
                        ne->has_oriented   = true;
                        ne->clip_mat       = mat;
                        if (ce->has_oriented && wmat_approx_eq(&mat, &ce->clip_mat)) {
                            wasm_clip_intersect_rounded(ce->local_rect, ce->local_radii,
                                                        nx0, ny0, nx1, ny1, nr,
                                                        ne->local_rect, ne->local_radii);
                        } else {
                            ne->local_rect[0] = nx0; ne->local_rect[1] = ny0;
                            ne->local_rect[2] = nx1; ne->local_rect[3] = ny1;
                            memcpy(ne->local_radii, nr, sizeof(ne->local_radii));
                        }
                    }
                    clip_sp++;
                }
                break;
            case IG_CMD_CLIP_POP:
                if (clip_sp > 0) clip_sp--;
                break;
            case IG_CMD_LAYER_PUSH:
                if (lay_sp + 1 < 32) {
                    wasm_mat2d_t lm = wmat_from_layer(c->transform, c->rect, scale);
                    mat_stack[lay_sp + 1] = wmat_mul(mat, lm);
                    op_stack[lay_sp + 1]  = op * c->opacity;
                    lay_sp++;
                }
                break;
            case IG_CMD_LAYER_POP:
                if (lay_sp > 0) lay_sp--;
                break;
            case IG_CMD_BACKDROP_BLUR: {
                float b_px = c->blur_px * scale;
                uint32_t blur_q = (uint32_t)floorf(fmaxf(0.0f, b_px) * 2.0f + 0.5f);
                float bx0, by0, bx1, by1;
                wasm_mat2d_bounds(mat, c->rect.x * scale, c->rect.y * scale,
                                  c->rect.w * scale, c->rect.h * scale, &bx0, &by0, &bx1, &by1);
                float qx0 = fmaxf(screen_clip[0], bx0);
                float qy0 = fmaxf(screen_clip[1], by0);
                float qx1 = fminf(screen_clip[2], bx1);
                float qy1 = fminf(screen_clip[3], by1);
                bool need_blur = !bd || !bd->has_blur || bd->last_blur_q != blur_q ||
                                 wasm_blur_dirty_overlaps(bd, qx0, qy0, qx1, qy1, c->node.raw);
                if (qx1 > qx0 && qy1 > qy0) {
                    float pad = ceilf(fminf(b_px, 32.0f) * 2.5f) + 24.0f;
                    float px0 = fmaxf(0.0f, qx0 - pad);
                    float py0 = fmaxf(0.0f, qy0 - pad);
                    float px1 = fminf(phys_w, qx1 + pad);
                    float py1 = fminf(phys_h, qy1 + pad);
                    if (need_blur && g_op_count < WASM_MAX_OPS) {
                        uint32_t op_idx = g_op_count++;
                        wasm_draw_op_t *bo = &g_ops[op_idx];
                        memset(bo, 0, sizeof(*bo));
                        bo->kind         = 2u; /* BLUR */
                        bo->blur_px      = b_px;
                        bo->clip_rect[0] = px0;
                        bo->clip_rect[1] = py0;
                        bo->clip_rect[2] = px1;
                        bo->clip_rect[3] = py1;
                        if (bd) wasm_blur_dirty_reset(bd, blur_q, op_idx);
                    } else if (!need_blur && bd && bd->has_blur && bd->last_blur_op_idx < g_op_count) {
                        wasm_draw_op_t *bo = &g_ops[bd->last_blur_op_idx];
                        if (bo->kind == 2u) {
                            if (px0 < bo->clip_rect[0]) bo->clip_rect[0] = px0;
                            if (py0 < bo->clip_rect[1]) bo->clip_rect[1] = py0;
                            if (px1 > bo->clip_rect[2]) bo->clip_rect[2] = px1;
                            if (py1 > bo->clip_rect[3]) bo->clip_rect[3] = py1;
                        }
                    }
                }
                wasm_gpu_quad_t q;
                wasm_init_quad_base(&q, 3.0f, clip, mat, op);
                q.rect[0] = c->rect.x * scale; q.rect[1] = c->rect.y * scale;
                q.rect[2] = c->rect.w * scale; q.rect[3] = c->rect.h * scale;
                wasm_set_quad_radii(q.radii, c->radius, scale);
                wasm_set_quad_rgba(q.fill_rgba, c->color);
                wasm_set_quad_rgba(q.border_rgba, c->border_color);
                q.params[1] = c->glass_crystal ? ((c->glass_bevel_px > 0.5f ? c->glass_bevel_px : 7.0f) * scale) : 0.0f;
                q.params[2] = c->glass_crystal ? 1.0f : 0.0f;
                q.params[3] = is_dark ? 1.0f : 0.0f;
                wasm_push_quad(&q);
                if (bd) {
                    wasm_blur_dirty_add(bd, fmaxf(screen_clip[0], bx0), fmaxf(screen_clip[1], by0),
                                        fminf(screen_clip[2], bx1), fminf(screen_clip[3], by1), 0u);
                }
                break;
            }
            case IG_CMD_SHADOW: {
                wasm_gpu_quad_t q;
                wasm_init_quad_base(&q, 2.0f, clip, mat, op);
                q.rect[0] = c->rect.x * scale; q.rect[1] = c->rect.y * scale;
                q.rect[2] = c->rect.w * scale; q.rect[3] = c->rect.h * scale;
                q.uv[0] = c->shadow_ox * scale; q.uv[1] = c->shadow_oy * scale;
                q.uv[2] = c->shadow_blur * scale; q.uv[3] = c->shadow_spread * scale;
                wasm_set_quad_rgba(q.fill_rgba, c->color);
                wasm_set_quad_radii(q.radii, c->radius, scale);
                wasm_push_quad(&q);
                break;
            }
            case IG_CMD_RECT: {
                wasm_gpu_quad_t q;
                wasm_init_quad_base(&q, 0.0f, clip, mat, op);
                bool is_axis = (fabsf(mat.b) < 1e-4f && fabsf(mat.c) < 1e-4f &&
                                fabsf(mat.a - 1.0f) < 1e-4f && fabsf(mat.d - 1.0f) < 1e-4f);
                if (is_axis) {
                    float rx0 = roundf(c->rect.x * scale);
                    float ry0 = roundf(c->rect.y * scale);
                    float rx1 = roundf((c->rect.x + c->rect.w) * scale);
                    float ry1 = roundf((c->rect.y + c->rect.h) * scale);
                    q.rect[0] = rx0; q.rect[1] = ry0;
                    q.rect[2] = (c->rect.w <= 4.0f)
                              ? fmaxf(1.0f, roundf(c->rect.w * scale))
                              : fmaxf(1.0f, rx1 - rx0);
                    q.rect[3] = (c->rect.h <= 4.0f)
                              ? fmaxf(1.0f, roundf(c->rect.h * scale))
                              : fmaxf(1.0f, ry1 - ry0);
                } else {
                    q.rect[0] = c->rect.x * scale; q.rect[1] = c->rect.y * scale;
                    q.rect[2] = c->rect.w * scale; q.rect[3] = c->rect.h * scale;
                }
                wasm_set_quad_rgba(q.fill_rgba, c->color);
                wasm_set_quad_rgba(q.border_rgba, c->border_color);
                wasm_set_quad_radii(q.radii, c->radius, scale);
                q.params[1] = (is_axis && c->border_w > 0.01f)
                            ? fmaxf(1.0f, roundf(c->border_w * scale))
                            : (c->border_w * scale);
                q.params[2] = (float)c->bg_kind;
                q.params[3] = c->grad_angle_deg * (3.14159265358979323846f / 180.0f);
                q.xform_t[3] = (float)(c->grad_stop_count >= 2u ? c->grad_stop_count : 2u);
                q.extra1[0]  = c->inner_rim;
                q.extra1[1]  = c->tactile_sheen;
                q.extra1[2]  = fmaxf(1.0f, scale);
                q.extra1[3]  = c->light_perim;
                if (c->bg_kind == IG_BG_LINEAR_GRAD || c->bg_kind == IG_BG_RADIAL_GRAD) {
                    const ig_grad_stop_t *gs = c->grad_stops;
                    float *dst_stops[4] = { q.grad_s0, q.grad_s1, q.grad_s2, q.grad_s3 };
                    for (int s = 0; s < 4; s++) {
                        wasm_set_quad_rgba(dst_stops[s], gs[s].color);
                        q.grad_pos[s] = gs[s].pos;
                    }
                }
                wasm_push_quad(&q);
                wasm_blur_dirty_add_xform(bd, mat, screen_clip, q.rect[0], q.rect[1], q.rect[2], q.rect[3]);
                break;
            }
            case IG_CMD_TEXT:
                wasm_emit_text(plan, c, scale, is_dark, clip, mat, op);
                wasm_blur_dirty_add_xform(bd, mat, screen_clip, c->rect.x * scale, c->rect.y * scale,
                                          c->rect.w * scale, c->rect.h * scale);
                break;
            case IG_CMD_ICON:
            case IG_CMD_VECTOR_PATH:
                if (c->vec_idx_count > 0u && idx_base + c->vec_idx_offset + c->vec_idx_count <= g_vec_idx_count &&
                    g_op_count < WASM_MAX_OPS) {
                    wasm_draw_op_t *vo = &g_ops[g_op_count++];
                    memset(vo, 0, sizeof(*vo));
                    vo->kind  = 1u; /* VECTOR */
                    vo->first = idx_base + c->vec_idx_offset;
                    vo->count = c->vec_idx_count;
                    vo->vp_scale_op[0] = phys_w; vo->vp_scale_op[1] = phys_h;
                    vo->vp_scale_op[2] = scale;  vo->vp_scale_op[3] = op;
                    memcpy(vo->clip_rect, clip, sizeof(vo->clip_rect));
                    vo->xform_mat[0] = mat.a; vo->xform_mat[1] = mat.b;
                    vo->xform_mat[2] = mat.c; vo->xform_mat[3] = mat.d;
                    vo->xform_t[0]   = mat.tx; vo->xform_t[1] = mat.ty;
                    vo->xform_t[2]   = use_oriented ? 1.0f : 0.0f;
                    wasm_blur_dirty_add_xform(bd, mat, screen_clip, c->rect.x * scale, c->rect.y * scale,
                                              c->rect.w * scale, c->rect.h * scale);
                }
                break;
            case IG_CMD_SHADER: {
                if (ig_ctx_has_shaders(g_ctx) && c->shader_id != 0u &&
                    g_shader_ubo_count < WASM_MAX_SHADER_DRAWS &&
                    g_op_count < WASM_MAX_OPS) {
                    float drs_req = plan->shader_render_scale;
                    bool use_drs  = (drs_req >= 0.25f && drs_req < 0.99f && phys_w >= 64.0f && phys_h >= 64.0f);
                    float drs_w = phys_w, drs_h = phys_h;
                    float sx = 1.0f, sy = 1.0f, sr = 1.0f;
                    if (use_drs) {
                        drs_w = floorf(phys_w * drs_req + 0.5f);
                        drs_h = floorf(phys_h * drs_req + 0.5f);
                        if (drs_w < 64.0f) drs_w = 64.0f;
                        if (drs_h < 64.0f) drs_h = 64.0f;
                        if (drs_w >= phys_w && drs_h >= phys_h) {
                            use_drs = false;
                            drs_w = phys_w;
                            drs_h = phys_h;
                        } else {
                            if (drs_w > phys_w) drs_w = phys_w;
                            if (drs_h > phys_h) drs_h = phys_h;
                            sx = drs_w / phys_w;
                            sy = drs_h / phys_h;
                            sr = 0.5f * (sx + sy);
                        }
                    }

                    uint32_t slot = g_shader_ubo_count++;
                    float *ubo = g_shader_ubos + (size_t)slot * 128u;
                    memset(ubo, 0, IG_SHADER_UBO_BYTES);
                    /* 0: u_rect_px */
                    ubo[0] = c->rect.x * scale * sx; ubo[1] = c->rect.y * scale * sy;
                    ubo[2] = c->rect.w * scale * sx; ubo[3] = c->rect.h * scale * sy;
                    /* 1: u_clip_rect */
                    ubo[4] = clip[0] * sx; ubo[5] = clip[1] * sy;
                    ubo[6] = clip[2] * sx; ubo[7] = clip[3] * sy;
                    /* 2: u_clip_radii */
                    const float *sh_cr = use_oriented ? ce->local_radii : ce->screen_radii;
                    ubo[8]  = sh_cr[0] * sr; ubo[9]  = sh_cr[1] * sr;
                    ubo[10] = sh_cr[2] * sr; ubo[11] = sh_cr[3] * sr;
                    /* 3: u_radii */
                    ubo[12] = c->radius.tl * scale * sr; ubo[13] = c->radius.tr * scale * sr;
                    ubo[14] = c->radius.br * scale * sr; ubo[15] = c->radius.bl * scale * sr;
                    /* 4: u_time_dpi */
                    ubo[16] = c->shader_time_sec; ubo[17] = c->shader_dt_sec;
                    ubo[18] = scale * sr;         ubo[19] = is_dark ? 1.0f : 0.0f;
                    /* 5: u_flags */
                    float plx = -1.0f, ply = -1.0f;
                    if (plan->has_pointer && c->rect.w > 0.5f && c->rect.h > 0.5f) {
                        float lx = ox_phys + plan->pointer_x * scale;
                        float ly = oy_phys + plan->pointer_y * scale;
                        (void)wmat_inv_pt(mat, lx, ly, &lx, &ly);
                        plx = (lx - c->rect.x * scale) / (c->rect.w * scale);
                        ply = (ly - c->rect.y * scale) / (c->rect.h * scale);
                    }
                    ubo[20] = op * c->opacity;
                    ubo[21] = plan->reduced_motion ? 1.0f : 0.0f;
                    ubo[22] = plx;
                    ubo[23] = ply;
                    /* 6: u_theme_bg */
                    ubo[24] = plan->theme_bg.r; ubo[25] = plan->theme_bg.g;
                    ubo[26] = plan->theme_bg.b; ubo[27] = plan->theme_bg.a;
                    /* 7: u_theme_accent */
                    ubo[28] = plan->theme_accent.r; ubo[29] = plan->theme_accent.g;
                    ubo[30] = plan->theme_accent.b; ubo[31] = plan->theme_accent.a;
                    /* 8..31: u_params[24] */
                    if (c->shader_param_count > 0u && plan->shader_params) {
                        uint32_t pc = c->shader_param_count;
                        if (pc > IG_SHADER_MAX_PARAMS) pc = IG_SHADER_MAX_PARAMS;
                        if (c->shader_param_offset + pc <= plan->shader_param_count) {
                            memcpy(ubo + 32, plan->shader_params + c->shader_param_offset,
                                   (size_t)pc * sizeof(float));
                        }
                    }

                    wasm_draw_op_t *so = &g_ops[g_op_count++];
                    memset(so, 0, sizeof(*so));
                    so->kind    = 3u; /* SHADER */
                    so->first   = slot;
                    so->count   = c->shader_id;
                    so->blur_px = use_drs ? 1.0f : 0.0f; /* 1.0 signals offscreen 1x DRS pass */
                    if (ig_ctx_has_images(g_ctx)) {
                        uint32_t sh_imgs[2] = { c->asset_id, c->image_b_id };
                        memcpy(&so->clip_rect[0], sh_imgs, sizeof(sh_imgs));
                    }
                    so->vp_scale_op[0] = drs_w;      so->vp_scale_op[1] = drs_h;
                    so->vp_scale_op[2] = scale * sr; so->vp_scale_op[3] = is_dark ? 1.0f : 0.0f;
                    so->xform_mat[0] = mat.a;
                    so->xform_mat[1] = mat.b * (sx / sy);
                    so->xform_mat[2] = mat.c * (sy / sx);
                    so->xform_mat[3] = mat.d;
                    so->xform_t[0]   = mat.tx * sx;
                    so->xform_t[1]   = mat.ty * sy;
                    so->xform_t[2]   = op * c->opacity;
                    so->xform_t[3]   = use_oriented ? 1.0f : 0.0f;
                    wasm_blur_dirty_add_xform(bd, mat, screen_clip, c->rect.x * scale, c->rect.y * scale,
                                              c->rect.w * scale, c->rect.h * scale);
                }
                break;
            }
            case IG_CMD_IMAGE: {
                if (ig_ctx_has_images(g_ctx) && c->asset_id != 0u &&
                    c->rect.w > 0.01f && c->rect.h > 0.01f) {
                    wasm_gpu_quad_t q;
                    memset(&q, 0, sizeof(q));
                    bool is_axis = (fabsf(mat.b) < 1e-4f && fabsf(mat.c) < 1e-4f &&
                                    fabsf(mat.a - 1.0f) < 1e-4f && fabsf(mat.d - 1.0f) < 1e-4f);
                    if (is_axis) {
                        float rx0 = roundf(c->rect.x * scale);
                        float ry0 = roundf(c->rect.y * scale);
                        float rx1 = roundf((c->rect.x + c->rect.w) * scale);
                        float ry1 = roundf((c->rect.y + c->rect.h) * scale);
                        q.rect[0] = rx0; q.rect[1] = ry0;
                        q.rect[2] = fmaxf(1.0f, rx1 - rx0);
                        q.rect[3] = fmaxf(1.0f, ry1 - ry0);
                    } else {
                        q.rect[0] = c->rect.x * scale; q.rect[1] = c->rect.y * scale;
                        q.rect[2] = c->rect.w * scale; q.rect[3] = c->rect.h * scale;
                    }
                    q.uv[0] = c->img_uv[0]; q.uv[1] = c->img_uv[1];
                    q.uv[2] = c->img_uv[2]; q.uv[3] = c->img_uv[3];
                    bool has_tint = (c->color.r > 0.0f || c->color.g > 0.0f || c->color.b > 0.0f || c->color.a > 0.0f);
                    q.fill_rgba[0] = has_tint ? c->color.r : 1.0f;
                    q.fill_rgba[1] = has_tint ? c->color.g : 1.0f;
                    q.fill_rgba[2] = has_tint ? c->color.b : 1.0f;
                    q.fill_rgba[3] = has_tint ? c->color.a : 1.0f;
                    q.border_rgba[0] = fminf(q.uv[0], q.uv[2]);
                    q.border_rgba[1] = fminf(q.uv[1], q.uv[3]);
                    q.border_rgba[2] = fmaxf(q.uv[0], q.uv[2]);
                    q.border_rgba[3] = fmaxf(q.uv[1], q.uv[3]);
                    memcpy(q.clip_rect, clip, sizeof(q.clip_rect));
                    q.radii[0] = c->radius.tl * scale; q.radii[1] = c->radius.tr * scale;
                    q.radii[2] = c->radius.br * scale; q.radii[3] = c->radius.bl * scale;
                    uint32_t mips = 1u;
                    if ((c->img_flags & IG_IMAGE_MIPMAP) != 0u && (c->img_tex_w > 1u || c->img_tex_h > 1u)) {
                        uint32_t md = c->img_tex_w > c->img_tex_h ? c->img_tex_w : c->img_tex_h;
                        while (md > 1u && mips < 16u) { md >>= 1u; mips++; }
                    }
                    uint32_t img_flg = ((c->img_flags & IG_IMAGE_DATA_LINEAR) ? 1u : 0u)
                                     | ((c->img_flags & IG_IMAGE_PREMUL) ? 2u : 0u)
                                     | ((mips > 1u) ? 4u : 0u)
                                     | (c->img_dimmed ? 8u : 0u);
                    q.params[0] = 4.0f;
                    q.params[1] = c->blur_px * scale;
                    q.params[2] = c->img_saturation;
                    q.params[3] = (float)img_flg;
                    q.xform_mat[0] = mat.a; q.xform_mat[1] = mat.b;
                    q.xform_mat[2] = mat.c; q.xform_mat[3] = mat.d;
                    q.xform_t[0]   = mat.tx; q.xform_t[1] = mat.ty;
                    q.xform_t[2]   = op * c->opacity;
                    q.xform_t[3]   = (mips > 1u) ? (float)(mips - 1u) : 0.0f;
                    q.extra1[0]    = (float)c->img_tex_w;
                    q.extra1[1]    = (float)c->img_tex_h;
                    wasm_push_image_quad(&q, c->asset_id);
                    wasm_blur_dirty_add_xform(bd, mat, screen_clip, q.rect[0], q.rect[1], q.rect[2], q.rect[3]);
                }
                break;
            }
            default:
                break;
        }
    }
}

/* ==================== WASM Exported Lifecycle & Input API ==================== */

/* Weak hooks so apps may provide EITHER standard main() calling ig_app_run()
 * (zero #ifdef __wasm__) OR legacy ig_wasm_app_entry(), and optional OS plumbing
 * from libigni_wasm_os.a strips to 0 B when unused. */
__attribute__((weak)) void ig_wasm_app_entry(void);
__attribute__((weak)) int  main(int argc, char **argv);
__attribute__((weak)) void ig_wasm_os_attach(ig_backend_vtable_t *vt);

ig_ctx_t *ig_wasm_internal_ctx(void)         { return g_ctx; }
ig_win_t  ig_wasm_internal_primary_win(void) { return g_primary_win; }
void      ig_wasm_internal_mark_dirty(void)  { g_force_redraw = true; g_frame_dirty = true; g_a11y_force_sync = true; }

int ig_app_run(const ig_app_desc_t *desc, int argc, char **argv) {
    (void)argc; (void)argv;
    if (!desc) return 2;
    ig_wasm_app_t app;
    memset(&app, 0, sizeof(app));
    app.title          = desc->title;
    app.on_mount       = desc->on_mount;
    app.on_tick        = desc->on_tick;
    app.on_hash_change = desc->on_route;
    app.ud             = desc->ud;
    ig_wasm_register_v1_app(&app);
    return 0;
}

__attribute__((export_name("ig_wasm_init")))
int ig_wasm_init(float w, float h, float scale) {
    g_vp_w = w > 1.0f ? w : 1280.0f;
    g_vp_h = h > 1.0f ? h : 800.0f;
    g_dpi  = scale >= 0.24f ? scale : 1.0f;
    g_last_ms = ig_wasm_js_now_ms();
    g_force_redraw = true;
    g_frame_dirty  = true;

    if (!g_app_registered && ig_wasm_app_entry) {
        ig_wasm_app_entry();
    }
    if (!g_app_registered && main) {
        char *dummy_argv[2] = { (char *)"igni", NULL };
        (void)main(1, dummy_argv);
    }
    if (!g_app_registered) return 0;

    g_ctx = ig_ctx_create();
    if (!g_ctx) return 0;
    if (g_pending_gpu_tier >= (int)IG_GPU_TIER_SOFTWARE && g_pending_gpu_tier <= (int)IG_GPU_TIER_FULL) {
        ig_ctx_set_gpu_tier(g_ctx, (ig_gpu_tier_t)g_pending_gpu_tier);
    }

    ig_backend_vtable_t vt;
    memset(&vt, 0, sizeof(vt));
    vt.name              = "wasm-webgpu-webgl2";
    vt.now_ms            = wasm_now_ms;
    vt.now_ms_f64        = wasm_now_ms_f64;
    vt.win_create        = wasm_win_create;
    vt.popup_create      = wasm_popup_create;
    vt.win_destroy       = wasm_win_destroy;
    vt.win_set_title     = wasm_win_set_title;
    vt.win_set_route     = wasm_win_set_route;
    vt.measure_text_w    = wasm_measure_text_w;
    vt.measure_text_ex   = wasm_measure_text_ex;
    vt.measure_advance   = wasm_measure_advance;
    vt.clipboard_get     = wasm_clipboard_get;
    vt.clipboard_set     = wasm_clipboard_set;
    vt.open_url          = wasm_open_url;
    vt.resolve_url       = wasm_resolve_url;
    vt.load_system_theme = wasm_load_system_theme;
    vt.sync_a11y_changes = wasm_sync_a11y;
    vt.router_sync_url   = wasm_router_sync_url;
    vt.chunk_prefetch    = wasm_chunk_prefetch;
    vt.chunk_request     = wasm_chunk_request;
    if (ig_wasm_os_attach) ig_wasm_os_attach(&vt);
    ig_ctx_set_backend(g_ctx, &vt);
    ig_ctx_set_tab_yield_at_boundary(g_ctx, true);
    ig_ctx_set_host_owns_nav_shortcuts(g_ctx, true);
    ig_ctx_set_shortcut_flags(g_ctx, IG_SHORTCUT_WEB_DEFAULTS);
    if (g_pending_reduced_motion >= 0) {
        ig_theme_set_reduced_motion(g_ctx, g_pending_reduced_motion != 0);
    }
    if (g_pending_preset >= 0 && g_pending_preset <= 3) {
        ig_theme_apply_preset(g_ctx, (ig_theme_preset_t)g_pending_preset);
    } else if (g_pending_color_scheme >= 0) {
        ig_theme_set_dark(g_ctx, g_pending_color_scheme != 0);
    }
    if (g_pending_zoom >= 0.5f && g_pending_zoom <= 2.5f) {
        ig_theme_set_zoom(g_ctx, g_pending_zoom);
    }
    if (g_pending_high_contrast >= 0) {
        ig_theme_set_high_contrast(g_ctx, g_pending_high_contrast != 0);
    }

    g_primary_win = ig_win_create(g_ctx, g_app_desc.title ? g_app_desc.title : "Igni",
                                   g_vp_w, g_vp_h, g_dpi);
    if (ig_win_is_null(g_primary_win)) return 0;
    (void)ig_timers_tick(g_ctx, (uint64_t)ig_wasm_now_ms_f64());
    if (g_app_desc.on_mount) g_app_desc.on_mount(g_ctx, g_primary_win, g_app_desc.ud);
    g_last_synced_preset = (int)ig_theme_get_preset(g_ctx);
    return 1;
}

__attribute__((export_name("ig_wasm_resize")))
void ig_wasm_resize(float w, float h, float scale) {
    float prev_dpi = g_dpi;
    g_vp_w = w > 1.0f ? w : 1.0f;
    g_vp_h = h > 1.0f ? h : 1.0f;
    g_dpi  = scale >= 0.24f ? scale : 1.0f;
    bool dpi_changed = (fabsf(g_dpi - prev_dpi) > 0.005f);
    if (dpi_changed) wasm_wcache_invalidate();
    g_last_resize_ms = ig_wasm_js_now_ms();
    g_force_redraw = true;
    g_frame_dirty  = true;
    if (g_ctx && !ig_win_is_null(g_primary_win)) {
        ig_win_resize(g_ctx, g_primary_win, g_vp_w, g_vp_h, g_dpi);
        wasm_win_slot_t *ps = find_wasm_win(g_primary_win);
        if (ps) { ps->w = g_vp_w; ps->h = g_vp_h; }
        /* Keep any floating secondary/popup portals inside the resized viewport */
        for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
            if (!g_wins[i].active || ig_win_eq(g_wins[i].handle, g_primary_win)) continue;
            if (dpi_changed) {
                ig_win_resize(g_ctx, g_wins[i].handle, g_wins[i].w, g_wins[i].h, g_dpi);
            }
            if (g_wins[i].offset_x + g_wins[i].w > g_vp_w - 8.0f) {
                g_wins[i].offset_x = floorf(fmaxf(8.0f, g_vp_w - g_wins[i].w - 8.0f));
            }
            if (g_wins[i].offset_y + g_wins[i].h > g_vp_h - 8.0f) {
                g_wins[i].offset_y = floorf(fmaxf(8.0f, g_vp_h - g_wins[i].h - 8.0f));
            }
        }
    }
}

static __attribute__((noinline)) wasm_win_slot_t *pick_win_at(float x, float y, float *lx, float *ly) {
    /* Hit-test top-most popups first, then secondary windows, then primary (exact reverse render Z-order) */
    for (int pass = 0; pass < 2; pass++) {
        bool want_popup = (pass == 0);
        for (int i = (int)WASM_MAX_WINS - 1; i >= 0; i--) {
            wasm_win_slot_t *s = &g_wins[i];
            if (!s->active || ig_win_eq(s->handle, g_primary_win)) continue;
            if (s->is_popup != want_popup) continue;
            if (x >= s->offset_x && x <= s->offset_x + s->w &&
                y >= s->offset_y && y <= s->offset_y + s->h) {
                *lx = x - s->offset_x; *ly = y - s->offset_y;
                return s;
            }
        }
    }
    wasm_win_slot_t *p = find_wasm_win(g_primary_win);
    *lx = x; *ly = y;
    return p;
}

__attribute__((export_name("ig_wasm_pointer_move")))
void ig_wasm_pointer_move(float x, float y, double now_ms) {
    if (!g_ctx) return;
    float lx = x, ly = y;
    wasm_win_slot_t *w = pick_win_at(x, y, &lx, &ly);
    if (w) ig_input_pointer_move(g_ctx, w->handle, lx, ly, (uint64_t)now_ms);
}

__attribute__((export_name("ig_wasm_pointer_leave")))
void ig_wasm_pointer_leave(double now_ms) {
    if (!g_ctx || ig_win_is_null(g_primary_win)) return;
    ig_input_pointer_leave(g_ctx, g_primary_win, (uint64_t)now_ms);
}

__attribute__((export_name("ig_wasm_pointer_button")))
void ig_wasm_pointer_button(float x, float y, uint32_t btn, int pressed, double now_ms) {
    if (!g_ctx) return;
    g_last_resize_ms = 0.0; /* user interaction flushes any deferred resize/scroll ARIA sync immediately */
    g_last_scroll_ms = 0.0;
    float lx = x, ly = y;
    wasm_win_slot_t *w = pick_win_at(x, y, &lx, &ly);
    /* Clicking outside an open popup dismisses it cleanly (matching xdg_popup grab) */
    if (pressed && w && ig_win_eq(w->handle, g_primary_win)) {
        for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
            if (g_wins[i].active && g_wins[i].is_popup) {
                ig_win_destroy(g_ctx, g_wins[i].handle);
            }
        }
    }
    if (!w) return;
    if (pressed) {
        g_focused_win = w->handle;
        ig_input_pointer_down(g_ctx, w->handle, lx, ly, (uint8_t)btn, (uint64_t)now_ms);
    } else {
        ig_input_pointer_up(g_ctx, w->handle, lx, ly, (uint8_t)btn, (uint64_t)now_ms);
    }
}

__attribute__((export_name("ig_wasm_set_mods")))
void ig_wasm_set_mods(uint32_t mods) {
    if (g_ctx) ig_input_set_mods(g_ctx, mods);
}

__attribute__((export_name("ig_wasm_hovered_href_len")))
uint32_t ig_wasm_hovered_href_len(void) {
    if (!g_ctx) return 0u;
    ig_node_t hov = ig_hovered_node(g_ctx);
    while (!ig_node_is_null(hov)) {
        const char *href = ig_a11y_get_href(g_ctx, hov);
        if (href && href[0]) return (uint32_t)strlen(href);
        hov = ig_node_parent(g_ctx, hov);
    }
    return 0u;
}

__attribute__((export_name("ig_wasm_context_menu")))
uint32_t ig_wasm_context_menu(float x, float y, uint32_t mods, double now_ms) {
    if (!g_ctx) return 0u;
    g_last_resize_ms = 0.0;
    float lx = x, ly = y;
    wasm_win_slot_t *w = pick_win_at(x, y, &lx, &ly);
    if (!w) return 0u;
    g_focused_win = w->handle;
    bool handled = ig_input_context_menu(g_ctx, w->handle, lx, ly, mods, (uint64_t)now_ms);
    if (handled) {
        g_force_redraw = true;
        g_a11y_force_sync = true;
        g_last_scroll_ms = 0.0;
    } else {
        g_a11y_urgent_dirty = true;
    }
    return handled ? 1u : 0u;
}

__attribute__((export_name("ig_wasm_wheel_ex")))
void ig_wasm_wheel_ex(float x, float y, float dx, float dy,
                      int32_t v120_x, int32_t v120_y, int32_t source,
                      int smooth, double now_ms) {
    if (!g_ctx) return;
    float lx = x, ly = y;
    wasm_win_slot_t *w = pick_win_at(x, y, &lx, &ly);
    if (w) {
        ig_wheel_source_t src = (source >= 0 && source <= 2) ? (ig_wheel_source_t)source : IG_WHEEL_TOUCHPAD;
        ig_input_wheel_v120(g_ctx, w->handle, lx, ly, dx, dy, v120_x, v120_y,
                            src, smooth != 0, (uint64_t)now_ms);
        g_a11y_scroll_dirty = true;
        g_last_scroll_ms    = now_ms > 0.0 ? now_ms : ig_wasm_js_now_ms();
    }
}

__attribute__((export_name("ig_wasm_wheel")))
void ig_wasm_wheel(float x, float y, float dx, float dy, int smooth, double now_ms) {
    int32_t vx = (smooth && dx != 0.0f) ? (dx > 0.0f ? 120 : -120) : 0;
    int32_t vy = (smooth && dy != 0.0f) ? (dy > 0.0f ? 120 : -120) : 0;
    ig_wasm_wheel_ex(x, y, dx, dy, vx, vy, smooth ? 0 : 1, smooth, now_ms);
}

__attribute__((export_name("ig_wasm_pointer_cancel")))
void ig_wasm_pointer_cancel(double now_ms) {
    if (!g_ctx) return;
    (void)now_ms;
    g_touch_win_active = false;
    g_touch_win        = IG_WIN_NULL;
    /* Browser pointercancel / window blur / tab hidden cancels active input across all virtual windows */
    ig_input_pointer_cancel(g_ctx, IG_WIN_NULL);
}

__attribute__((export_name("ig_wasm_touch_down")))
void ig_wasm_touch_down(int32_t touch_id, float x, float y, double now_ms) {
    if (!g_ctx) return;
    g_last_resize_ms = 0.0;
    if (g_touch_win_active) return;
    float lx = x, ly = y;
    wasm_win_slot_t *w = pick_win_at(x, y, &lx, &ly);
    if (w && ig_win_eq(w->handle, g_primary_win)) {
        for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
            if (g_wins[i].active && g_wins[i].is_popup) {
                ig_win_destroy(g_ctx, g_wins[i].handle);
            }
        }
    }
    if (!w) return;
    g_focused_win      = w->handle;
    g_touch_win_active = true;
    g_touch_active_id  = touch_id;
    g_touch_win        = w->handle;
    ig_input_touch_down(g_ctx, w->handle, touch_id, lx, ly, (uint64_t)now_ms);
}

__attribute__((export_name("ig_wasm_touch_move")))
void ig_wasm_touch_move(int32_t touch_id, float x, float y, double now_ms) {
    if (!g_ctx) return;
    float lx = x, ly = y;
    wasm_win_slot_t *w = NULL;
    if (g_touch_win_active && touch_id == g_touch_active_id) {
        w = find_wasm_win(g_touch_win);
        if (w) { lx = x - w->offset_x; ly = y - w->offset_y; }
    }
    if (!w) w = pick_win_at(x, y, &lx, &ly);
    if (w) {
        ig_input_touch_move(g_ctx, w->handle, touch_id, lx, ly, (uint64_t)now_ms);
        g_a11y_scroll_dirty = true;
        g_last_scroll_ms    = now_ms > 0.0 ? now_ms : ig_wasm_js_now_ms();
    }
}

__attribute__((export_name("ig_wasm_touch_up")))
void ig_wasm_touch_up(int32_t touch_id, float x, float y, double now_ms) {
    if (!g_ctx) return;
    float lx = x, ly = y;
    wasm_win_slot_t *w = NULL;
    bool touch_ended = false;
    if (g_touch_win_active && touch_id == g_touch_active_id) {
        w = find_wasm_win(g_touch_win);
        if (w) { lx = x - w->offset_x; ly = y - w->offset_y; }
        g_touch_win_active = false;
        g_touch_win = IG_WIN_NULL;
        touch_ended = true;
    }
    if (!w) w = pick_win_at(x, y, &lx, &ly);
    if (w) ig_input_touch_up(g_ctx, w->handle, touch_id, lx, ly, (uint64_t)now_ms);
    if (touch_ended && g_a11y_scroll_dirty && g_last_scroll_ms <= 0.0) {
        g_last_scroll_ms = now_ms > 0.0 ? now_ms : ig_wasm_js_now_ms();
    }
}

__attribute__((export_name("ig_wasm_touch_cancel")))
void ig_wasm_touch_cancel(int32_t touch_id, double now_ms) {
    if (!g_ctx) return;
    ig_win_t target_win = g_primary_win;
    bool touch_ended = false;
    if (g_touch_win_active && (touch_id < 0 || touch_id == g_touch_active_id)) {
        target_win = g_touch_win;
        g_touch_win_active = false;
        g_touch_win = IG_WIN_NULL;
        touch_ended = true;
    }
    ig_input_touch_cancel(g_ctx, target_win, touch_id, (uint64_t)now_ms);
    if (touch_ended && g_a11y_scroll_dirty && g_last_scroll_ms <= 0.0) {
        g_last_scroll_ms = now_ms > 0.0 ? now_ms : ig_wasm_js_now_ms();
    }
}

__attribute__((export_name("ig_wasm_key")))
uint32_t ig_wasm_key(uint32_t key, uint32_t mods, int pressed, const char *txt, uint32_t txt_len, double now_ms) {
    if (!g_ctx) return 0u;
    g_last_resize_ms = 0.0; /* keyboard interaction flushes any deferred resize ARIA sync immediately */
    /* Option 1 (Core-First Crisp Zoom): Igni owns Ctrl/Cmd++/-/0 rem reflow zoom
     * identically across Safari/WebKit, Zen, Chrome, and Native desktop. */
    if (pressed && ((mods & (IG_MOD_CTRL | IG_MOD_SUPER)) != 0u) && ((mods & IG_MOD_ALT) == 0u)) {
        const ig_theme_t *th = ig_ctx_theme(g_ctx);
        float z = th ? th->zoom : 1.0f;
        if (key == IG_KEY_PLUS) {
            float nz = ig_clampf(z + 0.10f, 0.6f, 2.2f);
            wasm_wcache_invalidate();
            ig_theme_set_zoom(g_ctx, nz);
            ig_wasm_js_on_zoom_change(nz);
            g_force_redraw = true;
            g_a11y_force_sync = true;
            return 1u;
        }
        if (key == IG_KEY_MINUS) {
            float nz = ig_clampf(z - 0.10f, 0.6f, 2.2f);
            wasm_wcache_invalidate();
            ig_theme_set_zoom(g_ctx, nz);
            ig_wasm_js_on_zoom_change(nz);
            g_force_redraw = true;
            g_a11y_force_sync = true;
            return 1u;
        }
        if (key == IG_KEY_0) {
            if (fabsf(z - 1.0f) > 0.005f) {
                wasm_wcache_invalidate();
                ig_theme_set_zoom(g_ctx, 1.0f);
                ig_wasm_js_on_zoom_change(1.0f);
                g_force_redraw = true;
                g_a11y_force_sync = true;
                return 3u; /* consumed + preventDefault (avoids double-fire; 2nd press resets browser zoom) */
            }
            return 0u; /* already 100%: let browser reset any saved browser zoom */
        }
    }
    ig_win_t target_win = wasm_active_input_win();
    bool find_consumed = false;
    if (pressed && ((mods & IG_MOD_ALT) == 0u)) {
        uint32_t ch = (key >= IG_KEY_CHAR) ? (key - IG_KEY_CHAR) : 0u;
        if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';
        bool mod_cmd = (mods & (IG_MOD_CTRL | IG_MOD_SUPER)) != 0u;
        if (mod_cmd && ((mods & IG_MOD_SHIFT) == 0u) && ch == 'f') {
            find_consumed = ig_ctx_has_find_win(g_ctx, target_win);
        } else if (key == IG_KEY_F3 || (mod_cmd && ch == 'g')) {
            find_consumed = ig_ctx_find_is_open(g_ctx, target_win);
        }
    }
    ig_node_t trap_before  = ig_focus_trap_current(g_ctx);
    ig_node_t focus_before = ig_focus_get(g_ctx);
    uint32_t   wins_before  = wasm_count_active_wins();

    char key_txt[32];
    key_txt[0] = '\0';
    if (txt && txt_len > 0u) {
        uint32_t n = txt_len < 31u ? txt_len : 31u;
        memcpy(key_txt, txt, n);
        key_txt[n] = '\0';
    }

    /* Always route keys (including Escape) to core FIRST so modals/palettes/menus handle them. */
    ig_input_key_ex(g_ctx, target_win, key, mods, pressed != 0, key_txt[0] ? key_txt : NULL, (uint64_t)now_ms);
    bool consumed = ig_input_key_consumed(g_ctx);

    if (pressed && key == IG_KEY_ESCAPE) {
        bool core_handled = !ig_node_eq(trap_before, ig_focus_trap_current(g_ctx)) ||
                            !ig_node_eq(focus_before, ig_focus_get(g_ctx)) ||
                            wasm_count_active_wins() < wins_before;
        if (!core_handled) {
            /* Dismiss top-most popup first, then secondary window if no popup is open. */
            for (int pass = 0; pass < 2; pass++) {
                bool want_popup = (pass == 0);
                for (int i = (int)WASM_MAX_WINS - 1; i >= 0; i--) {
                    if (g_wins[i].active && !ig_win_eq(g_wins[i].handle, g_primary_win) &&
                        g_wins[i].is_popup == want_popup) {
                        ig_win_destroy(g_ctx, g_wins[i].handle);
                        return 1u;
                    }
                }
            }
        }
    }
    if (pressed && key_txt[0] && (mods & (IG_MOD_CTRL | IG_MOD_ALT | IG_MOD_SUPER)) == 0u) {
        ig_input_text(g_ctx, wasm_active_input_win(), key_txt, (uint64_t)now_ms);
        consumed = true;
    }
    if (pressed && consumed &&
        (key == IG_KEY_SPACE || key == IG_KEY_PAGE_UP || key == IG_KEY_PAGE_DOWN ||
         key == IG_KEY_HOME || key == IG_KEY_END)) {
        g_a11y_scroll_dirty = true;
        g_last_scroll_ms    = now_ms > 0.0 ? now_ms : ig_wasm_js_now_ms();
    }
    uint32_t ret = consumed ? 1u : 0u;
    if (find_consumed && consumed) ret |= 3u; /* bit 0 = consumed, bit 1 = preventDefault (Ctrl/Cmd+F, F3, Ctrl/Cmd+G) */
    return ret;
}

__attribute__((export_name("ig_wasm_input_text")))
void ig_wasm_input_text(const char *txt, uint32_t txt_len, double now_ms) {
    if (!g_ctx || !txt || txt_len == 0u) return;
    g_last_resize_ms = 0.0;
    ig_win_t target_win = wasm_active_input_win();
    uint32_t pos = 0u;
    while (pos < txt_len) {
        uint32_t chunk = txt_len - pos;
        if (chunk > 31u) {
            chunk = 31u;
            /* Step back to valid UTF-8 lead byte so multi-byte glyphs are never split */
            while (chunk > 1u && (((uint8_t)txt[pos + chunk] & 0xC0u) == 0x80u)) {
                chunk--;
            }
        }
        char buf[32];
        memcpy(buf, txt + pos, chunk);
        buf[chunk] = '\0';
        ig_input_text(g_ctx, target_win, buf, (uint64_t)now_ms);
        pos += chunk;
    }
}

__attribute__((export_name("ig_wasm_focus_is_text_input")))
uint32_t ig_wasm_focus_is_text_input(void) {
    return (g_ctx && ig_focus_is_text_input(g_ctx)) ? 1u : 0u;
}

__attribute__((export_name("ig_wasm_ime_preedit")))
void ig_wasm_ime_preedit(const char *ptr, uint32_t len, uint32_t cursor_byte, double now_ms) {
    if (!g_ctx) return;
    g_last_resize_ms = 0.0;
    const char *s = (ptr && len > 0u) ? ptr : "";
    ig_input_ime_preedit(g_ctx, wasm_active_input_win(), s, cursor_byte, (uint64_t)now_ms);
    g_force_redraw = true;
}

__attribute__((export_name("ig_wasm_update_caret_rect")))
uint32_t ig_wasm_update_caret_rect(void) {
    ig_rect_t rc;
    if (!g_ctx || !ig_focus_caret_rect(g_ctx, &rc)) return 0u;
    wasm_win_slot_t *ws = find_wasm_win(wasm_active_input_win());
    float ox = ws ? ws->offset_x : 0.0f;
    float oy = ws ? ws->offset_y : 0.0f;
    g_caret_rect[0] = rc.x + ox;
    g_caret_rect[1] = rc.y + oy;
    g_caret_rect[2] = rc.w > 1.0f ? rc.w : 2.0f;
    g_caret_rect[3] = rc.h > 1.0f ? rc.h : 18.0f;
    return 1u;
}

__attribute__((export_name("ig_wasm_caret_rect_ptr")))
const float *ig_wasm_caret_rect_ptr(void) {
    return g_caret_rect;
}

__attribute__((export_name("ig_wasm_set_print_mode")))
void ig_wasm_set_print_mode(int enabled) {
    bool want = (enabled != 0);
    g_a11y_print_mode = want;
    if (g_ctx) {
        wasm_sync_a11y_tree(want ? 0u : ig_focus_get(g_ctx).raw);
        g_a11y_urgent_dirty = false;
        g_a11y_scroll_dirty = false;
        g_a11y_force_sync   = false;
        g_last_scroll_ms    = 0.0;
    }
}

__attribute__((export_name("ig_wasm_set_high_contrast")))
void ig_wasm_set_high_contrast(int enabled) {
    g_pending_high_contrast = enabled ? 1 : 0;
    g_force_redraw = true;
    if (g_ctx) {
        ig_theme_set_high_contrast(g_ctx, enabled != 0);
    }
}

__attribute__((export_name("ig_wasm_get_high_contrast")))
uint32_t ig_wasm_get_high_contrast(void) {
    if (g_ctx) return ig_theme_high_contrast(g_ctx) ? 1u : 0u;
    return g_pending_high_contrast > 0 ? 1u : 0u;
}

__attribute__((export_name("ig_wasm_set_gpu_tier")))
void ig_wasm_set_gpu_tier(uint32_t tier) {
    if (tier > (uint32_t)IG_GPU_TIER_FULL) tier = (uint32_t)IG_GPU_TIER_FULL;
    g_pending_gpu_tier = (int)tier;
    g_force_redraw = true;
    if (g_ctx) ig_ctx_set_gpu_tier(g_ctx, (ig_gpu_tier_t)tier);
}

__attribute__((export_name("ig_wasm_set_reduced_motion")))
void ig_wasm_set_reduced_motion(int enabled) {
    g_pending_reduced_motion = enabled ? 1 : 0;
    g_force_redraw = true;
    if (g_ctx) {
        ig_theme_set_reduced_motion(g_ctx, enabled != 0);
    }
}

__attribute__((export_name("ig_wasm_force_redraw")))
void ig_wasm_force_redraw(void) {
    g_force_redraw = true;
    g_frame_dirty  = true;
}

__attribute__((export_name("ig_wasm_get_gpu_tier")))
uint32_t ig_wasm_get_gpu_tier(void) {
    if (g_ctx) return (uint32_t)ig_ctx_gpu_tier(g_ctx);
    return g_pending_gpu_tier >= 0 ? (uint32_t)g_pending_gpu_tier : (uint32_t)IG_GPU_TIER_FULL;
}

__attribute__((export_name("ig_wasm_toggle_theme")))
void ig_wasm_toggle_theme(void) {
    g_force_redraw = true;
    if (g_ctx) ig_theme_toggle(g_ctx);
}

__attribute__((export_name("ig_wasm_set_color_scheme")))
void ig_wasm_set_color_scheme(int is_dark) {
    g_pending_color_scheme = is_dark ? 1 : 0;
    g_force_redraw = true;
    if (g_ctx) {
        ig_theme_set_dark(g_ctx, is_dark != 0);
        g_last_synced_preset = (int)ig_theme_get_preset(g_ctx);
    }
}

__attribute__((export_name("ig_wasm_set_preset")))
void ig_wasm_set_preset(int preset) {
    if (preset < 0 || preset > 3) return;
    g_pending_preset = preset;
    g_force_redraw = true;
    if (g_ctx) {
        ig_theme_apply_preset(g_ctx, (ig_theme_preset_t)preset);
        g_last_synced_preset = preset;
    }
}

__attribute__((export_name("ig_wasm_set_zoom")))
void ig_wasm_set_zoom(float zoom) {
    float z = ig_clampf(zoom, 0.6f, 2.2f);
    wasm_wcache_invalidate();
    g_pending_zoom = z;
    g_force_redraw = true;
    g_a11y_force_sync = true;
    if (g_ctx) {
        ig_theme_set_zoom(g_ctx, z);
    }
}

__attribute__((export_name("ig_wasm_get_preset")))
uint32_t ig_wasm_get_preset(void) {
    return g_ctx ? (uint32_t)ig_theme_get_preset(g_ctx) : 0u;
}

__attribute__((export_name("ig_wasm_get_zoom")))
float ig_wasm_get_zoom(void) {
    const ig_theme_t *th = g_ctx ? ig_ctx_theme(g_ctx) : NULL;
    return th ? th->zoom : 1.0f;
}

__attribute__((export_name("ig_wasm_on_hash_change")))
void ig_wasm_on_hash_change(const char *ptr, uint32_t len) {
    g_last_resize_ms  = 0.0; /* route navigation syncs ARIA immediately */
    g_last_scroll_ms  = 0.0;
    g_a11y_force_sync = true;
    g_force_redraw    = true;
    uint32_t n = len < (uint32_t)(sizeof(g_current_hash) - 1u)
               ? len : (uint32_t)(sizeof(g_current_hash) - 1u);
    if (ptr && n > 0u) {
        memcpy(g_current_hash, ptr, n);
        g_current_hash[n] = '\0';
    } else {
        g_current_hash[0] = '#';
        g_current_hash[1] = '/';
        g_current_hash[2] = '\0';
    }
    if (g_ctx && g_app_desc.on_hash_change) {
        g_app_desc.on_hash_change(g_ctx, g_current_hash, g_app_desc.ud);
    } else if (g_ctx) {
        ig_ctx_router_dispatch_external(g_ctx, g_current_hash);
    }
}

__attribute__((export_name("ig_wasm_on_chunk_ready")))
void ig_wasm_on_chunk_ready(const char *chunk_ptr, uint32_t chunk_len, uint32_t entry_fn_idx) {
    if (!g_ctx || !chunk_ptr || chunk_len == 0u || entry_fn_idx == 0u) return;
    char name[96];
    uint32_t n = chunk_len < (uint32_t)(sizeof(name) - 1u)
               ? chunk_len : (uint32_t)(sizeof(name) - 1u);
    memcpy(name, chunk_ptr, n);
    name[n] = '\0';
    g_last_resize_ms  = 0.0;
    g_last_scroll_ms  = 0.0;
    g_a11y_force_sync = true;
    g_force_redraw    = true;
    ig_ctx_router_dispatch_chunk_ready(g_ctx, name, (ig_mount_fn)(uintptr_t)entry_fn_idx);
}

__attribute__((export_name("ig_wasm_router_chunk_at")))
uint32_t ig_wasm_router_chunk_at(uint32_t idx, uint32_t out_ptr, uint32_t out_cap) {
    if (!g_ctx) return 0u;
    const char *chunk = ig_ctx_router_chunk_at(g_ctx, idx);
    if (!chunk || !chunk[0]) return 0u;
    size_t len = strlen(chunk);
    if (out_ptr != 0u && out_cap > 0u) {
        char *dst = (char *)(uintptr_t)out_ptr;
        size_t copy_n = len < (size_t)out_cap ? len : (size_t)out_cap;
        memcpy(dst, chunk, copy_n);
        if (copy_n < (size_t)out_cap) dst[copy_n] = '\0';
        return (uint32_t)copy_n;
    }
    return (uint32_t)len;
}

__attribute__((export_name("ig_wasm_on_chunk_error")))
void ig_wasm_on_chunk_error(const char *chunk_ptr, uint32_t chunk_len,
                            const char *err_ptr, uint32_t err_len) {
    if (!g_ctx || !chunk_ptr || chunk_len == 0u) return;
    char name[96];
    uint32_t n = chunk_len < (uint32_t)(sizeof(name) - 1u)
               ? chunk_len : (uint32_t)(sizeof(name) - 1u);
    memcpy(name, chunk_ptr, n);
    name[n] = '\0';
    char msg[256];
    uint32_t en = (err_ptr && err_len > 0u)
                ? (err_len < (uint32_t)(sizeof(msg) - 1u) ? err_len : (uint32_t)(sizeof(msg) - 1u))
                : 0u;
    if (en > 0u) memcpy(msg, err_ptr, en);
    msg[en] = '\0';
    g_force_redraw = true;
    ig_ctx_router_dispatch_chunk_error(g_ctx, name, msg);
}

__attribute__((export_name("ig_wasm_step_frame")))
int ig_wasm_step_frame(double now_ms) {
    if (!g_ctx) {
        g_frame_dirty = false;
        return 0;
    }
    float dt = (float)((now_ms - g_last_ms) * 0.001);
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.05f) dt = 0.05f;
    g_last_ms = now_ms;

    (void)ig_async_drain(g_ctx);
    (void)ig_timers_tick(g_ctx, (uint64_t)now_ms);
    uint32_t nonscroll_before = ig_anim_active_count(g_ctx);
    bool anim = ig_anim_tick(g_ctx, dt);
    uint32_t nonscroll_after  = ig_anim_active_count(g_ctx);
    bool nonscroll_active     = (nonscroll_after > 0u);
    bool scroll_anim_active   = anim && !nonscroll_active;
    bool nonscroll_finished   = (g_prev_nonscroll_anim || nonscroll_before > 0u) && !nonscroll_active;
    bool scroll_anim_finished = g_prev_scroll_anim && !scroll_anim_active;
    g_prev_nonscroll_anim     = nonscroll_active;
    g_prev_scroll_anim        = scroll_anim_active;

    if (nonscroll_finished) {
        g_a11y_urgent_dirty = true;
        g_a11y_force_sync   = true;
    } else if (nonscroll_active &&
               (g_a11y_last_sync_ms <= 0.0 || (now_ms - g_a11y_last_sync_ms) >= 150.0)) {
        g_a11y_urgent_dirty = true;
    }
    if (scroll_anim_active) {
        g_a11y_scroll_dirty = true;
        g_last_scroll_ms    = now_ms;
    } else if (scroll_anim_finished) {
        g_a11y_scroll_dirty = true;
        if (g_last_scroll_ms <= 0.0) g_last_scroll_ms = now_ms;
    }
    if (ig_ctx_has_active_frame_cbs(g_ctx)) {
        ig_ctx_tick_frames(g_ctx, now_ms);
    }
    bool tick_more = g_app_desc.on_tick ? g_app_desc.on_tick(g_ctx, dt, g_app_desc.ud) : false;

    if (ig_ctx_has_images(g_ctx)) {
        if (ig_image_drain_pending(g_ctx, wasm_sync_image_cb, NULL) > 0u) {
            g_force_redraw = true;
        }
    }

    ig_frame_begin(g_ctx);
    bool any_layout = false;
    bool any_compiled = false;
    bool force = g_force_redraw;
    g_force_redraw = false;
    uint32_t win_mask = 0u;
    for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
        if (!g_wins[i].active) continue;
        win_mask |= (1u << i);
        if (ig_layout_solve(g_ctx, g_wins[i].handle)) any_layout = true;
        if (ig_render_plan_compile(g_ctx, g_wins[i].handle, &g_wins[i].plan, force)) {
            any_compiled = true;
        }
    }
    ig_frame_end(g_ctx);

    {
        int cur_preset = (int)ig_theme_get_preset(g_ctx);
        if (cur_preset != g_last_synced_preset) {
            g_last_synced_preset = cur_preset;
            const ig_tokens_t *ctok = ig_ctx_tokens(g_ctx);
            ig_wasm_js_on_theme_change((uint32_t)cur_preset, (ctok && ctok->is_dark) ? 1u : 0u);
        }
    }

    /* Drain ALL pending A11y changes (no 64-item stall!) and sync hierarchical browser ARIA tree */
    bool any_struct_or_val = false;
    for (;;) {
        ig_a11y_change_t chgs[64];
        uint32_t nchg = ig_a11y_drain_changes(g_ctx, chgs, 64u);
        if (nchg == 0u) break;
        for (uint32_t i = 0u; i < nchg; i++) {
            if (chgs[i].kind != IG_A11Y_CHG_FOCUS) any_struct_or_val = true;
        }
    }
    uint32_t cur_focus = ig_focus_get(g_ctx).raw;
    uint32_t cur_kb    = ig_focus_is_keyboard_mode(g_ctx) ? 1u : 0u;
    bool must_sync_now     = !g_a11y_synced_once || g_a11y_force_sync || (win_mask != g_a11y_last_wins);
    bool resize_burst      = (g_last_resize_ms > 0.0 && (now_ms - g_last_resize_ms) < 150.0);
    bool touch_scroll_hold = g_touch_win_active || scroll_anim_active;
    bool scroll_burst      = touch_scroll_hold ||
                             (g_last_scroll_ms > 0.0 && (now_ms - g_last_scroll_ms) < WASM_A11Y_SCROLL_SETTLE_MS);
    /* Rate-limit layout-only ARIA DOM rebuilds during rapid hover/inspector/animation sweeps (~6 Hz max),
     * hold full ARIA DOM reconciliation while a finger is actively touching or scroll momentum is running,
     * and defer scroll-only ARIA DOM reconciliations until ~180 ms after scrolling settles,
     * while keeping initial/force/popup syncs and focus updates immediate. */
    bool layout_throttled = (!any_struct_or_val && g_a11y_last_sync_ms > 0.0 &&
                             (now_ms - g_a11y_last_sync_ms) < 150.0);
    if (any_layout || any_struct_or_val) {
        g_a11y_urgent_dirty = true;
    }
    bool urgent_ready = g_a11y_urgent_dirty && !resize_burst && !layout_throttled && !touch_scroll_hold;
    bool scroll_ready = g_a11y_scroll_dirty && !resize_burst && !scroll_burst;
    if (must_sync_now || urgent_ready || scroll_ready) {
        wasm_sync_a11y_tree(cur_focus);
        g_a11y_synced_once  = true;
        g_a11y_urgent_dirty = false;
        g_a11y_scroll_dirty = false;
        g_a11y_force_sync   = false;
        g_a11y_last_sync_ms = now_ms;
        g_a11y_last_wins    = win_mask;
        g_a11y_last_focus   = cur_focus;
        g_a11y_last_kb      = cur_kb;
        if (!resize_burst) g_last_resize_ms = 0.0;
        if (!scroll_burst) g_last_scroll_ms = 0.0;
    } else if (cur_focus != g_a11y_last_focus || cur_kb != g_a11y_last_kb) {
        ig_wasm_js_a11y_focus(cur_focus, cur_kb);
        g_a11y_last_focus = cur_focus;
        g_a11y_last_kb    = cur_kb;
    }

    if (any_compiled || force || g_op_count == 0u) {
        g_quad_count       = 0u;
        g_vec_vtx_count    = 0u;
        g_vec_idx_count    = 0u;
        g_op_count         = 0u;
        g_shader_ubo_count = 0u;

        const ig_tokens_t *tok = ig_ctx_tokens(g_ctx);
        float phys_w = floorf(g_vp_w * g_dpi + 0.5f);
        float phys_h = floorf(g_vp_h * g_dpi + 0.5f);

        wasm_blur_dirty_t bd;
        memset(&bd, 0, sizeof(bd));

        /* Render primary window first, then secondary windows, then popups on top */
        wasm_win_slot_t *prim = find_wasm_win(g_primary_win);
        if (prim) wasm_flatten_win(prim, phys_w, phys_h, g_dpi, tok->is_dark, &bd);
        for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
            if (g_wins[i].active && !ig_win_eq(g_wins[i].handle, g_primary_win) && !g_wins[i].is_popup) {
                wasm_flatten_win(&g_wins[i], phys_w, phys_h, g_dpi, tok->is_dark, &bd);
            }
        }
        for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
            if (g_wins[i].active && g_wins[i].is_popup) {
                wasm_flatten_win(&g_wins[i], phys_w, phys_h, g_dpi, tok->is_dark, &bd);
            }
        }

        g_clear_rgba[0] = tok->surface_base.r;
        g_clear_rgba[1] = tok->surface_base.g;
        g_clear_rgba[2] = tok->surface_base.b;
        g_clear_rgba[3] = 1.0f;
        g_frame_dirty   = true;
    } else {
        g_frame_dirty   = false;
    }
    return (anim || tick_more || ig_ctx_has_active_frame_cbs(g_ctx)) ? 1 : 0;
}

__attribute__((export_name("ig_wasm_next_timer_ms")))
double ig_wasm_next_timer_ms(void) {
    if (!g_ctx) return -1.0;
    uint64_t next = ig_timers_next_wake_ms(g_ctx);
    double out = (next == UINT64_MAX) ? -1.0 : (double)next;
    if (!g_touch_win_active) {
        if (g_a11y_urgent_dirty) {
            double urgent_wake = 0.0;
            if (g_last_resize_ms > 0.0) {
                double rw = g_last_resize_ms + 160.0;
                if (rw > urgent_wake) urgent_wake = rw;
            }
            if (g_a11y_last_sync_ms > 0.0) {
                double lw = g_a11y_last_sync_ms + 160.0;
                if (lw > urgent_wake) urgent_wake = lw;
            }
            if (urgent_wake <= 0.0) {
                urgent_wake = g_last_ms > 0.0 ? g_last_ms + 16.0 : 16.0;
            }
            if (out < 0.0 || urgent_wake < out) out = urgent_wake;
        }
        if (g_a11y_scroll_dirty) {
            double wake_base = g_last_scroll_ms > 0.0 ? g_last_scroll_ms : g_last_ms;
            double scroll_wake = wake_base + WASM_A11Y_SCROLL_SETTLE_MS + 5.0;
            if (g_last_resize_ms > 0.0 && (g_last_resize_ms + 160.0) > scroll_wake) {
                scroll_wake = g_last_resize_ms + 160.0;
            }
            if (out < 0.0 || scroll_wake < out) out = scroll_wake;
        }
    }
    return out;
}

__attribute__((export_name("ig_wasm_wants_frame")))
int ig_wasm_wants_frame(void) {
    return (g_ctx && ig_ctx_has_active_frame_cbs(g_ctx)) ? 1 : 0;
}

__attribute__((export_name("ig_wasm_frame_dirty")))
int ig_wasm_frame_dirty(void) {
    return g_frame_dirty ? 1 : 0;
}

__attribute__((export_name("ig_wasm_tick")))
void ig_wasm_tick(double now_ms) {
    if (g_ctx && ig_ctx_has_active_frame_cbs(g_ctx)) {
        ig_ctx_tick_frames(g_ctx, now_ms);
    }
}

__attribute__((export_name("ig_wasm_report_frame_ms")))
void ig_wasm_report_frame_ms(float frame_ms) {
    if (g_ctx) ig_ctx_report_frame_ms(g_ctx, frame_ms);
}

__attribute__((export_name("ig_wasm_shader_render_scale")))
float ig_wasm_shader_render_scale(void) {
    return g_ctx ? ig_shader_render_scale(g_ctx) : 1.0f;
}

__attribute__((export_name("ig_wasm_drs_can_step_down")))
int ig_wasm_drs_can_step_down(void) {
    return (g_ctx && ig_shader_dynamic_scale_can_step_down(g_ctx)) ? 1 : 0;
}

__attribute__((export_name("ig_wasm_shader_ubo_ptr")))
const float *ig_wasm_shader_ubo_ptr(void) { return g_shader_ubos; }

__attribute__((export_name("ig_wasm_shader_ubo_count")))
uint32_t ig_wasm_shader_ubo_count(void) { return g_shader_ubo_count; }

__attribute__((export_name("ig_wasm_shader_ver")))
uint32_t ig_wasm_shader_ver(uint32_t shader_id) {
    if (!g_ctx || shader_id == 0u) return 0u;
    ig_shader_t sh = { shader_id };
    return ig_shader_get_version(g_ctx, sh);
}

__attribute__((export_name("ig_wasm_shader_wgsl_ptr")))
const char *ig_wasm_shader_wgsl_ptr(uint32_t shader_id) {
    if (!g_ctx || shader_id == 0u) return NULL;
    ig_shader_t sh = { shader_id };
    const ig_shader_desc_t *d = ig_shader_get_desc(g_ctx, sh);
    return (d && d->wgsl_src) ? d->wgsl_src : NULL;
}

__attribute__((export_name("ig_wasm_shader_wgsl_len")))
uint32_t ig_wasm_shader_wgsl_len(uint32_t shader_id) {
    const char *s = ig_wasm_shader_wgsl_ptr(shader_id);
    return s ? (uint32_t)strlen(s) : 0u;
}

__attribute__((export_name("ig_wasm_shader_glsl_ptr")))
const char *ig_wasm_shader_glsl_ptr(uint32_t shader_id) {
    if (!g_ctx || shader_id == 0u) return NULL;
    ig_shader_t sh = { shader_id };
    const ig_shader_desc_t *d = ig_shader_get_desc(g_ctx, sh);
    return (d && d->glsl_es300_src) ? d->glsl_es300_src : NULL;
}

__attribute__((export_name("ig_wasm_shader_glsl_len")))
uint32_t ig_wasm_shader_glsl_len(uint32_t shader_id) {
    const char *s = ig_wasm_shader_glsl_ptr(shader_id);
    return s ? (uint32_t)strlen(s) : 0u;
}

__attribute__((export_name("ig_wasm_quads_ptr")))       const void *ig_wasm_quads_ptr(void)       { return g_quads; }
__attribute__((export_name("ig_wasm_quads_count")))     uint32_t    ig_wasm_quads_count(void)     { return g_quad_count; }
__attribute__((export_name("ig_wasm_vec_verts_ptr")))   const void *ig_wasm_vec_verts_ptr(void)   { return g_vec_verts; }
__attribute__((export_name("ig_wasm_vec_verts_count"))) uint32_t    ig_wasm_vec_verts_count(void) { return g_vec_vtx_count; }
__attribute__((export_name("ig_wasm_vec_idx_ptr")))     const void *ig_wasm_vec_idx_ptr(void)     { return g_vec_indices; }
__attribute__((export_name("ig_wasm_vec_idx_count")))   uint32_t    ig_wasm_vec_idx_count(void)   { return g_vec_idx_count; }
__attribute__((export_name("ig_wasm_ops_ptr")))         const void *ig_wasm_ops_ptr(void)         { return g_ops; }
__attribute__((export_name("ig_wasm_ops_count")))       uint32_t    ig_wasm_ops_count(void)       { return g_op_count; }
__attribute__((export_name("ig_wasm_clear_rgba_ptr")))  const float *ig_wasm_clear_rgba_ptr(void) { return g_clear_rgba; }
__attribute__((export_name("ig_wasm_scratch_ptr")))     char       *ig_wasm_scratch_ptr(void)     { return g_scratch; }
__attribute__((export_name("ig_wasm_cursor")))          uint32_t    ig_wasm_cursor(void) {
    if (!g_ctx) return (uint32_t)IG_CURSOR_DEFAULT;
    return (uint32_t)ig_effective_cursor(g_ctx);
}
__attribute__((export_name("ig_wasm_heap_used")))       uint32_t    ig_wasm_heap_used(void)       { return (uint32_t)ig_wasm_heap_used_bytes(); }
__attribute__((export_name("ig_wasm_heap_high_water"))) uint32_t    ig_wasm_heap_high_water(void) { return (uint32_t)ig_wasm_heap_high_water_bytes(); }
__attribute__((export_name("ig_wasm_heap_cap")))        uint32_t    ig_wasm_heap_cap(void)        { return (uint32_t)ig_wasm_heap_cap_bytes(); }
__attribute__((export_name("ig_wasm_heap_oom_count")))  uint32_t    ig_wasm_heap_oom_count(void)  { return ig_wasm_heap_oom_count_raw(); }
__attribute__((export_name("ig_wasm_text_cache_hits"))) uint32_t    ig_wasm_text_cache_hits(void) { return g_wcache_hits; }
__attribute__((export_name("ig_wasm_text_cache_misses"))) uint32_t  ig_wasm_text_cache_misses(void) { return g_wcache_misses; }
__attribute__((export_name("ig_wasm_version")))         const char *ig_wasm_version(void)         { return IGNI_VERSION_STRING; }
