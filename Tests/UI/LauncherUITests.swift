import XCTest

@MainActor
final class LauncherUITests: XCTestCase {
    func capture(_ name: String, app: XCUIApplication) {
        // Capture the complete display; app.screenshot() crops incorrectly after
        // rotation with this older simulator runtime and the installed Xcode.
        let attachment = XCTAttachment(screenshot: XCUIScreen.main.screenshot())
        attachment.name = name
        attachment.lifetime = .keepAlways
        add(attachment)
    }

    func testNavigationLaunchPrerequisitesAndSavedJITPreference() {
        continueAfterFailure = false
        XCUIDevice.shared.orientation = .portrait
        let app = XCUIApplication()
        app.launch()
        XCTAssertTrue(app.buttons["import-game"].waitForExistence(timeout: 10))
        XCTAssertTrue(app.staticTexts["Make room for play."].exists)
        capture("01-library-portrait", app: app)

        app.buttons["tab-sessions"].tap()
        XCTAssertTrue(app.buttons["session-bigPicture"].exists)
        XCTAssertTrue(app.buttons["session-desktop"].exists)
        capture("02-sessions-portrait", app: app)
        app.buttons["session-bigPicture"].tap()
        XCTAssertTrue(app.alerts["Session unavailable"].waitForExistence(timeout: 3))
        XCTAssertTrue(app.alerts.staticTexts.containing(NSPredicate(format: "label CONTAINS %@", "not integrated")).firstMatch.exists)
        app.alerts.buttons["OK"].tap()

        app.buttons["tab-files"].tap()
        XCTAssertTrue(app.buttons["drive-item-Inbox"].waitForExistence(timeout: 3))
        XCTAssertTrue(app.buttons["drive-item-Games"].exists)
        capture("05-windows-files", app: app)

        app.buttons["tab-system"].tap()
        let jit = app.switches["automatic-jit"]
        XCTAssertTrue(jit.waitForExistence(timeout: 3))
        let before = jit.value as? String
        jit.tap()
        let after = jit.value as? String
        XCTAssertNotEqual(before, after)
        capture("03-system-portrait", app: app)
        app.terminate()
        app.launch()
        app.buttons["tab-system"].tap()
        XCTAssertEqual(app.switches["automatic-jit"].value as? String, after)
        app.switches["automatic-jit"].tap()

        app.buttons["tab-library"].tap()
        XCUIDevice.shared.orientation = .landscapeLeft
        let landscape = XCTNSPredicateExpectation(predicate: NSPredicate { _, _ in
            app.frame.width > app.frame.height
        }, object: nil)
        XCTAssertEqual(XCTWaiter.wait(for: [landscape], timeout: 5), .completed)
        app.buttons["tab-sessions"].tap()
        XCTAssertTrue(app.buttons["session-bigPicture"].waitForExistence(timeout: 3))
        app.buttons["tab-library"].tap()
        capture("04-library-landscape", app: app)
        XCUIDevice.shared.orientation = .portrait
    }

    func testPhysicalNativeAndFEXDiagnostic() throws {
        #if targetEnvironment(simulator)
        throw XCTSkip("The JIT/FEX execution diagnostic requires the physical test iPhone.")
        #else
        continueAfterFailure = false
        let app = XCUIApplication()
        app.launch()
        app.buttons["tab-system"].tap()
        let enable = app.buttons["enable-jit"]
        XCTAssertTrue(enable.waitForExistence(timeout: 5))
        if !enable.isHittable { app.swipeUp() }
        enable.tap()
        // iOS asks before the first cross-app URL handoff. Accept only this
        // expected StikDebug request, already authorized by the diagnostic task.
        let springboard = XCUIApplication(bundleIdentifier: "com.apple.springboard")
        let open = springboard.alerts.buttons["Open"]
        if open.waitForExistence(timeout: 5) { open.tap() }
        else if app.alerts.buttons["Open"].exists { app.alerts.buttons["Open"].tap() }
        confirmStikDebugRequest(app: app)
        let verified = app.staticTexts["Native JIT verified"]
        let acquired = verified.waitForExistence(timeout: 100)
        capture("physical-jit-result", app: app)
        XCTAssertTrue(acquired, "Native JIT was not verified; inspect the device diagnostic report before attempting FEX.")
        let probe = app.buttons["Run x64 FEX diagnostic"]
        for _ in 0..<4 where !probe.isHittable { app.swipeUp() }
        XCTAssertTrue(probe.isHittable)
        probe.tap()
        let passed = app.staticTexts["x64 probe returned 42; Windows execution remains untested"]
        XCTAssertTrue(passed.waitForExistence(timeout: 30))
        capture("physical-fex-result", app: app)
        #endif
    }

