// An editable first cut built from contacts in the verified recording.
// Frames outside the trim keep their authored keys. There is no separate
// runtime camera mode, so manual edits, comments and export see one track.
static NSArray *directTrack(BFDict edit, NSArray *moments) {
    NSInteger a=[edit[@"in"] integerValue], b=[edit[@"out"] integerValue];
    NSMutableArray *keys=[NSMutableArray array];
    for (BFDict k in edit[@"keys"]) if ([k[@"frame"] integerValue]<a) [keys addObject:k];

    __block NSInteger last=a-60;
    __block NSInteger shot=0;
    void (^at)(NSInteger,NSString *,double,double,double,double,double,BOOL)=
    ^(NSInteger f, NSString *name, double yaw,double pitch,double zoom,double roll,double lift,BOOL cut) {
        if (f<a || f>b || f-last<8) return;
        BFDict rig=@{@"preset":name,@"yaw":@(yaw),@"pitch":@(pitch),@"zoom":@(zoom),
                     @"roll":@(roll),@"lift":@(lift),@"pan":@0};
        [keys addObject:@{@"frame":@(f),@"cut":@(cut && keys.count>0),@"rig":rig}];
        last=f;
    };
    at(a,@"duel",-26,6,.96,3,.03,YES);
    for (NSUInteger i=0;i<moments.count;i++) {
        BFDict m=moments[i];
        NSInteger f=[m[@"frame"] integerValue];
        if (f<a || f>b || f<last) continue;
        NSString *kind=m[@"kind"], *name=m[@"name"];
        NSInteger next=i+1<moments.count ? [moments[i+1][@"frame"] integerValue] : b+60;
        // Hold the axis through a flurry. Save the largest move for the
        // contact that ends it. Long approaches can take a clean cut.
        if (f-last>88) at(f-48,@"duel",shot%2?-28:28,6,.95,0,0,YES);
        if (eq(kind,@"Grab") && next-f>=32 && next-f<=55 && i+1<moments.count &&
            eq(moments[i+1][@"name"],@"WHEEL THROW")) {
            at(f+6,@"blade",-4,4,.92,2,0,NO);
            at(next-19,@"crane",-30,-25,.88,-7,.54,NO);
            at(next,@"crane",3,0,1.13,-3,0,NO);
            NSInteger following=i+2<moments.count ? [moments[i+2][@"frame"] integerValue] : b+60;
            if (following-next>45) at(MIN(b,next+35),@"crane",-70,-38,1.22,-2,-.19,NO);
            i++; shot++;
        } else if (eq(kind,@"Parry")) {
            at(f-10,@"duel",34,6,1.05,-6,0,f-last>=46);
            at(f+6,@"duel",4,-7,1.19,0,.07,NO);
            if (next-f>39) at(MIN(b,f+32),@"duel",-42,7,1.02,6,-.05,NO);
            shot++;
        } else if (eq(kind,@"Round")) {
            at(f,@"crane",-23,-12,.96,0,0,YES);
            shot++;
        } else if (eq(kind,@"KO")) {
            at(f,@"duel",-6,0,1.06,4,-.08,NO);
            at(MIN(b,f+53),@"crane",6,-19,1.04,-5,-.05,NO);
            shot++;
        } else if (eq(name,@"SKY BREAK")) {
            at(f+5,@"duel",-12,9,.93,3,-.36,NO);
            shot++;
        } else if (eq(name,@"FALLING EDGE")) {
            at(f-26,@"duel",-31,31,1.02,8,.08,f-last>=50);
            at(f+4,@"duel",3,-15,1.1,-3,-.06,NO);
            if (next-f>42) at(MIN(b,f+39),@"duel",28,16,1.03,-6,-.14,NO);
            shot++;
        } else if (eq(name,@"FANG HOOK")) {
            at(f+4,@"duel",0,0,1,0,0,NO);
            shot++;
        } else if (eq(kind,@"Hit") && (f-last>=25 || next-f>38)) {
            switch (shot%4) {
                case 0: at(f,@"duel",19,-10,1.03,4,0,NO); break;
                case 1: at(f,@"duel",-26,15,1,-2,-.03,NO); break;
                case 2: at(f,@"blade",30,8,.98,-4,0,f-last>48); break;
                default: at(f,@"crane",-21,-16,1.04,3,.15,NO); break;
            }
            shot++;
        }
    }
    if (b-last>=21) at(b,@"duel",shot%2?-16:16,6,.98,-3,0,NO);
    for (BFDict k in edit[@"keys"]) if ([k[@"frame"] integerValue]>b) [keys addObject:k];
    return [keys copy];
}
