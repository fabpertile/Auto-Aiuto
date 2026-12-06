import Cocoa
import CoreMIDI
import ServiceManagement

/// Menu-bar companion for the AUTO AIUTO MIDI bridge.
///
/// The "AA" glyph is green while the bridge is running AND the IAC Bus 1 destination
/// exists (i.e. faders can actually reach Nuendo). Otherwise it is black. The bridge
/// starts automatically when the app launches.
final class AppDelegate: NSObject, NSApplicationDelegate, NSMenuDelegate {
    private var statusItem: NSStatusItem!
    private var bridge: Process?
    private var logHandle: FileHandle?
    private var refreshTimer: Timer?
    private var lastExitNote: String?

    private var headingItem: NSMenuItem!
    private var midiItem: NSMenuItem!
    private var startItem: NSMenuItem!
    private var stopItem: NSMenuItem!
    private var loginItem: NSMenuItem!

    func applicationDidFinishLaunching(_ notification: Notification) {
        NSApp.setActivationPolicy(.accessory)
        statusItem = NSStatusBar.system.statusItem(withLength: 34)
        statusItem.autosaveName = "AUTOAIUTOBridge"
        statusItem.isVisible = true
        statusItem.behavior = []
        let menu = buildMenu()
        menu.delegate = self
        statusItem.menu = menu

        startBridge()

        // Poll so the glyph follows IAC Driver going on/offline and the bridge exiting.
        let timer = Timer(timeInterval: 2.0, repeats: true) { [weak self] _ in self?.refresh() }
        RunLoop.main.add(timer, forMode: .common)
        refreshTimer = timer
        refresh()
    }

    func applicationWillTerminate(_ notification: Notification) {
        stopBridge()
    }

    func menuWillOpen(_ menu: NSMenu) {
        refresh()
    }

    // MARK: - State

    private var isRunning: Bool { bridge?.isRunning == true }

    private var bridgeURL: URL {
        Bundle.main.resourceURL!.appendingPathComponent("AUTOAIUTO_MIDI_Bridge")
    }

    private var hasIACBus: Bool {
        for index in 0..<MIDIGetNumberOfDestinations() {
            let endpoint = MIDIGetDestination(index)
            var name: Unmanaged<CFString>?
            if MIDIObjectGetStringProperty(endpoint, kMIDIPropertyName, &name) == noErr,
               let value = name?.takeRetainedValue() as String? {
                if value == "IAC Bus 1" || value == "Bus 1" ||
                    (value.contains("IAC") && value.contains("Bus 1")) {
                    return true
                }
            }
        }
        return false
    }

    // MARK: - Presentation

    /// Draws "AA" as a bitmap so the item has a fixed, solid footprint in the menu bar.
    private func glyphImage(colour: NSColor, size: NSSize) -> NSImage {
        let image = NSImage(size: size, flipped: false) { rect in
            let attrs: [NSAttributedString.Key: Any] = [
                .font: NSFont.systemFont(ofSize: rect.height * 0.78, weight: .heavy),
                .foregroundColor: colour
            ]
            let text = NSAttributedString(string: "AA", attributes: attrs)
            let ts = text.size()
            text.draw(at: NSPoint(x: (rect.width - ts.width) / 2, y: (rect.height - ts.height) / 2))
            return true
        }
        image.isTemplate = false
        return image
    }

    /// True when the status item's window is genuinely on a screen. macOS silently drops menu-bar
    /// items that do not fit (a crowded bar, or the notch), or that the user has disallowed.
    private var statusItemIsOnScreen: Bool {
        guard let window = statusItem?.button?.window else { return false }
        guard window.occlusionState.contains(.visible) else { return false }
        return NSScreen.screens.contains { $0.frame.intersects(window.frame) }
    }

    private var offscreenChecks = 0

    /// Fallback: if the menu-bar item is not actually visible, show a Dock icon instead so the
    /// same menu stays reachable (right-click or hold the Dock icon).
    private func updateDockFallback() {
        if statusItemIsOnScreen {
            offscreenChecks = 0
            if NSApp.activationPolicy() != .accessory { NSApp.setActivationPolicy(.accessory) }
        } else {
            offscreenChecks += 1
            if offscreenChecks >= 2 && NSApp.activationPolicy() != .regular {
                NSApp.setActivationPolicy(.regular)
            }
        }
        if NSApp.activationPolicy() == .regular, let ready = lastReady {
            NSApp.applicationIconImage = glyphImage(colour: ready ? .systemGreen : .darkGray,
                                                    size: NSSize(width: 128, height: 128))
        }
    }

    func applicationDockMenu(_ sender: NSApplication) -> NSMenu? {
        statusItem?.menu
    }

    private var lastReady: Bool?

    /// Black on a light menu bar. On a dark menu bar pure black would vanish, so use a mid grey there.
    private func offColour() -> NSColor {
        let appearance = statusItem?.button?.effectiveAppearance ?? NSApp.effectiveAppearance
        let dark = appearance.bestMatch(from: [.darkAqua, .aqua]) == .darkAqua
        return dark ? NSColor(white: 0.5, alpha: 1.0) : NSColor.black
    }

