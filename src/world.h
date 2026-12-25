#pragma once
// Internal header of the platform-independent core. The backends use game.h only.
//   atlas.c  textures, glyphs, icons      world.c  map, collision, light, static mesh
//   items.c  item models and viewmodel    fx.c     particles, glows, light shafts
//   hud.c    screen overlay               game.c   player, rules, frame assembly
#include "catalog.h"
#include "game.h"
#include "geometry.h"
#include "level.h"
#include "lighting.h"
#include "poly.h"

#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float snap24(float v) { return floorf(v * 24.0f + 0.5f) / 24.0f; } // PS1-style 1/24 m vertex grid
static inline float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static inline void cross3(const float a[3], const float b[3], float out[3])
{
  out[0] = a[1] * b[2] - a[2] * b[1];
  out[1] = a[2] * b[0] - a[0] * b[2];
  out[2] = a[0] * b[1] - a[1] * b[0];
}
static inline float norm3(float v[3])
{
  float l = sqrtf(dot3(v, v));
  if (l > 1e-6f)
    v[0] /= l, v[1] /= l, v[2] /= l;
  return l;
}
static inline uint32_t hash2(int x, int y, int seed)
{
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)seed * 974634721u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return (h ^ (h >> 16)) >> 24;
}

// ---------------------------------------------------------------------------
// atlas.c: 1024x1024. Rows 0-511: 64 px tiles, 16 a row. 512-767: signs of
// 512x128. From 768: glyph cells 8x12, then HUD icons.
// Alpha means GLOW on world tiles (255 = plain, 0 = shines by itself) and
// opacity on decals, glyphs, icons and effect sprites.
// ---------------------------------------------------------------------------
enum {
  // walls
  T_CONCRETE_L, T_CONCRETE_D, T_CONCRETE2, T_WALLINT, T_BRICK, T_PLASTER, T_PARAPET, T_MOSAIC,
  T_FENCE, T_GRIME, T_SHEET, T_SHEETBLUE, T_SHUTTER, T_BLACK, T_WHITE, T_RUBBLE,
  // facade panels, one floor each
  T_WIN_DARK, T_WIN_CURTAIN, T_WIN_WARM, T_WIN_WARM2, T_WIN_COLD, T_WIN_TV, T_WIN_BOARD, T_WIN_STAIR,
  T_BLANK, T_PLINTH, T_BALC_IN, T_BALC_LIT, T_GLAZED, T_GLAZED_LIT, T_DOORWAY, T_CARPET,
  // floors
  T_TILEFLOOR, T_ASPHALT, T_PAVING, T_ROOF, T_GROUND, T_GRATE, T_STAIRS, T_STAIRSIDE,
  T_WOOD, T_CARDBOARD, T_BEER, T_PIPEWRAP, T_BALC_BLUE, T_BALC_GREEN, T_BALC_RUST, T_LAUNDRY,
  // metal and paint
  T_RUST, T_RUSTDARK, T_METAL, T_RED, T_BLUE, T_YELLOW, T_GREEN, T_HAZARD,
  T_REDWHITE, T_CAR, T_CARGLASS, T_TYRE, T_LAMP, T_STEEL, T_RUBBER, T_BRASS,
  // shops, station, posters
  T_SHOPGLASS, T_SHOPDOOR, T_SHOPGLASS2, T_POSTER1, T_POSTER2, T_POSTER3, T_CLOCK, T_BOARDBLUE,
  T_TRAINWIN, T_TRAINDOOR, T_TRAINLOW, T_TRAINFRONT, T_SCREEN, T_LABEL, T_GAUGE, T_GLOVE,
  T_SLEEVE, T_PADDLE, T_MAILBOX, T_TOILET, T_FIREBOARD, T_CHIPPED,
  // decals and sprites (alpha = opacity)
  T_ARROW = 112, T_CRACK, T_PUDDLE, T_STAIN, T_DASH, T_MESH, T_BRANCH, T_GRASS,
  T_PUFF, T_PUFF2, T_GLOW, T_SHAFT, T_SPARK, T_BAG, T_DOT, T_SOFTBOX,
  T_TILES,
  T_MAGNIT = 200, T_KRASNOE, T_SVETOFOR, T_KBWAY, // signs
  // Materials: the builder picks a tile per 3 m panel.
  M_PANEL = 300, M_PANEL2, M_KHRUSH, M_FAR,
};
enum { ICON_NONE, ICON_CROWBAR, ICON_EXTINGUISHER, ICON_CART, ICON_FLASH, ICON_MARK, ICON_COUNT }; // 32x32

