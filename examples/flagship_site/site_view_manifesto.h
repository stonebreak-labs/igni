#ifndef IGNI_FLAGSHIP_SITE_VIEW_MANIFESTO_H
#define IGNI_FLAGSHIP_SITE_VIEW_MANIFESTO_H

#include "site_state.h"
#include "site_benchmarks_data.h"

/* ==================== Section 2: Engineering Manifesto (#/manifesto) ==================== */

typedef struct {
    site_app_t *app;
    ig_node_t  bypass_vec;
    ig_node_t  bypass_txt;
    ig_node_t  stage_cards[5];
    ig_node_t  stage3_sub;
    ig_sig_t   pulse_sig;
    ig_timer_t pulse_timer;
    int32_t     last_mode;
    bool        mode_inited;
} manifesto_pipe_rt_t;

typedef struct {
    const char *sym;        /* Sequential UTF-8 section citation: "§1" .. "§18" */
    const char *short_lbl;  /* Concise label for toast & accessibility */
    const char *title;      /* Title in Sources Cited */
    const char *note;       /* Concise engineering note */
    const char *url;        /* Canonical reference URL */
} manifesto_ref_t;

#define MANIFESTO_REF_COUNT 18u

/* Ordered cleanly for inline citations and the symmetrical 2-column Sources Cited grid (§1 .. §18). */
static const manifesto_ref_t k_manifesto_refs[MANIFESTO_REF_COUNT] = {
    { "\xC2\xA7" "1", "Bun 1.5 AOT", "Bun 1.5 \xE2\x80\x94 Native Ahead-of-Time Compilation",
      "Compiles JS and TypeScript straight to native machine code, cutting production tool CPU and memory ~40%.",
      "https://bun.sh/blog/bun-v1.5" },
    { "\xC2\xA7" "2", "Figma WASM", "Figma \xE2\x80\x94 WebAssembly Cut Load Time by 3x",
      "Bypasses the browser DOM with a C++ engine compiled to WebAssembly and GPU rendering.",
      "https://www.figma.com/blog/webassembly-cut-figmas-load-time-by-3x/" },
    { "\xC2\xA7" "3", "Photoshop on Web", "Chrome & Adobe \xE2\x80\x94 Photoshop on the Web",
      "Compiles Adobe's native C++ engine directly to WebAssembly, shipping native software over HTTP.",
      "https://web.dev/case-studies/ps-on-the-web" },
    { "\xC2\xA7" "4", "LiveView Native", "DockYard \xE2\x80\x94 Phoenix LiveView Native",
      "Pioneered native-over-the-wire updates driven directly to native clients instead of WebViews.",
      "https://native.live/" },
    { "\xC2\xA7" "5", "Ghostty", "Ghostty \xE2\x80\x94 GPU-Accelerated Terminal",
      "Shared systems-language core (libghostty) proving native GPU apps beat web wrappers on latency and craft.",
      "https://ghostty.org/" },
    { "\xC2\xA7" "6", "SolidJS", "SolidJS \xE2\x80\x94 Fine-Grained Reactivity",
      "Mount-once components and reactive signals that update exact leaves without virtual DOM diffing.",
      "https://www.solidjs.com/" },
    { "\xC2\xA7" "7", "Mike Acton \xE2\x80\x94 DOD", "Mike Acton \xE2\x80\x94 Data-Oriented Design (CppCon 2014)",
      "Struct-of-Arrays cache locality and designing software around real memory transformations.",
      "https://www.youtube.com/watch?v=rX0ItVEVjHc" },
    { "\xC2\xA7" "8", "Handmade Network", "Handmade Network Manifesto",
      "Hardware respect, explicit memory ownership, and rejecting unnecessary abstraction layers.",
      "https://handmade.network/manifesto" },
    { "\xC2\xA7" "9", "Zed / GPUI", "Zed / GPUI",
      "GPU-accelerated Rust UI framework proving native rendering beats browser runtimes.",
      "https://www.gpui.rs/" },
    { "\xC2\xA7" "10", "Evan Wallace \xE2\x80\x94 erf", "Evan Wallace \xE2\x80\x94 Fast Rounded Rectangle Shadows",
      "Closed-form analytical erf integral used for Igni's single-quad drop shadows.",
      "https://madebyevan.com/shaders/fast-rounded-rectangle-shadows/" },
    { "\xC2\xA7" "11", "FreeType Hinting", "FreeType \xE2\x80\x94 Text Rendering & Stem Darkening",
      "Vertical-only hinting, stem darkening, and grayscale text without OLED RGB fringing.",
      "https://freetype.org/freetype2/docs/hinting/text-rendering-general.html" },
    { "\xC2\xA7" "12", "SQLite Testing", "How SQLite Is Tested",
      "Treating exhaustive automated testing and deterministic fuzzing as core architecture.",
      "https://sqlite.org/testing.html" },
    { "\xC2\xA7" "13", "TigerStyle", "TigerBeetle \xE2\x80\x94 TigerStyle Engineering Guide",
      "Strict safety, performance, and simplicity budgets enforced directly in the build.",
      "https://github.com/tigerbeetle/tigerbeetle/blob/main/docs/TIGER_STYLE.md" },
    { "\xC2\xA7" "14", "W3C WCAG 2.2", "W3C WCAG 2.2 & Deque axe-core",
      "Linearized contrast ratios and automated accessibility rules pulled directly into core.",
      "https://www.w3.org/TR/WCAG22/" },
    { "\xC2\xA7" "15", "Armin Ronacher \xE2\x80\x94 CLIs", "Armin Ronacher \xE2\x80\x94 Tools: Code Is All You Need",
      "Why composable CLI tools outperform bloated MCP schemas on token cost, speed, and reliability.",
      "https://lucumr.pocoo.org/2025/7/3/tools/" },
    { "\xC2\xA7" "16", "Anthropic \xE2\x80\x94 Agent SDK", "Anthropic \xE2\x80\x94 Claude Agent SDK Engineering",
      "Why giving AI agents a terminal and native CLIs beats brittle GUI wrappers or custom API plumbing.",
      "https://www.anthropic.com/engineering/building-agents-with-the-claude-agent-sdk" },
    { "\xC2\xA7" "17", "Inception \xE2\x80\x94 Mercury", "Inception Labs \xE2\x80\x94 Mercury Diffusion LLMs",
      "Parallel diffusion language models generating 1,000+ tokens/sec on standard GPUs for real-time coding loops.",
      "https://www.inceptionlabs.ai/blog/introducing-mercury" },
    { "\xC2\xA7" "18", "Artificial Analysis", "Artificial Analysis \xE2\x80\x94 LLM Speed Leaderboard",
      "Independent throughput benchmarks tracking custom silicon and fast models pushing 1,000\xE2\x80\x93" "3,000+ tokens/sec.",
      "https://artificialanalysis.ai/leaderboards/models" },
};

typedef struct {
    site_app_t *app;
    ig_sig_t   active_ref;      /* i32: -1 = none, 0..17 = highlighted source card */
    ig_node_t  ref_cards[MANIFESTO_REF_COUNT];
    ig_node_t  ref_badges[MANIFESTO_REF_COUNT];
    ig_node_t  ref_badge_txts[MANIFESTO_REF_COUNT];
    ig_node_t  ref_open_btns[MANIFESTO_REF_COUNT];
} manifesto_cite_rt_t;

typedef struct {
    site_app_t *app;
    const char *label;
    const char *url;
} manifesto_src_ud_t;

static void manifesto_pipe_stop_timer(ig_ctx_t *ctx, manifesto_pipe_rt_t *rt) {
    if (!rt) return;
    if (!ig_timer_is_null(rt->pulse_timer)) {
        ig_timer_cancel(ctx, rt->pulse_timer);
        rt->pulse_timer = IG_TIMER_NULL;
    }
}

static void manifesto_pipe_tick(ig_ctx_t *ctx, void *ud) {
    manifesto_pipe_rt_t *rt = (manifesto_pipe_rt_t *)ud;
    if (!rt) return;
    float p = ig_sig_get_f32(ctx, rt->pulse_sig);
    if (p < 0.0f) {
        manifesto_pipe_stop_timer(ctx, rt);
        return;
    }
    p += 0.024f; /* ~660 ms total at 16 ms cadence, then settles cleanly to 0% idle CPU */
    if (p >= 1.0f) {
        manifesto_pipe_stop_timer(ctx, rt);
        ig_sig_set_f32(ctx, rt->pulse_sig, -1.0f);
    } else {
        ig_sig_set_f32(ctx, rt->pulse_sig, p);
    }
}

static void manifesto_pipe_trigger_pulse(ig_ctx_t *ctx, manifesto_pipe_rt_t *rt) {
    if (!ctx || !rt) return;
    manifesto_pipe_stop_timer(ctx, rt);
    ig_sig_set_f32(ctx, rt->pulse_sig, 0.001f);
    rt->pulse_timer = ig_timer_every(ctx, 16u, manifesto_pipe_tick, rt);
}

static void manifesto_on_send_pulse(ig_ev_t *ev, void *ud) {
    manifesto_pipe_rt_t *rt = (manifesto_pipe_rt_t *)ud;
    if (!ev || !ev->ctx || !rt) return;
    manifesto_pipe_trigger_pulse(ev->ctx, rt);
}

