#pragma once
#include "level.h"
/* Closed, convex, outward-wound polygonal solids. Every edit is bounded. */
bool poly_plane(const LevelConvex *p, int face, float normal[3], float *distance);
bool poly_validate(const LevelConvex *p);
void poly_bounds(const LevelConvex *p, float lo[3], float hi[3]);
bool poly_from_brush(const LevelBrush *b, LevelConvex *p);
bool poly_cylinder(LevelConvex *p, const float lo[3], const float hi[3], int axis, int sides, int material);
bool poly_clip(const LevelConvex *source, const float normal[3], float distance, int material,
               LevelConvex *out);
bool poly_bevel(const LevelBrush *b, float radius, int segments, LevelConvex *out);
bool poly_hull(LevelConvex *p); /* rebuild faces, retaining vertex numbering */
bool poly_contains(const LevelConvex *p, const float position[3]);
bool poly_overlap(const LevelConvex *p, const float feet[3], float radius, float tall);
float poly_top_max(const LevelConvex *p, float x0, float z0, float x1, float z1, float normal[3]);

bool poly_contact(const LevelConvex *poly, const float feet[3], float radius, float height, float normal[3],
                  float *penetration);
