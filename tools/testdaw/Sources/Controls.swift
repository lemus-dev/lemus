// The small Tokyo Night controls: pills (a button, or a menu), the play button, a number field,
// the level meter, the plugin list shown when no plugin is loaded, the effect tabs, steppers and
// the machine list down the left (from Simple DAW).
import AppKit

class Pill: NSView {
	var title: String { didSet { invalidateIntrinsicContentSize(); needsDisplay = true } }
	var menu_: (() -> NSMenu)?
	var action: (() -> Void)?
	var highlighted = false { didSet { needsDisplay = true } }
	private var hover = false { didSet { needsDisplay = true } }

	init(_ title: String) {
		self.title = title
		super.init(frame: .zero)
		addTrackingArea(NSTrackingArea(rect: .zero, options: [.mouseEnteredAndExited, .activeInActiveApp, .inVisibleRect], owner: self))
	}
	required init?(coder: NSCoder) { fatalError() }

	var label: NSAttributedString {
		.styled(title + (menu_ != nil ? "  ▾" : ""), Theme.mono(13, bold: true), highlighted ? Theme.onAccent : Theme.ink)
	}
	override var intrinsicContentSize: NSSize { NSSize(width: ceil(label.size().width) + 30, height: 34) }
	override func mouseEntered(with event: NSEvent) { hover = true }
	override func mouseExited(with event: NSEvent) { hover = false }
	override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }

	override func draw(_ dirty: NSRect) {
		let path = NSBezierPath(roundedRect: bounds.insetBy(dx: 0.5, dy: 0.5), xRadius: 8, yRadius: 8)
		(highlighted ? Theme.accent : hover ? Theme.selection : Theme.well).setFill()
		path.fill()
		let l = label
		let s = l.size()
		l.draw(at: NSPoint(x: (bounds.width - s.width) / 2, y: (bounds.height - s.height) / 2))
	}

	override func mouseDown(with event: NSEvent) {
		if let m = menu_?() {
			m.appearance = NSAppearance(named: .darkAqua)
			m.font = Theme.mono(12)
			m.popUp(positioning: nil, at: NSPoint(x: 0, y: bounds.height + 4), in: self)
		} else {
			action?()
		}
	}
	override var isFlipped: Bool { true }
}

final class PlayButton: NSView {
	var playing = false { didSet { needsDisplay = true } }
	var action: (() -> Void)?
	override var isFlipped: Bool { true }
	override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }
	override func mouseDown(with event: NSEvent) { action?() }
	override func draw(_ dirty: NSRect) {
		let path = NSBezierPath(roundedRect: bounds.insetBy(dx: 0.5, dy: 0.5), xRadius: 8, yRadius: 8)
		(playing ? Theme.accent : Theme.well).setFill()
		path.fill()
		let c = NSPoint(x: bounds.midX, y: bounds.midY)
		(playing ? Theme.onAccent : Theme.ink).setFill()
		if playing {
			NSBezierPath(roundedRect: NSRect(x: c.x - 6.5, y: c.y - 6.5, width: 13, height: 13), xRadius: 1.5, yRadius: 1.5).fill()
		} else {
			let t = NSBezierPath()
			t.move(to: NSPoint(x: c.x - 5, y: c.y - 8))
			t.line(to: NSPoint(x: c.x + 8, y: c.y))
			t.line(to: NSPoint(x: c.x - 5, y: c.y + 8))
			t.close()
			t.fill()
		}
	}
}

// A text cell that centres its line vertically (NSTextField puts it at the top).
final class CentredCell: NSTextFieldCell {
	private func centred(_ r: NSRect) -> NSRect {
		let h = cellSize(forBounds: r).height
		return NSRect(x: r.minX, y: r.minY + ((r.height - h) / 2).rounded(), width: r.width, height: h)
	}
	override func titleRect(forBounds r: NSRect) -> NSRect { centred(super.titleRect(forBounds: r)) }
	override func drawInterior(withFrame f: NSRect, in v: NSView) { super.drawInterior(withFrame: centred(f), in: v) }
	override func edit(withFrame f: NSRect, in v: NSView, editor: NSText, delegate: Any?, event: NSEvent?) {
		super.edit(withFrame: centred(f), in: v, editor: editor, delegate: delegate, event: event)
	}
	override func select(withFrame f: NSRect, in v: NSView, editor: NSText, delegate: Any?, start: Int, length: Int) {
		super.select(withFrame: centred(f), in: v, editor: editor, delegate: delegate, start: start, length: length)
	}
}

