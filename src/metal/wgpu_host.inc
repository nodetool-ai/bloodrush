// Portable WebGPU (webgpu.h + WGSL) + SDL3 host for game2d.metal (g2_* ABI).
// Platform entry points (effects.m on macOS, effects.c on Linux/Windows) provide:
//   platformCreateSurface, platformUpdateSurfaceLayout, platformDestroySurfaceResources,
//   platformResourcesPath, platformToggleFullscreen (optional), platformDrainFilter.
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>
#include <webgpu/webgpu.h>
#include <webgpu/wgpu.h>
#include "wgpu_pass.h"

static WGPUInstance wgpuInst;
static WGPUAdapter wgpuAdapter;
static WGPUDevice wgpuDev;
static WGPUQueue wgpuQueue;
static WGPUSurface wgpuSurface;
static bool g2TimestampQuerySupported;
static double g2TimestampPeriodNS = 1.0;
static WGPUTextureFormat g2SurfaceFormat = WGPUTextureFormat_BGRA8Unorm;
static uint32_t g2Width, g2Height;
static uint32_t surfW, surfH;
static char *capturePath;
static WGPUTexture outputTex;
static WGPUTextureView outputView;
static WGPUBuffer readbackBuf[2];
static size_t readbackCap[2];
static bool readbackPending[2];
static uint32_t readbackIdx;
#if !defined(__APPLE__) || defined(G2_TEST_PRESENT_BLIT)
#define G2_USE_PRESENT_BLIT 1
static WGPURenderPipeline presentPipe;
static WGPUBindGroupLayout presentBGL;
static WGPUSampler presentSamp;
static const char *presentWGSL =
"struct VOut { @builtin(position) pos: vec4<f32>, @location(0) uv: vec2<f32> }\n"
"@vertex fn vs(@builtin(vertex_index) id: u32) -> VOut {\n"
"    let x = select(-1.0, 3.0, id == 1u);\n"
"    let y = select(-1.0, 3.0, id == 2u);\n"
"    var o: VOut;\n"
"    o.pos = vec4<f32>(x, y, 0.0, 1.0);\n"
"    o.uv = vec2<f32>((x + 1.0) * 0.5, (1.0 - y) * 0.5);\n"
"    return o;\n"
"}\n"
"@group(0) @binding(0) var srcTex: texture_2d<f32>;\n"
"@group(0) @binding(1) var srcSamp: sampler;\n"
"@fragment fn fs(v: VOut) -> @location(0) vec4<f32> {\n"
"    return textureSampleLevel(srcTex, srcSamp, v.uv, 0.0);\n"
"}\n";
#endif
static SDL_Window *sdlWindow;
static bool rendererOpen, windowOpen, windowFocused;
static double nextFrameTime;
static unsigned held;
static bool hasEventPoint;
static float eventPointX, eventPointY;
static float gameRectX, gameRectY, gameRectW, gameRectH;

static WGPUStringView strView(const char *s) {
    WGPUStringView v = { s, s ? WGPU_STRLEN : 0 };
    return v;
}

static char *copyCStr(const char *p, size_t n) {
    char *s = (char *)malloc(n + 1);
    if (!s) return NULL;
    if (n) memcpy(s, p, n);
    s[n] = 0;
    return s;
}

static int report(const char *reason) {
    fprintf(stderr, "game2d.metal: %s\n", reason ? reason : "unknown error");
    return 1;
}

static double nowSeconds(void) {
    return (double)SDL_GetTicksNS() * 1e-9;
}

static void onUncapturedError(WGPUDevice const *dev, WGPUErrorType type,
                              WGPUStringView msg, void *u1, void *u2) {
    (void)dev; (void)u1; (void)u2;
    fprintf(stderr, "game2d.metal: wgpu error (%d): %.*s\n", (int)type,
            (int)(msg.length == WGPU_STRLEN ? (msg.data ? strlen(msg.data) : 0) : msg.length),
            msg.data ? msg.data : "");
}

static void onDeviceLost(WGPUDevice const *dev, WGPUDeviceLostReason reason,
                         WGPUStringView msg, void *u1, void *u2) {
    (void)dev; (void)u1; (void)u2;
    if (reason != WGPUDeviceLostReason_Destroyed) {
        fprintf(stderr, "game2d.metal: wgpu device lost (%d): %.*s\n", (int)reason,
                (int)(msg.length == WGPU_STRLEN ? (msg.data ? strlen(msg.data) : 0) : msg.length),
                msg.data ? msg.data : "");
    }
}

typedef struct { bool done; WGPUAdapter adapter; } AdapterReq;
static void onAdapterReq(WGPURequestAdapterStatus status, WGPUAdapter adapter,
                         WGPUStringView msg, void *u1, void *u2) {
    (void)u2;
    AdapterReq *r = (AdapterReq *)u1;
    if (status == WGPURequestAdapterStatus_Success) r->adapter = adapter;
    else fprintf(stderr, "game2d.metal: adapter request failed: %.*s\n",
                 (int)(msg.length == WGPU_STRLEN ? (msg.data ? strlen(msg.data) : 0) : msg.length),
                 msg.data ? msg.data : "");
    r->done = true;
}

typedef struct { bool done; WGPUDevice device; } DeviceReq;
static void onDeviceReq(WGPURequestDeviceStatus status, WGPUDevice device,
                        WGPUStringView msg, void *u1, void *u2) {
    (void)u2;
    DeviceReq *r = (DeviceReq *)u1;
    if (status == WGPURequestDeviceStatus_Success) r->device = device;
    else fprintf(stderr, "game2d.metal: device request failed: %.*s\n",
                 (int)(msg.length == WGPU_STRLEN ? (msg.data ? strlen(msg.data) : 0) : msg.length),
                 msg.data ? msg.data : "");
    r->done = true;
}

