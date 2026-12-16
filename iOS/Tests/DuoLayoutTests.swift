import XCTest
import UIKit

/// The iPhone Duo's keyboard against Apple's, measured on the Duo simulator (iOS 27.2, dictation off) in screen
/// points, and on Tony's Duo for the heights. iOS gives a keyboard a window 7 pt in from each side upright and 75 pt
/// sideways, so Apple's numbers are moved by that much into ours.
final class DuoLayoutTests: XCTestCase {
    override func setUp() {
        super.setUp()
        KeyboardView.barOn = true; KeyboardView.langStyle = 1; KeyboardView.splitPref = false
    }
    override func tearDown() {
        DuoLayout.screenForTests = nil; KeyboardView.splitPref = false; KeyboardView.barOn = false
        super.tearDown()
    }

    struct Posture {
        let name: String, screen: CGSize, offset: CGFloat, width: CGFloat
        let q: CGFloat, key: CGFloat, a: CGFloat, z: CGFloat, shift: CGFloat, deleteRight: CGFloat
        let bottom: [(CGFloat, CGFloat)]   // 123, globe, emoji, space, return: x and width
        let radius: CGFloat
        let accuracy: CGFloat
    }
    static let postures = [
        Posture(name: "folded upright", screen: CGSize(width: 466, height: 678), offset: 7, width: 452,
                q: 6.7, key: 40, a: 29.3, z: 75.3, shift: 53.7, deleteRight: 459.7,
                bottom: [(6.7, 39.7), (52.3, 40), (98.3, 40), (144.3, 223.3), (373.7, 86)], radius: 10.9, accuracy: 0.8),
        Posture(name: "folded sideways", screen: CGSize(width: 678, height: 466), offset: 75, width: 528,
                q: 80, key: 45.5, a: 106.3, z: 158.7, shift: 61.3, deleteRight: 598,
                bottom: [(80, 45.7), (132.7, 45.3), (185, 45.7), (237.7, 255.3), (500, 98)], radius: 12.8, accuracy: 0.6),
        Posture(name: "open upright", screen: CGSize(width: 669, height: 951), offset: 7, width: 655,
                q: 18, key: 55.3, a: 50, z: 114.3, shift: 74.3, deleteRight: 651,
                bottom: [(18, 51), (78, 51), (138, 51), (198, 333), (540, 111)], radius: 12.6, accuracy: 0.6),
        Posture(name: "open sideways", screen: CGSize(width: 951, height: 669), offset: 75, width: 801,
                q: 85, key: 69, a: 124.7, z: 203.7, shift: 92.7, deleteRight: 866,
                bottom: [(85, 64), (159, 64), (233, 63.7), (306.7, 411.3), (728, 138)], radius: 12.5, accuracy: 0.6),
    ]

    /// Apple's bottom row with 123 half a key wider (Tony kept hitting the globe, build 78): the globe, emoji and the
    /// space bar's start move right by half the row's pitch, the space bar is that much shorter. Return stays.
    static func widened(_ apple: [(CGFloat, CGFloat)]) -> [(CGFloat, CGFloat)] {
        let half = (apple[1].0 - apple[0].0) / 2
        return apple.enumerated().map { i, k in
            switch i {
            case 0: return (k.0, k.1 + half)
            case 1, 2: return (k.0 + half, k.1)
            case 3: return (k.0 + half, k.1 - half)
            default: return k
            }
        }
    }

    private func keyboard(_ p: Posture, field: UIKeyboardType = .default) -> KeyboardView {
        DuoLayout.screenForTests = p.screen
        let kb = KeyboardView(frame: CGRect(x: 0, y: 0, width: p.width, height: KeyboardView.keyboardHeight(compactHeight: false, width: p.width)))
        kb.showsGlobe = true
        kb.fieldType = field
        kb.layoutIfNeeded()
        return kb
    }
    private func frame(_ kb: KeyboardView, _ kind: KeyKind) -> CGRect? { kb.capFramesForTests.first { $0.kind == kind }?.frame }
    private func row(_ kb: KeyboardView, at y: CGFloat) -> [(kind: KeyKind, frame: CGRect)] {
        kb.capFramesForTests.filter { abs($0.frame.minY - y) < 1 }.sorted { $0.frame.minX < $1.frame.minX }
    }

