// Replay Editor for the native Bloodfall example. AppKit handles text input
// and draws one premultiplied surface, consumed by the ordinary Metal pass.
// Neither UI events nor editor camera transforms go to the simulation.
#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#import <AVFoundation/AVFoundation.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

extern void g2_filter_input(BOOL (*)(NSEvent *, NSWindow *, CGRect));
extern NSWindow *g2_game_window(void);
extern CGRect g2_game_rect(void);
extern BOOL g2_tool_surface(CGContextRef canvas, CGRect rect);

// Matches Rig and StudioFrame in camera.blood.
typedef struct {
    uint64_t preset;
    double yaw, pitch, zoom, roll, pan, lift;
} BFRig;
typedef struct { uint64_t frame, audio; BFRig first, second; double mix; uint64_t squarePreview; } BFView;
_Static_assert(sizeof(BFView)==144,"studio ABI");
typedef NSDictionary<NSString *,id> *BFDict;
static NSString *str(const char *s, size_t n) {
    return n ? [[NSString alloc] initWithBytes:s length:n encoding:NSUTF8StringEncoding] : @"";
}
static BOOL word(id v) { return [v isKindOfClass:NSString.class]; }
static BOOL dict(id v) { return [v isKindOfClass:NSDictionary.class]; }
static BOOL array(id v) { return [v isKindOfClass:NSArray.class]; }
static BOOL number(id v) { return [v isKindOfClass:NSNumber.class] && isfinite([v doubleValue]); }
static BOOL eq(NSString *a, NSString *b) { return [a isEqualToString:b]; }
static double bound(double x, double lo, double hi) { return fmin(hi,fmax(lo,x)); }
static BOOL range(id v,double lo,double hi) { return number(v) && [v doubleValue]>=lo && [v doubleValue]<=hi; }
static BOOL indexIn(id value,NSInteger n) {
    return range(value,1,n) && [value doubleValue]==[value integerValue];
}
static id json(NSData *data) {
    return data.length ? [NSJSONSerialization JSONObjectWithData:data options:0 error:nil] : nil;
}
static NSData *jsonBytes(id value) {
    return [NSJSONSerialization dataWithJSONObject:value options:NSJSONWritingSortedKeys error:nil];
}
static NSString *absolutePath(NSString *p) {
    if (!p.length) return @"";
    if (!p.absolutePath) p=[NSFileManager.defaultManager.currentDirectoryPath stringByAppendingPathComponent:p];
    return p.stringByStandardizingPath;
}
static NSString *folder(void) {
    NSFileManager *fm=NSFileManager.defaultManager;
    NSString *base=[fm URLsForDirectory:NSApplicationSupportDirectory inDomains:NSUserDomainMask].firstObject.path;
    NSString *p=[base stringByAppendingPathComponent:@"Bloodfall/Replays"];
    return [fm createDirectoryAtPath:p withIntermediateDirectories:YES attributes:nil error:nil] ? p : nil;
}

