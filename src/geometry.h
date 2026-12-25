#pragma once
/* Shared shape kernel: editor picking/preview, Xbox mesh and collision all use
 * the SAME triangulation. Heightfields are solid down to min.y, no overhangs. */
#include "level.h"

typedef struct {
  float p[4][3], normal[4][3], uv[4][2];
  int repeat_u, repeat_v;
  int face, material; /* primitive faces or convex face index */
  bool mapped;        /* UV already split into atlas-safe repeat cells */
} GeoQuad;
typedef bool (*GeoVisitor)(const GeoQuad *quad, void *context);

float geo_top(const float lo[3], const float hi[3], int shape,
              const LevelDisplacement *disp, float x, float z, float normal[3]);
/* Maximum of the actual piecewise-planar surface over the clipped rectangle.
 * This is not a centre-only height sample: a player's footprint cannot sink
 * into a rising triangle or a small heightfield peak. */
float geo_top_max(const float lo[3], const float hi[3], int shape,
                  const LevelDisplacement *disp, float x0, float z0, float x1, float z1, float normal[3]);
bool geo_body_touches(const float lo[3], const float hi[3], int shape,
                      const LevelDisplacement *disp, const float feet[3], float radius, float tall);
bool geo_visit(const LevelBrush *brush, const LevelDisplacement *disp, GeoVisitor visitor, void *context);
bool geo_ray(const LevelBrush *brush, const LevelDisplacement *disp,
             const float origin[3], const float direction[3], float *distance);
const char *geo_shape_name(int shape);

bool geo_visit_full(const LevelBrush *brush, const LevelDisplacement *disp, const LevelConvex *poly,
                    GeoVisitor visitor, void *context);
bool geo_surface_visit(const LevelBrush *brush, const LevelDisplacement *disp, const LevelConvex *poly,
                       GeoVisitor visitor, void *context);
bool geo_pick(const LevelBrush *brush, const LevelDisplacement *disp, const LevelConvex *poly,
              const float origin[3], const float direction[3], float *distance, int *face);
void geo_uv_axes(const float normal[3], float u[3], float v[3]);
bool geo_has_uv(const LevelBrush *brush);

void geo_mapping_axes(const LevelBrush *brush, int face, const float normal[3], float u[3], float v[3]);
