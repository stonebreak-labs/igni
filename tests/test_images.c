#ifdef IG_TEST_IMAGES_VK
#define _POSIX_C_SOURCE 200809L
#endif

#include <igni/igni.h>
#include <igni/core/ig_shader_transpile.h>

#ifdef IG_TEST_IMAGES_VK
#include <igni/backends/wayland/ig_wayland.h>
#include <igni/backends/vulkan/ig_vk.h>
#include <igni/backends/ig_image_load.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_passed = 0;
static int g_failed = 0;

#define CHECK(cond, msg) \
    do { \
        if (cond) { g_passed++; } \
        else { g_failed++; fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); } \
    } while (0)

static bool feq(float a, float b, float eps) {
    return fabsf(a - b) <= eps;
}

/* ==================== Mock Backend Vtable (Pure ISO C11) ==================== */

typedef struct {
    uint32_t creates;
    uint32_t updates;
    uint32_t externals;
    uint32_t destroys;
    ig_image_t last_created;
    ig_image_t last_updated;
    ig_image_t last_destroyed;
    uint32_t last_w;
    uint32_t last_h;
    uint32_t last_flags;
    ig_external_image_kind_t last_ext_kind;
    bool fail_next_external;
} mock_img_be_t;

static bool mock_img_create(void *ud, ig_image_t id, const uint8_t *rgba,
                            uint32_t w, uint32_t h, uint32_t flags) {
    mock_img_be_t *m = (mock_img_be_t *)ud;
    if (!m || !rgba || w == 0u || h == 0u) return false;
    m->creates++;
    m->last_created = id;
    m->last_w       = w;
    m->last_h       = h;
    m->last_flags   = flags;
    return true;
}

static bool mock_img_update(void *ud, ig_image_t id, const uint8_t *rgba,
                            uint32_t w, uint32_t h) {
    mock_img_be_t *m = (mock_img_be_t *)ud;
    if (!m || !rgba || w == 0u || h == 0u) return false;
    m->updates++;
    m->last_updated = id;
    m->last_w       = w;
    m->last_h       = h;
    return true;
}

static bool mock_img_external(void *ud, ig_image_t id, const ig_external_image_desc_t *desc) {
    mock_img_be_t *m = (mock_img_be_t *)ud;
    if (!m || !desc || m->fail_next_external) return false;
    m->externals++;
    m->last_created  = id;
    m->last_w        = desc->width;
    m->last_h        = desc->height;
    m->last_flags    = desc->flags;
    m->last_ext_kind = desc->kind;
    return true;
}

static void mock_img_destroy(void *ud, ig_image_t id) {
    mock_img_be_t *m = (mock_img_be_t *)ud;
    if (!m) return;
    m->destroys++;
    m->last_destroyed = id;
}

/* ==================== 1. Core Lifecycle & Handle Safety ==================== */

static void test_image_lifecycle_and_handles(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    CHECK(ctx != NULL, "ctx create");

    mock_img_be_t m;
    memset(&m, 0, sizeof(m));
    ig_backend_vtable_t vt;
    memset(&vt, 0, sizeof(vt));
    vt.ud                    = &m;
    vt.image_create_rgba8    = mock_img_create;
    vt.image_update_rgba8    = mock_img_update;
    vt.image_create_external = mock_img_external;
    vt.image_destroy         = mock_img_destroy;
    ig_ctx_set_backend(ctx, &vt);

    uint8_t px4x4[4u * 4u * 4u];
    memset(px4x4, 0xCC, sizeof(px4x4));

    /* Invalid calls must fail cleanly */
    CHECK(ig_image_is_null(ig_image_create_rgba8(NULL, px4x4, 4u, 4u, 0u)), "null ctx rejected");
    CHECK(ig_image_is_null(ig_image_create_rgba8(ctx, NULL, 4u, 4u, 0u)), "null pixels rejected");
    CHECK(ig_image_is_null(ig_image_create_rgba8(ctx, px4x4, 0u, 4u, 0u)), "zero width rejected");
    CHECK(ig_image_is_null(ig_image_create_rgba8(ctx, px4x4, 4u, 0u, 0u)), "zero height rejected");
    CHECK(ig_image_is_null(ig_image_create_rgba8(ctx, px4x4, IG_IMAGE_MAX_DIM + 1u, 4u, 0u)), "oversized dim rejected");
    CHECK(!ig_image_is_alive(ctx, IG_IMAGE_NULL), "IG_IMAGE_NULL is not alive");
    CHECK(!ig_image_info(ctx, IG_IMAGE_NULL, NULL, NULL), "IG_IMAGE_NULL info fails");

    /* Create RGBA8 texture */
    uint32_t fl = IG_IMAGE_LINEAR | IG_IMAGE_MIPMAP | IG_IMAGE_CLAMP;
    ig_image_t im1 = ig_image_create_rgba8(ctx, px4x4, 4u, 4u, fl);
    CHECK(!ig_image_is_null(im1), "im1 created");
    CHECK(ig_image_is_alive(ctx, im1), "im1 alive");
    CHECK(m.creates == 1u && m.last_created == im1, "backend create invoked");

    uint32_t w = 0u, h = 0u;
    CHECK(ig_image_info(ctx, im1, &w, &h) && w == 4u && h == 4u, "im1 info 4x4");
    CHECK(ig_image_flags(ctx, im1) == (fl | IG_IMAGE_SRGB), "im1 flags normalized with default SRGB");
    CHECK(ig_image_version(ctx, im1) == 1u, "im1 version starts at 1");

    /* Fast in-place update with matching dimensions */
    memset(px4x4, 0x55, sizeof(px4x4));
    CHECK(ig_image_update_rgba8(ctx, im1, px4x4, 4u, 4u), "same-dim update succeeds");
    CHECK(m.updates == 1u && m.last_updated == im1 && m.last_w == 4u && m.last_h == 4u,
          "backend update invoked in-place");
    CHECK(ig_image_version(ctx, im1) == 2u, "version incremented to 2");

    /* Update with resized dimensions */
    uint8_t px8x2[8u * 2u * 4u];
    memset(px8x2, 0x99, sizeof(px8x2));
    CHECK(ig_image_update_rgba8(ctx, im1, px8x2, 8u, 2u), "resize update succeeds");
    CHECK(ig_image_info(ctx, im1, &w, &h) && w == 8u && h == 2u, "im1 dims updated to 8x2");
    CHECK(ig_image_version(ctx, im1) == 3u, "version incremented to 3");
    CHECK(!ig_image_update_rgba8(ctx, im1, NULL, 8u, 2u), "null pixels update fails");
    CHECK(!ig_image_update_rgba8(ctx, im1, px8x2, 0u, 2u), "zero dim update fails");

    /* Destroy & ABA generational protection */
    ig_image_destroy(ctx, im1);
    CHECK(m.destroys == 1u && m.last_destroyed == im1, "backend destroy invoked");
    CHECK(!ig_image_is_alive(ctx, im1), "destroyed handle not alive");
    CHECK(!ig_image_info(ctx, im1, &w, &h), "destroyed handle info fails");
    CHECK(!ig_image_update_rgba8(ctx, im1, px4x4, 4u, 4u), "update on destroyed handle fails");

    /* Double-destroy is a safe no-op */
    ig_image_destroy(ctx, im1);
    CHECK(m.destroys == 1u, "double destroy does not double-invoke backend");

    /* Re-create reuses slot with higher generation; old handle stays dead */
    ig_image_t im2 = ig_image_create_rgba8(ctx, px4x4, 4u, 4u, IG_IMAGE_LINEAR);
    CHECK(!ig_image_is_null(im2) && im2 != im1, "recycled slot has new generational handle");
    CHECK(ig_image_is_alive(ctx, im2), "im2 alive");
    CHECK(!ig_image_is_alive(ctx, im1), "stale im1 still dead after slot reuse");
    ig_image_destroy(ctx, im1); /* stale destroy must NOT kill im2! */
    CHECK(ig_image_is_alive(ctx, im2), "stale destroy did not kill im2");

    /* Scope ownership: auto-destroys on scope dispose */
    ig_scope_t sc = ig_scope_create(ctx, IG_SCOPE_NULL);
    ig_scope_push(ctx, sc);
    ig_image_t im_scoped = ig_image_create_rgba8(ctx, px4x4, 4u, 4u, 0u);
    ig_image_t im_early  = ig_image_create_rgba8(ctx, px4x4, 4u, 4u, 0u);
    ig_image_own_in_scope(ctx, im_scoped);
    ig_image_own_in_scope(ctx, im_early);
    ig_scope_pop(ctx);
    ig_image_destroy(ctx, im_early); /* manually destroyed before scope dispose */
    CHECK(ig_image_is_alive(ctx, im_scoped), "scoped image alive before dispose");
    ig_scope_dispose(ctx, sc);
    CHECK(!ig_image_is_alive(ctx, im_scoped), "scoped image destroyed on scope dispose");
    CHECK(ig_image_is_alive(ctx, im2), "unscoped im2 unaffected by scope dispose");

    /* Context teardown cleans up remaining live images (im2) */
    uint32_t destroys_before_ctx = m.destroys;
    ig_ctx_destroy(ctx);
    CHECK(m.destroys == destroys_before_ctx + 1u && m.last_destroyed == im2,
          "ig_ctx_destroy destroys unreleased live images");
}

/* ==================== 2. Aspect-Ratio Fit Math ==================== */