static void manifesto_on_open_source(ig_ev_t *ev, void *ud) {
    const manifesto_src_ud_t *su = (const manifesto_src_ud_t *)ud;
    if (!ev || !ev->ctx || !su || !su->url) return;
    bool opened = ig_open_url(ev->ctx, su->url);
    if (opened) {
        if (su->app && su->app->toasts) {
            char msg[128];
            snprintf(msg, sizeof(msg), "Opened %s", su->label ? su->label : su->url);
            ig_toast_push(su->app->toasts, msg, IG_TONE_SUCCESS, 1900u);
        }
    } else {
        ig_clipboard_set(ev->ctx, su->url, strlen(su->url));
        if (su->app && su->app->toasts) {
            char msg[128];
            snprintf(msg, sizeof(msg), "Copied URL: %s", su->label ? su->label : su->url);
            ig_toast_push(su->app->toasts, msg, IG_TONE_ACCENT, 1900u);
        }
    }
}

static void manifesto_on_copy_source(ig_ev_t *ev, void *ud) {
    const manifesto_src_ud_t *su = (const manifesto_src_ud_t *)ud;
    if (!ev || !ev->ctx || !su || !su->url) return;
    ig_clipboard_set(ev->ctx, su->url, strlen(su->url));
    if (su->app && su->app->toasts) {
        char msg[128];
        snprintf(msg, sizeof(msg), "Copied URL: %s", su->label ? su->label : su->url);
        ig_toast_push(su->app->toasts, msg, IG_TONE_SUCCESS, 1900u);
    }
}

static void manifesto_jump_to_ref(ig_ctx_t *ctx, manifesto_cite_rt_t *crt, uint32_t ref_idx) {
    if (!ctx || !crt || ref_idx >= MANIFESTO_REF_COUNT) return;
    ig_sig_set_i32(ctx, crt->active_ref, (int32_t)ref_idx);
    ig_node_t target = crt->ref_cards[ref_idx];
    if (ig_node_is_alive(ctx, target)) {
        (void)ig_node_scroll_into_view(ctx, target, NULL);
    }
    ig_node_t open_btn = crt->ref_open_btns[ref_idx];
    if (ig_node_is_alive(ctx, open_btn)) {
        ig_focus_set(ctx, open_btn);
    }
    if (crt->app && crt->app->toasts) {
        char msg[128];
        snprintf(msg, sizeof(msg), "Jumped to %s \xC2\xB7 %s",
                 k_manifesto_refs[ref_idx].sym,
                 k_manifesto_refs[ref_idx].short_lbl);
        ig_toast_push(crt->app->toasts, msg, IG_TONE_ACCENT, 1700u);
    }
}

static void manifesto_on_inline_cite_click(ig_ctx_t *ctx, ig_node_t node, uint32_t link_id, void *ud) {
    (void)node;
    manifesto_cite_rt_t *crt = (manifesto_cite_rt_t *)ud;
    if (!ctx || !crt || link_id == 0u || link_id > MANIFESTO_REF_COUNT) return;
    manifesto_jump_to_ref(ctx, crt, link_id - 1u);
}

static void manifesto_cite_sync(ig_ctx_t *ctx, void *ud) {
    manifesto_cite_rt_t *crt = (manifesto_cite_rt_t *)ud;
    if (!crt) return;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    int32_t act = ig_sig_get_i32(ctx, crt->active_ref);
    for (uint32_t ri = 0u; ri < MANIFESTO_REF_COUNT; ri++) {
        bool is_act = ((int32_t)ri == act);
        if (ig_node_is_alive(ctx, crt->ref_cards[ri])) {
            ig_style_t cst = *ig_node_get_style(ctx, crt->ref_cards[ri]);
            cst.bg_tok     = is_act ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_CARD;
            cst.border_tok = is_act ? IG_TOK_ACCENT : IG_TOK_NONE;
            cst.border_w   = is_act ? 1.25f : 0.0f;
            ig_node_set_style(ctx, crt->ref_cards[ri], &cst);
        }
        if (ig_node_is_alive(ctx, crt->ref_badges[ri])) {
            ig_style_t bst = *ig_node_get_style(ctx, crt->ref_badges[ri]);
            bst.bg_tok     = is_act ? IG_TOK_ACCENT : IG_TOK_SURFACE_TINTED;
            bst.border_w   = 0.0f;
            bst.border_tok = IG_TOK_NONE;
            ig_node_set_style(ctx, crt->ref_badges[ri], &bst);
        }
        if (ig_node_is_alive(ctx, crt->ref_badge_txts[ri])) {
            ig_color_tok_t fg = is_act ? IG_TOK_ACCENT_ON : IG_TOK_ACCENT_FG;
            ig_node_set_text_style(ctx, crt->ref_badge_txts[ri], IG_TYPE_SMALL,
                                    fg, ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), false);
            ig_text_span_t bsp;
            memset(&bsp, 0, sizeof(bsp));
            bsp.start  = 0u;
            bsp.len    = (uint32_t)strlen(k_manifesto_refs[ri].sym);
            bsp.fg_tok = fg;
            bsp.bold   = true;
            ig_node_set_text_spans(ctx, crt->ref_badge_txts[ri], &bsp, 1u);
        }
    }
}

/* Apply inline UTF-8 "§N" section-symbol citation spans to an existing text node. */
static void manifesto_apply_cited_spans(ig_ctx_t *ctx, manifesto_cite_rt_t *crt,
                                        ig_node_t n, const char *text) {
    if (!ctx || ig_node_is_null(n)) return;
    if (!text) {
        ig_node_set_text_spans(ctx, n, NULL, 0u);
        return;
    }

    ig_text_span_t spans[16];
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
            ig_text_span_t sp;
            memset(&sp, 0, sizeof(sp));
            sp.start     = (uint32_t)pos;
            sp.len       = (uint32_t)(end - pos);
            sp.fg_tok    = IG_TOK_ACCENT_FG;
            sp.bold      = true;
            sp.underline = true;
            sp.link_id   = (num >= 1u && num <= MANIFESTO_REF_COUNT) ? num : 0u;
            spans[count++] = sp;
            pos = end;
        } else {
            pos++;
        }
    }
    ig_node_set_text_spans(ctx, n, count > 0u ? spans : NULL, count);
    if (count > 0u && crt) {
        ig_node_set_span_click(ctx, n, manifesto_on_inline_cite_click, crt);
    }
}

/* Build a wrapped paragraph and automatically highlight every inline UTF-8
   "§N" section-symbol citation as a clickable, bold, underlined accent link span. */
static ig_node_t manifesto_build_cited_text_ex(ig_ctx_t *ctx, manifesto_cite_rt_t *crt,
                                                const char *text, ig_type_role_t role,
                                                ig_color_tok_t fg_tok) {
    ig_node_t n = ig_build_text(ctx, text, &(ig_text_t){
        .role       = role,
        .fg_tok     = fg_tok,
        .wrap       = true,
        .selectable = true,
    });
    if (!text) return n;
    manifesto_apply_cited_spans(ctx, crt, n, text);
    return n;
}

static ig_node_t manifesto_build_cited_text(ig_ctx_t *ctx, manifesto_cite_rt_t *crt, const char *text) {
    return manifesto_build_cited_text_ex(ctx, crt, text, IG_TYPE_BODY, IG_TOK_FG_SECONDARY);
}

static float manifesto_stage_glow(float pulse, float center, float radius) {
    if (pulse < 0.0f) return 0.0f;
    float d = fabsf(pulse - center) / radius;
    if (d >= 1.0f) return 0.0f;
    float t = 1.0f - d;
    return t * t * (3.0f - 2.0f * t); /* smoothstep peak */
}

