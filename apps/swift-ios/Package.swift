// swift-tools-version: 6.0
import PackageDescription

let coreLibDir = "\(Context.packageDirectory)/../../build/core"

let package = Package(
    name: "LinguaLiveSwift",
    platforms: [
        .iOS(.v17),
        .macOS(.v14)
    ],
    products: [
        .library(name: "LinguaLiveApp", targets: ["LinguaLiveApp"])
    ],
    targets: [
        .systemLibrary(
            name: "CLinguaLive",
            path: "CLinguaLive"
        ),
        .target(
            name: "LinguaLiveApp",
            dependencies: ["CLinguaLive"],
            path: ".",
            exclude: ["Tests", "CLinguaLive"],
            sources: [
                "DesignSystem",
                "NativeBridge",
                "Features",
                "LinguaLive"
            ],
            linkerSettings: [
                .unsafeFlags(["-L\(coreLibDir)", "-llingualive_core", "-Xlinker", "-rpath", "-Xlinker", coreLibDir])
            ]
        ),
        .testTarget(
            name: "LinguaLiveAppTests",
            dependencies: ["LinguaLiveApp"],
            path: "Tests"
        )
    ]
)