static void test_image_fit_math(void) {
    /* 2:1 landscape image (200x100) in 100x100 square box at (10, 20) */
    ig_rect_t sq = { 10.0f, 20.0f, 100.0f, 100.0f };

    ig_image_fit_rect_t fr = ig_image_compute_fit(sq, 200u, 100u, IG_IMAGE_FIT_CONTAIN);
    CHECK(feq(fr.dst_rect.x, 10.0f, 0.01f) && feq(fr.dst_rect.y, 45.0f, 0.01f) &&
          feq(fr.dst_rect.w, 100.0f, 0.01f) && feq(fr.dst_rect.h, 50.0f, 0.01f),
          "CONTAIN landscape-in-square letterbox rect");
    CHECK(feq(fr.u0, 0.0f, 1e-4f) && feq(fr.v0, 0.0f, 1e-4f) &&
          feq(fr.u1, 1.0f, 1e-4f) && feq(fr.v1, 1.0f, 1e-4f),
          "CONTAIN UV is full [0..1]");

    fr = ig_image_compute_fit(sq, 200u, 100u, IG_IMAGE_FIT_COVER);
    CHECK(feq(fr.dst_rect.x, 10.0f, 0.01f) && feq(fr.dst_rect.y, 20.0f, 0.01f) &&
          feq(fr.dst_rect.w, 100.0f, 0.01f) && feq(fr.dst_rect.h, 100.0f, 0.01f),
          "COVER landscape-in-square fills full box");
    CHECK(feq(fr.u0, 0.25f, 1e-4f) && feq(fr.v0, 0.0f, 1e-4f) &&
          feq(fr.u1, 0.75f, 1e-4f) && feq(fr.v1, 1.0f, 1e-4f),
          "COVER landscape-in-square crops 25% each side");

    fr = ig_image_compute_fit(sq, 200u, 100u, IG_IMAGE_FIT_FILL);
    CHECK(feq(fr.dst_rect.w, 100.0f, 0.01f) && feq(fr.dst_rect.h, 100.0f, 0.01f) &&
          feq(fr.u0, 0.0f, 1e-4f) && feq(fr.u1, 1.0f, 1e-4f),
          "FILL stretches full box with full UV");

    /* 1:2 portrait image (100x200) in 200x100 landscape box at (0, 0) */
    ig_rect_t wide = { 0.0f, 0.0f, 200.0f, 100.0f };
    fr = ig_image_compute_fit(wide, 100u, 200u, IG_IMAGE_FIT_CONTAIN);
    CHECK(feq(fr.dst_rect.x, 75.0f, 0.01f) && feq(fr.dst_rect.y, 0.0f, 0.01f) &&
          feq(fr.dst_rect.w, 50.0f, 0.01f) && feq(fr.dst_rect.h, 100.0f, 0.01f),
          "CONTAIN portrait-in-landscape pillarbox rect");

    fr = ig_image_compute_fit(wide, 100u, 200u, IG_IMAGE_FIT_COVER);
    CHECK(feq(fr.dst_rect.w, 200.0f, 0.01f) && feq(fr.dst_rect.h, 100.0f, 0.01f) &&
          feq(fr.u0, 0.0f, 1e-4f) && feq(fr.u1, 1.0f, 1e-4f) &&
          feq(fr.v0, 0.375f, 1e-4f) && feq(fr.v1, 0.625f, 1e-4f),
          "COVER portrait-in-landscape crops top/bottom symmetrically");

    /* Degenerate inputs never produce NaN */
    fr = ig_image_compute_fit((ig_rect_t){ 0, 0, 0, 0 }, 0u, 0u, IG_IMAGE_FIT_COVER);
    CHECK(!isnan(fr.dst_rect.x) && !isnan(fr.u0) && feq(fr.u1, 1.0f, 1e-4f), "degenerate fit safe");
}

/* ==================== 3. External Surface Descriptor Validation ==================== */

static void test_external_descriptors(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    mock_img_be_t m;
    memset(&m, 0, sizeof(m));
    ig_backend_vtable_t vt;
    memset(&vt, 0, sizeof(vt));
    vt.ud                    = &m;
    vt.image_create_external = mock_img_external;
    vt.image_destroy         = mock_img_destroy;
    ig_ctx_set_backend(ctx, &vt);

    CHECK(ig_image_is_null(ig_image_create_external(ctx, NULL)), "null external desc rejected");

    ig_external_image_desc_t bad;
    memset(&bad, 0, sizeof(bad));
    bad.kind = IG_EXT_IMAGE_NONE;
    bad.width = 64u; bad.height = 64u;
    CHECK(ig_image_is_null(ig_image_create_external(ctx, &bad)), "EXT_NONE rejected");

    /* Bad DMA-BUF: fd < 0 */
    memset(&bad, 0, sizeof(bad));
    bad.kind = IG_EXT_IMAGE_DMABUF;
    bad.width = 128u; bad.height = 128u;
    bad.dmabuf_fd = -1;
    CHECK(ig_image_is_null(ig_image_create_external(ctx, &bad)), "DMABUF fd=-1 rejected");

    /* Valid DMA-BUF descriptor */
    ig_external_image_desc_t good_dma;
    memset(&good_dma, 0, sizeof(good_dma));
    good_dma.kind = IG_EXT_IMAGE_DMABUF;
    good_dma.width = 1920u; good_dma.height = 1080u;
    good_dma.dmabuf_fd = 42;
    good_dma.drm_fourcc = 0x34325241u; /* AR24 */
    good_dma.dmabuf_stride = 1920u * 4u;
    ig_image_t h_dma = ig_image_create_external(ctx, &good_dma);
    CHECK(!ig_image_is_null(h_dma) && m.externals == 1u && m.last_ext_kind == IG_EXT_IMAGE_DMABUF,
          "valid DMABUF descriptor accepted");
    CHECK(ig_image_is_external(ctx, h_dma), "DMABUF handle flagged external");
    uint8_t dummy[16] = { 0 };
    CHECK(!ig_image_update_rgba8(ctx, h_dma, dummy, 2u, 2u), "update_rgba8 rejected on external image");

    /* Bad VK_IMAGE: both image & view zero */
    memset(&bad, 0, sizeof(bad));
    bad.kind = IG_EXT_IMAGE_VK_IMAGE;
    bad.width = 64u; bad.height = 64u;
    CHECK(ig_image_is_null(ig_image_create_external(ctx, &bad)), "VK_IMAGE with null handles rejected");

    /* Valid VK_IMAGE */
    bad.vk_image = 0x1234u;
    bad.vk_image_view = 0x5678u;
    ig_image_t h_vk = ig_image_create_external(ctx, &bad);
    CHECK(!ig_image_is_null(h_vk) && m.last_ext_kind == IG_EXT_IMAGE_VK_IMAGE,
          "valid VK_IMAGE descriptor accepted");

    /* Bad WEB_HANDLE: id == 0 */
    memset(&bad, 0, sizeof(bad));
    bad.kind = IG_EXT_IMAGE_WEB_HANDLE;
    bad.width = 256u; bad.height = 256u;
    bad.web_handle_id = 0u;
    CHECK(ig_image_is_null(ig_image_create_external(ctx, &bad)), "WEB_HANDLE id=0 rejected");

    /* Valid WEB_HANDLE */
    bad.web_handle_id = 7u;
    ig_image_t h_web = ig_image_create_external(ctx, &bad);
    CHECK(!ig_image_is_null(h_web) && m.last_ext_kind == IG_EXT_IMAGE_WEB_HANDLE,
          "valid WEB_HANDLE descriptor accepted");

    /* Backend failure cleans up slot without leaking */
    m.fail_next_external = true;
    CHECK(ig_image_is_null(ig_image_create_external(ctx, &bad)), "backend failure returns NULL handle");

    ig_ctx_destroy(ctx);
    CHECK(m.destroys == 3u, "all 3 external handles destroyed on ctx teardown");
}

/* ==================== 4. Deferred Sync Queue (WASM Path) ==================== */

typedef struct {
    uint32_t count;
    ig_image_sync_op_t ops[8];
    ig_image_t ids[8];
    uint32_t widths[8];
    uint8_t  first_bytes[8];
    uint32_t web_ids[8];
} drain_log_t;

static void drain_cb(const ig_image_sync_rec_t *rec, void *ud) {
    drain_log_t *log = (drain_log_t *)ud;
    if (log->count < 8u) {
        uint32_t k = log->count;
        log->ops[k]         = rec->op;
        log->ids[k]         = rec->img;
        log->widths[k]      = rec->w;
        log->first_bytes[k] = rec->pixels ? rec->pixels[0] : 0u;
        log->web_ids[k]     = rec->ext.web_handle_id;
    }
    log->count++;
}

