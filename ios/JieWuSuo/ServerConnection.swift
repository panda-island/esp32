import Foundation

struct ServerConnection: Codable, Equatable {
    let baseURL: URL
    let deviceID: String

    init(address: String, deviceID: String) throws {
        guard var url = URLComponents(string: address.trimmingCharacters(in: .whitespacesAndNewlines)),
              url.scheme?.lowercased() == "https", let host = url.host, !host.isEmpty,
              url.user == nil, url.password == nil, url.query == nil, url.fragment == nil else {
            throw ConnectionError.invalidURL
        }
        let id = deviceID.trimmingCharacters(in: .whitespacesAndNewlines)
        guard id.wholeMatch(of: /[A-Za-z0-9_-]{1,40}/) != nil else {
            throw ConnectionError.invalidDevice
        }
        url.scheme = "https"
        guard let baseURL = url.url else { throw ConnectionError.invalidURL }
        self.baseURL = baseURL
        self.deviceID = id
    }

    var snapshotURL: URL {
        endpoint("snapshot")
    }

    func endpoint(_ name: String) -> URL {
        baseURL.appending(path: "api/v1/devices").appending(component: deviceID).appending(component: name)
    }
}
