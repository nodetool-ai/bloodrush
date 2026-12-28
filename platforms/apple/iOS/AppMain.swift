import SwiftUI

@main
struct ChronoDashIOSApp: App {
    @StateObject private var session = ChronoDashSession()
    @Environment(\.scenePhase) private var scenePhase

    var body: some Scene {
        WindowGroup {
            ChronoDashRootView(session: session)
                .onChange(of: scenePhase) { _, newPhase in
                    if newPhase == .active {
                        session.renderer.audioEngine.start()
                    } else if newPhase == .background {
                        session.renderer.audioEngine.stop()
                    }
                }
        }
    }
}
