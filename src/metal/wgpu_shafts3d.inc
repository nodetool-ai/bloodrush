// The directional scattering grid is shared by all fragments, including
// water and foliage. Allocate it on first use and keep it across frames.
static WGPUComputePipeline shaftPipe3d;
static WGPUBindGroup shaftBG3d;
static WGPUTexture shaftGrid3d;
static WGPUTextureView shaftGridV3d;
static bool shaftsEnabled3d;

static void closeShaftGrid3d(void) {
    if (shaftPipe3d) { wgpuComputePipelineRelease(shaftPipe3d); shaftPipe3d = NULL; }
    if (shaftBG3d) { wgpuBindGroupRelease(shaftBG3d); shaftBG3d = NULL; }
    releaseTexAndView(&shaftGrid3d, &shaftGridV3d);
}

static bool setupShaftGrid3d(void) {
    if (shaftBG3d) return true;
    WGPUComputePipelineDescriptor cpd = WGPU_COMPUTE_PIPELINE_DESCRIPTOR_INIT;
    cpd.compute.module = sceneMod3d;
    cpd.compute.entryPoint = strView("fillShaftGrid");
    shaftPipe3d = wgpuDeviceCreateComputePipeline(wgpuDev, &cpd);
    if (!shaftPipe3d) return false;
    shaftGrid3d = makeTex2d(4 * pingW3d, 2 * pingH3d, hdrFormat3d, 1,
                            WGPUTextureUsage_TextureBinding | WGPUTextureUsage_StorageBinding);
    if (!shaftGrid3d) { closeShaftGrid3d(); return false; }
    shaftGridV3d = makeView2d(shaftGrid3d, hdrFormat3d);
    WGPUBindGroupLayout layout = wgpuComputePipelineGetBindGroupLayout(shaftPipe3d, 0);
    WGPUBindGroupEntry e[5];
    for (int j = 0; j < 5; j++) e[j] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT;
    e[0].binding = 2;  e[0].buffer = frameBuf3d; e[0].size = FRAME_FLOATS_3D * sizeof(float);
    e[1].binding = 4;  e[1].textureView = shadowV3d;
    e[2].binding = 5;  e[2].textureView = shadowFarV3d;
    e[3].binding = 8;  e[3].sampler = cmpSamp3d;
    e[4].binding = 13; e[4].textureView = shaftGridV3d;
    WGPUBindGroupDescriptor d = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    d.layout = layout; d.entryCount = 5; d.entries = e;
    shaftBG3d = wgpuDeviceCreateBindGroup(wgpuDev, &d);
    wgpuBindGroupLayoutRelease(layout);
    if (!shaftBG3d) { closeShaftGrid3d(); return false; }
    if (prof.active) prof.cur.bindGroupsCreated++;
    invalidateCachedBGs3d();
    return true;
}

static void fillShaftGrid3d(WGPUCommandEncoder enc) {
    WGPUPassTimestampWrites tw;
    WGPUComputePassDescriptor d = WGPU_COMPUTE_PASS_DESCRIPTOR_INIT;
    d.timestampWrites = profGpuPassWrites("gpu.sun_shafts", &tw);
    WGPUComputePassEncoder cp = wgpuCommandEncoderBeginComputePass(enc, &d);
    wgpuComputePassEncoderSetPipeline(cp, shaftPipe3d);
    wgpuComputePassEncoderSetBindGroup(cp, 0, shaftBG3d, 0, NULL);
    wgpuComputePassEncoderDispatchWorkgroups(cp, (pingW3d + 7) / 8, (pingH3d + 7) / 8, 1);
    wgpuComputePassEncoderEnd(cp);
    wgpuComputePassEncoderRelease(cp);
}
