// WebGPU 2D pipeline (Ember Leap, Sunder, custom WGSL shaders, instanced sprites).
#include "passes2d.wgsl.inc"

static WGPUBindGroupLayout bgl2d;
static WGPUPipelineLayout pl2d;
static WGPURenderPipeline worldPipe2d, brightPipe2d, blurPipe2d, compPipe2d, spritePipe2d;
static WGPUTexture sceneTex2d, pingTex2d, pongTex2d, dummyTex2d, imageTex2d[8];
static WGPUTextureView sceneView2d, pingView2d, pongView2d, dummyView2d, imageView2d[8];
static WGPUSampler linearClamp2d;
static WGPUBuffer triBuf2d, uBuf2d, axisHBuf2d, axisVBuf2d;
static size_t triCap2d;
static char *shaderPath2d, *lastSource2d;
static double nextShaderCheck2d;
static bool hasSprites2d;

static void close2d(void) {
    if (worldPipe2d) { wgpuRenderPipelineRelease(worldPipe2d); worldPipe2d = NULL; }
    if (brightPipe2d) { wgpuRenderPipelineRelease(brightPipe2d); brightPipe2d = NULL; }
    if (blurPipe2d) { wgpuRenderPipelineRelease(blurPipe2d); blurPipe2d = NULL; }
    if (compPipe2d) { wgpuRenderPipelineRelease(compPipe2d); compPipe2d = NULL; }
    if (spritePipe2d) { wgpuRenderPipelineRelease(spritePipe2d); spritePipe2d = NULL; }
    if (pl2d) { wgpuPipelineLayoutRelease(pl2d); pl2d = NULL; }
    if (bgl2d) { wgpuBindGroupLayoutRelease(bgl2d); bgl2d = NULL; }
    if (sceneView2d) { wgpuTextureViewRelease(sceneView2d); sceneView2d = NULL; }
    if (pingView2d) { wgpuTextureViewRelease(pingView2d); pingView2d = NULL; }
    if (pongView2d) { wgpuTextureViewRelease(pongView2d); pongView2d = NULL; }
    if (dummyView2d) { wgpuTextureViewRelease(dummyView2d); dummyView2d = NULL; }
    if (sceneTex2d) { wgpuTextureRelease(sceneTex2d); sceneTex2d = NULL; }
    if (pingTex2d) { wgpuTextureRelease(pingTex2d); pingTex2d = NULL; }
    if (pongTex2d) { wgpuTextureRelease(pongTex2d); pongTex2d = NULL; }
    if (dummyTex2d) { wgpuTextureRelease(dummyTex2d); dummyTex2d = NULL; }
    for (int i = 0; i < 8; ++i) {
        if (imageView2d[i]) { wgpuTextureViewRelease(imageView2d[i]); imageView2d[i] = NULL; }
        if (imageTex2d[i]) { wgpuTextureRelease(imageTex2d[i]); imageTex2d[i] = NULL; }
    }
    if (linearClamp2d) { wgpuSamplerRelease(linearClamp2d); linearClamp2d = NULL; }
    if (triBuf2d) { wgpuBufferRelease(triBuf2d); triBuf2d = NULL; }
    if (uBuf2d) { wgpuBufferRelease(uBuf2d); uBuf2d = NULL; }
    if (axisHBuf2d) { wgpuBufferRelease(axisHBuf2d); axisHBuf2d = NULL; }
    if (axisVBuf2d) { wgpuBufferRelease(axisVBuf2d); axisVBuf2d = NULL; }
    triCap2d = 0;
    free(shaderPath2d); shaderPath2d = NULL;
    free(lastSource2d); lastSource2d = NULL;
    nextShaderCheck2d = 0;
    hasSprites2d = false;
}

static WGPURenderPipeline makePipe2d(WGPUShaderModule mod, const char *vs, const char *fs, bool blend) {
    WGPUBlendState bs = WGPU_BLEND_STATE_INIT;
    bs.color.srcFactor = WGPUBlendFactor_One;
    bs.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
    bs.color.operation = WGPUBlendOperation_Add;
    bs.alpha.srcFactor = WGPUBlendFactor_One;
    bs.alpha.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
    bs.alpha.operation = WGPUBlendOperation_Add;
    WGPUColorTargetState ct = WGPU_COLOR_TARGET_STATE_INIT;
    ct.format = g2SurfaceFormat;
    if (blend) ct.blend = &bs;
    WGPUFragmentState frag = WGPU_FRAGMENT_STATE_INIT;
    frag.module = mod; frag.entryPoint = strView(fs);
    frag.targetCount = 1; frag.targets = &ct;
    WGPURenderPipelineDescriptor rpd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    rpd.label = strView(fs);
    rpd.layout = pl2d;
    rpd.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    rpd.vertex.module = mod; rpd.vertex.entryPoint = strView(vs);
    rpd.fragment = &frag;
    return wgpuDeviceCreateRenderPipeline(wgpuDev, &rpd);
}

