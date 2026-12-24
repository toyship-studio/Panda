// What the generated module leaves to the hand: the few spellings only Swift has.

extension Logger {
    /// A line of the log of the game: the Output panel of the editor shows it. From any thread.
    public static func info(_ message: String) {
        log(.info, message: message)
    }

    public static func warning(_ message: String) {
        log(.warning, message: message)
    }

    public static func error(_ message: String) {
        log(.error, message: message)
    }
}

extension Async {
    /// A job whose work computes a value on a worker and whose completion is given it on the
    /// main thread. A job that was canceled does not complete.
    @MainActor @discardableResult
    public static func run<Result: Sendable>(
        _ desc: Async.JobDesc = Async.JobDesc(),
        work: @escaping @Sendable (Async.Context) -> Result,
        complete: @escaping @MainActor (Result) -> Void
    ) -> Async.JobHandle {
        let made = Made<Result>()
        return run(desc, work: { context in made.value = work(context) }, complete: {
            if let value = made.value {
                complete(value)
            }
        })
    }
}

/// What the work of a job made: written on its worker, read by its completion, which the
/// scheduler runs only after the work is over.
private final class Made<Value: Sendable>: @unchecked Sendable {
    var value: Value?
}
