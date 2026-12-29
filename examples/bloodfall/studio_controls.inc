- (BOOL)panel:(id)sender shouldEnableURL:(NSURL *)url {
    if (url.hasDirectoryPath) return YES;
    NSString *name=url.lastPathComponent.lowercaseString;
    return [name hasSuffix:@".json"] && ![name hasSuffix:@".edit.json"];
}
- (BOOL)windowShouldClose:(NSWindow *)sender { return [self allowClose]; }
- (void)pickTake:(NSMenuItem *)item {
    if (!item.representedObject) { [self act:@"browse"]; return; }
    if ([self allowClose]) {
        selectedFile=item.representedObject;
        status=selectedFile.absolutePath ? 2 : 3;
    }
}
- (void)chooseTake {
    NSMenu *menu=[[NSMenu alloc] initWithTitle:@"Recordings"];
    NSMenuItem *load=[menu addItemWithTitle:@"Open recording…" action:@selector(pickTake:) keyEquivalent:@"o"];
    load.target=self;
    NSString *dir=folder();
    NSArray *files=dir ? [NSFileManager.defaultManager contentsOfDirectoryAtPath:dir error:nil] : nil;
    NSInteger added=0;
    for (NSString *name in [files sortedArrayUsingSelector:@selector(compare:)].reverseObjectEnumerator) {
        if (![name hasSuffix:@".json"] || ![name containsString:@" • "] || [name hasSuffix:@".edit.json"]) continue;
        NSString *path=[dir stringByAppendingPathComponent:name];
        if (eq(path,file)) continue;
        if (added++==0) {
            [menu addItem:NSMenuItem.separatorItem];
            [menu addItemWithTitle:@"Recent fights" action:nil keyEquivalent:@""].enabled=NO;
        }
        NSString *title=name.stringByDeletingPathExtension;
        if ([NSFileManager.defaultManager fileExistsAtPath:[path stringByAppendingString:@".notes.jsonl"]])
            title=[title stringByAppendingString:@"   •   Comments"];
        NSMenuItem *recent=[menu addItemWithTitle:title action:@selector(pickTake:) keyEquivalent:@""];
        recent.target=self; recent.representedObject=path;
        if (added==6) break;
    }
    [menu addItem:NSMenuItem.separatorItem];
    NSMenuItem *group=[menu addItemWithTitle:@"Sample fights" action:nil keyEquivalent:@""];
    group.enabled=NO;
    for (NSArray *pair in @[@[@"wheel",@"Wheel Throw"],@[@"steel",@"Sky Break"],@[@"frost",@"Ice Fang"],
                             @[@"fox",@"Nine Tails"],@[@"vault",@"Falling Edge"]]) {
        NSMenuItem *item=[menu addItemWithTitle:pair[1] action:@selector(pickTake:) keyEquivalent:@""];
        item.target=self; item.representedObject=pair[0];
    }
    CGRect r=g2_game_rect();
    [menu popUpMenuPositioningItem:nil atLocation:NSMakePoint(r.origin.x+1013*r.size.width/1600,CGRectGetMaxY(r)-54*r.size.height/900)
                             inView:g2_game_window().contentView];
}
- (void)act:(NSString *)name {
    if (!name.length || status!=1) return;
    if (writing && ![@[@"submit",@"cancel",@"pin",@"clearPin",@"close"] containsObject:name]) {
        [self notice:@"Post or cancel your draft first"]; return;
    }
    if (eq(name,@"theater")) { theater=!theater; return; }
    if (theater && ![@[@"play",@"back",@"next",@"earlier",@"later",@"mute",@"speed",@"loop"] containsObject:name]) theater=NO;
    if (eq(name,@"play")) [self toggle];
    else if (eq(name,@"back")) [self seek:frame-1];
    else if (eq(name,@"next")) [self seek:frame+1];
    else if (eq(name,@"earlier")) [self jump:-1];
    else if (eq(name,@"later")) [self jump:1];
    else if (eq(name,@"loop")) looping=!looping;
    else if (eq(name,@"mute")) muted=!muted;
    else if (eq(name,@"aspect") && !threadID) {
        NSMutableDictionary *next=[doc mutableCopy];
        if ([doc[@"square"] boolValue]) [next removeObjectForKey:@"square"];
        else next[@"square"]=@YES;
        [self rememberChange:next];
        if (override) override=withFormat(@{@"first":override[@"first"],@"second":override[@"second"],@"mix":override[@"mix"]},doc);
        [self notice:[doc[@"square"] boolValue]?@"Square export   ·   1080 × 1080":@"Landscape export   ·   1600 × 900"];
    }
    else if (eq(name,@"speed")) speed=speed==1 ? 2 : speed==2 ? .25 : speed==.25 ? .5 : 1;
    else if (eq(name,@"undo") || eq(name,@"redo")) [self history:eq(name,@"redo")];
    else if (eq(name,@"in")) [self change:@{@"in":@(frame),@"out":@(MAX(frame,[self outFrame]))}];
    else if (eq(name,@"out")) [self change:@{@"in":@(MIN(frame,[self inFrame])),@"out":@(frame)}];
    else if (eq(name,@"clear")) [self change:@{@"in":@1,@"out":@(length)}];
    else if (eq(name,@"zoomIn") || eq(name,@"zoomOut")) {
        [self scaleTimeline:eq(name,@"zoomIn")?.5:2 anchor:bound((double)(frame-first)/MAX(last-first,1),0,1)];
    } else if (eq(name,@"fit")) { first=1; last=length; }
    else if ([name hasPrefix:@"jump:"]) [self seek:[[name substringFromIndex:5] integerValue]];
    else if (eq(name,@"direct")) {
        notes=NO; override=nil;
        [self change:@{@"keys":directTrack(doc,moments)}];
        [self seek:[self inFrame]];
        if ([self outFrame]>[self inFrame]) [self toggle];
    } else if (eq(name,@"key")) {
        playing=NO;
        [self place:[self rig] cut:[[self key][@"cut"] boolValue]];
        [self notice:@"Camera key saved at this frame"];
    } else if (eq(name,@"cut") && [self key]) {
        [self place:[self rig] cut:![[self key][@"cut"] boolValue]];
    } else if (eq(name,@"delete") && [self key]) { [self place:nil cut:NO]; }
    else if (eq(name,@"reset") || [presets() containsObject:name]) {
        [self setRig:neutral(eq(name,@"reset")?[self rig][@"preset"]:name)];
    } else if (eq(name,@"camera") || eq(name,@"comments")) {
        notes=eq(name,@"comments"); scroll=0;
        if (notes) { playing=NO; [self syncNotes]; }
        else if (threadID) { threadID=nil; override=nil; }
    } else if (eq(name,@"compare") && threadID) {
        override=override ? nil : byID[threadID][@"view"];
        [self notice:override?@"View saved with the comment":@"Current edit at the same frame"];
    } else if (eq(name,@"new")) { [self compose:NO]; }
    else if (eq(name,@"reply")) { [self compose:YES]; }
    else if (eq(name,@"submit")) {
        if ([self post:reply?@"reply":@"comment" text:input.string]) [self endWriting];
    } else if (eq(name,@"resolve") || eq(name,@"reopen")) {
        if ([self post:name text:@""]) { threadID=nil; override=nil; scroll=0; }
    } else if (eq(name,@"pin")) { placePin=YES; [self notice:@"Click a point in the shot"]; }
    else if (eq(name,@"clearPin")) { pin=nil; placePin=YES; }
    else if (eq(name,@"cancel")) [self endWriting];
    else if ([name hasPrefix:@"thread:"]) [self selectThread:[name substringFromIndex:7]];
    else if (eq(name,@"list") || eq(name,@"resolved") || eq(name,@"active")) {
        if (!eq(name,@"list")) resolved=eq(name,@"resolved");
        threadID=nil; override=nil; scroll=0;
    } else if (eq(name,@"copy") && !offline) [self copyContext];
    else if (eq(name,@"folder") && !offline && file.length) [NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:@[[NSURL fileURLWithPath:file]]];
    else if (eq(name,@"save")) [self save];
    else if (eq(name,@"export") && !offline) [self startExport];
    else if (eq(name,@"open") && !offline) { playing=NO; [self chooseTake]; }
    else if (eq(name,@"browse") && !offline) {
        playing=NO;
        NSOpenPanel *panel=NSOpenPanel.openPanel;
        panel.title=@"Open Bloodfall replay";
        panel.directoryURL=[NSURL fileURLWithPath:file.length ? file.stringByDeletingLastPathComponent : folder()];
        panel.allowsMultipleSelection=NO;
        panel.delegate=(id<NSOpenSavePanelDelegate>)self;
        if ([panel runModal]==NSModalResponseOK && [self allowClose]) {
            selectedFile=panel.URL.path; status=2;
        }
    } else if (eq(name,@"close") && !offline && [self allowClose]) status=0;
}
- (void)releasePointer {
    if (dragDoc) [self remember:dragDoc];
    drag=nil; dragDoc=nil; dragRig=nil; pointerDown=NO;
}
- (void)pointer:(CGPoint)p phase:(NSString *)phase {
    mouse=p;
    if (eq(phase,@"down")) {
        [self releasePointer]; pointerDown=YES; origin=p;
        NSString *name=hit(self,p);
        if (theater) { [self toggle]; return; }
        if (!name && CGRectContainsPoint(stageRect(self),p) && !square) {
            if (writing && !reply) {
                CGRect s=stageRect(self);
                pin=@[@((p.x-s.origin.x)/s.size.width),@((p.y-s.origin.y)/s.size.height)];
                placePin=NO; [g2_game_window() makeFirstResponder:input]; return;
            }
            if (!writing && !notes) name=@"orbitDrag";
        }
        if (!writing && ([name hasPrefix:@"slide:"] || eq(name,@"orbitDrag") || eq(name,@"seek") ||
                         eq(name,@"trimIn") || eq(name,@"trimOut"))) {
            drag=name; dragRig=[self rig]; dragDoc=doc; playing=NO;
        } else [self act:name];
    }
    if (drag) {
        NSInteger f=timeAt(self,p.x);
        if (eq(drag,@"seek")) [self seek:f];
        else if (eq(drag,@"trimIn") || eq(drag,@"trimOut")) {
            BOOL start=eq(drag,@"trimIn");
            f=start ? MIN(f,[self outFrame]) : MAX(f,[self inFrame]);
            [self seek:f]; [self change:@{(start?@"in":@"out"):@(f)}];
        } else {
            NSMutableDictionary *r=[dragRig mutableCopy];
            if (eq(drag,@"orbitDrag")) {
                double dx=p.x-origin.x,dy=p.y-origin.y;
                if (!offline && (NSEvent.modifierFlags & NSEventModifierFlagOption)) {
                    r[@"pan"]=@(bound([r[@"pan"] doubleValue]-dx*.005,-3,3));
                    r[@"lift"]=@(bound([r[@"lift"] doubleValue]+dy*.005,-2,2));
                } else {
                    r[@"yaw"]=@(bound([r[@"yaw"] doubleValue]-dx*.28,-360,360));
                    r[@"pitch"]=@(bound([r[@"pitch"] doubleValue]+dy*.19,-90,90));
                }
            } else {
                NSString *field=[drag substringFromIndex:6];
                double k=bound((p.x-1275)/200,0,1);
                r[field]=@(eq(field,@"yaw")?720*k-360:eq(field,@"pitch")?180*k-90:eq(field,@"zoom")?.45+2.55*k:120*k-60);
            }
            if (![r isEqual:dragRig] || ![doc isEqual:dragDoc]) [self setRig:r];
        }
    }
    if (eq(phase,@"up")) [self releasePointer];
}
- (BOOL)event:(NSEvent *)e window:(NSWindow *)window rect:(CGRect)rect {
    if (e.window && e.window!=window) return NO;
    if (e.type==NSEventTypeKeyDown || e.type==NSEventTypeKeyUp) {
        BOOL cmd=(e.modifierFlags & NSEventModifierFlagCommand)!=0;
        BOOL shift=(e.modifierFlags & NSEventModifierFlagShift)!=0;
        if (e.type==NSEventTypeKeyUp) {
            if (writing) [NSApp sendEvent:e];
            return YES;
        }
        if (cmd && (e.keyCode==12 || e.keyCode==13)) {
            if (![self allowClose]) return YES;
            return NO;
        }
        if (writing) {
            if (cmd && (e.keyCode==36 || e.keyCode==76)) [self act:@"submit"];
            else if (cmd && e.keyCode==9) [input pasteAsPlainText:nil];
            else if (cmd && e.keyCode==8) [input copy:nil];
            else if (cmd && e.keyCode==7) [input cut:nil];
            else if (cmd && e.keyCode==0) [input selectAll:nil];
            else if (cmd && e.keyCode==6) { if (shift) [input.undoManager redo]; else [input.undoManager undo]; }
            else [NSApp sendEvent:e];
            return YES;
        }
        if (e.isARepeat && e.keyCode!=123 && e.keyCode!=124) return YES;
        NSString *c=e.charactersIgnoringModifiers.lowercaseString;
        if (cmd) {
            if (eq(c,@"s")) [self act:@"save"];
            if (eq(c,@"z")) [self act:shift?@"redo":@"undo"];
            if (eq(c,@"o")) [self act:@"browse"];
            if (eq(c,@"e")) [self act:@"export"];
            return YES;
        }
        if (e.keyCode==123 || e.keyCode==124) [self seek:frame+(e.keyCode==123?-1:1)*(shift?10:1)];
        else if (e.keyCode==53) [self act:theater?@"theater":threadID?@"list":@"close"];
        else if (e.keyCode==115) [self seek:[self inFrame]];
        else if (e.keyCode==119) [self seek:[self outFrame]];
        else if (e.keyCode==51 || e.keyCode==117) [self act:@"delete"];
        else if (eq(c,@"f")) [window toggleFullScreen:nil];
        else if (c.integerValue>=1 && c.integerValue<=8) [self act:presets()[c.integerValue-1]];
        else [self act:@{@" ":@"play",@"p":@"play",@"i":@"in",@"o":@"out",@"k":@"key",@"l":@"loop",@"m":@"mute",
            @"[":@"earlier",@"]":@"later",@"n":@"new",@"h":@"theater",@"y":@"close",@"c":notes?@"camera":@"comments",
            @"-":@"zoomOut",@"=":@"zoomIn",@"+":@"zoomIn",@"0":@"fit",@"s":@"speed",@"x":@"delete",
            @"r":@"aspect",@"a":@"direct"}[c ?: @""]];
        return YES;
    }
    BOOL click=e.type==NSEventTypeLeftMouseDown;
    BOOL move=e.type==NSEventTypeLeftMouseDragged;
    BOOL up=e.type==NSEventTypeLeftMouseUp;
    BOOL wheel=e.type==NSEventTypeScrollWheel;
    if (!(click || up || move || wheel) || rect.size.width<=0 || rect.size.height<=0) return NO;
    if (writing && NSPointInRect(e.locationInWindow,box.frame)) { [NSApp sendEvent:e]; return YES; }
    if (!NSPointInRect(e.locationInWindow,rect) && !pointerDown) return NO;
    CGPoint p=CGPointMake((e.locationInWindow.x-rect.origin.x)*1600/rect.size.width,
                         (CGRectGetMaxY(rect)-e.locationInWindow.y)*900/rect.size.height);
    if (wheel) {
        CGFloat dz=e.scrollingDeltaY*(e.hasPreciseScrollingDeltas?1:13);
        if (notes && p.x>=1152 && p.y<706) scroll=bound(scroll-dz,0,scrollLimit);
        else if (!writing && p.y>=779) [self scaleTimeline:exp(-dz*.009) anchor:bound((p.x-142)/1424,0,1)];
        else if (!writing && !notes && CGRectContainsPoint(stageRect(self),p)) {
            NSMutableDictionary *r=[[self rig] mutableCopy];
            r[@"zoom"]=@(bound([r[@"zoom"] doubleValue]*exp(dz*.0035),.45,3));
            [self setRig:r];
        }
    } else [self pointer:p phase:click?@"down":up?@"up":@"move"];
    return YES;
}