static int ensureWgpuDevice(void) {
    if (wgpuDev) return 0;
    if (!wgpuInst) {
        WGPUInstanceDescriptor id = WGPU_INSTANCE_DESCRIPTOR_INIT;
        wgpuInst = wgpuCreateInstance(&id);
        if (!wgpuInst) return report("WebGPU instance unavailable");
    }
    if (!wgpuAdapter) {
        WGPURequestAdapterOptions opt = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
        opt.powerPreference = WGPUPowerPreference_HighPerformance;
        opt.compatibleSurface = wgpuSurface;
        AdapterReq req = { false, NULL };
        WGPURequestAdapterCallbackInfo cb = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
        cb.mode = WGPUCallbackMode_AllowSpontaneous;
        cb.callback = onAdapterReq;
        cb.userdata1 = &req;
        wgpuInstanceRequestAdapter(wgpuInst, &opt, cb);
        while (!req.done) wgpuInstanceProcessEvents(wgpuInst);
        wgpuAdapter = req.adapter;
        if (!wgpuAdapter) return report("WebGPU adapter unavailable");
    }
    WGPUDeviceDescriptor dd = WGPU_DEVICE_DESCRIPTOR_INIT;
    dd.label = strView("game2d");
    dd.deviceLostCallbackInfo.mode = WGPUCallbackMode_AllowSpontaneous;
    dd.deviceLostCallbackInfo.callback = onDeviceLost;
    dd.uncapturedErrorCallbackInfo.callback = onUncapturedError;
    const char *tsEnv = getenv("G2_GPU_TIMESTAMPS");
    bool allowTS = !tsEnv || atoi(tsEnv) != 0;
    WGPUFeatureName tsFeat = WGPUFeatureName_TimestampQuery;
    if (allowTS && wgpuAdapterHasFeature(wgpuAdapter, WGPUFeatureName_TimestampQuery)) {
        dd.requiredFeatureCount = 1;
        dd.requiredFeatures = &tsFeat;
    }
    DeviceReq dreq = { false, NULL };
    WGPURequestDeviceCallbackInfo dcb = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    dcb.mode = WGPUCallbackMode_AllowSpontaneous;
    dcb.callback = onDeviceReq;
    dcb.userdata1 = &dreq;
    wgpuAdapterRequestDevice(wgpuAdapter, &dd, dcb);
    while (!dreq.done) wgpuInstanceProcessEvents(wgpuInst);
    wgpuDev = dreq.device;
    if (!wgpuDev) return report("WebGPU device unavailable");
    wgpuQueue = wgpuDeviceGetQueue(wgpuDev);
    if (!wgpuQueue) return report("WebGPU queue unavailable");
    g2TimestampQuerySupported = allowTS && wgpuDeviceHasFeature(wgpuDev, WGPUFeatureName_TimestampQuery);
    if (g2TimestampQuerySupported) {
        float period = wgpuQueueGetTimestampPeriod(wgpuQueue);
        g2TimestampPeriodNS = (period > 0.f && isfinite(period)) ? (double)period : 1.0;
    } else {
        g2TimestampPeriodNS = 1.0;
    }
    return 0;
}

typedef struct { bool done; WGPUErrorType type; char *msg; } ErrorScopeReq;
static void onPopErrorScope(WGPUPopErrorScopeStatus status, WGPUErrorType type,
                            WGPUStringView msg, void *u1, void *u2) {
    (void)u2;
    ErrorScopeReq *r = (ErrorScopeReq *)u1;
    r->type = (status == WGPUPopErrorScopeStatus_Success) ? type : WGPUErrorType_Unknown;
    if (r->type != WGPUErrorType_NoError && msg.data) {
        size_t len = (msg.length == WGPU_STRLEN) ? strlen(msg.data) : msg.length;
        r->msg = copyCStr(msg.data, len);
    }
    r->done = true;
}

static WGPUShaderModule makeShaderWGSL(const char *src, const char *label) {
    wgpuDevicePushErrorScope(wgpuDev, WGPUErrorFilter_Validation);
    WGPUShaderSourceWGSL wgsl = WGPU_SHADER_SOURCE_WGSL_INIT;
    wgsl.code = strView(src);
    WGPUShaderModuleDescriptor md = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    md.nextInChain = &wgsl.chain;
    md.label = strView(label);
    WGPUShaderModule mod = wgpuDeviceCreateShaderModule(wgpuDev, &md);
    ErrorScopeReq req = { false, WGPUErrorType_NoError, NULL };
    WGPUPopErrorScopeCallbackInfo cb = WGPU_POP_ERROR_SCOPE_CALLBACK_INFO_INIT;
    cb.mode = WGPUCallbackMode_AllowSpontaneous;
    cb.callback = onPopErrorScope;
    cb.userdata1 = &req;
    wgpuDevicePopErrorScope(wgpuDev, cb);
    while (!req.done) wgpuDevicePoll(wgpuDev, true, NULL);
    if (req.type != WGPUErrorType_NoError) {
        report(req.msg ? req.msg : "WGSL shader compilation failed");
        free(req.msg);
        if (mod) wgpuShaderModuleRelease(mod);
        return NULL;
    }
    free(req.msg);
    return mod;
}

static WGPUTexture makeTex2d(uint32_t w, uint32_t h, WGPUTextureFormat fmt,
                             uint32_t samples, WGPUTextureUsage usage) {
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.dimension = WGPUTextureDimension_2D;
    td.size = (WGPUExtent3D){ w, h, 1 };
    td.mipLevelCount = 1;
    td.sampleCount = samples;
    td.format = fmt;
    td.usage = usage;
    return wgpuDeviceCreateTexture(wgpuDev, &td);
}

static WGPUTextureView makeView2d(WGPUTexture tex, WGPUTextureFormat fmt) {
    if (!tex) return NULL;
    WGPUTextureViewDescriptor vd = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
    vd.format = fmt;
    vd.dimension = WGPUTextureViewDimension_2D;
    vd.baseMipLevel = 0; vd.mipLevelCount = 1;
    vd.baseArrayLayer = 0; vd.arrayLayerCount = 1;
    return wgpuTextureCreateView(tex, &vd);
}

