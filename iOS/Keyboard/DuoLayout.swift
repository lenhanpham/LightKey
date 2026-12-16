import UIKit

/// The iPhone Duo's system keyboard, measured (Tony, 2026-12-15: "make LightKey's keys 99% like the iOS keyboard").
///
/// Widths and positions: Apple's keyboard on the Duo simulator (iOS 27.2), which matched Tony's Duo to the pixel in
/// the two postures he sent. Heights: Tony's Duo where we have it (open upright, open sideways); its keys are ~8.6%
/// taller on a ~6.7% longer row pitch than the simulator draws. Folded heights are the simulator's for now.
///
/// iOS gives a keyboard extension a narrower window than the screen on the Duo (7 pt in from each side upright, 75 pt
/// sideways), centred, and draws the glass 5.35 pt above it. Apple's own keyboard measures from the screen, so the
/// numbers here are the screen's, converted to our window. A window of another width (the Duo open beside another
/// app) isn't Apple's layout: nil, and KeyboardView keeps its own.
struct DuoLayout: Equatable {
    enum Posture { case foldedUp, foldedSide, openUp, openSide }
    let posture: Posture
    let width: CGFloat
    /// The first key's left edge and the last key's right edge, from our window's sides.
    let side: CGFloat
    let gap: CGFloat
    let keyH: CGFloat
    let pitch: CGFloat
    /// The first row's top below our window's top (the suggestion strip is in it), and below the last row.
    let top: CGFloat
    let bottom: CGFloat
    let radius: CGFloat
    /// The bottom row: on the letter columns folded; fixed small keys and return open.
    let small: CGFloat
    let returnW: CGFloat
    var onGrid: Bool { posture == .foldedUp || posture == .foldedSide }
    /// The letter keys' width.
    var key: CGFloat { (width - 2 * side - 9 * gap) / 10 }
    /// Shift and delete: 1.343 letters in every posture.
    var function: CGFloat { (key * 1.343).rounded(toPlaces: 1) }

    /// Tony's Duo (iOS 27.2.1) draws the keys taller than the simulator (iOS 27.2, 24B91016s) does, by the same amount
    /// open upright and open sideways: keys ×1.086 on a ×1.066 pitch, the strip and the bottom edge where they were.
    /// Folded we have only the simulator's, so it's scaled the same way.
    static let realH: CGFloat = 1.086, realPitch: CGFloat = 1.066

    /// The glass iOS draws around the keyboard starts this far above our window (measured in all four postures).
    static let glassAbove: CGFloat = 5.35

    /// Split, open sideways (Apple's ••• › Split): two blocks of 47 pt keys on a 57 pt pitch at the full layout's
    /// sides, G and V on both, a space bar on each side.
    struct Split {
        static let key: CGFloat = 47, gap: CGFloat = 10
        static let function: CGFloat = 64        // shift, delete, #+= / 123
        static let small: CGFloat = 41.7         // 123, globe, emoji
        static let returnW: CGFloat = 67.7
        static let wide: CGFloat = 69.7          // the . , ? ! ' keys
        static let radius: CGFloat = 14.4        // rounder than the full layout's (Tony's Duo: 14.5, simulator 14.1)
        static let spaceInset: CGFloat = 3       // each space bar ends 3 pt short of its block's letters
        static var pitch: CGFloat { key + gap }
    }

    static var screenForTests: CGSize?
    /// The screen the keyboard is on, from its window. Not UIScreen.main: in the keyboard on the Duo that's the folded
    /// screen even while the keyboard is on the open one.
    static var windowScreen: CGSize?
    static var screen: CGSize { screenForTests ?? windowScreen ?? UIScreen.main.bounds.size }

    static func current(width: CGFloat?) -> DuoLayout? {
        guard let w = width, w > 0 else { return nil }
        let s = screen, short = min(s.width, s.height), long = max(s.width, s.height)
        let upright = s.width < s.height
        func near(_ a: CGFloat, _ b: CGFloat, _ by: CGFloat = 1) -> Bool { abs(a - b) <= by }
        let layout: DuoLayout
        if near(short, 466) && near(long, 678) {
            layout = upright
                // Apple's keys start 6.7 pt from the screen's edge, 0.3 pt left of our window: 0
                ? DuoLayout(posture: .foldedUp, width: w, side: 0, gap: 6, keyH: 45 * realH, pitch: 56 * realPitch, top: 52.3 - glassAbove,
                            bottom: 7, radius: 10.9, small: 0, returnW: 0)
                : DuoLayout(posture: .foldedSide, width: w, side: 5, gap: 7, keyH: 33.3 * realH, pitch: 42.3 * realPitch, top: 50.3 - glassAbove,
                            bottom: 4, radius: 12.8, small: 0, returnW: 0)
        } else if near(short, 669) && near(long, 951) {
            layout = upright
                ? DuoLayout(posture: .openUp, width: w, side: 11, gap: 9, keyH: 49.7, pitch: 63.75, top: 53 - glassAbove,
                            bottom: 3, radius: 12.6, small: 51, returnW: 111)
                : DuoLayout(posture: .openSide, width: w, side: 10, gap: 10.1, keyH: 42, pitch: 55.1, top: 49.4 - glassAbove,
                            bottom: 4.4, radius: 12.5, small: 64, returnW: 138)
        } else { return nil }
        // the window iOS gives a keyboard here; another width (beside another app) is not this layout
        let expected = s.width - (upright ? 14 : 150)
        return near(w, expected, 3) ? layout : nil
    }
}

