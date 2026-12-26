// Igni — Off-Main-Thread In-Browser C11 Compiler Worker (tyfkda/xcc)
// Lazy-loaded ONLY when the user visits #/studio. Runs cc.wasm inside a minimal
// in-memory WASI snapshot_preview1 VFS so 144 Hz UI rendering never drops a frame.

const ERRNO_SUCCESS = 0;
const ERRNO_BADF    = 8;
const ERRNO_EXIST   = 20;
const ERRNO_INVAL   = 28;
const ERRNO_NOENT   = 44;

const OFLAGS_CREAT  = 1;
const OFLAGS_EXCL   = 4;
const OFLAGS_TRUNC  = 8;

const dec = new TextDecoder();
const enc = new TextEncoder();

class WasiExit {
  constructor(code) { this.code = code; }
}

function normPath(raw) {
  const parts = [];
  for (const seg of raw.split("/")) {
    if (!seg || seg === ".") continue;
    if (seg === "..") parts.pop();
    else parts.push(seg);
  }
  return parts.join("/");
}

class MemFile {
  constructor(bytes) {
    if (bytes instanceof Uint8Array) {
      this.buf = bytes;
      this.len = bytes.length;
    } else {
      this.buf = new Uint8Array(256);
      this.len = 0;
    }
  }
  truncate() {
    this.len = 0;
  }
  writeAt(pos, src) {
    const end = pos + src.length;
    if (end > this.buf.length) {
      let cap = Math.max(256, this.buf.length);
      while (cap < end) cap *= 2;
      const next = new Uint8Array(cap);
      next.set(this.buf.subarray(0, this.len), 0);
      this.buf = next;
    }
    this.buf.set(src, pos);
    if (end > this.len) this.len = end;
  }
  toBytes() {
    return this.buf.slice(0, this.len);
  }
}

let bootPromise = null;
let ccModule = null;
let sdkFiles = null; // Map<normPath, Uint8Array>
let sdkDirs  = null; // Set<normPath>

async function ensureBooted(baseUrl) {
  if (bootPromise) return bootPromise;
  bootPromise = (async () => {
    const [wasmResp, hdrResp] = await Promise.all([
      fetch(`${baseUrl}/cc.wasm`),
      fetch(`${baseUrl}/sdk_headers.json`),
    ]);
    if (!wasmResp.ok) throw new Error(`Failed to fetch cc.wasm (${wasmResp.status})`);
    if (!hdrResp.ok) throw new Error(`Failed to fetch sdk_headers.json (${hdrResp.status})`);
    const [wasmBuf, hdrJson] = await Promise.all([
      wasmResp.arrayBuffer(),
      hdrResp.json(),
    ]);
    ccModule = await WebAssembly.compile(wasmBuf);
    sdkFiles = new Map();
    sdkDirs  = new Set(["", "tmp", "usr", "usr/include"]);
    for (const [k, v] of Object.entries(hdrJson)) {
      const np = normPath(k);
      sdkFiles.set(np, enc.encode(v));
      const segs = np.split("/");
      let acc = "";
      for (let i = 0; i < segs.length - 1; i++) {
        acc = acc ? `${acc}/${segs[i]}` : segs[i];
        sdkDirs.add(acc);
      }
    }
  })().catch((err) => {
    bootPromise = null;
    throw err;
  });
  return bootPromise;
}

