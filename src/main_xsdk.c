// PANELKA Xbox 360 backend (xsdk): splash, GPU/present, gamepad, procedural
// audio thread. All gameplay lives behind game.h; this file only moves pixels,
// sound and controller state in/out. Structure follows xsdk samples/cube.
// The map is uploaded once; what moves goes into one of FRAMES sets of buffers,
// each reused only after a fence says the GPU has read it.
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#include "game.h"
#include "panelka_shaders.h"
#include "version.h"

#include "xsdk/audio.h"
#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/present.h"
#include "xsdk/shader.h"
#include "xsdk/splash.h"
#include "xsdk/texture.h"
#include "xsdk/thread.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

enum {
  SPLASH_MS = 2000,
  BUFFERS = 2,
  SWAP_INTERVAL = 1,
  BEGIN_TIMEOUT_MS = 5000,
  FENCE_TIMEOUT_MS = 1000,
  CLEAR_ARGB = 0xFF757A7D,
  FRAMES = 3,
  STRIDE_BYTES = sizeof(GameVertex),
  MAX_INDEX_SLICE = 60000,
  FEEDER_STACK_BYTES = 64 * 1024,
  AUDIO_FEED_WAIT_MS = 100,
};

static const int64_t JOIN_TIMEOUT = -50000000; // 100 ns units: 5 s

typedef struct {
  float m[16];
} Matrix;

// Push constants, layout must match panel.vert/panel.frag exactly.
typedef struct {
  float mvp[16];
  float fog[4];       // rgb at the horizon, density
  float eye[4];
  float flash_dir[4]; // xyz, w: 1 when it is on
} Push;

typedef struct {
  volatile uint32_t *verts[GAME_CHUNKS];
  volatile uint32_t *indices[GAME_CHUNKS];
  uint32_t fence;
  bool used;
} FrameBuffers;

typedef struct {
  XsdkShader vertex;
  XsdkShader pixel;
  XsdkTexture texture, sky_texture, light_texture;
  XsdkTexture light_views[8][8]; /* 16..2048, preflighted views of one allocation */
  XsdkSamplerState sampler, sky_sampler, light_sampler;
  XsdkDepthStencilState depth_solid;   // test and write
  XsdkDepthStencilState depth_blended; // test only
  XsdkDepthStencilState depth_off;     // HUD
  XsdkBlendState blend_off, blend_on;  // on: premultiplied
  volatile uint32_t *map_verts;
  volatile uint32_t *map_indices;
  uint32_t map_vert_bytes;
  FrameBuffers frames[FRAMES];
} Title;

// GLSL location -> D3D9 usage mapping in xsc (docs/xsc.md "Interface
// conventions"): 0=POSITION, 1=COLOR, 2=TEXCOORD0, 3+=TEXCOORD(idx-2).
// So panel.vert's location 3 (a_normal) is fetched as TEXCOORD 1, NOT
// NORMAL; supplying XSDK_USAGE_NORMAL here makes
// xsdk_shader_set_vertex_layout fail with
// "the vertex layout lacks an input the shader fetches" (seen on console
// in v0.1.0). GameVertex order is pos/color/uv/normal, hence offsets below.
static const XsdkVertexElement vertex_layout[] = {
  { .usage = XSDK_USAGE_POSITION, .usage_index = 0, .format = XSDK_VERTEX_FLOAT3, .offset_bytes = 0 },
  { .usage = XSDK_USAGE_COLOR, .usage_index = 0, .format = XSDK_VERTEX_FLOAT4, .offset_bytes = 12 },
  { .usage = XSDK_USAGE_TEXCOORD, .usage_index = 0, .format = XSDK_VERTEX_FLOAT2, .offset_bytes = 28 },
  { .usage = XSDK_USAGE_TEXCOORD, .usage_index = 1, .format = XSDK_VERTEX_FLOAT3, .offset_bytes = 36 },
  { .usage = XSDK_USAGE_TEXCOORD, .usage_index = 2, .format = XSDK_VERTEX_FLOAT2, .offset_bytes = 48 },
};
_Static_assert(offsetof(GameVertex, color) == 12 && offsetof(GameVertex, uv) == 28 && offsetof(GameVertex, normal) == 36 &&
                 offsetof(GameVertex, light_uv) == 48 && sizeof(GameVertex) == 56,
               "vertex_layout must match GameVertex");

static GameFrame frame_storage;
static uint32_t passed_count, failed_count;

static void check(const char *name, bool passed)
{
  xsdk_log_write("%s: %s", passed ? "PASS" : "FAIL", name);
  passed_count += passed ? 1 : 0;
  failed_count += passed ? 0 : 1;
}

// Writes words into GPU memory with volatile 32-bit stores, then drops the
// GPU's cached copy (samples/cube pattern).
static void write_gpu(volatile uint32_t *memory, const void *data, uint32_t size_bytes)
{
  const uint32_t *words = (const uint32_t *)data;
  uint32_t count = size_bytes / 4;
  for (uint32_t i = 0; i < count; i++)
    memory[i] = words[i];
  xsdk_gpu_invalidate(xsdk_gpu_address(memory), size_bytes);
}

