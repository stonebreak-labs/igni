/*
 * tools/gen_api_docs.c — Pure ISO C11 Auto-Generated API Reference Extractor
 *
 * Parses public headers under include/igni/core/, igni.h, and short.h to emit
 * examples/flagship_site/site_api_data.h with exact C11 signatures, parameters,
 * header paths, categories, chapter links, descriptions, and related symbols.
 *
 * Zero Python, zero external dependencies, <200 ms compile, <5 ms runtime.
 *
 * Usage:
 *   bin/gen_api_docs [--root <dir>] [--out <path>] [--check]
 */
#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <dirent.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_SYMS      2048
#define MAX_PARAMS    6
#define MAX_SIG_LEN   384
#define MAX_DESC_LEN  280
#define MAX_NAME_LEN  80
#define MAX_TYPE_LEN  80
#define MAX_HDR_LEN   80

typedef enum {
    KIND_FUNC  = 0,
    KIND_MACRO = 1,
    KIND_TYPE  = 2
} api_kind_t;

typedef struct {
    char name[MAX_NAME_LEN];
    char type[MAX_TYPE_LEN];
    char desc[160];
} api_param_t;

typedef struct {
    char       name[MAX_NAME_LEN];
    api_kind_t kind;
    char       category[32];
    int        cat_order;
    char       header[MAX_HDR_LEN];
    char       header_file[48];
    char       chapter_slug[32];
    char       signature[MAX_SIG_LEN];
    char       summary[MAX_DESC_LEN];
    int        param_count;
    api_param_t params[MAX_PARAMS];
    int        related[3];
} api_sym_t;

static api_sym_t g_syms[MAX_SYMS];
static int       g_sym_count = 0;

/* ==================== Curated High-Value Public API Registry ====================
 * Every symbol listed here MUST be parsed live from include/igni/core/ headers.
 * Keeping the catalog focused (~165 symbols) keeps igni_site.wasm crisp and
 * guarantees every symbol cited in Docs & CLI has exact header-extracted signatures.
 */
typedef struct {
    const char *name;
    const char *cat_override;     /* NULL = derive from header */
    const char *chapter_override; /* NULL = derive from header */
    const char *fallback_desc;    /* clean human summary if header comment is terse/absent */
} curated_meta_t;

