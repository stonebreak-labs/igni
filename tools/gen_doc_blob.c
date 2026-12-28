/*
 * tools/gen_doc_blob.c — Pure ISO C11 Build-Time DEFLATE Docs Blob Packer
 *
 * Compiles directly against examples/flagship_site/site_{docs,components,api}_data.h
 * (single source of truth), packs every guide, 65-component wiki page/catalog/prop table,
 * 5 production app blueprints, and auto-generated C11 API symbols into ONE flat offset-indexed POD binary blob,
 * compresses it with a self-contained pure-C11 RFC 1951 DEFLATE encoder (LZ77 + Dynamic
 * Huffman, zero external host deps such as zlib), roundtrip-verifies via
 * ig_minipng_inflate_raw(), and emits build/igni_doc_blob_z.h.
 *
 * Usage:
 *   ./bin/gen_doc_blob <out_header.h>
 */
#include "ig_doc_blob.h"
#include "ig_deflate.h"
#include "ig_minipng.h"
#include <igni/core/ig_version.h>
#include "../examples/flagship_site/site_benchmarks_data.h"
#include "igni_init_templates.h"
#include "igni_cli_catalog.h"
#include "igni_blueprints.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Minimal data-only types so site_*_data.h compile cleanly standalone */
#include <igni/core/ig_types.h>
#include <igni/core/ig_vector.h>

#define IGNI_FLAGSHIP_SITE_STATE_H
#include "../examples/flagship_site/site_nav_meta.h"
/* gen_doc_blob packs g_site_docs only (not flagship-only g_site_doc_guides / g_studio_files) */
#undef SITE_NAV_COUNT

typedef struct {
    const char *name;
    const char *type;
    const char *def_val;
    const char *desc;
} site_comp_prop_t;

typedef struct {
    const char *name;
    const char *category;
    uint32_t    page_idx;
    const char *badge;
    const char *summary;
    ig_icon_t  icon;
} site_comp_catalog_item_t;

typedef struct {
    const char             *slug;
    const char             *category;
    const char             *title;
    const char             *short_label;
    const char             *subtitle;
    const char             *badge;
    const char             *overview;
    const char             *code_title;
    const char             *code_snippet;
    const char             *kb_contract;
    const char             *wcag_contract;
    const site_comp_prop_t *props;
    uint32_t                prop_count;
} site_comp_page_t;

typedef struct {
    const char *slug;
    const char *section;
    const char *title;
    const char *subtitle;
    const char *badge;
    const char *lead;
    const char *body_a;
    const char *heading_b;
    const char *body_b;
    const char *code_title;
    const char *code_snippet;
    const char *demo_title;
    const char *demo_caption;
} site_doc_page_t;

#include "../examples/flagship_site/site_docs_data.h"
#include "../examples/flagship_site/site_api_data.h"
#include "../examples/flagship_site/site_components_data.h"