/* Interactive Architecture Diagram: animated glowing pulse + stroke-only bypass arc + 5 lifting stage cards */
static void manifesto_pipe_sync(ig_ctx_t *ctx, void *ud) {
    manifesto_pipe_rt_t *rt = (manifesto_pipe_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    int32_t mode = ig_sig_get_i32(ctx, rt->app->man_pipe_mode);
    float pulse  = ig_sig_get_f32(ctx, rt->pulse_sig);
    bool paint_only = (mode == 0);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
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
        IG_UNTRACK(ctx) {
            manifesto_pipe_trigger_pulse(ctx, rt);
        }
        pulse = 0.001f;
    }

    /* 1. Stroke-only curved bypass arc + closed glowing pulse orb (open paths never auto-fill!) */
    if (ig_node_is_alive(ctx, rt->bypass_vec)) {
        if (paint_only) {
            ig_path_t p;
            ig_path_init(&p, ig_alloc_default());

            /* Open quadratic Bezier from Stage 2 (~30%) to Stage 4 (~70%) in 600x44 viewBox */
            ig_path_move_to(&p, 180.0f, 38.0f);
            ig_path_quad_to(&p, 300.0f, 4.0f, 420.0f, 38.0f);
            /* Tangent-aligned arrowhead at t=1 */
            ig_path_move_to(&p, 408.9f, 40.6f);
            ig_path_line_to(&p, 420.0f, 38.0f);
            ig_path_line_to(&p, 411.9f, 30.0f);

            /* Glowing closed circle zipping along the bypass arc when pulse is in [0.30 .. 0.72] */
            if (pulse >= 0.30f && pulse <= 0.72f) {
                float u = (pulse - 0.30f) / 0.42f;
                float inv = 1.0f - u;
                float ox = inv * inv * 180.0f + 2.0f * inv * u * 300.0f + u * u * 420.0f;
                float oy = inv * inv * 38.0f  + 2.0f * inv * u * 4.0f   + u * u * 38.0f;
                ig_path_circle(&p, ox, oy, 5.2f);
            }

            ig_node_set_vector(ctx, rt->bypass_vec, p.cmds, p.count,
                                tok->accent, tok->accent_fg, 2.4f);
            ig_node_set_vector_viewbox(ctx, rt->bypass_vec, 600.0f, 44.0f);
            ig_node_set_opacity(ctx, rt->bypass_vec, 1.0f);
            ig_path_free(&p);
        } else {
            ig_node_set_opacity(ctx, rt->bypass_vec, 0.0f);
        }
    }

    if (mode_changed && ig_node_is_alive(ctx, rt->bypass_txt)) {
        ig_node_set_text(ctx, rt->bypass_txt,
                          paint_only
                          ? "Skip layout -> paint only (0 layout passes)"
                          : "Layout needed -> runs dirty-subtree pass before painting");
        ig_node_set_text_style(ctx, rt->bypass_txt, IG_TYPE_SMALL,
                                paint_only ? IG_TOK_ACCENT_FG : IG_TOK_FG_SECONDARY,
                                ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), true);
    }

    /* 2. Stage timing centers & tactile paint-only lift + accent glow as the pulse travels */
    static const float k_centers_paint[5]  = { 0.12f, 0.30f, -9.0f, 0.72f, 0.90f };
    static const float k_centers_layout[5] = { 0.10f, 0.30f, 0.50f, 0.70f, 0.90f };

    for (int i = 0; i < 5; i++) {
        if (!ig_node_is_alive(ctx, rt->stage_cards[i])) continue;
        float center = paint_only ? k_centers_paint[i] : k_centers_layout[i];
        float glow   = (center > 0.0f) ? manifesto_stage_glow(pulse, center, 0.17f) : 0.0f;

        ig_style_t st = *ig_node_get_style(ctx, rt->stage_cards[i]);
        if (i == 2) {
            st.opacity    = paint_only ? 0.56f : 1.0f;
            st.bg_kind    = IG_BG_SOLID;
            st.bg_tok     = (paint_only) ? IG_TOK_SURFACE_ELEVATED
                          : (glow > 0.25f ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_ELEVATED);
            st.border_tok = paint_only ? IG_TOK_NONE
                          : (glow > 0.20f ? IG_TOK_WARNING_FG : IG_TOK_WARNING_FG);
            st.border_w   = paint_only ? 0.0f : (glow > 0.25f ? 2.0f : 1.25f);
        } else {
            bool is_endpoint = (i == 1 || i == 3) && paint_only;
            st.opacity    = 1.0f;
            st.bg_kind    = IG_BG_SOLID;
            st.bg_tok     = (glow > 0.25f || is_endpoint) ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_ELEVATED;
            st.border_tok = (glow > 0.20f) ? IG_TOK_ACCENT_FG
                          : (is_endpoint ? IG_TOK_ACCENT : IG_TOK_NONE);
            st.border_w   = (glow > 0.25f) ? 2.0f : (is_endpoint ? 1.25f : 0.0f);
        }
        ig_node_set_style(ctx, rt->stage_cards[i], &st);

        ig_affine2d_t tf = ig_affine_identity();
        if (glow > 0.01f) {
            tf.ty = -3.5f * glow;
            tf.sx = 1.0f + 0.014f * glow;
            tf.sy = 1.0f + 0.014f * glow;
        }
        ig_node_set_transform(ctx, rt->stage_cards[i], tf);
    }

    if (mode_changed && ig_node_is_alive(ctx, rt->stage3_sub)) {
        ig_node_set_text(ctx, rt->stage3_sub,
                          paint_only ? "Skipped \xC2\xB7 0 passes" : "Re-measures dirty subtree");
    }
}

/* ── Live Interactive Self-Audit Handler (Works identically in Vulkan & WASM!) ── */
static void manifesto_on_run_audit(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_ctx_t  *ctx = ev->ctx;
    if (!app || !ctx) return;

    (void)ig_layout_solve(ctx, app->win);

    double t0 = site_now_ms_f64(ctx);
    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    bool pass = ig_audit_window(ctx, app->win, &rep);
    double elapsed_ms = site_now_ms_f64(ctx) - t0;
    if (elapsed_ms < 0.001) elapsed_ms = 0.001;

    uint32_t c_overflow = 0u, c_text = 0u, c_overlap = 0u, c_contrast = 0u, c_target = 0u;
    for (uint32_t i = 0u; i < rep.count; i++) {
        switch (rep.issues[i].code) {
            case IG_AUDIT_OVERFLOW_X:
            case IG_AUDIT_CHILD_OVERFLOW_X:
            case IG_AUDIT_CHILD_OVERFLOW_Y:
                c_overflow++;
                break;
            case IG_AUDIT_TEXT_OVERFLOW:
                c_text++;
                break;
            case IG_AUDIT_SIBLING_OVERLAP:
                c_overlap++;
                break;
            case IG_AUDIT_CONTRAST_LOW:
                c_contrast++;
                break;
            case IG_AUDIT_HIT_TARGET_SMALL:
            case IG_AUDIT_A11Y_LABEL_EMPTY:
                c_target++;
                break;
            default:
                break;
        }
    }

    ig_str_buf_t jbuf;
    ig_str_buf_init(&jbuf, ig_alloc_default());
    (void)ig_audit_write_json(&rep, &jbuf);

    char b_nodes[32], b_ov[32], b_txt[32], b_ovl[32], b_cr[32], b_tgt[32], b_sum[192];
    snprintf(b_nodes, sizeof(b_nodes), "%u", rep.nodes_checked);
    snprintf(b_ov,    sizeof(b_ov),    "%u", c_overflow);
    snprintf(b_txt,   sizeof(b_txt),   "%u", c_text);
    snprintf(b_ovl,   sizeof(b_ovl),   "%u", c_overlap);
    snprintf(b_cr,    sizeof(b_cr),    "%u", c_contrast);
    snprintf(b_tgt,   sizeof(b_tgt),   "%u", c_target);
    int32_t run_no = ig_sig_get_i32(ctx, app->man_audit_runs) + 1;
    snprintf(b_sum, sizeof(b_sum),
             "Audit #%d %s in %.2f ms \xC2\xB7 %u nodes audited \xC2\xB7 %u issues detected",
             (int)run_no, pass ? "PASS" : "ISSUES FOUND", elapsed_ms,
             rep.nodes_checked, rep.count);

    IG_BATCH(ctx) {
        ig_sig_set_i32(ctx, app->man_audit_runs, run_no);
        ig_sig_set_str(ctx, app->man_audit_nodes, b_nodes);
        ig_sig_set_str(ctx, app->man_audit_overflows, b_ov);
        ig_sig_set_str(ctx, app->man_audit_text_ov, b_txt);
        ig_sig_set_str(ctx, app->man_audit_overlaps, b_ovl);
        ig_sig_set_str(ctx, app->man_audit_contrast, b_cr);
        ig_sig_set_str(ctx, app->man_audit_targets, b_tgt);
        ig_sig_set_str(ctx, app->man_audit_summary, b_sum);
        ig_sig_set_str(ctx, app->man_audit_json, ig_str_buf_cstr(&jbuf));
    }

    if (app->toasts) {
        char tmsg[96];
        snprintf(tmsg, sizeof(tmsg), "Live audit: %u nodes checked, %u issues (%.2f ms)",
                 rep.nodes_checked, rep.count, elapsed_ms);
        ig_toast_push(app->toasts, tmsg, pass ? IG_TONE_SUCCESS : IG_TONE_WARNING, 2200u);
    }

    ig_str_buf_free(&jbuf);
    ig_audit_report_free(&rep);
}

static void manifesto_on_copy_json(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    const char *js = ig_sig_get_str(ev->ctx, app->man_audit_json);
    if (js && js[0]) {
        ig_clipboard_set(ev->ctx, js, strlen(js));
        if (app->toasts) ig_toast_push(app->toasts, "Copied live audit JSON to clipboard", IG_TONE_SUCCESS, 1800u);
    }
}

static void manifesto_on_go_comp(ig_ev_t *ev, void *ud)  { (void)ev; site_navigate_comp((site_app_t *)ud, 0); }
static void manifesto_on_go_docs(ig_ev_t *ev, void *ud)  { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_DOCS, 0); }
static void manifesto_on_go_bench(ig_ev_t *ev, void *ud) { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_BENCHMARKS, -1); }

static void manifesto_build_divider(ig_ctx_t *ctx) {
    (void)ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
        .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
    });
}

