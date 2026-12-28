import Foundation
import Metal
import MetalKit
import QuartzCore

/// Shared macOS (`AppKit`) + iOS (`UIKit`) `MTKViewDelegate` driving Chrono Dash at 60 Hz over Metal.
@MainActor
final class MetalGameRenderer: NSObject, MTKViewDelegate {
    private static let fixedStepSeconds: Double = 1.0 / 60.0
    private static let targetAspect: Double = 16.0 / 9.0

    let bridge = BloodEngineBridge()
    let audioEngine = GameAudioEngine()
    let inputHub: GameInputHub
    let hudStore: GameHudStore

    private var device: MTLDevice?
    private var commandQueue: MTLCommandQueue?
    private var clearPipeline: MTLRenderPipelineState?
    private var alphaPipeline: MTLRenderPipelineState?
    private var additivePipeline: MTLRenderPipelineState?
    private var quadBuffer: MTLBuffer?
    private var quadBufferCapacityBytes: Int = 0

    private var lastFrameTimestamp: CFTimeInterval = 0
    private var stepAccumulator: Double = 0
    private var currentDrawableSize: CGSize = .zero
    private var currentScale: CGFloat = 2.0
    private var isConfigured = false

    init(inputHub: GameInputHub, hudStore: GameHudStore) {
        self.inputHub = inputHub
        self.hudStore = hudStore
        super.init()
    }

    func attach(to view: MTKView) {
        guard let mtlDevice = view.device ?? MTLCreateSystemDefaultDevice() else {
            hudStore.errorMessage = "Metal device unavailable"
            return
        }
        view.device = mtlDevice
        view.colorPixelFormat = .bgra8Unorm
        view.depthStencilPixelFormat = .invalid
        view.preferredFramesPerSecond = 60
        view.enableSetNeedsDisplay = false
        view.isPaused = false
        view.framebufferOnly = true
        view.clearColor = MTLClearColor(red: 0.0235, green: 0.0353, blue: 0.0745, alpha: 1.0)
        view.delegate = self

        if !isConfigured {
            configure(device: mtlDevice, pixelFormat: view.colorPixelFormat, initialView: view)
        }
    }

    func shutdown() {
        audioEngine.stop()
        bridge.shutdown()
    }

    private func configure(device: MTLDevice, pixelFormat: MTLPixelFormat, initialView: MTKView) {
        self.device = device
        self.commandQueue = device.makeCommandQueue()

        guard let library = loadShaderLibrary(device: device) else {
            hudStore.errorMessage = "Failed to load Metal shader library"
            return
        }
        guard buildPipelines(device: device, library: library, pixelFormat: pixelFormat) else {
            return
        }

        let scale = displayScale(for: initialView)
        let drawable = initialView.drawableSize
        let initialW = drawable.width > 64 ? UInt32(max(64, (drawable.width / scale).rounded())) : 960
        let initialH = drawable.height > 36 ? UInt32(max(36, (drawable.height / scale).rounded())) : 540
        let fitted = fittedLogicalPlayfield(width: Double(initialW), height: Double(initialH))

        guard bridge.initialize(device: device, seed: 1337, width: fitted.0, height: fitted.1) else {
            hudStore.errorMessage = bridge.lastErrorMessage ?? "Failed to initialize Blood engine"
            return
        }

        audioEngine.start()
        hudStore.update(hud: bridge.hud, error: bridge.lastErrorMessage)
        isConfigured = true
    }

