import SwiftUI

struct LoanItemRow: View {
    let item: LoanItem
    var showCountdown = false
    var availabilityOnly = false

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(item.name).font(.headline)
            Text(item.category).foregroundStyle(.secondary)
            if item.isBorrowed, !showCountdown {
                Label(item.isOverdue ? "已逾期" : "借用中",
                      systemImage: item.isOverdue ? "exclamationmark.circle" : "person.crop.circle")
                    .foregroundStyle(item.isOverdue ? Color.red : Color.secondary)
            }
            if item.isBorrowed, !availabilityOnly {
                if let due = item.due {
                    if showCountdown {
                        TimelineView(.periodic(from: .now, by: 1)) { context in
                            let remaining = max(0, Int(ceil(due.timeIntervalSince(context.date))))
                            Label(countdown(remaining), systemImage: remaining > 0 ? "clock" : "exclamationmark.circle")
                                .font(.headline)
                                .monospacedDigit()
                                .foregroundStyle(remaining > 0 ? LendingPalette.accent : Color.primary)
                        }
                    }
                    Text("應還時間 \(due.formatted(date: .abbreviated, time: .shortened))")
                        .font(.subheadline)
                        .foregroundStyle(.secondary)
                } else if showCountdown {
                    Text("尚無應還時間").foregroundStyle(.secondary)
                }
            } else if !item.isBorrowed {
                Label("可借用", systemImage: "checkmark.circle").foregroundStyle(.tint)
            }
        }
        .padding(.vertical, 4)
        .accessibilityElement(children: .combine)
    }

    private func countdown(_ seconds: Int) -> String {
        switch seconds {
        case 0: "已逾期"
        case 86_400...: "剩餘 \(seconds / 86_400) 天 \((seconds / 3_600) % 24) 小時"
        case 3_600...: "剩餘 \(seconds / 3_600) 小時 \((seconds / 60) % 60) 分鐘"
        default: "剩餘 \(seconds / 60) 分 \(seconds % 60) 秒"
        }
    }
}