private extension CGFloat {
    func rounded(toPlaces n: Int) -> CGFloat { let p = pow(10, CGFloat(n)); return (self * p).rounded() / p }
}

/// The ••• menu: Full / Split, like Apple's on the Duo open sideways. Drawn inside the keyboard, under the •••
/// (a keyboard can't draw above itself, where Apple's opens).
final class SplitMenuView: UIView {
    var onPick: ((Bool) -> Void)?
    var split = false { didSet { refresh() } }
    var dark = false { didSet { if dark != oldValue { refresh() } } }
    private let rows = [Row(split: false), Row(split: true)]
    private let line = UIView()
    private static let rowH: CGFloat = 44, width: CGFloat = 176

    override init(frame: CGRect) {
        super.init(frame: frame)
        layer.cornerRadius = 22; layer.cornerCurve = .continuous
        layer.shadowColor = UIColor.black.cgColor; layer.shadowOpacity = 0.18; layer.shadowRadius = 14; layer.shadowOffset = CGSize(width: 0, height: 4)
        for r in rows {
            addSubview(r)
            let split = r.split   // not the row: the row would hold its own action (CodeRabbit on #173)
            r.addAction(UIAction { [unowned self] _ in onPick?(split) }, for: .touchUpInside)
        }
        addSubview(line)
        refresh()
    }
    required init?(coder: NSCoder) { fatalError() }

    override func sizeThatFits(_ size: CGSize) -> CGSize { CGSize(width: Self.width, height: Self.rowH * 2 + 12) }
    override func layoutSubviews() {
        super.layoutSubviews()
        for (i, r) in rows.enumerated() { r.frame = CGRect(x: 0, y: 6 + CGFloat(i) * Self.rowH, width: bounds.width, height: Self.rowH) }
        line.frame = CGRect(x: 16, y: 6 + Self.rowH - 0.25, width: bounds.width - 32, height: 0.5)
        layer.shadowPath = UIBezierPath(roundedRect: bounds, cornerRadius: layer.cornerRadius).cgPath
    }
    private func refresh() {
        backgroundColor = dark ? UIColor(white: 0.17, alpha: 1) : .white
        line.backgroundColor = dark ? UIColor(white: 1, alpha: 0.12) : UIColor(white: 0, alpha: 0.08)
        for r in rows { r.set(checked: r.split == split, dark: dark) }
    }

    final class Row: UIControl {
        let split: Bool
        private let check = UIImageView(), icon = KeyboardGlyph(), title = UILabel()
        init(split: Bool) {
            self.split = split
            super.init(frame: .zero)
            check.image = UIImage(systemName: "checkmark", withConfiguration: UIImage.SymbolConfiguration(pointSize: 15, weight: .semibold))
            check.contentMode = .center
            icon.split = split
            title.text = split ? String(localized: "Tách đôi") : String(localized: "Đầy đủ")
            title.font = .systemFont(ofSize: 17)
            [check, icon, title].forEach { $0.isUserInteractionEnabled = false; addSubview($0) }
            accessibilityLabel = title.text; isAccessibilityElement = true; accessibilityTraits = .button
        }
        required init?(coder: NSCoder) { fatalError() }
        func set(checked: Bool, dark: Bool) {
            let ink: UIColor = dark ? .white : .black
            check.isHidden = !checked; check.tintColor = ink; icon.color = ink; title.textColor = ink
            accessibilityTraits = checked ? [.button, .selected] : .button
        }
        override var isHighlighted: Bool { didSet { alpha = isHighlighted ? 0.5 : 1 } }
        override func layoutSubviews() {
            super.layoutSubviews()
            check.frame = CGRect(x: 12, y: 0, width: 22, height: bounds.height)
            icon.frame = CGRect(x: 42, y: (bounds.height - 16) / 2, width: 22, height: 16)
            title.frame = CGRect(x: 76, y: 0, width: bounds.width - 88, height: bounds.height)
        }
    }
}

/// A small keyboard: an outline with the keys filled across the bottom (Full), or in two blocks (Split).
final class KeyboardGlyph: UIView {
    var split = false { didSet { setNeedsDisplay() } }
    var color: UIColor = .black { didSet { setNeedsDisplay() } }
    override init(frame: CGRect) { super.init(frame: frame); isOpaque = false; contentMode = .redraw }
    required init?(coder: NSCoder) { fatalError() }
    override func draw(_ rect: CGRect) {
        color.setStroke(); color.setFill()
        let r = bounds.insetBy(dx: 1, dy: 1)
        let outline = UIBezierPath(roundedRect: r, cornerRadius: 3); outline.lineWidth = 1.6; outline.stroke()
        let keys = CGRect(x: r.minX + 3, y: r.midY, width: r.width - 6, height: r.maxY - r.midY - 3)
        if split {
            let w = keys.width * 0.36
            UIBezierPath(roundedRect: CGRect(x: keys.minX, y: keys.minY, width: w, height: keys.height), cornerRadius: 1).fill()
            UIBezierPath(roundedRect: CGRect(x: keys.maxX - w, y: keys.minY, width: w, height: keys.height), cornerRadius: 1).fill()
        } else {
            UIBezierPath(roundedRect: keys, cornerRadius: 1).fill()
        }
    }
}