// A number you type (Return) or scroll on.
final class NumberField: NSTextField, NSTextFieldDelegate {
	override class var cellClass: AnyClass? { get { CentredCell.self } set {} }
	var range: ClosedRange<Double> = 20...300
	var step: Double = 1
	var commit: ((Double) -> Void)?
	var value: Double = 120 {
		didSet { if !isEditingNow { stringValue = Self.format(value) } }
	}
	private var isEditingNow: Bool { currentEditor() != nil }

	static func format(_ v: Double) -> String {
		v == v.rounded() ? String(Int(v)) : String(format: "%.2f", v)
	}

	init() {
		super.init(frame: .zero)
		isBordered = false
		drawsBackground = false
		textColor = Theme.ink
		font = Theme.mono(15, bold: true)
		alignment = .center
		focusRingType = .none
		isEditable = true
		isSelectable = true
		target = self
		action = #selector(entered)
		wantsLayer = true
		layer?.cornerRadius = 8
		layer?.backgroundColor = Theme.well.cgColor
		(cell as? NSTextFieldCell)?.usesSingleLineMode = true
	}
	required init?(coder: NSCoder) { fatalError() }

	@objc private func entered() {
		if let v = Double(stringValue.trimmingCharacters(in: .whitespaces)) {
			value = max(range.lowerBound, min(range.upperBound, v))
			commit?(value)
		}
		stringValue = Self.format(value)
		window?.makeFirstResponder(nil)
	}

	override func scrollWheel(with e: NSEvent) {
		let d = e.scrollingDeltaY
		guard abs(d) > 0.5 else { return }
		value = max(range.lowerBound, min(range.upperBound, value + (d > 0 ? step : -step)))
		commit?(value)
	}
}

final class Meter: NSView {
	var left: Float = 0, right: Float = 0
	var load = "" { didSet { needsDisplay = true } }
	override var isFlipped: Bool { true }

	func set(_ l: Float, _ r: Float) {
		left = max(l, left * 0.85)
		right = max(r, right * 0.85)
		needsDisplay = true
	}

	override func draw(_ dirty: NSRect) {
		let barW: CGFloat = 80
		for (i, v) in [left, right].enumerated() {
			let r = NSRect(x: 0, y: bounds.midY - 5 + CGFloat(i) * 6, width: barW, height: 4)
			Theme.well.setFill()
			r.fill()
			let db = 20 * log10(max(1e-5, Double(v)))
			let f = CGFloat(max(0, min(1, (db + 48) / 48)))
			(v >= 1 ? Theme.red : db > -6 ? Theme.warn : Theme.ok).setFill()
			NSRect(x: r.minX, y: r.minY, width: barW * f, height: 4).fill()
		}
		let t = NSAttributedString.styled(load, Theme.mono(11.5), Theme.muted)
		t.draw(at: NSPoint(x: barW + 12, y: ((bounds.height - t.size().height) / 2).rounded()))
	}
}

// The plugins found, shown where the plugin goes until one is loaded.
final class PluginList: NSView {
	var plugins: [TDPluginInfo] = [] { didSet { needsDisplay = true } }
	var choose: ((TDPluginInfo) -> Void)?
	var message: String? { didSet { needsDisplay = true } }
	private var hoverRow: Int?
	private let rowH: CGFloat = 30
	private let top: CGFloat = 54
	override var isFlipped: Bool { true }

	override init(frame: NSRect) {
		super.init(frame: frame)
		addTrackingArea(NSTrackingArea(rect: .zero, options: [.mouseMoved, .mouseEnteredAndExited, .activeInActiveApp, .inVisibleRect], owner: self))
	}
	required init?(coder: NSCoder) { fatalError() }