static Matrix multiply(const Matrix *a, const Matrix *b)
{
  Matrix product;
  for (uint32_t column = 0; column < 4; column++) {
    for (uint32_t row = 0; row < 4; row++) {
      float sum = 0.0f;
      for (uint32_t k = 0; k < 4; k++)
        sum += a->m[k * 4 + row] * b->m[column * 4 + k];
      product.m[column * 4 + row] = sum;
    }
  }
  return product;
}

static void look_basis(const GamePlayerState *st, float fwd[3], float right[3], float up[3])
{
  float cp = cosf(st->pitch); // pitch stays short of straight up and down
  fwd[0] = sinf(st->yaw) * cp;
  fwd[1] = sinf(st->pitch);
  fwd[2] = -cosf(st->yaw) * cp;
  right[0] = cosf(st->yaw);
  right[1] = 0.0f;
  right[2] = sinf(st->yaw);
  up[0] = right[1] * fwd[2] - right[2] * fwd[1];
  up[1] = right[2] * fwd[0] - right[0] * fwd[2];
  up[2] = right[0] * fwd[1] - right[1] * fwd[0];
}

static Matrix view_matrix(const float eye[3], const float right[3], const float up[3], const float fwd[3])
{
  Matrix v = { {
    right[0], up[0], -fwd[0], 0.0f,
    right[1], up[1], -fwd[1], 0.0f,
    right[2], up[2], -fwd[2], 0.0f,
    -(right[0] * eye[0] + right[1] * eye[1] + right[2] * eye[2]),
    -(up[0] * eye[0] + up[1] * eye[1] + up[2] * eye[2]),
    (fwd[0] * eye[0] + fwd[1] * eye[1] + fwd[2] * eye[2]),
    1.0f,
  } };
  return v;
}

static Matrix perspective_matrix(float aspect)
{
  const float fov = 1.0f;
  const float near_plane = 0.08f;
  const float far_plane = 260.0f;
  float f = 1.0f / tanf(fov * 0.5f);
  float fz = far_plane / (near_plane - far_plane);
  Matrix p = { { f / aspect, 0, 0, 0, 0, f, 0, 0, 0, 0, fz, -1, 0, 0, near_plane * fz, 0 } };
  return p;
}

// HUD pixels, y down, to clip space. Pixel centres sit on whole coordinates
// (PIX_CENTER_D3D), so everything moves half a pixel up and left: then texels
// of glyphs fall exactly on pixels.
static Matrix hud_matrix(void)
{
  const float sx = 2.0f / GAME_HUD_W, sy = -2.0f / GAME_HUD_H;
  Matrix m = { { sx, 0, 0, 0, 0, sy, 0, 0, 0, 0, 1, 0, -1.0f - 0.5f * sx, 1.0f - 0.5f * sy, 0, 1 } };
  return m;
}

static float since_ms(const struct timespec *from)
{
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (float)(now.tv_sec - from->tv_sec) * 1000.0f + (float)(now.tv_nsec - from->tv_nsec) / 1e6f;
}

/* All views are initialized before the first playable frame. Map switching
 * cannot allocate/fail halfway through a mesh+atlas+lightmap upload. Every
 * view shares one bounded 16 MiB buffer; upload only after ALL reader fences. */
static bool create_lightmap(Title *t)
{
  NTSTATUS status = xsdk_texture_create(&t->light_texture, XSDK_FORMAT_A8R8G8B8, 2048, 2048, 1, true);
  if (!NT_SUCCESS(status)) return false;
  volatile uint32_t *memory = t->light_texture.texels;
  uint32_t available = t->light_texture.size_bytes;
  for (unsigned y = 0; y < 8; y++) for (unsigned x = 0; x < 8; x++) {
    XsdkTexture *view = &t->light_views[y][x];
    status = xsdk_texture_init(view, XSDK_FORMAT_A8R8G8B8, 16u << x, 16u << y, 1, true);
    if (!NT_SUCCESS(status) || view->size_bytes > available) return false;
    xsdk_texture_attach(view, memory);
  }
  const XsdkSampler sampler = { .mag_filter = XSDK_FILTER_LINEAR, .min_filter = XSDK_FILTER_LINEAR,
    .mip_filter = XSDK_FILTER_POINT, .address_u = XSDK_ADDRESS_CLAMP, .address_v = XSDK_ADDRESS_CLAMP };
  xsdk_texture_sampler_state(&t->light_sampler, &sampler); return true;
}
static void upload_lightmap(Title *t)
{
  unsigned w, h; const uint32_t *pixels = game_lightmap_pixels(&w, &h);
  static uint32_t neutral[16 * 16];
  if (!pixels) {
    for (unsigned i = 0; i < 16 * 16; i++) neutral[i] = 0xff808080u;
    pixels = neutral; w = h = 16;
  }
  unsigned x = 0, y = 0;
  while ((16u << x) < w) x++;
  while ((16u << y) < h) y++;
  t->light_texture = t->light_views[y][x];
  xsdk_texture_upload(&t->light_texture, 0, pixels, w * 4);
  xsdk_gpu_invalidate(t->light_texture.address, t->light_texture.size_bytes);
}

