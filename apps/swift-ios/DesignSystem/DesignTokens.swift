import SwiftUI

/// Design tokens synchronized with design/tokens/design_tokens.json.
/// Real tonal surfaces in both Light and Dark modes, single calm teal accent, zero decorative AI gradients.
public struct LLTheme {
    public let isDark: Bool

    public var canvas: Color { isDark ? Color(hex: 0x0B0F12) : Color(hex: 0xF4F6F7) }
    public var surface: Color { isDark ? Color(hex: 0x13191E) : Color(hex: 0xFFFFFF) }
    public var surfaceRaised: Color { isDark ? Color(hex: 0x1B242B) : Color(hex: 0xEDF1F3) }
    public var surfaceMuted: Color { isDark ? Color(hex: 0x222D36) : Color(hex: 0xE4E9EC) }
    public var border: Color { isDark ? Color(hex: 0x2A3640) : Color(hex: 0xD7DFE4) }

    public var inkPrimary: Color { isDark ? Color(hex: 0xF1F5F9) : Color(hex: 0x0F172A) }
    public var inkSecondary: Color { isDark ? Color(hex: 0xCBD5E1) : Color(hex: 0x475569) }
    public var inkMuted: Color { isDark ? Color(hex: 0x94A3B8) : Color(hex: 0x64748B) }

    public var accent: Color { isDark ? Color(hex: 0x14B8A6) : Color(hex: 0x0F766E) }
    public var accentSoft: Color { isDark ? Color(hex: 0x134E4A) : Color(hex: 0xCCFBF1) }
    public var accentOn: Color { isDark ? Color(hex: 0x042F2E) : Color(hex: 0xFFFFFF) }

    public var listening: Color { isDark ? Color(hex: 0x10B981) : Color(hex: 0x059669) }
    public var listeningSoft: Color { isDark ? Color(hex: 0x064E3B) : Color(hex: 0xD1FAE5) }
    public var warning: Color { isDark ? Color(hex: 0xF59E0B) : Color(hex: 0xB45309) }
    public var warningSoft: Color { isDark ? Color(hex: 0x451A03) : Color(hex: 0xFEF3C7) }
    public var danger: Color { isDark ? Color(hex: 0xF87171) : Color(hex: 0xB91C1C) }
    public var aiVoiceBadge: Color { isDark ? Color(hex: 0x38BDF8) : Color(hex: 0x0369A1) }
    public var aiVoiceBadgeSoft: Color { isDark ? Color(hex: 0x0C4A6E) : Color(hex: 0xE0F2FE) }
}

public extension Color {
    init(hex: UInt32) {
        let r = Double((hex >> 16) & 0xFF) / 255.0
        let g = Double((hex >> 8) & 0xFF) / 255.0
        let b = Double(hex & 0xFF) / 255.0
        self.init(red: r, green: g, blue: b)
    }
}

public struct LLStatusPill: View {
    let text: String
    let fg: Color
    let bg: Color

    public init(_ text: String, fg: Color, bg: Color) {
        self.text = text
        self.fg = fg
        self.bg = bg
    }

    public var body: some View {
        Text(text)
            .font(.caption.weight(.semibold))
            .foregroundStyle(fg)
            .padding(.horizontal, 10)
            .padding(.vertical, 5)
            .background(bg, in: Capsule())
    }
}
