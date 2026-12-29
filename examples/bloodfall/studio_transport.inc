// One-based frame numbers on disk, in the editor, and on the command line.
- (void)notice:(NSString *)text {
    toast=text; toastUntil=tick+150; toastThread=nil;
    if (offline) fprintf(stderr,"Bloodfall editor: %s\n",text.UTF8String);
}
- (BOOL)fail:(NSString *)reason {
    fprintf(stderr,"Bloodfall editor: %s\n",reason.UTF8String);
    return NO;
}
- (NSInteger)inFrame { return [doc[@"in"] integerValue]; }
- (NSInteger)outFrame { return [doc[@"out"] integerValue]; }
- (BOOL)dirty { return ![doc isEqual:saved]; }
- (BFDict)view { return override ?: shotAt(doc,frame); }
- (BFDict)rig {
    BFDict view=[self view];
    return [view[@"mix"] doubleValue]>.5 ? view[@"second"] : view[@"first"];
}
- (BFDict)key {
    for (BFDict k in doc[@"keys"]) if ([k[@"frame"] integerValue]==frame) return k;
    return nil;
}
- (BOOL)start:(BFDict)config {
    BFDict o=config[@"options"];
    length=[config[@"frames"] integerValue]; take=config[@"identity"];
    file=absolutePath(o[@"replay"]); moments=config[@"moments"];
    offline=[config[@"offline"] boolValue]; stream=[config[@"stream"] boolValue];
    muted=[config[@"muted"] boolValue]; square=[o[@"square"] boolValue]; clean=[o[@"clean"] boolValue];
    notes=[o[@"comments"] boolValue]; status=1; speed=1; looping=!offline; first=1; last=length;
    seenHits=[NSMutableIndexSet indexSet];
    targets=[NSMutableArray array]; past=[NSMutableArray array]; future=[NSMutableArray array];
    threads=[NSMutableArray array]; byID=[NSMutableDictionary dictionary];
    mouse=CGPointMake(-100,-100);
    if (file.length) {
        NSString *sidecar=[file stringByAppendingString:@".edit.json"];
        if ([NSFileManager.defaultManager fileExistsAtPath:sidecar]) {
            baseline=[NSData dataWithContentsOfFile:sidecar];
            doc=json(baseline);
            if (!validEdit(doc,take,length)) return [self fail:@"Invalid camera track or wrong replay in .edit.json"];
        }
    }
    if (!doc) doc=@{@"version":@1,@"take":take,@"base":neutral(@"duel"),@"in":@1,@"out":@(length),@"keys":@[]};
    saved=doc;
    NSString *camera=o[@"camera"];
    if (camera.length) {
        if (![presets() containsObject:camera]) return [self fail:@"Unknown camera preset"];
        override=withFormat(single(neutral(camera)),doc);
    }
    NSString *script=o[@"actions"];
    if (script.length) {
        actions=json([NSData dataWithContentsOfFile:script]);
        if (!array(actions) || !actions.count) return [self fail:@"Expected a JSON array of actions"];
        NSInteger prev=0;
        for (BFDict item in actions) {
            if (!dict(item) || !range(item[@"at"],prev,36000) || !word(item[@"do"]) ||
                [item[@"at"] doubleValue]!=[item[@"at"] integerValue]) return [self fail:@"Actions must be ordered by output tick"];
            prev=[item[@"at"] integerValue];
        }
    }
    autoRun=offline && !actions;
    frame=[o[@"frame"] integerValue];
    if (!frame) {
        frame=[self inFrame];
        if (!stream && !actions && !baseline) {
            // Enter on a readable proof frame. New live takes pass the last
            // displayed frame explicitly. Samples land on a contact.
            for (BFDict m in moments) {
                if (eq(m[@"kind"],@"Hit")) { frame=MIN(length,[m[@"frame"] integerValue]+3); break; }
            }
        }
    }
    [self syncNotes];
    if ([o[@"note"] length] && ![self selectThread:o[@"note"]]) return [self fail:@"Unknown comment ID"];
    if ([config[@"compose"] boolValue]) [self compose:NO];
    if (!offline) {
        previousDelegate=g2_game_window().delegate;
        g2_game_window().delegate=self;
    }
    if (!clean) {
        NSInteger w=square?1080:1600, h=square?1080:900;
        CGColorSpaceRef space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        canvas=CGBitmapContextCreate(NULL,w,h,8,w*4,space,kCGImageAlphaPremultipliedFirst|kCGBitmapByteOrder32Little);
        CGColorSpaceRelease(space);
        if (!canvas) return [self fail:@"Could not allocate the editor surface"];
        CGContextTranslateCTM(canvas,0,h);
        CGContextScaleCTM(canvas,1,-1);
    }
    return YES;
}
- (void)shutdown {
    if (!offline) g2_game_window().delegate=previousDelegate;
    [self endWriting];
    if (canvas) { CGContextRelease(canvas); canvas=NULL; }
}
- (void)remember:(BFDict)previous {
    if (!previous || [previous isEqual:doc]) return;
    if (past.count>=96) [past removeObjectAtIndex:0];
    [past addObject:previous]; [future removeAllObjects];
}
- (void)rememberChange:(BFDict)next {
    BFDict old=doc;
    doc=[next copy];
    if (!dragDoc) [self remember:old];
}
- (void)change:(BFDict)replacement {
    NSMutableDictionary *d=[doc mutableCopy];
    [d addEntriesFromDictionary:replacement];
    [self rememberChange:d];
}
- (void)history:(BOOL)redo {
    NSMutableArray *from=redo ? future : past;
    if (!from.count) { [self notice:redo ? @"Nothing to redo" : @"Nothing to undo"]; return; }
    [(redo ? past : future) addObject:doc]; doc=from.lastObject;
    [from removeLastObject]; override=nil; playing=NO;
}
- (void)place:(BFDict)camera cut:(BOOL)cut {
    NSMutableArray *keys=[doc[@"keys"] mutableCopy];
    NSUInteger i=0;
    while (i<keys.count && [keys[i][@"frame"] integerValue]<frame) i++;
    if (i<keys.count && [keys[i][@"frame"] integerValue]==frame) [keys removeObjectAtIndex:i];
    if (camera) [keys insertObject:@{@"frame":@(frame),@"rig":camera,@"cut":@(cut)} atIndex:i];
    [self change:@{@"keys":[keys copy]}];
    override=nil;
}
- (void)setRig:(BFDict)camera {
    if (!validRig(camera)) return;
    if ([doc[@"keys"] count]) [self place:camera cut:[[self key][@"cut"] boolValue]];
    else { [self change:@{@"base":camera}]; override=nil; }
}
- (BOOL)save {
    if (offline || !file.length) { [self notice:@"Open a writable replay to save"]; return NO; }
    NSString *path=[file stringByAppendingString:@".edit.json"];
    NSData *current=[NSData dataWithContentsOfFile:path];
    if ((baseline && ![baseline isEqual:current]) || (!baseline && [NSFileManager.defaultManager fileExistsAtPath:path])) {
        [self notice:@"Edit changed on disk. Reopen this take."]; return NO;
    }
    NSData *data=jsonBytes(doc);
    if (![data writeToFile:path options:NSDataWritingAtomic error:nil]) { [self notice:@"Could not save this edit"]; return NO; }
    saved=doc; baseline=data; [self notice:@"Camera and trim saved"];
    return YES;
}
- (BOOL)allowClose {
    if (movie) { [self notice:@"Finish or cancel the export first"]; return NO; }
    if (offline || (![self dirty] && !writing)) return YES;
    NSAlert *prompt=[NSAlert new];
    prompt.messageText=writing ? @"Discard the unfinished comment?" : @"Save camera and trim changes?";
    [prompt addButtonWithTitle:writing ? @"Keep writing" : @"Save"];
    [prompt addButtonWithTitle:@"Cancel"];
    [prompt addButtonWithTitle:@"Discard"];
    NSModalResponse result=[prompt runModal];
    if (result==NSAlertThirdButtonReturn) {
        if (writing) { [self endWriting]; return [self allowClose]; }
        return YES;
    }
    return !writing && result==NSAlertFirstButtonReturn && [self save];
}
- (void)seek:(NSInteger)f {
    playedFrame=NO;
    frame=MIN(length,MAX(1,f)); fraction=0; playing=NO;
    if (threadID && !writing) { threadID=nil; override=nil; scroll=0; }
    if (frame<first || frame>last) {
        NSInteger span=last-first;
        first=MAX(1,MIN(length-span,frame-span/2)); last=first+span;
    }
}
- (void)jump:(NSInteger)direction {
    NSInteger best=direction>0 ? length : 1;
    for (BFDict event in moments) {
        NSInteger f=[event[@"frame"] integerValue];
        if (direction>0 && f>frame) best=MIN(best,f);
        if (direction<0 && f<frame) best=MAX(best,f);
    }
    [self seek:best];
}
- (void)scaleTimeline:(double)ratio anchor:(double)x {
    if (length<2) return;
    double locus=first+(last-first)*x;
    NSInteger span=MIN(length-1,MAX(12,lround((last-first)*ratio)));
    first=MAX(1,MIN(length-span,lround(locus-x*span))); last=first+span;
}
- (void)toggle {
    if (threadID) { threadID=nil; override=nil; }
    if (!playing && (frame<[self inFrame] || frame>=[self outFrame])) frame=[self inFrame];
    playing=!playing; fraction=0;
}
- (BOOL)action:(BFDict)item {
    NSString *a=item[@"do"];
    if (eq(a,@"seek")) {
        if (!indexIn(item[@"frame"],length)) return NO;
        [self seek:[item[@"frame"] integerValue]];
    } else if (eq(a,@"rig")) {
        NSString *preset=item[@"preset"];
        if (!word(preset) || ![presets() containsObject:preset]) return NO;
        NSMutableDictionary *rig=[neutral(preset) mutableCopy];
        for (NSString *key in [rig allKeys]) if (item[key]) rig[key]=item[key];
        if (!validRig(rig)) return NO;
        override=withFormat(single(rig),doc);
    } else if (eq(a,@"speed")) {
        if (!range(item[@"value"],.05,4)) return NO;
        speed=[item[@"value"] doubleValue];
    } else if (eq(a,@"play")) { if (!playing) [self toggle]; }
    else if (eq(a,@"pause")) playing=NO;
    else if (eq(a,@"hideCursor")) showPointer=NO;
    else if (eq(a,@"down") || eq(a,@"up") || eq(a,@"move")) {
        if (!range(item[@"x"],0,square?1080:1600) || !range(item[@"y"],0,square?1080:900)) return NO;
        showPointer=YES;
        [self pointer:CGPointMake([item[@"x"] doubleValue],[item[@"y"] doubleValue]) phase:a];
    } else if (eq(a,@"button") && word(item[@"name"])) {
        NSString *name=item[@"name"];
        if (![@[@"play",@"back",@"next",@"earlier",@"later",@"in",@"out",@"clear",@"key",@"cut",@"delete",
                @"undo",@"redo",@"loop",@"comments",@"camera",@"compare",@"aspect",@"direct",@"zoomIn",@"zoomOut",@"reset",@"speed"] containsObject:name] &&
            ![presets() containsObject:name]) return NO;
        [self act:name];
    } else return NO;
    return YES;
}
- (NSInteger)next:(BFView *)view {
    if (status!=1) return status;
    if (movie && (movie.progress<0 || movie.progress==100)) { [self notice:movie.message]; movie=nil; }
    if (!offline && !pointerDown) {
        CGRect r=g2_game_rect();
        NSPoint p=g2_game_window().mouseLocationOutsideOfEventStream;
        if (r.size.width>0 && r.size.height>0) {
            mouse=CGPointMake((p.x-r.origin.x)*1600/r.size.width,(CGRectGetMaxY(r)-p.y)*900/r.size.height);
            NSString *current=hit(self,mouse);
            if (!eq(current,hover)) { hover=current; hoverSince=tick; }
        }
    }
    if (!offline && !g2_game_window().isKeyWindow) { playing=NO; [self releasePointer]; }
    BOOL advancing=playing;
    playedFrame=advancing || (autoRun && tick>0);
    if (autoRun && tick>0) {
        if (stream && frame>=[self outFrame]) return 0;
        frame=MIN(length,frame+1);
    } else if (playing) {
        fraction+=speed;
        while (fraction>=1) {
            fraction-=1;
            if (frame<[self outFrame]) frame++;
            else if (looping) frame=[self inFrame];
            else { playing=NO; fraction=0; break; }
        }
    }
    while (nextAction<actions.count && [actions[nextAction][@"at"] integerValue]==tick) {
        if (![self action:actions[nextAction++]]) { [self fail:@"Invalid action"]; return -1; }
    }
    if (playing && frame>last) {
        NSInteger span=last-first;
        first=MIN(frame,length-span); last=first+span;
    } else if (playing && frame<first) {
        last=frame+last-first; first=frame;
    }
    if (tick-lastPoll>=30 && !offline) [self pollNotes];
    if (writing) [self layoutInput];
    BFDict v=[self view];
    *view=(BFView){frame, !muted && (autoRun || ((advancing || playing) && speed==1)),unpack(v[@"first"]),
                   unpack(v[@"second"]),[v[@"mix"] doubleValue],!square && !clean && [v[@"square"] boolValue]};
    tick++;
    return 1;
}
