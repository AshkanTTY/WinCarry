import Foundation
import CoreGraphics
import ImageIO

precondition(CommandLine.arguments.count == 3, "Usage: phone.png host.rgba")
let sourceURL = URL(fileURLWithPath: CommandLine.arguments[1])
guard let source = CGImageSourceCreateWithURL(sourceURL as CFURL, nil),
      let image = CGImageSourceCreateImageAtIndex(source, 0, nil), image.width == 64, image.height == 64
else { fatalError("Invalid Vulkan capture") }
let reference = try Data(contentsOf: URL(fileURLWithPath: CommandLine.arguments[2]))
precondition(reference.count == 64 * 64 * 4)
var rgba = [UInt8](repeating: 0, count: reference.count)
rgba.withUnsafeMutableBytes { pixels in
    guard let context = CGContext(data: pixels.baseAddress, width: 64, height: 64, bitsPerComponent: 8, bytesPerRow: 256,
        space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue | CGBitmapInfo.byteOrder32Big.rawValue)
    else { fatalError("Cannot decode Vulkan capture") }
    context.draw(image, in: CGRect(x: 0, y: 0, width: 64, height: 64))
}
for index in rgba.indices {
    precondition(rgba[index] == reference[index], "Physical/host pixel mismatch")
    precondition(rgba[index] == ([255, 0, 255, 255] as [UInt8])[index % 4], "Unexpected clear color")
}
print("All 4,096 physical iPhone Vulkan pixels match the independently verified host GPU readback")
