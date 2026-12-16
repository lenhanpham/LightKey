import SwiftUI

@main
struct VikeyApp: App {
    init() { VKSettings.register() }
    var body: some Scene {
        WindowGroup { RootView() }
    }
}

struct RootView: View {
    @AppStorage("didOnboard") private var didOnboard = false
    @Environment(\.openURL) private var openURL
    @ObservedObject private var dictation = DictationService.shared
    var body: some View {
        Group {
            if didOnboard || ProcessInfo.processInfo.arguments.contains("-SkipOnboarding") {
                MainView()
            } else {
                OnboardingView { didOnboard = true }
            }
        }
        // The keyboard's nudge: vikey://review (the App Store's review page). Its mic: vikey://dictate.
        .onOpenURL { url in
            if url.scheme == "vikey", url.host == "dictate" { dictation.openedFromKeyboard() }
            else { ReviewPrompt.handle(url, openURL: openURL) }
        }
        .sheet(isPresented: $dictation.showScreen) { DictationScreen() }
    }
}
