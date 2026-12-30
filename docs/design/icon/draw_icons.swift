// Draws the three icon proposals. Usage: swift draw_icons.swift <output folder>
import AppKit

func rgb(_ hex: Int) -> CGColor {
    CGColor(srgbRed: CGFloat((hex >> 16) & 255) / 255, green: CGFloat((hex >> 8) & 255) / 255, blue: CGFloat(hex & 255) / 255, alpha: 1)
}
let white = rgb(0xF7F5F0), black = rgb(0x0E0F12)

/// Profile of the left face, looking right, in a 1024 × 1024 square (y downwards).
func profile() -> CGPath {
    let p = CGMutablePath()
    func c(_ x1: CGFloat, _ y1: CGFloat, _ x2: CGFloat, _ y2: CGFloat, _ x: CGFloat, _ y: CGFloat) {
        p.addCurve(to: CGPoint(x: x, y: y), control1: CGPoint(x: x1, y: y1), control2: CGPoint(x: x2, y: y2))
    }
    p.move(to: CGPoint(x: -700, y: 196))
    c(80, 150, 210, 140, 300, 168)
    c(390, 196, 432, 268, 432, 352)     // forehead
    c(432, 380, 416, 392, 420, 412)     // brow and root of the nose
    c(428, 444, 466, 486, 492, 522)     // bridge
    c(506, 542, 498, 560, 468, 560)     // tip
    c(450, 560, 438, 562, 438, 576)
    c(440, 590, 470, 592, 466, 610)     // upper lip
    c(463, 622, 438, 620, 434, 631)     // mouth
    c(438, 640, 462, 640, 459, 658)     // lower lip
    c(456, 676, 426, 668, 424, 688)
    c(424, 704, 452, 708, 450, 736)     // chin
    c(446, 778, 408, 792, 356, 782)
    c(318, 776, 300, 794, 300, 832)     // jaw and neck
    c(300, 880, 318, 920, 340, 1090)
    p.addLine(to: CGPoint(x: -700, y: 1600))
    p.closeSubpath()
    return p
}

func mirrored(_ path: CGPath) -> CGPath {
    var t = CGAffineTransform(a: -1, b: 0, c: 0, d: 1, tx: 1024, ty: 0)
    return path.copy(using: &t)!
}

/// macOS icon shape: 824 square inside the 1024 canvas.
func tile(_ g: CGContext, _ top: Int, _ bottom: Int) {
    let shape = CGPath(roundedRect: CGRect(x: 100, y: 100, width: 824, height: 824), cornerWidth: 186, cornerHeight: 186, transform: nil)
    g.addPath(shape)
    g.clip()
    let gradient = CGGradient(colorsSpace: nil, colors: [rgb(top), rgb(bottom)] as CFArray, locations: [0, 1])!
    g.drawLinearGradient(gradient, start: CGPoint(x: 512, y: 100), end: CGPoint(x: 512, y: 924), options: [])
}

/// The faces fill the tile: the profile is scaled about the centre so the heads feel large.
func inTile(_ g: CGContext, _ draw: () -> Void) {
    g.saveGState()
    g.translateBy(x: 512, y: 512)
    g.scaleBy(x: 0.94, y: 0.94)
    g.translateBy(x: -512, y: -512)
    draw()
    g.restoreGState()
}

func clipped(_ g: CGContext, _ path: CGPath, _ draw: () -> Void) {
    g.saveGState()
    g.addPath(path)
    g.clip()
    draw()
    g.restoreGState()
}

// A: straight horizontal grooves, black and white swapped from one face to the other.
func straight(_ g: CGContext) {
    tile(g, 0x6AD9C0, 0x1F8C76)
    inTile(g) {
        let band: CGFloat = 46
        for (path, first, second) in [(profile(), white, black), (mirrored(profile()), black, white)] {
            clipped(g, path) {
                var y: CGFloat = 40, i = 0
                while y < 1000 {
                    g.setFillColor(i % 2 == 0 ? first : second)
                    g.fill(CGRect(x: -100, y: y, width: 1224, height: band + 0.5))
                    y += band
                    i += 1
                }
            }
        }
    }
}

// B: grooves that follow the profile, like an engraving.
func contour(_ g: CGContext) {
    tile(g, 0x8B8F99, 0x50545D)
    inTile(g) {
        let step: CGFloat = 37
        for (path, odd, even) in [(profile(), white, black), (mirrored(profile()), black, white)] {
            clipped(g, path) {
                g.setFillColor(even)
                g.fill(CGRect(x: -100, y: -100, width: 1224, height: 1224))
                for k in stride(from: 11, through: 1, by: -1) {
                    g.addPath(path)
                    g.setStrokeColor(k % 2 == 1 ? odd : even)
                    g.setLineWidth(CGFloat(k) * step * 2)
                    g.setLineJoin(.round)
                    g.strokePath()
                }
            }
        }
    }
}

