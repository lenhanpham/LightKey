import Foundation

/// Shared timing for the iOS tests. A shared CI simulator can be many times slower than a dev Mac, and its disk
/// cache starts cold: the ~65 MB of suggestion models can take far longer than the local 10 s to page in.
enum TestTiming {
    static let onCI = ProcessInfo.processInfo.environment["LIGHTKEY_CI"] != nil
    static let modelWarmUp: TimeInterval = onCI ? 60 : 10
    /// Waiting for queued main-queue work or a stubbed async answer (Task -> MainActor) to land.
    static let asyncAnswer: TimeInterval = onCI ? 30 : 10
}
