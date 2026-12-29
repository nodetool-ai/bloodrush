#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#include "stream.inc"

#define MSL(...) #__VA_ARGS__
static const char *source = "#include <metal_stdlib>\n"
#include "passes.inc"
;
#undef MSL

// One renderer per process, owned by the main thread.
static id<MTLDevice> gpu;
static id<MTLCommandQueue> queue;
static id<MTLRenderPipelineState> world, bright, blur, composite;
static id<MTLTexture> scene, ping, pong, output;
static id<MTLRenderPipelineState> sprites;
static id<MTLTexture> images[8];
static NSWindow *window;
static CAMetalLayer *layer;
static NSString *capture;
static NSString *shaderPath, *lastSource;
static double nextShaderCheck;
static double nextFrame;
static unsigned held;
static BOOL hasEventPoint;
static NSPoint eventPoint;
static const MTLPixelFormat format = MTLPixelFormatBGRA8Unorm;

// Let a bundled game resolve its read-only assets without changing the
// process working directory or the meaning of command-line output paths.
uint64_t g2_resources(char *out, size_t capacity) {
    @autoreleasepool {
        NSBundle *bundle = NSBundle.mainBundle;
        if (![bundle.bundlePath.pathExtension isEqualToString:@"app"]) return 0;
        NSData *bytes = [bundle.resourcePath dataUsingEncoding:NSUTF8StringEncoding];
        if (bytes.length > capacity) return 0;
        [bytes getBytes:out length:bytes.length];
        return bytes.length;
    }
}

static int report(NSString *reason) {
    fprintf(stderr, "game2d.metal: %s\n", reason.UTF8String ?: "unknown error");
    return 1;
}

static id<MTLRenderPipelineState> pipeline(id<MTLLibrary> lib, NSString *vs, NSString *fs) {
    MTLRenderPipelineDescriptor *desc = [MTLRenderPipelineDescriptor new];
    desc.vertexFunction = [lib newFunctionWithName:vs];
    desc.fragmentFunction = [lib newFunctionWithName:fs];
    MTLRenderPipelineColorAttachmentDescriptor *color = desc.colorAttachments[0];
    color.pixelFormat = format;
    if ([vs isEqualToString:@"world"] || [vs isEqualToString:@"spriteVertex"]) {
        color.blendingEnabled = YES;
        color.sourceRGBBlendFactor = color.sourceAlphaBlendFactor = MTLBlendFactorOne;
        color.destinationRGBBlendFactor = color.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
    }
    NSError *error = nil;
    id<MTLRenderPipelineState> state = [gpu newRenderPipelineStateWithDescriptor:desc error:&error];
    if (!state) report(error.localizedDescription);
    return state;
}

void g2_close(void) {
    @autoreleasepool {
        held = 0;
        stopAudio();
        sprites = nil;
        for (int i=0;i<8;i++) images[i] = nil;
        [window close];
        window = nil;
        layer = nil;
        capture = nil;
        shaderPath = lastSource = nil;
        nextShaderCheck = 0;
        scene = ping = pong = output = nil;
        world = bright = blur = composite = nil;
        queue = nil;
        gpu = nil;
    }
}

static NSString *pathString(const char *p, size_t n) {
    return [[NSString alloc] initWithBytes:p length:n encoding:NSUTF8StringEncoding];
}