    func testManualInstallerShortcutPersists() throws {
        #if !targetEnvironment(simulator)
        throw XCTSkip("This test uses a synthetic fixture seeded only in the simulator inbox.")
        #else
        continueAfterFailure = false
        let app = XCUIApplication()
        app.launch()
        app.buttons["tab-files"].tap()
        app.buttons["drive-item-Inbox"].tap()
        let folder = app.buttons["drive-item-WinCarry-Test"]
        guard folder.waitForExistence(timeout: 3) else { throw XCTSkip("Seed the WinCarry-Test fixture in the simulator inbox first.") }
        folder.tap()
        app.buttons["Actions for example.exe"].tap()
        app.buttons["Create launcher shortcut"].tap()
        let name = app.textFields["shortcut-name"]
        XCTAssertTrue(name.waitForExistence(timeout: 3))
        name.tap()
        name.press(forDuration: 1)
        if app.menuItems["Select All"].exists { app.menuItems["Select All"].tap() }
        // The default name is "example"; delete it explicitly rather than depending on a selection menu.
        name.typeText(String(repeating: XCUIKeyboardKey.delete.rawValue, count: 100))
        name.typeText("WinCarry Test Shortcut")
        app.buttons["save-shortcut"].tap()
        app.buttons["tab-library"].tap()
        let shortcut = app.buttons["shortcut-WinCarry Test Shortcut"].firstMatch
        for _ in 0..<4 where !shortcut.isHittable { app.swipeUp() }
        XCTAssertTrue(shortcut.isHittable)
        capture("06-manual-shortcut", app: app)
        shortcut.tap()
        XCTAssertTrue(app.alerts["Session unavailable"].waitForExistence(timeout: 3))
        app.alerts.buttons["OK"].tap()
        app.terminate()
        app.launch()
        XCTAssertTrue(app.buttons["shortcut-WinCarry Test Shortcut"].firstMatch.waitForExistence(timeout: 5))
        #endif
    }

    func testPhysicalWineLoaderDiagnostic() throws {
        #if targetEnvironment(simulator)
        throw XCTSkip("Wine PE execution requires the physical iPhone.")
        #else
        continueAfterFailure = false
        let app = XCUIApplication()
        app.launch()
        app.buttons["tab-system"].tap()
        let enable = app.buttons["enable-jit"]
        XCTAssertTrue(enable.waitForExistence(timeout: 5))
        for _ in 0..<4 where !enable.isHittable { app.swipeUp() }
        enable.tap()
        let springboard = XCUIApplication(bundleIdentifier: "com.apple.springboard")
        if springboard.alerts.buttons["Open"].waitForExistence(timeout: 3) { springboard.alerts.buttons["Open"].tap() }
        confirmStikDebugRequest(app: app)
        XCTAssertTrue(app.staticTexts["Native JIT verified"].waitForExistence(timeout: 100))
        let probe = app.buttons["wine-loader-probe"]
        for _ in 0..<5 where !probe.isHittable { app.swipeUp() }
        XCTAssertTrue(probe.isHittable)
        probe.tap()
        XCTAssertTrue(app.staticTexts["Wine PE loader test returned 42; Steam services remain unavailable"].waitForExistence(timeout: 30))
        capture("physical-wine-loader-result", app: app)
        #endif
    }

    func testPhysicalWineProcessAndX64Diagnostic() throws {
        #if targetEnvironment(simulator)
        throw XCTSkip("Wine server/FEX execution requires the physical iPhone.")
        #else
        continueAfterFailure = false
        let app = XCUIApplication()
        app.launch()
        app.buttons["tab-system"].tap()
        let enable = app.buttons["enable-jit"]
        XCTAssertTrue(enable.waitForExistence(timeout: 5))
        for _ in 0..<5 where !enable.isHittable { app.swipeUp() }
        enable.tap()
        let springboard = XCUIApplication(bundleIdentifier: "com.apple.springboard")
        if springboard.alerts.buttons["Open"].waitForExistence(timeout: 3) { springboard.alerts.buttons["Open"].tap() }
        confirmStikDebugRequest(app: app)
        XCTAssertTrue(app.staticTexts["Native JIT verified"].waitForExistence(timeout: 100))
        let probe = app.buttons["wine-process-probe"]
        for _ in 0..<6 where !probe.isHittable { app.swipeUp() }
        XCTAssertTrue(probe.isHittable)
        probe.tap()
        XCTAssertTrue(app.staticTexts["x64 Windows code, Wine API and server events passed: 42; Steam startup unavailable"].waitForExistence(timeout: 30))
        capture("physical-wine-process-x64-result", app: app)
        #endif
    }

