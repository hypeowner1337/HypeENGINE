/* Shared planar UV mapping. Faces are clipped at repeat boundaries: atlas
 * materials never wrap into a neighbouring tile, including rotated UVs. */
#include "geometry.h"
#include <float.h>
#include <math.h>
#include <string.h>
static float dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
void geo_uv_axes(const float n[3], float u[3], float v[3]) {
  int axis = 0;
  if (fabsf(n[1]) > fabsf(n[axis]))
    axis = 1;
  if (fabsf(n[2]) > fabsf(n[axis]))
    axis = 2;
  float a[3] = {0};
  if (axis == 0)
    a[2] = n[0] > 0 ? -1 : 1;
  else
    a[0] = axis == 2 && n[2] < 0 ? -1 : 1;
  float d = dot(a, n), len = 0;
  for (int k = 0; k < 3; k++) {
    u[k] = a[k] - d * n[k];
    len += u[k] * u[k];
  }
  len = sqrtf(len);
  for (int k = 0; k < 3; k++)
    u[k] /= len;
  v[0] = n[1] * u[2] - n[2] * u[1];
  v[1] = n[2] * u[0] - n[0] * u[2];
  v[2] = n[0] * u[1] - n[1] * u[0];
}
void geo_mapping_axes(const LevelBrush *brush, int face, const float normal[3], float u[3], float v[3]) {
  if (brush->shape == LS_DISPLACEMENT) {
    float flat[3] = {0};
    flat[face / 2] = (face % 2) ? -1 : 1;
    geo_uv_axes(flat, u, v);
  } else
    geo_uv_axes(normal, u, v);
}
bool geo_has_uv(const LevelBrush *b) {
  if (b->shape == LS_CONVEX)
    return true;
  for (int i = 0; i < 6; i++)
    if (b->uv[i].enabled)
      return true;
  return false;
}
typedef struct {
  float p[3], n[3], uv[2];
} Point;
typedef struct {
  const LevelBrush *b;
  const LevelConvex *p;
  GeoVisitor visitor;
  void *context;
  unsigned work;
} Mapping;
static int clip(const Point *in, int count, Point *out, int axis, float edge, bool upper) {
  int n = 0;
  for (int i = 0; i < count; i++) {
    const Point *a = &in[i], *b = &in[(i + 1) % count];
    float sign = upper ? 1.0f : -1.0f;
    bool ia = (a->uv[axis] - edge) * sign <= 0, ib = (b->uv[axis] - edge) * sign <= 0;
    if (ia)
      out[n++] = *a;
    if (ia != ib) {
      float t = (edge - a->uv[axis]) / (b->uv[axis] - a->uv[axis]);
      Point *q = &out[n++];
      for (int k = 0; k < 3; k++) {
        q->p[k] = a->p[k] + (b->p[k] - a->p[k]) * t;
        q->n[k] = a->n[k] + (b->n[k] - a->n[k]) * t;
      }
      for (int k = 0; k < 2; k++)
        q->uv[k] = a->uv[k] + (b->uv[k] - a->uv[k]) * t;
      q->uv[axis] = edge;
    }
  }
  return n;
}
static bool mapped_quad(const GeoQuad *q, void *ctx) {
  Mapping *m = ctx;
  LevelUV fallback = {.scale = {1, 1}, .enabled = 1};
  const LevelUV *uv = m->p ? &m->p->face[q->face].uv : &m->b->uv[q->face];
  if (!uv->enabled) {
    if (!m->p)
      return m->visitor(q, m->context);
    uv = &fallback;
  }
  float u[3], v[3];
  geo_mapping_axes(m->b, q->face, q->normal[0], u, v);
  float angle = uv->rotation * 0.01745329251994f, c = cosf(angle), s = sinf(angle);
  static const int tris[2][3] = {{0, 1, 2}, {0, 2, 3}};
  for (int tri = 0; tri < 2; tri++) {
    Point initial[3];
    float lo[2] = {FLT_MAX, FLT_MAX}, hi[2] = {-FLT_MAX, -FLT_MAX};
    for (int j = 0; j < 3; j++) {
      int i = tris[tri][j];
      Point *p = &initial[j];
      memcpy(p->p, q->p[i], sizeof p->p);
      memcpy(p->n, q->normal[i], sizeof p->n);
      float a = dot(p->p, u), b = dot(p->p, v);
      p->uv[0] = (a * c - b * s) / (3 * uv->scale[0]) + uv->offset[0] / 64;
      p->uv[1] = (a * s + b * c) / (3 * uv->scale[1]) + uv->offset[1] / 64;
      for (int k = 0; k < 2; k++) {
        lo[k] = fminf(lo[k], p->uv[k]);
        hi[k] = fmaxf(hi[k], p->uv[k]);
      }
    }
    float area = (initial[1].uv[0] - initial[0].uv[0]) * (initial[2].uv[1] - initial[0].uv[1]) -
                 (initial[1].uv[1] - initial[0].uv[1]) * (initial[2].uv[0] - initial[0].uv[0]);
    if (fabsf(area) < 1e-10f)
      continue;
    int fine = m->b->fine ? m->b->fine : 1;
    int x0 = (int)floorf(lo[0] * fine), x1 = (int)ceilf(hi[0] * fine) - 1, y0 = (int)floorf(lo[1] * fine),
        y1 = (int)ceilf(hi[1] * fine) - 1;
    uint64_t cells = (uint64_t)(x1 - x0 + 1) * (uint64_t)(y1 - y0 + 1);
    if (cells > 1048576u || m->work + cells > 1048576u)
      return false;
    m->work += (unsigned)cells;
    for (int y = y0; y <= y1; y++)
      for (int x = x0; x <= x1; x++) {
        Point a[16], b[16];
        memcpy(a, initial, sizeof initial);
        int n = clip(a, 3, b, 0, (float)x / fine, false);
        if (!n)
          continue;
        n = clip(b, n, a, 0, (float)(x + 1) / fine, true);
        if (!n)
          continue;
        n = clip(a, n, b, 1, (float)y / fine, false);
        if (!n)
          continue;
        n = clip(b, n, a, 1, (float)(y + 1) / fine, true);
        if (n < 3)
          continue;
        float baseu = floorf(((float)x + 0.5f) / fine), basev = floorf(((float)y + 0.5f) / fine);
        for (int j = 1; j < n - 1; j++) {
          float du = a[j].uv[0] - a[0].uv[0], dv = a[j].uv[1] - a[0].uv[1];
          float eu = a[j + 1].uv[0] - a[0].uv[0], ev = a[j + 1].uv[1] - a[0].uv[1];
          if (fabsf(du * ev - dv * eu) < 1e-10f)
            continue;
          GeoQuad out = {.face = q->face,
                         .material = q->material,
                         .mapped = true,
                         .repeat_u = (int)baseu,
                         .repeat_v = (int)basev};
          int index[4] = {0, j, j + 1, j + 1};
          for (int k = 0; k < 4; k++) {
            Point *p = &a[index[k]];
            memcpy(out.p[k], p->p, sizeof p->p);
            memcpy(out.normal[k], p->n, sizeof p->n);
            out.uv[k][0] = fmaxf(0, fminf(1, p->uv[0] - baseu));
            out.uv[k][1] = fmaxf(0, fminf(1, p->uv[1] - basev));
          }
          if (!m->visitor(&out, m->context))
            return false;
        }
      }
  }
  return true;
}
bool geo_surface_visit(const LevelBrush *b, const LevelDisplacement *d, const LevelConvex *p,
                       GeoVisitor visitor, void *context) {
  Mapping m = {b, p, visitor, context, 0};
  return geo_visit_full(b, d, p, mapped_quad, &m);
}
