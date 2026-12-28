import Foundation
import Metal
import simd

/// Bitmask flags accepted by `game2d_step(move_x, aim_y, flags, room_select)`.
struct GameInputFlags: OptionSet, Sendable {
    let rawValue: UInt32

    static let jump        = GameInputFlags(rawValue: 1 << 0)
    static let dash        = GameInputFlags(rawValue: 1 << 1)
    static let rewind      = GameInputFlags(rawValue: 1 << 2)
    static let toggleGhost = GameInputFlags(rawValue: 1 << 3)
    static let restart     = GameInputFlags(rawValue: 1 << 4)
}

/// Per-tick control vector sampled once per 60 Hz simulation step.
struct GameStepInput: Sendable {
    var moveX: Float = 0
    var aimY: Float = 0
    var flags: GameInputFlags = []
    var roomSelect: UInt32 = 0
}

/// Flat HUD telemetry decoded from `game2d_copy_hud_state` (12 floats, zero JSON).
struct GameHudSnapshot: Equatable, Sendable {
    var roomNumber: Int = 1
    var tick: Int = 0
    var score: Float = 0
    var health: Float = 100
    var deaths: Int = 0
    var dashReady: Bool = true
    var rewinding: Bool = false
    var rewindFuel: Float = 0
    var ghostEnabled: Bool = true
    var cleared: Bool = false
    var playfieldWidth: Float = 960
    var playfieldHeight: Float = 540

    var roomIndexLabel: String {
        let clamped = max(1, min(3, roomNumber))
        return String(format: "%02d / 03", clamped)
    }

    var roomTitle: String {
        switch roomNumber {
        case 1: return "Cavern Threshold"
        case 2: return "Crumble Spire"
        case 3: return "Summit Gauntlet"
        default: return "Chrono Dash"
        }
    }

    var formattedClock: String {
        let totalCentis = (max(0, tick) * 100) / 60
        let minutes = totalCentis / 6000
        let seconds = (totalCentis / 100) % 60
        let centis = totalCentis % 100
        return String(format: "%02d:%02d.%02d", minutes, seconds, centis)
    }

    var formattedRewindSeconds: String {
        let secs = max(0.0, min(1.0, rewindFuel)) * 6.0
        return String(format: "%.1fs", secs)
    }
}

/// Byte-identical to `Light2D` in `Shaders.metal` (32 bytes = 8 floats).
struct GpuLight2D {
    var geom: SIMD4<Float> = .zero
    var color: SIMD4<Float> = .zero
}

/// Byte-identical to `FrameUniforms` in `Shaders.metal` (1072 bytes).
struct GpuFrameUniforms {
    var viewportAndCounts: SIMD4<Float> = .zero
    var ambient: SIMD4<Float> = SIMD4<Float>(1, 1, 1, 1)
    var clearColor: SIMD4<Float> = SIMD4<Float>(0.07, 0.09, 0.12, 1.0)
    var lights: (
        GpuLight2D, GpuLight2D, GpuLight2D, GpuLight2D,
        GpuLight2D, GpuLight2D, GpuLight2D, GpuLight2D,
        GpuLight2D, GpuLight2D, GpuLight2D, GpuLight2D,
        GpuLight2D, GpuLight2D, GpuLight2D, GpuLight2D,
        GpuLight2D, GpuLight2D, GpuLight2D, GpuLight2D,
        GpuLight2D, GpuLight2D, GpuLight2D, GpuLight2D,
        GpuLight2D, GpuLight2D, GpuLight2D, GpuLight2D,
        GpuLight2D, GpuLight2D, GpuLight2D, GpuLight2D
    ) = (
        GpuLight2D(), GpuLight2D(), GpuLight2D(), GpuLight2D(),
        GpuLight2D(), GpuLight2D(), GpuLight2D(), GpuLight2D(),
        GpuLight2D(), GpuLight2D(), GpuLight2D(), GpuLight2D(),
        GpuLight2D(), GpuLight2D(), GpuLight2D(), GpuLight2D(),
        GpuLight2D(), GpuLight2D(), GpuLight2D(), GpuLight2D(),
        GpuLight2D(), GpuLight2D(), GpuLight2D(), GpuLight2D(),
        GpuLight2D(), GpuLight2D(), GpuLight2D(), GpuLight2D(),
        GpuLight2D(), GpuLight2D(), GpuLight2D(), GpuLight2D()
    )

