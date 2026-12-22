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
    private(set) var isEndingOperation = false
    private(set) var recentResult: LoanEvent?
    private(set) var confirmedModeChange: String?
    private(set) var closingDeadline: ContinuousClock.Instant?
    var isSendingOperation: Bool { requestedMode != nil || isEndingOperation }

    private let client = SnapshotClient()
    private let reminders = LoanReminders()
    @ObservationIgnored private var pairingTask: Task<Void, Never>?
    @ObservationIgnored private var requestingPermission = false
    @ObservationIgnored private var isReadingOperation = false
    @ObservationIgnored private var operationRequestID: String?
    @ObservationIgnored private var operationRequestDeadline: ContinuousClock.Instant?
    @ObservationIgnored private var operationSnapshotTask: Task<Void, Never>?
    @ObservationIgnored private var resultDismissal: Task<Void, Never>?
    @ObservationIgnored private var foregroundSince: Date?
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

    func setForeground(_ active: Bool) {
        foregroundSince = active ? .now : nil
        if !active {
            resultDismissal?.cancel()
            recentResult = nil
        }
    }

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
                try await Task.sleep(for: .seconds(1))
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
            if !isSendingOperation { await refreshOperation() }
            let followingRound = boxOperation?.online == true &&
                (boxOperation?.doorOpen == true || boxOperation?.sessionUntil != nil)
            do { try await Task.sleep(for: .seconds(followingRound ? 1 : 2)) } catch { return }
        }
    }

    func refreshOperation() async {
        guard let connection, hasAccess, !isReadingOperation, !Task.isCancelled else { return }
        isReadingOperation = true
        defer { isReadingOperation = false }
        do {
            let state: BoxOperation?
            if isBound, let proof = try? ReadToken.load(binding: true) {
                do {
                    state = try await client.operation(connection, token: proof)
                } catch ConnectionError.rejected {
                    state = try await client.operation(connection, token: ReadToken.load())
                }
            } else {
                state = try await client.operation(connection, token: ReadToken.load())
            }
            try Task.checkCancellation()
            let previous = boxOperation
            boxOperation = state
            if let state, state.online, state.doorOpen != false, let doorUntil = state.doorUntil {
                let candidate = ContinuousClock.now + .seconds(max(0, doorUntil.timeIntervalSince(state.serverTime ?? .now)))
                closingDeadline = previous?.doorUntil == nil ? candidate : min(closingDeadline ?? candidate, candidate)
            } else if let state, state.doorOpen == false || state.doorUntil == nil {
                closingDeadline = nil
            }
            operationLoaded = true
            operationUnavailable = false
            if let id = operationRequestID, state?.commandID == id, let result = state?.result {
                switch result {
                case .pending: break
                case .applied:
                    if requestedMode != nil { confirmedModeChange = id }
                    finishOperationRequest(message: nil)
                case .busy: finishOperationRequest(message: "借還箱狀態已變更，請確認畫面後再試。")
                case .expired: finishOperationRequest(message: "借還箱未在時限內確認，請稍後再試。")
                }
            }
            if let state {
                let hasNewSnapshot = state.snapshotRevision.map { $0 > (snapshot?.revision ?? 0) } ?? false
                let legacyTransaction = state.snapshotRevision == nil && state.online && state.status != previous?.status &&
                    (state.status == "BORROWED" || state.status == "RETURNED")
                if (hasNewSnapshot || legacyTransaction) && operationSnapshotTask == nil {
                    operationSnapshotTask = Task {
                        await refresh()
                        operationSnapshotTask = nil
                    }
                }
            }
        } catch {
            guard !Task.isCancelled else { return }
            boxOperation = nil
            operationUnavailable = true
        }
        if let deadline = operationRequestDeadline, ContinuousClock.now >= deadline {
            finishOperationRequest(message: "借還箱未在時限內確認，請稍後再試。")
        }
    }

    func selectMode(_ mode: BorrowMode) async {
        guard isBound, boxOperation?.canChooseMode == true, !isSendingOperation else { return }
        requestedMode = mode
        await sendOperation(parameters: ["mode": mode.rawValue])
    }

    func endOperation(_ session: String) async {
        guard isBound, boxOperation?.online == true, boxOperation?.cancellableSession == session,
              !isSendingOperation else { return }
        isEndingOperation = true
        await sendOperation(parameters: ["cancelSession": session])
    }

    private func sendOperation(parameters: [String: String]) async {
        let id = UUID().uuidString.replacingOccurrences(of: "-", with: "").lowercased()
        operationRequestID = id
        operationRequestDeadline = ContinuousClock.now + .seconds(30)
        operationError = nil
        do {
            guard let connection else { throw ConnectionError.badResponse }
            var body = parameters
            body["id"] = id
            try await client.command(connection, proof: ReadToken.load(binding: true), parameters: body)
            let fastUntil = ContinuousClock.now + .seconds(5)
            while operationRequestID == id {
                try Task.checkCancellation()
                await refreshOperation()
                guard operationRequestID == id else { return }
                try await Task.sleep(for: ContinuousClock.now < fastUntil ? .milliseconds(400) : .seconds(1))
            }
        } catch {
            guard operationRequestID == id else { return }
            finishOperationRequest(message: (error as? ConnectionError)?.errorDescription ?? "未能確認送出，請查看借還箱狀態。")
        }
    }

    private func finishOperationRequest(message: String?) {
        operationError = message
        requestedMode = nil
        isEndingOperation = false
        operationRequestID = nil
        operationRequestDeadline = nil
    }

    private func registerForPushIfAllowed() {
        #if RFID_REMOTE_PUSH
        if isBound && remindersAllowed { PushRegistration.register() }
        #endif
    }

    private func clearBinding() throws {
        try ReadToken.remove(binding: true)
        isBound = false
        resultDismissal?.cancel()
        recentResult = nil
        finishOperationRequest(message: nil)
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
            presentRecentResult(from: latest)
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

    private func presentRecentResult(from latest: LoanProfile?) {
        guard let foregroundSince,
              let event = latest?.events?.first, let eventID = event.eventID,
              let date = event.at, date >= foregroundSince.addingTimeInterval(-1),
              date.timeIntervalSinceNow > -15,
              !(profile?.events?.contains { $0.eventID == eventID } ?? false) else { return }
        recentResult = event
        resultDismissal?.cancel()
        resultDismissal = Task {
            try? await Task.sleep(for: .seconds(6))
            if !Task.isCancelled { recentResult = nil }
        }
    }
}
