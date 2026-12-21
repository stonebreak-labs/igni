#ifndef IGNITE_FLAGSHIP_SITE_VIEW_MANIFESTO_H
#define IGNITE_FLAGSHIP_SITE_VIEW_MANIFESTO_H

#include "site_state.h"
#include "site_benchmarks_data.h"

/* ==================== Section 2: Engineering Manifesto (#/manifesto) ==================== */

typedef struct {
    site_app_t *app;
    iui_node_t  bypass_vec;
    iui_node_t  bypass_txt;
    iui_node_t  stage_cards[5];
    iui_node_t  stage3_sub;
    iui_sig_t   pulse_sig;
    iui_timer_t pulse_timer;
    int32_t     last_mode;
    bool        mode_inited;
} manifesto_pipe_rt_t;

typedef struct {
    const char *sym;        /* UTF-8 section symbol citation: "§1" .. "§9" */
    const char *short_lbl;  /* Concise label for annotated citation pill */
    const char *title;      /* Full title in Sources Cited */
    const char *note;       /* Concise engineering note */
    const char *url;        /* Canonical reference URL */
} manifesto_ref_t;

#define MANIFESTO_REF_COUNT 16u

static const manifesto_ref_t k_manifesto_refs[MANIFESTO_REF_COUNT] = {
    { "\xC2\xA7" "1", "Zed / GPUI", "Zed / GPUI",
      "GPU-accelerated Rust UI framework proving native rendering beats browser runtimes.",
      "https://www.gpui.rs/" },
    { "\xC2\xA7" "2", "SolidJS", "SolidJS",
      "Fine-grained reactive signals and mount-once components without virtual DOM diffing.",
      "https://www.solidjs.com/" },
    { "\xC2\xA7" "3", "Mike Acton — DOD", "Mike Acton — Data-Oriented Design and C++ (CppCon 2014)",
      "Struct-of-Arrays cache locality and designing around real memory transformations.",
      "https://www.youtube.com/watch?v=rX0ItVEVjHc" },
    { "\xC2\xA7" "4", "Handmade Network", "Handmade Network Manifesto",
      "Hardware respect, explicit memory ownership, and rejecting unnecessary layers.",
      "https://handmade.network/manifesto" },
    { "\xC2\xA7" "5", "Evan Wallace — erf", "Evan Wallace — Fast Rounded Rectangle Shadows",
      "Closed-form analytical erf integral used for Ignite UI's single-quad drop shadows.",
      "https://madebyevan.com/shaders/fast-rounded-rectangle-shadows/" },
    { "\xC2\xA7" "6", "FreeType Hinting", "FreeType — Text Rendering & Stem Darkening",
      "Vertical-only hinting, stem darkening, and grayscale text without OLED RGB fringing.",
      "https://freetype.org/freetype2/docs/hinting/text-rendering-general.html" },
    { "\xC2\xA7" "7", "SQLite Testing", "How SQLite Is Tested",
      "Treating exhaustive automated testing and deterministic fuzzing as core architecture.",
      "https://sqlite.org/testing.html" },
    { "\xC2\xA7" "8", "TigerStyle", "TigerBeetle — TigerStyle Engineering Guide",
      "Strict safety, performance, and simplicity budgets enforced directly in the build.",
      "https://github.com/tigerbeetle/tigerbeetle/blob/main/docs/TIGER_STYLE.md" },
    { "\xC2\xA7" "9", "W3C WCAG 2.2", "W3C WCAG 2.2 & Deque axe-core",
      "Linearized contrast ratios and automated accessibility rules pulled into core.",
      "https://www.w3.org/TR/WCAG22/" },
    { "\xC2\xA7" "10", "Bun 1.5 AOT", "Bun 1.5 — Native Ahead-of-Time Compilation",
      "Compiling JS/TS ahead-of-time to native machine code (cutting production tool CPU & memory ~40%) — an early sign of stack collapse.",
      "https://bun.sh/blog/bun-v1.5" },
    { "\xC2\xA7" "11", "Figma WASM", "Figma — WebAssembly Cut Figma's Load Time by 3x",
      "Bypassing the browser DOM with a C++ engine compiled to WebAssembly and GPU rendering.",
      "https://www.figma.com/blog/webassembly-cut-figmas-load-time-by-3x/" },
    { "\xC2\xA7" "12", "Ghostty", "Ghostty — Fast, Native, GPU-Accelerated Terminal",
      "Shared systems-language core (libghostty) proving native GPU apps beat web wrappers on latency and craft.",
      "https://ghostty.org/" },
    { "\xC2\xA7" "13", "Armin Ronacher — CLIs", "Armin Ronacher — Tools: Code Is All You Need",
      "Why composable CLI tools and shell workflows outperform bloated MCP schemas on token cost, speed, and reliability.",
      "https://lucumr.pocoo.org/2025/7/3/tools/" },
    { "\xC2\xA7" "14", "Anthropic — Agent SDK", "Anthropic — Building Agents with the Claude Agent SDK",
      "Why giving AI agents a terminal and native CLIs beats brittle GUI wrappers or custom API plumbing.",
      "https://www.anthropic.com/engineering/building-agents-with-the-claude-agent-sdk" },
    { "\xC2\xA7" "15", "Photoshop on Web", "Chrome & Adobe — Photoshop's Journey to the Web (web.dev)",
      "Compiling Adobe's native C++ engine directly to WebAssembly — proving real native software can ship over HTTP in a browser tab.",
      "https://web.dev/case-studies/ps-on-the-web" },
    { "\xC2\xA7" "16", "LiveView Native", "DockYard — Phoenix LiveView Native",
      "Pioneered the 'native over the wire' framing — replacing WebViews with lightweight updates driven directly to native clients.",
      "https://native.live/" },
};

typedef struct {
    site_app_t *app;
    iui_sig_t   active_ref;      /* i32: -1 = none, 0..11 = highlighted source row */
    iui_node_t  ref_rows[MANIFESTO_REF_COUNT];
    iui_node_t  ref_badges[MANIFESTO_REF_COUNT];
    iui_node_t  ref_badge_txts[MANIFESTO_REF_COUNT];
    iui_node_t  ref_open_btns[MANIFESTO_REF_COUNT];
} manifesto_cite_rt_t;

typedef struct {
    manifesto_cite_rt_t *crt;
    iui_node_t           pill;
    uint32_t             ref_idx;
} manifesto_cite_pill_ud_t;

typedef struct {
    site_app_t *app;
    const char *label;
    const char *url;
} manifesto_src_ud_t;

static void manifesto_pipe_stop_timer(iui_ctx_t *ctx, manifesto_pipe_rt_t *rt) {
    if (!rt) return;
    if (!iui_timer_is_null(rt->pulse_timer)) {
        iui_timer_cancel(ctx, rt->pulse_timer);
        rt->pulse_timer = IUI_TIMER_NULL;
    }
}

static void manifesto_pipe_tick(iui_ctx_t *ctx, void *ud) {
    manifesto_pipe_rt_t *rt = (manifesto_pipe_rt_t *)ud;
    if (!rt) return;
    float p = iui_sig_get_f32(ctx, rt->pulse_sig);
    if (p < 0.0f) {
        manifesto_pipe_stop_timer(ctx, rt);
        return;
    }
    p += 0.024f; /* ~660 ms total at 16 ms cadence, then settles cleanly to 0% idle CPU */
    if (p >= 1.0f) {
        manifesto_pipe_stop_timer(ctx, rt);
        iui_sig_set_f32(ctx, rt->pulse_sig, -1.0f);
    } else {
        iui_sig_set_f32(ctx, rt->pulse_sig, p);
    }
}

static void manifesto_pipe_trigger_pulse(iui_ctx_t *ctx, manifesto_pipe_rt_t *rt) {
    if (!ctx || !rt) return;
    manifesto_pipe_stop_timer(ctx, rt);
    iui_sig_set_f32(ctx, rt->pulse_sig, 0.001f);
    rt->pulse_timer = iui_timer_every(ctx, 16u, manifesto_pipe_tick, rt);
}

static void manifesto_on_send_pulse(iui_ev_t *ev, void *ud) {
    manifesto_pipe_rt_t *rt = (manifesto_pipe_rt_t *)ud;
    if (!ev || !ev->ctx || !rt) return;
    manifesto_pipe_trigger_pulse(ev->ctx, rt);
}

