/**
 * site/studio/studio_bridge.js — Flagship Site Lazy cc.wasm Compiler Bridge
 *
 * Site-owned extension loaded on-demand via mountIgni(..., { extraImports }).
 */

export function createStudioBridge(hostCtx, opts = {}) {
  const enc = new TextEncoder();
  const studioBaseUrl = (opts.studioUrl || `${hostCtx.getRouteBase()}/studio`).replace(/\/$/, "");
  const studioTableReserve = 512;
  let studioTableBase = -1, studioWorker = null, studioSeq = 0, studioBusy = false, pendingStudioJob = null;
  let warmRequested = false, auditChunkPromise = null;

  function ensureAuditChunk() {
    if (!auditChunkPromise && typeof hostCtx.loadChunk === "function") {
      auditChunkPromise = hostCtx.loadChunk("manifesto").catch(() => null);
    }
    return auditChunkPromise;
  }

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
    warmRequested = true;
    ensureAuditChunk();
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
        const ctxRaw = info[2], winRaw = info[4];
        inst.exports.on_mount(ctxRaw, winRaw, rootRaw, 0);
        const ch = await ensureAuditChunk();
        if (ch && typeof ch.ig_chunk_manifesto_init_audit === "function") {
          ch.ig_chunk_manifesto_init_audit(ctxRaw);
        }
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

  function warmup() {
    if (warmRequested) return;
    warmRequested = true;
    ensureStudioWorker().postMessage({ id: 0, type: "init", baseUrl: studioBaseUrl });
  }

  return {
    compileRun,
    warmup,
    env: {
      ig_studio_compile_run: (srcPtr, srcLen) => compileRun(hostCtx.readUtf8(srcPtr, srcLen)),
    },
  };
}
