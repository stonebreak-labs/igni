/*
 * Igni v0.5.0-M2 Slice W3 — Multi-Texture Custom Shaders (`u_image` + `u_image_b`) Suite
 *
 * Tests:
 *  1. Locked 512-byte IgShaderUbo ABI contract.
 *  2. Pure-C11 GLSL 450 validator & transpiler (UBO-only, u_image-only, u_image_b-only,
 *     dual u_image + u_image_b crossfade + textureLod/textureSize, and invalid binding rejections).
 *  3. Core IG_SHADER_CANVAS `.image_b`, `.image_b_sig`, `ig_shader_canvas_set_image_b()`
 *     (paint-only: layout_passes_delta == 0) & IG_CMD_SHADER propagation.
 *  4. Native headless Vulkan offscreen pixel readback (when built with -DIG_TEST_DUAL_TEX_VK):
 *     - `igni shader check` CLI check on valid dual-tex & invalid binding=3 shaders.
 *     - Solid RED (`u_image`) <-> linear-light PURPLE (t=0.5) <-> solid BLUE (`u_image_b`).
 *     - Paint-only live swap of `u_image_b` -> solid GREEN, and unset fallback -> 1x1 white.
 *     - Existing `u_image`-only shader renders cleanly alongside dual-texture shader.
 */
#if defined(IG_TEST_DUAL_TEX_VK)
#define _POSIX_C_SOURCE 200809L
#endif

#include <igni/igni.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(IG_TEST_DUAL_TEX_VK)
#include <igni/backends/wayland/ig_wayland.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

_Static_assert(IG_SHADER_UBO_BYTES == 512u, "Locked 512-byte IgShaderUbo ABI must remain intact");

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); g_fail++; } \
} while (0)

/* ==================== GLSL 450 Test Fixtures ==================== */

static const char k_ubo_only_glsl[] =
    "#version 450\n"
    "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
    "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
    "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent;\n"
    "    vec4 u_params[24];\n"
    "};\n"
    "layout(location = 0) in vec2 v_uv;\n"
    "layout(location = 1) in vec2 v_local_px;\n"
    "layout(location = 2) in vec2 v_screen_px;\n"
    "layout(location = 0) out vec4 out_color;\n"
    "void main() {\n"
    "    out_color = vec4(v_uv.x, v_uv.y, 0.25, 1.0);\n"
    "}\n";

static const char k_img_a_only_glsl[] =
    "#version 450\n"
    "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
    "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
    "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent;\n"
    "    vec4 u_params[24];\n"
    "};\n"
    "layout(set = 0, binding = 1) uniform sampler2D u_image;\n"
    "layout(location = 0) in vec2 v_uv;\n"
    "layout(location = 1) in vec2 v_local_px;\n"
    "layout(location = 2) in vec2 v_screen_px;\n"
    "layout(location = 0) out vec4 out_color;\n"
    "void main() {\n"
    "    vec4 a = texture(u_image, v_uv);\n"
    "    out_color = vec4(a.rgb * a.a, a.a);\n"
    "}\n";

static const char k_img_b_only_glsl[] =
    "#version 450\n"
    "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
    "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
    "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent;\n"
    "    vec4 u_params[24];\n"
    "};\n"
    "layout(set = 0, binding = 2) uniform sampler2D u_image_b;\n"
    "layout(location = 0) in vec2 v_uv;\n"
    "layout(location = 1) in vec2 v_local_px;\n"
    "layout(location = 2) in vec2 v_screen_px;\n"
    "layout(location = 0) out vec4 out_color;\n"
    "void main() {\n"
    "    vec4 b = textureLod(u_image_b, v_uv, 0.0);\n"
    "    out_color = vec4(b.rgb * b.a, b.a);\n"
    "}\n";

static const char k_dual_crossfade_glsl[] =
    "#version 450\n"
    "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
    "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
    "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent;\n"
    "    vec4 u_params[24];\n"
    "};\n"
    "layout(set = 0, binding = 1) uniform sampler2D u_image;\n"
    "layout(set = 0, binding = 2) uniform sampler2D u_image_b;\n"
    "layout(location = 0) in vec2 v_uv;\n"
    "layout(location = 1) in vec2 v_local_px;\n"
    "layout(location = 2) in vec2 v_screen_px;\n"
    "layout(location = 0) out vec4 out_color;\n"
    "void main() {\n"
    "    ivec2 sz_b = textureSize(u_image_b, 0);\n"
    "    float valid_sz = (sz_b.x > 0 && sz_b.y > 0) ? 1.0 : 0.0;\n"
    "    vec4 a = texture(u_image, v_uv);\n"
    "    vec4 b = texture(u_image_b, v_uv);\n"
    "    float t = clamp(u_params[0].x, 0.0, 1.0) * valid_sz;\n"
    "    vec4 c = mix(a, b, t);\n"
    "    out_color = vec4(c.rgb * c.a, c.a);\n"
    "}\n";

