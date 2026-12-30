// Dedicated WebGPU 3D pass chain (draw3d, ink3d, lacquer3d, post-processing, tool overlay).
#include "shaders3d.wgsl.inc"
#include "post3d.wgsl.inc"

typedef struct {
    g2_m4 vp, inverseVP, previousVP;
    g2_v4 eyeHistory, pixelLens, effects;
} Post3D;

#include "wgpu_terrain3d.inc"
#include "wgpu_culling3d.inc"

static WGPUBindGroupLayout shadowBGL3d, sceneBGL3d, depthResBGL3d, postBGL3d, toolBGL3d;
static WGPURenderPipeline cast3d, castFar3d, depthPre3d, surface3d, lacquer3d, sky3d, hud3d;
static WGPURenderPipeline depthRes3d, resolve3d, bright3d, blur3d, film3d, compositeTools3d;
static WGPUTexture flux3d, shadow3d, shadowFar3d, depth3d, hdr3d, colorMS3d, depthMS3d, displayMS3d;
static WGPUTexture history3d, current3d, ping3d, pong3d, preview3d, tools3d;
static WGPUTextureView fluxV3d, shadowV3d, shadowFarV3d, depthV3d, hdrV3d, colorMSV3d, depthMSV3d, displayMSV3d;
static WGPUTextureView historyV3d, currentV3d, pingV3d, pongV3d, previewV3d, toolsV3d;
static WGPUSampler cmpSamp3d, repeatSamp3d, hdrLinSamp3d;
static WGPUBuffer mesh3d, objBuf3d, camObjBuf3d, frameBuf3d, lightsBuf3d, postBuf3d;
static WGPUBuffer blurAxisH3d, blurAxisV3d, toolRectBuf3d;
static WGPUBindGroup depthResBG3d;
static size_t objCap3d, camObjCap3d;
static float *camItems3d, *shadowItems3d;
static size_t camItemsCap3d, shadowItemsCap3d;
typedef struct { size_t first, count; g2_v3 lo, hi; } MeshBox3d;
static MeshBox3d meshBoxes3d[256];
static size_t meshBoxCount3d;
static uint32_t samples3d, width3d, height3d, pingW3d, pingH3d;
static g2_v4 previewRect3d;
static g2_m4 previousVP3d;
static unsigned sample3d;
static float previousTime3d;
static g2_v3 previousEye3d, previousForward3d;
static bool temporal3d, cinematic3d, visibilityStats3d;
static WGPUShaderModule sceneMod3d;

static const WGPUTextureFormat hdrFormat3d = WGPUTextureFormat_RGBA16Float;
static const WGPUTextureFormat zFormat3d = WGPUTextureFormat_Depth32Float;

static void releaseTexAndView(WGPUTexture *t, WGPUTextureView *v) {
    if (*v) { wgpuTextureViewRelease(*v); *v = NULL; }
    if (*t) { wgpuTextureRelease(*t); *t = NULL; }
}

static void close3d(void) {
    closeMaterials3d();
    if (cast3d) { wgpuRenderPipelineRelease(cast3d); cast3d = NULL; }
    if (castFar3d) { wgpuRenderPipelineRelease(castFar3d); castFar3d = NULL; }
    if (depthPre3d) { wgpuRenderPipelineRelease(depthPre3d); depthPre3d = NULL; }
    if (surface3d) { wgpuRenderPipelineRelease(surface3d); surface3d = NULL; }
    if (lacquer3d) { wgpuRenderPipelineRelease(lacquer3d); lacquer3d = NULL; }
    if (sky3d) { wgpuRenderPipelineRelease(sky3d); sky3d = NULL; }
    if (hud3d) { wgpuRenderPipelineRelease(hud3d); hud3d = NULL; }
    if (depthRes3d) { wgpuRenderPipelineRelease(depthRes3d); depthRes3d = NULL; }
    if (resolve3d) { wgpuRenderPipelineRelease(resolve3d); resolve3d = NULL; }
    if (bright3d) { wgpuRenderPipelineRelease(bright3d); bright3d = NULL; }
    if (blur3d) { wgpuRenderPipelineRelease(blur3d); blur3d = NULL; }
    if (film3d) { wgpuRenderPipelineRelease(film3d); film3d = NULL; }
    if (compositeTools3d) { wgpuRenderPipelineRelease(compositeTools3d); compositeTools3d = NULL; }
    if (sceneMod3d) { wgpuShaderModuleRelease(sceneMod3d); sceneMod3d = NULL; }
    if (shadowBGL3d) { wgpuBindGroupLayoutRelease(shadowBGL3d); shadowBGL3d = NULL; }
    if (sceneBGL3d) { wgpuBindGroupLayoutRelease(sceneBGL3d); sceneBGL3d = NULL; }
    if (depthResBGL3d) { wgpuBindGroupLayoutRelease(depthResBGL3d); depthResBGL3d = NULL; }
    if (postBGL3d) { wgpuBindGroupLayoutRelease(postBGL3d); postBGL3d = NULL; }
    if (toolBGL3d) { wgpuBindGroupLayoutRelease(toolBGL3d); toolBGL3d = NULL; }
    releaseTexAndView(&flux3d, &fluxV3d);
    releaseTexAndView(&shadow3d, &shadowV3d);
    releaseTexAndView(&shadowFar3d, &shadowFarV3d);
    releaseTexAndView(&depth3d, &depthV3d);
    releaseTexAndView(&hdr3d, &hdrV3d);
    releaseTexAndView(&colorMS3d, &colorMSV3d);
    releaseTexAndView(&depthMS3d, &depthMSV3d);
    releaseTexAndView(&displayMS3d, &displayMSV3d);
    releaseTexAndView(&history3d, &historyV3d);
    releaseTexAndView(&current3d, &currentV3d);
    releaseTexAndView(&ping3d, &pingV3d);
    releaseTexAndView(&pong3d, &pongV3d);
    releaseTexAndView(&preview3d, &previewV3d);
    releaseTexAndView(&tools3d, &toolsV3d);
    if (cmpSamp3d) { wgpuSamplerRelease(cmpSamp3d); cmpSamp3d = NULL; }
    if (repeatSamp3d) { wgpuSamplerRelease(repeatSamp3d); repeatSamp3d = NULL; }
    if (hdrLinSamp3d) { wgpuSamplerRelease(hdrLinSamp3d); hdrLinSamp3d = NULL; }
    if (mesh3d) { wgpuBufferRelease(mesh3d); mesh3d = NULL; }
    if (objBuf3d) { wgpuBufferRelease(objBuf3d); objBuf3d = NULL; }
    if (camObjBuf3d) { wgpuBufferRelease(camObjBuf3d); camObjBuf3d = NULL; }
    if (frameBuf3d) { wgpuBufferRelease(frameBuf3d); frameBuf3d = NULL; }
    if (lightsBuf3d) { wgpuBufferRelease(lightsBuf3d); lightsBuf3d = NULL; }
    if (postBuf3d) { wgpuBufferRelease(postBuf3d); postBuf3d = NULL; }
    if (blurAxisH3d) { wgpuBufferRelease(blurAxisH3d); blurAxisH3d = NULL; }
    if (blurAxisV3d) { wgpuBufferRelease(blurAxisV3d); blurAxisV3d = NULL; }
    if (toolRectBuf3d) { wgpuBufferRelease(toolRectBuf3d); toolRectBuf3d = NULL; }
    if (depthResBG3d) { wgpuBindGroupRelease(depthResBG3d); depthResBG3d = NULL; }
    closeTerrain3d();
    free(camItems3d); camItems3d = NULL;
    free(shadowItems3d); shadowItems3d = NULL;
    camItemsCap3d = shadowItemsCap3d = 0;
    meshBoxCount3d = 0;
    objCap3d = camObjCap3d = 0;
    sample3d = 0;
    width3d = height3d = 0;
}

