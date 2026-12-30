// 31-slice 256x256 mipmapped RGBA8 material array + GPU mipmap generator.
// Slices 0..9: height/normal/roughness; 10: sky probe; 11..20: albedo+emissive; 21..30: ORM+height.

static WGPUTexture materials3d;
static WGPUTextureView materials3dView;
static uint32_t customMatMask3d;
static WGPURenderPipeline mipPipe;
static WGPUBindGroupLayout mipBGL;
static WGPUSampler mipSampler;

static const char *mipWGSL =
"@vertex fn vs(@builtin(vertex_index) id: u32) -> @builtin(position) vec4<f32> {\n"
"    let x = select(-1.0, 3.0, id == 1u);\n"
"    let y = select(-1.0, 3.0, id == 2u);\n"
"    return vec4<f32>(x, y, 0.0, 1.0);\n"
"}\n"
"@group(0) @binding(0) var srcTex: texture_2d<f32>;\n"
"@group(0) @binding(1) var srcSamp: sampler;\n"
"@fragment fn fs(@builtin(position) p: vec4<f32>) -> @location(0) vec4<f32> {\n"
"    let sz = vec2<f32>(textureDimensions(srcTex, 0)) * 0.5;\n"
"    let uv = p.xy / max(sz, vec2<f32>(1.0));\n"
"    return textureSampleLevel(srcTex, srcSamp, uv, 0.0);\n"
"}\n";

static void closeMaterials3d(void) {
    customMatMask3d = 0;
    if (materials3dView) { wgpuTextureViewRelease(materials3dView); materials3dView = NULL; }
    if (materials3d) { wgpuTextureRelease(materials3d); materials3d = NULL; }
    if (mipPipe) { wgpuRenderPipelineRelease(mipPipe); mipPipe = NULL; }
    if (mipBGL) { wgpuBindGroupLayoutRelease(mipBGL); mipBGL = NULL; }
    if (mipSampler) { wgpuSamplerRelease(mipSampler); mipSampler = NULL; }
}

static int ensureMipPipeline(void) {
    if (mipPipe) return 0;
    WGPUShaderModule mod = makeShaderWGSL(mipWGSL, "mipmap");
    if (!mod) return 1;
    WGPUBindGroupLayoutEntry e[2];
    e[0] = (WGPUBindGroupLayoutEntry)WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
    e[0].binding = 0; e[0].visibility = WGPUShaderStage_Fragment;
    e[0].texture.sampleType = WGPUTextureSampleType_Float;
    e[0].texture.viewDimension = WGPUTextureViewDimension_2D;
    e[1] = (WGPUBindGroupLayoutEntry)WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
    e[1].binding = 1; e[1].visibility = WGPUShaderStage_Fragment;
    e[1].sampler.type = WGPUSamplerBindingType_Filtering;
    WGPUBindGroupLayoutDescriptor bgld = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
    bgld.entryCount = 2; bgld.entries = e;
    mipBGL = wgpuDeviceCreateBindGroupLayout(wgpuDev, &bgld);
    WGPUPipelineLayoutDescriptor pld = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    pld.bindGroupLayoutCount = 1; pld.bindGroupLayouts = &mipBGL;
    WGPUPipelineLayout pl = wgpuDeviceCreatePipelineLayout(wgpuDev, &pld);
    WGPUColorTargetState ct = WGPU_COLOR_TARGET_STATE_INIT;
    ct.format = WGPUTextureFormat_RGBA8Unorm;
    WGPUFragmentState fs = WGPU_FRAGMENT_STATE_INIT;
    fs.module = mod; fs.entryPoint = strView("fs");
    fs.targetCount = 1; fs.targets = &ct;
    WGPURenderPipelineDescriptor rpd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    rpd.layout = pl;
    rpd.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    rpd.vertex.module = mod; rpd.vertex.entryPoint = strView("vs");
    rpd.fragment = &fs;
    mipPipe = wgpuDeviceCreateRenderPipeline(wgpuDev, &rpd);
    wgpuPipelineLayoutRelease(pl);
    wgpuShaderModuleRelease(mod);
    WGPUSamplerDescriptor sd = WGPU_SAMPLER_DESCRIPTOR_INIT;
    sd.addressModeU = sd.addressModeV = WGPUAddressMode_ClampToEdge;
    sd.minFilter = sd.magFilter = WGPUFilterMode_Linear;
    mipSampler = wgpuDeviceCreateSampler(wgpuDev, &sd);
    return (mipPipe && mipSampler) ? 0 : 1;
}