// A failed compile must leave the entire previous pass chain usable.
static int replacePipelines(NSString *code) {
    NSError *error = nil;
    NSString *program = [NSString stringWithFormat:@"%s\n#line 1 \"custom.metal\"\n%@", source, code];
    id<MTLLibrary> lib = [gpu newLibraryWithSource:program options:nil error:&error];
    if (!lib) return report(error.localizedDescription);
    id<MTLRenderPipelineState> w = pipeline(lib, @"world", @"paint");
    id<MTLRenderPipelineState> b = pipeline(lib, @"screen", @"bright");
    id<MTLRenderPipelineState> h = pipeline(lib, @"screen", @"blur");
    id<MTLRenderPipelineState> c = pipeline(lib, @"screen", @"composite");
    if (!w || !b || !h || !c) return 1;
    id<MTLRenderPipelineState> sp = nil;
    if ([lib.functionNames containsObject:@"spriteVertex"]) {
        sp = pipeline(lib, @"spriteVertex", @"spriteFragment");
        if (!sp) return 1;
    } else if (sprites) return report(@"missing spriteVertex");
    sprites = sp;
    world = w;
    bright = b;
    blur = h;
    composite = c;
    return 0;
}

static void refreshShader(void) {
    if (!shaderPath.length || CACurrentMediaTime() < nextShaderCheck) return;
    nextShaderCheck = CACurrentMediaTime() + 0.25;
    NSString *code = [NSString stringWithContentsOfFile:shaderPath encoding:NSUTF8StringEncoding error:NULL];
    if (!code || [code isEqualToString:lastSource]) return;
    lastSource = code;
    if (replacePipelines(code)) report(@"keeping previous shader");
    else fprintf(stderr, "game2d.metal: shader reloaded\n");
}

static int setup2d(uint64_t w, uint64_t h, NSString *shader) {
    NSString *code = @"float3 customShader(float3 c, float2 uv, float t, Image scene){return c;}";
    NSError *error = nil;
    if (shader.length) {
        code = [NSString stringWithContentsOfFile:shader encoding:NSUTF8StringEncoding error:&error];
        if (!code) return report(error.localizedDescription);
    }
    if (replacePipelines(code)) return 1;
    shaderPath = shader;
    lastSource = code;

    MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format
        width:w height:h mipmapped:NO];
    d.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    d.storageMode = MTLStorageModePrivate;
    scene = [gpu newTextureWithDescriptor:d];
    ping = [gpu newTextureWithDescriptor:d];
    pong = [gpu newTextureWithDescriptor:d];
    if (!scene || !ping || !pong) return report(@"render target allocation failed");
    return 0;
}

static int setup(uint64_t w, uint64_t h, NSString *shader, NSString *path) {
    if (!w || !h || w > 8192 || h > 8192 || w*h > 16777216)
        return report(@"invalid render target size");
    gpu = MTLCreateSystemDefaultDevice();
    queue = [gpu newCommandQueue];
    if (!queue) return report(@"Metal unavailable");
    if (setup2d(w,h,shader)) return 1;
    if (path.length) {
        capture = path;
        MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format
            width:w height:h mipmapped:NO];
        d.usage = MTLTextureUsageRenderTarget;
        d.storageMode = MTLStorageModeShared;
        output = [gpu newTextureWithDescriptor:d];
        return output ? 0 : report(@"capture allocation failed");
    }
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    [NSApp finishLaunching];
    NSRect visible = NSScreen.mainScreen.visibleFrame;
    BOOL resizable = sprites != nil;
    double fit = resizable ? MIN(1, MIN(visible.size.width*0.88/w, (visible.size.height-60)*0.90/h)) : 1;
    window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,w*fit,h*fit)
        styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable
        backing:NSBackingStoreBuffered defer:NO];
    if (resizable) {
        window.styleMask |= NSWindowStyleMaskResizable;
        window.contentAspectRatio = NSMakeSize(w,h);
        window.contentMinSize = NSMakeSize(480,480.0*h/w);
    }
    window.releasedWhenClosed = NO;
    window.title = @"Game2D • Metal";
    layer = [CAMetalLayer layer];
    layer.device = gpu;
    layer.pixelFormat = format;
    layer.drawableSize = CGSizeMake(w,h);
    window.contentView.wantsLayer = YES;
    if (resizable) {
        window.contentView.layer.backgroundColor = NSColor.blackColor.CGColor;
        layer.frame = window.contentView.bounds;
        [window.contentView.layer addSublayer:layer];
    } else window.contentView.layer = layer;
    [window center];
    [window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    nextFrame = CACurrentMediaTime();
    return 0;
}

