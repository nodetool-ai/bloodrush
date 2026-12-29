// The same geometry drives drawing, pointer hits and scripted captures.
static CGRect stageRect(BFStudio *e) {
    if (e->square) return CGRectMake(0,-95,1080,1080);
    BOOL cropped=[[e view][@"square"] boolValue];
    if (e->theater) return cropped ? CGRectMake(350,0,900,900) : CGRectMake(0,0,1600,900);
    return cropped ? CGRectMake(252,58,648,648) : CGRectMake(0,58,1152,648);
}
static CGRect trackRect(BOOL square) {
    return square ? CGRectMake(49,933,982,92) : CGRectMake(142,790,1424,94);
}
static CGFloat position(BFStudio *e, NSInteger f) {
    CGRect r=trackRect(e->square);
    return r.origin.x+r.size.width*(f-e->first)/MAX(1,e->last-e->first);
}
static NSInteger timeAt(BFStudio *e, CGFloat x) {
    CGRect r=trackRect(e->square);
    return e->first+lround((e->last-e->first)*bound((x-r.origin.x)/r.size.width,0,1));
}
static NSColor *color(unsigned c) {
    return [NSColor colorWithSRGBRed:((c>>16)&255)/255.0 green:((c>>8)&255)/255.0 blue:(c&255)/255.0 alpha:1];
}
// Graphite surfaces, warm paper, lacquer for transport, amber for feedback.
enum { Dark=0x100F13, Surface=0x1B191F, Raised=0x2A272F, Hover=0x3B3741, Rule=0x403C45,
       Paper=0xFFF9EE, Dim=0xBBB6BF, Soft=0x918D99, Red=0xF4444F, PaleRed=0xFF737A,
       Ochre=0xFFCA78, Jade=0x83E0C0, Active=0x562530 };
