// Igni — Lazy WebGL2 Fallback Renderer Module (GLSL ES 3.00, Full Post-FX Parity)
// Dynamically imported by site/igni_host.js ONLY when WebGPU is unavailable, disabled, or probe-rejected.
// 100% generic across every Igni app; zero app-specific logic.

export async function createWebGL2Renderer(canvas, baseUrl, onRestored = null, gpuTierOverride = null, helpers = {}) {
  const ATLAS_W = helpers.ATLAS_W || 2048;
  const ATLAS_H = helpers.ATLAS_H || 2048;
  const OP_BYTES = helpers.OP_BYTES || 80;
  const fetchText = helpers.fetchText || (async (url) => {
    const r = await fetch(url);
    if (!r.ok) throw new Error(`HTTP ${r.status} fetching ${url}`);
    return r.text();
  });
  const isSoftwareRendererStr = helpers.isSoftwareRendererStr || ((s) =>
    /swiftshader|llvmpipe|lavapipe|software|microsoft basic render|mesa offscreen/i.test(s || "")
  );
  const srgbToLin = helpers.srgbToLin || ((c) =>
    c <= 0.04045 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4)
  );

  // Overlap GLSL shader fetches in parallel with the software-caveat probe and WebGL2 context creation
  const glslPromise = Promise.all([
    fetchText(`${baseUrl}/webgl2/ui_sdf.vert`),
    fetchText(`${baseUrl}/webgl2/ui_sdf.frag`),
    fetchText(`${baseUrl}/webgl2/ui_vector.vert`),
    fetchText(`${baseUrl}/webgl2/ui_vector.frag`),
    fetchText(`${baseUrl}/webgl2/ui_blur.vert`),
    fetchText(`${baseUrl}/webgl2/ui_blur.frag`),
  ]);
  glslPromise.catch(() => {});

  // Probe failIfMajorPerformanceCaveat on a tiny throwaway canvas to detect CPU software WebGL2
  let majorCaveat = false;
  try {
    const probe = document.createElement("canvas");
    probe.width = 1; probe.height = 1;
    const pgl = probe.getContext("webgl2", { failIfMajorPerformanceCaveat: true });
    if (!pgl) {
      majorCaveat = true;
    } else {
      const loseExt = pgl.getExtension("WEBGL_lose_context");
      if (loseExt) loseExt.loseContext();
    }
  } catch {
    majorCaveat = true;
  }

  const gl = canvas.getContext("webgl2", { alpha: false, antialias: false, premultipliedAlpha: true });
  let glRendererStr = "";
  if (gl) {
    try {
      const dbg = gl.getExtension("WEBGL_debug_renderer_info");
      if (dbg) glRendererStr = String(gl.getParameter(dbg.UNMASKED_RENDERER_WEBGL) || "");
      if (!glRendererStr) glRendererStr = String(gl.getParameter(gl.RENDERER) || "");
    } catch {
      glRendererStr = "";
    }
  }
  const detectedGpuTier = (majorCaveat || isSoftwareRendererStr(glRendererStr)) ? 0 : 2;
  let gpuTier = (gpuTierOverride !== null) ? gpuTierOverride : detectedGpuTier;
  if (!gl) throw new Error("Neither WebGPU nor WebGL2 is available");

  const [sdfVs, sdfFs, vecVs, vecFs, blVs, blFs] = await glslPromise;

  function link(vsSrc, fsSrc) {
    const compile = (type, src) => {
      const s = gl.createShader(type);
      gl.shaderSource(s, src);
      gl.compileShader(s);
      if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) {
        const log = gl.getShaderInfoLog(s) || "shader compile failed";
        gl.deleteShader(s);
        throw new Error(log);
      }
      return s;
    };
    let vs = null, fs = null, p = null;
    try {
      vs = compile(gl.VERTEX_SHADER, vsSrc);
      fs = compile(gl.FRAGMENT_SHADER, fsSrc);
      p = gl.createProgram();
      gl.attachShader(p, vs);
      gl.attachShader(p, fs);
      gl.linkProgram(p);
      if (!gl.getProgramParameter(p, gl.LINK_STATUS)) {
        const log = gl.getProgramInfoLog(p) || "program link failed";
        gl.deleteProgram(p);
        throw new Error(log);
      }
      return p;
    } finally {
      if (vs) gl.deleteShader(vs);
      if (fs) gl.deleteShader(fs);
    }
  }

  let linearRt = 0;
  let maxTexDim = 4096;
  const RT_QUANT = 256;
  let sdfProg = null, vecProg = null, blurProg = null;
  let emptyVao = null, vecVao = null, vecVbo = null, vecIbo = null;
  let quadTex = null, atlasTex = null, whiteTex = null;
  const glImages = new Map();
  const quadTexData = new Float32Array(1024 * 256 * 4);
  let allocW = 0, allocH = 0, allocDirect = -1;
  let sceneRT = null, halfRT = null, quarterRT = null, drsRT = null, staticShRT = null;
  let staticShPending = 0, staticShHash = 0, staticShW = 0, staticShH = 0;
  let sceneMsaaFbo = null, sceneMsaaRb = null;
  let msaaSamples = 0;
  let msaaProbed = false;
  let uSdfVp, uSdfBm, uSdfBq, uSdfQt, uSdfAt, uSdfBl, uSdfIm, uSdfLn;
  let uVecVp, uVecXm, uVecXt, uVecCl, uVecLn;
  let uBlSrc, uBlTs, uBlUm, uBlOff, uBlMod, uBlLn;
  const glShaderProgs = new Map();
  let parallelExt = null;
  let timerExt = null;
  const timerPending = [];
  let lastGpuMs = 0;
  let resourcesReady = false;

  function initGlResources() {
    if (gl.isContextLost()) {
      parallelExt = null;
      glShaderProgs.clear();
      resourcesReady = false;
      return false;
    }
    const useFloat = Boolean(gl.getExtension("EXT_color_buffer_float") || gl.getExtension("EXT_color_buffer_half_float"));
    parallelExt = gl.getExtension("KHR_parallel_shader_compile") || null;
    timerExt    = gl.getExtension("EXT_disjoint_timer_query_webgl2") || null;
    timerPending.length = 0;
    lastGpuMs = 0;
    linearRt = useFloat ? 1 : 0;
    maxTexDim = Math.min(8192, gl.getParameter(gl.MAX_TEXTURE_SIZE) || 4096);

    sdfProg  = link(sdfVs, sdfFs);
    vecProg  = link(vecVs, vecFs);
    blurProg = link(blVs, blFs);

    emptyVao = gl.createVertexArray();
    vecVao   = gl.createVertexArray();
    vecVbo   = gl.createBuffer();
    vecIbo   = gl.createBuffer();
    gl.bindVertexArray(vecVao);
    gl.bindBuffer(gl.ARRAY_BUFFER, vecVbo);
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 24, 0);
    gl.enableVertexAttribArray(1);
    gl.vertexAttribPointer(1, 4, gl.FLOAT, false, 24, 8);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, vecIbo);
    gl.bindVertexArray(null);

    quadTex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, quadTex);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32F, 1024, 256, 0, gl.RGBA, gl.FLOAT, quadTexData);

    atlasTex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, atlasTex);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, ATLAS_W, ATLAS_H, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(ATLAS_W * ATLAS_H * 4));

    whiteTex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, whiteTex);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array([255, 255, 255, 255]));
    glImages.clear();

    allocW = 0; allocH = 0; allocDirect = -1;
    sceneRT = null; halfRT = null; quarterRT = null; drsRT = null; staticShRT = null;
    staticShPending = 0; staticShHash = 0; staticShW = 0; staticShH = 0;
    sceneMsaaFbo = null; sceneMsaaRb = null;
    msaaProbed = false;
    msaaSamples = 0;
    if (gpuTier >= 2) {
      try {
        const rtFmt = linearRt ? gl.RGBA16F : gl.RGBA8;
        const supported = gl.getInternalformatParameter(gl.RENDERBUFFER, rtFmt, gl.SAMPLES);
        if (supported && supported.length > 0) {
          for (let i = 0; i < supported.length; i++) {
            if (supported[i] === 4) { msaaSamples = 4; break; }
          }
        }
      } catch {
        msaaSamples = 0;
      }
    }

    uSdfVp = gl.getUniformLocation(sdfProg, "u_viewport");
    uSdfBm = gl.getUniformLocation(sdfProg, "u_blur_uv_max");
    uSdfBq = gl.getUniformLocation(sdfProg, "u_base_quad");
    uSdfQt = gl.getUniformLocation(sdfProg, "u_quad_tex");
    uSdfAt = gl.getUniformLocation(sdfProg, "u_atlas");
    uSdfBl = gl.getUniformLocation(sdfProg, "u_blur");
    uSdfIm = gl.getUniformLocation(sdfProg, "u_image");
    uSdfLn = gl.getUniformLocation(sdfProg, "u_linear_rt");

    uVecVp = gl.getUniformLocation(vecProg, "u_vp_scale_op");
    uVecXm = gl.getUniformLocation(vecProg, "u_xform_mat");
    uVecXt = gl.getUniformLocation(vecProg, "u_xform_t");
    uVecCl = gl.getUniformLocation(vecProg, "u_clip_rect");
    uVecLn = gl.getUniformLocation(vecProg, "u_linear_rt");

    uBlSrc = gl.getUniformLocation(blurProg, "u_src");
    uBlTs  = gl.getUniformLocation(blurProg, "u_texel_size");
    uBlUm  = gl.getUniformLocation(blurProg, "u_uv_max");
    uBlOff = gl.getUniformLocation(blurProg, "u_offset");
    uBlMod = gl.getUniformLocation(blurProg, "u_mode");
    uBlLn  = gl.getUniformLocation(blurProg, "u_linear_rt");

    glShaderProgs.clear();
    resourcesReady = true;
    return true;
  }

  canvas.addEventListener("webglcontextlost", (ev) => {
    ev.preventDefault();
    resourcesReady = false;
    parallelExt = null;
    timerExt = null;
    timerPending.length = 0;
    lastGpuMs = 0;
    glShaderProgs.clear();
  });
  canvas.addEventListener("webglcontextrestored", () => {
    try {
      if (initGlResources() && onRestored) onRestored();
    } catch (err) {
      console.error("WebGL2 context restore failed:", err);
    }
  });

  if (!gl.isContextLost()) {
    initGlResources();
  }

  function makeRT(w, h, useFloat) {
    const tex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, tex);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    if (useFloat) {
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA16F, w, h, 0, gl.RGBA, gl.HALF_FLOAT, null);
    } else {
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
    }
    const fbo = gl.createFramebuffer();
    gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, tex, 0);
    gl.disable(gl.SCISSOR_TEST);
    gl.colorMask(true, true, true, true);
    gl.clearColor(0, 0, 0, 0);
    gl.clear(gl.COLOR_BUFFER_BIT);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    return { tex, fbo, w, h };
  }

  function hashShaderUbo32(u32, shaderId, ver, tw, th, lin) {
    let h = 2166136261 >>> 0;
    h = Math.imul(h ^ (shaderId >>> 0), 16777619) >>> 0;
    h = Math.imul(h ^ (ver >>> 0), 16777619) >>> 0;
    h = Math.imul(h ^ (tw >>> 0), 16777619) >>> 0;
    h = Math.imul(h ^ (th >>> 0), 16777619) >>> 0;
    h = Math.imul(h ^ (lin >>> 0), 16777619) >>> 0;
    for (let i = 0; i < 128; i++) {
      h = Math.imul(h ^ u32[i], 16777619) >>> 0;
    }
    return h || 1;
  }

  function ensureRTs(w, h, allowShrink) {
    const cw = Math.max(1, Math.min(maxTexDim, w));
    const ch = Math.max(1, Math.min(maxTexDim, h));
    const needW = Math.min(maxTexDim, Math.max(RT_QUANT, Math.ceil(cw / RT_QUANT) * RT_QUANT));
    const needH = Math.min(maxTexDim, Math.max(RT_QUANT, Math.ceil(ch / RT_QUANT) * RT_QUANT));
    const directMode = (gpuTier < 2) ? 1 : 0;
    const mustGrow = allocDirect !== directMode || !drsRT || cw > allocW || ch > allocH;
    const canShrink = allowShrink && drsRT && (allocW > needW + RT_QUANT || allocH > needH + RT_QUANT);
    if (!mustGrow && !canShrink) return;

    for (const r of [sceneRT, halfRT, quarterRT, drsRT, staticShRT]) {
      if (r) { gl.deleteFramebuffer(r.fbo); gl.deleteTexture(r.tex); }
    }
    sceneRT = null; halfRT = null; quarterRT = null; drsRT = null; staticShRT = null;
    staticShPending = 0; staticShHash = 0; staticShW = 0; staticShH = 0;
    if (sceneMsaaFbo) { gl.deleteFramebuffer(sceneMsaaFbo); sceneMsaaFbo = null; }
    if (sceneMsaaRb)  { gl.deleteRenderbuffer(sceneMsaaRb); sceneMsaaRb = null; }

    allocW = needW; allocH = needH; allocDirect = directMode;
    const useFloat = (!directMode && linearRt !== 0);
    if (directMode) {
      /* Tier 1 / Tier 0 renders directly to the swapchain backbuffer (zero 31.5 MB RGBA16F sceneRT
       * and zero full-screen present copy pass). Keep 1x1 dummy halfRT for u_blur binding. */
      halfRT = makeRT(1, 1, false);
      drsRT  = makeRT(allocW, allocH, false);
      return;
    }

    const ahw = Math.max(1, Math.floor(allocW / 2)), ahh = Math.max(1, Math.floor(allocH / 2));
    const aqw = Math.max(1, Math.floor(ahw / 2)),    aqh = Math.max(1, Math.floor(ahh / 2));
    sceneRT   = makeRT(allocW, allocH, useFloat);
    halfRT    = makeRT(ahw, ahh, useFloat);
    quarterRT = makeRT(aqw, aqh, useFloat);
    drsRT     = makeRT(allocW, allocH, useFloat);

    if (msaaSamples >= 4) {
      const rb = gl.createRenderbuffer();
      gl.bindRenderbuffer(gl.RENDERBUFFER, rb);
      gl.renderbufferStorageMultisample(gl.RENDERBUFFER, msaaSamples, linearRt ? gl.RGBA16F : gl.RGBA8, allocW, allocH);
      const mfbo = gl.createFramebuffer();
      gl.bindFramebuffer(gl.FRAMEBUFFER, mfbo);
      gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.RENDERBUFFER, rb);
      if (!msaaProbed) {
        msaaProbed = true;
        if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) !== gl.FRAMEBUFFER_COMPLETE) {
          msaaSamples = 0;
        }
      }
      if (msaaSamples >= 4) {
        gl.disable(gl.SCISSOR_TEST);
        gl.colorMask(true, true, true, true);
        gl.clearColor(0, 0, 0, 0);
        gl.clear(gl.COLOR_BUFFER_BIT);
        sceneMsaaFbo = mfbo;
        sceneMsaaRb  = rb;
      } else {
        gl.deleteFramebuffer(mfbo);
        gl.deleteRenderbuffer(rb);
      }
      gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    }
  }

  function resolveMsaa(w, h, rect = null, invalidate = false) {
    if (!sceneMsaaFbo) return;
    gl.bindFramebuffer(gl.READ_FRAMEBUFFER, sceneMsaaFbo);
    gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, sceneRT.fbo);
    if (rect && rect[2] > rect[0] && rect[3] > rect[1]) {
      const cx0 = Math.max(0, Math.min(w, Math.floor(rect[0])));
      const cy0 = Math.max(0, Math.min(h, Math.floor(rect[1])));
      const cx1 = Math.max(0, Math.min(w, Math.ceil(rect[2])));
      const cy1 = Math.max(0, Math.min(h, Math.ceil(rect[3])));
      if (cx1 > cx0 && cy1 > cy0) {
        const gy0 = h - cy1;
        const gy1 = h - cy0;
        gl.blitFramebuffer(cx0, gy0, cx1, gy1, cx0, gy0, cx1, gy1, gl.COLOR_BUFFER_BIT, gl.NEAREST);
      }
    } else {
      gl.blitFramebuffer(0, 0, w, h, 0, 0, w, h, gl.COLOR_BUFFER_BIT, gl.NEAREST);
    }
    if (invalidate && typeof gl.invalidateFramebuffer === "function") {
      gl.invalidateFramebuffer(gl.READ_FRAMEBUFFER, [gl.COLOR_ATTACHMENT0]);
    }
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
  }

  const GLSL_SHADER_VS = `#version 300 es
precision highp float;
uniform vec4 u_ubo[32];
uniform vec4 u_vp_extra;
uniform vec4 u_xform_mat;
uniform vec4 u_xform_t;
out vec2 v_uv;
out vec2 v_local_px;
out vec2 v_screen_px;
void main() {
  const vec2 corners[6] = vec2[6](
    vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(0.0, 1.0),
    vec2(0.0, 1.0), vec2(1.0, 0.0), vec2(1.0, 1.0)
  );
  vec2 c = corners[gl_VertexID];
  vec2 local_px = c * u_ubo[0].zw;
  vec2 world_px = u_ubo[0].xy + local_px;
  vec2 screen_px = vec2(
    u_xform_mat.x * world_px.x + u_xform_mat.y * world_px.y + u_xform_t.x,
    u_xform_mat.z * world_px.x + u_xform_mat.w * world_px.y + u_xform_t.y
  );
  vec2 vp = max(u_vp_extra.xy, vec2(1.0));
  vec2 ndc = vec2((screen_px.x / vp.x) * 2.0 - 1.0, 1.0 - (screen_px.y / vp.y) * 2.0);
  gl_Position = vec4(ndc, 0.0, 1.0);
  v_uv = c;
  v_local_px = local_px;
  v_screen_px = (u_xform_t.w > 0.5) ? world_px : screen_px;
}
`;
  function deleteGlShaderEntry(v) {
    if (!v || gl.isContextLost()) return;
    if (v.vs) { gl.deleteShader(v.vs); v.vs = null; }
    if (v.fs) { gl.deleteShader(v.fs); v.fs = null; }
    if (v.prog) { gl.deleteProgram(v.prog); v.prog = null; }
  }

  function finalizeGlShaderEntry(entry) {
    if (!entry || !entry.pending) return false;
    if (!parallelExt || !entry.prog) {
      deleteGlShaderEntry(entry);
      entry.pending = false;
      return false;
    }
    if (!gl.getProgramParameter(entry.prog, parallelExt.COMPLETION_STATUS_KHR)) {
      return false;
    }
    const linked = gl.getProgramParameter(entry.prog, gl.LINK_STATUS);
    if (!linked) {
      const vsLog = (entry.vs && !gl.getShaderParameter(entry.vs, gl.COMPILE_STATUS)) ? (gl.getShaderInfoLog(entry.vs) || "") : "";
      const fsLog = (entry.fs && !gl.getShaderParameter(entry.fs, gl.COMPILE_STATUS)) ? (gl.getShaderInfoLog(entry.fs) || "") : "";
      const pLog  = gl.getProgramInfoLog(entry.prog) || "";
      console.error("WebGL2 custom shader error:", vsLog || fsLog || pLog || "program link failed");
      deleteGlShaderEntry(entry);
      entry.pending = false;
      return false;
    }
    if (entry.vs) { gl.deleteShader(entry.vs); entry.vs = null; }
    if (entry.fs) { gl.deleteShader(entry.fs); entry.fs = null; }
    entry.uUbo = gl.getUniformLocation(entry.prog, "u_ubo");
    entry.uVp  = gl.getUniformLocation(entry.prog, "u_vp_extra");
    entry.uXm  = gl.getUniformLocation(entry.prog, "u_xform_mat");
    entry.uXt  = gl.getUniformLocation(entry.prog, "u_xform_t");
    entry.uLn  = gl.getUniformLocation(entry.prog, "u_linear_rt");
    entry.uImg  = gl.getUniformLocation(entry.prog, "u_image");
    entry.uImgB = gl.getUniformLocation(entry.prog, "u_image_b");
    entry.pending = false;
    return true;
  }

  function getGlShaderProg(shaderId, shaderCtx) {
    if (!shaderCtx || !shaderId) return null;
    const ver = shaderCtx.getVer(shaderId);
    if (!ver) return null;
    const cached = glShaderProgs.get(shaderId);
    if (cached && cached.ver === ver) {
      if (cached.pending) {
        finalizeGlShaderEntry(cached);
        if (cached.pending) return null;
      }
      return cached.prog ? cached : null;
    }
    if (glShaderProgs.size >= 64) {
      for (const [k, v] of glShaderProgs) {
        if (shaderCtx.getVer(k) === 0) {
          deleteGlShaderEntry(v);
          glShaderProgs.delete(k);
        }
      }
      if (glShaderProgs.size >= 64) {
        const oldest = glShaderProgs.keys().next().value;
        if (oldest !== undefined) {
          deleteGlShaderEntry(glShaderProgs.get(oldest));
          glShaderProgs.delete(oldest);
        }
      }
    }
    const fsSrc = shaderCtx.getGlsl(shaderId);
    if (!fsSrc) return null;
    if (cached) {
      deleteGlShaderEntry(cached);
      glShaderProgs.delete(shaderId);
    }
    if (parallelExt) {
      let vs = null, fs = null, prog = null;
      try {
        vs = gl.createShader(gl.VERTEX_SHADER);
        fs = gl.createShader(gl.FRAGMENT_SHADER);
        prog = gl.createProgram();
        if (!vs || !fs || !prog) throw new Error("WebGL2 shader/program creation failed");
        gl.shaderSource(vs, GLSL_SHADER_VS);
        gl.compileShader(vs);
        gl.shaderSource(fs, fsSrc);
        gl.compileShader(fs);
        gl.attachShader(prog, vs);
        gl.attachShader(prog, fs);
        gl.linkProgram(prog);
        glShaderProgs.set(shaderId, { ver, prog, pending: true, vs, fs });
        return null;
      } catch (err) {
        if (vs) gl.deleteShader(vs);
        if (fs) gl.deleteShader(fs);
        if (prog) gl.deleteProgram(prog);
        console.error("WebGL2 custom shader error:", err);
        glShaderProgs.set(shaderId, { ver, prog: null, pending: false });
        return null;
      }
    }
    try {
      const prog = link(GLSL_SHADER_VS, fsSrc);
      const entry = {
        ver,
        prog,
        pending: false,
        uUbo: gl.getUniformLocation(prog, "u_ubo"),
        uVp:  gl.getUniformLocation(prog, "u_vp_extra"),
        uXm:  gl.getUniformLocation(prog, "u_xform_mat"),
        uXt:  gl.getUniformLocation(prog, "u_xform_t"),
        uLn:  gl.getUniformLocation(prog, "u_linear_rt"),
        uImg:  gl.getUniformLocation(prog, "u_image"),
        uImgB: gl.getUniformLocation(prog, "u_image_b"),
      };
      glShaderProgs.set(shaderId, entry);
      return entry;
    } catch (err) {
      console.error("WebGL2 custom shader error:", err);
      glShaderProgs.set(shaderId, { ver, prog: null, pending: false });
      return null;
    }
  }

  function scaleBlurScissor(bx0, by0, bx1, by1, drawW, drawH, dstW, dstH) {
    if (!(bx1 > bx0 && by1 > by0)) return null;
    const sx = dstW / drawW, sy = dstH / drawH;
    const x0 = Math.max(0, Math.min(dstW - 1, Math.floor(bx0 * sx)));
    const y0 = Math.max(0, Math.min(dstH - 1, Math.floor(by0 * sy)));
    const x1 = Math.max(x0 + 1, Math.min(dstW, Math.ceil(bx1 * sx)));
    const y1 = Math.max(y0 + 1, Math.min(dstH, Math.ceil(by1 * sy)));
    return [x0, y0, x1 - x0, y1 - y0];
  }

  function runBlur(dstFbo, dstW, dstH, srcTex, srcAllocW, srcAllocH, uvMaxX, uvMaxY, offset, mode, scissor = null) {
    gl.bindFramebuffer(gl.FRAMEBUFFER, dstFbo);
    gl.viewport(0, 0, dstW, dstH);
    if (scissor) {
      gl.enable(gl.SCISSOR_TEST);
      // WebGL2 Y=0 is at the bottom; scissor is top-down [x0, y0, w, h]
      gl.scissor(scissor[0], dstH - (scissor[1] + scissor[3]), scissor[2], scissor[3]);
    } else {
      gl.disable(gl.SCISSOR_TEST);
    }
    gl.disable(gl.BLEND);
    gl.useProgram(blurProg);
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, srcTex);
    gl.uniform1i(uBlSrc, 0);
    gl.uniform2f(uBlTs, 1 / srcAllocW, 1 / srcAllocH);
    gl.uniform2f(uBlUm, uvMaxX, uvMaxY);
    gl.uniform1f(uBlOff, offset);
    gl.uniform1i(uBlMod, mode);
    gl.uniform1i(uBlLn, linearRt);
    gl.bindVertexArray(emptyVao);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    if (scissor) {
      gl.disable(gl.SCISSOR_TEST);
    }
  }

  function drainTimers() {
    if (!timerExt || gl.isContextLost() || !resourcesReady || timerPending.length === 0) return;
    const disjoint = gl.getParameter(timerExt.GPU_DISJOINT_EXT);
    while (timerPending.length > 0) {
      const q = timerPending[0];
      if (!gl.getQueryParameter(q, gl.QUERY_RESULT_AVAILABLE)) break;
      timerPending.shift();
      if (!disjoint) {
        const ns = gl.getQueryParameter(q, gl.QUERY_RESULT);
        if (ns > 0 && ns < 5e8) lastGpuMs = ns * 1e-6;
      }
      gl.deleteQuery(q);
    }
  }

  return {
    name: "WebGL2",
    get maxTexDim() { return maxTexDim; },
    detectedGpuTier,
    get hasGpuTimer() { return Boolean(timerExt); },
    consumeLastGpuMs() {
      drainTimers();
      const v = lastGpuMs;
      lastGpuMs = 0;
      return v;
    },
    isGpuBusy() {
      if (!timerExt || gl.isContextLost() || !resourcesReady) return false;
      drainTimers();
      return timerPending.length >= 2;
    },
    dropOldestSync() {
      if (timerPending.length > 0) {
        const q = timerPending.shift();
        if (q && !gl.isContextLost()) gl.deleteQuery(q);
      }
    },
    get gpuTier() { return gpuTier; },
    setGpuTier(t) {
      gpuTier = t;
      if (gpuTier < 2) {
        msaaSamples = 0;
        if (sceneMsaaFbo) { gl.deleteFramebuffer(sceneMsaaFbo); sceneMsaaFbo = null; }
        if (sceneMsaaRb)  { gl.deleteRenderbuffer(sceneMsaaRb); sceneMsaaRb = null; }
      }
      allocDirect = -1;
    },
    hasPendingShaders() {
      if (gl.isContextLost() || !resourcesReady) return false;
      let anyPending = false;
      let anyReady = false;
      for (const v of glShaderProgs.values()) {
        if (v && v.pending) {
          if (finalizeGlShaderEntry(v)) anyReady = true;
          if (v.pending) anyPending = true;
        }
      }
      if (anyReady && typeof helpers.onShaderReady === "function") {
        helpers.onShaderReady();
      }
      return anyPending || anyReady;
    },
    createImageRgba8(id, pixels, w, h, flags) {
      if (gl.isContextLost() || !resourcesReady) return;
      const prev = glImages.get(id);
      if (prev) { gl.deleteTexture(prev.tex); glImages.delete(id); }
      const tex = gl.createTexture();
      const wantMip = (flags & 1) !== 0 && (w > 1 || h > 1);
      const isNear  = (flags & 4) !== 0;
      const isRep   = (flags & 16) !== 0;
      const wrap    = isRep ? gl.REPEAT : gl.CLAMP_TO_EDGE;
      gl.bindTexture(gl.TEXTURE_2D, tex);
      gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, wrap);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, wrap);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, isNear ? gl.NEAREST : gl.LINEAR);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, wantMip
        ? (isNear ? gl.NEAREST_MIPMAP_NEAREST : gl.LINEAR_MIPMAP_LINEAR)
        : (isNear ? gl.NEAREST : gl.LINEAR));
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(pixels));
      if (wantMip) gl.generateMipmap(gl.TEXTURE_2D);
      glImages.set(id, { tex, w, h, flags, wantMip });
    },
    updateImageRgba8(id, pixels, w, h) {
      if (gl.isContextLost() || !resourcesReady) return;
      const cur = glImages.get(id);
      if (cur && cur.w === w && cur.h === h) {
        gl.bindTexture(gl.TEXTURE_2D, cur.tex);
        gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
        gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, w, h, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(pixels));
        if (cur.wantMip) gl.generateMipmap(gl.TEXTURE_2D);
      } else {
        this.createImageRgba8(id, pixels, w, h, cur ? cur.flags : 0);
      }
    },
    createImageExternal(id, source, w, h, flags) {
      if (gl.isContextLost() || !resourcesReady || !source) return;
      const prev = glImages.get(id);
      if (prev) { gl.deleteTexture(prev.tex); glImages.delete(id); }
      const tex = gl.createTexture();
      const wantMip = (flags & 1) !== 0 && (w > 1 || h > 1);
      const isNear  = (flags & 4) !== 0;
      const isRep   = (flags & 16) !== 0;
      const wrap    = isRep ? gl.REPEAT : gl.CLAMP_TO_EDGE;
      gl.bindTexture(gl.TEXTURE_2D, tex);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, wrap);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, wrap);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, isNear ? gl.NEAREST : gl.LINEAR);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, wantMip
        ? (isNear ? gl.NEAREST_MIPMAP_NEAREST : gl.LINEAR_MIPMAP_LINEAR)
        : (isNear ? gl.NEAREST : gl.LINEAR));
      try {
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE, source);
        if (wantMip) gl.generateMipmap(gl.TEXTURE_2D);
      } catch (err) {
        console.error("WebGL2 external image upload failed:", err);
      }
      glImages.set(id, { tex, w, h, flags, wantMip });
    },
    destroyImage(id) {
      const cur = glImages.get(id);
      if (cur) {
        if (!gl.isContextLost()) gl.deleteTexture(cur.tex);
        glImages.delete(id);
      }
    },
    render(atlas, w, h, scale, timeSec, clearRgba, mem, quadPtr, quadCount, vtxPtr, vtxCount, idxPtr, idxCount, opsPtr, opsCount, shaderCtx, allowShrink = false) {
      if (gl.isContextLost() || !resourcesReady || w < 1 || h < 1) return;
      const drawW = Math.max(1, Math.min(maxTexDim, w));
      const drawH = Math.max(1, Math.min(maxTexDim, h));
      ensureRTs(drawW, drawH, allowShrink);

      /* Non-blocking per-frame GPU timer query (0 ms async poll via EXT_disjoint_timer_query_webgl2):
       * measures real hardware GPU ms for Tier 2->1 auto-downgrade AND caps in-flight queue depth
       * to <= 2 frames (eliminating command-buffer scroll lag on high-Hz displays + weak iGPUs). */
      let activeTimerQ = null;
      if (timerExt && timerPending.length < 4) {
        activeTimerQ = gl.createQuery();
        if (activeTimerQ) gl.beginQuery(timerExt.TIME_ELAPSED_EXT, activeTimerQ);
      }

      if (atlas && atlas.dirty) {
        const { x0, y0, w: dw, h: dh, pixels } = atlas.getDirtySlice();
        gl.activeTexture(gl.TEXTURE1);
        gl.bindTexture(gl.TEXTURE_2D, atlasTex);
        gl.pixelStorei(gl.UNPACK_ALIGNMENT, 4);
        gl.texSubImage2D(gl.TEXTURE_2D, 0, x0, y0, dw, dh, gl.RGBA, gl.UNSIGNED_BYTE, pixels);
      }
      const safeQuads = Math.min(16384, quadCount);
      if (safeQuads > 0) {
        const src = new Float32Array(mem.buffer, quadPtr, safeQuads * 64);
        const rows = Math.ceil(safeQuads / 64);
        quadTexData.set(src, 0);
        gl.activeTexture(gl.TEXTURE0);
        gl.bindTexture(gl.TEXTURE_2D, quadTex);
        gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 1024, rows, gl.RGBA, gl.FLOAT, quadTexData.subarray(0, rows * 1024 * 4));
      }
      if (vtxCount > 0 && idxCount > 0) {
        gl.bindBuffer(gl.ARRAY_BUFFER, vecVbo);
        gl.bufferData(gl.ARRAY_BUFFER, new Uint8Array(mem.buffer, vtxPtr, vtxCount * 24), gl.STREAM_DRAW);
        gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, vecIbo);
        gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint8Array(mem.buffer, idxPtr, idxCount * 4), gl.STREAM_DRAW);
      }

      const directBackbuf = (allocDirect === 1);
      const effLinearRt = directBackbuf ? 0 : linearRt;
      const mainFbo = directBackbuf ? null : (sceneMsaaFbo || sceneRT.fbo);
      const hw = Math.max(1, Math.floor(drawW / 2)), hh = Math.max(1, Math.floor(drawH / 2));
      const qw = Math.max(1, Math.floor(hw / 2)),    qh = Math.max(1, Math.floor(hh / 2));
      const sceneUvX = sceneRT ? (drawW / sceneRT.w) : 1.0;
      const sceneUvY = sceneRT ? (drawH / sceneRT.h) : 1.0;
      const halfUvX  = halfRT ? (directBackbuf ? 1.0 : (hw / halfRT.w)) : 1.0;
      const halfUvY  = halfRT ? (directBackbuf ? 1.0 : (hh / halfRT.h)) : 1.0;
      const qtrUvX   = quarterRT ? (qw / quarterRT.w) : 1.0;
      const qtrUvY   = quarterRT ? (qh / quarterRT.h) : 1.0;

      gl.bindFramebuffer(gl.FRAMEBUFFER, mainFbo);
      gl.viewport(0, 0, drawW, drawH);
      gl.enable(gl.SCISSOR_TEST);
      gl.scissor(0, 0, drawW, drawH);
      gl.clearColor(
        effLinearRt ? srgbToLin(clearRgba[0]) : clearRgba[0],
        effLinearRt ? srgbToLin(clearRgba[1]) : clearRgba[1],
        effLinearRt ? srgbToLin(clearRgba[2]) : clearRgba[2],
        1.0
      );
      gl.clear(gl.COLOR_BUFFER_BIT);
      gl.disable(gl.SCISSOR_TEST);
      gl.enable(gl.BLEND);
      gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);

      const opView = new DataView(mem.buffer, opsPtr, opsCount * OP_BYTES);
      let glDrewSinceBlur = true;
      for (let i = 0; i < opsCount; i++) {
        const base = i * OP_BYTES;
        const kind   = opView.getUint32(base + 0, true);
        const first  = opView.getUint32(base + 4, true);
        const count  = opView.getUint32(base + 8, true);
        const blurPx = opView.getFloat32(base + 12, true);

        if (kind === 0 && count > 0 && first + count <= safeQuads) {
          gl.useProgram(sdfProg);
          gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, quadTex);
          gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_2D, atlasTex);
          gl.activeTexture(gl.TEXTURE2); gl.bindTexture(gl.TEXTURE_2D, halfRT.tex);
          gl.activeTexture(gl.TEXTURE3); gl.bindTexture(gl.TEXTURE_2D, whiteTex);
          gl.uniform2f(uSdfVp, drawW, drawH);
          gl.uniform2f(uSdfBm, halfUvX, halfUvY);
          gl.uniform1i(uSdfBq, first);
          gl.uniform1i(uSdfQt, 0);
          gl.uniform1i(uSdfAt, 1);
          gl.uniform1i(uSdfBl, 2);
          gl.uniform1i(uSdfIm, 3);
          gl.uniform1i(uSdfLn, effLinearRt);
          gl.bindVertexArray(emptyVao);
          gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, count);
          glDrewSinceBlur = true;
        } else if (kind === 4 && first < safeQuads) {
          const imgEnt = glImages.get(count);
          gl.useProgram(sdfProg);
          gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, quadTex);
          gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_2D, atlasTex);
          gl.activeTexture(gl.TEXTURE2); gl.bindTexture(gl.TEXTURE_2D, halfRT.tex);
          gl.activeTexture(gl.TEXTURE3); gl.bindTexture(gl.TEXTURE_2D, imgEnt ? imgEnt.tex : whiteTex);
          gl.uniform2f(uSdfVp, drawW, drawH);
          gl.uniform2f(uSdfBm, halfUvX, halfUvY);
          gl.uniform1i(uSdfBq, first);
          gl.uniform1i(uSdfQt, 0);
          gl.uniform1i(uSdfAt, 1);
          gl.uniform1i(uSdfBl, 2);
          gl.uniform1i(uSdfIm, 3);
          gl.uniform1i(uSdfLn, effLinearRt);
          gl.bindVertexArray(emptyVao);
          gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, 1);
          glDrewSinceBlur = true;
        } else if (kind === 1 && count > 0) {
          const pc = new Float32Array(mem.buffer, opsPtr + base + 16, 16);
          gl.useProgram(vecProg);
          gl.uniform4f(uVecVp, pc[0], pc[1], pc[2], pc[3]);
          gl.uniform4f(uVecCl, pc[4], pc[5], pc[6], pc[7]);
          gl.uniform4f(uVecXm, pc[8], pc[9], pc[10], pc[11]);
          gl.uniform4f(uVecXt, pc[12], pc[13], pc[14], pc[15]);
          gl.uniform1i(uVecLn, effLinearRt);
          gl.bindVertexArray(vecVao);
          gl.drawElements(gl.TRIANGLES, count, gl.UNSIGNED_INT, first * 4);
          glDrewSinceBlur = true;
        } else if (kind === 2 && !directBackbuf && gpuTier >= 2 && sceneRT && quarterRT) {
          if (!glDrewSinceBlur) continue;
          const bx0 = opView.getFloat32(base + 32, true);
          const by0 = opView.getFloat32(base + 36, true);
          const bx1 = opView.getFloat32(base + 40, true);
          const by1 = opView.getFloat32(base + 44, true);
          let resolveRect = null;
          if (bx1 > bx0 && by1 > by0) {
            const pad = Math.ceil(Math.max(0, blurPx) * 3 + 16);
            resolveRect = [bx0 - pad, by0 - pad, bx1 + pad, by1 + pad];
          }
          resolveMsaa(drawW, drawH, resolveRect);
          const scH = scaleBlurScissor(bx0, by0, bx1, by1, drawW, drawH, hw, hh);
          const scQ = scaleBlurScissor(bx0, by0, bx1, by1, drawW, drawH, qw, qh);
          const rad = Math.min(3.0, Math.max(0.75, blurPx / 10.0));
          runBlur(halfRT.fbo,    hw, hh, sceneRT.tex,   sceneRT.w,   sceneRT.h,   sceneUvX, sceneUvY, rad,        0, scH);
          runBlur(quarterRT.fbo, qw, qh, halfRT.tex,    halfRT.w,    halfRT.h,    halfUvX,  halfUvY,  rad * 1.15, 0, scQ);
          runBlur(halfRT.fbo,    hw, hh, quarterRT.tex, quarterRT.w, quarterRT.h, qtrUvX,   qtrUvY,   rad * 1.25, 1, scH);
          gl.bindFramebuffer(gl.FRAMEBUFFER, mainFbo);
          gl.viewport(0, 0, drawW, drawH);
          gl.enable(gl.BLEND);
          gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
          glDrewSinceBlur = false;
        } else if (kind === 3 && count > 0 && shaderCtx && shaderCtx.uboPtr && first < shaderCtx.uboCount) {
          const sp = getGlShaderProg(count, shaderCtx);
          if (sp) {
            const pc = new Float32Array(mem.buffer, opsPtr + base + 16, 16);
            const shImgId   = opView.getUint32(base + 32, true);
            const shImgBId  = opView.getUint32(base + 36, true);
            const shImgEnt  = shImgId  ? glImages.get(shImgId)  : null;
            const shImgBEnt = shImgBId ? glImages.get(shImgBId) : null;
            const uboByteOff = shaderCtx.uboPtr + first * 512;
            const ubo = new Float32Array(mem.buffer, uboByteOff, 128);
            const isDrs = blurPx > 0.5 && drsRT;
            const tw = isDrs ? Math.max(1, Math.min(drawW, Math.round(pc[0]))) : drawW;
            const th = isDrs ? Math.max(1, Math.min(drawH, Math.round(pc[1]))) : drawH;
            const idXform = (pc[8] === 1 && pc[9] === 0 && pc[10] === 0 && pc[11] === 1 && pc[12] === 0 && pc[13] === 0);
            const rx0 = Math.max(ubo[0], ubo[4]);
            const ry0 = Math.max(ubo[1], ubo[5]);
            const rx1 = Math.min(ubo[0] + ubo[2], ubo[6]);
            const ry1 = Math.min(ubo[1] + ubo[3], ubo[7]);
            if (idXform && (rx1 <= rx0 || ry1 <= ry0)) {
              continue;
            }

            /* Transparent static SHADER_CANVAS output cache: large paused shaders whose 512-byte
             * UBO is bit-identical across frames render once into staticShRT and blit thereafter. */
            const canStaticCache = idXform && shImgId === 0 && shImgBId === 0 &&
              (rx1 - rx0) >= tw * 0.5 && (ry1 - ry0) >= th * 0.5 && (rx1 - rx0) * (ry1 - ry0) >= 65536;
            let staticHash = 0;
            if (canStaticCache) {
              const uboU32 = new Uint32Array(mem.buffer, uboByteOff, 128);
              staticHash = hashShaderUbo32(uboU32, count, sp.ver, tw, th, effLinearRt);
              if (staticHash === staticShHash && staticShRT) {
                gl.useProgram(blurProg);
                gl.activeTexture(gl.TEXTURE0);
                gl.bindTexture(gl.TEXTURE_2D, staticShRT.tex);
                gl.uniform1i(uBlSrc, 0);
                gl.uniform2f(uBlTs, 1 / staticShRT.w, 1 / staticShRT.h);
                gl.uniform2f(uBlUm, staticShW / staticShRT.w, staticShH / staticShRT.h);
                gl.uniform1f(uBlOff, 0.0);
                gl.uniform1i(uBlMod, 3);
                gl.uniform1i(uBlLn, effLinearRt);
                gl.bindVertexArray(emptyVao);
                gl.drawArrays(gl.TRIANGLES, 0, 3);
                glDrewSinceBlur = true;
                continue;
              }
            }

            const fillStatic = canStaticCache && staticHash === staticShPending;
            if (canStaticCache) staticShPending = staticHash;

            if (fillStatic) {
              if (!staticShRT || staticShRT.w !== allocW || staticShRT.h !== allocH) {
                if (staticShRT) { gl.deleteFramebuffer(staticShRT.fbo); gl.deleteTexture(staticShRT.tex); }
                staticShRT = makeRT(allocW, allocH, !directBackbuf && linearRt !== 0);
              }
              gl.bindFramebuffer(gl.FRAMEBUFFER, staticShRT.fbo);
              gl.viewport(0, 0, tw, th);
              gl.enable(gl.SCISSOR_TEST);
              gl.scissor(0, 0, tw, th);
              gl.clearColor(0.0, 0.0, 0.0, 0.0);
              gl.clear(gl.COLOR_BUFFER_BIT);
              gl.disable(gl.SCISSOR_TEST);
              gl.enable(gl.BLEND);
              gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
              gl.useProgram(sp.prog);
              if (sp.uUbo !== null) gl.uniform4fv(sp.uUbo, ubo);
              if (sp.uVp  !== null) gl.uniform4f(sp.uVp, pc[0], pc[1], pc[2], pc[3]);
              if (sp.uXm  !== null) gl.uniform4f(sp.uXm, pc[8], pc[9], pc[10], pc[11]);
              if (sp.uXt  !== null) gl.uniform4f(sp.uXt, pc[12], pc[13], pc[14], pc[15]);
              if (sp.uLn  !== null) gl.uniform1i(sp.uLn, effLinearRt);
              if (sp.uImg !== null) {
                gl.activeTexture(gl.TEXTURE0);
                gl.bindTexture(gl.TEXTURE_2D, whiteTex);
                gl.uniform1i(sp.uImg, 0);
              }
              if (sp.uImgB !== null) {
                gl.activeTexture(gl.TEXTURE1);
                gl.bindTexture(gl.TEXTURE_2D, whiteTex);
                gl.uniform1i(sp.uImgB, 1);
                gl.activeTexture(gl.TEXTURE0);
              }
              gl.bindVertexArray(emptyVao);
              gl.drawArrays(gl.TRIANGLES, 0, 6);
              staticShHash = staticHash;
              staticShW = tw;
              staticShH = th;

              gl.bindFramebuffer(gl.FRAMEBUFFER, mainFbo);
              gl.viewport(0, 0, drawW, drawH);
              gl.enable(gl.BLEND);
              gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
              gl.useProgram(blurProg);
              gl.activeTexture(gl.TEXTURE0);
              gl.bindTexture(gl.TEXTURE_2D, staticShRT.tex);
              gl.uniform1i(uBlSrc, 0);
              gl.uniform2f(uBlTs, 1 / staticShRT.w, 1 / staticShRT.h);
              gl.uniform2f(uBlUm, tw / staticShRT.w, th / staticShRT.h);
              gl.uniform1f(uBlOff, 0.0);
              gl.uniform1i(uBlMod, 3);
              gl.uniform1i(uBlLn, effLinearRt);
              gl.bindVertexArray(emptyVao);
              gl.drawArrays(gl.TRIANGLES, 0, 3);
            } else if (isDrs) {
              const drsW = tw, drsH = th;
              const dSx0 = idXform ? Math.max(0, Math.floor(rx0) - 2) : 0;
              const dSy0 = idXform ? Math.max(0, Math.floor(ry0) - 2) : 0;
              const dSx1 = idXform ? Math.min(drsW, Math.ceil(rx1) + 2) : drsW;
              const dSy1 = idXform ? Math.min(drsH, Math.ceil(ry1) + 2) : drsH;
              gl.bindFramebuffer(gl.FRAMEBUFFER, drsRT.fbo);
              gl.viewport(0, 0, drsW, drsH);
              gl.enable(gl.SCISSOR_TEST);
              gl.scissor(dSx0, drsH - dSy1, Math.max(1, dSx1 - dSx0), Math.max(1, dSy1 - dSy0));
              gl.clearColor(0.0, 0.0, 0.0, 0.0);
              gl.clear(gl.COLOR_BUFFER_BIT);
              gl.enable(gl.BLEND);
              gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
              gl.useProgram(sp.prog);
              if (sp.uUbo !== null) gl.uniform4fv(sp.uUbo, ubo);
              if (sp.uVp  !== null) gl.uniform4f(sp.uVp, pc[0], pc[1], pc[2], pc[3]);
              if (sp.uXm  !== null) gl.uniform4f(sp.uXm, pc[8], pc[9], pc[10], pc[11]);
              if (sp.uXt  !== null) gl.uniform4f(sp.uXt, pc[12], pc[13], pc[14], pc[15]);
              if (sp.uLn  !== null) gl.uniform1i(sp.uLn, effLinearRt);
              if (sp.uImg !== null) {
                gl.activeTexture(gl.TEXTURE0);
                gl.bindTexture(gl.TEXTURE_2D, shImgEnt ? shImgEnt.tex : whiteTex);
                gl.uniform1i(sp.uImg, 0);
              }
              if (sp.uImgB !== null) {
                gl.activeTexture(gl.TEXTURE1);
                gl.bindTexture(gl.TEXTURE_2D, shImgBEnt ? shImgBEnt.tex : whiteTex);
                gl.uniform1i(sp.uImgB, 1);
                gl.activeTexture(gl.TEXTURE0);
              }
              gl.bindVertexArray(emptyVao);
              gl.drawArrays(gl.TRIANGLES, 0, 6);
              gl.disable(gl.SCISSOR_TEST);

              gl.bindFramebuffer(gl.FRAMEBUFFER, mainFbo);
              gl.viewport(0, 0, drawW, drawH);
              if (idXform) {
                const uSx0 = Math.max(0, Math.floor(rx0 * drawW / drsW) - 2);
                const uSy0 = Math.max(0, Math.floor(ry0 * drawH / drsH) - 2);
                const uSx1 = Math.min(drawW, Math.ceil(rx1 * drawW / drsW) + 2);
                const uSy1 = Math.min(drawH, Math.ceil(ry1 * drawH / drsH) + 2);
                gl.enable(gl.SCISSOR_TEST);
                gl.scissor(uSx0, drawH - uSy1, Math.max(1, uSx1 - uSx0), Math.max(1, uSy1 - uSy0));
              }
              gl.enable(gl.BLEND);
              gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
              gl.useProgram(blurProg);
              gl.activeTexture(gl.TEXTURE0);
              gl.bindTexture(gl.TEXTURE_2D, drsRT.tex);
              gl.uniform1i(uBlSrc, 0);
              gl.uniform2f(uBlTs, 1 / drsRT.w, 1 / drsRT.h);
              gl.uniform2f(uBlUm, drsW / drsRT.w, drsH / drsRT.h);
              gl.uniform1f(uBlOff, 0.0);
              gl.uniform1i(uBlMod, 3);
              gl.uniform1i(uBlLn, effLinearRt);
              gl.bindVertexArray(emptyVao);
              gl.drawArrays(gl.TRIANGLES, 0, 3);
              if (idXform) gl.disable(gl.SCISSOR_TEST);
            } else {
              gl.useProgram(sp.prog);
              if (sp.uUbo !== null) gl.uniform4fv(sp.uUbo, ubo);
              if (sp.uVp  !== null) gl.uniform4f(sp.uVp, pc[0], pc[1], pc[2], pc[3]);
              if (sp.uXm  !== null) gl.uniform4f(sp.uXm, pc[8], pc[9], pc[10], pc[11]);
              if (sp.uXt  !== null) gl.uniform4f(sp.uXt, pc[12], pc[13], pc[14], pc[15]);
              if (sp.uLn  !== null) gl.uniform1i(sp.uLn, effLinearRt);
              if (sp.uImg !== null) {
                gl.activeTexture(gl.TEXTURE0);
                gl.bindTexture(gl.TEXTURE_2D, shImgEnt ? shImgEnt.tex : whiteTex);
                gl.uniform1i(sp.uImg, 0);
              }
              if (sp.uImgB !== null) {
                gl.activeTexture(gl.TEXTURE1);
                gl.bindTexture(gl.TEXTURE_2D, shImgBEnt ? shImgBEnt.tex : whiteTex);
                gl.uniform1i(sp.uImgB, 1);
                gl.activeTexture(gl.TEXTURE0);
              }
              gl.bindVertexArray(emptyVao);
              gl.drawArrays(gl.TRIANGLES, 0, 6);
            }
            glDrewSinceBlur = true;
          }
        }
      }

      // Final Present pass -> canvas backbuffer (skipped at Tier 1/0 where scene drew directly)
      if (!directBackbuf) {
        resolveMsaa(drawW, drawH, null, true);
        runBlur(null, drawW, drawH, sceneRT.tex, sceneRT.w, sceneRT.h, sceneUvX, sceneUvY, 1.0, 2);
      }
      if (activeTimerQ) {
        gl.endQuery(timerExt.TIME_ELAPSED_EXT);
        timerPending.push(activeTimerQ);
      }
    },
  };
}
