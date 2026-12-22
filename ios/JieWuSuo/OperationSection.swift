import SwiftUI

struct OperationSection: View {
    let store: LendingStore
    let openAccount: () -> Void
    @Environment(\.dynamicTypeSize) private var dynamicTypeSize
    @Environment(\.accessibilityReduceMotion) private var reduceMotion

    var body: some View {
        VStack(spacing: 12) {
            if store.hasAccess {
                let state = store.boxOperation
                if store.isBound {
                    modeControls(state)
                }
                OperationStatusCard(state: state, unavailable: store.operationUnavailable,
                                    loaded: store.operationLoaded, bound: store.isBound,
                                    closingDeadline: store.closingDeadline)
                if !store.isBound {
                    Button("綁定使用者卡", systemImage: "person.crop.circle.badge.plus", action: openAccount)
                        .buttonStyle(.borderedProminent)
                        .controlSize(.large)
                        .frame(maxWidth: .infinity)
                }
                if let session = state?.cancellableSession, state?.online == true {
                    Button("結束本次操作", systemImage: "xmark.circle") {
                        Task { await store.endOperation(session) }
                    }
                    .buttonStyle(.bordered)
                    .controlSize(.large)
                    .disabled(store.isSendingOperation)
                }
                if store.isEndingOperation {
                    ProgressView("正在結束操作")
                        .font(.subheadline)
                }
                if let error = store.operationError {
                    LendingCard {
                        Label(error, systemImage: "exclamationmark.circle")
                            .font(.subheadline)
                    }
                }
            } else {
                LendingCard {
                    Label("示範模式", systemImage: "info.circle")
                        .font(.headline)
                }
            }
        }
    }

    private func modeControls(_ state: BoxOperation?) -> some View {
        let layout = dynamicTypeSize.isAccessibilitySize ? AnyLayout(VStackLayout(spacing: 10))
            : AnyLayout(HStackLayout(spacing: 10))
        return layout {
            ForEach(BorrowMode.allCases) { mode in
                let selected = state?.online == true && state?.mode == mode
                let pending = store.requestedMode == mode
                Button {
                    Task { await store.selectMode(mode) }
                } label: {
                    HStack(spacing: 8) {
                        if pending {
                            ProgressView().tint(.white)
                        } else {
                            Image(systemName: selected ? "checkmark.circle.fill" : mode.icon)
                                .accessibilityHidden(true)
                        }
                        Text(pending ? "切換中…" : mode.title)
                    }
                    .font(.headline)
                    .frame(maxWidth: .infinity, minHeight: 58)
                    .padding(.horizontal, 8)
                    .foregroundStyle(selected || pending ? Color.white : Color.primary)
                    .background {
                        let shape = RoundedRectangle(cornerRadius: 18)
                        if selected || pending {
                            shape.fill(Color(red: 0.07, green: 0.28, blue: 0.62).gradient)
                        } else {
                            shape.fill(.regularMaterial)
                            shape.strokeBorder(LendingPalette.accent.opacity(0.44))
                        }
                    }
                    .contentShape(RoundedRectangle(cornerRadius: 18))
                }
                .buttonStyle(.plain)
                .disabled(selected || store.isSendingOperation || state?.canChooseMode != true)
                .opacity(selected || pending || state?.canChooseMode == true ? 1 : 0.58)
                .accessibilityLabel(mode.title)
                .accessibilityValue(pending ? "切換中" : "")
                .accessibilityAddTraits(selected ? .isSelected : [])
            }
        }
        .animation(reduceMotion ? nil : .easeInOut(duration: 0.2), value: store.requestedMode)
        .animation(reduceMotion ? nil : .easeInOut(duration: 0.2), value: state?.mode)
    }
}
