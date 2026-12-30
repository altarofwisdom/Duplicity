// Two facing profiles with a loudspeaker for an eye, in four colour schemes.
// Usage: swift draw_eyes.swift <output folder>
import AppKit

func rgb(_ hex: Int) -> CGColor {
    CGColor(srgbRed: CGFloat((hex >> 16) & 255) / 255, green: CGFloat((hex >> 8) & 255) / 255, blue: CGFloat(hex & 255) / 255, alpha: 1)
}

/// Stripe colours of one face (outer edge first) and of its eye.
struct Face { let first: Int, second: Int }
struct Scheme { let name: String, title: String, top: Int, bottom: Int, left: Face, right: Face }

let schemes = [
    Scheme(name: "1", title: "Nuit : corail et turquoise", top: 0x232A4D, bottom: 0x0E1124,
           left: Face(first: 0xFF6B4A, second: 0xFFF4E6), right: Face(first: 0x17D4BE, second: 0xFFF4E6)),
    Scheme(name: "2", title: "Fond orange, noir et blanc", top: 0xFFB43A, bottom: 0xF0532B,
           left: Face(first: 0xFFFBF2, second: 0x15131A), right: Face(first: 0x15131A, second: 0xFFFBF2)),
    Scheme(name: "3", title: "Fond turquoise, noir et blanc", top: 0x3FE0C5, bottom: 0x0E8F86,
           left: Face(first: 0xFFFBF2, second: 0x101820), right: Face(first: 0x101820, second: 0xFFFBF2)),
    Scheme(name: "4", title: "Violet : jaune et rose", top: 0x6D3BD1, bottom: 0x35146E,
           left: Face(first: 0xFFD23F, second: 0x24104A), right: Face(first: 0xFF4F9A, second: 0x24104A)),
]

/// Left face looking right, in a 1024 × 1024 square (y downwards).
func profile() -> CGPath {
    let p = CGMutablePath()
    func c(_ x1: CGFloat, _ y1: CGFloat, _ x2: CGFloat, _ y2: CGFloat, _ x: CGFloat, _ y: CGFloat) {
        p.addCurve(to: CGPoint(x: x, y: y), control1: CGPoint(x: x1, y: y1), control2: CGPoint(x: x2, y: y2))
    }
    p.move(to: CGPoint(x: -700, y: 196))
    c(80, 150, 210, 140, 300, 168)
    c(390, 196, 432, 268, 432, 352)
    c(432, 380, 416, 392, 420, 412)
    c(428, 444, 466, 486, 492, 522)
    c(506, 542, 498, 560, 468, 560)
    c(450, 560, 438, 562, 438, 576)
    c(440, 590, 470, 592, 466, 610)
    c(463, 622, 438, 620, 434, 631)
    c(438, 640, 462, 640, 459, 658)
    c(456, 676, 426, 668, 424, 688)
    c(424, 704, 452, 708, 450, 736)
    c(446, 778, 408, 792, 356, 782)
    c(318, 776, 300, 794, 300, 832)
    c(300, 880, 318, 920, 340, 1090)
    p.addLine(to: CGPoint(x: -700, y: 1600))
    p.closeSubpath()
    return p
}

func disc(_ g: CGContext, _ c: CGPoint, _ r: CGFloat, _ colour: CGColor) {
    g.setFillColor(colour)
    g.fillEllipse(in: CGRect(x: c.x - r, y: c.y - r, width: 2 * r, height: 2 * r))
}

/// Radial shading inside a circle, from the colour at `focus` to the colour at the rim.
func shaded(_ g: CGContext, _ c: CGPoint, _ r: CGFloat, _ inner: Int, _ outer: Int, focus: CGPoint) {
    g.saveGState()
    g.addEllipse(in: CGRect(x: c.x - r, y: c.y - r, width: 2 * r, height: 2 * r))
    g.clip()
    let gradient = CGGradient(colorsSpace: nil, colors: [rgb(inner), rgb(outer)] as CFArray, locations: [0, 1])!
    g.drawRadialGradient(gradient, startCenter: focus, startRadius: 0, endCenter: c, endRadius: r, options: [.drawsAfterEndLocation])
    g.restoreGState()
}