static char *readFileText(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 0 || sz > 4 * 1024 * 1024) { fclose(f); return NULL; }
    char *s = (char *)malloc((size_t)sz + 1);
    if (!s) { fclose(f); return NULL; }
    size_t got = fread(s, 1, (size_t)sz, f);
    fclose(f);
    s[got] = 0;
    return s;
}

static int replacePipelines2d(const char *code) {
    size_t n1 = strlen(source2dWGSL), n2 = strlen(code);
    char *prog = (char *)malloc(n1 + n2 + 4);
    if (!prog) return 1;
    memcpy(prog, source2dWGSL, n1);
    prog[n1] = '\n';
    memcpy(prog + n1 + 1, code, n2 + 1);
    WGPUShaderModule mod = makeShaderWGSL(prog, "2d");
    bool wantsSprites = strstr(code, "fn spriteVertex") != NULL;
    free(prog);
    if (!mod) return 1;
    WGPURenderPipeline w = makePipe2d(mod, "world", "paint", true);
    WGPURenderPipeline b = makePipe2d(mod, "screen", "bright", false);
    WGPURenderPipeline h = makePipe2d(mod, "screen", "blur", false);
    WGPURenderPipeline c = makePipe2d(mod, "screen", "composite", false);
    WGPURenderPipeline sp = wantsSprites ? makePipe2d(mod, "spriteVertex", "spriteFragment", true) : NULL;
    wgpuShaderModuleRelease(mod);
    if (!w || !b || !h || !c || (wantsSprites && !sp)) {
        if (w) wgpuRenderPipelineRelease(w);
        if (b) wgpuRenderPipelineRelease(b);
        if (h) wgpuRenderPipelineRelease(h);
        if (c) wgpuRenderPipelineRelease(c);
        if (sp) wgpuRenderPipelineRelease(sp);
        return 1;
    }
    if (worldPipe2d) wgpuRenderPipelineRelease(worldPipe2d);
    if (brightPipe2d) wgpuRenderPipelineRelease(brightPipe2d);
    if (blurPipe2d) wgpuRenderPipelineRelease(blurPipe2d);
    if (compPipe2d) wgpuRenderPipelineRelease(compPipe2d);
    if (spritePipe2d) wgpuRenderPipelineRelease(spritePipe2d);
    worldPipe2d = w; brightPipe2d = b; blurPipe2d = h; compPipe2d = c; spritePipe2d = sp;
    hasSprites2d = sp != NULL;
    return 0;
}

static void refreshShader2d(void) {
    if (!shaderPath2d || !shaderPath2d[0]) return;
    double now = nowSeconds();
    if (now < nextShaderCheck2d) return;
    nextShaderCheck2d = now + 0.25;
    char *code = readFileText(shaderPath2d);
    if (!code) return;
    if (lastSource2d && strcmp(code, lastSource2d) == 0) { free(code); return; }
    free(lastSource2d);
    lastSource2d = code;
    if (replacePipelines2d(code)) report("keeping previous shader");
    else fprintf(stderr, "game2d.metal: shader reloaded\n");
}

static char *resolveShaderPath2d(const char *path) {
    if (!path || !path[0]) return NULL;
    size_t n = strlen(path);
    // Transparently map legacy .metal paths to sibling .wgsl files.
    if (n > 6 && strcmp(path + n - 6, ".metal") == 0) {
        char *alt = (char *)malloc(n + 2);
        if (alt) {
            memcpy(alt, path, n - 6);
            strcpy(alt + n - 6, ".wgsl");
            FILE *f = fopen(alt, "rb");
            if (f) { fclose(f); return alt; }
            free(alt);
        }
    }
    return strdup(path);
}