    func testPhysicalWineStartupDiagnostic() throws {
        #if targetEnvironment(simulator)
        throw XCTSkip("Wine server/FEX execution requires the physical iPhone.")
        #else
        continueAfterFailure = false
        let app = XCUIApplication()
        app.launch()
        app.buttons["tab-system"].tap()
        let enable = app.buttons["enable-jit"]
        XCTAssertTrue(enable.waitForExistence(timeout: 5))
        for _ in 0..<5 where !enable.isHittable { app.swipeUp() }
        enable.tap()
        let springboard = XCUIApplication(bundleIdentifier: "com.apple.springboard")
        if springboard.alerts.buttons["Open"].waitForExistence(timeout: 3) { springboard.alerts.buttons["Open"].tap() }
        confirmStikDebugRequest(app: app)
        XCTAssertTrue(app.staticTexts["Native JIT verified"].waitForExistence(timeout: 100))
        let probe = app.buttons["wine-startup-probe"]
        for _ in 0..<6 where !probe.isHittable { app.swipeUp() }
        XCTAssertTrue(probe.isHittable)
        probe.tap()
        XCTAssertTrue(app.staticTexts["PE startup, TLS, DLL lifecycle, Wine heap and file tests passed; full Wine initialization unavailable"].waitForExistence(timeout: 30))
        capture("physical-wine-startup-result", app: app)
        #endif
    }

    func testPhysicalVulkanGPU() throws {
        #if targetEnvironment(simulator)
        throw XCTSkip("The pinned MoltenVK distribution is for the physical device.")
        #else
        continueAfterFailure = false
        let app = XCUIApplication();app.launch()
        app.buttons["tab-system"].tap()
        let probe = app.buttons["vulkan-gpu-probe"]
        XCTAssertTrue(probe.waitForExistence(timeout: 10))
        for _ in 0..<12 where !probe.isHittable { app.swipeUp() }
        XCTAssertTrue(probe.isHittable);probe.tap()
        let passed = app.staticTexts["Vulkan GPU clear/readback passed; Direct3D remains unavailable"]
        XCTAssertTrue(passed.waitForExistence(timeout: 30))
        for _ in 0..<3 where !app.images["vulkan-gpu-preview"].isHittable { app.swipeUp() }
        XCTAssertTrue(app.images["vulkan-gpu-preview"].exists)
        capture("physical-vulkan-gpu-result", app: app)
        #endif
    }

    func testPhysicalWineConsoleDiagnostic() throws {
        #if targetEnvironment(simulator)
        throw XCTSkip("Wine server/FEX execution requires the physical iPhone.")
        #else
        continueAfterFailure = false
        let app = XCUIApplication()
        app.launch()
        app.buttons["tab-system"].tap()
        let enable = app.buttons["enable-jit"]
        XCTAssertTrue(enable.waitForExistence(timeout: 5))
        for _ in 0..<5 where !enable.isHittable { app.swipeUp() }
        enable.tap()
        let springboard = XCUIApplication(bundleIdentifier: "com.apple.springboard")
        if springboard.alerts.buttons["Open"].waitForExistence(timeout: 3) { springboard.alerts.buttons["Open"].tap() }
        confirmStikDebugRequest(app: app)
        XCTAssertTrue(app.staticTexts["Native JIT verified"].waitForExistence(timeout: 100))
        let probe = app.buttons["wine-console-probe"]
        for _ in 0..<6 where !probe.isHittable { app.swipeUp() }
        XCTAssertTrue(probe.isHittable)
        probe.tap()
        XCTAssertTrue(app.staticTexts["Wine loader initialized, Win32 console exited 42; general Windows runtime unavailable"].waitForExistence(timeout: 60))
        capture("physical-wine-console-result", app: app)
        let direct3d = app.buttons["direct3d-startup-probe"]
        for _ in 0..<8 where !direct3d.isHittable { app.swipeUp() }
        XCTAssertTrue(direct3d.isHittable);direct3d.tap()
        let held = app.staticTexts["DXVK startup reached the Windows Vulkan driver; driver bridge is unavailable"]
        XCTAssertTrue(held.waitForExistence(timeout: 60))
        for _ in 0..<6 where !held.isHittable { app.swipeUp() }
        XCTAssertTrue(held.isHittable)
        capture("physical-direct3d-startup-boundary", app: app)
        #endif
    }

