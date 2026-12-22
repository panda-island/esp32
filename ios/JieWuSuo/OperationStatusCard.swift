import SwiftUI

struct OperationStatusCard: View {
    let state: BoxOperation?
    let unavailable: Bool
    let loaded: Bool
    let bound: Bool
    let closingDeadline: ContinuousClock.Instant?

    var body: some View {
        TimelineView(.periodic(from: .now, by: 0.2)) { _ in
            let door = closingSeconds
            let urgent = state?.online == true && state?.doorUntil != nil && door <= 5
            let prompt = prompt(urgent: urgent, door: door)
            LendingCard {
                VStack(alignment: .leading, spacing: 10) {
                    HStack(spacing: 10) {
                        LendingIcon(symbol: prompt.icon, tint: prompt.warning ? .orange : LendingPalette.accent)
                        Text(prompt.title)
                            .font(.title3.bold())
                            .contentTransition(.opacity)
                    }
                    if state?.online == true && state?.doorUntil != nil {
                        timer("關門", seconds: door, symbol: "door.left.hand.open", warning: urgent)
                    }
                }
                .animation(.easeInOut(duration: 0.2), value: prompt.title)
            }
        }
    }

    private func timer(_ title: String, seconds: Int, symbol: String, warning: Bool) -> some View {
        Label {
            Text("\(title) \(seconds) 秒")
                .monospacedDigit()
        } icon: {
            Image(systemName: symbol)
                .accessibilityHidden(true)
        }
        .font(.subheadline.weight(.semibold))
        .foregroundStyle(warning ? Color.primary : Color.secondary)
        .padding(.horizontal, 10)
        .padding(.vertical, 6)
        .background((warning ? Color.orange : LendingPalette.accent).opacity(0.14), in: Capsule())
    }

    private var closingSeconds: Int {
        guard let closingDeadline else { return 0 }
        let duration = ContinuousClock.now.duration(to: closingDeadline)
        return max(0, Int(duration.components.seconds) + (duration.components.attoseconds > 0 ? 1 : 0))
    }

    private func prompt(urgent: Bool, door: Int) -> (title: String, icon: String, warning: Bool) {
        if unavailable { return ("暫時無法更新箱子狀態", "wifi.exclamationmark", true) }
        guard let state else {
            return (loaded ? "等待借還箱上線" : "正在連線", "wifi", false)
        }
        if !state.online { return ("借還箱離線", "wifi.exclamationmark", true) }
        switch state.status {
        case "DOOR_ALARM": return ("箱門警報 · 請刷使用者卡", "exclamationmark.triangle.fill", true)
        case "DOOR_HELD_ALARM", "DOOR_CLOSE_WARNING", "DOOR_CLOSE_REQUIRED":
            return ("請關門", "exclamationmark.triangle.fill", true)
        case "LOCK_ERROR", "STORAGE_ERROR", "SAVE_FAILED", "READER_UNAVAILABLE",
             "QUOTA_REACHED", "WRONG_OWNER", "NOT_BORROWED", "UNAVAILABLE",
             "UNKNOWN_CARD", "UNKNOWN_ITEM", "NO_USER", "PAIRING_NEEDS_USER_CARD":
            return (state.guidance, "exclamationmark.circle.fill", true)
        default: break
        }
        if urgent { return ("請關門", "exclamationmark.triangle.fill", true) }
        if state.waitingForDoor == true { return ("請開門", "door.left.hand.open", false) }
        if state.sessionUntil != nil && (state.doorUntil == nil || door > 0) {
            return ("請刷物品卡", "wave.3.right", false)
        }
        if state.doorOpen == true { return ("請關門", "door.left.hand.open", false) }
        if !bound { return ("請先綁定使用者卡", "person.crop.circle", false) }
        switch state.status {
        case "DOOR_LOCKED": return ("本次操作已結束", "lock.fill", false)
        case "DOOR_NOT_OPENED": return ("門未開啟，請重新刷卡", "door.left.hand.closed", false)
        case "IDENTIFIED", "TIMEOUT": return ("已逾時，請重刷使用者卡", "clock", true)
        default: return ("請刷使用者卡", "wave.3.right", false)
        }
    }
}
