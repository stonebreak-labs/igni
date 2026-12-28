/*
 * tools/gen_api_docs_params.h — Parameter Documentation & Parameter-List Parsing
 *
 * Included by tools/gen_api_docs.c to keep every tool file <= 1000 lines and
 * every function <= 220 lines under `igni lint --strict-hygiene`.
 */
#ifndef IGNI_GEN_API_DOCS_PARAMS_H
#define IGNI_GEN_API_DOCS_PARAMS_H

typedef struct {
    const char *name;
    const char *desc;
} api_param_desc_t;

static const api_param_desc_t k_param_descs[] = {
    { "ctx",                 "Active Igni context." },
    { "win",                 "Target window handle." },
    { "parent_win",          "Parent window that owns the popup." },
    { "root",                "Root container node to mount children into." },
    { "parent",              "Parent container node or parent scope." },
    { "node",                "Target retained scene node handle." },
    { "child",               "Child node handle." },
    { "scope",               "Reactive scope handle." },
    { "sig",                 "Reactive signal handle." },
    { "s",                   "Reactive signal handle." },
    { "str_sig",             "Reactive UTF-8 string signal." },
    { "rgba_sig",            "Reactive RGBA color signal." },
    { "f32_sig",             "Reactive float signal." },
    { "bool_sig",            "Reactive boolean signal." },
    { "cond_sig",            "Boolean signal controlling which branch mounts." },
    { "dep_sig",             "Signal whose changes trigger a clean scope remount." },
    { "key_sig",             "Integer signal selecting the active branch." },
    { "list_sig",            "Pointer signal pointing to list backing data." },
    { "active_sig",          "Optional bool signal pausing updates when false." },
    { "total_count_sig",     "Reactive int32 signal holding total row count." },
    { "scroll_parent",       "Scrollable container hosting virtualized rows." },
    { "row_height_rem",      "Fixed height of each virtualized row in rem." },
    { "overscan",            "Extra rows kept mounted above and below the viewport." },
    { "doc",                 "Target gap-buffer document handle." },
    { "act",                 "Target scope-owned ig_action_t mutation handle." },
    { "req",                 "Value-type async request completion handle." },
    { "arg",                 "Optional payload argument passed to the action runner and rollback hooks." },
    { "res",                 "Target scope-owned ig_resource_t async data handle." },
    { "ch",                  "Target scope-owned ig_channel_t duplex wire channel." },
    { "tp",                  "Transport vtable implementing connect, send_raw, close, and destroy." },
    { "req_id",              "Monotonic non-zero RPC correlation identifier." },
    { "trace_ndjson",        "Recorded NDJSON trace text driving replay connect, match, and stream frames." },
    { "trace_len",           "Byte length of trace_ndjson." },
    { "chaos_cfg",           "Optional deterministic network chaos settings (NULL inherits context chaos)." },
    { "event_key",           "Monotonic event identifier used to deduplicate toasts across window remounts." },
    { "bank",                "Fixed-capacity multi-channel stream smoother bank (up to 64 channels)." },
    { "dt_sec",              "Elapsed frame delta time in seconds (clamped safely internally)." },
    { "acc",                 "Wrap-safe monotonic phase integrator state." },
    { "phase_io",            "In/out pointer to the current wrapped shader phase in radians." },
    { "mod_val",             "Non-negative audio or telemetry modulation value scaling phase speed." },
    { "agent",               "Target scope-owned ig_agent_t controller." },
    { "req_token",           "Monotonic uint64 request generation token matching ig_agent_active_token()." },
    { "endpoint",            "OpenAI-compatible completions endpoint URL." },
    { "model",               "Model identifier sent in serialized completion payloads." },
    { "prompt",              "UTF-8 prompt text." },
    { "user_prompt",         "UTF-8 prompt text." },
    { "extra_context",       "Optional context appended to the user turn payload without cluttering visible chat text." },
    { "chunk",               "Incoming SSE, NDJSON, or JSON byte slice." },
    { "err_msg",             "Human-readable transport or server error message." },
    { "call_id",             "Tool call identifier passed to ig_agent_tool_exec_fn." },
    { "result_json",         "RFC 8259 JSON string returned as the tool execution output." },
    { "turn_idx",            "Zero-based conversation turn index." },
    { "step_idx",            "Zero-based tool-step index within a turn." },
    { "state",               "Tool-step execution state (ACTIVE, DONE, WARN, or ERROR)." },
    { "metric",              "Optional right-aligned monospace metric badge text." },
    { "code_title",          "Header title displayed on an expandable code drawer." },
    { "code_text",           "Source code payload displayed inside a tool-step code drawer." },
    { "expanded",            "True to expand the code drawer, false to collapse it." },
    { "streaming",           "True for live pin-to-bottom streaming code view, false for syntax-highlighted IG_CODE_BLOCK." },
    { "json",                "UTF-8 JSON object string to inspect." },
    { "out_buf",             "Growable ig_str_buf_t receiving unescaped or escaped UTF-8 output." },
    { "out_val",             "Output pointer receiving the parsed 32-bit integer." },
    { "spec",                "Designated-initializer configuration struct." },
    { "desc",                "Configuration descriptor struct." },
    { "in",                  "Layout input struct (Flexbox, Grid, sizing, scroll)." },
    { "style",               "Visual style struct (fill, border, shadow, blur)." },
    { "kind",                "Retained node kind (box, text, icon, vector, shader)." },
    { "role",                "Semantic accessibility role enum." },
    { "state_mask",          "Bitmask of IG_A11Y_STATE_* flags." },
    { "on",                  "True to set the state bits, false to clear them." },
    { "level",               "Semantic heading level (1 through 6)." },
    { "display",             "Display mode (IG_DISPLAY_FLEX, GRID, or NONE)." },
    { "spans",               "Array of inline styled ig_text_span_t runs." },
    { "ud",                  "Opaque user data pointer forwarded to callbacks." },
    { "fn",                  "Callback function pointer." },
    { "cb",                  "Callback function pointer." },
    { "mount_then",          "Mount callback invoked when condition is true." },
    { "mount_else",          "Optional mount callback invoked when condition is false." },
    { "mount_fn",            "Mount callback invoked inside the branch's owned scope." },
    { "mount_row",           "Row mount callback invoked once per unique 64-bit key." },
    { "count_fn",            "Callback returning the current item count." },
    { "key_fn",              "Callback returning a stable 64-bit key per item." },
    { "initial",             "Initial value stored on creation." },
    { "initial_utf8",        "Initial value stored on creation." },
    { "v",                   "Value or numeric extent." },
    { "val",                 "Value or numeric extent." },
    { "all",                 "Value or numeric extent." },
    { "size",                "Allocation size in bytes." },
    { "count",               "Element or item count." },
    { "capacity",            "Number of slots to pre-allocate." },
    { "alloc",               "Pluggable memory allocator (e.g. ig_alloc_default())." },
    { "out",                 "Output buffer populated by the call." },
    { "out_w",               "Optional output pointer receiving logical width." },
    { "out_h",               "Optional output pointer receiving logical height." },
    { "out_local_pt",        "Optional output receiving local coordinates inside the hit node." },
    { "rep",                 "Audit report collecting detected issues." },
    { "tok",                 "Active semantic token table." },
    { "theme",               "Theme palette record." },
    { "preset",              "Built-in theme preset enum." },
    { "is_dark",             "True for dark palette, false for light palette." },
    { "enabled",             "True to enable, false to disable." },
    { "force",               "Force full recompilation even if no nodes are dirty." },
    { "fmt",                 "printf-style format string." },
    { "text",                "UTF-8 text string." },
    { "str",                 "UTF-8 text string." },
    { "utf8",                "UTF-8 text string." },
    { "len",                 "Byte length of the UTF-8 buffer." },
    { "line",                "Single line of source text to tokenize." },
    { "lang",                "Built-in language enum (IG_LANG_C11, JSON, SH)." },
    { "name",                "Language or identifier name string." },
    { "name_str",            "Unique string literal hashed to a 64-bit context key." },
    { "label",               "Human-readable accessible label string." },
    { "title",               "Window or document title string." },
    { "hash",                "URL hash route string (e.g. \"#/docs/api\")." },
    { "route",               "URL hash route string (e.g. \"#/docs/api\")." },
    { "url",                 "Validated http:// or https:// URL string." },
    { "color",               "sRGB RGBA color value." },
    { "opacity",             "Opacity multiplier in [0.0..1.0]." },
    { "w",                   "Logical extent or flex weight." },
    { "h",                   "Logical extent or flex weight." },
    { "x",                   "Logical coordinate or padding extent." },
    { "y",                   "Logical coordinate or padding extent." },
    { "dx",                  "Scroll delta in logical pixels." },
    { "dy",                  "Scroll delta in logical pixels." },
    { "dpi_scale",           "Monitor HiDPI scale factor (e.g. 1.0, 1.25, 2.0)." },
    { "avail_w",             "Available width in logical pixels." },
    { "rem_val",             "Length in rem units." },
    { "base_font_px",        "Root font size in logical pixels (10..36 px)." },
    { "zoom",                "Runtime font zoom multiplier (0.5..2.5)." },
    { "bp",                  "Responsive breakpoint threshold (IG_BP_XS..IG_BP_XL)." },
    { "delay_ms",            "Delay before firing in milliseconds." },
    { "interval_ms",         "Repeating interval in milliseconds." },
    { "duration_ms",         "Display duration before auto-dismiss (ms)." },
    { "touch_id",            "OS or browser touch-point identifier (e.g. PointerEvent.pointerId / wl_touch id)." },
    { "time_ms",             "Monotonic event timestamp in milliseconds." },
    { "tone",                "Semantic tone (Accent, Success, Warning, Danger)." },
    { "type",                "Event type to listen for (e.g. IG_EV_CLICK)." },
    { "capture",             "True for top-down capture phase, false for bubble phase." },
    { "argc",                "Command-line argument count from main()." },
    { "argv",                "Command-line argument vector from main()." },
    { "key",                 "64-bit context key created via IG_CONTEXT_KEY()." },
    { "value",               "Opaque data pointer passed to consumer." },
    { "payload",             "Opaque data pointer passed to consumer." },
    { "target",              "Target node or numeric animation target." },
    { "prop",                "Paint-only visual property to animate." },
    { "cfg",                 "Spring stiffness/damping configuration." },
    { "modal_root",          "Dialog container inside which Tab focus cycles." },
    { "restore_focus",       "Node to refocus when the modal closes." },
    { "backend",             "Platform adapter vtable pointer." },
    { "loader_or_null",      "Optional host callback to override default theme colors." },
    { "id",                  "Numeric command ID passed to the callback." },
    { "sh",                  "Registered custom GPU fragment shader handle." },
    { "shader",              "Registered custom GPU fragment shader handle." },
    { "sub",                 "Active display-rate frame subscription handle." },
    { "st",                  "Wheel stepper state struct." },
    { "threshold_px",        "Smooth touchpad pixel distance required to emit one discrete step." },
    { "horizontal",          "True to step horizontal wheel axis, false for vertical axis." },
    { "slop_px",             "Movement distance in logical px before drag activation or long-press cancel." },
    { "axis_mode",           "Drag axis-lock constraint mode (FREE, LOCK_X, LOCK_Y, or AUTO)." },
    { "lp",                  "Long-press recognizer state struct." },
    { "hold_ms",             "Hold duration in milliseconds before long-press fires." },
    { "now_ms",              "Current monotonic timestamp in milliseconds." },
    { "ev",                  "Input event payload delivered by the core event router." },
    { "before_bytes",        "UTF-8 byte count to delete immediately before the cursor." },
    { "after_bytes",         "UTF-8 byte count to delete immediately after the cursor." },
    { "v120_x",              "Raw Wayland axis_value120 delta (+/-120 per discrete detent)." },
    { "v120_y",              "Raw Wayland axis_value120 delta (+/-120 per discrete detent)." },
    { "source",              "Wheel input source classification (mouse, touchpad, or continuous)." },
    { "smooth",              "True for high-resolution smooth touchpad scroll deltas." },
    { "utf8_text",           "Optional UTF-8 text string produced by the key event." },
    { "avail_h",             "Available height constraint in logical pixels." },
    { "fit_w",               "True to compute snug natural content width." },
    { "fit_h",               "True to compute snug natural content height." },
    { "out_rect",            "Output pointer receiving the resolved logical pixel rectangle." },
    { "sans_ascent_em",      "Font metric ratio in em units for exact baseline alignment." },
    { "sans_descent_em",     "Font metric ratio in em units for exact baseline alignment." },
    { "mono_ascent_em",      "Font metric ratio in em units for exact baseline alignment." },
    { "mono_descent_em",     "Font metric ratio in em units for exact baseline alignment." },
    { "scale",               "Offscreen render resolution multiplier in [0.25..1.0]." },
    { "target_fps",          "Target display frame rate used by Dynamic Resolution Scaling." },
    { "min_scale",           "Minimum resolution scale floor [0.25..1.0] for Dynamic Resolution Scaling." },
    { "fallback_idx",        "Default option index returned immediately in shipping builds (typically 0)." },
    { "category",            "Grouping label shown in the Command Palette." },
    { "shortcut",            "Optional shortcut hint string (e.g. \"Ctrl+K\")." },
    { "message",             "Toast notification message text." },
    { "mgr",                 "Window overlay manager handle." },
    { "pal",                 "Command Palette handle." },
    { "plan",                "Output render plan populated by compilation." },
    { "params",              "Array of custom float uniforms uploaded to u_params." },
    { "float_count",         "Number of float uniforms (up to 96)." },
    { "ic",                  "Built-in 24x24 vector icon enum." },
    { "icon",                "Built-in 24x24 vector icon enum." },
    { "c1x",                 "First cubic Bezier control point coordinate." },
    { "c1y",                 "First cubic Bezier control point coordinate." },
    { "c2x",                 "Second cubic Bezier control point coordinate." },
    { "c2y",                 "Second cubic Bezier control point coordinate." },
    { "out_tracks",          "Output array receiving parsed CSS Grid tracks." },
    { "out_count",           "Output pointer receiving parsed track count." },
    { "out_auto_fit",        "Output flag set true when repeat(auto-fit, ...) is used." },
    { "out_auto_fit_track",  "Output track spec for auto-fit columns." },
    { "in_block_comment",    "True if line starts inside a /* ... */ block comment." },
    { "out_in_block_comment","Output block-comment state at end of line." },
    { "out_spans",           "Output array receiving highlighted text spans." },
    { "T",                   "C struct type (state struct for STATE or prop spec struct for COMPONENT/CONTAINER)." },
    { "fn_name",             "Function identifier generated for the custom component or slotted container." },
    { "spec_t",              "Designated-initializer C struct type holding custom component or container props." },
    { "ctx_var",             "Local ig_ctx_t * variable name bound inside the component or container body." },
    { "spec_var",            "Local non-NULL const spec_t * variable name bound inside the body (zero-defaulted when omitted)." },
    { "items",               "Array of menu item entries (deep-cloned by Igni)." },
    { "t",                   "Top padding extent in rem." },
    { "r",                   "Right padding extent in rem." },
    { "l",                   "Left padding extent in rem." },
    { "fields",              "Optional C11 designated initializers wrapped automatically into a compound literal." },
    { "max_spans",           "Capacity of out_spans array." },
    { "km",                  "Scoped ig_keymap_t command registry handle." },
    { "cmd_id",              "Non-zero command identifier registered in the keymap." },
    { "chord",               "Portable shortcut chord string (e.g. \"Ctrl+S\", \"Alt+Up\", \"F2\")." },
    { "out_key",             "Output pointer receiving the parsed key code." },
    { "out_mods",            "Output pointer receiving the parsed IG_MOD_* modifier bitmask." },
    { "cmd_ids",             "Array of command IDs (0 inserts a visual separator)." },
    { "out_items",           "Output array populated with ig_menu_item_t entries." },
    { "cap",                 "Maximum output buffer or array capacity." },
    { "sel",                 "Scope-owned ig_selection_t multi-selection controller." },
    { "mode",                "Configuration or selection mode enum." },
    { "index",               "Zero-based item or cell index." },
    { "total_count",         "Total number of items in the backing collection." },
    { "key_at",              "Callback returning the stable 64-bit key for an item index." },
    { "mods",                "Keyboard modifier bitmask (IG_MOD_CTRL, IG_MOD_SHIFT, etc.)." },
    { "slice",               "Opaque IG_FOR_SLICE runtime handle passed to row mount callbacks." },
    { "index_sig",           "Reactive i32 signal tracking the item's live index inside the slice." },
    { "vg",                  "Virtualized 2D grid runtime controller handle." },
    { "vp",                  "2D pan/zoom viewport camera controller." },
    { "min_zoom",            "Minimum allowed camera zoom scale (e.g. 0.25)." },
    { "max_zoom",            "Maximum allowed camera zoom scale (e.g. 8.0)." },
    { "change_sig",          "Reactive i32 signal incremented on pan/zoom for 0-layout repaints." },
    { "local_x",             "Canvas-local anchor coordinate in logical pixels." },
    { "local_y",             "Canvas-local anchor coordinate in logical pixels." },
    { "factor",              "Multiplicative zoom factor (e.g. 1.25 to zoom in, 0.8 to zoom out)." },
    { "world_pt",            "Point in world-space coordinates." },
    { "local_pt",            "Point in canvas-local screen pixel coordinates." },
    { "world_bounds",        "World-space bounding box to frame inside the canvas." },
    { "canvas_size",         "Current canvas rectangle in logical pixels." },
    { "pad_px",              "Inner margin in logical pixels around fitted world bounds." },
    { "sx",                  "2D scale factor along the X or Y axis." },
    { "sy",                  "2D scale factor along the X or Y axis." },
    { "alpha",               "Opacity factor in [0.0..1.0]." },
    { "local_rect",          "Rectangle in the current painter coordinate space." },
    { "rect",                "Rectangle in the current painter coordinate space." },
    { "radius",              "Per-corner rounding radii (ig_radii_t)." },
    { "fill",                "Fill sRGB RGBA color." },
    { "border_w",            "Stroke border width in logical pixels (0 for no border)." },
    { "border_color",        "Border stroke sRGB RGBA color." },
    { "inner_rim",           "Top inner specular rim intensity in [0..1] (0 disables)." },
    { "angle_deg",           "Linear gradient angle in degrees." },
    { "stops",               "Array of gradient color stops." },
    { "stop_count",          "Number of gradient stops in stops[]." },
    { "ox",                  "Shadow offset in logical pixels." },
    { "oy",                  "Shadow offset in logical pixels." },
    { "blur",                "Gaussian shadow blur radius in logical pixels." },
    { "spread",              "Shadow spread expansion in logical pixels." },
    { "width",               "Vector stroke width in logical pixels." },
    { "dash_len",            "Length of each drawn dash segment." },
    { "gap_len",             "Length of each empty gap between dashes." },
    { "phase_offset",        "Starting dash pattern offset for marching-ants animation." },
    { "p0",                  "Curve start or end endpoint." },
    { "p1",                  "Curve start or end endpoint." },
    { "c",                   "Quadratic Bezier control point." },
    { "cx",                  "Center coordinate of the circle or arc." },
    { "cy",                  "Center coordinate of the circle or arc." },
    { "a0_rad",              "Start or end angle in radians." },
    { "a1_rad",              "Start or end angle in radians." },
    { "stroke_w",            "Outline stroke width (0 for no stroke)." },
    { "stroke_color",        "Outline stroke RGBA color." },
    { "pts",                 "Array of 2D vertex points." },
    { "closed",              "True to close the polyline back to the first vertex." },
    { "pos",                 "2D text anchor position." },
    { "align",               "Horizontal text alignment (IG_ALIGN_START, CENTER, or END)." },
    { "weight",              "Font weight constant (IG_FONT_WEIGHT_REGULAR..BOLD)." },
    { "image",               "Uploaded GPU ig_image_t texture handle." },
    { "img",                 "Uploaded GPU ig_image_t texture handle." },
    { "image_sig",           "Reactive i32 signal storing an ig_image_t GPU texture handle." },
    { "image_b_sig",         "Reactive i32 signal storing an ig_image_t GPU texture handle." },
    { "fit",                 "Image aspect-ratio fit mode (CONTAIN, COVER, or FILL)." },
    { "tint",                "Multiplicative RGBA color tint." },
    { "hit_id",              "Non-zero 64-bit application identifier reported to on_hit." },
    { "cursor",              "Pointer cursor shown when hovering this hit region." },
    { "tooltip",             "Optional hover/focus tooltip text (copied safely; NULL clears)." },
    { "canvas_node",         "Retained IG_CANVAS_2D node handle." },
    { "prefs",               "Open ig_prefs_t persistent preference store handle." },
    { "default_val",         "Fallback value used when the preference key is not yet stored." },
    { "duration_sec",        "Transition duration in seconds." },
    { "ease",                "Easing curve enum (ig_ease_t)." },
    { "find",                "Per-window ig_find_t Find-in-Page controller." },
    { "query",               "UTF-8 search query string." },
    { "source",              "External virtualized search/reveal source callbacks." },
    { "src_sig",             "Source reactive signal formatted into a string memo." },
    { "ap",                  "Standard C va_list of printf format arguments." }
};

