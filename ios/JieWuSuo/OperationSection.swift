import SwiftUI

struct OperationSection: View {
    let store: LendingStore
    let openAccount: () -> Void
    @Environment(\.dynamicTypeSize) private var dynamicTypeSize
    @Environment(\.accessibilityReduceTransparency) private var reduceTransparency

    var body: some View {
        LendingSection(title: "借還箱") {
            if !store.hasAccess {
                LendingCard {
                    Label("示範模式", systemImage: "info.circle")
                        .font(.headline)
                    Text("可先瀏覽庫存。連線後綁定使用者卡，即可切換借還模式。")
                        .font(.subheadline)
                        .foregroundStyle(.secondary)
                }
            } else {
                let state = store.boxOperation
                if let state, state.online, let deadline = state.doorUntil {
                    TimelineView(.periodic(from: .now, by: 1)) { context in
                        let seconds = max(0, Int(ceil(deadline.timeIntervalSince(context.date))))
                        LendingCard {
                            Label(seconds == 0 ? "請立即關門" : seconds <= 5 ? "請關門 · 剩 \(seconds) 秒" : "箱門已開啟 · 剩 \(seconds) 秒可關門",
                                  systemImage: seconds <= 5 ? "exclamationmark.triangle" : "door.left.hand.open")
                                .font(.headline)
                                .foregroundStyle(seconds <= 5 ? Color.orange : Color.primary)
                        }
                    }
                }
                if let state, state.online, let deadline = state.sessionUntil, deadline > .now {
                    TimelineView(.periodic(from: .now, by: 1)) { context in
                        if deadline > context.date && state.waitingForDoor != true {
                            countdown(seconds: max(1, Int(ceil(deadline.timeIntervalSince(context.date)))), state: state)
                        } else {
                            modeCard(state: state)
                        }
                    }
                } else {
                    modeCard(state: state)
                }
                if let session = state?.cancellableSession, state?.online == true {
                    Button("結束本次操作", systemImage: "xmark.circle") {
                        Task { await store.endOperation(session) }
                    }
                    .buttonStyle(LendingActionStyle())
                    .disabled(store.isSendingOperation)
                }
                if store.isEndingOperation {
                    ProgressView("等待借還箱確認結束")
                        .font(.subheadline)
                }
                if let error = store.operationError {
                    Label(error, systemImage: "exclamationmark.circle")
                        .font(.subheadline)
                        .foregroundStyle(.secondary)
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
                        Text(online ? state?.mode.title ?? "借還模式" : "借還箱狀態")
                            .font(.headline)
                        Text(guidance(for: state))
                            .font(.subheadline)
                            .foregroundStyle(.secondary)
                        if online, let open = state?.doorOpen {
                            Label(open ? "箱門已開啟" : "箱門已關閉",
                                  systemImage: open ? "door.left.hand.open" : "door.left.hand.closed")
                                .font(.footnote)
                                .foregroundStyle(.secondary)
                        }
                    }
                }
                if dynamicTypeSize.isAccessibilitySize {
                    VStack(spacing: 8) {
                        ForEach(BorrowMode.allCases) { modeButton($0, state: state) }
                    }
                } else {
                    HStack(spacing: 8) {
                        ForEach(BorrowMode.allCases) { modeButton($0, state: state) }
                    }
                }
                if let mode = store.requestedMode {
                    ProgressView("等待借還箱切換至\(mode.title)")
                        .font(.subheadline)
                } else if !store.isBound {
                    Button("前往綁定使用者卡", systemImage: "person.crop.circle.badge.plus", action: openAccount)
                        .buttonStyle(LendingActionStyle())
                        .font(.subheadline.weight(.semibold))
                } else if state?.canChooseMode == true {
                    Text("先選模式。到箱前刷使用者卡後，請立即開門。")
                        .font(.subheadline)
                        .foregroundStyle(.secondary)
                }
            }
        }
    }

    private func modeButton(_ mode: BorrowMode, state: BoxOperation?) -> some View {
        let selected = state?.mode == mode
        return Button {
            Task { await store.selectMode(mode) }
        } label: {
            HStack(spacing: 6) {
                Image(systemName: selected ? "checkmark.circle.fill" : mode.icon)
                    .accessibilityHidden(true)
                Text(mode.title)
            }
            .font(.subheadline.weight(.semibold))
            .foregroundStyle(selected ? LendingPalette.accent : Color.primary)
            .padding(.horizontal, 8)
            .frame(maxWidth: .infinity, minHeight: 46)
        }
        .buttonStyle(.plain)
        .background(LendingPalette.accent.opacity(selected ? 0.15 : 0.06), in: RoundedRectangle(cornerRadius: 12))
        .disabled(!store.isBound || store.isSendingOperation || state?.canChooseMode != true || selected)
        .accessibilityAddTraits(selected ? .isSelected : [])
    }

    private func guidance(for state: BoxOperation?) -> String {
        if store.operationUnavailable { return "暫時無法讀取借還箱狀態。" }
        if let state {
            if state.online && state.waitingForDoor == true && (state.sessionUntil ?? .distantPast) > .now {
                return "身分已確認，請先開門，再刷物品卡。"
            }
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
                    if state.doorUntil != nil {
                        Text("也可直接關門結束操作")
                            .font(.subheadline)
                            .foregroundStyle(.secondary)
                    }
                }
                timerSurface {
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
                }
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

    @ViewBuilder private func timerSurface<Content: View>(@ViewBuilder content: () -> Content) -> some View {
        if #available(iOS 26, *), !reduceTransparency {
            content().glassEffect(.regular, in: Circle())
        } else if reduceTransparency {
            content().background(LendingPalette.accent.opacity(0.09), in: Circle())
        } else {
            content().background(.thinMaterial, in: Circle())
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
