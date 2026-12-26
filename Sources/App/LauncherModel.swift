import Foundation
import Observation
import WinCarryCore
import WinCarryNative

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
    var wineProbeStatus = "Not run on device"
    var probingWine = false
    var probingWineProcess = false
    var wineProcessStatus = "Not run on device"
    var wineServerAndX64Verified = false
    var probingStartup = false
    var startupVerified = false
    var startupProbeStatus = "Not run on device"
    var nativeDiagnosticBusy: Bool { probingStartup || probingWineProcess || probingWine || probingFEX }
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
            "startupServiceTestRevision": 2,
            "testedSystemInformationClasses": startupVerified ? [0,114,1000] : [],
            "testedTokenInformationClasses": startupVerified ? [1] : [],
            "peStartupProbe": startupProbeStatus,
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
