- (void)transport {
    rect(0,706,1600,194,Surface); rect(0,706,1600,1,Rule);
    tool(self,@"earlier",@"backward.end.fill",40,745,frame>1);
    tool(self,@"back",@"backward.frame.fill",87,745,frame>1);
    button(self,@"play",nil,playing?@"pause.fill":@"play.fill",CGRectMake(115,723,51,43),21,Paper,Red,YES);
    tool(self,@"next",@"forward.frame.fill",195,745,frame<length);
    tool(self,@"later",@"forward.end.fill",242,745,frame<length);
    mono(clockLabel(frame),285,745,128,22,Paper);
    mono(frameLabel(frame),423,745,88,16,PaleRed);
    button(self,@"speed",[NSString stringWithFormat:@"%g×",speed],nil,CGRectMake(530,727,66,36),17,Paper,Raised,YES);
    button(self,@"loop",nil,@"repeat",CGRectMake(602,727,42,36),17,looping?Jade:Dim,looping?Raised:0,YES);
    button(self,@"mute",nil,muted?@"speaker.slash.fill":@"speaker.wave.2.fill",CGRectMake(651,727,42,36),16,muted?Soft:Dim,0,YES);
    rect(712,731,1,27,Rule);
    tag(self,@"in",[NSString stringWithFormat:@"In   %ld",[self inFrame]],CGRectMake(735,727,104,36),NO);
    tag(self,@"out",[NSString stringWithFormat:@"Out   %ld",[self outFrame]],CGRectMake(842,727,107,36),NO);
    tool(self,@"clear",@"arrow.uturn.backward",970,745,[self inFrame]!=1 || [self outFrame]!=length);
    NSInteger n=[self outFrame]-[self inFrame]+1;
    mono([NSString stringWithFormat:@"%.2fs  /  60 fps",n/60.0],1011,745,185,15,Dim);
    BOOL cropped=[[self view][@"square"] boolValue];
    button(self,@"aspect",cropped?@"1:1":@"16:9",cropped?@"square":@"rectangle",CGRectMake(1235,727,109,36),
        16,cropped?Jade:Paper,Raised,!writing && !threadID);
    tool(self,@"theater",@"rectangle.inset.filled",1378,745,YES);
    tool(self,@"zoomOut",@"minus.magnifyingglass",1434,745,last-first<length-1);
    tool(self,@"zoomIn",@"plus.magnifyingglass",1481,745,last-first>12);
    tag(self,@"fit",@"Fit",CGRectMake(1520,727,55,36),NO);
    rect(0,779,1600,1,Rule);
}
- (void)timeline {
    CGRect track=trackRect(square);
    CGFloat x=track.origin.x, y=track.origin.y, w=track.size.width, h=track.size.height;
    CGFloat hits=y+(square?54:51), keys=y+85;
    if (!square) {
        label(@"Frames",25,y+9,103,15,Dim);
        left(@"Contacts",25,hits,106,16,Paper);
        left(@"Camera",25,keys,106,16,Paper);
        rect(121,y-10,1,119,Rule);
    }
    target(self,@"seek",CGRectMake(x-10,y-7,w+20,h+16));
    fill(CGRectMake(x,hits-14,w,28),Raised,1,3);
    if (!square) fill(CGRectMake(x,keys-13,w,26),Dark,1,3);
    CGFloat lo=bound(position(self,[self inFrame]),x,x+w), hi=bound(position(self,[self outFrame]),x,x+w);
    if (hi>lo) fill(CGRectMake(lo,hits-14,hi-lo,28),0x42343D,1,3);
    if (hi>lo && !square) rect(lo,keys-1,hi-lo,2,Rule);
    NSInteger step=1;
    for (NSNumber *v in @[@1,@2,@5,@10,@15,@30,@60,@120,@300,@600,@1200,@3000,@6000,@12000]) {
        step=v.integerValue;
        if (w*step/MAX(1,last-first)>(square ? 124 : 95)) break;
    }
    for (NSInteger f=first; f<=last; f++) {
        if (f%MAX(1,step/5)) continue;
        CGFloat u=round(position(self,f));
        if (f%step==0) {
            if (u+27<x+w && u>x+20) text([@(f) stringValue],u-40,y+9,80,square?22:14,NSFontWeightMedium,Dim,YES,NSTextAlignmentCenter);
            rect(u,y+22,1,11,Soft);
        } else rect(u,y+27,1,6,Rule);
    }
    for (BFDict m in moments) {
        NSInteger f=[m[@"frame"] integerValue];
        if (f<first || f>last) continue;
        CGFloat u=position(self,f);
        unsigned tint=eq(m[@"kind"],@"Parry") ? Ochre : eq(m[@"kind"],@"Round") ? Paper : PaleRed;
        if (square) {
            diamond(u,hits,13,tint); diamond(u,hits,5,Dark);
        } else {
            diamond(u,hits,8,tint);
            NSString *name=[NSString stringWithFormat:@"%@  %ld",m[@"kind"],f];
            CGFloat next=x+w;
            for (BFDict other in moments) {
                NSInteger at=[other[@"frame"] integerValue];
                if (at>f) { next=MIN(next,position(self,at)); break; }
            }
            if (next-u>widthOf(name,14,NSFontWeightSemibold,NO)+30) left(name,u+14,hits,next-u-22,14,Paper);
        }
        target(self,[NSString stringWithFormat:@"jump:%ld",f],CGRectMake(u-9,hits-14,18,28));
    }
    if (!square) {
        for (BFDict k in doc[@"keys"]) {
            NSInteger f=[k[@"frame"] integerValue];
            if (f<first || f>last) continue;
            CGFloat u=position(self,f);
            diamond(u,keys,8,f==frame?Ochre:Jade);
            if ([k[@"cut"] boolValue]) rect(u-1,keys-5,2,10,Dark);
            target(self,[NSString stringWithFormat:@"jump:%ld",f],CGRectMake(u-9,keys-14,18,28));
        }
        if (![doc[@"keys"] count]) {
            NSString *base=cameraTitle(doc[@"base"][@"preset"]);
            left(base,x+11,keys,w-15,14,Dim);
        }
        for (BFDict thread in threads) {
            NSInteger f=[thread[@"frame"] integerValue];
            if (f<first || f>last || [thread[@"resolved"] boolValue]) continue;
            CGFloat u=position(self,f);
            circle(u,y+24,6,Ochre); circle(u,y+24,2,Dark);
            target(self,[@"thread:" stringByAppendingString:thread[@"id"]],CGRectMake(u-8,y+16,16,18));
        }
    }
    for (NSInteger side=0;side<2;side++) {
        NSInteger f=side ? [self outFrame] : [self inFrame];
        if (f<first || f>last) continue;
        CGFloat u=position(self,f);
        rect(u-1,hits-14,2,28,Ochre);
        rect(side?u-6:u,hits-14,6,2,Ochre);
        rect(side?u-6:u,hits+12,6,2,Ochre);
        if (!square && length>1) target(self,side?@"trimOut":@"trimIn",CGRectMake(u-7,hits-15,14,30));
    }
    if (frame>=first && frame<=last) {
        CGFloat u=round(position(self,frame));
        CGFloat top=y+(square?19:17);
        rect(u-(square?2:1),top,square?5:3,h+8-(top-y),Red);
        CGFloat size=square?14:9;
        fill(CGRectMake(u-size,top,size*2,size),Red,1,2);
        triangle(CGPointMake(u-size,top+size-1),CGPointMake(u+size,top+size-1),CGPointMake(u,top+size*1.9),Red);
    }
}
- (void)cameraPanel {
    BFDict r=[self rig];
    left(@"Camera angle",1181,155,146,19,Paper);
    button(self,@"direct",@"Auto camera",@"wand.and.stars",CGRectMake(1327,137,139,35),15,Paper,Raised,YES);
    button(self,@"reset",@"Reset",@"arrow.counterclockwise",CGRectMake(1464,137,112,35),15,Dim,0,YES);
    NSArray *glyphs=@[@"video",@"arrow.down.right",@"arrow.up.right",@"arrow.triangle.2.circlepath",
                      @"arrow.left.arrow.right",@"person.fill",@"arrow.down",@"scope"];
    for (NSInteger i=0;i<8;i++) {
        NSString *name=presets()[i];
        CGRect tile=CGRectMake(1182+(i%2)*196,183+(i/2)*45,187,37);
        BOOL selected=eq(name,r[@"preset"]);
        target(self,name,tile);
        fill(tile,CGRectContainsPoint(tile,mouse)?Hover:selected?Active:Raised,1,6);
        unsigned c=selected?PaleRed:Dim;
        icon(glyphs[i],tile.origin.x+21,CGRectGetMidY(tile),15,c);
        left(cameraTitle(name),tile.origin.x+42,CGRectGetMidY(tile),119,16,selected?Paper:Dim);
        if (selected) icon(@"checkmark",CGRectGetMaxX(tile)-21,CGRectGetMidY(tile),13,PaleRed);
    }
    rect(1182,376,383,1,Rule);
    left(@"Framing",1182,405,135,19,Paper);
    label(@"Drag to orbit   ·   Scroll to zoom",1320,405,258,15,Dim);
    NSArray *names=@[@"yaw",@"pitch",@"zoom",@"roll"];
    for (NSInteger i=0;i<4;i++) {
        CGFloat y=444+i*34;
        NSString *key=names[i];
        double v=[r[key] doubleValue];
        double k=i==0 ? (v+360)/720 : i==1 ? (v+90)/180 : i==2 ? (v-.45)/2.55 : (v+60)/120;
        CGFloat x=1275,w=200,u=x+k*w;
        NSString *title=@[@"Orbit",@"Tilt",@"Zoom",@"Roll"][i];
        label(title,1182,y,87,16,Dim); rect(x,y-1,w,3,Rule);
        rect(x,y-1,u-x,3,Soft); circle(u,y,6,Paper);
        target(self,[@"slide:" stringByAppendingString:key],CGRectMake(x-7,y-14,w+14,28));
        NSString *m=i==2 ? [NSString stringWithFormat:@"%.2f×",v] : [NSString stringWithFormat:@"%.0f°",v];
        text(m,1483,y,81,15,NSFontWeightMedium,Paper,YES,NSTextAlignmentRight);
    }
    rect(1182,570,383,1,Rule);
    BFDict k=[self key];
    BOOL on=k!=nil;
    button(self,@"key",on?@"Update keyframe":@"Add keyframe",@"diamond.fill",CGRectMake(1182,591,199,41),16,Paper,Active,YES);
    button(self,@"cut",k && [k[@"cut"] boolValue]?@"Cut":@"Smooth",nil,CGRectMake(1391,591,118,41),16,Paper,Raised,on);
    button(self,@"delete",nil,@"trash",CGRectMake(1519,591,46,41),16,Paper,Raised,on);
    NSString *hint=on ? @"Use Cut to switch angles on this frame." :
        [doc[@"keys"] count] ? @"Changing the view adds a key at this frame." : @"Set a key, scrub ahead, then change the angle.";
    label(hint,1182,663,388,15,Dim);
}
- (void)header:(NSString *)a rival:(NSString *)b {
    rect(0,0,1600,58,Dark);
    seal(40,29,15);
    text(@"Replay Editor",75,29,192,23,NSFontWeightBold,Paper,NO,NSTextAlignmentLeft);
    rect(263,15,1,29,Rule);
    NSString *title=[NSString stringWithFormat:@"%@   /   %@",a.capitalizedString,b.capitalizedString];
    left(title,289,29,320,18,Paper);
    icon(@"checkmark.seal.fill",649,29,17,Jade);
    left(@"Verified",667,29,105,16,Jade);
    tool(self,@"undo",@"arrow.uturn.backward",920,29,past.count);
    tool(self,@"redo",@"arrow.uturn.forward",964,29,future.count);
    rect(999,15,1,29,Rule);
    button(self,@"open",@"Open",@"folder",CGRectMake(1011,10,98,38),16,Paper,0,YES);
    button(self,@"save",[self dirty]?@"Save":@"Saved",[self dirty]?@"square.and.arrow.down":@"checkmark",CGRectMake(1119,10,110,38),16,[self dirty]?Paper:Dim,[self dirty]?Active:0,[self dirty]);
    NSString *exportTitle=movie ? [NSString stringWithFormat:@"Cancel %ld%%",movie.progress] : @"Export clip";
    button(self,@"export",exportTitle,movie?nil:@"square.and.arrow.up",CGRectMake(1247,10,144,38),16,Paper,Raised,YES);
    button(self,@"close",@"Exit editor",@"xmark",CGRectMake(1422,10,151,38),16,Dim,0,YES);
    rect(1152,58,448,648,Surface); rect(1152,58,1,648,Rule);
    rect(1153,122,447,1,Rule);
    NSInteger count=0;
    for (BFDict t in threads) if (![t[@"resolved"] boolValue]) count++;
    NSString *comments=count ? [NSString stringWithFormat:@"Comments  %ld",count] : @"Comments";
    button(self,@"camera",@"Camera",@"video",CGRectMake(1165,68,198,45),17,notes?Dim:Paper,0,YES);
    button(self,@"comments",comments,@"bubble.left",CGRectMake(1373,68,213,45),17,notes?Paper:Dim,0,YES);
    rect(notes?1391:1183,120,notes?175:162,3,Red);
    if (notes) [self notesPanel]; else [self cameraPanel];
}
- (void)squareHUD {
    rect(0,0,1080,91,Dark);
    seal(56,46,21);
    text(@"Replay Editor",104,46,408,41,NSFontWeightBold,Paper,NO,NSTextAlignmentLeft);
    icon(@"checkmark.seal.fill",842,46,31,Jade);
    left(@"Verified",878,46,189,33,Jade);
    rect(0,793,1080,287,Dark);
    rect(0,793,1080,2,Rule);
    button(self,@"play",nil,playing?@"pause.fill":@"play.fill",CGRectMake(44,824,81,66),32,Paper,Red,YES);
    mono(frameLabel(frame),157,858,212,44,Paper);
    NSString *cam=[self rig][@"preset"];
    NSArray *choices=@[@"duel",@"blade",@"crane"];
    for (NSInteger i=0;i<3;i++) {
        NSString *name=choices[i];
        BOOL selected=eq(cam,name);
        button(self,name,cameraTitle(name),nil,CGRectMake(417+i*211,824,195,66),30,
               selected?Paper:Dim,selected?0xA72D3B:Raised,YES);
    }
    [self timeline];
    for (BFDict m in moments) {
        NSInteger f=[m[@"frame"] integerValue];
        if (frame<f || frame>f+12) continue;
        NSString *moment=[NSString stringWithFormat:@"%@  %03ld",[m[@"kind"] uppercaseString],f];
        BOOL again=repeatedHit==f;
        CGFloat w=widthOf(moment,42,NSFontWeightBold,YES);
        fill(CGRectMake(42,123,w+46+(again?315:0),79),Dark,.94,7);
        text(moment,64,163,w+10,42,NSFontWeightBold,Ochre,YES,NSTextAlignmentLeft);
        if (again) {
            icon(@"checkmark.circle.fill",w+119,163,32,Jade);
            left(@"Same frame",w+151,163,242,37,Jade);
        }
        break;
    }
}
- (BOOL)draw:(NSString *)a rival:(NSString *)b hp:(NSInteger)hp enemy:(NSInteger)enemy {
    // Called after Blood has checked the seek. A paused or scrubbed
    // frame cannot award itself a second contact by merely being redrawn.
    if (frame!=priorFrame) {
        if (frame<priorFrame || frame>repeatedHit+12) repeatedHit=0;
        if (playedFrame && priorFrame>0 && frame==priorFrame+1) {
            for (BFDict m in moments) {
                if ([m[@"frame"] integerValue]!=frame || !eq(m[@"kind"],@"Hit")) continue;
                if ([seenHits containsIndex:frame]) repeatedHit=frame;
                [seenHits addIndex:frame];
            }
        }
        priorFrame=frame;
    }
    CGRect preview=stageRect(self);
    if (clean || (theater && preview.origin.x==0)) { [targets removeAllObjects]; return YES; }
    NSInteger w=square?1080:1600,h=square?1080:900;
    [targets removeAllObjects];
    CGContextClearRect(canvas,CGRectMake(0,0,w,h));
    [NSGraphicsContext saveGraphicsState];
    NSGraphicsContext.currentContext=[NSGraphicsContext graphicsContextWithCGContext:canvas flipped:YES];
    if (preview.origin.x>0) {
        CGFloat side=preview.origin.x;
        rect(0,preview.origin.y,side,preview.size.height,Dark);
        rect(CGRectGetMaxX(preview),preview.origin.y,side,preview.size.height,Dark);
    }
    if (theater) {
        [NSGraphicsContext restoreGraphicsState];
        return g2_tool_surface(canvas,preview);
    } else if (square) [self squareHUD];
    else {
        [self header:a rival:b]; [self transport]; [self timeline];
        if (notes) [self markers];
        if (!writing && !threadID) {
            BFDict hit=nil;
            for (BFDict m in moments) {
                NSInteger f=[m[@"frame"] integerValue];
                if (frame>=f && frame<f+12) hit=m;
            }
            if (hit) {
                NSString *msg=[NSString stringWithFormat:@"%@   /   %@%@",hit[@"name"],frameLabel([hit[@"frame"] integerValue]),
                    repeatedHit==[hit[@"frame"] integerValue] ? @"   ·   Same frame" : @""];
                CGFloat w=widthOf(msg,16,NSFontWeightSemibold,NO)+34;
                fill(CGRectMake(preview.origin.x+25,82,w,37),Dark,.9,5);
                left(msg,preview.origin.x+42,101,w-24,16,Ochre);
            }
        }
        if (toast && tick<toastUntil) {
            CGFloat tw=MIN(1040,widthOf(toast,17,NSFontWeightSemibold,NO)+34);
            CGRect r=CGRectMake(576-tw/2,632,tw,43);
            if (toastThread && !writing) target(self,[@"thread:" stringByAppendingString:toastThread],r);
            fill(r,Dark,.96,6); center(toast,r,17,NSFontWeightSemibold,toastThread?Ochre:Paper);
        }
    }
    if (!offline && !pointerDown && !writing && hover.length && tick>hoverSince+29) {
        NSDictionary *hints=@{@"play":@"Play / pause    Space", @"earlier":@"Previous contact    [",
            @"later":@"Next contact    ]", @"next":@"Next frame    →", @"back":@"Previous frame    ←",
            @"speed":@"Playback speed    S", @"loop":@"Loop selection    L", @"mute":@"Toggle sound    M",
            @"in":@"Set first frame    I", @"out":@"Set last frame    O", @"clear":@"Clear trim",
            @"save":@"Save camera and trim    ⌘S", @"undo":@"Undo    ⌘Z", @"redo":@"Redo    ⇧⌘Z",
            @"comments":@"Show feedback    C", @"new":@"New comment    N", @"open":@"Recordings and samples",
            @"theater":@"Hide or show controls    H", @"fit":@"Show full timeline    0",
            @"aspect":@"Switch between 16:9 and 1:1 export    R",
            @"direct":@"Replace keys inside the trim and play    A",
            @"key":@"Set a camera key    K", @"delete":@"Remove key    X",
            @"cut":@"Switch between a smooth move and a hard cut", @"zoomIn":@"Zoom timeline    +",
            @"zoomOut":@"Zoom timeline    −", @"export":@"Render the trimmed clip    ⌘E",
            @"trimIn":@"Drag the first frame", @"trimOut":@"Drag the last frame"};
        NSString *hint=hints[hover];
        if (eq(hover,@"seek")) hint=frameLabel(timeAt(self,mouse.x));
        if (hint) {
            CGFloat w=widthOf(hint,15,NSFontWeightSemibold,NO)+26;
            CGRect r=CGRectMake(bound(mouse.x-w*.5,12,1588-w),mouse.y<70?mouse.y+26:mouse.y-50,w,32);
            fill(r,Paper,.98,5); center(hint,r,15,NSFontWeightSemibold,Dark);
        }
    }
    if (showPointer) {
        CGFloat x=mouse.x,y=mouse.y;
        fill(CGRectMake(x-27,y-27,54,54),Paper,pointerDown?.32:.12,27);
        NSBezierPath *path=[NSBezierPath bezierPath];
        [path moveToPoint:mouse];
        for (NSValue *point in @[[NSValue valueWithPoint:NSMakePoint(x+4,y+37)],[NSValue valueWithPoint:NSMakePoint(x+14,y+26)],
                                  [NSValue valueWithPoint:NSMakePoint(x+30,y+25)]]) [path lineToPoint:point.pointValue];
        [path closePath]; path.lineWidth=5; path.lineJoinStyle=NSLineJoinStyleRound;
        [color(Dark) setStroke]; [path stroke]; [color(Paper) setFill]; [path fill];
    }
    [NSGraphicsContext restoreGraphicsState];
    return g2_tool_surface(canvas,preview);
}