/* Supplemental terminal-only docs (also override matching handbook slugs like "backends") */
static const site_doc_page_t k_extra_docs[3] = {
    {
        .slug         = "workbench",
        .section      = "Quality & Tooling",
        .title        = "Workbench-First Live Co-Development (igni workbench)",
        .subtitle     = "Sub-2ms route-preserving .so hot-reload studio with Breakpoint/Zoom/Theme switches, Element Inspector, Figma-style Inline Review Comments, and Native A/B Review.",
        .badge        = "Studio",
        .lead         = "Start UI layout and polish inside `igni workbench`. Humans and agents share the live canvas over `--ctl-sock` with `< 2 ms` `.so` hot-reloads, recursive `--watch`, `--detach --json`, 5 `<igni/short.h>` blueprints, and A/B Review (`ig_ab_register()`).",
        .body_a       = "Toggle Breakpoints (`Full`/`XS`..`LG`), Zoom, Dark/Light themes, Inspector (`Ctrl+Shift+I`), and Review Pins (`Ctrl+Shift+C`). Universal Portal-Root Containment clamps every overlay cleanly inside the preview stage.",
        .heading_b    = "Detached Live Studio & Single-Call Diagnostics",
        .body_b       = "Scaffold apps with `igni init my-app --blueprint <name>`, spawn `igni workbench <app> --detach --json`, inspect layout/popouts/audit in one call via `igni ctl diagnose`, and resolve review pins live.",
        .code_title   = "workbench_loop.sh",
        .code_snippet =
            "# 1. Launch detached live Workbench (builds synchronously, waits for ctl ready, prints JSON pid/sock)\n"
            "igni workbench my-app --detach --json\n"
            "\n"
            "# 2. Read pins, hot-reload edits (< 2 ms), audit, resolve & stop cleanly\n"
            "igni ctl --sock /tmp/igni-workbench.sock comments --open\n"
            "igni ctl --sock /tmp/igni-workbench.sock reload\n"
            "igni ctl --sock /tmp/igni-workbench.sock assert-audit\n"
            "igni ctl --sock /tmp/igni-workbench.sock comment-resolve 1 \"Fixed & verified.\"\n"
            "igni ctl --sock /tmp/igni-workbench.sock quit",
        .demo_title   = "Workbench Studio",
        .demo_caption = "Live .so hot-reload studio with universal portal-root containment.",
    },
    {
        .slug         = "testing",
        .section      = "Quality & Tooling",
        .title        = "Zero-Browser Pure-C11 Verification & Testing",
        .subtitle     = "One-command igni check (live-tick, chaos/menu/reopen/jitter gates, --ref visual diffs, shader contrast), strict igni lint, multi-DPI/WASM igni verify, igni ctl, and igni doctor.",
        .badge        = "Testing",
        .lead         = "Every test, layout and WCAG matrix, live-tick motion check, async chaos/menu/reopen/shader-jitter check, visual reference diff, touch gesture, and Native-vs-Browser WASM parity check runs inside one compiled pure-C11 binary (`bin/igni`, plus static `bin/musl/igni`) with zero Node and zero Python.",
        .body_a       = "Never write in-app `if (demo_mode)` branches that bypass real async/socket framing. Route both live daemons and headless tests through one `ig_channel_t` boundary (`ig_channel_posix_connect_or_replay` / `ig_channel_attach_replay_mem` + `ig_chaos_cfg_t`). `igni check <app> --stress-text --screenshots-dir /tmp/chk --json` chains fast `-O0` builds, `igni lint --strict-hygiene` (walking 2+ helper call hops for reactive-slot remounts, demo-mode bypasses, un-debounced `on_change` RPCs, and shader `SH011` phase jumps), hostile text wrapping, live-tick click stability, menu trigger-toggle & double-click idempotency, reopen toast-replay, 8-frame 30 Hz shader temporal-jitter bounds, rendered-pixel contrast sampling, opened-overlay exploration, repeatable `--app-arg` and `--size`, and `--ref` three-column `[Reference | Current | Diff Heatmap]` contact-sheet stitching.",
        .heading_b    = "One-Shot Mechanical Safety Net & Toolchain Health",
        .body_b       = "Run `igni check` around your detached `igni workbench` session (passing `--ref` whenever `refs/` holds baseline captures) and run `igni doctor --wasm ./site --json` to verify your local C11, Vulkan, Wayland, and WebAssembly toolchains alongside your app's mobile web shell and lazy WASM chunk contracts.",
        .code_title   = "verify_loop.sh",
        .code_snippet =
            "# 1. One-shot check: build + strict lint + stress-text + live-tick stability + contact sheet\n"
            "igni check my-app --stress-text --screenshots-dir /tmp/chk --json\n"
            "\n"
            "# 1b. Multi-mode binary or custom popout dimensions (--app-arg is repeatable, up to 16)\n"
            "igni check ./bin/my-app --app-arg --library --size 420x560 --screenshots-dir /tmp/pop --json\n"
            "\n"
            "# 2. Optional 3-column [Reference | Current | Diff Heatmap] visual diff\n"
            "igni check my-app --ref ./refs/baseline.png --screenshots-dir /tmp/diff --json\n"
            "\n"
            "# 3. Multi-DPI & Native-vs-Browser WASM parity\n"
            "igni verify --bin ./build/my-app --wasm ./site --browser all --require-webgpu --json\n"
            "\n"
            "# 4. Local toolchain & consumer web-shell / WASM chunk health check\n"
            "igni doctor --wasm ./site --json",
        .demo_title   = "Pure-C11 Verification",
        .demo_caption = "Zero-browser automated mechanical gates.",
    },
    {
        .slug         = "backends",
        .section      = "Quality & Tooling",
        .title        = "Native Linux, WebAssembly & Thin-Host Core-First Law",
        .subtitle     = "Pluggable ig_backend_vtable_t, live Wayland main_device GPU hot-swap, vblank pacing, fit_content_h/w popouts, ig_channel_posix.h, zwp_text_input_v3 IME, Color Emoji, ig_gesture.h, and Thin-Host parity.",
        .badge        = "Ch. 13",
        .lead         = "Igni keeps its entire core engine in pure ISO C11 with zero OS or GPU headers. Under the Thin-Host / Core-First Law, platform hosts (`wayland`, `wasm`, `site/igni_host.js`) ONLY forward raw OS events (`ig_input_pointer_*`, `ig_input_pointer_cancel`, `ig_input_touch_*`, `ig_input_wheel_v120`, `ig_input_key_ex`, `ig_input_text`, `ig_input_ime_delete_surrounding`) and execute pre-computed render plans — while gesture recognizers (`ig_gesture.h`), `ig_channel_t` wire framing, `IG_KEY_CHAR`, `ev->click_count`, and touch physics live once in pure C11 core.",
        .body_a       = "Every backend enforces Physical-Pixel Text Parity (`phys_px = max(8, round(logical_px * scale))`), spacing-locked 4-phase vertical-hinted CIE L* typography with automatic per-monitor Wayland 3x LCD RGB/BGR subpixel (`dualSrcBlend`) and OLED 0-LSB grayscale (`ig_theme_set_subpixel_policy`), multi-font script fallback & RGBA8 Color Emoji compositing, editorial typography (`IG_ALIGN_BASELINE`, `.tabular_nums`, `.letter_spacing_em`, `.weight`, `IG_ARC_TEXT`), and native Wayland `zwp_text_input_v3` IME with live caret-rect anchoring (`ig_win_focused_ime_rect`). Native Linux also keeps `zwp_linux_dmabuf_feedback_v1` open across the session to hot-swap `VkDevice`, pipelines, glyph atlases, CPU-shadowed `ig_image_t` textures, and swapchains on mid-session `main_device` GPU changes with zero lost UI state — alongside vblank-locked `wl_surface.frame` pacing, `fit_content_h`/`fit_content_w` auto-sizing popouts, opt-in `include/igni/backends/ig_channel_posix.h` (`ig_channel_posix_connect_or_replay`), and `include/igni/backends/ig_asset_load.h`.",
        .heading_b    = "Build & Verify Across Native, Fractional DPI & WASM",
        .body_b       = "Compile one pure `.c` app to native Linux Wayland+Vulkan and freestanding `wasm32` (WebGPU + WebGL2), verify touch scrolling, fractional DPI, and Web-Shell hygiene natively, and optionally gate Native-vs-Browser geometry & pixel parity with `igni verify --wasm <site_dir>` (pure C11 CDP/BiDi, zero Node/Python).",
        .code_title   = "deploy/build_and_verify_backends.sh",
        .code_snippet =
            "# 1. Linux native build against installed Igni SDK\n"
            "cc -std=c11 -O2 main.c $(pkg-config --static --cflags --libs igni) -o my_app\n"
            "\n"
            "# 2. Freestanding WebAssembly build (Clang + wasm-ld, zero Emscripten/Node)\n"
            "igni build my-app --wasm --release --out site/my_app.wasm\n"
            "\n"
            "# 3. Verify fractional DPI parity, Native-vs-Browser WASM parity, touch & drift\n"
            "igni verify --bin ./build/my-app --view \"home:\" \\\n"
            "  --viewports 310x620,1280x760 --dpi 1.0,1.25,1.5 --fonts 14 --themes dark,light\n"
            "igni verify --bin ./build/my-app --wasm ./site\n"
            "igni ctl run --bin ./build/my-app --size 390x844 \\\n"
            "  --cmd 'touch-swipe 195 620 195 220 10 16; assert-audit'\n"
            "igni doctor --wasm ./site --json   # verifies web-shell hygiene & WASM chunk contracts",
        .demo_title   = "Targets & Thin-Host Contract",
        .demo_caption = "Pure-C11 core isolation across Linux Wayland+Vulkan and freestanding WASM.",
    },
};

