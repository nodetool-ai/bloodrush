// Linux shell for the same Blood FFI used by the browser. All positions are
// metres.
#include "wgpu_film.h"
#include "wgpu_math.inc"
#include "wgpu_pass.h"
static G2Film film;
static bool cinematic;
static const char *pcmPath;
static int samples, filmView;
static double speed = 1, shutter = .5;
static float lensX, lensY, jitterX, jitterY;
#include <cairo.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

enum {
  W = 1600,
  H = 900,
  HEADER = 32,
  STRIDE = 144,
  CAP = HEADER + 6 * STRIDE,
  SHADOW = 3072
};
enum { GARAGE, RACE, TRIAL, SHOW, BENCH, PRACTICE };

#include "live3d.h"
extern uint64_t roost_new(unsigned);
extern bool roost_start(uint64_t, unsigned), roost_drop(uint64_t),
    roost_rig(uint64_t, unsigned);
extern bool roost_step(uint64_t, double, double, double, unsigned, unsigned);
extern unsigned roost_state(uint64_t, float *, size_t),
    roost_pose(float *, size_t, float *, size_t);
extern unsigned roost_mesh(uint64_t, unsigned, float *, size_t, unsigned *,
                           size_t);
extern bool roost_camera(uint64_t, float *, size_t, unsigned, unsigned, double,
                         double, double, float *, size_t);
extern bool roost_setup(uint64_t, double, double, double, double, double,
                        double, double, double, double);
extern unsigned roost_trails(float *, size_t, float *, size_t, float *, size_t);
extern unsigned roost_course(uint64_t, float *, size_t);
extern bool roost_layout(float *, size_t);
extern unsigned roost_samples(uint64_t, float *, size_t);
extern unsigned roost_exposure(float *, size_t, float *, size_t, float *,
                               size_t, unsigned, float *, size_t);
extern bool roost_pack(float *, size_t, int16_t *, size_t);
extern bool roost_unpack(int16_t *, size_t, float *, size_t);
extern bool roost_transfer(uint64_t, double *, size_t, bool);
typedef struct {
  __typeof__(&roost_camera) camera;
  __typeof__(&roost_course) course;
  __typeof__(&roost_drop) drop;
  __typeof__(&roost_exposure) exposure;
  __typeof__(&roost_layout) layout;
  __typeof__(&roost_mesh) mesh;
  __typeof__(&roost_new) new;
  __typeof__(&roost_pack) pack;
  __typeof__(&roost_pose) pose;
  __typeof__(&roost_rig) rig;
  __typeof__(&roost_samples) samples;
  __typeof__(&roost_setup) setup;
  __typeof__(&roost_start) start;
  __typeof__(&roost_state) state;
  __typeof__(&roost_step) step;
  __typeof__(&roost_trails) trails;
  __typeof__(&roost_unpack) unpack;
  __typeof__(&roost_transfer) transfer;
} GameAPI;
static GameAPI api;
static Live3D live;
static bool bindGame(void *module, GameAPI *out) {
  return live3dBind(module, "roost_camera", &out->camera) &&
         live3dBind(module, "roost_course", &out->course) &&
         live3dBind(module, "roost_drop", &out->drop) &&
         live3dBind(module, "roost_exposure", &out->exposure) &&
         live3dBind(module, "roost_layout", &out->layout) &&
         live3dBind(module, "roost_mesh", &out->mesh) &&
         live3dBind(module, "roost_new", &out->new) &&
         live3dBind(module, "roost_pack", &out->pack) &&
         live3dBind(module, "roost_pose", &out->pose) &&
         live3dBind(module, "roost_rig", &out->rig) &&
         live3dBind(module, "roost_samples", &out->samples) &&
         live3dBind(module, "roost_setup", &out->setup) &&
         live3dBind(module, "roost_start", &out->start) &&
         live3dBind(module, "roost_state", &out->state) &&
         live3dBind(module, "roost_step", &out->step) &&
         live3dBind(module, "roost_trails", &out->trails) &&
         live3dBind(module, "roost_unpack", &out->unpack) &&
         live3dBind(module, "roost_transfer", &out->transfer);
}

static void require(bool ok, const char *why) {
  if (!ok) {
    fprintf(stderr, "ROOST: %s\n", why);
    exit(1);
  }
}
typedef struct {
  WGPUBuffer v, i;
  unsigned n;
} Mesh;
typedef struct {
  WGPURenderPipeline pipe;
  WGPUBindGroup bind;
} Pass;
typedef struct {
  WGPUTexture tex;
  WGPUTextureView view;
} Image;
typedef struct {
  g2_v4 eye, right, up, forward, sun, center, flags, paint;
  g2_v4 optics;
  float bones[56 * 16 * 6];
} Scene;
static G2Context gpu;
static WGPUShaderModule shader;

enum { MARKS = 2400 };
static WGPUBuffer uniform, trails;
static unsigned markCount, cursor;
static Pass dustPass;
static WGPUSampler comparison, filter;
static Pass mainPass, depthPass, skyPass, hudPass;
static Image color, depth, shadow, art, overlay;
static Mesh meshes[9];
static Scene scene;
static uint64_t game;
static float state[CAP];
static int mode, track, view, assist = 2, rig = 1, paint;
static double az = 1.04, el = .32, zoom = 1;
static bool shell = true, paused, stats, slow, recover, muted;
#include "playback.h"
#include "sound.h"
static cairo_surface_t *hud;
static int adjustable;
static const char *labels[] = {"Spring N/m",    "Bump Ns/m",  "Rebound Ns/m",
                               "Anti-roll N/m", "Reduction",  "Front %",
                               "Diff mNms",     "Traction %", "Camber deg"};
static double setup[] = {440, 16, 24, 84, 10.2, 46, 9, 78, 2};
static void tune(int dir) {
  static const double lo[] = {270, 6, 8, 0, 8, 25, 0, 0, 0},
                      hi[] = {680, 32, 48, 220, 13.2, 65, 26, 100, 6},
                      increment[] = {5, 1, 1, 4, .1, 1, 1, 2, .25};
  int i = adjustable;
  setup[i] = fmin(hi[i], fmax(lo[i], setup[i] + increment[i] * dir));
  require(api.setup(game, setup[0], setup[1], setup[2], setup[3], setup[4],
                    setup[5] / 100, setup[6] / 1000, setup[7] / 100, setup[8]),
          "setup");
}
static const char *tracks[] = {"COPPER RIDGE", "SALT FLATS", "SWITCHBACK"};
static const char *modes[] = {"GARAGE",   "RACE",     "TIME TRIAL",
                              "SPECTATE", "WORKSHOP", "PRACTICE"};