static bool feature3d(const char *name, bool fallback) {
    const char *v = getenv(name);
    return v ? atoi(v) != 0 : fallback;
}

static WGPURenderPipeline makePipe3d(WGPUBindGroupLayout bgl, WGPUShaderModule mod,
    const char *vs, const char *fs, uint32_t samples, WGPUTextureFormat colorFmt,
    bool hasDepth, bool depthWrite, bool depthBias, bool alphaBlend) {
    WGPUPipelineLayoutDescriptor pld = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    pld.bindGroupLayoutCount = 1;
    pld.bindGroupLayouts = &bgl;
    WGPUPipelineLayout pl = wgpuDeviceCreatePipelineLayout(wgpuDev, &pld);

    WGPUDepthStencilState ds = WGPU_DEPTH_STENCIL_STATE_INIT;
    ds.format = zFormat3d;
    ds.depthWriteEnabled = depthWrite ? WGPUOptionalBool_True : WGPUOptionalBool_False;
    ds.depthCompare = WGPUCompareFunction_LessEqual;
    if (depthBias) {
        ds.depthBias = 1;
        ds.depthBiasSlopeScale = 1.75f;
        ds.depthBiasClamp = 0.002f;
    }

    WGPUBlendState bs = WGPU_BLEND_STATE_INIT;
    bs.color.srcFactor = WGPUBlendFactor_One;
    bs.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
    bs.color.operation = WGPUBlendOperation_Add;
    bs.alpha.srcFactor = WGPUBlendFactor_One;
    bs.alpha.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
    bs.alpha.operation = WGPUBlendOperation_Add;

    WGPUColorTargetState ct = WGPU_COLOR_TARGET_STATE_INIT;
    ct.format = colorFmt;
    if (alphaBlend) ct.blend = &bs;

    WGPUFragmentState frag = WGPU_FRAGMENT_STATE_INIT;
    frag.module = mod;
    if (fs) {
        frag.entryPoint = strView(fs);
        frag.targetCount = 1;
        frag.targets = &ct;
    }

    WGPURenderPipelineDescriptor rpd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    rpd.label = strView(fs ? fs : vs);
    rpd.layout = pl;
    rpd.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    rpd.vertex.module = mod;
    rpd.vertex.entryPoint = strView(vs);
    rpd.multisample.count = samples;
    if (hasDepth) rpd.depthStencil = &ds;
    if (fs) rpd.fragment = &frag;
    WGPURenderPipeline pipe = wgpuDeviceCreateRenderPipeline(wgpuDev, &rpd);
    wgpuPipelineLayoutRelease(pl);
    if (!pipe) report("3D render pipeline creation failed");
    return pipe;
}

static int uploadToolSurface3d(const void *bgra, uint32_t w, uint32_t h, size_t stride,
                               float rx, float ry, float rw, float rh) {
    if (!depth3d || w != width3d || h != height3d || rw <= 0.f || rh <= 0.f) return 0;
    if (!preview3d) {
        preview3d = makeTex2d(w, h, g2SurfaceFormat, 1,
            WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding);
        if (preview3d) previewV3d = makeView2d(preview3d, g2SurfaceFormat);
    }
    releaseTexAndView(&tools3d, &toolsV3d);
    tools3d = makeTex2d(w, h, g2SurfaceFormat, 1,
        WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst);
    if (!tools3d || !preview3d) return 0;
    toolsV3d = makeView2d(tools3d, g2SurfaceFormat);
    WGPUTexelCopyTextureInfo dst = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    dst.texture = tools3d;
    WGPUTexelCopyBufferLayout layout = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
    layout.bytesPerRow = (uint32_t)stride;
    layout.rowsPerImage = h;
    WGPUExtent3D ext = {w, h, 1};
    wgpuQueueWriteTexture(wgpuQueue, &dst, bgra, stride * h, &layout, &ext);
    previewRect3d = v4_make(rx, ry, rw, rh);
    return 1;
}

