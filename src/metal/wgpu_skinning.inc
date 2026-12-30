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

static int skin3dCPU(const float *src, size_t faces, const float *rows, uint32_t joints, float *dst) {
    for (size_t id = 0; id < faces; ++id) {
        const float *fsrc = src + 39 * id;
        float vx[3], vy[3], vz[3];
        for (size_t j = 0; j < 3; ++j) {
            const float *vsrc = fsrc + 13 * j;
            float px = vsrc[0], py = vsrc[1], pz = vsrc[2];
            float qx = 0.f, qy = 0.f, qz = 0.f;
            for (size_t k = 0; k < 4; ++k) {
                float jf = vsrc[5 + k];
                if (!(jf >= 0.f) || jf >= (float)joints) return -1;
                uint32_t ji = (uint32_t)jf;
                if (ji >= joints) return -1;
                float w = vsrc[9 + k];
                if (w == 0.f) continue;
                const float *rm = rows + (size_t)ji * 12;
                qx += (rm[0] * px + rm[1] * py + rm[2] * pz + rm[3]) * w;
                qy += (rm[4] * px + rm[5] * py + rm[6] * pz + rm[7]) * w;
                qz += (rm[8] * px + rm[9] * py + rm[10] * pz + rm[11]) * w;
            }
            vx[j] = qx; vy[j] = qy; vz[j] = qz;
        }
        float e1x = vx[1] - vx[0], e1y = vy[1] - vy[0], e1z = vz[1] - vz[0];
        float e2x = vx[2] - vx[0], e2y = vy[2] - vy[0], e2z = vz[2] - vz[0];
        float cx = e1y * e2z - e1z * e2y;
        float cy = e1z * e2x - e1x * e2z;
        float cz = e1x * e2y - e1y * e2x;
        float len2 = cx * cx + cy * cy + cz * cz;
        if (!(len2 > 1e-24f) || !isfinite(len2)) return -1;
        float invLen = 1.f / sqrtf(len2);
        float nx = cx * invLen, ny = cy * invLen, nz = cz * invLen;
        if (!isfinite(nx) || !isfinite(ny) || !isfinite(nz)) return -1;
        float *fdst = dst + 24 * id;
        for (size_t j = 0; j < 3; ++j) {
            float u = fsrc[13 * j + 3];
            float v = fsrc[13 * j + 4];
            if (!isfinite(vx[j]) || !isfinite(vy[j]) || !isfinite(vz[j]) ||
                !isfinite(u) || !isfinite(v)) return -1;
            float *vdst = fdst + 8 * j;
            vdst[0] = vx[j]; vdst[1] = vy[j]; vdst[2] = vz[j]; vdst[3] = u;
            vdst[4] = nx;    vdst[5] = ny;    vdst[6] = nz;    vdst[7] = v;
        }
    }
    return 0;
}

int g2_skin3d(const float *src, size_t n, const float *rows, size_t r, float *dst, size_t m) {
    if (!src || !rows || !dst || !n || n % 39 || n > UINT32_MAX || m != (n / 39) * 24 ||
        !r || r % 12 || r > 65536 * 12) return -1;
    size_t faces = n / 39;
    uint32_t joints = (uint32_t)(r / 12);
    const char *gpuEnv = getenv("G3_GPU_SKIN");
    bool forceGpu = gpuEnv && atoi(gpuEnv) != 0;
    if (prof.active) {
        prof.cur.skinCalls++;
        prof.cur.skinFaces += (uint32_t)faces;
    }
    if (!forceGpu && faces <= 16384) {
        profBeginC("skin3d.cpu");
        int rc = skin3dCPU(src, faces, rows, joints, dst);
        profEndC();
        return rc;
    }
    if (prof.active) prof.cur.skinGpuCalls++;
    profBeginC("skin3d.gpu");
    if (ensureWgpuDevice() != 0) { profEndC(); return -1; }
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
    if (!skinSrcBuf || !skinRowBuf || !skinOutBuf || !skinReadBuf || !skinParamBuf) { profEndC(); return -1; }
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

    if (mapBufferSync(skinReadBuf, m * sizeof(float)) != 0) { profEndC(); return -1; }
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
    profEndC();
    return ok;
}