// C: wave-shaped grooves, a reminder of sound; the second face is half a period away.
func waves(_ g: CGContext) {
    tile(g, 0xFFB65C, 0xE4572E)
    inTile(g) {
        let band: CGFloat = 52
        for (path, first, second, phase) in [(profile(), white, black, CGFloat(0)), (mirrored(profile()), black, white, CGFloat.pi)] {
            clipped(g, path) {
                for i in -2 ... 22 {
                    let wave = CGMutablePath()
                    func edge(_ x: CGFloat, _ k: Int) -> CGFloat { CGFloat(k) * band + 22 * sin(x / 52 + phase) }
                    wave.move(to: CGPoint(x: -100, y: edge(-100, i)))
                    for x in stride(from: CGFloat(-100), through: 1124, by: 4) { wave.addLine(to: CGPoint(x: x, y: edge(x, i))) }
                    for x in stride(from: CGFloat(1124), through: -100, by: -4) { wave.addLine(to: CGPoint(x: x, y: edge(x, i + 1) + 0.6)) }
                    wave.closeSubpath()
                    g.addPath(wave)
                    g.setFillColor(i % 2 == 0 ? first : second)
                    g.fillPath()
                }
            }
        }
    }
}

/// Loudspeaker seen from the front: frame with four screws, surround, cone, dust cap.
func speaker(_ g: CGContext, _ centre: CGPoint, _ radius: CGFloat) {
    func disc(_ r: CGFloat, _ colour: CGColor) {
        g.setFillColor(colour)
        g.fillEllipse(in: CGRect(x: centre.x - r, y: centre.y - r, width: 2 * r, height: 2 * r))
    }
    // Square front plate with a screw in each corner.
    let half = radius * 1.04
    let plate = CGPath(roundedRect: CGRect(x: centre.x - half, y: centre.y - half, width: 2 * half, height: 2 * half),
                       cornerWidth: radius * 0.26, cornerHeight: radius * 0.26, transform: nil)
    g.addPath(plate)
    g.setFillColor(black)
    g.fillPath()
    g.addPath(plate)
    g.setStrokeColor(white)
    g.setLineWidth(radius * 0.075)
    g.strokePath()
    for dx in [-1.0, 1.0] {
        for dy in [-1.0, 1.0] {
            let r = radius * 0.095
            g.setFillColor(white)
            g.fillEllipse(in: CGRect(x: centre.x + dx * half * 0.76 - r, y: centre.y + dy * half * 0.76 - r, width: 2 * r, height: 2 * r))
        }
    }
    disc(radius * 0.88, white)
    disc(radius * 0.76, black)
    g.saveGState()
    let cone = radius * 0.62
    g.addEllipse(in: CGRect(x: centre.x - cone, y: centre.y - cone, width: 2 * cone, height: 2 * cone))
    g.clip()
    let shade = CGGradient(colorsSpace: nil, colors: [rgb(0x15171B), rgb(0x6C717B)] as CFArray, locations: [0, 1])!
    g.drawRadialGradient(shade, startCenter: centre, startRadius: radius * 0.2, endCenter: centre, endRadius: cone, options: [.drawsBeforeStartLocation])
    g.restoreGState()
    disc(radius * 0.27, white)
}

func above(_ g: CGContext) {
    contour(g)
    speaker(g, CGPoint(x: 512, y: 226), 88)
}

func below(_ g: CGContext) {
    contour(g)
    speaker(g, CGPoint(x: 512, y: 818), 88)
}

func render(_ size: Int, _ draw: (CGContext) -> Void) -> CGImage {
    let g = CGContext(data: nil, width: size, height: size, bitsPerComponent: 8, bytesPerRow: 0,
                      space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    g.interpolationQuality = .high
    g.translateBy(x: 0, y: CGFloat(size))
    g.scaleBy(x: CGFloat(size) / 1024, y: -CGFloat(size) / 1024)
    draw(g)
    return g.makeImage()!
}

func save(_ image: CGImage, _ path: String) {
    try! NSBitmapImageRep(cgImage: image).representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: path))
}

let out = CommandLine.arguments[1]
let designs: [(String, String, (CGContext) -> Void)] = [("B1", "Haut-parleur au-dessus", above), ("B2", "Haut-parleur en dessous", below)]
for (name, _, draw) in designs { save(render(1024, draw), "\(out)/icon-\(name).png") }

let width = 1040, height = 760
let board = CGContext(data: nil, width: width, height: height, bitsPerComponent: 8, bytesPerRow: 0,
                      space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
board.setFillColor(rgb(0x2A2D34))
board.fill(CGRect(x: 0, y: 0, width: width, height: height))
board.interpolationQuality = .high
NSGraphicsContext.current = NSGraphicsContext(cgContext: board, flipped: false)
for (i, design) in designs.enumerated() {
    let x = CGFloat(i) * 520
    board.draw(render(1024, design.2), in: CGRect(x: x + 20, y: 230, width: 480, height: 480))
    var sx = x + 130
    for size in [128, 64, 32] {
        board.draw(render(size, design.2), in: CGRect(x: sx, y: 80, width: CGFloat(size), height: CGFloat(size)))
        sx += CGFloat(size) + 24
    }
    let label = "\(design.0) — \(design.1)" as NSString
    let style: [NSAttributedString.Key: Any] = [.font: NSFont.systemFont(ofSize: 24, weight: .semibold), .foregroundColor: NSColor.white]
    label.draw(at: CGPoint(x: x + 260 - label.size(withAttributes: style).width / 2, y: 24), withAttributes: style)
}
save(board.makeImage()!, "\(out)/speaker.png")
