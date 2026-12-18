import SwiftUI

struct LoanItemRow: View {
    let item: LoanItem

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(item.name).font(.headline)
            Text(item.category).foregroundStyle(.secondary)
            if let borrower = item.borrower {
                Label(item.isOverdue ? "已逾期 · \(borrower)" : "借用中 · \(borrower)",
                      systemImage: item.isOverdue ? "exclamationmark.circle" : "person.crop.circle")
                    .foregroundStyle(item.isOverdue ? Color.red : Color.secondary)
                if let due = item.due {
                    Text("應還日 \(due.formatted(date: .abbreviated, time: .omitted))")
                        .foregroundStyle(.secondary)
                }
            } else {
                Label("可借用", systemImage: "checkmark.circle").foregroundStyle(.tint)
            }
        }
        .padding(.vertical, 4)
        .accessibilityElement(children: .combine)
    }
}
