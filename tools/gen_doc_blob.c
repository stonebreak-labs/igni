/*
 * tools/gen_doc_blob.c — Pure ISO C11 Build-Time DEFLATE Docs Blob Packer
 *
 * Compiles directly against examples/flagship_site/site_{docs,components,api}_data.h
 * (single source of truth), packs every guide, 40-component wiki page/catalog/prop table,
 * and 237+ auto-generated C11 API symbols into ONE flat offset-indexed POD binary blob,
 * compresses it with a self-contained pure-C11 RFC 1951 DEFLATE encoder (LZ77 + Dynamic
 * Huffman, zero external host deps such as zlib), roundtrip-verifies via
 * iui_minipng_inflate_raw(), and emits build/igni_doc_blob_z.h.
 *
 * Usage:
 *   ./bin/gen_doc_blob <out_header.h>
 */
#include "iui_doc_blob.h"
#include "iui_minipng.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Minimal data-only types so site_*_data.h compile cleanly standalone */
#include <igniteui/core/iui_types.h>
#include <igniteui/core/iui_vector.h>

#define IGNITE_FLAGSHIP_SITE_STATE_H
#define SITE_COMP_COUNT        11u
#define SITE_COMP_CATALOG_MAX  40u
#define SITE_DOC_COUNT         14u
#define SITE_STUDIO_FILE_COUNT 5u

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
    iui_icon_t  icon;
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
        .subtitle     = "Sub-2ms route-preserving .so hot-reload studio with Breakpoint/Zoom/Theme switches, Element Inspector, and Figma-style Inline Review Comments.",
        .badge        = "Studio",
        .lead         = "Start every UI design, layout, component, and visual polish task inside `igni workbench` instead of editing blind. Humans and AI agents share the exact same live canvas over `--ctl-sock` with `< 2 ms` route-preserving `.so` hot-reloads.",
        .body_a       = "Toggle Breakpoints (`Full`/`XS`/`SM`/`MD`/`LG`), Zoom (`100%`/`125%`/`150%`), Dark/Light themes, the Element Inspector (`Ctrl+Shift+I`), and Figma-style Inline Review Comments (`Ctrl+Shift+C`). Universal Portal-Root Containment (`iui_node_set_portal_root()`) clamps every modal, drawer, popover, menu, tooltip, and toast cleanly inside the preview stage.",
        .heading_b    = "Live Co-Development & Inline Comment Loop",
        .body_b       = "Launch the live studio with `--live`, inspect open review pins with `igni ctl comments --open`, save your C11 edit to trigger `inotify` rebuild + reload, verify zero issues with `assert-audit`, and resolve pins in place.",
        .code_title   = "workbench_loop.sh",
        .code_snippet =
            "# 1. Launch live hot-reloading Workbench (--live exposes /tmp/ignite-workbench.sock)\n"
            "./bin/igni workbench --module build/flagship_site_mod.so \\\n"
            "  --watch examples/flagship_site --build-cmd \"make flagship-mod\" --live\n"
            "\n"
            "# 2. Read pins, hot-reload edits (< 2 ms), audit & resolve\n"
            "./bin/igni ctl --sock /tmp/ignite-workbench.sock comments --open\n"
            "./bin/igni ctl --sock /tmp/ignite-workbench.sock reload\n"
            "./bin/igni ctl --sock /tmp/ignite-workbench.sock assert-audit\n"
            "./bin/igni ctl --sock /tmp/ignite-workbench.sock comment-resolve 1 \"Fixed & verified.\"",
        .demo_title   = "Workbench Studio",
        .demo_caption = "Live .so hot-reload studio with universal portal-root containment.",
    },
    {
        .slug         = "testing",
        .section      = "Quality & Tooling",
        .title        = "Zero-Browser Pure-C11 Verification & Testing",
        .subtitle     = "Workbench-first co-development backed by igni lint, multi-DPI igni verify (--dpi, --wasm), igni audit --explore, Playwright-grade igni ctl, and igni doctor --check-drift.",
        .badge        = "Testing",
        .lead         = "Every test, layout/WCAG matrix, touch gesture, pixel-diff, and optional Native-vs-Browser WASM parity check runs inside one compiled pure-C11 binary (`bin/igni`, plus static `bin/musl/igni`) with zero Node and zero Python.",
        .body_a       = "`igni verify --dpi 1.0,1.25,1.5` fans out warm headless workers across viewports, fractional DPI scales, font sizes, and Dark/Light themes — mechanically enforcing all 15 WCAG/layout rules, Universal Portal-Root Containment (`iui_node_is_portal_root()`), and per-span `IUI_PROSE` code-chip contrast. Add `--wasm <site_dir>` (`--browser auto|chromium|zen|all`, `--settled-hash`, `--max-rect-delta`, `--max-mae`, `--max-region-mae`, `--no-zoom-out`, `--require-webgpu`, `--require-zen`) to verify Native Vulkan vs. Browser WASM geometry lockstep, 5800x3200@0.375x zoom-out DPR clamping, in-RAM PNG pixel MAE, and zero-error WebGL2/WebGPU/BiDi runtime over a built-in loopback HTTP/1.1 + RFC 6455 WebSocket bridge. `igni ctl` exercises real desktop & core touch input (`dpi`, `touch-down/move/up/cancel`, `touch-tap`, `touch-swipe`, `hover-label`, `drag-label`, `screenshot-node`, `screenshot-full`).",
        .heading_b    = "The Automated Mechanical Safety Net",
        .body_b       = "Run these zero-Node, zero-Python pure-C11 gates around your live `igni workbench` session before signing off any UI or WASM change.",
        .code_title   = "verify_loop.sh",
        .code_snippet =
            "# 1. Token-aware design-system & core-isolation static lint\n"
            "./bin/igni lint --json examples/hello_app/main.c\n"
            "\n"
            "# 2. Parallel multi-viewport x fractional-DPI x font x theme matrix\n"
            "./bin/igni verify --json --bin ./bin/ignite-ui-site --view \"home:\" \\\n"
            "  --viewports 310x620,450x540,760x620,1040x700,1280x760 \\\n"
            "  --dpi 1.0,1.25,1.5 --fonts 12,16,20 --themes dark,light\n"
            "\n"
            "# 3. Native-vs-Browser WASM parity (geometry lockstep, zoom-out DPR, PNG MAE, WebGL2/WebGPU/Zen)\n"
            "./bin/igni verify --bin ./bin/ignite-ui-site --wasm ./site --json\n"
            "\n"
            "# 4. Stateful exploration + 0.0000% Dark<->Light roundtrip + anti-flicker\n"
            "./bin/igni audit --bin ./bin/ignite-ui-site --explore --json\n"
            "\n"
            "# 5. Core touch swipe & DPI journey + zero-drift / web-shell hygiene gate\n"
            "./bin/igni ctl run --bin ./bin/ignite-ui-site --size 390x844 --dpi 1.25 \\\n"
            "  --cmd 'assert-audit; touch-swipe 195 620 195 220 10 16; assert-audit'\n"
            "./bin/igni doctor --check-drift --json",
        .demo_title   = "Pure-C11 Verification",
        .demo_caption = "Zero-browser automated mechanical gates.",
    },
    {
        .slug         = "backends",
        .section      = "Quality & Tooling",
        .title        = "Native Linux, WebAssembly & Thin-Host Core-First Law",
        .subtitle     = "Pluggable iui_backend_vtable_t, core touch input (iui_input_touch_*), Physical-Pixel Text Parity, Universal Portal-Root Containment, and Mobile Web Shell hygiene.",
        .badge        = "Ch. 12",
        .lead         = "Ignite UI keeps its entire core engine in pure ISO C11 with zero OS or GPU headers. Under the Thin-Host / Core-First Law, platform hosts (`wayland`, `wasm`, `site/ignite_host.js`) ONLY forward raw OS events (`iui_input_pointer_*`, `iui_input_touch_down/move/up/cancel`, `iui_input_wheel`, `iui_input_key`, `iui_input_text`) and execute pre-computed render plans — never duplicating touch momentum physics or font-size rounding in JS or platform glue.",
        .body_a       = "Every backend enforces Physical-Pixel Text Parity (`phys_px = max(8, round(logical_px * scale))`) with dynamic overhang padding so fractional DPI scales (`1.25x`, `1.5x`) wrap, hit-test, and render identically across Vulkan and WASM. Universal Portal-Root Containment (`iui_node_set_portal_root()` / `iui_node_is_portal_root()`) clamps all overlays inside their enclosing stage. `site/index.html` and `site/ignite_host.js` follow the Mobile Web Shell contract (`100dvh`, `visualViewport`, `overscroll-behavior: none`), mechanically audited by `igni doctor --check-drift`.",
        .heading_b    = "Build & Verify Across Native, Fractional DPI & WASM",
        .body_b       = "Compile one pure `.c` app to native Linux Wayland+Vulkan and freestanding `wasm32` (WebGPU + WebGL2), verify touch scrolling, fractional DPI, and Web-Shell hygiene natively, and optionally gate Native-vs-Browser geometry & pixel parity with `igni verify --wasm <site_dir>` (pure C11 CDP/BiDi, zero Node/Python).",
        .code_title   = "deploy/build_and_verify_backends.sh",
        .code_snippet =
            "# 1. Linux native build against installed Ignite UI SDK\n"
            "cc -std=c11 -O2 main.c $(pkg-config --static --cflags --libs igniteui) -o my_app\n"
            "\n"
            "# 2. Freestanding WebAssembly build (Clang + wasm-ld, zero Emscripten/Node)\n"
            "make wasm-site\n"
            "\n"
            "# 3. Verify fractional DPI parity, Native-vs-Browser WASM parity, touch & drift\n"
            "./bin/igni verify --bin ./bin/ignite-ui-site --view \"home:\" \\\n"
            "  --viewports 310x620,1280x760 --dpi 1.0,1.25,1.5 --fonts 14 --themes dark,light\n"
            "./bin/igni verify --bin ./bin/ignite-ui-site --wasm ./site\n"
            "./bin/igni ctl run --bin ./bin/ignite-ui-site --size 390x844 \\\n"
            "  --cmd 'touch-swipe 195 620 195 220 10 16; assert-audit'\n"
            "./bin/igni doctor --check-drift --json",
        .demo_title   = "Targets & Thin-Host Contract",
        .demo_caption = "Pure-C11 core isolation across Linux Wayland+Vulkan and freestanding WASM.",
    },
};