	override func draw(_ dirty: NSRect) {
		Theme.panel.setFill()
		bounds.fill()
		NSAttributedString.styled("PICK A PLUGIN", Theme.mono(11, bold: true), Theme.muted, kern: 0.8).draw(at: NSPoint(x: 18, y: 18))
		if let message {
			NSAttributedString.styled(message, Theme.mono(11), Theme.red).draw(in: NSRect(x: 18, y: bounds.height - 60, width: bounds.width - 36, height: 50))
		}
		for (i, p) in plugins.enumerated() {
			let r = NSRect(x: 8, y: top + CGFloat(i) * rowH, width: bounds.width - 16, height: rowH - 2)
			if hoverRow == i {
				Theme.selection.setFill()
				NSBezierPath(roundedRect: r, xRadius: 5, yRadius: 5).fill()
			}
			NSAttributedString.styled(p.name, Theme.mono(12, bold: true), Theme.ink).draw(at: NSPoint(x: r.minX + 10, y: r.minY + 6))
			let kind = p.isEffect ? (p.acceptsMIDI ? "midi fx" : "fx") : "instr"
			let detail = NSAttributedString.styled("\(p.version)  \(kind)", Theme.mono(10.5), Theme.muted)
			detail.draw(at: NSPoint(x: r.maxX - detail.size().width - 10, y: r.minY + 7))
		}
	}

	private func row(_ e: NSEvent) -> Int? {
		let p = convert(e.locationInWindow, from: nil)
		let i = Int(floor((p.y - top) / rowH))
		return p.y >= top && i < plugins.count ? i : nil
	}
	override func mouseMoved(with e: NSEvent) { hoverRow = row(e); needsDisplay = true }
	override func mouseExited(with e: NSEvent) { hoverRow = nil; needsDisplay = true }
	override func mouseDown(with e: NSEvent) { if let i = row(e) { choose?(plugins[i]) } }
	var wantedHeight: CGFloat { top + CGFloat(plugins.count) * rowH + 70 }
}

// The strip across the top: also where the window is dragged from.
final class Bar: NSView {
	override var isFlipped: Bool { true }
	override var mouseDownCanMoveWindow: Bool { true }
	override func draw(_ dirty: NSRect) {
		Theme.panel.setFill()
		bounds.fill()
		Theme.rule.setFill()
		NSRect(x: 0, y: bounds.height - 1, width: bounds.width, height: 1).fill()
	}
}

func label(_ text: String = "", size: CGFloat = 11, colour: NSColor = Theme.muted, bold: Bool = false) -> NSTextField {
	let l = NSTextField(labelWithString: text)
	l.font = Theme.mono(size, bold: bold)
	l.textColor = colour
	l.lineBreakMode = .byTruncatingMiddle
	l.cell?.truncatesLastVisibleLine = true
	return l
}

// The tabs over the plugin box: the plugin, then each effect (a dot to bypass it, × to remove
// it), then "+ FX". Clicking a tab shows that plugin's panel.
final class TabStrip: NSView {
	struct Tab {
		var title: String
		var effect: Bool
		var bypass: Bool
		var missing: Bool
	}
	var tabs: [Tab] = [] { didSet { needsDisplay = true } }
	var selected = 0 { didSet { needsDisplay = true } }
	var select: ((Int) -> Void)?
	var bypass: ((Int) -> Void)?
	var remove: ((Int) -> Void)?
	var addMenu: (() -> NSMenu)?
	private var hover: Int?
	override var isFlipped: Bool { true }

	override init(frame: NSRect) {
		super.init(frame: frame)
		addTrackingArea(NSTrackingArea(rect: .zero, options: [.mouseMoved, .mouseEnteredAndExited, .activeInActiveApp, .inVisibleRect], owner: self))
	}
	required init?(coder: NSCoder) { fatalError() }

	private let font = Theme.mono(12, bold: true)
	private func label(_ t: Tab) -> NSAttributedString {
		.styled(t.title, font, t.missing ? Theme.red : t.bypass ? Theme.muted : Theme.ink)
	}

	// Each tab's rect and, for effects, its bypass dot and × rects; then the add button's.
	private func geometry() -> (tabs: [(NSRect, NSRect?, NSRect?)], add: NSRect) {
		var x: CGFloat = 0
		var out: [(NSRect, NSRect?, NSRect?)] = []
		for t in tabs {
			let w = ceil(label(t).size().width) + (t.effect ? 64 : 28)
			let r = NSRect(x: x, y: 0, width: w, height: bounds.height)
			out.append((r, t.effect ? NSRect(x: r.minX + 10, y: r.midY - 6, width: 12, height: 12) : nil,
			            t.effect ? NSRect(x: r.maxX - 24, y: r.midY - 8, width: 16, height: 16) : nil))
			x += w + 6
		}
		let addW = ceil(NSAttributedString.styled("+ FX  ▾", font, Theme.ink).size().width) + 26
		return (out, NSRect(x: x, y: 0, width: addW, height: bounds.height))
	}

