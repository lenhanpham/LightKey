import AVFoundation
import Foundation
import UIKit

/// The app's side of voice input (Shared/Dictation.swift): the microphone, OpenAI's live transcription, and the state
/// file the keyboard reads.
///
/// iOS only lets an app start recording while it's on screen, so the keyboard's mic opens the app once ("armed"):
/// the microphone keeps running in the background for `armFor` after each dictation (the orange dot shows), and the
/// keyboard's next dictations start without leaving the app being typed in. Audio goes to OpenAI only between start
/// and stop.
@MainActor
final class DictationService: ObservableObject {
    static let shared = DictationService()

    @Published private(set) var state = Dictation.State()
    @Published private(set) var armed = false
    @Published private(set) var armedUntil = Date.distantPast
    /// The keyboard opened the app for this (lightkey://dictate): the listening screen shows.
    @Published var showScreen = false
    @Published private(set) var micDenied = false

    /// How long the microphone stays ready after a dictation.
    static let armFor: TimeInterval = 300
    /// A dictation ends by itself after this long (a forgotten one must not run up the user's bill).
    static let maxLength: TimeInterval = 600
    /// In the background with no keyboard showing the live text for this long: thrown away.
    static let keyboardGone: TimeInterval = 30

    private let engine = AVAudioEngine()
    private let tap = AudioTap()
    private let darwin = DarwinObserver()
    private var socket: URLSessionWebSocketTask?
    private var ready = false              // OpenAI took the session's settings: audio can go
    private var stopWhenReady = false      // stopped while connecting: commit once the waiting audio is sent
    private var pending: [Data] = []       // audio from before that
    private var listening = false          // audio goes to OpenAI
    private var sentBytes = 0
    private var order: [String] = []       // OpenAI's items, in the order they came
    private var live: [String: String] = [:]
    private var finals: [String: String] = [:]
    private var committed: Set<String> = []
    private var started = Date()
    private var lastKeyboard = Date()
    private var lastWrite = Date.distantPast
    private var ticker: Timer?
    private var finishTimer: Timer?
    private var beginning = 0              // each begin(); cancel() moves it on, so a begin still asking for the mic stops

