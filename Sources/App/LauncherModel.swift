import Foundation
import Observation
import WinCarryCore
import WinCarryNative
import UIKit

@MainActor @Observable
final class LauncherModel {
    var snapshot: LibrarySnapshot
    var alert: String?
    var importFolder: URL?
    var candidates: [ExecutableCandidate] = []
    var importing = false
    var fileRevision = 0
    let jit = JITCoordinator()
    var fexProbeStatus = "Not run on device"
    var probingFEX = false
    var probingVulkan = false
    var vulkanVerified = false
    var vulkanStatus = "Not run on device"
    var vulkanReportJSON = "{}"
    var vulkanPreview: UIImage?
    var probingDirect3D = false
    var direct3DStartupReachedDriver = false
    var direct3DStatus = "Not run on device"
    var wineProbeStatus = "Not run on device"
    var probingWine = false
    var probingWineProcess = false
    var wineProcessStatus = "Not run on device"
    var wineServerAndX64Verified = false
    var probingStartup = false
    var startupVerified = false
    var startupProbeStatus = "Not run on device"
    var probingConsole = false
    var consoleVerified = false
    var consoleProbeStatus = "Not run on device"
    var probingGraphics = false
    var softwareBitmapVerified = false
    var graphicsProbeStatus = "Not run on device"
    var graphicsPreview: UIImage?
    var probingWindow = false
    var windowVerified = false
    var windowLiveFrames = 0
    var windowProbeStatus = "Not run on device"
    var windowPreview: UIImage?
    var probingInteractive = false
    var interactiveVerified = false
    var interactiveSheetVisible = false
    var interactiveKeyboard = false
    var interactiveStatus = "Not run on device"
    var interactivePixels: Data?
    var interactiveWidth = 320
    var interactiveHeight = 180
    var interactiveInput: NativeInputSession?
    var interactiveMetalFrames = 0
    var interactiveGPUCommands = 0
    var interactiveInputMessages = 0
    var interactiveLiveFrames = 0
    var interactivePresentationError: String?
    var interactiveRunID = UUID()
    var nativeDiagnosticBusy: Bool { probingDirect3D || probingVulkan || probingInteractive || probingWindow || probingGraphics || probingConsole || probingStartup || probingWineProcess || probingWine || probingFEX }
    var fexLinked: Bool { wc_fex_is_linked() != 0 }
    private let store: LibraryStore
    let root: URL
    private let backend: any WindowsRuntimeBackend = UnavailableWindowsRuntime()

    init() {
        // Preserve the original storage path so existing libraries survive the rename.
        root = URL.documentsDirectory.appending(path: "PCVulkan", directoryHint: .isDirectory)
        store = LibraryStore(file: root.appending(path: "library.json"))
        do { snapshot = try store.load() }
        catch {
            snapshot = .init()
            alert = "The saved library could not be read. Your game files were kept. \(error.localizedDescription)"
        }
        do { try drive.prepare() } catch { alert = error.localizedDescription }
        saveDiagnostics()
    }

    var runtimeAvailable: Bool { backend.readiness.runtimeLinked }
    var gamesRoot: URL { root.appending(path: "Windows/drive_c/Games", directoryHint: .isDirectory) }
    var drive: WindowsDrive { WindowsDrive(root: root.appending(path: "Windows/drive_c", directoryHint: .isDirectory)) }

    func importWindowsItems(_ urls: [URL]) {
        guard !importing else { return }
        importing = true
        let drive = drive
        Task {
            defer { importing = false; fileRevision += 1 }
            for url in urls {
                let scoped = url.startAccessingSecurityScopedResource()
                defer { if scoped { url.stopAccessingSecurityScopedResource() } }
                do { _ = try await Task.detached(priority: .userInitiated) { try drive.copyIntoInbox(url) }.value }
                catch { alert = "Import failed for \(url.lastPathComponent): \(error.localizedDescription)"; return }
            }
        }
    }

    func createShortcut(title: String, executablePath: String, workingDirectory: String, arguments: [String]) throws {
        let cleanTitle = title.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !cleanTitle.isEmpty else { throw DriveError.invalidName }
        let canonicalExecutable = try drive.relativePath(of: drive.resolve(executablePath))
        let canonicalWorkingDirectory = try drive.relativePath(of: drive.resolve(workingDirectory))
        let shortcut = WindowsShortcut(title: cleanTitle, executablePath: canonicalExecutable,
            workingDirectoryPath: canonicalWorkingDirectory, arguments: arguments)
        _ = try drive.launchRequest(for: shortcut)
        var next = snapshot; next.shortcuts.append(shortcut)
        try store.save(next); snapshot = next
    }

    func launch(_ shortcut: WindowsShortcut) {
        do { launch(.program(try drive.launchRequest(for: shortcut))) }
        catch { alert = error.localizedDescription }
    }