static void manifesto_build_chapter_head(ig_ctx_t *ctx, site_app_t *app,
                                         const char *anchor, const char *eyebrow, const char *title) {
    ig_ctx_t *_ig_ctx = ctx;
    if (anchor && anchor[0]) {
        ig_router_set_anchor(ctx, ig_builder_parent(ctx), anchor);
    }
    (void)ig_build_text(ctx, eyebrow, &(ig_text_t){
        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
    });
    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
        ig_node_t ch = ig_build_text(ctx, title, &(ig_text_t){
            .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
        });
        if (!ig_node_is_null(ch)) {
            ig_layout_in_t hli = *ig_node_get_layout(ctx, ch);
            hli.width     = ig_grow(1.0f);
            hli.flex_grow = 1.0f;
            ig_node_set_layout(ctx, ch, &hli);
        }
        ig_a11y_set_role(ctx, ch, IG_A11Y_ROLE_HEADING);
        ig_a11y_set_heading_level(ctx, ch, 2u);
        if (anchor && anchor[0]) {
            (void)site_build_permalink_btn(ctx, app, "/manifesto", anchor, title);
        }
    }
}

/* ── Breakout Visual (Ch 02): Interactive Signal Pipeline Diagram (56rem) ── */
static void manifesto_build_pipeline_card(ig_ctx_t *ctx, site_app_t *app,
                                          manifesto_pipe_rt_t *pipe_rt, ig_bp_t bp, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;
    static const char *const k_pipe_modes[2]    = { "Paint-Only Signal", "Layout-Affecting Change" };
    static const char *const k_pipe_modes_sm[2] = { "Paint-Only", "Layout Change" };

    IG_CARD(&(ig_card_t){
        .title         = "How an Update Reaches the Screen",
        .subtitle      = "Toggle modes or send a pulse to watch paint-only changes jump straight over layout at 144 Hz with zero layout passes.",
        .elev          = IG_ELEV_2,
        .backdrop_blur = 20.0f,
        .gap           = ig_rem(0.85f),
    }) {
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.60f), .align_x = IG_SPACE_BETWEEN,
                              .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
            ig_node_t mseg = IG_SEGMENTED(&(ig_segmented_t){
                .labels = (bp <= IG_BP_SM) ? k_pipe_modes_sm : k_pipe_modes, .count = 2u,
                .active = app->man_pipe_mode,
                .a11y_label = "Pipeline update mode",
            });
            ig_node_set_bg_tok(ctx, mseg, IG_TOK_SURFACE_BASE);
            IG_BUTTON(&(ig_btn_t){
                .label      = "Send Signal Pulse",
                .a11y_label = "Animate a signal pulse through the pipeline",
                .icon       = IG_ICON_ZAP,
                .variant    = IG_BTN_TINTED,
                .on_click   = manifesto_on_send_pulse,
                .ud         = pipe_rt,
            });
        }

        ig_node_t bypass_vec = IG_NODE_NULL;
        ig_node_t bypass_txt = IG_NODE_NULL;
        ig_node_t stage_cards[5] = {
            IG_NODE_NULL, IG_NODE_NULL, IG_NODE_NULL, IG_NODE_NULL, IG_NODE_NULL
        };
        ig_node_t stage3_sub = IG_NODE_NULL;

        IG_COL(&(ig_col_t){ .gap = ig_rem(0.20f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
            bypass_txt = IG_TEXT("Skip layout -> paint only (0 layout passes)", &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
            });
            if (!compact) {
                bypass_vec = ig_node_create(ctx, IG_NODE_VECTOR);
                ig_node_append(ctx, ig_builder_parent(ctx), bypass_vec);
                ig_layout_in_t vli = ig_layout_in_default();
                vli.width  = ig_pct(100.0f);
                vli.height = ig_rem(2.6f);
                ig_node_set_layout(ctx, bypass_vec, &vli);
            }
        }

        static const char *const k_stage_titles[5] = {
            "1. Input", "2. Signal Graph", "3. Dirty Layout", "4. Render Plan", "5. GPU Frame"
        };
        static const char *const k_stage_subs[5] = {
            "Hit-test & route",
            "Notify bound leaves",
            "Skipped \xC2\xB7 0 passes",
            "Pack GPU stream",
            "Vulkan / WebGPU",
        };

        if (!compact) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.30f), .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                for (int i = 0; i < 5; i++) {
                    if (i > 0) {
                        IG_ICON(IG_ICON_ARROW_RIGHT, &(ig_icon_spec_t){
                            .size_rem = 0.90f, .fg_tok = IG_TOK_FG_TERTIARY,
                        });
                    }
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.60f, 0.55f),
                                    .gap = ig_rem(0.18f), .w = ig_grow(1.0f), .min_h = ig_rem(4.3f),
                                    .align_y = IG_CENTER },
                        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED,
                                    .border_tok = IG_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 0.50f,
                                    .elev = IG_ELEV_1, .inner_rim = 0.14f },
                    }) {
                        stage_cards[i] = ig_builder_parent(ctx);
                        IG_TEXT(k_stage_titles[i], &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                        });
                        ig_node_t sub = IG_TEXT(k_stage_subs[i], &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                        });
                        if (i == 2) stage3_sub = sub;
                    }
                }
            }
        } else {
            IG_GRID(&(ig_grid_t){
                .cols = (bp <= IG_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(11rem, 1fr))",
                .gap  = ig_rem(0.50f),
            }) {
                for (int i = 0; i < 5; i++) {
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.75f, 0.60f),
                                    .gap = ig_rem(0.15f), .w = ig_pct(100.0f) },
                        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED,
                                    .border_tok = IG_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 0.50f,
                                    .elev = IG_ELEV_1, .inner_rim = 0.14f },
                    }) {
                        stage_cards[i] = ig_builder_parent(ctx);
                        IG_TEXT(k_stage_titles[i], &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                        });
                        ig_node_t sub = IG_TEXT(k_stage_subs[i], &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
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
            ig_effect_create(ctx, manifesto_pipe_sync, pipe_rt);
        }
    }
}

/* ── Breakout Visual (Ch 05): Live Interactive Self-Auditor + verify_window.c (56rem) ── */
static void manifesto_build_audit_section(ig_ctx_t *ctx, site_app_t *app, ig_bp_t bp) {
    ig_ctx_t *_ig_ctx = ctx;
    IG_COL(&(ig_col_t){ .gap = ig_rem(0.95f), .w = ig_pct(100.0f) }) {
        IG_CARD(&(ig_card_t){
            .title    = "Run the Built-In Auditor on This Window",
            .subtitle = "Executes ig_audit_window() right now on the live page you are reading. Checks overflow, clipped text, overlapping siblings, hit targets, and contrast.",
            .elev     = IG_ELEV_2,
            .gap      = ig_rem(0.85f),
        }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .wrap = true }) {
                IG_BUTTON(&(ig_btn_t){
                    .label = "Run Live Audit",
                    .a11y_label = "Run Live WCAG & Overflow Audit",
                    .icon = IG_ICON_CHECK, .variant = IG_BTN_SOLID,
                    .on_click = manifesto_on_run_audit, .ud = app,
                });
                IG_BUTTON(&(ig_btn_t){
                    .label = "Copy Audit JSON", .a11y_label = "Copy live audit JSON",
                    .icon = IG_ICON_COPY, .variant = IG_BTN_SURFACE,
                    .on_click = manifesto_on_copy_json, .ud = app,
                });
            }

            IG_TEXT_BIND(app->man_audit_summary,
                          &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true });

            IG_GRID(&(ig_grid_t){
                .cols = (bp <= IG_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(14.5rem, 1fr))",
                .gap  = ig_rem(0.55f),
            }) {
                const ig_sig_t k_sigs[6] = {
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
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.75f, 0.55f),
                                    .gap = ig_rem(0.15f) },
                        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED,
                                    .border_tok = IG_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 0.50f,
                                    .elev = IG_ELEV_1, .inner_rim = 0.14f },
                    }) {
                        IG_TEXT_BIND(k_sigs[m], &(ig_text_t){
                            .role = IG_TYPE_H2,
                            .fg_tok = (m == 0) ? IG_TOK_ACCENT_FG : IG_TOK_SUCCESS_FG,
                        });
                        IG_TEXT(k_lbls[m], &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                    }
                }
            }

            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                            .pad = ig_pad_xy_rem(0.85f, 0.65f), .gap = ig_rem(0.25f) },
                .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .radius_rem = 0.45f },
            }) {
                IG_TEXT("LIVE AUDIT JSON", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true });
                ig_node_t jsc = ig_build_box(ctx, &(ig_box_t){
                    .layout = { .w = ig_pct(100.0f), .pad = ig_pad_trbl_rem(0.0f, 0.0f, 0.75f, 0.0f) },
                });
                ig_layout_in_t jli = *ig_node_get_layout(ctx, jsc);
                jli.scroll_x = true;
                jli.clip_overflow = true;
                ig_node_set_layout(ctx, jsc, &jli);
                IG_INTO(jsc) {
                    IG_TEXT_BIND(app->man_audit_json,
                                  &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_PRIMARY,
                                                 .monospace = true, .selectable = true });
                }
            }
        }

        site_build_code_card(ctx, app, "manifesto/verify_window.c",
            "/* Audit any live window in plain C11 (native Vulkan or WebAssembly) */\n"
            "static bool verify_ui_frame(ig_ctx_t *ctx, ig_win_t win) {\n"
            "    ig_layout_solve(ctx, win);\n"
            "    ig_audit_report_t rep;\n"
            "    ig_audit_report_init(&rep, ig_alloc_default());\n"
            "    bool clean = ig_audit_window(ctx, win, &rep);\n"
            "    /* Checks overflow, clipped text, overlapping siblings,\n"
            "       WCAG contrast ratios, and minimum hit-target sizes */\n"
            "    ig_audit_report_free(&rep);\n"
            "    return clean;\n"
            "}");
    }
}

