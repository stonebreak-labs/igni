#ifndef IG_WASM_IMPORTS_H
#define IG_WASM_IMPORTS_H

extern uint32_t g_ig_typo_ext_registered;
extern uint32_t g_ig_spans_registered;
extern uint32_t g_ig_wrapped_spans_registered;
extern uint32_t g_ig_span_pills_registered;
extern uint32_t g_ig_router_hooks_registered;
extern uint32_t g_ig_href_registered;
extern uint32_t g_ig_blur_registered;
extern uint32_t g_ig_shader_hooks_registered;
extern uint32_t g_ig_image_hooks_registered;
extern uint32_t g_ig_drs_registered;
extern uint32_t g_ig_frame_subs_registered;
extern uint32_t g_ig_find_hooks_registered;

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
extern uint32_t (*g_ig_image_drain_fn)(ig_ctx_t *ctx, ig_image_sync_cb_t cb, void *ud);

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

static uint32_t                g_aux_chunk_registered = 0u;
static char                    g_aux_chunk_name[48];
static ig_wasm_aux_chunk_fn    g_aux_chunk_cb = NULL;
static void                   *g_aux_chunk_ud = NULL;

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
static float g_cur_text_sharp    = 0.0f;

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

void ig_wasm_request_aux_chunk(const char *chunk, const char *entry,
                               ig_wasm_aux_chunk_fn on_ready, void *ud) {
    if (!chunk || !chunk[0] || !entry || !entry[0]) return;
    g_aux_chunk_registered = 1u;
    uint32_t idx = ig_wasm_js_chunk_request(chunk, (uint32_t)strlen(chunk),
                                            entry, (uint32_t)strlen(entry));
    if (idx != 0u) {
        if (on_ready) on_ready(g_ctx, (uintptr_t)idx, ud);
        return;
    }
    size_t clen = strlen(chunk);
    if (clen >= sizeof(g_aux_chunk_name)) clen = sizeof(g_aux_chunk_name) - 1u;
    memcpy(g_aux_chunk_name, chunk, clen);
    g_aux_chunk_name[clen] = '\0';
    g_aux_chunk_cb = on_ready;
    g_aux_chunk_ud = ud;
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
    bool is_axis_aligned = (fabsf(g_cur_mat[1]) < 1e-4f && fabsf(g_cur_mat[2]) < 1e-4f &&
                            fabsf(g_cur_mat[0] - 1.0f) < 1e-4f && fabsf(g_cur_mat[3] - 1.0f) < 1e-4f);
    if (is_axis_aligned) {
        x = roundf(x + g_cur_tx[0]) - g_cur_tx[0];
        y = roundf(y + g_cur_tx[1]) - g_cur_tx[1];
    }
    q.rect[0] = x; q.rect[1] = y; q.rect[2] = w; q.rect[3] = h;
    q.uv[0] = u0; q.uv[1] = v0; q.uv[2] = u1; q.uv[3] = v1;
    q.fill_rgba[0] = r; q.fill_rgba[1] = g; q.fill_rgba[2] = b; q.fill_rgba[3] = a;
    memcpy(q.clip_rect, g_cur_clip, sizeof(q.clip_rect));
    q.params[0] = (stem_dark > 1.5f) ? 5.0f : 1.0f; /* 5 = full-color RGBA8 emoji, 1 = monochrome glyph */
    q.params[1] = (stem_dark > 1.5f) ? 0.0f : g_cur_text_sharp;
    memcpy(q.xform_mat, g_cur_mat, sizeof(q.xform_mat));
    q.xform_t[0] = g_cur_tx[0]; q.xform_t[1] = g_cur_tx[1]; q.xform_t[2] = g_cur_tx[2];
    q.xform_t[3] = (stem_dark > 1.5f) ? 0.0f : stem_dark;
    wasm_push_quad(&q);
}

#endif /* IG_WASM_IMPORTS_H */