    private func loadShaderLibrary(device: MTLDevice) -> MTLLibrary? {
        if let url = Bundle.main.url(forResource: "default", withExtension: "metallib"),
           let lib = try? device.makeLibrary(URL: url) {
            return lib
        }
        if let lib = device.makeDefaultLibrary() {
            return lib
        }
        if let url = Bundle.main.url(forResource: "Shaders", withExtension: "metal"),
           let source = try? String(contentsOf: url, encoding: .utf8),
           let lib = try? device.makeLibrary(source: source, options: nil) {
            return lib
        }
        // Fallback when running directly from a dev directory outside a bundle.
        let devPaths = [
            "platforms/apple/Shared/Shaders.metal",
            "Shared/Shaders.metal",
        ]
        for path in devPaths {
            if let source = try? String(contentsOfFile: path, encoding: .utf8),
               let lib = try? device.makeLibrary(source: source, options: nil) {
                return lib
            }
        }
        return nil
    }

    private func buildPipelines(
        device: MTLDevice,
        library: MTLLibrary,
        pixelFormat: MTLPixelFormat
    ) -> Bool {
        guard let clearVert = library.makeFunction(name: "clearStageVertex"),
              let clearFrag = library.makeFunction(name: "clearStageFragment"),
              let spriteVert = library.makeFunction(name: "spriteVertex"),
              let spriteFrag = library.makeFunction(name: "spriteFragment") else {
            hudStore.errorMessage = "Missing Metal shader entry points"
            return false
        }

        do {
            let clearDesc = MTLRenderPipelineDescriptor()
            clearDesc.vertexFunction = clearVert
            clearDesc.fragmentFunction = clearFrag
            clearDesc.colorAttachments[0].pixelFormat = pixelFormat
            self.clearPipeline = try device.makeRenderPipelineState(descriptor: clearDesc)

            let alphaDesc = MTLRenderPipelineDescriptor()
            alphaDesc.vertexFunction = spriteVert
            alphaDesc.fragmentFunction = spriteFrag
            alphaDesc.colorAttachments[0].pixelFormat = pixelFormat
            alphaDesc.colorAttachments[0].isBlendingEnabled = true
            alphaDesc.colorAttachments[0].rgbBlendOperation = .add
            alphaDesc.colorAttachments[0].alphaBlendOperation = .add
            alphaDesc.colorAttachments[0].sourceRGBBlendFactor = .sourceAlpha
            alphaDesc.colorAttachments[0].destinationRGBBlendFactor = .oneMinusSourceAlpha
            alphaDesc.colorAttachments[0].sourceAlphaBlendFactor = .one
            alphaDesc.colorAttachments[0].destinationAlphaBlendFactor = .oneMinusSourceAlpha
            self.alphaPipeline = try device.makeRenderPipelineState(descriptor: alphaDesc)

            let addDesc = MTLRenderPipelineDescriptor()
            addDesc.vertexFunction = spriteVert
            addDesc.fragmentFunction = spriteFrag
            addDesc.colorAttachments[0].pixelFormat = pixelFormat
            addDesc.colorAttachments[0].isBlendingEnabled = true
            addDesc.colorAttachments[0].rgbBlendOperation = .add
            addDesc.colorAttachments[0].alphaBlendOperation = .add
            addDesc.colorAttachments[0].sourceRGBBlendFactor = .sourceAlpha
            addDesc.colorAttachments[0].destinationRGBBlendFactor = .one
            addDesc.colorAttachments[0].sourceAlphaBlendFactor = .one
            addDesc.colorAttachments[0].destinationAlphaBlendFactor = .one
            self.additivePipeline = try device.makeRenderPipelineState(descriptor: addDesc)
            return true
        } catch {
            hudStore.errorMessage = "Metal pipeline error: \(error.localizedDescription)"
            return false
        }
    }