// Parse compiled guest WASM binary to verify:
//  - active data segments (SEC_DATA) stay inside [sandboxBase, sandboxBase + sandboxSize]
//  - zero-initialized .bss end via linker __heap_base probe (SEC_EXPORT + SEC_CODE) stays in sandbox
//  - mutable i32 globals (including __stack_pointer in SEC_GLOBAL) stay in sandbox
//  - no unexpected own linear memory (SEC_MEMORY) or oversized memory import (SEC_IMPORT)
//  - indirect table slots needed (SEC_ELEM)
function inspectGuestWasm(bytes) {
  let pos = 8; // skip \0asm + version
  const len = bytes.length;
  const readUleb = () => {
    let v = 0, shift = 0;
    while (pos < len) {
      const b = bytes[pos++];
      v |= (b & 0x7f) << shift;
      if ((b & 0x80) === 0) break;
      shift += 7;
    }
    return v >>> 0;
  };
  const readSleb = () => {
    let v = 0, shift = 0, b = 0;
    while (pos < len) {
      b = bytes[pos++];
      v |= (b & 0x7f) << shift;
      shift += 7;
      if ((b & 0x80) === 0) break;
    }
    if (shift < 32 && (b & 0x40)) v |= (~0 << shift);
    return v;
  };
  const readStr = () => {
    const slen = readUleb();
    const s = dec.decode(bytes.subarray(pos, pos + slen));
    pos += slen;
    return s;
  };

  let minDataAddr = 0xffffffff;
  let maxDataEnd = 0;
  let maxTableEnd = 0;
  let numImpFuncs = 0;
  let heapEndFuncIdx = -1;
  let heapEnd = 0;
  let hasOwnMemory = false;
  let memMinPages = 0;
  const mutI32Globals = [];
  const allI32Globals = [];

  while (pos < len) {
    const secId = bytes[pos++];
    const secSize = readUleb();
    const secEnd = pos + secSize;
    if (secId === 2) { // SEC_IMPORT
      const count = readUleb();
      for (let i = 0; i < count && pos < secEnd; i++) {
        readStr(); // module
        readStr(); // name
        const kind = bytes[pos++];
        if (kind === 0) {
          readUleb(); // type idx
          numImpFuncs++;
        } else if (kind === 1) { // table
          pos++; // elemtype
          const fl = bytes[pos++];
          readUleb();
          if (fl & 1) readUleb();
        } else if (kind === 2) { // memory
          const fl = bytes[pos++];
          const mn = readUleb();
          if (fl & 1) readUleb();
          if (mn > memMinPages) memMinPages = mn;
        } else if (kind === 3) { // global
          pos += 2; // valtype + mut
        }
      }
    } else if (secId === 5) { // SEC_MEMORY
      const count = readUleb();
      if (count > 0) hasOwnMemory = true;
      for (let i = 0; i < count && pos < secEnd; i++) {
        const fl = bytes[pos++];
        const mn = readUleb();
        if (fl & 1) readUleb();
        if (mn > memMinPages) memMinPages = mn;
      }
    } else if (secId === 6) { // SEC_GLOBAL
      const count = readUleb();
      for (let i = 0; i < count && pos < secEnd; i++) {
        const valType = bytes[pos++];
        const mut = bytes[pos++];
        const op = bytes[pos++];
        let initVal = null;
        if (op === 0x41) initVal = readSleb() >>> 0;
        else if (op === 0x42) readSleb();
        else if (op === 0x43) pos += 4;
        else if (op === 0x44) pos += 8;
        while (pos < secEnd && bytes[pos] !== 0x0b) pos++;
        if (pos < secEnd) pos++; // OP_END
        if (valType === 0x7f && initVal !== null) {
          allI32Globals.push({ mut: mut !== 0, val: initVal });
          if (mut !== 0) mutI32Globals.push(initVal);
        }
      }
    } else if (secId === 7) { // SEC_EXPORT
      const count = readUleb();
      for (let i = 0; i < count && pos < secEnd; i++) {
        const name = readStr();
        const kind = bytes[pos++];
        const idx = readUleb();
        if (kind === 0 && name === "__ig_studio_heap_end") {
          heapEndFuncIdx = idx;
        }
      }
    } else if (secId === 9) { // SEC_ELEM
      const count = readUleb();
      for (let i = 0; i < count && pos < secEnd; i++) {
        const flags = readUleb();
        if (flags === 0) {
          const op = bytes[pos++];
          let offset = 0;
          if (op === 0x41) offset = readSleb();
          while (pos < secEnd && bytes[pos] !== 0x0b) pos++;
          pos++; // OP_END
          const nElems = readUleb();
          for (let j = 0; j < nElems; j++) readUleb();
          if (offset + nElems > maxTableEnd) maxTableEnd = offset + nElems;
        }
      }
    } else if (secId === 10 && heapEndFuncIdx >= 0) { // SEC_CODE
      const count = readUleb();
      for (let i = 0; i < count && pos < secEnd; i++) {
        const bodySize = readUleb();
        const bodyEnd = pos + bodySize;
        if (numImpFuncs + i === heapEndFuncIdx) {
          const nLocals = readUleb();
          if (nLocals === 0 && pos < bodyEnd && bytes[pos] === 0x41) {
            pos++;
            heapEnd = readSleb() >>> 0;
          }
        }
        pos = bodyEnd;
      }
    } else if (secId === 11) { // SEC_DATA
      const count = readUleb();
      for (let i = 0; i < count && pos < secEnd; i++) {
        const flags = readUleb();
        if (flags === 0) {
          const op = bytes[pos++];
          let offset = 0;
          if (op === 0x41) offset = readSleb();
          while (pos < secEnd && bytes[pos] !== 0x0b) pos++;
          pos++; // OP_END
          const dlen = readUleb();
          pos += dlen;
          const uoff = offset >>> 0;
          if (uoff < minDataAddr) minDataAddr = uoff;
          if (uoff + dlen > maxDataEnd) maxDataEnd = uoff + dlen;
        }
      }
    }
    pos = secEnd;
  }
  return { minDataAddr, maxDataEnd, maxTableEnd, heapEnd, hasOwnMemory, memMinPages, mutI32Globals, allI32Globals };
}

