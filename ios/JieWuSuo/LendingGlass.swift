import SwiftUI

enum LendingPalette {
    static let accent = Color("LendingAccent")
}

struct LendingBackdrop: View {
    @Environment(\.colorScheme) private var colorScheme
    @Environment(\.accessibilityReduceTransparency) private var reduceTransparency

    var body: some View {
        let dark = colorScheme == .dark
        ZStack {
            LinearGradient(
                colors: dark
                    ? [Color(red: 0.08, green: 0.13, blue: 0.24), Color(red: 0.13, green: 0.22, blue: 0.36)]
                    : [Color(red: 0.90, green: 0.94, blue: 0.99), Color(red: 0.77, green: 0.85, blue: 0.96)],
                startPoint: .topLeading, endPoint: .bottomTrailing
            )
            if !reduceTransparency {
                RadialGradient(colors: [.white.opacity(dark ? 0.12 : 0.85), .clear],
                               center: .topTrailing, startRadius: 4, endRadius: 290)
                RadialGradient(colors: [Color.blue.opacity(dark ? 0.26 : 0.20), .clear],
                               center: UnitPoint(x: 0.04, y: 0.42), startRadius: 6, endRadius: 290)
                RadialGradient(colors: [.white.opacity(dark ? 0.08 : 0.68), .clear],
                               center: UnitPoint(x: 0.93, y: 0.72), startRadius: 6, endRadius: 230)
            }
        }
        .ignoresSafeArea()
        .accessibilityHidden(true)
    }
}

struct LendingPage<Content: View>: View {
    let title: String
    @ViewBuilder let content: Content

    var body: some View {
        ScrollView {
            LazyVStack(alignment: .leading, spacing: 20) {
                content
            }
            .padding(.horizontal, 20)
            .padding(.top, 8)
            .padding(.bottom, 20)
            .frame(maxWidth: 570)
            .frame(maxWidth: .infinity)
        }
        .background { LendingBackdrop() }
        .navigationTitle(title)
        .navigationBarTitleDisplayMode(.large)
    }
}

struct LendingSection<Content: View>: View {
    let title: String
    @ViewBuilder let content: Content

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            Text(title)
                .font(.subheadline.weight(.semibold))
                .foregroundStyle(.secondary)
                .padding(.leading, 6)
                .accessibilityAddTraits(.isHeader)
            content
        }
        .frame(maxWidth: .infinity, alignment: .leading)
    }
}

struct LendingCard<Content: View>: View {
    @Environment(\.colorScheme) private var colorScheme
    @Environment(\.accessibilityReduceTransparency) private var reduceTransparency
    @ViewBuilder let content: Content

    var body: some View {
        let shape = RoundedRectangle(cornerRadius: 24)
        let dark = colorScheme == .dark
        let fill = dark ? Color(red: 0.15, green: 0.22, blue: 0.34) : Color.white
        content
            .padding(.horizontal, 16)
            .padding(.vertical, 12)
            .frame(maxWidth: .infinity, alignment: .leading)
            .background {
                shape.fill(fill.opacity(reduceTransparency ? 1 : (dark ? 0.90 : 0.68)))
                if !reduceTransparency {
                    shape.fill(.white.opacity(dark ? 0.035 : 0.25))
                        .mask {
                            LinearGradient(colors: [.black, .clear], startPoint: .topLeading, endPoint: .bottomTrailing)
                        }
                }
            }
            .overlay {
                shape.strokeBorder(.white.opacity(dark ? 0.14 : 0.75), lineWidth: 1)
                    .allowsHitTesting(false)
            }
            .shadow(color: .black.opacity(dark ? 0.22 : 0.065), radius: 12, x: 0, y: 7)
    }
}

struct LendingIcon: View {
    let symbol: String
    var tint: Color = LendingPalette.accent

    var body: some View {
        Image(systemName: symbol)
            .font(.body.weight(.semibold))
            .foregroundStyle(tint)
            .frame(width: 34, height: 34)
            .background(tint.opacity(0.12), in: RoundedRectangle(cornerRadius: 11))
            .accessibilityHidden(true)
    }
}

struct LendingActionStyle: ButtonStyle {
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .padding(.vertical, 3)
            .frame(maxWidth: .infinity, minHeight: 44, alignment: .leading)
            .contentShape(Rectangle())
            .background(Color.primary.opacity(configuration.isPressed ? 0.07 : 0), in: RoundedRectangle(cornerRadius: 10))
    }
}
