import Foundation
import Observation

@MainActor
@Observable
final class LendingStore {
    let connection = ConnectionDefaults.server
    private(set) var snapshot: Snapshot?
    private(set) var errorMessage: String?
    private(set) var isRefreshing = false
    private(set) var profile: LoanProfile?
    private(set) var isBound = false
    private(set) var pairing: CardPairing?
    private(set) var pairingReady = false
    private(set) var isUnbinding = false
    private(set) var accountError: String?
    private(set) var remindersAllowed = false
    private(set) var hasAccess = false

    private let client = SnapshotClient()
    private let reminders = LoanReminders()
    @ObservationIgnored private var pairingTask: Task<Void, Never>?
    #if RFID_REMOTE_PUSH
    private var uploadedPushToken: String?
    #endif

    var displaySnapshot: Snapshot? { hasAccess ? snapshot : .demo }

    func activate() async {
        if let token = ConnectionDefaults.bundledReadToken() {
            try? ReadToken.save(token)
        } else if let data = UserDefaults.standard.data(forKey: "server-connection"),
                  let previous = try? JSONDecoder().decode(ServerConnection.self, from: data),
                  previous != connection {
            try? ReadToken.remove()
        }
        UserDefaults.standard.removeObject(forKey: "server-connection")
        hasAccess = (try? ReadToken.load()) != nil
        isBound = (try? ReadToken.load(binding: true)) != nil
        remindersAllowed = await reminders.isAllowed()
        registerForPushIfAllowed()
    }

    func refresh() async {
        guard let connection, hasAccess, !isRefreshing, !Task.isCancelled else { return }
        isRefreshing = true
        defer { isRefreshing = false }
        do {
            let result = try await client.fetch(connection, token: ReadToken.load())
            try Task.checkCancellation()
            snapshot = result
            errorMessage = nil
        } catch {
            if !Task.isCancelled {
                errorMessage = (error as? ConnectionError)?.errorDescription
                    ?? "暫時無法讀取借還箱資料，請檢查網路。"
            }
        }
        await refreshProfile()
    }

    func startPairing() {
        guard let connection, hasAccess, !isBound, pairing == nil else { return }
        do {
            let attempt = try CardPairing()
            pairing = attempt
            pairingReady = false
            accountError = nil
            pairingTask = Task { await waitForCard(connection, attempt: attempt) }
        } catch {
            accountError = error.localizedDescription
        }
    }

    private func waitForCard(_ connection: ServerConnection, attempt: CardPairing) async {
        do {
            let token = try ReadToken.load()
            _ = try await client.pair(connection, token: token, attempt: attempt, method: "POST")
            let timeout = ContinuousClock.now + .seconds(55)
            while ContinuousClock.now < timeout {
                try Task.checkCancellation()
                let status = try await client.pair(connection, token: token, attempt: attempt, method: "GET")
                try Task.checkCancellation()
                if let name = status?.name {
                    try ReadToken.save(attempt.proof, binding: true)
                    isBound = true
                    profile = LoanProfile(name: name, items: [])
                    pairing = nil
                    remindersAllowed = (try? await reminders.requestPermission()) ?? false
                    registerForPushIfAllowed()
                    await refreshProfile()
                    return
                }
                pairingReady = status?.ready == true
                try await Task.sleep(for: .seconds(2))
            }
            throw ConnectionError.pairingExpired
        } catch {
            if !Task.isCancelled && pairing?.id == attempt.id {
                accountError = (error as? ConnectionError)?.errorDescription ?? "連線中斷，請重新綁定。"
                pairing = nil
                pairingReady = false
                if let token = try? ReadToken.load() {
                    _ = try? await client.pair(connection, token: token, attempt: attempt, method: "DELETE")
                }
            }
        }
    }

    func cancelPairing() {
        guard let connection, let attempt = pairing else { return }
        pairingTask?.cancel()
        pairing = nil
        pairingReady = false
        Task {
            if let token = try? ReadToken.load() {
                _ = try? await client.pair(connection, token: token, attempt: attempt, method: "DELETE")
            }
        }
    }

    func unbind() async {
        guard let connection, isBound, !isUnbinding else { return }
        isUnbinding = true
        defer { isUnbinding = false }
        do {
            let proof = try ReadToken.load(binding: true)
            _ = try await client.profile(connection, proof: proof, method: "DELETE")
            try clearBinding()
        } catch {
            accountError = (error as? ConnectionError)?.errorDescription ?? "無法取消綁定，請確認網路後再試。"
        }
    }

    func enableReminders() async {
        remindersAllowed = (try? await reminders.requestPermission()) ?? false
        registerForPushIfAllowed()
        await refreshProfile()
    }

    private func registerForPushIfAllowed() {
        #if RFID_REMOTE_PUSH
        if isBound && remindersAllowed { PushRegistration.register() }
        #endif
    }

    private func clearBinding() throws {
        try ReadToken.remove(binding: true)
        isBound = false
        #if RFID_REMOTE_PUSH
        uploadedPushToken = nil
        #endif
        profile = nil
        accountError = nil
        reminders.cancel()
    }

    private func refreshProfile() async {
        guard let connection, isBound, !isUnbinding, !Task.isCancelled,
              let proof = try? ReadToken.load(binding: true) else { return }
        do {
            let latest = try await client.profile(connection, proof: proof)
            guard !Task.isCancelled, !isUnbinding, (try? ReadToken.load(binding: true)) == proof else { return }
            profile = latest
            accountError = nil
            #if RFID_REMOTE_PUSH
            if remindersAllowed, let token = PushRegistration.token, token != uploadedPushToken {
                try await client.registerPush(connection, proof: proof, deviceToken: token)
                guard (try? ReadToken.load(binding: true)) == proof else { return }
                uploadedPushToken = token
                reminders.cancel()
            }
            #else
            if let latest { try await reminders.update(for: latest.items) }
            #endif
        } catch {
            guard !Task.isCancelled, !isUnbinding, (try? ReadToken.load(binding: true)) == proof else { return }
            if case ConnectionError.cardRemoved = error {
                try? clearBinding()
            }
            accountError = (error as? ConnectionError)?.errorDescription ?? "暫時無法更新我的借用與到期提醒。"
        }
    }
}
