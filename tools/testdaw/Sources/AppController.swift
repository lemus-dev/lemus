// The window and everything behind it: the plugin (reloaded when its bundle changes) and its
// effects, the computer keyboard as a tracker's, the keys on screen, the transport for plugins that
// sync to the host, and what's open (kept between runs).
import AppKit

private let barH: CGFloat = 58
private let footerH: CGFloat = 26
private let margin: CGFloat = 16
private let tabsH: CGFloat = 30
private let keysH: CGFloat = 84   // the keys on screen, and the octave and velocity beside them
private let keysSideW: CGFloat = 196
private let barMinWidth: CGFloat = 900
private let sideW: CGFloat = 236 // the machine list down the left
private let lemusMaker: OSType = 0x4C6D_7573 // 'Lmus'

// The computer keyboard as a tracker's (Onyx's): Z to / from the octave chosen, Q to P an octave
// up, by where the keys sit (US key codes), so any layout plays the same shape.
private let trackerKeys: [UInt16: Int] = [
	6: 0, 1: 1, 7: 2, 2: 3, 8: 4, 9: 5, 5: 6, 11: 7, 4: 8, 45: 9, 38: 10, 46: 11, // Z S X D C V G B H N J M
	43: 12, 37: 13, 47: 14, 41: 15, 44: 16, // , L . ; /
	12: 12, 19: 13, 13: 14, 20: 15, 14: 16, 15: 17, 23: 18, 17: 19, 22: 20, 16: 21, 26: 22, 32: 23, // Q 2 W 3 E R 5 T 6 Y 7 U
	34: 24, 25: 25, 31: 26, 29: 27, 35: 28, // I 9 O 0 P
]
private let octaveDownKey: UInt16 = 33, octaveUpKey: UInt16 = 30 // [ ]
private let spaceKey: UInt16 = 49

// An effect after the plugin: its loaded copy, its panel, and what the reload watch compares.
final class EffectUnit {
	let info: TDPluginInfo
	let plugin: TDLoadedPlugin
	let view: NSView?
	var size: NSSize
	var stamp: String
	var pending = ""
	init(info: TDPluginInfo, plugin: TDLoadedPlugin, view: NSView?) {
		self.info = info
		self.plugin = plugin
		self.view = view
		size = view?.frame.size ?? .zero
		stamp = info.stamp
	}
}

struct EffectSlot: Codable {
	var plugin: String
	var bypass = false
}

// What's open, kept in session.json between runs.
struct Session: Codable {
	var plugin: String?
	var effects: [EffectSlot] = []
	var bpm: Double = 120
}

private let supportDir = FileManager.default.homeDirectoryForCurrentUser
	.appendingPathComponent("Library/Application Support/Test DAW")

// The main window: a key that nothing took (macOS's error sound) goes in keys.log, so a key that
// still beeps can be traced.
final class MainWindow: NSWindow {
	static var trace = false
	override func sendEvent(_ e: NSEvent) {
		if MainWindow.trace, e.type == .keyDown || e.type == .keyUp {
			let line = "\(Date()) reached the window: \(e.type == .keyDown ? "down" : "up") \(e.keyCode)\n"
			let url = supportDir.appendingPathComponent("keys.log")
			if let h = try? FileHandle(forWritingTo: url) { h.seekToEndOfFile(); h.write(line.data(using: .utf8)!); try? h.close() }
		}
		super.sendEvent(e)
	}
	override func noResponder(for selector: Selector) {
		if selector == #selector(NSResponder.keyDown(with:)), let e = NSApp.currentEvent {
			let line = "\(Date()) no responder for key \(e.keyCode) (first responder \(firstResponder.map { String(describing: type(of: $0)) } ?? "nil"))\n"
			let url = supportDir.appendingPathComponent("keys.log")
			if let h = try? FileHandle(forWritingTo: url) { h.seekToEndOfFile(); h.write(line.data(using: .utf8)!); try? h.close() } else { try? line.write(to: url, atomically: true, encoding: .utf8) }
		}
		super.noResponder(for: selector)
	}
}

final class FlippedView: NSView {
	var background: NSColor?
	var onResize: (() -> Void)?
	override var isFlipped: Bool { true }
	override func resizeSubviews(withOldSize oldSize: NSSize) { onResize?() }
	override func draw(_ dirty: NSRect) {
		if let background { background.setFill(); dirty.intersection(bounds).fill() }
	}
}

final class AppController: NSObject, NSApplicationDelegate, NSWindowDelegate, NSMenuDelegate {
	private let engine = TDEngine()
	private var window: NSWindow!
	private let root = FlippedView()
	private let bar = Bar()
	private let host = FlippedView()   // the plugin's box: border, rounded corners
	private let scaler = FlippedView() // holds the panel shown
	private let tabs = TabStrip()
	private var fx: [EffectUnit?] = [] // one per session.effects (nil: not found)
	private var shown = 0              // the panel in the box: 0 the plugin, n effect n
	private let list = PluginList()
	private let side = InstrumentList()
	private var sideShown = true
	private let footer = FlippedView()
	private let footerText = label("", size: 11)
	private let titleLabel = label("Test DAW", size: 15, colour: Theme.title, bold: true)
	private let play = PlayButton()
	private let bpmLabel = label("BPM", size: 12, bold: true)
	private let bpm = NumberField()
	private let statusLabel = label("", size: 11, bold: true)
	private let meter = Meter()
	private let keysSide = FlippedView() // the octave, the velocity, the note under the mouse
	private let octaveStep = Stepper("Octave 3")
	private let velocityStep = Stepper("Velocity 100")
	private let keysHint = label("", size: 11)
	private let keyboard = KeyboardView()

	private var octave = 3   // the Z row's: C-3 = MIDI 48
	private var velocity = 100
	private var heldKeys: [UInt16: Int] = [:] // key code → the note it holds
	private var mouseNotes: Set<Int> = []
	private var midiIn = [UInt8](repeating: 0, count: 128)
	private var kit: DrumKit?
	private var hoverNote: Int?

	private var session = Session()
	private var states: [String: Data] = [:]
	private var plugins: [TDPluginInfo] = []
	private var loaded: TDLoadedPlugin?
	private var pluginView: NSView?
	private var pluginSize = NSSize.zero
	private var loadedStamp = ""
	private var pendingStamp = ""
	private var reloads = 0
	private var saveWork: DispatchWorkItem?
	private var statusWork: DispatchWorkItem?
	private var ticks = 0
	private var ready = false
	private var pendingOpen: [URL] = []
	private var background = false
	private var selfTest = false
	private var keyLog = false // --key-log: where each key went, in keys.log
	private var selfTestPeak: Float = 0