static void fill(CGRect rect, unsigned c, CGFloat alpha, CGFloat radius) {
    [[color(c) colorWithAlphaComponent:alpha] setFill];
    if (radius) [[NSBezierPath bezierPathWithRoundedRect:rect xRadius:radius yRadius:radius] fill];
    else NSRectFillUsingOperation(rect,NSCompositingOperationSourceOver);
}
static void rect(CGFloat x,CGFloat y,CGFloat w,CGFloat h,unsigned c) {
    fill(CGRectMake(x,y,w,h),c,1,0);
}
static void circle(CGFloat x,CGFloat y,CGFloat r,unsigned c) {
    [color(c) setFill];
    [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x-r,y-r,2*r,2*r)] fill];
}
static void line(CGFloat x,CGFloat y,CGFloat u,CGFloat v,CGFloat size,unsigned c) {
    [color(c) setStroke];
    NSBezierPath *path=[NSBezierPath bezierPath]; path.lineWidth=size; path.lineCapStyle=NSLineCapStyleRound;
    [path moveToPoint:NSMakePoint(x,y)]; [path lineToPoint:NSMakePoint(u,v)]; [path stroke];
}
static void triangle(CGPoint a,CGPoint b,CGPoint c,unsigned tint) {
    [color(tint) setFill];
    NSBezierPath *p=[NSBezierPath bezierPath];
    [p moveToPoint:a]; [p lineToPoint:b]; [p lineToPoint:c]; [p closePath]; [p fill];
}
static void diamond(CGFloat x,CGFloat y,CGFloat r,unsigned c) {
    [NSGraphicsContext saveGraphicsState];
    NSAffineTransform *t=[NSAffineTransform transform];
    [t translateXBy:x yBy:y]; [t rotateByDegrees:45]; [t concat];
    rect(-r*.7,-r*.7,r*1.4,r*1.4,c);
    [NSGraphicsContext restoreGraphicsState];
}
static void seal(CGFloat x,CGFloat y,CGFloat r) {
    circle(x,y,r,Red);
    line(x-1.42*r,y+.58*r,x+1.42*r,y-.58*r,r*.255,Dark);
    triangle(CGPointMake(x-1.38*r,y+.55*r),CGPointMake(x+.58*r,y-.34*r),
             CGPointMake(x+1.54*r,y-.68*r),Paper);
}
// AppKit can briefly return nil for the monospaced system face, even after
// a successful lookup. Keep working faces and retry a miss on the next draw.
static NSFont *fallbackFont(CGFloat size) {
    return [NSFont systemFontOfSize:size] ?: [NSFont fontWithName:@"Helvetica" size:size];
}
static NSFont *font(CGFloat size,CGFloat weight,BOOL mono) {
    static NSCache *cache;
    if (!cache) { cache=[NSCache new]; cache.countLimit=96; }
    NSArray *key=@[@(size),@(weight),@(mono)];
    NSFont *face=[cache objectForKey:key];
    if (face) return face;
    face=mono ? [NSFont monospacedSystemFontOfSize:size weight:weight] : [NSFont systemFontOfSize:size weight:weight];
    if (face) [cache setObject:face forKey:key];
    return face ?: fallbackFont(size);
}
static CGFloat widthOf(NSString *s,CGFloat size,CGFloat weight,BOOL mono) {
    NSFont *f=font(size,weight,mono);
    return ceil([s sizeWithAttributes:f ? @{NSFontAttributeName:f} : nil].width);
}
static void text(NSString *s,CGFloat x,CGFloat y,CGFloat w,CGFloat size,CGFloat weight,unsigned c,BOOL mono,NSTextAlignment align) {
    if (!s.length || w<=0) return;
    NSMutableParagraphStyle *ps=[NSMutableParagraphStyle new];
    ps.alignment=align; ps.lineBreakMode=NSLineBreakByTruncatingTail;
    NSFont *f=font(size,weight,mono);
    if (!f) return;
    CGFloat h=ceil(f.ascender-f.descender+f.leading)+3;
    NSDictionary *attrs=@{NSFontAttributeName:f,NSForegroundColorAttributeName:color(c),NSParagraphStyleAttributeName:ps};
    [s drawInRect:CGRectMake(x,round(y-h*.5)+1,w,h) withAttributes:attrs];
}
static void left(NSString *s,CGFloat x,CGFloat y,CGFloat w,CGFloat size,unsigned c) {
    text(s,x,y,w,size,NSFontWeightSemibold,c,NO,NSTextAlignmentLeft);
}
static void label(NSString *s,CGFloat x,CGFloat y,CGFloat w,CGFloat size,unsigned c) {
    text(s,x,y,w,size,NSFontWeightMedium,c,NO,NSTextAlignmentLeft);
}
static void mono(NSString *s,CGFloat x,CGFloat y,CGFloat w,CGFloat size,unsigned c) {
    text(s,x,y,w,size,NSFontWeightMedium,c,YES,NSTextAlignmentLeft);
}
static void center(NSString *s,CGRect r,CGFloat size,CGFloat weight,unsigned c) {
    text(s,r.origin.x,CGRectGetMidY(r),r.size.width,size,weight,c,NO,NSTextAlignmentCenter);
}
static CGFloat paragraph(NSString *s,CGRect r,CGFloat size,unsigned c,BOOL draw) {
    NSMutableParagraphStyle *ps=[NSMutableParagraphStyle new];
    ps.lineSpacing=3; ps.lineBreakMode=NSLineBreakByWordWrapping;
    NSFont *f=font(size,NSFontWeightRegular,NO);
    if (!f) return ceil(size+3);
    NSDictionary *attrs=@{NSFontAttributeName:f,NSForegroundColorAttributeName:color(c),NSParagraphStyleAttributeName:ps};
    NSStringDrawingOptions opts=NSStringDrawingUsesLineFragmentOrigin|NSStringDrawingUsesFontLeading|NSStringDrawingTruncatesLastVisibleLine;
    if (draw) [s drawWithRect:r options:opts attributes:attrs];
    return ceil([s boundingRectWithSize:CGSizeMake(r.size.width,CGFLOAT_MAX) options:opts attributes:attrs].size.height);
}
static void icon(NSString *symbol,CGFloat x,CGFloat y,CGFloat size,unsigned c) {
    static NSMutableDictionary *cache;
    if (!cache) cache=[NSMutableDictionary dictionary];
    NSString *key=[NSString stringWithFormat:@"%@.%g",symbol,size];
    NSImage *img=cache[key];
    if (!img) {
        NSImageSymbolConfiguration *config=[NSImageSymbolConfiguration configurationWithPointSize:size weight:NSFontWeightSemibold];
        img=[[NSImage imageWithSystemSymbolName:symbol accessibilityDescription:nil] imageWithSymbolConfiguration:config];
        if (img) cache[key]=img;
    }
    if (!img) return;
    NSRect rect=NSMakeRect(round(x-img.size.width/2),round(y-img.size.height/2),img.size.width,img.size.height);
    CGContextRef ctx=NSGraphicsContext.currentContext.CGContext;
    CGContextSaveGState(ctx);
    // Bound the source-in mask to the icon instead of allocating a
    // full-window transparency buffer for each control every frame.
    CGContextClipToRect(ctx,CGRectInset(rect,-2,-2));
    CGContextBeginTransparencyLayer(ctx,NULL);
    [img drawInRect:rect fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1 respectFlipped:YES hints:nil];
    [color(c) setFill]; NSRectFillUsingOperation(rect,NSCompositingOperationSourceIn);
    CGContextEndTransparencyLayer(ctx); CGContextRestoreGState(ctx);
}
static void target(BFStudio *e, NSString *tag, CGRect r) {
    [e->targets addObject:@{@"tag":tag,@"rect":[NSValue valueWithRect:r]}];
}
static NSString *hit(BFStudio *e,CGPoint p) {
    for (BFDict item in e->targets.reverseObjectEnumerator)
        if (CGRectContainsPoint([item[@"rect"] rectValue],p)) return item[@"tag"];
    return nil;
}
static void button(BFStudio *e,NSString *tag,NSString *title,NSString *glyph,CGRect r,CGFloat size,
                   unsigned ink,unsigned bg,BOOL enabled) {
    BOOL over=enabled && CGRectContainsPoint(r,e->mouse);
    if (enabled) target(e,tag,r);
    if (over || bg) fill(r,over ? (bg==Red ? PaleRed : Hover) : bg,1,6);
    if (!enabled) ink=Soft;
    if (glyph && title) {
        CGFloat content=widthOf(title,size,NSFontWeightSemibold,NO)+size+11;
        CGFloat x=round(CGRectGetMidX(r)-content/2);
        icon(glyph,x+size/2,CGRectGetMidY(r),size-1,ink);
        left(title,x+size+11,CGRectGetMidY(r),r.size.width-size-11,size,ink);
    } else if (glyph) icon(glyph,CGRectGetMidX(r),CGRectGetMidY(r),size,ink);
    else center(title,r,size,NSFontWeightSemibold,ink);
}
static void tag(BFStudio *e,NSString *name,NSString *title,CGRect r,BOOL selected) {
    button(e,name,title,nil,r,16,selected ? Paper : Dim,selected?Raised:0,YES);
}
static void tool(BFStudio *e,NSString *name,NSString *glyph,CGFloat x,CGFloat y,BOOL enabled) {
    button(e,name,nil,glyph,CGRectMake(x-18,y-18,36,36),17,Paper,0,enabled);
}
static void drawPin(CGPoint p,NSInteger number,BOOL active) {
    unsigned c=active ? Ochre : Paper;
    circle(p.x,p.y,16,Dark);
    circle(p.x,p.y,14,c);
    center(number>0 ? [NSString stringWithFormat:@"%ld",number] : @"+",CGRectMake(p.x-14,p.y-14,28,28),14,NSFontWeightHeavy,Dark);
}
