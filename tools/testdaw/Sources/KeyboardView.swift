// The keys on screen under the plugin: the notes held (by the computer keyboard, the mouse or MIDI
// input) lit, the keys the computer keyboard plays marked with their letters (as the current
// layout prints them), C's named. Click or drag along them to play.
import AppKit
import Carbon

// A key's character as the current keyboard layout prints it ("Z", "Ö"), by its code.
enum KeyCaps {
	static func char(_ code: UInt16) -> String {
		guard let src = TISCopyCurrentKeyboardLayoutInputSource()?.takeRetainedValue(),
		      let ptr = TISGetInputSourceProperty(src, kTISPropertyUnicodeKeyLayoutData) else { return fallback[code] ?? "?" }
		let data = Unmanaged<CFData>.fromOpaque(ptr).takeUnretainedValue() as Data
		var dead: UInt32 = 0
		var chars = [UniChar](repeating: 0, count: 4)
		var len = 0
		let err = data.withUnsafeBytes { raw -> OSStatus in
			guard let layout = raw.bindMemory(to: UCKeyboardLayout.self).baseAddress else { return -1 }
			return UCKeyTranslate(layout, code, UInt16(kUCKeyActionDisplay), 0, UInt32(LMGetKbdType()),
			                      OptionBits(kUCKeyTranslateNoDeadKeysBit), &dead, 4, &len, &chars)
		}
		guard err == noErr, len > 0 else { return fallback[code] ?? "?" }
		return String(utf16CodeUnits: chars, count: len).uppercased()
	}

	private static let fallback: [UInt16: String] = [
		6: "Z", 1: "S", 7: "X", 2: "D", 8: "C", 9: "V", 5: "G", 11: "B", 4: "H", 45: "N", 38: "J", 46: "M", 43: ",", 37: "L",
		47: ".", 41: ";", 44: "/", 12: "Q", 19: "2", 13: "W", 20: "3", 14: "E", 15: "R", 23: "5", 17: "T", 22: "6", 16: "Y",
		26: "7", 32: "U", 34: "I", 25: "9", 31: "O", 29: "0", 35: "P", 33: "[", 30: "]",
	]
}

// Onyx's note names: C-3 is MIDI 48.
func noteName(_ n: Int) -> String {
	let names = ["C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-"]
	return names[((n % 12) + 12) % 12] + String(n / 12 - 1)
}

final class KeyboardView: NSView {
	var octave = 3 { didSet { needsDisplay = true } }           // the computer keyboard's: Z is C of it
	var held: Set<Int> = [] { didSet { if held != oldValue { needsDisplay = true } } }
	var keyChars: [Int: String] = [:] { didSet { needsDisplay = true } } // note → the computer key that plays it
	var play: ((Int, Bool) -> Void)?
	var hoverNote: ((Int?) -> Void)?
	private var mouseNote: Int?
	private var hover: Int? { didSet { if hover != oldValue { hoverNote?(hover); needsDisplay = true } } }
	private let whiteW: CGFloat = 22
	private static let whiteSteps = [0, 2, 4, 5, 7, 9, 11]