typedef struct { bool done; WGPUMapAsyncStatus status; } MapReq;
static void onMapDone(WGPUMapAsyncStatus status, WGPUStringView msg, void *u1, void *u2) {
    (void)msg; (void)u2;
    MapReq *r = (MapReq *)u1;
    r->status = status;
    r->done = true;
}

static int mapBufferSync(WGPUBuffer buf, size_t size) {
    MapReq req = { false, WGPUMapAsyncStatus_Error };
    WGPUBufferMapCallbackInfo cb = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    cb.mode = WGPUCallbackMode_AllowSpontaneous;
    cb.callback = onMapDone;
    cb.userdata1 = &req;
    wgpuBufferMapAsync(buf, WGPUMapMode_Read, 0, size, cb);
    while (!req.done) {
        wgpuDevicePoll(wgpuDev, false, NULL);
        if (!req.done) SDL_DelayPrecise(200000);
    }
    return req.status == WGPUMapAsyncStatus_Success ? 0 : 1;
}

static void configureWgpuSurface(void) {
    if (!wgpuSurface || !wgpuDev) return;
    uint32_t cw = g2Width, ch = g2Height;
#ifdef G2_USE_PRESENT_BLIT
    if (sdlWindow) {
        int pw = 0, ph = 0;
        SDL_GetWindowSizeInPixels(sdlWindow, &pw, &ph);
        if (pw > 0 && ph > 0) { cw = (uint32_t)pw; ch = (uint32_t)ph; }
    }
#endif
    surfW = cw; surfH = ch;
    WGPUSurfaceConfiguration cfg = WGPU_SURFACE_CONFIGURATION_INIT;
    cfg.device = wgpuDev;
    cfg.format = g2SurfaceFormat;
    cfg.usage = WGPUTextureUsage_RenderAttachment;
    cfg.width = cw;
    cfg.height = ch;
    cfg.alphaMode = WGPUCompositeAlphaMode_Auto;
    cfg.presentMode = WGPUPresentMode_Fifo;
    wgpuSurfaceConfigure(wgpuSurface, &cfg);
}

static int acquireTargetView(WGPUTextureView *outView, WGPUTexture *outSurfTex) {
    *outView = NULL;
    *outSurfTex = NULL;
    if (capturePath) {
        if (!outputView) return -1;
        *outView = outputView;
        return 0;
    }
    if (!wgpuSurface) return -1;
#ifdef G2_USE_PRESENT_BLIT
    if (sdlWindow) {
        int pw = 0, ph = 0;
        SDL_GetWindowSizeInPixels(sdlWindow, &pw, &ph);
        if (pw <= 0 || ph <= 0) return 1;
        if ((uint32_t)pw != surfW || (uint32_t)ph != surfH) configureWgpuSurface();
    }
#endif
    WGPUSurfaceTexture st = WGPU_SURFACE_TEXTURE_INIT;
    wgpuSurfaceGetCurrentTexture(wgpuSurface, &st);
    if (st.status == (WGPUSurfaceGetCurrentTextureStatus)WGPUSurfaceGetCurrentTextureStatus_Occluded ||
        st.status == WGPUSurfaceGetCurrentTextureStatus_Timeout) {
        if (st.texture) wgpuTextureRelease(st.texture);
        return 1; // Window occluded/minimized: skip frame cleanly.
    }
    if (st.status != WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal &&
        st.status != WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
        if (st.texture) wgpuTextureRelease(st.texture);
        configureWgpuSurface();
        st = (WGPUSurfaceTexture)WGPU_SURFACE_TEXTURE_INIT;
        wgpuSurfaceGetCurrentTexture(wgpuSurface, &st);
        if (st.status == (WGPUSurfaceGetCurrentTextureStatus)WGPUSurfaceGetCurrentTextureStatus_Occluded ||
            st.status == WGPUSurfaceGetCurrentTextureStatus_Timeout) {
            if (st.texture) wgpuTextureRelease(st.texture);
            return 1;
        }
        if (st.status != WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal &&
            st.status != WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
            fprintf(stderr, "game2d.metal: surface acquire failed (status=%d)\n", (int)st.status);
            if (st.texture) wgpuTextureRelease(st.texture);
            return -1;
        }
    }
    *outSurfTex = st.texture;
#ifdef G2_USE_PRESENT_BLIT
    *outView = outputView;
#else
    *outView = makeView2d(st.texture, g2SurfaceFormat);
#endif
    return *outView ? 0 : -1;
}

static int finishWgpuFrame(WGPUCommandEncoder enc, WGPUTextureView targetView, WGPUTexture surfTex);

#include "wgpu_math.inc"
#include "wgpu_png.inc"
#include "wgpu_prof.inc"
#include "wgpu_prof_hud.inc"
#include "wgpu_audio.inc"
#include "wgpu_skinning.inc"
#include "wgpu_materials.inc"
#include "wgpu_2d.inc"
#include "wgpu_render3d.inc"

static MapReq readbackReq[2];

static int writeCaptureStreamSlot(uint32_t slot) {
    uint64_t rbT0 = prof.active ? profNowNS() : 0;
    uint32_t w = g2Width, h = g2Height;
    uint32_t rawRow = w * 4;
    uint32_t alignedRow = (rawRow + 255u) & ~255u;
    size_t bufSize = (size_t)alignedRow * h;
    while (!readbackReq[slot].done) {
        wgpuDevicePoll(wgpuDev, false, NULL);
        if (!readbackReq[slot].done) SDL_DelayPrecise(200000);
    }
    readbackPending[slot] = false;
    if (readbackReq[slot].status != WGPUMapAsyncStatus_Success) return report("capture map failed");
    const uint8_t *mapped = (const uint8_t *)wgpuBufferGetConstMappedRange(readbackBuf[slot], 0, bufSize);
    if (!mapped) { wgpuBufferUnmap(readbackBuf[slot]); return report("capture read failed"); }
    int rc = 0;
    if (alignedRow == rawRow) {
        if (fwrite(mapped, (size_t)rawRow * h, 1, stdout) != 1) rc = report("stream write failed");
    } else {
        for (uint32_t y = 0; y < h; ++y) {
            if (fwrite(mapped + (size_t)y * alignedRow, rawRow, 1, stdout) != 1) {
                rc = report("stream write failed");
                break;
            }
        }
    }
    wgpuBufferUnmap(readbackBuf[slot]);
    if (prof.active) prof.cur.readbackWaitNS += (profNowNS() - rbT0);
    return rc;
}