func mix(_ a: Int, _ b: Int, _ t: Double) -> Int {
    func channel(_ shift: Int) -> Int {
        let x = Double((a >> shift) & 255), y = Double((b >> shift) & 255)
        return Int((x + (y - x) * t).rounded()) << shift
    }
    return channel(16) | channel(8) | channel(0)
}

/// Square loudspeaker seen from the front, in the colour of its face.
func speaker(_ g: CGContext, _ c: CGPoint, _ half: CGFloat, _ colour: Int, screws: Bool) {
    let light = ((colour >> 16) & 255) + ((colour >> 8) & 255) + (colour & 255) > 200
    let line = light ? 0x15131A : 0xFFFBF2
    let plate = CGPath(roundedRect: CGRect(x: c.x - half, y: c.y - half, width: 2 * half, height: 2 * half),
                       cornerWidth: half * 0.13, cornerHeight: half * 0.13, transform: nil)
    g.addPath(plate)
    g.setFillColor(rgb(colour))
    g.fillPath()
    g.addPath(plate)
    g.setStrokeColor(rgb(line))
    g.setLineWidth(half * 0.09)
    g.strokePath()
    disc(g, c, half * 0.84, rgb(mix(colour, 0x000000, 0.72)))       // rubber surround
    disc(g, c, half * 0.77, rgb(mix(colour, 0x000000, light ? 0.35 : 0.0)))
    disc(g, c, half * 0.68, rgb(mix(colour, 0x000000, 0.72)))
    shaded(g, c, half * 0.63, mix(colour, 0x000000, 0.65), mix(colour, 0xFFFFFF, light ? 0.1 : 0.45), focus: c)   // cone
    g.setStrokeColor(rgb(mix(colour, 0x000000, 0.55)))
    g.setLineWidth(half * 0.025)
    g.strokeEllipse(in: CGRect(x: c.x - half * 0.47, y: c.y - half * 0.47, width: half * 0.94, height: half * 0.94))
    shaded(g, c, half * 0.27, mix(colour, 0xFFFFFF, 0.65), mix(colour, 0x000000, light ? 0.35 : 0.1),
           focus: CGPoint(x: c.x - half * 0.07, y: c.y - half * 0.09))                                           // dome
    for dx in [-1.0, 1.0] {
        for dy in [-1.0, 1.0] {
            let at = CGPoint(x: c.x + dx * half * 0.76, y: c.y + dy * half * 0.76)
            disc(g, at, half * (screws ? 0.105 : 0.12), rgb(line))
            guard screws else { continue }
            g.setStrokeColor(rgb(colour))
            g.setLineWidth(half * 0.035)
            g.move(to: CGPoint(x: at.x - half * 0.07, y: at.y - half * 0.07))
            g.addLine(to: CGPoint(x: at.x + half * 0.07, y: at.y + half * 0.07))
            g.strokePath()
        }
    }
}

/// `step` is the stripe width: wider, hence fewer stripes, for small icons.
func icon(_ g: CGContext, _ scheme: Scheme, step: CGFloat, eye: CGFloat, screws: Bool) {
    let shape = CGPath(roundedRect: CGRect(x: 100, y: 100, width: 824, height: 824), cornerWidth: 186, cornerHeight: 186, transform: nil)
    g.addPath(shape)
    g.clip()
    let gradient = CGGradient(colorsSpace: nil, colors: [rgb(scheme.top), rgb(scheme.bottom)] as CFArray, locations: [0, 1])!
    g.drawLinearGradient(gradient, start: CGPoint(x: 512, y: 100), end: CGPoint(x: 512, y: 924), options: [])
    var flip = CGAffineTransform(a: -1, b: 0, c: 0, d: 1, tx: 1024, ty: 0)
    for (path, face) in [(profile(), scheme.left), (profile().copy(using: &flip)!, scheme.right)] {
        g.saveGState()
        g.addPath(path)
        g.clip()
        g.setFillColor(rgb(face.second))
        g.fill(CGRect(x: -100, y: -100, width: 1224, height: 1224))
        for k in stride(from: Int(420 / step) + 1, through: 1, by: -1) {
            g.addPath(path)
            g.setStrokeColor(rgb(k % 2 == 1 ? face.first : face.second))
            g.setLineWidth(CGFloat(k) * step * 2)
            g.setLineJoin(.round)
            g.strokePath()
        }
        g.restoreGState()
    }
    speaker(g, CGPoint(x: 280, y: 398), eye, scheme.left.first, screws: screws)
    speaker(g, CGPoint(x: 744, y: 398), eye, scheme.right.first, screws: screws)
}

