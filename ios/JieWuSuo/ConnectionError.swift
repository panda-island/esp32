import Foundation

enum ConnectionError: LocalizedError {
    case invalidURL, invalidDevice, missingToken, keychain, rejected, noSnapshot, badResponse
    case pairingBusy, pairingExpired, cardRemoved
    case operationBusy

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
        case .cardRemoved: "這張使用者卡已失效，請重新綁定。"
        case .operationBusy: "借還箱忙碌或已離線，請稍後再試。"
        }
    }
}