static const curated_meta_t k_curated[] = {
    /* ---- Core & Scene ---- */
    { "ig_ctx_t", NULL, "architecture",
      "Opaque root context owning all growable node, signal, scope, timer, and window pools." },
    { "ig_node_t", NULL, "architecture",
      "32-bit generational handle (20-bit index + 12-bit generation) addressing a retained scene node safely." },
    { "ig_scope_t", "Signals", "architecture",
      "32-bit generational handle to an owned reactive lifetime that auto-disposes child nodes, signals, effects, timers, and allocations." },
    { "ig_sig_t", "Signals", "signals",
      "32-bit generational handle to an untyped reactive signal or derived memo inside a context." },
    { "ig_effect_t", "Signals", "signals",
      "32-bit generational handle to a reactive effect that re-runs automatically when tracked signals change." },
    { "ig_win_t", NULL, "architecture",
      "32-bit generational handle representing a native window, secondary toplevel, or escaping popup." },
    { "ig_doc_t", "Text", "text-engine",
      "32-bit generational handle to a growable UTF-8 gap-buffer document with undo/redo and line indexing." },
    { "ig_shader_t", "Rendering", "rendering",
      "32-bit generational handle to a registered cross-backend custom GPU fragment shader." },
    { "ig_len_t", "Layout", "layout",
      "First-class CSS length value supporting auto, px, rem, percent, fr, grow, fit, and minmax." },
    { "ig_rect_t", NULL, "layout",
      "Axis-aligned logical pixel rectangle (x, y, w, h) produced by layout solving and hit-testing." },
    { "ig_rgba_t", "Rendering", "rendering",
      "Floating-point sRGB color with alpha channel in [0.0..1.0]." },
    { "ig_bp_t", "Layout", "layout",
      "Five rem-based responsive viewport breakpoints: XS (<24rem), SM (<34rem), MD (<48rem), LG (<64rem), and XL (>=64rem)." },
    { "ig_color_tok_t", "Rendering", "rendering",
      "Semantic color token ID resolved atomically across Dark and Light themes without hardcoded hex colors." },
    { "IG_TOK_SURFACE_BASE", "Rendering", "rendering",
      "Primary window background semantic color token resolved atomically for Dark and Light themes." },
    { "IG_TOK_SURFACE_CARD", "Rendering", "rendering",
      "Elevated card surface semantic color token stepped cleanly above IG_TOK_SURFACE_BASE." },
    { "IG_TOK_SURFACE_CODE", "Rendering", "rendering",
      "Recessed tonal code-well surface token for borderless IG_PROSE inline code chips across Dark and Light presets." },
    { "IG_TOK_FG_PRIMARY", "Rendering", "rendering",
      "Primary high-contrast foreground text token (>= 10:1 WCAG AAA on base and card surfaces)." },
    { "IG_TOK_ACCENT_FG", "Rendering", "rendering",
      "Accent text and icon token tuned for >= 4.5:1 WCAG AA readability across all 4 presets." },
    { "ig_elev_t", "Rendering", "rendering",
      "Four analytical SDF shadow elevation tiers (IG_ELEV_0 through IG_ELEV_3) rendered in a single GPU pass." },
    { "IG_ELEV_1", "Rendering", "rendering",
      "Subtle analytical SDF elevation shadow for inline cards and panels." },
    { "IG_ELEV_2", "Rendering", "rendering",
      "Medium analytical SDF elevation shadow for floating surfaces and hero cards." },
    { "IG_ELEV_3", "Rendering", "rendering",
      "Deep analytical SDF elevation shadow for popovers, modals, and drawers." },
    { "IG_TEXT_ELLIPSIS", "Layout", "layout",
      "Single-line text overflow mode that clips with an ellipsis and auto-attaches a truncation tooltip." },
    { "IG_BP_XS", "Layout", "layout",
      "Narrow tile breakpoint (< 24rem, e.g. 310px phone or compact sidebar)." },
    { "IG_BP_SM", "Layout", "layout",
      "Compact popout breakpoint (24rem to 34rem)." },
    { "IG_BP_MD", "Layout", "layout",
      "Half-screen and tablet breakpoint (34rem to 48rem)." },
    { "IG_BP_LG", "Layout", "layout",
      "Standard desktop window breakpoint (48rem to 64rem)." },
    { "IG_BP_XL", "Layout", "layout",
      "Wide and maximized viewport breakpoint (>= 64rem)." },
    { "ig_text_span_t", "Text", "text-engine",
      "Inline rich-text styling run specifying byte range, color token, bold, italic, underline, or monospace flags, and optional clickable link_id." },
    { "ig_str_buf_t", NULL, "signals",
      "Growable heap-backed UTF-8 string buffer used by string memos, JSON serializers, and document exports." },
    { "ig_str_buf_cstr", NULL, "wcag",
      "Returns a guaranteed non-NULL null-terminated C string view into an ig_str_buf_t." },
    { "ig_gpu_tier_t", "Rendering", "rendering",
      "Runtime GPU capability tier (FULL, LOW_POWER, or SOFTWARE) used to scale blur and ambient shaders." },
    { "IG_GPU_TIER_FULL", "Rendering", "rendering",
      "Hardware GPU tier meeting frame budget with full 4x MSAA, Dual Kawase blur, and ambient shaders." },
    { "IG_GPU_TIER_LOW_POWER", "Rendering", "rendering",
      "Constrained integrated GPU tier that simplifies blur passes and pauses ambient backdrops at rest." },
    { "IG_GPU_TIER_SOFTWARE", "Rendering", "rendering",
      "CPU software renderer tier (llvmpipe, SwiftShader, Lavapipe) using 1x MSAA and tonal glass without blur thrash." },

    { "ig_ctx_create", NULL, "architecture",
      "Allocates and initializes a new Igni context with default allocator, root scope, and Stonebreak Dark tokens." },
    { "ig_win_root", NULL, "quick-start",
      "Returns the root container node handle for a window, typically passed to IG_MOUNT()." },
    { "ig_win_bp_signal", "Layout", "layout",
      "Returns a reactive i32 signal holding the window's active ig_bp_t responsive breakpoint." },
    { "ig_nodes_reserve", NULL, "architecture",
      "Pre-allocates contiguous SoA node pools to avoid reallocations when mounting large subtrees." },
    { "ig_node_create", NULL, "architecture",
      "Allocates a retained node of the given kind inside the active scope and returns its 32-bit generational handle." },
    { "ig_node_is_alive", NULL, "architecture",
      "Checks in O(1) whether a 32-bit node handle still matches its slot's live generation counter." },
    { "ig_node_append", NULL, "architecture",
      "Appends a child node to the end of a parent's child list and marks layout dirty." },
    { "ig_node_set_text_paint_only", "Text", "signals",
      "Updates a text node's string inside its existing solved box without triggering layout (0 layout passes)." },
    { "ig_node_set_text_spans", "Text", "text-engine",
      "Attaches inline styled runs (monospace, color tokens, underlines, clickable link IDs) to a text node." },
    { "ig_node_set_span_click", "Text", "components",
      "Registers a callback fired when the reader clicks a text span with a non-zero link_id." },
    { "ig_node_rect", "Layout", "layout",
      "Returns a node's latest solved logical pixel rectangle (x, y, w, h)." },
    { "ig_node_set_portal_root", "Layout", "layout",
      "Marks a container as an overlay portal root so modals, drawers, popovers, menus, tooltips, and toasts mount inside and clamp to its bounds." },
    { "ig_node_is_portal_root", "Layout", "layout",
      "Returns true if a node is configured as an enclosing overlay portal-root stage (checked by overlays and ig_audit_window())." },
    { "ig_node_set_accent", "Rendering", "rendering",
      "Sets or clears a scoped subtree accent color on a node (cold style_ext pool, 0 B hot_slab growth, 0 layout passes) without mutating global ctx->tokens." },
    { "ig_node_tokens", "Rendering", "rendering",
      "Resolves the effective ig_tokens_t for a node, walking ancestors for the nearest scoped accent override (O(1) fast-path to &ctx->tokens when unused)." },
    { "ig_str_fmt", NULL, "signals",
      "Formats printf-style UTF-8 text into a growable ig_str_buf_t (commonly used inside string memos)." },
    { "ig_hash_str", NULL, "control-flow",
      "Computes a deterministic 64-bit FNV-1a hash of a C string—ideal for stable IG_FOR keys and context keys." },

    /* ---- Signals & Scopes ---- */
    { "ig_sig_bool_t", "Signals", "signals", "Compile-time type-safe wrapper around ig_sig_t holding a bool value for ig_get()/ig_set()." },
    { "ig_sig_i32_t",  "Signals", "signals", "Compile-time type-safe wrapper around ig_sig_t holding a 32-bit signed integer." },
    { "ig_sig_f32_t",  "Signals", "signals", "Compile-time type-safe wrapper around ig_sig_t holding a 32-bit float." },
    { "ig_sig_str_t",  "Signals", "signals", "Compile-time type-safe wrapper around ig_sig_t holding a UTF-8 string." },
    { "ig_sig_rgba_t", "Signals", "signals", "Compile-time type-safe wrapper around ig_sig_t holding an ig_rgba_t color." },

    { "ig_get", "Signals", "signals",
      "ISO C11 _Generic macro reading any typed signal (bool, i32, f32, str, or rgba) and subscribing the active observer." },
    { "ig_set", "Signals", "signals",
      "ISO C11 _Generic macro writing a new value to a typed signal with equality short-circuiting and topological flush." },
    { "IG_BATCH", "Signals", "signals",
      "Scoped block coalescing multiple signal writes so downstream memos and effects flush once with zero diamond glitches." },
    { "IG_UNTRACK", "Signals", "signals",
      "Scoped block reading signals without subscribing the currently running memo or effect." },
    { "IG_SHOW", "Signals", "control-flow",
      "Declarative conditional branch that mounts mount_then or mount_else in an owned scope only when a bool signal flips." },
    { "IG_REACTIVE_SLOT", "Signals", "control-flow",
      "Declarative reactive slot that disposes its prior child scope and remounts whenever a signal changes." },
    { "IG_SWITCH", "Signals", "control-flow",
      "Declarative multi-branch switcher pairing IG_MATCH() cases to an integer signal—ideal for tabs and page routing." },
    { "IG_MATCH", "Signals", "control-flow",
      "Declares a matched branch inside an IG_SWITCH() block with its own auto-disposed scope." },
    { "IG_MATCH_DEFAULT", "Signals", "control-flow",
      "Declares the fallback branch inside an IG_SWITCH() block when no integer case matches." },
    { "IG_FOR", "Signals", "control-flow",
      "64-bit keyed list reconciler that mounts each key once and moves or disposes only changed rows." },

    { "ig_scope_create", "Signals", "architecture",
      "Creates a child reactive scope under parent; disposing the parent automatically disposes all child scopes." },
    { "ig_scope_push", "Signals", "architecture",
      "Makes a scope active so subsequent nodes, signals, effects, timers, and allocations attach to it." },
    { "ig_scope_pop", "Signals", "architecture",
      "Restores the previously active reactive scope on the scope stack." },
    { "ig_scope_current", "Signals", "architecture",
      "Returns the currently active reactive scope handle." },
    { "ig_scope_dispose", "Signals", "architecture",
      "Cancels listeners, runs LIFO cleanup hooks, frees scope allocations, destroys child nodes/signals, and bumps generations in O(k)." },
    { "ig_scope_alloc", "Signals", "quick-start",
      "Allocates zero-initialized state owned by the active scope; freed automatically when the scope disposes (safe on native and WASM)." },
    { "ig_scope_calloc", "Signals", "architecture",
      "Allocates a zero-initialized array owned by the active scope; auto-freed on scope disposal." },
    { "ig_on_cleanup", "Signals", "architecture",
      "Registers a LIFO destructor callback on the active scope to release external handles or documents on unmount." },
    { "IG_CONTEXT_KEY", "Signals", "architecture",
      "Hashes a literal string into a 64-bit ig_ctx_key_t for ig_provide() and ig_use_context()." },
    { "ig_provide", "Signals", "architecture",
      "Binds a pointer to a 64-bit key on the active scope so descendants can retrieve it without globals or prop-drilling." },
    { "ig_use_context", "Signals", "architecture",
      "Walks active ancestor scopes to look up a value registered with ig_provide()." },
    { "ig_sig_ptr", "Signals", "control-flow", "Creates an untyped pointer signal (often paired with ig_sig_notify() for keyed lists)." },
    { "ig_sig_get_bool", "Signals", "signals", "Reads an untyped bool ig_sig_t directly (for signals returned by core APIs rather than ig_tsig_*)." },
    { "ig_sig_get_i32",  "Signals", "signals", "Reads an untyped int32 ig_sig_t directly (required for ig_doc_version_sig(), ig_theme_signal(), etc.)." },
    { "ig_sig_get_f32",  "Signals", "signals", "Reads an untyped float ig_sig_t directly and subscribes the active observer." },
    { "ig_sig_get_str",  "Signals", "signals", "Reads an untyped UTF-8 string ig_sig_t directly and subscribes the active observer." },
    { "ig_sig_get_ptr",  "Signals", "control-flow", "Reads an untyped pointer ig_sig_t directly and subscribes the active observer." },
    { "ig_sig_set_i32",  "Signals", "signals", "Writes a new int32 value to an untyped ig_sig_t with equality short-circuiting." },
    { "ig_sig_notify", "Signals", "control-flow", "Forces downstream observers of an in-place mutated pointer/list signal to re-run." },
    { "ig_tsig_bool", "Signals", "signals", "Creates a compile-time typed bool signal usable with ig_get() and ig_set()." },
    { "ig_tsig_i32",  "Signals", "signals", "Creates a compile-time typed int32 signal usable with ig_get() and ig_set()." },
    { "ig_tsig_f32",  "Signals", "signals", "Creates a compile-time typed float signal usable with ig_get() and ig_set()." },
    { "ig_tsig_str",  "Signals", "signals", "Creates a compile-time typed UTF-8 string signal usable with ig_get() and ig_set()." },
    { "ig_tsig_rgba", "Signals", "signals", "Creates a compile-time typed RGBA color signal usable with ig_get() and ig_set()." },
    { "ig_tmemo_i32", "Signals", "signals", "Creates a lazy, diamond-glitch-free typed derived int32 memo usable directly with ig_get()." },
    { "ig_tmemo_str", "Signals", "signals", "Creates a lazy, diamond-glitch-free typed derived string memo usable with ig_get() and .sig bindings." },
    { "ig_effect_create", "Signals", "signals", "Runs a side-effect immediately and re-runs it whenever any signal it read changes." },
    { "ig_bind_text",     "Signals", "signals", "Binds a string signal directly to a text node." },
    { "ig_bind_bg_color", "Signals", "signals", "Binds an RGBA signal to a node's background color (paint-only, 0 layout passes)." },
    { "ig_bind_opacity",  "Signals", "signals", "Binds a float signal to a node's opacity (paint-only, 0 layout passes)." },
    { "ig_bind_visible",  "Signals", "signals", "Binds a bool signal to toggle a node between visible and display:none." },
    { "ig_bind_accent",   "Signals", "signals", "Binds an RGBA signal to a node's scoped subtree accent override (alpha <= 0.001 clears override, 0 layout passes)." },
    { "ig_virtual_list_create", "Signals", "control-flow", "Creates an O(visible) virtualized list engine inside a scroll container for 100k+ rows." },

    /* ---- Layout ---- */
    { "ig_layout_stats_t", "Layout", "layout",
      "Deterministic layout instrumentation counters: pass count, recent node visits, total visits, and O(1) cache hits." },
    { "IG_BOX",    "Layout", "layout", "Generic container scope accepting full layout, style, scroll, responsive breakpoint, and ARIA specs." },
    { "IG_ROW",    "Layout", "layout", "Horizontal flex container with gap, alignment, wrap, and optional .stack_below_bp responsive stacking." },
    { "IG_COL",    "Layout", "layout", "Vertical flex container with gap, padding, fill, and breakpoint visibility rules." },
    { "IG_GRID",   "Layout", "layout", "CSS Grid container supporting px, rem, fr, minmax(), and repeat(auto-fit, ...) track strings." },
    { "IG_SCROLL", "Layout", "layout", "Smooth-scrolling viewport container with automatic pill scrollbar gutter reservation." },
    { "IG_SPACER", "Layout", "layout", "Flexible empty spacer node that expands to push sibling items apart inside a row or column." },
    { "IG_FROM_BP",  "Layout", "layout", "Declarative visibility rule: show node only when viewport breakpoint >= bp." },
    { "IG_UNTIL_BP", "Layout", "layout", "Declarative visibility rule: show node only when viewport breakpoint <= bp." },
    { "IG_BELOW_BP", "Layout", "layout", "Declarative stacking rule: flip a horizontal row into a vertical column when breakpoint < bp." },

    { "ig_rem",          "Layout", "layout", "Creates a length scaled by the active root font size (1rem = base_font_px * zoom)." },
    { "ig_px",           "Layout", "layout", "Creates a fixed logical pixel length (reserve for <= 6px hairlines and focus rings)." },
    { "ig_pct",          "Layout", "layout", "Creates a percentage length relative to the parent container's inner axis." },
    { "ig_fr",           "Layout", "layout", "Creates a CSS Grid fractional track length (e.g. 1fr, 2fr)." },
    { "ig_grow",         "Layout", "layout", "Creates a flexible length with the given flex-grow weight to fill remaining space." },
    { "ig_fit",          "Layout", "layout", "Creates a fit-content length shrinking tightly around child content." },
    { "ig_pad_rem",      "Layout", "layout", "Creates uniform rem padding on all four edges." },
    { "ig_pad_xy_rem",   "Layout", "layout", "Creates symmetric horizontal (x) and vertical (y) rem padding." },
    { "ig_pad_trbl_rem", "Layout", "layout", "Creates individual top, right, bottom, and left padding extents in rem." },
    { "ig_layout_solve", "Layout", "layout", "Solves only dirty subtrees for a window; returns false immediately when updates are paint-only." },
    { "ig_layout_stats", "Layout", "layout", "Reads layout pass count, node visits, and cache hit counters for verification and telemetry." },
    { "ig_node_on_layout",    "Layout", "layout", "Registers a scope-owned callback fired whenever a node's solved rectangle changes." },
    { "ig_grid_parse_tracks", "Layout", "layout", "Parses a CSS Grid track string like \"repeat(auto-fit, minmax(14rem, 1fr))\" into track descriptors." },
    { "ig_scroll_by_smooth",  "Layout", "layout", "Applies 144Hz critically-damped smooth scrolling with 0 layout passes." },

    /* ---- Components ---- */
    { "IG_MOUNT", "Components", "quick-start", "Enters a declarative builder scope binding child widgets under root inside on_mount()." },
    { "IG_INTO",  "Components", "components",  "Temporarily pushes an existing container node onto the builder stack to append children into it." },
    { "IG_CARD",  "Components", "components",  "Elevated tonal surface card with optional title, subtitle, badge, shadow elevation, and frosted blur." },
    { "IG_TEXT",  "Components", "text-engine", "Mounts a static UTF-8 text node with typographic role, semantic color token, wrapping, and selection." },
    { "IG_TEXT_BIND", "Components", "signals", "Mounts a text node bound directly to a string signal; set .fixed_box = true for 0-layout live counters." },
    { "IG_BUTTON",    "Components", "components", "Accessible tactile button supporting 6 variants, icons, reactive label/tone/disabled signals, and keyboard activation." },
    { "IG_ICON_BUTTON", "Components", "components", "Compact icon-only button requiring .a11y_label for WCAG 2.2 AA compliance." },
    { "IG_BADGE",     "Components", "components", "Compact semantic pill badge supporting static text or reactive .label_sig and .tone_sig." },
    { "IG_CHIP_FLOW", "Components", "components", "Wrapping filter chip strip bound to an active index signal." },
    { "IG_CHECKBOX",  "Components", "components", "Spring-animated checkbox bound to a bool signal with full keyboard Space/Enter support." },
    { "IG_TOGGLE_SWITCH", "Components", "components", "Tactile sliding toggle switch bound to a bool signal (paint-only spring motion)." },
    { "IG_RADIO_GROUP",   "Components", "components", "Roving-tabindex radio option group bound to an integer index signal." },
    { "IG_SLIDER",    "Components", "components", "Horizontal tactile slider with circular thumb, live value readout, keyboard stepping, and 0-layout drag." },
    { "IG_SLIDER_V",  "Components", "components", "Vertical tactile slider fader with Up/Down stepping bound to a float signal." },
    { "IG_TABS",      "Components", "components", "Horizontal tab bar with electric-cyan active underline and roving Left/Right keyboard focus." },
    { "IG_SEGMENTED", "Components", "components", "Compact pill segmented control with roving arrow navigation bound to an integer signal." },
    { "IG_SELECT",    "Components", "components", "Accessible dropdown select button with flip-clamped floating option menu and Escape dismissal." },
    { "IG_PROGRESS_BAR",  "Components", "components", "Paint-only horizontal progress bar driven by a [0..1] float signal (0 layout passes)." },
    { "IG_PROGRESS_RING", "Components", "components", "4x MSAA vector circular progress gauge driven by a [0..1] float signal." },
    { "IG_ACCORDION",     "Components", "components", "Collapsible section header mounting its body inside a scope-owned conditional branch." },
    { "IG_BREADCRUMBS",   "Components", "routing",    "Clickable hierarchical breadcrumb trail for nested views and docs navigation." },
    { "IG_NAV_MENU",      "Components", "routing",    "Responsive top navigation bar that collapses automatically into a hamburger drawer on narrow screens." },
    { "IG_SPLIT_PANE",    "Components", "components", "Draggable horizontal or vertical split pane bound to a float ratio signal (double-click resets)." },
    { "IG_KV_ROW",        "Components", "components", "Aligned key-value telemetry row with optional reactive value_sig and semantic tone." },
    { "IG_TABLE",         "Components", "components", "Spacious hairline-divided table with unit-aware column sorting and row selection." },
    { "IG_SPARKLINE",     "Components", "components", "Normalized-viewBox 4x MSAA vector sparkline chart updated via a paint-only version signal." },
    { "IG_VLIST",         "Components", "control-flow", "Ergonomic wrapper mounting an O(visible) 100k-row virtualized list with wheel and keyboard navigation." },
    { "IG_TREE",          "Components", "components", "Collapsible hierarchical tree view with keyboard expand/collapse and selection." },
    { "IG_DND_LIST",      "Components", "components", "Pointer drag-and-drop reorderable list with floating ghost preview." },
    { "IG_MODAL",         "Components", "components", "Frosted modal dialog with scrim, automatic Tab focus trap, focus restoration, and Escape dismissal." },
    { "IG_DRAWER",        "Components", "components", "Slide-in left or right frosted side drawer with Escape and scrim dismissal." },
    { "IG_POPOVER",       "Components", "components", "Flip-clamped anchored frosted popover with click-outside and Escape dismissal." },
    { "IG_ICON",          "Components", "rendering",  "Renders one of 65 built-in 24x24 crisp 4x MSAA vector icons scaled in rem." },
    { "IG_IMAGE",         "Components", "rendering",  "Mounts a retained image node referencing a registered GPU texture handle." },

    { "ig_win_toasts",    "Components", "components", "Lazily fetches the window's built-in toast notification manager (auto-cleaned on window destroy)." },
    { "ig_win_tooltips",  "Components", "components", "Lazily fetches the window's viewport-clamped hover tooltip manager (450 ms desktop hover delay)." },
    { "ig_win_palette",   "Components", "routing",    "Lazily fetches the window's built-in Ctrl+K fuzzy Command Palette." },
    { "ig_win_menu",      "Components", "components", "Lazily fetches the window's built-in cascading right-click context menu manager." },
    { "ig_win_hints",     "Components", "routing",    "Lazily fetches the window's built-in Ctrl+J Vimium-style keyboard jump hints overlay." },
    { "ig_win_inspector", "Components", "igni-cli",   "Lazily fetches the window's built-in Ctrl+Shift+I live Element Inspector." },
    { "ig_toast_push",    "Components", "components", "Pushes a transient notification toast with semantic tone and auto-dismiss duration." },
    { "ig_toast_push_keyed","Components","components","Pushes a deduplicated notification toast keyed by monotonic event_key so transient window remounts never replay old toasts." },
    { "ig_tooltip_attach","Components", "components", "Attaches a hover/focus tooltip to a target node (use only to add genuinely new info)." },
    { "ig_palette_add_cmd","Components","routing",    "Registers a searchable command or route entry in the window's Ctrl+K Command Palette." },
    { "ig_builder_parent","Components", "components", "Returns the currently active container node at the top of the IG_MOUNT builder stack." },

    /* ---- Text Engine ---- */
    { "ig_lang_t",       "Text", "text-engine", "Built-in syntax highlighting language ID: None, C11, JSON, or Shell." },
    { "IG_LANG_C11",     "Text", "text-engine", "Built-in ISO C11 syntax highlighter enum value for IG_CODE_EDITOR and IG_CODE_BLOCK." },
    { "IG_LANG_JSON",    "Text", "text-engine", "Built-in JSON syntax highlighter enum value for IG_CODE_EDITOR and IG_CODE_BLOCK." },
    { "IG_LANG_SH",      "Text", "text-engine", "Built-in POSIX shell syntax highlighter enum value for IG_SHELL_CMD and code blocks." },
    { "IG_TEXTFIELD",    "Text", "text-engine", "Single-line form input bidirectionally synced to a string signal with drag/word selection, clipboard, and IME." },
    { "IG_TEXTAREA",     "Text", "text-engine", "Soft-wrapping proportional multi-line text area backed by growable UTF-8 gap-buffer ig_doc_t with auto-grow rows and submit-on-enter." },
    { "IG_CODE_EDITOR",  "Text", "text-engine", "Virtualized multi-line gap-buffer code editor with line numbers, syntax highlighting, and coalesced Undo/Redo." },
    { "IG_CODE_BLOCK",   "Text", "text-engine", "Read-only syntax-highlighted code viewer with optional Copy button and confirmation toast." },
    { "IG_SHELL_CMD",    "Text", "text-engine", "Compact terminal command bar with Shell syntax highlighting and one-click copy." },
    { "IG_PROSE",        "Text", "text-engine", "Proportional prose with 88% optical inline backtick code chips, reserved pill insets, clickable Quick-Doc links, and per-span WCAG contrast checks." },

    { "ig_doc_create",      "Text", "text-engine", "Creates a growable UTF-8 gap-buffer document initialized with optional UTF-8 text." },
    { "ig_doc_destroy",     "Text", "text-engine", "Destroys a document handle, freeing its gap buffer, line index, and undo history." },
    { "ig_doc_get_text",    "Text", "text-engine", "Copies the full UTF-8 contents of an ig_doc_t into a growable ig_str_buf_t." },
    { "ig_doc_version_sig", "Text", "text-engine", "Returns an untyped i32 ig_sig_t incremented on every edit, cursor move, or selection change (read via ig_sig_get_i32())." },
    { "ig_doc_undo",        "Text", "text-engine", "Reverts the last coalesced edit group in the document's undo stack." },
    { "ig_doc_redo",        "Text", "text-engine", "Re-applies the last undone edit group." },
    { "ig_syntax_register_lang", "Text", "text-engine", "Registers a custom pure-C11 syntax highlighter callback by language name at runtime." },

    /* ---- Rendering, Themes & Shaders ---- */
    { "ig_theme_t",        "Rendering", "rendering", "Single source-of-truth base palette, font size, zoom, and radius registers." },
    { "ig_theme_preset_t", "Rendering", "rendering", "Built-in curated palette presets: Stonebreak Dark, Studio Indigo, Stonebreak Light, and Warm Paper." },
    { "IG_PRESET_STONEBREAK_DARK",  "Rendering", "rendering", "Default dark preset: Basalt Obsidian surfaces with Electric Cyan and Molten Amber accents." },
    { "IG_PRESET_STUDIO_INDIGO",    "Rendering", "rendering", "Optional dark studio graphite preset paired with crisp Indigo accents." },
    { "IG_PRESET_STONEBREAK_LIGHT", "Rendering", "rendering", "Default light preset: Cool Alabaster surfaces with Deep Cyan and Burnt Amber accents." },
    { "IG_PRESET_WARM_PAPER",       "Rendering", "rendering", "Optional editorial warm ivory paper preset with high-contrast terracotta ink." },
    { "ig_subpixel_policy_t", "Rendering", "rendering", "Text subpixel antialiasing policy: AUTO (per-monitor), GRAYSCALE (OLED), RGB, or BGR." },
    { "IG_SUBPIXEL_AUTO",     "Rendering", "rendering", "Default per-monitor subpixel policy: 3x linear-light LCD on opaque low-DPI RGB/BGR monitors, 0-LSB grayscale on OLED/HiDPI/transparent." },
    { "IG_SUBPIXEL_GRAYSCALE","Rendering", "rendering", "Spacing-locked 4-phase 8-bit grayscale glyphs (0 LSB chroma, OLED-ideal)." },
    { "IG_SUBPIXEL_RGB",      "Rendering", "rendering", "Force 3x horizontal RGB linear-light LCD subpixel rendering on opaque surfaces." },
    { "IG_SUBPIXEL_BGR",      "Rendering", "rendering", "Force 3x horizontal BGR linear-light LCD subpixel rendering on opaque surfaces." },
    { "ig_tokens_t",       "Rendering", "rendering", "Deterministically computed WCAG 2.2 AA+ semantic colors, 7-step type sizes, and spatial tokens." },
    { "ig_path_t",         "Rendering", "rendering", "Growable pure-C11 2D vector path builder supporting lines, quadratics, cubics, arcs, and shapes." },
    { "ig_shader_desc_t",  "Rendering", "rendering", "Cross-backend fragment shader bundle emitted by igni shader compile, supporting raw or transparently DEFLATE-compressed Vulkan SPIR-V, WebGPU WGSL, and WebGL2 payloads." },
    { "IG_SHADER_CANVAS",        "Rendering", "rendering", "Mounts a custom GPU fragment shader surface with a shared 512-byte uniform block and idle-gated animation." },
    { "IG_SHADER_CANVAS_IN",     "Rendering", "rendering", "Mounts a custom GPU fragment shader surface explicitly inside a given parent node." },
    { "IG_SHADER_PLAYGROUND",           "Rendering", "rendering", "Mounts a live GLSL 450 shader playground with syntax-highlighted editor, in-memory WGSL/WebGL2 transpiler, inline line:col diagnostics, and split/external canvas preview." },
    { "IG_SHADER_PLAYGROUND_IN",        "Rendering", "rendering", "Mounts a live GLSL 450 shader playground explicitly inside a given parent node." },
    { "IG_SHADER_PLAYGROUND_EDITOR",    "Rendering", "rendering", "Mounts an editor-only live GLSL 450 shader playground driving an external SHADER_CANVAS (dead-code-strips SPLIT_PANE in WASM)." },
    { "IG_SHADER_PLAYGROUND_EDITOR_IN", "Rendering", "rendering", "Mounts an editor-only live GLSL 450 shader playground explicitly inside a given parent node." },
    { "ig_shader_playground_t",  "Rendering", "rendering", "Configuration spec for Shader Playground (initial source, external canvas, editor-only drawer mode, split ratio)." },
    { "ig_shader_transpile_glsl","Rendering", "rendering", "Pure ISO C11 in-memory GLSL 450 parser, SH001..SH010 portability checker, and WGSL/WebGL2 transpiler." },
    { "ig_shader_transpile_result_free", "Rendering", "rendering", "Releases WGSL, WebGL2, and diagnostic buffers inside a shader transpile result." },
    { "ig_shader_register_glsl", "Rendering", "rendering", "Registers a single-source GLSL 450 shader, forwarding precompiled SPIR-V on native and transpiling glsl450_src to WGSL/WebGL2 on demand with name deduplication." },
    { "ig_shader_find",          "Rendering", "rendering", "Looks up an alive registered custom shader handle by its unique registry name." },

    { "ig_theme_toggle",       "Rendering", "rendering", "Atomically flips between Dark and Light themes between frames (0 layout passes, 0.0000% drift)." },
    { "ig_theme_apply_preset", "Rendering", "rendering", "Applies one of the 4 built-in theme presets atomically with 0 layout passes." },
    { "ig_theme_set_zoom",     "Rendering", "layout",    "Sets the runtime font zoom multiplier (e.g. 1.0x, 1.25x, 1.5x, 2.0x)." },
    { "ig_theme_set_reduced_motion", "Rendering", "wcag", "Enables or disables prefers-reduced-motion mode, snapping springs and pausing ambient shaders." },
    { "ig_theme_reduced_motion",     "Rendering", "wcag", "Returns true when prefers-reduced-motion is active so custom motion can snap cleanly." },
    { "ig_theme_set_subpixel_policy", "Rendering", "rendering", "Sets the runtime text subpixel policy (AUTO, GRAYSCALE, RGB, BGR) with 0 layout passes." },
    { "ig_theme_subpixel_policy",     "Rendering", "rendering", "Returns the active ig_subpixel_policy_t text subpixel rendering policy." },
    { "ig_theme_load_with",    "Rendering", "rendering", "Initializes theme defaults and optionally runs a pluggable host callback to import OS colors." },
    { "ig_ctx_tokens",         "Rendering", "rendering", "Returns the read-only active semantic ig_tokens_t table for the context." },
    { "ig_theme_signal",       "Rendering", "rendering", "Returns a reactive i32 revision signal bumped on every theme, preset, or font-scale change." },
    { "ig_breakpoint",         "Layout",    "layout",    "Classifies an available pixel width into XS, SM, MD, LG, or XL strictly in rem." },
    { "ig_rem_px",             "Layout",    "layout",    "Converts a rem value into logical pixels using the active token scale." },
    { "ig_wcag_contrast",      "Rendering", "wcag",      "Computes the exact linearized WCAG 2.2 contrast ratio [1..21] between two RGBA colors." },
    { "ig_wcag_on_color",      "Rendering", "wcag",      "Chooses high-contrast dark or light ink automatically for any solid fill color." },
    { "ig_ctx_gpu_tier",       "Rendering", "rendering", "Queries the active runtime GPU capability tier (SOFTWARE, LOW_POWER, or FULL)." },
    { "ig_shader_register",          "Rendering", "rendering", "Registers a custom fragment shader (deduplicated by name), inflating optional DEFLATE payloads transparently for the active GPU backend." },
    { "ig_shader_unregister",        "Rendering", "rendering", "Unregisters a custom fragment shader handle and releases its compiled backend payload." },
    { "ig_shader_is_alive",          "Rendering", "rendering", "Checks in O(1) whether a 32-bit custom shader handle is still registered and live." },
    { "ig_shader_get_desc",          "Rendering", "rendering", "Returns the active ig_shader_desc_t descriptor (with inflated backend payloads) for a live shader." },
    { "ig_shader_get_version",       "Rendering", "rendering", "Returns the monotonic revision counter incremented whenever a shader is registered or updated." },
    { "ig_shader_canvas_set_shader", "Rendering", "rendering", "Swaps the bound custom fragment shader on an existing shader canvas node (paint-only, 0 layout passes)." },
    { "ig_shader_canvas_set_params", "Rendering", "rendering", "Uploads up to 96 custom float uniforms to a shader canvas node (paint-only, 0 layout passes)." },
    { "ig_on_frame",                 "Rendering", "rendering", "Subscribes a scope-owned display-rate frame callback gated by active_sig (0% CPU when paused)." },
    { "ig_frame_sub_cancel",         "Rendering", "rendering", "Cancels an active ig_on_frame() display-rate frame subscription early before its owning scope disposes." },
    { "ig_shader_set_render_scale",  "Rendering", "rendering", "Sets the offscreen resolution scale [0.25..1.0] for custom shader canvases while keeping UI crisp at native DPI." },
    { "ig_shader_render_scale",      "Rendering", "rendering", "Returns the active offscreen render scale [0.25..1.0] applied to custom shader canvas passes." },
    { "ig_shader_set_dynamic_scale", "Rendering", "rendering", "Enables automatic Dynamic Resolution Scaling (DRS) for custom shaders to hold a target frame rate down to min_scale." },
    { "ig_spring_node",        "Rendering", "canvas-motion", "Starts or smoothly retargets a 144Hz physical spring on a node's paint-only property." },
    { "ig_render_plan_compile","Rendering", "backends",  "Compiles a window's retained scene graph into a flat backend-neutral GPU command plan." },

    /* ---- App, Events, Routing, Async, A11y & Backends ---- */
    { "ig_app_desc_t",  "App & Events", "quick-start", "Application descriptor passed to ig_app_run() specifying title, default size, on_mount, on_tick, and on_route." },
    { "ig_history_t",   "App & Events", "routing",     "64-entry reactive route history stack with can_back_sig and can_forward_sig signals." },
    { "ig_ev_t",        "App & Events", "components",  "Event payload delivered through Capture -> Target -> Bubble with coordinates, keys, modifiers, and stop_propagation." },
    { "ig_audit_report_t", "App & Events", "wcag",     "Report container collecting geometric overflow, overlap, hit-target, and WCAG contrast audit issues." },
    { "ig_backend_vtable_t", "App & Events", "backends", "Compact platform adapter function table decoupling pure C11 core from Linux Wayland+Vulkan and WebAssembly." },
    { "ig_workbench_module_t", "App & Events", "igni-cli", "Hot-reloadable .so module descriptor exported by views running inside igni workbench." },
    { "ig_workbench_entry_fn", "App & Events", "igni-cli", "Function pointer signature for the module entry exported by hot-reloadable .so views." },
    { "IG_WORKBENCH_EXPORT",   "App & Events", "igni-cli", "Marks ig_workbench_entry() with default ELF symbol visibility for igni workbench .so hot-reload." },
    { "ig_ab_spec_t",          "App & Events", "igni-cli", "Descriptor registering an ephemeral Workbench A/B review option group with route and target label." },
    { "ig_ab_register",        "App & Events", "igni-cli", "Registers an A/B review option group in igni workbench (zero-cost no-op in shipping builds)." },
    { "ig_ab_signal",          "App & Events", "igni-cli", "Returns the root-scope i32 signal tracking the selected option index for a Workbench A/B group." },
    { "ig_ab_get",             "App & Events", "igni-cli", "Reads the active option index for a Workbench A/B group, returning fallback_idx in shipping builds." },
    { "ig_ab_mark_node",       "App & Events", "igni-cli", "Marks a target scene node for Workbench A/B spotlight highlighting on the Original baseline." },
    { "ig_ab_is_enabled",      "App & Events", "igni-cli", "Returns true when running inside igni workbench with A/B Review Mode active." },
    { "IG_EV_NAV_BACK",        "App & Events", "routing",  "Navigation back event dispatched on Linux Alt+Left or Wayland mouse side Back button." },
    { "IG_EV_NAV_FORWARD",     "App & Events", "routing",  "Navigation forward event dispatched on Linux Alt+Right or Wayland mouse side Forward button." },

    { "ig_app_run",        "App & Events", "quick-start", "Unified cross-platform entry point wiring Wayland+Vulkan on Linux or WebGPU/WebGL2 in WebAssembly with zero #ifdefs." },
    { "ig_ctx_history_push",    "App & Events", "routing", "Pushes a route onto the context's built-in history stack for Alt+Left/Right and mouse side buttons." },
    { "ig_ctx_history_back",    "App & Events", "routing", "Steps backward in the context's built-in route history stack." },
    { "ig_ctx_history_forward", "App & Events", "routing", "Steps forward in the context's built-in route history stack." },
    { "ig_ctx_history_can_back_sig",    "App & Events", "routing", "Returns an untyped bool signal that is true whenever history can step backward." },
    { "ig_ctx_history_can_forward_sig", "App & Events", "routing", "Returns an untyped bool signal that is true whenever history can step forward." },
    { "ig_win_set_route",  "App & Events", "routing",     "Synchronizes the active route hash and window/document title across native desktop and browser." },
    { "ig_node_on",        "App & Events", "components",  "Registers a scope-owned Capture or Bubble event listener on a node (auto-cancelled on scope dispose)." },
    { "ig_input_touch_down",   "App & Events", "backends", "Forwards a raw OS or browser touch-start point into core touch tracking (tap/scroll/drag physics live once in pure C11 core)." },
    { "ig_input_touch_move",   "App & Events", "backends", "Forwards a raw OS or browser touch-move point into core touch slop, axis-locked drag scrolling, and rolling velocity tracking." },
    { "ig_input_touch_up",     "App & Events", "backends", "Completes a touch contact in core, dispatching tap click/focus or launching inertial fling momentum scroll." },
    { "ig_input_touch_cancel", "App & Events", "backends", "Cancels an active touch contact cleanly without synthesizing a click or leaving stuck scroll/press state." },
    { "ig_clipboard_set",  "App & Events", "text-engine", "Copies UTF-8 text to the OS clipboard on Wayland or browser clipboard in WebAssembly." },
    { "ig_focus_set",      "App & Events", "wcag",        "Moves keyboard focus to a focusable node and fires blur/focus events cleanly." },
    { "ig_timer_after",    "App & Events", "components",  "Schedules a scope-owned one-shot timer automatically cancelled when its scope disposes." },
    { "ig_timer_every",    "App & Events", "components",  "Schedules a scope-owned repeating timer automatically cancelled when its scope disposes." },
    { "ig_async_post",     "App & Events", "backends",    "Posts a background worker completion safely to the UI thread and wakes the sleeping event loop." },
    { "ig_a11y_set_role",  "App & Events", "wcag",        "Assigns a semantic accessibility role (heading, button, dialog, region, etc.) to a node." },
    { "ig_a11y_set_label", "App & Events", "wcag",        "Sets the accessible name read by screen readers, igni ctl locators, and WCAG audits." },
    { "ig_a11y_set_heading_level", "App & Events", "wcag","Sets the semantic heading level (1..6) checked by heading-order audits and browser ARIA." },
    { "ig_audit_window",   "App & Events", "wcag",        "Runs all 20 geometric overflow, overlap, hit-target, and WCAG 2.2 AA contrast checks on a live window." },
    { "ig_audit_write_json","App & Events","wcag",        "Serializes an audit report to RFC 8259 JSON for CI pipelines and AI agents (--audit-json)." },
    { "ig_trace_set_enabled","App & Events","igni-cli",   "Enables or disables the causal signal -> dirty -> layout -> render ring buffer (0 overhead when off)." },
    { "ig_trace_write_json","App & Events","igni-cli",    "Serializes captured causal trace events to JSON for --trace-json and Studio diagnostics." },

    /* ---- Opt-In Short Declarative Syntax (<igni/short.h>) ---- */
    { "MOUNT",            "Components",  "short-syntax", "Short alias for IG_MOUNT: enters a declarative builder scope binding children under root." },
    { "MOUNT_WIN",        "Components",  "short-syntax", "Mounts directly into a window root container via IG_MOUNT and ig_win_root." },
    { "INTO",             "Components",  "short-syntax", "Short alias for IG_INTO: temporarily pushes an existing container node onto the builder stack." },
    { "STATE",            "Signals",     "short-syntax", "Allocates zero-initialized scope-owned state of type T via ig_scope_calloc." },
    { "DIVIDER",          "Components",  "short-syntax", "Mounts a 1px full-width semantic hairline divider box; statement-safe in if/else." },
    { "SPACER",           "Layout",      "short-syntax", "Short alias for IG_SPACER: flexible empty spacer pushing siblings apart inside a row or column." },
    { "APP_MAIN",         "App & Events","short-syntax", "Generates main(argc, argv) wrapping ig_app_run with ig_app_desc_t designated initializers." },
    { "BOX",              "Layout",      "short-syntax", "Struct-free IG_BOX container scope wrapping ig_box_t; accepts 0 args or layout/style fields." },
    { "ROW",              "Layout",      "short-syntax", "Struct-free IG_ROW horizontal flex container wrapping ig_row_t; accepts 0 args or fields." },
    { "COL",              "Layout",      "short-syntax", "Struct-free IG_COL vertical flex container wrapping ig_col_t; accepts 0 args or fields." },
    { "GRID",             "Layout",      "short-syntax", "Struct-free IG_GRID CSS Grid container wrapping ig_grid_t with rem, fr, and auto-fit tracks." },
    { "SCROLL",           "Layout",      "short-syntax", "Struct-free IG_SCROLL smooth-scrolling viewport wrapping ig_scroll_t with automatic gutter reservation." },
    { "CARD",             "Components",  "short-syntax", "Struct-free IG_CARD elevated tonal surface card container wrapping ig_card_t." },
    { "ACCORDION",        "Components",  "short-syntax", "Struct-free IG_ACCORDION collapsible disclosure panel wrapping ig_accordion_t." },
    { "MODAL",            "Components",  "short-syntax", "Struct-free IG_MODAL frosted focus-trapped dialog wrapping ig_modal_t." },
    { "DRAWER",           "Components",  "short-syntax", "Struct-free IG_DRAWER frosted slide-in side drawer wrapping ig_drawer_t." },
    { "POPOVER",          "Components",  "short-syntax", "Struct-free IG_POPOVER flip-clamped anchored popover wrapping ig_popover_t." },
    { "TEXT",             "Components",  "short-syntax", "Struct-free IG_TEXT leaf text node wrapping ig_text_t; trailing options are optional." },
    { "TEXT_BIND",        "Components",  "short-syntax", "Struct-free IG_TEXT_BIND reactive text node wrapping ig_text_t; trailing options are optional." },
    { "PROSE",            "Text",        "short-syntax", "Struct-free IG_PROSE proportional prose wrapping ig_prose_t with 88% optical inline code chips." },
    { "ICON",             "Components",  "short-syntax", "Struct-free IG_ICON 4x MSAA vector icon wrapping ig_icon_spec_t; trailing options are optional." },
    { "IMAGE",            "Components",  "short-syntax", "Struct-free IG_IMAGE retained image node wrapping ig_image_spec_t; trailing options are optional." },
    { "BUTTON",           "Components",  "short-syntax", "Struct-free IG_BUTTON accessible tactile button wrapping ig_btn_t automatically." },
    { "ICON_BUTTON",      "Components",  "short-syntax", "Struct-free IG_ICON_BUTTON icon button wrapping ig_icon_btn_t (requires .a11y_label)." },
    { "BADGE",            "Components",  "short-syntax", "Struct-free IG_BADGE compact semantic pill badge wrapping ig_badge_t." },
    { "CHIP_FLOW",        "Components",  "short-syntax", "Struct-free IG_CHIP_FLOW wrapping filter chip strip wrapping ig_chip_flow_t." },
    { "CHECKBOX",         "Components",  "short-syntax", "Struct-free IG_CHECKBOX spring-animated checkbox wrapping ig_checkbox_t." },
    { "TOGGLE_SWITCH",    "Components",  "short-syntax", "Struct-free IG_TOGGLE_SWITCH spring-animated toggle switch wrapping ig_switch_t." },
    { "TOGGLE",           "Components",  "short-syntax", "Concise struct-free alias for IG_TOGGLE_SWITCH wrapping ig_switch_t." },
    { "RADIO_GROUP",      "Components",  "short-syntax", "Struct-free IG_RADIO_GROUP roving-tabindex radio option group wrapping ig_radio_group_t." },
    { "SLIDER",           "Components",  "short-syntax", "Struct-free IG_SLIDER paint-only tactile horizontal slider wrapping ig_slider_t." },
    { "SLIDER_V",         "Components",  "short-syntax", "Struct-free IG_SLIDER_V vertical tactile slider fader wrapping ig_slider_v_t." },
    { "TABS",             "Components",  "short-syntax", "Struct-free IG_TABS horizontal tab bar wrapping ig_tabs_t with roving arrow focus." },
    { "SEGMENTED",        "Components",  "short-syntax", "Struct-free IG_SEGMENTED compact pill segmented control wrapping ig_segmented_t." },
    { "SELECT",           "Components",  "short-syntax", "Struct-free IG_SELECT accessible dropdown select wrapping ig_select_t." },
    { "PROGRESS_BAR",     "Components",  "short-syntax", "Struct-free IG_PROGRESS_BAR paint-only horizontal progress bar wrapping ig_progress_t." },
    { "PROGRESS_RING",    "Components",  "short-syntax", "Struct-free IG_PROGRESS_RING 4x MSAA vector progress ring wrapping ig_progress_ring_t." },
    { "BREADCRUMBS",      "Components",  "short-syntax", "Struct-free IG_BREADCRUMBS clickable breadcrumb trail wrapping ig_breadcrumbs_t." },
    { "NAV_MENU",         "Components",  "short-syntax", "Struct-free IG_NAV_MENU responsive top navigation bar wrapping ig_nav_menu_spec_t." },
    { "TEXTFIELD",        "Text",        "short-syntax", "Struct-free IG_TEXTFIELD single-line UTF-8 gap-buffer input wrapping ig_textfield_t." },
    { "TEXTAREA",         "Text",        "short-syntax", "Struct-free IG_TEXTAREA soft-wrapping multi-line text area wrapping ig_textarea_t." },
    { "CODE_EDITOR",      "Text",        "short-syntax", "Struct-free IG_CODE_EDITOR virtualized syntax-highlighted editor wrapping ig_editor_t." },
    { "CODE_BLOCK",       "Text",        "short-syntax", "Struct-free IG_CODE_BLOCK copyable syntax-highlighted code viewer wrapping ig_code_block_t." },
    { "SHELL_CMD",        "Text",        "short-syntax", "Struct-free IG_SHELL_CMD copyable shell command strip wrapping ig_shell_cmd_t." },
    { "SPLIT_PANE",       "Components",  "short-syntax", "Struct-free IG_SPLIT_PANE draggable horizontal or vertical split pane wrapping ig_split_pane_t." },
    { "KV_ROW",           "Components",  "short-syntax", "Struct-free IG_KV_ROW aligned key-value telemetry row wrapping ig_kv_row_t." },
    { "TABLE",            "Components",  "short-syntax", "Struct-free IG_TABLE sortable hairline-divided table wrapping ig_table_t." },
    { "SPARKLINE",        "Components",  "short-syntax", "Struct-free IG_SPARKLINE 4x MSAA vector sparkline chart wrapping ig_sparkline_t." },
    { "SHADER_CANVAS",       "Rendering",   "short-syntax", "Struct-free IG_SHADER_CANVAS custom GPU fragment shader surface wrapping ig_shader_canvas_spec_t." },
    { "SHADER_CANVAS_IN",    "Rendering",   "short-syntax", "Struct-free IG_SHADER_CANVAS_IN mounting a custom shader canvas inside an explicit parent node." },
    { "SHADER_PLAYGROUND",           "Rendering",   "short-syntax", "Struct-free live GLSL 450 editor and shader preview component." },
    { "SHADER_PLAYGROUND_IN",        "Rendering",   "short-syntax", "Struct-free live shader playground mounted inside an explicit parent node." },
    { "SHADER_PLAYGROUND_EDITOR",    "Rendering",   "short-syntax", "Struct-free editor-only live GLSL 450 drawer (strips SPLIT_PANE in WASM)." },
    { "SHADER_PLAYGROUND_EDITOR_IN", "Rendering",   "short-syntax", "Struct-free editor-only shader playground mounted inside an explicit parent node." },
    { "VLIST",            "Components",  "short-syntax", "Struct-free IG_VLIST O(visible) 100k-row virtualized list wrapping ig_vlist_t." },
    { "TREE",             "Components",  "short-syntax", "Struct-free IG_TREE collapsible hierarchical tree view wrapping ig_tree_t." },
    { "DND_LIST",         "Components",  "short-syntax", "Struct-free IG_DND_LIST drag-and-drop reorderable list wrapping ig_dnd_list_t." },
    { "SHOW",             "Signals",     "short-syntax", "Short alias for IG_SHOW: scope-owned boolean conditional branch." },
    { "REACTIVE_SLOT",    "Signals",     "short-syntax", "Short alias for IG_REACTIVE_SLOT: disposes and remounts a compact slice when a signal changes." },
    { "SWITCH",           "Signals",     "short-syntax", "Short alias for IG_SWITCH: declarative multi-branch switcher paired with MATCH cases." },
    { "MATCH",            "Signals",     "short-syntax", "Short alias for IG_MATCH: declares a scope-owned branch inside a SWITCH block." },
    { "MATCH_DEFAULT",    "Signals",     "short-syntax", "Short alias for IG_MATCH_DEFAULT: fallback branch inside a SWITCH block." },
    { "FOR",              "Signals",     "short-syntax", "Short alias for IG_FOR: 64-bit keyed list reconciler." },
    { "BATCH",            "Signals",     "short-syntax", "Short alias for IG_BATCH: coalesces multiple signal writes into one topological flush." },
    { "UNTRACK",          "Signals",     "short-syntax", "Short alias for IG_UNTRACK: reads signals inside memos or effects without subscribing." },
    { "FROM_BP",          "Layout",      "short-syntax", "Short alias for IG_FROM_BP: show node only when viewport breakpoint >= bp." },
    { "UNTIL_BP",         "Layout",      "short-syntax", "Short alias for IG_UNTIL_BP: show node only when viewport breakpoint <= bp." },
    { "BELOW_BP",         "Layout",      "short-syntax", "Short alias for IG_BELOW_BP: stack a horizontal row into a column when breakpoint < bp." },
    { "rem",              "Layout",      "short-syntax", "Function-like alias for ig_rem: scales with root font size; never collides with local variables." },
    { "px",               "Layout",      "short-syntax", "Function-like alias for ig_px: fixed logical pixels (reserve for <= 6px hairlines)." },
    { "pct",              "Layout",      "short-syntax", "Function-like alias for ig_pct: percentage extent relative to parent container inner axis." },
    { "fr",               "Layout",      "short-syntax", "Function-like alias for ig_fr: CSS Grid fractional track length." },
    { "grow",             "Layout",      "short-syntax", "Function-like alias for ig_grow: flexible length filling remaining space with weight w." },
    { "fit",              "Layout",      "short-syntax", "Function-like alias for ig_fit: fit-content length shrinking tightly around child content." },
    { "pad_rem",          "Layout",      "short-syntax", "Function-like alias for ig_pad_rem: uniform rem padding on all four edges." },
    { "pad_xy_rem",       "Layout",      "short-syntax", "Function-like alias for ig_pad_xy_rem: symmetric horizontal (x) and vertical (y) rem padding." },
    { "pad_trbl_rem",     "Layout",      "short-syntax", "Function-like alias for ig_pad_trbl_rem: per-edge top, right, bottom, and left padding in rem." },

    /* ---- Declarative Router & Lazy WASM Code-Splitting ---- */
    { "IG_ROUTER",                "Components",   "routing", "Mounts a declarative route outlet supporting :param matching, #anchor scrolling, Hash/History URLs, unified Back/Forward history, and lazy WASM chunks." },
    { "ROUTER",                   "Components",   "routing", "Short struct-free alias for IG_ROUTER in <igni/short.h>: wraps designated initializers into ig_router_t." },
    { "ig_route_mode_t",          "App & Events", "routing", "URL synchronization mode: IG_ROUTE_HASH (#/docs/layout for static hosts) or IG_ROUTE_HISTORY (/docs/layout via HTML5 pushState)." },
    { "ig_route_t",               "App & Events", "routing", "Single route table entry mapping a path pattern (with optional :param segments) to a title, mount function, and optional lazy WASM chunk." },
    { "ig_router_t",              "App & Events", "routing", "Declarative router specification with route table, Hash/History mode, initial path, fallback view, loading view, and on_change hook." },
    { "ig_router",                "App & Events", "routing", "Mounts an IG_ROUTER outlet inside parent, wiring unified history, scroll restoration, and native/browser navigation." },
    { "ig_router_go",             "App & Events", "routing", "Navigates to path (with optional #anchor suffix), pushes history, syncs the browser URL and title, and mounts the matched route." },
    { "ig_router_replace",        "App & Events", "routing", "Replaces the current route and history entry without adding a new Back step (uses history.replaceState on web)." },
    { "ig_router_back",           "App & Events", "routing", "Steps backward in the unified router history stack and restores the previous route's scroll offset." },
    { "ig_router_forward",        "App & Events", "routing", "Steps forward in the unified router history stack and restores the route's saved scroll offset." },
    { "ig_router_can_back",       "App & Events", "routing", "Returns true if the router history cursor can step backward." },
    { "ig_router_can_forward",    "App & Events", "routing", "Returns true if the router history cursor can step forward." },
    { "ig_router_path",           "App & Events", "routing", "Returns the current normalized route path (e.g. \"/docs/routing\")." },
    { "ig_router_anchor",         "App & Events", "routing", "Returns the active URL fragment anchor without leading '#' (e.g. \"grid\" for \"/docs/layout#grid\")." },
    { "ig_router_param",          "App & Events", "routing", "Returns the matched :param value from the active route (e.g. ig_router_param(ctx, \"slug\")), or NULL if absent." },
    { "ig_router_path_signal",    "Signals",      "routing", "Returns the reactive string signal holding the active normalized route path." },
    { "ig_router_set_title",      "App & Events", "routing", "Updates the active route's window title and browser document.title dynamically." },
    { "ig_router_set_anchor",     "App & Events", "routing", "Registers a named section anchor node inside the active route scope for automatic #anchor scrolling." },
    { "ig_router_scroll_to_anchor","App & Events","routing", "Scrolls the enclosing scroll container smoothly to a registered named section anchor." },
    { "ig_router_prefetch",       "App & Events", "routing", "Prefetches and compiles a route's lazy WASM chunk in the background on web (instant no-op on native desktop)." },
    { "ig_router_wire_prefetch",  "App & Events", "routing", "Attaches hover and keyboard-focus listeners to any node to prefetch a target route's WASM chunk before click." },
    { "ig_router_handle_external","App & Events", "routing", "Applies an external route change from browser popstate/hashchange, CLI --route, or Workbench hot-reload." },

    /* ---- v0.4.0 Components, DataGrid, Async Resource, Temporal, GPU Images & OS Plumbing ---- */
    { "IG_DATA_GRID",       "Components",   "components",   "Mounts an O(visible) 100k-row virtualized DataGrid with sticky sortable headers, drag/keyboard column resizing, and cell ellipsis tooltips." },
    { "DATA_GRID",          "Components",   "short-syntax", "Struct-free IG_DATA_GRID virtualized data grid wrapping ig_data_grid_spec_t." },
    { "ig_data_grid_t",     "Components",   "components",   "Opaque runtime handle for a virtualized IG_DATA_GRID exposing selection, sort column, and header/row node queries." },
    { "ig_data_grid_cell_set_text", "Components", "components", "Updates a virtualized DataGrid row cell's UTF-8 string cleanly inside its row renderer." },
    { "ig_data_grid_selected_sig",  "Signals",    "components", "Returns the reactive i32 signal holding the selected row index (-1 when none) of a DataGrid." },
    { "ig_data_grid_sort_col_sig",  "Signals",    "components", "Returns the reactive i32 signal holding the active sort column index (-1 when unsorted) of a DataGrid." },
    { "ig_data_grid_sort_asc_sig",  "Signals",    "components", "Returns the reactive bool signal indicating whether the active DataGrid sort direction is ascending." },

    { "ig_resource_t",          "Signals",  "signals",      "Scope-owned async data resource primitive with stale-while-revalidate caching, cancellation, and reactive state signals." },
    { "ig_resource_create",     "Signals",  "signals",      "Creates a scope-owned async ig_resource_t driven by a reactive key signal and loader callback." },
    { "ig_resource_state_sig",  "Signals",  "signals",      "Returns the reactive i32 ig_res_state_t signal (IDLE, LOADING, REFRESHING, READY, ERROR)." },
    { "ig_resource_loading_sig","Signals",  "signals",      "Returns the reactive bool signal that is true while a resource is LOADING or REFRESHING." },
    { "ig_resource_error_sig",  "Signals",  "signals",      "Returns the reactive string signal holding the latest error message (empty when healthy)." },
    { "ig_resource_version_sig","Signals",  "signals",      "Returns the reactive i32 signal incremented whenever a resource resolves, rejects, or mutates." },

    { "IG_SKELETON",        "Components",   "components",   "Mounts a paint-only loading placeholder (text/rect/circle) that hides from screen readers when decorative and freezes under reduced motion." },
    { "SKELETON",           "Components",   "short-syntax", "Struct-free IG_SKELETON loading placeholder wrapping ig_skeleton_t." },
    { "IG_SPINNER",         "Components",   "components",   "Mounts a 4x MSAA vector arc spinner with polite STATUS live-region semantics and reduced-motion freeze." },
    { "SPINNER",            "Components",   "short-syntax", "Struct-free IG_SPINNER loading indicator wrapping ig_spinner_t." },
    { "IG_ALERT",           "Components",   "components",   "Mounts an inline semantic alert banner (polite STATUS for Info/Success, assertive ALERT for Warning/Error) with optional dismiss." },
    { "ALERT",              "Components",   "short-syntax", "Struct-free IG_ALERT semantic status banner wrapping ig_alert_t." },
    { "IG_EMPTY_STATE",     "Components",   "components",   "Mounts a centered zero-data guidance panel with icon medallion, description, and primary/secondary actions." },
    { "EMPTY_STATE",        "Components",   "short-syntax", "Struct-free IG_EMPTY_STATE zero-data panel wrapping ig_empty_state_t." },

    { "IG_FORM_FIELD",      "Components",   "components",   "Wraps an input control with a bound label, required badge, helper copy, and icon-backed ALERT validation error (WCAG 3.3.1-3.3.3)." },
    { "FORM_FIELD",         "Components",   "short-syntax", "Struct-free IG_FORM_FIELD accessible form wrapper wrapping ig_form_field_t." },
    { "IG_COMBOBOX",        "Components",   "components",   "Mounts a filterable single/multi-select autocomplete with removable chips, portal-contained dropdown, arrow navigation, and Esc focus restore." },
    { "COMBOBOX",           "Components",   "short-syntax", "Struct-free IG_COMBOBOX autocomplete wrapping ig_combobox_t." },
    { "IG_NUMBER_INPUT",    "Components",   "components",   "Mounts a numeric input with >=24x24px +/- stepper buttons, Up/Down stepping, optional unit badge, and drag-to-scrub (WCAG 2.5.7)." },
    { "NUMBER_INPUT",       "Components",   "short-syntax", "Struct-free IG_NUMBER_INPUT numeric stepper wrapping ig_number_input_t." },
    { "IG_DATE_PICKER",     "Components",   "components",   "Mounts a pure-C11 civil-calendar date/time picker with >=24x24px day targets, non-color-only today/selected rings, and Esc focus restore." },
    { "DATE_PICKER",        "Components",   "short-syntax", "Struct-free IG_DATE_PICKER calendar picker wrapping ig_date_picker_t." },
    { "IG_MENU_BAR",        "Components",   "components",   "Mounts a desktop horizontal menu bar (File/Edit/View) with hover-scrub switching, shortcut hints, checkable items, and portal containment." },
    { "MENU_BAR",           "Components",   "short-syntax", "Struct-free IG_MENU_BAR desktop menu bar wrapping ig_menubar_t." },
    { "IG_COLOR_PICKER",    "Components",   "components",   "Mounts an HSV/Hex/Alpha color picker with dual-ring >=3:1 high-contrast thumbs, keyboard sliders, swatches, and portal clamping." },
    { "COLOR_PICKER",       "Components",   "short-syntax", "Struct-free IG_COLOR_PICKER HSV/Hex color picker wrapping ig_color_picker_t." },
    { "IG_AVATAR",          "Components",   "components",   "Mounts a circular user avatar supporting GPU images, deterministic initials, icon fallback, status dot, and WCAG 1.1.1 alt/decorative flags." },
    { "AVATAR",             "Components",   "short-syntax", "Struct-free IG_AVATAR circular avatar wrapping ig_avatar_t." },
    { "IG_CHART",           "Components",   "components",   "Mounts a 4x MSAA multi-series Line, Area, Bar, or Pie chart with WCAG >=3:1 auto-adapted series colors, interactive legend, and hover/keyboard readouts." },
    { "CHART",              "Components",   "short-syntax", "Struct-free IG_CHART multi-series vector chart wrapping ig_chart_t." },

    { "ig_date_from_epoch_days", "Core & Scene", "architecture", "Converts signed civil days since 1970-01-01 into a proleptic Gregorian ig_plain_date_t using exact Howard Hinnant arithmetic." },
    { "ig_date_add_days",        "Core & Scene", "architecture", "Adds a signed day delta to an ig_plain_date_t cleanly across leap years and century boundaries." },
    { "ig_date_add_months",      "Core & Scene", "architecture", "Adds a signed month delta to an ig_plain_date_t, clamping end-of-month days deterministically." },
    { "ig_date_format_iso",      "Core & Scene", "architecture", "Formats an ig_plain_date_t into an ISO 8601 YYYY-MM-DD UTF-8 string." },
    { "ig_date_parse_iso",       "Core & Scene", "architecture", "Parses a strict ISO 8601 YYYY-MM-DD string into a validated ig_plain_date_t." },
    { "ig_temporal_today",       "Core & Scene", "architecture", "Returns today's civil ig_plain_date_t via the pluggable host clock (or deterministic test clock)." },
    { "ig_temporal_now",         "Core & Scene", "architecture", "Returns the current local ig_plain_datetime_t via the pluggable host clock." },

    { "ig_image_t",              "Rendering",    "rendering",    "32-bit generational handle to an uploaded GPU RGBA8 or external zero-copy texture." },
    { "ig_image_create_rgba8",   "Rendering",    "rendering",    "Uploads raw RGBA8 pixels into a GPU texture with optional mipmaps, sRGB/linear, and clamp/repeat flags." },
    { "ig_image_update_rgba8",   "Rendering",    "rendering",    "Updates a live GPU texture's RGBA8 pixel contents in place without recreating the handle." },
    { "ig_image_destroy",        "Rendering",    "rendering",    "Schedules a GPU texture handle for safe deferred destruction and invalidates its generation." },
    { "ig_image_own_in_scope",   "Rendering",    "rendering",    "Attaches automatic ig_image_destroy() cleanup to the currently active reactive ig_scope_t." },
    { "ig_image_compute_fit",    "Rendering",    "rendering",    "Computes exact destination rectangle and UV crop for contain, cover, or fill image aspect-ratio fitting." },
    { "ig_shader_canvas_set_image", "Rendering", "rendering",    "Binds an uploaded ig_image_t GPU texture to a custom IG_SHADER_CANVAS sampler slot." },

    { "ig_os_capabilities",      "App & Events", "backends",     "Returns a bitmask of IG_OS_CAP_* desktop/web capabilities supported by the active platform backend." },
    { "ig_os_file_open",         "App & Events", "backends",     "Opens a native XDG Portal or browser file-open dialog and delivers selected paths asynchronously." },
    { "ig_os_file_save",         "App & Events", "backends",     "Opens a native XDG Portal or browser file-save dialog and invokes the completion callback." },
    { "ig_os_on_file_drop",      "App & Events", "backends",     "Registers a scope-owned drag-and-drop file listener on a retained scene node." },
    { "ig_os_notify",            "App & Events", "backends",     "Dispatches a native desktop or browser OS notification when supported by the active backend." },
    { "ig_os_open_url",          "App & Events", "backends",     "Opens a validated http:// or https:// URL safely in the user's default browser." },
    { "ig_prefs_open",           "App & Events", "backends",     "Opens a scoped key-value preference store persisted under XDG config (Linux) or localStorage (Web)." },
    { "ig_prefs_flush",          "App & Events", "backends",     "Flushes dirty ig_prefs_t keys atomically to disk or browser storage." },
    { "ig_prefs_close",          "App & Events", "backends",     "Flushes and closes an ig_prefs_t handle, releasing its in-memory table." },

    /* ---- AI & Agent (ig_agent.h) ---- */
    { "ig_agent_t",              "AI & Agent",   "components",   "Opaque scope-owned OpenAI-compatible streaming agent and multi-step tool-call controller." },
    { "ig_agent_turn_role_t",    "AI & Agent",   "components",   "Conversation turn role enum: IG_AGENT_USER, IG_AGENT_ASSISTANT, or IG_AGENT_SYSTEM." },
    { "ig_agent_step_state_t",   "AI & Agent",   "components",   "Tool-step execution state enum: ACTIVE, DONE, WARN, or ERROR." },
    { "ig_agent_tool_t",         "AI & Agent",   "components",   "Tool definition pairing name, description, JSON Schema parameters, and pure-C11 execute callback." },
    { "ig_agent_desc_t",         "AI & Agent",   "components",   "Agent configuration descriptor specifying system prompt, endpoint, model, tools, and transport callbacks." },
    { "ig_agent_turn_info_t",    "AI & Agent",   "components",   "Read-only snapshot of a conversation turn's role, reactive text_sig, text, and tool-step count." },
    { "ig_agent_step_info_t",    "AI & Agent",   "components",   "Read-only snapshot of a tool step's reactive state, label, metric, code, expanded, and streaming signals." },
    { "ig_tool_step_t",          "AI & Agent",   "components",   "Configuration struct for IG_TOOL_STEP (status icon, label, metric, and collapsible code drawer)." },
    { "ig_chat_thread_t",        "AI & Agent",   "components",   "Configuration struct for IG_CHAT_THREAD (pin-to-bottom scroll, empty-state chips, and tool timelines)." },
    { "ig_chat_composer_t",      "AI & Agent",   "components",   "Configuration struct for IG_CHAT_COMPOSER (auto-growing prompt editor, Send/Stop button, tok/s, slots)." },

    { "ig_agent_create",         "AI & Agent",   "components",   "Creates a scope-owned ig_agent_t instance that cancels in-flight requests and frees memory on scope disposal." },
    { "ig_agent_reset",          "AI & Agent",   "components",   "Cancels any active stream and clears all conversation history, turns, and tool steps." },
    { "ig_agent_set_endpoint",   "AI & Agent",   "components",   "Updates the target OpenAI-compatible completion endpoint URL on an existing agent." },
    { "ig_agent_set_model",      "AI & Agent",   "components",   "Updates the model identifier included in serialized completion request bodies." },
    { "ig_agent_set_system_prompt","AI & Agent", "components",   "Updates the agent's system prompt and synchronizes the leading system message in history." },
    { "ig_agent_endpoint",       "AI & Agent",   "components",   "Returns the agent's current endpoint URL string." },
    { "ig_agent_model",          "AI & Agent",   "components",   "Returns the agent's current model identifier string." },
    { "ig_agent_send",           "AI & Agent",   "components",   "Appends user and assistant turns, serializes the OpenAI JSON request body, and invokes send_request." },
    { "ig_agent_cancel",         "AI & Agent",   "components",   "Increments the monotonic request token, invokes cancel_request, and marks the agent idle cleanly." },
    { "ig_agent_feed_sse",       "AI & Agent",   "components",   "Feeds arbitrary 1-byte..64KB SSE, NDJSON, or JSON slices while suppressing mid-stream tool envelopes." },
    { "ig_agent_feed_eof",       "AI & Agent",   "components",   "Signals end-of-stream for req_token, dispatching extracted tool calls or completing the turn." },
    { "ig_agent_feed_error",     "AI & Agent",   "components",   "Reports a transport failure for req_token, rolling back uncommitted turn state and firing on_error." },
    { "ig_agent_tool_finish",    "AI & Agent",   "components",   "Completes a synchronous or asynchronous tool call, appends role:\"tool\" JSON, and resumes the loop." },
    { "ig_agent_append_turn",    "AI & Agent",   "components",   "Programmatically appends a user, assistant, or system turn to the agent's reactive timeline." },
    { "ig_agent_set_turn_text",  "AI & Agent",   "components",   "Replaces a turn's text buffer and updates its reactive text signal in place." },
    { "ig_agent_add_step",       "AI & Agent",   "components",   "Appends a reactive IG_TOOL_STEP row with optional collapsible code drawer to an assistant turn." },
    { "ig_agent_update_step",    "AI & Agent",   "components",   "Updates an existing tool step's reactive state, label, and right-aligned metric inside a single batch." },
    { "ig_agent_set_step_code",  "AI & Agent",   "components",   "Updates a tool step's code drawer payload and disclosure state (upgrading passive rows cleanly)." },
    { "ig_agent_set_step_streaming","AI & Agent","components",   "Toggles a tool step's code drawer between live pin-to-bottom streaming text and syntax-highlighted IG_CODE_BLOCK." },
    { "ig_agent_pop_step",       "AI & Agent",   "components",   "Removes a step row (such as a temporary placeholder status step) from an assistant turn." },
    { "ig_agent_collapse_all_steps","AI & Agent","components",   "Collapses all open tool-step code drawers across the conversation inside one signal batch." },
    { "ig_agent_json_get_str",   "AI & Agent",   "components",   "Extracts and unescapes a JSON string value by key into a growable ig_str_buf_t (pure ISO C11)." },
    { "ig_agent_json_get_i32",   "AI & Agent",   "components",   "Extracts a signed 32-bit integer value by key from a JSON object string (pure ISO C11)." },
    { "ig_agent_json_append_escaped","AI & Agent","components",  "Appends an RFC 8259 quoted and escaped JSON string literal onto an ig_str_buf_t." },
    { "ig_agent_busy_sig",       "AI & Agent",   "components",   "Returns the reactive bool signal that is true while a request or tool round-trip is active." },
    { "ig_agent_status_sig",     "AI & Agent",   "components",   "Returns the reactive string signal describing the agent's latest status line." },
    { "ig_agent_tok_rate_sig",   "AI & Agent",   "components",   "Returns the reactive string signal holding the live streaming throughput readout (e.g. tok/s)." },
    { "ig_agent_turns_rev_sig",  "AI & Agent",   "components",   "Returns the reactive int32 revision signal bumped when turns or steps are appended or removed." },
    { "ig_agent_turn_count",     "AI & Agent",   "components",   "Returns the current number of turns stored in the agent's UI timeline." },
    { "ig_agent_active_token",   "AI & Agent",   "components",   "Returns the monotonic uint64 request generation token used to discard stale stream callbacks." },
    { "ig_agent_turn_info",      "AI & Agent",   "components",   "Populates ig_agent_turn_info_t with role, reactive text_sig, text pointer, and step_count." },
    { "ig_agent_step_info",      "AI & Agent",   "components",   "Populates ig_agent_step_info_t with reactive signals and code drawer metadata for a tool step." },
    { "ig_build_tool_step",      "AI & Agent",   "components",   "Builds a stepped tonal IG_TOOL_STEP row with reactive status icon, metric, and optional code drawer." },
    { "ig_build_chat_thread",    "AI & Agent",   "components",   "Builds a zero-flicker pin-to-bottom IG_CHAT_THREAD bound to an ig_agent_t." },
    { "ig_build_chat_composer",  "AI & Agent",   "components",   "Builds a fixed-height IG_CHAT_COMPOSER with soft-wrapping prompt input, Send/Stop, and tok/s readout." },
    { "IG_TOOL_STEP",            "AI & Agent",   "components",   "Mounts a stepped tonal tool execution row with status icons, metrics, and optional collapsible code drawer." },
    { "IG_CHAT_THREAD",          "AI & Agent",   "components",   "Mounts a zero-flicker pin-to-bottom conversation thread with streaming prose, prompt chips, and tool steps." },
    { "IG_CHAT_COMPOSER",        "AI & Agent",   "components",   "Mounts a fixed-height prompt composer with Send/Stop toggle, paint-only tok/s readout, and accessory slots." },
    { "TOOL_STEP",               "AI & Agent",   "short-syntax", "Struct-free IG_TOOL_STEP tool execution row wrapping ig_tool_step_t." },
    { "CHAT_THREAD",             "AI & Agent",   "short-syntax", "Struct-free IG_CHAT_THREAD conversation viewport wrapping ig_chat_thread_t." },
    { "CHAT_COMPOSER",           "AI & Agent",   "short-syntax", "Struct-free IG_CHAT_COMPOSER prompt footer wrapping ig_chat_composer_t." },

    /* ---- v0.5.0 M1: Declarative Layout, Motion, Keymaps, Formatted/Persistent Signals & Collections ---- */
    { "IG_TEXT_SIG",             "Components",   "signals",      "Ergonomic alias for IG_TEXT_BIND mounting a text node bound directly to a string signal." },
    { "TEXT_SIG",                "Components",   "short-syntax", "Struct-free IG_TEXT_SIG reactive text node wrapping ig_text_t; trailing options are optional." },
    { "ig_pos_mode_t",           "Layout",       "layout",       "Container positioning mode: IG_POS_RELATIVE, IG_POS_ABSOLUTE, IG_POS_ANCHORED, or IG_POS_STICKY." },
    { "IG_POS_RELATIVE",         "Layout",       "layout",       "Default normal-flow container positioning mode inside Flexbox and CSS Grid." },
    { "IG_POS_ABSOLUTE",         "Layout",       "layout",       "Out-of-flow positioning anchored to the nearest positioned ancestor using .inset." },
    { "IG_POS_STICKY",           "Layout",       "layout",       "Sticky scroll header positioning resolved during render-plan compilation with 0 extra layout passes." },
    { "ig_edges_t",              "Layout",       "layout",       "Four-edge CSS length struct (top, right, bottom, left) used for .pad, .margin, and .inset." },

    { "ig_ease_t",               "Rendering",    "canvas-motion","Easing curve enum for timed transitions and FLIP layout glides (LINEAR, OUT_CUBIC, IN_OUT_CUBIC, OUT_EXPO)." },
    { "ig_spring_cfg_t",         "Rendering",    "canvas-motion","Physical spring parameters (stiffness, damping, mass, settle epsilon) for 144 Hz paint-only motion." },
    { "ig_spring_snappy",        "Rendering",    "canvas-motion","Returns a crisp high-stiffness spring preset suited for toggles, tabs, and tactile micro-interactions." },
    { "ig_spring_gentle",        "Rendering",    "canvas-motion","Returns a softer damped spring preset suited for drawers, modals, and smooth panels." },
    { "ig_transition_node",      "Rendering",    "canvas-motion","Starts or retargets an eased timed transition on a node's paint-only float property (0 layout passes)." },
    { "ig_transition_bg_color",  "Rendering",    "canvas-motion","Smoothly transitions a node's background color in linear light with 0 layout passes." },
    { "ig_anim_flip_record",     "Rendering",    "canvas-motion","Snapshots child layout rectangles under parent before a keyed reorder or insertion for FLIP gliding." },
    { "ig_anim_flip_play",       "Rendering",    "canvas-motion","Glides moved children from recorded First rects to Last rects via GPU affine transforms (0 layout passes)." },
    { "ig_set_calm_motion",      "Rendering",    "canvas-motion","Enables or disables reduced-motion mode, snapping all springs and FLIP transitions cleanly in 0 ms." },
    { "ig_calm_motion",          "Rendering",    "canvas-motion","Returns true when reduced-motion mode is active." },

    { "ig_keymap_t",             "App & Events", "components",   "Opaque scope-owned keyboard shortcut and command registry projecting chords to hotkeys, tooltips, menus, and palette." },
    { "ig_cmd_spec_t",           "App & Events", "components",   "Command descriptor declaring non-zero ID, category, label, portable chord string, icon, and on_exec callback once." },
    { "ig_cmd_exec_fn",          "App & Events", "components",   "Callback invoked when a registered keymap command executes via hotkey, menu item, palette, or API." },
    { "ig_keymap_create",        "App & Events", "components",   "Creates a scope-owned ig_keymap_t bound to a window (auto-disposed when the active scope unmounts)." },
    { "ig_win_keymap",           "App & Events", "components",   "Lazily fetches the window's shared scoped keymap service (auto-disposed when the window closes)." },
    { "ig_keymap_add",           "App & Events", "components",   "Registers or replaces a command by non-zero ID inside a keymap (strings copied internally)." },
    { "ig_keymap_remove",        "App & Events", "components",   "Removes a registered command by ID from a keymap." },
    { "ig_keymap_clear",         "App & Events", "components",   "Removes all commands registered inside a keymap." },
    { "ig_keymap_count",         "App & Events", "components",   "Returns the number of commands currently registered in a keymap." },
    { "ig_keymap_exec",          "App & Events", "components",   "Executes a registered keymap command programmatically if present and enabled." },
    { "ig_keymap_parse_chord",   "App & Events", "components",   "Parses a portable chord string (e.g. \"Ctrl+Shift+P\", \"Alt+Up\", \"F2\") into key code and modifier mask." },
    { "ig_keymap_sync_palette",  "App & Events", "components",   "Projects all registered keymap commands and chords into the window's Ctrl+K Command Palette." },
    { "ig_keymap_format_tooltip","App & Events", "components",   "Formats a command's label and active chord (e.g. \"Save Document (Ctrl+S)\") into an output tooltip buffer." },
    { "ig_keymap_build_menu",    "App & Events", "components",   "Builds ig_menu_item_t entries (with shortcuts, icons, and disabled states) directly from keymap command IDs." },

    { "ig_sig_fmt",              "Signals",      "signals",      "Stack-first printf-style formatter writing directly into an untyped string signal with equality short-circuiting." },
    { "ig_sig_vfmt",             "Signals",      "signals",      "va_list variant of ig_sig_fmt() formatting straight into an untyped string signal." },
    { "ig_tsig_fmt",             "Signals",      "signals",      "Type-safe printf-style formatter writing directly into an ig_sig_str_t with 0 propagation when unchanged." },
    { "ig_fmt_sig",              "Signals",      "signals",      "Creates a derived string memo formatting an int32 or float source signal with a printf format string." },
    { "ig_psig_bool",            "Signals",      "backends",     "Creates a 1-line bidirectional persistent bool signal backed by ig_prefs_t (XDG config or localStorage)." },
    { "ig_psig_i32",             "Signals",      "backends",     "Creates a 1-line bidirectional persistent int32 signal backed by ig_prefs_t (flushes only on real changes)." },
    { "ig_psig_f32",             "Signals",      "backends",     "Creates a 1-line bidirectional persistent float signal backed by ig_prefs_t." },
    { "ig_psig_str",             "Signals",      "backends",     "Creates a 1-line bidirectional persistent UTF-8 string signal backed by ig_prefs_t." },

    { "ig_for_slice_t",          "Signals",      "control-flow", "Declarative spec for IG_FOR_SLICE keyed reconciliation over a dynamic C struct array." },
    { "ig_for_slice",            "Signals",      "control-flow", "Mounts a 64-bit keyed struct-slice list reconciler that preserves sibling scopes across insert, remove, and reorder." },
    { "ig_for_slice_get",        "Signals",      "control-flow", "Resolves the live element pointer inside an IG_FOR_SLICE row callback or memo safely across reallocs." },
    { "IG_FOR_SLICE",            "Signals",      "control-flow", "Declarative macro mounting an ig_for_slice_t keyed C struct-array reconciler inside the current container." },
    { "FOR_SLICE",               "Signals",      "short-syntax", "Struct-free IG_FOR_SLICE keyed struct-slice reconciler wrapping ig_for_slice_t." },
    { "IG_SLICE_AT",             "Signals",      "control-flow", "Typed pointer lookup helper casting ig_for_slice_get() to const T * inside keyed row callbacks." },
    { "SLICE_AT",                "Signals",      "short-syntax", "Short alias for IG_SLICE_AT resolving a typed const T * element pointer inside FOR_SLICE." },

    { "ig_selection_t",          "Signals",      "control-flow", "Opaque scope-owned 64-bit keyed multi-selection controller (single, Ctrl toggle, Shift range, Ctrl+A)." },
    { "ig_selection_mode_t",     "Signals",      "control-flow", "Selection cardinality enum: IG_SEL_SINGLE or IG_SEL_MULTI." },
    { "IG_SEL_SINGLE",           "Signals",      "control-flow", "Single-item selection mode for ig_selection_t." },
    { "IG_SEL_MULTI",            "Signals",      "control-flow", "Desktop multi-item selection mode supporting Ctrl/Cmd toggle, Shift range extend, and Ctrl+A." },
    { "ig_selection_create",     "Signals",      "control-flow", "Creates a scope-owned ig_selection_t controller for FOR, LIST_ITEM, VLIST, VGRID, or DATA_GRID." },
    { "ig_selection_version_sig","Signals",      "control-flow", "Returns the reactive i32 revision signal incremented whenever selection membership changes." },
    { "ig_selection_count_sig",  "Signals",      "control-flow", "Returns the reactive i32 signal holding the number of currently selected items." },
    { "ig_selection_primary_key_sig","Signals",  "control-flow", "Returns the reactive i32 signal holding the low 32 bits of the primary selected key (0 when empty)." },
    { "ig_selection_contains",   "Signals",      "control-flow", "Returns true if the 64-bit item key is currently selected." },
    { "ig_selection_count",      "Signals",      "control-flow", "Returns the current number of selected keys in an ig_selection_t." },
    { "ig_selection_select_one", "Signals",      "control-flow", "Replaces the selection with a single item key and updates anchor/focus indices." },
    { "ig_selection_toggle",     "Signals",      "control-flow", "Toggles a single 64-bit key's membership in an ig_selection_t." },
    { "ig_selection_select_all", "Signals",      "control-flow", "Selects all items from 0..total_count-1 in multi-selection mode." },
    { "ig_selection_clear",      "Signals",      "control-flow", "Clears all selected keys from an ig_selection_t." },
    { "ig_selection_handle_click","Signals",     "control-flow", "Applies standard desktop plain, Ctrl/Cmd toggle, and Shift range click selection semantics." },
    { "ig_selection_handle_key", "Signals",      "control-flow", "Handles Arrow, Home, End, Escape, and Ctrl+A keyboard selection navigation." },

    { "ig_vgrid_t",              "Components",   "control-flow", "Configuration struct for IG_VGRID responsive O(visible) 2D virtualized card grid." },
    { "ig_vgrid_nodes_t",        "Components",   "control-flow", "Return handle pair from ig_build_vgrid() exposing the scroll box node and ig_vgrid_rt_t controller." },
    { "ig_build_vgrid",          "Components",   "control-flow", "Mounts an O(visible) 2D virtualized grid with responsive auto-fit columns and 2D arrow navigation." },
    { "ig_vgrid_scroll_to_index","Components",   "control-flow", "Scrolls a virtualized 2D grid smoothly so the cell at index is visible." },
    { "ig_vgrid_cols",           "Components",   "control-flow", "Returns the current responsive column count solved for a virtualized 2D grid." },
    { "ig_vgrid_mounted_count",  "Components",   "control-flow", "Returns the number of currently mounted visible cell scopes inside an IG_VGRID." },
    { "IG_VGRID",                "Components",   "control-flow", "Mounts an O(visible) responsive 2D virtualized card grid scaling to 100k+ items at 144 Hz." },
    { "VGRID",                   "Components",   "short-syntax", "Struct-free IG_VGRID responsive 2D virtualized grid wrapping ig_vgrid_t." },

    /* ---- v0.5.0 M2: List Item, Inline Edit, Slim Sliders, Circular/Vector Buttons, Dual-Image & Canvas2D ---- */
    { "ig_list_item_t",          "Components",   "components",   "Configuration struct for IG_LIST_ITEM (leading slot, ellipsized title/subtitle, meta, hover trailing actions, selection)." },
    { "ig_build_list_item",      "Components",   "components",   "Builds a WCAG-compliant multi-slot IG_LIST_ITEM row with auto-ellipsis, selection, and optional context menu." },
    { "IG_LIST_ITEM",            "Components",   "components",   "Mounts a rich multi-slot list row with leading icon/image, auto-ellipsized title/subtitle, and hover-reveal actions." },
    { "LIST_ITEM",               "Components",   "short-syntax", "Struct-free IG_LIST_ITEM rich multi-slot list row wrapping ig_list_item_t." },
    { "ig_inline_edit_t",        "Text",         "text-engine",  "Configuration struct for IG_INLINE_EDIT click/F2/Enter-to-rename control with Esc cancel and focus restore." },
    { "ig_build_inline_edit",    "Text",         "text-engine",  "Builds an in-place editable label switching into a TextField on double-click, Enter, or F2." },
    { "IG_INLINE_EDIT",          "Text",         "text-engine",  "Mounts a display row that switches in-place to an inline editor on double-click, Enter, or F2." },
    { "INLINE_EDIT",             "Text",         "short-syntax", "Struct-free IG_INLINE_EDIT click-to-rename control wrapping ig_inline_edit_t." },

    { "ig_slider_variant_t",     "Components",   "components",   "Slider visual variant enum: IG_SLIDER_DEFAULT or sleek media-bar IG_SLIDER_SLIM." },
    { "IG_SLIDER_DEFAULT",       "Components",   "components",   "Standard tactile slider variant with optional header label and numeric value readout." },
    { "IG_SLIDER_SLIM",          "Components",   "components",   "Sleek media line-slider variant with hover-expanding thumb and optional .buffered_sig secondary fill." },
    { "ig_btn_shape_t",          "Components",   "components",   "Button geometry shape enum: IG_BTN_RECT or pill-rounded circular IG_BTN_CIRCLE." },
    { "IG_BTN_RECT",             "Components",   "components",   "Standard rounded-rectangle button shape." },
    { "IG_BTN_CIRCLE",           "Components",   "components",   "Circular button shape (pill SDF radius) ideal for media transport and floating icon actions." },

    { "ig_stroke_mode_t",        "Rendering",    "canvas-motion","Vector stroke scaling policy: IG_STROKE_VIEWBOX (proportional with 1.05px optical floor) or IG_STROKE_RAW_PX." },
    { "IG_STROKE_VIEWBOX",       "Rendering",    "canvas-motion","Default viewBox-proportional vector stroke scaling with a 1.05 px optical hairline floor." },
    { "IG_STROKE_RAW_PX",        "Rendering",    "canvas-motion","Screen-space raw logical pixel vector stroke scaling for data plots and sparklines." },
    { "ig_vec_paint_fn",         "Rendering",    "canvas-motion","Custom 24x24 vector icon painter callback accepted by .on_paint_vec on IG_ICON_BUTTON and IG_BUTTON." },
    { "ig_node_set_vector_stroke_mode","Rendering","canvas-motion","Sets IG_STROKE_VIEWBOX or IG_STROKE_RAW_PX stroke scaling on an IG_NODE_VECTOR node." },
    { "ig_shader_canvas_set_image_b","Rendering","rendering",    "Binds a secondary ig_image_t GPU texture to a custom IG_SHADER_CANVAS sampler slot (u_image_b, 0 layout passes)." },
    { "ig_shader_canvas_bind_image", "Rendering","rendering",    "Binds an i32 signal holding an ig_image_t handle to u_image on a custom IG_SHADER_CANVAS (paint-only)." },
    { "ig_shader_canvas_bind_image_b","Rendering","rendering",   "Binds an i32 signal holding an ig_image_t handle to u_image_b on a custom IG_SHADER_CANVAS (paint-only)." },

    { "ig_canvas_2d_t",          "Rendering",    "canvas-motion","Configuration struct for IG_CANVAS_2D immediate-inside-retained 2D painter with viewport and hit callbacks." },
    { "ig_painter_t",            "Rendering",    "canvas-motion","Opaque frame-arena-backed 2D immediate painter streaming vectors, quads, text, images, and hit regions." },
    { "ig_canvas_paint_fn",      "Rendering",    "canvas-motion","Paint callback invoked during render-plan compilation to draw immediate 2D primitives with 0 heap allocs." },
    { "ig_canvas_hit_fn",        "Rendering",    "canvas-motion","Hit callback invoked when pointer events target an immediate ig_paint_hit_rect() or ig_paint_hit_circle() region." },
    { "ig_build_canvas_2d",      "Rendering",    "canvas-motion","Mounts an immediate-inside-retained IG_CANVAS_2D node streaming draw commands directly into ig_render_plan_t." },
    { "ig_canvas_invalidate",    "Rendering",    "canvas-motion","Marks an IG_CANVAS_2D node paint-dirty (IG_DIRTY_PAINT, 0 layout passes) to re-run on_paint next frame." },
    { "ig_canvas_hovered_hit",   "Rendering",    "canvas-motion","Returns the top-most hovered hit_id inside an IG_CANVAS_2D (0 when no hit region is hovered)." },
    { "IG_CANVAS_2D",            "Rendering",    "canvas-motion","Mounts an immediate-inside-retained 2D vector, text, image, and hit-region canvas with optional pan/zoom camera." },
    { "CANVAS_2D",               "Rendering",    "short-syntax", "Struct-free IG_CANVAS_2D 2D immediate painter wrapping ig_canvas_2d_t." },
    { "ig_paint_save",           "Rendering",    "canvas-motion","Pushes the painter's current 2D transform, opacity, and clip state onto the depth-16 state stack." },
    { "ig_paint_restore",        "Rendering",    "canvas-motion","Pops the painter's top transform, opacity, and clip state saved by ig_paint_save()." },
    { "ig_paint_translate",      "Rendering",    "canvas-motion","Translates the active 2D painter coordinate origin by (dx, dy)." },
    { "ig_paint_scale",          "Rendering",    "canvas-motion","Scales the active 2D painter coordinate space by (sx, sy)." },
    { "ig_paint_apply_viewport", "Rendering",    "canvas-motion","Applies an ig_viewport_2d_t pan and zoom camera transform onto the active 2D painter." },
    { "ig_paint_set_opacity",    "Rendering",    "canvas-motion","Sets the active 2D painter alpha multiplier directly in [0..1]." },
    { "ig_paint_mul_opacity",    "Rendering",    "canvas-motion","Multiplies the active 2D painter opacity by alpha." },
    { "ig_paint_push_clip",      "Rendering",    "canvas-motion","Pushes an anti-aliased rounded-rectangle scissor clip onto the 2D painter." },
    { "ig_paint_pop_clip",       "Rendering",    "canvas-motion","Pops the most recently pushed 2D painter scissor clip." },
    { "ig_paint_rect",           "Rendering",    "canvas-motion","Emits a solid axis-aligned rectangle into the 2D painter render plan." },
    { "ig_paint_round_rect",     "Rendering",    "canvas-motion","Emits an SDF rounded rectangle with optional border and analytical top inner specular rim." },
    { "ig_paint_gradient_linear","Rendering",    "canvas-motion","Emits a blue-noise-dithered linear gradient rounded rectangle into the 2D painter." },
    { "ig_paint_gradient_radial","Rendering",    "canvas-motion","Emits a blue-noise-dithered radial gradient rounded rectangle into the 2D painter." },
    { "ig_paint_shadow",         "Rendering",    "canvas-motion","Emits an analytical single-quad erf SDF drop shadow into the 2D painter." },
    { "ig_paint_line",           "Rendering",    "canvas-motion","Emits a 4x MSAA anti-aliased line segment between two points with 0 steady-state heap allocs." },
    { "ig_paint_line_dashed",    "Rendering",    "canvas-motion","Emits a dashed 4x MSAA line segment with configurable dash length, gap, and phase offset." },
    { "ig_paint_quad_bezier",    "Rendering",    "canvas-motion","Emits an adaptively flattened 4x MSAA quadratic Bezier curve." },
    { "ig_paint_cubic_bezier",   "Rendering",    "canvas-motion","Emits an adaptively flattened 4x MSAA cubic Bezier curve." },
    { "ig_paint_cubic_bezier_dashed","Rendering","canvas-motion","Emits a dashed 4x MSAA cubic Bezier curve with configurable dash/gap lengths and phase." },
    { "ig_paint_arc",            "Rendering",    "canvas-motion","Emits a 4x MSAA circular arc stroke from a0_rad to a1_rad." },
    { "ig_paint_circle",         "Rendering",    "canvas-motion","Emits a filled and/or stroked 4x MSAA circle." },
    { "ig_paint_polyline",       "Rendering",    "canvas-motion","Emits an open or closed multi-segment 4x MSAA polyline." },
    { "ig_paint_polygon",        "Rendering",    "canvas-motion","Emits a filled and/or stroked 4x MSAA polygon." },
    { "ig_paint_text",           "Rendering",    "canvas-motion","Emits shaped linear-light typography at an immediate canvas position with alignment and weight." },
    { "ig_paint_image",          "Rendering",    "canvas-motion","Emits a GPU ig_image_t texture quad with fit mode, SDF corner clip, tint, and opacity." },
    { "ig_paint_hit_rect",       "Rendering",    "canvas-motion","Registers a retained-free rectangular pointer hit region (top-most z-order wins) with cursor and tooltip." },
    { "ig_paint_hit_circle",     "Rendering",    "canvas-motion","Registers a retained-free circular pointer hit region (top-most z-order wins) with cursor and tooltip." },
    { "ig_viewport_2d_t",        "Rendering",    "canvas-motion","2D pan/zoom camera state storing pan_x, pan_y, zoom, clamp bounds, and reactive change_sig." },
    { "ig_viewport_2d_init",     "Rendering",    "canvas-motion","Initializes an ig_viewport_2d_t camera with zoom=1.0, pan/zoom enabled, and [min_zoom..max_zoom] clamps." },
    { "ig_viewport_2d_set_change_sig","Rendering","canvas-motion","Binds a reactive i32 signal incremented on pan/zoom so IG_CANVAS_2D repaints with 0 layout passes." },
    { "ig_viewport_2d_notify",   "Rendering",    "canvas-motion","Notifies a viewport's change_sig after programmatic pan/zoom mutations (0 layout passes)." },
    { "ig_viewport_pan_by",      "Rendering",    "canvas-motion","Offsets a 2D viewport camera pan by (dx, dy) in canvas-local pixels." },
    { "ig_viewport_pan_by_ctx",  "Rendering",    "canvas-motion","Offsets a 2D viewport camera pan by (dx, dy) and notifies its reactive change_sig." },
    { "ig_viewport_zoom_at",     "Rendering",    "canvas-motion","Zooms a 2D viewport by factor while keeping the world point under (local_x, local_y) stationary." },
    { "ig_viewport_zoom_at_ctx", "Rendering",    "canvas-motion","Cursor-anchored 2D viewport zoom that also notifies its reactive change_sig (0 layout passes)." },
    { "ig_viewport_world_to_screen","Rendering", "canvas-motion","Transforms a world-space 2D point into canvas-local screen pixels." },
    { "ig_viewport_screen_to_world","Rendering", "canvas-motion","Transforms a canvas-local screen pixel point into world-space coordinates." },
    { "ig_viewport_fit_rect",    "Rendering",    "canvas-motion","Computes pan and zoom so world_bounds fits centered inside canvas_size with pad_px margin." },
    { "ig_viewport_fit_rect_ctx","Rendering",    "canvas-motion","Fits world_bounds inside canvas_size with pad_px margin and notifies the viewport's change_sig." },

    /* ---- Core-First Find-in-Page (ig_find.h) ---- */
    { "ig_find_t",               "App & Events", "components",   "Opaque opt-in per-window Ctrl+F/Cmd+F Find-in-Page service (dead-code-strips to 0 B when unused)." },
    { "ig_find_match_t",         "App & Events", "components",   "Compact match record identifying node, UTF-8 byte range, line index, and optional external source ID." },
    { "ig_find_source_t",        "App & Events", "components",   "Pluggable search/reveal callbacks allowing virtualized lists and grids to join native Ctrl+F." },
    { "ig_win_find",             "App & Events", "components",   "Lazily creates and attaches the per-window Ctrl+F/Cmd+F/F3 Find-in-Page bar." },
    { "ig_find_open",            "App & Events", "components",   "Opens the window's Find-in-Page bar and focuses its query input." },
    { "ig_find_close",           "App & Events", "components",   "Closes the window's Find-in-Page bar and clears match highlights." },
    { "ig_find_set_query",       "App & Events", "components",   "Updates the active Find-in-Page query string and reindexes visible matches." },
    { "ig_find_next",            "App & Events", "components",   "Jumps to the next Find-in-Page match and scrolls it into view." },
    { "ig_find_prev",            "App & Events", "components",   "Jumps to the previous Find-in-Page match and scrolls it into view." },
    { "ig_find_register_source", "App & Events", "components",   "Registers an external virtualized search source with the window's Find-in-Page service." },

    /* ---- v0.5.0 M3: Editorial Typography, Arched Text (ig_arctext.h), Gestures (ig_gesture.h), IME & Auto-Fit ---- */
    { "ig_arc_text_t",                "Text",         "text-engine",  "Configuration struct for IG_ARC_TEXT curved/arched UTF-8 text (rise_rem, rise_rem_sig, role, tracking, heading_level)." },
    { "ig_build_arc_text",            "Text",         "text-engine",  "Mounts an opt-in curved/arched UTF-8 text node placing shaped glyphs along a circular arc (0 B when unused)." },
    { "IG_ARC_TEXT",                  "Text",         "text-engine",  "Declarative macro mounting an opt-in curved/arched UTF-8 text primitive with exact rotated bounds and WCAG contrast." },
    { "ARC_TEXT",                     "Text",         "short-syntax", "Struct-free IG_ARC_TEXT curved/arched text primitive wrapping ig_arc_text_t." },
    { "IG_ALIGN_BASELINE",            "Layout",       "layout",       "Cross-axis flex alignment aligning mixed-scale text runs, badges, and icons along their typographic ascent baseline." },
    { "IG_BASELINE",                  "Layout",       "layout",       "Concise alias for IG_ALIGN_BASELINE cross-axis typographic baseline alignment." },
    { "ig_font_weight_t",             "Text",         "text-engine",  "Explicit variable-font weight override enum: IG_WEIGHT_AUTO, REGULAR (400), MEDIUM (500), SEMIBOLD (600), BOLD (700)." },
    { "IG_WEIGHT_REGULAR",            "Text",         "text-engine",  "Explicit 400 regular font weight override for ig_text_t .weight." },
    { "IG_WEIGHT_MEDIUM",             "Text",         "text-engine",  "Explicit 500 medium font weight override for ig_text_t .weight." },
    { "IG_WEIGHT_SEMIBOLD",           "Text",         "text-engine",  "Explicit 600 semibold font weight override for ig_text_t .weight." },
    { "IG_WEIGHT_BOLD",               "Text",         "text-engine",  "Explicit 700 bold font weight override for ig_text_t .weight." },
    { "ig_text_meas_opts_t",          "Layout",       "text-engine",  "Extended text measurement options carrying weight, OpenType tabular numerals (tnum), and letter_spacing_em." },
    { "ig_layout_set_measurer_ex",    "Layout",       "backends",     "Installs an extended backend text measurer honoring weight, OpenType tabular numerals, and letter-spacing." },
    { "ig_layout_set_font_metrics",   "Layout",       "backends",     "Supplies cached proportional and monospace ascent/descent ratios in em units for exact IG_ALIGN_BASELINE solving." },
    { "ig_layout_measure_win_content","Layout",       "backends",     "Side-effect-free natural content size measurement used by auto-sizing layer-shell and popup windows (fit_content_w/h)." },

    { "IG_EV_POINTER_CANCEL",         "App & Events", "components",   "Event dispatched to captured/pressed nodes when pointer input is cancelled by focus loss or seat grab." },
    { "IG_EV_IME_DELETE_SURROUNDING", "App & Events", "text-engine",  "IME event requesting deletion of byte ranges before/after the active caret (Wayland zwp_text_input_v3)." },
    { "IG_KEY_CHAR",                  "App & Events", "components",   "Base virtual key code offset for normalized single-character shortcut keys (e.g. IG_KEY_CHAR + 'k')." },
    { "ig_key_to_char",               "App & Events", "components",   "Converts a normalized IG_KEY_CHAR or printable virtual key code back into its Unicode character code." },
    { "ig_wheel_source_t",            "App & Events", "components",   "Wheel event input source classification: IG_WHEEL_MOUSE, IG_WHEEL_TOUCHPAD, or IG_WHEEL_CONTINUOUS." },
    { "ig_input_pointer_cancel",      "App & Events", "backends",     "Cancels active pointer capture and press state cleanly, dispatching IG_EV_POINTER_CANCEL to the captured node." },
    { "ig_input_wheel_v120",          "App & Events", "backends",     "Forwards Wayland axis_value120 discrete mouse notches alongside smooth pixel deltas and wheel source into core." },
    { "ig_input_key_ex",              "App & Events", "backends",     "Forwards a key press/release with normalized IG_KEY_CHAR and optional UTF-8 text payload across backends." },
    { "ig_input_ime_delete_surrounding","App & Events","backends",    "Forwards an OS IME delete_surrounding_text byte range before/after the caret into the focused text control." },
    { "ig_win_focused_ime_rect",      "App & Events", "backends",     "Returns the focused text control's live caret rectangle in window-local logical pixels for IME candidate anchoring." },
    { "ig_win_focused_ime_is_multiline","App & Events","backends",    "Returns true when the currently focused text control in win accepts multi-line input (TEXTAREA or CODE_EDITOR)." },
    { "ig_doc_delete_surrounding",    "Text",         "text-engine",  "Deletes UTF-8-aligned byte ranges immediately before and after the cursor for IME surrounding-text replacement." },
    { "ig_anim_has_active",           "Rendering",    "canvas-motion","Returns true if any spring, transition, or FLIP animation is currently running (gates vblank pacing vs. 0% idle sleep)." },

    { "ig_wheel_stepper_t",           "App & Events", "components",   "Zero-allocation wheel stepper converting discrete mouse notches (0 lag) and smooth touchpad pixels into clean integer steps." },
    { "ig_wheel_stepper_init",        "App & Events", "components",   "Initializes an ig_wheel_stepper_t with a smooth touchpad pixel threshold (default 48 px) and 250 ms pause reset." },
    { "ig_wheel_stepper_reset",       "App & Events", "components",   "Clears accumulated touchpad pixels, sub-notch v120 deltas, and direction state on a wheel stepper." },
    { "ig_wheel_stepper_feed",        "App & Events", "components",   "Feeds a vertical IG_EV_WHEEL event into a stepper, returning discrete integer detent steps immediately or on threshold." },
    { "ig_wheel_stepper_feed_axis",   "App & Events", "components",   "Feeds either the horizontal or vertical axis of an IG_EV_WHEEL event into a wheel stepper." },
    { "ig_axis_lock_t",               "App & Events", "components",   "Drag gesture axis constraint mode: IG_AXIS_FREE, IG_AXIS_LOCK_X, IG_AXIS_LOCK_Y, or IG_AXIS_AUTO." },
    { "ig_gesture_state_t",           "App & Events", "components",   "Lifecycle state for pure-C11 core gesture recognizers: IDLE, PENDING, ACTIVE, ENDED, or CANCELLED." },
    { "ig_drag_gesture_t",            "App & Events", "components",   "Pure-C11 pointer and touch drag recognizer with slop threshold, axis locking, and rolling-window fling velocity." },
    { "ig_drag_gesture_init",         "App & Events", "components",   "Initializes an ig_drag_gesture_t with custom drag slop (<= 0 uses 4 px mouse / 8 px touch) and axis-lock policy." },
    { "ig_drag_gesture_reset",        "App & Events", "components",   "Resets a drag gesture recognizer back to IG_GESTURE_IDLE while preserving slop and axis configuration." },
    { "ig_drag_gesture_on_event",     "App & Events", "components",   "Feeds a pointer or cancel ig_ev_t into a drag recognizer, returning the updated ig_gesture_state_t." },
    { "ig_drag_gesture_touch_down",   "App & Events", "components",   "Arms a drag recognizer from a raw touch-down contact point and timestamp." },
    { "ig_drag_gesture_touch_move",   "App & Events", "components",   "Updates a touch drag recognizer with axis-locked deltas and rolling fling velocity samples." },
    { "ig_drag_gesture_touch_up",     "App & Events", "components",   "Completes a touch drag gesture, computing final rolling-window fling velocity (vx_px_s, vy_px_s)." },
    { "ig_drag_gesture_cancel",       "App & Events", "components",   "Aborts an active or pending drag gesture cleanly, transitioning to IG_GESTURE_CANCELLED." },
    { "ig_long_press_t",              "App & Events", "components",   "Pure-C11 hold-duration long-press recognizer with movement slop cancellation for mouse and touch." },
    { "ig_long_press_init",           "App & Events", "components",   "Initializes an ig_long_press_t with hold duration (default 450 ms) and movement slop threshold (default 8 px)." },
    { "ig_long_press_reset",          "App & Events", "components",   "Resets a long-press recognizer back to IG_GESTURE_IDLE." },
    { "ig_long_press_on_event",       "App & Events", "components",   "Feeds pointer down/move/up/cancel events into a long-press recognizer." },
    { "ig_long_press_touch_down",     "App & Events", "components",   "Arms a long-press recognizer on touch down." },
    { "ig_long_press_touch_move",     "App & Events", "components",   "Cancels an armed touch long-press if finger movement exceeds slop_px." },
    { "ig_long_press_touch_up",       "App & Events", "components",   "Clears an armed touch long-press on finger lift." },
    { "ig_long_press_cancel",         "App & Events", "components",   "Cancels an armed long-press cleanly." },
    { "ig_long_press_tick",           "App & Events", "components",   "Returns true once when hold_ms has elapsed while the pointer or touch remains within drag slop." },
    { "ig_pinch_gesture_t",           "App & Events", "components",   "Pure-C11 two-finger pinch-zoom and centroid pan recognizer with instantaneous and cumulative scale tracking." },
    { "ig_pinch_gesture_init",        "App & Events", "components",   "Initializes an ig_pinch_gesture_t two-finger pinch-zoom recognizer." },
    { "ig_pinch_gesture_reset",       "App & Events", "components",   "Resets a pinch-zoom recognizer back to IG_GESTURE_IDLE with unit scale." },
    { "ig_pinch_gesture_touch_down",  "App & Events", "components",   "Registers a touch contact in a pinch recognizer; enters IG_GESTURE_ACTIVE when two fingers are down." },
    { "ig_pinch_gesture_touch_move",  "App & Events", "components",   "Updates two-finger centroid pan (pan_dx, pan_dy), scale_factor, and total_scale on touch move." },
    { "ig_pinch_gesture_touch_up",    "App & Events", "components",   "Releases a touch contact from a pinch recognizer, reporting IG_GESTURE_ENDED when the gesture completes." },
    { "ig_pinch_gesture_cancel",      "App & Events", "components",   "Cancels an active pinch-zoom gesture cleanly." },

    /* ---- v0.5.0 M5: Async Actions, ResourceView, Wire Channels & Stream Smoothing ---- */
    { "ig_act_policy_t",              "Signals",      "async-data",   "Single-flight policy enum for ig_action_t: IG_ACT_DROP_WHILE_PENDING or IG_ACT_SUPERSEDE_LATEST." },
    { "IG_ACT_DROP_WHILE_PENDING",    "Signals",      "async-data",   "Default single-flight policy ignoring repeated triggers while an async action is already pending." },
    { "IG_ACT_SUPERSEDE_LATEST",      "Signals",      "async-data",   "Single-flight policy cancelling the prior token and letting the newest trigger win." },
    { "ig_action_t",                  "Signals",      "async-data",   "Opaque scope-owned async mutation primitive enforcing single-flight idempotency, optimistic rollback leases, and per-token toasts." },
    { "ig_act_req_t",                 "Signals",      "async-data",   "Value-type completion handle passed to async mutation runners and resolved safely from worker threads or timers." },
    { "ig_act_run_fn",                "Signals",      "async-data",   "Async mutation runner callback invoking ig_action_resolve() or ig_action_reject() on completion." },
    { "ig_act_opt_fn",                "Signals",      "async-data",   "Synchronous optimistic state update callback executed immediately when an action triggers." },
    { "ig_act_rollback_fn",           "Signals",      "async-data",   "Rollback callback invoked automatically if an optimistic ig_action_t rejects." },
    { "ig_act_done_fn",               "Signals",      "async-data",   "Optional completion hook invoked on the UI thread when an ig_action_t resolves." },
    { "ig_action_desc_t",             "Signals",      "async-data",   "Configuration descriptor for ig_action_create() specifying policy, runner, optimistic/rollback hooks, lease settle window, and single-owner toasts." },
    { "ig_action_create",             "Signals",      "async-data",   "Creates a scope-owned ig_action_t mutation controller that discards late completions cleanly on unmount." },
    { "ig_action_trigger",            "Signals",      "async-data",   "Triggers an async action under its single-flight policy, applying optimistic updates and arming the mutation lease." },
    { "ig_action_cancel",             "Signals",      "async-data",   "Cancels any active flight on an ig_action_t so late completions are ignored cleanly." },
    { "ig_action_resolve",            "Signals",      "async-data",   "Marks an in-flight ig_act_req_t succeeded (thread-safe via ig_async_post), firing on_done and toast_done at most once." },
    { "ig_action_reject",             "Signals",      "async-data",   "Marks an in-flight ig_act_req_t failed (thread-safe via ig_async_post), running rollback and toast_error at most once." },
    { "ig_action_pending_sig",        "Signals",      "async-data",   "Returns the reactive bool signal that is true while an ig_action_t mutation is in flight." },
    { "ig_action_error_sig",          "Signals",      "async-data",   "Returns the reactive UTF-8 string signal holding the action's latest error message (empty on success)." },
    { "ig_action_done_count_sig",     "Signals",      "async-data",   "Returns the reactive int32 signal incremented each time an ig_action_t resolves." },
    { "ig_action_pending",            "Signals",      "async-data",   "Returns true when the action currently has an active in-flight request (subscribes active observers)." },
    { "ig_action_error",              "Signals",      "async-data",   "Returns the latest error string from an ig_action_t (subscribes active observers)." },
    { "ig_action_is_leased",          "Signals",      "async-data",   "Returns true while an action is pending or inside its settle lease window, guarding optimistic state from stale broadcasts." },
    { "ig_action_active_token",       "Signals",      "async-data",   "Returns the monotonic uint64 token of the action's active execution flight." },
    { "IG_ACTION",                    "Signals",      "async-data",   "Declarative macro creating a scope-owned ig_action_t mutation primitive bindable via .action on buttons and menu items." },
    { "ACTION",                       "Signals",      "short-syntax", "Struct-free IG_ACTION async mutation helper wrapping ig_action_desc_t in <igni/short.h>." },

    { "ig_res_is_empty_fn",           "Signals",      "async-data",   "Optional predicate returning true when a resolved ig_resource_t payload contains zero items." },
    { "ig_resource_is_empty",         "Signals",      "async-data",   "Evaluates the resource's emptiness predicate (or NULL-data check) reactively for IG_RESOURCE_VIEW." },
    { "ig_res_mount_ready_fn",        "Components",   "async-data",   "Callback mounting the ready view inside IG_RESOURCE_VIEW when a resource resolves with non-empty data." },
    { "ig_res_mount_loading_fn",      "Components",   "async-data",   "Optional custom loading-state mount callback for IG_RESOURCE_VIEW (defaults to Stonebreak skeletons)." },
    { "ig_resource_view_t",           "Components",   "async-data",   "Configuration struct for IG_RESOURCE_VIEW wiring loading skeletons, empty state, retryable error alert, and ready view." },
    { "ig_build_resource_view",       "Components",   "async-data",   "Builds a declarative IG_RESOURCE_VIEW mapping ig_resource_t states to Skeleton, EmptyState, Alert+Retry, and Ready content." },
    { "IG_RESOURCE_VIEW",             "Components",   "async-data",   "One-macro async data view wiring ig_resource_t states cleanly to Skeletons, EmptyState, retryable Error Alert, and Ready content." },
    { "RESOURCE_VIEW",                "Components",   "short-syntax", "Struct-free IG_RESOURCE_VIEW async data container wrapping ig_resource_view_t in <igni/short.h>." },

    { "ig_channel_t",                 "App & Events", "async-data",   "Opaque scope-owned transport-agnostic duplex RPC and stream framing channel (NDJSON, SSE, raw chunks) with chaos replay." },
    { "ig_chan_framing_t",            "App & Events", "async-data",   "Wire framing mode enum for ig_channel_t: IG_CHAN_NDJSON, IG_CHAN_SSE, or IG_CHAN_RAW_CHUNKS." },
    { "IG_CHAN_NDJSON",               "App & Events", "async-data",   "Newline-delimited JSON wire framing mode for ig_channel_t (handles fragmented reads and optional CR)." },
    { "IG_CHAN_SSE",                  "App & Events", "async-data",   "Server-Sent Events blank-line delimited data-frame framing mode for ig_channel_t." },
    { "IG_CHAN_RAW_CHUNKS",           "App & Events", "async-data",   "Pass-through raw byte chunk framing mode for ig_channel_t." },
    { "ig_chan_state_t",              "App & Events", "async-data",   "Connection lifecycle state enum: DISCONNECTED, CONNECTING, CONNECTED, RECONNECTING, or CLOSED." },
    { "ig_channel_transport_t",       "App & Events", "async-data",   "Pluggable transport vtable (connect, send_raw, close, destroy) decoupling core ig_channel_t from POSIX sockets and browser APIs." },
    { "ig_channel_desc_t",            "App & Events", "async-data",   "Configuration descriptor for ig_channel_create() setting framing, timeouts, reconnect backoff, and event/state callbacks." },
    { "ig_chaos_cfg_t",               "App & Events", "async-data",   "Deterministic network-chaos configuration injecting latency, jitter, stream cadence, periodic failures, and pair reordering." },
    { "ig_ctx_set_chaos",             "App & Events", "async-data",   "Installs context-wide deterministic network chaos inherited by replay and chaos-wrapped channels." },
    { "ig_ctx_get_chaos",             "App & Events", "async-data",   "Returns the active context-wide ig_chaos_cfg_t pointer, or NULL when disabled." },
    { "ig_channel_create",            "App & Events", "async-data",   "Creates a scope-owned ig_channel_t that auto-closes and cancels pending RPCs cleanly when its scope disposes." },
    { "ig_channel_destroy",           "App & Events", "async-data",   "Closes and destroys an ig_channel_t explicitly (safe even if scope-owned or called re-entrantly)." },
    { "ig_channel_set_transport",     "App & Events", "async-data",   "Attaches or replaces the active transport vtable on an ig_channel_t, cleanly releasing any previous transport." },
    { "ig_channel_connect",           "App & Events", "async-data",   "Initiates connection on the attached transport, transitioning the channel to IG_CHAN_CONNECTING." },
    { "ig_channel_close",             "App & Events", "async-data",   "Permanently closes an ig_channel_t, cancels pending RPCs and timers, and suppresses automatic reconnects." },
    { "ig_channel_enable_chaos",      "App & Events", "async-data",   "Applies per-channel deterministic network chaos settings overriding context-wide chaos." },
    { "ig_channel_feed_rx",           "App & Events", "async-data",   "Feeds raw inbound bytes from a transport into the channel's framer (safe across 1-byte or coalesced chunks)." },
    { "ig_channel_notify_open",       "App & Events", "async-data",   "Notifies ig_channel_t that its underlying transport is open and ready for correlated RPCs and streams." },
    { "ig_channel_notify_disconnect", "App & Events", "async-data",   "Notifies ig_channel_t of transport disconnect, failing in-flight RPCs and scheduling exponential reconnect backoff." },
    { "ig_channel_send",              "App & Events", "async-data",   "Sends an outbound framed message over an ig_channel_t (auto-appends newline in NDJSON mode)." },
    { "ig_channel_next_req_id",       "App & Events", "async-data",   "Mints a monotonic non-zero request ID for custom wire payloads paired with ig_channel_request_raw()." },
    { "ig_channel_request",           "App & Events", "async-data",   "Formats and sends a correlated JSON RPC with per-request timeout, reply callback, and error callback." },
    { "ig_channel_request_raw",       "App & Events", "async-data",   "Sends a pre-formatted JSON request line with explicit request ID correlation and timeout tracking." },
    { "ig_channel_cancel_request",    "App & Events", "async-data",   "Cancels an in-flight correlated RPC, suppressing late reply/error callbacks and disarming its timeout timer." },
    { "ig_channel_state_sig",         "Signals",      "async-data",   "Returns the reactive int32 signal holding the channel's active ig_chan_state_t." },
    { "ig_channel_connected_sig",     "Signals",      "async-data",   "Returns the reactive bool signal that is true when the channel is in IG_CHAN_CONNECTED." },
    { "ig_channel_state",             "App & Events", "async-data",   "Returns the channel's current ig_chan_state_t connection state." },
    { "ig_channel_is_connected",      "App & Events", "async-data",   "Returns true when the channel is currently connected." },
    { "ig_channel_inflight_count",    "App & Events", "async-data",   "Returns the number of pending correlated RPC requests awaiting replies." },
    { "ig_channel_reconnect_attempts","App & Events", "async-data",   "Returns the consecutive reconnect attempt counter since the last successful open." },
    { "ig_channel_attach_replay_mem", "App & Events", "async-data",   "Attaches a pure-C11 in-memory recorded NDJSON trace replay transport with optional deterministic chaos and 30 Hz streams." },
    { "ig_channel_attach_replay",     "App & Events", "async-data",   "Convenience wrapper attaching a NUL-terminated recorded NDJSON trace replay transport onto an ig_channel_t." },

    { "ig_smooth_cfg_t",              "Rendering",    "canvas-motion","Continuous-time asymmetric attack/release envelope configuration (tau in seconds, deadband, optional inter-packet slew period)." },
    { "ig_smooth_val_t",              "Rendering",    "canvas-motion","Single frame-rate-invariant smoothed scalar with inter-packet target slewing (eliminates 30 Hz staircase steps at 360 Hz)." },
    { "ig_smooth_bank_t",             "Rendering",    "canvas-motion","Fixed-capacity bank of up to 64 frame-rate-invariant smoothed channels (zero heap allocations) for audio bands and telemetry." },
    { "ig_smooth_cfg_default",        "Rendering",    "canvas-motion","Returns default continuous-time smoothing constants (65 ms attack, 180 ms release, 0.002 deadband)." },
    { "ig_smooth_val_init",           "Rendering",    "canvas-motion","Initializes a smoothed scalar value and its inter-packet targets to initial_value." },
    { "ig_smooth_val_reset",          "Rendering",    "canvas-motion","Resets a smoothed scalar immediately to value, clearing any pending slew." },
    { "ig_smooth_feed_packet",        "Rendering",    "canvas-motion","Records a newly arrived low-rate packet target so ig_smooth_step_packet() slews smoothly across packet_interval_sec." },
    { "ig_smooth_step",               "Rendering",    "canvas-motion","Advances an asymmetric continuous-time envelope by dt_sec toward target using exact 1 - expf(-dt / tau)." },
    { "ig_smooth_step_packet",        "Rendering",    "canvas-motion","Advances an inter-packet slewed scalar by dt_sec without staircase jumps between low-rate packet arrivals." },
    { "ig_smooth_bank_init",          "Rendering",    "canvas-motion","Initializes an ig_smooth_bank_t with count channels (clamped to 64) and optional smoothing configuration." },
    { "ig_smooth_bank_reset",         "Rendering",    "canvas-motion","Resets all active channels in an ig_smooth_bank_t to initial_value." },
    { "ig_smooth_bank_feed",          "Rendering",    "canvas-motion","Feeds a new low-rate array of target samples (e.g. 30 Hz audio FFT bands) into an ig_smooth_bank_t." },
    { "ig_smooth_bank_step",          "Rendering",    "canvas-motion","Advances every channel in an ig_smooth_bank_t by dt_sec and writes smoothed outputs into out_vals." },
    { "ig_smooth_bank_step_targets",  "Rendering",    "canvas-motion","Steps an ig_smooth_bank_t directly toward per-frame targets by dt_sec and writes smoothed outputs into out_vals." },
    { "ig_smooth_spatial_3tap",       "Rendering",    "canvas-motion","Applies an in-place-safe 3-tap spatial neighbor filter across adjacent spectrum bars or meter channels." },
    { "ig_peak_hold_cfg_t",           "Rendering",    "canvas-motion","Kinematic peak-hold meter parameters: hang duration (s), downward gravity (units/s^2), and settle deadband." },
    { "ig_peak_hold_t",               "Rendering",    "canvas-motion","Exact O(dt) kinematic peak-hold meter state tracking held peak, downward velocity, and remaining hang time." },
    { "ig_peak_hold_cfg_default",     "Rendering",    "canvas-motion","Returns default kinematic peak-hold constants (80 ms hang, 1.8 units/s^2 gravity, 0.003 deadband)." },
    { "ig_peak_hold_init",            "Rendering",    "canvas-motion","Initializes a kinematic peak-hold meter to initial_peak with zero downward velocity." },
    { "ig_peak_hold_step",            "Rendering",    "canvas-motion","Advances a peak-hold meter by dt_sec using exact O(dt) hang and gravity kinematics (frame-rate-invariant across 30-360 Hz)." },
    { "ig_peak_hold_bank_step",       "Rendering",    "canvas-motion","Advances an array of kinematic peak-hold meters by dt_sec and writes held peaks to out_peaks." },
    { "ig_phase_accum_t",             "Rendering",    "canvas-motion","Wrap-safe monotonic phase integrator advancing shader phase smoothly on the CPU without frequency-jump reversals." },
    { "ig_phase_accum_init",          "Rendering",    "canvas-motion","Initializes a monotonic phase integrator with base speed, modulation gain, and wrap period (defaults to 2*pi)." },
    { "ig_phase_accum_step",          "Rendering",    "canvas-motion","Advances an ig_phase_accum_t forward by dt_sec modulated by mod_val and wraps cleanly modulo wrap_period_rad." },
    { "ig_phase_step",                "Rendering",    "canvas-motion","Stateless monotonic phase integrator advancing *phase_io forward modulo wrap_period_rad so modulated shaders never jump backward." }
};

