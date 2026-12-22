import Foundation

struct LoanEvent: Decodable, Identifiable {
    enum Action: String, Decodable {
        case borrowed = "BORROWED"
        case returned = "RETURNED"
    }

    let id: Int
    let action: Action
    let user: String
    let item: String
    let at: Date?
    var eventID: String? = nil
}
