// Linux & Windows platform bridge for the WebGPU + SDL3 renderer.
#include <SDL3/SDL.h>
#include <webgpu/webgpu.h>
#include <webgpu/wgpu.h>

static WGPUSurface platformCreateSurface(WGPUInstance inst, SDL_Window *win, uint32_t w, uint32_t h);
static void platformUpdateSurfaceLayout(SDL_Window *win, uint32_t targetW, uint32_t targetH, bool resizable);
static void platformDestroySurfaceResources(void);
static uint64_t platformResourcesPath(char *out, size_t capacity);

#include "wgpu_host.inc"

static WGPUSurface platformCreateSurface(WGPUInstance inst, SDL_Window *win, uint32_t w, uint32_t h) {
    (void)w; (void)h;
    SDL_PropertiesID props = SDL_GetWindowProperties(win);
    WGPUSurfaceDescriptor sd = WGPU_SURFACE_DESCRIPTOR_INIT;
#if defined(_WIN32)
    void *hwnd = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);
    void *hinst = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_INSTANCE_POINTER, NULL);
    if (!hwnd) return NULL;
    WGPUSurfaceSourceWindowsHWND src = WGPU_SURFACE_SOURCE_WINDOWS_HWND_INIT;
    src.hinstance = hinst;
    src.hwnd = hwnd;
    sd.nextInChain = &src.chain;
    return wgpuInstanceCreateSurface(inst, &sd);
#elif defined(__linux__)
    void *wlDisp = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, NULL);
    void *wlSurf = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, NULL);
    if (wlDisp && wlSurf) {
        WGPUSurfaceSourceWaylandSurface src = WGPU_SURFACE_SOURCE_WAYLAND_SURFACE_INIT;
        src.display = wlDisp;
        src.surface = wlSurf;
        sd.nextInChain = &src.chain;
        return wgpuInstanceCreateSurface(inst, &sd);
    }
    void *xDisp = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, NULL);
    Sint64 xWin = SDL_GetNumberProperty(props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0);
    if (xDisp && xWin) {
        WGPUSurfaceSourceXlibWindow src = WGPU_SURFACE_SOURCE_XLIB_WINDOW_INIT;
        src.display = xDisp;
        src.window = (uint64_t)xWin;
        sd.nextInChain = &src.chain;
        return wgpuInstanceCreateSurface(inst, &sd);
    }
    return NULL;
#else
    (void)inst; (void)props; (void)sd;
    return NULL;
#endif
}

static void platformUpdateSurfaceLayout(SDL_Window *win, uint32_t targetW, uint32_t targetH, bool resizable) {
    (void)win; (void)targetW; (void)targetH; (void)resizable;
}

static void platformDestroySurfaceResources(void) {
    (void)uploadToolSurface3d;
}

#if defined(__linux__)
#include <unistd.h>
#endif

static uint64_t platformResourcesPath(char *out, size_t capacity) {
#if defined(__linux__)
    // If launched outside the checkout (e.g. via build/sunder from another cwd),
    // fall back to the parent directory of the executable when it holds examples/.
    if (access("examples", F_OK) == 0) return 0;
    char exe[4096];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n <= 0) return 0;
    exe[n] = '\0';
    // Strip executable name, then strip build/ directory.
    char *slash = strrchr(exe, '/');
    if (!slash) return 0;
    *slash = '\0';
    slash = strrchr(exe, '/');
    if (!slash) return 0;
    *slash = '\0';
    char probe[4200];
    int pn = snprintf(probe, sizeof(probe), "%s/examples", exe);
    if (pn <= 0 || (size_t)pn >= sizeof(probe) || access(probe, F_OK) != 0) return 0;
    size_t len = strlen(exe);
    if (len > capacity) return 0;
    memcpy(out, exe, len);
    return len;
#else
    (void)out; (void)capacity;
    return 0;
#endif
}
