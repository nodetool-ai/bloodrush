// Dedicated WebGPU 3D pass chain (draw3d, ink3d, lacquer3d, post-processing, tool overlay).
#include "shaders3d.wgsl.inc"
#include "post3d.wgsl.inc"

typedef struct {
    g2_m4 vp, inverseVP, previousVP;
    g2_v4 eyeHistory, pixelLens, effects, display;
} Post3D;

#include "wgpu_terrain3d.inc"
#include "wgpu_culling3d.inc"

static WGPURenderPipeline reflectionPipe3d, reflectedSky3d, rainPipe3d;
static WGPUBindGroup reflectionBG3d;
static WGPUTexture mirror3d, mirrorDepth3d;
static WGPUTextureView mirrorV3d, mirrorDepthV3d;
static bool reflectionsEnabled3d;

static WGPUBindGroupLayout shadowBGL3d, sceneBGL3d, depthResBGL3d, postBGL3d, toolBGL3d;
static WGPURenderPipeline cast3d, castNearDepth3d, castFar3d, depthPre3d;
static WGPURenderPipeline surface3d, surfaceOpaque3d, ink3d, inkOpaque3d, lacquer3d, lacquerOpaque3d, lacquerFloor3d, lacquerScenery3d, sky3d, hud3d;
static WGPURenderPipeline depthRes3d, resolve3d, bright3d, blur3d, film3d, compositeTools3d;
static WGPUTexture flux3d, shadow3d, shadowFar3d, depth3d, hdr3d, colorMS3d, depthMS3d, displayMS3d;
static WGPUTexture history3d, current3d, ping3d, pong3d, preview3d, tools3d;
static WGPUTextureView fluxV3d, shadowV3d, shadowFarV3d, depthV3d, hdrV3d, colorMSV3d, depthMSV3d, displayMSV3d;
static WGPUTextureView historyV3d, currentV3d, pingV3d, pongV3d, previewV3d, toolsV3d;
static WGPUSampler cmpSamp3d, repeatSamp3d, hdrLinSamp3d;
static WGPUBuffer mesh3d, objBuf3d, camObjBuf3d, frameBuf3d, lightsBuf3d, postBuf3d;
static WGPUBuffer blurAxisH3d, blurAxisV3d, toolRectBuf3d;
static WGPUBindGroup depthResBG3d, shadowBG3d, sceneBG3d;
static WGPUBindGroup postResolveBG3d[2], postBrightBG3d[2], postBlurHBG3d, postBlurVBG3d, postFilmBG3d[2];
static uint64_t bgMeshGen3d;
static size_t bgObjCap3d, bgCamObjCap3d;
static uint32_t pingPongParity3d;
static size_t objCap3d, camObjCap3d;
static float *camItems3d, *camDiscard3d, *shadowItems3d;
static size_t camItemsCap3d, camDiscardCap3d, shadowItemsCap3d;
static uint32_t samples3d, width3d, height3d, pingW3d, pingH3d;
static g2_v4 previewRect3d;
static g2_m4 previousVP3d;
static unsigned sample3d;
static float previousTime3d;
static g2_v3 previousEye3d, previousForward3d;
static bool temporal3d, cinematic3d, visibilityStats3d, classic3d;
enum { ENV_FLOATS_3D = 28, FRAME_FLOATS_3D = 84 + ENV_FLOATS_3D };
// Matches render3d.Environment. Camera.uniforms without a suffix gets
// the same daylight response as an explicit Environment {}.
static const float daylight3d[ENV_FLOATS_3D] = {
    4.f, 3.46f, 2.8f, 1.f, .046f, .336f, .78f, .29f,
    .59f, .8f, .98f, .45f, .19f, .155f, .13f, 0.f,
    1.f, 1.f, 26.f, 0.f, 0.f, .065f, .12f, 0.f,
    .87f, .49f, 0.f, 1.f
};
static WGPUShaderModule sceneMod3d;

static const WGPUTextureFormat hdrFormat3d = WGPUTextureFormat_RGBA16Float;
static const WGPUTextureFormat zFormat3d = WGPUTextureFormat_Depth32Float;

static void releaseTexAndView(WGPUTexture *t, WGPUTextureView *v) {
    if (*v) { wgpuTextureViewRelease(*v); *v = NULL; }
    if (*t) { wgpuTextureRelease(*t); *t = NULL; }
}

static void invalidateCachedBGs3d(void) {
    if (shadowBG3d) { wgpuBindGroupRelease(shadowBG3d); shadowBG3d = NULL; }
    if (sceneBG3d) { wgpuBindGroupRelease(sceneBG3d); sceneBG3d = NULL; }
    if (reflectionBG3d) { wgpuBindGroupRelease(reflectionBG3d); reflectionBG3d = NULL; }
    for (int i = 0; i < 2; ++i) {
        if (postResolveBG3d[i]) { wgpuBindGroupRelease(postResolveBG3d[i]); postResolveBG3d[i] = NULL; }
        if (postBrightBG3d[i]) { wgpuBindGroupRelease(postBrightBG3d[i]); postBrightBG3d[i] = NULL; }
        if (postFilmBG3d[i]) { wgpuBindGroupRelease(postFilmBG3d[i]); postFilmBG3d[i] = NULL; }
    }
    if (postBlurHBG3d) { wgpuBindGroupRelease(postBlurHBG3d); postBlurHBG3d = NULL; }
    if (postBlurVBG3d) { wgpuBindGroupRelease(postBlurVBG3d); postBlurVBG3d = NULL; }
    bgMeshGen3d = 0;
    bgObjCap3d = bgCamObjCap3d = 0;
    pingPongParity3d = 0;
}

#include "wgpu_shafts3d.inc"

