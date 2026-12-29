// Feed the real Cocoa controller without activation, desktop automation,
// synthetic OS-level keystrokes or a visible game window.
#import <Cocoa/Cocoa.h>
// Simulate one missing font during the first draw of the camera inspector.
// Only the controller in this test translation unit uses the substitute.
static BOOL missingMono=YES;
@interface NSFont (BFTest)
+ (NSFont *)bfTestMono:(CGFloat)size weight:(CGFloat)weight;
@end
@implementation NSFont (BFTest)
+ (NSFont *)bfTestMono:(CGFloat)size weight:(CGFloat)weight {
    if (missingMono && size==15) { missingMono=NO; return nil; }
    return [self monospacedSystemFontOfSize:size weight:weight];
}
@end
#define monospacedSystemFontOfSize bfTestMono
#include "../examples/bloodfall/studio.m"
#undef monospacedSystemFontOfSize
#include <assert.h>

@interface ReviewTestWindow : NSWindow
@end
@implementation ReviewTestWindow
- (BOOL)isKeyWindow { return YES; }
@end

static NSWindow *testWindow;
static BOOL (*filter)(NSEvent *,NSWindow *,CGRect);
void g2_filter_input(BOOL (*fn)(NSEvent *, NSWindow *, CGRect)) { filter=fn; }
NSWindow *g2_game_window(void) { return testWindow; }
CGRect g2_game_rect(void) { return CGRectMake(0,0,1200,675); }
BOOL g2_tool_surface(CGContextRef canvas, CGRect stage) {
    return CGBitmapContextGetWidth(canvas)==1600 && stage.size.height==648;
}
static void key(NSString *c, unsigned short code, NSEventModifierFlags flags) {
    NSEvent *e=[NSEvent keyEventWithType:NSEventTypeKeyDown location:NSZeroPoint modifierFlags:flags
                              timestamp:0 windowNumber:testWindow.windowNumber context:nil
                              characters:c charactersIgnoringModifiers:c isARepeat:NO keyCode:code];
    assert(filter(e,testWindow,g2_game_rect()));
}
static void click(double x, double y) {
    for (NSInteger i=0;i<2;i++) {
        NSEvent *e=[NSEvent mouseEventWithType:i?NSEventTypeLeftMouseUp:NSEventTypeLeftMouseDown
            location:NSMakePoint(x*.75,(900-y)*.75) modifierFlags:0 timestamp:0 windowNumber:testWindow.windowNumber
            context:nil eventNumber:i clickCount:1 pressure:1];
        assert(filter(e,testWindow,g2_game_rect()));
    }
}
static void draw(void) {
    assert([editor draw:@"JADE VIPER" rival:@"THE RONIN" hp:100 enemy:106]);
}
static uint32_t foldWord(uint32_t h, uint64_t x) {
    return (((h ^ (uint32_t)(x & 0xFFFFFFFFULL)) * 16777619U) ^ (uint32_t)(x >> 32)) * 16777619U;
}
static uint32_t foldDouble(uint32_t h, double x) {
    uint64_t bits = 0;
    if (x != 0.0) memcpy(&bits, &x, sizeof(bits));
    return foldWord(h, bits);
}
static NSString *takeIdentity(NSString *recording) {
    NSData *data = [NSData dataWithContentsOfFile:recording];
    NSDictionary *tape = data ? [NSJSONSerialization JSONObjectWithData:data options:0 error:nil] : nil;
    assert([tape isKindOfClass:[NSDictionary class]]);
    uint32_t h = foldWord(foldWord(2166136261U, [tape[@"style"] unsignedLongLongValue]),
                          [tape[@"route"] unsignedLongLongValue]);
    for (NSDictionary *row in tape[@"frames"]) {
        h = foldWord(h, [row[@"keys"] unsignedLongLongValue]);
        h = foldDouble(h, [row[@"x"] doubleValue]);
        h = foldDouble(h, [row[@"z"] doubleValue]);
        h = foldWord(h, [row[@"check"] unsignedLongLongValue]);
    }
    return [NSString stringWithFormat:@"%u", h];
}
static void openTake(NSString *recording) {
    NSDictionary *conf=@{@"options":@{@"replay":recording,@"frame":@42},@"frames":@180,@"identity":takeIdentity(recording),
        @"moments":@[@{@"kind":@"Hit",@"name":@"FANG HOOK",@"frame":@42},
                     @{@"kind":@"Grab",@"name":@"BIND",@"frame":@77},
                     @{@"kind":@"Hit",@"name":@"WHEEL THROW",@"frame":@118}]};
    NSData *s=jsonBytes(conf);
    assert(bf_begin(s.bytes,s.length)==0);
    draw();
}
int main(int argc, char **argv) {
    @autoreleasepool {
        assert(argc==5);
        [NSApplication sharedApplication];
        testWindow=[[ReviewTestWindow alloc] initWithContentRect:g2_game_rect()
                styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
        bf_install(); key(@"y",16,0); assert(bf_request()==1 && bf_request()==0);
        key(@"n",45,0); assert(bf_request()==2);
        openTake(@(argv[1]));
        assert(!missingMono);
        assert([font(15,NSFontWeightMedium,YES) isEqual:[NSFont monospacedSystemFontOfSize:15 weight:NSFontWeightMedium]]);
        BFView v={0};
        assert(bf_next(&v)==1 && v.frame==42 && v.first.preset==0);
        // Auto camera writes ordinary editable keys. Replaying a contact
        // twice counts, a scrub through adjacent frames does not.
        click(1400,153);
        assert(editor->playing && editor->frame==1 && [editor dirty]);
        assert(validEdit(editor->doc,editor->take,editor->length));
        assert([editor->doc[@"keys"] count]>=6);
        [editor seek:99]; assert(bf_next(&v)==1 && v.first.preset==2 && fabs(v.first.lift-.54)<.001);
        [editor seek:117]; draw(); [editor seek:118]; draw();
        assert(!editor->repeatedHit && editor->seenHits.count==0);
        for (NSInteger pass=0; pass<2; pass++) {
            [editor seek:117]; draw(); [editor toggle];
            assert(bf_next(&v)==1); draw();
            assert(editor->repeatedHit==(pass ? 118:0));
        }
        key(@"z",6,NSEventModifierFlagCommand); [editor seek:42]; draw();
        assert(![editor dirty] && ![editor->doc[@"keys"] count]);
        // Select the low lens and a first key through actual hit regions.
        click(1430,200); draw(); click(1220,605); draw();
        assert([editor->doc[@"keys"] count]==1);
        click(position(editor,118),841); draw();
        assert(editor->frame==118);
        key(@"3",20,0); assert([editor->doc[@"keys"] count]==2);
        key(@"z",6,NSEventModifierFlagCommand); assert([editor->doc[@"keys"] count]==1);
        key(@"z",6,NSEventModifierFlagCommand|NSEventModifierFlagShift); assert([editor->doc[@"keys"] count]==2);
        [editor seek:80];
        assert(bf_next(&v)==1 && v.frame==80 && v.first.preset==1 && v.second.preset==2 && fabs(v.mix-.5)<.00001);
        key(@"]",30,0); assert(editor->frame==118);
        [editor act:@"cut"]; [editor seek:80];
        assert(bf_next(&v)==1 && v.first.preset==1 && v.mix==0);
        [editor act:@"undo"]; [editor seek:68]; key(@"i",34,0); [editor seek:128]; key(@"o",31,0);
        key(@"s",1,NSEventModifierFlagCommand); assert(![editor dirty]);
        key(@" ",49,0); assert(bf_next(&v)==1 && v.frame==69);
        [editor seek:128]; [editor toggle]; assert(editor->frame==68);
        [editor seek:80];
        // Compose text containing non-ASCII characters, pin, reply, resolve.
        key(@"n",45,0); draw(); assert(editor->writing && editor->input && editor->notes);
        [editor->input insertText:@"Reframe the throw • 投げ" replacementRange:NSMakeRange(NSNotFound,0)];
        click(576,382);
        assert(editor->pin.count==2 && fabs([editor->pin[0] doubleValue]-.5)<.001);
        click(1456,635); draw();
        assert(!editor->writing && editor->threadID && editor->threads.count==1);
        NSString *uid=editor->threadID;
        click(1230,640); assert(editor->writing && editor->reply);
        editor->input.string=@"Try the crane angle";
        key(@"\r",36,NSEventModifierFlagCommand); draw();
        assert([editor->byID[uid][@"replies"] count]==1);
        click(1515,158); draw(); assert([editor->byID[uid][@"resolved"] boolValue]);
        [editor act:@"resolved"]; draw(); click(1300,229); draw();
        assert(editor->frame==80 && eq(editor->threadID,uid));
        [editor act:@"reopen"]; assert(![editor->byID[uid][@"resolved"] boolValue]);
        [editor seek:80]; [editor act:@"camera"]; [editor act:@"impact"];
        assert([editor selectThread:uid]); assert(bf_next(&v)==1 && v.frame==80 && v.first.preset==1 && v.mix==.5);
        draw(); click(1487,213); assert(bf_next(&v)==1 && v.first.preset==7);
        draw(); click(1487,213); assert(bf_next(&v)==1 && v.first.preset==1 && v.mix==.5);
        bf_finish(); openTake(@(argv[1]));
        assert([editor inFrame]==68 && [editor outFrame]==128 && [editor->doc[@"keys"] count]==2);
        assert([editor selectThread:uid] && [editor->byID[uid][@"replies"] count]==1);
        // Test a concurrent append discovered by the next background poll.
        NSMutableDictionary *reply=[editor->byID[uid][@"replies"][0] mutableCopy];
        reply[@"id"]=NSUUID.UUID.UUIDString; reply[@"author"]=@"Review agent";
        NSFileHandle *handle=[NSFileHandle fileHandleForWritingAtPath:[editor notesPath]];
        [handle seekToEndOfFile]; [handle writeData:jsonBytes(reply)];
        [handle writeData:[@"\n" dataUsingEncoding:NSUTF8StringEncoding]]; [handle closeFile];
        [editor act:@"camera"]; [editor seek:44];
        for (NSInteger i=0;i<32;i++) assert(bf_next(&v)==1);
        assert([editor->byID[uid][@"replies"] count]==2);
        assert(eq(uid,editor->toastThread) && editor->frame==44 && !editor->notes);
        draw(); click(576,650);
        assert(editor->notes && editor->frame==80 && eq(uid,editor->threadID));
        BFMovie *movie=[BFMovie new]; movie.game=@(argv[2]); movie.recording=@(argv[1]);
        movie.destination=@(argv[3]); movie.track=editor->doc;
        [movie run]; assert(movie.progress==100);
        [editor act:@"camera"]; draw(); click(1285,743); draw();
        assert(bf_next(&v)==1 && v.squarePreview && [editor dirty]);
        [editor act:@"undo"]; assert(bf_next(&v)==1 && !v.squarePreview && ![editor dirty]);
        [editor act:@"redo"]; assert(bf_next(&v)==1 && v.squarePreview);
        key(@"n",45,0); draw(); click(245,382); assert(!editor->pin);
        click(414,382); assert(fabs([editor->pin[0] doubleValue]-.25)<.001);
        editor->input.string=@"Keep the two swords inside the square.";
        key(@"\r",36,NSEventModifierFlagCommand);
        NSString *squareThread=editor->threadID;
        assert([editor->byID[squareThread][@"view"][@"square"] boolValue]);
        [editor act:@"camera"]; [editor act:@"undo"]; assert(![editor dirty]);
        assert([editor selectThread:squareThread] && bf_next(&v)==1 && v.squarePreview);
        [editor act:@"compare"]; assert(bf_next(&v)==1 && !v.squarePreview);
        [editor act:@"camera"]; key(@"r",15,0);
        // Cross multiple encoder chunk boundaries. A short job can fit
        // inside both queues even when muxing would stall on a long clip.
        [editor act:@"clear"]; [editor act:@"direct"];
        assert([editor inFrame]==1 && [editor outFrame]==180);
        movie=[BFMovie new]; movie.game=@(argv[2]); movie.recording=@(argv[1]);
        movie.destination=@(argv[4]); movie.track=editor->doc;
        [movie run]; assert(movie.progress==100);
        bf_finish();
        puts("Native replay controls, feedback, persistence and export passed");
    }
}