    private init() {
        #if DEBUG
        // simulator checks: a key put in Documents goes to the Keychain (never on a launch argument, where `ps` shows
        // it); -EnableDictation turns the keyboard's mic on
        let f = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0].appendingPathComponent("openai_key.txt")
        if let k = try? String(contentsOf: f, encoding: .utf8) { OpenAIKey.save(k.replacingOccurrences(of: "OPENAI_API_KEY=", with: "")); try? FileManager.default.removeItem(at: f) }
        if ProcessInfo.processInfo.arguments.contains("-EnableDictation") { VKSettings.defaults.set(true, forKey: VKSettings.Key.dictation) }
        darwin.observe("com.devuap.lightkey.test.close") { [weak self] in MainActor.assumeIsolated { self?.showScreen = false } }
        #endif
        // (Darwin notifications come on the main thread)
        darwin.observe(Dictation.ping) { [weak self] in MainActor.assumeIsolated {
            guard let self, self.armed else { return }
            Dictation.post(Dictation.pong)
        } }
        darwin.observe(Dictation.start) { [weak self] in MainActor.assumeIsolated {
            guard let self, Dictation.takeRequest() else { return }   // any app can post this: only LightKey's keyboard writes the request
            self.lastKeyboard = Date(); self.start()
        } }
        darwin.observe(Dictation.stop) { [weak self] in MainActor.assumeIsolated { self?.stop() } }
        darwin.observe(Dictation.cancel) { [weak self] in MainActor.assumeIsolated { self?.cancel() } }
        darwin.observe(Dictation.alive) { [weak self] in MainActor.assumeIsolated { self?.lastKeyboard = Date() } }
        NotificationCenter.default.addObserver(forName: AVAudioSession.interruptionNotification, object: nil, queue: .main) { [weak self] n in
            guard let raw = n.userInfo?[AVAudioSessionInterruptionTypeKey] as? UInt,
                  AVAudioSession.InterruptionType(rawValue: raw) == .began else { return }
            MainActor.assumeIsolated { self?.cancel(); self?.disarm() }   // a phone call: the microphone is gone
        }
        tap.onAudio = { [weak self] data, level in
            DispatchQueue.main.async { MainActor.assumeIsolated { self?.audio(data, level: level) } }
        }
    }

    // MARK: the keyboard opened the app

    /// lightkey://dictate: start listening right away (the user tapped the keyboard's mic to talk). Only with Voice on and
    /// a fresh request from the keyboard: anyone can open the link.
    func openedFromKeyboard() {
        guard enabled, Dictation.takeRequest() else { return }
        showScreen = true
        lastKeyboard = Date()
        begin()
    }

    /// Microphone permission, the microphone, then a dictation: the keyboard's mic, Try again, a key just saved.
    func begin() {
        beginning += 1
        let mine = beginning
        Task {
            let allowed = await micAllowed()
            guard enabled, mine == beginning else { return }   // turned off, or cancelled, while iOS was asking
            micDenied = !allowed
            guard allowed else { fail(.noMic); return }
            do { try arm() } catch { fail(.noMic, detail: error.localizedDescription); return }
            if state.phase != .connecting && state.phase != .listening { start() }
        }
    }

    /// Settings › Voice. Off: nothing listens, nothing starts.
    private var enabled: Bool { VKSettings.defaults.bool(forKey: VKSettings.Key.dictation) }

    private func micAllowed() async -> Bool {
        switch AVAudioApplication.shared.recordPermission {
        case .granted: return true
        case .denied: return false
        default: return await AVAudioApplication.requestRecordPermission()
        }
    }

    // MARK: the microphone

    func arm() throws {
        armedUntil = Date().addingTimeInterval(Self.armFor)
        guard !armed else { return }
        let s = AVAudioSession.sharedInstance()
        // mixWithOthers: music or a video keeps playing while the microphone is ready
        try s.setCategory(.playAndRecord, mode: .default, options: [.mixWithOthers, .allowBluetoothA2DP, .defaultToSpeaker])
        try s.setActive(true)
        do {
            let input = engine.inputNode, format = input.outputFormat(forBus: 0)
            guard format.sampleRate > 0, format.channelCount > 0 else { throw NSError(domain: "LightKey", code: 1) }
            tap.prepare(from: format)
            input.removeTap(onBus: 0)
            input.installTap(onBus: 0, bufferSize: AVAudioFrameCount(format.sampleRate / 10), format: format) { [tap] buffer, _ in tap.process(buffer) }
            engine.prepare()
            try engine.start()
        } catch {   // not armed: give the tap and the audio session back
            engine.inputNode.removeTap(onBus: 0)
            engine.stop()
            try? s.setActive(false, options: .notifyOthersOnDeactivation)
            armedUntil = .distantPast
            throw error
        }
        armed = true
        ticker?.invalidate()
        ticker = Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { [weak self] _ in MainActor.assumeIsolated { self?.tick() } }
    }

    /// Microphone off: the app can be suspended again.
    func disarm() {
        if listening || state.phase == .connecting { cancel() }
        ticker?.invalidate(); ticker = nil
        guard armed else { return }
        engine.inputNode.removeTap(onBus: 0)
        engine.stop()
        try? AVAudioSession.sharedInstance().setActive(false, options: .notifyOthersOnDeactivation)
        armed = false
        armedUntil = .distantPast
    }

    private func tick() {
        let now = Date()
        let busy = state.phase == .connecting || state.phase == .listening || state.phase == .finishing
        if !enabled { if busy { cancel() }; disarm(); return }   // Voice turned off
        if busy {
            if now.timeIntervalSince(started) > Self.maxLength { stop() }
            else if listening, UIApplication.shared.applicationState == .background, now.timeIntervalSince(lastKeyboard) > Self.keyboardGone { cancel() }
        } else if armed, now > armedUntil {
            disarm()
        }
    }

    private func audio(_ data: Data, level: Float) {
        guard listening else { return }
        sentBytes += data.count
        if ready { send(audio: data) } else if pending.count < 300 { pending.append(data) }   // up to 30 s while connecting
        state.level = level
        publish(throttled: true)
    }

    // MARK: a dictation

    func start() {
        guard armed, enabled else { return }
        closeSocket()
        armedUntil = Date().addingTimeInterval(Self.armFor)
        started = Date()
        state = Dictation.State(session: Int(started.timeIntervalSince1970 * 1000), phase: .connecting)
        order = []; live = [:]; finals = [:]; committed = []; pending = []; sentBytes = 0; ready = false; stopWhenReady = false
        guard let key = OpenAIKey.load() else { fail(.noKey); return }
        listening = true
        publish()
        connect(key: key, session: state.session)
    }

    /// Done talking: OpenAI finishes the text.
    func stop() {
        guard state.phase == .connecting || state.phase == .listening else { return }
        listening = false
        guard sentBytes >= 4800, socket != nil else { finish(); return }   // under 0.1 s of audio: nothing to say
        if ready { send(json: Self.commit) } else { stopWhenReady = true }   // still connecting: the audio waits in `pending`
        state.phase = .finishing; state.level = 0
        publish()
        finishTimer?.invalidate()
        finishTimer = Timer.scheduledTimer(withTimeInterval: 10, repeats: false) { [weak self] _ in MainActor.assumeIsolated { self?.finish() } }
    }

    func cancel() {
        beginning += 1
        guard state.phase != .idle, state.phase != .done, state.phase != .failed else { return }
        listening = false
        closeSocket()
        state = Dictation.State(session: state.session, phase: .idle)
        publish()
    }

    /// The final text: OpenAI's completed transcripts, or what came live if one didn't come.
    private func finish() {
        finishTimer?.invalidate(); finishTimer = nil
        listening = false
        let text = Dictation.combine(order.map { finals[$0] ?? live[$0] ?? "" })
        closeSocket()
        armedUntil = Date().addingTimeInterval(Self.armFor)
        state.phase = .done; state.text = text; state.level = 0
        publish()
    }

    private func fail(_ f: Dictation.Failure, detail: String? = nil) {
        let active = state.phase == .connecting || state.phase == .listening || state.phase == .finishing
        listening = false
        closeSocket()
        if !active { state.session = Int(Date().timeIntervalSince1970 * 1000) }   // a new one, so the keyboard sees it
        state.phase = .failed; state.failure = f; state.detail = detail; state.level = 0
        publish()
    }

    // MARK: OpenAI (Realtime API, transcription session, over a WebSocket)

    private func connect(key: String, session: Int) {
        var r = URLRequest(url: URL(string: "wss://api.openai.com/v1/realtime?intent=transcription")!)
        r.setValue("Bearer \(key)", forHTTPHeaderField: "Authorization")
        let ws = URLSession.shared.webSocketTask(with: r)
        ws.maximumMessageSize = 4 << 20
        socket = ws
        ws.resume()
        send(json: Dictation.sessionUpdate)
        receive(ws, session: session)
    }

    private func receive(_ ws: URLSessionWebSocketTask, session: Int) {
        ws.receive { [weak self] result in
            DispatchQueue.main.async { MainActor.assumeIsolated {
                guard let self, self.socket === ws, self.state.session == session else { return }
                switch result {
                case .success(let m):
                    if case .string(let s) = m { self.handle(s) }
                    self.receive(ws, session: session)
                case .failure(let e):
                    guard self.state.phase == .connecting || self.state.phase == .listening || self.state.phase == .finishing else { return }
                    let code = (ws.response as? HTTPURLResponse)?.statusCode
                    if code == 401 || code == 403 { self.fail(.badKey) }
                    else if self.state.phase == .finishing { self.finish() }
                    else { self.fail(.network, detail: e.localizedDescription) }
                }
            } }
        }
    }

    private func handle(_ s: String) {
        guard let ev = Dictation.event(s) else { return }
        switch ev {
        case .ready:
            guard !ready else { return }
            ready = true
            if state.phase == .connecting { state.phase = .listening }
            for d in pending { send(audio: d) }
            pending = []
            if stopWhenReady { stopWhenReady = false; send(json: Self.commit) }
            publish()
        case .delta(let item, let text):
            if !order.contains(item) { order.append(item) }   // a delta can come after its item's commit
            live[item, default: ""] += text
            state.text = Dictation.combine(order.map { finals[$0] ?? live[$0] ?? "" })
            publish(throttled: true)
        case .committed(let item):
            committed.insert(item)
            if !order.contains(item) { order.append(item) }
        case .completed(let item, let text):
            if !order.contains(item) { order.append(item) }
            finals[item] = text
            if state.phase == .finishing, committed.allSatisfy({ finals[$0] != nil }) { finish() }
            else { state.text = Dictation.combine(order.map { finals[$0] ?? live[$0] ?? "" }); publish() }
        case .error(let code, let message):
            if code == "invalid_api_key" { fail(.badKey) }
            else if state.phase == .finishing { finish() }   // e.g. nothing in the buffer to commit
            else { fail(.server, detail: message) }
        }
    }

    static let commit = #"{"type":"input_audio_buffer.commit"}"#

    private func send(audio: Data) {
        send(json: #"{"type":"input_audio_buffer.append","audio":""# + audio.base64EncodedString() + #""}"#)
    }

    private func send(json: String) {
        socket?.send(.string(json)) { _ in }
    }

    private func closeSocket() {
        socket?.cancel(with: .normalClosure, reason: nil)
        socket = nil
        ready = false
        finishTimer?.invalidate(); finishTimer = nil
    }

    // MARK: the state file

    /// Writes the state for the keyboard and tells it. Level and live-text updates at most ~12 times a second.
    private func publish(throttled: Bool = false) {
        let now = Date()
        if throttled, now.timeIntervalSince(lastWrite) < 0.08 { return }
        lastWrite = now
        state.updated = now.timeIntervalSince1970
        Dictation.write(state)
        Dictation.post(Dictation.changed)
    }
}