	override var isFlipped: Bool { true }
	override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }

	override init(frame: NSRect) {
		super.init(frame: frame)
		addTrackingArea(NSTrackingArea(rect: .zero, options: [.mouseMoved, .mouseEnteredAndExited, .activeInActiveApp, .inVisibleRect], owner: self))
	}
	required init?(coder: NSCoder) { fatalError() }

	// The white keys shown, from C of `lowOctave`: the computer keyboard's range (C of the octave
	// below to E two octaves up) in the middle, more octaves either side as the width allows.
	private var whites: Int { max(7, Int(bounds.width / whiteW)) }
	private var lowOctave: Int {
		let spare = max(0, whites / 7 - 4)
		return max(-1, min(9 - whites / 7, octave - 1 - spare / 2))
	}
	private var lowNote: Int { (lowOctave + 1) * 12 }
	private var keyW: CGFloat { bounds.width / CGFloat(whites) }

	private func whiteRect(_ i: Int) -> NSRect {
		let x0 = (CGFloat(i) * keyW).rounded(), x1 = (CGFloat(i + 1) * keyW).rounded()
		return NSRect(x: x0, y: 0, width: x1 - x0 - 1, height: bounds.height)
	}

	private func blackRect(afterWhite i: Int) -> NSRect {
		let w = (keyW * 0.62).rounded()
		return NSRect(x: (CGFloat(i + 1) * keyW - w / 2).rounded(), y: 0, width: w, height: (bounds.height * 0.6).rounded())
	}

	// Every key shown: its note, its rectangle, black or not.
	private var keys: [(note: Int, rect: NSRect, black: Bool)] {
		var out: [(Int, NSRect, Bool)] = []
		for i in 0..<whites {
			let oct = i / 7, step = Self.whiteSteps[i % 7]
			out.append((lowNote + oct * 12 + step, whiteRect(i), false))
		}
		for i in 0..<(whites - 1) {
			let oct = i / 7, step = Self.whiteSteps[i % 7]
			if step == 4 || step == 11 { continue }
			out.append((lowNote + oct * 12 + step + 1, blackRect(afterWhite: i), true))
		}
		return out
	}

	override func draw(_ dirty: NSRect) {
		Theme.panel.setFill()
		dirty.intersection(bounds).fill()
		let all = keys
		for k in all where !k.black {
			let lit = held.contains(k.note)
			let ours = keyChars[k.note] != nil
			(lit ? Theme.accent : hover == k.note ? NSColor(hex: 0xD5DBF7) : ours ? NSColor(hex: 0xC0CAF5) : NSColor(hex: 0x9AA3C9)).setFill()
			NSBezierPath(roundedRect: k.rect, xRadius: 3, yRadius: 3).fill()
			if k.note % 12 == 0 {
				let t = NSAttributedString.styled(noteName(k.note), Theme.mono(9, bold: true), Theme.onAccent.withAlphaComponent(0.55))
				t.draw(at: NSPoint(x: k.rect.minX + 3, y: k.rect.maxY - t.size().height - 3))
			}
			if let c = keyChars[k.note] {
				let t = NSAttributedString.styled(c, Theme.mono(11, bold: true), lit ? Theme.onAccent : Theme.selection)
				let s = t.size()
				t.draw(at: NSPoint(x: (k.rect.midX - s.width / 2).rounded(), y: (k.rect.maxY - s.height - (k.note % 12 == 0 ? 15 : 4)).rounded()))
			}
		}
		for k in all where k.black {
			let lit = held.contains(k.note)
			(lit ? Theme.accent : hover == k.note ? Theme.selection : NSColor(hex: 0x1F2233)).setFill()
			NSBezierPath(roundedRect: k.rect, xRadius: 2, yRadius: 2).fill()
			if let c = keyChars[k.note] {
				let t = NSAttributedString.styled(c, Theme.mono(10, bold: true), lit ? Theme.onAccent : Theme.inkSoft)
				let s = t.size()
				t.draw(at: NSPoint(x: (k.rect.midX - s.width / 2).rounded(), y: (k.rect.maxY - s.height - 3).rounded()))
			}
		}
	}

	private func note(at e: NSEvent) -> Int? {
		let p = convert(e.locationInWindow, from: nil)
		guard bounds.contains(p) else { return nil }
		let all = keys
		if let k = all.first(where: { $0.black && $0.rect.contains(p) }) { return k.note }
		return all.first(where: { !$0.black && $0.rect.insetBy(dx: -0.5, dy: 0).contains(p) })?.note
	}

	override func mouseDown(with e: NSEvent) {
		guard let n = note(at: e) else { return }
		mouseNote = n
		play?(n, true)
	}

	override func mouseDragged(with e: NSEvent) {
		let n = note(at: e)
		hover = n
		guard n != mouseNote else { return }
		if let old = mouseNote { play?(old, false) }
		mouseNote = n
		if let n { play?(n, true) }
	}

	override func mouseUp(with e: NSEvent) {
		if let old = mouseNote { play?(old, false) }
		mouseNote = nil
	}

	override func mouseMoved(with e: NSEvent) { hover = note(at: e) }
	override func mouseExited(with e: NSEvent) { hover = nil }
}
