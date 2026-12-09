import Foundation

/// The language the texts are shown in: the Mac's first preferred language when it is
/// Chinese or Japanese, else English (user, 2026-12-09).
public enum Language: String {
    case en, zh, ja

    public static let current: Language = {
        // (TOUCHUNLOCK_LANG=en|zh|ja for trying another one)
        let chosen = ProcessInfo.processInfo.environment["TOUCHUNLOCK_LANG"]
            ?? Locale.preferredLanguages.first ?? "en"
        if chosen.hasPrefix("zh") { return .zh }
        if chosen.hasPrefix("ja") { return .ja }
        return .en
    }()
}

/// A text written in Chinese in the source, with `\(…)` for what is put into it:
/// `tr("正在连接 \(name)…")`. Its key in `translations` is the text with `%@` for each value.
public struct LocalizedText: ExpressibleByStringInterpolation {
    public struct StringInterpolation: StringInterpolationProtocol {
        var key = ""
        var values: [String] = []

        public init(literalCapacity: Int, interpolationCount: Int) {}

        public mutating func appendLiteral(_ literal: String) {
            key += literal
        }

        public mutating func appendInterpolation<T>(_ value: T) {
            key += "%@"
            values.append("\(value)")
        }
    }

    let key: String
    let values: [String]

    public init(stringLiteral value: String) {
        key = value
        values = []
    }

    public init(stringInterpolation: StringInterpolation) {
        key = stringInterpolation.key
        values = stringInterpolation.values
    }
}

/// The text in the current language.
public func tr(_ text: LocalizedText) -> String {
    tr(text, in: Language.current)
}

func tr(_ text: LocalizedText, in language: Language) -> String {
    let template: String
    switch language {
    case .zh: template = text.key
    case .en: template = translations[text.key]?.en ?? text.key
    case .ja: template = translations[text.key]?.ja ?? text.key
    }
    // the values go in where the %@ are, in order
    let parts = template.components(separatedBy: "%@")
    var result = parts[0]
    for (index, part) in parts.dropFirst().enumerated() {
        result += (index < text.values.count ? text.values[index] : "") + part
    }
    return result
}