    func testEveryPostureMatchesApple() throws {
        for p in Self.postures {
            let kb = keyboard(p)
            let d = try XCTUnwrap(DuoLayout.current(width: p.width), p.name)
            func near(_ v: CGFloat, _ screen: CGFloat, _ what: String) { XCTAssertEqual(v + p.offset, screen, accuracy: p.accuracy, "\(p.name): \(what)") }
            func size(_ v: CGFloat, _ want: CGFloat, _ what: String) { XCTAssertEqual(v, want, accuracy: p.accuracy, "\(p.name): \(what)") }
            let q = try XCTUnwrap(frame(kb, .char("q"))), a = try XCTUnwrap(frame(kb, .char("a"))), z = try XCTUnwrap(frame(kb, .char("z")))
            near(q.minX, p.q, "q"); size(q.width, p.key, "letter width"); near(a.minX, p.a, "a"); near(z.minX, p.z, "z")
            let shift = try XCTUnwrap(frame(kb, .shift)), del = try XCTUnwrap(frame(kb, .backspace))
            size(shift.width, p.shift, "shift"); size(del.width, p.shift, "delete"); near(del.maxX, p.deleteRight, "delete's right edge")
            let bottom = row(kb, at: q.minY + 3 * d.pitch)
            XCTAssertEqual(bottom.map(\.kind), [.layer(.numbers), .globe, .emoji, .space, .returnKey], p.name)
            for (k, want) in zip(bottom, Self.widened(p.bottom)) { near(k.frame.minX, want.0, "\(k.kind) x"); size(k.frame.width, want.1, "\(k.kind) width") }
            // the rows: Apple's last row ends this far above our window's bottom, the keys as tall as on Tony's Duo
            XCTAssertEqual(kb.bounds.height - (q.minY + 3 * d.pitch + d.keyH), d.bottom, accuracy: 0.01, p.name)
            XCTAssertEqual(q.height, d.keyH, accuracy: 0.01, p.name)
            XCTAssertEqual(kb.subviews.compactMap { $0 as? KeyCap }.first { $0.label.text == "q" }?.layer.cornerRadius ?? 0, p.radius, accuracy: 0.01, p.name)
            XCTAssertFalse(kb.moreButton.isHidden == (p.name == "open sideways"), "\(p.name): ••• only open sideways")
            checkKeys(kb, p.name)
        }
    }

    /// Tony's Duo, open: Apple's rows (open upright from his screenshot: 637, 700.6, 764.6, 828.3, keys 49.7 tall; the
    /// window ends 70 pt above the screen's bottom).
    func testOpenUprightRowsMatchTonysDuo() throws {
        let p = Self.postures[2]
        let kb = keyboard(p)
        let windowTop: CGFloat = 951 - 70 - kb.bounds.height
        for (r, y) in [637, 700.6, 764.6, 828.3].enumerated() {
            let k = try XCTUnwrap(frame(kb, [.char("q"), .char("a"), .char("z"), .space][r]))
            XCTAssertEqual(windowTop + k.minY, y, accuracy: 0.6, "row \(r)")
            XCTAssertEqual(k.height, 49.7, accuracy: 0.3)
        }
    }