/* ── Breakout Visual (Ch 06): Sleek 5-Row Monospace `igni` Command Strip (56rem) ── */
static void manifesto_build_igni_strip(ig_ctx_t *ctx) {
    ig_ctx_t *_ig_ctx = ctx;
    typedef struct {
        const char *cmd;
        const char *desc;
        const char *timing;
    } igni_row_t;

    static const igni_row_t k_rows[5] = {
        { "igni lint",
          "Token-aware static lint and pure-C11 core isolation check (" IG_BENCH_LINT_FILES_STR " files)",
          IG_BENCH_LINT_MS_STR },
        { "igni verify",
          "Parallel viewport, font-size, and Dark/Light WCAG + overflow matrix",
          IG_BENCH_VERIFY_FAST_S_STR },
        { "igni audit",
          "Stateful multi-route exploration, 0.0000% roundtrip diff, and anti-flicker",
          IG_BENCH_AUDIT_EXPLORE_S_STR },
        { "igni ctl",
          "Playwright-grade live window automation and inspection over a local socket",
          "< 1 ms" },
        { "igni workbench",
          "Live inotify shared-library hot-reload host with route preservation",
          "~0.5 ms" },
    };

    IG_BOX(&(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .clip_overflow = true },
        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                    .inner_rim = 0.14f, .backdrop_blur = 20.0f },
    }) {
        /* Header strip */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                        .gap = ig_rem(0.50f), .wrap = true, .w = ig_pct(100.0f),
                        .pad = ig_pad_xy_rem(0.95f, 0.65f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED },
        }) {
            IG_TEXT("IGNI CLI \xC2\xB7 UNIFIED TERMINAL LOOP", &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
            });
            IG_TEXT(IG_BENCH_IGNI_MUSL_STR " static musl \xC2\xB7 " IG_BENCH_TOOL_COUNT_STR " subcommands \xC2\xB7 doc/schema " IG_BENCH_DOC_MS_STR,
                     &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .wrap = true });
        }

        for (int r = 0; r < 5; r++) {
            manifesto_build_divider(ctx);
            /* Desktop & tablet (>= MD): sleek 3-column single row */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.85f),
                            .pad = ig_pad_xy_rem(0.95f, 0.65f), .w = ig_pct(100.0f),
                            .show_from_bp = IG_FROM_BP(IG_BP_MD) },
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_rem(9.6f), .no_shrink = true },
                }) {
                    IG_TEXT(k_rows[r].cmd, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG,
                        .monospace = true, .selectable = true,
                    });
                }
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_grow(1.0f) },
                }) {
                    IG_TEXT(k_rows[r].desc, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                        .wrap = true, .selectable = true,
                    });
                }
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                .min_w = ig_rem(4.8f), .pad = ig_pad_xy_rem(0.50f, 0.16f), .no_shrink = true },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f, .radius_rem = 0.40f },
                }) {
                    IG_TEXT(k_rows[r].timing, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG,
                        .monospace = true, .no_shrink = true,
                    });
                }
            }
            /* Compact & mobile (<= SM): 2-line stacked row, live on font zoom & resize */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.28f),
                            .pad = ig_pad_xy_rem(0.85f, 0.65f), .w = ig_pct(100.0f),
                            .show_until_bp = IG_UNTIL_BP(IG_BP_SM) },
            }) {
                IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                      .gap = ig_rem(0.45f), .wrap = true, .w = ig_pct(100.0f) }) {
                    IG_TEXT(k_rows[r].cmd, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG,
                        .monospace = true, .selectable = true,
                    });
                    IG_BOX(&(ig_box_t){
                        .layout = { .pad = ig_pad_xy_rem(0.45f, 0.14f), .no_shrink = true },
                        .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f, .radius_rem = 0.40f },
                    }) {
                        IG_TEXT(k_rows[r].timing, &(ig_text_t){
                            .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG,
                            .monospace = true, .no_shrink = true,
                        });
                    }
                }
                IG_TEXT(k_rows[r].desc, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                    .wrap = true, .selectable = true,
                });
            }
        }
    }
}

/* ── Breakout Visual (Ch 07): Shipping in current release vs. Next in v0.4.0+ Strip (56rem) ── */
static void manifesto_build_status_strip(ig_ctx_t *ctx, ig_bp_t bp) {
    ig_ctx_t *_ig_ctx = ctx;
    static const char *const k_shipped[5] = {
        "Linux Wayland + Vulkan and freestanding WebAssembly (WebGPU + WebGL2)",
        "Zero-bundler lazy WebAssembly route chunks and single-source igni shader compilation",
        IG_BENCH_COMPONENT_COUNT_STR " retained components, growable UTF-8 editor, 2D vectors, and custom GPU shaders",
        IG_BENCH_AUDIT_RULE_COUNT_STR " deterministic WCAG 2.2 AA and geometric audit rules built into the runtime",
        "Unified igni CLI (" IG_BENCH_TOOL_COUNT_STR " subcommands in a single " IG_BENCH_IGNI_MUSL_STR " static musl binary)",
    };
    static const char *const k_next[4] = {
        "Direct native macOS (Cocoa + Metal) and Windows (Win32 + D3D12 / Vulkan) backends",
        "Direct-to-metal GPU raster image pipeline and native OS file open/save portals",
        "Native OS screen-reader bridges (Linux AT-SPI2, Windows UIA, macOS NSAccessibility)",
        "Built-in i18n, BiDi/RTL layout mirroring, CJK/emoji typography, and centralized copy catalogs",
    };

    IG_GRID(&(ig_grid_t){
        .cols = (bp <= IG_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(21rem, 1fr))",
        .gap  = ig_rem(0.75f),
    }) {
        /* Left card: Shipping in current release */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .pad = ig_pad_xy_rem(1.00f, 0.90f),
                        .gap = ig_rem(0.75f), .w = ig_pct(100.0f), .align_y = IG_STRETCH },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                        .inner_rim = 0.14f },
        }) {
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_px(3.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.15f },
            }) {}
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.50f), .w = ig_grow(1.0f) }) {
                IG_TEXT("Shipping in " IGNI_VERSION_TAG, &(ig_text_t){
                    .role = IG_TYPE_H3, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
                });
                for (int si = 0; si < 5; si++) {
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_START, .w = ig_pct(100.0f) }) {
                        IG_ICON(IG_ICON_CHECK, &(ig_icon_spec_t){
                            .size_rem = 0.82f, .fg_tok = IG_TOK_SUCCESS_FG,
                        });
                        IG_BOX(&(ig_box_t){ .layout = { .w = ig_grow(1.0f) } }) {
                            IG_TEXT(k_shipped[si], &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                                .wrap = true, .selectable = true,
                            });
                        }
                    }
                }
            }
        }

        /* Right card: Next release status */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(1.00f, 0.90f),
                        .gap = ig_rem(0.50f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                        .inner_rim = 0.14f },
        }) {
            IG_TEXT("Next in v0.4.0+", &(ig_text_t){
                .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
            });
            for (int ni = 0; ni < 4; ni++) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_START, .w = ig_pct(100.0f) }) {
                    IG_ICON(IG_ICON_ARROW_RIGHT, &(ig_icon_spec_t){
                        .size_rem = 0.82f, .fg_tok = IG_TOK_FG_TERTIARY,
                    });
                    IG_BOX(&(ig_box_t){ .layout = { .w = ig_grow(1.0f) } }) {
                        IG_TEXT(k_next[ni], &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                            .wrap = true, .selectable = true,
                        });
                    }
                }
            }
        }
    }
}