static NSArray *presets(void) {
    return @[@"duel",@"blade",@"crane",@"orbit",@"reverse",@"shoulder",@"overhead",@"impact"];
}
static NSString *cameraTitle(NSString *name) {
    return eq(name,@"blade") ? @"Low blade" : name.capitalizedString;
}
static BFDict neutral(NSString *preset) {
    return @{@"preset":preset,@"yaw":@0,@"pitch":@0,@"zoom":@1,@"roll":@0,@"pan":@0,@"lift":@0};
}
static BOOL validRig(BFDict r) {
    return dict(r) && word(r[@"preset"]) && [presets() containsObject:r[@"preset"]] &&
        range(r[@"yaw"],-360,360) && range(r[@"pitch"],-90,90) && range(r[@"roll"],-60,60) &&
        range(r[@"zoom"],0.45,3.0) && range(r[@"pan"],-3,3) && range(r[@"lift"],-2,2);
}
static BFRig unpack(BFDict r) {
    return (BFRig){[presets() indexOfObject:r[@"preset"]],[r[@"yaw"] doubleValue],[r[@"pitch"] doubleValue],
        [r[@"zoom"] doubleValue],[r[@"roll"] doubleValue],[r[@"pan"] doubleValue],[r[@"lift"] doubleValue]};
}
static BFDict single(BFDict rig) { return @{@"first":rig,@"second":rig,@"mix":@0}; }
// Omission is the original landscape format, including on v1 comments.
static BFDict withFormat(BFDict view, BFDict edit) {
    if (![edit[@"square"] boolValue]) return view;
    return @{@"first":view[@"first"],@"second":view[@"second"],@"mix":view[@"mix"],@"square":@YES};
}
static BOOL validFormat(BFDict d) {
    return !d[@"square"] || [d[@"square"] isEqual:@YES] || [d[@"square"] isEqual:@NO];
}
static BOOL validView(BFDict view) {
    return dict(view) && validFormat(view) && validRig(view[@"first"]) && validRig(view[@"second"]) && range(view[@"mix"],0,1);
}
static NSString *clockLabel(NSInteger frame) {
    NSInteger t=MAX(0,frame-1);
    return [NSString stringWithFormat:@"%02ld:%02ld:%02ld",t/3600,t/60%60,t%60];
}
static NSString *frameLabel(NSInteger f) { return [NSString stringWithFormat:@"F %04ld",f]; }
static BOOL validEdit(BFDict doc, NSString *take, NSInteger n) {
    if (!dict(doc) || !validFormat(doc) || ![doc[@"version"] isEqual:@1] || ![doc[@"take"] isEqual:take] ||
        !indexIn(doc[@"in"],n) || !indexIn(doc[@"out"],n) ||
        [doc[@"in"] integerValue]>[doc[@"out"] integerValue] || !validRig(doc[@"base"]) ||
        !array(doc[@"keys"]) || [doc[@"keys"] count]>n) return NO;
    NSInteger prior=0;
    for (BFDict key in doc[@"keys"]) {
        if (!dict(key) || !indexIn(key[@"frame"],n) || [key[@"frame"] integerValue]<=prior ||
            !validRig(key[@"rig"]) || !range(key[@"cut"],0,1)) return NO;
        prior=[key[@"frame"] integerValue];
    }
    return YES;
}
static BFDict cameraAt(BFDict doc, NSInteger f) {
    BFDict prev=nil;
    for (BFDict key in doc[@"keys"]) {
        NSInteger at=[key[@"frame"] integerValue];
        if (at==f) return single(key[@"rig"]);
        if (at>f) {
            if (!prev || [key[@"cut"] boolValue]) return single(prev ? prev[@"rig"] : doc[@"base"]);
            NSInteger from=[prev[@"frame"] integerValue];
            double t=(double)(f-from)/(at-from);
            return @{@"first":prev[@"rig"],@"second":key[@"rig"],@"mix":@(t*t*(3-2*t))};
        }
        prev=key;
    }
    return single(prev ? prev[@"rig"] : doc[@"base"]);
}
static BFDict shotAt(BFDict doc, NSInteger f) { return withFormat(cameraAt(doc,f),doc); }

#include "studio_movie.inc"
#include "studio_director.inc"

@interface BFStudio : NSObject <NSTextViewDelegate, NSWindowDelegate> {
@public
    BFMovie *movie;
    __weak id<NSWindowDelegate> previousDelegate;
    BOOL theater;
    NSMutableIndexSet *seenHits;
    NSInteger priorFrame, repeatedHit;
    BOOL playedFrame;
    NSInteger hoverSince;
    NSString *file, *take, *selectedFile;
    NSInteger length, frame, tick, status, first, last, toastUntil;
    BOOL offline, stream, square, clean, playing, looping, muted, autoRun, showPointer, pointerDown;
    double speed, fraction;
    CGPoint mouse, origin;
    NSString *drag, *toast, *hover;
    BFDict doc, saved, override, dragRig, dragDoc;
    NSData *baseline, *lastNotes;
    NSMutableArray *past, *future, *targets;
    NSArray *moments, *actions;
    NSUInteger nextAction;
    CGContextRef canvas;
    BOOL notes, resolved, writing, reply, corrupt, placePin;
    NSInteger scroll, scrollLimit, lastPoll;
    NSMutableArray *threads;
    NSMutableDictionary *byID;
    NSString *threadID, *toastThread;
    NSArray *pin;
    NSScrollView *box;
    NSTextView *input;
}
- (BOOL)start:(BFDict)config;
- (BFDict)view;
- (void)shutdown;
- (NSInteger)next:(BFView *)view;
- (BOOL)draw:(NSString *)a rival:(NSString *)b hp:(NSInteger)hp enemy:(NSInteger)enemy;
- (BOOL)event:(NSEvent *)event window:(NSWindow *)window rect:(CGRect)rect;
- (void)act:(NSString *)name;
- (void)pointer:(CGPoint)p phase:(NSString *)phase;
- (void)releasePointer;
- (void)notice:(NSString *)text;
- (void)seek:(NSInteger)f;
- (void)compose:(BOOL)asReply;
- (void)endWriting;
- (void)syncNotes;
- (void)pollNotes;
- (void)copyContext;
- (void)notesPanel;
- (void)markers;
- (BOOL)post:(NSString *)kind text:(NSString *)text;
- (BOOL)selectThread:(NSString *)uid;
- (void)layoutInput;
- (void)startExport;
@end

