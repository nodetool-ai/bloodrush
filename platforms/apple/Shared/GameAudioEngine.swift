import AVFoundation
import Foundation
import os

/// Thread-safe ring buffer holding interleaved stereo Float32 PCM frames at 48 kHz.
/// Pre-allocated once so the CoreAudio real-time render callback performs zero heap allocations.
final class StereoPcmRingBuffer: @unchecked Sendable {
    private let capacityFrames: Int
    private let maxBufferedFrames: Int
    private let storage: UnsafeMutablePointer<Float>
    private var readFrame: Int = 0
    private var writeFrame: Int = 0
    private var availableFrames: Int = 0
    private var lock = os_unfair_lock_s()

    init(capacityFrames: Int = 16384, maxBufferedFrames: Int = 4800) {
        self.capacityFrames = max(capacityFrames, 1024)
        self.maxBufferedFrames = min(max(maxBufferedFrames, 800), self.capacityFrames)
        self.storage = UnsafeMutablePointer<Float>.allocate(capacity: self.capacityFrames * 2)
        self.storage.initialize(repeating: 0, count: self.capacityFrames * 2)
    }

    deinit {
        storage.deinitialize(count: capacityFrames * 2)
        storage.deallocate()
    }

    /// Appends interleaved stereo Float32 samples (`[L0, R0, L1, R1, ...]`) from the 60 Hz step loop.
    func pushInterleaved(_ samples: UnsafeBufferPointer<Float>, floatCount: Int) {
        let frames = min(floatCount, samples.count) / 2
        guard frames > 0, let src = samples.baseAddress else { return }

        os_unfair_lock_lock(&lock)
        defer { os_unfair_lock_unlock(&lock) }

        // Keep latency bounded if the host stalls or audio output is temporarily paused.
        let overflow = (availableFrames + frames) - maxBufferedFrames
        if overflow > 0 {
            let drop = min(overflow, availableFrames)
            readFrame = (readFrame + drop) % capacityFrames
            availableFrames -= drop
        }

        let framesToWrite = min(frames, capacityFrames - availableFrames)
        let firstChunk = min(framesToWrite, capacityFrames - writeFrame)
        storage.advanced(by: writeFrame * 2).update(from: src, count: firstChunk * 2)
        let remaining = framesToWrite - firstChunk
        if remaining > 0 {
            storage.update(from: src.advanced(by: firstChunk * 2), count: remaining * 2)
        }
        writeFrame = (writeFrame + framesToWrite) % capacityFrames
        availableFrames += framesToWrite
    }

    /// Drains `frameCount` frames into CoreAudio's output buffer list without allocating.
    func popInto(
        audioBufferList: UnsafeMutablePointer<AudioBufferList>,
        frameCount: Int
    ) {
        let abl = UnsafeMutableAudioBufferListPointer(audioBufferList)
        guard !abl.isEmpty else { return }

        // Avoid priority inversion on the real-time audio thread if the producer holds the lock.
        guard os_unfair_lock_trylock(&lock) else {
            zeroOutput(abl, frameCount: frameCount)
            return
        }
        defer { os_unfair_lock_unlock(&lock) }

        let framesToRead = min(frameCount, availableFrames)
        let isNonInterleavedStereo = abl.count >= 2
        if isNonInterleavedStereo {
            let leftOut = abl[0].mData?.assumingMemoryBound(to: Float.self)
            let rightOut = abl[1].mData?.assumingMemoryBound(to: Float.self)
            for i in 0..<framesToRead {
                let idx = ((readFrame + i) % capacityFrames) * 2
                leftOut?[i] = storage[idx]
                rightOut?[i] = storage[idx + 1]
            }
            if framesToRead < frameCount {
                for i in framesToRead..<frameCount {
                    leftOut?[i] = 0
                    rightOut?[i] = 0
                }
            }
        } else if let out = abl[0].mData?.assumingMemoryBound(to: Float.self) {
            let channels = max(1, Int(abl[0].mNumberChannels))
            for i in 0..<framesToRead {
                let idx = ((readFrame + i) % capacityFrames) * 2
                let l = storage[idx]
                let r = storage[idx + 1]
                if channels == 1 {
                    out[i] = 0.5 * (l + r)
                } else {
                    out[i * channels] = l
                    out[i * channels + 1] = r
                    for c in 2..<channels {
                        out[i * channels + c] = 0
                    }
                }
            }
            if framesToRead < frameCount {
                for i in (framesToRead * channels)..<(frameCount * channels) {
                    out[i] = 0
                }
            }
        }

        readFrame = (readFrame + framesToRead) % capacityFrames
        availableFrames -= framesToRead
    }

