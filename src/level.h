#pragma once
/* Portable authoring format. No SDK, graphics API, packed structs, or endian
 * assumptions. Shared verbatim by the game, map tools and Windows editor. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define LEVEL_VERSION 4
#define LEVEL_MAX_CONVEX 512
#define POLY_MAX_VERTS 192
#define POLY_MAX_FACES 128
#define POLY_FACE_VERTS 64
#define EDITOR_HIDDEN 1
#define EDITOR_LOCKED 2
#define LEVEL_MAX_TEXTURES 32
#define LEVEL_TEXTURE_FIRST 400
#define LEVEL_ASSET_PATH 192
#define LEVEL_MAX_DISPLACEMENTS 128
#define LEVEL_DISP_MAX_POWER 4
#define LEVEL_DISP_STRIDE 17
#define LEVEL_DISP_VERTS (LEVEL_DISP_STRIDE * LEVEL_DISP_STRIDE)
#define LEVEL_MAX_BRUSHES 4096
#define LEVEL_MAX_ENTITIES 256
#define LEVEL_MAX_SURFACES 24000
#define LEVEL_MAX_CHECKPOINTS 12
#define LEVEL_MAX_PICKUPS 8
#define LEVEL_MAX_LIGHTS 128
#define LEVEL_MAX_WAYPOINTS 64
#define LEVEL_MAX_OBSERVERS 8
#define LEVEL_MAX_FILE_BYTES (64u * 1024u * 1024u)
#define LEVEL_NAME_SIZE 64
#define LEVEL_TEXT_SIZE 192
#define LEVEL_MAX_COORD 8192.0f

enum LevelEntityType {
  LE_SPAWN, LE_CHECKPOINT, LE_PICKUP, LE_LIGHT, LE_WAYPOINT, LE_OBSERVER, LE_GOAL,
  LE_SUN, LE_TYPE_COUNT
};
enum LevelWinMode { LEVEL_WIN_NONE, LEVEL_WIN_GOAL, LEVEL_WIN_TRAIN };
enum LevelBrushKind { LB_SOLID, LB_BOARDS, LB_TRAIN };
enum LevelShape {
  LS_BOX,
  LS_RAMP_XP,
  LS_RAMP_XN,
  LS_RAMP_ZP,
  LS_RAMP_ZN,
  LS_DISPLACEMENT,
  LS_CONVEX,
  LS_SHAPE_COUNT
};

typedef struct {
  float scale[2], offset[2], rotation;
  uint8_t enabled;
} LevelUV;
typedef struct {
  uint16_t count, material, index[POLY_FACE_VERTS];
  LevelUV uv;
} PolyFace;
typedef struct {
  uint32_t brush_id;
  int vertex_count, face_count;
  float vertex[POLY_MAX_VERTS][3];
  PolyFace face[POLY_MAX_FACES];
} LevelConvex;

typedef struct {
  uint32_t id;
  char name[LEVEL_NAME_SIZE];
  float min[3], max[3];
  uint16_t tex[6]; /* +X -X +Y -Y +Z -Z, exactly the engine's face order */
  float tint[3];
  uint8_t kind, solid, hidden, skip, fine, seed, shape, editor_flags;
  LevelUV uv[6];
} LevelBrush;

typedef struct {
  uint32_t id;
  char name[LEVEL_NAME_SIZE];
  int type;
  uint8_t editor_flags;
  float pos[3], yaw; /* metres, radians; Y up, yaw 0 faces -Z */
  float color[3], radius, shaft_y;
  float direction[3], intensity; /* Sun: direction OF light travel, unit length */
  int item, leg, shaft, flicker, mode;
  char text[LEVEL_TEXT_SIZE]; /* waypoint hint */
} LevelEntity;

typedef struct {
  float pos[3], color[4], uv[2], normal[3];
} LevelVertex;

typedef struct {
  LevelVertex v[4];
  uint8_t direction; /* 6 = arbitrary solid decoration, 7 = alpha decal */
} LevelSurface;

/* Normalised top heights inside the owning brush bounds. A separate array keeps
 * ordinary box maps and their undo history small. The volume below is solid. */
typedef struct {
  uint32_t brush_id, rows;
  uint8_t power; /* 2, 3, 4 -> 5x5, 9x9, 17x17; fixed storage stride 17 */
  float height[LEVEL_DISP_VERTS];
} LevelDisplacement;
typedef struct {
  uint16_t material; /* 400..431, dedicated 64x64 atlas slots */
  char name[LEVEL_NAME_SIZE], path[LEVEL_ASSET_PATH];
} LevelTexture;

typedef struct LevelBake LevelBake;

typedef struct {
  char name[LEVEL_NAME_SIZE], objective[LEVEL_TEXT_SIZE];
  char sky[LEVEL_ASSET_PATH]; /* relative prepared PTX1 panorama, or empty */
  float sky_yaw;
  float ambient_color[3], ambient_intensity, lightmap_scale; /* metres / luxel */
  LevelBake *bake; /* immutable shared payload; serialized inside PMAP 4 */
  LevelTexture textures[LEVEL_MAX_TEXTURES];
  int texture_count;
  LevelConvex *convex;
  int convex_count, convex_capacity;
  LevelDisplacement *displacements;
  int displacement_count, displacement_capacity;
  float fog_density, kill_y;
  bool legacy_objectives;
  uint32_t next_id;
  LevelBrush *brushes;
  LevelEntity *entities;
  LevelSurface *surfaces; /* lossless legacy decoration; immutable in editor v1 */
  int brush_count, entity_count, surface_count;
  int brush_capacity, entity_capacity, surface_capacity;
} Level;

typedef struct { unsigned line; char message[256]; } LevelError;

void level_init(Level *level);
void level_free(Level *level);
bool level_clone(Level *dst, const Level *src, bool include_surfaces);
LevelBrush *level_add_brush(Level *level);
LevelEntity *level_add_entity(Level *level, int type);
LevelSurface *level_add_surface(Level *level);
LevelDisplacement *level_add_displacement(Level *level, uint32_t brush_id, int power);
LevelDisplacement *level_displacement(Level *level, uint32_t brush_id);
const LevelDisplacement *level_displacement_const(const Level *level, uint32_t brush_id);
const LevelTexture *level_texture(const Level *level, int material);
bool level_asset_path_valid(const char *path);
/* Paths are always relative to the .pmap, not to the process working directory. */
bool level_asset_resolve(const char *map_path, const char *relative, char *out, unsigned capacity);
FILE *level_open_utf8(const char *path, bool write);
uint32_t level_new_id(Level *level);
const char *level_entity_name(int type);
bool level_material_valid(int material);
bool level_parse_float(const char *text, float *out);
bool level_validate(const Level *level, LevelError *error);
/* Load is transactional: dst must be initialised; it is unchanged on failure.
 * FILE variants do not close the stream. Paths are UTF-8 on Windows. */
bool level_read(FILE *file, Level *dst, LevelError *error);
bool level_load(const char *path, Level *dst, LevelError *error);
bool level_write(FILE *file, const Level *level, LevelError *error);
bool level_save(const char *path, const Level *level, LevelError *error);
void level_error_text(const LevelError *error, char *out, unsigned capacity);

LevelConvex *level_convex(Level *level, uint32_t id);
const LevelConvex *level_convex_const(const Level *level, uint32_t id);
LevelConvex *level_add_convex(Level *level, uint32_t id);
LevelUV *level_face_uv(Level *level, uint32_t id, int face);
bool level_uv_valid(const LevelUV *uv);