#define EXTRA_DOC_COUNT ((uint32_t)(sizeof(k_extra_docs) / sizeof(k_extra_docs[0])))

/* ==================== Deduplicated String Pool ==================== */

typedef struct {
    char    *data;
    uint32_t size;
    uint32_t cap;
    uint32_t *offs;
    uint32_t count;
    uint32_t ocap;
} strpool_t;

static void sp_init(strpool_t *sp) {
    sp->cap  = 16384u;
    sp->data = (char *)malloc(sp->cap);
    sp->size = 1u;
    sp->data[0] = '\0'; /* offset 0 = "" */
    sp->ocap = 1024u;
    sp->offs = (uint32_t *)malloc(sp->ocap * sizeof(uint32_t));
    sp->offs[0] = 0u;
    sp->count = 1u;
}

static uint32_t sp_intern(strpool_t *sp, const char *s) {
    if (!s) return IUI_DOC_STR_NULL;
    if (s[0] == '\0') return 0u;
    for (uint32_t i = 0u; i < sp->count; i++) {
        if (strcmp(sp->data + sp->offs[i], s) == 0) return sp->offs[i];
    }
    uint32_t slen = (uint32_t)strlen(s) + 1u;
    if (sp->size + slen > sp->cap) {
        while (sp->size + slen > sp->cap) sp->cap *= 2u;
        sp->data = (char *)realloc(sp->data, sp->cap);
    }
    uint32_t off = sp->size;
    memcpy(sp->data + off, s, slen);
    sp->size += slen;
    if (sp->count >= sp->ocap) {
        sp->ocap *= 2u;
        sp->offs = (uint32_t *)realloc(sp->offs, sp->ocap * sizeof(uint32_t));
    }
    sp->offs[sp->count++] = off;
    return off;
}

