import AppKit
import SwiftUI

@MainActor
final class ChronoMacAppDelegate: NSObject, NSApplicationDelegate {
    var onTerminate: (() -> Void)?

    func applicationDidFinishLaunching(_ notification: Notification) {
        NSApp.setActivationPolicy(.regular)
        NSApp.activate(ignoringOtherApps: true)
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
        true
    }

    func applicationWillTerminate(_ notification: Notification) {
        onTerminate?()
    }
}

@main
struct ChronoDashMacApp: App {
    @NSApplicationDelegateAdaptor(ChronoMacAppDelegate.self) private var appDelegate
    @StateObject private var session = ChronoDashSession()

    var body: some Scene {
        WindowGroup("Chrono Dash") {
            ChronoDashRootView(session: session)
                .frame(minWidth: 640, idealWidth: 1120, minHeight: 400, idealHeight: 680)
                .onAppear {
                    let activeSession = session
                    appDelegate.onTerminate = { [weak activeSession] in
                        activeSession?.shutdown()
                    }
                }
        }
        .defaultSize(width: 1120, height: 680)
        .commands {
            CommandGroup(replacing: .newItem) {}
        }
    }
}