static int setup2d(uint64_t w, uint64_t h, const char *shader) {
    if (ensureMipPipeline()) return 1;
    WGPUBindGroupLayoutEntry e[12];
    for (int i = 0; i < 12; ++i) {
        e[i] = (WGPUBindGroupLayoutEntry)WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        e[i].binding = (uint32_t)i;
        e[i].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
    }
    e[0].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
    e[1].buffer.type = WGPUBufferBindingType_Uniform;
    e[2].sampler.type = WGPUSamplerBindingType_Filtering;
    for (int i = 3; i <= 10; ++i) {
        e[i].texture.sampleType = WGPUTextureSampleType_Float;
        e[i].texture.viewDimension = WGPUTextureViewDimension_2D;
    }
    e[11].buffer.type = WGPUBufferBindingType_Uniform;
    WGPUBindGroupLayoutDescriptor bgld = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
    bgld.entryCount = 12; bgld.entries = e;
    bgl2d = wgpuDeviceCreateBindGroupLayout(wgpuDev, &bgld);
    WGPUPipelineLayoutDescriptor pld = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    pld.bindGroupLayoutCount = 1; pld.bindGroupLayouts = &bgl2d;
    pl2d = wgpuDeviceCreatePipelineLayout(wgpuDev, &pld);
    WGPUSamplerDescriptor sd = WGPU_SAMPLER_DESCRIPTOR_INIT;
    sd.addressModeU = sd.addressModeV = WGPUAddressMode_ClampToEdge;
    sd.minFilter = sd.magFilter = WGPUFilterMode_Linear;
    sd.mipmapFilter = WGPUMipmapFilterMode_Linear;
    linearClamp2d = wgpuDeviceCreateSampler(wgpuDev, &sd);

    const char *defaultCode = "fn customShader(c: vec3<f32>, uv: vec2<f32>, t: f32) -> vec3<f32> { return c; }\n";
    char *resolved = resolveShaderPath2d(shader);
    char *loaded = NULL;
    if (resolved) {
        loaded = readFileText(resolved);
        if (!loaded) { free(resolved); return report("cannot read 2D WGSL shader"); }
    }
    int rc = replacePipelines2d(loaded ? loaded : defaultCode);
    if (rc) { free(resolved); free(loaded); return 1; }
    shaderPath2d = resolved;
    lastSource2d = loaded;

    sceneTex2d = makeTex2d((uint32_t)w, (uint32_t)h, g2SurfaceFormat, 1,
        WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding);
    pingTex2d = makeTex2d((uint32_t)w, (uint32_t)h, g2SurfaceFormat, 1,
        WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding);
    pongTex2d = makeTex2d((uint32_t)w, (uint32_t)h, g2SurfaceFormat, 1,
        WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding);
    dummyTex2d = makeTex2d(1, 1, WGPUTextureFormat_RGBA8Unorm, 1,
        WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst);
    if (!sceneTex2d || !pingTex2d || !pongTex2d || !dummyTex2d) return report("2D target allocation failed");
    uint8_t zero[4] = {0, 0, 0, 0};
    WGPUTexelCopyTextureInfo dti = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    dti.texture = dummyTex2d;
    WGPUTexelCopyBufferLayout dbl = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
    dbl.bytesPerRow = 4; dbl.rowsPerImage = 1;
    WGPUExtent3D ext1 = {1, 1, 1};
    wgpuQueueWriteTexture(wgpuQueue, &dti, zero, 4, &dbl, &ext1);

    sceneView2d = makeView2d(sceneTex2d, g2SurfaceFormat);
    pingView2d = makeView2d(pingTex2d, g2SurfaceFormat);
    pongView2d = makeView2d(pongTex2d, g2SurfaceFormat);
    dummyView2d = makeView2d(dummyTex2d, WGPUTextureFormat_RGBA8Unorm);

    WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
    bd.size = 68 * 16; bd.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    uBuf2d = wgpuDeviceCreateBuffer(wgpuDev, &bd);
    bd.size = 16;
    axisHBuf2d = wgpuDeviceCreateBuffer(wgpuDev, &bd);
    axisVBuf2d = wgpuDeviceCreateBuffer(wgpuDev, &bd);
    float ah[4] = {1, 0, 0, 0}, av[4] = {0, 1, 0, 0};
    wgpuQueueWriteBuffer(wgpuQueue, axisHBuf2d, 0, ah, 16);
    wgpuQueueWriteBuffer(wgpuQueue, axisVBuf2d, 0, av, 16);
    bd.size = 64; bd.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
    triBuf2d = wgpuDeviceCreateBuffer(wgpuDev, &bd);
    triCap2d = 64;
    return 0;
}