    func runWindowsFile(_ path: String) {
        do {
            let url = try drive.resolve(path)
            _ = try WindowsExecutable.inspect(url)
            launch(.program(.init(executable: url, workingDirectory: url.deletingLastPathComponent())))
        } catch { alert = error.localizedDescription }
    }

    func moveWindowsItem(_ source: String, into directory: String) throws {
        let destination = try drive.move(source, into: directory)
        var next = snapshot
        for index in next.shortcuts.indices { next.shortcuts[index].relocate(from: source, to: destination) }
        // Legacy imported games keep their old Games-relative storage format.
        var remainingGames: [ImportedGame] = []
        for game in snapshot.games {
            var shortcut = WindowsShortcut(title: game.title, executablePath: "Games/" + game.executablePath, workingDirectoryPath: "")
            shortcut.relocate(from: source, to: destination)
            if shortcut.executablePath.hasPrefix("Games/") {
                remainingGames.append(ImportedGame(id: game.id, title: game.title,
                    executablePath: String(shortcut.executablePath.dropFirst(6)), architecture: game.architecture))
            } else {
                // Moving out of Games converts the entry to a C:-relative shortcut.
                shortcut.workingDirectoryPath = (shortcut.executablePath as NSString).deletingLastPathComponent
                next.shortcuts.append(shortcut)
            }
        }
        next.games = remainingGames
        do { try store.save(next); snapshot = next; fileRevision += 1 }
        catch {
            // Roll back the move if saving shortcut relocations failed.
            _ = try? drive.move(destination, into: (source as NSString).deletingLastPathComponent)
            throw error
        }
    }

    func save() {
        do { try store.save(snapshot) }
        catch { alert = "Could not save your settings: \(error.localizedDescription)" }
    }

    func launch(_ target: LaunchTarget) {
        Task {
            do {
                guard backend.readiness.runtimeLinked else { throw LaunchBlocker.runtimeMissing }
                if !jit.verified {
                    guard snapshot.preferences.automaticallyRequestJIT else { throw LaunchBlocker.jitRequired }
                    try await jit.enable()
                }
                try await backend.launch(target, preferences: snapshot.preferences)
            }
            catch { alert = error.localizedDescription }
        }
    }

    func enableJIT() {
        Task {
            defer { saveDiagnostics() }
            do { try await jit.enable() }
            catch { alert = error.localizedDescription }
        }
    }

    func runFEXProbe() {
        guard !nativeDiagnosticBusy else { return }
        probingFEX = true
        Task {
            defer { probingFEX = false; saveDiagnostics() }
            do {
                guard fexLinked else { throw LaunchBlocker.runtimeMissing }
                if !jit.verified {
                    guard snapshot.preferences.automaticallyRequestJIT else { throw LaunchBlocker.jitRequired }
                    try await jit.enable()
                }
                fexProbeStatus = "Running original x64 test…"
                saveDiagnostics()
                let result = await Task.detached(priority: .userInitiated) { wc_fex_smoke() }.value
                fexProbeStatus = result == 42
                    ? "x64 probe returned 42; Windows execution remains untested"
                    : "FEX probe failed with code \(result)"
            } catch { fexProbeStatus = error.localizedDescription; alert = error.localizedDescription }
        }
    }

    func runWineLoaderProbe() {
        guard !nativeDiagnosticBusy else { return }
        probingWine = true
        Task {
            defer { probingWine = false; saveDiagnostics() }
            do {
                guard fexLinked else { throw LaunchBlocker.runtimeMissing }
                if !jit.verified {
                    guard snapshot.preferences.automaticallyRequestJIT else { throw LaunchBlocker.jitRequired }
                    try await jit.enable()
                }
                guard let dll = Bundle.main.url(forResource: "ntdll", withExtension: "dll", subdirectory: "WineDiagnostic"),
                      let exe = Bundle.main.url(forResource: "loader-probe", withExtension: "exe", subdirectory: "WineDiagnostic")
                else { throw CocoaError(.fileNoSuchFile) }
                wineProbeStatus = "Running Wine PE loader test…"
                saveDiagnostics()
                let dllPath = dll.path, exePath = exe.path
                wineProbeStatus = await Task.detached(priority: .userInitiated) {
                    var message = [CChar](repeating: 0, count: 512)
                    let result = wc_wine_loader_probe(dllPath, exePath, &message, message.count)
                    let text = String(decoding: message.prefix(while: { $0 != 0 }).map { UInt8(bitPattern: $0) }, as: UTF8.self)
                    return result == 42 ? text : "Wine loader test held: \(text)"
                }.value
            } catch { wineProbeStatus = error.localizedDescription; alert = error.localizedDescription }
        }
    }

