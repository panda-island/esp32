import SwiftUI

struct OperationSection: View {
    let store: LendingStore
    @Environment(\.dynamicTypeSize) private var dynamicTypeSize

    var body: some View {
        LendingSection(title: "借還操作") {
            if !store.hasAccess {
                LendingCard {
                    Label("示範模式", systemImage: "info.circle")
                        .font(.headline)
                }
            } else {
                let state = store.boxOperation
                TimelineView(.periodic(from: .now, by: 1)) { context in
                    let deadline = state?.sessionUntil ?? .distantPast
                    if let state, state.online && deadline > context.date {
                        countdown(seconds: max(1, Int(ceil(deadline.timeIntervalSince(context.date)))), state: state)
                    } else {
                        modeCard(state: state)
                    }
                }
            }
        }
    }

    private func modeCard(state: BoxOperation?) -> some View {
        LendingCard {
            VStack(alignment: .leading, spacing: 10) {
                let online = state?.online == true
                HStack(alignment: .top, spacing: 10) {
                    LendingIcon(symbol: online ? "wave.3.right" : "wifi.exclamationmark")
                    VStack(alignment: .leading, spacing: 3) {
                        Text(online ? "目前為\(state?.mode.title ?? "借還模式")" : "借還箱狀態")
                            .font(.headline)
                        Text(guidance(for: state))
                            .font(.subheadline)
                            .foregroundStyle(.secondary)
                    }
                }
                Divider()
                VStack(spacing: 0) {
                    ForEach(BorrowMode.allCases) { mode in
                        if mode != .borrow { Divider() }
                        Button {
                            Task { await store.selectMode(mode) }
                        } label: {
                            HStack(spacing: 10) {
                                LendingIcon(symbol: mode.icon)
                                Text(mode.title).foregroundStyle(.primary)
                                Spacer()
                                if state?.mode == mode {
                                    Image(systemName: "checkmark.circle.fill")
                                        .foregroundStyle(.tint)
                                        .accessibilityHidden(true)
                                }
                            }
                        }
                        .buttonStyle(LendingActionStyle())
                        .disabled(!store.isBound || store.requestedMode != nil || state?.canChooseMode != true || state?.mode == mode)
                        .accessibilityAddTraits(state?.mode == mode ? .isSelected : [])
                    }
                }
                if let mode = store.requestedMode {
                    ProgressView("等待借還箱切換至\(mode.title)")
                        .font(.subheadline)
                } else if !store.isBound {
                    Text("到「我的帳號」綁定使用者卡，即可切換模式。")
                        .font(.subheadline)
                        .foregroundStyle(.secondary)
                }
                if let error = store.operationError {
                    Label(error, systemImage: "exclamationmark.circle")
                        .font(.subheadline)
                        .foregroundStyle(.secondary)
                }
            }
        }
    }

    private func guidance(for state: BoxOperation?) -> String {
        if store.operationUnavailable { return "暫時無法讀取借還箱狀態。" }
        if let state {
            if state.online && state.status == "IDENTIFIED" {
                return "刷卡時間已到，請重新刷使用者卡。"
            }
            return state.guidance
        }
        if store.operationLoaded { return "借還箱尚未回報狀態，請確認韌體與 Wi-Fi。" }
        return "正在讀取借還箱狀態。"
    }

    private func countdown(seconds: Int, state: BoxOperation) -> some View {
        LendingCard {
            VStack(spacing: 16) {
                VStack(spacing: 4) {
                    Text("請刷物品卡").font(.title2.bold())
                    Text("身分已確認 · \(state.mode.title)")
                        .font(.subheadline)
                        .foregroundStyle(.secondary)
                }
                ZStack {
                    Circle().strokeBorder(LendingPalette.accent.opacity(0.14), lineWidth: 7)
                        .accessibilityHidden(true)
                    Circle()
                        .trim(from: 0, to: min(1, Double(seconds) / 30))
                        .stroke(LendingPalette.accent.gradient, style: StrokeStyle(lineWidth: 7, lineCap: .round))
                        .rotationEffect(.degrees(-90))
                        .padding(3.5)
                        .accessibilityHidden(true)
                    VStack(spacing: 3) {
                        Image(systemName: "wave.3.right")
                            .font(.title3.weight(.semibold))
                            .foregroundStyle(.tint)
                            .accessibilityHidden(true)
                        if !dynamicTypeSize.isAccessibilitySize {
                            countdownValue(seconds)
                        }
                    }
                    .padding(16)
                }
                .frame(width: 150, height: 150)
                .glassEffect(.regular, in: Circle())
                if dynamicTypeSize.isAccessibilitySize {
                    countdownValue(seconds)
                }
                if state.status != "IDENTIFIED" {
                    Text(state.guidance)
                        .font(.subheadline)
                        .foregroundStyle(.secondary)
                }
            }
            .multilineTextAlignment(.center)
            .frame(maxWidth: .infinity)
            .padding(.vertical, 10)
        }
    }

    private func countdownValue(_ seconds: Int) -> some View {
        Text("\(seconds) 秒")
            .font(.largeTitle.bold())
            .monospacedDigit()
            .foregroundStyle(.tint)
            .accessibilityLabel("刷卡剩餘 \(seconds) 秒")
    }
}
