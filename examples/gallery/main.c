#include "gallery_app.h"

int main(int argc, char **argv) {
    iui_app_desc_t desc;
    ignite_gallery_make_desc(&desc);
    return iui_app_run(&desc, argc, argv);
}