static const char k_bad_binding3_glsl[] =
    "#version 450\n"
    "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
    "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
    "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent;\n"
    "    vec4 u_params[24];\n"
    "};\n"
    "layout(set = 0, binding = 3) uniform sampler2D u_image_c;\n"
    "layout(location = 0) in vec2 v_uv;\n"
    "layout(location = 0) out vec4 out_color;\n"
    "void main() { out_color = vec4(1.0); }\n";

static const char k_bad_set1_glsl[] =
    "#version 450\n"
    "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
    "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
    "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent;\n"
    "    vec4 u_params[24];\n"
    "};\n"
    "layout(set = 1, binding = 2) uniform sampler2D u_image_b;\n"
    "layout(location = 0) in vec2 v_uv;\n"
    "layout(location = 0) out vec4 out_color;\n"
    "void main() { out_color = vec4(1.0); }\n";

static const char k_bad_undeclared_b_glsl[] =
    "#version 450\n"
    "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
    "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
    "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent;\n"
    "    vec4 u_params[24];\n"
    "};\n"
    "layout(set = 0, binding = 1) uniform sampler2D u_image;\n"
    "layout(location = 0) in vec2 v_uv;\n"
    "layout(location = 0) out vec4 out_color;\n"
    "void main() { out_color = texture(u_image, v_uv) + texture(u_image_b, v_uv); }\n";

static const char k_bad_dup_b_glsl[] =
    "#version 450\n"
    "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
    "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
    "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent;\n"
    "    vec4 u_params[24];\n"
    "};\n"
    "layout(set = 0, binding = 2) uniform sampler2D u_image_b;\n"
    "layout(set = 0, binding = 2) uniform sampler2D u_image_b;\n"
    "layout(location = 0) in vec2 v_uv;\n"
    "layout(location = 0) out vec4 out_color;\n"
    "void main() { out_color = texture(u_image_b, v_uv); }\n";

/* ==================== 1. Transpiler Validation & Codegen Tests ==================== */

