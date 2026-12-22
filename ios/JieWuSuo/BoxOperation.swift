import Foundation

enum BorrowMode: String, CaseIterable, Identifiable, Decodable {
    case borrow, `return`

    var id: Self { self }
    var title: String { self == .borrow ? "借出模式" : "歸還模式" }
    var icon: String { self == .borrow ? "arrow.up.right.square" : "arrow.down.left.square" }
}
struct BoxOperation: Decodable {
    enum Result: String, Decodable {
        case pending, applied, busy, expired
    }

    let mode: BorrowMode
    let status: String
    let online: Bool
    let snapshotRevision: Int64?
    let sessionUntil: Date?
    let doorUntil: Date?
    let serverTime: Date?
    let doorOpen: Bool?
    let waitingForDoor: Bool?
    let cancellableSession: String?
    let commandID: String?
    let result: Result?

    var canChooseMode: Bool {
        online && doorUntil == nil && doorOpen != true && waitingForDoor != true &&
            !["READER_UNAVAILABLE", "STORAGE_ERROR", "DOOR_ALARM", "DOOR_HELD_ALARM", "DOOR_CLOSE_REQUIRED"].contains(status) &&
            (sessionUntil ?? .distantPast) <= .now && result != .pending
    }

    var guidance: String {
        if !online { return "借還箱離線，請確認借還箱已連上 Wi-Fi。" }
        switch status {
        case "DOOR_CLOSE_WARNING": return "請關門。"
        case "DOOR_HELD_ALARM": return "箱門開啟逾時，請關門解除警報。"
        case "DOOR_ALARM": return "箱門被強制開啟，請刷已登錄的使用者卡解除警報。"
        case "DOOR_CLOSE_REQUIRED": return "請先關門，再刷使用者卡。"
        case "DOOR_ALARM_CLEARED": return "警報已解除，請刷使用者卡。"
        case "DOOR_LOCKED": return "箱門已關閉，本次操作已結束。"
        case "DOOR_NOT_OPENED": return "箱門未開啟，本次操作已結束。請重新刷使用者卡。"
        case "CANCELLED": return doorOpen == true ? "本次操作已結束，請關門。" : "本次操作已結束，可重新刷使用者卡。"
        case "MODE_CHANGED": return "模式已切換，請刷使用者卡。"
        case "NO_USER": return "請先刷使用者卡，再刷物品卡。"
        case "BORROWED", "RETURNED":
            let success = status == "BORROWED" ? "借出成功" : "歸還成功"
            if (sessionUntil ?? .distantPast) > .now { return "\(success)，可繼續刷其他物品卡。" }
            return doorUntil == nil ? "\(success)。下一筆請先刷使用者卡。" : "\(success)，請關門。"
        case "TIMEOUT": return "刷物品卡時間已到，請重新刷使用者卡。"
        case "QUOTA_REACHED": return "已達借用上限。"
        case "WRONG_OWNER": return "歸還失敗。請刷原借用人的使用者卡。"
        case "NOT_BORROWED": return "歸還失敗。這個物品目前沒有借出。"
        case "UNAVAILABLE": return "借出失敗。這個物品已借出。"
        case "UNKNOWN_CARD": return "這張卡未登錄。"
        case "UNKNOWN_ITEM": return "找不到這張物品卡。"
        case "PAIRING_NEEDS_USER_CARD", "PAIRING_CARD_SENT": return "請依照「我的帳號」的提示完成綁定。"
        case "READER_UNAVAILABLE": return "借還箱目前讀不到感應器，請聯絡管理員。"
        case "LOCK_ERROR": return "門鎖未解鎖。請聯絡管理員。"
        case "STORAGE_ERROR": return "箱內儲存異常，暫停借還。"
        case "SAVE_FAILED": return "紀錄未儲存。請再刷一次物品卡。"
        case "IDENTIFIED": return "請到借還箱確認刷卡狀態。"
        default: return "請到借還箱刷使用者卡。要登記借還時，再刷物品卡。"
        }
    }
}