static void flushCaptureStream(void) {
    if (!wgpuDev) return;
    uint32_t first = readbackIdx & 1u;
    if (readbackPending[first]) (void)writeCaptureStreamSlot(first);
    if (readbackPending[first ^ 1u]) (void)writeCaptureStreamSlot(first ^ 1u);
}

static int saveCaptureFrame(uint32_t slot) {
    uint32_t w = g2Width, h = g2Height;
    uint32_t rawRow = w * 4;
    uint32_t alignedRow = (rawRow + 255u) & ~255u;
    size_t bufSize = (size_t)alignedRow * h;
    if (strcmp(capturePath, "-") == 0) {
        readbackReq[slot] = (MapReq){ false, WGPUMapAsyncStatus_Error };
        WGPUBufferMapCallbackInfo cb = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
        cb.mode = WGPUCallbackMode_AllowSpontaneous;
        cb.callback = onMapDone;
        cb.userdata1 = &readbackReq[slot];
        wgpuBufferMapAsync(readbackBuf[slot], WGPUMapMode_Read, 0, bufSize, cb);
        readbackPending[slot] = true;
        readbackIdx++;
        uint32_t prev = readbackIdx & 1u;
        if (readbackPending[prev]) return writeCaptureStreamSlot(prev);
        return 0;
    }
    if (mapBufferSync(readbackBuf[slot], bufSize) != 0) return report("capture map failed");
    const uint8_t *mapped = (const uint8_t *)wgpuBufferGetConstMappedRange(readbackBuf[slot], 0, bufSize);
    if (!mapped) { wgpuBufferUnmap(readbackBuf[slot]); return report("capture read failed"); }

    int rc = 0;
    uint8_t *rgba = (uint8_t *)malloc((size_t)rawRow * h);
    if (!rgba) rc = report("PNG buffer allocation failed");
    else {
        bool isBGRA = (g2SurfaceFormat == WGPUTextureFormat_BGRA8Unorm);
        for (uint32_t y = 0; y < h; ++y) {
            const uint8_t *src = mapped + (size_t)y * alignedRow;
            uint8_t *dst = rgba + (size_t)y * rawRow;
            if (isBGRA) {
                for (uint32_t x = 0; x < w; ++x) {
                    dst[x * 4 + 0] = src[x * 4 + 2];
                    dst[x * 4 + 1] = src[x * 4 + 1];
                    dst[x * 4 + 2] = src[x * 4 + 0];
                    dst[x * 4 + 3] = src[x * 4 + 3];
                }
            } else {
                memcpy(dst, src, rawRow);
            }
        }
        if (g2_write_png_rgba(capturePath, w, h, rgba) != 0) rc = report("PNG write failed");
        free(rgba);
    }
    wgpuBufferUnmap(readbackBuf[slot]);
    return rc;
}

static int finishWgpuFrame(WGPUCommandEncoder enc, WGPUTextureView targetView, WGPUTexture surfTex) {
    profRenderHudOverlay(enc, targetView);
    uint32_t captureSlot = 0;
    if (capturePath) {
        bool isStream = (strcmp(capturePath, "-") == 0);
        captureSlot = isStream ? (readbackIdx & 1u) : 0u;
        if (isStream && readbackPending[captureSlot]) {
            if (writeCaptureStreamSlot(captureSlot) != 0) {
                wgpuCommandEncoderRelease(enc);
                return 1;
            }
        }
        uint32_t alignedRow = ((g2Width * 4) + 255u) & ~255u;
        size_t bufSize = (size_t)alignedRow * g2Height;
        if (bufSize > readbackCap[captureSlot]) {
            if (readbackBuf[captureSlot]) wgpuBufferRelease(readbackBuf[captureSlot]);
            WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
            bd.size = bufSize;
            bd.usage = WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead;
            readbackBuf[captureSlot] = wgpuDeviceCreateBuffer(wgpuDev, &bd);
            readbackCap[captureSlot] = bufSize;
            if (prof.active) prof.cur.bufferReallocs++;
        }
        WGPUTexelCopyTextureInfo src = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
        src.texture = outputTex;
        WGPUTexelCopyBufferInfo dst = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
        dst.buffer = readbackBuf[captureSlot];
        dst.layout.bytesPerRow = alignedRow;
        dst.layout.rowsPerImage = g2Height;
        WGPUExtent3D ext = { g2Width, g2Height, 1 };
        wgpuCommandEncoderCopyTextureToBuffer(enc, &src, &dst, &ext);
    }
#ifdef G2_USE_PRESENT_BLIT
    if (!capturePath && surfTex && presentPipe) {
        WGPUTextureView sv = makeView2d(surfTex, g2SurfaceFormat);
        if (sv) {
            WGPUBindGroupEntry e[2];
            e[0] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT;
            e[0].binding = 0; e[0].textureView = outputView;
            e[1] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT;
            e[1].binding = 1; e[1].sampler = presentSamp;
            WGPUBindGroupDescriptor bgd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
            bgd.layout = presentBGL; bgd.entryCount = 2; bgd.entries = e;
            WGPUBindGroup bg = wgpuDeviceCreateBindGroup(wgpuDev, &bgd);
            WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
            ca.view = sv; ca.loadOp = WGPULoadOp_Clear; ca.storeOp = WGPUStoreOp_Store;
            ca.clearValue = (WGPUColor){ 0.0, 0.0, 0.0, 1.0 };
            WGPUPassTimestampWrites tw;
            WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
            rpd.colorAttachmentCount = 1; rpd.colorAttachments = &ca;
            rpd.timestampWrites = profGpuPassWrites("gpu.present_blit", &tw);
            WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
            float fit = fminf((float)surfW / (float)g2Width, (float)surfH / (float)g2Height);
            float vw = (float)g2Width * fit, vh = (float)g2Height * fit;
            float vx = ((float)surfW - vw) * 0.5f, vy = ((float)surfH - vh) * 0.5f;
            wgpuRenderPassEncoderSetViewport(rp, vx, vy, vw, vh, 0.f, 1.f);
            wgpuRenderPassEncoderSetPipeline(rp, presentPipe);
            wgpuRenderPassEncoderSetBindGroup(rp, 0, bg, 0, NULL);
            wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
            wgpuRenderPassEncoderEnd(rp);
            wgpuRenderPassEncoderRelease(rp);
            wgpuBindGroupRelease(bg);
            wgpuTextureViewRelease(sv);
        }
    }
#endif
    profResolveGpuFrame(enc);
    profBeginC("wgpu.submit");
    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(enc, NULL);
    wgpuCommandEncoderRelease(enc);
    wgpuQueueSubmit(wgpuQueue, 1, &cmd);
    wgpuCommandBufferRelease(cmd);
    profSubmitGpuFrame();
    profEndC();
    if (capturePath) {
        profBeginC("wgpu.capture_readback");
        int rc = saveCaptureFrame(captureSlot);
        profEndC();
        return rc;
    }
    uint64_t presT0 = prof.active ? profNowNS() : 0;
    profBeginC("wgpu.present");
    wgpuSurfacePresent(wgpuSurface);
    profEndC();
    if (prof.active) prof.cur.presentWaitNS += (profNowNS() - presT0);
#ifndef G2_USE_PRESENT_BLIT
    if (targetView) wgpuTextureViewRelease(targetView);
#else
    (void)targetView;
#endif
    if (surfTex) wgpuTextureRelease(surfTex);
    return 0;
}

