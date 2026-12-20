#include "gallery_app.h"
#include <igniteui/backends/wasm/iui_wasm.h>

void iui_wasm_app_entry(void) {
    iui_wasm_register_app(ignite_gallery_make_desc);
}
