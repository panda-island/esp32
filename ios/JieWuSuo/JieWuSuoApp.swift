import SwiftUI

@main
struct JieWuSuoApp: App {
    #if RFID_REMOTE_PUSH
    @UIApplicationDelegateAdaptor(PushRegistration.self) private var pushRegistration
    #endif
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
                Tab("我的借用", systemImage: "person.crop.circle") {
                    AccountView(store: store)
                }
            }
            .tint(Color(red: 0.10, green: 0.51, blue: 0.40))
            .task(id: scenePhase) {
                if scenePhase == .active { await store.activate() }
            }
            .task(id: scenePhase == .active && store.hasAccess) {
                guard scenePhase == .active, store.hasAccess else { return }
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