    func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) {
        updateViewportIfNeeded(view: view, drawableSize: size)
    }

    func draw(in view: MTKView) {
        guard isConfigured, bridge.isReady else { return }

        let drawableSize = view.drawableSize
        guard drawableSize.width >= 2 && drawableSize.height >= 2 else { return }
        updateViewportIfNeeded(view: view, drawableSize: drawableSize)

        let steps = computeFixedStepCount()
        if steps > 0 {
            for _ in 0..<steps {
                let input = inputHub.consumeTickInput()
                if bridge.step(input) {
                    if bridge.pcmWrittenFloats > 0 {
                        bridge.pcmFloats.withUnsafeBufferPointer { buf in
                            audioEngine.enqueueInterleavedStereo(buf, floatCount: bridge.pcmWrittenFloats)
                        }
                    }
                }
            }
            hudStore.update(hud: bridge.hud, error: bridge.lastErrorMessage)
        }

        renderCurrentFrame(in: view, drawableSize: drawableSize)
    }

    private func computeFixedStepCount() -> Int {
        let now = CACurrentMediaTime()
        if lastFrameTimestamp <= 0 {
            lastFrameTimestamp = now
            return 1
        }
        let dt = max(0.0, min(now - lastFrameTimestamp, 0.05))
        lastFrameTimestamp = now

        // Snap steady 60 Hz display intervals directly to 1 tick so VSync jitter never causes double-stepping.
        if dt >= 0.011 && dt <= 0.022 && stepAccumulator < Self.fixedStepSeconds {
            stepAccumulator = 0
            return 1
        }

        stepAccumulator += dt
        var steps = 0
        while stepAccumulator >= Self.fixedStepSeconds && steps < 3 {
            stepAccumulator -= Self.fixedStepSeconds
            steps += 1
        }
        return steps
    }

    private func updateViewportIfNeeded(view: MTKView, drawableSize: CGSize) {
        guard drawableSize.width >= 2 && drawableSize.height >= 2 else { return }
        let scale = displayScale(for: view)
        if drawableSize == currentDrawableSize && abs(scale - currentScale) < 0.01 {
            return
        }
        currentDrawableSize = drawableSize
        currentScale = scale

        let pointW = Double(drawableSize.width / scale)
        let pointH = Double(drawableSize.height / scale)
        let fitted = fittedLogicalPlayfield(width: pointW, height: pointH)
        bridge.resize(width: fitted.0, height: fitted.1)
    }

    private func displayScale(for view: MTKView) -> CGFloat {
        #if os(macOS)
        if let backing = view.window?.backingScaleFactor, backing > 0 {
            return backing
        }
        if let layerScale = view.layer?.contentsScale, layerScale > 0 {
            return layerScale
        }
        return 2.0
        #else
        if view.contentScaleFactor > 0 {
            return view.contentScaleFactor
        }
        return max(1.0, view.traitCollection.displayScale)
        #endif
    }

    private func fittedLogicalPlayfield(width: Double, height: Double) -> (UInt32, UInt32) {
        let w = max(64.0, width)
        let h = max(36.0, height)
        let fittedW: Double
        let fittedH: Double
        if w / h > Self.targetAspect {
            fittedH = h
            fittedW = h * Self.targetAspect
        } else {
            fittedW = w
            fittedH = w / Self.targetAspect
        }
        let outW = UInt32(max(64.0, min(1920.0, fittedW.rounded())))
        let outH = UInt32(max(36.0, min(1080.0, fittedH.rounded())))
        return (outW, outH)
    }

    private func fittedDrawableRect(drawableSize: CGSize) -> (x: Double, y: Double, w: Double, h: Double) {
        let dw = Double(drawableSize.width)
        let dh = Double(drawableSize.height)
        let vpW: Double
        let vpH: Double
        if dw / dh > Self.targetAspect {
            vpH = dh
            vpW = floor(dh * Self.targetAspect)
        } else {
            vpW = dw
            vpH = floor(dw / Self.targetAspect)
        }
        let clampedW = max(1.0, min(dw, vpW))
        let clampedH = max(1.0, min(dh, vpH))
        let vpX = floor((dw - clampedW) * 0.5)
        let vpY = floor((dh - clampedH) * 0.5)
        return (vpX, vpY, clampedW, clampedH)
    }

    private func ensureQuadBuffer(device: MTLDevice, byteCount: Int) -> MTLBuffer? {
        if byteCount <= quadBufferCapacityBytes, let existing = quadBuffer {
            return existing
        }
        let nextCap = max(byteCount, max(quadBufferCapacityBytes * 2, 16384))
        guard let buf = device.makeBuffer(length: nextCap, options: [.storageModeShared]) else {
            return nil
        }
        quadBuffer = buf
        quadBufferCapacityBytes = nextCap
        return buf
    }

    private func renderCurrentFrame(in view: MTKView, drawableSize: CGSize) {
        guard let device,
              let commandQueue,
              let clearPipeline,
              let alphaPipeline,
              let additivePipeline,
              let passDesc = view.currentRenderPassDescriptor,
              let drawable = view.currentDrawable,
              let cmdBuf = commandQueue.makeCommandBuffer(),
              let encoder = cmdBuf.makeRenderCommandEncoder(descriptor: passDesc) else {
            return
        }

        let rect = fittedDrawableRect(drawableSize: drawableSize)
        encoder.setViewport(MTLViewport(
            originX: rect.x,
            originY: rect.y,
            width: rect.w,
            height: rect.h,
            znear: 0.0,
            zfar: 1.0
        ))
        encoder.setScissorRect(MTLScissorRect(
            x: max(0, Int(rect.x)),
            y: max(0, Int(rect.y)),
            width: max(1, min(Int(drawableSize.width) - max(0, Int(rect.x)), Int(rect.w))),
            height: max(1, min(Int(drawableSize.height) - max(0, Int(rect.y)), Int(rect.h)))
        ))

        var uniforms = bridge.makeFrameUniforms()
        encoder.setVertexBytes(&uniforms, length: MemoryLayout<GpuFrameUniforms>.stride, index: 1)
        encoder.setFragmentBytes(&uniforms, length: MemoryLayout<GpuFrameUniforms>.stride, index: 1)

        // Fill the centered 16:9 playfield with Blood's room clear color while outer margins remain #060913.
        encoder.setRenderPipelineState(clearPipeline)
        encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)

        let qCount = bridge.quadCount
        if qCount > 0 {
            let quadBytes = qCount * BloodEngineBridge.quadStrideFloats * MemoryLayout<Float>.stride
            if let qBuf = ensureQuadBuffer(device: device, byteCount: quadBytes) {
                bridge.quadFloats.withUnsafeBytes { raw in
                    if let base = raw.baseAddress {
                        memcpy(qBuf.contents(), base, quadBytes)
                    }
                }

                encoder.setVertexBuffer(qBuf, offset: 0, index: 0)
                if !bridge.boundTextureSlots.isEmpty {
                    encoder.setFragmentTextures(
                        bridge.boundTextureSlots,
                        range: 0..<bridge.boundTextureSlots.count
                    )
                }

                // Batch contiguous same-blend runs (typically 1 alpha draw call + 1 additive draw call).
                var runStart = 0
                while runStart < qCount {
                    let firstFlags = UInt32(bridge.quadFloats[runStart * BloodEngineBridge.quadStrideFloats + 25].rounded())
                    let isAdditive = (firstFlags & 2) != 0
                    var runEnd = runStart + 1
                    while runEnd < qCount {
                        let f = UInt32(bridge.quadFloats[runEnd * BloodEngineBridge.quadStrideFloats + 25].rounded())
                        if ((f & 2) != 0) != isAdditive { break }
                        runEnd += 1
                    }
                    encoder.setRenderPipelineState(isAdditive ? additivePipeline : alphaPipeline)
                    encoder.drawPrimitives(
                        type: .triangle,
                        vertexStart: 0,
                        vertexCount: 6,
                        instanceCount: runEnd - runStart,
                        baseInstance: runStart
                    )
                    runStart = runEnd
                }
            }
        }

        encoder.endEncoding()
        cmdBuf.present(drawable)
        cmdBuf.commit()
    }
}