	private var sessionURL: URL { supportDir.appendingPathComponent("session.json") }
	private var statesURL: URL { supportDir.appendingPathComponent("states.plist") }

	// MARK: launch

	func applicationDidFinishLaunching(_ note: Notification) {
		Theme.registerFonts()
		let d = UserDefaults.standard
		if let o = d.object(forKey: "octave") as? Int { octave = max(0, min(8, o)) }
		if let v = d.object(forKey: "velocity") as? Int { velocity = max(1, min(127, v)) }
		if let b = d.object(forKey: "machineList") as? Bool { sideShown = b }
		try? FileManager.default.createDirectory(at: supportDir, withIntermediateDirectories: true)
		TDLoadedPlugin.removeStaleCopies()
		buildMenu()
		buildWindow()
		var err: NSString?
		if !engine.start(&err) { status("audio: \(err ?? "failed")", Theme.red) }
		engine.setNotes(nil, count: 0, loopBeats: 4096)
		plugins = TDPluginInfo.scan()
		list.plugins = plugins
		side.plugins = lemusMachines(plugins)
		if let data = try? Data(contentsOf: statesURL),
		   let s = try? PropertyListSerialization.propertyList(from: data, format: nil) as? [String: Data] { states = s }
		if let data = try? Data(contentsOf: sessionURL), let s = try? JSONDecoder().decode(Session.self, from: data) { session = s }
		engine.bpm = session.bpm
		bpm.value = session.bpm

		var args = Array(CommandLine.arguments.dropFirst())
		while !args.isEmpty {
			let a = args.removeFirst()
			if a == "--background" { background = true } else if a == "--self-test" { selfTest = true } else if a == "--mute" { engine.mute = true } else if a == "--key-log" { keyLog = true; MainWindow.trace = true } else if !a.hasPrefix("-") { pendingOpen.append(URL(fileURLWithPath: a)) }
		}
		ready = true
		if let name = session.plugin, let info = pluginInfo(named: name) { load(info, state: states[name]) }
		syncEffects()
		open(pendingOpen)
		pendingOpen = []
		setOctave(octave)
		setVelocity(velocity)
		refreshShown()
		fitWindow()
		updateFooter()
		writeStatus()

		Timer.scheduledTimer(withTimeInterval: 0.5, repeats: true) { [weak self] _ in self?.tick() }
		let ui = Timer(timeInterval: 1.0 / 60, repeats: true) { [weak self] _ in self?.frame() }
		RunLoop.main.add(ui, forMode: .common)
		// (not `self?.trackerKey(e) ?? e`: a key it plays returns nil, and `?? e` would pass it on to
		// the panel too, which beeps at it)
		NSEvent.addLocalMonitorForEvents(matching: [.keyDown, .keyUp]) { [weak self] e in
			guard let self else { return e }
			return self.trackerKey(e)
		}
		NotificationCenter.default.addObserver(forName: NSTextInputContext.keyboardSelectionDidChangeNotification, object: nil, queue: .main) { [weak self] _ in
			self?.updateKeyChars()
		}
		if background { window.orderFront(nil) } else {
			window.makeKeyAndOrderFront(nil)
			NSApp.activate(ignoringOtherApps: true)
		}
		if selfTest { runSelfTest() }
	}

	// --self-test: Z typed as the app gets it (through the event queue), held half a second; writes
	// what played to self-test.json, then quits.
	private func runSelfTest() {
		engine.mute = true
		func key(_ type: NSEvent.EventType, _ code: UInt16) -> NSEvent? {
			NSEvent.keyEvent(with: type, location: .zero, modifierFlags: [], timestamp: ProcessInfo.processInfo.systemUptime,
			                 windowNumber: window.windowNumber, context: nil, characters: "z", charactersIgnoringModifiers: "z",
			                 isARepeat: false, keyCode: code)
		}
		DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { [self] in
			let quiet = selfTestPeak
			selfTestPeak = 0
			engine.record(1.5)
			if let e = key(.keyDown, 6) { NSApp.postEvent(e, atStart: false) }
			DispatchQueue.main.asyncAfter(deadline: .now() + 0.2) { [self] in
				let held = Array(keyboard.held).sorted()
				DispatchQueue.main.asyncAfter(deadline: .now() + 0.4) { [self] in
					let played = selfTestPeak
					if let e = key(.keyUp, 6) { NSApp.postEvent(e, atStart: false) }
					DispatchQueue.main.asyncAfter(deadline: .now() + 0.3) { [self] in
						let r: [String: Any] = ["plugin": loaded?.info.name ?? "", "quietPeak": quiet, "playedPeak": played,
						                        "heldWhilePlaying": held, "heldAfter": Array(keyboard.held).sorted()]
						if let d = try? JSONSerialization.data(withJSONObject: r, options: [.prettyPrinted, .sortedKeys]) {
							try? d.write(to: supportDir.appendingPathComponent("self-test.json"), options: .atomic)
						}
						try? engine.recorded().write(to: supportDir.appendingPathComponent("self-test.f32"), options: .atomic)
						NSApp.terminate(nil)
					}
				}
			}
		}
	}

	func application(_ app: NSApplication, open urls: [URL]) {
		if ready { open(urls) } else { pendingOpen += urls }
	}

	private func open(_ urls: [URL]) {
		for u in urls where u.pathExtension == "component" {
			let path = u.standardizedFileURL.path
			if let info = plugins.first(where: { URL(fileURLWithPath: $0.bundlePath).standardizedFileURL.path == path }) ?? TDPluginInfo.infos(forBundle: path, named: path).first {
				switchPlugin(to: info)
			}
		}
	}

	func applicationShouldTerminateAfterLastWindowClosed(_ app: NSApplication) -> Bool { true }

	func applicationWillTerminate(_ note: Notification) {
		releaseKeys()
		saveWork?.perform()
		saveStates()
		engine.playing = false
		engine.setUnit(nil, channels: 2, effect: false, midi: false)
		engine.setEffects(nil, channels: nil, bypass: nil, count: 0)
		pluginView?.removeFromSuperview()
		pluginView = nil
		loaded?.dispose()
		for case let u? in fx {
			u.view?.removeFromSuperview()
			u.plugin.dispose()
		}
		writeStatus(running: false)
	}

