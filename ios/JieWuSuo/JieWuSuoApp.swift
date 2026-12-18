import SwiftUI

@main
struct JieWuSuoApp: App {
    #if RFID_REMOTE_PUSH
    @UIApplicationDelegateAdaptor(PushRegistration.self) private var pushRegistration
    #endif
    @Environment(\.scenePhase) private var scenePhase
    @State private var store = LendingStore()
    @State private var selection: Screen = .inventory

    private enum Screen {
        case inventory, loans, history, account
    }

    var body: some Scene {
        WindowGroup {
            TabView(selection: $selection) {
                Tab("借物所", systemImage: "shippingbox", value: Screen.inventory) {
                    InventoryView(store: store)
                }
                Tab("我的借用", systemImage: "clock.arrow.circlepath", value: Screen.loans) {
                    MyLoansView(store: store) { selection = .account }
                }
                Tab("借還紀錄", systemImage: "doc.text", value: Screen.history) {
                    HistoryView(store: store)
                }
                Tab("我的帳號", systemImage: "person.crop.circle", value: Screen.account) {
                    AccountView(store: store)
                }
            }
            .tint(LendingPalette.accent)
            #if APP_STORE_SCREENSHOTS && targetEnvironment(simulator)
            .task {
                let arguments = ProcessInfo.processInfo.arguments
                if arguments.contains("--capture-02-My-Loans") { selection = .loans }
                if arguments.contains("--capture-03-History") { selection = .history }
                if arguments.contains("--capture-05-Account") { selection = .account }
                store.loadScreenshotData()
            }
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
