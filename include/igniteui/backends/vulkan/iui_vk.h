#ifndef IGNITE_UI_VK_H
#define IGNITE_UI_VK_H

#ifndef VK_USE_PLATFORM_WAYLAND_KHR
#define VK_USE_PLATFORM_WAYLAND_KHR
#endif

#include "../../core/iui_draw.h"
#include "iui_icon_atlas.h"
#include "iui_image_cache.h"
#include "iui_text_atlas.h"

#include <vulkan/vulkan.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IUI_VK_MAX_QUADS       8192u
#define IUI_VK_MAX_FLOW_CURVES 512u
#define IUI_VK_MAX_SWAP_IMAGES 4u
#define IUI_VK_IMG_MIP_LEVELS  5u /* 256 -> 128 -> 64 -> 32 -> 16 per tile */

typedef struct {
    VkSurfaceKHR   surface;
    VkSwapchainKHR swapchain;
    uint32_t       width;
    uint32_t       height;
    uint32_t       swap_count;
    VkImage        swap_images[IUI_VK_MAX_SWAP_IMAGES];
    VkImageView    swap_views[IUI_VK_MAX_SWAP_IMAGES];
    VkFramebuffer  swap_fbs[IUI_VK_MAX_SWAP_IMAGES];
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
    VkCommandBuffer       cmd;
    VkFence               fence;
    bool                  fence_pending;
    VkSemaphore           sem_avail;
    VkSemaphore           sem_done;

    /* Swapchain (live Wayland) or Offscreen target (headless) */
    bool                  headless;
    VkSurfaceKHR          surface;
    VkSwapchainKHR        swapchain;
    VkFormat              color_fmt;
    uint32_t              width;
    uint32_t              height;
    uint32_t              swap_count;
    VkImage               swap_images[IUI_VK_MAX_SWAP_IMAGES];
    VkImageView           swap_views[IUI_VK_MAX_SWAP_IMAGES];
    VkFramebuffer         swap_fbs[IUI_VK_MAX_SWAP_IMAGES];

    VkImage               off_img;
    VkDeviceMemory        off_mem;
    VkImageView           off_view;
    VkFramebuffer         off_fb;
    VkBuffer              readback_buf;
    VkDeviceMemory        readback_mem;

    VkRenderPass          render_pass;
    VkDescriptorPool      desc_pool;
    VkDescriptorSetLayout quad_dsl;
    VkDescriptorSetLayout curve_dsl;
    VkDescriptorSet       quad_ds;
    VkDescriptorSet       curve_ds;
    VkPipelineLayout      quad_pl;
    VkPipelineLayout      curve_pl;
    VkPipeline            quad_pipe;
    VkPipeline            curve_pipe;

    /* Static mapped SSBOs */
    VkBuffer              quad_buf;
    VkDeviceMemory        quad_mem;
    iui_quad_t           *quad_map;
    uint32_t              bg_quad_count;
    uint32_t              fg_quad_start;
    uint32_t              fg_quad_count;
    uint32_t              top_quad_start;
    uint32_t              top_quad_count;
    bool                  in_top_layer;

    VkBuffer              curve_buf;
    VkDeviceMemory        curve_mem;
    iui_flow_curve_t     *curve_map;
    uint32_t              bg_curve_count;
    uint32_t              fg_curve_start;
    uint32_t              fg_curve_count;

    /* Glyph atlas R8 texture + staging buffer */
    VkImage               atlas_img;
    VkDeviceMemory        atlas_mem;
    VkImageView           atlas_view;
    VkSampler             atlas_sampler;
    VkBuffer              atlas_stage_buf;
    VkDeviceMemory        atlas_stage_mem;
    uint8_t              *atlas_stage_map;
    bool                  atlas_inited;
    iui_text_atlas_t     *text_atlas;

    /* RGBA8 icon atlas texture + staging buffer */
    VkImage               icon_img;
    VkDeviceMemory        icon_mem;
    VkImageView           icon_view;
    VkSampler             icon_sampler;
    VkBuffer              icon_stage_buf;
    VkDeviceMemory        icon_stage_mem;
    uint8_t              *icon_stage_map;
    bool                  icon_inited;
    iui_icon_atlas_t     *icon_atlas;

    /* Lazy-allocated 2048x1024 premultiplied RGBA8 image LRU atlas */
    VkImage               art_img;
    VkDeviceMemory        art_mem;
    VkImageView           art_view;
    VkSampler             art_sampler;
    VkBuffer              art_stage_buf;
    VkDeviceMemory        art_stage_mem;
    uint8_t              *art_stage_map;
    bool                  art_inited;
    bool                  art_gpu_allocated;
    iui_image_cache_t    *image_cache;
} iui_vk_t;

bool iui_vk_init_ex(iui_vk_t *v, struct wl_display *wl_dpy, struct wl_surface *wl_surf,
                    bool headless, uint32_t w, uint32_t h, const char *app_name);
bool iui_vk_init(iui_vk_t *v, struct wl_display *wl_dpy, struct wl_surface *wl_surf,
                 bool headless, uint32_t w, uint32_t h);
bool iui_vk_init_device(iui_vk_t *v, struct wl_display *wl_dpy, const char *app_name);
void iui_vk_destroy(iui_vk_t *v);

bool iui_vk_create_targets(iui_vk_t *v, uint32_t w, uint32_t h);
bool iui_vk_rebind_surface(iui_vk_t *v, struct wl_display *wl_dpy,
                           struct wl_surface *wl_surf, uint32_t w, uint32_t h);

bool iui_vk_surf_init(iui_vk_t *v, iui_vk_surf_t *s,
                      struct wl_display *wl_dpy, struct wl_surface *wl_surf,
                      uint32_t w, uint32_t h);
bool iui_vk_surf_resize(iui_vk_t *v, iui_vk_surf_t *s, uint32_t w, uint32_t h);
void iui_vk_surf_destroy(iui_vk_t *v, iui_vk_surf_t *s);

void iui_vk_set_text_atlas(iui_vk_t *v, iui_text_atlas_t *atlas);
void iui_vk_set_icon_atlas(iui_vk_t *v, iui_icon_atlas_t *icons);
bool iui_vk_set_image_cache(iui_vk_t *v, iui_image_cache_t *cache);

void iui_vk_begin_batch(iui_vk_t *v);
void iui_vk_begin_top_layer(iui_vk_t *v);
void iui_vk_push_quad(iui_vk_t *v, bool fg, const iui_quad_t *q);
void iui_vk_push_curve(iui_vk_t *v, bool fg, const iui_flow_curve_t *c);

/* Portable iui_renderer_t bridge targeting this Vulkan instance + bound text atlas */
iui_renderer_t iui_vk_renderer(iui_vk_t *v, iui_text_atlas_t *atlas, uint32_t w, uint32_t h);

bool iui_vk_render(iui_vk_t *v, iui_text_atlas_t *atlas, float scale, float time_sec,
                   const float clear_rgba[4], const char *headless_png_out);
bool iui_vk_render_surf(iui_vk_t *v, iui_vk_surf_t *surf,
                        iui_text_atlas_t *atlas, float scale, float time_sec,
                        const float clear_rgba[4]);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_VK_H */
