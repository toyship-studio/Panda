/// The words and the signs of a Swift source, without what its comments and strings say.
struct SourceText {
    private(set) var tokens: [String] = []
    private let text: [UInt8]
    private var position = 0

    init(_ source: String) {
        text = Array(source.utf8)
        while position < text.count { readToken() }
    }

    private mutating func readToken() {
        let start = position
        if skipComment() || skipString() { return }
        if isWord(text[position]) {
            while position < text.count, isWord(text[position]) { position += 1 }
            tokens.append(String(decoding: text[start..<position], as: UTF8.self))
        } else if text[position] == UInt8(ascii: "\\") {
            position += 2 // in the pattern of a regular expression: the letter after it opens nothing
        } else {
            position += 1
            if text[start] > UInt8(ascii: " ") { tokens.append(String(UnicodeScalar(text[start]))) }
        }
    }

    /// A letter of any language, a digit, `_`, and the quotes of a name such as `default`.
    private func isWord(_ byte: UInt8) -> Bool {
        switch byte {
        case UInt8(ascii: "a")...UInt8(ascii: "z"), UInt8(ascii: "A")...UInt8(ascii: "Z"),
            UInt8(ascii: "0")...UInt8(ascii: "9"), UInt8(ascii: "_"), UInt8(ascii: "`"), 0x80...:
            true
        default: false
        }
    }

    private func isNext(_ string: String) -> Bool {
        text[position...].starts(with: string.utf8)
    }

    /// A comment to the end of the line, or one between `/*` and `*/`, which may hold others.
    private mutating func skipComment() -> Bool {
        if isNext("//") {
            while position < text.count, text[position] != UInt8(ascii: "\n") { position += 1 }
            return true
        }
        guard isNext("/*") else { return false }
        var depth = 0
        while position < text.count {
            if isNext("/*") {
                depth += 1
                position += 2
            } else if isNext("*/") {
                depth -= 1
                position += 2
                if depth == 0 { break }
            } else {
                position += 1
            }
        }
        return true
    }

    /// A string: of one line or of several (`"""`), with the `#` around a raw one. What stands in
    /// `\(…)` is code again, with comments and strings of its own.
    private mutating func skipString() -> Bool {
        let start = position
        while position < text.count, text[position] == UInt8(ascii: "#") { position += 1 }
        let hashes = String(repeating: "#", count: position - start)
        guard isNext("\"") else {
            position = start
            return false
        }
        let isOfLines = isNext("\"\"\"")
        let quotes = isOfLines ? "\"\"\"" : "\""
        position += quotes.utf8.count
        while position < text.count {
            if isNext(quotes + hashes) {
                position += quotes.utf8.count + hashes.utf8.count
                return true
            }
            if isNext("\\" + hashes) {
                position += 1 + hashes.utf8.count
                if isNext("(") {
                    skipInterpolation()
                } else {
                    position += 1
                }
            } else if !isOfLines, text[position] == UInt8(ascii: "\n") {
                break
            } else {
                position += 1
            }
        }
        // A quote without another one on its line is no string: the pattern of a regular expression.
        position = start + 1
        return true
    }

    private mutating func skipInterpolation() {
        var depth = 0
        while position < text.count {
            if skipComment() || skipString() { continue }
            if text[position] == UInt8(ascii: "(") { depth += 1 }
            if text[position] == UInt8(ascii: ")") { depth -= 1 }
            position += 1
            if depth == 0 { return }
        }
    }
}
