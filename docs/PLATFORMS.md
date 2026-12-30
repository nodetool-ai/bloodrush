# Platforms

For the browser builds, see [Skyward on the web](../platforms/web3d/README.md) and `scripts/build-sunder-web.sh`.

## Native Apple Shell (macOS + iOS Metal)

Chrono Dash also ships a shared Swift + Metal + `AVAudioEngine` + SwiftUI shell in `platforms/apple/` linking directly against the zero-JSON Blood C-ABI static library (`src/ffi/`, `build/apple/game2d_ffi.h`) across **macOS**, **iOS Simulator**, and **iOS device** (`arm64`) — no manual Xcode project setup required.

- **Metal 2D renderer (`platforms/apple/Shared/Shaders.metal`, `MetalGameRenderer.swift`):** uploads all 13 procedural RGBA8 atlases once into `MTLTexture` objects, renders all quads in 1–2 instanced draw calls (alpha + additive pipelines) with nearest-neighbor sampling and per-pixel ambient + 32-light 2D lighting, and centers the 16:9 playfield across window resize, fullscreen, rotation, and Retina scaling.
- **48 kHz Audio (`GameAudioEngine.swift`):** ring-buffered `AVAudioEngine` + `AVAudioSourceNode` streaming 800 stereo float32 frames per 60 Hz tick from `game2d_copy_audio_pcm` with silent fallback when no audio device is present.
- **HUD & controls (`GameAppViews.swift`):** shared translucent glass top HUD bar (room switcher, dash ready/spent badge, rewind fuel meter, clock, deaths, ghost toggle), macOS keyboard + bottom keycap dock, iOS safe-area multi-touch directional pad + tactile JUMP/DASH/REWIND buttons with haptics, and `GCController` gamepad support on both platforms.

```sh
# 1. Build Blood C-ABI static libraries (macOS, iOS device, iOS Simulator) and game2d_ffi.h
./scripts/build-apple-ffi.sh

# 2. Build and launch on macOS (arm64-apple-macos15.0)
./platforms/apple/build-macos.sh
open build/apple/ChronoDashMac.app

# 3. Build, install, and launch on a booted iOS Simulator (arm64-apple-ios17.4-simulator)
./platforms/apple/build-ios-sim.sh
xcrun simctl install booted build/apple/ChronoDashSim.app
xcrun simctl launch booted dev.blood.chronodash.sim

# 4. Build unsigned iOS device app bundle for link verification (arm64-apple-ios17.4)
./platforms/apple/build-ios-device.sh
```

## WebAssembly Target

Core simulation, ECS, physics, document, audio, and software rendering use zero FFI. Blood compiles Wasm targets cleanly (e.g. `blood build game2d.cli.main --target wasm32-wasip1 --emit ir`). Linking a final `.wasm` binary requires `wasm-ld`:

```sh
brew install lld
# Or point Blood at an existing linker:
BLOOD_WASM_LD=/path/to/wasm-ld blood build game2d.cli.main --target wasm32-wasip1 -o build/cli.wasm
```
