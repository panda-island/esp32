import SwiftUI

struct HistoryView: View {
    let store: LendingStore

    var body: some View {
        NavigationStack {
            LendingPage(title: "借還紀錄") {
                if let snapshot = store.displaySnapshot {
                    LendingSection(title: "最近 20 筆") {
                        if snapshot.events.isEmpty {
                            LendingCard { Label("目前沒有紀錄", systemImage: "clock") }
                        }
                        ForEach(snapshot.events) { event in
                            LendingCard {
                                let borrowed = event.action == .borrowed
                                HStack(alignment: .top, spacing: 12) {
                                    LendingIcon(symbol: borrowed ? "arrow.up.right" : "arrow.down.left",
                                                tint: borrowed ? .accentColor : .teal)
                                    VStack(alignment: .leading, spacing: 4) {
                                        Text(borrowed ? "借出" : "歸還")
                                            .font(.subheadline.weight(.semibold))
                                            .foregroundStyle(borrowed ? Color.accentColor : Color.teal)
                                        Text(event.item).font(.headline)
                                        Text(event.user).foregroundStyle(.secondary)
                                        if let date = event.at {
                                            Text(date, format: .dateTime.month().day().hour().minute())
                                                .foregroundStyle(.secondary)
                                        } else {
                                            Text("裝置當時未校時").foregroundStyle(.secondary)
                                        }
                                    }
                                }
                                .padding(.vertical, 3)
                                .accessibilityElement(children: .combine)
                            }
                        }
                    }
                }
                SyncStatusView(store: store)
            }
            .refreshable { await store.refresh() }
        }
    }
}
