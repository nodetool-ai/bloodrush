// Draw the seal at each native macOS icon resolution.
import AppKit

let output = URL(fileURLWithPath:CommandLine.arguments[1])
func rgb(_ n: Int, _ alpha: Double = 1) -> NSColor {
    NSColor(srgbRed:CGFloat(n >> 16)/255, green:CGFloat((n >> 8)&255)/255,
        blue:CGFloat(n&255)/255, alpha:alpha)
}

for size in [16,32,128,256,512] {
    for scale in [1,2] {
        let dim = scale*size
        let image = NSBitmapImageRep(bitmapDataPlanes:nil, pixelsWide:dim, pixelsHigh:dim,
            bitsPerSample:8, samplesPerPixel:4, hasAlpha:true, isPlanar:false,
            colorSpaceName:.deviceRGB, bytesPerRow:0, bitsPerPixel:0)!
        NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep:image)
        let ctx = NSGraphicsContext.current!.cgContext
        ctx.scaleBy(x:CGFloat(dim)/1024,y:CGFloat(dim)/1024)
        ctx.clear(CGRect(x:0,y:0,width:1024,height:1024))
        ctx.translateBy(x:512,y:512)
        let ink = rgb(0x090b1c), gold = rgb(0xffcc79), ivory = rgb(0xfff6d5)
        func box(_ r: Double) -> NSRect { NSRect(x:-r,y:-r,width:2*r,height:2*r) }
        func ring(_ r: Double, _ w: Double, _ color: NSColor) {
            let path = NSBezierPath(ovalIn:box(r))
            path.lineWidth = w
            color.setStroke()
            path.stroke()
        }
        let base = NSBezierPath(roundedRect:box(412), xRadius:182, yRadius:182)
        ink.setFill()
        base.fill()
        base.addClip()
        NSGradient(colors:[rgb(0xffad48),rgb(0xff520c),rgb(0xb72302),rgb(0x341224),ink])!
            .draw(in:box(451), relativeCenterPosition:.zero)
        ring(301,7,gold)
        ring(268,3,gold)
        ring(226,16,ivory)
        ink.setFill()
        NSBezierPath(ovalIn:box(218)).fill()
        for i in 0..<12 {
            ctx.saveGState()
            ctx.rotate(by:CGFloat(i)*CGFloat.pi/6)
            let path = NSBezierPath()
            let r: CGFloat = i%3==0 ? 88 : 37
            path.move(to:.init(x:0,y:302-r))
            path.line(to:.init(x:-16,y:302))
            path.line(to:.init(x:0,y:302+r))
            path.line(to:.init(x:16,y:302))
            path.close()
            gold.setFill()
            path.fill()
            ctx.restoreGState()
        }
        let star = NSBezierPath()
        star.move(to:.init(x:0,y:293))
        for (x,y) in [(1.0,1.0),(1,-1),(-1,-1),(-1,1)] {
            let dest = x==y ? NSPoint(x:240*x,y:0) : NSPoint(x:0,y:293*y)
            star.curve(to:dest, controlPoint1:NSPoint(x:x*39,y:y*65),
                controlPoint2:NSPoint(x:x*51,y:y*53))
        }
        ivory.setFill()
        star.fill()
        let suffix = scale==1 ? "" : "@2x"
        try image.representation(using:.png,properties:[:])!.write(to:
            output.appendingPathComponent("icon_\(size)x\(size)\(suffix).png"))
    }
}
