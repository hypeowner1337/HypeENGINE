#pragma once
// Platform-independent core of PANELKA: world, player physics, items, fog
// events, observers, HUD, effects and the meshes. Both the Xbox backend
// (main_xsdk.c) and the host software renderer (host_main.c) use only this API,
// so the game logic is testable on the host without a console.
#include <stdbool.h>
#include <stdint.h>

// Vertex layout shared with panel.vert: location 0 pos, 1 colour, 2 uv, 3 normal, 4 light_uv.
typedef struct {
  float pos[3];
  float color[4]; // base tint for lightmaps, legacy vertex light otherwise; alpha = opacity
  float uv[2];
  float normal[3]; // unit = world surface; other lengths pick a kind, see panel.frag
  float light_uv[2]; // (0,0): no lightmap; positive: separate static-light atlas
} GameVertex;

// The active map: built at startup or an explicit map switch, uploaded only
// after in-flight GPU readers have completed. Not mutated during a frame.
typedef struct {
  const GameVertex *verts;
  const uint32_t *indices;
  uint32_t vert_count, index_count;
} GameMesh;

// A run of the map's indices to draw this frame (whole triangles).
typedef struct {
  uint32_t first, count;
} GameRange;

// Geometry rebuilt every frame.
#define GAME_CHUNK_VERTS 16000
#define GAME_CHUNK_INDICES (GAME_CHUNK_VERTS / 4 * 6)
typedef struct {
  GameVertex verts[GAME_CHUNK_VERTS];
  uint32_t indices[GAME_CHUNK_INDICES];
  uint32_t vert_count;
  uint32_t index_count;
} GameChunk;

// Draw in this order. "Blend" is premultiplied: ONE, ONE_MINUS_SRC_ALPHA.
//   GAME_SKY                             no depth, opaque, separate panorama texture
//   solid ranges of the map, GAME_SOLID   depth test and write, no blending
//   decal ranges of the map, GAME_FX      depth test, no write, blend
//   GAME_HAND                             as solid (it sits within 0.3 m of the eye)
//   GAME_HUD                              no depth, blend, GAME_HUD_W x GAME_HUD_H pixels, y down
enum { GAME_SOLID, GAME_FX, GAME_HAND, GAME_HUD, GAME_SKY, GAME_CHUNKS };
#define GAME_HUD_W 1280
#define GAME_HUD_H 720
#define GAME_MAX_RANGES 1200
#define GAME_WORLD_MAX_QUADS 60000

typedef struct {
  GameRange solid[GAME_MAX_RANGES], decal[GAME_MAX_RANGES];
  uint32_t solid_count, decal_count;
  GameChunk chunk[GAME_CHUNKS];
} GameFrame;

typedef struct {
  float move_x; // strafe: -1 left .. 1 right
  float move_y; // forward: -1 back .. 1 forward
  float look_dx; // yaw delta this step (radians)
  float look_dy; // pitch delta this step (radians, + up)
  bool jump;
  bool use_held;
  bool use_pressed;
  bool swap_pressed;
  bool flash_pressed;
  bool restart_pressed;
  bool menu_pressed, menu_up, menu_down, menu_accept, menu_cancel, menu_refresh;
  bool debug_pressed; // L3+R3 edge; independent of paused simulation
} GameInput;

enum GameItem { ITEM_NONE = 0, ITEM_CROWBAR = 1, ITEM_EXTINGUISHER = 2, ITEM_CART = 3 };

// Audio/HUD event bits returned by game_poll_events().
enum GameEvent {
  EV_NONE = 0,
  EV_JUMP = 1 << 0,
  EV_LAND = 1 << 1,
  EV_STEP = 1 << 2,
  EV_PICKUP = 1 << 3,
  EV_ITEM_USE = 1 << 4,
  EV_RESPAWN = 1 << 5,
  EV_FOG_THICK = 1 << 6,
  EV_FOG_CLEAR = 1 << 7,
  EV_CAUGHT = 1 << 8,
  EV_BREAK = 1 << 9,
  EV_CHECKPOINT = 1 << 10,
  EV_WIN = 1 << 11,
  EV_STRIKE = 1 << 12, // crowbar met something hard
};

typedef struct {
  float pos[3]; // feet centre
  float vel[3];
  float yaw;
  float pitch;
  float eye_height; // eases over steps, so stairs do not jolt the camera
  bool grounded;
  int item;
  float pressure; // extinguisher 0..100
  bool spraying;
  bool flashlight;
  int checkpoint;
  int deaths;
  bool won;
  float fog_density;
  float speed; // horizontal speed, for HUD/tests
} GamePlayerState;

void game_init(void); // embedded original map: explicit fallback and regression tests
// Load before GPU mesh upload; not an in-frame hot-reload API. Failure is
// reported, never silently treated as success. game_init() supplies fallback.
bool game_init_map(const char *path, char *message, uint32_t capacity);
/* Selection UI freezes simulation. The backend consumes a load request only
 * after GPU fences complete, then reuploads the map/atlas/sky on success. */
int game_maps_scan(const char *directory);
void game_menu_show(bool show);
bool game_menu_open(void);
bool game_map_request(char *path, uint32_t capacity); /* empty = embedded */
void game_map_complete(bool success, const char *message);
const char *game_current_map(void);
const char *game_current_path(void); /* empty = explicitly labelled fallback */
void game_step(const GameInput *input, float dt);
void game_build_frame(GameFrame *frame, float aspect);
void game_world_mesh(GameMesh *out);
uint32_t game_poll_events(void); // returns and clears accumulated event bits
void game_player_state(GamePlayerState *out);
const char *game_item_name(int item); // UTF-8, "" for none
int game_checkpoint_count(void);

// Host-test / debug helpers (also used for respawn).
void game_debug_set_pose(float x, float y, float z, float yaw, float pitch);
void game_debug_give_item(int item);
void game_debug_teleport_checkpoint(int index);
bool game_debug_boards_broken(void);
int game_debug_particles(void);
bool game_debug_target(float out[3]); // where the HUD marker points
void game_reset_run(void); // full restart: player, items, boards, train, fog

// Procedural 1024x1024 atlas as 0xAARRGGBB words (same layout the Xbox uploads).
const uint32_t *game_atlas(void);
#define GAME_ATLAS_SIZE 1024

/* Optional opaque equirectangular PTX panorama, fixed 1024x512 ARGB. */
const uint32_t *game_sky_pixels(void);

/* Previous successfully submitted frame, sampled by the backend, never GPU time.
 * frame_ms is unclamped monotonic submitted cadence (includes waits/failures).
 * CPU logic/build/submit are wall-clock scopes; submit includes SDK calls.
 * Counts include HUD + split indexed calls, but not resolve/present commands. */
typedef struct {
  float frame_ms, logic_ms, build_ms, submit_ms;
  uint32_t draw_calls, triangles;
} GameDebugStats;
void game_debug_sample(const GameDebugStats *stats);
bool game_debug_stats(GameDebugStats *out);
void game_debug_show(bool show);
bool game_debug_visible(void);

/* Null for legacy/unbaked/stale worlds. CPU pixels live until the next world
 * build; GPU uploads obey the same all-frames-completed rule as the mesh. */
const uint32_t *game_lightmap_pixels(unsigned *width, unsigned *height);