static bool make_title(Title *t)
{
  struct timespec from;
  clock_gettime(CLOCK_MONOTONIC, &from);
  char map_message[320];
  bool external_map = game_init_map("game:/levels/start.pmap", map_message, sizeof map_message);
  if (!external_map) {
    xsdk_log_write("panelka: game:/levels/start.pmap: %s", map_message);
    external_map = game_init_map("levels/start.pmap", map_message, sizeof map_message);
  }
  if (external_map) xsdk_log_write("panelka: external map loaded: %s", map_message);
  else {
    xsdk_log_write("panelka: relative map unavailable: %s; using original embedded map", map_message);
    game_init();
  }
  int available=game_maps_scan("game:/levels");
  if(available<=1)available=game_maps_scan("levels");
  xsdk_log_write("panelka: %d selectable maps (including labelled embedded fallback)",available);
  game_menu_show(true);
  xsdk_log_write("panelka: atlas and map built in %u ms", (unsigned)(since_ms(&from) + 0.5f));
  NTSTATUS status = xsdk_shader_load(&t->vertex, panel_vert.container, panel_vert.container_bytes);
  if (NT_SUCCESS(status))
    status = xsdk_shader_load(&t->pixel, panel_frag.container, panel_frag.container_bytes);
  if (NT_SUCCESS(status))
    status = xsdk_shader_set_vertex_layout(&t->vertex, vertex_layout,
                                           sizeof vertex_layout / sizeof vertex_layout[0],
                                           (const uint32_t[]){ STRIDE_BYTES });
  if (!NT_SUCCESS(status)) {
    xsdk_log_write("panelka: shader load failed: 0x%08X", (unsigned)status);
    return false;
  }
  const XsdkDepthStencil solid = { .depth_test = true, .depth_write = true, .depth_compare = XSDK_COMPARE_LESS_EQUAL };
  const XsdkDepthStencil blended = { .depth_test = true, .depth_write = false, .depth_compare = XSDK_COMPARE_LESS_EQUAL };
  const XsdkDepthStencil off = { .depth_test = false, .depth_write = false, .depth_compare = XSDK_COMPARE_LESS_EQUAL };
  xsdk_gpu_depth_stencil_state(&t->depth_solid, &solid);
  xsdk_gpu_depth_stencil_state(&t->depth_blended, &blended);
  xsdk_gpu_depth_stencil_state(&t->depth_off, &off);
  const XsdkBlend plain = { XSDK_BLEND_ONE, XSDK_BLEND_ZERO, XSDK_BLEND_OP_ADD, XSDK_BLEND_ONE, XSDK_BLEND_ZERO, XSDK_BLEND_OP_ADD,
                            XSDK_WRITE_ALL, false };
  const XsdkBlend over = { XSDK_BLEND_ONE, XSDK_BLEND_ONE_MINUS_SRC_ALPHA, XSDK_BLEND_OP_ADD,
                           XSDK_BLEND_ONE, XSDK_BLEND_ONE_MINUS_SRC_ALPHA, XSDK_BLEND_OP_ADD, XSDK_WRITE_ALL, false };
  xsdk_gpu_blend_state(&t->blend_off, &plain);
  xsdk_gpu_blend_state(&t->blend_on, &over);

  status = xsdk_texture_create(&t->texture, XSDK_FORMAT_A8R8G8B8, GAME_ATLAS_SIZE, GAME_ATLAS_SIZE, 1, true);
  if (!NT_SUCCESS(status)) {
    xsdk_log_write("panelka: xsdk_texture_create failed: 0x%08X", (unsigned)status);
    return false;
  }
  xsdk_texture_upload(&t->texture, 0, game_atlas(), GAME_ATLAS_SIZE * 4);
  xsdk_gpu_invalidate(t->texture.address, t->texture.size_bytes);
  const XsdkSampler sampler = { .mag_filter = XSDK_FILTER_POINT,
                                .min_filter = XSDK_FILTER_POINT,
                                .mip_filter = XSDK_FILTER_POINT,
                                .address_u = XSDK_ADDRESS_WRAP,
                                .address_v = XSDK_ADDRESS_WRAP };
  xsdk_texture_sampler_state(&t->sampler, &sampler);

  status=xsdk_texture_create(&t->sky_texture,XSDK_FORMAT_A8R8G8B8,1024,512,1,true);
  if(!NT_SUCCESS(status)){xsdk_log_write("panelka: sky texture allocation failed");return false;}
  if(game_sky_pixels()) {
    xsdk_texture_upload(&t->sky_texture,0,game_sky_pixels(),1024*4);
    xsdk_gpu_invalidate(t->sky_texture.address,t->sky_texture.size_bytes);
  }
  const XsdkSampler sky_sampler={.mag_filter=XSDK_FILTER_LINEAR,.min_filter=XSDK_FILTER_LINEAR,.mip_filter=XSDK_FILTER_POINT,
                                 .address_u=XSDK_ADDRESS_WRAP,.address_v=XSDK_ADDRESS_CLAMP};
  xsdk_texture_sampler_state(&t->sky_sampler,&sky_sampler);
  if (!create_lightmap(t)) { xsdk_log_write("panelka: lightmap allocation/view preflight failed"); return false; }
  upload_lightmap(t);
  GameMesh map;
  game_world_mesh(&map);
  t->map_vert_bytes = map.vert_count * STRIDE_BYTES;
  /* One bounded allocation, reused on map changes only AFTER every in-flight
   * frame fence completes. No leak or per-map GPU allocator fragmentation. */
  t->map_verts = xsdk_gpu_alloc(GAME_WORLD_MAX_QUADS*4u*STRIDE_BYTES);
  t->map_indices = xsdk_gpu_alloc(GAME_WORLD_MAX_QUADS*6u*4u);
  if(t->map_verts)write_gpu(t->map_verts,map.verts,t->map_vert_bytes);
  if(t->map_indices)write_gpu(t->map_indices,map.indices,map.index_count*4);
  bool allocated = t->map_verts && t->map_indices;
  for (uint32_t f = 0; f < FRAMES; f++)
    for (int i = 0; i < GAME_CHUNKS; i++) {
      t->frames[f].verts[i] = xsdk_gpu_alloc(GAME_CHUNK_VERTS * STRIDE_BYTES);
      t->frames[f].indices[i] = xsdk_gpu_alloc(GAME_CHUNK_INDICES * 4);
      allocated = allocated && t->frames[f].verts[i] && t->frames[f].indices[i];
    }
  if (!allocated) {
    xsdk_log_write("panelka: xsdk_gpu_alloc failed");
    return false;
  }
  xsdk_log_write("panelka: map uploaded, %u vertices, %u indices", (unsigned)map.vert_count, (unsigned)map.index_count);
  check("panelka: shaders, atlas texture and GPU buffers ready", true);
  return true;
}

