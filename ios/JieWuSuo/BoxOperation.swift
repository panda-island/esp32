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
    let sessionUntil: Date?
    let commandID: String?
    let result: Result?

    var canChooseMode: Bool {
        online && status != "READER_UNAVAILABLE" && status != "STORAGE_ERROR" &&
            (sessionUntil ?? .distantPast) <= .now && result != .pending
    }

    var guidance: String {
        if !online { return "借還箱離線，請確認借還箱已連上 Wi-Fi。" }
        switch status {
        case "BORROWED": return "借出成功。下一筆請先刷使用者卡。"
        case "RETURNED": return "歸還成功。下一筆請先刷使用者卡。"
        case "TIMEOUT": return "刷物品卡時間已到，請重新刷使用者卡。"
        case "QUOTA_REACHED": return "已達借用上限。"
        case "WRONG_OWNER", "NOT_BORROWED": return "這張物品卡無法用於這筆歸還。"
        case "UNAVAILABLE": return "這個物品目前借用中。"
        case "UNKNOWN_CARD", "UNKNOWN_ITEM": return "這張卡尚未登錄，請確認卡片。"
        case "PAIRING_NEEDS_USER_CARD", "PAIRING_CARD_SENT": return "請依照「我的帳號」的提示完成綁定。"
        case "READER_UNAVAILABLE": return "借還箱目前讀不到感應器，請聯絡管理員。"
        case "LOCK_ERROR", "STORAGE_ERROR", "SAVE_FAILED": return "借還箱發生錯誤，請聯絡管理員。"
        case "IDENTIFIED": return "請到借還箱確認刷卡狀態。"
        default: return "請到借還箱刷使用者卡，再刷物品卡。"
        }
    }
}
