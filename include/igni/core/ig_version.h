#ifndef IGNI_VERSION_H
#define IGNI_VERSION_H

/* Single source of truth for the Igni release version.
 * Makefile, libigni, igni CLI, examples, tests, and the WASM host
 * all derive their version automatically from these three integers. */
#define IGNI_VERSION_MAJOR 0
#define IGNI_VERSION_MINOR 4
#define IGNI_VERSION_PATCH 1

#define IG_VER_STR_(x) #x
#define IG_VER_STR(x)  IG_VER_STR_(x)

#define IGNI_VERSION_STRING \
    IG_VER_STR(IGNI_VERSION_MAJOR) "." \
    IG_VER_STR(IGNI_VERSION_MINOR) "." \
    IG_VER_STR(IGNI_VERSION_PATCH)

#define IGNI_VERSION_TAG "v" IGNI_VERSION_STRING

#endif /* IGNI_VERSION_H */