static int setup3d(uint64_t w, uint64_t h) {
    width3d = (uint32_t)w; height3d = (uint32_t)h;
    if (setupMaterials3d()) return 1;
    terrainEnabled3d = feature3d("G3_TERRAIN_LOD", true);
    visibilityStats3d = feature3d("G3_VISIBILITY", false);
    temporal3d = feature3d("G3_TAA", true);
    cinematic3d = feature3d("G3_CINEMATIC", false);
    samples3d = (w * h <= 4194304) ? 4u : 1u;

    // Concatenate the 3 scene WGSL pieces
    size_t l1 = strlen(sourceScene3dPart1), l2 = strlen(sourceScene3dPart2), l3 = strlen(sourceScene3dPart3);
    char *sceneSrc = (char *)malloc(l1 + l2 + l3 + 4);
    if (!sceneSrc) return 1;
    memcpy(sceneSrc, sourceScene3dPart1, l1);
    memcpy(sceneSrc + l1, sourceScene3dPart2, l2);
    memcpy(sceneSrc + l1 + l2, sourceScene3dPart3, l3 + 1);

    WGPUShaderModule shadowMod = makeShaderWGSL(sourceShadowHudWGSL, "shadow3d");
    sceneMod3d = makeShaderWGSL(sceneSrc, "scene3d");
    free(sceneSrc);
    WGPUShaderModule depthResMod = makeShaderWGSL(samples3d > 1 ? sourceDepthResolveWGSL : sourceDepthCopy1xWGSL, "depthRes3d");
    WGPUShaderModule postMod = makeShaderWGSL(sourcePost3dWGSL, "post3d");
    WGPUShaderModule toolMod = makeShaderWGSL(sourceToolSurfaceWGSL, "tool3d");
    if (!shadowMod || !sceneMod3d || !depthResMod || !postMod || !toolMod) {
        if (shadowMod) wgpuShaderModuleRelease(shadowMod);
        if (depthResMod) wgpuShaderModuleRelease(depthResMod);
        if (postMod) wgpuShaderModuleRelease(postMod);
        if (toolMod) wgpuShaderModuleRelease(toolMod);
        return 1;
    }

    // BindGroupLayouts
    {
        WGPUBindGroupLayoutEntry e[3];
        for (int i = 0; i < 3; ++i) {
            e[i] = (WGPUBindGroupLayoutEntry)WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
            e[i].binding = (uint32_t)i;
            e[i].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
            e[i].buffer.type = i < 2 ? WGPUBufferBindingType_ReadOnlyStorage : WGPUBufferBindingType_Uniform;
        }
        WGPUBindGroupLayoutDescriptor d = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
        d.entryCount = 3; d.entries = e;
        shadowBGL3d = wgpuDeviceCreateBindGroupLayout(wgpuDev, &d);
    }
    {
        WGPUBindGroupLayoutEntry e[10];
        for (int i = 0; i < 10; ++i) {
            e[i] = (WGPUBindGroupLayoutEntry)WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
            e[i].binding = (uint32_t)i;
            e[i].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        }
        e[0].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
        e[1].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
        e[2].buffer.type = WGPUBufferBindingType_Uniform;
        e[3].buffer.type = WGPUBufferBindingType_Uniform;
        e[4].texture.sampleType = WGPUTextureSampleType_Depth; e[4].texture.viewDimension = WGPUTextureViewDimension_2D;
        e[5].texture.sampleType = WGPUTextureSampleType_Depth; e[5].texture.viewDimension = WGPUTextureViewDimension_2D;
        e[6].texture.sampleType = WGPUTextureSampleType_Float; e[6].texture.viewDimension = WGPUTextureViewDimension_2DArray;
        e[7].texture.sampleType = WGPUTextureSampleType_Float; e[7].texture.viewDimension = WGPUTextureViewDimension_2D;
        e[8].sampler.type = WGPUSamplerBindingType_Comparison;
        e[9].sampler.type = WGPUSamplerBindingType_Filtering;
        WGPUBindGroupLayoutDescriptor d = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
        d.entryCount = 10; d.entries = e;
        sceneBGL3d = wgpuDeviceCreateBindGroupLayout(wgpuDev, &d);
    }
    {
        WGPUBindGroupLayoutEntry e = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        e.binding = 0; e.visibility = WGPUShaderStage_Fragment;
        e.texture.sampleType = WGPUTextureSampleType_Depth;
        e.texture.viewDimension = WGPUTextureViewDimension_2D;
        e.texture.multisampled = samples3d > 1;
        WGPUBindGroupLayoutDescriptor d = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
        d.entryCount = 1; d.entries = &e;
        depthResBGL3d = wgpuDeviceCreateBindGroupLayout(wgpuDev, &d);
    }
    {
        WGPUBindGroupLayoutEntry e[7];
        for (int i = 0; i < 7; ++i) {
            e[i] = (WGPUBindGroupLayoutEntry)WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
            e[i].binding = (uint32_t)i;
            e[i].visibility = WGPUShaderStage_Fragment;
        }
        e[0].buffer.type = WGPUBufferBindingType_Uniform;
        e[1].buffer.type = WGPUBufferBindingType_Uniform;
        e[2].texture.sampleType = WGPUTextureSampleType_Float; e[2].texture.viewDimension = WGPUTextureViewDimension_2D;
        e[3].texture.sampleType = WGPUTextureSampleType_UnfilterableFloat; e[3].texture.viewDimension = WGPUTextureViewDimension_2D;
        e[4].texture.sampleType = WGPUTextureSampleType_Float; e[4].texture.viewDimension = WGPUTextureViewDimension_2D;
        e[5].texture.sampleType = WGPUTextureSampleType_Float; e[5].texture.viewDimension = WGPUTextureViewDimension_2D;
        e[6].sampler.type = WGPUSamplerBindingType_Filtering;
        WGPUBindGroupLayoutDescriptor d = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
        d.entryCount = 7; d.entries = e;
        postBGL3d = wgpuDeviceCreateBindGroupLayout(wgpuDev, &d);
    }
    {
        WGPUBindGroupLayoutEntry e[4];
        for (int i = 0; i < 4; ++i) {
            e[i] = (WGPUBindGroupLayoutEntry)WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
            e[i].binding = (uint32_t)i;
            e[i].visibility = WGPUShaderStage_Fragment;
        }
        e[0].buffer.type = WGPUBufferBindingType_Uniform;
        e[1].texture.sampleType = WGPUTextureSampleType_Float; e[1].texture.viewDimension = WGPUTextureViewDimension_2D;
        e[2].texture.sampleType = WGPUTextureSampleType_Float; e[2].texture.viewDimension = WGPUTextureViewDimension_2D;
        e[3].sampler.type = WGPUSamplerBindingType_Filtering;
        WGPUBindGroupLayoutDescriptor d = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
        d.entryCount = 4; d.entries = e;
        toolBGL3d = wgpuDeviceCreateBindGroupLayout(wgpuDev, &d);
    }

    cast3d = makePipe3d(shadowBGL3d, shadowMod, "shadowVertex", "shadowFlux", 1, WGPUTextureFormat_RGBA8Unorm, true, true, true, false);
    castFar3d = makePipe3d(shadowBGL3d, shadowMod, "shadowFarVertex", NULL, 1, WGPUTextureFormat_Undefined, true, true, true, false);
    depthPre3d = makePipe3d(sceneBGL3d, sceneMod3d, "surfaceVertex", NULL, samples3d, WGPUTextureFormat_Undefined, true, true, false, false);
    hud3d = makePipe3d(shadowBGL3d, shadowMod, "hudVertex", "hudFragment", samples3d, g2SurfaceFormat, false, false, false, true);
    surface3d = makePipe3d(sceneBGL3d, sceneMod3d, "surfaceVertex", "surfaceFragment", samples3d, hdrFormat3d, true, true, false, false);
    sky3d = makePipe3d(sceneBGL3d, sceneMod3d, "skyVertex", "skyFragment", samples3d, hdrFormat3d, true, false, false, false);
    depthRes3d = makePipe3d(depthResBGL3d, depthResMod, "vs", "fs", 1, WGPUTextureFormat_R32Float, false, false, false, false);
    resolve3d = makePipe3d(postBGL3d, postMod, "vs", "resolveScene", 1, hdrFormat3d, false, false, false, false);
    bright3d = makePipe3d(postBGL3d, postMod, "vs", "bloomDown", 1, hdrFormat3d, false, false, false, false);
    blur3d = makePipe3d(postBGL3d, postMod, "vs", "bloomBlur", 1, hdrFormat3d, false, false, false, false);
    film3d = makePipe3d(postBGL3d, postMod, "vs", "filmOutput", samples3d, g2SurfaceFormat, false, false, false, false);
    compositeTools3d = makePipe3d(toolBGL3d, toolMod, "vs", "fs", 1, g2SurfaceFormat, false, false, false, false);

    wgpuShaderModuleRelease(shadowMod);
    wgpuShaderModuleRelease(depthResMod);
    wgpuShaderModuleRelease(postMod);
    wgpuShaderModuleRelease(toolMod);
    if (!cast3d || !castFar3d || !depthPre3d || !surface3d || !sky3d || !hud3d || !depthRes3d ||
        !resolve3d || !bright3d || !blur3d || !film3d || !compositeTools3d) return 1;

    // Samplers
    {
        WGPUSamplerDescriptor sd = WGPU_SAMPLER_DESCRIPTOR_INIT;
        sd.addressModeU = sd.addressModeV = WGPUAddressMode_ClampToEdge;
        sd.minFilter = sd.magFilter = WGPUFilterMode_Linear;
        sd.compare = WGPUCompareFunction_LessEqual;
        cmpSamp3d = wgpuDeviceCreateSampler(wgpuDev, &sd);
    }
    {
        WGPUSamplerDescriptor sd = WGPU_SAMPLER_DESCRIPTOR_INIT;
        sd.addressModeU = sd.addressModeV = WGPUAddressMode_Repeat;
        sd.minFilter = sd.magFilter = WGPUFilterMode_Linear;
        sd.mipmapFilter = WGPUMipmapFilterMode_Linear;
        repeatSamp3d = wgpuDeviceCreateSampler(wgpuDev, &sd);
    }
    {
        WGPUSamplerDescriptor sd = WGPU_SAMPLER_DESCRIPTOR_INIT;
        sd.addressModeU = sd.addressModeV = WGPUAddressMode_ClampToEdge;
        sd.minFilter = sd.magFilter = WGPUFilterMode_Linear;
        hdrLinSamp3d = wgpuDeviceCreateSampler(wgpuDev, &sd);
    }

    // Render targets
    WGPUTextureUsage rtSample = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
    flux3d = makeTex2d(2048, 2048, WGPUTextureFormat_RGBA8Unorm, 1, rtSample);
    shadow3d = makeTex2d(2048, 2048, zFormat3d, 1, rtSample);
    shadowFar3d = makeTex2d(1536, 1536, zFormat3d, 1, rtSample);
    depth3d = makeTex2d(width3d, height3d, WGPUTextureFormat_R32Float, 1, rtSample);
    hdr3d = makeTex2d(width3d, height3d, hdrFormat3d, 1, rtSample);
    history3d = makeTex2d(width3d, height3d, hdrFormat3d, 1, rtSample);
    current3d = makeTex2d(width3d, height3d, hdrFormat3d, 1, rtSample);
    pingW3d = (width3d + 3) / 4; pingH3d = (height3d + 3) / 4;
    ping3d = makeTex2d(pingW3d, pingH3d, hdrFormat3d, 1, rtSample);
    pong3d = makeTex2d(pingW3d, pingH3d, hdrFormat3d, 1, rtSample);
    depthMS3d = makeTex2d(width3d, height3d, zFormat3d, samples3d, rtSample);
    depthMSV3d = makeView2d(depthMS3d, zFormat3d);
    if (samples3d > 1) {
        colorMS3d = makeTex2d(width3d, height3d, hdrFormat3d, samples3d, WGPUTextureUsage_RenderAttachment);
        displayMS3d = makeTex2d(width3d, height3d, g2SurfaceFormat, samples3d, WGPUTextureUsage_RenderAttachment);
        colorMSV3d = makeView2d(colorMS3d, hdrFormat3d);
        displayMSV3d = makeView2d(displayMS3d, g2SurfaceFormat);
    }
    fluxV3d = makeView2d(flux3d, WGPUTextureFormat_RGBA8Unorm);
    shadowV3d = makeView2d(shadow3d, zFormat3d);
    shadowFarV3d = makeView2d(shadowFar3d, zFormat3d);
    depthV3d = makeView2d(depth3d, WGPUTextureFormat_R32Float);
    hdrV3d = makeView2d(hdr3d, hdrFormat3d);
    historyV3d = makeView2d(history3d, hdrFormat3d);
    currentV3d = makeView2d(current3d, hdrFormat3d);
    pingV3d = makeView2d(ping3d, hdrFormat3d);
    pongV3d = makeView2d(pong3d, hdrFormat3d);

    // Uniform buffers
    WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
    bd.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    bd.size = 84 * sizeof(float); frameBuf3d = wgpuDeviceCreateBuffer(wgpuDev, &bd);
    bd.size = 100 * sizeof(float); lightsBuf3d = wgpuDeviceCreateBuffer(wgpuDev, &bd);
    bd.size = sizeof(Post3D); postBuf3d = wgpuDeviceCreateBuffer(wgpuDev, &bd);
    bd.size = 16;
    blurAxisH3d = wgpuDeviceCreateBuffer(wgpuDev, &bd);
    blurAxisV3d = wgpuDeviceCreateBuffer(wgpuDev, &bd);
    toolRectBuf3d = wgpuDeviceCreateBuffer(wgpuDev, &bd);
    float ah[4] = {1, 0, 0, 0}, av[4] = {0, 1, 0, 0};
    wgpuQueueWriteBuffer(wgpuQueue, blurAxisH3d, 0, ah, 16);
    wgpuQueueWriteBuffer(wgpuQueue, blurAxisV3d, 0, av, 16);

    if (!flux3d || !shadow3d || !shadowFar3d || !depth3d || !hdr3d || !history3d || !current3d || !ping3d || !pong3d)
        return report("3D render target allocation failed");
    return 0;
}

