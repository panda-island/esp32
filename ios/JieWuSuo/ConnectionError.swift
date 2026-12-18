import Foundation

enum ConnectionError: LocalizedError {
    case invalidURL, invalidDevice, missingToken, keychain, rejected, noSnapshot, badResponse

    var errorDescription: String? {
        switch self {
        case .invalidURL: "請輸入有效的 HTTPS 伺服器網址。"
        case .invalidDevice: "裝置 ID 須為 1–40 個英數字、減號或底線。"
        case .missingToken: "請輸入 App 的讀取金鑰。"
        case .keychain: "無法存取鑰匙圈，請解鎖 iPhone 後再試。"
        case .rejected: "讀取金鑰或裝置 ID 不正確。"
        case .noSnapshot: "伺服器還沒收到這個借還箱的資料。"
        case .badResponse: "伺服器回應異常，請稍後再試。"
        }
    }
}