static const char *rigs[] = {"STATIC", "ARTICULATION", "DROP TEST", "DYNO"};
static const char *helps[] = {"MANUAL", "STABILITY", "GUIDED"};
static WGPUStringView str(const char *s) {
  return (WGPUStringView){s, strlen(s)};
}
static const char *asset(const char *name) {
  static char path[4096];
  snprintf(path, sizeof path, "%s%s", SDL_GetBasePath(), name);
  return path;
}
static WGPUBuffer buffer(const void *src, size_t bytes, WGPUBufferUsage use) {
  WGPUBufferDescriptor d = WGPU_BUFFER_DESCRIPTOR_INIT;
  d.usage = use | WGPUBufferUsage_CopyDst;
  d.size = bytes;
  WGPUBuffer b = wgpuDeviceCreateBuffer(gpu.device, &d);
  if (src)
    wgpuQueueWriteBuffer(gpu.queue, b, 0, src, bytes);
  return b;
}
static void freeMesh(Mesh *m) {
  if (m->v)
    wgpuBufferRelease(m->v);
  if (m->i)
    wgpuBufferRelease(m->i);
  *m = (Mesh){0};
}
static bool stageMesh(GameAPI candidate, uint64_t handle, Mesh *m, unsigned k) {
  float sizes[2] = {0};
  unsigned tmp = 0;
  candidate.mesh(handle, k, sizes, 2, &tmp, 1);
  if (!(sizes[0] > 0 && sizes[0] <= 16000000 && sizes[1] > 0 &&
        sizes[1] <= 8000000))
    return false;
  size_t nv = (size_t)sizes[0], ni = (size_t)sizes[1];

  float *data = malloc((nv + 2) * 4);
  unsigned *idx = malloc(ni * 4);
  if (!data || !idx || candidate.mesh(handle, k, data, nv + 2, idx, ni) != ni) {
    free(data);
    free(idx);
    return false;
  }
  m->v = buffer(data + 2, nv * 4, WGPUBufferUsage_Vertex);
  m->i = buffer(idx, ni * 4, WGPUBufferUsage_Index);
  m->n = ni;
  free(data);
  free(idx);
  return m->v && m->i;
}
static void loadMesh(unsigned k) {
  if (!meshes[k].n)
    require(stageMesh(api, game, &meshes[k], k), "mesh transfer failed");
}
static Image image(int w, int h, int samples, WGPUTextureFormat fmt,
                   WGPUTextureUsage usage) {
  WGPUTextureDescriptor d = WGPU_TEXTURE_DESCRIPTOR_INIT;
  d.dimension = WGPUTextureDimension_2D;
  d.size = (WGPUExtent3D){w, h, 1};
  d.format = fmt;
  d.sampleCount = samples;
  d.usage = usage;
  WGPUTexture t = wgpuDeviceCreateTexture(gpu.device, &d);
  return (Image){t, wgpuTextureCreateView(t, NULL)};
}
static void upload(Image img, cairo_surface_t *surface) {
  cairo_surface_flush(surface);
  unsigned w = cairo_image_surface_get_width(surface),
           h = cairo_image_surface_get_height(surface);
  WGPUTexelCopyTextureInfo dst = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
  dst.texture = img.tex;
  WGPUTexelCopyBufferLayout layout = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
  layout.bytesPerRow = 4 * w;
  WGPUExtent3D size = {w, h, 1};
  wgpuQueueWriteTexture(gpu.queue, &dst, cairo_image_surface_get_data(surface),
                        4 * w * h, &layout, &size);
}
static Pass pipeline(const char *vs, const char *fs, unsigned mask) {
  bool cast = !fs, model = cast || !strcmp(vs, "model"), hudOnly = mask == 32;
  WGPUVertexAttribute attr[4];
  for (int i = 0; i < 4; i++) {
    attr[i] = (WGPUVertexAttribute)WGPU_VERTEX_ATTRIBUTE_INIT;
    attr[i].shaderLocation = i;
    attr[i].offset = (int[]){0, 12, 24, 32}[i];
    attr[i].format = i < 2    ? WGPUVertexFormat_Float32x3
                     : i == 2 ? WGPUVertexFormat_Float32x2
                              : WGPUVertexFormat_Float32x4;
  }
  WGPUVertexBufferLayout vl = WGPU_VERTEX_BUFFER_LAYOUT_INIT;
  vl.arrayStride = 48;
  vl.attributeCount = 4;
  vl.attributes = attr;
  vl.stepMode = WGPUVertexStepMode_Vertex;
  WGPURenderPipelineDescriptor d = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
  d.vertex.module = shader;
  d.vertex.entryPoint = str(vs);
  if (model) {
    d.vertex.buffers = &vl;
    d.vertex.bufferCount = 1;
  }
  bool postHud = cinematic && hudOnly;
  d.multisample.count = cast || postHud ? 1 : 4;
  WGPUDepthStencilState ds = WGPU_DEPTH_STENCIL_STATE_INIT;
  ds.format = WGPUTextureFormat_Depth24Plus;
  ds.depthCompare =
      hudOnly ? WGPUCompareFunction_Always : WGPUCompareFunction_LessEqual;
  ds.depthWriteEnabled = model ? WGPUOptionalBool_True : WGPUOptionalBool_False;
  if (cast) {
    ds.depthBias = 2;
    ds.depthBiasSlopeScale = 1.5;
  }
  if (!postHud)
    d.depthStencil = &ds;
  WGPUColorTargetState target = WGPU_COLOR_TARGET_STATE_INIT;
  target.format =
      cinematic && !postHud ? WGPUTextureFormat_RGBA16Float : gpu.format;
  WGPUBlendState blend = WGPU_BLEND_STATE_INIT;
  blend.color.dstFactor = blend.alpha.dstFactor =
      WGPUBlendFactor_OneMinusSrcAlpha;
  if (hudOnly || mask == 65)
    target.blend = &blend;
  WGPUFragmentState f = WGPU_FRAGMENT_STATE_INIT;
  if (fs) {
    f.module = shader;
    f.entryPoint = str(fs);
    f.targetCount = 1;
    f.targets = &target;
    d.fragment = &f;
  }
  Pass pass = {wgpuDeviceCreateRenderPipeline(gpu.device, &d)};
  require(pass.pipe, "pipeline failed");
  WGPUBindGroupEntry entries[7];
  int count = 0;
  for (int i = 0; i < 7; i++)
    if (mask & (1 << i)) {
      WGPUBindGroupEntry *e = &entries[count++];
      *e = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT;
      e->binding = i;
      if (i == 0) {
        e->buffer = uniform;
        e->size = sizeof scene;
      }
      if (i == 1)
        e->textureView = shadow.view;
      if (i == 2)
        e->sampler = comparison;
      if (i == 3)
        e->textureView = art.view;
      if (i == 4)
        e->sampler = filter;
      if (i == 5)
        e->textureView = overlay.view;
      if (i == 6) {
        e->buffer = trails;
        e->size = MARKS * 80;
      }
    }
  WGPUBindGroupDescriptor bg = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
  bg.layout = wgpuRenderPipelineGetBindGroupLayout(pass.pipe, 0);
  bg.entryCount = count;
  bg.entries = entries;
  pass.bind = wgpuDeviceCreateBindGroup(gpu.device, &bg);
  wgpuBindGroupLayoutRelease(bg.layout);
  return pass;
}
static void initGPU(void) {
  WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;
  wgpuAdapterGetInfo(gpu.adapter, &info);
  fprintf(stderr, "wgpu-native adapter: %.*s  %.*s  %s\n",
          (int)info.device.length, info.device.data,
          (int)info.description.length, info.description.data,
          info.backendType == WGPUBackendType_Vulkan ? "Vulkan" : "");
  fflush(stdout);
  wgpuAdapterInfoFreeMembers(info);
  WGPUShaderSourceWGSL code = WGPU_SHADER_SOURCE_WGSL_INIT;
  char *src = SDL_LoadFile(asset("roost.wgsl"), NULL);
  require(src, "missing shader");
  code.code = str(src);
  WGPUShaderModuleDescriptor sd = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
  sd.nextInChain = &code.chain;
  shader = wgpuDeviceCreateShaderModule(gpu.device, &sd);
  SDL_free(src);
  uniform = buffer(NULL, sizeof scene, WGPUBufferUsage_Uniform);
  if (cinematic)
    filmInit(&film, gpu, W, H, samples > 0);
  color = image(W, H, 4, cinematic ? WGPUTextureFormat_RGBA16Float : gpu.format,
                WGPUTextureUsage_RenderAttachment);
  depth = image(W, H, 4, WGPUTextureFormat_Depth24Plus,
                WGPUTextureUsage_RenderAttachment);
  shadow = image(SHADOW, SHADOW, 1, WGPUTextureFormat_Depth24Plus,
                 WGPUTextureUsage_RenderAttachment |
                     WGPUTextureUsage_TextureBinding);
  WGPUTextureUsage usage =
      WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
  art = image(2048, 2048, 1, WGPUTextureFormat_BGRA8Unorm, usage);
  overlay = image(W, H, 1, WGPUTextureFormat_BGRA8Unorm, usage);
  hud = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, W, H);
  cairo_surface_t *decals =
      cairo_image_surface_create_from_png(asset("atlas.png"));
  require(cairo_surface_status(decals) == CAIRO_STATUS_SUCCESS,
          "missing decal atlas");
  upload(art, decals);
  cairo_surface_destroy(decals);
  WGPUSamplerDescriptor sampler = WGPU_SAMPLER_DESCRIPTOR_INIT;
  sampler.minFilter = sampler.magFilter = WGPUFilterMode_Linear;
  filter = wgpuDeviceCreateSampler(gpu.device, &sampler);
  sampler.compare = WGPUCompareFunction_LessEqual;
  comparison = wgpuDeviceCreateSampler(gpu.device, &sampler);
  trails = buffer(NULL, MARKS * 80, WGPUBufferUsage_Storage);
  dustPass = pipeline("particles", "dust", 65);
  depthPass = pipeline("depthVS", NULL, 1);
  mainPass = pipeline("model", "shade", 31);
  skyPass = pipeline("screen", "backdrop", 7);
  hudPass = pipeline("screen", "overlay", 32);
}
static void bind(WGPURenderPassEncoder rp, Pass pass) {
  wgpuRenderPassEncoderSetPipeline(rp, pass.pipe);
  wgpuRenderPassEncoderSetBindGroup(rp, 0, pass.bind, 0, NULL);
}
static void drawMesh(WGPURenderPassEncoder rp, int k, int first, int count) {
  Mesh m = meshes[k];
  wgpuRenderPassEncoderSetVertexBuffer(rp, 0, m.v, 0, WGPU_WHOLE_SIZE);
  wgpuRenderPassEncoderSetIndexBuffer(rp, m.i, WGPUIndexFormat_Uint32, 0,
                                      WGPU_WHOLE_SIZE);
  wgpuRenderPassEncoderDrawIndexed(rp, m.n, count, 0, 0, first);
}
static bool studio(void) { return mode == GARAGE || mode == BENCH; }
static void renderPass(G2Frame *frame, bool cast) {
  WGPURenderPassDepthStencilAttachment z =
      WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
  z.view = cast ? shadow.view : depth.view;
  z.depthClearValue = 1;
  z.depthLoadOp = WGPULoadOp_Clear;
  z.depthStoreOp = WGPUStoreOp_Store;
  WGPURenderPassColorAttachment c = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
  c.view = color.view;
  c.resolveTarget = cinematic ? filmTarget(&film) : frame->target;
  c.loadOp = WGPULoadOp_Clear;
  c.storeOp = WGPUStoreOp_Discard;
  WGPURenderPassDescriptor d = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
  d.depthStencilAttachment = &z;
  if (!cast) {
    d.colorAttachments = &c;
    d.colorAttachmentCount = 1;
  }
  WGPURenderPassEncoder rp =
      wgpuCommandEncoderBeginRenderPass(frame->encoder, &d);
  if (!cast) {
    bind(rp, skyPass);
    wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
  }
  bind(rp, cast ? depthPass : mainPass);
  if (!studio())
    for (int k = 3; k <= 6; k++)
      if (!cast || k == 4 || k == 6)
        drawMesh(rp, k, 6, 1);
  drawMesh(rp, 0, 0, 1);
  if (ghost && !cast)
    drawMesh(rp, 1, 1, 1);
  if (state[4] > 1)
    drawMesh(rp, 1, 1, (int)state[4] - 1);
  if (mode == BENCH && (rig == 1 || rig == 3))
    drawMesh(rp, rig == 1 ? 2 : 7, 0, 1);
  if (!cast) {
    if (markCount && !studio() && !replay) {
      bind(rp, dustPass);
      wgpuRenderPassEncoderDraw(rp, 12, markCount, 0, 0);
    }
    if (!cinematic) {
      bind(rp, hudPass);
      wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
    }
  }
  wgpuRenderPassEncoderEnd(rp);
  wgpuRenderPassEncoderRelease(rp);
}

