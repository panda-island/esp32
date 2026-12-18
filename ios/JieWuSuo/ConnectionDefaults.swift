import Foundation

enum ConnectionDefaults {
    static let address = "https://rfid-lending-api.mingray-chen0221.workers.dev"
    static let deviceID = "borrow-box-01"
    static let server = try? ServerConnection(address: address, deviceID: deviceID)
    static let privacyPolicyURL = server?.baseURL.appending(component: "privacy")

    static func bundledReadToken() -> String? {
        guard let url = Bundle.main.url(forResource: "PrivateConnection", withExtension: "plist"),
              let data = try? Data(contentsOf: url),
              let values = (try? PropertyListSerialization.propertyList(from: data, format: nil)) as? [String: String] else {
            return nil
        }
        return values["read_token"]
    }
}