	override func draw(_ dirtyRect: NSRect) {
		let g = geometry()
		for (i, t) in tabs.enumerated() {
			let (r, dot, close) = g.tabs[i]
			let path = NSBezierPath(roundedRect: r.insetBy(dx: 0.5, dy: 0.5), xRadius: 8, yRadius: 8)
			(i == selected ? Theme.selection : hover == i ? Theme.well.blended(withFraction: 0.3, of: Theme.selection)! : Theme.well).setFill()
			path.fill()
			let l = label(t)
			let lx = t.effect ? r.minX + 30 : r.minX + 14
			l.draw(at: NSPoint(x: lx, y: ((bounds.height - l.size().height) / 2).rounded()))
			if let dot {
				(t.bypass ? Theme.muted.withAlphaComponent(0.5) : Theme.ok).setFill()
				NSBezierPath(ovalIn: dot.insetBy(dx: 1.5, dy: 1.5)).fill()
			}
			if let close {
				let x = NSAttributedString.styled("×", Theme.mono(14, bold: true), Theme.muted)
				x.draw(at: NSPoint(x: close.midX - x.size().width / 2, y: close.midY - x.size().height / 2))
			}
		}
		let addLabel = NSAttributedString.styled("+ FX  ▾", font, Theme.accent)
		let a = g.add
		Theme.well.setFill()
		NSBezierPath(roundedRect: a.insetBy(dx: 0.5, dy: 0.5), xRadius: 8, yRadius: 8).fill()
		addLabel.draw(at: NSPoint(x: a.midX - addLabel.size().width / 2, y: ((bounds.height - addLabel.size().height) / 2).rounded()))
	}

	override func mouseMoved(with e: NSEvent) {
		let p = convert(e.locationInWindow, from: nil)
		let h = geometry().tabs.firstIndex { $0.0.contains(p) }
		if h != hover { hover = h; needsDisplay = true }
	}
	override func mouseExited(with e: NSEvent) { hover = nil; needsDisplay = true }
	override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }

	override func mouseDown(with e: NSEvent) {
		let p = convert(e.locationInWindow, from: nil)
		let g = geometry()
		if g.add.contains(p), let m = addMenu?() {
			m.appearance = NSAppearance(named: .darkAqua)
			m.popUp(positioning: nil, at: NSPoint(x: g.add.minX, y: g.add.maxY + 4), in: self)
			return
		}
		for (i, (r, dot, close)) in g.tabs.enumerated() where r.contains(p) {
			if let dot, dot.insetBy(dx: -4, dy: -4).contains(p) { bypass?(i) } else if let close, close.insetBy(dx: -3, dy: -3).contains(p) { remove?(i) } else { select?(i) }
			return
		}
	}
}

// A value with a button at each end (− +, ◂ ▸): click an end to step, the middle for its menu;
// scrolling on it steps too when `scrolls` is set.
final class Stepper: NSView {
	var title: String { didSet { invalidateIntrinsicContentSize(); needsDisplay = true } }
	var left: String, right: String
	var step: ((Int) -> Void)?
	var menu_: (() -> NSMenu)?
	var scrolls = false
	var minWidth: CGFloat = 0
	private var hover: Int? { didSet { if oldValue != hover { needsDisplay = true } } } // -1 left end, 0 middle, 1 right end
	private var scrollRemainder: CGFloat = 0
	private let endW: CGFloat = 28

