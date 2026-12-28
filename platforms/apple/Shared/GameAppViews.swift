import Combine
import Foundation
import GameController
import MetalKit
import SwiftUI

#if os(macOS)
import AppKit
#else
import UIKit
#endif

/// Observable HUD state isolated from the Metal view so 60 Hz HUD updates only refresh SwiftUI chrome.
@MainActor
final class GameHudStore: ObservableObject {
    @Published var hud = GameHudSnapshot()
    @Published var errorMessage: String?

    func update(hud: GameHudSnapshot, error: String?) {
        if self.hud != hud {
            self.hud = hud
        }
        if self.errorMessage != error {
            self.errorMessage = error
        }
    }
}

/// Aggregates keyboard (macOS), multi-touch virtual controls (iOS), and `GCController` gamepad input.
@MainActor
final class GameInputHub: ObservableObject {
    // Keyboard directional holds (macOS)
    private var keyLeft = false
    private var keyRight = false
    private var keyUp = false
    private var keyDown = false
    private var keyJumpHeld = false
    private var keyRewindHeld = false
    private var keyShiftHeld = false

    // Multi-touch virtual controls (iOS)
    private var touchMoveX: Float = 0
    private var touchAimY: Float = 0
    private var touchJumpHeld = false
    private var touchRewindHeld = false

    // One-shot latches so brief taps between 60 Hz steps are never missed
    private var jumpLatched = false
    private var dashLatched = false
    private var toggleGhostQueued = false
    private var restartQueued = false
    private var roomSelectQueued: UInt32 = 0

    // Gamepad state (`GCController`)
    private var padMoveX: Float = 0
    private var padAimY: Float = 0
    private var padJumpHeld = false
    private var padRewindHeld = false
    private var prevPadDash = false
    private var prevPadGhost = false
    private var prevPadRestart = false

    // Live UI feedback for touch controls
    @Published var uiDpadVector: CGVector = .zero
    @Published var uiJumpPressed = false
    @Published var uiDashPressed = false
    @Published var uiRewindPressed = false

    private var connectObserver: NSObjectProtocol?
    private var disconnectObserver: NSObjectProtocol?

    init() {
        setupGameControllers()
    }

    func tearDown() {
        if let connectObserver { NotificationCenter.default.removeObserver(connectObserver) }
        if let disconnectObserver { NotificationCenter.default.removeObserver(disconnectObserver) }
        connectObserver = nil
        disconnectObserver = nil
    }

    func consumeTickInput() -> GameStepInput {
        pollGameControllers()

        var mx: Float = 0
        if keyLeft { mx -= 1 }
        if keyRight { mx += 1 }
        if mx == 0 { mx = abs(touchMoveX) > 0.15 ? touchMoveX : padMoveX }

        var ay: Float = 0
        if keyUp { ay += 1 }
        if keyDown { ay -= 1 }
        if ay == 0 { ay = abs(touchAimY) > 0.15 ? touchAimY : padAimY }

        var flags: GameInputFlags = []
        if keyJumpHeld || touchJumpHeld || padJumpHeld || jumpLatched {
            flags.insert(.jump)
        }
        if dashLatched {
            flags.insert(.dash)
        }
        if keyRewindHeld || touchRewindHeld || padRewindHeld {
            flags.insert(.rewind)
        }
        if toggleGhostQueued {
            flags.insert(.toggleGhost)
        }
        if restartQueued {
            flags.insert(.restart)
        }

        let room = roomSelectQueued
        jumpLatched = false
        dashLatched = false
        toggleGhostQueued = false
        restartQueued = false
        roomSelectQueued = 0

        return GameStepInput(
            moveX: max(-1, min(1, mx)),
            aimY: max(-1, min(1, ay)),
            flags: flags,
            roomSelect: room
        )
    }

    // MARK: - Shared UI actions

    func triggerToggleGhost() {
        toggleGhostQueued = true
    }

    func triggerRestartRoom() {
        restartQueued = true
    }

    func triggerRoomSelect(_ room: UInt32) {
        guard room >= 1 && room <= 3 else { return }
        roomSelectQueued = room
    }

    // MARK: - Touch controls (iOS)

    func setTouchDpad(x: Float, y: Float) {
        touchMoveX = max(-1, min(1, x))
        touchAimY = max(-1, min(1, y))
        uiDpadVector = CGVector(dx: CGFloat(touchMoveX), dy: CGFloat(touchAimY))
    }

    func setTouchJump(_ pressed: Bool) {
        if pressed && !touchJumpHeld { jumpLatched = true }
        touchJumpHeld = pressed
        uiJumpPressed = pressed
    }

    func triggerTouchDash(_ pressed: Bool) {
        if pressed { dashLatched = true }
        uiDashPressed = pressed
    }

    func setTouchRewind(_ pressed: Bool) {
        touchRewindHeld = pressed
        uiRewindPressed = pressed
    }