	func windowDidResignKey(_ note: Notification) { releaseKeys() }

	// MARK: window

	private func buildWindow() {
		window = MainWindow(contentRect: NSRect(x: 0, y: 0, width: 1100, height: 700),
		                  styleMask: [.titled, .closable, .miniaturizable, .fullSizeContentView],
		                  backing: .buffered, defer: false)
		window.titlebarAppearsTransparent = true
		window.titleVisibility = .hidden
		window.title = "Test DAW"
		window.appearance = NSAppearance(named: .darkAqua)
		window.backgroundColor = Theme.ground
		window.delegate = self
		window.isReleasedWhenClosed = false
		window.setFrameAutosaveName("Test DAW main")
		window.contentView = root
		root.background = Theme.ground
		root.onResize = { [weak self] in self?.layout() }

		for v in [host, keysSide, keyboard, bar, footer, side] as [NSView] { root.addSubview(v) }
		side.isHidden = !sideShown
		for v in [octaveStep, velocityStep, keysHint] as [NSView] { keysSide.addSubview(v) }
		octaveStep.step = { [weak self] d in self?.setOctave((self?.octave ?? 3) + d) }
		octaveStep.scrolls = true
		octaveStep.toolTip = "The computer keyboard's octave: Z to / play from C of it, Q to P an octave up ([ ] or ⌥↓ ↑ change it)"
		velocityStep.step = { [weak self] d in
			guard let self else { return }
			self.setVelocity(d > 0 ? min(127, self.velocity + 10 - self.velocity % 10) : max(1, self.velocity - (self.velocity % 10 == 0 ? 10 : self.velocity % 10)))
		}
		velocityStep.scrolls = true
		velocityStep.menu_ = { [weak self] in self?.velocityMenu() ?? NSMenu() }
		velocityStep.toolTip = "The velocity the computer keyboard and the keys on screen play (Shift: 127, or a drum machine's accent)"
		keyboard.play = { [weak self] n, on in self?.mouseNote(n, on) }
		keyboard.hoverNote = { [weak self] n in self?.hoverNote = n; self?.updateKeysHint() }
		host.background = Theme.panel
		host.addSubview(list)
		host.addSubview(scaler)
		for v in [host, keyboard] as [NSView] {
			v.wantsLayer = true
			v.layer?.cornerRadius = v === host ? 10 : 6
			v.layer?.masksToBounds = true
			v.layer?.borderWidth = 1
			v.layer?.borderColor = Theme.rule.cgColor
		}
		footer.background = Theme.panel
		footer.addSubview(footerText)
		for v in [titleLabel, tabs, play, bpmLabel, bpm, meter] as [NSView] { bar.addSubview(v) }
		footer.addSubview(statusLabel)
		statusLabel.alignment = .right
		statusLabel.lineBreakMode = .byTruncatingTail
		// The macOS 14 SDK stopped clipping views to their bounds; these draw edge to edge.
		for v in [root, host, list, side, bar, footer, tabs, play, meter, keyboard, keysSide] as [NSView] { v.clipsToBounds = true }

		play.action = { [weak self] in self?.togglePlay() }
		play.toolTip = "The transport, for plugins that follow the host's tempo and play position (Space)"
		bpm.range = 20...300
		bpm.commit = { [weak self] v in self?.setBPM(v) }
		list.choose = { [weak self] info in self?.switchPlugin(to: info) }
		side.choose = list.choose
		tabs.select = { [weak self] i in
			guard let self else { return }
			// the plugin's tab, clicked while it shows: the plugin menu (any AU, None, Reload, Open)
			if i == 0, self.shown == 0 {
				let m = self.pluginMenu()
				m.appearance = NSAppearance(named: .darkAqua)
				m.font = Theme.mono(12)
				m.popUp(positioning: nil, at: NSPoint(x: 0, y: self.tabs.bounds.height + 4), in: self.tabs)
				return
			}
			self.shown = i
			self.refreshShown()
			self.fitWindow()
		}
		tabs.bypass = { [weak self] i in if i > 0 { self?.toggleBypass(i - 1) } }
		tabs.remove = { [weak self] i in if i > 0 { self?.removeEffect(i - 1) } }
		tabs.addMenu = { [weak self] in self?.effectMenu() ?? NSMenu() }
		NotificationCenter.default.addObserver(forName: NSView.frameDidChangeNotification, object: nil, queue: .main) { [weak self] n in
			guard let self, let v = n.object as? NSView else { return }
			if v === self.pluginView, v.frame.size != self.pluginSize {
				self.pluginSize = v.frame.size
				self.fitWindow()
			} else if let u = self.fx.first(where: { $0?.view === v }) ?? nil, v.frame.size != u.size {
				u.size = v.frame.size
				self.fitWindow()
			}
		}
		window.center()
	}

	// The box is as wide as the widest panel of the plugin and its effects (so the window keeps
	// its width), and as tall as the one shown.
	private var pluginArea: NSSize {
		var w = pluginView != nil ? pluginSize.width : 640
		for case let u? in fx where u.view != nil { w = max(w, u.size.width) }
		let h = shownView != nil ? shownSize.height : shown == 0 ? max(420, list.wantedHeight) : 300
		return NSSize(width: w.rounded(), height: h.rounded())
	}

	private var shownView: NSView? { shown == 0 ? pluginView : shown - 1 < fx.count ? fx[shown - 1]?.view : nil }
	private var shownSize: NSSize { shown == 0 ? pluginSize : shown - 1 < fx.count ? fx[shown - 1]?.size ?? .zero : .zero }

	// Puts the chosen tab's panel in the box.
	private func refreshShown() {
		if shown > fx.count { shown = 0 }
		let v = shownView
		for sub in scaler.subviews where sub !== v { sub.removeFromSuperview() }
		if let v, v.superview !== scaler {
			v.setFrameOrigin(.zero)
			scaler.addSubview(v)
		}
		scaler.isHidden = v == nil
		list.isHidden = !(shown == 0 && pluginView == nil)
		updateTabs()
		layout()
	}

	private func updateTabs() {
		var t = [TabStrip.Tab(title: (loaded?.info.shortName ?? "no plugin") + "  ▾", effect: false, bypass: false, missing: false)]
		for (i, e) in session.effects.enumerated() {
			let u = i < fx.count ? fx[i] : nil
			t.append(TabStrip.Tab(title: u?.info.shortName ?? e.plugin, effect: true, bypass: e.bypass, missing: u == nil))
		}
		tabs.tabs = t
		tabs.selected = shown
	}

