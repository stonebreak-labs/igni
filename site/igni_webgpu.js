// Igni — Lazy WebGPU Renderer Module (WGSL Primary, Linear RGBA16F + Kawase Blur)
// Dynamically imported by site/igni_host.js ONLY when WebGPU is available and not disabled.
// 100% generic across every Igni app; zero app-specific logic.

export async function createWebGPURenderer(canvas, baseUrl, skipProbe = false, gpuTierOverride = null, helpers = {}) {
  const ATLAS_W = helpers.ATLAS_W || 2048;
  const ATLAS_H = helpers.ATLAS_H || 2048;
  const QUAD_BYTES = helpers.QUAD_BYTES || 256;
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

  if (!("gpu" in navigator)) return null;
  let adapter = null;
  try { adapter = await navigator.gpu.requestAdapter(); } catch { return null; }
  if (!adapter) return null;
  // Start WGSL shader fetches immediately in parallel with requestDevice() + swapchain probe
  const wgslPromise = Promise.all([
    fetchText(`${baseUrl}/webgpu/ui_sdf.wgsl`),
    fetchText(`${baseUrl}/webgpu/ui_vector.wgsl`),
    fetchText(`${baseUrl}/webgpu/ui_blur.wgsl`),
  ]);
  wgslPromise.catch(() => {});
  const adapterInfo = adapter.info || {};
  const isFallbackAdapter = Boolean(
    adapterInfo.isFallbackAdapter ||
    adapter.isFallbackAdapter ||
    isSoftwareRendererStr(adapterInfo.description) ||
    isSoftwareRendererStr(adapterInfo.architecture) ||
    isSoftwareRendererStr(adapterInfo.vendor)
  );
  const detectedGpuTier = isFallbackAdapter ? 0 : 2;
  let gpuTier = (gpuTierOverride !== null) ? gpuTierOverride : detectedGpuTier;
  let sceneSampleCount = (gpuTier >= 2) ? 4 : 1;
  let device = null;
  try { device = await adapter.requestDevice(); } catch { return null; }
  const swapFormat = navigator.gpu.getPreferredCanvasFormat();
  const failWebGpu = (pCtx) => {
    try { if (pCtx) pCtx.unconfigure(); } catch {}
    try { device.destroy(); } catch {}
    return null;
  };

  // Probe swapchain backing & actual pixel presentation on a throwaway canvas first
  // so main canvas stays clean for deterministic WebGL2 fallback if WebGPU fails or presents black.
  if (!skipProbe) {
    const probe = document.createElement("canvas");
    probe.width = 16; probe.height = 16;
    const probeCtx = probe.getContext("webgpu");
    if (!probeCtx) return failWebGpu(null);
    const safePopScope = async () => {
      try { return await device.popErrorScope(); } catch { return new Error("webgpu device lost"); }
    };
    try {
      device.pushErrorScope("validation");
      probeCtx.configure({ device, format: swapFormat, alphaMode: "premultiplied" });
      const pt = probeCtx.getCurrentTexture();
      if (!pt || pt.width === 0) { await safePopScope(); return failWebGpu(probeCtx); }
      const penc = device.createCommandEncoder();
      const pp = penc.beginRenderPass({
        colorAttachments: [{
          view: pt.createView(),
          loadOp: "clear",
          storeOp: "store",
          clearValue: { r: 0.0, g: 1.0, b: 0.0, a: 1.0 },
        }],
      });
      pp.end();
      device.queue.submit([penc.finish()]);
      await device.queue.onSubmittedWorkDone();
    } catch {
      await safePopScope();
      return failWebGpu(probeCtx);
    }
    const probeErr = await safePopScope();
    if (probeErr) return failWebGpu(probeCtx);

    try {
      const readback = document.createElement("canvas");
      readback.width = 4; readback.height = 4;
      const rctx = readback.getContext("2d", { willReadFrequently: true });
      if (!rctx) return failWebGpu(probeCtx);
      rctx.clearRect(0, 0, 4, 4);
      rctx.drawImage(probe, 0, 0, 4, 4);
      const px = rctx.getImageData(2, 2, 1, 1).data;
      if (!(px[1] > 128 && px[3] > 128)) return failWebGpu(probeCtx);
    } catch {
      return failWebGpu(probeCtx);
    }
    try { probeCtx.unconfigure(); } catch {}
  }

  let deviceLost = false;
  device.addEventListener("uncapturederror", (ev) => {
    console.error("WebGPU uncaptured error:", ev && ev.error ? ev.error.message : ev);
  });
  device.lost.then(() => { deviceLost = true; }).catch(() => { deviceLost = true; });

  const ctx = canvas.getContext("webgpu");
  if (!ctx) return failWebGpu(null);
  ctx.configure({ device, format: swapFormat, alphaMode: "premultiplied" });

  const [sdfSrc, vecSrc, blurSrc] = await wgslPromise;

  const sdfMod  = device.createShaderModule({ code: sdfSrc });
  const vecMod  = device.createShaderModule({ code: vecSrc });
  const blurMod = device.createShaderModule({ code: blurSrc });

  const shaderMods = [["ui_sdf.wgsl", sdfMod], ["ui_vector.wgsl", vecMod], ["ui_blur.wgsl", blurMod]];
  const compInfos = await Promise.all(shaderMods.map(([, mod]) => mod.getCompilationInfo ? mod.getCompilationInfo() : null));
  for (let i = 0; i < shaderMods.length; i++) {
    const info = compInfos[i];
    if (!info) continue;
    const errs = info.messages.filter(m => m.type === "error");
    if (errs.length > 0) {
      console.error(`WGSL compile error in ${shaderMods[i][0]}:`, errs.map(e => `${e.lineNum}:${e.linePos} ${e.message}`).join("\n"));
      return failWebGpu(ctx);
    }
  }

  const premulBlend = {
    color: { srcFactor: "one", dstFactor: "one-minus-src-alpha", operation: "add" },
    alpha: { srcFactor: "one", dstFactor: "one-minus-src-alpha", operation: "add" },
  };
  const sceneFormat = "rgba16float";

  const blurBGL = device.createBindGroupLayout({
    entries: [
      { binding: 0, visibility: GPUShaderStage.FRAGMENT, buffer: { type: "uniform" } },
      { binding: 1, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: "float" } },
      { binding: 2, visibility: GPUShaderStage.FRAGMENT, sampler: { type: "filtering" } },
    ],
  });
  const blurPL = device.createPipelineLayout({ bindGroupLayouts: [blurBGL] });

  const sdfBGL0 = device.createBindGroupLayout({
    entries: [
      { binding: 0, visibility: GPUShaderStage.VERTEX | GPUShaderStage.FRAGMENT, buffer: { type: "uniform" } },
      { binding: 1, visibility: GPUShaderStage.VERTEX | GPUShaderStage.FRAGMENT, buffer: { type: "read-only-storage" } },
      { binding: 2, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: "float" } },
      { binding: 3, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: "float" } },
      { binding: 4, visibility: GPUShaderStage.FRAGMENT, sampler: { type: "filtering" } },
    ],
  });
  const sdfBGL1 = device.createBindGroupLayout({
    entries: [
      { binding: 0, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: "float" } },
      { binding: 1, visibility: GPUShaderStage.FRAGMENT, sampler: { type: "filtering" } },
    ],
  });
  const sdfPL = device.createPipelineLayout({ bindGroupLayouts: [sdfBGL0, sdfBGL1] });

  let sdfPipe = null;
  let vecPipe = null;
  let drsBlitPipe = null;
  const vecBGCache = new Array(512).fill(null);

  function buildScenePipelines(samples) {
    sceneSampleCount = samples;
    sdfPipe = device.createRenderPipeline({
      layout: sdfPL,
      vertex: { module: sdfMod, entryPoint: "vs_main" },
      fragment: { module: sdfMod, entryPoint: "fs_main", targets: [{ format: sceneFormat, blend: premulBlend }] },
      primitive: { topology: "triangle-list" },
      multisample: { count: sceneSampleCount },
    });

    vecPipe = device.createRenderPipeline({
      layout: "auto",
      vertex: {
        module: vecMod,
        entryPoint: "vs_main",
        buffers: [{
          arrayStride: 24,
          attributes: [
            { shaderLocation: 0, offset: 0, format: "float32x2" },
            { shaderLocation: 1, offset: 8, format: "float32x4" },
          ],
        }],
      },
      fragment: { module: vecMod, entryPoint: "fs_main", targets: [{ format: sceneFormat, blend: premulBlend }] },
      primitive: { topology: "triangle-list" },
      multisample: { count: sceneSampleCount },
    });

    drsBlitPipe = device.createRenderPipeline({
      layout: blurPL,
      vertex: { module: blurMod, entryPoint: "vs_main" },
      fragment: { module: blurMod, entryPoint: "fs_main", targets: [{ format: sceneFormat, blend: premulBlend }] },
      primitive: { topology: "triangle-list" },
      multisample: { count: sceneSampleCount },
    });
    vecBGCache.fill(null);
  }

  buildScenePipelines(sceneSampleCount);

  const blurPipe = device.createRenderPipeline({
    layout: blurPL,
    vertex: { module: blurMod, entryPoint: "vs_main" },
    fragment: { module: blurMod, entryPoint: "fs_main", targets: [{ format: sceneFormat }] },
    primitive: { topology: "triangle-list" },
  });

  const presentPipe = device.createRenderPipeline({
    layout: blurPL,
    vertex: { module: blurMod, entryPoint: "vs_main" },
    fragment: { module: blurMod, entryPoint: "fs_main", targets: [{ format: swapFormat }] },
    primitive: { topology: "triangle-list" },
  });

  const sdfUniBuf  = device.createBuffer({ size: 32, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
  const quadBuf    = device.createBuffer({ size: 16384 * QUAD_BYTES, usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST });
  const vecVtxBuf  = device.createBuffer({ size: 65536 * 24, usage: GPUBufferUsage.VERTEX | GPUBufferUsage.COPY_DST });
  const vecIdxBuf  = device.createBuffer({ size: 196608 * 4, usage: GPUBufferUsage.INDEX | GPUBufferUsage.COPY_DST });
  const vecUniPool = device.createBuffer({ size: 512 * 256, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
  const blurUniPool = device.createBuffer({ size: 128 * 256, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
  const shaderUboPool = device.createBuffer({ size: 128 * 512, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
  const shaderPcPool  = device.createBuffer({ size: 128 * 256, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });

  const shaderBGL = device.createBindGroupLayout({
    entries: [
      { binding: 0, visibility: GPUShaderStage.VERTEX | GPUShaderStage.FRAGMENT, buffer: { type: "uniform" } },
      { binding: 1, visibility: GPUShaderStage.VERTEX | GPUShaderStage.FRAGMENT, buffer: { type: "uniform" } },
      { binding: 2, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: "float" } },
      { binding: 3, visibility: GPUShaderStage.FRAGMENT, sampler: { type: "filtering" } },
      { binding: 4, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: "float" } },
      { binding: 5, visibility: GPUShaderStage.FRAGMENT, sampler: { type: "filtering" } },
    ],
  });
  const shaderPL = device.createPipelineLayout({ bindGroupLayouts: [shaderBGL] });
  const WGSL_SHADER_VS = `
struct IgShaderUbo {
  u_rect_px:      vec4<f32>,
  u_clip_rect:    vec4<f32>,
  u_clip_radii:   vec4<f32>,
  u_radii:        vec4<f32>,
  u_time_dpi:     vec4<f32>,
  u_flags:        vec4<f32>,
  u_theme_bg:     vec4<f32>,
  u_theme_accent: vec4<f32>,
  u_params:       array<vec4<f32>, 24>,
};
struct IgShaderPC {
  viewport_extra: vec4<f32>,
  xform_mat:      vec4<f32>,
  xform_t:        vec4<f32>,
};
@group(0) @binding(0) var<uniform> ubo: IgShaderUbo;
@group(0) @binding(1) var<uniform> pc:  IgShaderPC;

struct IgShaderOut {
  @builtin(position) pos: vec4<f32>,
  @location(0) v_uv:        vec2<f32>,
  @location(1) v_local_px:  vec2<f32>,
  @location(2) v_screen_px: vec2<f32>,
};

@vertex fn vs_main(@builtin(vertex_index) vi: u32) -> IgShaderOut {
  var corners = array<vec2<f32>, 6>(
    vec2<f32>(0.0, 0.0), vec2<f32>(1.0, 0.0), vec2<f32>(0.0, 1.0),
    vec2<f32>(0.0, 1.0), vec2<f32>(1.0, 0.0), vec2<f32>(1.0, 1.0)
  );
  let c = corners[vi];
  let local_px = c * ubo.u_rect_px.zw;
  let world_px = ubo.u_rect_px.xy + local_px;
  let screen_px = vec2<f32>(
    pc.xform_mat.x * world_px.x + pc.xform_mat.y * world_px.y + pc.xform_t.x,
    pc.xform_mat.z * world_px.x + pc.xform_mat.w * world_px.y + pc.xform_t.y
  );
  let vp = max(pc.viewport_extra.xy, vec2<f32>(1.0));
  let ndc = vec2<f32>((screen_px.x / vp.x) * 2.0 - 1.0, 1.0 - (screen_px.y / vp.y) * 2.0);
  var out: IgShaderOut;
  out.pos = vec4<f32>(ndc, 0.0, 1.0);
  out.v_uv = c;
  out.v_local_px = local_px;
  out.v_screen_px = select(screen_px, world_px, pc.xform_t.w > 0.5);
  return out;
}
`;
  const shaderPipes = new Map();
  let allowAsyncPipeline = typeof device.createRenderPipelineAsync === "function";
  function createCustomPipeSync(shaderId, ver, entry, desc, forDrs1x) {
    let pushedScope = false;
    try {
      if (typeof device.pushErrorScope === "function") {
        device.pushErrorScope("validation");
        pushedScope = true;
      }
      const pipe = device.createRenderPipeline(desc);
      if (pushedScope) {
        pushedScope = false;
        device.popErrorScope().then((gpuErr) => {
          if (gpuErr) {
            console.error("WebGPU custom shader validation error:", gpuErr.message || gpuErr);
            const cur = shaderPipes.get(shaderId);
            if (cur && cur.ver === ver) {
              cur.mod = null;
              cur.pipe = null;
              cur.pipe1x = null;
              cur.pending = false;
              cur.pending1x = false;
              cur.failed = true;
            }
          }
        }).catch(() => {});
      }
      if (forDrs1x) entry.pipe1x = pipe;
      else entry.pipe = pipe;
      return pipe;
    } catch (err) {
      if (pushedScope) {
        device.popErrorScope().catch(() => {});
      }
      console.error("WebGPU custom shader error:", err);
      entry.mod = null;
      entry.pipe = null;
      entry.pipe1x = null;
      entry.pending = false;
      entry.pending1x = false;
      entry.failed = true;
      return null;
    }
  }
  function getShaderPipe(shaderId, shaderCtx, forDrs1x = false) {
    if (!shaderCtx || !shaderId || deviceLost) return null;
    const ver = shaderCtx.getVer(shaderId);
    if (!ver) return null;
    const cached = shaderPipes.get(shaderId);
    if (cached && cached.ver === ver) {
      if (cached.failed) return null;
      const existing = forDrs1x ? cached.pipe1x : cached.pipe;
      if (existing) return existing;
      if (forDrs1x ? cached.pending1x : cached.pending) return null;
    }
    if ((!cached || cached.ver !== ver) && shaderPipes.size >= 64) {
      for (const [k] of shaderPipes) {
        if (shaderCtx.getVer(k) === 0) shaderPipes.delete(k);
      }
      if (shaderPipes.size >= 64) {
        const oldest = shaderPipes.keys().next().value;
        if (oldest !== undefined) shaderPipes.delete(oldest);
      }
    }
    let mod = (cached && cached.ver === ver && cached.mod) ? cached.mod : null;
    if (!mod) {
      const src = shaderCtx.getWgsl(shaderId);
      if (!src) return null;
      let pushedModScope = false;
      try {
        if (typeof device.pushErrorScope === "function") {
          device.pushErrorScope("validation");
          pushedModScope = true;
        }
        mod = device.createShaderModule({ code: WGSL_SHADER_VS + "\n" + src });
        if (pushedModScope) {
          pushedModScope = false;
          device.popErrorScope().then((gpuErr) => {
            if (gpuErr) {
              console.error("WebGPU custom shader validation error:", gpuErr.message || gpuErr);
              const cur = shaderPipes.get(shaderId);
              if (cur && cur.ver === ver) {
                cur.mod = null;
                cur.pipe = null;
                cur.pipe1x = null;
                cur.pending = false;
                cur.pending1x = false;
                cur.failed = true;
              }
            }
          }).catch(() => {});
        }
      } catch (err) {
        if (pushedModScope) device.popErrorScope().catch(() => {});
        console.error("WebGPU custom shader error:", err);
        shaderPipes.set(shaderId, { ver, mod: null, pipe: null, pipe1x: null, pending: false, pending1x: false, failed: true });
        return null;
      }
    }

    const targetSamples = forDrs1x ? 1 : sceneSampleCount;
    const desc = {
      layout: shaderPL,
      vertex: { module: mod, entryPoint: "vs_main" },
      fragment: { module: mod, entryPoint: "fs_main", targets: [{ format: sceneFormat, blend: premulBlend }] },
      primitive: { topology: "triangle-list" },
      multisample: { count: targetSamples },
    };
    const entry = (cached && cached.ver === ver)
      ? cached
      : { ver, mod, pipe: null, pipe1x: null, pending: false, pending1x: false, failed: false };
    entry.mod = mod;
    shaderPipes.set(shaderId, entry);

    if (allowAsyncPipeline) {
      if (forDrs1x) entry.pending1x = true;
      else entry.pending = true;
      try {
        device.createRenderPipelineAsync(desc).then((pipe) => {
          if (deviceLost || entry.failed || shaderPipes.get(shaderId) !== entry || entry.ver !== ver || (!forDrs1x && targetSamples !== sceneSampleCount)) {
            return;
          }
          if (forDrs1x) {
            entry.pipe1x = pipe;
            entry.pending1x = false;
          } else {
            entry.pipe = pipe;
            entry.pending = false;
          }
          if (typeof helpers.onShaderReady === "function") {
            helpers.onShaderReady();
          }
        }, (err) => {
          if (deviceLost) return;
          const isInternalAsyncErr = Boolean(
            err && (err.reason === "internal" || /Instance reference no longer exists/i.test(String(err.message || err)))
          );
          if (isInternalAsyncErr) {
            allowAsyncPipeline = false;
            if (shaderPipes.get(shaderId) === entry && entry.ver === ver && !entry.failed && (forDrs1x || targetSamples === sceneSampleCount)) {
              if (forDrs1x) entry.pending1x = false;
              else entry.pending = false;
              const fallbackPipe = createCustomPipeSync(shaderId, ver, entry, desc, forDrs1x);
              if (fallbackPipe && typeof helpers.onShaderReady === "function") {
                helpers.onShaderReady();
              }
            }
            return;
          }
          console.error("WebGPU custom shader error:", err);
          if (shaderPipes.get(shaderId) === entry && entry.ver === ver) {
            if (forDrs1x) entry.pending1x = false;
            else entry.pending = false;
            entry.failed = true;
          }
        });
      } catch (err) {
        console.error("WebGPU custom shader error:", err);
        if (forDrs1x) entry.pending1x = false;
        else entry.pending = false;
        entry.failed = true;
      }
      return null;
    }

    return createCustomPipeSync(shaderId, ver, entry, desc, forDrs1x);
  }

  const atlasTex = device.createTexture({
    size: [ATLAS_W, ATLAS_H, 1],
    format: "rgba8unorm",
    usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST | GPUTextureUsage.RENDER_ATTACHMENT,
  });
  const atlasView = atlasTex.createView();
  const sampler = device.createSampler({ magFilter: "linear", minFilter: "linear" });

  // 1x1 white fallback texture + cached image samplers + GPU mipmap blit pipelines
  const whiteTex = device.createTexture({
    size: [1, 1, 1],
    format: "rgba8unorm",
    usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST,
  });
  device.queue.writeTexture({ texture: whiteTex }, new Uint8Array([255, 255, 255, 255]), { bytesPerRow: 4, rowsPerImage: 1 }, [1, 1, 1]);
  const whiteView = whiteTex.createView();
  const whiteImgBG = device.createBindGroup({
    layout: sdfBGL1,
    entries: [
      { binding: 0, resource: whiteView },
      { binding: 1, resource: sampler },
    ],
  });

  const imgSamplers = [
    device.createSampler({ magFilter: "linear",  minFilter: "linear",  mipmapFilter: "linear",  addressModeU: "clamp-to-edge", addressModeV: "clamp-to-edge" }),
    device.createSampler({ magFilter: "linear",  minFilter: "linear",  mipmapFilter: "linear",  addressModeU: "repeat",        addressModeV: "repeat" }),
    device.createSampler({ magFilter: "nearest", minFilter: "nearest", mipmapFilter: "nearest", addressModeU: "clamp-to-edge", addressModeV: "clamp-to-edge" }),
    device.createSampler({ magFilter: "nearest", minFilter: "nearest", mipmapFilter: "nearest", addressModeU: "repeat",        addressModeV: "repeat" }),
  ];
  function pickImgSampler(flags) {
    const isNear = (flags & 4) !== 0;
    const isRep  = (flags & 16) !== 0;
    return imgSamplers[(isNear ? 2 : 0) + (isRep ? 1 : 0)];
  }

  const mipMod = device.createShaderModule({
    code: `
struct MipOut { @builtin(position) pos: vec4<f32>, @location(0) uv: vec2<f32> };
@vertex fn vs_mip(@builtin(vertex_index) vi: u32) -> MipOut {
  var p = array<vec2<f32>, 3>(vec2<f32>(-1.0, -1.0), vec2<f32>(3.0, -1.0), vec2<f32>(-1.0, 3.0));
  var u = array<vec2<f32>, 3>(vec2<f32>(0.0, 1.0), vec2<f32>(2.0, 1.0), vec2<f32>(0.0, -1.0));
  var o: MipOut; o.pos = vec4<f32>(p[vi], 0.0, 1.0); o.uv = u[vi]; return o;
}
@group(0) @binding(0) var mip_src: texture_2d<f32>;
@group(0) @binding(1) var mip_smp: sampler;
@fragment fn fs_mip(in: MipOut) -> @location(0) vec4<f32> {
  return textureSample(mip_src, mip_smp, in.uv);
}
`,
  });
  const mipPipeSrgb = device.createRenderPipeline({
    layout: "auto",
    vertex: { module: mipMod, entryPoint: "vs_mip" },
    fragment: { module: mipMod, entryPoint: "fs_mip", targets: [{ format: "rgba8unorm-srgb" }] },
    primitive: { topology: "triangle-list" },
  });
  const mipPipeUnorm = device.createRenderPipeline({
    layout: "auto",
    vertex: { module: mipMod, entryPoint: "vs_mip" },
    fragment: { module: mipMod, entryPoint: "fs_mip", targets: [{ format: "rgba8unorm" }] },
    primitive: { topology: "triangle-list" },
  });
  const webgpuImages = new Map();
  let imgGenCounter = 1;

  function generateWebGPUMips(tex, format, mipLevels) {
    if (mipLevels <= 1) return;
    const pipe = (format === "rgba8unorm-srgb") ? mipPipeSrgb : mipPipeUnorm;
    const bgl = pipe.getBindGroupLayout(0);
    const enc = device.createCommandEncoder();
    for (let lvl = 1; lvl < mipLevels; lvl++) {
      const srcView = tex.createView({ baseMipLevel: lvl - 1, mipLevelCount: 1 });
      const dstView = tex.createView({ baseMipLevel: lvl, mipLevelCount: 1 });
      const bg = device.createBindGroup({
        layout: bgl,
        entries: [{ binding: 0, resource: srcView }, { binding: 1, resource: sampler }],
      });
      const mp = enc.beginRenderPass({
        colorAttachments: [{ view: dstView, loadOp: "clear", storeOp: "store", clearValue: { r: 0, g: 0, b: 0, a: 0 } }],
      });
      mp.setPipeline(pipe);
      mp.setBindGroup(0, bg);
      mp.draw(3, 1, 0, 0);
      mp.end();
    }
    device.queue.submit([enc.finish()]);
  }

  function createOrReplaceWebGPUImage(id, w, h, flags, uploadFn) {
    const prev = webgpuImages.get(id);
    if (prev) {
      try { prev.tex.destroy(); } catch {}
      webgpuImages.delete(id);
    }
    const cw = Math.max(1, Math.min(maxTexDim, w | 0));
    const ch = Math.max(1, Math.min(maxTexDim, h | 0));
    const wantMip = (flags & 1) !== 0 && (cw > 1 || ch > 1);
    const mipLevels = wantMip ? Math.min(16, Math.floor(Math.log2(Math.max(cw, ch))) + 1) : 1;
    const fmt = (flags & 64) !== 0 ? "rgba8unorm" : "rgba8unorm-srgb";
    const usage = GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST | GPUTextureUsage.RENDER_ATTACHMENT;
    const tex = device.createTexture({ size: [cw, ch, 1], mipLevelCount: mipLevels, format: fmt, usage });
    uploadFn(tex, cw, ch);
    if (mipLevels > 1) generateWebGPUMips(tex, fmt, mipLevels);
    const view = tex.createView();
    const imgSamp = pickImgSampler(flags);
    const imgBG = device.createBindGroup({
      layout: sdfBGL1,
      entries: [{ binding: 0, resource: view }, { binding: 1, resource: imgSamp }],
    });
    webgpuImages.set(id, { tex, view, w: cw, h: ch, fmt, mipLevels, flags, imgSamp, imgBG, gen: ++imgGenCounter });
    shaderBGCache.clear();
  }

  const maxTexDim = Math.min(8192, (device.limits && device.limits.maxTextureDimension2D) || 8192);
  const RT_QUANT = 256;
  let allocW = 0, allocH = 0, allocHW = 0, allocHH = 0, allocQW = 0, allocQH = 0;
  let sceneMsaaTex = null, sceneTex = null, halfTex = null, quarterTex = null, drsTex = null, staticShTex = null;
  let sceneMsaaView = null, sceneView = null, halfView = null, quarterView = null, drsView = null, staticShView = null;
  let staticShPending = 0, staticShHash = 0, staticShW = 0, staticShH = 0;
  function hashShaderUbo32(u32, shaderId, ver, tw, th) {
    let h = 2166136261 >>> 0;
    h = Math.imul(h ^ (shaderId >>> 0), 16777619) >>> 0;
    h = Math.imul(h ^ (ver >>> 0), 16777619) >>> 0;
    h = Math.imul(h ^ (tw >>> 0), 16777619) >>> 0;
    h = Math.imul(h ^ (th >>> 0), 16777619) >>> 0;
    for (let i = 0; i < 128; i++) {
      h = Math.imul(h ^ u32[i], 16777619) >>> 0;
    }
    return h || 1;
  }
  let sdfBG = null;
  let presentBG = null;
  const blurBGCache = new Map();
  const shaderBGCache = new Map();

  function getVecBG(slotIdx) {
    let bg = vecBGCache[slotIdx];
    if (!bg) {
      bg = device.createBindGroup({
        layout: vecPipe.getBindGroupLayout(0),
        entries: [{ binding: 0, resource: { buffer: vecUniPool, offset: slotIdx * 256, size: 64 } }],
      });
      vecBGCache[slotIdx] = bg;
    }
    return bg;
  }

  function getShaderBG(uboSlot, pcSlot, imgId = 0, imgBId = 0) {
    const imgEntry  = imgId  ? webgpuImages.get(imgId)  : null;
    const imgBEntry = imgBId ? webgpuImages.get(imgBId) : null;
    const imgTag  = imgEntry  ? imgEntry.gen  : 0;
    const imgBTag = imgBEntry ? imgBEntry.gen : 0;
    const key = `${uboSlot}:${pcSlot}:${imgTag}:${imgBTag}`;
    let bg = shaderBGCache.get(key);
    if (!bg) {
      if (shaderBGCache.size > 512) shaderBGCache.clear();
      bg = device.createBindGroup({
        layout: shaderBGL,
        entries: [
          { binding: 0, resource: { buffer: shaderUboPool, offset: uboSlot * 512, size: 512 } },
          { binding: 1, resource: { buffer: shaderPcPool,  offset: pcSlot * 256,  size: 48  } },
          { binding: 2, resource: imgEntry  ? imgEntry.view    : whiteView },
          { binding: 3, resource: imgEntry  ? imgEntry.imgSamp : sampler },
          { binding: 4, resource: imgBEntry ? imgBEntry.view    : whiteView },
          { binding: 5, resource: imgBEntry ? imgBEntry.imgSamp : sampler },
        ],
      });
      shaderBGCache.set(key, bg);
    }
    return bg;
  }

  function getBlurBG(slotIdx, srcTag, srcView) {
    const key = `${slotIdx}:${srcTag}`;
    let bg = blurBGCache.get(key);
    if (!bg) {
      bg = device.createBindGroup({
        layout: blurBGL,
        entries: [
          { binding: 0, resource: { buffer: blurUniPool, offset: slotIdx * 256, size: 32 } },
          { binding: 1, resource: srcView },
          { binding: 2, resource: sampler },
        ],
      });
      blurBGCache.set(key, bg);
    }
    return bg;
  }

  function ensureTargets(w, h, allowShrink) {
    const cw = Math.max(1, Math.min(maxTexDim, w));
    const ch = Math.max(1, Math.min(maxTexDim, h));
    const needW = Math.min(maxTexDim, Math.max(RT_QUANT, Math.ceil(cw / RT_QUANT) * RT_QUANT));
    const needH = Math.min(maxTexDim, Math.max(RT_QUANT, Math.ceil(ch / RT_QUANT) * RT_QUANT));
    const mustGrow = !sceneTex || cw > allocW || ch > allocH;
    const canShrink = allowShrink && sceneTex && (allocW > needW + RT_QUANT || allocH > needH + RT_QUANT);
    if (!mustGrow && !canShrink) return;
    if (sceneMsaaTex) sceneMsaaTex.destroy();
    if (sceneTex) sceneTex.destroy();
    if (halfTex) halfTex.destroy();
    if (quarterTex) quarterTex.destroy();
    if (drsTex) drsTex.destroy();
    if (staticShTex) { staticShTex.destroy(); staticShTex = null; staticShView = null; }
    staticShPending = 0; staticShHash = 0; staticShW = 0; staticShH = 0;
    blurBGCache.clear();
    allocW = needW; allocH = needH;
    allocHW = Math.max(1, Math.floor(allocW / 2)); allocHH = Math.max(1, Math.floor(allocH / 2));
    allocQW = Math.max(1, Math.floor(allocHW / 2)); allocQH = Math.max(1, Math.floor(allocHH / 2));
    const u = GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.TEXTURE_BINDING;
    if (sceneSampleCount > 1) {
      sceneMsaaTex  = device.createTexture({ size: [allocW, allocH, 1], sampleCount: sceneSampleCount, format: sceneFormat, usage: GPUTextureUsage.RENDER_ATTACHMENT });
      sceneMsaaView = sceneMsaaTex.createView();
    } else {
      sceneMsaaTex  = null;
      sceneMsaaView = null;
    }
    sceneTex     = device.createTexture({ size: [allocW, allocH, 1], format: sceneFormat, usage: u });
    halfTex      = device.createTexture({ size: [allocHW, allocHH, 1], format: sceneFormat, usage: u });
    quarterTex   = device.createTexture({ size: [allocQW, allocQH, 1], format: sceneFormat, usage: u });
    drsTex       = device.createTexture({ size: [allocW, allocH, 1], format: sceneFormat, usage: u });
    sceneView     = sceneTex.createView();
    halfView      = halfTex.createView();
    quarterView   = quarterTex.createView();
    drsView       = drsTex.createView();
    sdfBG = device.createBindGroup({
      layout: sdfBGL0,
      entries: [
        { binding: 0, resource: { buffer: sdfUniBuf } },
        { binding: 1, resource: { buffer: quadBuf } },
        { binding: 2, resource: atlasView },
        { binding: 3, resource: halfView },
        { binding: 4, resource: sampler },
      ],
    });
    presentBG = device.createBindGroup({
      layout: blurBGL,
      entries: [
        { binding: 0, resource: { buffer: blurUniPool, offset: 127 * 256, size: 32 } },
        { binding: 1, resource: sceneView },
        { binding: 2, resource: sampler },
      ],
    });
  }

  const sdfUniArr = new Float32Array(8);
  const blurUniArr = new Float32Array(8);
  let inFlight = 0;

  return {
    name: "WebGPU",
    maxTexDim,
    detectedGpuTier,
    get gpuTier() { return gpuTier; },
    setGpuTier(t) {
      gpuTier = t;
      const wantSamples = (gpuTier >= 2) ? 4 : 1;
      if (wantSamples !== sceneSampleCount) {
        buildScenePipelines(wantSamples);
        shaderPipes.clear();
        if (sceneMsaaTex) { sceneMsaaTex.destroy(); sceneMsaaTex = null; sceneMsaaView = null; }
        if (sceneTex) { sceneTex.destroy(); sceneTex = null; }
        if (halfTex) { halfTex.destroy(); halfTex = null; }
        if (quarterTex) { quarterTex.destroy(); quarterTex = null; }
        if (drsTex) { drsTex.destroy(); drsTex = null; drsView = null; }
        if (staticShTex) { staticShTex.destroy(); staticShTex = null; staticShView = null; }
        staticShPending = 0; staticShHash = 0; staticShW = 0; staticShH = 0;
        allocW = 0; allocH = 0;
        sdfBG = null; presentBG = null;
        blurBGCache.clear();
      }
    },
    isGpuBusy() {
      return !deviceLost && inFlight >= 2;
    },
    hasPendingShaders() {
      if (deviceLost) return false;
      for (const v of shaderPipes.values()) {
        if (v && (v.pending || v.pending1x)) return true;
      }
      return false;
    },
    createImageRgba8(id, pixels, w, h, flags) {
      if (deviceLost) return;
      const copy = new Uint8Array(pixels);
      createOrReplaceWebGPUImage(id, w, h, flags, (tex, cw, ch) => {
        device.queue.writeTexture({ texture: tex, mipLevel: 0 }, copy, { bytesPerRow: cw * 4, rowsPerImage: ch }, [cw, ch, 1]);
      });
    },
    updateImageRgba8(id, pixels, w, h) {
      if (deviceLost) return;
      const cur = webgpuImages.get(id);
      const copy = new Uint8Array(pixels);
      if (cur && cur.w === w && cur.h === h) {
        device.queue.writeTexture({ texture: cur.tex, mipLevel: 0 }, copy, { bytesPerRow: w * 4, rowsPerImage: h }, [w, h, 1]);
        if (cur.mipLevels > 1) generateWebGPUMips(cur.tex, cur.fmt, cur.mipLevels);
      } else {
        createOrReplaceWebGPUImage(id, w, h, cur ? cur.flags : 0, (tex, cw, ch) => {
          device.queue.writeTexture({ texture: tex, mipLevel: 0 }, copy, { bytesPerRow: cw * 4, rowsPerImage: ch }, [cw, ch, 1]);
        });
      }
    },
    createImageExternal(id, source, w, h, flags) {
      if (deviceLost || !source) return;
      createOrReplaceWebGPUImage(id, w, h, flags, (tex, cw, ch) => {
        try {
          device.queue.copyExternalImageToTexture({ source }, { texture: tex }, [cw, ch]);
        } catch (err) {
          console.error("WebGPU copyExternalImageToTexture failed:", err);
        }
      });
    },
    destroyImage(id) {
      const cur = webgpuImages.get(id);
      if (cur) {
        try { cur.tex.destroy(); } catch {}
        webgpuImages.delete(id);
        shaderBGCache.clear();
      }
    },
    render(atlas, w, h, scale, timeSec, clearRgba, mem, quadPtr, quadCount, vtxPtr, vtxCount, idxPtr, idxCount, opsPtr, opsCount, shaderCtx, allowShrink = false) {
      if (deviceLost || w < 1 || h < 1) return;
      let swapTex = null;
      try { swapTex = ctx.getCurrentTexture(); } catch { return; }
      if (!swapTex || swapTex.width < 1 || swapTex.height < 1) return;

      const drawW = Math.max(1, Math.min(maxTexDim, w, swapTex.width));
      const drawH = Math.max(1, Math.min(maxTexDim, h, swapTex.height));
      ensureTargets(drawW, drawH, allowShrink);

      if (atlas && atlas.dirty) {
        const { x0, y0, w: dw, h: dh, pixels } = atlas.getDirtySlice();
        device.queue.writeTexture(
          { texture: atlasTex, origin: [x0, y0, 0] },
          pixels,
          { bytesPerRow: dw * 4, rowsPerImage: dh },
          [dw, dh, 1]
        );
      }

      const hw = Math.max(1, Math.floor(drawW / 2)), hh = Math.max(1, Math.floor(drawH / 2));
      const qw = Math.max(1, Math.floor(hw / 2)),    qh = Math.max(1, Math.floor(hh / 2));
      const sceneUvX = drawW / allocW, sceneUvY = drawH / allocH;
      const halfUvX  = hw / allocHW,   halfUvY  = hh / allocHH;
      const qtrUvX   = qw / allocQW,   qtrUvY   = qh / allocQH;

      sdfUniArr[0] = drawW; sdfUniArr[1] = drawH;
      sdfUniArr[2] = halfUvX; sdfUniArr[3] = halfUvY;
      sdfUniArr[4] = scale; sdfUniArr[5] = timeSec;
      sdfUniArr[6] = 0; sdfUniArr[7] = 0;
      device.queue.writeBuffer(sdfUniBuf, 0, sdfUniArr);

      const safeQuads = Math.min(16384, quadCount);
      const safeVtx   = Math.min(65536, vtxCount);
      const safeIdx   = Math.min(196608, idxCount);
      if (safeQuads > 0) {
        device.queue.writeBuffer(quadBuf, 0, new Uint8Array(mem.buffer, quadPtr, safeQuads * QUAD_BYTES));
      }
      if (safeVtx > 0 && safeIdx > 0) {
        device.queue.writeBuffer(vecVtxBuf, 0, new Uint8Array(mem.buffer, vtxPtr, safeVtx * 24));
        device.queue.writeBuffer(vecIdxBuf, 0, new Uint8Array(mem.buffer, idxPtr, safeIdx * 4));
      }
      if (shaderCtx && shaderCtx.uboCount > 0 && shaderCtx.uboPtr) {
        const cnt = Math.min(128, shaderCtx.uboCount);
        device.queue.writeBuffer(shaderUboPool, 0, new Uint8Array(mem.buffer, shaderCtx.uboPtr, cnt * 512));
      }

      const opView = new DataView(mem.buffer, opsPtr, opsCount * OP_BYTES);
      const enc = device.createCommandEncoder();

      let vecSlot = 0;
      let blurSlot = 0;
      let shaderSlot = 0;

      const writeBlurSlot = (slotIdx, tx, ty, off, mode, uvx, uvy) => {
        blurUniArr[0] = tx; blurUniArr[1] = ty; blurUniArr[2] = off; blurUniArr[3] = mode;
        blurUniArr[4] = uvx; blurUniArr[5] = uvy; blurUniArr[6] = 0; blurUniArr[7] = 0;
        device.queue.writeBuffer(blurUniPool, slotIdx * 256, blurUniArr);
        return slotIdx * 256;
      };

      const scaleBlurScissor = (bx0, by0, bx1, by1, dstW, dstH) => {
        if (!(bx1 > bx0 && by1 > by0)) return [0, 0, dstW, dstH];
        const sx = dstW / drawW, sy = dstH / drawH;
        const x0 = Math.max(0, Math.min(dstW - 1, Math.floor(bx0 * sx)));
        const y0 = Math.max(0, Math.min(dstH - 1, Math.floor(by0 * sy)));
        const x1 = Math.max(x0 + 1, Math.min(dstW, Math.ceil(bx1 * sx)));
        const y1 = Math.max(y0 + 1, Math.min(dstH, Math.ceil(by1 * sy)));
        return [x0, y0, x1 - x0, y1 - y0];
      };

      const runBlurPass = (pipe, dstView, dstW, dstH, bg, scissor = null) => {
        const bp = enc.beginRenderPass({
          colorAttachments: [{ view: dstView, loadOp: "clear", storeOp: "store", clearValue: { r: 0, g: 0, b: 0, a: 0 } }],
        });
        bp.setViewport(0, 0, dstW, dstH, 0, 1);
        if (scissor) {
          bp.setScissorRect(scissor[0], scissor[1], scissor[2], scissor[3]);
        } else {
          bp.setScissorRect(0, 0, dstW, dstH);
        }
        bp.setPipeline(pipe);
        bp.setBindGroup(0, bg);
        bp.draw(3, 1, 0, 0);
        bp.end();
      };

      let lastSplitIdx = -1;
      for (let i = 0; i < opsCount; i++) {
        const k = opView.getUint32(i * OP_BYTES, true);
        if (k === 2 && gpuTier >= 2) {
          lastSplitIdx = i;
        } else if (k === 3) {
          /* Any DRS shader or static-cache fill splits the scene pass; conservatively keep MSAA stored. */
          lastSplitIdx = i;
        }
      }

      const beginScenePass = (loadOp, isFinal) => {
        const attachment = sceneMsaaView ? {
          view: sceneMsaaView,
          resolveTarget: sceneView,
          loadOp,
          storeOp: isFinal ? "discard" : "store",
          clearValue: { r: srgbToLin(clearRgba[0]), g: srgbToLin(clearRgba[1]), b: srgbToLin(clearRgba[2]), a: 1.0 },
        } : {
          view: sceneView,
          loadOp,
          storeOp: "store",
          clearValue: { r: srgbToLin(clearRgba[0]), g: srgbToLin(clearRgba[1]), b: srgbToLin(clearRgba[2]), a: 1.0 },
        };
        const p = enc.beginRenderPass({ colorAttachments: [attachment] });
        p.setViewport(0, 0, drawW, drawH, 0, 1);
        p.setScissorRect(0, 0, drawW, drawH);
        return p;
      };

      let pass = beginScenePass("clear", lastSplitIdx < 0);
      let drewSinceBlur = true;

      for (let i = 0; i < opsCount; i++) {
        const base = i * OP_BYTES;
        const kind  = opView.getUint32(base + 0, true);
        const first = opView.getUint32(base + 4, true);
        const count = opView.getUint32(base + 8, true);
        const blurPx = opView.getFloat32(base + 12, true);

        if (kind === 0 && count > 0 && first + count <= safeQuads) {
          pass.setPipeline(sdfPipe);
          pass.setBindGroup(0, sdfBG);
          pass.setBindGroup(1, whiteImgBG);
          pass.draw(6, count, 0, first);
          drewSinceBlur = true;
        } else if (kind === 4 && first < safeQuads) {
          const imgEnt = webgpuImages.get(count);
          pass.setPipeline(sdfPipe);
          pass.setBindGroup(0, sdfBG);
          pass.setBindGroup(1, imgEnt ? imgEnt.imgBG : whiteImgBG);
          pass.draw(6, 1, 0, first);
          drewSinceBlur = true;
        } else if (kind === 1 && count > 0 && first + count <= safeIdx && vecSlot < 512) {
          const curSlot = vecSlot++;
          const pcFloats = new Float32Array(mem.buffer, opsPtr + base + 16, 16);
          device.queue.writeBuffer(vecUniPool, curSlot * 256, pcFloats);
          pass.setPipeline(vecPipe);
          pass.setBindGroup(0, getVecBG(curSlot));
          pass.setVertexBuffer(0, vecVtxBuf);
          pass.setIndexBuffer(vecIdxBuf, "uint32");
          pass.drawIndexed(count, 1, first, 0, 0);
          drewSinceBlur = true;
        } else if (kind === 2 && gpuTier >= 2 && blurSlot + 3 <= 127) {
          if (!drewSinceBlur) continue;
          pass.end();
          const bx0 = opView.getFloat32(base + 32, true);
          const by0 = opView.getFloat32(base + 36, true);
          const bx1 = opView.getFloat32(base + 40, true);
          const by1 = opView.getFloat32(base + 44, true);
          const scH = scaleBlurScissor(bx0, by0, bx1, by1, hw, hh);
          const scQ = scaleBlurScissor(bx0, by0, bx1, by1, qw, qh);
          const rad = Math.min(3.0, Math.max(0.75, blurPx / 10.0));
          const s0 = blurSlot++, s1 = blurSlot++, s2 = blurSlot++;
          writeBlurSlot(s0, 1 / allocW,  1 / allocH,  rad,        0, sceneUvX, sceneUvY);
          writeBlurSlot(s1, 1 / allocHW, 1 / allocHH, rad * 1.15, 0, halfUvX,  halfUvY);
          writeBlurSlot(s2, 1 / allocQW, 1 / allocQH, rad * 1.25, 1, qtrUvX,   qtrUvY);
          runBlurPass(blurPipe, halfView,    hw, hh, getBlurBG(s0, "scene",   sceneView),   scH);
          runBlurPass(blurPipe, quarterView, qw, qh, getBlurBG(s1, "half",    halfView),    scQ);
          runBlurPass(blurPipe, halfView,    hw, hh, getBlurBG(s2, "quarter", quarterView), scH);
          pass = beginScenePass("load", i >= lastSplitIdx);
          drewSinceBlur = false;
        } else if (kind === 3 && count > 0 && first < 128 && shaderSlot < 128 && shaderCtx && shaderCtx.uboPtr && first < shaderCtx.uboCount) {
          const isDrs = blurPx > 0.5 && drsView && blurSlot < 127;
          const rawOp = new Float32Array(mem.buffer, opsPtr + base + 16, 16);
          const shImgId  = opView.getUint32(base + 32, true);
          const shImgBId = opView.getUint32(base + 36, true);
          const uboByteOff = shaderCtx.uboPtr + first * 512;
          const ubo = new Float32Array(mem.buffer, uboByteOff, 128);
          const tw = isDrs ? Math.max(1, Math.min(drawW, Math.round(rawOp[0]))) : drawW;
          const th = isDrs ? Math.max(1, Math.min(drawH, Math.round(rawOp[1]))) : drawH;
          const idXform = (rawOp[8] === 1 && rawOp[9] === 0 && rawOp[10] === 0 && rawOp[11] === 1 && rawOp[12] === 0 && rawOp[13] === 0);
          const rx0 = Math.max(ubo[0], ubo[4]);
          const ry0 = Math.max(ubo[1], ubo[5]);
          const rx1 = Math.min(ubo[0] + ubo[2], ubo[6]);
          const ry1 = Math.min(ubo[1] + ubo[3], ubo[7]);
          if (idXform && (rx1 <= rx0 || ry1 <= ry0)) {
            continue;
          }

          /* Transparent static SHADER_CANVAS output cache (same 512-byte UBO hash as WebGL2). */
          const shVer = shaderCtx.getVer(count);
          const canStaticCache = idXform && shVer > 0 && shImgId === 0 && shImgBId === 0 && blurSlot < 127 &&
            (rx1 - rx0) >= tw * 0.5 && (ry1 - ry0) >= th * 0.5 && (rx1 - rx0) * (ry1 - ry0) >= 65536;
          let staticHash = 0;
          if (canStaticCache) {
            const uboU32 = new Uint32Array(mem.buffer, uboByteOff, 128);
            staticHash = hashShaderUbo32(uboU32, count, shVer, tw, th);
            if (staticHash === staticShHash && staticShView) {
              const sSt = blurSlot++;
              writeBlurSlot(sSt, 1 / allocW, 1 / allocH, 0.0, 3, staticShW / allocW, staticShH / allocH);
              pass.setPipeline(drsBlitPipe);
              pass.setBindGroup(0, getBlurBG(sSt, "static", staticShView));
              pass.draw(3, 1, 0, 0);
              drewSinceBlur = true;
              continue;
            }
          }

          const fillStatic = canStaticCache && staticHash === staticShPending;
          if (canStaticCache) staticShPending = staticHash;
          const sp = getShaderPipe(count, shaderCtx, isDrs || fillStatic);
          if (sp) {
            const curShSlot = shaderSlot++;
            const pcBuf = new Float32Array(12);
            pcBuf[0] = rawOp[0]; pcBuf[1] = rawOp[1]; pcBuf[2] = rawOp[2]; pcBuf[3] = rawOp[3];
            pcBuf[4] = rawOp[8]; pcBuf[5] = rawOp[9]; pcBuf[6] = rawOp[10]; pcBuf[7] = rawOp[11];
            pcBuf[8] = rawOp[12]; pcBuf[9] = rawOp[13]; pcBuf[10] = rawOp[14]; pcBuf[11] = rawOp[15];
            device.queue.writeBuffer(shaderPcPool, curShSlot * 256, pcBuf);
            if (fillStatic) {
              if (!staticShTex) {
                const u = GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.TEXTURE_BINDING;
                staticShTex  = device.createTexture({ size: [allocW, allocH, 1], format: sceneFormat, usage: u });
                staticShView = staticShTex.createView();
                blurBGCache.clear();
              }
              pass.end();
              const spPass = enc.beginRenderPass({
                colorAttachments: [{ view: staticShView, loadOp: "clear", storeOp: "store", clearValue: { r: 0, g: 0, b: 0, a: 0 } }],
              });
              spPass.setViewport(0, 0, tw, th, 0, 1);
              spPass.setScissorRect(0, 0, tw, th);
              spPass.setPipeline(sp);
              spPass.setBindGroup(0, getShaderBG(first, curShSlot, 0, 0));
              spPass.draw(6, 1, 0, 0);
              spPass.end();
              staticShHash = staticHash;
              staticShW = tw;
              staticShH = th;

              pass = beginScenePass("load", i >= lastSplitIdx);
              const sSt = blurSlot++;
              writeBlurSlot(sSt, 1 / allocW, 1 / allocH, 0.0, 3, tw / allocW, th / allocH);
              pass.setPipeline(drsBlitPipe);
              pass.setBindGroup(0, getBlurBG(sSt, "static", staticShView));
              pass.draw(3, 1, 0, 0);
            } else if (isDrs) {
              const drsW = tw, drsH = th;
              const dSx0 = idXform ? Math.max(0, Math.floor(rx0) - 2) : 0;
              const dSy0 = idXform ? Math.max(0, Math.floor(ry0) - 2) : 0;
              const dSx1 = idXform ? Math.min(drsW, Math.ceil(rx1) + 2) : drsW;
              const dSy1 = idXform ? Math.min(drsH, Math.ceil(ry1) + 2) : drsH;
              pass.end();
              const dp = enc.beginRenderPass({
                colorAttachments: [{ view: drsView, loadOp: "clear", storeOp: "store", clearValue: { r: 0, g: 0, b: 0, a: 0 } }],
              });
              dp.setViewport(0, 0, drsW, drsH, 0, 1);
              dp.setScissorRect(dSx0, dSy0, Math.max(1, dSx1 - dSx0), Math.max(1, dSy1 - dSy0));
              dp.setPipeline(sp);
              dp.setBindGroup(0, getShaderBG(first, curShSlot, shImgId, shImgBId));
              dp.draw(6, 1, 0, 0);
              dp.end();

              pass = beginScenePass("load", i >= lastSplitIdx);
              if (idXform) {
                const uSx0 = Math.max(0, Math.floor(rx0 * drawW / drsW) - 2);
                const uSy0 = Math.max(0, Math.floor(ry0 * drawH / drsH) - 2);
                const uSx1 = Math.min(drawW, Math.ceil(rx1 * drawW / drsW) + 2);
                const uSy1 = Math.min(drawH, Math.ceil(ry1 * drawH / drsH) + 2);
                pass.setScissorRect(uSx0, uSy0, Math.max(1, uSx1 - uSx0), Math.max(1, uSy1 - uSy0));
              }
              const sDrs = blurSlot++;
              writeBlurSlot(sDrs, 1 / allocW, 1 / allocH, 0.0, 3, drsW / allocW, drsH / allocH);
              pass.setPipeline(drsBlitPipe);
              pass.setBindGroup(0, getBlurBG(sDrs, "drs", drsView));
              pass.draw(3, 1, 0, 0);
              if (idXform) pass.setScissorRect(0, 0, drawW, drawH);
            } else {
              pass.setPipeline(sp);
              pass.setBindGroup(0, getShaderBG(first, curShSlot, shImgId, shImgBId));
              pass.draw(6, 1, 0, 0);
            }
            drewSinceBlur = true;
          }
        }
      }
      pass.end();

      // Single final Present pass (always uses reserved slot 127): linear RGBA16F -> sRGB OETF + Blue-Noise Dither
      writeBlurSlot(127, 1 / allocW, 1 / allocH, 1.0, 2, sceneUvX, sceneUvY);
      runBlurPass(presentPipe, swapTex.createView(), drawW, drawH, presentBG);

      device.queue.submit([enc.finish()]);
      inFlight++;
      device.queue.onSubmittedWorkDone()
        .then(() => { inFlight = Math.max(0, inFlight - 1); })
        .catch(() => { inFlight = 0; });
    },
  };
}
