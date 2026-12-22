import SwiftUI

struct InventoryView: View {
    let store: LendingStore
    let isActive: Bool
    let openAccount: () -> Void
    @Environment(\.scenePhase) private var scenePhase
    @Environment(\.dynamicTypeSize) private var dynamicTypeSize
    @Environment(\.accessibilityReduceMotion) private var reduceMotion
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
            LendingPage(title: "借還操作") {
                OperationSection(store: store, openAccount: openAccount)
                if let snapshot = store.displaySnapshot {
                    LendingSection(title: "庫存總覽") {
                        LendingCard {
                            let layout = dynamicTypeSize.isAccessibilitySize
                                ? AnyLayout(VStackLayout(spacing: 8))
                                : AnyLayout(HStackLayout(spacing: 8))
                            layout {
                                ForEach(Filter.allCases.dropFirst()) { metric($0, items: snapshot.items) }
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
                                HStack {
                                    Label("篩選", systemImage: "line.3.horizontal.decrease")
                                        .foregroundStyle(.secondary)
                                    Spacer(minLength: 8)
                                    Picker("物品狀態", selection: $filter) {
                                        ForEach(Filter.allCases) { Text($0.rawValue).tag($0) }
                                    }
                                    .labelsHidden()
                                    .pickerStyle(.menu)
                                    .frame(minHeight: 44)
                                }
                                if items.isEmpty {
                                    Text("沒有符合條件的物品").foregroundStyle(.secondary)
                                }
                            }
                        }
                        LazyVStack(spacing: 8) {
                            ForEach(items) { item in
                                LendingCard { LoanItemRow(item: item, availabilityOnly: true) }
                            }
                        }
                    }
                }
                if store.errorMessage != nil || store.isRefreshing && store.snapshot == nil {
                    SyncStatusView(store: store)
                }
            }
            .safeAreaInset(edge: .top, spacing: 4) {
                if isActive, let result = store.recentResult {
                    LoanResultBanner(event: result)
                        .id(result.eventID)
                        .frame(maxWidth: 570)
                        .padding(.horizontal, 20)
                        .padding(.vertical, 4)
                        .transition(.opacity)
                }
            }
            .animation(reduceMotion ? .easeOut(duration: 0.15) : .smooth(duration: 0.3),
                       value: store.recentResult?.eventID)
            .searchable(text: $searchText, prompt: "搜尋名稱或類別")
            .refreshable {
                async let operation: Void = store.refreshOperation()
                await store.refresh()
                await operation
            }
            .task(id: scenePhase == .active && store.hasAccess) {
                guard scenePhase == .active, store.hasAccess else { return }
                await store.monitorOperation()
            }
        }
    }

    private func metric(_ status: Filter, items: [LoanItem]) -> some View {
        let count = items.filter(status.includes).count
        let selected = filter == status
        return Button {
            filter = selected ? .all : status
        } label: {
            VStack(spacing: 3) {
                Text(count.formatted())
                    .font(.title2.bold())
                    .monospacedDigit()
                    .foregroundStyle(selected ? LendingPalette.accent : Color.primary)
                Label(status.rawValue, systemImage: selected ? "checkmark.circle.fill" : status.icon)
                    .font(.footnote.weight(.semibold))
                    .foregroundStyle(selected ? LendingPalette.accent : Color.primary)
            }
            .frame(maxWidth: .infinity, minHeight: 60)
            .padding(.vertical, 4)
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .background(LendingPalette.accent.opacity(selected ? 0.15 : 0.04), in: RoundedRectangle(cornerRadius: 12))
        .overlay {
            RoundedRectangle(cornerRadius: 12)
                .strokeBorder(LendingPalette.accent.opacity(selected ? 0.55 : 0.16))
                .allowsHitTesting(false)
        }
        .accessibilityLabel(status.rawValue)
        .accessibilityValue("\(count) 件")
        .accessibilityAddTraits(selected ? .isSelected : [])
    }
}
