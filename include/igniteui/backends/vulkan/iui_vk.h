#ifndef IGNITE_UI_VK_H
#define IGNITE_UI_VK_H

#ifndef VK_USE_PLATFORM_WAYLAND_KHR
#define VK_USE_PLATFORM_WAYLAND_KHR
#endif

#include "../../core/iui_types.h"
#include "../../core/iui_render_plan.h"
#include "iui_text_atlas.h"

#include <vulkan/vulkan.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IUI_VK_MAX_SWAP_IMAGES  4u
#define IUI_VK_FRAMES_IN_FLIGHT 2u
#define IUI_VK_MAX_QUADS        16384u
#define IUI_VK_MAX_VEC_VERTS   131072u
#define IUI_VK_MAX_VEC_INDICES 393216u
#define IUI_VK_MAX_OPS          4096u
#define IUI_VK_MAX_SHADER_DRAWS 128u
#define IUI_VK_MAX_SHADERS      64u

/* Shared 256-byte (16 x vec4) std430 GPU quad struct — identical across Vulkan, WebGPU & WebGL2 */
typedef struct {
    float rect[4];        /* 0: x, y, w, h (physical px before affine) */
    float uv[4];          /* 1: u0, v0, u1, v1 (or shadow ox, oy, blur_px, spread_px) */
    float fill_rgba[4];   /* 2: fill / tint straight sRGB RGBA */
    float border_rgba[4]; /* 3: border straight sRGB RGBA */
    float clip_rect[4];   /* 4: cx0, cy0, cx1, cy1 (physical screen px) */
    float radii[4];       /* 5: tl, tr, br, bl (physical px) */
    float params[4];      /* 6: kind, border_w, bg_kind, grad_angle_rad */
    float xform_mat[4];   /* 7: 2D affine linear part (a, b, c, d) */
    float xform_t[4];     /* 8: tx, ty (phys px), opacity, extra (stop_count / stem_dark) */
    float grad_s0[4];     /* 9: gradient stop 0 RGBA */
    float grad_s1[4];     /* 10: gradient stop 1 RGBA */
    float grad_s2[4];     /* 11: gradient stop 2 RGBA */
    float grad_s3[4];     /* 12: gradient stop 3 RGBA */
    float grad_pos[4];    /* 13: stop positions p0..p3 */
    float extra0[4];      /* 14: reserved */
    float extra1[4];      /* 15: reserved */
} iui_gpu_quad_t;

typedef struct {
    float viewport_scale_op[4];
    float clip_rect[4];
    float xform_mat[4];
    float xform_t[4];
} iui_vk_vec_pc_t;

typedef struct {
    float viewport_extra[4];
    float xform_mat[4];
    float xform_t[4];
} iui_vk_shader_pc_t;

typedef struct {
    uint32_t   shader_id;
    uint32_t   version;
    VkPipeline pipeline;
    VkPipeline pipeline_1x;
} iui_vk_shader_entry_t;

typedef enum {
    IUI_VK_OP_QUADS = 0,
    IUI_VK_OP_VECTOR,
    IUI_VK_OP_BLUR,
    IUI_VK_OP_SHADER
} iui_vk_op_kind_t;

typedef struct {
    iui_vk_op_kind_t   kind;
    uint32_t           first;
    uint32_t           count;
    float              blur_px;
    float              blur_rect[4];
    uint32_t           drs_w;
    uint32_t           drs_h;
    iui_vk_vec_pc_t    vec_pc;
    iui_vk_shader_pc_t shader_pc;
    VkPipeline         shader_pipe;
} iui_vk_op_t;

