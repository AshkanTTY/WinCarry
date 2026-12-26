import Foundation

public enum StikDebugRequest {
    public static func makeURL(bundleIdentifier: String, processID: Int32, txmPresent: Bool) throws -> URL {
        guard !bundleIdentifier.isEmpty, processID > 0 else { throw DriveError.invalidName }
        var components = URLComponents()
        components.scheme = "stikdebug"; components.host = "enable-jit"
        components.queryItems = [
            .init(name: "bundle-id", value: bundleIdentifier),
            .init(name: "pid", value: String(processID))
        ]
        if txmPresent { components.queryItems?.append(.init(name: "script-name", value: "universal.js")) }
        guard let url = components.url else { throw DriveError.invalidName }
        return url
    }
}