static float line[32768], midX, midZ, mapScale;
static unsigned stations;
static void mapBounds(void) {
  stations = api.course(game, line, 32768);
  require(stations > 1, "course map");
  float x1 = 1e6, x2 = -1e6, z1 = 1e6, z2 = -1e6;
  for (unsigned i = 0; i < stations; i++) {
    x1 = fmin(x1, line[8 * i]);
    x2 = fmax(x2, line[8 * i]);
    z1 = fmin(z1, line[8 * i + 2]);
    z2 = fmax(z2, line[8 * i + 2]);
  }
  midX = .5 * (x1 + x2);
  midZ = .5 * (z1 + z2);
  mapScale = 180 / fmax(x2 - x1, z2 - z1);
}
static void start(int m) {
  mapBounds();
  cursor = markCount = 0;
  recorded = 0;
  replay = playing = forces = false;
  tune(0);
  mode = m;
  view = studio() ? 4 : 0;
  zoom = studio() ? 1.17 : 1;
  az = 1.04;
  el = .32;
  shell = mode != BENCH;
  paused = slow = recover = false;
  require(api.start(game, m), "start");
  if (mode == BENCH)
    api.rig(game, rig);
  if (!studio())
    for (int k = 3; k <= 6; k++)
      loadMesh(k);
  require(api.state(game, state, CAP), "state");
  remember();
}
static g2_v3 vec(float *p) { return v3_make(p[0], p[1], p[2]); }
static g2_v4 vec4(g2_v3 v, float w) { return v4_make(v.x, v.y, v.z, w); }
static void camera(void) {
  float cam[12];
  require(api.camera(game, state, CAP, view, 0, az, el, zoom, cam, 12),
          "camera");
  ghost = ghostPose();
  if (ghost)
    state[4]++;
  require(api.pose(state, CAP, scene.bones, sizeof(scene.bones) / 4), "pose");
  if (ghost)
    state[4]--;
  g2_v3 eye = vec(cam), forward = v3_norm(v3_sub(vec(cam + 4), eye));
  g2_v3 right = v3_norm(v3_cross(forward, vec(cam + 8))),
        up = v3_cross(right, forward);
  float lens = 1 / tanf(cam[3] * M_PI / 360.);
  if (cinematic) {
    float focus = fmaxf(.14, v3_dot(v3_sub(vec(state + HEADER), eye), forward));
    float radius = filmView == 4 ? .003f : filmView == 1 ? .0015f : 0.f;
    eye = v3_add(
        eye,
        v3_scale(v3_add(v3_scale(right, lensX), v3_scale(up, lensY)), radius));
    scene.optics =
        v4_make((lensX * radius * lens / focus) * H / W + 2 * jitterX / W,
                lensY * radius * lens / focus + 2 * jitterY / H, 1, 0);
  }
  scene.eye = vec4(eye, mode == GARAGE  ? 1
                        : mode == BENCH ? 2
                        : ghost         ? -1
                                        : 0);
  scene.right = vec4(right, lens * H / W);
  scene.up = vec4(up, lens);
  scene.forward = vec4(forward, mode == GARAGE ? .09 : 0);
  scene.sun = vec4(v3_norm(v3_make(.55, .88, .48)), 0);
  if (cinematic)
    scene.sun = vec4(v3_norm(v3_make(-.84, .49, -.33)), 0);
  scene.center = vec4(vec(state + HEADER), studio() ? .55 : 4);
  scene.flags = v4_make(!shell, state[1], track,
                        view == 5    ? 9
                        : view == 6  ? 33
                        : view == 9  ? 21
                        : view == 10 ? 45
                                     : 999);
  scene.paint = (g2_v4[]){{1, .28, .05, 1},   {.04, .8, 1, 1},
                          {.78, .96, .04, 1}, {.98, .12, .43, 1},
                          {.95, .94, .89, 1}, {.51, .22, .95, 1}}[paint];
  scene.paint.w = state[0];
  scene.optics.w = state[4];
  wgpuQueueWriteBuffer(gpu.queue, uniform, 0, &scene, sizeof scene);
}
static void ink(cairo_t *cr, unsigned rgb, float alpha) {
  cairo_set_source_rgba(cr, (rgb >> 16) / 255., ((rgb >> 8) & 255) / 255.,
                        (rgb & 255) / 255., alpha);
}
static void box(cairo_t *cr, int x, int y, int w, int h, unsigned rgb,
                float alpha) {
  ink(cr, rgb, alpha);
  cairo_rectangle(cr, x, y, w, h);
  cairo_fill(cr);
}
static void text(cairo_t *cr, int x, int y, int size, unsigned color,
                 const char *fmt, ...) {
  char s[256];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(s, sizeof s, fmt, ap);
  va_end(ap);
  cairo_select_font_face(cr, "DejaVu Sans",
                         size >= 40 ? CAIRO_FONT_SLANT_OBLIQUE
                                    : CAIRO_FONT_SLANT_NORMAL,
                         CAIRO_FONT_WEIGHT_BOLD);
  cairo_set_font_size(cr, size);
  cairo_move_to(cr, x, y);
  ink(cr, color, 1);
  cairo_show_text(cr, s);
}
#define WHITE 0xfff9ec
#define ORANGE 0xff5620
#define BLACK 0x10121a
static bool project(g2_v3 p, double *x, double *y) {
  g2_v3 d = v3_sub(p, v4_xyz(scene.eye));
  float z = v3_dot(d, v4_xyz(scene.forward));
  if (z < .005)
    return false;
  *x = W * .5 *
       (1 + v3_dot(d, v4_xyz(scene.right)) * scene.right.w / z +
        (mode == GARAGE ? .22 : 0));
  *y = H * .5 *
       (1 - v3_dot(d, v4_xyz(scene.up)) * scene.up.w / z - scene.forward.w);
  return true;
}
static void drawForces(cairo_t *cr) {
  for (int j = 0; j < 4; j++) {
    float *w = state + HEADER + 48 + j * 24;
    if (w[6] < .01)
      continue;
    g2_v3 p = vec(w + 16);
    float *m = scene.bones + 16 * (9 + j * 12);
    g2_v3 n = v3_norm(v3_sub(vec(m + 12), p)),
          side = v3_norm(v3_cross(n, vec(m + 8)));
    g2_v3 axes[] = {n, v3_cross(side, n), side};
    double x, y;
    if (!project(p, &x, &y))
      continue;
    for (int k = 0; k < 3; k++) {
      double u, v;
      float f = w[k == 0 ? 6 : 9 + k];
      if (!project(v3_add(p, v3_scale(axes[k], f * .14 / fmax(16, w[6]))), &u,
                   &v))
        continue;
      cairo_move_to(cr, x, y);
      cairo_line_to(cr, u, v);
      cairo_set_line_width(cr, 6);
      ink(cr, BLACK, .9);
      cairo_stroke_preserve(cr);
      cairo_set_line_width(cr, 3);
      ink(cr, ((unsigned[]){0xffcf39, 0x6ff58c, 0x45ddf6})[k], 1);
      cairo_stroke(cr);
    }
    box(cr, x - 38, y + 6, 76, 23, BLACK, .88);
    text(cr, x - 33, y + 23, 15, WHITE, "%.1f N", w[6]);
  }
}
static void mapView(cairo_t *cr) {
  cairo_new_path(cr);
  cairo_save(cr);
  cairo_translate(cr, 157, H - 207);
  for (unsigned i = 0; i < stations; i++)
    cairo_line_to(cr, (line[8 * i] - midX) * mapScale,
                  (midZ - line[8 * i + 2]) * mapScale);
  cairo_close_path(cr);
  cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
  ink(cr, BLACK, .78);
  cairo_set_line_width(cr, 11);
  cairo_stroke_preserve(cr);
  ink(cr, WHITE, .94);
  cairo_set_line_width(cr, 4);
  cairo_stroke(cr);
  for (int i = state[4] - 1; i >= 0; i--) {
    float *p = state + HEADER + i * STRIDE;
    cairo_arc(cr, (p[0] - midX) * mapScale, (midZ - p[2]) * mapScale, i ? 5 : 9,
              0, 2 * M_PI);
    ink(cr, i ? 0x64e2ff : ORANGE, 1);
    cairo_fill_preserve(cr);
    cairo_set_line_width(cr, 2);
    ink(cr, BLACK, 1);
    cairo_stroke(cr);
  }
  cairo_restore(cr);
}
static void drawHud(void) {
  cairo_t *cr = cairo_create(hud);
  cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
  cairo_paint(cr);
  cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
  float *p = state + HEADER;
  if (studio()) {
    text(cr, 54, 78, 54, WHITE, "ROOST");
    text(cr, 268, 78, 54, ORANGE, "RC");
    text(cr, 57, 113, 17, 0x939aa7, "BLOODRUSH    /    1:8 ELECTRIC");
    if (mode == GARAGE) {
      text(cr, 56, 260, 18, ORANGE, "CIRCUIT    %02d   /   03", track + 1);
      text(cr, 52, 312, 40, WHITE, "%s", tracks[track]);
      text(cr, 56, 350, 18, WHITE, "[A / D]   Change track");
      box(cr, 54, 399, 288, 62, ORANGE, 1);
      text(cr, 73, 440, 24, BLACK, "ENTER    RACE    >>");
      text(cr, 56, 512, 20, WHITE, "[1]   Time trial");
      text(cr, 56, 555, 20, WHITE, "[2]   Practice");
      text(cr, 56, 598, 20, WHITE, "[3]   Watch AI race");
      text(cr, 56, 641, 20, WHITE, "[B]   Workshop");
    } else {
      text(cr, 54, 174, 26, ORANGE, "%s", rigs[rig]);
      text(cr, 54, 213, 18, WHITE, "[1-4]   Select test rig");
      text(cr, 54, 246, 18, WHITE, "[W]   Drive    [SPACE]   Brake");
    }
    if (!replay)
      text(cr, 56, 856, 18, WHITE,
           "DRAG   Orbit        SCROLL   Zoom        C   Camera        X   "
           "Shell "
           "       Y   Paint        F   Fullscreen        ESC   Back");
  } else {
    box(cr, 28, 26, 400, 80, BLACK, .87);
    box(cr, 28, 26, 6, 80, ORANGE, 1);
    text(cr, 52, 59, 20, WHITE, "%s    /    %s", tracks[track], modes[mode]);
    text(cr, 52, 90, 19, ORANGE, "P%.0f / %.0f      LAP %.0f      %06.2f s",
         p[41], state[4], fmin(p[36] + 1, state[3] ? state[3] : 1e6),
         state[0] / 60.);
    if (!replay)
      mapView(cr);
    if (mode == TRIAL && laps[track].ticks) {
      box(cr, 28, 106, 400, 40, BLACK, .87);
      text(cr, 52, 134, 19, 0x55ddff, "SESSION BEST    %.3f s",
           laps[track].ticks / 60.);
    }
    cairo_save(cr);
    if (replay)
      cairo_translate(cr, 0, -92);
    box(cr, W - 252, H - 134, 222, 102, BLACK, .86);
    text(cr, W - 234, H - 72, 55, WHITE, "%03.0f", fabs(p[11]) * 3.6);
    text(cr, W - 100, H - 73, 18, ORANGE, "KM/H");
    text(cr, W - 232, H - 46, 16, WHITE, "%.0f RPM   %s", p[20], helps[assist]);
    cairo_restore(cr);
    if (state[1] > 0)
      text(cr, W / 2 - 38, H / 2, 120, WHITE, "%.0f", ceil(state[1] / 50.));
    if (!replay && (p[40] > 0 || paused)) {
      box(cr, 500, 328, 600, 176, BLACK, .92);
      text(cr, 546, 408, 52, WHITE, p[40] > 0 ? "FINISH   P%.0f" : "PAUSED",
           p[41]);
      text(cr, 550, 463, 22, ORANGE, "ENTER   Restart       ESC   Garage");
    }
    if (!replay)
      box(cr, 24, H - 70, 1160, 50, BLACK, .78);
    if (!replay)
      text(cr, 42, H - 38, 17, WHITE,
           "WASD    Drive      SPACE    Brake      G    Assist      R    "
           "Recover "
           "     C    View      T    Data      P    Pause     TAB    Replay");
  }
  if (slow)
    text(cr, 680, 64, 24, ORANGE, "SLOW MOTION");
  if (stats || mode == BENCH) {
    box(cr, W - 346, 33, 318, 295, BLACK, .9);
    text(cr, W - 324, 70, 21, ORANGE, "LIVE   /   480 Hz");
    text(cr, W - 324, 108, 18, WHITE, "%5.0f rpm     %.1f V     %.1f A", p[20],
         p[22], p[21]);
    text(cr, W - 324, 150, 16, 0xadb4be, "CORNER     TRAVEL      LOAD");
    for (int j = 0; j < 4; j++) {
      float *w = p + 48 + j * 24;
      text(cr, W - 324, 185 + j * 36, 18, WHITE,
           "%s          %4.1f mm     %4.1f N",
           ((char *[]){"FL", "FR", "RL", "RR"})[j], w[0] * 1000, w[6]);
    }
  }
  if (mode == BENCH && !replay) {
    box(cr, 36, 312, 300, 388, BLACK, .91);
    text(cr, 54, 348, 18, ORANGE, "TUNE   /   ARROW KEYS");
    for (int j = 0; j < 9; j++) {
      if (j == adjustable)
        box(cr, 44, 362 + j * 36, 284, 34, ORANGE, 1);
      text(cr, 54, 386 + j * 36, 17, j == adjustable ? BLACK : WHITE, "%s",
           labels[j]);
      text(cr, 240, 386 + j * 36, 17, j == adjustable ? BLACK : WHITE, "%.2f",
           setup[j]);
    }
  }
  if (replay) {
    box(cr, 0, H - 90, W, 90, BLACK, .96);
    box(cr, 0, H - 90,
        W * (seek - beginning()) / fmax(1, recorded - 1 - beginning()), 5,
        ORANGE, 1);
    text(cr, 40, H - 37, 20, ORANGE, "REPLAY   %6.3f s", seek / 60);
    text(cr, 320, H - 37, 18, WHITE,
         "SPACE   Play     LEFT / RIGHT   1/480 s     V   Slow     L   Forces  "
         "   J   Landing     TAB   Return");
  }
  if (forces) {
    cairo_new_path(cr);
    drawForces(cr);
  }
  cairo_destroy(cr);
  upload(overlay, hud);
}
static int render(void) {
  G2Frame f;
  int status = g2_begin_pass(&f);
  if (status)
    return status < 0 ? 1 : 0;
  camera();
  drawHud();
  renderPass(&f, true);
  renderPass(&f, false);
  if (cinematic) {
    filmPass(&film, &f, true, true);
    // Keep instrument colors and text out of the HDR curve.
    WGPURenderPassColorAttachment c = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    c.view = f.target;
    c.loadOp = WGPULoadOp_Load;
    c.storeOp = WGPUStoreOp_Store;
    WGPURenderPassDescriptor d = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    d.colorAttachments = &c;
    d.colorAttachmentCount = 1;
    WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(f.encoder, &d);
    bind(rp, hudPass);
    wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
    wgpuRenderPassEncoderEnd(rp);
    wgpuRenderPassEncoderRelease(rp);
  }
  return g2_finish_pass(&f);
}
static void step(double gas, double steer, double brake, int hand) {
  if (state[HEADER + 40] > 0)
    return;
  float before[CAP];
  memcpy(before, state, sizeof state);
  require(
      api.step(game, gas, steer, brake, 4 | hand | (recover ? 2 : 0), assist),
      "step");
  recover = false;
  require(api.state(game, state, CAP), "state");
  if (mode != GARAGE)
    remember();
  if (mode == TRIAL && state[HEADER + 36] > before[HEADER + 36])
    bestLap();
  if (!studio() && state[0] > before[0]) {
    float marks[20 * 24];
    unsigned n = api.trails(before, CAP, state, CAP, marks, 20 * 24);
    if (n) {
      unsigned a = n < MARKS - cursor ? n : MARKS - cursor;
      wgpuQueueWriteBuffer(gpu.queue, trails, 80 * cursor, marks, 80 * a);
      if (a < n)
        wgpuQueueWriteBuffer(gpu.queue, trails, 0, marks + a * 20,
                             80 * (n - a));
      cursor = (cursor + n) % MARKS;
      markCount = markCount + n > MARKS ? MARKS : markCount + n;
    }
  }
}
static bool compatible(GameAPI candidate) {
  float layout[8];
  return candidate.layout(layout, 8) && layout[0] == HEADER &&
         layout[1] == STRIDE && layout[2] == 48 && layout[3] == 24 &&
         layout[4] == 8 && layout[5] * 7 == SAMPLES && layout[6] == 20 &&
         layout[7] == WORDS;
}
static bool swapGame(void *module) {
  GameAPI next;
  if (!bindGame(module, &next) || !compatible(next))
    return false;
  double snapshot[1454] = {0};
  if (!api.transfer(game, snapshot, 1454, false))
    return false;
  uint64_t fresh = next.new(track);
  if (!fresh)
    return false;
  Mesh replacement[9] = {0};
  float frame[CAP] = {0}, course[32768];
  if (!next.start(fresh, mode) || !next.transfer(fresh, snapshot, 1454, true) ||
      !next.state(fresh, frame, CAP) || frame[0] != state[0] ||
      frame[4] != state[4] || next.course(fresh, course, 32768) != stations ||
      memcmp(course, line, stations * 8 * sizeof(float)))
    goto reject;
  for (int i = 0; i < CAP; i++)
    if (!isfinite(frame[i]))
      goto reject;
  for (int i = 0; i < 9; i++)
    if (meshes[i].n && !stageMesh(next, fresh, &replacement[i], i))
      goto reject;
  for (int i = 0; i < 9; i++) {
    freeMesh(&meshes[i]);
    meshes[i] = replacement[i];
  }
  api.drop(game);
  game = fresh;
  api = next;
  memcpy(state, frame, sizeof frame);
  fprintf(stderr, "live3d: restored tick %.0f, %d cars\n", state[0],
          (int)state[4]);
  return true;
reject:
  for (int i = 0; i < 9; i++)
    freeMesh(&replacement[i]);
  next.drop(fresh);
  return false;
}

