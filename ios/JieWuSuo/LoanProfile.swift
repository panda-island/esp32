import Foundation

struct LoanProfile: Decodable {
    let name: String
    let deletionPending: Bool?
    let items: [LoanItem]
    let quota: Int?
    let events: [LoanEvent]?

    init(name: String, items: [LoanItem], quota: Int?, events: [LoanEvent]?, deletionPending: Bool? = nil) {
        self.name = name
        self.items = items
        self.quota = quota
        self.events = events
        self.deletionPending = deletionPending
    }

    var remainingQuota: Int? { quota.map { max(0, $0 - items.count) } }
}
