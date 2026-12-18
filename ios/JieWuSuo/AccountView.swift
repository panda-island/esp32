import SwiftUI
import UIKit

struct MyLoansView: View {
    let store: LendingStore
    let openAccount: () -> Void

    var body: some View {
        NavigationStack {
            LendingPage(title: "我的借用") {
                if let profile = store.profile {
                    LendingSection(title: "借用額度") {
                        LendingCard {
                            VStack(alignment: .leading, spacing: 8) {
                                Label(profile.name, systemImage: "person.crop.circle")
                                    .font(.subheadline.weight(.semibold))
                                    .foregroundStyle(.secondary)
                                if let remaining = profile.remainingQuota, let quota = profile.quota {
                                    HStack(alignment: .firstTextBaseline, spacing: 6) {
                                        Text(remaining.formatted())
                                            .font(.largeTitle.bold())
                                            .monospacedDigit()
                                            .foregroundStyle(.tint)
                                        Text("/ \(quota) 件").font(.headline)
                                    }
                                    .accessibilityLabel("剩餘 \(remaining) 件，總額度 \(quota) 件")
                                    Text("已借用 \(profile.items.count) 件")
                                        .font(.subheadline)
                                        .foregroundStyle(.secondary)
                                } else {
                                    Text("等待借還箱同步額度").foregroundStyle(.secondary)
                                }
                            }
                            .padding(.vertical, 4)
                        }
                    }
                    LendingSection(title: "應還物品") {
                        if profile.items.isEmpty {
                            LendingCard {
                                Label("目前沒有借用中的物品", systemImage: "checkmark.circle")
                                    .foregroundStyle(.secondary)
                            }
                        } else {
                            ForEach(profile.items.sorted(by: dueFirst)) { item in
                                LendingCard { LoanItemRow(item: item, showCountdown: true) }
                            }
                        }
                    }
                } else if store.isBound {
                    LendingCard {
                        if let error = store.accountError {
                            Label(error, systemImage: "exclamationmark.circle")
                        } else {
                            ProgressView("讀取借用資料中")
                        }
                    }
                } else {
                    LendingCard {
                        VStack(alignment: .leading, spacing: 8) {
                            Label("綁定後可查看借用額度與應還時間", systemImage: "person.crop.circle")
                                .font(.headline)
                            Button("前往帳號綁定", systemImage: "arrow.right", action: openAccount)
                                .buttonStyle(LendingActionStyle())
                        }
                    }
                }
            }
            .refreshable { await store.refresh() }
        }
    }

    private func dueFirst(_ lhs: LoanItem, _ rhs: LoanItem) -> Bool {
        (lhs.due ?? .distantFuture) < (rhs.due ?? .distantFuture)
    }
}

struct AccountView: View {
    let store: LendingStore
    @State private var confirmUnbind = false

    var body: some View {
        NavigationStack {
            LendingPage(title: "我的帳號") {
                LendingSection(title: "使用者卡") {
                    LendingCard {
                        VStack(alignment: .leading, spacing: 8) {
                            cardControls
                            if let error = store.accountError {
                                Label(error, systemImage: "exclamationmark.circle")
                                    .font(.subheadline)
                                    .foregroundStyle(.secondary)
                            }
                        }
                    }
                }
                if store.isBound {
                    LendingSection(title: "到期通知") {
                        LendingCard {
                            VStack(alignment: .leading, spacing: 8) {
                                if store.remindersAllowed {
                                    Label("已允許到期提醒", systemImage: "bell.badge")
                                        .font(.headline)
                                } else {
                                    Button("開啟到期通知", systemImage: "bell") {
                                        Task {
                                            if await store.enableReminders() == false,
                                               let url = URL(string: UIApplication.openNotificationSettingsURLString) {
                                                await UIApplication.shared.open(url)
                                            }
                                        }
                                    }
                                    .buttonStyle(LendingActionStyle())
                                }
                                #if RFID_REMOTE_PUSH
                                Text("借還箱同步後，會在到期前約一天推送提醒。")
                                    .foregroundStyle(.secondary)
                                #else
                                Text("同步後，會在到期前一天提醒。距到期不足一天時，會在同步後提醒。")
                                    .foregroundStyle(.secondary)
                                #endif
                            }
                        }
                    }
                }
                if let url = ConnectionDefaults.privacyPolicyURL {
                    LendingSection(title: "關於借物所") {
                        LendingCard {
                            Link(destination: url) {
                                Label("隱私政策", systemImage: "hand.raised")
                            }
                            .buttonStyle(LendingActionStyle())
                        }
                    }
                }
            }
            .refreshable { await store.refresh() }
            .confirmationDialog("取消綁定使用者卡？", isPresented: $confirmUnbind, titleVisibility: .visible) {
                Button("取消綁定", role: .destructive) { Task { await store.unbind() } }
                Button("保留綁定", role: .cancel) {}
            } message: {
                Text("這支 iPhone 會停止顯示你的借用物品及到期提醒。")
            }
        }
    }

    @ViewBuilder private var cardControls: some View {
        if store.isBound {
            Label(store.profile?.name ?? "已綁定使用者卡", systemImage: "person.crop.circle.badge.checkmark")
                .font(.headline)
            Button("取消綁定", role: .destructive) { confirmUnbind = true }
                .buttonStyle(LendingActionStyle())
                .foregroundStyle(.red)
                .disabled(store.isUnbinding)
        } else if store.pairing != nil {
            ProgressView(store.pairingReady ? "請在借還箱刷使用者卡" : "等待借還箱準備完成")
            Button("取消刷卡") { store.cancelPairing() }
                .buttonStyle(LendingActionStyle())
        } else {
            Button("綁定使用者卡", systemImage: "wave.3.right") { store.startPairing() }
                .buttonStyle(LendingActionStyle())
                .disabled(!store.hasAccess)
            Text("請到借還箱旁，等畫面顯示可刷卡後，再刷已登錄的使用者卡。")
                .foregroundStyle(.secondary)
        }
    }
}
