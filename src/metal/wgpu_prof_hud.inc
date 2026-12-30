// Live In-Game WebGPU Profiler HUD Overlay (wgpu_prof_hud.inc).
// Single instanced colored-quad draw call with embedded 5x7 bitmap font.
// Zero overhead when prof.hudMode == 0; toggled live via F3 / Shift+F3 / G2_PROF_HUD=1.

static const char *profHudWGSL =
"struct Quad { rect: vec4<f32>, color: vec4<f32> }\n"
"struct Ubo { viewport: vec4<f32> }\n"
"@group(0) @binding(0) var<storage, read> quads: array<Quad>;\n"
"@group(0) @binding(1) var<uniform> ubo: Ubo;\n"
"struct VOut { @builtin(position) pos: vec4<f32>, @location(0) color: vec4<f32> }\n"
"@vertex fn vs(@builtin(vertex_index) vid: u32, @builtin(instance_index) iid: u32) -> VOut {\n"
"    let q = quads[iid];\n"
"    var corner = vec2<f32>(0.0, 0.0);\n"
"    if (vid == 1u || vid == 3u || vid == 4u) { corner.x = 1.0; }\n"
"    if (vid == 2u || vid == 4u || vid == 5u) { corner.y = 1.0; }\n"
"    let px = q.rect.xy + corner * q.rect.zw;\n"
"    let ndc = vec2<f32>(px.x / ubo.viewport.x * 2.0 - 1.0, 1.0 - px.y / ubo.viewport.y * 2.0);\n"
"    var o: VOut;\n"
"    o.pos = vec4<f32>(ndc, 0.0, 1.0);\n"
"    o.color = q.color;\n"
"    return o;\n"
"}\n"
"@fragment fn fs(v: VOut) -> @location(0) vec4<f32> {\n"
"    return vec4<f32>(v.color.rgb * v.color.a, v.color.a);\n"
"}\n";

typedef struct {
    float x, y, w, h;
    float r, g, b, a;
} ProfHudQuad;

enum { PROF_HUD_MAX_QUADS = 16384 };

static WGPUBindGroupLayout profHudBGL;
static WGPURenderPipeline profHudPipe;
static WGPUBuffer profHudQuadBuf, profHudUboBuf;
static ProfHudQuad *profHudQuads;
static uint32_t profHudQuadCount;

