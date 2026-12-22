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
            tabs
                .tint(LendingPalette.accent)
                .onChange(of: scenePhase, initial: true) { _, phase in
                    store.setForeground(phase == .active)
                }
                .sensoryFeedback(.success, trigger: store.recentResult?.eventID) { _, eventID in
                    scenePhase == .active && eventID != nil
                }
                .sensoryFeedback(.selection, trigger: store.confirmedModeChange) { _, commandID in
                    scenePhase == .active && commandID != nil
                }
                #if RFID_REMOTE_PUSH
                .onReceive(NotificationCenter.default.publisher(for: PushRegistration.didRegister)) { _ in
                    Task { await store.uploadPushRegistration() }
                }
                #endif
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

    @ViewBuilder private var tabs: some View {
        if #available(iOS 18, *) {
            TabView(selection: $selection) {
                Tab("借還操作", systemImage: "shippingbox", value: Screen.inventory) {
                    InventoryView(store: store, isActive: selection == .inventory) { selection = .account }
                }
                Tab("我的借用", systemImage: "clock.arrow.circlepath", value: Screen.loans) {
                    MyLoansView(store: store) { selection = .account }
                }
                Tab("我的紀錄", systemImage: "doc.text", value: Screen.history) {
                    HistoryView(store: store) { selection = .account }
                }
                Tab("我的帳號", systemImage: "person.crop.circle", value: Screen.account) {
                    AccountView(store: store)
                }
            }
        } else {
            TabView(selection: $selection) {
                InventoryView(store: store, isActive: selection == .inventory) { selection = .account }
                    .tabItem { Label("借還操作", systemImage: "shippingbox") }
                    .tag(Screen.inventory)
                MyLoansView(store: store) { selection = .account }
                    .tabItem { Label("我的借用", systemImage: "clock.arrow.circlepath") }
                    .tag(Screen.loans)
                HistoryView(store: store) { selection = .account }
                    .tabItem { Label("我的紀錄", systemImage: "doc.text") }
                    .tag(Screen.history)
                AccountView(store: store)
                    .tabItem { Label("我的帳號", systemImage: "person.crop.circle") }
                    .tag(Screen.account)
            }
        }
    }
}