static void generateMipSlice(WGPUCommandEncoder enc, WGPUTexture tex, uint32_t slice, uint32_t mipCount) {
    if (!mipPipe) return;
    for (uint32_t level = 1; level < mipCount; ++level) {
        WGPUTextureViewDescriptor svd = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
        svd.format = WGPUTextureFormat_RGBA8Unorm;
        svd.dimension = WGPUTextureViewDimension_2D;
        svd.baseMipLevel = level - 1; svd.mipLevelCount = 1;
        svd.baseArrayLayer = slice; svd.arrayLayerCount = 1;
        WGPUTextureView srcV = wgpuTextureCreateView(tex, &svd);
        svd.baseMipLevel = level;
        WGPUTextureView dstV = wgpuTextureCreateView(tex, &svd);

        WGPUBindGroupEntry bge[2];
        bge[0] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT;
        bge[0].binding = 0; bge[0].textureView = srcV;
        bge[1] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT;
        bge[1].binding = 1; bge[1].sampler = mipSampler;
        WGPUBindGroupDescriptor bgd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
        bgd.layout = mipBGL; bgd.entryCount = 2; bgd.entries = bge;
        WGPUBindGroup bg = wgpuDeviceCreateBindGroup(wgpuDev, &bgd);

        WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
        ca.view = dstV;
        ca.loadOp = WGPULoadOp_Clear;
        ca.storeOp = WGPUStoreOp_Store;
        WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        rpd.colorAttachmentCount = 1; rpd.colorAttachments = &ca;
        WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
        wgpuRenderPassEncoderSetPipeline(rp, mipPipe);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, bg, 0, NULL);
        wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
        wgpuRenderPassEncoderEnd(rp);
        wgpuRenderPassEncoderRelease(rp);
        wgpuBindGroupRelease(bg);
        wgpuTextureViewRelease(srcV);
        wgpuTextureViewRelease(dstV);
    }
}

static float tileNoise(int x, int y, int period) {
    unsigned h = (unsigned)(x & (period - 1)) * 374761393u + (unsigned)(y & (period - 1)) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)(h ^ (h >> 16)) / 4294967296.f;
}
static float octave(float u, float v, int period) {
    float x = u * period, y = v * period;
    int a = (int)floorf(x), b = (int)floorf(y);
    float s = x - a, t = y - b;
    s *= s * (3.f - 2.f * s);
    t *= t * (3.f - 2.f * t);
    return (1.f - t) * ((1.f - s) * tileNoise(a, b, period) + s * tileNoise(a + 1, b, period))
         + t * ((1.f - s) * tileNoise(a, b + 1, period) + s * tileNoise(a + 1, b + 1, period));
}
static uint8_t channel3d(float x) { return (uint8_t)(255.f * fminf(1.f, fmaxf(0.f, x))); }

static void uploadMatSlice(uint32_t slice, const uint8_t *rgba) {
    WGPUTexelCopyTextureInfo dst = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    dst.texture = materials3d;
    dst.mipLevel = 0;
    dst.origin = (WGPUOrigin3D){0, 0, slice};
    WGPUTexelCopyBufferLayout layout = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
    layout.bytesPerRow = 256 * 4;
    layout.rowsPerImage = 256;
    WGPUExtent3D ext = {256, 256, 1};
    wgpuQueueWriteTexture(wgpuQueue, &dst, rgba, 256 * 256 * 4, &layout, &ext);
}