static void test_deferred_sync_queue(void) {
    /* No backend vtable -> exercises deferred staging queue used by WASM */
    ig_ctx_t *ctx = ig_ctx_create();
    uint8_t px1[16]; memset(px1, 0x11, sizeof(px1));
    uint8_t px2[16]; memset(px2, 0x22, sizeof(px2));

    /* Drain #1: initial CREATE_RGBA8 */
    ig_image_t a = ig_image_create_rgba8(ctx, px1, 2u, 2u, IG_IMAGE_LINEAR);
    drain_log_t log;
    memset(&log, 0, sizeof(log));
    uint32_t n1 = ig_image_drain_pending(ctx, drain_cb, &log);
    CHECK(n1 == 1u && log.count == 1u, "drain #1 emits CREATE_RGBA8");
    CHECK(log.ops[0] == IG_IMAGE_SYNC_CREATE_RGBA8 && log.ids[0] == a && log.first_bytes[0] == 0x11u,
          "sync[0] = CREATE_RGBA8 with staged pixel copy");

    /* Drain #2: UPDATE_RGBA8 + CREATE_EXT */
    CHECK(ig_image_update_rgba8(ctx, a, px2, 2u, 2u), "deferred update succeeds");
    ig_external_image_desc_t ext;
    memset(&ext, 0, sizeof(ext));
    ext.kind = IG_EXT_IMAGE_WEB_HANDLE;
    ext.width = 32u; ext.height = 32u;
    ext.web_handle_id = 99u;
    ig_image_t b = ig_image_create_external(ctx, &ext);
    memset(&log, 0, sizeof(log));
    uint32_t n2 = ig_image_drain_pending(ctx, drain_cb, &log);
    CHECK(n2 == 2u && log.count == 2u, "drain #2 emits UPDATE_RGBA8 + CREATE_EXT");
    CHECK(log.ops[0] == IG_IMAGE_SYNC_UPDATE_RGBA8 && log.ids[0] == a && log.first_bytes[0] == 0x22u,
          "sync update delivers new staged pixel copy");
    CHECK(log.ops[1] == IG_IMAGE_SYNC_CREATE_EXT && log.ids[1] == b && log.web_ids[1] == 99u,
          "sync external delivers WEB_HANDLE");

    /* Drain #3: DESTROY of uploaded image + coalesced create+destroy of ephemeral image */
    ig_image_destroy(ctx, a);
    ig_image_t ephemeral = ig_image_create_rgba8(ctx, px1, 2u, 2u, 0u);
    ig_image_destroy(ctx, ephemeral); /* never uploaded -> 0 GPU ops needed */
    memset(&log, 0, sizeof(log));
    uint32_t n3 = ig_image_drain_pending(ctx, drain_cb, &log);
    CHECK(n3 == 1u && log.count == 1u && log.ops[0] == IG_IMAGE_SYNC_DESTROY && log.ids[0] == a,
          "drain #3 emits DESTROY for uploaded image and skips ephemeral create+destroy");

    /* Drain #4 must be empty */
    memset(&log, 0, sizeof(log));
    CHECK(ig_image_drain_pending(ctx, drain_cb, &log) == 0u, "subsequent drain returns 0");

    ig_ctx_destroy(ctx);
}

/* ==================== 5. Render Plan & Shader Transpiler ==================== */

static const char k_img_sample_glsl[] =
    "#version 450\n"
    "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
    "    vec4 u_rect_px;\n"
    "    vec4 u_clip_rect;\n"
    "    vec4 u_clip_radii;\n"
    "    vec4 u_radii;\n"
    "    vec4 u_time_dpi;\n"
    "    vec4 u_flags;\n"
    "    vec4 u_theme_bg;\n"
    "    vec4 u_theme_accent;\n"
    "    vec4 u_params[24];\n"
    "};\n"
    "layout(set = 0, binding = 1) uniform sampler2D u_image;\n"
    "layout(location = 0) in vec2 v_uv;\n"
    "layout(location = 1) in vec2 v_local_px;\n"
    "layout(location = 2) in vec2 v_screen_px;\n"
    "layout(location = 0) out vec4 out_color;\n"
    "void main() {\n"
    "    vec2 uv = vec2(1.0 - v_uv.x, v_uv.y);\n"
    "    vec4 c = texture(u_image, uv);\n"
    "    out_color = vec4(c.bgr * c.a, c.a);\n"
    "}\n";

static void test_render_plan_and_shader_transpile(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "Image Plan Test", 400.0f, 300.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    uint8_t px[200u * 100u * 4u];
    memset(px, 0xFF, sizeof(px));
    ig_image_t img = ig_image_create_rgba8(ctx, px, 200u, 100u, IG_IMAGE_LINEAR | IG_IMAGE_MIPMAP);

    ig_shader_desc_t sd;
    memset(&sd, 0, sizeof(sd));
    sd.name = "img_test_sh";
    ig_shader_t sh = ig_shader_register(ctx, &sd);

    ig_node_t img_node = IG_NODE_NULL;
    ig_node_t sh_node  = IG_NODE_NULL;
    IG_MOUNT(ctx, root) {
        IG_ROW(&(ig_row_t){ .fill = true, .gap = ig_px(0.0f) }) {
            img_node = IG_IMAGE(img, &(ig_image_spec_t){
                .w              = ig_px(100.0f),
                .h              = ig_px(100.0f),
                .fit            = IG_IMAGE_FIT_COVER,
                .radius_rem     = 1.0f, /* 14px at default 14px base font */
                .blur_px        = 18.0f,
                .saturation     = 0.25f,
                .has_saturation = true,
                .tint           = ig_rgba(0.2f, 0.4f, 0.9f, 0.5f),
            });
            ig_node_set_opacity(ctx, img_node, 0.85f);
            sh_node = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                .shader = sh,
                .image  = img,
                .w      = ig_px(120.0f),
                .h      = ig_px(120.0f),
            });
        }
    }
    CHECK(!ig_node_is_null(img_node) && !ig_node_is_null(sh_node), "IG_IMAGE and IG_SHADER_CANVAS mounted");

    ig_frame_begin(ctx);
    ig_layout_solve(ctx, win);
    ig_frame_end(ctx);

    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    CHECK(ig_render_plan_compile(ctx, win, &plan, true), "render plan compiled");

    bool found_img = false, found_sh = false;
    float expected_rad = ig_ctx_tokens(ctx)->rem_px;
    float op_stack[16];
    uint32_t op_sp = 0u;
    op_stack[0] = 1.0f;
    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        const ig_render_cmd_t *c = &plan.cmds[i];
        if (c->kind == IG_CMD_LAYER_PUSH && op_sp + 1u < 16u) {
            op_stack[op_sp + 1u] = op_stack[op_sp] * c->opacity;
            op_sp++;
        } else if (c->kind == IG_CMD_LAYER_POP && op_sp > 0u) {
            op_sp--;
        }
        float eff_op = op_stack[op_sp] * c->opacity;
        if (c->kind == IG_CMD_IMAGE && c->asset_id == img) {
            found_img = true;
            CHECK(feq(c->rect.w, 100.0f, 0.1f) && feq(c->rect.h, 100.0f, 0.1f), "IG_CMD_IMAGE rect 100x100");
            CHECK(feq(c->img_uv[0], 0.25f, 1e-3f) && feq(c->img_uv[2], 0.75f, 1e-3f), "IG_CMD_IMAGE COVER UV [0.25..0.75]");
            CHECK(feq(c->radius.tl, expected_rad, 0.01f), "IG_CMD_IMAGE radius preserved");
            CHECK(feq(c->blur_px, 18.0f, 0.01f), "IG_CMD_IMAGE blur_px preserved");
            CHECK(feq(c->img_saturation, 0.25f, 0.01f), "IG_CMD_IMAGE saturation preserved");
            CHECK(feq(c->color.b, 0.9f, 0.01f) && feq(c->color.a, 0.5f, 0.01f),
                  "IG_CMD_IMAGE tint preserved");
            CHECK(feq(eff_op, 0.85f, 0.01f), "IG_CMD_IMAGE effective opacity preserved");
        }
        if (c->kind == IG_CMD_SHADER && c->shader_id == sh.raw) {
            found_sh = true;
            CHECK(c->asset_id == img, "IG_CMD_SHADER carries bound image_id");
        }
    }
    CHECK(found_img, "plan emitted IG_CMD_IMAGE");
    CHECK(found_sh,  "plan emitted IG_CMD_SHADER with image_id");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);

    /* Shader transpiler check for u_image + texture() / textureLod() */
    ig_shader_transpile_result_t tr;
    bool ok = ig_shader_transpile_glsl(k_img_sample_glsl, strlen(k_img_sample_glsl),
                                       "test_img_shader.frag", true, &tr);
    CHECK(ok && tr.ok && tr.error_count == 0u, "transpiler accepts u_image + texture()");
    CHECK(tr.wgsl && strstr(tr.wgsl, "@group(0) @binding(2) var u_image:texture_2d<f32>;") != NULL,
          "WGSL emits u_image binding 2/3");
    CHECK(tr.wgsl && strstr(tr.wgsl, "textureSampleLevel(u_image,u_image_samp,") != NULL,
          "WGSL maps texture(u_image, uv) to textureSampleLevel");
    CHECK(tr.webgl2 && strstr(tr.webgl2, "uniform sampler2D u_image;") != NULL,
          "WebGL2 emits uniform sampler2D u_image");
    ig_shader_transpile_result_free(&tr);

    /* Negative: texture() without declaring u_image must fail with SH002 */
    static const char k_no_decl[] =
        "#version 450\n"
        "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
        "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
        "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent; vec4 u_params[24];\n"
        "};\n"
        "layout(location = 0) in vec2 v_uv;\n"
        "layout(location = 0) out vec4 out_color;\n"
        "void main() { out_color = texture(u_image, v_uv); }\n";
    bool bad_ok = ig_shader_transpile_glsl(k_no_decl, strlen(k_no_decl), "bad.frag", false, &tr);
    CHECK(!bad_ok && tr.error_count > 0u, "undeclared u_image rejected cleanly");
    ig_shader_transpile_result_free(&tr);
}

/* ==================== 6. Native Headless Vulkan + Loader Tests ==================== */

#ifdef IG_TEST_IMAGES_VK

static void fill_quadrants(uint8_t *rgba, uint32_t w, uint32_t h,
                           const uint8_t tl[4], const uint8_t tr[4],
                           const uint8_t bl[4], const uint8_t br[4]) {
    for (uint32_t y = 0u; y < h; y++) {
        for (uint32_t x = 0u; x < w; x++) {
            const uint8_t *c = (y < h / 2u) ? ((x < w / 2u) ? tl : tr)
                                            : ((x < w / 2u) ? bl : br);
            uint8_t *p = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4u;
            p[0] = c[0]; p[1] = c[1]; p[2] = c[2]; p[3] = c[3];
        }
    }
}

