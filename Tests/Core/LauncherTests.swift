import XCTest
@testable import WinCarryCore

final class LauncherTests: XCTestCase {
    private func temporaryDirectory() throws -> URL {
        let directory = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        try FileManager.default.createDirectory(at: directory, withIntermediateDirectories: true)
        addTeardownBlock { try FileManager.default.removeItem(at: directory) }
        return directory
    }

    func testMissingRuntimeCannotLaunchAnyTarget() {
        let readiness = RuntimeReadiness(runtimeLinked: false, jitReady: true)
        for target in [LaunchTarget.session(.bigPicture), .session(.desktop), .game(executable: URL(fileURLWithPath: "/missing.exe"))] {
            XCTAssertEqual(readiness.blocker(for: target, fileExists: { _ in true }), .runtimeMissing)
        }
    }

    func testRuntimeStillNeedsJITWhenAutomaticPreferenceIsOff() {
        var preferences = LauncherPreferences()
        preferences.automaticallyRequestJIT = false
        XCTAssertFalse(preferences.automaticallyRequestJIT)
        let readiness = RuntimeReadiness(runtimeLinked: true, jitReady: false)
        XCTAssertEqual(readiness.blocker(for: .session(.desktop), fileExists: { _ in true }), .jitRequired)
    }

    func testExecutableExistenceCheckedBeforeGameLaunch() {
        let readiness = RuntimeReadiness(runtimeLinked: true, jitReady: true)
        let game = LaunchTarget.game(executable: URL(fileURLWithPath: "/game.exe"))
        XCTAssertEqual(readiness.blocker(for: game, fileExists: { _ in false }), .executableMissing)
        XCTAssertNil(readiness.blocker(for: game, fileExists: { _ in true }))
        XCTAssertNil(readiness.blocker(for: .session(.bigPicture), fileExists: { _ in false }))
    }

    func testLibraryAndSettingsSurviveReload() throws {
        let store = LibraryStore(file: try temporaryDirectory().appendingPathComponent("nested/library.json"))
        var snapshot = LibrarySnapshot()
        snapshot.preferences.automaticallyRequestJIT = false
        snapshot.preferences.preferredSession = .desktop
        snapshot.preferences.resolution = .hd
        snapshot.games = [.init(id: UUID(), title: "My game", executablePath: "folder/game.exe", architecture: .x64)]
        try store.save(snapshot)
        XCTAssertEqual(try store.load(), snapshot)
    }

    func testMissingLibraryStartsEmptyButCorruptionIsNotSilentlyLost() throws {
        let file = try temporaryDirectory().appendingPathComponent("library.json")
        let store = LibraryStore(file: file)
        XCTAssertEqual(try store.load(), LibrarySnapshot())
        try Data("not json".utf8).write(to: file)
        XCTAssertThrowsError(try store.load())
        XCTAssertThrowsError(try store.save(.init()), "An empty fallback must not overwrite recoverable metadata")
        XCTAssertEqual(try Data(contentsOf: file), Data("not json".utf8))
    }

    private func executable(machine: UInt16, flags: UInt16 = 0x0002) -> Data {
        var data = Data(repeating: 0, count: 88)
        data[0] = 0x4d; data[1] = 0x5a; data[60] = 64
        data[64] = 0x50; data[65] = 0x45
        data[68] = UInt8(machine & 255); data[69] = UInt8(machine >> 8)
        data[86] = UInt8(flags & 255); data[87] = UInt8(flags >> 8)
        return data
    }

    func testRecognizesBothWindowsCPUArchitectures() throws {
        let file = try temporaryDirectory().appendingPathComponent("game.exe")
        try executable(machine: 0x8664).write(to: file)
        XCTAssertEqual(try WindowsExecutable.inspect(file), .x64)
        try executable(machine: 0x014c).write(to: file)
        XCTAssertEqual(try WindowsExecutable.inspect(file), .x86)
    }