    func testPhysicalWineGraphicsDiagnostic() throws {
        #if targetEnvironment(simulator)
        throw XCTSkip("Wine/FEX bitmap execution requires the physical iPhone.")
        #else
        continueAfterFailure = false
        let app = XCUIApplication()
        app.launch()
        app.buttons["tab-system"].tap()
        let enable = app.buttons["enable-jit"]
        XCTAssertTrue(enable.waitForExistence(timeout: 5))
        for _ in 0..<5 where !enable.isHittable { app.swipeUp() }
        enable.tap()
        let springboard = XCUIApplication(bundleIdentifier: "com.apple.springboard")
        if springboard.alerts.buttons["Open"].waitForExistence(timeout: 3) { springboard.alerts.buttons["Open"].tap() }
        confirmStikDebugRequest(app: app)
        XCTAssertTrue(app.staticTexts["Native JIT verified"].waitForExistence(timeout: 100))
        let probe = app.buttons["wine-graphics-probe"]
        for _ in 0..<8 where !probe.isHittable { app.swipeUp() }
        XCTAssertTrue(probe.isHittable)
        probe.tap()
        XCTAssertTrue(app.staticTexts["Wine software bitmap rendered; windows and Steam remain unavailable"].waitForExistence(timeout: 60))
        let preview = app.images["wine-bitmap-preview"]
        XCTAssertTrue(preview.exists)
        for _ in 0..<3 where !preview.isHittable { app.swipeUp() }
        app.swipeUp()
        capture("physical-wine-software-bitmap", app: app)
        #endif
    }

    func testPhysicalWineWindowDiagnostic() throws {
        #if targetEnvironment(simulator)
        throw XCTSkip("Wine/FEX window execution requires the physical iPhone.")
        #else
        continueAfterFailure = false
        let app = XCUIApplication()
        app.launch()
        app.buttons["tab-system"].tap()
        let enable = app.buttons["enable-jit"]
        XCTAssertTrue(enable.waitForExistence(timeout: 5))
        for _ in 0..<5 where !enable.isHittable { app.swipeUp() }
        enable.tap()
        let springboard = XCUIApplication(bundleIdentifier: "com.apple.springboard")
        if springboard.alerts.buttons["Open"].waitForExistence(timeout: 3) { springboard.alerts.buttons["Open"].tap() }
        confirmStikDebugRequest(app: app)
        XCTAssertTrue(app.staticTexts["Native JIT verified"].waitForExistence(timeout: 100))
        let probe = app.buttons["wine-window-probe"]
        for _ in 0..<10 where !probe.isHittable { app.swipeUp() }
        XCTAssertTrue(probe.isHittable)
        probe.tap()
        XCTAssertTrue(app.staticTexts["Wine window, messages and software display passed; Steam remains unavailable"].waitForExistence(timeout: 90))
        XCTAssertTrue(app.images["wine-window-preview"].exists)
        XCTAssertTrue(app.staticTexts.matching(NSPredicate(format: "label MATCHES %@", "Live window frames: [1-9][0-9]*")).firstMatch.exists)
        app.swipeUp()
        capture("physical-wine-window-display", app: app)
        #endif
    }

    func testPhysicalInteractiveGUIAndMetal() throws {
        #if targetEnvironment(simulator)
        throw XCTSkip("Wine/FEX interactive GPU execution requires the physical iPhone.")
        #else
        continueAfterFailure = false
        let app = XCUIApplication(); app.launch()
        prepareInteractiveJIT(app)
        try completeInteractiveScene(app)
        capture("physical-interactive-windows-Metal", app: app)
        #endif
    }

    func testPhysicalInteractiveCancelAndRestart() throws {
        #if targetEnvironment(simulator)
        throw XCTSkip("Wine/FEX interactive GPU execution requires the physical iPhone.")
        #else
        continueAfterFailure = false
        let app = XCUIApplication(); app.launch()
        prepareInteractiveJIT(app)
        let probe = app.buttons["interactive-gpu-probe"]
        for _ in 0..<10 where !probe.isHittable { app.swipeUp() }
        XCTAssertTrue(probe.isHittable); probe.tap()
        let frames = app.staticTexts.matching(NSPredicate(format: "label MATCHES %@", "Metal presented frames: [1-9][0-9]*")).firstMatch
        XCTAssertTrue(frames.waitForExistence(timeout: 90))
        app.buttons["interactive-keyboard"].tap()
        app.buttons["Close"].tap()
        let ready = XCTNSPredicateExpectation(predicate: NSPredicate { _, _ in probe.exists && probe.isEnabled }, object: nil)
        XCTAssertEqual(XCTWaiter.wait(for: [ready], timeout: 20), .completed)
        try completeInteractiveScene(app)
        capture("physical-interactive-cancel-restart", app: app)
        #endif
    }

