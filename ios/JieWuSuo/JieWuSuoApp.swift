import SwiftUI

@main
struct JieWuSuoApp: App {
    @Environment(\.scenePhase) private var scenePhase
    @State private var store = LendingStore()

    var body: some Scene {
        WindowGroup {
            TabView {
                Tab("庫存", systemImage: "shippingbox") {
                    InventoryView(store: store)
                }
                Tab("借還紀錄", systemImage: "clock.arrow.circlepath") {
                    HistoryView(store: store)
                }
                Tab("設定", systemImage: "gearshape") {
                    SettingsView(store: store)
                }
            }
            .tint(Color(red: 0.10, green: 0.51, blue: 0.40))
            .task(id: scenePhase) {
                if scenePhase == .active { store.connectToPersonalDefaultIfNeeded() }
            }
            .task(id: scenePhase == .active && store.connection != nil) {
                guard scenePhase == .active, store.connection != nil else { return }
                while !Task.isCancelled {
                    await store.refresh()
                    do {
                        try await Task.sleep(for: .seconds(15))
                    } catch {
                        return
                    }
                }
            }
        }
    }
}