    // MARK: - Keyboard handling (macOS)

    #if os(macOS)
    func handleKeyDown(_ event: NSEvent) -> Bool {
        let code = event.keyCode
        let chars = event.charactersIgnoringModifiers?.lowercased() ?? ""
        let isRepeat = event.isARepeat

        switch code {
        case 123: keyLeft = true; return true      // Left Arrow
        case 124: keyRight = true; return true     // Right Arrow
        case 126: keyUp = true; return true        // Up Arrow
        case 125: keyDown = true; return true      // Down Arrow
        case 49:                                   // Space
            if !isRepeat { jumpLatched = true }
            keyJumpHeld = true
            return true
        case 51:                                   // Backspace / Delete
            if !isRepeat { restartQueued = true }
            return true
        case 53:                                   // Escape
            NSApp.terminate(nil)
            return true
        default: break
        }

        switch chars {
        case "a": keyLeft = true; return true
        case "d": keyRight = true; return true
        case "w": keyUp = true; return true
        case "s": keyDown = true; return true
        case "z":
            if !isRepeat { jumpLatched = true }
            keyJumpHeld = true
            return true
        case "x", "k":
            if !isRepeat { dashLatched = true }
            return true
        case "r":
            keyRewindHeld = true
            return true
        case "g":
            if !isRepeat { toggleGhostQueued = true }
            return true
        case "1":
            if !isRepeat { roomSelectQueued = 1 }
            return true
        case "2":
            if !isRepeat { roomSelectQueued = 2 }
            return true
        case "3":
            if !isRepeat { roomSelectQueued = 3 }
            return true
        default:
            return false
        }
    }

    func handleKeyUp(_ event: NSEvent) -> Bool {
        let code = event.keyCode
        let chars = event.charactersIgnoringModifiers?.lowercased() ?? ""

        switch code {
        case 123: keyLeft = false; return true
        case 124: keyRight = false; return true
        case 126: keyUp = false; return true
        case 125: keyDown = false; return true
        case 49: keyJumpHeld = false; return true
        default: break
        }

        switch chars {
        case "a": keyLeft = false; return true
        case "d": keyRight = false; return true
        case "w": keyUp = false; return true
        case "s": keyDown = false; return true
        case "z": keyJumpHeld = false; return true
        case "r": keyRewindHeld = false; return true
        case "x", "k", "g", "1", "2", "3": return true
        default: return false
        }
    }

    func handleFlagsChanged(_ event: NSEvent) {
        let shiftDown = event.modifierFlags.contains(.shift)
        if shiftDown && !keyShiftHeld {
            dashLatched = true
        }
        keyShiftHeld = shiftDown
    }

    func clearKeyboardHolds() {
        keyLeft = false
        keyRight = false
        keyUp = false
        keyDown = false
        keyJumpHeld = false
        keyRewindHeld = false
        keyShiftHeld = false
    }
    #endif

    // MARK: - GCController support (macOS + iOS)

    private func setupGameControllers() {
        connectObserver = NotificationCenter.default.addObserver(
            forName: .GCControllerDidConnect,
            object: nil,
            queue: .main
        ) { _ in }
        disconnectObserver = NotificationCenter.default.addObserver(
            forName: .GCControllerDidDisconnect,
            object: nil,
            queue: .main
        ) { [weak self] _ in
            Task { @MainActor in
                self?.padMoveX = 0
                self?.padAimY = 0
                self?.padJumpHeld = false
                self?.padRewindHeld = false
                self?.prevPadDash = false
                self?.prevPadGhost = false
                self?.prevPadRestart = false
            }
        }
    }

    private func pollGameControllers() {
        guard let controller = GCController.controllers().first else {
            padMoveX = 0
            padAimY = 0
            padJumpHeld = false
            padRewindHeld = false
            prevPadDash = false
            prevPadGhost = false
            prevPadRestart = false
            return
        }

        if let gp = controller.extendedGamepad {
            let lx = gp.leftThumbstick.xAxis.value
            let ly = gp.leftThumbstick.yAxis.value
            let dx = gp.dpad.xAxis.value
            let dy = gp.dpad.yAxis.value

            let rawX = abs(dx) > 0.2 ? dx : (abs(lx) > 0.2 ? lx : 0)
            let rawY = abs(dy) > 0.2 ? dy : (abs(ly) > 0.2 ? ly : 0)
            padMoveX = rawX
            padAimY = rawY

            let jumpNow = gp.buttonA.isPressed
            if jumpNow && !padJumpHeld { jumpLatched = true }
            padJumpHeld = jumpNow

            let dashNow = gp.buttonX.isPressed || gp.buttonB.isPressed || gp.rightShoulder.isPressed
            if dashNow && !prevPadDash { dashLatched = true }
            prevPadDash = dashNow

            padRewindHeld = gp.leftShoulder.isPressed || gp.leftTrigger.value > 0.25

            let ghostNow = gp.buttonY.isPressed
            if ghostNow && !prevPadGhost { toggleGhostQueued = true }
            prevPadGhost = ghostNow

            let restartNow = gp.buttonMenu.isPressed
            if restartNow && !prevPadRestart { restartQueued = true }
            prevPadRestart = restartNow
        } else if let micro = controller.microGamepad {
            let dx = micro.dpad.xAxis.value
            let dy = micro.dpad.yAxis.value
            padMoveX = abs(dx) > 0.2 ? dx : 0
            padAimY = abs(dy) > 0.2 ? dy : 0
            let jumpNow = micro.buttonA.isPressed
            if jumpNow && !padJumpHeld { jumpLatched = true }
            padJumpHeld = jumpNow
            let dashNow = micro.buttonX.isPressed
            if dashNow && !prevPadDash { dashLatched = true }
            prevPadDash = dashNow
        }
    }
}