static const int k_curated_count = (int)(sizeof(k_curated) / sizeof(k_curated[0]));

static const curated_meta_t *find_curated(const char *name) {
    for (int i = 0; i < k_curated_count; i++) {
        if (strcmp(k_curated[i].name, name) == 0) return &k_curated[i];
    }
    return NULL;
}

/* ==================== Category & Chapter Mapping ==================== */

static int category_order(const char *cat) {
    if (strcmp(cat, "Core & Scene") == 0) return 0;
    if (strcmp(cat, "Signals")      == 0) return 1;
    if (strcmp(cat, "Layout")       == 0) return 2;
    if (strcmp(cat, "Components")   == 0) return 3;
    if (strcmp(cat, "Text")         == 0) return 4;
    if (strcmp(cat, "Rendering")    == 0) return 5;
    if (strcmp(cat, "AI & Agent")   == 0) return 6;
    return 7; /* App & Events */
}

static void default_cat_and_chapter(const char *hdr_file, const char **out_cat, const char **out_chap) {
    if (strcmp(hdr_file, "ig_types.h") == 0 || strcmp(hdr_file, "ig_scene.h") == 0 ||
        strcmp(hdr_file, "ig_temporal.h") == 0) {
        *out_cat = "Core & Scene"; *out_chap = "architecture";
    } else if (strcmp(hdr_file, "ig_signal.h") == 0) {
        *out_cat = "Signals"; *out_chap = "signals";
    } else if (strcmp(hdr_file, "ig_resource.h") == 0 || strcmp(hdr_file, "ig_action.h") == 0) {
        *out_cat = "Signals"; *out_chap = "async-data";
    } else if (strcmp(hdr_file, "ig_channel.h") == 0) {
        *out_cat = "App & Events"; *out_chap = "async-data";
    } else if (strcmp(hdr_file, "ig_collections.h") == 0) {
        *out_cat = "Signals"; *out_chap = "control-flow";
    } else if (strcmp(hdr_file, "ig_layout.h") == 0) {
        *out_cat = "Layout"; *out_chap = "layout";
    } else if (strcmp(hdr_file, "ig_builder.h") == 0 || strcmp(hdr_file, "ig_components.h") == 0 ||
               strcmp(hdr_file, "ig_datagrid.h") == 0 || strcmp(hdr_file, "ig_widgets_v4.h") == 0 ||
               strcmp(hdr_file, "ig_listitem.h") == 0) {
        *out_cat = "Components"; *out_chap = "components";
    } else if (strcmp(hdr_file, "ig_doc.h") == 0 || strcmp(hdr_file, "ig_arctext.h") == 0) {
        *out_cat = "Text"; *out_chap = "text-engine";
    } else if (strcmp(hdr_file, "ig_canvas.h") == 0 || strcmp(hdr_file, "ig_anim.h") == 0 ||
               strcmp(hdr_file, "ig_smooth.h") == 0) {
        *out_cat = "Rendering"; *out_chap = "canvas-motion";
    } else if (strcmp(hdr_file, "ig_theme.h") == 0 || strcmp(hdr_file, "ig_vector.h") == 0 ||
               strcmp(hdr_file, "ig_shader.h") == 0 || strcmp(hdr_file, "ig_shader_transpile.h") == 0 ||
               strcmp(hdr_file, "ig_render_plan.h") == 0 ||
               strcmp(hdr_file, "ig_image.h") == 0) {
        *out_cat = "Rendering"; *out_chap = "rendering";
    } else if (strcmp(hdr_file, "ig_agent.h") == 0) {
        *out_cat = "AI & Agent"; *out_chap = "components";
    } else if (strcmp(hdr_file, "ig_keymap.h") == 0 || strcmp(hdr_file, "ig_find.h") == 0 ||
               strcmp(hdr_file, "ig_gesture.h") == 0) {
        *out_cat = "App & Events"; *out_chap = "components";
    } else if (strcmp(hdr_file, "ig_router.h") == 0) {
        *out_cat = "App & Events"; *out_chap = "routing";
    } else if (strcmp(hdr_file, "ig_a11y.h") == 0) {
        *out_cat = "App & Events"; *out_chap = "wcag";
    } else if (strcmp(hdr_file, "ig_backend.h") == 0 || strcmp(hdr_file, "ig_os.h") == 0) {
        *out_cat = "App & Events"; *out_chap = "backends";
    } else if (strcmp(hdr_file, "ig_trace.h") == 0 || strcmp(hdr_file, "ig_workbench.h") == 0) {
        *out_cat = "App & Events"; *out_chap = "igni-cli";
    } else if (strcmp(hdr_file, "short.h") == 0) {
        *out_cat = "Components"; *out_chap = "short-syntax";
    } else {
        *out_cat = "App & Events"; *out_chap = "quick-start";
    }
}