    /// Split, open sideways: Apple's split keyboard, key for key.
    func testSplitMatchesApple() throws {
        KeyboardView.splitPref = true
        let p = Self.postures[3]
        let kb = keyboard(p)
        func near(_ v: CGFloat, _ screen: CGFloat, _ what: String) { XCTAssertEqual(v + p.offset, screen, accuracy: 0.6, what) }
        let caps = kb.capFramesForTests
        func all(_ c: String) -> [CGRect] { caps.filter { $0.kind == .char(c) }.map(\.frame).sorted { $0.minX < $1.minX } }
        XCTAssertEqual(all("g").count, 2, "G on both halves"); XCTAssertEqual(all("v").count, 2, "V on both halves")
        near(all("q")[0].minX, 85, "q"); near(all("t")[0].maxX, 360, "t's right edge"); near(all("y")[0].minX, 591, "y"); near(all("p")[0].maxX, 866, "p's right edge")
        near(all("a")[0].minX, 113.7, "a"); near(all("g")[0].maxX, 388.7, "left g's right edge"); near(all("g")[1].minX, 562.7, "right g"); near(all("l")[0].maxX, 837.7, "l's right edge")
        near(all("z")[0].minX, 170.7, "z"); near(all("v")[0].maxX, 388.7, "left v's right edge"); near(all("v")[1].minX, 562.7, "right v"); near(all("m")[0].maxX, 780.7, "m's right edge")
        XCTAssertEqual(all("q")[0].width, 47, accuracy: 0.3)
        let shift = try XCTUnwrap(frame(kb, .shift)), del = try XCTUnwrap(frame(kb, .backspace))
        near(shift.minX, 85, "shift"); XCTAssertEqual(shift.width, 64, accuracy: 0.3); near(del.minX, 802, "delete"); XCTAssertEqual(del.width, 64, accuracy: 0.3)
        let bottom = row(kb, at: all("q")[0].minY + 3 * DuoLayout.current(width: p.width)!.pitch)
        XCTAssertEqual(bottom.map(\.kind), [.layer(.numbers), .globe, .emoji, .space, .space, .returnKey])
        let want: [(CGFloat, CGFloat)] = Self.widened([(85, 41.7), (136.7, 42), (188.7, 41.7), (240.3, 116.7)]) + [(588, 200.3), (798.3, 67.7)]
        for (k, w) in zip(bottom, want) { near(k.frame.minX, w.0, "\(k.kind) x"); XCTAssertEqual(k.frame.width, w.1, accuracy: 0.6, "\(k.kind) width") }
        XCTAssertEqual(kb.subviews.compactMap { $0 as? KeyCap }.first { $0.label.text == "q" }?.layer.cornerRadius ?? 0, 14.4, accuracy: 0.01)
        checkKeys(kb, "split")

        // 123: ".", ",", "?" from under Z on the left, "?", "!", "'" to M's edge on the right
        kb.layer_ = .numbers
        kb.layoutIfNeeded()
        let row3 = row(kb, at: shift.minY)
        let want3: [(CGFloat, CGFloat)] = [(85, 64), (170.7, 69.7), (250.3, 69.7), (330, 70), (551, 70), (631, 69.7), (710.7, 70), (802, 64)]
        XCTAssertEqual(row3.count, want3.count)
        for (k, w) in zip(row3, want3) { near(k.frame.minX, w.0, "123 \(k.kind) x"); XCTAssertEqual(k.frame.width, w.1, accuracy: 0.6, "123 \(k.kind) width") }
        checkKeys(kb, "split 123")
    }

    /// Split: a tap on any key types it, on either half; the word models see one keyboard, each letter once, the right
    /// half's G where the left half's is.
    func testSplitTapsAndOneBlockForTheModels() throws {
        KeyboardView.splitPref = true
        KeyboardView.tapModelOn = false
        defer { KeyboardView.tapModelOn = true }
        let kb = keyboard(Self.postures[3])
        for (kind, f) in kb.capFramesForTests where kind != .globe && !(kind == .language) {
            let hit = try XCTUnwrap(kb.key(at: CGPoint(x: f.midX, y: f.midY)), "\(kind)")
            XCTAssertEqual(hit.kind, kind)
            XCTAssertEqual(hit.cap.frame, f, "\(kind): the key under the finger, not its twin")
        }
        let rects = kb.keyRects
        XCTAssertEqual(rects.count, 26)
        XCTAssertEqual(Set(rects.map(\.letter)).count, 26)
        func rect(_ c: Character) -> VKKeyRect { rects.first { $0.letter == CChar(c.asciiValue!) }! }
        XCTAssertEqual(rect("y").x - rect("t").x, 57, accuracy: 0.1, "Y right after T")
        XCTAssertEqual(rect("h").x - rect("g").x, 57, accuracy: 0.1, "H right after G")
        XCTAssertEqual(rect("b").x - rect("v").x, 57, accuracy: 0.1, "B right after V")
    }