/// Root coordinator owning the shared Metal renderer, HUD store, and input hub.
@MainActor
final class ChronoDashSession: ObservableObject {
    let inputHub: GameInputHub
    let hudStore: GameHudStore
    let renderer: MetalGameRenderer

    init() {
        let input = GameInputHub()
        let hud = GameHudStore()
        self.inputHub = input
        self.hudStore = hud
        self.renderer = MetalGameRenderer(inputHub: input, hudStore: hud)
    }

    func shutdown() {
        inputHub.tearDown()
        renderer.shutdown()
    }
}

// MARK: - Root Game View

struct ChronoDashRootView: View {
    @ObservedObject var session: ChronoDashSession

    var body: some View {
        #if os(macOS)
        VStack(spacing: 0) {
            TopHudBarView(hudStore: session.hudStore, inputHub: session.inputHub, isTouchPlatform: false)
            ZStack {
                Color(red: 0.0235, green: 0.0353, blue: 0.0745)
                MacMetalCanvasView(renderer: session.renderer, inputHub: session.inputHub)
                ErrorBannerOverlay(hudStore: session.hudStore)
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            MacControlsDockView(hudStore: session.hudStore)
        }
        .background(Color(red: 0.0235, green: 0.0353, blue: 0.0745))
        #else
        ZStack {
            Color(red: 0.0235, green: 0.0353, blue: 0.0745)
                .ignoresSafeArea()
            IOSMetalCanvasView(renderer: session.renderer)
                .ignoresSafeArea()

            VStack(spacing: 0) {
                TopHudBarView(hudStore: session.hudStore, inputHub: session.inputHub, isTouchPlatform: true)
                    .padding(.horizontal, 10)
                    .padding(.top, 4)

                ErrorBannerOverlay(hudStore: session.hudStore)

                Spacer(minLength: 0)

                IOSTouchControlsBar(hudStore: session.hudStore, inputHub: session.inputHub)
                    .padding(.horizontal, 16)
                    .padding(.bottom, 10)
            }
        }
        .statusBarHidden(true)
        #endif
    }
}

// MARK: - Top Glass HUD Bar (macOS + iOS)

private struct TopHudBarView: View {
    @ObservedObject var hudStore: GameHudStore
    let inputHub: GameInputHub
    let isTouchPlatform: Bool