static int setupMaterials3d(void) {
    enum { N = 256, MIPS = 9 };
    if (ensureMipPipeline()) return report("mipmap pipeline creation failed");
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.dimension = WGPUTextureDimension_2D;
    td.size = (WGPUExtent3D){N, N, 31};
    td.mipLevelCount = MIPS;
    td.sampleCount = 1;
    td.format = WGPUTextureFormat_RGBA8Unorm;
    td.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst | WGPUTextureUsage_RenderAttachment;
    materials3d = wgpuDeviceCreateTexture(wgpuDev, &td);
    if (!materials3d) return report("3D material texture allocation failed");
    WGPUTextureViewDescriptor vd = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
    vd.format = WGPUTextureFormat_RGBA8Unorm;
    vd.dimension = WGPUTextureViewDimension_2DArray;
    vd.baseMipLevel = 0; vd.mipLevelCount = MIPS;
    vd.baseArrayLayer = 0; vd.arrayLayerCount = 31;
    materials3dView = wgpuTextureCreateView(materials3d, &vd);

    uint8_t *rgba = (uint8_t *)malloc(N * N * 4);
    uint8_t *map = (uint8_t *)malloc(N * N * 4);
    float *height = (float *)malloc(N * N * sizeof(float));
    if (!rgba || !map || !height) { free(rgba); free(map); free(height); return 1; }
    const float roughness[] = {.75f,.89f,.76f,.22f,.62f,.12f,.8f,.58f,.84f,.65f};
    for (int k = 0; k <= 10; k++) {
        for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
            float u = (float)x / N, v = (float)y / N;
            float m = octave(u, v, 8), grain = octave(u, v, 64);
            float h = .46f * octave(u, v, 4) + .29f * m + .15f * grain + .1f * tileNoise(x, y, N);
            if (k == 2) h = .7f * h + .3f * fminf(1.f, 12.f * fabsf(m - .44f));
            if (k == 4) h = .5f * h + .25f + .25f * sinf(6.2831853f * (u * 16.f + 2.f * m));
            if (k == 5) h = octave(u * 4.f, v, 8) * .72f + grain * .28f;
            if (k == 8) h = .6f * h + .2f + .2f * sinf(u * 402.12386f) * sinf(v * 402.12386f);
            height[y * N + x] = h;
        }
        for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
            int i = y * N + x;
            uint8_t *p = rgba + 4 * i;
            if (k == 10) {
                float t = (float)y / N, horizon = expf(-120.f * (t - .5f) * (t - .5f));
                float sky = fmaxf(0.f, 1.f - 2.f * t);
                p[0] = channel3d(.17f + .17f * sky + .81f * horizon);
                p[1] = channel3d(.26f + .38f * sky + .63f * horizon);
                p[2] = channel3d(.21f + .78f * sky + .56f * horizon);
                p[3] = 255;
                continue;
            }
            float strength = k == 2 ? .72f : (k == 5 ? .62f : .26f);
            p[0] = channel3d(height[i]);
            p[1] = channel3d(.5f + strength * (height[y * N + ((x + N - 1) % N)] - height[y * N + ((x + 1) % N)]));
            p[2] = channel3d(.5f + strength * (height[((y + N - 1) % N) * N + x] - height[((y + 1) % N) * N + x]));
            p[3] = channel3d(roughness[k] + .22f * (height[i] - .5f));
        }
        if (k < 10) {
            memset(map, 0, N * N * 4);
            for (int j = 0; j < N * N; j++) { map[j*4] = map[j*4+1] = map[j*4+2] = 255; }
            uploadMatSlice((uint32_t)(11 + k), map);
            for (int j = 0; j < N * N; j++) {
                map[j*4] = 255;
                map[j*4+1] = (k == 3) ? 199 : 0;
                map[j*4+2] = 128;
                map[j*4+3] = 0;
            }
            uploadMatSlice((uint32_t)(21 + k), map);
        }
        uploadMatSlice((uint32_t)k, rgba);
    }
    free(rgba); free(map); free(height);

    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(wgpuDev, NULL);
    for (uint32_t s = 0; s < 31; ++s) generateMipSlice(enc, materials3d, s, MIPS);
    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(enc, NULL);
    wgpuCommandEncoderRelease(enc);
    wgpuQueueSubmit(wgpuQueue, 1, &cmd);
    wgpuCommandBufferRelease(cmd);
    return 0;
}

int g2_material3d(uint32_t slot, const uint8_t *maps, size_t n) {
    const size_t bytes = 256 * 256 * 4;
    if (!materials3d || slot < 1 || slot > 9 || !maps || n != bytes * 3)
        return report("expected 3 RGBA8 material maps in slot 1..9");
    uint32_t slices[3] = { 11 + slot, slot, 21 + slot };
    for (int i = 0; i < 3; ++i) uploadMatSlice(slices[i], maps + i * bytes);
    customMatMask3d |= (1u << slot);
    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(wgpuDev, NULL);
    for (int i = 0; i < 3; ++i) generateMipSlice(enc, materials3d, slices[i], 9);
    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(enc, NULL);
    wgpuCommandEncoderRelease(enc);
    wgpuQueueSubmit(wgpuQueue, 1, &cmd);
    wgpuCommandBufferRelease(cmd);
    return 0;
}