    /// The Duo folded under an open keyboard and a touch came before the layout pass (Tony: "delete types n"): the
    /// open keyboard's N is under the folded one's delete. A touch lays the keys out for the current size first.
    func testTouchRightAfterFoldingHitsTheNewKeys() throws {
        let open = Self.postures[2], folded = Self.postures[0]
        let kb = keyboard(open)
        DuoLayout.screenForTests = folded.screen
        kb.frame = CGRect(x: 0, y: 0, width: folded.width, height: KeyboardView.keyboardHeight(compactHeight: false, width: folded.width))
        let d = try XCTUnwrap(DuoLayout.current(width: folded.width))
        let deleteCentre = CGPoint(x: folded.width - d.function / 4, y: d.top + 2 * d.pitch + d.keyH / 2)   // a right thumb
        KeyboardView.tapModelOn = false
        defer { KeyboardView.tapModelOn = true }
        XCTAssertEqual(kb.key(at: deleteCentre)?.kind, .char("n"), "the old layout's keys: the bug")
        kb.layoutForTouch()
        XCTAssertEqual(kb.key(at: deleteCentre)?.kind, .backspace)
    }

    /// Full ⇄ Split with a word under way (CodeRabbit on #173): the controller hears the letters' keys moved, and a
    /// touch moves with its key, to the same spot on it. The remade globe has its action at once.
    func testSwitchingFullAndSplitMovesTheWordsTouches() throws {
        let kb = keyboard(Self.postures[3])
        var moves: [([VKKeyRect], [VKKeyRect])] = [], globes = 0
        kb.keysMoved = { moves.append(($0, $1)) }
        kb.globeMade = { _ in globes += 1 }
        let full = kb.keyRects
        KeyboardView.splitPref = true
        kb.setNeedsLayout(); kb.layoutIfNeeded()
        let split = kb.keyRects
        XCTAssertEqual(moves.count, 1, "one move: Full to Split")
        XCTAssertEqual(globes, 1, "the new globe was handed over as it was made")
        XCTAssertNotNil(kb.globeButton)
        let m = try XCTUnwrap(moves.first)
        XCTAssertEqual(m.0.count, full.count); XCTAssertEqual(m.1.count, split.count)
        func rect(_ r: [VKKeyRect], _ c: Character) -> VKKeyRect { r.first { $0.letter == CChar(c.asciiValue!) }! }
        for c in "qgvpm" {   // a touch a quarter in from a key's left and top edge stays a quarter in, on the same letter
            let f = rect(full, c), s = rect(split, c)
            var key: CChar = 0
            let p = try XCTUnwrap(KeyboardViewController.moved(f.x + f.w / 4, f.y + f.h / 4, key: &key, from: full, to: split))
            XCTAssertEqual(p.x, s.x + s.w / 4, accuracy: 0.01, "\(c)")
            XCTAssertEqual(p.y, s.y + s.h / 4, accuracy: 0.01, "\(c)")
        }
        for c in "lpqam" {   // there and back, near a corner (closer to another key's centre): back where it was
            let f = rect(full, c)
            for (dx, dy) in [(Float(0.98), Float(0.02)), (0.02, 0.98), (0.98, 0.98), (0.02, 0.02)] {
                let x = f.x + f.w * dx, y = f.y + f.h * dy
                var key: CChar = 0
                let s = try XCTUnwrap(KeyboardViewController.moved(x, y, key: &key, from: full, to: split))
                let back = try XCTUnwrap(KeyboardViewController.moved(s.x, s.y, key: &key, from: split, to: full))
                XCTAssertEqual(key, f.letter, "\(c): stays on the key it was in")
                XCTAssertEqual(back.x, x, accuracy: 0.001, "\(c)"); XCTAssertEqual(back.y, y, accuracy: 0.001, "\(c)")
            }
        }
        KeyboardView.splitPref = false
        kb.setNeedsLayout(); kb.layoutIfNeeded()
        XCTAssertEqual(moves.count, 2, "and back")
        kb.setNeedsLayout(); kb.layoutIfNeeded()
        XCTAssertEqual(moves.count, 2, "a layout that moves nothing says nothing")
    }

    /// A word under way, 123, Full ⇄ Split there, back to ABC: the move is heard on the way back, from the letters
    /// last shown to the new ones (CodeRabbit on #173). Both ways.
    func testSwitchingOnThe123PageMovesTheWordsTouches() throws {
        for startSplit in [false, true] {
            KeyboardView.splitPref = startSplit
            let kb = keyboard(Self.postures[3])
            var moves: [([VKKeyRect], [VKKeyRect])] = []
            kb.keysMoved = { moves.append(($0, $1)) }
            let first = kb.keyRects
            kb.layer_ = .numbers
            kb.layoutIfNeeded()
            KeyboardView.splitPref = !startSplit
            kb.setNeedsLayout(); kb.layoutIfNeeded()
            XCTAssertTrue(moves.isEmpty, "no letters on the 123 page")
            kb.layer_ = .letters
            kb.layoutIfNeeded()
            XCTAssertEqual(moves.count, 1, "split \(startSplit) → \(!startSplit)")
            let m = try XCTUnwrap(moves.first)
            XCTAssertEqual(m.0.map(\.x), first.map(\.x))
            XCTAssertEqual(m.1.map(\.x), kb.keyRects.map(\.x))
            XCTAssertNotEqual(m.0.map(\.x), m.1.map(\.x))
        }
    }

