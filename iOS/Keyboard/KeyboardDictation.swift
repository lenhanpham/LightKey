import UIKit

/// The keyboard's side of voice input (Shared/Dictation.swift). The mic asks the app whether its microphone is
/// ready (ping); if it answers (pong) the keyboard says start, otherwise it opens the app, which starts listening.
/// The app's state file drives the panel; the final text goes in once per dictation.
final class KeyboardDictation {
    enum Show: Equatable {
        case hidden
        case needsFullAccess
        case waiting                         // asked the app, waiting for an answer
        case opening                         // opened the LightKey app
        case live(text: String, level: Float, connecting: Bool)
        case finishing(String)
        case failed(String, openApp: Bool)
        case offer(String)                   // finished in the app while typing somewhere else: Insert or Cancel
    }

    /// A dictation the app is running is picked up only while it's fresh (the app writes ~10 times a second).
    static let heartbeat: TimeInterval = 15
    /// One finished in the app waits this long for the keyboard to come back.
    static let keepDone: TimeInterval = 120
    /// The app answered but hasn't started: give up after this.
    static let startTimeout: TimeInterval = 6
    /// Still on "Opening LightKey…" this long: the app didn't open.
    static let openTimeout: TimeInterval = 30

    var onShow: ((Show) -> Void)?
    var onInsert: ((String) -> Void)?
    var openApp: (() -> Void)?
    /// For tests: the clock, Darwin posts, and the state file.
    var now: () -> Date = Date.init
    var post: (String) -> Void = Dictation.post
    var read: () -> Dictation.State? = { Dictation.read() }
    /// Tells the app the request is really from this keyboard (Dictation.request).
    var request: () -> Void = { Dictation.request() }
    /// The text field being typed in (the proxy's documentIdentifier). iOS may give the same field a new one when the
    /// keyboard comes back (the simulator does): then the text is offered rather than typed in.
    var document: () -> String? = { nil }
    var inserted: Int {
        get { UserDefaults.standard.integer(forKey: "dictationInserted") }
        set { UserDefaults.standard.set(newValue, forKey: "dictationInserted") }
    }
    /// The field the mic was tapped in (kept across keyboards: iOS makes a new one after the app switch).
    var origin: String? {
        get { UserDefaults.standard.string(forKey: "dictationOrigin") }
        set { UserDefaults.standard.set(newValue, forKey: "dictationOrigin") }
    }

    private(set) var show: Show = .hidden { didSet { if show != oldValue { onShow?(show) } } }
    private let darwin = DarwinObserver()
    private var session = 0          // the dictation on the panel
    private var known = 0            // the newest session seen before asking for a new one
    private var asking = false       // pinged, no pong yet
    private var requested = false    // asked the app to start: Cancel must reach it even before its first state
    private var offered = 0          // the finished dictation on offer
    private var lastUpdate = Date.distantPast
    private var timer: Timer?

    init(observe: Bool = true) {
        guard observe else { return }
        darwin.observe(Dictation.pong) { [weak self] in self?.appReady() }
        darwin.observe(Dictation.changed) { [weak self] in self?.changed() }
    }
    deinit { timer?.invalidate() }

    // MARK: the user

    func tapMic(fullAccess: Bool) {
        guard fullAccess else { show = .needsFullAccess; return }
        origin = document()
        known = read()?.session ?? 0
        session = 0
        asking = true
        show = .waiting
        post(Dictation.ping)
        after(0.4) { [weak self] in
            guard let self, self.asking else { return }
            self.asking = false
            self.show = .opening
            self.requested = true
            self.request()
            self.openApp?()   // the app starts listening as it opens; we pick it up when the keyboard is back
            self.lastUpdate = self.now()
            self.watch()      // still here after openTimeout: it didn't open
        }
    }

    /// The failed panel's Open LightKey (no key, no microphone): the app opens on what to fix.
    func openAppNow() {
        close()
        request()
        openApp?()
    }

    func done() {
        if case .offer(let t) = show { inserted = offered; onInsert?(t); close(); return }
        guard session != 0 else { close(); return }
        post(Dictation.stop)
        if case .live(let t, _, _) = show { show = .finishing(t) }
        lastUpdate = now()
    }

    func cancel() {
        if case .offer = show { inserted = offered }   // thrown away: it doesn't come back
        if session != 0 { inserted = session }         // even if the app finishes it before it hears Cancel
        if session != 0 || requested { post(Dictation.cancel) }
        close()
    }

    func close() {
        asking = false; requested = false; session = 0; offered = 0
        timer?.invalidate(); timer = nil
        show = .hidden
    }

    // MARK: the app

    /// The app answered the ping: its microphone is ready.
    func appReady() {
        guard asking else { return }
        asking = false
        requested = true
        request()
        post(Dictation.start)
        lastUpdate = now()
        watch()
    }

    func changed() {
        guard let s = read() else { return }
        apply(s)
    }

