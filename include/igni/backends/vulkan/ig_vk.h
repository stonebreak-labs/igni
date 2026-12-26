#ifndef IGNI_VK_H
#define IGNI_VK_H

#ifndef VK_USE_PLATFORM_WAYLAND_KHR
#define VK_USE_PLATFORM_WAYLAND_KHR
#endif

#include "../../core/ig_types.h"
#include "../../core/ig_image.h"
#include "../../core/ig_render_plan.h"
#include "ig_text_atlas.h"

#include <vulkan/vulkan.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IG_VK_MAX_SWAP_IMAGES  4u
#define IG_VK_FRAMES_IN_FLIGHT 3u
#define IG_VK_MAX_QUADS        16384u
#define IG_VK_MAX_VEC_VERTS   131072u
#define IG_VK_MAX_VEC_INDICES 393216u
#define IG_VK_MAX_OPS          4096u
#define IG_VK_MAX_SHADER_DRAWS 128u
#define IG_VK_MAX_SHADERS      64u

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
} ig_gpu_quad_t;

typedef struct {
    float viewport_scale_op[4];
    float clip_rect[4];
    float xform_mat[4];
    float xform_t[4];
} ig_vk_vec_pc_t;

typedef struct {
    float viewport_extra[4];
    float xform_mat[4];
    float xform_t[4];
} ig_vk_shader_pc_t;

typedef struct {
    uint32_t   shader_id;
    uint32_t   version;
    VkPipeline pipeline;
    VkPipeline pipeline_1x;
} ig_vk_shader_entry_t;

typedef struct {
    bool            alive;
    bool            external;
    bool            owns_image;
    bool            owns_view;
    bool            owns_mem;
    bool            tex_is_linear; /* true = sampler returns linear light (SRGB or DATA_LINEAR) */
    uint32_t        image_id;
    uint32_t        width;
    uint32_t        height;
    uint32_t        mip_levels;
    uint32_t        flags;
    int32_t         owned_fd;
    VkFormat        format;
    VkImage         img;
    VkDeviceMemory  mem;
    VkImageView     view;
    VkSampler       sampler;
    VkDescriptorSet img_ds;
    VkDescriptorSet shader_ds[IG_VK_FRAMES_IN_FLIGHT];
    uint8_t        *cpu_rgba; /* RGBA8 shadow copy for live VkDevice hot-swap (NULL when external/inactive) */
} ig_vk_image_t;

typedef struct {
    bool            in_use;
    uint32_t        img_a_id;
    uint32_t        img_b_id;
    VkImageView     view_a;
    VkSampler       samp_a;
    VkImageView     view_b;
    VkSampler       samp_b;
    uint64_t        last_used_frame;
    VkDescriptorSet ds;
} ig_vk_shader_pair_ds_t;

typedef enum {
    IG_VK_OP_QUADS = 0,
    IG_VK_OP_VECTOR,
    IG_VK_OP_BLUR,
    IG_VK_OP_SHADER,
    IG_VK_OP_IMAGE
} ig_vk_op_kind_t;

typedef struct {
    ig_vk_op_kind_t   kind;
    uint32_t           first;
    uint32_t           count;
    uint32_t           image_id;
    uint32_t           image_b_id;
    float              blur_px;
    float              blur_rect[4];
    uint32_t           drs_w;
    uint32_t           drs_h;
    ig_vk_vec_pc_t    vec_pc;
    ig_vk_shader_pc_t shader_pc;
    VkPipeline         shader_pipe;
} ig_vk_op_t;

