import SwiftUI
import UIKit

struct MyLoansView: View {
    let store: LendingStore
    let openAccount: () -> Void

    var body: some View {
        NavigationStack {
            LendingPage(title: "我的借用") {
                if let profile = store.profile {
                    if store.profileIsStale {
                        LendingCard { Label("更新失敗，以下為上次同步的資料", systemImage: "wifi.exclamationmark") }
                    }
                    LendingSection(title: "借用額度") {
                        LendingCard {
                            VStack(alignment: .leading, spacing: 8) {
                                Label(profile.name, systemImage: "person.crop.circle")
                                    .font(.subheadline.weight(.semibold))
                                    .foregroundStyle(.secondary)
                                if let remaining = profile.remainingQuota, let quota = profile.quota {
                                    Text("剩餘可借")
                                        .font(.subheadline)
                                        .foregroundStyle(.secondary)
                                    HStack(alignment: .firstTextBaseline, spacing: 6) {
                                        Text(remaining.formatted())
                                            .font(.largeTitle.bold())
                                            .monospacedDigit()
                                            .foregroundStyle(.tint)
                                        Text("/ \(quota) 件").font(.headline)
                                    }
                                    .accessibilityElement(children: .ignore)
                                    .accessibilityLabel("剩餘 \(remaining) 件，總額度 \(quota) 件")
                                    ProgressView(value: Double(remaining), total: Double(max(1, quota)))
                                        .accessibilityHidden(true)
                                    Text("已借 \(profile.items.count) 件")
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
    @State private var confirmDeletion = false
    @State private var showRegistration = false
    @State private var registrationName = ""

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
                    LendingSection(title: "通知") {
                        LendingCard {
                            VStack(alignment: .leading, spacing: 8) {
                                if store.remindersAllowed {
                                    Label("已允許通知", systemImage: "bell.badge")
                                        .font(.headline)
                                } else {
                                    Button("開啟通知", systemImage: "bell") {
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
                                Text(store.remindersAllowed && !store.pushRegistered
                                     ? "正在等候通知服務註冊，App 會自動重試。"
                                     : "借出或歸還成功後會收到通知，物品到期前約一天也會提醒。")
                                    .foregroundStyle(.secondary)
                                #else
                                Text("同步後，會在到期前一天提醒。距到期不足一天時，會在同步後提醒。")
                                    .foregroundStyle(.secondary)
                                #endif
                            }
                        }
                    }
                }
                if let localURL = URL(string: "http://192.168.4.1/") {
                    LendingSection(title: "借還箱設定") {
                        LendingCard {
                            VStack(alignment: .leading, spacing: 8) {
                                Text("連上 RFID-Lending 熱點，即可開啟本機操作及管理網頁。")
                                    .font(.subheadline)
                                    .foregroundStyle(.secondary)
                                Link(destination: localURL) {
                                    Label("開啟借還箱網頁", systemImage: "safari")
                                }
                                .buttonStyle(LendingActionStyle())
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
            .sheet(isPresented: $showRegistration) { registrationForm }
            .confirmationDialog("刪除使用者卡？", isPresented: $confirmDeletion, titleVisibility: .visible) {
                Button("刪除使用者卡", role: .destructive) { Task { await store.deleteCard() } }
            } message: {
                Text("借還箱收到申請後會停用這張卡，並取消所有手機綁定。有未歸還物品時須先歸還。已完成的借還紀錄會依隱私政策保留。")
            }
            .confirmationDialog("取消綁定使用者卡？", isPresented: $confirmUnbind, titleVisibility: .visible) {
                Button("取消綁定", role: .destructive) { Task { await store.unbind() } }
                Button("保留綁定", role: .cancel) {}
            } message: {
                Text("這支 iPhone 會停止顯示你的借用物品，並停止接收通知。")
            }
        }
    }

    @ViewBuilder private var cardControls: some View {
        if store.isBound {
            Label(store.profile?.name ?? "已綁定使用者卡", systemImage: "person.crop.circle.badge.checkmark")
                .font(.headline)
            if store.deletionPending {
                Label("等候借還箱刪除使用者卡", systemImage: "clock")
            } else {
                Button("刪除使用者卡", role: .destructive) { confirmDeletion = true }
                    .buttonStyle(LendingActionStyle())
                    .disabled(store.isDeletingCard)
            }
            Button("取消綁定", role: .destructive) { confirmUnbind = true }
                .buttonStyle(LendingActionStyle())
                .foregroundStyle(.red)
                .disabled(store.isUnbinding)
        } else if store.pairing != nil {
            ProgressView(pairingMessage)
            Button("取消刷卡") { store.cancelPairing() }
                .buttonStyle(LendingActionStyle())
        } else {
            Button("綁定使用者卡", systemImage: "wave.3.right") { store.startPairing() }
                .buttonStyle(LendingActionStyle())
                .disabled(!store.hasAccess)
            Text("請到借還箱旁，等畫面顯示可刷卡後，再刷已登錄的使用者卡。")
                .foregroundStyle(.secondary)
            Divider()
            Button("註冊並綁定卡片", systemImage: "person.badge.plus") {
                registrationName = ""
                showRegistration = true
            }
            .buttonStyle(LendingActionStyle())
            .disabled(!store.hasAccess)
        }
    }

    private var pairingMessage: String {
        if store.registrationSyncing { return "卡片已讀取，正在同步綁定" }
        if !store.pairingReady { return "等待借還箱準備完成" }
        return store.isRegisteringCard ? "請在借還箱刷未登錄的卡" : "請在借還箱刷使用者卡"
    }

    private var registrationForm: some View {
        let name = registrationName.trimmingCharacters(in: .whitespacesAndNewlines)
        let valid = (1...48).contains(name.utf8.count) && !name.utf8.contains(where: { $0 < 32 })
        return NavigationStack {
            Form {
                Section("顯示名稱") {
                    TextField("輸入顯示名稱", text: $registrationName)
                        .autocorrectionDisabled()
                    if !name.isEmpty && !valid {
                        Text("名稱太長或含有不支援的字元。").foregroundStyle(.red)
                    }
                }
                Section {
                    Button("開始註冊") {
                        store.startPairing(registrationName: name)
                        showRegistration = false
                    }
                    .disabled(!valid)
                } footer: {
                    Text("等 App 提示後，請在借還箱感應一張未登錄的卡片。")
                }
            }
            .navigationTitle("註冊使用者卡")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) {
                    Button("取消") { showRegistration = false }
                }
            }
        }
    }
}