	private func layout() {
		let b = root.bounds
		bar.frame = NSRect(x: 0, y: 0, width: b.width, height: barH)
		footer.frame = NSRect(x: 0, y: b.height - footerH, width: b.width, height: footerH)
		footerText.sizeToFit()
		statusLabel.sizeToFit()
		let fh = footerText.frame.height
		let sw = min(statusLabel.frame.width, (b.width - 32) * 0.55)
		statusLabel.frame = NSRect(x: b.width - 16 - sw, y: ((footerH - fh) / 2).rounded(), width: sw, height: fh)
		footerText.frame = NSRect(x: 16, y: ((footerH - fh) / 2).rounded(), width: max(0, b.width - 32 - sw - 16), height: fh)
		// The machine list down the left; right of it the plugin over the keys, centred.
		let left = sideShown ? sideW : 0
		side.frame = NSRect(x: 0, y: barH, width: sideW, height: max(0, b.height - barH - footerH))
		let area = pluginArea
		let x0 = left + max(margin, ((b.width - left - area.width) / 2).rounded())
		host.frame = NSRect(x: x0, y: barH + 12, width: area.width, height: area.height)
		// the keys stay above the footer, whatever the window's height
		let keysY = b.height - footerH - 12 - keysH
		keysSide.frame = NSRect(x: x0, y: keysY, width: keysSideW, height: keysH)
		keyboard.frame = NSRect(x: x0 + keysSideW + 10, y: keysY, width: max(100, area.width - keysSideW - 10), height: keysH)
		layoutKeysSide()
		list.frame = host.bounds
		if let v = shownView {
			let sz = shownSize
			scaler.frame = NSRect(x: ((area.width - sz.width) / 2).rounded(), y: 0, width: sz.width, height: sz.height)
			if v.frame.origin != .zero { v.setFrameOrigin(.zero) }
		}

		// the bar: the title, the plugin's and effects' tabs, the transport, the meter
		titleLabel.sizeToFit()
		titleLabel.frame.origin = NSPoint(x: 84, y: ((barH - titleLabel.frame.height) / 2).rounded())
		let meterW: CGFloat = 250
		meter.frame = NSRect(x: b.width - meterW - 14, y: ((barH - 30) / 2).rounded(), width: meterW, height: 30)
		bpm.frame = NSRect(x: meter.frame.minX - 24 - 70, y: ((barH - 34) / 2).rounded(), width: 70, height: 34)
		bpmLabel.sizeToFit()
		bpmLabel.frame.origin = NSPoint(x: bpm.frame.minX - 8 - bpmLabel.frame.width, y: ((barH - bpmLabel.frame.height) / 2).rounded())
		play.frame = NSRect(x: bpmLabel.frame.minX - 16 - 48, y: ((barH - 34) / 2).rounded(), width: 48, height: 34)
		let tabsX = titleLabel.frame.maxX + 22
		tabs.frame = NSRect(x: tabsX, y: ((barH - tabsH) / 2).rounded(), width: max(0, play.frame.minX - 16 - tabsX), height: tabsH)
	}

	private func layoutKeysSide() {
		let w = keysSide.bounds.width
		octaveStep.frame = NSRect(x: 0, y: 0, width: w, height: 28)
		velocityStep.frame = NSRect(x: 0, y: 34, width: w, height: 28)
		keysHint.sizeToFit()
		keysHint.frame = NSRect(x: 2, y: keysH - keysHint.frame.height, width: w - 2, height: keysHint.frame.height)
		keysHint.alignment = .left
	}

	// Sizes the window to its contents, keeping its top edge.
	private func fitWindow() {
		let area = pluginArea
		let height = barH + 12 + area.height + 12 + keysH + 12 + footerH
		var size = NSSize(width: max(barMinWidth, (sideShown ? sideW : 0) + area.width + 2 * margin), height: height)
		if let screen = (window.screen ?? NSScreen.main)?.visibleFrame { size.height = min(size.height, screen.height) }
		window.contentMinSize = size
		window.contentMaxSize = size
		var f = window.frame
		let top = f.maxY
		f.size = window.frameRect(forContentRect: NSRect(origin: .zero, size: size)).size
		f.origin.y = top - f.height
		window.setFrame(f, display: true)
		layout()
	}

	// MARK: the keys

	// Note keys play the plugin whatever has the focus in the window, its panel too (as in Onyx),
	// even with no window key, except while typing in a text field or in another window (an open
	// panel, an alert). Other keys (Esc, ?, a panel's own) go where they would.
	private var typing: Bool { (NSApp.keyWindow ?? window).firstResponder is NSText || NSApp.modalWindow != nil }

	// A key in another window of ours that is on screen (an open panel, an alert) goes there; one
	// in a window the plugin's toolkit keeps off screen, or in none, plays.
	private func ours(_ e: NSEvent) -> Bool {
		guard let w = e.window, w !== window else { return true }
		return !w.isVisible
	}

	private func trackerKey(_ e: NSEvent) -> NSEvent? {
		if keyLog, e.type == .keyDown {
			let w = e.window.map { $0 === window ? "main" : String(describing: type(of: $0)) + " \($0.frame)" } ?? "nil"
			let line = "\(Date()) key \(e.keyCode) window \(w) keyWindow \(NSApp.keyWindow.map { String(describing: type(of: $0)) } ?? "nil") isKey \(window.isKeyWindow) active \(NSApp.isActive) responder \(window.firstResponder.map { String(describing: type(of: $0)) } ?? "nil") typing \(typing)\n"
			let url = supportDir.appendingPathComponent("keys.log")
			if let h = try? FileHandle(forWritingTo: url) { h.seekToEndOfFile(); h.write(line.data(using: .utf8)!); try? h.close() } else { try? line.write(to: url, atomically: true, encoding: .utf8) }
		}
		if e.type == .keyUp {
			guard let n = heldKeys.removeValue(forKey: e.keyCode) else { return e }
			noteOffIfFree(n)
			showHeld()
			return nil
		}
		guard ours(e), !typing else { return e }
		let mods = e.modifierFlags.intersection([.command, .control, .option, .shift])
		if mods == [.option], e.keyCode == 125 || e.keyCode == 126 {
			setOctave(octave + (e.keyCode == 126 ? 1 : -1))
			return nil
		}
		guard mods.subtracting(.shift).isEmpty else { return e }
		if e.keyCode == spaceKey, mods.isEmpty {
			if !e.isARepeat { togglePlay() }
			return nil
		}
		if mods.isEmpty, e.keyCode == octaveDownKey || e.keyCode == octaveUpKey {
			if !e.isARepeat { setOctave(octave + (e.keyCode == octaveUpKey ? 1 : -1)) }
			return nil
		}
		guard let offset = trackerKeys[e.keyCode] else { return e }
		guard !e.isARepeat, heldKeys[e.keyCode] == nil else { return nil }
		let n = (octave + 1) * 12 + offset
		guard (0...127).contains(n) else { return nil }
		if !isHeld(n) { engine.sendMIDI(0x90, data1: UInt8(n), data2: UInt8(velocityFor(accent: mods.contains(.shift)))) }
		heldKeys[e.keyCode] = n
		showHeld()
		return nil
	}