    mutating func setLight(at index: Int, _ light: GpuLight2D) {
        guard index >= 0 && index < 32 else { return }
        withUnsafeMutablePointer(to: &lights) { ptr in
            ptr.withMemoryRebound(to: GpuLight2D.self, capacity: 32) { arr in
                arr[index] = light
            }
        }
    }
}

/// Safe MainActor-confined Swift wrapper around the Blood C-ABI static library (`game2d_ffi.h`).
@MainActor
final class BloodEngineBridge {
    static let quadStrideFloats = 28
    static let lightStrideFloats = 8
    static let maxLights = 32
    static let maxAtlases = 32
    static let ambientFloatCount = 7
    static let hudFloatCount = 12
    static let pcmFloatCount = 1600

    private var threadEntered = false
    private var engineInitialized = false
    private var lastWidth: UInt32 = 0
    private var lastHeight: UInt32 = 0

    private(set) var atlasTextures: [MTLTexture] = []
    private(set) var fallbackTexture: MTLTexture?
    private(set) var boundTextureSlots: [MTLTexture] = []

    private(set) var quadCount: Int = 0
    private(set) var quadFloats: [Float] = Array(repeating: 0, count: 256 * quadStrideFloats)
    private(set) var lightCount: Int = 0
    private(set) var lightFloats: [Float] = Array(repeating: 0, count: maxLights * lightStrideFloats)
    private(set) var ambientFloats: [Float] = Array(repeating: 0, count: ambientFloatCount)
    private(set) var hudFloats: [Float] = Array(repeating: 0, count: hudFloatCount)
    private(set) var pcmFloats: [Float] = Array(repeating: 0, count: pcmFloatCount)
    private(set) var pcmWrittenFloats: Int = 0
    private(set) var hud = GameHudSnapshot()
    private(set) var lastErrorMessage: String?

    var isReady: Bool { engineInitialized }

    func initialize(device: MTLDevice, seed: UInt32 = 1337, width: UInt32 = 960, height: UInt32 = 540) -> Bool {
        if !threadEntered {
            let enterRc = blood_thread_enter()
            if enterRc != 0 {
                lastErrorMessage = "blood_thread_enter failed (\(enterRc))"
                return false
            }
            threadEntered = true
        }

        let safeW = max(width, 64)
        let safeH = max(height, 36)
        let rc = game2d_init(seed, safeW, safeH)
        guard rc == 0 else {
            lastErrorMessage = formatTrap(prefix: "game2d_init failed (\(rc))")
            return false
        }

        engineInitialized = true
        lastWidth = safeW
        lastHeight = safeH
        lastErrorMessage = nil

        uploadAtlases(device: device)
        refreshFrameBuffers(copyAudio: false)
        return true
    }

    func resize(width: UInt32, height: UInt32) {
        guard engineInitialized else { return }
        let safeW = max(width, 64)
        let safeH = max(height, 36)
        guard safeW != lastWidth || safeH != lastHeight else { return }

        let rc = game2d_resize(safeW, safeH)
        if rc == 0 {
            lastWidth = safeW
            lastHeight = safeH
            refreshFrameBuffers(copyAudio: false)
        } else {
            lastErrorMessage = formatTrap(prefix: "game2d_resize failed (\(rc))")
        }
    }

