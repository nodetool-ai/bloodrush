// macOS platform bridge for the WebGPU + SDL3 renderer.
// Provides CAMetalLayer WGPUSurface creation, Cocoa app-bundle resource lookup,
// and the native Bloodfall replay editor hooks (g2_filter_input, g2_game_window,
// g2_game_rect, g2_tool_surface).
#import <Cocoa/Cocoa.h>
#import <QuartzCore/CAMetalLayer.h>
#import <QuartzCore/CATransaction.h>

#include <SDL3/SDL.h>
#include <webgpu/webgpu.h>
#include <webgpu/wgpu.h>

typedef BOOL (*G2InputFilter)(NSEvent *, NSWindow *, CGRect);
static G2InputFilter inputFilter;
static id inputMonitor;
static CAMetalLayer *cocoaLayer;
static NSWindow *cocoaWindow;

static WGPUSurface platformCreateSurface(WGPUInstance inst, SDL_Window *win, uint32_t w, uint32_t h);
static void platformUpdateSurfaceLayout(SDL_Window *win, uint32_t targetW, uint32_t targetH, bool resizable);
static void platformDestroySurfaceResources(void);
static uint64_t platformResourcesPath(char *out, size_t capacity);

#include "wgpu_host.inc"

static WGPUSurface platformCreateSurface(WGPUInstance inst, SDL_Window *win, uint32_t w, uint32_t h) {
    @autoreleasepool {
        cocoaWindow = (__bridge NSWindow *)SDL_GetPointerProperty(
            SDL_GetWindowProperties(win), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, NULL);
        if (!cocoaWindow) return NULL;
        NSView *cv = cocoaWindow.contentView;
        CALayer *host = [CALayer layer];
        host.backgroundColor = NSColor.blackColor.CGColor;
        host.frame = cv.bounds;
        cocoaLayer = [CAMetalLayer layer];
        cocoaLayer.drawableSize = CGSizeMake(w, h);
        cocoaLayer.frame = cv.bounds;
        [host addSublayer:cocoaLayer];
        cv.layer = host;
        cv.wantsLayer = YES;
        [NSApp activateIgnoringOtherApps:YES];

        WGPUSurfaceSourceMetalLayer src = WGPU_SURFACE_SOURCE_METAL_LAYER_INIT;
        src.layer = (__bridge void *)cocoaLayer;
        WGPUSurfaceDescriptor sd = WGPU_SURFACE_DESCRIPTOR_INIT;
        sd.nextInChain = &src.chain;
        return wgpuInstanceCreateSurface(inst, &sd);
    }
}

static void platformUpdateSurfaceLayout(SDL_Window *win, uint32_t targetW, uint32_t targetH, bool resizable) {
    (void)win; (void)targetW; (void)targetH;
    @autoreleasepool {
        if (!cocoaWindow || !cocoaLayer) return;
        NSSize v = cocoaWindow.contentView.bounds.size;
        CGRect rect;
        if (resizable) {
            CGFloat fit = MIN(v.width / (CGFloat)targetW, v.height / (CGFloat)targetH);
            CGFloat rw = (CGFloat)targetW * fit, rh = (CGFloat)targetH * fit;
            rect = CGRectMake((v.width - rw) * 0.5, (v.height - rh) * 0.5, rw, rh);
        } else {
            rect = cocoaWindow.contentView.bounds;
        }
        if (!CGRectEqualToRect(rect, cocoaLayer.frame)) {
            [CATransaction begin];
            [CATransaction setDisableActions:YES];
            cocoaLayer.frame = rect;
            [CATransaction commit];
        }
    }
}

static void platformDestroySurfaceResources(void) {
    @autoreleasepool {
        if (inputMonitor) {
            [NSEvent removeMonitor:inputMonitor];
            inputMonitor = nil;
        }
        inputFilter = NULL;
        if (cocoaLayer) {
            [cocoaLayer removeFromSuperlayer];
            cocoaLayer = nil;
        }
        cocoaWindow = nil;
    }
}

static uint64_t platformResourcesPath(char *out, size_t capacity) {
    @autoreleasepool {
        NSBundle *bundle = NSBundle.mainBundle;
        if (![bundle.bundlePath.pathExtension isEqualToString:@"app"]) return 0;
        NSData *bytes = [bundle.resourcePath dataUsingEncoding:NSUTF8StringEncoding];
        if (bytes.length > capacity) return 0;
        [bytes getBytes:out length:bytes.length];
        return bytes.length;
    }
}

void g2_filter_input(G2InputFilter filter) {
    @autoreleasepool {
        held = 0;
        inputFilter = filter;
        if (filter && !inputMonitor) {
            inputMonitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskAny
                handler:^NSEvent *(NSEvent *event) {
                    if (inputFilter && cocoaWindow && cocoaLayer &&
                        inputFilter(event, cocoaWindow, cocoaLayer.frame)) {
                        held = 0;
                        return nil;
                    }
                    return event;
                }];
        } else if (!filter && inputMonitor) {
            [NSEvent removeMonitor:inputMonitor];
            inputMonitor = nil;
        }
    }
}

NSWindow *g2_game_window(void) { return cocoaWindow; }
CGRect g2_game_rect(void) { return cocoaLayer ? cocoaLayer.frame : CGRectZero; }

BOOL g2_tool_surface(CGContextRef canvas, CGRect rect) {
    if (!canvas) return NO;
    const void *data = CGBitmapContextGetData(canvas);
    size_t w = CGBitmapContextGetWidth(canvas);
    size_t h = CGBitmapContextGetHeight(canvas);
    size_t stride = CGBitmapContextGetBytesPerRow(canvas);
    if (!data) return NO;
    return uploadToolSurface3d(data, (uint32_t)w, (uint32_t)h, stride,
        (float)rect.origin.x, (float)rect.origin.y, (float)rect.size.width, (float)rect.size.height) ? YES : NO;
}
