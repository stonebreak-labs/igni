#ifndef IGNI_FLAGSHIP_SITE_NAV_META_H
#define IGNI_FLAGSHIP_SITE_NAV_META_H

#include <stdint.h>
#include <string.h>

/* Lightweight slug & title metadata shared between the main shell (Command Palette,
 * URL/title sync, Workbench reload preservation) and lazy route chunks without pulling
 * ~500 KB of full docs/components/examples prose & snippets into the initial Home WASM.
 */

#define SITE_NAV_COUNT         7u
#define SITE_COMP_COUNT        18u
#define SITE_COMP_CATALOG_MAX  66u
#define SITE_EX_COUNT          2u
#define SITE_DOC_COUNT         21u
#define SITE_STUDIO_FILE_COUNT 5u

typedef struct {
    const char *slug;
    const char *title;
    const char *short_label;
} site_slug_meta_t;

static const site_slug_meta_t k_site_doc_meta[SITE_DOC_COUNT] = {
    { "quick-start",   "Quick Start & Your First App",                 "Quick Start"   },
    { "short-syntax",  "Declarative C11 & <igni/short.h>",             "Short Syntax"  },
    { "mental-model",  "Mental Model: Mount Once, Never Diff",         "Mental Model"  },
    { "architecture",  "Nodes, Handles & Scopes",                      "Architecture"  },
    { "signals",       "Signals, Memos & Effects",                     "Signals"       },
    { "control-flow",  "Conditional Views, Lists & Virtualization",    "Control Flow"  },
    { "state-management", "State Management & Server Sync",                     "State Mgmt"    },
    { "layout",        "Layout, Flexbox, Grid & rem",                  "Layout"        },
    { "rendering",     "Themes, Surfaces & Custom GPU Shaders",        "Rendering"     },
    { "text-engine",   "Text, Forms & Code Editing",                   "Text Engine"   },
    { "components",    "Components, Events & Overlays",                "Components"    },
    { "routing",       "Routing, History & WASM Code-Splitting",       "Routing"       },
    { "wcag",          "Accessibility & Mechanical Auditing",          "WCAG"          },
    { "backends",      "Builds, Linking & WebAssembly",                "Backends"      },
    { "igni-cli",      "The igni CLI, Workbench & Agent Workflow",     "igni CLI"      },
    { "async-data",    "Async Data & Networking",                      "Async Data"    },
    { "platform-apis",     "GPU Images, Temporal & OS Plumbing",                 "Platform APIs"     },
    { "canvas-motion",     "2D Canvas, Custom Vectors & Motion",                 "Canvas & Motion"   },
    { "native-ux-craft",   "Crafting Tactile Native Interfaces",                 "Native UX Craft"   },
    { "custom-components", "Authoring Custom Components & C11 Widget Libraries", "Custom Components" },
    { "api",               "C11 API Reference",                                  "API Reference"     },
};

static const site_slug_meta_t k_site_comp_meta[SITE_COMP_COUNT] = {
    { "overview",          "Component Wiki",                               "Overview"                  },
    { "buttons",           "Buttons, Icon Buttons & Badges",               "Buttons & Badges"          },
    { "selection",         "Selection Controls",                           "Selection Controls"        },
    { "sliders",           "Sliders & Progress Meters",                    "Sliders & Progress"        },
    { "text-inputs",       "Text Inputs & Code Editor",                    "Text & Code Editor"        },
    { "prose",             "Prose, Arched Text & Editorial Typography",    "Prose & ArcText"           },
    { "textarea",          "TextArea (Soft-Wrapping Multi-Line Input)",    "TextArea"                  },
    { "layout-nav",        "Layout & Navigation",                          "Layout & Nav"              },
    { "data-views",        "Tables, Trees & Reorderable Lists",            "Tables & Trees"            },
    { "overlays-nav",      "Overlays & Universal Navigation",              "Overlays & Nav"            },
    { "shader-canvas",     "Shader Canvas",                                "Shader Canvas"             },
    { "shader-playground", "Shader Playground",                            "Shader Playground"         },
    { "data-async",        "DataGrid & Loading States",                    "DataGrid & Loading States" },
    { "forms-pickers",     "Forms & Pickers",                              "Forms & Pickers"           },
    { "desktop-media",     "Media, Chrome & Charts",                       "Media, Chrome & Charts"    },
    { "ai-chat",           "AI & Agent",                                   "AI & Agent"                },
    { "lists-collections", "List Items, Inline Edit & 2D Virtual Grid",    "Lists & 2D Card Grid"      },
    { "canvas-2d",         "Canvas2D Painter & Pan/Zoom Viewport",         "2D Canvas"                 },
};

static const site_slug_meta_t k_site_ex_meta[SITE_EX_COUNT] = {
    { "topology",      "Hardware Topology",                            "Hardware Topology" },
    { "music-player",  "Music Player",                                 "Music Player"      },
};

static inline uint32_t site_find_doc_slug(const char *slug) {
    if (!slug || !slug[0]) return 0u;
    const char *eff = slug;
    if (strcmp(slug, "reactivity") == 0)             eff = "signals";
    else if (strcmp(slug, "accessibility") == 0)     eff = "wcag";
    else if (strcmp(slug, "backends-devtools") == 0) eff = "backends";
    else if (strcmp(slug, "state") == 0 ||
             strcmp(slug, "state_management") == 0 ||
             strcmp(slug, "store") == 0 ||
             strcmp(slug, "list-store") == 0 ||
             strcmp(slug, "reconcile") == 0)          eff = "state-management";
    else if (strcmp(slug, "native_ux_craft") == 0 ||
             strcmp(slug, "native-ux") == 0 ||
             strcmp(slug, "ux-craft") == 0)          eff = "native-ux-craft";
    else if (strcmp(slug, "custom_components") == 0 ||
             strcmp(slug, "custom-component") == 0 ||
             strcmp(slug, "slotted-containers") == 0) eff = "custom-components";
    for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
        if (strcmp(k_site_doc_meta[i].slug, eff) == 0) return i;
    }
    return 0u;
}

static inline uint32_t site_find_comp_slug(const char *slug) {
    if (!slug || !slug[0]) return 0u;
    const char *eff = slug;
    if (strcmp(slug, "overlays") == 0)        eff = "overlays-nav";
    else if (strcmp(slug, "datagrid") == 0)   eff = "data-async";
    else if (strcmp(slug, "forms") == 0)      eff = "forms-pickers";
    else if (strcmp(slug, "media") == 0 || strcmp(slug, "charts") == 0) eff = "desktop-media";
    else if (strcmp(slug, "ai") == 0 || strcmp(slug, "agent") == 0 || strcmp(slug, "chat") == 0) eff = "ai-chat";
    else if (strcmp(slug, "vgrid") == 0 || strcmp(slug, "list-item") == 0 || strcmp(slug, "inline-edit") == 0) eff = "lists-collections";
    else if (strcmp(slug, "canvas") == 0) eff = "canvas-2d";
    else if (strcmp(slug, "arc-text") == 0 || strcmp(slug, "arctext") == 0 || strcmp(slug, "typography") == 0) eff = "prose";
    for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {
        if (strcmp(k_site_comp_meta[i].slug, eff) == 0) return i;
    }
    return 0u;
}

static inline uint32_t site_find_ex_slug(const char *slug) {
    if (!slug || !slug[0]) return 0u;
    for (uint32_t i = 0u; i < SITE_EX_COUNT; i++) {
        if (strcmp(k_site_ex_meta[i].slug, slug) == 0) return i;
    }
    return 0u;
}

#endif /* IGNI_FLAGSHIP_SITE_NAV_META_H */