/* ── Compact Responsive 2-Column Sources Cited Grid (56rem, collapses to 1-col on narrow mobile) ── */
static void manifesto_build_sources_grid(ig_ctx_t *ctx, site_app_t *app,
                                         manifesto_cite_rt_t *cite_rt, ig_bp_t bp) {
    ig_ctx_t *_ig_ctx = ctx;
    IG_COL(&(ig_col_t){ .gap = ig_rem(0.85f), .w = ig_pct(100.0f) }) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.30f), .w = ig_pct(100.0f) }) {
            IG_TEXT("REFERENCES \xC2\xB7 CITATIONS", &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
            });
            ig_node_t pa_h = IG_TEXT("Sources Cited in This Essay", &(ig_text_t){
                .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
            });
            ig_a11y_set_role(ctx, pa_h, IG_A11Y_ROLE_HEADING);
            ig_a11y_set_heading_level(ctx, pa_h, 2u);
        }

        manifesto_src_ud_t *src_uds = (manifesto_src_ud_t *)ig_scope_calloc(
            ctx, MANIFESTO_REF_COUNT, sizeof(manifesto_src_ud_t));

        IG_GRID(&(ig_grid_t){
            .cols = (bp <= IG_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(22rem, 1fr))",
            .gap  = ig_rem(0.65f),
        }) {
            for (uint32_t r = 0u; r < MANIFESTO_REF_COUNT; r++) {
                manifesto_src_ud_t *su = src_uds ? &src_uds[r] : NULL;
                if (su) {
                    su->app   = app;
                    su->label = k_manifesto_refs[r].title;
                    su->url   = k_manifesto_refs[r].url;
                }
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.40f),
                                .pad = ig_pad_xy_rem(0.85f, 0.72f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                .inner_rim = 0.14f },
                }) {
                    if (cite_rt) cite_rt->ref_cards[r] = ig_builder_parent(ctx);

                    IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                          .gap = ig_rem(0.40f), .wrap = true, .w = ig_pct(100.0f) }) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                        .pad = ig_pad_xy_rem(0.44f, 0.14f), .no_shrink = true },
                            .style  = { .bg_tok = IG_TOK_SURFACE_TINTED,
                                        .border_tok = IG_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 0.75f },
                        }) {
                            if (cite_rt) cite_rt->ref_badges[r] = ig_builder_parent(ctx);
                            ig_node_t bt = IG_TEXT(k_manifesto_refs[r].sym, &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .no_shrink = true,
                            });
                            if (cite_rt) cite_rt->ref_badge_txts[r] = bt;
                            {
                                ig_text_span_t bsp;
                                memset(&bsp, 0, sizeof(bsp));
                                bsp.start  = 0u;
                                bsp.len    = (uint32_t)strlen(k_manifesto_refs[r].sym);
                                bsp.fg_tok = IG_TOK_ACCENT_FG;
                                bsp.bold   = true;
                                ig_node_set_text_spans(ctx, bt, &bsp, 1u);
                            }
                        }
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.30f), .align_y = IG_CENTER }) {
                            char open_a11y[128];
                            char copy_a11y[128];
                            snprintf(open_a11y, sizeof(open_a11y), "Open %s", k_manifesto_refs[r].title);
                            snprintf(copy_a11y, sizeof(copy_a11y), "Copy URL for %s", k_manifesto_refs[r].title);
                            ig_node_t obtn = IG_BUTTON(&(ig_btn_t){
                                .label      = "Open",
                                .a11y_label = open_a11y,
                                .href       = k_manifesto_refs[r].url,
                                .icon       = IG_ICON_ARROW_RIGHT,
                                .variant    = IG_BTN_TINTED,
                                .on_click   = manifesto_on_open_source,
                                .ud         = su,
                            });
                            if (cite_rt) cite_rt->ref_open_btns[r] = obtn;
                            IG_ICON_BUTTON(&(ig_icon_btn_t){
                                .icon       = IG_ICON_COPY,
                                .a11y_label = copy_a11y,
                                .tooltip    = "Copy URL",
                                .variant    = IG_BTN_GHOST,
                                .on_click   = manifesto_on_copy_source,
                                .ud         = su,
                            });
                        }
                    }

                    IG_TEXT(k_manifesto_refs[r].title, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                        .wrap = true, .selectable = true,
                    });
                    IG_TEXT(k_manifesto_refs[r].note, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                        .wrap = true, .selectable = true,
                    });
                }
            }
        }

        if (cite_rt) {
            ig_effect_create(ctx, manifesto_cite_sync, cite_rt);
        }
    }
}

static void manifesto_ensure_init(ig_ctx_t *ctx, site_app_t *app) {
    if (!ctx || !app || app->manifesto_inited) return;
    ig_scope_t sc = ig_scope_is_alive(ctx, app->app_scope) ? app->app_scope : ig_scope_current(ctx);
    ig_scope_push(ctx, sc);
    app->man_pipe_mode       = ig_sig_i32(ctx, 0);
    app->man_audit_runs      = ig_sig_i32(ctx, 0);
    app->man_audit_nodes     = ig_sig_str(ctx, "--");
    app->man_audit_overflows = ig_sig_str(ctx, "--");
    app->man_audit_text_ov   = ig_sig_str(ctx, "--");
    app->man_audit_overlaps  = ig_sig_str(ctx, "--");
    app->man_audit_contrast  = ig_sig_str(ctx, "--");
    app->man_audit_targets   = ig_sig_str(ctx, "--");
    app->man_audit_summary   = ig_sig_str(ctx, "Click Run Live Audit to inspect every node on this page.");
    app->man_audit_json      = ig_sig_str(ctx, "{\"status\":\"ready\",\"hint\":\"Click Run Live Audit above\"}");
    ig_scope_pop(ctx);
    app->manifesto_inited = true;
}