static void test_transpiler_dual_tex(void) {
    ig_shader_transpile_result_t tr;

    /* (a) UBO-only shader */
    bool ok0 = ig_shader_transpile_glsl(k_ubo_only_glsl, strlen(k_ubo_only_glsl),
                                        "ubo_only.frag", true, &tr);
    CHECK(ok0 && tr.ok && tr.error_count == 0u, "transpile UBO-only shader succeeds");
    CHECK(tr.wgsl && strstr(tr.wgsl, "u_image") == NULL, "UBO-only WGSL omits u_image/u_image_b");
    CHECK(tr.webgl2 && strstr(tr.webgl2, "sampler2D") == NULL, "UBO-only WebGL2 omits sampler2D");
    ig_shader_transpile_result_free(&tr);

    /* (b) u_image-only shader */
    bool ok1 = ig_shader_transpile_glsl(k_img_a_only_glsl, strlen(k_img_a_only_glsl),
                                        "img_a.frag", true, &tr);
    CHECK(ok1 && tr.ok && tr.error_count == 0u, "transpile u_image-only shader succeeds");
    CHECK(tr.wgsl && strstr(tr.wgsl, "@group(0) @binding(2) var u_image:texture_2d<f32>;") != NULL,
          "u_image-only WGSL emits binding 2");
    CHECK(tr.wgsl && strstr(tr.wgsl, "u_image_b") == NULL, "u_image-only WGSL omits u_image_b");
    CHECK(tr.webgl2 && strstr(tr.webgl2, "uniform sampler2D u_image;") != NULL &&
          strstr(tr.webgl2, "u_image_b") == NULL, "u_image-only WebGL2 emits only u_image");
    ig_shader_transpile_result_free(&tr);

    /* (c) u_image_b-only shader */
    bool ok2 = ig_shader_transpile_glsl(k_img_b_only_glsl, strlen(k_img_b_only_glsl),
                                        "img_b.frag", true, &tr);
    CHECK(ok2 && tr.ok && tr.error_count == 0u, "transpile u_image_b-only shader succeeds");
    CHECK(tr.wgsl && strstr(tr.wgsl, "@group(0) @binding(4) var u_image_b:texture_2d<f32>;") != NULL &&
          strstr(tr.wgsl, "@group(0) @binding(5) var u_image_b_samp:sampler;") != NULL,
          "u_image_b-only WGSL emits bindings 4/5");
    CHECK(tr.wgsl && strstr(tr.wgsl, "textureSampleLevel(u_image_b,u_image_b_samp,") != NULL,
          "u_image_b-only WGSL emits textureSampleLevel(u_image_b, u_image_b_samp)");
    CHECK(tr.webgl2 && strstr(tr.webgl2, "uniform sampler2D u_image_b;") != NULL,
          "u_image_b-only WebGL2 emits uniform sampler2D u_image_b");
    ig_shader_transpile_result_free(&tr);

    /* (d) Dual u_image + u_image_b crossfade + textureSize */
    bool ok3 = ig_shader_transpile_glsl(k_dual_crossfade_glsl, strlen(k_dual_crossfade_glsl),
                                        "dual_crossfade.frag", true, &tr);
    CHECK(ok3 && tr.ok && tr.error_count == 0u, "transpile dual u_image + u_image_b shader succeeds");
    CHECK(tr.wgsl && strstr(tr.wgsl, "@group(0) @binding(2) var u_image:texture_2d<f32>;") != NULL &&
          strstr(tr.wgsl, "@group(0) @binding(4) var u_image_b:texture_2d<f32>;") != NULL,
          "dual WGSL emits both binding 2/3 and 4/5");
    CHECK(tr.wgsl && strstr(tr.wgsl, "textureSampleLevel(u_image,u_image_samp,") != NULL &&
          strstr(tr.wgsl, "textureSampleLevel(u_image_b,u_image_b_samp,") != NULL,
          "dual WGSL samples both u_image and u_image_b");
    CHECK(tr.wgsl && strstr(tr.wgsl, "vec2<i32>(textureDimensions(u_image_b,0))") != NULL,
          "dual WGSL maps textureSize(u_image_b, 0) to vec2<i32>(textureDimensions(...))");
    CHECK(tr.webgl2 && strstr(tr.webgl2, "uniform sampler2D u_image;") != NULL &&
          strstr(tr.webgl2, "uniform sampler2D u_image_b;") != NULL,
          "dual WebGL2 emits both uniform sampler2D declarations");
    ig_shader_transpile_result_free(&tr);

    /* (e) Invalid sampler bindings & undeclared u_image_b rejected cleanly */
    bool bad1 = ig_shader_transpile_glsl(k_bad_binding3_glsl, strlen(k_bad_binding3_glsl),
                                         "bad3.frag", false, &tr);
    CHECK(!bad1 && tr.error_count > 0u && tr.diag_count > 0u &&
          strcmp(tr.diags[0].code, "SH003") == 0,
          "rejects binding = 3 with SH003 diagnostic");
    ig_shader_transpile_result_free(&tr);

    bool bad2 = ig_shader_transpile_glsl(k_bad_set1_glsl, strlen(k_bad_set1_glsl),
                                         "bad_set1.frag", false, &tr);
    CHECK(!bad2 && tr.error_count > 0u && tr.diag_count > 0u &&
          strcmp(tr.diags[0].code, "SH003") == 0,
          "rejects set = 1 sampler binding with SH003 diagnostic");
    ig_shader_transpile_result_free(&tr);

    bool bad3 = ig_shader_transpile_glsl(k_bad_undeclared_b_glsl, strlen(k_bad_undeclared_b_glsl),
                                         "bad_undecl_b.frag", false, &tr);
    CHECK(!bad3 && tr.error_count > 0u, "rejects undeclared u_image_b usage");
    ig_shader_transpile_result_free(&tr);

    bool bad4 = ig_shader_transpile_glsl(k_bad_dup_b_glsl, strlen(k_bad_dup_b_glsl),
                                         "bad_dup_b.frag", false, &tr);
    CHECK(!bad4 && tr.error_count > 0u, "rejects duplicate u_image_b declaration");
    ig_shader_transpile_result_free(&tr);
}

/* ==================== 2. Core API, Signal Binding & Zero-Layout Mutation ==================== */