    /// The keyboard came up (a new controller each time): a dictation the app is running shows again (the mic opened
    /// the app, which started listening, and the user came back). One finished in the app goes in when this is the
    /// field the mic was tapped in; in another field it's offered (Insert / Cancel), never typed in by surprise.
    func resume() {
        guard let s = read(), s.session != inserted, s.phase != .idle else { return }
        let age = now().timeIntervalSince1970 - s.updated
        if s.phase == .done {
            guard age < Self.keepDone, !s.text.isEmpty else { return }
            known = s.session
            if let o = origin, o == document() { session = s.session; apply(s) }
            else { offered = s.session; show = .offer(s.text) }
            return
        }
        guard age < Self.heartbeat else { return }
        known = s.session
        session = s.session
        watch()
        apply(s)
    }

    func apply(_ s: Dictation.State) {
        if session == 0 {   // the first state of the dictation asked for
            guard s.session != known, s.session != inserted else { return }
            switch show { case .waiting, .opening: break; default: return }
            session = s.session
            watch()
        }
        guard s.session == session else { return }
        lastUpdate = now()
        switch s.phase {
        case .connecting, .listening:
            show = .live(text: s.text, level: s.level, connecting: s.phase == .connecting)
        case .finishing:
            show = .finishing(s.text)
        case .done:
            if s.session != inserted {
                inserted = s.session
                if !s.text.isEmpty { onInsert?(s.text) }
            }
            close()
        case .failed:
            show = .failed(DictationText.failure(s.failure, detail: s.detail), openApp: s.failure == .noKey || s.failure == .badKey || s.failure == .noMic)
            session = 0; timer?.invalidate(); timer = nil
        case .idle:
            close()
        }
    }

    /// While the panel shows a dictation: tell the app we're still here, and notice if it's gone quiet.
    private func watch() {
        timer?.invalidate()
        timer = Timer.scheduledTimer(withTimeInterval: 2, repeats: true) { [weak self] _ in self?.tick() }
    }

    func tick() {
        guard session != 0 || show == .waiting || show == .opening else { timer?.invalidate(); timer = nil; return }
        post(Dictation.alive)
        let quiet = now().timeIntervalSince(lastUpdate)
        switch show {
        case .live where quiet > 4, .finishing where quiet > 12, .waiting where quiet > Self.startTimeout:
            show = .failed(String(localized: "Mất kết nối với ứng dụng LightKey. Chạm micro để thử lại."), openApp: false)
            if requested { post(Dictation.cancel) }   // in case the app starts after all
            session = 0; requested = false; timer?.invalidate(); timer = nil
        case .opening where quiet > Self.openTimeout:   // no cancel: if the app is listening after all, it's the user's
            show = .failed(String(localized: "Không mở được ứng dụng LightKey. Chạm micro để thử lại."), openApp: false)
            requested = false; timer?.invalidate(); timer = nil
        default: break
        }
    }

    private func after(_ s: TimeInterval, _ f: @escaping () -> Void) { DispatchQueue.main.asyncAfter(deadline: .now() + s, execute: f) }
}

/// Over the whole keyboard while dictating (like the proofread preview): what's heard so far, a level meter, and
/// Cancel / Done where the bottom row of keys is.
final class DictationPanel: UIView {
    var onDone: (() -> Void)?
    var onCancel: (() -> Void)?
    var onOpenApp: (() -> Void)?
    var dark = false { didSet { restyle() } }
    private let title = UILabel()
    private let text = UITextView()
    private let meter = MeterView()
    private let cancel = UIButton(type: .system)
    private let done = UIButton(type: .system)
    private var show: KeyboardDictation.Show = .hidden
    private var openApp = false

