#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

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
static NSWindow *window;
static CAMetalLayer *layer;
static NSString *capture;
static NSString *shaderPath, *lastSource;
static double nextShaderCheck;
static double nextFrame;
static unsigned held;
static const MTLPixelFormat format = MTLPixelFormatBGRA8Unorm;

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
    if ([vs isEqualToString:@"world"]) {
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

static int setup(uint64_t w, uint64_t h, NSString *shader, NSString *path) {
    if (!w || !h || w > 8192 || h > 8192 || w*h > 16777216)
        return report(@"invalid render target size");
    gpu = MTLCreateSystemDefaultDevice();
    queue = [gpu newCommandQueue];
    if (!queue) return report(@"Metal unavailable");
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
    if (path.length) {
        capture = path;
        d.storageMode = MTLStorageModeShared;
        output = [gpu newTextureWithDescriptor:d];
        return output ? 0 : report(@"capture allocation failed");
    }
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    [NSApp finishLaunching];
    window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,w,h)
        styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable
        backing:NSBackingStoreBuffered defer:NO];
    window.releasedWhenClosed = NO;
    window.title = @"Game2D • Metal";
    layer = [CAMetalLayer layer];
    layer.device = gpu;
    layer.pixelFormat = format;
    layer.drawableSize = CGSizeMake(w,h);
    window.contentView.wantsLayer = YES;
    window.contentView.layer = layer;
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

unsigned g2_poll(void) {
    @autoreleasepool {
        if (capture) return 0;
        refreshShader();
        unsigned keys = 0;
        double delay = nextFrame - CACurrentMediaTime();
        if (delay > 0) [NSThread sleepForTimeInterval:delay];
        nextFrame = MAX(nextFrame + 1.0/60, CACurrentMediaTime());
        NSEvent *event;
        while ((event = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate distantPast]
                         inMode:NSDefaultRunLoopMode dequeue:YES])) {
            BOOL down = event.type == NSEventTypeKeyDown;
            if (down || event.type == NSEventTypeKeyUp) {
                unsigned bit = 0;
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

int g2_draw(const void *tris, size_t count, const float *data, size_t len) {
    @autoreleasepool {
        if (!gpu || len < 16 || len > 272 || data[0] != scene.width || data[1] != scene.height ||
            !(data[12] >= 0 && data[12] <= 16 && data[13] >= 0 && data[13] <= 32 && data[14] >= 0 && data[14] <= 16) ||
            len != 16 + 4*((int)data[12]+(int)data[13]+(int)data[14])) return report(@"invalid frame uniforms");
        id<CAMetalDrawable> drawable = [layer nextDrawable];
        id<MTLTexture> target = output ?: drawable.texture;
        if (!target) return report(@"drawable unavailable");
        id<MTLCommandBuffer> cmd = [queue commandBuffer];
        if (!cmd) return report(@"command queue unavailable");
        id<MTLRenderCommandEncoder> enc = begin(cmd,scene,world);
        if (count) {
            id<MTLBuffer> vertices = [gpu newBufferWithBytes:tris length:count*64 options:MTLResourceStorageModeShared];
            if (!vertices) { [enc endEncoding]; return report(@"vertex allocation failed"); }
            [enc setVertexBuffer:vertices offset:0 atIndex:0];
            [enc setVertexBytes:data length:16 atIndex:1];
            [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:count*3];
        }
        [enc endEncoding];
        filterPass(cmd,bright,scene,ping,data,len,0,0);
        filterPass(cmd,blur,ping,pong,data,len,1,0);
        filterPass(cmd,blur,pong,ping,data,len,0,1);
        filterPass(cmd,composite,scene,target,data,len,0,0);
        if (drawable) [cmd presentDrawable:drawable];
        [cmd commit];
        if (!capture) return 0;
        [cmd waitUntilCompleted];
        if (cmd.error) return report(cmd.error.localizedDescription);
        return saveFrame();
    }
}