int g2_texture(uint32_t slot, const char *path, size_t len) {
    if (!wgpuDev || slot >= 8 || !path || !len) return report("invalid texture slot");
    char *p = copyCStr(path, len);
    if (!p) return 1;
    uint32_t w = 0, h = 0;
    uint8_t *rgba = g2_load_png_premul_rgba(p, &w, &h);
    free(p);
    if (!rgba) return report("cannot load texture");
    uint32_t mips = 1, m = w > h ? w : h;
    while (m > 1) { m >>= 1; mips++; }
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.dimension = WGPUTextureDimension_2D;
    td.size = (WGPUExtent3D){w, h, 1};
    td.mipLevelCount = mips;
    td.sampleCount = 1;
    td.format = WGPUTextureFormat_RGBA8Unorm;
    td.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst | WGPUTextureUsage_RenderAttachment;
    WGPUTexture tex = wgpuDeviceCreateTexture(wgpuDev, &td);
    if (!tex) { free(rgba); return report("texture allocation failed"); }
    WGPUTexelCopyTextureInfo dst = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    dst.texture = tex;
    WGPUTexelCopyBufferLayout layout = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
    layout.bytesPerRow = w * 4; layout.rowsPerImage = h;
    WGPUExtent3D ext = {w, h, 1};
    wgpuQueueWriteTexture(wgpuQueue, &dst, rgba, (size_t)w * h * 4, &layout, &ext);
    free(rgba);
    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(wgpuDev, NULL);
    generateMipSlice(enc, tex, 0, mips);
    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(enc, NULL);
    wgpuCommandEncoderRelease(enc);
    wgpuQueueSubmit(wgpuQueue, 1, &cmd);
    wgpuCommandBufferRelease(cmd);
    if (imageView2d[slot]) wgpuTextureViewRelease(imageView2d[slot]);
    if (imageTex2d[slot]) wgpuTextureRelease(imageTex2d[slot]);
    imageTex2d[slot] = tex;
    WGPUTextureViewDescriptor vd = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
    vd.format = WGPUTextureFormat_RGBA8Unorm;
    vd.dimension = WGPUTextureViewDimension_2D;
    vd.mipLevelCount = mips; vd.arrayLayerCount = 1;
    imageView2d[slot] = wgpuTextureCreateView(tex, &vd);
    return 0;
}

static WGPUBindGroup makeBG2d(WGPUTextureView t0, WGPUTextureView t1, WGPUBuffer axisBuf, bool spriteImages) {
    if (prof.active) prof.cur.bindGroupsCreated++;
    WGPUBindGroupEntry e[12];
    for (int i = 0; i < 12; ++i) {
        e[i] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT;
        e[i].binding = (uint32_t)i;
    }
    e[0].buffer = triBuf2d; e[0].size = triCap2d;
    e[1].buffer = uBuf2d; e[1].size = 68 * 16;
    e[2].sampler = linearClamp2d;
    if (spriteImages) {
        for (int i = 0; i < 8; ++i) e[3 + i].textureView = imageView2d[i] ? imageView2d[i] : (imageView2d[0] ? imageView2d[0] : dummyView2d);
    } else {
        e[3].textureView = t0 ? t0 : dummyView2d;
        e[4].textureView = t1 ? t1 : dummyView2d;
        for (int i = 2; i < 8; ++i) e[3 + i].textureView = dummyView2d;
    }
    e[11].buffer = axisBuf ? axisBuf : axisHBuf2d; e[11].size = 16;
    WGPUBindGroupDescriptor bgd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    bgd.layout = bgl2d; bgd.entryCount = 12; bgd.entries = e;
    return wgpuDeviceCreateBindGroup(wgpuDev, &bgd);
}

