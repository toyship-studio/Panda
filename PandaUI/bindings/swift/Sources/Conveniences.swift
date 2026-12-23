// What only Swift has: the conversions C++ makes by itself and the constructors a Swift program
// expects. Written by hand over the generated sources (PandaUI.swift); a name of the library that
// changes is changed here too.

extension Point {
    public init(_ x: Float, _ y: Float) {
        self.init(x: x, y: y)
    }
}

extension Size {
    public init(_ width: Float, _ height: Float) {
        self.init(width: width, height: height)
    }
}

extension Rect {
    public init(x: Float, y: Float, width: Float, height: Float) {
        self.init(origin: Point(x: x, y: y), size: Size(width: width, height: height))
    }
}

extension Color {
    /// An opaque color unless `a` says otherwise.
    public init(_ r: Float, _ g: Float, _ b: Float, _ a: Float = 1) {
        self.init(r: r, g: g, b: b, a: a)
    }
}

extension Font {
    /// The font of a size: the regular weight of the interface family unless said.
    public init(size: Float, weight: FontWeight = .regular, family: FontFamily = .sans) {
        self.init()
        self.size = size
        self.weight = weight
        self.family = family
    }
}

// A color of the theme is what the library stores; a plain color is taken as one that does not
// follow the theme — the conversion C++ makes by itself.
extension View {
    public func setBackgroundColor(_ color: Color) {
        setBackgroundColor(ThemeColor(color: color))
    }
}

extension Label {
    public func setTextColor(_ color: Color) {
        setTextColor(ThemeColor(color: color))
    }
}

extension Button {
    /// A button with what a press of it does.
    public convenience init(text: String, onClick: @escaping @MainActor (Button) -> Void) {
        self.init(text: text)
        setOnClick(onClick)
    }
}

extension StackView {
    /// A stack of the views, in their order.
    public convenience init(axis: StackAxis = .vertical, spacing: Float = 0, subviews: [View]) {
        self.init(axis: axis, spacing: spacing)
        for subview in subviews {
            addSubview(subview)
        }
    }
}
