// What only Swift has: the conversions C++ makes by itself and the spellings a Swift program
// expects — those of UIKit, where the library has the thing itself. Written by hand over the
// generated sources (PandaUI.swift); a name of the library that changes is changed here too.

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

extension Point {
    /// Where a transform takes the point.
    public func applying(_ transform: AffineTransform) -> Point {
        transform.apply(self)
    }
}

extension Rect {
    /// The smallest rectangle along the axes that holds what a transform makes of this one.
    public func applying(_ transform: AffineTransform) -> Rect {
        transform.bounds(of: self)
    }
}

// A length is so many points unless it says otherwise: `layout.width = 120`,
// `layout.width = .percent(50)`, `layout.width = .auto`.
extension Length: ExpressibleByFloatLiteral, ExpressibleByIntegerLiteral {
    public init(floatLiteral value: Float) {
        self.init(unit: .points, value: value)
    }

    public init(integerLiteral value: Int) {
        self.init(unit: .points, value: Float(value))
    }
}

/// How far each edge of the view is from the same edge of its container — of a view placed by
/// hand (`positionType = .absolute`): `badge.layout.right = 8; badge.layout.top = 8`. An edge
/// that is not set is `.auto`.
extension Layout {
    public var left: Length {
        get { position(.left) }
        nonmutating set { setPosition(.left, to: newValue) }
    }

    public var top: Length {
        get { position(.top) }
        nonmutating set { setPosition(.top, to: newValue) }
    }

    public var right: Length {
        get { position(.right) }
        nonmutating set { setPosition(.right, to: newValue) }
    }

    public var bottom: Length {
        get { position(.bottom) }
        nonmutating set { setPosition(.bottom, to: newValue) }
    }
}

extension Color {
    /// An opaque color unless `a` says otherwise.
    public init(_ r: Float, _ g: Float, _ b: Float, _ a: Float = 1) {
        self.init(r: r, g: g, b: b, a: a)
    }

    /// The color of its parts, each from 0 to 1 (the init(red:green:blue:alpha:) of a UIColor).
    public init(red: Float, green: Float, blue: Float, alpha: Float = 1) {
        self.init(r: red, g: green, b: blue, a: alpha)
    }

    /// A gray, from black at 0 to white at 1 (the init(white:alpha:) of a UIColor).
    public init(white: Float, alpha: Float = 1) {
        self.init(r: white, g: white, b: white, a: alpha)
    }
}

// The color of a view is a ThemeColor — what a UIColor is there: a color of the theme, which
// follows it (`.textPrimary`, as `.label` there), or a plain one, which does not. A plain one is
// spelled as a UIColor spells it: `view.backgroundColor = .white`, `ThemeColor(white: 0.2)`.
extension ThemeColor {
    /// The plain color of its parts, each from 0 to 1.
    public init(red: Float, green: Float, blue: Float, alpha: Float = 1) {
        self.init(color: Color(red: red, green: green, blue: blue, alpha: alpha))
    }

    /// A plain gray, from black at 0 to white at 1.
    public init(white: Float, alpha: Float = 1) {
        self.init(color: Color(white: white, alpha: alpha))
    }

    public static var clear: ThemeColor { ThemeColor(color: .clear) }
    public static var black: ThemeColor { ThemeColor(color: .black) }
    public static var darkGray: ThemeColor { ThemeColor(color: .darkGray) }
    public static var gray: ThemeColor { ThemeColor(color: .gray) }
    public static var lightGray: ThemeColor { ThemeColor(color: .lightGray) }
    public static var white: ThemeColor { ThemeColor(color: .white) }
    public static var red: ThemeColor { ThemeColor(color: .red) }
    public static var green: ThemeColor { ThemeColor(color: .green) }
    public static var blue: ThemeColor { ThemeColor(color: .blue) }
    public static var cyan: ThemeColor { ThemeColor(color: .cyan) }
    public static var yellow: ThemeColor { ThemeColor(color: .yellow) }
    public static var magenta: ThemeColor { ThemeColor(color: .magenta) }
    public static var orange: ThemeColor { ThemeColor(color: .orange) }
    public static var purple: ThemeColor { ThemeColor(color: .purple) }
    public static var brown: ThemeColor { ThemeColor(color: .brown) }
}

