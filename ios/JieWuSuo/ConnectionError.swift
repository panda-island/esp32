import Foundation

enum ConnectionError: LocalizedError {
    case invalidURL, invalidDevice, missingToken, keychain, rejected, noSnapshot, badResponse
    case pairingBusy, pairingExpired, pairingRequestRejected, pairingServiceUnavailable, cardRemoved
    case operationBusy, deletionFirmwareRequired, registrationReaderBusy, deletionHasLoans
    case registrationFirmwareRequired, registrationReaderUnavailable, invalidRegistrationName
    case itemCard, alreadyRegistered, registrationCapacity, registrationSaveFailed

    var errorDescription: String? {
        switch self {
        case .invalidURL: "請輸入有效的 HTTPS 伺服器網址。"
        case .invalidDevice: "裝置 ID 須為 1–40 個英數字、減號或底線。"
        case .missingToken: "這個版本尚未配置借還箱，請安裝專用版本。"
        case .keychain: "無法存取鑰匙圈，請解鎖 iPhone 後再試。"
        case .rejected: "讀取金鑰或裝置 ID 不正確。"
        case .noSnapshot: "伺服器還沒收到這個借還箱的資料。"
        case .badResponse: "伺服器回應異常，請稍後再試。"
        case .pairingBusy: "借還箱正在處理另一個綁定，請稍後再試。"
        case .pairingExpired: "綁定時間已結束，請重新開始。"
        case .pairingRequestRejected: "綁定要求未被接受，請關閉 App 後重開再試。"
        case .pairingServiceUnavailable: "綁定服務暫時無法使用，請稍後再試。"
        case .cardRemoved: "這張使用者卡已失效，請重新綁定。"
        case .deletionFirmwareRequired: "借還箱需更新韌體，才能在 App 刪除使用者卡。"
        case .registrationReaderBusy: "借還箱正在使用，請等箱門關閉後再註冊。"
        case .deletionHasLoans: "請先歸還借用中的物品，再刪除使用者卡。"
        case .operationBusy: "借還箱忙碌或已離線，請稍後再試。"
        case .registrationFirmwareRequired: "借還箱需要更新韌體，才能在 App 註冊新卡。"
        case .registrationReaderUnavailable: "借還箱目前無法註冊，請確認 Wi-Fi 和讀卡器。"
        case .invalidRegistrationName: "請輸入 1 至 48 個 UTF-8 位元組的名稱。"
        case .itemCard: "這張是物品卡，請換一張未登錄的卡片。"
        case .alreadyRegistered: "這張已是使用者卡，請選「綁定使用者卡」。"
        case .registrationCapacity: "使用者卡已達上限，請聯絡管理員。"
        case .registrationSaveFailed: "借還箱無法儲存新卡，請稍後再試。"
        }
    }
}
