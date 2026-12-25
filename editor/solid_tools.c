/* Transactional solid/face tools. No Win32 or renderer dependencies. */
#include "geometry.h"
#include "model.h"
#include "poly.h"
#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
static const LevelBrush *find(const Level *l, uint32_t id) {
  for (int i = 0; i < l->brush_count; i++)
    if (l->brushes[i].id == id)
      return &l->brushes[i];
  return NULL;
}
bool ed_to_convex(EdDocument *d, uint32_t id) {
  LevelBrush *b = ed_brush(d, id);
  if (!d->pending || !b || b->kind != LB_SOLID || b->shape == LS_DISPLACEMENT)
    return false;
  if (b->shape == LS_CONVEX)
    return level_convex(&d->level, id) != NULL;
  LevelConvex *candidate = malloc(sizeof *candidate);
  if (!candidate)
    return false;
  if (!poly_from_brush(b, candidate)) {
    free(candidate);
    return false;
  }
  LevelConvex *p = level_add_convex(&d->level, id);
  if (!p) {
    free(candidate);
    return false;
  }
  *p = *candidate;
  free(candidate);
  b->shape = LS_CONVEX;
  b->skip = 0;
  return true;
}
bool ed_make_cylinder(EdDocument *d, const float lo[3], const float hi[3], int axis, int sides,
                      int material) {
  if (!level_material_valid(material) ||
      (material >= LEVEL_TEXTURE_FIRST && !level_texture(&d->level, material)) || !ed_begin(d))
    return false;
  LevelBrush *b = level_add_brush(&d->level);
  if (!b)
    goto bad;
  LevelConvex *p = level_add_convex(&d->level, b->id);
  if (!p || !poly_cylinder(p, lo, hi, axis, sides, material))
    goto bad;
  p->brush_id = b->id;
  b->shape = LS_CONVEX;
  poly_bounds(p, b->min, b->max);
  for (int f = 0; f < 6; f++)
    b->tex[f] = (uint16_t)material;
  snprintf(b->name, sizeof b->name, "Cylinder %d sides / %c", sides, "XYZ"[axis]);
  d->selected_count = 1;
  d->selected[0] = b->id;
  ed_commit(d);
  return true;
bad:
  ed_cancel(d);
  return false;
}
bool ed_bevel(EdDocument *d, float radius, int segments) {
  if (!d->selected_count)
    return false;
  for (int i = 0; i < d->selected_count; i++) {
    const LevelBrush *b = ed_brush(d, d->selected[i]);
    if (!b || b->kind != LB_SOLID || b->shape != LS_BOX)
      return false;
  }
  if (!ed_begin(d))
    return false;
  for (int i = 0; i < d->selected_count; i++) {
    LevelBrush *b = ed_brush(d, d->selected[i]);
    LevelConvex *p = level_add_convex(&d->level, b->id);
    if (!p || !poly_bevel(b, radius, segments, p)) {
      ed_cancel(d);
      return false;
    }
    p->brush_id = b->id;
    b->shape = LS_CONVEX;
    b->skip = 0;
    poly_bounds(p, b->min, b->max);
  }
  ed_commit(d);
  return true;
}
static void rotate(float p[3], const float center[3], int axis, float c, float s) {
  int u = (axis + 1) % 3, v = (axis + 2) % 3;
  float a = p[u] - center[u], b = p[v] - center[v];
  p[u] = center[u] + a * c - b * s;
  p[v] = center[v] + a * s + b * c;
}
static bool rotate_live(EdDocument *d, int axis, float degrees) {
  const Level *source = ed_drag_source(d);
  if (!source || !d->selected_count || axis < 0 || axis > 2 || !isfinite(degrees) || fabsf(degrees) > 36000)
    return false;
  float center[3] = {0}, lo[3] = {FLT_MAX, FLT_MAX, FLT_MAX}, hi[3] = {-FLT_MAX, -FLT_MAX, -FLT_MAX};
  for (int i = 0; i < d->selected_count; i++) {
    const LevelBrush *b = find(source, d->selected[i]);
    const LevelEntity *e = NULL;
    if (b) {
      if (b->kind != LB_SOLID || b->shape == LS_DISPLACEMENT)
        return false;
      for (int k = 0; k < 3; k++) {
        lo[k] = fminf(lo[k], b->min[k]);
        hi[k] = fmaxf(hi[k], b->max[k]);
      }
    } else {
      for (int j = 0; j < source->entity_count; j++)
        if (source->entities[j].id == d->selected[i])
          e = &source->entities[j];
      if (!e)
        return false;
      for (int k = 0; k < 3; k++) {
        lo[k] = fminf(lo[k], e->pos[k]);
        hi[k] = fmaxf(hi[k], e->pos[k]);
      }
    }
  }
  if (fabsf(fmodf(degrees, 360)) < 0.000001f) {
    for (int i = 0; i < d->selected_count; i++) {
      uint32_t id = d->selected[i];
      const LevelBrush *b = find(source, id);
      if (b) {
        *ed_brush(d, id) = *b;
        const LevelConvex *old = level_convex_const(source, id);
        LevelConvex *live = level_convex(&d->level, id);
        if (old && live)
          *live = *old;
      } else
        for (int j = 0; j < source->entity_count; j++)
          if (source->entities[j].id == id)
            *ed_entity(d, id) = source->entities[j];
    }
    int kept = 0;
    for (int i = 0; i < d->level.convex_count; i++) {
      LevelConvex *p = &d->level.convex[i];
      const LevelBrush *b = find(source, p->brush_id);
      if (!ed_selected(d, p->brush_id) || (b && b->shape == LS_CONVEX))
        d->level.convex[kept++] = *p;
    }
    d->level.convex_count = kept;
    return true;
  }
  for (int k = 0; k < 3; k++)
    center[k] = (lo[k] + hi[k]) * 0.5f;
  float r = degrees * 0.01745329251994f, c = cosf(r), s = sinf(r);
  for (int i = 0; i < d->selected_count; i++) {
    uint32_t id = d->selected[i];
    const LevelBrush *b = find(source, id);
    if (b) {
      if (!ed_to_convex(d, id))
        return false;
      LevelConvex *p = level_convex(&d->level, id);
      const LevelConvex *old = level_convex_const(source, id);
      if (old)
        *p = *old;
      else if (!poly_from_brush(b, p))
        return false;
      for (int j = 0; j < p->vertex_count; j++)
        rotate(p->vertex[j], center, axis, c, s);
      if (!poly_validate(p))
        return false;
      LevelBrush *live = ed_brush(d, id);
      poly_bounds(p, live->min, live->max);
    } else {
      LevelEntity *live = ed_entity(d, id);
      for (int j = 0; j < source->entity_count; j++)
        if (source->entities[j].id == id) {
          *live = source->entities[j];
          break;
        }
      rotate(live->pos, center, axis, c, s);
      for (int k = 0; k < 3; k++)
        if (!isfinite(live->pos[k]) || fabsf(live->pos[k]) > LEVEL_MAX_COORD)
          return false;
      if (axis == 1)
        live->yaw = remainderf(live->yaw - r, 6.28318530718f);
    }
  }
  return true;
}
bool ed_rotate_drag(EdDocument *d, int axis, float degrees) {
  /* Prepare an editable-only copy. Every preview is atomic, even when a later
   * selected solid is invalid or a conversion allocation fails. Immutable
   * legacy detail storage and the original Undo snapshot are not duplicated. */
  if (!d->pending)
    return false;
  EdDocument *staged = malloc(sizeof *staged);
  if (!staged)
    return false;
  *staged = *d;
  level_init(&staged->level);
  if (!level_clone(&staged->level, &d->level, false)) {
    free(staged);
    return false;
  }
  bool ok = rotate_live(staged, axis, degrees);
  if (ok) {
    staged->level.surfaces = d->level.surfaces;
    staged->level.surface_count = d->level.surface_count;
    staged->level.surface_capacity = d->level.surface_capacity;
    d->level.surfaces = NULL;
    level_free(&d->level);
    d->level = staged->level;
    level_init(&staged->level);
  }
  level_free(&staged->level);
  free(staged);
  return ok;
}
bool ed_clip_selection(EdDocument *d, const float normal[3], float distance, int keep) {
  if (!d->selected_count || keep < 0 || keep > 2 || !isfinite(distance))
    return false;
  for (int k = 0; k < 3; k++)
    if (!isfinite(normal[k]))
      return false;
  for (int i = 0; i < d->selected_count; i++) {
    const LevelBrush *b = ed_brush(d, d->selected[i]);
    if (!b || b->kind != LB_SOLID || b->shape == LS_DISPLACEMENT)
      return false;
  }
  if (!ed_begin(d))
    return false;
  LevelConvex *a = malloc(sizeof *a), *b = malloc(sizeof *b);
  if (!a || !b)
    goto bad;
  int count = d->selected_count;
  uint32_t selected[ED_MAX_SELECTION];
  memcpy(selected, d->selected, (size_t)count * sizeof selected[0]);
  d->selected_count = 0;
  for (int i = 0; i < count; i++) {
    uint32_t id = selected[i];
    if (!ed_to_convex(d, id))
      goto bad;
    const LevelConvex *p = level_convex_const(&d->level, id);
    float low = FLT_MAX, high = -FLT_MAX;
    for (int j = 0; j < p->vertex_count; j++) {
      float v =
          normal[0] * p->vertex[j][0] + normal[1] * p->vertex[j][1] + normal[2] * p->vertex[j][2] - distance;
      low = fminf(low, v);
      high = fmaxf(high, v);
    }
    if (low >= -0.001f || high <= 0.001f)
      goto bad; /* explicit split only, no accidental deletion */
    LevelBrush copy = *ed_brush(d, id);
    float negative[3] = {-normal[0], -normal[1], -normal[2]};
    if (!poly_clip(p, normal, distance, copy.tex[0], a) || !poly_clip(p, negative, -distance, copy.tex[0], b))
      goto bad;
    LevelConvex *live = level_convex(&d->level, id);
    *live = keep == 1 ? *b : *a;
    live->brush_id = id;
    LevelBrush *brush = ed_brush(d, id);
    poly_bounds(live, brush->min, brush->max);
    d->selected[d->selected_count++] = id;
    if (keep == 2) {
      LevelBrush *second = level_add_brush(&d->level);
      if (!second)
        goto bad;
      uint32_t next = second->id;
      *second = copy;
      second->id = next;
      LevelConvex *poly = level_add_convex(&d->level, next);
      if (!poly)
        goto bad;
      *poly = *b;
      poly->brush_id = next;
      poly_bounds(poly, second->min, second->max);
      d->selected[d->selected_count++] = next;
    }
  }
  free(a);
  free(b);
  ed_commit(d);
  return true;
bad:
  free(a);
  free(b);
  ed_cancel(d);
  return false;
}
bool ed_vertex_drag(EdDocument *d, uint32_t id, const bool selected[POLY_MAX_VERTS], const float delta[3]) {
  const Level *source = ed_drag_source(d);
  if (!source)
    return false;
  const LevelBrush *b = find(source, id);
  if (!b || b->kind != LB_SOLID || b->shape == LS_DISPLACEMENT)
    return false;
  LevelConvex *p = malloc(sizeof *p);
  if (!p)
    return false;
  const LevelConvex *original = level_convex_const(source, id);
  if (original)
    *p = *original;
  else if (!poly_from_brush(b, p)) {
    free(p);
    return false;
  }
  bool changed = false;
  for (int j = 0; j < p->vertex_count; j++)
    if (selected[j]) {
      changed = true;
      for (int k = 0; k < 3; k++) {
        if (!isfinite(delta[k])) {
          free(p);
          return false;
        }
        p->vertex[j][k] += delta[k];
      }
    }
  if (!changed || !poly_hull(p) || !ed_to_convex(d, id)) {
    free(p);
    return false;
  }
  *level_convex(&d->level, id) = *p;
  LevelBrush *live = ed_brush(d, id);
  poly_bounds(p, live->min, live->max);
  free(p);
  return true;
}
typedef struct {
  const LevelBrush *brush;
  int face;
  float lo[2], hi[2], u[3], v[3];
  bool found;
} Fit;
static bool fit_quad(const GeoQuad *q, void *ctx) {
  Fit *fit = ctx;
  if (q->face != fit->face)
    return true;
  if (!fit->found) {
    geo_mapping_axes(fit->brush, q->face, q->normal[0], fit->u, fit->v);
    fit->found = true;
  }
  for (int i = 0; i < 4; i++)
    for (int k = 0; k < 2; k++) {
      const float *axis = k ? fit->v : fit->u;
      float value = q->p[i][0] * axis[0] + q->p[i][1] * axis[1] + q->p[i][2] * axis[2];
      fit->lo[k] = fminf(fit->lo[k], value);
      fit->hi[k] = fmaxf(fit->hi[k], value);
    }
  return true;
}
bool ed_face_apply(EdDocument *d, uint32_t id, int face, int material, const LevelUV *mapping,
                   int alignment) {
  LevelBrush *b = ed_brush(d, id);
  LevelUV *uv = level_face_uv(&d->level, id, face);
  if (!b || !uv || !ed_selectable(d, id) ||
      (material >= 0 && (!level_material_valid(material) ||
                         (material >= LEVEL_TEXTURE_FIRST && !level_texture(&d->level, material)))))
    return false;
  LevelUV next = mapping ? *mapping : *uv;
  if (alignment) {
    next = (LevelUV){.scale = {1, 1}, .enabled = 1};
    if (alignment == 1) {
      Fit fit = {.brush = b, .face = face, .lo = {FLT_MAX, FLT_MAX}, .hi = {-FLT_MAX, -FLT_MAX}};
      if (!geo_visit_full(b, level_displacement_const(&d->level, id), level_convex_const(&d->level, id),
                          fit_quad, &fit) ||
          !fit.found)
        return false;
      for (int k = 0; k < 2; k++) {
        next.scale[k] = (fit.hi[k] - fit.lo[k]) / 3;
        next.offset[k] = -fit.lo[k] / (3 * next.scale[k]) * 64;
      }
    }
  }
  if (!level_uv_valid(&next) || !ed_begin(d))
    return false;
  uv = level_face_uv(&d->level, id, face);
  *uv = next;
  if (material >= 0) {
    LevelConvex *p = level_convex(&d->level, id);
    if (p)
      p->face[face].material = (uint16_t)material;
    else
      b->tex[face] = (uint16_t)material;
  }
  ed_commit(d);
  return true;
}
/* mode: 0 raise/lower, 1 smooth, 2 flatten. The visible brush radius is metres,
 * not grid cells, and a stroke may cross all selected heightfield patches. */
