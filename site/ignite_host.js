// Ignite UI — Browser Host for Freestanding WebAssembly (WebGPU primary + automatic WebGL2 fallback)
// Zero npm dependencies; runs the exact same C11 Ignite UI app that compiles to native Wayland+Vulkan.

const ATLAS_W = 2048;
const ATLAS_H = 1024;

const CURSORS = [
  "default", "default", "pointer", "ew-resize", "ns-resize",
  "grab", "grabbing", "text", "crosshair"
];

const KEY_MAP = {
  Escape: 1, Tab: 2, Enter: 3, " ": 4, Backspace: 5, Delete: 6, Insert: 7,
  ArrowLeft: 8, ArrowRight: 9, ArrowUp: 10, ArrowDown: 11,
  Home: 12, End: 13, PageUp: 14, PageDown: 15,
  "-": 52, "=": 53, "[": 54, "]": 55, "\\": 56, ";": 57, "'": 58, "`": 59, ",": 60, ".": 61, "/": 62
};

function mapDomKey(ev) {
  if (KEY_MAP[ev.key] !== undefined) return KEY_MAP[ev.key];
  if (ev.key && ev.key.length === 1) {
    const c = ev.key.toLowerCase().charCodeAt(0);
    if (c >= 48 && c <= 57) return 16 + (c - 48); // IUI_KEY_0..9
    if (c >= 97 && c <= 122) return 26 + (c - 97); // IUI_KEY_A..Z
  }
  return 0;
}

function fontCss(fontId, px) {
  const fam = '"Inter", "JetBrains Mono", system-ui, -apple-system, sans-serif';
  if (fontId === 2) return `700 ${px}px ${fam}`;
  if (fontId === 1) return `600 ${px}px ${fam}`;
  return `400 ${px}px ${fam}`;
}

class GlyphAtlas {
  constructor() {
    this.canvas = document.createElement("canvas");
    this.canvas.width = ATLAS_W;
    this.canvas.height = ATLAS_H;
    this.ctx = this.canvas.getContext("2d", { willReadFrequently: false });
    this.ctx.clearRect(0, 0, ATLAS_W, ATLAS_H);
    this.penX = 2;
    this.penY = 2;
    this.rowH = 0;
    this.dirty = true;
    this.cache = new Map();
    this.measureCache = new Map();
  }

  measureText(fontId, px, str) {
    const key = `${fontId}:${px}:${str}`;
    let m = this.measureCache.get(key);
    if (m) return m;
    this.ctx.font = fontCss(fontId, px);
    const tm = this.ctx.measureText(str);
    m = { w: Math.ceil(tm.width), h: Math.ceil(px * 1.28) };
    if (this.measureCache.size > 4096) this.measureCache.clear();
    this.measureCache.set(key, m);
    return m;
  }

  getRun(fontId, px, str) {
    const key = `${fontId}:${px}:${str}`;
    let g = this.cache.get(key);
    if (g) return g;

    this.ctx.font = fontCss(fontId, px);
    const tm = this.ctx.measureText(str);
    const w = Math.min(ATLAS_W - 4, Math.max(1, Math.ceil(tm.width) + 4));
    const h = Math.max(4, Math.ceil(px * 1.38));

    if (this.penX + w + 2 > ATLAS_W) {
      this.penX = 2;
      this.penY += this.rowH + 2;
      this.rowH = 0;
    }
    if (this.penY + h + 2 > ATLAS_H) {
      // Atlas full: reset cleanly
      this.ctx.clearRect(0, 0, ATLAS_W, ATLAS_H);
      this.cache.clear();
      this.penX = 2;
      this.penY = 2;
      this.rowH = 0;
    }

    const x = this.penX;
    const y = this.penY;
    this.penX += w + 2;
    if (h > this.rowH) this.rowH = h;

    this.ctx.fillStyle = "#ffffff";
    this.ctx.textBaseline = "middle";
    this.ctx.fillText(str, x + 2, y + h * 0.52);
    this.dirty = true;

    g = {
      w, h,
      u0: x / ATLAS_W,
      v0: y / ATLAS_H,
      u1: (x + w) / ATLAS_W,
      v1: (y + h) / ATLAS_H,
    };
    this.cache.set(key, g);
    return g;
  }
}

