import SwiftUI

@main
struct WinCarryApp: App {
    @State private var model = LauncherModel()
    var body: some Scene {
        WindowGroup {
            LauncherView(model: model)
                .preferredColorScheme(.dark)
                .tint(Palette.accent)
        }
    }
}
