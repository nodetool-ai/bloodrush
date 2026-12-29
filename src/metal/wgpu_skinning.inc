// WebGPU compute skinning (g2_skin3d). One thread per triangle face producing
// the flat 8-float vertex layout [xyz, u, normal.xyz, v] used by draw3d.

static const char *skinWGSL =
"struct Params { joints: u32, faces: u32, _p0: u32, _p1: u32 }\n"
"@group(0) @binding(0) var<storage, read> src: array<f32>;\n"
"@group(0) @binding(1) var<storage, read> rows: array<vec4<f32>>;\n"
"@group(0) @binding(2) var<storage, read_write> out: array<vec4<f32>>;\n"
"@group(0) @binding(3) var<uniform> params: Params;\n"
"@compute @workgroup_size(64)\n"
"fn deform(@builtin(global_invocation_id) gid: vec3<u32>) {\n"
"    let id = gid.x;\n"
"    if (id >= params.faces) { return; }\n"
"    var v: array<vec3<f32>, 3>;\n"
"    let nan_v = bitcast<f32>(0x7fc00000u);\n"
"    for (var j: u32 = 0u; j < 3u; j = j + 1u) {\n"
"        let base = 39u * id + 13u * j;\n"
"        let p = vec4<f32>(src[base], src[base + 1u], src[base + 2u], 1.0);\n"
"        var q = vec3<f32>(0.0);\n"
"        for (var k: u32 = 0u; k < 4u; k = k + 1u) {\n"
"            let ji = u32(src[base + 5u + k]);\n"
"            if (ji >= params.joints) {\n"
"                out[id * 6u] = vec4<f32>(nan_v);\n"
"                return;\n"
"            }\n"
"            let w = src[base + 9u + k];\n"
"            q += vec3<f32>(dot(rows[ji * 3u], p), dot(rows[ji * 3u + 1u], p), dot(rows[ji * 3u + 2u], p)) * w;\n"
"        }\n"
"        v[j] = q;\n"
"    }\n"
"    let cross_n = cross(v[1] - v[0], v[2] - v[0]);\n"
"    if (dot(cross_n, cross_n) <= 1e-24) {\n"
"        out[id * 6u] = vec4<f32>(nan_v);\n"
"        return;\n"
"    }\n"
"    let n = normalize(cross_n);\n"
"    for (var j: u32 = 0u; j < 3u; j = j + 1u) {\n"
"        let base = 39u * id + 13u * j;\n"
"        out[id * 6u + j * 2u] = vec4<f32>(v[j], src[base + 3u]);\n"
"        out[id * 6u + j * 2u + 1u] = vec4<f32>(n, src[base + 4u]);\n"
"    }\n"
"}\n";

static WGPUComputePipeline skinPipe;
static WGPUBindGroupLayout skinBGL;
static WGPUBuffer skinSrcBuf, skinRowBuf, skinOutBuf, skinReadBuf, skinParamBuf;
static size_t skinSrcCap, skinRowCap, skinOutCap;

static void closeSkin3d(void) {
    if (skinPipe) { wgpuComputePipelineRelease(skinPipe); skinPipe = NULL; }
    if (skinBGL) { wgpuBindGroupLayoutRelease(skinBGL); skinBGL = NULL; }
    if (skinSrcBuf) { wgpuBufferRelease(skinSrcBuf); skinSrcBuf = NULL; }
    if (skinRowBuf) { wgpuBufferRelease(skinRowBuf); skinRowBuf = NULL; }
    if (skinOutBuf) { wgpuBufferRelease(skinOutBuf); skinOutBuf = NULL; }
    if (skinReadBuf) { wgpuBufferRelease(skinReadBuf); skinReadBuf = NULL; }
    if (skinParamBuf) { wgpuBufferRelease(skinParamBuf); skinParamBuf = NULL; }
    skinSrcCap = skinRowCap = skinOutCap = 0;
}

