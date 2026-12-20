#ifndef IGNITE_UI_VK_ICON_ATLAS_H
#define IGNITE_UI_VK_ICON_ATLAS_H

#include "../../core/iui_draw.h"

#ifdef __cplusplus
extern "C" {
#endif

#define IUI_ICON_ATLAS_W   256
#define IUI_ICON_ATLAS_H   256
#define IUI_ICON_MAX_SLOTS 16

typedef struct iui_icon_atlas {
    uint8_t        *pixels; /* IUI_ICON_ATLAS_W * IUI_ICON_ATLAS_H * 4 premul RGBA8 */
    int             pen_x;
    int             pen_y;
    int             row_h;
    bool            dirty;
    iui_icon_slot_t slots[IUI_ICON_MAX_SLOTS];
    int             slot_count;
} iui_icon_atlas_t;

bool iui_icon_atlas_init(iui_icon_atlas_t *a);
void iui_icon_atlas_destroy(iui_icon_atlas_t *a);
void iui_icon_atlas_clear(iui_icon_atlas_t *a);

const iui_icon_slot_t *iui_icon_atlas_find(const iui_icon_atlas_t *a, const char *key);
const iui_icon_slot_t *iui_icon_atlas_load_png(iui_icon_atlas_t *a,
                                               const char *key,
                                               const char *png_path);
const iui_icon_slot_t *iui_icon_atlas_load_svg_cached(iui_icon_atlas_t *a,
                                                      const char *key,
                                                      const char *svg_path,
                                                      const char *cache_png,
                                                      int px_size);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_VK_ICON_ATLAS_H */