static bool valid3d(const float *records, size_t count, size_t vertices) {
    size_t submitted = 0;
    for (size_t i = 0; i < count; ++i) {
        const float *draw = records + i * 20 + 16;
        float first = draw[0], n = draw[1];
        if (!(first >= 0 && first <= (float)vertices && n >= 3 && n <= (float)(vertices - (size_t)first)) ||
            first != (float)(size_t)first || n != (float)(size_t)n || (size_t)n % 3 ||
            !(draw[2] >= 0 && draw[2] <= 11 && floorf(draw[2]) == draw[2])) return false;
        submitted += (size_t)n;
        if (submitted > 12000000) return false;
    }
    return true;
}

static inline bool canDiscard3d(const float *item) {
    float fn = item[19];
    if (fn > 0.f) return true;
    if (fn < 0.f) {
        float layer = floorf(-fn);
        if (layer == 3.f || layer == 6.f) return true;
    }
    return false;
}

static void drawOpaqueBatches3d(WGPURenderPassEncoder enc, const float *records, size_t count) {
    for (size_t i = 0; i < count; ) {
        const float *item = records + i * 20;
        if (item[18] == 1.f || canDiscard3d(item)) { ++i; continue; }
        const float *r = item + 16;
        size_t end = i + 1;
        while (end < count && records[end * 20 + 16] == r[0] && records[end * 20 + 17] == r[1] &&
               records[end * 20 + 18] != 1.f && !canDiscard3d(records + end * 20)) ++end;
        wgpuRenderPassEncoderDraw(enc, (uint32_t)r[1], (uint32_t)(end - i), (uint32_t)r[0], (uint32_t)i);
        i = end;
    }
}