int g2_skin3d(const float *src, size_t n, const float *rows, size_t r, float *dst, size_t m) {
    if (!src || !rows || !dst || !n || n % 39 || n > UINT32_MAX || m != (n / 39) * 24 ||
        !r || r % 12 || r > 65536 * 12) return -1;
    if (ensureWgpuDevice() != 0) return -1;
    if (!skinPipe) {
        WGPUShaderModule mod = makeShaderWGSL(skinWGSL, "skin3d");
        if (!mod) return -1;
        WGPUBindGroupLayoutEntry entries[4];
        for (int i = 0; i < 4; ++i) {
            entries[i] = (WGPUBindGroupLayoutEntry)WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
            entries[i].binding = (uint32_t)i;
            entries[i].visibility = WGPUShaderStage_Compute;
            entries[i].buffer.type = (i < 2) ? WGPUBufferBindingType_ReadOnlyStorage
                : (i == 2 ? WGPUBufferBindingType_Storage : WGPUBufferBindingType_Uniform);
        }
        WGPUBindGroupLayoutDescriptor bgld = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
        bgld.entryCount = 4;
        bgld.entries = entries;
        skinBGL = wgpuDeviceCreateBindGroupLayout(wgpuDev, &bgld);
        WGPUPipelineLayoutDescriptor pld = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
        pld.bindGroupLayoutCount = 1;
        pld.bindGroupLayouts = &skinBGL;
        WGPUPipelineLayout pl = wgpuDeviceCreatePipelineLayout(wgpuDev, &pld);
        WGPUComputePipelineDescriptor cpd = WGPU_COMPUTE_PIPELINE_DESCRIPTOR_INIT;
        cpd.layout = pl;
        cpd.compute.module = mod;
        cpd.compute.entryPoint = strView("deform");
        skinPipe = wgpuDeviceCreateComputePipeline(wgpuDev, &cpd);
        wgpuPipelineLayoutRelease(pl);
        wgpuShaderModuleRelease(mod);
        if (!skinPipe) return -1;
        WGPUBufferDescriptor pd = WGPU_BUFFER_DESCRIPTOR_INIT;
        pd.size = 16;
        pd.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        skinParamBuf = wgpuDeviceCreateBuffer(wgpuDev, &pd);
    }
    size_t srcBytes = ((n * sizeof(float)) + 15) & ~(size_t)15;
    size_t rowBytes = ((r * sizeof(float)) + 15) & ~(size_t)15;
    size_t outBytes = ((m * sizeof(float)) + 15) & ~(size_t)15;
    if (srcBytes > skinSrcCap) {
        if (skinSrcBuf) wgpuBufferRelease(skinSrcBuf);
        WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
        bd.size = srcBytes;
        bd.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
        skinSrcBuf = wgpuDeviceCreateBuffer(wgpuDev, &bd);
        skinSrcCap = srcBytes;
    }
    if (rowBytes > skinRowCap) {
        if (skinRowBuf) wgpuBufferRelease(skinRowBuf);
        WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
        bd.size = rowBytes;
        bd.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
        skinRowBuf = wgpuDeviceCreateBuffer(wgpuDev, &bd);
        skinRowCap = rowBytes;
    }
    if (outBytes > skinOutCap) {
        if (skinOutBuf) wgpuBufferRelease(skinOutBuf);
        if (skinReadBuf) wgpuBufferRelease(skinReadBuf);
        WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
        bd.size = outBytes;
        bd.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopySrc;
        skinOutBuf = wgpuDeviceCreateBuffer(wgpuDev, &bd);
        bd.usage = WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead;
        skinReadBuf = wgpuDeviceCreateBuffer(wgpuDev, &bd);
        skinOutCap = outBytes;
    }
    if (!skinSrcBuf || !skinRowBuf || !skinOutBuf || !skinReadBuf || !skinParamBuf) return -1;
    uint32_t params[4] = { (uint32_t)(r / 12), (uint32_t)(n / 39), 0, 0 };
    wgpuQueueWriteBuffer(wgpuQueue, skinSrcBuf, 0, src, n * sizeof(float));
    wgpuQueueWriteBuffer(wgpuQueue, skinRowBuf, 0, rows, r * sizeof(float));
    wgpuQueueWriteBuffer(wgpuQueue, skinParamBuf, 0, params, sizeof(params));

    WGPUBindGroupEntry bgEntries[4];
    WGPUBuffer bufs[4] = { skinSrcBuf, skinRowBuf, skinOutBuf, skinParamBuf };
    size_t sizes[4] = { srcBytes, rowBytes, outBytes, 16 };
    for (int i = 0; i < 4; ++i) {
        bgEntries[i] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT;
        bgEntries[i].binding = (uint32_t)i;
        bgEntries[i].buffer = bufs[i];
        bgEntries[i].size = sizes[i];
    }
    WGPUBindGroupDescriptor bgd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    bgd.layout = skinBGL;
    bgd.entryCount = 4;
    bgd.entries = bgEntries;
    WGPUBindGroup bg = wgpuDeviceCreateBindGroup(wgpuDev, &bgd);

    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(wgpuDev, NULL);
    WGPUComputePassEncoder cp = wgpuCommandEncoderBeginComputePass(enc, NULL);
    wgpuComputePassEncoderSetPipeline(cp, skinPipe);
    wgpuComputePassEncoderSetBindGroup(cp, 0, bg, 0, NULL);
    wgpuComputePassEncoderDispatchWorkgroups(cp, (params[1] + 63) / 64, 1, 1);
    wgpuComputePassEncoderEnd(cp);
    wgpuComputePassEncoderRelease(cp);
    wgpuCommandEncoderCopyBufferToBuffer(enc, skinOutBuf, 0, skinReadBuf, 0, m * sizeof(float));
    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(enc, NULL);
    wgpuCommandEncoderRelease(enc);
    wgpuQueueSubmit(wgpuQueue, 1, &cmd);
    wgpuCommandBufferRelease(cmd);
    wgpuBindGroupRelease(bg);

    if (mapBufferSync(skinReadBuf, m * sizeof(float)) != 0) return -1;
    const float *mapped = (const float *)wgpuBufferGetConstMappedRange(skinReadBuf, 0, m * sizeof(float));
    int ok = 0;
    if (!mapped) ok = -1;
    else {
        for (size_t i = 0; i < m; ++i) {
            if (!isfinite(mapped[i])) { ok = -1; break; }
        }
        if (ok == 0) memcpy(dst, mapped, m * sizeof(float));
    }
    wgpuBufferUnmap(skinReadBuf);
    return ok;
}
