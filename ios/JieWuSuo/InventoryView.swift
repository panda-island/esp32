import SwiftUI

struct InventoryView: View {
    let store: LendingStore
    @Environment(\.scenePhase) private var scenePhase
    @State private var searchText = ""
    @State private var filter: Filter = .all

    private enum Filter: String, CaseIterable, Identifiable {
        case all = "全部"
        case available = "可借用"
        case borrowed = "借用中"
        case overdue = "已逾期"

        var id: Self { self }

        func includes(_ item: LoanItem) -> Bool {
            switch self {
            case .all: true
            case .available: !item.isBorrowed
            case .borrowed: item.isBorrowed
            case .overdue: item.isOverdue
            }
        }
    }

    var body: some View {
        NavigationStack {
            List {
                SyncStatusView(store: store)
                OperationSection(store: store)
                if let snapshot = store.displaySnapshot {
                    Section("庫存總覽") {
                        ForEach(Filter.allCases.filter { $0 != .all }) { status in
                            LabeledContent(status.rawValue, value: snapshot.items.filter(status.includes).count.formatted())
                        }
                    }
                    let items = snapshot.items.filter { item in
                        filter.includes(item) && (searchText.isEmpty ||
                            item.name.localizedStandardContains(searchText) ||
                            item.category.localizedStandardContains(searchText))
                    }
                    Section("物品") {
                        Picker("篩選", selection: $filter) {
                            ForEach(Filter.allCases) { Text($0.rawValue).tag($0) }
                        }
                        if items.isEmpty {
                            Text("沒有符合條件的物品").foregroundStyle(.secondary)
                        }
                        ForEach(items) { item in
                            LoanItemRow(item: item)
                        }
                    }
                }
            }
            .searchable(text: $searchText, prompt: "搜尋名稱或類別")
            .navigationTitle("借物所")
            .refreshable {
                async let operation: Void = store.refreshOperation()
                await store.refresh()
                await operation
            }
            #if !(APP_STORE_SCREENSHOTS && targetEnvironment(simulator))
            .task(id: scenePhase == .active && store.hasAccess) {
                guard scenePhase == .active, store.hasAccess else { return }
                await store.monitorOperation()
            }
            #endif
        }
    }
}