    func runWineProcessProbe() {
        guard !nativeDiagnosticBusy else { return }
        probingWineProcess = true
        wineServerAndX64Verified = false
        Task {
            defer { probingWineProcess = false; saveDiagnostics() }
            do {
                guard fexLinked else { throw LaunchBlocker.runtimeMissing }
                if !jit.verified {
                    guard snapshot.preferences.automaticallyRequestJIT else { throw LaunchBlocker.jitRequired }
                    try await jit.enable()
                }
                guard let dll = Bundle.main.url(forResource: "ntdll", withExtension: "dll", subdirectory: "WineX64Diagnostic"),
                      let exe = Bundle.main.url(forResource: "server-probe", withExtension: "exe", subdirectory: "WineX64Diagnostic"),
                      let nls = Bundle.main.url(forResource: "l_intl", withExtension: "nls", subdirectory: "WineServerAssets")
                else { throw CocoaError(.fileNoSuchFile) }
                let storage = URL.applicationSupportDirectory.appending(path: "WinCarry/WineServer", directoryHint: .isDirectory)
                try FileManager.default.createDirectory(at: storage, withIntermediateDirectories: true)
                wineProcessStatus = "Running x64 Windows/Wine server test…"
                saveDiagnostics()
                let paths = [dll.path, exe.path, nls.deletingLastPathComponent().path, storage.path]
                let result = await Task.detached(priority: .userInitiated) {
                    var message = [CChar](repeating: 0, count: 512)
                    let code = wc_wine_process_probe(paths[0], paths[1], paths[2], paths[3], &message, 512)
                    let text = String(decoding: message.prefix(while: { $0 != 0 }).map { UInt8(bitPattern: $0) }, as: UTF8.self)
                    return (code, text)
                }.value
                wineServerAndX64Verified = result.0 == 42
                wineProcessStatus = result.0 == 42 ? result.1 : "Wine process test held: \(result.1)"
            } catch { wineProcessStatus = error.localizedDescription; alert = error.localizedDescription }
        }
    }

    func runStartupProbe() {
        guard !nativeDiagnosticBusy else { return }
        probingStartup = true; startupVerified = false
        Task {
            defer { probingStartup = false; saveDiagnostics() }
            do {
                guard fexLinked else { throw LaunchBlocker.runtimeMissing }
                if !jit.verified {
                    guard snapshot.preferences.automaticallyRequestJIT else { throw LaunchBlocker.jitRequired }
                    try await jit.enable()
                }
                guard let exe = Bundle.main.url(forResource: "startup", withExtension: "exe", subdirectory: "WineStartupDiagnostic"),
                      let nls = Bundle.main.url(forResource: "l_intl", withExtension: "nls", subdirectory: "WineServerAssets")
                else { throw CocoaError(.fileNoSuchFile) }
                let storage = URL.applicationSupportDirectory.appending(path: "WinCarry/WineServer", directoryHint: .isDirectory)
                try FileManager.default.createDirectory(at: storage, withIntermediateDirectories: true)
                let paths = [exe.deletingLastPathComponent().path, nls.deletingLastPathComponent().path, storage.path]
                startupProbeStatus = "Running process environment and DLL startup tests…"; saveDiagnostics()
                let result = await Task.detached(priority: .userInitiated) {
                    var message = [CChar](repeating: 0, count: 512)
                    let normal = wc_wine_startup_probe(paths[0], "startup.exe", paths[1], paths[2], 0, &message, 512)
                    let rollback = normal == 42 ? wc_wine_startup_probe(paths[0], "startup-fail.exe", paths[1], paths[2], 2, &message, 512) : -1
                    let text = String(decoding: message.prefix(while: { $0 != 0 }).map { UInt8(bitPattern: $0) }, as: UTF8.self)
                    return (normal == 42 && rollback == 42, normal == 42 && rollback == 42 ? "PE startup, TLS, DLL lifecycle, Wine heap and file tests passed; full Wine initialization unavailable" : text)
                }.value
                startupVerified = result.0; startupProbeStatus = result.0 ? result.1 : "Startup test held: \(result.1)"
            } catch { startupProbeStatus = error.localizedDescription; alert = error.localizedDescription }
        }
    }