static void sp_free(strpool_t *sp) {
    free(sp->data);
    free(sp->offs);
}

/* ==================== Pure ISO C11 RFC 1951 DEFLATE Encoder ==================== */

typedef struct {
    uint8_t *buf;
    size_t   len;
    size_t   cap;
    uint32_t bitbuf;
    int      bitcnt;
} bitw_t;

static void bw_init(bitw_t *w, size_t cap) {
    w->buf    = (uint8_t *)malloc(cap);
    w->len    = 0u;
    w->cap    = cap;
    w->bitbuf = 0u;
    w->bitcnt = 0;
}

static void bw_put(bitw_t *w, uint32_t bits, int nbits) {
    w->bitbuf |= (bits & ((1u << nbits) - 1u)) << w->bitcnt;
    w->bitcnt += nbits;
    while (w->bitcnt >= 8) {
        if (w->len >= w->cap) {
            w->cap *= 2u;
            w->buf = (uint8_t *)realloc(w->buf, w->cap);
        }
        w->buf[w->len++] = (uint8_t)(w->bitbuf & 0xFFu);
        w->bitbuf >>= 8;
        w->bitcnt -= 8;
    }
}

static void bw_flush(bitw_t *w) {
    if (w->bitcnt > 0) {
        if (w->len >= w->cap) {
            w->cap *= 2u;
            w->buf = (uint8_t *)realloc(w->buf, w->cap);
        }
        w->buf[w->len++] = (uint8_t)(w->bitbuf & 0xFFu);
        w->bitbuf = 0u;
        w->bitcnt = 0;
    }
}

static uint16_t bit_rev(uint16_t v, int nbits) {
    uint16_t r = 0u;
    for (int i = 0; i < nbits; i++) {
        r = (uint16_t)((r << 1) | (v & 1u));
        v >>= 1;
    }
    return r;
}

