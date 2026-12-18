import Foundation
import Observation

@MainActor
@Observable
final class LendingStore {
    private(set) var connection: ServerConnection?
    private(set) var snapshot: Snapshot?
    private(set) var errorMessage: String?
    private(set) var isRefreshing = false

    private let client = SnapshotClient()
    private let defaultsKey = "server-connection"
    private let automaticConnectionKey = "did-choose-connection"
    private var refreshID = UUID()

    init() {
        if let data = UserDefaults.standard.data(forKey: defaultsKey) {
            connection = try? JSONDecoder().decode(ServerConnection.self, from: data)
        }
    }

    var displaySnapshot: Snapshot? { connection == nil ? .demo : snapshot }

    func connectToPersonalDefaultIfNeeded() {
        guard connection == nil, !UserDefaults.standard.bool(forKey: automaticConnectionKey),
              let key = ConnectionDefaults.bundledReadToken() else { return }
        do {
            try configure(address: ConnectionDefaults.address, deviceID: ConnectionDefaults.deviceID, token: key)
        } catch {
            errorMessage = error.localizedDescription
        }
    }

    func configure(address: String, deviceID: String, token: String) throws {
        let next = try ServerConnection(address: address, deviceID: deviceID)
        let key = token.trimmingCharacters(in: .whitespacesAndNewlines)
        guard key.wholeMatch(of: /[A-Za-z0-9_-]{24,256}/) != nil else {
            if key.isEmpty { throw ConnectionError.missingToken }
            throw ConnectionError.rejected
        }
        let data = try JSONEncoder().encode(next)
        try ReadToken.save(key)
        UserDefaults.standard.set(data, forKey: defaultsKey)
        UserDefaults.standard.set(true, forKey: automaticConnectionKey)
        if next != connection {
            snapshot = nil
        }
        refreshID = UUID()
        isRefreshing = false
        errorMessage = nil
        connection = next
    }

    func disconnect() throws {
        try ReadToken.remove()
        UserDefaults.standard.set(true, forKey: automaticConnectionKey)
        UserDefaults.standard.removeObject(forKey: defaultsKey)
        refreshID = UUID()
        isRefreshing = false
        snapshot = nil
        connection = nil
        errorMessage = nil
    }

    func refresh() async {
        guard let connection, !isRefreshing, !Task.isCancelled else { return }
        let id = UUID()
        refreshID = id
        isRefreshing = true
        defer {
            if refreshID == id { isRefreshing = false }
        }
        do {
            let result = try await client.fetch(connection, token: ReadToken.load())
            guard refreshID == id, !Task.isCancelled else { return }
            snapshot = result
            errorMessage = nil
        } catch {
            guard refreshID == id, !Task.isCancelled else { return }
            errorMessage = (error as? ConnectionError)?.errorDescription
                ?? "暫時無法讀取借還箱資料，請檢查網路和伺服器。"
        }
    }
}
