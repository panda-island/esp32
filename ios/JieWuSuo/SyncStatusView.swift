import SwiftUI

struct SyncStatusView: View {
    let store: LendingStore

    var body: some View {
        Section {
            if store.connection == nil {
                Label("目前顯示示範資料", systemImage: "info.circle")
                Text("可在設定中連接自己的借還箱。").foregroundStyle(.secondary)
            }
            if let error = store.errorMessage {
                Label(error, systemImage: "exclamationmark.circle").foregroundStyle(.orange)
            }
            if store.connection != nil {
                if let snapshot = store.snapshot {
                    LabeledContent("裝置最後同步", value: snapshot.syncedAt.formatted(date: .abbreviated, time: .shortened))
                } else if store.isRefreshing {
                    ProgressView("讀取裝置資料中")
                }
            }
        }
    }
}