static void fill_wide_bands(uint8_t *rgba, uint32_t w, uint32_t h) {
    /* 2:1 image: left 25% pure green, center 50% pure red, right 25% pure blue */
    for (uint32_t y = 0u; y < h; y++) {
        for (uint32_t x = 0u; x < w; x++) {
            uint8_t *p = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4u;
            if (x < w / 4u) {
                p[0] = 24u; p[1] = 220u; p[2] = 64u; p[3] = 255u;
            } else if (x < (w * 3u) / 4u) {
                p[0] = 232u; p[1] = 48u; p[2] = 48u; p[3] = 255u;
            } else {
                p[0] = 40u; p[1] = 110u; p[2] = 245u; p[3] = 255u;
            }
        }
    }
}

static void fill_checker_1px(uint8_t *rgba, uint32_t w, uint32_t h) {
    for (uint32_t y = 0u; y < h; y++) {
        for (uint32_t x = 0u; x < w; x++) {
            uint8_t v = ((x ^ y) & 1u) ? 255u : 0u;
            uint8_t *p = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4u;
            p[0] = v; p[1] = v; p[2] = v; p[3] = 255u;
        }
    }
}

static void fill_solid(uint8_t *rgba, uint32_t w, uint32_t h,
                       uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    for (uint32_t i = 0u; i < w * h; i++) {
        rgba[i * 4u + 0u] = r;
        rgba[i * 4u + 1u] = g;
        rgba[i * 4u + 2u] = b;
        rgba[i * 4u + 3u] = a;
    }
}

static void sample_px(const uint8_t *fb, uint32_t w, uint32_t h,
                      float fx, float fy, uint8_t out[4]) {
    uint32_t x = (fx < 0.0f) ? 0u : ((uint32_t)fx >= w ? w - 1u : (uint32_t)fx);
    uint32_t y = (fy < 0.0f) ? 0u : ((uint32_t)fy >= h ? h - 1u : (uint32_t)fy);
    const uint8_t *p = fb + ((size_t)y * (size_t)w + (size_t)x) * 4u;
    out[0] = p[0]; out[1] = p[1]; out[2] = p[2]; out[3] = p[3];
}

static double region_luma_stddev(const uint8_t *fb, uint32_t w, uint32_t h, ig_rect_t r) {
    uint32_t x0 = (uint32_t)fmaxf(0.0f, floorf(r.x + 4.0f));
    uint32_t y0 = (uint32_t)fmaxf(0.0f, floorf(r.y + 4.0f));
    uint32_t x1 = (uint32_t)fminf((float)w, ceilf(r.x + r.w - 4.0f));
    uint32_t y1 = (uint32_t)fminf((float)h, ceilf(r.y + r.h - 4.0f));
    if (x1 <= x0 || y1 <= y0) return 0.0;
    double sum = 0.0, sum2 = 0.0;
    uint64_t n = 0u;
    for (uint32_t y = y0; y < y1; y++) {
        for (uint32_t x = x0; x < x1; x++) {
            const uint8_t *p = fb + ((size_t)y * (size_t)w + (size_t)x) * 4u;
            double l = 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2];
            sum += l;
            sum2 += l * l;
            n++;
        }
    }
    if (n == 0u) return 0.0;
    double mean = sum / (double)n;
    double var  = (sum2 / (double)n) - mean * mean;
    return var > 0.0 ? sqrt(var) : 0.0;
}

static bool compile_glsl_to_spv(const char *glsl_src, uint32_t **out_words, size_t *out_count) {
    const char *src_path = "/tmp/ig_img_shots/test_img_sh.frag";
    const char *spv_path = "/tmp/ig_img_shots/test_img_sh.spv";
    FILE *fp = fopen(src_path, "wb");
    if (!fp) return false;
    fwrite(glsl_src, 1u, strlen(glsl_src), fp);
    fclose(fp);

    pid_t pid = fork();
    if (pid == 0) {
        execlp("glslc", "glslc", "-Os", src_path, "-o", spv_path, (char *)NULL);
        _exit(127);
    }
    int status = 0;
    if (pid < 0 || waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        return false;
    }

    FILE *sf = fopen(spv_path, "rb");
    if (!sf) return false;
    fseek(sf, 0, SEEK_END);
    long sz = ftell(sf);
    fseek(sf, 0, SEEK_SET);
    if (sz <= 0 || (sz % 4) != 0) { fclose(sf); return false; }
    uint32_t *words = (uint32_t *)malloc((size_t)sz);
    if (!words) { fclose(sf); return false; }
    size_t got = fread(words, 1u, (size_t)sz, sf);
    fclose(sf);
    if (got != (size_t)sz) { free(words); return false; }
    *out_words = words;
    *out_count = (size_t)sz / 4u;
    return true;
}

static uint32_t vk_find_mem_type(VkPhysicalDevice phys, uint32_t type_bits, VkMemoryPropertyFlags props) {
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(phys, &mp);
    for (uint32_t i = 0u; i < mp.memoryTypeCount; i++) {
        if ((type_bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & props) == props) {
            return i;
        }
    }
    return UINT32_MAX;
}

static bool create_raw_vk_image_emerald(ig_vk_t *vk, uint32_t w, uint32_t h,
                                         VkImage *out_img, VkDeviceMemory *out_mem, VkImageView *out_view) {
    VkImageCreateInfo ici = {
        .sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType     = VK_IMAGE_TYPE_2D,
        .format        = VK_FORMAT_R8G8B8A8_SRGB,
        .extent        = { w, h, 1u },
        .mipLevels     = 1u,
        .arrayLayers   = 1u,
        .samples       = VK_SAMPLE_COUNT_1_BIT,
        .tiling        = VK_IMAGE_TILING_LINEAR,
        .usage         = VK_IMAGE_USAGE_SAMPLED_BIT,
        .sharingMode   = VK_SHARING_MODE_EXCLUSIVE,
        .initialLayout = VK_IMAGE_LAYOUT_PREINITIALIZED,
    };
    if (vkCreateImage(vk->device, &ici, NULL, out_img) != VK_SUCCESS) return false;

    VkMemoryRequirements mr;
    vkGetImageMemoryRequirements(vk->device, *out_img, &mr);
    uint32_t mt = vk_find_mem_type(vk->phys, mr.memoryTypeBits,
                                   VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (mt == UINT32_MAX) { vkDestroyImage(vk->device, *out_img, NULL); return false; }

    VkMemoryAllocateInfo mai = {
        .sType           = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize  = mr.size,
        .memoryTypeIndex = mt,
    };
    if (vkAllocateMemory(vk->device, &mai, NULL, out_mem) != VK_SUCCESS) {
        vkDestroyImage(vk->device, *out_img, NULL);
        return false;
    }
    if (vkBindImageMemory(vk->device, *out_img, *out_mem, 0u) != VK_SUCCESS) {
        vkFreeMemory(vk->device, *out_mem, NULL);
        vkDestroyImage(vk->device, *out_img, NULL);
        return false;
    }

    VkImageSubresource sub = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u };
    VkSubresourceLayout lay;
    vkGetImageSubresourceLayout(vk->device, *out_img, &sub, &lay);
    void *mapped = NULL;
    if (vkMapMemory(vk->device, *out_mem, 0u, mr.size, 0u, &mapped) != VK_SUCCESS) {
        vkFreeMemory(vk->device, *out_mem, NULL);
        vkDestroyImage(vk->device, *out_img, NULL);
        return false;
    }
    uint8_t *base = (uint8_t *)mapped + lay.offset;
    for (uint32_t y = 0u; y < h; y++) {
        uint8_t *row = base + y * lay.rowPitch;
        for (uint32_t x = 0u; x < w; x++) {
            row[x * 4u + 0u] = 28u;
            row[x * 4u + 1u] = 216u;
            row[x * 4u + 2u] = 140u;
            row[x * 4u + 3u] = 255u;
        }
    }
    vkUnmapMemory(vk->device, *out_mem);

    /* Transition PREINITIALIZED -> SHADER_READ_ONLY_OPTIMAL */
    VkCommandBuffer cb = vk->upload_cmd;
    vkResetCommandBuffer(cb, 0u);
    VkCommandBufferBeginInfo bi = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    vkBeginCommandBuffer(cb, &bi);
    VkImageMemoryBarrier bar = {
        .sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask       = VK_ACCESS_HOST_WRITE_BIT,
        .dstAccessMask       = VK_ACCESS_SHADER_READ_BIT,
        .oldLayout           = VK_IMAGE_LAYOUT_PREINITIALIZED,
        .newLayout           = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image               = *out_img,
        .subresourceRange    = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u },
    };
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_HOST_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0u, 0u, NULL, 0u, NULL, 1u, &bar);
    vkEndCommandBuffer(cb);
    vkResetFences(vk->device, 1u, &vk->upload_fence);
    VkSubmitInfo si = {
        .sType              = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .commandBufferCount = 1u,
        .pCommandBuffers    = &cb,
    };
    vkQueueSubmit(vk->queue, 1u, &si, vk->upload_fence);
    vkWaitForFences(vk->device, 1u, &vk->upload_fence, VK_TRUE, UINT64_MAX);

    VkImageViewCreateInfo ivci = {
        .sType            = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image            = *out_img,
        .viewType         = VK_IMAGE_VIEW_TYPE_2D,
        .format           = VK_FORMAT_R8G8B8A8_SRGB,
        .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u },
    };
    if (vkCreateImageView(vk->device, &ivci, NULL, out_view) != VK_SUCCESS) {
        vkFreeMemory(vk->device, *out_mem, NULL);
        vkDestroyImage(vk->device, *out_img, NULL);
        return false;
    }
    return true;
}