/* ==================== String & Parameter Helpers ==================== */

static void trim_ws(char *s) {
    size_t len = strlen(s);
    while (len > 0u && isspace((unsigned char)s[len - 1u])) s[--len] = '\0';
    size_t st = 0u;
    while (s[st] && isspace((unsigned char)s[st])) st++;
    if (st > 0u) memmove(s, s + st, len - st + 1u);
}

static void collapse_ws(const char *src, char *dst, size_t cap) {
    size_t j = 0u;
    bool prev_sp = true;
    for (size_t i = 0u; src[i] && j + 1u < cap; i++) {
        if (isspace((unsigned char)src[i])) {
            if (!prev_sp) { dst[j++] = ' '; prev_sp = true; }
        } else {
            dst[j++] = src[i];
            prev_sp = false;
        }
    }
    while (j > 0u && dst[j - 1u] == ' ') j--;
    dst[j] = '\0';
}

static const char *param_desc_for(const char *pname, const char *ptype) {
    if (strcmp(pname, "s") == 0 && ptype && strstr(ptype, "char")) return "Null-terminated UTF-8 string.";
    if (strcmp(pname, "h") == 0 && ptype && strstr(ptype, "history")) return "Route history stack instance.";
    if (strcmp(pname, "p") == 0 && ptype && strstr(ptype, "painter")) return "Active immediate 2D painter handle.";
    if (strcmp(pname, "p") == 0 && ptype && strstr(ptype, "path")) return "2D vector path builder.";
    if (strcmp(pname, "b") == 0 && ptype && strstr(ptype, "str_buf")) return "Growable UTF-8 string buffer.";
    if (strcmp(pname, "b") == 0 && ptype && strstr(ptype, "rgba")) return "Second RGBA color.";
    if (strcmp(pname, "a") == 0 && ptype && strstr(ptype, "rgba")) return "First RGBA color.";
    if (strcmp(pname, "bg") == 0 && ptype && strstr(ptype, "rgba")) return "Background RGBA color.";
    if (strcmp(pname, "ctx") == 0)          return "Active Igni context.";
    if (strcmp(pname, "win") == 0)          return "Target window handle.";
    if (strcmp(pname, "parent_win") == 0)   return "Parent window that owns the popup.";
    if (strcmp(pname, "root") == 0)         return "Root container node to mount children into.";
    if (strcmp(pname, "parent") == 0)       return "Parent container node or parent scope.";
    if (strcmp(pname, "node") == 0)         return "Target retained scene node handle.";
    if (strcmp(pname, "child") == 0)        return "Child node handle.";
    if (strcmp(pname, "scope") == 0)        return "Reactive scope handle.";
    if (strcmp(pname, "sig") == 0 || strcmp(pname, "s") == 0) return "Reactive signal handle.";
    if (strcmp(pname, "str_sig") == 0)      return "Reactive UTF-8 string signal.";
    if (strcmp(pname, "rgba_sig") == 0)     return "Reactive RGBA color signal.";
    if (strcmp(pname, "f32_sig") == 0)      return "Reactive float signal.";
    if (strcmp(pname, "bool_sig") == 0)     return "Reactive boolean signal.";
    if (strcmp(pname, "cond_sig") == 0)     return "Boolean signal controlling which branch mounts.";
    if (strcmp(pname, "dep_sig") == 0)      return "Signal whose changes trigger a clean scope remount.";
    if (strcmp(pname, "key_sig") == 0)      return "Integer signal selecting the active branch.";
    if (strcmp(pname, "list_sig") == 0)     return "Pointer signal pointing to list backing data.";
    if (strcmp(pname, "active_sig") == 0)   return "Optional bool signal pausing updates when false.";
    if (strcmp(pname, "total_count_sig") == 0) return "Reactive int32 signal holding total row count.";
    if (strcmp(pname, "scroll_parent") == 0)   return "Scrollable container hosting virtualized rows.";
    if (strcmp(pname, "row_height_rem") == 0)  return "Fixed height of each virtualized row in rem.";
    if (strcmp(pname, "overscan") == 0)     return "Extra rows kept mounted above and below the viewport.";
    if (strcmp(pname, "doc") == 0)          return "Target gap-buffer document handle.";
    if (strcmp(pname, "act") == 0)          return "Target scope-owned ig_action_t mutation handle.";
    if (strcmp(pname, "req") == 0)          return "Value-type async request completion handle.";
    if (strcmp(pname, "arg") == 0)          return "Optional payload argument passed to the action runner and rollback hooks.";
    if (strcmp(pname, "res") == 0)          return "Target scope-owned ig_resource_t async data handle.";
    if (strcmp(pname, "ch") == 0)           return "Target scope-owned ig_channel_t duplex wire channel.";
    if (strcmp(pname, "tp") == 0)           return "Transport vtable implementing connect, send_raw, close, and destroy.";
    if (strcmp(pname, "req_id") == 0)       return "Monotonic non-zero RPC correlation identifier.";
    if (strcmp(pname, "trace_ndjson") == 0) return "Recorded NDJSON trace text driving replay connect, match, and stream frames.";
    if (strcmp(pname, "trace_len") == 0)    return "Byte length of trace_ndjson.";
    if (strcmp(pname, "chaos_cfg") == 0)    return "Optional deterministic network chaos settings (NULL inherits context chaos).";
    if (strcmp(pname, "event_key") == 0)    return "Monotonic event identifier used to deduplicate toasts across window remounts.";
    if (strcmp(pname, "bank") == 0)         return "Fixed-capacity multi-channel stream smoother bank (up to 64 channels).";
    if (strcmp(pname, "dt_sec") == 0)       return "Elapsed frame delta time in seconds (clamped safely internally).";
    if (strcmp(pname, "acc") == 0)          return "Wrap-safe monotonic phase integrator state.";
    if (strcmp(pname, "phase_io") == 0)     return "In/out pointer to the current wrapped shader phase in radians.";
    if (strcmp(pname, "mod_val") == 0)      return "Non-negative audio or telemetry modulation value scaling phase speed.";
    if (strcmp(pname, "agent") == 0)        return "Target scope-owned ig_agent_t controller.";
    if (strcmp(pname, "req_token") == 0)    return "Monotonic uint64 request generation token matching ig_agent_active_token().";
    if (strcmp(pname, "endpoint") == 0)     return "OpenAI-compatible completions endpoint URL.";
    if (strcmp(pname, "model") == 0)        return "Model identifier sent in serialized completion payloads.";
    if (strcmp(pname, "prompt") == 0 || strcmp(pname, "user_prompt") == 0) return "UTF-8 prompt text.";
    if (strcmp(pname, "extra_context") == 0) return "Optional context appended to the user turn payload without cluttering visible chat text.";
    if (strcmp(pname, "chunk") == 0)        return "Incoming SSE, NDJSON, or JSON byte slice.";
    if (strcmp(pname, "err_msg") == 0)      return "Human-readable transport or server error message.";
    if (strcmp(pname, "call_id") == 0)      return "Tool call identifier passed to ig_agent_tool_exec_fn.";
    if (strcmp(pname, "result_json") == 0)  return "RFC 8259 JSON string returned as the tool execution output.";
    if (strcmp(pname, "turn_idx") == 0)     return "Zero-based conversation turn index.";
    if (strcmp(pname, "step_idx") == 0)     return "Zero-based tool-step index within a turn.";
    if (strcmp(pname, "state") == 0)        return "Tool-step execution state (ACTIVE, DONE, WARN, or ERROR).";
    if (strcmp(pname, "metric") == 0)       return "Optional right-aligned monospace metric badge text.";
    if (strcmp(pname, "code_title") == 0)   return "Header title displayed on an expandable code drawer.";
    if (strcmp(pname, "code_text") == 0)    return "Source code payload displayed inside a tool-step code drawer.";
    if (strcmp(pname, "expanded") == 0)     return "True to expand the code drawer, false to collapse it.";
    if (strcmp(pname, "streaming") == 0)    return "True for live pin-to-bottom streaming code view, false for syntax-highlighted IG_CODE_BLOCK.";
    if (strcmp(pname, "json") == 0)         return "UTF-8 JSON object string to inspect.";
    if (strcmp(pname, "out_buf") == 0)      return "Growable ig_str_buf_t receiving unescaped or escaped UTF-8 output.";
    if (strcmp(pname, "out_val") == 0)      return "Output pointer receiving the parsed 32-bit integer.";
    if (strcmp(pname, "spec") == 0)         return "Designated-initializer configuration struct.";
    if (strcmp(pname, "desc") == 0)         return "Configuration descriptor struct.";
    if (strcmp(pname, "in") == 0)           return "Layout input struct (Flexbox, Grid, sizing, scroll).";
    if (strcmp(pname, "style") == 0)        return "Visual style struct (fill, border, shadow, blur).";
    if (strcmp(pname, "kind") == 0)         return "Retained node kind (box, text, icon, vector, shader).";
    if (strcmp(pname, "role") == 0)         return "Semantic accessibility role enum.";
    if (strcmp(pname, "state_mask") == 0)   return "Bitmask of IG_A11Y_STATE_* flags.";
    if (strcmp(pname, "on") == 0)           return "True to set the state bits, false to clear them.";
    if (strcmp(pname, "level") == 0)        return "Semantic heading level (1 through 6).";
    if (strcmp(pname, "display") == 0)      return "Display mode (IG_DISPLAY_FLEX, GRID, or NONE).";
    if (strcmp(pname, "spans") == 0)        return "Array of inline styled ig_text_span_t runs.";
    if (strcmp(pname, "ud") == 0)           return "Opaque user data pointer forwarded to callbacks.";
    if (strcmp(pname, "fn") == 0 || strcmp(pname, "cb") == 0) return "Callback function pointer.";
    if (strcmp(pname, "mount_then") == 0)   return "Mount callback invoked when condition is true.";
    if (strcmp(pname, "mount_else") == 0)   return "Optional mount callback invoked when condition is false.";
    if (strcmp(pname, "mount_fn") == 0)     return "Mount callback invoked inside the branch's owned scope.";
    if (strcmp(pname, "mount_row") == 0)    return "Row mount callback invoked once per unique 64-bit key.";
    if (strcmp(pname, "count_fn") == 0)     return "Callback returning the current item count.";
    if (strcmp(pname, "key_fn") == 0)       return "Callback returning a stable 64-bit key per item.";
    if (strcmp(pname, "initial") == 0 || strcmp(pname, "initial_utf8") == 0) return "Initial value stored on creation.";
    if (strcmp(pname, "v") == 0 || strcmp(pname, "val") == 0 || strcmp(pname, "all") == 0) return "Value or numeric extent.";
    if (strcmp(pname, "size") == 0)         return "Allocation size in bytes.";
    if (strcmp(pname, "count") == 0)        return "Element or item count.";
    if (strcmp(pname, "capacity") == 0)     return "Number of slots to pre-allocate.";
    if (strcmp(pname, "alloc") == 0)        return "Pluggable memory allocator (e.g. ig_alloc_default()).";
    if (strcmp(pname, "out") == 0)          return "Output buffer populated by the call.";
    if (strcmp(pname, "out_w") == 0)        return "Optional output pointer receiving logical width.";
    if (strcmp(pname, "out_h") == 0)        return "Optional output pointer receiving logical height.";
    if (strcmp(pname, "out_local_pt") == 0) return "Optional output receiving local coordinates inside the hit node.";
    if (strcmp(pname, "rep") == 0)          return "Audit report collecting detected issues.";
    if (strcmp(pname, "tok") == 0)          return "Active semantic token table.";
    if (strcmp(pname, "theme") == 0)        return "Theme palette record.";
    if (strcmp(pname, "preset") == 0)       return "Built-in theme preset enum.";
    if (strcmp(pname, "is_dark") == 0)      return "True for dark palette, false for light palette.";
    if (strcmp(pname, "enabled") == 0)      return "True to enable, false to disable.";
    if (strcmp(pname, "force") == 0)        return "Force full recompilation even if no nodes are dirty.";
    if (strcmp(pname, "fmt") == 0)          return "printf-style format string.";
    if (strcmp(pname, "text") == 0 || strcmp(pname, "str") == 0 || strcmp(pname, "utf8") == 0) return "UTF-8 text string.";
    if (strcmp(pname, "len") == 0)          return "Byte length of the UTF-8 buffer.";
    if (strcmp(pname, "line") == 0)         return "Single line of source text to tokenize.";
    if (strcmp(pname, "lang") == 0)         return "Built-in language enum (IG_LANG_C11, JSON, SH).";
    if (strcmp(pname, "name") == 0)         return "Language or identifier name string.";
    if (strcmp(pname, "name_str") == 0)     return "Unique string literal hashed to a 64-bit context key.";
    if (strcmp(pname, "label") == 0)        return "Human-readable accessible label string.";
    if (strcmp(pname, "title") == 0)        return "Window or document title string.";
    if (strcmp(pname, "hash") == 0 || strcmp(pname, "route") == 0) return "URL hash route string (e.g. \"#/docs/api\").";
    if (strcmp(pname, "url") == 0)          return "Validated http:// or https:// URL string.";
    if (strcmp(pname, "color") == 0)        return "sRGB RGBA color value.";
    if (strcmp(pname, "opacity") == 0)      return "Opacity multiplier in [0.0..1.0].";
    if (strcmp(pname, "w") == 0 || strcmp(pname, "h") == 0) return "Logical extent or flex weight.";
    if (strcmp(pname, "x") == 0 || strcmp(pname, "y") == 0) return "Logical coordinate or padding extent.";
    if (strcmp(pname, "dx") == 0 || strcmp(pname, "dy") == 0) return "Scroll delta in logical pixels.";
    if (strcmp(pname, "dpi_scale") == 0)    return "Monitor HiDPI scale factor (e.g. 1.0, 1.25, 2.0).";
    if (strcmp(pname, "avail_w") == 0)      return "Available width in logical pixels.";
    if (strcmp(pname, "rem_val") == 0)      return "Length in rem units.";
    if (strcmp(pname, "base_font_px") == 0) return "Root font size in logical pixels (10..36 px).";
    if (strcmp(pname, "zoom") == 0)         return "Runtime font zoom multiplier (0.5..2.5).";
    if (strcmp(pname, "bp") == 0)           return "Responsive breakpoint threshold (IG_BP_XS..IG_BP_XL).";
    if (strcmp(pname, "delay_ms") == 0)     return "Delay before firing in milliseconds.";
    if (strcmp(pname, "interval_ms") == 0)  return "Repeating interval in milliseconds.";
    if (strcmp(pname, "duration_ms") == 0)  return "Display duration before auto-dismiss (ms).";
    if (strcmp(pname, "touch_id") == 0)     return "OS or browser touch-point identifier (e.g. PointerEvent.pointerId / wl_touch id).";
    if (strcmp(pname, "time_ms") == 0)      return "Monotonic event timestamp in milliseconds.";
    if (strcmp(pname, "tone") == 0)         return "Semantic tone (Accent, Success, Warning, Danger).";
    if (strcmp(pname, "type") == 0)         return "Event type to listen for (e.g. IG_EV_CLICK).";
    if (strcmp(pname, "capture") == 0)      return "True for top-down capture phase, false for bubble phase.";
    if (strcmp(pname, "argc") == 0)         return "Command-line argument count from main().";
    if (strcmp(pname, "argv") == 0)         return "Command-line argument vector from main().";
    if (strcmp(pname, "key") == 0)          return "64-bit context key created via IG_CONTEXT_KEY().";
    if (strcmp(pname, "value") == 0 || strcmp(pname, "payload") == 0) return "Opaque data pointer passed to consumer.";
    if (strcmp(pname, "target") == 0)       return "Target node or numeric animation target.";
    if (strcmp(pname, "prop") == 0)         return "Paint-only visual property to animate.";
    if (strcmp(pname, "cfg") == 0)          return "Spring stiffness/damping configuration.";
    if (strcmp(pname, "modal_root") == 0)   return "Dialog container inside which Tab focus cycles.";
    if (strcmp(pname, "restore_focus") == 0) return "Node to refocus when the modal closes.";
    if (strcmp(pname, "backend") == 0)      return "Platform adapter vtable pointer.";
    if (strcmp(pname, "loader_or_null") == 0) return "Optional host callback to override default theme colors.";
    if (strcmp(pname, "id") == 0 && ptype && strstr(ptype, "char")) return "Stable string key identifying the Workbench A/B review group.";
    if (strcmp(pname, "id") == 0)           return "Numeric command ID passed to the callback.";
    if (strcmp(pname, "sh") == 0 || strcmp(pname, "shader") == 0) return "Registered custom GPU fragment shader handle.";
    if (strcmp(pname, "sub") == 0)          return "Active display-rate frame subscription handle.";
    if (strcmp(pname, "st") == 0)           return "Wheel stepper state struct.";
    if (strcmp(pname, "threshold_px") == 0) return "Smooth touchpad pixel distance required to emit one discrete step.";
    if (strcmp(pname, "horizontal") == 0)   return "True to step horizontal wheel axis, false for vertical axis.";
    if (strcmp(pname, "g") == 0 && ptype && strstr(ptype, "drag_gesture")) return "Drag gesture recognizer state struct.";
    if (strcmp(pname, "slop_px") == 0)      return "Movement distance in logical px before drag activation or long-press cancel.";
    if (strcmp(pname, "axis_mode") == 0)    return "Drag axis-lock constraint mode (FREE, LOCK_X, LOCK_Y, or AUTO).";
    if (strcmp(pname, "lp") == 0)           return "Long-press recognizer state struct.";
    if (strcmp(pname, "hold_ms") == 0)      return "Hold duration in milliseconds before long-press fires.";
    if (strcmp(pname, "now_ms") == 0)       return "Current monotonic timestamp in milliseconds.";
    if (strcmp(pname, "p") == 0 && ptype && strstr(ptype, "pinch")) return "Two-finger pinch-zoom recognizer state struct.";
    if (strcmp(pname, "ev") == 0)           return "Input event payload delivered by the core event router.";
    if (strcmp(pname, "before_bytes") == 0) return "UTF-8 byte count to delete immediately before the cursor.";
    if (strcmp(pname, "after_bytes") == 0)  return "UTF-8 byte count to delete immediately after the cursor.";
    if (strcmp(pname, "v120_x") == 0 || strcmp(pname, "v120_y") == 0) return "Raw Wayland axis_value120 delta (+/-120 per discrete detent).";
    if (strcmp(pname, "source") == 0)       return "Wheel input source classification (mouse, touchpad, or continuous).";
    if (strcmp(pname, "smooth") == 0)       return "True for high-resolution smooth touchpad scroll deltas.";
    if (strcmp(pname, "utf8_text") == 0)    return "Optional UTF-8 text string produced by the key event.";
    if (strcmp(pname, "avail_h") == 0)      return "Available height constraint in logical pixels.";
    if (strcmp(pname, "fit_w") == 0)        return "True to compute snug natural content width.";
    if (strcmp(pname, "fit_h") == 0)        return "True to compute snug natural content height.";
    if (strcmp(pname, "out_rect") == 0)     return "Output pointer receiving the resolved logical pixel rectangle.";
    if (strcmp(pname, "sans_ascent_em") == 0 || strcmp(pname, "sans_descent_em") == 0 ||
        strcmp(pname, "mono_ascent_em") == 0 || strcmp(pname, "mono_descent_em") == 0)
        return "Font metric ratio in em units for exact baseline alignment.";
    if (strcmp(pname, "scale") == 0)        return "Offscreen render resolution multiplier in [0.25..1.0].";
    if (strcmp(pname, "target_fps") == 0)   return "Target display frame rate used by Dynamic Resolution Scaling.";
    if (strcmp(pname, "min_scale") == 0)    return "Minimum resolution scale floor [0.25..1.0] for Dynamic Resolution Scaling.";
    if (strcmp(pname, "fallback_idx") == 0) return "Default option index returned immediately in shipping builds (typically 0).";
    if (strcmp(pname, "category") == 0)     return "Grouping label shown in the Command Palette.";
    if (strcmp(pname, "shortcut") == 0)     return "Optional shortcut hint string (e.g. \"Ctrl+K\").";
    if (strcmp(pname, "message") == 0)      return "Toast notification message text.";
    if (strcmp(pname, "mgr") == 0)          return "Window overlay manager handle.";
    if (strcmp(pname, "pal") == 0)          return "Command Palette handle.";
    if (strcmp(pname, "plan") == 0)         return "Output render plan populated by compilation.";
    if (strcmp(pname, "params") == 0)       return "Array of custom float uniforms uploaded to u_params.";
    if (strcmp(pname, "float_count") == 0)  return "Number of float uniforms (up to 96).";
    if (strcmp(pname, "ic") == 0 || strcmp(pname, "icon") == 0) return "Built-in 24x24 vector icon enum.";
    if (strcmp(pname, "c1x") == 0 || strcmp(pname, "c1y") == 0) return "First cubic Bezier control point coordinate.";
    if (strcmp(pname, "c2x") == 0 || strcmp(pname, "c2y") == 0) return "Second cubic Bezier control point coordinate.";
    if (strcmp(pname, "out_tracks") == 0)   return "Output array receiving parsed CSS Grid tracks.";
    if (strcmp(pname, "out_count") == 0)    return "Output pointer receiving parsed track count.";
    if (strcmp(pname, "out_auto_fit") == 0) return "Output flag set true when repeat(auto-fit, ...) is used.";
    if (strcmp(pname, "out_auto_fit_track") == 0) return "Output track spec for auto-fit columns.";
    if (strcmp(pname, "in_block_comment") == 0) return "True if line starts inside a /* ... */ block comment.";
    if (strcmp(pname, "out_in_block_comment") == 0) return "Output block-comment state at end of line.";
    if (strcmp(pname, "out_spans") == 0)    return "Output array receiving highlighted text spans.";
    if (strcmp(pname, "T") == 0)            return "C struct type to allocate zero-initialized inside the active scope.";
    if (strcmp(pname, "t") == 0)            return "Top padding extent in rem.";
    if (strcmp(pname, "r") == 0)            return "Right padding extent in rem.";
    if (strcmp(pname, "l") == 0)            return "Left padding extent in rem.";
    if (strcmp(pname, "b") == 0 && (!ptype || !strstr(ptype, "rgba"))) return "Bottom padding extent in rem.";
    if (strcmp(pname, "fields") == 0)       return "Optional C11 designated initializers wrapped automatically into a compound literal.";
    if (strcmp(pname, "max_spans") == 0)    return "Capacity of out_spans array.";
    if (strcmp(pname, "km") == 0)           return "Scoped ig_keymap_t command registry handle.";
    if (strcmp(pname, "cmd_id") == 0)       return "Non-zero command identifier registered in the keymap.";
    if (strcmp(pname, "chord") == 0)        return "Portable shortcut chord string (e.g. \"Ctrl+S\", \"Alt+Up\", \"F2\").";
    if (strcmp(pname, "out_key") == 0)      return "Output pointer receiving the parsed key code.";
    if (strcmp(pname, "out_mods") == 0)     return "Output pointer receiving the parsed IG_MOD_* modifier bitmask.";
    if (strcmp(pname, "cmd_ids") == 0)      return "Array of command IDs (0 inserts a visual separator).";
    if (strcmp(pname, "out_items") == 0)    return "Output array populated with ig_menu_item_t entries.";
    if (strcmp(pname, "cap") == 0)          return "Maximum output buffer or array capacity.";
    if (strcmp(pname, "sel") == 0)          return "Scope-owned ig_selection_t multi-selection controller.";
    if (strcmp(pname, "mode") == 0)         return "Configuration or selection mode enum.";
    if (strcmp(pname, "index") == 0)        return "Zero-based item or cell index.";
    if (strcmp(pname, "total_count") == 0)  return "Total number of items in the backing collection.";
    if (strcmp(pname, "key_at") == 0)       return "Callback returning the stable 64-bit key for an item index.";
    if (strcmp(pname, "mods") == 0)         return "Keyboard modifier bitmask (IG_MOD_CTRL, IG_MOD_SHIFT, etc.).";
    if (strcmp(pname, "slice") == 0)        return "Opaque IG_FOR_SLICE runtime handle passed to row mount callbacks.";
    if (strcmp(pname, "index_sig") == 0)    return "Reactive i32 signal tracking the item's live index inside the slice.";
    if (strcmp(pname, "vg") == 0)           return "Virtualized 2D grid runtime controller handle.";
    if (strcmp(pname, "vp") == 0)           return "2D pan/zoom viewport camera controller.";
    if (strcmp(pname, "min_zoom") == 0)     return "Minimum allowed camera zoom scale (e.g. 0.25).";
    if (strcmp(pname, "max_zoom") == 0)     return "Maximum allowed camera zoom scale (e.g. 8.0).";
    if (strcmp(pname, "change_sig") == 0)   return "Reactive i32 signal incremented on pan/zoom for 0-layout repaints.";
    if (strcmp(pname, "local_x") == 0 || strcmp(pname, "local_y") == 0) return "Canvas-local anchor coordinate in logical pixels.";
    if (strcmp(pname, "factor") == 0)       return "Multiplicative zoom factor (e.g. 1.25 to zoom in, 0.8 to zoom out).";
    if (strcmp(pname, "world_pt") == 0)     return "Point in world-space coordinates.";
    if (strcmp(pname, "local_pt") == 0)     return "Point in canvas-local screen pixel coordinates.";
    if (strcmp(pname, "world_bounds") == 0) return "World-space bounding box to frame inside the canvas.";
    if (strcmp(pname, "canvas_size") == 0)  return "Current canvas rectangle in logical pixels.";
    if (strcmp(pname, "pad_px") == 0)       return "Inner margin in logical pixels around fitted world bounds.";
    if (strcmp(pname, "sx") == 0 || strcmp(pname, "sy") == 0) return "2D scale factor along the X or Y axis.";
    if (strcmp(pname, "alpha") == 0)        return "Opacity factor in [0.0..1.0].";
    if (strcmp(pname, "local_rect") == 0 || strcmp(pname, "rect") == 0) return "Rectangle in the current painter coordinate space.";
    if (strcmp(pname, "radius") == 0)       return "Per-corner rounding radii (ig_radii_t).";
    if (strcmp(pname, "fill") == 0)         return "Fill sRGB RGBA color.";
    if (strcmp(pname, "border_w") == 0)     return "Stroke border width in logical pixels (0 for no border).";
    if (strcmp(pname, "border_color") == 0) return "Border stroke sRGB RGBA color.";
    if (strcmp(pname, "inner_rim") == 0)    return "Top inner specular rim intensity in [0..1] (0 disables).";
    if (strcmp(pname, "angle_deg") == 0)    return "Linear gradient angle in degrees.";
    if (strcmp(pname, "stops") == 0)        return "Array of gradient color stops.";
    if (strcmp(pname, "stop_count") == 0)   return "Number of gradient stops in stops[].";
    if (strcmp(pname, "ox") == 0 || strcmp(pname, "oy") == 0) return "Shadow offset in logical pixels.";
    if (strcmp(pname, "blur") == 0)         return "Gaussian shadow blur radius in logical pixels.";
    if (strcmp(pname, "spread") == 0)       return "Shadow spread expansion in logical pixels.";
    if (strcmp(pname, "width") == 0)        return "Vector stroke width in logical pixels.";
    if (strcmp(pname, "dash_len") == 0)     return "Length of each drawn dash segment.";
    if (strcmp(pname, "gap_len") == 0)      return "Length of each empty gap between dashes.";
    if (strcmp(pname, "phase_offset") == 0) return "Starting dash pattern offset for marching-ants animation.";
    if (strcmp(pname, "p0") == 0 || strcmp(pname, "p1") == 0) return "Curve start or end endpoint.";
    if (strcmp(pname, "c") == 0)            return "Quadratic Bezier control point.";
    if (strcmp(pname, "cx") == 0 || strcmp(pname, "cy") == 0) return "Center coordinate of the circle or arc.";
    if (strcmp(pname, "a0_rad") == 0 || strcmp(pname, "a1_rad") == 0) return "Start or end angle in radians.";
    if (strcmp(pname, "stroke_w") == 0)     return "Outline stroke width (0 for no stroke).";
    if (strcmp(pname, "stroke_color") == 0) return "Outline stroke RGBA color.";
    if (strcmp(pname, "pts") == 0)          return "Array of 2D vertex points.";
    if (strcmp(pname, "closed") == 0)       return "True to close the polyline back to the first vertex.";
    if (strcmp(pname, "pos") == 0)          return "2D text anchor position.";
    if (strcmp(pname, "align") == 0)        return "Horizontal text alignment (IG_ALIGN_START, CENTER, or END).";
    if (strcmp(pname, "weight") == 0)       return "Font weight constant (IG_FONT_WEIGHT_REGULAR..BOLD).";
    if (strcmp(pname, "image") == 0 || strcmp(pname, "img") == 0) return "Uploaded GPU ig_image_t texture handle.";
    if (strcmp(pname, "image_sig") == 0 || strcmp(pname, "image_b_sig") == 0) return "Reactive i32 signal storing an ig_image_t GPU texture handle.";
    if (strcmp(pname, "fit") == 0)          return "Image aspect-ratio fit mode (CONTAIN, COVER, or FILL).";
    if (strcmp(pname, "tint") == 0)         return "Multiplicative RGBA color tint.";
    if (strcmp(pname, "hit_id") == 0)       return "Non-zero 64-bit application identifier reported to on_hit.";
    if (strcmp(pname, "cursor") == 0)       return "Pointer cursor shown when hovering this hit region.";
    if (strcmp(pname, "tooltip") == 0)      return "Optional hover tooltip text (copied safely by painter).";
    if (strcmp(pname, "canvas_node") == 0)  return "Retained IG_CANVAS_2D node handle.";
    if (strcmp(pname, "prefs") == 0)        return "Open ig_prefs_t persistent preference store handle.";
    if (strcmp(pname, "default_val") == 0)  return "Fallback value used when the preference key is not yet stored.";
    if (strcmp(pname, "duration_sec") == 0) return "Transition duration in seconds.";
    if (strcmp(pname, "ease") == 0)         return "Easing curve enum (ig_ease_t).";
    if (strcmp(pname, "find") == 0)         return "Per-window ig_find_t Find-in-Page controller.";
    if (strcmp(pname, "query") == 0)        return "UTF-8 search query string.";
    if (strcmp(pname, "source") == 0)       return "External virtualized search/reveal source callbacks.";
    if (strcmp(pname, "src_sig") == 0)      return "Source reactive signal formatted into a string memo.";
    if (strcmp(pname, "ap") == 0)           return "Standard C va_list of printf format arguments.";
    return "Parameter value.";
}

