import SwiftUI
import UIKit

struct AccountView: View {
    let store: LendingStore
    @State private var confirmUnbind = false

    var body: some View {
        NavigationStack {
            List {
                Section("使用者卡") {
                    if store.isBound {
                        Label(store.profile?.name ?? "已綁定使用者卡", systemImage: "person.crop.circle.badge.checkmark")
                        if let profile = store.profile {
                            if let remaining = profile.remainingQuota, let quota = profile.quota {
                                LabeledContent("剩餘借用額度", value: "\(remaining) / \(quota) 件")
                            } else {
                                LabeledContent("剩餘借用額度", value: "等待借還箱同步")
                            }
                        }
                        Button("取消綁定", role: .destructive) { confirmUnbind = true }
                            .disabled(store.isUnbinding)
                    } else if store.pairing != nil {
                        ProgressView(store.pairingReady ? "請在借還箱刷使用者卡" : "等待借還箱準備完成")
                        Button("取消刷卡") { store.cancelPairing() }
                    } else {
                        Button("綁定使用者卡", systemImage: "wave.3.right") { store.startPairing() }
                            .disabled(!store.hasAccess)
                        Text("請到借還箱旁，等畫面顯示可刷卡後，再刷已登錄的使用者卡。")
                            .foregroundStyle(.secondary)
                    }
                    if let error = store.accountError {
                        Label(error, systemImage: "exclamationmark.circle").foregroundStyle(.orange)
                    }
                }
                if store.isBound {
                    Section("到期通知") {
                        if store.remindersAllowed {
                            Label("已允許到期提醒", systemImage: "bell.badge")
                        } else {
                            Button("開啟到期通知", systemImage: "bell") {
                                Task {
                                    if await store.enableReminders() == false,
                                       let url = URL(string: UIApplication.openNotificationSettingsURLString) {
                                        await UIApplication.shared.open(url)
                                    }
                                }
                            }
                        }
                        #if RFID_REMOTE_PUSH
                        Text("借還箱同步後，伺服器會在到期前約一天推送提醒。")
                            .foregroundStyle(.secondary)
                        #else
                        Text("同步借用資料後，會在到期前一天提醒；距到期不足一天時，會在同步後提醒。")
                            .foregroundStyle(.secondary)
                        #endif
                    }
                    Section("我的物品") {
                        if let profile = store.profile {
                            if profile.items.isEmpty { Text("目前沒有借用中的物品").foregroundStyle(.secondary) }
                            ForEach(profile.items) { LoanItemRow(item: $0, showCountdown: true) }
                        } else {
                            ProgressView("讀取借用資料中")
                        }
                    }
                }
                if let url = ConnectionDefaults.privacyPolicyURL {
                    Section("關於借物所") {
                        Link(destination: url) {
                            Label("隱私政策", systemImage: "hand.raised")
                        }
                    }
                }
            }
            .navigationTitle("我的借用")
            .refreshable { await store.refresh() }
            .confirmationDialog("取消綁定使用者卡？", isPresented: $confirmUnbind, titleVisibility: .visible) {
                Button("取消綁定", role: .destructive) { Task { await store.unbind() } }
                Button("保留綁定", role: .cancel) {}
            } message: {
                Text("這支 iPhone 會停止顯示你的借用物品及到期提醒。")
            }
        }
    }
}
