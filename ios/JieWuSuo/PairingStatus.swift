import Foundation

struct PairingStatus: Decodable {
    let ready: Bool?
    let name: String?
    let syncing: Bool?
}