static void closeGame(void) {
  if (audio)
    SDL_DestroyAudioStream(audio);
  if (cinematic)
    filmClose(&film);
  api.drop(game);
  dlclose(live.active);
  for (int i = 0; i < 9; i++)
    freeMesh(&meshes[i]);
  Pass passes[] = {mainPass, skyPass, depthPass, hudPass, dustPass};
  for (int i = 0; i < 5; i++) {
    wgpuBindGroupRelease(passes[i].bind);
    wgpuRenderPipelineRelease(passes[i].pipe);
  }
  Image imgs[] = {color, depth, shadow, art, overlay};
  for (int i = 0; i < 5; i++) {
    wgpuTextureViewRelease(imgs[i].view);
    wgpuTextureRelease(imgs[i].tex);
  }
  cairo_surface_destroy(hud);
  wgpuBufferRelease(uniform);
  wgpuBufferRelease(trails);
  wgpuShaderModuleRelease(shader);
  wgpuSamplerRelease(comparison);
  wgpuSamplerRelease(filter);
  g2_close();
  SDL_Quit();
}
static void command(SDL_Keycode key, bool *quit) {
  if (key == SDLK_M)
    muted = !muted;
  if (key == SDLK_L)
    forces = !forces;
  if (key == SDLK_J)
    landing();
  if (key == SDLK_TAB)
    toggleReplay();
  if (replay) {
    if (key == SDLK_ESCAPE) {
      toggleReplay();
      return;
    }
    if (key == SDLK_SPACE)
      playing = !playing;
    if (key == SDLK_LEFT || key == SDLK_RIGHT) {
      playing = false;
      scrub(seek + (key == SDLK_LEFT ? -.125 : .125));
    }
  }
  if (mode == BENCH && !replay) {
    if (key == SDLK_UP)
      adjustable = (adjustable + 8) % 9;
    if (key == SDLK_DOWN)
      adjustable = (adjustable + 1) % 9;
    if (key == SDLK_LEFT || key == SDLK_RIGHT)
      tune(key == SDLK_LEFT ? -1 : 1);
  }
  if (key == SDLK_ESCAPE) {
    if (mode == GARAGE)
      *quit = true;
    else
      start(GARAGE);
  }
  if (key == SDLK_RETURN)
    start(mode == GARAGE ? RACE : mode);
  if (key == SDLK_B)
    start(BENCH);
  if (key == SDLK_P && !replay && mode != GARAGE)
    paused = !paused;
  if (key == SDLK_F && gpu.window)
    SDL_SetWindowFullscreen(
        gpu.window, !(SDL_GetWindowFlags(gpu.window) & SDL_WINDOW_FULLSCREEN));
  if (key == SDLK_G)
    assist = (assist + 1) % 3;
  if (key == SDLK_T)
    stats = !stats;
  if (key == SDLK_X)
    shell = !shell;
  if (key == SDLK_Y)
    paint = (paint + 1) % 6;
  if (key == SDLK_V)
    slow = !slow;
  if (!replay && key == SDLK_R)
    recover = true;
  if (key == SDLK_C) {
    view = studio() ? 4 + (view - 3) % 7 : (view + 1) % 4;
    zoom = 1;
  }
  if (mode == GARAGE && (key == SDLK_A || key == SDLK_D || key == SDLK_LEFT ||
                         key == SDLK_RIGHT)) {
    track = (track + ((key == SDLK_A || key == SDLK_LEFT) ? 2 : 1)) % 3;
    api.drop(game);
    game = api.new(track);
    for (int k = 3; k <= 6; k++)
      freeMesh(&meshes[k]);
    start(GARAGE);
  }
  if (key >= SDLK_1 && key <= SDLK_4) {
    int n = key - SDLK_1;
    if (mode == BENCH && !replay) {
      recorded = 0;
      rig = n;
      api.rig(game, n);
    } else if (mode == GARAGE)
      start(((int[]){TRIAL, PRACTICE, SHOW, RACE})[n]);
    else
      view = n;
  }
}