async function createWebGPURenderer(canvas, wgslUrl, atlas) {
  if (!("gpu" in navigator)) return null;
  let adapter = null;
  try { adapter = await navigator.gpu.requestAdapter(); } catch { return null; }
  if (!adapter) return null;
  const device = await adapter.requestDevice();
  const ctx = canvas.getContext("webgpu");
  if (!ctx) return null;
  const format = navigator.gpu.getPreferredCanvasFormat();
  ctx.configure({ device, format, alphaMode: "premultiplied" });

  const wgsl = await (await fetch(wgslUrl)).text();
  const module = device.createShaderModule({ code: wgsl });
  const pipeline = device.createRenderPipeline({
    layout: "auto",
    vertex: { module, entryPoint: "vs_main" },
    fragment: {
      module,
      entryPoint: "fs_main",
      targets: [{
        format,
        blend: {
          color: { srcFactor: "one", dstFactor: "one-minus-src-alpha", operation: "add" },
          alpha: { srcFactor: "one", dstFactor: "one-minus-src-alpha", operation: "add" },
        },
      }],
    },
    primitive: { topology: "triangle-list" },
  });

  const uniformBuf = device.createBuffer({
    size: 16,
    usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST,
  });
  const quadBuf = device.createBuffer({
    size: 8192 * 96,
    usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST,
  });
  const atlasTex = device.createTexture({
    size: [ATLAS_W, ATLAS_H, 1],
    format: "rgba8unorm",
    usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST | GPUTextureUsage.RENDER_ATTACHMENT,
  });
  const sampler = device.createSampler({ magFilter: "linear", minFilter: "linear" });
  const bindGroup = device.createBindGroup({
    layout: pipeline.getBindGroupLayout(0),
    entries: [
      { binding: 0, resource: { buffer: uniformBuf } },
      { binding: 1, resource: { buffer: quadBuf } },
      { binding: 2, resource: atlasTex.createView() },
      { binding: 3, resource: sampler },
    ],
  });

  return {
    name: "WebGPU",
    render(w, h, clearRgba, quadBytes, quadCount) {
      if (atlas.dirty) {
        device.queue.copyExternalImageToTexture(
          { source: atlas.canvas },
          { texture: atlasTex },
          [ATLAS_W, ATLAS_H]
        );
        atlas.dirty = false;
      }
      device.queue.writeBuffer(uniformBuf, 0, new Float32Array([w, h, 0, 0]));
      if (quadCount > 0) {
        device.queue.writeBuffer(quadBuf, 0, quadBytes, 0, quadCount * 96);
      }
      const enc = device.createCommandEncoder();
      const pass = enc.beginRenderPass({
        colorAttachments: [{
          view: ctx.getCurrentTexture().createView(),
          clearValue: { r: clearRgba[0], g: clearRgba[1], b: clearRgba[2], a: 1.0 },
          loadOp: "clear",
          storeOp: "store",
        }],
      });
      if (quadCount > 0) {
        pass.setPipeline(pipeline);
        pass.setBindGroup(0, bindGroup);
        pass.draw(6, quadCount, 0, 0);
      }
      pass.end();
      device.queue.submit([enc.finish()]);
    },
  };
}

async function createWebGL2Renderer(canvas, vertUrl, fragUrl, atlas) {
  const gl = canvas.getContext("webgl2", { alpha: false, antialias: false, premultipliedAlpha: true });
  if (!gl) throw new Error("Neither WebGPU nor WebGL2 is available");

  const [vsSrc, fsSrc] = await Promise.all([
    fetch(vertUrl).then(r => r.text()),
    fetch(fragUrl).then(r => r.text()),
  ]);

  function compile(type, src) {
    const s = gl.createShader(type);
    gl.shaderSource(s, src);
    gl.compileShader(s);
    if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) {
      throw new Error(gl.getShaderInfoLog(s));
    }
    return s;
  }

  const prog = gl.createProgram();
  gl.attachShader(prog, compile(gl.VERTEX_SHADER, vsSrc));
  gl.attachShader(prog, compile(gl.FRAGMENT_SHADER, fsSrc));
  gl.linkProgram(prog);
  if (!gl.getProgramParameter(prog, gl.LINK_STATUS)) {
    throw new Error(gl.getProgramInfoLog(prog));
  }

  const vao = gl.createVertexArray();
  gl.bindVertexArray(vao);

  // Quad data texture: 1024 x 48 RGBA32F holds 8192 quads * 6 vec4s
  const quadTex = gl.createTexture();
  gl.activeTexture(gl.TEXTURE0);
  gl.bindTexture(gl.TEXTURE_2D, quadTex);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
  const quadTexBuf = new Float32Array(1024 * 48 * 4);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32F, 1024, 48, 0, gl.RGBA, gl.FLOAT, quadTexBuf);

  const atlasTex = gl.createTexture();
  gl.activeTexture(gl.TEXTURE1);
  gl.bindTexture(gl.TEXTURE_2D, atlasTex);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, ATLAS_W, ATLAS_H, 0, gl.RGBA, gl.UNSIGNED_BYTE, atlas.canvas);

  const locVp = gl.getUniformLocation(prog, "u_viewport");
  const locQt = gl.getUniformLocation(prog, "u_quad_tex");
  const locAt = gl.getUniformLocation(prog, "u_atlas");

  gl.enable(gl.BLEND);
  gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);

  return {
    name: "WebGL2",
    render(w, h, clearRgba, quadBytes, quadCount) {
      gl.viewport(0, 0, w, h);
      gl.clearColor(clearRgba[0], clearRgba[1], clearRgba[2], 1.0);
      gl.clear(gl.COLOR_BUFFER_BIT);
      if (quadCount <= 0) return;

      gl.useProgram(prog);
      gl.bindVertexArray(vao);
      gl.uniform2f(locVp, w, h);
      gl.uniform1i(locQt, 0);
      gl.uniform1i(locAt, 1);

      const srcF32 = new Float32Array(quadBytes.buffer, quadBytes.byteOffset, quadCount * 24);
      quadTexBuf.set(srcF32, 0);
      const rows = Math.ceil((quadCount * 6) / 1024);
      gl.activeTexture(gl.TEXTURE0);
      gl.bindTexture(gl.TEXTURE_2D, quadTex);
      gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 1024, rows, gl.RGBA, gl.FLOAT, quadTexBuf);

      if (atlas.dirty) {
        gl.activeTexture(gl.TEXTURE1);
        gl.bindTexture(gl.TEXTURE_2D, atlasTex);
        gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, gl.RGBA, gl.UNSIGNED_BYTE, atlas.canvas);
        atlas.dirty = false;
      }

      gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, quadCount);
    },
  };
}

