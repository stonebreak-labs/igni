/**
 * site/studio/studio_bridge.js — Flagship Site Lazy Studio Compiler & Local AI Bridge
 *
 * Site-owned extension loaded strictly on-demand via mountIgni(..., { extraImports })
 * when the user enters #/studio and triggers a C11 compile or Local Server AI prompt.
 * Zero bytes downloaded on #/, #/docs, #/components, #/benchmarks, or any other route.
 */

const STUDIO_AI_SHORT_CHEATSHEET = [
  "Igni Pure ISO C11 (<igni/short.h>) Exact API Cheat Sheet:",
  "- Required header: `#include <igni/short.h>` (ZERO OS/POSIX/stdio/stdlib headers!).",
  "- Required entry point: `void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud)`.",
  "- State allocation: `my_t *s = STATE(ctx, my_t);` (never mutable static UI globals).",
  "- Typed signals: `ig_sig_f32_t temp = ig_tsig_f32(ctx, 75.0f);`, `ig_sig_bool_t on = ig_tsig_bool(ctx, true);`, `ig_sig_i32_t n = ig_tsig_i32(ctx, 0);`.",
  "- Read/write typed signals: `ig_get(ctx, s->temp)` and `ig_set(ctx, s->temp, v)`. Pass `.sig` to widget fields (e.g. `.value = s->temp.sig`, `.checked = s->on.sig`).",
  "- Computed reactive strings/values: `ig_sig_t lbl = ig_memo_str(ctx, fmt_fn, s);` (`static void fmt_fn(ig_ctx_t *c, ig_str_buf_t *b, void *u) { ig_str_fmt(b, \"...\"); }`), `ig_sig_t frac = ig_memo_f32(ctx, frac_fn, s);`, `ig_sig_t tone = ig_memo_i32(ctx, tone_fn, s);`. Memos are ALREADY `ig_sig_t` (pass `s->lbl`, NOT `s->lbl.sig`!).",
  "- CRITICAL: Every widget macro takes NAMED C11 designated initializers (`.field = val`), NEVER positional args (except `TEXT(\"literal\", ...)` and `TEXT_BIND(sig, ...)` where arg 1 is the string/signal):",
  "  * `MOUNT(ctx, root) { ... }`",
  "  * `CARD(.title = \"...\", .elev = IG_ELEV_1, .gap = rem(0.6f)) { ... }`",
  "  * `BOX(.layout = { .dir = IG_DIR_COL, .gap = rem(0.5f), .pad = pad_rem(0.75f), .w = pct(100.0f) }, .style = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.5f }) { ... }`",
  "  * `ROW(.gap = rem(0.5f), .wrap = true, .align_y = IG_CENTER) { ... }`",
  "  * `COL(.gap = rem(0.5f)) { ... }`",
  "  * `TEXT(\"Static text\", .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true)`",
  "  * `TEXT_BIND(s->lbl, .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .overflow = IG_TEXT_ELLIPSIS)` (or `.wrap = true`)",
  "  * `SLIDER(.label = \"CPU Temp\", .value = s->temp.sig, .min_val = 30.0f, .max_val = 100.0f, .step = 1.0f)` (fields are `.min_val`/`.max_val`, NOT `.min`/`.max`!)",
  "  * `TOGGLE(.label = \"Fan Boost\", .checked = s->on.sig)` / `CHECKBOX(.label = \"...\", .checked = s->ok.sig)`",
  "  * `BUTTON(.label = \"Reset\", .variant = IG_BTN_SOLID, .on_click = on_reset, .ud = s)` (variants: `IG_BTN_SOLID`, `IG_BTN_SURFACE`, `IG_BTN_GHOST`, `IG_BTN_DANGER`)",
  "  * `BADGE(.text = \"Nominal\", .tone = IG_TONE_SUCCESS)` or `BADGE(.label_sig = s->b_txt, .tone_sig = s->b_tone)` (static label field is `.text`! tones: `IG_TONE_DEFAULT`, `IG_TONE_ACCENT`, `IG_TONE_SUCCESS`, `IG_TONE_WARNING`, `IG_TONE_DANGER`)",
  "  * `PROGRESS_BAR(.label = \"Thermal Load\", .value = s->norm_sig, .tone = IG_TONE_ACCENT)` (`.value` MUST be normalized `[0.0f..1.0f]`; there is NO `.max` field!)",
  "- Use ONLY standard ASCII (`->`, NOT unicode arrows, NO degree symbol — write `C`), define all `static` callbacks/helpers BEFORE `on_mount`, and use semantic tokens (`IG_TOK_SURFACE_CARD`, `IG_TOK_SURFACE_ELEVATED`, `IG_TOK_SURFACE_TINTED`, `IG_TOK_FG_PRIMARY`, `IG_TOK_FG_SECONDARY`).",
  "- Minimal compiling example:",
  "```c",
  "#include <igni/short.h>",
  "typedef struct {",
  "    ig_sig_f32_t  temp;",
  "    ig_sig_bool_t boost;",
  "    ig_sig_t      readout;",
  "    ig_sig_t      norm;",
  "    ig_sig_t      b_txt;",
  "    ig_sig_t      b_tone;",
  "} cpu_card_t;",
  "static void on_reset(ig_ev_t *ev, void *ud) {",
  "    cpu_card_t *s = (cpu_card_t *)ud;",
  "    BATCH(ev->ctx) { ig_set(ev->ctx, s->temp, 55.0f); ig_set(ev->ctx, s->boost, false); }",
  "}",
  "static void fmt_ro(ig_ctx_t *c, ig_str_buf_t *b, void *u) {",
  "    cpu_card_t *s = (cpu_card_t *)u;",
  "    ig_str_fmt(b, \"CPU: %d C | Fan Boost: %s\", (int)(ig_get(c, s->temp) + 0.5f), ig_get(c, s->boost) ? \"On\" : \"Off\");",
  "}",
  "static float calc_norm(ig_ctx_t *c, void *u) {",
  "    float t = ig_get(c, ((cpu_card_t *)u)->temp);",
  "    float n = (t - 30.0f) / 70.0f;",
  "    return n < 0.0f ? 0.0f : (n > 1.0f ? 1.0f : n);",
  "}",
  "static void fmt_badge(ig_ctx_t *c, ig_str_buf_t *b, void *u) {",
  "    float t = ig_get(c, ((cpu_card_t *)u)->temp);",
  "    ig_str_fmt(b, t >= 80.0f ? \"Hot\" : \"Nominal\");",
  "}",
  "static int32_t calc_tone(ig_ctx_t *c, void *u) {",
  "    return ig_get(c, ((cpu_card_t *)u)->temp) >= 80.0f ? (int32_t)IG_TONE_WARNING : (int32_t)IG_TONE_SUCCESS;",
  "}",
  "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {",
  "    (void)win; (void)ud;",
  "    cpu_card_t *s = STATE(ctx, cpu_card_t);",
  "    s->temp    = ig_tsig_f32(ctx, 55.0f);",
  "    s->boost   = ig_tsig_bool(ctx, false);",
  "    s->readout = ig_memo_str(ctx, fmt_ro, s);",
  "    s->norm    = ig_memo_f32(ctx, calc_norm, s);",
  "    s->b_txt   = ig_memo_str(ctx, fmt_badge, s);",
  "    s->b_tone  = ig_memo_i32(ctx, calc_tone, s);",
  "    MOUNT(ctx, root) {",
  "        CARD(.title = \"CPU Thermal Monitor\", .elev = IG_ELEV_1, .gap = rem(0.6f)) {",
  "            ROW(.gap = rem(0.5f), .wrap = true, .align_y = IG_CENTER) {",
  "                TEXT_BIND(s->readout, .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);",
  "                BADGE(.label_sig = s->b_txt, .tone_sig = s->b_tone);",
  "            }",
  "            SLIDER(.label = \"Temperature (30-100 C)\", .value = s->temp.sig, .min_val = 30.0f, .max_val = 100.0f, .step = 1.0f);",
  "            PROGRESS_BAR(.label = \"Thermal Load\", .value = s->norm, .tone = IG_TONE_ACCENT);",
  "            ROW(.gap = rem(0.6f), .wrap = true, .align_y = IG_CENTER) {",
  "                TOGGLE(.label = \"Fan Boost\", .checked = s->boost.sig);",
  "                BUTTON(.label = \"Reset\", .variant = IG_BTN_SOLID, .on_click = on_reset, .ud = s);",
  "            }",
  "        }",
  "    }",
  "}",
  "```",
].join("\n");