static void drawBatches3d(WGPURenderPassEncoder enc, const float *records, size_t count,
                          size_t baseInstance, bool hud) {
    for (size_t i = 0; i < count; ) {
        const float *r = records + i * 20 + 16;
        size_t end = i + 1;
        while (end < count && records[end*20+16] == r[0] && records[end*20+17] == r[1] &&
               (records[end*20+18] == 1.f) == (r[2] == 1.f)) ++end;
        if ((r[2] == 1.f) == hud) {
            wgpuRenderPassEncoderDraw(enc, (uint32_t)r[1], (uint32_t)(end - i),
                                      (uint32_t)r[0], (uint32_t)(baseInstance + i));
        }
        i = end;
    }
}

static void invalidateMeshBoxes3d(size_t unchangedVerts) {
    size_t dst = 0;
    for (size_t i = 0; i < meshBoxCount3d; ++i) {
        if (meshBoxes3d[i].first + meshBoxes3d[i].count <= unchangedVerts) {
            meshBoxes3d[dst++] = meshBoxes3d[i];
        }
    }
    meshBoxCount3d = dst;
}

static void meshBounds3d(const float *mesh, size_t first, size_t n, g2_v3 *outLo, g2_v3 *outHi) {
    for (size_t i = 0; i < meshBoxCount3d; ++i) {
        if (meshBoxes3d[i].first == first && meshBoxes3d[i].count == n) {
            *outLo = meshBoxes3d[i].lo;
            *outHi = meshBoxes3d[i].hi;
            return;
        }
    }
    g2_v3 lo = v3_make(INFINITY, INFINITY, INFINITY);
    g2_v3 hi = v3_make(-INFINITY, -INFINITY, -INFINITY);
    for (size_t i = first; i < first + n; ++i) {
        g2_v3 p = v3_make(mesh[8 * i], mesh[8 * i + 1], mesh[8 * i + 2]);
        lo = v3_min(lo, p);
        hi = v3_max(hi, p);
    }
    if (meshBoxCount3d < 256) {
        meshBoxes3d[meshBoxCount3d++] = (MeshBox3d){ first, n, lo, hi };
    }
    *outLo = lo;
    *outHi = hi;
}

static size_t cullShadow3d(const float *vpMat, const float *mesh, const float *items,
                           size_t count, float *out) {
    g2_m4 vp;
    memcpy(&vp, vpMat, sizeof(vp));
    g2_m4 rows = m4_transpose(vp);
    g2_v4 x = rows.c[0], y = rows.c[1], z = rows.c[2], w = rows.c[3];
    g2_v4 planes[6] = { v4_add(w, x), v4_sub(w, x), v4_add(w, y), v4_sub(w, y), z, v4_sub(w, z) };
    for (int i = 0; i < 6; ++i) {
        float l = fmaxf(1e-8f, v3_len(v4_xyz(planes[i])));
        planes[i] = v4_scale(planes[i], 1.f / l);
    }
    size_t written = 0;
    for (size_t start = 0; start < count; ) {
        const float *key = items + start * 20;
        size_t end = start + 1;
        while (end < count && items[end * 20 + 16] == key[16] && items[end * 20 + 17] == key[17]) ++end;
        size_t first = (size_t)key[16], n = (size_t)key[17];
        g2_v3 lo, hi;
        meshBounds3d(mesh, first, n, &lo, &hi);
        g2_v3 halfSize = v3_scale(v3_sub(hi, lo), .5f);
        g2_v3 mid = v3_scale(v3_add(hi, lo), .5f);
        g2_v4 local = v4_make(mid.x, mid.y, mid.z, 1.f);
        for (size_t i = start; i < end; ++i) {
            const float *item = items + 20 * i;
            int kind = (int)item[18];
            if (kind == 1) continue;
            float cx[3], ex[3];
            for (int j = 0; j < 3; ++j) {
                g2_v4 row = v4_make(item[4 * j], item[4 * j + 1], item[4 * j + 2], item[4 * j + 3]);
                cx[j] = v4_dot(row, local);
                ex[j] = v3_dot(v3_abs(v4_xyz(row)), halfSize);
            }
            g2_v4 center = v4_make(cx[0], cx[1], cx[2], 1.f);
            g2_v3 extent = v3_make(ex[0], ex[1], ex[2]);
            if (kind == 7) extent = v3_add(extent, v3_make(.16f, .16f, .16f));
            if (kind == 8) {
                float add = .11f * (.65f + fmaxf(fabsf(lo.y), fabsf(hi.y)));
                extent = v3_add(extent, v3_make(add, add, add));
            }
            if (kind == 9 && item[19] <= -8.f && item[15] < 0.f) {
                extent = v3_add(v3_scale(extent, 1.35f), v3_make(.25f, .25f, .25f));
            }
            if (kind == 10) extent = v3_add(extent, v3_make(.36f, .36f, .36f));
            bool vis = true;
            for (int j = 0; j < 6; ++j) {
                if (v4_dot(planes[j], center) + v3_dot(v3_abs(v4_xyz(planes[j])), extent) < -.05f) {
                    vis = false;
                    break;
                }
            }
            if (!vis) continue;
            memcpy(out + 20 * written++, item, 20 * sizeof(float));
        }
        start = end;
    }
    return written;
}

static void snapShadow3d(float *vp, float scale, unsigned resolution) {
    for (int i = 0; i < 16; i += 4) { vp[i] *= scale; vp[i+1] *= scale; }
    for (int i = 12; i < 14; i++) vp[i] = roundf(vp[i] * resolution * .5f) * 2.f / resolution;
}

static void focusShadow3d(float *vp, const float *focus) {
    float size = sqrtf(vp[0]*vp[0] + vp[4]*vp[4] + vp[8]*vp[8]);
    float scale = 1.f / fmaxf(1e-4f, size * focus[3]);
    for (int j = 0; j < 2; j++) {
        float center = vp[j]*focus[0] + vp[4+j]*focus[1] + vp[8+j]*focus[2] + vp[12+j];
        vp[12+j] -= center;
        for (int i = 0; i < 16; i += 4) vp[i+j] *= scale;
    }
}