// Compact 5x7 ASCII font (95 printable chars 0x20..0x7E, 5 column bytes each, bit0 = top row).
static const uint8_t profFont5x7[95][5] = {
    {0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x5F,0x00,0x00}, {0x00,0x07,0x00,0x07,0x00},
    {0x14,0x7F,0x14,0x7F,0x14}, {0x24,0x2A,0x7F,0x2A,0x12}, {0x23,0x13,0x08,0x64,0x62},
    {0x36,0x49,0x55,0x22,0x50}, {0x00,0x05,0x03,0x00,0x00}, {0x00,0x1C,0x22,0x41,0x00},
    {0x00,0x41,0x22,0x1C,0x00}, {0x14,0x08,0x3E,0x08,0x14}, {0x08,0x08,0x3E,0x08,0x08},
    {0x00,0x50,0x30,0x00,0x00}, {0x08,0x08,0x08,0x08,0x08}, {0x00,0x60,0x60,0x00,0x00},
    {0x20,0x10,0x08,0x04,0x02}, {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00},
    {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4B,0x31}, {0x18,0x14,0x12,0x7F,0x10},
    {0x27,0x45,0x45,0x45,0x39}, {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E}, {0x00,0x36,0x36,0x00,0x00},
    {0x00,0x56,0x36,0x00,0x00}, {0x08,0x14,0x22,0x41,0x00}, {0x14,0x14,0x14,0x14,0x14},
    {0x00,0x41,0x22,0x14,0x08}, {0x02,0x01,0x51,0x09,0x06}, {0x32,0x49,0x79,0x41,0x3E},
    {0x7E,0x11,0x11,0x11,0x7E}, {0x7F,0x49,0x49,0x49,0x36}, {0x3E,0x41,0x41,0x41,0x22},
    {0x7F,0x41,0x41,0x22,0x1C}, {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x09,0x01},
    {0x3E,0x41,0x49,0x49,0x7A}, {0x7F,0x08,0x08,0x08,0x7F}, {0x00,0x41,0x7F,0x41,0x00},
    {0x20,0x40,0x41,0x3F,0x01}, {0x7F,0x08,0x14,0x22,0x41}, {0x7F,0x40,0x40,0x40,0x40},
    {0x7F,0x02,0x0C,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F}, {0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,0x09,0x09,0x09,0x06}, {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31}, {0x01,0x01,0x7F,0x01,0x01}, {0x3F,0x40,0x40,0x40,0x3F},
    {0x1F,0x20,0x40,0x20,0x1F}, {0x3F,0x40,0x38,0x40,0x3F}, {0x63,0x14,0x08,0x14,0x63},
    {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43}, {0x00,0x7F,0x41,0x41,0x00},
    {0x02,0x04,0x08,0x10,0x20}, {0x00,0x41,0x41,0x7F,0x00}, {0x04,0x02,0x01,0x02,0x04},
    {0x40,0x40,0x40,0x40,0x40}, {0x00,0x01,0x02,0x04,0x00}, {0x20,0x54,0x54,0x54,0x78},
    {0x7F,0x48,0x44,0x44,0x38}, {0x38,0x44,0x44,0x44,0x20}, {0x38,0x44,0x44,0x48,0x7F},
    {0x38,0x54,0x54,0x54,0x18}, {0x08,0x7E,0x09,0x01,0x02}, {0x0C,0x52,0x52,0x52,0x3E},
    {0x7F,0x08,0x04,0x04,0x78}, {0x00,0x44,0x7D,0x40,0x00}, {0x20,0x40,0x44,0x3D,0x00},
    {0x7F,0x10,0x28,0x44,0x00}, {0x00,0x41,0x7F,0x40,0x00}, {0x7C,0x04,0x18,0x04,0x78},
    {0x7C,0x08,0x04,0x04,0x78}, {0x38,0x44,0x44,0x44,0x38}, {0x7C,0x14,0x14,0x14,0x08},
    {0x08,0x14,0x14,0x18,0x7C}, {0x7C,0x08,0x04,0x04,0x08}, {0x48,0x54,0x54,0x54,0x20},
    {0x04,0x3F,0x44,0x40,0x20}, {0x3C,0x40,0x40,0x20,0x7C}, {0x1C,0x20,0x40,0x20,0x1C},
    {0x3C,0x40,0x30,0x40,0x3C}, {0x44,0x28,0x10,0x28,0x44}, {0x0C,0x50,0x50,0x50,0x3C},
    {0x44,0x64,0x54,0x4C,0x44}, {0x00,0x08,0x36,0x41,0x00}, {0x00,0x00,0x7F,0x00,0x00},
    {0x00,0x41,0x36,0x08,0x00}, {0x08,0x04,0x08,0x10,0x08}
};

static void closeProfHud(void) {
    if (profHudPipe) { wgpuRenderPipelineRelease(profHudPipe); profHudPipe = NULL; }
    if (profHudBGL) { wgpuBindGroupLayoutRelease(profHudBGL); profHudBGL = NULL; }
    if (profHudQuadBuf) { wgpuBufferRelease(profHudQuadBuf); profHudQuadBuf = NULL; }
    if (profHudUboBuf) { wgpuBufferRelease(profHudUboBuf); profHudUboBuf = NULL; }
    free(profHudQuads); profHudQuads = NULL;
    profHudQuadCount = 0;
}