int g2_open(uint64_t w, uint64_t h, const char *s, size_t n, const char *p, size_t m) {
    @autoreleasepool {
        if (gpu || ![NSThread isMainThread]) return report(@"open once on main thread");
        NSString *shader = pathString(s,n), *path = pathString(p,m);
        if ((n && !shader) || (m && !path)) return report(@"invalid UTF-8 path");
        int status = setup(w,h,shader,path);
        if (status) g2_close();
        return status;
    }
}

void g2_title(const char *text, size_t len) {
    @autoreleasepool {
        if (window) window.title = pathString(text,len) ?: @"Game2D";
    }
}

unsigned g2_pointer(void) {
    @autoreleasepool {
        NSPoint p = hasEventPoint ? eventPoint : [window mouseLocationOutsideOfEventStream];
        NSRect rect = layer.frame;
        NSSize s = rect.size;
        p.x -= rect.origin.x;
        p.y -= rect.origin.y;
        if (!s.width || !s.height) return 0;
        unsigned x = 65535*MAX(0, MIN(1,p.x/s.width));
        unsigned y = 65535*MAX(0, MIN(1,1-p.y/s.height));
        return x | (y<<16);
    }
}

unsigned g2_poll(void) {
    @autoreleasepool {
        if (capture) return 0;
        refreshShader();
        unsigned keys = 0;
        hasEventPoint = NO;
        BOOL resizable = sprites != nil;
        if (resizable) {
            NSSize v = window.contentView.bounds.size;
            id<MTLTexture> frame = scene;
            CGFloat fit = MIN(v.width/frame.width,v.height/frame.height);
            CGFloat w = frame.width*fit, h = frame.height*fit;
            CGRect rect = CGRectMake((v.width-w)/2,(v.height-h)/2,w,h);
            if (!CGRectEqualToRect(rect,layer.frame)) {
                [CATransaction begin];
                [CATransaction setDisableActions:YES];
                layer.frame = rect;
                [CATransaction commit];
            }
        }
        double delay = nextFrame - CACurrentMediaTime();
        if (delay > 0) [NSThread sleepForTimeInterval:delay];
        nextFrame = MAX(nextFrame + 1.0/60, CACurrentMediaTime());
        NSEvent *event;
        while ((event = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate distantPast]
                         inMode:NSDefaultRunLoopMode dequeue:YES])) {
            if (sprites && event.type == NSEventTypeLeftMouseDown && event.window == window &&
                NSPointInRect(event.locationInWindow, layer.frame)) {
                held |= 512;
                keys |= 512;
            }
            // Prefer the actual release location over a later sample, especially
            // when the user has already started lining up the next stroke.
            if (sprites && (held & 512) && event.window == window &&
                (event.type == NSEventTypeLeftMouseUp || event.type == NSEventTypeLeftMouseDragged ||
                 event.type == NSEventTypeLeftMouseDown)) {
                eventPoint = event.locationInWindow;
                hasEventPoint = YES;
            }
            if (event.type == NSEventTypeLeftMouseUp) held &= ~512u;
            BOOL down = event.type == NSEventTypeKeyDown;
            if (down || event.type == NSEventTypeKeyUp) {
                unsigned bit = 0;
                if (resizable && down && (event.modifierFlags & NSEventModifierFlagCommand) &&
                    (event.keyCode == 12 || event.keyCode == 13)) return 1;
                if (resizable && !(event.modifierFlags & NSEventModifierFlagCommand)) {
                    if (sprites && event.keyCode == 49) bit = 1024;
                    if (down && !event.isARepeat && event.keyCode == 35) keys |= 2048;
                    if (sprites && down && !event.isARepeat && event.keyCode == 46) keys |= 4096;
                    if (down && !event.isARepeat && event.keyCode == 3) [window toggleFullScreen:nil];
                }
                switch (event.keyCode) {
                    case 123: bit = 4; break;
                    case 124: bit = 8; break;
                    case 125: bit = 16; break;
                    case 0: bit = 64; break;
                    case 2: bit = 128; break;
                    case 1: bit = 256; break;
                    case 53: if (down) return 1; break;
                    case 15: if (down && !event.isARepeat) keys |= 2; break;
                    case 13: case 126: case 49:
                        if (down && !event.isARepeat) keys |= 32;
                        break;
                    default: [NSApp sendEvent:event];
                }
                if (down) held |= bit;
                else held &= ~bit;
            } else [NSApp sendEvent:event];
            if (!window.isKeyWindow) held = 0;
        }
        if (!window.isKeyWindow || (keys & 2)) held = 0;
        [NSApp updateWindows];
        if (resizable && !window.isKeyWindow) keys |= 8192;
        return window.visible ? (keys | held) : 1;
    }
}

