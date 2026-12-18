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

        var icon: String {
            switch self {
            case .all: "shippingbox"
            case .available: "checkmark.circle"
            case .borrowed: "clock"
            case .overdue: "exclamationmark.circle"
            }
        }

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
            LendingPage(title: "借物所") {
                OperationSection(store: store)
                if let snapshot = store.displaySnapshot {
                    LendingSection(title: "庫存總覽") {
                        LendingCard {
                            VStack(spacing: 0) {
                                ForEach(Filter.allCases.dropFirst()) { status in
                                    if status != .available { Divider() }
                                    Button {
                                        filter = filter == status ? .all : status
                                    } label: {
                                        HStack(spacing: 10) {
                                            LendingIcon(symbol: status.icon)
                                            Text(status.rawValue).foregroundStyle(.primary)
                                            Spacer()
                                            Text(snapshot.items.filter(status.includes).count.formatted())
                                                .monospacedDigit()
                                                .foregroundStyle(.secondary)
                                            Image(systemName: filter == status ? "checkmark" : "chevron.right")
                                                .font(.footnote.weight(.semibold))
                                                .accessibilityHidden(true)
                                        }
                                    }
                                    .buttonStyle(LendingActionStyle())
                                    .accessibilityAddTraits(filter == status ? .isSelected : [])
                                }
                            }
                        }
                    }
                    let items = snapshot.items.filter { item in
                        filter.includes(item) && (searchText.isEmpty ||
                            item.name.localizedStandardContains(searchText) ||
                            item.category.localizedStandardContains(searchText))
                    }
                    LendingSection(title: "物品") {
                        LendingCard {
                            VStack(alignment: .leading, spacing: 8) {
                                Picker("篩選", selection: $filter) {
                                    ForEach(Filter.allCases) { Text($0.rawValue).tag($0) }
                                }
                                .pickerStyle(.menu)
                                .frame(minHeight: 44, alignment: .leading)
                                if items.isEmpty {
                                    Text("沒有符合條件的物品").foregroundStyle(.secondary)
                                }
                            }
                        }
                        LazyVStack(spacing: 8) {
                            ForEach(items) { item in
                                LendingCard { LoanItemRow(item: item) }
                            }
                        }
                    }
                }
                SyncStatusView(store: store)
            }
            .searchable(text: $searchText, prompt: "搜尋名稱或類別")
            .refreshable {
                async let operation: Void = store.refreshOperation()
                await store.refresh()
                await operation
            }
            #if !APP_STORE_SCREENSHOTS
            .task(id: scenePhase == .active && store.hasAccess) {
                guard scenePhase == .active, store.hasAccess else { return }
                await store.monitorOperation()
            }
            #endif
        }
    }
}
