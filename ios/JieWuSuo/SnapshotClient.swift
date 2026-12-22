import Foundation

final class SnapshotClient: NSObject, URLSessionTaskDelegate {
    func urlSession(_ session: URLSession, task: URLSessionTask,
                    willPerformHTTPRedirection response: HTTPURLResponse,
                    newRequest request: URLRequest,
                    completionHandler: @escaping @Sendable (URLRequest?) -> Void) {
        completionHandler(nil)
    }

    func fetch(_ connection: ServerConnection, token: String) async throws -> Snapshot {
        let (data, status) = try await send(connection.snapshotURL, token: token)
        switch status {
        case 200: return try decode(Snapshot.self, from: data)
        case 401: throw ConnectionError.rejected
        case 404: throw ConnectionError.noSnapshot
        default: throw ConnectionError.badResponse
        }
    }

    func pair(_ connection: ServerConnection, token: String, attempt: CardPairing,
              method: String, registrationName: String? = nil) async throws -> PairingStatus? {
        let body = try registrationName.map { try JSONEncoder().encode(["name": $0]) }
        let (data, status) = try await send(connection.endpoint("pairing"), token: token, method: method,
                                            attempt: attempt, body: body)
        switch status {
        case 200, 202: return try decode(PairingStatus.self, from: data)
        case 201, 204: return nil
        case 400:
            let code = try? JSONDecoder().decode([String: String].self, from: data)["error"]
            throw code == "invalid_registration_name" ? ConnectionError.invalidRegistrationName : .pairingRequestRejected
        case 401: throw ConnectionError.rejected
        case 409:
            let code = try? JSONDecoder().decode([String: String].self, from: data)["error"]
            throw code == "registration_reader_busy" ? ConnectionError.registrationReaderBusy : .pairingBusy
        case 410: throw ConnectionError.pairingExpired
        case 412: throw ConnectionError.registrationFirmwareRequired
        case 422:
            let code = try? JSONDecoder().decode([String: String].self, from: data)["error"]
            switch code {
            case "already_registered": throw ConnectionError.alreadyRegistered
            case "item_card": throw ConnectionError.itemCard
            case "capacity": throw ConnectionError.registrationCapacity
            default: throw ConnectionError.registrationSaveFailed
            }
        case 503:
            let code = try? JSONDecoder().decode([String: String].self, from: data)["error"]
            throw code == "registration_reader_unavailable" ? ConnectionError.registrationReaderUnavailable : .pairingServiceUnavailable
        default: throw ConnectionError.badResponse
        }
    }

    func profile(_ connection: ServerConnection, proof: String, method: String = "GET") async throws -> LoanProfile? {
        let (data, status) = try await send(connection.endpoint("profile"), token: proof, method: method)
        switch status {
        case 200: return try decode(LoanProfile.self, from: data)
        case 204: return nil
        case 401: throw ConnectionError.cardRemoved
        case 404: throw ConnectionError.noSnapshot
        default: throw ConnectionError.badResponse
        }
    }

    func deleteCard(_ connection: ServerConnection, proof: String) async throws {
        let (_, status) = try await send(connection.endpoint("profile").appending(component: "card"), token: proof, method: "DELETE")
        switch status {
        case 202: return
        case 401: throw ConnectionError.cardRemoved
        case 409: throw ConnectionError.deletionHasLoans
        case 412: throw ConnectionError.deletionFirmwareRequired
        default: throw ConnectionError.badResponse
        }
    }

    func operation(_ connection: ServerConnection, token: String) async throws -> BoxOperation? {
        let (data, status) = try await send(connection.endpoint("operation"), token: token, timeout: 4)
        switch status {
        case 200: return try decode(BoxOperation.self, from: data)
        case 404: return nil
        case 401: throw ConnectionError.rejected
        default: throw ConnectionError.badResponse
        }
    }

    func command(_ connection: ServerConnection, proof: String, parameters: [String: String]) async throws {
        let body = try JSONEncoder().encode(parameters)
        let (_, status) = try await send(connection.endpoint("operation"), token: proof, method: "PUT", body: body)
        switch status {
        case 202: return
        case 401: throw ConnectionError.cardRemoved
        case 409: throw ConnectionError.operationBusy
        default: throw ConnectionError.badResponse
        }
    }

    #if RFID_REMOTE_PUSH
    func registerPush(_ connection: ServerConnection, proof: String, deviceToken: String) async throws {
        let body = try JSONEncoder().encode(["token": deviceToken])
        let (_, status) = try await send(connection.endpoint("push"), token: proof, method: "PUT", body: body)
        guard status == 204 else { throw ConnectionError.badResponse }
    }
    #endif

    private func decode<T: Decodable>(_ type: T.Type, from data: Data) throws -> T {
        let decoder = JSONDecoder()
        decoder.dateDecodingStrategy = .secondsSince1970
        return try decoder.decode(type, from: data)
    }

    private func send(_ url: URL, token: String, method: String = "GET",
                      attempt: CardPairing? = nil, body: Data? = nil, timeout: TimeInterval = 10) async throws -> (Data, Int) {
        var request = URLRequest(url: url, cachePolicy: .reloadIgnoringLocalCacheData,
                                 timeoutInterval: timeout)
        request.httpMethod = method
        request.setValue("Bearer \(token)", forHTTPHeaderField: "Authorization")
        request.setValue("application/json", forHTTPHeaderField: "Accept")
        if let body {
            request.httpBody = body
            request.setValue("application/json", forHTTPHeaderField: "Content-Type")
        }
        if let attempt {
            request.setValue(attempt.id, forHTTPHeaderField: "X-Pairing-ID")
            request.setValue(attempt.proof, forHTTPHeaderField: "X-Pairing-Proof")
        }
        let (data, response) = try await URLSession.shared.data(for: request, delegate: self)
        guard let response = response as? HTTPURLResponse else { throw ConnectionError.badResponse }
        return (data, response.statusCode)
    }
}