static bool ensureProfHudPipeline(void) {
    if (profHudPipe) return true;
    if (!wgpuDev) return false;
    WGPUShaderModule mod = makeShaderWGSL(profHudWGSL, "prof_hud");
    if (!mod) return false;
    WGPUBindGroupLayoutEntry e[2];
    e[0] = (WGPUBindGroupLayoutEntry)WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
    e[0].binding = 0; e[0].visibility = WGPUShaderStage_Vertex;
    e[0].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
    e[1] = (WGPUBindGroupLayoutEntry)WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
    e[1].binding = 1; e[1].visibility = WGPUShaderStage_Vertex;
    e[1].buffer.type = WGPUBufferBindingType_Uniform;
    WGPUBindGroupLayoutDescriptor bgld = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
    bgld.entryCount = 2; bgld.entries = e;
    profHudBGL = wgpuDeviceCreateBindGroupLayout(wgpuDev, &bgld);
    WGPUPipelineLayoutDescriptor pld = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    pld.bindGroupLayoutCount = 1; pld.bindGroupLayouts = &profHudBGL;
    WGPUPipelineLayout pl = wgpuDeviceCreatePipelineLayout(wgpuDev, &pld);

    WGPUBlendState bs = WGPU_BLEND_STATE_INIT;
    bs.color.srcFactor = WGPUBlendFactor_One;
    bs.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
    bs.color.operation = WGPUBlendOperation_Add;
    bs.alpha.srcFactor = WGPUBlendFactor_One;
    bs.alpha.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
    bs.alpha.operation = WGPUBlendOperation_Add;
    WGPUColorTargetState ct = WGPU_COLOR_TARGET_STATE_INIT;
    ct.format = g2SurfaceFormat;
    ct.blend = &bs;
    WGPUFragmentState frag = WGPU_FRAGMENT_STATE_INIT;
    frag.module = mod; frag.entryPoint = strView("fs");
    frag.targetCount = 1; frag.targets = &ct;
    WGPURenderPipelineDescriptor rpd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    rpd.label = strView("prof_hud");
    rpd.layout = pl;
    rpd.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    rpd.vertex.module = mod; rpd.vertex.entryPoint = strView("vs");
    rpd.fragment = &frag;
    profHudPipe = wgpuDeviceCreateRenderPipeline(wgpuDev, &rpd);
    wgpuPipelineLayoutRelease(pl);
    wgpuShaderModuleRelease(mod);

    WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
    bd.size = PROF_HUD_MAX_QUADS * sizeof(ProfHudQuad);
    bd.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
    profHudQuadBuf = wgpuDeviceCreateBuffer(wgpuDev, &bd);
    bd.size = 16;
    bd.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    profHudUboBuf = wgpuDeviceCreateBuffer(wgpuDev, &bd);
    profHudQuads = (ProfHudQuad *)malloc(PROF_HUD_MAX_QUADS * sizeof(ProfHudQuad));
    return profHudPipe && profHudQuadBuf && profHudUboBuf && profHudQuads;
}

static inline void profHudRect(float x, float y, float w, float h, float r, float g, float b, float a) {
    if (profHudQuadCount >= PROF_HUD_MAX_QUADS || w <= 0.f || h <= 0.f) return;
    profHudQuads[profHudQuadCount++] = (ProfHudQuad){ x, y, w, h, r, g, b, a };
}

static void profHudText(float x, float y, float scale, const char *s, float r, float g, float b, float a) {
    float cx = x;
    for (; *s; ++s) {
        unsigned char ch = (unsigned char)*s;
        if (ch < 32 || ch > 126) ch = '?';
        const uint8_t *cols = profFont5x7[ch - 32];
        for (int row = 0; row < 7; ++row) {
            int run = 0;
            for (int col = 0; col <= 5; ++col) {
                bool on = (col < 5) && ((cols[col] >> row) & 1);
                if (on) {
                    run++;
                } else if (run > 0) {
                    profHudRect(cx + (float)(col - run) * scale, y + (float)row * scale,
                                (float)run * scale, scale, r, g, b, a);
                    run = 0;
                }
            }
        }
        cx += 6.f * scale;
    }
}