function compileC11({ source, sandboxBase, sandboxSize, tableBase }) {
  const t0 = performance.now();
  const rwFiles = new Map();
  // Append the 2-line linker __heap_base probe after all user lines so we compile a single
  // translation unit (1 compiler pass instead of 2) while keeping user line numbers exact.
  const boundsProbe =
    "\nextern unsigned char __heap_base[];\n" +
    "unsigned int __ig_studio_heap_end(void) { return (unsigned int)(unsigned long)__heap_base; }\n";
  rwFiles.set("tmp/snippet.c", new MemFile(enc.encode(source + boundsProbe)));

  const getFile = (np) => {
    if (rwFiles.has(np)) return rwFiles.get(np);
    const ro = sdkFiles.get(np);
    if (ro) return { buf: ro, len: ro.length, ro: true };
    return null;
  };
  const hasDir = (np) => sdkDirs.has(np);

  const stackTop = (sandboxBase + 32768) >>> 0;
  const argv = [
    "cc",
    "-I/usr/include",
    "-I/usr/include/igni",
    "-I/usr/include/igni/core",
    "-nostdlib",
    "-Wl,--allow-undefined",
    "-Wl,--import-memory",
    "-Wl,--import-table",
    `-Wl,--table-base=${tableBase}`,
    `--stack-size=${stackTop}`,
    "--entry-point=",
    "-e", "on_mount",
    "-e", "__ig_studio_heap_end",
    "-o", "/tmp/out.wasm",
    "/tmp/snippet.c",
  ];

  const openFds = new Map();
  let nextFd = 4;
  let stdoutStr = "";
  let stderrStr = "";
  let mem = null;
  let cachedBuf = null;
  let cachedDv  = null;
  let cachedU8  = null;

  const syncMemViews = () => {
    if (cachedBuf !== mem.buffer) {
      cachedBuf = mem.buffer;
      cachedDv  = new DataView(cachedBuf);
      cachedU8  = new Uint8Array(cachedBuf);
    }
  };
  const dv = () => { syncMemViews(); return cachedDv; };
  const u8 = () => { syncMemViews(); return cachedU8; };

  const writeFilestat = (bufPtr, isDir, size) => {
    const view = dv();
    u8().fill(0, bufPtr, bufPtr + 64);
    view.setUint8(bufPtr + 16, isDir ? 3 : 4);
    view.setBigUint64(bufPtr + 24, 1n, true);
    view.setBigUint64(bufPtr + 32, BigInt(size), true);
  };

  const wasi = {
    args_sizes_get(argcPtr, argvBufSizePtr) {
      let total = 0;
      for (const a of argv) total += enc.encode(a).length + 1;
      dv().setUint32(argcPtr, argv.length, true);
      dv().setUint32(argvBufSizePtr, total, true);
      return ERRNO_SUCCESS;
    },
    args_get(argvPtr, argvBufPtr) {
      const view = dv();
      const bytes = u8();
      let p = argvBufPtr;
      for (let i = 0; i < argv.length; i++) {
        view.setUint32(argvPtr + i * 4, p, true);
        const ab = enc.encode(argv[i]);
        bytes.set(ab, p);
        bytes[p + ab.length] = 0;
        p += ab.length + 1;
      }
      return ERRNO_SUCCESS;
    },
    fd_prestat_get(fd, bufPtr) {
      if (fd !== 3) return ERRNO_BADF;
      const view = dv();
      view.setUint8(bufPtr, 0);      // PREOPENTYPE_DIR
      view.setUint32(bufPtr + 4, 1, true); // pr_name_len = strlen("/")
      return ERRNO_SUCCESS;
    },
    fd_prestat_dir_name(fd, pathPtr, pathLen) {
      if (fd !== 3) return ERRNO_BADF;
      if (pathLen >= 1) u8()[pathPtr] = 0x2f; // '/'
      return ERRNO_SUCCESS;
    },
    path_filestat_get(dirfd, flags, pathPtr, pathLen, bufPtr) {
      const np = normPath(dec.decode(u8().subarray(pathPtr, pathPtr + pathLen)));
      if (hasDir(np)) {
        writeFilestat(bufPtr, true, 0);
        return ERRNO_SUCCESS;
      }
      const f = getFile(np);
      if (!f) return ERRNO_NOENT;
      writeFilestat(bufPtr, false, f.len);
      return ERRNO_SUCCESS;
    },
    fd_filestat_get(fd, bufPtr) {
      if (fd === 3) {
        writeFilestat(bufPtr, true, 0);
        return ERRNO_SUCCESS;
      }
      const entry = openFds.get(fd);
      if (!entry) return ERRNO_BADF;
      writeFilestat(bufPtr, false, entry.file.len);
      return ERRNO_SUCCESS;
    },
    path_open(dirfd, dirflags, pathPtr, pathLen, oflags, rightsBase, rightsInh, fdflags, openedFdPtr) {
      const np = normPath(dec.decode(u8().subarray(pathPtr, pathPtr + pathLen)));
      let f = getFile(np);
      if (f) {
        if ((oflags & OFLAGS_CREAT) && (oflags & OFLAGS_EXCL)) return ERRNO_EXIST;
        if (f.ro && (oflags & (OFLAGS_CREAT | OFLAGS_TRUNC))) {
          f = new MemFile(f.buf.slice());
          rwFiles.set(np, f);
        }
        if (oflags & OFLAGS_TRUNC) f.truncate();
      } else {
        if (!(oflags & OFLAGS_CREAT)) return ERRNO_NOENT;
        f = new MemFile(null);
        rwFiles.set(np, f);
      }
      const fd = nextFd++;
      openFds.set(fd, { path: np, file: f, pos: 0 });
      dv().setUint32(openedFdPtr, fd, true);
      return ERRNO_SUCCESS;
    },
    fd_read(fd, iovsPtr, iovsLen, nreadPtr) {
      const entry = openFds.get(fd);
      if (!entry) return ERRNO_BADF;
      const view = dv();
      const bytes = u8();
      let total = 0;
      for (let i = 0; i < iovsLen; i++) {
        const ptr = view.getUint32(iovsPtr + i * 8, true);
        const len = view.getUint32(iovsPtr + i * 8 + 4, true);
        const avail = Math.max(0, entry.file.len - entry.pos);
        const n = Math.min(len, avail);
        if (n > 0) {
          bytes.set(entry.file.buf.subarray(entry.pos, entry.pos + n), ptr);
          entry.pos += n;
          total += n;
        }
      }
      view.setUint32(nreadPtr, total, true);
      return ERRNO_SUCCESS;
    },
    fd_write(fd, iovsPtr, iovsLen, nwrittenPtr) {
      const view = dv();
      const bytes = u8();
      let total = 0;
      if (fd === 1 || fd === 2) {
        for (let i = 0; i < iovsLen; i++) {
          const ptr = view.getUint32(iovsPtr + i * 8, true);
          const len = view.getUint32(iovsPtr + i * 8 + 4, true);
          const str = dec.decode(bytes.subarray(ptr, ptr + len));
          if (fd === 1) stdoutStr += str;
          else stderrStr += str;
          total += len;
        }
        view.setUint32(nwrittenPtr, total, true);
        return ERRNO_SUCCESS;
      }
      const entry = openFds.get(fd);
      if (!entry) return ERRNO_BADF;
      for (let i = 0; i < iovsLen; i++) {
        const ptr = view.getUint32(iovsPtr + i * 8, true);
        const len = view.getUint32(iovsPtr + i * 8 + 4, true);
        if (len > 0) {
          entry.file.writeAt(entry.pos, bytes.subarray(ptr, ptr + len));
          entry.pos += len;
          total += len;
        }
      }
      view.setUint32(nwrittenPtr, total, true);
      return ERRNO_SUCCESS;
    },
    fd_seek(fd, offsetBig, whence, newoffsetPtr) {
      const entry = openFds.get(fd);
      if (!entry) return ERRNO_BADF;
      const off = Number(offsetBig);
      let nextPos = entry.pos;
      if (whence === 0) nextPos = off;
      else if (whence === 1) nextPos = entry.pos + off;
      else if (whence === 2) nextPos = entry.file.len + off;
      else return ERRNO_INVAL;
      if (nextPos < 0) nextPos = 0;
      entry.pos = nextPos;
      dv().setBigUint64(newoffsetPtr, BigInt(entry.pos), true);
      return ERRNO_SUCCESS;
    },
    fd_close(fd) {
      openFds.delete(fd);
      return ERRNO_SUCCESS;
    },
    path_unlink_file(dirfd, pathPtr, pathLen) {
      const np = normPath(dec.decode(u8().subarray(pathPtr, pathPtr + pathLen)));
      rwFiles.delete(np);
      return ERRNO_SUCCESS;
    },
    random_get(bufPtr, bufLen) {
      const slice = u8().subarray(bufPtr, bufPtr + bufLen);
      if (typeof crypto !== "undefined" && crypto.getRandomValues) {
        crypto.getRandomValues(slice);
      } else {
        for (let i = 0; i < slice.length; i++) slice[i] = (Math.random() * 256) | 0;
      }
      return ERRNO_SUCCESS;
    },
    proc_exit(code) {
      throw new WasiExit(code);
    },
  };

  let exitCode = 0;
  try {
    const inst = new WebAssembly.Instance(ccModule, { wasi_snapshot_preview1: wasi });
    mem = inst.exports.memory;
    inst.exports._start();
  } catch (e) {
    if (e instanceof WasiExit) {
      exitCode = e.code;
    } else {
      const compileMs = performance.now() - t0;
      return {
        ok: false,
        compileMs,
        diagnostics: `${stderrStr}\nCompiler trap: ${e && e.message ? e.message : String(e)}`.trim(),
      };
    }
  }

  const compileMs = performance.now() - t0;
  const diag = (stderrStr + (stdoutStr ? `\n${stdoutStr}` : ""))
    .replaceAll("/tmp/snippet.c:", "studio.c:")
    .replaceAll("/tmp/snippet.c(", "studio.c(")
    .trim();

  if (exitCode !== 0) {
    return {
      ok: false,
      compileMs,
      diagnostics: diag || `Compiler exited with status ${exitCode}`,
    };
  }

  const outFile = rwFiles.get("tmp/out.wasm");
  if (!outFile || outFile.len < 8) {
    return {
      ok: false,
      compileMs,
      diagnostics: diag || "Compiler produced no WebAssembly output",
    };
  }

  const wasmBytes = outFile.toBytes();
  const info = inspectGuestWasm(wasmBytes);
  const sandboxEnd = (sandboxBase + sandboxSize) >>> 0;
  if (info.hasOwnMemory) {
    return {
      ok: false,
      compileMs,
      diagnostics: "Guest module unexpectedly defines its own linear memory outside Studio sandbox",
    };
  }
  for (const sp of info.mutI32Globals) {
    if (sp <= sandboxBase || sp > sandboxEnd) {
      return {
        ok: false,
        compileMs,
        diagnostics: `Guest stack pointer (0x${sp.toString(16)}) outside Studio sandbox [0x${sandboxBase.toString(16)}, 0x${sandboxEnd.toString(16)})`,
      };
    }
  }
  const effectiveEnd = Math.max(info.maxDataEnd, info.heapEnd);
  if (info.heapEnd === 0 || info.heapEnd < sandboxBase || effectiveEnd > sandboxEnd ||
      (info.minDataAddr !== 0xffffffff && info.minDataAddr < sandboxBase)) {
    const usedBytes = Math.max(0, effectiveEnd - sandboxBase);
    return {
      ok: false,
      compileMs,
      diagnostics: `Static data + .bss (${usedBytes} B) exceeds Studio ${Math.floor(sandboxSize / 1024)} KB sandbox buffer`,
    };
  }

  return {
    ok: true,
    wasmBytes,
    compileMs,
    diagnostics: diag,
    maxTableEnd: info.maxTableEnd,
  };
}

self.onmessage = async (ev) => {
  const msg = ev.data || {};
  const id = msg.id;
  try {
    if (msg.type === "init") {
      await ensureBooted(msg.baseUrl || ".");
      try {
        compileC11({
          source: "#include <igni/short.h>\nvoid on_mount(ig_ctx_t *c, ig_win_t w, ig_node_t r, void *u) { (void)c;(void)w;(void)r;(void)u; }\n",
          sandboxBase: 65536,
          sandboxSize: 131072,
          tableBase: 512,
        });
      } catch {}
      self.postMessage({ id, type: "ready", ok: true });
      return;
    }
    if (msg.type === "compile") {
      await ensureBooted(msg.baseUrl || ".");
      const res = compileC11(msg);
      if (res.ok && res.wasmBytes) {
        self.postMessage({ id, type: "compiled", ...res }, [res.wasmBytes.buffer]);
      } else {
        self.postMessage({ id, type: "compiled", ...res });
      }
    }
  } catch (err) {
    self.postMessage({
      id,
      type: "compiled",
      ok: false,
      compileMs: 0,
      diagnostics: `Studio compiler worker error: ${err && err.message ? err.message : String(err)}`,
    });
  }
};
