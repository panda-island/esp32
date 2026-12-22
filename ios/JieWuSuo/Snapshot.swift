import Foundation

struct Snapshot: Decodable {
    let syncedAt: Date
    let revision: Int64?
    let items: [LoanItem]
    let events: [LoanEvent]

    static let demo = Self(
        syncedAt: .now,
        revision: nil,
        items: [
            LoanItem(id: "1", name: "無線耳機 A", category: "耳機", borrower: nil, due: nil),
            LoanItem(id: "2", name: "USB-C 轉接器", category: "配件", borrower: "示範使用者",
                     due: .now.addingTimeInterval(86_400)),
            LoanItem(id: "3", name: "充電線 A", category: "線材", borrower: nil, due: nil)
        ],
        events: [
            LoanEvent(id: 0, action: .borrowed, user: "示範使用者", item: "USB-C 轉接器", at: .now),
            LoanEvent(id: 1, action: .returned, user: "示範使用者", item: "無線耳機 A",
                      at: .now.addingTimeInterval(-3_600))
        ]
    )
}