static void close3d(void) {
    closeShaftGrid3d();
    if (rainPipe3d) { wgpuRenderPipelineRelease(rainPipe3d); rainPipe3d = NULL; }
    if (reflectedSky3d) { wgpuRenderPipelineRelease(reflectedSky3d); reflectedSky3d = NULL; }
    if (reflectionPipe3d) { wgpuRenderPipelineRelease(reflectionPipe3d); reflectionPipe3d = NULL; }
    closeMaterials3d();
    invalidateCachedBGs3d();
    if (cast3d) { wgpuRenderPipelineRelease(cast3d); cast3d = NULL; }
    if (castNearDepth3d) { wgpuRenderPipelineRelease(castNearDepth3d); castNearDepth3d = NULL; }
    if (castFar3d) { wgpuRenderPipelineRelease(castFar3d); castFar3d = NULL; }
    if (depthPre3d) { wgpuRenderPipelineRelease(depthPre3d); depthPre3d = NULL; }
    if (surface3d) { wgpuRenderPipelineRelease(surface3d); surface3d = NULL; }
    if (surfaceOpaque3d) { wgpuRenderPipelineRelease(surfaceOpaque3d); surfaceOpaque3d = NULL; }
    if (ink3d) { wgpuRenderPipelineRelease(ink3d); ink3d = NULL; }
    if (inkOpaque3d) { wgpuRenderPipelineRelease(inkOpaque3d); inkOpaque3d = NULL; }
    if (lacquer3d) { wgpuRenderPipelineRelease(lacquer3d); lacquer3d = NULL; }
    if (lacquerOpaque3d) { wgpuRenderPipelineRelease(lacquerOpaque3d); lacquerOpaque3d = NULL; }
    if (lacquerFloor3d) { wgpuRenderPipelineRelease(lacquerFloor3d); lacquerFloor3d = NULL; }
    if (lacquerScenery3d) { wgpuRenderPipelineRelease(lacquerScenery3d); lacquerScenery3d = NULL; }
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
    releaseTexAndView(&mirror3d, &mirrorV3d);
    releaseTexAndView(&mirrorDepth3d, &mirrorDepthV3d);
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
    free(camDiscard3d); camDiscard3d = NULL;
    free(shadowItems3d); shadowItems3d = NULL;
    camItemsCap3d = camDiscardCap3d = shadowItemsCap3d = 0;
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
    if (prof.active) {
        WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;
        if (wgpuAdapterGetInfo(wgpuAdapter, &info) == WGPUStatus_Success) {
            fprintf(stderr, "wgpu-native adapter: %.*s %.*s\n",
                    (int)info.device.length, info.device.data ? info.device.data : "",
                    (int)info.description.length, info.description.data ? info.description.data : "");
            wgpuAdapterInfoFreeMembers(info);
        }
    }
    if (setupMaterials3d()) return 1;
    terrainEnabled3d = feature3d("G3_TERRAIN_LOD", true);
    visibilityStats3d = feature3d("G3_VISIBILITY", false);
    const char *quality = getenv("G3_QUALITY");
    classic3d = quality && !strcmp(quality, "classic");
    shaftsEnabled3d = feature3d("G3_SHAFTS", true);
    reflectionsEnabled3d = feature3d("G3_PLANAR", true);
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
        WGPUBindGroupLayoutEntry e[13];
        for (int i = 0; i < 13; ++i) {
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
        e[10].texture.sampleType = WGPUTextureSampleType_Float;
        e[10].texture.viewDimension = WGPUTextureViewDimension_2D;
        e[11].sampler.type = WGPUSamplerBindingType_Filtering;
        e[12].texture.sampleType = WGPUTextureSampleType_Float;
        e[12].texture.viewDimension = WGPUTextureViewDimension_2D;
        WGPUBindGroupLayoutDescriptor d = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
        d.entryCount = 13; d.entries = e;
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
    castNearDepth3d = makePipe3d(shadowBGL3d, shadowMod, "shadowNearVertex", NULL, 1, WGPUTextureFormat_Undefined, true, true, true, false);
    castFar3d = makePipe3d(shadowBGL3d, shadowMod, "shadowFarVertex", NULL, 1, WGPUTextureFormat_Undefined, true, true, true, false);
    depthPre3d = makePipe3d(sceneBGL3d, sceneMod3d, "depthPreVertex", NULL, samples3d, WGPUTextureFormat_Undefined, true, true, false, false);
    hud3d = makePipe3d(shadowBGL3d, shadowMod, "hudVertex", "hudFragment", samples3d, g2SurfaceFormat, false, false, false, true);
    surface3d = makePipe3d(sceneBGL3d, sceneMod3d, "surfaceVertex", "surfaceFragment", samples3d, hdrFormat3d, true, true, false, false);
    surfaceOpaque3d = makePipe3d(sceneBGL3d, sceneMod3d, "surfaceVertex", "surfaceOpaqueFragment", samples3d, hdrFormat3d, true, false, false, false);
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
    if (!cast3d || !castNearDepth3d || !castFar3d || !depthPre3d || !surface3d || !surfaceOpaque3d ||
        !sky3d || !hud3d || !depthRes3d || !resolve3d || !bright3d || !blur3d || !film3d || !compositeTools3d) return 1;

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
    bd.size = FRAME_FLOATS_3D * sizeof(float); frameBuf3d = wgpuDeviceCreateBuffer(wgpuDev, &bd);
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
    float fverts = (float)vertices;
    for (size_t i = 0; i < count; ++i) {
        const float *draw = records + i * 20 + 16;
        float first = draw[0], n = draw[1], kind = draw[2];
        size_t fi = (size_t)first, ni = (size_t)n;
        int ki = (int)kind;
        if (!(first >= 0.f && first <= fverts && n >= 3.f && fi + ni <= vertices) ||
            first != (float)fi || n != (float)ni || (ni % 3) ||
            !(kind >= 0.f && kind <= 28.f) || kind != (float)ki) return false;
        submitted += ni;
        if (submitted > 12000000) return false;
    }
    return true;
}

enum {
    PROF_PASS_SHADOW_NEAR = 0,
    PROF_PASS_SHADOW_FAR = 1,
    PROF_PASS_DEPTH_PRE = 2,
    PROF_PASS_SCENE = 3,
    PROF_PASS_HUD = 4
};

static inline void profRecordDraw3d(int passKind, uint32_t verts, uint32_t insts) {
    if (!prof.active) return;
    uint64_t tris = ((uint64_t)verts / 3ULL) * (uint64_t)insts;
    prof.cur.drawCalls++;
    prof.cur.trianglesTotal += tris;
    switch (passKind) {
        case PROF_PASS_SHADOW_NEAR: prof.cur.drawCallsShadowNear++; prof.cur.trianglesShadowNear += tris; break;
        case PROF_PASS_SHADOW_FAR:  prof.cur.drawCallsShadowFar++;  prof.cur.trianglesShadowFar += tris;  break;
        case PROF_PASS_DEPTH_PRE:   prof.cur.drawCallsDepthPre++;   prof.cur.trianglesDepthPre += tris;   break;
        case PROF_PASS_SCENE:       prof.cur.drawCallsScene++;      prof.cur.trianglesScene += tris;      break;
        case PROF_PASS_HUD:         prof.cur.drawCallsHud++;        prof.cur.trianglesHud += tris;        break;
        default: break;
    }
}

static inline int lacquerOpaqueTier3d(const float *r) {
    if (r[3] < 0.f) return 0; // character / special layer -> full lacquerOpaque3d
    int kind = (int)r[2];
    if (kind == 6) return 1; // wet courtyard floor (id == 5)
    if (kind == 3 || kind == 5 || kind == 7 || kind == 8) return 2; // stone/bark/grass/maple
    return 0;
}

static void drawLacquerOpaqueBatches3d(WGPURenderPassEncoder enc, const float *records, size_t count) {
    int curTier = -1;
    for (size_t i = 0; i < count; ) {
        const float *r = records + i * 20 + 16;
        int tier = lacquerOpaqueTier3d(r);
        size_t end = i + 1;
        while (end < count && records[end*20+16] == r[0] && records[end*20+17] == r[1] &&
               lacquerOpaqueTier3d(records + end*20 + 16) == tier) ++end;
        if (tier != curTier) {
            WGPURenderPipeline p = (tier == 1) ? lacquerFloor3d : (tier == 2 ? lacquerScenery3d : lacquerOpaque3d);
            wgpuRenderPassEncoderSetPipeline(enc, p);
            curTier = tier;
        }
        uint32_t vtx = (uint32_t)r[1], insts = (uint32_t)(end - i);
        wgpuRenderPassEncoderDraw(enc, vtx, insts, (uint32_t)r[0], (uint32_t)i);
        profRecordDraw3d(PROF_PASS_SCENE, vtx, insts);
        i = end;
    }
}

static void drawBatches3d(WGPURenderPassEncoder enc, const float *records, size_t count,
                          size_t baseInstance, bool hud, int passKind) {
    for (size_t i = 0; i < count; ) {
        const float *r = records + i * 20 + 16;
        size_t end = i + 1;
        while (end < count && records[end*20+16] == r[0] && records[end*20+17] == r[1] &&
               (records[end*20+18] == 1.f) == (r[2] == 1.f)) ++end;
        if ((r[2] == 1.f) == hud) {
            uint32_t vtx = (uint32_t)r[1], insts = (uint32_t)(end - i);
            wgpuRenderPassEncoderDraw(enc, vtx, insts,
                                      (uint32_t)r[0], (uint32_t)(baseInstance + i));
            profRecordDraw3d(passKind, vtx, insts);
        }
        i = end;
    }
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
    if (prof.active) prof.cur.bindGroupsCreated++;
    WGPUBindGroupEntry e[3];
    for (int i = 0; i < 3; ++i) { e[i] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT; e[i].binding = (uint32_t)i; }
    e[0].buffer = mesh3d; e[0].size = meshCap3d;
    e[1].buffer = objectsBuf; e[1].size = objBytes;
    e[2].buffer = frameBuf3d; e[2].size = FRAME_FLOATS_3D * sizeof(float);
    WGPUBindGroupDescriptor d = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    d.layout = shadowBGL3d; d.entryCount = 3; d.entries = e;
    return wgpuDeviceCreateBindGroup(wgpuDev, &d);
}

static WGPUBindGroup makeSceneBG3d(WGPUBuffer objectsBuf, size_t objBytes, bool reflected) {
    if (prof.active) prof.cur.bindGroupsCreated++;
    WGPUBindGroupEntry e[13];
    for (int i = 0; i < 13; ++i) { e[i] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT; e[i].binding = (uint32_t)i; }
    e[0].buffer = mesh3d; e[0].size = meshCap3d;
    e[1].buffer = objectsBuf; e[1].size = objBytes;
    e[2].buffer = frameBuf3d; e[2].size = FRAME_FLOATS_3D * sizeof(float);
    e[3].buffer = lightsBuf3d; e[3].size = 100 * sizeof(float);
    e[4].textureView = shadowV3d;
    e[5].textureView = shadowFarV3d;
    e[6].textureView = materials3dView;
    e[7].textureView = fluxV3d;
    e[8].sampler = cmpSamp3d;
    e[9].sampler = repeatSamp3d;
    // Never bind a sampled texture as its own render attachment.
    e[10].textureView = !reflected && mirrorV3d ? mirrorV3d : fluxV3d;
    e[11].sampler = hdrLinSamp3d;
    e[12].textureView = shaftGridV3d ? shaftGridV3d : fluxV3d;
    WGPUBindGroupDescriptor d = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    d.layout = sceneBGL3d; d.entryCount = 13; d.entries = e;
    return wgpuDeviceCreateBindGroup(wgpuDev, &d);
}

static WGPUBindGroup makePostBG3d(WGPUTextureView t0, WGPUTextureView t1, WGPUTextureView t2, WGPUBuffer axisBuf) {
    if (prof.active) prof.cur.bindGroupsCreated++;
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
    return wgpuDeviceCreateBindGroup(wgpuDev, &bgd);
}

static WGPURenderPassEncoder runPostPass3d(WGPUCommandEncoder enc, WGPURenderPipeline pipe,
    const char *profPassName, WGPUTextureView dest, WGPUBindGroup bg, bool keepOpen) {
    WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    ca.view = (pipe == film3d && displayMSV3d) ? displayMSV3d : dest;
    ca.resolveTarget = (pipe == film3d && displayMSV3d) ? dest : NULL;
    ca.loadOp = WGPULoadOp_Clear;
    ca.storeOp = (pipe == film3d && displayMSV3d) ? WGPUStoreOp_Discard : WGPUStoreOp_Store;
    WGPUPassTimestampWrites tw;
    WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    rpd.colorAttachmentCount = 1; rpd.colorAttachments = &ca;
    rpd.timestampWrites = profGpuPassWrites(profPassName, &tw);
    WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
    wgpuRenderPassEncoderSetPipeline(rp, pipe);
    wgpuRenderPassEncoderSetBindGroup(rp, 0, bg, 0, NULL);
    wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
    if (prof.active) { prof.cur.drawCalls++; prof.cur.trianglesTotal += 1; }
    if (!keepOpen) {
        wgpuRenderPassEncoderEnd(rp);
        wgpuRenderPassEncoderRelease(rp);
        return NULL;
    }
    return rp;
}

static int encodeScene3d(bool ink, const float *vertices, size_t n, const float *instances, size_t m,
                         const float *data, size_t len, const float *focus) {
    profImplicitFrameMark();
    profBeginC(focus ? "lacquer3d" : "draw3d");
    profBeginC("3d.validate");
    const float *env = daylight3d;
    if (!ink && len >= 44 + ENV_FLOATS_3D && len <= 140 + ENV_FLOATS_3D &&
        (len - 44 - ENV_FLOATS_3D) % 12 == 0) {
        len -= ENV_FLOATS_3D;
        env = data + len;
        bool valid = env[27] == 1.f && env[3] > 0.f && env[17] >= 0.f && env[17] <= 3.f;
        for (size_t j = 0; j < ENV_FLOATS_3D; ++j) valid = valid && isfinite(env[j]);
        if (!valid) { profEndC(); profEndC(); return report("invalid 3D environment"); }
    }
    bool okInput = !(!depth3d || n % 8 || m % 20 || n > 8 * 1000000 || m > 20 * 100000 ||
        len < 44 || len > 44 + 12 * 8 || (len - 44) % 12 ||
        !valid3d(instances, m / 20, n / 8));
    profEndC();
    if (!okInput) {
        profEndC();
        return report("invalid 3D mesh, instances or uniforms");
    }

    float frame[FRAME_FLOATS_3D] = {0};
    const bool enhanced = !ink && !classic3d;
    frame[82] = enhanced ? 1.f : 0.f;
    frame[83] = env == daylight3d ? 0.f : 1.f;
    memcpy(frame + 84, env, ENV_FLOATS_3D * sizeof(float));
    frame[80] = ink ? 1.f : 0.f;
    frame[81] = (float)customMatMask3d;
    memcpy(frame, data, 44 * sizeof(float));
    float lights[100] = {0};
    lights[0] = (float)((len - 44) / 12);
    memcpy(lights + 4, data + 44, (len - 44) * sizeof(float));
    frame[44] = (float)width3d;
    frame[45] = (float)height3d;
    frame[46] = frame[44] / frame[45];
    frame[47] = 0.f;
    if (enhanced) {
        for (size_t j = 44; j < len; j += 12) {
            const float *s = data + j + 8;
            if (s[0]*s[0] + s[1]*s[1] + s[2]*s[2] > .1f) { frame[47] = 1.f; break; }
        }
    }
    memcpy(frame + 48, data + 16, 16 * sizeof(float));
    if (focus) {
        if (!lacquer3d) {
            lacquer3d = makePipe3d(sceneBGL3d, sceneMod3d, "surfaceVertex", "lacquerFragment",
                                   samples3d, hdrFormat3d, true, true, false, false);
            lacquerOpaque3d = makePipe3d(sceneBGL3d, sceneMod3d, "surfaceVertex", "lacquerOpaqueFragment",
                                         samples3d, hdrFormat3d, true, false, false, false);
            lacquerFloor3d = makePipe3d(sceneBGL3d, sceneMod3d, "surfaceVertex", "lacquerFloorFragment",
                                        samples3d, hdrFormat3d, true, false, false, false);
            lacquerScenery3d = makePipe3d(sceneBGL3d, sceneMod3d, "surfaceVertex", "lacquerSceneryFragment",
                                          samples3d, hdrFormat3d, true, false, false, false);
            if (!lacquer3d || !lacquerOpaque3d || !lacquerFloor3d || !lacquerScenery3d) { profEndC(); return 1; }
        }
        focusShadow3d(frame + 16, focus);
    } else if (ink && !ink3d) {
        ink3d = makePipe3d(sceneBGL3d, sceneMod3d, "surfaceVertex", "inkFragment",
                           samples3d, hdrFormat3d, true, true, false, false);
        inkOpaque3d = makePipe3d(sceneBGL3d, sceneMod3d, "surfaceVertex", "inkOpaqueFragment",
                                 samples3d, hdrFormat3d, true, false, false, false);
        if (!ink3d || !inkOpaque3d) { profEndC(); return 1; }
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
    bool shafts = enhanced && shaftsEnabled3d && env[11] > 0.f && env[19] < .5f && frame[39] > 0.f;
    if (shafts && !setupShaftGrid3d()) { profEndC(); return report("3D scattering grid allocation failed"); }
    if (!shafts) frame[84+11] = 0.f;
    uint32_t rainfall = enhanced ? (uint32_t)(24576.f * fmaxf(0.f,fminf(1.f,env[23]))) : 0;
    if (rainfall && !rainPipe3d) {
        rainPipe3d = makePipe3d(sceneBGL3d, sceneMod3d, "rainVertex", "rainFragment",
                                 samples3d, hdrFormat3d, true, false, false, true);
        if (!rainPipe3d) { profEndC(); return report("3D rain pipeline failed"); }
    }
    Post3D post;
    memcpy(&post.vp, frame, sizeof(post.vp));
    post.inverseVP = m4_inverse(post.vp);
    post.previousVP = reuse ? previousVP3d : post.vp;
    post.eyeHistory = v4_make(frame[32], frame[33], frame[34], (reuse && temporal3d) ? 1.f : 0.f);
    post.pixelLens = v4_make(1.f / frame[44], 1.f / frame[45], frame[45] * .5f / fmaxf(frame[43], .001f), 0.f);
    post.display = v4_make(frame[82], env[3], env[22], env[23]);
    post.effects = v4_make(cinematic3d && reuse ? .85f : 0.f, cinematic3d ? 2.6f : 0.f, 1.f / pingW3d, 1.f / pingH3d);

    size_t objBytes = m ? m * sizeof(float) : 80;
    CullCounts3d cc;
    memset(&cc, 0, sizeof(cc));
    float *nearSlice = NULL, *farSlice = NULL, *hudSlice = NULL, *mirrorSlice = NULL;
    bool mirror = m && enhanced && reflectionsEnabled3d && frame[33] > env[26];
    if (m) {
        profBeginC("3d.mesh_update");
        bool meshOk = updateMeshBank3d(&mesh3d, vertices, n, instances, m / 20);
        profEndC();
        if (!meshOk) { profEndC(); return report("3D buffer allocation failed"); }
        invalidateMeshBoxes3d(lastUnchangedVerts3d);

        size_t instCount = m / 20;
        if (prof.active) prof.cur.instancesSubmitted = (uint32_t)instCount;
        if (mirror) {
            mirror = false;
            for (size_t j = 18; j < m; j += 20) {
                // Packed material is id + 1. Lakes and oceans always
                // request a reflection, roads and earth only when wet.
                int kind = (int)instances[j];
                if (kind == 22 || kind == 28 || (env[15] > .2f && kind >= 18 && kind <= 20)) {
                    mirror = true;
                    break;
                }
            }
        }
        size_t shadowScratchBytes = instCount * (mirror ? 4 : 3) * 20 * sizeof(float);
        if (shadowScratchBytes > shadowItemsCap3d) {
            size_t newCap = shadowScratchBytes + (shadowScratchBytes >> 1);
            float *next = (float *)realloc(shadowItems3d, newCap);
            if (!next) { profEndC(); return report("3D shadow visibility allocation failed"); }
            shadowItems3d = next;
            shadowItemsCap3d = newCap;
        }
        if (objBytes > camItemsCap3d) {
            size_t newCap = objBytes + (objBytes >> 1);
            float *next = (float *)realloc(camItems3d, newCap);
            if (!next) { profEndC(); return report("3D visibility allocation failed"); }
            camItems3d = next;
            camItemsCap3d = newCap;
        }
        if (objBytes > camDiscardCap3d) {
            size_t newCap = objBytes + (objBytes >> 1);
            float *next = (float *)realloc(camDiscard3d, newCap);
            if (!next) { profEndC(); return report("3D visibility allocation failed"); }
            camDiscard3d = next;
            camDiscardCap3d = newCap;
        }
        nearSlice = shadowItems3d;
        farSlice = shadowItems3d + instCount * 20;
        hudSlice = shadowItems3d + instCount * 2 * 20;
        if (mirror) mirrorSlice = hudSlice + instCount * 20;
        profBeginC("3d.cull_all");
        cc = cullAll3d(vertices, instances, instCount, &post, frame + 16, frame + 48,
                       camItems3d, camDiscard3d, nearSlice, farSlice, hudSlice, mirrorSlice, env[26]);
        profEndC();

        size_t visible = cc.camOpaqueCount + cc.camDiscardCount;
        if (mirror) {
            if (!reflectionPipe3d) {
                uint32_t rw = (width3d + 1) / 2, rh = (height3d + 1) / 2;
                mirror3d = makeTex2d(rw, rh, hdrFormat3d, 1, WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding);
                mirrorDepth3d = makeTex2d(rw, rh, zFormat3d, 1, WGPUTextureUsage_RenderAttachment);
                if (!mirror3d || !mirrorDepth3d) { profEndC(); return report("3D reflection target allocation failed"); }
                mirrorV3d = makeView2d(mirror3d, hdrFormat3d);
                mirrorDepthV3d = makeView2d(mirrorDepth3d, zFormat3d);
                reflectionPipe3d = makePipe3d(sceneBGL3d, sceneMod3d, "reflectedVertex", "reflectedFragment",
                                             1, hdrFormat3d, true, true, false, false);
                reflectedSky3d = makePipe3d(sceneBGL3d, sceneMod3d, "skyVertex", "reflectedSky",
                                             1, hdrFormat3d, true, false, false, false);
                if (!reflectionPipe3d || !reflectedSky3d) { profEndC(); return report("3D reflection pipeline failed"); }
                invalidateCachedBGs3d();
            }
            objBytes += cc.mirrorCount * 80;
            frame[83] = 2.f;
        }
        if (prof.active) {
            prof.cur.instancesVisible = (uint32_t)visible;
            prof.cur.instancesShadowNear = (uint32_t)cc.nearShadowCount;
            prof.cur.instancesShadowFar = (uint32_t)cc.farShadowCount;
            prof.cur.instancesHud = (uint32_t)cc.hudCount;
            prof.cur.lodGrassCoarse = (uint32_t)cc.lodGrass;
            prof.cur.lodTerrainCoarse = (uint32_t)cc.lodTerrain;
        }
        if (visibilityStats3d)
            fprintf(stderr, "3D submitted=%zu (incl HUD) visible=%zu (opaque=%zu discard=%zu) coarse_grass=%zu coarse_terrain=%zu\n",
                    instCount, visible, cc.camOpaqueCount, cc.camDiscardCount, cc.lodGrass, cc.lodTerrain);

        size_t packedCount = cc.nearShadowCount + cc.farShadowCount + cc.hudCount;
        size_t packedBytes = packedCount ? packedCount * 20 * sizeof(float) : 80;
        if (packedBytes > objCap3d) {
            if (objBuf3d) wgpuBufferRelease(objBuf3d);
            size_t newCap = packedBytes + (packedBytes >> 1);
            WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
            bd.size = newCap; bd.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
            objBuf3d = wgpuDeviceCreateBuffer(wgpuDev, &bd);
            objCap3d = newCap;
            if (prof.active) prof.cur.bufferReallocs++;
        }
        if (objBytes > camObjCap3d) {
            if (camObjBuf3d) wgpuBufferRelease(camObjBuf3d);
            size_t newCap = objBytes + (objBytes >> 1);
            WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
            bd.size = newCap; bd.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
            camObjBuf3d = wgpuDeviceCreateBuffer(wgpuDev, &bd);
            camObjCap3d = newCap;
            if (prof.active) prof.cur.bufferReallocs++;
        }
        if (!mesh3d || !objBuf3d || !camObjBuf3d) { profEndC(); return report("3D buffer allocation failed"); }
        // Direct slice uploads eliminate ~1.2 MB/frame of CPU memmove/memcpy packing.
        if (cc.nearShadowCount)
            wgpuQueueWriteBuffer(wgpuQueue, objBuf3d, 0, nearSlice, cc.nearShadowCount * 80);
        if (cc.farShadowCount)
            wgpuQueueWriteBuffer(wgpuQueue, objBuf3d, cc.nearShadowCount * 80, farSlice, cc.farShadowCount * 80);
        if (cc.hudCount)
            wgpuQueueWriteBuffer(wgpuQueue, objBuf3d, (cc.nearShadowCount + cc.farShadowCount) * 80, hudSlice, cc.hudCount * 80);
        if (packedCount && prof.active) {
            prof.cur.uploadBytes += packedBytes;
            prof.cur.uploadBytesInstances += packedBytes;
        }
        if (cc.camOpaqueCount)
            wgpuQueueWriteBuffer(wgpuQueue, camObjBuf3d, 0, camItems3d, cc.camOpaqueCount * 80);
        if (cc.camDiscardCount)
            wgpuQueueWriteBuffer(wgpuQueue, camObjBuf3d, cc.camOpaqueCount * 80, camDiscard3d, cc.camDiscardCount * 80);
        if (cc.mirrorCount)
            wgpuQueueWriteBuffer(wgpuQueue, camObjBuf3d, visible * 80, mirrorSlice, cc.mirrorCount * 80);
        if ((visible || cc.mirrorCount) && prof.active) {
            size_t visBytes = (visible + cc.mirrorCount) * 80;
            prof.cur.uploadBytes += visBytes;
            prof.cur.uploadBytesInstances += visBytes;
        }
    } else if (!mesh3d) {
        float dummyV[24] = {0};
        if (!updateMeshBank3d(&mesh3d, dummyV, 24, NULL, 0)) {
            profEndC();
            return report("3D buffer allocation failed");
        }
        WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
        bd.size = 80; bd.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
        objBuf3d = wgpuDeviceCreateBuffer(wgpuDev, &bd);
        camObjBuf3d = wgpuDeviceCreateBuffer(wgpuDev, &bd);
        objCap3d = camObjCap3d = 80;
    }

    profBeginC("3d.upload_uniforms");
    wgpuQueueWriteBuffer(wgpuQueue, frameBuf3d, 0, frame, sizeof(frame));
    wgpuQueueWriteBuffer(wgpuQueue, lightsBuf3d, 0, lights, sizeof(lights));
    wgpuQueueWriteBuffer(wgpuQueue, postBuf3d, 0, &post, sizeof(post));
    if (prof.active) {
        size_t uBytes = sizeof(frame) + sizeof(lights) + sizeof(post);
        prof.cur.uploadBytes += uBytes;
        prof.cur.uploadBytesUniforms += uBytes;
    }
    profEndC();

    WGPUTextureView targetView = NULL;
    WGPUTexture surfTex = NULL;
    uint64_t acqT0 = prof.active ? profNowNS() : 0;
    profBeginC("3d.acquire_surface");
    int acq = acquireTargetView(&targetView, &surfTex);
    profEndC();
    if (prof.active && !capturePath) prof.cur.presentWaitNS += (profNowNS() - acqT0);
    if (acq > 0) { profEndC(); return 0; }
    if (acq < 0) { profEndC(); return report("3D drawable unavailable"); }

    // Ensure persistent cached bind groups (rebuilt only if mesh/instance buffers grow).
    if (!shadowBG3d || !sceneBG3d || bgMeshGen3d != meshBufferGen3d ||
        bgObjCap3d != objCap3d || bgCamObjCap3d != camObjCap3d) {
        if (shadowBG3d) wgpuBindGroupRelease(shadowBG3d);
        if (sceneBG3d) wgpuBindGroupRelease(sceneBG3d);
        shadowBG3d = makeShadowBG3d(objBuf3d, objCap3d);
        if (reflectionBG3d) wgpuBindGroupRelease(reflectionBG3d);
        sceneBG3d = makeSceneBG3d(camObjBuf3d, camObjCap3d, false);
        reflectionBG3d = mirrorV3d ? makeSceneBG3d(camObjBuf3d, camObjCap3d, true) : NULL;
        bgMeshGen3d = meshBufferGen3d;
        bgObjCap3d = objCap3d;
        bgCamObjCap3d = camObjCap3d;
    }
    uint32_t parity = pingPongParity3d & 1u;
    if (!postResolveBG3d[parity]) {
        postResolveBG3d[parity] = makePostBG3d(hdrV3d, depthV3d, historyV3d, NULL);
        postBrightBG3d[parity] = makePostBG3d(currentV3d, NULL, NULL, NULL);
        postFilmBG3d[parity] = makePostBG3d(currentV3d, hdrV3d, pingV3d, NULL);
    }
    if (!postBlurHBG3d) {
        postBlurHBG3d = makePostBG3d(pingV3d, NULL, NULL, blurAxisH3d);
        postBlurVBG3d = makePostBG3d(pongV3d, NULL, NULL, blurAxisV3d);
    }

    profBeginGpuFrame();
    profBeginC("3d.encode_passes");
    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(wgpuDev, NULL);

    // Near & far shadow passes (ink/lacquer never reads RSM fluxTex -> depth-only near shadow!)
    for (int farP = 0; farP <= 1; farP++) {
        bool wantFlux = (!farP && !ink);
        WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
        ca.view = fluxV3d; ca.loadOp = WGPULoadOp_Clear; ca.storeOp = WGPUStoreOp_Store;
        WGPURenderPassDepthStencilAttachment da = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
        da.view = farP ? shadowFarV3d : shadowV3d;
        da.depthLoadOp = WGPULoadOp_Clear; da.depthStoreOp = WGPUStoreOp_Store;
        da.depthClearValue = 1.f;
        WGPUPassTimestampWrites tw;
        WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        rpd.colorAttachmentCount = wantFlux ? 1 : 0;
        rpd.colorAttachments = wantFlux ? &ca : NULL;
        rpd.depthStencilAttachment = &da;
        rpd.timestampWrites = profGpuPassWrites(farP ? "gpu.shadow_far" : "gpu.shadow_near", &tw);
        WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
        wgpuRenderPassEncoderSetPipeline(rp, farP ? castFar3d : (wantFlux ? cast3d : castNearDepth3d));
        wgpuRenderPassEncoderSetBindGroup(rp, 0, shadowBG3d, 0, NULL);
        if (farP) {
            if (cc.farShadowCount)
                drawBatches3d(rp, farSlice, cc.farShadowCount,
                              cc.nearShadowCount, false, PROF_PASS_SHADOW_FAR);
        } else {
            if (cc.nearShadowCount)
                drawBatches3d(rp, nearSlice, cc.nearShadowCount, 0, false, PROF_PASS_SHADOW_NEAR);
        }
        wgpuRenderPassEncoderEnd(rp);
        wgpuRenderPassEncoderRelease(rp);
    }

    if (shafts) fillShaftGrid3d(enc);

    if (mirror) {
        WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
        ca.view = mirrorV3d;
        ca.loadOp = WGPULoadOp_Clear; ca.storeOp = WGPUStoreOp_Store;
        ca.clearValue = (WGPUColor){0,0,0,0};
        WGPURenderPassDepthStencilAttachment da = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
        da.view = mirrorDepthV3d;
        da.depthLoadOp = WGPULoadOp_Clear; da.depthStoreOp = WGPUStoreOp_Discard;
        da.depthClearValue = 1.f;
        WGPUPassTimestampWrites tw;
        WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        rpd.colorAttachmentCount = 1; rpd.colorAttachments = &ca;
        rpd.depthStencilAttachment = &da;
        rpd.timestampWrites = profGpuPassWrites("gpu.reflection", &tw);
        WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, reflectionBG3d, 0, NULL);
        wgpuRenderPassEncoderSetPipeline(rp, reflectionPipe3d);
        drawBatches3d(rp, mirrorSlice, cc.mirrorCount, cc.camOpaqueCount + cc.camDiscardCount, false, PROF_PASS_SCENE);
        wgpuRenderPassEncoderSetPipeline(rp, reflectedSky3d);
        wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
        profRecordDraw3d(PROF_PASS_SCENE, 3, 1);
        wgpuRenderPassEncoderEnd(rp);
        wgpuRenderPassEncoderRelease(rp);
    }

    // Depth pre-pass for ALL opaque geometry (including distant fadeNear > 0 promoted to opaque!)
    {
        WGPURenderPassDepthStencilAttachment da = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
        da.view = depthMSV3d;
        da.depthLoadOp = WGPULoadOp_Clear; da.depthStoreOp = WGPUStoreOp_Store;
        da.depthClearValue = 1.f;
        WGPUPassTimestampWrites tw;
        WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        rpd.colorAttachmentCount = 0; rpd.colorAttachments = NULL;
        rpd.depthStencilAttachment = &da;
        rpd.timestampWrites = profGpuPassWrites("gpu.depth_prepass", &tw);
        WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
        wgpuRenderPassEncoderSetPipeline(rp, depthPre3d);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, sceneBG3d, 0, NULL);
        if (cc.camOpaqueCount)
            drawBatches3d(rp, camItems3d, cc.camOpaqueCount, 0, false, PROF_PASS_DEPTH_PRE);
        wgpuRenderPassEncoderEnd(rp);
        wgpuRenderPassEncoderRelease(rp);
    }

    // Main HDR scene + sky pass (4x MSAA resolved to hdrV3d).
    // Opaque batches draw first with discard-free pipeline -> 100% Hardware Early-Z!
    {
        WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
        ca.view = colorMSV3d ? colorMSV3d : hdrV3d;
        ca.resolveTarget = colorMSV3d ? hdrV3d : NULL;
        ca.loadOp = WGPULoadOp_Clear;
        ca.storeOp = colorMSV3d ? WGPUStoreOp_Discard : WGPUStoreOp_Store;
        WGPURenderPassDepthStencilAttachment da = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
        da.view = depthMSV3d;
        da.depthLoadOp = WGPULoadOp_Load; da.depthStoreOp = WGPUStoreOp_Store;
        WGPUPassTimestampWrites tw;
        WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        rpd.colorAttachmentCount = 1; rpd.colorAttachments = &ca;
        rpd.depthStencilAttachment = &da;
        rpd.timestampWrites = profGpuPassWrites("gpu.scene_hdr", &tw);
        WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, sceneBG3d, 0, NULL);
        if (cc.camOpaqueCount) {
            if (focus) {
                drawLacquerOpaqueBatches3d(rp, camItems3d, cc.camOpaqueCount);
            } else {
                wgpuRenderPassEncoderSetPipeline(rp, ink ? inkOpaque3d : surfaceOpaque3d);
                drawBatches3d(rp, camItems3d, cc.camOpaqueCount, 0, false, PROF_PASS_SCENE);
            }
        }
        if (cc.camDiscardCount) {
            wgpuRenderPassEncoderSetPipeline(rp, focus ? lacquer3d : (ink ? ink3d : surface3d));
            drawBatches3d(rp, camDiscard3d, cc.camDiscardCount,
                          cc.camOpaqueCount, false, PROF_PASS_SCENE);
        }
        wgpuRenderPassEncoderSetPipeline(rp, sky3d);
        wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
        if (prof.active) { prof.cur.drawCalls++; prof.cur.trianglesTotal += 1; }
        if (rainfall) {
            wgpuRenderPassEncoderSetPipeline(rp, rainPipe3d);
            wgpuRenderPassEncoderDraw(rp, 6, rainfall, 0, 0);
            profRecordDraw3d(PROF_PASS_SCENE, 6, rainfall);
        }
        wgpuRenderPassEncoderEnd(rp);
        wgpuRenderPassEncoderRelease(rp);
    }

    // Resolve MSAA depth -> depthV3d (R32Float)
    {
        if (!depthResBG3d) {
            if (prof.active) prof.cur.bindGroupsCreated++;
            WGPUBindGroupEntry e = WGPU_BIND_GROUP_ENTRY_INIT;
            e.binding = 0; e.textureView = depthMSV3d;
            WGPUBindGroupDescriptor bgd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
            bgd.layout = depthResBGL3d; bgd.entryCount = 1; bgd.entries = &e;
            depthResBG3d = wgpuDeviceCreateBindGroup(wgpuDev, &bgd);
        }
        WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
        ca.view = depthV3d; ca.loadOp = WGPULoadOp_Clear; ca.storeOp = WGPUStoreOp_Store;
        WGPUPassTimestampWrites tw;
        WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        rpd.colorAttachmentCount = 1; rpd.colorAttachments = &ca;
        rpd.timestampWrites = profGpuPassWrites("gpu.depth_resolve", &tw);
        WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
        wgpuRenderPassEncoderSetPipeline(rp, depthRes3d);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, depthResBG3d, 0, NULL);
        wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
        if (prof.active) { prof.cur.drawCalls++; prof.cur.trianglesTotal += 1; }
        wgpuRenderPassEncoderEnd(rp);
        wgpuRenderPassEncoderRelease(rp);
    }

    // Post-processing chain: resolve -> bloomDown -> blurH -> blurV -> film + HUD (0 BindGroup allocs!)
    runPostPass3d(enc, resolve3d, "gpu.post_resolve", currentV3d, postResolveBG3d[parity], false);
    runPostPass3d(enc, bright3d, "gpu.bloom_down", pingV3d, postBrightBG3d[parity], false);
    runPostPass3d(enc, blur3d, "gpu.bloom_blur_h", pongV3d, postBlurHBG3d, false);
    runPostPass3d(enc, blur3d, "gpu.bloom_blur_v", pingV3d, postBlurVBG3d, false);
    WGPURenderPassEncoder filmRP = runPostPass3d(enc, film3d, "gpu.film_hud",
                                                 toolsV3d ? previewV3d : targetView,
                                                 postFilmBG3d[parity], true);
    wgpuRenderPassEncoderSetPipeline(filmRP, hud3d);
    wgpuRenderPassEncoderSetBindGroup(filmRP, 0, shadowBG3d, 0, NULL);
    if (cc.hudCount)
        drawBatches3d(filmRP, hudSlice,
                      cc.hudCount, cc.nearShadowCount + cc.farShadowCount, true, PROF_PASS_HUD);
    wgpuRenderPassEncoderEnd(filmRP);
    wgpuRenderPassEncoderRelease(filmRP);

    // Optional native tool surface overlay (Bloodfall replay editor)
    if (toolsV3d) {
        if (prof.active) prof.cur.bindGroupsCreated++;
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
        WGPUPassTimestampWrites tw;
        WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        rpd.colorAttachmentCount = 1; rpd.colorAttachments = &ca;
        rpd.timestampWrites = profGpuPassWrites("gpu.tool_composite", &tw);
        WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
        wgpuRenderPassEncoderSetPipeline(rp, compositeTools3d);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, tbg, 0, NULL);
        wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
        wgpuRenderPassEncoderEnd(rp);
        wgpuRenderPassEncoderRelease(rp);
        wgpuBindGroupRelease(tbg);
        releaseTexAndView(&tools3d, &toolsV3d);
    }
    profEndC(); // 3d.encode_passes

    WGPUTexture tmpT = history3d; history3d = current3d; current3d = tmpT;
    WGPUTextureView tmpV = historyV3d; historyV3d = currentV3d; currentV3d = tmpV;
    pingPongParity3d ^= 1u;
    previousVP3d = post.vp;
    previousTime3d = frame[35];
    previousEye3d = eye;
    previousForward3d = forward;
    sample3d++;
    int res = finishWgpuFrame(enc, targetView, surfTex);
    profEndC(); // lacquer3d / draw3d
    return res;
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