const STUDIO_AI_SYSTEM_PROMPT = [
  "You are an Igni pure-ISO-C11 UI coding agent paired with the live Igni Workbench.",
  "Write 1 concise sentence followed by a fenced ```c ... ``` block defining `void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud)`.",
  STUDIO_AI_SHORT_CHEATSHEET,
].join("\n");

const STUDIO_AI_AGENT_SYSTEM_PROMPT = [
  "You are an Igni pure-ISO-C11 UI coding agent paired with the live Igni Workbench.",
  "You have real Workbench tools: read_studio_code, write_studio_code, patch_studio_code, workbench_set_breakpoint, workbench_get_pins, workbench_resolve_pin, and workbench_open_ab.",
  "Workflow (STRICT):",
  "- ALWAYS use the Workbench tools: call write_studio_code({ code }) for new cards/widgets, or read_studio_code() then patch_studio_code({ search, replace }) for targeted edits.",
  "- NEVER paste raw ```c code blocks or raw JSON in chat replies; always use the Workbench tools and keep chat replies to 1-2 crisp plain-English sentences.",
  "- Every write_studio_code / patch_studio_code call compiles live via cc.wasm and runs ig_wb_run_stage_audit(), returning { ok, compile_ms, error, audit_issues, open_pins, open_pin_ids, first_issue }.",
  "- If ok is false or audit_issues > 0, immediately fix the exact C11 error or WCAG issue and call write_studio_code / patch_studio_code again before finishing.",
  "- Whenever open Workbench review pins exist (in the prompt context or when open_pins > 0 / open_pin_ids is non-empty in a tool result): FIRST call patch_studio_code or write_studio_code so your fix compiles live on the stage, and THEN call workbench_resolve_pin({ id, reply }) for each ID in open_pin_ids BEFORE giving your final reply. Never ask the user for a pin ID.",
  "- Optionally call workbench_set_breakpoint({ breakpoint: \"xs\" }) to verify narrow layout and restore \"full\".",
  "- Once ok is true, audit_issues is 0, and every addressed open pin has been resolved with workbench_resolve_pin, stop calling tools and reply with 1-2 crisp plain-English sentences summarizing what changed.",
  STUDIO_AI_SHORT_CHEATSHEET,
  "IMPORTANT: NEVER paste raw ```c code blocks or raw JSON in chat replies. Always call write_studio_code / patch_studio_code to edit studio.c, and ALWAYS call workbench_resolve_pin({ id, reply }) for each open pin you fixed before your final reply.",
].join("\n");

