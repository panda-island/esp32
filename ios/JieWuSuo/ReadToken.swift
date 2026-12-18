import Foundation
import Security

enum ReadToken {
    private static var query: [String: Any] {
        [
            kSecClass as String: kSecClassGenericPassword,
            kSecAttrService as String: "tw.pandaisland.jiewusuo.connection",
            kSecAttrAccount as String: "read-token"
        ]
    }

    static func load() throws -> String {
        var request = query
        request[kSecReturnData as String] = true
        request[kSecMatchLimit as String] = kSecMatchLimitOne
        var result: CFTypeRef?
        let status = SecItemCopyMatching(request as CFDictionary, &result)
        if status == errSecItemNotFound { throw ConnectionError.missingToken }
        guard status == errSecSuccess, let data = result as? Data,
              let token = String(data: data, encoding: .utf8) else { throw ConnectionError.keychain }
        return token
    }

    static func save(_ token: String) throws {
        let value = Data(token.utf8)
        var request = query
        request[kSecValueData as String] = value
        request[kSecAttrAccessible as String] = kSecAttrAccessibleWhenUnlockedThisDeviceOnly
        let status = SecItemAdd(request as CFDictionary, nil)
        if status == errSecDuplicateItem {
            let changes = [kSecValueData as String: value]
            guard SecItemUpdate(query as CFDictionary, changes as CFDictionary) == errSecSuccess else {
                throw ConnectionError.keychain
            }
        } else if status != errSecSuccess {
            throw ConnectionError.keychain
        }
    }

    static func remove() throws {
        let status = SecItemDelete(query as CFDictionary)
        guard status == errSecSuccess || status == errSecItemNotFound else {
            throw ConnectionError.keychain
        }
    }
}