    func testRejectsTruncatedMalformedAndUnsupportedExecutables() throws {
        let file = try temporaryDirectory().appendingPathComponent("game.exe")
        var badOffset = executable(machine: 0x8664); badOffset[63] = 255
        var badSignature = executable(machine: 0x8664); badSignature[65] = 0
        for bytes in [Data(), Data("hello.exe".utf8), executable(machine: 0x8664).prefix(70),
                      executable(machine: 0xaa64), executable(machine: 0x8664, flags: 0x2002),
                      executable(machine: 0x8664, flags: 0), badOffset, badSignature] {
            try bytes.write(to: file)
            XCTAssertThrowsError(try WindowsExecutable.inspect(file))
        }
    }

    @MainActor func testUnavailableBackendNeverReportsSuccess() async {
        let backend = UnavailableWindowsRuntime()
        XCTAssertFalse(backend.readiness.runtimeLinked)
        do {
            try await backend.launch(.session(.bigPicture), preferences: .init())
            XCTFail("Missing runtime must not report a successful launch")
        } catch {
            XCTAssertEqual(error as? LaunchBlocker, .runtimeMissing)
        }
    }

    func testInstallerFolderImportPreservesSupportingFilesAndOriginals() throws {
        let base = try temporaryDirectory()
        let source = base.appendingPathComponent("Setup files")
        try FileManager.default.createDirectory(at: source, withIntermediateDirectories: true)
        try executable(machine: 0x8664).write(to: source.appendingPathComponent("install.exe"))
        try Data([1, 2, 3]).write(to: source.appendingPathComponent("data.bin"))
        let drive = WindowsDrive(root: base.appendingPathComponent("Windows/drive_c"))
        let imported = try drive.copyIntoInbox(source)
        XCTAssertEqual(imported, "Inbox/Setup files")
        XCTAssertEqual(try Data(contentsOf: drive.resolve(imported + "/data.bin")), Data([1, 2, 3]))
        XCTAssertTrue(FileManager.default.fileExists(atPath: source.appendingPathComponent("install.exe").path))
        XCTAssertEqual(try drive.copyIntoInbox(source), "Inbox/Setup files 2")
    }

    func testIndividualInstallerImportAndShortcutRequest() throws {
        let base = try temporaryDirectory()
        let source = base.appendingPathComponent("install.exe")
        try executable(machine: 0x8664).write(to: source)
        let drive = WindowsDrive(root: base.appendingPathComponent("drive_c"))
        let path = try drive.copyIntoInbox(source)
        let shortcut = WindowsShortcut(title: "Setup", executablePath: path, workingDirectoryPath: "Inbox", arguments: ["/D=C:\\Program Files\\Example", "-windowed"])
        let request = try drive.launchRequest(for: shortcut)
        XCTAssertEqual(request.executable, try drive.resolve("Inbox/install.exe"))
        XCTAssertEqual(request.arguments.count, 2)
        XCTAssertEqual(request.arguments.first, "/D=C:\\Program Files\\Example")
        let store = LibraryStore(file: base.appendingPathComponent("library.json"))
        try store.save(.init(shortcuts: [shortcut]))
        XCTAssertEqual(try store.load().shortcuts, [shortcut])
    }

    func testMovesRelocateShortcutsWithoutOpeningDesktop() throws {
        let base = try temporaryDirectory()
        let drive = WindowsDrive(root: base.appendingPathComponent("drive_c"))
        try drive.prepare()
        try drive.createDirectory(named: "Example", in: "Inbox")
        try executable(machine: 0x8664).write(to: drive.resolve("Inbox/Example/game.exe"))
        var shortcut = WindowsShortcut(title: "Example", executablePath: "Inbox/Example/game.exe", workingDirectoryPath: "Inbox//./Example/")
        let destination = try drive.move("Inbox/Example", into: "Games")
        shortcut.relocate(from: "Inbox/Example", to: destination)
        XCTAssertEqual(shortcut.executablePath, "Games/Example/game.exe")
        XCTAssertEqual(shortcut.workingDirectoryPath, "Games/Example")
        let target = LaunchTarget.program(try drive.launchRequest(for: shortcut))
        if case .program(let request) = target { XCTAssertEqual(request.executable.lastPathComponent, "game.exe") }
        else { XCTFail("Shortcut should request a program, not a desktop session") }
    }