static void load_requested_map(Title *t,const char *path)
{
  for(unsigned i=0;i<FRAMES;i++)if(t->frames[i].used) {
    NTSTATUS status=xsdk_gpu_wait(t->frames[i].fence,FENCE_TIMEOUT_MS);
    if(status!=STATUS_SUCCESS) {
      xsdk_log_write("panelka: map switch cancelled: GPU fence %08X",(unsigned)status);
      game_map_complete(false,"GPU fence timeout. Current map kept; try again.");return;
    }
    t->frames[i].used=false;
  }
  char message[320];bool ok=true;
  if(path[0])ok=game_init_map(path,message,sizeof message);
  else {game_init();strcpy(message,"embedded campaign");}
  if(ok) {
    upload_lightmap(t);
    GameMesh map;game_world_mesh(&map);t->map_vert_bytes=map.vert_count*STRIDE_BYTES;
    write_gpu(t->map_verts,map.verts,t->map_vert_bytes);write_gpu(t->map_indices,map.indices,map.index_count*4);
    xsdk_texture_upload(&t->texture,0,game_atlas(),GAME_ATLAS_SIZE*4);
    xsdk_gpu_invalidate(t->texture.address,t->texture.size_bytes);
    if(game_sky_pixels()) {
      xsdk_texture_upload(&t->sky_texture,0,game_sky_pixels(),1024*4);
      xsdk_gpu_invalidate(t->sky_texture.address,t->sky_texture.size_bytes);
    }
  }
  xsdk_log_write("panelka: map switch %s: %s",ok?"OK":"FAILED",message);
  game_map_complete(ok,message);
}

// --- Procedural audio --------------------------------------------------------
// One feeder thread (samples/sound pattern). Main thread publishes intent via
// atomic milli-units; the feeder synthesizes wind (filtered noise, level from
// fog density), noise bursts (steps/landings/breaks) and simple tones.
static uint32_t g_wind_milli;
static uint32_t g_hiss_milli; // extinguisher jet
static uint32_t g_burst_req; // gain * 1000
static uint32_t g_tone_req;  // freq * 10

static void audio_burst(float gain)
{
  __atomic_store_n(&g_burst_req, (uint32_t)(gain * 1000.0f), __ATOMIC_RELAXED);
}

static void audio_tone(float hz)
{
  __atomic_store_n(&g_tone_req, (uint32_t)(hz * 10.0f), __ATOMIC_RELAXED);
}

static uint32_t audio_feed(void *context)
{
  (void)context;
  uint32_t rng = 22222u;
  float wind_lp = 0.0f, hiss = 0.0f, hiss_lp = 0.0f;
  float burst_env = 0.0f;
  float tone_phase = 0.0f;
  float tone_env = 0.0f;
  float tone_freq = 220.0f;
  for (;;) {
    float *frame;
    const NTSTATUS status = xsdk_audio_next_frame(AUDIO_FEED_WAIT_MS, &frame);
    if (status == STATUS_IO_TIMEOUT)
      continue;
    if (status != STATUS_SUCCESS)
      return 0;
    uint32_t tone_req = __atomic_exchange_n(&g_tone_req, 0, __ATOMIC_RELAXED);
    if (tone_req) {
      tone_freq = (float)tone_req / 10.0f;
      tone_env = 1.0f;
    }
    uint32_t burst_req = __atomic_exchange_n(&g_burst_req, 0, __ATOMIC_RELAXED);
    if (burst_req) {
      float g = (float)burst_req / 1000.0f;
      if (g > burst_env)
        burst_env = g;
    }
    float wind_gain = (float)__atomic_load_n(&g_wind_milli, __ATOMIC_RELAXED) / 1000.0f;
    float hiss_gain = (float)__atomic_load_n(&g_hiss_milli, __ATOMIC_RELAXED) / 1000.0f;
    for (uint32_t sample = 0; sample < XSDK_AUDIO_FRAME_SAMPLES; sample++) {
      rng = rng * 1664525u + 1013904223u;
      float white = ((float)(rng >> 8) / 16777216.0f) * 2.0f - 1.0f;
      wind_lp += (white - wind_lp) * 0.045f;
      hiss += (hiss_gain - hiss) * 0.0012f; // eases in and out: no clicks
      hiss_lp += (white - hiss_lp) * 0.35f;
      burst_env *= 0.99965f;
      tone_env *= 0.99955f;
      tone_phase += tone_freq / (float)XSDK_AUDIO_RATE_HZ * 6.2831853f;
      if (tone_phase > 6.2831853f)
        tone_phase -= 6.2831853f;
      float value = wind_lp * wind_gain + hiss_lp * hiss + white * burst_env * 0.8f + sinf(tone_phase) * tone_env * 0.32f;
      if (value > 0.95f)
        value = 0.95f;
      if (value < -0.95f)
        value = -0.95f;
      for (uint32_t channel = 0; channel < XSDK_AUDIO_CHANNELS; channel++) {
        float out = 0.0f;
        if (channel == XSDK_AUDIO_FRONT_LEFT || channel == XSDK_AUDIO_FRONT_RIGHT)
          out = value;
        else if (channel == XSDK_AUDIO_CENTER)
          out = value * 0.35f;
        frame[channel * XSDK_AUDIO_FRAME_SAMPLES + sample] = out;
      }
    }
    xsdk_audio_queue_frame();
  }
}