static const char *param_desc_for(const char *pname, const char *ptype) {
    if (ptype) {
        if (strcmp(pname, "s") == 0 && strstr(ptype, "char"))          return "Null-terminated UTF-8 string.";
        if (strcmp(pname, "h") == 0 && strstr(ptype, "history"))       return "Route history stack instance.";
        if (strcmp(pname, "p") == 0 && strstr(ptype, "painter"))       return "Active immediate 2D painter handle.";
        if (strcmp(pname, "p") == 0 && strstr(ptype, "path"))          return "2D vector path builder.";
        if (strcmp(pname, "p") == 0 && strstr(ptype, "pinch"))         return "Two-finger pinch-zoom recognizer state struct.";
        if (strcmp(pname, "b") == 0 && strstr(ptype, "str_buf"))       return "Growable UTF-8 string buffer.";
        if (strcmp(pname, "b") == 0 && strstr(ptype, "rgba"))          return "Second RGBA color.";
        if (strcmp(pname, "a") == 0 && strstr(ptype, "rgba"))          return "First RGBA color.";
        if (strcmp(pname, "bg") == 0 && strstr(ptype, "rgba"))         return "Background RGBA color.";
        if (strcmp(pname, "id") == 0 && strstr(ptype, "char"))         return "Stable string key identifying the Workbench A/B review group.";
        if (strcmp(pname, "g") == 0 && strstr(ptype, "drag_gesture"))  return "Drag gesture recognizer state struct.";
        if (strcmp(pname, "l") == 0 && strstr(ptype, "ig_len_t"))      return "Encoded 4-byte zero-bitfield ig_len_t length value.";
        if (strcmp(pname, "u") == 0 && strstr(ptype, "ig_len_unit"))   return "Length unit tag (AUTO, PX, REM, PCT, FR, GROW, or FIT).";
        if (strcmp(pname, "key") == 0 && strstr(ptype, "char"))        return "Object field or lookup key string.";
        if (strcmp(pname, "cursor") == 0 && strstr(ptype, "size_t"))   return "In/out iteration byte cursor (initialize to 0).";
        if (strcmp(pname, "in") == 0 && strstr(ptype, "float"))        return "Input float sample array.";
        if (strcmp(pname, "cfg") == 0 && strstr(ptype, "smooth"))      return "Continuous-time smoothing configuration (NULL for defaults).";
        if (strcmp(pname, "cfg") == 0 && strstr(ptype, "peak_hold"))   return "Kinematic peak-hold configuration (NULL for defaults).";
        if (strcmp(pname, "cfg") == 0 && strstr(ptype, "chaos"))       return "Optional deterministic network-chaos configuration (NULL to disable).";
    }
    if (strcmp(pname, "b") == 0) return "Bottom padding extent in rem.";
    size_t n = sizeof(k_param_descs) / sizeof(k_param_descs[0]);
    for (size_t i = 0u; i < n; i++) {
        if (strcmp(pname, k_param_descs[i].name) == 0) return k_param_descs[i].desc;
    }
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

#endif /* IGNI_GEN_API_DOCS_PARAMS_H */
