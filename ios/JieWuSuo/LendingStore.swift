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
    private(set) var profileIsStale = false
    private(set) var isBound = false
    private(set) var pairing: CardPairing?
    private(set) var pairingReady = false
    private(set) var isRegisteringCard = false
    private(set) var registrationSyncing = false
    private(set) var isUnbinding = false
    private(set) var isDeletingCard = false
    private(set) var deletionPending = false
    private(set) var accountError: String?
    private(set) var remindersAllowed = false
    private(set) var hasAccess = false
    private(set) var boxOperation: BoxOperation?
    private(set) var operationLoaded = false
    private(set) var operationUnavailable = false
    private(set) var operationError: String?
    private(set) var requestedMode: BorrowMode?

    private let client = SnapshotClient()
    private let reminders = LoanReminders()
    @ObservationIgnored private var pairingTask: Task<Void, Never>?
    @ObservationIgnored private var requestingPermission = false
    @ObservationIgnored private var isReadingOperation = false
    @ObservationIgnored private var modeRequestID: String?
    @ObservationIgnored private var modeRequestDeadline: ContinuousClock.Instant?
    #if RFID_REMOTE_PUSH
    private var uploadedPushToken: String?
    var pushRegistered: Bool { uploadedPushToken != nil }
    @ObservationIgnored private var uploadingPushToken = false

    func uploadPushRegistration() async {
        guard let connection, isBound, remindersAllowed, !isUnbinding, !uploadingPushToken,
              let token = PushRegistration.token, token != uploadedPushToken,
              let proof = try? ReadToken.load(binding: true) else { return }
        uploadingPushToken = true
        defer { uploadingPushToken = false }
        do {
            try await client.registerPush(connection, proof: proof, deviceToken: token)
            guard (try? ReadToken.load(binding: true)) == proof else { return }
            uploadedPushToken = token
            reminders.cancelScheduled()
        } catch {
            // A later profile refresh will retry without blocking the user's loan data.
        }
    }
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
        if !requestingPermission {
            requestingPermission = true
            try? await reminders.requestOnFirstLaunch()
            requestingPermission = false
            remindersAllowed = await reminders.isAllowed()
        }
        if !remindersAllowed {
            #if RFID_REMOTE_PUSH
            uploadedPushToken = nil
            #endif
        }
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

    func startPairing(registrationName: String? = nil) {
        guard let connection, hasAccess, !isBound, pairing == nil else { return }
        do {
            let attempt = try CardPairing()
            pairing = attempt
            pairingReady = false
            isRegisteringCard = registrationName != nil
            registrationSyncing = false
            accountError = nil
            pairingTask = Task { await waitForCard(connection, attempt: attempt, registrationName: registrationName) }
        } catch {
            accountError = error.localizedDescription
        }
    }

    private func waitForCard(_ connection: ServerConnection, attempt: CardPairing, registrationName: String?) async {
        do {
            let token = try ReadToken.load()
            _ = try await client.pair(connection, token: token, attempt: attempt, method: "POST", registrationName: registrationName)
            let timeout = ContinuousClock.now + .seconds(55)
            while ContinuousClock.now < timeout {
                try Task.checkCancellation()
                let status = try await client.pair(connection, token: token, attempt: attempt, method: "GET")
                try Task.checkCancellation()
                if let name = status?.name {
                    try ReadToken.save(attempt.proof, binding: true)
                    isBound = true
                    profile = LoanProfile(name: name, items: [], quota: nil, events: nil)
                    pairing = nil
                    registrationSyncing = false
                    remindersAllowed = await reminders.isAllowed()
                    registerForPushIfAllowed()
                    await refreshProfile()
                    return
                }
                pairingReady = status?.ready == true
                registrationSyncing = status?.syncing == true
                try await Task.sleep(for: .seconds(2))
            }
            throw ConnectionError.pairingExpired
        } catch {
            if !Task.isCancelled && pairing?.id == attempt.id {
                accountError = (error as? ConnectionError)?.errorDescription ?? "連線中斷，請重新綁定。"
                pairing = nil
                pairingReady = false
                registrationSyncing = false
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
        registrationSyncing = false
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

    func deleteCard() async {
        guard let connection, isBound, !isUnbinding, !isDeletingCard else { return }
        isDeletingCard = true
        defer { isDeletingCard = false }
        do {
            try await client.deleteCard(connection, proof: ReadToken.load(binding: true))
            deletionPending = true
            accountError = nil
        } catch {
            accountError = (error as? ConnectionError)?.errorDescription ?? "暫時無法送出刪除申請。"
        }
    }

    func enableReminders() async -> Bool {
        remindersAllowed = (try? await reminders.requestPermission()) ?? false
        registerForPushIfAllowed()
        await refreshProfile()
        return remindersAllowed
    }

    func monitorOperation() async {
        while !Task.isCancelled {
            await refreshOperation()
            do { try await Task.sleep(for: .seconds(3)) } catch { return }
        }
    }

    func refreshOperation() async {
        guard let connection, hasAccess, !isReadingOperation, !Task.isCancelled else { return }
        isReadingOperation = true
        defer { isReadingOperation = false }
        do {
            let state = try await client.operation(connection, token: ReadToken.load())
            try Task.checkCancellation()
            boxOperation = state
            operationLoaded = true
            operationUnavailable = false
            if let id = modeRequestID, state?.commandID == id, let result = state?.result {
                switch result {
                case .pending: break
                case .applied: finishModeRequest(message: nil)
                case .busy: finishModeRequest(message: "借還箱正在刷卡或忙碌，請稍後再試。")
                case .expired: finishModeRequest(message: "借還箱未在時限內確認，請稍後再試。")
                }
            }
        } catch {
            guard !Task.isCancelled else { return }
            boxOperation = nil
            operationUnavailable = true
        }
        if let deadline = modeRequestDeadline, ContinuousClock.now >= deadline {
            finishModeRequest(message: "借還箱未在時限內確認，請稍後再試。")
        }
    }

    func selectMode(_ mode: BorrowMode) async {
        guard let connection, isBound, boxOperation?.canChooseMode == true, requestedMode == nil else { return }
        let id = UUID().uuidString.replacingOccurrences(of: "-", with: "").lowercased()
        requestedMode = mode
        modeRequestID = id
        modeRequestDeadline = ContinuousClock.now + .seconds(30)
        operationError = nil
        do {
            try await client.selectMode(connection, proof: ReadToken.load(binding: true), id: id, mode: mode)
            await refreshOperation()
        } catch {
            guard modeRequestID == id else { return }
            finishModeRequest(message: (error as? ConnectionError)?.errorDescription ?? "未能確認送出，請查看借還箱狀態。")
        }
    }

    private func finishModeRequest(message: String?) {
        operationError = message
        requestedMode = nil
        modeRequestID = nil
        modeRequestDeadline = nil
    }

    private func registerForPushIfAllowed() {
        #if RFID_REMOTE_PUSH
        if isBound && remindersAllowed { PushRegistration.register() }
        #endif
    }

    private func clearBinding() throws {
        try ReadToken.remove(binding: true)
        isBound = false
        finishModeRequest(message: nil)
        #if RFID_REMOTE_PUSH
        uploadedPushToken = nil
        #endif
        profile = nil
        profileIsStale = false
        deletionPending = false
        accountError = nil
        reminders.cancel()
    }

    private func refreshProfile() async {
        guard let connection, isBound, !isUnbinding, !Task.isCancelled,
              let proof = try? ReadToken.load(binding: true) else { return }
        #if RFID_REMOTE_PUSH
        async let registering: Void = uploadPushRegistration()
        #endif
        do {
            let latest = try await client.profile(connection, proof: proof)
            guard !Task.isCancelled, !isUnbinding, (try? ReadToken.load(binding: true)) == proof else { return }
            profile = latest
            deletionPending = latest?.deletionPending == true
            profileIsStale = false
            accountError = nil
            #if !RFID_REMOTE_PUSH
            if let latest { try await reminders.update(for: latest.items) }
            #endif
        } catch {
            guard !Task.isCancelled, !isUnbinding, (try? ReadToken.load(binding: true)) == proof else { return }
            profileIsStale = profile != nil
            if case ConnectionError.cardRemoved = error {
                try? clearBinding()
            }
            accountError = (error as? ConnectionError)?.errorDescription ?? "暫時無法更新我的借用與到期提醒。"
        }
        #if RFID_REMOTE_PUSH
        await registering
        #endif
    }
}