    var body: some View {
        let hud = hudStore.hud
        let accent: Color = hud.rewinding
            ? Color(red: 0.655, green: 0.545, blue: 0.98)
            : Color(red: 0.22, green: 0.74, blue: 0.97)

        GeometryReader { geo in
            let compact = geo.size.width < 760
            let ultraCompact = geo.size.width < 520

            HStack(spacing: ultraCompact ? 6 : 10) {
                // Left: Room selector pill
                Menu {
                    Button("01 — Cavern Threshold") { inputHub.triggerRoomSelect(1) }
                    Button("02 — Crumble Spire") { inputHub.triggerRoomSelect(2) }
                    Button("03 — Summit Gauntlet") { inputHub.triggerRoomSelect(3) }
                    Divider()
                    Button("Restart Room") { inputHub.triggerRestartRoom() }
                } label: {
                    HStack(spacing: 6) {
                        Circle()
                            .fill(accent)
                            .frame(width: 7, height: 7)
                        Text(hud.roomIndexLabel)
                            .font(.system(size: ultraCompact ? 10 : 11, weight: .semibold, design: .monospaced))
                            .foregroundStyle(Color(red: 0.89, green: 0.94, blue: 1.0))
                        if !compact {
                            Rectangle()
                                .fill(Color.white.opacity(0.18))
                                .frame(width: 1, height: 12)
                            Text(hud.roomTitle)
                                .font(.system(size: 12, weight: .semibold))
                                .foregroundStyle(.white)
                                .lineLimit(1)
                        }
                    }
                    .padding(.horizontal, ultraCompact ? 8 : 10)
                    .padding(.vertical, 5)
                    .background(Color(red: 0.06, green: 0.09, blue: 0.16).opacity(0.88))
                    .overlay(
                        RoundedRectangle(cornerRadius: 8)
                            .strokeBorder(accent.opacity(0.45), lineWidth: 1)
                    )
                    .clipShape(RoundedRectangle(cornerRadius: 8))
                }
                #if os(macOS)
                .menuStyle(.borderlessButton)
                #endif

                Spacer(minLength: 4)

                // Center: Dash badge + Rewind energy meter
                HStack(spacing: ultraCompact ? 6 : 8) {
                    HStack(spacing: 5) {
                        Circle()
                            .fill(hud.dashReady
                                ? Color(red: 0.13, green: 0.83, blue: 0.93)
                                : Color(red: 0.96, green: 0.62, blue: 0.04))
                            .frame(width: 7, height: 7)
                        Text(ultraCompact
                            ? (hud.dashReady ? "DASH" : "WAIT")
                            : (hud.dashReady ? "DASH READY" : "DASH SPENT"))
                            .font(.system(size: ultraCompact ? 9.5 : 10.5, weight: .semibold))
                            .foregroundStyle(hud.dashReady
                                ? Color(red: 0.40, green: 0.91, blue: 0.98)
                                : Color(red: 0.99, green: 0.83, blue: 0.30))
                    }
                    .padding(.horizontal, ultraCompact ? 7 : 9)
                    .padding(.vertical, 5)
                    .background(
                        (hud.dashReady
                            ? Color(red: 0.04, green: 0.18, blue: 0.24)
                            : Color(red: 0.22, green: 0.14, blue: 0.04))
                        .opacity(0.92)
                    )
                    .overlay(
                        RoundedRectangle(cornerRadius: 8)
                            .strokeBorder(
                                (hud.dashReady
                                    ? Color(red: 0.13, green: 0.83, blue: 0.93)
                                    : Color(red: 0.96, green: 0.62, blue: 0.04))
                                .opacity(0.55),
                                lineWidth: 1
                            )
                    )
                    .clipShape(RoundedRectangle(cornerRadius: 8))

                    // Rewind fuel bar
                    HStack(spacing: 6) {
                        if !ultraCompact {
                            Text(hud.rewinding ? "REWINDING" : "REWIND")
                                .font(.system(size: 10, weight: .semibold))
                                .foregroundStyle(hud.rewinding
                                    ? Color(red: 0.87, green: 0.84, blue: 1.0)
                                    : Color(red: 0.58, green: 0.64, blue: 0.72))
                        }
                        ZStack(alignment: .leading) {
                            RoundedRectangle(cornerRadius: 4)
                                .fill(Color(red: 0.12, green: 0.16, blue: 0.23))
                                .overlay(
                                    RoundedRectangle(cornerRadius: 4)
                                        .strokeBorder(Color(red: 0.20, green: 0.26, blue: 0.33), lineWidth: 1)
                                )
                            let trackW: CGFloat = ultraCompact ? 42 : (compact ? 72 : 104)
                            let fillW = max(0, min(trackW - 2, (trackW - 2) * CGFloat(hud.rewindFuel)))
                            if fillW > 0.5 {
                                RoundedRectangle(cornerRadius: 3)
                                    .fill(hud.rewinding
                                        ? Color(red: 0.655, green: 0.545, blue: 0.98)
                                        : Color(red: 0.22, green: 0.74, blue: 0.97))
                                    .frame(width: fillW, height: 6)
                                    .padding(.leading, 1)
                            }
                        }
                        .frame(width: ultraCompact ? 42 : (compact ? 72 : 104), height: 8)

                        Text(hud.formattedRewindSeconds)
                            .font(.system(size: ultraCompact ? 9.5 : 10.5, weight: .medium, design: .monospaced))
                            .foregroundStyle(hud.rewinding
                                ? Color(red: 0.93, green: 0.91, blue: 1.0)
                                : Color(red: 0.89, green: 0.91, blue: 0.94))
                    }
                    .padding(.horizontal, ultraCompact ? 7 : 9)
                    .padding(.vertical, 5)
                    .background(
                        (hud.rewinding
                            ? Color(red: 0.14, green: 0.09, blue: 0.27)
                            : Color(red: 0.06, green: 0.09, blue: 0.16))
                        .opacity(0.92)
                    )
                    .overlay(
                        RoundedRectangle(cornerRadius: 8)
                            .strokeBorder(
                                (hud.rewinding
                                    ? Color(red: 0.655, green: 0.545, blue: 0.98)
                                    : Color(red: 0.20, green: 0.26, blue: 0.33))
                                .opacity(0.8),
                                lineWidth: 1
                            )
                    )
                    .clipShape(RoundedRectangle(cornerRadius: 8))
                }

                Spacer(minLength: 4)

                // Right: Clock, Deaths, Ghost toggle (+ iOS quick restart)
                HStack(spacing: ultraCompact ? 6 : 10) {
                    HStack(spacing: 4) {
                        if !compact {
                            Text("TIME")
                                .font(.system(size: 9.5, weight: .semibold))
                                .foregroundStyle(Color(red: 0.39, green: 0.45, blue: 0.55))
                        }
                        Text(hud.formattedClock)
                            .font(.system(size: ultraCompact ? 10 : 12, weight: .semibold, design: .monospaced))
                            .foregroundStyle(Color(red: 0.97, green: 0.98, blue: 0.99))
                    }

                    if !ultraCompact {
                        HStack(spacing: 4) {
                            Text("DEATHS")
                                .font(.system(size: 9.5, weight: .semibold))
                                .foregroundStyle(Color(red: 0.39, green: 0.45, blue: 0.55))
                            Text("\(hud.deaths)")
                                .font(.system(size: 12, weight: .semibold, design: .monospaced))
                                .foregroundStyle(hud.deaths > 0
                                    ? Color(red: 0.99, green: 0.65, blue: 0.65)
                                    : Color(red: 0.97, green: 0.98, blue: 0.99))
                        }
                    }

                    Button {
                        inputHub.triggerToggleGhost()
                    } label: {
                        HStack(spacing: 5) {
                            Circle()
                                .fill(hud.ghostEnabled
                                    ? Color(red: 0.22, green: 0.74, blue: 0.97)
                                    : Color(red: 0.39, green: 0.45, blue: 0.55))
                                .frame(width: 6, height: 6)
                            Text(ultraCompact
                                ? "G"
                                : (hud.ghostEnabled ? "GHOST ON" : "GHOST OFF"))
                                .font(.system(size: ultraCompact ? 9.5 : 10.5, weight: .semibold))
                                .foregroundStyle(hud.ghostEnabled
                                    ? Color(red: 0.73, green: 0.90, blue: 0.99)
                                    : Color(red: 0.58, green: 0.64, blue: 0.72))
                        }
                        .padding(.horizontal, ultraCompact ? 7 : 9)
                        .padding(.vertical, 5)
                        .background(
                            (hud.ghostEnabled
                                ? Color(red: 0.07, green: 0.17, blue: 0.23)
                                : Color(red: 0.09, green: 0.11, blue: 0.17))
                            .opacity(0.92)
                        )
                        .overlay(
                            RoundedRectangle(cornerRadius: 8)
                                .strokeBorder(
                                    (hud.ghostEnabled
                                        ? Color(red: 0.22, green: 0.74, blue: 0.97)
                                        : Color(red: 0.28, green: 0.33, blue: 0.41))
                                    .opacity(0.5),
                                    lineWidth: 1
                                )
                        )
                        .clipShape(RoundedRectangle(cornerRadius: 8))
                    }
                    .buttonStyle(.plain)

                    if isTouchPlatform {
                        Button {
                            inputHub.triggerRestartRoom()
                        } label: {
                            Image(systemName: "arrow.counterclockwise")
                                .font(.system(size: 11, weight: .bold))
                                .foregroundStyle(Color(red: 0.82, green: 0.88, blue: 0.96))
                                .padding(6)
                                .background(Color(red: 0.09, green: 0.12, blue: 0.20).opacity(0.92))
                                .overlay(
                                    RoundedRectangle(cornerRadius: 8)
                                        .strokeBorder(Color.white.opacity(0.18), lineWidth: 1)
                                )
                                .clipShape(RoundedRectangle(cornerRadius: 8))
                        }
                        .buttonStyle(.plain)
                    }
                }
            }
            .padding(.horizontal, 12)
            .frame(maxWidth: .infinity, maxHeight: .infinity)
        }
        .frame(height: isTouchPlatform ? 42 : 46)
        .background(.ultraThinMaterial.opacity(0.85))
        .background(Color(red: 0.04, green: 0.06, blue: 0.12).opacity(0.78))
        .overlay(alignment: .bottom) {
            Rectangle()
                .fill(accent.opacity(hud.rewinding ? 0.65 : 0.24))
                .frame(height: 1)
        }
        .clipShape(RoundedRectangle(cornerRadius: isTouchPlatform ? 12 : 0))
        .overlay {
            if isTouchPlatform {
                RoundedRectangle(cornerRadius: 12)
                    .strokeBorder(accent.opacity(hud.rewinding ? 0.55 : 0.25), lineWidth: 1)
            }
        }
    }
}

private struct ErrorBannerOverlay: View {
    @ObservedObject var hudStore: GameHudStore

