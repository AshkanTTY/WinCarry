// Decode the physical-device PNG using Apple's image libraries and compare
// every RGB pixel against the independently checked host PPM capture.
import Foundation
import CoreGraphics
import ImageIO

guard CommandLine.arguments.count == 3 else { fatalError("Usage: capture.png reference.ppm") }
let png = URL(fileURLWithPath: CommandLine.arguments[1])
guard let source = CGImageSourceCreateWithURL(png as CFURL, nil),
      let image = CGImageSourceCreateImageAtIndex(source, 0, nil), image.width == 320, image.height == 180
else { fatalError("Invalid capture size/image") }
let reference = try Data(contentsOf: URL(fileURLWithPath: CommandLine.arguments[2]))
let header = Data("P6\n320 180\n255\n".utf8)
precondition(reference.starts(with: header) && reference.count == header.count + 320 * 180 * 3)
var rgba = [UInt8](repeating: 0, count: 320 * 180 * 4)
rgba.withUnsafeMutableBytes { pixels in
    guard let context = CGContext(data: pixels.baseAddress, width: 320, height: 180, bitsPerComponent: 8, bytesPerRow: 320 * 4,
        space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue | CGBitmapInfo.byteOrder32Big.rawValue)
    else { fatalError("Could not decode capture") }
    context.draw(image, in: CGRect(x: 0, y: 0, width: 320, height: 180))
}
for i in 0..<(320 * 180) {
    for c in 0..<3 { precondition(rgba[i * 4 + c] == reference[header.count + i * 3 + c], "Pixel mismatch at \(i), channel \(c)") }
    precondition(rgba[i * 4 + 3] == 255)
}
print("All 57,600 physical iPhone pixels match the verified host capture")
