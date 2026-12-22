#ifndef IGNITE_UI_VERSION_H
#define IGNITE_UI_VERSION_H

/* Single source of truth for the Ignite UI release version.
 * Makefile, libigniteui, igni CLI, examples, tests, and the WASM host
 * all derive their version automatically from these three integers. */
#define IGNITE_UI_VERSION_MAJOR 0
#define IGNITE_UI_VERSION_MINOR 1
#define IGNITE_UI_VERSION_PATCH 2

#define IUI_VER_STR_(x) #x
#define IUI_VER_STR(x)  IUI_VER_STR_(x)

#define IGNITE_UI_VERSION_STRING \
    IUI_VER_STR(IGNITE_UI_VERSION_MAJOR) "." \
    IUI_VER_STR(IGNITE_UI_VERSION_MINOR) "." \
    IUI_VER_STR(IGNITE_UI_VERSION_PATCH)

#define IGNITE_UI_VERSION_TAG "v" IGNITE_UI_VERSION_STRING

#endif /* IGNITE_UI_VERSION_H */
