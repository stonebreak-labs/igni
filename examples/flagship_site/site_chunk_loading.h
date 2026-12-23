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
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .fill = true, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .pad = ig_pad_rem(1.25f), .gap = ig_rem(0.50f) },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Loading route module",
        }) {
            IG_CARD(&(ig_card_t){
                .title = "Loading route chunk...",
                .elev  = IG_ELEV_1,
                .max_w = ig_rem(22.0f),
            }) {
                IG_TEXT("Instantiating shared-memory WebAssembly module...", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true, .non_selectable = true,
                });
            }
        }
    }
}

#endif /* IGNI_FLAGSHIP_SITE_CHUNK_LOADING_H */
