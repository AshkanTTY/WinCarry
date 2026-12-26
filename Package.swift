// swift-tools-version: 6.0
import PackageDescription

let package = Package(
    name: "WinCarryCore",
    platforms: [.iOS(.v17), .macOS(.v14)],
    products: [.library(name: "WinCarryCore", targets: ["WinCarryCore"])],
    targets: [
        .target(name: "WinCarryNative", path: "Sources/Native", publicHeadersPath: "include",
            linkerSettings: [.linkedFramework("CoreFoundation", .when(platforms: [.iOS]))]),
        .target(name: "WinCarryCore", dependencies: ["WinCarryNative"], path: "Sources/Core"),
        .testTarget(name: "WinCarryCoreTests", dependencies: ["WinCarryCore"], path: "Tests/Core")
    ]
)