static int draw2dImpl(const void *tris, size_t count, const float *data, size_t len, bool instanced) {
    profImplicitFrameMark();
    profBeginC("draw2d");
    if (!sceneTex2d || len < 16 || len > 272 || data[0] != (float)g2Width || data[1] != (float)g2Height ||
        !(data[12] >= 0 && data[12] <= 16 && data[13] >= 0 && data[13] <= 32 && data[14] >= 0 && data[14] <= 16) ||
        len != 16 + 4 * ((size_t)data[12] + (size_t)data[13] + (size_t)data[14])) {
        profEndC();
        return report("invalid frame uniforms");
    }
    if (instanced && (!spritePipe2d || !imageView2d[0])) {
        profEndC();
        return report("missing sprite shader or texture");
    }
    float udata[272] = {0};
    memcpy(udata, data, len * sizeof(float));
    wgpuQueueWriteBuffer(wgpuQueue, uBuf2d, 0, udata, sizeof(udata));
    size_t bytes = count * 64;
    if (bytes > triCap2d) {
        if (triBuf2d) wgpuBufferRelease(triBuf2d);
        WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
        bd.size = bytes; bd.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
        triBuf2d = wgpuDeviceCreateBuffer(wgpuDev, &bd);
        triCap2d = bytes;
        if (prof.active) prof.cur.bufferReallocs++;
    }
    if (bytes) wgpuQueueWriteBuffer(wgpuQueue, triBuf2d, 0, tris, bytes);
    if (prof.active) {
        prof.cur.uploadBytes += sizeof(udata) + bytes;
        prof.cur.uploadBytesUniforms += sizeof(udata);
        prof.cur.uploadBytesInstances += bytes;
        prof.cur.instancesSubmitted = (uint32_t)count;
        prof.cur.instancesVisible = (uint32_t)count;
    }

    WGPUTextureView targetView = NULL;
    WGPUTexture surfTex = NULL;
    uint64_t acqT0 = prof.active ? profNowNS() : 0;
    int acq = acquireTargetView(&targetView, &surfTex);
    if (prof.active && !capturePath) prof.cur.presentWaitNS += (profNowNS() - acqT0);
    if (acq > 0) { profEndC(); return 0; }
    if (acq < 0) { profEndC(); return report("drawable unavailable"); }

    profBeginGpuFrame();
    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(wgpuDev, NULL);
    // Pass 1: world or sprites -> sceneView2d
    {
        WGPUBindGroup bg = makeBG2d(NULL, NULL, axisHBuf2d, instanced);
        WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
        ca.view = sceneView2d;
        ca.loadOp = WGPULoadOp_Clear; ca.storeOp = WGPUStoreOp_Store;
        ca.clearValue = (WGPUColor){0.03, 0.04, 0.09, 1.0};
        WGPUPassTimestampWrites tw;
        WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        rpd.colorAttachmentCount = 1; rpd.colorAttachments = &ca;
        rpd.timestampWrites = profGpuPassWrites("gpu.2d_scene", &tw);
        WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
        wgpuRenderPassEncoderSetPipeline(rp, instanced ? spritePipe2d : worldPipe2d);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, bg, 0, NULL);
        if (count) {
            if (instanced) wgpuRenderPassEncoderDraw(rp, 6, (uint32_t)count, 0, 0);
            else wgpuRenderPassEncoderDraw(rp, (uint32_t)(count * 3), 1, 0, 0);
            if (prof.active) {
                prof.cur.drawCalls++;
                prof.cur.drawCallsScene++;
                uint64_t tris2d = instanced ? (uint64_t)count * 2ULL : (uint64_t)count;
                prof.cur.trianglesTotal += tris2d;
                prof.cur.trianglesScene += tris2d;
            }
        }
        wgpuRenderPassEncoderEnd(rp);
        wgpuRenderPassEncoderRelease(rp);
        wgpuBindGroupRelease(bg);
    }
    // Passes 2-5: bright -> blur H -> blur V -> composite
    WGPURenderPipeline pipes[4] = { brightPipe2d, blurPipe2d, blurPipe2d, compPipe2d };
    const char *pNames[4] = { "gpu.2d_bright", "gpu.2d_blur_h", "gpu.2d_blur_v", "gpu.2d_composite" };
    WGPUTextureView dsts[4] = { pingView2d, pongView2d, pingView2d, targetView };
    WGPUTextureView s0[4] = { sceneView2d, pingView2d, pongView2d, sceneView2d };
    WGPUTextureView s1[4] = { NULL, NULL, NULL, pingView2d };
    WGPUBuffer ax[4] = { axisHBuf2d, axisHBuf2d, axisVBuf2d, axisHBuf2d };
    for (int i = 0; i < 4; ++i) {
        WGPUBindGroup bg = makeBG2d(s0[i], s1[i], ax[i], false);
        WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
        ca.view = dsts[i];
        ca.loadOp = WGPULoadOp_Clear; ca.storeOp = WGPUStoreOp_Store;
        WGPUPassTimestampWrites tw;
        WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        rpd.colorAttachmentCount = 1; rpd.colorAttachments = &ca;
        rpd.timestampWrites = profGpuPassWrites(pNames[i], &tw);
        WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
        wgpuRenderPassEncoderSetPipeline(rp, pipes[i]);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, bg, 0, NULL);
        wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
        if (prof.active) { prof.cur.drawCalls++; prof.cur.trianglesTotal += 1; }
        wgpuRenderPassEncoderEnd(rp);
        wgpuRenderPassEncoderRelease(rp);
        wgpuBindGroupRelease(bg);
    }
    int res = finishWgpuFrame(enc, targetView, surfTex);
    profEndC();
    return res;
}

int g2_draw(const void *tris, size_t count, const float *data, size_t len) {
    return draw2dImpl(tris, count, data, len, false);
}
int g2_sprites(const float *records, size_t n, const float *data, size_t len) {
    if (n % 16) return report("incomplete instance");
    return draw2dImpl(records, n / 16, data, len, true);
}