static void parse_param_list(api_sym_t *sym, const char *plist) {
    sym->param_count = 0;
    if (!plist) return;
    char buf[MAX_SIG_LEN];
    snprintf(buf, sizeof(buf), "%s", plist);
    trim_ws(buf);
    if (buf[0] == '\0' || strcmp(buf, "void") == 0) return;

    int depth = 0;
    char *start = buf;
    for (char *p = buf; ; p++) {
        if (*p == '(') depth++;
        else if (*p == ')' && depth > 0) depth--;
        if ((*p == ',' && depth == 0) || *p == '\0') {
            char saved = *p;
            *p = '\0';
            char item[160];
            collapse_ws(start, item, sizeof(item));
            if (item[0] && strcmp(item, "...") != 0 && sym->param_count < MAX_PARAMS) {
                api_param_t *ap = &sym->params[sym->param_count++];
                memset(ap, 0, sizeof(*ap));
                /* Split into type + trailing identifier name */
                size_t len = strlen(item);
                size_t end = len;
                if (end > 0u && item[end - 1u] == ']') {
                    while (end > 0u && item[end - 1u] != '[') end--;
                    if (end > 0u && item[end - 1u] == '[') end--;
                }
                size_t name_end = end;
                while (end > 0u && (isalnum((unsigned char)item[end - 1u]) || item[end - 1u] == '_')) {
                    end--;
                }
                if (end < name_end && end > 0u) {
                    size_t nlen = name_end - end;
                    if (nlen >= sizeof(ap->name)) nlen = sizeof(ap->name) - 1u;
                    memcpy(ap->name, item + end, nlen);
                    ap->name[nlen] = '\0';

                    size_t tlen = end;
                    while (tlen > 0u && isspace((unsigned char)item[tlen - 1u])) tlen--;
                    if (tlen >= sizeof(ap->type)) tlen = sizeof(ap->type) - 1u;
                    memcpy(ap->type, item, tlen);
                    ap->type[tlen] = '\0';
                } else {
                    snprintf(ap->name, sizeof(ap->name), "%.79s", item);
                    snprintf(ap->type, sizeof(ap->type), "%s", "arg");
                }
                snprintf(ap->desc, sizeof(ap->desc), "%s", param_desc_for(ap->name, ap->type));
            }
            if (saved == '\0') break;
            start = p + 1;
        }
    }
}