    var body: some View {
        if let msg = hudStore.errorMessage {
            Text(msg)
                .font(.system(size: 12, weight: .medium, design: .monospaced))
                .foregroundStyle(Color(red: 0.99, green: 0.65, blue: 0.65))
                .padding(.horizontal, 12)
                .padding(.vertical, 6)
                .background(Color(red: 0.18, green: 0.05, blue: 0.07).opacity(0.92))
                .clipShape(RoundedRectangle(cornerRadius: 8))
                .padding(8)
        }
    }
}

// MARK: - macOS Metal Canvas & Bottom Keycap Controls Dock

#if os(macOS)
private final class ChronoMacMTKView: MTKView {
    weak var inputHub: GameInputHub?

    override var acceptsFirstResponder: Bool { true }

    override func viewDidMoveToWindow() {
        super.viewDidMoveToWindow()
        window?.makeFirstResponder(self)
    }

    override func mouseDown(with event: NSEvent) {
        window?.makeFirstResponder(self)
        super.mouseDown(with: event)
    }

    override func keyDown(with event: NSEvent) {
        if event.modifierFlags.contains(.command) {
            super.keyDown(with: event)
            return
        }
        if inputHub?.handleKeyDown(event) != true {
            super.keyDown(with: event)
        }
    }

    override func keyUp(with event: NSEvent) {
        if inputHub?.handleKeyUp(event) != true {
            super.keyUp(with: event)
        }
    }