/* Length-limited canonical Huffman builder (RFC 1951 compliant, max_bits <= 15) */
static void huff_make_lens(const uint32_t *freq, int nsyms, int max_bits, uint8_t *lens_out) {
    memset(lens_out, 0, (size_t)nsyms);
    int active = 0;
    int last_sym = 0;
    for (int i = 0; i < nsyms; i++) {
        if (freq[i] > 0u) { active++; last_sym = i; }
    }
    if (active == 0) {
        lens_out[0] = 1u;
        return;
    }
    if (active == 1) {
        lens_out[last_sym] = 1u;
        return;
    }

    /* Build standard Huffman tree in nodes[0..2*nsyms-1] */
    typedef struct {
        uint64_t weight;
        int      left;
        int      right;
        int      parent;
    } hnode_t;
    hnode_t nodes[600];
    int n_nodes = nsyms;
    int pool[300];
    int npool = 0;

    for (int i = 0; i < nsyms; i++) {
        nodes[i].weight = freq[i];
        nodes[i].left   = -1;
        nodes[i].right  = -1;
        nodes[i].parent = -1;
        if (freq[i] > 0u) pool[npool++] = i;
    }

    while (npool > 1) {
        int m1 = 0, m2 = 1;
        if (nodes[pool[m2]].weight < nodes[pool[m1]].weight) { int t = m1; m1 = m2; m2 = t; }
        for (int i = 2; i < npool; i++) {
            if (nodes[pool[i]].weight < nodes[pool[m1]].weight) {
                m2 = m1; m1 = i;
            } else if (nodes[pool[i]].weight < nodes[pool[m2]].weight) {
                m2 = i;
            }
        }
        int a = pool[m1], b = pool[m2];
        int p = n_nodes++;
        nodes[p].weight = nodes[a].weight + nodes[b].weight;
        nodes[p].left   = a;
        nodes[p].right  = b;
        nodes[p].parent = -1;
        nodes[a].parent = p;
        nodes[b].parent = p;
        if (m1 > m2) { int t = m1; m1 = m2; m2 = t; }
        pool[m1] = p;
        pool[m2] = pool[npool - 1];
        npool--;
    }

    int overflow = 0;
    for (int i = 0; i < nsyms; i++) {
        if (freq[i] == 0u) continue;
        int d = 0;
        for (int cur = i; nodes[cur].parent >= 0; cur = nodes[cur].parent) d++;
        if (d > max_bits) { d = max_bits; overflow++; }
        lens_out[i] = (uint8_t)d;
    }

    if (overflow > 0) {
        uint32_t limit = 1u << max_bits;
        uint32_t kraft = 0u;
        for (int i = 0; i < nsyms; i++) {
            if (lens_out[i] > 0u) kraft += 1u << (max_bits - lens_out[i]);
        }
        /* Lengthen shortest-possible codes until Kraft inequality holds */
        while (kraft > limit) {
            int best = -1;
            for (int i = 0; i < nsyms; i++) {
                if (lens_out[i] > 0u && lens_out[i] < (uint8_t)max_bits) {
                    if (best < 0 || lens_out[i] > lens_out[best] ||
                        (lens_out[i] == lens_out[best] && freq[i] < freq[best])) {
                        best = i;
                    }
                }
            }
            if (best < 0) break;
            kraft -= 1u << (max_bits - lens_out[best] - 1);
            lens_out[best]++;
        }
        /* Reclaim any unused Kraft slack on highest-frequency symbols */
        while (kraft < limit) {
            uint32_t slack = limit - kraft;
            int best = -1;
            for (int i = 0; i < nsyms; i++) {
                if (lens_out[i] > 1u) {
                    uint32_t cost = 1u << (max_bits - lens_out[i]);
                    if (cost <= slack) {
                        if (best < 0 || freq[i] > freq[best]) best = i;
                    }
                }
            }
            if (best < 0) break;
            kraft += 1u << (max_bits - lens_out[best]);
            lens_out[best]--;
        }
    }
}

static void huff_make_codes(const uint8_t *lens, int nsyms, uint16_t *codes_out) {
    int bl_count[16];
    uint16_t next_code[16];
    memset(bl_count, 0, sizeof(bl_count));
    memset(next_code, 0, sizeof(next_code));
    memset(codes_out, 0, (size_t)nsyms * sizeof(uint16_t));
    for (int i = 0; i < nsyms; i++) {
        if (lens[i] > 0u) bl_count[lens[i]]++;
    }
    uint16_t code = 0u;
    for (int bits = 1; bits <= 15; bits++) {
        code = (uint16_t)((code + bl_count[bits - 1]) << 1);
        next_code[bits] = code;
    }
    for (int i = 0; i < nsyms; i++) {
        int len = lens[i];
        if (len > 0) {
            codes_out[i] = bit_rev(next_code[len]++, len);
        }
    }
}

static const uint16_t k_len_base[29] = {
    3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,
    35,43,51,59,67,83,99,115,131,163,195,227,258
};
static const uint8_t k_len_extra[29] = {
    0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0
};
static const uint16_t k_dist_base[30] = {
    1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,
    257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
};
static const uint8_t k_dist_extra[30] = {
    0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13
};
static const uint8_t k_cl_order[19] = {
    16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15
};

static int encode_len_sym(uint32_t mlen, uint32_t *extra_bits, uint32_t *extra_val) {
    for (int i = 28; i >= 0; i--) {
        if (mlen >= k_len_base[i]) {
            *extra_bits = k_len_extra[i];
            *extra_val  = mlen - k_len_base[i];
            return 257 + i;
        }
    }
    *extra_bits = 0u; *extra_val = 0u;
    return 257;
}

static int encode_dist_sym(uint32_t dist, uint32_t *extra_bits, uint32_t *extra_val) {
    for (int i = 29; i >= 0; i--) {
        if (dist >= k_dist_base[i]) {
            *extra_bits = k_dist_extra[i];
            *extra_val  = dist - k_dist_base[i];
            return i;
        }
    }
    *extra_bits = 0u; *extra_val = 0u;
    return 0;
}

typedef struct {
    uint16_t lit_or_len; /* < 256 literal, >= 257 match length = lit_or_len - 254 */
    uint16_t dist;       /* 0 for literal, 1..32768 for match */
} lz_tok_t;

#define LZ_HASH_BITS 15
#define LZ_HASH_SIZE (1u << LZ_HASH_BITS)
#define LZ_WIN_SIZE  32768u
#define LZ_WIN_MASK  (LZ_WIN_SIZE - 1u)

static uint32_t lz_hash3(const uint8_t *p) {
    uint32_t v = ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | (uint32_t)p[2];
    return ((v * 2654435761u) >> (32 - LZ_HASH_BITS)) & (LZ_HASH_SIZE - 1u);
}

