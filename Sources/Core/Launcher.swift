import Foundation

public enum SessionMode: String, Codable, CaseIterable, Sendable {
    case bigPicture, desktop
    public var title: String { self == .bigPicture ? "Steam Big Picture" : "Windows Desktop" }
}

public struct LauncherPreferences: Codable, Equatable, Sendable {
    public var automaticallyRequestJIT = true
    public var preferredSession: SessionMode = .bigPicture
    public var resolution: RenderResolution = .compact
    public init() {}
}

public enum RenderResolution: String, Codable, CaseIterable, Sendable {
    case compact = "960 × 540"
    case hd = "1280 × 720"
}

public enum LaunchTarget: Equatable, Sendable {
    case session(SessionMode)
    case game(executable: URL)
    case program(WindowsLaunchRequest)
}

public struct WindowsLaunchRequest: Equatable, Sendable {
    public let executable: URL
    public let workingDirectory: URL
    public let arguments: [String]
    public init(executable: URL, workingDirectory: URL, arguments: [String] = []) {
        self.executable = executable; self.workingDirectory = workingDirectory; self.arguments = arguments
    }
}

public struct WindowsShortcut: Codable, Equatable, Identifiable, Sendable {
    public let id: UUID
    public var title: String
    public var executablePath: String
    public var workingDirectoryPath: String
    public var arguments: [String]
    public init(id: UUID = UUID(), title: String, executablePath: String, workingDirectoryPath: String, arguments: [String] = []) {
        self.id = id; self.title = title; self.executablePath = executablePath
        self.workingDirectoryPath = workingDirectoryPath; self.arguments = arguments
    }
    public mutating func relocate(from source: String, to destination: String) {
        func moved(_ path: String) -> String {
            let normalized = path.split(separator: "/").filter { $0 != "." }.joined(separator: "/")
            if normalized == source { return destination }
            if normalized.hasPrefix(source + "/") { return destination + normalized.dropFirst(source.count) }
            return normalized
        }
        executablePath = moved(executablePath)
        workingDirectoryPath = moved(workingDirectoryPath)
    }
}

public enum LaunchBlocker: Error, Equatable, Sendable, LocalizedError {
    case runtimeMissing, jitRequired, executableMissing
    public var errorDescription: String? {
        switch self {
        case .runtimeMissing: "The iOS Windows runtime is not integrated in this build. Wine, FEX, a graphics backend, and host drivers are required before Steam or games can run."
        case .jitRequired: "Enable JIT before starting this session. Turning off automatic activation does not remove the runtime’s JIT requirement."
        case .executableMissing: "This executable is missing. Import its game folder again."
        }
    }
}

public struct RuntimeReadiness: Equatable, Sendable {
    public var runtimeLinked: Bool
    public var jitReady: Bool
    public init(runtimeLinked: Bool, jitReady: Bool) {
        self.runtimeLinked = runtimeLinked; self.jitReady = jitReady
    }
    public func blocker(for target: LaunchTarget, fileExists: (URL) -> Bool) -> LaunchBlocker? {
        guard runtimeLinked else { return .runtimeMissing }
        guard jitReady else { return .jitRequired }
        if case .game(let url) = target, !fileExists(url) { return .executableMissing }
        if case .program(let request) = target, !fileExists(request.executable) { return .executableMissing }
        return nil
    }
}

/// Implement with linked, audited iOS libraries. The launcher never shells out to another app or PC.
@MainActor public protocol WindowsRuntimeBackend {
    var readiness: RuntimeReadiness { get }
    func launch(_ target: LaunchTarget, preferences: LauncherPreferences) async throws
}

/// An explicit unavailable backend until the iOS port can execute a validated Windows test program.
@MainActor public struct UnavailableWindowsRuntime: WindowsRuntimeBackend {
    public init() {}
    public var readiness: RuntimeReadiness { .init(runtimeLinked: false, jitReady: false) }
    public func launch(_ target: LaunchTarget, preferences: LauncherPreferences) async throws {
        throw LaunchBlocker.runtimeMissing
    }
}

public struct ImportedGame: Codable, Equatable, Identifiable, Sendable {
    public let id: UUID
    public var title: String
    public let executablePath: String
    public let architecture: WindowsArchitecture
    public init(id: UUID, title: String, executablePath: String, architecture: WindowsArchitecture) {
        self.id = id; self.title = title; self.executablePath = executablePath; self.architecture = architecture
    }
}

public struct LibrarySnapshot: Codable, Equatable, Sendable {
    public var preferences: LauncherPreferences
    public var games: [ImportedGame]
    public var shortcuts: [WindowsShortcut]
    public init(preferences: LauncherPreferences = .init(), games: [ImportedGame] = [], shortcuts: [WindowsShortcut] = []) {
        self.preferences = preferences; self.games = games; self.shortcuts = shortcuts
    }
    private enum CodingKeys: String, CodingKey { case preferences, games, shortcuts }
    public init(from decoder: any Decoder) throws {
        let values = try decoder.container(keyedBy: CodingKeys.self)
        preferences = try values.decode(LauncherPreferences.self, forKey: .preferences)
        games = try values.decode([ImportedGame].self, forKey: .games)
        shortcuts = try values.decodeIfPresent([WindowsShortcut].self, forKey: .shortcuts) ?? []
    }
}

public struct LibraryStore: Sendable {
    public let file: URL
    public init(file: URL) { self.file = file }
    public func load() throws -> LibrarySnapshot {
        guard FileManager.default.fileExists(atPath: file.path) else { return .init() }
        return try JSONDecoder().decode(LibrarySnapshot.self, from: Data(contentsOf: file))
    }
    public func save(_ snapshot: LibrarySnapshot) throws {
        // Never overwrite recoverable but unreadable metadata with an empty fallback snapshot.
        // Library recovery must be explicit, including after an external Files edit.
        if FileManager.default.fileExists(atPath: file.path) { _ = try load() }
        try FileManager.default.createDirectory(at: file.deletingLastPathComponent(), withIntermediateDirectories: true)
        let encoder = JSONEncoder(); encoder.outputFormatting = [.prettyPrinted, .sortedKeys]
        try encoder.encode(snapshot).write(to: file, options: .atomic)
    }
}