static WGPUBindGroup makeShadowBG3d(WGPUBuffer objectsBuf, size_t objBytes) {
    WGPUBindGroupEntry e[3];
    for (int i = 0; i < 3; ++i) { e[i] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT; e[i].binding = (uint32_t)i; }
    e[0].buffer = mesh3d; e[0].size = meshBytes3d;
    e[1].buffer = objectsBuf; e[1].size = objBytes;
    e[2].buffer = frameBuf3d; e[2].size = 84 * sizeof(float);
    WGPUBindGroupDescriptor d = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    d.layout = shadowBGL3d; d.entryCount = 3; d.entries = e;
    return wgpuDeviceCreateBindGroup(wgpuDev, &d);
}

static WGPUBindGroup makeSceneBG3d(WGPUBuffer objectsBuf, size_t objBytes) {
    WGPUBindGroupEntry e[10];
    for (int i = 0; i < 10; ++i) { e[i] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT; e[i].binding = (uint32_t)i; }
    e[0].buffer = mesh3d; e[0].size = meshBytes3d;
    e[1].buffer = objectsBuf; e[1].size = objBytes;
    e[2].buffer = frameBuf3d; e[2].size = 84 * sizeof(float);
    e[3].buffer = lightsBuf3d; e[3].size = 100 * sizeof(float);
    e[4].textureView = shadowV3d;
    e[5].textureView = shadowFarV3d;
    e[6].textureView = materials3dView;
    e[7].textureView = fluxV3d;
    e[8].sampler = cmpSamp3d;
    e[9].sampler = repeatSamp3d;
    WGPUBindGroupDescriptor d = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    d.layout = sceneBGL3d; d.entryCount = 10; d.entries = e;
    return wgpuDeviceCreateBindGroup(wgpuDev, &d);
}

static WGPURenderPassEncoder beginPostPass3d(WGPUCommandEncoder enc, WGPURenderPipeline pipe,
    WGPUTextureView dest, WGPUTextureView t0, WGPUTextureView t1, WGPUTextureView t2,
    WGPUBuffer axisBuf, bool keepOpen) {
    WGPUBindGroupEntry e[7];
    for (int i = 0; i < 7; ++i) { e[i] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT; e[i].binding = (uint32_t)i; }
    e[0].buffer = postBuf3d; e[0].size = sizeof(Post3D);
    e[1].buffer = axisBuf ? axisBuf : blurAxisH3d; e[1].size = 16;
    e[2].textureView = t0;
    e[3].textureView = t1 ? t1 : depthV3d;
    e[4].textureView = t2 ? t2 : historyV3d;
    e[5].textureView = t0;
    e[6].sampler = hdrLinSamp3d;
    WGPUBindGroupDescriptor bgd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    bgd.layout = postBGL3d; bgd.entryCount = 7; bgd.entries = e;
    WGPUBindGroup bg = wgpuDeviceCreateBindGroup(wgpuDev, &bgd);

    WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    ca.view = (pipe == film3d && displayMSV3d) ? displayMSV3d : dest;
    ca.resolveTarget = (pipe == film3d && displayMSV3d) ? dest : NULL;
    ca.loadOp = WGPULoadOp_Clear;
    ca.storeOp = (pipe == film3d && displayMSV3d) ? WGPUStoreOp_Discard : WGPUStoreOp_Store;
    WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    rpd.colorAttachmentCount = 1; rpd.colorAttachments = &ca;
    WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
    wgpuRenderPassEncoderSetPipeline(rp, pipe);
    wgpuRenderPassEncoderSetBindGroup(rp, 0, bg, 0, NULL);
    wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
    wgpuBindGroupRelease(bg);
    if (!keepOpen) {
        wgpuRenderPassEncoderEnd(rp);
        wgpuRenderPassEncoderRelease(rp);
        return NULL;
    }
    return rp;
}