typedef struct {
    bool           headless;
    bool           transparent;
    bool           swap_transfer_src;
    bool           swapchain_out_of_date;
    bool           minimized;
    uint8_t        output_subpixel; /* 0 = none/grayscale, 1 = horizontal RGB, 2 = horizontal BGR */
    VkSurfaceKHR   surface;
    VkSwapchainKHR swapchain;
    VkFormat       present_fmt;
    uint32_t       width;
    uint32_t       height;
    uint32_t       swap_count;
    VkImage        swap_images[IG_VK_MAX_SWAP_IMAGES];
    VkImageView    swap_views[IG_VK_MAX_SWAP_IMAGES];
    VkFramebuffer  swap_fbs[IG_VK_MAX_SWAP_IMAGES];
    VkSemaphore    sem_done[IG_VK_MAX_SWAP_IMAGES];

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

    /* Per-surface descriptor sets (triple-buffered SDF SSBO for IG_VK_FRAMES_IN_FLIGHT) */
    VkDescriptorSet sdf_ds[IG_VK_FRAMES_IN_FLIGHT];
    VkDescriptorSet blur_scene_ds;
    VkDescriptorSet blur_half_ds;
    VkDescriptorSet blur_quarter_ds;
    VkDescriptorSet blur_drs_ds;
} ig_vk_surf_t;

typedef struct ig_vk {
    VkInstance            instance;
    VkPhysicalDevice      phys;
    char                  gpu_name[256];
    VkPhysicalDeviceType  gpu_type;
    VkDevice              device;
    uint32_t              queue_family;
    VkQueue               queue;
    VkCommandPool         cmd_pool;
    VkCommandBuffer       cmds[IG_VK_FRAMES_IN_FLIGHT];
    VkFence               fences[IG_VK_FRAMES_IN_FLIGHT];
    VkSemaphore           sem_avail[IG_VK_FRAMES_IN_FLIGHT];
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
    VkDescriptorPool      img_desc_pool;
    VkDescriptorSetLayout sdf_dsl;
    VkDescriptorSetLayout img_dsl;
    VkDescriptorSetLayout blur_dsl;
    VkDescriptorSetLayout shader_dsl;
    VkPipelineLayout      sdf_pl;
    VkPipelineLayout      vec_pl;
    VkPipelineLayout      blur_pl;
    VkPipelineLayout      shader_pl;
    VkShaderModule        shader_vs;
    VkDescriptorSet       shader_ds[IG_VK_FRAMES_IN_FLIGHT];
    ig_vk_shader_pair_ds_t shader_pair_ds[IG_VK_FRAMES_IN_FLIGHT][IG_VK_MAX_SHADER_DRAWS];
    uint64_t              frame_counter;
    VkBuffer              shader_ubo_buf[IG_VK_FRAMES_IN_FLIGHT];
    VkDeviceMemory        shader_ubo_mem[IG_VK_FRAMES_IN_FLIGHT];
    uint8_t              *shader_ubo_map[IG_VK_FRAMES_IN_FLIGHT];
    uint32_t              shader_ubo_stride;
    uint32_t              shader_draw_count;
    ig_vk_shader_entry_t shaders[IG_VK_MAX_SHADERS];
    uint32_t              shader_cache_count;
    VkPipeline            sdf_pipe;
    VkPipeline            vec_pipe;
    VkPipeline            blur_pipe;
    VkPipeline            drs_blit_pipe;
    VkPipeline            present_swap_pipe;
    VkPipeline            present_off_pipe;

    /* Per-frame host-visible mapped SSBO / VBO / IBO (CPU overlaps GPU across IG_VK_FRAMES_IN_FLIGHT) */
    VkBuffer              quad_buf[IG_VK_FRAMES_IN_FLIGHT];
    VkDeviceMemory        quad_mem[IG_VK_FRAMES_IN_FLIGHT];
    ig_gpu_quad_t       *quad_map[IG_VK_FRAMES_IN_FLIGHT];
    uint32_t              quad_count;

    VkBuffer              vec_vtx_buf[IG_VK_FRAMES_IN_FLIGHT];
    VkDeviceMemory        vec_vtx_mem[IG_VK_FRAMES_IN_FLIGHT];
    ig_vec_vtx_t        *vec_vtx_map[IG_VK_FRAMES_IN_FLIGHT];
    uint32_t              vec_vtx_count;

    VkBuffer              vec_idx_buf[IG_VK_FRAMES_IN_FLIGHT];
    VkDeviceMemory        vec_idx_mem[IG_VK_FRAMES_IN_FLIGHT];
    uint32_t             *vec_idx_map[IG_VK_FRAMES_IN_FLIGHT];
    uint32_t              vec_idx_count;

    ig_vk_op_t           ops[IG_VK_MAX_OPS];
    uint32_t              op_count;
    float                 cur_clip_radii[4];

    /* Glyph atlas R8 texture + staging buffer */
    VkImage               atlas_img;
    VkDeviceMemory        atlas_mem;
    VkImageView           atlas_view;
    VkSampler             linear_sampler;
    VkSampler             img_samplers[6]; /* 0:lin/cl, 1:lin/rep, 2:near/cl, 3:near/rep, 4:mip-lin/cl, 5:mip-lin/rep */
    VkBuffer              atlas_stage_buf;
    VkDeviceMemory        atlas_stage_mem;
    uint8_t              *atlas_stage_map;
    bool                  atlas_inited;
    ig_text_atlas_t     *text_atlas;

    /* Lazily allocated RGBA8 Color Emoji atlas texture + staging buffer (0 B VRAM until first color glyph!) */
    VkImage               color_atlas_img;
    VkDeviceMemory        color_atlas_mem;
    VkImageView           color_atlas_view;
    VkDescriptorSet       color_atlas_ds;
    VkBuffer              color_atlas_stage_buf;
    VkDeviceMemory        color_atlas_stage_mem;
    uint8_t              *color_atlas_stage_map;
    bool                  color_atlas_inited;

    /* 1x1 white fallback texture + dedicated upload command buffer + GPU image table */
    VkImage               white_img;
    VkDeviceMemory        white_mem;
    VkImageView           white_view;
    VkDescriptorSet       white_img_ds;
    VkCommandBuffer       upload_cmd;
    VkFence               upload_fence;
    ig_vk_image_t       *images;
    uint32_t              image_count;
    uint32_t              image_cap;

    /* Guarded zero-copy external memory & dual-source blend capabilities (safe on lavapipe/software GPUs) */
    bool                  has_dual_src_blend;
    bool                  has_ext_mem_fd;
    bool                  has_ext_mem_dmabuf;
    bool                  has_drm_modifier;
    PFN_vkGetMemoryFdPropertiesKHR pfn_get_mem_fd_props;

    /* Retained startup config & active DRM node for live mid-session VkDevice hot-swap */
    bool                  need_wayland_surface;
    bool                  prefer_1x_msaa;
    bool                  icd_narrowed;
    char                  app_name[64];
    bool                  has_drm_primary;
    int64_t               drm_primary_major;
    int64_t               drm_primary_minor;
    bool                  has_drm_render;
    int64_t               drm_render_major;
    int64_t               drm_render_minor;
} ig_vk_t;