static void profRenderHudOverlay(WGPUCommandEncoder enc, WGPUTextureView targetView) {
    if (!prof.active || prof.hudMode == 0 || !targetView || g2Width < 320 || g2Height < 200) return;
    if (!ensureProfHudPipeline()) return;

    profHudQuadCount = 0;
    float sc = g2Width >= 1400 ? 1.55f : 1.0f;
    float pad = 12.f;
    float px = 14.f, py = 14.f;
    float pw = (float)g2Width - 28.f;
    if (pw > 960.f) pw = 960.f;
    bool compact = (prof.hudMode == 2);

    // Recent averages over HUD ring.
    float avgWall = 0.f, maxWall = 0.f, avgCpu = 0.f;
    uint32_t rn = prof.hudRingCount;
    for (uint32_t i = 0; i < rn; ++i) {
        ProfHudSample *s = &prof.hudRing[i];
        avgWall += s->wallMs;
        if (s->wallMs > maxWall) maxWall = s->wallMs;
        avgCpu += s->simMs + s->sceneMs + s->renderCpuMs;
    }
    if (rn > 0) { avgWall /= (float)rn; avgCpu /= (float)rn; }
    float fps = avgWall > 0.01f ? 1000.f / avgWall : 0.f;
    float p99 = (float)profPercentile(prof.wallHistNS, prof.wallHistCount, 0.99) * 1e-6f;
    float low1 = p99 > 0.01f ? 1000.f / p99 : 0.f;

    float ph = compact ? (36.f + 10.f * sc) : (264.f + 12.f * sc);
    // Obsidian translucent backdrop + crisp border.
    profHudRect(px, py, pw, ph, 0.04f, 0.05f, 0.08f, 0.84f);
    profHudRect(px, py, pw, 2.f, 0.92f, 0.30f, 0.18f, 0.95f);
    profHudRect(px, py + ph - 1.f, pw, 1.f, 0.25f, 0.30f, 0.40f, 0.80f);

    char hdr[160];
    snprintf(hdr, sizeof(hdr),
             "BLOODRUSH PROF [F3] | FPS %5.1f (1%%L %4.1f) | WALL %5.2fms (p99 %5.2f) | CPU %5.2f | GPU %5.2f",
             fps, low1, avgWall, p99, avgCpu, (float)prof.gpuEmaNS * 1e-6f);
    float hdrR = avgWall > 16.67f ? 1.0f : (avgWall > 12.0f ? 1.0f : 0.65f);
    float hdrG = avgWall > 16.67f ? 0.38f : (avgWall > 12.0f ? 0.84f : 0.96f);
    float hdrB = avgWall > 16.67f ? 0.35f : (avgWall > 12.0f ? 0.32f : 0.72f);
    profHudText(px + pad, py + 10.f, sc, hdr, hdrR, hdrG, hdrB, 1.0f);

    if (!compact) {
        // 120-frame stacked frame-time graph (top strip inside panel).
        float gx = px + pad, gy = py + 32.f;
        float gw = pw - 2.f * pad, gh = 68.f;
        profHudRect(gx, gy, gw, gh, 0.02f, 0.025f, 0.04f, 0.92f);
        float maxScaleMs = fmaxf(25.f, maxWall * 1.15f);
        if (maxScaleMs > 50.f) maxScaleMs = 50.f;
        // 8.33ms (120fps) and 16.67ms (60fps) lines.
        float y8 = gy + gh * (1.f - 8.333f / maxScaleMs);
        float y16 = gy + gh * (1.f - 16.667f / maxScaleMs);
        profHudRect(gx, y8, gw, 1.f, 0.20f, 0.85f, 0.45f, 0.65f);
        profHudRect(gx, y16, gw, 1.f, 0.95f, 0.28f, 0.24f, 0.75f);

        float barW = gw / (float)PROF_RING_HUD;
        for (uint32_t i = 0; i < prof.hudRingCount; ++i) {
            uint32_t idx = (prof.hudRingHead + PROF_RING_HUD - prof.hudRingCount + i) % PROF_RING_HUD;
            ProfHudSample *s = &prof.hudRing[idx];
            float bx = gx + (float)(PROF_RING_HUD - prof.hudRingCount + i) * barW;
            float bw = fmaxf(1.f, barW - 1.f);
            float base = gy + gh;
            float hSim = fminf(gh, s->simMs / maxScaleMs * gh);
            float hScene = fminf(gh - hSim, s->sceneMs / maxScaleMs * gh);
            float hRender = fminf(gh - hSim - hScene, s->renderCpuMs / maxScaleMs * gh);
            float hWait = fminf(gh - hSim - hScene - hRender, s->waitMs / maxScaleMs * gh);
            if (hSim > 0.5f) { base -= hSim; profHudRect(bx, base, bw, hSim, 0.24f, 0.80f, 0.95f, 0.95f); }
            if (hScene > 0.5f) { base -= hScene; profHudRect(bx, base, bw, hScene, 0.98f, 0.72f, 0.22f, 0.95f); }
            if (hRender > 0.5f) { base -= hRender; profHudRect(bx, base, bw, hRender, 0.70f, 0.42f, 0.96f, 0.95f); }
            if (hWait > 0.5f) { base -= hWait; profHudRect(bx, base, bw, hWait, 0.35f, 0.40f, 0.50f, 0.65f); }
            // GPU active marker tick.
            if (s->gpuMs > 0.05f) {
                float gyDot = gy + gh - fminf(gh, s->gpuMs / maxScaleMs * gh);
                profHudRect(bx, gyDot, bw, 2.f, 1.0f, 0.35f, 0.45f, 0.95f);
            }
        }
        profHudText(gx + 4.f, y16 - 14.f, 1.0f, "16.7ms (60fps)", 1.0f, 0.45f, 0.40f, 0.9f);
        profHudText(gx + 4.f, y8 - 10.f, 1.0f, "8.3ms (120fps)", 0.40f, 0.95f, 0.60f, 0.9f);

        // Two columns below graph: Top CPU Scopes (left) & Top GPU Passes (right).
        float colY = gy + gh + 10.f;
        float colW = (gw - 16.f) * 0.5f;
        float leftX = gx, rightX = gx + colW + 16.f;
        profHudText(leftX, colY, 1.5f, "CPU SCOPES (EMA ms)", 0.75f, 0.85f, 1.0f, 0.95f);
        profHudText(rightX, colY, 1.5f,
                    prof.gpuFramesResolved ? "GPU PASSES (HW TIMESTAMP)" : "GPU PASSES (UNAVAILABLE)",
                    1.0f, 0.72f, 0.62f, 0.95f);

        // Top 7 CPU scopes by emaNS.
        uint32_t cOrder[PROF_MAX_SCOPES];
        uint32_t cN = 0;
        for (uint32_t i = 0; i < prof.scopeCount; ++i) {
            if (prof.scopes[i].emaNS > 0) cOrder[cN++] = i;
        }
        for (uint32_t i = 0; i < cN; ++i) {
            for (uint32_t j = i + 1; j < cN; ++j) {
                if (prof.scopes[cOrder[j]].emaNS > prof.scopes[cOrder[i]].emaNS) {
                    uint32_t t = cOrder[i]; cOrder[i] = cOrder[j]; cOrder[j] = t;
                }
            }
        }
        float rowH = 16.f;
        float refMs = fmaxf(1.0f, avgWall);
        for (uint32_t k = 0; k < cN && k < 7; ++k) {
            ProfScopeNode *nd = &prof.scopes[cOrder[k]];
            float ms = (float)nd->emaNS * 1e-6f;
            float ry = colY + 18.f + (float)k * rowH;
            float barFrac = fminf(1.f, ms / refMs);
            profHudRect(leftX, ry, colW * barFrac, rowH - 3.f, 0.22f, 0.45f, 0.72f, 0.45f);
            char line[80];
            snprintf(line, sizeof(line), "%-22.22s %5.2fms", nd->name, ms);
            profHudText(leftX + 3.f, ry + 2.f, 1.35f, line, 0.92f, 0.95f, 1.0f, 0.95f);
        }

        // Top 7 GPU passes by emaNS.
        uint32_t gOrder[PROF_MAX_GPU_PASSES * 2];
        uint32_t gN = 0;
        for (uint32_t i = 0; i < prof.gpuPassCount; ++i) {
            if (prof.gpuPasses[i].emaNS > 0) gOrder[gN++] = i;
        }
        for (uint32_t i = 0; i < gN; ++i) {
            for (uint32_t j = i + 1; j < gN; ++j) {
                if (prof.gpuPasses[gOrder[j]].emaNS > prof.gpuPasses[gOrder[i]].emaNS) {
                    uint32_t t = gOrder[i]; gOrder[i] = gOrder[j]; gOrder[j] = t;
                }
            }
        }
        float gRef = fmaxf(1.0f, (float)prof.gpuEmaNS * 1e-6f);
        for (uint32_t k = 0; k < gN && k < 7; ++k) {
            ProfGpuPassStat *st = &prof.gpuPasses[gOrder[k]];
            float ms = (float)st->emaNS * 1e-6f;
            float ry = colY + 18.f + (float)k * rowH;
            float barFrac = fminf(1.f, ms / gRef);
            profHudRect(rightX, ry, colW * barFrac, rowH - 3.f, 0.80f, 0.28f, 0.36f, 0.48f);
            char line[80];
            snprintf(line, sizeof(line), "%-22.22s %5.2fms", st->name, ms);
            profHudText(rightX + 3.f, ry + 2.f, 1.35f, line, 1.0f, 0.92f, 0.90f, 0.95f);
        }

        // Bottom telemetry strip.
        float footY = py + ph - 22.f;
        profHudRect(px + pad, footY - 4.f, gw, 1.f, 0.25f, 0.30f, 0.40f, 0.70f);
        char foot[180];
        snprintf(foot, sizeof(foot),
                 "DRAWS %u | TRIS %.1fk | INST %u/%u | UPL %.0fKB | BG %u | SKIN %uf | AUDIO %.0fms (%u ur) | RSS %.0fMB",
                 prof.last.drawCalls, (double)prof.last.trianglesTotal * 1e-3,
                 prof.last.instancesVisible, prof.last.instancesSubmitted,
                 (double)prof.last.uploadBytes / 1024.0, prof.last.bindGroupsCreated,
                 prof.last.skinFaces, (double)prof.last.audioQueuedFrames / 48.0,
                 prof.last.audioUnderruns, (double)prof.last.rssBytes / (1024.0 * 1024.0));
        profHudText(px + pad, footY + 2.f, 1.35f, foot, 0.78f, 0.86f, 0.94f, 0.95f);
    }

    if (profHudQuadCount == 0) return;
    float vp[4] = { (float)g2Width, (float)g2Height, 0.f, 0.f };
    wgpuQueueWriteBuffer(wgpuQueue, profHudUboBuf, 0, vp, 16);
    wgpuQueueWriteBuffer(wgpuQueue, profHudQuadBuf, 0, profHudQuads, profHudQuadCount * sizeof(ProfHudQuad));

    WGPUBindGroupEntry e[2];
    e[0] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT;
    e[0].binding = 0; e[0].buffer = profHudQuadBuf; e[0].size = PROF_HUD_MAX_QUADS * sizeof(ProfHudQuad);
    e[1] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT;
    e[1].binding = 1; e[1].buffer = profHudUboBuf; e[1].size = 16;
    WGPUBindGroupDescriptor bgd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    bgd.layout = profHudBGL; bgd.entryCount = 2; bgd.entries = e;
    WGPUBindGroup bg = wgpuDeviceCreateBindGroup(wgpuDev, &bgd);

    WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    ca.view = targetView;
    ca.loadOp = WGPULoadOp_Load;
    ca.storeOp = WGPUStoreOp_Store;
    WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    rpd.colorAttachmentCount = 1;
    rpd.colorAttachments = &ca;
    WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
    wgpuRenderPassEncoderSetPipeline(rp, profHudPipe);
    wgpuRenderPassEncoderSetBindGroup(rp, 0, bg, 0, NULL);
    wgpuRenderPassEncoderDraw(rp, 6, profHudQuadCount, 0, 0);
    wgpuRenderPassEncoderEnd(rp);
    wgpuRenderPassEncoderRelease(rp);
    wgpuBindGroupRelease(bg);
}