static void manifesto_on_open_source(iui_ev_t *ev, void *ud) {
    const manifesto_src_ud_t *su = (const manifesto_src_ud_t *)ud;
    if (!ev || !ev->ctx || !su || !su->url) return;
    bool opened = iui_open_url(ev->ctx, su->url);
    if (opened) {
        if (su->app && su->app->toasts) {
            char msg[128];
            snprintf(msg, sizeof(msg), "Opened %s", su->label ? su->label : su->url);
            iui_toast_push(su->app->toasts, msg, IUI_TONE_SUCCESS, 1900u);
        }
    } else {
        iui_clipboard_set(ev->ctx, su->url, strlen(su->url));
        if (su->app && su->app->toasts) {
            char msg[128];
            snprintf(msg, sizeof(msg), "Copied URL: %s", su->label ? su->label : su->url);
            iui_toast_push(su->app->toasts, msg, IUI_TONE_ACCENT, 1900u);
        }
    }
}

static void manifesto_on_copy_source(iui_ev_t *ev, void *ud) {
    const manifesto_src_ud_t *su = (const manifesto_src_ud_t *)ud;
    if (!ev || !ev->ctx || !su || !su->url) return;
    iui_clipboard_set(ev->ctx, su->url, strlen(su->url));
    if (su->app && su->app->toasts) {
        char msg[128];
        snprintf(msg, sizeof(msg), "Copied URL: %s", su->label ? su->label : su->url);
        iui_toast_push(su->app->toasts, msg, IUI_TONE_SUCCESS, 1900u);
    }
}

static void manifesto_on_cite_enter(iui_ev_t *ev, void *ud) {
    const manifesto_cite_pill_ud_t *pu = (const manifesto_cite_pill_ud_t *)ud;
    if (!ev || !ev->ctx || !pu || !iui_node_is_alive(ev->ctx, pu->pill)) return;
    iui_style_t st = *iui_node_get_style(ev->ctx, pu->pill);
    st.bg_tok     = IUI_TOK_SURFACE_TINTED;
    st.border_w   = 0.0f;
    st.border_tok = IUI_TOK_NONE;
    iui_node_set_style(ev->ctx, pu->pill, &st);
}

static void manifesto_on_cite_leave(iui_ev_t *ev, void *ud) {
    const manifesto_cite_pill_ud_t *pu = (const manifesto_cite_pill_ud_t *)ud;
    if (!ev || !ev->ctx || !pu || !iui_node_is_alive(ev->ctx, pu->pill)) return;
    iui_style_t st = *iui_node_get_style(ev->ctx, pu->pill);
    st.bg_tok     = IUI_TOK_SURFACE_CARD;
    st.border_w   = 0.0f;
    st.border_tok = IUI_TOK_NONE;
    iui_node_set_style(ev->ctx, pu->pill, &st);
}

static void manifesto_jump_to_ref(iui_ctx_t *ctx, manifesto_cite_rt_t *crt, uint32_t ref_idx) {
    if (!ctx || !crt || ref_idx >= MANIFESTO_REF_COUNT) return;
    iui_sig_set_i32(ctx, crt->active_ref, (int32_t)ref_idx);
    iui_node_t target = crt->ref_rows[ref_idx];
    if (iui_node_is_alive(ctx, target)) {
        (void)iui_node_scroll_into_view(ctx, target, NULL);
    }
    iui_node_t open_btn = crt->ref_open_btns[ref_idx];
    if (iui_node_is_alive(ctx, open_btn)) {
        iui_focus_set(ctx, open_btn);
    }
    if (crt->app && crt->app->toasts) {
        char msg[128];
        snprintf(msg, sizeof(msg), "Jumped to %s — %s",
                 k_manifesto_refs[ref_idx].sym,
                 k_manifesto_refs[ref_idx].short_lbl);
        iui_toast_push(crt->app->toasts, msg, IUI_TONE_ACCENT, 1700u);
    }
}

static void manifesto_on_cite_click(iui_ev_t *ev, void *ud) {
    const manifesto_cite_pill_ud_t *pu = (const manifesto_cite_pill_ud_t *)ud;
    if (!ev || !ev->ctx || !pu) return;
    manifesto_jump_to_ref(ev->ctx, pu->crt, pu->ref_idx);
}

static void manifesto_on_inline_cite_click(iui_ctx_t *ctx, iui_node_t node, uint32_t link_id, void *ud) {
    (void)node;
    manifesto_cite_rt_t *crt = (manifesto_cite_rt_t *)ud;
    if (!ctx || !crt || link_id == 0u || link_id > MANIFESTO_REF_COUNT) return;
    manifesto_jump_to_ref(ctx, crt, link_id - 1u);
}

static void manifesto_cite_sync(iui_ctx_t *ctx, void *ud) {
    manifesto_cite_rt_t *crt = (manifesto_cite_rt_t *)ud;
    if (!crt) return;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    int32_t act = iui_sig_get_i32(ctx, crt->active_ref);
    for (uint32_t ri = 0u; ri < MANIFESTO_REF_COUNT; ri++) {
        bool is_act = ((int32_t)ri == act);
        if (iui_node_is_alive(ctx, crt->ref_rows[ri])) {
            iui_node_set_bg_tok(ctx, crt->ref_rows[ri],
                                is_act ? IUI_TOK_SURFACE_TINTED : IUI_TOK_NONE);
        }
        if (iui_node_is_alive(ctx, crt->ref_badges[ri])) {
            iui_style_t bst = *iui_node_get_style(ctx, crt->ref_badges[ri]);
            bst.bg_tok     = is_act ? IUI_TOK_ACCENT : IUI_TOK_SURFACE_TINTED;
            bst.border_w   = 0.0f;
            bst.border_tok = IUI_TOK_NONE;
            iui_node_set_style(ctx, crt->ref_badges[ri], &bst);
        }
        if (iui_node_is_alive(ctx, crt->ref_badge_txts[ri])) {
            iui_color_tok_t fg = is_act ? IUI_TOK_ACCENT_ON : IUI_TOK_ACCENT_FG;
            iui_node_set_text_style(ctx, crt->ref_badge_txts[ri], IUI_TYPE_SMALL,
                                    fg, iui_rgba(0.0f, 0.0f, 0.0f, 0.0f), false);
            iui_text_span_t bsp;
            memset(&bsp, 0, sizeof(bsp));
            bsp.start  = 0u;
            bsp.len    = (uint32_t)strlen(k_manifesto_refs[ri].sym);
            bsp.fg_tok = fg;
            bsp.bold   = true;
            iui_node_set_text_spans(ctx, crt->ref_badge_txts[ri], &bsp, 1u);
        }
    }
}

/* Build a wrapped body paragraph and automatically highlight every inline UTF-8
   "§N" section-symbol citation as a clickable, bold, underlined accent link span. */
static iui_node_t manifesto_build_cited_text(iui_ctx_t *ctx, manifesto_cite_rt_t *crt, const char *text) {
    iui_node_t n = iui_build_text(ctx, text, &(iui_text_t){
        .role       = IUI_TYPE_BODY,
        .fg_tok     = IUI_TOK_FG_SECONDARY,
        .wrap       = true,
        .selectable = true,
    });
    if (!text) return n;

    iui_text_span_t spans[16];
    uint32_t count = 0u;
    size_t len = strlen(text);
    for (size_t pos = 0u; pos + 2u < len && count < 16u; ) {
        if ((unsigned char)text[pos] == 0xC2u && (unsigned char)text[pos + 1u] == 0xA7u &&
            text[pos + 2u] >= '0' && text[pos + 2u] <= '9') {
            size_t end = pos + 2u;
            uint32_t num = 0u;
            while (end < len && text[end] >= '0' && text[end] <= '9') {
                num = num * 10u + (uint32_t)(text[end] - '0');
                end++;
            }
            iui_text_span_t sp;
            memset(&sp, 0, sizeof(sp));
            sp.start     = (uint32_t)pos;
            sp.len       = (uint32_t)(end - pos);
            sp.fg_tok    = IUI_TOK_ACCENT_FG;
            sp.bold      = true;
            sp.underline = true;
            sp.link_id   = (num >= 1u && num <= MANIFESTO_REF_COUNT) ? num : 0u;
            spans[count++] = sp;
            pos = end;
        } else {
            pos++;
        }
    }
    if (count > 0u) {
        iui_node_set_text_spans(ctx, n, spans, count);
        if (crt) {
            iui_node_set_span_click(ctx, n, manifesto_on_inline_cite_click, crt);
        }
    }
    return n;
}