/* Initialize Vulkan device with optional Wayland dmabuf DRM device preference & iGPU fallback */
bool           ig_vk_init_device(ig_vk_t *v, bool need_wayland_surface, const char *app_name);
bool           ig_vk_init_device_ex(ig_vk_t *v, bool need_wayland_surface, const char *app_name, bool prefer_1x_msaa);
bool           ig_vk_init_device_drm(ig_vk_t *v, bool need_wayland_surface, const char *app_name,
                                     bool prefer_1x_msaa, bool has_pref_drm_dev,
                                     int64_t pref_drm_major, int64_t pref_drm_minor);
ig_gpu_tier_t ig_vk_detect_gpu_tier(const ig_vk_t *v);
void           ig_vk_destroy(ig_vk_t *v);

/* Live mid-session VkDevice hot-swap & DRM physical device queries */
bool     ig_vk_matches_drm_dev(const ig_vk_t *v, int64_t drm_major, int64_t drm_minor);
bool     ig_vk_instance_has_drm_dev(const ig_vk_t *v, int64_t drm_major, int64_t drm_minor);
bool     ig_vk_can_migrate_to_drm_dev(const ig_vk_t *v, int64_t drm_major, int64_t drm_minor);
bool     ig_vk_drm_needs_instance_recreate(const ig_vk_t *v, int64_t drm_major, int64_t drm_minor);
uint32_t ig_vk_phys_device_count(const ig_vk_t *v);
bool     ig_vk_phys_device_drm_info(const ig_vk_t *v, uint32_t phys_idx,
                                    bool *out_has_primary, int64_t *out_primary_major, int64_t *out_primary_minor,
                                    bool *out_has_render,  int64_t *out_render_major,  int64_t *out_render_minor);
