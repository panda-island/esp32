#if APP_STORE_SCREENSHOTS && targetEnvironment(simulator)
import Foundation

extension LendingStore {
    func loadScreenshotData() {
        let now = Date.now
        let items = [
            LoanItem(id: "1", name: "無線耳機 A", category: "耳機", borrower: nil, due: nil),
            LoanItem(id: "2", name: "USB-C 轉接器", category: "配件", borrower: "示範使用者",
                     due: now.addingTimeInterval(5 * 3600 + 1200)),
            LoanItem(id: "3", name: "充電線 A", category: "線材", borrower: nil, due: nil),
            LoanItem(id: "4", name: "簡報遙控器", category: "簡報用品", borrower: "示範使用者",
                     due: now.addingTimeInterval(2 * 86400 + 12 * 3600))
        ]
        let events = [
            LoanEvent(id: 0, action: .borrowed, user: "示範使用者", item: "USB-C 轉接器", at: now),
            LoanEvent(id: 1, action: .returned, user: "示範使用者", item: "無線耳機 A", at: now.addingTimeInterval(-3000)),
            LoanEvent(id: 2, action: .borrowed, user: "示範使用者", item: "簡報遙控器", at: now.addingTimeInterval(-3600))
        ]
        loadScreenshotData(
            snapshot: Snapshot(syncedAt: now, items: items, events: events),
            profile: LoanProfile(name: "示範使用者", items: items.filter(\.isBorrowed), quota: 4),
            operation: BoxOperation(mode: .borrow, status: ScreenshotTab.waiting ? "IDENTIFIED" : "READY",
                                    online: true, sessionUntil: ScreenshotTab.waiting ? now.addingTimeInterval(30) : nil,
                                    commandID: nil, result: nil)
        )
    }
}

enum ScreenshotTab {
    static var waiting: Bool { ProcessInfo.processInfo.arguments.contains("--capture-04-Scan-Item") }

    static var initial: String {
        let args = ProcessInfo.processInfo.arguments
        if args.contains("--capture-02-My-Loans") { return "account" }
        if args.contains("--capture-03-History") { return "history" }
        return "inventory"
    }
}
#endif