    private func prepareInteractiveJIT(_ app: XCUIApplication) {
        app.buttons["tab-system"].tap()
        let enable = app.buttons["enable-jit"]
        XCTAssertTrue(enable.waitForExistence(timeout: 5))
        for _ in 0..<5 where !enable.isHittable { app.swipeUp() }
        enable.tap()
        let springboard = XCUIApplication(bundleIdentifier: "com.apple.springboard")
        if springboard.alerts.buttons["Open"].waitForExistence(timeout: 3) { springboard.alerts.buttons["Open"].tap() }
        confirmStikDebugRequest(app: app)
        XCTAssertTrue(app.staticTexts["Native JIT verified"].waitForExistence(timeout: 100))
    }

    private func completeInteractiveScene(_ app: XCUIApplication) throws {
        let probe = app.buttons["interactive-gpu-probe"]
        for _ in 0..<10 where !probe.isHittable { app.swipeUp() }
        XCTAssertTrue(probe.isHittable); probe.tap()
        let frames = app.staticTexts.matching(NSPredicate(format: "label MATCHES %@", "Metal presented frames: [1-9][0-9]*")).firstMatch
        XCTAssertTrue(frames.waitForExistence(timeout: 90))
        let surface = app.descendants(matching: .any).matching(identifier: "interactive-metal-surface").firstMatch
        XCTAssertTrue(surface.isHittable)
        surface.coordinate(withNormalizedOffset: CGVector(dx: 0.3, dy: 0.49)).tap()
        app.buttons["interactive-keyboard"].tap()
        XCTAssertTrue(app.keyboards.firstMatch.waitForExistence(timeout: 5))
        app.typeText("A\n")
        XCTAssertTrue(app.staticTexts["Windows child GUI, input and Metal GDI passed; Direct3D and Steam remain unavailable"].waitForExistence(timeout: 30))
        let settled = XCTNSPredicateExpectation(predicate: NSPredicate { _, _ in
            !app.keyboards.firstMatch.exists && app.staticTexts["interactive-direct3d-status"].isHittable
        }, object: nil)
        XCTAssertEqual(XCTWaiter.wait(for: [settled], timeout: 5), .completed)
    }

    private func confirmStikDebugRequest(app: XCUIApplication) {
        let stik = XCUIApplication(bundleIdentifier: "com.stik.stikdebug")
        let allow = stik.buttons["Enable and Run Script"]
        // This is the explicit confirmation for the request just sent by
        // WinCarry, not a general permission-dialog dismissal.
        if allow.waitForExistence(timeout: 10) {
            allow.tap()
            // Keep the helper foregrounded while its attach task starts. An
            // immediate activate() can suspend it before it acquires the PID.
            let returned = XCTNSPredicateExpectation(predicate: NSPredicate { _, _ in
                stik.state != .runningForeground
            }, object: nil)
            _ = XCTWaiter.wait(for: [returned], timeout: 20)
        }
        app.activate()
    }

    func testMoveUpdatesPersistedShortcut() throws {
        #if !targetEnvironment(simulator)
        throw XCTSkip("The file-move test uses the simulator-only fixture.")
        #else
        continueAfterFailure = false
        let app = XCUIApplication()
        app.launch()
        app.buttons["tab-files"].tap()
        app.buttons["drive-item-Games"].tap()
        let destination = "Move-Test-" + String(UUID().uuidString.prefix(8))
        app.buttons["windows-file-actions"].tap()
        app.buttons["New folder"].tap()
        app.alerts["New folder"].textFields.firstMatch.typeText(destination)
        app.alerts["New folder"].buttons["Create"].tap()
        XCTAssertTrue(app.buttons["drive-item-\(destination)"].waitForExistence(timeout: 3))
        app.buttons["Parent folder"].tap()
        app.buttons["drive-item-Inbox"].tap()
        guard app.buttons["drive-item-WinCarry-Test"].exists else { throw XCTSkip("Seed the inbox fixture before running the move test.") }
        app.buttons["Actions for WinCarry-Test"].tap()
        app.buttons["Move to folder…"].tap()
        app.buttons["Games"].tap()
        app.buttons[destination].tap()
        app.buttons["Move here"].tap()
        app.buttons["tab-library"].tap()
        let path = "C:\\Games\\\(destination)\\WinCarry-Test\\example.exe"
        XCTAssertTrue(app.staticTexts[path].firstMatch.waitForExistence(timeout: 5))
        capture("07-relocated-shortcut", app: app)
        app.terminate()
        app.launch()
        XCTAssertTrue(app.staticTexts[path].firstMatch.waitForExistence(timeout: 5))
        #endif
    }
}