/// The microphone's buffers as 24 kHz mono 16-bit PCM (what OpenAI takes), with their level. Runs on the audio thread.
final class AudioTap: @unchecked Sendable {
    var onAudio: (@Sendable (Data, Float) -> Void)?
    private var converter: AVAudioConverter?
    private let out = AVAudioFormat(commonFormat: .pcmFormatInt16, sampleRate: 24000, channels: 1, interleaved: true)!

    func prepare(from format: AVAudioFormat) { converter = AVAudioConverter(from: format, to: out) }

    func process(_ buffer: AVAudioPCMBuffer) {
        guard let converter, buffer.frameLength > 0 else { return }
        let capacity = AVAudioFrameCount(Double(buffer.frameLength) * out.sampleRate / buffer.format.sampleRate) + 32
        guard let o = AVAudioPCMBuffer(pcmFormat: out, frameCapacity: capacity) else { return }
        var given = false
        var error: NSError?
        converter.convert(to: o, error: &error) { _, status in
            if given { status.pointee = .noDataNow; return nil }
            given = true; status.pointee = .haveData; return buffer
        }
        guard error == nil, o.frameLength > 0, let p = o.int16ChannelData?[0] else { return }
        let n = Int(o.frameLength)
        var sum: Double = 0
        for i in 0..<n { let v = Double(p[i]) / 32768; sum += v * v }
        let db = 20 * log10(max(sqrt(sum / Double(n)), 1e-6))
        let level = Float(min(max((db + 55) / 45, 0), 1))   // -55 dB silent, -10 dB loud
        onAudio?(Data(bytes: p, count: n * 2), level)
    }
}