    func runConsoleProbe() {
        guard !nativeDiagnosticBusy else { return }
        probingConsole = true; consoleVerified = false
        Task {
            defer { probingConsole = false; saveDiagnostics() }
            do {
                guard fexLinked else { throw LaunchBlocker.runtimeMissing }
                if !jit.verified {
                    guard snapshot.preferences.automaticallyRequestJIT else { throw LaunchBlocker.jitRequired }
                    try await jit.enable()
                }
                guard let executable = Bundle.main.url(forResource: "wine-console", withExtension: "exe", subdirectory: "WineNormalDiagnostic"),
                      let nls = Bundle.main.url(forResource: "l_intl", withExtension: "nls", subdirectory: "WineServerAssets")
                else { throw CocoaError(.fileNoSuchFile) }
                let storage = URL.applicationSupportDirectory.appending(path: "WinCarry/WineServer", directoryHint: .isDirectory)
                try FileManager.default.createDirectory(at: storage, withIntermediateDirectories: true)
                let paths = [executable.deletingLastPathComponent().path, nls.deletingLastPathComponent().path, storage.path]
                consoleProbeStatus = "Running Wine loader and Win32 console…"; saveDiagnostics()
                let result = await Task.detached(priority: .userInitiated) {
                    var message = [CChar](repeating: 0, count: 512)
                    let code = wc_wine_startup_probe(paths[0], "wine-console.exe", paths[1], paths[2], 1, &message, 512)
                    let text = String(decoding: message.prefix(while: { $0 != 0 }).map { UInt8(bitPattern: $0) }, as: UTF8.self)
                    return (code, text)
                }.value
                consoleVerified = result.0 == 42
                consoleProbeStatus = consoleVerified ? result.1 : "Console test held: \(result.1)"
            } catch { consoleProbeStatus = error.localizedDescription; alert = error.localizedDescription }
        }
    }

    func runDirect3DProbe() {
        guard !nativeDiagnosticBusy else { return }
        probingDirect3D = true; direct3DStartupReachedDriver = false
        Task {
            defer { probingDirect3D = false; saveDiagnostics() }
            do {
                guard fexLinked else { throw LaunchBlocker.runtimeMissing }
                if !jit.verified {
                    guard snapshot.preferences.automaticallyRequestJIT else { throw LaunchBlocker.jitRequired }
                    try await jit.enable()
                }
                guard let executable = Bundle.main.url(forResource: "wine-direct3d", withExtension: "exe", subdirectory: "DXVKDiagnostic"),
                      let nls = Bundle.main.url(forResource: "l_intl", withExtension: "nls", subdirectory: "WineServerAssets")
                else { throw CocoaError(.fileNoSuchFile) }
                let storage = URL.applicationSupportDirectory.appending(path: "WinCarry/WineServer", directoryHint: .isDirectory)
                try FileManager.default.createDirectory(at: storage, withIntermediateDirectories: true)
                let paths = [executable.deletingLastPathComponent().path, nls.deletingLastPathComponent().path, storage.path]
                direct3DStatus = "Checking DXVK startup…"; saveDiagnostics()
                let result = await Task.detached(priority: .userInitiated) {
                    var message = [CChar](repeating: 0, count: 512)
                    let code = wc_wine_startup_probe(paths[0], "wine-direct3d.exe", paths[1], paths[2], 1, &message, 512)
                    let text = String(decoding: message.prefix(while: { $0 != 0 }).map { UInt8(bitPattern: $0) }, as: UTF8.self)
                    return (code, text)
                }.value
                direct3DStartupReachedDriver = result.0 == -1 && result.1 == "Wine startup stopped at unsupported service: Wine Vulkan Unix driver unavailable"
                direct3DStatus = direct3DStartupReachedDriver
                    ? "DXVK startup reached the Windows Vulkan driver; driver bridge is unavailable"
                    : "Direct3D check held: \(result.1)"
            } catch { direct3DStatus = error.localizedDescription; alert = error.localizedDescription }
        }
    }