static bool sym_exists(const char *name) {
    for (int i = 0; i < g_sym_count; i++) {
        if (strcmp(g_syms[i].name, name) == 0) return true;
    }
    return false;
}

static bool is_clean_doc_comment(const char *c) {
    if (!c || strlen(c) < 18u) return false;
    if (strstr(c, "====") != NULL || strstr(c, "----") != NULL) return false;
    if (strstr(c, "Layout:") != NULL && strlen(c) > 200u) return false;
    return true;
}

static void register_symbol(const char *name, api_kind_t kind, const char *hdr_file,
                            const char *signature, const char *plist, const char *doc_comment) {
    if (!name || !name[0] || g_sym_count >= MAX_SYMS) return;
    const curated_meta_t *cm = find_curated(name);
    if (!cm) return;
    if (sym_exists(name)) return;

    api_sym_t *s = &g_syms[g_sym_count++];
    memset(s, 0, sizeof(*s));
    snprintf(s->name, sizeof(s->name), "%s", name);
    s->kind = kind;
    snprintf(s->header_file, sizeof(s->header_file), "%s", hdr_file);
    if (strcmp(hdr_file, "igni.h") == 0) {
        snprintf(s->header, sizeof(s->header), "<igni/igni.h>");
    } else if (strcmp(hdr_file, "short.h") == 0) {
        snprintf(s->header, sizeof(s->header), "<igni/short.h>");
    } else {
        snprintf(s->header, sizeof(s->header), "<igni/core/%s>", hdr_file);
    }

    const char *cat = NULL;
    const char *chap = NULL;
    default_cat_and_chapter(hdr_file, &cat, &chap);
    if (cm->cat_override)     cat  = cm->cat_override;
    if (cm->chapter_override) chap = cm->chapter_override;
    snprintf(s->category, sizeof(s->category), "%s", cat);
    s->cat_order = category_order(cat);
    snprintf(s->chapter_slug, sizeof(s->chapter_slug), "%s", chap);

    snprintf(s->signature, sizeof(s->signature), "%s", signature);

    char hdr_copy[MAX_HDR_LEN];
    snprintf(hdr_copy, sizeof(hdr_copy), "%s", s->header);
    /* Prefer crisp curated summary (never broken comment fragments), falling back to clean header doc */
    if (cm->fallback_desc && cm->fallback_desc[0]) {
        snprintf(s->summary, sizeof(s->summary), "%s", cm->fallback_desc);
    } else if (is_clean_doc_comment(doc_comment)) {
        snprintf(s->summary, sizeof(s->summary), "%s", doc_comment);
    } else {
        snprintf(s->summary, sizeof(s->summary), "Public Igni C11 symbol declared in %s.", hdr_copy);
    }

    if (kind == KIND_FUNC || kind == KIND_MACRO) {
        parse_param_list(s, plist);
    }
    s->related[0] = -1;
    s->related[1] = -1;
    s->related[2] = -1;
}

