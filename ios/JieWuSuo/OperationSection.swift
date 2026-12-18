import SwiftUI

struct OperationSection: View {
    let store: LendingStore

    var body: some View {
        Section("借還操作") {
            if !store.hasAccess {
                Label("示範資料。借還操作需連線到借還箱。", systemImage: "info.circle")
                    .foregroundStyle(.secondary)
            } else {
                let state = store.boxOperation
                TimelineView(.periodic(from: .now, by: 1)) { context in
                    let deadline = state?.sessionUntil ?? .distantPast
                    let waiting = state?.online == true && deadline > context.date
                    if waiting {
                        VStack(alignment: .leading, spacing: 4) {
                            Label("身分已確認，請刷物品卡", systemImage: "wave.3.right")
                                .font(.headline)
                            Text("剩下 \(max(1, Int(ceil(deadline.timeIntervalSince(context.date))))) 秒")
                                .monospacedDigit()
                        }
                        .accessibilityElement(children: .combine)
                    } else if store.operationUnavailable {
                        Label("暫時無法讀取借還箱狀態。", systemImage: "exclamationmark.circle")
                            .foregroundStyle(.secondary)
                    } else {
                        Text(state?.guidance ?? (store.operationLoaded
                            ? "借還箱尚未回報操作狀態。請確認已更新韌體並連上 Wi-Fi。"
                            : "正在讀取借還箱狀態。"))
                            .foregroundStyle(.secondary)
                    }
                }
                if let state {
                    LabeledContent("目前模式", value: state.mode.title)
                }
                ForEach(BorrowMode.allCases) { mode in
                    Button {
                        Task { await store.selectMode(mode) }
                    } label: {
                        Label(mode.title, systemImage: mode.icon)
                            .frame(maxWidth: .infinity, minHeight: 30, alignment: .leading)
                    }
                    .disabled(!store.isBound || store.requestedMode != nil || state?.canChooseMode != true || state?.mode == mode)
                    .accessibilityAddTraits(state?.mode == mode ? .isSelected : [])
                }
                if let mode = store.requestedMode {
                    ProgressView("等待借還箱切換至\(mode.title)")
                } else if !store.isBound {
                    Text("到「我的借用」綁定使用者卡，即可切換模式。")
                        .font(.footnote)
                        .foregroundStyle(.secondary)
                }
                if let error = store.operationError {
                    Label(error, systemImage: "exclamationmark.circle")
                        .foregroundStyle(.secondary)
                }
            }
        }
    }
}
