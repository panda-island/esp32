import SwiftUI

struct SyncStatusView: View {
    let store: LendingStore

    var body: some View {
        if !store.hasAccess || store.errorMessage != nil || store.snapshot != nil || store.isRefreshing {
            LendingCard {
                VStack(alignment: .leading, spacing: 8) {
                    status
                }
            }
        }
    }

    @ViewBuilder private var status: some View {
        if !store.hasAccess {
            Label("目前顯示示範資料", systemImage: "info.circle")
                .font(.subheadline.weight(.semibold))
        } else if let snapshot = store.snapshot {
            let date = snapshot.syncedAt.formatted(date: .abbreviated, time: .shortened)
            HStack(spacing: 9) {
                LendingIcon(symbol: "calendar")
                ViewThatFits(in: .horizontal) {
                    HStack {
                        Text("最後同步").fontWeight(.semibold)
                        Spacer(minLength: 12)
                        Text(date).foregroundStyle(.secondary)
                    }
                    .fixedSize(horizontal: true, vertical: false)
                    VStack(alignment: .leading, spacing: 3) {
                        Text("最後同步").fontWeight(.semibold)
                        Text(date).foregroundStyle(.secondary)
                    }
                }
            }
            .font(.subheadline)
            .accessibilityElement(children: .combine)
        } else if store.isRefreshing {
            ProgressView("讀取裝置資料中")
        }
        if let error = store.errorMessage {
            Label(error, systemImage: "exclamationmark.circle")
                .font(.subheadline)
                .foregroundStyle(.secondary)
        }
    }
}