#define EXTRA_DOC_COUNT ((uint32_t)(sizeof(k_extra_docs) / sizeof(k_extra_docs[0])))

/* ==================== Domain-Grouped & Suffix-Deduplicated String Pool ==================== */
#include "ig_strpool_opt.h"
#include "gen_doc_types.h"
typedef ig_opt_strpool_t strpool_t;
#define sp_init     ig_sp_init
#define sp_free     ig_sp_free
#define sp_finalize ig_sp_finalize

/* ==================== Main Packer ==================== */

static const site_doc_page_t *find_extra_doc(const char *slug) {
    for (uint32_t i = 0u; i < EXTRA_DOC_COUNT; i++) {
        if (strcmp(k_extra_docs[i].slug, slug) == 0) return &k_extra_docs[i];
    }
    return NULL;
}

static uint32_t align4(uint32_t v) { return (v + 3u) & ~3u; }

static uint32_t collect_merged_docs(const site_doc_page_t **out_docs,
                                    site_doc_page_t *bp_docs) {
    uint32_t doc_n = 0u;
    for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
        const site_doc_page_t *p = site_get_doc_page(i);
        const site_doc_page_t *ov = find_extra_doc(p->slug);
        out_docs[doc_n++] = ov ? ov : p;
    }
    for (uint32_t i = 0u; i < EXTRA_DOC_COUNT; i++) {
        bool in_base = false;
        for (uint32_t j = 0u; j < SITE_DOC_COUNT; j++) {
            if (strcmp(site_get_doc_page(j)->slug, k_extra_docs[i].slug) == 0) {
                in_base = true;
                break;
            }
        }
        if (!in_base) out_docs[doc_n++] = &k_extra_docs[i];
    }
    for (uint32_t i = 0u; i < IGNI_BLUEPRINT_COUNT; i++) {
        const igni_blueprint_def_t *b = &k_igni_blueprints[i];
        bp_docs[i].slug         = b->slug;
        bp_docs[i].section      = "Blueprints";
        bp_docs[i].title        = b->title;
        bp_docs[i].subtitle     = b->subtitle;
        bp_docs[i].badge        = b->badge;
        bp_docs[i].lead         = b->architecture;
        bp_docs[i].body_a       = b->responsive;
        bp_docs[i].heading_b    = "Key v0.5.0 Idioms";
        bp_docs[i].body_b       = b->idioms;
        bp_docs[i].code_title   = "main.c";
        bp_docs[i].code_snippet = b->main_src;
        bp_docs[i].demo_title   = b->extra_path;
        bp_docs[i].demo_caption = b->extra_src;
        out_docs[doc_n++]       = &bp_docs[i];
    }
    return doc_n;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <out_header.h>\n", argv[0]);
        return 2;
    }
    const char *out_path = argv[1];

    /* 1. Merge g_site_docs + k_extra_docs + 5 app blueprints in exact `igni doc` display order */
    (void)k_site_ex_meta;
    for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
        if (strcmp(k_site_doc_meta[i].slug, site_get_doc_page(i)->slug) != 0) {
            fprintf(stderr, "ERROR: gen_doc_blob doc slug mismatch at %u: meta='%s' data='%s'\n",
                    (unsigned)i, k_site_doc_meta[i].slug, site_get_doc_page(i)->slug);
            return 1;
        }
    }
    for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {
        if (strcmp(k_site_comp_meta[i].slug, site_get_comp_page(i)->slug) != 0) {
            fprintf(stderr, "ERROR: gen_doc_blob comp slug mismatch at %u: meta='%s' data='%s'\n",
                    (unsigned)i, k_site_comp_meta[i].slug, site_get_comp_page(i)->slug);
            return 1;
        }
    }
    const site_doc_page_t *merged_docs[SITE_DOC_COUNT + EXTRA_DOC_COUNT + IGNI_BLUEPRINT_COUNT];
    site_doc_page_t bp_docs[IGNI_BLUEPRINT_COUNT];
    uint32_t doc_n = collect_merged_docs(merged_docs, bp_docs);

    uint32_t cat_n = 0u;
    const site_comp_catalog_item_t *cat = site_get_comp_catalog(&cat_n);

    uint32_t total_props = 0u;
    for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {
        total_props += site_get_comp_page(i)->prop_count;
    }

    uint32_t total_api_params = 0u;
    for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
        total_api_params += k_site_api_syms[i].param_count;
    }

    /* 2. Build POD record tables + deduplicated string pool */
    strpool_t sp;
    sp_init(&sp);

    ig_doc_rec_t *doc_recs = (ig_doc_rec_t *)calloc(doc_n, sizeof(ig_doc_rec_t));
    for (uint32_t i = 0u; i < doc_n; i++) {
        const site_doc_page_t *p = merged_docs[i];
        ig_sp_bind(&sp, &doc_recs[i].slug,         p->slug,         IG_SP_DOM_META);
        ig_sp_bind(&sp, &doc_recs[i].section,      p->section,      IG_SP_DOM_META);
        ig_sp_bind(&sp, &doc_recs[i].title,        p->title,        IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &doc_recs[i].subtitle,     p->subtitle,     IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &doc_recs[i].badge,        p->badge,        IG_SP_DOM_META);
        ig_sp_bind(&sp, &doc_recs[i].lead,         p->lead,         IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &doc_recs[i].body_a,       p->body_a,       IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &doc_recs[i].heading_b,    p->heading_b,    IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &doc_recs[i].body_b,       p->body_b,       IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &doc_recs[i].code_title,   p->code_title,   IG_SP_DOM_META);
        ig_sp_bind(&sp, &doc_recs[i].code_snippet, p->code_snippet, IG_SP_DOM_CODE);
        ig_sp_bind(&sp, &doc_recs[i].demo_title,   p->demo_title,   IG_SP_DOM_META);
        /* Note: for blueprint docs, demo_caption holds extra_src C11 code */
        ig_sp_bind(&sp, &doc_recs[i].demo_caption, p->demo_caption,
                   (p->section && strcmp(p->section, "Blueprints") == 0) ? IG_SP_DOM_CODE : IG_SP_DOM_PROSE);
    }

    ig_comp_page_rec_t *cp_recs = (ig_comp_page_rec_t *)calloc(SITE_COMP_COUNT, sizeof(ig_comp_page_rec_t));
    ig_comp_prop_rec_t *pr_recs = (ig_comp_prop_rec_t *)calloc(total_props ? total_props : 1u, sizeof(ig_comp_prop_rec_t));
    uint32_t pr_pos = 0u;
    for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {
        const site_comp_page_t *p = site_get_comp_page(i);
        ig_sp_bind(&sp, &cp_recs[i].slug,          p->slug,          IG_SP_DOM_META);
        ig_sp_bind(&sp, &cp_recs[i].category,      p->category,      IG_SP_DOM_META);
        ig_sp_bind(&sp, &cp_recs[i].title,         p->title,         IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &cp_recs[i].short_label,   p->short_label,   IG_SP_DOM_META);
        ig_sp_bind(&sp, &cp_recs[i].subtitle,      p->subtitle,      IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &cp_recs[i].badge,         p->badge,         IG_SP_DOM_META);
        ig_sp_bind(&sp, &cp_recs[i].overview,      p->overview,      IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &cp_recs[i].code_title,    p->code_title,    IG_SP_DOM_META);
        ig_sp_bind(&sp, &cp_recs[i].code_snippet,  p->code_snippet,  IG_SP_DOM_CODE);
        ig_sp_bind(&sp, &cp_recs[i].kb_contract,   p->kb_contract,   IG_SP_DOM_PROSE);
        ig_sp_bind(&sp, &cp_recs[i].wcag_contract, p->wcag_contract, IG_SP_DOM_PROSE);
        cp_recs[i].prop_start    = pr_pos;
        cp_recs[i].prop_count    = p->prop_count;
        for (uint32_t j = 0u; j < p->prop_count; j++) {
            ig_sp_bind(&sp, &pr_recs[pr_pos].name,    p->props[j].name,    IG_SP_DOM_IDENT);
            ig_sp_bind(&sp, &pr_recs[pr_pos].type,    p->props[j].type,    IG_SP_DOM_IDENT);
            ig_sp_bind(&sp, &pr_recs[pr_pos].def_val, p->props[j].def_val, IG_SP_DOM_IDENT);
            ig_sp_bind(&sp, &pr_recs[pr_pos].desc,    p->props[j].desc,    IG_SP_DOM_PROSE);
            pr_pos++;
        }
    }

    ig_comp_cat_rec_t *cat_recs = (ig_comp_cat_rec_t *)calloc(cat_n, sizeof(ig_comp_cat_rec_t));
    for (uint32_t i = 0u; i < cat_n; i++) {
        ig_sp_bind(&sp, &cat_recs[i].name,     cat[i].name,     IG_SP_DOM_IDENT);
        ig_sp_bind(&sp, &cat_recs[i].category, cat[i].category, IG_SP_DOM_META);
        cat_recs[i].page_idx = cat[i].page_idx;
        ig_sp_bind(&sp, &cat_recs[i].badge,    cat[i].badge,    IG_SP_DOM_META);
        ig_sp_bind(&sp, &cat_recs[i].summary,  cat[i].summary,  IG_SP_DOM_PROSE);
        cat_recs[i].icon     = (uint32_t)cat[i].icon;
    }

    ig_api_sym_rec_t   *api_recs   = (ig_api_sym_rec_t *)calloc(SITE_API_SYM_COUNT, sizeof(ig_api_sym_rec_t));
    ig_api_param_rec_t *ap_recs    = (ig_api_param_rec_t *)calloc(total_api_params ? total_api_params : 1u, sizeof(ig_api_param_rec_t));
    uint32_t ap_pos = 0u;
    for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
        const site_api_sym_t *s = &k_site_api_syms[i];
        ig_sp_bind(&sp, &api_recs[i].name,         s->name,         IG_SP_DOM_IDENT);
        ig_sp_bind(&sp, &api_recs[i].category,     s->category,     IG_SP_DOM_META);
        ig_sp_bind(&sp, &api_recs[i].header,       s->header,       IG_SP_DOM_META);
        ig_sp_bind(&sp, &api_recs[i].chapter_slug, s->chapter_slug, IG_SP_DOM_META);
        ig_sp_bind(&sp, &api_recs[i].signature,    s->signature,    IG_SP_DOM_SIG);
        ig_sp_bind(&sp, &api_recs[i].summary,      s->summary,      IG_SP_DOM_PROSE);
        api_recs[i].param_start  = ap_pos;
        api_recs[i].related[0]   = s->related[0];
        api_recs[i].related[1]   = s->related[1];
        api_recs[i].related[2]   = s->related[2];
        api_recs[i].kind         = (uint8_t)s->kind;
        api_recs[i].param_count  = s->param_count;
        for (uint8_t j = 0u; j < s->param_count; j++) {
            ig_sp_bind(&sp, &ap_recs[ap_pos].name, s->params[j].name, IG_SP_DOM_IDENT);
            ig_sp_bind(&sp, &ap_recs[ap_pos].type, s->params[j].type, IG_SP_DOM_IDENT);
            ig_sp_bind(&sp, &ap_recs[ap_pos].desc, s->params[j].desc, IG_SP_DOM_PROSE);
            ap_pos++;
        }
    }

    char main_help_buf[4096];
    {
        size_t hp = 0u;
        int wn = snprintf(main_help_buf, sizeof(main_help_buf),
            "igni %s — Unified Pure-C11 Toolchain for Igni (Stonebreak Labs)\n\n"
            "Usage:\n"
            "  igni <command> [args...]\n"
            "  igni help [command]\n"
            "  igni --version | -V\n\n"
            "Commands (TOON default; --json for RFC 8259 JSON):\n",
            IGNI_VERSION_TAG);
        if (wn > 0) hp += (size_t)wn;
#define GDB_HELP_ROW_(name, usage, cli_sum, site_sum) \
        do { \
            int rn = snprintf(main_help_buf + hp, sizeof(main_help_buf) - hp, \
                              "  %-11s %s\n", #name, (cli_sum)); \
            if (rn > 0 && hp + (size_t)rn < sizeof(main_help_buf)) hp += (size_t)rn; \
        } while (0);
        IG_CLI_COMMANDS(GDB_HELP_ROW_)
#undef GDB_HELP_ROW_
        (void)snprintf(main_help_buf + hp, sizeof(main_help_buf) - hp,
            "\nRun `igni help <command>` or `igni <command> --help` for detailed flags.\n");
    }

    static gdt_db_t gdt;
    gdt_collect_all(&gdt);

    /* Dynamically generate `igni doc short` directly from include/igni/short.h + parsed C11 types (0 drift) */
    size_t short_cap = 32768u;
    char *short_ref_buf = (char *)calloc(1u, short_cap);
    if (short_ref_buf) {
        size_t slen = 0u;
        int wn = snprintf(short_ref_buf, short_cap,
            "# <igni/short.h> Reference (auto-generated from include/igni/short.h)\n"
            "All builder macros accept designated struct initializers (e.g. BUTTON(.label = \"Go\", .variant = IG_BTN_SOLID)).\n"
            "Wrap modular sub-view helpers in VIEW(ctx) { ... } (never leak _ig_ctx). Run `igni doc <struct_t>` for full field types.\n");
        if (wn > 0) slen += (size_t)wn;
        FILE *sf = fopen("include/igni/short.h", "rb");
        if (sf) {
            char line[512];
            bool skip_sec = false;
            while (fgets(line, (int)sizeof(line), sf)) {
                size_t ll = strlen(line);
                while (ll > 0u && (line[ll - 1u] == '\n' || line[ll - 1u] == '\r')) line[--ll] = '\0';
                /* Section banner lines starting with 20 '=' characters */
                const char *eq = strstr(line, "/* ====================");
                if (eq) {
                    const char *t = eq + 23;
                    while (*t == '=' || *t == ' ') t++;
                    const char *e = strstr(t, "====");
                    if (e) {
                        while (e > t && e[-1] == ' ') e--;
                        char title[128];
                        size_t tl = (size_t)(e - t);
                        if (tl >= sizeof(title)) tl = sizeof(title) - 1u;
                        memcpy(title, t, tl); title[tl] = '\0';
                        skip_sec = (strstr(title, "Optional-Spec Dispatch") != NULL);
                        if (!skip_sec && slen + tl + 16u < short_cap) {
                            slen += (size_t)snprintf(short_ref_buf + slen, short_cap - slen, "\n## %s\n", title);
                        }
                    }
                    continue;
                }
                if (skip_sec || strncmp(line, "#define ", 8u) != 0) continue;
                const char *p = line + 8;
                while (*p == ' ' || *p == '\t') p++;
                if (strncmp(p, "IGNI_", 5u) == 0 || strncmp(p, "IG_SH_", 6u) == 0) continue;
                /* Extract macro name + param signature */
                const char *ne = p;
                while (*ne && (isalnum((unsigned char)*ne) || *ne == '_')) ne++;
                char mname[64];
                size_t nl = (size_t)(ne - p);
                if (nl == 0u || nl >= sizeof(mname)) continue;
                memcpy(mname, p, nl); mname[nl] = '\0';
                const char *rhs = ne;
                char params[64] = "";
                if (*rhs == '(') {
                    const char *pe = strchr(rhs, ')');
                    if (pe) {
                        size_t pl = (size_t)(pe - rhs + 1);
                        if (pl >= sizeof(params)) pl = sizeof(params) - 1u;
                        memcpy(params, rhs, pl); params[pl] = '\0';
                        rhs = pe + 1;
                    }
                }
                while (*rhs == ' ' || *rhs == '\t') rhs++;
                /* Detect target struct typedef (ig_*_t) from IG_SH_CALL / IG_SH_2ARG / IG_SH_TEXT / IG_SH_FORM_FIELD */
                char stype[64] = "";
                bool two_arg = false;
                if (strncmp(rhs, "IG_SH_CALL(", 11u) == 0 || strncmp(rhs, "IG_SH_2ARG(", 11u) == 0) {
                    two_arg = (strncmp(rhs, "IG_SH_2ARG(", 11u) == 0);
                    const char *c1 = strchr(rhs + 11, ',');
                    if (c1) {
                        c1++;
                        while (*c1 == ' ' || *c1 == '\t') c1++;
                        const char *c2 = c1;
                        while (*c2 && (isalnum((unsigned char)*c2) || *c2 == '_')) c2++;
                        size_t sl2 = (size_t)(c2 - c1);
                        if (sl2 > 0u && sl2 < sizeof(stype)) { memcpy(stype, c1, sl2); stype[sl2] = '\0'; }
                    }
                } else if (strncmp(rhs, "IG_SH_TEXT_E_", 13u) == 0) {
                    two_arg = true;
                    snprintf(stype, sizeof(stype), "ig_text_t");
                } else if (strncmp(rhs, "IG_SH_FORM_FIELD", 16u) == 0) {
                    snprintf(stype, sizeof(stype), "ig_form_field_t");
                } else if (strstr(rhs, "IG_SH_IN(") != NULL) {
                    const char *ig = strstr(rhs, "ig_");
                    if (ig) {
                        const char *ie = ig;
                        while (*ie && (isalnum((unsigned char)*ie) || *ie == '_')) ie++;
                        size_t sl2 = (size_t)(ie - ig);
                        if (sl2 > 2u && sl2 < sizeof(stype)) { memcpy(stype, ig, sl2); stype[sl2] = '\0'; }
                    }
                }
                if (stype[0]) {
                    /* Look up live parsed fields in gdt (following typedef alias ig_slider_v_t -> ig_slider_t) */
                    const char *lookup_ty = (strcmp(stype, "ig_slider_v_t") == 0) ? "ig_slider_t" : stype;
                    const gdt_type_t *gt = NULL;
                    for (uint32_t ti = 0u; ti < gdt.type_count; ti++) {
                        if (gdt.types[ti].kind == 0u && strcmp(gdt.types[ti].name, lookup_ty) == 0) {
                            gt = &gdt.types[ti]; break;
                        }
                    }
                    const char *arg0 = two_arg ? (strcmp(mname, "TEXT") == 0 ? "str, "
                                                : strcmp(mname, "TEXT_BIND") == 0 || strcmp(mname, "TEXT_SIG") == 0 ? "sig, "
                                                : strcmp(mname, "ICON") == 0 ? "icon, "
                                                : strcmp(mname, "IMAGE") == 0 ? "img, "
                                                : strcmp(mname, "ACTION") == 0 ? "fn, " : "first, ") : "";
                    if (slen + 256u < short_cap) {
                        slen += (size_t)snprintf(short_ref_buf + slen, short_cap - slen,
                                                 "  %s(%s%s): ", mname, arg0, stype);
                        if (gt && gt->member_count > 0u) {
                            uint32_t shown = gt->member_count > 10u ? 10u : gt->member_count;
                            for (uint32_t mi = 0u; mi < shown && slen + 48u < short_cap; mi++) {
                                const gdt_member_t *mb = &gdt.members[gt->member_start + mi];
                                slen += (size_t)snprintf(short_ref_buf + slen, short_cap - slen,
                                                         "%s.%s", mi > 0u ? " " : "", mb->name);
                            }
                            if (gt->member_count > shown && slen + 24u < short_cap) {
                                slen += (size_t)snprintf(short_ref_buf + slen, short_cap - slen,
                                                         " (+%u)", gt->member_count - shown);
                            }
                        }
                        if (slen + 2u < short_cap) { short_ref_buf[slen++] = '\n'; short_ref_buf[slen] = '\0'; }
                    }
                } else if (rhs[0] && rhs[0] != '\\' && slen + 160u < short_cap) {
                    slen += (size_t)snprintf(short_ref_buf + slen, short_cap - slen,
                                             "  %s%s -> %.96s\n", mname, params, rhs);
                }
            }
            fclose(sf);
        }
    }

    uint32_t init_recs[IG_INIT_TMPL_COUNT];
    for (int i = 0; i < IG_INIT_TMPL_COUNT; i++) {
        const char *txt = (i == IG_INIT_TMPL_MAIN_HELP) ? main_help_buf
                        : (i == IG_INIT_TMPL_SHORT_REF) ? (short_ref_buf ? short_ref_buf : "")
                        : k_igni_init_templates[i];
        uint8_t dom = (i <= 4 || i == 13) ? IG_SP_DOM_CODE : IG_SP_DOM_PROSE;
        ig_sp_bind(&sp, &init_recs[i], txt, dom);
    }
    ig_type_rec_t *ty_recs = (ig_type_rec_t *)calloc(gdt.type_count ? gdt.type_count : 1u, sizeof(ig_type_rec_t));
    char **ty_mstrs = (char **)calloc(gdt.type_count ? gdt.type_count : 1u, sizeof(char *));
    for (uint32_t i = 0u; i < gdt.type_count; i++) {
        ig_sp_bind(&sp, &ty_recs[i].name_kind, gdt.types[i].name, IG_SP_DOM_IDENT);
        size_t cap = (size_t)gdt.types[i].member_count * 96u + 384u;
        char *mbuf = (char *)malloc(cap);
        size_t mlen = 0u;
        if (mbuf) {
            if (gdt.types[i].kind == 2u) {
                mlen = (size_t)snprintf(mbuf, cap, "%s\n%s", gdt.types[i].header, gdt.types[i].signature);
            } else {
                mlen = (size_t)snprintf(mbuf, cap, "%s\n", gdt.types[i].header);
                for (uint32_t k = 0u; k < gdt.types[i].member_count; k++) {
                    const gdt_member_t *m = &gdt.members[gdt.types[i].member_start + k];
                    size_t need = strlen(m->name) + strlen(m->type_or_val) + 4u;
                    if (mlen + need >= cap) {
                        cap = (mlen + need) * 2u;
                        char *nb = (char *)realloc(mbuf, cap);
                        if (!nb) break;
                        mbuf = nb;
                    }
                    int wn = m->type_or_val[0]
                        ? snprintf(mbuf + mlen, cap - mlen, "%s\t%s\n", m->name, m->type_or_val)
                        : snprintf(mbuf + mlen, cap - mlen, "%s\n", m->name);
                    if (wn > 0) mlen += (size_t)wn;
                }
            }
            mbuf[mlen] = '\0';
            ty_mstrs[i] = mbuf;
            ig_sp_bind(&sp, &ty_recs[i].payload, mbuf, IG_SP_DOM_SIG);
        } else {
            ty_recs[i].payload = IG_DOC_STR_NULL;
        }
    }
    sp_finalize(&sp);
    free(short_ref_buf);
    for (uint32_t i = 0u; i < gdt.type_count; i++) {
        ty_recs[i].name_kind = (ty_recs[i].name_kind & 0x3FFFFFFFu) | ((gdt.types[i].kind & 3u) << 30);
        free(ty_mstrs[i]);
    }
    free(ty_mstrs);

    /* 3. Assemble contiguous aligned flat binary blob */
    ig_doc_blob_hdr_t hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.magic           = IG_DOC_BLOB_MAGIC;
    hdr.version         = IG_DOC_BLOB_VERSION;
    hdr.doc_count       = doc_n;
    hdr.comp_page_count = SITE_COMP_COUNT;
    hdr.comp_prop_count = total_props;
    hdr.comp_cat_count  = cat_n;
    hdr.api_sym_count   = SITE_API_SYM_COUNT;
    hdr.api_param_count = total_api_params;
    hdr.init_tmpl_count = (uint32_t)IG_INIT_TMPL_COUNT;
    hdr.type_count      = gdt.type_count;

    uint32_t off = align4((uint32_t)sizeof(hdr));
    hdr.docs_off       = off; off += align4(doc_n * (uint32_t)sizeof(ig_doc_rec_t));
    hdr.comp_pages_off = off; off += align4(SITE_COMP_COUNT * (uint32_t)sizeof(ig_comp_page_rec_t));
    hdr.comp_props_off = off; off += align4(total_props * (uint32_t)sizeof(ig_comp_prop_rec_t));
    hdr.comp_cat_off   = off; off += align4(cat_n * (uint32_t)sizeof(ig_comp_cat_rec_t));
    hdr.api_syms_off   = off; off += align4(SITE_API_SYM_COUNT * (uint32_t)sizeof(ig_api_sym_rec_t));
    hdr.api_params_off = off; off += align4(total_api_params * (uint32_t)sizeof(ig_api_param_rec_t));
    hdr.init_tmpls_off = off; off += align4((uint32_t)IG_INIT_TMPL_COUNT * (uint32_t)sizeof(uint32_t));
    hdr.types_off      = off; off += align4(gdt.type_count * (uint32_t)sizeof(ig_type_rec_t));
    hdr.strtab_off     = off;
    hdr.strtab_size    = sp.size;
    uint32_t raw_size  = off + sp.size;

    uint8_t *raw = (uint8_t *)calloc(1u, raw_size);
    memcpy(raw,                      &hdr,      sizeof(hdr));
    memcpy(raw + hdr.docs_off,       doc_recs,  doc_n * sizeof(ig_doc_rec_t));
    memcpy(raw + hdr.comp_pages_off, cp_recs,   SITE_COMP_COUNT * sizeof(ig_comp_page_rec_t));
    if (total_props > 0u) memcpy(raw + hdr.comp_props_off, pr_recs, total_props * sizeof(ig_comp_prop_rec_t));
    memcpy(raw + hdr.comp_cat_off,   cat_recs,  cat_n * sizeof(ig_comp_cat_rec_t));
    memcpy(raw + hdr.api_syms_off,   api_recs,  SITE_API_SYM_COUNT * sizeof(ig_api_sym_rec_t));
    if (total_api_params > 0u) memcpy(raw + hdr.api_params_off, ap_recs, total_api_params * sizeof(ig_api_param_rec_t));
    memcpy(raw + hdr.init_tmpls_off, init_recs, sizeof(init_recs));
    if (gdt.type_count > 0u) memcpy(raw + hdr.types_off, ty_recs, gdt.type_count * sizeof(ig_type_rec_t));
    memcpy(raw + hdr.strtab_off,     sp.data,   sp.size);

    free(doc_recs); free(cp_recs); free(pr_recs); free(cat_recs); free(api_recs); free(ap_recs);
    free(ty_recs);
    sp_free(&sp);

    /* 4. Byte-shuffle POD record tables into 4 byte planes & compress with RFC 1951 DEFLATE */
    ig_pod_byte_shuffle4(raw, (uint32_t)sizeof(hdr), hdr.strtab_off);
    size_t zlen = 0u;
    uint8_t *zbuf = ig_deflate_raw_split(raw, raw_size, hdr.strtab_off, &zlen);

    uint8_t *check = (uint8_t *)malloc(raw_size);
    size_t check_len = 0u;
    bool ok = ig_minipng_inflate_raw(zbuf, zlen, check, raw_size, &check_len) &&
              check_len == raw_size && memcmp(raw, check, raw_size) == 0;
    free(check);
    free(raw);
    if (!ok) {
        fprintf(stderr, "ERROR: gen_doc_blob DEFLATE roundtrip verification FAILED!\n");
        free(zbuf);
        return 1;
    }

    /* 5. Emit C header (write-if-changed to preserve mtime when identical) */
    char tmp_path[528];
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", out_path);
    FILE *fp = fopen(tmp_path, "wb");
    if (!fp) {
        fprintf(stderr, "ERROR: cannot write %s\n", tmp_path);
        free(zbuf);
        return 1;
    }
    fprintf(fp,
            "/* AUTO-GENERATED by bin/gen_doc_blob — DO NOT EDIT BY HAND. */\n"
            "#ifndef IGNI_DOC_BLOB_Z_H\n"
            "#define IGNI_DOC_BLOB_Z_H\n\n"
            "#include <stdint.h>\n\n"
            "#define IGNI_DOC_BLOB_RAW_SIZE %uu\n"
            "#define IGNI_DOC_BLOB_Z_SIZE   %zuu\n\n"
            "static const uint8_t k_igni_doc_blob_z[%zuu] = {\n",
            raw_size, zlen, zlen);
    for (size_t i = 0u; i < zlen; i++) {
        if ((i % 16u) == 0u) fputs("    ", fp);
        fprintf(fp, "0x%02x", zbuf[i]);
        if (i + 1u < zlen) fputc(',', fp);
        if ((i % 16u) == 15u || i + 1u == zlen) fputc('\n', fp);
    }
    fprintf(fp, "};\n\n#endif /* IGNI_DOC_BLOB_Z_H */\n");
    if (fclose(fp) != 0) {
        (void)remove(tmp_path);
        free(zbuf);
        return 1;
    }
    {
        FILE *fa = fopen(tmp_path, "rb");
        FILE *fb = fopen(out_path, "rb");
        bool same = false;
        if (fa && fb) {
            fseek(fa, 0, SEEK_END); long la = ftell(fa); fseek(fa, 0, SEEK_SET);
            fseek(fb, 0, SEEK_END); long lb = ftell(fb); fseek(fb, 0, SEEK_SET);
            if (la >= 0 && la == lb) {
                unsigned char ba[8192], bb[8192];
                same = true;
                for (;;) {
                    size_t ra = fread(ba, 1u, sizeof(ba), fa);
                    size_t rb = fread(bb, 1u, sizeof(bb), fb);
                    if (ra != rb || (ra > 0u && memcmp(ba, bb, ra) != 0)) { same = false; break; }
                    if (ra == 0u) break;
                }
            }
        }
        if (fa) fclose(fa);
        if (fb) fclose(fb);
        if (same) {
            (void)remove(tmp_path);
        } else if (rename(tmp_path, out_path) != 0) {
            fprintf(stderr, "ERROR: cannot rename %s -> %s\n", tmp_path, out_path);
            free(zbuf);
            return 1;
        }
    }
    free(zbuf);

    printf("gen_doc_blob: %u docs, %u comp pages, %u components, %u API syms, %u C11 types (%u members) -> %u B raw -> %zu B DEFLATE (%.1f%%)\n",
           doc_n, (unsigned)SITE_COMP_COUNT, cat_n, (unsigned)SITE_API_SYM_COUNT,
           (unsigned)gdt.type_count, (unsigned)gdt.member_count,
           raw_size, zlen, 100.0 * (double)zlen / (double)raw_size);
    return 0;
}