/* Build a refined wrapping strip of interactive annotated citation pills
   ("§1  Zed / GPUI ->") that smoothly jump to & highlight the matching source. */
static void manifesto_build_cite_strip(iui_ctx_t *ctx, manifesto_cite_rt_t *crt,
                                       const uint32_t *indices, uint32_t count) {
    if (!ctx || !crt || !indices || count == 0u) return;
    iui_node_t row = iui_build_row(ctx, &(iui_row_t){
        .gap = iui_rem(0.42f), .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f),
    });
    iui_builder_push(ctx, row);
    for (uint32_t ci = 0u; ci < count; ci++) {
        uint32_t ridx = indices[ci];
        if (ridx >= MANIFESTO_REF_COUNT) continue;
        const manifesto_ref_t *rf = &k_manifesto_refs[ridx];

        char a11y[96];
        snprintf(a11y, sizeof(a11y), "Jump to citation %s: %s", rf->sym, rf->short_lbl);

        iui_node_t pill = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .gap = iui_rem(0.38f),
                        .pad = iui_pad_trbl_rem(0.24f, 0.58f, 0.24f, 0.28f),
                        .min_h = iui_rem(2.05f), .max_w = iui_pct(100.0f),
                        .cursor = IUI_CURSOR_POINTER },
            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 1.0f },
            .role   = IUI_A11Y_ROLE_BUTTON,
            .a11y_label = a11y,
        });
        iui_a11y_set_states(ctx, pill, IUI_A11Y_STATE_FOCUSABLE, true);

        iui_builder_push(ctx, pill);
        /* Glowing tinted section-symbol badge inside the pill */
        iui_node_t sym_box = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                        .pad = iui_pad_xy_rem(0.40f, 0.10f), .no_shrink = true },
            .style  = { .bg_tok = IUI_TOK_SURFACE_TINTED, .radius_rem = 0.75f },
        });
        iui_builder_push(ctx, sym_box);
        iui_node_t sym_txt = iui_build_text(ctx, rf->sym, &(iui_text_t){
            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .no_shrink = true,
        });
        {
            iui_text_span_t ssp;
            memset(&ssp, 0, sizeof(ssp));
            ssp.start  = 0u;
            ssp.len    = (uint32_t)strlen(rf->sym);
            ssp.fg_tok = IUI_TOK_ACCENT_FG;
            ssp.bold   = true;
            iui_node_set_text_spans(ctx, sym_txt, &ssp, 1u);
        }
        iui_builder_pop(ctx);

        (void)iui_build_text(ctx, rf->short_lbl, &(iui_text_t){
            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .overflow = IUI_TEXT_ELLIPSIS,
        });
        (void)iui_build_icon(ctx, IUI_ICON_ARROW_RIGHT, &(iui_icon_spec_t){
            .size_rem = 0.72f, .fg_tok = IUI_TOK_ACCENT_FG,
        });
        iui_builder_pop(ctx);

        manifesto_cite_pill_ud_t *pu = (manifesto_cite_pill_ud_t *)iui_scope_calloc(
            ctx, 1u, sizeof(manifesto_cite_pill_ud_t));
        if (pu) {
            pu->crt     = crt;
            pu->pill    = pill;
            pu->ref_idx = ridx;
            iui_node_on(ctx, pill, IUI_EV_POINTER_ENTER, false, manifesto_on_cite_enter, pu);
            iui_node_on(ctx, pill, IUI_EV_POINTER_LEAVE, false, manifesto_on_cite_leave, pu);
            iui_node_on(ctx, pill, IUI_EV_CLICK,         false, manifesto_on_cite_click, pu);
        }
    }
    iui_builder_pop(ctx);
}

static float manifesto_stage_glow(float pulse, float center, float radius) {
    if (pulse < 0.0f) return 0.0f;
    float d = fabsf(pulse - center) / radius;
    if (d >= 1.0f) return 0.0f;
    float t = 1.0f - d;
    return t * t * (3.0f - 2.0f * t); /* smoothstep peak */
}

/* Interactive Architecture Diagram: animated glowing pulse + stroke-only bypass arc + 5 lifting stage cards */
static void manifesto_pipe_sync(iui_ctx_t *ctx, void *ud) {
    manifesto_pipe_rt_t *rt = (manifesto_pipe_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    int32_t mode = iui_sig_get_i32(ctx, rt->app->man_pipe_mode);
    float pulse  = iui_sig_get_f32(ctx, rt->pulse_sig);
    bool paint_only = (mode == 0);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!tok) return;

    bool mode_changed = false;
    /* Auto-fire a crisp 1-shot pulse whenever the user switches mode (calm on initial mount!) */
    if (!rt->mode_inited) {
        rt->mode_inited = true;
        rt->last_mode   = mode;
        mode_changed    = true;
    } else if (rt->last_mode != mode) {
        rt->last_mode = mode;
        mode_changed  = true;
        IUI_UNTRACK(ctx) {
            manifesto_pipe_trigger_pulse(ctx, rt);
        }
        pulse = 0.001f;
    }

    /* 1. Stroke-only curved bypass arc + closed glowing pulse orb (open paths never auto-fill!) */
    if (iui_node_is_alive(ctx, rt->bypass_vec)) {
        if (paint_only) {
            iui_path_t p;
            iui_path_init(&p, iui_alloc_default());

            /* Open quadratic Bezier from Stage 2 (~30%) to Stage 4 (~70%) in 600x44 viewBox */
            iui_path_move_to(&p, 180.0f, 38.0f);
            iui_path_quad_to(&p, 300.0f, 4.0f, 420.0f, 38.0f);
            /* Tangent-aligned arrowhead at t=1 */
            iui_path_move_to(&p, 408.9f, 40.6f);
            iui_path_line_to(&p, 420.0f, 38.0f);
            iui_path_line_to(&p, 411.9f, 30.0f);

            /* Glowing closed circle zipping along the bypass arc when pulse is in [0.30 .. 0.72] */
            if (pulse >= 0.30f && pulse <= 0.72f) {
                float u = (pulse - 0.30f) / 0.42f;
                float inv = 1.0f - u;
                float ox = inv * inv * 180.0f + 2.0f * inv * u * 300.0f + u * u * 420.0f;
                float oy = inv * inv * 38.0f  + 2.0f * inv * u * 4.0f   + u * u * 38.0f;
                iui_path_circle(&p, ox, oy, 5.2f);
            }

            iui_node_set_vector(ctx, rt->bypass_vec, p.cmds, p.count,
                                tok->accent, tok->accent_fg, 2.4f);
            iui_node_set_vector_viewbox(ctx, rt->bypass_vec, 600.0f, 44.0f);
            iui_node_set_opacity(ctx, rt->bypass_vec, 1.0f);
            iui_path_free(&p);
        } else {
            iui_node_set_opacity(ctx, rt->bypass_vec, 0.0f);
        }
    }

    if (mode_changed && iui_node_is_alive(ctx, rt->bypass_txt)) {
        iui_node_set_text(ctx, rt->bypass_txt,
                          paint_only
                          ? "Skip layout -> paint only (0 layout passes)"
                          : "Layout needed -> runs dirty-subtree pass before painting");
        iui_node_set_text_style(ctx, rt->bypass_txt, IUI_TYPE_SMALL,
                                paint_only ? IUI_TOK_ACCENT_FG : IUI_TOK_FG_SECONDARY,
                                iui_rgba(0.0f, 0.0f, 0.0f, 0.0f), true);
    }

    /* 2. Stage timing centers & tactile paint-only lift + accent glow as the pulse travels */
    static const float k_centers_paint[5]  = { 0.12f, 0.30f, -9.0f, 0.72f, 0.90f };
    static const float k_centers_layout[5] = { 0.10f, 0.30f, 0.50f, 0.70f, 0.90f };

    for (int i = 0; i < 5; i++) {
        if (!iui_node_is_alive(ctx, rt->stage_cards[i])) continue;
        float center = paint_only ? k_centers_paint[i] : k_centers_layout[i];
        float glow   = (center > 0.0f) ? manifesto_stage_glow(pulse, center, 0.17f) : 0.0f;

        iui_style_t st = *iui_node_get_style(ctx, rt->stage_cards[i]);
        if (i == 2) {
            st.opacity    = paint_only ? 0.56f : 1.0f;
            st.bg_kind    = IUI_BG_SOLID;
            st.bg_tok     = (paint_only) ? IUI_TOK_SURFACE_ELEVATED
                          : (glow > 0.25f ? IUI_TOK_SURFACE_TINTED : IUI_TOK_SURFACE_ELEVATED);
            st.border_tok = paint_only ? IUI_TOK_NONE
                          : (glow > 0.20f ? IUI_TOK_WARNING_FG : IUI_TOK_WARNING_FG);
            st.border_w   = paint_only ? 0.0f : (glow > 0.25f ? 2.0f : 1.25f);
        } else {
            bool is_endpoint = (i == 1 || i == 3) && paint_only;
            st.opacity    = 1.0f;
            st.bg_kind    = IUI_BG_SOLID;
            st.bg_tok     = (glow > 0.25f || is_endpoint) ? IUI_TOK_SURFACE_TINTED : IUI_TOK_SURFACE_ELEVATED;
            st.border_tok = (glow > 0.20f) ? IUI_TOK_ACCENT_FG
                          : (is_endpoint ? IUI_TOK_ACCENT : IUI_TOK_NONE);
            st.border_w   = (glow > 0.25f) ? 2.0f : (is_endpoint ? 1.25f : 0.0f);
        }
        iui_node_set_style(ctx, rt->stage_cards[i], &st);

        iui_affine2d_t tf = iui_affine_identity();
        if (glow > 0.01f) {
            tf.ty = -3.5f * glow;
            tf.sx = 1.0f + 0.014f * glow;
            tf.sy = 1.0f + 0.014f * glow;
        }
        iui_node_set_transform(ctx, rt->stage_cards[i], tf);
    }

    if (mode_changed && iui_node_is_alive(ctx, rt->stage3_sub)) {
        iui_node_set_text(ctx, rt->stage3_sub,
                          paint_only ? "Skipped — 0 passes" : "Re-measures dirty subtree");
    }
}