static HANDLE start_audio(void)
{
  NTSTATUS status = xsdk_audio_open(0);
  if (!NT_SUCCESS(status)) {
    xsdk_log_write("panelka: xsdk_audio_open failed: 0x%08X (continuing silent)", (unsigned)status);
    return 0;
  }
  HANDLE feeder = 0;
  status = xsdk_thread_create(&feeder, FEEDER_STACK_BYTES, audio_feed, NULL);
  if (!NT_SUCCESS(status)) {
    xsdk_log_write("panelka: xsdk_thread_create failed: 0x%08X (continuing silent)", (unsigned)status);
    return 0;
  }
  return feeder;
}

static void stop_audio(HANDLE feeder)
{
  if (!feeder)
    return;
  const NTSTATUS status = xsdk_audio_close();
  if (!NT_SUCCESS(status))
    xsdk_log_write("panelka: xsdk_audio_close failed: 0x%08X", (unsigned)status);
  const NTSTATUS joined = NtWaitForSingleObjectEx(feeder, USER_MODE, 0, &JOIN_TIMEOUT);
  if (joined != STATUS_SUCCESS)
    xsdk_log_write("panelka: audio feeder didn't end: 0x%08X", (unsigned)joined);
  (void)NtClose(feeder);
}

static void route_audio_events(uint32_t events)
{
  if (events & EV_STEP)
    audio_burst(0.22f);
  if (events & EV_LAND)
    audio_burst(0.75f);
  if (events & EV_JUMP)
    audio_burst(0.3f);
  if (events & EV_BREAK)
    audio_burst(1.0f);
  if (events & EV_STRIKE) { // iron on concrete
    audio_burst(0.6f);
    audio_tone(1180.0f);
  } else if (events & EV_ITEM_USE) {
    audio_tone(180.0f);
  }
  if (events & EV_CHECKPOINT)
    audio_tone(440.0f);
  if (events & EV_PICKUP)
    audio_tone(740.0f);
  if (events & EV_CAUGHT) {
    audio_tone(92.0f);
    audio_burst(0.7f);
  }
  if (events & EV_WIN)
    audio_tone(523.0f);
}

// --- Drawing -----------------------------------------------------------------
static uint32_t debug_draw_calls, debug_triangles;
static void draw_indices(volatile uint32_t *indices, uint32_t first, uint32_t count)
{
  uint32_t address = xsdk_gpu_address(indices) + first * 4;
  for (uint32_t done = 0; done < count; done += MAX_INDEX_SLICE) {
    uint32_t take = count - done < MAX_INDEX_SLICE ? count - done : MAX_INDEX_SLICE;
    xsdk_gpu_draw_indexed(XSDK_PRIMITIVE_TRIANGLE_LIST, address + done * 4, take, true);
    debug_draw_calls++; debug_triangles += take / 3;
  }
}

static void draw_map(const Title *t, const GameRange *ranges, uint32_t count)
{
  if (count == 0)
    return;
  xsdk_gpu_set_vertices(0, xsdk_gpu_address(t->map_verts), t->map_vert_bytes);
  for (uint32_t i = 0; i < count; i++)
    draw_indices(t->map_indices, ranges[i].first, ranges[i].count);
}

static void draw_chunk(const FrameBuffers *b, int i)
{
  const GameChunk *c = &frame_storage.chunk[i];
  if (c->index_count == 0)
    return;
  write_gpu(b->verts[i], c->verts, c->vert_count * STRIDE_BYTES);
  write_gpu(b->indices[i], c->indices, c->index_count * 4);
  xsdk_gpu_set_vertices(0, xsdk_gpu_address(b->verts[i]), c->vert_count * STRIDE_BYTES);
  draw_indices(b->indices[i], 0, c->index_count);
}