static BFStudio *editor;
static NSString *nextFile;
static uint32_t request;
static BOOL intercept(NSEvent *e, NSWindow *w, CGRect rect) {
    if (editor) return [editor event:e window:w rect:rect];
    if (e.type!=NSEventTypeKeyDown || (e.modifierFlags & (NSEventModifierFlagCommand|NSEventModifierFlagControl))) return NO;
    if (e.keyCode!=16 && e.keyCode!=45) return NO; // Y and N
    if (!e.isARepeat) request = e.keyCode==45 ? 2 : 1;
    return YES;
}
void bf_install(void) { g2_filter_input(intercept); request=0; }
uint32_t bf_request(void) { uint32_t value=request; request=0; return value; }

uint64_t bf_location(uint32_t kind, const char *label, size_t n, char *out, size_t cap) {
    @autoreleasepool {
        NSString *path=nextFile;
        if (kind<2) {
            NSString *dir=folder();
            if (!dir.length) return 0;
            NSString *name=str(label,n);
            if (kind==1) {
                NSDateFormatter *fmt=[NSDateFormatter new];
                fmt.locale=[NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
                fmt.dateFormat=@"yyyy-MM-dd HH.mm.ss";
                name=[NSString stringWithFormat:@"%@ • %@ %@",[fmt stringFromDate:NSDate.date],
                      name.capitalizedString,[NSUUID.UUID.UUIDString substringToIndex:6]];
            } else {
                name=@{@"wheel":@"Wheel Throw",@"steel":@"Crossed Steel",@"frost":@"Ice Fang",
                       @"fox":@"Nine Tails",@"vault":@"Falling Edge"}[name] ?: @"Practice";
            }
            path=[dir stringByAppendingPathComponent:[name stringByAppendingString:@".json"]];
        }
        NSData *bytes=[path dataUsingEncoding:NSUTF8StringEncoding];
        if (bytes.length>cap) return 0;
        [bytes getBytes:out length:bytes.length];
        return bytes.length;
    }
}
int bf_begin(const char *bytes, size_t n) {
    @autoreleasepool {
        BFDict config=json([NSData dataWithBytes:bytes length:n]);
        if (!config || editor) return -1;
        editor=[BFStudio new];
        if (![editor start:config]) { [editor shutdown]; editor=nil; return -1; }
        return 0;
    }
}
int bf_next(BFView *view) { @autoreleasepool { return (int)[editor next:view]; } }
int bf_paint(const char *a,size_t n,const char *b,size_t m,uint64_t hp,uint64_t enemy) {
    @autoreleasepool { return [editor draw:str(a,n) rival:str(b,m) hp:hp enemy:enemy] ? 0 : -1; }
}
void bf_finish(void) {
    @autoreleasepool {
        nextFile=editor ? editor->selectedFile : nil;
        [editor shutdown];
        editor=nil;
        if (g2_game_window()) bf_install();
    }
}
void bf_alert(const char *message,size_t n) {
    @autoreleasepool {
        if (!g2_game_window()) return;
        NSAlert *alert=[NSAlert new];
        alert.messageText=@"Replay unavailable";
        alert.informativeText=str(message,n);
        [alert runModal];
    }
}

#include "studio_drawing.inc"
@implementation BFStudio
#include "studio_transport.inc"
#include "studio_feedback.inc"
#include "studio_controls.inc"
#include "studio_layout.inc"
#include "studio_export.inc"
@end