	private func velocityFor(accent: Bool) -> Int {
		if let kit { return accent ? kit.accent : kit.normal }
		return accent ? 127 : velocity
	}

	private func isHeld(_ n: Int) -> Bool { heldKeys.values.contains(n) || mouseNotes.contains(n) }

	private func noteOffIfFree(_ n: Int) {
		if !isHeld(n) { engine.sendMIDI(0x80, data1: UInt8(n), data2: 0) }
	}

	private func mouseNote(_ n: Int, _ on: Bool) {
		if on {
			let was = isHeld(n)
			mouseNotes.insert(n)
			if !was { engine.sendMIDI(0x90, data1: UInt8(n), data2: UInt8(velocityFor(accent: NSEvent.modifierFlags.contains(.shift)))) }
		} else {
			mouseNotes.remove(n)
			noteOffIfFree(n)
		}
		showHeld()
	}

	private func releaseKeys() {
		for n in Set(heldKeys.values).union(mouseNotes) { engine.sendMIDI(0x80, data1: UInt8(n), data2: 0) }
		heldKeys = [:]
		mouseNotes = []
		showHeld()
	}

	private func showHeld() {
		var h = Set(heldKeys.values).union(mouseNotes)
		for (i, on) in midiIn.enumerated() where on != 0 { h.insert(i) }
		keyboard.held = h
		updateKeysHint()
	}

	private func setOctave(_ o: Int) {
		octave = max(0, min(8, o))
		octaveStep.title = "Octave \(octave)"
		keyboard.octave = octave
		UserDefaults.standard.set(octave, forKey: "octave")
		updateKeyChars()
		layoutKeysSide()
	}

	private func setVelocity(_ v: Int) {
		velocity = max(1, min(127, v))
		velocityStep.title = kit != nil ? "Velocity kit" : "Velocity \(velocity)"
		UserDefaults.standard.set(velocity, forKey: "velocity")
		layoutKeysSide()
	}

	private func velocityMenu() -> NSMenu {
		let m = NSMenu()
		for v in [1, 20, 40, 64, 80, 100, 110, 127] {
			let i = item("\(v)") { [weak self] in self?.setVelocity(v) }
			i.state = v == velocity ? .on : .off
			m.addItem(i)
		}
		return m
	}

	// The letters on the keys on screen, as the current layout prints them: the Z row's up to B,
	// the Q row's from the next C (, L . ; / play those notes too).
	private func updateKeyChars() {
		var chars: [Int: String] = [:]
		let base = (octave + 1) * 12
		let upperRow: Set<UInt16> = [12, 19, 13, 20, 14, 15, 23, 17, 22, 16, 26, 32, 34, 25, 31, 29, 35]
		for (code, offset) in trackerKeys where (offset < 12) != upperRow.contains(code) {
			chars[base + offset] = KeyCaps.char(code)
		}
		keyboard.keyChars = chars
		updateKeysHint()
	}

	private func updateKeysHint() {
		if let n = hoverNote ?? keyboard.held.max() {
			keysHint.stringValue = "\(noteName(n))  \(n)" + (kit?.names[n].map { "  \($0)" } ?? "")
			keysHint.textColor = Theme.inkSoft
		} else {
			keysHint.stringValue = "keys \(KeyCaps.char(6))–\(KeyCaps.char(44))  \(KeyCaps.char(12))–\(KeyCaps.char(35))  octave \(KeyCaps.char(octaveDownKey)) \(KeyCaps.char(octaveUpKey))"
			keysHint.textColor = Theme.muted
		}
		layoutKeysSide()
	}

	// MARK: transport

	private func togglePlay() {
		engine.playing = !engine.playing
		writeStatus()
	}

	private func setBPM(_ v: Double) {
		session.bpm = max(20, min(300, v))
		engine.bpm = session.bpm
		bpm.value = session.bpm
		scheduleSave()
	}

	// MARK: plugin

	private func pluginInfo(named name: String) -> TDPluginInfo? {
		if name.hasPrefix("/") {
			let path = URL(fileURLWithPath: name).standardizedFileURL.path
			return plugins.first { URL(fileURLWithPath: $0.bundlePath).standardizedFileURL.path == path } ?? TDPluginInfo.infos(forBundle: name, named: name).first
		}
		return plugins.first { $0.name == name }
	}

	private func switchPlugin(to info: TDPluginInfo, saveOld: Bool = true) {
		releaseKeys()
		if saveOld, loaded != nil { captureState() }
		if load(info, state: states[info.name]) {
			session.plugin = info.name
			scheduleSave()
			status("loaded \(info.shortName) \(info.version)", Theme.ok)
		}
	}

	// Loads a fresh copy of the plugin and swaps it in; the old one goes once the audio thread and
	// its view have let go of it.
	@discardableResult
	private func load(_ info: TDPluginInfo, state: Data?, reuse: Bool = true) -> Bool {
		var err: NSString?
		guard let p = TDLoadedPlugin.load(info, engine: engine, reuse: reuse, error: &err) else {
			status("\(info.name): \(err ?? "load failed")", Theme.red)
			list.message = "\(info.name): \(err ?? "load failed")"
			return false
		}
		if let state, !p.restoreState(state) { status("\(info.name): the saved state didn't load", Theme.warn) }
		let old = loaded
		engine.setUnit(p.unit, channels: p.channels, effect: info.isEffect, midi: info.acceptsMIDI)
		loaded = p
		loadedStamp = info.stamp
		pendingStamp = ""
		autoreleasepool {
			pluginView?.removeFromSuperview()
			pluginView = nil
		}
		if let v = p.makeView() {
			v.postsFrameChangedNotifications = true
			pluginSize = v.frame.size
			pluginView = v
		}
		list.message = nil
		if let old { DispatchQueue.main.asyncAfter(deadline: .now() + 0.5) { old.dispose() } }
		side.current = info.name
		kit = DrumMaps.kit(for: info.shortName)
		setVelocity(velocity)
		updateKeysHint()
		refreshShown()
		fitWindow()
		updateFooter()
		writeStatus()
		return true
	}