const STUDIO_AI_TOOLS = [
  {
    type: "function",
    function: {
      name: "read_studio_code",
      description: "Read the current live studio.c source code with 1-based line numbers.",
      parameters: { type: "object", properties: {}, required: [] },
    },
  },
  {
    type: "function",
    function: {
      name: "patch_studio_code",
      description: "Apply a targeted in-place replacement in studio.c, compile live via cc.wasm, and run the WCAG/layout stage auditor.",
      parameters: {
        type: "object",
        properties: {
          search:  { type: "string", description: "Exact existing snippet in studio.c to replace." },
          replace: { type: "string", description: "Replacement C11 snippet." },
        },
        required: ["search", "replace"],
      },
    },
  },
  {
    type: "function",
    function: {
      name: "write_studio_code",
      description: "Write a complete studio.c file defining void on_mount(...), compile live via cc.wasm, and run the WCAG/layout stage auditor.",
      parameters: {
        type: "object",
        properties: {
          code: { type: "string", description: "Complete pure ISO C11 studio.c source starting with #include <igni/short.h>." },
        },
        required: ["code"],
      },
    },
  },
  {
    type: "function",
    function: {
      name: "workbench_set_breakpoint",
      description: "Switch the real Igni Workbench viewport breakpoint and run the stage auditor.",
      parameters: {
        type: "object",
        properties: {
          breakpoint: { type: "string", enum: ["full", "xs", "sm", "md", "lg"], description: "Target Workbench breakpoint." },
        },
        required: ["breakpoint"],
      },
    },
  },
  {
    type: "function",
    function: {
      name: "workbench_get_pins",
      description: "Read all open user Review Pins anchored on the Workbench stage as JSON.",
      parameters: { type: "object", properties: {}, required: [] },
    },
  },
  {
    type: "function",
    function: {
      name: "workbench_resolve_pin",
      description: "Resolve an open Workbench Review Pin by ID with a concise verification reply.",
      parameters: {
        type: "object",
        properties: {
          id:    { type: "integer", description: "Numeric Review Pin ID." },
          reply: { type: "string",  description: "Short resolution note describing what was fixed." },
        },
        required: ["id"],
      },
    },
  },
  {
    type: "function",
    function: {
      name: "workbench_open_ab",
      description: "Open the Workbench A/B Review sidebar and optionally select variant index 0, 1, or 2.",
      parameters: {
        type: "object",
        properties: {
          option: { type: "integer", description: "Optional A/B option index (0=Original, 1=Option A, 2=Option B)." },
        },
        required: [],
      },
    },
  },
];

const STUDIO_KNOWN_TOOLS = new Set(STUDIO_AI_TOOLS.map((t) => t.function.name));

function tryParseLooseJson(raw) {
  const s = String(raw || "").trim();
  if (!s || (s[0] !== "{" && s[0] !== "[")) return null;
  try { return JSON.parse(s); } catch {}
  /* Local 7B models occasionally emit literal newlines/tabs inside JSON string values */
  let fixed = "";
  let inStr = false;
  let esc = false;
  for (let i = 0; i < s.length; i++) {
    const ch = s[i];
    if (inStr) {
      if (esc) {
        fixed += ch;
        esc = false;
      } else if (ch === "\\") {
        fixed += ch;
        esc = true;
      } else if (ch === "\"") {
        fixed += ch;
        inStr = false;
      } else if (ch === "\n") {
        fixed += "\\n";
      } else if (ch === "\r") {
        fixed += "\\r";
      } else if (ch === "\t") {
        fixed += "\\t";
      } else {
        fixed += ch;
      }
    } else {
      if (ch === "\"") inStr = true;
      fixed += ch;
    }
  }
  try { return JSON.parse(fixed); } catch { return null; }
}

function findBalancedJsonSpans(text) {
  const spans = [];
  const s = String(text || "");
  const n = s.length;
  let i = 0;
  while (i < n) {
    const ch = s[i];
    if (ch !== "{" && ch !== "[") { i++; continue; }
    const openCh = ch;
    const closeCh = (openCh === "{") ? "}" : "]";
    let depth = 0;
    let inStr = false;
    let esc = false;
    let j = i;
    for (; j < n; j++) {
      const c = s[j];
      if (inStr) {
        if (esc) { esc = false; }
        else if (c === "\\") { esc = true; }
        else if (c === "\"") { inStr = false; }
      } else {
        if (c === "\"") { inStr = true; }
        else if (c === openCh) { depth++; }
        else if (c === closeCh) {
          depth--;
          if (depth === 0) {
            spans.push({ start: i, end: j + 1, text: s.slice(i, j + 1) });
            i = j + 1;
            break;
          }
        }
      }
    }
    if (depth !== 0) i++;
  }
  return spans;
}

function collectKnownToolCalls(parsed, mySeq, step, outArr) {
  if (!parsed || typeof parsed !== "object") return false;
  if (Array.isArray(parsed)) {
    let any = false;
    for (const item of parsed) {
      if (collectKnownToolCalls(item, mySeq, step, outArr)) any = true;
    }
    return any;
  }
  const fnObj = (parsed.function && typeof parsed.function === "object") ? parsed.function : parsed;
  const name = (typeof fnObj.name === "string") ? fnObj.name.trim() : "";
  if (!STUDIO_KNOWN_TOOLS.has(name)) return false;
  let rawArgs = (fnObj.arguments !== undefined) ? fnObj.arguments : fnObj.parameters;
  if (rawArgs === undefined) rawArgs = (parsed.arguments !== undefined) ? parsed.arguments : parsed.parameters;
  let argsStr = "{}";
  if (typeof rawArgs === "string") {
    argsStr = rawArgs.trim() || "{}";
  } else if (rawArgs && typeof rawArgs === "object") {
    argsStr = JSON.stringify(rawArgs);
  }
  const idx = outArr.length;
  outArr.push({
    id: (typeof parsed.id === "string" && parsed.id) ? parsed.id : `call_inline_${mySeq}_${step}_${idx}`,
    type: "function",
    function: { name, arguments: argsStr },
  });
  return true;
}