static void lz_find_best(const uint8_t *src, size_t len, size_t pos,
                         const int32_t *head, const int32_t *prev,
                         uint32_t *best_len, uint32_t *best_dist) {
    *best_len  = 0u;
    *best_dist = 0u;
    if (pos + 3u > len) return;
    uint32_t max_len = (uint32_t)((len - pos < 258u) ? (len - pos) : 258u);
    int32_t cur = head[lz_hash3(src + pos)];
    int chain = 0;
    while (cur >= 0 && chain++ < 512) {
        size_t cpos = (size_t)cur;
        if (pos <= cpos || pos - cpos > LZ_WIN_SIZE) break;
        if (src[cpos] == src[pos] && src[cpos + 1u] == src[pos + 1u] && src[cpos + 2u] == src[pos + 2u]) {
            if (*best_len < 3u || src[cpos + *best_len] == src[pos + *best_len]) {
                uint32_t ml = 3u;
                while (ml < max_len && src[cpos + ml] == src[pos + ml]) ml++;
                if (ml > *best_len) {
                    *best_len  = ml;
                    *best_dist = (uint32_t)(pos - cpos);
                    if (ml == max_len) break;
                }
            }
        }
        cur = prev[cpos & LZ_WIN_MASK];
    }
}

static void deflate_emit_block(bitw_t *bw, const uint8_t *src, size_t blk_start,
                               size_t blk_end, size_t total_len, bool is_final,
                               int32_t *head, int32_t *prev) {
    size_t blk_len = blk_end - blk_start;
    lz_tok_t *toks = (lz_tok_t *)malloc((blk_len + 16u) * sizeof(lz_tok_t));
    size_t ntok = 0u;

    uint32_t lit_freq[286];
    uint32_t dist_freq[30];
    memset(lit_freq,  0, sizeof(lit_freq));
    memset(dist_freq, 0, sizeof(dist_freq));
    lit_freq[256] = 1u; /* EOB */

    size_t pos = blk_start;
    while (pos < blk_end) {
        uint32_t mlen = 0u, mdist = 0u;
        lz_find_best(src, blk_end, pos, head, prev, &mlen, &mdist);

        if (pos + 3u <= total_len) {
            uint32_t h = lz_hash3(src + pos);
            prev[pos & LZ_WIN_MASK] = head[h];
            head[h] = (int32_t)pos;
        }

        if (mlen >= 3u && mlen < 128u && pos + 4u <= blk_end) {
            uint32_t nlen = 0u, ndist = 0u;
            lz_find_best(src, blk_end, pos + 1u, head, prev, &nlen, &ndist);
            if (nlen > mlen + 1u) {
                toks[ntok].lit_or_len = src[pos];
                toks[ntok].dist       = 0u;
                ntok++;
                lit_freq[src[pos]]++;
                pos++;
                continue;
            }
        }

        if (mlen >= 3u) {
            uint32_t eb = 0u, ev = 0u;
            int lsym = encode_len_sym(mlen, &eb, &ev);
            int dsym = encode_dist_sym(mdist, &eb, &ev);
            lit_freq[lsym]++;
            dist_freq[dsym]++;
            toks[ntok].lit_or_len = (uint16_t)(mlen + 254u);
            toks[ntok].dist       = (uint16_t)mdist;
            ntok++;
            for (uint32_t k = 1u; k < mlen; k++) {
                size_t np = pos + k;
                if (np + 3u <= total_len) {
                    uint32_t h = lz_hash3(src + np);
                    prev[np & LZ_WIN_MASK] = head[h];
                    head[h] = (int32_t)np;
                }
            }
            pos += mlen;
        } else {
            toks[ntok].lit_or_len = src[pos];
            toks[ntok].dist       = 0u;
            ntok++;
            lit_freq[src[pos]]++;
            pos++;
        }
    }

    bool any_dist = false;
    for (int i = 0; i < 30; i++) if (dist_freq[i] > 0u) any_dist = true;
    if (!any_dist) dist_freq[0] = 1u;

    uint8_t lit_lens[286], dist_lens[30];
    uint16_t lit_codes[286], dist_codes[30];
    huff_make_lens(lit_freq, 286, 15, lit_lens);
    huff_make_lens(dist_freq, 30, 15, dist_lens);
    huff_make_codes(lit_lens, 286, lit_codes);
    huff_make_codes(dist_lens, 30, dist_codes);

    int nlit = 286;
    while (nlit > 257 && lit_lens[nlit - 1] == 0u) nlit--;
    int ndist = 30;
    while (ndist > 1 && dist_lens[ndist - 1] == 0u) ndist--;

    uint8_t all_lens[320];
    memcpy(all_lens, lit_lens, (size_t)nlit);
    memcpy(all_lens + nlit, dist_lens, (size_t)ndist);
    int total_lens = nlit + ndist;

    uint8_t rle_sym[320];
    uint8_t rle_ex[320];
    int nrle = 0;
    uint32_t cl_freq[19];
    memset(cl_freq, 0, sizeof(cl_freq));

    for (int i = 0; i < total_lens; ) {
        uint8_t v = all_lens[i];
        int run = 1;
        while (i + run < total_lens && all_lens[i + run] == v) run++;
        if (v == 0u) {
            while (run >= 11) {
                int take = (run > 138) ? 138 : run;
                rle_sym[nrle] = 18u;
                rle_ex[nrle]  = (uint8_t)(take - 11);
                nrle++;
                cl_freq[18]++;
                run -= take;
                i   += take;
            }
            if (run >= 3) {
                rle_sym[nrle] = 17u;
                rle_ex[nrle]  = (uint8_t)(run - 3);
                nrle++;
                cl_freq[17]++;
                i += run;
            } else {
                while (run-- > 0) {
                    rle_sym[nrle] = 0u;
                    rle_ex[nrle]  = 0u;
                    nrle++;
                    cl_freq[0]++;
                    i++;
                }
            }
        } else {
            rle_sym[nrle] = v;
            rle_ex[nrle]  = 0u;
            nrle++;
            cl_freq[v]++;
            i++;
            run--;
            while (run >= 3) {
                int take = (run > 6) ? 6 : run;
                rle_sym[nrle] = 16u;
                rle_ex[nrle]  = (uint8_t)(take - 3);
                nrle++;
                cl_freq[16]++;
                run -= take;
                i   += take;
            }
            while (run-- > 0) {
                rle_sym[nrle] = v;
                rle_ex[nrle]  = 0u;
                nrle++;
                cl_freq[v]++;
                i++;
            }
        }
    }

    uint8_t cl_lens[19];
    uint16_t cl_codes[19];
    huff_make_lens(cl_freq, 19, 7, cl_lens);
    huff_make_codes(cl_lens, 19, cl_codes);

    int ncl = 19;
    while (ncl > 4 && cl_lens[k_cl_order[ncl - 1]] == 0u) ncl--;

    bw_put(bw, is_final ? 1u : 0u, 1);
    bw_put(bw, 2u, 2);
    bw_put(bw, (uint32_t)(nlit - 257), 5);
    bw_put(bw, (uint32_t)(ndist - 1),  5);
    bw_put(bw, (uint32_t)(ncl - 4),    4);
    for (int i = 0; i < ncl; i++) bw_put(bw, cl_lens[k_cl_order[i]], 3);
    for (int i = 0; i < nrle; i++) {
        uint8_t s = rle_sym[i];
        bw_put(bw, cl_codes[s], cl_lens[s]);
        if (s == 16u)      bw_put(bw, rle_ex[i], 2);
        else if (s == 17u) bw_put(bw, rle_ex[i], 3);
        else if (s == 18u) bw_put(bw, rle_ex[i], 7);
    }
    for (size_t i = 0u; i < ntok; i++) {
        if (toks[i].dist == 0u) {
            uint16_t lit = toks[i].lit_or_len;
            bw_put(bw, lit_codes[lit], lit_lens[lit]);
        } else {
            uint32_t mlen  = (uint32_t)toks[i].lit_or_len - 254u;
            uint32_t mdist = (uint32_t)toks[i].dist;
            uint32_t leb = 0u, lev = 0u, deb = 0u, dev = 0u;
            int lsym = encode_len_sym(mlen, &leb, &lev);
            int dsym = encode_dist_sym(mdist, &deb, &dev);
            bw_put(bw, lit_codes[lsym], lit_lens[lsym]);
            if (leb > 0u) bw_put(bw, lev, (int)leb);
            bw_put(bw, dist_codes[dsym], dist_lens[dsym]);
            if (deb > 0u) bw_put(bw, dev, (int)deb);
        }
    }
    bw_put(bw, lit_codes[256], lit_lens[256]);
    free(toks);
}

