#pragma once
#include "wgpu_pass.h"

// Linear HDR accumulation for native live and offline passes. Resolve each MSAA
// exposure into sample, then add all samples before applying the film curve.
typedef struct {
  bool accumulate;
  WGPUTexture textures[2];
  WGPUTextureView views[2];
  WGPURenderPipeline pipes[2];
  WGPUBindGroup groups[2];
} G2Film;

static void filmInit(G2Film *film, G2Context ctx, unsigned width,
                     unsigned height, bool accumulate) {
  film->accumulate = accumulate;
  const char *code =
      "@group(0) @binding(0) var source:texture_2d<f32>;"
      "@vertex fn screen(@builtin(vertex_index) i:u32)->@builtin(position) "
      "vec4f {"
      "return vec4f(vec2f(f32((i<<1u)&2u),f32(i&2u))*2.-1.,0.,1.);}"
      "@fragment fn addSample(@builtin(position) p:vec4f)->@location(0) vec4f {"
      "return vec4f(textureLoad(source,vec2i(p.xy),0).rgb,1.);}"
      "@fragment fn develop(@builtin(position) p:vec4f)->@location(0) vec4f {"
      "let t=textureLoad(source,vec2i(p.xy),0);let "
      "x=max(vec3f(0),t.rgb/max(t.a,1.));"
      "let y=(x*(2.51*x+.03))/(x*(2.43*x+.59)+.14);"
      "let uv=p.xy/vec2f(textureDimensions(source))-.5;"
      "return vec4f(pow(y*(1.-.52*dot(uv,uv)),vec3f(1./2.2)),1.);}";
  WGPUShaderSourceWGSL src = WGPU_SHADER_SOURCE_WGSL_INIT;
  src.code = (WGPUStringView){code, WGPU_STRLEN};
  WGPUShaderModuleDescriptor sd = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
  sd.nextInChain = &src.chain;
  WGPUShaderModule module = wgpuDeviceCreateShaderModule(ctx.device, &sd);
  for (int i = film->accumulate ? 0 : 1; i < 2; i++) {
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.size = (WGPUExtent3D){width, height, 1};
    td.format = WGPUTextureFormat_RGBA16Float;
    td.usage =
        WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
    film->textures[i] = wgpuDeviceCreateTexture(ctx.device, &td);
    film->views[i] = wgpuTextureCreateView(film->textures[i], NULL);
    WGPURenderPipelineDescriptor d = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    d.vertex.module = module;
    d.vertex.entryPoint = (WGPUStringView){"screen", WGPU_STRLEN};
    WGPUFragmentState f = WGPU_FRAGMENT_STATE_INIT;
    f.module = module;
    f.entryPoint = (WGPUStringView){i ? "develop" : "addSample", WGPU_STRLEN};
    WGPUColorTargetState target = WGPU_COLOR_TARGET_STATE_INIT;
    target.format = i ? ctx.format : td.format;
    WGPUBlendState blend = WGPU_BLEND_STATE_INIT;
    blend.color.dstFactor = blend.alpha.dstFactor = WGPUBlendFactor_One;
    if (!i)
      target.blend = &blend;
    f.targets = &target;
    f.targetCount = 1;
    d.fragment = &f;
    film->pipes[i] = wgpuDeviceCreateRenderPipeline(ctx.device, &d);
    WGPUBindGroupDescriptor bg = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    bg.layout = wgpuRenderPipelineGetBindGroupLayout(film->pipes[i], 0);
    WGPUBindGroupEntry e = WGPU_BIND_GROUP_ENTRY_INIT;
    e.textureView = film->views[i];
    bg.entries = &e;
    bg.entryCount = 1;
    film->groups[i] = wgpuDeviceCreateBindGroup(ctx.device, &bg);
    wgpuBindGroupLayoutRelease(bg.layout);
  }
  wgpuShaderModuleRelease(module);
}
// Live frames resolve straight into the tone mapper, skipping accumulation.
static WGPUTextureView filmTarget(G2Film *film) {
  return film->views[film->accumulate ? 0 : 1];
}
static void filmPass(G2Film *film, G2Frame *frame, bool develop, bool clear) {
  WGPURenderPassColorAttachment c = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
  c.view = develop ? frame->target : film->views[1];
  c.loadOp = clear ? WGPULoadOp_Clear : WGPULoadOp_Load;
  c.storeOp = WGPUStoreOp_Store;
  c.clearValue = (WGPUColor){0, 0, 0, 0};
  WGPURenderPassDescriptor d = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
  d.colorAttachments = &c;
  d.colorAttachmentCount = 1;
  WGPURenderPassEncoder p =
      wgpuCommandEncoderBeginRenderPass(frame->encoder, &d);
  wgpuRenderPassEncoderSetPipeline(p, film->pipes[develop]);
  wgpuRenderPassEncoderSetBindGroup(p, 0, film->groups[develop], 0, NULL);
  wgpuRenderPassEncoderDraw(p, 3, 1, 0, 0);
  wgpuRenderPassEncoderEnd(p);
  wgpuRenderPassEncoderRelease(p);
}
static void filmClose(G2Film *film) {
  for (int i = film->accumulate ? 0 : 1; i < 2; i++) {
    wgpuBindGroupRelease(film->groups[i]);
    wgpuRenderPipelineRelease(film->pipes[i]);
    wgpuTextureViewRelease(film->views[i]);
    wgpuTextureRelease(film->textures[i]);
  }
}