    private func refresh() {
        let running = isRunning
        let iac = hasIACBus
        let ready = running && iac
        lastReady = ready

        let glyphColour: NSColor = ready ? NSColor.systemGreen : offColour()
        if let button = statusItem?.button {
            button.title = ""
            button.image = glyphImage(colour: glyphColour, size: NSSize(width: 30, height: 18))
            button.imagePosition = .imageOnly
            if ready {
                button.toolTip = "AUTO AIUTO Bridge — on (IAC Bus 1 connected)"
            } else if running {
                button.toolTip = "AUTO AIUTO Bridge — running, IAC Bus 1 not found"
            } else {
                button.toolTip = "AUTO AIUTO Bridge — off"
            }
        }

        if running {
            headingItem?.title = "Bridge: Running"
        } else if let note = lastExitNote {
            headingItem?.title = "Bridge: Stopped (\(note))"
        } else {
            headingItem?.title = "Bridge: Stopped"
        }
        midiItem?.title = iac ? "IAC Bus 1: Available" : "IAC Bus 1: Not Found (enable IAC Driver)"
        startItem?.isEnabled = !running
        stopItem?.isEnabled = running
        loginItem?.state = SMAppService.mainApp.status == .enabled ? .on : .off
        updateDockFallback()
    }

    private func buildMenu() -> NSMenu {
        let menu = NSMenu()
        menu.autoenablesItems = false

        headingItem = NSMenuItem(title: "Bridge: Stopped", action: nil, keyEquivalent: "")
        headingItem.isEnabled = false
        menu.addItem(headingItem)

        midiItem = NSMenuItem(title: "IAC Bus 1: Not Found", action: nil, keyEquivalent: "")
        midiItem.isEnabled = false
        menu.addItem(midiItem)
        menu.addItem(.separator())

        startItem = NSMenuItem(title: "Start MIDI Bridge", action: #selector(startBridge), keyEquivalent: "")
        startItem.target = self
        menu.addItem(startItem)

        stopItem = NSMenuItem(title: "Stop MIDI Bridge", action: #selector(stopBridge), keyEquivalent: "")
        stopItem.target = self
        menu.addItem(stopItem)

        menu.addItem(.separator())
        loginItem = NSMenuItem(title: "Launch at Login", action: #selector(toggleLaunchAtLogin), keyEquivalent: "")
        loginItem.target = self
        loginItem.isEnabled = true
        menu.addItem(loginItem)

        let log = NSMenuItem(title: "Open Bridge Log", action: #selector(openLog), keyEquivalent: "")
        log.target = self
        log.isEnabled = true
        menu.addItem(log)

        menu.addItem(.separator())
        let quit = NSMenuItem(title: "Quit AUTO AIUTO Bridge", action: #selector(quitApp), keyEquivalent: "q")
        quit.target = self
        quit.isEnabled = true
        menu.addItem(quit)
        return menu
    }

    // MARK: - Actions

    @objc private func startBridge() {
        guard !isRunning else { return }
        guard FileManager.default.isExecutableFile(atPath: bridgeURL.path) else {
            showAlert("The MIDI Bridge executable is missing. Keep AUTOAIUTO_MIDI_Bridge inside the app's Resources folder.")
            return
        }

        do {
            let process = Process()
            process.executableURL = bridgeURL
            let logURL = FileManager.default.temporaryDirectory.appendingPathComponent("AUTOAIUTO_MIDI_Bridge.log")
            FileManager.default.createFile(atPath: logURL.path, contents: nil)
            let handle = try FileHandle(forWritingTo: logURL)
            handle.seekToEndOfFile()
            process.standardOutput = handle
            process.standardError = handle
            process.terminationHandler = { [weak self] finished in
                let status = finished.terminationStatus
                DispatchQueue.main.async {
                    self?.bridge = nil
                    try? self?.logHandle?.close()
                    self?.logHandle = nil
                    if status != 0 && status != 15 {
                        // Typically UDP port 49321 already in use by another bridge copy.
                        self?.lastExitNote = "exited with code \(status) - see log"
                    }
                    self?.refresh()
                }
            }
            lastExitNote = nil
            try process.run()
            bridge = process
            logHandle = handle
            refresh()
        } catch {
            showAlert("Could not start the MIDI Bridge: \(error.localizedDescription)")
        }
    }

    @objc private func stopBridge() {
        guard let process = bridge, process.isRunning else {
            bridge = nil
            refresh()
            return
        }
        process.terminate()
        bridge = nil
        lastExitNote = nil
        refresh()
    }

    @objc private func toggleLaunchAtLogin() {
        do {
            if SMAppService.mainApp.status == .enabled {
                try SMAppService.mainApp.unregister()
            } else {
                try SMAppService.mainApp.register()
            }
            refresh()
        } catch {
            showAlert("Could not change the Launch at Login setting: \(error.localizedDescription)")
        }
    }

    @objc private func openLog() {
        let url = FileManager.default.temporaryDirectory.appendingPathComponent("AUTOAIUTO_MIDI_Bridge.log")
        if !FileManager.default.fileExists(atPath: url.path) {
            FileManager.default.createFile(atPath: url.path, contents: Data("No bridge log yet. Start the MIDI Bridge first.\n".utf8))
        }
        NSWorkspace.shared.open(url)
    }

    @objc private func quitApp() {
        stopBridge()
        NSApp.terminate(nil)
    }

    private func showAlert(_ message: String) {
        let alert = NSAlert()
        alert.messageText = "AUTO AIUTO Bridge"
        alert.informativeText = message
        alert.alertStyle = .warning
        alert.runModal()
    }
}

/// Explicit entry point. A bare `@main` on the delegate only works when a nib or storyboard
/// instantiates it; this bundle has none, so the delegate was never created and the app
/// sat in Activity Monitor with no menu-bar item and no bridge running.
@main
struct BridgeMain {
    @MainActor
    static func main() {
        let app = NSApplication.shared
        let delegate = AppDelegate()
        app.delegate = delegate
        app.setActivationPolicy(.accessory)
        app.run()
        withExtendedLifetime(delegate) {}
    }
}