    /// Split open sideways, then a narrower window (beside another app): one block again, no right-half shift left
    /// over in the touches or the keys the models see (CodeRabbit on #173).
    func testSplitThenANarrowWindowIsOneBlock() throws {
        KeyboardView.splitPref = true
        let kb = keyboard(Self.postures[3])
        XCTAssertNotEqual(kb.keyRects.map(\.x), kb.capFramesForTests.compactMap { k -> Float? in
            if case .char(let c) = k.kind, c.count == 1, c.first!.isLetter { return Float(k.frame.minX) } else { return nil } }, "split: joined")
        kb.frame.size.width = 480
        kb.layoutIfNeeded()
        let o = try XCTUnwrap(frame(kb, .char("o")))
        let r = try XCTUnwrap(kb.keyRects.first { $0.letter == CChar(Character("o").asciiValue!) })
        XCTAssertEqual(CGFloat(r.x), o.minX, accuracy: 0.01, "the O the models see is the O on screen")
        XCTAssertEqual(kb.keyRects.count, 26)
    }

    /// Settings › Glass keys (iOS 26+): every key is glass, the colour only a tint under it; the corner VI/EN pill
    /// keeps its own look. Off again: the white keys come back. Touches find the same keys either way.
    func testGlassKeys() throws {
        guard #available(iOS 26, *) else { throw XCTSkip("glass is iOS 26 and later") }
        defer { KeyboardView.glassKeys = false }
        for p in [Self.postures[0], Self.postures[3]] {
            KeyboardView.glassKeys = false
            let kb = keyboard(p)
            let plain = kb.capFramesForTests.map { kb.key(at: CGPoint(x: $0.frame.midX, y: $0.frame.midY))?.kind }
            KeyboardView.glassKeys = true
            kb.refreshLook()
            for (kind, f) in kb.capFramesForTests where kind != .language {
                let cap = try XCTUnwrap(kb.capForTests(at: CGPoint(x: f.midX, y: f.midY)), "\(p.name) \(kind)")
                XCTAssertTrue(cap.hasGlassForTests, "\(p.name) \(kind): glass")
                if case .char = kind { XCTAssertEqual(cap.backgroundColor, .clear, "\(p.name) \(kind): the glass is the key") }
                XCTAssertEqual(cap.layer.shadowOpacity, 0)
            }
            XCTAssertEqual(kb.capFramesForTests.map { kb.key(at: CGPoint(x: $0.frame.midX, y: $0.frame.midY))?.kind }, plain, "\(p.name): same keys")
            KeyboardView.glassKeys = false
            kb.refreshLook()
            XCTAssertFalse(kb.capFramesForTests.contains { kb.capForTests(at: CGPoint(x: $0.frame.midX, y: $0.frame.midY))?.hasGlassForTests == true }, "\(p.name): off")
        }
    }

    /// Glass on, the strip turned on later (CodeRabbit on #174): the VI/EN key leaves the bottom row for the strip's
    /// corner and leaves its glass behind; strip off again, it's a glass key in the bottom row.
    func testGlassFollowsTheLanguageKey() throws {
        guard #available(iOS 26, *) else { throw XCTSkip("glass is iOS 26 and later") }
        defer { KeyboardView.glassKeys = false; KeyboardView.barOn = true }
        KeyboardView.glassKeys = true; KeyboardView.barOn = false
        let kb = keyboard(Self.postures[3])
        func languageCap() -> KeyCap? {
            kb.capFramesForTests.first { $0.kind == .language }.flatMap { kb.capForTests(at: CGPoint(x: $0.frame.midX, y: $0.frame.midY)) }
        }
        XCTAssertEqual(languageCap()?.hasGlassForTests, true, "bottom row: glass")
        KeyboardView.barOn = true
        kb.refreshLook(); kb.setNeedsLayout(); kb.layoutIfNeeded()
        XCTAssertEqual(languageCap()?.hasGlassForTests, false, "in the corner: no glass")
        KeyboardView.barOn = false
        kb.refreshLook(); kb.setNeedsLayout(); kb.layoutIfNeeded()
        XCTAssertEqual(languageCap()?.hasGlassForTests, true, "back in the bottom row: glass")
    }

