#ifndef IGNITE_UI_VK_IMAGE_CACHE_H
#define IGNITE_UI_VK_IMAGE_CACHE_H

#include "../../core/iui_draw.h"

#include <pthread.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Generic Async LRU Image Texture Cache for libigniteui Vulkan backend.
 *
 * - 32 fixed 256x256 premultiplied RGBA8 tiles packed into a 2048x1024 atlas
 *   (8 MiB iGPU VRAM, 1px edge-clamped gutter per tile).
 * - Decodes PNG, JPEG, and WebP on a background worker thread.
 * - Built-in loader handles local paths and file:// URIs. Applications can
 *   plug in a custom iui_asset_loader_fn (e.g. HTTP proxy, zip bundle, DB)
 *   so libigniteui stays strictly free of networking/protocol code.
 * - Computes dominant/vivid colors via core/iui_color.h on decode.
 */

#define IUI_IMG_TILE_SIZE  256u
#define IUI_IMG_TILE_INNER 254u
#define IUI_IMG_COLS       8u
#define IUI_IMG_ROWS       4u
#define IUI_IMG_MAX_SLOTS  (IUI_IMG_COLS * IUI_IMG_ROWS) /* 32 */
#define IUI_IMG_ATLAS_W    (IUI_IMG_COLS * IUI_IMG_TILE_SIZE) /* 2048 */
#define IUI_IMG_ATLAS_H    (IUI_IMG_ROWS * IUI_IMG_TILE_SIZE) /* 1024 */
#define IUI_IMG_QUEUE_CAP  64u

/*
 * App-supplied asset byte loader (called on the cache worker thread).
 * Must return a malloc()-allocated buffer with *out_len set, or NULL on error.
 */
typedef uint8_t *(*iui_asset_loader_fn)(const char *uri, size_t *out_len, void *ud);

typedef struct {
    int  slot_idx;
    char source[512];
} iui_image_job_t;

typedef struct iui_image_cache {
    iui_image_slot_t    slots[IUI_IMG_MAX_SLOTS];
    uint64_t            lru_clock;

    iui_asset_loader_fn loader_fn;
    void               *loader_ud;

    pthread_mutex_t     mu;
    pthread_cond_t      cv;
    pthread_t           worker;
    bool                worker_started;
    bool                stopping;

    iui_image_job_t     queue[IUI_IMG_QUEUE_CAP];
    uint32_t            q_head;
    uint32_t            q_tail;
    uint32_t            q_count;

    int                 wake_pipe[2];
} iui_image_cache_t;

bool iui_image_cache_init(iui_image_cache_t *c);
void iui_image_cache_destroy(iui_image_cache_t *c);

/* Attach an optional custom URI loader (e.g. app-owned HTTP proxy fetcher) */
void iui_image_cache_set_loader(iui_image_cache_t *c, iui_asset_loader_fn fn, void *ud);

/* Pollable wakeup fd (returns -1 if not initialized). Call drain() when readable. */
int  iui_image_cache_wake_fd(const iui_image_cache_t *c);
void iui_image_cache_drain_wake(iui_image_cache_t *c);

/* Non-blocking lookup/enqueue; returns slot if READY, else queues async decode */
const iui_image_slot_t *iui_image_cache_get(iui_image_cache_t *c, const char *source);

/* Synchronous decode helper (for headless screenshots & unit tests) */
const iui_image_slot_t *iui_image_cache_load_sync(iui_image_cache_t *c, const char *source);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_VK_IMAGE_CACHE_H */
