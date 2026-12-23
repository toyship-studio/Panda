import PandaUI

// A screen written in Swift: a label and a button. A press changes the text and turns the label
// a quarter of the way round with an animation; when the turn is over the label says so.
//
// This file is the whole interface, and it is the same wherever the screen is shown: in a window
// of the example next to it (Host.cpp), in the window of a game built with the SDK of the engine,
// in an application of an operating system built on PandaUI. The host — the code that owns the
// window — calls makeHelloScreen() and makes the view it returns the root of its window.

/// The screen of the example.
@MainActor
public func makeHelloScreen() -> View {
    let state = HelloState()

    let label = Label(text: "Привет из Swift")
    label.font = Font(size: 28, weight: .bold)
    label.accessibilityId = "hello.label"

    let button = Button(text: "Повернуть") { _ in
        state.turns += 1
        let turns = state.turns
        // The change is made at once: the label is turned from this line on. What is drawn gets
        // there by the animation, and the completion is called when it has.
        label.text = "Поворот \(turns)…"
        animate(.easeInOut(duration: 0.6)) {
            label.rotation = Float(turns) * 90
        } completion: {
            label.text = "Поворотов: \(turns)"
            print("HelloScreen: turn \(turns) finished")
        }
    }
    button.style = .accent
    button.accessibilityId = "hello.button"

    let screen = StackView(axis: .vertical, spacing: 120, subviews: [label, button])
    screen.setAlignment(.center)
    screen.setDistribution(.center)
    screen.setBackgroundColor(ThemeColor.windowBackground)
    return screen
}

/// What the handlers of the screen hold. The library keeps the handlers, so this goes when the
/// library lets the last of them go: with the button, when its window is closed — also in the
/// middle of a turn, whose completion is then released without a call.
@MainActor
private final class HelloState {
    var turns = 0

    deinit {
        print("HelloScreen: handlers released")
    }
}
