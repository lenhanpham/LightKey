import Foundation

/// Voice input (Tony, 2026-12-15: "like the Wispr Flow app"). A keyboard can't use the microphone, so the LightKey app
/// listens: the keyboard's mic opens the app once, the app starts the microphone and keeps it ready in the background
/// for a few minutes, and the user goes back to where they were typing. The app streams the audio to OpenAI with the
/// user's own key and writes what it hears to a file in the app group; the keyboard shows it live and types the
/// final text in.
///
/// The two sides talk with Darwin notifications (no payload): the keyboard sends ping / start / stop / cancel / alive,
/// the app answers pong and announces `changed` after each write of the state file.
enum Dictation {
    static let ping = "com.devuap.lightkey.dictation.ping"       // keyboard: is the app's microphone ready?
    static let pong = "com.devuap.lightkey.dictation.pong"       // app: ready, send start
    static let start = "com.devuap.lightkey.dictation.start"     // keyboard: listen now
    static let stop = "com.devuap.lightkey.dictation.stop"       // keyboard: done, give me the final text
    static let cancel = "com.devuap.lightkey.dictation.cancel"   // keyboard: throw it away
    static let alive = "com.devuap.lightkey.dictation.alive"     // keyboard: still showing the live text (every 2 s)
    static let changed = "com.devuap.lightkey.dictation.changed" // app: the state file changed

    /// OpenAI's live transcription model: text streams in while you speak. Tested on Tony's own voice in English and
    /// in mixed Vietnamese and English: the best of gpt-live-transcribe, gpt-realtime-whisper (dropped the
    /// Vietnamese), gpt-transcribe and gpt-4o-transcribe (text only after the end). gpt-realtime-2.1 is a voice chat
    /// model: OpenAI's transcription sessions don't take it.
    static let model = "gpt-live-transcribe"
    static let languages = ["vi", "en"]

    enum Phase: String, Codable { case idle, connecting, listening, finishing, done, failed }
    enum Failure: String, Codable { case noKey, badKey, noMic, network, server }

    struct State: Codable, Equatable {
        /// A new number for each dictation (milliseconds since 1970 when it started).
        var session: Int = 0
        var phase: Phase = .idle
        /// What was heard so far; the final transcript once done.
        var text: String = ""
        /// The microphone's level, 0...1, for the keyboard's meter.
        var level: Float = 0
        var failure: Failure?
        /// OpenAI's own words for a server error.
        var detail: String?
        /// When the app last wrote this (seconds since 1970): while listening it writes ~10 times a second, so an old
        /// stamp means the app is gone.
        var updated: Double = 0
    }

    static var stateURL: URL? {
        FileManager.default.containerURL(forSecurityApplicationGroupIdentifier: VKSettings.group)?.appendingPathComponent("dictation.json")
    }

    static func read(from url: URL? = stateURL) -> State? {
        guard let url, let data = try? Data(contentsOf: url) else { return nil }
        return try? JSONDecoder().decode(State.self, from: data)
    }

    static func write(_ s: State, to url: URL? = stateURL) {
        guard let url, let data = try? JSONEncoder().encode(s) else { return }
        try? data.write(to: url, options: .atomic)
    }

    /// The keyboard asked for a dictation: written by LightKey's keyboard (it needs Full Access to write the app group)
    /// just before it opens the app or posts `start`. The app listens only for a fresh request, so a lightkey://dictate
    /// link on a web page, or another app posting `start`, can't turn the microphone on.
    static var requestURL: URL? {
        FileManager.default.containerURL(forSecurityApplicationGroupIdentifier: VKSettings.group)?.appendingPathComponent("dictation-request")
    }

    static func request(at url: URL? = requestURL, now: Date = Date()) {
        guard let url else { return }
        try? Data(String(now.timeIntervalSince1970).utf8).write(to: url, options: .atomic)
    }

    /// A request from the last `maxAge` seconds, used up.
    static func takeRequest(at url: URL? = requestURL, now: Date = Date(), maxAge: TimeInterval = 20) -> Bool {
        guard let url, let data = try? Data(contentsOf: url), let t = Double(String(decoding: data, as: UTF8.self)) else { return false }
        try? FileManager.default.removeItem(at: url)
        let age = now.timeIntervalSince1970 - t
        return age >= 0 && age < maxAge
    }

    static func post(_ name: String) {
        CFNotificationCenterPostNotification(CFNotificationCenterGetDarwinNotifyCenter(), CFNotificationName(name as CFString), nil, nil, true)
    }