static void test_vk_image_pipeline_and_loader(void) {
    mkdir("/tmp/ig_img_shots", 0755);

    ig_ctx_t *ctx = ig_ctx_create();
    ig_wl_backend_t be;
    bool ok_init = ig_wl_backend_init(&be, ctx, true, "test-images-vk");
    CHECK(ok_init, "headless Vulkan backend init");
    if (!ok_init) {
        ig_ctx_destroy(ctx);
        return;
    }
    printf("[VK Images] GPU='%s' | dmabuf_ext=%s\n",
           be.vk.gpu_name, be.vk.has_ext_mem_dmabuf ? "yes" : "no");

    /* 1. Prepare synthetic test textures */
    uint8_t quad1[128u * 128u * 4u];
    const uint8_t c_red[4]    = { 235u,  42u,  42u, 255u };
    const uint8_t c_green[4]  = {  36u, 210u,  74u, 255u };
    const uint8_t c_blue[4]   = {  42u, 112u, 240u, 255u };
    const uint8_t c_yellow[4] = { 244u, 206u,  38u, 255u };
    fill_quadrants(quad1, 128u, 128u, c_red, c_green, c_blue, c_yellow);

    uint8_t wide_bands[256u * 128u * 4u];
    fill_wide_bands(wide_bands, 256u, 128u);

    uint8_t orange[128u * 128u * 4u];
    fill_solid(orange, 128u, 128u, 242u, 118u, 36u, 255u);

    uint8_t *checker = (uint8_t *)malloc(256u * 256u * 4u);
    CHECK(checker != NULL, "alloc 256x256 checker");
    fill_checker_1px(checker, 256u, 256u);

    ig_image_t img_quad    = ig_image_create_rgba8(ctx, quad1, 128u, 128u, IG_IMAGE_LINEAR);
    ig_image_t img_wide    = ig_image_create_rgba8(ctx, wide_bands, 256u, 128u, IG_IMAGE_LINEAR | IG_IMAGE_MIPMAP);
    ig_image_t img_orange  = ig_image_create_rgba8(ctx, orange, 128u, 128u, IG_IMAGE_LINEAR);
    ig_image_t img_mip     = ig_image_create_rgba8(ctx, checker, 256u, 256u, IG_IMAGE_LINEAR | IG_IMAGE_MIPMAP);
    ig_image_t img_blur_src = ig_image_create_rgba8(ctx, quad1, 128u, 128u, IG_IMAGE_LINEAR | IG_IMAGE_MIPMAP);
    free(checker);

    CHECK(!ig_image_is_null(img_quad), "img_quad uploaded to Vulkan");
    CHECK(!ig_image_is_null(img_wide), "img_wide mipmapped uploaded to Vulkan");
    CHECK(!ig_image_is_null(img_orange), "img_orange uploaded to Vulkan");
    CHECK(!ig_image_is_null(img_mip), "img_mip 256x256 checkerboard uploaded with GPU mipmaps");
    CHECK(!ig_image_is_null(img_blur_src), "img_blur_src uploaded to Vulkan");

    /* 2. Test ig_image_load_file & ig_image_load_mem round-trip via PNG */
    const char *png_path = "/tmp/ig_img_shots/loader_fixture.png";
    CHECK(ig_vk_write_png(png_path, quad1, 128u, 128u), "wrote PNG fixture");
    ig_image_t img_loaded_file = ig_image_load_file(ctx, png_path, IG_IMAGE_LINEAR);
    uint32_t lw = 0u, lh = 0u;
    CHECK(!ig_image_is_null(img_loaded_file) && ig_image_info(ctx, img_loaded_file, &lw, &lh) &&
          lw == 128u && lh == 128u, "ig_image_load_file decoded 128x128 PNG");

    /* Read fixture bytes into memory and test ig_image_load_mem */
    FILE *pf = fopen(png_path, "rb");
    CHECK(pf != NULL, "reopen PNG fixture");
    fseek(pf, 0, SEEK_END);
    long psz = ftell(pf);
    fseek(pf, 0, SEEK_SET);
    uint8_t *pbuf = (uint8_t *)malloc((size_t)psz);
    size_t pgot = fread(pbuf, 1u, (size_t)psz, pf);
    fclose(pf);
    ig_image_t img_loaded_mem = ig_image_load_mem(ctx, pbuf, pgot, IG_IMAGE_LINEAR | IG_IMAGE_MIPMAP);
    CHECK(!ig_image_is_null(img_loaded_mem) && ig_image_info(ctx, img_loaded_mem, &lw, &lh) &&
          lw == 128u && lh == 128u, "ig_image_load_mem decoded 128x128 PNG");
    free(pbuf);

    /* Negative loader tests */
    const uint8_t junk[16] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
    CHECK(ig_image_is_null(ig_image_load_mem(ctx, junk, sizeof(junk), 0u)), "loader rejects junk bytes");
    CHECK(ig_image_is_null(ig_image_load_file(ctx, "/tmp/ig_img_shots/does_not_exist_999.png", 0u)),
          "loader rejects missing file");

    /* 3. Compile custom shader sampling u_image via glslc */
    uint32_t *spv_words = NULL;
    size_t spv_count = 0u;
    bool spv_ok = compile_glsl_to_spv(k_img_sample_glsl, &spv_words, &spv_count);
    CHECK(spv_ok && spv_words != NULL && spv_count > 16u, "glslc compiled u_image fragment shader");
    ig_shader_desc_t sdesc;
    memset(&sdesc, 0, sizeof(sdesc));
    sdesc.name             = "vk_img_sampler";
    sdesc.spirv_words      = spv_words;
    sdesc.spirv_word_count = (uint32_t)spv_count;
    ig_shader_t sh_img = ig_shader_register(ctx, &sdesc);
    CHECK(!ig_shader_is_null(sh_img), "registered u_image SPIR-V shader");

    /* 4. Zero-copy external VkImage wrap + negative DMA-BUF fd guard */
    VkImage raw_img = VK_NULL_HANDLE;
    VkDeviceMemory raw_mem = VK_NULL_HANDLE;
    VkImageView raw_view = VK_NULL_HANDLE;
    bool raw_ok = create_raw_vk_image_emerald(&be.vk, 64u, 64u, &raw_img, &raw_mem, &raw_view);
    CHECK(raw_ok, "created standalone raw emerald VkImage");

    ig_external_image_desc_t vk_ext;
    memset(&vk_ext, 0, sizeof(vk_ext));
    vk_ext.kind          = IG_EXT_IMAGE_VK_IMAGE;
    vk_ext.width         = 64u;
    vk_ext.height        = 64u;
    vk_ext.flags         = IG_IMAGE_LINEAR;
    vk_ext.vk_image      = (uint64_t)(uintptr_t)raw_img;
    vk_ext.vk_image_view = (uint64_t)(uintptr_t)raw_view;
    vk_ext.vk_format     = (uint32_t)VK_FORMAT_R8G8B8A8_SRGB;
    ig_image_t img_ext_vk = ig_image_create_external(ctx, &vk_ext);
    CHECK(!ig_image_is_null(img_ext_vk), "ig_image_create_external wrapped raw VkImage");

    /* Invalid DMA-BUF fd must fail safely without crashing */
    ig_external_image_desc_t bad_dma;
    memset(&bad_dma, 0, sizeof(bad_dma));
    bad_dma.kind          = IG_EXT_IMAGE_DMABUF;
    bad_dma.width         = 64u;
    bad_dma.height        = 64u;
    bad_dma.dmabuf_fd     = 999999; /* bogus fd */
    bad_dma.drm_fourcc    = 0x34325241u;
    bad_dma.dmabuf_stride = 256u;
    CHECK(ig_image_is_null(ig_image_create_external(ctx, &bad_dma)),
          "bogus DMA-BUF fd rejected safely on Vulkan without crash");

    /* 5. Mount a clean 1080x660 2x5 gallery window for visual + quantitative checks */
    const uint32_t W = 1080u, H = 660u;
    ig_win_t win = ig_win_create(ctx, "Igni Phase 1A GPU Image Pipeline", (float)W, (float)H, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_rgba_t bg_canvas = ig_rgba(0.06f, 0.065f, 0.08f, 1.0f);
    ig_rgba_t bg_card   = ig_rgba(0.11f, 0.12f, 0.15f, 1.0f);
    ig_rgba_t fg_lbl    = ig_rgba(0.92f, 0.94f, 0.97f, 1.0f);

    ig_node_t n_sharp = IG_NODE_NULL, n_contain = IG_NODE_NULL, n_cover = IG_NODE_NULL,
              n_fill = IG_NODE_NULL, n_round = IG_NODE_NULL, n_mip = IG_NODE_NULL,
              n_blur = IG_NODE_NULL, n_shader = IG_NODE_NULL, n_ext = IG_NODE_NULL,
              n_png = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .dir = IG_DIR_COL, .w = ig_px((float)W), .h = ig_px((float)H),
                        .pad = { ig_px(24), ig_px(24), ig_px(24), ig_px(24) },
                        .gap = ig_px(18),
            .bg_color = bg_canvas,
        }) {
            ig_node_set_fg_color(ctx, IG_TEXT("Igni Phase 1A — Direct-to-Metal Vulkan GPU Image Pipeline", &(ig_text_t){
                .role = IG_TYPE_H2,
            }), fg_lbl);
            /* Row 1: Sharp RGBA8, CONTAIN, COVER, FILL, SDF Rounded Corners */
            IG_ROW(&(ig_row_t){ .gap = ig_px(16) }) {
                IG_BOX(&(ig_box_t){
                    .dir = IG_DIR_COL, .w = ig_px(192), .h = ig_px(250),
                                .pad = { ig_px(12), ig_px(12), ig_px(12), ig_px(12) }, .gap = ig_px(8),
                    .bg_color = bg_card, .radius_rem = 0.75f,
                }) {
                    ig_node_set_fg_color(ctx, IG_TEXT("1. Sharp RGBA8", &(ig_text_t){ .role = IG_TYPE_SMALL }), fg_lbl);
                    n_sharp = IG_IMAGE(img_quad, &(ig_image_spec_t){
                        .w = ig_px(168), .h = ig_px(168), .fit = IG_IMAGE_FIT_FILL,
                    });
                }
                IG_BOX(&(ig_box_t){
                    .dir = IG_DIR_COL, .w = ig_px(192), .h = ig_px(250),
                                .pad = { ig_px(12), ig_px(12), ig_px(12), ig_px(12) }, .gap = ig_px(8),
                    .bg_color = bg_card, .radius_rem = 0.75f,
                }) {
                    ig_node_set_fg_color(ctx, IG_TEXT("2. FIT_CONTAIN (2:1)", &(ig_text_t){ .role = IG_TYPE_SMALL }), fg_lbl);
                    n_contain = IG_IMAGE(img_wide, &(ig_image_spec_t){
                        .w = ig_px(168), .h = ig_px(168), .fit = IG_IMAGE_FIT_CONTAIN,
                    });
                }
                IG_BOX(&(ig_box_t){
                    .dir = IG_DIR_COL, .w = ig_px(192), .h = ig_px(250),
                                .pad = { ig_px(12), ig_px(12), ig_px(12), ig_px(12) }, .gap = ig_px(8),
                    .bg_color = bg_card, .radius_rem = 0.75f,
                }) {
                    ig_node_set_fg_color(ctx, IG_TEXT("3. FIT_COVER (2:1)", &(ig_text_t){ .role = IG_TYPE_SMALL }), fg_lbl);
                    n_cover = IG_IMAGE(img_wide, &(ig_image_spec_t){
                        .w = ig_px(168), .h = ig_px(168), .fit = IG_IMAGE_FIT_COVER,
                    });
                }
                IG_BOX(&(ig_box_t){
                    .dir = IG_DIR_COL, .w = ig_px(192), .h = ig_px(250),
                                .pad = { ig_px(12), ig_px(12), ig_px(12), ig_px(12) }, .gap = ig_px(8),
                    .bg_color = bg_card, .radius_rem = 0.75f,
                }) {
                    ig_node_set_fg_color(ctx, IG_TEXT("4. FIT_FILL (2:1)", &(ig_text_t){ .role = IG_TYPE_SMALL }), fg_lbl);
                    n_fill = IG_IMAGE(img_wide, &(ig_image_spec_t){
                        .w = ig_px(168), .h = ig_px(168), .fit = IG_IMAGE_FIT_FILL,
                    });
                }
                IG_BOX(&(ig_box_t){
                    .dir = IG_DIR_COL, .w = ig_px(192), .h = ig_px(250),
                                .pad = { ig_px(12), ig_px(12), ig_px(12), ig_px(12) }, .gap = ig_px(8),
                    .bg_color = bg_card, .radius_rem = 0.75f,
                }) {
                    ig_node_set_fg_color(ctx, IG_TEXT("5. SDF Radius 42px", &(ig_text_t){ .role = IG_TYPE_SMALL }), fg_lbl);
                    n_round = IG_IMAGE(img_orange, &(ig_image_spec_t){
                        .w = ig_px(168), .h = ig_px(168),
                        .fit = IG_IMAGE_FIT_FILL, .radius_rem = 3.0f,
                    });
                }
            }

            /* Row 2: Mipmapped Downscale, Blurred+Tinted Backdrop, Shader u_image, External VkImage, PNG Loader */
            IG_ROW(&(ig_row_t){ .gap = ig_px(16) }) {
                IG_BOX(&(ig_box_t){
                    .dir = IG_DIR_COL, .w = ig_px(192), .h = ig_px(250),
                                .pad = { ig_px(12), ig_px(12), ig_px(12), ig_px(12) }, .gap = ig_px(8),
                    .bg_color = bg_card, .radius_rem = 0.75f,
                }) {
                    ig_node_set_fg_color(ctx, IG_TEXT("6. Mipmap 256->64", &(ig_text_t){ .role = IG_TYPE_SMALL }), fg_lbl);
                    n_mip = IG_IMAGE(img_mip, &(ig_image_spec_t){
                        .w = ig_px(64), .h = ig_px(64),
                        .fit = IG_IMAGE_FIT_FILL, .radius_rem = 0.5f,
                    });
                }
                IG_BOX(&(ig_box_t){
                    .dir = IG_DIR_COL, .w = ig_px(192), .h = ig_px(250),
                                .pad = { ig_px(12), ig_px(12), ig_px(12), ig_px(12) }, .gap = ig_px(8),
                    .bg_color = bg_card, .radius_rem = 0.75f,
                }) {
                    ig_node_set_fg_color(ctx, IG_TEXT("7. Blur+Desat+Tint", &(ig_text_t){ .role = IG_TYPE_SMALL }), fg_lbl);
                    n_blur = IG_IMAGE(img_blur_src, &(ig_image_spec_t){
                        .w              = ig_px(168), .h = ig_px(168),
                        .fit            = IG_IMAGE_FIT_COVER,
                        .radius_rem     = 1.0f,
                        .blur_px        = 28.0f,
                        .saturation     = 0.0f,
                        .has_saturation = true,
                        .tint           = ig_rgba(0.25f, 0.45f, 1.0f, 0.55f),
                    });
                }
                IG_BOX(&(ig_box_t){
                    .dir = IG_DIR_COL, .w = ig_px(192), .h = ig_px(250),
                                .pad = { ig_px(12), ig_px(12), ig_px(12), ig_px(12) }, .gap = ig_px(8),
                    .bg_color = bg_card, .radius_rem = 0.75f,
                }) {
                    ig_node_set_fg_color(ctx, IG_TEXT("8. Shader u_image", &(ig_text_t){ .role = IG_TYPE_SMALL }), fg_lbl);
                    n_shader = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                        .shader = sh_img,
                        .image  = img_quad,
                        .w      = ig_px(168), .h = ig_px(168),
                        .radius = 12.0f,
                    });
                }
                IG_BOX(&(ig_box_t){
                    .dir = IG_DIR_COL, .w = ig_px(192), .h = ig_px(250),
                                .pad = { ig_px(12), ig_px(12), ig_px(12), ig_px(12) }, .gap = ig_px(8),
                    .bg_color = bg_card, .radius_rem = 0.75f,
                }) {
                    ig_node_set_fg_color(ctx, IG_TEXT("9. External VkImage", &(ig_text_t){ .role = IG_TYPE_SMALL }), fg_lbl);
                    n_ext = IG_IMAGE(img_ext_vk, &(ig_image_spec_t){
                        .w = ig_px(168), .h = ig_px(168),
                        .fit = IG_IMAGE_FIT_FILL, .radius_rem = 0.75f,
                    });
                }
                IG_BOX(&(ig_box_t){
                    .dir = IG_DIR_COL, .w = ig_px(192), .h = ig_px(250),
                                .pad = { ig_px(12), ig_px(12), ig_px(12), ig_px(12) }, .gap = ig_px(8),
                    .bg_color = bg_card, .radius_rem = 0.75f,
                }) {
                    ig_node_set_fg_color(ctx, IG_TEXT("10. PNG Loader", &(ig_text_t){ .role = IG_TYPE_SMALL }), fg_lbl);
                    n_png = IG_IMAGE(img_loaded_file, &(ig_image_spec_t){
                        .w = ig_px(168), .h = ig_px(168),
                        .fit = IG_IMAGE_FIT_FILL, .radius_rem = 0.75f,
                    });
                }
            }
        }
    }

    uint8_t *fb1 = (uint8_t *)malloc((size_t)W * (size_t)H * 4u);
    uint8_t *fb2 = (uint8_t *)malloc((size_t)W * (size_t)H * 4u);
    CHECK(fb1 && fb2, "alloc framebuffer readbacks");

    CHECK(ig_wl_backend_render_win(&be, win, true, "/tmp/ig_img_shots/test_images_gallery.png", fb1),
          "rendered gallery frame 1");

    uint8_t p[4];

    /* Panel 1: Sharp 4 quadrants */
    ig_rect_t r = ig_node_rect(ctx, n_sharp);
    sample_px(fb1, W, H, r.x + r.w * 0.25f, r.y + r.h * 0.25f, p);
    CHECK(p[0] > 200u && p[1] < 80u && p[2] < 80u, "Panel 1 TL is sharp red");
    sample_px(fb1, W, H, r.x + r.w * 0.75f, r.y + r.h * 0.25f, p);
    CHECK(p[1] > 180u && p[0] < 80u && p[2] < 110u, "Panel 1 TR is sharp green");
    sample_px(fb1, W, H, r.x + r.w * 0.25f, r.y + r.h * 0.75f, p);
    CHECK(p[2] > 200u && p[0] < 80u, "Panel 1 BL is sharp blue");
    sample_px(fb1, W, H, r.x + r.w * 0.75f, r.y + r.h * 0.75f, p);
    CHECK(p[0] > 210u && p[1] > 175u && p[2] < 80u, "Panel 1 BR is sharp yellow");

    /* Panel 2: CONTAIN (2:1 inside square -> top letterbox is dark card bg, middle is red) */
    r = ig_node_rect(ctx, n_contain);
    sample_px(fb1, W, H, r.x + r.w * 0.50f, r.y + r.h * 0.10f, p);
    CHECK(p[0] < 60u && p[1] < 60u && p[2] < 70u, "Panel 2 CONTAIN top letterbox is card bg");
    sample_px(fb1, W, H, r.x + r.w * 0.12f, r.y + r.h * 0.50f, p);
    CHECK(p[1] > 180u && p[0] < 80u, "Panel 2 CONTAIN left stripe is green");
    sample_px(fb1, W, H, r.x + r.w * 0.50f, r.y + r.h * 0.50f, p);
    CHECK(p[0] > 200u && p[1] < 80u, "Panel 2 CONTAIN center stripe is red");

    /* Panel 3: COVER (2:1 inside square -> left/right green/blue bands cropped, full square is red!) */
    r = ig_node_rect(ctx, n_cover);
    sample_px(fb1, W, H, r.x + r.w * 0.10f, r.y + r.h * 0.10f, p);
    CHECK(p[0] > 200u && p[1] < 80u && p[2] < 80u, "Panel 3 COVER top-left is cropped red center (not green)");
    sample_px(fb1, W, H, r.x + r.w * 0.90f, r.y + r.h * 0.90f, p);
    CHECK(p[0] > 200u && p[1] < 80u && p[2] < 80u, "Panel 3 COVER bottom-right is cropped red center (not blue)");

    /* Panel 4: FILL (2:1 stretched -> left is green, center is red, right is blue at top too!) */
    r = ig_node_rect(ctx, n_fill);
    sample_px(fb1, W, H, r.x + r.w * 0.10f, r.y + r.h * 0.10f, p);
    CHECK(p[1] > 180u && p[0] < 80u, "Panel 4 FILL top-left is stretched green band");
    sample_px(fb1, W, H, r.x + r.w * 0.90f, r.y + r.h * 0.10f, p);
    CHECK(p[2] > 200u && p[0] < 80u, "Panel 4 FILL top-right is stretched blue band");

    /* Panel 5: SDF rounded corners (radius = 42px) */
    r = ig_node_rect(ctx, n_round);
    sample_px(fb1, W, H, r.x + 2.0f, r.y + 2.0f, p);
    CHECK(p[0] < 65u && p[1] < 65u && p[2] < 75u, "Panel 5 SDF outer corner clipped to card bg");
    sample_px(fb1, W, H, r.x + r.w * 0.5f, r.y + r.h * 0.5f, p);
    CHECK(p[0] > 210u && p[1] > 90u && p[1] < 160u && p[2] < 70u, "Panel 5 SDF center is bright orange");

    /* Panel 6: Mipmapped 256x256 1px checker downscaled to 64x64 -> smooth mid-gray (linear 0.5 -> sRGB ~187) */
    r = ig_node_rect(ctx, n_mip);
    double mip_sd = region_luma_stddev(fb1, W, H, r);
    sample_px(fb1, W, H, r.x + r.w * 0.5f, r.y + r.h * 0.5f, p);
    printf("[VK Mipmap] center=(%u,%u,%u) stddev=%.2f\n", p[0], p[1], p[2], mip_sd);
    CHECK(mip_sd < 12.0, "Panel 6 mipmapped downscale has smooth low variance (no 1px aliasing)");
    CHECK(p[0] >= 120u && p[0] <= 220u && abs((int)p[0] - (int)p[2]) <= 4,
          "Panel 6 mipmapped checker averages cleanly to neutral mid-gray");

    /* Panel 7: Hardware blurred + desaturated + blue-tinted backdrop */
    r = ig_node_rect(ctx, n_blur);
    double sharp_sd = region_luma_stddev(fb1, W, H, ig_node_rect(ctx, n_sharp));
    double blur_sd  = region_luma_stddev(fb1, W, H, r);
    sample_px(fb1, W, H, r.x + r.w * 0.25f, r.y + r.h * 0.25f, p);
    printf("[VK Blur+Tint] sharp_sd=%.2f blur_sd=%.2f tl=(%u,%u,%u)\n", sharp_sd, blur_sd, p[0], p[1], p[2]);
    CHECK(blur_sd < sharp_sd * 0.65, "Panel 7 blur significantly reduces contrast stddev");
    CHECK(p[2] > p[0] + 25u, "Panel 7 desaturated + blue-tinted TL shifted from red to cool blue");

    /* Panel 8: IG_SHADER_CANVAS sampling u_image (H-mirrored + RGB->BGR)
     * Original TL=Red -> mirrored TR -> BGR => TR becomes Blue!
     * Original TR=Green -> mirrored TL -> BGR => TL stays Green!
     * Original BL=Blue -> mirrored BR -> BGR => BR becomes Red!
     */
    r = ig_node_rect(ctx, n_shader);
    sample_px(fb1, W, H, r.x + r.w * 0.25f, r.y + r.h * 0.25f, p);
    CHECK(p[1] > 170u && p[0] < 90u && p[2] < 110u, "Panel 8 shader u_image TL is mirrored green");
    sample_px(fb1, W, H, r.x + r.w * 0.75f, r.y + r.h * 0.25f, p);
    CHECK(p[2] > 200u && p[0] < 90u && p[1] < 90u, "Panel 8 shader u_image TR is red->blue BGR swap");
    sample_px(fb1, W, H, r.x + r.w * 0.75f, r.y + r.h * 0.75f, p);
    CHECK(p[0] > 200u && p[2] < 90u, "Panel 8 shader u_image BR is blue->red BGR swap");

    /* Panel 9: External VkImage wrap renders emerald */
    r = ig_node_rect(ctx, n_ext);
    sample_px(fb1, W, H, r.x + r.w * 0.5f, r.y + r.h * 0.5f, p);
    CHECK(p[1] > 180u && p[2] > 100u && p[0] < 70u, "Panel 9 external VkImage renders emerald");

    /* Panel 10: PNG loader renders loaded 4-quadrant image */
    r = ig_node_rect(ctx, n_png);
    sample_px(fb1, W, H, r.x + r.w * 0.25f, r.y + r.h * 0.25f, p);
    CHECK(p[0] > 200u && p[1] < 80u && p[2] < 80u, "Panel 10 PNG-loaded image renders sharp red TL");

    /* 6. Verify fast in-place ig_image_update_rgba8 updates Panel 1 & Panel 8 live! */
    const uint8_t c_cyan[4]    = {  32u, 224u, 232u, 255u };
    const uint8_t c_magenta[4] = { 228u,  44u, 210u, 255u };
    fill_quadrants(quad1, 128u, 128u, c_cyan, c_magenta, c_yellow, c_red);
    CHECK(ig_image_update_rgba8(ctx, img_quad, quad1, 128u, 128u), "in-place update_rgba8 on Vulkan");
    ig_node_mark_dirty(ctx, n_sharp, IG_DIRTY_PAINT);
    ig_node_mark_dirty(ctx, n_shader, IG_DIRTY_PAINT);
    CHECK(ig_wl_backend_render_win(&be, win, true, "/tmp/ig_img_shots/test_images_updated.png", fb2),
          "rendered updated frame 2");

    r = ig_node_rect(ctx, n_sharp);
    sample_px(fb2, W, H, r.x + r.w * 0.25f, r.y + r.h * 0.25f, p);
    CHECK(p[1] > 190u && p[2] > 190u && p[0] < 80u, "Panel 1 TL updated in-place from red to cyan");

    /* 7. Adversarial: IG_SHADER_CANVAS bound to destroyed image + corrupt PNG/JPEG/WebP bytes */
    ig_image_destroy(ctx, img_quad);
    ig_image_destroy(ctx, img_quad); /* double destroy safe */
    CHECK(!ig_image_update_rgba8(ctx, img_quad, quad1, 128u, 128u), "update after destroy rejected on Vulkan");
    ig_node_mark_dirty(ctx, n_sharp, IG_DIRTY_PAINT);
    ig_node_mark_dirty(ctx, n_shader, IG_DIRTY_PAINT);
    CHECK(ig_wl_backend_render_win(&be, win, true, NULL, fb2),
          "Vulkan renders safely when IG_IMAGE and IG_SHADER_CANVAS reference destroyed image");

    static const uint8_t k_bad_png[]  = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0xFF, 0xFF };
    static const uint8_t k_bad_jpg[]  = { 0xFF, 0xD8, 0xFF, 0xE0, 0x00, 0x10, 'J', 'F', 'I', 'F', 0x00 };
    static const uint8_t k_bad_webp[] = { 'R', 'I', 'F', 'F', 0x10, 0x00, 0x00, 0x00, 'W', 'E', 'B', 'P', 'V', 'P', '8', ' ' };
    static const uint8_t k_junk[]     = { 'N', 'O', 'T', '_', 'A', 'N', '_', 'I', 'M', 'G' };
    CHECK(ig_image_is_null(ig_image_load_mem(ctx, NULL, 0u, 0u)), "load_mem rejects NULL");
    CHECK(ig_image_is_null(ig_image_load_mem(ctx, k_bad_png, sizeof(k_bad_png), 0u)), "load_mem rejects corrupt PNG");
    CHECK(ig_image_is_null(ig_image_load_mem(ctx, k_bad_jpg, sizeof(k_bad_jpg), 0u)), "load_mem rejects corrupt JPEG");
    CHECK(ig_image_is_null(ig_image_load_mem(ctx, k_bad_webp, sizeof(k_bad_webp), 0u)), "load_mem rejects corrupt WebP");
    CHECK(ig_image_is_null(ig_image_load_mem(ctx, k_junk, sizeof(k_junk), 0u)), "load_mem rejects unknown format");
    CHECK(ig_image_is_null(ig_image_load_file(ctx, "/nonexistent/ig_qa_bad.png", 0u)), "load_file rejects missing file");

    /* 8. WCAG-calibrated ig_image_extract_accent + disk-cached HTTP ig_image_load_url_async */
    {
        uint8_t art[32 * 32 * 4];
        fill_solid(art, 32u, 32u, 230u, 72u, 28u, 255u); /* vibrant warm orange-red cover */
        ig_rgba_t acc = ig_image_extract_accent(art, 32u, 32u);
        ig_rgba_t dark_bg  = { 0.09f, 0.10f, 0.13f, 1.0f };
        ig_rgba_t light_bg = { 0.95f, 0.96f, 0.98f, 1.0f };
        CHECK(acc.r > acc.b && acc.a == 1.0f, "ig_image_extract_accent preserves warm orange-red hue");
        CHECK(ig_wcag_contrast(acc, dark_bg) >= 3.0f && ig_wcag_contrast(acc, light_bg) >= 3.0f,
              "ig_image_extract_accent clears >= 3.0:1 WCAG contrast on BOTH Dark and Light cards");

        /* 9. ig_image_register_url_alias() + declarative IMAGE(.url / .url_sig / .accent_out_sig) */
        ig_image_t alias_a = ig_image_create_rgba8(ctx, art, 32u, 32u, 0u);
        uint8_t art_b[32 * 32 * 4];
        fill_solid(art_b, 32u, 32u, 28u, 196u, 112u, 255u); /* vibrant emerald cover */
        ig_image_t alias_b = ig_image_create_rgba8(ctx, art_b, 32u, 32u, 0u);
        ig_rgba_t acc_b = ig_image_extract_accent(art_b, 32u, 32u);
        CHECK(!ig_image_is_null(alias_a) && !ig_image_is_null(alias_b), "alias GPU textures created");
        CHECK(ig_image_register_url_alias(ctx, "art://qa-a", alias_a, acc, false),
              "ig_image_register_url_alias registers art://qa-a (non-owning)");
        CHECK(ig_image_register_url_alias(ctx, "art://qa-b", alias_b, acc_b, true),
              "ig_image_register_url_alias registers art://qa-b (owning)");
        CHECK(!ig_image_register_url_alias(ctx, "", alias_a, acc, false),
              "ig_image_register_url_alias rejects empty URI");

        ig_sig_rgba_t sig_acc = ig_tsig_rgba(ctx, (ig_rgba_t){ 0.0f, 0.0f, 0.0f, 0.0f });
        ig_sig_str_t  sig_url = ig_tsig_str(ctx, "art://qa-a");
        ig_win_t win_alias = ig_win_create(ctx, "AliasImg", 128.0f, 128.0f, 1.0f);
        ig_node_t n_alias = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win_alias)) {
            n_alias = IG_IMAGE(0u, &(ig_image_spec_t){
                .url_sig        = sig_url.sig,
                .accent_out_sig = sig_acc.sig,
                .w              = ig_px(128.0f),
                .h              = ig_px(128.0f),
                .fit            = IG_IMAGE_FIT_FILL,
                .alt            = "Alias artwork",
            });
        }
        CHECK(!ig_node_is_null(n_alias), "declarative IMAGE(.url_sig) mounted");
        ig_rgba_t got_a = ig_get(ctx, sig_acc);
        CHECK(feq(got_a.r, acc.r, 0.01f) && feq(got_a.g, acc.g, 0.01f) && feq(got_a.b, acc.b, 0.01f),
              "declarative IMAGE(.url_sig = art://qa-a) resolves accent_out_sig synchronously");

        uint8_t *fb_al = (uint8_t *)calloc(128u * 128u * 4u, 1u);
        CHECK(fb_al != NULL && ig_wl_backend_render_win(&be, win_alias, true, NULL, fb_al),
              "rendered alias window frame A");
        sample_px(fb_al, 128u, 128u, 64.0f, 64.0f, p);
        CHECK(p[0] > 180u && p[1] < 110u && p[2] < 80u,
              "declarative IMAGE(.url_sig = art://qa-a) renders warm orange-red pixels");

        /* Reactive swap via .url_sig -> art://qa-b */
        ig_set(ctx, sig_url, "art://qa-b");
        ig_rgba_t got_b = ig_get(ctx, sig_acc);
        CHECK(feq(got_b.r, acc_b.r, 0.01f) && feq(got_b.g, acc_b.g, 0.01f) && feq(got_b.b, acc_b.b, 0.01f),
              "reactive .url_sig swap to art://qa-b updates accent_out_sig synchronously");
        CHECK(ig_wl_backend_render_win(&be, win_alias, true, NULL, fb_al),
              "rendered alias window frame B");
        sample_px(fb_al, 128u, 128u, 64.0f, 64.0f, p);
        CHECK(p[1] > 160u && p[0] < 80u,
              "reactive .url_sig swap to art://qa-b renders emerald pixels");

        free(fb_al);
        ig_win_destroy(ctx, win_alias);
        ig_image_destroy(ctx, alias_a); /* non-owning alias cleaned up by caller; alias_b owned by ctx cache */
    }

    free(fb1);
    free(fb2);
    free(spv_words);

    /* Destroy external wrapper first; caller still owns raw_img/raw_view/raw_mem */
    ig_image_destroy(ctx, img_ext_vk);
    ig_image_destroy(ctx, img_loaded_file);
    ig_image_destroy(ctx, img_loaded_mem);

    vkDeviceWaitIdle(be.vk.device);
    vkDestroyImageView(be.vk.device, raw_view, NULL);
    vkDestroyImage(be.vk.device, raw_img, NULL);
    vkFreeMemory(be.vk.device, raw_mem, NULL);

    ig_wl_backend_destroy(&be);
    ig_ctx_destroy(ctx);
}