	init(_ title: String, left: String = "−", right: String = "+") {
		self.title = title
		self.left = left
		self.right = right
		super.init(frame: .zero)
		addTrackingArea(NSTrackingArea(rect: .zero, options: [.mouseMoved, .mouseEnteredAndExited, .activeInActiveApp, .inVisibleRect], owner: self))
	}
	required init?(coder: NSCoder) { fatalError() }
	override var isFlipped: Bool { true }
	override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }

	private var label: NSAttributedString {
		.styled(title + (menu_ != nil ? "  ▾" : ""), Theme.mono(12, bold: true), Theme.ink)
	}
	override var intrinsicContentSize: NSSize {
		NSSize(width: max(minWidth, ceil(label.size().width) + 2 * endW + 20), height: 28)
	}

	private func zone(_ e: NSEvent) -> Int {
		let x = convert(e.locationInWindow, from: nil).x
		return x < endW ? -1 : x > bounds.width - endW ? 1 : 0
	}

	override func draw(_ dirty: NSRect) {
		let path = NSBezierPath(roundedRect: bounds.insetBy(dx: 0.5, dy: 0.5), xRadius: 8, yRadius: 8)
		Theme.well.setFill()
		path.fill()
		if let hover, hover != 0 || menu_ != nil {
			NSGraphicsContext.saveGraphicsState()
			path.addClip()
			Theme.selection.setFill()
			(hover < 0 ? NSRect(x: 0, y: 0, width: endW, height: bounds.height)
				: hover > 0 ? NSRect(x: bounds.width - endW, y: 0, width: endW, height: bounds.height)
				: NSRect(x: endW, y: 0, width: bounds.width - 2 * endW, height: bounds.height)).fill()
			NSGraphicsContext.restoreGraphicsState()
		}
		Theme.ground.setFill()
		NSRect(x: endW, y: 5, width: 1, height: bounds.height - 10).fill()
		NSRect(x: bounds.width - endW - 1, y: 5, width: 1, height: bounds.height - 10).fill()
		for (glyph, cx) in [(left, endW / 2), (right, bounds.width - endW / 2)] {
			let g = NSAttributedString.styled(glyph, Theme.mono(12, bold: true), Theme.accent)
			let s = g.size()
			g.draw(at: NSPoint(x: (cx - s.width / 2).rounded(), y: ((bounds.height - s.height) / 2).rounded()))
		}
		let l = label
		let s = l.size()
		l.draw(at: NSPoint(x: ((bounds.width - s.width) / 2).rounded(), y: ((bounds.height - s.height) / 2).rounded()))
	}

	override func mouseMoved(with e: NSEvent) { hover = zone(e) }
	override func mouseExited(with e: NSEvent) { hover = nil }

	override func mouseDown(with e: NSEvent) {
		let z = zone(e)
		if z != 0 {
			step?(z)
		} else if let m = menu_?() {
			m.appearance = NSAppearance(named: .darkAqua)
			m.font = Theme.mono(12)
			m.popUp(positioning: nil, at: NSPoint(x: endW, y: bounds.height + 4), in: self)
		}
	}

	override func scrollWheel(with e: NSEvent) {
		guard scrolls else { return super.scrollWheel(with: e) }
		scrollRemainder += e.hasPreciseScrollingDeltas ? e.scrollingDeltaY / 12 : e.scrollingDeltaY
		let n = Int(scrollRemainder)
		guard n != 0 else { return }
		scrollRemainder -= CGFloat(n)
		step?(n > 0 ? 1 : -1)
	}
}