bool ed_sculpt_area(EdDocument *d, float x, float z, float radius, float amount, int mode, float flatten_y,
                    bool snapshot_relative) {
  if (!d->pending || !isfinite(x) || !isfinite(z) || !isfinite(radius) || radius <= 0 || !isfinite(amount) ||
      !isfinite(flatten_y) || mode < 0 || mode > 2)
    return false;
  bool any = false;
  const Level *old = ed_drag_source(d);
  for (int j = 0; j < d->selected_count; j++) {
    uint32_t id = d->selected[j];
    LevelBrush *live = ed_brush(d, id);
    LevelDisplacement *grid = level_displacement(&d->level, id);
    if (!live || !grid)
      continue;
    const LevelBrush *b = snapshot_relative ? find(old, id) : live;
    const LevelDisplacement *source = snapshot_relative ? level_displacement_const(old, id) : grid;
    if (!b || !source)
      continue;
    LevelBrush original = *b;
    LevelDisplacement values = *source;
    int m = 1 << source->power;
    float heights[LEVEL_DISP_VERTS] = {0};
    float top = b->min[1] + 0.025f;
    for (int v = 0; v <= m; v++)
      for (int u = 0; u <= m; u++) {
        float wx = b->min[0] + (b->max[0] - b->min[0]) * (float)u / m,
              wz = b->min[2] + (b->max[2] - b->min[2]) * (float)v / m;
        float weight = fmaxf(0, 1 - hypotf(wx - x, wz - z) / radius);
        weight = weight * weight * (3 - 2 * weight);
        float h =
            original.min[1] + values.height[v * LEVEL_DISP_STRIDE + u] * (original.max[1] - original.min[1]);
        if (weight > 0) {
          if (mode == 0)
            h += amount * weight;
          else if (mode == 2)
            h += (flatten_y - h) * fminf(1, fabsf(amount) * weight);
          else {
            float sum = 0;
            int count = 0;
            for (int zz = v - 1; zz <= v + 1; zz++)
              for (int xx = u - 1; xx <= u + 1; xx++)
                if (xx >= 0 && zz >= 0 && xx <= m && zz <= m) {
                  sum += original.min[1] +
                         values.height[zz * LEVEL_DISP_STRIDE + xx] * (original.max[1] - original.min[1]);
                  count++;
                }
            h += (sum / count - h) * fminf(1, fabsf(amount) * weight);
          }
          any = true;
        }
        h = fmaxf(original.min[1] + 0.025f, fminf(LEVEL_MAX_COORD, h));
        heights[v * LEVEL_DISP_STRIDE + u] = h;
        top = fmaxf(top, h);
      }
    live->max[1] = top;
    for (int v = 0; v <= m; v++)
      for (int u = 0; u <= m; u++)
        grid->height[v * LEVEL_DISP_STRIDE + u] =
            (heights[v * LEVEL_DISP_STRIDE + u] - original.min[1]) / (top - original.min[1]);
  }
  return any;
}