    override func flagsChanged(with event: NSEvent) {
        inputHub?.handleFlagsChanged(event)
        super.flagsChanged(with: event)
    }

    override func resignFirstResponder() -> Bool {
        inputHub?.clearKeyboardHolds()
        return super.resignFirstResponder()
    }
}

private struct MacMetalCanvasView: NSViewRepresentable {
    let renderer: MetalGameRenderer
    let inputHub: GameInputHub

    func makeNSView(context: Context) -> ChronoMacMTKView {
        let view = ChronoMacMTKView(frame: .zero, device: MTLCreateSystemDefaultDevice())
        view.inputHub = inputHub
        renderer.attach(to: view)
        return view
    }

    func updateNSView(_ nsView: ChronoMacMTKView, context: Context) {
        nsView.inputHub = inputHub
    }
}

private struct MacControlsDockView: View {
    @ObservedObject var hudStore: GameHudStore

    private let hints: [(String, String)] = [
        ("A/D", "Move"),
        ("W/S", "Aim"),
        ("Space/Z", "Jump"),
        ("X/Shift", "Dash"),
        ("R", "Rewind"),
        ("G", "Ghost"),
        ("1-3", "Rooms"),
        ("Bksp", "Reset"),
        ("Esc", "Quit"),
    ]

    var body: some View {
        let rewinding = hudStore.hud.rewinding
        let border = rewinding
            ? Color(red: 0.655, green: 0.545, blue: 0.98).opacity(0.45)
            : Color(red: 0.22, green: 0.74, blue: 0.97).opacity(0.20)

        GeometryReader { geo in
            let compact = geo.size.width < 820
            let visibleHints = compact ? Array(hints.prefix(6)) : hints

            HStack(spacing: compact ? 8 : 12) {
                ForEach(visibleHints, id: \.0) { item in
                    HStack(spacing: 5) {
                        Text(item.0)
                            .font(.system(size: 10, weight: .semibold, design: .monospaced))
                            .foregroundStyle(Color(red: 0.89, green: 0.94, blue: 1.0))
                            .padding(.horizontal, 6)
                            .padding(.vertical, 2)
                            .background(Color(red: 0.10, green: 0.15, blue: 0.24))
                            .overlay(
                                RoundedRectangle(cornerRadius: 5)
                                    .strokeBorder(Color.white.opacity(0.16), lineWidth: 1)
                            )
                            .clipShape(RoundedRectangle(cornerRadius: 5))
                        Text(item.1)
                            .font(.system(size: 10.5, weight: .medium))
                            .foregroundStyle(Color(red: 0.58, green: 0.65, blue: 0.75))
                    }
                }
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity)
        }
        .frame(height: 36)
        .background(Color(red: 0.04, green: 0.06, blue: 0.12).opacity(0.95))
        .overlay(alignment: .top) {
            Rectangle().fill(border).frame(height: 1)
        }
    }
}
#endif

// MARK: - iOS Metal Canvas & Multi-Touch Virtual Controls

#if os(iOS)
private struct IOSMetalCanvasView: UIViewRepresentable {
    let renderer: MetalGameRenderer

    func makeUIView(context: Context) -> MTKView {
        let view = MTKView(frame: .zero, device: MTLCreateSystemDefaultDevice())
        view.isMultipleTouchEnabled = true
        renderer.attach(to: view)
        return view
    }

    func updateUIView(_ uiView: MTKView, context: Context) {}
}

/// Real UIKit multi-touch directional pad so thumb steering never conflicts with simultaneous action taps.
private final class VirtualDpadUIView: UIView {
    var onVectorChanged: ((Float, Float) -> Void)?
    private var activeTouch: UITouch?
    private var lastSector: (Int, Int) = (0, 0)
    private let haptic = UIImpactFeedbackGenerator(style: .light)

    override init(frame: CGRect) {
        super.init(frame: frame)
        isMultipleTouchEnabled = true
        backgroundColor = .clear
    }

