import SwiftUI

@main
struct JieWuSuoApp: App {
    #if RFID_REMOTE_PUSH
    @UIApplicationDelegateAdaptor(PushRegistration.self) private var pushRegistration
    #endif
    @Environment(\.scenePhase) private var scenePhase
    @State private var store = LendingStore()
    #if APP_STORE_SCREENSHOTS && targetEnvironment(simulator)
    @State private var selection = ScreenshotTab.initial
    #else
    @State private var selection = "inventory"
    #endif

    var body: some Scene {
        WindowGroup {
            TabView(selection: $selection) {
                Tab("庫存", systemImage: "shippingbox", value: "inventory") {
                    InventoryView(store: store)
                }
                Tab("借還紀錄", systemImage: "clock.arrow.circlepath", value: "history") {
                    HistoryView(store: store)
                }
                Tab("我的借用", systemImage: "person.crop.circle", value: "account") {
                    AccountView(store: store)
                }
            }
            .tint(Color(red: 0.10, green: 0.51, blue: 0.40))
            #if APP_STORE_SCREENSHOTS && targetEnvironment(simulator)
            .task { store.loadScreenshotData() }
            #else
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
            #endif
        }
    }
}
