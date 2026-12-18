import Foundation

struct LoanProfile: Decodable {
    let name: String
    let items: [LoanItem]
    let quota: Int?

    var remainingQuota: Int? { quota.map { max(0, $0 - items.count) } }
}
