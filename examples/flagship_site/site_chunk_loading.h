#ifndef IGNI_FLAGSHIP_SITE_CHUNK_LOADING_H
#define IGNI_FLAGSHIP_SITE_CHUNK_LOADING_H

#include <igni/igni.h>

/* Shared zero-overflow loading fallback view mounted by IG_ROUTER while a cold
 * lazy WebAssembly route chunk downloads and instantiates. Audited natively in
 * tests/test_m4_site.c via ig_audit_window() across narrow & desktop viewports.
 */
static inline void site_mount_chunk_loading(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    IG_MOUNT(ctx, parent) {
        IG_COL(&(const ig_col_t){
            .fill = true, .align_x = IG_CENTER, .align_y = IG_CENTER,
            .pad = ig_pad_rem(1.25f), .gap = ig_rem(0.50f),
            .role = IG_A11Y_ROLE_REGION, .a11y_label = "Loading route module"
        }) {
            IG_BOX(&(const ig_box_t){
                .dir = IG_DIR_COL, .w = ig_pct(100.0f), .max_w = ig_rem(26.0f),
                .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.55f),
                .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.75f,
                .elev = IG_ELEV_1, .inner_rim = 0.14f,
            }) {
                IG_TEXT("Loading route module...", &(const ig_text_t){
                    .role = IG_TYPE_SMALL, .weight = IG_WEIGHT_SEMIBOLD,
                    .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .non_selectable = true
                });
                IG_SKELETON(&(const ig_skeleton_t){
                    .kind = IG_SKELETON_RECT, .w = ig_pct(100.0f), .h = ig_rem(3.5f), .radius_rem = 0.45f,
                });
                IG_SKELETON(&(const ig_skeleton_t){
                    .kind = IG_SKELETON_TEXT, .lines = 2u,
                });
            }
        }
    }
}

#endif /* IGNI_FLAGSHIP_SITE_CHUNK_LOADING_H */