export async function bootIgniteUI(canvas, badgeEl, opts = {}) {
  const wasmUrl = opts.wasmUrl || "./ignite_gallery.wasm";
  const wgslUrl = opts.wgslUrl || "./ui_sdf.wgsl";
  const vertUrl = opts.vertUrl || "./ui_sdf.vert";
  const fragUrl = opts.fragUrl || "./ui_sdf.frag";

  const atlas = new GlyphAtlas();
  let wasm = null;
  let mem = null;
  const dec = new TextDecoder("utf-8");
  const enc = new TextEncoder();

  function readStr(ptr, len) {
    return dec.decode(new Uint8Array(mem.buffer, ptr, len));
  }

  const imports = {
    env: {
      iui_wasm_now_ms: () => performance.now(),
      iui_wasm_sinf: (x) => Math.sin(x),
      iui_wasm_cosf: (x) => Math.cos(x),
      iui_wasm_atan2f: (y, x) => Math.atan2(y, x),
      iui_wasm_expf: (x) => Math.exp(x),
      iui_wasm_powf: (x, y) => Math.pow(x, y),
      iui_wasm_js_measure_text: (fontId, logicalPx, scale, ptr, len, outWPtr, outHPtr) => {
        const str = readStr(ptr, len);
        const px = Math.max(8, Math.round(logicalPx * scale));
        const m = atlas.measureText(fontId, px, str);
        const f32 = new Float32Array(mem.buffer);
        f32[outWPtr >> 2] = m.w / scale;
        f32[outHPtr >> 2] = m.h / scale;
      },
      iui_wasm_js_emit_text: (scale, lx, ly, lw, lh, fontId, logicalPx, r, g, b, a, c0, c1, c2, c3, ptr, len) => {
        const str = readStr(ptr, len);
        if (!str) return;
        const px = Math.max(8, Math.round(logicalPx * scale));
        const run = atlas.getRun(fontId, px, str);
        const x = Math.round(lx * scale) - 2;
        const y = Math.round((ly + lh * 0.5) * scale - run.h * 0.5);
        wasm.iui_wasm_push_glyph_quad(
          x, y, run.w, run.h,
          run.u0, run.v0, run.u1, run.v1,
          r, g, b, a, c0, c1, c2, c3
        );
      },
    },
  };

  const wasmResp = await fetch(wasmUrl);
  const wasmBytes = await wasmResp.arrayBuffer();
  const { instance } = await WebAssembly.instantiate(wasmBytes, imports);
  wasm = instance.exports;
  mem = wasm.memory;

  let gpu = await createWebGPURenderer(canvas, wgslUrl, atlas);
  if (!gpu) {
    gpu = await createWebGL2Renderer(canvas, vertUrl, fragUrl, atlas);
  }

  let dirty = true;
  let rafScheduled = false;

  function syncSize() {
    const dpr = Math.max(1, Math.min(3, window.devicePixelRatio || 1));
    const lw = Math.max(300, Math.floor(window.innerWidth));
    const lh = Math.max(240, Math.floor(window.innerHeight));
    const pw = Math.round(lw * dpr);
    const ph = Math.round(lh * dpr);
    if (canvas.width !== pw || canvas.height !== ph) {
      canvas.width = pw;
      canvas.height = ph;
    }
    return { lw, lh, pw, ph, dpr };
  }

  const initSz = syncSize();
  wasm.iui_wasm_init(initSz.lw, initSz.lh, initSz.dpr);
  if (badgeEl) {
    const kb = Math.round(wasmBytes.byteLength / 1024);
    badgeEl.textContent = `${gpu.name} · ${kb} KiB WASM`;
  }

  function requestFrame() {
    dirty = true;
    if (!rafScheduled) {
      rafScheduled = true;
      requestAnimationFrame(tick);
    }
  }

  function tick(now) {
    rafScheduled = false;
    if (!dirty) return;
    dirty = false;
    const sz = syncSize();
    const anim = wasm.iui_wasm_step_frame(now);
    const qPtr = wasm.iui_wasm_quads_ptr();
    const qCnt = wasm.iui_wasm_quads_count();
    const cPtr = wasm.iui_wasm_clear_rgba_ptr();
    const clearRgba = new Float32Array(mem.buffer, cPtr, 4);
    const quadBytes = new Uint8Array(mem.buffer, qPtr, qCnt * 96);
    gpu.render(sz.pw, sz.ph, clearRgba, quadBytes, qCnt);
    canvas.style.cursor = CURSORS[wasm.iui_wasm_cursor()] || "default";
    if (anim) requestFrame();
  }

  // Two initial frames to settle Clay bounding boxes cleanly
  wasm.iui_wasm_step_frame(performance.now());
  requestFrame();

  window.addEventListener("resize", () => {
    const sz = syncSize();
    wasm.iui_wasm_resize(sz.lw, sz.lh, sz.dpr);
    requestFrame();
  });
  canvas.addEventListener("pointermove", (e) => {
    const r = canvas.getBoundingClientRect();
    wasm.iui_wasm_pointer_move(e.clientX - r.left, e.clientY - r.top);
    requestFrame();
  });
  canvas.addEventListener("pointerdown", (e) => {
    const r = canvas.getBoundingClientRect();
    wasm.iui_wasm_pointer_move(e.clientX - r.left, e.clientY - r.top);
    wasm.iui_wasm_pointer_button(e.button, 1, performance.now());
    requestFrame();
  });
  window.addEventListener("pointerup", (e) => {
    wasm.iui_wasm_pointer_button(e.button, 0, performance.now());
    requestFrame();
  });
  canvas.addEventListener("contextmenu", (e) => e.preventDefault());
  canvas.addEventListener("wheel", (e) => {
    e.preventDefault();
    wasm.iui_wasm_scroll(-e.deltaX * 0.25, -e.deltaY * 0.25);
    requestFrame();
  }, { passive: false });
  window.addEventListener("keydown", (e) => {
    const keyId = mapDomKey(e);
    const mods = (e.shiftKey ? 1 : 0) | (e.ctrlKey ? 2 : 0) | (e.altKey ? 4 : 0) | (e.metaKey ? 8 : 0);
    const text = (e.key && e.key.length === 1 && !e.ctrlKey && !e.altKey && !e.metaKey) ? e.key : "";
    const scratch = wasm.iui_wasm_scratch_ptr();
    const bytes = enc.encode(text);
    new Uint8Array(mem.buffer, scratch, bytes.length).set(bytes);
    const handled = wasm.iui_wasm_key(keyId, mods, 1, e.repeat ? 1 : 0, scratch, bytes.length, performance.now());
    if (handled || e.key === "Tab" || (e.ctrlKey && (e.key === "k" || e.key === "K"))) {
      e.preventDefault();
    }
    requestFrame();
  });

  // Expose live diagnostics & agent verification bridge on window.igniteUI
  window.igniteUI = {
    backend: gpu.name,
    wasmBytes: wasmBytes.byteLength,
    quadCount: () => wasm.iui_wasm_quads_count(),
    setDark: (d) => { wasm.iui_wasm_set_dark(d ? 1 : 0); requestFrame(); },
    setFont: (px) => { wasm.iui_wasm_set_font(px); requestFrame(); },
    auditJson: () => {
      const n = wasm.iui_wasm_audit_json();
      return JSON.parse(readStr(wasm.iui_wasm_scratch_ptr(), n));
    },
    treeJson: () => {
      const n = wasm.iui_wasm_tree_json();
      return JSON.parse(readStr(wasm.iui_wasm_scratch_ptr(), n));
    },
    inspectorJson: () => {
      const n = wasm.iui_wasm_inspector_json();
      return JSON.parse(readStr(wasm.iui_wasm_scratch_ptr(), n));
    },
  };
}