/* ==================== Pure-C11 Header Parser ==================== */

static char *read_whole_file(const char *path, size_t *out_len) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 0 || sz > 4 * 1024 * 1024) { fclose(fp); return NULL; }
    rewind(fp);
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return NULL; }
    size_t rd = fread(buf, 1u, (size_t)sz, fp);
    buf[rd] = '\0';
    fclose(fp);
    if (out_len) *out_len = rd;
    return buf;
}

static void clean_comment_block(const char *raw, char *out, size_t cap) {
    char tmp[1024];
    size_t j = 0u;
    const char *p = raw;
    if (p[0] == '/' && p[1] == '*') p += 2;
    else if (p[0] == '/' && p[1] == '/') p += 2;
    while (*p && j + 1u < sizeof(tmp)) {
        if (p[0] == '*' && p[1] == '/') break;
        if (*p == '\n' || *p == '\r') {
            tmp[j++] = ' ';
            p++;
            while (*p == ' ' || *p == '\t' || *p == '*') p++;
            continue;
        }
        tmp[j++] = *p++;
    }
    tmp[j] = '\0';
    collapse_ws(tmp, out, cap);
}

static const char *friendly_variadic_params(const char *mname) {
    if (strcmp(mname, "IG_TEXT") == 0)      return "const char *str, const ig_text_t *spec";
    if (strcmp(mname, "IG_TEXT_BIND") == 0) return "ig_sig_t str_sig, const ig_text_t *spec";
    if (strcmp(mname, "IG_TEXT_SIG") == 0)  return "ig_sig_t str_sig, const ig_text_t *spec";
    if (strcmp(mname, "IG_ICON") == 0)      return "ig_icon_t icon, const ig_icon_spec_t *spec";
    if (strcmp(mname, "IG_IMAGE") == 0)     return "uint32_t img_id, const ig_image_spec_t *spec";
    if (strcmp(mname, "IG_BOX") == 0)       return "const ig_box_t *spec";
    if (strcmp(mname, "IG_ROW") == 0)       return "const ig_row_t *spec";
    if (strcmp(mname, "IG_COL") == 0)       return "const ig_col_t *spec";
    if (strcmp(mname, "IG_GRID") == 0)      return "const ig_grid_t *spec";
    if (strcmp(mname, "IG_SCROLL") == 0)    return "const ig_scroll_t *spec";
    if (strcmp(mname, "IG_CARD") == 0)      return "const ig_card_t *spec";
    if (strcmp(mname, "IG_BUTTON") == 0)    return "const ig_btn_t *spec";
    if (strcmp(mname, "IG_ICON_BUTTON") == 0) return "const ig_icon_btn_t *spec";
    if (strcmp(mname, "IG_BADGE") == 0)     return "const ig_badge_t *spec";
    if (strcmp(mname, "IG_CHIP_FLOW") == 0) return "const ig_chip_flow_t *spec";
    if (strcmp(mname, "IG_CHECKBOX") == 0)  return "const ig_checkbox_t *spec";
    if (strcmp(mname, "IG_TOGGLE_SWITCH") == 0) return "const ig_switch_t *spec";
    if (strcmp(mname, "IG_RADIO_GROUP") == 0)   return "const ig_radio_group_t *spec";
    if (strcmp(mname, "IG_SLIDER") == 0)    return "const ig_slider_t *spec";
    if (strcmp(mname, "IG_SLIDER_V") == 0)  return "const ig_slider_v_t *spec";
    if (strcmp(mname, "IG_TABS") == 0)      return "const ig_tabs_t *spec";
    if (strcmp(mname, "IG_SEGMENTED") == 0) return "const ig_segmented_t *spec";
    if (strcmp(mname, "IG_SELECT") == 0)    return "const ig_select_t *spec";
    if (strcmp(mname, "IG_PROGRESS_BAR") == 0)  return "const ig_progress_t *spec";
    if (strcmp(mname, "IG_PROGRESS_RING") == 0) return "const ig_progress_ring_t *spec";
    if (strcmp(mname, "IG_ACCORDION") == 0) return "const ig_accordion_t *spec";
    if (strcmp(mname, "IG_BREADCRUMBS") == 0) return "const ig_breadcrumbs_t *spec";
    if (strcmp(mname, "IG_NAV_MENU") == 0)  return "const ig_nav_menu_spec_t *spec";
    if (strcmp(mname, "IG_CODE_BLOCK") == 0) return "const ig_code_block_t *spec";
    if (strcmp(mname, "IG_SHELL_CMD") == 0) return "const ig_shell_cmd_t *spec";
    if (strcmp(mname, "IG_PROSE") == 0)     return "const ig_prose_t *spec";
    if (strcmp(mname, "IG_TEXTAREA") == 0)  return "const ig_textarea_t *spec";
    if (strcmp(mname, "IG_SPLIT_PANE") == 0) return "const ig_split_pane_t *spec";
    if (strcmp(mname, "IG_KV_ROW") == 0)    return "const ig_kv_row_t *spec";
    if (strcmp(mname, "IG_TABLE") == 0)     return "const ig_table_t *spec";
    if (strcmp(mname, "IG_SPARKLINE") == 0) return "const ig_sparkline_t *spec";
    if (strcmp(mname, "IG_SHADER_CANVAS") == 0)       return "const ig_shader_canvas_spec_t *spec";
    if (strcmp(mname, "IG_SHADER_CANVAS_IN") == 0)    return "ig_ctx_t *ctx, ig_node_t parent, const ig_shader_canvas_spec_t *spec";
    if (strcmp(mname, "IG_SHADER_PLAYGROUND") == 0)           return "const ig_shader_playground_t *spec";
    if (strcmp(mname, "IG_SHADER_PLAYGROUND_IN") == 0)        return "ig_ctx_t *ctx, ig_node_t parent, const ig_shader_playground_t *spec";
    if (strcmp(mname, "IG_SHADER_PLAYGROUND_EDITOR") == 0)    return "const ig_shader_playground_t *spec";
    if (strcmp(mname, "IG_SHADER_PLAYGROUND_EDITOR_IN") == 0) return "ig_ctx_t *ctx, ig_node_t parent, const ig_shader_playground_t *spec";
    if (strcmp(mname, "IG_VLIST") == 0)     return "const ig_vlist_t *spec";
    if (strcmp(mname, "IG_VGRID") == 0)     return "const ig_vgrid_t *spec";
    if (strcmp(mname, "IG_FOR_SLICE") == 0) return "const ig_for_slice_t *spec";
    if (strcmp(mname, "IG_SLICE_AT") == 0)  return "ig_ctx_t *ctx, const ig_for_slice_ctx_t *slice, T, ig_sig_t index_sig";
    if (strcmp(mname, "IG_LIST_ITEM") == 0) return "const ig_list_item_t *spec";
    if (strcmp(mname, "IG_INLINE_EDIT") == 0) return "const ig_inline_edit_t *spec";
    if (strcmp(mname, "IG_CANVAS_2D") == 0) return "const ig_canvas_2d_t *spec";
    if (strcmp(mname, "IG_TREE") == 0)      return "const ig_tree_t *spec";
    if (strcmp(mname, "IG_DND_LIST") == 0)  return "const ig_dnd_list_t *spec";
    if (strcmp(mname, "IG_MODAL") == 0)     return "const ig_modal_t *spec";
    if (strcmp(mname, "IG_DRAWER") == 0)    return "const ig_drawer_t *spec";
    if (strcmp(mname, "IG_POPOVER") == 0)   return "const ig_popover_t *spec";
    if (strcmp(mname, "IG_TEXTFIELD") == 0) return "const ig_textfield_t *spec";
    if (strcmp(mname, "IG_CODE_EDITOR") == 0) return "const ig_editor_t *spec";
    if (strcmp(mname, "IG_TOOL_STEP") == 0)     return "const ig_tool_step_t *spec";
    if (strcmp(mname, "IG_CHAT_THREAD") == 0)   return "const ig_chat_thread_t *spec";
    if (strcmp(mname, "IG_CHAT_COMPOSER") == 0) return "const ig_chat_composer_t *spec";
    if (strcmp(mname, "TOOL_STEP") == 0)        return "ig_tool_step_t fields";
    if (strcmp(mname, "CHAT_THREAD") == 0)      return "ig_chat_thread_t fields";
    if (strcmp(mname, "CHAT_COMPOSER") == 0)    return "ig_chat_composer_t fields";
    if (strcmp(mname, "APP_MAIN") == 0)          return "ig_app_desc_t fields";
    if (strcmp(mname, "BOX") == 0)               return "ig_box_t fields";
    if (strcmp(mname, "ROW") == 0)               return "ig_row_t fields";
    if (strcmp(mname, "COL") == 0)               return "ig_col_t fields";
    if (strcmp(mname, "GRID") == 0)              return "ig_grid_t fields";
    if (strcmp(mname, "SCROLL") == 0)            return "ig_scroll_t fields";
    if (strcmp(mname, "CARD") == 0)              return "ig_card_t fields";
    if (strcmp(mname, "ACCORDION") == 0)         return "ig_accordion_t fields";
    if (strcmp(mname, "MODAL") == 0)             return "ig_modal_t fields";
    if (strcmp(mname, "DRAWER") == 0)            return "ig_drawer_t fields";
    if (strcmp(mname, "POPOVER") == 0)           return "ig_popover_t fields";
    if (strcmp(mname, "TEXT") == 0)              return "const char *str, ig_text_t fields";
    if (strcmp(mname, "TEXT_BIND") == 0)         return "ig_sig_t str_sig, ig_text_t fields";
    if (strcmp(mname, "TEXT_SIG") == 0)          return "ig_sig_t str_sig, ig_text_t fields";
    if (strcmp(mname, "PROSE") == 0)             return "ig_prose_t fields";
    if (strcmp(mname, "ICON") == 0)              return "ig_icon_t icon, ig_icon_spec_t fields";
    if (strcmp(mname, "IMAGE") == 0)             return "uint32_t img_id, ig_image_spec_t fields";
    if (strcmp(mname, "BUTTON") == 0)            return "ig_btn_t fields";
    if (strcmp(mname, "ICON_BUTTON") == 0)       return "ig_icon_btn_t fields";
    if (strcmp(mname, "BADGE") == 0)             return "ig_badge_t fields";
    if (strcmp(mname, "CHIP_FLOW") == 0)         return "ig_chip_flow_t fields";
    if (strcmp(mname, "CHECKBOX") == 0)          return "ig_checkbox_t fields";
    if (strcmp(mname, "TOGGLE_SWITCH") == 0)     return "ig_switch_t fields";
    if (strcmp(mname, "TOGGLE") == 0)            return "ig_switch_t fields";
    if (strcmp(mname, "RADIO_GROUP") == 0)       return "ig_radio_group_t fields";
    if (strcmp(mname, "SLIDER") == 0)            return "ig_slider_t fields";
    if (strcmp(mname, "SLIDER_V") == 0)          return "ig_slider_v_t fields";
    if (strcmp(mname, "TABS") == 0)              return "ig_tabs_t fields";
    if (strcmp(mname, "SEGMENTED") == 0)         return "ig_segmented_t fields";
    if (strcmp(mname, "SELECT") == 0)            return "ig_select_t fields";
    if (strcmp(mname, "PROGRESS_BAR") == 0)      return "ig_progress_t fields";
    if (strcmp(mname, "PROGRESS_RING") == 0)     return "ig_progress_ring_t fields";
    if (strcmp(mname, "BREADCRUMBS") == 0)       return "ig_breadcrumbs_t fields";
    if (strcmp(mname, "NAV_MENU") == 0)          return "ig_nav_menu_spec_t fields";
    if (strcmp(mname, "TEXTFIELD") == 0)         return "ig_textfield_t fields";
    if (strcmp(mname, "TEXTAREA") == 0)          return "ig_textarea_t fields";
    if (strcmp(mname, "CODE_EDITOR") == 0)       return "ig_editor_t fields";
    if (strcmp(mname, "CODE_BLOCK") == 0)        return "ig_code_block_t fields";
    if (strcmp(mname, "SHELL_CMD") == 0)         return "ig_shell_cmd_t fields";
    if (strcmp(mname, "SPLIT_PANE") == 0)        return "ig_split_pane_t fields";
    if (strcmp(mname, "KV_ROW") == 0)            return "ig_kv_row_t fields";
    if (strcmp(mname, "TABLE") == 0)             return "ig_table_t fields";
    if (strcmp(mname, "SPARKLINE") == 0)         return "ig_sparkline_t fields";
    if (strcmp(mname, "SHADER_CANVAS") == 0)               return "ig_shader_canvas_spec_t fields";
    if (strcmp(mname, "SHADER_CANVAS_IN") == 0)            return "ig_ctx_t *ctx, ig_node_t parent, ig_shader_canvas_spec_t fields";
    if (strcmp(mname, "SHADER_PLAYGROUND") == 0)           return "ig_shader_playground_t fields";
    if (strcmp(mname, "SHADER_PLAYGROUND_IN") == 0)        return "ig_ctx_t *ctx, ig_node_t parent, ig_shader_playground_t fields";
    if (strcmp(mname, "SHADER_PLAYGROUND_EDITOR") == 0)    return "ig_shader_playground_t fields";
    if (strcmp(mname, "SHADER_PLAYGROUND_EDITOR_IN") == 0) return "ig_ctx_t *ctx, ig_node_t parent, ig_shader_playground_t fields";
    if (strcmp(mname, "VLIST") == 0)             return "ig_vlist_t fields";
    if (strcmp(mname, "VGRID") == 0)             return "ig_vgrid_t fields";
    if (strcmp(mname, "FOR_SLICE") == 0)         return "ig_for_slice_t fields";
    if (strcmp(mname, "SLICE_AT") == 0)          return "ig_ctx_t *ctx, const ig_for_slice_ctx_t *slice, T, ig_sig_t index_sig";
    if (strcmp(mname, "LIST_ITEM") == 0)         return "ig_list_item_t fields";
    if (strcmp(mname, "INLINE_EDIT") == 0)       return "ig_inline_edit_t fields";
    if (strcmp(mname, "CANVAS_2D") == 0)         return "ig_canvas_2d_t fields";
    if (strcmp(mname, "TREE") == 0)              return "ig_tree_t fields";
    if (strcmp(mname, "DND_LIST") == 0)          return "ig_dnd_list_t fields";
    if (strcmp(mname, "SHOW") == 0)              return "ig_sig_t cond_sig, ig_mount_fn mount_then, ig_mount_fn mount_else, void *ud";
    if (strcmp(mname, "REACTIVE_SLOT") == 0)     return "ig_sig_t dep_sig, ig_mount_fn mount_fn, void *ud";
    if (strcmp(mname, "SWITCH") == 0)            return "ig_sig_t key_sig";
    if (strcmp(mname, "MATCH") == 0)             return "int32_t val, ig_mount_fn mount_fn, void *ud";
    if (strcmp(mname, "MATCH_DEFAULT") == 0)     return "ig_mount_fn mount_fn, void *ud";
    if (strcmp(mname, "FOR") == 0)               return "ig_sig_t list_sig, ig_list_count_fn count_fn, ig_list_key_fn key_fn, ig_list_mount_fn mount_row, void *ud";
    if (strcmp(mname, "BATCH") == 0)             return "ig_ctx_t *ctx";
    if (strcmp(mname, "UNTRACK") == 0)           return "ig_ctx_t *ctx";
    return NULL;
}

