#ifndef IGNI_FLAGSHIP_SITE_MANIFESTO_WIDGETS_H
#define IGNI_FLAGSHIP_SITE_MANIFESTO_WIDGETS_H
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
                            .overflow = IG_TEXT_ELLIPSIS,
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
                                                 .monospace = true, .wrap = true, .selectable = true });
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

#endif /* IGNI_FLAGSHIP_SITE_MANIFESTO_WIDGETS_H */