    func runGraphicsProbe() {
        guard !nativeDiagnosticBusy else { return }
        probingGraphics = true; softwareBitmapVerified = false; graphicsPreview = nil
        Task {
            defer { probingGraphics = false; saveDiagnostics() }
            do {
                guard fexLinked else { throw LaunchBlocker.runtimeMissing }
                if !jit.verified {
                    guard snapshot.preferences.automaticallyRequestJIT else { throw LaunchBlocker.jitRequired }
                    try await jit.enable()
                }
                guard let executable = Bundle.main.url(forResource: "wine-graphics", withExtension: "exe", subdirectory: "WineGraphicsDiagnostic"),
                      let nls = Bundle.main.url(forResource: "l_intl", withExtension: "nls", subdirectory: "WineServerAssets")
                else { throw CocoaError(.fileNoSuchFile) }
                let storage = URL.applicationSupportDirectory.appending(path: "WinCarry/WineServer", directoryHint: .isDirectory)
                try FileManager.default.createDirectory(at: storage, withIntermediateDirectories: true)
                let paths = [executable.deletingLastPathComponent().path, nls.deletingLastPathComponent().path, storage.path]
                graphicsProbeStatus = "Running Wine software bitmap test…"; saveDiagnostics()
                let result = await Task.detached(priority: .userInitiated) {
                    var message = [CChar](repeating: 0, count: 512)
                    var pixels = [UInt8](repeating: 0, count: 4 * 1024 * 1024)
                    var width: UInt32 = 0, height: UInt32 = 0
                    let code = wc_wine_graphics_probe(paths[0], "wine-graphics.exe", paths[1], paths[2], &pixels, pixels.count, &width, &height, &message, 512)
                    let text = String(decoding: message.prefix(while: { $0 != 0 }).map { UInt8(bitPattern: $0) }, as: UTF8.self)
                    let count = UInt64(width) * UInt64(height) * 4
                    let data = code == 42 && count <= pixels.count ? Data(pixels.prefix(Int(count))) : Data()
                    return (code, text, data, Int(width), Int(height))
                }.value
                guard result.0 == 42 else { graphicsProbeStatus = "Bitmap test held: \(result.1)"; return }
                guard result.3 > 0, result.4 > 0,
                      let provider = CGDataProvider(data: result.2 as CFData),
                      let image = CGImage(width: result.3, height: result.4, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: result.3 * 4,
                          space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.premultipliedFirst.rawValue).union(.byteOrder32Little),
                          provider: provider, decode: nil, shouldInterpolate: false, intent: .defaultIntent)
                else { throw CocoaError(.coderInvalidValue) }
                let preview = UIImage(cgImage: image)
                graphicsPreview = preview; softwareBitmapVerified = true; graphicsProbeStatus = result.1
                if let png = preview.pngData() { try png.write(to: root.appendingPathComponent("last-verified-Wine-bitmap.png"), options: .atomic) }
            } catch { graphicsProbeStatus = error.localizedDescription; alert = error.localizedDescription }
        }
    }

    private func windowImage(_ data: Data, width: Int, height: Int) -> UIImage? {
        guard width > 0, height > 0, width <= 1024, height <= 1024, data.count == width * height * 4,
              let provider = CGDataProvider(data: data as CFData),
              let image = CGImage(width: width, height: height, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: width * 4,
                space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.premultipliedFirst.rawValue).union(.byteOrder32Little),
                provider: provider, decode: nil, shouldInterpolate: false, intent: .defaultIntent) else { return nil }
        return UIImage(cgImage: image)
    }

    func runWindowProbe() {
        guard !nativeDiagnosticBusy else { return }
        probingWindow = true; windowVerified = false; windowLiveFrames = 0; windowPreview = nil
        Task {
            defer { probingWindow = false; saveDiagnostics() }
            do {
                guard fexLinked else { throw LaunchBlocker.runtimeMissing }
                if !jit.verified {
                    guard snapshot.preferences.automaticallyRequestJIT else { throw LaunchBlocker.jitRequired }
                    try await jit.enable()
                }
                guard let executable = Bundle.main.url(forResource: "wine-window", withExtension: "exe", subdirectory: "WineWindowDiagnostic"),
                      let nls = Bundle.main.url(forResource: "l_intl", withExtension: "nls", subdirectory: "WineServerAssets") else { throw CocoaError(.fileNoSuchFile) }
                let storage = URL.applicationSupportDirectory.appending(path: "WinCarry/WineServer", directoryHint: .isDirectory)
                try FileManager.default.createDirectory(at: storage, withIntermediateDirectories: true)
                let paths = [executable.deletingLastPathComponent().path, nls.deletingLastPathComponent().path, storage.path]
                let mailbox = WindowFrameMailbox()
                windowProbeStatus = "Running Wine window and message test…"; saveDiagnostics()
                let delivery = Task { @MainActor in
                    while !Task.isCancelled {
                        if let frame = mailbox.take(), let image = windowImage(frame.0, width: frame.1, height: frame.2) {
                            windowPreview = image
                            if frame.3 { windowLiveFrames += 1 }
                        }
                        try? await Task.sleep(for: .milliseconds(16))
                    }
                }
                let result = await Task.detached(priority: .userInitiated) {
                    let context = Unmanaged.passRetained(mailbox)
                    defer { mailbox.complete(); context.release() }
                    var message = [CChar](repeating: 0, count: 512)
                    var pixels = [UInt8](repeating: 0, count: 4 * 1024 * 1024)
                    var width: UInt32 = 0, height: UInt32 = 0
                    let code = wc_wine_window_probe(paths[0], "wine-window.exe", paths[1], paths[2], receiveWindowFrame, context.toOpaque(), &pixels, pixels.count, &width, &height, &message, 512)
                    let text = String(decoding: message.prefix(while: { $0 != 0 }).map { UInt8(bitPattern: $0) }, as: UTF8.self)
                    let count = UInt64(width) * UInt64(height) * 4
                    return (code, text, code == 42 && count <= pixels.count ? Data(pixels.prefix(Int(count))) : Data(), Int(width), Int(height))
                }.value
                delivery.cancel()
                guard result.0 == 42 else { windowPreview = nil; windowProbeStatus = "Window test held: \(result.1)"; return }
                guard windowLiveFrames > 0, let image = windowImage(result.2, width: result.3, height: result.4) else {
                    windowProbeStatus = "Window test held: native live frame delivery was not observed"; windowPreview = nil; return
                }
                windowPreview = image; windowVerified = true; windowProbeStatus = result.1
                if let png = image.pngData() { try png.write(to: root.appendingPathComponent("last-verified-Wine-window.png"), options: .atomic) }
            } catch { windowPreview = nil; windowProbeStatus = error.localizedDescription; alert = error.localizedDescription }
        }
    }

    func cancelInteractiveProbe() { if probingInteractive { interactiveInput?.cancel() } }
    func interactiveFramePresented(_ runID: UUID) {
        guard runID == interactiveRunID else { return }
        interactiveMetalFrames += 1
        if interactiveVerified { saveDiagnostics() }
    }
    func interactiveDisplayFailed(_ reason: String, runID: UUID) {
        guard runID == interactiveRunID else { return }
        interactivePresentationError = reason; interactiveInput?.cancel()
        if interactiveVerified {
            interactiveVerified = false; interactiveStatus = "Interactive test held: \(reason)"; saveDiagnostics()
        }
    }
    func runInteractiveProbe() {
        guard !nativeDiagnosticBusy else { return }
        probingInteractive = true; interactiveVerified = false; interactivePixels = nil
        interactiveRunID = UUID()
        interactiveMetalFrames = 0; interactiveGPUCommands = 0; interactiveInputMessages = 0; interactiveLiveFrames = 0
        interactivePresentationError = nil; interactiveKeyboard = false
        Task {
            defer { interactiveInput?.cancel(); interactiveInput = nil; interactiveKeyboard = false; probingInteractive = false; saveDiagnostics() }
            do {
                guard fexLinked else { throw LaunchBlocker.runtimeMissing }
                if !jit.verified {
                    guard snapshot.preferences.automaticallyRequestJIT else { throw LaunchBlocker.jitRequired }
                    try await jit.enable()
                }
                guard let executable = Bundle.main.url(forResource: "wine-interactive", withExtension: "exe", subdirectory: "WineWindowDiagnostic"),
                      let nls = Bundle.main.url(forResource: "l_intl", withExtension: "nls", subdirectory: "WineServerAssets"),
                      let input = NativeInputSession() else { throw CocoaError(.fileNoSuchFile) }
                let storage = URL.applicationSupportDirectory.appending(path: "WinCarry/WineServer", directoryHint: .isDirectory)
                try FileManager.default.createDirectory(at: storage, withIntermediateDirectories: true)
                let paths = [executable.deletingLastPathComponent().path, nls.deletingLastPathComponent().path, storage.path]
                interactiveInput = input; interactiveSheetVisible = true
                interactiveStatus = "Running Windows child GUI, input and Metal test…"; saveDiagnostics()
                let mailbox = WindowFrameMailbox()
                let delivery = Task { @MainActor in
                    while !Task.isCancelled {
                        if let frame = mailbox.take() {
                            interactivePixels = frame.0; interactiveWidth = frame.1; interactiveHeight = frame.2
                            if frame.3 { interactiveLiveFrames += 1 }
                        }
                        try? await Task.sleep(for: .milliseconds(16))
                    }
                }
                let result = await Task.detached(priority: .userInitiated) {
                    let context = Unmanaged.passRetained(mailbox)
                    defer { mailbox.complete(); context.release() }
                    var message = [CChar](repeating: 0, count: 512), pixels = [UInt8](repeating: 0, count: 4 * 1024 * 1024)
                    var width: UInt32 = 0, height: UInt32 = 0, stats = WCInteractiveStats()
                    let code = wc_wine_interactive_probe(paths[0], "wine-interactive.exe", paths[1], paths[2], input.handle, receiveWindowFrame, context.toOpaque(), &stats, &pixels, pixels.count, &width, &height, &message, 512)
                    let text = String(decoding: message.prefix(while: { $0 != 0 }).map { UInt8(bitPattern: $0) }, as: UTF8.self)
                    let count = UInt64(width) * UInt64(height) * 4
                    return (code, text, code == 42 && count <= pixels.count ? Data(pixels.prefix(Int(count))) : Data(), Int(width), Int(height), Int(stats.gpu_commands), Int(stats.input_messages))
                }.value
                delivery.cancel()
                guard result.0 == 42 else { interactivePixels = nil; interactiveStatus = "Interactive test held: \(interactivePresentationError ?? result.1)"; return }
                guard interactiveMetalFrames > 0, interactiveLiveFrames > 0, interactivePresentationError == nil,
                      let image = windowImage(result.2, width: result.3, height: result.4) else {
                    interactiveStatus = "Interactive test held: Metal presentation was not verified"; return
                }
                interactivePixels = result.2; interactiveWidth = result.3; interactiveHeight = result.4
                interactiveGPUCommands = result.5; interactiveInputMessages = result.6
                interactiveVerified = true; interactiveStatus = result.1
                if let png = image.pngData() { try png.write(to: root.appendingPathComponent("last-verified-interactive-Metal.png"), options: .atomic) }
            } catch { interactiveStatus = error.localizedDescription; alert = error.localizedDescription }
        }
    }

    func runVulkanProbe() {
        guard !nativeDiagnosticBusy else { return }
        probingVulkan = true; vulkanVerified = false; vulkanPreview = nil
        vulkanStatus = "Testing native Vulkan GPU clear/readback…"
        Task {
            defer { probingVulkan = false; saveDiagnostics() }
            let result = await Task.detached(priority: .userInitiated) {
                var pixels = [UInt8](repeating: 0, count: 64 * 64 * 4)
                var report = [CChar](repeating: 0, count: 8192)
                var message = [CChar](repeating: 0, count: 512)
                let code = wc_vulkan_probe(&pixels, 64 * 64 * 4, &report, 8192, &message, 512)
                let text = String(decoding: message.prefix(while: { $0 != 0 }).map { UInt8(bitPattern: $0) }, as: UTF8.self)
                let json = String(decoding: report.prefix(while: { $0 != 0 }).map { UInt8(bitPattern: $0) }, as: UTF8.self)
                return (code, text, json, Data(pixels))
            }.value
            vulkanReportJSON = result.2
            vulkanVerified = result.0 == 42
            vulkanStatus = vulkanVerified ? result.1 : "Vulkan test held: \(result.1)"
            if vulkanVerified, let image = windowImage(result.3, width: 64, height: 64) {
                vulkanPreview = image
                if let png = image.pngData() { try? png.write(to: root.appendingPathComponent("last-verified-Vulkan.png"), options: .atomic) }
            }
        }
    }

    func saveDiagnostics() {
        let record: [String: Any] = [
            "date": ISO8601DateFormatter().string(from: Date()),
            "processID": getpid(),
            "os": ProcessInfo.processInfo.operatingSystemVersionString,
            "developmentSigned": jit.developmentSigned,
            "signingFlags": wc_signing_flags(),
            "txm": jit.txmDescription,
            "nativeJITVerified": jit.verified,
            "jitStatus": jit.status,
            "fexLinked": fexLinked,
            "fexProbe": fexProbeStatus,
            "wineLoaderProbe": wineProbeStatus,
            "wineProcessProbe": wineProcessStatus,
            "wineServerAndX64Verified": wineServerAndX64Verified,
            "peStartupVerified": startupVerified,
            "startupServiceTestRevision": 4,
            "testedSystemInformationClasses": startupVerified ? [0,93,102,114,1000] : [],
            "testedTokenInformationClasses": startupVerified ? [1] : [],
            "peStartupProbe": startupProbeStatus,
            "normalWineConsoleVerified": consoleVerified,
            "normalWineConsoleServiceRevision": 3,
            "finiteObjectWaitsVerified": consoleVerified,
            "apiSetNamespaceVerified": consoleVerified,
            "currentProcessThreadHandlesVerified": consoleVerified,
            "guestThreadsAvailable": false,
            "guestChildProcessesAvailable": false,
            "vulkanGPUVerified": vulkanVerified,
            "vulkanProbe": vulkanStatus,
            "vulkanBackend": (try? JSONSerialization.jsonObject(with: Data(vulkanReportJSON.utf8))) ?? [:],
            "normalWineConsoleProbe": consoleProbeStatus,
            "softwareBitmapVerified": softwareBitmapVerified,
            "softwareBitmapProbe": graphicsProbeStatus,
            "windowDiagnosticVerified": windowVerified,
            "windowDiagnosticRevision": 1,
            "windowProbe": windowProbeStatus,
            "windowLiveFrames": windowLiveFrames,
            "interactiveGUIVerified": interactiveVerified,
            "interactiveGUIRevision": 1,
            "interactiveRunID": interactiveRunID.uuidString,
            "interactivePresentationError": interactivePresentationError ?? "",
            "interactiveGUIProbe": interactiveStatus,
            "interactiveInputMessages": interactiveInputMessages,
            "metalGDIRasterCommands": interactiveGPUCommands,
            "metalPresentedFrames": interactiveMetalFrames,
            "interactiveLiveFrames": interactiveLiveFrames,
            "direct3DAvailable": false,
            "direct3DStartupReachedDriver": direct3DStartupReachedDriver,
            "direct3DStartupProbe": direct3DStatus,
            "direct3DStartupProbeRevision": 1,
            "windowsGUIAvailable": false,
            "normalWineInitializationAvailable": false,
            "windowsRuntimeAvailable": runtimeAvailable
        ]
        if let data = try? JSONSerialization.data(withJSONObject: record, options: [.prettyPrinted, .sortedKeys]) {
            try? data.write(to: root.appendingPathComponent("diagnostics.json"), options: .atomic)
            if jit.verified {
                // Preserve this process's successful proof if a later diagnostic
                // crashes and the next app launch replaces the current report.
                try? data.write(to: root.appendingPathComponent("last-verified-JIT.json"), options: .atomic)
            }
            if wineServerAndX64Verified {
                try? data.write(to: root.appendingPathComponent("last-verified-Wine-process.json"), options: .atomic)
            }
            if consoleVerified { try? data.write(to: root.appendingPathComponent("last-verified-Wine-console.json"), options: .atomic) }
            if vulkanVerified { try? data.write(to: root.appendingPathComponent("last-verified-Vulkan.json"), options: .atomic) }
            if direct3DStartupReachedDriver { try? data.write(to: root.appendingPathComponent("last-observed-Direct3D-startup.json"), options: .atomic) }
            if softwareBitmapVerified { try? data.write(to: root.appendingPathComponent("last-verified-Wine-bitmap.json"), options: .atomic) }
            if windowVerified { try? data.write(to: root.appendingPathComponent("last-verified-Wine-window.json"), options: .atomic) }
            if interactiveVerified { try? data.write(to: root.appendingPathComponent("last-verified-interactive-Metal.json"), options: .atomic) }
            if startupVerified { try? data.write(to: root.appendingPathComponent("last-verified-PE-startup.json"), options: .atomic) }
        }
    }

    func launch(_ game: ImportedGame) {
        launch(.game(executable: gamesRoot.appending(path: game.executablePath)))
    }

    func inspectFolder(_ folder: URL) {
        clearImport()
        _ = folder.startAccessingSecurityScopedResource()
        importFolder = folder
        do {
            let fm = FileManager.default
            guard let enumerator = fm.enumerator(at: folder,
                includingPropertiesForKeys: [.isSymbolicLinkKey, .isRegularFileKey],
                options: [], errorHandler: { _, _ in false }) else {
                throw ImportError.unreadable
            }
            var found: [ExecutableCandidate] = []
            var examined = 0
            for case let file as URL in enumerator {
                examined += 1
                guard examined <= 50_000 else { throw ImportError.tooManyFiles }
                let properties = try file.resourceValues(forKeys: [.isSymbolicLinkKey, .isRegularFileKey])
                // Keep the imported folder self-contained, including during the later full copy.
                guard properties.isSymbolicLink != true else { throw ImportError.symbolicLink }
                guard properties.isRegularFile == true, file.pathExtension.lowercased() == "exe" else { continue }
                if let architecture = try? WindowsExecutable.inspect(file) {
                    found.append(.init(url: file, architecture: architecture,
                        relativePath: String(file.path.dropFirst(folder.path.count + 1))))
                }
            }
            guard !found.isEmpty else { throw ImportError.noExecutable }
            candidates = found.sorted { $0.relativePath.localizedStandardCompare($1.relativePath) == .orderedAscending }
        } catch {
            clearImport(); alert = error.localizedDescription
        }
    }

    func importGame(_ candidate: ExecutableCandidate) {
        guard let folder = importFolder, !importing else { return }
        importing = true
        let id = UUID()
        let destination = gamesRoot.appending(path: id.uuidString, directoryHint: .isDirectory)
        // The folder copy runs off the main actor. Files remain accessible until it completes.
        Task {
            do {
                try await Task.detached(priority: .userInitiated) {
                    try FileManager.default.createDirectory(at: destination.deletingLastPathComponent(), withIntermediateDirectories: true)
                    try FileManager.default.copyItem(at: folder, to: destination)
                }.value
                let title = folder.lastPathComponent
                let game = ImportedGame(id: id, title: title,
                    executablePath: id.uuidString + "/" + candidate.relativePath,
                    architecture: candidate.architecture)
                var next = snapshot
                next.games.append(game)
                // Persist before changing the visible library. A failed save never appears successful.
                try store.save(next)
                snapshot = next
                clearImport()
            } catch {
                // Only clean up the new, app-owned copy, never the selected source folder.
                try? FileManager.default.removeItem(at: destination)
                alert = "Import failed: \(error.localizedDescription)"
            }
            importing = false
        }
    }

    func clearImport() {
        importFolder?.stopAccessingSecurityScopedResource()
        importFolder = nil; candidates = []
    }
}

struct ExecutableCandidate: Identifiable, Sendable {
    var id: String { relativePath }
    let url: URL
    let architecture: WindowsArchitecture
    let relativePath: String
}

private enum ImportError: LocalizedError {
    case unreadable, noExecutable, symbolicLink, tooManyFiles
    var errorDescription: String? {
        switch self {
        case .unreadable: "This folder could not be read. Select a folder stored locally in Files."
        case .noExecutable: "No x86 or x64 Windows executable was found in this folder."
        case .symbolicLink: "This folder contains symbolic links. Select a self-contained copy of the game."
        case .tooManyFiles: "This folder has too many files. Select just one game’s folder."
        }
    }
}
