import XCTest
import UIKit

/// Voice input (Shared/Dictation.swift, Keyboard/KeyboardDictation.swift): OpenAI's events, the state file, and the
/// keyboard's side of the conversation with the app, with the Darwin posts and the state file faked.
final class DictationTests: XCTestCase {
    override func setUp() {
        super.setUp()
        UserDefaults.standard.removeObject(forKey: "dictationInserted")
        UserDefaults.standard.removeObject(forKey: "dictationOrigin")
    }

    // MARK: OpenAI's server events (the Realtime API's transcription session; examples from OpenAI's guide)

    func testEvents() {
        XCTAssertEqual(Dictation.event(#"{"type":"session.updated","session":{"type":"transcription"}}"#), .ready)
        XCTAssertEqual(Dictation.event(#"{"type":"conversation.item.input_audio_transcription.delta","item_id":"item_003","content_index":0,"delta":"Hello,"}"#),
                       .delta(item: "item_003", text: "Hello,"))
        XCTAssertEqual(Dictation.event(#"{"type":"conversation.item.input_audio_transcription.completed","item_id":"item_003","content_index":0,"transcript":"Hello, how are you?"}"#),
                       .completed(item: "item_003", text: "Hello, how are you?"))
        XCTAssertEqual(Dictation.event(#"{"type":"input_audio_buffer.committed","item_id":"item_003"}"#), .committed("item_003"))
        XCTAssertEqual(Dictation.event(#"{"type":"error","error":{"type":"invalid_request_error","code":"invalid_api_key","message":"Incorrect API key"}}"#),
                       .error(code: "invalid_api_key", message: "Incorrect API key"))
        XCTAssertNil(Dictation.event(#"{"type":"session.created"}"#))
        XCTAssertNil(Dictation.event("not json"))
    }

    /// What the app sends first: the transcription model, Vietnamese and English, no turn detection.
    func testSessionSettings() throws {
        let s = Dictation.sessionUpdate
        let o = try XCTUnwrap(JSONSerialization.jsonObject(with: Data(s.utf8)) as? [String: Any])
        XCTAssertEqual(o["type"] as? String, "session.update")
        let session = try XCTUnwrap(o["session"] as? [String: Any])
        XCTAssertEqual(session["type"] as? String, "transcription")
        let input = try XCTUnwrap((session["audio"] as? [String: Any])?["input"] as? [String: Any])
        XCTAssertEqual((input["format"] as? [String: Any])?["rate"] as? Int, 24000)
        XCTAssertEqual((input["transcription"] as? [String: Any])?["model"] as? String, "gpt-live-transcribe")
        XCTAssertEqual((input["transcription"] as? [String: Any])?["languages"] as? [String], ["vi", "en"])
        XCTAssertTrue(input["turn_detection"] is NSNull)
    }

    func testCombineTurns() {
        // OpenAI's turns start with a space: joining them as they come gave "feature to  the Viki app"
        XCTAssertEqual(Dictation.combine(["Let's add a feature to", " the LightKey app", "", "  "]), "Let's add a feature to the LightKey app")
        XCTAssertEqual(Dictation.combine([" Let's add a feature to  the LightKey app\n"]), "Let's add a feature to the LightKey app")
        XCTAssertEqual(Dictation.combine([" Chiều nay"]), "Chiều nay")
        XCTAssertEqual(Dictation.combine([]), "")
    }

    func testJoined() {
        XCTAssertEqual(Dictation.joined("Xin chào.", after: ""), "Xin chào.")
        XCTAssertEqual(Dictation.joined("Xin chào.", after: "Hello"), " Xin chào.")
        XCTAssertEqual(Dictation.joined(" Xin chào. ", after: "Hello "), "Xin chào.")
        XCTAssertEqual(Dictation.joined("Xin chào", after: "line\n"), "Xin chào")
        XCTAssertEqual(Dictation.joined("Xin chào", after: "say (\u{201C}"), "Xin chào")
        XCTAssertEqual(Dictation.joined("   ", after: "Hello"), "")
    }

    func testStateFileRoundTrip() {
        let url = FileManager.default.temporaryDirectory.appendingPathComponent("dictation-\(UUID()).json")
        let s = Dictation.State(session: 42, phase: .listening, text: "xin chào", level: 0.5, failure: nil, detail: nil, updated: 1000)
        Dictation.write(s, to: url)
        XCTAssertEqual(Dictation.read(from: url), s)
        try? FileManager.default.removeItem(at: url)
    }

    // MARK: the keyboard's side

    private final class FakeApp {
        var posts: [String] = []
        var requests = 0
        var state: Dictation.State?
        var clock = Date(timeIntervalSince1970: 1_000_000)
        var field = "field-A"   // the text field being typed in
    }

    private func make(_ app: FakeApp) -> (KeyboardDictation, () -> [KeyboardDictation.Show], () -> [String]) {
        let d = KeyboardDictation(observe: false)
        var shows: [KeyboardDictation.Show] = [], inserted: [String] = []
        d.post = { app.posts.append($0) }
        d.request = { app.requests += 1 }
        d.document = { app.field }
        d.read = { app.state }
        d.now = { app.clock }
        d.onShow = { shows.append($0) }
        d.onInsert = { inserted.append($0) }
        return (d, { shows }, { inserted })
    }

    private func state(_ session: Int, _ phase: Dictation.Phase, _ text: String = "", _ app: FakeApp, failure: Dictation.Failure? = nil) -> Dictation.State {
        Dictation.State(session: session, phase: phase, text: text, level: 0.3, failure: failure, detail: nil, updated: app.clock.timeIntervalSince1970)
    }

    func testWithoutFullAccessItSaysSo() {
        let app = FakeApp()
        let (d, _, _) = make(app)
        d.tapMic(fullAccess: false)
        XCTAssertEqual(d.show, .needsFullAccess)
        XCTAssertEqual(app.posts, [])
    }

    /// The app's microphone is ready: ping, pong, start; live text; Done; the final text goes in once.
    func testReadyAppDictatesAndTheTextGoesInOnce() {
        let app = FakeApp()
        app.state = state(1, .done, "earlier", app)
        let (d, _, inserted) = make(app)
        d.tapMic(fullAccess: true)
        XCTAssertEqual(d.show, .waiting)
        XCTAssertEqual(app.posts, [Dictation.ping])
        d.appReady()
        XCTAssertEqual(app.posts, [Dictation.ping, Dictation.start])
        XCTAssertEqual(app.requests, 1)              // written before start: the app only starts for a fresh one
        d.apply(state(1, .done, "earlier", app))   // the old dictation's state: not ours
        XCTAssertEqual(d.show, .waiting)
        d.apply(state(2, .connecting, "", app))
        XCTAssertEqual(d.show, .live(text: "", level: 0.3, connecting: true))
        d.apply(state(2, .listening, "xin chào", app))
        XCTAssertEqual(d.show, .live(text: "xin chào", level: 0.3, connecting: false))
        d.done()
        XCTAssertEqual(app.posts.last, Dictation.stop)
        XCTAssertEqual(d.show, .finishing("xin chào"))
        let final = state(2, .done, "Xin chào các bạn.", app)
        d.apply(final)
        XCTAssertEqual(inserted(), ["Xin chào các bạn."])
        XCTAssertEqual(d.show, .hidden)
        app.state = final
        d.apply(final); d.resume()                  // again, or in the next keyboard: not twice
        XCTAssertEqual(inserted(), ["Xin chào các bạn."])
    }

    /// No answer from the app: the keyboard opens it (it starts listening as it opens).
    func testNoAnswerOpensTheApp() {
        let app = FakeApp()
        let (d, _, _) = make(app)
        var opened = 0
        d.openApp = { opened += 1 }
        d.tapMic(fullAccess: true)
        XCTAssertEqual(opened, 0, "not before the app had its chance to answer")
        // poll instead of a fixed 0.6 s sleep: the keyboard's 0.4 s timer can fire late on a busy CI simulator
        let end = Date().addingTimeInterval(TestTiming.asyncAnswer)
        while opened == 0 && Date() < end { RunLoop.main.run(until: Date().addingTimeInterval(0.02)) }
        XCTAssertEqual(opened, 1)
        XCTAssertEqual(app.requests, 1)
        XCTAssertEqual(d.show, .opening)
        d.appReady()   // a late pong changes nothing
        XCTAssertFalse(app.posts.contains(Dictation.start))
        app.clock = app.clock.addingTimeInterval(KeyboardDictation.openTimeout + 1); d.tick()   // it never opened
        if case .failed(_, let open) = d.show { XCTAssertFalse(open) } else { XCTFail("\(d.show)") }
        XCTAssertFalse(app.posts.contains(Dictation.cancel))
    }

    /// Back from the app that opened and is listening: a new keyboard picks the dictation up; a stale one doesn't.
    func testANewKeyboardPicksUpTheRunningDictation() {
        let app = FakeApp()
        app.state = state(5, .listening, "đang nói", app)
        let (d, _, _) = make(app)
        d.resume()
        XCTAssertEqual(d.show, .live(text: "đang nói", level: 0.3, connecting: false))

        let app2 = FakeApp()
        app2.state = state(6, .listening, "old", app2)
        app2.clock = app2.clock.addingTimeInterval(20)
        let (d2, _, _) = make(app2)
        d2.resume()
        XCTAssertEqual(d2.show, .hidden)
    }

    /// Done in the app (its own Done button): the keyboard that comes back in the same field types it in, even a
    /// minute later; after 2 minutes it's gone (the app's Copy still has it).
    func testDoneInTheAppGoesInWhenTheKeyboardIsBack() {
        let app = FakeApp()
        app.state = state(7, .done, "Hẹn gặp lại.", app)
        app.clock = app.clock.addingTimeInterval(60)
        let (d, _, inserted) = make(app)
        d.origin = "field-A"
        d.resume()
        XCTAssertEqual(inserted(), ["Hẹn gặp lại."])
        XCTAssertEqual(d.show, .hidden)

        let app2 = FakeApp()
        app2.state = state(70, .done, "cũ", app2)
        app2.clock = app2.clock.addingTimeInterval(KeyboardDictation.keepDone + 1)
        let (d2, _, inserted2) = make(app2)
        d2.origin = "field-A"
        d2.resume()
        XCTAssertEqual(inserted2(), [])
        XCTAssertEqual(d2.show, .hidden)
    }

    /// Finished in the app, but the keyboard came back in another field: offered, never typed in by surprise.
    func testDoneInAnotherFieldIsOffered() {
        let app = FakeApp()
        app.state = state(12, .done, "Gửi chị Lan.", app)
        let (d, _, inserted) = make(app)
        d.origin = "field-A"; app.field = "field-B"
        d.resume()
        XCTAssertEqual(d.show, .offer("Gửi chị Lan."))
        XCTAssertEqual(inserted(), [])
        d.done()                                   // Insert
        XCTAssertEqual(inserted(), ["Gửi chị Lan."])
        XCTAssertEqual(d.show, .hidden)
        d.resume()                                 // once
        XCTAssertEqual(inserted(), ["Gửi chị Lan."])

        app.state = state(13, .done, "Bỏ đi.", app)
        d.resume()
        XCTAssertEqual(d.show, .offer("Bỏ đi."))
        d.cancel()                                 // thrown away: not offered again
        d.resume()
        XCTAssertEqual(d.show, .hidden)
        XCTAssertEqual(inserted(), ["Gửi chị Lan."])
    }

    /// A new identifier can't prove it's the same field (not even the same text before the cursor: two fields can
    /// both say "Hello"), so it's asked.
    func testANewIdentifierIsAsked() {
        let app = FakeApp()
        let (d, _, inserted) = make(app)
        d.tapMic(fullAccess: true)                  // remembers the field
        d.close()
        app.field = "field-A2"
        app.state = state(14, .done, "Xin chào.", app)
        d.resume()
        XCTAssertEqual(d.show, .offer("Xin chào."))
        XCTAssertEqual(inserted(), [])
    }

    /// Cancel right after start, before the app's first state: the app still hears it (it would keep sending audio).
    func testCancelBeforeTheFirstState() {
        let app = FakeApp()
        let (d, _, _) = make(app)
        d.tapMic(fullAccess: true)
        d.appReady()
        d.cancel()
        XCTAssertEqual(app.posts.last, Dictation.cancel)
        XCTAssertEqual(d.show, .hidden)
    }

    /// The app answered but never started (gone right after): the panel doesn't wait forever.
    func testTheAppNotStartingIsNoticed() {
        let app = FakeApp()
        let (d, _, _) = make(app)
        d.tapMic(fullAccess: true)
        d.appReady()
        app.clock = app.clock.addingTimeInterval(3); d.tick()
        XCTAssertEqual(d.show, .waiting)
        app.clock = app.clock.addingTimeInterval(KeyboardDictation.startTimeout); d.tick()
        if case .failed(_, let open) = d.show { XCTAssertFalse(open) } else { XCTFail("\(d.show)") }
        XCTAssertEqual(app.posts.last, Dictation.cancel)   // in case it starts after all
    }

    /// Only a fresh request from the keyboard starts the app's microphone, and it's used once.
    func testTheRequestStamp() {
        let url = FileManager.default.temporaryDirectory.appendingPathComponent("dictation-request-test")
        let t = Date(timeIntervalSince1970: 2_000_000)
        Dictation.request(at: url, now: t)
        XCTAssertTrue(Dictation.takeRequest(at: url, now: t.addingTimeInterval(1)))
        XCTAssertFalse(Dictation.takeRequest(at: url, now: t.addingTimeInterval(1)))   // used up
        Dictation.request(at: url, now: t)
        XCTAssertFalse(Dictation.takeRequest(at: url, now: t.addingTimeInterval(60)))  // too old
        XCTAssertFalse(Dictation.takeRequest(at: nil))
        try? FileManager.default.removeItem(at: url)
    }

    func testCancel() {
        let app = FakeApp()
        app.state = state(8, .listening, "abc", app)
        let (d, _, inserted) = make(app)
        d.resume()
        d.cancel()
        XCTAssertEqual(app.posts.last, Dictation.cancel)
        XCTAssertEqual(d.show, .hidden)
        d.apply(state(8, .idle, "", app))
        XCTAssertEqual(inserted(), [])
    }

    /// Cancel while finishing, and the app finishes before it hears it: the text never goes in.
    func testCancelWhileFinishing() {
        let app = FakeApp()
        app.state = state(15, .listening, "abc", app)
        let (d, _, inserted) = make(app)
        d.origin = "field-A"
        d.resume()
        d.done()
        XCTAssertEqual(d.show, .finishing("abc"))
        d.cancel()
        app.state = state(15, .done, "Abc.", app)
        d.resume()                                 // back in the same field
        XCTAssertEqual(inserted(), [])
        XCTAssertEqual(d.show, .hidden)
    }

    /// The app went quiet (killed, crashed): after 4 s without a word from it the panel says so.
    func testTheAppGoingQuietIsNoticed() {
        let app = FakeApp()
        app.state = state(9, .listening, "abc", app)
        let (d, _, _) = make(app)
        d.resume()
        app.clock = app.clock.addingTimeInterval(2); d.tick()
        if case .live = d.show {} else { XCTFail("still live after 2 s") }
        XCTAssertEqual(app.posts.last, Dictation.alive)
        app.clock = app.clock.addingTimeInterval(3); d.tick()
        if case .failed(_, let open) = d.show { XCTAssertFalse(open) } else { XCTFail("\(d.show)") }
    }

    func testNoKeyOffersToOpenTheApp() {
        let app = FakeApp()
        let (d, _, _) = make(app)
        d.tapMic(fullAccess: true)
        d.appReady()
        d.apply(state(10, .failed, "", app, failure: .noKey))
        if case .failed(_, let open) = d.show { XCTAssertTrue(open) } else { XCTFail("\(d.show)") }
    }

    // MARK: the keyboard

    /// The text goes in after what was typed, a space between; the panel covers the keys and goes away after.
    func testTheTextGoesInAfterTheTypedText() {
        let vc = KeyboardViewController()
        let p = CursorProxy()
        vc.proxy = p
        vc.loadViewIfNeeded()
        vc.view.frame = CGRect(x: 0, y: 0, width: 402, height: 300)
        vc.view.layoutIfNeeded()
        vc.viewWillAppear(false)
        vc.setLanguageForTests(0)
        let sender = KeyboardView()
        for ch in "hello" { vc.keyboard(sender, didTap: .char(String(ch))) }
        let app = FakeApp()
        let d = vc.makeDictation()
        d.post = { app.posts.append($0) }
        d.read = { app.state }
        d.now = { app.clock }
        app.state = state(11, .listening, "xin", app)
        d.resume()
        XCTAssertNotNil(vc.dictationPanelForTests)
        XCTAssertTrue(vc.keyboardViewForTests.isHidden)
        d.apply(state(11, .done, "Xin chào.", app))
        XCTAssertEqual(p.text, "Hello Xin chào.")   // (auto-capitalized at the start)
        XCTAssertNil(vc.dictationPanelForTests)
        XCTAssertFalse(vc.keyboardViewForTests.isHidden)
    }

    /// The mic sits at the strip's right end when voice input is on, and turns the strip on.
    func testMicInTheStrip() {
        KeyboardView.dictationOn = true; KeyboardView.barOn = true
        defer { KeyboardView.dictationOn = false; KeyboardView.barOn = false }
        let kb = KeyboardView(frame: CGRect(x: 0, y: 0, width: 402, height: KeyboardView.keyboardHeight(compactHeight: false, width: 402)))
        kb.layoutIfNeeded()
        XCTAssertFalse(kb.micButton.isHidden)
        XCTAssertEqual(kb.micButton.frame.maxX, 402 - KeyboardView.side(402, compactHeight: false), accuracy: 0.5)
        XCTAssertLessThanOrEqual(kb.bar.frame.maxX, kb.micButton.frame.minX + 0.5)
        KeyboardView.dictationOn = false
        kb.setNeedsLayout(); kb.layoutIfNeeded()
        XCTAssertTrue(kb.micButton.isHidden)
    }
}