// Exercise the same bindings as the SDL loop with deterministic physics ticks.
static void testDrive(void) {
  bool quit = false;
  command(SDLK_D, &quit);
  require(track == 1, "track selection");
  command(SDLK_A, &quit);
  command(SDLK_B, &quit);
  command(SDLK_RIGHT, &quit);
  require(mode == BENCH && setup[0] == 445, "workshop setup");
  command(SDLK_LEFT, &quit);
  for (int n = 0; n < 4; n++) {
    command(SDLK_1 + n, &quit);
    for (int i = 0; i < 80; i++)
      step(1, 0, 0, 0);
    require(state[6] == n && state[7] == 80, "test rig");
    require(!render(), "rig draw");
  }
  command(SDLK_ESCAPE, &quit);
  command(SDLK_RETURN, &quit);
  for (int i = 0; i < 250; i++)
    step(1, 0, 0, 0);
  require(state[43] > 1, "race throttle");
  command(SDLK_P, &quit);
  require(paused, "pause");
  command(SDLK_P, &quit);
  command(SDLK_C, &quit);
  require(view == 1 && !paused, "camera");
  command(SDLK_R, &quit);
  step(0, 0, 0, 0);
  require(state[HEADER + 42] > 0, "recovery");
  command(SDLK_ESCAPE, &quit);
  command(SDLK_3, &quit);
  for (int i = 0; i < 400; i++)
    step(1, 0, 0, 0);
  float live[CAP];
  memcpy(live, state, sizeof live);
  command(SDLK_J, &quit);
  require(replay && forces && view == 4, "landing");
  require(!render(), "replay draw");
  command(SDLK_RIGHT, &quit);
  require(fabs(state[0] - seek) < .001, "solver substep");
  command(SDLK_TAB, &quit);
  require(!replay && !memcmp(live, state, sizeof state),
          "live pose after replay");
  command(SDLK_ESCAPE, &quit);
  command(SDLK_1, &quit);
  require(mode == TRIAL, "time trial");
  for (int i = 0; i < 4000 && !laps[track].ticks; i++)
    step(1, 0, 0, 0);
  require(laps[track].ticks, "guided trial ghost");
  start(TRIAL);
  for (int i = 0; i < 255; i++)
    step(0, 0, 0, 0);
  require(ghostPose(), "ghost reconstruction");
  require(!render(), "ghost draw");
  command(SDLK_ESCAPE, &quit);
  command(SDLK_2, &quit);
  require(mode == PRACTICE, "practice");
  printf("Native driving, rig, tuning, camera and replay checks passed.\n");
}