    required init?(coder: NSCoder) { nil }

    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
        if activeTouch == nil, let t = touches.first {
            activeTouch = t
            haptic.prepare()
            updateVector(for: t)
        }
    }

    override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {
        if let activeTouch, touches.contains(activeTouch) {
            updateVector(for: activeTouch)
        }
    }

    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {
        if let activeTouch, touches.contains(activeTouch) {
            resetTouch()
        }
    }

    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) {
        if let activeTouch, touches.contains(activeTouch) {
            resetTouch()
        }
    }

    private func updateVector(for touch: UITouch) {
        let pt = touch.location(in: self)
        let center = CGPoint(x: bounds.midX, y: bounds.midY)
        let radius = max(1.0, min(bounds.width, bounds.height) * 0.45)
        let dx = Float((pt.x - center.x) / radius)
        let dy = Float((center.y - pt.y) / radius) // Y-up for aim_y
        let mag = hypot(dx, dy)
        let deadzone: Float = 0.18
        if mag < deadzone {
            apply(x: 0, y: 0)
            return
        }
        let clampedMag = min(1.0, mag)
        let nx = (dx / mag) * clampedMag
        let ny = (dy / mag) * clampedMag
        apply(x: nx, y: ny)
    }

    private func apply(x: Float, y: Float) {
        let sx = x > 0.35 ? 1 : (x < -0.35 ? -1 : 0)
        let sy = y > 0.35 ? 1 : (y < -0.35 ? -1 : 0)
        if (sx, sy) != lastSector && (sx != 0 || sy != 0) {
            haptic.impactOccurred(intensity: 0.55)
        }
        lastSector = (sx, sy)
        onVectorChanged?(x, y)
    }

    private func resetTouch() {
        activeTouch = nil
        lastSector = (0, 0)
        onVectorChanged?(0, 0)
    }
}

private struct VirtualDpadTouchSurface: UIViewRepresentable {
    let onVectorChanged: (Float, Float) -> Void

    func makeUIView(context: Context) -> VirtualDpadUIView {
        let v = VirtualDpadUIView()
        v.onVectorChanged = onVectorChanged
        return v
    }

    func updateUIView(_ uiView: VirtualDpadUIView, context: Context) {
        uiView.onVectorChanged = onVectorChanged
    }
}

/// Real UIKit multi-touch hold/tap button surface with `UIImpactFeedbackGenerator` haptics.
private final class TouchActionButtonUIView: UIView {
    var onStateChanged: ((Bool) -> Void)?
    var hapticStyle: UIImpactFeedbackGenerator.FeedbackStyle = .medium
    private var activeTouches = Set<UITouch>()

    override init(frame: CGRect) {
        super.init(frame: frame)
        isMultipleTouchEnabled = true
        backgroundColor = .clear
    }

    required init?(coder: NSCoder) { nil }

    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
        let wasEmpty = activeTouches.isEmpty
        activeTouches.formUnion(touches)
        if wasEmpty && !activeTouches.isEmpty {
            let gen = UIImpactFeedbackGenerator(style: hapticStyle)
            gen.impactOccurred()
            onStateChanged?(true)
        }
    }

    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {
        activeTouches.subtract(touches)
        if activeTouches.isEmpty {
            onStateChanged?(false)
        }
    }

    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) {
        activeTouches.subtract(touches)
        if activeTouches.isEmpty {
            onStateChanged?(false)
        }
    }
}

private struct TouchActionSurface: UIViewRepresentable {
    let hapticStyle: UIImpactFeedbackGenerator.FeedbackStyle
    let onStateChanged: (Bool) -> Void

    func makeUIView(context: Context) -> TouchActionButtonUIView {
        let v = TouchActionButtonUIView()
        v.hapticStyle = hapticStyle
        v.onStateChanged = onStateChanged
        return v
    }

    func updateUIView(_ uiView: TouchActionButtonUIView, context: Context) {
        uiView.hapticStyle = hapticStyle
        uiView.onStateChanged = onStateChanged
    }
}

private struct IOSTouchControlsBar: View {
    @ObservedObject var hudStore: GameHudStore
    @ObservedObject var inputHub: GameInputHub

