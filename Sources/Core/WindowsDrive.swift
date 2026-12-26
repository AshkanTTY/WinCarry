import Foundation

public enum DriveError: Error, LocalizedError {
    case unsafePath, symbolicLink, invalidName, unreadable, tooManyFiles, destinationExists, recursiveMove
    public var errorDescription: String? {
        switch self {
        case .unsafePath: "Choose a location inside WinCarry’s Windows C: drive."
        case .symbolicLink: "Symbolic links are not supported. Select a self-contained file or folder."
        case .invalidName: "Use a name without slashes, backslashes, colons, or control characters."
        case .unreadable: "Some files could not be read. Download the complete folder to this device first."
        case .tooManyFiles: "Select a smaller folder containing no more than 50,000 files and directories."
        case .destinationExists: "An item with that name already exists. Nothing was overwritten."
        case .recursiveMove: "A folder cannot be moved inside itself."
        }
    }
}

public struct DriveItem: Identifiable, Sendable {
    public var id: String { relativePath }
    public let relativePath: String
    public let name: String
    public let isDirectory: Bool
    public let isExecutable: Bool
}

/// All Windows content, including installers and shortcuts, uses this one C: drive.
public struct WindowsDrive: Sendable {
    public let root: URL
    public init(root: URL) { self.root = root.standardizedFileURL }

    public func prepare() throws {
        for directory in ["", "Inbox", "Games"] {
            try FileManager.default.createDirectory(at: resolve(directory), withIntermediateDirectories: true)
        }
    }

    public func resolve(_ relativePath: String) throws -> URL {
        guard !relativePath.hasPrefix("/"), !relativePath.contains("\\"), !relativePath.contains(":"),
              !relativePath.unicodeScalars.contains(where: { $0.value < 32 }),
              !relativePath.split(separator: "/", omittingEmptySubsequences: false).contains("..") else { throw DriveError.unsafePath }
        let url = relativePath.isEmpty ? root : root.appendingPathComponent(relativePath)
        let canonicalRoot = root.resolvingSymlinksInPath().standardizedFileURL.path
        let canonical = url.resolvingSymlinksInPath().standardizedFileURL.path
        guard canonical == canonicalRoot || canonical.hasPrefix(canonicalRoot + "/") else { throw DriveError.unsafePath }
        // Even links pointing back inside C: are refused, so later moves cannot alter their meaning.
        var cursor = root
        for component in relativePath.split(separator: "/") {
            cursor.appendPathComponent(String(component))
            if (try? cursor.resourceValues(forKeys: [.isSymbolicLinkKey]).isSymbolicLink) == true { throw DriveError.symbolicLink }
        }
        return url.standardizedFileURL
    }

    public func relativePath(of url: URL) throws -> String {
        let base = root.standardizedFileURL.path
        let path = url.standardizedFileURL.path
        guard path == base || path.hasPrefix(base + "/") else { throw DriveError.unsafePath }
        let relative = path == base ? "" : String(path.dropFirst(base.count + 1))
        _ = try resolve(relative)
        return relative
    }

    public func list(_ directory: String) throws -> [DriveItem] {
        let url = try resolve(directory)
        let files = try FileManager.default.contentsOfDirectory(at: url,
            includingPropertiesForKeys: [.isDirectoryKey, .isSymbolicLinkKey], options: [.skipsHiddenFiles])
        return try files.map { file in
            let relative = try relativePath(of: file)
            let isDirectory = try file.resourceValues(forKeys: [.isDirectoryKey]).isDirectory == true
            return DriveItem(relativePath: relative, name: file.lastPathComponent, isDirectory: isDirectory,
                isExecutable: !isDirectory && file.pathExtension.lowercased() == "exe")
        }.sorted { a, b in
            if a.isDirectory != b.isDirectory { return a.isDirectory }
            return a.name.localizedStandardCompare(b.name) == .orderedAscending
        }
    }

    public func createDirectory(named name: String, in directory: String) throws {
        try validate(name)
        let parent = try resolve(directory)
        let target = parent.appendingPathComponent(name)
        guard !FileManager.default.fileExists(atPath: target.path) else { throw DriveError.destinationExists }
        try FileManager.default.createDirectory(at: target, withIntermediateDirectories: false)
    }

