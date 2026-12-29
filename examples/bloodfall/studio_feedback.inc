// A locked, append-only log lets a reviewer and the running game share
// one take without overwriting each other's replies or camera edits.
- (NSString *)notesPath { return [file stringByAppendingString:@".notes.jsonl"]; }
- (BOOL)applyEvent:(BFDict)event seen:(NSMutableSet *)seen {
    if (!dict(event) || ![event[@"v"] isEqual:@1] || ![event[@"take"] isEqual:take] ||
        !word(event[@"id"]) || ![event[@"id"] length] || [event[@"id"] length]>80 || [seen containsObject:event[@"id"]] ||
        !word(event[@"author"]) || ![event[@"author"] length] || [event[@"author"] length]>96 ||
        !word(event[@"created"]) || !word(event[@"type"]) || !word(event[@"text"]) || [event[@"text"] length]>4000) return NO;
    NSString *kind=event[@"type"];
    if (eq(kind,@"comment") || eq(kind,@"reply")) {
        if (![[event[@"text"] stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet] length]) return NO;
    }
    if (eq(kind,@"comment")) {
        if (!indexIn(event[@"frame"],length) || !validView(event[@"view"])) return NO;
        NSArray *point=event[@"pin"];
        if (point && (!array(point) || point.count!=2 || !range(point[0],0,1) || !range(point[1],0,1))) return NO;
        NSMutableDictionary *thread=[event mutableCopy];
        thread[@"resolved"]=@NO;
        thread[@"replies"]=[NSMutableArray array];
        thread[@"number"]=@(threads.count+1);
        [threads addObject:thread]; byID[event[@"id"]]=thread;
    } else {
        if (!word(event[@"parent"])) return NO;
        NSMutableDictionary *thread=byID[event[@"parent"]];
        if (!thread) return NO;
        if (eq(kind,@"reply")) [thread[@"replies"] addObject:event];
        else if (eq(kind,@"resolve") || eq(kind,@"reopen")) thread[@"resolved"]=@(eq(kind,@"resolve"));
        else return NO;
    }
    [seen addObject:event[@"id"]];
    return YES;
}
- (void)syncNotes {
    lastPoll=tick;
    if (!file.length) return;
    NSString *path=[self notesPath];
    int fd=open(path.fileSystemRepresentation,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if (fd<0 && errno!=ENOENT) { corrupt=YES; return; }
    NSData *data=nil;
    if (fd>=0) {
        struct stat st;
        if (fstat(fd,&st)!=0 || !S_ISREG(st.st_mode) || st.st_size>8388608) { close(fd); corrupt=YES; return; }
        if (flock(fd,LOCK_SH|LOCK_NB)!=0) { close(fd); return; }
        NSFileHandle *handle=[[NSFileHandle alloc] initWithFileDescriptor:fd closeOnDealloc:NO];
        NSError *err=nil;
        data=[handle readDataToEndOfFileAndReturnError:&err];
        flock(fd,LOCK_UN); close(fd);
        if (err) { corrupt=YES; return; }
        if (!corrupt && [lastNotes isEqual:data]) return;
    }
    lastNotes=data;
    [threads removeAllObjects]; [byID removeAllObjects]; corrupt=NO;
    NSString *rows=data.length ? [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] : @"";
    if (!rows || (rows.length && ![rows hasSuffix:@"\n"])) corrupt=YES;
    NSMutableSet *seen=[NSMutableSet set];
    for (NSString *row in [rows componentsSeparatedByString:@"\n"]) {
        if (!row.length) continue;
        BFDict event=json([row dataUsingEncoding:NSUTF8StringEncoding]);
        if (![self applyEvent:event seen:seen]) corrupt=YES;
    }
    if (threadID && !byID[threadID]) {
        if (reply) [self endWriting];
        threadID=nil; override=nil; scroll=0;
    }
}
// A reply should be visible even when the camera inspector is open.
// Only external appends trigger the banner. Never move a playhead or
// take focus away from a draft on a polling tick.
- (void)pollNotes {
    NSUInteger offset=lastNotes.length;
    [self syncNotes];
    if (corrupt || lastNotes.length<=offset) return;
    NSData *added=[lastNotes subdataWithRange:NSMakeRange(offset,lastNotes.length-offset)];
    NSString *body=[[NSString alloc] initWithData:added encoding:NSUTF8StringEncoding];
    for (NSString *row in [body componentsSeparatedByString:@"\n"].reverseObjectEnumerator) {
        if (!row.length) continue;
        BFDict event=json([row dataUsingEncoding:NSUTF8StringEncoding]);
        NSString *uid=event[@"parent"] ?: event[@"id"];
        if (!uid || !byID[uid]) return;
        NSString *verb=@{@"comment":@"commented", @"reply":@"replied", @"resolve":@"resolved a comment",
                         @"reopen":@"reopened a comment"}[event[@"type"]];
        NSString *author=event[@"author"];
        if (author.length>29) author=[author substringToIndex:29];
        [self notice:[NSString stringWithFormat:@"%@ %@ on frame %@%@",author,verb,byID[uid][@"frame"],
                     writing?@"":@"    ·    View"]];
        toastUntil=tick+300;
        if (!writing) toastThread=uid;
        if (eq(uid,threadID) && !writing && eq(event[@"type"],@"reply")) scroll=1000000;
        break;
    }
}
- (BOOL)selectThread:(NSString *)uid {
    BFDict thread=byID[uid];
    if (!thread) return NO;
    [self seek:[thread[@"frame"] integerValue]];
    notes=YES; threadID=uid; scroll=0; toastThread=nil; toastUntil=0;
    override=thread[@"view"];
    resolved=[thread[@"resolved"] boolValue];
    return YES;
}
- (BOOL)post:(NSString *)kind text:(NSString *)textValue {
    if (offline || !file.length) return NO;
    BOOL root=eq(kind,@"comment");
    NSString *body=[textValue stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    if ((root || eq(kind,@"reply")) && (!body.length || body.length>4000)) {
        [self notice:@"Use between 1 and 4,000 characters"]; return NO;
    }
    [self syncNotes];
    if (corrupt || (!root && (!threadID || !byID[threadID]))) {
        [self notice:@"Check the feedback file before posting"]; return NO;
    }
    NSString *uid=NSUUID.UUID.UUIDString.lowercaseString;
    NSMutableDictionary *event=[@{@"v":@1,@"take":take,@"id":uid,@"author":@"Player",
        @"created":[[NSISO8601DateFormatter new] stringFromDate:NSDate.date],@"type":kind,@"text":body} mutableCopy];
    if (root) { event[@"frame"]=@(frame); event[@"view"]=[self view]; if (pin) event[@"pin"]=pin; }
    else event[@"parent"]=threadID;
    NSMutableData *row=[jsonBytes(event) mutableCopy]; [row appendBytes:"\n" length:1];
    NSString *path=[self notesPath];
    int fd=open(path.fileSystemRepresentation,O_CREAT|O_NOFOLLOW|O_RDWR|O_APPEND|O_NONBLOCK,0600);
    if (fd<0) { [self notice:@"Feedback file is not writable"]; return NO; }
    struct stat st;
    BOOL ok=flock(fd,LOCK_EX|LOCK_NB)==0 && fstat(fd,&st)==0 && S_ISREG(st.st_mode) &&
        st.st_size+row.length<=8388608 && st.st_size==lastNotes.length;
    if (ok) {
        ok=write(fd,row.bytes,row.length)==(ssize_t)row.length;
        if (!ok) ftruncate(fd,st.st_size);
        else fsync(fd);
    }
    flock(fd,LOCK_UN); close(fd);
    if (!ok) { [self notice:@"Feedback changed or is busy. Try again."]; return NO; }
    [self syncNotes];
    if (root) [self selectThread:uid];
    if (eq(kind,@"reply")) scroll=1000000;
    [self notice:root ? @"Comment saved with this camera" : eq(kind,@"reply") ? @"Reply posted" :
                 eq(kind,@"resolve") ? @"Comment resolved" : @"Comment reopened"];
    return YES;
}
- (CGRect)boxRect { return CGRectMake(1182,reply?421:297,383,reply?127:247); }
- (void)layoutInput {
    if (!input) return;
    CGRect window=g2_game_rect(), r=[self boxRect];
    double k=window.size.width/1600;
    box.frame=CGRectMake(window.origin.x+r.origin.x*k,CGRectGetMaxY(window)-CGRectGetMaxY(r)*k,r.size.width*k,r.size.height*k);
    input.minSize=box.contentSize;
    input.textContainer.containerSize=NSMakeSize(box.contentSize.width,CGFLOAT_MAX);
    input.font=font(MAX(11,18*k),NSFontWeightRegular,NO);
    input.textContainerInset=NSMakeSize(8*k,10*k);
}
- (void)compose:(BOOL)asReply {
    if (offline || writing || !g2_game_window() || (asReply && !threadID)) return;
    if (corrupt || !file.length) { [self notice:@"Check the replay folder before posting"]; return; }
    notes=YES; playing=NO; writing=YES; reply=asReply; pin=nil; placePin=!reply;
    if (!asReply) { threadID=nil; resolved=NO; }
    scroll=0;
    box=[[NSScrollView alloc] initWithFrame:NSMakeRect(0,0,320,120)];
    box.hasVerticalScroller=YES; box.autohidesScrollers=YES;
    box.scrollerStyle=NSScrollerStyleOverlay; box.borderType=NSNoBorder;
    input=[[NSTextView alloc] initWithFrame:box.bounds];
    input.delegate=self; input.richText=NO; input.allowsUndo=YES;
    input.automaticQuoteSubstitutionEnabled=NO; input.automaticDashSubstitutionEnabled=NO;
    input.backgroundColor=color(Raised); input.textColor=color(Paper); input.insertionPointColor=color(Ochre);
    input.verticallyResizable=YES; input.horizontallyResizable=NO;
    input.maxSize=NSMakeSize(CGFLOAT_MAX,CGFLOAT_MAX);
    input.autoresizingMask=NSViewWidthSizable; input.textContainer.widthTracksTextView=YES;
    box.documentView=input;
    [g2_game_window().contentView addSubview:box]; [self layoutInput];
    [g2_game_window() makeFirstResponder:input];
}
- (BOOL)textView:(NSTextView *)view doCommandBySelector:(SEL)selector {
    if (selector==@selector(cancelOperation:)) { [self endWriting]; return YES; }
    if (selector==@selector(insertNewline:) && !(NSEvent.modifierFlags & NSEventModifierFlagShift)) {
        [self act:@"submit"]; return YES;
    }
    return NO;
}
- (void)endWriting {
    if (!writing) return;
    input.delegate=nil;
    [box removeFromSuperview]; box=nil; input=nil;
    [g2_game_window() makeFirstResponder:g2_game_window().contentView];
    writing=NO; reply=NO; placePin=NO; pin=nil; scroll=0;
}
- (void)copyContext {
    NSString *helper=@"scripts/bloodfall-review.py";
    NSString *nearApp=[NSBundle.mainBundle.bundlePath.stringByDeletingLastPathComponent
                       stringByAppendingPathComponent:@"bloodfall-review.py"];
    if ([NSFileManager.defaultManager fileExistsAtPath:nearApp]) helper=nearApp;
    NSMutableDictionary *ctx=[@{@"game":@"Bloodfall",@"replay":file,@"frame":@(frame),@"take":take,
        @"view":[self view],@"feedback":[self notesPath],@"fps":@60,
        @"reviewTool":helper,@"contacts":moments,
        @"request":threadID ? @"Inspect this Bloodfall frame and reply in the selected thread using the local review tool."
                            : @"Review this Bloodfall replay and leave frame-specific feedback using the local review tool."} mutableCopy];
    if (threadID) ctx[@"thread"]=byID[threadID];
    NSString *value=[[NSString alloc] initWithData:jsonBytes(ctx) encoding:NSUTF8StringEncoding];
    [NSPasteboard.generalPasteboard clearContents];
    [NSPasteboard.generalPasteboard setString:value forType:NSPasteboardTypeString];
    [self notice:@"Replay path, frame and camera copied"];
}
- (void)markers {
    CGRect r=stageRect(self);
    BFDict current=[self view];
    for (BFDict t in threads) {
        if (writing && !reply) break;
        if ([t[@"frame"] integerValue]!=frame || !t[@"pin"] || ![t[@"view"] isEqual:current] ||
            (threadID && !eq(threadID,t[@"id"])) || (!threadID && [t[@"resolved"] boolValue]!=resolved)) continue;
        CGPoint p=CGPointMake(r.origin.x+[t[@"pin"][0] doubleValue]*r.size.width,r.origin.y+[t[@"pin"][1] doubleValue]*r.size.height);
        drawPin(p,[t[@"number"] integerValue],eq(t[@"id"],threadID));
        target(self,[@"thread:" stringByAppendingString:t[@"id"]],CGRectMake(p.x-18,p.y-18,36,36));
    }
    if (writing && pin) drawPin(CGPointMake(r.origin.x+[pin[0] doubleValue]*r.size.width,r.origin.y+[pin[1] doubleValue]*r.size.height),0,YES);
}
- (void)notesPanel {
    CGFloat x=1182,w=383;
    if (writing && !reply) {
        left(@"New comment",x,165,w,23,Paper);
        mono(frameLabel(frame),x,208,120,18,Ochre);
        label(cameraTitle([self rig][@"preset"]),x+122,208,245,17,Dim);
        label(pin?@"Pinned to the shot":@"Click the shot to add a pin",x,257,w,17,Paper);
        if (pin) button(self,@"clearPin",@"Remove",nil,CGRectMake(1475,239,90,36),15,Dim,Raised,YES);
    } else if (threadID) {
        BFDict t=byID[threadID];
        button(self,@"list",@"All comments",@"chevron.left",CGRectMake(1169,141,171,38),16,Paper,0,YES);
        if (!writing) {
            BOOL done=[t[@"resolved"] boolValue];
            button(self,done?@"reopen":@"resolve",done?@"Reopen":@"Resolve",done?@"arrow.uturn.backward":@"checkmark.circle",
                CGRectMake(1433,141,132,38),16,Jade,Raised,!corrupt);
        }
        mono(frameLabel(frame),x,211,91,17,Ochre);
        BFDict current=[self view];
        BOOL different=![shotAt(doc,frame) isEqual:t[@"view"]];
        NSString *title=cameraTitle(current[@"first"][@"preset"]);
        if ([current[@"mix"] doubleValue]>0) title=[NSString stringWithFormat:@"%@ → %@",title,cameraTitle(current[@"second"][@"preset"])];
        label(title,x+90,211,different?163:244,16,Dim);
        if (different) button(self,@"compare",override?@"View edit":@"View original",nil,CGRectMake(1440,194,125,34),15,Paper,Raised,!writing);
        else if (t[@"pin"]) icon(@"mappin",1549,211,16,Ochre);
    } else {
        button(self,@"active",@"Open",nil,CGRectMake(x,143,78,37),16,resolved?Dim:Paper,resolved?0:Raised,YES);
        button(self,@"resolved",@"Resolved",nil,CGRectMake(x+81,143,107,37),16,resolved?Paper:Dim,resolved?Raised:0,YES);
        button(self,@"new",@"Comment",@"plus",CGRectMake(1414,143,151,37),16,Paper,Active,!corrupt);
    }
    if (threadID || !writing) {
        CGFloat top=threadID?238:203, bottom=writing?397:592;
        CGRect clip=CGRectMake(1154,top,443,bottom-top);
        [NSGraphicsContext saveGraphicsState]; NSRectClip(clip);
        NSArray *list=threads;
        if (threadID) {
            BFDict root=byID[threadID];
            list=[@[root] arrayByAddingObjectsFromArray:root[@"replies"]];
        }
        CGFloat y=top-scroll;
        NSInteger visible=0;
        for (BFDict t in list) {
            if (!threadID && [t[@"resolved"] boolValue]!=resolved) continue;
            CGFloat bodyH=paragraph(t[@"text"],CGRectMake(x,y+47,w,10000),17,Paper,NO);
            if (!threadID) bodyH=MIN(bodyH,72);
            CGFloat itemH=bodyH+67+(!threadID && [t[@"replies"] count]?27:0);
            if (y+itemH>=top && y<bottom) {
                if (!threadID) {
                    CGRect r=CGRectIntersection(CGRectMake(x-15,y,w+30,itemH),clip);
                    if (CGRectContainsPoint(r,mouse)) fill(r,Raised,1,6);
                    target(self,[@"thread:" stringByAppendingString:t[@"id"]],r);
                }
                if (!threadID) {
                    NSString *where=frameLabel([t[@"frame"] integerValue]);
                    mono(where,x,y+22,97,16,Ochre);
                    left(t[@"author"],x+105,y+22,235,17,Paper);
                    if (t[@"pin"]) icon(@"mappin",1549,y+22,16,Ochre);
                } else {
                    left(t[@"author"],x,y+21,208,17,Paper);
                    NSString *time=t[@"created"];
                    if (time.length>=16) time=[[time substringToIndex:16] stringByReplacingOccurrencesOfString:@"T" withString:@" "];
                    text(time,x+188,y+21,194,14,NSFontWeightMedium,Dim,YES,NSTextAlignmentRight);
                }
                paragraph(t[@"text"],CGRectMake(x,y+44,w,bodyH+1),17,Paper,YES);
                if (!threadID && [t[@"replies"] count]) {
                    NSUInteger n=[t[@"replies"] count];
                    label([NSString stringWithFormat:@"%lu %@",n,n==1?@"reply":@"replies"],x,y+itemH-22,235,15,Jade);
                }
                rect(x,y+itemH-1,w,1,Rule);
            }
            visible++; y+=itemH;
        }
        if (!visible) {
            icon(@"bubble.left.and.bubble.right",1376,307,31,Dim);
            center(resolved?@"No resolved comments":@"Review a frame",CGRectMake(x,347,w,38),21,NSFontWeightSemibold,Paper);
            center(resolved?@"Resolved threads will appear here.":@"Press N to comment on the current shot.",CGRectMake(x,389,w,32),16,NSFontWeightRegular,Dim);
            if (!resolved) center(@"You can pin a point on the image.",CGRectMake(x,416,w,32),16,NSFontWeightRegular,Dim);
        }
        [NSGraphicsContext restoreGraphicsState];
        scrollLimit=MAX(0,ceil(y+scroll-bottom)); scroll=MIN(scrollLimit,scroll);
        if (scrollLimit>0) {
            double ratio=(bottom-top)/(bottom-top+scrollLimit);
            fill(CGRectMake(1588,top+ratio*scroll,4,ratio*(bottom-top)),Soft,1,2);
        }
    }
    if (writing) {
        fill(CGRectInset([self boxRect],-2,-2),Ochre,1,3);
        label(@"Return to post   ·   Shift + Return for a new line",x,580,w,15,Dim);
        button(self,@"cancel",@"Cancel",nil,CGRectMake(x,614,122,43),17,Paper,Raised,YES);
        button(self,@"submit",reply?@"Post reply":@"Post comment",@"arrow.up",CGRectMake(1363,614,202,43),17,Paper,Active,YES);
    } else {
        rect(x,599,w,1,Rule);
        if (threadID) button(self,@"reply",@"Reply",@"arrowshape.turn.up.left",CGRectMake(x,621,129,42),16,Paper,Active,!corrupt);
        else button(self,@"folder",@"Folder",@"folder",CGRectMake(x,621,129,42),16,Paper,Raised,YES);
        button(self,@"copy",@"Copy for agent",@"doc.on.doc",CGRectMake(1354,621,211,42),16,Paper,Raised,YES);
    }
    if (corrupt) label(@"Feedback file needs attention",x,682,w,15,PaleRed);
}