    @discardableResult
    func step(_ input: GameStepInput) -> Bool {
        guard engineInitialized else { return false }
        let mx = max(-1.0, min(1.0, input.moveX))
        let ay = max(-1.0, min(1.0, input.aimY))
        let rc = game2d_step(mx, ay, input.flags.rawValue, input.roomSelect)
        if rc != 0 {
            lastErrorMessage = formatTrap(prefix: "game2d_step failed (\(rc))")
            return false
        }
        lastErrorMessage = nil
        refreshFrameBuffers(copyAudio: true)
        return true
    }

    func makeFrameUniforms() -> GpuFrameUniforms {
        var u = GpuFrameUniforms()
        let vpW = hud.playfieldWidth > 0 ? hud.playfieldWidth : Float(max(lastWidth, 64))
        let vpH = hud.playfieldHeight > 0 ? hud.playfieldHeight : Float(max(lastHeight, 36))
        u.viewportAndCounts = SIMD4<Float>(
            vpW,
            vpH,
            Float(min(lightCount, Self.maxLights)),
            Float(min(atlasTextures.count, Self.maxAtlases))
        )
        u.ambient = SIMD4<Float>(ambientFloats[0], ambientFloats[1], ambientFloats[2], 1.0)
        u.clearColor = SIMD4<Float>(ambientFloats[3], ambientFloats[4], ambientFloats[5], ambientFloats[6])

        let count = min(lightCount, Self.maxLights)
        for i in 0..<count {
            let base = i * Self.lightStrideFloats
            let light = GpuLight2D(
                geom: SIMD4<Float>(
                    lightFloats[base + 0],
                    lightFloats[base + 1],
                    lightFloats[base + 2],
                    lightFloats[base + 3]
                ),
                color: SIMD4<Float>(
                    lightFloats[base + 4],
                    lightFloats[base + 5],
                    lightFloats[base + 6],
                    lightFloats[base + 7]
                )
            )
            u.setLight(at: i, light)
        }
        return u
    }

    func shutdown() {
        if engineInitialized {
            game2d_destroy()
            engineInitialized = false
        }
        if threadEntered {
            blood_thread_leave()
            threadEntered = false
        }
        atlasTextures.removeAll()
        boundTextureSlots.removeAll()
        fallbackTexture = nil
    }

    private func uploadAtlases(device: MTLDevice) {
        atlasTextures.removeAll()
        let fallback = makeSolidWhiteTexture(device: device)
        fallbackTexture = fallback

        let count = Int(min(game2d_atlas_count(), UInt32(Self.maxAtlases)))
        var staging: [UInt8] = []

        for idx in 0..<count {
            let w = Int(game2d_atlas_width(UInt32(idx)))
            let h = Int(game2d_atlas_height(UInt32(idx)))
            guard w > 0 && h > 0 else {
                if let fallback { atlasTextures.append(fallback) }
                continue
            }

            let byteCount = w * h * 4
            if staging.count < byteCount {
                staging = Array(repeating: 0, count: byteCount)
            }
            let copied = staging.withUnsafeMutableBufferPointer { buf -> UInt32 in
                guard let base = buf.baseAddress else { return 0 }
                return game2d_atlas_copy_rgba(UInt32(idx), base, byteCount)
            }

            let desc = MTLTextureDescriptor.texture2DDescriptor(
                pixelFormat: .rgba8Unorm,
                width: w,
                height: h,
                mipmapped: false
            )
            desc.usage = [.shaderRead]
            desc.storageMode = .shared

            if copied == UInt32(byteCount), let tex = device.makeTexture(descriptor: desc) {
                staging.withUnsafeBytes { raw in
                    if let base = raw.baseAddress {
                        tex.replace(
                            region: MTLRegionMake2D(0, 0, w, h),
                            mipmapLevel: 0,
                            withBytes: base,
                            bytesPerRow: w * 4
                        )
                    }
                }
                atlasTextures.append(tex)
            } else if let fallback {
                atlasTextures.append(fallback)
            }
        }

        // Fill all 32 texture slots so the Metal shader's texture array is always completely bound.
        boundTextureSlots.removeAll(keepingCapacity: true)
        if let fallback {
            for i in 0..<Self.maxAtlases {
                boundTextureSlots.append(i < atlasTextures.count ? atlasTextures[i] : fallback)
            }
        }
    }