// Two colors are equal when they are one color: the same one of the theme or the same plain one
// (ThemeColor.isEqual) — not two that happen to look alike in the theme of the moment.
extension ThemeColor: @MainActor Equatable {
    public static func == (left: ThemeColor, right: ThemeColor) -> Bool {
        left.isEqual(right)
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

// The spelling without a color where the library has one unless another is named: the default of
// a parameter is not carried over when it is made by a call.
extension LayerImage {
    /// The texture in its own colors.
    public init(texture: TextureHandle, capInsets: EdgeInsets = EdgeInsets()) {
        self.init(texture: texture, capInsets: capInsets, tint: .white)
    }
}

extension UIRenderer {
    /// The image in its own colors, stretched over the rectangle.
    public func drawImage(_ image: TextureHandle, in rect: Rect) {
        drawImage(image, in: rect, tint: .white)
    }
}

// One radius for every corner, as UIKit spells it.
extension UIRenderer {
    public func drawRoundedRect(_ rect: Rect, cornerRadius: Float, color: Color) {
        drawRoundedRect(rect, cornerRadii: CornerRadii(radius: cornerRadius), color: color)
    }

    public func drawRoundedRectBorder(_ rect: Rect, cornerRadius: Float, borderWidth: Float, color: Color) {
        drawRoundedRectBorder(rect, cornerRadii: CornerRadii(radius: cornerRadius), borderWidth: borderWidth, color: color)
    }

    public func drawGradient(_ gradient: LayerGradient, in rect: Rect, cornerRadius: Float) {
        drawGradient(gradient, in: rect, cornerRadii: CornerRadii(radius: cornerRadius))
    }

    public func drawShadow(_ shadow: ShadowStyle, of rect: Rect, cornerRadius: Float) {
        drawShadow(shadow, of: rect, cornerRadii: CornerRadii(radius: cornerRadius))
    }

    public func pushClipRoundedRect(_ rect: Rect, cornerRadius: Float) {
        pushClipRoundedRect(rect, cornerRadii: CornerRadii(radius: cornerRadius))
    }
}

extension Layer {
    /// The texture in its own colors as the background.
    public func setBackgroundImage(texture: TextureHandle, capInsets: EdgeInsets = EdgeInsets()) {
        setBackgroundImage(texture: texture, capInsets: capInsets, tint: .white)
    }
}

extension LayerStyle {
    /// A background without a border.
    public init(background: ThemeColor) {
        self.init(background: background, border: .clear)
    }
}

extension Button {
    /// A button with what a press of it does.
    public convenience init(title: String, onClick: @escaping @MainActor (Button) -> Void) {
        self.init(title: title)
        setOnClick(onClick)
    }
}

extension StackView {
    /// A stack of the views, in their order: a row unless said (the init(arrangedSubviews:) of a
    /// UIStackView, which may be told its axis and its spacing at once).
    public convenience init(axis: StackAxis = .horizontal, spacing: Float = 0, arrangedSubviews: [View]) {
        self.init(axis: axis, spacing: spacing)
        for view in arrangedSubviews {
            addArrangedSubview(view)
        }
    }
}

// MARK: - Animations

// The animations in the spelling of a UIView: `View.animate(withDuration: 0.3) { … }`,
// `View.animate(.spring(response: 0.4)) { … }`. Each is animate() of the library with the
// Animation its arguments name. The function itself is not seen by its name alone inside a class
// derived from View: these are the ones to call there.
extension View {
    /// How a change of `View.animate(withDuration:delay:options:animations:completion:)` goes:
    /// those of the options of a UIView animation this library has, by their values there.
    public struct AnimationOptions: OptionSet, Sendable {
        public let rawValue: UInt

        public init(rawValue: UInt) {
            self.rawValue = rawValue
        }

        /// A view on its way takes the pointer. Every view of this library does: nothing to ask for.
        public static let allowUserInteraction = AnimationOptions(rawValue: 1 << 1)
        /// The change starts from what is on the screen. Every change of this library does:
        /// nothing to ask for.
        public static let beginFromCurrentState = AnimationOptions(rawValue: 1 << 2)
        /// The change is shown again and again, with no end.
        public static let `repeat` = AnimationOptions(rawValue: 1 << 3)
        /// Each second showing goes back the way the first came (with `repeat`).
        public static let autoreverse = AnimationOptions(rawValue: 1 << 4)

        /// Slow at both ends: the curve unless another is named.
        public static let curveEaseInOut = AnimationOptions([])
        /// Slow at the start.
        public static let curveEaseIn = AnimationOptions(rawValue: 1 << 16)
        /// Slow at the end.
        public static let curveEaseOut = AnimationOptions(rawValue: 2 << 16)
        /// At one speed.
        public static let curveLinear = AnimationOptions(rawValue: 3 << 16)

        /// The Animation of the options, a time and a wait before it.
        @MainActor
        fileprivate func animation(duration: Double, delay: Double) -> Animation {
            var animation: Animation
            switch (rawValue >> 16) & 3 {
            case 1: animation = .easeIn(duration: Float(duration))
            case 2: animation = .easeOut(duration: Float(duration))
            case 3: animation = .linear(duration: Float(duration))
            default: animation = .easeInOut(duration: Float(duration))
            }
            return repeated(animation, delay: delay)
        }

        /// The wait and the repeats of the options, added to an animation.
        @MainActor
        fileprivate func repeated(_ animation: Animation, delay: Double) -> Animation {
            var animation = animation
            if delay > 0 {
                animation = animation.delay(Float(delay))
            }
            if contains(.repeat) {
                animation = animation.repeatForever(autoreverses: contains(.autoreverse))
            }
            return animation
        }
    }

    /// Shows the changes on their way by an animation: `View.animate(Motion.standard) { … }` (a
    /// UIView takes the animations of SwiftUI here). `completion` is called once, when nothing of
    /// the changes is on its way anymore.
    public static func animate(_ animation: Animation, changes: @MainActor () -> Void, completion: (@MainActor () -> Void)? = nil) {
        run(animation, changes, completion)
    }

    /// Shows the changes made in `animations` on their way, over the time: the frames the layout
    /// gives (placed there by layoutIfNeeded() called inside), the alpha, the transform and the
    /// colors of a layer go from what they were.
    public static func animate(withDuration duration: Double, animations: @MainActor () -> Void) {
        run(AnimationOptions().animation(duration: duration, delay: 0), animations, nil)
    }

    /// `completion` is called once, when nothing of the changes is on its way anymore. It is told
    /// `true`: a change of this library goes all its way, a newer one adds to it (a UIView tells
    /// `false` of an animation that was taken off its layer).
    public static func animate(withDuration duration: Double, animations: @MainActor () -> Void, completion: (@MainActor (Bool) -> Void)?) {
        run(AnimationOptions().animation(duration: duration, delay: 0), animations, told(completion))
    }

    /// The changes start after `delay` and go as `options` say.
    public static func animate(withDuration duration: Double, delay: Double, options: AnimationOptions = [],
                               animations: @MainActor () -> Void, completion: (@MainActor (Bool) -> Void)? = nil) {
        run(options.animation(duration: duration, delay: delay), animations, told(completion))
    }

    /// The changes go as a spring does: `springDuration` is about how long it takes to arrive,
    /// `bounce` how far it swings past (0 arrives without passing, 0.3 passes a little and comes
    /// back).
    public static func animate(springDuration duration: Double = 0.5, bounce: Double = 0, delay: Double = 0, options: AnimationOptions = [],
                               animations: @MainActor () -> Void, completion: (@MainActor (Bool) -> Void)? = nil) {
        run(options.repeated(.spring(response: Float(duration), bounce: Float(bounce)), delay: delay), animations, told(completion))
    }

    /// Makes the changes at once, whatever animation it is called in.
    public static func performWithoutAnimation(_ actionsWithoutAnimation: @MainActor () -> Void) {
        runAtOnce(actionsWithoutAnimation)
    }

    /// Whether changes are shown on their way at all: of the whole program. On unless set.
    public static var areAnimationsEnabled: Bool {
        enabled()
    }

    public static func setAnimationsEnabled(_ enabled: Bool) {
        enable(enabled)
    }
}

// The functions of the library the methods above are named after: called from here, where
// their names are theirs alone.
@MainActor
private func run(_ animation: Animation, _ changes: @MainActor () -> Void, _ completion: (@MainActor () -> Void)?) {
    animate(animation, changes: changes, completion: completion)
}

/// The completion of a UIView animation, told that the changes have arrived.
@MainActor
private func told(_ completion: (@MainActor (Bool) -> Void)?) -> (@MainActor () -> Void)? {
    guard let completion else { return nil }
    return { completion(true) }
}

@MainActor
private func runAtOnce(_ changes: @MainActor () -> Void) {
    withoutAnimation(changes)
}

@MainActor
private func enabled() -> Bool {
    animationsEnabled()
}

@MainActor
private func enable(_ enabled: Bool) {
    setAnimationsEnabled(enabled)
}
