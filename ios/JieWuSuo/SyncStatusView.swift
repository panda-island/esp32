import SwiftUI

struct SyncStatusView: View {
    let store: LendingStore

    var body: some View {
        Section {
            if !store.hasAccess {
                Label("目前顯示示範資料", systemImage: "info.circle")
                Text("安裝借還箱專用版後即可連線。").foregroundStyle(.secondary)
            }
            if let error = store.errorMessage {
                Label(error, systemImage: "exclamationmark.circle").foregroundStyle(.orange)
            }
            if store.hasAccess {
                if let snapshot = store.snapshot {
                    LabeledContent("裝置最後同步", value: snapshot.syncedAt.formatted(date: .abbreviated, time: .shortened))
                } else if store.isRefreshing {
                    ProgressView("讀取裝置資料中")
                }
            }
        }
    }
}
