import Foundation
import Security

struct CardPairing {
    let id: String
    let proof: String

    init() throws {
        var bytes = [UInt8](repeating: 0, count: 32)
        let result = bytes.withUnsafeMutableBytes { buffer in
            guard let address = buffer.baseAddress else { return errSecParam }
            return SecRandomCopyBytes(kSecRandomDefault, buffer.count, address)
        }
        guard result == errSecSuccess else {
            throw ConnectionError.keychain
        }
        let alphabet = Array("0123456789abcdef")
        proof = String(bytes.flatMap { [alphabet[Int($0 >> 4)], alphabet[Int($0 & 15)]] })
        id = UUID().uuidString.lowercased().replacing("-", with: "")
    }
}