    func testDriveRejectsTraversalSymlinksAndRecursiveMoves() throws {
        let base = try temporaryDirectory()
        let drive = WindowsDrive(root: base.appendingPathComponent("drive_c"))
        try drive.prepare()
        for path in ["../escape", "/tmp/escape", "C:\\escape", "Games/../../escape"] {
            XCTAssertThrowsError(try drive.resolve(path))
        }
        try FileManager.default.createSymbolicLink(at: drive.root.appendingPathComponent("escape"), withDestinationURL: base)
        XCTAssertThrowsError(try drive.resolve("escape/data"))
        XCTAssertThrowsError(try drive.copyIntoInbox(drive.root.appendingPathComponent("escape")))
        try drive.createDirectory(named: "Nested", in: "Games")
        XCTAssertThrowsError(try drive.move("Games", into: "Games/Nested"))
    }

    func testMoveCollisionLeavesBothFilesIntact() throws {
        let base = try temporaryDirectory()
        let drive = WindowsDrive(root: base.appendingPathComponent("drive_c"))
        try drive.prepare()
        try Data([1]).write(to: drive.resolve("Inbox/install.exe"))
        try Data([2]).write(to: drive.resolve("Games/install.exe"))
        XCTAssertThrowsError(try drive.move("Inbox/install.exe", into: "Games"))
        XCTAssertEqual(try Data(contentsOf: drive.resolve("Inbox/install.exe")), Data([1]))
        XCTAssertEqual(try Data(contentsOf: drive.resolve("Games/install.exe")), Data([2]))
    }

    func testImportCannotStageInsideItsOwnSourceTree() throws {
        let base = try temporaryDirectory()
        let drive = WindowsDrive(root: base.appendingPathComponent("Windows/drive_c"))
        try drive.prepare()
        try Data([1, 2]).write(to: drive.resolve("Inbox/original.bin"))
        XCTAssertThrowsError(try drive.copyIntoInbox(base.appendingPathComponent("Windows")))
        XCTAssertEqual(try Data(contentsOf: drive.resolve("Inbox/original.bin")), Data([1, 2]))
    }

    func testOldLibraryWithoutShortcutsStillLoads() throws {
        let old = #"{"preferences":{"automaticallyRequestJIT":false,"preferredSession":"desktop","resolution":"960 × 540"},"games":[]}"#
        let snapshot = try JSONDecoder().decode(LibrarySnapshot.self, from: Data(old.utf8))
        XCTAssertTrue(snapshot.shortcuts.isEmpty)
        XCTAssertFalse(snapshot.preferences.automaticallyRequestJIT)
    }

    func testStikDebugRequestTargetsOurRunningProcessAndFixedScript() throws {
        let url = try StikDebugRequest.makeURL(bundleIdentifier: "dev.wincarry.test", processID: 1234, txmPresent: false)
        let parts = try XCTUnwrap(URLComponents(url: url, resolvingAgainstBaseURL: false))
        XCTAssertEqual(parts.scheme, "stikdebug")
        XCTAssertEqual(parts.host, "enable-jit")
        XCTAssertEqual(parts.queryItems?.first { $0.name == "pid" }?.value, "1234")
        XCTAssertEqual(parts.queryItems?.first { $0.name == "bundle-id" }?.value, "dev.wincarry.test")
        XCTAssertFalse(parts.queryItems?.contains { $0.name == "script-name" } ?? true)
        let txm = try StikDebugRequest.makeURL(bundleIdentifier: "dev.wincarry.test", processID: 1234, txmPresent: true)
        XCTAssertEqual(URLComponents(url: txm, resolvingAgainstBaseURL: false)?.queryItems?.first { $0.name == "script-name" }?.value, "universal.js")
        XCTAssertThrowsError(try StikDebugRequest.makeURL(bundleIdentifier: "", processID: 0, txmPresent: false))
    }
}
