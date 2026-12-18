import SwiftUI

struct SettingsView: View {
    let store: LendingStore
    @State private var address = ConnectionDefaults.address
    @State private var deviceID = ConnectionDefaults.deviceID
    @State private var token = ""
    @State private var settingsError: String?

    var body: some View {
        NavigationStack {
            Form {
                SyncStatusView(store: store)
                Section {
                    TextField("HTTPS 伺服器網址", text: $address)
                        .keyboardType(.URL)
                        .textInputAutocapitalization(.never)
                        .autocorrectionDisabled()
                    TextField("裝置 ID", text: $deviceID)
                        .keyboardType(.asciiCapable)
                        .textInputAutocapitalization(.never)
                        .autocorrectionDisabled()
                    SecureField("App 讀取金鑰", text: $token)
                        .textContentType(.password)
                        .textInputAutocapitalization(.never)
                        .autocorrectionDisabled()
                    Button("儲存並連線") { save() }
                        .disabled(address.isEmpty || deviceID.isEmpty || token.isEmpty)
                } header: {
                    Text("連接借還箱")
                } footer: {
                    Text("先在借還箱的設定熱點選擇 2.4 GHz Wi-Fi。之後 iPhone 可用行動網路或其他 Wi-Fi 查看資料。")
                }
                if let settingsError {
                    Label(settingsError, systemImage: "exclamationmark.circle")
                        .foregroundStyle(.orange)
                }
                if store.connection != nil {
                    Section {
                        Button("立即更新") {
                            Task { await store.refresh() }
                        }
                        .disabled(store.isRefreshing)
                        Button("中斷連線並顯示示範資料", role: .destructive) { disconnect() }
                    }
                }
            }
            .navigationTitle("設定")
            .onAppear {
                if let connection = store.connection {
                    address = connection.baseURL.absoluteString
                    deviceID = connection.deviceID
                }
            }
        }
    }

    private func save() {
        do {
            try store.configure(address: address, deviceID: deviceID, token: token)
            token = ""
            settingsError = nil
            Task { await store.refresh() }
        } catch {
            settingsError = error.localizedDescription
        }
    }

    private func disconnect() {
        do {
            try store.disconnect()
            address = ConnectionDefaults.address
            deviceID = ConnectionDefaults.deviceID
            token = ""
            settingsError = nil
        } catch {
            settingsError = error.localizedDescription
        }
    }
}