/* ── Live Interactive Self-Audit Handler (Works identically in Vulkan & WASM!) ── */
static void manifesto_on_run_audit(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_ctx_t  *ctx = ev->ctx;
    if (!app || !ctx) return;

    (void)iui_layout_solve(ctx, app->win);

    double t0 = site_now_ms_f64(ctx);
    iui_audit_report_t rep;
    iui_audit_report_init(&rep, iui_alloc_default());
    bool pass = iui_audit_window(ctx, app->win, &rep);
    double elapsed_ms = site_now_ms_f64(ctx) - t0;
    if (elapsed_ms < 0.001) elapsed_ms = 0.001;

    uint32_t c_overflow = 0u, c_text = 0u, c_overlap = 0u, c_contrast = 0u, c_target = 0u;
    for (uint32_t i = 0u; i < rep.count; i++) {
        switch (rep.issues[i].code) {
            case IUI_AUDIT_OVERFLOW_X:
            case IUI_AUDIT_CHILD_OVERFLOW_X:
            case IUI_AUDIT_CHILD_OVERFLOW_Y:
                c_overflow++;
                break;
            case IUI_AUDIT_TEXT_OVERFLOW:
                c_text++;
                break;
            case IUI_AUDIT_SIBLING_OVERLAP:
                c_overlap++;
                break;
            case IUI_AUDIT_CONTRAST_LOW:
                c_contrast++;
                break;
            case IUI_AUDIT_HIT_TARGET_SMALL:
            case IUI_AUDIT_A11Y_LABEL_EMPTY:
                c_target++;
                break;
            default:
                break;
        }
    }

    iui_str_buf_t jbuf;
    iui_str_buf_init(&jbuf, iui_alloc_default());
    (void)iui_audit_write_json(&rep, &jbuf);

    char b_nodes[32], b_ov[32], b_txt[32], b_ovl[32], b_cr[32], b_tgt[32], b_sum[192];
    snprintf(b_nodes, sizeof(b_nodes), "%u", rep.nodes_checked);
    snprintf(b_ov,    sizeof(b_ov),    "%u", c_overflow);
    snprintf(b_txt,   sizeof(b_txt),   "%u", c_text);
    snprintf(b_ovl,   sizeof(b_ovl),   "%u", c_overlap);
    snprintf(b_cr,    sizeof(b_cr),    "%u", c_contrast);
    snprintf(b_tgt,   sizeof(b_tgt),   "%u", c_target);
    int32_t run_no = iui_sig_get_i32(ctx, app->man_audit_runs) + 1;
    snprintf(b_sum, sizeof(b_sum),
             "Audit #%d %s in %.2f ms  -  %u nodes audited  -  %u issues detected",
             (int)run_no, pass ? "PASS" : "ISSUES FOUND", elapsed_ms,
             rep.nodes_checked, rep.count);

    IUI_BATCH(ctx) {
        iui_sig_set_i32(ctx, app->man_audit_runs, run_no);
        iui_sig_set_str(ctx, app->man_audit_nodes, b_nodes);
        iui_sig_set_str(ctx, app->man_audit_overflows, b_ov);
        iui_sig_set_str(ctx, app->man_audit_text_ov, b_txt);
        iui_sig_set_str(ctx, app->man_audit_overlaps, b_ovl);
        iui_sig_set_str(ctx, app->man_audit_contrast, b_cr);
        iui_sig_set_str(ctx, app->man_audit_targets, b_tgt);
        iui_sig_set_str(ctx, app->man_audit_summary, b_sum);
        iui_sig_set_str(ctx, app->man_audit_json, iui_str_buf_cstr(&jbuf));
    }

    if (app->toasts) {
        char tmsg[96];
        snprintf(tmsg, sizeof(tmsg), "Live audit: %u nodes checked, %u issues (%.2f ms)",
                 rep.nodes_checked, rep.count, elapsed_ms);
        iui_toast_push(app->toasts, tmsg, pass ? IUI_TONE_SUCCESS : IUI_TONE_WARNING, 2200u);
    }

    iui_str_buf_free(&jbuf);
    iui_audit_report_free(&rep);
}

static void manifesto_on_copy_json(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    const char *js = iui_sig_get_str(ev->ctx, app->man_audit_json);
    if (js && js[0]) {
        iui_clipboard_set(ev->ctx, js, strlen(js));
        if (app->toasts) iui_toast_push(app->toasts, "Copied live audit JSON to clipboard", IUI_TONE_SUCCESS, 1800u);
    }
}

static void manifesto_on_go_comp(iui_ev_t *ev, void *ud)  { (void)ev; site_navigate_comp((site_app_t *)ud, 0); }
static void manifesto_on_go_docs(iui_ev_t *ev, void *ud)  { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_DOCS, 0); }
static void manifesto_on_go_bench(iui_ev_t *ev, void *ud) { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_BENCHMARKS, -1); }

static void manifesto_build_divider(iui_ctx_t *ctx) {
    (void)iui_build_box(ctx, &(iui_box_t){
        .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f) },
        .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE },
    });
}