    public func copyIntoInbox(_ source: URL) throws -> String {
        try prepare()
        try validate(source.lastPathComponent)
        let sourcePath = source.resolvingSymlinksInPath().standardizedFileURL.path
        let stagingParent = root.deletingLastPathComponent().resolvingSymlinksInPath().standardizedFileURL.path
        // A Files selection can point back into this app. Never create the
        // staging copy inside the selected source tree itself.
        guard sourcePath != stagingParent, !stagingParent.hasPrefix(sourcePath + "/") else { throw DriveError.recursiveMove }
        try validateTree(source)
        let inbox = try resolve("Inbox")
        let fm = FileManager.default
        var destination = inbox.appendingPathComponent(source.lastPathComponent)
        var counter = 2
        while fm.fileExists(atPath: destination.path) {
            let stem = source.deletingPathExtension().lastPathComponent
            let ext = source.pathExtension.isEmpty ? "" : "." + source.pathExtension
            destination = inbox.appendingPathComponent("\(stem) \(counter)\(ext)")
            counter += 1
        }
        // Copy into a private staging directory before publishing the item in C:.
        let staging = root.deletingLastPathComponent().appendingPathComponent(".imports/" + UUID().uuidString)
        try fm.createDirectory(at: staging, withIntermediateDirectories: true)
        defer { try? fm.removeItem(at: staging) }
        let payload = staging.appendingPathComponent(source.lastPathComponent)
        try fm.copyItem(at: source, to: payload)
        try validateTree(payload)
        try fm.moveItem(at: payload, to: destination)
        return try relativePath(of: destination)
    }

    public func move(_ source: String, into directory: String) throws -> String {
        guard !source.isEmpty else { throw DriveError.unsafePath }
        let from = try resolve(source), parent = try resolve(directory)
        let to = parent.appendingPathComponent(from.lastPathComponent)
        let newPath = try relativePath(of: to)
        guard newPath != source, !newPath.hasPrefix(source + "/") else { throw DriveError.recursiveMove }
        guard !FileManager.default.fileExists(atPath: to.path) else { throw DriveError.destinationExists }
        try FileManager.default.moveItem(at: from, to: to)
        return newPath
    }

    public func launchRequest(for shortcut: WindowsShortcut) throws -> WindowsLaunchRequest {
        let executable = try resolve(shortcut.executablePath)
        _ = try WindowsExecutable.inspect(executable)
        let workingDirectory = try resolve(shortcut.workingDirectoryPath)
        var isDirectory: ObjCBool = false
        guard FileManager.default.fileExists(atPath: workingDirectory.path, isDirectory: &isDirectory), isDirectory.boolValue else { throw DriveError.unreadable }
        return WindowsLaunchRequest(executable: executable, workingDirectory: workingDirectory, arguments: shortcut.arguments)
    }

    private func validate(_ name: String) throws {
        guard !name.isEmpty, name != ".", name != "..",
              !name.contains("/"), !name.contains("\\"), !name.contains(":"),
              !name.unicodeScalars.contains(where: { $0.value < 32 }) else { throw DriveError.invalidName }
    }

    private func validateTree(_ source: URL) throws {
        let properties = try source.resourceValues(forKeys: [.isSymbolicLinkKey, .isDirectoryKey])
        guard properties.isSymbolicLink != true else { throw DriveError.symbolicLink }
        guard properties.isDirectory == true else { return }
        var enumerationFailed = false
        guard let enumerator = FileManager.default.enumerator(at: source,
            includingPropertiesForKeys: [.isSymbolicLinkKey], options: [],
            errorHandler: { _, _ in enumerationFailed = true; return false }) else { throw DriveError.unreadable }
        var count = 0
        for case let item as URL in enumerator {
            count += 1
            guard count <= 50_000 else { throw DriveError.tooManyFiles }
            try validate(item.lastPathComponent)
            guard try item.resourceValues(forKeys: [.isSymbolicLinkKey]).isSymbolicLink != true else { throw DriveError.symbolicLink }
        }
        if enumerationFailed { throw DriveError.unreadable }
    }
}