	private func unloadPlugin() {
		releaseKeys()
		captureState()
		saveStates()
		engine.setUnit(nil, channels: 2, effect: false, midi: false)
		pluginView?.removeFromSuperview()
		pluginView = nil
		if let old = loaded { DispatchQueue.main.asyncAfter(deadline: .now() + 0.5) { old.dispose() } }
		loaded = nil
		loadedStamp = ""
		side.current = nil
		kit = nil
		setVelocity(velocity)
		refreshShown()
		session.plugin = nil
		scheduleSave()
		fitWindow()
		updateFooter()
		writeStatus()
	}

	private func reload(_ why: String) {
		guard let cur = loaded else { return }
		let fresh = pluginInfo(named: cur.info.name) ?? cur.info
		let state = cur.state()
		releaseKeys()
		if !load(fresh, state: state, reuse: false) {
			loadedStamp = fresh.stamp // wait for the next build
		} else {
			reloads += 1
			updateFooter()
			writeStatus()
			let f = DateFormatter()
			f.dateFormat = "HH:mm:ss"
			status("\(why): \(fresh.shortName) \(fresh.version), built \(f.string(from: fresh.built))", Theme.ok)
		}
	}

	private func captureState() {
		if let l = loaded, let d = l.state() { states[l.info.name] = d }
		for (i, u) in fx.enumerated() {
			if let u, let d = u.plugin.state() { states[fxStateKey(i, u.info.name)] = d }
		}
	}

	// The Lemus machines for the list down the left (not the all-machines Lemus shells, whose
	// descriptions emulate nothing), the most recently built first.
	private func lemusMachines(_ all: [TDPluginInfo]) -> [TDPluginInfo] {
		all.filter { $0.manufacturer == lemusMaker && $0.about.contains("Emulation of the ") }
			.sorted {
				if $0.built != $1.built { return $0.built > $1.built }
				return $0.machineName.localizedCaseInsensitiveCompare($1.machineName) == .orderedAscending
			}
	}

	private func toggleSide() {
		sideShown.toggle()
		side.isHidden = !sideShown
		UserDefaults.standard.set(sideShown, forKey: "machineList")
		if !sideShown, window.firstResponder === side { window.makeFirstResponder(nil) }
		fitWindow()
	}

	// MARK: effects

	private func fxStateKey(_ i: Int, _ name: String) -> String { "fx\(i):\(name)" }

	private func loadEffect(_ info: TDPluginInfo, state: Data?) -> EffectUnit? {
		var err: NSString?
		guard let p = TDLoadedPlugin.load(info, engine: engine, reuse: true, error: &err) else {
			status("\(info.shortName): \(err ?? "load failed")", Theme.red)
			return nil
		}
		if let state, !p.restoreState(state) { status("\(info.shortName): the saved state didn't load", Theme.warn) }
		let v = p.makeView()
		v?.postsFrameChangedNotifications = true
		return EffectUnit(info: info, plugin: p, view: v)
	}

	// The engine's chain, from session.effects and the loaded units.
	private func pushChain() {
		var units: [AudioUnit?] = [], channels: [Int32] = [], bypass: [ObjCBool] = []
		for (i, e) in session.effects.enumerated() {
			guard i < fx.count, let u = fx[i] else { continue }
			units.append(u.plugin.unit)
			channels.append(Int32(u.plugin.channels))
			bypass.append(ObjCBool(e.bypass))
		}
		units.withUnsafeBufferPointer { ub in
			channels.withUnsafeBufferPointer { cb in
				bypass.withUnsafeBufferPointer { bb in
					engine.setEffects(ub.baseAddress, channels: cb.baseAddress, bypass: bb.baseAddress, count: units.count)
				}
			}
		}
	}

	private func disposeEffects(_ units: [EffectUnit]) {
		for u in units { u.view?.removeFromSuperview() }
		DispatchQueue.main.asyncAfter(deadline: .now() + 0.5) { units.forEach { $0.plugin.dispose() } }
	}

	// Makes the loaded effects match session.effects: an effect already loaded at the same place
	// stays; others load (with their saved state); the rest go.
	private func syncEffects() {
		var old = fx
		var next: [EffectUnit?] = []
		for (i, e) in session.effects.enumerated() {
			if i < old.count, let u = old[i], u.info.name == e.plugin {
				next.append(u)
				old[i] = nil
			} else if let info = pluginInfo(named: e.plugin) {
				next.append(loadEffect(info, state: states[fxStateKey(i, info.name)]))
			} else {
				status("effect \(e.plugin) not found", Theme.warn)
				next.append(nil)
			}
		}
		fx = next
		pushChain()
		disposeEffects(old.compactMap { $0 })
		refreshShown()
		fitWindow()
	}

	private func addEffect(_ info: TDPluginInfo) {
		guard session.effects.count < 8 else { status("8 effects at most", Theme.warn); return }
		guard let u = loadEffect(info, state: nil) else { return }
		session.effects.append(EffectSlot(plugin: info.name))
		fx.append(u)
		pushChain()
		shown = fx.count
		refreshShown()
		fitWindow()
		scheduleSave()
		status("added \(info.shortName)", Theme.ok)
	}

	private func removeEffect(_ i: Int) {
		guard i < session.effects.count else { return }
		let name = session.effects[i].plugin
		session.effects.remove(at: i)
		let u = i < fx.count ? fx.remove(at: i) : nil
		pushChain()
		if let u { disposeEffects([u]) }
		if shown == i + 1 { shown = i } else if shown > i + 1 { shown -= 1 }
		captureState() // the later effects' states under their new places
		refreshShown()
		fitWindow()
		scheduleSave()
		status("removed \(name)", Theme.inkSoft)
	}