uint64_t g2_home(char *out, size_t capacity) {
    const char *home = getenv("HOME");
#ifdef _WIN32
    if (!home || !home[0]) home = getenv("USERPROFILE");
#endif
    if (!home) return 0;
    size_t len = strlen(home);
    if (len > capacity) return 0;
    memcpy(out, home, len);
    return len;
}

uint64_t g2_resources(char *out, size_t capacity) {
    return platformResourcesPath(out, capacity);
}

void g2_close(void) {
    held = 0;
    rendererOpen = false;
    windowOpen = false;
    windowFocused = false;
    nextFrameTime = 0.0;
    flushCaptureStream();
    profFlushAndReportOnExit();
    profCloseGpuQueries();
    closeProfHud();
    g2TimestampQuerySupported = false;
    g2TimestampPeriodNS = 1.0;
    stopAudio();
    close3d();
    close2d();
    closeSkin3d();
#ifdef G2_USE_PRESENT_BLIT
    if (presentPipe) { wgpuRenderPipelineRelease(presentPipe); presentPipe = NULL; }
    if (presentBGL) { wgpuBindGroupLayoutRelease(presentBGL); presentBGL = NULL; }
    if (presentSamp) { wgpuSamplerRelease(presentSamp); presentSamp = NULL; }
#endif
    if (outputView) { wgpuTextureViewRelease(outputView); outputView = NULL; }
    if (outputTex) { wgpuTextureRelease(outputTex); outputTex = NULL; }
    for (int i = 0; i < 2; ++i) {
        if (readbackBuf[i]) { wgpuBufferRelease(readbackBuf[i]); readbackBuf[i] = NULL; }
        readbackCap[i] = 0;
        readbackPending[i] = false;
    }
    readbackIdx = 0;
    if (wgpuSurface) { wgpuSurfaceUnconfigure(wgpuSurface); wgpuSurfaceRelease(wgpuSurface); wgpuSurface = NULL; }
    platformDestroySurfaceResources();
    if (sdlWindow) { SDL_DestroyWindow(sdlWindow); sdlWindow = NULL; }
    if (wgpuQueue) { wgpuQueueRelease(wgpuQueue); wgpuQueue = NULL; }
    if (wgpuDev) { wgpuDeviceRelease(wgpuDev); wgpuDev = NULL; }
    if (wgpuAdapter) { wgpuAdapterRelease(wgpuAdapter); wgpuAdapter = NULL; }
    if (wgpuInst) { wgpuInstanceRelease(wgpuInst); wgpuInst = NULL; }
    free(capturePath); capturePath = NULL;
    g2Width = g2Height = 0;
}

static void updateLetterboxRect(bool resizable) {
    if (!sdlWindow || !g2Width || !g2Height) return;
    int winW = 0, winH = 0;
    SDL_GetWindowSize(sdlWindow, &winW, &winH);
    if (winW <= 0 || winH <= 0) return;
    if (resizable) {
        float fit = fminf((float)winW / (float)g2Width, (float)winH / (float)g2Height);
        gameRectW = (float)g2Width * fit;
        gameRectH = (float)g2Height * fit;
        gameRectX = ((float)winW - gameRectW) * 0.5f;
        gameRectY = ((float)winH - gameRectH) * 0.5f;
    } else {
        gameRectX = 0.f; gameRectY = 0.f;
        gameRectW = (float)winW; gameRectH = (float)winH;
    }
    platformUpdateSurfaceLayout(sdlWindow, g2Width, g2Height, resizable);
}

