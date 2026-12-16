import SwiftUI

@main
struct LightKeyApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) private var appDelegate
    @StateObject private var state = AppState.shared

    var body: some Scene {
        MenuBarExtra {
            MenuBarContent()
                .environmentObject(state)
        } label: {
            Image(nsImage: MenuBarIcon.image(vietnamese: state.language == 1))
        }
        .commands {
            CommandGroup(replacing: .appInfo) {
                Button("Giới thiệu về LightKey") { AboutPanel.show() }   // with the credits
                Button("Ghi nhận…") { Windows.acknowledgements.show() }
                Button("Kiểm tra cập nhật…") { Updater.shared.checkForUpdates() }
                Divider()
                DebugMenu()
            }
            CommandGroup(replacing: .appSettings) {
                Button("Mở LightKey…") { Windows.main.show() }
                    .keyboardShortcut(",")
            }
        }

    }
}