static void set_pass(const XsdkDepthStencilState *depth, const XsdkBlendState *blend)
{
  xsdk_gpu_set_depth_stencil(depth);
  xsdk_gpu_set_blend(blend);
}

static void draw_frame(Title *t, uint32_t address, uint32_t width, uint32_t height, uint32_t frame)
{
  // run() obtained this set only after STATUS_SUCCESS, before present_begin.
  FrameBuffers *b = &t->frames[frame % FRAMES];

  GamePlayerState st;
  game_player_state(&st);
  float eye[3] = { st.pos[0], st.pos[1] + st.eye_height, st.pos[2] };
  float fwd[3], right[3], up[3];
  look_basis(&st, fwd, right, up);
  Matrix view = view_matrix(eye, right, up, fwd);
  Matrix proj = perspective_matrix((float)width / (float)height);
  Matrix mvp = multiply(&proj, &view);

  Push push;
  memset(&push, 0, sizeof push);
  memcpy(push.mvp, mvp.m, sizeof mvp.m);
  push.fog[0] = 0.46f; // host_main.c has the same colour
  push.fog[1] = 0.48f;
  push.fog[2] = 0.49f;
  push.fog[3] = st.fog_density;
  for (int k = 0; k < 3; k++) {
    push.eye[k] = eye[k];
    push.flash_dir[k] = fwd[k];
  }
  push.flash_dir[3] = st.flashlight ? 1.0f : 0.0f;

  // A resolve leaves no target/depth/shaders/texture behind: set all each frame.
  xsdk_gpu_set_target(width, height);
  xsdk_gpu_set_shaders(&t->vertex, &t->pixel);
  xsdk_built_shader_set_literals(&panel_vert);
  xsdk_built_shader_set_literals(&panel_frag);
  xsdk_gpu_set_texture(PANEL_FRAG_SAMPLER_0_0, &t->texture, &t->sampler);
  xsdk_gpu_set_texture(PANEL_FRAG_SAMPLER_0_1, &t->light_texture, &t->light_sampler);
  // VS and PS float constants are separate register banks (gpu_constants.c):
  // panel.frag reads fog, eye and flashDir from its own, so Push goes to both.
  xsdk_gpu_set_vertex_constants(PANEL_VERT_PUSH, (const float *)&push, PANEL_VERT_PUSH_REGISTERS);
  xsdk_gpu_set_pixel_constants(PANEL_FRAG_PUSH, (const float *)&push, PANEL_FRAG_PUSH_REGISTERS);

  // The order game.h asks for. A panorama is a real sky pass: opaque, unlit,
  // depth-off, centred on the eye. It cannot occlude the map or receive fog.
  if(frame_storage.chunk[GAME_SKY].index_count) {
    xsdk_gpu_set_texture(PANEL_FRAG_SAMPLER_0_0,&t->sky_texture,&t->sky_sampler);
    set_pass(&t->depth_off,&t->blend_off);draw_chunk(b,GAME_SKY);
    xsdk_gpu_set_texture(PANEL_FRAG_SAMPLER_0_0,&t->texture,&t->sampler);
  }
  set_pass(&t->depth_solid, &t->blend_off);
  draw_map(t, frame_storage.solid, frame_storage.solid_count);
  draw_chunk(b, GAME_SOLID);
  set_pass(&t->depth_blended, &t->blend_on);
  draw_map(t, frame_storage.decal, frame_storage.decal_count);
  draw_chunk(b, GAME_FX);
  set_pass(&t->depth_solid, &t->blend_off);
  draw_chunk(b, GAME_HAND);
  set_pass(&t->depth_off, &t->blend_on);
  Matrix hud = hud_matrix();
  memcpy(push.mvp, hud.m, sizeof hud.m);
  xsdk_gpu_set_vertex_constants(PANEL_VERT_PUSH, (const float *)&push, PANEL_VERT_PUSH_REGISTERS);
  draw_chunk(b, GAME_HUD);
  xsdk_gpu_resolve(address, width, height, CLEAR_ARGB);
  b->fence = xsdk_gpu_fence();
  b->used = true;
}

// --- Input + main loop ---------------------------------------------------------
static float stick(int16_t value)
{
  const int32_t dead = 6000;
  if (value > dead || value < -dead)
    return (float)value / 32768.0f;
  return 0.0f;
}

static float frame_dt(struct timespec *last, float *wall_dt)
{
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  double dt = (double)(now.tv_sec - last->tv_sec) + (double)(now.tv_nsec - last->tv_nsec) / 1e9;
  *last = now;
  *wall_dt = (float)dt;
  if (dt < 0.001)
    dt = 0.001;
  if (dt > 0.05)
    dt = 0.05;
  return (float)dt;
}