static void test_core_dual_tex_api(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win  = ig_win_create(ctx, "Dual Tex Core", 320.0f, 240.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    uint8_t px_a[16u * 16u * 4u];
    uint8_t px_b[16u * 16u * 4u];
    uint8_t px_c[16u * 16u * 4u];
    memset(px_a, 0xAA, sizeof(px_a));
    memset(px_b, 0xBB, sizeof(px_b));
    memset(px_c, 0xCC, sizeof(px_c));

    ig_image_t img_a = ig_image_create_rgba8(ctx, px_a, 16u, 16u, IG_IMAGE_LINEAR);
    ig_image_t img_b = ig_image_create_rgba8(ctx, px_b, 16u, 16u, IG_IMAGE_LINEAR);
    ig_image_t img_c = ig_image_create_rgba8(ctx, px_c, 16u, 16u, IG_IMAGE_LINEAR);

    char err[256] = { 0 };
    ig_shader_desc_t desc;
    memset(&desc, 0, sizeof(desc));
    desc.name        = "core.dual_crossfade";
    desc.glsl450_src = k_dual_crossfade_glsl;
    ig_shader_t sh = ig_shader_register_glsl(ctx, &desc, err, sizeof(err));
    CHECK(!ig_shader_is_null(sh), "ig_shader_register_glsl succeeds for dual-tex shader");

    ig_sig_i32_t sig_b = ig_tsig_i32(ctx, (int32_t)img_b);
    ig_node_t cv_static = IG_NODE_NULL;
    ig_node_t cv_sig    = IG_NODE_NULL;
    ig_node_t cv_direct = IG_NODE_NULL;
    ig_node_t row_node  = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        IG_ROW(&(ig_row_t){ .fill = true, .gap = ig_rem(0.5f) }) {
            row_node = ig_builder_parent(ctx);
            cv_static = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                .shader  = sh,
                .image   = img_a,
                .image_b = img_b,
                .w       = ig_rem(8.0f),
                .h       = ig_rem(8.0f),
                .a11y_label = "Static dual texture canvas",
            });
            cv_sig = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                .shader      = sh,
                .image       = img_a,
                .image_b_sig = sig_b.sig,
                .w           = ig_rem(8.0f),
                .h           = ig_rem(8.0f),
                .a11y_label  = "Reactive dual texture canvas",
            });
        }
    }
    /* Direct ig_build_shader_canvas() caller (bypassing IG_SHADER_CANVAS macro) */
    cv_direct = ig_build_shader_canvas(ctx, row_node, &(ig_shader_canvas_spec_t){
        .shader      = sh,
        .image       = img_a,
        .image_b     = img_b,
        .image_b_sig = sig_b.sig,
        .w           = ig_rem(8.0f),
        .h           = ig_rem(8.0f),
        .a11y_label  = "Direct build dual texture canvas",
    });
    CHECK(!ig_node_is_null(cv_direct), "direct ig_build_shader_canvas() mounted");

    ig_frame_begin(ctx);
    ig_layout_solve(ctx, win);
    ig_frame_end(ctx);

    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    CHECK(ig_render_plan_compile(ctx, win, &plan, true), "initial dual-tex render plan compiled");

    bool found_static = false, found_sig = false, found_direct = false;
    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        const ig_render_cmd_t *c = &plan.cmds[i];
        if (c->kind == IG_CMD_SHADER && ig_node_eq(c->node, cv_static)) {
            found_static = true;
            CHECK(c->asset_id == img_a && c->image_b_id == img_b,
                  "IG_CMD_SHADER carries both asset_id (u_image) and image_b_id (u_image_b)");
        }
        if (c->kind == IG_CMD_SHADER && ig_node_eq(c->node, cv_sig)) {
            found_sig = true;
            CHECK(c->asset_id == img_a && c->image_b_id == img_b,
                  "reactive image_b_sig initialized image_b_id cleanly");
        }
        if (c->kind == IG_CMD_SHADER && ig_node_eq(c->node, cv_direct)) {
            found_direct = true;
            CHECK(c->asset_id == img_a && c->image_b_id == img_b,
                  "direct ig_build_shader_canvas() carries image and image_b");
        }
    }
    CHECK(found_static && found_sig && found_direct, "all 3 dual-tex IG_CMD_SHADER commands emitted");

    /* Mutate via ig_shader_canvas_set_image_b and image_b_sig -> MUST be paint-only (0 layout passes!) */
    uint32_t lp_before = ig_layout_pass_count(ctx);
    ig_shader_canvas_set_image_b(ctx, cv_static, img_c);
    ig_set(ctx, sig_b, (int32_t)img_c);
    ig_frame_begin(ctx);
    ig_layout_solve(ctx, win);
    ig_frame_end(ctx);
    uint32_t lp_after = ig_layout_pass_count(ctx);
    CHECK(lp_after == lp_before, "ig_shader_canvas_set_image_b & image_b_sig cause 0 layout passes");

    CHECK(ig_render_plan_compile(ctx, win, &plan, false),
          "render plan recompiled on paint-only image_b update");

    bool updated_static = false, updated_sig = false, updated_direct = false;
    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        const ig_render_cmd_t *c = &plan.cmds[i];
        if (c->kind == IG_CMD_SHADER && ig_node_eq(c->node, cv_static)) {
            updated_static = (c->image_b_id == img_c);
        }
        if (c->kind == IG_CMD_SHADER && ig_node_eq(c->node, cv_sig)) {
            updated_sig = (c->image_b_id == img_c);
        }
        if (c->kind == IG_CMD_SHADER && ig_node_eq(c->node, cv_direct)) {
            updated_direct = (c->image_b_id == img_c);
        }
    }
    CHECK(updated_static, "ig_shader_canvas_set_image_b updated IG_CMD_SHADER image_b_id");
    CHECK(updated_sig, "image_b_sig reactive update updated IG_CMD_SHADER image_b_id");
    CHECK(updated_direct, "direct ig_build_shader_canvas() image_b_sig updated IG_CMD_SHADER image_b_id");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

