import AppKit
import CoreGraphics
import CoreText
import Foundation

let options = Array(CommandLine.arguments.dropFirst())
let W = 1080.0
let H = 1080.0
let cx = W * 0.5
let space = CGColorSpaceCreateDeviceRGB()
let layout = CGBitmapInfo.byteOrder32Little.rawValue | CGImageAlphaInfo.premultipliedFirst.rawValue
let stdout = FileHandle.standardOutput
let ffmpeg = ProcessInfo.processInfo.environment["FFMPEG"] ?? "/opt/homebrew/bin/ffmpeg"
func range01(_ v:Double) -> Double { max(0, min(1, v)) }
func ease(_ v:Double) -> Double { let k = range01(v); return k*k*(3-2*k) }
func fast(_ v:Double) -> Double { 1-pow(1-range01(v),4) }
func lerp(_ a:Double,_ b:Double,_ t:Double) -> Double { a + (b-a)*t }
final class Reader {
    var p:Process?
    var next = -1
    var image:CGImage?
    var pipe:FileHandle?
    let name:String
    let width: Int, height: Int
    init(_ n:String, widescreen:Bool=false) {
        name=n
        width=widescreen ? 1600 : 1080
        height=widescreen ? 900 : 1080
    }
    func close(){
        if p != nil {
            if p!.isRunning { p!.terminate() }
            try? pipe?.close()
            p!.waitUntilExit()
        }
        pipe = nil; p = nil
    }
    func at(_ n:Int) -> CGImage {
        if n == next-1, let img = image {return img}
        if next < 0 || n < next || n-next > 10 {
            close()
            let task = Process(), stream=Pipe()
            task.executableURL=URL(fileURLWithPath:ffmpeg)
            task.arguments=["-nostdin","-loglevel","quiet","-threads","3","-ss",String(format:"%.9f",Double(n)/60.0),"-i",name+".mp4","-map","0:v","-an","-threads","1","-pix_fmt","bgra","-f","rawvideo","pipe:1"]
            task.standardOutput=stream
            pipe=stream.fileHandleForReading
            try! task.run()
            p=task
            next=n
        }
        var rgb=Data()
        while next<=n {
            rgb=pipe!.readData(ofLength:width*height*4)
            if rgb.count != width*height*4 { fatalError("Missing video data at \(name) frame \(next), got \(rgb.count) bytes") }
            next+=1
        }
        image=CGImage(width:width,height:height,bitsPerComponent:8,bitsPerPixel:32,bytesPerRow:width*4,space:space,bitmapInfo:CGBitmapInfo(rawValue:layout),provider:CGDataProvider(data:rgb as CFData)!,decode:nil,shouldInterpolate:true,intent:.defaultIntent)!
        return image!
    }
}
let blade=Reader("intro"), clash=Reader("parry"), vault=Reader("vault"), frost=Reader("frost")
let hook=Reader("hook"), replay=Reader("editor"), landing=Reader("landing"), fox=Reader("fox")
let readers=[blade,clash,vault,frost,hook,replay,landing,fox]
// Still-reader isolation keeps the main sequential decoder moving forward
// and also lets any individual output frame be rendered on its own.
func heldContact(_ index:Int)->CGImage {
    let source=Reader("editor")
    defer {source.close()}
    return source.at(index).cropping(to:CGRect(x:0,y:205,width:1080,height:586))!
}
let duelHit=heldContact(64), craneHit=heldContact(246)
let black=0x07080b, paper=0xfff9e9, red=0xff342d, apricot=0xffc672
let display="AvenirNextCondensed-HeavyItalic", bold="AvenirNext-Heavy", mono="JetBrainsMono-Bold", monoXL="JetBrainsMono-ExtraBold"
func rgb(_ c:Int, _ a:Double=1) -> CGColor {
    CGColor(red: Double((c>>16)&255)/255, green:Double((c>>8)&255)/255,blue:Double(c&255)/255,alpha:range01(a))
}
func box(_ x:Double,_ y:Double,_ w:Double,_ h:Double)->CGRect { CGRect(x:x,y:H-y-h,width:w,height:h) }
func point(_ x:Double,_ y:Double)->CGPoint { CGPoint(x:x,y:H-y) }
final class Canvas {
    let c:CGContext
    let f:Int
    let t:Double
    init(_ output: UnsafeMutableRawPointer,_ n:Int) {
        f=n; t=Double(n)
        c=CGContext(data:output,width:Int(W),height:Int(H),bitsPerComponent:8,bytesPerRow:Int(W)*4,space:space,bitmapInfo:layout)!
        c.interpolationQuality = .medium
        c.setAllowsFontSubpixelPositioning(true)
        c.setShouldSmoothFonts(false)
        fill(black)
    }
    func scoped(_ block:()->Void){ c.saveGState(); block(); c.restoreGState() }
    func fill(_ ink:Int,_ a:Double=1){ rect(0,0,W,H,ink,a) }
    func rect(_ x:Double,_ y:Double,_ w:Double,_ h:Double,_ ink:Int,_ a:Double=1){
        c.setFillColor(rgb(ink,a)); c.fill(box(x,y,w,h))
    }
    func path(_ coords:[(Double,Double)]){
        c.beginPath()
        for (i,p) in coords.enumerated() {
            if i==0 {c.move(to:point(p.0,p.1))} else {c.addLine(to:point(p.0,p.1))}
        }
        c.closePath()
    }
    func poly(_ pts:[(Double,Double)],_ ink:Int,_ a:Double=1){ path(pts); c.setFillColor(rgb(ink,a)); c.fillPath() }
    func circle(_ x:Double,_ y:Double,_ r:Double,_ ink:Int,_ a:Double=1){
        c.setFillColor(rgb(ink,a)); c.fillEllipse(in:box(x-r,y-r,2*r,2*r))
    }
    func ring(_ x:Double,_ y:Double,_ r:Double,_ weight:Double,_ ink:Int,_ a:Double=1){
        c.setStrokeColor(rgb(ink,a)); c.setLineWidth(weight); c.strokeEllipse(in:box(x-r,y-r,2*r,2*r))
    }
    func gradient(_ x0:Double,_ y0:Double,_ x1:Double,_ y1:Double,_ ink:Int,_ strength:Double){
        let grad=CGGradient(colorsSpace:space,colors:[rgb(ink,0),rgb(ink,strength*0.52),rgb(ink,strength)] as CFArray, locations:[0,0.56,1])!
        c.drawLinearGradient(grad,start:point(x0,y0),end:point(x1,y1),options:[.drawsAfterEndLocation])
    }
    func video(_ reader:Reader,_ n:Int,area:CGRect=box(0,0,W,H),zoom:Double=1,aim:Double=0.5,high:Double=0.5,lockX:Double=0.5,lockY:Double=0.5){
        let img=reader.at(n)
        let s=max(area.width/Double(img.width),area.height/Double(img.height))*zoom
        let w=Double(img.width)*s,h=Double(img.height)*s
        let x=min(area.minX,max(area.maxX-w,area.minX+area.width*lockX-w*aim))
        let y=min(area.minY,max(area.maxY-h,area.minY+area.height*(1-lockY)-h*(1-high)))
        scoped {
            c.clip(to:area)
            c.draw(img,in:CGRect(x:x,y:y,width:w,height:h))
        }
    }
    func type(_ s:String,_ font:String,_ x:Double,_ y:Double,_ ht:Double,_ ink:Int,_ tracking:Double=0,_ anchor:Double=0,_ width:Double=0,_ alpha:Double=1){
        if ht<=0 || alpha<=0 {return}
        let ft=CTFontCreateWithName(font as CFString,100,nil)
        let attr:[NSAttributedString.Key:Any]=[.font:ft,.foregroundColor:rgb(ink,alpha),.kern:tracking]
        let line=CTLineCreateWithAttributedString(NSAttributedString(string:s, attributes:attr))
        let b=CTLineGetBoundsWithOptions(line,[.useGlyphPathBounds])
        let sy=ht/b.height, sx=width>0 ? width/b.width : sy
        scoped {
            c.translateBy(x:x-anchor*b.width*sx-sx*b.minX,y:H-y-ht-b.minY*sy)
            c.scaleBy(x:sx,y:sy)
            c.textMatrix = .identity
            c.textPosition = .zero
            CTLineDraw(line,c)
        }
    }
    // The title and end mark share a diagonal through the baseline.
    func word(_ s:String,_ x:Double,_ y:Double,_ w:Double,_ h:Double,_ ink:Int,_ split:Double=0,_ cut:Double=0){
        let start = y+h*0.73, stop = y+h*0.275
        if split<=0 && cut<=0 {
            type(s,display,x,y,h,ink,-4.8,0,w)
            return
        }
        let d = 0.455*h/w
        for top in [true,false] {
            scoped {
                let v=top ? -1.0:1.0
                let l=start+200*d+v*cut
                let r=stop-200*d+v*cut
                path([(x-200,l),(x+w+200,r),(x+w+200,top ? -60:H+60),(x-200,top ? -60:H+60)])
                c.clip()
                type(s,display,x-v*split,y,h,ink,-4.8,0,w)
            }
        }
    }
    // Crown splashes and satellites use a fixed spray pattern so the title never shimmers.
    func splash(_ x:Double,_ y:Double,_ theta:Double,_ reach:Double,_ thick:Double,_ spread:Double,_ time:Double,_ seed:UInt64,_ opacity:Double=1) {
        if time <= 0 {return}
        var state=seed
        func rand()->Double {
            state = (state &* 6364136223846793005 &+ 1442695040888963407)
            return Double((state >> 29) & 0x7fffffff)/2147483648
        }
        let prog=fast(time/19)
        let gravity=pow(min(time,85)/85,2)*thick*0.84
        for fan in 0..<19 {
            let axis=theta+(rand()+rand()-1)*spread
            let dx=cos(axis),dy=sin(axis)
            let l=reach*(0.12+0.97*pow(rand(),1.72))
            let size=thick*(0.09+0.76*pow(rand(),1.45))*(fan<8 ? 1:0.51)
            let bend=(rand()-0.5)*thick*1.45
            let ink = [0x9d0311,0xc40717,0xe90d1d,0x7e0011,0xfa1822,0xd20013][Int(rand()*6)]
            let origin=(rand()-0.5)*thick*0.74
            let duration=11+19*rand()
            let front=fast(time/duration)
            func here(_ p:Double,_ side:Double=0)->(Double,Double) {
                let v=origin+side+bend*sin(p*2.7)*p
                return (x+dx*l*p-dy*v,y+dy*l*p+dx*v+gravity*p*p)
            }
            var left=[(Double,Double)](),right=[(Double,Double)]()
            let count=15, edge=front*(0.44+rand()*0.49)
            let wobble=rand()*6.28
            for i in 0...count {
                let u=Double(i)/Double(count)
                let t=u*edge
                let w=size*prog*pow(1-u,1.56)*(0.35+0.26*rand()+0.16*sin(u*13+wobble))
                left.append(here(t,w))
                right.append(here(t,-w*0.79))
            }
            poly(left+right.reversed(),ink,opacity)
            for i in 0..<15 {
                let p=(0.21+rand()*1.08)*front
                let r=(0.005+pow(rand(),3.2)*0.103)*thick*prog*(i<3 ? 1.4:0.79)
                let len=r*(1.12+3.82*pow(rand(),3.75))
                let (u,v)=here(p,(rand()-0.5)*thick*1.42*(0.12+p))
                if r<0.44 {continue}
                scoped {
                    c.translateBy(x:u,y:H-v)
                    c.rotate(by:-axis)
                    c.setFillColor(rgb(ink,opacity))
                    c.fillEllipse(in:CGRect(x:-len,y:-r,width:2*len,height:2*r))
                }
            }
        }
    }
    func drippingTitle(_ time:Double,_ y:Double){
        if time<=0 {return}
        let drips:[(Double,Double,Double,Double)] = [(122,0,9,65),(148,16,2,43),(222,7,5,40),(307,4,8,98),(377,9,3,28),(481,0,5,70),(500,3,2,48),(670,12,8,111),(696,5,3,45),(821,1,7,59),(911,9,4,38)]
        for (x,when,r,h) in drips {
            let d=range01((time-when)/52)
            let drip=h*0.405*pow(d,1.46)
            if drip<1 {continue}
            let b=y+drip
            c.beginPath()
            c.move(to:point(x-r*2,y-36))
            c.addCurve(to:point(x-r*0.63,b),control1:point(x-r*1.9,y+8),control2:point(x-r*0.23,y+8))
            c.addLine(to:point(x+r*0.68,b))
            c.addCurve(to:point(x+r*2,y-36),control1:point(x+r*0.03,y-2),control2:point(x+r*2,y+7))
            c.closePath()
            c.setFillColor(rgb(red))
            c.fillPath()
            circle(x,b,r*0.72,red)
        }
    }
    func tile(_ x:Double,_ y:Double,_ w:Double,_ h:Double,_ r:Double,_ ink:Int,_ a:Double) {
        c.setFillColor(rgb(ink,a))
        c.addPath(CGPath(roundedRect:box(x,y,w,h),cornerWidth:r,cornerHeight:r,transform:nil))
        c.fillPath()
    }
    func seal(_ x:Double,_ y:Double,_ r:Double,_ a:Double){
        circle(x,y,r,red,a)
        ring(x,y,r+3,1.3,red,a)
        poly([(x-1.42*r,y+0.43*r),(x+1.29*r,y-0.7*r),(x+1.11*r,y-0.38*r),(x-1.33*r,y+0.65*r)],black,a)
        poly([(x-1.85*r,y+0.76*r),(x+1.9*r,y-0.86*r),(x-0.3*r,y+0.23*r)],paper,a)
    }
    // Messages are quotations from the player, with a named recipient.
    // They arrive in one piece so the whole request can be read on mute.
    func cue(_ start:Double,_ end:Double,_ attack:Double=7,_ release:Double=7)->Double {
        if t<start || t>=end { return 0 }
        return (attack>0 ? fast((t-start+1)/attack) : 1) * (release>0 ? ease((end-t)/release) : 1)
    }
    func intro(_ a:Double) {
        gradient(0,304,0,0,black,0.93*a)
        seal(107,99,39,a)
        type("BLOODRUSH",display,181,64,68,paper,-3,0,423,a)
        gradient(0,384,0,798,black,0.94*a)
        type("GAME ENGINE",display,cx,554,126,paper,-3,0.5,921,a)
        type("FOR AI CODING AGENTS",bold,cx,710,53,paper,1.3,0.5,895,a)
    }
    func message(_ s:String,_ start:Double,_ end:Double) {
        let first = start==0
        let a=cue(start,end,first ? 0:8,first ? 4:7)
        if a<=0 { return }
        let x=69.0, y=(first ? 804.0:810.0) + (1-a)*(t-start<8 ? 38:-18)
        let w=942.0
        gradient(0,first ? 694:612,0,y+106,black,0.82*a)
        if first {intro(a)}
        tile(x,y+5,w,178,29,black,0.25*a)
        tile(x,y,w,178,29,paper,a)
        poly([(x+57,y+162),(x+31,y+204),(x+125,y+162)],paper,a)
        type("YOU ASK CODEX",monoXL,x+40,y+29,32,0x97262a,1.8,0,0,a)
        type(s,"AvenirNext-Bold",x+39,y+86,55,black,-1.7,0,0,a)
    }
    func play() {
        let a=cue(120,202,7,8)
        if a<=0 {return}
        let dy=26*(1-a)
        gradient(0,647,0,1030,black,0.96*a)
        type("YOUR AGENT CODES.",bold,cx,797+dy,43,paper,2,0.5,649,a)
        type("YOU PLAY.",display,cx,862+dy,98,paper,-2,0.5,622,a)
    }
    func demo() {
        let a=cue(275,347,8,7)
        if a>0 {
            gradient(0,243,0,4,black,0.90*a)
            type("DEMO GAME",mono,63,52,29,paper,2,0,0,a)
            type("BLOODFALL",display,59,96,60,paper,-3,0,0,a)
        }
        let b=cue(978,1076,9,6)
        if b>0 {
            gradient(0,650,0,992,black,0.97*b)
            type("DEMO GAME",mono,64,786,30,paper,2,0,0,b)
            type("BLOODFALL",display,58,833,75,paper,-3,0,0,b)
            type("Development time compressed",mono,62,938,36,paper,-2.0,0,0,b)
        }
    }
    func language() {
        // Give the language its own flat, typographic treatment before
        // the final "More blood." joke. No source code to decode.
        let a=cue(344,505,11,7)
        if a<=0 { return }
        let y=771+50*(1-a)
        rect(0,y,1080,H-y,black,a)
        type("BLOOD",monoXL,cx,y+32,77,paper,-4,0.5,0,a)
        type("The programming language",mono,cx,y+136,43,paper,-3,0.5,760,a)
        type("behind Bloodrush and your game.",mono,cx,y+197,43,paper,-3,0.5,954,a)
    }
    func editor(_ n:Int) {
        video(replay,n)
        // Keep the native camera hit regions and transport in view.
        // The small status badge is covered by a plain-language action.
        let header=replay.at(n).cropping(to:CGRect(x:640,y:6,width:24,height:76))!
        c.draw(header,in:box(708,0,372,90))
        let move=cue(673,714,5,4)
        let angle=cue(714,781,6,6)
        if move>0 {type("Rewind",bold,1024,27,35,paper,-1.4,1,0,move)}
        if angle>0 {type("Switch angles",bold,1024,26,38,paper,-1.4,1,0,angle)}
    }
    func comparison() {
        // One frame of the actual recording, captured by the same editor
        // at the two pauses. Use a matched crop of each native image.
        let a=fast((t-846+1)/7)
        type("SAME HIT. NEW ANGLE.",display,cx,42,76,paper,-2,0.5,940,a)
        for (i,p) in [duelHit,craneHit].enumerated() {
            let top=154.0+455*Double(i)
            let x=129+(1-a)*(i==0 ? -100:100)
            c.draw(p,in:box(x,top,822,446))
            tile(x+22,top+22,288,56,7,black,0.93)
            type(i==0 ? "DUEL    118":"CRANE   118",monoXL,x+38,top+36,28,apricot,0)
        }
    }
    func finalMark(){
        let time=t-1080
        let pop=fast((time+1)/14)
        let easeOut=ease(time/120)
        let salt=1-easeOut
        fill(black)
        let yy=322.0
        let rad=175.0
        let color=red
        let r=rad*(1+0.17*(1-pop)+salt*0.03)
        let draw = time+3
        splash(cx-106,yy+40,2.85,424,70,1.49,draw,5083,0.98)
        splash(cx+107,yy-38,-0.33,435,61,1.26,draw+1,7265,0.95)
        splash(cx+34,yy-109,-1.30,215,44,1.43,draw-2,5387,0.89)
        splash(cx-29,yy+131,1.82,99,31,1.29,draw-3,3712,0.80)
        circle(cx,yy,r,color)
        ring(cx,yy,r+10,2.4,color)
        ring(cx,yy,r+17,1.1,color,0.53)
        // The narrow blade follows the angle of the last in-engine cut.
        let sw=94.0+94*(1-pop)
        poly([(cx-r-84,yy+sw),(cx+r+68,yy-sw+22),(cx+r+40,yy-sw+44),(cx-r-8,yy+sw+9)],black)
        let d=21*(1-pop)+5
        poly([(cx-r*1.78,yy+104+d),(cx+r*1.94,yy-125-d),(cx+r*0.2,yy-2),(cx-85,yy+43)],paper)
        let w=925.0
        let wordY=yy+rad+67+14*(1-pop)
        let h=151.0
        drippingTitle(time-5,wordY+h-6)
        word("BLOODRUSH",cx-w/2,wordY,w,h,paper,3+42*(1-pop),1.25+5*(1-pop))
        let subtitleY=wordY+201
        let sub=fast((time-4)/12)
        let call=fast((time-8)/12)
        type("Game engine for AI coding agents",bold,cx,subtitleY+10*(1-sub),48,paper,-1.3,0.5,920,sub)
        let bottom=subtitleY+121+10*(1-call)
        type("github.com/nodetool-ai/bloodrush",monoXL,cx,bottom,40,paper,0,0.5,861,call)
        rect(cx-54,subtitleY+82,108*call,6,red,call)
        if time<10 {
            let u = (1-time/10)
            fill(0xfffcdd,u*u*0.30)
        }
    }
    func swipe(_ t0:Double,_ dur:Double){
        let t1=(t-t0+dur*0.5)/dur
        if t1<=0 || t1>=1 {return}
        let x=lerp(-970,W+670,t1)
        let a=sin(t1*Double.pi)
        let b=450.0
        poly([(x+390,0),(x+390+b,0),(x+b*0.75,H),(x-120,H)],black,a)
        poly([(x+400+b,0),(x+480+b,0),(x+b*0.8,H),(x+b*0.69,H)],red)
        poly([(x+504+b,0),(x+516+b,0),(x+b*0.815,H),(x+b*0.81,H)],paper)
    }
    func draw() {
        switch f {
        case 0..<120: video(clash,f)
        case 120..<270: video(blade,f-120)
        case 270..<390: video(frost,f-270)
        case 390..<525: video(vault,f-390)
        case 525..<600: video(hook,f-525)
        case 600..<846: editor(f-600)
        case 846..<902: comparison()
        case 902..<930: video(landing,f-870)
        case 930..<1080: video(fox,f-930)
        default: finalMark()
        }
        message("Make a 3D samurai game.",0,120)
        play()
        message("Give him ice powers.",201,279)
        demo()
        language()
        message("Add a replay editor.",505,600)
        message("More blood.",901,978)
        swipe(120,10)

        if f>=1073 && f<1080 {
            let k = ease((t-1073)/6)
            let x = -330+1860*k
            let y = 825-625*k
            let tail = x-1420
            let end = y+480
            poly([(tail,end),(x-206,y+31),(x,y),(x-205,y+108)],red,0.92)
            poly([(tail,end),(x-212,y+58),(x+40,y-15),(x-205,y+88)],paper)
        }
    }
}
let pixels=Int(W*H)*4
let buffer = UnsafeMutableRawPointer.allocate(byteCount:pixels,alignment:64)
defer {buffer.deallocate()}
let frames=options.compactMap{Int($0)}
for index in (frames.isEmpty ? Array(0..<1200):frames) {
    autoreleasepool {
        let c=Canvas(buffer,index)
        c.draw()
        c.c.flush()
        stdout.write(Data(bytesNoCopy:buffer,count:pixels,deallocator:.none))
    }
}
for r in readers { r.close() }
