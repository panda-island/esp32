import SwiftUI

struct HistoryView: View {
    let store: LendingStore
    let openAccount: () -> Void

    var body: some View {
        NavigationStack {
            LendingPage(title: "我的紀錄") {
                if !store.isBound {
                    LendingCard {
                        VStack(alignment: .leading, spacing: 8) {
                            Label("綁定使用者卡後可查看個人借還紀錄", systemImage: "person.crop.circle")
                            Button("前往帳號綁定", systemImage: "arrow.right", action: openAccount)
                                .buttonStyle(LendingActionStyle())
                        }
                    }
                } else if let events = store.profile?.events {
                    if store.profileIsStale {
                        LendingCard { Label("更新失敗，以下為上次同步的資料", systemImage: "wifi.exclamationmark") }
                    }
                    if events.isEmpty {
                        LendingCard { Label("近期沒有可顯示的個人紀錄", systemImage: "clock") }
                    }
                    ForEach(events) { event in
                        LendingCard {
                            let borrowed = event.action == .borrowed
                            HStack(alignment: .top, spacing: 12) {
                                LendingIcon(symbol: borrowed ? "arrow.up.right" : "arrow.down.left",
                                            tint: borrowed ? LendingPalette.accent : .teal)
                                VStack(alignment: .leading, spacing: 4) {
                                    Text(borrowed ? "借出" : "歸還")
                                        .font(.subheadline.weight(.semibold))
                                    Text(event.item).font(.headline)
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
                } else {
                    LendingCard {
                        if let error = store.accountError {
                            Label(error, systemImage: "exclamationmark.circle")
                        } else {
                            ProgressView("讀取個人紀錄中")
                        }
                    }
                }
            }
            .refreshable { await store.refresh() }
        }
    }
}