	private func toggleBypass(_ i: Int) {
		guard i < session.effects.count else { return }
		session.effects[i].bypass.toggle()
		pushChain()
		updateTabs()
		scheduleSave()
	}

	private func reloadEffect(_ i: Int, _ info: TDPluginInfo) {
		guard i < fx.count, let old = fx[i] else { return }
		guard let u = loadEffect(info, state: old.plugin.state()) else {
			old.stamp = info.stamp // wait for the next build
			return
		}
		fx[i] = u
		pushChain()
		disposeEffects([old])
		refreshShown()
		fitWindow()
		reloads += 1
		updateFooter()
		writeStatus()
		let f = DateFormatter()
		f.dateFormat = "HH:mm:ss"
		status("rebuilt, reloaded: \(info.shortName) \(info.version), built \(f.string(from: info.built))", Theme.ok)
	}

	private func effectMenu() -> NSMenu {
		let m = NSMenu()
		let effects = plugins.filter(\.isEffect)
		if effects.isEmpty { m.addItem(withTitle: "No effects found", action: nil, keyEquivalent: "") }
		for p in effects { m.addItem(item("\(p.name)   \(p.version)") { [weak self] in self?.addEffect(p) }) }
		return m
	}

	// MARK: files

	private func scheduleSave() {
		guard !selfTest else { return }
		saveWork?.cancel()
		let w = DispatchWorkItem { [weak self] in
			guard let self else { return }
			self.saveWork = nil
			let enc = JSONEncoder()
			enc.outputFormatting = [.prettyPrinted, .sortedKeys]
			if let d = try? enc.encode(self.session) { try? d.write(to: self.sessionURL, options: .atomic) }
			self.writeStatus()
		}
		saveWork = w
		DispatchQueue.main.asyncAfter(deadline: .now() + 0.3, execute: w)
	}

	private func saveStates() {
		guard !selfTest else { return }
		captureState()
		guard !states.isEmpty, let d = try? PropertyListSerialization.data(fromPropertyList: states, format: .binary, options: 0) else { return }
		try? d.write(to: statesURL, options: .atomic)
	}

	// MARK: watching

	private func tick() {
		ticks += 1
		// The plugins: new ones listed; the loaded one reloaded once its new build has stopped
		// changing for one scan.
		let found = TDPluginInfo.scan()
		if found.map({ "\($0.name) \($0.stamp)" }) != plugins.map({ "\($0.name) \($0.stamp)" }) {
			plugins = found
			list.plugins = found
			side.plugins = lemusMachines(found)
		}
		if let cur = loaded, let fresh = pluginInfo(named: cur.info.name), fresh.stamp != loadedStamp {
			if fresh.stamp == pendingStamp { reload("rebuilt, reloaded") } else { pendingStamp = fresh.stamp }
		}
		for (i, u) in fx.enumerated() {
			guard let u, let fresh = pluginInfo(named: u.info.name), fresh.stamp != u.stamp else { continue }
			if fresh.stamp == u.pending { reloadEffect(i, fresh) } else { u.pending = fresh.stamp }
		}
		if ticks % 40 == 0 { saveStates() }
		if ticks % 4 == 0 { updateFooter() }
	}

	private var lastLoad = Date()
	private func frame() {
		var l: Float = 0, r: Float = 0
		engine.peaks(&l, right: &r)
		meter.set(l, r)
		selfTestPeak = max(selfTestPeak, l, r)
		if Date().timeIntervalSince(lastLoad) > 0.5 {
			lastLoad = Date()
			var avg = 0.0, peak = 0.0
			engine.load(&avg, peak: &peak)
			meter.load = loaded == nil ? "" : String(format: "CPU %4.1f%%  peak %4.1f%%", avg * 100, peak * 100)
		}
		if play.playing != engine.playing { play.playing = engine.playing }
		var m = [UInt8](repeating: 0, count: 128)
		m.withUnsafeMutableBufferPointer { engine.midiHeld($0.baseAddress!) }
		if m != midiIn {
			midiIn = m
			showHeld()
		}
	}

	private func status(_ text: String, _ colour: NSColor = Theme.inkSoft) {
		statusLabel.stringValue = text
		statusLabel.textColor = colour
		layout()
		statusWork?.cancel()
		let w = DispatchWorkItem { [weak self] in self?.statusLabel.stringValue = ""; self?.layout() }
		statusWork = w
		DispatchQueue.main.asyncAfter(deadline: .now() + 10, execute: w)
		NSLog("Test DAW: %@", text)
	}

	private func updateFooter() {
		var parts: [String] = []
		if let l = loaded {
			let f = DateFormatter()
			f.dateFormat = "d MMM HH:mm:ss"
			parts.append("\(l.info.shortName) \(l.info.version), built \(f.string(from: l.info.built))" + (reloads > 0 ? ", \(reloads) reload\(reloads == 1 ? "" : "s")" : ""))
		}
		parts.append(String(format: "%.0f Hz / %u", engine.sampleRate, engine.bufferFrames))
		parts.append("\(engine.midiSources) MIDI in")
		footerText.stringValue = parts.joined(separator: "   ·   ")
	}

	// What's open, for tools outside (Claude): ~/Library/Application Support/Test DAW/status.json
	private func writeStatus(running: Bool = true) {
		guard !selfTest else { return }
		var s: [String: Any] = ["running": running, "playing": engine.playing, "bpm": session.bpm,
		                        "pid": ProcessInfo.processInfo.processIdentifier, "reloads": reloads, "octave": octave]
		s["effects"] = session.effects.map { ["plugin": $0.plugin, "bypass": $0.bypass] }
		if let l = loaded {
			s["plugin"] = l.info.name
			s["pluginPath"] = l.info.bundlePath
			s["version"] = l.info.version
			s["built"] = ISO8601DateFormatter().string(from: l.info.built)
		}
		if let d = try? JSONSerialization.data(withJSONObject: s, options: [.prettyPrinted, .sortedKeys]) {
			try? d.write(to: supportDir.appendingPathComponent("status.json"), options: .atomic)
		}
	}

	// MARK: menus

	private func item(_ title: String, _ key: String = "", _ mods: NSEvent.ModifierFlags = [.command], _ act: @escaping () -> Void) -> NSMenuItem {
		let i = ClosureItem(title: title, key: key, act: act)
		i.keyEquivalentModifierMask = mods
		return i
	}

