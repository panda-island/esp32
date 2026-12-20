import Foundation

struct LoanItem: Decodable, Identifiable {
    let id: String
    let name: String
    let category: String
    let borrower: String?
    let due: Date?

    let borrowed: Bool?
    let overdue: Bool?

    init(id: String, name: String, category: String, borrower: String?, due: Date?,
         borrowed: Bool? = nil, overdue: Bool? = nil) {
        self.id = id
        self.name = name
        self.category = category
        self.borrower = borrower
        self.due = due
        self.borrowed = borrowed
        self.overdue = overdue
    }

    var isBorrowed: Bool { borrowed ?? (borrower != nil) }
    var isOverdue: Bool { isBorrowed && (overdue ?? (due.map { $0 < .now } ?? false)) }
}