static uint8_t *deflate_raw_split(const uint8_t *src, size_t src_len,
                                  size_t split_off, size_t *out_len) {
    int32_t *head = (int32_t *)malloc(LZ_HASH_SIZE * sizeof(int32_t));
    int32_t *prev = (int32_t *)malloc(LZ_WIN_SIZE * sizeof(int32_t));
    for (size_t i = 0u; i < LZ_HASH_SIZE; i++) head[i] = -1;
    for (size_t i = 0u; i < LZ_WIN_SIZE; i++)  prev[i] = -1;

    bitw_t bw;
    bw_init(&bw, src_len / 2u + 1024u);
    if (split_off > 0u && split_off < src_len) {
        deflate_emit_block(&bw, src, 0u, split_off, src_len, false, head, prev);
        deflate_emit_block(&bw, src, split_off, src_len, src_len, true, head, prev);
    } else {
        deflate_emit_block(&bw, src, 0u, src_len, src_len, true, head, prev);
    }
    bw_flush(&bw);
    free(head);
    free(prev);

    *out_len = bw.len;
    return bw.buf;
}

/* ==================== Main Packer ==================== */

static const site_doc_page_t *find_extra_doc(const char *slug) {
    for (uint32_t i = 0u; i < EXTRA_DOC_COUNT; i++) {
        if (strcmp(k_extra_docs[i].slug, slug) == 0) return &k_extra_docs[i];
    }
    return NULL;
}

