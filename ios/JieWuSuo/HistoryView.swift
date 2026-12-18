import SwiftUI

struct HistoryView: View {
    let store: LendingStore

    var body: some View {
        NavigationStack {
            List {
                SyncStatusView(store: store)
                if let snapshot = store.displaySnapshot {
                    Section("最近 20 筆") {
                        if snapshot.events.isEmpty {
                            ContentUnavailableView("目前沒有紀錄", systemImage: "clock")
                        }
                        ForEach(snapshot.events) { event in
                            VStack(alignment: .leading, spacing: 6) {
                                Label(event.action == .borrowed ? "借出" : "歸還",
                                      systemImage: event.action == .borrowed ? "arrow.up.right" : "arrow.down.left")
                                    .font(.subheadline)
                                    .foregroundStyle(.tint)
                                Text(event.item).font(.headline)
                                Text(event.user).foregroundStyle(.secondary)
                                if let date = event.at {
                                    Text(date, format: .dateTime.month().day().hour().minute())
                                        .foregroundStyle(.secondary)
                                } else {
                                    Text("裝置當時未校時").foregroundStyle(.secondary)
                                }
                            }
                            .padding(.vertical, 4)
                            .accessibilityElement(children: .combine)
                        }
                    }
                }
            }
            .navigationTitle("借還紀錄")
            .refreshable { await store.refresh() }
        }
    }
}