static void manifesto_mount_section(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    manifesto_ensure_init(ctx, app);
    float win_w = 1280.0f, win_h = 800.0f;
    ig_win_size(ctx, app->win, &win_w, &win_h);
    ig_bp_t bp = ig_breakpoint(ig_ctx_tokens(ctx), win_w);
    bool compact = (bp <= IG_BP_MD);
    ig_len_t ch_gap = (bp <= IG_BP_SM) ? ig_rem(1.05f) : ig_rem(1.35f); /* 2.70rem rhythm across dividers */

    manifesto_pipe_rt_t *pipe_rt = (manifesto_pipe_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(manifesto_pipe_rt_t));
    if (pipe_rt) {
        pipe_rt->app         = app;
        pipe_rt->pulse_sig   = ig_sig_f32(ctx, -1.0f);
        pipe_rt->pulse_timer = IG_TIMER_NULL;
    }

    manifesto_cite_rt_t *cite_rt = (manifesto_cite_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(manifesto_cite_rt_t));
    if (cite_rt) {
        cite_rt->app        = app;
        cite_rt->active_ref = ig_sig_i32(ctx, -1);
    }

    IG_MOUNT(ctx, parent) {
        IG_SCROLL(&(ig_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = (bp <= IG_BP_SM) ? ig_pad_trbl_rem(0.95f, 0.95f, 2.00f, 0.45f)
                                     : ig_pad_trbl_rem(2.00f, 1.25f, 3.25f, 1.25f),
        }) {
            IG_COL(&(ig_col_t){ .gap = ig_rem(1.5f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                /* 56rem visual breakout stage with centered 44rem editorial prose tracks inside */
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ch_gap, .align_x = IG_CENTER,
                                .w = ig_pct(100.0f), .max_w = ig_rem(56.0f) },
                    .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Igni Manifesto",
                }) {
                    /* ── HERO & STONEBREAK LABS PULL-QUOTE (44rem editorial track) ── */
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.95f),
                                    .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                    }) {
                        IG_TEXT("MANIFESTO \xC2\xB7 STONEBREAK LABS",
                                 &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
                        ig_node_t title = IG_TEXT(
                            "Why We Built a UI Framework in Plain C11",
                            &(ig_text_t){ .role = IG_TYPE_H1, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                        ig_a11y_set_role(ctx, title, IG_A11Y_ROLE_HEADING);
                        ig_a11y_set_heading_level(ctx, title, 1u);

                        (void)manifesto_build_cited_text(ctx, cite_rt,
                            "Building fast desktop software today usually forces a bad trade-off. "
                            "Electron gives you modern layout and reactivity, then ships an entire browser and burns "
                            "hundreds of megabytes of RAM just to draw a small utility. "
                            "Established native toolkits like Qt and GTK drag in decades of accumulated tech debt, "
                            "sprawling dependencies, and layers of legacy glue before you paint your first screen. "
                            "Even newer systems-language toolkits trade one stack for another: hundreds of transitive "
                            "packages, multi-megabyte binaries, and slow rebuild loops.");

                        /* Crisp Pull-Quote Callout with 3px left accent stripe */
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .gap = ig_rem(0.95f),
                                        .pad = ig_pad_xy_rem(1.05f, 0.95f), .align_y = IG_STRETCH },
                            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                        .inner_rim = 0.14f, .backdrop_blur = 20.0f },
                        }) {
                            IG_BOX(&(ig_box_t){
                                .layout = { .w = ig_px(3.0f), .no_shrink = true },
                                .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.15f },
                            }) {}
                            IG_COL(&(ig_col_t){ .gap = ig_rem(0.35f), .w = ig_grow(1.0f) }) {
                                IG_TEXT(
                                    "\"Handmade shouldn't take years, modern shouldn't be bloated, strict shouldn't be slow, and AI shouldn't be slop.\"",
                                    &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .selectable = true });
                                IG_TEXT(
                                    "Stonebreak Labs \xC2\xB7 Igni brings fine-grained reactivity, GPU rendering, and automated verification down to plain C11.",
                                    &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true });
                            }
                        }
                    }

                    manifesto_build_divider(ctx);

                    /* ── CHAPTER 01: STACK COLLAPSE & WHY NATIVE WINS ── */
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.75f),
                                    .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                    }) {
                        manifesto_build_chapter_head(ctx, app, "stack-collapse",
                            "01 \xC2\xB7 STACK COLLAPSE & WHY NATIVE WINS",
                            "Native is going to eat the stack again");
                        (void)manifesto_build_cited_text(ctx, cite_rt,
                            "Web stacks did not win desktop software because HTML, JavaScript bundlers, and 150 MB "
                            "browser runtimes were ideal engineering. They won because instant URL delivery beat installers, "
                            "and maintaining separate Win32, Cocoa, GTK, and web codebases cost more than the Electron overhead. "
                            "Today, that trade-off is shifting:");

                        /* 4-row evidence card with uniform IG_TOK_ACCENT_FG left bars */
                        static const char *const k_sc_titles[4] = {
                            "Ahead-of-time native collapse",
                            "Compiled native over the wire",
                            "Native clients over sockets",
                            "GPU-native desktop craft",
                        };
                        static const char *const k_sc_bodies[4] = {
                            "Bun 1.5 \xC2\xA7" "1 compiles JS and TypeScript straight to native executables, cutting real production tool CPU and memory by roughly 40%.",
                            "Figma \xC2\xA7" "2 and Adobe Photoshop on the Web \xC2\xA7" "3 proved real C++ engines can ship directly into browser tabs via WebAssembly and GPU rendering.",
                            "Phoenix LiveView Native \xC2\xA7" "4 pioneered pushing lightweight UI updates over the wire to real native views instead of sluggish WebViews.",
                            "Native GPU-accelerated tools like Ghostty \xC2\xA7" "5 consistently beat Electron on input latency, memory usage, and frame pacing.",
                        };
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.60f),
                                        .pad = ig_pad_xy_rem(0.95f, 0.85f), .w = ig_pct(100.0f) },
                            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                        .inner_rim = 0.14f },
                        }) {
                            for (int bi = 0; bi < 4; bi++) {
                                IG_BOX(&(ig_box_t){
                                    .layout = { .dir = IG_DIR_ROW, .align_y = IG_STRETCH,
                                                .gap = ig_rem(0.65f), .w = ig_pct(100.0f) },
                                }) {
                                    IG_BOX(&(ig_box_t){
                                        .layout = { .w = ig_px(2.0f), .min_h = ig_rem(1.1f), .no_shrink = true },
                                        .style  = { .bg_tok = IG_TOK_ACCENT_FG, .radius_rem = 0.10f },
                                    }) {}
                                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.14f), .w = ig_grow(1.0f) }) {
                                        IG_TEXT(k_sc_titles[bi], &(ig_text_t){
                                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                                        });
                                        (void)manifesto_build_cited_text_ex(ctx, cite_rt, k_sc_bodies[bi],
                                                                            IG_TYPE_SMALL, IG_TOK_FG_SECONDARY);
                                    }
                                }
                            }
                        }

                        (void)manifesto_build_cited_text(ctx, cite_rt,
                            "WebAssembly turns the browser into a zero-install target for compiled native code, and better "
                            "tooling lowers the cost of targeting real platform APIs directly. When one plain C11 codebase "
                            "renders at 144 Hz on Vulkan and ships over HTTP in kilobytes of WebAssembly and WebGPU, "
                            "the heavy JavaScript stack in between is no longer necessary.");
                    }

                    manifesto_build_divider(ctx);

                    /* ── CHAPTER 02: REACTIVITY & MEMORY (+ Interactive Pipeline Diagram Breakout) ── */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(1.25f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.65f),
                                        .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                        }) {
                            manifesto_build_chapter_head(ctx, app, "reactivity-memory",
                                "02 \xC2\xB7 REACTIVITY & MEMORY",
                                "Fine-grained signals fit flat C memory naturally");
                            (void)manifesto_build_cited_text(ctx, cite_rt,
                                "SolidJS \xC2\xA7" "6 proved that you never need to re-run component trees on every keystroke. "
                                "Mount views once, then wire reactive signals straight to the exact leaf properties that depend on them. "
                                "In C11, that model pairs naturally with Mike Acton's data-oriented Struct-of-Arrays layout \xC2\xA7" "7 "
                                "and the Handmade ethos of explicit, predictable memory \xC2\xA7" "8. "
                                "Every node, signal, and scope lives in a flat array addressed by a 32-bit generational handle. "
                                "When a view closes, its scope frees all child nodes, listeners, timers, and allocations in one sweep. "
                                "Stale callbacks cannot crash a live window.");
                        }

                        manifesto_build_pipeline_card(ctx, app, pipe_rt, bp, compact);
                    }

                    manifesto_build_divider(ctx);

                    /* ── CHAPTER 03: C11 VS. RUST & GPUI (+ 2-Col Comparison Breakout) ── */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(1.15f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.65f),
                                        .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                        }) {
                            manifesto_build_chapter_head(ctx, app, "c11-vs-rust-gpui",
                                "03 \xC2\xB7 C11 VS. RUST & GPUI",
                                "Why C11 instead of Rust and GPUI?");
                            (void)manifesto_build_cited_text(ctx, cite_rt,
                                "GPUI \xC2\xA7" "9 and Zed proved that a native GPU-first UI can match browser ergonomics while "
                                "running far faster than Electron. We respect that work enormously. GPUI leads Igni today "
                                "on cross-platform maturity across macOS, Windows, and Linux. Igni takes a different bet "
                                "in plain ISO C11: zero crate bloat, instant rebuilds, a universal C ABI, and fine-grained leaf "
                                "signals that skip layout altogether. The entire framework (retained core, Wayland and Vulkan "
                                "backend, freestanding WebAssembly host, and all three GPU shader targets) measures "
                                IG_BENCH_LOC_FRAMEWORK_STR " lines with zero external core dependencies. The pure-C11 core is "
                                IG_BENCH_LOC_CORE_STR " lines. One engineer can read it in a day.");
                        }

                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.65f), .w = ig_pct(100.0f) }) {
                            IG_GRID(&(ig_grid_t){
                                .cols = (bp <= IG_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(21rem, 1fr))",
                                .gap  = ig_rem(0.75f),
                            }) {
                                IG_BOX(&(ig_box_t){
                                    .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(1.00f, 0.85f),
                                                .gap = ig_rem(0.35f), .w = ig_pct(100.0f) },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                                .inner_rim = 0.14f },
                                }) {
                                    IG_TEXT("Where GPUI leads today", &(ig_text_t){
                                        .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                                    });
                                    IG_TEXT(
                                        "Battle-tested daily inside Zed across macOS, Windows, and Linux, with mature native OS integration and a rich Rust ecosystem.",
                                        &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                                }
                                IG_BOX(&(ig_box_t){
                                    .layout = { .dir = IG_DIR_ROW, .pad = ig_pad_xy_rem(1.00f, 0.85f),
                                                .gap = ig_rem(0.75f), .w = ig_pct(100.0f), .align_y = IG_STRETCH },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                                .inner_rim = 0.14f },
                                }) {
                                    IG_BOX(&(ig_box_t){
                                        .layout = { .w = ig_px(3.0f), .no_shrink = true },
                                        .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.15f },
                                    }) {}
                                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.35f), .w = ig_grow(1.0f) }) {
                                        IG_TEXT("Why Igni bets on C11", &(ig_text_t){
                                            .role = IG_TYPE_H3, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
                                        });
                                        IG_TEXT(
                                            IG_BENCH_CORE_WASM_RAW_STR " freestanding WebAssembly core (" IG_BENCH_CORE_WASM_BR_STR
                                            " Brotli), ~0.5 ms shared-library hot-reloading, direct C ABI for any language, and 0-layout leaf signals.",
                                            &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                                    }
                                }
                            }
                            {
                                static const struct { const char *title; const char *body; } k_c11_xp[3] = {
                                    {
                                        "Every OS speaks C",
                                        "Linux, Windows, macOS, mobile, embedded targets, and freestanding WebAssembly all run C natively with no runtime VM or bridge layer.",
                                    },
                                    {
                                        "Flat ABI for any language",
                                        "A plain C11 ABI lets teams call Igni directly from Rust, Zig, C++, Odin, Swift, or Python without wrapper runtimes or ecosystem lock-in.",
                                    },
                                    {
                                        "Toolchains that last decades",
                                        "Standard C11 compiles in milliseconds across x86_64, arm64, RISC-V, and wasm32 without edition churn or breaking package trees.",
                                    },
                                };
                                IG_GRID(&(ig_grid_t){
                                    .cols = (bp <= IG_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(15rem, 1fr))",
                                    .gap  = ig_rem(0.75f),
                                }) {
                                    for (uint32_t xi = 0u; xi < 3u; xi++) {
                                        IG_BOX(&(ig_box_t){
                                            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(1.00f, 0.85f),
                                                        .gap = ig_rem(0.35f), .w = ig_pct(100.0f) },
                                            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                                        .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                                        .inner_rim = 0.14f },
                                        }) {
                                            IG_TEXT(k_c11_xp[xi].title, &(ig_text_t){
                                                .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                                            });
                                            IG_TEXT(k_c11_xp[xi].body, &(ig_text_t){
                                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                                            });
                                        }
                                    }
                                }
                            }
                            IG_ROW(&(ig_row_t){ .align_x = IG_START, .w = ig_pct(100.0f) }) {
                                IG_BUTTON(&(ig_btn_t){
                                    .label      = "Inspect full codebase breakdown",
                                    .a11y_label = "Inspect full codebase breakdown in Benchmarks",
                                    .href       = "#/benchmarks",
                                    .icon       = IG_ICON_ARROW_RIGHT,
                                    .variant    = IG_BTN_GHOST,
                                    .on_click   = manifesto_on_go_bench,
                                    .ud         = app,
                                });
                            }
                        }
                    }

                    manifesto_build_divider(ctx);

                    /* ── CHAPTER 04: PLAIN .C OVER UI LANGUAGES (+ Distinct GPU Math Beat) ── */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(1.15f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.65f),
                                        .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                        }) {
                            manifesto_build_chapter_head(ctx, app, "plain-c",
                                "04 \xC2\xB7 PLAIN .C OVER UI LANGUAGES",
                                "Plain .c files beat custom UI languages");
                            (void)manifesto_build_cited_text(ctx, cite_rt,
                                "Every custom UI language or template preprocessor adds friction. You inherit extra build "
                                "steps, opaque compiler errors, broken debuggers, and another dialect for both engineers "
                                "and coding agents to misread. Igni keeps every screen, component, and reactive binding "
                                "in plain ISO C11 using designated initializers and a handful of small macros. Your compiler "
                                "type-checks every prop, your debugger steps straight into layout code, and every standard "
                                "C tool works out of the box.");
                        }

                        /* Distinct visual sub-beat: Direct Math over Heavy Rendering Stacks (56rem) */
                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.75f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                            IG_BOX(&(ig_box_t){
                                .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.25f),
                                            .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                            }) {
                                IG_TEXT("DIRECT MATH OVER HEAVY RENDERING STACKS", &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
                                });
                                IG_TEXT(
                                    "The GPU renderer follows the same principle: skip multi-pass shadow atlases and fragile subpixel hacks, and handle depth and typography directly in two focused passes.",
                                    &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true, .selectable = true });
                            }

                            IG_GRID(&(ig_grid_t){
                                .cols = (bp <= IG_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(21rem, 1fr))",
                                .gap  = ig_rem(0.75f),
                            }) {
                                IG_BOX(&(ig_box_t){
                                    .layout = { .dir = IG_DIR_ROW, .pad = ig_pad_xy_rem(1.00f, 0.85f),
                                                .gap = ig_rem(0.75f), .w = ig_pct(100.0f), .align_y = IG_STRETCH },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                                .inner_rim = 0.14f },
                                }) {
                                    IG_BOX(&(ig_box_t){
                                        .layout = { .w = ig_px(2.0f), .no_shrink = true },
                                        .style  = { .bg_tok = IG_TOK_ACCENT_FG, .radius_rem = 0.10f },
                                    }) {}
                                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.32f), .w = ig_grow(1.0f) }) {
                                        IG_TEXT("Single-Quad Analytical Shadows", &(ig_text_t){
                                            .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                                        });
                                        (void)manifesto_build_cited_text_ex(ctx, cite_rt,
                                            "Evan Wallace's closed-form Gaussian integral \xC2\xA7" "10 evaluates smooth rounded-rectangle drop shadows in a single fragment pass. Zero offscreen blur targets and zero shadow atlas memory.",
                                            IG_TYPE_SMALL, IG_TOK_FG_SECONDARY);
                                    }
                                }

                                IG_BOX(&(ig_box_t){
                                    .layout = { .dir = IG_DIR_ROW, .pad = ig_pad_xy_rem(1.00f, 0.85f),
                                                .gap = ig_rem(0.75f), .w = ig_pct(100.0f), .align_y = IG_STRETCH },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                                .inner_rim = 0.14f },
                                }) {
                                    IG_BOX(&(ig_box_t){
                                        .layout = { .w = ig_px(2.0f), .no_shrink = true },
                                        .style  = { .bg_tok = IG_TOK_ACCENT_FG, .radius_rem = 0.10f },
                                    }) {}
                                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.32f), .w = ig_grow(1.0f) }) {
                                        IG_TEXT("OLED-Safe Grayscale Text", &(ig_text_t){
                                            .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                                        });
                                        (void)manifesto_build_cited_text_ex(ctx, cite_rt,
                                            "FreeType vertical-only hinting and native stem darkening \xC2\xA7" "11 pair with 4-phase horizontal positioning and linear-light coverage calibration. Text stays crisp on QD-OLED and WOLED panels with zero RGB fringing.",
                                            IG_TYPE_SMALL, IG_TOK_FG_SECONDARY);
                                    }
                                }
                            }
                        }
                    }

                    manifesto_build_divider(ctx);

                    /* ── CHAPTER 05: BUILT-IN VERIFICATION (+ Live Self-Auditor & verify_window.c) ── */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(1.25f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.65f),
                                        .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                        }) {
                            manifesto_build_chapter_head(ctx, app, "verification",
                                "05 \xC2\xB7 BUILT-IN VERIFICATION",
                                "The build should catch visual bugs before users do");
                            (void)manifesto_build_cited_text(ctx, cite_rt,
                                "Calling software \"safe\" when it leaks VRAM, clips labels, drops frames, or ships "
                                "unreadable low-contrast text misses the point. Borrowing from SQLite's testing discipline "
                                "\xC2\xA7" "12 and TigerBeetle's TigerStyle budgets \xC2\xA7" "13, verification belongs inside "
                                "the build itself. W3C WCAG 2.2 and axe-core \xC2\xA7" "14 showed accessibility can be checked "
                                "mechanically. Because Igni owns its layout solver and color tokens, the runtime runs "
                                IG_BENCH_AUDIT_RULE_COUNT_STR " deterministic WCAG 2.2 AA and geometric checks on any live "
                                "window in under a millisecond and outputs exact coordinates and contrast ratios as JSON.");
                        }

                        manifesto_build_audit_section(ctx, app, bp);
                    }

                    manifesto_build_divider(ctx);

                    /* ── CHAPTER 06: AGENT-NATIVE CLI TOOLING (+ 5-Row Monospace igni Strip) ── */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(1.20f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                        ig_router_set_anchor(ctx, ig_builder_parent(ctx), "agent-tooling");
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.65f),
                                        .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                        }) {
                            manifesto_build_chapter_head(ctx, app, "agent-tooling",
                                "06 \xC2\xB7 AGENT-NATIVE CLI TOOLING",
                                "Built for humans and AI agents from the terminal up");
                            (void)manifesto_build_cited_text(ctx, cite_rt,
                                "As diffusion language models \xC2\xA7" "17, custom inference silicon \xC2\xA7" "18, "
                                "and faster local models push code generation into thousands of tokens per second, "
                                "an agent can write an entire UI component in a fraction of a second. If compiling, "
                                "bundling, and booting a headless browser test harness still takes 10 to 30 seconds, "
                                "the UI toolchain becomes the bottleneck and fast models spend most of their time waiting.");
                            (void)manifesto_build_cited_text(ctx, cite_rt,
                                "Both Armin Ronacher \xC2\xA7" "15 and Anthropic's agent engineering team \xC2\xA7" "16 "
                                "noted that composable CLI tools beat heavy GUI wrappers and bloated MCP plumbing on token "
                                "cost, speed, and reliability: text in, JSON out, self-describing via --help, and scriptable "
                                "from any shell. Igni packs its entire toolchain into one " IG_BENCH_IGNI_MUSL_STR
                                " static executable (igni) centered around igni workbench\xE2\x80\x94"
                                "a live hot-reloading studio where humans and AI agents co-design in the same window with "
                                "sub-2 ms reloads, live A/B scene-tree diffing, and inline review pins.");
                        }

                        manifesto_build_igni_strip(ctx);
                    }

                    manifesto_build_divider(ctx);

                    /* ── CHAPTER 07: HONEST RELEASE STATUS & CLOSING SIGN-OFF ── */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(1.15f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.50f),
                                        .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                        }) {
                            manifesto_build_chapter_head(ctx, app, "status",
                                "07 \xC2\xB7 WHERE " IGNI_VERSION_TAG " STANDS",
                                "Where " IGNI_VERSION_TAG " stands today, and what comes next");
                        }

                        manifesto_build_status_strip(ctx, bp);

                        /* Crisp 2-sentence closing manifesto sign-off (44rem editorial track) */
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.45f),
                                        .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                        }) {
                            IG_TEXT(
                                "Fast, readable, accessible software does not need hundreds of megabytes of runtime overhead. Plain C11, direct GPU rendering, and build-time checks are enough to ship native desktop and web apps from one codebase.",
                                &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .selectable = true });
                            IG_TEXT(
                                "Stonebreak Labs \xC2\xB7 Igni " IGNI_VERSION_TAG,
                                &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true });
                        }
                    }

                    manifesto_build_divider(ctx);

                    /* ── COMPACT 2-COLUMN SOURCES CITED GRID (56rem) ── */
                    manifesto_build_sources_grid(ctx, app, cite_rt, bp);

                    /* ── NEXT STEPS FOOTER ── */
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.60f), .wrap = true, .w = ig_pct(100.0f) }) {
                        IG_BUTTON(&(ig_btn_t){
                            .label = compact ? "Components" : "Explore Component Wiki",
                            .a11y_label = "Explore Component Wiki",
                            .href = "#/components",
                            .icon = IG_ICON_LAYERS,
                            .variant = IG_BTN_SOLID, .on_click = manifesto_on_go_comp, .ud = app,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = compact ? "Docs Wiki" : "Read Documentation",
                            .a11y_label = "Read Documentation Wiki",
                            .href = "#/docs",
                            .icon = IG_ICON_ARROW_RIGHT,
                            .variant = IG_BTN_TINTED, .on_click = manifesto_on_go_docs, .ud = app,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = compact ? "Benchmarks" : "Measured Benchmarks",
                            .a11y_label = "View Verified Benchmarks",
                            .href = "#/benchmarks",
                            .icon = IG_ICON_ZAP,
                            .variant = IG_BTN_SURFACE, .on_click = manifesto_on_go_bench, .ud = app,
                        });
                    }
                }
            }
        }
    }
}

#endif /* IGNI_FLAGSHIP_SITE_VIEW_MANIFESTO_H */