typedef struct {
    bool           headless;
    bool           swap_transfer_src;
    bool           swapchain_out_of_date;
    bool           minimized;
    VkSurfaceKHR   surface;
    VkSwapchainKHR swapchain;
    VkFormat       present_fmt;
    uint32_t       width;
    uint32_t       height;
    uint32_t       swap_count;
    VkImage        swap_images[IUI_VK_MAX_SWAP_IMAGES];
    VkImageView    swap_views[IUI_VK_MAX_SWAP_IMAGES];
    VkFramebuffer  swap_fbs[IUI_VK_MAX_SWAP_IMAGES];
    VkSemaphore    sem_done[IUI_VK_MAX_SWAP_IMAGES];

    /* Headless RGBA8 offscreen + readback buffer */
    VkImage        off_img;
    VkDeviceMemory off_mem;
    VkImageView    off_view;
    VkFramebuffer  off_fb;
    VkBuffer       readback_buf;
    VkDeviceMemory readback_mem;

    /* Pooled linear RGBA16F Post-FX targets (4x MSAA scene -> 1x resolved scene + Kawase half/quarter) */
    VkImage        scene_msaa_img;
    VkDeviceMemory scene_msaa_mem;
    VkImageView    scene_msaa_view;

    VkImage        scene_img;
    VkDeviceMemory scene_mem;
    VkImageView    scene_view;
    VkFramebuffer  scene_fb;

    uint32_t       half_w, half_h;
    VkImage        half_img;
    VkDeviceMemory half_mem;
    VkImageView    half_view;
    VkFramebuffer  half_fb;

    uint32_t       quarter_w, quarter_h;
    VkImage        quarter_img;
    VkDeviceMemory quarter_mem;
    VkImageView    quarter_view;
    VkFramebuffer  quarter_fb;

    /* Pooled 1x linear RGBA16F Dynamic Resolution Scaling (DRS) shader target */
    VkImage        drs_img;
    VkDeviceMemory drs_mem;
    VkImageView    drs_view;
    VkFramebuffer  drs_fb;

    /* Per-surface descriptor sets (double-buffered SDF SSBO for 2 frames-in-flight) */
    VkDescriptorSet sdf_ds[IUI_VK_FRAMES_IN_FLIGHT];
    VkDescriptorSet blur_scene_ds;
    VkDescriptorSet blur_half_ds;
    VkDescriptorSet blur_quarter_ds;
    VkDescriptorSet blur_drs_ds;
} iui_vk_surf_t;