/* ==================== 3. Headless Vulkan Offscreen Pixel Verification ==================== */

#if defined(IG_TEST_DUAL_TEX_VK)

static void fill_solid(uint8_t *rgba, uint32_t w, uint32_t h,
                       uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    uint32_t n = w * h;
    for (uint32_t i = 0u; i < n; i++) {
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

static bool write_text_file(const char *path, const char *txt) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return false;
    size_t n = strlen(txt);
    bool ok = (fwrite(txt, 1u, n, fp) == n);
    fclose(fp);
    return ok;
}

static int run_exec_status(char *const argv[]) {
    pid_t pid = fork();
    if (pid == 0) {
        FILE *dn = fopen("/dev/null", "wb");
        if (dn) {
            dup2(fileno(dn), STDOUT_FILENO);
            dup2(fileno(dn), STDERR_FILENO);
            fclose(dn);
        }
        execvp(argv[0], argv);
        _exit(127);
    }
    int st = 0;
    if (pid < 0 || waitpid(pid, &st, 0) < 0) return -1;
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

static bool compile_glsl_to_spv(const char *glsl_src, const char *tag,
                                uint32_t **out_words, size_t *out_count) {
    char src_path[128], spv_path[128];
    snprintf(src_path, sizeof(src_path), "/tmp/ig_dual_tex/%s.frag", tag);
    snprintf(spv_path, sizeof(spv_path), "/tmp/ig_dual_tex/%s.spv", tag);
    if (!write_text_file(src_path, glsl_src)) return false;

    char *argv[] = { "glslc", "-Os", src_path, "-o", spv_path, NULL };
    if (run_exec_status(argv) != 0) return false;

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

static void test_vk_dual_tex_crossfade(void) {
    mkdir("/tmp/ig_dual_tex", 0755);

    /* CLI `igni shader check` integration check when ./bin/igni is built */
    if (access("./bin/igni", X_OK) == 0) {
        const char *good_p = "/tmp/ig_dual_tex/cli_dual.frag";
        const char *bad_p  = "/tmp/ig_dual_tex/cli_bad3.frag";
        CHECK(write_text_file(good_p, k_dual_crossfade_glsl), "wrote CLI dual-tex .frag");
        CHECK(write_text_file(bad_p, k_bad_binding3_glsl), "wrote CLI bad binding=3 .frag");
        char *argv_ok[]  = { "./bin/igni", "shader", "check", "--json", (char *)good_p, NULL };
        char *argv_bad[] = { "./bin/igni", "shader", "check", "--json", (char *)bad_p, NULL };
        CHECK(run_exec_status(argv_ok) == 0, "`igni shader check` accepts dual u_image + u_image_b");
        CHECK(run_exec_status(argv_bad) != 0, "`igni shader check` rejects invalid binding = 3");
    }

    ig_ctx_t *ctx = ig_ctx_create();
    ig_wl_backend_t be;
    bool ok_init = ig_wl_backend_init(&be, ctx, true, "test-dual-tex-vk");
    CHECK(ok_init, "headless Vulkan backend init");
    if (!ok_init) {
        ig_ctx_destroy(ctx);
        return;
    }

    uint8_t px_red[64u * 64u * 4u];
    uint8_t px_blue[64u * 64u * 4u];
    uint8_t px_green[64u * 64u * 4u];
    fill_solid(px_red,   64u, 64u, 255u,   0u,   0u, 255u);
    fill_solid(px_blue,  64u, 64u,   0u,   0u, 255u, 255u);
    fill_solid(px_green, 64u, 64u,   0u, 255u,   0u, 255u);

    ig_image_t img_red   = ig_image_create_rgba8(ctx, px_red,   64u, 64u, IG_IMAGE_LINEAR);
    ig_image_t img_blue  = ig_image_create_rgba8(ctx, px_blue,  64u, 64u, IG_IMAGE_LINEAR);
    ig_image_t img_green = ig_image_create_rgba8(ctx, px_green, 64u, 64u, IG_IMAGE_LINEAR);
    CHECK(!ig_image_is_null(img_red) && !ig_image_is_null(img_blue) && !ig_image_is_null(img_green),
          "uploaded red, blue, green GPU textures");

    uint32_t *spv_dual = NULL, *spv_single = NULL;
    size_t spv_dual_n = 0u, spv_single_n = 0u;
    CHECK(compile_glsl_to_spv(k_dual_crossfade_glsl, "dual_xfade", &spv_dual, &spv_dual_n),
          "glslc compiled dual-texture crossfade shader");
    CHECK(compile_glsl_to_spv(k_img_a_only_glsl, "single_a", &spv_single, &spv_single_n),
          "glslc compiled single u_image shader");

    ig_shader_desc_t d_dual;
    memset(&d_dual, 0, sizeof(d_dual));
    d_dual.name             = "vk.dual_xfade";
    d_dual.spirv_words      = spv_dual;
    d_dual.spirv_word_count = (uint32_t)spv_dual_n;
    ig_shader_t sh_dual = ig_shader_register(ctx, &d_dual);

    ig_shader_desc_t d_single;
    memset(&d_single, 0, sizeof(d_single));
    d_single.name             = "vk.single_a";
    d_single.spirv_words      = spv_single;
    d_single.spirv_word_count = (uint32_t)spv_single_n;
    ig_shader_t sh_single = ig_shader_register(ctx, &d_single);
    free(spv_dual);
    free(spv_single);
    CHECK(!ig_shader_is_null(sh_dual) && !ig_shader_is_null(sh_single),
          "registered dual and single SPIR-V shaders");

    const uint32_t W = 320u, H = 160u;
    ig_win_t win   = ig_win_create(ctx, "Dual Tex Vulkan", (float)W, (float)H, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_node_t cv_dual   = IG_NODE_NULL;
    ig_node_t cv_single = IG_NODE_NULL;
    IG_MOUNT(ctx, root) {
        IG_ROW(&(ig_row_t){ .fill = true, .gap = ig_rem(1.0f), .pad = ig_pad_rem(1.0f) }) {
            cv_dual = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                .shader     = sh_dual,
                .image      = img_red,
                .image_b    = img_blue,
                .w          = ig_rem(8.0f),
                .h          = ig_rem(8.0f),
                .a11y_label = "Dual crossfade shader",
            });
            cv_single = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                .shader     = sh_single,
                .image      = img_red,
                .w          = ig_rem(8.0f),
                .h          = ig_rem(8.0f),
                .a11y_label = "Single u_image shader",
            });
        }
    }

    uint8_t *fb = (uint8_t *)malloc((size_t)W * (size_t)H * 4u);
    CHECK(fb != NULL, "allocated readback framebuffer");

    /* Frame 1: t = 0.0 -> solid RED on dual canvas + solid RED on u_image-only canvas */
    float p0[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    ig_shader_canvas_set_params(ctx, cv_dual, p0, 4u);
    CHECK(ig_wl_backend_render_win(&be, win, true, "/tmp/ig_dual_tex/frame_t0.png", fb),
          "rendered t=0.0 frame");

    ig_rect_t r_dual   = ig_node_rect(ctx, cv_dual);
    ig_rect_t r_single = ig_node_rect(ctx, cv_single);
    uint8_t px[4];

    sample_px(fb, W, H, r_dual.x + r_dual.w * 0.5f, r_dual.y + r_dual.h * 0.5f, px);
    printf("[VK DualTex] t=0.0 dual=(%u,%u,%u)\n", px[0], px[1], px[2]);
    CHECK(px[0] > 240u && px[1] < 15u && px[2] < 15u, "t=0.0 renders solid RED from u_image");

    sample_px(fb, W, H, r_single.x + r_single.w * 0.5f, r_single.y + r_single.h * 0.5f, px);
    printf("[VK DualTex] u_image-only=(%u,%u,%u)\n", px[0], px[1], px[2]);
    CHECK(px[0] > 240u && px[1] < 15u && px[2] < 15u, "u_image-only shader renders solid RED cleanly");

    /* Frame 2: t = 0.5 -> linear-light 50/50 RED+BLUE = linear (0.5, 0, 0.5) -> sRGB (~188, 0, 188) */
    float p5[4] = { 0.5f, 0.0f, 0.0f, 0.0f };
    ig_shader_canvas_set_params(ctx, cv_dual, p5, 4u);
    CHECK(ig_wl_backend_render_win(&be, win, false, "/tmp/ig_dual_tex/frame_t05.png", fb),
          "rendered t=0.5 frame");

    sample_px(fb, W, H, r_dual.x + r_dual.w * 0.5f, r_dual.y + r_dual.h * 0.5f, px);
    printf("[VK DualTex] t=0.5 dual=(%u,%u,%u)\n", px[0], px[1], px[2]);
    CHECK(px[0] >= 170u && px[0] <= 205u && px[1] < 15u &&
          px[2] >= 170u && px[2] <= 205u && abs((int)px[0] - (int)px[2]) <= 6,
          "t=0.5 renders linear-light purple (~188, 0, 188)");

    /* Frame 3: t = 1.0 -> solid BLUE from u_image_b */
    float p1[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
    ig_shader_canvas_set_params(ctx, cv_dual, p1, 4u);
    CHECK(ig_wl_backend_render_win(&be, win, false, "/tmp/ig_dual_tex/frame_t1.png", fb),
          "rendered t=1.0 frame");

    sample_px(fb, W, H, r_dual.x + r_dual.w * 0.5f, r_dual.y + r_dual.h * 0.5f, px);
    printf("[VK DualTex] t=1.0 dual=(%u,%u,%u)\n", px[0], px[1], px[2]);
    CHECK(px[0] < 15u && px[1] < 15u && px[2] > 240u, "t=1.0 renders solid BLUE from u_image_b");

    /* Frame 4: Paint-only live swap of u_image_b -> solid GREEN (0 layout passes!) */
    uint32_t lp0 = ig_layout_pass_count(ctx);
    ig_shader_canvas_set_image_b(ctx, cv_dual, img_green);
    CHECK(ig_wl_backend_render_win(&be, win, false, "/tmp/ig_dual_tex/frame_green.png", fb),
          "rendered swapped u_image_b=green frame");
    CHECK(ig_layout_pass_count(ctx) == lp0, "live Vulkan image_b swap caused 0 layout passes");

    sample_px(fb, W, H, r_dual.x + r_dual.w * 0.5f, r_dual.y + r_dual.h * 0.5f, px);
    printf("[VK DualTex] swap green=(%u,%u,%u)\n", px[0], px[1], px[2]);
    CHECK(px[0] < 15u && px[1] > 240u && px[2] < 15u, "swapped u_image_b renders solid GREEN");

    /* Frame 5: Unset u_image_b (IG_IMAGE_NULL) + destroy img_green -> 1x1 white fallback */
    ig_shader_canvas_set_image_b(ctx, cv_dual, IG_IMAGE_NULL);
    ig_image_destroy(ctx, img_green);
    CHECK(ig_wl_backend_render_win(&be, win, false, "/tmp/ig_dual_tex/frame_fallback.png", fb),
          "rendered unset u_image_b fallback frame");

    sample_px(fb, W, H, r_dual.x + r_dual.w * 0.5f, r_dual.y + r_dual.h * 0.5f, px);
    printf("[VK DualTex] fallback=(%u,%u,%u)\n", px[0], px[1], px[2]);
    CHECK(px[0] > 240u && px[1] > 240u && px[2] > 240u, "unset u_image_b falls back to 1x1 white");

    free(fb);
    ig_image_destroy(ctx, img_red);
    ig_image_destroy(ctx, img_blue);
    ig_wl_backend_destroy(&be);
    ig_ctx_destroy(ctx);
}

static void test_vk_70_distinct_pairs_single_frame(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_wl_backend_t be;
    bool ok_init = ig_wl_backend_init(&be, ctx, true, "test-dual-tex-70-pairs");
    CHECK(ok_init, "70-pair Vulkan backend init");
    if (!ok_init) {
        ig_ctx_destroy(ctx);
        return;
    }

    uint32_t *spv_dual = NULL;
    size_t spv_dual_n = 0u;
    CHECK(compile_glsl_to_spv(k_dual_crossfade_glsl, "dual_xfade_70", &spv_dual, &spv_dual_n),
          "70-pair compiled dual-tex shader");
    ig_shader_desc_t desc;
    memset(&desc, 0, sizeof(desc));
    desc.name             = "vk.dual_xfade_70";
    desc.spirv_words      = spv_dual;
    desc.spirv_word_count = (uint32_t)spv_dual_n;
    ig_shader_t sh = ig_shader_register(ctx, &desc);
    free(spv_dual);
    CHECK(!ig_shader_is_null(sh), "70-pair registered shader");

    /* Create 70 distinct u_image_b textures + 1 black u_image_a so all 70 pairs are unique! */
    enum { N_PAIRS = 70 };
    uint8_t px_blk[4u * 4u * 4u];
    fill_solid(px_blk, 4u, 4u, 0u, 0u, 0u, 255u);
    ig_image_t img_a = ig_image_create_rgba8(ctx, px_blk, 4u, 4u, IG_IMAGE_LINEAR);

    ig_image_t imgs_b[N_PAIRS];
    uint8_t px_b[4u * 4u * 4u];
    for (int i = 0; i < N_PAIRS; i++) {
        uint8_t r = 0u, g = 180u, b = 0u;
        if (i == 0)       { r = 255u; g = 0u;   b = 0u;   } /* Canvas 0  = RED */
        else if (i == 64) { r = 0u;   g = 0u;   b = 255u; } /* Canvas 64 = BLUE */
        else if (i == 69) { r = 255u; g = 0u;   b = 255u; } /* Canvas 69 = MAGENTA */
        else              { r = 40u;  g = (uint8_t)(80 + (i % 120)); b = 40u; }
        fill_solid(px_b, 4u, 4u, r, g, b, 255u);
        imgs_b[i] = ig_image_create_rgba8(ctx, px_b, 4u, 4u, IG_IMAGE_LINEAR);
    }

    const uint32_t W = 400u, H = 280u;
    ig_win_t win   = ig_win_create(ctx, "70 Pairs Single Frame", (float)W, (float)H, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_node_t cvs[N_PAIRS];
    float p1[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
    IG_MOUNT(ctx, root) {
        IG_ROW(&(ig_row_t){ .wrap = true, .fill = true }) {
            for (int i = 0; i < N_PAIRS; i++) {
                cvs[i] = ig_build_shader_canvas(ctx, ig_builder_parent(ctx), &(ig_shader_canvas_spec_t){
                    .shader              = sh,
                    .image               = img_a,
                    .image_b             = imgs_b[i],
                    .w                   = ig_rem(2.5f),
                    .h                   = ig_rem(2.5f),
                    .initial_params      = p1,
                    .initial_param_count = 4u,
                    .a11y_label          = "70-pair stress canvas",
                });
            }
        }
    }

    uint8_t *fb = (uint8_t *)malloc((size_t)W * (size_t)H * 4u);
    CHECK(fb != NULL, "70-pair allocated framebuffer");

    /* Render 2 consecutive frames (exercising both fi=0 and fi=1 per-frame banks!) */
    for (int f = 0; f < 2; f++) {
        CHECK(ig_wl_backend_render_win(&be, win, true, NULL, fb), "70-pair frame rendered cleanly");

        ig_rect_t r0  = ig_node_rect(ctx, cvs[0]);
        ig_rect_t r64 = ig_node_rect(ctx, cvs[64]);
        ig_rect_t r69 = ig_node_rect(ctx, cvs[69]);
        uint8_t c0[4], c64[4], c69[4];
        sample_px(fb, W, H, r0.x + r0.w * 0.5f,   r0.y + r0.h * 0.5f,   c0);
        sample_px(fb, W, H, r64.x + r64.w * 0.5f, r64.y + r64.h * 0.5f, c64);
        sample_px(fb, W, H, r69.x + r69.w * 0.5f, r69.y + r69.h * 0.5f, c69);
        printf("[VK 70-Pairs f=%d] c0=(%u,%u,%u) c64=(%u,%u,%u) c69=(%u,%u,%u)\n",
               f, c0[0], c0[1], c0[2], c64[0], c64[1], c64[2], c69[0], c69[1], c69[2]);
        CHECK(c0[0] > 240u && c0[1] < 15u && c0[2] < 15u, "70-pair Canvas 0 stays exact RED");
        CHECK(c64[0] < 15u && c64[1] < 15u && c64[2] > 240u, "70-pair Canvas 64 stays exact BLUE");
        CHECK(c69[0] > 240u && c69[1] < 15u && c69[2] > 240u, "70-pair Canvas 69 stays exact MAGENTA");
    }

    free(fb);
    for (int i = 0; i < N_PAIRS; i++) ig_image_destroy(ctx, imgs_b[i]);
    ig_image_destroy(ctx, img_a);
    ig_wl_backend_destroy(&be);
    ig_ctx_destroy(ctx);
}

#endif /* IG_TEST_DUAL_TEX_VK */

int main(void) {
    test_transpiler_dual_tex();
    test_core_dual_tex_api();
#if defined(IG_TEST_DUAL_TEX_VK)
    test_vk_dual_tex_crossfade();
    test_vk_70_distinct_pairs_single_frame();
#endif
    printf("test_v5_m2_dual_tex: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