static id<MTLRenderCommandEncoder> begin(id<MTLCommandBuffer> cmd, id<MTLTexture> target,
                                         id<MTLRenderPipelineState> state) {
    MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = target;
    pass.colorAttachments[0].loadAction = MTLLoadActionClear;
    pass.colorAttachments[0].clearColor = MTLClearColorMake(0.03,0.04,0.09,1);
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    id<MTLRenderCommandEncoder> enc = [cmd renderCommandEncoderWithDescriptor:pass];
    [enc setRenderPipelineState:state];
    return enc;
}

static void filterPass(id<MTLCommandBuffer> cmd, id<MTLRenderPipelineState> state,
                       id<MTLTexture> src, id<MTLTexture> dst, const float *data, size_t len,
                       float x, float y) {
    id<MTLRenderCommandEncoder> enc = begin(cmd,dst,state);
    [enc setFragmentTexture:src atIndex:0];
    if (state == composite) [enc setFragmentTexture:ping atIndex:1];
    [enc setFragmentBytes:data length:len*sizeof(float) atIndex:0];
    float axis[] = {x,y};
    if (state == blur) [enc setFragmentBytes:axis length:sizeof(axis) atIndex:1];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [enc endEncoding];
}

static int saveFrame(void) {
    NSUInteger w = output.width, h = output.height;
    // A dash as the capture path streams tightly packed BGRA frames to ffmpeg.
    if ([capture isEqualToString:@"-"]) {
        NSMutableData *bytes = [NSMutableData dataWithLength:w*h*4];
        [output getBytes:bytes.mutableBytes bytesPerRow:w*4 fromRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0];
        return fwrite(bytes.bytes, w*h*4, 1, stdout) == 1 ? 0 : report(@"stream write failed");
    }
    NSBitmapImageRep *image = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
        pixelsWide:w pixelsHigh:h bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES
        isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:w*4 bitsPerPixel:32];
    if (!image) return report(@"bitmap allocation failed");
    unsigned char *p = image.bitmapData;
    [output getBytes:p bytesPerRow:w*4 fromRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0];
    for (NSUInteger i=0;i<w*h*4;i+=4) {
        unsigned char b = p[i]; p[i] = p[i+2]; p[i+2] = b;
    }
    NSData *png = [image representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    return [png writeToFile:capture atomically:YES] ? 0 : report(@"PNG write failed");
}

static int finishFrame(id<MTLCommandBuffer> cmd, id<CAMetalDrawable> drawable) {
    if (drawable) [cmd presentDrawable:drawable];
    [cmd commit];
    if (!capture) return 0;
    [cmd waitUntilCompleted];
    if (cmd.error) return report(cmd.error.localizedDescription);
    return saveFrame();
}