	private func pluginMenu() -> NSMenu {
		let m = NSMenu()
		let instruments = plugins.filter { !$0.isEffect }, effects = plugins.filter(\.isEffect)
		for (head, group) in [("Instruments", instruments), ("Effects", effects)] where !group.isEmpty {
			m.addItem(NSMenuItem.sectionHeader(title: head))
			for p in group {
				let i = item("\(p.name)   \(p.version)") { [weak self] in self?.switchPlugin(to: p) }
				i.state = loaded?.info.name == p.name ? .on : .off
				m.addItem(i)
			}
		}
		m.addItem(.separator())
		m.addItem(item("None") { [weak self] in self?.unloadPlugin() })
		m.addItem(item("Reload Now", "r") { [weak self] in self?.reload("reloaded") })
		m.addItem(item("Open Plugin File…") { [weak self] in self?.openPluginFile() })
		return m
	}

	// The Plugin menu's Load submenu, filled as it opens.
	func menuNeedsUpdate(_ menu: NSMenu) {
		guard menu.title == "Load" else { return }
		menu.removeAllItems()
		for i in pluginMenu().items {
			i.menu?.removeItem(i)
			menu.addItem(i)
		}
	}

	private func openPluginFile() {
		let p = NSOpenPanel()
		p.allowedFileTypes = ["component"]
		p.treatsFilePackagesAsDirectories = false
		if p.runModal() == .OK, let u = p.url, let info = TDPluginInfo.infos(forBundle: u.path, named: u.path).first { switchPlugin(to: info) }
	}

	private func buildMenu() {
		let main = NSMenu()
		let appMenu = NSMenu()
		appMenu.addItem(withTitle: "About Test DAW", action: #selector(NSApplication.orderFrontStandardAboutPanel(_:)), keyEquivalent: "")
		appMenu.addItem(.separator())
		appMenu.addItem(withTitle: "Hide Test DAW", action: #selector(NSApplication.hide(_:)), keyEquivalent: "h")
		appMenu.addItem(withTitle: "Quit Test DAW", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")
		let edit = NSMenu(title: "Edit")
		edit.addItem(withTitle: "Cut", action: #selector(NSText.cut(_:)), keyEquivalent: "x")
		edit.addItem(withTitle: "Copy", action: #selector(NSText.copy(_:)), keyEquivalent: "c")
		edit.addItem(withTitle: "Paste", action: #selector(NSText.paste(_:)), keyEquivalent: "v")
		edit.addItem(withTitle: "Select All", action: #selector(NSText.selectAll(_:)), keyEquivalent: "a")
		let up = String(Character(UnicodeScalar(NSUpArrowFunctionKey)!)), down = String(Character(UnicodeScalar(NSDownArrowFunctionKey)!))
		let keys = NSMenu(title: "Keys")
		keys.addItem(item("Octave Up  (] or ⌥↑)") { [weak self] in self?.setOctave((self?.octave ?? 3) + 1) })
		keys.addItem(item("Octave Down  ([ or ⌥↓)") { [weak self] in self?.setOctave((self?.octave ?? 3) - 1) })
		keys.addItem(.separator())
		keys.addItem(item("All Notes Off", ".") { [weak self] in
			guard let self else { return }
			self.releaseKeys()
			for n in 0..<128 { self.engine.sendMIDI(0x80, data1: UInt8(n), data2: 0) }
			self.engine.sendMIDI(0xB0, data1: 123, data2: 0)
		})
		let transport = NSMenu(title: "Transport")
		transport.addItem(item("Play / Stop (Space)") { [weak self] in self?.togglePlay() })
		let plugin = NSMenu(title: "Plugin")
		let load = NSMenuItem(title: "Load", action: nil, keyEquivalent: "")
		load.submenu = NSMenu(title: "Load")
		load.submenu?.delegate = self
		plugin.addItem(load)
		plugin.addItem(item("Next Machine", down) { [weak self] in self?.side.step(1) })
		plugin.addItem(item("Previous Machine", up) { [weak self] in self?.side.step(-1) })
		plugin.addItem(item("Machine List", "l") { [weak self] in self?.toggleSide() })
		plugin.addItem(.separator())
		plugin.addItem(item("Reload Now", "r") { [weak self] in self?.reload("reloaded") })
		plugin.addItem(item("Open Plugin File…") { [weak self] in self?.openPluginFile() })
		plugin.addItem(item("Show Components Folder") {
			NSWorkspace.shared.open(FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("Library/Audio/Plug-Ins/Components"))
		})
		let windowMenu = NSMenu(title: "Window")
		windowMenu.addItem(withTitle: "Minimize", action: #selector(NSWindow.performMiniaturize(_:)), keyEquivalent: "m")
		for (title, sub) in [("Test DAW", appMenu), ("Edit", edit), ("Keys", keys), ("Transport", transport), ("Plugin", plugin), ("Window", windowMenu)] {
			let top = NSMenuItem(title: title, action: nil, keyEquivalent: "")
			top.submenu = sub
			main.addItem(top)
		}
		NSApp.mainMenu = main
		NSApp.windowsMenu = windowMenu
	}
}

extension TDPluginInfo {
	// The bundle's name, also for a plugin opened from a path.
	var shortName: String { name.hasPrefix("/") ? URL(fileURLWithPath: name).deletingPathExtension().lastPathComponent : name }

	// The machine, from a Lemus plugin's description: "Emulation of the Korg M1 music workstation
	// (1988). Not affiliated with Korg." gives "Korg M1". Else the bundle's name.
	var machineName: String {
		guard let r = about.range(of: "Emulation of the ") else { return shortName }
		var s = String(about[r.upperBound...])
		if let end = s.range(of: ". ") { s = String(s[..<end.lowerBound]) }
		if s.hasSuffix(".") { s.removeLast() }
		if let year = s.range(of: #"\s*\(.*\)$"#, options: .regularExpression) { s.removeSubrange(year) }
		var words = s.split(separator: " ")
		while words.count > 2, let last = words.last, last == last.lowercased(), last.allSatisfy(\.isLetter) { words.removeLast() }
		return words.isEmpty ? shortName : words.joined(separator: " ")
	}
}

final class ClosureItem: NSMenuItem {
	private let act: () -> Void
	init(title: String, key: String, act: @escaping () -> Void) {
		self.act = act
		super.init(title: title, action: #selector(run), keyEquivalent: key)
		target = self
	}
	required init(coder: NSCoder) { fatalError() }
	@objc private func run() { act() }
}