static void parse_header_file(const char *full_path, const char *hdr_file) {
    size_t len = 0u;
    char *src = read_whole_file(full_path, &len);
    if (!src) return;

    char pending_comment[MAX_DESC_LEN] = "";
    const char *p = src;
    int brace_depth = 0;

    while (*p) {
        /* Skip horizontal whitespace */
        while (*p == ' ' || *p == '\t' || *p == '\r') p++;
        if (*p == '\n') { p++; continue; }

        /* Block comment */
        if (p[0] == '/' && p[1] == '*') {
            const char *start = p;
            const char *end = strstr(p + 2, "*/");
            if (!end) break;
            size_t clen = (size_t)(end + 2 - start);
            char raw[1024];
            if (clen >= sizeof(raw)) clen = sizeof(raw) - 1u;
            memcpy(raw, start, clen);
            raw[clen] = '\0';
            if (brace_depth == 0) clean_comment_block(raw, pending_comment, sizeof(pending_comment));
            p = end + 2;
            continue;
        }
        /* Line comment */
        if (p[0] == '/' && p[1] == '/') {
            const char *start = p;
            const char *nl = strchr(p, '\n');
            size_t clen = nl ? (size_t)(nl - start) : strlen(start);
            char raw[512];
            if (clen >= sizeof(raw)) clen = sizeof(raw) - 1u;
            memcpy(raw, start, clen);
            raw[clen] = '\0';
            if (brace_depth == 0) clean_comment_block(raw, pending_comment, sizeof(pending_comment));
            p = nl ? nl + 1 : start + clen;
            continue;
        }

        /* Preprocessor directive */
        if (*p == '#') {
            const char *line = p;
            /* Advance across backslash continuations */
            while (*p) {
                if (*p == '\\' && (p[1] == '\n' || (p[1] == '\r' && p[2] == '\n'))) {
                    p += (p[1] == '\r') ? 3 : 2;
                    continue;
                }
                if (*p == '\n') { p++; break; }
                p++;
            }
            if (brace_depth == 0 && strncmp(line, "#define", 7) == 0 && isspace((unsigned char)line[7])) {
                const char *m = line + 7;
                while (*m == ' ' || *m == '\t') m++;
                const char *ns = m;
                while (isalnum((unsigned char)*m) || *m == '_') m++;
                size_t nlen = (size_t)(m - ns);
                if (nlen > 0u && nlen < MAX_NAME_LEN) {
                    char mname[MAX_NAME_LEN];
                    memcpy(mname, ns, nlen);
                    mname[nlen] = '\0';
                    char sig[MAX_SIG_LEN];
                    char plist[MAX_SIG_LEN] = "";
                    if (*m == '(') {
                        const char *ps = m + 1;
                        const char *pe = strchr(ps, ')');
                        if (pe && pe < p) {
                            size_t plen = (size_t)(pe - ps);
                            if (plen >= sizeof(plist)) plen = sizeof(plist) - 1u;
                            memcpy(plist, ps, plen);
                            plist[plen] = '\0';
                            const char *friendly = friendly_variadic_params(mname);
                            if (friendly) {
                                snprintf(plist, sizeof(plist), "%s", friendly);
                            }
                            snprintf(sig, sizeof(sig), "#define %s(%s)", mname, plist);
                        } else {
                            snprintf(sig, sizeof(sig), "#define %s", mname);
                        }
                    } else {
                        snprintf(sig, sizeof(sig), "#define %s", mname);
                    }
                    register_symbol(mname, KIND_MACRO, hdr_file, sig, plist, pending_comment);
                }
            }
            pending_comment[0] = '\0';
            continue;
        }

        /* Skip extern "C" { and closing } */
        if (strncmp(p, "extern \"C\"", 10) == 0) {
            const char *b = strchr(p, '{');
            if (b) p = b + 1;
            else p += 10;
            continue;
        }
        if (*p == '}') {
            if (brace_depth > 0) brace_depth--;
            p++;
            continue;
        }
        if (*p == '{') {
            brace_depth++;
            p++;
            continue;
        }

        /* Inside a function/struct body at depth > 0: skip quickly */
        if (brace_depth > 0) {
            while (*p && *p != '{' && *p != '}' && *p != '\n') p++;
            continue;
        }

        /* Top-level typedef (struct, enum, opaque struct, or alias) */
        if (strncmp(p, "typedef", 7) == 0 && isspace((unsigned char)p[7])) {
            const char *start = p;
            int bd = 0;
            while (*p) {
                if (*p == '/' && p[1] == '*') {
                    const char *e = strstr(p + 2, "*/");
                    if (!e) break;
                    p = e + 2;
                    continue;
                }
                if (*p == '/' && p[1] == '/') {
                    const char *nl = strchr(p, '\n');
                    if (!nl) break;
                    p = nl + 1;
                    continue;
                }
                if (*p == '{') bd++;
                else if (*p == '}' && bd > 0) bd--;
                else if (*p == ';' && bd == 0) { p++; break; }
                p++;
            }
            size_t tlen = (size_t)(p - start);
            /* Find trailing identifier before ';' (or function-pointer typedef `(*name)(...)`) */
            const char *end = p - 1;
            while (end > start && (*end == ';' || isspace((unsigned char)*end))) end--;
            if (end > start && *end == ')') {
                const char *fp = strstr(start, "(*");
                if (fp && fp < end) {
                    const char *ns = fp + 2;
                    while (ns < end && isspace((unsigned char)*ns)) ns++;
                    const char *ne = ns;
                    while (ne < end && (isalnum((unsigned char)*ne) || *ne == '_')) ne++;
                    size_t nlen = (size_t)(ne - ns);
                    if (nlen > 0u && nlen < MAX_NAME_LEN) {
                        char tname[MAX_NAME_LEN];
                        memcpy(tname, ns, nlen);
                        tname[nlen] = '\0';
                        char raw_fp[MAX_SIG_LEN];
                        size_t cp = tlen < sizeof(raw_fp) - 1u ? tlen : sizeof(raw_fp) - 1u;
                        memcpy(raw_fp, start, cp);
                        raw_fp[cp] = '\0';
                        char sig[MAX_SIG_LEN];
                        collapse_ws(raw_fp, sig, sizeof(sig));
                        register_symbol(tname, KIND_TYPE, hdr_file, sig, NULL, pending_comment);
                    }
                }
            } else if (end > start && (isalnum((unsigned char)*end) || *end == '_')) {
                const char *ne = end + 1;
                while (end > start && (isalnum((unsigned char)end[-1]) || end[-1] == '_')) end--;
                size_t nlen = (size_t)(ne - end);
                if (nlen > 0u && nlen < MAX_NAME_LEN) {
                    char tname[MAX_NAME_LEN];
                    memcpy(tname, end, nlen);
                    tname[nlen] = '\0';
                    char sig[MAX_SIG_LEN];
                    if (strstr(start, "enum") && strstr(start, "enum") < start + 16) {
                        snprintf(sig, sizeof(sig), "typedef enum { ... } %s;", tname);
                    } else if (strstr(start, "struct") && strstr(start, "struct") < start + 16) {
                        if (memchr(start, '{', tlen) != NULL) {
                            if (tlen < 56u) {
                                char flat[MAX_SIG_LEN];
                                char tmp[128];
                                memcpy(tmp, start, tlen);
                                tmp[tlen] = '\0';
                                collapse_ws(tmp, flat, sizeof(flat));
                                snprintf(sig, sizeof(sig), "%s", flat);
                            } else {
                                snprintf(sig, sizeof(sig), "typedef struct { ... } %s;", tname);
                            }
                        } else {
                            char tmp[128];
                            size_t cp = tlen < sizeof(tmp) - 1u ? tlen : sizeof(tmp) - 1u;
                            memcpy(tmp, start, cp);
                            tmp[cp] = '\0';
                            collapse_ws(tmp, sig, sizeof(sig));
                        }
                    } else {
                        snprintf(sig, sizeof(sig), "typedef ... %s;", tname);
                    }
                    register_symbol(tname, KIND_TYPE, hdr_file, sig, NULL, pending_comment);

                    /* Also scan curated enum constants inside `typedef enum { ... } tname;` */
                    if (strstr(start, "enum") && strstr(start, "enum") < start + 16) {
                        const char *lb = (const char *)memchr(start, '{', tlen);
                        const char *rb = lb ? (const char *)memchr(lb, '}', (size_t)(end - lb)) : NULL;
                        if (lb && rb && rb > lb) {
                            const char *ep = lb + 1;
                            while (ep < rb) {
                                while (ep < rb && (isspace((unsigned char)*ep) || *ep == ',')) ep++;
                                if (ep >= rb) break;
                                if (ep + 1 < rb && ep[0] == '/' && ep[1] == '*') {
                                    const char *ce = strstr(ep + 2, "*/");
                                    ep = (ce && ce < rb) ? (ce + 2) : rb;
                                    continue;
                                }
                                if (ep + 1 < rb && ep[0] == '/' && ep[1] == '/') {
                                    const char *nl = strchr(ep + 2, '\n');
                                    ep = (nl && nl < rb) ? (nl + 1) : rb;
                                    continue;
                                }
                                if (isalpha((unsigned char)*ep) || *ep == '_') {
                                    const char *ens = ep;
                                    while (ep < rb && (isalnum((unsigned char)*ep) || *ep == '_')) ep++;
                                    size_t elen = (size_t)(ep - ens);
                                    if (elen > 0u && elen < MAX_NAME_LEN) {
                                        char ename[MAX_NAME_LEN];
                                        memcpy(ename, ens, elen);
                                        ename[elen] = '\0';
                                        char esig[MAX_SIG_LEN];
                                        snprintf(esig, sizeof(esig), "enum %s { ..., %s, ... };", tname, ename);
                                        register_symbol(ename, KIND_TYPE, hdr_file, esig, NULL, NULL);
                                    }
                                    /* Skip optional `= expr` up to next comma or closing brace */
                                    while (ep < rb && *ep != ',') {
                                        if (ep + 1 < rb && ep[0] == '/' && ep[1] == '*') {
                                            const char *ce = strstr(ep + 2, "*/");
                                            ep = (ce && ce < rb) ? (ce + 2) : rb;
                                        } else if (ep + 1 < rb && ep[0] == '/' && ep[1] == '/') {
                                            const char *nl = strchr(ep + 2, '\n');
                                            ep = (nl && nl < rb) ? (nl + 1) : rb;
                                        } else {
                                            ep++;
                                        }
                                    }
                                } else {
                                    ep++;
                                }
                            }
                        }
                    }
                }
            }
            pending_comment[0] = '\0';
            continue;
        }

        /* Top-level function prototype or static inline function */
        {
            const char *start = p;
            int pd = 0;
            bool hit_brace = false;
            while (*p) {
                if (*p == '/' && p[1] == '*') {
                    const char *e = strstr(p + 2, "*/");
                    if (!e) break;
                    p = e + 2;
                    continue;
                }
                if (*p == '(') pd++;
                else if (*p == ')' && pd > 0) pd--;
                else if (*p == ';' && pd == 0) { p++; break; }
                else if (*p == '{' && pd == 0) { hit_brace = true; break; }
                p++;
            }
            size_t dlen = (size_t)(p - start);
            if (dlen > 4u && dlen < 600u) {
                char raw[640];
                memcpy(raw, start, dlen);
                raw[dlen] = '\0';
                /* Strip trailing ';' */
                if (dlen > 0u && raw[dlen - 1u] == ';') raw[dlen - 1u] = '\0';
                char flat[MAX_SIG_LEN];
                collapse_ws(raw, flat, sizeof(flat));

                /* Strip leading "static inline " for clean display */
                char *sig_start = flat;
                if (strncmp(sig_start, "static inline ", 14) == 0) sig_start += 14;

                /* Find '(' of function parameter list and its matching ')' (ignoring trailing attributes) */
                char *lp = strchr(sig_start, '(');
                char *rp = NULL;
                if (lp) {
                    int par_depth = 0;
                    for (char *q = lp; *q; q++) {
                        if (*q == '(') par_depth++;
                        else if (*q == ')') {
                            par_depth--;
                            if (par_depth == 0) { rp = q; break; }
                        }
                    }
                }
                if (lp && rp && rp > lp) {
                    /* Extract function name immediately preceding '(' */
                    char *ne = lp;
                    while (ne > sig_start && isspace((unsigned char)ne[-1])) ne--;
                    char *ns = ne;
                    while (ns > sig_start && (isalnum((unsigned char)ns[-1]) || ns[-1] == '_')) ns--;
                    size_t nlen = (size_t)(ne - ns);
                    if (nlen > 3u && nlen < MAX_NAME_LEN && strncmp(ns, "ig_", 3) == 0) {
                        char fname[MAX_NAME_LEN];
                        memcpy(fname, ns, nlen);
                        fname[nlen] = '\0';

                        char plist[MAX_SIG_LEN];
                        size_t plen = (size_t)(rp - (lp + 1));
                        if (plen >= sizeof(plist)) plen = sizeof(plist) - 1u;
                        memcpy(plist, lp + 1, plen);
                        plist[plen] = '\0';

                        /* Truncate signature at closing ')' */
                        rp[1] = '\0';
                        register_symbol(fname, KIND_FUNC, hdr_file, sig_start, plist, pending_comment);
                    }
                }
            }
            if (hit_brace && *p == '{') {
                /* Skip body of static inline function */
                int bd = 0;
                while (*p) {
                    if (*p == '{') bd++;
                    else if (*p == '}') { bd--; if (bd == 0) { p++; break; } }
                    p++;
                }
            }
            pending_comment[0] = '\0';
        }
    }

    free(src);
}

/* ==================== Sorting & Related-Symbol Linking ==================== */

static int cmp_str_ptr(const void *a, const void *b) {
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

static int cmp_syms(const void *a, const void *b) {
    const api_sym_t *sa = (const api_sym_t *)a;
    const api_sym_t *sb = (const api_sym_t *)b;
    if (sa->cat_order != sb->cat_order) return sa->cat_order - sb->cat_order;
    return strcmp(sa->name, sb->name);
}

static int prefix_match_score(const char *a, const char *b) {
    int score = 0;
    while (a[score] && b[score] && a[score] == b[score]) score++;
    return score;
}

static int find_sym_idx(const char *name) {
    if (!name) return -1;
    for (int i = 0; i < g_sym_count; i++) {
        if (strcmp(g_syms[i].name, name) == 0) return i;
    }
    return -1;
}

static void link_related_symbols(void) {
    static const struct { const char *short_name; const char *canon_a; const char *canon_b; } k_short_links[] = {
        { "MOUNT",            "IG_MOUNT",             "MOUNT_WIN" },
        { "MOUNT_WIN",        "IG_MOUNT",             "ig_win_root" },
        { "INTO",             "IG_INTO",              "MOUNT" },
        { "STATE",            "ig_scope_calloc",      "ig_scope_alloc" },
        { "DIVIDER",          "IG_BOX",               "BOX" },
        { "SPACER",           "IG_SPACER",            "ROW" },
        { "APP_MAIN",         "ig_app_run",           "ig_app_desc_t" },
        { "BOX",              "IG_BOX",               "ROW" },
        { "ROW",              "IG_ROW",               "COL" },
        { "COL",              "IG_COL",               "ROW" },
        { "GRID",             "IG_GRID",              "BOX" },
        { "SCROLL",           "IG_SCROLL",            "BOX" },
        { "CARD",             "IG_CARD",              "BOX" },
        { "ACCORDION",        "IG_ACCORDION",         "CARD" },
        { "MODAL",            "IG_MODAL",             "DRAWER" },
        { "DRAWER",           "IG_DRAWER",            "MODAL" },
        { "POPOVER",          "IG_POPOVER",           "MODAL" },
        { "TEXT",             "IG_TEXT",              "TEXT_BIND" },
        { "TEXT_BIND",        "IG_TEXT_BIND",         "TEXT" },
        { "PROSE",            "IG_PROSE",             "TEXT" },
        { "ICON",             "IG_ICON",              "ICON_BUTTON" },
        { "IMAGE",            "IG_IMAGE",             "ICON" },
        { "BUTTON",           "IG_BUTTON",            "ICON_BUTTON" },
        { "ICON_BUTTON",      "IG_ICON_BUTTON",       "BUTTON" },
        { "BADGE",            "IG_BADGE",             "CARD" },
        { "CHIP_FLOW",        "IG_CHIP_FLOW",         "BADGE" },
        { "CHECKBOX",         "IG_CHECKBOX",          "TOGGLE" },
        { "TOGGLE_SWITCH",    "IG_TOGGLE_SWITCH",     "TOGGLE" },
        { "TOGGLE",           "IG_TOGGLE_SWITCH",     "SLIDER" },
        { "RADIO_GROUP",      "IG_RADIO_GROUP",       "SEGMENTED" },
        { "SLIDER",           "IG_SLIDER",            "SLIDER_V" },
        { "SLIDER_V",         "IG_SLIDER_V",          "SLIDER" },
        { "TABS",             "IG_TABS",              "SEGMENTED" },
        { "SEGMENTED",        "IG_SEGMENTED",         "TABS" },
        { "SELECT",           "IG_SELECT",            "POPOVER" },
        { "PROGRESS_BAR",     "IG_PROGRESS_BAR",      "PROGRESS_RING" },
        { "PROGRESS_RING",    "IG_PROGRESS_RING",     "PROGRESS_BAR" },
        { "BREADCRUMBS",      "IG_BREADCRUMBS",       "NAV_MENU" },
        { "NAV_MENU",         "IG_NAV_MENU",          "TABS" },
        { "TEXTFIELD",        "IG_TEXTFIELD",         "TEXTAREA" },
        { "TEXTAREA",         "IG_TEXTAREA",          "TEXTFIELD" },
        { "CODE_EDITOR",      "IG_CODE_EDITOR",       "CODE_BLOCK" },
        { "CODE_BLOCK",       "IG_CODE_BLOCK",        "SHELL_CMD" },
        { "SHELL_CMD",        "IG_SHELL_CMD",         "CODE_BLOCK" },
        { "SPLIT_PANE",       "IG_SPLIT_PANE",        "SCROLL" },
        { "KV_ROW",           "IG_KV_ROW",            "TABLE" },
        { "TABLE",            "IG_TABLE",             "VLIST" },
        { "SPARKLINE",        "IG_SPARKLINE",         "TABLE" },
        { "SHADER_CANVAS",       "IG_SHADER_CANVAS",        "ig_shader_register" },
        { "SHADER_CANVAS_IN",    "IG_SHADER_CANVAS_IN",     "SHADER_CANVAS" },
        { "SHADER_PLAYGROUND",   "IG_SHADER_PLAYGROUND",    "SHADER_CANVAS" },
        { "SHADER_PLAYGROUND_IN","IG_SHADER_PLAYGROUND_IN", "SHADER_PLAYGROUND" },
        { "VLIST",            "IG_VLIST",             "FOR" },
        { "TREE",             "IG_TREE",              "DND_LIST" },
        { "DND_LIST",         "IG_DND_LIST",          "TREE" },
        { "SHOW",             "IG_SHOW",              "SWITCH" },
        { "REACTIVE_SLOT",    "IG_REACTIVE_SLOT",     "SHOW" },
        { "SWITCH",           "IG_SWITCH",            "MATCH" },
        { "MATCH",            "IG_MATCH",             "MATCH_DEFAULT" },
        { "MATCH_DEFAULT",    "IG_MATCH_DEFAULT",     "SWITCH" },
        { "FOR",              "IG_FOR",               "VLIST" },
        { "BATCH",            "IG_BATCH",             "UNTRACK" },
        { "UNTRACK",          "IG_UNTRACK",           "BATCH" },
        { "FROM_BP",          "IG_FROM_BP",           "UNTIL_BP" },
        { "UNTIL_BP",         "IG_UNTIL_BP",          "FROM_BP" },
        { "BELOW_BP",         "IG_BELOW_BP",          "FROM_BP" },
        { "rem",              "ig_rem",               "pad_rem" },
        { "px",               "ig_px",                "rem" },
        { "pct",              "ig_pct",               "rem" },
        { "fr",               "ig_fr",                "rem" },
        { "grow",             "ig_grow",              "pct" },
        { "fit",              "ig_fit",               "grow" },
        { "pad_rem",          "ig_pad_rem",           "pad_xy_rem" },
        { "pad_xy_rem",       "ig_pad_xy_rem",        "pad_trbl_rem" },
        { "pad_trbl_rem",     "ig_pad_trbl_rem",      "pad_rem" },
        { "DATA_GRID",        "IG_DATA_GRID",         "TABLE" },
        { "SKELETON",         "IG_SKELETON",          "SPINNER" },
        { "SPINNER",          "IG_SPINNER",           "SKELETON" },
        { "ALERT",            "IG_ALERT",             "EMPTY_STATE" },
        { "EMPTY_STATE",      "IG_EMPTY_STATE",       "ALERT" },
        { "FORM_FIELD",       "IG_FORM_FIELD",        "TEXTFIELD" },
        { "COMBOBOX",         "IG_COMBOBOX",          "SELECT" },
        { "NUMBER_INPUT",     "IG_NUMBER_INPUT",      "SLIDER" },
        { "DATE_PICKER",      "IG_DATE_PICKER",       "ig_date_format_iso" },
        { "MENU_BAR",         "IG_MENU_BAR",          "NAV_MENU" },
        { "COLOR_PICKER",     "IG_COLOR_PICKER",      "POPOVER" },
        { "AVATAR",           "IG_AVATAR",            "IMAGE" },
        { "CHART",            "IG_CHART",             "SPARKLINE" },
        { "TOOL_STEP",        "IG_TOOL_STEP",         "ig_agent_add_step" },
        { "CHAT_THREAD",      "IG_CHAT_THREAD",       "ig_agent_create" },
        { "CHAT_COMPOSER",    "IG_CHAT_COMPOSER",     "CHAT_THREAD" },
        { "TEXT_SIG",         "IG_TEXT_SIG",          "TEXT_BIND" },
        { "FOR_SLICE",        "IG_FOR_SLICE",         "SLICE_AT" },
        { "SLICE_AT",         "IG_SLICE_AT",          "FOR_SLICE" },
        { "VGRID",            "IG_VGRID",             "VLIST" },
        { "LIST_ITEM",        "IG_LIST_ITEM",         "ig_selection_create" },
        { "INLINE_EDIT",      "IG_INLINE_EDIT",       "TEXTFIELD" },
        { "CANVAS_2D",        "IG_CANVAS_2D",         "ig_viewport_2d_init" },
    };
    const int n_sl = (int)(sizeof(k_short_links) / sizeof(k_short_links[0]));

    for (int i = 0; i < g_sym_count; i++) {
        int picked = 0;
        /* Seed canonical counterpart links first for <igni/short.h> aliases */
        for (int s = 0; s < n_sl && picked < 3; s++) {
            if (strcmp(g_syms[i].name, k_short_links[s].short_name) == 0) {
                int idx_a = find_sym_idx(k_short_links[s].canon_a);
                int idx_b = find_sym_idx(k_short_links[s].canon_b);
                if (idx_a >= 0 && idx_a != i && picked < 3) g_syms[i].related[picked++] = idx_a;
                if (idx_b >= 0 && idx_b != i && idx_b != idx_a && picked < 3) g_syms[i].related[picked++] = idx_b;
                break;
            }
        }
        /* Pass 1: strongest shared prefix in same header */
        for (int pass = 0; pass < 2 && picked < 3; pass++) {
            int best_idx = -1;
            int best_score = -1;
            for (int k = 0; k < 3 && picked < 3; k++) {
                best_idx = -1;
                best_score = -1;
                for (int j = 0; j < g_sym_count; j++) {
                    if (j == i) continue;
                    bool dup = false;
                    for (int p = 0; p < picked; p++) {
                        if (g_syms[i].related[p] == j) { dup = true; break; }
                    }
                    if (dup) continue;

                    bool same_hdr = (strcmp(g_syms[i].header_file, g_syms[j].header_file) == 0);
                    bool same_cat = (strcmp(g_syms[i].category, g_syms[j].category) == 0);
                    if (pass == 0 && !same_hdr) continue;
                    if (pass == 1 && !same_cat) continue;

                    int sc = prefix_match_score(g_syms[i].name, g_syms[j].name);
                    if (strcmp(g_syms[i].chapter_slug, g_syms[j].chapter_slug) == 0) sc += 4;
                    if (same_hdr) sc += 3;
                    if (sc > best_score) {
                        best_score = sc;
                        best_idx = j;
                    }
                }
                if (best_idx >= 0) {
                    g_syms[i].related[picked++] = best_idx;
                } else {
                    break;
                }
            }
        }
    }
}

/* ==================== C11 Code Generation ==================== */

typedef struct {
    char  *data;
    size_t len;
    size_t cap;
} out_buf_t;

static void ob_append(out_buf_t *b, const char *s, size_t n) {
    if (b->len + n + 1u > b->cap) {
        size_t ncap = b->cap ? b->cap * 2u : 65536u;
        while (ncap < b->len + n + 1u) ncap *= 2u;
        char *nb = (char *)realloc(b->data, ncap);
        if (!nb) return;
        b->data = nb;
        b->cap = ncap;
    }
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
}

static void ob_cstr(out_buf_t *b, const char *s) {
    ob_append(b, s, strlen(s));
}

static void ob_c_escaped(out_buf_t *b, const char *s) {
    ob_append(b, "\"", 1u);
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            if (*p == '"')       ob_append(b, "\\\"", 2u);
            else if (*p == '\\') ob_append(b, "\\\\", 2u);
            else if (*p == '\n') ob_append(b, "\\n",  2u);
            else if (*p == '\r') continue;
            else if (*p == '\t') ob_append(b, " ",    1u);
            else {
                char c = (char)*p;
                ob_append(b, &c, 1u);
            }
        }
    }
    ob_append(b, "\"", 1u);
}

static void emit_header(out_buf_t *ob) {
    char line[512];
    ob_cstr(ob,
        "/* ig-lint-ok: generated data */\n"
        "/* AUTO-GENERATED by bin/gen_api_docs from include/igni/core/ headers — DO NOT EDIT BY HAND.\n"
        " * Regenerate with: make update-api-docs\n"
        " */\n"
        "#ifndef IGNI_FLAGSHIP_SITE_API_DATA_H\n"
        "#define IGNI_FLAGSHIP_SITE_API_DATA_H\n\n"
        "#include <stdint.h>\n\n"
        "typedef enum {\n"
        "    SITE_API_FUNC  = 0,\n"
        "    SITE_API_MACRO = 1,\n"
        "    SITE_API_TYPE  = 2\n"
        "} site_api_kind_t;\n\n"
        "typedef struct {\n"
        "    const char *name;\n"
        "    const char *type;\n"
        "    const char *desc;\n"
        "} site_api_param_t;\n\n"
        "typedef struct {\n"
        "    const char      *name;\n"
        "    site_api_kind_t  kind;\n"
        "    const char      *category;\n"
        "    const char      *header;\n"
        "    const char      *chapter_slug;\n"
        "    const char      *signature;\n"
        "    const char      *summary;\n"
        "    uint8_t          param_count;\n"
        "    site_api_param_t params[6];\n"
        "    int16_t          related[3];\n"
        "} site_api_sym_t;\n\n");

    snprintf(line, sizeof(line), "#define SITE_API_SYM_COUNT %uu\n\n", (unsigned)g_sym_count);
    ob_cstr(ob, line);
    ob_cstr(ob, "static const site_api_sym_t k_site_api_syms[SITE_API_SYM_COUNT] = {\n");

    for (int i = 0; i < g_sym_count; i++) {
        const api_sym_t *s = &g_syms[i];
        const char *kstr = (s->kind == KIND_MACRO) ? "SITE_API_MACRO"
                         : (s->kind == KIND_TYPE)  ? "SITE_API_TYPE"
                         : "SITE_API_FUNC";
        snprintf(line, sizeof(line), "    /* %03d */ {\n", i);
        ob_cstr(ob, line);
        ob_cstr(ob, "        .name = ");         ob_c_escaped(ob, s->name);         ob_cstr(ob, ",\n");
        snprintf(line, sizeof(line), "        .kind = %s,\n", kstr);
        ob_cstr(ob, line);
        ob_cstr(ob, "        .category = ");     ob_c_escaped(ob, s->category);     ob_cstr(ob, ",\n");
        ob_cstr(ob, "        .header = ");       ob_c_escaped(ob, s->header);       ob_cstr(ob, ",\n");
        ob_cstr(ob, "        .chapter_slug = "); ob_c_escaped(ob, s->chapter_slug); ob_cstr(ob, ",\n");
        ob_cstr(ob, "        .signature = ");    ob_c_escaped(ob, s->signature);    ob_cstr(ob, ",\n");
        ob_cstr(ob, "        .summary = ");      ob_c_escaped(ob, s->summary);      ob_cstr(ob, ",\n");
        snprintf(line, sizeof(line), "        .param_count = %uu,\n", (unsigned)s->param_count);
        ob_cstr(ob, line);
        if (s->param_count > 0) {
            ob_cstr(ob, "        .params = {\n");
            for (int p = 0; p < s->param_count; p++) {
                ob_cstr(ob, "            { ");
                ob_c_escaped(ob, s->params[p].name); ob_cstr(ob, ", ");
                ob_c_escaped(ob, s->params[p].type); ob_cstr(ob, ", ");
                ob_c_escaped(ob, s->params[p].desc);
                ob_cstr(ob, " },\n");
            }
            ob_cstr(ob, "        },\n");
        }
        snprintf(line, sizeof(line), "        .related = { %d, %d, %d },\n",
                 s->related[0], s->related[1], s->related[2]);
        ob_cstr(ob, line);
        ob_cstr(ob, "    },\n");
    }

    ob_cstr(ob, "};\n\n#endif /* IGNI_FLAGSHIP_SITE_API_DATA_H */\n");
}

int main(int argc, char **argv) {
    const char *root = ".";
    const char *out_path = "examples/flagship_site/site_api_data.h";
    bool check_only = false;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--root") == 0 && i + 1 < argc) {
            root = argv[++i];
        } else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) {
            out_path = argv[++i];
        } else if (strcmp(argv[i], "--check") == 0) {
            check_only = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: gen_api_docs [--root <dir>] [--out <path>] [--check]\n");
            return 0;
        }
    }

    char core_dir[512];
    snprintf(core_dir, sizeof(core_dir), "%s/include/igni/core", root);
    DIR *d = opendir(core_dir);
    if (!d) {
        fprintf(stderr, "gen_api_docs: cannot open %s\n", core_dir);
        return 1;
    }

    char *hdr_names[64];
    int hdr_count = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && hdr_count < 64) {
        size_t nl = strlen(ent->d_name);
        if (nl < 3u || strcmp(ent->d_name + nl - 2u, ".h") != 0) continue;
        hdr_names[hdr_count++] = strdup(ent->d_name);
    }
    closedir(d);

    qsort(hdr_names, (size_t)hdr_count, sizeof(char *), cmp_str_ptr);

    char top_hdr[512];
    snprintf(top_hdr, sizeof(top_hdr), "%s/include/igni/igni.h", root);
    parse_header_file(top_hdr, "igni.h");

    char short_hdr[512];
    snprintf(short_hdr, sizeof(short_hdr), "%s/include/igni/short.h", root);
    parse_header_file(short_hdr, "short.h");

    for (int i = 0; i < hdr_count; i++) {
        char fpath[768];
        snprintf(fpath, sizeof(fpath), "%s/%s", core_dir, hdr_names[i]);
        parse_header_file(fpath, hdr_names[i]);
        free(hdr_names[i]);
    }

    /* Verify every curated symbol was actually found in headers (zero phantom docs!) */
    int missing = 0;
    for (int i = 0; i < k_curated_count; i++) {
        if (!sym_exists(k_curated[i].name)) {
            fprintf(stderr, "gen_api_docs: curated symbol '%s' not found in headers!\n", k_curated[i].name);
            missing++;
        }
    }
    if (missing > 0) {
        fprintf(stderr, "gen_api_docs: %d curated symbol(s) missing from headers\n", missing);
        return 1;
    }

    qsort(g_syms, (size_t)g_sym_count, sizeof(api_sym_t), cmp_syms);
    link_related_symbols();

    out_buf_t ob = { NULL, 0u, 0u };
    emit_header(&ob);
    if (!ob.data) {
        fprintf(stderr, "gen_api_docs: out of memory\n");
        return 1;
    }

    if (check_only) {
        size_t ex_len = 0u;
        char *existing = read_whole_file(out_path, &ex_len);
        bool match = (existing != NULL && ex_len == ob.len && memcmp(existing, ob.data, ob.len) == 0);
        free(existing);
        free(ob.data);
        if (!match) {
            fprintf(stderr, "gen_api_docs: %s is out of date with headers (run `make update-api-docs`)\n", out_path);
            return 1;
        }
        printf("gen_api_docs: %s is up to date (%d symbols)\n", out_path, g_sym_count);
        return 0;
    }

    FILE *fp = fopen(out_path, "wb");
    if (!fp) {
        fprintf(stderr, "gen_api_docs: cannot write %s\n", out_path);
        free(ob.data);
        return 1;
    }
    fwrite(ob.data, 1u, ob.len, fp);
    fclose(fp);
    printf("gen_api_docs: wrote %s (%d symbols, %zu bytes)\n", out_path, g_sym_count, ob.len);
    free(ob.data);
    return 0;
}