function extractInlineToolCalls(text, mySeq, step) {
  const src = String(text || "");
  const toolCalls = [];
  const stripSpans = [];
  const overlapsExisting = (a, b) => stripSpans.some(([s, e]) => a < e && b > s);

  /* 1. <tool_call>...</tool_call> or <|tool_call|>...<|/tool_call|> blocks */
  const tagRe = /<\|?tool_call\|?>([\s\S]*?)<\/\|?tool_call\|?>/gi;
  let m;
  while ((m = tagRe.exec(src)) !== null) {
    const inner = (m[1] || "").trim();
    let matched = collectKnownToolCalls(tryParseLooseJson(inner), mySeq, step, toolCalls);
    if (!matched) {
      for (const sp of findBalancedJsonSpans(inner)) {
        if (collectKnownToolCalls(tryParseLooseJson(sp.text), mySeq, step, toolCalls)) matched = true;
      }
    }
    if (matched) stripSpans.push([m.index, m.index + m[0].length]);
  }

  /* 2. Fenced ```json / ```tool_call / ``` blocks containing tool-call JSON */
  const fenceRe = /```[a-z0-9_-]*[ \t]*\r?\n([\s\S]*?)```/gi;
  while ((m = fenceRe.exec(src)) !== null) {
    const s0 = m.index, e0 = m.index + m[0].length;
    if (overlapsExisting(s0, e0)) continue;
    const inner = (m[1] || "").trim();
    if (!inner || (inner[0] !== "{" && inner[0] !== "[")) continue;
    let matched = collectKnownToolCalls(tryParseLooseJson(inner), mySeq, step, toolCalls);
    if (!matched) {
      for (const sp of findBalancedJsonSpans(inner)) {
        if (collectKnownToolCalls(tryParseLooseJson(sp.text), mySeq, step, toolCalls)) matched = true;
      }
    }
    if (matched) stripSpans.push([s0, e0]);
  }

  /* 3. Bare brace-balanced top-level JSON objects/arrays in remaining text */
  for (const sp of findBalancedJsonSpans(src)) {
    if (overlapsExisting(sp.start, sp.end)) continue;
    if (collectKnownToolCalls(tryParseLooseJson(sp.text), mySeq, step, toolCalls)) {
      stripSpans.push([sp.start, sp.end]);
    }
  }

  let cleanedProse = src;
  if (stripSpans.length > 0) {
    stripSpans.sort((a, b) => a[0] - b[0]);
    let out = "";
    let cursor = 0;
    for (const [s0, e0] of stripSpans) {
      if (s0 > cursor) out += src.slice(cursor, s0);
      if (e0 > cursor) cursor = e0;
    }
    if (cursor < src.length) out += src.slice(cursor);
    cleanedProse = out.trim();
  }
  return { toolCalls, cleanedProse };
}

