import Foundation

public enum WindowsArchitecture: String, Codable, Sendable { case x86, x64 }

public enum ExecutableError: Error, LocalizedError {
    case invalidPE, unsupportedMachine
    public var errorDescription: String? {
        switch self {
        case .invalidPE: "This file is not a valid Windows PE executable."
        case .unsupportedMachine: "Select an x86 or x64 Windows executable."
        }
    }
}

public enum WindowsExecutable {
    public static func inspect(_ url: URL) throws -> WindowsArchitecture {
        let file = try FileHandle(forReadingFrom: url); defer { try? file.close() }
        guard let dos = try file.read(upToCount: 64), dos.count == 64 else { throw ExecutableError.invalidPE }
        guard dos[0] == 0x4d, dos[1] == 0x5a else { throw ExecutableError.invalidPE }
        let offset = (0..<4).reduce(UInt32(0)) { $0 | UInt32(dos[60 + $1]) << ($1 * 8) }
        guard offset >= 64, offset <= 16 * 1024 * 1024 else { throw ExecutableError.invalidPE }
        try file.seek(toOffset: UInt64(offset))
        guard let pe = try file.read(upToCount: 24), pe.count == 24,
              Array(pe.prefix(4)) == [0x50, 0x45, 0, 0] else { throw ExecutableError.invalidPE }
        // Reject DLLs and COFF objects: this picker needs an executable image.
        let flags = UInt16(pe[22]) | UInt16(pe[23]) << 8
        guard flags & 0x0002 != 0, flags & 0x2000 == 0 else { throw ExecutableError.invalidPE }
        let machine = UInt16(pe[4]) | UInt16(pe[5]) << 8
        switch machine {
        case 0x014c: return .x86
        case 0x8664: return .x64
        default: throw ExecutableError.unsupportedMachine
        }
    }
}
