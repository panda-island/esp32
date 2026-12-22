import SwiftUI

struct OperationStatusCard: View {
    let state: BoxOperation?
    let unavailable: Bool
    let loaded: Bool
    let bound: Bool
    @Environment(\.accessibilityReduceMotion) private var reduceMotion

    var body: some View {
        TimelineView(.periodic(from: .now, by: 1)) { timeline in
            let now = timeline.date
            let session = seconds(until: state?.sessionUntil, now: now)
            let door = seconds(until: state?.doorUntil, now: now)
            let urgent = state?.online == true && state?.doorUntil != nil && door <= 5
            let prompt = prompt(session: session, urgent: urgent)
            LendingCard {
                VStack(alignment: .leading, spacing: 10) {
                    HStack(spacing: 10) {
                        LendingIcon(symbol: prompt.icon, tint: prompt.warning ? .orange : LendingPalette.accent)
                        Text(prompt.title)
                            .font(.title3.bold())
                            .contentTransition(.opacity)
                    }
                    if let state, state.online {
                        ViewThatFits(in: .horizontal) {
                            HStack(spacing: 12) { timers(state: state, session: session, door: door) }
                                .fixedSize(horizontal: true, vertical: false)
                            VStack(alignment: .leading, spacing: 8) { timers(state: state, session: session, door: door) }
                        }
                    }
                }
                .animation(.easeInOut(duration: 0.2), value: prompt.title)
            }
        }
    }

    @ViewBuilder private func timers(state: BoxOperation, session: Int, door: Int) -> some View {
        if session > 0 && state.waitingForDoor != true {
            timer("刷卡", seconds: session, symbol: "wave.3.right", warning: session <= 3)
        }
        if state.doorUntil != nil {
            timer("關門", seconds: door, symbol: "door.left.hand.open", warning: door <= 5)
        }
    }

    private func timer(_ title: String, seconds: Int, symbol: String, warning: Bool) -> some View {
        Label {
            Text("\(title) \(seconds) 秒")
                .monospacedDigit()
                .contentTransition(reduceMotion ? .opacity : .numericText(countsDown: true))
                .animation(reduceMotion ? nil : .easeOut(duration: 0.18), value: seconds)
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

    private func seconds(until date: Date?, now: Date) -> Int {
        date.map { max(0, Int(ceil($0.timeIntervalSince(now)))) } ?? 0
    }

    private func prompt(session: Int, urgent: Bool) -> (title: String, icon: String, warning: Bool) {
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
             "UNKNOWN_CARD", "UNKNOWN_ITEM":
            return (state.guidance, "exclamationmark.circle.fill", true)
        default: break
        }
        if urgent { return ("請關門", "exclamationmark.triangle.fill", true) }
        if state.waitingForDoor == true && session > 0 { return ("請開門", "door.left.hand.open", false) }
        if session > 0 { return ("請刷物品卡", "wave.3.right", false) }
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
