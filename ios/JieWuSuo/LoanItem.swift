import Foundation

struct LoanItem: Decodable, Identifiable {
    let id: String
    let name: String
    let category: String
    let borrower: String?
    let due: Date?

    var isBorrowed: Bool { borrower != nil }
    var isOverdue: Bool { isBorrowed && (due.map { $0 < .now } ?? false) }
}
