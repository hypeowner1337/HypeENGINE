#pragma once
/* Portable, offline static lightmaps. No Win32/GL/XSDK calls in the baker.
 * A bake is immutable once published; editor Undo shares it instead of copying
 * up to 16 MiB per mouse drag. Signatures are non-security cache identities. */
#include "level.h"
#include "game.h"

#define LIGHTMAP_MAX_SIZE 2048u
#define LIGHTMAP_MAX_QUADS GAME_WORLD_MAX_QUADS
#define LIGHTMAP_RANGE 2.0f
#define LIGHTMAP_ALGORITHM 1u

typedef struct { uint16_t x, y, w, h; } LightChart; /* includes a one-luxel gutter */
struct LevelBake {
  uint32_t references, algorithm, width, height, quad_count;
  uint64_t input_signature, mesh_signature;
  LightChart *charts;
  uint32_t *pixels; /* CPU-native AARRGGBB, irradiance / LIGHTMAP_RANGE */
  uint32_t written_charts, written_pixels; /* strict sequential PMAP reader */
};
typedef struct {
  const GameVertex *vertices; /* four consecutive vertices per quad */
  const uint8_t *directions; /* 7 = alpha, other values are opaque */
  const uint32_t *owners; /* brush ID, or zero for immutable legacy detail */
  uint32_t quad_count, static_quads;
} LightMesh;
/* Return false to cancel. Called from the caller's thread, including during
 * triangle collection/BVH construction, not only after a whole chart. */
typedef bool (*LightingProgress)(void *context, const char *phase, uint32_t done, uint32_t total);

const LevelEntity *lighting_sun(const Level *level);
bool lighting_aim(LevelEntity *sun, const float target[3]);
uint64_t lighting_signature(const Level *level);
uint64_t lighting_mesh_signature(const LightMesh *mesh);
bool lighting_current(const Level *level);
const char *lighting_state(const Level *level);
LevelBake *lighting_bake_create(uint32_t width, uint32_t height, uint32_t quads);
LevelBake *lighting_bake_retain(LevelBake *bake);
void lighting_bake_release(LevelBake *bake);
bool lighting_bake_valid(const LevelBake *bake);
/* Transactional: out is NULL on failure/cancel; no Level or old bake is changed.
 * The engine mesher is global, so only one bake/meshing operation may run at a
 * time. The editor locks document/validation operations until its worker joins. */
bool lighting_bake(const Level *level, LevelBake **out, LightingProgress progress, void *context,
                   char *message, unsigned capacity);
void lighting_chart_uv(const LevelBake *bake, uint32_t quad, int corner, float uv[2]);
void lighting_sample(const LevelBake *bake, float u, float v, float out[3]);
/* Explicit unshadowed fallback for a Sun map whose bake is missing/stale. */
void lighting_unshadowed(const Level *level, const float point[3], const float normal[3], float out[3]);
