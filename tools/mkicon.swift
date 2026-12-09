// Draws the app icon and writes mac/Resources/AppIcon.icns:
//   swift tools/mkicon.swift
// A blue rounded square with a fingerprint of white arcs around a keyhole.
import AppKit

func draw(size: Int) -> NSBitmapImageRep {
    let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: size, pixelsHigh: size, bitsPerSample: 8,
                               samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
                               colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
    NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)
    let context = NSGraphicsContext.current!.cgContext
    let unit = CGFloat(size) / 1024
    context.scaleBy(x: unit, y: unit)

    // the plate, on macOS's icon grid (824 of 1024)
    let plate = CGRect(x: 100, y: 100, width: 824, height: 824)
    let path = CGPath(roundedRect: plate, cornerWidth: 186, cornerHeight: 186, transform: nil)
    context.saveGState()
    context.setShadow(offset: CGSize(width: 0, height: -10), blur: 24, color: CGColor(gray: 0, alpha: 0.3))
    context.addPath(path)
    context.setFillColor(CGColor(red: 0.1, green: 0.35, blue: 0.9, alpha: 1))
    context.fillPath()
    context.restoreGState()
    context.saveGState()
    context.addPath(path)
    context.clip()
    let colors = [CGColor(red: 0.25, green: 0.62, blue: 1, alpha: 1), CGColor(red: 0.12, green: 0.25, blue: 0.78, alpha: 1)]
    let gradient = CGGradient(colorsSpace: CGColorSpaceCreateDeviceRGB(), colors: colors as CFArray, locations: [0, 1])!
    context.drawLinearGradient(gradient, start: CGPoint(x: 512, y: 924), end: CGPoint(x: 512, y: 100), options: [])
    context.restoreGState()

    // the fingerprint: arcs open at the bottom, each a little different
    let center = CGPoint(x: 512, y: 500)
    context.setStrokeColor(CGColor(gray: 1, alpha: 1))
    context.setLineWidth(38)
    context.setLineCap(.round)
    let arcs: [(radius: CGFloat, from: CGFloat, to: CGFloat)] = [
        (128, -35, 215), (200, -62, 150), (200, 172, 236), (272, -20, 118), (272, 140, 205),
    ]
    for arc in arcs {
        context.addArc(center: center, radius: arc.radius, startAngle: arc.from * .pi / 180,
                       endAngle: arc.to * .pi / 180, clockwise: false)
        context.strokePath()
    }
    // the keyhole
    context.setFillColor(CGColor(gray: 1, alpha: 1))
    context.fillEllipse(in: CGRect(x: center.x - 46, y: center.y - 30, width: 92, height: 92))
    context.move(to: CGPoint(x: center.x - 24, y: center.y + 10))
    context.addLine(to: CGPoint(x: center.x + 24, y: center.y + 10))
    context.addLine(to: CGPoint(x: center.x + 36, y: center.y - 96))
    context.addLine(to: CGPoint(x: center.x - 36, y: center.y - 96))
    context.fillPath()
    NSGraphicsContext.current = nil
    return rep
}

let root = URL(fileURLWithPath: CommandLine.arguments[0]).deletingLastPathComponent().deletingLastPathComponent()
let set = FileManager.default.temporaryDirectory.appendingPathComponent("AppIcon.iconset")
try? FileManager.default.removeItem(at: set)
try FileManager.default.createDirectory(at: set, withIntermediateDirectories: true)
for points in [16, 32, 128, 256, 512] {
    for scale in [1, 2] {
        let name = "icon_\(points)x\(points)\(scale == 2 ? "@2x" : "").png"
        try draw(size: points * scale).representation(using: .png, properties: [:])!
            .write(to: set.appendingPathComponent(name))
    }
}
let icns = root.appendingPathComponent("mac/Resources/AppIcon.icns")
let tool = Process()
tool.executableURL = URL(fileURLWithPath: "/usr/bin/iconutil")
tool.arguments = ["-c", "icns", set.path, "-o", icns.path]
try tool.run()
tool.waitUntilExit()
try FileManager.default.copyItem(at: set.appendingPathComponent("icon_256x256.png"),
                                 to: FileManager.default.temporaryDirectory.appendingPathComponent("touchunlock-icon-preview.png"))
print(icns.path)