int g2_texture(uint32_t slot, const char *path, size_t len) {
    @autoreleasepool {
        if (!gpu || slot >= 8) return report(@"invalid texture slot");
        NSImage *img = [[NSImage alloc] initWithContentsOfFile:pathString(path,len)];
        CGImageRef ref = [img CGImageForProposedRect:NULL context:nil hints:nil];
        if (!ref) return report(@"cannot load texture");
        size_t w = CGImageGetWidth(ref), h = CGImageGetHeight(ref);
        if (!w || !h || w>8192 || h>8192) return report(@"invalid texture size");
        CGColorSpaceRef rgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGContextRef ctx = CGBitmapContextCreate(NULL,w,h,8,w*4,rgb,kCGImageAlphaPremultipliedLast|kCGBitmapByteOrder32Big);
        CGColorSpaceRelease(rgb);
        if (!ctx) return report(@"bitmap allocation failed");
        CGContextDrawImage(ctx, CGRectMake(0,0,w,h), ref);
        MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
            width:w height:h mipmapped:YES];
        d.usage = MTLTextureUsageShaderRead;
        id<MTLTexture> tex = [gpu newTextureWithDescriptor:d];
        [tex replaceRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0 withBytes:CGBitmapContextGetData(ctx) bytesPerRow:w*4];
        CGContextRelease(ctx);
        if (!tex) return report(@"texture allocation failed");
        id<MTLCommandBuffer> cmd = [queue commandBuffer];
        id<MTLBlitCommandEncoder> blit = [cmd blitCommandEncoder];
        [blit generateMipmapsForTexture:tex];
        [blit endEncoding];
        [cmd commit];
        images[slot] = tex;
        return 0;
    }
}

static int draw(const void *tris, size_t count, const float *data, size_t len, BOOL instanced) {
    @autoreleasepool {
        if (!scene || len < 16 || len > 272 || data[0] != scene.width || data[1] != scene.height ||
            !(data[12] >= 0 && data[12] <= 16 && data[13] >= 0 && data[13] <= 32 && data[14] >= 0 && data[14] <= 16) ||
            len != 16 + 4*((int)data[12]+(int)data[13]+(int)data[14])) return report(@"invalid frame uniforms");
        if (instanced && (!sprites || !images[0])) return report(@"missing sprite shader or texture");
        id<CAMetalDrawable> drawable = [layer nextDrawable];
        id<MTLTexture> target = output ?: drawable.texture;
        if (!target) return report(@"drawable unavailable");
        id<MTLCommandBuffer> cmd = [queue commandBuffer];
        if (!cmd) return report(@"command queue unavailable");
        id<MTLRenderCommandEncoder> enc = begin(cmd,scene,instanced ? sprites : world);
        if (count) {
            id<MTLBuffer> vertices = [gpu newBufferWithBytes:tris length:count*64 options:MTLResourceStorageModeShared];
            if (!vertices) { [enc endEncoding]; return report(@"vertex allocation failed"); }
            [enc setVertexBuffer:vertices offset:0 atIndex:0];
            [enc setVertexBytes:data length:instanced ? len*sizeof(float) : 16 atIndex:1];
            if (instanced) {
                [enc setFragmentBytes:data length:len*sizeof(float) atIndex:0];
                for (int i=0;i<8;i++) [enc setFragmentTexture:images[i] ?: images[0] atIndex:i];
                [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6 instanceCount:count];
            } else [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:count*3];
        }
        [enc endEncoding];
        filterPass(cmd,bright,scene,ping,data,len,0,0);
        filterPass(cmd,blur,ping,pong,data,len,1,0);
        filterPass(cmd,blur,pong,ping,data,len,0,1);
        filterPass(cmd,composite,scene,target,data,len,0,0);
        return finishFrame(cmd,drawable);
    }
}

int g2_draw(const void *tris, size_t count, const float *data, size_t len) {
    return draw(tris,count,data,len,NO);
}

int g2_sprites(const float *records, size_t n, const float *data, size_t len) {
    if (n%16) return report(@"incomplete instance");
    return draw(records,n/16,data,len,YES);
}