typedef struct iui_vk {
    VkInstance            instance;
    VkPhysicalDevice      phys;
    char                  gpu_name[256];
    VkPhysicalDeviceType  gpu_type;
    VkDevice              device;
    uint32_t              queue_family;
    VkQueue               queue;
    VkCommandPool         cmd_pool;
    VkCommandBuffer       cmds[IUI_VK_FRAMES_IN_FLIGHT];
    VkFence               fences[IUI_VK_FRAMES_IN_FLIGHT];
    VkSemaphore           sem_avail[IUI_VK_FRAMES_IN_FLIGHT];
    uint32_t              frame_idx;

    VkFormat              swap_fmt;
    VkSampleCountFlagBits scene_samples;
    VkRenderPass          rp_scene_clear;
    VkRenderPass          rp_scene_load;
    VkRenderPass          rp_scene_clear_final;
    VkRenderPass          rp_scene_load_final;
    VkRenderPass          rp_blur;
    VkRenderPass          rp_drs_clear;
    VkRenderPass          rp_present_swap;
    VkRenderPass          rp_present_off;

    VkDescriptorPool      desc_pool;
    VkDescriptorSetLayout sdf_dsl;
    VkDescriptorSetLayout blur_dsl;
    VkDescriptorSetLayout shader_dsl;
    VkPipelineLayout      sdf_pl;
    VkPipelineLayout      vec_pl;
    VkPipelineLayout      blur_pl;
    VkPipelineLayout      shader_pl;
    VkShaderModule        shader_vs;
    VkDescriptorSet       shader_ds[IUI_VK_FRAMES_IN_FLIGHT];
    VkBuffer              shader_ubo_buf[IUI_VK_FRAMES_IN_FLIGHT];
    VkDeviceMemory        shader_ubo_mem[IUI_VK_FRAMES_IN_FLIGHT];
    uint8_t              *shader_ubo_map[IUI_VK_FRAMES_IN_FLIGHT];
    uint32_t              shader_ubo_stride;
    uint32_t              shader_draw_count;
    iui_vk_shader_entry_t shaders[IUI_VK_MAX_SHADERS];
    uint32_t              shader_cache_count;
    VkPipeline            sdf_pipe;
    VkPipeline            vec_pipe;
    VkPipeline            blur_pipe;
    VkPipeline            drs_blit_pipe;
    VkPipeline            present_swap_pipe;
    VkPipeline            present_off_pipe;

    /* Per-frame host-visible mapped SSBO / VBO / IBO (CPU overlaps GPU across 2 frames-in-flight!) */
    VkBuffer              quad_buf[IUI_VK_FRAMES_IN_FLIGHT];
    VkDeviceMemory        quad_mem[IUI_VK_FRAMES_IN_FLIGHT];
    iui_gpu_quad_t       *quad_map[IUI_VK_FRAMES_IN_FLIGHT];
    uint32_t              quad_count;

    VkBuffer              vec_vtx_buf[IUI_VK_FRAMES_IN_FLIGHT];
    VkDeviceMemory        vec_vtx_mem[IUI_VK_FRAMES_IN_FLIGHT];
    iui_vec_vtx_t        *vec_vtx_map[IUI_VK_FRAMES_IN_FLIGHT];
    uint32_t              vec_vtx_count;

    VkBuffer              vec_idx_buf[IUI_VK_FRAMES_IN_FLIGHT];
    VkDeviceMemory        vec_idx_mem[IUI_VK_FRAMES_IN_FLIGHT];
    uint32_t             *vec_idx_map[IUI_VK_FRAMES_IN_FLIGHT];
    uint32_t              vec_idx_count;

    iui_vk_op_t           ops[IUI_VK_MAX_OPS];
    uint32_t              op_count;
    float                 cur_clip_radii[4];

    /* Glyph atlas R8 texture + staging buffer */
    VkImage               atlas_img;
    VkDeviceMemory        atlas_mem;
    VkImageView           atlas_view;
    VkSampler             linear_sampler;
    VkBuffer              atlas_stage_buf;
    VkDeviceMemory        atlas_stage_mem;
    uint8_t              *atlas_stage_map;
    bool                  atlas_inited;
    iui_text_atlas_t     *text_atlas;
} iui_vk_t;

/* Initialize Vulkan device with automatic iGPU-only ICD narrowing (0 MiB idle dGPU VRAM) */
bool           iui_vk_init_device(iui_vk_t *v, bool need_wayland_surface, const char *app_name);
bool           iui_vk_init_device_ex(iui_vk_t *v, bool need_wayland_surface, const char *app_name, bool prefer_1x_msaa);
iui_gpu_tier_t iui_vk_detect_gpu_tier(const iui_vk_t *v);
void           iui_vk_destroy(iui_vk_t *v);

/* Create/resize/destroy live Wayland or headless offscreen surface + Kawase blur targets */
bool iui_vk_surf_init_wayland(iui_vk_t *v, iui_vk_surf_t *s,
                              struct wl_display *wl_dpy, struct wl_surface *wl_surf,
                              uint32_t phys_w, uint32_t phys_h);
bool iui_vk_surf_init_headless(iui_vk_t *v, iui_vk_surf_t *s, uint32_t phys_w, uint32_t phys_h);
bool iui_vk_surf_resize(iui_vk_t *v, iui_vk_surf_t *s, uint32_t phys_w, uint32_t phys_h);
void iui_vk_surf_destroy(iui_vk_t *v, iui_vk_surf_t *s);

void iui_vk_set_text_atlas(iui_vk_t *v, iui_text_atlas_t *atlas);

/* Render an iui_render_plan_t onto `surf` (live swapchain OR headless offscreen PNG/RGBA8) */
bool iui_vk_render_plan(iui_vk_t *v, iui_vk_surf_t *surf, const iui_render_plan_t *plan,
                        float dpi_scale, bool is_dark, float time_sec,
                        const float clear_srgb[4],
                        const char *headless_png_out,
                        uint8_t *out_rgba8_or_null);

/* PNG write helper (straight RGBA8 buffer -> PNG file) */
bool iui_vk_write_png(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_VK_H */
