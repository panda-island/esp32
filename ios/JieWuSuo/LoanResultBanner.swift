import SwiftUI

struct LoanResultBanner: View {
    let event: LoanEvent
    @Environment(\.accessibilityReduceMotion) private var reduceMotion
    @Environment(\.colorScheme) private var colorScheme

    var body: some View {
        let tint = colorScheme == .dark ? Color.mint : Color(red: 0.04, green: 0.38, blue: 0.26)
        HStack(spacing: 12) {
            Image(systemName: "checkmark.circle.fill")
                .font(.largeTitle)
                .symbolEffect(.bounce, value: reduceMotion ? nil : event.eventID)
                .accessibilityHidden(true)
            VStack(alignment: .leading, spacing: 3) {
                Text(event.action == .borrowed ? "借出成功" : "歸還成功")
                    .font(.title3.bold())
                Text(event.item)
                    .font(.subheadline.weight(.medium))
            }
            Spacer(minLength: 0)
        }
        .foregroundStyle(tint)
        .padding(16)
        .background(.regularMaterial, in: RoundedRectangle(cornerRadius: 22))
        .overlay {
            RoundedRectangle(cornerRadius: 22)
                .strokeBorder(tint.opacity(0.42))
                .allowsHitTesting(false)
        }
        .accessibilityElement(children: .combine)
        .onAppear { AccessibilityNotification.Announcement(event.action == .borrowed ? "借出成功" : "歸還成功").post() }
    }
}
