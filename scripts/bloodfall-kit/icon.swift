import AppKit

// Two related Dock marks, one for playing and one for the replay shortcut.
let output = CommandLine.arguments[1]
let player = CommandLine.arguments[2] == "play"
for n in [16, 32, 128, 256, 512] {
    for s in 1...2 {
        let w = n * s
        let image = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: w, pixelsHigh: w,
            bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
            colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
        let context = NSGraphicsContext(bitmapImageRep: image)!
        NSGraphicsContext.saveGraphicsState()
        NSGraphicsContext.current = context
        let c = context.cgContext
        let k = CGFloat(w) / 1024
        c.scaleBy(x: k, y: k)
        let ink = NSColor(srgbRed: 0.045, green: 0.045, blue: 0.065, alpha: 1)
        let red = NSColor(srgbRed: 1, green: 0.205, blue: 0.166, alpha: 1)
        let paper = NSColor(srgbRed: 1, green: 0.98, blue: 0.936, alpha: 1)
        let base = NSBezierPath(roundedRect: NSRect(x: 86, y: 86, width: 852, height: 852), xRadius: 192, yRadius: 192)
        c.saveGState()
        c.setShadow(offset: CGSize(width: 0, height: -12*k), blur: 20*k, color: NSColor(white: 0, alpha: 0.32).cgColor)
        ink.setFill()
        base.fill()
        c.restoreGState()
        NSColor(white: 1, alpha: 0.19).setStroke()
        base.lineWidth = 3
        base.stroke()
        red.setFill()
        c.fillEllipse(in: CGRect(x: 236, y: 236, width: 552, height: 552))
        func polygon(_ points: [(Int, Int)], _ color: NSColor) {
            color.setFill()
            c.beginPath()
            for (i,p) in points.enumerated() {
                let v = CGPoint(x: p.0, y: p.1)
                if i == 0 { c.move(to: v) } else { c.addLine(to: v) }
            }
            c.closePath()
            c.fillPath()
        }
        if player {
            polygon([(115,395),(906,719),(885,643),(120,313)],ink)
            polygon([(105,306),(920,721),(730,611),(432,441)],paper)
        } else {
            ink.setStroke()
            c.setLineWidth(32)
            c.addArc(center: CGPoint(x:512,y:512),radius:190,startAngle:1.75,endAngle:2.62,clockwise:true)
            c.strokePath()
            polygon([(292,562),(275,718),(439,617)],ink)
            polygon([(453,398),(453,630),(641,514)],paper)
        }
        NSGraphicsContext.restoreGraphicsState()
        let suffix = s == 2 ? "@2x" : ""
        let item = "icon_\(n)x\(n)\(suffix).png"
        try image.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath:output).appendingPathComponent(item))
    }
}