static int setupRenderer(uint64_t w, uint64_t h, const char *shader, const char *path, bool use3d, bool custom) {
    profEnsureEnv();
    if (!w || !h || w > 8192 || h > 8192 || w * h > 16777216)
        return report("invalid render target size");
    g2Width = (uint32_t)w;
    g2Height = (uint32_t)h;
    g2SurfaceFormat = WGPUTextureFormat_BGRA8Unorm;

    if (path && path[0]) {
        capturePath = strdup(path);
        if (!capturePath) return 1;
        if (ensureWgpuDevice() != 0) return 1;
        if (!custom && (use3d ? setup3d(w, h) : setup2d(w, h, shader))) return 1;
        outputTex = makeTex2d(g2Width, g2Height, g2SurfaceFormat, 1,
            WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc);
        outputView = makeView2d(outputTex, g2SurfaceFormat);
        return outputView ? 0 : report("capture allocation failed");
    }

    if (!SDL_WasInit(SDL_INIT_VIDEO)) {
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
            return report(SDL_GetError());
    }
    if (!wgpuInst) {
        WGPUInstanceDescriptor id = WGPU_INSTANCE_DESCRIPTOR_INIT;
        wgpuInst = wgpuCreateInstance(&id);
        if (!wgpuInst) return report("WebGPU instance unavailable");
    }

    // Determine initial window size fitted to primary display.
    bool wantsSprites = false;
    if (!use3d && shader && shader[0]) {
        char *resolved = resolveShaderPath2d(shader);
        char *code = resolved ? readFileText(resolved) : NULL;
        if (code && strstr(code, "fn spriteVertex")) wantsSprites = true;
        free(code); free(resolved);
    }
    bool resizable = use3d || wantsSprites;
    int initW = (int)w, initH = (int)h;
    if (resizable) {
        SDL_Rect usable = { 0, 0, (int)w, (int)h };
        SDL_DisplayID disp = SDL_GetPrimaryDisplay();
        if (disp && SDL_GetDisplayUsableBounds(disp, &usable)) {
            double fit = fmin(1.0, fmin((double)usable.w * 0.88 / (double)w,
                                        (double)(usable.h - 60) * 0.90 / (double)h));
            if (fit > 0.1) {
                initW = (int)(w * fit);
                initH = (int)(h * fit);
            }
        }
    }
    SDL_WindowFlags flags = SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (resizable && !custom) flags |= SDL_WINDOW_RESIZABLE;
    sdlWindow = SDL_CreateWindow("Game2D • WebGPU", initW, initH, flags);
    if (!sdlWindow) return report(SDL_GetError());
    if (resizable && !custom) {
        SDL_SetWindowMinimumSize(sdlWindow, 480, (int)(480.0 * (double)h / (double)w));
        SDL_SetWindowAspectRatio(sdlWindow, (float)w / (float)h, (float)w / (float)h);
    }
    SDL_SetWindowPosition(sdlWindow, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    SDL_RaiseWindow(sdlWindow);

    wgpuSurface = platformCreateSurface(wgpuInst, sdlWindow, g2Width, g2Height);
    if (!wgpuSurface) return report("WebGPU surface creation failed");
    if (ensureWgpuDevice() != 0) return 1;

    // Pick a supported non-sRGB surface format (prefer BGRA8Unorm, fallback to RGBA8Unorm).
    WGPUSurfaceCapabilities caps = WGPU_SURFACE_CAPABILITIES_INIT;
    if (wgpuSurfaceGetCapabilities(wgpuSurface, wgpuAdapter, &caps) == WGPUStatus_Success) {
        bool hasBGRA = false, hasRGBA = false;
        for (size_t i = 0; i < caps.formatCount; ++i) {
            if (caps.formats[i] == WGPUTextureFormat_BGRA8Unorm) hasBGRA = true;
            if (caps.formats[i] == WGPUTextureFormat_RGBA8Unorm) hasRGBA = true;
        }
        if (hasBGRA) g2SurfaceFormat = WGPUTextureFormat_BGRA8Unorm;
        else if (hasRGBA) g2SurfaceFormat = WGPUTextureFormat_RGBA8Unorm;
        else if (caps.formatCount > 0) g2SurfaceFormat = caps.formats[0];
        wgpuSurfaceCapabilitiesFreeMembers(caps);
    }
    configureWgpuSurface();
#ifdef G2_USE_PRESENT_BLIT
    outputTex = makeTex2d(g2Width, g2Height, g2SurfaceFormat, 1,
        WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding);
    outputView = makeView2d(outputTex, g2SurfaceFormat);
    if (!outputView) return report("present target allocation failed");
    {
        WGPUShaderModule pmod = makeShaderWGSL(presentWGSL, "present");
        if (!pmod) return 1;
        WGPUBindGroupLayoutEntry pe[2];
        pe[0] = (WGPUBindGroupLayoutEntry)WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        pe[0].binding = 0; pe[0].visibility = WGPUShaderStage_Fragment;
        pe[0].texture.sampleType = WGPUTextureSampleType_Float;
        pe[0].texture.viewDimension = WGPUTextureViewDimension_2D;
        pe[1] = (WGPUBindGroupLayoutEntry)WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        pe[1].binding = 1; pe[1].visibility = WGPUShaderStage_Fragment;
        pe[1].sampler.type = WGPUSamplerBindingType_Filtering;
        WGPUBindGroupLayoutDescriptor pbld = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
        pbld.entryCount = 2; pbld.entries = pe;
        presentBGL = wgpuDeviceCreateBindGroupLayout(wgpuDev, &pbld);
        WGPUPipelineLayoutDescriptor ppld = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
        ppld.bindGroupLayoutCount = 1; ppld.bindGroupLayouts = &presentBGL;
        WGPUPipelineLayout ppl = wgpuDeviceCreatePipelineLayout(wgpuDev, &ppld);
        WGPUColorTargetState pct = WGPU_COLOR_TARGET_STATE_INIT;
        pct.format = g2SurfaceFormat;
        WGPUFragmentState pfs = WGPU_FRAGMENT_STATE_INIT;
        pfs.module = pmod; pfs.entryPoint = strView("fs");
        pfs.targetCount = 1; pfs.targets = &pct;
        WGPURenderPipelineDescriptor prpd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
        prpd.layout = ppl; prpd.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        prpd.vertex.module = pmod; prpd.vertex.entryPoint = strView("vs");
        prpd.fragment = &pfs;
        presentPipe = wgpuDeviceCreateRenderPipeline(wgpuDev, &prpd);
        wgpuPipelineLayoutRelease(ppl);
        wgpuShaderModuleRelease(pmod);
        WGPUSamplerDescriptor psd = WGPU_SAMPLER_DESCRIPTOR_INIT;
        psd.addressModeU = psd.addressModeV = WGPUAddressMode_ClampToEdge;
        psd.minFilter = psd.magFilter = WGPUFilterMode_Linear;
        presentSamp = wgpuDeviceCreateSampler(wgpuDev, &psd);
        if (!presentPipe || !presentSamp) return report("present pipeline failed");
    }
#endif

    if (!custom && (use3d ? setup3d(w, h) : setup2d(w, h, shader))) return 1;
    updateLetterboxRect(resizable);
    windowOpen = true;
    windowFocused = true;
    nextFrameTime = 0.0;
    return 0;
}

int g2_open_pass(G2Context *ctx, uint32_t w, uint32_t h, const char *path) {
    if (!ctx || rendererOpen) return report("invalid custom renderer");
    rendererOpen = true;
    if (setupRenderer(w, h, NULL, path, true, true)) {
        g2_close();
        return 1;
    }
    *ctx = (G2Context){wgpuDev, wgpuQueue, wgpuAdapter, g2SurfaceFormat, sdlWindow};
    return 0;
}

int g2_begin_pass(G2Frame *frame) {
    *frame = (G2Frame){0};
    int status = acquireTargetView(&frame->target, &frame->surface);
    if (!status) frame->encoder = wgpuDeviceCreateCommandEncoder(wgpuDev, NULL);
    return status;
}

int g2_finish_pass(G2Frame *frame) {
    int status = finishWgpuFrame(frame->encoder, frame->target, frame->surface);
    *frame = (G2Frame){0};
    return status;
}

static int openRenderer(uint64_t w, uint64_t h, const char *s, size_t n,
                        const char *p, size_t m, bool use3d) {
    if (rendererOpen) return report("open once on main thread");
    char *shader = n ? copyCStr(s, n) : NULL;
    char *path = m ? copyCStr(p, m) : NULL;
    if ((n && !shader) || (m && !path)) { free(shader); free(path); return report("invalid UTF-8 path"); }
    rendererOpen = true;
    int status = setupRenderer(w, h, shader, path, use3d, false);
    free(shader);
    free(path);
    if (status) g2_close();
    return status;
}

int g2_open(uint64_t w, uint64_t h, const char *s, size_t n, const char *p, size_t m) {
    return openRenderer(w, h, s, n, p, m, false);
}

int g2_open3d(uint64_t w, uint64_t h, const char *p, size_t m) {
    return openRenderer(w, h, "", 0, p, m, true);
}

void g2_title(const char *text, size_t len) {
    if (!sdlWindow || !text) return;
    char *s = copyCStr(text, len);
    if (s) {
        SDL_SetWindowTitle(sdlWindow, s);
        free(s);
    }
}

unsigned g2_pointer(void) {
    if (!sdlWindow || gameRectW <= 0.f || gameRectH <= 0.f) return 0;
    float px = eventPointX, py = eventPointY;
    if (!hasEventPoint) SDL_GetMouseState(&px, &py);
    float nx = (px - gameRectX) / gameRectW;
    float ny = (py - gameRectY) / gameRectH;
    nx = fmaxf(0.f, fminf(1.f, nx));
    ny = fmaxf(0.f, fminf(1.f, ny));
    unsigned x = (unsigned)(65535.f * nx);
    unsigned y = (unsigned)(65535.f * ny);
    return x | (y << 16);
}

static unsigned pollSurface(bool combat) {
    if (capturePath) return 0;
    refreshShader2d();
    unsigned keys = 0;
    hasEventPoint = false;
    bool resizable = hasSprites2d || depth3d != NULL;
    updateLetterboxRect(resizable);

    const double framePeriod = 1.0 / 60.0;
    double now = nowSeconds();
    if (nextFrameTime <= 0.0) {
        nextFrameTime = now + framePeriod;
    } else {
        double delay = nextFrameTime - now;
        if (delay > 0.0) {
            if (delay > framePeriod * 2.0) delay = framePeriod;
            uint64_t slT0 = prof.active ? profNowNS() : 0;
            SDL_DelayPrecise((Uint64)(delay * 1e9));
            if (prof.active) prof.cur.paceSleepNS += (profNowNS() - slT0);
            now = nowSeconds();
        }
        // Keep steady 60 Hz cadence across normal jitter, but reset cleanly if
        // stalled by more than one frame (e.g. pause, window drag, VSync phase)
        // so we neither accumulate drift nor burst-run frames back-to-back.
        if (now - nextFrameTime > framePeriod) {
            nextFrameTime = now + framePeriod;
        } else {
            nextFrameTime += framePeriod;
        }
    }

    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                windowOpen = false;
                return 1;
            case SDL_EVENT_WINDOW_FOCUS_LOST:
                windowFocused = false;
                held = 0;
                break;
            case SDL_EVENT_WINDOW_FOCUS_GAINED:
                windowFocused = true;
                break;
            case SDL_EVENT_WINDOW_RESIZED:
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                updateLetterboxRect(resizable);
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                if (ev.button.button == SDL_BUTTON_LEFT && (hasSprites2d || depth3d)) {
                    float mx = ev.button.x, my = ev.button.y;
                    if (mx >= gameRectX && mx <= gameRectX + gameRectW &&
                        my >= gameRectY && my <= gameRectY + gameRectH) {
                        held |= 512;
                        keys |= 512;
                        eventPointX = mx; eventPointY = my; hasEventPoint = true;
                    }
                }
                break;
            case SDL_EVENT_MOUSE_MOTION:
                if ((hasSprites2d || depth3d) && (held & 512)) {
                    eventPointX = ev.motion.x; eventPointY = ev.motion.y; hasEventPoint = true;
                }
                break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (ev.button.button == SDL_BUTTON_LEFT) {
                    if ((hasSprites2d || depth3d) && (held & 512)) {
                        eventPointX = ev.button.x; eventPointY = ev.button.y; hasEventPoint = true;
                    }
                    held &= ~512u;
                }
                break;
            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_KEY_UP: {
                bool down = (ev.type == SDL_EVENT_KEY_DOWN);
                bool repeat = ev.key.repeat;
                SDL_Scancode sc = ev.key.scancode;
                SDL_Keymod mod = ev.key.mod;
#ifdef __APPLE__
                bool primaryMod = (mod & SDL_KMOD_GUI) != 0;
#else
                bool primaryMod = (mod & SDL_KMOD_CTRL) != 0;
#endif
                unsigned bit = 0;
                if (down && !repeat && sc == SDL_SCANCODE_F3) {
                    profEnsureEnv();
                    if (mod & SDL_KMOD_SHIFT) prof.hudMode = (prof.hudMode + 1u) % 3u;
                    else prof.hudMode = prof.hudMode ? 0u : 1u;
                    if (prof.hudMode > 0) {
                        prof.active = true;
                        prof.traceEnabled = true;
                    }
                    continue;
                }
                if (down && !repeat && sc == SDL_SCANCODE_F4 && prof.active) {
                    profDumpInstantSnapshot();
                    continue;
                }
                if (resizable && down && primaryMod &&
                    (sc == SDL_SCANCODE_Q || sc == SDL_SCANCODE_W)) return 1;
                if (depth3d && down && !repeat) {
                    if (primaryMod) {
                        if (!combat && sc == SDL_SCANCODE_S) { keys |= 262144; continue; }
                        if (sc == SDL_SCANCODE_Z) {
                            keys |= (mod & SDL_KMOD_SHIFT) ? 1048576 : 524288;
                            continue;
                        }
                    } else if (sc == SDL_SCANCODE_TAB) keys |= 2097152;
                    else if (sc == SDL_SCANCODE_J) keys |= 1073741824u;
                    else if (sc == SDL_SCANCODE_K) keys |= 2147483648u;
                    else if (sc == SDL_SCANCODE_L) keys |= 4194304;
                    else if (sc == SDL_SCANCODE_M) keys |= 4096;
                    else if (sc == SDL_SCANCODE_H) keys |= 8388608;
                    else if (!combat && sc == SDL_SCANCODE_B) keys |= 16777216;
                    else if (combat && sc == SDL_SCANCODE_B) keys |= 1024;
                    else if (combat && sc == SDL_SCANCODE_V) keys |= 262144;
                    else if (combat && sc == SDL_SCANCODE_C) keys |= 16777216;
                    else if (combat && sc == SDL_SCANCODE_U) keys |= 33554432u;
                    else if (combat && sc == SDL_SCANCODE_I) keys |= 67108864u;
                    else if (combat && sc == SDL_SCANCODE_O) keys |= 134217728u;
                    else if (combat && sc == SDL_SCANCODE_G) keys |= 268435456u;
                    else if (combat && (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER))
                        keys |= 536870912u;
                    else if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_4)
                        keys |= 33554432u << (sc - SDL_SCANCODE_1);
                    else if (sc == SDL_SCANCODE_5) keys |= 536870912u;
                }
                if (resizable && !primaryMod) {
                    if (hasSprites2d && sc == SDL_SCANCODE_SPACE) bit = 1024;
                    if (down && !repeat && sc == SDL_SCANCODE_P) keys |= 2048;
                    if (hasSprites2d && down && !repeat && sc == SDL_SCANCODE_M) keys |= 4096;
                    if (down && !repeat && sc == SDL_SCANCODE_F) {
                        bool isFS = (SDL_GetWindowFlags(sdlWindow) & SDL_WINDOW_FULLSCREEN) != 0;
                        SDL_SetWindowFullscreen(sdlWindow, !isFS);
                    }
                }
                switch (sc) {
                    case SDL_SCANCODE_LEFT: bit = 4; break;
                    case SDL_SCANCODE_RIGHT: bit = 8; break;
                    case SDL_SCANCODE_DOWN: bit = 16; break;
                    case SDL_SCANCODE_A: bit = 64; break;
                    case SDL_SCANCODE_D: bit = 128; break;
                    case SDL_SCANCODE_S: bit = 256; break;
                    case SDL_SCANCODE_ESCAPE: if (down) return 1; break;
                    case SDL_SCANCODE_R: if (down && !repeat) keys |= 2; break;
                    case SDL_SCANCODE_W:
                    case SDL_SCANCODE_UP:
                        if (depth3d) { bit = (sc == SDL_SCANCODE_W) ? 16384 : 131072; break; }
                        // fall through
                    case SDL_SCANCODE_SPACE:
                        if (down && !repeat) keys |= 32;
                        break;
                    case SDL_SCANCODE_Q:
                    case SDL_SCANCODE_E:
                        if (depth3d) bit = (sc == SDL_SCANCODE_Q) ? 32768 : 65536;
                        break;
                    default: break;
                }
                if (down) held |= bit;
                else held &= ~bit;
                break;
            }
            default: break;
        }
    }
    if (!windowFocused || (keys & 2)) held = 0;
    if (resizable && !windowFocused) keys |= 8192;
    if (held & 131072) keys |= 16384;
    return windowOpen ? (keys | (held & ~131072u)) : 1;
}

unsigned g2_poll(void) { return pollSurface(false); }
unsigned g2_poll_combat(void) { return pollSurface(true); }