static int encodeScene3d(bool ink, const float *vertices, size_t n, const float *instances, size_t m,
                         const float *data, size_t len, const float *focus) {
    if (!depth3d || n % 8 || m % 20 || n > 8 * 1000000 || m > 20 * 100000 ||
        len < 44 || len > 44 + 12 * 8 || (len - 44) % 12 ||
        !valid3d(instances, m / 20, n / 8))
        return report("invalid 3D mesh, instances or uniforms");

    float frame[84] = {0};
    frame[80] = ink ? 1.f : 0.f;
    memcpy(frame, data, 44 * sizeof(float));
    float lights[100] = {0};
    lights[0] = (float)((len - 44) / 12);
    memcpy(lights + 4, data + 44, (len - 44) * sizeof(float));
    frame[44] = (float)width3d;
    frame[45] = (float)height3d;
    frame[46] = frame[44] / frame[45];
    frame[47] = 0.f;
    memcpy(frame + 48, data + 16, 16 * sizeof(float));
    if (focus) {
        if (!lacquer3d) {
            lacquer3d = makePipe3d(sceneBGL3d, sceneMod3d, "surfaceVertex", "lacquerFragment",
                                   samples3d, hdrFormat3d, true, true, false, false);
            if (!lacquer3d) return 1;
        }
        focusShadow3d(frame + 16, focus);
    }
    snapShadow3d(frame + 16, 1.f, 2048);
    snapShadow3d(frame + 48, .35f, 1536);

    g2_m4 nearProj;
    memcpy(&nearProj, frame + 16, sizeof(nearProj));
    g2_m4 worldFromLight = m4_inverse(nearProj);
    memcpy(frame + 64, &worldFromLight, sizeof(worldFromLight));

    g2_v3 eye = v3_make(frame[32], frame[33], frame[34]);
    g2_v3 forward = v3_make(frame[40], frame[41], frame[42]);
    bool reuse = sample3d && frame[35] > previousTime3d && frame[35] - previousTime3d < .1f &&
                 v3_dist(previousEye3d, eye) < 1.5f && v3_dot(previousForward3d, forward) > .94f;
    if (reuse && temporal3d) {
        static const float offsets[4][2] = {{-.125f,-.375f},{.375f,-.125f},{.125f,.375f},{-.375f,.125f}};
        const float *o = offsets[sample3d % 4];
        for (int i = 0; i < 16; i += 4) {
            frame[i] += frame[i+3] * o[0] / frame[44];
            frame[i+1] += frame[i+3] * o[1] / frame[45];
        }
    }
    Post3D post;
    memcpy(&post.vp, frame, sizeof(post.vp));
    post.inverseVP = m4_inverse(post.vp);
    post.previousVP = reuse ? previousVP3d : post.vp;
    post.eyeHistory = v4_make(frame[32], frame[33], frame[34], (reuse && temporal3d) ? 1.f : 0.f);
    post.pixelLens = v4_make(1.f / frame[44], 1.f / frame[45], frame[45] * .5f / fmaxf(frame[43], .001f), 0.f);
    post.effects = v4_make(cinematic3d && reuse ? .85f : 0.f, cinematic3d ? 2.6f : 0.f, 1.f / pingW3d, 1.f / pingH3d);

    size_t objBytes = m ? m * sizeof(float) : 80;
    size_t nearShadowCount = 0, farShadowCount = 0, hudCount = 0;
    if (m) {
        if (!updateMeshBank3d(&mesh3d, vertices, n, instances, m / 20))
            return report("3D buffer allocation failed");
        invalidateMeshBoxes3d(lastUnchangedVerts3d);

        size_t instCount = m / 20;
        size_t shadowScratchBytes = instCount * 2 * 20 * sizeof(float);
        if (shadowScratchBytes > shadowItemsCap3d) {
            size_t newCap = shadowScratchBytes + (shadowScratchBytes >> 1);
            float *next = (float *)realloc(shadowItems3d, newCap);
            if (!next) return report("3D shadow visibility allocation failed");
            shadowItems3d = next;
            shadowItemsCap3d = newCap;
        }
        nearShadowCount = cullShadow3d(frame + 16, vertices, instances, instCount, shadowItems3d);
        farShadowCount = cullShadow3d(frame + 48, vertices, instances, instCount,
                                      shadowItems3d + nearShadowCount * 20);
        float *hudOut = shadowItems3d + (nearShadowCount + farShadowCount) * 20;
        for (size_t i = 0; i < instCount; ++i) {
            if (instances[i * 20 + 18] == 1.f) {
                memcpy(hudOut + hudCount * 20, instances + i * 20, 20 * sizeof(float));
                hudCount++;
            }
        }
        size_t packedCount = nearShadowCount + farShadowCount + hudCount;
        size_t packedBytes = packedCount ? packedCount * 20 * sizeof(float) : 80;
        if (packedBytes > objCap3d) {
            if (objBuf3d) wgpuBufferRelease(objBuf3d);
            size_t newCap = packedBytes + (packedBytes >> 1);
            WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
            bd.size = newCap; bd.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
            objBuf3d = wgpuDeviceCreateBuffer(wgpuDev, &bd);
            objCap3d = newCap;
        }
        if (objBytes > camObjCap3d) {
            if (camObjBuf3d) wgpuBufferRelease(camObjBuf3d);
            size_t newCap = objBytes + (objBytes >> 1);
            WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
            bd.size = newCap; bd.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
            camObjBuf3d = wgpuDeviceCreateBuffer(wgpuDev, &bd);
            camObjCap3d = newCap;
        }
        if (!mesh3d || !objBuf3d || !camObjBuf3d) return report("3D buffer allocation failed");
        if (packedCount) wgpuQueueWriteBuffer(wgpuQueue, objBuf3d, 0, shadowItems3d, packedBytes);
    } else if (!mesh3d) {
        float dummyV[24] = {0};
        if (!updateMeshBank3d(&mesh3d, dummyV, 24, NULL, 0))
            return report("3D buffer allocation failed");
        WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
        bd.size = 80; bd.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
        objBuf3d = wgpuDeviceCreateBuffer(wgpuDev, &bd);
        camObjBuf3d = wgpuDeviceCreateBuffer(wgpuDev, &bd);
        objCap3d = camObjCap3d = 80;
    }

    size_t visible = 0, coarse = 0, terrain = 0;
    if (m) {
        if (objBytes > camItemsCap3d) {
            size_t newCap = objBytes + (objBytes >> 1);
            float *next = (float *)realloc(camItems3d, newCap);
            if (!next) return report("3D visibility allocation failed");
            camItems3d = next;
            camItemsCap3d = newCap;
        }
        visible = visible3d(vertices, instances, m / 20, &post, camItems3d, &coarse, &terrain);
        if (visibilityStats3d)
            fprintf(stderr, "3D submitted=%zu (incl HUD) visible=%zu coarse_grass=%zu coarse_terrain=%zu\n",
                    m / 20, visible, coarse, terrain);
        if (visible) wgpuQueueWriteBuffer(wgpuQueue, camObjBuf3d, 0, camItems3d, visible * 20 * sizeof(float));
    }

    wgpuQueueWriteBuffer(wgpuQueue, frameBuf3d, 0, frame, sizeof(frame));
    wgpuQueueWriteBuffer(wgpuQueue, lightsBuf3d, 0, lights, sizeof(lights));
    wgpuQueueWriteBuffer(wgpuQueue, postBuf3d, 0, &post, sizeof(post));

    WGPUTextureView targetView = NULL;
    WGPUTexture surfTex = NULL;
    int acq = acquireTargetView(&targetView, &surfTex);
    if (acq > 0) return 0;
    if (acq < 0) return report("3D drawable unavailable");

    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(wgpuDev, NULL);
    WGPUBindGroup shadowBG = makeShadowBG3d(objBuf3d, objCap3d);
    WGPUBindGroup sceneBG = makeSceneBG3d(camObjBuf3d, camObjCap3d);

    // Near & far shadow passes
    for (int farP = 0; farP <= 1; farP++) {
        WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
        ca.view = fluxV3d; ca.loadOp = WGPULoadOp_Clear; ca.storeOp = WGPUStoreOp_Store;
        WGPURenderPassDepthStencilAttachment da = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
        da.view = farP ? shadowFarV3d : shadowV3d;
        da.depthLoadOp = WGPULoadOp_Clear; da.depthStoreOp = WGPUStoreOp_Store;
        da.depthClearValue = 1.f;
        WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        rpd.colorAttachmentCount = farP ? 0 : 1;
        rpd.colorAttachments = farP ? NULL : &ca;
        rpd.depthStencilAttachment = &da;
        WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
        wgpuRenderPassEncoderSetPipeline(rp, farP ? castFar3d : cast3d);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, shadowBG, 0, NULL);
        if (farP) {
            if (farShadowCount)
                drawBatches3d(rp, shadowItems3d + nearShadowCount * 20, farShadowCount, nearShadowCount, false);
        } else {
            if (nearShadowCount)
                drawBatches3d(rp, shadowItems3d, nearShadowCount, 0, false);
        }
        wgpuRenderPassEncoderEnd(rp);
        wgpuRenderPassEncoderRelease(rp);
    }

    // Depth pre-pass for non-discarding geometry so hardware early-Z rejects
    // occluded fragments before the heavy surface/lacquer fragment shader runs.
    {
        WGPURenderPassDepthStencilAttachment da = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
        da.view = depthMSV3d;
        da.depthLoadOp = WGPULoadOp_Clear; da.depthStoreOp = WGPUStoreOp_Store;
        da.depthClearValue = 1.f;
        WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        rpd.colorAttachmentCount = 0; rpd.colorAttachments = NULL;
        rpd.depthStencilAttachment = &da;
        WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
        wgpuRenderPassEncoderSetPipeline(rp, depthPre3d);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, sceneBG, 0, NULL);
        if (visible) drawOpaqueBatches3d(rp, camItems3d, visible);
        wgpuRenderPassEncoderEnd(rp);
        wgpuRenderPassEncoderRelease(rp);
    }

    // Main HDR scene + sky pass (4x MSAA resolved to hdrV3d)
    {
        WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
        ca.view = colorMSV3d ? colorMSV3d : hdrV3d;
        ca.resolveTarget = colorMSV3d ? hdrV3d : NULL;
        ca.loadOp = WGPULoadOp_Clear;
        ca.storeOp = colorMSV3d ? WGPUStoreOp_Discard : WGPUStoreOp_Store;
        WGPURenderPassDepthStencilAttachment da = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
        da.view = depthMSV3d;
        da.depthLoadOp = WGPULoadOp_Load; da.depthStoreOp = WGPUStoreOp_Store;
        WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        rpd.colorAttachmentCount = 1; rpd.colorAttachments = &ca;
        rpd.depthStencilAttachment = &da;
        WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
        wgpuRenderPassEncoderSetPipeline(rp, focus ? lacquer3d : surface3d);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, sceneBG, 0, NULL);
        if (visible) drawBatches3d(rp, camItems3d, visible, 0, false);
        wgpuRenderPassEncoderSetPipeline(rp, sky3d);
        wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
        wgpuRenderPassEncoderEnd(rp);
        wgpuRenderPassEncoderRelease(rp);
    }

    // Resolve MSAA depth -> depthV3d (R32Float)
    {
        if (!depthResBG3d) {
            WGPUBindGroupEntry e = WGPU_BIND_GROUP_ENTRY_INIT;
            e.binding = 0; e.textureView = depthMSV3d;
            WGPUBindGroupDescriptor bgd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
            bgd.layout = depthResBGL3d; bgd.entryCount = 1; bgd.entries = &e;
            depthResBG3d = wgpuDeviceCreateBindGroup(wgpuDev, &bgd);
        }
        WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
        ca.view = depthV3d; ca.loadOp = WGPULoadOp_Clear; ca.storeOp = WGPUStoreOp_Store;
        WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        rpd.colorAttachmentCount = 1; rpd.colorAttachments = &ca;
        WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
        wgpuRenderPassEncoderSetPipeline(rp, depthRes3d);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, depthResBG3d, 0, NULL);
        wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
        wgpuRenderPassEncoderEnd(rp);
        wgpuRenderPassEncoderRelease(rp);
    }

    // Post-processing chain: resolve -> bloomDown -> blurH -> blurV -> film + HUD
    beginPostPass3d(enc, resolve3d, currentV3d, hdrV3d, depthV3d, historyV3d, NULL, false);
    beginPostPass3d(enc, bright3d, pingV3d, currentV3d, NULL, NULL, NULL, false);
    beginPostPass3d(enc, blur3d, pongV3d, pingV3d, NULL, NULL, blurAxisH3d, false);
    beginPostPass3d(enc, blur3d, pingV3d, pongV3d, NULL, NULL, blurAxisV3d, false);
    WGPURenderPassEncoder filmRP = beginPostPass3d(enc, film3d, toolsV3d ? previewV3d : targetView,
                                                   currentV3d, hdrV3d, pingV3d, NULL, true);
    wgpuRenderPassEncoderSetPipeline(filmRP, hud3d);
    wgpuRenderPassEncoderSetBindGroup(filmRP, 0, shadowBG, 0, NULL);
    if (hudCount)
        drawBatches3d(filmRP, shadowItems3d + (nearShadowCount + farShadowCount) * 20,
                      hudCount, nearShadowCount + farShadowCount, true);
    wgpuRenderPassEncoderEnd(filmRP);
    wgpuRenderPassEncoderRelease(filmRP);

    wgpuBindGroupRelease(shadowBG);
    wgpuBindGroupRelease(sceneBG);

    // Optional native tool surface overlay (Bloodfall replay editor)
    if (toolsV3d) {
        wgpuQueueWriteBuffer(wgpuQueue, toolRectBuf3d, 0, &previewRect3d, sizeof(previewRect3d));
        WGPUBindGroupEntry e[4];
        for (int i = 0; i < 4; ++i) { e[i] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT; e[i].binding = (uint32_t)i; }
        e[0].buffer = toolRectBuf3d; e[0].size = 16;
        e[1].textureView = previewV3d;
        e[2].textureView = toolsV3d;
        e[3].sampler = hdrLinSamp3d;
        WGPUBindGroupDescriptor bgd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
        bgd.layout = toolBGL3d; bgd.entryCount = 4; bgd.entries = e;
        WGPUBindGroup tbg = wgpuDeviceCreateBindGroup(wgpuDev, &bgd);
        WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
        ca.view = targetView; ca.loadOp = WGPULoadOp_Clear; ca.storeOp = WGPUStoreOp_Store;
        WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        rpd.colorAttachmentCount = 1; rpd.colorAttachments = &ca;
        WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
        wgpuRenderPassEncoderSetPipeline(rp, compositeTools3d);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, tbg, 0, NULL);
        wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
        wgpuRenderPassEncoderEnd(rp);
        wgpuRenderPassEncoderRelease(rp);
        wgpuBindGroupRelease(tbg);
        releaseTexAndView(&tools3d, &toolsV3d);
    }

    WGPUTexture tmpT = history3d; history3d = current3d; current3d = tmpT;
    WGPUTextureView tmpV = historyV3d; historyV3d = currentV3d; currentV3d = tmpV;
    previousVP3d = post.vp;
    previousTime3d = frame[35];
    previousEye3d = eye;
    previousForward3d = forward;
    sample3d++;
    return finishWgpuFrame(enc, targetView, surfTex);
}

int g2_draw3d(const float *vertices, size_t n, const float *instances, size_t m,
              const float *data, size_t len) {
    return encodeScene3d(false, vertices, n, instances, m, data, len, NULL);
}
int g2_ink3d(const float *vertices, size_t n, const float *instances, size_t m,
             const float *data, size_t len) {
    return encodeScene3d(true, vertices, n, instances, m, data, len, NULL);
}
int g2_lacquer3d(const float *vertices, size_t n, const float *instances, size_t m,
                 const float *data, size_t len, const float *focus, size_t k) {
    if (k != 4 || !(focus[3] > 0.f)) return report("lacquer3d expects a shadow focus and radius");
    return encodeScene3d(true, vertices, n, instances, m, data, len, focus);
}