// The Lemus machines down the left, the most recently built first, with when: click one (or ↑ ↓
// while the list has the keys, ⌘↑ ⌘↓ anywhere) to load it; each keeps its own state. Scrolls
// when they don't all fit.
final class InstrumentList: NSView {
	var plugins: [TDPluginInfo] = [] { didSet { clampScroll(); needsDisplay = true } }
	var current: String? { didSet { if current != oldValue { revealCurrent(); needsDisplay = true } } }
	var choose: ((TDPluginInfo) -> Void)?
	private var hoverRow: Int?
	private var scroll: CGFloat = 0
	private let rowH: CGFloat = 40
	private let top: CGFloat = 44
	override var isFlipped: Bool { true }
	override var acceptsFirstResponder: Bool { true }
	override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }

	override init(frame: NSRect) {
		super.init(frame: frame)
		addTrackingArea(NSTrackingArea(rect: .zero, options: [.mouseMoved, .mouseEnteredAndExited, .activeInActiveApp, .inVisibleRect], owner: self))
	}
	required init?(coder: NSCoder) { fatalError() }

	private var currentRow: Int? { plugins.firstIndex { $0.name == current } }
	private var maxScroll: CGFloat { max(0, top + CGFloat(plugins.count) * rowH + 12 - bounds.height) }
	private func clampScroll() { scroll = max(0, min(maxScroll, scroll)) }
	override func resizeSubviews(withOldSize oldSize: NSSize) {
		clampScroll()
		revealCurrent()
	}

	// Scrolls just enough to show the current one (not before the list has its height: it would
	// scroll the top rows away).
	private func revealCurrent() {
		guard let i = currentRow, bounds.height > top + rowH else { return }
		let y = top + CGFloat(i) * rowH
		if y - scroll < top { scroll = y - top } else if y + rowH - scroll > bounds.height - 8 { scroll = y + rowH - bounds.height + 8 }
		clampScroll()
	}

	override func draw(_ dirty: NSRect) {
		Theme.panel.setFill()
		dirty.intersection(bounds).fill()
		NSGraphicsContext.saveGraphicsState()
		NSRect(x: 0, y: top - 6, width: bounds.width, height: bounds.height - top + 6).clip()
		for (i, p) in plugins.enumerated() {
			let r = NSRect(x: 8, y: top + CGFloat(i) * rowH - scroll, width: bounds.width - 16, height: rowH - 4)
			guard r.maxY > top - 6, r.minY < bounds.height else { continue }
			let on = p.name == current
			if on || hoverRow == i {
				(on ? Theme.selection : Theme.well).setFill()
				NSBezierPath(roundedRect: r, xRadius: 6, yRadius: 6).fill()
			}
			if on {
				Theme.accent.setFill()
				NSBezierPath(roundedRect: NSRect(x: r.minX, y: r.minY + 8, width: 3, height: r.height - 16), xRadius: 1.5, yRadius: 1.5).fill()
			}
			NSAttributedString.styled(p.machineName, Theme.mono(12, bold: true), on ? Theme.title : Theme.ink)
				.draw(with: NSRect(x: r.minX + 12, y: r.minY + 3, width: r.width - 18, height: 17), options: [.usesLineFragmentOrigin, .truncatesLastVisibleLine])
			NSAttributedString.styled(p.version + (p.isEffect ? "  effect" : "") + "  " + Self.when(p.built), Theme.mono(10.5), Theme.muted)
				.draw(with: NSRect(x: r.minX + 12, y: r.minY + 19, width: r.width - 18, height: 15), options: [.usesLineFragmentOrigin, .truncatesLastVisibleLine])
		}
		NSGraphicsContext.restoreGraphicsState()
		Theme.panel.setFill()
		NSRect(x: 0, y: 0, width: bounds.width, height: top - 6).fill()
		let focused = window?.firstResponder === self && window?.isKeyWindow == true
		NSAttributedString.styled("MACHINES", Theme.mono(11, bold: true), focused ? Theme.accent : Theme.muted, kern: 0.8)
			.draw(at: NSPoint(x: 20, y: 16))
		if plugins.isEmpty {
			NSAttributedString.styled("no Lemus AUs in\nComponents", Theme.mono(11), Theme.muted).draw(at: NSPoint(x: 20, y: top + 4))
		}
		Theme.rule.setFill()
		NSRect(x: bounds.width - 1, y: 0, width: 1, height: bounds.height).fill()
	}

	// When a plugin was built: the time today, else the day.
	static func when(_ d: Date) -> String {
		let f = DateFormatter()
		f.dateFormat = Calendar.current.isDateInToday(d) ? "HH:mm" : "d MMM"
		return f.string(from: d)
	}

	private func row(_ e: NSEvent) -> Int? {
		let p = convert(e.locationInWindow, from: nil)
		guard p.y >= top - 6 else { return nil }
		let i = Int(floor((p.y + scroll - top + 2) / rowH))
		return i >= 0 && i < plugins.count ? i : nil
	}
	override func mouseMoved(with e: NSEvent) { let h = row(e); if h != hoverRow { hoverRow = h; needsDisplay = true } }
	override func mouseExited(with e: NSEvent) { hoverRow = nil; needsDisplay = true }
	override func mouseDown(with e: NSEvent) {
		window?.makeFirstResponder(self)
		if let i = row(e), plugins[i].name != current { choose?(plugins[i]) }
		needsDisplay = true
	}

	override func scrollWheel(with e: NSEvent) {
		scroll -= e.hasPreciseScrollingDeltas ? e.scrollingDeltaY : e.scrollingDeltaY * rowH
		clampScroll()
		hoverRow = row(e)
		needsDisplay = true
	}

	// The next or previous instrument after the current one (wrapping).
	func step(_ d: Int) {
		guard !plugins.isEmpty else { return }
		let next = currentRow.map { ($0 + d + plugins.count) % plugins.count } ?? (d > 0 ? 0 : plugins.count - 1)
		choose?(plugins[next])
	}

	override func keyDown(with e: NSEvent) {
		switch e.keyCode {
		case 125: step(1)
		case 126: step(-1)
		default: super.keyDown(with: e)
		}
	}
	override func becomeFirstResponder() -> Bool { needsDisplay = true; return true }
	override func resignFirstResponder() -> Bool { needsDisplay = true; return true }
}