func context(_ w: Int, _ h: Int) -> CGContext {
    let g = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: 0,
                      space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    g.interpolationQuality = .high
    return g
}

/// Drawn four times larger and reduced, to avoid jagged edges. Small sizes get simpler artwork.
func render(_ size: Int, _ scheme: Scheme) -> CGImage {
    let big = size * 4
    let g = context(big, big)
    g.translateBy(x: 0, y: CGFloat(big))
    g.scaleBy(x: CGFloat(big) / 1024, y: -CGFloat(big) / 1024)
    if size >= 256 { icon(g, scheme, step: 56, eye: 112, screws: true) }
    else if size >= 100 { icon(g, scheme, step: 76, eye: 124, screws: true) }
    else { icon(g, scheme, step: 130, eye: 138, screws: false) }
    let small = context(size, size)
    small.draw(g.makeImage()!, in: CGRect(x: 0, y: 0, width: size, height: size))
    return small.makeImage()!
}

func save(_ image: CGImage, _ path: String) {
    try! NSBitmapImageRep(cgImage: image).representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: path))
}

let out = CommandLine.arguments[1]
for scheme in schemes { save(render(1024, scheme), "\(out)/eyes-\(scheme.name).png") }

let width = 1640, height = 760
let board = context(width, height)
board.setFillColor(rgb(0x2A2D34))
board.fill(CGRect(x: 0, y: 0, width: width, height: height))
board.setFillColor(rgb(0xE9E9EE))                       // a light Dock under the second row
board.fill(CGRect(x: 0, y: 70, width: width, height: 110))
NSGraphicsContext.current = NSGraphicsContext(cgContext: board, flipped: false)
for (i, scheme) in schemes.enumerated() {
    let x = CGFloat(i) * 410
    board.draw(render(400, scheme), in: CGRect(x: x + 5, y: 340, width: 400, height: 400))
    for (row, y) in [(0, CGFloat(205)), (1, CGFloat(79))] {
        var sx = x + 65
        for size in [128, 64, 32] {
            if row == 0 || size < 100 { board.draw(render(size, scheme), in: CGRect(x: sx, y: y, width: CGFloat(size), height: CGFloat(size))) }
            else { board.draw(render(96, scheme), in: CGRect(x: sx + 16, y: y + 8, width: 96, height: 96)) }
            sx += CGFloat(size) + 28
        }
    }
    let label = "\(scheme.name) — \(scheme.title)" as NSString
    let style: [NSAttributedString.Key: Any] = [.font: NSFont.systemFont(ofSize: 21, weight: .semibold), .foregroundColor: NSColor.white]
    label.draw(at: CGPoint(x: x + 205 - label.size(withAttributes: style).width / 2, y: 24), withAttributes: style)
}
save(board.makeImage()!, "\(out)/eyes.png")

// The chosen icon (scheme 1), one artwork per size, for `iconutil` and for Windows.
if CommandLine.arguments.count > 2 {
    let resources = CommandLine.arguments[2]
    let iconset = resources + "/Duplicity.iconset"
    try! FileManager.default.createDirectory(atPath: iconset, withIntermediateDirectories: true)
    for points in [16, 32, 128, 256, 512] {
        save(render(points, schemes[0]), "\(iconset)/icon_\(points)x\(points).png")
        save(render(points * 2, schemes[0]), "\(iconset)/icon_\(points)x\(points)@2x.png")
    }
    save(render(1024, schemes[0]), resources + "/icon-1024.png")
    save(render(128, schemes[0]), resources + "/icon-128.png")
}