    /// Beside another app the window is narrower: not Apple's Duo layout, the keyboard's own.
    func testOtherWidthsKeepTheirLayout() {
        DuoLayout.screenForTests = CGSize(width: 669, height: 951)
        XCTAssertNil(DuoLayout.current(width: 330))
        XCTAssertNil(DuoLayout.current(width: 480))
        XCTAssertNotNil(DuoLayout.current(width: 655))
        DuoLayout.screenForTests = CGSize(width: 402, height: 874)
        XCTAssertNil(DuoLayout.current(width: 388))
    }

    /// Email, URL and the other fields, every posture, Full and Split: every key inside, none on another, a space bar.
    func testFieldsInEveryPosture() throws {
        for split in [false, true] {
            KeyboardView.splitPref = split
            for p in Self.postures {
                for type in [UIKeyboardType.default, .emailAddress, .URL, .webSearch, .twitter] {
                    for layer in [KeyboardView.Layer.letters, .numbers, .symbols] {
                        let kb = keyboard(p, field: type)
                        kb.layer_ = layer
                        kb.layoutIfNeeded()
                        let what = "\(p.name) split \(split) field \(type.rawValue) layer \(layer)"
                        checkKeys(kb, what)
                        if type != .URL || layer != .letters {
                            let s = try XCTUnwrap(frame(kb, .space), what)
                            XCTAssertGreaterThan(s.width, 60, what)
                        }
                        // 123 (letters) and ABC (123, #+= pages): half a key wider than the globe beside them
                        let g = try XCTUnwrap(frame(kb, .globe), what)
                        let l = try XCTUnwrap(kb.capFramesForTests.first { if case .layer = $0.kind { return abs($0.frame.minY - g.minY) < 1 }; return false }, what)
                        XCTAssertGreaterThan(l.frame.width, g.width * 1.4, what)
                    }
                }
            }
        }
    }

    /// Every key inside the view, none on another.
    private func checkKeys(_ kb: KeyboardView, _ what: String) {
        let frames = kb.capFramesForTests.map(\.frame)
        for f in frames { XCTAssertTrue(kb.bounds.insetBy(dx: -0.5, dy: -0.5).contains(f), "\(what): \(f) outside \(kb.bounds)") }
        for i in frames.indices { for j in frames.indices where j > i {
            XCTAssertFalse(frames[i].insetBy(dx: 0.5, dy: 0.5).intersects(frames[j]), "\(what): \(frames[i]) on \(frames[j])")
        } }
    }

    /// Pictures of each posture and split, light and dark, for a look.
    func testRenderPostures() {
        for split in [false, true] {
            KeyboardView.splitPref = split
            for p in Self.postures where !split || p.name == "open sideways" {
                for dark in [false, true] { for layer in [KeyboardView.Layer.letters, .numbers] {
                    let kb = keyboard(p)
                    kb.languageShort = "VI"; kb.languageTitle = "Tiếng Việt"
                    kb.dark = dark
                    kb.layer_ = layer
                    kb.layoutIfNeeded()
                    let img = UIGraphicsImageRenderer(bounds: kb.bounds).image { ctx in
                        (dark ? UIColor(white: 0.12, alpha: 1) : UIColor(red: 0.82, green: 0.83, blue: 0.86, alpha: 1)).setFill(); ctx.fill(kb.bounds)
                        kb.layer.render(in: ctx.cgContext)
                    }
                    try? FileManager.default.createDirectory(atPath: "/tmp/claude-501/duo", withIntermediateDirectories: true)
                    let name = "\(p.name.replacingOccurrences(of: " ", with: "_"))\(split ? "_split" : "")\(layer == .numbers ? "_123" : "")\(dark ? "_dark" : "")"
                    try? img.pngData()?.write(to: URL(fileURLWithPath: "/tmp/claude-501/duo/\(name).png"))
                } }
            }
        }
    }
}
