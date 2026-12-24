/**
 * site/studio/studio_bridge.js — Flagship Site Lazy cc.wasm Compiler & Raw HTTP Byte Pipe
 *
 * Site-owned extension loaded on-demand via mountIgni(..., { extraImports }).
 * Zero AI prompts, zero tool schemas, zero SSE/JSON parsing — all agent logic lives in C11 (`ig_agent_t`).
 */

export function createStudioBridge(hostCtx, opts = {}) {
  const enc = new TextEncoder();
  const studioBaseUrl = (opts.studioUrl || `${hostCtx.getRouteBase()}/studio`).replace(/\/$/, "");
  const studioTableReserve = 512;
  let studioTableBase = -1, studioWorker = null, studioSeq = 0, studioBusy = false, pendingStudioJob = null;
  const activeControllers = new Map();

  function ensureTableReserved() {
    if (studioTableBase >= 0) return studioTableBase;
    const tbl = hostCtx.getTable();
    if (tbl) { studioTableBase = tbl.length; tbl.grow(studioTableReserve); }
    else { studioTableBase = 512; }
    return studioTableBase;
  }

  function buildGuestEnv() {
    const wasm = hostCtx.getExports();
    const ge = {
      memory: hostCtx.getMemory(), __indirect_function_table: hostCtx.getTable(),
      floorf: Math.floor, ceilf: Math.ceil, sqrtf: Math.sqrt, fabsf: Math.abs,
      fmaxf: Math.max, fminf: Math.min, roundf: Math.round, sinf: Math.sin, cosf: Math.cos,
      powf: Math.pow, expf: Math.exp, atan2f: Math.atan2, fmodf: (x, y) => (y === 0 ? 0 : x % y),
      sin: Math.sin, cos: Math.cos, sqrt: Math.sqrt, pow: Math.pow, floor: Math.floor,
      ceil: Math.ceil, round: Math.round, fabs: Math.abs, exp: Math.exp, log: Math.log, atan2: Math.atan2,
    };
    if (wasm) {
      for (const [k, v] of Object.entries(wasm)) if (typeof v === "function") ge[k] = v;
    }
    return ge;
  }

  function sendStudioFinish(ok, compileMs, wasmBytesLen, diagStr) {
    const wasm = hostCtx.getExports(), mem = hostCtx.getMemory();
    if (!wasm || !wasm.ig_wasm_studio_finish_remount || !mem) return;
    const sp = wasm.ig_wasm_scratch_ptr();
    const db = enc.encode((diagStr || "").slice(0, 3800));
    const n = Math.min(db.length, 3900);
    if (n > 0) new Uint8Array(mem.buffer, sp, n).set(db.subarray(0, n));
    wasm.ig_wasm_studio_finish_remount(ok ? 1 : 0, compileMs || 0, wasmBytesLen || 0, sp, n);
    if (typeof hostCtx.setDebug === "function") {
      hostCtx.setDebug("studioLastResult", { ok: !!ok, compileMs: compileMs || 0, wasmBytes: wasmBytesLen || 0, diagnostics: diagStr || "" });
    }
    hostCtx.schedule();
  }

  function flushNextStudioCompile() {
    if (studioBusy || !pendingStudioJob) return;
    const job = pendingStudioJob;
    pendingStudioJob = null;
    studioBusy = true;
    ensureStudioWorker().postMessage(job);
  }

  function ensureStudioWorker() {
    if (studioWorker) return studioWorker;
    studioWorker = new Worker(`${studioBaseUrl}/studio_worker.js`);
    studioWorker.onmessage = async (ev) => {
      const msg = ev.data || {};
      if (msg.type !== "compiled") return;
      studioBusy = false;
      if (pendingStudioJob) { flushNextStudioCompile(); return; }
      if (msg.id !== studioSeq) return;
      if (!msg.ok) { sendStudioFinish(false, msg.compileMs, 0, msg.diagnostics || "Compilation failed"); return; }
      try {
        const guestBytes = msg.wasmBytes instanceof Uint8Array ? msg.wasmBytes : new Uint8Array(msg.wasmBytes);
        const mod = await WebAssembly.compile(guestBytes);
        if (msg.id !== studioSeq) return;
        const wasm = hostCtx.getExports(), mem = hostCtx.getMemory();
        const info = new Uint32Array(mem.buffer, wasm.ig_wasm_studio_sandbox_info(), 5);
        const guestEnv = buildGuestEnv();
        const missing = WebAssembly.Module.imports(mod)
          .filter((imp) => imp.module !== "env" || guestEnv[imp.name] === undefined)
          .map((imp) => `${imp.module}.${imp.name}`);
        if (missing.length > 0) { sendStudioFinish(false, msg.compileMs, 0, `Undefined symbol(s): ${missing.join(", ")}`); return; }
        const tbl = hostCtx.getTable();
        if (tbl && msg.maxTableEnd > studioTableBase + studioTableReserve) {
          sendStudioFinish(false, msg.compileMs, 0, `Studio module exceeded ${studioTableReserve} function-table slots`);
          return;
        }
        if (tbl && msg.maxTableEnd > tbl.length) tbl.grow(msg.maxTableEnd - tbl.length);
        const rootRaw = wasm.ig_wasm_studio_prepare_remount();
        if (!rootRaw) return;
        const inst = new WebAssembly.Instance(mod, { env: guestEnv });
        if (typeof inst.exports.on_mount !== "function") {
          sendStudioFinish(false, msg.compileMs, 0, "Missing entry point: void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud)");
          return;
        }
        inst.exports.on_mount(info[2], info[4], rootRaw, 0);
        sendStudioFinish(true, msg.compileMs, guestBytes.length, msg.diagnostics || "");
      } catch (err) {
        sendStudioFinish(false, msg.compileMs, 0, `Runtime error in on_mount: ${err && err.message ? err.message : String(err)}`);
      }
    };
    studioWorker.onerror = (err) => {
      studioBusy = false; pendingStudioJob = null;
      sendStudioFinish(false, 0, 0, `Studio worker error: ${err && err.message ? err.message : "unknown"}`);
    };
    return studioWorker;
  }

  function compileRun(source) {
    const wasm = hostCtx.getExports(), mem = hostCtx.getMemory();
    if (!wasm || !wasm.ig_wasm_studio_sandbox_info || !mem) return;
    const tableBase = ensureTableReserved();
    const info = new Uint32Array(mem.buffer, wasm.ig_wasm_studio_sandbox_info(), 5);
    pendingStudioJob = {
      id: ++studioSeq, type: "compile", baseUrl: studioBaseUrl, source: String(source || ""),
      sandboxBase: info[0], sandboxSize: info[1], tableBase,
    };
    flushNextStudioCompile();
  }

  /* ==================== Raw Streaming HTTP Byte Pipe (fetch() -> ig_agent_t) ==================== */

  function emitHttpBytes(token, kind, bytes) {
    const wasm = hostCtx.getExports(), mem = hostCtx.getMemory();
    if (!wasm || !wasm.ig_studio_http_on_event || !mem) return;
    const n = bytes ? bytes.length : 0;
    if (n === 0) { wasm.ig_studio_http_on_event(token >>> 0, kind | 0, 0, 0); hostCtx.schedule(); return; }
    if (wasm.malloc) {
      const ptr = wasm.malloc(n + 1) >>> 0;
      if (ptr) {
        const view = new Uint8Array(mem.buffer, ptr, n + 1);
        view.set(bytes, 0); view[n] = 0;
        try { wasm.ig_studio_http_on_event(token >>> 0, kind | 0, ptr, n); }
        finally { if (wasm.free) wasm.free(ptr); }
        hostCtx.schedule();
        return;
      }
    }
    const sp = wasm.ig_wasm_scratch_ptr() >>> 0;
    for (let off = 0; off < n; off += 3900) {
      const sl = bytes.subarray(off, Math.min(n, off + 3900));
      new Uint8Array(mem.buffer, sp, sl.length).set(sl);
      wasm.ig_studio_http_on_event(token >>> 0, kind | 0, sp, sl.length);
    }
    hostCtx.schedule();
  }

  function httpCancel(token) {
    const t = token >>> 0;
    if (t === 0) {
      for (const ctrl of activeControllers.values()) { try { ctrl.abort(); } catch {} }
      activeControllers.clear();
      return;
    }
    const ctrl = activeControllers.get(t);
    if (ctrl) { activeControllers.delete(t); try { ctrl.abort(); } catch {} }
  }

  async function httpPost(token, endpoint, bodyJson) {
    const t = token >>> 0, ep = String(endpoint || "").trim();
    if (!/^https?:\/\//i.test(ep)) { emitHttpBytes(t, 2, enc.encode("Endpoint must start with http:// or https://.")); return; }
    httpCancel(t);
    const ctrl = new AbortController();
    activeControllers.set(t, ctrl);
    try {
      const resp = await fetch(ep, {
        method: "POST", headers: { "Content-Type": "application/json" },
        body: String(bodyJson || ""), signal: ctrl.signal,
      });
      if (!resp.ok) {
        const errTxt = (await resp.text().catch(() => "")).slice(0, 320);
        emitHttpBytes(t, 2, enc.encode(`HTTP ${resp.status}${errTxt ? `: ${errTxt}` : ""}`));
        return;
      }
      if (resp.body && typeof resp.body.getReader === "function") {
        const reader = resp.body.getReader();
        while (true) {
          const { value, done } = await reader.read();
          if (done || activeControllers.get(t) !== ctrl) break;
          if (value && value.length > 0) emitHttpBytes(t, 0, value);
        }
      } else {
        const buf = new Uint8Array(await resp.arrayBuffer());
        if (buf.length > 0) emitHttpBytes(t, 0, buf);
      }
      if (activeControllers.get(t) === ctrl) emitHttpBytes(t, 1, null);
    } catch (err) {
      if (activeControllers.get(t) !== ctrl || (err && err.name === "AbortError")) return;
      const msg = (err && err.message) ? err.message : String(err);
      const hint = /Failed to fetch|NetworkError|Load failed/i.test(msg)
        ? `Could not reach ${ep}. Start Ollama with OLLAMA_ORIGINS="*" ollama serve or llama.cpp locally.`
        : msg;
      emitHttpBytes(t, 2, enc.encode(hint));
    } finally {
      if (activeControllers.get(t) === ctrl) activeControllers.delete(t);
    }
  }

  return {
    compileRun, httpPost, httpCancel,
    env: {
      ig_studio_compile_run: (srcPtr, srcLen) => compileRun(hostCtx.readUtf8(srcPtr, srcLen)),
      ig_studio_http_post: (tok, epPtr, epLen, bodyPtr, bodyLen) =>
        httpPost(tok >>> 0, hostCtx.readUtf8(epPtr, epLen), hostCtx.readUtf8(bodyPtr, bodyLen)),
      ig_studio_http_cancel: (tok) => httpCancel(tok >>> 0),
    },
  };
}