    override init(frame: CGRect) {
        super.init(frame: frame)
        title.font = .systemFont(ofSize: 13, weight: .semibold)
        text.isEditable = false; text.isSelectable = false
        text.backgroundColor = .clear
        text.textContainerInset = .zero; text.textContainer.lineFragmentPadding = 0
        text.font = .systemFont(ofSize: 20)
        for b in [cancel, done] { b.titleLabel?.font = .systemFont(ofSize: 17, weight: .semibold); b.layer.cornerRadius = 8.5; b.layer.cornerCurve = .continuous }
        cancel.accessibilityIdentifier = "dictation.cancel"; done.accessibilityIdentifier = "dictation.done"
        cancel.addTarget(self, action: #selector(tapCancel), for: .touchUpInside)
        done.addTarget(self, action: #selector(tapDone), for: .touchUpInside)
        [title, text, meter, cancel, done].forEach(addSubview)
        restyle()
    }
    required init?(coder: NSCoder) { fatalError() }

    func set(_ s: KeyboardDictation.Show) {
        show = s
        restyle()
        if text.contentSize.height > text.bounds.height {   // the newest words in view
            text.setContentOffset(CGPoint(x: 0, y: text.contentSize.height - text.bounds.height), animated: false)
        }
    }

    override func layoutSubviews() {
        super.layoutSubviews()
        // the buttons sit where the bottom row of keys is (as in ProofreadPanel)
        let W = bounds.width, compact = traitCollection.verticalSizeClass == .compact, M: CGFloat = 16
        let side = KeyboardView.side(W, compactHeight: compact), gap = KeyboardView.gap(W, compactHeight: compact)
        let wide = KeyboardView.wide(W, compactHeight: compact), tall = KeyboardView.tall(W, compactHeight: compact)
        let bh: CGFloat = wide ? 49.4 : tall ? 45 : 43, bottom: CGFloat = wide ? 3 : tall ? 5.67 : 3
        let by = bounds.height - bh - bottom
        title.frame = CGRect(x: M, y: 14, width: W - 2 * M - 90, height: 18)
        meter.frame = CGRect(x: W - M - 84, y: 10, width: 84, height: 26)
        text.frame = CGRect(x: M, y: 42, width: W - 2 * M, height: max(0, by - 54))
        let bw = (W - 2 * side - gap) / 2
        cancel.frame = CGRect(x: side, y: by, width: bw, height: bh)
        done.frame = CGRect(x: side + bw + gap, y: by, width: bw, height: bh)
    }

    private func restyle() {
        let fg: UIColor = dark ? .white : .black
        let brand = dark ? UIColor(red: 0.62, green: 0.60, blue: 1, alpha: 1) : UIColor(red: 0.31, green: 0.27, blue: 0.90, alpha: 1)
        title.textColor = dark ? UIColor(white: 1, alpha: 0.6) : UIColor(white: 0, alpha: 0.5)
        cancel.backgroundColor = dark ? UIColor(white: 1, alpha: 0.165) : UIColor(red: 0.992, green: 1, blue: 1, alpha: 0.99)
        cancel.setTitleColor(fg, for: .normal)
        done.backgroundColor = brand
        done.setTitleColor(.white, for: .normal)
        meter.color = brand
        var body = "", placeholder = false, heading = "", doneTitle = String(localized: "dictation.done", defaultValue: "Xong"), doneOn = true, meterOn = false
        openApp = false
        switch show {
        case .hidden: break
        case .needsFullAccess:
            heading = String(localized: "Cần Truy cập đầy đủ")
            body = String(localized: "Để nói thay vì gõ, bật Cho phép Truy cập đầy đủ: Cài đặt › LightKey › Bàn phím. Bàn phím không bao giờ gửi chữ bạn gõ ra khỏi máy.")
            doneTitle = String(localized: "Đóng")
        case .waiting:
            heading = String(localized: "Đang bật micro…"); body = String(localized: "Hãy nói…"); placeholder = true; doneOn = false
        case .opening:
            heading = String(localized: "Đang mở LightKey…")
            body = String(localized: "LightKey mở ra để bật micro. Chạm ◀ ở góc trên bên trái để quay lại đây và nói.")
            doneOn = false
        case .live(let t, let level, let connecting):
            heading = connecting ? String(localized: "Đang kết nối…") : String(localized: "Đang nghe")
            body = t.isEmpty ? String(localized: "Hãy nói…") : t; placeholder = t.isEmpty
            meterOn = true; meter.push(level)
        case .finishing(let t):
            heading = String(localized: "Đang hoàn tất…"); body = t; doneOn = false
        case .offer(let t):
            heading = String(localized: "Chữ bạn vừa nói"); body = t
            doneTitle = String(localized: "Chèn")
        case .failed(let m, let open):
            heading = String(localized: "Chưa nghe được"); body = m
            openApp = open
            doneTitle = open ? String(localized: "Mở LightKey") : String(localized: "Đóng")
        }
        title.text = "🎙 " + heading.uppercased()
        text.text = body
        text.textColor = placeholder ? fg.withAlphaComponent(0.4) : fg
        text.font = .systemFont(ofSize: body.count > 140 ? 17 : 20)
        meter.isHidden = !meterOn
        done.setTitle(doneTitle, for: .normal)
        done.isEnabled = doneOn
        done.alpha = doneOn ? 1 : 0.5
        cancel.setTitle(String(localized: "Huỷ"), for: .normal)
        let alone: Bool = { if case .failed = show { return !openApp }; return show == .needsFullAccess }()
        cancel.isHidden = alone   // just one button: Close
    }

    @objc private func tapCancel() { onCancel?() }
    @objc private func tapDone() {
        switch show {
        case .needsFullAccess: onCancel?()
        case .failed: if openApp { onOpenApp?() } else { onCancel?() }
        default: onDone?()
        }
    }
}

/// The last ~1.5 s of the microphone's level as bars.
final class MeterView: UIView {
    var color: UIColor = .systemIndigo { didSet { setNeedsDisplay() } }
    private var levels = [Float](repeating: 0, count: 14)
    override init(frame: CGRect) { super.init(frame: frame); isOpaque = false; backgroundColor = .clear }
    required init?(coder: NSCoder) { fatalError() }
    func push(_ l: Float) { levels.removeFirst(); levels.append(l); setNeedsDisplay() }
    override func draw(_ rect: CGRect) {
        let n = levels.count, w: CGFloat = 3, step = bounds.width / CGFloat(n)
        color.setFill()
        for (i, l) in levels.enumerated() {
            let h = max(3, CGFloat(l) * bounds.height)
            UIBezierPath(roundedRect: CGRect(x: CGFloat(i) * step + (step - w) / 2, y: (bounds.height - h) / 2, width: w, height: h), cornerRadius: w / 2).fill()
        }
    }
}