static void run(Title *t, uint32_t width, uint32_t height)
{
  struct timespec last;
  clock_gettime(CLOCK_MONOTONIC, &last);
  struct timespec submitted_at = last;
  bool had_submission = false;
  float elapsed = 0.0f;
  uint16_t prev_buttons = 0;
  uint8_t prev_rt = 0;
  uint32_t frame = 0;
  int consec_fail = 0;
  bool logged_fail = false;
  float build_ms = 0.0f, logged_at = 0.0f, menu_repeat=0;
  int previous_nav=0;

  for (;;) {
    float wall_dt;
    float dt = frame_dt(&last, &wall_dt);
    elapsed += wall_dt;

    INPUT_STATE input;
    memset(&input, 0, sizeof input);
    bool pad_ok = XamInputGetState(0, 0, &input) == ERROR_SUCCESS;
    uint16_t buttons = pad_ok ? input.gamepad.buttons : 0;
    if (buttons & INPUT_GAMEPAD_BACK)
      break;
    uint16_t pressed = (uint16_t)(buttons & (uint16_t)~prev_buttons);
    uint8_t rt = pad_ok ? input.gamepad.right_trigger : 0;

    GameInput gin;
    memset(&gin, 0, sizeof gin);
    if (pad_ok) {
      gin.move_x = stick(input.gamepad.thumb_lx);
      gin.move_y = stick(input.gamepad.thumb_ly);
      gin.look_dx = stick(input.gamepad.thumb_rx) * 2.4f * dt;
      gin.look_dy = stick(input.gamepad.thumb_ry) * 1.9f * dt;
      const uint16_t chord = INPUT_GAMEPAD_LEFT_THUMB | INPUT_GAMEPAD_RIGHT_THUMB;
      gin.debug_pressed = (buttons & chord) == chord && (prev_buttons & chord) != chord;
      gin.jump = (buttons & INPUT_GAMEPAD_A) != 0;
      gin.use_held = (buttons & INPUT_GAMEPAD_X) != 0 || rt > 40;
      gin.use_pressed = (pressed & INPUT_GAMEPAD_X) != 0 || (prev_rt <= 40 && rt > 40);
      gin.swap_pressed = (pressed & INPUT_GAMEPAD_Y) != 0;
      gin.flash_pressed = (pressed & INPUT_GAMEPAD_LEFT_SHOULDER) != 0;
      gin.menu_pressed = (pressed & INPUT_GAMEPAD_START) != 0;
      gin.menu_accept = (pressed & INPUT_GAMEPAD_A) != 0;
      gin.menu_cancel = (pressed & INPUT_GAMEPAD_B) != 0;
      gin.menu_refresh = (pressed & INPUT_GAMEPAD_Y) != 0;
      gin.restart_pressed = game_menu_open() && (pressed & INPUT_GAMEPAD_X) != 0;
      int nav=0;
      if(game_menu_open()) {
        if((buttons&INPUT_GAMEPAD_DPAD_UP)||input.gamepad.thumb_ly>16000)nav=-1;
        if((buttons&INPUT_GAMEPAD_DPAD_DOWN)||input.gamepad.thumb_ly< -16000)nav=1;
      }
      menu_repeat-=dt;
      if(nav && (nav!=previous_nav || menu_repeat<=0)) {
        gin.menu_up=nav<0;gin.menu_down=nav>0;menu_repeat=nav!=previous_nav?0.35f:0.12f;
      }
      previous_nav=nav;
    }
    prev_buttons = buttons;
    prev_rt = rt;

    struct timespec logic_from; clock_gettime(CLOCK_MONOTONIC, &logic_from);
    // Physics substeps (edges fire only on the first).
    int substeps = (int)(dt / (1.0f / 120.0f)) + 1;
    if (substeps > 4)
      substeps = 4;
    float h = dt / (float)substeps;
    for (int i = 0; i < substeps; i++) {
      GameInput step_in = gin;
      if (i > 0) {
        step_in.debug_pressed = false;
        step_in.use_pressed = false;
        step_in.swap_pressed = false;
        step_in.flash_pressed = false;
        step_in.restart_pressed = false;
        step_in.menu_pressed=step_in.menu_up=step_in.menu_down=step_in.menu_accept=step_in.menu_cancel=step_in.menu_refresh=false;
      }
      game_step(&step_in, h);
    }
    float logic_ms = since_ms(&logic_from);
    char requested_map[1024];
    if(game_map_request(requested_map,sizeof requested_map))load_requested_map(t,requested_map);
    route_audio_events(game_poll_events());
    {
      GamePlayerState st;
      game_player_state(&st);
      float wind = (st.fog_density - 0.036f) / 0.38f;
      if (wind < 0.0f)
        wind = 0.0f;
      if (wind > 1.0f)
        wind = 1.0f;
      __atomic_store_n(&g_wind_milli, (uint32_t)((0.05f + wind * 0.3f) * 1000.0f), __ATOMIC_RELAXED);
      __atomic_store_n(&g_hiss_milli, st.spraying ? 260u : 0u, __ATOMIC_RELAXED);
    }

    FrameBuffers *buffers=&t->frames[frame%FRAMES];
    if(buffers->used){
      const NTSTATUS waited=xsdk_gpu_wait(buffers->fence,FENCE_TIMEOUT_MS);
      if(waited!=STATUS_SUCCESS){
        if(!logged_fail){xsdk_log_write("panelka: frame fence wait failed: 0x%08X",(unsigned)waited);logged_fail=true;}
        if(++consec_fail>120)break;
        continue; /* A timeout is NOT permission to overwrite GPU-owned memory. */
      }
      buffers->used=false;
    }
    uint32_t address = 0;
    const NTSTATUS status = xsdk_present_begin(&address, BEGIN_TIMEOUT_MS);
    if (status!=STATUS_SUCCESS) {
      if (!logged_fail) {
        xsdk_log_write("panelka: xsdk_present_begin failed: 0x%08X", (unsigned)status);
        logged_fail = true;
      }
      if (++consec_fail > 120)
        break;
      continue;
    }
    consec_fail = 0;

    struct timespec from;
    clock_gettime(CLOCK_MONOTONIC, &from);
    game_build_frame(&frame_storage, (float)width / (float)height);
    float one_build_ms = since_ms(&from);
    build_ms += one_build_ms;
    struct timespec submit_from; clock_gettime(CLOCK_MONOTONIC, &submit_from);
    debug_draw_calls = debug_triangles = 0;
    draw_frame(t, address, width, height, frame);
    xsdk_present_end();
    float submit_ms = since_ms(&submit_from);
    struct timespec submitted_now; clock_gettime(CLOCK_MONOTONIC, &submitted_now);
    if (had_submission) {
      /* Successful submitted-frame cadence, NOT clamped physics dt. Includes
       * waits and skipped begin/fence attempts. No GPU timer is being claimed. */
      float interval = (float)(submitted_now.tv_sec-submitted_at.tv_sec)*1000.0f +
                       (float)(submitted_now.tv_nsec-submitted_at.tv_nsec)/1e6f;
      GameDebugStats sample = {interval, logic_ms, one_build_ms, submit_ms, debug_draw_calls, debug_triangles};
      game_debug_sample(&sample);
    }
    submitted_at = submitted_now; had_submission = true;

    if (frame == 30) {
      uint32_t verts = 0;
      for (int i = 0; i < GAME_CHUNKS; i++)
        verts += frame_storage.chunk[i].vert_count;
      xsdk_log_write("panelka: frame 30: %u map ranges, %u moving vertices", (unsigned)frame_storage.solid_count, (unsigned)verts);
      check("panelka: world mesh builds and draws", verts > 0 && frame_storage.solid_count > 0);
    }
    if (frame > 0 && frame % 240 == 0) {
      GamePlayerState st;
      game_player_state(&st);
      xsdk_log_write("panelka: %.1f frames a second, %.2f ms of CPU to build one", 240.0f / (elapsed - logged_at), build_ms / 240.0f);
      build_ms = 0.0f;
      logged_at = elapsed;
      xsdk_log_write("panelka: t=%.0fs pos=(%.1f,%.1f,%.1f) item=%d cp=%d fog=%.3f flash=%d won=%d", elapsed,
                     st.pos[0], st.pos[1], st.pos[2], st.item, st.checkpoint, st.fog_density,
                     st.flashlight ? 1 : 0, st.won ? 1 : 0);
    }
    frame++;
  }
}

