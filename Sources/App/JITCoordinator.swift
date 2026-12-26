import Foundation
import Observation
import UIKit
import WinCarryCore
import WinCarryNative

@MainActor @Observable
final class JITCoordinator {
    private(set) var busy = false
    private(set) var verified = false
    private(set) var status = "Not verified"
    var developmentSigned: Bool { wc_development_signed() != 0 }
    var txmDescription: String {
        switch wc_txm_state() { case 0: "Absent"; case 1: "Present"; case 2: "Simulator"; default: "Unknown" }
    }

    func enable() async throws {
        guard !busy else { throw JITError.message("A JIT request is already running.") }
        busy = true; defer { busy = false }
        verified = false
        do {
            #if targetEnvironment(simulator)
            throw JITError.message(String(cString: wc_jit_probe_description(-1)))
            #else
            guard developmentSigned else { throw JITError.message(String(cString: wc_jit_probe_description(-2))) }
            let txm = wc_txm_state()
            guard txm == 0 || txm == 1 else { throw JITError.message(String(cString: wc_jit_probe_description(-4))) }
            if wc_jit_pool_ready() != 0 {
                verified = true; status = "Native JIT verified"; return
            }
            if txm == 0 && wc_jit_probe() == 42 {
                let result = wc_prepare_jit_pool()
                guard result == 42 else { throw JITError.message(String(cString: wc_jit_probe_description(result))) }
                verified = true; status = "Native JIT verified"; return
            }
            if txm == 1 && wc_debugger_attached() != 0 {
                throw JITError.message("A debugger is already attached. Detach it before asking StikDebug to attach the universal script.")
            }
            guard let bundleID = Bundle.main.bundleIdentifier else { throw JITError.message("The app's bundle identifier is unavailable.") }
            let url = try StikDebugRequest.makeURL(bundleIdentifier: bundleID, processID: getpid(), txmPresent: txm == 1)
            guard UIApplication.shared.canOpenURL(url) else { throw JITError.message("Install StikDebug, enable Developer Mode, and connect LocalDevVPN before requesting JIT.") }
            status = "Waiting for StikDebug…"
            let opened = await UIApplication.shared.open(url)
            guard opened else { throw JITError.message("iOS could not open the StikDebug request.") }
            let deadline = ContinuousClock.now.advanced(by: .seconds(90))
            while ContinuousClock.now < deadline {
                try Task.checkCancellation()
                if UIApplication.shared.applicationState == .active,
                   (wc_signing_flags() & 0x10000000) != 0 {
                    if txm == 1 && wc_debugger_attached() == 0 {
                        try await Task.sleep(for: .milliseconds(250)); continue
                    }
                    let result = wc_prepare_jit_pool()
                    guard result == 42 else { throw JITError.message(String(cString: wc_jit_probe_description(result))) }
                    verified = true; status = "Native JIT verified"; return
                }
                try await Task.sleep(for: .milliseconds(250))
            }
            throw JITError.message("StikDebug did not enable JIT within 90 seconds. Check pairing, LocalDevVPN, and development signing, then try again.")
            #endif
        } catch { status = error.localizedDescription; throw error }
    }
}

private enum JITError: LocalizedError {
    case message(String)
    var errorDescription: String? { if case .message(let text) = self { text } else { nil } }
}