// Render the shutter interval from Blood snapshots. Submit before changing
// uniforms, and read back only the finished frame.
static void movie(int count, int ticks) {
  FILE *pcm = pcmPath ? fopen(pcmPath, "wb") : NULL;
  require(!pcmPath || pcm, "audio file");
  view = filmView;
  if (view == 4) {
    az = 2.23;
    el = .21;
    zoom = 1.48;
  }
  for (int f = 0; f < count; f++) {
    double time = ticks + f * 2. * speed;
    while (recorded <= ceil(time + 2 * speed * shutter)) {
      scrub(recorded - 1);
      require(state[HEADER + 40] == 0, "capture reached the finish");
      step(1, 0, 0, 0);
    }
    G2Frame frame;
    require(!g2_begin_pass(&frame), "film target");
    for (int j = 0; j < samples; j++) {
      double t = time + 2 * speed * shutter * j / samples;
      scrub(t);
      if (view == 4) {
        double u = count == 1 ? .5 : (t - ticks) / (count * 2. * speed);
        double ease = u * u * (3 - 2 * u);
        az = 2.38 - 1.23 * ease;
        el = .245 - .115 * ease;
        zoom = 1.55 - .24 * ease;
      }
      double angle = j * 2.39996323,
             r = samples == 1 ? 0 : sqrt((j + .5) / samples);
      lensX = r * cos(angle);
      lensY = r * sin(angle);
      jitterX = (j + .5) / samples - .5;
      jitterY = fmod(.5 + j * .61803399, 1.) - .5;
      camera();
      renderPass(&frame, true);
      renderPass(&frame, false);
      filmPass(&film, &frame, false, j == 0);
      if (j + 1 < samples) {
        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(frame.encoder, NULL);
        wgpuQueueSubmit(gpu.queue, 1, &cmd);
        wgpuCommandBufferRelease(cmd);
        wgpuCommandEncoderRelease(frame.encoder);
        frame.encoder = wgpuDeviceCreateCommandEncoder(gpu.device, NULL);
      }
    }
    if (pcm) {
      float data[1600];
      motorPCM(data, 1600, sqrt(speed));
      require(fwrite(data, sizeof(float), 1600, pcm) == 1600, "audio output");
    }
    filmPass(&film, &frame, true, true);
    require(!g2_finish_pass(&frame), "film export");
  }
  if (pcm)
    fclose(pcm);
}
int main(int argc, char **argv) {
  const char *path = NULL;
  int ticks = 0, frames = 0;
  bool test = false, inspect = false, offline = false;
  int requestedSamples = 8;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--capture") && i + 1 < argc)
      path = argv[++i];
    else if (!strcmp(argv[i], "--pcm") && i + 1 < argc)
      pcmPath = argv[++i];
    else if (!strcmp(argv[i], "--cinematic"))
      cinematic = true;
    else if (!strcmp(argv[i], "--film")) {
      offline = true;
      mode = SHOW;
    } else if (!strcmp(argv[i], "--samples") && i + 1 < argc)
      requestedSamples = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--view") && i + 1 < argc)
      filmView = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--speed") && i + 1 < argc)
      speed = atof(argv[++i]);
    else if (!strcmp(argv[i], "--shutter") && i + 1 < argc)
      shutter = atof(argv[++i]);
    else if (!strcmp(argv[i], "--ticks") && i + 1 < argc)
      ticks = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--frames") && i + 1 < argc)
      frames = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--track") && i + 1 < argc)
      track = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--test"))
      test = true;
    else if (!strcmp(argv[i], "--landing")) {
      inspect = true;
      mode = SHOW;
      ticks = 400;
    } else if (!strcmp(argv[i], "--race"))
      mode = RACE;
    else if (!strcmp(argv[i], "--watch"))
      mode = SHOW;
    else if (!strcmp(argv[i], "--shop"))
      mode = BENCH;
    else {
      printf(
          "roost [--race | --watch | --shop | --landing] [--track 0..2] "
          "[--ticks N] [--frames N] [--capture path.png] [--test] "
          "[--cinematic] [--film "
          "--view 0..4 --samples N --speed 0..1 --shutter 0..1 --pcm file]\n");
      return strcmp(argv[i], "--help") ? 2 : 0;
    }
  }
  cinematic = cinematic || offline;
  samples = offline ? requestedSamples : 0;
  if (offline)
    require(path && frames >= 0 && ticks >= 0 &&
                (frames <= 1 || !strcmp(path, "-")) && mode == SHOW &&
                !inspect && !test && samples >= 1 && samples <= 64 &&
                speed > 0 && speed <= 1 && shutter >= 0 && shutter <= 1 &&
                filmView >= 0 && filmView <= 4,
            "use --film --capture path.png or --capture -");
  require(ticks >= 0 && frames >= 0, "negative frame or tick count");
  require(track >= 0 && track <= 2, "track must be 0..2");
  require(!g2_open_pass(&gpu, W, H, path), "wgpu open failed");
  if (gpu.window)
    SDL_SetWindowTitle(gpu.window, "ROOST RC   /   Bloodrush");
  initGPU();

  live.active = live3dOpen(asset("libroost.so"));
  require(live.active && bindGame(live.active, &api) && compatible(api),
          "incompatible Blood module");
  const char *manifest = getenv("BLOODRUSH_LIVE3D");
  Uint64 nextPoll = 0;
  if (!path) {
    openAudio();
    SDL_InitSubSystem(SDL_INIT_GAMEPAD);
  }
  SDL_Gamepad *pad = NULL;
  game = api.new(track);
  require(game, "course");
  loadMesh(0);
  loadMesh(1);
  loadMesh(2);
  loadMesh(7);
  start(mode);
  for (int i = 0; i < ticks; i++)
    step(1, 0, 0, 0);
  if (test) {
    testDrive();
    closeGame();
    return 0;
  }
  if (samples) {
    movie(frames ? frames : 1, ticks);
    closeGame();
    return 0;
  }
  if (inspect)
    landing();
  bool quit = false;
  double last = SDL_GetTicksNS() * 1e-9, carry = 0, steer = 0;
  do {
    if (manifest && !replay && SDL_GetTicks() >= nextPoll) {
      nextPoll = SDL_GetTicks() + 250;
      if (live3dPoll(&live, manifest, swapGame))
        last = SDL_GetTicksNS() * 1e-9;
    }
    SDL_Event e;
    while (!path && SDL_PollEvent(&e)) {
      if (e.type == SDL_EVENT_GAMEPAD_ADDED && !pad)
        pad = SDL_OpenGamepad(e.gdevice.which);
      if (e.type == SDL_EVENT_GAMEPAD_REMOVED && pad &&
          SDL_GetGamepadID(pad) == e.gdevice.which) {
        SDL_CloseGamepad(pad);
        pad = NULL;
      }
      if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        switch (e.gbutton.button) {
        case SDL_GAMEPAD_BUTTON_START:
          command(mode == GARAGE ? SDLK_RETURN : SDLK_P, &quit);
          break;
        case SDL_GAMEPAD_BUTTON_SOUTH:
          if (mode == GARAGE)
            command(SDLK_RETURN, &quit);
          break;
        case SDL_GAMEPAD_BUTTON_EAST:
          command(SDLK_ESCAPE, &quit);
          break;
        case SDL_GAMEPAD_BUTTON_WEST:
          command(SDLK_R, &quit);
          break;
        case SDL_GAMEPAD_BUTTON_NORTH:
          command(SDLK_C, &quit);
          break;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
          command(mode == GARAGE ? SDLK_A : SDLK_X, &quit);
          break;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
          command(mode == GARAGE ? SDLK_D : SDLK_T, &quit);
          break;
        }
      }
      if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST && mode == RACE)
        paused = true;
      if (e.type == SDL_EVENT_QUIT ||
          e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
        quit = true;
      if (e.type == SDL_EVENT_MOUSE_MOTION &&
          (e.motion.state & SDL_BUTTON_LMASK)) {
        if (view < 4)
          view = 4;
        az -= e.motion.xrel * .005;
        el = fmax(.04, fmin(1.5, el + e.motion.yrel * .004));
      }
      if (e.type == SDL_EVENT_MOUSE_WHEEL)
        zoom = fmin(2, fmax(.5, zoom * exp(-e.wheel.y * .1)));
      if (e.type != SDL_EVENT_KEY_DOWN || e.key.repeat)
        continue;
      SDL_Keycode key = e.key.key;
      command(key, &quit);
    }
    double now = SDL_GetTicksNS() * 1e-9;
    if (!path && replay) {
      if (playing)
        scrub(seek + fmin(.1, now - last) * 60 * (slow ? .125 : 1));
    } else if (!path && !paused) {
      const bool *k = SDL_GetKeyboardState(NULL);
      double goal = (k[SDL_SCANCODE_A] || k[SDL_SCANCODE_LEFT]) -
                    (k[SDL_SCANCODE_D] || k[SDL_SCANCODE_RIGHT]);
      if (mode == BENCH)
        goal = k[SDL_SCANCODE_A] - k[SDL_SCANCODE_D];
      carry += fmin(.15, now - last) * (slow ? .25 : 1);
      while (carry >= 1. / 60) {
        steer += fmax(-.115, fmin(.115, goal - steer));
        double gas = k[SDL_SCANCODE_W] || (mode != BENCH && k[SDL_SCANCODE_UP]);
        double brake = k[SDL_SCANCODE_SPACE], turn = steer;
        bool hand = k[SDL_SCANCODE_E];
        if (pad) {
          double stick =
              -SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) / 32767.;
          if (fabs(stick) > .105)
            turn = copysign((fabs(stick) - .105) / .895, stick);
          gas = fmax(gas,
                     SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) /
                         32767.);
          brake = fmax(brake,
                       SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) /
                           32767.);
          hand |= SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH);
        }
        step(gas -
                 (k[SDL_SCANCODE_S] || (mode != BENCH && k[SDL_SCANCODE_DOWN])),
             turn, brake, hand);
        carry -= 1. / 60;
      }
    }
    engineSound();
    last = now;
    require(!render(), "draw failed");
    if (frames > 0 && !--frames)
      quit = true;
  } while (!path && !quit);
  printf("%s tick %.0f, %.2f km/h, P%.0f\n", tracks[track], state[0],
         state[43] * 3.6, state[73]);
  if (pad)
    SDL_CloseGamepad(pad);
  closeGame();
  return 0;
}