    /// The session's settings: 24 kHz mono 16-bit PCM in, no turn detection (the user says when they're done),
    /// Vietnamese and English.
    static let sessionUpdate: String = {
        let tr: [String: Any] = ["model": model, "languages": languages]
        let s: [String: Any] = ["type": "session.update", "session": ["type": "transcription", "audio": ["input": [
            "format": ["type": "audio/pcm", "rate": 24000], "transcription": tr, "turn_detection": NSNull()]]]]
        return String(data: try! JSONSerialization.data(withJSONObject: s), encoding: .utf8)!
    }()

    enum Event: Equatable {
        case ready, delta(item: String, text: String), committed(String), completed(item: String, text: String), error(code: String?, message: String)
    }

    /// One of OpenAI's server events (Realtime API, transcription session), the ones dictation needs.
    static func event(_ s: String) -> Event? {
        guard let d = s.data(using: .utf8), let o = (try? JSONSerialization.jsonObject(with: d)) as? [String: Any],
              let type = o["type"] as? String else { return nil }
        let item = o["item_id"] as? String ?? ""
        switch type {
        case "session.updated", "transcription_session.updated": return .ready
        case "conversation.item.input_audio_transcription.delta": return .delta(item: item, text: o["delta"] as? String ?? "")
        case "conversation.item.input_audio_transcription.completed": return .completed(item: item, text: o["transcript"] as? String ?? "")
        case "input_audio_buffer.committed": return .committed(item)
        case "error":
            let e = o["error"] as? [String: Any]
            return .error(code: e?["code"] as? String, message: e?["message"] as? String ?? "")
        case "conversation.item.input_audio_transcription.failed":
            let e = o["error"] as? [String: Any]
            return .error(code: e?["code"] as? String, message: e?["message"] as? String ?? "")
        default: return nil
        }
    }

    /// The dictated text as it goes in after `before` (the text before the cursor): a space between it and a word
    /// before it, none at the start of a line or after an opening bracket or quote.
    /// One text from the turns OpenAI heard, with single spaces: turns come with their own leading space, and a pause
    /// in speech can put two spaces inside a turn ("a feature to  the LightKey app").
    static func combine(_ parts: [String]) -> String {
        parts.joined(separator: " ").split(whereSeparator: \.isWhitespace).joined(separator: " ")
    }

    static func joined(_ text: String, after before: String) -> String {
        let t = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !t.isEmpty else { return "" }
        guard let last = before.last, !last.isWhitespace, !"([{\"'\u{201C}\u{2018}".contains(last) else { return t }
        return " " + t
    }
}

/// The keyboard's and the app's words for a failure.
enum DictationText {
    static func failure(_ f: Dictation.Failure?, detail: String?) -> String {
        switch f {
        case .noKey: return String(localized: "Chưa có khoá OpenAI. Thêm khoá trong ứng dụng LightKey.")
        case .badKey: return String(localized: "Khoá OpenAI không đúng. Kiểm tra lại trong ứng dụng LightKey.")
        case .noMic: return String(localized: "LightKey chưa được dùng micro. Bật trong Cài đặt › LightKey.")
        case .network: return String(localized: "Không kết nối được OpenAI. Kiểm tra mạng rồi thử lại.")
        case .server, .none: return String(localized: "OpenAI báo lỗi: \(detail ?? "")")
        }
    }
}

/// Darwin notifications into closures, on the main thread. Each name has one handler; they stop with the observer.
final class DarwinObserver {
    private var handlers: [String: () -> Void] = [:]

    func observe(_ name: String, _ handler: @escaping () -> Void) {
        let first = handlers[name] == nil
        handlers[name] = handler
        guard first else { return }
        CFNotificationCenterAddObserver(CFNotificationCenterGetDarwinNotifyCenter(), Unmanaged.passUnretained(self).toOpaque(), { _, observer, name, _, _ in
            guard let observer, let name else { return }
            let me = Unmanaged<DarwinObserver>.fromOpaque(observer).takeUnretainedValue()
            let n = name.rawValue as String
            if Thread.isMainThread { me.handlers[n]?() } else { DispatchQueue.main.async { [weak me] in me?.handlers[n]?() } }
        }, name as CFString, nil, .deliverImmediately)
    }

    deinit {
        CFNotificationCenterRemoveEveryObserver(CFNotificationCenterGetDarwinNotifyCenter(), Unmanaged.passUnretained(self).toOpaque())
    }
}