static void manifesto_mount_section(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    float win_w = 1280.0f, win_h = 800.0f;
    iui_win_size(ctx, app->win, &win_w, &win_h);
    iui_bp_t bp = iui_breakpoint(iui_ctx_tokens(ctx), win_w);
    bool compact = (bp <= IUI_BP_MD);

    static const char *const k_pipe_modes[2]    = { "Paint-Only Signal", "Layout-Affecting Change" };
    static const char *const k_pipe_modes_sm[2] = { "Paint-Only", "Layout Change" };

    manifesto_pipe_rt_t *pipe_rt = (manifesto_pipe_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(manifesto_pipe_rt_t));
    if (pipe_rt) {
        pipe_rt->app         = app;
        pipe_rt->pulse_sig   = iui_sig_f32(ctx, -1.0f);
        pipe_rt->pulse_timer = IUI_TIMER_NULL;
    }

    manifesto_cite_rt_t *cite_rt = (manifesto_cite_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(manifesto_cite_rt_t));
    if (cite_rt) {
        cite_rt->app        = app;
        cite_rt->active_ref = iui_sig_i32(ctx, -1);
    }

    IUI_MOUNT(ctx, parent) {
        IUI_SCROLL(&(iui_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = (bp <= IUI_BP_SM) ? iui_pad_trbl_rem(0.85f, 0.95f, 1.75f, 0.45f)
                                     : iui_pad_trbl_rem(1.75f, 1.25f, 3.0f, 1.25f),
        }) {
            IUI_COL(&(iui_col_t){ .gap = iui_rem(1.5f), .align_x = IUI_CENTER, .w = iui_pct(100.0f) }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(2.0f),
                                .w = iui_pct(100.0f), .max_w = iui_rem(56.0f) },
                    .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Ignite UI Manifesto",
                }) {
                    /* ── 1. ESSAY HEADER & STONEBREAK LABS PULL-QUOTE ── */
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.85f), .w = iui_pct(100.0f) }) {
                        IUI_TEXT("MANIFESTO  -  STONEBREAK LABS",
                                 &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true });
                        iui_node_t title = IUI_TEXT(
                            "Why We Built a UI Framework in Plain C11",
                            &(iui_text_t){ .role = IUI_TYPE_H1, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                        iui_a11y_set_role(ctx, title, IUI_A11Y_ROLE_HEADING);
                        iui_a11y_set_heading_level(ctx, title, 1u);

                        (void)manifesto_build_cited_text(ctx, cite_rt,
                            "Building a fast desktop app today usually forces a bad trade-off. "
                            "Electron gives you modern layout and reactivity, but ships an entire browser and burns "
                            "hundreds of megabytes of RAM just to draw a small utility. "
                            "Established native toolkits like Qt and GTK pull in decades of accumulated tech debt, "
                            "sprawling dependencies, and layers of legacy bloat before you write your first screen. "
                            "Even newer Rust GPU frameworks like GPUI \xC2\xA7" "1 — which proved native GPU rendering beats browser "
                            "wrappers — come with hundreds of Cargo crates, multi-megabyte binaries, and slow rebuild loops.");
                        {
                            static const uint32_t k_intro_cites[1] = { 0u };
                            manifesto_build_cite_strip(ctx, cite_rt, k_intro_cites, 1u);
                        }

                        /* Crisp Pull-Quote Callout with 3px left accent stripe (zero 4-sided wireframe box) */
                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_ROW, .w = iui_pct(100.0f), .gap = iui_rem(0.95f),
                                        .pad = iui_pad_xy_rem(1.05f, 0.90f), .align_y = IUI_STRETCH },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 0.75f, .elev = IUI_ELEV_1,
                                        .backdrop_blur = 20.0f },
                        }) {
                            IUI_BOX(&(iui_box_t){
                                .layout = { .w = iui_px(3.0f), .no_shrink = true },
                                .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.15f },
                            }) {}
                            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.35f), .w = iui_grow(1.0f) }) {
                                IUI_TEXT(
                                    "\"Handmade shouldn't take years, modern shouldn't be bloated, strict shouldn't be slow, and AI shouldn't be slop.\"",
                                    &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true, .selectable = true });
                                IUI_TEXT(
                                    "Stonebreak Labs  -  Ignite UI pulls fine-grained reactivity, GPU rendering, and automated verification down to plain C11.",
                                    &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true });
                            }
                        }
                    }

                    /* ── 2. ANIMATED INTERACTIVE ARCHITECTURE PIPELINE DIAGRAM ── */
                    IUI_CARD(&(iui_card_t){
                        .title         = "How an Update Reaches the Screen",
                        .subtitle      = "Toggle modes or send a pulse to watch paint-only changes jump straight over layout at 144 Hz (zero layout passes).",
                        .elev          = IUI_ELEV_2,
                        .backdrop_blur = 20.0f,
                        .gap           = iui_rem(0.85f),
                    }) {
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.60f), .align_x = IUI_SPACE_BETWEEN,
                                              .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                            iui_node_t mseg = IUI_SEGMENTED(&(iui_segmented_t){
                                .labels = (bp <= IUI_BP_SM) ? k_pipe_modes_sm : k_pipe_modes, .count = 2u,
                                .active = app->man_pipe_mode,
                                .a11y_label = "Pipeline update mode",
                            });
                            iui_node_set_bg_tok(ctx, mseg, IUI_TOK_SURFACE_BASE);
                            IUI_BUTTON(&(iui_btn_t){
                                .label      = "Send Signal Pulse",
                                .a11y_label = "Animate a signal pulse through the pipeline",
                                .icon       = IUI_ICON_ZAP,
                                .variant    = IUI_BTN_TINTED,
                                .on_click   = manifesto_on_send_pulse,
                                .ud         = pipe_rt,
                            });
                        }

                        iui_node_t bypass_vec = IUI_NODE_NULL;
                        iui_node_t bypass_txt = IUI_NODE_NULL;
                        iui_node_t stage_cards[5] = {
                            IUI_NODE_NULL, IUI_NODE_NULL, IUI_NODE_NULL, IUI_NODE_NULL, IUI_NODE_NULL
                        };
                        iui_node_t stage3_sub = IUI_NODE_NULL;

                        /* Bypass status label + clean stroke-only curved bypass arc + traveling orb */
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.20f), .align_x = IUI_CENTER, .w = iui_pct(100.0f) }) {
                            bypass_txt = IUI_TEXT("Skip layout -> paint only (0 layout passes)", &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true,
                            });
                            if (!compact) {
                                bypass_vec = iui_node_create(ctx, IUI_NODE_VECTOR);
                                iui_node_append(ctx, iui_builder_parent(ctx), bypass_vec);
                                iui_layout_in_t vli = iui_layout_in_default();
                                vli.width  = iui_pct(100.0f);
                                vli.height = iui_rem(2.6f);
                                iui_node_set_layout(ctx, bypass_vec, &vli);
                            }
                        }

                        static const char *const k_stage_titles[5] = {
                            "1. Input", "2. Signal Graph", "3. Dirty Layout", "4. Render Plan", "5. GPU Frame"
                        };
                        static const char *const k_stage_subs[5] = {
                            "Hit-test & route",
                            "Notify bound leaves",
                            "Skipped — 0 passes",
                            "Pack GPU stream",
                            "Vulkan / WebGPU",
                        };

                        if (!compact) {
                            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.30f), .align_y = IUI_CENTER, .w = iui_pct(100.0f) }) {
                                for (int i = 0; i < 5; i++) {
                                    if (i > 0) {
                                        IUI_ICON(IUI_ICON_ARROW_RIGHT, &(iui_icon_spec_t){
                                            .size_rem = 0.90f, .fg_tok = IUI_TOK_FG_TERTIARY,
                                        });
                                    }
                                    IUI_BOX(&(iui_box_t){
                                        .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_xy_rem(0.60f, 0.55f),
                                                    .gap = iui_rem(0.18f), .w = iui_grow(1.0f), .min_h = iui_rem(4.3f),
                                                    .align_y = IUI_CENTER },
                                        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED,
                                                    .border_tok = IUI_TOK_NONE,
                                                    .border_w = 0.0f, .radius_rem = 0.50f },
                                    }) {
                                        stage_cards[i] = iui_builder_parent(ctx);
                                        IUI_TEXT(k_stage_titles[i], &(iui_text_t){
                                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                                        });
                                        iui_node_t sub = IUI_TEXT(k_stage_subs[i], &(iui_text_t){
                                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                                        });
                                        if (i == 2) stage3_sub = sub;
                                    }
                                }
                            }
                        } else {
                            IUI_GRID(&(iui_grid_t){
                                .cols = (bp <= IUI_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(11rem, 1fr))",
                                .gap  = iui_rem(0.50f),
                            }) {
                                for (int i = 0; i < 5; i++) {
                                    IUI_BOX(&(iui_box_t){
                                        .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_xy_rem(0.75f, 0.60f),
                                                    .gap = iui_rem(0.15f), .w = iui_pct(100.0f) },
                                        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED,
                                                    .border_tok = IUI_TOK_NONE,
                                                    .border_w = 0.0f, .radius_rem = 0.50f },
                                    }) {
                                        stage_cards[i] = iui_builder_parent(ctx);
                                        IUI_TEXT(k_stage_titles[i], &(iui_text_t){
                                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                                        });
                                        iui_node_t sub = IUI_TEXT(k_stage_subs[i], &(iui_text_t){
                                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                                        });
                                        if (i == 2) stage3_sub = sub;
                                    }
                                }
                            }
                        }

                        if (pipe_rt) {
                            pipe_rt->bypass_vec = bypass_vec;
                            pipe_rt->bypass_txt = bypass_txt;
                            pipe_rt->stage3_sub = stage3_sub;
                            for (int i = 0; i < 5; i++) pipe_rt->stage_cards[i] = stage_cards[i];
                            iui_effect_create(ctx, manifesto_pipe_sync, pipe_rt);
                        }
                    }

                    manifesto_build_divider(ctx);

                    /* ── 3. CORE ENGINEERING ESSAY (Clean Numbered Editorial Rhythm) ── */
                    static const char *const k_ch_eyebrow[7] = {
                        "01  -  STACK COLLAPSE & WHY NATIVE WINS",
                        "02  -  REACTIVITY & MEMORY",
                        "03  -  C11 VS. RUST & GPUI",
                        "04  -  PLAIN .C OVER UI LANGUAGES",
                        "05  -  BUILT-IN VERIFICATION",
                        "06  -  AGENT-NATIVE CLI TOOLING",
                        "07  -  HONEST v0.1.0 STATUS",
                    };
                    static const char *const k_ch_title[7] = {
                        "Native is going to eat the stack again",
                        "Fine-grained signals fit flat C memory naturally",
                        "Why C11 instead of Rust and GPUI?",
                        "Plain .c files beat custom UI languages",
                        "The build should catch visual bugs before users do",
                        "Built for humans and AI agents from the terminal up",
                        "Where v0.1.0 stands today — and what comes next"
                    };
                    static const char *const k_ch_body[7] = {
                        "Web stacks did not win desktop software because HTML, JavaScript, bundlers, and 150 MB browser runtimes were great engineering — they won because instant URL distribution over the wire beat native installers, and maintaining separate Win32, Cocoa, GTK, and browser codebases cost more than the Electron tax. That moat is now collapsing from both ends:",
                        "SolidJS \xC2\xA7" "2 proved that you do not need to re-run component trees on every keystroke if you mount views once and wire reactive signals straight to the leaves that depend on them. In C11, that model pairs naturally with Mike Acton's data-oriented Struct-of-Arrays layout \xC2\xA7" "3 and the Handmade ethos of explicit, predictable memory \xC2\xA7" "4 — every node, signal, and scope lives in a flat array addressed by a 32-bit generational handle. When a view closes, its scope frees all child nodes, listeners, timers, and allocations in one sweep, so stale callbacks cannot crash a live window.",
                        "GPUI \xC2\xA7" "1 and Zed proved that a native GPU-first UI can match browser ergonomics while running far faster than Electron. We respect that work enormously — and GPUI is clearly ahead of Ignite UI today on cross-platform maturity across macOS, Windows, and Linux. Ignite UI takes a different bet in plain ISO C11 because we want zero crate bloat, instant rebuilds, a universal C ABI, and fine-grained leaf signals that skip layout altogether. Replacing 40 years of UI tech debt in " IUI_BENCH_LOC_FRAMEWORK_ROUNDK " lines of code: the entire framework — retained core, Wayland + Vulkan backend, freestanding WebAssembly host, and all three framework GPU shader targets — measures " IUI_BENCH_LOC_FRAMEWORK_STR " lines with zero external core dependencies (the pure-C11 core is " IUI_BENCH_LOC_CORE_STR " lines — small enough for one engineer to read the core in a day).",
                        "Every custom UI language or template preprocessor adds friction: extra build steps, opaque errors, and another syntax for both engineers and coding agents to misread. Ignite UI keeps everything in plain ISO C11 using designated initializers and a handful of small macros. On the GPU side, we lean on direct math instead of heavy stacks — Evan Wallace's closed-form analytical Gaussian integral \xC2\xA7" "5 for single-quad rounded shadows, and FreeType stem darkening with pure grayscale rendering \xC2\xA7" "6 so text stays crisp on OLED panels without color fringing.",
                        "Calling software \"safe\" when it leaks VRAM, clips labels, drops frames, or ships unreadable low-contrast text misses the point. Borrowing from SQLite's testing discipline \xC2\xA7" "7 and TigerBeetle's TigerStyle budgets \xC2\xA7" "8 — verification belongs inside the build itself. Tools like axe-core and W3C WCAG 2.2 \xC2\xA7" "9 showed that accessibility can be checked mechanically — so because Ignite UI owns its layout solver and color tokens, the runtime runs " IUI_BENCH_AUDIT_RULE_COUNT_STR " mechanical WCAG 2.2 AA & layout checks on any live window in under a millisecond and outputs exact coordinates and contrast ratios as JSON.",
                        "AI coding agents struggle with UI mostly because existing toolchains starve them of fast, structured feedback — slow Playwright scripts, brittle GUI clicking, and massive context-bloating tool schemas turn every tweak into guesswork. As both Armin Ronacher \xC2\xA7" "13 and Anthropic's agent engineering team \xC2\xA7" "14 have documented, composable command-line tools are the most reliable, token-efficient interface for agents: text-in, JSON-out, self-describing via --help, and directly scriptable. Ignite UI consolidates its entire zero-Python C11 toolchain into one single executable, igni (" IUI_BENCH_TOOL_COUNT_STR " subcommands; " IUI_BENCH_IGNI_MUSL_STR " static musl build for CI), wired straight into the scene graph: token-aware design-system linting in " IUI_BENCH_LINT_MS_STR " (igni lint), 864-case viewport/font/theme verification in ~1.1 s (igni verify), stateful multi-route exploration and bit-exact pixel-roundtrip auditing in " IUI_BENCH_AUDIT_EXPLORE_S_STR " (igni audit), machine-readable docs and JSON schemas drift-checked in " IUI_BENCH_DOCTOR_MS_STR " (igni doc, igni schema, igni doctor), Playwright-grade live window driving over a 1 ms local socket (igni ctl), and sub-millisecond .so hot-swap in igni workbench. Humans and agents share the exact same closed, deterministic feedback loop from the terminal.",
                        "v0.1.0 runs natively today on Linux (Wayland + Vulkan) and in browsers (WebGPU with WebGL2 fallback), with " IUI_BENCH_COMPONENT_COUNT_STR " components, a growable text editor, and 1 unified igni CLI (" IUI_BENCH_TOOL_COUNT_STR " subcommands). Direct native macOS and Windows backends (zero middleware wrappers), GPU raster images, native OS screen-reader bridges (AT-SPI2 / UIA / NSAccessibility), and zero-bundler WebAssembly route splitting are queued directly on the v0.2.0 roadmap."
                    };
                    static const uint32_t k_ch_cite_ids[7][6] = {
                        { 9u, 10u, 14u, 15u, 0u, 11u },
                        { 1u, 2u, 3u, 0u, 0u, 0u },
                        { 0u, 0u, 0u, 0u, 0u, 0u },
                        { 4u, 5u, 0u, 0u, 0u, 0u },
                        { 6u, 7u, 8u, 0u, 0u, 0u },
                        { 12u, 13u, 0u, 0u, 0u, 0u },
                        { 0u, 0u, 0u, 0u, 0u, 0u },
                    };
                    static const uint32_t k_ch_cite_cnt[7] = { 6u, 3u, 1u, 2u, 3u, 2u, 0u };

                    for (int i = 0; i < 7; i++) {
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.55f), .w = iui_pct(100.0f) }) {
                            IUI_TEXT(k_ch_eyebrow[i], &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true,
                            });
                            iui_node_t ch = IUI_TEXT(k_ch_title[i], &(iui_text_t){
                                .role = IUI_TYPE_H2, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                            });
                            iui_a11y_set_role(ctx, ch, IUI_A11Y_ROLE_HEADING);
                            iui_a11y_set_heading_level(ctx, ch, 2u);
                            (void)manifesto_build_cited_text(ctx, cite_rt, k_ch_body[i]);

                            /* Chapter 01 editorial breakdown: scannable evidence bullets + punchy closer */
                            if (i == 0) {
                                static const char *const k_sc_titles[4] = {
                                    "Ahead-of-time native collapse",
                                    "Compiled native over the wire",
                                    "Native clients over sockets",
                                    "GPU-native desktop craft",
                                };
                                static const char *const k_sc_bodies[4] = {
                                    "Bun 1.5 \xC2\xA7" "10 compiles JS/TS straight to native executables, cutting real production tool CPU and memory by ~40%.",
                                    "Figma \xC2\xA7" "11 and Adobe Photoshop on the Web \xC2\xA7" "15 proved real C++ desktop engines can ship straight into browser tabs via WebAssembly and GPU rendering.",
                                    "Phoenix LiveView Native \xC2\xA7" "16 pioneered pushing lightweight UI updates over the wire to real native views instead of sluggish WebViews.",
                                    "Native GPU-accelerated tools like Zed \xC2\xA7" "1 and Ghostty \xC2\xA7" "12 crush Electron on frame latency, memory, and responsiveness.",
                                };
                                IUI_BOX(&(iui_box_t){
                                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.55f),
                                                .pad = iui_pad_xy_rem(0.95f, 0.80f), .w = iui_pct(100.0f) },
                                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                                                .border_w = 0.0f, .radius_rem = 0.60f, .elev = IUI_ELEV_1 },
                                }) {
                                    for (int bi = 0; bi < 4; bi++) {
                                        IUI_BOX(&(iui_box_t){
                                            .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_STRETCH,
                                                        .gap = iui_rem(0.65f), .w = iui_pct(100.0f) },
                                        }) {
                                            IUI_BOX(&(iui_box_t){
                                                .layout = { .w = iui_px(2.0f), .min_h = iui_rem(1.1f), .no_shrink = true },
                                                .style  = { .bg_tok = (bi == 1) ? IUI_TOK_WARNING_FG : IUI_TOK_ACCENT_FG,
                                                            .radius_rem = 0.10f },
                                            }) {}
                                            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.14f), .w = iui_grow(1.0f) }) {
                                                IUI_TEXT(k_sc_titles[bi], &(iui_text_t){
                                                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                                                });
                                                (void)manifesto_build_cited_text(ctx, cite_rt, k_sc_bodies[bi]);
                                            }
                                        }
                                    }
                                }
                                (void)manifesto_build_cited_text(ctx, cite_rt,
                                    "Paired with AI-assisted engineering and WebAssembly turning the browser into a zero-install delivery target for compiled native software, "
                                    "decades of defensive abstraction layers no longer pay for themselves. When one plain C11 codebase renders at 144 Hz on Vulkan and ships "
                                    "as compiled native over the wire in kilobytes of WebAssembly + WebGPU, the multi-layer JS stack in between collapses — and native absorbs everything.");
                            }

                            if (k_ch_cite_cnt[i] > 0u) {
                                manifesto_build_cite_strip(ctx, cite_rt, k_ch_cite_ids[i], k_ch_cite_cnt[i]);
                            }

                            /* Visual break inside Chapter 03: candid 2-column GPUI vs Ignite UI comparison cards */
                            if (i == 2) {
                                IUI_GRID(&(iui_grid_t){
                                    .cols = (bp <= IUI_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(21rem, 1fr))",
                                    .gap  = iui_rem(0.75f),
                                }) {
                                    IUI_BOX(&(iui_box_t){
                                        .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_xy_rem(1.00f, 0.85f),
                                                    .gap = iui_rem(0.35f), .w = iui_pct(100.0f) },
                                        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                                                    .border_w = 0.0f, .radius_rem = 0.55f, .elev = IUI_ELEV_1 },
                                    }) {
                                        IUI_TEXT("Where GPUI leads today", &(iui_text_t){
                                            .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                                        });
                                        IUI_TEXT(
                                            "Battle-tested daily inside Zed across macOS, Windows, and Linux, with mature native OS integration and a rich Rust ecosystem.",
                                            &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                                    }
                                    IUI_BOX(&(iui_box_t){
                                        .layout = { .dir = IUI_DIR_ROW, .pad = iui_pad_xy_rem(1.00f, 0.85f),
                                                    .gap = iui_rem(0.75f), .w = iui_pct(100.0f), .align_y = IUI_STRETCH },
                                        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                                                    .border_w = 0.0f, .radius_rem = 0.55f, .elev = IUI_ELEV_1 },
                                    }) {
                                        IUI_BOX(&(iui_box_t){
                                            .layout = { .w = iui_px(3.0f), .no_shrink = true },
                                            .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.15f },
                                        }) {}
                                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.35f), .w = iui_grow(1.0f) }) {
                                            IUI_TEXT("Why Ignite UI bets on C11", &(iui_text_t){
                                                .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true,
                                            });
                                            IUI_TEXT(
                                                IUI_BENCH_CORE_WASM_RAW_STR " freestanding WebAssembly core (" IUI_BENCH_CORE_WASM_BR_STR " Brotli), ~0.5 ms shared-library hot-swap (+ ~50-150 ms C compile), direct C ABI for any language, and 0-layout leaf signals.",
                                                &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                                        }
                                    }
                                }
                                IUI_ROW(&(iui_row_t){ .align_x = IUI_START, .w = iui_pct(100.0f) }) {
                                    IUI_BUTTON(&(iui_btn_t){
                                        .label      = "Inspect full codebase breakdown",
                                        .a11y_label = "Inspect full codebase breakdown in Benchmarks",
                                        .icon       = IUI_ICON_ARROW_RIGHT,
                                        .variant    = IUI_BTN_GHOST,
                                        .on_click   = manifesto_on_go_bench,
                                        .ud         = app,
                                    });
                                }
                            }
                        }
                    }

                    manifesto_build_divider(ctx);

                    /* ── 4. LIVE INTERACTIVE SELF-AUDIT DEMO (Vulkan + WASM!) ── */
                    IUI_CARD(&(iui_card_t){
                        .title    = "Run the Built-In Auditor on This Window",
                        .subtitle = "Executes iui_audit_window() right now on the live page you are reading — checking overflow, clipped text, overlapping siblings, hit targets, and contrast.",
                        .elev     = IUI_ELEV_2,
                        .gap      = iui_rem(0.85f),
                    }) {
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .wrap = true }) {
                            IUI_BUTTON(&(iui_btn_t){
                                .label = "Run Live Audit",
                                .a11y_label = "Run Live WCAG & Overflow Audit",
                                .icon = IUI_ICON_CHECK, .variant = IUI_BTN_SOLID,
                                .on_click = manifesto_on_run_audit, .ud = app,
                            });
                            IUI_BUTTON(&(iui_btn_t){
                                .label = "Copy Audit JSON", .a11y_label = "Copy live audit JSON",
                                .icon = IUI_ICON_COPY, .variant = IUI_BTN_SURFACE,
                                .on_click = manifesto_on_copy_json, .ud = app,
                            });
                        }

                        IUI_TEXT_BIND(app->man_audit_summary,
                                      &(iui_text_t){ .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_SUCCESS_FG, .wrap = true });

                        IUI_GRID(&(iui_grid_t){
                            .cols = (bp <= IUI_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(14.5rem, 1fr))",
                            .gap  = iui_rem(0.55f),
                        }) {
                            const iui_sig_t k_sigs[6] = {
                                app->man_audit_nodes,
                                app->man_audit_overflows,
                                app->man_audit_text_ov,
                                app->man_audit_overlaps,
                                app->man_audit_contrast,
                                app->man_audit_targets,
                            };
                            static const char *const k_lbls[6] = {
                                "Nodes Checked",
                                "Overflow Issues",
                                "Clipped Text",
                                "Overlapping Siblings",
                                "Contrast Failures",
                                "Small Hit Targets",
                            };
                            for (int m = 0; m < 6; m++) {
                                IUI_BOX(&(iui_box_t){
                                    .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_xy_rem(0.75f, 0.55f),
                                                .gap = iui_rem(0.15f) },
                                    .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED,
                                                .border_tok = IUI_TOK_NONE,
                                                .border_w = 0.0f, .radius_rem = 0.50f },
                                }) {
                                    IUI_TEXT_BIND(k_sigs[m], &(iui_text_t){
                                        .role = IUI_TYPE_H2,
                                        .fg_tok = (m == 0) ? IUI_TOK_ACCENT_FG : IUI_TOK_SUCCESS_FG,
                                    });
                                    IUI_TEXT(k_lbls[m], &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                                }
                            }
                        }

                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f),
                                        .pad = iui_pad_xy_rem(0.85f, 0.65f), .gap = iui_rem(0.25f) },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 0.45f },
                        }) {
                            IUI_TEXT("LIVE AUDIT JSON", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true });
                            iui_node_t jsc = iui_build_box(ctx, &(iui_box_t){
                                .layout = { .w = iui_pct(100.0f), .pad = iui_pad_trbl_rem(0.0f, 0.0f, 0.75f, 0.0f) },
                            });
                            iui_layout_in_t jli = *iui_node_get_layout(ctx, jsc);
                            jli.scroll_x = true;
                            jli.clip_overflow = true;
                            iui_node_set_layout(ctx, jsc, &jli);
                            IUI_INTO(jsc) {
                                IUI_TEXT_BIND(app->man_audit_json,
                                              &(iui_text_t){ .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_PRIMARY,
                                                             .monospace = true, .selectable = true });
                            }
                        }
                    }

                    /* ── 5. COPYABLE CODE EXAMPLE ── */
                    site_build_code_card(ctx, app, "manifesto/verify_window.c",
                        "/* Audit any live window in plain C11 (native Vulkan or WebAssembly) */\n"
                        "static bool verify_ui_frame(iui_ctx_t *ctx, iui_win_t win) {\n"
                        "    iui_layout_solve(ctx, win);\n"
                        "    iui_audit_report_t rep;\n"
                        "    iui_audit_report_init(&rep, iui_alloc_default());\n"
                        "    bool clean = iui_audit_window(ctx, win, &rep);\n"
                        "    /* Checks overflow, clipped text, overlapping siblings,\n"
                        "       WCAG contrast ratios, and minimum hit-target sizes */\n"
                        "    iui_audit_report_free(&rep);\n"
                        "    return clean;\n"
                        "}");

                    manifesto_build_divider(ctx);

                    /* ── 6. SECTION-SYMBOL CITATIONS & REFERENCES (Directly Matching §1..§12) ── */
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.65f), .w = iui_pct(100.0f) }) {
                        IUI_TEXT("REFERENCES & CITATIONS", &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true,
                        });
                        iui_node_t pa_h = IUI_TEXT("Sources Cited in This Essay", &(iui_text_t){
                            .role = IUI_TYPE_H2, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                        });
                        iui_a11y_set_role(ctx, pa_h, IUI_A11Y_ROLE_HEADING);
                        iui_a11y_set_heading_level(ctx, pa_h, 2u);

                        manifesto_src_ud_t *src_uds = (manifesto_src_ud_t *)iui_scope_calloc(ctx, MANIFESTO_REF_COUNT, sizeof(manifesto_src_ud_t));

                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f), .clip_overflow = true },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 0.75f, .elev = IUI_ELEV_1,
                                        .backdrop_blur = 20.0f },
                        }) {
                            for (uint32_t r = 0u; r < MANIFESTO_REF_COUNT; r++) {
                                if (r > 0u) manifesto_build_divider(ctx);
                                manifesto_src_ud_t *su = src_uds ? &src_uds[r] : NULL;
                                if (su) {
                                    su->app   = app;
                                    su->label = k_manifesto_refs[r].title;
                                    su->url   = k_manifesto_refs[r].url;
                                }
                                IUI_BOX(&(iui_box_t){
                                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.22f),
                                                .pad = iui_pad_xy_rem(0.90f, 0.65f), .w = iui_pct(100.0f) },
                                }) {
                                    if (cite_rt) cite_rt->ref_rows[r] = iui_builder_parent(ctx);
                                    IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                                          .gap = iui_rem(0.45f), .wrap = true, .w = iui_pct(100.0f) }) {
                                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.50f), .align_y = IUI_CENTER, .wrap = true }) {
                                            IUI_BOX(&(iui_box_t){
                                                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                                                            .pad = iui_pad_xy_rem(0.45f, 0.16f), .no_shrink = true },
                                                .style  = { .bg_tok = IUI_TOK_SURFACE_TINTED,
                                                            .border_tok = IUI_TOK_NONE,
                                                            .border_w = 0.0f, .radius_rem = 0.75f },
                                            }) {
                                                if (cite_rt) cite_rt->ref_badges[r] = iui_builder_parent(ctx);
                                                iui_node_t bt = IUI_TEXT(k_manifesto_refs[r].sym, &(iui_text_t){
                                                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .no_shrink = true,
                                                });
                                                if (cite_rt) cite_rt->ref_badge_txts[r] = bt;
                                                {
                                                    iui_text_span_t bsp;
                                                    memset(&bsp, 0, sizeof(bsp));
                                                    bsp.start  = 0u;
                                                    bsp.len    = (uint32_t)strlen(k_manifesto_refs[r].sym);
                                                    bsp.fg_tok = IUI_TOK_ACCENT_FG;
                                                    bsp.bold   = true;
                                                    iui_node_set_text_spans(ctx, bt, &bsp, 1u);
                                                }
                                            }
                                            IUI_TEXT(k_manifesto_refs[r].title, &(iui_text_t){
                                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                                            });
                                        }
                                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .align_y = IUI_CENTER }) {
                                            char open_a11y[128];
                                            char copy_a11y[128];
                                            snprintf(open_a11y, sizeof(open_a11y), "Open %s", k_manifesto_refs[r].title);
                                            snprintf(copy_a11y, sizeof(copy_a11y), "Copy URL for %s", k_manifesto_refs[r].title);
                                            iui_node_t obtn = IUI_BUTTON(&(iui_btn_t){
                                                .label      = "Open",
                                                .a11y_label = open_a11y,
                                                .icon       = IUI_ICON_ARROW_RIGHT,
                                                .variant    = IUI_BTN_TINTED,
                                                .on_click   = manifesto_on_open_source,
                                                .ud         = su,
                                            });
                                            if (cite_rt) cite_rt->ref_open_btns[r] = obtn;
                                            IUI_ICON_BUTTON(&(iui_icon_btn_t){
                                                .icon       = IUI_ICON_COPY,
                                                .a11y_label = copy_a11y,
                                                .tooltip    = "Copy URL",
                                                .variant    = IUI_BTN_GHOST,
                                                .on_click   = manifesto_on_copy_source,
                                                .ud         = su,
                                            });
                                        }
                                    }
                                    IUI_TEXT(k_manifesto_refs[r].note, &(iui_text_t){
                                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                                    });
                                }
                            }
                        }
                        if (cite_rt) {
                            iui_effect_create(ctx, manifesto_cite_sync, cite_rt);
                        }
                    }

                    /* ── 7. NEXT STEPS FOOTER ── */
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.60f), .wrap = true }) {
                        IUI_BUTTON(&(iui_btn_t){
                            .label = compact ? "Components" : "Explore Component Wiki",
                            .a11y_label = "Explore Component Wiki",
                            .icon = IUI_ICON_LAYERS,
                            .variant = IUI_BTN_SOLID, .on_click = manifesto_on_go_comp, .ud = app,
                        });
                        IUI_BUTTON(&(iui_btn_t){
                            .label = compact ? "Docs Wiki" : "Read Documentation",
                            .a11y_label = "Read Documentation Wiki",
                            .icon = IUI_ICON_ARROW_RIGHT,
                            .variant = IUI_BTN_TINTED, .on_click = manifesto_on_go_docs, .ud = app,
                        });
                        IUI_BUTTON(&(iui_btn_t){
                            .label = compact ? "Benchmarks" : "Measured Benchmarks",
                            .a11y_label = "View Verified Benchmarks",
                            .icon = IUI_ICON_ZAP,
                            .variant = IUI_BTN_SURFACE, .on_click = manifesto_on_go_bench, .ud = app,
                        });
                    }
                }
            }
        }
    }
}

#endif /* IGNITE_FLAGSHIP_SITE_VIEW_MANIFESTO_H */