    private func makeSolidWhiteTexture(device: MTLDevice) -> MTLTexture? {
        let desc = MTLTextureDescriptor.texture2DDescriptor(
            pixelFormat: .rgba8Unorm,
            width: 1,
            height: 1,
            mipmapped: false
        )
        desc.usage = [.shaderRead]
        desc.storageMode = .shared
        guard let tex = device.makeTexture(descriptor: desc) else { return nil }
        var pixel: [UInt8] = [255, 255, 255, 255]
        tex.replace(region: MTLRegionMake2D(0, 0, 1, 1), mipmapLevel: 0, withBytes: &pixel, bytesPerRow: 4)
        return tex
    }

    private func refreshFrameBuffers(copyAudio: Bool) {
        let qCount = Int(game2d_quad_count())
        let neededQuadFloats = max(1, qCount) * Self.quadStrideFloats
        if quadFloats.count < neededQuadFloats {
            quadFloats = Array(repeating: 0, count: neededQuadFloats)
        }
        if qCount > 0 {
            let written = quadFloats.withUnsafeMutableBufferPointer { buf -> UInt32 in
                guard let base = buf.baseAddress else { return 0 }
                return game2d_copy_quads(base, buf.count)
            }
            quadCount = Int(written) / Self.quadStrideFloats
        } else {
            quadCount = 0
        }

        let lCount = min(Int(game2d_light_count()), Self.maxLights)
        if lCount > 0 {
            let written = lightFloats.withUnsafeMutableBufferPointer { buf -> UInt32 in
                guard let base = buf.baseAddress else { return 0 }
                return game2d_copy_lights(base, buf.count)
            }
            lightCount = Int(written) / Self.lightStrideFloats
        } else {
            lightCount = 0
        }

        _ = ambientFloats.withUnsafeMutableBufferPointer { buf -> UInt32 in
            guard let base = buf.baseAddress else { return 0 }
            return game2d_copy_ambient(base, buf.count)
        }

        let hudWritten = hudFloats.withUnsafeMutableBufferPointer { buf -> UInt32 in
            guard let base = buf.baseAddress else { return 0 }
            return game2d_copy_hud_state(base, buf.count)
        }
        if hudWritten >= UInt32(Self.hudFloatCount) {
            hud = GameHudSnapshot(
                roomNumber: Int(hudFloats[0].rounded()),
                tick: Int(hudFloats[1].rounded()),
                score: hudFloats[2],
                health: hudFloats[3],
                deaths: Int(hudFloats[4].rounded()),
                dashReady: hudFloats[5] >= 0.5,
                rewinding: hudFloats[6] >= 0.5,
                rewindFuel: hudFloats[7],
                ghostEnabled: hudFloats[8] >= 0.5,
                cleared: hudFloats[9] >= 0.5,
                playfieldWidth: hudFloats[10],
                playfieldHeight: hudFloats[11]
            )
        }

        if copyAudio {
            let written = pcmFloats.withUnsafeMutableBufferPointer { buf -> UInt32 in
                guard let base = buf.baseAddress else { return 0 }
                return game2d_copy_audio_pcm(base, buf.count)
            }
            pcmWrittenFloats = Int(written)
        } else {
            pcmWrittenFloats = 0
        }
    }

    private func formatTrap(prefix: String) -> String {
        let code = blood_last_trap_code()
        if code != 0, let cstr = blood_last_trap_msg() {
            return "\(prefix): trap \(code) \(String(cString: cstr))"
        }
        return prefix
    }
}
