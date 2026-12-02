import Cocoa
import CoreMIDI
import ServiceManagement

@main
final class AppDelegate: NSObject, NSApplicationDelegate {
    private var statusItem: NSStatusItem!
    private var bridge: Process?
    private var logHandle: FileHandle?

    func applicationDidFinishLaunching(_ notification: Notification) {
        NSApp.setActivationPolicy(.accessory)
        statusItem = NSStatusBar.system.statusItem(withLength: NSStatusItem.variableLength)
        updateStatusIcon()
        statusItem.button?.toolTip = "AUTO AIUTO MIDI Bridge"
        statusItem.menu = buildMenu()
    }

    func applicationWillTerminate(_ notification: Notification) {
        stopBridge()
    }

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

    private func updateStatusIcon() {
        guard let button = statusItem?.button else { return }
        let colour = isRunning ? NSColor.systemGreen : NSColor.secondaryLabelColor
        button.attributedTitle = NSAttributedString(
            string: "AA",
            attributes: [
                .font: NSFont.systemFont(ofSize: 13, weight: .heavy),
                .foregroundColor: colour
            ])
        button.toolTip = isRunning ? "AUTO AIUTO Bridge — Running" : "AUTO AIUTO Bridge — Stopped"
    }

    private func buildMenu() -> NSMenu {
        let menu = NSMenu()
        let heading = NSMenuItem(title: isRunning ? "Bridge: Running" : "Bridge: Stopped",
                                 action: nil, keyEquivalent: "")
        heading.isEnabled = false
        menu.addItem(heading)

        let midi = NSMenuItem(title: hasIACBus ? "IAC Bus 1: Available" : "IAC Bus 1: Not Found",
                              action: nil, keyEquivalent: "")
        midi.isEnabled = false
        menu.addItem(midi)
        menu.addItem(.separator())

        let start = NSMenuItem(title: "Start MIDI Bridge", action: #selector(startBridge), keyEquivalent: "")
        start.target = self
        start.isEnabled = !isRunning
        menu.addItem(start)

        let stop = NSMenuItem(title: "Stop MIDI Bridge", action: #selector(stopBridge), keyEquivalent: "")
        stop.target = self
        stop.isEnabled = isRunning
        menu.addItem(stop)

        menu.addItem(.separator())
        let loginTitle = SMAppService.mainApp.status == .enabled ? "✓ Launch at Login" : "Launch at Login"
        let login = NSMenuItem(title: loginTitle, action: #selector(toggleLaunchAtLogin), keyEquivalent: "")
        login.target = self
        menu.addItem(login)

        let log = NSMenuItem(title: "Open Bridge Log", action: #selector(openLog), keyEquivalent: "")
        log.target = self
        menu.addItem(log)

        menu.addItem(.separator())
        let quit = NSMenuItem(title: "Quit AUTO AIUTO Bridge", action: #selector(quitApp), keyEquivalent: "q")
        quit.target = self
        menu.addItem(quit)
        return menu
    }

    private func refreshMenu() {
        updateStatusIcon()
        statusItem.menu = buildMenu()
    }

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
            process.terminationHandler = { [weak self] _ in
                DispatchQueue.main.async {
                    self?.bridge = nil
                    try? self?.logHandle?.close()
                    self?.logHandle = nil
                    self?.refreshMenu()
                }
            }
            try process.run()
            bridge = process
            logHandle = handle
            refreshMenu()
        } catch {
            showAlert("Could not start the MIDI Bridge: \(error.localizedDescription)")
        }
    }

    @objc private func stopBridge() {
        guard let process = bridge, process.isRunning else {
            bridge = nil
            refreshMenu()
            return
        }
        process.terminate()
        bridge = nil
        refreshMenu()
    }

    @objc private func toggleLaunchAtLogin() {
        do {
            if SMAppService.mainApp.status == .enabled {
                try SMAppService.mainApp.unregister()
            } else {
                try SMAppService.mainApp.register()
            }
            refreshMenu()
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