    var body: some View {
        let hud = hudStore.hud

        HStack(alignment: .bottom) {
            // Bottom-left: 8-way Virtual Directional Pad
            ZStack {
                Circle()
                    .fill(Color(red: 0.06, green: 0.10, blue: 0.18).opacity(0.55))
                    .overlay(
                        Circle()
                            .strokeBorder(Color(red: 0.22, green: 0.74, blue: 0.97).opacity(0.35), lineWidth: 1.5)
                    )

                // Directional chevrons
                VStack {
                    Image(systemName: "chevron.up")
                        .font(.system(size: 11, weight: .bold))
                        .foregroundStyle(inputHub.uiDpadVector.dy > 0.35 ? Color.cyan : Color.white.opacity(0.32))
                    Spacer()
                    Image(systemName: "chevron.down")
                        .font(.system(size: 11, weight: .bold))
                        .foregroundStyle(inputHub.uiDpadVector.dy < -0.35 ? Color.cyan : Color.white.opacity(0.32))
                }
                .padding(.vertical, 12)

                HStack {
                    Image(systemName: "chevron.left")
                        .font(.system(size: 11, weight: .bold))
                        .foregroundStyle(inputHub.uiDpadVector.dx < -0.35 ? Color.cyan : Color.white.opacity(0.32))
                    Spacer()
                    Image(systemName: "chevron.right")
                        .font(.system(size: 11, weight: .bold))
                        .foregroundStyle(inputHub.uiDpadVector.dx > 0.35 ? Color.cyan : Color.white.opacity(0.32))
                }
                .padding(.horizontal, 12)

                // Thumb puck
                Circle()
                    .fill(Color(red: 0.22, green: 0.74, blue: 0.97).opacity(0.45))
                    .overlay(Circle().strokeBorder(Color.white.opacity(0.65), lineWidth: 1.5))
                    .frame(width: 44, height: 44)
                    .offset(
                        x: inputHub.uiDpadVector.dx * 34,
                        y: -inputHub.uiDpadVector.dy * 34
                    )

                VirtualDpadTouchSurface { x, y in
                    inputHub.setTouchDpad(x: x, y: y)
                }
            }
            .frame(width: 132, height: 132)

            Spacer(minLength: 16)

            // Bottom-right: Hold REWIND + DASH + JUMP tactile cluster
            VStack(alignment: .trailing, spacing: 12) {
                touchPillButton(
                    title: "REWIND",
                    systemImage: "backward.fill",
                    accent: Color(red: 0.655, green: 0.545, blue: 0.98),
                    active: inputHub.uiRewindPressed || hud.rewinding,
                    width: 112,
                    height: 44,
                    haptic: .soft
                ) { pressed in
                    inputHub.setTouchRewind(pressed)
                }

                HStack(spacing: 14) {
                    touchCircleButton(
                        title: "DASH",
                        accent: hud.dashReady
                            ? Color(red: 0.13, green: 0.83, blue: 0.93)
                            : Color(red: 0.96, green: 0.62, blue: 0.04),
                        active: inputHub.uiDashPressed,
                        diameter: 66,
                        haptic: .heavy
                    ) { pressed in
                        inputHub.triggerTouchDash(pressed)
                    }

                    touchCircleButton(
                        title: "JUMP",
                        accent: Color(red: 0.22, green: 0.90, blue: 0.68),
                        active: inputHub.uiJumpPressed,
                        diameter: 74,
                        haptic: .medium
                    ) { pressed in
                        inputHub.setTouchJump(pressed)
                    }
                }
            }
        }
    }

    private func touchCircleButton(
        title: String,
        accent: Color,
        active: Bool,
        diameter: CGFloat,
        haptic: UIImpactFeedbackGenerator.FeedbackStyle,
        onState: @escaping (Bool) -> Void
    ) -> some View {
        ZStack {
            Circle()
                .fill(active ? accent.opacity(0.45) : Color(red: 0.06, green: 0.10, blue: 0.18).opacity(0.62))
                .overlay(
                    Circle()
                        .strokeBorder(accent.opacity(active ? 0.95 : 0.58), lineWidth: active ? 2.5 : 1.5)
                )
            Text(title)
                .font(.system(size: 12, weight: .bold, design: .rounded))
                .foregroundStyle(.white)
            TouchActionSurface(hapticStyle: haptic, onStateChanged: onState)
        }
        .frame(width: diameter, height: diameter)
        .scaleEffect(active ? 0.94 : 1.0)
    }

    private func touchPillButton(
        title: String,
        systemImage: String,
        accent: Color,
        active: Bool,
        width: CGFloat,
        height: CGFloat,
        haptic: UIImpactFeedbackGenerator.FeedbackStyle,
        onState: @escaping (Bool) -> Void
    ) -> some View {
        ZStack {
            Capsule()
                .fill(active ? accent.opacity(0.42) : Color(red: 0.09, green: 0.07, blue: 0.18).opacity(0.66))
                .overlay(
                    Capsule()
                        .strokeBorder(accent.opacity(active ? 0.95 : 0.55), lineWidth: active ? 2 : 1.5)
                )
            HStack(spacing: 6) {
                Image(systemName: systemImage)
                    .font(.system(size: 11, weight: .bold))
                Text(title)
                    .font(.system(size: 11, weight: .bold, design: .rounded))
            }
            .foregroundStyle(.white)
            TouchActionSurface(hapticStyle: haptic, onStateChanged: onState)
        }
        .frame(width: width, height: height)
        .scaleEffect(active ? 0.96 : 1.0)
    }
}
#endif
