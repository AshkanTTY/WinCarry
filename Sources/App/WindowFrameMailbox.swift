import Foundation

// The C display callback copies pixels immediately. UIKit/CoreGraphics work
// remains on the main actor; no guest pointer escapes the synchronous callback.
final class WindowFrameMailbox: @unchecked Sendable {
    private let lock = NSLock()
    private var latest: (Data, Int, Int)?
    private var completed = false
    func publish(_ pixels: UnsafePointer<UInt8>, width: UInt32, height: UInt32) {
        guard width > 0, height > 0, width <= 1024, height <= 1024 else { return }
        let data = Data(bytes: pixels, count: Int(width) * Int(height) * 4)
        lock.lock(); latest = (data, Int(width), Int(height)); lock.unlock()
    }
    func complete() { lock.lock(); completed = true; lock.unlock() }
    func take() -> (Data, Int, Int, Bool)? {
        lock.lock(); defer { lock.unlock() }
        guard let value = latest else { return nil }
        latest = nil
        return (value.0, value.1, value.2, !completed)
    }
}

func receiveWindowFrame(_ pixels: UnsafePointer<UInt8>?, _ width: UInt32, _ height: UInt32, _ context: UnsafeMutableRawPointer?) {
    guard let pixels, let context else { return }
    Unmanaged<WindowFrameMailbox>.fromOpaque(context).takeUnretainedValue().publish(pixels, width: width, height: height)
}