function matchStreamEnvelope(s, includeCodeFence) {
  if (!s) return "no";
  const low = s.toLowerCase();
  if (low[0] === "<") {
    const tags = ["<tool_call>", "<|tool_call|>"];
    for (const tag of tags) {
      if (low.startsWith(tag)) return "match";
      if (tag.startsWith(low)) return "prefix";
    }
    return "no";
  }
  if (low[0] === "`") {
    if (low === "`" || low === "``") return "prefix";
    if (!low.startsWith("```")) return "no";
    if (/^```(?:json|tool_call)(?:[\s{\[]|$)/i.test(s)) {
      if (/^```(?:json|tool_call)[\s{\[]/i.test(s)) return "match";
      return "prefix";
    }
    if (includeCodeFence && /^```(?:c|c11|cpp|h)?[ \t]*\r?\n/i.test(s)) return "match";
    if (s.length < 16 && !/\r|\n/.test(s)) {
      const after = low.slice(3);
      if (!after) return "prefix";
      const langs = includeCodeFence ? ["json", "tool_call", "c", "c11", "cpp", "h"] : ["json", "tool_call"];
      for (const lang of langs) {
        if (lang.startsWith(after)) return "prefix";
      }
      if (includeCodeFence && /^(?:c|c11|cpp|h)?[ \t]+$/.test(after)) return "prefix";
    }
    return "no";
  }
  if (low[0] === "{" || low[0] === "[") {
    let rest = low;
    if (rest[0] === "[") {
      rest = rest.slice(1).trimStart();
      if (!rest) return s.length < 24 ? "prefix" : "no";
      if (rest[0] !== "{") return "no";
    }
    rest = rest.slice(1).trimStart();
    if (!rest) return s.length < 24 ? "prefix" : "no";
    if (rest[0] !== "\"") return "no";
    rest = rest.slice(1);
    const keys = ["name\"", "function\"", "tool\""];
    for (const k of keys) {
      if (rest.startsWith(k)) return "match";
      if (k.startsWith(rest)) return s.length < 32 ? "prefix" : "no";
    }
    return "no";
  }
  return "no";
}

function extractFencedOnMountCode(text) {
  const src = String(text || "");
  const re = /```(?:c|c11|cpp|h)?[ \t]*\r?\n([\s\S]*?)```/gi;
  let m;
  while ((m = re.exec(src)) !== null) {
    const code = (m[1] || "").trim();
    if (code && /\bon_mount\s*\(/.test(code)) return code;
  }
  return "";
}

function stripRedundantCodeFences(text) {
  let out = String(text || "");
  out = out.replace(/```[a-z0-9_-]*[ \t]*\r?\n[\s\S]*?```/gi, "");
  out = out.replace(/```(?:c|c11|cpp|h|json|tool_call)?[ \t]*\r?\n[\s\S]*$/gi, "");
  out = out.replace(/<\|?tool_call\|?>[\s\S]*?<\/\|?tool_call\|?>/gi, "");
  return out.replace(/\n{3,}/g, "\n\n").trim();
}

function buildStudioAiMessages(prompt, curCode, errCtx) {
  const parts = [];
  if (curCode && curCode.trim()) {
    parts.push("Current studio.c:\n```c\n" + curCode.trim() + "\n```");
  }
  if (errCtx && errCtx.trim()) {
    parts.push("Compiler / WCAG audit errors to fix:\n" + errCtx.trim());
  }
  parts.push("User request:\n" + (prompt && prompt.trim() ? prompt.trim() : "Improve this Igni card cleanly."));
  return [
    { role: "system", content: STUDIO_AI_SYSTEM_PROMPT },
    { role: "user", content: parts.join("\n\n") },
  ];
}

export function createStudioBridge(hostCtx, opts = {}) {
  const enc = new TextEncoder();
  const studioBaseUrl = (opts.studioUrl || `${hostCtx.getRouteBase()}/studio`).replace(/\/$/, "");

  const studioTableReserve = 512;
  let studioTableBase = -1;
  let studioWorker = null;
  let studioSeq = 0;
  let studioBusy = false;
  let pendingStudioJob = null;

  const studioAiState = {
    backend: "none",
    inFlight: false,
    fetchCount: 0,
    toolCallCount: 0,
    inlineToolCallCount: 0,
    lastToolName: "",
    lastToolResult: "",
    lastError: "",
  };
  let studioAiAbort = null;
  let studioAiGenSeq = 0;
  let studioAiMessages = [];
  let studioAiPendingTool = null;

  if (typeof hostCtx.setDebug === "function") {
    hostCtx.setDebug("studioAi", studioAiState);
  }

  function ensureTableReserved() {
    if (studioTableBase >= 0) return studioTableBase;
    const tbl = hostCtx.getTable();
    if (tbl) {
      /* Reserve disjoint function-table window for Studio cc.wasm compiles so dynamic route chunks never collide */
      studioTableBase = tbl.length;
      tbl.grow(studioTableReserve);
    } else {
      studioTableBase = 512;
    }
    return studioTableBase;
  }

  function buildGuestEnv() {
    const wasm = hostCtx.getExports();
    const mem = hostCtx.getMemory();
    const ge = {
      memory: mem,
      __indirect_function_table: hostCtx.getTable(),
      floorf: Math.floor, ceilf: Math.ceil, sqrtf: Math.sqrt, fabsf: Math.abs,
      fmaxf: Math.max, fminf: Math.min, roundf: Math.round,
      sinf: Math.sin, cosf: Math.cos, powf: Math.pow, expf: Math.exp, atan2f: Math.atan2,
      fmodf: (x, y) => (y === 0 ? 0 : x % y),
      sin: Math.sin, cos: Math.cos, sqrt: Math.sqrt, pow: Math.pow,
      floor: Math.floor, ceil: Math.ceil, round: Math.round, fabs: Math.abs,
      exp: Math.exp, log: Math.log, atan2: Math.atan2,
    };
    if (wasm) {
      for (const [k, v] of Object.entries(wasm)) {
        if (typeof v === "function") ge[k] = v;
      }
    }
    return ge;
  }

  function sendStudioFinish(ok, compileMs, wasmBytesLen, diagStr) {
    const wasm = hostCtx.getExports();
    const mem = hostCtx.getMemory();
    if (!wasm || !wasm.ig_wasm_studio_finish_remount || !mem) return;
    const sp = wasm.ig_wasm_scratch_ptr();
    const db = enc.encode((diagStr || "").slice(0, 3800));
    const n = Math.min(db.length, 3900);
    if (n > 0) new Uint8Array(mem.buffer, sp, n).set(db.subarray(0, n));
    wasm.ig_wasm_studio_finish_remount(ok ? 1 : 0, compileMs || 0, wasmBytesLen || 0, sp, n);
    if (typeof hostCtx.setDebug === "function") {
      hostCtx.setDebug("studioLastResult", {
        ok: !!ok,
        compileMs: compileMs || 0,
        wasmBytes: wasmBytesLen || 0,
        diagnostics: diagStr || "",
      });
    }
    hostCtx.schedule();
  }

  function flushNextStudioCompile() {
    if (studioBusy || !pendingStudioJob) return;
    const job = pendingStudioJob;
    pendingStudioJob = null;
    studioBusy = true;
    const w = ensureStudioWorker();
    w.postMessage(job);
  }

  function ensureStudioWorker() {
    if (studioWorker) return studioWorker;
    studioWorker = new Worker(`${studioBaseUrl}/studio_worker.js`);
    studioWorker.onmessage = async (ev) => {
      const msg = ev.data || {};
      if (msg.type !== "compiled") return;
      studioBusy = false;
      if (pendingStudioJob) {
        flushNextStudioCompile();
        return;
      }
      if (msg.id !== studioSeq) return;
      if (!msg.ok) {
        sendStudioFinish(false, msg.compileMs, 0, msg.diagnostics || "Compilation failed");
        return;
      }
      try {
        const guestBytes = msg.wasmBytes instanceof Uint8Array ? msg.wasmBytes : new Uint8Array(msg.wasmBytes);
        const mod = await WebAssembly.compile(guestBytes);
        /* Re-verify sequence AFTER async compile so superseded compiles never touch live guest scope */
        if (msg.id !== studioSeq) return;

        const wasm = hostCtx.getExports();
        const mem = hostCtx.getMemory();
        const infoPtr = wasm.ig_wasm_studio_sandbox_info();
        const infoView = new Uint32Array(mem.buffer, infoPtr, 5);
        const ctxPtr = infoView[2];
        const winRaw = infoView[4];

        const guestEnv = buildGuestEnv();
        const missing = [];
        for (const imp of WebAssembly.Module.imports(mod)) {
          if (imp.module !== "env" || guestEnv[imp.name] === undefined) {
            missing.push(`${imp.module}.${imp.name}`);
          }
        }
        if (missing.length > 0) {
          sendStudioFinish(false, msg.compileMs, 0, `Undefined symbol(s): ${missing.join(", ")}`);
          return;
        }

        const tbl = hostCtx.getTable();
        if (tbl && msg.maxTableEnd > studioTableBase + studioTableReserve) {
          sendStudioFinish(
            false,
            msg.compileMs,
            0,
            `Studio module requires ${msg.maxTableEnd - studioTableBase} function-table slots (max reserved: ${studioTableReserve})`
          );
          return;
        }
        if (tbl && msg.maxTableEnd > tbl.length) {
          tbl.grow(msg.maxTableEnd - tbl.length);
        }

        /* Synchronous remount with ZERO await while studio_guest_scope is pushed on g_ctx */
        const rootRaw = wasm.ig_wasm_studio_prepare_remount();
        if (!rootRaw) return; // user navigated away from #/studio mid-compile

        const inst = new WebAssembly.Instance(mod, { env: guestEnv });
        if (typeof inst.exports.on_mount !== "function") {
          sendStudioFinish(false, msg.compileMs, 0, "Missing entry point: void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud)");
          return;
        }
        inst.exports.on_mount(ctxPtr, winRaw, rootRaw, 0);
        sendStudioFinish(true, msg.compileMs, guestBytes.length, msg.diagnostics || "");
      } catch (err) {
        sendStudioFinish(false, msg.compileMs, 0, `Runtime error in on_mount: ${err && err.message ? err.message : String(err)}`);
      }
    };
    studioWorker.onerror = (err) => {
      studioBusy = false;
      pendingStudioJob = null;
      sendStudioFinish(false, 0, 0, `Studio worker error: ${err && err.message ? err.message : "unknown"}`);
    };
    return studioWorker;
  }

  function cancelPendingStudioAiTool() {
    if (studioAiPendingTool) {
      const pending = studioAiPendingTool;
      studioAiPendingTool = null;
      if (pending.timer) clearTimeout(pending.timer);
      pending.resolve(null);
    }
  }

  function resolveStudioAiToolResult(payload) {
    const sep = payload.indexOf("\x1f");
    const callId = sep >= 0 ? payload.slice(0, sep) : payload;
    const resultJson = sep >= 0 ? payload.slice(sep + 1) : "{\"ok\":false}";
    studioAiState.lastToolResult = resultJson;
    if (studioAiPendingTool && studioAiPendingTool.callId === callId) {
      const pending = studioAiPendingTool;
      studioAiPendingTool = null;
      if (pending.timer) clearTimeout(pending.timer);
      pending.resolve(resultJson);
    }
  }

  function sendStudioAiEvent(kind, progressPct, text) {
    const wasm = hostCtx.getExports();
    if (!wasm || !wasm.ig_wasm_studio_ai_event) return;
    const buf = hostCtx.allocUtf8(String(text || ""));
    try {
      wasm.ig_wasm_studio_ai_event(kind | 0, progressPct | 0, buf.ptr, buf.len);
    } finally {
      buf.free();
    }
    hostCtx.schedule();
  }

  function invokeStudioAiToolCall(callId, name, argsJson, mySeq) {
    return new Promise((resolve) => {
      if (mySeq !== studioAiGenSeq) { resolve(null); return; }
      cancelPendingStudioAiTool();
      studioAiState.toolCallCount++;
      studioAiState.lastToolName = name;
      const timer = setTimeout(() => {
        if (studioAiPendingTool && studioAiPendingTool.callId === callId) {
          studioAiPendingTool = null;
          resolve(JSON.stringify({ ok: false, error: `Tool '${name}' timed out waiting for Workbench compile/audit.` }));
        }
      }, 30000);
      studioAiPendingTool = { callId, resolve, timer };
      sendStudioAiEvent(6, 50, `${callId}\x1f${name}\x1f${argsJson || "{}"}`);
    });
  }

  async function runStudioLocalServerAi(payload) {
    const segs = payload.split("\x1f");
    const endpoint = (segs[0] || "http://localhost:11434/v1/chat/completions").trim();
    const model    = (segs[1] || "qwen2.5-coder:7b").trim();
    const prompt   = segs[2] || "";
    const curCode  = segs[3] || "";
    const errCtx   = segs[4] || "";

    if (!/^https?:\/\//i.test(endpoint)) {
      sendStudioAiEvent(4, 0, "Endpoint must start with http:// or https:// (e.g. http://localhost:11434/v1/chat/completions).");
      return;
    }
    if (studioAiAbort) { try { studioAiAbort.abort(); } catch {} }
    cancelPendingStudioAiTool();
    const mySeq = ++studioAiGenSeq;
    const ctrl = new AbortController();
    studioAiAbort = ctrl;
    studioAiState.backend = "local-server";
    studioAiState.inFlight = true;
    studioAiState.lastError = "";

    if (studioAiMessages.length === 0) {
      studioAiMessages.push({ role: "system", content: STUDIO_AI_AGENT_SYSTEM_PROMPT });
    }
    const userParts = [];
    userParts.push(prompt && prompt.trim() ? prompt.trim() : "Inspect and improve studio.c cleanly.");
    if (errCtx && errCtx.trim()) {
      userParts.push("Current Workbench context:\n" + errCtx.trim());
    }
    const userMsgIdx = studioAiMessages.length;
    studioAiMessages.push({ role: "user", content: userParts.join("\n\n") });

    let useTools = true;
    const maxSteps = 6;
    let turnCleanProse = "";
    let turnUsedTools = false;
    sendStudioAiEvent(1, 0, `Streaming ${model}...`);
    try {
      for (let step = 0; step < maxSteps; step++) {
        if (mySeq !== studioAiGenSeq) return;
        const stepStartLen = studioAiMessages.length;
        studioAiState.fetchCount++;

        const buildReqBody = (withTools) => {
          const reqMsgs = withTools
            ? studioAiMessages
            : buildStudioAiMessages(prompt, curCode, errCtx);
          const bodyObj = {
            model,
            messages: reqMsgs,
            temperature: 0.2,
            stream: true,
          };
          if (withTools) bodyObj.tools = STUDIO_AI_TOOLS;
          return JSON.stringify(bodyObj);
        };

        let resp = await fetch(endpoint, {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          signal: ctrl.signal,
          body: buildReqBody(useTools),
        });
        if (mySeq !== studioAiGenSeq) return;

        /* Graceful fallback if an older local model/server rejects OpenAI tools with HTTP 400 */
        if (!resp.ok && useTools && step === 0 && resp.status === 400) {
          const errBody = (await resp.text().catch(() => "")).slice(0, 320);
          if (/tool|function/i.test(errBody)) {
            useTools = false;
            studioAiState.fetchCount++;
            resp = await fetch(endpoint, {
              method: "POST",
              headers: { "Content-Type": "application/json" },
              signal: ctrl.signal,
              body: buildReqBody(false),
            });
            if (mySeq !== studioAiGenSeq) return;
          } else {
            throw new Error(`HTTP ${resp.status} from ${endpoint}${errBody ? ": " + errBody : ""}`);
          }
        }

        if (!resp.ok) {
          const body = (await resp.text().catch(() => "")).slice(0, 220);
          throw new Error(`HTTP ${resp.status} from ${endpoint}${body ? ": " + body : ""}`);
        }

        const ctype = (resp.headers.get("content-type") || "").toLowerCase();
        let stepContent = "";
        let streamMode = "probe"; /* "probe" | "prose" | "suppress" */
        let probeBuf = "";
        let proseHold = "";
        let suppressedChars = 0;
        let lastSuppressMs = 0;
        const tcMap = new Map();

        const enterSuppress = (initialLen) => {
          streamMode = "suppress";
          suppressedChars = initialLen;
          probeBuf = "";
          proseHold = "";
          lastSuppressMs = performance.now();
          sendStudioAiEvent(1, Math.max(1, Math.round(suppressedChars / 4)), "Drafting Workbench tool call...");
        };

        const flushProseScan = () => {
          while (proseHold.length > 0) {
            const idx = proseHold.search(/[<`{\[]/);
            if (idx === -1) {
              sendStudioAiEvent(5, 50, proseHold);
              proseHold = "";
              return;
            }
            if (idx > 0) {
              sendStudioAiEvent(5, 50, proseHold.slice(0, idx));
              proseHold = proseHold.slice(idx);
            }
            const m = matchStreamEnvelope(proseHold, useTools);
            if (m === "match") {
              enterSuppress(proseHold.length);
              return;
            }
            if (m === "prefix") return;
            sendStudioAiEvent(5, 50, proseHold[0]);
            proseHold = proseHold.slice(1);
          }
        };

        const handleContentDelta = (delta) => {
          if (!delta) return;
          stepContent += delta;
          if (mySeq !== studioAiGenSeq) return;
          if (streamMode === "suppress") {
            suppressedChars += delta.length;
            const now = performance.now();
            if (now - lastSuppressMs >= 100) {
              lastSuppressMs = now;
              const estToks = Math.max(1, Math.round(suppressedChars / 4));
              sendStudioAiEvent(1, estToks, "Drafting Workbench tool call...");
            }
            return;
          }
          if (streamMode === "probe") {
            probeBuf += delta;
            const trimmed = probeBuf.trimStart();
            if (!trimmed) return;
            const m = matchStreamEnvelope(trimmed, useTools);
            if (m === "match") {
              enterSuppress(probeBuf.length);
              return;
            }
            if (m === "prefix") return;
            streamMode = "prose";
            proseHold = probeBuf;
            probeBuf = "";
            flushProseScan();
            return;
          }
          proseHold += delta;
          flushProseScan();
        };

        const mergeToolCalls = (arr) => {
          if (!Array.isArray(arr)) return;
          for (let i = 0; i < arr.length; i++) {
            const tc = arr[i];
            if (!tc || typeof tc !== "object") continue;
            const idx = (typeof tc.index === "number") ? tc.index : i;
            let rec = tcMap.get(idx);
            if (!rec) {
              rec = {
                id: "",
                type: "function",
                function: { name: "", arguments: "" },
              };
              tcMap.set(idx, rec);
            }
            if (tc.id) rec.id = tc.id;
            if (tc.function) {
              if (tc.function.name) rec.function.name += tc.function.name;
              if (typeof tc.function.arguments === "string") {
                rec.function.arguments += tc.function.arguments;
              } else if (tc.function.arguments && typeof tc.function.arguments === "object") {
                rec.function.arguments = JSON.stringify(tc.function.arguments);
              }
            }
          }
        };

        if (resp.body && typeof resp.body.getReader === "function" &&
            (ctype.includes("text/event-stream") || ctype.includes("ndjson") || !ctype.includes("application/json"))) {
          const reader = resp.body.getReader();
          const streamDec = new TextDecoder();
          let lineBuf = "";
          while (true) {
            if (mySeq !== studioAiGenSeq) { try { reader.cancel(); } catch {} return; }
            const { value, done } = await reader.read();
            if (done || mySeq !== studioAiGenSeq) break;
            lineBuf += streamDec.decode(value, { stream: true });
            let nlIdx;
            while ((nlIdx = lineBuf.indexOf("\n")) !== -1) {
              const rawLine = lineBuf.slice(0, nlIdx).trim();
              lineBuf = lineBuf.slice(nlIdx + 1);
              if (!rawLine || rawLine.startsWith(":")) continue;
              const jsonStr = rawLine.startsWith("data:") ? rawLine.slice(5).trim() : rawLine;
              if (!jsonStr || jsonStr === "[DONE]") continue;
              try {
                const obj = JSON.parse(jsonStr);
                const ch0 = obj && obj.choices && obj.choices[0];
                const dObj = ch0 && ch0.delta;
                const mObj = (ch0 && ch0.message) || (obj && obj.message);
                const delta = (dObj && dObj.content)
                           || (mObj && mObj.content)
                           || (obj && obj.response)
                           || "";
                if (delta) handleContentDelta(delta);
                if (dObj && dObj.tool_calls) mergeToolCalls(dObj.tool_calls);
                if (mObj && mObj.tool_calls) mergeToolCalls(mObj.tool_calls);
              } catch {}
            }
          }
        } else {
          const data = await resp.json();
          if (mySeq !== studioAiGenSeq) return;
          const ch0 = data && data.choices && data.choices[0];
          const mObj = (ch0 && ch0.message) || (data && data.message);
          const bodyContent = (mObj && mObj.content) || (data && data.response) || "";
          if (bodyContent) handleContentDelta(bodyContent);
          if (mObj && mObj.tool_calls) mergeToolCalls(mObj.tool_calls);
        }

        if (mySeq !== studioAiGenSeq) return;

        let toolCalls = Array.from(tcMap.entries())
          .sort((a, b) => a[0] - b[0])
          .map(([idx, rec]) => ({
            id: rec.id || `call_${mySeq}_${step}_${idx}`,
            type: "function",
            function: {
              name: rec.function.name || "",
              arguments: rec.function.arguments || "{}",
            },
          }))
          .filter((tc) => STUDIO_KNOWN_TOOLS.has(tc.function.name));

        /* Universal fallback: parse inline JSON / <tool_call> / ```json tool calls emitted in content */
        let finalContent = stepContent;
        if (stepContent.trim()) {
          const parsedInline = extractInlineToolCalls(stepContent, mySeq, step);
          if (parsedInline.toolCalls.length > 0) {
            if (toolCalls.length === 0) {
              toolCalls = parsedInline.toolCalls;
              studioAiState.inlineToolCallCount += toolCalls.length;
            }
            finalContent = parsedInline.cleanedProse;
          }
        }

        if (toolCalls.length > 0) {
          /* Safety net: if a small local model pasted a full studio.c ```c block alongside a
           * non-code tool call (e.g. workbench_resolve_pin) without calling write/patch, run
           * write_studio_code first so the stage compiles & updates before resolving the pin! */
          const hasCodeTool = toolCalls.some((tc) => tc.function.name === "write_studio_code" || tc.function.name === "patch_studio_code");
          if (!hasCodeTool) {
            const fencedCode = extractFencedOnMountCode(finalContent);
            if (fencedCode) {
              toolCalls.unshift({
                id: `call_fence_${mySeq}_${step}`,
                type: "function",
                function: { name: "write_studio_code", arguments: JSON.stringify({ code: fencedCode }) },
              });
            }
          }
          turnUsedTools = true;
          const stepClean = stripRedundantCodeFences(finalContent);
          if (stepClean) {
            turnCleanProse = turnCleanProse ? (turnCleanProse + "\n\n" + stepClean) : stepClean;
          }
          /* Prose-replace sync (progress_pct === 1) so C always mirrors cleaned prose with 0 leaked JSON/code */
          sendStudioAiEvent(5, 1, turnCleanProse);

          studioAiMessages.push({
            role: "assistant",
            content: stepClean || null,
            tool_calls: toolCalls,
          });
          for (const tc of toolCalls) {
            if (mySeq !== studioAiGenSeq) {
              studioAiMessages.length = stepStartLen;
              return;
            }
            const argsStr = typeof tc.function.arguments === "string"
              ? tc.function.arguments
              : JSON.stringify(tc.function.arguments || {});
            const resultJson = await invokeStudioAiToolCall(tc.id, tc.function.name, argsStr, mySeq);
            if (mySeq !== studioAiGenSeq || resultJson === null) {
              studioAiMessages.length = stepStartLen;
              return;
            }
            studioAiMessages.push({
              role: "tool",
              tool_call_id: tc.id,
              content: resultJson,
            });
          }
          if (step === maxSteps - 1) {
            sendStudioAiEvent(3, 100, turnCleanProse);
            return;
          }
          continue;
        }

        if (turnUsedTools) {
          const stepClean = stripRedundantCodeFences(finalContent);
          if (stepClean) {
            turnCleanProse = turnCleanProse ? (turnCleanProse + "\n\n" + stepClean) : stepClean;
          }
          sendStudioAiEvent(5, 1, turnCleanProse);
          studioAiMessages.push({ role: "assistant", content: stepClean || turnCleanProse });
          sendStudioAiEvent(3, 100, turnCleanProse);
          return;
        }

        /* Flush any buffered probe/hold text if no tool call was matched */
        if (streamMode === "probe" && probeBuf) {
          sendStudioAiEvent(5, 80, probeBuf);
          probeBuf = "";
        } else if (proseHold) {
          sendStudioAiEvent(5, 80, proseHold);
          proseHold = "";
        } else if (streamMode === "suppress" && finalContent) {
          const previewProse = stripRedundantCodeFences(finalContent);
          if (previewProse) sendStudioAiEvent(5, 1, previewProse);
        }

        if (!finalContent.trim() && step === 0) {
          throw new Error("Local server returned an empty response.");
        }
        studioAiMessages.push({ role: "assistant", content: finalContent });
        sendStudioAiEvent(3, 100, finalContent);
        return;
      }
    } catch (err) {
      if (mySeq !== studioAiGenSeq || (err && err.name === "AbortError")) return;
      /* Roll back unanswered user message on connection failure so retries stay clean */
      if (studioAiMessages.length === userMsgIdx + 1) {
        studioAiMessages.length = userMsgIdx;
      }
      const msg = (err && err.message) ? err.message : String(err);
      const hint = /Failed to fetch|NetworkError|Load failed/i.test(msg)
        ? `Could not reach ${endpoint}. Ensure Ollama or llama.cpp server is running locally with CORS enabled (e.g. OLLAMA_ORIGINS="*" ollama serve).`
        : msg;
      studioAiState.lastError = hint;
      sendStudioAiEvent(4, 0, hint);
    } finally {
      if (studioAiAbort === ctrl) studioAiAbort = null;
      if (mySeq === studioAiGenSeq) studioAiState.inFlight = false;
    }
  }

  function compileRun(source) {
    const wasm = hostCtx.getExports();
    const mem = hostCtx.getMemory();
    if (!wasm || !wasm.ig_wasm_studio_sandbox_info || !mem) return;
    const tableBase = ensureTableReserved();
    const infoPtr = wasm.ig_wasm_studio_sandbox_info();
    const infoView = new Uint32Array(mem.buffer, infoPtr, 5);
    const sandboxBase = infoView[0];
    const sandboxSize = infoView[1];
    const id = ++studioSeq;
    pendingStudioJob = {
      id,
      type: "compile",
      baseUrl: studioBaseUrl,
      source: String(source || ""),
      sandboxBase,
      sandboxSize,
      tableBase,
    };
    flushNextStudioCompile();
  }

  function aiSend(op, payload) {
    const text = String(payload || "");
    if (op === 1) {
      runStudioLocalServerAi(text);
    } else if (op === 4) {
      studioAiGenSeq++;
      if (studioAiAbort) { try { studioAiAbort.abort(); } catch {} studioAiAbort = null; }
      cancelPendingStudioAiTool();
      if (text === "reset") {
        studioAiMessages = [];
      }
    } else if (op === 5) {
      resolveStudioAiToolResult(text);
    }
  }

  return {
    compileRun,
    aiSend,
    studioAi: studioAiState,
    env: {
      ig_studio_compile_run: (srcPtr, srcLen) => compileRun(hostCtx.readUtf8(srcPtr, srcLen)),
      ig_studio_ai_send: (op, payloadPtr, payloadLen) => aiSend(op, hostCtx.readUtf8(payloadPtr, payloadLen)),
    },
    onDebug: () => ({ studioAi: studioAiState }),
  };
}
