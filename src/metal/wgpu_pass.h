#pragma once
#include <SDL3/SDL.h>
#include <webgpu/webgpu.h>

// Native clients can supply their own passes without also allocating the
// stock 2D/3D render targets. All handles are borrowed until g2_close.
typedef struct {
    WGPUDevice device;
    WGPUQueue queue;
    WGPUAdapter adapter;
    WGPUTextureFormat format;
    SDL_Window *window;
} G2Context;

typedef struct {
    WGPUTextureView target;
    WGPUTexture surface;
    WGPUCommandEncoder encoder;
} G2Frame;

int g2_open_pass(G2Context *, uint32_t width, uint32_t height, const char *capture);
// 0 ready, 1 occluded, -1 error. Finish exactly once for each ready frame.
int g2_begin_pass(G2Frame *);
int g2_finish_pass(G2Frame *);
void g2_close(void);