int main(void)
{
  xsdk_log_write("panelka %s: START: map menu. A: load. L3+R3: debug. Back quits.", PANELKA_VERSION);
  const NTSTATUS splash = xsdk_splash_show(SPLASH_MS);
  if (!NT_SUCCESS(splash))
    xsdk_log_write("panelka: xsdk_splash_show failed: 0x%08X", (unsigned)splash);

  NTSTATUS status = xsdk_gpu_open();
  if (!NT_SUCCESS(status)) {
    xsdk_log_write("panelka: xsdk_gpu_open failed: 0x%08X", (unsigned)status);
    return 1;
  }
  static Title title;
  if (!make_title(&title))
    return 1;

  uint32_t width = 0, height = 0;
  status = xsdk_present_open(XSDK_DISPLAY_720P, BUFFERS, SWAP_INTERVAL, &width, &height);
  if (!NT_SUCCESS(status)) {
    xsdk_log_write("panelka: xsdk_present_open failed: 0x%08X", (unsigned)status);
    return 1;
  }
  xsdk_log_write("panelka: display %ux%u", (unsigned)width, (unsigned)height);

  HANDLE feeder = start_audio();
  run(&title, width, height);
  stop_audio(feeder);
  xsdk_present_close();

  {
    GamePlayerState st;
    game_player_state(&st);
    xsdk_log_write("panelka: exit pos=(%.1f,%.1f,%.1f) deaths=%d won=%d", st.pos[0], st.pos[1], st.pos[2],
                   st.deaths, st.won ? 1 : 0);
    check("panelka: player stayed inside the world for the whole session", st.pos[1] > -5.0f);
  }
  xsdk_texture_free(&title.light_texture); /* views do not own separate allocations */
  xsdk_texture_free(&title.sky_texture);
  xsdk_texture_free(&title.texture);
  xsdk_gpu_free(title.map_verts);
  xsdk_gpu_free(title.map_indices);
  for (uint32_t f = 0; f < FRAMES; f++)
    for (int i = 0; i < GAME_CHUNKS; i++) {
      xsdk_gpu_free(title.frames[f].verts[i]);
      xsdk_gpu_free(title.frames[f].indices[i]);
    }
  xsdk_shader_free(&title.pixel);
  xsdk_shader_free(&title.vertex);
  status = xsdk_gpu_close();
  if (!NT_SUCCESS(status))
    xsdk_log_write("panelka: xsdk_gpu_close failed: 0x%08X", (unsigned)status);
  xsdk_log_write("panelka: done");
  xsdk_log_write("checks: %u passed, %u failed", (unsigned)passed_count, (unsigned)failed_count);
  return failed_count ? 1 : 0;
}