    func clear() {
        os_unfair_lock_lock(&lock)
        readFrame = 0
        writeFrame = 0
        availableFrames = 0
        os_unfair_lock_unlock(&lock)
    }

    private func zeroOutput(_ abl: UnsafeMutableAudioBufferListPointer, frameCount: Int) {
        for buf in abl {
            guard let ptr = buf.mData else { continue }
            let byteCount = min(Int(buf.mDataByteSize), frameCount * MemoryLayout<Float>.size * Int(max(1, buf.mNumberChannels)))
            memset(ptr, 0, byteCount)
        }
    }
}

/// Shared macOS + iOS 48 kHz stereo PCM audio engine backed by `AVAudioEngine` and `AVAudioSourceNode`.
/// Falls back silently if no output audio device is available (e.g., headless CI or muted simulator).
final class GameAudioEngine: @unchecked Sendable {
    static let sampleRate: Double = 48_000.0
    static let channels: AVAudioChannelCount = 2

    private let ringBuffer = StereoPcmRingBuffer()
    private var engine: AVAudioEngine?
    private var sourceNode: AVAudioSourceNode?
    private var isRunning = false
    private let stateLock = NSLock()

    func start() {
        stateLock.lock()
        defer { stateLock.unlock() }
        guard !isRunning else { return }

        #if os(iOS)
        do {
            let session = AVAudioSession.sharedInstance()
            try session.setCategory(.playback, mode: .default, options: [.mixWithOthers])
            try session.setPreferredSampleRate(Self.sampleRate)
            try session.setActive(true)
        } catch {
            // Silent fallback when audio session cannot activate (headless/simulator).
        }
        #endif

        guard let format = AVAudioFormat(
            standardFormatWithSampleRate: Self.sampleRate,
            channels: Self.channels
        ) else {
            return
        }

        let audioEngine = AVAudioEngine()
        let outputFormat = audioEngine.outputNode.outputFormat(forBus: 0)
        guard outputFormat.sampleRate > 0 && outputFormat.channelCount > 0 else {
            // No audio output device available; stay silently idle.
            return
        }

        let ring = self.ringBuffer
        let node = AVAudioSourceNode(format: format) { _, _, frameCount, audioBufferList -> OSStatus in
            ring.popInto(audioBufferList: audioBufferList, frameCount: Int(frameCount))
            return noErr
        }

        audioEngine.attach(node)
        audioEngine.connect(node, to: audioEngine.mainMixerNode, format: format)
        audioEngine.mainMixerNode.outputVolume = 1.0

        do {
            audioEngine.prepare()
            try audioEngine.start()
            self.engine = audioEngine
            self.sourceNode = node
            self.isRunning = true
        } catch {
            audioEngine.stop()
            self.engine = nil
            self.sourceNode = nil
            self.isRunning = false
        }
    }

    func stop() {
        stateLock.lock()
        defer { stateLock.unlock() }
        engine?.stop()
        engine = nil
        sourceNode = nil
        isRunning = false
        ringBuffer.clear()
    }

    func enqueueInterleavedStereo(_ samples: UnsafeBufferPointer<Float>, floatCount: Int) {
        guard floatCount >= 2 else { return }
        ringBuffer.pushInterleaved(samples, floatCount: floatCount)
    }

    deinit {
        stop()
    }
}