static uint32_t align4(uint32_t v) { return (v + 3u) & ~3u; }

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <out_header.h>\n", argv[0]);
        return 2;
    }
    const char *out_path = argv[1];

    /* 1. Merge g_site_docs + k_extra_docs in exact `igni doc` display order */
    const site_doc_page_t *merged_docs[SITE_DOC_COUNT + EXTRA_DOC_COUNT];
    uint32_t doc_n = 0u;
    for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
        const site_doc_page_t *p = site_get_doc_page(i);
        const site_doc_page_t *ov = find_extra_doc(p->slug);
        merged_docs[doc_n++] = ov ? ov : p;
    }
    for (uint32_t i = 0u; i < EXTRA_DOC_COUNT; i++) {
        bool in_base = false;
        for (uint32_t j = 0u; j < SITE_DOC_COUNT; j++) {
            if (strcmp(site_get_doc_page(j)->slug, k_extra_docs[i].slug) == 0) { in_base = true; break; }
        }
        if (!in_base) merged_docs[doc_n++] = &k_extra_docs[i];
    }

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

    iui_doc_rec_t *doc_recs = (iui_doc_rec_t *)calloc(doc_n, sizeof(iui_doc_rec_t));
    for (uint32_t i = 0u; i < doc_n; i++) {
        const site_doc_page_t *p = merged_docs[i];
        doc_recs[i].slug         = sp_intern(&sp, p->slug);
        doc_recs[i].section      = sp_intern(&sp, p->section);
        doc_recs[i].title        = sp_intern(&sp, p->title);
        doc_recs[i].subtitle     = sp_intern(&sp, p->subtitle);
        doc_recs[i].badge        = sp_intern(&sp, p->badge);
        doc_recs[i].lead         = sp_intern(&sp, p->lead);
        doc_recs[i].body_a       = sp_intern(&sp, p->body_a);
        doc_recs[i].heading_b    = sp_intern(&sp, p->heading_b);
        doc_recs[i].body_b       = sp_intern(&sp, p->body_b);
        doc_recs[i].code_title   = sp_intern(&sp, p->code_title);
        doc_recs[i].code_snippet = sp_intern(&sp, p->code_snippet);
        doc_recs[i].demo_title   = sp_intern(&sp, p->demo_title);
        doc_recs[i].demo_caption = sp_intern(&sp, p->demo_caption);
    }

    iui_comp_page_rec_t *cp_recs = (iui_comp_page_rec_t *)calloc(SITE_COMP_COUNT, sizeof(iui_comp_page_rec_t));
    iui_comp_prop_rec_t *pr_recs = (iui_comp_prop_rec_t *)calloc(total_props ? total_props : 1u, sizeof(iui_comp_prop_rec_t));
    uint32_t pr_pos = 0u;
    for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {
        const site_comp_page_t *p = site_get_comp_page(i);
        cp_recs[i].slug          = sp_intern(&sp, p->slug);
        cp_recs[i].category      = sp_intern(&sp, p->category);
        cp_recs[i].title         = sp_intern(&sp, p->title);
        cp_recs[i].short_label   = sp_intern(&sp, p->short_label);
        cp_recs[i].subtitle      = sp_intern(&sp, p->subtitle);
        cp_recs[i].badge         = sp_intern(&sp, p->badge);
        cp_recs[i].overview      = sp_intern(&sp, p->overview);
        cp_recs[i].code_title    = sp_intern(&sp, p->code_title);
        cp_recs[i].code_snippet  = sp_intern(&sp, p->code_snippet);
        cp_recs[i].kb_contract   = sp_intern(&sp, p->kb_contract);
        cp_recs[i].wcag_contract = sp_intern(&sp, p->wcag_contract);
        cp_recs[i].prop_start    = pr_pos;
        cp_recs[i].prop_count    = p->prop_count;
        for (uint32_t j = 0u; j < p->prop_count; j++) {
            pr_recs[pr_pos].name    = sp_intern(&sp, p->props[j].name);
            pr_recs[pr_pos].type    = sp_intern(&sp, p->props[j].type);
            pr_recs[pr_pos].def_val = sp_intern(&sp, p->props[j].def_val);
            pr_recs[pr_pos].desc    = sp_intern(&sp, p->props[j].desc);
            pr_pos++;
        }
    }

    iui_comp_cat_rec_t *cat_recs = (iui_comp_cat_rec_t *)calloc(cat_n, sizeof(iui_comp_cat_rec_t));
    for (uint32_t i = 0u; i < cat_n; i++) {
        cat_recs[i].name     = sp_intern(&sp, cat[i].name);
        cat_recs[i].category = sp_intern(&sp, cat[i].category);
        cat_recs[i].page_idx = cat[i].page_idx;
        cat_recs[i].badge    = sp_intern(&sp, cat[i].badge);
        cat_recs[i].summary  = sp_intern(&sp, cat[i].summary);
        cat_recs[i].icon     = (uint32_t)cat[i].icon;
    }

    iui_api_sym_rec_t   *api_recs   = (iui_api_sym_rec_t *)calloc(SITE_API_SYM_COUNT, sizeof(iui_api_sym_rec_t));
    iui_api_param_rec_t *ap_recs    = (iui_api_param_rec_t *)calloc(total_api_params ? total_api_params : 1u, sizeof(iui_api_param_rec_t));
    uint32_t ap_pos = 0u;
    for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
        const site_api_sym_t *s = &k_site_api_syms[i];
        api_recs[i].name         = sp_intern(&sp, s->name);
        api_recs[i].category     = sp_intern(&sp, s->category);
        api_recs[i].header       = sp_intern(&sp, s->header);
        api_recs[i].chapter_slug = sp_intern(&sp, s->chapter_slug);
        api_recs[i].signature    = sp_intern(&sp, s->signature);
        api_recs[i].summary      = sp_intern(&sp, s->summary);
        api_recs[i].param_start  = ap_pos;
        api_recs[i].related[0]   = s->related[0];
        api_recs[i].related[1]   = s->related[1];
        api_recs[i].related[2]   = s->related[2];
        api_recs[i].kind         = (uint8_t)s->kind;
        api_recs[i].param_count  = s->param_count;
        for (uint8_t j = 0u; j < s->param_count; j++) {
            ap_recs[ap_pos].name = sp_intern(&sp, s->params[j].name);
            ap_recs[ap_pos].type = sp_intern(&sp, s->params[j].type);
            ap_recs[ap_pos].desc = sp_intern(&sp, s->params[j].desc);
            ap_pos++;
        }
    }

    /* 3. Assemble contiguous aligned flat binary blob */
    iui_doc_blob_hdr_t hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.magic           = IUI_DOC_BLOB_MAGIC;
    hdr.version         = IUI_DOC_BLOB_VERSION;
    hdr.doc_count       = doc_n;
    hdr.comp_page_count = SITE_COMP_COUNT;
    hdr.comp_prop_count = total_props;
    hdr.comp_cat_count  = cat_n;
    hdr.api_sym_count   = SITE_API_SYM_COUNT;
    hdr.api_param_count = total_api_params;

    uint32_t off = align4((uint32_t)sizeof(hdr));
    hdr.docs_off       = off; off += align4(doc_n * (uint32_t)sizeof(iui_doc_rec_t));
    hdr.comp_pages_off = off; off += align4(SITE_COMP_COUNT * (uint32_t)sizeof(iui_comp_page_rec_t));
    hdr.comp_props_off = off; off += align4(total_props * (uint32_t)sizeof(iui_comp_prop_rec_t));
    hdr.comp_cat_off   = off; off += align4(cat_n * (uint32_t)sizeof(iui_comp_cat_rec_t));
    hdr.api_syms_off   = off; off += align4(SITE_API_SYM_COUNT * (uint32_t)sizeof(iui_api_sym_rec_t));
    hdr.api_params_off = off; off += align4(total_api_params * (uint32_t)sizeof(iui_api_param_rec_t));
    hdr.strtab_off     = off;
    hdr.strtab_size    = sp.size;
    uint32_t raw_size  = off + sp.size;

    uint8_t *raw = (uint8_t *)calloc(1u, raw_size);
    memcpy(raw,                      &hdr,     sizeof(hdr));
    memcpy(raw + hdr.docs_off,       doc_recs, doc_n * sizeof(iui_doc_rec_t));
    memcpy(raw + hdr.comp_pages_off, cp_recs,  SITE_COMP_COUNT * sizeof(iui_comp_page_rec_t));
    if (total_props > 0u) memcpy(raw + hdr.comp_props_off, pr_recs, total_props * sizeof(iui_comp_prop_rec_t));
    memcpy(raw + hdr.comp_cat_off,   cat_recs, cat_n * sizeof(iui_comp_cat_rec_t));
    memcpy(raw + hdr.api_syms_off,   api_recs, SITE_API_SYM_COUNT * sizeof(iui_api_sym_rec_t));
    if (total_api_params > 0u) memcpy(raw + hdr.api_params_off, ap_recs, total_api_params * sizeof(iui_api_param_rec_t));
    memcpy(raw + hdr.strtab_off,     sp.data,  sp.size);

    free(doc_recs); free(cp_recs); free(pr_recs); free(cat_recs); free(api_recs); free(ap_recs);
    sp_free(&sp);

    /* 4. Compress with pure-C11 RFC 1951 DEFLATE (2 blocks: binary POD tables + ASCII string pool) & self-verify */
    size_t zlen = 0u;
    uint8_t *zbuf = deflate_raw_split(raw, raw_size, hdr.strtab_off, &zlen);

    uint8_t *check = (uint8_t *)malloc(raw_size);
    size_t check_len = 0u;
    bool ok = iui_minipng_inflate_raw(zbuf, zlen, check, raw_size, &check_len) &&
              check_len == raw_size && memcmp(raw, check, raw_size) == 0;
    free(check);
    free(raw);
    if (!ok) {
        fprintf(stderr, "ERROR: gen_doc_blob DEFLATE roundtrip verification FAILED!\n");
        free(zbuf);
        return 1;
    }

    /* 5. Emit C header */
    FILE *fp = fopen(out_path, "wb");
    if (!fp) {
        fprintf(stderr, "ERROR: cannot write %s\n", out_path);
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
    fclose(fp);
    free(zbuf);

    printf("gen_doc_blob: %u docs, %u comp pages, %u components, %u API syms -> %u B raw -> %zu B DEFLATE (%.1f%%)\n",
           doc_n, (unsigned)SITE_COMP_COUNT, cat_n, (unsigned)SITE_API_SYM_COUNT,
           raw_size, zlen, 100.0 * (double)zlen / (double)raw_size);
    return 0;
}