#endif /* IG_TEST_IMAGES_VK */

static void test_image_adversarial_edge_cases(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    uint8_t px[16];
    memset(px, 0x55, sizeof(px));

    /* NULL / 0x0 / huge dims */
    CHECK(ig_image_is_null(ig_image_create_rgba8(NULL, px, 2u, 2u, 0u)), "null ctx rejected");
    CHECK(ig_image_is_null(ig_image_create_rgba8(ctx, NULL, 2u, 2u, 0u)), "null pixels rejected");
    CHECK(ig_image_is_null(ig_image_create_rgba8(ctx, px, 0u, 2u, 0u)), "0x2 rejected");
    CHECK(ig_image_is_null(ig_image_create_rgba8(ctx, px, 2u, 0u, 0u)), "2x0 rejected");
    CHECK(ig_image_is_null(ig_image_create_rgba8(ctx, px, IG_IMAGE_MAX_DIM + 1u, 1u, 0u)), "w > MAX_DIM rejected");
    CHECK(ig_image_is_null(ig_image_create_rgba8(ctx, px, 1u, IG_IMAGE_MAX_DIM + 1u, 0u)), "h > MAX_DIM rejected");
    CHECK(ig_image_is_null(ig_image_create_rgba8(ctx, px, 65536u, 65536u, 0u)), "huge overflow dims rejected");

    /* Double destroy, update after destroy, stale generational handle reuse */
    ig_image_t h1 = ig_image_create_rgba8(ctx, px, 2u, 2u, IG_IMAGE_LINEAR);
    CHECK(!ig_image_is_null(h1) && ig_image_is_alive(ctx, h1), "h1 created");
    ig_image_destroy(ctx, h1);
    ig_image_destroy(ctx, h1); /* double destroy must be safe no-op */
    CHECK(!ig_image_is_alive(ctx, h1), "h1 dead after double destroy");
    CHECK(!ig_image_update_rgba8(ctx, h1, px, 2u, 2u), "update after destroy returns false");

    ig_image_t h2 = ig_image_create_rgba8(ctx, px, 2u, 2u, IG_IMAGE_LINEAR);
    CHECK(!ig_image_is_null(h2) && h2 != h1, "recycled slot produces new generational handle");
    CHECK(!ig_image_is_alive(ctx, h1) && ig_image_is_alive(ctx, h2), "stale h1 cannot alias live h2");
    ig_image_destroy(ctx, h1); /* destroying stale h1 must NOT kill live h2! */
    CHECK(ig_image_is_alive(ctx, h2), "destroying stale h1 leaves recycled h2 alive");

    /* IG_SHADER_CANVAS referencing destroyed image compiles render plan cleanly */
    ig_win_t win = ig_win_create(ctx, "AdvImg", 320.0f, 240.0f, 1.0f);
    ig_shader_desc_t sd;
    memset(&sd, 0, sizeof(sd));
    sd.name = "adv_img_sh";
    ig_shader_t sh = ig_shader_register(ctx, &sd);
    ig_node_t sh_n = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        sh_n = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
            .shader = sh, .image = h2, .w = ig_px(100.0f), .h = ig_px(100.0f),
        });
    }
    ig_image_destroy(ctx, h2);
    ig_layout_solve(ctx, win);
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    ig_render_plan_compile(ctx, win, &plan, true);
    CHECK(!ig_node_is_null(sh_n) && plan.cmd_count > 0u, "render plan compiles safely with destroyed shader image");
    ig_render_plan_free(&plan);

    ig_ctx_destroy(ctx);
}

int main(void) {
    test_image_lifecycle_and_handles();
    test_image_fit_math();
    test_external_descriptors();
    test_deferred_sync_queue();
    test_render_plan_and_shader_transpile();
    test_image_adversarial_edge_cases();
#ifdef IG_TEST_IMAGES_VK
    test_vk_image_pipeline_and_loader();
#endif

    printf("test_images%s: %d passed, %d failed\n",
#ifdef IG_TEST_IMAGES_VK
           "_vk",
#else
           "",
#endif
           g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