void atlas_paint(void);
extern uint32_t atlas_px[GAME_ATLAS_SIZE * GAME_ATLAS_SIZE];
// Pixel rectangle of a tile or sign; of a glyph; of an icon.
void atlas_rect(int tex, int *x, int *y, int *w, int *h);
void atlas_glyph(int codepoint, int *x, int *y);
void atlas_icon(int icon, int *x, int *y);
int utf8_next(const char **sp);
int text_len(const char *text);
#define GLYPH_W 8
#define GLYPH_H 12

// ---------------------------------------------------------------------------
// Vertex kinds, by normal (see panel.frag). A plain unit normal is the world.
// ---------------------------------------------------------------------------
extern const float N_RAW[3];   // no fog, no flashlight: viewmodel, HUD
extern const float N_SHADE[3]; // observer silhouette
extern const float N_DECAL[3]; // fogged, alpha blended: decals, dust, smoke
extern const float N_GLOW[3];  // additive light

// Any list of quads being filled: a dynamic chunk or the static mesh.
typedef struct {
  GameVertex *verts;
  uint32_t *indices;
  uint32_t vert_count, index_count, vert_max;
  bool full;
} Quads;
void quad_add(Quads *q, const float corner[4][3], const float normal[4][3], const float uv[4][2],
              const float color[4][4]);
// Corners run (u0,v0) (u1,v0) (u1,v1) (u0,v1), v up the picture.
void quad_flat(Quads *q, const float corner[4][3], const float normal[3], int tex, const float color[4]);

// ---------------------------------------------------------------------------
// world.c
// ---------------------------------------------------------------------------
enum { BK_SOLID, BK_BOARDS, BK_TRAIN };
enum { F_PX, F_NX, F_PY, F_NY, F_PZ, F_NZ };

typedef struct {
  float min[3], max[3];
  uint16_t tex[6];
  float tint[3];
  uint8_t kind, shape;
  const LevelDisplacement *displacement;
  const LevelConvex *poly;
  const LevelBrush *source;
  uint8_t skip;  // faces that are never drawn, a bit each
  uint8_t fine;  // sub-quads along a tile's edge, for smoother light
  uint8_t seed;  // picks windows
  bool solid;
  bool hidden;   // collision only
  bool broken;
  float grow;    // render-only growth, see assign_growth
} Box;

typedef struct {
  float pos[3], yaw;
} Checkpoint;

typedef struct {
  float pos[3];
  int item;
  float phase;
  bool near; // player is inside the radius: already taken, re-arms on leaving
} Pickup;

typedef struct {
  float pos[3], color[3], radius;
  uint8_t shaft;   // 1: a visible shaft of light down to shaft_y
  uint8_t flicker; // 1: failing tube
  float shaft_y;
} Lamp;

typedef struct {
  float pos[3];
  int leg;          // shown while this is the last checkpoint reached
  const char *hint; // UTF-8
} Waypoint;

typedef struct {
  float pos[3], timer, stare;
} Observer;

extern Box boxes[];
extern int box_count;
extern int growth_steps;
extern Checkpoint cps[];
extern int cp_count;
extern Pickup pickups[];
extern int pickup_count;
extern Lamp lamps[];
extern int lamp_count;
extern Waypoint route[];
extern int route_count;
extern float observer_start[][3];
extern int observer_count;
extern float train_offset; // how far the train has pulled away
extern float train_door[3];
extern float level_fog_density, level_kill_y;
extern int level_win_mode;
extern bool level_legacy_objectives;
extern char level_objective[LEVEL_TEXT_SIZE];
void level_legacy_state(void);
void level_runtime_forget(void);
void level_apply_world(const Level *level);
const char *level_runtime_name(void);
bool level_runtime_load(const char *path, char *message, unsigned capacity);
bool level_capture_legacy(Level *level, const GameVertex *vertices, const uint8_t *directions, unsigned quads);
bool world_build_level(const Level *level);
bool world_build_level_unlit(const Level *level); /* offline baker only */
void world_light_mesh(LightMesh *mesh);
bool world_export_legacy(const char *path, LevelError *error);

void world_build(void);
// Indices of boxes near an area, each once; includes boxes of the train.
int world_near(const float lo[3], const float hi[3], uint16_t *out, int max);
float box_top(const Box *b, const float p[3], float radius, float normal[3]);
bool box_touches(const Box *b, const float p[3], float radius, float tall);
void box_bounds(const Box *b, float lo[3], float hi[3]); // the train's move
bool world_blocked(const float p[3]);                    // inside something solid
float world_floor(const float p[3], float reach);        // top below p, or -1000
void world_light(const float p[3], float out[3]);        // light arriving at a point
void world_frame(GameFrame *f, const float eye[3], const float fwd[3], float aspect, float dist);
bool view_sees(const float lo[3], const float hi[3]);
void world_dynamic(Quads *solid); // the train on its way
void world_boards_debris(float center[3]);