void     ig_vk_surf_release_device_resources(ig_vk_t *v, ig_vk_surf_t *s, bool keep_vk_surface);
bool     ig_vk_surf_recreate_after_hotswap(ig_vk_t *v, ig_vk_surf_t *s,
                                           struct wl_display *wl_dpy, struct wl_surface *wl_surf,
                                           uint32_t phys_w, uint32_t phys_h);
bool     ig_vk_migrate_to_drm_dev(ig_vk_t *v, int64_t drm_major, int64_t drm_minor,
                                  bool *out_recreated_instance);
bool     ig_vk_migrate_to_phys_index(ig_vk_t *v, uint32_t phys_idx);

/* Create/resize/destroy live Wayland or headless offscreen surface + Kawase blur targets */
bool ig_vk_surf_init_wayland(ig_vk_t *v, ig_vk_surf_t *s,
                              struct wl_display *wl_dpy, struct wl_surface *wl_surf,
                              uint32_t phys_w, uint32_t phys_h);
bool ig_vk_surf_init_wayland_ex(ig_vk_t *v, ig_vk_surf_t *s,
                                 struct wl_display *wl_dpy, struct wl_surface *wl_surf,
                                 uint32_t phys_w, uint32_t phys_h, bool transparent);
bool ig_vk_surf_init_headless(ig_vk_t *v, ig_vk_surf_t *s, uint32_t phys_w, uint32_t phys_h);
bool ig_vk_surf_init_headless_ex(ig_vk_t *v, ig_vk_surf_t *s,
                                  uint32_t phys_w, uint32_t phys_h, bool transparent);
bool ig_vk_surf_resize(ig_vk_t *v, ig_vk_surf_t *s, uint32_t phys_w, uint32_t phys_h);
void ig_vk_surf_destroy(ig_vk_t *v, ig_vk_surf_t *s);

void ig_vk_set_text_atlas(ig_vk_t *v, ig_text_atlas_t *atlas);

/* Direct-to-Metal GPU Image & Zero-Copy External Surface API */
bool ig_vk_image_create_rgba8(ig_vk_t *v, ig_image_t img, const uint8_t *pixels,
                               uint32_t w, uint32_t h, uint32_t flags);
bool ig_vk_image_update_rgba8(ig_vk_t *v, ig_image_t img, const uint8_t *pixels,
                               uint32_t w, uint32_t h);
bool ig_vk_image_create_external(ig_vk_t *v, ig_image_t img, const ig_external_image_desc_t *desc);
void ig_vk_image_destroy(ig_vk_t *v, ig_image_t img);

/* Render an ig_render_plan_t onto `surf` (live swapchain OR headless offscreen PNG/RGBA8) */
bool ig_vk_render_plan(ig_vk_t *v, ig_vk_surf_t *surf, const ig_render_plan_t *plan,
                        float dpi_scale, bool is_dark, float time_sec,
                        const float clear_srgb[4],
                        const char *headless_png_out,
                        uint8_t *out_rgba8_or_null);

/* PNG write helper (straight RGBA8 buffer -> PNG file) */
bool ig_vk_write_png(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_VK_H */
