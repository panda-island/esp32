import Foundation
import UserNotifications

@MainActor
final class LoanReminders: NSObject, UNUserNotificationCenterDelegate {
    private let center = UNUserNotificationCenter.current()
    private let prefix = "loan-due-"
    private let scheduledKey = "scheduled-loan-reminders"
    private var revision = 0

    override init() {
        super.init()
        center.delegate = self
    }

    nonisolated func userNotificationCenter(
        _ center: UNUserNotificationCenter,
        willPresent notification: UNNotification
    ) async -> UNNotificationPresentationOptions {
        [.banner, .sound, .list]
    }

    func requestPermission() async throws -> Bool {
        try await center.requestAuthorization(options: [.alert, .sound])
    }

    func requestOnFirstLaunch() async throws {
        if await center.notificationSettings().authorizationStatus == .notDetermined {
            _ = try await requestPermission()
        }
    }

    func isAllowed() async -> Bool {
        let status = await center.notificationSettings().authorizationStatus
        return status == .authorized || status == .provisional || status == .ephemeral
    }

    func cancel() {
        cancelScheduled()
        center.removeAllDeliveredNotifications()
    }

    func cancelScheduled() {
        revision += 1
        UserDefaults.standard.removeObject(forKey: scheduledKey)
        center.removeAllPendingNotificationRequests()
    }

    func update(for items: [LoanItem]) async throws {
        revision += 1
        let currentRevision = revision
        guard await isAllowed() else { return }
        let pending = await center.pendingNotificationRequests()
        guard revision == currentRevision else { return }
        let now = Date.now
        let reminders = Dictionary(uniqueKeysWithValues: items.flatMap { item -> [(String, (item: LoanItem, minutes: Int))] in
            guard let due = item.due, due > now else { return [] }
            return [10, 5, 3].map { minutes in
                ("\(prefix)\(item.id)-\(Int(due.timeIntervalSince1970))-\(minutes)", (item, minutes))
            }
        })
        let pendingIDs = Set(pending.map(\.identifier))
        var scheduled = Set(UserDefaults.standard.stringArray(forKey: scheduledKey) ?? []).union(pendingIDs)
        scheduled = scheduled.intersection(reminders.keys)
        UserDefaults.standard.set(Array(scheduled), forKey: scheduledKey)
        let cancelled = pendingIDs.filter { $0.hasPrefix(prefix) && reminders[$0] == nil }
        center.removePendingNotificationRequests(withIdentifiers: Array(cancelled))
        for (id, reminder) in reminders where !scheduled.contains(id) {
            guard revision == currentRevision, let due = reminder.item.due else { return }
            let wait = due.timeIntervalSinceNow - TimeInterval(reminder.minutes * 60)
            guard wait > 0 else { continue }
            let content = UNMutableNotificationContent()
            content.title = "借用物品即將到期"
            content.body = "「\(reminder.item.name)」約 \(reminder.minutes) 分鐘後到期，請記得歸還。"
            content.sound = .default
            let trigger = UNTimeIntervalNotificationTrigger(timeInterval: wait, repeats: false)
            try await center.add(UNNotificationRequest(identifier: id, content: content, trigger: trigger))
            guard revision == currentRevision else { return }
            scheduled.insert(id)
            UserDefaults.standard.set(Array(scheduled), forKey: scheduledKey)
        }
    }
}