// ---------------------------------------------------------------------------
// items.c
// ---------------------------------------------------------------------------
typedef struct {
  float yaw, pitch;
  float eye[3], fwd[3], right[3], up[3];
} View;

typedef struct {
  int item;
  float use;       // 1 -> 0 after an action
  float strike;    // 1 -> 0 after a crowbar hit that found something
  float raise;     // 1 -> 0 while an item comes up
  bool spraying;
  float pressure;  // 0..100
  float bob, sway_x, sway_y; // walk phase and lag behind the camera
  float speed;
  bool grounded;
  float time;
  float light[3];
  bool flash;
} HandState;

void items_view(Quads *q, const View *v, const HandState *h);
void items_nozzle(const View *v, const HandState *h, float pos[3], float dir[3]);
void items_pickup(Quads *q, int item, const float pos[3], float yaw, const float light[3], const float eye[3]);

// ---------------------------------------------------------------------------
// fx.c
// ---------------------------------------------------------------------------
void fx_reset(void);
void fx_step(const View *v, float dt, bool indoors);
void fx_draw(Quads *q, const View *v, float time);
void fx_jet(const float nozzle[3], const float dir[3], const float vel[3], float dt);
void fx_steps(const float feet[3]);
void fx_land(const float feet[3], float strength);
void fx_strike(const float at[3], const float normal[3], const float eye[3], const float ride[3]); // ride: the player's speed
void fx_splinters(const float center[3], const float push[3]);
void fx_spark_shower(const float at[3]);
void fx_pickup(const float at[3]);
int fx_count(void);

// ---------------------------------------------------------------------------
// hud.c
// ---------------------------------------------------------------------------
typedef struct {
  const View *view;
  float aspect;
  const HandState *hand;
  const char *item_name;
  float height;        // feet, metres
  int checkpoint, checkpoints;
  const char *objective;
  const char *hint;
  const float *target; // NULL: none
  float target_dist;
  float elapsed, won_time;
  int deaths;
  bool flash, won;
  bool ready; // the crowbar would hit something, the cart is fast enough for the boards
  bool moving;
  const char *msg;
  float msg_timer, msg_age;
  bool msg_red;
} HudState;
void hud_debug(Quads *q);
void hud_draw(Quads *q, const HudState *h);
void hud_map_menu(Quads *q, const LevelCatalog *catalog, int selected, const char *message, bool loading);

// ---------------------------------------------------------------------------
// Building tools, world.c -> map.c. Decor made of anything but boxes has no
// collision of its own: add a block() where the player must not pass.
// ---------------------------------------------------------------------------
#define V3(x, y, z) ((const float[3]){ (float)(x), (float)(y), (float)(z) })
#define WHITE V3(1, 1, 1)

Box *bx(float x0, float y0, float z0, float x1, float y1, float z1, int tex); // solid box
Box *deco(float x0, float y0, float z0, float x1, float y1, float z1, int tex, const float tint[3]); // no collision
void block(float x0, float y0, float z0, float x1, float y1, float z1); // collision only
void faces(Box *b, int side, int top, int bottom);
void tint(Box *b, float r, float g, float bl);
// Eight corners: bit 0 = x+, bit 1 = y+, bit 2 = z+. stretch: whole tiles on every face, near 3 m each.
void hexa(const float c[8][3], const int tex[6], const float tnt[3], bool stretch);
void beam(const float a[3], const float b[3], float w, float h, int tex, const float tnt[3]);
void tube(const float a[3], const float b[3], float r0, float r1, int sides, int tex, const float tnt[3], bool caps);
void turned(const float c[3], float yaw, float tilt, const float half[3], int tex, const float tnt[3]); // rotated box
// Blended quad lying in the plane of right and up.
void decal(const float c[3], const float right[3], const float up[3], float w, float h, int tex, const float tnt[3],
           float alpha);
void floor_decal(float x, float y, float z, float yaw, float w, float h, int tex, const float tnt[3], float alpha);
void wall_decal(float x, float y, float z, int face, float w, float h, int tex, const float tnt[3], float alpha);
void wall_text(float x, float y, float z, int face, float size, const char *s, const float tnt[3]); // centred
void lamp(float x, float y, float z, const float color[3], float radius, int shaft, float shaft_y);
int column_kind(const Box *b, int face, int column); // what M_PANEL puts in a window column
enum { COL_WINDOWS, COL_STAIR, COL_BALCONY, COL_BLANK };

void map_build(void); // map.c

/* Shared procedural-material choice for explicit UV faces in the PC preview. */
int world_face_tile(const LevelBrush *brush, int face, int material, int repeat_u, int repeat_v);
